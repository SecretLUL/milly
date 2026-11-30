# Baut den Windows-Wizard-Installer (Milly_Setup.exe) mit Inno Setup 6
# aus einem fertigen Spiel-Ordner (Standard: ergebnisse\Milly_Koop).
#
# Aufruf:
#   powershell -ExecutionPolicy Bypass -File werkzeuge\installer_bauen.ps1
#   powershell -ExecutionPolicy Bypass -File werkzeuge\installer_bauen.ps1 -QuellOrdner ergebnisse\Milly_Koop -Version 2026.11.30
param(
    [string]$QuellOrdner = '',
    [string]$AusgabeOrdner = '',
    [string]$AusgabeName = 'Milly_Setup',
    [string]$Version = ''
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$wurzel = Split-Path -Parent $PSScriptRoot
$installerDir = Join-Path $PSScriptRoot 'installer'
$issPfad = Join-Path $installerDir 'milly_setup.iss'

if ($QuellOrdner -eq '') {
    $QuellOrdner = Join-Path $wurzel 'ergebnisse\Milly_Koop'
} elseif (-not [System.IO.Path]::IsPathRooted($QuellOrdner)) {
    $QuellOrdner = Join-Path $wurzel $QuellOrdner
}

if ($AusgabeOrdner -eq '') {
    $AusgabeOrdner = Join-Path $wurzel 'ergebnisse'
} elseif (-not [System.IO.Path]::IsPathRooted($AusgabeOrdner)) {
    $AusgabeOrdner = Join-Path $wurzel $AusgabeOrdner
}

if ($Version -eq '') {
    $Version = Get-Date -Format 'yyyy.MM.dd'
}

if (-not (Test-Path (Join-Path $QuellOrdner 'Milly.exe'))) {
    throw "Im Quellordner fehlt Milly.exe: $QuellOrdner (zuerst werkzeuge\bauen.bat / koop_paket_bauen.ps1 ausfuehren)."
}

# ISCC.exe (Inno Setup 6) suchen
$iscc = $null
$cmd = Get-Command iscc -ErrorAction SilentlyContinue
if ($cmd) {
    $iscc = $cmd.Source
} else {
    $kandidaten = @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
        'C:\Program Files\Inno Setup 6\ISCC.exe'
    )
    foreach ($k in $kandidaten) {
        if (Test-Path $k) {
            $iscc = $k
            break
        }
    }
}

if (-not $iscc) {
    throw 'Inno Setup 6 (ISCC.exe) nicht gefunden. Bitte installieren mit: winget install --id JRSoftware.InnoSetup --exact'
}

# Wizard-Grafiken und Icon bei Bedarf erzeugen
$benoetigteGrafiken = @(
    'milly.ico',
    'wizard_seite.bmp',
    'wizard_seite_200.bmp',
    'wizard_kopf.bmp',
    'wizard_kopf_200.bmp'
)
$fehltGrafik = $false
foreach ($g in $benoetigteGrafiken) {
    if (-not (Test-Path (Join-Path $installerDir $g))) {
        $fehltGrafik = $true
        break
    }
}

if ($fehltGrafik) {
    Write-Host '=== Erzeuge Milly Wizard-Grafiken & Icon ==='
    & python (Join-Path $installerDir 'grafiken_erzeugen.py')
    if ($LASTEXITCODE -ne 0) { throw 'grafiken_erzeugen.py fehlgeschlagen.' }
}

if (-not (Test-Path $AusgabeOrdner)) {
    New-Item -ItemType Directory -Force $AusgabeOrdner | Out-Null
}

Write-Host "=== Kompiliere Installer ($AusgabeName.exe, Version $Version) ==="
& $iscc `
    "/DAppVersion=$Version" `
    "/DQuellOrdner=$QuellOrdner" `
    "/DAusgabeOrdner=$AusgabeOrdner" `
    "/DAusgabeName=$AusgabeName" `
    $issPfad

if ($LASTEXITCODE -ne 0) {
    throw "ISCC.exe fehlgeschlagen (Exit-Code $LASTEXITCODE)."
}

$fertigExe = Join-Path $AusgabeOrdner "$AusgabeName.exe"
if (-not (Test-Path $fertigExe)) {
    throw "Erwartete Installer-Datei fehlt: $fertigExe"
}

$groesseMb = [math]::Round((Get-Item $fertigExe).Length / 1MB, 2)
Write-Host "FERTIG: $fertigExe ($groesseMb MB)" -ForegroundColor Green
