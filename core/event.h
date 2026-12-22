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
    OverdriveVoteStart, // v3.0: Evacuate vs. Overdrive 20s vote opened (value = wave)
    OverdriveEngaged,   // v3.0: Overdrive activated (value = 1 first time, 2 continuing)
    EvacStart,          // v3.0: Option A (Evacuate) selected (pos = zone, strength = radius, value = wave)
    EvacSuccess,        // v3.0: Evacuation countdown reached 0 (pos = zone, strength = wave, value = evacXp)
    ChaosMutatorAnnounce, // v3.0 M3: Chaos Mutators rolled for wave (value = m0 | (m1 << 8))
    MidWaveEventStart,    // v3.0 M3: Mid-wave event triggered (value = MidWaveEvent, strength = duration)
    MidWaveEventWarning,  // v3.0 M3: 3 s remaining power-down cue (value = MidWaveEvent)
    MidWaveEventEnd,      // v3.0 M3: Mid-wave event expired (value = MidWaveEvent)
    WeaponRouletteSwap,   // v3.0 M3: Weapon Roulette swapped weapon (weapon = WeaponClass, player = slot)
    ChainReactionBlast,   // v3.0 M3: Headshot chain-reaction explosion (pos = blast center, strength = radius)
    UpgradeDraftStart,    // v3.0 M4: 1-of-3 Run-Upgrade draft opened (player = target slot)
    UpgradePicked,        // v3.0 M4: Run-Upgrade picked (value = upg | (newTier << 8), player = slot)
    UpgradeLost,          // v3.0 M4: Co-op bleedout penalty removed 1 tier (value = upg | (newTier << 8), player = slot)
    ChainLightningArc,    // v3.0 M4: Tesla lightning arc (pos = start, direction = end, strength = tier, value = hop)
    UpgradeShockwave,     // v3.0 M4: AoE shockwave (pos = center, strength = radius, value = 1 Nuke / 2 MedicNova)
    FocusFireBlast,       // v3.0 M4: Co-op Focus Fire death explosion (pos = center, strength = radius)
    UpgradeProc,          // v3.0 M4: Subtle cue (value = RunUpgrade, player = slot)
    MysteryCrateSpawn,    // v3.0 M5: Mystery Crate spawned (pos = cratePos)
    MysteryCrateOpen,     // v3.0 M5: Player claimed Mystery Crate (pos = cratePos, player = opener, strength = rouletteDur)
    MysteryCrateTick,     // v3.0 M5: Rising-pitch roulette tick (pos = cratePos, value = tickIdx 0..7)
    MysteryCrateResult,   // v3.0 M5: Crate resolved (pos = cratePos, value = MysteryOutcome, player = opener)
    PeaShooterShot,       // v3.0 M5: Miniature Pea Shooter comedic shot (pos = muzzle, player = shooter)
    DuelStart,            // v3.0 M6: 30s Duel/Solo challenge started (value = kind | (reward << 8), strength = dur)
    DuelLeadChange,       // v3.0 M6: Co-op duel leader changed (player = newLeaderSlot, value = newScore)
    DuelFinalTick,        // v3.0 M6: Final 5 s countdown tick (value = 0..4 for +5% pitch)
    DuelEnd,              // v3.0 M6: Duel ended (value = reward | (won?256:0) | (solo?512:0), player = winner/-1)
    DuelRoast,            // v3.0 M6: Co-op loser roast comedic cue (value = roastIdx, player = -1)
    TacticalNukeDetonate, // v3.0 M6: Tactical Nuke [F5] detonated (pos = origin, player = caller, value = kills)
    CrownLost,            // v3.0 M6: Co-op bleedout lost The Crown (player = slot, value = lostStacks)
    DictatorChosen,       // v3.0 M6: Dictator picked next-wave mutator (value = ChaosMutator, player = slot)
    VexCannonShot,        // v3.0 M6: Commander VEX Mode heavy cannon shot (pos = muzzle, direction = dir)
    CryoBurst,            // Cryo grenade frost/concussion detonation (pos = center, strength = radius)
    ThrowingKnifeThrow,   // Silent throwing knife release (pos = eye)
    ThrowingKnifeStick,   // Throwing knife sticks into surface or hits target (pos = impact, normal = surface normal)
    K9Bark,               // K9 dog bark/growl warning (value: 0=enemy bark, 1=friendly deploy whistle+bark, 2=friendly bark, 3=enemy growl)
    K9Bite,               // K9 lunge/bite impact (value: 0=enemy bite, 1=friendly bite)
    K9Whine,              // K9 defeated/expired yelp (value: 0=enemy, 1=friendly)
    // --- v4.0 Operation Fortress (9 compact events using Event::value subtypes) ---
    A10Call,              // A-10 "BRRRT" strafing run confirmed (pos = center, direction = corridor dir)
    A10Impact,            // A-10 30mm cannon burst impact along corridor (pos = impact, strength = radius)
    A10Brrrt,             // A-10 delayed GAU-8 "BRRRRRRT!" sonic roar (pos = center, direction = corridor dir)
    FortressCash,         // Cash delta (value = signed $ amount, player = slot)
    FortressShop,         // Shop action (value = FORTRESS_SHOP_EV_*, player = slot)
    FortressSector,       // Sector contribution/unlock (value = (sectorId & 0x0F) | (unlocked ? 16 : 0), pos = gate)
    FortressOnline,       // Wave 3 "FORTIFICATION ONLINE" transition (pos = arena center / player)
    FortressPad,          // Structure lifecycle (value = (padId & 0x1F) | (FORTRESS_PAD_EV_* << 5), pos = pad)
    FortressTurretFire,   // Base turret fire (value = (padId & 0x1F) | ((kind & 0x0F) << 5) | ((branch & 0x03) << 9))
};

// Explosion source IDs (strength = radius in meters, value = source).
inline constexpr int EXPLOSION_GRENADE = 0, EXPLOSION_BARREL = 1, EXPLOSION_LAUNCHER = 2,
                     EXPLOSION_ROCKET = 3, EXPLOSION_C4 = 4, EXPLOSION_CLAYMORE = 5, EXPLOSION_MORTAR = 6,
                     EXPLOSION_PYRO_TANK = 7, EXPLOSION_DRONE = 8,
                     EXPLOSION_HUNTER_DRONE = 9, EXPLOSION_CHAIN_REACTION = 10, EXPLOSION_ARTILLERY_PANIC = 11,
                     EXPLOSION_FOCUS_FIRE = 12, EXPLOSION_FORBIDDEN_MINIGUN = 13,
                     EXPLOSION_TACTICAL_NUKE = 14, EXPLOSION_VEX_CANNON = 15,
                     EXPLOSION_A10 = 16, EXPLOSION_FORTRESS = 17;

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
