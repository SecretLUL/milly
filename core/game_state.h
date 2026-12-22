// State of the game after a simulation tick: everything the renderer needs to draw.
// Pure data, no gameplay rules.
#pragma once

#include "core/field_new.h"
#include "core/figures.h"
#include "core/fortress.h"
#include "core/ks_airstrike.h"
#include "core/ks_juggernaut.h"
#include "core/ks_k9.h"
#include "core/ks_turret.h"
#include "core/math.h"
#include "core/overdrive.h"
#include "core/values_types.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

inline constexpr int MAX_COOP_PLAYERS = 10;
inline constexpr float COOP_BLEEDOUT_DURATION = 30.0f; // seconds downed before bleeding out
inline constexpr float COOP_REVIVE_DURATION = 3.0f;    // seconds holding [E] to revive
inline constexpr float COOP_REVIVE_RANGE = 2.6f;       // meters distance to revive

enum class VexBuffKind : std::uint8_t {
    None = 0,
    Damage = 1,
    Speed = 2,
    FireRate = 3,
    Reload = 4,
};

struct PlayerState {
    Vec3 pos;    // point between feet
    Vec3 vel;    // desired velocity (from input, jump, and gravity)
    Vec3 moving;  // actual velocity in last tick (e.g. 0 against a wall)
    float eyeHeight = 1.65f;
    float yaw = 0.0f, pitch = 0.0f; // view from input (without recoil)
    // Recoil: added to view. Camera looks and bullet flies in this direction.
    float recoilYaw = 0.0f, recoilPitch = 0.0f;
    float crouchRatio = 0.0f; // 0 = standing, 1 = fully crouched
    float adsRatio = 0.0f;    // 0 = hipfire, 1 = full ADS
    float sprintRatio = 0.0f; // 0 = weapon ready, 1 = full sprint
    bool onGround = true, sliding = false, mantling = false, dead = false;
    float mantleRatio = 0.0f;  // mantling progress (0..1, for hand animation)
    float health = 100.0f, healthMax = 100.0f;
    float restartRemaining = 0.0f;     // seconds until restart after death

    // --- Equipment (outside wave mode these remain 0) ---
    float armor = 0.0f, armorMax = 0.0f;
    int sparePlates = 0;
    float plateRatio = 0.0f; // progress inserting a plate (0 = not inserting)
    int fragGrenades = 0, tacticalGrenades = 0;
    int tacticalKind = 2;       // GRENADE_FLASH or GRENADE_SMOKE
    int grenadeInHand = 0;      // kind of grenade currently cooking in hand (0 = none)
    float grenadeCook = 0.0f;   // how long the fuse has been cooking
    float throwRatio = 0.0f; // throw animation (1 right after throw, decays to 0)
    float knifeRatio = 0.0f; // knife slash progress (0 = none)
    // --- Weapon switch ---
    float swapRatio = 0.0f; // 0 = weapon up, 1 = fully lowered
    // --- Inspection ---
    float inspect = 0.0f;        // weapon inspect (key I): seconds since start, 0 = not inspecting
    float inspectCancel = 0.0f;  // cancelled: how far it got
    float inspectReturn = 0.0f;  // remaining time for weapon to return after cancel
    // --- Sniper scope ---
    // Scope sway (radians). Already included in recoilYaw/-Pitch (camera and bullet follow it).
    float swayYaw = 0.0f, swayPitch = 0.0f;
    float breath = 1.0f;         // breath-hold stamina: 1 = full, 0 = empty
    bool holdingBreath = false;  // currently holding breath (toggle in ADS)
    float breathExhausted = 0.0f;  // remaining time after hold where sway is stronger
    // --- Co-op ---
    bool downed = false;         // downed: lying on ground, can be revived
    float bleedoutRemaining = 0.0f;    // remaining seconds until bleedout
    bool bledOut = false;        // bled out: spectator until next wave
    float reviveProgress = 0.0f; // 0..1: how far being revived
    float revivingRatio = 0.0f; // 0..1: how far reviving a teammate
    int revivingTarget = -1;     // slot of teammate being revived (-1 = none)
    bool canRevive = false;      // a downed teammate is within [E] range
    float reviveShieldRemaining = 0.0f; // seconds of damage protection after successful revive (helper & revived)
    // --- Equipment, Field, Buffs, Killstreaks ---
    std::uint8_t lethalKind = 0;     // LethalKind as uint8 (0=Frag, 1=Molotov, 2=C4, 3=Claymore)
    std::uint8_t fieldKind = 0;      // FieldEquipmentKind as uint8 (0=Ammo, 1=Plates, 2=Medic, 3=SpecialMag, 4=Adrenaline)
    float fieldCharge = 0.0f;        // 0..1: field equipment charge (C)
    float stimRemaining = 0.0f;            // seconds remaining of stim speed boost
    float stimRatio = 0.0f;       // 0..1: stim injection animation progress
    bool hasC4Active = false;        // at least one own C4 is in the world
    bool canInteract = false;        // interactable world object / rare loot in [E] range
    std::uint8_t interactKind = 0;   // 0=none, 1=ammo crate, 2=plate crate, 3=supply, 4=loan weapon, 5=mystery crate, 6=loadout drop, 7=fortress pad/gate
    int killstreak = 0;              // kills without death / down
    std::uint8_t streakReadyMask = 0; // bit i = killstreak slot i (0..2) is ready
    std::uint8_t buffMask = 0;       // bit 0 = damage buff, bit 1 = speed buff, bit 2 = overdrive
    float buffDamageRemaining = 0.0f;      // seconds remaining damage buff
    float buffSpeedRemaining = 0.0f;       // seconds remaining speed buff
    bool hasRentalWeapon = false;      // carrying a legendary loan weapon this round
    bool knifeEquipped = false;      // combat knife as dedicated weapon slot (key 4)
    std::uint8_t knifeStabKind = 0; // 0 = quick/none, 1 = slash left, 2 = slash right, 3 = heavy stab
    std::uint8_t rentalWeaponSlot = 255; // 255 = none, 0..2 = weapon slot of loan weapon
    std::uint32_t rentalWeaponSeed = 0;  // deterministic attachment seed of loan weapon
    float overdriveRemaining = 0.0f;       // seconds remaining combat overdrive
    bool mortarAiming = false;       // holding mortar designator (green laser)
    Vec3 mortarTargetPos{};          // computed target point on ground/surface
    bool mortarTargetValid = false;  // ray hits target in 2..120 m
    bool mortarRoofBlocked = false;  // roof/ceiling above target point
    // --- Boss Phase 1: Stun (Phantom), EMP (Engineer), Sentry Aggro ---
    float stunRemaining = 0.0f;         // seconds remaining of Phantom stun (0.5 s after teleport ambush)
    float empRemaining = 0.0f;             // seconds remaining of EMP disruption (HUD flicker & sight disruption)
    bool sentryLockActive = false; // true while active sentry guns prioritize this player
    // --- Phase 2 (Commander VEX): 2-wave victory buff ---
    VexBuffKind vexBuffKind = VexBuffKind::None;
    std::uint8_t vexBuffWaves = 0;   // remaining waves (0..2)
    // --- Feature groups ---
    FieldExtraPlayer fieldExtra;         // core/field_new.h
    KsAirstrikePlayer ksAirstrike;   // core/ks_airstrike.h
    KsTurretPlayer ksTurret;         // core/ks_turret.h
    KsJuggernautPlayer ksJuggernaut; // core/ks_juggernaut.h
    OverdrivePlayerState overdrive;  // core/overdrive.h (v3.0 Overdrive & Chaos)
    FortressPlayerState fortress;    // core/fortress.h (v4.0 Operation Fortress)
};

// Breath hold (sniper scope): steady duration, penalty duration, recovery duration.
inline constexpr float BREATH_DURATION = 3.0f, BREATH_EXHAUSTED = 2.0f, BREATH_RECOVERY = 2.0f;

// Weapon inspect duration (key I); any other action cancels it early.
inline constexpr float INSPECT_DURATION = 3.2f;
// Return duration after cancel.
inline constexpr float INSPECT_RETURN = 0.08f;

struct WeaponState {
    int weaponClass = 0;        // WeaponClass as int
    int ammo = 0, magazine = 0;
    bool reloading = false;
    float reloadRatio = 0.0f; // reload progress, 0 to 1
    float spreadDeg = 0.0f;      // current spread (for crosshair)
    float muzzleFlash = 0.0f;    // 1 right after shot, decays quickly to 0
    int shotNumber = 0;          // counts all shots (for alternating muzzle flash)
    float muzzleFlashStrength = 1.0f; // 0 with suppressor, small with flash hider

    // --- Attachment-dependent ---
    int fireMode = 0;            // 0 = full auto, 1 = 3-round burst, 2 = semi-auto
    int underbarrelKind = 0;     // 0 = none, 1 = grenade launcher, 2 = shotgun
    bool underbarrelActive = false; // underbarrel weapon currently selected (key X)
    int underbarrelAmmo = 0, underbarrelMag = 0;
    bool bipodDeployed = false;
    float bipodRatio = 0.0f;  // 0 = folded, 1 = unfolded and resting
    bool laserOn = false;
    Vec3 laserEnd;               // where the laser dot hits

    // --- Reserve ammo: -1 = unlimited (outside wave mode) ---
    int reserve = -1, reserveMax = -1;
    int underbarrelReserve = -1, underbarrelReserveMax = -1;

    // --- Visuals ---
    float pumpRatio = 0.0f;   // shotgun: pump action progress (0 = at rest)
    float reloadTime = 0.0f;     // seconds since reload start (visual only)
    float chamberRatio = 0.0f; // fraction of reload end spent chambering (from empty), else 0

    // --- Akimbo (dual-wielding; ammo/muzzleFlash/shotNumber = right / single hand) ---
    bool akimbo = false;
    int ammoLeft = 0;
    float muzzleFlashLeft = 0.0f;
    int shotNumberLeft = 0;
    std::uint8_t akimboReloadMask = 0; // bit 0 = right mag reloading, bit 1 = left mag reloading (visual only)
};

// Bit flags stored in Event::value for Akimbo weapon events (0 for all non-akimbo events).
// - EventKind::Shot, EventKind::ShotSuppressed, EventKind::DryFire:
//     EVENT_HAND_LEFT   (bit 0): 1 = left-hand weapon, 0 = right/single weapon
//     EVENT_HAND_AKIMBO (bit 1): 1 = Akimbo dual-wield weapon, 0 = single weapon
// - EventKind::ReloadStart:
//     EVENT_RELOAD_RIGHT  (bit 0): right-hand magazine is being reloaded
//     EVENT_RELOAD_LEFT   (bit 1): left-hand magazine is being reloaded
//     EVENT_RELOAD_AKIMBO (bit 2): Akimbo reload
// - EventKind::Kill:
//     EVENT_KILL_HEADSHOT (bit 0): headshot kill
//     EVENT_KILL_SILENT   (bit 1): automated turret/structure kill (suppresses personal kill confirm sound & camera kick)
inline constexpr int EVENT_HAND_LEFT = 1;
inline constexpr int EVENT_HAND_AKIMBO = 2;
inline constexpr int EVENT_RELOAD_RIGHT = 1;
inline constexpr int EVENT_RELOAD_LEFT = 2;
inline constexpr int EVENT_RELOAD_AKIMBO = 4;
inline constexpr int EVENT_KILL_HEADSHOT = 1;
inline constexpr int EVENT_KILL_SILENT = 2;

// FIRE_MODE_AUTO, FIRE_MODE_BURST, FIRE_MODE_SEMI, MAX_FIRE_MODES are defined in core/values_types.h.

// Weapon and camera motion for game feel.
struct ViewState {
    float bobPhase = 0.0f;       // step cycle phase
    float bobStrength = 0.0f;    // 0 = standing, 1 = moving
    float swayYaw = 0.0f;        // weapon lag when looking around
    float swayPitch = 0.0f;
    float weaponKick = 0.0f;     // weapon kickback on shot
    float cameraKick = 0.0f;     // brief camera kick on shot
    float cameraRoll = 0.0f;     // slight camera roll on shot
    float landing = 0.0f;        // landing dip after jump
    float slideRatio = 0.0f;     // 0..1 smooth visual blend for slide camera dip, lean, and FOV
};

using RagdollParts = std::array<Mat4, PARTS_PER_FIGURE>;

// Only append new types at the end: the underlying value is sent in network packets (4 bits from Protocol v8, up to 16 types) and replays.
enum class EnemyType : std::uint8_t {
    Soldier,
    Rusher,
    Armored,
    Juggernaut,
    Infiltrator,
    Grenadier,
    Sniper,
    Bomber,
    Shieldbearer,
    Pyro,
    Phantom,
    Technician,
    CommanderVex,
    K9,
};
inline constexpr int ENEMY_TYPE_COUNT = 14;
// Wears a helmet that must be shot off first, and body armor (Armored and Juggernaut).
inline bool isHeavyArmored(EnemyType type) { return type == EnemyType::Armored || type == EnemyType::Juggernaut; }
// Wave boss (Juggernaut, Phase-1 bosses, and final boss Commander VEX).
inline bool isBossEnemy(EnemyType type) {
    return type == EnemyType::Juggernaut || type == EnemyType::Pyro || type == EnemyType::Phantom ||
           type == EnemyType::Technician || type == EnemyType::CommanderVex;
}
inline bool isFinalBoss(EnemyType type) { return type == EnemyType::CommanderVex; }
// Counts as specialist (all enemy types except standard Soldier and Rusher).
inline bool isSpecialistEnemy(EnemyType type) {
    return type != EnemyType::Soldier && type != EnemyType::Rusher;
}
// Figure bulk for this type (Figure::bulk): Commander VEX (~6.52 m giant mech boss, 3.15), Juggernaut (1.0), Pyromaniac (0.40), rest normal.
inline float enemyBulk(EnemyType type) {
    if (type == EnemyType::CommanderVex) return 3.15f;
    if (type == EnemyType::Juggernaut) return 1.0f;
    if (type == EnemyType::Pyro) return 0.40f;
    return 0.0f;
}
inline bool isQuadrupedEnemy(EnemyType type) { return type == EnemyType::K9; }

// What killed an enemy (or downed/killed a player when KillSource::PlayerDowned):
// only Weapon kills (including underbarrel and incendiary ammo) count for weapon XP.
enum class KillSource : std::uint8_t { Weapon, Knife, Grenade, Barrel, Other, Killstreak, PlayerDowned, DuelRoast, Fortress };

// Specific cause when KillFeedEntry::source == KillSource::PlayerDowned (stored in KillFeedEntry::weapon as i8).
enum class DownedCause : std::int8_t {
    Unknown = 0,
    EnemyGunfire = 1,
    EnemyMelee = 2,
    EnemyGrenade = 3,
    EnemyBomber = 4,
    EnemyFlamethrower = 5,
    EnemyPyroTank = 6,
    EnemyShuriken = 7,
    EnemyEmp = 8,
    EnemySentry = 9,
    EnemyFire = 10,
    VexLaser = 11,
    VexRocket = 12,
    VexShockwave = 13,
    VexNapalm = 14,
    Barrel = 15,
    SelfGrenade = 16,
    SelfFire = 17,
    SelfC4 = 18,
    SelfClaymore = 19,
    SelfLauncher = 20,
    SelfRocket = 21,
    SelfMortar = 22,
    SelfNapalm = 23,
    FriendlyFire = 24,
    BledOut = 25,
    ToxicFog = 26,
    ArtilleryPanic = 27,
    Bloodlust = 28,
    EnemyK9 = 29,
};

// Medals for special kills. Core decides when a medal is earned; client only displays it.
enum class Medal : std::uint8_t {
    Collateral,      // 0: one shot, two or more kills
    Longshot,        // 1: kill from at least 50 m
    Wallbang,        // 2: kill through a wall
    Headhunter,      // 3: three headshot kills in a row
    Silent,          // 4: knife kill from behind before enemy detects you
    Fireworks,       // 5: two or more kills with one barrel
    DirectHit,       // 6: two or more kills with one grenade
    CloseCall,      // 7: kill with less than 20 health
    OnTheMove,        // 8: kill while sliding or jumping
    CanOpener,       // 9: Armored killed by headshot
    LastRound,       // 10: kill with the very last bullet in the magazine
    OneShot,   // 11: full-HP enemy killed in a single hit
    Quickscope,      // 12: sniper kill shortly after aiming down sights
    Quickdraw,       // 13: kill shortly after switching weapons
    SmokeGhost,      // 14: kill through smoke
    UnderbarrelAce,  // 15: kill with underbarrel shotgun or grenade launcher
    Defused,         // 16: Bomber shot at close range before detonating
    ChainReaction,   // 17: Bomber death or barrel chain kills additional enemies
    ThroughTheVisor, // 18: Shield killed by headshot through viewport
    CounterSniper,   // 19: enemy Sniper eliminated while aiming
    TankBuster,      // 20: Pyromaniac back tank detonated
    ShortCircuit,    // 21: Engineer shield drone shot down
    Dismantled,      // 22: destructible module of Commander VEX blown off
    DeathFromAbove,  // 23: kill from elevated position (> 3 m above enemy)
    Parkour,         // 24: kill shortly after mantling
    Blinded,         // 25: killed enemy blinded by flashbang or flashlight
    Trap,            // 26: kill with Claymore or C4
    Pyromaniac,      // 27: 2+ fire kills in short time
    Untouchable,     // 28: entire wave survived without taking damage
    NightHunter,     // 29: 5 kills during a blackout
    RiskTaker,       // 30: accepted wave-risk wave survived
    GuardianAngel,   // 31: revived a teammate in co-op
    LastBreath,      // 32: killed an enemy while downed in last stand
    Extracted,       // 33: v3.0 completed an Evacuation defense
    OverdriveVeteran,// 34: v3.0 survived an Overdrive milestone wave (15, 20, 25...)
    Crowned,         // 35: v3.0 claimed The Crown in a 30s Duel or Solo Challenge
    DuelChampion,    // 36: v3.0 won a 30s Team Duel or Solo Target Challenge
    ClownSurvivor,     // 37: v3.0 survived 15 s after triggering a Mystery Crate Clown Trap
    DoubleChaos,       // 38: v3.0 survived a Wave 21+ Double Chaos Mutator wave
    FortressArchitect, // 39: v4.0 built a Tier-3 fortification or 3+ active structures
    SectorBreacher,    // 40: v4.0 unlocked an outer Fortress sector gate
    HeavyOrdnance,     // 41: v4.0 eliminated enemies with a Heavy Giant Cannon
    IronBastion,       // 42: v4.0 survived a Wave 3+ wave with 3+ active fortifications standing
    BrrrtOperator,     // 43: v4.0 eliminated 3+ enemies with A-10 "BRRRT" Strafing Runs
    PackAlpha,         // 44: v4.0 eliminated 3+ enemies with your permanent K9 Pack
};
inline constexpr int MEDAL_COUNT = 45;
enum class MedalTier : std::uint8_t { Bronze = 0, Silver = 1, Gold = 2 };
// Display name and file identifier.
const char* medalName(Medal m);
const char* medalId(Medal m);
MedalTier medalTier(Medal m);
// Multi-kill streak tier (0 for < 2 kills, 1..15 for Double Kill through Ascended) and English name.
int streakTier(int kills);
const char* streakName(int kills);
const char* enemyTypeName(EnemyType type);
const char* downedCauseName(DownedCause cause);

struct ProgressEvent {
    enum class Kind : std::uint8_t {
        Kill,
        Wave,
        Checkpoint,
        Streak,
        Medal,
        TeamBonus,
        BossWin,
        Revive,
        PvpDeath,
        PvpMatchEnd,
        Evacuation,
        OverdriveWave,
        DuelWin,
        MysteryCrate,
    };
    Kind kind = Kind::Kill;
    EnemyType enemy = EnemyType::Soldier;
    KillSource source = KillSource::Other;
    int weapon = -1;     // WeaponClass as int (Weapon) or KillstreakKind as int (Killstreak)
    bool headshot = false;   // headshot kill
    int xp = 0;          // kill XP (with headshot bonus) or bonus XP
    int wave = 0;        // for Kind::Wave: this wave has started; for PvpMatchEnd: 1 = win, 0 = loss
    int streak = 0;      // for Kind::Streak: consecutive kills
    Medal medal = Medal::Collateral;
    std::int8_t player = 0; // co-op: player slot (-1 = all)
    bool hardcore = false;  // achieved in hardcore mode (for trophies)
    bool pvp = false;       // achieved in PvP (counts toward separate PvP stats, full XP/camos)
};

struct SoldierState {
    Figure figure;
    bool alive = true;
    bool corpse = false;     // lying as a fallen ragdoll
    RagdollParts parts{};     // part transforms when corpse == true
    float corpseAge = 0.0f;  // seconds since death (for fade-out)
    // Last hit (visual reaction only; hitboxes do not move with it).
    std::int8_t reactPart = -1; // hit part (PartType as int), -1 = never hit
    Vec3 reactDir;              // bullet flight direction / impulse direction (unit length)
    float reactStrength = 0.0f; // impact 0..1
    float reactAge = 100.0f;    // seconds since hit
    float hitFlash = 0.0f;      // 1 right after hit, decays quickly to 0
    float health = 100.0f;
    bool dummy = false;         // shooting range target dummy
    bool armored = false;
    float burning = 0.0f;       // remaining burn time in seconds (incendiary ammo)
    // --- Enemy behavior ---
    EnemyType type = EnemyType::Soldier;
    bool helmet = false;        // wears a helmet that absorbs headshots (Armored, Juggernaut)
    bool shieldWindow = false;  // Shield: ballistic glass viewport still intact
    float shieldOpen = 0.0f;    // Shield: 0 = cover closed, 1 = opened aside by flashbang/explosion
    float blinded = 0.0f;       // > 0: blinded (flashbang or flashlight)
    float throwRatio = 0.0f; // grenade throw windup/follow-through (1 -> 0, visual only)
    // Ground velocity in m/s, slightly smoothed (visual only; not in net packet or checksum).
    Vec3 move;
    // --- Boss Phase 1 (Pyromaniac, Phantom, Engineer) ---
    float maxHealth = 100.0f;
    bool staggered = false;       // true while stagger active (tank/drone explosion, Shield)
    bool tankIntact = false;      // Pyromaniac: back tank intact (false = blown up, flamethrower off)
    bool flameActive = false;     // Pyromaniac: flamethrower actively spraying
    float teleportEffect = 0.0f;  // Phantom: 1 right after teleport, decays to 0
    Vec3 teleportFrom{};          // Phantom: origin of last teleport (for VFX trail)
    float katanaFraction = 0.0f;  // Phantom: 0 = shurikens ready & katana on back, >0 = katana drawn/slash (0..1)
    bool droneActive = false;     // Engineer: hovering shield drone active above shoulder
    float droneHpFraction = 0.0f; // Engineer: 0..1 remaining HP of shield drone
    float helmetHpFraction = 0.0f; // Juggernaut/Armored: 0..1 remaining helmet HP
    bool shieldFieldActive = false; // Engineer: shield/regeneration field active (while drone alive)
    bool mini = false;            // v3.0 Overdrive: Mini-Invasion 0.5x scale & hitbox
    float cryoSlow = 0.0f;        // > 0: chilled by Cryo Grenade (slowed movement, accuracy & fire rate)
    float empDisrupted = 0.0f;    // > 0: disrupted/revealed by player EMP Grenade
};

// Corpses remain for 30 s after death, fading out smoothly over the last 1.5 s.
inline constexpr float CORPSE_DURATION = 30.0f;
inline constexpr float CORPSE_FADE = 1.5f;
inline constexpr int CORPSES_MAX = 32;
inline float corpseFade(float age) {
    return std::min(std::max((age - (CORPSE_DURATION - CORPSE_FADE)) / CORPSE_FADE, 0.0f), 1.0f);
}

// A fallen corpse whose enemy slot has been freed. Gameplay ignores it (bullets, LOS, and movement pass through).
struct Corpse {
    int id = 0; // physics ragdoll handle
    RagdollParts parts{};
    float age = 0.0f; // seconds since death
    EnemyType type = EnemyType::Soldier;
    bool armored = false;
    bool helmet = false; // Armored: helmet still on
};

inline constexpr int GRENADE_LAUNCHER = 0, GRENADE_FRAG = 1, GRENADE_FLASH = 2, GRENADE_SMOKE = 3, GRENADE_BOLT = 4,
                     GRENADE_MOLOTOV = 5, GRENADE_C4 = 6, GRENADE_CLAYMORE = 7, GRENADE_STIM = 8, GRENADE_ROCKET = 9,
                     GRENADE_EMP = 10, GRENADE_SHURIKEN = 11, GRENADE_CRYO = 12, GRENADE_THROWING_KNIFE = 13;

// Projectile/grenade in flight: from underbarrel/standalone grenade launcher (explodes on impact),
// crossbow bolt (GRENADE_BOLT), or hand grenade (bounces, explodes after fuse).
struct Grenade {
    Vec3 pos, vel;
    float age = 0.0f;
    int kind = GRENADE_LAUNCHER;
    float fuse = 0.0f;       // remaining time until explosion
    bool fromEnemy = false;
    bool resting = false;    // stopped rolling (or explosive bolt stuck until detonation)
    float spin = 0.0f;       // visual only
    int weapon = -1;         // WeaponKind as int
    std::int8_t owner = 0;   // co-op: player slot (0..9), -1 = enemy
    // Standalone projectile weapons (M32 GL, Tactical Crossbow): 0 = default values from values_->grenadeLauncher.
    float damage = 0.0f;
    float radius = 0.0f;
    float gravity = 0.0f;
    float selfDamageFactor = 0.6f;
    float burnDamage = 0.0f;
    float burnDuration = 0.0f;
    float armoredDamageFactor = 1.0f;
    float unarmoredDamageFactor = 1.0f;
    bool directHit = false;   // hit an enemy directly (for camo challenges)
    bool underbarrel = false; // fired from underbarrel launcher (for Underbarrel Ace medal)
    std::uint8_t boltEffect = 0; // ProjectileEffect as uint8
    float headFactor = 1.0f;
    float bodyFactor = 1.0f;
    float limbFactor = 1.0f;
    bool helmetPenetration = false;
    int stuckToSoldier = -1;
    Vec3 stuckOffset{};
    EnemyType ownerEnemy = EnemyType::Soldier; // server/core-only: which enemy threw/fired this projectile
    bool isClusterChild = false;               // server/core-only: prevents recursive cluster splits
    std::uint8_t bonusCluster = 0;             // server/core-only: extra mini-grenades on detonation
    bool fireZone = false;                     // server/core-only: spawns lingering fire zone on impact
};

// Smoke cloud from a smoke grenade.
struct SmokeCloud {
    Vec3 pos;
    float age = 0.0f, duration = 0.0f, radius = 0.0f;
    float currentRadius(float buildup) const {
        const float grow = buildup > 0.0f ? std::min(age / buildup, 1.0f) : 1.0f;
        const float fade = std::min(std::max((duration - age) / 2.0f, 0.0f), 1.0f);
        return radius * grow * (0.6f + 0.4f * fade);
    }
    // Opaque sphere blocking both enemy LOS (core) and player view (client).
    float sightRadius(float buildup) const { return currentRadius(buildup) * 0.85f; }
    Vec3 sightCenter(float buildup) const { return pos + Vec3{0.0f, 0.4f * sightRadius(buildup), 0.0f}; }
};

// Red barrel: explodes after a few hits or from another explosion.
struct Barrel {
    Vec3 pos;              // center of bottom face
    float health = 0.0f;
    bool standing = true;
    float fuse = -1.0f;    // >= 0: seconds until explosion
    std::int8_t owner = -1; // co-op: player slot who ignited it (-1 = none)
    bool chainIgnited = false; // ignited by another explosion (for Chain Reaction medal)
};
inline constexpr float BARREL_RADIUS = 0.3f, BARREL_HEIGHT = 0.9f;

// Enemy loot drops.
inline constexpr int LOOT_PLATE = 0, LOOT_MAG = 1, LOOT_BUFF_DAMAGE = 2, LOOT_BUFF_SPEED = 3,
                     LOOT_BUFF_ARMOR = 4, LOOT_RENTAL_WEAPON = 5;
enum class LootRarity : std::uint8_t { Normal = 0, Rare = 1, Epic = 2, Legendary = 3 };
struct LootDrop {
    int kind = LOOT_PLATE;
    Vec3 pos;
    float age = 0.0f;
    LootRarity rarity = LootRarity::Normal;
    int weapon = -1;         // for LOOT_RENTAL_WEAPON: WeaponKind as int
    std::uint32_t seed = 0;  // deterministic seed for loan weapon attachments
};

// Burning Molotov fire zone.
struct FireField {
    Vec3 pos;
    float radius = 3.6f;
    float age = 0.0f;
    float duration = 7.0f;
    float damagePerSec = 48.0f;
    std::int8_t owner = 0;
    EnemyType ownerEnemy = EnemyType::Pyro; // server/core-only: enemy type for enemy fire patches (owner < 0)
    bool noSelfDamage = false;              // server/core-only: Fire Trail never hurts runner/teammates
};

// Placeable world objects: C4, Claymore, Ammo Crate, Plate Crate, Supply Crate, Throwing Knife.
enum class WorldObjectKind : std::uint8_t {
    C4 = 0,
    Claymore = 1,
    AmmoCrate = 2,
    PlateCrate = 3,
    SupplyCrate = 4,
    ThrowingKnife = 5,
    LoadoutDrop = 6,
};
struct WorldObject {
    WorldObjectKind kind = WorldObjectKind::AmmoCrate;
    std::int8_t owner = 0; // player slot (0..9), -1 = world (Supply)
    Vec3 pos;
    float yaw = 0.0f;
    float age = 0.0f;
    float duration = 60.0f;
    int charges = 4;
    std::uint16_t usedMask = 0; // bit p = player p has used crate
    float armRem = 0.0f;        // Claymore: arming delay
    float triggerRem = -1.0f;   // Claymore: >= 0 = triggered, about to detonate
};

// Context-sensitive ping (Solo & Co-op).
enum class PingKind : std::uint8_t { Location = 0, Enemy = 1, Barrel = 2, Crate = 3, LootDrop = 4, Sentry = 5, FortressGate = 6, FortressPad = 7 };
struct WorldPing {
    PingKind kind = PingKind::Location;
    std::int8_t player = 0;
    Vec3 pos;
    int targetIndex = -1; // enemy/barrel index, sentry id, or subtype encoding for crate/loot (else -1)
    float age = 0.0f;
    float duration = 8.0f;
    std::uint8_t detail = 0; // subtype: EnemyType for Enemy, WorldObjectKind for Crate, LootDrop::kind for LootDrop
};

// Requested mortar impact point.
struct MortarTarget {
    Vec3 pos;
    float remaining = 1.0f;
    float duration = 1.0f;
    float radius = 6.5f;
    std::int8_t owner = 0;
};

// Destructible Sentry Gun of the Engineer (Phase 1 Boss).
struct SentryState {
    std::uint16_t id = 0;        // stable ID for interpolation & targeting
    int ownerEngineer = -1;      // index of Engineer in s_.soldiers (-1 = none)
    Vec3 pos;                    // base on ground
    float yaw = 0.0f;            // current turret head yaw (radians, 0 = +Z)
    float pitch = 0.0f;          // current turret head pitch (radians)
    float health = 130.0f;
    float healthMax = 130.0f;
    float hitFlash = 0.0f;       // 1 after hit, decays to 0
    float muzzleFlash = 0.0f;    // 1 on shot, decays to 0
    bool laserOn = false;        // red target laser active
    Vec3 laserEnd{};             // hit point of red target laser
    int targetPlayer = -1;       // currently targeted player slot (0..9, -1 = none)
    int prioPlayerId = -1;       // aggro twist after drone kill: priority target (-1 = none)
    bool prioActive = false;     // true while aggro twist active (intense pulsing red laser)
    float deployFraction = 1.0f; // 0..1 unfolding (1 = operational)
};
inline constexpr float SENTRY_RADIUS = 0.42f;
inline constexpr float SENTRY_HEIGHT = 1.05f;
inline constexpr float SENTRY_MUZZLE_HEIGHT = 0.82f;

// Helmet of an Armored enemy that was shot off.
struct FlyingHelmet {
    Vec3 pos, vel;
    float rot = 0.0f, rotSpeed = 0.0f, age = 0.0f;
};

// Wave mode.
enum class WavePhase : std::uint8_t { Off, Prep, Combat, Break, End };
// Optional risk modifier for the next wave ("Double or Nothing").
enum class WaveRisk : std::uint8_t { None = 0, MoreSpecialists = 1, Aggressive = 2, NoRegen = 3 };
inline constexpr int WAVE_RISK_COUNT = 3;

// Special waves: announced during break, active during the wave.
enum class SpecialWave : std::uint8_t { None = 0, Blackout = 1, Ambush = 2, JuggernautDeploy = 3 };

// Mid-wave mini-objective: High-Value Target (HVT) or Supply Crate.
enum class MiniContractKind : std::uint8_t { None = 0, Hvt = 1, Supply = 2 };

struct WaveState {
    WavePhase phase = WavePhase::Off;
    int wave = 0;               // current wave (0 in Prep)
    float remaining = 0.0f;     // seconds until next wave (Prep, Break)
    int total = 0;              // total enemies in this wave
    int left = 0;               // not yet defeated (including not yet spawned)
    float time = 0.0f;          // round duration
    float sinceWaveStart = 99.0f; // for wave-start announcement
    float sinceCheckpoint = 99.0f;
    int checkpointXp = 0;
    int shots = 0, hits = 0;    // for accuracy in summary
    // Compass gate announcements. Gates: 0 = North, 1 = East, 2 = South, 3 = West.
    // Display only; not included in core checksum.
    int gate = -1;              // gate where enemies most recently spawned for the first time this wave (-1 = none)
    float sinceGate = 99.0f;    // seconds since that announcement
    std::array<float, 4> gateSince{99.0f, 99.0f, 99.0f, 99.0f}; // per gate: seconds since last enemy there
    std::uint8_t gateMask = 0;  // gates already announced this wave (1 bit per gate)
    // --- Wave risk ("Double or Nothing") ---
    WaveRisk riskOffer = WaveRisk::None;
    WaveRisk riskActive = WaveRisk::None;
    bool riskAccepted = false;
    std::uint16_t riskVotesMask = 0; // bit p = player p voted yes
    std::uint8_t riskRequired = 1;   // required votes (Solo = 1, Co-op = majority > 50%)
    // --- Hardcore, Special Waves, Mini-Objectives, UAV ---
    bool hardcore = false;
    SpecialWave specialPreview = SpecialWave::None;
    SpecialWave specialActive = SpecialWave::None;
    MiniContractKind contractKind = MiniContractKind::None;
    bool contractActive = false;
    bool contractCompleted = false;
    int contractTargetIndex = -1; // HVT: index in s_.soldiers (else -1)
    Vec3 contractPos;             // HVT position or Supply Crate
    float contractRemaining = 0.0f;
    float contractDuration = 0.0f;
    float contractProgress = 0.0f; // 0..1 securing Supply Crate
    float uavRemaining = 0.0f;      // > 0: recon drone active (all enemies visible)
    std::int8_t uavOwner = -1;      // player slot who triggered UAV (0..9, -1 = none)
    float bossBlackoutRemaining = 0.0f; // > 0: boss blackout hack active (seconds)
    bool paused = false;            // sandbox: automatic wave progression paused (not in checksum)
};
// Gate name for announcement.
const char* gateName(int gate);
// Cardinal direction of a position from map center (North is -Z, East +X): 0 = North, 1 = East, 2 = South, 3 = West.
inline int cardinalDirection(Vec3 pos) {
    if (std::abs(pos.z) >= std::abs(pos.x)) return pos.z < 0.0f ? 0 : 2;
    return pos.x > 0.0f ? 1 : 3;
}

struct Explosion {
    Vec3 pos;
    float radius = 0.0f;
    float age = 0.0f;
};

// Bullet impact decal on a target or range wall.
struct BulletHole {
    Vec3 pos, normal;
};

// Floating damage number (shooting range only).
struct DamageNumber {
    Vec3 pos;
    float damage = 0.0f;
    float age = 0.0f;
    bool head = false, kill = false, burn = false;
    int target = -1; // index of hit soldier or dummy
};

inline constexpr std::size_t MAX_BULLET_HOLES = 400;

// Visible bullet tracer for a few frames.
struct Tracer {
    Vec3 from, to;
    float age = 0.0f;
    bool fromPlayer = true;
};

enum class XpKind : std::uint8_t {
    Kill,
    Headshot,
    Knife,
    Milestone,
    Streak,
    Medal,
    Assist,
    Savior,
    Medic,
    WaveRisk,
    Objective,
    Killstreak,
    LootDrop,
    HardcoreBonus,
    BossKill,
    PvpRoundWin,
    PvpMatchWin,
    Evacuation,
};

struct XpPopup {
    XpKind kind = XpKind::Kill;
    int points = 0;
    float age = 0.0f;
};

struct DamageIndicator {
    float yaw = 0.0f; // direction toward shooter (world space)
    float age = 0.0f;
};

// One line in the kill feed: what killed whom (or how a player got downed/eliminated).
struct KillFeedEntry {
    KillSource source = KillSource::Other;
    int weapon = -1; // WeaponClass (Weapon), KillstreakKind (Killstreak), or DownedCause (PlayerDowned)
    EnemyType enemy = EnemyType::Soldier;
    bool dummy = false;
    bool headshot = false, wallbang = false; // for PlayerDowned: headshot == true means fatal death / bled out
    float age = 0.0f;
    std::string playerName; // empty in solo; for PlayerDowned + FriendlyFire: teammate attacker name
    std::string assistName; // co-op: assisting player name (empty if none)
    std::string victimName; // PvP: opponent's name; PlayerDowned: downed player's name (empty in solo)
};

// A streak (Double Kill ...) or medal currently displayed.
struct AwardPopup {
    bool streak = false; // true: streak, false: medal
    int kills = 0;       // for streak: consecutive kills
    Medal medal = Medal::Collateral;
    int xp = 0;
    float age = 0.0f;
};

// Per-weapon round counters (summary & stats only, no gameplay rules).
struct WeaponCounter {
    int shots = 0, hits = 0;
};
inline constexpr int WEAPON_COUNTER_COUNT = 25;      // WEAPON_COUNT in core/values.h
inline constexpr int STATE_WEAPON_SLOTS = 3;  // MAX_WEAPON_SLOTS in core/values.h

// HUD state.
struct HudState {
    float hitmarker = 0.0f; // 1 right after hit, decays to 0
    bool hitmarkerKill = false;
    bool hitmarkerHead = false;
    bool hitmarkerArmor = false; // hit on armor or helmet (blue hitmarker)
    float damageFlash = 0.0f;
    std::vector<XpPopup> xp;
    std::vector<DamageIndicator> damage;
    std::vector<DamageNumber> numbers;
    std::vector<DamageIndicator> detected; // yellow marker: direction an enemy spotted you from
    float flashblind = 0.0f; // white screen after flashbang (1 = full white)
    float tinnitus = 0.0f;   // ear ringing after flashbang
    int xpTotal = 0;
    int kills = 0;
    int headshots = 0;
    // --- Kill feed & awards ---
    std::vector<KillFeedEntry> killFeed;      // at most 5 lines, 5 s each
    std::vector<AwardPopup> awards;       // recent streaks and medals
    int streak = 0;                        // consecutive kills (within 2.5 s of each other)
    int bestStreak = 0;                    // longest streak this round
    std::array<int, MEDAL_COUNT> medals{}; // medals this round, per kind
    // --- Summary & statistics counters (not in core checksum) ---
    float longestHit = 0.0f;               // farthest bullet hit on an enemy this round (meters)
    int revives = 0;                       // co-op: times player revived a teammate this round
    float damageSum = 0.0f;                // total damage dealt to enemies this round
    std::array<WeaponCounter, WEAPON_COUNTER_COUNT> weapons{}; // shots and hits per weapon (excluding underbarrel)
    int assists = 0;                       // co-op: assists
    int saviorKills = 0;                   // co-op: savior kills
    int explosionKills = 0;                // kills by explosions, grenades, barrels, or grenade launcher
    int specialistKills = 0;               // specialists killed
    float damageTaken = 0.0f;              // total damage taken (armor + health)
    int duelWins = 0;                      // v3.0 Overdrive: 30s duels / solo challenges won this round
    int mysteryCrates = 0;                 // v3.0 Overdrive: mystery crates opened this round
    int maxCrownStacks = 0;                // v3.0 Overdrive: peak Crown stacks held this round
    int fortressKills = 0;                 // v4.0 Fortress: kills by base structures/turrets this round
    int heavyCannonKills = 0;              // v4.0 Fortress: kills by Heavy Giant Cannons this round
    int a10Kills = 0;                      // v4.0 Fortress: kills by A-10 "BRRRT" Strafing Run this round
    int k9PackKills = 0;                   // v4.0 Fortress: kills by permanent K9 Pack this round
    int fortressStructuresBuilt = 0;       // v4.0 Fortress: peak active base structures this round
    int fortressSectorsUnlocked = 0;       // v4.0 Fortress: outer sectors unlocked this round
};

// Visible state of another player in co-op (empty in solo).
struct TeammateState {
    int slot = 0;
    std::string name;
    Vec3 pos;
    Vec3 vel;
    float yaw = 0.0f, pitch = 0.0f;
    float crouchRatio = 0.0f, sprintRatio = 0.0f, adsRatio = 0.0f;
    bool onGround = true, sliding = false, mantling = false;
    bool downed = false, bledOut = false, dead = false;
    float bleedoutRemaining = 0.0f, reviveProgress = 0.0f;
    float health = 100.0f, healthMax = 100.0f;
    float armor = 0.0f, armorMax = 0.0f;
    int activeWeaponKind = 0; // WeaponKind as int
    bool reloading = false;
    float reloadRatio = 0.0f; // 0..1 reload progress for 3rd-person animation
    float muzzleFlash = 0.0f;
    bool akimbo = false;          // v24: dual-wielding Akimbo active on current weapon
    float muzzleFlashLeft = 0.0f; // v24: left-hand muzzle flash (0..1) when akimbo == true
    bool laserOn = false;     // weapon laser active (teammates see beam and dot)
    int shotNumber = 0;
    float stepPhase = 0.0f;
    int kills = 0, headshots = 0, revives = 0;
    int pingMs = 0;
    int damage = 0;           // damage dealt to enemies this round (rounded)
    int sparePlates = 0;      // spare armor plates in pocket
    bool active = false;
    float reviveShieldRemaining = 0.0f;
    int assists = 0;
    int saviorKills = 0;
    int explosionKills = 0;
    int specialistKills = 0;
    int damageTaken = 0;
    int duelWins = 0;
    int mysteryCrates = 0;
    int maxCrownStacks = 0;
    bool knifeEquipped = false;
    bool hasRentalWeapon = false;
    std::uint32_t rentalWeaponSeed = 0;
    // --- 2 bits per feature group for 3rd-person rendering ---
    std::uint8_t fieldNewBits = 0;     // core/field_new.h: bit 0 special mag, bit 1 in heal ring
    std::uint8_t ksAirstrikeBits = 0;  // core/ks_airstrike.h: bit 0 aiming napalm laser
    std::uint8_t ksTurretBits = 0;     // core/ks_turret.h: reserved
    std::uint8_t ksJuggernautBits = 0; // core/ks_juggernaut.h: bit 0 suit active, bit 1 minigun firing
};

// End-of-round awards (Co-op & Solo): 2-4 title cards from actual round stats.
enum class RoundAwardKind : std::uint8_t {
    Medic,
    TeamPlayer,
    Headhunter,
    Demolitionist,
    SpecialistHunter,
    Unbreakable,
    DamageLeader,
    DuelKing,
    ChaosMagnet,
    CrownBearer,
    MasterEngineer,
    FortressDefender,
    HeavyGunner,
};

struct RoundAwardPlayer {
    std::string name;
    int kills = 0;
    int headshots = 0;
    int revives = 0;
    int assists = 0;
    int saviorKills = 0;
    int explosionKills = 0;
    int specialistKills = 0;
    int damage = 0;
    int damageTaken = 0;
    int wave = 0;
    int duelWins = 0;
    int mysteryCrates = 0;
    int maxCrownStacks = 0;
    int fortressStructuresBuilt = 0;
    int fortressKills = 0;
    int heavyCannonKills = 0;
};

struct RoundAward {
    RoundAwardKind kind = RoundAwardKind::Headhunter;
    std::string playerName;
    int value = 0;
    int secondaryValue = 0;
};

// Deterministically computes 2-4 title cards for end-of-round summary.
std::vector<RoundAward> computeRoundAwards(const std::vector<RoundAwardPlayer>& players,
                                           bool coop, int maxCards = 4);

// Full 1st-person view of a spectated co-op teammate (only active when own player has bled out).
struct SpectatorState {
    bool active = false;
    int slot = -1;
    PlayerState player;
    WeaponState weapon;
    WeaponState stowedWeapon;
    std::array<WeaponState, STATE_WEAPON_SLOTS> weaponSlots{};
    int weaponCount = 2;
    int activeWeapon = 0;
    ViewState view;
};

// Active special attack of Commander VEX.
enum class VexAttack : std::uint8_t {
    None = 0,
    Laser = 1,
    Rockets = 2,
    Mortar = 3,
    Flare = 4,
    ShieldOverload = 5,
    Blackout = 6,
    Napalm = 7,
    ExoJump = 8,
    EmpBeam = 9,
};

// Phase 2 BIG BOSS: Commander VEX (state for HUD, VFX & co-op snapshot sync).
struct VexState {
    bool active = false;
    std::int16_t soldierIndex = -1;
    std::uint8_t phase = 0;         // 0 = inactive, 1..3 = combat phase
    bool overheated = false;        // Phase 3 overdrive (glowing red)
    bool shieldActive = false;      // Phase 2 shield overload active
    bool landingActive = false;     // rocket-thruster descent on spawn
    bool jumpActive = false;        // Phase 3 exo-jump airborne
    float health = 0.0f;
    float healthMax = 0.0f;
    float shield = 0.0f;
    float shieldMax = 0.0f;
    std::uint8_t moduleMask = 0x0F; // bit 0=rocket launcher, 1=left module, 2=right module, 3=armor
    bool warnLaserActive = false;
    Vec3 warnLaserFrom{};
    Vec3 warnLaserTo{};
    bool rocketLaserActive = false;
    std::array<Vec3, 3> rocketTargets{};
    bool flareActive = false;
    Vec3 flarePos{};
    bool napalmActive = false;
    Vec3 napalmStart{};
    Vec3 napalmEnd{};
    float napalmRem = 0.0f;
    // Active attack & anti-turret EMP Beam (Operation Fortress).
    // During EmpBeam, warnLaserActive/warnLaserFrom/warnLaserTo carry the beam endpoints so
    // existing Co-op snapshots replicate the EMP beam with zero extra wire bytes.
    VexAttack attack = VexAttack::None;
    bool empBeamFiring = false;     // EmpBeam phase: false = charge telegraph, true = active beam discharge
    bool empBeamApplied = false;    // EmpBeam: primary + splash EMP disable already applied for current discharge
    std::int8_t empBeamPadId = -1;  // EmpBeam: targeted Fortress pad ID (-1 = none)
    float empBeamPhaseRem = 0.0f;   // EmpBeam: remaining seconds in current charge/fire phase
    float empBeamCd = 0.0f;         // EmpBeam: remaining cooldown before next EMP Beam
};

// World-wide state of field equipment & killstreaks (one block per group).
// Travels in PacketType::FieldKsWorld (only when non-empty) so snapshots stay under the 1,350 B MTU.
struct FieldKsWorld {
    FieldExtraWorld field;
    KsAirstrikeWorld airstrike;
    KsTurretWorld turret;
    KsJuggernautWorld juggernaut;
    KsK9World k9;

    bool empty() const {
        return !hasFieldExtraWorld(field) && !hasKsAirstrikeWorld(airstrike) && !hasKsTurretWorld(turret) &&
               !hasKsJuggernautWorld(juggernaut) && !hasKsK9World(k9);
    }
    bool operator==(const FieldKsWorld&) const = default;
};
static_assert(MAX_MEDIC_STATIONS >= static_cast<std::size_t>(MAX_COOP_PLAYERS), "one station per player");
static_assert(MAX_PLAYER_SENTRIES >= static_cast<std::size_t>(MAX_COOP_PLAYERS), "one sentry per player");

// 1v1 PvP Duel state (active in Scene::Pvp1v1; 0 extra bytes in PvE snapshots).
enum class PvpPhase : std::uint8_t {
    Off = 0,
    Freeze = 1,   // pre-round spawn countdown (look/switch only)
    Combat = 2,   // 60 s round timer
    Overtime = 3, // 15 s tiebreaker capture on raised center platform
    RoundEnd = 4, // ~3 s round-end display ("Killed by" card + score)
    MatchEnd = 5, // First to 7 reached, or cancelled on opponent disconnect
};

enum class PvpRoundReason : std::uint8_t {
    None = 0,
    Elimination = 1,
    ZoneCapture = 2,
    HealthAdvantage = 3,
    Draw = 4,
    Cancelled = 5,
};

struct PvpState {
    bool active = false;
    bool mirrorRandom = false;
    PvpPhase phase = PvpPhase::Off;
    std::uint8_t round = 1;
    std::uint8_t roundsToWin = 7;
    std::array<std::uint8_t, 2> score{};
    std::array<std::uint8_t, 2> deaths{};
    float timer = 0.0f;
    float captureProgress = 0.0f;
    std::int8_t captureHolder = -1;
    bool captureContested = false;
    std::int8_t roundWinner = -1;
    std::int8_t matchWinner = -1;
    PvpRoundReason roundReason = PvpRoundReason::None;
    bool sidesSwapped = false;
    // "Killed by" card data
    std::int8_t killerSlot = -1;
    std::int8_t killerWeapon = -1; // WeaponClass as int (-1 if knife/grenade/other)
    KillSource killerSource = KillSource::Other;
    float killerRemainingHp = 0.0f;
    bool killerHeadshot = false;
    // Per-player unsuppressed opponent shot compass blip
    float enemyShotBlipTimer = 0.0f;
    float enemyShotBlipYaw = 0.0f;
};

struct GameState {
    PlayerState player;
    WeaponState weapon;          // weapon in hand
    WeaponState stowedWeapon;    // next other weapon in loadout
    std::array<WeaponState, STATE_WEAPON_SLOTS> weaponSlots{}; // 0 = Primary, 1 = Secondary, 2 = Special
    int weaponCount = 2;         // 2 regular, 3 with Overkill perk
    int activeWeapon = 0;        // 0 = Primary, 1 = Secondary, 2 = Special
    ViewState view;
    std::vector<SoldierState> soldiers;
    std::vector<Tracer> tracers;
    std::vector<Grenade> grenades;
    std::vector<Explosion> explosions;
    std::vector<BulletHole> marks;
    HudState hud;
    // --- Wave / range ---
    std::vector<SmokeCloud> smoke;
    std::vector<Barrel> barrels;
    std::vector<LootDrop> loot;
    std::vector<FlyingHelmet> helmets;
    WaveState waves;
    // --- Corpses ---
    std::vector<Corpse> corpses; // corpses whose enemy slot is free (visual only)
    // --- Co-op ---
    std::vector<TeammateState> teammates; // all other connected players (empty in solo)
    // --- World objects & bosses ---
    std::vector<FireField> fireZones;      // Molotov fire zones (max 8)
    std::vector<WorldObject> worldObjects; // C4, Claymores, Field Crates, Supply Crate (max 16)
    std::vector<WorldPing> pings;         // active pings (max 4, 1 per player)
    std::vector<MortarTarget> mortarTargets; // incoming mortar strikes (max 8)
    std::vector<SentryState> sentries;    // Phase 1 Boss: active Engineer sentry guns (max 9)
    VexState vex;                         // Phase 2 BIG BOSS: Commander VEX
    SpectatorState spectator;             // 1st-person spectator view in co-op (empty when inactive)
    FieldKsWorld fieldKs;                 // stations, napalm, player sentries, drones, etc.
    PvpState pvp;                         // 1v1 PvP duel state (inactive in PvE)
    OverdriveWorldState overdrive;        // v3.0 Post-Wave-10 Overdrive & Chaos world state
    FortressWorldState fortress;          // v4.0 Operation Fortress sectors, ready state & 23 build pads
};

inline bool isBlackoutActive(const GameState& s) {
    return s.waves.specialActive == SpecialWave::Blackout || s.waves.bossBlackoutRemaining > 0.0f;
}

// Interpolated state between two ticks (for smooth intermediate frames).
GameState lerp(const GameState& a, const GameState& b, float t);

} // namespace milly
