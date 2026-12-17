<#
.SYNOPSIS
    Builds the Norse-mythos themed Hela installer with Inno Setup.

.DESCRIPTION
    Converts the generated PNG wizard artwork (assets/installer/*.png) into the BMP
    bitmaps Inno Setup expects, locates ISCC.exe, and compiles installer/hela.iss.
    The resulting dist/hela-<version>-setup.exe is what the in-app auto-updater
    downloads and runs in silent update mode.

.PARAMETER Version
    Release version. A leading 'v' (e.g. v0.2.0 from a git tag) is trimmed.

.PARAMETER IsccPath
    Explicit path to ISCC.exe. Auto-detected when omitted.

.PARAMETER SkipImages
    Skip PNG->BMP artwork conversion (the installer then falls back to stock art).
#>
param(
    [string]$Version = "0.2.0",
    [string]$IsccPath = "",
    [switch]$SkipImages
)

$ErrorActionPreference = 'Stop'

$InstallerDir = $PSScriptRoot
$RepoRoot = Split-Path -Parent $InstallerDir
$Version = $Version.TrimStart('v', 'V')
if ([string]::IsNullOrWhiteSpace($Version)) { $Version = "0.2.0" }

Write-Host "== Hela installer build (version $Version) ==" -ForegroundColor Cyan

$ExePath = Join-Path $RepoRoot "build\windows-ninja\hela.exe"
if (-not (Test-Path $ExePath)) {
    throw "hela.exe not found at $ExePath. Run scripts/build.ps1 first."
}

# --- Convert themed wizard artwork PNG -> BMP ---------------------------------
if (-not $SkipImages) {
    try {
        Add-Type -AssemblyName System.Drawing
        $pairs = @(
            @{ Png = "wizard-side.png";  Bmp = "wizard-side.bmp"  },
            @{ Png = "wizard-small.png"; Bmp = "wizard-small.bmp" }
        )
        foreach ($pair in $pairs) {
            $src = Join-Path $RepoRoot ("assets\installer\" + $pair.Png)
            $dst = Join-Path $InstallerDir $pair.Bmp
            if (Test-Path $src) {
                $img = [System.Drawing.Image]::FromFile($src)
                try { $img.Save($dst, [System.Drawing.Imaging.ImageFormat]::Bmp) }
                finally { $img.Dispose() }
                Write-Host "  artwork: $($pair.Png) -> $($pair.Bmp)" -ForegroundColor DarkGray
            } else {
                Write-Warning "  artwork missing: $src (installer will use stock art)"
            }
        }
    } catch {
        Write-Warning "Could not convert wizard artwork: $($_.Exception.Message)"
    }
}

# --- Locate ISCC.exe ----------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($IsccPath)) {
    $candidates = @()
    $pf86 = ${env:ProgramFiles(x86)}
    if ($pf86) { $candidates += (Join-Path $pf86 "Inno Setup 6\ISCC.exe") }
    if ($env:ProgramFiles) { $candidates += (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe") }
    $onPath = Get-Command "iscc.exe" -ErrorAction SilentlyContinue
    if ($onPath) { $candidates += $onPath.Source }
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate)) { $IsccPath = $candidate; break }
    }
}

if ([string]::IsNullOrWhiteSpace($IsccPath) -and $env:CI) {
    Write-Host "  Inno Setup not found; installing via Chocolatey..." -ForegroundColor Yellow
    choco install innosetup -y --no-progress | Out-Null
    $pf86 = ${env:ProgramFiles(x86)}
    if ($pf86) {
        $retry = Join-Path $pf86 "Inno Setup 6\ISCC.exe"
        if (Test-Path $retry) { $IsccPath = $retry }
    }
}

if ([string]::IsNullOrWhiteSpace($IsccPath) -or -not (Test-Path $IsccPath)) {
    throw "ISCC.exe not found. Install Inno Setup 6 or pass -IsccPath <path>."
}

Write-Host "  ISCC: $IsccPath" -ForegroundColor DarkGray

# --- Compile the installer ----------------------------------------------------
$script = Join-Path $InstallerDir "hela.iss"
& $IsccPath "/DMyAppVersion=$Version" $script
if ($LASTEXITCODE -ne 0) {
    throw "Inno Setup compilation failed with exit code $LASTEXITCODE."
}

$Output = Join-Path $RepoRoot ("dist\hela-$Version-setup.exe")
if (Test-Path $Output) {
    Write-Host "== Installer ready: $Output ==" -ForegroundColor Green
} else {
    Write-Host "== Installer build finished (check dist\) ==" -ForegroundColor Green
}
