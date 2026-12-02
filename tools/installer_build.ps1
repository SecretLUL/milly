# Builds the Windows wizard installer (Milly_Setup.exe) with Inno Setup 6
# from a prepared game package folder (default: output\Milly_Coop).
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\installer_build.ps1
#   powershell -ExecutionPolicy Bypass -File tools\installer_build.ps1 -SourceDir output\Milly_Coop -Version 2026.12.02
param(
    [string]$SourceDir = '',
    [string]$OutputDir = '',
    [string]$OutputName = 'Milly_Setup',
    [string]$Version = ''
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$rootDir = Split-Path -Parent $PSScriptRoot
$installerDir = Join-Path $PSScriptRoot 'installer'
$issPath = Join-Path $installerDir 'milly_setup.iss'

if ($SourceDir -eq '') {
    $SourceDir = Join-Path $rootDir 'output\Milly_Coop'
} elseif (-not [System.IO.Path]::IsPathRooted($SourceDir)) {
    $SourceDir = Join-Path $rootDir $SourceDir
}

if ($OutputDir -eq '') {
    $OutputDir = Join-Path $rootDir 'output'
} elseif (-not [System.IO.Path]::IsPathRooted($OutputDir)) {
    $OutputDir = Join-Path $rootDir $OutputDir
}

if ($Version -eq '') {
    $Version = Get-Date -Format 'yyyy.MM.dd'
}

if (-not (Test-Path (Join-Path $SourceDir 'Milly.exe'))) {
    throw "Milly.exe is missing in source folder: $SourceDir (run tools\build.bat / coop_package_build.ps1 first)."
}

# Locate ISCC.exe (Inno Setup 6)
$iscc = $null
$cmd = Get-Command iscc -ErrorAction SilentlyContinue
if ($cmd) {
    $iscc = $cmd.Source
} else {
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
        'C:\Program Files\Inno Setup 6\ISCC.exe'
    )
    foreach ($c in $candidates) {
        if (Test-Path $c) {
            $iscc = $c
            break
        }
    }
}

if (-not $iscc) {
    throw 'Inno Setup 6 (ISCC.exe) not found. Install via: winget install --id JRSoftware.InnoSetup --exact'
}

# Generate wizard graphics and icon if missing
$requiredGraphics = @(
    'milly.ico',
    'wizard_side.bmp',
    'wizard_side_200.bmp',
    'wizard_header.bmp',
    'wizard_header_200.bmp',
    'wizard_page_tasks_100.png',
    'wizard_page_tasks_125.png',
    'wizard_page_tasks_150.png',
    'wizard_page_tasks_200.png',
    'wizard_page_ready_100.png',
    'wizard_page_ready_125.png',
    'wizard_page_ready_150.png',
    'wizard_page_ready_200.png'
)
$missingGraphic = $false
foreach ($g in $requiredGraphics) {
    if (-not (Test-Path (Join-Path $installerDir $g))) {
        $missingGraphic = $true
        break
    }
}

if ($missingGraphic) {
    Write-Host '=== Generating Milly wizard graphics & icon ==='
    & python (Join-Path $installerDir 'graphics_generate.py')
    if ($LASTEXITCODE -ne 0) { throw 'graphics_generate.py failed.' }
}

if (-not (Test-Path $OutputDir)) {
    New-Item -ItemType Directory -Force $OutputDir | Out-Null
}

Write-Host "=== Compiling installer ($OutputName.exe, version $Version) ==="
& $iscc `
    "/DAppVersion=$Version" `
    "/DSourceDir=$SourceDir" `
    "/DOutputDir=$OutputDir" `
    "/DOutputName=$OutputName" `
    $issPath

if ($LASTEXITCODE -ne 0) {
    throw "ISCC.exe failed (exit code $LASTEXITCODE)."
}

$outputExe = Join-Path $OutputDir "$OutputName.exe"
if (-not (Test-Path $outputExe)) {
    throw "Expected installer file is missing: $outputExe"
}

$sizeMb = [math]::Round((Get-Item $outputExe).Length / 1MB, 2)
Write-Host "DONE: $outputExe ($sizeMb MB)" -ForegroundColor Green
