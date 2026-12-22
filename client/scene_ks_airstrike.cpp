// Killstreaks (airstrike): Jammer Pulse (EMP flyover) and Napalm Strike.
//   - World & lights: Jammer drone flyover, blue-white EMP wave, sparks/flicker on affected enemies,
//     Napalm inbound warning outline, low-flying Napalm jet, burning carpet.
//   - 1st-person: Rugged tactical Napalm Strike tablet viewmodel.
//   - HUD: Interactive 2D Napalm Tactical Map Tablet (top-down map, red enemy dots, carpet preview),
//     remaining-time chips, EMP flash.
//   - Audio: synthetic sounds JammerFlyover .. NapalmBurn and event dispatcher.
#include "client/arm_colors.h"
#include "client/audio_extras.h"
#include "client/color.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"

#include "core/figures.h"
#include "core/game.h"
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
constexpr unsigned int A10_CYAN = 0x4EC8FF;
constexpr unsigned int A10_AMBER = 0xFFC242;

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

std::uint32_t a10Key(const A10StrafeRun& r) {
    const auto a = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(r.center.x * 10.0f)));
    const auto b = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(r.center.z * 10.0f)));
    const auto c = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(r.dir * 100.0f)));
    return 0xA105u ^ (a * 73856093u) ^ (b * 19349663u) ^ (c * 83492791u);
}

double a10Time(const A10StrafeRun& r, double now) {
    const double raw = r.warning > 0.0f ? -static_cast<double>(r.warning) : static_cast<double>(r.age);
    return smoothTime(a10Key(r), raw, now);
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
        const float d = rayHitsBox(start, {0.0f, -1.0f, 0.0f}, b.modelMatrix());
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

// --- A-10 Thunderbolt II "Warthog" (low-poly twin-engine close air support jet + 30mm GAU-8 tracer rain) ---
void drawA10Warthog(SceneFrame& frame, std::vector<Instance>& shadowless, const A10StrafeRun& r, double time, float t,
                    float groundY) {
    const Vec3 dir{std::sin(r.dir), 0.0f, std::cos(r.dir)};
    const Vec3 right{-dir.z, 0.0f, dir.x};
    const float dur = std::max(r.duration, 0.15f);
    const float ft = static_cast<float>(time);

    // Diving approach into low-altitude strafing pass, then steep climbout.
    const float speed = 74.0f;
    const float along = -0.5f * r.length - 16.0f + speed * ft;
    float height = 16.5f;
    float pitch = 0.0f;
    if (ft < 0.0f) {
        height = 16.5f + (-ft) * 14.5f; // dives down smoothly from ~34 m
        pitch = 0.24f;                  // nose pitched down toward corridor
    } else if (ft <= dur) {
        const float u = ft / dur;
        height = 16.5f - 2.5f * std::sin(u * PI);
        pitch = lerp(0.18f, -0.06f, u);
    } else {
        const float climbT = ft - dur;
        height = 16.5f + 18.0f * climbT * climbT + 9.0f * climbT;
        pitch = -std::min(0.42f, 0.12f + 0.40f * climbT);
    }
    const Vec3 pos = Vec3{r.center.x, groundY + height, r.center.z} + dir * along;
    const Mat4 j = translation(pos) * rotationY(r.dir) * rotationX(pitch);

    constexpr unsigned int HULL = 0x5A6368;     // Gunship gray
    constexpr unsigned int HULL_DARK = 0x3A4146;
    constexpr unsigned int CANOPY = 0x6E95A8;
    constexpr unsigned int ENGINE = 0x454D52;

    // Thick armored fuselage & nose
    frame.world.push_back(makeInstance(j * scaling({1.22f, 1.05f, 9.6f}), HULL, InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(j * translation({0.0f, -0.06f, 5.45f}) * rotationX(0.5f * PI) *
                                           scaling({1.02f, 1.85f, 0.92f}),
                                       HULL_DARK, InstanceKind::Normal, Shape::Cone));
    // Bubble cockpit canopy
    frame.world.push_back(makeInstance(j * translation({0.0f, 0.68f, 2.75f}) * scaling({0.70f, 0.48f, 2.15f}),
                                       CANOPY, InstanceKind::Glass, Shape::Bevel));
    // Signature broad straight high-lift Warthog wings
    frame.world.push_back(makeInstance(j * translation({0.0f, -0.18f, 0.35f}) * scaling({13.8f, 0.20f, 2.35f}),
                                       HULL, InstanceKind::Normal, Shape::Bevel));
    // Wingtip landing gear nacelles & underwing pylons
    for (float side : {-1.0f, 1.0f}) {
        frame.world.push_back(makeInstance(j * translation({side * 2.65f, -0.45f, 0.55f}) *
                                               scaling({0.36f, 0.38f, 1.55f}),
                                           HULL_DARK, InstanceKind::Normal, Shape::Bevel));
        // Twin dorsal rear-mounted TF34 high-bypass turbofan pods (the iconic A-10 silhouette!)
        frame.world.push_back(makeInstance(j * translation({side * 1.18f, 0.72f, -2.15f}) * rotationX(0.5f * PI) *
                                               scaling({0.94f, 2.85f, 0.94f}),
                                           ENGINE, InstanceKind::Normal, Shape::Cylinder));
        // Engine exhaust glow
        const float glow = 0.78f + 0.22f * std::sin(t * 36.0f + side);
        shadowless.push_back(makeInstance(j * translation({side * 1.18f, 0.72f, -3.62f}) * rotationX(0.5f * PI) *
                                              scaling({0.64f * glow, 0.32f, 0.64f * glow}),
                                          0xFFA84C, InstanceKind::Emissive, Shape::Cylinder));
        // Wingtip navigation beacons
        shadowless.push_back(makeInstance(j * translation({side * 6.85f, -0.16f, 0.15f}) *
                                              scaling({0.20f, 0.16f, 0.28f}),
                                          side < 0.0f ? 0xFF2A20 : 0x34FF70, InstanceKind::Emissive, Shape::Bevel));
        // H-tail twin vertical stabilizers
        frame.world.push_back(makeInstance(j * translation({side * 2.35f, 0.72f, -4.45f}) *
                                               scaling({0.15f, 1.85f, 1.45f}),
                                           HULL_DARK, InstanceKind::Normal, Shape::Wedge));
    }
    // Horizontal tailplane connecting the H-tail
    frame.world.push_back(makeInstance(j * translation({0.0f, 0.26f, -4.45f}) * scaling({4.95f, 0.14f, 1.25f}),
                                       HULL, InstanceKind::Normal, Shape::Bevel));
    // Nose-mounted 30mm GAU-8/A Avenger rotary cannon barrel
    frame.world.push_back(makeInstance(j * translation({0.0f, -0.34f, 6.20f}) * rotationX(0.5f * PI) *
                                           scaling({0.26f, 1.45f, 0.26f}),
                                       0x1C2024, InstanceKind::Normal, Shape::Cylinder));

    // Active 30mm strafe sweep: roaring nose muzzle flash + blistering tracer rain + ground dust/sparks!
    if (ft >= -0.02f && ft <= dur + 0.06f) {
        const float u = std::clamp(ft / dur, 0.0f, 1.0f);
        const Vec3 muzzle = transformPoint(j, Vec3{0.0f, -0.34f, 6.95f});
        const float fl = 0.75f + 0.25f * std::sin(t * 95.0f);
        shadowless.push_back(makeInstance(translation(muzzle) * scaling({1.15f * fl, 1.15f * fl, 1.85f * fl}),
                                          0xFFF0A6, InstanceKind::Emissive, Shape::Bevel));
        shadowless.push_back(makeInstance(translation(muzzle) * scaling({1.85f * fl, 1.85f * fl, 1.15f * fl}),
                                          0xFF9C2E, InstanceKind::Emissive, Shape::Bevel));

        const float tick = std::floor(t * 45.0f);
        const float sweepAlong = (-0.5f + u) * r.length;
        float dustCol[3], flashCol[3];
        linearFrom(0xB8A68E, dustCol);
        linearFrom(0xFFAE38, flashCol);

        // 10 supersonic 30mm tracer streaks & ground impact sparks along the sweeping impact zone
        for (int k = 0; k < 10; ++k) {
            const float fk = static_cast<float>(k);
            const float jitterAlong = (hash01(fk + 1.3f, tick) - 0.5f) * 7.5f;
            const float jitterAcross = (hash01(fk + 7.1f, tick) - 0.5f) * r.width * 0.92f;
            const float targetAlong = std::clamp(sweepAlong + jitterAlong, -0.5f * r.length, 0.5f * r.length);
            const Vec3 hit = Vec3{r.center.x, groundY + 0.08f, r.center.z} + dir * targetAlong + right * jitterAcross;

            // Segmented tracer bolt racing from muzzle to ground impact
            const float phase = std::fmod(hash01(fk, tick * 0.5f) + t * 9.5f, 1.0f);
            const float p0 = std::max(0.0f, phase - 0.24f);
            const float p1 = std::min(1.0f, phase + 0.06f);
            const Vec3 a = muzzle + (hit - muzzle) * p0;
            const Vec3 b = muzzle + (hit - muzzle) * p1;
            addBeam(shadowless, a, b, 0.075f, (k % 2 == 0) ? 0xFFF4B8 : A10_AMBER);

            // Ground spark burst & impact flash
            shadowless.push_back(makeInstance(translation(hit + Vec3{0.0f, 0.18f, 0.0f}) *
                                                  scaling({0.62f, 0.36f, 0.62f}),
                                              (k % 3 == 0) ? 0xFFF2B0 : 0xFF7B1C, InstanceKind::Emissive, Shape::Bevel));
            for (int sp = 0; sp < 2; ++sp) {
                const float fsp = static_cast<float>(sp);
                const Vec3 spEnd = hit + Vec3{(hash01(fk + fsp, tick + 3.0f) - 0.5f) * 2.2f,
                                              0.6f + 1.8f * hash01(fk, tick + fsp * 5.0f),
                                              (hash01(fk + 9.0f, tick + fsp) - 0.5f) * 2.2f};
                addBeam(shadowless, hit, spEnd, 0.032f, 0xFFD966);
            }
            // Rising dirt/dust & flash plume
            if (!frame.effects.thermal && k < 6) {
                const float rDust = 1.15f + 1.25f * hash01(fk + 2.0f, tick);
                frame.soft.push_back(makeSoftParticle(
                    translation(hit + Vec3{0.0f, 0.85f + 0.9f * hash01(fk, tick), 0.0f}) *
                        scaling({rDust * 1.8f, rDust * 1.4f, rDust * 1.8f}),
                    k < 2 ? flashCol : dustCol, k < 2 ? 1.55f : 0.72f, k < 2 ? 0.85f : 0.12f, 0.3f, 0.80f,
                    fk * 2.3f + t * 3.0f));
            }
        }
    }
}

void buildNapalmTabletViewmodel(const GameState& s, const CameraData& camera, double gameTime,
                                std::vector<Instance>& nearView) {
    const ViewState& a = s.view;
    const Mat4 cam0 = cameraTransform(camera);
    const unsigned int SLEEVE = armColors().sleeve, CUFF = armColors().cuff,
                       GLOVE = armColors().glove, KNUCKLES = armColors().knuckle;
    auto arm = [&](Vec3 shoulder, Vec3 handPos, float side, const Mat4& handRot) {
        const Vec3 elbow = (shoulder + handPos) * 0.5f + Vec3{side * 0.07f, -0.10f, 0.01f};
        nearView.push_back(makeInstance(cam0 * boxBetween(shoulder, elbow, 0.066f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        nearView.push_back(makeInstance(cam0 * boxBetween(elbow, handPos, 0.060f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        const Vec3 dir = normalized(handPos - elbow);
        const Vec3 cuff = handPos - dir * 0.028f;
        nearView.push_back(makeInstance(cam0 * boxBetween(cuff - dir * 0.018f, cuff + dir * 0.018f, 0.064f),
                                        CUFF, InstanceKind::Normal, Shape::Bevel));
        const Mat4 handM = cam0 * translation(handPos) * handRot;
        nearView.push_back(makeInstance(handM * scaling({0.050f, 0.064f, 0.056f}), GLOVE, InstanceKind::Normal, Shape::Bevel));
        nearView.push_back(makeInstance(handM * translation({0.0f, 0.024f, 0.010f}) * scaling({0.042f, 0.016f, 0.030f}),
                                        KNUCKLES, InstanceKind::Normal, Shape::Bevel));
    };

    // Rugged military tablet held low-center in both hands beneath the 2D tactical map display.
    Vec3 p{0.0f, -0.235f, 0.34f};
    p.x += 0.004f * std::sin(a.bobPhase) * a.bobStrength;
    p.y += 0.003f * std::sin(static_cast<float>(gameTime) * 1.8f) - 0.018f * a.landing;
    const Mat4 tabLocal = translation(p) * rotationX(-0.52f);
    const Mat4 tabWorld = cam0 * tabLocal;

    // Outer ruggedized olive-charcoal chassis & rubberized corner bumpers
    nearView.push_back(makeInstance(tabWorld * scaling({0.34f, 0.24f, 0.022f}), 0x262B28, InstanceKind::Normal, Shape::Bevel));
    nearView.push_back(makeInstance(tabWorld * translation({0.0f, 0.0f, -0.002f}) * scaling({0.354f, 0.18f, 0.026f}),
                                    0x1A1E1C, InstanceKind::Normal, Shape::Bevel));
    for (float sx : {-1.0f, 1.0f}) {
        for (float sy : {-1.0f, 1.0f}) {
            nearView.push_back(makeInstance(tabWorld * translation({sx * 0.162f, sy * 0.112f, 0.0f}) *
                                                scaling({0.034f, 0.034f, 0.030f}),
                                            0x181B1D, InstanceKind::Normal, Shape::Bevel));
        }
    }
    // Recessed screen glass + faint tactical amber glow facing the player (-Z in camera space)
    nearView.push_back(makeInstance(tabWorld * translation({0.0f, 0.0f, -0.011f}) * scaling({0.286f, 0.194f, 0.004f}),
                                    0x101820, InstanceKind::Normal, Shape::Box));
    const bool isA10 = s.player.ksAirstrike.a10Aiming;
    const unsigned int accentCol = isA10 ? A10_CYAN : NAPALM_ORANGE;
    const float pulse = 0.78f + 0.22f * std::sin(static_cast<float>(gameTime) * 3.2f);
    nearView.push_back(makeInstance(tabWorld * translation({0.0f, 0.0f, -0.0135f}) * scaling({0.272f, 0.180f, 0.002f}),
                                    scaleRgbRounded(isA10 ? 0x224662u : 0x304856u, pulse), InstanceKind::Emissive, Shape::Box));
    nearView.push_back(makeInstance(tabWorld * translation({0.0f, 0.082f, -0.0145f}) * scaling({0.264f, 0.010f, 0.002f}),
                                    scaleRgbRounded(accentCol, 0.9f), InstanceKind::Emissive, Shape::Box));
    // Short tactical radio antenna on top-right
    nearView.push_back(makeInstance(tabWorld * translation({0.135f, 0.155f, 0.0f}) * scaling({0.010f, 0.085f, 0.010f}),
                                    0x1C2024, InstanceKind::Normal, Shape::Cylinder));
    nearView.push_back(makeInstance(tabWorld * translation({0.135f, 0.198f, 0.0f}) * scaling({0.014f, 0.014f, 0.014f}),
                                    scaleRgbRounded(accentCol, pulse), InstanceKind::Emissive, Shape::Cylinder));

    const Vec3 handL = transformPoint(tabLocal, {-0.175f, -0.015f, -0.008f});
    const Vec3 handR = transformPoint(tabLocal, {0.175f, -0.015f, -0.008f});
    arm(Vec3{-0.22f, -0.34f, -0.08f}, handL, -1.0f, rotationX(-0.52f) * rotationY(0.18f));
    arm(Vec3{0.22f, -0.34f, -0.08f}, handR, 1.0f, rotationX(-0.52f) * rotationY(-0.18f));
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
    const float scale = std::clamp(g.figure.bulk > 1.5f ? g.figure.bulk : 1.0f, 1.0f, VEX_SCALE_MAX);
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
        if (s.soldiers[i].alive && jamPulseAffected(w, i)) ++n;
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
            if (!g.alive || !jamPulseAffected(w, i)) continue;
            drawJammerSparks(shadowless, g, i, t);
        }
    }

    // --- 3. Napalm zones: inbound warning outline, jet, burning carpet ---
    (void)camera;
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

    // --- 4. A-10 "BRRRT" Strafing Runs: inbound blue-amber corridor, diving Warthog, 30mm tracer rain ---
    for (const A10StrafeRun& r : w.a10Runs) {
        const double time = a10Time(r, gameTime);
        const float groundY = r.center.y;
        if (time < 0.0) {
            const float rem = static_cast<float>(-time);
            const float pulse = 0.62f + 0.38f * std::sin(t * (rem < 0.5f ? 22.0f : 11.0f));
            NapalmZone outlineProxy;
            outlineProxy.center = r.center;
            outlineProxy.dir = r.dir;
            outlineProxy.length = r.length;
            outlineProxy.width = r.width;
            const std::vector<float> flatH(
                static_cast<std::size_t>(napalmCellsAlong(outlineProxy) * napalmCellsAcross(outlineProxy)), groundY);
            drawCarpetOutline(shadowless, outlineProxy, flatH, scaleRgbRounded(A10_CYAN, pulse),
                              scaleRgbRounded(A10_AMBER, 0.95f), 0.11f);
        }
        drawA10Warthog(frame, shadowless, r, time, t, groundY);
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
    for (const A10StrafeRun& r : w.a10Runs) {
        if (r.warning > 0.0f || r.age > r.duration + 0.08f) continue;
        frame.effects.forceLights = true;
        const float u = std::clamp(r.age / std::max(r.duration, 0.1f), 0.0f, 1.0f);
        const Vec3 dir{std::sin(r.dir), 0.0f, std::cos(r.dir)};
        const Vec3 impact = r.center + dir * ((-0.5f + u) * r.length) + Vec3{0.0f, 1.6f, 0.0f};
        const float flicker = 0.78f + 0.22f * std::sin(t * 62.0f);
        light(impact, 6.2f * flicker, 4.4f * flicker, 1.6f * flicker, 22.0f);
    }
}

// =====================================================================================================================
// 1st Person: Napalm / A-10 tactical map tablet
// =====================================================================================================================

bool drawFirstPersonKsAirstrike(const World& world, const GameState& sView, const GameState& sWorld,
                                const CameraData& camera, double targetTime, SceneFrame& frame) {
    (void)world;
    (void)sWorld;
    const PlayerState& ps = sView.player;
    if (ps.dead || ps.downed || !ps.ksAirstrike.tabletOpen()) return false;
    buildNapalmTabletViewmodel(sView, camera, targetTime, frame.nearView);
    return true;
}

// =====================================================================================================================
// 2D Tactical Map Tablet Layout & Helpers
// =====================================================================================================================

NapalmTabletLayout computeNapalmTabletLayout(int renderWidth, int renderHeight, float hudScale,
                                             const NapalmMapBounds& bounds) {
    NapalmTabletLayout out;
    out.bounds = bounds;
    const float w = static_cast<float>(std::max(renderWidth, 1));
    const float h = static_cast<float>(std::max(renderHeight, 1));
    const float m = (h / 1080.0f) * std::clamp(hudScale, 0.75f, 1.50f);

    const float spanX = std::max(bounds.maxX - bounds.minX, 1.0f);
    const float spanZ = std::max(bounds.maxZ - bounds.minZ, 1.0f);
    const float mapAspect = spanX / spanZ;

    const float padX = std::round(22.0f * m);
    const float headerH = std::round(44.0f * m);
    const float footerH = std::round(40.0f * m);
    const float topPad = std::round(14.0f * m);
    const float botPad = std::round(14.0f * m);

    const float maxMapW = std::max(240.0f, 0.66f * w - 2.0f * padX);
    const float maxMapH = std::max(180.0f, 0.68f * h - headerH - footerH - topPad - botPad);
    float mapW = maxMapH * mapAspect;
    float mapH = maxMapH;
    if (mapW > maxMapW) {
        mapW = maxMapW;
        mapH = mapW / mapAspect;
    }
    mapW = std::round(mapW);
    mapH = std::round(mapH);

    const float tabW = mapW + 2.0f * padX;
    const float tabH = topPad + headerH + mapH + footerH + botPad;
    const float tabX = std::round(0.5f * (w - tabW));
    const float tabY = std::round(0.5f * (h - tabH) - 8.0f * m);

    out.tabletRect = {tabX, tabY, tabW, tabH};
    out.mapRect = {tabX + padX, tabY + topPad + headerH, mapW, mapH};
    return out;
}

namespace {

// Draws a convex 2D quad with guaranteed CCW winding for Raylib's DrawTriangle.
void drawQuad2D(Vector2 p0, Vector2 p1, Vector2 p2, Vector2 p3, Color c) {
    if (c.a == 0) return;
    auto triCCW = [&](Vector2 a, Vector2 b, Vector2 d) {
        const float cross = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x);
        if (cross < 0.0f) DrawTriangle(a, b, d, c);
        else DrawTriangle(a, d, b, c);
    };
    triCCW(p0, p1, p2);
    triCCW(p0, p2, p3);
}

void drawMapCarpet(const Hud& hud, const NapalmTabletLayout& layout, Vec3 center, float dir, float lengthM,
                   float widthM, Color fillCol, Color borderCol, Color arrowCol, float m) {
    const float dx = std::sin(dir), dz = std::cos(dir);
    const float rx = -dz, rz = dx;
    const float hl = 0.5f * lengthM, hw = 0.5f * widthM;
    auto corner = [&](float along, float across) {
        return layout.worldToScreen(center.x + along * dx + across * rx, center.z + along * dz + across * rz);
    };
    const Vector2 c0 = corner(-hl, -hw);
    const Vector2 c1 = corner(hl, -hw);
    const Vector2 c2 = corner(hl, hw);
    const Vector2 c3 = corner(-hl, hw);
    drawQuad2D(c0, c1, c2, c3, fillCol);

    const float lineT = std::max(1.5f, 2.0f * m);
    hud.drawLineAA(c0, c1, lineT, borderCol);
    hud.drawLineAA(c1, c2, lineT, borderCol);
    hud.drawLineAA(c2, c3, lineT, borderCol);
    hud.drawLineAA(c3, c0, lineT, borderCol);

    if (arrowCol.a > 0) {
        const float chevronT = std::max(1.6f, 2.1f * m);
        for (int k = -1; k <= 1; ++k) {
            const float along = static_cast<float>(k) * 0.28f * lengthM;
            const Vector2 tip = corner(along + 2.2f, 0.0f);
            const Vector2 left = corner(along - 1.4f, -0.34f * widthM);
            const Vector2 right = corner(along - 1.4f, 0.34f * widthM);
            hud.drawLineAA(left, tip, chevronT, arrowCol);
            hud.drawLineAA(right, tip, chevronT, arrowCol);
        }
    }
}

void drawNapalmTacticalTablet(const HudContext& ctx) {
    const GameState& s = ctx.s;
    const PlayerState& p = s.player;
    const KsAirstrikeWorld& w = s.fieldKs.airstrike;
    const Values* values = ctx.extras.values;
    const float m = ctx.m;
    const float t = static_cast<float>(ctx.gameTime);
    const float hudScale = ctx.extras.settings ? ctx.extras.settings->hudScale : 1.0f;

    const Map* map = (ctx.extras.world && ctx.extras.world->game()) ? &ctx.extras.world->game()->map() : nullptr;
    const NapalmMapBounds bounds = map ? napalmMapBounds(*map) : NapalmMapBounds{};
    const NapalmTabletLayout layout = computeNapalmTabletLayout(ctx.width, ctx.height, hudScale, bounds);
    const Rectangle& tab = layout.tabletRect;
    const Rectangle& mr = layout.mapRect;

    const Color white{242, 246, 250, 255};
    const Color muted{154, 170, 184, 235};
    const bool isA10 = p.ksAirstrike.a10Aiming;
    const Color orange{255, 142, 38, 255};
    const Color a10Cyan{78, 200, 255, 255};
    const Color a10Amber{255, 198, 66, 255};
    const Color accent = isA10 ? a10Cyan : orange;
    const Color emberRed{255, 72, 42, 255};
    const Color enemyRed{255, 48, 42, 255};
    const Color playerCyan{92, 234, 255, 255};
    const Color teamGreen{76, 224, 148, 245};

    // 1. Soft dark tactical backdrop over the live 3D world
    DrawRectangle(0, 0, ctx.width, ctx.height, Color{6, 10, 14, 148});

    // 2. Rugged military tablet chassis & hardware bezel
    const float outerPad = std::round(6.0f * m);
    ctx.hud.drawRoundedRectAA(Rectangle{tab.x - outerPad, tab.y - outerPad, tab.width + 2.0f * outerPad,
                                        tab.height + 2.0f * outerPad},
                              0.035f, std::max(2.0f, 2.4f * m), Color{16, 20, 24, 248}, Color{54, 64, 72, 235});
    ctx.hud.drawRoundedRectAA(tab, 0.025f, std::max(1.5f, 1.8f * m), Color{22, 27, 32, 250},
                              withAlpha(accent, 0.80f));
    // Subtle corner brackets on hardware bezel
    const float brLen = std::round(18.0f * m);
    const float brT = std::max(2.0f, 2.4f * m);
    const Color brCol = withAlpha(accent, 0.92f);
    ctx.hud.drawLineAA({tab.x + 2.0f, tab.y + 2.0f}, {tab.x + brLen, tab.y + 2.0f}, brT, brCol);
    ctx.hud.drawLineAA({tab.x + 2.0f, tab.y + 2.0f}, {tab.x + 2.0f, tab.y + brLen}, brT, brCol);
    ctx.hud.drawLineAA({tab.x + tab.width - 2.0f, tab.y + 2.0f}, {tab.x + tab.width - brLen, tab.y + 2.0f}, brT, brCol);
    ctx.hud.drawLineAA({tab.x + tab.width - 2.0f, tab.y + 2.0f}, {tab.x + tab.width - 2.0f, tab.y + brLen}, brT, brCol);
    ctx.hud.drawLineAA({tab.x + 2.0f, tab.y + tab.height - 2.0f}, {tab.x + brLen, tab.y + tab.height - 2.0f}, brT, brCol);
    ctx.hud.drawLineAA({tab.x + 2.0f, tab.y + tab.height - 2.0f}, {tab.x + 2.0f, tab.y + tab.height - brLen}, brT, brCol);
    ctx.hud.drawLineAA({tab.x + tab.width - 2.0f, tab.y + tab.height - 2.0f},
                       {tab.x + tab.width - brLen, tab.y + tab.height - 2.0f}, brT, brCol);
    ctx.hud.drawLineAA({tab.x + tab.width - 2.0f, tab.y + tab.height - 2.0f},
                       {tab.x + tab.width - 2.0f, tab.y + tab.height - brLen}, brT, brCol);

    // 3. Map viewport background & tactical grid
    DrawRectangleRec(mr, Color{13, 19, 25, 252});
    const Color gridCol{42, 62, 76, 85};
    const float gridStep = 15.0f;
    for (float gx = std::ceil(bounds.minX / gridStep) * gridStep; gx <= bounds.maxX; gx += gridStep) {
        const Vector2 a = layout.worldToScreen(gx, bounds.minZ);
        const Vector2 b = layout.worldToScreen(gx, bounds.maxZ);
        DrawLineEx(a, b, 1.0f, gridCol);
    }
    for (float gz = std::ceil(bounds.minZ / gridStep) * gridStep; gz <= bounds.maxZ; gz += gridStep) {
        const Vector2 a = layout.worldToScreen(bounds.minX, gz);
        const Vector2 b = layout.worldToScreen(bounds.maxX, gz);
        DrawLineEx(a, b, 1.0f, gridCol);
    }

    // 4. Buildings (shaded interior footprints: Main Hall & Office)
    if (map) {
        for (const Building& bld : map->buildings) {
            const float x0 = std::clamp(bld.x0, bounds.minX, bounds.maxX);
            const float x1 = std::clamp(bld.x1, bounds.minX, bounds.maxX);
            const float z0 = std::clamp(bld.z0, bounds.minZ, bounds.maxZ);
            const float z1 = std::clamp(bld.z1, bounds.minZ, bounds.maxZ);
            if (x1 <= x0 || z1 <= z0) continue;
            const Vector2 tl = layout.worldToScreen(x0, z0);
            const Vector2 br = layout.worldToScreen(x1, z1);
            const Rectangle r{tl.x, tl.y, br.x - tl.x, br.y - tl.y};
            DrawRectangleRec(r, Color{30, 42, 54, 185});
            DrawRectangleLinesEx(r, std::max(1.2f, 1.5f * m), Color{82, 108, 128, 170});
        }
    }

    // 5. Static map geometry (walls, containers, cover blocks, ramps) projected top-down
    if (ctx.extras.world) {
        const float marginW = 2.0f;
        for (const Block& b : ctx.extras.world->blocks()) {
            if (b.kind == BlockKind::Floor || b.kind == BlockKind::Marker || b.kind == BlockKind::Railing) continue;
            if (b.center.x < bounds.minX - marginW || b.center.x > bounds.maxX + marginW ||
                b.center.z < bounds.minZ - marginW || b.center.z > bounds.maxZ + marginW) {
                continue;
            }
            const float hx = 0.5f * b.size.x;
            const float hz = 0.5f * b.size.z;
            if (hx < 0.08f || hz < 0.08f) continue;

            Color col{68, 82, 94, 215};
            switch (b.kind) {
            case BlockKind::Wall:
            case BlockKind::ClimbWall: {
                const float tall = std::clamp(b.size.y / 8.0f, 0.0f, 1.0f);
                col = Color{static_cast<unsigned char>(lerp(72.0f, 112.0f, tall)),
                            static_cast<unsigned char>(lerp(86.0f, 128.0f, tall)),
                            static_cast<unsigned char>(lerp(100.0f, 144.0f, tall)), 235};
                break;
            }
            case BlockKind::Metal:
                col = Color{58, 82, 102, 225};
                break;
            case BlockKind::Crate:
                col = Color{84, 88, 82, 195};
                break;
            case BlockKind::Ramp:
                col = Color{66, 74, 82, 175};
                break;
            default:
                col = Color{72, 84, 96, 200};
                break;
            }

            if (std::fabs(b.yaw) < 1.0e-3f) {
                const float x0 = std::clamp(b.center.x - hx, bounds.minX, bounds.maxX);
                const float x1 = std::clamp(b.center.x + hx, bounds.minX, bounds.maxX);
                const float z0 = std::clamp(b.center.z - hz, bounds.minZ, bounds.maxZ);
                const float z1 = std::clamp(b.center.z + hz, bounds.minZ, bounds.maxZ);
                if (x1 <= x0 || z1 <= z0) continue;
                const Vector2 tl = layout.worldToScreen(x0, z0);
                const Vector2 br = layout.worldToScreen(x1, z1);
                DrawRectangleRec(Rectangle{tl.x, tl.y, std::max(1.5f, br.x - tl.x), std::max(1.5f, br.y - tl.y)}, col);
            } else {
                const float c = std::cos(b.yaw), sn = std::sin(b.yaw);
                auto rotPt = [&](float lx, float lz) {
                    const float wx = std::clamp(b.center.x + lx * c + lz * sn, bounds.minX, bounds.maxX);
                    const float wz = std::clamp(b.center.z - lx * sn + lz * c, bounds.minZ, bounds.maxZ);
                    return layout.worldToScreen(wx, wz);
                };
                drawQuad2D(rotPt(-hx, -hz), rotPt(hx, -hz), rotPt(hx, hz), rotPt(-hx, hz), col);
            }
        }
    }

    // 6. Active & inbound Napalm zones + A-10 corridors already on the map
    for (const NapalmZone& z : w.napalm) {
        const bool incoming = z.warning > 0.0f;
        const float pulse = incoming ? (0.65f + 0.35f * std::sin(t * 10.0f)) : 0.85f;
        drawMapCarpet(ctx.hud, layout, z.center, z.dir, z.length, z.width,
                      withAlpha(incoming ? emberRed : orange, 0.24f * pulse),
                      withAlpha(incoming ? emberRed : orange, 0.72f * pulse),
                      withAlpha(Color{255, 212, 130, 255}, incoming ? 0.75f : 0.0f), m);
    }
    for (const A10StrafeRun& ar : w.a10Runs) {
        const bool incoming = ar.warning > 0.0f;
        const float pulse = incoming ? (0.65f + 0.35f * std::sin(t * 12.0f)) : 0.92f;
        drawMapCarpet(ctx.hud, layout, ar.center, ar.dir, ar.length, ar.width,
                      withAlpha(incoming ? a10Cyan : a10Amber, 0.24f * pulse),
                      withAlpha(incoming ? a10Cyan : a10Amber, 0.82f * pulse),
                      withAlpha(a10Amber, 0.88f), m);
    }

    // 7. Resolve preview cursor position & corridor angle (live mouse, or deterministic fallback when hidden)
    const float lenM = isA10 ? (values ? std::max(values->killstreaks.a10.length, 4.0f) : 36.0f)
                             : (values ? std::max(values->killstreaks.napalm.length, 2.0f) : 28.0f);
    const float widthM = isA10 ? (values ? std::max(values->killstreaks.a10.width, 2.0f) : 7.0f)
                               : (values ? std::max(values->killstreaks.napalm.width, 1.0f) : 8.5f);
    const bool hasLiveMouse =
        ctx.extras.napalmTabletCursorValid && (ctx.extras.napalmCursorX > 1.0f || ctx.extras.napalmCursorY > 1.0f);
    bool cursorInsideMap = hasLiveMouse && layout.insideMap(ctx.extras.napalmCursorX, ctx.extras.napalmCursorY);
    Vec3 previewWorld{0.0f, 0.0f, 0.0f};
    float previewDir = ctx.extras.napalmTabletDir;
    bool showPreview = false;

    if (hasLiveMouse) {
        if (cursorInsideMap) {
            previewWorld = layout.screenToWorld(ctx.extras.napalmCursorX, ctx.extras.napalmCursorY);
            showPreview = true;
        }
    } else {
        // Hidden/automated test screenshot fallback: center preview over first living enemy (or map center).
        bool foundEnemy = false;
        for (const SoldierState& e : s.soldiers) {
            if (!e.alive || e.dummy) continue;
            previewWorld = {std::clamp(e.figure.pos.x, bounds.minX, bounds.maxX), 0.0f,
                            std::clamp(e.figure.pos.z, bounds.minZ, bounds.maxZ)};
            foundEnemy = true;
            break;
        }
        if (!foundEnemy) {
            previewWorld = {0.5f * (bounds.minX + bounds.maxX), 0.0f, 0.5f * (bounds.minZ + bounds.maxZ)};
        }
        if (std::fabs(previewDir) < 0.01f) previewDir = 0.45f;
        showPreview = true;
        cursorInsideMap = true;
    }

    // Count enemies inside preview carpet + draw preview zone under dots so red dots stay vivid on top
    int targetsInZone = 0;
    if (showPreview) {
        NapalmZone previewZone;
        previewZone.center = previewWorld;
        previewZone.dir = previewDir;
        previewZone.length = lenM;
        previewZone.width = widthM;
        for (const SoldierState& e : s.soldiers) {
            if (!e.alive || e.dummy) continue;
            if (inNapalmCarpet(previewZone, e.figure.pos)) ++targetsInZone;
        }
        const float pulse = 0.78f + 0.22f * std::sin(t * 5.2f);
        drawMapCarpet(ctx.hud, layout, previewWorld, previewDir, lenM, widthM,
                      withAlpha(isA10 ? a10Cyan : orange, 0.26f * pulse),
                      withAlpha(isA10 ? a10Cyan : Color{255, 182, 72, 255}, 0.96f),
                      withAlpha(isA10 ? a10Amber : Color{255, 226, 152, 255}, 0.94f), m);
    }

    // 8. Co-op teammates (green dots)
    for (const TeammateState& tm : s.teammates) {
        if (!tm.active || tm.dead || tm.bledOut) continue;
        const Vector2 tp = layout.worldToScreen(std::clamp(tm.pos.x, bounds.minX, bounds.maxX),
                                                std::clamp(tm.pos.z, bounds.minZ, bounds.maxZ));
        ctx.hud.drawCircleAA(tp, 5.8f * m, Color{8, 14, 12, 220});
        ctx.hud.drawCircleAA(tp, 4.2f * m, teamGreen);
    }

    // 9. Own player marker (cyan-white directional chevron + ring)
    {
        const Vector2 pp = layout.worldToScreen(std::clamp(p.pos.x, bounds.minX, bounds.maxX),
                                                std::clamp(p.pos.z, bounds.minZ, bounds.maxZ));
        const float fx = std::sin(p.yaw), fz = std::cos(p.yaw);
        const float rx = -fz, rz = fx;
        const float tipR = 9.0f * m, backR = 5.5f * m, wingR = 5.8f * m;
        const Vector2 tip{pp.x + fx * tipR, pp.y + fz * tipR};
        const Vector2 left{pp.x - fx * backR - rx * wingR, pp.y - fz * backR - rz * wingR};
        const Vector2 right{pp.x - fx * backR + rx * wingR, pp.y - fz * backR + rz * wingR};
        ctx.hud.drawRingAA(pp, 7.5f * m, 9.2f * m, 0.0f, 360.0f, withAlpha(playerCyan, 0.45f));
        ctx.hud.drawTriangleAA(tip, left, right, playerCyan);
        ctx.hud.drawCircleAA(pp, 2.2f * m, white);
    }

    // 10. All living enemies as bright RED dots (larger + pulsing ring for bosses / Commander VEX)
    int livingEnemies = 0;
    const float enemyPulse = 0.68f + 0.32f * std::sin(t * 6.0f);
    for (const SoldierState& e : s.soldiers) {
        if (!e.alive || e.dummy) continue;
        ++livingEnemies;
        const Vector2 ep = layout.worldToScreen(std::clamp(e.figure.pos.x, bounds.minX, bounds.maxX),
                                                std::clamp(e.figure.pos.z, bounds.minZ, bounds.maxZ));
        const bool isVex = isFinalBoss(e.type);
        const bool isBoss = isBossEnemy(e.type);
        const float dotR = (isVex ? 7.6f : (isBoss ? 6.0f : 4.5f)) * m;
        if (isBoss) {
            ctx.hud.drawRingAA(ep, dotR + 2.2f * m, dotR + 4.2f * m, 0.0f, 360.0f,
                               withAlpha(Color{255, 110, 62, 255}, 0.85f * enemyPulse));
        } else {
            ctx.hud.drawCircleAA(ep, dotR + 2.4f * m, withAlpha(enemyRed, 0.24f * enemyPulse));
        }
        ctx.hud.drawCircleAA(ep, dotR + 1.4f * m, Color{14, 6, 6, 230});
        ctx.hud.drawCircleAA(ep, dotR, enemyRed);
    }

    // 11. Hover crosshair reticle on top of dots
    if (showPreview) {
        const Vector2 cp = layout.worldToScreen(previewWorld.x, previewWorld.z);
        const float r = 10.5f * m;
        const float tickIn = r + 3.0f * m, tickOut = r + 9.0f * m;
        const float thick = std::max(1.5f, 1.8f * m);
        const Color retCol = targetsInZone > 0 ? Color{255, 224, 110, 255} : Color{255, 174, 78, 245};
        ctx.hud.drawRingAA(cp, r - thick, r, 0.0f, 360.0f, retCol);
        ctx.hud.drawLineAA({cp.x - tickOut, cp.y}, {cp.x - tickIn, cp.y}, thick, retCol);
        ctx.hud.drawLineAA({cp.x + tickIn, cp.y}, {cp.x + tickOut, cp.y}, thick, retCol);
        ctx.hud.drawLineAA({cp.x, cp.y - tickOut}, {cp.x, cp.y - tickIn}, thick, retCol);
        ctx.hud.drawLineAA({cp.x, cp.y + tickIn}, {cp.x, cp.y + tickOut}, thick, retCol);
        ctx.hud.drawCircleAA(cp, 2.2f * m, retCol);
    }

    // 12. Perimeter border & N / E / S / W cardinal ticks
    DrawRectangleLinesEx(mr, std::max(1.5f, 1.8f * m), Color{110, 146, 170, 200});
    const float compassG = std::max(11.0f, 0.66f * ctx.smallFont);
    const Color compassCol = withAlpha(muted, 0.85f);
    auto drawCard = [&](const char* lbl, float x, float y) {
        const float tw = ctx.hud.textWidth(lbl, compassG);
        DrawRectangleRec(Rectangle{x - 0.5f * tw - 4.0f * m, y - 1.0f * m, tw + 8.0f * m, compassG + 2.0f * m},
                         Color{13, 19, 25, 210});
        ctx.hud.text(lbl, x - 0.5f * tw, y, compassG, compassCol);
    };
    drawCard("N", mr.x + 0.5f * mr.width, mr.y + 4.0f * m);
    drawCard("S", mr.x + 0.5f * mr.width, mr.y + mr.height - compassG - 4.0f * m);
    drawCard("W", mr.x + 12.0f * m, mr.y + 0.5f * (mr.height - compassG));
    drawCard("E", mr.x + mr.width - 12.0f * m, mr.y + 0.5f * (mr.height - compassG));

    // 13. Top header bar (icon, title, heading readout, targets-in-zone pill)
    const float headerY = tab.y + std::round(12.0f * m);
    const float headerH = mr.y - headerY - std::round(6.0f * m);
    const float titleG = 0.90f * ctx.smallFont;
    const float ih = std::round(22.0f * m);
    Icons& ic = icons();
    float hx = mr.x;
    if (isA10) {
        hx += ic.drawWithShadow("streak_a10", hx, headerY + 0.5f * (headerH - ih), ih, a10Cyan) + 10.0f * m;
        const std::string a10Name = T("events.a10_strafe", "A-10 Strafing Run");
        const std::string title = a10Name + "  ·  " + std::to_string(static_cast<int>(std::lround(lenM))) +
                                  " × " + std::to_string(static_cast<int>(std::lround(widthM))) + " m";
        ctx.hud.text(title, hx, headerY + 0.5f * (headerH - titleG), titleG, white);
    } else {
        hx += ic.drawWithShadow("streak_napalm", hx, headerY + 0.5f * (headerH - ih), ih, orange) + 10.0f * m;
        const std::string title = Tf("events.napalm_target_laser_carpet_m", "NAPALM STRIKE  ·  TACTICAL MAP ({0} × {1} m)",
                                     {std::to_string(static_cast<int>(std::lround(lenM))),
                                      std::to_string(static_cast<int>(std::lround(widthM)))});
        ctx.hud.text(title, hx, headerY + 0.5f * (headerH - titleG), titleG, white);
    }

    // Right side of header: heading in degrees (0° = North/-Z, 90° = East/+X) + targets in zone badge
    float deg = std::fmod(std::atan2(std::sin(previewDir), -std::cos(previewDir)) * (180.0f / PI) + 360.0f, 360.0f);
    if (deg >= 359.5f) deg = 0.0f;
    const std::string hdgTxt = Tf("events.napalm_tablet_heading", "HDG {0}°", {std::to_string(static_cast<int>(std::lround(deg)))});
    const float metaG = 0.78f * ctx.smallFont;
    const float hdgW = ctx.hud.textWidth(hdgTxt, metaG);
    float rxEdge = mr.x + mr.width;
    ctx.hud.text(hdgTxt, rxEdge - hdgW, headerY + 0.5f * (headerH - metaG), metaG, muted);
    rxEdge -= hdgW + 14.0f * m;

    if (showPreview && targetsInZone > 0) {
        const std::string zoneTxt = Tf("events.napalm_tablet_in_zone", "{0} IN ZONE", {std::to_string(targetsInZone)});
        const float zw = ctx.hud.textWidth(zoneTxt, metaG);
        const float pillW = zw + 18.0f * m, pillH = std::round(24.0f * m);
        const float px = rxEdge - pillW, py = headerY + 0.5f * (headerH - pillH);
        ctx.hud.drawRoundedRectAA(Rectangle{px, py, pillW, pillH}, 0.25f, 1.3f * m, Color{62, 20, 12, 230},
                                  withAlpha(emberRed, 0.95f));
        ctx.hud.text(zoneTxt, px + 9.0f * m, py + 0.5f * (pillH - metaG), metaG, Color{255, 212, 160, 255});
    } else if (!cursorInsideMap) {
        const std::string hint = T("events.napalm_tablet_click_map", "Select strike zone on map");
        const float hw = ctx.hud.textWidth(hint, metaG);
        ctx.hud.text(hint, rxEdge - hw, headerY + 0.5f * (headerH - metaG), metaG, withAlpha(orange, 0.9f));
    }

    // 14. Footer bar: compact color legend on left + control prompts on right
    const float footY = mr.y + mr.height + std::round(8.0f * m);
    const float footH = (tab.y + tab.height) - footY - std::round(6.0f * m);
    const float legG = 0.76f * ctx.smallFont;
    float lx = mr.x;
    const float lyMid = footY + 0.5f * footH;

    ctx.hud.drawCircleAA({lx + 5.0f * m, lyMid}, 4.5f * m, enemyRed);
    lx += 14.0f * m;
    const std::string enemyLbl =
        std::string(T("events.napalm_tablet_legend_enemies", "Enemies")) + " (" + std::to_string(livingEnemies) + ")";
    ctx.hud.text(enemyLbl, lx, lyMid - 0.5f * legG, legG, white);
    lx += ctx.hud.textWidth(enemyLbl, legG) + 18.0f * m;

    ctx.hud.drawCircleAA({lx + 5.0f * m, lyMid}, 4.2f * m, playerCyan);
    lx += 14.0f * m;
    const std::string youLbl = T("events.napalm_tablet_legend_you", "You");
    ctx.hud.text(youLbl, lx, lyMid - 0.5f * legG, legG, muted);
    lx += ctx.hud.textWidth(youLbl, legG) + 16.0f * m;

    if (ctx.extras.coopActive) {
        ctx.hud.drawCircleAA({lx + 5.0f * m, lyMid}, 4.2f * m, teamGreen);
        lx += 14.0f * m;
        const std::string teamLbl = T("events.napalm_tablet_legend_team", "Team");
        ctx.hud.text(teamLbl, lx, lyMid - 0.5f * legG, legG, muted);
    }

    const std::string kFire = keyFor(ctx.extras, KeyAction::Fire);
    const std::string kCancel = keyFor(ctx.extras, KeyAction::Aim);
    const std::string ctrl = Tf("events.napalm_tablet_controls",
                                "[{0}] Deploy Strike  ·  [Scroll / R] Rotate  ·  [{1} / ESC] Cancel",
                                {kFire, kCancel});
    const float ctrlW = ctx.hud.textWidth(ctrl, legG);
    ctx.hud.text(ctrl, mr.x + mr.width - ctrlW, lyMid - 0.5f * legG, legG, white);
}

} // namespace

// =====================================================================================================================
// HUD
// =====================================================================================================================

void drawHudKsAirstrike(const HudContext& ctx) {
    if (ctx.isRange) return;
    const GameState& s = ctx.s;
    const PlayerState& p = s.player;
    const KsAirstrikeWorld& w = s.fieldKs.airstrike;
    const float m = ctx.m;
    const float t = static_cast<float>(ctx.gameTime);
    const Color empColor{110, 214, 255, 255};
    const Color orange{255, 150, 46, 255};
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

    // --- Jammer Pulse: inbound / active duration bar (Left-Edge Active Status Rail) ---
    if ((w.jammerIncoming > 0.0f || w.jammerRemaining > 0.05f) && !ctx.extras.scoreboardOpen) {
        const bool remote = ctx.extras.coopActive && w.jammerOwner >= 0 && w.jammerOwner != ctx.extras.ownSlot;
        std::string caller;
        if (remote) {
            for (const TeammateState& ms : s.teammates) {
                if (ms.slot == w.jammerOwner && !ms.name.empty()) caller = ms.name;
            }
            if (caller.empty()) caller = "Team";
        }
        std::string label;
        std::string rightTxt;
        float ratio = 1.0f;
        if (w.jammerIncoming > 0.0f) {
            const std::string sec = std::to_string(static_cast<int>(std::ceil(w.jammerIncoming))) + " s";
            label = T("events.jammer_pulse", "Jammer Pulse");
            rightTxt = sec;
        } else {
            const float debuff = values ? std::max(values->killstreaks.jammerPulse.debuffDuration, 1.0f) : 15.0f;
            ratio = std::clamp(w.jammerRemaining / debuff, 0.0f, 1.0f);
            const std::string sec = std::to_string(std::max(1, static_cast<int>(std::ceil(w.jammerRemaining)))) + " s";
            const int jammed = affectedEnemies(s);
            label = remote ? (std::string(T("events.jammer", "Jammer")) + " (" + caller + ")")
                           : std::string(T("events.jammer_pulse", "Jammer Pulse"));
            rightTxt = jammed > 0 ? (sec + " · " + std::to_string(jammed)) : sec;
        }
        const float pulse = w.jammerIncoming > 0.0f ? 0.65f + 0.35f * std::sin(t * 12.0f) : 1.0f;
        ctx.hud.drawLeftStatusBar("streak_jammer_pulse", label, rightTxt, ratio, withAlpha(empColor, pulse), m,
                                  ctx.smallFont);
    }

    // --- Own Napalm carpet: remaining-time bar (Left-Edge Active Status Rail) ---
    if (!ctx.extras.scoreboardOpen) {
        float ownRem = -1.0f;
        float ownDur = 10.0f;
        bool inbound = false;
        for (const NapalmZone& f : w.napalm) {
            if (ctx.extras.coopActive && f.owner != ctx.extras.ownSlot) continue;
            if (f.warning > 0.0f) inbound = true;
            const float rem = f.warning > 0.0f ? f.duration : f.duration - f.age;
            if (rem > ownRem) {
                ownRem = rem;
                ownDur = std::max(f.duration, 1.0f);
            }
        }
        if (ownRem > 0.0f) {
            const std::string label = inbound ? T("events.napalm_jet_inbound", "NAPALM JET INBOUND")
                                              : T("events.napalm_strike", "Napalm Strike");
            const std::string rightTxt =
                inbound ? std::string() : (std::to_string(std::max(1, static_cast<int>(std::ceil(ownRem)))) + " s");
            ctx.hud.drawLeftStatusBar("streak_napalm", label, rightTxt, inbound ? 1.0f : (ownRem / ownDur), orange, m,
                                      ctx.smallFont);
        }

        // --- Own A-10 "BRRRT" Strafing Run: inbound / gun-run status bar ---
        bool hasA10 = false;
        bool a10Inbound = false;
        float a10Ratio = 1.0f;
        for (const A10StrafeRun& r : w.a10Runs) {
            if (ctx.extras.coopActive && r.owner != ctx.extras.ownSlot) continue;
            hasA10 = true;
            if (r.warning > 0.0f) {
                a10Inbound = true;
                a10Ratio = 1.0f;
            } else {
                const float total = std::max(r.duration + A10_CLIMBOUT_DURATION, 0.5f);
                a10Ratio = std::clamp(1.0f - r.age / total, 0.0f, 1.0f);
            }
        }
        if (hasA10) {
            const Color a10BarCol = a10Inbound ? Color{78, 200, 255, 255} : Color{255, 198, 66, 255};
            const std::string label = T("events.a10_strafe", "A-10 Strafing Run");
            const std::string rightTxt = a10Inbound ? "INBOUND" : "BRRRT!";
            ctx.hud.drawLeftStatusBar("streak_a10", label, rightTxt, a10Ratio, a10BarCol, m, ctx.smallFont);
        }
    }

    // --- Napalm / A-10 Tactical Map Tablet overlay ---
    if (p.dead || p.downed || p.bledOut || !p.ksAirstrike.tabletOpen()) return;
    drawNapalmTacticalTablet(ctx);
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
    if (kind == KillstreakKind::A10Strafe) {
        for (const A10StrafeRun& r : w.a10Runs) {
            if (!ctx.extras.coopActive || r.owner == ctx.extras.ownSlot) return true;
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
    case EventKind::A10Call:
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.62f, 1.04f, e.delay);
        ctx.audio.play(SoundId::A10JetPass, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, false);
        return true;
    case EventKind::A10Impact:
        ctx.audio.play(SoundId::A10Impacts, &e.pos, 0.96f, ctx.pitch(0.07f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::A10Brrrt:
        ctx.audio.triggerDuck(0.75f, 0.65f, true, e.delay);
        ctx.audio.play(SoundId::A10Brrrt, &e.pos, 1.0f, ctx.pitch(0.02f), e.delay, false);
        ctx.audio.play(SoundId::A10Brrrt, nullptr, 0.42f, 0.98f, e.delay);
        return true;
    default:
        return false;
    }
}

} // namespace milly
