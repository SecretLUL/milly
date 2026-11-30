# Holt anonyme Absturz- und Freeze-Berichte vom eigenen Server/NAS (<StackOrdner>/daten/diagnose)
# nach ergebnisse\nas_diagnose\ und zeigt eine uebersichtliche deutsche Zusammenfassung.
# (Zugangsdaten aus werkzeuge\nas_lokal.psd1.)
#
# Aufruf:
#   powershell -ExecutionPolicy Bypass -File werkzeuge\diagnose_holen.ps1
#   powershell -ExecutionPolicy Bypass -File werkzeuge\diagnose_holen.ps1 -Anzahl 30 -ZeigeNeuesten
#   powershell -ExecutionPolicy Bypass -File werkzeuge\diagnose_holen.ps1 -NurListe
#   powershell -ExecutionPolicy Bypass -File werkzeuge\diagnose_holen.ps1 -LoescheAufNas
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
. (Join-Path $PSScriptRoot 'nas_konfig.ps1')
$nasKonfig = LadeNasKonfig
$Nas = WertOderKonfig $Nas $nasKonfig 'Nas' ''
$Konto = WertOderKonfig $Konto $nasKonfig 'Konto' ''
$StackOrdner = WertOderKonfig $StackOrdner $nasKonfig 'StackOrdner' '/opt/milly'
if ($Nas -eq '' -or $Konto -eq '') {
    Write-Host 'FEHLER: NAS-Zugangsdaten fehlen (werkzeuge\nas_lokal.psd1 anlegen oder -Nas / -Konto angeben).' -ForegroundColor Red
    exit 2
}
$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel

$ziel = "$Konto@$Nas"
$sshOptionen = @('-i', $Schluessel, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR')
$scpOptionen = @('-O') + $sshOptionen
$remoteOrdner = "$StackOrdner/daten/diagnose"
$lokalOrdner = Join-Path $wurzel 'ergebnisse\nas_diagnose'

if (-not (Test-Path $Schluessel)) {
    Write-Host "FEHLER: SSH-Schluessel nicht gefunden: $Schluessel" -ForegroundColor Red
    exit 2
}

Write-Host "=== Frage anonyme Diagnoseberichte auf NAS ab ($ziel`:$remoteOrdner) ===" -ForegroundColor Cyan
$listeSkript = @"
if [ ! -d "$remoteOrdner" ]; then
    echo "KEIN_ORDNER"
    exit 0
fi
cd "$remoteOrdner" || exit 1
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

Write-Host "Lokal unter ergebnisse\nas_diagnose\: $($dateien.Count) gesamt ($neuGeladen neu geladen)." -ForegroundColor Cyan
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
    $typ = LeseFeld $zeilen 'typ ='
    $utc = LeseFeld $zeilen 'empfangen_utc ='
    $ver = LeseFeld $zeilen 'version ='
    $grund = LeseFeld $zeilen 'Fehler:'
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Freeze-Art:' }
    if ($grund -eq '') { $grund = LeseFeld $zeilen 'Quelle:' }
    if ($grund -eq '') { $grund = '(ohne Detailzeile)' }
    $kontext = LeseFeld $zeilen 'Kontext:'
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
