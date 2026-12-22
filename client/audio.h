// Sound via miniaudio: 3D spatialization with distance, direction, reverb, wall occlusion,
// separate volume groups, and master limiter.
// Real recordings and layered sounds live in `assets/sounds/`.
#pragma once

#include "core/math.h"

#include <string>
#include <vector>

namespace milly {

enum class SoundGroup {
    Sfx = 0,   // Weapons, explosions, footsteps, world
    Hits = 1,  // Hitmarkers, armor, headshot, kill, headshot kill, streaks, medals
    Music = 2, // Music (menu, workbench, stingers)
    Menu = 3,  // Menu clicks, wave announcements, level up, detected, heartbeat, ear ring
    COUNT = 4,
};

enum class SoundId {
    TestTone,
    Shot,           // own weapon (M4A1)
    EnemyShot,
    Reload,
    DryFire,
    Footstep,
    Land,
    Impact,         // bullet hits concrete/ground
    HitBody,        // dull hit on enemy
    Hitmarker,      // crisp hitmarker click (layered)
    Headshot,       // sharp crunch + helmet dink
    Kill,           // punchy low thump + confirmation
    Damage,         // player takes damage
    Death,
    ShotSuppressed, // own weapon with suppressor (derived from shot recording)
    ShotgunBlast,   // underbarrel shotgun
    GrenadeLaunch,  // underbarrel grenade launcher
    Explosion,
    ToggleMode,     // fire mode, underbarrel weapon, bipod
    // --- M3 ---
    KnifeHit,
    Throw,          // whoosh: knife swing and grenade throw (synthesized)
    GrenadePin,
    GrenadeBounce,
    FlashBang,
    EarRing,        // ear ringing after flashbang (synthesized)
    SmokeHiss,      // synthesized
    PlateInsert,
    PlateBreak,
    HelmetHit,
    MetalStep,      // mixed in when stepping on metal
    Revive,
    WaveStart,      // synthesized
    WaveEnd,        // synthesized
    Detected,       // subtle warning chime (synthesized)
    // --- M4 ---
    ShotSmg,
    ShotShotgun,
    ShotPistol,
    ShotSmgSuppressed,    // derived from ShotSmg
    ShotShotgunSuppressed,// derived from ShotShotgun
    ShotPistolSuppressed, // derived from ShotPistol
    PumpBack,
    PumpForward,
    ShellInsert,
    WeaponDraw,
    ReloadPistol,
    // --- Sniper ---
    ShotSniper,
    ShotSniperSuppressed, // derived from ShotSniper
    // --- M249 LMG & M32 GL ---
    ShotLmg,
    ShotLmgSuppressed,    // derived from ShotLmg
    ShotGrenadeLauncher,  // 40mm rotary grenade launcher
    // --- SKS DMR & AS VAL ---
    ShotDmr,              // 7.62x39mm SKS
    ShotDmrSuppressed,    // derived from ShotDmr
    ShotVal,              // 9x39mm AS VAL: integral suppressor + bolt click
    // --- 6-pack: Deagle, Revolver, AA-12, P90, Vector, Crossbow ---
    ShotDeagle,
    ShotDeagleSuppressed,
    ShotRevolver,
    ShotAa12,
    ShotAa12Suppressed,
    ShotP90,
    ShotP90Suppressed,
    ShotVector,
    ShotVectorSuppressed,
    ShotCrossbow,
    // --- Layered feedback ---
    HeadshotKill,         // crack + sub drop + metallic ching
    Streak,               // modern streak stinger (rises in pitch per tier)
    Medal,                // coin/badge accent + shimmer
    Heartbeat,            // organic double chest beat
    // --- Combat, hit, and menu sounds ---
    HitmarkerArmor,       // hard ceramic/steel clack on armor/helmet hit
    LevelUp,              // level-up fanfare
    MagLow,               // metallic spring/eject click on last rounds in magazine
    CasingBrass,          // brass casing (rifle, SMG, pistol, sniper)
    CasingShotgun,        // shotgun shell (plastic + brass)
    ImpactMetal,          // bullet hits metal (containers, railings, tanks)
    ImpactWood,           // bullet hits wood (crates, pallets)
    Ricochet,             // metallic ricochet whizz
    BulletWhizz,          // supersonic snap/whizz near head
    BodyFall,             // falling body impact
    WeaponDrop,           // dropped weapon clatter
    ClothSprint,          // subtle cloth/gear rustle while sprinting
    Slide,                // cloth + grit while sliding
    MenuClick,            // clean UI click
    MenuHover,            // very quiet UI hover
    RackBack,
    RackForward,
    BreatheIn,
    BreatheOut,
    // --- Musical stingers & enemy radio/gear ---
    StingerWave,          // wave cleared (analog synth, matches menu music)
    StingerEnd,           // round over (sub-drop & dark synth tail)
    EnemyRadioContact,    // 3D tactical radio on detection (7 variants)
    EnemyRadioGrenade,    // 3D tactical radio on enemy grenade throw (5 variants)
    EnemyRadioCombat,     // 3D tactical radio in combat (10 variants)
    EnemyGear,            // subtle gear/sling rattle on enemy footsteps
    EnemyPain,            // 3D enemy hit vocal (8 variants)
    BomberScream,         // Bomber: "AAAAAAAA!" (optional bomber_scream_*.wav/.ogg)
    BomberCall,           // Bomber: "FOR OUR LEADER!" (optional bomber_call_*.wav/.ogg)
    BomberBeep,           // Bomber: rapid fuse beep right before detonation
    // --- Juggernaut special sounds (procedurally synthesized) ---
    JuggernautStep,       // deep seismic metal stomp with reverb
    JuggernautSpinup,     // menacing warning tone + accelerating rotary minigun spinup
    JuggernautHorn,       // deep, intimidating war horn on spawn / aggro
    JuggernautShot,       // heavy, deep rotary minigun shot
    // --- Tactical audio feedback (procedurally synthesized) ---
    ArmorBreak,           // all armor plates broken (sharp ceramic crack + shatter)
    WaveCountdown,        // tactical wave countdown tick (seconds 5 and 4)
    WaveCountdownUrgent,  // urgent wave countdown tick (seconds 3, 2, 1)
    // --- Legacy references for sound test (Old vs. New) ---
    LegacyShot,
    LegacyShotSmg,
    LegacyShotShotgun,
    LegacyShotPistol,
    LegacyHitmarker,
    LegacyHeadshot,
    LegacyKill,
    LegacyHeadshotKill,
    LegacyStreak,
    LegacyMedal,
    LegacyHeartbeat,
    // --- Equipment, Events, Co-op & Ping ---
    // Track A (Equipment & RPG)
    ShotRpg,
    MolotovBreak,
    FireCrackle,
    C4Stick,
    C4Detonate,
    ClaymorePlace,
    ClaymoreClick,
    StimInject,
    CrateDeploy,
    // Track B (Events & Killstreaks)
    Blackout,
    PowerRestore,
    UavLaunch,
    UavPulse,
    MortarWhistle,
    LootDrop,
    ContractStart,
    ContractSuccess,
    OverdriveActive,
    // Track C (Co-op & Ping)
    PingSignal,
    // --- Workbench transition (tactical table: subtle mechanical latch / release) ---
    WorkbenchOpen,
    WorkbenchClose,
    // --- Phase-1 Bosses (Pyro, Phantom, Technician) ---
    PyroFlame,            // Pyro: flamethrower roar/hiss (pyro_flame.wav)
    PyroTankExplosion,    // Pyro: back-tank rupture + fuel explosion (pyro_tank_explosion.wav)
    PhantomTeleport,      // Phantom: sub-drop + electric blink whoosh (phantom_teleport.wav)
    PhantomKatanaDraw,    // Phantom: metallic blade draw "Shing!" (phantom_katana_draw.wav)
    PhantomKatanaSlash,   // Phantom: fast sword slash + hard impact (phantom_katana_slash.wav)
    SentryDeploy,         // Technician: mechanical sentry gun unfold/latch (sentry_deploy.wav)
    SentryTarget,         // Technician: lock-on beep on target acquisition / aggro switch (sentry_target.wav)
    SentryShot,           // Technician: compact turret shot (sentry_shot.wav)
    DroneExplosion,       // Technician: short-circuit + shield drone explosion (drone_explosion.wav)
    EmpExplosion,         // Technician: EMP grenade pulse + crackle/dropoff (emp_explosion.wav)
    // --- Player special weapon M2 Flamethrower ---
    ShotFlamethrower,     // M2 Flamethrower: heavy flame jet (uses pyro_flame.wav)
    // --- Phase-2 Boss: Commander VEX (procedurally synthesized in audio_events.cpp) ---
    VexAnnounce,          // Final boss announcement: menacing deep boss horn
    VexThrusters,         // Rocket thruster descent roar
    VexLanding,           // Heavy seismic impact + metal crash + sub-bass thump
    VexPhaseChange,       // Phase 2: armor-shedding crash
    VexOverdrive,         // Phase 3: overdrive reactor spinup
    VexLaser,             // High-voltage laser charge + heavy energy shot
    VexFlare,             // Hiss & pop of a red signal flare
    VexRockets,           // Triple lock-on beep + 3 staggered shoulder rocket salvos
    VexBlackoutHack,      // Digital hack glitch + heavy blackout power-down
    VexShieldOverload,    // Resonant energy shield buildup
    VexShieldBreak,       // Electric shatter + discharge bang
    VexModuleDestroyed,   // Metallic module explosion + short-circuit sparks
    VexExoJump,           // Hydraulic thruster burst + shockwave thump
    VexBodyguardCall,     // Tactical alarm siren / radio command for bodyguards
    VexDefeated,          // Powerful victory/buff fanfare
    PhantomShurikenThrow, // Phantom: triple shuriken hiss throw with bright steel chirp
    EmpCrackle,           // Technician EMP: subtle electric interference crackle during downtime
    // --- Field Upgrades & Killstreaks ---
    MedicDeploy,          // Group "field"
    MedicHum,
    SpecialMagLoad,
    SpecialMagShot,
    AdrenalineStandUp,
    JammerFlyover,        // Group "airstrike"
    JammerWave,
    NapalmApproach,
    NapalmImpact,
    NapalmBurn,
    PlayerSentryDeploy,   // Group "turret"
    PlayerSentryShot,
    PlayerSentryBreak,
    HunterDroneLaunch,
    HunterDroneWhir,
    HunterDroneExplosion,
    SuitEquip,            // Group "juggernaut"
    SuitUnequip,
    SuitStep,
    MinigunSpinup,
    MinigunShot,
    MinigunSpindown,
    MinigunEmpty,
    // --- Dedicated Boss Voices (4 mini-bosses + Commander VEX, 33 WAVs) ---
    BossJuggernautSpawn,
    BossJuggernautMinigun,
    BossJuggernautCombat,
    BossJuggernautHelmet,
    BossJuggernautDeath,
    BossPyroSpawn,
    BossPyroFlame,
    BossPyroGrenade,
    BossPyroTank,
    BossPyroDeath,
    BossPhantomSpawn,
    BossPhantomTeleport,
    BossPhantomKatana,
    BossPhantomCombat,
    BossPhantomDeath,
    BossTechnicianSpawn,
    BossTechnicianSentry,
    BossTechnicianEmp,
    BossTechnicianDrone,
    BossTechnicianDeath,
    BossVexLanding,
    BossVexLaser,
    BossVexPhase2,
    BossVexRockets,
    BossVexShield,
    BossVexBlackout,
    BossVexPhase3,
    BossVexBodyguards,
    BossVexModule,
    BossVexDeath,
    // --- v3.0 Overdrive & Evacuation (M2/M3) ---
    OverdriveKlaxon,
    EvacFlare,
    EvacVictory,
    RadioCrackle,
    MutatorAnnounce,
    MidWaveFeverStart,
    MidWavePowerDown,
    RouletteSwap,
    UpgradeDraftOpen,
    UpgradeSelect,
    UpgradeLost,
    ChainLightningZap,
    UpgradeShockwave,
    CrateSpawnSonar,
    CrateRouletteTick,
    CrateJackpot,
    CrateClownBuzzer,
    CrateTrollSting,
    PeaShooterPlop,
    DuelGong,
    DuelLeadPing,
    DuelTick,
    DuelVictory,
    DuelRoastCue,
    TacticalNukeBlast,
    VexCannonShot,
    ShotScarH,            // FN SCAR-H: deep, punchy 7.62x51mm NATO battle rifle shot
    ShotScarHSuppressed,  // derived from ShotScarH
    CryoBurst,            // Cryo grenade: crystalline frost shatter + concussion thump
    ThrowingKnifeThrow,   // Silent tactical blade whoosh
    ThrowingKnifeStick,   // Crisp metallic/solid blade embed thud
    K9BarkEnemy,          // Enemy K9 aggressive double-bark warning
    K9Growl,              // Enemy K9 close snarl / lunge warning
    K9Bite,               // K9 jaw snap / bite impact
    K9DeployWhistle,      // Friendly K9 Unit deployment handler whistle + pack bark
    K9BarkFriendly,       // Friendly K9 tactical bark
    K9Whine,              // K9 defeated yelp
    ShotBrowning725,      // Browning 725: deep, resonant twin-barrel 12ga hunting shotgun boom
    ShotBrowning725Suppressed, // derived from ShotBrowning725
    ShotKar98k,           // Kar98k: crisp, high-velocity 7.92x57mm Mauser bolt-action rifle crack
    ShotKar98kSuppressed, // derived from ShotKar98k
    // --- Escalating kill-streak dopamine stingers (procedurally synthesized) ---
    StreakTierMid,        // 6-9 kills: sub-bass drop + fifth-chord shimmer + metallic attack
    StreakTierHigh,       // 10-14 kills: 30ms pre-whoosh + bass impact + heroic major-triad fanfare + electric sparkle
    StreakTierMythic,     // 15+ kills: 30ms pre-whoosh + full chord burst + crystal-bell cascade + deep chest sub-boom
    ShotMk14Ebr,          // Mk 14 EBR: crisp metallic 7.62x51mm NATO gas-piston DMR bark
    ShotMk14EbrSuppressed, // derived from ShotMk14Ebr
    ShotFnFal,            // FN FAL: resonant classic 7.62x51mm battle rifle thump
    ShotFnFalSuppressed,  // derived from ShotFnFal
    ShotBarrettM82,       // Barrett M82A1: thunderous .50 BMG anti-materiel cannon boom
    ShotBarrettM82Suppressed, // derived from ShotBarrettM82
    ShotPkpPecheneg,      // PKP Pecheneg: heavy 7.62x54mmR Russian belt-fed GPMG thud
    ShotPkpPechenegSuppressed, // derived from ShotPkpPecheneg
    ShotMg4,              // MG4: high-tempo crisp 5.56mm NATO belt-fed LMG bark
    ShotMg4Suppressed,    // derived from ShotMg4
    // --- v4.0 Operation Fortress: A-10 "BRRRT" Strafing Run ---
    A10JetPass,           // Twin-TF34 low-pass dive & climbout jet roar
    A10Impacts,           // Supersonic 30mm cannon ground impact burst
    A10Brrrt,             // Iconic delayed deep GAU-8 Avenger "BRRRRRRRT!" (~65 Hz sawtooth buzz + rasp + sub-bass)
    // --- v4.0 Operation Fortress: Turrets, Heavy Giant Cannons & Siege Alerts ---
    FortressRailgun,      // Heavy Railgun electromagnetic charge whine + supersonic plasma crack
    FortressHowitzer,     // Siege Howitzer deep 155mm artillery thump + breech ring
    FortressCiws,         // CIWS Phalanx rapid rotary Vulcan buzz burst
    FortressMlrs,         // MLRS rocket salvo ignition thump + soaring whoosh
    FortressHelios,       // Helios high-energy solar focusing laser beam hum
    FortressTesla,        // Tesla Coil high-voltage arc crackle + snap
    FortressAutocannon,   // Twin Autocannon punchy 20mm mechanical bark
    FortressSniper,       // Sniper Turret sharp precision rifle crack
    FortressFlak,         // Flak Shotgun Turret brutal heavy scatter boom
    FortressCollapse,     // Structure collapse explosion (shearing steel + heavy detonation)
    FortressEmpZap,       // EMP overload zap + descending power-down whine
    FortressUnderAttack,  // Urgent tactical double-chime under-attack alert
    COUNT,
};

// Pitch of the streak chime: rises musically across all 15 streak tiers with a controlled cap (~1.78x).
float streakPitch(int kills);
// Optional layered stinger for higher streak tiers (SoundId::COUNT for < 6 kills).
SoundId streakLayerSound(int kills);

struct AudioStatus {
    bool running = false;
    std::string device;       // output device name
    int sampleRate = 0;       // Hz
    double bufferMs = 0.0;    // size of one output buffer = approximate latency
    int filesLoaded = 0;
    int filesMissing = 0;
    std::string missingFile;  // first file that could not be loaded
    int soundsStarted = 0;    // all sounds combined
    int tonesStarted = 0;     // test tones only
    int tonesFinished = 0;    // test tones that actually played to completion
    bool muffleReady = false; // splitter and lowpass created and connected
    int voicesClear = 0;      // world voices on the clear path
    int voicesDirect = 0;     // hit/menu group voices (always clear)
    // --- Reverb, limiter, wall occlusion, measured loudness ---
    bool reverbReady = false;
    bool limiterReady = false;
    int voicesMuffled = 0;        // voices on the muffled path (behind walls / distant)
    int soundsOccluded = 0;       // 3D sounds played muffled behind a wall
    int soundsDistant = 0;        // 3D sounds beyond 28 m (muffled + more reverb)
    float reverbAmount = 0.0f;    // currently configured reverb send (0..1)
    float reverbRmsDb = -100.0f;  // measured active loudness of reverb output (dBFS)
    float peakPreLimiter = 0.0f;  // highest level before limiter
    float peakPostLimiter = 0.0f; // highest level at output (must stay below 1.0)
    float currentLevel = 0.0f;    // instantaneous output level for sound test
    int limiterEngagements = 0;   // how often the limiter prevented clipping
    float groupRmsDb[static_cast<int>(SoundGroup::COUNT)] = {-100.0f, -100.0f, -100.0f, -100.0f};
    // --- Ambient (never silent) & menu/workbench music ---
    bool ambientReady = false;
    bool musicReady = false;
    float ambientLevels[3] = {0.0f, 0.0f, 0.0f}; // wind, industrial, hall (0..1)
    bool musicActive = false;
    bool overdriveMusicReady = false;
    bool overdriveMusicActive = false;
    bool bossMusicReady = false;
    bool bossMusicActive = false;
};

class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    // soundDir: directory with sound files (empty = synthesized tones only).
    // deviceName: empty = system default, otherwise exact name of an output device.
    bool start(const std::string& soundDir, std::string* error, const std::string& deviceName = {});
    // Switches the output device at runtime (preserves volumes, reverb, ambient, and music).
    bool switchDevice(const std::string& deviceName, std::string* error);
    void shutdown();

    // All available playback devices (headphones, speakers ...).
    static std::vector<std::string> outputDevices();

    // Where the player is and where they are looking (for direction and distance).
    void setListener(Vec3 pos, Vec3 look);
    // Master volume, 0 to 1.
    void setVolume(float volume);
    // Mute without forgetting the configured volume (e.g. mute in background after Alt-Tab).
    void setMuted(bool muted);
    // Separate volumes for the four sound groups, each 0 to 1.
    void setGroupVolumes(float sfx, float hits, float music, float menu);
    // Muffled sound at low health: 0 = clear, 1 = most muffled.
    void setMuffle(float amount);
    // Room reverb: 0 = dry (open yard), ~0.24 container yard, ~0.50 large hall.
    void setReverb(float amount);
    // Seamless ambient loops: amounts 0..1 for wind, industrial hum, hall rumble.
    void setAmbient(float wind, float industrial, float hall);
    // Menu/workbench music: active = true fades in smoothly, false fades out (always off in combat).
    void setMusic(bool active);
    // v3.0 Overdrive combat music (streams music_overdrive.ogg if present, otherwise procedural synth).
    void setOverdriveMusic(bool active, bool intense = false);
    // Boss fight combat music (streams music_boss.ogg if present; finalBoss boosts intensity for Commander VEX).
    void setBossMusic(bool active, bool finalBoss = false);
    // Audio ducking (lower gunfire/music during critical alarms, klaxons, or victory fanfares).
    void triggerDuck(float durationSec, float sfxFactor, bool includeMusic = true, float delaySec = 0.0f);
    // Brief pre-alarm silence drop (e.g. 1.0 s before Overdrive klaxon).
    void triggerSilence(float durationSec);
    // Call per frame: smoothly updates ducking (important sounds stay audible), live meters, and ambient/music.
    void update(float deltaSec);
    // Resets peak and RMS meters (for targeted measurement runs).
    void resetMeters();

    // Plays a sound. pos == nullptr: non-directional (e.g. own weapon, hitmarker sounds),
    // with optional stereo pan (-1 = left, 0 = center, +1 = right; ignored for 3D sounds).
    // occluded == true: wall between listener and pos -> muffled and quieter.
    void play(SoundId sound, const Vec3* pos = nullptr, float volume = 1.0f, float pitch = 1.0f,
              float delay = 0.0f, bool occluded = false, float pan = 0.0f);
    // Stops all active voices (normal and muffled) for a given sound immediately.
    void stop(SoundId sound);

    AudioStatus status();

    // Writes the synthesized HUD sounds as WAV files (legacy variants preserved).
    static int writeGeneratedSounds(const std::string& dir);

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace milly
