# Headless Null-Backend Mission Simulation Harness (Milestone 138f)
#
# Runs strat.exe in headless mode (STRAT_RE_HEADLESS_SIM=<ticks>) with no window
# and no GPU (null DirectDraw/Direct3D/DirectSound/DirectInput backend), loading
# a mission (default: Greyvale single1.mis) with deterministic RNG seeding
# (STRAT_RE_SEED) and per-tick JSONL state tracing (STRAT_RE_TRACE=2).
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File ./tools/test/headless_sim.ps1
#   powershell -ExecutionPolicy Bypass -File ./tools/test/headless_sim.ps1 -Ticks 5000 -Mission greyvale -Seed 1
#   powershell -ExecutionPolicy Bypass -File ./tools/test/headless_sim.ps1 -Ticks 5000 -Mission campaign:1
#   powershell -ExecutionPolicy Bypass -File ./tools/test/headless_sim.ps1 -Ticks 1000 -SkipDiff
#   powershell -ExecutionPolicy Bypass -File ./tools/test/headless_sim.ps1 -Ticks 2000 -Frame
#   powershell -ExecutionPolicy Bypass -File ./tools/test/headless_sim.ps1 -Ticks 2000 -InputScript build\monkey_1.txt
#
# -Frame: frame mode (STRAT_RE_HEADLESS_FRAME=1): the game's own WinMain loop runs every frame
#   (input, frame function, rendering into the null backend) instead of the private
#   Clock_MissionTick loop; -Ticks is then the number of frames.
# -InputScript <file>: feed an input script (STRAT_RE_HEADLESS_INPUT, implies -Frame); format in
#   src/debug/headless_sim.cpp "Frame mode + input scripts"; tools/scripts/headless_monkey.py
#   writes seeded random ones. Both builds get the identical input, so trace_diff stays valid.
# -Mission menu: launch no mission; frame mode runs the main menu (drive it with -InputScript).
#   Set $env:STRAT_RE_HEADLESS_MENU_DUMP=<file> to get every menu.bin page/widget as TSV at the end.
# -AV: plan step 4 render/sound hashes (STRAT_RE_TRACE_AV): every trace line gains rh/rc/sh/sc from the null
#   backend (draw calls, blits, presented frames, sound calls; src/debug/headless_sim.cpp). Frame mode only.
# Deliberate differences (docs/deviations.md) that change game state are switched OFF in both passes
#   so the diff compares like with like (139-fix-1): STRAT_RE_MENU_FIRST_CLICK=0, and
#   STRAT_RE_REGISTRY_REDIRECT=0 (the 1998 pass runs with every hook off, so it reads HKLM; with the
#   test install's registryredirect=testcopy the rebuilt pass read another ShowTutMenu). -KeepDeviations leaves them on.
# -Lane <name> (140k): run in the lane's own copy build\<name>\game with build\<name>\dinput.dll (built by
#   ./build.ps1 -OutDir build\<name>), traces and logs under build\<name>. The copy is made from game\ on first
#   use (Current.str from original\, no logs/exe), and dinput.dll is refreshed from build\<name> before each run.
#   So a lane never touches game\ while the loop uses it. -GameDir <dir> names another game copy directly.
# -Standalone (140k, 129b): a third pass with a fresh copy of strat_re.exe (build\<lane>\strat_re.exe, else
#   build\strat_re.exe; -StandaloneExe overrides) in the same game dir as passes 1/2 with dinput.dll moved
#   aside for the pass (140l-3: the game draws its cwd, a separate game_sa dir changed rh in the file dialog),
#   same seed/input/state snapshot; trace_diff 1998 vs proxy AND 1998 vs standalone. strat_re_trace.txt
#   appends, so it is deleted before every pass. Exit 0 only when every diff is same.
param(
    [int]$Ticks = 5000,
    [string]$Mission = "greyvale",
    [string]$Seed = "1",
    [int]$TraceLevel = 2,
    [string]$Disable = "",
    [string]$Only = "",
    [switch]$SkipDiff,
    [switch]$Frame,
    [switch]$KeepDeviations,
    [switch]$AV,
    [string]$InputScript = "",
    [int]$TimeoutSec = 60,
    [string]$Lane = "",
    [string]$GameDir = "",
    [switch]$Standalone,
    [string]$StandaloneExe = "",
    [string]$CaptureDir = "",
    [string]$PreFiles = ""
)
# -CaptureDir <dir> (140m): every file a pass created or changed in its game dir (size or write time,
#   strat_re logs/traces excluded) is copied to <dir>\<label>\<relative path> before the state restore;
#   tools/scripts/file_outputs.py compares them byte for byte.
# -PreFiles <dir> (140m): the tree under <dir> is copied into the game dir before each pass (after the
#   state restore), e.g. SaveGame\x.sav written by another build for a cross-load.
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$game = Join-Path $root "game"
$out  = Join-Path $root "build"
if ($Lane) {
    $out  = Join-Path $root "build\$Lane"
    $game = Join-Path $out "game"
}
if ($GameDir) { $game = if ([IO.Path]::IsPathRooted($GameDir)) { $GameDir } else { Join-Path $root $GameDir } }
$exe  = Join-Path $game "strat.exe"
$dll  = Join-Path $game "dinput.dll"
$diffScript = Join-Path $root "tools\scripts\trace_diff.py"
New-Item -ItemType Directory -Force -Path $out | Out-Null

# A lane copy of the test install (140k): made once from game\ without logs, traces and the old
# strat_re.exe; Current.str from original\ (pristine). Never a junction (HANDOFF K16).
function New-GameCopy([string]$dst, [bool]$withDll) {
    $src = Join-Path $root "game"
    $xf = @("strat_re*.log", "strat_re*.txt", "strat_re_av_*", "strat_re.exe", "strat_re.running", "*.debug",
            "strat_shot_*", "DDrawCompat-*.log", "*.bak")
    if (-not $withDll) { $xf += "dinput.dll" }
    & robocopy $src $dst /E /NFL /NDL /NJH /NJS /NP /XJ /XF @xf | Out-Null
    if ($LASTEXITCODE -ge 8) { Write-Error "robocopy $src -> $dst failed ($LASTEXITCODE)"; exit 1 }
    Copy-Item (Join-Path $root "original\Current.str") (Join-Path $dst "Current.str") -Force
}
if (($Lane -or $GameDir) -and -not (Test-Path $exe)) {
    if ($GameDir) { Write-Error "-GameDir $game has no strat.exe"; exit 1 }
    Write-Host "lane ${Lane}: making the game copy $game"
    New-GameCopy $game $true
}
if ($Lane) {
    $laneDll = Join-Path $out "dinput.dll"
    if (-not (Test-Path $laneDll)) { Write-Error "$laneDll missing: ./build.ps1 -OutDir build\$Lane"; exit 1 }
    if (-not (Test-Path $dll) -or (Get-FileHash $laneDll -Algorithm MD5).Hash -ne (Get-FileHash $dll -Algorithm MD5).Hash) {
        Copy-Item $laneDll $dll -Force
        $dbg = Join-Path $out "dinput.dll.debug"
        if (Test-Path $dbg) { Copy-Item $dbg (Join-Path $game "dinput.dll.debug") -Force }
    }
}
# 140l-3: the standalone pass runs in the SAME game dir as passes 1/2. The game draws its cwd (the
# file dialog header shows g_forFilePath_5bd970 = getcwd() + forts path, d3dapp.cpp:11668 /
# dialogs.cpp:1986), so a separate game_sa dir made every F6/F7/F8 dialog frame differ in rh.
# For the pass dinput.dll is moved to dinput.dll.sa_off (else strat_re.exe would load the proxy from
# its own dir) and an existing strat_re.exe of the dir to strat_re.exe.sa_keep; both come back in
# finally, and at the start of the next run if a run was killed.
$saExe     = Join-Path $game "strat_re.exe"
$saDllOff  = Join-Path $game "dinput.dll.sa_off"
$saExeKeep = Join-Path $game "strat_re.exe.sa_keep"
function Restore-SaSwap {
    if (Test-Path $saDllOff) {
        if (Test-Path $dll) { Remove-Item $saDllOff -Force } else { Move-Item $saDllOff $dll -Force }
    }
    if (Test-Path $saExeKeep) { Move-Item $saExeKeep $saExe -Force }
    elseif ($script:saExeOurs -and (Test-Path $saExe)) { Remove-Item $saExe -Force }
    $script:saExeOurs = $false
}
$script:saExeOurs = $false
Restore-SaSwap
if ($Standalone) {
    $srcSa = $StandaloneExe
    if (-not $srcSa) { $srcSa = if ($Lane -and (Test-Path (Join-Path $out "strat_re.exe"))) { Join-Path $out "strat_re.exe" } else { Join-Path $root "build\strat_re.exe" } }
    if (-not (Test-Path $srcSa)) { Write-Error "standalone exe not found: $srcSa (./build.ps1 -Standalone)"; exit 1 }
    Write-Host "standalone exe: $srcSa (run in $game)"
}
if (-not (Test-Path $exe)) {
    Write-Error "strat.exe not found at $exe"
    exit 1
}
if (-not (Test-Path $dll)) {
    Write-Error "dinput.dll not found at $dll - run ./build.ps1 first"
    exit 1
}

# Game state the passes can write (options "Accept Settings" -> Current.str, forts, saves, CFD
# caches). Both passes must start from the same files, and a test must not change the test
# install for the next one: an explorer probe once saved Performance Options into Current.str and
# every later frame-mode mission crashed in 1998 code (NULL [0x005fe23c] at 0x004722eb).
# Snapshot once here, restore before each pass and at exit; files a pass CREATED are moved to
# build\headless_state_extra (never deleted).
$stateRootFiles = @("Current.str", "winss")
$stateDirs      = @("CFD", "forts\custom", "SaveGame")
$stateSnap      = Join-Path $out "headless_state"
$stateExtra     = Join-Path $out "headless_state_extra"

function Save-GameState {
    if (Test-Path $stateSnap) { Remove-Item $stateSnap -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $stateSnap | Out-Null
    foreach ($f in $stateRootFiles) {
        $p = Join-Path $game $f
        if (Test-Path $p) { Copy-Item $p (Join-Path $stateSnap $f) }
    }
    foreach ($d in $stateDirs) {
        $p = Join-Path $game $d
        if (Test-Path $p) {
            $dst = Join-Path $stateSnap $d
            New-Item -ItemType Directory -Force -Path $dst | Out-Null
            Get-ChildItem $p -File | ForEach-Object { Copy-Item $_.FullName (Join-Path $dst $_.Name) }
        }
    }
}

function Move-Extra([string]$path, [string]$rel) {
    $dst = Join-Path $stateExtra ((Get-Date -Format "yyyyMMdd_HHmmss_fff") + "_" + ($rel -replace '[\\/]', '_'))
    New-Item -ItemType Directory -Force -Path $stateExtra | Out-Null
    Move-Item $path $dst -Force
}

function Restore-GameState([string]$gdir = $game) {
    foreach ($f in $stateRootFiles) {
        $p = Join-Path $gdir $f; $s = Join-Path $stateSnap $f
        if (Test-Path $s) { Copy-Item $s $p -Force }
        elseif (Test-Path $p) { Move-Extra $p $f }
    }
    foreach ($d in $stateDirs) {
        $p = Join-Path $gdir $d; $s = Join-Path $stateSnap $d
        if (-not (Test-Path $p)) {
            # 140m: a pass can remove a whole dir (mission end: RemoveDirectoryRecursive("CFD") 0x00501ec0);
            # skipping it here let the next pass start without the snapshot's files
            if (-not (Test-Path $s)) { continue }
            New-Item -ItemType Directory -Force -Path $p | Out-Null
        }
        Get-ChildItem $p -File | ForEach-Object {
            if (-not (Test-Path (Join-Path $s $_.Name))) { Move-Extra $_.FullName (Join-Path $d $_.Name) }
        }
        if (Test-Path $s) {
            Get-ChildItem $s -File | ForEach-Object {
                $t = Join-Path $p $_.Name
                if (-not (Test-Path $t) -or (Get-FileHash $t -Algorithm MD5).Hash -ne (Get-FileHash $_.FullName -Algorithm MD5).Hash) {
                    Copy-Item $_.FullName $t -Force
                }
            }
        }
    }
}

function Get-FileStamps([string]$dir) {
    $h = @{}
    $base = (Resolve-Path $dir).Path.TrimEnd('\').Length + 1
    Get-ChildItem $dir -Recurse -File -Force | ForEach-Object {
        $h[$_.FullName.Substring($base)] = "$($_.Length)|$($_.LastWriteTimeUtc.Ticks)"
    }
    return $h
}

function Save-WrittenFiles([string]$dir, $before, [string]$dst) {
    if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    $after = Get-FileStamps $dir
    $n = 0
    foreach ($rel in $after.Keys) {
        if ($rel -match '^strat_re[^\\]*\.(txt|log|jsonl)$' -or $rel -match '^strat_re_av_' -or $rel -match '^strat_re\.running$') { continue }
        if ($before.ContainsKey($rel) -and $before[$rel] -eq $after[$rel]) { continue }
        $t = Join-Path $dst $rel
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $t) | Out-Null
        Copy-Item (Join-Path $dir $rel) $t -Force
        $n++
    }
    foreach ($rel in $before.Keys) {      # deleted files: an empty marker list
        if ($rel -match '^strat_re[^\\]*\.(txt|log|jsonl)$' -or $rel -match '^strat_re_av_' -or $rel -match '^strat_re\.running$') { continue }
        if (-not $after.ContainsKey($rel)) { Add-Content (Join-Path $dst "_deleted.txt") $rel }
    }
    Write-Host "  captured $n written file(s) -> $dst"
}

function Invoke-HeadlessPass {
    param(
        [string]$Label,
        [string]$TraceFileName,
        [string]$LogCopyName,
        [string]$DisableVal,
        [string]$OnlyVal,
        [string]$WorkDir = $game,
        [string]$ExePath = $exe,
        [switch]$AllowCrash
    )

    $rawTrace  = Join-Path $WorkDir "strat_re_trace.txt"
    $tracePath = Join-Path $out $TraceFileName
    $logPath   = Join-Path $WorkDir "strat_re.log"
    $logCopy   = Join-Path $out $LogCopyName
    Remove-Item $rawTrace, $tracePath, $logCopy -ErrorAction SilentlyContinue
    if (Test-Path $rawTrace) { Write-Error "[$Label] cannot delete $rawTrace (it appends)"; exit 1 }

    $savedEnv = @{}
    $vars = @(
        "STRAT_RE_HEADLESS_SIM",
        "STRAT_RE_HEADLESS_MIS",
        "STRAT_RE_SEED",
        "STRAT_RE_TRACE",
        "STRAT_RE_TRACE_FILE",
        "STRAT_RE_DISABLE",
        "STRAT_RE_ONLY",
        "STRAT_RE_SELFTEST",
        "STRAT_RE_HEADLESS_FRAME",
        "STRAT_RE_HEADLESS_INPUT",
        "STRAT_RE_MENU_FIRST_CLICK",
        "STRAT_RE_REGISTRY_REDIRECT",
        "STRAT_RE_STRICT_1998",
        "STRAT_RE_TRACE_AV"
    )
    foreach ($v in $vars) {
        $savedEnv[$v] = [Environment]::GetEnvironmentVariable($v, "Process")
    }

    Restore-GameState $WorkDir     # same starting files for every pass
    if ($PreFiles) {
        & robocopy $PreFiles $WorkDir /E /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { Write-Error "[$Label] robocopy -PreFiles failed ($LASTEXITCODE)"; exit 1 }
    }
    $before = $null
    if ($CaptureDir) { $before = Get-FileStamps $WorkDir }

    try {
        [Environment]::SetEnvironmentVariable("STRAT_RE_SELFTEST", $null, "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_HEADLESS_SIM", "$Ticks", "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_HEADLESS_MIS", $Mission, "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_SEED", $Seed, "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_TRACE", "$TraceLevel", "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_TRACE_FILE", $TraceFileName, "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_DISABLE", $(if ($DisableVal) { $DisableVal } else { $null }), "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_ONLY", $(if ($OnlyVal) { $OnlyVal } else { $null }), "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_HEADLESS_FRAME", $(if ($Frame) { "1" } else { $null }), "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_HEADLESS_INPUT", $(if ($InputScript) { (Resolve-Path $InputScript).Path } else { $null }), "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_MENU_FIRST_CLICK", $(if ($KeepDeviations) { $null } else { "0" }), "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_REGISTRY_REDIRECT", $(if ($KeepDeviations) { $null } else { "0" }), "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_STRICT_1998", $(if ($KeepDeviations) { $null } else { "1" }), "Process")
        [Environment]::SetEnvironmentVariable("STRAT_RE_TRACE_AV", $(if ($AV) { "1" } else { $null }), "Process")

        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $p = Start-Process -FilePath $ExePath -WorkingDirectory $WorkDir -PassThru
        if (-not $p.WaitForExit($TimeoutSec * 1000)) {
            $p.Kill()
            Write-Error "[$Label] $(Split-Path -Leaf $ExePath) timed out after ${TimeoutSec}s"
            exit 2
        }
        $sw.Stop()
        $code = $p.ExitCode
        if ($CaptureDir) { Save-WrittenFiles $WorkDir $before (Join-Path $CaptureDir $Label) }
    } finally {
        foreach ($v in $vars) {
            [Environment]::SetEnvironmentVariable($v, $savedEnv[$v], "Process")
        }
        Restore-GameState $WorkDir  # leave the test install as it was
    }

    if (Test-Path $logPath) {
        Copy-Item $logPath $logCopy -Force
    }
    if (Test-Path $rawTrace) {
        Move-Item $rawTrace $tracePath -Force
    }

    $headlessLog = @()
    if (Test-Path $logCopy) {
        $headlessLog = @(Select-String -Path $logCopy -Pattern "\[HEADLESS\]" | ForEach-Object { $_.Line })
    }

    Write-Host ("[{0}] exit={1} wall={2:N2}s ({3} ms)" -f $Label, $code, $sw.Elapsed.TotalSeconds, $sw.ElapsedMilliseconds)
    foreach ($hl in $headlessLog) {
        Write-Host "  $hl"
    }

    $script:lastCrashInfo = $null
    if ($code -ne 0) {
        $crashLine = $null
        if (Test-Path $logCopy) {
            $mCrash = Select-String -Path $logCopy -Pattern "CRASH code=([0-9a-fA-F]+)\s+at\s+.*?access=(\d+)" | Select-Object -First 1
            if ($mCrash) {
                $crashLine = $mCrash.Matches[0]
            }
        }
        if ($AllowCrash -and $crashLine -and $TraceLevel -gt 0 -and (Test-Path $tracePath)) {
            $script:lastCrashInfo = @{
                code   = $crashLine.Groups[1].Value.ToLower()
                access = $crashLine.Groups[2].Value
                exit   = $code
            }
            Write-Host "  [$Label] 1998-parity crash captured (code=$($script:lastCrashInfo.code) access=$($script:lastCrashInfo.access))"
            return $tracePath
        }
        Write-Error "[$Label] $(Split-Path -Leaf $ExePath) exited with non-zero code $code"
        exit 1
    }
    if ($TraceLevel -gt 0 -and -not (Test-Path $tracePath)) {
        Write-Error "[$Label] trace file was not created: $tracePath"
        exit 1
    }
    return $tracePath
}

Save-GameState

$origTrace = Join-Path $out "strat_re_trace_headless_orig.jsonl"
$rebTrace  = Join-Path $out "strat_re_trace_headless_rebuilt.jsonl"
$origCrash = $null
$rebCrash  = $null
$saCrash   = $null

if (-not $SkipDiff) {
    Write-Host "=== Pass 1: Pure 1998 Reference (STRAT_RE_DISABLE=all, ticks=$Ticks, mission=$Mission, seed=$Seed) ==="
    $origTrace = Invoke-HeadlessPass -Label "1998-orig" `
        -TraceFileName "strat_re_trace_headless_orig.jsonl" `
        -LogCopyName "strat_re_headless_orig.log" `
        -DisableVal "all" -OnlyVal "" -AllowCrash:($TraceLevel -gt 0)
    $origCrash = $script:lastCrashInfo
}

Write-Host "=== Pass 2: Rebuilt Proxy (hooks ON, ticks=$Ticks, mission=$Mission, seed=$Seed) ==="
$rebTrace = Invoke-HeadlessPass -Label "rebuilt" `
    -TraceFileName "strat_re_trace_headless_rebuilt.jsonl" `
    -LogCopyName "strat_re_headless_rebuilt.log" `
    -DisableVal $Disable -OnlyVal $Only -AllowCrash:($origCrash -ne $null)
$rebCrash = $script:lastCrashInfo

if ($Standalone) {
    Write-Host "=== Pass 3: Standalone strat_re.exe (ticks=$Ticks, mission=$Mission, seed=$Seed) ==="
    try {
        if (Test-Path $saExe) { Move-Item $saExe $saExeKeep -Force }
        Copy-Item $srcSa $saExe -Force      # fresh copy every run
        $script:saExeOurs = $true
        Move-Item $dll $saDllOff -Force
        $saTrace = Invoke-HeadlessPass -Label "standalone" `
            -TraceFileName "strat_re_trace_headless_standalone.jsonl" `
            -LogCopyName "strat_re_headless_standalone.log" `
            -DisableVal "" -OnlyVal "" -WorkDir $game -ExePath $saExe -AllowCrash:($origCrash -ne $null)
        $saCrash = $script:lastCrashInfo
    } finally {
        Restore-SaSwap
    }
}

if (-not $SkipDiff -and $TraceLevel -gt 0) {
    Write-Host "=== Differential Trace Check (trace_diff.py) ==="
    $rc = 0
    if ($origCrash -ne $null) {
        $pOut = (& python $diffScript $origTrace $rebTrace 2>&1) -join " "
        $pRc = $LASTEXITCODE
        $pMatch = ($pRc -eq 0) -and ($rebCrash -ne $null) -and ($rebCrash.code -eq $origCrash.code) -and ($rebCrash.access -eq $origCrash.access)
        if ($pMatch) {
            Write-Host "1998 vs proxy:      same (crash parity: code=$($origCrash.code) access=$($origCrash.access); $pOut)"
        } else {
            Write-Host "1998 vs proxy:      CRASH MISMATCH (orig=$($origCrash.code)/$($origCrash.access) reb=$(if ($rebCrash) { "$($rebCrash.code)/$($rebCrash.access)" } else { 'no-crash' }); $pOut)"
            $rc = 1
        }
        if ($Standalone) {
            $sOut = (& python $diffScript $origTrace $saTrace 2>&1) -join " "
            $sRc = $LASTEXITCODE
            $sMatch = ($sRc -eq 0) -and ($saCrash -ne $null) -and ($saCrash.code -eq $origCrash.code) -and ($saCrash.access -eq $origCrash.access)
            if ($sMatch) {
                Write-Host "1998 vs standalone: same (crash parity: code=$($origCrash.code) access=$($origCrash.access); $sOut)"
            } else {
                Write-Host "1998 vs standalone: CRASH MISMATCH (orig=$($origCrash.code)/$($origCrash.access) sa=$(if ($saCrash) { "$($saCrash.code)/$($saCrash.access)" } else { 'no-crash' }); $sOut)"
                $rc = 1
            }
        }
        exit $rc
    }
    Write-Host -NoNewline "1998 vs proxy:      "
    & python $diffScript $origTrace $rebTrace
    if ($LASTEXITCODE -ne 0) { $rc = $LASTEXITCODE }
    if ($Standalone) {
        Write-Host -NoNewline "1998 vs standalone: "
        & python $diffScript $origTrace $saTrace
        if ($LASTEXITCODE -ne 0 -and $rc -eq 0) { $rc = $LASTEXITCODE }
    }
    exit $rc
}
exit 0
