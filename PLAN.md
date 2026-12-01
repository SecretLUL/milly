# Milly – Design & Development Plan

> **Single Source of Truth** · Updated: 2026-12-01 · Working title "Milly" (❓ may change) · **Protocol v16** (on `main`)
> Contributor, workflow, and testing rules live in [`AGENTS.md`](AGENTS.md); build/test commands in [`tools/DEVELOPER_REFERENCE.md`](tools/DEVELOPER_REFERENCE.md); build environment, stack & known technical pitfalls in [`tools/TECH_NOTES.md`](tools/TECH_NOTES.md).

**Legend:** ✅ **Decided** (confirmed by Ammar) · 💡 **Proposal** (confirm with Ammar before merging to `main`) · ❓ **Open** (clarify before dependent implementation). Initial balancing numbers in `config/*.toml` are chosen by the implementing developer/agent and presented for tuning.

---

## 1. Current Project Status (2026-12-01)

- **Completed Foundation (M0–M5d & Expansions):**
  - **Weapons & Workbench:** **17 playable weapons** (AR, SMG, Shotgun, DMR, Sniper, LMG, Pistols, Special Weapons incl. M32 GL, RPG-7, Crossbow, M2 Flamethrower) + **M134-A2 Minigun** (**18/18** passing the 3D geometry checker), **41 procedural skins**, **5 trophy charms**, 12 attachment slots with a weight system, **4-view workbench** (Loadout Dashboard, Weapon Switcher, Tactical Blueprint, 2×6 Skins & Charms Dock), and hardened **weapon build pipeline**.
  - **Gameplay, Bosses & Events:** Wave survival on the Industrial Site map, Shooting Range & Wave Sandbox (`B` Workbench, `F4` Sandbox Menu), Hardcore mode, special waves (Blackout with 8 light drones, Ambush, Juggernaut Assault), mini-contracts (HVT, Supply Crate), loot drops, **enemy climbing** (286 off-mesh links), **8 regular enemy types** + **4 wave bosses** (Juggernaut, Pyro, Phantom, Technician) + **BIG BOSS Commander VEX** (every 10 waves, 5.5 m, 3 phases, 4 destructible modules, 2-wave victory buff).
  - **Equipment & Killstreaks:** Lethal (`[G]`: Frag, Molotov, C4 + `[H]`, Claymore), Tactical (`[Q]`: Flash, Smoke, Stim), **5 field upgrades** (`[C]`, cooldown + kill/revive bonus: Ammo Box, Armor Plate Box, Medic Station, Special Magazine with real reload animation, Emergency Adrenaline), **8 killstreaks** freely assignable to `[5]/[6]/[7]` (UAV, Jammer Pulse, Sentry Turret with 2-step placement mode, Hunter-Killer Drone Swarm, Mortar Strike with green target laser, Napalm Strike, Combat Overdrive, Juggernaut Suit with M134 Minigun). *Killstreak rule:* every multiple of the kill requirement readies the slot again (no stacking), killstreak kills do not count toward the streak, activating grants no XP.
  - **Co-op, Online, Profile & Stability:** **Co-op up to 10 players** (2×5 lobby, dynamic 2-column HUD, majority vote for Wave Risk, first-person spectating, Ping system `[V]`, Last-Stand pistol), **Protocol v16** (33 medals with Bronze/Silver/Gold tiers, player level cap 100, player profile with 15 skins, 12 accessories, 19 profile pictures, 11 banners; worst-case snapshot `< 1,350 B MTU`), authoritative online accounts & signed self-updater (`Milly.exe`), **native Linux client** (X11/OpenGL, libcurl, CI build & portable tarball), **AMD OpenGL freeze fix** (VBO orphaning, `glFenceSync`, minimized guard, default Borderless Window).
  - **Codebase Refactoring & English Migration:** Structure & readability refactoring merged (`PR #3`: split large core/client/renderer/audio/HUD files, consolidated `AppZustand`/`FrameKontext`/`SpielerIntern`, Linux `-Wall -Wextra` clean). Game UI (`en.toml`), website (`docs/`), public docs (`README.md`, `SELF_HOSTING.md`, `llms.txt`), and folder/file names migrated to English (`v1.1.0`–`v1.3.0`). Full English developer migration in progress (Stage 1: docs, installer, CI, diagnostics/crash dialogs, sound preview menu, SVG comments, remaining filenames).
- **Known Open Minor Items:**
  1. Check online flight of the local player's M32 GL grenade (`alter` in snapshot).
  2. Update expected checksums for the 2 fixed input recordings before the next full test-fleet run.
  3. Update `tools/workbench_inputs_check.ps1` to the 4-view workbench layout if needed.
  4. First-person arms matching the selected player profile skin (separate follow-up step).
- **Archive (older milestones & logs):** Completed historical milestones and logs through 2026-11-29 are archived in the private repository `SecretLUL/milly-archiv`.

---

## 2. Game Design (Confirmed Core Rules)

### Vision & Technical Guardrails
- ✅ **Fast native PvE military shooter** (C++20 without an engine), modern setting (special ops vs. fictional mercenary army), **low-poly style** (all 3D models built procedurally in code).
- ✅ **Free passion project** (open source, non-commercial, not a clone of any existing game).
- ✅ **Core pitch:** Jump in, shoot fast, level up weapons, bolt on new attachments, go again.
- ✅ **Smoothness & performance:** Raw mouse input, flexible FPS cap (30–500 / Unlimited), VSync, FOV up to 140°, 4 graphics presets + individual toggles. Target: ≥ 165 FPS 1% lows on high-end hardware (1440p) and ≥ 60 FPS on lower-end PCs.

### Gameplay Loop, Feel & Combat
- ✅ **Movement & gunplay:** Walking, sprinting, jumping, crouching, sliding, mantling, hitscan shots with hitboxes (head/body/limbs), learnable recoil patterns, ADS zoom, penetration.
- ✅ **Feedback ("juice"):** Hitmarkers (red on kill), dedicated headshot/kill sounds, visible hit flinch & physics ragdolls, XP popups, streak callouts, kill feed with weapon/killstreak icons, medals, subtle headshot kick.
- ✅ **Health & armor:** 150 HP (regen after ~4 s) + 3 armor plates at 60 each (insert with `[E]`, ~1 s). Solo: death ends run. Co-op (1–10 players): downed state with Last-Stand pistol (~30 s bleedout, ~3 s revive), otherwise respawn next wave; linear enemy scaling (up to 56 active simultaneously).
- ✅ **Wave intermission:** ~18 s without forced menus; ammo, armor, grenades, and exploded barrels refill. Every 5 waves checkpoint bonus, every 10 waves final boss **Commander VEX**.
- ✅ **Loadout:** Primary (`1`), Secondary (`2`, pistol or special weapon), optional 3rd slot (`3`) via **Gunsmith** perk, Knife (`F`), Lethal (`G`), Tactical (`Q`), Field Upgrade (`C`), 3 fixed perk slots (Mobility / Equipment / Survival) & 3 killstreaks (`5`/`6`/`7`).

### Weapons, Attachments, Enemies, Progression & Maps
- ✅ **Weapons & naming:** Real weapon names exist solely in `config/*.toml` (easy to change before any release). New weapons require a **reference image** & the **4-step workflow** (`tools/WEAPON_WORKFLOW.md`).
- ✅ **Attachments:** All slots can be equipped simultaneously; a **weight system** slows ADS/movement as the natural trade-off. Every part provides ≥ 1 tangible benefit, is visible in 3D, live-reloads from `config/attachments.toml`, and is covered by automated tests. Behavioral attachments: suppressor (quieter + distinct sound), thermal optic (sees through smoke), bipod (mounts on ledges/ground), underbarrel launcher/shotgun, laser (visible to enemies), flashlight (blinds up close), special ammo, fire-mode conversion, conversion kits.
- ✅ **Enemy principles:** Rigid body parts (procedurally animated, per-part hitboxes, ragdoll on death). New enemy weapons should generally be equippable by players too. **Enemy grenades never damage enemies.**
- ✅ **Progression (3 pillars, no Prestige):** Weapon levels (attachments), Player level up to 100 (gameplay unlocks through 55, veteran cosmetics through 100), Challenges (camos, trophy charms, daily & weekly tasks). Online saves are server-authoritative.
- ✅ **Maps:** First map = Industrial Site (multi-level, exploding barrels, open railings you can shoot through). Additional PvE maps deliberately saved for **the very end** (themes: Subway/Parking Garage, Container Harbor/Cargo Ship, Snow Outpost).

---

## 3. Open Expansion Plans

### 3.1 Phase 3 – PvP Modes: 1v1 & FFA *(✅ fully designed 2026-11-28 – not yet implemented)*

All numbers are initial tuning values in `config/`:

- **✅ Mode 1 – 1v1 (Round Duel):**
  - **Flow:** **First to 7 rounds**, **1 life/round**, **side swap every round**, **60 s round timer** with a **center tiebreaker zone** (raised platform) to prevent camping.
  - **Map – "Killhouse / Training Hall" (~30 × 22 m):** Symmetrical tactical 3-lane hall with wooden crates, firing slits, mantle ledges, and raised center platform.
  - **Special rules:** **No auto-heal**, **no killstreaks & no field upgrades**. Optional lobby toggle **"Mirror Random Weapon"** (Gunfight style).
- **✅ Mode 2 – FFA (Free-for-All):**
  - **Flow:** **Up to 8 players**, **First to 25 kills** (or **8 minutes**), fast **2 s respawn** at the safest point away from opponents.
  - **Map – "Cargo Terminal / Harbor Depot" (~60 × 50 m):** Open freight yard with shipping containers, 2-story control house, loading ramp, catwalks, climb routes, and **open sky** (for mortar strikes) – tuned for SMG, AR, shotgun & sniper.
  - **Special rules:** **Auto-heal** (after 4 s), **1.5 s spawn protection** (ends on firing), **killstreaks** (with PvP-adjusted kill costs), and **Ammo Box** (`[C]`) enabled.
- **✅ Shared PvP Rules (1v1 & FFA):**
  - **100 HP, no armor plates** (plate perks have no effect in PvP).
  - **Classic gunplay:** Bring your own workbench loadout (weapons, attachments, skins, charms). **RPG-7, M32 GL, and Claymores disabled**; standard weapons, grenades (Frag, Molotov, C4, Flash, Smoke, Stim) & perks allowed.
  - **Visibility & feedback:** Opponents have clear **red accents/glow strips**; **red nametag only when aiming directly at them** (never through walls/smoke); **"Killed by" card** (name, weapon, remaining HP).
  - **Lobby & progression:** Dedicated PvP section in the Play menu on the server (`1v1` / `FFA`, **public** or **private with room code**), **Rematch button**, **no AI bots**. Full weapon/player XP & general camos + match-win bonus (`+500 XP`) + **separate PvP stats** (wins, K/D).

### 3.2 Additional Open Features & Technical Items

- **✅ Juggernaut Minigun in Loot Drops** *(planned 2026-11-28)*: Rare loot drops (Legendary rental weapons) can also drop the M134 Minigun.
- **✅ Freeze Watchdog in `client/diagnostics_win.cpp`** *(implemented/planned 2026-11-26)*: Background thread monitors frame heartbeat; if main thread hangs > ~8 s (outside loading/updates), writes freeze report + stack trace.
- **Shooting Range Time Trial** *(open)*: Pop-up targets + best-time board on the shooting range.
- **✅ Second PvE Mode "Missions"** *(later, once core expansions are complete)*: Short objective-based operations (eliminate HVT, secure object, extract).
- **✅ Additional PvE Maps** *(at the very end)*: Subway/Parking Garage, Container Harbor/Cargo Ship, Snow Outpost.

### 3.3 Public GitHub Release & Self-Hosting *(✅ completed 2026-11-30)*

- **✅ Principle – Self-hosting instead of a hardcoded central live server:** Public repo/release ships with no hardcoded production server. Players play locally or host `milly_server` themselves (own PC, NAS, or VPS).
- **✅ Beginner-friendly self-hosting guide:** Step-by-step instructions in [`SELF_HOSTING.md`](SELF_HOSTING.md) for (1) Windows PC (LAN / port forwarding / Tailscale/ZeroTier), (2) NAS (`docker-compose`, UDP 27015 + optional account API), and (3) Linux VPS (build, firewall, HTTPS reverse proxy).
- **✅ Decoupling, license & release v1.0:** Server defaults changed to `127.0.0.1:27015` / empty, private server config moved to `.gitignore` (`tools/nas_local.psd1`), fresh public repo `SecretLUL/milly` under **GNU GPL-3.0** (`Ammar Nashar (SecretLUL)`), old private repo archived as `SecretLUL/milly-archiv`, Windows installer `Milly_Setup.exe` (Inno Setup 6), landing page under `docs/`.

---

## 4. Idea Parking Lot (`💡` not yet decided)

- **General:** Destructible environment · Night-vision attachment & night maps · Extraction-light / roguelite runs · More "barrel moments" (hissing gas cylinders/pressure tanks, shootable power boxes/water puddles with brief stun) · Custom English ping voice lines & deep Juggernaut voice · Optional VEX trophy charm/skin · Automatic co-op revive inside Medic Station · Vehicles (probably not).
- **💡 Field Upgrades (`[C]`):**
  - **Trophy System:** Tripod radar that intercepts 4–5 enemy grenades/grenadier shells within ~9 m.
  - **Deployable Cover:** Chest-high steel/Kevlar shield with viewing slit, optional bipod rest.
  - **EMP Pulse (Field):** ~10 m pulse against specialists (opens Shieldbearer, disrupts Juggernaut/Bomber, 2–3 s stun).
  - **Sensor Beacon:** Sonar wave every ~2.5 s (~22 m), marks enemies through smoke/walls/blackout.
  - **Decoy Emitter:** Mimics gunfire for 10–12 s and distracts enemy AI.
- **💡 Killstreaks (`[5]`/`[6]`/`[7]`):**
  - **Care Package (4–5 kills):** Parachute crate with random higher killstreak, rental weapon, or full resupply.
  - **Precision Airstrike (8–10 kills):** Laser-marked strafing run (~35 × 6 m) with jet autocannon (*BRRRT*).
  - **Advanced UAV (11–12 kills):** Longer recon + specialist markers + team bonus (+15–20% weakspot damage).
  - **Attack Helicopter (13–14 kills):** Circles for ~30–35 s with autocannon & searchlight.
  - **Tactical Nuke / "Wave Clear" (25 kills without dying):** 5 s alarm siren → clears all active enemies spectacularly + bonus XP.

---

## 5. Open Questions

| # | Question | Decide by |
|---|---|---|
| 2 | Sniper rifle: real projectile travel time instead of hitscan? *(✅ Hitscan for now, 2026-11-22)* | Larger maps |
| 3 | Controller support? | Post-v1 |
| 6 | Windows SmartScreen / code signing for `Milly.exe`? | Wider distribution |
| 7 | Final game name (working title "Milly")? | Anytime |

---

## 6. Decision Log (from 2026-11-29)

> **Rule:** Keep new entries short (1–2 lines: date, `✅` decision, brief rationale). Older logs through 2026-11-29 live in `SecretLUL/milly-archiv`.

- **2026-12-01: ✅ English-only development, German strictly for German players:** Hard cut to English across all developer docs, tooling, CI, diagnostics, configs, and codebase; `assets/lang/de.toml`, `docs/de/`, and optional German installer language remain for German-speaking players.
- **2026-11-30: ✅ English as default game language, German optional in settings:** Game UI, website, and public documentation translated to English; German remains selectable in Settings → Display → Language.
- **2026-11-30: ✅ Workbench modification: Weapon Stats Card instead of Practice Bar:** 6 bars matching the switcher (new: Handling) with green/red hover preview + "Also" lines; `[1]`/button expands details column while weapon shifts left and parts stay swappable.
- **2026-11-30: ✅ 23 new medals (33 total) + Bronze/Silver/Gold tiers (Protocol v16):** All 23 new scenario medals with custom SVG icons, tier frames, scrollable showcase, and compact snapshot encoding.
- **2026-11-30: ✅ Player level cap raised to 100 (Variant 2):** 3-phase XP curve up to 19,639,000 XP; all gameplay unlocks spread across levels 1–55 (Juggernaut Suit Lv 55) and veteran cosmetics through level 100.
- **2026-11-30: ✅ Public GitHub repo `v1.0` (GNU GPL-3.0) & Self-Hosting:** Archived old private repo as `milly-archiv`, decoupled private NAS defaults, published `README.md`, `SELF_HOSTING.md`, `LICENSE`, `docs/` landing page & `Milly_Setup.exe`.
- **2026-11-30: ✅ Player Profile:** Profile card (picture + banner) replaces the account bar; skins, accessories, pictures & banners unlockable via level/stats (retroactive) + new counters (boss wins, hardcore wave, revives); teammates see cosmetics (Protocol v15, lobby packet only).
- **2026-11-30: ✅ Female character skins:** 8 female skins (matching male count; 4 tactical, 4 colorful/fun incl. pink "Cotton Candy") via `figur = "weiblich"` + `haar` in catalog — visual only, hitboxes & protocol unchanged.
- **2026-11-30: ✅ VEX co-op balancing:** Single +50%/player co-op scaling factor for HP, shield, modules, bodyguards & module bonus (`config/waves.toml [boss_welle]`); mid-fight join/leave rescales proportionally; mortars (max 4, rotating) & rockets distribute across players.
- **2026-11-30: ✅ Campaign-style VEX subtitles:** Clean "**VEX:** …" centered at 75% screen height — bold red speaker name, regular white line, subtle dark backdrop; no box/header/quotes.
- **2026-11-30: ✅ Recoil tuning KRISS Vector & M249:** Vector flatter again (`0.95°/0.85°`, camera kick `1.25`) and M249 noticeably punchier than M4A1 (`1.55°/1.20°`, camera kick `2.35`).
- **2026-11-30: Refactoring Phases 2–6 completed:** Core checksums and weapon/effect/boss/menu reference renders verified identical before and after.
- **2026-11-30: ✅ RPG-7 without underbarrel grips** (already has 2 grips); rear grips remain. Unlock curve adjusted (Quick-Aim Grip Lv 3→2, Assault Stock Lv 14→13).
- **2026-11-29: ✅ Token-friendly cleanup of `AGENTS.md` and `PLAN.md`:** Archived historical logs, moved build/tech references to `tools/DEVELOPER_REFERENCE.md` and `tools/TECH_NOTES.md`.
