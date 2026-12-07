// Extension points for 3D scene & dynamic lights.
// Each track has its own .cpp file (scene_equipment.cpp, scene_bosses.cpp, scene_events.cpp, scene_coop.cpp),
// keeping scene_frame.cpp and main.cpp conflict-free.
#pragma once

#include "client/scene_frame.h"
#include "core/game_state.h"
#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace milly {

// --- Shared scene helpers ---
// Emissive line segment (thin box) from `from` to `to` (lasers, guide beams, warning lines).
inline void addBeam(std::vector<Instance>& target, Vec3 from, Vec3 to, float thickness, unsigned int color,
                    Shape shape = Shape::Box) {
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 1.0e-4f) return;
    const Vec3 z = d * (1.0f / l);
    Vec3 x = cross(std::fabs(z.y) > 0.92f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = length(x) > 1.0e-4f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = cross(z, x);
    const Vec3 mid = (from + to) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * thickness, m.m[1] = x.y * thickness, m.m[2] = x.z * thickness;
    m.m[4] = y.x * thickness, m.m[5] = y.y * thickness, m.m[6] = y.z * thickness;
    m.m[8] = z.x * l, m.m[9] = z.y * l, m.m[10] = z.z * l;
    m.m[12] = mid.x, m.m[13] = mid.y, m.m[14] = mid.z;
    target.push_back(makeInstance(m, color, InstanceKind::Emissive, shape));
}

// Segmented emissive ring in the XZ plane around `center`.
inline void addEmissiveRing(std::vector<Instance>& target, Vec3 center, float radius, float thickness, int segments,
                            unsigned int color, float rotOffset, float heightFactor = 0.7f, float gap = 0.88f) {
    if (radius <= 0.02f || segments < 3) return;
    const float step = 2.0f * PI / static_cast<float>(segments);
    const float segLen = 2.0f * radius * std::sin(0.5f * step) * gap;
    for (int i = 0; i < segments; ++i) {
        const float a = rotOffset + static_cast<float>(i) * step;
        const Vec3 p = center + Vec3{std::cos(a) * radius, 0.0f, std::sin(a) * radius};
        target.push_back(makeInstance(translation(p) * rotationY(-a) * scaling({thickness, thickness * heightFactor, segLen}),
                                      color, InstanceKind::Emissive, Shape::Box));
    }
}

struct LaserDotStyle {
    float distFactor = 0.0028f;
    float minSize = 0.012f;
    float maxSize = 0.16f;
    float minThickness = 0.004f;
    float offsetFactor = 0.32f;
    float minOffset = 0.008f;
    float coreRatio = 0.50f;
};

// Emissive laser dot (outer disc + bright core) perpendicular to the beam.
inline void addLaserDot(std::vector<Instance>& target, Vec3 point, Vec3 dir, float cameraDist,
                        unsigned int outerColor, unsigned int coreColor, float scale = 1.0f,
                        const LaserDotStyle& style = {}) {
    const float s = std::clamp(style.distFactor * cameraDist, style.minSize, style.maxSize) * scale;
    const Vec3 z = normalized(dir * -1.0f);
    Vec3 x = cross(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = length(x) > 1.0e-4f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = cross(z, x);
    auto disc = [&](Vec3 pos, float d, float t) {
        Mat4 m;
        m.m[0] = x.x * d, m.m[1] = x.y * d, m.m[2] = x.z * d;
        m.m[4] = y.x * d, m.m[5] = y.y * d, m.m[6] = y.z * d;
        m.m[8] = z.x * t, m.m[9] = z.y * t, m.m[10] = z.z * t;
        m.m[12] = pos.x, m.m[13] = pos.y, m.m[14] = pos.z;
        return m;
    };
    const float thickness = std::max(0.32f * s, style.minThickness);
    const Vec3 p = point + z * std::max(style.offsetFactor * s, style.minOffset);
    target.push_back(makeInstance(disc(p, s, thickness), outerColor, InstanceKind::Emissive, Shape::Bevel));
    target.push_back(makeInstance(disc(p + z * (0.55f * thickness), style.coreRatio * s, 0.55f * thickness), coreColor,
                                  InstanceKind::Emissive, Shape::Bevel));
}

// Edge lengths of a (rotated) box from its transform matrix, at least 5 cm.
inline Vec3 obbSizeOf(const Mat4& box) {
    const Vec3 sx{box.m[0], box.m[1], box.m[2]};
    const Vec3 sy{box.m[4], box.m[5], box.m[6]};
    const Vec3 sz{box.m[8], box.m[9], box.m[10]};
    return {std::max(length(sx), 0.05f), std::max(length(sy), 0.05f), std::max(length(sz), 0.05f)};
}

// Pseudo-random 0..1 from two floats (sine hash, visual only: not bit-identical across platforms, never use in core).
inline float hash01(float x, float y) {
    const float s = std::sin(x * 12.9898f + y * 78.233f) * 43758.5453f;
    return s - std::floor(s);
}

// --- Track A (Equipment & RPG): Molotov fire fields, C4, Claymore, Ammo/Plate crates, RPG rocket ---
void appendSceneEquipment(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                          SceneFrame& frame, std::vector<Instance>& shadowless, bool spectatorFirstPerson = false);
void appendEquipmentLights(const GameState& s, SceneFrame& frame, double visualTime);

// --- Track B (Events & Killstreaks): Blackout light drones, HVT crown, Supply crate, rare loot, UAV, Mortar ---
struct MortarPreview {
    bool valid = false;
    bool roofBlocked = false;
    Vec3 laserHit{};
    Vec3 groundPos{};
    float distance = 0.0f;
};
MortarPreview computeMortarPreview(const World& world, const GameState& s, const CameraData& camera);
Vec3 blackoutDronePos(Vec3 basePos, float t, std::size_t index);
void drawBlackoutLightDrone(std::vector<Instance>& world, std::vector<Instance>& shadowless, Vec3 basePos, float t,
                            std::size_t index);
void appendSceneEvents(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                       SceneFrame& frame, std::vector<Instance>& shadowless);
void appendEventLights(const GameState& s, SceneFrame& frame, double visualTime);

// --- Phase-1 Bosses (Pyro, Phantom, Technician) ---
void drawPyroFlamethrowerProp(std::vector<Instance>& instances, std::vector<Instance>* shadowless, const Mat4& frame,
                              bool tankIntact, bool flameActive, float fade, double gameTime);
void drawKatana(std::vector<Instance>& target, std::vector<Instance>* shadowless, const Mat4& gripBase,
                bool activeGlow, float fade = 0.0f);
void drawShuriken(std::vector<Instance>& target, std::vector<Instance>* shadowless, const Mat4& base, float radius,
                  bool inFlight, float fade = 0.0f);
void addPyroTank(std::vector<Instance>& world, std::vector<Instance>& shadowless, const SoldierState& soldier,
                 const FigurePose& pose, double gameTime);
void addPhantomExtras(std::vector<Instance>& world, std::vector<Instance>& shadowless,
                      std::vector<SoftParticle>& soft, const SoldierState& soldier, const FigurePose& pose,
                      double gameTime, bool thermal);
void addTechnicianDrone(std::vector<Instance>& world, std::vector<Instance>& shadowless, const SoldierState& soldier,
                        double gameTime);
void appendSceneBosses(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                       SceneFrame& frame, std::vector<Instance>& shadowless);
void appendBossLights(const GameState& s, SceneFrame& frame, double visualTime);

// --- Phase-2 BIG BOSS: Commander VEX (Exo-suit, 4 modules, combo rifle, combat effects & lights) ---
void drawVexComboRifle(std::vector<Instance>& instances, std::vector<Instance>* shadowless, const Mat4& frame,
                       bool overheated, bool warnLaserActive, float fade, double gameTime);
void addVexExoExtras(std::vector<Instance>& world, std::vector<Instance>& shadowless,
                     std::vector<SoftParticle>& soft, const SoldierState& soldier, const VexState& vex,
                     const FigurePose& pose, double gameTime, bool thermal);
void appendSceneVex(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                    SceneFrame& frame, std::vector<Instance>& shadowless);
void appendVexLights(const GameState& s, SceneFrame& frame, double visualTime);

// --- Track C (Co-op & Ping): 3D ping markers, teammate reload animation & pistol while downed ---
struct WeaponPose;
void fillTeammateReloadWeaponPose(const TeammateState& m, WeaponPose& pose);
void applyTeammateReloadPose(FigurePose& pose, const TeammateState& m, std::vector<Instance>* extraParts = nullptr);
void appendSceneCoop(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                     SceneFrame& frame, std::vector<Instance>& shadowless, int occludedTeammateSlot = -1);
void adjustWeaponWhileDowned(const GameState& s, const CameraData& camera, SceneFrame& frame);

// --- New Field Upgrades & Killstreaks ---
void appendSceneFieldNew(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                         SceneFrame& frame, std::vector<Instance>& shadowless);
void appendFieldNewLights(const GameState& s, SceneFrame& frame, double visualTime);

void appendSceneKsAirstrike(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                            SceneFrame& frame, std::vector<Instance>& shadowless);
void appendKsAirstrikeLights(const GameState& s, SceneFrame& frame, double visualTime);
bool drawFirstPersonKsAirstrike(const World& world, const GameState& sView, const GameState& sWorld,
                                const CameraData& camera, double targetTime, SceneFrame& frame);

void appendSceneKsTurret(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                         SceneFrame& frame, std::vector<Instance>& shadowless);
void appendKsTurretLights(const GameState& s, SceneFrame& frame, double visualTime);

void appendSceneKsJuggernaut(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                             SceneFrame& frame, std::vector<Instance>& shadowless);
void appendKsJuggernautLights(const GameState& s, SceneFrame& frame, double visualTime);
bool drawFirstPersonKsJuggernaut(const World& world, const GameState& sView, const CameraData& camera,
                                 double targetTime, SceneFrame& frame);
bool drawFirstPersonForbiddenMinigun(const GameState& sView, const CameraData& camera, double targetTime,
                                     SceneFrame& frame);
bool drawFirstPersonVexCannon(const GameState& sView, const CameraData& camera, double targetTime, SceneFrame& frame);
bool configureTeammateJuggernautPose(const TeammateState& t, SoldierState& pseudo);
void addFriendlyJuggernautPart(std::vector<Instance>& world, std::vector<Instance>& emissive,
                               const Mat4& transform, BodyPartKind kind, const TeammateState& t,
                               bool pvpOpponent, float time);
bool drawTeammateWeaponKsJuggernaut(std::vector<Instance>& instances, const TeammateState& t, const Mat4& frame,
                                    OverdriveTempWeapon tempWeapon = OverdriveTempWeapon::None);
void drawEnemyMinigun(std::vector<Instance>& instances, const Values* values, const Mat4& frame, float fade,
                      float spinAngle, float heat);

// --- Group "k9": client/scene_ks_k9.cpp (shared quadruped 3D model for Enemy K9 & Friendly K9 Unit) ---
void drawK9Dog(std::vector<Instance>& world, std::vector<Instance>& shadowless, Vec3 pos, float yaw, float walkPhase,
               float stride, float lunge, float biteRatio, float hitFlash, float burning, float blinded, float scale,
               bool friendly, float hpRatio, float gameTime, float cryoSlow = 0.0f);
void appendSceneKsK9(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                     SceneFrame& frame, std::vector<Instance>& shadowless);
void appendKsK9Lights(const GameState& s, SceneFrame& frame, double visualTime);

// Dispatchers (scene_frame.cpp / main.cpp call only these three)
void appendSceneFieldKs(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                        SceneFrame& frame, std::vector<Instance>& shadowless);
void appendFieldKsLights(const GameState& s, SceneFrame& frame, double visualTime);
bool drawFirstPersonFieldKs(const World& world, const GameState& sView, const GameState& sWorld,
                            const CameraData& camera, double targetTime, SceneFrame& frame);

} // namespace milly
