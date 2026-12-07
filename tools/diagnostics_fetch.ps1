# Holt anonyme Absturz- und Freeze-Berichte vom eigenen Server/NAS (<StackOrdner>/daten/diagnostics)
# nach output\nas_diagnose\ und zeigt eine uebersichtliche deutsche Zusammenfassung.
# (Zugangsdaten aus tools\nas_local.psd1.)
#
# Aufruf:
#   powershell -ExecutionPolicy Bypass -File tools\diagnostics_fetch.ps1
#   powershell -ExecutionPolicy Bypass -File tools\diagnostics_fetch.ps1 -Anzahl 30 -ZeigeNeuesten
#   powershell -ExecutionPolicy Bypass -File tools\diagnostics_fetch.ps1 -NurListe
#   powershell -ExecutionPolicy Bypass -File tools\diagnostics_fetch.ps1 -LoescheAufNas
param(
    [string]$Nas = '',
    [string]$Konto = '',
    [string]$Schluessel = (Join-Path $env:USERPROFILE '.ssh\id_ed25519'),
    [string]$StackOrdner = '',
    [int]$Anzahl = 20,
    [switch]$NurListe,
    [switch]$ZeigeNeuesten,
    [switch]$LoescheAufNas
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot 'nas_config.ps1')
$nasKonfig = LoadNasConfig
$Nas = ValueOrConfig $Nas $nasKonfig 'Nas' ''
$Konto = ValueOrConfig $Konto $nasKonfig 'Account' ''
$StackOrdner = ValueOrConfig $StackOrdner $nasKonfig 'StackDir' '/opt/milly'
if ($Nas -eq '' -or $Konto -eq '') {
    Write-Host 'FEHLER: NAS-Zugangsdaten fehlen (tools\nas_local.psd1 anlegen oder -Nas / -Konto angeben).' -ForegroundColor Red
    exit 2
}
$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel

$ziel = "$Konto@$Nas"
$sshOptionen = @('-i', $Schluessel, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR')
$scpOptionen = @('-O') + $sshOptionen
# nas_coop_server.ps1 mounts ./daten:/app/daten; fall back to ./data/diagnostics if only that exists.
$remoteOrdnerPrimary = "$StackOrdner/daten/diagnostics"
$remoteOrdnerFallback = "$StackOrdner/data/diagnostics"
$remoteOrdner = $remoteOrdnerPrimary
$lokalOrdner = Join-Path $wurzel 'output\nas_diagnose'

if (-not (Test-Path $Schluessel)) {
    Write-Host "FEHLER: SSH-KeyFile nicht gefunden: $Schluessel" -ForegroundColor Red
    exit 2
}

Write-Host "=== Frage anonyme Diagnoseberichte auf NAS ab ($ziel`:$remoteOrdnerPrimary) ===" -ForegroundColor Cyan
$listeSkript = @"
if [ -d "$remoteOrdnerPrimary" ]; then
    DIR="$remoteOrdnerPrimary"
elif [ -d "$remoteOrdnerFallback" ]; then
    DIR="$remoteOrdnerFallback"
else
    echo "KEIN_ORDNER"
    exit 0
fi
echo "ORDNER=`$DIR"
cd "`$DIR" || exit 1
ls -1t *.txt 2>/dev/null | head -n $Anzahl || true
"@
$listeSkript = $listeSkript -replace "`r`n", "`n"
$dateienRaw = $listeSkript | & ssh @sshOptionen $ziel 'sh -s'
if ($LASTEXITCODE -ne 0) {
    Write-Host 'FEHLER: SSH-Abfrage auf dem NAS fehlgeschlagen.' -ForegroundColor Red
    exit 2
}

$dateien = @()
foreach ($z in $dateienRaw) {
    $t = [string]$z
    $t = $t.Trim()
    if ($t -eq 'KEIN_ORDNER') {
        Write-Host 'Auf dem NAS liegt noch kein Diagnose-Ordner (noch keine Berichte empfangen).' -ForegroundColor Yellow
        exit 0
    }
    if ($t.StartsWith('ORDNER=')) {
        $remoteOrdner = $t.Substring(7).Trim()
        continue
    }
    if ($t -match '^[A-Za-z0-9_.-]+\.txt$') {
        $dateien += $t
    }
}

if ($dateien.Count -eq 0) {
    Write-Host 'Keine Diagnoseberichte auf dem NAS vorhanden.' -ForegroundColor Green
    exit 0
}

Write-Host ("Gefundene Berichte (neueste zuerst, max $Anzahl): $($dateien.Count)") -ForegroundColor Green
if ($NurListe) {
    foreach ($d in $dateien) { Write-Host "  - $d" }
    exit 0
}

New-Item -ItemType Directory -Force $lokalOrdner | Out-Null
$neuGeladen = 0
foreach ($d in $dateien) {
    $zielPfad = Join-Path $lokalOrdner $d
    if (-not (Test-Path $zielPfad)) {
        & scp @scpOptionen "${ziel}:${remoteOrdner}/${d}" $zielPfad
        if ($LASTEXITCODE -ne 0) {
            Write-Host "WARNUNG: Konnte $d nicht herunterladen." -ForegroundColor Yellow
        } else {
            $neuGeladen++
        }
    }
}

Write-Host "Lokal unter output\nas_diagnose\: $($dateien.Count) gesamt ($neuGeladen neu geladen)." -ForegroundColor Cyan
Write-Host ''
Write-Host '--- Uebersicht ---' -ForegroundColor Cyan

function LeseFeld([string[]]$zeilen, [string]$praefix) {
    foreach ($z in $zeilen) {
        if ($z.StartsWith($praefix)) { return $z.Substring($praefix.Length).Trim() }
    }
    return ''
}

foreach ($d in $dateien) {
    $pfad = Join-Path $lokalOrdner $d
    if (-not (Test-Path $pfad)) { continue }
    $zeilen = Get-Content -Encoding UTF8 $pfad
    $typ = LeseFeld $zeilen 'type ='
    $utc = LeseFeld $zeilen 'received_utc ='
    $ver = LeseFeld $zeilen 'version ='
    # Parse English report labels (v2.0+) with fallback to legacy German labels.
    $grund = LeseFeld $zeilen 'Error:'
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Freeze type:' }
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Source:' }
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Possible causes:' }
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Fehler:' }
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Freeze-Art:' }
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Quelle:' }
    if ($grund -eq '') { $grund = '(ohne Detailzeile)' }
    $kontext = LeseFeld $zeilen 'Context:'
    if ($kontext -eq '') { $kontext = LeseFeld $zeilen 'Kontext:' }
    $phase = ''
    if ($kontext -match 'Phase=([^\s|]+)') { $phase = $Matches[1] }
    $topFrame = ''
    foreach ($z in $zeilen) {
        if ($z -match '^\s*0\s+(.+)$') {
            $topFrame = $Matches[1].Trim()
            break
        }
    }
    Write-Host ("[$utc]  typ=$typ  ($d)") -ForegroundColor White
    Write-Host ("   Version: $ver | Phase: $(if ($phase) { $phase } else { '?' })") -ForegroundColor Gray
    Write-Host ("   Grund:   $grund") -ForegroundColor Yellow
    if ($topFrame -ne '') {
        Write-Host ("   Stelle:  $topFrame") -ForegroundColor DarkCyan
    }
}

if ($ZeigeNeuesten) {
    $neueste = Join-Path $lokalOrdner $dateien[0]
    if (Test-Path $neueste) {
        Write-Host ''
        Write-Host "=== Vollstaendiger Bericht: $($dateien[0]) ===" -ForegroundColor Cyan
        Get-Content -Raw -Encoding UTF8 $neueste | Write-Host
    }
}

if ($LoescheAufNas) {
    Write-Host ''
    Write-Host 'Loesche heruntergeladene Berichte auf dem NAS ...' -ForegroundColor Yellow
    $namenArgs = ($dateien | ForEach-Object { "'$_'" }) -join ' '
    $loeschSkript = "cd '$remoteOrdner' && rm -f -- $namenArgs"
    & ssh @sshOptionen $ziel $loeschSkript
    if ($LASTEXITCODE -ne 0) {
        Write-Host 'FEHLER beim Loeschen auf dem NAS.' -ForegroundColor Red
        exit 1
    }
    Write-Host "$($dateien.Count) Bericht(e) auf dem NAS geloescht." -ForegroundColor Green
}
