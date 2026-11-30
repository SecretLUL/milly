# NAS-Lasttest: Der Spielkern ohne Grafik laeuft auf dem
# Ziel-Server mit 50 Gegnern gleichzeitig. Bestanden, wenn kein Takt zu spaet fertig wird und
# das Programm unter 50 % eines Kerns braucht.
#
# Ablauf:
#   1. milly_server fuer Linux bauen (im Docker-Container, Debian 12)
#   2. Programm und Werte-Dateien per SSH auf den Server kopieren (Anmeldung nur mit
#      Schluessel; Zugangsdaten aus werkzeuge\nas_lokal.psd1).
#   3. Dort den Lasttest laufen lassen (ohne Docker)
#   4. Bericht zurueckholen: ergebnisse\nas\bericht.txt
#   5. Den Ordner ~/milly auf dem Server wieder loeschen (mit -Behalten bleibt er)
#
# Aufruf:  powershell -ExecutionPolicy Bypass -File werkzeuge\nas_lasttest.ps1 [-Dauer 600] [-Gegner 50]
param(
    [string]$Nas = '',
    [string]$Konto = '',
    [string]$Schluessel = (Join-Path $env:USERPROFILE '.ssh\id_ed25519'),
    [int]$Dauer = 600,
    [int]$Gegner = 50,
    [switch]$Behalten
)

# Fehler der aufgerufenen Programme (docker, ssh, scp) werden ueber $LASTEXITCODE geprueft.
# Mit 'Stop' wuerde PowerShell schon an harmlosen Warnungen von ssh abbrechen.
$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot 'nas_konfig.ps1')
$nasKonfig = LadeNasKonfig
$Nas = WertOderKonfig $Nas $nasKonfig 'Nas' ''
$Konto = WertOderKonfig $Konto $nasKonfig 'Konto' ''
if ($Nas -eq '' -or $Konto -eq '') {
    Write-Host 'FEHLER: Server-Zugangsdaten fehlen (werkzeuge\nas_lokal.psd1 anlegen oder -Nas / -Konto angeben).'
    exit 2
}
$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel
$aus = Join-Path $wurzel 'ergebnisse\nas'
New-Item -ItemType Directory -Force $aus | Out-Null
$ziel = "$Konto@$Nas"
$sshOptionen = @('-i', $Schluessel, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR')
# scp im klassischen Verfahren (-O) fuer maximale Kompatibilitaet mit aelteren SSH/SFTP-Servern.
$scpOptionen = @('-O') + $sshOptionen

function Schritt([string]$text) { Write-Host "=== $text ===" }

# --- 1. Linux-Programm bauen ---------------------------------------------------
Schritt 'milly_server fuer Linux bauen (Docker, Debian 12)'
docker info *> $null
if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER: Docker laeuft nicht. Bitte Docker Desktop starten.'; exit 2 }
docker build -q -t milly-linux (Join-Path $PSScriptRoot 'linux') | Out-Null
$befehl = 'cmake -S /quelle -B /bau -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_NUR_KERN=ON >/bau/cmake.log 2>&1 || { cat /bau/cmake.log; exit 1; }; ' +
          'cmake --build /bau --target milly_server && cp /bau/bin/milly_server /aus/milly_server && ldd /aus/milly_server || true'
docker run --rm -v "${wurzel}:/quelle:ro" -v milly-linux-bau:/bau -v "${aus}:/aus" milly-linux sh -c $befehl
if (-not (Test-Path (Join-Path $aus 'milly_server'))) { Write-Host 'FEHLER: Das Linux-Programm wurde nicht gebaut.'; exit 1 }

# --- 2. Verbindung pruefen und kopieren ------------------------------------------
Schritt "Verbindung zum NAS ($ziel)"
# Keine doppelten Anfuehrungszeichen im Befehl: Windows PowerShell 5.1 verschluckt sie.
$info = & ssh @sshOptionen $ziel 'uname -m; nproc; grep -m1 model.name /proc/cpuinfo; ldd --version | head -1; rm -rf ~/milly; mkdir -p ~/milly/werte' 2>&1 | Out-String
if ($LASTEXITCODE -ne 0) {
    Write-Host "FEHLER: Keine Verbindung per Schluessel moeglich:`n$info"
    Write-Host 'Bitte die Anleitung aus PLAN.md (Festlegungen fuer M3, NAS-Zugang) pruefen.'
    exit 2
}
Write-Host $info
$info | Set-Content -Encoding UTF8 (Join-Path $aus 'nas_info.txt')

Schritt 'Programm und Werte-Dateien kopieren'
& scp @scpOptionen (Join-Path $aus 'milly_server') "${ziel}:milly/milly_server"
if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Kopieren des Programms.'; exit 1 }
# Jede Datei einzeln und mit festem Zielnamen: Mit mehreren Quellen auf einmal legt das scp
# von Git die Dateien auf dem NAS mit dem ganzen Windows-Pfad als Namen ab.
foreach ($datei in (Get-ChildItem (Join-Path $wurzel 'werte') -Filter '*.toml')) {
    & scp @scpOptionen $datei.FullName "${ziel}:milly/werte/$($datei.Name)"
    if ($LASTEXITCODE -ne 0) { Write-Host "FEHLER beim Kopieren von $($datei.Name)."; exit 1 }
}

# --- 3. Lasttest auf dem NAS ------------------------------------------------------
Schritt "Lasttest auf dem NAS: $Gegner Gegner, $Dauer Sekunden"
& ssh @sshOptionen $ziel "cd ~/milly && chmod +x milly_server && ./milly_server --dauer $Dauer --gegner $Gegner --werte werte --ausgabe bericht.txt"
if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER: Der Lasttest ist auf dem NAS abgebrochen.'; exit 1 }

# --- 4. Bericht holen --------------------------------------------------------------
& scp @scpOptionen "${ziel}:milly/bericht.txt" (Join-Path $aus 'bericht.txt')

# --- 5. Aufraeumen ---------------------------------------------------------------
if (-not $Behalten) {
    Schritt 'Ordner ~/milly auf dem NAS wieder loeschen'
    & ssh @sshOptionen $ziel 'rm -rf ~/milly'
}
Write-Host ''
Write-Host "Bericht: ergebnisse\nas\bericht.txt"
Get-Content (Join-Path $aus 'bericht.txt')
