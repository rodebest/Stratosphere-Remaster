# Compiles and runs the Milestone 5 unit tests with the bundled 32-bit MinGW g++
# (the same toolchain build.ps1 uses; no second build system involved).
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$cxx = Join-Path $root "tools\mingw32\bin\g++.exe"
if (-not (Test-Path $cxx)) {
    $candidates = @()
    if ($env:STRAT_MINGW32_BIN) { $candidates += (Join-Path $env:STRAT_MINGW32_BIN "g++.exe") }
    $c32 = Get-Command "i686-w64-mingw32-g++" -ErrorAction SilentlyContinue
    if ($c32) { $candidates += $c32.Source }
    $ca = Get-Command "g++" -ErrorAction SilentlyContinue
    if ($ca) { $candidates += $ca.Source }
    $cxx = $null
    foreach ($cand in $candidates) {
        if ((Test-Path $cand) -and ((& $cand -dumpmachine 2>$null) -match '^(i[3-6]86|mingw32)')) {
            $cxx = $cand; break
        }
    }
    if (-not $cxx) { Write-Error "32-bit MinGW-w64 (i686) g++ not found"; exit 1 }
}
$out = Join-Path $root "build"

if (-not (Test-Path $out)) { New-Item -ItemType Directory -Path $out | Out-Null }

& $cxx -O1 -g -std=gnu++17 -Wall -fno-exceptions -fno-rtti -static -static-libgcc -static-libstdc++ `
    -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-aggressive-loop-optimizations `
    -o (Join-Path $out "unit_tests.exe") `
    (Join-Path $root "tests\unit_tests.cpp") `
    (Join-Path $root "src\core\config.cpp") `
    (Join-Path $root "src\core\re.cpp")

if ($LASTEXITCODE -ne 0) { Write-Error "test build failed with exit code $LASTEXITCODE" }

& (Join-Path $out "unit_tests.exe")
if ($LASTEXITCODE -ne 0) { Write-Error "unit tests failed with exit code $LASTEXITCODE" }
