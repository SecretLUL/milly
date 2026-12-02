# Spielt die statische Milly-Landingpage (docs/) als eigenen Container (milly-web)
# in den bestehenden Milly-Stack auf dem NAS ein (Zugangsdaten aus tools\nas_local.psd1),
# OHNE den laufenden Koop-Server (milly-server) neu zu starten.
#
# Aufruf:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\nas_web_deploy.ps1
param(
    [string]$Nas = '',
    [string]$ShimIp = '',
    [string]$Konto = '',
    [string]$Schluessel = (Join-Path $env:USERPROFILE '.ssh\id_ed25519'),
    [string]$StackOrdner = '',
    [int]$WebPort = 0
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot 'nas_config.ps1')
$nasKonfig = LoadNasConfig
$webNasDefault = ValueOrConfig '' $nasKonfig 'WebNas' (ValueOrConfig '' $nasKonfig 'Nas' '')
$webShimDefault = ValueOrConfig '' $nasKonfig 'WebShimIp' (ValueOrConfig '' $nasKonfig 'ShimIp' '127.0.0.1')
$webAccountDefault = ValueOrConfig '' $nasKonfig 'WebAccount' (ValueOrConfig '' $nasKonfig 'Account' '')
$webStackDefault = ValueOrConfig '' $nasKonfig 'WebStackDir' (ValueOrConfig '' $nasKonfig 'StackDir' '/opt/milly')
$Nas = if ($Nas -ne '') { $Nas } else { $webNasDefault }
$ShimIp = if ($ShimIp -ne '') { $ShimIp } else { $webShimDefault }
$Konto = if ($Konto -ne '') { $Konto } else { $webAccountDefault }
$StackOrdner = if ($StackOrdner -ne '') { $StackOrdner } else { $webStackDefault }
$WebPort = IntOrConfig $WebPort $nasKonfig 'WebPort' 8771
if ($Nas -eq '' -or $Konto -eq '') {
    throw 'NAS-Zugangsdaten fehlen. Bitte tools\nas_local.example.psd1 nach tools\nas_local.psd1 kopieren und ausfuellen.'
}

$wurzel = Split-Path -Parent $PSScriptRoot
$docsDir = Join-Path $wurzel 'docs'
$nginxConf = Join-Path $PSScriptRoot 'nas_web\nginx.conf'
$aus = Join-Path $wurzel 'output\nas_web'
New-Item -ItemType Directory -Force $aus | Out-Null

if (-not (Test-Path (Join-Path $docsDir 'index.html'))) {
    throw "Landingpage fehlt: $docsDir\index.html"
}
if (-not (Test-Path $nginxConf)) {
    throw "Nginx-Konfiguration fehlt: $nginxConf"
}
if (-not (Test-Path $Schluessel)) {
    throw "SSH-KeyFile fehlt: $Schluessel"
}

$ziel = "$Konto@$Nas"
$sshOptionen = @('-i', $Schluessel, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR')
$scpOptionen = @('-O') + $sshOptionen

Write-Host '=== 1. Landingpage packen (ohne CNAME) & aufs NAS kopieren ==='
$tarDatei = Join-Path $aus 'milly_web.tar.gz'
if (Test-Path $tarDatei) { Remove-Item -Force $tarDatei }
& tar --exclude='CNAME' -czf $tarDatei -C $docsDir .
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $tarDatei)) {
    throw 'Konnte docs/ nicht packen.'
}

& scp @scpOptionen $tarDatei "${ziel}:/tmp/milly_web.tar.gz"
if ($LASTEXITCODE -ne 0) { throw 'SCP-Upload von milly_web.tar.gz fehlgeschlagen.' }

& scp @scpOptionen $nginxConf "${ziel}:${StackOrdner}/nginx.conf"
if ($LASTEXITCODE -ne 0) { throw 'SCP-Upload von nginx.conf fehlgeschlagen.' }

Write-Host "=== 2. Web-Ordner tauschen & milly-web im Stack ($StackOrdner) starten ==="
$remoteSkript = @"
set -eu
cd "$StackOrdner"

rm -rf "$StackOrdner/web_staging"
mkdir -p "$StackOrdner/web_staging"
tar --no-same-permissions --no-same-owner -xzf /tmp/milly_web.tar.gz -C "$StackOrdner/web_staging"
rm -f /tmp/milly_web.tar.gz
chmod -R a+rX "$StackOrdner/web_staging" "$StackOrdner/nginx.conf"

rm -rf "$StackOrdner/web_alt"
if [ -d "$StackOrdner/web" ]; then
    mv "$StackOrdner/web" "$StackOrdner/web_alt"
fi
mv "$StackOrdner/web_staging" "$StackOrdner/web"
rm -rf "$StackOrdner/web_alt"

touch "$StackOrdner/.env"
if ! grep -q '^MILLY_WEB_PORT=' "$StackOrdner/.env"; then
    printf 'MILLY_WEB_PORT=%s\n' "$WebPort" >> "$StackOrdner/.env"
fi

if ! grep -q '^  milly-web:' "$StackOrdner/docker-compose.yaml"; then
    cat >> "$StackOrdner/docker-compose.yaml" << 'EOF_COMPOSE'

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
      - "${ShimIp}:`${MILLY_WEB_PORT:-8771}:8080/tcp"
    mem_limit: 64m
    logging:
      driver: json-file
      options:
        max-size: "5m"
        max-file: "3"
EOF_COMPOSE
fi

docker compose up -d --no-deps --force-recreate milly-web

echo '--- Warte auf milly-web Health-Check ---'
OK=0
for i in 1 2 3 4 5; do
    sleep 1
    GESUND=`$(curl -fsS --max-time 3 "http://${ShimIp}:${WebPort}/health" 2>/dev/null || true)
    if [ "`$GESUND" = "ok" ]; then
        OK=1
        break
    fi
done
if [ "`$OK" != "1" ]; then
    echo 'FEHLER: /health auf milly-web antwortet nicht.'
    docker compose logs --tail 30 milly-web || true
    exit 1
fi

STATUS_CODE=`$(curl -s -o /tmp/milly_web_check.html -w '%{http_code}' --max-time 3 "http://${ShimIp}:${WebPort}/")
if [ "`$STATUS_CODE" != "200" ]; then
    echo "FEHLER: Startseite lieferte HTTP `$STATUS_CODE"
    exit 1
fi
if ! grep -q 'MILLY' /tmp/milly_web_check.html || ! grep -q 'Changelog' /tmp/milly_web_check.html; then
    echo 'FEHLER: Startseite enthaelt erwartete Inhalte (MILLY/Changelog) nicht.'
    rm -f /tmp/milly_web_check.html
    exit 1
fi
rm -f /tmp/milly_web_check.html

echo "Health-Check OK: http://${ShimIp}:${WebPort}/ (HTTP 200) & /health (ok)"
docker compose ps
"@

$remoteSkript = ($remoteSkript -replace "`r", "")
$remoteSkript | & ssh @sshOptionen $ziel "tr -d '\r' | bash -s"
if ($LASTEXITCODE -ne 0) {
    throw "NAS-Web-Deploy fehlgeschlagen (Exit $LASTEXITCODE)."
}

Write-Host ''
Write-Host "FERTIG: milly-web laeuft unter http://${ShimIp}:${WebPort}/ (milly-server blieb unberuehrt)." -ForegroundColor Green
