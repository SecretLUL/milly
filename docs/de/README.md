# Milly

> English version: [README.md](../../README.md)

> *Ein schneller, nativer First-Person-PvE- & PvP-Shooter in C++20 ohne Engine (Solo, Koop bis 10 Spieler & 1v1-PvP, GNU GPL-3.0).*

![C++20](https://img.shields.io/badge/C%2B%2B-20-blue?style=flat-square)
![Lizenz](https://img.shields.io/badge/Lizenz-GNU%20GPL--3.0-orange?style=flat-square)
![Plattform](https://img.shields.io/badge/Client-Windows%20%26%20Linux-0C1014?style=flat-square)
![Server](https://img.shields.io/badge/Server-Windows%20%26%20Linux-0C1014?style=flat-square)
[![Website](https://img.shields.io/badge/Website-milly.ammarnashar.dev-F2A93B?style=flat-square)](https://milly.ammarnashar.dev)

![Milly Hauptmenü](../images/hero_main_menu.webp)

**Milly** ist ein schneller, nativer First-Person-PvE- & PvP-Shooter komplett in **C++20 ohne fertige Spiel-Engine**. Rein, schnell ballern, Waffen aufleveln, neue Attachments montieren, mit Freunden bis zu 10 Spielern gegen immer härtere Wellen und **Kommandant VEX** antreten – oder im **1v1-PvP-Duell** in der Killhouse-Trainingshalle gegeneinander spielen.

---

## Highlights

- **18 prozedurale 3D-Waffen:** Sturmgewehre, MPs, Schrotflinten, DMR, Scharfschützengewehr, LMG, Pistolen sowie Spezialwaffen (M32-Granatwerfer, RPG-7, Armbrust, M2-Flammenwerfer, M134-A2 Minigun) – jedes Modell aus Code gebaut.
- **Taktische Werkbank & 41 Skins:** 12 Attachment-Slots mit spürbarem Gewichtssystem (Visiere inkl. Wärmebild durch Rauch, Schalldämpfer, Zweibein, Unterlauf-Werfer/-Schrot, Laser, Taschenlampe u. v. m.), 41 Tarnmuster und 5 Trophäen-Anhänger.
- **8 reguläre Gegner, 4 Wellen-Bosse & Endboss VEX:** Kletternde Einheiten (286 NavMesh-Kletter-Links), Juggernaut, Pyromane, Phantom, Techniker samt Geschützen und der 5,5 m große **Kommandant VEX** mit 3 Phasen und zerstörbaren Modulen.
- **5 Feldausrüstungen & 8 Killserien:** Munitions-/Plattenkiste, Sanitäter-Station, Spezial-Magazin, Notfall-Adrenalin sowie UAV, Stör-Impuls, Selbstschuss-Geschütz, Jäger-Drohnen, Mörser, Napalm, Kampf-Overdrive & Juggernaut-Anzug.
- **Spieler-Profil & Koop bis 10 Spieler:** 15 Charakter-Skins, 12 Accessoires, 19 Profilbilder, 11 Banner, 2×5-Lobby, Ping-System (`[V]`), Last-Stand-Pistole, autoritäre Server-Konten und eigener dedizierter Server (`milly_server`).
- **1v1-PvP-Duell (Killhouse):** First-to-7-Rundenduell in einer symmetrischen Indoor-Trainingshalle (`30 × 22 m`) mit durchschießbaren Sperrholz-Wänden, 60-s-Runden + 15-s-Gunfight-Overtime-Zone, optionalem **Spiegel-Zufallswaffe**-Modus (alle 2 Runden identische Zufalls-Kits), eigener PvP-Balance (`config/pvp.toml`), separaten PvP-Statistiken, Revanche-Abstimmung sowie Offiziellem Server & Self-Hosting.
- **Deterministischer 60-Hz-Kern:** Sauber getrennt zwischen `core/` (ohne Grafik/Sound, bitgleich auf Windows & Linux) und `client/` (OpenGL 4.3, Dear ImGui, miniaudio).

---

## Download & Installation (Windows & Linux)

Die fertigen Pakete gibt es direkt auf der Landingpage oder in den GitHub Releases:

- **Landingpage:** [milly.ammarnashar.dev](https://milly.ammarnashar.dev)
- **GitHub Releases:** [`Milly_Setup.exe`](https://github.com/SecretLUL/milly/releases/latest) (Windows) & [`Milly-Linux-x86_64.tar.gz`](https://github.com/SecretLUL/milly/releases/latest) (Linux)

**Windows 10/11:**
1. **`Milly_Setup.exe`** herunterladen und starten *(läuft ohne Administratorrechte im lokalen Benutzerordner)*.
2. **Hinweis zu Windows SmartScreen:** Da Milly ein kostenloses Open-Source-Hobbyprojekt ohne kostenpflichtiges Code-Signing-Zertifikat ist, kann Windows beim ersten Start *„Der Computer wurde durch Windows geschützt“* anzeigen. Klicke dort einfach auf **„Weitere Informationen“ → „Trotzdem ausführen“**.
3. Beim ersten Spielstart kurz Maus-Empfindlichkeit, Sichtfeld und Namen festlegen und loslegen.

**Linux (x86_64):**
1. **`Milly-Linux-x86_64.tar.gz`** herunterladen und entpacken (`tar -xzf Milly-Linux-x86_64.tar.gz && cd milly-linux`).
2. Spiel mit **`./Milly`** *(oder `./run.sh`)* starten — benötigt einen OpenGL-4.3-Treiber (Mesa / NVIDIA / AMD) und X11/XWayland.

---

## Selbst bauen (Windows & Linux)

Alle Drittbibliotheken (`raylib`, `Jolt Physics`, `miniaudio`, `Dear ImGui`, `rlImGui`, `Recast/Detour`, `ENet`, `toml++`, `nanosvg`, `doctest`) sind in [`CMakeLists.txt`](../../CMakeLists.txt) fest gepinnt und werden beim ersten CMake-Lauf automatisch geladen.

### Windows 10/11

```powershell
winget install Git.Git
winget install Kitware.CMake
winget install Ninja-build.Ninja
winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

Optional: **Docker Desktop** (für den Linux-Server-Bau & Linux-Tests) und **Python 3** (für einzelne Werkzeug-Skripte) sowie **Inno Setup 6** (`JRSoftware.InnoSetup`) für `Milly_Setup.exe`.

```powershell
# Schnellbau (nur Windows Client, Server & Tests):
tools\build.bat release --no-linux

# Spiel starten:
.\Milly.exe

# Alle Kern-Tests ausführen (doctest):
.\build\release\bin\milly_tests.exe

# Linux-Server + Linux-Tests bauen (Docker erforderlich):
tools\build.bat linux
```

### Linux (x86_64)

Voraussetzungen: GCC ≥ 12 (oder Clang), CMake ≥ 3.24, Ninja, OpenGL-4.3-Treiber (Mesa / NVIDIA / AMD), X11 (oder XWayland) und `libcurl` (für Online-Konten).

```bash
# Ubuntu / Debian:
sudo apt install build-essential cmake ninja-build git libgl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libcurl4-openssl-dev

# Client, Server & Tests bauen:
./tools/build_linux.sh release --tests

# Spiel starten:
./Milly

# Optional: fertiges Linux-Paket erzeugen (output/Milly-Linux-x86_64.tar.gz):
./tools/package_linux.sh
```

Weitere Bau-, Test- und Prüfbild-Befehle findest du in [`docs/DEVELOPER_REFERENCE.md`](../DEVELOPER_REFERENCE.md).

---

## Self-Hosting (Eigenen Koop- & 1v1-PvP-Server betreiben)

Standardmäßig verbindet sich Milly mit dem **offiziellen EU-Server** (`play.milly.ammarnashar.dev`), über den Online-Konten sowie öffentliche und private Koop- & 1v1-PvP-Räume laufen. Wenn du stattdessen solo/offline spielst oder deinen eigenen privaten Direkt-Server (`milly_server`, UDP `27015`, für Koop und 1v1-PvP mit lokalem Spielstand) hosten willst, stellst du im Koop- oder 1v1-PvP-Menü einfach das Dropdown **SERVER** auf **Self-Hosted** um:

- **Docker-Einzeiler (NAS / Linux-VPS):** Fertiges Image unter [`ghcr.io/secretlul/milly-server:latest`](https://github.com/SecretLUL/milly/pkgs/container/milly-server) + fertige [`docker-compose.yml`](../../docker-compose.yml) (Updates per `docker compose pull && docker compose up -d`).
- **KI-Setup-Assistent (`llms.txt`):** Link [`https://milly.ammarnashar.dev/de/llms.txt`](https://milly.ammarnashar.dev/de/llms.txt) in ChatGPT/Claude/Gemini einfügen und per Wizard Schritt für Schritt einrichten lassen.
- **Ausführliche Anleitung:** Siehe **[`SELF_HOSTING.md`](SELF_HOSTING.md)** (Docker, Windows-PC und Linux-VPS).

---

## Architektur & Mitwirken

```text
├── core/      Deterministischer 60-Hz-Spielkern (Windows & Linux bitgleich)
├── client/    OpenGL-4.3-Renderer, 3D-Waffenmodelle, Audio, HUD & ImGui-Menüs
├── server/    Headless-Server (milly_server) für Windows & Linux (Koop & 1v1-PvP)
├── config/    TOML-Konfigurationen für Waffen, Gegner, Wellen, PvP & Fortschritt (Live-Reload)
├── assets/    Sounds (CC0/Eigenwerk), Schriften (SIL OFL), SVG-Symbole, Shader
├── tests/     Umfangreiche doctest-Testsuite (Kern, Netz, PvP, Bosse, Waffen-Geometrie)
├── docs/      Dokumentation & statische Landingpage (milly.ammarnashar.dev)
└── tools/     Build-, Installer-, Prüf- und Deploy-Skripte
```

Hinweise zur Entwicklung und Code-Konventionen stehen in [`AGENTS.md`](../../AGENTS.md) und [`docs/PLAN.md`](../PLAN.md). Beiträge per Pull Request sind willkommen!

---

## Lizenz & Urheber

Dieses Projekt steht unter der **GNU General Public License v3.0** ([`LICENSE`](../../LICENSE)).  
Copyright © 2026 **Ammar Nashar (`SecretLUL`)**.

Alle verwendeten Drittbibliotheken und freien Sound-/Schrift-/Shader-Quellen sind mit ihren Lizenzen in [`docs/TECH_NOTES.md`](../TECH_NOTES.md) und [`docs/LICENSES.md`](../LICENSES.md) aufgeführt.
