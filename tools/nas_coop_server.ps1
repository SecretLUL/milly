# Baut den Linux-Koop-Server (milly_server) im Docker-Container (Debian 12)
# und richtet ihn ueber SSH als Docker-Compose-Stack auf einem Server/NAS ein
# (Standardwerte kommen aus der nicht getrackten Datei tools\nas_local.psd1).
#
# Sicherheitsmechanismen (26.11.2026):
#   - Protokoll-Schutz: Ohne -UpdateOrdner wird geprueft, ob NET_PROTOCOL_VERSION lokal und auf dem NAS
#     uebereinstimmen (sonst Schutzstopp mit Exit 4, damit Freunde nicht ausgesperrt werden).
#   - Backup vor Deploy: Der aktive Live-BuildNumber (milly_server, werte/, Compose-Dateien, ggf. update/,
#     Docker-Image) wird vor dem Tausch nach backup_vor_deploy/ gesichert.
#   - Staging-Upload: Neue Dateien landen zuerst in deploy_staging/ und werden erst nach vollstaendiger
#     Uebertragung sauber eingetauscht.
#   - Mehrstufiger Health-Check (8 s, 4 Pruefungen): Container muss stabil laufen (running, kein
#     Crash-Loop, RestartCount == 0) und /api/health muss ok=true liefern.
#   - Automatischer Rollback: Schlaegt Start oder Health-Check fehl, wird backup_vor_deploy/ automatisch
#     wiederhergestellt, der alte Container neu gestartet und mit Exit-Code != 0 abgebrochen.
#
# Aufruf:
#   powershell -ExecutionPolicy Bypass -File tools\nas_coop_server.ps1
#   powershell -ExecutionPolicy Bypass -File tools\nas_coop_server.ps1 -UpdateOrdner output\Milly_Koop
#   powershell -ExecutionPolicy Bypass -File tools\nas_coop_server.ps1 -AllesFrei
#   powershell -ExecutionPolicy Bypass -File tools\nas_coop_server.ps1 -Status
#   powershell -ExecutionPolicy Bypass -File tools\nas_coop_server.ps1 -Stopp
param(
    [string]$Nas = '',
    [string]$TailscaleIp = '',
    [string]$ShimIp = '',
    [string]$Konto = '',
    [string]$Schluessel = (Join-Path $env:USERPROFILE '.ssh\id_ed25519'),
    [string]$StackOrdner = '',
    [int]$Port = 0,
    [int]$ApiPort = 0,
    [int]$WebPort = 0,
    [string]$UpdateOrdner = '',
    [switch]$AllesFrei,
    [switch]$NurDeploy,
    [switch]$NoTests,
    [switch]$ForceProtocolChange,
    [switch]$Status,
    [switch]$Stopp
)

$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot 'nas_config.ps1')
$nasKonfig = LoadNasConfig
$Nas = ValueOrConfig $Nas $nasKonfig 'Nas' ''
$TailscaleIp = ValueOrConfig $TailscaleIp $nasKonfig 'TailscaleIp' ''
$ShimIp = ValueOrConfig $ShimIp $nasKonfig 'ShimIp' ''
$Konto = ValueOrConfig $Konto $nasKonfig 'Account' ''
$StackOrdner = ValueOrConfig $StackOrdner $nasKonfig 'StackDir' '/opt/milly'
$Port = IntOrConfig $Port $nasKonfig 'Port' 27015
$ApiPort = IntOrConfig $ApiPort $nasKonfig 'ApiPort' 8770
$WebPort = IntOrConfig $WebPort $nasKonfig 'WebPort' 8771
$CaddyDomain = ValueOrConfig '' $nasKonfig 'CaddyDomain' ''
$ApiBindIp = if ($CaddyDomain -ne '') { '127.0.0.1' } elseif ($ShimIp -ne '') { $ShimIp } else { '127.0.0.1' }
if ($Nas -eq '' -or $Konto -eq '') {
    Write-Host 'FEHLER: NAS-Zugangsdaten fehlen. Bitte tools\nas_local.example.psd1 nach tools\nas_local.psd1 kopieren und ausfuellen.' -ForegroundColor Red
    exit 2
}
$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel
$aus = Join-Path $wurzel 'output\nas_koop'
New-Item -ItemType Directory -Force $aus | Out-Null
$ziel = "$Konto@$Nas"
$sshOptionen = @('-i', $Schluessel, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR')
$scpOptionen = @('-O') + $sshOptionen

function Schritt([string]$text) { Write-Host "=== $text ===" }

function Invoke-RemoteBash([string]$script, [switch]$CaptureOutput) {
    $clean = $script -replace "`r", ""
    $localSh = Join-Path $aus 'remote_step.sh'
    [System.IO.File]::WriteAllText($localSh, $clean, [System.Text.UTF8Encoding]::new($false))
    $remoteSh = "/tmp/milly_step_${PID}.sh"
    & scp @scpOptionen $localSh "${ziel}:${remoteSh}" | Out-Null
    if ($LASTEXITCODE -ne 0) { return $null }
    if ($CaptureOutput) {
        $out = & ssh @sshOptionen $ziel "bash $remoteSh; rc=`$?; rm -f $remoteSh; exit `$rc" 2>&1
        return $out
    } else {
        & ssh @sshOptionen $ziel "bash $remoteSh; rc=`$?; rm -f $remoteSh; exit `$rc"
        return $null
    }
}

function LeseLokalesProtokoll([string]$wurzelPfad) {
    $netzH = Join-Path $wurzelPfad 'core\net.h'
    if (-not (Test-Path $netzH)) { return $null }
    $inhalt = Get-Content -Raw -Encoding UTF8 $netzH
    if ($inhalt -match 'NET_PROTOCOL_VERSION\s*=\s*(\d+)') {
        return [int]$Matches[1]
    }
    return $null
}

if ($Status) {
    Schritt "Status auf NAS ($ziel, $StackOrdner)"
    & ssh @sshOptionen $ziel "cd $StackOrdner && docker compose ps && echo '--- Log (letzte 20 Zeilen) ---' && docker compose logs --tail 20"
    exit $LASTEXITCODE
}

if ($Stopp) {
    Schritt "Koop-Server-Stack auf NAS stoppen ($ziel, $StackOrdner)"
    & ssh @sshOptionen $ziel "cd $StackOrdner && docker compose down"
    exit $LASTEXITCODE
}

if ($UpdateOrdner -ne '') {
    $UpdateOrdner = (Resolve-Path $UpdateOrdner).Path
    if (-not (Test-Path (Join-Path $UpdateOrdner 'paket\manifest.txt')) -or -not (Test-Path (Join-Path $UpdateOrdner 'paket\manifest.sig'))) {
        Write-Host "FEHLER: Im Update-Ordner fehlen paket\manifest.txt oder paket\manifest.sig: $UpdateOrdner"
        exit 2
    }
}

$lokalesProtokoll = LeseLokalesProtokoll $wurzel
$lokalesProtokollText = if ($null -ne $lokalesProtokoll) { [string]$lokalesProtokoll } else { '' }

# --- 0. Protokoll-Kompatibilitaetspruefung vor Bau/Deploy (Bug 1d) ------------
if ($UpdateOrdner -eq '' -and -not $ForceProtocolChange -and $null -ne $lokalesProtokoll) {
    Schritt "Protokoll-Schutz pruefen (lokal v$lokalesProtokoll gegen NAS-Update-Paket)"
    $protoSkript = @"
set -u
HAT_UPDATE=0
if [ -f "$StackOrdner/update/paket/manifest.txt" ]; then
    HAT_UPDATE=1
fi
PROTO=""
if [ -f "$StackOrdner/update_protokoll.txt" ]; then
    PROTO=`$(tr -dc '0-9' < "$StackOrdner/update_protokoll.txt" 2>/dev/null || true)
fi
if [ -z "`$PROTO" ]; then
    RESP=""
    if command -v curl >/dev/null 2>&1; then
        RESP=`$(curl -fsS --max-time 4 "http://${ApiBindIp}:${ApiPort}/api/health" 2>/dev/null || true)
    elif command -v wget >/dev/null 2>&1; then
        RESP=`$(wget -qO- -T 4 "http://${ApiBindIp}:${ApiPort}/api/health" 2>/dev/null || true)
    elif command -v python3 >/dev/null 2>&1; then
        RESP=`$(python3 -c "import urllib.request; print(urllib.request.urlopen('http://${ApiBindIp}:${ApiPort}/api/health', timeout=4).read().decode())" 2>/dev/null || true)
    fi
    if [ -n "`$RESP" ]; then
        PROTO=`$(printf '%s' "`$RESP" | sed -n 's/.*"protocol"[[:space:]]*:[[:space:]]*\([0-9][0-9]*\).*/\1/p')
        if [ -z "`$PROTO" ]; then
            PROTO=`$(printf '%s' "`$RESP" | sed -n 's/.*"protokoll"[[:space:]]*:[[:space:]]*\([0-9][0-9]*\).*/\1/p')
        fi
    fi
fi
echo "HAT_UPDATE=`$HAT_UPDATE"
echo "NAS_PROTO=`$PROTO"
"@
    $protoAusgabe = Invoke-RemoteBash $protoSkript -CaptureOutput
    if ($LASTEXITCODE -ne 0) {
        Write-Host 'FEHLER: SSH-Verbindung zum NAS fuer die Protokoll-Pruefung fehlgeschlagen.'
        $protoAusgabe | ForEach-Object { Write-Host $_ }
        exit 2
    }
    $hatUpdateAufNas = $false
    $nasProtokollText = ''
    foreach ($zeile in $protoAusgabe) {
        $z = [string]$zeile
        if ($z -match '^HAT_UPDATE=(\d+)$') { $hatUpdateAufNas = ($Matches[1] -eq '1') }
        if ($z -match '^NAS_PROTO=(\d*)$') { $nasProtokollText = $Matches[1] }
    }
    if ($nasProtokollText -ne '' -and [int]$nasProtokollText -ne $lokalesProtokoll) {
        Write-Host ''
        Write-Host 'SCHUTZSTOPP: Netzwerk-Protokoll weicht vom aktuellen NAS-BuildNumber / Freunde-Paket ab!' -ForegroundColor Yellow
        Write-Host "  Lokal (core\net.h): Protokoll v$lokalesProtokoll" -ForegroundColor Yellow
        Write-Host "  NAS (live / Paket):  Protokoll v$nasProtokollText" -ForegroundColor Yellow
        Write-Host '  Ohne passendes Update-Paket wuerden Freunde sofort ausgesperrt.' -ForegroundColor Yellow
        Write-Host "  -> Bitte 'release.bat' ausfuehren (baut & signiert Server + Freunde-Paket zusammen)" -ForegroundColor Yellow
        Write-Host "     oder 'tools\build.bat release --no-nas' fuer reinen lokalen Bau nutzen." -ForegroundColor Yellow
        Write-Host '     (Bewusstes Ueberschreiben nur mit -ForceProtocolChange.)' -ForegroundColor Yellow
        exit 4
    }
    if ($hatUpdateAufNas -and $nasProtokollText -eq '') {
        Write-Host ''
        Write-Host 'SCHUTZSTOPP: Auf dem NAS liegt ein Freunde-Update-Paket, dessen Protokoll-Version nicht sicher ermittelt werden konnte.' -ForegroundColor Yellow
        Write-Host "  Lokal (core\net.h): Protokoll v$lokalesProtokoll" -ForegroundColor Yellow
        Write-Host "  -> Bitte 'release.bat' ausfuehren (oder bewusst mit -ForceProtocolChange aufspielen)." -ForegroundColor Yellow
        exit 4
    }
    if ($nasProtokollText -ne '') {
        Write-Host "Protokoll-Pruefung OK: lokal v$lokalesProtokoll == NAS v$nasProtokollText."
    } else {
        Write-Host "Protokoll-Pruefung OK: noch kein Update-Paket auf dem NAS (Ersteinrichtung, lokal v$lokalesProtokoll)."
    }
}

# --- 1. Linux-Server bauen (ARM64 nativ auf Zielserver, x86_64 im Docker-Container) ---
$remoteMeta = ((& ssh @sshOptionen $ziel 'uname -m; id -u; id -g' 2>$null) | Out-String).Trim() -split "`r?`n"
$remoteArch = if ($remoteMeta.Count -ge 1) { $remoteMeta[0].Trim() } else { '' }
$remoteUidGid = if ($remoteMeta.Count -ge 3 -and $remoteMeta[1].Trim() -match '^\d+$' -and $remoteMeta[2].Trim() -match '^\d+$') { "$($remoteMeta[1].Trim()):$($remoteMeta[2].Trim())" } else { '1000:10' }
$isArm64 = $remoteArch -in @('aarch64', 'arm64')
$dockerBaseImage = if ($isArm64) { 'ubuntu:24.04' } else { 'debian:bookworm-slim' }
$remoteBuilt = $false

if (-not $NurDeploy) {
    if ($isArm64) {
        if ($NoTests) {
            Schritt "milly_server nativ auf Zielserver ($remoteArch) bauen (ohne Tests)"
        } else {
            Schritt "milly_server nativ auf Zielserver ($remoteArch) bauen & Kern-Tests pruefen"
        }
        $srcTar = Join-Path $aus 'milly_server_src.tar.gz'
        if (Test-Path $srcTar) { Remove-Item -Force $srcTar }
        & tar -czf $srcTar -C $wurzel CMakeLists.txt core server tests config client assets/icons assets/lang assets/profile assets/milly.svg
        if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Packen der Server-Quellen.'; exit 1 }
        & scp @scpOptionen $srcTar "${ziel}:/tmp/milly_server_src.tar.gz"
        if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Kopieren der Server-Quellen.'; exit 1 }
        $buildTarget = if ($NoTests) { 'milly_server' } else { '' }
        $runTestsCmd = if ($NoTests) { 'true' } else { "$StackOrdner/build/bin/milly_tests" }
        $remoteBuildSh = @"
set -eu
mkdir -p "$StackOrdner/src_staging" "$StackOrdner/build"
rm -rf "$StackOrdner/src_staging"/*
tar --no-same-permissions --no-same-owner -xzf /tmp/milly_server_src.tar.gz -C "$StackOrdner/src_staging"
rm -f /tmp/milly_server_src.tar.gz
rm -rf "$StackOrdner/src_old"
if [ -d "$StackOrdner/src" ]; then mv "$StackOrdner/src" "$StackOrdner/src_old"; fi
mv "$StackOrdner/src_staging" "$StackOrdner/src"
rm -rf "$StackOrdner/src_old"
cmake -S "$StackOrdner/src" -B "$StackOrdner/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON >/tmp/milly_cmake.log 2>&1 || { cat /tmp/milly_cmake.log; exit 1; }
if [ -n "$buildTarget" ]; then
    cmake --build "$StackOrdner/build" --target "$buildTarget"
else
    cmake --build "$StackOrdner/build"
fi
$runTestsCmd
cp "$StackOrdner/build/bin/milly_server" "$StackOrdner/remote_milly_server"
ldd "$StackOrdner/remote_milly_server"
"@
        Invoke-RemoteBash $remoteBuildSh
        if ($LASTEXITCODE -ne 0) {
            Write-Host 'FEHLER: Nativ-Build oder Tests auf ARM64-Server fehlgeschlagen.'
            exit 1
        }
        $remoteBuilt = $true
    } else {
        if ($NoTests) {
            Schritt 'milly_server fuer Linux bauen (Docker, Debian 12, ohne Tests)'
        } else {
            Schritt 'milly_server fuer Linux bauen & Kern-Tests pruefen (Docker, Debian 12)'
        }
        docker info *> $null
        if ($LASTEXITCODE -ne 0) {
            $dd = Join-Path $env:ProgramFiles 'Docker\Docker\Docker Desktop.exe'
            if (Test-Path $dd) {
                Write-Host 'Docker laeuft nicht - starte Docker Desktop und warte ...'
                Start-Process $dd
                for ($i = 0; $i -lt 45; $i++) {
                    docker info *> $null
                    if ($LASTEXITCODE -eq 0) { break }
                    Start-Sleep -Seconds 2
                }
            }
        }
        docker info *> $null
        if ($LASTEXITCODE -ne 0) {
            Write-Host 'FEHLER: Docker laeuft nicht. Bitte Docker Desktop starten.'
            exit 2
        }
        docker build -q -t milly-linux (Join-Path $PSScriptRoot 'linux') | Out-Null
        if ($NoTests) {
            $befehl = 'cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON >/build/cmake.log 2>&1 || { cat /build/cmake.log; exit 1; }; ' +
                      'cmake --build /build --target milly_server && cp /build/bin/milly_server /aus/milly_server && ldd /aus/milly_server || exit 1'
        } else {
            $befehl = 'cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON >/build/cmake.log 2>&1 || { cat /build/cmake.log; exit 1; }; ' +
                      'cmake --build /build && /build/bin/milly_tests && cp /build/bin/milly_server /aus/milly_server && ldd /aus/milly_server || exit 1'
        }
        docker run --rm -v "${wurzel}:/src:ro" -v milly-linux-build:/build -v "${aus}:/aus" milly-linux sh -c $befehl
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $aus 'milly_server'))) {
            Write-Host 'FEHLER: Linux-Build oder Linux-Tests fehlgeschlagen.'
            exit 1
        }
    }
} elseif ($isArm64) {
    $remoteBuilt = $true
}

# --- 2. In Staging-Ordner auf das NAS kopieren (Live-BuildNumber bleibt bis Tausch unberuehrt) ---
Schritt "Server-Staging vorbereiten ($ziel, $StackOrdner/deploy_staging)"
& ssh @sshOptionen $ziel "mkdir -p $StackOrdner/werte $StackOrdner/update $StackOrdner/daten $StackOrdner/caddy_data $StackOrdner/caddy_config && rm -rf $StackOrdner/deploy_staging && mkdir -p $StackOrdner/deploy_staging/werte"
if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER: SSH-Verbindung zum Server fehlgeschlagen.'; exit 2 }

Schritt 'milly_server und Werte-Dateien in Staging kopieren'
if ($remoteBuilt) {
    & ssh @sshOptionen $ziel "test -f $StackOrdner/remote_milly_server && cp -p $StackOrdner/remote_milly_server $StackOrdner/deploy_staging/milly_server"
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Bereitstellen von remote_milly_server.'; exit 1 }
} else {
    & scp @scpOptionen (Join-Path $aus 'milly_server') "${ziel}:${StackOrdner}/deploy_staging/milly_server"
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Kopieren von milly_server.'; exit 1 }
}
foreach ($datei in (Get-ChildItem (Join-Path $wurzel 'config') -Filter '*.toml')) {
    & scp @scpOptionen $datei.FullName "${ziel}:${StackOrdner}/deploy_staging/werte/$($datei.Name)"
    if ($LASTEXITCODE -ne 0) { Write-Host "FEHLER beim Kopieren von $($datei.Name)."; exit 1 }
}

if ($UpdateOrdner -ne '') {
    Schritt "Update-Paket in Staging auf das NAS kopieren ($UpdateOrdner)"
    $tarDatei = Join-Path $aus 'update_paket.tar.gz'
    if (Test-Path $tarDatei) { Remove-Item -Force $tarDatei }
    & tar -czf $tarDatei -C $UpdateOrdner .
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Packen des Update-Ordners.'; exit 1 }
    & scp @scpOptionen $tarDatei "${ziel}:/tmp/milly_update_paket.tar.gz"
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Kopieren des Update-Pakets.'; exit 1 }
    $entpackBefehl = "mkdir -p $StackOrdner/deploy_staging/update && " +
                     "tar --no-same-permissions --no-same-owner -xzf /tmp/milly_update_paket.tar.gz -C $StackOrdner/deploy_staging/update && " +
                     "rm -f /tmp/milly_update_paket.tar.gz"
    & ssh @sshOptionen $ziel $entpackBefehl
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Entpacken des Update-Pakets auf dem NAS.'; exit 1 }
}

$docsDir = Join-Path $wurzel 'docs'
$nginxConf = Join-Path $PSScriptRoot 'nas_web\nginx.conf'
$mitWeb = (Test-Path (Join-Path $docsDir 'index.html')) -and (Test-Path $nginxConf)
if ($mitWeb) {
    Schritt 'Landingpage (docs/) & nginx.conf in Staging auf das NAS kopieren'
    $webTar = Join-Path $aus 'milly_web.tar.gz'
    if (Test-Path $webTar) { Remove-Item -Force $webTar }
    & tar --exclude='CNAME' -czf $webTar -C $docsDir .
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Packen von docs/.'; exit 1 }
    & scp @scpOptionen $webTar "${ziel}:/tmp/milly_web.tar.gz"
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Kopieren von milly_web.tar.gz.'; exit 1 }
    & scp @scpOptionen $nginxConf "${ziel}:${StackOrdner}/deploy_staging/nginx.conf"
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Kopieren von nginx.conf.'; exit 1 }
    $webEntpack = "mkdir -p $StackOrdner/deploy_staging/web && " +
                  "tar --no-same-permissions --no-same-owner -xzf /tmp/milly_web.tar.gz -C $StackOrdner/deploy_staging/web && " +
                  "rm -f /tmp/milly_web.tar.gz && chmod -R a+rX $StackOrdner/deploy_staging/web $StackOrdner/deploy_staging/nginx.conf"
    & ssh @sshOptionen $ziel $webEntpack
    if ($LASTEXITCODE -ne 0) { Write-Host 'FEHLER beim Entpacken von milly_web auf dem NAS.'; exit 1 }
}

# --- 3. Backup, sauberer Tausch, Neustart, Health-Check & Auto-Rollback -------
$extraArgs = if ($AllesFrei) { '--unlock-all' } else { '' }
$mitUpdateFlag = if ($UpdateOrdner -ne '') { '1' } else { '0' }
$udpPortListe = New-Object System.Collections.Generic.List[string]
if ($CaddyDomain -ne '') {
    $udpPortListe.Add("      - `"0.0.0.0:`${MILLY_PORT:-27015}:`${MILLY_PORT:-27015}/udp`"")
} else {
    $udpPortListe.Add("      - `"${Nas}:`${MILLY_PORT:-27015}:`${MILLY_PORT:-27015}/udp`"")
    if ($TailscaleIp -ne '' -and $TailscaleIp -ne $Nas) {
        $udpPortListe.Add("      - `"${TailscaleIp}:`${MILLY_PORT:-27015}:`${MILLY_PORT:-27015}/udp`"")
    }
    if ($ShimIp -ne '' -and $ShimIp -ne $Nas -and $ShimIp -ne $TailscaleIp) {
        $udpPortListe.Add("      - `"${ShimIp}:`${MILLY_PORT:-27015}:`${MILLY_PORT:-27015}/udp`"")
    }
}
$serverPortsBlock = ($udpPortListe.ToArray() -join "`n") + "`n      - `"${ApiBindIp}:`${MILLY_API_PORT:-8770}:`${MILLY_API_PORT:-8770}/tcp`""
$caddyBlock = if ($CaddyDomain -ne '') {
    @"
  caddy:
    image: caddy:2-alpine
    container_name: milly-caddy
    restart: unless-stopped
    ports:
      - "80:80/tcp"
      - "443:443/tcp"
      - "443:443/udp"
    volumes:
      - ./Caddyfile:/etc/caddy/Caddyfile:ro
      - ./caddy_data:/data
      - ./caddy_config:/config
    depends_on:
      - milly-server
    mem_limit: 128m
    logging:
      driver: json-file
      options:
        max-size: "10m"
        max-file: "3"
"@
} else {
    @"
  milly-web:
    image: nginxinc/nginx-unprivileged:stable-alpine-slim
    container_name: milly-web
    restart: unless-stopped
    read_only: true
    security_opt:
      - no-new-privileges:true
    tmpfs:
      - /tmp:size=16m
      - /var/cache/nginx:size=32m
      - /var/run:size=8m
    volumes:
      - ./web:/usr/share/nginx/html:ro
      - ./nginx.conf:/etc/nginx/conf.d/default.conf:ro
    ports:
      - "${ApiBindIp}:`${MILLY_WEB_PORT:-8771}:8080/tcp"
    mem_limit: 64m
    logging:
      driver: json-file
      options:
        max-size: "5m"
        max-file: "3"
"@
}
$caddyfileWrite = if ($CaddyDomain -ne '') {
    @"
cat > "$StackOrdner/Caddyfile" << 'EOF'
$CaddyDomain {
    reverse_proxy milly-server:$ApiPort
}
EOF
"@
} else { '' }
Schritt "Backup, Docker-Stack-Tausch & Health-Check (UDP $Port + Konto-API ${ApiBindIp}:$ApiPort$(if ($CaddyDomain -ne '') { ", Caddy TLS $CaddyDomain" })$(if ($AllesFrei) { ', --unlock-all' }))"
$composeSkript = @"
set -u
cd "$StackOrdner" || { echo "FEHLER: Stack-Ordner fehlt: $StackOrdner"; exit 1; }

BACKUP_DIR="$StackOrdner/backup_vor_deploy"
STAGING_DIR="$StackOrdner/deploy_staging"
MIT_UPDATE="$mitUpdateFlag"
ERWARTETES_PROTOKOLL="$lokalesProtokollText"
HAT_BACKUP=0
HAT_IMAGE_BACKUP=0

echo "--- Backup des laufenden Live-BuildNumbers nach `$BACKUP_DIR ---"
rm -rf "`$BACKUP_DIR"
mkdir -p "`$BACKUP_DIR"
if [ -f "$StackOrdner/milly_server" ]; then
    cp -p "$StackOrdner/milly_server" "`$BACKUP_DIR/milly_server"
    HAT_BACKUP=1
fi
if [ -d "$StackOrdner/werte" ]; then
    mkdir -p "`$BACKUP_DIR/werte"
    cp -p "$StackOrdner"/werte/*.toml "`$BACKUP_DIR/werte/" 2>/dev/null || true
fi
for f in entrypoint.sh Dockerfile .env docker-compose.yaml update_protokoll.txt nginx.conf Caddyfile; do
    if [ -f "$StackOrdner/`$f" ]; then
        cp -p "$StackOrdner/`$f" "`$BACKUP_DIR/`$f"
    fi
done
if [ "`$MIT_UPDATE" = "1" ] && [ -d "$StackOrdner/update" ]; then
    rm -rf "`$BACKUP_DIR/update"
    cp -a "$StackOrdner/update" "`$BACKUP_DIR/update"
fi
if docker image inspect local/milly-server:latest >/dev/null 2>&1; then
    if docker tag local/milly-server:latest local/milly-server:backup_vor_deploy >/dev/null 2>&1; then
        HAT_IMAGE_BACKUP=1
    fi
fi

rollback_und_abbruch() {
    GRUND="`$1"
    echo ""
    echo "============================================================"
    echo "FEHLER BEIM DEPLOY: `$GRUND"
    echo "============================================================"
    echo "--- Container-Status zum Fehlerzeitpunkt ---"
    docker compose ps 2>&1 || true
    echo "--- Letzte Container-Logs (40 Zeilen) ---"
    docker compose logs --tail 40 2>&1 || true
    rm -rf "`$STAGING_DIR"

    if [ "`$HAT_BACKUP" = "1" ]; then
        echo "--- Automatischer Rollback auf `$BACKUP_DIR ---"
        cp -p "`$BACKUP_DIR/milly_server" "$StackOrdner/milly_server" || true
        if [ -d "`$BACKUP_DIR/werte" ]; then
            rm -rf "$StackOrdner/werte_kaputt"
            mv "$StackOrdner/werte" "$StackOrdner/werte_kaputt" 2>/dev/null || true
            mkdir -p "$StackOrdner/werte"
            cp -p "`$BACKUP_DIR"/werte/*.toml "$StackOrdner/werte/" 2>/dev/null || true
            rm -rf "$StackOrdner/werte_kaputt"
        fi
        for f in entrypoint.sh Dockerfile .env docker-compose.yaml update_protokoll.txt nginx.conf Caddyfile; do
            if [ -f "`$BACKUP_DIR/`$f" ]; then
                cp -p "`$BACKUP_DIR/`$f" "$StackOrdner/`$f" || true
            fi
        done
        if [ "`$MIT_UPDATE" = "1" ] && [ -d "`$BACKUP_DIR/update" ]; then
            rm -rf "$StackOrdner/update_kaputt"
            mv "$StackOrdner/update" "$StackOrdner/update_kaputt" 2>/dev/null || true
            cp -a "`$BACKUP_DIR/update" "$StackOrdner/update" || true
            rm -rf "$StackOrdner/update_kaputt"
        fi
        if [ "`$HAT_IMAGE_BACKUP" = "1" ]; then
            docker tag local/milly-server:backup_vor_deploy local/milly-server:latest >/dev/null 2>&1 || true
            docker compose up -d --no-build --force-recreate || docker compose up -d --build --force-recreate || true
        else
            docker compose up -d --build --force-recreate || true
        fi
        sleep 2
        echo "--- Status nach Rollback ---"
        docker compose ps 2>&1 || true
        echo "ROLLBACK ABGESCHLOSSEN: Vorheriger Stand wiederhergestellt. Deploy abgebrochen."
    else
        echo "WARNUNG: Kein vorheriges Backup fuer automatischen Rollback vorhanden."
    fi
    exit 1
}

pruefe_api_gesund() {
    RESP=""
    if command -v curl >/dev/null 2>&1; then
        RESP=`$(curl -fsS --max-time 3 "http://${ApiBindIp}:${ApiPort}/api/health" 2>/dev/null || true)
    elif command -v wget >/dev/null 2>&1; then
        RESP=`$(wget -qO- -T 3 "http://${ApiBindIp}:${ApiPort}/api/health" 2>/dev/null || true)
    elif command -v python3 >/dev/null 2>&1; then
        RESP=`$(python3 -c "import urllib.request; print(urllib.request.urlopen('http://${ApiBindIp}:${ApiPort}/api/health', timeout=3).read().decode())" 2>/dev/null || true)
    else
        RESP=`$(exec 3<>/dev/tcp/${ApiBindIp}/${ApiPort} 2>/dev/null && printf 'GET /api/health HTTP/1.0\r\nHost: localhost\r\n\r\n' >&3 && cat <&3 && exec 3<&- || true)
    fi
    case "`$RESP" in
        *'"ok":true'*)
            if [ -n "`$ERWARTETES_PROTOKOLL" ]; then
                case "`$RESP" in
                    *'"protocol":'"`$ERWARTETES_PROTOKOLL"*|*'"protokoll":'"`$ERWARTETES_PROTOKOLL"*) return 0 ;;
                    *) echo "API meldete unerwartete Antwort: `$RESP"; return 1 ;;
                esac
            fi
            return 0
            ;;
        *)
            return 1
            ;;
    esac
}

echo "--- Neuen Stand aus Staging einspielen ---"
mv "`$STAGING_DIR/milly_server" "$StackOrdner/milly_server" || rollback_und_abbruch "Konnte milly_server nicht eintauschen"
rm -rf "$StackOrdner/werte_alt"
if [ -d "$StackOrdner/werte" ]; then
    mv "$StackOrdner/werte" "$StackOrdner/werte_alt" || rollback_und_abbruch "Konnte alte werte/ nicht verschieben"
fi
mv "`$STAGING_DIR/werte" "$StackOrdner/werte" || rollback_und_abbruch "Konnte neue werte/ nicht eintauschen"
rm -rf "$StackOrdner/werte_alt"

if [ "`$MIT_UPDATE" = "1" ] && [ -d "`$STAGING_DIR/update" ]; then
    rm -rf "$StackOrdner/update_alt"
    if [ -d "$StackOrdner/update" ]; then
        mv "$StackOrdner/update" "$StackOrdner/update_alt" || rollback_und_abbruch "Konnte alten update/-Ordner nicht verschieben"
    fi
    mv "`$STAGING_DIR/update" "$StackOrdner/update" || rollback_und_abbruch "Konnte neuen update/-Ordner nicht eintauschen"
    rm -rf "$StackOrdner/update_alt"
    if [ -n "`$ERWARTETES_PROTOKOLL" ]; then
        printf '%s\n' "`$ERWARTETES_PROTOKOLL" > "$StackOrdner/update_protokoll.txt"
    fi
fi
if [ -d "`$STAGING_DIR/web" ] && [ -f "`$STAGING_DIR/nginx.conf" ]; then
    mv "`$STAGING_DIR/nginx.conf" "$StackOrdner/nginx.conf" || rollback_und_abbruch "Konnte nginx.conf nicht eintauschen"
    rm -rf "$StackOrdner/web_alt"
    if [ -d "$StackOrdner/web" ]; then
        mv "$StackOrdner/web" "$StackOrdner/web_alt" || rollback_und_abbruch "Konnte alten web/-Ordner nicht verschieben"
    fi
    mv "`$STAGING_DIR/web" "$StackOrdner/web" || rollback_und_abbruch "Konnte neuen web/-Ordner nicht eintauschen"
    rm -rf "$StackOrdner/web_alt"
fi
rm -rf "`$STAGING_DIR"

cat > "$StackOrdner/entrypoint.sh" << 'EOF'
#!/bin/sh
set -eu
PORT="`${MILLY_PORT:-27015}"
API_PORT="`${MILLY_API_PORT:-8770}"
set -- /app/milly_server --coop --port "`$PORT" --config /app/werte --data /app/daten --api-port "`$API_PORT" --api-host 0.0.0.0
if [ -f /app/update/paket/manifest.txt ]; then
    set -- "`$@" --update /app/update
fi
if [ -n "`${MILLY_EXTRA_ARGS:-}" ]; then
    set -- "`$@" `$MILLY_EXTRA_ARGS
fi
exec "`$@"
EOF

cat > "$StackOrdner/Dockerfile" << 'EOF'
FROM $dockerBaseImage
WORKDIR /app
COPY milly_server /app/milly_server
COPY entrypoint.sh /app/entrypoint.sh
RUN chmod +x /app/milly_server /app/entrypoint.sh
USER $remoteUidGid
ENTRYPOINT ["/app/entrypoint.sh"]
EOF

cat > "$StackOrdner/.env" << 'EOF'
MILLY_PORT=$Port
MILLY_API_PORT=$ApiPort
MILLY_WEB_PORT=$WebPort
MILLY_EXTRA_ARGS=$extraArgs
EOF

$caddyfileWrite

cat > "$StackOrdner/docker-compose.yaml" << 'EOF'
# Milly Online-Server (UDP 27015 + Konto-API TCP 8770): parallele Solo- & Koop-Raeume,
# autoritaerer Spielstand-Speicher (/app/daten) und Selbst-Updater.
services:
  milly-server:
    build: .
    image: local/milly-server:latest
    container_name: milly-server
    user: "$remoteUidGid"
    restart: unless-stopped
    read_only: true
    security_opt:
      - no-new-privileges:true
    environment:
      - TZ=Europe/Berlin
      - MILLY_PORT=`${MILLY_PORT:-27015}
      - MILLY_API_PORT=`${MILLY_API_PORT:-8770}
      - MILLY_EXTRA_ARGS=`${MILLY_EXTRA_ARGS:-}
    volumes:
      - ./werte:/app/werte:ro
      - ./update:/app/update:ro
      - ./daten:/app/daten
    ports:
$serverPortsBlock
    mem_limit: 512m
    logging:
      driver: json-file
      options:
        max-size: "10m"
        max-file: "3"

$caddyBlock
EOF

if ! docker compose up -d --build --force-recreate; then
    rollback_und_abbruch "docker compose up --build ist fehlgeschlagen"
fi

echo "--- Mehrstufiger Health-Check (4 Pruefungen ueber 8 Sekunden) ---"
API_OK_ZAEHLER=0
for runde in 1 2 3 4; do
    sleep 2
    INSPECT=`$(docker inspect --format '{{.State.Status}}|{{.State.Running}}|{{.State.Restarting}}|{{.RestartCount}}|{{.State.ExitCode}}|{{.State.OOMKilled}}|{{.State.Pid}}' milly-server 2>/dev/null || echo "missing|false|false|999|1|false|0")
    IFS='|' read -r C_STATUS C_RUNNING C_RESTARTING C_RESTARTS C_EXIT C_OOM C_PID << EOF_INSPECT
`$INSPECT
EOF_INSPECT
    if [ "`$C_STATUS" != "running" ] || [ "`$C_RUNNING" != "true" ] || [ "`$C_RESTARTING" != "false" ] || [ "`$C_RESTARTS" != "0" ] || [ "`$C_OOM" != "false" ] || [ "`$C_PID" -le 0 ] 2>/dev/null; then
        rollback_und_abbruch "Container instabil in Pruefung `$runde/4 (status=`$C_STATUS, running=`$C_RUNNING, restarting=`$C_RESTARTING, restarts=`$C_RESTARTS, exit=`$C_EXIT, oom=`$C_OOM, pid=`$C_PID)"
    fi
    if pruefe_api_gesund; then
        API_OK_ZAEHLER=`$((API_OK_ZAEHLER + 1))
        echo "Health-Check `$runde/4 OK: status=`$C_STATUS, restarts=`$C_RESTARTS, pid=`$C_PID, /api/health=OK"
    else
        if [ "`$runde" -ge 3 ]; then
            rollback_und_abbruch "API-Gesundheitscheck (/api/health auf ${ApiBindIp}:${ApiPort}) fehlgeschlagen in Pruefung `$runde/4"
        fi
        echo "Health-Check `$runde/4: Container laeuft (restarts=0), API startet noch ..."
    fi
done

if [ "`$API_OK_ZAEHLER" -lt 2 ]; then
    rollback_und_abbruch "API-Gesundheitscheck war nicht durchgaengig erfolgreich (`$API_OK_ZAEHLER/4)"
fi

docker compose ps
docker compose logs --tail 20
"@
Invoke-RemoteBash $composeSkript
if ($LASTEXITCODE -ne 0) {
    Write-Host 'FEHLER: Deploy oder Health-Check auf dem NAS ist fehlgeschlagen (automatischer Rollback wurde ausgefuehrt).' -ForegroundColor Red
    exit 1
}

Write-Host ''
Write-Host "FERTIG: Koop-Server-Stack laeuft stabil & geprueft auf ${Nas}:${Port} ($StackOrdner)"
