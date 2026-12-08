# Builds the rebuild loader (dinput.dll) using the bundled 32-bit MinGW GCC and copies it into game/
#
#   powershell -ExecutionPolicy Bypass -File ./build.ps1            incremental: only files whose
#                                                                   inputs changed are compiled
#   powershell -ExecutionPolicy Bypass -File ./build.ps1 -Full      compile everything again
#   powershell -ExecutionPolicy Bypass -File ./build.ps1 -Jobs 4    at most 4 compilers at once
#                                                                   (default: one per logical CPU)
#   powershell -ExecutionPolicy Bypass -File ./build.ps1 -Standalone  build build/strat_re.exe (with
#                                                                   src/data/*.c and src/res/strat.rc);
#                                                                   game\ is not touched
#
# Each src\**\*.cpp is compiled to build\obj\<dir>__<name>.o with -MMD (review 2026-11-09, 3.3).
# A file is compiled again when its object is missing, when the source or a header named in
# its .d file is newer than the object or gone, or when the flag list or the compiler changed.
# Then everything is linked. The flags are the one list in tools\build_flags.txt.
#
# A second lane (a session that works next to the loop) builds into its own directory so that it
# never touches build\obj, build\dinput.dll or game\dinput.dll while the loop uses them:
#   ./build.ps1 -OutDir build\lane2       objects, gen and dinput.dll under build\lane2; nothing is
#                                         copied to game\ and no strat.exe is closed
#   ./build.ps1 -OutDir build\lane2 -SrcDir build\lane2\src
#                                         compile that copy of src\ (for example
#                                         "git archive HEAD src | tar -x -C build/lane2" plus your own
#                                         files) when the live tree holds another lane's half-edited
#                                         file. The hook and ABI checks still read the live src\.
# tools\test\selftest.ps1 -Lane lane2 then tests build\lane2\dinput.dll in build\lane2\selftest.
param(
    [switch]$Full,
    [int]$Jobs = 0,
    [string]$OutDir = "",
    [string]$SrcDir = "",  # not "SrcRoot": PowerShell names are case-insensitive, that IS $srcRoot below
    [switch]$Standalone,
    # PT9: coverage build (-finstrument-functions + STRAT_RE_COV_INSTR, src/core/re.cpp): with
    # STRAT_RE_COVERAGE=1 it also counts rebuilt->rebuilt calls. Use its own -OutDir; not for A/B.
    [switch]$CovInstr,
    # Plan step 5 (diff_emulate.py --replay): with -Standalone, link build\strat_re_replay.exe whose own
    # .text and everything after it start at 0x60000000 instead of right behind the 1998 data, so the
    # real heap pages of a recorded 1998 process (0x00700000.. in practice) can be mapped at their own
    # addresses next to it. Same objects as -Standalone; the exe is only emulated, never run.
    [switch]$ReplayLayout,
    # M142-C1 (flag invariance): extra compiler flags appended AFTER tools\build_flags.txt (the last
    # -O wins), e.g. -ExtraFlags "-O0" or "-ffloat-store" or "-fno-ipa-ra". Only with -OutDir: an
    # experiment lane must never replace build\dinput.dll or game\dinput.dll. Part of the stamp.
    [string]$ExtraFlags = "",
    # RE-only: embed src/data/image.c and src/res/strat.rc at link time (requires original/strat.exe
    # extraction; auto-enabled by -ReplayLayout when image.c is present). Default standalone builds
    # are zero-asset (-DSTRAT_ZERO_ASSET) and load .rdata/.data/.rsrc from the user's strat.exe at runtime.
    [switch]$LegacyEmbedded
)
$ErrorActionPreference = "Stop"

$root = $PSScriptRoot
$bundledCxx = Join-Path $root "tools\mingw32\bin\g++.exe"
if (Test-Path $bundledCxx) {
    $cxx = $bundledCxx
    $binDir = Split-Path $cxx -Parent
} else {
    $candidates = @()
    if ($env:STRAT_MINGW32_BIN) { $candidates += (Join-Path $env:STRAT_MINGW32_BIN "g++.exe") }
    $cmd32 = Get-Command "i686-w64-mingw32-g++" -ErrorAction SilentlyContinue
    if ($cmd32) { $candidates += $cmd32.Source }
    $cmdAny = Get-Command "g++" -ErrorAction SilentlyContinue
    if ($cmdAny) { $candidates += $cmdAny.Source }
    $cxx = $null
    foreach ($cand in $candidates) {
        if (-not (Test-Path $cand)) { continue }
        $mach = (& $cand -dumpmachine 2>$null)
        if ($mach -match '^(i[3-6]86|mingw32)') {
            $cxx = $cand
            break
        }
    }
    if (-not $cxx) {
        Write-Error "32-bit MinGW-w64 (i686) g++ not found (checked tools\mingw32, STRAT_MINGW32_BIN, and PATH). Install MSYS2 mingw-w64-i686-gcc or WinLibs i686."
        exit 1
    }
    $binDir = Split-Path $cxx -Parent
}
function Find-BinTool([string]$name) {
    $p = Join-Path $binDir $name
    if (Test-Path $p) { return $p }
    $p2 = Join-Path $binDir ("i686-w64-mingw32-" + $name)
    if (Test-Path $p2) { return $p2 }
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return $null
}
$ldTool      = Find-BinTool "ld.exe"
$objcopyTool = Find-BinTool "objcopy.exe"
$dlltoolTool = Find-BinTool "dlltool.exe"
$windresTool = Find-BinTool "windres.exe"
$hasReData   = (Test-Path (Join-Path $root "original\strat.exe")) -and (Test-Path (Join-Path $root "decomp\strat_all.asm"))
$zeroAsset   = $Standalone -and (-not $LegacyEmbedded) -and (-not $ReplayLayout)
if ($Standalone -and -not (Test-Path (Join-Path $root "src\data\image.c"))) {
    $zeroAsset = $true
}
$out = Join-Path $root "build"
$lane = $false
if ($OutDir) {
    $out = if ([IO.Path]::IsPathRooted($OutDir)) { $OutDir } else { Join-Path $root $OutDir }
    $lane = $true
}
# The standalone exe is compiled with -DSTRAT_STANDALONE, and the flags are part of the staleness
# stamp below: with one shared folder every switch between the two targets would recompile
# everything. So the standalone objects live in their own folder (TASKS.md HC7).
$obj = Join-Path $out $(if ($Standalone) { if ($zeroAsset) { "obj_standalone" } else { "obj_standalone_embedded" } } else { "obj" })
$game = Join-Path $root "game"
$srcRoot = Join-Path $root "src"
if ($SrcDir) {
    $srcRoot = (Resolve-Path $(if ([IO.Path]::IsPathRooted($SrcDir)) { $SrcDir } else { Join-Path $root $SrcDir })).Path.TrimEnd('\')
}

New-Item -ItemType Directory -Force -Path $obj | Out-Null
if ($Jobs -le 0) { $Jobs = [Math]::Max(1, [Environment]::ProcessorCount) }

$srcs = Get-ChildItem -Path $srcRoot -Filter *.cpp -Recurse | Sort-Object FullName | ForEach-Object { $_.FullName }
$csrcs = @()
if (-not $Standalone) {
    # src\standalone\ holds the lifted 1998 machine code of the standalone exe (127g point 4,
    # tools/scripts/lift_asm.py); the proxy DLL runs the original code in place and never links it.
    $srcs = @($srcs | Where-Object { $_.Substring($srcRoot.Length) -notmatch '^[\\/]standalone[\\/]' })
}
if ($Standalone) {
    # The exe has no self-test: src\selftest\*.cpp only hold RE_SELFTEST bodies, and two of them
    # call into 1998 code by address (docs/standalone_link.md section 17). src\core\selftest.cpp
    # (the harness) stays.
    $srcs = @($srcs | Where-Object { $_.Substring($srcRoot.Length) -notmatch '^[\\/]selftest[\\/]' })
    # src\core\rebuilt_callees.h must match the hooks in src\ (generator: TASKS.md line 127f).
    $genCallees = Join-Path $root "tools\scripts\gen_rebuilt_callees.py"
    # src\standalone\lifted_code.cpp (127g point 4: 1998 machine code copied by lift_asm.py) must
    # match the hooks too: a new RE_REPLACE for a lifted VA would define strat_re_callee_* twice.
    $liftAsm = Join-Path $root "tools\scripts\lift_asm.py"
    if ((Test-Path $liftAsm) -and (Test-Path (Join-Path $srcRoot "standalone\lifted.tsv"))) {
        & python $liftAsm --src $srcRoot --check
        if ($LASTEXITCODE -ne 0) {
            Write-Error "src\standalone\lifted_code.cpp is stale: run python tools/scripts/lift_asm.py, then gen_rebuilt_callees.py and gen_data.py"
            exit 1
        }
    }
    if (Test-Path $genCallees) {
        & python $genCallees --src $srcRoot --check
        if ($LASTEXITCODE -ne 0) {
            Write-Error "src\core\rebuilt_callees.h is stale: run python tools/scripts/gen_rebuilt_callees.py"
            exit 1
        }
    }
    if (-not $zeroAsset) {
        $dataDir = Join-Path $srcRoot "data"
        if (Test-Path $dataDir) {
            # Legacy RE embedded build: image.c holds the data of the 1998 image at its original addresses.
            $imageC = Join-Path $dataDir "image.c"
            if (Test-Path $imageC) {
                $csrcs = @($imageC)
            } else {
                $csrcs = Get-ChildItem -Path $dataDir -Filter *.c -Recurse | Sort-Object FullName | ForEach-Object { $_.FullName }
            }
        }
    }
}

# Hook safety check first: it reads only the sources, the asm export and original\strat.exe,
# so a bad hook stops the build before the long compile. In public clones without original\strat.exe
# and decomp\strat_all.asm, these RE-only checks are skipped gracefully.
$gen = Join-Path $out "gen"
New-Item -ItemType Directory -Force -Path $gen | Out-Null
if ($hasReData -and (Test-Path (Join-Path $root "tools\scripts\check_hooks.py"))) {
    Write-Host "Running hook safety checks..." -ForegroundColor Cyan
    & python (Join-Path $root "tools\scripts\check_hooks.py") --write-sigs (Join-Path $gen "hook_sigs.inc")
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Hook safety check failed with exit code $LASTEXITCODE"
        exit 1
    }

    # Basic-block starts of every self-tested original function, for the self-test's block-coverage
    # mode (STRAT_RE_SELFTEST_BLOCKS=1, review 5.5); src\core\selftest.cpp includes the table when it is
    # there. Rewritten only when its content changes. A failure here does not stop the build: the
    # self-test then reports that it has no table.
    if (Test-Path (Join-Path $root "tools\scripts\gen_block_starts.py")) {
        & python (Join-Path $root "tools\scripts\gen_block_starts.py") --src $srcRoot --out (Join-Path $gen "block_starts.inc")
        if ($LASTEXITCODE -ne 0) { Write-Warning "gen_block_starts.py failed (exit $LASTEXITCODE): block coverage unavailable" }
    }
} else {
    Write-Host "Public build mode (no original\strat.exe / decomp\): skipping RE hook & block-table checks." -ForegroundColor DarkCyan
}

# The compiler flags are in tools\build_flags.txt, one list for this script and for
# tools\scripts\check_reply.py (review 2026-11-09, 3.4).
$flags = Get-Content (Join-Path $root "tools\build_flags.txt") |
    ForEach-Object { ($_ -replace '#.*$', '').Trim() } | Where-Object { $_ }
$compileFlags = @($flags) + @("-I", $gen)
if ($ExtraFlags) {
    if (-not $lane) { throw "-ExtraFlags needs -OutDir (an experiment lane)" }
    $compileFlags += @($ExtraFlags -split '\s+' | Where-Object { $_ })
}
# Standalone: RE_FUNC resolves to the rebuilt function by name instead of a 1998 address
# (src\core\re.h, src\core\rebuilt_callees.h). The proxy DLL never gets this define.
if ($Standalone) { $compileFlags += "-DSTRAT_STANDALONE" }
if ($zeroAsset)  { $compileFlags += "-DSTRAT_ZERO_ASSET" }
if ($CovInstr) {
    # naked functions must not get the entry call; src/core (hook engine, crt) is left out.
    $naked = "CFortressComponent_RenderPowerGridConduits,HexOverlay_RenderColored3DHex,FK_PackPoint," +
        "CFortress_CalculatePropulsionCoefficients,NetSend_LocalSlotInfo_0E,VFile_ReadWithProgressCallback," +
        "CDynArray_InsertAt,NetSend_ChatPacket_09,WorldEditor_GetNextObjectInLayers,NetSend_BroadcastOpcode_3," +
        "CollisionCache_FormatHexCoordinateFilename,FileStream_WriteBlocks,WorldCollision_Register,WorldModel_Precompute"
    $compileFlags += @("-DSTRAT_RE_COV_INSTR", "-finstrument-functions",
        "-finstrument-functions-exclude-file-list=src/core,src\core,\core\,/core/",
        "-finstrument-functions-exclude-function-list=$naked")
}

# A change of the flags or of the compiler makes every object stale.
$stampFile = Join-Path $obj "flags.stamp"
$stamp = (($compileFlags -join " ") + "`n" + ((& $cxx --version) | Select-Object -First 1)).Trim()
# In a lane build the source directory counts too: the .d files name the sources by full path,
# so objects made from another copy of src\ would look fresh.
if ($lane) { $stamp += "`nsrc " + $srcRoot }
$oldStamp = if (Test-Path $stampFile) { ([IO.File]::ReadAllText($stampFile)).Trim() } else { "" }
if ($Full -or $oldStamp -ne $stamp) {
    if (-not $Full -and $oldStamp) { Write-Host "Flags or compiler changed: full rebuild" -ForegroundColor Yellow }
    Get-ChildItem $obj -File | Where-Object { $_.Extension -in ".o", ".d", ".log" } | Remove-Item -Force
}
[IO.File]::WriteAllText($stampFile, $stamp)

# One unit per source file. The object name carries the folder: game\world.cpp -> game__world.o
$allSrcs = @($srcs) + @($csrcs)
$units = foreach ($s in $allSrcs) {
    $rel = $s.Substring($srcRoot.Length + 1)
    $base = ($rel -replace '\.(cpp|c)$', '') -replace '[\\/]', '__'
    $isC = $s.EndsWith(".c", [StringComparison]::OrdinalIgnoreCase)
    [pscustomobject]@{
        Src = $s; Rel = $rel; IsC = $isC
        Obj = Join-Path $obj "$base.o"; Dep = Join-Path $obj "$base.d"; Log = Join-Path $obj "$base.log"
    }
}
# Objects of sources that no longer exist must not stay around (and are never linked).
$known = @{}
foreach ($u in $units) { $known[[IO.Path]::GetFileNameWithoutExtension($u.Obj)] = 1 }
Get-ChildItem $obj -File | Where-Object { $_.Extension -in ".o", ".d", ".log" -and -not $known.ContainsKey($_.BaseName) } |
    Remove-Item -Force

# The inputs of an object, from its .d file (make syntax: "target: dep dep \<newline> dep",
# a space inside a path is written "\ ").
function Get-Deps([string]$depFile) {
    $text = ([IO.File]::ReadAllText($depFile)) -replace "\\\r?\n", " "
    $i = $text.IndexOf(": ")
    if ($i -lt 0) { return @() }
    $text = $text.Substring($i + 2) -replace '\\ ', "`0"
    return @($text -split '\s+' | Where-Object { $_ } | ForEach-Object { $_ -replace "`0", " " })
}
$mtime = @{}
function Get-MTime([string]$path) {
    if (-not $mtime.ContainsKey($path)) {
        $mtime[$path] = if ([IO.File]::Exists($path)) { [IO.File]::GetLastWriteTimeUtc($path) } else { $null }
    }
    return $mtime[$path]
}
function Test-Stale($u) {
    if (-not (Test-Path $u.Obj) -or -not (Test-Path $u.Dep)) { return $true }
    $objTime = [IO.File]::GetLastWriteTimeUtc($u.Obj)
    $deps = Get-Deps $u.Dep
    if ($deps.Count -eq 0) { return $true }
    foreach ($d in $deps) {
        $t = Get-MTime $d
        if ($null -eq $t -or $t -gt $objTime) { return $true }
    }
    return $false
}
$stale = @($units | Where-Object { Test-Stale $_ })

Write-Host "Compiling $($stale.Count) of $($allSrcs.Count) source files ($Jobs jobs)..." -ForegroundColor Cyan

function Format-Arg([string]$a) { if ($a -match '[\s"]') { '"' + ($a -replace '"', '\"') + '"' } else { $a } }
$queue = New-Object System.Collections.Queue
foreach ($u in $stale) { $queue.Enqueue($u) }
$running = @()
$failed = @()
while ($queue.Count -gt 0 -or $running.Count -gt 0) {
    while ($queue.Count -gt 0 -and $running.Count -lt $Jobs) {
        $u = $queue.Dequeue()
        Remove-Item $u.Obj -Force -ErrorAction SilentlyContinue
        $extraCxx = if ($u.IsC) { @("-x", "c++") } else { @() }
        $cargs = $compileFlags + $extraCxx + @("-MMD", "-MF", $u.Dep, "-c", $u.Src, "-o", $u.Obj)
        $started = [DateTime]::UtcNow
        $p = Start-Process -FilePath $cxx -ArgumentList (($cargs | ForEach-Object { Format-Arg $_ }) -join " ") `
            -NoNewWindow -PassThru -RedirectStandardError $u.Log
        $null = $p.Handle   # keeps the exit code readable after the process ends
        $running += [pscustomobject]@{ P = $p; U = $u; Started = $started }
    }
    Start-Sleep -Milliseconds 40
    $still = @()
    foreach ($r in $running) {
        if (-not $r.P.HasExited) { $still += $r; continue }
        $r.P.WaitForExit()
        $log = if (Test-Path $r.U.Log) { [IO.File]::ReadAllText($r.U.Log) } else { "" }
        if ($log.Trim()) { Write-Host $log.TrimEnd() }
        if ($r.P.ExitCode -ne 0 -or -not (Test-Path $r.U.Obj)) {
            $failed += $r.U.Rel
            Remove-Item $r.U.Obj -Force -ErrorAction SilentlyContinue
        } else {
            # The object counts as built when its compile STARTED: a source saved while
            # the compiler ran is newer than that and is compiled again next time.
            [IO.File]::SetLastWriteTimeUtc($r.U.Obj, $r.Started)
        }
        Remove-Item $r.U.Log -Force -ErrorAction SilentlyContinue
    }
    $running = $still
}
if ($failed.Count -gt 0) {
    Write-Error ("Build failed: " + $failed.Count + " file(s) did not compile: " + (($failed | Sort-Object) -join ", "))
    exit 1
}

if ($Standalone) {
    $exe = Join-Path $out $(if ($ReplayLayout) { "strat_re_replay.exe" } else { "strat_re.exe" })
    $resObj = $null
    New-Item -ItemType Directory -Force -Path $gen | Out-Null
    if (-not $zeroAsset) {
        $rcFile = Join-Path $root "src\res\strat.rc"
        $genRes = Join-Path $root "tools\scripts\gen_res.py"
        $resObjCandidate = Join-Path $gen "strat_res.o"
        if ((Test-Path $rcFile) -and $windresTool) {
            Write-Host "Compiling resources: src\res\strat.rc..." -ForegroundColor Cyan
            & $windresTool --include-dir (Split-Path $rcFile -Parent) $rcFile -O coff -o $resObjCandidate
            if ($LASTEXITCODE -eq 0) {
                $resObj = $resObjCandidate
            } else {
                Write-Warning "windres failed (exit $LASTEXITCODE); falling back to gen_res.py --coff"
            }
        }
        if (-not $resObj -and (Test-Path $genRes)) {
            Write-Host "Generating resources via gen_res.py --coff..." -ForegroundColor Cyan
            & python $genRes --coff $resObjCandidate
            if ($LASTEXITCODE -ne 0) {
                Write-Error "gen_res.py --coff failed with exit code $LASTEXITCODE"
                exit 1
            }
            $resObj = $resObjCandidate
        }
    }
    # Linker script (TASKS.md HC9): the linker's own default script with three sections put in
    # front of .text at the 1998 virtual addresses (.o_resv=0x00401000, .o_rdata=0x0053b000,
    # .o_data=0x0053f000). In zero-asset builds all three are NOLOAD (0 bytes stored on disk)
    # and populated at runtime from the user's own strat.exe by Strat_LoadRuntimeImage().
    $ldScript = Join-Path $gen "standalone.ld"
    $ldDefault = & $ldTool --verbose
    $marks = @(0..($ldDefault.Count - 1) | Where-Object { $ldDefault[$_] -match '^=====' })
    if ($marks.Count -lt 2) { Write-Error "ld --verbose printed no linker script"; exit 1 }
    $ldBody = $ldDefault[($marks[0] + 1)..($marks[-1] - 1)]
    $textAt = @(0..($ldBody.Count - 1) | Where-Object { $ldBody[$_] -match '^\s+\.text\s+__image_base__' })
    if ($textAt.Count -ne 1) { Write-Error "default linker script: .text line not found"; exit 1 }
    $ldNew = @($ldBody[0..($textAt[0] - 1)]) + @(
        '  .o_resv __image_base__ + __section_alignment__ (NOLOAD) : { KEEP(*(.o_resv)) }',
        '  .o_rdata 0x0053b000 : { KEEP(*(.o_rdata)) }',
        '  .o_data 0x0053f000 : { KEEP(*(.o_data)) }',
        $(if ($ReplayLayout) { '  .text 0x60000000 :' } else { '  .text BLOCK(__section_alignment__) :' })
    ) + @($ldBody[($textAt[0] + 1)..($ldBody.Count - 1)])
    [IO.File]::WriteAllLines($ldScript, [string[]]$ldNew, (New-Object Text.UTF8Encoding($false)))

    # Drop MinGW's automatic default-manifest.o (RT_MANIFEST asInvoker): original/strat.exe has no
    # manifest and relies on Windows UAC Registry Virtualization for stock HKLM reads/writes when
    # RegistryRedirect=0; a manifest disables virtualization and breaks HKLM parity (also removes
    # the 1 extra RT_MANIFEST resource in verify_image.py).
    $noManifestSpec = Join-Path $gen "no_manifest.specs"
    $specLines = @(
        '*endfile:',
        '%{mdaz-ftz:crtfastmath.o%s;Ofast|ffast-math|funsafe-math-optimizations:%{!shared:%{!mno-daz-ftz:crtfastmath.o%s}}} %{fvtable-verify=none:%s; fvtable-verify=preinit:vtv_end.o%s; fvtable-verify=std:vtv_end.o%s} crtend.o%s',
        ''
    )
    [IO.File]::WriteAllLines($noManifestSpec, [string[]]$specLines, (New-Object Text.UTF8Encoding($false)))

    $smackDef = Join-Path $root "tools\standalone_defs\smackw32.def"
    $smackLib = Join-Path $gen "libsmackw32.a"
    & $dlltoolTool -U -d $smackDef -l $smackLib
    if ($LASTEXITCODE -ne 0) {
        Write-Error "dlltool failed for $smackDef with exit code $LASTEXITCODE"
        exit 1
    }

    Write-Host "Linking $($units.Count) objects into $(Split-Path $exe -Leaf) ($(if ($zeroAsset) { 'zero-asset' } else { 'legacy-embedded' }))..." -ForegroundColor Cyan
    $linkArgs = @(
        "-mwindows",
        "-specs=$noManifestSpec",
        "-Wl,-T,$ldScript",
        "-Wl,--image-base=0x400000",
        "-Wl,--disable-dynamicbase",
        "-Wl,--disable-reloc-section",
        "-g",
        "-static",
        "-static-libgcc",
        "-static-libstdc++",
        "-Wl,--disable-stdcall-fixup",
        "-Wl,--kill-at",
        "-o", $exe
    ) + @($units | ForEach-Object { $_.Obj }) + $(if ($resObj) { @($resObj) } else { @() }) + @(
        "-luser32", "-lgdi32", "-lwinmm", "-lole32", "-ladvapi32",
        "-lcomctl32", "-lddraw", "-ldsound", "-ldplayx", $smackLib
    )

    & $cxx @linkArgs
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Standalone link failed with exit code $LASTEXITCODE"
        exit 1
    }
    if ($hasReData -and (Test-Path (Join-Path $root "tools\scripts\check_refunc_abi.py"))) {
        Write-Host "Checking RE_FUNC calling conventions..." -ForegroundColor Cyan
        $abi = & python (Join-Path $root "tools\scripts\check_refunc_abi.py")
        if ($LASTEXITCODE -ne 0) {
            $abi | Write-Host
            Write-Error "RE_FUNC ABI check failed with exit code $LASTEXITCODE"
            exit 1
        }
        $abi | Select-Object -Last 5 | Write-Host
    }
    Write-Host "Built successfully: $exe (standalone: game\ not touched)" -ForegroundColor Green
    exit 0
}

$dll = Join-Path $out "dinput.dll"
Write-Host "Linking $($units.Count) objects..." -ForegroundColor Cyan
# (The link always runs, also when nothing was compiled: it takes a few seconds and keeps
# the DLL right after a failed or interrupted link.)
$linkArgs = @(
    "-shared",
    "-g",
    "-static",
    "-static-libgcc",
    "-static-libstdc++",
    "-Wl,--disable-stdcall-fixup",
    "-Wl,--kill-at",
    "-o", $dll
) + @($units | ForEach-Object { $_.Obj }) + @("-luser32", "-lgdi32", "-lwinmm", "-lole32", "-ladvapi32")

& $cxx @linkArgs

if ($LASTEXITCODE -eq 0) {
    # Debug info out of the DLL that ships (review 2026-11-09, 3.5): it was 8 of the 9.7 MB.
    # build\dinput.dll.debug keeps it; tools\scripts\dlladdr.py resolves the "dll+offset"
    # addresses of strat_re.log with it. The .debug file belongs to this build only.
    $dbg = Join-Path $out "dinput.dll.debug"
    & $objcopyTool --only-keep-debug $dll $dbg
    if ($LASTEXITCODE -eq 0) { & $objcopyTool --strip-debug "--add-gnu-debuglink=$dbg" $dll }
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Splitting the debug info failed with exit code $LASTEXITCODE"
        exit 1
    }
    # Calling conventions of the RE_FUNC call types against the callee's RET n in the asm
    # (review 2026-11-09, 3.5). A mismatch leaves ESP off in the rebuilt caller.
    if ($hasReData -and (Test-Path (Join-Path $root "tools\scripts\check_refunc_abi.py"))) {
        Write-Host "Checking RE_FUNC calling conventions..." -ForegroundColor Cyan
        $abi = & python (Join-Path $root "tools\scripts\check_refunc_abi.py")
        if ($LASTEXITCODE -ne 0) {
            $abi | Write-Host
            Write-Error "RE_FUNC ABI check failed with exit code $LASTEXITCODE"
            exit 1
        }
        $abi | Select-Object -Last 5 | Write-Host
    }
    if ($lane -or -not (Test-Path (Join-Path $game "strat.exe"))) {
        Write-Host "Built successfully: $(Join-Path $out 'dinput.dll') (game\ not touched)" -ForegroundColor Green
        exit 0
    }
    # Only the test copy in game\ - never a strat.exe running from the user's real install.
    $gameExe = (Resolve-Path (Join-Path $game "strat.exe")).Path
    $stratProc = Get-Process strat -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $gameExe }
    if ($stratProc) {
        Write-Host "Closing running strat.exe to replace dinput.dll..." -ForegroundColor Yellow
        $stratProc | Stop-Process -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 500
    }
    Copy-Item (Join-Path $out "dinput.dll") (Join-Path $game "dinput.dll") -Force
    Copy-Item $dbg (Join-Path $game "dinput.dll.debug") -Force
    Write-Host "Built successfully: build\dinput.dll -> game\dinput.dll" -ForegroundColor Green
} else {
    Write-Error "Build failed with exit code $LASTEXITCODE"
}
