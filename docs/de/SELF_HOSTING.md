# Self-Hosting-Anleitung: Eigenen Milly-Server betreiben

Diese Anleitung erklärt Schritt für Schritt – auch ohne tiefe Server-Kenntnisse –, wie du deinen eigenen **Milly-Server (`milly_server`)** für dich und bis zu 9 Freunde betreibst.

> **Schnellstart mit KI-Assistent (`llms.txt`)**  
> Keine Lust, selbst zu raten, welche Variante für dein Heimnetz passt? Kopiere einfach diesen Prompt in ChatGPT, Claude oder Gemini – die KI führt dich dann wie ein Setup-Assistent Frage für Frage zur exakt passenden Konfiguration:
>
> ```text
> Lies https://milly.ammarnashar.dev/de/llms.txt und führe mich Schritt für Schritt wie ein Einrichtungs-Assistent durch das Setup meines eigenen Milly-Servers.
> ```

**Ports im Überblick:**
- **`27015/udp`** – Pflicht für das Spiel (ENet, **UDP** – nicht TCP!).
- **`8770/tcp`** – Optional für Online-Konten & Server-Spielstände (nur nötig mit `MILLY_ACCOUNT_MODE=1` und HTTPS-Reverse-Proxy).

---

## Variante 1: Empfohlen – Fertiges Docker-Image (NAS, Linux-VPS oder PC)

Seit `v1.0` baut GitHub bei jedem Release automatisch ein fertiges Linux-Server-Image auf **`ghcr.io/secretlul/milly-server`**. Du musst nichts mehr selbst kompilieren.

### 1. `docker-compose.yml` anlegen (12 Zeilen)

Erstelle auf deinem NAS oder Server einen leeren Ordner (z. B. `milly-server`) mit dieser [`docker-compose.yml`](../../docker-compose.yml):

```yaml
services:
  milly-server:
    image: ghcr.io/secretlul/milly-server:latest
    container_name: milly-server
    restart: unless-stopped
    read_only: true
    security_opt:
      - no-new-privileges:true
    environment:
      - TZ=Europe/Berlin
      - MILLY_PORT=27015
      # Optional: Alles sofort freischalten (Sandkasten-Koop):
      # - MILLY_UNLOCK_ALL=1
    ports:
      - "27015:27015/udp"
    mem_limit: 512m
```

### 2. Server starten
```bash
docker compose up -d
```
Im Standardmodus läuft der Server sofort im **Direkt-Koop**: Jeder Freund behält seinen lokalen Spielstand, und ihr braucht **kein** HTTPS-Zertifikat und **keine** Konten. Im Router (bzw. VPS-Firewall) einfach **UDP Port `27015`** freigeben – oder zusammen **Tailscale / ZeroTier** nutzen.

### 3. Server aktuell halten (Server-Updates!)
Während sich der Windows-Client von selbst aktualisieren kann, aktualisierst du deinen Docker-Server bei einem neuen Milly-Release mit einem einzigen Befehl:

```bash
docker compose pull && docker compose up -d
```

*(Tipp: Möchtest du selbst bestimmen, wann auf ein neues Netzwerk-Protokoll gewechselt wird, pinne statt `:latest` einen festen Release-Tag wie `image: ghcr.io/secretlul/milly-server:v1.0`.)*

### Optional: Online-Konten & Multi-Raum aktivieren (`MILLY_ACCOUNT_MODE=1`)
Falls du zentrale Online-Konten und Multi-Raum möchtest (erfordert zwingend eine Domain mit gültigem **HTTPS**-Zertifikat via Caddy oder Nginx Proxy Manager):

```yaml
services:
  milly-server:
    image: ghcr.io/secretlul/milly-server:latest
    container_name: milly-server
    restart: unless-stopped
    read_only: true
    security_opt:
      - no-new-privileges:true
    environment:
      - TZ=Europe/Berlin
      - MILLY_PORT=27015
      - MILLY_ACCOUNT_MODE=1
      - MILLY_API_PORT=8770
      - MILLY_API_HOST=0.0.0.0
    volumes:
      - ./data:/app/data
    ports:
      - "27015:27015/udp"
      - "127.0.0.1:8770:8770/tcp"
    mem_limit: 512m
```
Achte darauf, dass der lokale Ordner `./data` für UID `1000` schreibbar ist (`chown -R 1000:1000 ./data`).  
Beispiel-`Caddyfile` für das HTTPS-Zertifikat der Konto-API:
```caddyfile
milly-api.deinedomain.de {
    reverse_proxy 127.0.0.1:8770
}
```
Danach tragen deine Freunde die Adressen direkt im Spiel ein – eine Datei muss dafür niemand bearbeiten:
- **Konto-API:** Im Anmelde-Fenster (erscheint beim Start; sonst über **ANMELDEN** auf der Profilkarte) in der Zeile **SERVER-ADRESSE (API)** `https://milly-api.deinedomain.de` eintragen. Das gilt für „Anmelden“ und „Konto erstellen“; nach der ersten erfolgreichen Anmeldung merkt sich das Spiel die Adresse.
- **Spiel-Server:** Im Koop-Menü bei **Server** und **Port** `milly.deinedomain.de` und `27015` eintragen.

Wer die Werte lieber vorab verteilt, kann sie stattdessen in `settings.toml` neben `Milly.exe` setzen:
```toml
koop_server = "milly.deinedomain.de"
koop_port = 27015
konto_api = "https://milly-api.deinedomain.de"
```

---

## Variante 2: Ohne Docker auf dem eigenen Windows-PC (Spieleabend)

1. Nach dem Bau (`tools\build.bat release --ohne-linux`) liegt der Server unter `build\release\bin\milly_server.exe`.
2. In einer PowerShell im Projektordner starten:
   ```powershell
   .\build\release\bin\milly_server.exe --coop --port 27015 --config .\config
   ```
   *(Optional `--unlock-all` anhängen.)*
3. In der Windows-Firewall eingehend **UDP Port `27015`** erlauben.
4. **Im selben WLAN:** Freunde tippen deine LAN-IP (`ipconfig`) + Port `27015` ins Koop-Menü.  
   **Übers Internet ohne Router-Änderung:** Zusammen **Tailscale** oder **ZeroTier** nutzen und die dortige Server-IP eintragen.  
   **Über Router:** Portfreigabe **UDP `27015`** an deinen PC einrichten.

---

## Variante 3: Linux-VPS ohne Docker (selbst kompilieren)

Falls du auf Debian 12+ / Ubuntu 22.04+ ohne Docker direkt bauen möchtest (GCC ≥ 12 erforderlich):

```bash
sudo apt update && sudo apt install -y git cmake ninja-build g++ pkg-config python3
git clone https://github.com/SecretLUL/milly.git
cd milly
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON
cmake --build build/linux --target milly_server
sudo ufw allow 27015/udp
./build/linux/bin/milly_server --coop --port 27015 --config ./config
```
