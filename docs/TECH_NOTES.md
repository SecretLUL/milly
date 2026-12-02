# Milly – Technical Notes, Build Environment & Known Pitfalls

> Technical reference. Open when dealing with build, graphics, physics, NavMesh, or server questions.

---

## 1. Build Environment & Server Deployment (Overview)

- **Windows toolchain:** VS 2022 Build Tools (`cl.exe` is not on `PATH`; loaded via `vcvars64.bat` / `tools\build.bat`), CMake ≥ 3.24, Ninja, Git, Python 3.12 (for helper scripts), optional Docker Desktop (WSL2 backend; `milly-linux` image on Debian 12 for Linux server & Linux core tests), and Inno Setup 6 (`ISCC.exe`) for `Milly_Setup.exe`.
- **Project repository:** `https://github.com/SecretLUL/milly` (GNU GPL-3.0).
- **Dedicated Linux server (`milly_server`):** Runs via Docker Compose (`milly-server` on UDP 27015 + account API on TCP 8770 + optional `milly-web` for the static site); private server/SSH settings belong locally in `tools/nas_local.psd1` (gitignored; template in `tools/nas_local.example.psd1`).
- **SSH rule:** Server scripts use SSH key files exclusively (`%USERPROFILE%\.ssh\id_ed25519`); never prompt for or hardcode passwords.

### Rule for Visible / Fullscreen Runs & Benchmarks
- Developers often use their machine alongside background tests.
- **Before any fullscreen run, audible run, or live-input test** (`workbench_inputs_check.ps1`, `Start Stress Test.bat`, `--fullscreen`, `--benchmark`), check running processes (`Get-Process` on Windows) to ensure no fullscreen game/app is active — otherwise ask first or use `--hidden --mute`.
- Graphics tests require an active desktop session (or `xvfb-run` on headless Linux). FPS benchmarks are only meaningful without competing workloads.

---

## 2. Dependency Stack (C++20 without an Engine, Pinned in `CMakeLists.txt`)

| Role | Library | License | Notes |
|---|---|---|---|
| Windowing, input, OpenGL 4.3 | **raylib** 6.2 (without `raudio`) | zlib | Raw mouse input, render targets |
| 3D audio | **miniaudio** 0.11.26 | MIT-0 / PD | Bundled directly (not raylib's copy) |
| Physics & collision | **Jolt Physics** 5.7.0 | MIT | `CharacterVirtual`, hitboxes, ragdolls; Linux requires GCC ≥ 12 |
| Menus & HUD | **Dear ImGui** 1.93.0 + **rlImGui** | MIT / zlib | Custom styling + SVG icons |
| Pathfinding | **Recast/Detour** (`9f4ce64`) | zlib | NavMesh + 286 off-mesh climb links |
| Networking | **ENet** v1.3.18 (`2662c0d`) | MIT | Reliable/unreliable UDP, 1,350 B MTU limit |
| HTTPS account client (Linux) | **libcurl** (system library) | curl/MIT | Windows uses `WinHTTP`; Linux optionally links `CURL::libcurl` |
| Config files | **toml++** | MIT | Live reload via `std::filesystem` |
| SVG icons | **nanosvg** (`239e102`) | zlib | Rasterizes custom `assets/icons/*.svg` |
| Core tests | **doctest** 2.5.3 | MIT | Bit-identical on Windows & Linux |

---

## 3. Known Technical Pitfalls (Verified in Project)

### Graphics, OpenGL & AMD Drivers
- **Never use raylib headless screenshots or read directly from a hidden window:** Always render into an offscreen render target (texture) and export as PNG (avoids software fallback without shaders and AMD driver glitches).
- **AMD OpenGL freeze guard:** Instance, smoke/fire, and light-cone VBOs use **buffer orphaning** (`glBufferData(NULL, GL_STREAM_DRAW)` + `glBufferSubData`), plus a **`glFenceSync` frame pacer** (max 2 frames in flight) and a **minimized guard** (skip 3D draw/`SwapBuffers` at 0×0). Default window mode for fresh installs is **Borderless Window** instead of exclusive fullscreen.
- **Pixel-identical verification screenshots:** On the same GPU/PC, reproducible recordings must produce 0 differing pixels. Visual randomness in `client/` depends strictly on tick time (`visualTime`) and a client-side RNG separated from core simulation.

### Recast/Detour (Enemy Navigation, `core/navigation.cpp`)
- **`separationWeight` is a speed in m/s**, not a multiplier — active across the full `collisionQueryRange` (4.8 m). Values ≥ walk speed cause slow enemies (e.g. Heavy) to deadlock each other. Current tuned value: `0.5`.
- **Stopped agents (`stopAgent`) do not yield:** Check `Navigation::isTight` on stairs/doorways before stopping (`Game::standStill`).
- **Blocked destinations:** `Navigation::isMoving` treats "close to goal & no progress" as arrived.
- **Do not repeatedly call `requestMoveTarget` for the same destination:** Discards the path and fills the 8-slot path queue. Always go through `Navigation::setTarget`.
- **NavMesh changes (`rcMarkBoxArea`):** Alter polygon counts and therefore core checksums of fixed input recordings.

### Determinism, Networking & Linux
- **Linux client & server build:** Natively on Linux via `./tools/build_linux.sh release` (GCC ≥ 12, X11, OpenGL 4.3, optional `libcurl`). On Windows, `tools\build.bat linux` builds the Linux server & core tests inside Docker (`milly-linux`, Debian 12).
- **Snapshot budget:** Keep ENet snapshots strictly under **1,350 bytes MTU** (including 10-player boss worst case; 1v1 PvP adds `0 B` overhead to PvE snapshots and measures ~336 B in 1v1).
- **Config validation & checksum isolation:** Always validate new fields in `config/*.toml` inside `core/values.cpp` (`validateSections`). `core/values_internal.h` keeps `FILES_IN_CHECKSUM = 6` while `FILE_COUNT = 8` so `waves.toml` and `pvp.toml` live-reload cleanly without altering PvE recording checksums.
