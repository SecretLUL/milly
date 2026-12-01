# Self-Hosting Guide: Running Your Own Milly Server

This guide explains, step by step – even without deep server knowledge – how to run your own **Milly server (`milly_server`)** for yourself and up to 9 friends.

> **Quick start with an AI assistant (`llms.txt`)**  
> Not sure which option fits your home network? Simply copy this prompt into ChatGPT, Claude, or Gemini – the AI will then guide you like a setup assistant, question by question, to the exact right configuration:
>
> ```text
> Read https://milly.ammarnashar.dev/llms.txt and guide me step by step, like a setup wizard, through setting up my own Milly server.
> ```

**Ports at a glance:**
- **`27015/udp`** – Required for the game (ENet, **UDP** – not TCP!).
- **`8770/tcp`** – Optional for online accounts & server save data (only needed with `MILLY_ACCOUNT_MODE=1` and an HTTPS reverse proxy).

---

## Option 1: Recommended – Prebuilt Docker Image (NAS, Linux VPS, or PC)

Since `v1.0`, GitHub automatically builds a ready-made Linux server image for every release at **`ghcr.io/secretlul/milly-server`**. You no longer need to compile anything yourself.

### 1. Create `docker-compose.yml` (12 lines)

On your NAS or server, create an empty folder (e.g., `milly-server`) with this [`docker-compose.yml`](docker-compose.yml):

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
      # Optional: unlock everything right away (sandbox co-op):
      # - MILLY_UNLOCK_ALL=1
    ports:
      - "27015:27015/udp"
    mem_limit: 512m
```

### 2. Start the server
```bash
docker compose up -d
```
In the default mode, the server runs right away in **direct co-op**: each friend keeps their own local save data, and you do **not** need an HTTPS certificate or any accounts. In your router (or VPS firewall), simply open **UDP port `27015`** – or use **Tailscale / ZeroTier** instead.

### 3. Keep the server up to date (server updates!)
While the Windows client can update itself automatically, you update your Docker server with a single command when a new Milly release comes out:

```bash
docker compose pull && docker compose up -d
```

*(Tip: If you want to decide yourself when to switch to a new network protocol, pin a fixed release tag such as `image: ghcr.io/secretlul/milly-server:v1.0` instead of `:latest`.)*

### Optional: Enable Online Accounts & Multi-Room (`MILLY_ACCOUNT_MODE=1`)
If you want central online accounts and multi-room (this requires a domain with a valid **HTTPS** certificate via Caddy or Nginx Proxy Manager):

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
Make sure the local folder `./data` is writable for UID `1000` (`chown -R 1000:1000 ./data`).  
Example `Caddyfile` for the HTTPS certificate of the account API:
```caddyfile
milly-api.yourdomain.com {
    reverse_proxy 127.0.0.1:8770
}
```
Then your friends enter the addresses directly in the game – nobody has to edit a file:
- **Account API:** In the login window (shown at startup; otherwise via **LOG IN** on the profile card), enter `https://milly-api.yourdomain.com` in the **SERVER ADDRESS (API)** row. This applies to both "Log in" and "Create account"; after the first successful login the game remembers the address.
- **Game server:** In the co-op menu, enter `milly.yourdomain.com` and `27015` under **Server** and **Port**.

If you prefer to hand out the values in advance, you can set them in `settings.toml` next to `Milly.exe` instead:
```toml
koop_server = "milly.yourdomain.com"
koop_port = 27015
konto_api = "https://milly-api.yourdomain.com"
```

---

## Option 2: Without Docker on Your Own Windows PC (Game Night)

1. After the build (`tools\build.bat release --ohne-linux`), the server is located at `build\release\bin\milly_server.exe`.
2. Start it in a PowerShell window in the project folder:
   ```powershell
   .\build\release\bin\milly_server.exe --coop --port 27015 --config .\config
   ```
   *(Optionally append `--unlock-all`.)*
3. In the Windows Firewall, allow inbound **UDP port `27015`**.
4. **On the same Wi-Fi:** Your friends enter your LAN IP (`ipconfig`) plus port `27015` in the co-op menu.  
   **Over the internet without changing your router:** Use **Tailscale** or **ZeroTier** together and enter the server IP shown there.  
   **Via router:** Set up port forwarding for **UDP `27015`** to your PC.

---

## Option 3: Linux VPS Without Docker (Compile It Yourself)

If you want to build directly on Debian 12+ / Ubuntu 22.04+ without Docker (GCC ≥ 12 required):

```bash
sudo apt update && sudo apt install -y git cmake ninja-build g++ pkg-config python3
git clone https://github.com/SecretLUL/milly.git
cd milly
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON
cmake --build build/linux --target milly_server
sudo ufw allow 27015/udp
./build/linux/bin/milly_server --coop --port 27015 --config ./config
```
