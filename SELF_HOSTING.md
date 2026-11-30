# Self-Hosting-Anleitung: Eigenen Milly-Server betreiben

Diese Anleitung erklärt Schritt für Schritt – auch ohne tiefe Server-Kenntnisse –, wie du deinen eigenen **Milly-Server (`milly_server`)** für dich und bis zu 9 Freunde startest.

Milly nutzt standardmäßig:
- **UDP Port `27015`** für das eigentliche Spiel (ENet, Pflicht für Koop).
- **TCP Port `8770`** für die optionale Konto- & Online-Spielstand-API (`--api-port`).

---

## Variante 1: Einfach auf deinem Windows-PC (LAN oder Freunde übers Internet)

Ideal für einen schnellen Spieleabend ohne eigenen Server.

### A) Server starten
1. Falls du Milly selbst gebaut hast, liegt der Server unter `build\release\bin\milly_server.exe`.
2. Öffne eine PowerShell im Ordner mit `milly_server.exe` und den Ordnern `werte\` und `assets\`:
   ```powershell
   .\milly_server.exe --koop --port 27015 --werte .\werte --daten .\server_daten
   ```
   *(Für spontanes Spielen ohne Freischalt-Grind kannst du `--alles-frei` anhängen.)*

### B) Netzwerk & Freunde einladen
- **Im selben WLAN/LAN:** Deine Freunde tragen im Milly-Koop-Menü deine lokale LAN-IP-Adresse (herausfindbar mit `ipconfig`, z. B. `192.168.1.50`) und Port `27015` ein.
- **Über das Internet (empfohlen für Einsteiger – ohne Router-Änderung):**
  Installiert zusammen **Tailscale** oder **ZeroTier**, meldet euch im selben virtuellen Netz an und verbindet euch auf die dort angezeigte Server-IP auf Port `27015`.
- **Über Router-Portfreigabe:**
  1. In der Windows-Firewall eingehend **UDP Port `27015`** erlauben.
  2. Im Router eine Portfreigabe **UDP `27015`** an deinen Windows-PC anlegen.
  3. Freunden deine öffentliche IP (oder DynDNS-Adresse) + Port `27015` geben.

---

## Variante 2: Eigenes NAS / Home-Server mit Docker (z. B. UGREEN, Synology, Unraid)

Perfekt für einen 24/7-Server zu Hause.

### 1. Dateien vorbereiten
Lege auf deinem NAS einen Ordner an, z. B. `/docker/milly/`, mit diesen Unterordnern:
- `werte/` (kopiert aus diesem Repository)
- `daten/` (leer – hier speichert der Server Online-Konten und Spielstände)
- das Linux-Binary `milly_server` (entsteht per `bauen.bat linux` oder Schritt 3 unten)

### 2. `entrypoint.sh`, `Dockerfile` und `docker-compose.yaml` anlegen

**`entrypoint.sh`**:
```sh
#!/bin/sh
set -eu
PORT="${MILLY_PORT:-27015}"
API_PORT="${MILLY_API_PORT:-8770}"
set -- /app/milly_server --koop --port "$PORT" --werte /app/werte --daten /app/daten --api-port "$API_PORT" --api-host 0.0.0.0
if [ -f /app/update/paket/manifest.txt ]; then
    set -- "$@" --update /app/update
fi
exec "$@"
```

**`Dockerfile`**:
```dockerfile
FROM debian:bookworm-slim
WORKDIR /app
COPY milly_server /app/milly_server
COPY entrypoint.sh /app/entrypoint.sh
RUN chmod +x /app/milly_server /app/entrypoint.sh
USER 1000:10
ENTRYPOINT ["/app/entrypoint.sh"]
```
*(Hinweis: Falls dein NAS eine eigene `UID:GID` für Schreibrechte im Ordner `daten/` nutzt, passe `USER 1000:10` an.)*

**`docker-compose.yaml`**:
```yaml
services:
  milly-server:
    build: .
    container_name: milly-server
    restart: unless-stopped
    read_only: true
    security_opt:
      - no-new-privileges:true
    environment:
      - TZ=Europe/Berlin
      - MILLY_PORT=27015
      - MILLY_API_PORT=8770
    volumes:
      - ./werte:/app/werte:ro
      - ./daten:/app/daten
    ports:
      - "27015:27015/udp"
      # Konto-API lokal binden und NUR über HTTPS-Reverse-Proxy (Caddy/Nginx) nach außen geben!
      - "127.0.0.1:8770:8770/tcp"
```

Starten mit:
```bash
docker compose up -d --build
```
Danach im Router **UDP Port `27015`** an die NAS-IP weiterleiten.

---

## Variante 3: Eigener Linux-VPS (Debian 12+ / Ubuntu 22.04+)

Ideal für eine feste öffentliche IPv4-Adresse ohne eigene Router-Freigabe.

### 1. Server direkt auf dem VPS kompilieren
```bash
sudo apt update && sudo apt install -y git cmake ninja-build g++ pkg-config python3
git clone https://github.com/SecretLUL/milly.git
cd milly
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_NUR_KERN=ON
cmake --build build/linux --target milly_server
```
*(Erfordert mindestens GCC 12 wegen Jolt Physics / C++20.)*

### 2. Firewall öffnen & starten
```bash
sudo ufw allow 27015/udp
./build/linux/bin/milly_server --koop --port 27015 --werte ./werte --daten ./daten --api-port 8770 --api-host 127.0.0.1
```

### 3. Optional: Online-Konten mit HTTPS-Reverse-Proxy einrichten
Millys Client kommuniziert mit der Konto-API ausschließlich über **HTTPS**. Richte dafür z. B. mit **Caddy** einen Reverse-Proxy ein:

```caddyfile
milly-api.deinedomain.de {
    reverse_proxy 127.0.0.1:8770
}
```

Anschließend können du und deine Freunde im Client (in `einstellungen.toml` neben `Milly.exe`) Server und Konto-API hinterlegen:

```toml
koop_server = "milly.deinedomain.de"
koop_port = 27015
konto_api = "https://milly-api.deinedomain.de"
```

*Ohne `konto_api` spielt Milly ganz normal lokal mit `spielstand.toml` und verbindet sich für Koop direkt per Server-Adresse + Port.*

---

## Automatisierte Deploy-Skripte (Optional)

Wenn du bereits mit SSH und Docker auf einem eigenen Server arbeitest, kopiere `werkzeuge/nas_lokal.beispiel.psd1` nach `werkzeuge/nas_lokal.psd1` (wird von Git ignoriert) und trage dort deine Server-Daten ein. Danach kannst du `werkzeuge\nas_koop_server.ps1` direkt nutzen.
