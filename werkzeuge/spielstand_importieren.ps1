# Importiert eine bestehende lokale spielstand.toml (und optional bauten.toml)
# direkt in ein bereits registriertes Online-Konto auf dem eigenen Server/NAS.
#
# Aufruf:
#   powershell -ExecutionPolicy Bypass -File werkzeuge\spielstand_importieren.ps1 -Spieler MeinName
#   powershell -ExecutionPolicy Bypass -File werkzeuge\spielstand_importieren.ps1 -Spieler Freund -Spielstand pfad\spielstand.toml -Bauten pfad\bauten.toml
param(
    [Parameter(Mandatory = $true)]
    [string]$Spieler,
    [string]$Spielstand = 'spielstand.toml',
    [string]$Bauten = 'bauten.toml',
    [string]$Nas = '',
    [string]$Konto = '',
    [string]$StackOrdner = '',
    [string]$Schluessel = (Join-Path $env:USERPROFILE '.ssh\id_ed25519')
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot 'nas_konfig.ps1')
$nasKonfig = LadeNasKonfig
$Nas = WertOderKonfig $Nas $nasKonfig 'Nas' ''
$Konto = WertOderKonfig $Konto $nasKonfig 'Konto' ''
$StackOrdner = WertOderKonfig $StackOrdner $nasKonfig 'StackOrdner' '/opt/milly'
if ($Nas -eq '' -or $Konto -eq '') {
    Write-Host 'FEHLER: Server-Zugangsdaten fehlen (werkzeuge\nas_lokal.psd1 anlegen oder -Nas / -Konto angeben).'
    exit 2
}

if (-not (Test-Path $Spielstand)) {
    Write-Host "FEHLER: Spielstand nicht gefunden: $Spielstand"
    exit 2
}

$ziel = "$Konto@$Nas"
$sshOptionen = @('-i', $Schluessel, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR')
$scpOptionen = @('-O') + $sshOptionen

Write-Host "=== Spielstand kopieren & in Konto '$Spieler' importieren ==="
& scp @scpOptionen (Resolve-Path $Spielstand).Path "${ziel}:${StackOrdner}/daten/_import_spielstand.toml"
$hatBauten = ($Bauten -ne '') -and (Test-Path $Bauten)
if ($hatBauten) {
    & scp @scpOptionen (Resolve-Path $Bauten).Path "${ziel}:${StackOrdner}/daten/_import_bauten.toml"
}

$bautenArg = if ($hatBauten) { '--import-bauten /app/daten/_import_bauten.toml' } else { '' }
$cmd = "docker exec milly-server /app/milly_server --werte /app/werte --daten /app/daten --importiere-konto '$Spieler' --import-spielstand /app/daten/_import_spielstand.toml $bautenArg && rm -f ${StackOrdner}/daten/_import_spielstand.toml ${StackOrdner}/daten/_import_bauten.toml"
& ssh @sshOptionen $ziel $cmd
if ($LASTEXITCODE -ne 0) {
    & ssh @sshOptionen $ziel "rm -f ${StackOrdner}/daten/_import_spielstand.toml ${StackOrdner}/daten/_import_bauten.toml" | Out-Null
    Write-Host 'FEHLER beim Importieren (existiert das Konto bereits? Zuerst im Spiel registrieren).'
    exit 1
}
Write-Host "FERTIG: Spielstand erfolgreich in Online-Konto '$Spieler' importiert!"
