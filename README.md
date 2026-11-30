# Milly

> *A fast, engine-free native First-Person PvE Shooter written in C++20 (Solo & up to 10-player Co-op, GNU GPL-3.0).*

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue?style=flat-square)
![Lizenz](https://img.shields.io/badge/Lizenz-GNU%20GPL--3.0-orange?style=flat-square)
![Plattform](https://img.shields.io/badge/Client-Windows%2010%2F11-0C1014?style=flat-square)
![Server](https://img.shields.io/badge/Server-Windows%20%26%20Linux-0C1014?style=flat-square)
[![Website](https://img.shields.io/badge/Website-milly.ammarnashar.dev-F2A93B?style=flat-square)](https://milly.ammarnashar.dev)

![Milly main menu](docs/bilder/hero_hauptmenue.webp)

**Milly** is a fast, native first-person PvE shooter built entirely in **C++20 without an off-the-shelf game engine**. Dive in, blast away, level up your weapons, mount new attachments, and team up with up to 10 players in co-op against ever-harder waves. Defeat **Commander VEX** every 10 waves.

---

## Highlights (v1.0)

- **18 procedural 3D weapons:** assault rifles, SMGs, shotguns, DMR, sniper rifle, LMG, pistols, and special weapons (M32 grenade launcher, RPG-7, crossbow, M2 flamethrower, M134-A2 minigun) – every model built from code.
- **Tactical Workbench & 41 skins:** 12 attachment slots with a noticeable weight system (scopes, including thermal imaging through smoke, suppressors, bipods, underbarrel launchers/shotguns, lasers, flashlights, and many more), 41 camouflage patterns, and 5 trophy charms.
- **8 regular enemies, 4 wave bosses & final boss VEX:** climbing units (286 NavMesh climb links), the Juggernaut, the Pyromaniac, the Phantom, the Technician along with its turrets, and the 5.5 m tall **Commander VEX** with 3 phases and destructible modules.
- **5 field upgrades & 8 killstreaks:** ammo/plate crate, medic station, special magazine, emergency adrenaline, plus UAV, jamming pulse, auto-turret, hunter drones, mortar, napalm, combat overdrive, and Juggernaut suit.
- **Player profile & co-op for up to 10 players:** 15 character skins, 12 accessories, 19 profile pictures, 11 banners, a 2×5 lobby, ping system (`[V]`), last-stand pistol, authoritative server accounts, and your own dedicated server (`milly_server`).
- **Deterministic 60 Hz core:** cleanly separated between `kern/` (no graphics/sound, bit-identical on Windows & Linux) and `darstellung/` (OpenGL 4.3, Dear ImGui, miniaudio).

---

## Download & Installation (Windows 10/11)

The ready-made Windows installer is available directly on the landing page or in the GitHub Releases:

- **Landing page:** [milly.ammarnashar.dev](https://milly.ammarnashar.dev)
- **GitHub Releases:** [`Milly_Setup.exe`](https://github.com/SecretLUL/milly/releases/latest)

**How to install Milly:**
1. Download and run **`Milly_Setup.exe`** *(runs without administrator rights, in your local user folder)*.
2. **Note on Windows SmartScreen:** Because Milly is a free, open-source hobby project without a paid code-signing certificate, Windows may show *"Windows protected your PC"* on first launch. Simply click **"More info" → "Run anyway"**.
3. On first launch, quickly set your mouse sensitivity, field of view, and name, and you're ready to go.

---

## Build It Yourself (Windows & Linux Server)

### Requirements (Windows 10/11)

All third-party libraries (`raylib`, `Jolt Physics`, `miniaudio`, `Dear ImGui`, `rlImGui`, `Recast/Detour`, `ENet`, `toml++`, `nanosvg`, `doctest`) are pinned to fixed versions in [`CMakeLists.txt`](CMakeLists.txt) and are downloaded automatically on the first CMake run.

```powershell
winget install Git.Git
winget install Kitware.CMake
winget install Ninja-build.Ninja
winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

Optional: **Docker Desktop** (for building the Linux server & running Linux tests), **Python 3** (for individual tool scripts), and **Inno Setup 6** (`JRSoftware.InnoSetup`) for `Milly_Setup.exe`.

### Build & Run Tests

```powershell
# Quick build (Windows client, server & tests only):
werkzeuge\bauen.bat release --ohne-linux

# Start the game:
.\Milly.exe

# Run all core tests (doctest):
.\build\release\bin\milly_tests.exe

# Build the Linux server + Linux tests (Docker required):
werkzeuge\bauen.bat linux
```

You can find more build, test, and verification-image commands in [`werkzeuge/ENTWICKLER_REFERENZ.md`](werkzeuge/ENTWICKLER_REFERENZ.md).

---

## Self-Hosting (Run Your Own Co-op Server)

Milly does **not** ship with any preconfigured central server in the public release – you either play solo/offline or host your own `milly_server` for yourself and your friends.

- **Docker one-liner (NAS / Linux VPS):** Ready-made image at [`ghcr.io/secretlul/milly-server:latest`](https://github.com/SecretLUL/milly/pkgs/container/milly-server) plus the ready-made [`docker-compose.yml`](docker-compose.yml) (update with `docker compose pull && docker compose up -d`).
- **AI setup assistant (`llms.txt`):** Paste the link [`https://milly.ammarnashar.dev/llms.txt`](https://milly.ammarnashar.dev/llms.txt) into ChatGPT, Claude, or Gemini and let the wizard guide you through the setup step by step.
- **Detailed guide:** See **[`SELF_HOSTING.md`](SELF_HOSTING.md)** (Docker, Windows PC, and Linux VPS).

---

## Architecture & Contributing

```text
├── kern/          Deterministischer 60-Hz-Spielkern (Windows & Linux bitgleich)
├── darstellung/   OpenGL-4.3-Renderer, 3D-Waffenmodelle, Audio, HUD & ImGui-Menüs
├── server/        Headless-Server (milly_server) für Windows & Linux
├── werte/         TOML-Konfigurationen für Waffen, Gegner, Wellen & Fortschritt (Live-Reload)
├── assets/        Sounds (CC0/Eigenwerk), Schriften (SIL OFL), SVG-Symbole, Shader
├── tests/         Umfangreiche doctest-Testsuite (Kern, Netz, Bosse, Waffen-Geometrie)
├── docs/          Statische deutsche Landingpage (milly.ammarnashar.dev)
└── werkzeuge/     Build-, Installer-, Prüf- und Deploy-Skripte
```

Notes on development and code conventions can be found in [`AGENTS.md`](AGENTS.md) and [`PLAN.md`](PLAN.md). Pull requests are welcome!

---

## License & Copyright

This project is licensed under the **GNU General Public License v3.0** ([`LICENSE`](LICENSE)).  
Copyright © 2026 **Ammar Nashar (`SecretLUL`)**.

All third-party libraries and the free sound, font, and shader sources used are listed with their licenses in [`werkzeuge/TECHNIK_NOTIZEN.md`](werkzeuge/TECHNIK_NOTIZEN.md) and [`assets/LIZENZEN.md`](assets/LIZENZEN.md).
