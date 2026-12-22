// Tuning values loaded from TOML files in `config\`.
// The core simulation only computes with these values; actual weapon names
// and numbers are not hardcoded in C++.
#pragma once

#include "core/fortress.h"
#include "core/values_types.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

struct PlayerValues {
    // [bewegung]
    float walkSpeed = 0, sprintSpeed = 0, crouchSpeed = 0, adsSpeedFactor = 0;
    float acceleration = 0, deceleration = 0, airControl = 0;
    float jumpHeight = 0, gravity = 0;
    // [rutschen]
    float slideMinSpeed = 0, slideStartSpeed = 0, slideBoostDuration = 0.08f, slideFriction = 0, slideEndSpeed = 0;
    float slideCooldown = 0;
    // [klettern]
    float mantleMinHeight = 0, mantleMaxHeight = 0, mantleReach = 0, mantleDuration = 0;
    // [koerper]
    float radius = 0, standHeight = 0, crouchHeight = 0;
    float standEyeHeight = 0, crouchEyeHeight = 0, crouchDuration = 0;
    // [gesundheit]
    float maxHealth = 0, regenDelay = 0, regenPerSec = 0;
    float restartAfterDeath = 0;
};

struct RecoilStep {
    float side = 0; // positive = right
    float up = 0;
};

// How strongly total weapon weight slows handling (per kg above base weight).
struct WeightValues {
    float adsTimePerKg = 0, sprintToFirePerKg = 0, moveSpeedPerKg = 0;
};

// Fire-mode balancing modifiers (live-reloaded from [fire_modes] in config/weapons.toml).
struct FireModeValues {
    float burstRecoilFactor = 0.85f;   // recoil multiplier in normal 3-round burst (-15%)
    float burstPauseFactor = 2.2f;     // post-burst delay in multiples of base shot interval
    float semiRecoilFactor = 0.85f;    // recoil multiplier in semi-auto on switchable weapons (-15%)
    float semiAdsSpreadFactor = 0.80f; // ADS spread multiplier in semi-auto on switchable weapons (-20%)
};

// Underbarrel grenade launcher: projectile arcs and explodes on impact.
struct GrenadeLauncherValues {
    float damage = 0, radius = 0, speed = 0, gravity = 0;
    int magazine = 0;
    float reloadTime = 0, selfDamageFactor = 0, recoilUp = 0;
};

// Underbarrel shotgun: multiple pellets per shot.
struct UnderbarrelShotgunValues {
    float damage = 0; // per pellet
    int pellets = 0;
    float spread = 0; // degrees
    float rangeFull = 0, rangeMin = 0, minDamageFactor = 0;
    int magazine = 0;
    float reloadTime = 0, fireInterval = 0, recoilUp = 0;
};

struct WeaponValues {
    std::string name;
    WeaponClass weaponClass = WeaponClass::AssaultRifle;
    float damage = 0, headFactor = 0, bodyFactor = 0, limbFactor = 0;
    float rangeFull = 0, rangeMin = 0, minDamageFactor = 0;
    float fireRate = 0; // rounds per minute
    int magazine = 0;
    float reloadTime = 0;
    float adsTime = 0, sprintToFire = 0, moveSpeedFactor = 0;
    float adsFov = 0, adsSensitivity = 0;
    float hipSpread = 0, adsSpread = 0, moveSpread = 0, airSpread = 0; // degrees
    float recoilUp = 0, recoilSide = 0, recoilAdsFactor = 0;         // degrees
    float recoilRecovery = 0, recoilSpeed = 0, cameraKick = 0;
    std::vector<RecoilStep> recoilPattern;
    float weightKg = 0, loudness = 0, penetration = 0;
    float penetrationDamageFactor = 0; // damage after penetrating a wall

    bool automatic = true;         // false: semi-auto (one shot per click)
    int pellets = 1;               // pellets per shot (shotgun: multiple)
    float pelletSpread = 0;        // degrees: pellet spread cone
    bool pumpAction = false;       // pump after every shot
    bool singleReload = false;     // shell-by-shell; reloadTime is per shell
    // Extra seconds when reloading from empty (charging handle, slide, or shotgun pump).
    float reloadEmpty = 0.0f;
    float drawTime = 0;            // seconds to draw the weapon (weapon swap)
    int reserveMags = 0;           // full magazines in reserve (wave mode)
    int fastShells = 0;            // shells loaded faster per reload (shell holder)
    float sway = 0;                // degrees: scope sway while standing (0 = none)
    int enemyPenetration = 0;      // number of enemies a bullet can penetrate
    float enemyPenetrationFactor = 1; // damage multiplier after penetrating an enemy
    bool helmetPenetration = false;   // penetrates armored helmet

    // Projectile weapons (M32 GL, Tactical Crossbow, RPG-7)
    bool isProjectile = false;     // true: fires an arcing projectile instead of hitscan
    bool openBolt = false;         // true: revolver/crossbow without +1 chambered round
    ProjectileEffect projectileEffect = ProjectileEffect::Explosion;
    float projectileSpeed = 55.0f;    // m/s at launch
    float projectileGravity = 9.81f;  // gravity for trajectory
    float explosionRadius = 0.0f;     // meters: blast radius on impact
    float projectileFuse = 0.0f;      // seconds: sticky fuse after impact (explosive bolt)
    float selfDamageFactor = 0.6f;    // fraction of blast damage taken by shooter

    // --- Determined by attachments (see computeWeapon in build.h). ---
    // Without attachments these hold neutral defaults.
    float totalWeight = 0;            // weapon plus all parts
    float adsMoveSpeedFactor = 1.0f;  // multiplier on player.adsSpeedFactor
    float slideSpeedFactor = 1.0f;    // multiplier on slide start speed & glide
    float zoom = 0;                   // optic magnification (0 = iron sights)
    float adsCameraKickFactor = 1.0f; // multiplier on cameraKick when aiming in ADS/scope
    OpticKind optic = OpticKind::None;
    UnderbarrelKind underbarrel = UnderbarrelKind::None;
    bool suppressor = false, tracer = true, laser = false, flashlight = false, fireModes = false;
    // Ordered list of allowed fire modes (FIRE_MODE_AUTO / FIRE_MODE_BURST / FIRE_MODE_SEMI).
    // fireModeList[0] is the start mode; pressing V cycles through [0 .. fireModeCount-1].
    std::array<std::uint8_t, MAX_FIRE_MODES> fireModeList = {FIRE_MODE_AUTO, FIRE_MODE_SEMI, FIRE_MODE_SEMI};
    int fireModeCount = 1;
    bool bipod = false;
    float bipodFactor = 1;            // recoil multiplier when deployed
    float fastReloadFactor = 1;       // reloadTime multiplier on every second reload
    float burstFireRateFactor = 1;    // fireRate multiplier in burst mode
    int burstCount = 3;               // rounds fired per burst trigger pull
    bool forceBurst = false;          // default fire mode is burst (e.g. Vector 2-rd hyper-burst)
    float muzzleFlashFactor = 1;
    float unarmoredDamageFactor = 1, armoredDamageFactor = 1;
    float burnDamagePerSec = 0, burnDuration = 0;
    bool fireZone = false;            // spawns lingering ground fire zone on projectile impact / gel stream
    bool akimbo = false;              // dual-wield active (two weapons, no ADS, 2x reserve)
    bool doubleSalvo = false;         // fires both barrels simultaneously (Browning 725 Double-Trigger Salvo)

    int defaultFireMode() const {
        if (fireModeCount > 0) return static_cast<int>(fireModeList[0]);
        return forceBurst ? FIRE_MODE_BURST : (automatic ? FIRE_MODE_AUTO : FIRE_MODE_SEMI);
    }
    bool canSwitchFireMode() const { return fireModeCount > 1; }
    bool hasFireMode(int mode) const {
        for (int i = 0; i < fireModeCount && i < MAX_FIRE_MODES; ++i) {
            if (static_cast<int>(fireModeList[static_cast<std::size_t>(i)]) == mode) return true;
        }
        return false;
    }
    int nextFireMode(int current) const {
        if (fireModeCount <= 0) return defaultFireMode();
        for (int i = 0; i < fireModeCount && i < MAX_FIRE_MODES; ++i) {
            if (static_cast<int>(fireModeList[static_cast<std::size_t>(i)]) == current) {
                return static_cast<int>(fireModeList[static_cast<std::size_t>((i + 1) % fireModeCount)]);
            }
        }
        return defaultFireMode();
    }
    void setFixedFireMode(int mode) {
        const std::uint8_t m = static_cast<std::uint8_t>(mode);
        fireModeList = {m, m, m};
        fireModeCount = 1;
        fireModes = false;
        automatic = (mode == FIRE_MODE_AUTO);
    }
};

// --- Player Equipment -------------------------------------------------------

// Armor: plates absorb damage before health drops.
struct ArmorValues {
    int plates = 0;              // plates that fit in the vest
    float pointsPerPlate = 0;
    int startSparePlates = 0, maxSparePlates = 0;
    float insertDuration = 0;    // seconds per plate
};

struct KnifeValues {
    float damage = 0, range = 0, lungeRange = 0, duration = 0, hitDelay = 0;
    float backstabAngle = 0; // degrees: half-angle behind enemy for backstab
    // Equipped combat knife (key 4): mobility, fast draw, LMB slash & RMB heavy stab.
    float equippedSpeedFactor = 1.15f;
    float equippedSlideFactor = 1.08f;
    float drawTime = 0.28f;
    float quickDuration = 0.34f;
    float quickHitDelay = 0.11f;
    float quickDamage = 110.0f;
    float quickRange = 2.3f;
    float heavyDuration = 0.56f;
    float heavyHitDelay = 0.17f;
    float heavyDamage = 180.0f;
    float heavyRange = 3.1f;
};

// Limited underbarrel reserve ammo (wave mode only).
struct AmmoValues {
    int grenadeLauncherReserve = 0, shotgunReserve = 0;
};

// Multi-kill streaks: bonus XP counts toward player level only.
struct StreakValues {
    float window = 2.5f; // seconds after a kill for the next kill to chain
    int xpDouble = 0, xpTriple = 0, xpQuad = 0, xpRampage = 0;
    int xpUnstoppable = 125;
    int xpDominating = 150;
    int xpMegaKill = 175;
    int xpUltraKill = 200;
    int xpMonsterKill = 250;
    int xpLudicrous = 275;
    int xpGodlike = 300;
    int xpBeyondGodlike = 325;
    int xpExtinction = 375;
    int xpApocalypse = 450;
    int xpAscended = 500;

    int xpFor(int kills) const {
        if (kills < 2) return 0;
        if (kills == 2) return xpDouble;
        if (kills == 3) return xpTriple;
        if (kills == 4) return xpQuad;
        if (kills == 5) return xpRampage;
        if (kills == 6) return xpUnstoppable;
        if (kills == 7) return xpDominating;
        if (kills == 8) return xpMegaKill;
        if (kills == 9) return xpUltraKill;
        if (kills == 10) return xpMonsterKill;
        if (kills == 11) return xpLudicrous;
        if (kills == 12) return xpGodlike;
        if (kills <= 14) return xpBeyondGodlike;
        if (kills <= 19) return xpExtinction;
        if (kills <= 24) return xpApocalypse;
        return xpAscended;
    }
};

// Medals for special kills: bonus XP (player level only) and thresholds.
struct MedalValues {
    float longshotMinDist = 50.0f;       // meters
    float closeCallMaxHp = 20.0f;        // player health
    float quickscopeMaxTime = 0.65f;     // seconds in ADS
    float quickdrawMaxTime = 2.0f;       // seconds after weapon swap
    float defusedMaxDist = 5.0f;         // meters to bomber
    float deathFromAboveMinHeight = 3.0f; // meters height above enemy
    float parkourMaxTime = 2.5f;         // seconds after mantle
    float pyroWindow = 4.0f;             // seconds between 2 fire kills
    int nightHunterKills = 5;            // kills during blackout
    std::array<int, 45> xp{};
    template <typename T>
    int xpFor(T m) const {
        const auto idx = static_cast<std::size_t>(m);
        return idx < xp.size() ? xp[idx] : 0;
    }
};

// Hand grenades: throw, bounce, and fuse.
struct HandGrenadeValues {
    float throwSpeed = 0, throwLift = 0, gravity = 0, bounce = 0, friction = 0, fuse = 0;
    int fragCount = 0, tacticalCount = 0;
};
struct FragValues {
    float damage = 0, radius = 0, selfDamageFactor = 0;
};
struct FlashValues {
    float radius = 0, blindDuration = 0, playerDuration = 0;
};
struct SmokeValues {
    float radius = 0, duration = 0, buildup = 0;
};

// --- Equipment (config/weapons.toml / config/player.toml) -------------------
struct MolotovValues {
    float damagePerSec = 48.0f, radius = 3.6f, duration = 7.0f;
    float selfDamageFactor = 0.35f, impactDamage = 35.0f;
};
struct C4Values {
    float damage = 280.0f, radius = 7.2f, throwSpeed = 10.5f;
    int maxActive = 2;
    float selfDamageFactor = 0.55f, armorFactor = 1.5f;
};
struct ClaymoreValues {
    float damage = 240.0f, radius = 5.5f, angleDeg = 60.0f;
    float triggerRange = 3.2f, triggerDelay = 0.15f, armTime = 0.6f;
    int maxActive = 2;
    float selfDamageFactor = 0.40f;
};
struct StimValues {
    float heal = 75.0f, speedFactor = 1.20f, speedDuration = 5.0f, useDuration = 0.45f;
};
struct EmpGrenadeValues {
    float radius = 8.0f, stunDuration = 1.6f, disruptDuration = 5.0f;
    float turretDamage = 260.0f, droneDamage = 180.0f, shieldOpenTime = 2.6f, fuse = 1.4f;
};
struct CryoGrenadeValues {
    float radius = 7.0f, slowDuration = 5.0f, speedFactor = 0.45f;
    float accuracyFactor = 0.55f, fireRateFactor = 0.65f, impactDamage = 15.0f, fuse = 1.5f;
};
struct ThrowingKnifeValues {
    float damage = 210.0f, headFactor = 2.2f, unarmoredFactor = 1.2f, armoredFactor = 0.85f;
    float speed = 34.0f, gravity = 13.5f, lifetime = 45.0f, pickupRadius = 1.6f;
    int maxStuck = 4;
};
struct FieldUpgradeValues {
    float cooldownAmmo = 60.0f, cooldownPlates = 75.0f;
    float cooldownMedic = 80.0f, cooldownSpecialMag = 60.0f, cooldownAdrenaline = 150.0f;
    float killBonus = 1.5f, reviveBonus = 5.0f;
    float startCharge = 1.0f, duration = 40.0f, range = 2.4f;
    int charges = 4, platesBonus = 2;
};
inline float fieldUpgradeCooldownSec(const FieldUpgradeValues& fw, FieldUpgradeKind kind) {
    float s = fw.cooldownAmmo;
    switch (kind) {
    case FieldUpgradeKind::AmmoBox: s = fw.cooldownAmmo; break;
    case FieldUpgradeKind::PlateBox: s = fw.cooldownPlates; break;
    case FieldUpgradeKind::MedicStation: s = fw.cooldownMedic; break;
    case FieldUpgradeKind::SpecialMagazine: s = fw.cooldownSpecialMag; break;
    case FieldUpgradeKind::EmergencyAdrenaline: s = fw.cooldownAdrenaline; break;
    }
    return std::max(s, 1.0f);
}

// --- Field Upgrades & Killstreaks (config/player.toml) ----------------------
struct MedicStationValues {           // [feld_sanitaeter]
    float radius = 4.5f;              // meters: green healing ring
    float duration = 19.0f;           // seconds the station stays active
    float healPerSec = 14.0f;         // HP per second inside ring (bypasses regen delay)
    float reviveFactor = 0.6f;        // revive duration multiplier inside ring
    float stationHp = 250.0f;         // explosions can destroy the station (0 = indestructible)
    float explosionDamage = 160.0f;   // explosion damage on station (at center; 0 at edge)
};
struct SpecialMagazineValues {        // [feld_spezialmagazin]
    float damageFactor = 1.37f;       // +37% damage
    float helmetPenetration = 1.0f;   // 1 = full helmet penetration
    float armorPenetration = 1.0f;    // 1 = full body armor penetration
    int magazines = 1;                // number of full special magazines
};
struct AdrenalineValues {             // [feld_adrenalin]
    float hpRatio = 0.5f;             // fraction of max health after self-revive
    float invulnerableDuration = 1.5f; // seconds of brief invulnerability afterward
    float standUpDuration = 0.6f;     // seconds of stand-up animation
};
struct JammerPulseValues {            // [ks_stoerimpuls]
    int kills = 11;
    float warningTime = 1.2f;         // seconds flyover until pulse
    float stunDuration = 1.5f;        // seconds map-wide brief stun
    float debuffDuration = 15.0f;     // seconds reduced accuracy/speed
    float accuracyFactor = 0.55f;     // enemy hit chance multiplier
    float speedFactor = 0.70f;        // enemy move speed multiplier
    float bossFactor = 0.5f;          // bosses: stun & debuff duration multiplier
};
struct NapalmValues {                 // [ks_napalm]
    int kills = 16;
    float length = 22.0f;             // meters carpet length (along look direction)
    float width = 6.0f;               // meters carpet width
    float duration = 12.0f;           // seconds burning
    float damagePerSec = 45.0f;       // burn damage per second to enemies
    float warningTime = 1.5f;         // seconds from confirm to impact
    float targetRange = 120.0f;       // meters laser range
    float playerDamageFactor = 0.0f;  // burn damage to players multiplier (0 = none)
};
struct PlayerSentryValues {           // [ks_sentry]
    int kills = 18;
    float duration = 45.0f;           // seconds active time
    int ammo = 120;                   // rounds
    float damage = 26.0f;             // damage per shot
    float fireRate = 600.0f;          // rounds per minute
    float range = 35.0f;              // meters
    float turnSpeed = 240.0f;         // degrees per second
    float spread = 1.6f;              // degrees
    float hp = 450.0f;                // enemies can target and destroy it
    float deployTime = 1.2f;          // seconds unfolding
    float placeDistance = 1.5f;       // meters in front of player
    float enemyHitClose = 0.55f;      // enemy hit chance on sentry (close, up to 10 m)
    float enemyHitDistant = 0.25f;    // ... and at max range (enemyRange)
    float enemyRange = 35.0f;         // meters: how far enemies shoot at the sentry
};
struct HunterDroneValues {            // [ks_drohnen]
    int kills = 24;
    int count = 5;
    float speed = 14.0f;              // m/s
    float blastRadius = 4.5f;         // meters
    float blastDamage = 420.0f;
    float lifetime = 25.0f;           // seconds until self-destruct
    float launchInterval = 0.35f;     // seconds between launches
    float searchRadius = 70.0f;       // meters
    float flightHeight = 1.3f;        // meters above floor when following a path
    float detonateDistance = 1.2f;    // meters: detonates this close to an enemy
    // Target priorities (higher = more important)
    float prioSniper = 5.0f, prioGrenadier = 4.0f, prioHvt = 6.0f, prioBoss = 3.0f, prioGroup = 2.0f;
};
struct JuggernautSuitValues {         // [ks_juggernaut]
    int kills = 30;
    int ammo = 450;                   // minigun rounds
    float damage = 30.0f;             // per shot
    float fireRate = 1400.0f;         // rounds per minute
    float spinupTime = 0.80f;         // seconds spin-up
    float spread = 1.8f;              // degrees
    float bonusArmor = 750.0f;        // heavy bonus armor (absorbs before plates & HP)
    float speedFactor = 0.80f;        // move speed multiplier
    float damageFactor = 0.6f;        // incoming damage multiplier
    float duration = 0.0f;            // seconds (0 = until minigun is empty)
    float equipTime = 0.8f;           // seconds equip gesture (cannot fire yet)
    float spindownTime = 0.75f;       // seconds until barrels stop spinning
    float headFactor = 2.0f;          // headshot multiplier
    float limbFactor = 0.8f;          // arms/legs multiplier
    float rangeFull = 35.0f;          // meters full damage
    float rangeMin = 80.0f;           // beyond this, minimum damage only
    float minDamageFactor = 0.6f;
    int tracerEvery = 3;              // every n-th shot spawns a tracer
};
struct K9KillstreakValues {           // [ks_k9]
    int kills = 12;
    int count = 3;                    // friendly dogs spawned on activation
    float duration = 30.0f;           // active seconds
    float hp = 140.0f;                // HP per friendly K9
    float speed = 9.6f;               // sprint speed (m/s)
    float lungeSpeed = 14.5f;         // pounce speed (m/s)
    float biteDamage = 135.0f;        // lethal bite damage (strong vs bosses too)
    float biteRange = 2.2f;           // bite contact distance (m)
    float lungeRange = 4.8f;          // pounce trigger distance (m)
    float biteCooldown = 0.85f;       // seconds between bites
    float searchRadius = 65.0f;       // target acquisition range (m)
    float enemyHitClose = 0.42f;      // enemy gunfire hit chance at close range
    float enemyHitDistant = 0.16f;    // enemy gunfire hit chance at max range
    float enemyRange = 30.0f;         // max range at which enemies shoot friendly K9s
};
struct A10StrafeValues {              // [ks_a10]
    int kills = 15;
    float length = 36.0f;             // meters corridor length
    float width = 7.0f;               // meters corridor width
    float warningTime = 1.2f;         // seconds from confirm to impact start
    float strafeDuration = 0.65f;     // seconds of 30mm cannon sweep
    float brrrtDelay = 0.35f;         // seconds after impact start for delayed GAU-8 "BRRRT!" audio
    float damagePerBurst = 210.0f;    // explosive 30mm burst damage
    float splashRadius = 4.2f;        // meters splash per impact
    float shieldArmorFactor = 1.5f;   // multiplier vs shields, armor & boss plating
    float targetRange = 140.0f;       // meters tactical map range
    float playerDamageFactor = 0.0f;  // friendly/self damage multiplier (0 = none)
};
struct KillstreakValues {
    int uavKills = 7;
    float uavDuration = 25.0f;
    int mortarKills = 14, mortarSalvos = 5;
    float mortarDuration = 1.6f, mortarWarning = 0.50f, mortarSpread = 5.2f;
    float mortarDamage = 340.0f, mortarRadius = 6.5f;
    int overdriveKills = 18;
    float overdriveDuration = 15.0f, overdriveDamageFactor = 1.30f, overdriveSpeedFactor = 1.25f;
    float overdriveFireRateFactor = 1.30f, overdriveReloadFactor = 0.70f, overdriveRecoilFactor = 0.70f;
    JammerPulseValues jammerPulse;
    PlayerSentryValues sentry;
    HunterDroneValues drones;
    NapalmValues napalm;
    JuggernautSuitValues juggernaut;
    K9KillstreakValues k9;
    A10StrafeValues a10;
};

// --- Enemies ----------------------------------------------------------------

struct RusherValues {
    float health = 0, walkSpeed = 0, runSpeed = 0;
    float damage = 0; // per pellet
    int pellets = 0;
    float fireInterval = 0, range = 0, hitClose = 0, hitDistant = 0;
    int xpKill = 0;
};

struct ArmoredValues {
    float health = 0, helmet = 0, armorFactor = 0, walkSpeed = 0;
    float damage = 0, fireRate = 0;
    int burstCount = 0;
    float burstPause = 0, hitClose = 0, hitDistant = 0, combatDistance = 0;
    int xpKill = 0;
};

// Juggernaut: extremely heavy armor, slow, loud footsteps, LMG sustained fire with cooldown and reload windows.
struct JuggernautValues {
    float health = 0, helmet = 0;
    float armorFactor = 0;     // chest and hips
    float limbFactor = 0;      // arms and legs (also armored)
    float explosionFactor = 0; // explosions
    float walkSpeed = 0, turnSpeed = 0;
    float damage = 0, fireRate = 0;
    int burstCount = 0;        // shots per burst before barrel cools down
    float spinup = 0.70f;      // seconds: audible minigun spin-up before a burst
    float cooldown = 0;        // seconds
    int belt = 0;              // rounds in belt box before reloading
    float reload = 0;          // seconds
    float hitClose = 0, hitDistant = 0, range = 0, combatDistance = 0;
    float stepHearRange = 0;   // meters: how far footsteps are audible
    int xpKill = 0;
};

// Infiltrator: very fast and silent, flanks around field of view, tactical smoke, zigzag sprint, SMG & knife.
struct InfiltratorValues {
    float health = 0, walkSpeed = 0, runSpeed = 0;
    float damage = 0, fireRate = 0;
    int burstCount = 0;
    float burstPause = 0, range = 0, hitClose = 0, hitDistant = 0;
    float flankDistance = 0;           // wide arc to the side/behind player
    float flankMaxTime = 0;            // charges directly once this close
    float knifeDamage = 0;             // stab from front or side
    float knifeBackstabDamage = 115.0f; // strong backstab from blind spot
    float knifeBackstabAngle = 75.0f;  // half-angle behind player's back (degrees)
    float knifeRange = 0, knifeWindup = 0, knifePause = 0;
    float warnDistance = 0;            // 0 = no warning cue (silent)
    float smokeDuration = 0.0f;        // seconds: 0 = disabled (Infiltrator no longer drops smoke)
    float smokeRadius = 4.2f;          // meters: smoke cloud radius
    float zigzagWidth = 2.6f;          // meters: lateral dodge width while sprinting
    float zigzagInterval = 0.75f;      // seconds between zigzag switches
    int xpKill = 0;
};

// Grenadier: direct-fire heavy grenadier (requires clear line of sight).
struct GrenadierValues {
    float health = 0, walkSpeed = 0, runSpeed = 0;
    float damage = 0, radius = 0, speed = 0, gravity = 0;
    float aimTime = 0;         // seconds from aiming to firing
    float pause = 0;           // seconds between grenades
    float rangeMin = 0, rangeMax = 0, spread = 0;
    float noSightMaxTime = 0;  // continues firing at last known position for this long
    int xpKill = 0;
};

// Sniper: very long range, aims first (scope glint), one high-damage shot, not 100% accurate.
struct SniperValues {
    float health = 0, walkSpeed = 0, runSpeed = 0;
    float sightRange = 0, damage = 0;
    float aimTime = 0;           // seconds aiming before shot (scope glint active)
    float cornerHold = 2.5f;     // seconds: holds aim progress on last corner after brief LoS loss
    float boltTime = 0;          // seconds between shots
    float hitStill = 0, hitMoving = 0, hitSprinting = 0;
    float fleeDistance = 0;      // retreats if player gets closer than this
    float holdDistance = 0;      // preferred distance from player; never advances closer on its own
    float repositionTime = 0;    // seconds without LoS before repositioning
    float penetrationFactor = 0.55f; // damage multiplier when penetrating light cover (wooden crates)
    float penetrationThickness = 1.65f; // max thickness of light cover (meters) penetrated
    int xpKill = 0;
};

// Bomber: charges screaming with raised arms and explosive vest toward the player and detonates.
struct BomberValues {
    float health = 85.0f, walkSpeed = 3.2f, runSpeed = 6.2f;
    float damage = 230.0f;       // at center; full player (150 HP + 180 armor) survives heavily wounded
    float radius = 5.2f;         // meters blast radius on self-detonation
    float deathDamage = 230.0f;  // blast damage when killed (also hits nearby enemies)
    float deathRadius = 7.5f;    // larger radius on death so nearby enemies die too
    float detonateDistance = 2.6f; // meters: triggers detonation here
    float detonateTime = 0.45f;  // seconds warning beep before explosion
    float screamDistance = 28.0f; // meters: screams when charging within this range
    float screamPause = 3.2f;    // seconds between battle cries
    int xpKill = 220;
};

// Shieldbearer (Breacher): advances slowly behind a large ballistic shield with a pistol.
struct ShieldbearerValues {
    float health = 160.0f;
    float windowHp = 90.0f;          // durability of the glass viewport in the shield
    float walkSpeed = 1.65f;         // m/s (slower than a soldier; never sprints)
    float turnSpeed = 115.0f;        // degrees/s (limited so player can flank)
    float shieldApFactor = 0.25f;    // reduced penetration for heavy AP ammo
    float explosionFactor = 0.55f;   // attenuation for frontal explosions
    float staggerExplosion = 2.2f;   // seconds guard broken after an explosion
    float staggerFlash = 2.6f;       // seconds guard broken after flashbang
    float damage = 10.0f;            // pistol damage per shot
    float fireRate = 240.0f;         // rounds per minute
    int burstCount = 4;              // shots per burst
    float burstPause = 1.35f;        // seconds between bursts
    float hitClose = 0.52f;          // hit chance at 5 m
    float hitDistant = 0.14f;        // hit chance at max range
    float range = 26.0f;             // meters: pistol combat range
    float combatDistance = 4.5f;     // meters: advances up to this distance
    int xpKill = 300;
};

// Pyro: area control in heat-protective suit with flamethrower, incendiary grenades & destructible back tank.
struct PyroValues {
    float health = 1000.0f;
    float armorFactor = 0.75f;
    float explosionFactor = 0.70f;
    float walkSpeed = 1.9f;
    float runSpeed = 3.2f;
    float turnSpeed = 155.0f;
    float flameDamagePerSec = 44.0f;
    float flameRange = 11.5f;
    float flameAngle = 22.0f;
    float flameDuration = 3.4f;
    float flamePause = 1.8f;
    float flameFieldInterval = 1.1f;
    float fireFieldRadius = 2.6f;
    float fireFieldDuration = 6.0f;
    float fireFieldDamagePerSec = 26.0f;
    float incendiaryDistMin = 9.0f;
    float incendiaryDistMax = 30.0f;
    float incendiaryPause = 6.5f;
    float incendiarySpeed = 18.0f;
    float tankHp = 160.0f;
    float tankExplosionDamage = 380.0f;
    float tankSplashDamage = 140.0f;
    float tankSplashRadius = 6.5f;
    float tankStagger = 2.8f;
    float backupDamage = 11.0f;
    float backupFireRate = 260.0f;
    int backupBurst = 4;
    float backupPause = 1.4f;
    float backupHitClose = 0.42f;
    float backupHitDistant = 0.12f;
    float backupRange = 26.0f;
    int xpKill = 850;
};

// Phantom: highly mobile assassin with 3-shuriken burst, zigzag charge & teleport-katana counter.
struct PhantomValues {
    float health = 680.0f;
    float walkSpeed = 3.4f;
    float runSpeed = 6.2f;
    float turnSpeed = 420.0f;
    float zigzagWidth = 3.0f;
    float zigzagInterval = 0.55f;
    int shurikenCount = 3;
    float shurikenBurstInterval = 0.16f;
    float shurikenSpread = 1.4f;
    float shurikenDamage = 24.0f;
    float shurikenSpeed = 34.0f;
    float shurikenGravity = 1.8f;
    float shurikenPause = 1.35f;
    float shurikenRange = 36.0f;
    float teleportCooldown = 11.0f;
    float teleportBehindDist = 1.75f;
    float smokeDuration = 6.5f;
    float smokeRadius = 4.0f;
    float stunDuration = 0.50f;
    float katanaWindup = 0.32f;
    float katanaDuration = 0.65f;
    float katanaDamage = 135.0f;
    float katanaRange = 2.9f;
    float katanaPause = 1.6f;
    int xpKill = 900;
};

// Technician / Engineer: gadgets, up to 3 sentry guns with red target laser, shield drone & EMP.
struct TechnicianValues {
    float health = 850.0f;
    float walkSpeed = 2.1f;
    float runSpeed = 3.8f;
    float turnSpeed = 240.0f;
    float combatDistance = 14.0f;
    float damage = 10.0f;
    float fireRate = 520.0f;
    int burstCount = 5;
    float burstPause = 1.45f;
    float hitClose = 0.36f;
    float hitDistant = 0.10f;
    float range = 32.0f;
    float droneHp = 140.0f;
    float droneShieldFactor = 0.55f;
    float droneRegenPerSec = 14.0f;
    float droneExplosionDamage = 240.0f;
    float droneExplosionRadius = 4.0f;
    float droneStagger = 3.0f;
    int sentryMax = 3;
    float sentryHp = 130.0f;
    float sentryDeployDuration = 0.85f;
    float sentryCooldown = 9.0f;
    float sentryDamage = 7.0f;
    float sentryFireRate = 420.0f;
    float sentryRange = 26.0f;
    float sentryTurnSpeed = 190.0f;
    float sentryLockTime = 0.65f;
    float sentryPrioFactor = 0.55f;
    float sentryHitClose = 0.44f;
    float sentryHitDistant = 0.14f;
    float empCooldown = 10.5f;
    float empRangeMin = 6.0f;
    float empRangeMax = 28.0f;
    float empRadius = 8.0f;
    float empDuration = 6.0f;
    float empFuse = 1.6f;
    float empDamage = 25.0f;
    float empArmorDamage = 55.0f;
    float empShockDuration = 1.8f;
    float empShockSpeedFactor = 0.72f;
    float empSentryFactor = 0.50f;
    int xpKill = 900;
};

// BIG BOSS: Commander VEX (appears every 10 waves as a dedicated boss wave).
struct CommanderVexValues {
    float health = 4500.0f;
    float armorFactor = 0.65f;
    float limbFactor = 0.80f;
    float explosionFactor = 0.70f;
    float headFactor = 1.65f;
    float phase2Threshold = 0.66f;
    float phase3Threshold = 0.33f;
    float walkSpeed = 2.8f;
    float phase2Speed = 4.0f;
    float phase3Speed = 5.0f;
    float turnSpeed = 180.0f;
    float sightRange = 65.0f;
    float combatDistance = 16.0f;
    float landingDuration = 1.6f;
    float landingHeight = 18.0f;
    float landingRadius = 7.0f;
    float landingDamage = 35.0f;
    float damage = 14.0f;
    float fireRate = 480.0f;
    int burstCount = 5;
    float burstPause = 1.6f;
    float hitClose = 0.68f;
    float hitDistant = 0.32f;
    float range = 55.0f;
    float laserCharge = 1.1f;
    float laserDamage = 45.0f;
    float laserCooldown = 9.0f;
    float laserRange = 60.0f;
    float mortarCooldown = 11.0f;
    int mortarCount = 3;
    float mortarWarning = 1.8f;
    float mortarRadius = 4.5f;
    float mortarDamage = 45.0f;
    float flareCooldown = 18.0f;
    float rocketCharge = 1.2f;
    float rocketDamage = 48.0f;
    float rocketRadius = 4.5f;
    float rocketCooldown = 8.5f;
    int rocketCount = 3;
    float shieldMax = 3600.0f;
    float shieldRegenPerSec = 0.0f;
    float overloadCooldown = 14.0f;
    float overloadShockDamage = 35.0f;
    float overloadRadius = 6.0f;
    float blackoutDuration = 15.0f;
    float blackoutCooldown = 24.0f;
    float napalmCooldown = 12.0f;
    float napalmDuration = 6.5f;
    float napalmDps = 22.0f;
    float napalmLength = 12.0f;
    float napalmWidth = 2.4f;
    float jumpCooldown = 11.0f;
    float jumpDuration = 0.9f;
    float jumpDamage = 40.0f;
    float jumpRadius = 5.5f;
    float moduleRocketsHp = 550.0f;
    float moduleLeftHp = 500.0f;
    float moduleRightHp = 500.0f;
    float moduleArmorHp = 800.0f;
    float moduleBreakBonusDamage = 250.0f;
    float moduleStagger = 2.2f;
    float bodyguardHpFactor = 0.55f;
    float overdriveCooldownFactor = 0.68f;
    int xpKill = 3500;
    int xpHeadshot = 500;
    int teamBonusXp = 1500;
    int buffWaves = 2;
    float buffDamageFactor = 1.25f;
    float buffSpeedFactor = 1.20f;
    float buffFireRateFactor = 1.20f;
    float buffReloadFactor = 0.78f;
};

// Enemy K9 Dog: fast agile quadruped, low compact hitbox, zigzag approach & lethal melee lunge/bite.
struct K9Values {
    float health = 60.0f;
    float walkSpeed = 4.2f;
    float runSpeed = 9.0f;
    float turnSpeed = 540.0f;
    float biteDamage = 40.0f;
    float biteRange = 2.1f;
    float lungeRange = 4.6f;
    float lungeSpeed = 13.5f;
    float lungeDuration = 0.28f;
    float biteCooldown = 1.15f;
    float zigzagWidth = 1.8f;
    float zigzagInterval = 0.52f;
    float barkRange = 28.0f;
    float barkInterval = 2.8f;
    int xpKill = 160;
};

// How enemies notice you (sight and hearing).
struct PerceptionValues {
    float detectClose = 0, detectDistant = 0;    // seconds to spot (10 m / sight range)
    float detectCrouched = 0, detectStill = 0;   // multiplier when crouched / standing still
    float laserFactor = 0, laserViewAngle = 0;
    float hearRangeShot = 0, hearRangeSprint = 0, hearRangeWalk = 0, hearRangeCrouch = 0, hearRangeExplosion = 0;
    float searchRadius = 0, contactDelay = 0;
    float flashlightRange = 0, flashlightAngle = 0, flashlightMax = 0, flashlightHitFactor = 0;
};

// How enemies fight (cover, flanking).
struct BehaviorValues {
    float coverRadius = 0, flankChance = 0;
    float peekMin = 0, peekMax = 0, hideMin = 0, hideMax = 0;
    float searchAfterContact = 0; // seconds at last known position before searching further
};

struct EnemyGrenadeValues {
    float damage = 0, radius = 0, fuse = 0, throwMin = 0, throwMax = 0;
    float cooldown = 0, globalInterval = 0, hiddenDelay = 0;
};

// What enemies drop.
struct LootValues {
    float plateChance = 0, magChance = 0, lifetime = 0;
    float rareChance = 0.06f, epicChance = 0.03f, legendaryChance = 0.012f;
    float buffDuration = 45.0f, damageBuffFactor = 1.25f, speedBuffFactor = 1.20f, reloadBuffFactor = 0.80f;
};

// --- Wave Mode (config/waves.toml) ------------------------------------------

struct WaveValues {
    float prepTime = 0, intermission = 0;
    int startEnemies = 0, enemiesPerWave = 0;
    int maxActive = 0, maxActiveLate = 0, lateFromWave = 0;
    int rusherFromWave = 0;
    float rusherRatio = 0;
    int armoredFromWave = 0, armoredEvery = 0;
    int juggernautFromWave = 0, juggernautEvery = 0, juggernautMax = 0;
    int infiltratorFromWave = 0, infiltratorEvery = 0, infiltratorMax = 0;
    int grenadierFromWave = 0, grenadierEvery = 0, grenadierMax = 0;
    int sniperFromWave = 0, sniperEvery = 0, sniperMax = 0;
    int bomberFromWave = 0, bomberEvery = 0, bomberMax = 0;
    int shieldbearerFromWave = 0, shieldbearerEvery = 0, shieldbearerMax = 0;
    int pyroFromWave = 6, pyroEvery = 5, pyroMax = 2;
    int phantomFromWave = 7, phantomEvery = 5, phantomMax = 2;
    int technicianFromWave = 6, technicianEvery = 5, technicianMax = 2;
    int k9FromWave = 3, k9Every = 2, k9Max = 4;
    float spawnInterval = 0, minSpawnDistance = 0;
    int checkpointEvery = 0, bonusXp = 0;
    // v4.0 Horde Escalation (optional in waves.toml; defaults match Operation Fortress spec)
    int maxActiveEarlySolo = 16;
    int maxActiveEarlyCoop = 20;
    int maxActiveMidSolo = 28;
    int maxActiveMidCoop = 36;
    int midFromWave = 3;
    int maxActiveLateSolo = 45;
    int maxActiveLateCoop = 56;
    int squadBurstFromWave = 3;
    int squadBurstMin = 2;
    int squadBurstMax = 4;
    float antiCampHoldSec = 6.5f;
    float antiCampDist = 32.0f;
};

struct BarrelValues {
    float health = 0, radius = 0, damage = 0, chainDelay = 0;
};

// Wave Risk ("Double or Nothing", config/waves.toml [wellen_risiko]).
struct WaveRiskValues {
    int fromWave = 2;
    int everyWaves = 1;
    int extraSpecialists = 3;
    float specialistsXpBonus = 0.50f;
    float aggressiveSpeedFactor = 1.25f;
    float aggressiveReactionFactor = 0.70f;
    float aggressiveXpBonus = 0.35f;
    float noRegenDamageFactor = 1.15f;
    float noRegenXpBonus = 0.60f;
};

// Special Waves (config/waves.toml [spezial_wellen]).
struct SpecialWaveValues {
    int fromWave = 3;
    int everyWaves = 3;
    float blackoutSightFactor = 0.72f;
    float blackoutXpBonus = 0.25f;
    float ambushRusherRatio = 0.65f;
    float ambushSpawnFactor = 0.65f;
    float ambushXpBonus = 0.30f;
    float juggernautXpBonus = 0.40f;
};

// Mid-Wave Mini Contracts (config/waves.toml [mini_mission]).
struct MiniContractValues {
    int fromWave = 2;
    int everyWaves = 2;
    float startDelaySec = 12.0f;
    float duration = 45.0f;
    float hvtHpFactor = 1.50f;
    int hvtXp = 400;
    bool supplyCrateEnabled = false;
    float supplyHoldDuration = 2.5f;
    int supplyXp = 450;
};

// Hardcore Mode (config/waves.toml [hardcore]).
struct HardcoreValues {
    float playerHpFactor = 0.50f;
    float playerArmorFactor = 0.50f;
    float playerDamageFactor = 1.60f;
    float enemyDamageFactor = 1.75f;
    bool noRegen = true;
    float xpBonus = 2.00f;
    bool friendlyFire = true;
    float friendlyFireFactor = 0.50f;
};

// Boss Waves (config/waves.toml [boss_wave]).
struct BossWaveValues {
    int fromWave = 10;
    int everyWaves = 10;
    float hpGrowthPerBoss = 0.25f;
    float coopHpFactorPerPlayer = 0.50f;
    float coopShieldModuleFactorPerPlayer = 0.50f; // shield, modules, module-break bonus & bodyguard HP
    int coopReinforcePerPlayer = 1;                // VEX reinforcements: extra enemies per additional player
    int reinforcePerSquad = 3;
    float startDelay = 1.5f;

    // VEX co-op offensive scaling curve (Solo players <= 1 -> t = 0.0; front-loaded 2 -> cap players -> t = 1.0)
    float coopOffenseTwoPlayerShare = 0.43f;
    int coopOffenseCapPlayers = 6;

    // VEX main gun (heavy MG) co-op scaling at t = 1.0
    float coopGunDamageMaxBonus = 0.45f;
    float coopGunHitMaxBonus = 0.30f;
    float coopGunMovePenaltyReductionMax = 0.45f;
    float coopGunFireRateMaxBonus = 0.35f;
    int coopGunBurstExtraMax = 3;
    float coopGunPauseMaxReduction = 0.45f;

    // VEX special abilities & mobility co-op scaling at t = 1.0
    float coopAbilityDamageMaxBonus = 0.65f;
    float coopAbilityCooldownMaxReduction = 0.35f;
    float coopGlobalPauseMaxReduction = 0.50f;
    float coopTelegraphMaxReduction = 0.25f;
    float coopRocketSpeedMaxBonus = 0.45f;
    float coopMoveSpeedMaxBonus = 0.22f;
    float coopTurnSpeedMaxBonus = 0.65f;

    // VEX co-op bodyguard pressure & concurrent living caps (2-3p / 4-6p / 7-10p)
    float coopBodyguardPhase1Delay = 4.5f;
    int coopBodyguardCapSmall = 1;
    int coopBodyguardCapMedium = 2;
    int coopBodyguardCapLarge = 3;
};

// Co-op Revive Protection & Teamplay Rewards (config/player.toml [coop]).
struct CoopValues {
    float reviveShieldDuration = 3.0f;
    float reviveShieldFactor = 0.50f;
    float assistMinDamageRatio = 0.25f;
    int assistXp = 40;
    float saviorWindow = 4.0f;
    int saviorXp = 60;
    int medicXp = 75;
};

// PvP Rules, TTK Scaling & 1v1 Duel Parameters (config/pvp.toml).
struct PvpValues {
    // [general]
    float maxHealth = 100.0f;
    bool autoHeal = false;
    bool armorEnabled = false;
    bool killstreaksEnabled = false;
    bool fieldEnabled = false;
    int lethalCount = 1;
    int tacticalCount = 1;
    float stimHeal = 40.0f;
    float compassShotDuration = 1.5f;
    float nametagMaxDistance = 40.0f;

    // [duel_1v1]
    int roundsToWin = 7;
    float freezeTime = 3.0f;
    float roundTime = 60.0f;
    float overtimeTime = 15.0f;
    float captureTime = 3.0f;
    float roundEndTime = 3.0f;
    float matchEndTime = 6.0f;
    int mirrorSwapRounds = 2;

    // [damage]
    float globalFactor = 1.0f;
    float headFactorCap = 1.55f;
    float limbFactor = 0.85f;
    float sniperBodyDamage = 105.0f;
    float sniperLimbDamage = 78.0f;
    float crossbowBodyDamage = 105.0f;
    float crossbowLimbDamage = 75.0f;
    float shotgunPelletFactor = 0.72f;
    float akimboDamageFactor = 0.75f;
    float fragDamage = 115.0f;
    float c4Damage = 130.0f;
    float molotovDpsFactor = 0.85f;
    float knifeFrontDamage = 65.0f;
    float knifeBackstabDamage = 120.0f;
    float knifeHeavyDamage = 120.0f;

    // [xp]
    int killXp = 200;
    int headshotBonusXp = 50;
    int roundWinXp = 100;
    int matchWinXp = 500;
};

struct OverdriveValues {
    bool loaded = false;
    // [general]
    int fromWave = 7;
    int voteEveryWaves = 5;
    float voteDuration = 20.0f;
    float evacDuration = 45.0f;
    float evacZoneRadius = 8.5f;
    int doubleMutatorFromWave = 13;
    int evacXpBase = 1500;
    int evacXpStep = 1500;
    int upgradeEveryWaves = 3;
    float upgradePickDuration = 15.0f;
    int crateEveryMin = 2;
    int crateEveryMax = 3;
    float crateRouletteDuration = 2.0f;
    float duelDuration = 30.0f;
    // [mutators]
    float toxicFogHeight = 1.0f;
    float toxicFogGrace = 6.0f;
    float toxicFogDps = 18.0f;
    float rouletteInterval = 20.0f;
    int rouletteKills = 4;
    float chainRadius = 5.5f;
    float chainDamage = 165.0f;
    int oneshotPlayerHits = 3;
    float bloodlustDrainDps = 8.0f;
    float bloodlustKillHealShare = 0.25f;
    float bloodlustSpeedBonus = 0.30f;
    float bloodlustSpeedDuration = 4.0f;
    float artilleryInterval = 4.0f;
    float artilleryWarning = 1.8f;
    float artilleryRadius = 5.5f;
    float artilleryDamage = 120.0f;
    // [events]
    float overchargeDuration = 15.0f;
    float overchargeSpawnFactor = 2.0f;
    float turboDuration = 20.0f;
    float turboSpeedFactor = 1.60f;
    float miniDuration = 15.0f;
    int miniCount = 14;
    float miniScale = 0.62f;
    float miniSpeedFactor = 1.15f;
    // [upgrades]
    float multishotSpreadDeg = 1.8f;
    float chainLightningRadius = 7.0f;
    float chainLightningDmgT1 = 45.0f;
    float chainLightningDmgT2 = 70.0f;
    float chainLightningDmgT3 = 100.0f;
    float endlessRushWindow = 3.0f;
    float endlessRushRofT1 = 0.10f;
    float endlessRushRofT2 = 0.15f;
    float endlessRushRofT3 = 0.20f;
    float fireTrailDpsT1 = 25.0f;
    float fireTrailDpsT2 = 40.0f;
    float fireTrailDpsT3 = 60.0f;
    float fireTrailDurationT1 = 3.0f;
    float fireTrailDurationT2 = 4.5f;
    float fireTrailDurationT3 = 6.0f;
    float emergencyNukeCooldown = 6.0f;
    float emergencyNukeRadiusT1 = 8.0f;
    float emergencyNukeRadiusT2 = 10.0f;
    float emergencyNukeRadiusT3 = 12.0f;
    float emergencyNukeDmgT1 = 160.0f;
    float emergencyNukeDmgT2 = 240.0f;
    float emergencyNukeDmgT3 = 340.0f;
    float kamikazeDmgT1 = 120.0f;
    float kamikazeDmgT2 = 175.0f;
    float kamikazeDmgT3 = 240.0f;
    float vampireArmorT1 = 0.20f;
    float vampireArmorT2 = 0.30f;
    float vampireArmorT3 = 0.40f;
    int clusterCountT1 = 3;
    int clusterCountT2 = 4;
    int clusterCountT3 = 5;
    float focusFireMultT1 = 3.0f;
    float focusFireMultT2 = 3.5f;
    float focusFireMultT3 = 4.0f;
    float focusFireBlastDmg = 140.0f;
    float medicNovaRadiusT1 = 6.0f;
    float medicNovaRadiusT2 = 8.0f;
    float medicNovaRadiusT3 = 10.0f;
    float medicNovaDmgT1 = 120.0f;
    float medicNovaDmgT2 = 180.0f;
    float medicNovaDmgT3 = 250.0f;
    float sacrificeRofT1 = 0.50f;
    float sacrificeRofT2 = 0.75f;
    float sacrificeRofT3 = 1.00f;
    // [mystery_crate]
    float jackpotChance = 0.60f;
    float godModeDuration = 20.0f;
    float godModeSpeedFactor = 2.0f;
    float aggroDuration = 15.0f;
    float selfishFlashDuration = 1.0f;
    float selfishHudDisruptDuration = 15.0f;
    float peaShooterDuration = 20.0f;
    int clownBomberCount = 3;
    int clownMiniRusherCount = 6;
    // [duels]
    int soloTargetMelee = 5;
    int soloTargetHeadshot = 6;
    int soloTargetExplosive = 5;
    int soloTargetParkour = 5;
    int soloTargetUntouchable = 8;
    float crownDamageBonus = 0.15f;
    float crownRofBonus = 0.15f;
    float vexModeDuration = 30.0f;
    float vexModeArmor = 500.0f;
    float nukeWaveClearShare = 0.90f;
    float nukeVexHpShare = 0.40f;
};

// --- Operation Fortress (config/fortress.toml) ------------------------------
struct StructureValues {
    int costT1 = 500, costT2 = 400, costT3 = 550, costLv4 = 750, costLv5 = 1200, costLv6 = 1800;
    float hpT1 = 650.0f, hpT2 = 1050.0f, hpT3 = 1550.0f;
    float damageT1 = 30.0f, damageT2 = 45.0f, damageT3 = 65.0f;
    float fireRateT1 = 2.0f, fireRateT2 = 2.5f, fireRateT3 = 3.0f;
    float range = 25.0f;
    float splashRadius = 0.0f;
    float branchAHpMult = 1.10f, branchADmgMult = 1.25f, branchARofMult = 1.15f, branchASpecial = 1.0f;
    float branchBHpMult = 1.10f, branchBDmgMult = 1.25f, branchBRofMult = 1.15f, branchBSpecial = 1.0f;

    int costForTier(int tier) const {
        switch (tier) {
        case 1: return costT1;
        case 2: return costT2;
        case 3: return costT3;
        case 4: return costLv4;
        case 5: return costLv5;
        case 6: return costLv6;
        default: return 0;
        }
    }
    int upgradeCost(int currentTier) const {
        if (currentTier < 1 || currentTier >= static_cast<int>(FORTRESS_MAX_TIER)) return 0;
        return costForTier(currentTier + 1);
    }
    int totalInvestedCost(int tier) const {
        int total = 0;
        const int clamped = tier > static_cast<int>(FORTRESS_MAX_TIER) ? static_cast<int>(FORTRESS_MAX_TIER) : tier;
        for (int t = 1; t <= clamped; ++t) total += costForTier(t);
        return total;
    }
    float hpFor(int tier, Tier3Branch branch) const {
        float base = hpT1;
        if (tier == 2) base = hpT2;
        else if (tier == 3) base = hpT3;
        else if (tier == 4) base = hpT3 + 0.55f * (hpT3 - hpT2);
        else if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER)) base = hpT3 + 1.10f * (hpT3 - hpT2);
        if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER)) {
            if (branch == Tier3Branch::PathA) base *= branchAHpMult;
            else if (branch == Tier3Branch::PathB) base *= branchBHpMult;
        }
        if (tier >= static_cast<int>(FORTRESS_MASTERY_TIER)) base *= 1.25f;
        return base;
    }
    float damageFor(int tier, Tier3Branch branch) const {
        float base = damageT1;
        if (tier == 2) base = damageT2;
        else if (tier == 3) base = damageT3;
        else if (tier == 4) base = damageT3 + 0.45f * (damageT3 - damageT2);
        else if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER)) base = damageT3 + 0.90f * (damageT3 - damageT2);
        if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER)) {
            if (branch == Tier3Branch::PathA) base *= branchADmgMult;
            else if (branch == Tier3Branch::PathB) base *= branchBDmgMult;
        }
        if (tier >= static_cast<int>(FORTRESS_MASTERY_TIER)) base *= 1.25f;
        return base;
    }
    float fireRateFor(int tier, Tier3Branch branch) const {
        float base = fireRateT1;
        if (tier == 2) base = fireRateT2;
        else if (tier == 3) base = fireRateT3;
        else if (tier == 4) base = fireRateT3 + 0.35f * (fireRateT3 - fireRateT2);
        else if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER)) base = fireRateT3 + 0.70f * (fireRateT3 - fireRateT2);
        if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER)) {
            if (branch == Tier3Branch::PathA) base *= branchARofMult;
            else if (branch == Tier3Branch::PathB) base *= branchBRofMult;
        }
        if (tier >= static_cast<int>(FORTRESS_MASTERY_TIER)) base *= 1.15f;
        return base;
    }
};

struct FortressValues {
    bool loaded = false;
    // [economy]
    int startCash = 850;
    int killSoldier = 25;
    int killRusher = 28;
    int killArmored = 50;
    int killSpecialist = 60;
    int killK9 = 20;
    int killMiniboss = 200;
    int killVex = 1000;
    int headshotBonus = 10;
    int waveClearBase = 120;
    int waveClearPerWave = 30;
    int hvtBonus = 220;
    float turretKillCashScale = 0.50f;
    float bleedoutPenaltyRatio = 0.20f;
    int tacticalBreakWave = 1;
    float tacticalBreakSec = 30.0f;
    float readyCountdownSec = 3.0f;
    float sellRefundRatio = 0.50f;
    float repairCostRatio = 0.35f;
    float rebuildCooldownSec = 3.0f;
    float loadoutDropDuration = 90.0f;
    int victoryWave = 20;
    int victoryBonusXp = 2500;
    // [shop]
    int loadoutDropCost = 1500;
    std::array<int, FORTRESS_OVERCLOCK_MAX> overclockCost{1500, 3000, 5500};
    std::array<float, FORTRESS_OVERCLOCK_MAX> overclockDmg{1.25f, 1.55f, 1.90f};
    std::array<float, FORTRESS_OVERCLOCK_MAX> overclockMag{1.20f, 1.40f, 1.65f};
    std::array<float, FORTRESS_OVERCLOCK_MAX> overclockReload{0.90f, 0.80f, 0.70f};
    std::array<int, FORTRESS_K9_PACK_MAX> k9Cost{1200, 2200, 3500, 5000};
    std::array<int, FORTRESS_K9_PACK_MAX> k9Count{1, 2, 3, 4};
    std::array<float, FORTRESS_K9_PACK_MAX> k9Hp{160.0f, 210.0f, 270.0f, 340.0f};
    std::array<float, FORTRESS_K9_PACK_MAX> k9Dmg{135.0f, 175.0f, 220.0f, 280.0f};
    int ksUavCost = 900;
    int ksMortarCost = 1400;
    int ksA10Cost = 1800;
    int ksNapalmCost = 2000;
    int ksJuggernautCost = 3500;
    int emergencyRepairCost = 1000;
    int overchargeNextWaveCost = 1500;
    float overchargeDamageFactor = 1.25f;
    float overchargeFireRateFactor = 1.25f;
    // [sectors]
    std::array<int, FORTRESS_SECTOR_COUNT> sectorUnlockWaves{3, 7, 11, 15};
    float mainBaseHpMax = 6000.0f;
    float baseHpMax = 4000.0f;
    float baseWaveRegenFraction = 0.12f;
    int baseFlawlessBonus = 150;
    std::array<int, FORTRESS_SECTOR_COUNT> sectorCosts{1200, 2000, 2500, 3500};
    int sectorContributeStep = 400;
    // [horde]
    int hordeStartEnemies = 18;
    int hordeEnemiesPerWave = 6;
    float hordeCoopScalePerPlayer = 0.35f;
    float hordeSpawnIntervalScale = 0.70f;
    float hordeEnemyHpScale = 0.65f;
    float hordeBossHpScale = 0.85f;
    float hordeEnemyBaseDmgScale = 0.65f;
    // [structures.<id>] indexed by static_cast<int>(StructureKind) - 1 (0..13)
    std::array<StructureValues, STRUCTURE_KIND_COUNT> structures{};

    int sectorUnlockWave(int sectorId) const {
        if (sectorId < 0 || sectorId >= FORTRESS_SECTOR_COUNT) return 0;
        return sectorUnlockWaves[static_cast<std::size_t>(sectorId)];
    }
    int sectorCost(int sectorId) const {
        if (sectorId < 0 || sectorId >= FORTRESS_SECTOR_COUNT) return 0;
        return sectorCosts[static_cast<std::size_t>(sectorId)];
    }
    int overclockNextCost(int currentLevel) const {
        if (currentLevel < 0 || currentLevel >= FORTRESS_OVERCLOCK_MAX) return 0;
        return overclockCost[static_cast<std::size_t>(currentLevel)];
    }
    float overclockDmgFactor(int level) const {
        if (level <= 0) return 1.0f;
        const int idx = level > FORTRESS_OVERCLOCK_MAX ? FORTRESS_OVERCLOCK_MAX - 1 : level - 1;
        return overclockDmg[static_cast<std::size_t>(idx)];
    }
    float overclockMagFactor(int level) const {
        if (level <= 0) return 1.0f;
        const int idx = level > FORTRESS_OVERCLOCK_MAX ? FORTRESS_OVERCLOCK_MAX - 1 : level - 1;
        return overclockMag[static_cast<std::size_t>(idx)];
    }
    float overclockReloadFactor(int level) const {
        if (level <= 0) return 1.0f;
        const int idx = level > FORTRESS_OVERCLOCK_MAX ? FORTRESS_OVERCLOCK_MAX - 1 : level - 1;
        return overclockReload[static_cast<std::size_t>(idx)];
    }
    int k9NextCost(int currentLevel) const {
        if (currentLevel < 0 || currentLevel >= FORTRESS_K9_PACK_MAX) return 0;
        return k9Cost[static_cast<std::size_t>(currentLevel)];
    }
    int k9CountForLevel(int level) const {
        if (level <= 0) return 0;
        const int idx = level > FORTRESS_K9_PACK_MAX ? FORTRESS_K9_PACK_MAX - 1 : level - 1;
        return k9Count[static_cast<std::size_t>(idx)];
    }
    float k9HpForLevel(int level) const {
        if (level <= 0) return 140.0f;
        const int idx = level > FORTRESS_K9_PACK_MAX ? FORTRESS_K9_PACK_MAX - 1 : level - 1;
        return k9Hp[static_cast<std::size_t>(idx)];
    }
    float k9DmgForLevel(int level) const {
        if (level <= 0) return 135.0f;
        const int idx = level > FORTRESS_K9_PACK_MAX ? FORTRESS_K9_PACK_MAX - 1 : level - 1;
        return k9Dmg[static_cast<std::size_t>(idx)];
    }
    int shopKillstreakCost(KillstreakKind kind) const {
        switch (kind) {
        case KillstreakKind::Uav: return ksUavCost;
        case KillstreakKind::MortarStrike: return ksMortarCost;
        case KillstreakKind::A10Strafe: return ksA10Cost;
        case KillstreakKind::Napalm: return ksNapalmCost;
        case KillstreakKind::JuggernautSuit: return ksJuggernautCost;
        default: return 0;
        }
    }
    const StructureValues& structure(StructureKind kind) const {
        const int idx = static_cast<int>(kind) - 1;
        if (idx < 0 || idx >= STRUCTURE_KIND_COUNT) return structures[0];
        return structures[static_cast<std::size_t>(idx)];
    }
};

struct SoldierValues {
    float health = 0, walkSpeed = 0, runSpeed = 0;
    float sightRange = 0, sightAngle = 0, closeRange = 0;
    float reactionTime = 0, forgetDelay = 0, turnSpeed = 0;
    float damage = 0, fireRate = 0;
    int burstCount = 0;
    float burstPause = 0;
    float hitClose = 0, hitDistant = 0, hitMoving = 0;
    int count = 0;
    float respawnDelay = 0;
    int xpKill = 0, xpHeadshot = 0;
};

// Shooting range dummies: stand still and pop back up after a short delay.
struct DummyValues {
    float health = 0;
    float armorFactor = 0; // armored dummy: head and body damage multiplied by this
    float respawnDelay = 0;
};

// --- Perks (config/perks.toml) ----------------------------------------------
// Passive abilities selected in the loadout.
// Relative values work like attachments (-0.25 = 25% less); integers are added.
// slot: 0 = Mobility, 1 = Equipment, 2 = Survival.
const char* perkSlotName(int slot);
inline constexpr std::array<int, WEAPON_COUNT> emptySpecialReserveBonuses() {
    std::array<int, WEAPON_COUNT> a{};
    a.fill(-1);
    return a;
}

struct PerkValues {
    std::string id, name, description;
    int unlockLevel = 1;
    // Which slot the perk belongs to: 1 to 3 (as in perks.toml). 0 = fits any slot.
    int slot = 0;
    float reloadTime = 0, sprintToFire = 0, plateInsert = 0, stepHearRange = 0;
    float regenDelay = 0, lootChance = 0, reviveDuration = 0;
    int fragGrenades = 0, tacticalGrenades = 0, vestPlates = 0;
    int reserveMags = 0, reserveShotgunShells = 0;
    // Gunsmith perk: 3rd weapon slot (special weapon) + bonus reserve per special weapon
    bool thirdWeaponSlot = false;
    int reserveSpecial = 0; // default bonus if no per-weapon override is set
    std::array<int, WEAPON_COUNT> reserveSpecialWeapon = emptySpecialReserveBonuses(); // -1 = use default
    // v4.0 Operation Fortress perks (10 new perks)
    float sprintSpeed = 0.0f;
    float slideSpeed = 0.0f;
    float adsMoveSpeed = 0.0f;
    float swapTime = 0.0f;
    float throwTime = 0.0f;
    float repairCost = 0.0f;
    float structureHp = 0.0f;
    float cashBonus = 0.0f;
    int killstreakDiscount = 0;
    float shopStreakDiscount = 0.0f;
    float k9Hp = 0.0f;
    float k9Damage = 0.0f;
    float k9Speed = 0.0f;
    float explosiveDamage = 0.0f;
    float killHeal = 0.0f;
    float headshotKillHeal = 0.0f;
    float explosiveResist = 0.0f;

    int reserveSpecialFor(WeaponClass weaponClass) const {
        const std::size_t idx = static_cast<std::size_t>(weaponClass);
        if (idx < reserveSpecialWeapon.size() && reserveSpecialWeapon[idx] >= 0) return reserveSpecialWeapon[idx];
        return reserveSpecial;
    }
};

// Combined effect of all equipped perks.
struct PerkEffect {
    float reloadFactor = 1, sprintToFireFactor = 1, plateFactor = 1, stepHearFactor = 1;
    float regenFactor = 1, lootFactor = 1, reviveFactor = 1;
    int fragGrenades = 0, tacticalGrenades = 0, vestPlates = 0;
    int reserveMags = 0, reserveShotgunShells = 0;
    bool thirdWeaponSlot = false;
    int reserveSpecial = 0;
    std::array<int, WEAPON_COUNT> reserveSpecialWeapon{};
    // v4.0 Operation Fortress perk effects
    float sprintSpeedFactor = 1.0f;
    float slideSpeedFactor = 1.0f;
    float adsMoveSpeedFactor = 1.0f;
    float swapTimeFactor = 1.0f;
    float throwTimeFactor = 1.0f;
    float repairCostFactor = 1.0f;
    float structureHpFactor = 1.0f;
    float cashBonusFactor = 1.0f;
    int killstreakDiscount = 0;
    float shopStreakCostFactor = 1.0f;
    float k9HpFactor = 1.0f;
    float k9DamageFactor = 1.0f;
    float k9SpeedFactor = 1.0f;
    float explosiveDamageFactor = 1.0f;
    float killHeal = 0.0f;
    float headshotKillHeal = 0.0f;
    float explosiveResistFactor = 1.0f;

    int reserveSpecialFor(WeaponClass weaponClass) const {
        const std::size_t idx = static_cast<std::size_t>(weaponClass);
        return idx < reserveSpecialWeapon.size() ? reserveSpecialWeapon[idx] : reserveSpecial;
    }
};

// --- Progression (config/progress.toml) -------------------------------------
// Level curves, unlock levels, camo challenges, and daily/weekly challenge pools.
// Does not affect gameplay simulation (excluded from checksum).
enum class ChallengeKind : std::uint8_t {
    Kills,        // Total kills (with anything)
    WeaponKills,  // Kills with a specific weapon (including its underbarrel)
    Headshots,    // Headshot kills
    Knife,        // Knife kills
    Grenades,     // Hand grenade kills
    Barrels,      // Kills from exploding barrels
    Armored,      // Armored enemies killed
    Rusher,       // Rushers killed
    Wave,         // Reach a wave (in a single run)
    Specialists,  // Specialists killed
    Infiltrator,  // Infiltrators killed
    Grenadier,    // Grenadiers killed
    Sniper,       // Snipers killed
    Juggernaut,   // Juggernauts killed
    Streak,       // Multi-kill streaks (double kill or higher)
    Moving,       // Kills while moving (sliding or jumping)
    Bomber,       // Bombers killed
    Shieldbearer, // Shieldbearers killed
    HardcoreWave, // Reach a wave in Hardcore mode
    Evacuation,   // Complete an Evacuation defense
    OverdriveWave,// Reach an Overdrive wave
    K9,           // K9 Dogs killed
    FortressKills,// Kills by Operation Fortress base turrets/structures
};
const char* challengeKindId(ChallengeKind kind);
std::optional<ChallengeKind> challengeKindFromId(const std::string& id);

// A challenge template from the pool (daily or weekly).
struct ChallengeTemplate {
    ChallengeKind kind = ChallengeKind::Kills;
    int weapon = -1; // WeaponClass as int, only for WeaponKills
    int target = 1;
    int xp = 0;      // 0 = default (daily_xp / weekly_xp)
};

// Camo pattern challenge per weapon.
struct CamoChallenge {
    std::string partId;                    // e.g. "camo_woodland"
    ChallengeKind kind = ChallengeKind::Kills; // Kills, Headshots, or Armored (with this weapon)
    int target = 0;
    std::vector<std::string> prerequisite; // only count once these patterns are unlocked (Gold)
    bool allGold = false;                  // Diamond: unlocked once all weapons have the prerequisite pattern
};

// Trophy charm as a global achievement.
struct TrophyChallenge {
    std::string partId; // e.g. "trophy_juggernaut_helmet"
    ChallengeKind kind = ChallengeKind::Kills;
    int target = 1;
};

// --- Player Profile: Character Skins, Accessories, Pictures & Banners -------
// Catalog lives in progress.toml as [profil.<id>]. The core only knows the rules
// (what exists and when it unlocks); the renderer decides visuals from the hints below.
enum class ProfileKind : std::uint8_t { Skin, Accessory, Picture, Banner };
inline constexpr int PROFILE_KIND_COUNT = 4;
enum class ProfileSlot : std::uint8_t { Head, Face, Back };
inline constexpr int PROFILE_SLOT_COUNT = 3;
// Unlock condition. Everything except the last four counts retroactively from save stats.
enum class ProfileCondition : std::uint8_t {
    Free,          // unlocked from the start
    PlayerLevel,   // player level reached
    Kills,         // total kills
    Headshots,     // total headshot kills
    BestWave,      // best wave reached
    Rounds,        // rounds played
    PlaytimeHours, // hours in wave mode
    Medal,         // times this medal was earned
    BossWin,       // times this boss was defeated
    WaveBossWins,  // combined wins over the four wave bosses
    HardcoreWave,  // best wave in Hardcore mode
    Revives,       // teammates revived
    Evacuations,   // completed Overdrive evacuations
    OverdriveWave, // highest Overdrive wave reached
};
inline constexpr int PROFILE_CONDITION_COUNT = 14;
enum class ProfileFrame : std::uint8_t { Gray, Bronze, Silver, Gold };
const char* profileKindId(ProfileKind kind);
std::optional<ProfileKind> profileKindFromId(const std::string& id);
std::optional<ProfileSlot> profileSlotFromId(const std::string& id);
const char* profileConditionId(ProfileCondition condition);
std::optional<ProfileCondition> profileConditionFromId(const std::string& id);
// Boss ID in progress.toml and save file ("juggernaut", "pyro", "phantom", "technician", "vex");
// nullptr / -1 if enemyType is not a boss.
const char* bossId(int enemyType);
int bossFromId(const std::string& id);

struct ProfileItemValues {
    std::string id;   // e.g. "head_bear_ears"
    int num = 0;      // fixed number 1..255 per kind for network (0 = default); must never change
    ProfileKind kind = ProfileKind::Picture;
    ProfileSlot slot = ProfileSlot::Head; // accessories only
    std::string name;
    ProfileCondition condition = ProfileCondition::Free;
    int target = 0;   // condition target (level, kills, wave, hours...)
    int enemy = -1;   // EnemyType as int, BossWin only
    int medal = -1;   // Medal as int, Medal only
    // --- Visual hints for renderer (core does not compute with these) ---
    std::string icon;                  // Picture: icon name from assets/icons
    std::string file;                  // Picture: custom color SVG from assets/profile
    std::string pattern;               // Banner: camo pattern from attachments.toml (empty = solid)
    std::uint32_t color = 0xE9ECEF;    // Picture: icon color; Banner: base color; Skin: accent
    std::uint32_t background = 0x1A2129; // Picture: background
    ProfileFrame frame = ProfileFrame::Gray;
    bool replacesHelmet = false;       // Accessory (Head): helmet is not drawn
    std::vector<std::uint32_t> palette; // Skin: body part colors
    std::uint32_t stripe = 0x52C8FF;   // Skin: glowing friendly headband color (default: cyan)
    bool female = false;               // Skin: female figure (figur = "female"); visual only
    std::uint32_t hair = 0x5A3A22;     // Skin (female): hair color
};

struct ProgressValues {
    bool loaded = false; // false: no file, everything unlocked
    std::vector<int> playerXp; // total XP for level 2, 3, ... (length = maxLevel - 1)
    std::vector<int> weaponXp; // same for weapon level
    std::array<int, WEAPON_COUNT> weaponUnlockLevel{};
    int smokeUnlockLevel = 1;
    std::array<int, LETHAL_COUNT> lethalUnlockLevel{1, 6, 21, 31, 14};
    std::array<int, TACTICAL_COUNT> tacticalUnlockLevel{1, 11, 15, 19, 24};
    std::array<int, FIELD_COUNT> fieldUnlockLevel{1, 17, 25, 38, 48};
    std::array<int, KILLSTREAK_COUNT> killstreakUnlockLevel{1, 1, 1, 9, 22, 34, 44, 55, 28, 15};
    std::array<int, PERK_SLOTS> perkSlotUnlockLevel{1, 1, 1};
    // Per weapon: part -> weapon level. Parts missing here are unlocked from the start.
    std::array<std::vector<std::pair<std::string, int>>, WEAPON_COUNT> partUnlockLevel;
    std::vector<std::pair<std::string, int>> charmUnlockLevel; // part -> player level
    std::vector<std::pair<std::string, int>> skinUnlockLevel;  // camo pattern -> player level
    std::vector<CamoChallenge> camoChallenges;
    std::vector<TrophyChallenge> trophyChallenges;
    std::vector<ProfileItemValues> profileItems; // player profile items in file order
    int dailyCount = 3, weeklyCount = 3;
    int dailyXp = 0, weeklyXp = 0;
    std::vector<ChallengeTemplate> daily, weekly;
};

struct Values {
    PlayerValues player;
    // Base weapons without attachments
    WeaponValues assaultRifle, smg, shotgun, pistol, sniper, lmg, grenadeLauncherWeapon, dmr, assaultRifleSilenced;
    WeaponValues deagle, revolver, aa12, p90, vector, crossbow, rpg, flamethrower, scarH, browning725, kar98k;
    WeaponValues mk14Ebr, fnFal, barrettM82, pkpPecheneg, mg4;
    const WeaponValues& baseWeapon(WeaponClass weaponClass) const;
    WeaponValues& baseWeapon(WeaponClass weaponClass);
    SoldierValues soldier;
    DummyValues dummy;
    WeightValues weight;
    FireModeValues fireModes;
    GrenadeLauncherValues grenadeLauncher;
    UnderbarrelShotgunValues underbarrelShotgun;
    ArmorValues armor;
    KnifeValues knife;
    AmmoValues ammo;
    StreakValues streaks;
    MedalValues medals;
    HandGrenadeValues handGrenade;
    FragValues frag;
    FlashValues flash;
    SmokeValues smoke;
    MolotovValues molotov;
    C4Values c4;
    ClaymoreValues claymore;
    StimValues stim;
    EmpGrenadeValues empGrenade;
    CryoGrenadeValues cryoGrenade;
    ThrowingKnifeValues throwingKnife;
    FieldUpgradeValues field;
    MedicStationValues medicStation;
    SpecialMagazineValues specialMagazine;
    AdrenalineValues adrenaline;
    KillstreakValues killstreaks;
    RusherValues rusher;
    ArmoredValues armored;
    JuggernautValues juggernaut;
    InfiltratorValues infiltrator;
    GrenadierValues grenadier;
    SniperValues sniperEnemy;
    BomberValues bomber;
    ShieldbearerValues shieldbearer;
    PyroValues pyro;
    PhantomValues phantom;
    TechnicianValues technician;
    CommanderVexValues commanderVex;
    K9Values k9;
    PerceptionValues perception;
    BehaviorValues behavior;
    EnemyGrenadeValues enemyGrenade;
    LootValues loot;
    WaveValues waves;
    BarrelValues barrel;
    WaveRiskValues waveRisk;
    SpecialWaveValues specialWaves;
    MiniContractValues miniContract;
    HardcoreValues hardcore;
    BossWaveValues bossWave;
    CoopValues coop;
    PvpValues pvp;
    OverdriveValues overdrive;
    FortressValues fortress;
    std::vector<AttachmentValues> attachments; // in file order
    std::vector<PerkValues> perks;             // in file order
    ProgressValues progress;
    // Summarizes all values into a single hash. Recordings store this hash
    // and only replay identically with matching values.
    std::uint64_t checksum = 0;
};

// Loads player.toml, weapons.toml, enemies.toml, attachments.toml, waves.toml, perks.toml,
// progress.toml, pvp.toml, overdrive.toml, and fortress.toml from `dir`.
// On error (missing file, typo in key, missing/out-of-range value): returns empty and sets *error.
std::optional<Values> loadValues(const std::string& dir, std::string* error);

// Loads values from strings instead of files (for tests).
// perks.toml, progress.toml, pvp.toml, overdrive.toml, and fortress.toml may be null (defaults used).
std::optional<Values> loadValuesFromText(const std::string& playerToml, const std::string& weaponsToml,
                                         const std::string& enemiesToml, const std::string& attachmentsToml,
                                         std::string* error, const std::string* wavesToml = nullptr,
                                         const std::string* perksToml = nullptr,
                                         const std::string* progressToml = nullptr,
                                         const std::string* pvpToml = nullptr,
                                         const std::string* overdriveToml = nullptr,
                                         const std::string* fortressToml = nullptr);

// Returns the perk with this ID or nullptr.
const PerkValues* findPerk(const Values& values, const std::string& id);

// Tracks when config files were last modified.
class ValuesWatcher {
public:
    explicit ValuesWatcher(std::string dir);
    // True if any config file changed since the last call.
    bool changed();
    const std::string& dir() const { return dir_; }

private:
    std::string dir_;
    long long timestamps_[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
};

} // namespace milly
