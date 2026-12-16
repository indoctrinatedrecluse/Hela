[CmdletBinding()]
param(
    [switch]$Run,

    [Alias('skip-tests')]
    [switch]$SkipTests
)

$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RepoRoot 'build\windows-ninja'
$IconPng  = Join-Path $RepoRoot 'assets\hela_icon.png'
$IconIco  = Join-Path $RepoRoot 'assets\hela.ico'
$IconRc   = Join-Path $RepoRoot 'assets\hela.rc'

Write-Host "[Hela Build] Repository: $RepoRoot" -ForegroundColor Cyan

if (-not (Test-Path $IconIco) -or -not (Test-Path $IconRc)) {
    throw "Missing Hela app icon assets ($IconIco / $IconRc)."
}
Write-Host "[Hela Build] Verified Hela icon assets: $IconIco, $IconPng" -ForegroundColor DarkCyan

$VsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $VsWhere)) {
    throw "vswhere.exe not found at $VsWhere"
}

$VsPath = & $VsWhere -latest -products * -property installationPath
if (-not $VsPath) {
    throw "No Visual Studio installation found."
}
$VcVars = Join-Path $VsPath 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $VcVars)) {
    throw "vcvars64.bat not found at $VcVars"
}

$TestsFlag = if ($SkipTests) { 'OFF' } else { 'ON' }
Write-Host "[Hela Build] Configuring CMake (preset=windows-ninja, HELA_BUILD_TESTS=$TestsFlag)..." -ForegroundColor Cyan

$BuildCmd = "`"$VcVars`" && cmake --preset windows-ninja -DHELA_BUILD_TESTS=$TestsFlag && cmake --build --preset windows-ninja"
if (-not $SkipTests) {
    $BuildCmd += " && ctest --test-dir `"$BuildDir`" --output-on-failure"
} else {
    Write-Host "[Hela Build] Skipping tests (--skip-tests / -SkipTests)." -ForegroundColor Yellow
}

cmd /c $BuildCmd
if ($LASTEXITCODE -ne 0) {
    throw "Hela build or test step failed with exit code $LASTEXITCODE"
}

$ExePath = Join-Path $BuildDir 'hela.exe'
Write-Host "[Hela Build] Build succeeded: $ExePath" -ForegroundColor Green

if ($Run) {
    Write-Host "[Hela Build] Launching Hela (-Run)..." -ForegroundColor Cyan
    & $ExePath
}
