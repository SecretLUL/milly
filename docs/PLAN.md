# Milly – Design & Development Plan

> **Single Source of Truth** · Updated: 2026-12-06 · Working title "Milly" (❓ may change) · **Protocol v22** (`v3.3+`)
> Contributor, workflow, and testing rules live in [`AGENTS.md`](../AGENTS.md); build/test commands in [`docs/DEVELOPER_REFERENCE.md`](DEVELOPER_REFERENCE.md); build environment, stack & known technical pitfalls in [`docs/TECH_NOTES.md`](TECH_NOTES.md).

**Legend:** ✅ **Decided** (confirmed by Ammar) · 💡 **Proposal** (confirm with Ammar before merging to `main`) · ❓ **Open** (clarify before dependent implementation). Initial balancing numbers in `config/*.toml` are chosen by the implementing developer/agent and presented for tuning.

---

## 1. Current Project Status (2026-12-06)

- **Completed Foundation (M0–M5d & Expansions):**
  - **Weapons & Workbench:** **18 playable weapons** (AR incl. FN SCAR-H, SMG, Shotgun, DMR, Sniper, LMG, Pistols, Special Weapons incl. M32 GL, RPG-7, Crossbow, M2 Flamethrower) + **M134-A2 Minigun** (**19/19** passing the 3D geometry checker), **53 procedural skins** across 5 categories, **5 trophy charms**, 12 attachment slots (incl. 2 conversion kits on every weapon + reworked Glock 17 Micro Roni Carbine Kit) with a weight system, overhauled multi-phase first-person reload animations for all 11 primary weapons, **4-view workbench** (Loadout Dashboard, Weapon Switcher, Tactical Blueprint, 2×6 Skins & Charms Dock), and hardened **weapon build pipeline**.
  - **Gameplay, Bosses & Events:** Wave survival on the Industrial Site map, Shooting Range & Wave Sandbox (`B` Workbench, 4-tab `F4` Sandbox Menu with `1x/3x/5x` enemy spawning), Hardcore mode, special waves (Blackout with 16 light drones, Ambush, Juggernaut Assault), mini-contracts (HVT, Supply Crate), loot drops, **enemy climbing** (286 off-mesh links), **9 regular enemy types** (incl. fast quadruped **K9 Dog** from Wave 3+) + **4 wave bosses** (Juggernaut, Pyro, Phantom, Technician) + **BIG BOSS Commander VEX** (every 10 waves, 5.5 m, 3 phases, 4 destructible modules, 2-wave victory buff).
  - **Equipment & Killstreaks:** **5 Lethals** (`[G]`: Frag, Molotov, C4 + `[H]`, Claymore, retrievable Throwing Knife), **5 Tacticals** (`[Q]`: Flash, Smoke, Stim, EMP Grenade, Cryo Grenade), **5 field upgrades** (`[C]`, cooldown + kill/revive bonus: Ammo Box, Armor Plate Box, Medic Station, Special Magazine with real reload animation, Emergency Adrenaline), **9 killstreaks** freely assignable to `[5]/[6]/[7]` (UAV, Jammer Pulse, Sentry Turret with 2-step placement mode, Hunter-Killer Drone Swarm, Mortar Strike with green target laser, Napalm Strike, Combat Overdrive, **K9 Unit** at 12 kills spawning 3 autonomous friendly dogs, Juggernaut Suit with M134 Minigun). *Killstreak rule:* every multiple of the kill requirement readies the slot again (no stacking), killstreak kills do not count toward the streak, activating grants no XP.
  - **Co-op, 1v1 PvP, Online, Profile & Stability:** **Co-op up to 10 players** (2×5 lobby, dynamic 2-column HUD, majority vote for Wave Risk, first-person spectating, Ping system `[V]`, Last-Stand pistol), **1v1 PvP Duel** on the symmetrical indoor **Killhouse / Training Hall** map (`30 × 22 m`, `config/pvp.toml` live reload, First to 7, 60 s + 15 s Gunfight Overtime tiebreaker zone, optional 2-round **Mirror Random Weapon**, CoD/Arena TTK, banned explosive/fire specials, 1+1 grenades & +40 HP Stim, compass unsuppressed shot blips, red opponent glow & aim-only nametag, "Killed by" card, Rematch voting, separate PvP stats, Official Server & Self-Hosted `PVP1` room), **Protocol v17** (33 medals with Bronze/Silver/Gold tiers, player level cap 100, player profile with 15 skins, 12 accessories, 19 profile pictures, 11 banners, skin-matched first-person arms; worst-case snapshot `< 1,350 B MTU`, 1v1 PvP snapshot `336 B`), authoritative online accounts & signed self-updater (`Milly.exe`), **native Linux client** (X11/OpenGL, libcurl, CI build & portable tarball), **AMD OpenGL freeze fix** (VBO orphaning, `glFenceSync`, minimized guard, default Borderless Window) & **Freeze Watchdog**.
  - **Codebase Refactoring & English Migration:** Structure & readability refactoring merged (`PR #3`: split large core/client/renderer/audio/HUD files, consolidated `AppState`/`FrameContext`/`PlayerInternal`, Linux `-Wall -Wextra` clean). Game UI (`en.toml`), website (`docs/`), public docs (`README.md`, `SELF_HOSTING.md`, `llms.txt`), folder/file names, configs/tools/shaders (Stage 1 & 2), and the entire C++ codebase & test suite (Stage 3) migrated to English.
- **Known Open Minor Items:** None currently.
- **Archive (older milestones & logs):** Completed historical milestones and logs through 2026-11-29 are archived in the private repository `SecretLUL/milly-archiv`.

---

## 2. Game Design (Confirmed Core Rules)

### Vision & Technical Guardrails
- ✅ **Fast native PvE & PvP military shooter** (C++20 without an engine), modern setting (special ops vs. fictional mercenary army + competitive PvP arenas), **low-poly style** (all 3D models built procedurally in code).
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
- ✅ **Weapons & naming:** Real weapon names exist solely in `config/*.toml` (easy to change before any release). New weapons require a **reference image** & the **4-step workflow** (`docs/WEAPON_WORKFLOW.md`).
- ✅ **Attachments:** All slots can be equipped simultaneously; a **weight system** slows ADS/movement as the natural trade-off. Every part provides ≥ 1 tangible benefit, is visible in 3D, live-reloads from `config/attachments.toml`, and is covered by automated tests. Behavioral attachments: suppressor (quieter + distinct sound), thermal optic (sees through smoke), bipod (mounts on ledges/ground), underbarrel launcher/shotgun, laser (visible to enemies), flashlight (blinds up close), special ammo, fire-mode conversion, conversion kits.
- ✅ **Enemy principles:** Rigid body parts (procedurally animated, per-part hitboxes, ragdoll on death). New enemy weapons should generally be equippable by players too. **Enemy grenades never damage enemies.**
- ✅ **Progression (3 pillars, no Prestige):** Weapon levels (attachments), Player level up to 100 (gameplay unlocks through 55, veteran cosmetics through 100), Challenges (camos, trophy charms, daily & weekly tasks). Online saves are server-authoritative.
- ✅ **Maps:** First map = Industrial Site (multi-level, exploding barrels, open railings you can shoot through). Additional PvE maps deliberately saved for **the very end** (themes: Subway/Parking Garage, Container Harbor/Cargo Ship, Snow Outpost).

---

## 3. Open Expansion Plans

### 3.1 Phase 3 – PvP Modes: 1v1 & FFA *(1v1 ✅ completed 2026-12-02; FFA planned)*

All numbers are initial tuning values in `config/pvp.toml`:

- **✅ Mode 1 – 1v1 (Round Duel):** *(✅ implemented 2026-12-02)*
  - **Flow:** **First to 7 rounds**, **1 life/round**, **side swap every round**, **3 s start freeze countdown**, **~3 s round-end display** ("Killed by" card + score), **60 s round timer** → **15 s Overtime** with **center tiebreaker zone** (3 s uncontested hold wins; contested pauses; after 15 s more remaining HP wins, tie = draw/no point). Fixed loadout during match (change in 1v1 lobby before start or rematch).
  - **Map – "Killhouse / Training Hall" (~30 × 22 m):** Closed indoor tactical 3-lane training hall (steel-truss roof, bright industrial overhead lights, penetrable plywood/OSB dividers, wooden crates, sandbags, firing slits, mantle ledges, raised center platform, subtle blue/orange spawn accents). Accessible only in 1v1 matches (CLI-loadable for dev testing).
  - **Special rules:** **No auto-heal**, **no killstreaks & no field upgrades**, **1 lethal + 1 tactical/round** (*Grenade Belt* has no extra spam), **Stim allowed (+40 HP one-time heal)**, **unsuppressed shots flash ~1.5 s on compass** (suppressors stay hidden).
  - **Optional lobby toggle "Mirror Random Weapon" (Gunfight):** Every **2 rounds**, both players receive the exact same random kit (random primary + random pistol + random lethal/tactical + identical random attachments, no perks) from the entire allowed weapon pool (including weapons not yet unlocked).
- **✅ Mode 2 – FFA (Free-for-All):** *(after 1v1)*
  - **Flow:** **Up to 8 players**, **First to 25 kills** (or **8 minutes**), fast **2 s respawn** at the safest point away from opponents.
  - **Map – "Cargo Terminal / Harbor Depot" (~60 × 50 m):** Open freight yard with shipping containers, 2-story control house, loading ramp, catwalks, climb routes, and **open sky** (for mortar strikes) – tuned for SMG, AR, shotgun & sniper.
  - **Special rules:** **Auto-heal** (after 4 s), **1.5 s spawn protection** (ends on firing), **killstreaks** (with PvP-adjusted kill costs), and **Ammo Box** (`[C]`) enabled.
- **✅ Shared PvP Rules (1v1 & FFA):**
  - **100 HP, no armor plates** (plate/revive/loot perks have no effect in PvP).
  - **CoD/Arena TTK (`config/pvp.toml`):** Separate PvP damage/headshot scaling (AR/SMG ~3–5 hits, headshot cap ~1.55×; Sniper/Crossbow 1-hit head & torso, limb survives). **Knife:** 1-hit only on backstab or heavy stab (~65 dmg front quick stab).
  - **Classic gunplay:** Bring your own workbench loadout (weapons, attachments, skins, charms). **RPG-7, M32 GL, M2 Flamethrower, Underbarrel GL, and Claymores disabled** (safe automatic fallbacks in PvP); standard weapons, grenades (Frag, Molotov, C4, Flash, Smoke, Stim) & perks allowed.
  - **Visibility & feedback:** Opponents have clear **red accents/glow strips**; **red nametag only when aiming directly at them** (never through walls/smoke); **"Killed by" card** (name, weapon, remaining HP).
  - **Lobby, Disconnect & Progression (Protocol v17):** Dedicated **PVP** entry in the Play menu (`Official Server` public/private 1v1 rooms with 4-char code + `Self-Hosted` LAN/server support), **Rematch button**, **no AI bots**. Mid-match opponent disconnect cancels the match (no win counted, earned kill XP kept). Full weapon/player XP & general camos + PvP XP tuning (`+200 XP/kill`, `+50 HS`, `+100 round win`, `+500 match win`) + **separate PvP stats** (wins, losses, matches, kills, deaths, K/D) in both public and private rooms.

### 3.2 Additional Open Features & Technical Items

- **✅ Juggernaut Minigun in Loot Drops** *(planned 2026-11-28)*: Rare loot drops (Legendary rental weapons) can also drop the M134 Minigun.
- **Shooting Range Time Trial** *(open)*: Pop-up targets + best-time board on the shooting range.
- **✅ Second PvE Mode "Missions"** *(later, once core expansions are complete)*: Short objective-based operations (eliminate HVT, secure object, extract).
- **✅ Additional PvE Maps** *(at the very end)*: Subway/Parking Garage, Container Harbor/Cargo Ship, Snow Outpost.

### 3.3 Official Server & Self-Hosting *(✅ completed 2026-12-02)*

- **✅ Official Always-Free OCI Server + Self-Hosted Dropdown:** Public client defaults to the official EU server (`play.milly.ammarnashar.dev`: co-op UDP `27015`, HTTPS account API, signed auto-updater & diagnostics). Online accounts always authenticate against the official server, while the Co-op menu provides an **Official Server** (non-editable default) / **Self-Hosted** dropdown for running private co-op lobbies (`milly_server` on own PC, NAS, or VPS).
- **✅ Beginner-friendly self-hosting guide:** Step-by-step instructions in [`docs/SELF_HOSTING.md`](SELF_HOSTING.md) for (1) NAS/VPS via Docker (`docker-compose`, UDP 27015), (2) Windows PC (LAN / port forwarding / Tailscale/ZeroTier), and (3) Linux VPS without Docker (build & firewall).
- **✅ Public GitHub release & license:** Fresh public repo `SecretLUL/milly` under **GNU GPL-3.0** (`Ammar Nashar (SecretLUL)`), private deploy credentials kept out of Git (`tools/nas_local.psd1`), Windows installer `Milly_Setup.exe` (Inno Setup 6), landing page under `docs/`.

### 3.4 v3.0 – Post-Wave-10 Overdrive & Chaos Update *(✅ Implemented & Released `v3.0.0`, 2026-12-05)*

Full design spec and 7-milestone roadmap live in [`docs/V3_ROADMAP.md`](V3_ROADMAP.md) (`Protocol v18`, `config/overdrive.toml`):

- **✅ Complete v3.0 package (Solo, Co-op & Hardcore):** Ships Phases 1–3, Audio/HUD Juice, Overdrive Progression/Cosmetics, and `F4` Sandbox controls as one release; FFA PvP and additional maps remain independent.
- **✅ Full "Max Chaos" stacking:** Existing Wave Risk, Special Waves, Mini-Contracts, and the 2-wave VEX Victory Buff remain active from Wave 11+ alongside Overdrive; Solo auto-filters Co-op-only cards/trolls and runs 30s Solo Target Challenges.
- **✅ Phase 1 (Evacuate vs. Overdrive & Chaos Waves):** Every 5 waves starting after Wave 10 VEX, 20 s `[F5]`/`[F6]` vote for a 45 s Central Yard extraction (must stay inside zone; scaling XP + Victory) or Overdrive (1 s silence → klaxon + bass drop + procedural combat music + hazard banner). 6 full-wave mutators (2× simultaneously from Wave 21+; VEX waves exclude *One-Shot Fiesta* & *Toxic Fog*) + 3 mid-wave Fever/Mini-Invasion events.
- **✅ Phase 2 (11 Broken Run-Upgrades, Tiers 1–3):** `[F5]`/`[F6]`/`[F7]` quick-pick every 3 waves + after VEX/Crates/Duels; **Co-op full bleedout removes 1 random upgrade tier**.
- **✅ Phase 3 (Mystery Crate & 30s Team Duels):** 60/40 Jackpot/Troll crate (modified 3D Forbidden Weapons & Pea Shooter; *Selfish Deal* = 1 s flash + 15 s HUD/radar loss) and 5 pre-announced 30s Duel types with all 7 rewards (stackable *Crown* lost on Co-op bleedout, *Tactical Nuke*, *VEX Mode*, *Dictator Choice*, *Kill Tax*, etc.).
- **✅ Audio/HUD Juice & Progression:** Procedural Overdrive combat music (with audio settings toggle), ducking, `+5%` pitch ticks, radio crackle, event vignettes, ~6 medals (33 → 39), round awards, **OVERDRIVE** banner & **Hazard** charm.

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

- **2026-12-06: ✅ v3.3 Content, Animations, K9 & Equipment Expansion (Protocol v22):** Added overhauled first-person reloads for all 11 primary weapons, quadruped Enemy K9 Dogs (Wave 3+) & 12-kill Friendly K9 Unit killstreak (`KillstreakKind::K9Unit`), 4-tab Sandbox Menu (`1x/3x/5x` spawns), reworked Glock 17 Micro Roni Carbine Kit, 2nd conversion kits + 3D models for all 15 single-kit weapons, 12 new camos (53 total; `camo_bloodlust` wired to 25 K9 kills), EMP/Cryo tacticals + retrievable Throwing Knife, Crossbow Smoke Bolt fix, and 2.5x Scope Control bar fix.

- **2026-12-06: ✅ FN SCAR-H added as 18th playable weapon (Protocol v21):** Full-auto 7.62×51mm NATO battle rifle in Assault Rifles (unlock Player Lv 12, 600 RPM, 44 dmg, 20-rd straight mag, built-in wall penetration) with multi-tone FDE 3D model, dedicated 7.62 audio, all 93 attachments/skins/charms, and Level-20 semi-auto **7.62mm SSR Marksman Conversion** (`ssr_conversion`).

- **2026-12-05: ✅ v3.0.0 Overdrive & Chaos Update released (Protocol v18):** Shipped full Evacuate-vs-Overdrive loop, 6 Chaos Mutators (double stacking Wave 21+), Mid-Wave Fever Events, 11 3-tier Run-Upgrades, Trick-or-Treat Mystery Crates, 30s Team Duels / Solo Target Challenges, procedural Overdrive combat synth music, and M7 Overdrive progression, 6 medals (39 total), 3 Round Awards, OVERDRIVE banner & Hazard trophy charm.

- **2026-12-04: ✅ v3.0 Post-Wave-10 Overdrive & Chaos Roadmap finalized (Protocol v18):** Full Phases 1–3 package in Solo/Co-op/Hardcore with max-chaos stacking, Wave 21+ double mutators, 11 3-tier upgrades (lose 1 tier + Crown on co-op bleedout), Mystery Crate & 30s Duels/Solo Challenges, procedural Overdrive combat music, and Overdrive progression/cosmetics ([`V3_ROADMAP.md`](V3_ROADMAP.md)).

- **2026-12-04: ✅ v2.3.0 Commander VEX Co-op Scaling & Gameplay Polish (Protocol v17):** Added front-loaded 2–10 player co-op offense, ability, mobility, multi-target AI (flanker threat, split targeting, revive punishment), and bodyguard/elite-squad scaling for Commander VEX (`config/waves.toml`; Solo unchanged), alongside unified Juggernaut Suit HUD, 1v1 mid-match Workbench/timer fixes, cleaner co-op teammate cards, and Sandbox "All Killstreaks".
- **2026-12-02: ✅ v2.2.1 Blackout Emergency Lights & Tank Farm Fixes (Protocol v17):** Expanded blackout emergency lights from 8 to 16 evenly distributed drones across the Industrial Site (`MAX_LIGHTS = 16`, `MAX_LIGHT_CONES = 48`, gameplay lights prioritized); aligned diagonal connecting pipe between tanks 1 & 3 and relocated tank 2's ladder outward.
- **2026-12-02: ✅ v2.2.0 Gameplay, Charms & Visual Polish (Protocol v17):** Reworked charm mounts (zero-clipping standoff eyelets) & real 3D gravity/pendulum hanging physics; closer Workbench Modify zoom & killstreak picker z-order fix; 1v1 PvP death backdrop behind HUD + killer-weapon card; smoother, faster sliding (`11.4 m/s`, ease-in/out & camera blend); friendly co-op Juggernaut Suit visuals; Juggernaut nerf (20 kills, `1.8°` spread) + fixed spread-matched crosshair & always-on dynamic crosshair; enemy/boss rebalance (`config/enemies.toml`).
- **2026-12-02: ✅ v2.1.0 Polish & Feature Update (Protocol v17):** 1v1 Face-Off lobby, spawn facing, freeze reload block, countdown audio & 1v1-tailored Workbench; non-overlapping HUD with left-edge status rail & animated GPU/3D unlock previews; rotation-accurate Sentry laser, locator marker, enemy targeting & killstreak tuning; downed-cause kill feed & detailed pings; duplicate rental weapon fix; lowered visors, Glasses/Sunglasses & real 3D accessory previews.
- **2026-12-02: ✅ 1v1 PvP finalized (Protocol v17, `config/pvp.toml`):** CoD/Arena TTK, banned RPG/M32/Flamethrower/UBGL/Claymore, 1+1 grenades & +40 HP Stim, 60s + 15s Gunfight overtime capture, 2-round Mirror Random Weapon, indoor Killhouse, compass unsuppressed shot blips, disconnect cancels match, full XP/stats in public & private rooms.
- **2026-12-02: ✅ Official OCI Always-Free server (`play.milly.ammarnashar.dev`) + Self-Hosted Co-op dropdown:** Online accounts fixed to the official HTTPS API; Co-op menu defaults to non-editable Official Server with a dropdown option for Self-Hosted lobbies.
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
