# Differential self-test (src/core/selftest.h): runs a private copy of strat.exe with
# STRAT_RE_SELFTEST set, so the original 1998 code and the rebuilt functions get the same inputs
# and their results are compared. No window opens and game\ is not touched: the copy lives in
# build\selftest\. Run build.ps1 first (it produces build\dinput.dll).
#   powershell -ExecutionPolicy Bypass -File tools/test/selftest.ps1              (all tests)
#   powershell -ExecutionPolicy Bypass -File tools/test/selftest.ps1 4fd580,4dd3d0 (some addresses)
# Exit code: 0 = no FAIL, BAD or NONDET line, 1 = there is one, 2 = the run itself broke.
# An UNINIT line (the original reads uninitialised stack, measured with two stack patterns) is a
# finding about the original, not a failure: it does not change the exit code. Neither does WEAK
# (more than half of the cases fault the same way on both sides): a test to improve.
# -ControlWord <hex> (review 5.3): run every body under that x87 control word, e.g. 007f for 24-bit
# precision (the process default is 027f, 53-bit). The report says so in its second line.
# -Lane <name>: test build\<name>\dinput.dll in build\<name>\selftest (a build made with
# "build.ps1 -OutDir build\<name>"), so a session next to the loop does not share its DLL or run folder.
# -Together (review 5.6): the rebuilt side runs with every hook installed (default-off lists included,
# unless STRAT_RE_FORCE_ENABLE is set), so rebuilt functions call rebuilt callees; the original side
# runs with none. A test that passes normally and fails here points at a callee or at the seam.
# -Blocks (review 5.5): count the basic blocks of each original function its cases reach ("blocks
# reached: N of M" under each test, a summary line at the end). Not together with -Together.
# -TimeoutSec <int>: kill after that many seconds (default 1800 = 30 minutes; was 600).
# -Chunks <int>: when Select is 1 and Chunks > 1, split active tests into N chunks (default 1).
param(
    [string]$Select = "1",
    [string]$ControlWord = "",
    [string]$Lane = "",
    [switch]$Together,
    [switch]$Blocks,
    [int]$TimeoutSec = 1800,
    [int]$Chunks = 1
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$bdir = if ($Lane) { Join-Path $root "build\$Lane" } else { Join-Path $root "build" }
$dll = Join-Path $bdir "dinput.dll"
$run = Join-Path $bdir "selftest"
if (-not (Test-Path $dll)) { Write-Host "$dll is missing: run build.ps1 first"; exit 2 }
New-Item -ItemType Directory -Force $run | Out-Null
foreach ($f in "strat.exe", "smackw32.dll") {
    if (-not (Test-Path (Join-Path $run $f))) { Copy-Item (Join-Path $root "game\$f") $run }
}
# Q60: a hung child from an earlier run keeps the copied DLL mapped; say so instead of a Copy-Item error.
$holders = @(Get-Process -Name strat -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($run, [StringComparison]::OrdinalIgnoreCase) })
if ($holders.Count -gt 0) {
    Write-Host "selftest DLL locked by a live process $(($holders | ForEach-Object { $_.Id }) -join ',') ($run\strat.exe): taskkill /F /PID <pid>, then run again"
    exit 2
}
Copy-Item $dll $run -Force
$report = Join-Path $run "strat_re_selftest.txt"

if ($Chunks -gt 1 -and $Select -eq "1") {
    $selftestFiles = Get-ChildItem -Path (Join-Path $root "src\selftest\*.cpp") | Sort-Object Name
    $allVAs = [System.Collections.Generic.List[string]]::new()
    $seen = [System.Collections.Generic.HashSet[string]]::new()

    foreach ($f in $selftestFiles) {
        $depth = 0
        foreach ($line in [System.IO.File]::ReadLines($f.FullName)) {
            $s = $line.Trim()
            if ($depth -gt 0) {
                if ($s -match '^#\s*if') { $depth++ }
                elseif ($s -match '^#\s*endif') { $depth-- }
                elseif ($depth -eq 1 -and $s -match '^#\s*(else|elif)') { $depth = 0 }
                continue
            }
            if ($s -match '^#\s*if\s+0\b') {
                $depth = 1
                continue
            }
            $clean = $line
            $commentIdx = $line.IndexOf("//")
            if ($commentIdx -ge 0) {
                $clean = $line.Substring(0, $commentIdx)
            }
            if ($clean -match '^\s*RE_SELFTEST(?:_SIDES)?\s*\(\s*(0x[0-9a-fA-F]+)') {
                $va = $matches[1].ToLower()
                if ($seen.Add($va)) {
                    $allVAs.Add($va)
                }
            }
        }
    }

    if ($allVAs.Count -gt 0) {
        $total = $allVAs.Count
        $actualChunks = [math]::Min($Chunks, $total)
        $chunkSelections = [System.Collections.Generic.List[string]]::new()
        $baseSize = [int][math]::Floor($total / $actualChunks)
        $rem = $total % $actualChunks
        $idx = 0
        for ($c = 0; $c -lt $actualChunks; $c++) {
            $extra = if ($c -lt $rem) { 1 } else { 0 }
            $sz = $baseSize + $extra
            $chunkSlice = $allVAs.GetRange($idx, $sz)
            $chunkSelections.Add(($chunkSlice -join ","))
            $idx += $sz
        }

        $combinedTestLines = [System.Collections.Generic.List[string]]::new()
        $totRun = 0
        $totPass = 0
        $totFail = 0
        $totBad = 0
        $totSkip = 0
        $totUninit = 0
        $totNondet = 0
        $totWeak = 0
        $hasFailure = $false

        for ($c = 0; $c -lt $chunkSelections.Count; $c++) {
            $chunkSelect = $chunkSelections[$c]
            $chunkNum = $c + 1
            Write-Host "=== Selftest Chunk $chunkNum of $actualChunks ==="

            Remove-Item $report -ErrorAction SilentlyContinue

            $env:STRAT_RE_SELFTEST = $chunkSelect
            if ($ControlWord) { $env:STRAT_RE_SELFTEST_CW = $ControlWord } else { Remove-Item Env:STRAT_RE_SELFTEST_CW -ErrorAction SilentlyContinue }
            if ($Together) { $env:STRAT_RE_SELFTEST_TOGETHER = "1" } else { Remove-Item Env:STRAT_RE_SELFTEST_TOGETHER -ErrorAction SilentlyContinue }
            if ($Blocks) { $env:STRAT_RE_SELFTEST_BLOCKS = "1" } else { Remove-Item Env:STRAT_RE_SELFTEST_BLOCKS -ErrorAction SilentlyContinue }
            $timedOut = $false
            try {
                $p = Start-Process -FilePath (Join-Path $run "strat.exe") -WorkingDirectory $run -PassThru
                $timeoutMs = $TimeoutSec * 1000
                if (-not $p.WaitForExit($timeoutMs)) {
                    $timedOut = $true
                    $p.Kill()
                    Write-Host "selftest: no result after $TimeoutSec seconds ($timeoutMs ms), killed"
                }
            } finally {
                Remove-Item Env:STRAT_RE_SELFTEST
                Remove-Item Env:STRAT_RE_SELFTEST_CW -ErrorAction SilentlyContinue
                Remove-Item Env:STRAT_RE_SELFTEST_TOGETHER -ErrorAction SilentlyContinue
                Remove-Item Env:STRAT_RE_SELFTEST_BLOCKS -ErrorAction SilentlyContinue
            }

            if ($timedOut) { exit 2 }

            if (-not (Test-Path $report)) {
                Write-Host "selftest: no report written in chunk $chunkNum (exit code $($p.ExitCode)); last lines of strat_re.log:"
                Get-Content (Join-Path $run "strat_re.log") -Tail 5 -ErrorAction SilentlyContinue
                exit 2
            }
            $lines = Get-Content $report
            $lines
            if (-not ($lines | Where-Object { $_ -like "selftest: * tests run:*" })) {
                $last = Get-Content (Join-Path $run "strat_re.log") -ErrorAction SilentlyContinue |
                    Where-Object { $_ -match "selftest: [0-9a-f]{8} " } | Select-Object -Last 1
                Write-Host "selftest: chunk $chunkNum died before the end (exit code $($p.ExitCode)); the test running then: $last"
                exit 2
            }
            if ($lines | Where-Object { $_ -match "^(FAIL|BAD|NONDET) " }) {
                $hasFailure = $true
            }

            foreach ($line in $lines) {
                if ($line -match '^selftest:\s*(\d+)\s+tests run:\s*(\d+)\s+pass,\s*(\d+)\s+fail,\s*(\d+)\s+bad,\s*(\d+)\s+skipped,\s*(\d+)\s+uninit,\s*(\d+)\s+nondet,\s*(\d+)\s+weak') {
                    $totRun += [int]$matches[1]
                    $totPass += [int]$matches[2]
                    $totFail += [int]$matches[3]
                    $totBad += [int]$matches[4]
                    $totSkip += [int]$matches[5]
                    $totUninit += [int]$matches[6]
                    $totNondet += [int]$matches[7]
                    $totWeak += [int]$matches[8]
                } elseif ($line -notmatch '^Differential self-test:') {
                    $combinedTestLines.Add($line)
                }
            }
        }

        $combinedSummary = "selftest: $totRun tests run: $totPass pass, $totFail fail, $totBad bad, $totSkip skipped, $totUninit uninit, $totNondet nondet, $totWeak weak"
        Write-Host "=== Combined Selftest Summary ($actualChunks chunks) ==="
        Write-Host $combinedSummary

        $finalReport = [System.Collections.Generic.List[string]]::new()
        $finalReport.Add("Differential self-test: combined $actualChunks chunks ($total tests)")
        $finalReport.AddRange($combinedTestLines)
        $finalReport.Add($combinedSummary)
        [System.IO.File]::WriteAllLines($report, $finalReport)

        if ($hasFailure) { exit 1 }
        exit 0
    }
}

Remove-Item $report -ErrorAction SilentlyContinue

$env:STRAT_RE_SELFTEST = $Select
if ($ControlWord) { $env:STRAT_RE_SELFTEST_CW = $ControlWord } else { Remove-Item Env:STRAT_RE_SELFTEST_CW -ErrorAction SilentlyContinue }
if ($Together) { $env:STRAT_RE_SELFTEST_TOGETHER = "1" } else { Remove-Item Env:STRAT_RE_SELFTEST_TOGETHER -ErrorAction SilentlyContinue }
if ($Blocks) { $env:STRAT_RE_SELFTEST_BLOCKS = "1" } else { Remove-Item Env:STRAT_RE_SELFTEST_BLOCKS -ErrorAction SilentlyContinue }
$timedOut = $false
try {
    $p = Start-Process -FilePath (Join-Path $run "strat.exe") -WorkingDirectory $run -PassThru
    $timeoutMs = $TimeoutSec * 1000
    if (-not $p.WaitForExit($timeoutMs)) {
        $timedOut = $true
        $p.Kill()
        Write-Host "selftest: no result after $TimeoutSec seconds ($timeoutMs ms), killed"
        $last = Get-Content (Join-Path $run "strat_re.log") -ErrorAction SilentlyContinue |
            Where-Object { $_ -match "selftest: [0-9a-f]{8} " } | Select-Object -Last 1
        Write-Host "selftest: the test running then: $last"
    }
} finally {
    Remove-Item Env:STRAT_RE_SELFTEST
    Remove-Item Env:STRAT_RE_SELFTEST_CW -ErrorAction SilentlyContinue
    Remove-Item Env:STRAT_RE_SELFTEST_TOGETHER -ErrorAction SilentlyContinue
    Remove-Item Env:STRAT_RE_SELFTEST_BLOCKS -ErrorAction SilentlyContinue
}

if ($timedOut) { exit 2 }

if (-not (Test-Path $report)) {
    Write-Host "selftest: no report written (exit code $($p.ExitCode)); last lines of strat_re.log:"
    Get-Content (Join-Path $run "strat_re.log") -Tail 5 -ErrorAction SilentlyContinue
    exit 2
}
$lines = Get-Content $report
$lines
if (-not ($lines | Where-Object { $_ -like "selftest: * tests run:*" })) {
    $last = Get-Content (Join-Path $run "strat_re.log") -ErrorAction SilentlyContinue |
        Where-Object { $_ -match "selftest: [0-9a-f]{8} " } | Select-Object -Last 1
    Write-Host "selftest: the process died before the end (exit code $($p.ExitCode)); the test running then: $last"
    exit 2
}
if ($lines | Where-Object { $_ -match "^(FAIL|BAD|NONDET) " }) { exit 1 }
exit 0
