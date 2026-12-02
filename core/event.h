// Events: things that happened during a tick that the client should render
// audibly or visually. The core itself never plays audio.
#pragma once

#include "core/math.h"

#include <cstdint>

namespace milly {

enum class EventKind : std::uint8_t {
    TestSound,
    Shot,               // player fires
    DryFire,            // trigger pulled on empty magazine
    ReloadStart,
    ReloadEnd,
    Impact,             // bullet hits map geometry
    HitBody,            // player bullet hits an enemy
    HitHead,
    Kill,               // value: 1 = headshot
    EnemyShot,
    Footstep,
    Jump,
    Land,
    SlideStart,
    Mantle,
    PlayerDamage,
    PlayerDeath,        // value = DownedCause
    Restart,
    ShotSuppressed,     // suppressed shot
    ShotgunShot,        // underbarrel shotgun
    GrenadeLaunch,      // underbarrel grenade launcher
    Explosion,
    FireModeSwitch,
    UnderbarrelSwitch,
    BipodDeploy,        // bipod unfolds
    FootstepMetal,      // player footstep on metal (catwalk, container)
    EnemyFootstep,
    EnemyShotgun,       // Rusher fires
    EnemyMg,            // Armored fires
    KnifeSwing,
    KnifeHit,
    GrenadePin,         // pin pulled
    GrenadeThrow,
    GrenadeBounce,
    FlashBang,
    SmokeStart,
    PlateStart,         // inserting armor plate
    PlateDone,
    PlateBreak,         // vest plate shattered
    HelmetHit,
    HelmetOff,
    Pickup,
    WaveStart,
    WaveEnd,
    Checkpoint,
    RoundOver,
    Spotted,            // an enemy spotted you
    PlayerFlashed,      // flashbang hit you
    Pump,               // shotgun pumped after shot
    ShellInsert,        // shell inserted into shotgun
    WeaponDraw,         // drawing another weapon
    ExitHole,           // bullet exits through penetrated wall
    Streak,             // Double/Triple/Quad... (value = consecutive kills)
    Medal,              // special kill medal (value = Medal enum)
    EnemyHit,           // enemy hit VFX: direction = bullet dir, strength = 0..1,
                        // value: 1 = armor/helmet, 2 = head, 4 = dummy, 8 = lethal
    Chamber,            // chambering round (value 0 = pull back, 1 = release)
    HoldBreath,         // ADS breath hold toggled on
    ReleaseBreath,      // breathing again (value 1 = out of breath)
    PlayerDowned,       // player downed (bleedout timer starts; value = DownedCause)
    PlayerRevived,      // downed player revived
    PlayerBledOut,      // player bled out (spectator until next wave)
    EnemyDied,          // enemy died (for client-side ragdolls in co-op)
    EnemyLmg,           // Juggernaut fires (LMG sustained fire)
    EnemySmg,           // Infiltrator fires (suppressed SMG)
    EnemySniper,        // Sniper fires
    EnemyGrenadeLauncher, // Grenadier fires grenade
    EnemyKnife,         // Infiltrator stabs (value 1 = hit)
    EnemyStepHeavy,     // heavy Juggernaut footstep
    EnemyClose,         // warning cue: Infiltrator is very close
    EnemyScream,        // Bomber battle cry (value 0/1 = scream, 2 = fuse beep)
    EnemyPistol,        // Shieldbearer fires pistol
    ShieldHit,          // bullet ricochets off ballistic shield plate
    ShieldWindowHit,    // bullet hits glass viewport (value 1 = shattered)
    WaveRiskActive,     // wave risk accepted for next wave (value = WaveRisk)
    Assist,             // co-op assist for this player
    Savior,             // co-op savior kill for this player
    MolotovBreak,       // Molotov shatters & ignites fire pool
    C4Stick,            // C4 sticks to surface
    C4Detonate,         // C4 remote detonator triggered
    ClaymorePlace,      // Claymore placed
    ClaymoreTrigger,    // Claymore warning beep before detonation
    StimUse,            // Stim syringe injected
    FieldCratePlace,    // Ammo/Plate box placed (value = FieldUpgradeKind)
    FieldCrateUse,      // Crate used with [E] (value = FieldUpgradeKind)
    RocketLaunch,       // RPG-7 launch
    SpecialWaveAnnounce, // Special wave announced/started (value = SpecialWave)
    ContractStart,      // Mini-contract started (value = MiniContractKind)
    ContractComplete,   // Mini-contract succeeded (value = MiniContractKind)
    ContractFailed,     // Mini-contract expired (value = MiniContractKind)
    LootRare,           // Rare/Epic/Legendary loot dropped or picked up (value = LootRarity)
    KillstreakReady,    // Killstreak unlocked (value = KillstreakKind + 1)
    UavActive,          // UAV recon drone launched
    MortarIncoming,     // Mortar shell whistling incoming
    MortarImpact,       // Mortar shell impacts
    OverdriveActive,    // Combat Overdrive activated
    Ping,               // Player ping placed (value = PingKind, weapon = detail subtype)
    PyroFlame,          // Pyro: flamethrower jet (pos = muzzle, direction = jet, strength = range)
    PyroTankExplosion,  // Pyro: back tank explodes (pos = tank center, strength = blast radius)
    EnemyDmr,           // Legacy/unused
    PhantomTeleport,    // Phantom: teleport behind shooter
    PhantomKatanaDraw,  // Phantom: draws katana
    PhantomKatanaSlash, // Phantom: katana slash (value 1 = hit)
    SentryDeploy,       // Technician: sentry gun placed & unfolding
    SentryLock,         // Technician: sentry lock-on (value 1 = aggro priority after drone kill)
    SentryShot,         // Technician: sentry fires
    DroneExplosion,     // Technician: shield drone destroyed & explodes
    EmpExplosion,       // Technician: EMP grenade detonates
    VexAnnounce,        // Boss wave announced / rocket descent begins
    VexLanding,         // Impact on arena floor (heavy camera shake for all players)
    VexPhaseChange,     // Transition to Phase 2 or Phase 3 (value = new phase 2/3)
    VexLaserWarn,       // Red targeting laser before heavy shot
    VexFlare,           // Red reinforcement flare thrown
    VexRocketSalvo,     // 3-target laser & shoulder rocket salvo
    VexBlackoutHack,    // EMP/blackout hack (~15 s darkness)
    VexShieldOverload,  // Shield overload activated
    VexShieldBreak,     // Protective shield broken
    VexModuleDestroyed, // Destructible module blown off (value = PART_VEX_*)
    VexExoJump,         // Phase 3 exo-jump / shockwave rush
    VexBodyguardCall,   // Bodyguard boss summoned (value = EnemyType)
    VexDefeated,        // Commander VEX defeated (jackpot & 2-wave buff)
    FriendlyFireHit,    // Hardcore friendly fire (co-op)
    PhantomShurikenThrow, // Phantom throws a shuriken in 3-round burst
    MedicStationPlaced, // Medic Station placed (pos = station)
    MedicStationHeal,   // Station heals a player (pos = player, value = healed slot)
    MedicStationEnded,  // Station expired or destroyed (value 1 = destroyed)
    SpecialMagLoaded,   // Special Magazine loaded (pos = eye)
    SpecialMagShot,     // Shot fired with special ammo
    SpecialMagEmpty,    // Last special round fired
    AdrenalineStandUp,  // Emergency Adrenaline: self-revive (pos = player)
    AdrenalineReady,    // Emergency Adrenaline recharged
    JammerPulseIncoming, // Jammer Pulse: flyover begins (pos = caller)
    JammerPulseHit,     // Jammer Pulse: map-wide EMP pulse (strength = stun duration)
    NapalmAiming,       // Napalm designator drawn
    NapalmCall,         // Napalm strike confirmed (pos = center, direction = carpet dir)
    NapalmImpact,       // Napalm impacts (pos = center, strength = length)
    NapalmBurn,         // Enemy burning in napalm (pos = enemy)
    PlayerSentryDeploy, // Player sentry placed (pos = sentry)
    PlayerSentryLock,   // Player sentry locks onto target (value = enemy index)
    PlayerSentryShot,   // Player sentry fires (pos = muzzle, direction = shot)
    PlayerSentryDestroyed, // Player sentry destroyed or expired (value 1 = destroyed, 2 = empty)
    HunterDroneLaunch,  // Hunter drone launches (pos = launch)
    HunterDroneLock,    // Hunter drone locks target (value = enemy index)
    HunterDroneExplosion, // Hunter drone explodes (pos = explosion, strength = radius)
    SuitOn,             // Juggernaut Suit equipped
    SuitOff,            // Juggernaut Suit removed (empty / expired)
    SuitHit,            // Bonus armor absorbs hit (strength = remaining ratio)
    MinigunSpinup,      // Minigun spinning up
    MinigunShot,        // Minigun shot (pos = muzzle, direction = shot)
    MinigunSpindown,    // Minigun spinning down
    MinigunEmpty,       // Minigun empty
    PvpRoundStart,      // 1v1 PvP: round freeze countdown started / combat live (value = round, 0=go)
    PvpOvertime,        // 1v1 PvP: 15s overtime tiebreaker zone opened
    PvpRoundEnd,        // 1v1 PvP: round finished (value = winner slot or -1 for draw)
    PvpMatchEnd,        // 1v1 PvP: match finished (value = winner slot or -1 for cancelled)
};

// Explosion source IDs (strength = radius in meters, value = source).
inline constexpr int EXPLOSION_GRENADE = 0, EXPLOSION_BARREL = 1, EXPLOSION_LAUNCHER = 2,
                     EXPLOSION_ROCKET = 3, EXPLOSION_C4 = 4, EXPLOSION_CLAYMORE = 5, EXPLOSION_MORTAR = 6,
                     EXPLOSION_PYRO_TANK = 7, EXPLOSION_DRONE = 8,
                     EXPLOSION_HUNTER_DRONE = 9;

struct Event {
    EventKind kind = EventKind::TestSound;
    Vec3 pos;
    float strength = 1.0f; // e.g. volume
    // Sub-tick offset (seconds) after tick start, so rapid fire sounds even at 60 Hz.
    float delay = 0.0f;
    // WeaponClass as integer for shot/reload events.
    std::uint8_t weapon = 0;
    // Surface normal and bullet direction for impact/exit VFX (ignored by simulation).
    Vec3 normal{};
    Vec3 direction{};
    // Streak: consecutive kills; Medal: Medal enum value.
    int value = 0;
    // Co-op: which player slot (0..3) triggered/received this event (-1 = all/world).
    std::int8_t player = 0;
};

} // namespace milly
