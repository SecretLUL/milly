# Veroeffentlicht eine neue Version von Milly fuer Freunde (und optional auf einem eigenen Server/NAS):
#   1. Prueft den geheimen Signatur-Schluessel (liegt ausserhalb des Repos unter %USERPROFILE%\.milly\).
#      Gibt es noch keinen, wird er einmalig erzeugt und sein oeffentlicher Teil in client\update_key.h
#      eingetragen (danach wird neu gebaut, damit der Schluessel in Milly.exe steckt).
#   2. Baut die Release-Version (tools\build.bat release).
#   3. Packt und unterschreibt das Paket (output\Milly_Koop\ und output\Milly_Koop.zip).
#   4. Mit -AufNas: baut den Linux-Server (mit -OhneTests ohne Linux-Kern-Tests) und spielt Server + Update-Paket auf das konfigurierte NAS (tools\nas_local.psd1).
#
# Aufruf:
#   powershell -ExecutionPolicy Bypass -File tools\publish.ps1
#   powershell -ExecutionPolicy Bypass -File tools\publish.ps1 -AufNas
param(
    [string]$Schluessel = (Join-Path $env:USERPROFILE '.milly\update_schluessel.key'),
    [string]$StandardServer = '',
    [int]$StandardPort = 0,
    [UInt64]$Stand = 0,
    [string]$Version = '',
    [switch]$AufNas,
    [switch]$AllesFrei,
    [switch]$KeinBau,
    [switch]$OhneTests
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot 'nas_config.ps1')
$nasKonfig = LadeNasKonfig
$StandardServer = WertOderKonfig $StandardServer $nasKonfig 'StandardServer' ''
$StandardPort = ZahlOderKonfig $StandardPort $nasKonfig 'Port' 27015
if ($StandardServer -eq '' -and $AufNas) {
    throw 'StandardServer fehlt. Bitte in tools\nas_local.psd1 setzen oder -StandardServer angeben.'
}
$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel

$werkzeugExe = Join-Path $wurzel 'build\release\bin\milly.exe'
$kopfDatei = Join-Path $wurzel 'client\update_key.h'

if (-not $KeinBau -or -not (Test-Path $werkzeugExe)) {
    Write-Host '=== 1. Release bauen ==='
    & (Join-Path $wurzel 'tools\build.bat') release --ohne-nas
    if ($LASTEXITCODE -ne 0) { throw 'Bauen fehlgeschlagen.' }
}

if (-not (Test-Path $Schluessel)) {
    Write-Host '=== Schluesselpaar erstmals erzeugen ==='
    $schluesselDir = Split-Path -Parent $Schluessel
    if ($schluesselDir -ne '' -and -not (Test-Path $schluesselDir)) {
        New-Item -ItemType Directory -Force $schluesselDir | Out-Null
    }
    & $werkzeugExe --update-schluessel-erzeugen $Schluessel --update-kopf $kopfDatei
    if ($LASTEXITCODE -ne 0) { throw 'Schluessel konnte nicht erzeugt werden.' }
    Write-Host '=== Neu bauen, damit der oeffentliche Schluessel in Milly.exe steckt ==='
    & (Join-Path $wurzel 'tools\build.bat') release --ohne-nas
    if ($LASTEXITCODE -ne 0) { throw 'Neubau nach Schluessel-Erzeugung fehlgeschlagen.' }
    Write-Host "WICHTIG: Den geheimen Schluessel bitte sichern: $Schluessel"
}

if ($Stand -eq 0) { $Stand = [UInt64](Get-Date -Format 'yyyyMMddHHmm') }
if ($Version -eq '') { $Version = Get-Date -Format 'dd.MM.yyyy HH:mm' }

Write-Host "=== 2. Paket packen und unterschreiben (Stand $Stand, $Version) ==="
& (Join-Path $PSScriptRoot 'coop_package_build.ps1') `
    -StandardServer $StandardServer `
    -StandardPort $StandardPort `
    -Schluessel $Schluessel `
    -Stand $Stand `
    -Version $Version
if ($LASTEXITCODE -ne 0) { throw 'Paket bauen fehlgeschlagen.' }

if ($AufNas) {
    Write-Host '=== 3. Koop-Server + Update-Paket auf das NAS spielen ==='
    $nasArgs = @{
        UpdateOrdner = (Join-Path $wurzel 'output\Milly_Koop')
        Port         = $StandardPort
    }
    if ($AllesFrei) { $nasArgs['AllesFrei'] = $true }
    if ($OhneTests) { $nasArgs['OhneTests'] = $true }
    & (Join-Path $PSScriptRoot 'nas_coop_server.ps1') @nasArgs
    if ($LASTEXITCODE -ne 0) { throw 'NAS-Deployment fehlgeschlagen.' }
}

Write-Host ''
Write-Host "FERTIG: Stand $Stand ($Version)"
Write-Host "  Paket fuer Freunde: output\Milly_Koop.zip"
if (-not $AufNas) {
    Write-Host "  Hinweis: Auf das NAS wurde nichts aufgespielt (dafuer -AufNas angeben)."
}
