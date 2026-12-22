# Milly – Design & Development Plan

> **Single Source of Truth** · Updated: 2026-12-08 · Working title "Milly" (❓ may change) · **Protocol v27** · **45 Medals** (`v4.0.0` "Operation Fortress" M0–M5 complete)
> Contributor, workflow, and testing rules live in [`AGENTS.md`](../AGENTS.md); build/test commands in [`docs/DEVELOPER_REFERENCE.md`](DEVELOPER_REFERENCE.md); build environment, stack & known technical pitfalls in [`docs/TECH_NOTES.md`](TECH_NOTES.md).

**Legend:** ✅ **Decided** (confirmed by Ammar) · 💡 **Proposal** (confirm with Ammar before merging to `main`) · ❓ **Open** (clarify before dependent implementation). Initial balancing numbers in `config/*.toml` are chosen by the implementing developer/agent and presented for tuning.

---

## 1. Current Project Status (2026-12-07)

- **Completed Foundation (M0–M5d & Expansions):**
  - **Weapons & Workbench:** **19 playable weapons** (AR incl. FN SCAR-H, SMG, Shotgun incl. **Browning 725** over-under break-action with Sawed-Off Breacher & Double-Trigger Salvo conversion kits, DMR, Sniper, LMG, Pistols, Special Weapons incl. M32 GL, RPG-7, Crossbow, M2 Flamethrower) + **M134-A2 Minigun** (**20/20** passing the 3D geometry checker), **53 procedural skins** across 5 categories, **5 trophy charms**, 12 attachment slots (incl. 2 conversion kits on every weapon, reworked Glock 17 Micro Roni Carbine Kit, and **Akimbo (Dual-Wield)** conversion kit on 6 weapons: Glock 17, Desert Eagle, Colt Python, MP5, P90, KRISS Vector — CoD-style LMB/RMB independent firing with no ADS, blocked Optic/Underbarrel/Stock slots, 2× reserve, Revolver dual speedloader, 1st/3rd-person/workbench dual rendering, dual HUD/crosshair, per-hand effects & stereo audio, Last-Stand single-pistol fallback & Hardcore downed-FF fix, and 1v1 PvP `akimbo_damage_factor`) with a weight system, overhauled multi-phase first-person reload animations for all 11 primary weapons, **4-view workbench** (Loadout Dashboard, Weapon Switcher, Tactical Blueprint, 2×6 Skins & Charms Dock), and hardened **weapon build pipeline**.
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
- ✅ **Weapons & naming:** Real weapon names exist solely in `config/*.toml` (easy to change before any release). New weapons require a **generated reference set** (Nano Banana 3, `tools/weapon_reference.py`) & the **4-step workflow** (`docs/WEAPON_WORKFLOW.md`).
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

### 3.5 v4.0 – "Operation Fortress" *(✅ M0–M5 Implemented & Verified 2026-12-08)*

Full design spec and M0–M5 roadmap live in [`docs/V4_ROADMAP.md`](V4_ROADMAP.md) (**Protocol v27**, `config/fortress.toml`, strict `< 1,350 B` ENet MTU):

- **✅ Dedicated Mode Split (Classic Waves vs. Operation Fortress):** **Classic Wave Mode** stays pure Industrial Site survival (`120 × 90 m`, classic `18 s` break, random Supply Crates, `12 → 24` simultaneous cap, full **Killstreaks incl. A-10 "BRRRT"**, Wave 11+ **Overdrive & Evacuate**, and general perks). **Operation Fortress** has its own dedicated Play menu entry (**Solo / Co-op / Sandbox**, plus Co-op room/lobby mode flag) with Cash, Pause-Only Shop (`[B]`; `[N]` in Sandbox), Base-Command HQ, Warzone Loadout Drop, Slot Overclock, Permanent K9 Pack, Base Support, 4 Outer Sectors, Sector Bases, 23 Build Pads, 14 Turret Families, and Basalt Siege AI — with **NO Killstreaks** (neither earned nor shop-bought) and **NO Overdrive / Evacuate**.
- **✅ Economy, Pause-Only Shop & Base-Command HQ (Operation Fortress):** Cash (`$`) from Wave 1 (personal Co-op accounts, `20%` Co-op bleedout penalty), Pause-Only Shop (`[B]`; `[N]` in Sandbox), `30 s` Wave 3+ intermission + `[F8]` Ready skip (free auto-refill kept), **Warzone Loadout Drop (`$1,500`)** reusing the 3D Supply Crate asset (random Supply Crates disabled in Fortress), persistent **Slot Overclock (Lv. 1–3)**, **Permanent K9 Pack (Lv. 1–4)** (respawns at wave end), Base Support, and the **Base-Command HQ** tab for remote per-turret upgrades/repairs/priority/selling.
- **✅ Killstreak Rebalance (Classic Waves), A-10 "BRRRT" & 10 New Perks:** Rebalanced 9-killstreak roster (`7/11/14/15/16/18/18/24/30`) moving K9 to the Fortress Shop and introducing **A-10 "BRRRT" Strafing Run (15 kills)** on Napalm's Tactical Map Tablet in Classic Waves; **10 new live-reloaded perks** in `config/perks.toml` (`11 → 21`) with explicit mode guards (`vampire`, `war_profiteer`, `hardline`, `pack_master`, `field_engineer`).
- **✅ 4 Outer Sectors (Auto-Unlock Waves 3/8/13/18), Defendable Sector Bases, 23 Fixed Build Pads, 14 Turret Families (6-Tier Lv.6 Mastery) & Siege AI:** Sectors automatically open on **Waves `3, 8, 13, 18`** (**Sector A North Bastion** & **Sector B West Tunnel** safe bases; **Sector C East Artillery Deck** & **Sector D South Fortress** with outer Basalt Siege Breaches), each activating a defendable **4,000 HP Sector Base Command Reactor** (NO cash repair, `+12%` inter-wave regen, strict `0 DMG` Flawless Defense Bonus `+$150`, ANY Base destroyed = immediate Game Over!). 23 pads support all **14 families** (3 Choke, 6 Defense, 5 Heavy Giant Cannons) with **`Lv.1 → Lv.4 → Lv.5 (Path A/B) → Lv.6 (Path Mastery)`** evolutions, per-turret target priorities, persistent damage (no auto-heal), staged horde escalation (`16–20` → `28–36` → `45–56`, DetourCrowd `MAX_AGENTS = 128`), Basalt Siege AI (targeting Sector Bases, barricades, and turrets; Bomber `2.5×`/`3×`, direct-LOS Grenadier, Technician EMP, Commander VEX EMP Beam & bombardment), and v4.0 progression/cosmetics (6 medals `39 → 45`, 3 round awards, `FORTRESS` banner, Mini-Cannon charm).
- **Milestones (M0–M5):**
  - [x] **M0:** `docs/V4_ROADMAP.md` & `PLAN.md`, disable random Supply Crates (`supply_crate_enabled = false`), rebalance killstreaks & remove/migrate `K9Unit` from killstreak picker
  - [x] **M1:** `config/fortress.toml`, Cash & Pause Shop (`[B]`), 30 s intermission + `[F8]` Ready, Loadout Drop, Slot Overclock Lv. 1–3, Permanent K9 Pack Lv. 1–4, **A-10 "BRRRT"**, 10 new perks + 1v1 PvP guards, Horde Escalation + `MAX_AGENTS = 128`, Protocol v27
  - [x] **M2:** 4 Outer Sectors (A–D), back-passages, 23 fixed pad positions, Jolt/Detour (`FLAG_SECTOR_0..3`) gates & Co-op cash pooling
  - [x] **M3:** Build-pad engine (`[E]` anytime) + **Base-Command HQ** tab, all 3 Choke & 6 Defense families (18 Tier-3 A/B forms), `PacketKind::BaseWorld` (~10 B/pad)
  - [x] **M4:** Basalt Siege AI (`EnemyTargetKind::Structure`), barricade breaching, turret aggro, Specialist/VEX siege roles & collapse debris
  - [x] **M5:** All 5 Giant Heavy Cannons (10 Tier-3 A/B forms), Wave 3 `"FORTIFICATION ONLINE"`, v4.0 medals/banner/charm, Co-op gate/pad pings, `F4` Sandbox tools & verification gate (680/680 tests, 26/26 weapons clean)
- **Decision Log (v4.0):** `2026-12-08` ✅ Finalized full v4.0 "Operation Fortress" scope (14 turret families, Pause-Only Shop + Base-Command HQ, A-10 "BRRRT", 10 perks, 4 sectors, Protocol v27); `2026-12-09` ✅ Expanded to 6-tier turret progression (`Lv.5` A/B + `Lv.6` Path Mastery), VEX EMP Beam, and automatic wave-based sector unlocks (`Waves 3/8/13/18`) with defendable `4,000 HP` Sector Bases (`+12%` regen, strict `0 DMG` Flawless Bonus, Base destroyed = Game Over); `2026-12-13` ✅ Split **Operation Fortress** into its own dedicated Play menu mode (Solo / Co-op / Sandbox, separate from Classic Wave Mode) and removed **Killstreaks** (both earned and shop-bought) as well as **Overdrive / Evacuate** from Operation Fortress — Ammar.

---

## 4. Idea Parking Lot (`💡` not yet decided)

- **General:** Destructible environment · Night-vision attachment & night maps · Extraction-light / roguelite runs · More "barrel moments" (hissing gas cylinders/pressure tanks, shootable power boxes/water puddles with brief stun) · Custom English ping voice lines & deep Juggernaut voice · Optional VEX trophy charm/skin · Automatic co-op revive inside Medic Station · Vehicles (probably not).
- **💡 Field Upgrades (`[C]`):**
  - **Deployable Cover:** Chest-high steel/Kevlar shield with viewing slit, optional bipod rest.
  - **EMP Pulse (Field):** ~10 m pulse against specialists (opens Shieldbearer, disrupts Juggernaut/Bomber, 2–3 s stun).
- **💡 Killstreaks (`[5]`/`[6]`/`[7]`):**
  - **Care Package (4–5 kills):** Parachute crate with random higher killstreak, rental weapon, or full resupply.
  - **Precision Airstrike (8–10 kills):** Laser-marked strafing run (~35 × 6 m) with jet autocannon (*BRRRT*).
  - **Attack Helicopter (13–14 kills):** Circles for ~30–35 s with autocannon & searchlight.
  - **Tactical Nuke / "Wave Clear" (25 kills without dying):** 5 s alarm siren → clears all active enemies spectacularly + bonus XP.