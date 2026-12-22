# Milly v4.0 – "Operation Fortress" (Design Spec & Roadmap)

> **Target Release:** `v4.0.0` (Major Release) · **Protocol:** `v27` (strict `< 1,350 B` ENet MTU budget) · **Status:** ✅ M0–M5 Implemented & Verified (`2026-12-08`, 680/680 tests, 26/26 weapons clean, ready for release workflow)
> Linked from [`docs/PLAN.md`](PLAN.md). Contributor and testing rules live in [`AGENTS.md`](../AGENTS.md); build/test commands in [`docs/DEVELOPER_REFERENCE.md`](DEVELOPER_REFERENCE.md); stack and pitfalls in [`docs/TECH_NOTES.md`](TECH_NOTES.md); release checklist in [`docs/RELEASE_WORKFLOW.md`](RELEASE_WORKFLOW.md).

---

## 1. Vision, Scope & Core Design Pillars

**Goal:** Offer a dedicated **FPS + tactical Base-Defense & Economy mode ("Operation Fortress")** alongside **Classic Wave Mode**, with its own Play menu entry (Solo, Co-op, Sandbox), preserving classic Industrial Site survival (with Killstreaks & Wave 11+ Overdrive) completely untouched while giving Operation Fortress a focused base-defense loop (**NO Killstreaks** and **NO Overdrive / Evacuate**).

### Confirmed Guardrails (`✅`)

1. **Dedicated Mode Split (`✅`, 2026-12-13):** **Classic Wave Mode** keeps the original `120 × 90 m` Industrial Site, classic `18 s` intermission, random Supply Crates, `12 → 24` simultaneous enemy caps, full **Killstreaks (incl. A-10 "BRRRT")**, Wave 11+ **Overdrive & Evacuate**, and general new perks. **Operation Fortress** is a separate dedicated mode (`Scene::Fortress`, own Play menu entry for Solo / Co-op / Sandbox, `fortress` lobby/room/ticket flag) shipping Cash, Pause-Only Shop & Base-Command HQ, Warzone Loadout Drop, Slot Overclock, Permanent K9 Pack, Staged Wave Horde Escalation, 4 Outer Sectors + Defendable Sector Bases, 23 Fixed Build Pads, all 14 Turret Families (6-tier Lv.6 Mastery), and Basalt Siege AI across **Offline Solo**, **Online Solo**, **Co-op (1–10 players)**, and **Hardcore**.
2. **No Killstreaks & No Overdrive/Evacuate in Operation Fortress (`✅`, 2026-12-13):** Operation Fortress disables all player Killstreaks (both earned `[5]/[6]/[7]` and shop-bought) and disables Wave 11+ Overdrive / Evacuate votes, Chaos Mutators, Run-Upgrades, Mystery Crates, and Team Duels. Wave Risk, Special Waves (Blackout, Ambush, Juggernaut Assault), HVT Mini-Contracts (with cash bonus), and Commander VEX (every 10 waves) remain active.
3. **Supply Crates per Mode (`✅`):** Classic Wave Mode keeps random `MiniContractKind::Supply` crates active (`supply_crate_enabled = true` in `config/waves.toml`). Operation Fortress automatically suppresses random Supply Crates and reuses the 3D Supply Crate, parachute, and signal smoke assets as the **Warzone Loadout Drop**.
4. **100% Deterministic & Zero-Lag (`✅`):** All economy, shop, gate, pad, turret, siege AI, and horde simulation lives strictly in `core/` (60 Hz, bit-identical Windows/Linux, no wall clocks or `std::random_device`).

---

## 2. Economy, Pause-Only Shop, Killstreaks & Perks

### 2.1 Cash (`$`) Economy & Co-op Risk (`✅`)

- **Starts on Wave 1:** Players earn `$` from Wave 1 onward for kills, headshots, assists, specialists, wave clears, and HVT contracts. Green `$` HUD balance and `+$` popups provide immediate combat feedback.
- **Co-op Personal Accounts (CoD-Zombies Style):** Every player holds an individual cash balance. Players can **pool cash in partial contributions** at locked Sector Gates (`[E]`).
- **Co-op Bleedout Penalty:** Full bleedout in Co-op deducts **20% of current cash** (incentivizing revives alongside existing Overdrive penalties).

### 2.2 Pause-Only Shop (`[B]`) & Tactical Intermission (`✅`)

- **Pause-Only Access:** Opens with `[B]` **only during wave intermission** (in Wave Sandbox, `[N]` opens the Fortress Shop so `[B]` remains the Workbench).
- **Wave 3+ Tactical Intermission:** Waves 1–2 retain the fast `18 s` intermission. Starting with the intermission before **Wave 3**, the intermission extends to **`30 s`** with a **Ready toggle (`[F8]` or button in the Shop)** that triggers an immediate **`3 s` countdown** (majority vote in Co-op).
- **Free Auto-Refill Preserved:** Automatic refilling of ammo, armor plates, grenades, and exploded barrels between waves remains completely free.

#### Tab 1 — Operations Shop (M1, Base Support enabled in M3)

| Item | Tier / Cost | Behavior |
|---|---|---|
| **Warzone Loadout Drop** | `$1,500` | Drops a parachute crate + signal smoke in front of the player (`WorldObjectKind::LoadoutDrop`). Interacting with `[E]` opens the **1–5 Workbench Preset Picker**. In Co-op, **each player may use the same crate once**. |
| **Weapon Slot Overclock (*Pack-a-Punch*)** | Lv. 1 → Lv. 3 per slot | Upgrades **Primary**, **Secondary**, or **Special** weapon slots independently (damage, fire rate/handling & visual/audio punch). **Persists on that slot** when switching weapons via Warzone Loadout Drop. |
| **Permanent K9 Pack** | Lv. 1 → Lv. 4 | Permanent companion dog pack moved out of Killstreaks into the Shop. Each tier adds more dogs, higher HP, and higher bite damage. Fallen dogs **respawn only at wave end** (no mid-wave infinite respawns). |
| **Instant Killstreaks** | Per-streak `$` | Direct purchase of **UAV**, **Mortar**, **A-10 "BRRRT" Strafing Run**, **Napalm**, or **Juggernaut Suit** (discounted `-15%` with *Hardline*). |
| **Base Support** *(M3+)* | Per-use `$` | **Team Emergency Repair** (restores structure HP across all active pads) and **Next-Wave Turret Overcharge** (boosts turret fire rate/output for the upcoming wave). |

#### Tab 2 — Base-Command HQ (M3+)

- Displays **every single placed turret and structure across the entire map**, grouped cleanly by sector (e.g., *"North #2 · Heavy Railgun · Lv.2 · 84% HP · 41 Kills"*).
- Enables direct remote management during wave intermission without sprinting across sectors:
  - **Upgrade individually:** `Lv.1 → Lv.2 → Lv.3 → Lv.4 → Lv.5 (Path A or Path B) → Lv.6 (Path Mastery)`.
  - **Repair** damaged emplacements.
  - **Switch Target Priority** per turret.
  - **Sell** for a **`50%` cash refund**.

### 2.3 Killstreak Rebalance & A-10 "BRRRT" Strafing Run (`✅`, M0 + M1)

- **K9 Unit Removed from Killstreak Picker (M0):** `KillstreakKind::K9Unit` is removed from selectable killstreaks in M0 (keeping K9 simulation and 3D assets intact for the M1 Shop K9 Pack). Existing player profiles and saved presets containing `K9Unit` are automatically and safely migrated in `core/build.cpp` without duplicates, empty slots, or crashes.
- **Rebalanced 9-Killstreak Lineup:**

| Killstreak | Kills Required | Status | Notes |
|---|---:|---|---|
| **UAV** | `7` | Rebalanced (M0) | Also purchasable in Operations Shop |
| **Jammer Pulse** | `11` | Rebalanced (M0) | Disrupts enemy radar/electronics |
| **Mortar Strike** | `14` | Rebalanced (M0) | Also purchasable in Operations Shop |
| **A-10 "BRRRT" Strafing Run** | `15` | **NEW (M1)** | Takes the 9th killstreak slot freed by K9 |
| **Napalm Strike** | `16` | Rebalanced (M0) | Shares Tactical Map Tablet with A-10; also in Shop |
| **Sentry Turret (Mobile)** | `18` | Rebalanced (M0) | Deployable mobile sentry distinct from fixed pads |
| **Combat Overdrive** | `18` | Rebalanced (M0) | Personal combat buff |
| **Hunter-Killer Drone Swarm** | `24` | Rebalanced (M0) | Autonomous explosive drone flock |
| **Juggernaut Suit** | `30` | Rebalanced (M0) | M134-A2 Minigun armor suit; also in Shop |

- **A-10 "BRRRT" Strafing Run (M1):**
  - Uses the **exact same Tactical Map Tablet** as Napalm (`core/ks_airstrike.h` / `core/game_ks_airstrike.cpp` — click target point, rotate approach angle with mouse wheel / `R`, zero extra wire format needed beyond existing v20 strike orders).
  - A custom procedural low-poly **3D A-10 Thunderbolt II** dives low along a **`~36 × 7 m` corridor**, hammering a dense **`0.65 s` curtain of 30 mm tracer and explosive impacts** across the ground—shredding hordes, Riot Shields, and boss armor—followed by the signature time-delayed deep **GAU-8 "BRRRRRRT!"** procedural synth roar and jet thunder (`client/audio_synth.cpp`).

### 2.4 10 New Perks (11 → 21 Total, `config/perks.toml`) & 1v1 PvP Guards (`✅`, M1 + M3)

All 10 new perks live-reload from `config/perks.toml` (validated in `core/values.cpp`) and integrate into the Workbench picker:

| Slot | Perk ID | Name | Effect | 1v1 PvP Guard |
|---|---|---|---|---|
| **Slot 1 (Speed)** | `marathon` | **Marathon** | `+15%` sprint speed & stronger slide | Active |
| **Slot 1 (Speed)** | `stalker` | **Stalker** | `+35%` ADS movement speed | Active |
| **Slot 1 (Speed)** | `quickswap` | **Quickswap** | `45%` faster weapon swap & grenade throw | Active |
| **Slot 1 (Speed)** | `field_engineer` | **Field Engineer** | `-30%` structure repair cost & `+20%` structure HP *(active in Fortress M3+)* | **Disabled in 1v1 PvP** |
| **Slot 2 (Gear / Economy)** | `war_profiteer` | **War Profiteer** | `+25%` `$` from kills, specialists & HVT contracts | **Disabled in 1v1 PvP** |
| **Slot 2 (Gear / Economy)** | `hardline` | **Hardline** | `-2` kills required for killstreaks & `-15%` Shop killstreak cost | **Disabled in 1v1 PvP** |
| **Slot 2 (Gear / Economy)** | `pack_master` | **Pack Master** | `+35%` HP, `+25%` damage & `+15%` speed for Permanent K9 Pack | **Disabled in 1v1 PvP** |
| **Slot 2 (Gear / Economy)** | `demolition_expert` | **Demolition Expert** | `+30%` explosive damage for Frag, C4, Claymore, RPG-7 & M32 GL | Active (within PvP allowed gear) |
| **Slot 3 (Survival)** | `vampire` | **Vampire** | `+15 HP` per kill, `+25 HP` on headshot kill | **Disabled in 1v1 PvP** *(preserves No-Heal rule)* |
| **Slot 3 (Survival)** | `flak_jacket` | **Flak Jacket** | `-45%` damage from enemy grenades, Bombers, barrels & VEX rockets | Active |

---

## 3. Industrial Map Expansion — 4 Outer Sectors, Gates & 23 Build Pads (M2)

### 3.1 Wave Flow & Sector Topology

```mermaid
flowchart LR
    W1["Wave 1–2: Survival Warmup\n16–20 Enemies · Cash Active · 18 s Intermission · Shop"] --> T3["Pre-Wave 3 Intermission (30 s + Ready [F8])\n'FORTIFICATION ONLINE'"]
    T3 --> W3["Wave 3–7: Expansion & Base Building\n28–36 Enemies · 23 Pads · 14 Turrets · Base-Command"]
    W3 --> W8["Wave 8–10: Siege Storm & Commander VEX\n45–56 Enemies · Giant Cannons vs. VEX Bombardment"]
    W8 --> W11["Wave 11+: Overdrive + Fortress\nTier-3 A/B Super-Weapons vs. Chaos Waves"]
```

```mermaid
flowchart TD
    S_N["SECTOR A — North Bastion ($1,200)\nSafe Retreat Base (NO Outer Spawn)\n4 Build Pads (incl. 1x Heavy) + Main Hall Tunnel"]
    S_W["SECTOR B — West Tunnel & Command Yard ($2,000)\nSafe Retreat Base (NO Outer Spawn)\n5 Build Pads (Choke Traps + 1x Heavy)"]
    MAIN["INDUSTRIAL SITE CORE (120 x 90 m)\nMain Hall · Office · Container Yard · Ramp · Tank Depot\n+ 3 Central Court Starter Pads (unlocked at Wave 3)"]
    S_E["SECTOR C — East Artillery Deck ($2,500)\nHIGH-RISK: +1 Outer Basalt Siege Breach!\n5 Build Pads (incl. Heavy Artillery Deck)"]
    S_S["SECTOR D — South Fortress ($3,500)\nHIGH-RISK: +1 Outer Basalt Siege Breach!\n6 Build Pads (2x Heavy + Dual Choke)"]

    S_N <-->|"North Gate (x=-12..-6)"| MAIN
    S_W <-->|"West Gate (z=-22..-16)"| MAIN
    MAIN <-->|"East Gate (z=-24..-18)"| S_E
    MAIN <-->|"South Gate (x=12..18)"| S_S
```

### 3.2 Automatic Wave-Based Sector Unlocks & Defendable Sector Bases (`✅`)

- **Wave 1–2:** Classic Industrial Site warmup (cash accumulates from Wave 1).
- **Automatic Wave Unlocks (`Waves 3, 8, 13, 18`):** Outer sectors open automatically during the 30 s intermission entering Waves **3, 8, 13, and 18** (no cash-bought gates!). Opening a sector lifts its armored steel gate (`< 0.1 ms` Jolt + Detour switch) and activates its **Defendable Sector Base (Armored Command Reactor Core)**:
  - **4,000 HP** per Sector Base (`base_hp_max = 4000.0`).
  - **NO manual cash repair** (cannot be repaired with cash, Shop Emergency Repair, or Repair Support Hubs).
  - **`+12%` Inter-Wave Regen (`+480 HP`):** Living active bases automatically regenerate 12% of max HP at each wave clear.
  - **Strict `0 DMG` Flawless Defense Bonus (`+$150`):** At wave clear, each active base that took **0 damage** during the wave awards `+$150` cash (scaled by *War Profiteer*); even 1 HP of damage forfeits the bonus (`$0`) for that wave.
  - **Immediate Game Over on Loss:** If **ANY** Sector Base reaches `0 HP`, the reactor explodes and the match ends immediately in defeat (`MISSION FAILED — SECTOR BASE DESTROYED`).

| Sector | Gate Location | Auto-Unlock Wave | Outer Basalt Breach? | Build Pads | Strategic Role |
|---|---|---:|---|---:|---|
| **Core — Central Court** | Open at Wave 3 | Wave 3 | Existing map spawns | **3** | Immediate starter defense & early economy anchor |
| **Sector A — North Bastion** | North (`x = -12..-6`) | **Wave 3** | **No** (Safe Base) | **4** *(incl. 1× Heavy)* | First Command Reactor + tower-defense chokepoint |
| **Sector B — West Tunnel & Command Yard** | West (`z = -22..-16`) | **Wave 8** | **No** (Safe Base) | **5** *(Chokes + 1× Heavy)* | Second Command Reactor + multi-choke killbox |
| **Sector C — East Artillery Deck** | East (`z = -24..-18`) | **Wave 13** | **Yes (+1 Siege Breach)** | **5** *(incl. Heavy Deck)* | Third Command Reactor + elevated artillery sightlines |
| **Sector D — South Fortress** | South (`x = 12..18`) | **Wave 18** | **Yes (+1 Siege Breach)** | **6** *(2× Heavy + Dual Choke)* | Fourth Command Reactor + late-game twin heavy deck |
| **Total** | **4 Gates / 4 Bases** | `3 / 8 / 13 / 18` | **2 Safe / 2 Breach** | **23 Fixed Pads** | Full 360° multi-base fortress defense |

---

## 4. Fixed Build Pads & Complete 14-Family Turret Catalog (28 Tier-3 Forms)

### 4.1 Pad & Turret Rules (`✅`)

- **All 14 Families Available from Day 1:** Every player can construct any of the 14 families in-run right away; choices are governed purely by **Pad Type** (`Choke`, `Defense`, `Heavy`) and **`$` cost**.
- **Dual Management Workflow:**
  1. **Direct at Pad (`[E]`) — Anytime (including mid-combat):** Build, repair, upgrade, switch target priority, or sell (`50%` refund).
  2. **Base-Command HQ Tab (Pause Shop, `[B]`) — Intermission:** Manage every placed turret across all sectors remotely.
- **Upkeep Rule:** **Infinite ammunition**, but **NO automatic auto-heal between waves** — damage persists across waves until manually repaired (at pad, via Repair Hub/Drones, or via Shop Emergency Repair).
- **Per-Turret Target Priority:** Every combat turret is fully automatic and individually switchable between:
  - **`Nearest`** — closest valid threat.
  - **`Strongest`** — prioritizes Bosses, Commander VEX, Juggernauts, and Heavies.
  - **`Fastest`** — prioritizes Rushers, K9 Dogs, and fast flankers.
  - **`Densest Group`** — maximizes splash/AoE impact count.
  - *(Each family initializes with a smart default matching its role.)*
- **6-Tier Visual & Functional Evolution:** Every emplacement upgrades **`Lv.1 → Lv.2 → Lv.3 → Lv.4 → Lv.5 (Choice of Path A or Path B) → Lv.6 (Path Mastery)`**, with progressive procedural 3D silhouette growth, extra barrels/coils/armor plating, apex Mastery enhancements across all 28 specialized paths, and signature audio/VFX.

### 4.2 Choke Pads — 3 Families → 6 Tier-3 Specializations (M3)

| # | Family | Base (Lv. 1–2) | Tier 3 — Path A | Tier 3 — Path B |
|---|---|---|---|---|
| **1** | **Steel Barricade** | Armored firing-slit wall blocking passage | **Mega Armor Wall** *(extreme HP + mini firing-slit laser)* | **High-Voltage Shock Wall** *(damages & stuns melee attackers/Bombers)* |
| **2** | **Floor Trap** | Slowing disruption floor grid | **Cryo Stasis Grid** *(nearly freezes Rushers & K9 Dogs in place)* | **Thermite Armor-Breaker Field** *(melts Riot Shields & Juggernaut armor)* |
| **3** | **Auto-Mine & Laser Barrier** | Triggered chokepoint tripwire mine | **Plasma Cutter Laser Grid** *(lethal laser beams across the corridor)* | **Auto-Claymore Dispenser** *(continuously deploys fresh directional mines)* |

### 4.3 Defense Pads — 6 Families → 12 Tier-3 Specializations (M3)

| # | Family | Base (Lv. 1–2) | Tier 3 — Path A | Tier 3 — Path B |
|---|---|---|---|---|
| **4** | **Twin Autocannon** | 360° dual-barrel all-rounder | **Quad Shredder** *(4 barrels, extreme bullet hail vs. swarms)* | **AP Explosive Buster** *(armor-piercing explosive rounds vs. Shields/Heavies)* |
| **5** | **Inferno Thrower** | Close-quarters flamethrower turret | **Napalm Rain** *(leaves persistent burning fire pools)* | **Cryo Frost-Thrower** *(freezes entire Rusher & K9 packs)* |
| **6** | **Tesla Arc Tower** | Arc-lightning turret against groups | **Storm Coil** *(chain lightning arcs across up to 6 enemies)* | **EMP Disruptor** *(stuns Specialists, Riot Shields & Technician turrets)* |
| **7** | **Repair & Support Hub** | Auto-repair aura + ammo/armor support | **Engineer Drone Hangar** *(2 flying mini-drones rapidly repair neighbors)* | **Command Amplifier** *(`+25%` fire rate & damage for all neighboring turrets)* |
| **8** | **Precision Sniper Turret** | Long-range marksman emplacement | **Headhunter** *(1-hit headshots vs. Bombers, Snipers & HVTs)* | **Anti-Materiel Cannon** *(pierces heavy armor & Juggernaut helmets)* |
| **9** | **Flak Shotgun Turret** | Brutal close-range buckshot turret | **Dragon's Breath Volley** *(incendiary buckshot spread vs. hordes)* | **Shockwave Buckshot** *(heavy knockback pushing back Rushers & Bombers)* |

### 4.4 Heavy Pads — The 5 Giant Cannons (~3–3.5 m Tall, 5 Families → 10 Tier-3 Specializations, M5)

| # | Family (~3–3.5 m) | Base (Lv. 1–2) | Tier 3 — Path A | Tier 3 — Path B |
|---|---|---|---|---|
| **10** | **Siege Howitzer** | Heavy artillery with shockwave blast | **Cluster Bomb Howitzer** *(splits into 5 secondary sub-munitions)* | **Thermobaric Fire Crater** *(massive shockwave + burning fire crater)* |
| **11** | **Heavy Railgun** | Charged blue energy penetrator | **Hyper Penetrator** *(pierces lines, shields & melts Commander VEX)* | **Dual-Gauss Salvo** *(2 linked rail barrels firing in rapid alternation)* |
| **12** | **CIWS "BRRRT" Phalanx** | Colossal 6-barrel Gatling cannon | **Vulcan Storm** *(2,400 RPM tracer deluge vs. hordes)* | **Flak Airburst** *(shells detonate above cover)* |
| **13** | **MLRS Multi-Rocket Launcher** | Multi-tube rocket salvo launcher | **8-Rocket Swarm Salvo** *(8 homing mini-rockets simultaneously)* | **Bunker-Buster Missile** *(giant guided missile vs. Bosses/squads)* |
| **14** | **Helios Laser Tower** | Concentrated high-output continuous beam | **Focus Melt** *(ramps damage exponentially per second vs. Bosses/VEX)* | **Prism Split-Beam** *(splits the continuous beam across 3 targets simultaneously)* |

---

## 5. Wave Horde Escalation & Basalt Siege AI (M1 + M4)

### 5.1 Staged Horde Escalation (`config/waves.toml` + `core/game_waves.cpp`, M1)

| Stage | Active Simultaneous Enemies | Spawn Cadence & Behavior |
|---|---:|---|
| **Wave 1–2 (Warmup)** | `16–20` | Crisp `0.45 s` spawn cadence; classic combat pacing while building initial `$` |
| **Wave 3–7 (True Hordes)** | `28–36` | Multi-breach **Squad-Burst Spawns** from multiple entry points at once; higher Rusher, K9 & Bomber density |
| **Wave 8+ & Overdrive (Siege Storm)** | `45–56` | Full assault up to the **`56`-enemy Co-op cap** (protects `< 1,350 B` ENet MTU); DetourCrowd `MAX_AGENTS` raised from `96` → **`128`** |

- **Anti-Camp Push AI:** An anti-camp push timer drives distant Basalt troopers out of passive cover aggressively forward toward players and chokepoint barricades so waves never stall.

### 5.2 Dynamic Basalt Siege AI & Destruction (`core/game_enemies*.cpp` + `core/game_vex.cpp`, M4)

- **Situational Targeting (`EnemyTargetKind::Structure`):**
  - **Barricade Breaching:** Any barricade obstructing an enemy's path is attacked and demolished cleanly without causing NavMesh deadlocks or agent pile-ups.
  - **Turret Aggro:** Actively firing turrets pull nearby enemy aggro dynamically.
  - **Specialist Siege Roles:**
    - **Bombers:** Deal **`3×` structure damage** and charge barricades/emplacements.
    - **Grenadiers & Juggernauts:** Prioritize entrenched turrets and heavy nests.
    - **Technicians:** Deploy **EMP disruption** against active turrets.
    - **Commander VEX:** Targets high-density turret clusters with heavy bombardment.
- **Destruction Feedback:** HUD & radio warnings when structures take heavy fire, blinking compass indicators, explosive collapse with flying debris, and a **`3 s` rebuild cooldown** on destroyed pads before a replacement can be placed.

---

## 6. Technical Architecture & Protocol v27

- **Deterministic Core (`core/`):** `core/fortress.h`, `core/game_fortress.cpp`, and `core/game_fortress_defense.cpp` own all economy, shop, overclock, K9 pack, gate, pad, turret targeting, and siege state inside the 60 Hz deterministic simulation (bit-identical Windows/Linux).
- **Live-Reloadable Configuration (`config/fortress.toml`):** Holds all cash rewards, shop costs, Overclock Lv. 1–3 multipliers, K9 Pack Lv. 1–4 stats, sector gate prices, and all 14 turret families + 28 Tier-3 A/B stats. Validated in `core/values.cpp` alongside updates in `config/waves.toml`, `config/player.toml`, and `config/perks.toml`.
- **Protocol v27 (`NET_PROTOCOL_VERSION = 27`, strictly `< 1,350 B` ENet MTU):**
  - **`PacketClientInput` (`hasFortressCmd`):** Conditional **`3 B`** fortress command block (shop purchase, pad build/upgrade/repair/priority/sell, gate contribution, intermission Ready vote) — **`0 B` overhead on normal ticks**, reusing the unused upper header bits pattern established in Protocol v20.
  - **`Snapshot` Additions:** Compact player cash balance, per-slot Overclock levels, and K9 Pack tier (plus existing v20 tactical map strike order shared seamlessly by A-10 "BRRRT" and Napalm).
  - **In-Round `LoadoutUpdate`:** Allows the Warzone Loadout Drop (`[E]` preset 1–5 picker) to swap weapons mid-run authoritatively while preserving Slot Overclock levels.
  - **Conditional `PacketKind::BaseWorld` (M3+):** Sent only when fortress state is active/dirty (following the `FieldKsWorld` / `OverdriveWorld` pattern). Each of the 23 fixed pads packs into **~`10 B`**:
    - `padId` (5 bits) + `tierWire` (3 bits: 0=empty, 1..6=tier, 7=rebuilding) · `kind` (4 bits) · `branch A/B` (2 bits) · `targetPriority` (2 bits) · `owner` (4 bits) · `hp / hpMax` · `yaw / pitch` · `fxBits`.
    - Total worst-case payload for a **fully built 23-turret fortress**: **`~230 B`**, keeping 10-player Co-op + 56 active enemies + VEX/Overdrive strictly **`< 1,350 B` MTU**.
- **Instant Jolt & Detour Switching:** Dynamic `Physics::addBox`/`removeBox` + Detour polygon flags `FLAG_SECTOR_0..3` open sector gates and toggle barricade blocking in **`< 0.1 ms`** with zero runtime NavMesh regeneration. DetourCrowd `MAX_AGENTS` scales from `96` → **`128`** to accommodate 56 enemies + up to 10 players + K9 packs + friendly drones smoothly.

---

## 7. Wave 3 Presentation, Progression, Cosmetics & Sandbox (`F4`) (M5)

- **Wave 3 "FORTIFICATION ONLINE" Event:** Dramatic intermission transition before Wave 3 announcing unlocked Central Court Starter Pads and the 4 Sector Gates, activating the `30 s` tactical intermission + `[F8]` Ready skip.
- **v4.0 Progression & Cosmetics:**
  - **~6 New v4.0 Medals (`39 → 45`)** with Bronze/Silver/Gold tiers (covering sector unlocks, Tier-3 fortifications, heavy cannon mastery, K9 pack kills, A-10 "BRRRT" multi-kills, and fortress survival).
  - **New End-of-Round Awards** highlighting top base engineer, biggest spender/gate unlocker, and turret kill leader.
  - **`FORTRESS` Profile Banner** & **Mini-Cannon Trophy Charm**.
- **Co-op Tactical Pings (`[V]`):** Context-aware pings for locked Sector Gates (showing remaining `$` needed) and damaged Build Pads needing repair.
- **`F4` Sandbox Tools:** Instant fortress dev/testing actions: **`+$5,000` Cash**, **`Unlock All Sectors`**, **`Repair All Structures`**, plus Pause-Shop access via **`[N]`** (keeping `[B]` for Workbench in Sandbox).

---

## 8. Implementation Milestones (M0 → M5) & Verification Plan

| Milestone | Status | Scope | Key Files | Verification Gate |
|---|---|---|---|---|
| **M0: Roadmap Foundation, Disable Random Supply Crates & Killstreak Rebalance** | ✅ Done | `docs/V4_ROADMAP.md`, `docs/PLAN.md` update; `supply_crate_enabled = false` (keep 3D asset for Loadout Drop, keep HVT & Overdrive Mystery Crate); new killstreak costs (`7 / 11 / 14 / 16 / 18 / 18 / 24 / 30`); remove `K9Unit` from killstreak picker with safe saved-loadout migration | `docs/V4_ROADMAP.md`, `docs/PLAN.md`, `config/waves.toml`, `config/player.toml`, `core/values*`, `core/game_events.cpp`, `core/build.cpp`, `client/workbench_loadout.cpp`, `tests/test_waves_events.cpp` | `tools\build.bat release --no-linux` + `milly_tests.exe` (no random Supply Crates, HVT active, updated streak thresholds, safe K9 migration) |
| **M1: Cash Economy, Pause Shop, Overclock, K9 Pack, Loadout Drop, A-10 "BRRRT", 10 Perks, Horde Escalation & Protocol v27** | ✅ Done | `config/fortress.toml`, `$` economy + 20% Co-op bleedout, `[B]` Pause-Only Shop (`[N]` Sandbox), 30 s Wave 3+ intermission + `[F8]` Ready skip, Warzone Loadout Drop (`$1,500`), Slot Overclock Lv. 1–3, Permanent K9 Pack Lv. 1–4, **A-10 "BRRRT" Strafing Run (15 kills)** on Napalm tablet + 3D jet + GAU-8 synth, all **10 new perks** (`config/perks.toml`) + 1v1 PvP guards, Horde Escalation (`16–20` → `28–36` → `45–56`) + Squad Bursts + Anti-Camp Push + DetourCrowd `MAX_AGENTS = 128`, Protocol v27 (`hasFortressCmd`, Snapshot, In-Round `LoadoutUpdate`) | `config/fortress.toml`, `config/perks.toml`, `config/waves.toml`, `core/fortress.h`, `core/game_fortress.cpp`, `core/ks_airstrike.h`, `core/game_ks_airstrike.cpp`, `core/game_waves.cpp`, `core/navigation.cpp`, `core/net*`, `client/shop_overlay.*`, `client/scene_ks_airstrike.cpp`, `client/audio_synth.cpp`, `tests/test_fortress_economy.cpp`, `tests/test_net_mtu.cpp` | `milly_tests.exe` (`test_fortress_economy`, `test_net_mtu < 1,350 B`) + hidden screenshots (`--mute --hidden`) of Shop UI, `$` HUD, Loadout Drop & A-10 strafe |
| **M2: Industrial Map Expansion (4 Outer Sectors, Gates & 23 Fixed Pads)** | ✅ Done | Model all 4 outer sectors (Safe A/B; High-Risk C/D with Basalt breaches) + connecting passages + 23 collision-free pad placements; dynamic Jolt gates + Detour `FLAG_SECTOR_0..3`; Co-op `[E]` cash pooling; animated rising 3D steel gates with sparks & price markers | `core/map.h`, `core/map_industrial.cpp`, `core/navigation.*`, `client/industrial_world.cpp`, `tests/test_fortress_sectors.cpp` | `test_fortress_sectors` (Jolt/NavMesh toggling, gate pooling, safe vs. breach spawns) + hidden screenshots of all 4 sectors/gates + `tools/checks.ps1` + local `milly_server --coop` check |
| **M3: Fixed Build Pads, Base-Command HQ & 9 Choke/Defense Families (18 Tier-3 Forms)** | ✅ Done | Complete pad engine (`[E]` anytime at pad + **Base-Command HQ** tab in Shop); all 3 Choke + 6 Defense families & 18 Tier-3 A/B specializations; procedural 3D Lv. 1/2/3-A/B meshes; per-turret target priorities; persistent HP (no auto-heal); conditional `PacketKind::BaseWorld` (~10 B/pad); Base-Support shop items | `core/game_fortress_defense.cpp`, `client/scene_fortress.*`, `client/shop_overlay.cpp`, `core/net*`, `tests/test_fortress_defense.cpp`, `tests/test_net_mtu.cpp` | `test_fortress_defense` + `test_net_mtu` (23 built pads + 10 players + 56 enemies `< 1,350 B`) + hidden screenshots of Base-Command HQ & Tier-3 turrets |
| **M4: Basalt Siege AI & Structure Destruction** | ✅ Done | `EnemyTargetKind::Structure` situational AI, seamless barricade breaching, turret firing aggro, Specialist siege roles (Bomber `3×`, Grenadier/Juggernaut focus, Technician EMP, Commander VEX bombardment), HUD/radio alerts, compass blink, collapse debris & `3 s` rebuild cooldown | `core/game_enemies.cpp`, `core/game_enemies_specialists.cpp`, `core/game_bosses.cpp`, `core/game_vex.cpp`, `client/hud*`, `client/effects*`, `tests/test_fortress_siege.cpp` | `test_fortress_siege` (6/6) + `tools/checks.ps1` + local `milly_server --coop` check |
| **M5: 5 Giant Heavy Cannons (10 Tier-3 Forms), Wave 3 Transition, Cosmetics & Release Gate** | ✅ Done | All 5 Heavy-Pad Giant Cannons (~3–3.5 m procedural 3D meshes, recoil/charge animations, synth audio & impact VFX) + 10 Tier-3 A/B forms; Wave 3 `"FORTIFICATION ONLINE"` sequence; 6 v4.0 medals (39 → 45), 3 Round Awards, `FORTRESS` banner & Mini-Cannon charm; Co-op gate/pad pings; `F4` Sandbox tools; Wave 11+ Overdrive stacking | `core/game_fortress_defense.cpp`, `client/scene_fortress.cpp`, `client/audio_synth.cpp`, `client/effects_explosion.cpp`, `core/progress*`, `client/profile*`, `assets/lang/en.toml`, `tests/*` | Full `milly_tests.exe` (**680/680 passed**), `--check-weapons all` (**26/26 clean**), hidden screenshots, local `milly_server --coop` (`127.0.0.1`), and release via [`docs/RELEASE_WORKFLOW.md`](RELEASE_WORKFLOW.md) on Ammar's go-ahead |

### Verification Standards

- **Build Commands:** `tools\build.bat release --no-linux` per milestone (`tools\build.bat core` for fast core/test iteration).
- **Automated Suite (`.\build\tests\Release\milly_tests.exe`):**
  - `tests/test_waves_events.cpp` — M0 supply crate disable, HVT intact, killstreak thresholds & K9 loadout migration.
  - `tests/test_fortress_economy.cpp` — M1 income, pause-only shop, 30 s intermission + Ready skip, Slot Overclock persistence across Loadout Drop, K9 Pack Lv. 1–4 & wave-end respawn, 20% Co-op bleedout, horde escalation & squad bursts, A-10 "BRRRT" tablet order & corridor damage, all 10 new perks + 1v1 PvP guards.
  - `tests/test_fortress_sectors.cpp` — M2 Jolt/NavMesh gate toggling, team cash pooling, safe sectors A/B vs. siege breaches C/D.
  - `tests/test_fortress_defense.cpp` — M3–M5 all 14 turret families & 28 Tier-3 A/B specializations, Base-Command HQ operations, target priorities, persistent damage without auto-heal, Basalt Siege AI & destruction, 60 Hz Win/Linux determinism.
  - `tests/test_net_mtu.cpp` — 10-player Co-op snapshot with 56 active enemies + `PacketKind::BaseWorld` with all 23 upgraded pads strictly `< 1,350 B`.
- **Visual & Local Multiplayer Checks:** Headless verification screenshots (`--mute --hidden`) inspected visually per milestone; full `tools/checks.ps1` and local `milly_server --coop` (`127.0.0.1`) verification at major gates (**M2, M4, M5**).
