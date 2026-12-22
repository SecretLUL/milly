// Visual effects: bullet holes, dust, debris, sparks, casings, and enemy hit impacts.
//
// Purely cosmetic: the core simulation only emits events (impact with surface & direction, shot, pump);
// everything else is generated here. An effect can never alter gameplay, and the server computes none of it.
//
// Playback remains pixel-identical: new effects are spawned only after each tick from its events,
// using a dedicated RNG stream (separate from the core simulation). Particle positions are computed
// analytically from their start time (closed-form formula, no wall clock or frame rate dependency).
#pragma once

#include "client/audio.h"
#include "client/renderer_types.h"
#include "core/map.h"
#include "core/math.h"
#include "core/values_types.h"

#include <cstdint>
#include <vector>

namespace milly {

class World;
struct Settings;
struct Event;

// Default limits.
inline constexpr int EFFECT_MAX_HOLES = 300;        // simultaneous bullet holes; oldest fade out
inline constexpr float CASING_LIFETIME = 8.0f;      // how long casings stay on the ground (seconds)
inline constexpr int EFFECT_MAX_CASINGS = 160;
inline constexpr int EFFECT_MAX_PARTICLES = 2000;
inline constexpr float MAG_LIFETIME = 15.0f;        // how long dropped empty magazines stay (seconds)
inline constexpr int EFFECT_MAX_MAGS = 24;
// Soft particles (fire, smoke, dust) and scorch marks.
inline constexpr int EFFECT_MAX_FIRE = 1500;        // short-lived: fire, dust, smoke trails
inline constexpr int EFFECT_MAX_SMOKE = 400;        // long-lived smoke (separate cap so sparks don't evict it)
inline constexpr float SCORCH_LIFETIME = 45.0f;     // how long a scorch mark stays on the ground (seconds)
inline constexpr int EFFECT_MAX_SCORCHES = 24;
inline constexpr float AFTERBURN_DURATION = 3.0f;   // how long a corpse burns if the enemy died on fire
// Blood decals on floor and walls stay as long as corpses.
inline constexpr float BLOOD_LIFETIME = 30.0f;
inline constexpr int EFFECT_MAX_BLOOD = 260;
inline constexpr float XP_CHAIN_WINDOW = 2.0f;      // how long the XP chain under the crosshair accumulates

// A sound triggered by an effect (casing hits floor, bullet hits metal).
struct EffectSound {
    SoundId sound = SoundId::MetalStep;
    Vec3 pos;
    float volume = 1.0f;
    float pitch = 1.0f;
    float delay = 0.0f; // seconds after tick start
};

// Visual palette for Crossbow bolt tip & colored tracer trail (shared by scene_frame & effects).
struct CrossbowBoltPalette {
    unsigned int tipHex = 0xC8D8CEu;
    unsigned int coreHex = 0xE8FFF0u;
    unsigned int trailHex = 0x4CE88Au;
    bool emissiveTip = false;
};

inline CrossbowBoltPalette crossbowBoltPalette(std::uint8_t boltEffect, bool helmetPenetration) {
    switch (static_cast<ProjectileEffect>(boltEffect)) {
    case ProjectileEffect::ExplosiveBolt:
        return {0xFF5820u, 0xFFF2D6u, 0xFF6020u, true};
    case ProjectileEffect::FlashBolt:
        return {0xF2FAFFu, 0xFFFFFFu, 0x96E8FFu, true};
    case ProjectileEffect::SmokeBolt:
        return {0x9BAAB8u, 0xE4ECF2u, 0x8FA4B6u, false};
    default:
        if (helmetPenetration) return {0x46A8FFu, 0xE8F6FFu, 0x3298FFu, true};
        return {0xC8D8CEu, 0xE8FFF0u, 0x4CE88Au, false};
    }
}

// Surface material: determines decal, particles, and sound.
enum class SurfaceKind : std::uint8_t { Concrete, Metal, Wood, Target };
SurfaceKind surfaceOf(BlockKind kind);

class Effects {
public:
    // Clears everything (new round, new scene). seed: start of dedicated RNG stream.
    void reset(std::uint64_t seed);

    // Call after each tick (even without audio/video): spawns new effects from tick events
    // and removes expired ones. ownSlot >= 0 in co-op (otherwise -1 in solo).
    void process(const World& world, const Settings& settings, float aspectRatio, int ownSlot = -1);

    // Sounds spawned during the most recently processed tick.
    const std::vector<EffectSound>& sounds() const { return sounds_; }

    // Appends all visible hard-geometry effects as instances. time: seconds since round start.
    // flyingCasings = false: omit casings before their first bounce (used while looking through
    // a scope, where a casing right in front of the eye would appear huge).
    void draw(double time, std::vector<Instance>& instances, bool flyingCasings = true) const;
    // Soft particles: fire, smoke, dust, scorch marks.
    // throughOptic: omit own barrel smoke. thermal: only emissive particles.
    void drawSoft(double time, std::vector<SoftParticle>& soft, bool throughOptic, bool thermal) const;

    // Camera shake after explosions, in radians, scaled by distance at detonation.
    void shake(double time, float* yaw, float* pitch, float* roll) const;
    // Camera kick on headshot kill and taking damage. Only roll (radians) and FOV factor around 1.
    void kick(double time, float* roll, float* fovFactor) const;
    // Brief light flashes from muzzle flash and explosions: fills up to MAX_LIGHTS strongest active lights.
    void lights(double time, FrameEffects& target, Vec3 cameraPos) const;

    // For HUD, computed per tick from state:
    int xpChain() const { return xpChain_; }
    double xpChainLast() const { return xpChainLast_; }
    double plateBreakTime() const { return plateBreakTime_; }
    double fireModeSwitchTime() const { return fireModeSwitchTime_; }

    int holes() const { return static_cast<int>(holes_.size()); }
    int particles() const { return static_cast<int>(particles_.size()); }
    int casings() const { return static_cast<int>(casings_.size()); }
    int magazines() const { return static_cast<int>(magazines_.size()); }
    int plumes() const { return static_cast<int>(fire_.size() + smoke_.size()); }
    int scorches() const { return static_cast<int>(scorches_.size()); }

    struct BulletHole {
        double start = 0.0, fadeAt = -1.0; // fadeAt >= 0: fades out from this time
        Mat4 basis;                        // position on surface and orientation (z = normal), unit scale
        float size = 0.05f, core = 0.4f, rotation = 0.0f;
        float ring[3] = {0, 0, 0}, center[3] = {0, 0, 0}; // linear colors
    };
    struct Particle {
        double start = 0.0;
        float duration = 0.5f;
        Vec3 pos, vel;
        float drag = 0.0f;    // air resistance (1/s)
        float gravity = 9.81f; // downward (negative: rises)
        float floorY = -1.0e6f;
        Vec3 shape{0.02f, 0.02f, 0.02f};
        float color[3] = {1, 1, 1};
        InstanceKind kind = InstanceKind::Normal;
        std::uint8_t style = 0; // 0 debris (shrinks at end), 1 dust (grows, then gone), 2 spark (streak), 3 flash
        float spin = 0.0f, spinSpeed = 0.0f;
    };
    struct Casing {
        double start = 0.0;
        int type = 0;          // 0 rifle, 1 pistol/SMG (9mm), 2 shotgun, 3 sniper
        Vec3 p[4], v[3];       // position at start of each segment (flight, bounce 1, bounce 2, rest) and velocity after
        float t[4] = {0, 0, 0, 0};
        bool landed = false;
        float yaw = 0.0f, yawSpeed = 0.0f, rollSpeed = 0.0f;
        float pitch = 1.0f;    // sound pitch on impact
    };

    // An empty magazine dropped on reload: falls, bounces once, and comes to rest.
    struct DroppedMag {
        double start = 0.0;
        int type = 0;          // 0 rifle, 1 SMG, 2 pistol, 3 sniper
        Vec3 p0, v0;
        float tLand = 0.0f;
        Vec3 p1, v1;
        float tRest = 0.0f;
        Vec3 p2;
        bool landed = false;
        float yaw = 0.0f, tiltSpeed = 0.0f;
    };

    // A soft particle: fire, smoke, dust, scorch mark.
    struct Plume {
        double start = 0.0;
        float duration = 1.0f;
        Vec3 pos, vel;
        float drag = 0.0f;        // air resistance (1/s)
        float buoyancy = 0.0f;    // upward (m/s^2); negative: falls
        float floorY = -1.0e6f;
        float r0 = 0.1f, r1 = 0.3f;
        float growth = 2.0f;      // how fast r0 -> r1 progresses
        Vec3 shape{1.0f, 1.0f, 1.0f};
        float color0[3] = {1, 1, 1}, color1[3] = {1, 1, 1}; // linear, start and end
        float colorShift = 1.0f;
        float density = 1.0f;
        float emissive0 = 0.0f, emissive1 = 0.0f;
        float additive = 0.0f;    // fire: additive brightening
        float noise = 0.5f;
        float seed = 0.0f;
        float fadeIn = 0.04f;
        float fadeOut = 0.5f;
        float spin = 0.0f, spinSpeed = 0.0f;
        bool fromBarrel = false;  // own barrel smoke: omit when looking through scope
    };

    // A blood decal on floor or wall: flat, angular, darkens as it dries.
    struct BloodDecal {
        double start = 0.0;     // may be slightly in the future (splatter still in flight)
        Mat4 basis;
        float width = 0.1f, length = 0.1f;
        float rotation = 0.0f;
        float height = 0.002f;  // offset from surface (varied per decal to prevent z-fighting)
        float growTime = 0.08f; // seconds until fully spread
        bool star = true;       // two crossed rectangles (false: single drop)
    };

    // A camera kick: brief roll and FOV pulse.
    struct CameraKick {
        double start = 0.0;
        float duration = 0.25f;
        float roll = 0.0f; // radians, peak deflection
        float fov = 0.0f;  // fraction, e.g. -0.05 = 5% narrower (zoom in)
    };

    // A camera shake after an explosion.
    struct CameraShake {
        double start = 0.0;
        float strength = 0.0f; // 0..1, based on distance
        float phase[3] = {0, 0, 0};
    };

    // A brief flash light (muzzle flash and explosions).
    struct FlashLight {
        double start = 0.0;
        float duration = 0.08f;
        Vec3 pos;
        float color[3] = {1.0f, 0.72f, 0.28f};
        float strength = 2.0f;
        float radius = 8.0f;
    };

    // Long, bright supersonic tracer for sniper rifles (visible 0.18 s).
    struct SniperTracer {
        double start = 0.0;
        float duration = 0.18f;
        Vec3 from, to;
    };

    // Lingering colored trajectory segment behind flying Crossbow bolts.
    struct BoltTrailSegment {
        double start = 0.0;
        float duration = 0.42f;
        Vec3 from, to;
        float coreColor[3] = {1.0f, 1.0f, 1.0f};
        float trailColor[3] = {0.3f, 0.9f, 0.5f};
    };

    struct TrackedBolt {
        Vec3 pos;
        Vec3 vel;
        std::uint8_t boltEffect = 0;
        bool ap = false;
    };

private:
    void spawnMagazine(const World& world, int weaponClass, const Settings& settings, float aspectRatio, double time,
                       bool leftHand = false);
    void spawnImpact(const World& world, Vec3 pos, Vec3 normal, Vec3 dir, float strength, bool exitHole, double time);
    void spawnCasing(const World& world, int weaponClass, const Settings& settings, float aspectRatio, double time,
                     bool leftHand = false);
    void spawnEnemyHit(const World& world, Vec3 pos, Vec3 dir, float strength, int kind, int blood, double time);
    void spawnBloodDecal(const Mat4& basis, float width, float length, float rotation, float growTime, bool star, double start);
    void spawnExplosion(const World& world, Vec3 pos, float radius, int source, double time);
    void spawnScorch(Vec3 pos, float radius, double time);
    void updateBurningEnemies(const World& world, double startTime);
    void trackJuggernauts(const World& world, double startTime, double endTime);
    void trackBosses(const World& world, double startTime, double endTime);
    void trackCrossbowBolts(const World& world, double startTime, double endTime);
    void spawnFlame(Vec3 pos, float size, double time);
    void updateBarrelSmoke(const World& world, const Settings& settings, float aspectRatio, double startTime, double endTime);
    Plume& newFire(double time);
    Plume& newSmoke(double time);

    void processKickEvent(const World& world, const Event& e, double time, bool remotePlayer);
    void processShotEvent(const World& world, const Event& e, const Settings& settings, float aspectRatio,
                          double time, bool remotePlayer);
    void processEnemyShotEvent(const World& world, const Event& e, double time);
    void processMolotovRocketEvent(const World& world, const Event& e, double time);
    void processBossEvent(const World& world, const Event& e, double time, bool remotePlayer);
    void processVexEvent(const World& world, const Event& e, double time);
    void countXp(const World& world, double endTime);
    void updateFireFieldsAndRockets(const World& world, double startTime);
    void checkMagazineDrop(const World& world, const Settings& settings, float aspectRatio, double endTime);
    void checkCylinderEjection(const World& world, const Settings& settings, float aspectRatio, double endTime);
    void checkImpactSounds(double startTime, double endTime);
    void checkWhizzAndFalls(const World& world);
    void cleanup(const Settings& settings, double startTime, double endTime);

    float rand01();
    float randRange(float a, float b) { return a + (b - a) * rand01(); }
    float soundRand01(); // separate RNG stream for sounds only (does not alter particles/visuals)
    Vec3 randDir();

    std::uint64_t rngState_ = 1;
    std::uint64_t soundRngState_ = 0x517CC1B727220A95ull;
    std::vector<std::uint8_t> corpseImpact_; // bit 0 = body fell, bit 1 = weapon fell
    std::vector<BulletHole> holes_;
    std::vector<Particle> particles_;
    std::vector<Casing> casings_;
    std::vector<DroppedMag> magazines_;
    std::vector<EffectSound> sounds_;
    float lastReloadRatio_ = -1.0f;
    int lastReloadClass_ = -1;
    bool reloadIsAkimbo_ = false;
    std::uint8_t reloadAkimboMask_ = 0;
    bool cylinderEjected_ = false; // revolver: cases of the current reload already dropped
    std::vector<Plume> fire_;
    std::vector<Plume> smoke_;
    std::vector<Plume> scorches_;
    std::vector<BloodDecal> bloodDecals_;
    std::vector<CameraShake> shakes_;
    std::vector<CameraKick> kicks_;
    std::vector<FlashLight> lights_;
    std::vector<SniperTracer> sniperTracers_;
    std::vector<BoltTrailSegment> boltTrails_;
    std::vector<TrackedBolt> trackedBolts_;
    int xpChain_ = 0;
    double xpChainLast_ = -100.0;
    double plateBreakTime_ = -100.0;
    double fireModeSwitchTime_ = -100.0;
    std::vector<float> wasBurning_;
    std::vector<double> afterburnUntil_;
    struct JuggernautEffect {
        bool wasAlive = false;
        bool hornPlayed = false;
        float lastStop = 0.0f;
        float spinupCooldown = 0.0f;
        float steamRem = 0.0f;
    };
    std::vector<JuggernautEffect> juggernauts_;
    float heat_ = 0.0f;
    float heatLeft_ = 0.0f;
    int heatClass_ = -1;
    double lastShot_ = -10.0;
    double lastShotLeft_ = -10.0;
    float barrelSmokeRem_ = 0.0f;
    float barrelSmokeRemLeft_ = 0.0f;
};

} // namespace milly
