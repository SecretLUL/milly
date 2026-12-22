// Game rules for the "game" (M1), "range" (M2), and "waves" (M3) scenes:
// player movement, weapons, equipment, enemies, waves, and HUD/VFX state.
// Runs without graphics and advances exactly one tick per step.
//
// Split across multiple files:
//   game.cpp                     Core tick, player movement/mantling, damage, view/HUD, checksum
//   game_weapons.cpp             Inspect, loadout/build, weapon switching, firing, bullets, underbarrel
//   game_combat.cpp              Hits, soldier damage, helmets, range targets, corpses, streaks/medals
//   game_equipment.cpp           Armor, knife, grenades, barrels, loot
//   game_field.cpp               Base field equipment & killstreaks (crates, UAV, mortar)
//   game_field_new.cpp           New field equipment (Medic Station, Special Magazine, Adrenaline)
//   game_ks_airstrike.cpp        Jammer Pulse / Napalm killstreaks
//   game_ks_turret.cpp           Automated Sentry & Hunter Drone killstreaks
//   game_ks_juggernaut.cpp       Juggernaut Suit & Minigun killstreak
//   game_enemies.cpp             Base enemy AI: vision, hearing, cover, movement, combat, tick helpers
//   game_enemies_specialists.cpp Specialist AI (Juggernaut, Infiltrator, Grenadier, Sniper, Bomber, Shield)
//   game_bosses.cpp              Phase 1 bosses (Pyromaniac, Phantom, Engineer, Sentries)
//   game_vex.cpp                 Final boss Commander VEX
//   game_waves.cpp               Wave progression, spawning, breaks, round end
//   game_events.cpp              Special waves & random events (Blackout, HVT, Supply, Objective)
//   game_ping.cpp                3D ping system & downed pistol
//   game_coop.cpp                Co-op multiplayer layer, player context, lag compensation
#pragma once

#include "core/build.h"
#include "core/event.h"
#include "core/game_state.h"
#include "core/input.h"
#include "core/map.h"
#include "core/navigation.h"
#include "core/physics.h"
#include "core/random.h"
#include "core/values.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace milly {

struct DamageLogEntry {
    std::uint64_t tick = 0;
    int wave = 0;
    DownedCause cause = DownedCause::Unknown;
    EnemyType enemy = EnemyType::Soldier;
    bool mini = false;
    float rawDamage = 0.0f;
    float armorDamage = 0.0f;
    float healthDamage = 0.0f;
    float armorBefore = 0.0f;
    float armorAfter = 0.0f;
    float hpBefore = 0.0f;
    float hpAfter = 0.0f;
    bool lethal = false;
};

struct DamageSourceTotal {
    std::string label;
    float totalDamage = 0.0f;
    float armorDamage = 0.0f;
    float healthDamage = 0.0f;
    int hits = 0;
};

struct DeathDamageSummary {
    std::uint32_t seq = 0;
    std::uint64_t tick = 0;
    int wave = 0;
    DownedCause fatalCause = DownedCause::Unknown;
    EnemyType fatalEnemy = EnemyType::Soldier;
    bool fatalMini = false;
    bool fatalDownedOnly = false;
    float fatalRawDamage = 0.0f;
    float hpBeforeFatal = 0.0f;
    float hpMax = 100.0f;
    float armorBeforeFatal = 0.0f;
    float armorMax = 0.0f;
    std::array<ChaosMutator, 2> mutators{ChaosMutator::None, ChaosMutator::None};
    MidWaveEvent midWaveEvent = MidWaveEvent::None;
    DuelKind duelKind = DuelKind::None;
    bool duelActive = false;
    WaveRisk waveRisk = WaveRisk::None;
    SpecialWave specialWave = SpecialWave::None;
    bool overdriveActive = false;
    bool hardcore = false;
    std::vector<DamageSourceTotal> recentBySource; // last 600 ticks (10 s), sorted descending by totalDamage
    std::vector<DamageSourceTotal> waveBySource;   // entire current wave, sorted descending by totalDamage
    std::vector<DamageLogEntry> lastHits;          // up to last 16 hits chronologically
};

class Game {
public:
    // build: attachments on the assault rifle (empty = bare weapon); pistol is bare.
    Game(Map map, std::shared_ptr<const Values> values, std::uint64_t seed, Build build = {});
    // Primary weapon, pistol, builds of both weapons, and tactical grenade.
    Game(Map map, std::shared_ptr<const Values> values, std::uint64_t seed, const Loadout& loadout);

    // Advances the simulation by exactly one tick.
    void step(const Input& input);

    const GameState& state() const { return s_; }
    const Map& map() const { return map_; }
    const Values& values() const { return *values_; }
    // Weapon in hand with all attachments applied.
    const WeaponValues& weapon() const { return weapon_; }
    // Weapon in slot 0 (Primary), 1 (Secondary), or 2 (Special with Overkill perk).
    const WeaponValues& weaponAtSlot(int slot) const {
        return weapons_[static_cast<std::size_t>(std::clamp(slot, 0, MAX_WEAPON_SLOTS - 1))];
    }
    // Build of the weapon in hand.
    const Build& build() const;
    // Build of the weapon in slot 0 (Primary), 1 (Secondary), or 2 (Special with Gunsmith perk).
    const Build& buildAtSlot(int slot) const;
    const Loadout& loadout() const { return loadout_; }
    // Combined effect of selected perks.
    const PerkEffect& perks() const { return perk_; }
    // New build for primary weapon (tactical grenade is stored in build).
    void setBuild(const Build& build);
    // New loadout from workbench. Both weapons are reloaded, primary is in hand.
    void setLoadout(const Loadout& loadout);
    // Events from the last tick (for audio/VFX).
    const std::vector<Event>& events() const { return events_; }
    // Progress events from the last tick (kills, waves, bonus XP).
    const std::vector<ProgressEvent>& progressEvents() const { return progress_; }

    // Apply updated tuning values (config files reloaded during gameplay).
    void setValues(std::shared_ptr<const Values> values);

    // Teleports the player to a position (for tests).
    void teleportPlayer(Vec3 pos, float yaw);
    // Deals damage to the player (for tests and enemy hits). Armor absorbs first.
    void damagePlayer(float damage, Vec3 fromPos);
    // Number of living soldiers.
    int livingSoldiers() const;

    // --- Wave mode ---
    // Enemy navigation mesh (only in wave mode, else nullptr).
    const Navigation* navigation() const { return map_.waves ? &nav_ : nullptr; }
    // True only in Operation Fortress mode (expanded Industrial map, bases, pads, shop; no killstreaks/Overdrive).
    bool fortressActive() const { return map_.waves && map_.fortress && !pvpActive_; }
    // Physics world accessor (for raycast & dynamic gate tests).
    const Physics& physics() const { return physics_; }
    // Player takes no damage (load tests, sandbox, and tests).
    void setInvulnerable(bool on) { invulnerable_ = on; }
    bool isInvulnerable() const { return invulnerable_; }
    // Operation Fortress sandbox: Main Base and Outposts take no damage; walls and turrets still do.
    void setBaseInvulnerable(bool on) { baseInvulnerable_ = on; }
    bool isBaseInvulnerable() const { return baseInvulnerable_; }
    // For tests and verification screenshots: set player armor (clamped to max).
    void setArmor(float value) { s_.player.armor = std::clamp(value, 0.0f, s_.player.armorMax); }
    // Set which tactical grenade (GRENADE_FLASH or GRENADE_SMOKE) the player carries.
    void setTacticalGrenade(int kind);
    // Immediately starts a wave (tests).
    void startWave(int number);
    // For tests: puts the round directly into a wave break with a risk offer
    // (or with activated == true into an active risk wave with optional revive shield).
    void testSetWaveBreakWithRisk(int wave, WaveRisk risk, bool activated = false, float shieldRem = 0.0f);
    // --- Hardcore & event test helpers ---
    void setHardcore(bool on);
    bool isHardcore() const { return s_.waves.hardcore; }
    void testSetSpecialWave(SpecialWave preview, SpecialWave active);
    void testSetMiniObjective(MiniContractKind kind, Vec3 pos, int targetIndex, float remaining);
    void testActivateMortarTarget(float fieldCharge = -1.0f);
    // For tests: directly deploys the friendly K9 pack (K9Unit moved out of selectable killstreaks for M1 Shop).
    bool testActivateK9Pack();
    // --- v4.0 Operation Fortress (Economy, Shop, Overclock, K9 Pack, Loadout Drop) ---
    bool applyLoadoutDrop(int slot, const Loadout& loadout);
    bool consumePendingLoadoutDrop(int slot);
    void setLoadoutDropPresets(const std::array<Loadout, 5>& presets);
    void awardFortressCash(int slot, int baseAmount, bool applyWarProfiteer = true);
    void respawnPermanentK9Packs();
    void sandboxFortressGrant(FortressSandboxAction action, int slot = -1);
    void testSetWaveBreak(int completedWave, float remainingSec = -1.0f);
    // --- v4.0 Operation Fortress Defense & M4 Basalt Siege AI hooks ---
    bool damageFortressPad(int padId, float damage, bool isBomber = false);
    void empDisableFortressPad(int padId, float durationSec = 4.0f);
    int findBlockingBarricadePad(Vec3 pos, Vec3 moveDir, float maxDist = 3.2f) const;
    int findNearestStructurePad(Vec3 pos, float maxDist, bool preferTurret = true) const;
    bool damageSectorBase(int sectorId, float damage, bool isBomber = false);
    int findNearestSectorBase(Vec3 pos, float maxDist = 200.0f) const;
    // Returns a borrowed legendary loan weapon cleanly and restores the original loadout weapon.
    void returnLoanWeapon();
    // Stops wave spawning (for enemy AI tests).
    void stopWaves();
    // --- Sandbox controls (deterministic in core) ---
    void setWavesPaused(bool on);
    bool wavesPaused() const { return wavesPaused_; }
    // Clears all living enemies and starts wave `number` cleanly from the beginning.
    void jumpToWave(int number);
    // Jumps immediately to the next wave (current wave + 1).
    void skipWave();
    // Immediately removes all living enemies (including queue and enemy grenades).
    void removeAllEnemies();
    // Spawns a single enemy of any type at a clear spot in front of the player (or at a gate).
    // Returns the index in state().soldiers or -1.
    int spawnEnemyInSandbox(EnemyType type);
    // Phase 2 boss helper: spawns Commander VEX in sandbox (phase 1..3, optionally already landed).
    int spawnVexInSandbox(int phase = 1, bool landedImmediately = false);
    bool isBossWave(int wave) const;
    // VEX co-op offensive scaling curve t(players) in [0.0, 1.0] (0.0 for Solo / players <= 1).
    float vexCoopOffenseFactor(int players) const;
    float vexCoopOffenseFactor() const;
    // Concurrent living bodyguard cap for co-op player count (0 for Solo / players <= 1).
    int vexBodyguardCap(int players) const;
    int livingVexBodyguards() const;
    // For tests: clears regular enemies/queue of a boss wave without clearing bossFinalePending_.
    void testClearRegularWave();
    // Fully heals the player and refills armor and spare plates to maximum.
    void healAndArmorFull();
    // Refills magazines, reserves (all weapon slots + underbarrel), and grenades.
    void refillAmmoAndGrenades();
    // Marks all 3 equipped killstreak slots as ready (Sandbox).
    void grantAllKillstreaks();
    // Applies changed equipment perks (e.g. after workbench edit in sandbox) immediately.
    void reequip();
    // Ends the current round immediately (Pause menu "End Round"): Phase End as after death.
    void endRoundNow();
    // --- v3.0 Overdrive & Chaos (M1/M2 foundation, gameplay & Sandbox controls) ---
    void resetOverdriveState();
    int computeEvacBonusXp(int wave) const;
    void sandboxSetOverdriveActive(bool on);
    void sandboxSetMutator(int slot, ChaosMutator mutator);
    void sandboxSetMidWaveEvent(MidWaveEvent ev);
    void sandboxGrantUpgrade(RunUpgrade upg, int slot = -1);
    void sandboxTriggerUpgradeDraft();
    void sandboxTriggerEvacVote();
    void sandboxStartEvac();
    void sandboxClearOverdrive();
    void sandboxSpawnMysteryCrate(int forcedGroup = 0, MysteryOutcome forcedOutcome = MysteryOutcome::None);
    void sandboxEquipTempWeapon(OverdriveTempWeapon w);
    void sandboxStartDuel(DuelKind forcedKind = DuelKind::None, DuelReward forcedReward = DuelReward::None);
    void sandboxGrantDuelReward(DuelReward reward, int slot = -1);
    void testSetOverdriveShowcase(const std::string& mode);
    OverdrivePlayerState overdrivePlayerForSlot(int slot) const;
    void refreshOverdriveTeammateVisuals();
    // Places a ready smoke cloud at a position (tests and screenshots).
    void setSmoke(Vec3 pos);
    // Spawns an enemy at this position immediately (tests). Returns index in state().soldiers or -1.
    int spawnEnemy(EnemyType type, Vec3 pos, float dir = 0.0f);
    // Phase 1 boss test helper: places an operational Engineer sentry gun directly.
    int spawnSentryForTest(int engineerIndex, Vec3 pos, float yaw = 0.0f);
    // Phase 1 boss test helper: sets EMP/stun/sentry-target status directly on player.
    void testSetBossEffects(float empRemaining, float stunRemaining, bool sentryTarget = false);
    // For verification screenshots (--test-gegner): enemies stand still where placed (still see, aim, and shoot).
    void setEnemiesStandStill(bool on) { enemiesStandStill_ = on; }
    // Enable damage numbers outside shooting range.
    void setDamageNumbers(bool on) { damageNumbersOn_ = on; }
    // Number of cover points on the map (tests, debug).
    int coverCount() const { return static_cast<int>(covers_.size()); }
    // Number of elevated walkable sniper vantage points outside buildings (tests).
    int sniperVantageCount() const { return static_cast<int>(sniperVantages_.size()); }
    // Does this enemy know where the player is (combat)? For tests.
    bool enemyInCombat(int id) const;
    // Is the enemy currently at a cover point? For tests.
    bool enemyInCover(int id) const;
    // Does the enemy have a move target and is still moving toward it? For tests.
    bool enemyMoving(int id) const;
    // Can the player see this point (no wall, no smoke in between)? For bot.
    bool visibleFromPlayer(Vec3 point) const;

    // --- Co-op mode (up to 10 players) ---
    void enableCoop(bool noCorpsePhysics = true);
    bool isCoop() const { return coopActive_; }
    // --- PvP 1v1 Duel mode (Phase 3) ---
    void enablePvp1v1(bool mirrorRandom = false);
    bool isPvp() const { return pvpActive_; }
    bool isPvpMirror() const { return s_.pvp.mirrorRandom; }
    void startPvpMatch();
    void cancelPvpMatch();
    PvpState pvpStateForPlayer(int slot) const;
    Loadout generatePvpMirrorLoadout(int roundNum) const;
    void teleportCoopPlayer(int slot, Vec3 pos, float yaw);
    void pvpSpawnForSlot(int slot, bool sidesSwapped, Vec3& posOut, float& yawOut) const;
    float pvpSpawnYaw(int slot, bool sidesSwapped) const;
    static bool isPvpBannedWeapon(WeaponClass wc);
    static bool isPvpAllowedWeapon(WeaponClass wc) { return !isPvpBannedWeapon(wc); }
    static bool isPvpAllowedAttachment(const AttachmentValues& a);
    static bool isPvpAllowedLethal(LethalKind k);
    static bool isPvpAllowedTactical(TacticalKind k);
    static bool isPvpAllowedPerk(const PerkValues& p, const PvpValues& pv);
    static bool isPvpAllowedPerkSlot(const Values& values, int slot);
    static Loadout sanitizePvpLoadout(const Loadout& loadout, const Values& values);
    // Adds a player at slot 0..9 (asSpectator = true only for anti-exploit lock in the same wave).
    bool addCoopPlayer(int slot, const std::string& name, const Loadout& loadout, bool asSpectator = false);
    void removeCoopPlayer(int slot);
    void setCoopLoadout(int slot, const Loadout& loadout);
    void setCoopPing(int slot, int pingMs);
    // Advances one 60 Hz tick for all active co-op players.
    // lagTick: optional server tick the client saw when shooting (lag compensation).
    void stepCoop(const std::array<Input, MAX_COOP_PLAYERS>& inputs,
                  const std::array<bool, MAX_COOP_PLAYERS>& active,
                  const std::array<std::uint32_t, MAX_COOP_PLAYERS>& lagTick = {},
                  const std::array<std::uint8_t, MAX_COOP_PLAYERS>& lagFrac = {});
    // Complete state from player `slot`'s perspective (with all others as `teammates`).
    GameState stateForPlayer(int slot) const;
    // Only the player part of stateForPlayer(slot), without copying the entire state (~100 KB).
    const PlayerState& playerForSlot(int slot) const;
    // Lightweight read-only view of all player-related fields for snapshots.
    struct PlayerSnapshotData {
        const PlayerState* player = nullptr;
        const WeaponState* weapon = nullptr;
        const WeaponState* stowedWeapon = nullptr;
        const std::array<WeaponState, MAX_WEAPON_SLOTS>* weaponSlots = nullptr;
        int weaponCount = 2;
        int activeWeapon = 0;
        const HudState* hud = nullptr;
        int revives = 0;
        int shots = 0;
        int hits = 0;
    };
    PlayerSnapshotData playerSnapshotData(int slot) const;
    void buildTeammateList(int excludeSlot, std::vector<TeammateState>& out) const;
    // Full 1st-person view of a living co-op player for spectators.
    SpectatorState spectatorStateForSlot(int targetSlot) const;
    // Co-op server: extracts per-player popup lists accumulated since last tick (send exactly once).
    void takeCoopPopups(int slot, std::vector<KillFeedEntry>& killFeed, std::vector<XpPopup>& xp,
                        std::vector<AwardPopup>& awards, std::vector<DamageIndicator>& damage,
                        std::vector<DamageIndicator>& detected, bool& hitmarker, bool& hitKill,
                        bool& hitHead, bool& hitArmor, float& damageFlash);
    int coopPlayerCount() const;
    bool allCoopPlayersDefeated() const;
    std::uint32_t coopTick() const { return coopTick_; }
    // For local co-op tests only (off by default):
    void testMakeCoopFieldAndKillstreaksReady(int onlySlot = -1);
    void testSetCoopTestEnemies();
    // Co-op client: moves only the local player character (prediction).
    void stepClientPrediction(const Input& input);
    // Co-op client: syncs active weapon & weapon values to authoritative server snapshot.
    void syncClientWeapon(int activeSlot, const WeaponState& activeWeapon,
                          const std::array<WeaponState, STATE_WEAPON_SLOTS>& slots, int slotCount,
                          std::uint8_t loanSlot = 255, std::uint32_t loanSeed = 0);
    // Co-op: client reload sync (optional serverAmmoLeft for Akimbo left magazine).
    void syncClientReload(bool serverReloading, float serverReloadFraction, int serverAmmo, int serverAmmoLeft = -1);
    // Co-op client: reconciles recoil and internal recoilTarget cleanly without fighting handleWeapon().
    void syncClientRecoil(float yaw, float pitch, bool hardReset);
    // Client camera carry: drains recovered recoil delta so releasing fire never snaps aim back to center.
    void consumeRecoilCarry(float& yaw, float& pitch);
    // 1v1 PvP client: deterministically applies the round's Mirror Random loadout from pvpSeed_ + roundNum.
    void applyClientPvpMirrorLoadout(int roundNum);
    // Co-op client: spawns a local ragdoll corpse for an enemy death reported by server.
    void spawnClientCorpse(EnemyType type, bool helmet, Vec3 pos, float dir, float crouch, int part, Vec3 impulse,
                           bool mini = false);
    void updateClientCorpses();
    Physics& physics() { return physics_; }
    GameState& mutableState() { return s_; }
    void adoptClientEvents(std::vector<Event> ev, std::vector<ProgressEvent> pe) {
        events_ = std::move(ev);
        progress_ = std::move(pe);
    }

    std::uint64_t checksum() const;

    // Diagnostic telemetry for client protokoll.txt (excluded from GameState & checksum).
    const DeathDamageSummary* lastDeathSummary() const;
    static std::string damageSourceLabel(DownedCause cause, EnemyType enemy, bool mini);

private:
    enum class Ai : std::uint8_t { Search, Investigate, Combat };
    // Who is currently dealing damage: determines what a kill counts toward.
    struct DamageSource {
        KillSource kind = KillSource::Other;
        int weapon = -1;
    };
    // Sets the damage source for the duration of a scope and restores the previous one afterward.
    struct SourceScope {
        DamageSource& target;
        DamageSource old;
        SourceScope(DamageSource& t, DamageSource next) : target(t), old(t) { t = next; }
        ~SourceScope() { target = old; }
        SourceScope(const SourceScope&) = delete;
        SourceScope& operator=(const SourceScope&) = delete;
    };
    // What is currently damaging a player: recorded in kill feed when downed/killed.
    struct PlayerDamageContext {
        DownedCause cause = DownedCause::Unknown;
        EnemyType enemy = EnemyType::Soldier;
        int attackerSlot = -1;     // co-op friendly fire attacker slot (-1 = none)
        bool suppressFeed = false; // true for PvP opponent damage (emits its own PvP kill-feed entry)
        bool mini = false;         // true when dealt by a Mini-Invasion mini enemy
    };
    struct PlayerDamageScope {
        PlayerDamageContext& target;
        PlayerDamageContext old;
        PlayerDamageScope(PlayerDamageContext& t, PlayerDamageContext next) : target(t), old(t) { t = next; }
        ~PlayerDamageScope() { target = old; }
        PlayerDamageScope(const PlayerDamageScope&) = delete;
        PlayerDamageScope& operator=(const PlayerDamageScope&) = delete;
    };
    struct BoolScope {
        bool& target;
        bool old;
        BoolScope(bool& t, bool next) : target(t), old(t) { t = next; }
        ~BoolScope() { target = old; }
        BoolScope(const BoolScope&) = delete;
        BoolScope& operator=(const BoolScope&) = delete;
    };
    // Co-op: safely switches into `newSlot`'s context for a scope and restores the previously active player afterward.
    struct PlayerContextScope {
        Game& game;
        int prev = -1;
        int target = -1;
        bool switched = false;
        bool saveTarget = false;
        PlayerContextScope(Game& g, int newSlot) : game(g), prev(g.activePlayer_), target(newSlot) {
            if (!game.coopActive_ || target < 0 || target >= MAX_COOP_PLAYERS ||
                !game.slots_[static_cast<std::size_t>(target)].occupied) {
                return;
            }
            saveTarget = true;
            if (target == prev) {
                return;
            }
            if (prev >= 0 && prev < MAX_COOP_PLAYERS && game.slots_[static_cast<std::size_t>(prev)].occupied) {
                game.savePlayerContext(prev);
            }
            game.loadPlayerContext(target);
            switched = true;
        }
        ~PlayerContextScope() {
            if (saveTarget) {
                game.savePlayerContext(target);
            }
            if (!switched) return;
            if (prev >= 0 && prev < MAX_COOP_PLAYERS && game.slots_[static_cast<std::size_t>(prev)].occupied) {
                game.loadPlayerContext(prev);
            } else {
                game.activePlayer_ = prev;
            }
        }
        PlayerContextScope(const PlayerContextScope&) = delete;
        PlayerContextScope& operator=(const PlayerContextScope&) = delete;
    };

    // Internal soldier state beyond what is visible.
    struct SoldierInternal {
        int path = 0;            // fixed patrol path index
        int waypoint = 0;        // next point on path
        int pathDir = 1;
        float wait = 0.0f;       // pause at waypoint
        bool combat = false;
        float reaction = 0.0f;   // remaining reaction time
        float withoutSight = 0.0f;
        float alert = 0.0f;      // after being hit, notices player even from behind
        float shotTimer = 0.0f;
        int inBurst = 0;
        float pause = 0.0f;
        float respawn = 0.0f;    // remaining time until respawn
        int corpse = 0;          // physics ragdoll handle (0 = none)
        Vec3 vel;
        bool dummy = false;      // shooting range dummy: stands still, doesn't shoot
        float burnRem = 0.0f, burnDamage = 0.0f; // incendiary ammo
        float burnSum = 0.0f, burnTimer = 0.0f;  // for damage numbers
        DamageSource burnSource;

        // --- Wave mode ---
        int agent = -1;          // navigation crowd agent ID
        Ai ai = Ai::Search;
        Vec3 searchCenter;       // searches around this point
        Vec3 lastPos;            // last seen or heard player position
        float detection = 0.0f;  // 0 to 1: how much he has noticed the player
        bool sees = false;       // sees the player this tick
        float aiTimer = 0.0f;    // time until next decision
        float investigateRem = 0.0f;
        bool urgent = false;     // running (combat, shot heard)
        float yieldCooldown = 0.0f; // cooldown before yielding again after a jam
        int cover = -1;          // cover point index
        bool peeking = false;    // currently peeking out of cover and firing
        Vec3 peekPos;            // fires from here (beside tall cover)
        float phaseTimer = 0.0f; // time until switching between peeking and hiding
        float noLineOfFire = 0.0f; // how long unable to shoot from cover
        bool flanking = false;   // moving to flank the player
        float grenadeCooldown = 0.0f;
        float flashlightTime = 0.0f; // how long blinded by flashlight
        float helmetRem = 0.0f;
        float helmetMax = 0.0f;
        float stepDist = 0.0f;
        bool free = false;       // slot is unoccupied (wave mode)
        int targetPlayer = 0;    // co-op: which player slot this enemy is pursuing
        // --- Specialists ---
        float aimTimer = 0.0f;   // Sniper: how long aiming; Grenadier: how long aiming launcher
        bool retreating = false; // Sniper, Grenadier: backing away from player (doesn't shoot while retreating)
        int belt = 0;            // Juggernaut: rounds in ammo belt
        float reload = 0.0f;     // Juggernaut: remaining reload time
        float flankSide = 1.0f;  // Infiltrator: runs past player on left (+1) or right (-1)
        float knifeTimer = -1.0f; // Infiltrator: slash in progress? (< 0 = no)
        float knifeCooldown = 0.0f;
        bool smokeUsed = false;  // Infiltrator: one-time tactical smoke used?
        float smokeRetreatRem = 0.0f; // Infiltrator: remaining counter-flank retreat after smoke
        float jukeTimer = 0.0f;  // Infiltrator: zigzag juke timer while sprinting
        float jukeSide = 1.0f;   // Infiltrator: current lateral juke direction (+1 / -1)
        // --- Sniper stays outdoors and at range ---
        bool hasVantage = false; // Sniper: moving to `vantage`
        Vec3 vantage;            // Sniper: desired position (outdoors, at range)
        std::vector<Vec3> vantagePath;
        std::size_t pathStep = 0;
        float cornerHoldRem = 0.0f; // Sniper: corner-hold time (aim progress preserved after losing LOS)
        float sinceDirectSight = 999.0f; // seconds since last direct LOS (for fair crate penetration)
        Vec3 lastSightPos;       // exact position where player was last seen directly
        // --- Bomber ---
        float shoutTimer = 0.0f; // pause until next battle cry
        float fuseTimer = -1.0f; // >= 0: fuse counting down to detonation
        // --- Shield (Breacher) ---
        float windowRem = 0.0f;  // remaining durability of glass viewport in shield
        float staggerTimer = 0.0f; // > 0: staggered by explosion/flashbang/tank/drone/EMP
        float cryoTimer = 0.0f;    // > 0: chilled by Cryo Grenade (slowed speed, accuracy, fire rate)
        float empDisruptTimer = 0.0f; // > 0: disrupted & revealed by player EMP Grenade
        // --- Boss Phase 1 (Pyromaniac, Phantom, Engineer) ---
        float tankRem = 0.0f;         // Pyromaniac: remaining HP of back fuel tank
        float flameTimer = 0.0f;      // Pyromaniac: duration of current flame burst
        float flameZoneTimer = 0.0f;  // Pyromaniac: interval until next ground fire zone
        float flameSoundTimer = 0.0f; // Pyromaniac: throttle for flamethrower sound event
        float fireGrenadeCooldown = 0.0f;
        float teleportCooldown = 0.0f; // Phantom: cooldown until next teleport katana counter
        float katanaTimer = -1.0f;    // Phantom: >= 0 active katana attack
        bool katanaHit = false;       // Phantom: has current slash checked damage?
        float katanaCooldown = 0.0f;  // Phantom: pause until next regular katana slash
        float droneRem = 0.0f;        // Engineer: remaining HP of hovering shield drone
        float sentryCooldown = 0.0f;  // Engineer: cooldown until next sentry placement
        float empCooldown = 0.0f;     // Engineer: cooldown until next EMP grenade
        int droneDestroyer = -1;      // Engineer: player slot who destroyed drone (-1 = intact)
        // --- Assist & Savior tracking ---
        float maxHealth = 100.0f;
        int burnPlayer = 0;           // co-op: player slot who triggered incendiary burn
        std::array<float, MAX_COOP_PLAYERS> damageFromPlayer{};
        std::uint16_t damagedByMask = 0; // v3.0 M4 Focus Fire: distinct players who hit this enemy
        std::array<float, MAX_COOP_PLAYERS> lastThreatened = [] {
            std::array<float, MAX_COOP_PLAYERS> a{};
            a.fill(999.0f);
            return a;
        }();
        // --- Guaranteed plate/ammo drops (VEX, reinforcements, bodyguard) ---
        bool guaranteedLoot = false;
        bool isBodyguard = false;
        // --- Player sentry targeting (Item #10) ---
        std::uint16_t targetSentryId = 0; // active PlayerSentry::id being engaged (0 = player)
        float sentryAggro = 0.0f;         // seconds remaining after being shot by a player sentry
        float sentryHitFxCooldown = 0.0f; // throttle for continuous hit sparks (e.g. flamethrower)
        // --- v4.0 Operation Fortress: anti-camp push timer & Basalt Siege AI (M1b & M4) ---
        float coverHoldTimer = 0.0f;
        EnemyTargetKind targetKind = EnemyTargetKind::Player;
        std::int8_t targetPadId = -1;
        float structureAggro = 0.0f;
    };

    // Bullet ballistics (rifle or shotgun).
    struct BulletValues {
        float damage = 0.0f;
        float headFactor = 1.0f, bodyFactor = 1.0f, limbFactor = 1.0f;
        float rangeFull = 0.0f, rangeMin = 0.0f, damageMinFactor = 1.0f;
        float penetration = 0.0f; // meters of wall
        bool ammoApplies = false; // primary weapon ammo type applies (not for shotgun)
        float throwForce = 1.0f;  // ragdoll impulse multiplier (visual only)
        int pierceEnemies = 0;    // sniper: how many enemies the bullet pierces
        float pierceFactor = 1.0f;
        // Special Magazine: 0..1, 1 = full helmet/body armor penetration.
        float helmetPenetration = 0.0f;
        float armorPenetration = 0.0f;
    };
    enum class HitKind { Bullet, Explosion, Burn, Knife };

    // A cover point beside an obstacle where an enemy can take cover.
    struct Cover {
        Vec3 pos;         // standing position on navmesh
        Vec3 outward;     // direction away from obstacle (horizontal, unit length)
        Vec3 along;       // direction along obstacle face (unit length)
        bool tall = false; // taller than a standing man (else: crouch cover only)
        int occupied = -1; // index of enemy currently using it
    };

    // A sound in this tick that enemies can hear.
    struct Sound {
        Vec3 pos;
        float range = 0.0f;
        bool gunshot = false; // reveals exact position immediately
        int player = 0;       // co-op: player slot that caused it
    };

    // Per-player internal state (once per PlayerSlot in co-op; for active player in Game::p_).
    struct PlayerInternal {
        // Movement & controls
        std::uint32_t prevButtons = 0;
        float jumpBuffer = 0.0f;
        float airTime = 0.0f;
        float slideCooldown = 0.0f;
        Vec3 slideDir{};
        float slideTime = 0.0f;
        float slideEntrySpeed = 0.0f;
        float slidePeakSpeed = 0.0f;
        float climbCooldown = 0.0f;
        Vec3 climbFrom{}, climbTo{};
        float climbTime = 0.0f, climbDuration = 0.0f;
        bool climbCrouched = false;
        float stepDist = 0.0f;
        float withoutHit = 0.0f;
        bool sprinting = false;
        float prevYaw = 0.0f, prevPitch = 0.0f;

        // Weapon & aiming
        float shotTimer = 0.0f;
        float shotTimerLeft = 0.0f;
        float reloadRem = 0.0f;
        int shotInBurst = 0;
        int shotInBurstLeft = 0;
        float fireIdle = 10.0f;
        float fireIdleLeft = 10.0f;
        float fireIdleRight = 10.0f;
        float recoilTargetYaw = 0.0f, recoilTargetPitch = 0.0f;
        float recoilCarryYaw = 0.0f, recoilCarryPitch = 0.0f;
        int shotQueued = 0;
        int shotQueuedLeft = 0;
        float reloadDuration = 1.0f;
        bool reloadUnderbarrel = false;
        int reloadCounter = 0; // for dual-mag
        float underbarrelTimer = 0.0f;
        std::array<int, MAX_WEAPON_SLOTS> reloadCounterSlot{};
        int switchTarget = -1;
        float switchTime = 0.0f, switchDuration = 0.0f;
        bool switchSwapped = false;
        int shellsLoaded = 0;
        float pumpTimer = -1.0f;
        bool pumpReported = false;
        bool hitInShot = false;
        float swayTime = 0.0f;
        float swayStrength = 0.0f;
        bool reloadWithChambered = false;
        bool reloadWithChamberedLeft = false;

        // Equipment & effects
        float knifeTime = -1.0f;
        int knifeTarget = -1;
        bool knifeHit = false;
        Vec3 lungeVel{};
        float equipmentCooldown = 0.0f;
        float empShockRem = 0.0f;

        // Streaks & medals
        float sinceKill = 1000.0f;
        int headStreak = 0;
        float adsTime = 0.0f;
        float sinceWeaponSwitch = 99.0f;
        float sinceClimb = 99.0f;
        float sinceFireKill = 99.0f;
        int fireKillStreak = 0;
        bool waveDamageTaken = false;
        int blackoutKills = 0;

        // Feature groups (fields in core/field_new.h, core/ks_*.h)
        FieldExtraPlayerInternal fieldExtra;
        KsAirstrikePlayerInternal ksAirstrike;
        KsTurretPlayerInternal ksTurret;
        KsJuggernautPlayerInternal ksJuggernaut;

        // Ping, downed pistol & loan weapons
        float pingCooldown = 0.0f;
        float doubleGTimer = 0.0f;
        int weaponBeforeDown = 0;
        bool downedBackupPistolActive = false;
        bool downedAkimboDisabled = false;
        Build downedSingleBuild;
        WeaponValues savedSecondaryWeapon;
        WeaponState savedSecondaryState;
        bool loanWeaponActive = false;
        int rentalWeaponSlot = 0;
        WeaponValues savedLoanWeapon;
        WeaponState savedLoanState;
        WeaponClass savedLoanKind = WeaponClass::AssaultRifle;
        int savedLoanReloadCounter = 0;
        WeaponClass loanWeaponKind = WeaponClass::AssaultRifle;
        std::uint32_t loanWeaponSeed = 0;
        Build loanWeaponBuild;
        float loanWeaponEmptyTimer = 0.0f;
        int loanWeaponWave = 0;
        bool ePlateLock = false;
        float sprintShotBuffer = 0.0f;
        float sprintShotBufferLeft = 0.0f;
        bool breathWant = false;
        bool knifeAltHand = false;
        float flameZoneCooldown = 0.0f;

        // v3.0 Overdrive M3 (Toxic Fog, Bloodlust, One-Shot Fiesta, Weapon Roulette)
        float toxicFogAccum = 0.0f;
        float bloodlustSpeedRem = 0.0f;
        float oneShotGraceRem = 0.0f;
        bool rouletteActive = false;
        int rouletteSlot = 0;
        WeaponValues savedRouletteWeapon;
        WeaponState savedRouletteState;
        WeaponClass savedRouletteKind = WeaponClass::AssaultRifle;
        int savedRouletteReloadCounter = 0;
        WeaponClass rouletteWeaponKind = WeaponClass::AssaultRifle;
        Build rouletteWeaponBuild;
        std::uint32_t rouletteWeaponSeed = 0;
        float rouletteTimer = 0.0f;
        int rouletteKills = 0;
        bool rouletteSwapPending = false;

        // v3.0 Overdrive M4 (Run-Upgrades runtime timers)
        int endlessRushStacks = 0;
        float endlessRushRem = 0.0f;
        bool endlessRushRefillPending = false;
        float fireTrailCooldown = 0.0f;
        float emergencyNukeCooldown = 0.0f;
        float kamikazeReloadCooldown = 0.0f;
        int chainLightningArcsTick = 0;

        // v3.0 Overdrive M5 (Mystery Crate temporary weapons)
        bool tempWepSaved = false;
        int tempWepSlot = 0;
        WeaponValues savedTempWeapon;
        WeaponState savedTempState;
        WeaponClass savedTempKind = WeaponClass::AssaultRifle;
        int savedTempReloadCounter = 0;
        float forbiddenMinigunSpin = 0.0f;
        bool forbiddenMinigunSpinning = false;
        float forbiddenMinigunSoundCooldown = 0.0f;
        float forbiddenMinigunShotTimer = 0.0f;
        int forbiddenMinigunShotCounter = 0;

        // v3.0 Overdrive M6 (30s Duels, VEX Mode, Kill Tax, Dictator Choice)
        bool vexArmorApplied = false;
        float savedVexArmorMax = 0.0f;
        float vexCannonShotTimer = 0.0f;
        int vexCannonShotCounter = 0;
        std::uint8_t killTaxWavesRem = 0;
        bool dictatorPromptQueued = false;
        int upgradePromptsQueued = 0;
        float clownSurvivorRem = 0.0f;

        // Per-player damage ledger & death summary (excluded from GameState & checksum)
        std::vector<DamageLogEntry> recentDamageHits;
        std::vector<DamageSourceTotal> waveDamageBySource;
        DeathDamageSummary lastDeathReport;
    };

    // Co-op: complete state of a player slot (0..9).
    struct PlayerSlot {
        bool occupied = false;
        std::string name;
        Loadout loadout;
        std::array<WeaponValues, MAX_WEAPON_SLOTS> weapons{};
        PerkEffect perk;
        WeaponValues weapon;
        PlayerState player;
        WeaponState weaponState;
        WeaponState stowedWeapon;
        std::array<WeaponState, MAX_WEAPON_SLOTS> weaponSlots{};
        int weaponCount = 2;
        int activeWeapon = 0;
        ViewState view;
        HudState hud;
        int shots = 0, hits = 0, revives = 0;
        int pingMs = 0;
        float stepPhase = 0.0f;

        PlayerInternal internal;

        // Hardcore friendly fire
        bool downedByFriendlyFire = false;
        float ffWarnCooldown = 0.0f;
        float enemyShotBlipTimer = 0.0f;
        float enemyShotBlipYaw = 0.0f;
    };

    // Co-op: historical snapshot of enemy & teammate positions for lag compensation.
    struct EnemyHistoryEntry {
        std::uint32_t tick = 0;
        std::vector<Figure> figures;
        std::vector<bool> alive;
        std::vector<float> shieldOpen;
        std::array<Figure, MAX_COOP_PLAYERS> playerFigures{};
        std::array<bool, MAX_COOP_PLAYERS> playerTargetable{};
    };

    // --- game.cpp ---
    void movePlayer(const Input& e);
    bool tryClimb(const Input& e);
    void handleWeapon(const Input& e);
    void handleInspect(const Input& e);
    void switchWeapon(const Input& e);
    void handleSway(const Input& e, bool actionable, bool bipodDeployed);
    void stepRecoilRecovery(float recoveryRate, float followSpeed, bool recovering, bool clearSway);
    void knockHelmetOff(std::size_t id, Vec3 pos, Vec3 dir);
    void swapWeapon(int target);
    void syncWeaponState();
    WeaponState fullWeapon(int slot) const;
    void computeWeapons();
    void fire(float offset, bool leftHand = false);
    void fireFlamethrower(Vec3 start, Vec3 dir, float offset);
    void fireUnderbarrel(float offset);
    void refillWeapon();
    int underbarrelMag() const;
    Vec3 traceBullet(Vec3 start, Vec3 dir, const BulletValues& bullet, float offset);
    int findBlock(Vec3 start, Vec3 dir, float distance, float* entry, float* exit) const;
    void hitSoldier(std::size_t id, int part, float distance, Vec3 dir, const BulletValues& bullet, float factor);
    void damageSoldier(std::size_t id, float damage, int part, Vec3 pos, Vec3 impulse, HitKind kind,
                       bool armor = false);
    void showHit(std::size_t id, int part, Vec3 pos, Vec3 impulse, bool armor, bool head, bool kill = false);
    void evaluateKill(std::size_t id, bool head, HitKind kind);
    void awardMedal(Medal medal);
    void awardStreak(int kills);
    void moveSoldiers();
    void soldierShoots(std::size_t id, float offset);
    void placeSoldier(std::size_t id, bool initial);
    void leaveCorpse(std::size_t id);
    void updateCorpses();
    void updateView(const Input& e);
    void updateHud();
    void restart();
    void emit(EventKind kind, Vec3 pos, float strength = 1.0f, float delay = 0.0f);
    void emitImpact(EventKind kind, Vec3 pos, Vec3 normal, Vec3 dir, float strength, float delay);
    Vec3 eye() const;
    bool actionable() const;

    // --- game_equipment.cpp ---
    void handleEquipment(const Input& e);
    void throwGrenade(int kind, float cooked);
    void moveGrenades();
    void moveRocket(Grenade& g, bool& detonate);
    void moveMolotov(Grenade& g, const HandGrenadeValues& h, bool& detonate);
    void moveC4(Grenade& g, const HandGrenadeValues& h, bool& removeWithoutDetonation);
    void moveShuriken(Grenade& g, bool& removeWithoutDetonation);
    void moveThrowingKnife(Grenade& g, bool& removeWithoutDetonation);
    void moveBolt(Grenade& g, bool& detonate);
    void boltHitsSoldier(Grenade& g, int bestSoldier, int bestPart, Vec3 hitPos, Vec3 dir);
    void moveLauncherGrenade(Grenade& g, const GrenadeLauncherValues& gl, bool& detonate);
    void moveHandGrenade(Grenade& g, const HandGrenadeValues& h, bool& detonate);
    void detonateGrenade(const Grenade& g);
    void detonatePlayerEmpGrenade(Vec3 pos, int ownerSlot);
    void detonateCryoGrenade(Vec3 pos, int ownerSlot);
    void spawnStuckThrowingKnife(Vec3 pos, float yaw, float pitch, int ownerSlot);
    void explode(Vec3 pos, float radius, float damage, float selfDamageFactor, bool spareEnemies = false,
                 float burnDamage = 0.0f, float burnDuration = 0.0f, float damageArmored = 1.0f,
                 float damageUnarmored = 1.0f, bool directHit = false);
    void flashbang(Vec3 pos);
    void checkKnifeSlash();
    void moveBarrels();
    void damageBarrel(std::size_t id, float damage);
    void placeBarrels();
    float rayHitsBarrel(Vec3 start, Vec3 dir, float maxDist, int* id) const;
    void moveLoot();
    void dropLoot(std::size_t id);
    void moveHelmets();
    void moveSmoke();
    bool smokeBetween(Vec3 a, Vec3 b) const;

    struct PenetrationInfo {
        bool throughWall = false;
        Vec3 entryPos;
        Vec3 entryNormal;
        Vec3 exitPos;
        float thickness = 0.0f;
    };

    // --- game_enemies.cpp ---
    void computeCovers();
    void computeSniperPoints();
    void tickEnemyStatus(std::size_t id);
    bool checkEnemyFlashlightFrom(Vec3 playerEye, Vec3 viewDir, Vec3 enemyHead) const;
    void updateEnemyFlashlight(std::size_t id, bool illuminated);
    bool stepEnemySightAndCombat(std::size_t id, bool sees, float dist, int coopTargetSlot);
    void moveEnemies();
    void thinkEnemy(std::size_t id);
    void moveEnemyFigure(std::size_t id);
    bool enemySeesPlayer(std::size_t id, float* dist) const;
    void hearSounds();
    void sound(Vec3 pos, float range, bool gunshot);
    int chooseCover(std::size_t id);
    void enemyShoots(std::size_t id, float offset);
    bool enemyThrowsGrenade(std::size_t id);
    void enemyCombat(std::size_t id, float dist);
    void setMoveTarget(std::size_t id, Vec3 target, bool urgent);
    bool inSpawn(Vec3 pos) const;
    std::optional<Vec3> scatterOnMap(bool avoidBuildings = false, const Navigation* targetNav = nullptr);
    Navigation& navFor(EnemyType type);
    const Navigation& navFor(EnemyType type) const;
    Navigation& navForSoldier(std::size_t id);
    const Navigation& navForSoldier(std::size_t id) const;
    void stopEnemy(std::size_t id);
    void resolveJam(std::size_t id, float dist);
    Vec3 enemyEye(std::size_t id) const;
    bool lineOfSightClear(Vec3 from, Vec3 to) const;
    void startCombat(std::size_t id, bool seen);

    // --- game_enemies_specialists.cpp ---
    void thinkJuggernaut(std::size_t id);
    void thinkInfiltrator(std::size_t id);
    void thinkGrenadier(std::size_t id);
    void thinkSniper(std::size_t id);
    void thinkBomber(std::size_t id);
    void thinkShield(std::size_t id);
    void fightJuggernaut(std::size_t id, float dist);
    void fightInfiltrator(std::size_t id, float dist);
    bool infiltratorThrowsSmoke(std::size_t id);
    void fightGrenadier(std::size_t id);
    void fightSniper(std::size_t id, float dist);
    void fightBomber(std::size_t id, float dist);
    void fightShield(std::size_t id, float dist);
    void detonateBomber(std::size_t id);
    void findSniperVantage(std::size_t id, Vec3 around, bool forceSwitch = false);
    void sniperLooksAtSpot(std::size_t id);
    void followSniperPath(std::size_t id);
    bool inBuilding(Vec3 pos) const;
    bool inBuildingWithMargin(Vec3 pos, float margin) const;
    bool sniperSpotValid(Vec3 spot, Vec3 around) const;
    int sniperSightScore(Vec3 spot, Vec3 around) const;
    bool sniperVantageOccupied(std::size_t id, Vec3 spot) const;
    float sniperVantageScore(std::size_t id, Vec3 spot, Vec3 around, float pathLen, int* scoreOut = nullptr) const;
    bool sniperPenetrationClear(Vec3 from, Vec3 to, PenetrationInfo* info = nullptr) const;
    bool sniperPathAllowed(const std::vector<Vec3>& path, bool fromBuilding, float minPlayerDist, float* lenOut) const;
    void moveToContact(std::size_t id, Vec3 pos, bool urgent);
    bool enemyFiresGrenade(std::size_t id, Vec3 targetPos);
    bool turnEnemyToward(std::size_t id, Vec3 target, float degPerSec);
    bool backAway(std::size_t id, float dist);
    float enemySightRange(EnemyType type) const;
    bool enemyBlinded(std::size_t id) const;

    // --- game_bosses.cpp ---
    struct SentryInternal {
        float shotTimer = 0.0f;
        float lockTimer = 0.0f;
        int lastTarget = -1;
        bool targetAnnounced = false;
    };
    void thinkPyromaniac(std::size_t id);
    void fightPyromaniac(std::size_t id, float dist);
    void hitPyroTank(std::size_t id, float damage, Vec3 pos, Vec3 dir);
    void detonatePyroTank(std::size_t id, Vec3 pos);
    bool pyromaniacThrowsFireGrenade(std::size_t id, Vec3 targetPos);
    void spawnFireZoneWithValues(Vec3 pos, std::int8_t owner, float radius, float duration, float damagePerSec,
                                 bool noSelfDamage = false);

    void thinkPhantom(std::size_t id);
    void fightPhantom(std::size_t id, float dist);
    void thinkK9(std::size_t id);
    void fightK9(std::size_t id, float dist);
    bool phantomThrowsShuriken(std::size_t id);
    bool phantomThrowsShurikenAt(std::size_t id, Vec3 target);
    bool triggerPhantomTeleportCounter(std::size_t id, int shooterSlot);
    std::optional<Vec3> findPhantomTeleportPoint(Vec3 shooterPos, float shooterYaw) const;

    void thinkEngineer(std::size_t id);
    void fightEngineer(std::size_t id, float dist);
    void hitEngineerDrone(std::size_t id, float damage, Vec3 pos, Vec3 dir);
    void detonateEngineerDrone(std::size_t id, Vec3 pos, int destroyerSlot);
    bool engineerPlacesSentry(std::size_t id);
    bool engineerThrowsEmp(std::size_t id, Vec3 targetPos);
    void detonateEmpGrenade(Vec3 pos);

    void moveSentries();
    void updateSentryAggroStatus();
    float rayHitsSentry(Vec3 start, Vec3 dir, float maxDist, int* id) const;
    void damageSentry(std::size_t id, float damage, Vec3 pos, Vec3 dir);
    void removeAllSentries();

    // --- Phase 2: Commander VEX (game_vex.cpp) ---
    struct VexInternal {
        float attackWait = 0.0f;
        float landingTimer = 0.0f;
        Vec3 landingGroundPos{};
        float laserCd = 0.0f;
        float laserChargeRem = 0.0f;
        float mortarCd = 0.0f;
        float flareCd = 0.0f;
        float flareRem = 0.0f;
        float rocketCd = 0.0f;
        float rocketChargeRem = 0.0f;
        float overloadCd = 0.0f;
        float blackoutCd = 0.0f;
        float napalmCd = 0.0f;
        float jumpCd = 0.0f;
        float jumpTimer = 0.0f;
        Vec3 jumpStart{};
        Vec3 jumpTarget{};
        bool phase2Switched = false;
        bool phase3Switched = false;
        bool bodyguardP1Called = false;
        float bodyguardP1DelayRem = 0.0f; // co-op: delay after landing before Phase 1 bodyguard spawns
        bool bodyguardP2Called = false;
        bool bodyguardP3Called = false;
        float moduleRocketHp = 0.0f;
        float moduleLeftHp = 0.0f;
        float moduleRightHp = 0.0f;
        float moduleArmorHp = 0.0f;
        int coopPlayers = 1;
        int mortarOffset = 0;
        int lastAbilityTarget = -1; // co-op: last player slot targeted by split ability (laser/napalm/jump)
    };
    void resetVexState();
    void adaptVexToPlayerCount();
    void initVexState(int soldierIdx, int phase, bool landedImmediately);
    std::uint8_t vexModuleMaskFor(std::size_t id) const;
    void hitVexModule(std::size_t id, int part, float damage, Vec3 pos, Vec3 dir);
    bool processVexShieldHit(std::size_t id, float& damage, Vec3 pos);
    void processVexDeath(std::size_t id);
    void thinkVex(std::size_t id);
    void moveVex(std::size_t id);
    void updateVexWorld();
    void applyVexShockwave(Vec3 pos, float radius, float damage, float pushStrength, bool pushAll = false);
    void triggerVexPhase2Transition(std::size_t id);
    void triggerVexPhase3Transition(std::size_t id);
    void callVexReinforcements(Vec3 focusPos, int count, bool withBodyguard, int forcedPhase = 0);
    int chooseVexTargetPlayer(std::size_t id) const;
    int chooseVexAbilityTarget(std::size_t id, int primarySlot) const;
    float vexMoveSpeedForPhase(std::uint8_t phase) const;
    Vec3 vexTargetPosFor(std::size_t id) const;
    bool vexBodyCollides(Vec3 groundPos, float radius, float height, float minBlockHeight = 0.0f) const;
    bool vexJumpPathClear(Vec3 start, Vec3 target) const;

    // --- game_waves.cpp ---
    void prepareWaves();
    void manageWaves();
    void handleWaveRisk(const Input& e, int playerSlot);
    void updateWaveRiskThreshold();
    float waveRiskXpBonus() const;
    void startWaveInternal(int number);
    void refillAfterWave();
    void equip();
    bool spawnEnemyInWave(EnemyType type);
    bool spawnEnemyAtGate(EnemyType type, bool mini);
    int occupySlot(EnemyType type, Vec3 pos, float dir);
    void clearEnemies();
    int maxSimultaneousEnemies() const;

    // --- game_coop.cpp ---
    void loadPlayerContext(int slot);
    void loadPlayerView(int slot);
    void savePlayerContext(int slot);
    bool isPlayerTargetable(int slot) const;
    bool isFriendlyFireActive() const;
    Figure teammateFigure(int slot) const;
    float rayHitsTeammate(Vec3 start, Vec3 dir, float maxDist, int ignoreSlot,
                          int* targetSlot, int* targetPart) const;
    void damageTeammateFriendlyFire(int targetSlot, float damage, Vec3 fromPos, Vec3 hitPos,
                                    bool head = false, bool emitWarning = true);
    int chooseEnemyTargetCoop(std::size_t id) const;
    void moveEnemiesCoop();
    void updateCoopStatus(const std::array<Input, MAX_COOP_PLAYERS>& inputs);
    void saveEnemyHistory();
    bool applyLagCompensation(std::uint32_t targetTick, std::vector<Figure>& backup, std::uint8_t targetTickFrac = 0,
                                std::vector<float>* shieldBackup = nullptr);
    void restoreEnemies(const std::vector<Figure>& backup,
                        const std::vector<float>* shieldBackup = nullptr);
    Vec3 coopSpawnPoint(int slot) const;
    Vec3 coopSafeSpawnPoint(int slot) const;

    // --- game_field.cpp ---
    void handleFieldEquipment(const Input& e);
    void handleStim(const Input& e);
    void moveFireZones();
    void moveWorldObjects();
    void rechargeFieldBySeconds(float seconds);
    bool tryInteractE(const Input& e);
    void updateInteractHint();
    void detonateAllC4(int playerSlot);
    void spawnFireZone(Vec3 pos, std::int8_t owner);

    // --- game_events.cpp ---
    void chooseSpecialWavePreview(int nextWave);
    void applySpecialWave(int number);
    float specialWaveXpBonus() const;
    void updateMiniObjective();
    void checkHvtKill(std::size_t id);
    void spawnRareLoot(Vec3 pos, bool guaranteed);
    bool pickUpLootItem(std::size_t index);
    void updatePlayerBuffs();
    void recordKillstreakKill();
    void resetKillstreak();
    void handleKillstreaks(const Input& e);
    void updateMortarTarget();
    void moveMortar();

    // --- Feature group hooks ---
    friend struct FieldNewLogic;
    friend struct KsAirstrikeLogic;
    friend struct KsTurretLogic;
    friend struct KsJuggernautLogic;
    friend struct KsK9Logic;

    bool activateNewKillstreak(KillstreakKind kind, int slot);

    // --- Group "field": core/game_field_new.cpp ---
    bool fieldNewActivate(FieldUpgradeKind kind);
    void fieldNewPlayerTick();
    void fieldNewWorldTick();
    void fieldNewBullet(BulletValues& b);
    bool fieldNewBeforeDownOrDeath();
    float fieldNewReviveDurationFactor(int helper, int victim) const;
    bool fieldNewDamageShield() const;
    bool fieldNewLoadingSpecial() const;
    void fieldNewCompleteSpecialMag();
    void fieldNewClientPrediction(const Input& e);

    // --- Group "airstrike": core/game_ks_airstrike.cpp ---
    bool ksAirstrikeActivate(KillstreakKind kind, int slot);
    bool ksAirstrikeAiming(const Input& e);
    void ksAirstrikeWorldTick();
    float ksJamPulseHitFactor(std::size_t enemy) const;
    float ksJamPulseSpeedFactor(std::size_t enemy) const;
    void ksAirstrikeClientPrediction(const Input& e);

    // --- Group "turret": core/game_ks_turret.cpp ---
    bool ksTurretActivate(KillstreakKind kind, int slot);
    bool ksTurretAiming(const Input& e);
    void ksTurretWorldTick();
    bool ksTurretEnemyShot(std::size_t enemy, float offset);
    bool ksTurretEnemyStep(std::size_t enemy, bool seesPlayer, float playerDist);
    void ksTurretDamageSentry(std::size_t sentryIndex, float damage, Vec3 hitPos, Vec3 hitDir, float offset = 0.0f,
                              bool emitHitEffects = true);
    void ksTurretDamageSentriesInExplosion(Vec3 pos, float radius, float damage);
    void ksTurretEmpSentries(Vec3 pos, float radius, float damage);
    bool ksTurretCheckShurikenHit(Vec3 start, Vec3 dir, float maxDist, float damage);
    void ksTurretClientPrediction(const Input& e);

    // --- Group "juggernaut": core/game_ks_juggernaut.cpp ---
    bool ksJuggernautActivate(KillstreakKind kind, int slot);
    void ksJuggernautPlayerTick();
    bool ksJuggernautWeapon(const Input& e);
    float ksJuggernautDamage(float damage);
    float ksJuggernautSpeedFactor() const;
    bool ksJuggernautClientPrediction(const Input& e);

    // --- Group "k9": core/game_ks_k9.cpp ---
    bool ksK9Activate(KillstreakKind kind, int slot);
    void ksK9WorldTick();
    bool ksK9EnemyStep(std::size_t enemy, bool seesPlayer, float playerDist);
    void ksK9DamageInExplosion(Vec3 pos, float radius, float damage);
    void ksK9SyncPermanentPack(int ownerSlot, bool respawnOnlyMissing);

    // --- v4.0 Operation Fortress: core/game_fortress.cpp & core/game_fortress_defense.cpp ---
    struct FortressPadInternal {
        float fireTimer = 0.0f;
        float empRem = 0.0f;
        float fireFxRem = 0.0f;
        float hitFlashRem = 0.0f;
        float recentlyFiredRem = 0.0f;
        float underAttackAlertCd = 0.0f;
        float specialTimer = 0.0f;
        int lockedTarget = -1;
        float focusTime = 0.0f;
        int investedCash = 0;
        int burstParity = 0;
    };
    struct FortressFirePool {
        Vec3 pos{};
        float radius = 3.5f;
        float remaining = 5.0f;
        float damagePerSec = 45.0f;
        std::uint8_t padId = 0;
        StructureKind kind = StructureKind::InfernoThrower;
        std::int8_t owner = 0;
    };
    struct FortressProjectile {
        enum class Kind : std::uint8_t {
            HowitzerShell = 0,
            ClusterBomblet = 1,
            ThermobaricShell = 2,
            MlrsRocket = 3,
            SwarmMicroRocket = 4,
            BunkerBusterMissile = 5,
        };
        Kind kind = Kind::HowitzerShell;
        Vec3 pos{};
        Vec3 vel{};
        Vec3 targetPos{};
        int targetEnemy = -1;
        float damage = 0.0f;
        float splashRadius = 0.0f;
        float special = 0.0f;
        float age = 0.0f;
        float maxAge = 6.0f;
        std::uint8_t padId = 0;
        StructureKind sourceKind = StructureKind::SiegeHowitzer;
        Tier3Branch branch = Tier3Branch::None;
        std::int8_t owner = 0;
    };
    struct FortressAutoMine {
        Vec3 pos{};
        float yaw = 0.0f;
        float damage = 0.0f;
        float splashRadius = 4.0f;
        float remaining = 25.0f;
        std::uint8_t padId = 0;
        std::int8_t owner = 0;
    };

    void initFortressSectors();
    void unlockFortressSector(int sectorId, int actorSlot);
    void grantFortressSectorTokensForWave(int waveNumber);
    void autoUnlockFortressSectorsForWave(int waveNumber);
    bool contributeFortressSector(int playerSlot, int sectorId);
    int findNearbyClosedSectorGate() const;
    int fortressWaveEnemyCount(int waveNumber) const;
    void planFortressNextWave(int nextWave);
    void activateFortressWavePlan(int waveNumber);
    void triggerFortressWave20Victory();
    void resolveFortressVictoryChoice(bool claimVictory);
    Vec3 fortressBasePos(int baseId) const;
    bool isFortressBaseActive(int baseId) const;
    void handleFortressInput(const Input& in, int playerSlot);
    void updateFortressWorldTick();
    void applyOverclockToWeapons();
    void spawnLoadoutDropCrate(int ownerSlot);
    void penalizeBleedoutCashLoss(int playerSlot);
    void activateShopKillstreak(int ownerSlot, KillstreakKind kind);
    void onFortressWaveBreakStarted();
    void onFortressWaveCombatStarted();
    int fortressReadyThreshold() const;
    float fortressCashBonusFactor(const PerkEffect& pk, const Loadout& lo) const;
    float fortressShopStreakCostFactor(const PerkEffect& pk, const Loadout& lo) const;
    float fortressK9HpFactor(const PerkEffect& pk, const Loadout& lo) const;
    float fortressK9DamageFactor(const PerkEffect& pk, const Loadout& lo) const;
    float fortressK9SpeedFactor(const PerkEffect& pk, const Loadout& lo) const;
    float fortressStructureHpFactor(const PerkEffect& pk, const Loadout& lo) const;
    float fortressRepairCostFactor(const PerkEffect& pk, const Loadout& lo) const;
    const PadDef* findFortressPadDef(int padId) const;
    bool isFortressPadUnlocked(int padId) const;
    int findNearbyUnlockedFortressPad(Vec3 pos) const;
    void clearFortressBarricadeBox(int padId);
    void syncFortressBarricadeBox(int padId);
    void resetFortressDefenseState();
    bool handleFortressPadBuild(int playerSlot, int padId, StructureKind kind);
    bool handleFortressPadUpgrade(int playerSlot, int padId, Tier3Branch branch);
    bool handleFortressPadRepair(int playerSlot, int padId);
    bool handleFortressPadSell(int playerSlot, int padId);
    bool handleFortressPadSetPriority(int playerSlot, int padId, TargetPriority priority);
    void updateFortressDefenseTick();
    void updateFortressFirePools();
    void updateFortressProjectiles();
    void updateFortressAutoMines();
    void detonateFortressExplosion(int padId, StructureKind kind, Tier3Branch branch, int ownerSlot, Vec3 pos,
                                   float radius, float damage, bool armorPiercing, bool spawnFirePool,
                                   float firePoolRadius, float firePoolDur, float firePoolDps, int clusterCount);
    bool fortressDamageEnemy(int padId, StructureKind kind, int ownerSlot, std::size_t enemyId, float damage, int part,
                             Vec3 hitPos, Vec3 impulse, HitKind hitKind, bool armorPiercing = false,
                             bool ignoreShield = false, bool headshot = false);
    int selectFortressTarget(int padId, Vec3 muzzle, float range, TargetPriority prio, bool requireLos,
                             bool airburstLos = false) const;
    void emitFortressTurretFire(int padId, Vec3 muzzle, Vec3 dir, Vec3 targetPos, float strength = 1.0f);

    // --- game_ping.cpp ---
    void pushPlayerDownedFeed(int victimSlot, bool lethalDeath, const PlayerDamageContext& ctx);
    void handlePing(const Input& e);
    void movePings();
    void activateDownedPistol();
    void endDownedPistol();
    bool isDownedActionable() const;

    // --- game_pvp.cpp ---
    bool canPlayerHitOtherPlayers() const { return isFriendlyFireActive() || pvpActive_; }
    void startPvpRound(int roundNum);
    void finishPvpRound(int winnerSlot, PvpRoundReason reason);
    void updatePvpTick();
    void updatePvpFireZones();
    float computePvpBulletDamage(const BulletValues& k, int part, float dist, float wallFactor) const;
    void damagePvpOpponent(int targetSlot, float damage, Vec3 fromPos, Vec3 hitPos, int part, HitKind hitKind,
                           bool throughWall = false);
    void notifyPvpUnsuppressedShot(int shooterSlot, Vec3 shotPos);
    void checkPvpRoundElimination();

    Map map_;
    std::shared_ptr<const Values> values_;
    Loadout loadout_;
    std::array<WeaponValues, MAX_WEAPON_SLOTS> weapons_;
    PerkEffect perk_;
    WeaponValues weapon_;
    Physics physics_;
    Random rng_;
    GameState s_;
    std::vector<SoldierInternal> soldiers_;
    std::vector<Event> events_;
    std::vector<ProgressEvent> progress_;
    DamageSource source_;
    PlayerDamageContext playerDamage_;

    // Active player (loaded/saved from slots_[i].internal during co-op context switch)
    PlayerInternal p_;
    bool invulnerable_ = false;
    bool baseInvulnerable_ = false;
    bool enemiesStandStill_ = false;
    bool damageNumbersOn_ = false;
    std::vector<int> barrelBodies_;

    // Enemies and waves
    Navigation nav_;
    Navigation navVex_; // Separate large navmesh for Commander VEX (keeps wall clearance & avoids buildings)
    std::vector<Cover> covers_;
    std::vector<Vec3> sniperVantages_;
    std::vector<Sound> sounds_;
    std::vector<EnemyType> queue_;
    float spawnTimer_ = 0.0f;
    float withoutContact_ = 0.0f;
    float enemyGrenadeTimer_ = 0.0f;
    bool wavesPaused_ = false;

    // Transient hit flags (valid only during a single shot / slash / explosion)
    bool bulletThroughWall_ = false;
    bool slashSilent_ = false;
    bool explosionDirect_ = false;
    bool hitWasFull_ = false;
    bool shotUnderbarrel_ = false;
    bool shotLeftHand_ = false;
    bool downedFiring_ = false;

    // --- Co-op & PvP ---
    bool coopActive_ = false;
    bool pvpActive_ = false;
    std::uint64_t pvpSeed_ = 1;
    bool endRoundManually_ = false;
    bool noCorpsePhysics_ = false;
    int activePlayer_ = 0;
    std::uint32_t coopTick_ = 0;
    std::array<PlayerSlot, MAX_COOP_PLAYERS> slots_{};
    static constexpr std::size_t LAG_HISTORY_SIZE = 64; // ~1.06 s at 60 Hz
    std::array<EnemyHistoryEntry, LAG_HISTORY_SIZE> enemyHistory_{};
    bool lagTeammatesActive_ = false;
    std::array<Figure, MAX_COOP_PLAYERS> lagTeammateFigures_{};
    std::array<bool, MAX_COOP_PLAYERS> lagTeammateTargetable_{};

    // --- Wave events & feature groups (once per game) ---
    float objectiveWaitTimer_ = 0.0f;
    bool objectiveStartedForWave_ = false;
    SpecialWave lastSpecialWave_ = SpecialWave::None;
    FieldExtraWorldInternal fieldNewWorld_;
    KsAirstrikeWorldInternal ksAirstrikeWorld_;
    KsTurretWorldInternal ksTurretWorld_;
    KsK9WorldInternal ksK9World_;
    // --- Boss Phase 1: Sentry internals & stable IDs ---
    std::vector<SentryInternal> sentryInternal_;
    std::uint16_t nextSentryId_ = 1;
    // --- Phase 2: Commander VEX internals ---
    int spawnVexForBossWave(int number, Vec3 pos);
    VexInternal vexInternal_{};
    bool vexBypassShield_ = false;
    bool bossFinalePending_ = false;
    bool bossAnnouncementActive_ = false;
    float bossAnnouncementRem_ = 0.0f;
    Vec3 bossLandingPos_{};

    // --- v3.0 Overdrive & Evacuation internals (game_overdrive.cpp) ---
    bool isOverdriveSoloRules() const { return !coopActive_ || coopPlayerCount() <= 1; }
    static void resetPlayerOverdriveInternal(PlayerInternal& pi);
    static WeaponValues buildOverdriveTempWeaponValues(const Values& values, const PerkEffect& perk,
                                                       OverdriveTempWeapon kind);
    Vec3 computeEvacZonePos() const;
    void startOverdriveVote();
    void handleOverdriveInput(const Input& in, int playerSlot);
    void tickOverdriveVote();
    void resolveOverdriveVote();
    void startEvacuation();
    void updateOverdriveEvac();
    void startOverdriveWave(int waveNumber);
    void endOverdriveWave(bool advanceWave = true);
    void updateOverdrivePlayerTick();
    void updateOverdriveWorldTick();
    void startMidWaveEvent(MidWaveEvent ev, EnemyType forcedMiniType = EnemyType::Soldier);
    void endMidWaveEvent();
    void applyWeaponRouletteSwap(bool initial = false);
    void restoreWeaponRoulette();
    void restoreAllWeaponRoulettes();
    void applyOneShotFiestaToPlayers();
    void refreshAllEnemySpeeds();
    float overdriveEnemySpeedFactor(const SoldierState& g) const;
    int occupyMiniSlot(EnemyType type, Vec3 pos, float facing);
    bool spawnMiniEnemyInWave(EnemyType type);
    void triggerChainReactionExplosion(Vec3 pos, std::size_t victimId);
    float evacSpawnTimer_ = 0.0f;
    float artilleryTimer_ = 0.0f;
    float midWaveScheduleTimer_ = -1.0f;
    int midWaveEventsRemaining_ = 0;
    MidWaveEvent lastMidWaveEvent_ = MidWaveEvent::None;
    std::vector<EnemyType> miniQueue_;
    float miniSpawnTimer_ = 0.0f;
    int chainReactionDepth_ = 0;
    float toxicFogGraceRem_ = 0.0f;
    float delayedUpgradeDraftTimer_ = 0.0f;
    bool environmentalDamage_ = false;

    // --- v3.0 Overdrive M4: Run-Upgrades (game_upgrades.cpp) ---
    int upgradeTier(RunUpgrade u) const;
    bool shouldOfferUpgradeAfterWave(int wave) const;
    bool offerRunUpgradeDraftForActivePlayer(int playerSlot);
    void offerRunUpgradeDraftToAll();
    void applyRunUpgradeChoice(int playerSlot, int optionIdx);
    void tickRunUpgradePrompt(int playerSlot);
    bool anyPlayerHasUpgradePrompt() const;
    void penalizeBleedoutUpgradeLoss(int playerSlot);
    void flushEndlessRushRefill();
    void triggerChainLightning(std::size_t sourceId, Vec3 hitPos, int tier);
    void triggerEmergencyNuke(int tier);
    void triggerKamikazeReload(int tier);
    void triggerFocusFireExplosion(Vec3 pos, int tier);
    void triggerMedicNova(int helperSlot, int victimSlot, Vec3 pos, int tier);
    void spawnClusterMiniGrenades(const Grenade& parent, int count);
    int focusFireTierForEnemy(std::size_t id) const;
    bool anyTeammateDowned(int excludeSlot) const;
    int chainLightningDepth_ = 0;
    int focusFireDepth_ = 0;

    // --- v3.0 Overdrive M5: Mystery Crate ("Trick or Treat") (game_mystery.cpp) ---
    Vec3 chooseMysteryCratePos();
    void spawnMysteryCrate(Vec3 pos);
    bool openMysteryCrate(int openerSlot);
    MysteryOutcome rollMysteryOutcome();
    void applyMysteryOutcome(int openerSlot, MysteryOutcome outcome);
    void updateMysteryCrateWorldTick();
    void equipOverdriveTempWeapon(OverdriveTempWeapon kind, float durationSec);
    void restoreOverdriveTempWeapon();
    void restoreAllOverdriveTempWeapons(bool keepVexCannon = false);
    bool handleOverdriveTempWeapon(const Input& e);
    bool handleOverdriveTempWeaponClientPrediction(const Input& e);
    int activeAggroMagnetSlot() const;
    void triggerHonorAirstrike(int callerSlot);
    int nextCrateWave_ = 0;
    bool crateScheduledForWave_ = false;
    float crateSpawnTimer_ = -1.0f;
    int crateRouletteTickIdx_ = 0;
    int crateForcedGroup_ = 0; // 0 = normal, 1 = Treat, 2 = Trick
    MysteryOutcome crateForcedOutcome_ = MysteryOutcome::None;

    // --- v3.0 Overdrive M6: 30s Duels / Solo Target Challenges (game_duels.cpp) ---
    void startDuel(DuelKind forcedKind = DuelKind::None, DuelReward forcedReward = DuelReward::None);
    void updateDuelWorldTick();
    void finishDuel();
    void refreshDuelTop3(bool emitLeadChange);
    void recordDuelKill(int killerSlot, HitKind hitKind, bool head);
    void onDuelPlayerDamaged(int playerSlot);
    void grantDuelReward(int winnerSlot, DuelReward reward);
    bool offerDictatorPromptForActivePlayer(int playerSlot);
    void applyDictatorChoice(int playerSlot, int optionIdx);
    void tickDictatorPrompt(int playerSlot);
    void detonateTacticalNuke(int callerSlot);
    bool tryOverdriveFreeSelfRevive();
    void penalizeBleedoutCrownLoss(int playerSlot);
    void applyKillTaxOnTeammateKill(int killerSlot);
    bool handleVexCannon(const Input& e);
    bool handleVexCannonClientPrediction(const Input& e);
    bool duelScheduledForWave_ = false;
    float duelScheduleTimer_ = -1.0f;
    DuelKind lastDuelKind_ = DuelKind::None;
    DuelReward lastDuelReward_ = DuelReward::None;
    std::array<std::uint16_t, MAX_COOP_PLAYERS> duelScores_{};
    std::array<std::uint64_t, MAX_COOP_PLAYERS> duelScoreTick_{};
    std::uint64_t duelSeqCounter_ = 0;
    int duelLastLeader_ = -1;
    int duelLastFinalSec_ = 6;
    std::uint64_t simTick_ = 0;
    std::uint32_t deathReportSeq_ = 0;
    void recordPlayerDamageLog(const PlayerDamageContext& ctx, float rawDmg, float armorDmg, float hpDmg,
                               float armorBefore, float armorAfter, float hpBefore, float hpAfter, bool lethal,
                               bool mergeContinuous = false);
    void captureDeathDamageSummary(const PlayerDamageContext& ctx, float rawDmg, float armorBefore, float hpBefore,
                                   bool downedOnly);
    void clearWaveDamageLogs();
    ChaosMutator dictatorMutatorPending_ = ChaosMutator::None;

    // --- v4.0 Operation Fortress internals ---
    WavePhase fortressPrevPhase_ = WavePhase::Off;
    int fortressPrevWave_ = 0;
    std::uint64_t fortressSeed_ = 1;
    int fortressPlannedWave_ = 0;
    std::uint8_t fortressPrevRouteMask_ = 0;
    std::uint8_t fortressUsedDirMask_ = 0; // Cycles spawns across all 4 cardinal directions in Fortress waves
    int mainBaseHandle_ = 0;
    float mainBaseHitFlashRem_ = 0.0f;
    float mainBaseAlertCd_ = 0.0f;
    std::array<Loadout, 5> loadoutDropPresets_{};
    bool hasLoadoutDropPresets_ = false;
    std::array<int, FORTRESS_PAD_COUNT> padPhysicsHandles_{};
    std::array<int, 4> mainBaseWallHandles_{};
    std::array<FortressPadInternal, FORTRESS_PAD_COUNT> padInternal_{};
    std::array<float, FORTRESS_PAD_COUNT> padCommandAmpBonus_{};
    std::vector<FortressFirePool> fortressFirePools_;
    std::vector<FortressProjectile> fortressProjectiles_;
    std::vector<FortressAutoMine> fortressAutoMines_;
    std::vector<float> enemyThermiteRem_;
    std::array<int, FORTRESS_SECTOR_COUNT> sectorGateHandles_{};
    std::array<int, FORTRESS_SECTOR_COUNT> sectorBackGateHandles_{};
    std::array<int, FORTRESS_SECTOR_COUNT> sectorBaseHandles_{};
    std::array<float, FORTRESS_SECTOR_COUNT> sectorBaseHitFlashRem_{};
    std::array<float, FORTRESS_SECTOR_COUNT> sectorBaseAlertCd_{};
};

} // namespace milly
