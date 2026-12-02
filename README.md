# Milly

> *A fast, engine-free native First-Person PvE & PvP Shooter written in C++20 (Solo, up to 10-player Co-op & 1v1 PvP, GNU GPL-3.0).*
>
> Deutsche Fassung: [docs/de/README.md](docs/de/README.md)

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue?style=flat-square)
![License](https://img.shields.io/badge/License-GNU%20GPL--3.0-orange?style=flat-square)
![Platform](https://img.shields.io/badge/Client-Windows%20%26%20Linux-0C1014?style=flat-square)
![Server](https://img.shields.io/badge/Server-Windows%20%26%20Linux-0C1014?style=flat-square)
[![Website](https://img.shields.io/badge/Website-milly.ammarnashar.dev-F2A93B?style=flat-square)](https://milly.ammarnashar.dev)

![Milly main menu](docs/images/hero_main_menu.webp)

**Milly** is a fast, native first-person PvE & PvP shooter built entirely in **C++20 without an off-the-shelf game engine**. Dive in, blast away, level up your weapons, mount new attachments, team up with up to 10 players in co-op against ever-harder waves and **Commander VEX**, or face off in **1v1 PvP Duels** inside the Killhouse training hall.

---

## Highlights

- **18 procedural 3D weapons:** assault rifles, SMGs, shotguns, DMR, sniper rifle, LMG, pistols, and special weapons (M32 grenade launcher, RPG-7, crossbow, M2 flamethrower, M134-A2 minigun) – every model built from code.
- **Tactical Workbench & 41 skins:** 12 attachment slots with a noticeable weight system (scopes, including thermal imaging through smoke, suppressors, bipods, underbarrel launchers/shotguns, lasers, flashlights, and many more), 41 camouflage patterns, and 5 trophy charms.
- **8 regular enemies, 4 wave bosses & final boss VEX:** climbing units (286 NavMesh climb links), the Juggernaut, the Pyromaniac, the Phantom, the Technician along with its turrets, and the 5.5 m tall **Commander VEX** with 3 phases and destructible modules.
- **5 field upgrades & 8 killstreaks:** ammo/plate crate, medic station, special magazine, emergency adrenaline, plus UAV, jamming pulse, auto-turret, hunter drones, mortar, napalm, combat overdrive, and Juggernaut suit.
- **Player profile & co-op for up to 10 players:** 15 character skins, 12 accessories, 19 profile pictures, 11 banners, a 2×5 lobby, ping system (`[V]`), last-stand pistol, authoritative server accounts, and your own dedicated server (`milly_server`).
- **1v1 PvP Duel (Killhouse):** First-to-7 round duel in a symmetrical indoor training hall (`30 × 22 m`) with penetrable plywood cover, 60 s rounds + 15 s Gunfight Overtime tiebreaker zone, optional **Mirror Random Weapon** mode (identical random kits every 2 rounds), CoD/Arena TTK (`config/pvp.toml`), separate PvP stats, Rematch voting, and Official Server + Self-Hosted support.
- **Deterministic 60 Hz core:** cleanly separated between `core/` (no graphics/sound, bit-identical on Windows & Linux) and `client/` (OpenGL 4.3, Dear ImGui, miniaudio).

---

## Download & Installation (Windows & Linux)

Ready-made releases are available on the landing page and in GitHub Releases:

- **Landing page:** [milly.ammarnashar.dev](https://milly.ammarnashar.dev)
- **GitHub Releases:** [`Milly_Setup.exe`](https://github.com/SecretLUL/milly/releases/latest) (Windows) & [`Milly-Linux-x86_64.tar.gz`](https://github.com/SecretLUL/milly/releases/latest) (Linux)

**Windows 10/11:**
1. Download and run **`Milly_Setup.exe`** *(runs without administrator rights, in your local user folder)*.
2. **Note on Windows SmartScreen:** Because Milly is a free, open-source hobby project without a paid code-signing certificate, Windows may show *"Windows protected your PC"* on first launch. Simply click **"More info" → "Run anyway"**.
3. On first launch, quickly set your mouse sensitivity, field of view, and name, and you're ready to go.

**Linux (x86_64):**
1. Download and extract **`Milly-Linux-x86_64.tar.gz`** (`tar -xzf Milly-Linux-x86_64.tar.gz && cd milly-linux`).
2. Start the game with **`./Milly`** *(or `./run.sh`)* — requires an OpenGL 4.3 GPU driver (Mesa / NVIDIA / AMD) and X11/XWayland.

---

## Build It Yourself (Windows & Linux)

All third-party libraries (`raylib`, `Jolt Physics`, `miniaudio`, `Dear ImGui`, `rlImGui`, `Recast/Detour`, `ENet`, `toml++`, `nanosvg`, `doctest`) are pinned to fixed versions in [`CMakeLists.txt`](CMakeLists.txt) and are downloaded automatically on the first CMake run.

### Windows 10/11

```powershell
winget install Git.Git
winget install Kitware.CMake
winget install Ninja-build.Ninja
winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

Optional: **Docker Desktop** (for building the Linux server & running Linux tests), **Python 3** (for individual tool scripts), and **Inno Setup 6** (`JRSoftware.InnoSetup`) for `Milly_Setup.exe`.

```powershell
# Quick build (Windows client, server & tests only):
tools\build.bat release --no-linux

# Start the game:
.\Milly.exe

# Run all core tests (doctest):
.\build\release\bin\milly_tests.exe

# Build the Linux server + Linux tests (Docker required):
tools\build.bat linux
```

### Linux (x86_64)

Requirements: GCC 12+ (or Clang), CMake ≥ 3.24, Ninja, OpenGL 4.3 GPU driver (Mesa / NVIDIA / AMD), X11 (or XWayland), and `libcurl` (for online accounts).

```bash
# Ubuntu / Debian:
sudo apt install build-essential cmake ninja-build git libgl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libcurl4-openssl-dev

# Build client, server & tests:
./tools/build_linux.sh release --tests

# Start the game:
./Milly

# Optional: create a portable tarball (output/Milly-Linux-x86_64.tar.gz):
./tools/package_linux.sh
```

You can find more build, test, and verification-image commands in [`docs/DEVELOPER_REFERENCE.md`](docs/DEVELOPER_REFERENCE.md).

---

## Self-Hosting (Run Your Own Co-op & 1v1 PvP Server)

By default, Milly connects to the **official EU server** (`play.milly.ammarnashar.dev`), where online accounts and public/private co-op & 1v1 PvP rooms live. If you want to play offline/solo or host your own private direct server (`milly_server`, UDP `27015`, supporting both co-op and 1v1 PvP with each player's local save), just switch the **SERVER** dropdown in the Co-op or 1v1 PvP menu to **Self-Hosted**:

- **Docker one-liner (NAS / Linux VPS):** Ready-made image at [`ghcr.io/secretlul/milly-server:latest`](https://github.com/SecretLUL/milly/pkgs/container/milly-server) plus the ready-made [`docker-compose.yml`](docker-compose.yml) (update with `docker compose pull && docker compose up -d`).
- **AI setup assistant (`llms.txt`):** Paste the link [`https://milly.ammarnashar.dev/llms.txt`](https://milly.ammarnashar.dev/llms.txt) into ChatGPT, Claude, or Gemini and let the wizard guide you through the setup step by step.
- **Detailed guide:** See **[`docs/SELF_HOSTING.md`](docs/SELF_HOSTING.md)** (Docker, Windows PC, and Linux VPS).

---

## Architecture & Contributing

```text
├── core/      Deterministic 60 Hz game core (bit-identical on Windows & Linux)
├── client/    OpenGL 4.3 renderer, 3D weapon models, audio, HUD & ImGui menus
├── server/    Headless server (milly_server) for Windows & Linux (Co-op & 1v1 PvP)
├── config/    TOML configs for weapons, enemies, waves, PvP & progression (live reload)
├── assets/    Sounds (CC0/own work), fonts (SIL OFL), SVG icons, shaders
├── tests/     Extensive doctest suite (core, netcode, PvP, bosses, weapon geometry)
├── docs/      Documentation & static landing page in English & German (milly.ammarnashar.dev)
└── tools/     Build, installer, test and deploy scripts
```

Notes on development and code conventions can be found in [`AGENTS.md`](AGENTS.md) and [`docs/PLAN.md`](docs/PLAN.md). Pull requests are welcome!

---

## License & Copyright

This project is licensed under the **GNU General Public License v3.0** ([`LICENSE`](LICENSE)).  
Copyright © 2026 **Ammar Nashar (`SecretLUL`)**.

All third-party libraries and the free sound, font, and shader sources used are listed with their licenses in [`docs/TECH_NOTES.md`](docs/TECH_NOTES.md) and [`docs/LICENSES.md`](docs/LICENSES.md).
