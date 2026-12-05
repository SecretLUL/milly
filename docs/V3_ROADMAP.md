# Milly v3.0 – Post-Wave-10 Overdrive & Chaos Update (Design Spec & Roadmap)

> **Target Release:** `v3.0.0` · **Protocol:** `v18` (strict `< 1,350 B` ENet MTU budget) · **Status:** ✅ Implemented & Released (`v3.0.0`, `2026-12-05`)
> Linked from [`docs/PLAN.md`](PLAN.md#L82). Build/test rules live in [`AGENTS.md`](../AGENTS.md) and [`docs/DEVELOPER_REFERENCE.md`](DEVELOPER_REFERENCE.md).

---

## 1. Scope & Core Design Decisions

**Goal:** After defeating **Commander VEX** on Wave 10, Milly pivots from linear enemy progression into an escalating roguelite/chaos loop for Solo and Co-op runs.

**Deliberately Excluded:** Physics prop chaos (kicking barrels, cranes, gas bottles) and static map traps/switches (TTK is too fast; luring enemies is not worth it).

### Confirmed Guardrails (`✅`)

1. **Release Scope (`✅`):** `v3.0.0` ships as one cohesive **"Overdrive & Chaos"** package covering Phases 1–3, Audio/HUD Juice, Overdrive Progression/Cosmetics, and `F4` Sandbox controls. Other open [`PLAN.md`](PLAN.md) items (e.g., FFA PvP, Missions, extra PvE maps) remain independent before or after `v3.0.0`.
2. **All Modes Supported (`✅`):** Fully playable in **Offline Solo**, **Online Solo**, **Co-op (1–10 players)**, and **Hardcore**:
   - **Solo adaptation:** Skips voting (instant pick), automatically filters pure Co-op upgrades (*Focus Fire*, *Medic Nova*, *Sacrifice Buff*), pure Co-op Mystery Crate outcomes (*Aggro Magnet*, *Selfish Deal*), and *Kill Tax*, and turns 30-second Team Duels into **30-second Solo Target Challenges** (e.g., *"Score 6 headshots in 30 s"* to claim the pre-announced reward).
   - **Hardcore:** Standard Hardcore modifiers stack alongside Overdrive, except *One-Shot Fiesta* which enforces its fixed 2-hit / 0-armor Glass Cannon rule cleanly.
3. **Full Stacking – "Max Chaos" (`✅`):** From Wave 11 onward, all existing wave systems (**Wave Risk**, **Special Waves** [Blackout, Ambush, Juggernaut Deploy], **Mini-Contracts** [HVT, Supply Crate], and the **2-wave VEX Victory Buff**) remain active and stack freely with Chaos Mutators, Mid-Wave Events, Mystery Crates, and 30s Duels.
4. **Conflict & Safety Matrix (prevent broken interactions only):**
   - **Wave 21+ Double Mutators:** Each wave rolls **2 simultaneous Chaos Mutators**. Incompatible pair blocked: *One-Shot Fiesta* + *Bloodlust* (continuous HP bleed conflicts with 2-hit glass-cannon survival).
   - **VEX Boss Waves (Wave 20, 30, …):** Chaos Mutators remain active **except** *One-Shot Fiesta* and *Toxic Fog* (excluded on boss waves so VEX cannot be 1-shot or force players into inescapable boss AoEs). *Tactical Nuke* deals heavy percentage damage (e.g., 35–45% max HP + shield strip) to Commander VEX rather than instant-killing the boss.
   - **Temporary Weapons:** *Weapon Roulette*, *Forbidden Weapon*, *Pea Shooter*, and *Commander VEX Mode* cleanly snapshot and restore the player's workbench loadout + existing rental weapon priority rules without corrupting magazine/reserve state.

---

## 2. Technical Architecture

- **Deterministic Core (`core/`):** All Overdrive state, RNG (`Random`), timers, upgrade tiers, crate outcomes, and duel counters live strictly in `core/` (bit-identical Windows/Linux; no `std::chrono` or `std::random_device`).
- **Live-Reloadable Config (`config/overdrive.toml`):** All timings, weights, mutator thresholds, upgrade Tier 1–3 numbers, crate 60/40 pools, duel targets/rewards, and evacuation XP tables live in `config/overdrive.toml` and are validated in `core/values.cpp`.
- **Zero-Mouse-Lock Quick Choices (`core/input.h`, `client/keys.h`):**
  - `Input::buttons` (`uint32_t`) currently uses bits `0..29`, leaving bits `30..31` free. Encode a 2-bit discrete choice channel (`00` = none, `01` = Choice 1, `10` = Choice 2, `11` = Choice 3) mapped to rebindable keys (default `[F5]`/`[F6]`/`[F7]`, avoiding movement, weapons `1–4`, killstreaks `4–6`, Settings `F1`, Debug `F3`, and Sandbox `F4`).
  - Handles Evacuate vs. Overdrive (`F5`/`F6`), 1-of-3 Run-Upgrade cards (`F5`/`F6`/`F7`), Dictator Choice (`F5`/`F6`), and Tactical Nuke activation (`F5` when armed and no choice prompt is active). Works mid-combat without locking the mouse cursor, stays deterministic in `Recording` replays, and automatically gets 3-tick packet-loss redundancy in `PacketClientInput`.
- **Networking (`Protocol v18` & `< 1,350 B` ENet MTU Budget):**
  - Follow the `FieldKsWorld` (`Protocol v14`) pattern: add a conditional `OverdriveWorld` packet (sent only while Overdrive/Evacuation is active) carrying shared state (active mutators, mid-wave event timer, evacuation zone progress, Mystery Crate position/state, live Top-3 duel leaderboard).
  - Base `Snapshot` adds minimal per-player/world overhead (1 presence bit in `phase`, compact player flags for Crown stacks, active temporary weapon/buff, and 1-bit `mini` scale flag on `SoldierState`).
  - `tests/test_net_mtu.cpp` must assert `< 1,350 B` under worst-case 10-player Co-op + VEX + Full-Stacking Overdrive.
- **Non-Overlapping HUD Layout Budget:**
  - **Top-center:** Overdrive hazard banner (`OVERDRIVE ACTIVE // SAFETIES OFF`) + wave number & Overdrive badge.
  - **Left-edge status rail (extended):** Active Wave Risk, Special Wave, 1–2 Chaos Mutators, Mid-Wave Event timer, and Mini-Contract.
  - **Top-right compact slot:** 30s Team Duel Top-3 leaderboard / Solo target progress bar.
  - **Lower-center non-blocking strip:** `[F5]`/`[F6]`/`[F7]` choice cards (Evacuate/Overdrive, Run-Upgrades, Dictator Choice) and armed Tactical Nuke prompt.
  - **Fullscreen edge layer (beneath HUD text):** Event vignettes + `∞` ammo badge.

---

## 3. Feature Specifications

### Phase 1: Structure Anchor & Chaos Waves (Core Loop from Wave 10)

#### 1.1 Evacuate vs. Overdrive

- **Trigger:** Immediately after defeating Commander VEX on **Wave 10**, repeatable every 5 waves (**Wave 15, 20, 25, …**).
- **Flow (`✅`):** 20-second intermission with HUD quick-vote (`[F5] Evacuate` / `[F6] Overdrive` or `Continue Overdrive`). Co-op majority wins; tie or timeout defaults to **Overdrive**. Solo decides immediately.
- **Option A – Evacuate (`✅`):**
  - Marked landing zone spawns in the **Central Yard** (hazard perimeter, smoke flare, radius indicator).
  - **45-second countdown** against endless Rusher waves; timer ticks down while **≥ 1 living player** stands inside the landing zone radius (pauses when empty).
  - Surviving to `0 s` triggers an official **Victory** screen + scaling Evacuation XP bonus (increasing at W10, W15, W20, W25+).
- **Option B – Overdrive (`✅`):**
  - Unlocks Chaos Mutators, Mid-Wave Events, Run-Upgrades, Mystery Crates, and 30s Duels/Challenges.
  - **Activation Sequence (no red light—reserved for Blackout):** `1.0 s` silence → industrial klaxon alarm + bass drop → procedural Overdrive synth combat music → brief screen shake → black-and-yellow hazard banner (`OVERDRIVE ACTIVE // SAFETIES OFF`) → permanent Overdrive badge beside the wave counter.

#### 1.2 Chaos Wave Mutators (Full Wave)

- **Frequency (`✅`):** **1 Chaos Mutator** per wave on Waves 11–20; **2 simultaneous Chaos Mutators** per wave from Wave 21+ (excluding *One-Shot Fiesta* + *Bloodlust* together, and excluding *One-Shot Fiesta* & *Toxic Fog* on VEX boss waves).
- **Mutator Pool (6):**
  1. **Toxic Fog ("Floor is Lava"):** Y-axis height check (`y < threshold`, e.g., `< 1.0 m`) deals damage over time after a ~6 s wave-start climb grace period. Forces players onto containers, roofs, catwalks, loading ramp, and pipes. Downed players do not suffer accelerated fog bleedout. *Visual detail:* all enemies wear procedural 3D **gas masks**.
  2. **Weapon Roulette:** Every 20 s (or every 4 kills) swaps the player to a random weapon from the full 17-weapon pool (with random attachments and infinite reserve ammo for the wave; weapon XP counts normally; real loadout restores after wave).
  3. **Chain Reaction:** Headshot kills trigger AoE explosions (domino chains through clustered enemies).
  4. **One-Shot Fiesta (Glass Cannon):** Every enemy dies in 1 hit; players have 0 armor and survive only 2 hits (even in Hardcore).
  5. **Bloodlust:** Continuous player HP drain; every kill heals 25% max HP and grants +30% movement speed (short refreshing burst).
  6. **Artillery Panic:** Every 4 s red ground target circles appear; strikes hit **both** players and enemies equally.

#### 1.3 Mid-Wave Events (15–20 s Adrenaline Peaks)

- **Frequency (`✅`):** 1 per wave on Waves 11–20; 1–2 per wave from Wave 21+.
- **Event Pool (3):**
  1. **Overcharge Fever (15 s):** No reloading (`∞` magazine), unlimited grenades, 2× enemy spawn rate.
  2. **Turbo Fever (20 s):** 160% speed for players (movement, fire rate, reload) **and** enemies.
  3. **Mini-Invasion (15 s):** Spawns 25 half-scale (`0.5×` visual + hitbox via 1-bit `mini` flag), hyper-fast Juggernauts or Bombers (respecting the 56-enemy concurrent cap via fast queue refill).

---

### Phase 2: "Broken" Run-Upgrades (Roguelite Escalation)

#### 2.1 Cadence, Stacking & Bleedout Penalty (`✅`)

- **Cadence:** Offered after VEX (Wave 10, 20, …), every **3 Overdrive waves** (13, 16, 19, …), plus instant picks from Mystery Crates and Duel wins.
- **Selection:** 15-second window to pick **1 of 3 random cards** via `[F5]`/`[F6]`/`[F7]` (auto-picks on timeout). Active for the current run only.
- **3-Tier Stacking & Bleedout Risk (`✅`):** Every upgrade stacks up to **Tier 3** (T1 / T2 / T3 scaling in `config/overdrive.toml`). Upgrades persist across waves and normal down/revive cycles, **but fully bleeding out in Co-op removes 1 random upgrade tier** (dramatically raising the value of revives).

#### 2.2 Full 11-Upgrade Pool (`✅`)

*Universal Upgrades (8):*
1. **Multishot (Double Barrel):** Fires +1 / +2 / +3 extra projectile(s) per shot with slight spread at zero extra ammo cost.
2. **Chain Lightning (Tesla Ammo):** Hits arc as lightning to 2 / 3 / 4 nearby enemies with scaling shock damage + blue arc VFX.
3. **Endless Rush (Kill-Chain):** Kills refill 100% magazine + +10% / +15% / +20% fire rate for 3 s (infinitely stackable within window).
4. **Fire Trail (Hot Wheels):** Sliding and sprinting leave a burning ground trail behind the player (scaling width, duration, and DoT).
5. **Emergency Nuke:** Full armor break automatically triggers an 8 m / 10 m / 12 m knockback shockwave (with short internal cooldown).
6. **Kamikaze Reload:** Every reload automatically launches a free live frag grenade forward (scaling blast/damage; T3 shorter fuse / bonus cluster).
7. **Vampire Armor:** Headshot kills restore 20% / 30% / 40% armor.
8. **Cluster Grenades:** Grenades split into 3 / 4 / 5 mini-grenades on detonation.

*Co-op-Only Upgrades (3 — automatically filtered in Solo):*
9. **Focus Fire:** Enemies hit by 2+ players take 3× / 3.5× / 4× damage and explode on death.
10. **Medic Nova:** Completing a revive releases a protective AoE shockwave + temporary shield/heal burst.
11. **Sacrifice Buff:** Grants +50% / +75% / +100% fire rate while any teammate is downed.

---

### Phase 3: Social Friction (Co-op Chaos & Schadenfreude)

#### 3.1 Mystery Crate ("Trick or Treat")

- **Spawn & Open Flow:** Spawns every 2–3 Overdrive waves with sonar ping/drop SFX, wall-visible `?` icon, and vertical light beam. First player to press `[E]` claims it → 2-second rising-pitch roulette SFX → outcome.
- **3D Weapon Visual Strategy (`✅`):** Reuse and visually transform existing 3D weapon models (no new `WEAPON_WORKFLOW.md` reference-image cycle required): black-and-gold glowing Explosive M134 Minigun, quad-salvo RPG-7, `0.55×` scaled miniature Pea Shooter with comedic "plop" SFX, and VEX Heavy Cannon from boss geometry.
- **Jackpots (Treat – ~60%):**
  1. **The Forbidden Weapon:** Explosive M134 Minigun or 4×-salvo RPG-7 with infinite ammo for 1 full wave.
  2. **God-Mode Stim:** 20 s invulnerability, 2× speed, no reload.
  3. **Instant Upgrade:** Immediate 1-of-3 Run-Upgrade choice for the opener only.
  4. **Honor Drop:** Full armor + free airstrike for the entire team (Solo: full armor + free airstrike).
- **Trolls (Trick – ~40%):**
  1. **Clown Trap:** Game-show buzzer/horn + smoke cloud + 3 enraged Bombers (or 6 Mini-Rushers) spawn around the opener.
  2. **Aggro Magnet *(Co-op only; filtered in Solo)*:** 15 s red bullseye above opener; all enemies ignore teammates and focus the opener.
  3. **Selfish Deal *(Co-op only; filtered in Solo)*:** Opener gets Forbidden Weapon, rest of team receives a **brief 1 s flash + 15 s HUD/radar disruption** (`✅` funny troll without unfair full-blind griefing).
  4. **Pea Shooter:** 20 s tiny 1-shot pistol (`0.55×` scale + "plop" SFX) or knife-only fallback.

#### 3.2 30-Second Team Duels / Solo Target Challenges

- **Flow:** Starts mid-wave with boxing gong / referee whistle. **Exact prize is pre-announced at start** (e.g., `DUEL: HEADHUNTER // PRIZE: TACTICAL NUKE`). Compact live Top-3 HUD leaderboard (Solo: progress bar `X / Target`), ping SFX on lead change, rising-pitch ticks in final 5 s.
- **Duel / Challenge Types (5):**
  1. **Melee Psycho:** Most knife kills (Solo: target count).
  2. **Headhunter:** Most headshot kills.
  3. **Demolitionist:** Most grenade / explosion kills.
  4. **Parkour Killer:** Most kills while sliding or airborne.
  5. **Untouchable:** Most kills without taking damage (resets to `0` on hit).
- **All 7 High-Impact Rewards (`✅`):**
  1. **Exclusive Extra Upgrade Card:** Instant 1-of-3 Run-Upgrade pick for the winner.
  2. **The Crown:** Floating golden 3D crown above the player's head + permanent +15% damage & +15% fire rate per stack; **lost upon full bleedout in Co-op** (aligned with upgrade-tier bleedout loss).
  3. **Free Self-Revive:** One-time automatic self-revive + knockback shockwave when downed (Solo: instant second-wind save).
  4. **Commander VEX Mode (30 s):** Equips VEX's heavy boss cannon + 500 bonus armor.
  5. **Tactical Nuke:** Armed airstrike (`[F5]` trigger) wiping 80–100% of current wave (high % HP damage + shield strip vs. VEX).
  6. **Dictator Choice:** Winner chooses the next wave's Chaos Mutator from 2 options (`[F5]`/`[F6]`).
  7. **Kill Tax *(Co-op only; filtered in Solo)*:** For the next wave, teammates' kills heal the winner / refill their magazine.
- **Loser Roast:** Random humorous kill-feed message for 0-point Co-op participants (e.g., `"[Name] provided moral support"`) + dry comedic sound cue.

---

### Cross-Cutting: Audio & HUD Juice

- **Procedural Overdrive Combat Music (`✅`):** Synthesized industrial/synth loop in `client/audio_synth.cpp` routed through `SoundGroup::Music`, toggled via a new **Settings → Audio** option (*"Overdrive Combat Music"*), dynamically intensifying during Fever events.
- **Audio Ducking:** Lower music and gunfire by ~40% for `0.8 s` on Overdrive alarms, duel gongs, and crate buzzers.
- **Pitch Variation:** `+5%` pitch increment per tick on the 2 s Mystery Crate roulette and the final 5 s of Duels.
- **Radio Crackle (`kssshh`):** Short tactical radio static cue before/after HUD announcements.
- **HUD Vignettes & Power-Down:** Colored screen-edge vignettes per active event (cyan/gold + `∞` ammo for Overcharge, toxic green bottom mist for Toxic Fog, white speedlines for Turbo Fever) + 3 s power-down audio cue before expiration.

---

### Progression, Cosmetics & Sandbox (`✅`)

- **XP & Stats:** Scaling Evacuation XP bonus (`W10 / W15 / W20 / W25+`) + new profile stats (*Successful Evacuations*, *Highest Overdrive Wave*, *Duel Wins*, *Mystery Crates Opened*).
- **Medals & Round Awards:** ~6 new Overdrive medals with Bronze/Silver/Gold tiers (33 → 39 medals, e.g., *Extracted*, *Overdrive Veteran*, *Crowned*, *Duel Champion*, *Clown Survivor*, *Double Chaos*) + 2–3 new End-of-Round Awards (*Duel King*, *Chaos Magnet*, *Crown Bearer*).
- **Overdrive Cosmetics:** Black-and-yellow **"OVERDRIVE"** profile banner + **"Hazard"** trophy charm unlocked via Evacuation / Wave 20 milestones.
- **Sandbox (`F4`) Controls:** Instant toggles/triggers for Overdrive state, Evacuation test, 1 or 2 Chaos Mutators, Mid-Wave Events, granting/stacking any Run-Upgrade, spawning Mystery Crates (with forced Treat/Trick outcome), and starting any 30s Duel/Solo Challenge.

---

## 4. Implementation Milestones & Verification Plan *(✅ M1–M7 Completed)*

| Milestone | Scope | Key Files (Expected) | Verification Gate |
|---|---|---|---|
| **M1: Foundation, Config & Protocol v18** | `config/overdrive.toml`, `OverdriveValues` validation, `Input::buttons` bits 30–31 (`F5`/`F6`/`F7`), `OverdriveState` + `OverdriveWorld` packet (`NET_PROTOCOL_VERSION = 18`), `F4` Sandbox hooks | `config/overdrive.toml`, `core/values.*`, `core/input.h`, `client/keys.*`, `core/net*`, `tests/test_net_mtu.cpp` | `milly_tests` + `test_net_mtu` asserting `< 1,350 B` in 10-player VEX + Full-Stacking worst case |
| **M2: Phase 1A – Evacuate vs. Overdrive & Music** | Wave 10/15/20+ 20s vote, Central Yard extraction zone + 45s timer + endless rushers + Victory screen/XP, Overdrive activation sequence (1s silence → klaxon + bass drop + banner + badge), procedural Overdrive combat music + Settings toggle | `core/game_waves.cpp`, `core/game_overdrive.cpp`, `client/audio_synth.cpp`, `client/audio_events.cpp`, `client/hud_events.cpp`, `client/settings*`, `client/results_menu.cpp` | Core unit tests (vote majority/tie/timeout, zone pause/resume, scaling XP) + hidden screenshot of banner/extraction zone + audio test |
| **M3: Phase 1B – Chaos Mutators & Mid-Wave Events** | All 6 Chaos Mutators (incl. W21+ double mutators + conflict matrix), procedural 3D enemy gas masks, 1-bit `mini` scale/hitbox, all 3 Mid-Wave Events, HUD vignettes, radio crackle & power-down SFX | `core/game_overdrive.cpp`, `core/game_combat.cpp`, `core/game_enemies.cpp`, `client/scene_frame_figures.cpp`, `client/hud_events.cpp`, `client/effects_events.cpp` | Core determinism & mutator tests + hidden verification screenshots (Toxic Fog gas masks, Mini-Invasion scale, HUD rail + vignettes) |
| **M4: Phase 2 – Run-Upgrades (11 × 3 Tiers)** | Card roll + Solo filtering, non-blocking `[F5]`/`[F6]`/`[F7]` HUD cards, all 11 mechanics + VFX (Tesla arcs, fire trail, shockwaves, clusters, focus explosions), Co-op full-bleedout 1-tier loss | `core/game_upgrades.cpp`, `core/game_combat.cpp`, `core/game_equipment.cpp`, `client/effects*`, `client/hud_events.cpp` | Unit tests for all 11 upgrades across Tiers 1–3, Solo filter, and Co-op bleedout penalty |
| **M5: Phase 3A – Mystery Crate ("Trick or Treat")** | Crate spawn/beam/wallhack `?`, 2s rising-pitch roulette, 4 Jackpots & 4 Trolls (Solo filtering), modified 3D weapon variants (Explosive M134, 4× RPG, `0.55×` Pea Shooter), Selfish Deal 1s flash + 15s HUD/radar disruption | `core/game_overdrive.cpp`, `client/weapons/*`, `client/scene_events.cpp`, `client/hud*`, `client/audio_events.cpp` | Crate roll distribution & loadout restore tests + hidden screenshots of crate beam, Forbidden Weapon, and Pea Shooter |
| **M6: Phase 3B – 30s Duels & Solo Challenges** | Gong/whistle, pre-announced prizes, compact Top-3 HUD leaderboard, 5 duel types + Solo target mode, all 7 rewards (3D floating Crown + bleedout loss, VEX Mode, Tactical Nuke, Dictator Choice, Self-Revive, Kill Tax), Loser Roast | `core/game_duels.cpp`, `client/hud_coop.cpp`, `client/scene_frame_player.cpp`, `client/audio_events.cpp` | Unit tests for tiebreakers, Solo target mode, bleedout Crown loss, Nuke % VEX damage + hidden screenshot of Crown & Top-3 HUD |
| **M7: Progression, Cosmetics & v3.0 Release Gate** | 6 new medals (33 → 39), Overdrive profile stats, 2–3 Round Awards, OVERDRIVE banner & Hazard charm, `assets/lang/en.toml` + `de.toml` batch-sync (per [`RELEASE_WORKFLOW.md`](RELEASE_WORKFLOW.md)), full QA | `core/progress*`, `client/profile*`, `assets/lang/*.toml`, `tests/*` | Full `tools/checks.ps1`, ASan build, 10-player Co-op load test on local `milly_server --coop`, and Linux release build |
