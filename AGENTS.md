# Milly – Agent Guide

Native **C++20** first-person PvE/PvP shooter without an engine (`raylib`, `JoltPhysics`, `miniaudio`, `Dear ImGui` + `rlImGui`, `Recast/Detour`, `ENet`, `toml++`, `nanosvg`, `doctest` — pinned in `CMakeLists.txt`).

## Repo Layout

- `core/` – deterministic 60 Hz simulation, no graphics/audio (bit-identical Win/Linux)
- `client/` – OpenGL renderer, 3D weapons (`client/weapons/*.cpp`), effects, audio, HUD & menus
- `server/` – `milly_server` (headless co-op, 1v1 PvP & online-solo server + load test)
- `config/*.toml` – live-reloaded gameplay values (validated in `core/values.cpp`)
- `assets/lang/en.toml` – primary UI texts (`T(...)`/`Tf(...)`); `de.toml` is synced in batches on request/release
- `tests/` – `doctest` core test suite

## Hard Rules

1. **English in repo, evidence in chat:** Keep all docs, code, comments, scripts, tests, and commits in **English**. Briefly explain technical terms in chat, and verify results via tests, output, numbers, or screenshots—not code reading alone.
2. **Silent automated runs:** Always pass `--mute --hidden` (or `--volume 0`) for automated `milly` runs.
3. **Core determinism:** Inside `core/`, never use wall clocks (`std::chrono` for sim), `std::random_device`, or pointer-address ordering. Use `Random` in `core/`; keep visual randomness in `client/` (`visualTime`).
4. **Local multiplayer only:** Never run automated tests against live servers—test offline, in sandbox, or against local `milly_server --coop` (`127.0.0.1`). Coordinate protocol changes beforehand.
5. **Localization & deps:** Do **not** update any language other than English in `assets/lang/` or `docs/` unless explicitly asked. Ask before adding third-party libraries.

## Build, Test & Git

- **Build:** Windows: `tools\build.bat release --no-linux` (fast), `tools\build.bat core` (core/tests), `tools\build.bat release` (full; close `Milly.exe` first). Linux: `./tools/build_linux.sh release`.
- **Test proportionally:** Small changes → build, `milly_tests`, and a targeted run or hidden verification screenshot (inspect the PNG). Run `tools/checks.ps1` only for milestones or broad core/renderer changes. Run ASan **only when Ammar explicitly asks**. Always report what ran and what did not.
- **Git & roles:** At session start, run `git fetch origin` (pull on clean `main`; briefly note new commits or if `origin/main` is ahead). **Ammar** is project owner; contributors work on feature branches via `gh pr create` and never commit/push directly to `main`. Never force-push `main`, rewrite others' commits, or silently discard conflicts (`--ours`/`--theirs`).

## Read Only When Needed

- [`docs/PLAN.md`](docs/PLAN.md) – feature planning & status (Ammar owns `✅` decisions; keep `Decision Log` to 1–2 lines; update status in place; avoid unnecessary rewrites on feature branches)
- [`docs/DEVELOPER_REFERENCE.md`](docs/DEVELOPER_REFERENCE.md) – build, setup, test & screenshot commands
- [`docs/TECH_NOTES.md`](docs/TECH_NOTES.md) – build environment, dependency stack & pitfalls
- [`docs/WEAPON_WORKFLOW.md`](docs/WEAPON_WORKFLOW.md) – mandatory 4-step 3D weapon workflow (references strictly via `tools/weapon_reference.py` / Nano Banana 3; runs without approval stops)
- [`docs/RELEASE_WORKFLOW.md`](docs/RELEASE_WORKFLOW.md) – NAS deploy, German batch-sync, GitHub releases, major release changelogs & web deploy
