# Milly – Guide for AI Agents & Contributors

Applies to **all AI agents** and contributors working on Milly.

## 1. Startup Checklist, Roles & Language

- **Before every task and before every build:** Run `git fetch origin` (on `main` with a clean working tree, run `git pull` directly). If there are new commits on `origin/main`, summarize them briefly in 1–2 sentences; on a feature branch, note briefly if `origin/main` is ahead.
- **Team & roles:** **Ammar** is the project owner; co-developers and external contributors work via feature branches and Pull Requests. Do not assume a contributor is the project owner if unclear.
- **Language & evidence:** All repository documentation, code, comments, scripts, tests, and commits must be in **English** (German is strictly for optional German player localization in `assets/lang/de.toml` and `docs/de/`). In chat, reply in the user's language and explain technical terms briefly. Judge results by **tests, numbers, program output, and screenshots**, not just by reading code.
- **Source of truth & decision rights:** Read [`docs/PLAN.md`](docs/PLAN.md) before starting work. Final `✅` design decisions on player-facing features are made by **Ammar** (for contributors, during PR review at the latest). Contributors must not add their own `✅` marks in `docs/PLAN.md`.
- **Keep docs lean:** New entries in the `Decision Log` in `docs/PLAN.md` must be at most **1–2 short lines** (date + decision, no long file/test logs). In the "Current Project Status" section, **update the current state in place instead of appending**.

## 2. Architecture & Detail References

**Milly** is a native first-person PvE & PvP shooter written in **C++20 without an engine** (`raylib`, `JoltPhysics`, `miniaudio`, `Dear ImGui` + `rlImGui`, `Recast/Detour`, `ENet`, `toml++`, `nanosvg`, `doctest` — all pinned in `CMakeLists.txt`).

- `core/` – deterministic 60 Hz game simulation **without** graphics/audio (bit-identical on Windows & Linux).
- `client/` – OpenGL renderer, 3D weapons (`client/weapons/*.cpp`), effects, audio, HUD & menus.
- `server/` – `milly_server` (headless co-op, 1v1 PvP & online-solo server + load test for Windows/Linux).
- `config/*.toml` – all gameplay tuning values with live reload; `assets/lang/en.toml` (default) & `assets/lang/de.toml` – central UI texts (`T(...)`/`Tf(...)`); `tests/` – `doctest` core test suite.

**Read only when needed (do not preload blindly):**
- Build, setup, test & screenshot commands: [`docs/DEVELOPER_REFERENCE.md`](docs/DEVELOPER_REFERENCE.md)
- Build environment, dependency stack & known technical pitfalls: [`docs/TECH_NOTES.md`](docs/TECH_NOTES.md)
- Mandatory 4-step weapon workflow: [`docs/WEAPON_WORKFLOW.md`](docs/WEAPON_WORKFLOW.md)

## 3. Golden Rules

1. **Always run automated tests silently (mandatory!):** Every automated/hidden launch of `milly` MUST pass `--mute` (or `--volume 0`). Before any fullscreen, audio, or live-input test on Windows, check running processes (`Get-Process`) so you do not interrupt a running game (otherwise ask first or use `--hidden --mute`).
2. **Never touch user data files:** Never overwrite `save.toml`, `builds.toml`, `settings.toml`, or `session.toml` in the project directory → always use `--sandbox` or temporary copies under `output/` (`--save`, `--builds`, `--settings`).
3. **Test proportionally:** For small changes, a release build (`tools/build.bat release --no-linux` on Windows or `./tools/build_linux.sh release` on Linux), `milly_tests`, and a targeted run or hidden verification screenshot (inspect the PNG yourself!) are sufficient. Run the full test suite (`tools/checks.ps1`) + ASan only for milestones or broad core/renderer changes. Always state clearly in your report what ran and what did not.
4. **Determinism in the core simulation:** Inside `core/`, never use wall clocks (`std::chrono` for simulation), `std::random_device`, or pointer-address-dependent ordering — all randomness must come from `Random`. Keep visual randomness/animations strictly inside `client/` (`visualTime`).
5. **Values, texts, assets & libraries:** Put gameplay numbers in `config/*.toml` (validate them in `core/values.cpp`), UI texts in `assets/lang/en.toml` & `de.toml` (check logs for `Icons: none missing` and `Texts: none missing`). Only add free/CC0/self-made assets and document them in [`docs/LICENSES.md`](docs/LICENSES.md). Do not add new third-party libraries without asking first.
6. **Test multiplayer & servers locally (Protocol v17):** Never run automated tests against live production servers. Test changes offline, in sandbox mode, or against a local `milly_server --coop` (`127.0.0.1`). Coordinate protocol changes beforehand; keep ENet snapshots strictly under the **1,350 B MTU** budget.
7. **Weapon rule (mandatory reference image & 4-step workflow):** Do not create/build a new 3D weapon until the developer provides a **reference image** (ask first if missing). For every new or reworked weapon, strictly follow [`docs/WEAPON_WORKFLOW.md`](docs/WEAPON_WORKFLOW.md): (a) `--grid-template`, (b) blockout + reference overlay/IoU, (c) details/LEGO-docking without Z-fighting (`b.floating()` for intentional exceptions, `b.tone(...)` for skin accents), (d) sign-off via `milly --check-weapons <id>`, `weapon_check.py` (inspect generated images yourself), `icons_from_model.py`, and `milly_tests`.

## 4. Building & Git Workflow

- **Standard build:** `tools\build.bat release` on Windows (fast Windows-only: `tools\build.bat release --no-linux`; core/tests only: `tools\build.bat core`), or `./tools/build_linux.sh release` on Linux. Close any running `Milly.exe` before building on Windows (otherwise exit code `3`).
- **NAS protection, GitHub Releases & Major Releases (`vX.0.0`):** `tools\build.bat` automatically checks for the owner's SSH config + branch `main` + matching protocol version before deploying the Linux server (automatically skipped on feature branches and contributor machines). Full friend/GitHub releases run only on the owner's PC via `release.bat`. **After every versioned GitHub release (`release.bat --version vX.Y.Z` — major, minor, or patch)**, always replace the auto-generated stub with curated English GitHub release notes via `gh release edit vX.Y.Z` (overview, grouped highlights/fixes, downloads table, full changelog link — matching `v2.0.0`/`v2.0.1`). Keep release titles short (`Milly vX.Y.Z`) for minor and patch releases; use a longer descriptive title only for **Major Releases (`vX.0.0`)**. For every **Major Release (`vX.0.0`)**, also add a curated **3-column changelog card** (`<article class="changelog-entry" data-version="vX.0.0">` with 3 `.changelog-group` cards matching `v1.0`/`v2.0.0`, keeping mutable counts off the landing page) to both `docs/index.html` and `docs/de/index.html` (bump `?v=` cache-busters on changed assets) and deploy the website via `tools\nas_web_deploy.ps1`.
- **`main` branch protection (GitHub Free does not enforce branch rules!):**
  - **Contributors:** Never commit or push directly to `main`! Always create a feature branch, test locally, push, and open a Pull Request to `main` via `gh pr create`. Merge to `main` only after Ammar's approval. Avoid unnecessary rewrites of `PLAN.md` on feature branches.
  - **No force-push to `main`** and never rewrite someone else's commits.
- **Git conflicts:** Stop immediately, explain the conflict clearly, and never silently discard other people's work (`--ours`/`--theirs`).
- **Never commit:** `save*.toml`, `builds.toml`, `settings.toml`, `session.toml`, `Milly.exe`, `Milly`, `build/`, `output/`, `downloads/`, private keys (`*.pem`, `*.key`, `*.pfx`, `*.p12`, `.env`), `tools/nas_local.psd1`. *(`client/update_key.h` contains only the public key.)*
