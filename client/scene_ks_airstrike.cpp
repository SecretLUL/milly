// Killstreaks (airstrike): Jammer Pulse (EMP flyover) and Napalm Strike.
//   - World & lights: Jammer drone flyover, blue-white EMP wave, sparks/flicker on affected enemies,
//     Napalm preview (ground carpet), inbound warning outline, low-flying Napalm jet, burning carpet.
//   - 1st-person: Napalm laser targeter.
//   - HUD: aiming reticle + roof warning + control bar, remaining-time chips, EMP flash.
//   - Audio: synthetic sounds JammerFlyover .. NapalmBurn and event dispatcher.
#include "client/arm_colors.h"
#include "client/audio_extras.h"
#include "client/color.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"

#include "core/figures.h"
#include "core/math.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr unsigned int NAPALM_ORANGE = 0xFF8A1E;
constexpr unsigned int NAPALM_WARN_RED = 0xFF3A16;
constexpr unsigned int EMP_BLUE = 0x6FD8FF;
constexpr unsigned int EMP_WHITE = 0xE6F7FF;

// Thin box from a to b.
Mat4 boxBetween(Vec3 a, Vec3 b, float thickness) {
    const Vec3 d = b - a;
    const float l = std::max(length(d), 1.0e-4f);
    const Vec3 z = d * (1.0f / l);
    Vec3 x = cross(Vec3{0.0f, 1.0f, 0.0f}, z);
    x = length(x) > 1.0e-3f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = cross(z, x);
    const Vec3 m = (a + b) * 0.5f;
    Mat4 r;
    r.m[0] = x.x * thickness, r.m[1] = x.y * thickness, r.m[2] = x.z * thickness;
    r.m[4] = y.x * thickness, r.m[5] = y.y * thickness, r.m[6] = y.z * thickness;
    r.m[8] = z.x * l, r.m[9] = z.y * l, r.m[10] = z.z * l;
    r.m[12] = m.x, r.m[13] = m.y, r.m[14] = m.z;
    return r;
}

constexpr LaserDotStyle NAPALM_LASER_STYLE{0.0020f, 0.0065f, 0.12f, 0.0025f, 0.30f, 0.004f, 0.48f};

// Smooth clock: state times jump (co-op client: 30 packets/s). For fast-flying jets, maintain a smooth
// time from frame time `now` that gently tracks the raw state time `raw` (visual only).
struct SmoothClock {
    std::uint32_t key = 0;
    double offset = 0.0;
    bool set = false;
};
std::array<SmoothClock, 16> g_clocks{};

double smoothTime(std::uint32_t key, double raw, double now) {
    SmoothClock& u = g_clocks[key % g_clocks.size()];
    if (!u.set || u.key != key || std::fabs(now + u.offset - raw) > 0.12) {
        u.key = key;
        u.offset = raw - now;
        u.set = true;
    }
    u.offset += 0.08 * ((raw - now) - u.offset);
    return now + u.offset;
}

std::uint32_t zoneKey(const NapalmZone& f) {
    const auto a = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(f.center.x * 10.0f)));
    const auto b = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(f.center.z * 10.0f)));
    const auto c = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(f.dir * 100.0f)));
    return 0x4E41u ^ (a * 73856093u) ^ (b * 19349663u) ^ (c * 83492791u);
}

// Napalm carpet time: < 0 = jet inbound (seconds until impact), >= 0 = seconds since impact.
double napalmTime(const NapalmZone& f, double now) {
    const double raw = f.warning > 0.0f ? -static_cast<double>(f.warning) : static_cast<double>(f.age);
    return smoothTime(zoneKey(f), raw, now);
}

// Impact height per grid cell from top to bottom, computed from world blocks (co-op client has no server physics).
float impactHeight(const World& world, float x, float z, float fromY) {
    const Vec3 start{x, fromY + 30.0f, z};
    float best = 60.0f;
    bool found = false;
    for (const Block& b : world.blocks()) {
        if (b.kind == BlockKind::Railing || b.kind == BlockKind::Marker) continue;
        const float half = 0.5f * std::sqrt(b.size.x * b.size.x + b.size.z * b.size.z) + 0.2f;
        if (std::fabs(start.x - b.center.x) > half || std::fabs(start.z - b.center.z) > half) continue;
        const float d = rayHitsBox(start, {0.0f, -1.0f, 0.0f}, b.transform());
        if (d >= 0.0f && d < best) {
            best = d;
            found = true;
        }
    }
    return found ? start.y - best : fromY;
}

struct HeightCache {
    std::uint32_t key = 0;
    bool set = false;
    std::vector<float> heights;
};
std::array<HeightCache, 8> g_heights{};

std::vector<float> computeCellHeights(const World& world, const NapalmZone& f) {
    const int nl = napalmCellsAlong(f), nq = napalmCellsAcross(f);
    std::vector<float> h(static_cast<std::size_t>(nl * nq), f.center.y);
    for (int i = 0; i < nl; ++i) {
        for (int j = 0; j < nq; ++j) {
            const Vec3 c = napalmCellCenter(f, i, j);
            h[static_cast<std::size_t>(i * nq + j)] = impactHeight(world, c.x, c.z, f.center.y);
        }
    }
    return h;
}

const std::vector<float>& cellHeights(const World& world, const NapalmZone& f) {
    const std::uint32_t s = zoneKey(f);
    HeightCache& c = g_heights[s % g_heights.size()];
    if (!c.set || c.key != s) {
        c.key = s;
        c.set = true;
        c.heights = computeCellHeights(world, f);
    }
    return c.heights;
}

// Carpet outline on the ground (follows impact heights) + directional chevrons along jet flight path.
void drawCarpetOutline(std::vector<Instance>& target, const NapalmZone& f, const std::vector<float>& h,
                       unsigned int color, unsigned int arrowColor, float thickness) {
    const int nl = napalmCellsAlong(f), nq = napalmCellsAcross(f);
    const Vec3 dir{std::sin(f.dir), 0.0f, std::cos(f.dir)};
    const Vec3 right{-dir.z, 0.0f, dir.x};
    const float hl = 0.5f * f.length, hb = 0.5f * f.width;
    auto pt = [&](float along, float perp, float y) { return Vec3{f.center.x, y, f.center.z} + dir * along + right * perp; };
    auto heightAt = [&](int i, int j) {
        const std::size_t idx = static_cast<std::size_t>(std::clamp(i, 0, nl - 1) * nq + std::clamp(j, 0, nq - 1));
        return (idx < h.size() ? h[idx] : f.center.y) + 0.07f;
    };
    const float zl = f.length / static_cast<float>(nl), zq = f.width / static_cast<float>(nq);
    for (int i = 0; i < nl; ++i) {
        const float a = -hl + static_cast<float>(i) * zl, b = a + zl;
        addBeam(target, pt(a, -hb, heightAt(i, 0)), pt(b, -hb, heightAt(i, 0)), thickness, color);
        addBeam(target, pt(a, hb, heightAt(i, nq - 1)), pt(b, hb, heightAt(i, nq - 1)), thickness, color);
    }
    for (int j = 0; j < nq; ++j) {
        const float a = -hb + static_cast<float>(j) * zq, b = a + zq;
        addBeam(target, pt(-hl, a, heightAt(0, j)), pt(-hl, b, heightAt(0, j)), thickness, color);
        addBeam(target, pt(hl, a, heightAt(nl - 1, j)), pt(hl, b, heightAt(nl - 1, j)), thickness, color);
    }
    for (int p = -1; p <= 1; ++p) {
        const float l = static_cast<float>(p) * 0.3f * f.length;
        const int i = std::clamp(static_cast<int>((l + hl) / zl), 0, nl - 1);
        const float y = heightAt(i, nq / 2);
        const Vec3 tip = pt(l + 0.9f, 0.0f, y);
        addBeam(target, pt(l - 0.6f, -1.2f, y), tip, thickness, arrowColor);
        addBeam(target, pt(l - 0.6f, 1.2f, y), tip, thickness, arrowColor);
    }
}

// --- Jammer drone (counter-drone with EMP emitter) ---
constexpr float JAMMER_HEIGHT = 36.0f;
constexpr float JAMMER_DIST = 95.0f;
const Vec3 JAMMER_DIR = normalized(Vec3{1.0f, 0.0f, 0.38f});

const Values* g_values = nullptr;

double jammerFlightTime(const GameState& s, const Values* values, double now) {
    const KsAirstrikeWorld& w = s.fieldKs.airstrike;
    const float warn = values ? std::max(values->killstreaks.jammerPulse.warningTime, 0.1f) : 2.0f;
    const float debuff = values ? values->killstreaks.jammerPulse.debuffDuration : 15.0f;
    double raw = -1.0;
    if (w.jammerIncoming > 0.0f) {
        raw = static_cast<double>(warn - w.jammerIncoming);
    } else if (w.jammerRemaining > 0.0f) {
        raw = static_cast<double>(warn + std::max(debuff - w.jammerRemaining, 0.0f));
    }
    if (raw < 0.0) return -1.0;
    return std::max(smoothTime(0x5701u, raw, now), 0.0);
}

Vec3 jammerDronePos(double flightTime, float warn) {
    const float v = JAMMER_DIST / std::max(warn, 0.1f);
    const float s = -JAMMER_DIST + v * static_cast<float>(flightTime);
    return JAMMER_PULSE_CENTER + Vec3{0.0f, JAMMER_HEIGHT, 0.0f} + JAMMER_DIR * s;
}

void drawJammerDrone(SceneFrame& frame, std::vector<Instance>& shadowless, Vec3 pos, float t) {
    const float yaw = std::atan2(JAMMER_DIR.x, JAMMER_DIR.z);
    const Mat4 d = translation(pos) * rotationY(yaw) * rotationZ(0.06f * std::sin(t * 1.7f)) * scaling({1.5f, 1.5f, 1.5f});
    frame.world.push_back(makeInstance(d * scaling({0.62f, 0.40f, 4.20f}), 0x2C333B, InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(d * translation({0.0f, 0.16f, 1.30f}) * scaling({0.40f, 0.22f, 1.10f}), 0x3A434D,
                                       InstanceKind::Normal, Shape::Bevel));
    for (float side : {-1.0f, 1.0f}) {
        frame.world.push_back(makeInstance(d * translation({side * 1.55f, -0.02f, -0.55f}) * rotationY(side * 0.62f) *
                                               scaling({2.90f, 0.11f, 1.35f}),
                                           0x262C33, InstanceKind::Normal, Shape::Bevel));
        frame.world.push_back(makeInstance(d * translation({side * 0.45f, 0.42f, -1.65f}) * rotationZ(side * -0.45f) *
                                               scaling({0.08f, 0.72f, 0.62f}),
                                           0x323A43, InstanceKind::Normal, Shape::Wedge));
        shadowless.push_back(makeInstance(d * translation({side * 2.85f, 0.0f, -1.45f}) * scaling({0.20f, 0.14f, 0.24f}),
                                          side < 0.0f ? 0xFF2A20 : 0x34FF70, InstanceKind::Emissive, Shape::Bevel));
    }
    const float pulse = 0.65f + 0.35f * std::sin(t * 11.0f);
    shadowless.push_back(makeInstance(d * translation({0.0f, -0.30f, 0.20f}) * scaling({0.95f, 0.10f, 0.95f}),
                                      scaleRgbRounded(EMP_BLUE, pulse), InstanceKind::Emissive, Shape::Cylinder));
    shadowless.push_back(makeInstance(d * translation({0.0f, -0.36f, 0.20f}) * scaling({0.42f, 0.10f, 0.42f}),
                                      EMP_WHITE, InstanceKind::Emissive, Shape::Cylinder));
    shadowless.push_back(makeInstance(d * translation({0.0f, 0.02f, -2.20f}) * rotationX(0.5f * PI) *
                                          scaling({0.34f, 0.18f, 0.34f}),
                                      0x9FE8FF, InstanceKind::Emissive, Shape::Cylinder));
    if (!frame.effects.thermal) {
        float trail[3];
        linearFrom(0xC8D8E8, trail);
        for (int i = 1; i <= 6; ++i) {
            const float fi = static_cast<float>(i);
            const Vec3 p = pos - JAMMER_DIR * (3.2f * fi) + Vec3{0.0f, 0.05f * fi, 0.0f};
            const float r = 0.45f + 0.22f * fi;
            frame.soft.push_back(makeSoftParticle(translation(p) * scaling({r, r, r * 2.2f}), trail, 0.32f * (1.0f - fi / 7.0f),
                                                  0.15f, 0.0f, 0.6f, fi * 1.7f));
        }
    }
}

// --- Napalm jet (low-flying attack jet) ---
constexpr float NAPALM_JET_HEIGHT = 17.0f;

void drawNapalmJet(SceneFrame& frame, std::vector<Instance>& shadowless, const NapalmZone& f, double time, float t,
                   float carpetY) {
    const Vec3 dir{std::sin(f.dir), 0.0f, std::cos(f.dir)};
    const float v = f.length / NAPALM_IGNITE_DURATION;
    const float s = -0.5f * f.length + v * static_cast<float>(time);
    const float climb = time > 0.4 ? 6.0f * static_cast<float>((time - 0.4) * (time - 0.4)) : 0.0f;
    const Vec3 pos = Vec3{f.center.x, carpetY + NAPALM_JET_HEIGHT + climb, f.center.z} + dir * s;
    const float pitch = time > 0.4 ? -0.25f * std::min(static_cast<float>(time - 0.4), 1.0f) : 0.0f;
    const Mat4 j = translation(pos) * rotationY(f.dir) * rotationX(pitch);
    constexpr unsigned int CAMO = 0x4C5546, DARK = 0x2C3129;
    frame.world.push_back(makeInstance(j * scaling({1.05f, 1.00f, 8.2f}), CAMO, InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(j * translation({0.0f, 0.0f, 4.6f}) * rotationX(0.5f * PI) * scaling({0.95f, 1.6f, 0.95f}),
                                       DARK, InstanceKind::Normal, Shape::Cone));
    frame.world.push_back(makeInstance(j * translation({0.0f, 0.55f, 2.4f}) * scaling({0.62f, 0.42f, 1.7f}), 0x6F8A99,
                                       InstanceKind::Glass, Shape::Bevel));
    frame.world.push_back(makeInstance(j * translation({0.0f, -0.05f, 0.2f}) * scaling({10.4f, 0.16f, 2.2f}), CAMO,
                                       InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(j * translation({0.0f, 0.95f, -3.3f}) * scaling({0.14f, 1.7f, 1.5f}), DARK,
                                       InstanceKind::Normal, Shape::Wedge));
    frame.world.push_back(makeInstance(j * translation({0.0f, 0.15f, -3.5f}) * scaling({3.6f, 0.12f, 1.1f}), CAMO,
                                       InstanceKind::Normal, Shape::Bevel));
    if (time < -0.05) {
        for (float side : {-1.0f, 1.0f}) {
            frame.world.push_back(makeInstance(j * translation({side * 2.4f, -0.45f, 0.3f}) * rotationX(0.5f * PI) *
                                                   scaling({0.42f, 2.2f, 0.42f}),
                                               0x6B6A58, InstanceKind::Normal, Shape::Cylinder));
        }
    }
    const float flicker = 0.8f + 0.2f * std::sin(t * 40.0f);
    shadowless.push_back(makeInstance(j * translation({0.0f, 0.0f, -4.35f}) * rotationX(0.5f * PI) *
                                          scaling({0.66f * flicker, 0.5f, 0.66f * flicker}),
                                      0xFFB040, InstanceKind::Emissive, Shape::Cylinder));
    shadowless.push_back(makeInstance(j * translation({0.0f, 0.0f, -5.0f}) * rotationX(-0.5f * PI) *
                                          scaling({0.5f, 1.4f * flicker, 0.5f}),
                                      0xFF6A1C, InstanceKind::Emissive, Shape::Cone));
    for (float side : {-1.0f, 1.0f}) {
        shadowless.push_back(makeInstance(j * translation({side * 5.15f, -0.05f, 0.0f}) * scaling({0.18f, 0.14f, 0.24f}),
                                          side < 0.0f ? 0xFF2A20 : 0x34FF70, InstanceKind::Emissive, Shape::Bevel));
    }
    if (time > -0.3 && time < 0.55) {
        for (int k = 0; k < 4; ++k) {
            const float fk = static_cast<float>(k);
            const float tk = static_cast<float>(time) + 0.3f - 0.07f * fk;
            if (tk <= 0.0f) continue;
            const float drop = std::min(0.5f * 9.81f * 2.2f * tk * tk + 2.0f * tk, NAPALM_JET_HEIGHT + climb);
            const Vec3 p = Vec3{f.center.x, pos.y - 0.5f - drop, f.center.z} + dir * (s - 2.0f - 6.0f * fk + 14.0f * tk) +
                           Vec3{-dir.z, 0.0f, dir.x} * ((k % 2 == 0) ? 1.2f : -1.2f);
            if (p.y < carpetY + 0.3f) continue;
            frame.world.push_back(makeInstance(translation(p) * rotationY(f.dir) * rotationX(0.5f * PI + 3.0f * tk) *
                                                   scaling({0.4f, 1.9f, 0.4f}),
                                               0x6B6A58, InstanceKind::Normal, Shape::Cylinder));
        }
    }
}

const PlayerState& viewPlayer(const GameState& s) {
    return (s.player.bledOut && s.spectator.active) ? s.spectator.player : s.player;
}

struct NapalmPreview {
    bool valid = false;
    bool roof = false;
    MortarPreview mv;
    NapalmZone f;
};

NapalmPreview computeNapalmPreview(const World& world, const GameState& s, const CameraData& camera) {
    NapalmPreview nv;
    const Values* values = world.values();
    const float range = values ? values->killstreaks.napalm.targetRange : 120.0f;
    nv.mv = computeMortarPreview(world, s, camera);
    nv.valid = nv.mv.valid && nv.mv.distance <= range;
    nv.roof = nv.mv.roofBlocked;
    nv.f.center = nv.mv.groundPos;
    nv.f.dir = camera.yaw;
    nv.f.length = values ? values->killstreaks.napalm.length : 22.0f;
    nv.f.width = values ? values->killstreaks.napalm.width : 6.0f;
    nv.f.warning = 1.0f;
    return nv;
}

void buildNapalmTargeter(const GameState& s, const CameraData& camera, double gameTime, bool roofBlocked,
                         bool targetValid, std::vector<Instance>& nearView, Vec3* laserOrigin, Vec3* laserDir) {
    const ViewState& a = s.view;
    const Mat4 cam0 = cameraTransform(camera);
    const unsigned int SLEEVE = armColors().sleeve, CUFF = armColors().cuff,
                       GLOVE = armColors().glove, KNUCKLES = armColors().knuckle;
    const Vec3 shoulderRight{0.20f, -0.32f, -0.08f};
    auto arm = [&](Vec3 shoulder, Vec3 handPos, const Mat4& handRot) {
        const Vec3 elbow = (shoulder + handPos) * 0.5f + Vec3{0.06f, -0.10f, 0.02f};
        nearView.push_back(makeInstance(cam0 * boxBetween(shoulder, elbow, 0.066f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        nearView.push_back(makeInstance(cam0 * boxBetween(elbow, handPos, 0.060f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        const Vec3 dir = normalized(handPos - elbow);
        const Vec3 cuff = handPos - dir * 0.030f;
        nearView.push_back(makeInstance(cam0 * boxBetween(cuff - dir * 0.020f, cuff + dir * 0.020f, 0.064f),
                                        CUFF, InstanceKind::Normal, Shape::Bevel));
        const Mat4 handM = cam0 * translation(handPos) * handRot;
        nearView.push_back(makeInstance(handM * scaling({0.052f, 0.064f, 0.062f}), GLOVE, InstanceKind::Normal, Shape::Bevel));
        nearView.push_back(makeInstance(handM * translation({0.0f, 0.024f, 0.012f}) * scaling({0.044f, 0.018f, 0.032f}),
                                        KNUCKLES, InstanceKind::Normal, Shape::Bevel));
    };

    Vec3 p{0.155f, -0.140f, 0.345f};
    p.x += 0.010f * std::sin(a.bobPhase) * a.bobStrength + 0.18f * a.swayYaw;
    p.y += (0.008f * std::cos(2.0f * a.bobPhase) - 0.003f) * a.bobStrength - 0.028f * a.landing;
    const float yaw = -0.09f + 1.15f * a.swayYaw;
    const float pitch = 0.02f + 1.05f * a.swayPitch;
    const Mat4 devLocal = translation(p) * rotationY(yaw) * rotationX(pitch) * rotationZ(0.05f);
    const Mat4 devWorld = cam0 * devLocal;

    nearView.push_back(makeInstance(devWorld * scaling({0.068f, 0.056f, 0.135f}), 0x2A2C26, InstanceKind::Normal, Shape::Bevel));
    nearView.push_back(makeInstance(devWorld * translation({0.0f, -0.002f, -0.006f}) * scaling({0.074f, 0.036f, 0.088f}),
                                    0x1B1C18, InstanceKind::Normal, Shape::Bevel));
    nearView.push_back(makeInstance(devWorld * translation({0.0f, -0.050f, -0.015f}) * rotationX(0.22f) *
                                        scaling({0.034f, 0.072f, 0.042f}),
                                    0x1B1F23, InstanceKind::Normal, Shape::Bevel));
    for (float side : {-1.0f, 1.0f}) {
        nearView.push_back(makeInstance(devWorld * translation({side * 0.0372f, 0.012f, 0.020f}) *
                                            scaling({0.002f, 0.010f, 0.070f}),
                                        0xC8461A, InstanceKind::Normal, Shape::Box));
    }
    const Mat4 tubeAxis = rotationX(0.5f * PI);
    nearView.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, 0.078f}) * tubeAxis * scaling({0.042f, 0.048f, 0.042f}),
                                    0x1C2024, InstanceKind::Normal, Shape::Cylinder));
    nearView.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, 0.098f}) * tubeAxis * scaling({0.048f, 0.014f, 0.048f}),
                                    0x35302A, InstanceKind::Normal, Shape::Cylinder));
    const unsigned int lens = roofBlocked ? 0xFF3A18 : (targetValid ? 0xFF9428 : 0xA8581C);
    nearView.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, 0.104f}) * tubeAxis * scaling({0.028f, 0.006f, 0.028f}),
                                    lens, InstanceKind::Emissive, Shape::Cylinder));
    nearView.push_back(makeInstance(devWorld * translation({0.0f, 0.034f, -0.005f}) * scaling({0.042f, 0.020f, 0.086f}),
                                    0x2C333B, InstanceKind::Normal, Shape::Bevel));
    nearView.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, -0.066f}) * scaling({0.052f, 0.036f, 0.010f}),
                                    0x14171A, InstanceKind::Normal, Shape::Bevel));
    const float ledPulse = roofBlocked ? (0.55f + 0.45f * std::sin(static_cast<float>(gameTime) * 10.0f)) : 1.0f;
    const unsigned int led = scaleRgbRounded(roofBlocked ? 0xFF3A18 : (targetValid ? 0xFF9A2A : 0xFF3E30), ledPulse);
    nearView.push_back(makeInstance(devWorld * translation({0.0f, 0.006f, -0.071f}) * scaling({0.036f, 0.012f, 0.004f}), led,
                                    InstanceKind::Emissive, Shape::Box));
    const Vec3 gripHand = transformPoint(devLocal, {0.010f, -0.052f, -0.018f});
    arm(shoulderRight, gripHand, rotationY(yaw) * rotationX(pitch));
    if (laserOrigin) *laserOrigin = transformPoint(devLocal, {0.0f, 0.004f, 0.107f});
    if (laserDir) *laserDir = normalized(transformDirection(devLocal, {0.0f, 0.0f, 1.0f}));
}

void drawBurningCarpet(const NapalmZone& f, const std::vector<float>& h, double time, float t, SceneFrame& frame,
                       std::vector<Instance>& shadowless) {
    const int nl = napalmCellsAlong(f), nq = napalmCellsAcross(f);
    const float zl = f.length / static_cast<float>(nl), zq = f.width / static_cast<float>(nq);
    const float fadeOut = smoothstep((f.duration - static_cast<float>(time)) / 1.5f);
    if (fadeOut <= 0.01f) return;
    float fYellow[3], fOrange[3], fRed[3], smoke[3];
    linearFrom(0xFFE064, fYellow);
    linearFrom(0xFF6814, fOrange);
    linearFrom(0xC8240A, fRed);
    linearFrom(0x221C1A, smoke);
    const Vec3 dir{std::sin(f.dir), 0.0f, std::cos(f.dir)};
    const Vec3 right{-dir.z, 0.0f, dir.x};
    for (int i = 0; i < nl; ++i) {
        const float along = -0.5f * f.length + (static_cast<float>(i) + 0.5f) * zl;
        const float ignite = (along + 0.5f * f.length) / f.length * NAPALM_IGNITE_DURATION;
        const float local = static_cast<float>(time) - ignite;
        if (local < 0.0f) continue;
        const float buildup = smoothstep(local / 0.35f);
        const float strength = buildup * fadeOut;
        for (int j = 0; j < nq; ++j) {
            const Vec3 c = napalmCellCenter(f, i, j);
            const std::size_t idx = static_cast<std::size_t>(i * nq + j);
            const Vec3 p{c.x, idx < h.size() ? h[idx] : f.center.y, c.z};
            const float fi = static_cast<float>(i * 7 + j * 3);
            const float flicker = 0.78f + 0.22f * std::sin(t * 13.0f + fi * 1.9f);
            frame.world.push_back(makeInstance(translation(p + Vec3{0.0f, 0.012f, 0.0f}) * rotationY(f.dir) *
                                                   scaling({zq * 1.02f, 0.024f, zl * 1.04f}),
                                               0x17110D, InstanceKind::Normal, Shape::Box));
            for (int q = 0; q < 3; ++q) {
                const float fq = fi * 3.0f + static_cast<float>(q);
                const float ox = (hash01(fq, 11.0f) - 0.5f) * zq * 0.70f;
                const float oz = (hash01(fq, 13.0f) - 0.5f) * zl * 0.70f;
                const float sz = 0.45f + 0.55f * hash01(fq, 17.0f);
                const float fl = 0.72f + 0.28f * std::sin(t * (8.0f + 4.0f * hash01(fq, 19.0f)) + fq);
                const Vec3 pp = p + right * ox + dir * oz + Vec3{0.0f, 0.026f + 0.003f * static_cast<float>(q), 0.0f};
                shadowless.push_back(makeInstance(translation(pp) * rotationY(6.2832f * hash01(fq, 23.0f)) *
                                                      scaling({sz * 1.05f * fl, 0.02f, sz * 0.70f * fl}),
                                                  scaleRgbRounded(q == 0 ? 0xFF6A18 : 0xD8380A, strength * fl),
                                                  InstanceKind::Emissive, Shape::Cylinder));
            }
            shadowless.push_back(makeInstance(translation(p + Vec3{(hash01(fi, 29.0f) - 0.5f) * 0.6f, 0.036f, 0.0f}) *
                                                  scaling({0.34f * flicker, 0.018f, 0.28f * flicker}),
                                              scaleRgbRounded(0xFFC23A, strength * flicker), InstanceKind::Emissive,
                                              Shape::Cylinder));
            for (int k = 0; k < 2; ++k) {
                const float fk = static_cast<float>(k);
                const float flame = 0.80f + 0.28f * std::sin(t * (11.0f + fi * 0.37f) + fi * 2.1f + fk * 1.3f);
                const float w = (0.85f + 0.30f * hash01(fi, fk + 3.0f)) * strength * flame;
                const float height = (1.35f + 0.95f * hash01(fk, fi) + 0.6f * flame) * strength;
                const Vec3 pos = p + right * ((hash01(fi + fk, 5.0f) - 0.5f) * zq * 0.8f) +
                                 dir * ((hash01(fi, fk + 7.0f) - 0.5f) * zl * 0.7f) + Vec3{0.0f, 0.48f * height, 0.0f};
                const float* color = k == 0 ? ((i + j) % 2 == 0 ? fYellow : fOrange) : fRed;
                frame.soft.push_back(makeSoftParticle(translation(pos) * rotationY(t * 1.1f + fi) * scaling({w, height, w}),
                                                      color, 2.3f * strength, 1.0f, 0.60f, 0.82f,
                                                      t * 3.1f + fi * 1.7f + fk * 4.0f));
            }
            if (!frame.effects.thermal && (i + j) % 2 == 0) {
                const float phase = std::fmod(t * 0.5f + fi * 0.13f, 1.0f);
                const Vec3 rPos = p + Vec3{0.3f * std::sin(t * 1.3f + fi), 1.8f + phase * 4.2f, 0.3f * std::cos(t * 1.1f + fi)};
                const float rad = (0.7f + 0.9f * phase) * strength;
                frame.soft.push_back(makeSoftParticle(translation(rPos) * scaling({rad * 2.0f, rad * 1.8f, rad * 2.0f}),
                                                      smoke, 0.55f * (1.0f - phase) * strength, 0.05f, 0.0f, 0.86f,
                                                      fi * 2.3f + t));
            }
        }
    }
}

void drawJammerSparks(std::vector<Instance>& target, const SoldierState& g, std::size_t index, float t) {
    const float scale = std::clamp(g.figure.bulk > 1.5f ? g.figure.bulk : 1.0f, 1.0f, 2.0f);
    const bool stunned = g.blinded > 0.01f;
    const int count = stunned ? 14 : 6;
    const float tick = std::floor(t * (stunned ? 24.0f : 14.0f));
    const float fi = static_cast<float>(index);
    const Vec3 base = g.figure.pos;
    for (int k = 0; k < count; ++k) {
        const float fk = static_cast<float>(k);
        if (hash01(fi * 3.1f + fk, tick) < (stunned ? 0.2f : 0.4f)) continue;
        const float w = 2.0f * PI * hash01(fk + 0.5f, tick + fi);
        const float height = (0.3f + 1.5f * hash01(fk + fi, tick * 0.7f)) * scale;
        const float r = (0.20f + 0.20f * hash01(fk * 1.7f, tick + 2.0f)) * scale;
        const Vec3 p = base + Vec3{std::cos(w) * r, height, std::sin(w) * r};
        const Vec3 q = p + Vec3{(hash01(fk, tick + 9.0f) - 0.5f) * 0.42f, (hash01(fk + 4.0f, tick) - 0.5f) * 0.42f,
                                (hash01(fk + 8.0f, tick) - 0.5f) * 0.42f} * scale;
        const Vec3 m = (p + q) * 0.5f + Vec3{(hash01(fk, tick + 3.0f) - 0.5f) * 0.12f, 0.08f, 0.0f} * scale;
        const unsigned int color = (k % 3 == 0) ? EMP_WHITE : EMP_BLUE;
        addBeam(target, p, m, 0.022f * scale, color);
        addBeam(target, m, q, 0.018f * scale, EMP_WHITE);
    }
    if (stunned) {
        const Vec3 head = base + Vec3{0.0f, 1.65f * scale, 0.0f};
        for (int k = 0; k < 3; ++k) {
            const float fk = static_cast<float>(k);
            if (hash01(fi + fk * 5.0f, tick + 1.0f) < 0.35f) continue;
            const float w = 2.0f * PI * hash01(fk + 2.0f, tick + fi * 0.5f);
            const Vec3 a = head + Vec3{std::cos(w) * 0.22f, 0.12f * (hash01(fk, tick) - 0.5f), std::sin(w) * 0.22f} * scale;
            const Vec3 b = head + Vec3{std::cos(w + 1.6f) * 0.24f, 0.18f, std::sin(w + 1.6f) * 0.24f} * scale;
            addBeam(target, a, b, 0.02f * scale, EMP_WHITE);
        }
    }
}

int affectedEnemies(const GameState& s) {
    int n = 0;
    const KsAirstrikeWorld& w = s.fieldKs.airstrike;
    for (std::size_t i = 0; i < s.soldiers.size(); ++i) {
        if (s.soldiers[i].alive && i < w.jammerMask.size() && w.jammerMask[i] != 0) ++n;
    }
    return n;
}

} // namespace

// =====================================================================================================================
// World
// =====================================================================================================================

void appendSceneKsAirstrike(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                               SceneFrame& frame, std::vector<Instance>& shadowless) {
    const float t = static_cast<float>(gameTime);
    const Values* values = world.values();
    g_values = values;
    const KsAirstrikeWorld& w = s.fieldKs.airstrike;

    // --- 1. Jammer Pulse: flyover drone + EMP wave ---
    const double flight = jammerFlightTime(s, values, gameTime);
    if (flight >= 0.0) {
        const float warn = values ? std::max(values->killstreaks.jammerPulse.warningTime, 0.1f) : 2.0f;
        if (flight < 2.2 * warn + 1.0) drawJammerDrone(frame, shadowless, jammerDronePos(flight, warn), t);
        const float since = static_cast<float>(flight) - warn;
        if (since >= 0.0f && since < 1.3f) {
            const float u = smoothstep(since / 0.9f);
            const float bright = 1.0f - smoothstep((since - 0.45f) / 0.85f);
            const Vec3 center = JAMMER_PULSE_CENTER;
            const float r = 4.0f + 96.0f * u;
            if (bright > 0.02f) {
                addEmissiveRing(shadowless, center + Vec3{0.0f, 0.15f, 0.0f}, r, 0.65f * bright, 120, EMP_WHITE, t * 0.3f, 0.6f, 0.92f);
                addEmissiveRing(shadowless, center + Vec3{0.0f, 1.4f, 0.0f}, r * 0.97f, 0.40f * bright, 120, EMP_BLUE, -t * 0.2f, 0.6f, 0.92f);
                addEmissiveRing(shadowless, center + Vec3{0.0f, 2.9f, 0.0f}, r * 0.92f, 0.22f * bright, 120, EMP_BLUE, t * 0.5f, 0.6f, 0.92f);
                if (r > 12.0f) {
                    addEmissiveRing(shadowless, center + Vec3{0.0f, 0.10f, 0.0f}, r - 7.0f, 0.25f * bright, 96, EMP_BLUE, t, 0.6f, 0.92f);
                }
            }
            if (since < 0.4f) {
                const float bh = 1.0f - since / 0.4f;
                const Vec3 top = jammerDronePos(warn, warn);
                const float height = std::max(top.y - center.y, 1.0f);
                const Vec3 m = Vec3{center.x, center.y + 0.5f * height, center.z};
                shadowless.push_back(makeInstance(translation(m) * scaling({0.25f + 0.9f * bh, height, 0.25f + 0.9f * bh}),
                                                  EMP_WHITE, InstanceKind::Emissive, Shape::Cylinder));
                shadowless.push_back(makeInstance(translation(m) * scaling({0.6f + 2.2f * bh, height * 0.98f, 0.6f + 2.2f * bh}),
                                                  EMP_BLUE, InstanceKind::Emissive, Shape::Cylinder));
            }
        }
    }

    // --- 2. Affected enemies: sparks & flicker ---
    if (!w.jammerMask.empty()) {
        for (std::size_t i = 0; i < s.soldiers.size(); ++i) {
            const SoldierState& g = s.soldiers[i];
            if (!g.alive || i >= w.jammerMask.size() || w.jammerMask[i] == 0) continue;
            drawJammerSparks(shadowless, g, i, t);
        }
    }

    // --- 3. Napalm preview while aiming ---
    const PlayerState& vp = viewPlayer(s);
    if (!vp.dead && !vp.downed && !vp.bledOut && vp.ksAirstrike.napalmAiming && &vp == &s.player) {
        const NapalmPreview nv = computeNapalmPreview(world, s, camera);
        if (nv.valid) {
            const std::vector<float> h = computeCellHeights(world, nv.f);
            const float pulse = 0.70f + 0.30f * std::sin(t * (nv.roof ? 9.0f : 4.2f));
            drawCarpetOutline(shadowless, nv.f, h, scaleRgbRounded(nv.roof ? NAPALM_WARN_RED : NAPALM_ORANGE, pulse),
                              scaleRgbRounded(nv.roof ? 0xFF7A3A : 0xFFD070, 0.9f), 0.09f);
            const Vec3 center = nv.f.center + Vec3{0.0f, 0.08f, 0.0f};
            addEmissiveRing(shadowless, center, 1.2f, 0.08f, 14,
                            scaleRgbRounded(nv.roof ? NAPALM_WARN_RED : 0xFFC060, 0.95f), -t * 1.1f, 0.6f, 0.92f);
        }
    }

    // --- 4. Napalm zones: inbound warning outline, jet, burning carpet ---
    for (const NapalmZone& f : w.napalm) {
        const double time = napalmTime(f, gameTime);
        const std::vector<float>& h = cellHeights(world, f);
        float carpetY = f.center.y;
        for (float hv : h) carpetY = std::max(carpetY, std::min(hv, f.center.y + 3.0f));
        if (time < 0.0) {
            const float rem = static_cast<float>(-time);
            const float pulse = 0.6f + 0.4f * std::sin(t * (rem < 0.6f ? 20.0f : 9.0f));
            drawCarpetOutline(shadowless, f, h, scaleRgbRounded(NAPALM_WARN_RED, pulse), scaleRgbRounded(NAPALM_ORANGE, 0.9f), 0.11f);
            const Vec3 dir{std::sin(f.dir), 0.0f, std::cos(f.dir)};
            const Vec3 right{-dir.z, 0.0f, dir.x};
            for (float a : {-0.5f, 0.5f}) {
                for (float b : {-0.5f, 0.5f}) {
                    const Vec3 corner = f.center + dir * (a * f.length) + right * (b * f.width);
                    shadowless.push_back(makeInstance(translation(corner + Vec3{0.0f, 2.6f, 0.0f}) * scaling({0.07f, 5.2f, 0.07f}),
                                                      scaleRgbRounded(0xFF5A1C, 0.5f + 0.5f * pulse), InstanceKind::Emissive,
                                                      Shape::Cylinder));
                }
            }
        } else {
            drawBurningCarpet(f, h, time, t, frame, shadowless);
        }
        const float warn = world.values() ? std::max(world.values()->killstreaks.napalm.warningTime, 0.2f) : 1.5f;
        if (time > -static_cast<double>(warn) - 0.2 && time < 2.0) drawNapalmJet(frame, shadowless, f, time, t, carpetY);
    }
}

void appendKsAirstrikeLights(const GameState& s, SceneFrame& frame, double frameTime) {
    const float t = static_cast<float>(frameTime);
    const KsAirstrikeWorld& w = s.fieldKs.airstrike;
    auto light = [&](Vec3 pos, float r, float g, float b, float radius) {
        if (frame.effects.lightCount >= MAX_LIGHTS) return;
        PointLight l;
        l.pos = pos;
        l.color[0] = r;
        l.color[1] = g;
        l.color[2] = b;
        l.radius = radius;
        frame.effects.lights[frame.effects.lightCount++] = l;
    };
    if (w.jammerIncoming <= 0.0f && w.jammerRemaining > 0.0f) {
        const float warn = g_values ? std::max(g_values->killstreaks.jammerPulse.warningTime, 0.1f) : 2.0f;
        const double flight = jammerFlightTime(s, g_values, frameTime);
        const float since = static_cast<float>(flight) - warn;
        if (since >= 0.0f && since < 0.6f) {
            frame.effects.forceLights = true;
            const float a = 1.0f - since / 0.6f;
            light(JAMMER_PULSE_CENTER + Vec3{0.0f, 6.0f, 0.0f}, 3.2f * a, 5.0f * a, 7.5f * a, 70.0f);
        }
    }
    const PlayerState& p = s.player;
    if (p.ksAirstrike.napalmAiming && p.ksAirstrike.napalmTargetValid) {
        const bool roof = p.ksAirstrike.napalmRoofBlocked;
        light(p.ksAirstrike.napalmTargetPos + Vec3{0.0f, 0.8f, 0.0f}, roof ? 3.2f : 3.0f, roof ? 0.5f : 1.3f, 0.2f, 7.0f);
    }
    for (const NapalmZone& f : w.napalm) {
        if (f.warning > 0.0f) continue;
        frame.effects.forceLights = true;
        const float fadeOut = std::clamp((f.duration - f.age) / 1.5f, 0.0f, 1.0f) * std::clamp(f.age / 0.4f, 0.2f, 1.0f);
        const Vec3 dir{std::sin(f.dir), 0.0f, std::cos(f.dir)};
        for (int k = 0; k < 2; ++k) {
            const float u = k == 0 ? -0.22f : 0.24f;
            const float flicker = 0.84f + 0.16f * std::sin(t * 17.0f + static_cast<float>(k) * 2.5f) +
                                  0.06f * std::sin(t * 31.0f + static_cast<float>(k));
            light(f.center + dir * (u * f.length) + Vec3{0.0f, 1.1f, 0.0f}, 4.6f * fadeOut * flicker, 1.7f * fadeOut * flicker,
                  0.3f * fadeOut * flicker, 15.0f);
        }
    }
}

// =====================================================================================================================
// 1st Person: Napalm laser targeter
// =====================================================================================================================

bool drawFirstPersonKsAirstrike(const World& world, const GameState& sView, const GameState& sWorld,
                                const CameraData& camera, double targetTime, SceneFrame& frame) {
    const PlayerState& ps = sView.player;
    if (ps.dead || ps.downed || !ps.ksAirstrike.napalmAiming) return false;
    const NapalmPreview nv = computeNapalmPreview(world, sWorld, camera);
    Vec3 origin;
    Vec3 dirLocal{0.0f, 0.0f, 1.0f};
    buildNapalmTargeter(sView, camera, targetTime, nv.roof, nv.valid, frame.nearView, &origin, &dirLocal);

    const float stretch = std::tan(degToRad(camera.fovDeg) * 0.5f) / std::tan(degToRad(WEAPON_FOV) * 0.5f);
    const Mat4 cam = cameraTransform(camera);
    const Vec3 start = transformPoint(cam, Vec3{origin.x * stretch, origin.y * stretch, origin.z});
    const std::size_t before = frame.world.size();
    if (nv.valid) {
        const Vec3 beamDir = normalized(nv.mv.laserHit - start);
        addLaserDot(frame.world, nv.mv.laserHit, beamDir, nv.mv.distance, nv.roof ? 0xFF3A18 : 0xFF8A1E,
                    nv.roof ? 0xFFD2C0 : 0xFFE8C8, 1.0f, NAPALM_LASER_STYLE);
        if (length(nv.mv.laserHit - start) > 0.08f && dot(nv.mv.laserHit - start, beamDir) > 0.04f) {
            addBeam(frame.world, start, nv.mv.laserHit, 0.0022f * stretch, nv.roof ? 0xFF3A18 : 0xFF8A22);
        }
    } else {
        const Vec3 target = camera.eye + lookDirection(camera.yaw, camera.pitch) * 45.0f;
        addBeam(frame.world, start, target, 0.0016f * stretch, 0xC8661C);
    }
    frame.effects.shadowlessCount += static_cast<int>(frame.world.size() - before);
    return true;
}

// =====================================================================================================================
// HUD
// =====================================================================================================================

void drawHudKsAirstrike(const HudContext& ctx) {
    if (ctx.isRange) return;
    const GameState& s = ctx.s;
    const PlayerState& p = s.player;
    const KsAirstrikeWorld& w = s.fieldKs.airstrike;
    Icons& ic = icons();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.width);
    const float my = 0.5f * static_cast<float>(ctx.height);
    const float t = static_cast<float>(ctx.gameTime);
    const Color white{245, 248, 252, 255};
    const Color empColor{110, 214, 255, 255};
    const Color orange{255, 150, 46, 255};
    const Color warnRed{255, 84, 52, 255};
    const Values* values = ctx.extras.values;

    // --- EMP flash across the whole screen (briefly after pulse) ---
    if (w.jammerIncoming <= 0.0f && w.jammerRemaining > 0.0f) {
        const float debuff = values ? values->killstreaks.jammerPulse.debuffDuration : 15.0f;
        const float since = debuff - w.jammerRemaining;
        if (since >= 0.0f && since < 0.45f) {
            const float a = 0.55f * (1.0f - since / 0.45f);
            DrawRectangle(0, 0, ctx.width, ctx.height, withAlpha(Color{200, 236, 255, 255}, a));
        }
    }

    // --- Jammer Pulse: inbound banner / remaining-time chip ---
    if ((w.jammerIncoming > 0.0f || w.jammerRemaining > 0.05f) && !ctx.extras.scoreboardOpen) {
        const bool remote = ctx.extras.coopActive && w.jammerOwner >= 0 && w.jammerOwner != ctx.extras.ownSlot;
        std::string caller;
        if (remote) {
            for (const TeammateState& ms : s.teammates) {
                if (ms.slot == w.jammerOwner && !ms.name.empty()) caller = ms.name;
            }
            if (caller.empty()) caller = "Team";
        }
        std::string text;
        float ratio = 1.0f;
        if (w.jammerIncoming > 0.0f) {
            const std::string sec = std::to_string(static_cast<int>(std::ceil(w.jammerIncoming)));
            text = Tf("events.jammer_drone_inbound_s", "JAMMER DRONE INBOUND  ·  {0} s", {sec});
        } else {
            const float debuff = values ? std::max(values->killstreaks.jammerPulse.debuffDuration, 1.0f) : 15.0f;
            ratio = std::clamp(w.jammerRemaining / debuff, 0.0f, 1.0f);
            const std::string sec = std::to_string(std::max(1, static_cast<int>(std::ceil(w.jammerRemaining))));
            const std::string count = std::to_string(affectedEnemies(s));
            text = remote ? Tf("events.team_jammer_pulse_s_enemies", "TEAM JAMMER PULSE ({0})  ·  {1} s  ·  {2} enemies jammed",
                               {caller, sec, count})
                          : Tf("events.jammer_pulse_s_enemies_jammed", "JAMMER PULSE  ·  {0} s  ·  {1} enemies jammed", {sec, count});
        }
        const float g = 0.80f * ctx.smallFont;
        const float ih = std::round(18.0f * m);
        const float pb = 22.0f * m + ic.width("streak_jammer_pulse", ih) + 8.0f * m + ctx.hud.textWidth(text, g);
        const float ph = 28.0f * m;
        const float px = mx - 0.5f * pb;
        const float py = ctx.hud.topOccupiedUntil() + 3.0f * m;
        const float pulse = w.jammerIncoming > 0.0f ? 0.65f + 0.35f * std::sin(t * 12.0f) : 1.0f;
        DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{8, 18, 30, 210});
        DrawRectangleRec(Rectangle{px, py + ph - 3.0f * m, pb * ratio, 3.0f * m}, withAlpha(empColor, 0.85f));
        DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f, withAlpha(empColor, 0.75f * pulse));
        float ix = px + 10.0f * m;
        ix += ic.drawWithShadow("streak_jammer_pulse", ix, py + 0.5f * (ph - ih), ih, withAlpha(empColor, pulse)) + 8.0f * m;
        ctx.hud.text(text, ix, py + 0.5f * (ph - g) - 1.0f * m, g, white);
        ctx.hud.occupyTopUntil(py + ph + 4.0f * m);
    }

    // --- Own Napalm carpet: remaining-time chip ---
    if (!ctx.extras.scoreboardOpen) {
        float ownRem = -1.0f;
        bool inbound = false;
        for (const NapalmZone& f : w.napalm) {
            if (ctx.extras.coopActive && f.owner != ctx.extras.ownSlot) continue;
            if (f.warning > 0.0f) inbound = true;
            ownRem = std::max(ownRem, f.warning > 0.0f ? f.duration : f.duration - f.age);
        }
        if (ownRem > 0.0f) {
            const std::string text =
                inbound ? T("events.napalm_jet_inbound", "NAPALM JET INBOUND")
                        : Tf("events.napalm_burning_s", "NAPALM BURNING  ·  {0} s",
                             {std::to_string(std::max(1, static_cast<int>(std::ceil(ownRem))))});
            const float g = 0.80f * ctx.smallFont;
            const float ih = std::round(18.0f * m);
            const float pb = 22.0f * m + ic.width("streak_napalm", ih) + 8.0f * m + ctx.hud.textWidth(text, g);
            const float ph = 28.0f * m;
            const float px = mx - 0.5f * pb;
            const float py = ctx.hud.topOccupiedUntil() + 3.0f * m;
            DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{30, 14, 6, 210});
            DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f, withAlpha(orange, 0.8f));
            float ix = px + 10.0f * m;
            ix += ic.drawWithShadow("streak_napalm", ix, py + 0.5f * (ph - ih), ih, orange) + 8.0f * m;
            ctx.hud.text(text, ix, py + 0.5f * (ph - g) - 1.0f * m, g, white);
            ctx.hud.occupyTopUntil(py + ph + 4.0f * m);
        }
    }

    // --- Napalm target laser HUD ---
    if (p.dead || p.downed || p.bledOut || !p.ksAirstrike.napalmAiming) return;
    bool valid = p.ksAirstrike.napalmTargetValid;
    bool roof = p.ksAirstrike.napalmRoofBlocked;
    float dist = valid ? length(p.ksAirstrike.napalmTargetPos - ctx.camera.eye) : 0.0f;
    if (ctx.extras.world) {
        const NapalmPreview nv = computeNapalmPreview(*ctx.extras.world, s, ctx.camera);
        valid = nv.valid;
        roof = nv.roof;
        dist = nv.mv.distance;
    }
    const Color active = !valid ? Color{220, 170, 130, 185} : (roof ? warnRed : orange);
    const float r = 16.0f * m;
    const float thickness = std::max(1.5f, 1.8f * m);
    ctx.hud.drawRingAA(Vector2{mx, my}, r - thickness, r, 0.0f, 360.0f, withAlpha(active, 0.90f));
    const float inner = r + 3.0f * m, outer = r + 9.0f * m;
    ctx.hud.drawLineAA({mx - outer, my}, {mx - inner, my}, thickness, active);
    ctx.hud.drawLineAA({mx + inner, my}, {mx + outer, my}, thickness, active);
    ctx.hud.drawLineAA({mx, my - outer}, {mx, my - inner}, thickness, active);
    ctx.hud.drawLineAA({mx, my + inner}, {mx, my + outer}, thickness, active);
    ctx.hud.drawCircleAA(Vector2{mx, my}, 2.4f * m, active);

    {
        const float lenM = values ? values->killstreaks.napalm.length : 22.0f;
        const float widthM = values ? values->killstreaks.napalm.width : 6.0f;
        const std::string title = Tf("events.napalm_target_laser_carpet_m", "NAPALM TARGET LASER  ·  Carpet {0} × {1} m",
                                     {std::to_string(static_cast<int>(std::lround(lenM))),
                                      std::to_string(static_cast<int>(std::lround(widthM)))});
        const float gt = 0.78f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(title, gt);
        const float titleY = (valid && roof) ? (my - 68.0f * m - gt - 10.0f * m) : (my - outer - gt - 10.0f * m);
        ctx.hud.text(title, mx - 0.5f * tw, titleY, gt, withAlpha(orange, 0.95f));
    }
    if (valid) {
        const std::string distTxt = std::to_string(static_cast<int>(std::lround(dist))) + " m";
        const float gd = 0.80f * ctx.smallFont;
        const float dw = ctx.hud.textWidth(distTxt, gd);
        const float dx = mx + outer + 14.0f * m;
        const float dy = my - 0.5f * gd;
        DrawRectangleRec(Rectangle{dx - 6.0f * m, dy - 3.0f * m, dw + 12.0f * m, gd + 6.0f * m}, Color{16, 10, 6, 175});
        ctx.hud.text(distTxt, dx, dy, gd, active);
    } else {
        const std::string hint = T("events.mark_a_ground_target_point", "Mark a ground target point");
        const float gh = 0.84f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(hint, gh);
        const float bw = tw + 22.0f * m, bh = 28.0f * m;
        DrawRectangleRec(Rectangle{mx - 0.5f * bw, my + 56.0f * m, bw, bh}, Color{20, 12, 8, 196});
        DrawRectangleLinesEx(Rectangle{mx - 0.5f * bw, my + 56.0f * m, bw, bh}, 1.2f, withAlpha(active, 0.65f));
        ctx.hud.text(hint, mx - 0.5f * tw, my + 56.0f * m + 0.5f * (bh - gh), gh, white);
    }
    if (valid && roof) {
        const std::string warn = T("events.no_clear_sky_roof_in", "NO CLEAR SKY – roof in the way");
        const float gw = 0.90f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(warn, gw);
        const float bw = tw + 28.0f * m, bh = 32.0f * m;
        const float bx = mx - 0.5f * bw, by = my - 68.0f * m;
        const float pulse = 0.72f + 0.28f * std::sin(t * 9.0f);
        DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{32, 12, 8, 220});
        DrawRectangleRec(Rectangle{bx, by, std::max(3.0f, 3.5f * m), bh}, warnRed);
        DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.3f, 1.5f * m), withAlpha(warnRed, pulse));
        ctx.hud.text(warn, mx - 0.5f * tw, by + 0.5f * (bh - gw), gw, Color{255, 200, 170, 255});
    }
    const std::string kFire = keyFor(ctx.extras, KeyAction::Fire);
    const std::string kCancel = keyFor(ctx.extras, KeyAction::Aim);
    const std::string prompt = Tf("events.call_in_cancel", "[{0}] Call in  ·  [{1}] Cancel", {kFire, kCancel});
    const float gb = 0.86f * ctx.smallFont;
    const float ih = std::round(20.0f * m);
    const float tw = ctx.hud.textWidth(prompt, gb);
    const float bw = 26.0f * m + ic.width("streak_napalm", ih) + 10.0f * m + tw;
    const float bh = 34.0f * m;
    const float margin = 26.0f * m;
    const float bx = mx - 0.5f * bw;
    const float by = static_cast<float>(ctx.height) - margin - (p.hasC4Active ? 162.0f : 86.0f) * m;
    const Color border = roof ? warnRed : orange;
    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, bw, bh}, 0.25f, 1.6f * m, Color{22, 12, 6, 210},
                                withAlpha(border, 0.85f));
    float ix = bx + 11.0f * m;
    ix += ic.drawWithShadow("streak_napalm", ix, by + 0.5f * (bh - ih), ih, border) + 10.0f * m;
    ctx.hud.text(prompt, ix, by + 0.5f * (bh - gb), gb, white);
}

bool ksAirstrikeHudActive(KillstreakKind kind, const HudContext& ctx) {
    const KsAirstrikeWorld& w = ctx.s.fieldKs.airstrike;
    if (kind == KillstreakKind::JammerPulse) {
        return (w.jammerIncoming > 0.0f || w.jammerRemaining > 0.0f) &&
               (!ctx.extras.coopActive || w.jammerOwner == ctx.extras.ownSlot);
    }
    if (kind == KillstreakKind::Napalm) {
        for (const NapalmZone& f : w.napalm) {
            if (!ctx.extras.coopActive || f.owner == ctx.extras.ownSlot) return true;
        }
    }
    return false;
}

// =====================================================================================================================
// Audio (synthetic, 44.1 kHz)
// =====================================================================================================================

namespace {

constexpr double PI_D = 3.14159265358979323846;

void flyover(SoundPcm& out, double duration, double peak, double turbine, double low, double noiseRatio, std::uint32_t seed) {
    constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
    const int n = static_cast<int>(duration * RATE);
    out.data.assign(static_cast<std::size_t>(n), 0.0f);
    LcgNoise r(0x7A3C91E5u);
    r.state = seed;
    double phase = 0.0, phase2 = 0.0, lp = 0.0, lp2 = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double x = (t - peak) / 0.55;
        const double near = 1.0 / (1.0 + x * x);
        const double doppler = 1.0 + 0.16 * std::tanh(-(t - peak) * 3.0);
        phase += 2.0 * PI_D * turbine * doppler / RATE;
        phase2 += 2.0 * PI_D * low * doppler / RATE;
        const double rn = r.next();
        const double alpha = 0.05 + 0.25 * near;
        lp += alpha * (rn - lp);
        lp2 += 0.02 * (lp - lp2);
        const double whine = (0.30 * std::sin(phase) + 0.12 * std::sin(2.01 * phase)) * near;
        const double rumble = (0.45 * std::sin(phase2) + 0.25 * std::sin(0.5 * phase2)) * (0.3 + 0.7 * near);
        const double noise = noiseRatio * (0.9 * lp + 1.6 * lp2) * (0.15 + 0.85 * near);
        out.data[static_cast<std::size_t>(i)] =
            static_cast<float>(std::tanh(1.4 * (whine + rumble + noise)) * fadeInOut(t, duration, 0.25, 0.6));
    }
}

} // namespace

bool generateTrackSoundKsAirstrike(SoundId sound, SoundPcm& out) {
    constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
    out.channels = 1;
    switch (sound) {
    case SoundId::JammerFlyover: {
        flyover(out, 3.6, 1.9, 1450.0, 95.0, 0.9, 0x51C0FFEEu);
        normalizePcm(out.data, 0.85f);
        return true;
    }
    case SoundId::JammerWave: {
        constexpr double DUR = 1.7;
        const int n = static_cast<int>(DUR * RATE);
        out.data.assign(static_cast<std::size_t>(n), 0.0f);
        LcgNoise r(0x7A3C91E5u);
        double phase = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double thump = 0.9 * std::sin(2.0 * PI_D * (48.0 + 30.0 * std::exp(-t * 9.0)) * t) * std::exp(-t * 4.5);
            const double f = 2400.0 * std::exp(-t * 2.6) + 140.0;
            phase += 2.0 * PI_D * f / RATE;
            const double whistle = 0.35 * std::sin(phase) * std::exp(-t * 1.8);
            const double rn = r.next();
            lp += 0.35 * (rn - lp);
            const double hum = std::sin(2.0 * PI_D * 120.0 * t) > 0.0 ? 1.0 : -1.0;
            const double crackle = (std::fabs(rn) > 0.93 ? rn : 0.0) * 1.4 * std::exp(-t * 1.2);
            const double hiss = 0.55 * lp * hum * std::exp(-t * 3.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.3 * (thump + whistle + hiss + crackle)) * fadeInOut(t, DUR, 0.003, 0.4));
        }
        normalizePcm(out.data, 0.95f);
        return true;
    }
    case SoundId::NapalmApproach: {
        flyover(out, 3.0, 1.45, 620.0, 62.0, 1.3, 0x7E7A11u);
        normalizePcm(out.data, 0.92f);
        return true;
    }
    case SoundId::NapalmImpact: {
        constexpr double DUR = 2.2;
        const int n = static_cast<int>(DUR * RATE);
        out.data.assign(static_cast<std::size_t>(n), 0.0f);
        LcgNoise r(0x7A3C91E5u);
        double lp = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double whoomp = 0.95 * std::sin(2.0 * PI_D * (38.0 + 40.0 * std::exp(-t * 12.0)) * t) * std::exp(-t * 3.2);
            const double rn = r.next();
            const double alpha = 0.04 + 0.30 * std::exp(-t * 2.5);
            lp += alpha * (rn - lp);
            lp2 += 0.03 * (lp - lp2);
            const double roar = (0.8 * lp + 1.2 * lp2) * (1.0 - std::exp(-t * 18.0)) * std::exp(-t * 0.9);
            const double crackle = (std::fabs(rn) > 0.985 ? rn * 0.8 : 0.0) * std::min(t * 3.0, 1.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.5 * (whoomp + roar + crackle)) * fadeInOut(t, DUR, 0.004, 0.6));
        }
        normalizePcm(out.data, 0.97f);
        return true;
    }
    case SoundId::NapalmBurn: {
        constexpr double DUR = 2.8;
        const int n = static_cast<int>(DUR * RATE);
        out.data.assign(static_cast<std::size_t>(n), 0.0f);
        LcgNoise r(0x7A3C91E5u);
        double lp = 0.0, lp2 = 0.0, crack = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rn = r.next();
            lp += 0.08 * (rn - lp);
            lp2 += 0.012 * (lp - lp2);
            const double surge = 0.75 + 0.25 * std::sin(2.0 * PI_D * 1.3 * t) * std::sin(2.0 * PI_D * 0.47 * t + 1.0);
            if (std::fabs(rn) > 0.9965) crack = rn;
            crack *= 0.985;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * ((1.1 * lp + 2.2 * lp2) * surge + 0.55 * crack)) *
                                   fadeInOut(t, DUR, 0.35, 0.45));
        }
        normalizePcm(out.data, 0.80f);
        return true;
    }
    default:
        return false;
    }
}

bool playTrackEventKsAirstrike(const Event& e, const SoundEventContext& ctx) {
    switch (e.kind) {
    case EventKind::JammerPulseIncoming:
        ctx.audio.play(SoundId::JammerFlyover, nullptr, 0.9f, ctx.pitch(0.02f));
        return true;
    case EventKind::JammerPulseHit:
        ctx.audio.play(SoundId::JammerWave, nullptr, 1.0f, ctx.pitch(0.03f));
        return true;
    case EventKind::NapalmAiming:
        ctx.audio.play(SoundId::UavPulse, nullptr, 0.45f, 0.82f);
        return true;
    case EventKind::NapalmCall:
        ctx.audio.play(SoundId::NapalmApproach, &e.pos, 1.0f, ctx.pitch(0.03f), 0.0f, ctx.occluded(e.pos));
        return true;
    case EventKind::NapalmImpact:
        ctx.audio.play(SoundId::NapalmImpact, &e.pos, 1.0f, ctx.pitch(0.04f), 0.0f, ctx.occluded(e.pos));
        ctx.audio.play(SoundId::NapalmBurn, &e.pos, 0.85f, ctx.pitch(0.05f), 0.25f, ctx.occluded(e.pos));
        return true;
    case EventKind::NapalmBurn:
        if (e.value == 1) {
            ctx.audio.play(SoundId::NapalmBurn, &e.pos, 0.8f, ctx.pitch(0.06f), 0.0f, ctx.occluded(e.pos));
        } else {
            ctx.audio.play(SoundId::FireCrackle, &e.pos, 0.75f, ctx.pitch(0.08f), 0.0f, ctx.occluded(e.pos));
        }
        return true;
    default:
        return false;
    }
}

} // namespace milly
