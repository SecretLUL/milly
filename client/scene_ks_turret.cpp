// Group "turret" (Wave 2, 29.11.2026): Rendering of Auto-Sentry (player sentry) and
// Hunter Drone Swarm.
//   - World & lights: Player sentries (model of the Engineer turret, but friendly: sand-colored with blue
//     identification stripes, blue status light, blue targeting laser, and floating blue friendly diamond) and drones
//     (small quadcopters, glow red with target). Drones are smoothly extrapolated with `velocity` because the
//     co-op packet FieldKsWorld arrives at 30 Hz without smoothing.
//   - Placement preview: green/red ring on the ground in front of the player while the sentry is ready.
//   - HUD: remaining time/shots/HP of own sentry, count of own drones, hints ("no room" ...).
//   - Audio: synthetic sounds SoundId::PlayerSentryDeploy ... SoundId::HunterDroneExplosion (audio.h).
// The Engineer sentries (boss) are drawn by scene_bosses.cpp; its drawing helpers are copied here (read-only).
// This file belongs to group "turret".
#include "client/color.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"
#include "client/audio_extras.h"

#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace milly {

namespace {

// --- Colors (friendly: sand + blue; Engineer turrets are dark with red) ---------------------------------
constexpr unsigned int KS_SAND = 0x9C8A62;
constexpr unsigned int KS_SAND_DARK = 0x6E6146;
constexpr unsigned int KS_STEEL = 0x2A3038;
constexpr unsigned int KS_BLUE = 0x2E9BFF;
constexpr unsigned int KS_BLUE_BRIGHT = 0x8CD2FF;
constexpr unsigned int KS_LASER = 0x38B8FF;

void ksTube(std::vector<Instance>& dst, Vec3 from, Vec3 to, float diameter, unsigned int color,
            InstanceKind kind = InstanceKind::Normal) {
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 1.0e-4f) return;
    const Vec3 y = d * (1.0f / l);
    Vec3 x = cross(std::fabs(y.y) > 0.92f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, y);
    x = length(x) > 1.0e-4f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 z = cross(x, y);
    const Vec3 mid = (from + to) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * diameter, m.m[1] = x.y * diameter, m.m[2] = x.z * diameter;
    m.m[4] = y.x * l, m.m[5] = y.y * l, m.m[6] = y.z * l;
    m.m[8] = z.x * diameter, m.m[9] = z.y * diameter, m.m[10] = z.z * diameter;
    m.m[12] = mid.x, m.m[13] = mid.y, m.m[14] = mid.z;
    dst.push_back(makeInstance(m, color, kind, Shape::Cylinder));
}

void ksLaserDot(std::vector<Instance>& dst, Vec3 point, Vec3 dir, float cameraDist, unsigned int outer,
                unsigned int core) {
    const float g = std::clamp(0.0028f * cameraDist, 0.012f, 0.16f);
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
    const float thickness = std::max(0.32f * g, 0.004f);
    const Vec3 p = point + z * std::max(0.32f * g, 0.008f);
    dst.push_back(makeInstance(disc(p, g, thickness), outer, InstanceKind::Emissive, Shape::Bevel));
    dst.push_back(makeInstance(disc(p + z * (0.55f * thickness), 0.50f * g, 0.55f * thickness), core, InstanceKind::Emissive,
                               Shape::Bevel));
}

void ksGlowRing(std::vector<Instance>& dst, Vec3 center, float radius, float thickness, int segments, unsigned int color,
                float rotOffset) {
    const float step = 2.0f * PI / static_cast<float>(segments);
    const float segLen = 2.0f * radius * std::sin(0.5f * step) * 0.84f;
    for (int i = 0; i < segments; ++i) {
        const float w = rotOffset + static_cast<float>(i) * step;
        const Vec3 p = center + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        dst.push_back(makeInstance(translation(p) * rotationY(-w) * scaling({thickness, thickness * 0.7f, segLen}), color,
                                   InstanceKind::Emissive, Shape::Box));
    }
}

float ksClipToWorld(const World& world, Vec3 start, Vec3 dir, float maxLen) {
    float best = maxLen;
    for (const Block& b : world.blocks()) {
        if (b.kind == BlockKind::Railing || b.kind == BlockKind::Marker) continue;
        const Vec3 diff = b.center - start;
        const float r = 0.5f * length(b.size) + best;
        if (dot(diff, diff) > r * r) continue;
        const float d = rayHitsBox(start, dir, b.modelMatrix());
        if (d >= 0.08f && d < best) best = d;
    }
    return best;
}

Vec3 ksEnemyChest(const SoldierState& e) {
    const float scale = e.type == EnemyType::CommanderVex ? std::max(1.0f, e.figure.bulk) : 1.0f;
    return e.figure.pos + Vec3{0.0f, (1.15f - 0.45f * std::clamp(e.figure.crouch, 0.0f, 1.0f)) * scale, 0.0f};
}

bool ksOwn(std::int8_t owner, bool coopActive, int ownSlot) {
    return !coopActive || owner == ownSlot;
}

// --- Smoothly extrapolate drones (FieldKsWorld arrives in co-op at 30 Hz without smoothing) --------------------------------
struct DroneView {
    Vec3 pos;
    double since = 0.0;
    double last = 0.0;
};
std::unordered_map<std::uint16_t, DroneView>& droneView() {
    static std::unordered_map<std::uint16_t, DroneView> map;
    return map;
}

Vec3 dronePosNow(const HunterDrone& d, double gameTime) {
    auto& map = droneView();
    DroneView& v = map[d.id];
    if (length(v.pos - d.pos) > 1.0e-4f || gameTime < v.since || gameTime - v.last > 1.0) {
        v.pos = d.pos;
        v.since = gameTime;
    }
    v.last = gameTime;
    // at most 0.12 s ahead (about 3 lost packets), then it holds position until new data arrives
    const float age = static_cast<float>(std::clamp(gameTime - v.since, 0.0, 0.12));
    return d.pos + d.vel * age;
}

void cleanupDroneView(const KsTurretWorld& w, double gameTime) {
    auto& map = droneView();
    if (map.size() < 32) return;
    for (auto it = map.begin(); it != map.end();) {
        bool alive = false;
        for (const HunterDrone& d : w.drones) alive = alive || d.id == it->first;
        if (!alive && gameTime - it->second.last > 2.0) {
            it = map.erase(it);
        } else {
            ++it;
        }
    }
}

// --- Player Sentry ---------------------------------------------------------------------------------------------
void drawPlayerSentry(const World& world, const GameState& s, const CameraData& camera, const PlayerSentry& sg,
                      std::size_t idx, float t, SceneFrame& frame, std::vector<Instance>& noShadow) {
    const float deploy = smoothstep(std::clamp(sg.deployFraction, 0.0f, 1.0f));
    const float hpRatio = sg.healthMax > 0.0f ? std::clamp(sg.health / sg.healthMax, 0.0f, 1.0f) : 1.0f;
    const float timeRatio = std::clamp(sg.remaining / 45.0f, 0.0f, 1.0f);
    const float fi = static_cast<float>(idx);
    auto part = [&](const Mat4& m, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel) {
        frame.world.push_back(makeInstance(m, color, kind, shape));
    };

    // 1. Tripod (sand-colored legs, black rubber feet), hub & swivel column
    const float mastHeight = SENTRY_MUZZLE_HEIGHT * (0.45f + 0.55f * deploy);
    const Vec3 knee = sg.pos + Vec3{0.0f, mastHeight * 0.54f, 0.0f};
    const float spread = SENTRY_RADIUS * 0.92f * (0.40f + 0.60f * deploy);
    for (int b = 0; b < 3; ++b) {
        const float w = sg.yaw * 0.15f + static_cast<float>(b) * (2.0f * PI / 3.0f);
        const Vec3 foot = sg.pos + Vec3{std::sin(w) * spread, 0.02f, std::cos(w) * spread};
        ksTube(frame.world, foot, knee, 0.046f, KS_SAND_DARK, InstanceKind::WeaponPolymer);
        part(translation(foot + Vec3{0.0f, 0.015f, 0.0f}) * scaling({0.09f, 0.036f, 0.09f}), 0x16191D,
             InstanceKind::WeaponPolymer, Shape::Cylinder);
    }
    const Mat4 baseTransform = translation(sg.pos);
    part(baseTransform * translation({0.0f, mastHeight * 0.54f, 0.0f}) * scaling({0.17f, 0.11f, 0.17f}), KS_STEEL,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(baseTransform * translation({0.0f, mastHeight * 0.77f, 0.0f}) * scaling({0.095f, mastHeight * 0.46f, 0.095f}),
         0x3A4048, InstanceKind::WeaponSteel, Shape::Cylinder);
    // Blue ID ring on the hub (friendly, also visible from behind)
    noShadow.push_back(makeInstance(baseTransform * translation({0.0f, mastHeight * 0.54f + 0.06f, 0.0f}) *
                                        scaling({0.18f, 0.02f, 0.18f}),
                                    KS_BLUE, InstanceKind::Emissive, Shape::Cylinder));

    // 2. Rotating turret head (yaw/pitch), sand-colored with blue ID stripes
    const Vec3 headPos = sg.pos + Vec3{0.0f, mastHeight, 0.0f};
    const Mat4 head = translation(headPos) * rotationY(sg.yaw) * rotationX(-sg.pitch) * scaling({deploy, deploy, deploy});
    part(head * scaling({0.24f, 0.20f, 0.42f}), KS_SAND, InstanceKind::WeaponPolymer);
    part(head * translation({0.0f, 0.02f, -0.04f}) * scaling({0.26f, 0.11f, 0.28f}), KS_SAND_DARK,
         InstanceKind::WeaponPolymer);
    // Ammo box + brass feed
    part(head * translation({0.17f, -0.02f, -0.02f}) * scaling({0.11f, 0.14f, 0.18f}), 0x55503A, InstanceKind::Normal);
    part(head * translation({0.12f, 0.02f, -0.02f}) * scaling({0.05f, 0.055f, 0.11f}), 0xC89F38, InstanceKind::Gold);
    // Barrel, cooling shroud, muzzle brake (steel)
    part(head * translation({0.0f, 0.0f, 0.34f}) * rotationX(0.5f * PI) * scaling({0.072f, 0.28f, 0.072f}), 0x1B1E23,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(head * translation({0.0f, 0.0f, 0.47f}) * rotationX(0.5f * PI) * scaling({0.046f, 0.20f, 0.046f}), 0x2C3138,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(head * translation({0.0f, 0.0f, 0.56f}) * rotationX(0.5f * PI) * scaling({0.064f, 0.055f, 0.064f}), 0x171A1E,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    // Sensor head + laser emitter
    part(head * translation({0.0f, 0.14f, 0.06f}) * scaling({0.14f, 0.09f, 0.18f}), KS_SAND_DARK,
         InstanceKind::WeaponPolymer);
    part(head * translation({-0.135f, 0.01f, 0.14f}) * scaling({0.055f, 0.055f, 0.14f}), 0x16191D);
    // Blue ID stripes left/right (emissive so they remain visible in shadow)
    for (float side : {-1.0f, 1.0f}) {
        noShadow.push_back(makeInstance(head * translation({0.1215f * side, 0.03f, 0.02f}) *
                                            scaling({0.006f, 0.035f, 0.30f}),
                                        KS_BLUE, InstanceKind::Emissive, Shape::Box));
    }

    // Status light: blue (ready), cyan pulsing with target, orange blinking on low HP, yellow shortly before expiry
    const bool hasTarget = sg.targetEnemy >= 0;
    const float pulse = 0.75f + 0.25f * std::sin(t * (hasTarget ? 14.0f : 4.0f) + fi);
    unsigned int status = hasTarget ? KS_BLUE_BRIGHT : KS_BLUE;
    if (hpRatio < 0.35f) status = (std::fmod(t * 4.0f, 1.0f) < 0.5f) ? 0xFF9A2A : 0x6A3A10;
    else if (timeRatio < 0.12f && sg.remaining < 5.0f) status = (std::fmod(t * 6.0f, 1.0f) < 0.5f) ? 0xFFD040 : 0x6A5A10;
    noShadow.push_back(makeInstance(head * translation({0.0f, 0.14f, 0.155f}) * rotationX(0.5f * PI) *
                                        scaling({0.062f, 0.022f, 0.062f}),
                                    scaleRgb(status, pulse), InstanceKind::Emissive, Shape::Cylinder));
    noShadow.push_back(makeInstance(head * translation({0.0f, 0.215f, -0.02f}) * scaling({0.065f, 0.055f, 0.065f}),
                                    scaleRgb(status, pulse), InstanceKind::Emissive, Shape::Cylinder));

    // 3. Floating blue friendly diamond above the sentry (rotates slowly)
    if (deploy > 0.3f) {
        // Low enough that it does not float in front of the owner's crosshair (eye height 1.65 m, sentry 1.5 m ahead).
        const Vec3 diamondPos = sg.pos + Vec3{0.0f, SENTRY_HEIGHT + 0.16f + 0.025f * std::sin(t * 2.2f + fi), 0.0f};
        const Mat4 diamond = translation(diamondPos) * rotationY(t * 1.6f + fi) * rotationZ(0.25f * PI);
        noShadow.push_back(makeInstance(diamond * scaling({0.075f, 0.075f, 0.018f}), KS_BLUE, InstanceKind::Emissive));
        noShadow.push_back(makeInstance(diamond * scaling({0.04f, 0.04f, 0.024f}), KS_BLUE_BRIGHT,
                                        InstanceKind::Emissive));
    }

    // 4. Muzzle flash
    if (sg.muzzleFlash > 0.05f) {
        const float f = std::clamp(sg.muzzleFlash, 0.0f, 1.0f);
        for (int k = 0; k < 4; ++k) {
            const float w = t * 18.0f + static_cast<float>(k) * (0.25f * PI);
            noShadow.push_back(makeInstance(head * translation({0.0f, 0.0f, 0.63f}) * rotationZ(w) *
                                                scaling({0.22f * f, 0.032f * f, 0.16f * f}),
                                            k % 2 == 0 ? 0xFFD470 : 0xFF7A24, InstanceKind::Emissive));
        }
        noShadow.push_back(makeInstance(head * translation({0.0f, 0.0f, 0.60f}) *
                                            scaling({0.08f * f, 0.08f * f, 0.10f * f}),
                                        0xFFF4CC, InstanceKind::Emissive, Shape::Bevel));
    }

    // 5. Blue targeting laser (to target, clipped against walls)
    if (hasTarget && deploy > 0.85f) {
        const Vec3 laserStart = transformPoint(head, {-0.135f, 0.01f, 0.21f});
        Vec3 end;
        const std::size_t ti = static_cast<std::size_t>(sg.targetEnemy);
        if (ti < s.soldiers.size() && s.soldiers[ti].alive) {
            end = ksEnemyChest(s.soldiers[ti]);
        } else {
            end = laserStart + lookDirection(sg.yaw, sg.pitch) * 30.0f;
        }
        Vec3 d = end - laserStart;
        float len = length(d);
        if (len > 0.15f) {
            const Vec3 dir = d * (1.0f / len);
            len = ksClipToWorld(world, laserStart, dir, len);
            end = laserStart + dir * len;
            addBeam(noShadow, laserStart, end, 0.0072f, KS_LASER);
            ksLaserDot(noShadow, end, dir, length(end - camera.eye), KS_LASER, 0xD8F2FF);
        }
    }
}

// --- Hunter Drone (small quadcopter with warhead) -------------------------------------------------------------
void drawHunterDrone(const HunterDrone& d, Vec3 pos, float t, SceneFrame& frame, std::vector<Instance>& noShadow) {
    const Vec3 flat{d.vel.x, 0.0f, d.vel.z};
    const float flatSpeed = length(flat);
    const float yaw = flatSpeed > 0.3f ? std::atan2(flat.x, flat.z) : static_cast<float>(d.id) * 1.3f;
    const float tilt = std::clamp(flatSpeed / 14.0f, 0.0f, 1.0f) * 0.42f; // pitched forward in flight
    const float wobble = 0.03f * std::sin(t * 9.0f + static_cast<float>(d.id));
    const Mat4 base = translation(pos + Vec3{0.0f, wobble, 0.0f}) * rotationY(yaw) * rotationX(tilt);
    auto part = [&](const Mat4& m, unsigned int color, InstanceKind kind, Shape shape) {
        frame.world.push_back(makeInstance(m, color, kind, shape));
    };
    // Body, warhead underneath, front camera
    part(base * scaling({0.17f, 0.06f, 0.21f}), 0x2B3036, InstanceKind::WeaponPolymer, Shape::Bevel);
    part(base * translation({0.0f, -0.065f, 0.0f}) * scaling({0.075f, 0.09f, 0.075f}), 0x4E5A3A, InstanceKind::Normal,
         Shape::Cylinder);
    part(base * translation({0.0f, -0.115f, 0.0f}) * scaling({0.05f, 0.03f, 0.05f}), 0xB8962E, InstanceKind::Gold,
         Shape::Cylinder);
    part(base * translation({0.0f, -0.01f, 0.115f}) * scaling({0.05f, 0.04f, 0.03f}), 0x111316,
         InstanceKind::WeaponSteel, Shape::Bevel);
    // 4 arms with motors and spinning two-blade propellers
    for (int a = 0; a < 4; ++a) {
        const float w = 0.25f * PI + static_cast<float>(a) * 0.5f * PI;
        const Vec3 end{std::sin(w) * 0.17f, 0.012f, std::cos(w) * 0.17f};
        part(base * rotationY(w) * translation({0.0f, 0.005f, 0.09f}) * scaling({0.025f, 0.02f, 0.17f}), 0x22262B,
             InstanceKind::WeaponPolymer, Shape::Box);
        part(base * translation(end) * scaling({0.035f, 0.04f, 0.035f}), 0x15171A, InstanceKind::WeaponSteel,
             Shape::Cylinder);
        const float spin = t * 95.0f * (a % 2 == 0 ? 1.0f : -1.0f) + static_cast<float>(a);
        part(base * translation(end + Vec3{0.0f, 0.025f, 0.0f}) * rotationY(spin) * scaling({0.15f, 0.004f, 0.016f}),
             0x3C4148, InstanceKind::WeaponPolymer, Shape::Box);
    }
    // LED: red with target (pulsing), otherwise blue
    const bool target = d.targetEnemy >= 0 && d.phase == HUNTER_PHASE_ATTACK;
    const float pulse = target ? (0.6f + 0.4f * std::sin(t * 22.0f + static_cast<float>(d.id))) : 0.85f;
    const unsigned int led = target ? scaleRgb(0xFF2418, pulse) : scaleRgb(KS_BLUE, pulse);
    noShadow.push_back(makeInstance(base * translation({0.0f, 0.04f, 0.0f}) * scaling({0.045f, 0.03f, 0.045f}),
                                    led, InstanceKind::Emissive, Shape::Cylinder));
    noShadow.push_back(makeInstance(base * translation({0.0f, -0.01f, 0.13f}) * scaling({0.03f, 0.018f, 0.012f}),
                                    led, InstanceKind::Emissive, Shape::Box));
    // Red contrail during attack
    if (target && length(d.vel) > 4.0f) {
        const Vec3 back = normalized(d.vel) * -1.0f;
        addBeam(noShadow, pos + back * 0.12f, pos + back * 0.75f, 0.012f, scaleRgb(0xFF3A20, 0.75f));
    }
}

} // namespace

void appendSceneKsTurret(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                      SceneFrame& frame, std::vector<Instance>& noShadow) {
    const float t = static_cast<float>(gameTime);
    const KsTurretWorld& w = s.fieldKs.turret;
    for (std::size_t i = 0; i < w.sentries.size(); ++i) {
        drawPlayerSentry(world, s, camera, w.sentries[i], i, t, frame, noShadow);
    }
    for (const HunterDrone& d : w.drones) {
        drawHunterDrone(d, dronePosNow(d, gameTime), t, frame, noShadow);
    }
    cleanupDroneView(w, gameTime);

    // Placement preview: ring on the ground in front of own player (green = clear, red = blocked).
    const PlayerState& p = s.player;
    if (p.ksTurret.sentryPreview && !p.dead && !p.downed) {
        const float dist = world.values() ? world.values()->killstreaks.sentry.placeDistance : 1.5f;
        const Vec3 fwd{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
        const Vec3 center = p.pos + fwd * dist + Vec3{0.0f, 0.03f, 0.0f};
        const bool clear = p.ksTurret.previewClear;
        const float pulse = 0.65f + 0.35f * std::sin(t * 5.0f);
        const unsigned int color = scaleRgb(clear ? 0x3CFF8C : 0xFF4A3A, pulse);
        ksGlowRing(noShadow, center, SENTRY_RADIUS, 0.022f, 14, color, t * 0.8f);
        ksGlowRing(noShadow, center, SENTRY_RADIUS * 0.45f, 0.016f, 8, color, -t * 1.2f);
        if (clear) {
            addBeam(noShadow, center, center + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f}, 0.012f, scaleRgb(color, 0.7f));
        } else {
            const Vec3 r{fwd.z, 0.0f, -fwd.x};
            addBeam(noShadow, center - r * 0.25f - fwd * 0.25f, center + r * 0.25f + fwd * 0.25f, 0.02f, color);
            addBeam(noShadow, center + r * 0.25f - fwd * 0.25f, center - r * 0.25f + fwd * 0.25f, 0.02f, color);
        }
    }
}

void appendKsTurretLights(const GameState& s, SceneFrame& frame, double frameTime) {
    const float t = static_cast<float>(frameTime);
    const KsTurretWorld& w = s.fieldKs.turret;
    for (const PlayerSentry& sg : w.sentries) {
        if (frame.effects.lightCount >= MAX_LIGHTS) return;
        if (sg.muzzleFlash <= 0.08f) continue;
        PointLight l;
        l.pos = sg.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT + 0.05f, 0.0f};
        l.color[0] = 3.2f * sg.muzzleFlash;
        l.color[1] = 1.8f * sg.muzzleFlash;
        l.color[2] = 0.45f * sg.muzzleFlash;
        l.radius = 8.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }
    // Red drone lights (at most two lights so explosions and muzzle flashes keep priority)
    int droneLights = 0;
    for (const HunterDrone& d : w.drones) {
        if (frame.effects.lightCount >= MAX_LIGHTS || droneLights >= 2) return;
        if (d.targetEnemy < 0) continue;
        const float pulse = 0.6f + 0.4f * std::sin(t * 22.0f + static_cast<float>(d.id));
        PointLight l;
        l.pos = d.pos;
        l.color[0] = 1.6f * pulse;
        l.color[1] = 0.12f * pulse;
        l.color[2] = 0.08f * pulse;
        l.radius = 3.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
        ++droneLights;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------------------------------------------------
namespace {
// Top-center bar (like the UAV bar): icon, text, fill level.
void ksBar(const HudContext& ctx, const char* icon, const std::string& text, float ratio, Color color) {
    Icons& ico = icons();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.width);
    const float g = 0.80f * ctx.smallFont;
    const float icoH = std::round(18.0f * m);
    const float pw = 22.0f * m + ico.width(icon, icoH) + 8.0f * m + ctx.hud.textWidth(text, g);
    const float ph = 28.0f * m;
    const float px = mx - 0.5f * pw;
    const float py = ctx.hud.topOccupiedUntil() + 3.0f * m;
    DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{8, 16, 26, 206});
    DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.0f, withAlpha(color, 0.70f));
    float ix = px + 10.0f * m;
    ix += ico.drawWithShadow(icon, ix, py + 0.5f * (ph - icoH) - 1.5f * m, icoH, color) + 8.0f * m;
    ctx.hud.text(text, ix, py + 0.5f * (ph - g) - 1.5f * m, g, color);
    DrawRectangleRec(Rectangle{px + 2.0f * m, py + ph - 4.0f * m, (pw - 4.0f * m) * std::clamp(ratio, 0.0f, 1.0f), 3.0f * m},
                     color);
    ctx.hud.occupyTopUntil(py + ph + 4.0f * m);
}
} // namespace

void drawHudKsTurret(const HudContext& ctx) {
    const GameState& s = ctx.s;
    const KsTurretWorld& w = s.fieldKs.turret;
    const PlayerSentryValues* sw =
        (ctx.extras.world && ctx.extras.world->values()) ? &ctx.extras.world->values()->killstreaks.sentry : nullptr;
    const Color blue{70, 170, 255, 255};

    // 1. Own sentry: remaining time, shots, status
    for (const PlayerSentry& sg : w.sentries) {
        if (!ksOwn(sg.owner, ctx.extras.coopActive, ctx.extras.ownSlot)) continue;
        const int maxShots = sw ? std::max(sw->ammo, 1) : 120;
        const float duration = sw ? std::max(sw->duration, 1.0f) : 45.0f;
        std::string text;
        float ratio = 1.0f;
        if (sg.deployFraction < 1.0f) {
            text = T("events.sentry_deploying", "SENTRY DEPLOYING …");
            ratio = sg.deployFraction;
        } else {
            text = Tf("events.sentry_s_shots", "SENTRY  ·  {0} s  ·  {1} shots",
                      {std::to_string(std::max(0, static_cast<int>(std::ceil(sg.remaining)))), std::to_string(sg.ammo)});
            ratio = std::min(sg.remaining / duration, static_cast<float>(sg.ammo) / static_cast<float>(maxShots));
        }
        const float hp = sg.healthMax > 0.0f ? sg.health / sg.healthMax : 1.0f;
        const Color color = hp < 0.35f ? Color{255, 150, 60, 255} : blue;
        ksBar(ctx, "streak_sentry", text, ratio, color);
        break;
    }

    // 2. Own drones
    int drones = 0, lockedOn = 0;
    for (const HunterDrone& d : w.drones) {
        if (!ksOwn(d.owner, ctx.extras.coopActive, ctx.extras.ownSlot)) continue;
        ++drones;
        if (d.targetEnemy >= 0) ++lockedOn;
    }
    if (drones > 0) {
        const std::string text =
            Tf("events.hunter_drones_airborne_locked_on", "HUNTER DRONES  ·  {0} airborne  ·  {1} locked on",
               {std::to_string(drones), std::to_string(lockedOn)});
        ksBar(ctx, "streak_drones", text, static_cast<float>(drones) / 3.0f, Color{255, 96, 80, 255});
    }

    // 3. Placement mode (only after selecting the turret killstreak, like mortar/napalm) & brief error hints.
    const PlayerState& p = s.player;
    if (p.dead || p.downed || p.bledOut) return;
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.width);
    const Color green{70, 248, 148, 255};
    const Color warnRed{255, 110, 90, 255};

    // Temporary error hints (also outside placement mode, e.g. "Your sentry is still working").
    std::string hint;
    Color color = WHITE;
    switch (p.ksTurret.hint) {
    case KS_TURRET_HINT_NO_SPACE:
        hint = T("events.no_room_for_the_sentry", "No room for the sentry – find a clear spot");
        color = warnRed;
        break;
    case KS_TURRET_HINT_ALREADY_PLACED:
        hint = T("events.your_sentry_is_still_working", "Your sentry is still working");
        color = Color{255, 196, 90, 255};
        break;
    case KS_TURRET_HINT_AIRSPACE_FULL:
        hint = T("events.too_many_drones_in_the", "Too many drones in the air – try again shortly");
        color = Color{255, 196, 90, 255};
        break;
    default:
        break;
    }
    if (hint.empty() && p.ksTurret.sentryPreview && !p.ksTurret.previewClear) {
        hint = T("events.no_room_for_the_sentry_2", "No room for the sentry here");
        color = warnRed;
    }
    if (!hint.empty()) {
        const float gh = 0.84f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(hint, gh);
        const float bw = tw + 22.0f * m;
        const float bh = 28.0f * m;
        const float y = 0.5f * static_cast<float>(ctx.height) - 68.0f * m;
        DrawRectangleRec(Rectangle{mx - 0.5f * bw, y, bw, bh}, Color{24, 12, 10, 215});
        DrawRectangleLinesEx(Rectangle{mx - 0.5f * bw, y, bw, bh}, 1.3f, withAlpha(color, 0.80f));
        ctx.hud.text(hint, mx - 0.5f * tw, y + 0.5f * (bh - gh), gh, color);
    }

    // In placement mode: bottom-center control bar ([LMB] Deploy · [RMB] Cancel), like mortar/napalm.
    if (p.ksTurret.sentryPreview) {
        auto keyText = [&](KeyAction ak, const char* fallback) {
            const int code = ctx.extras.settings ? ctx.extras.settings->keys[static_cast<std::size_t>(ak)]
                                                : defaultKey(ak);
            const std::string shortName = keyShortName(code);
            return shortName.empty() ? std::string(fallback) : shortName;
        };
        const std::string kFire = keyText(KeyAction::Fire, "LMB");
        const std::string kCancel = keyText(KeyAction::Aim, "RMB");
        const std::string prompt =
            Tf("events.deploy_cancel", "[{0}] Deploy  ·  [{1}] Cancel", {kFire, kCancel});
        Icons& ico = icons();
        const float gb = 0.86f * ctx.smallFont;
        const float icoH = std::round(20.0f * m);
        const float tw = ctx.hud.textWidth(prompt, gb);
        const float bw = 26.0f * m + ico.width("streak_sentry", icoH) + 10.0f * m + tw;
        const float bh = 34.0f * m;
        const float margin = 26.0f * m;
        const float bx = mx - 0.5f * bw;
        // Above [B] Workbench / control hint (H - 140*m) and C4 hint (H - 146*m), same height as mortar/napalm with C4.
        const float by = static_cast<float>(ctx.height) - margin - 162.0f * m;
        const Color border = p.ksTurret.previewClear ? green : warnRed;
        ctx.hud.drawRoundedRectAA(Rectangle{bx, by, bw, bh}, 0.25f, 1.6f * m, Color{10, 18, 16, 212},
                                      withAlpha(border, 0.85f));
        float ix = bx + 11.0f * m;
        ix += ico.drawWithShadow("streak_sentry", ix, by + 0.5f * (bh - icoH), icoH, border) + 10.0f * m;
        ctx.hud.text(prompt, ix, by + 0.5f * (bh - gb), gb, WHITE);
    }
}

bool ksTurretHudActive(KillstreakKind kind, const HudContext& ctx) {
    const KsTurretWorld& w = ctx.s.fieldKs.turret;
    const auto own = [&](std::int8_t owner) { return !ctx.extras.coopActive || owner == ctx.extras.ownSlot; };
    if (kind == KillstreakKind::PlayerSentry) {
        for (const PlayerSentry& s : w.sentries) {
            if (own(s.owner)) return true;
        }
    }
    if (kind == KillstreakKind::HunterDrones) {
        for (const HunterDrone& d : w.drones) {
            if (own(d.owner)) return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Audio: synthetic sounds (44.1 kHz) and event mapping
// ---------------------------------------------------------------------------------------------------------------------
namespace {
constexpr double KS_PI = 3.14159265358979323846;

} // namespace

bool generateTrackSoundKsTurret(SoundId sound, SoundPcm& out) {
    constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
    out.channels = 1;
    LcgNoise noise(0x5E7A1C3Du);
    auto alloc = [&](double duration) {
        out.data.assign(static_cast<std::size_t>(duration * RATE), 0.0f);
        return static_cast<int>(out.data.size());
    };
    switch (sound) {
    case SoundId::PlayerSentryDeploy: {
        // Unfolding: two servo whirs (rising) + three metallic locking clacks + short ready beep.
        constexpr double DURATION = 1.25;
        const int n = alloc(DURATION);
        double ph = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double servoF = (t < 0.55) ? 180.0 + 260.0 * t / 0.55 : 240.0 + 180.0 * (t - 0.55) / 0.5;
            ph += 2.0 * KS_PI * servoF / RATE;
            const double servo = (t < 1.05 ? 0.32 : 0.0) * (std::sin(ph) + 0.4 * std::sin(3.0 * ph)) *
                                 (0.7 + 0.3 * std::sin(2.0 * KS_PI * 31.0 * t));
            const double r = noise.next();
            lp += 0.35 * (r - lp);
            double clack = 0.0;
            for (double k : {0.18, 0.52, 0.98}) {
                if (t >= k && t < k + 0.06) {
                    const double tk = t - k;
                    clack += std::exp(-tk * 90.0) * (0.8 * lp + 0.6 * std::sin(2.0 * KS_PI * 1850.0 * tk));
                }
            }
            const double beep = (t > 1.08 && t < 1.2) ? 0.35 * std::sin(2.0 * KS_PI * 1480.0 * t) : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(servo + clack + beep) * fadeInOut(t, DURATION, 0.01, 0.05));
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }
    case SoundId::PlayerSentryShot: {
        // Short, dry rifle shot (brighter than the Engineer turret): crack + mechanism clack.
        constexpr double DURATION = 0.22;
        const int n = alloc(DURATION);
        double lp = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.next();
            lp += 0.55 * (r - lp);
            lp2 += 0.08 * (r - lp2);
            const double crack = std::exp(-t * 55.0) * (0.9 * lp + 1.4 * lp2) + 0.5 * std::exp(-t * 30.0) *
                                                                                    std::sin(2.0 * KS_PI * 95.0 * t);
            const double mech = (t > 0.035 && t < 0.07) ? 0.25 * std::exp(-(t - 0.035) * 120.0) *
                                                              std::sin(2.0 * KS_PI * 2300.0 * t)
                                                        : 0.0;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.6 * (crack + mech)) *
                                                                       fadeInOut(t, DURATION, 0.0005, 0.06));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }
    case SoundId::PlayerSentryBreak: {
        // Sparking + falling servo whine + metallic clatter.
        constexpr double DURATION = 1.1;
        const int n = alloc(DURATION);
        double ph = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 520.0 * std::exp(-t * 2.6) + 60.0;
            ph += 2.0 * KS_PI * f / RATE;
            const double whine = 0.45 * std::sin(ph) * std::exp(-t * 1.8);
            const double r = noise.next();
            const double sparks = (std::fmod(t * 23.0, 1.0) < 0.35 ? 0.5 : 0.08) * r * std::exp(-t * 2.2);
            const double clatter = 0.6 * std::exp(-t * 14.0) *
                                   (std::sin(2.0 * KS_PI * 410.0 * t) + 0.7 * std::sin(2.0 * KS_PI * 1170.0 * t));
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(whine + sparks + clatter) * fadeInOut(t, DURATION, 0.002, 0.2));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }
    case SoundId::HunterDroneLaunch: {
        // Rotors spin up: rising hum with air rush.
        constexpr double DURATION = 0.6;
        const int n = alloc(DURATION);
        double ph = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 110.0 + 210.0 * (1.0 - std::exp(-t * 6.0));
            ph += 2.0 * KS_PI * f / RATE;
            const double saw = 2.0 * (ph / (2.0 * KS_PI) - std::floor(ph / (2.0 * KS_PI) + 0.5));
            const double r = noise.next();
            lp += 0.12 * (r - lp);
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(
                (0.55 * saw + 0.25 * std::sin(2.0 * ph) + 0.5 * lp) * std::min(t / 0.08, 1.0) * fadeInOut(t, DURATION, 0.0, 0.2));
        }
        normalizePcm(out.data, 0.75f);
        return true;
    }
    case SoundId::HunterDroneWhir: {
        // Propeller hum (0.55 s, seamless enough to restart every 0.5 s).
        constexpr double DURATION = 0.55;
        const int n = alloc(DURATION);
        double ph = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 318.0 + 6.0 * std::sin(2.0 * KS_PI * 7.0 * t);
            ph += 2.0 * KS_PI * f / RATE;
            const double saw = 2.0 * (ph / (2.0 * KS_PI) - std::floor(ph / (2.0 * KS_PI) + 0.5));
            const double r = noise.next();
            lp += 0.1 * (r - lp);
            const double beat = 0.75 + 0.25 * std::sin(2.0 * KS_PI * 4.0 * 318.0 / 50.0 * t);
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(
                (0.5 * saw + 0.2 * std::sin(2.0 * ph) + 0.3 * lp) * beat * fadeInOut(t, DURATION, 0.05, 0.08));
        }
        normalizePcm(out.data, 0.6f);
        return true;
    }
    case SoundId::HunterDroneExplosion: {
        // Bright, sharp blast (the large explosion also plays SoundId::Explosion).
        constexpr double DURATION = 0.7;
        const int n = alloc(DURATION);
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.next();
            lp += 0.3 * (r - lp);
            const double blast = std::exp(-t * 18.0) * (0.9 * lp + 0.5 * r) +
                                 0.7 * std::exp(-t * 9.0) * std::sin(2.0 * KS_PI * (70.0 - 30.0 * t) * t);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.8 * blast) * fadeInOut(t, DURATION, 0.0005, 0.25));
        }
        normalizePcm(out.data, 0.95f);
        return true;
    }
    default:
        return false;
    }
}

bool playTrackEventKsTurret(const Event& e, const SoundEventContext& ctx) {
    switch (e.kind) {
    case EventKind::PlayerSentryDeploy:
        ctx.audio.play(SoundId::PlayerSentryDeploy, &e.pos, 1.0f, ctx.pitch(0.03f), 0.0f, ctx.occluded(e.pos));
        return true;
    case EventKind::PlayerSentryShot:
        ctx.audio.play(SoundId::PlayerSentryShot, &e.pos, 0.95f, ctx.pitch(0.05f), e.delay,
                       ctx.occluded(e.pos));
        return true;
    case EventKind::PlayerSentryDestroyed:
        // value 1 = destroyed (loud), 2 = empty/expired (quieter, lower: powers down)
        ctx.audio.play(SoundId::PlayerSentryBreak, &e.pos, e.value == 1 ? 1.0f : 0.6f, e.value == 1 ? 1.0f : 0.7f, 0.0f,
                       ctx.occluded(e.pos));
        return true;
    case EventKind::PlayerSentryLock:
        // only the owner hears it: short lock-on beep
        ctx.audio.play(SoundId::ToggleMode, nullptr, 0.35f, 1.75f);
        return true;
    case EventKind::HunterDroneLaunch:
        ctx.audio.play(SoundId::HunterDroneLaunch, &e.pos, 0.9f, ctx.pitch(0.06f), 0.0f, ctx.occluded(e.pos));
        return true;
    case EventKind::HunterDroneLock:
        // intensity 0 = propeller hum (everyone hears it spatially), 1 = target locked (owner only, beep)
        if (e.strength >= 0.99f) {
            ctx.audio.play(SoundId::ToggleMode, nullptr, 0.4f, 2.1f);
        } else {
            ctx.audio.play(SoundId::HunterDroneWhir, &e.pos, 0.8f, 0.97f + 0.06f * static_cast<float>((e.value & 3)) / 3.0f,
                           0.0f, ctx.occluded(e.pos));
        }
        return true;
    case EventKind::HunterDroneExplosion:
        ctx.audio.play(SoundId::HunterDroneExplosion, &e.pos, 1.0f, ctx.pitch(0.06f), 0.0f, ctx.occluded(e.pos));
        return true;
    default:
        return false;
    }
}

} // namespace milly
