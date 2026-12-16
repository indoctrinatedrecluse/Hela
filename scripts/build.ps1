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

foreach ($Asset in @($IconIco, $IconRc, $IconPng)) {
    if (-not (Test-Path -LiteralPath $Asset)) {
        throw "Missing Hela app icon asset: $Asset"
    }
}
Write-Host "[Hela Build] Verified Hela icon assets: $IconIco, $IconRc, $IconPng" -ForegroundColor DarkCyan

# ---------------------------------------------------------------------------
# Visual Studio / MSVC toolchain
# ---------------------------------------------------------------------------
$VsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path -LiteralPath $VsWhere)) {
    throw "vswhere.exe not found at $VsWhere"
}

$VsPath = & $VsWhere -latest -products * -property installationPath
if (-not $VsPath) {
    throw "No Visual Studio installation found."
}
$VcVars = Join-Path $VsPath 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path -LiteralPath $VcVars)) {
    throw "vcvars64.bat not found at $VcVars"
}

# ---------------------------------------------------------------------------
# Vulkan (Raven's render backend)
# ---------------------------------------------------------------------------
# Raven compiles its Vulkan backend against the Vulkan *headers* only; the
# Vulkan loader (vulkan-1.dll) is opened at run time, so nothing is linked.
# Prefer an installed Vulkan SDK, then a previously fetched Khronos checkout,
# and otherwise let Raven download Vulkan-Headers with FetchContent.
function Find-VulkanIncludeDir {
    $SdkRoots = @()
    if ($env:VULKAN_SDK) {
        $SdkRoots += $env:VULKAN_SDK
    }
    # LunarG's default install root: newest SDK first.
    if (Test-Path -LiteralPath 'C:\VulkanSDK') {
        $SdkRoots += Get-ChildItem -LiteralPath 'C:\VulkanSDK' -Directory |
            Sort-Object -Property Name -Descending |
            ForEach-Object { $_.FullName }
    }
    foreach ($Root in $SdkRoots) {
        $Include = Join-Path $Root 'Include'
        if (Test-Path -LiteralPath (Join-Path $Include 'vulkan\vulkan.h')) {
            return $Include
        }
    }
    $Fetched = Join-Path $BuildDir '_deps\raven_vulkan_headers-src\include'
    if (Test-Path -LiteralPath (Join-Path $Fetched 'vulkan\vulkan.h')) {
        return $Fetched
    }
    return $null
}

$VulkanIncludeDir = Find-VulkanIncludeDir
if ($VulkanIncludeDir) {
    Write-Host "[Hela Build] Vulkan headers: $VulkanIncludeDir" -ForegroundColor DarkCyan
} else {
    Write-Host "[Hela Build] No Vulkan SDK detected; Raven will fetch the Khronos Vulkan-Headers with FetchContent." -ForegroundColor DarkYellow
}

$VulkanLoader = Join-Path $env:SystemRoot 'System32\vulkan-1.dll'
if (-not (Test-Path -LiteralPath $VulkanLoader)) {
    Write-Host "[Hela Build] Warning: vulkan-1.dll not found in $env:SystemRoot\System32; Hela's Vulkan backend needs a Vulkan-capable GPU driver at run time." -ForegroundColor Yellow
}

# ---------------------------------------------------------------------------
# Configure, build, test
# ---------------------------------------------------------------------------
$TestsFlag = if ($SkipTests) { 'OFF' } else { 'ON' }
Write-Host "[Hela Build] Configuring CMake (preset=windows-ninja, HELA_BUILD_TESTS=$TestsFlag)..." -ForegroundColor Cyan

# The steps run through a temporary batch file: it picks up the MSVC
# environment from vcvars64.bat and keeps the quoting identical whether the
# script is started from Windows PowerShell 5.1 or PowerShell 7.
$BuildBat = Join-Path ([System.IO.Path]::GetTempPath()) "hela-build-$PID.cmd"
$BatLines = @(
    '@echo off'
    "call `"$VcVars`""
    'if errorlevel 1 exit /b 1'
    "cd /d `"$RepoRoot`""
    'if errorlevel 1 exit /b 1'
    "cmake --preset windows-ninja `"-DHELA_BUILD_TESTS=$TestsFlag`" `"-DRAVEN_BACKEND_VULKAN=ON`" `"-DRAVEN_FETCH_VULKAN_HEADERS=ON`" `"-DRAVEN_VULKAN_INCLUDE_DIR=$VulkanIncludeDir`""
    'if errorlevel 1 exit /b 1'
    'cmake --build --preset windows-ninja'
    'if errorlevel 1 exit /b 1'
)
if (-not $SkipTests) {
    $BatLines += "ctest --test-dir `"$BuildDir`" --output-on-failure"
    $BatLines += 'if errorlevel 1 exit /b 1'
} else {
    Write-Host "[Hela Build] Skipping tests (--skip-tests / -SkipTests)." -ForegroundColor Yellow
}
$BatLines += 'exit /b 0'

$BuildExit = 1
try {
    Set-Content -LiteralPath $BuildBat -Value $BatLines -Encoding ASCII
    & cmd.exe /d /c $BuildBat
    $BuildExit = $LASTEXITCODE
} finally {
    Remove-Item -LiteralPath $BuildBat -Force -ErrorAction SilentlyContinue
}

if ($BuildExit -ne 0) {
    throw "Hela build or test step failed with exit code $BuildExit"
}

$ExePath = Join-Path $BuildDir 'hela.exe'
if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "Build finished but $ExePath was not produced."
}
Write-Host "[Hela Build] Build succeeded: $ExePath" -ForegroundColor Green

if ($Run) {
    Write-Host "[Hela Build] Launching Hela (-Run)..." -ForegroundColor Cyan
    & $ExePath
}
