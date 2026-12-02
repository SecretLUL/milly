// Core scene and lighting data types for client/ (free of <raylib.h> or OpenGL headers).
// Split from client/renderer.h so scene_frame.h, effects.h, and pure scene files do not
// pull <raylib.h> everywhere.
#pragma once

#include "client/color.h"
#include "client/shapes.h"
#include "core/math.h"

namespace milly {

// Brief light flash from muzzle flash, explosion, or blackout emergency drone.
inline constexpr int MAX_LIGHTS = 16;
struct PointLight {
    Vec3 pos;
    float color[3] = {1.0f, 0.7f, 0.3f}; // linear, may be > 1
    float radius = 8.0f;
};

// Dynamic enemy/teammate flashlight during blackout (up to 6 spotlights in shader).
inline constexpr int MAX_ENEMY_LIGHTS = 6;
struct EnemyLight {
    Vec3 pos;
    Vec3 dir{0.0f, 0.0f, 1.0f};
    float range = 24.0f;
    float strength = 2.6f;
    float color[3] = {1.0f, 0.92f, 0.76f}; // linear
    float outerCos = 0.86f;                // cos(outer cone angle)
};

// Volumetric flashlight & emergency light cones during blackout (1 instanced draw call).
inline constexpr int MAX_LIGHT_CONES = 48;
struct LightCone {
    float transform[16] = {}; // places unit cone (z = 0..1, radius 1) into world
    float color[4] = {};      // rgb = linear light color, a = opacity/strength
};
LightCone makeLightCone(Vec3 pos, Vec3 dir, float length, float endRadius, const float color[3], float strength);

// Special rendering effects for a frame (attachments and light flashes).
struct FrameEffects {
    bool thermal = false;      // grayscale image, warm boxes glow bright
    bool flashlight = false;   // weapon flashlight (or emergency helmet light in blackout)
    Vec3 flashlightPos, flashlightDir;
    float flashlightStrength = 2.6f; // beam strength (normal 2.6, emergency 1.55, attachment in blackout 4.2)
    bool forceLights = false;  // draw point lights even on "Low" graphics (postEffects=false) (blackout/fire)
    int shadowlessCount = 0;   // number of trailing items in world list that do not cast shadows (lasers, effects)
    int lightCount = 0;        // up to MAX_LIGHTS brief point lights
    PointLight lights[MAX_LIGHTS];
    int enemyLightCount = 0;   // up to MAX_ENEMY_LIGHTS dynamic flashlights during blackout
    EnemyLight enemyLights[MAX_ENEMY_LIGHTS];
    int lightConeCount = 0;    // up to MAX_LIGHT_CONES volumetric light cones during blackout
    LightCone lightCones[MAX_LIGHT_CONES];
    // Shared weapon space for seamless camo patterns across part edges.
    bool weaponPatternWorld = false;
    Mat4 weaponInvWorld;
    bool weaponPatternView = false;
    Mat4 weaponInvView;
    // Animated & reactive weapon skins:
    float skinTime = 0.0f; // animation time in seconds (deterministic from tick in-game, smooth in workbench/menu)
    float skinHeat = 0.0f; // 0..1 weapon heat for "Overheated"
    float skinTier = 0.0f; // 0..1 kill tier for "Streak Energy"
    float skinAim = 0.0f;  // 0..1 aim ratio (dampens HDR bloom when aiming down sights)
};

// One part in the scene: transform (places unit shape at position & size), color, and primitive shape.
struct Instance {
    float transform[16];
    float color[4]; // rgb: linear color 0..1; a: InstanceKind
    Shape shape = Shape::Box;
};

// A soft particle: smoke, fire, dust, scorch mark.
struct SoftParticle {
    float transform[16];
    float color[4];  // rgb: linear color; a: density
    float extra[4];  // x: emissive, y: additive (fire), z: noise, w: seed
    float extra2[4]; // x: core (0 to 0.95)
};
SoftParticle makeSoftParticle(const Mat4& transform, const float color[3], float density, float emissive = 0.0f,
                              float additive = 0.0f, float noise = 0.5f, float seed = 0.0f, float core = 0.0f);

Instance makeInstance(const Mat4& transform, unsigned int colorRgb, InstanceKind kind = InstanceKind::Normal,
                      Shape shape = Shape::Box);
// Like makeInstance with InstanceKind::Normal, but partially faded out (corpses fading out).
Instance makeFadedInstance(const Mat4& transform, unsigned int colorRgb, float fade, Shape shape = Shape::Box);

struct CameraData {
    Vec3 eye;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;     // lateral camera tilt
    float fovDeg = 59.0f;  // vertical; corresponds to 90 degrees horizontal at 16:9
};

// Vertical FOV from horizontal FOV (how players configure it).
float verticalFov(float horizontalDeg, float aspectRatio);

// Camera transform matrix: x = right, y = up, z = forward.
Mat4 cameraTransform(const CameraData& camera);

// Lighting and sky of a scene.
struct Mood {
    Vec3 lightDir{0.55f, -0.80f, -0.40f};
    float lightColor[3] = {1.00f, 0.96f, 0.88f};
    float skyColor[3] = {0.34f, 0.40f, 0.48f};
    float groundColor[3] = {0.16f, 0.15f, 0.13f};
    float fogColor[3] = {0.52f, 0.66f, 0.82f};
    float fogDensity = 0.006f;
    bool skyShader = false; // true: gradient, sun, and procedural clouds
    float zenithColor[3] = {0.14f, 0.30f, 0.62f};
    float sunColor[3] = {1.20f, 0.92f, 0.58f};
    float cloudColor[3] = {0.92f, 0.88f, 0.82f};
    float cloudShadow[3] = {0.36f, 0.40f, 0.48f};
    float cloudCover = 0.48f;
    float sunStrength = 1.0f;
};
Mood moodDefault();
Mood moodAfternoon(); // A: late afternoon, warm light, long shadows
Mood moodOvercast();  // B: overcast and cool
Mood moodDusk();      // C: dusk with lit lamps
Mood moodBlackout();  // Blackout special wave: cold moonlight, dense dark fog
Mood lerpMood(Mood a, Mood b, float t);

} // namespace milly
