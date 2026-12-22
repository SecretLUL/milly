# Milly – Developer & Testing Reference

> Reference for build commands, PC setup, launcher scripts, and test flags. Open only when needed — mandatory workflow rules live in [`AGENTS.md`](../AGENTS.md).

---

## 1. Setup on a New Windows PC (x64)

1. **Visual Studio 2022 Build Tools** (or Visual Studio) with the *Desktop development with C++* workload (`tools\build.bat` automatically locates `cl.exe` via `vswhere`).
2. **CMake** (≥ 3.24), **Ninja**, **Git**, and **GitHub CLI (`gh`, run `gh auth login` once)** on `PATH`.
3. *Optional:* **Python 3** (for `tools\weapon_check.py`, `tools\icons_from_model.py`) and **Docker Desktop** (for Linux server builds & Linux core tests in Debian 12).
4. On the **first build**, CMake automatically fetches all dependencies from `CMakeLists.txt` via `FetchContent` into `build\` (requires internet access).

---

## 2. Build & Release Commands

> **Automatic NAS guard in `tools\build.bat`:** Checks `%USERPROFILE%\.ssh\id_ed25519` + `known_hosts`, branch `main`, and `NET_PROTOCOL_VERSION`.
> - On the owner's PC (`main`, matching protocol): builds Windows release + Linux server in Docker (without tests) and deploys server + `config\*.toml` to NAS with staging, backup, health check, and rollback.
> - On a protocol version bump, `tools\build.bat` blocks the NAS deploy and directs to `release.bat`.
> - On feature branches or contributor machines, NAS deployment is skipped automatically.
> - **Close any running `Milly.exe` first**, otherwise `tools\build.bat` exits with code `3`.

| Command | What it does | When to use |
|---|---|---|
| `tools\build.bat` / `tools\build.bat release` | Windows release (`Milly.exe`, `milly.exe`, `milly_tests.exe`, `milly_server.exe`); on owner's PC on `main` also builds Linux server & deploys to NAS | Default |
| `tools\build.bat release --no-linux` / `--no-nas` | Windows release only | Fast local iteration |
| `tools\build.bat core` | Core simulation, `milly_tests.exe`, `milly_server.exe` only | Fast core/test loops |
| `tools\build.bat debug` / `tools\build.bat asan` | Debug build / Debug with AddressSanitizer | Debugging & memory checks |
| `cmake -S . -B build\nopch -G Ninja -DMILLY_CORE_ONLY=ON -DMILLY_PCH=OFF` + `cmake --build build\nopch` | Core tests without precompiled headers (PCH) | Verify every test file includes its own headers |
| `tools\build.bat linux` | Linux build & Linux core tests inside Docker container (Debian 12) | GCC/Linux verification on Windows |
| `./tools/build_linux.sh [release\|debug\|asan\|core] [--tests]` | Native Linux build (client `./Milly`, `milly_server`, `milly_tests`) | Directly on Linux |
| `./tools/package_linux.sh` | Packages portable Linux archive (`output/Milly-Linux-x86_64.tar.gz`) | Linux distribution |
| `release.bat` *(owner only, `main`)* | Windows release + smoke tests (~4.5 s) + signed update package + Linux server & NAS deploy + GitHub push (`--full-tests`, `--no-push`, `--no-build`, `--help`). **Without arguments opens an interactive menu** (`tools\release_menu.ps1`); `--no-menu` runs quick release directly. With `--version vX.Y.Z` also builds public `Milly_Setup.exe` (verified clean of private server addresses), git tag & GitHub release (triggers Docker build) | Before publishing releases |

---

## 3. Essential Verification & Test Commands

> **Mandatory:** Automated `milly` runs MUST **always** pass `--mute` (or `--volume 0`) and **always** use `--sandbox` or temporary file paths (`--save`, `--builds`, `--settings` under `output/...`).

```powershell
# All core unit tests (or filter to a specific suite)
.\build\release\bin\milly_tests.exe
.\build\release\bin\milly_tests.exe -sf="*test_weapons_geometry*"

# Weapon build pipeline (geometry checker, 6-view studio sheet, 1-cm grid, SVG icon)
.\build\release\bin\milly.exe --check-weapons all
python tools\weapon_new.py m249 --name "M249" --like mg4 --length-cm 103 --unlock-level 27  # register a new weapon
python tools\weapon_reference.py kar98k --name "Karabiner 98k" --length-cm 111 --source "URL"
python tools\weapon_check.py assault_rifle
python tools\weapon_check.py assault_rifle --build "optic=holo,cosmetic=camo_streak_energy" --reference image.png
python tools\weapon_check.py --grid-template image.png --length-cm 82
python tools\icons_from_model.py <weapon_id>

# Hidden, silent menu screenshot (e.g., workbench, main menu, progress, co-op, pvp_online, lobby)
.\build\release\bin\milly.exe --hidden --mute --sandbox --test-image workbench --build "primary=assault_rifle;assault_rifle:cosmetic=camo_magma" --window 1920x1080 --resolution 1920x1080 --output output\test_workbench

# Hidden, silent in-game screenshot (shooting range; Key I = bit 1048576, Key 2 = bit 262144)
.\build\release\bin\milly.exe --hidden --mute --fast --sandbox --scene range --build "primary=assault_rifle;assault_rifle:cosmetic=camo_magma" --test-buttons 1048576 --screenshot-tick 45 --end-tick 46 --window 1920x1080 --resolution 1920x1080 --output output\test_inspect

# Local co-op server for testing (omit --data to allow local test flags)
.\build\release\bin\milly_server.exe --coop --port 27990 --coop-duration 30

# Full verification test fleet (milestones / broad changes only)
powershell -ExecutionPolicy Bypass -File tools\checks.ps1
powershell -ExecutionPolicy Bypass -File tools\checks.ps1 -OhneLinux

# Show all available CLI options
.\build\release\bin\milly.exe --hilfe
.\build\release\bin\milly_server.exe --hilfe
```

### Common Test Flags
- **Scenes & bots:** `--scene waves|range|trial|pvp1v1` (`killhouse` alias for `pvp1v1`), `--create-recording FILE --seed N --ticks N`, `--replay FILE`, `--hidden --fast --mute`, `--screenshot-tick N --end-tick N`.
- **Menu screenshots (`--test-image NAME`):** `main_menu`, `play`, `play_fortress|pvp|range`, `pause`, `quit_prompt`, `workbench`, `loadout`, `progress`, `progress_weapons`, `stats`, `settings`, `settings_controls|display|audio|hud|conflict|defaults`, `results`, `coop`, `pvp`, `pvp_online`, `lobby` (with `--server`/`--port`), `icons`, `loading`, `main_menu_online`, `profile`, `profile_banner`, `profile_skin`, `profile_accessories` (Player Profile: do **not** use `--sandbox`, otherwise the profile card is hidden — instead point `--save`/`--builds` at copies under `output/`).
- **Special test flags:** `--test-enemies`, `--test-enemies-new`, `--test-scoreboard`, `--test-armor X`, `--test-smoke x,y,z`, `--test-camera`, `--test-look`, `--test-profile-yaw DEG` (rotate profile character preview, 180 = rear view), `--test-pos`, `--test-no-effects`, `--test-no-hud`, `--test-flow workbench_test|sandbox|range` (always with temporary copies for `--save`, `--builds`, `--settings`), `--today YYYY-MM-DD`.
- **Server test flags (local only, without `--data`):** `--test-killstreaks-ready`, `--test-enemies`.
- **Log check:** Verify output logs contain `Icons: none missing` and `Texts: none missing`.

---

## 4. Directory & Launcher Overview

| Path | Contents |
|---|---|
| `core/` | Deterministic 60 Hz game simulation without graphics/audio (bit-identical on Windows & Linux) |
| `client/` | Windowing, OpenGL renderer, 3D weapons (`client/weapons/*.cpp`), effects, audio (`miniaudio`), HUD & menus (`Dear ImGui`) |
| `server/` | `milly_server` (headless co-op, 1v1 PvP & online-solo server + load test) |
| `config/` | Gameplay tuning TOMLs (`weapons`, `attachments`, `progress`, `enemies`, `player`, `perks`, `waves`, `pvp`) with live reload |
| `assets/` | GLSL 330 shaders (`shader/`), sounds (`sounds/`), SVGs (`icons/`), fonts (`fonts/`), UI strings (`lang/en.toml`, `lang/de.toml`, `lang/de_terms.toml`) |
| `docs/` | Project documentation (`PLAN.md`, `SELF_HOSTING.md`, `DEVELOPER_REFERENCE.md`, `TECH_NOTES.md`, `WEAPON_WORKFLOW.md`, `LICENSES.md`), static landing page (`index.html`, `de/`), and `llms.txt` |
| `tests/` | Automated `doctest` core test suite |
| `tools/` | Test suite (`checks.ps1`), weapon checks (`weapon_check.py`, `icons_from_model.py`), Docker/NAS/installer scripts, launcher helpers (`start/`) |

**Launchers for players:** `Milly.exe` / `Milly` in the project root (opens main menu without a console window); convenience scripts under `tools/start/` (`Start Game.bat`, `Start Shooting Range.bat`, `Start Sandbox.bat`, `Start Local Co-op Server.bat`, `Run Checks.bat`, `Start Stress Test.bat`).
