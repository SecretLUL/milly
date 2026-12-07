// Effects core: reset, dedicated RNG streams, barrel smoke, and drawing all effects.
// The remaining parts: effects_events.cpp (process), effects_hits.cpp, effects_explosion.cpp,
// effects_bosses.cpp, and effects_vex.cpp; shared helpers in effects_internal.h.
#include "client/effects.h"

#include "client/color.h"
#include "client/effects_internal.h"
#include "client/scene_frame.h"
#include "client/settings.h"
#include "core/event.h"
#include "core/figures.h"
#include "core/tick.h"
#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

using namespace effects_internal;

namespace {

Instance makeColoredInstance(const Mat4& transform, const float color[3], InstanceKind kind) {
    Instance i;
    std::memcpy(i.transform, transform.m, sizeof i.transform);
    i.color[0] = color[0];
    i.color[1] = color[1];
    i.color[2] = color[2];
    i.color[3] = static_cast<float>(static_cast<int>(kind));
    return i;
}

// Transform of a streak along a direction (z = dir).
Mat4 alongDir(Vec3 pos, Vec3 dir, float thickness, float len) {
    const Vec3 z = dir;
    Vec3 x = cross(Vec3{0.0f, 1.0f, 0.0f}, z);
    x = dot(x, x) < 1.0e-4f ? Vec3{1.0f, 0.0f, 0.0f} : normalized(x);
    const Vec3 y = cross(z, x);
    Mat4 m;
    m.m[0] = x.x * thickness, m.m[1] = x.y * thickness, m.m[2] = x.z * thickness;
    m.m[4] = y.x * thickness, m.m[5] = y.y * thickness, m.m[6] = y.z * thickness;
    m.m[8] = z.x * len, m.m[9] = z.y * len, m.m[10] = z.z * len;
    m.m[12] = pos.x, m.m[13] = pos.y, m.m[14] = pos.z;
    return m;
}

// Position of a soft plume after elapsed time `age` (closed-form: buoyancy and drag).
Vec3 plumePos(const Effects::Plume& s, float age) {
    const Vec3 g{0.0f, s.buoyancy, 0.0f};
    Vec3 p;
    if (s.drag > 1.0e-4f) {
        const float k = s.drag;
        const float e = std::exp(-k * age);
        const Vec3 terminal = g * (1.0f / k);
        p = s.pos + terminal * age + (s.vel - terminal) * ((1.0f - e) / k);
    } else {
        p = s.pos + s.vel * age + g * (0.5f * age * age);
    }
    if (p.y < s.floorY) p.y = s.floorY;
    return p;
}

// Casings: dimensions (x, y, length) and colors of parts.
struct CasingPart {
    Vec3 size;
    float offset; // along the casing
    unsigned int color;
};
constexpr CasingPart CASING_RIFLE[2] = {{{0.0095f, 0.0095f, 0.040f}, -0.004f, 0xC9A13E},
                                        {{0.0068f, 0.0068f, 0.010f}, 0.021f, 0xB8902F}};
constexpr CasingPart CASING_PISTOL[1] = {{{0.0098f, 0.0098f, 0.019f}, 0.0f, 0xCFA548}};
constexpr CasingPart CASING_SHOTGUN[2] = {{{0.0205f, 0.0205f, 0.052f}, 0.006f, 0xA3241E},
                                          {{0.0212f, 0.0212f, 0.014f}, -0.026f, 0xC79A3A}};
// Sniper bolt-action: long, thick brass casing (.338) with narrow neck.
constexpr CasingPart CASING_SNIPER[2] = {{{0.0130f, 0.0130f, 0.056f}, -0.006f, 0xC9A13E},
                                         {{0.0088f, 0.0088f, 0.016f}, 0.029f, 0xB8902F}};

} // namespace

void Effects::reset(std::uint64_t seed) {
    rngState_ = seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    if (rngState_ == 0) rngState_ = 1;
    soundRngState_ = (seed ^ 0xA0761D6478BD642Full) | 1ull;
    corpseImpact_.clear();
    holes_.clear();
    particles_.clear();
    casings_.clear();
    magazines_.clear();
    sounds_.clear();
    lastReloadRatio_ = -1.0f;
    lastReloadClass_ = -1;
    reloadIsAkimbo_ = false;
    reloadAkimboMask_ = 0;
    fire_.clear();
    smoke_.clear();
    scorches_.clear();
    bloodDecals_.clear();
    shakes_.clear();
    wasBurning_.clear();
    afterburnUntil_.clear();
    juggernauts_.clear();
    heat_ = 0.0f;
    heatLeft_ = 0.0f;
    heatClass_ = -1;
    lastShot_ = -10.0;
    lastShotLeft_ = -10.0;
    barrelSmokeRem_ = 0.0f;
    barrelSmokeRemLeft_ = 0.0f;
    kicks_.clear();
    lights_.clear();
    sniperTracers_.clear();
    boltTrails_.clear();
    trackedBolts_.clear();
    xpChain_ = 0;
    xpChainLast_ = -100.0;
    plateBreakTime_ = -100.0;
    fireModeSwitchTime_ = -100.0;
}

float Effects::soundRand01() {
    soundRngState_ ^= soundRngState_ >> 12;
    soundRngState_ ^= soundRngState_ << 25;
    soundRngState_ ^= soundRngState_ >> 27;
    return static_cast<float>((soundRngState_ * 0x2545F4914F6CDD1Dull) >> 40) / 16777216.0f;
}

float Effects::rand01() {
    // xorshift64*: fast, and always produces the same sequence for the same seed.
    rngState_ ^= rngState_ >> 12;
    rngState_ ^= rngState_ << 25;
    rngState_ ^= rngState_ >> 27;
    const std::uint64_t r = rngState_ * 0x2545F4914F6CDD1Dull;
    return static_cast<float>(r >> 40) / 16777216.0f;
}

Vec3 Effects::randDir() {
    const float up = randRange(-1.0f, 1.0f);
    const float angle = randRange(0.0f, 2.0f * PI);
    const float flat = std::sqrt(std::max(1.0f - up * up, 0.0f));
    return {flat * std::cos(angle), up, flat * std::sin(angle)};
}

void Effects::updateBarrelSmoke(const World& world, const Settings& settings, float aspectRatio,
                                double startTime, double endTime) {
    const WeaponValues* weapon = world.weapon();
    const GameState& gs = world.state().game;
    if (!weapon || !hasGameRules(world.scene()) || gs.player.dead || gs.player.downed || gs.player.bledOut) {
        heat_ = 0.0f;
        heatLeft_ = 0.0f;
        barrelSmokeRem_ = 0.0f;
        barrelSmokeRemLeft_ = 0.0f;
        return;
    }
    const int wClass = static_cast<int>(weapon->weaponClass);
    if (wClass != heatClass_) {
        heat_ = 0.0f; // different weapon in hand: its barrel is cold
        heatLeft_ = 0.0f;
        barrelSmokeRem_ = 0.0f;
        barrelSmokeRemLeft_ = 0.0f;
        heatClass_ = wClass;
    }
    heat_ = std::max(heat_ - 1.8f * static_cast<float>(TICK_DURATION), 0.0f);
    if (gs.weapon.akimbo) {
        heatLeft_ = std::max(heatLeft_ - 1.8f * static_cast<float>(TICK_DURATION), 0.0f);
    } else {
        heatLeft_ = 0.0f;
        barrelSmokeRemLeft_ = 0.0f;
    }
    // No barrel smoke while aiming, sprinting, reloading, or during equipment animations (otherwise smoke floats in the sight).
    const bool weaponSteady = gs.player.adsRatio < 0.20f && gs.player.sprintRatio < 0.25f && !gs.weapon.reloading &&
                              gs.player.swapRatio < 0.05f && gs.player.plateRatio < 0.05f &&
                              gs.player.knifeRatio < 0.05f && gs.player.throwRatio < 0.05f &&
                              gs.player.grenadeInHand == 0;
    auto emitBarrelSmoke = [&](float heatVal, double lastShotTime, float& smokeRem, bool leftHand) {
        // Only after roughly half a magazine of sustained fire, and only once firing stops.
        const float excess = heatVal - 16.0f;
        if (!weaponSteady || excess <= 0.0f || endTime - lastShotTime < 0.22) {
            smokeRem = 0.0f;
            return;
        }
        const float amount = std::min(excess / 16.0f, 1.0f);
        smokeRem += 0.22f * amount + 0.06f;
        while (smokeRem >= 1.0f) {
            smokeRem -= 1.0f;
            EjectionPoint ep;
            if (!muzzlePoint(world, gs, settings, aspectRatio, &ep, leftHand)) break;
            Plume& w = newFire(startTime + static_cast<double>(randRange(0.0f, static_cast<float>(TICK_DURATION))));
            w.fromBarrel = true;
            w.duration = randRange(0.50f, 0.80f);
            w.pos = ep.pos + ep.forward * 0.02f;
            w.vel = ep.up * randRange(0.18f, 0.32f) + ep.right * randRange(-0.04f, 0.04f) +
                    Vec3{0.0f, randRange(0.22f, 0.42f), 0.0f} + gs.player.vel * 0.45f;
            w.drag = 1.5f;
            w.buoyancy = 0.28f;
            w.r0 = 0.005f;
            w.r1 = randRange(0.026f, 0.042f);
            w.growth = 1.3f;
            w.shape = {1.0f, 1.5f, 1.0f};
            linearFrom(0xD6D8DA, w.color0);
            linearFrom(0xE2E4E6, w.color1);
            w.density = 0.22f * (0.4f + 0.6f * amount);
            w.noise = 0.85f;
            w.fadeIn = 0.14f;
            w.fadeOut = 0.6f;
            w.spin = randRange(0.0f, 6.28f);
            w.spinSpeed = randRange(-0.8f, 0.8f);
        }
    };
    emitBarrelSmoke(heat_, lastShot_, barrelSmokeRem_, false);
    if (gs.weapon.akimbo) {
        emitBarrelSmoke(heatLeft_, lastShotLeft_, barrelSmokeRemLeft_, true);
    }
}

void Effects::drawSoft(double time, std::vector<SoftParticle>& soft, bool throughOptic, bool thermal) const {
    auto drawList = [&](const std::vector<Plume>& list) {
        for (const Plume& w : list) {
            const float age = static_cast<float>(time - w.start);
            if (age < 0.0f || age > w.duration) continue;
            if (w.fromBarrel && throughOptic) continue;
            if (thermal && w.emissive0 < 0.5f) continue; // through thermal, only emissive (hot) particles are visible
            const float u = age / w.duration;
            const float r = w.r0 + (w.r1 - w.r0) * (1.0f - std::pow(1.0f - u, w.growth));
            if (r <= 0.002f) continue;
            const float inAlpha = smoothstep(u / std::max(w.fadeIn, 1.0e-3f));
            const float outAlpha = smoothstep((1.0f - u) / std::max(w.fadeOut, 1.0e-3f));
            const float opacity = w.density * inAlpha * outAlpha;
            if (opacity < 0.01f) continue;
            const float cf = std::pow(u, w.colorShift);
            float color[3];
            for (int k = 0; k < 3; ++k) color[k] = w.color0[k] + (w.color1[k] - w.color0[k]) * cf;
            const float emissive = w.emissive0 + (w.emissive1 - w.emissive0) * cf;
            // Density scaled so opacity holds along the shortest path through the center.
            const float rShort = r * std::min(std::min(w.shape.x, w.shape.y), w.shape.z);
            const float density = opacity / ((4.0f / 3.0f) * rShort);
            const Vec3 p = plumePos(w, age);
            const Mat4 transform = translation(p) * rotationY(w.spin + w.spinSpeed * age) * scaling(w.shape * (2.0f * r));
            soft.push_back(makeSoftParticle(transform, color, density, emissive, w.additive, w.noise, w.seed + 0.25f * age));
        }
    };
    if (!thermal) drawList(scorches_);
    drawList(smoke_);
    drawList(fire_);
}

void Effects::kick(double time, float* roll, float* fovFactor) const {
    float r = 0.0f, s = 0.0f;
    for (const CameraKick& k : kicks_) {
        const float age = static_cast<float>(time - k.start);
        if (age < 0.0f || age > k.duration) continue;
        // Fast snap (0.03 s), then smooth recovery.
        const float env = age < 0.03f ? age / 0.03f : 1.0f - smoothstep((age - 0.03f) / std::max(k.duration - 0.03f, 0.01f));
        r += k.roll * env;
        s += k.fov * env;
    }
    // Many rapid hits (MG) do not stack to infinity.
    *roll = std::clamp(r, -degToRad(2.0f), degToRad(2.0f));
    *fovFactor = 1.0f + std::clamp(s, -0.095f, 0.04f);
}

void Effects::lights(double time, FrameEffects& target, Vec3 cameraPos) const {
    struct Candidate {
        float weight;
        int index;
        PointLight light;
    };
    std::vector<Candidate> active;
    active.reserve(lights_.size());
    for (int i = 0; i < static_cast<int>(lights_.size()); ++i) {
        const FlashLight& fl = lights_[static_cast<std::size_t>(i)];
        const float age = static_cast<float>(time - fl.start);
        if (age < 0.0f || age > fl.duration) continue;
        const float u = age / std::max(fl.duration, 0.001f);
        // Fast flash (0.015 s), then smooth decay.
        const float env = std::min(age / 0.015f, 1.0f) * (1.0f - u) * (1.0f - u);
        if (env < 0.02f) continue;
        PointLight l;
        l.pos = fl.pos;
        l.radius = fl.radius * (0.65f + 0.35f * (1.0f - u));
        for (int k = 0; k < 3; ++k) l.color[k] = fl.color[k] * fl.strength * env;
        const float d2 = dot(fl.pos - cameraPos, fl.pos - cameraPos);
        const float weight = (fl.strength * env * fl.radius) / (1.0f + 0.015f * d2);
        active.push_back({weight, i, l});
    }
    if (active.empty()) return;
    std::sort(active.begin(), active.end(), [](const Candidate& a, const Candidate& b) {
        if (a.weight != b.weight) return a.weight > b.weight;
        return a.index < b.index;
    });
    for (const Candidate& c : active) {
        if (target.lightCount >= MAX_LIGHTS) break;
        target.lights[target.lightCount++] = c.light;
    }
}

void Effects::shake(double time, float* yaw, float* pitch, float* roll) const {
    float g = 0.0f, n = 0.0f, r = 0.0f;
    constexpr float TWO_PI = 6.2832f;
    for (const CameraShake& st : shakes_) {
        const float age = static_cast<float>(time - st.start);
        if (age < 0.0f || age > 1.2f) continue;
        // Short, punchy impulse that decays in roughly half a second.
        const float env = st.strength * std::exp(-5.0f * age) * std::min(age / 0.015f, 1.0f);
        g += env * 0.022f * (0.65f * std::sin(TWO_PI * 11.3f * age + st.phase[0]) + 0.35f * std::sin(TWO_PI * 23.7f * age + st.phase[1]));
        n += env * 0.030f * (0.60f * std::sin(TWO_PI * 9.1f * age + st.phase[1]) + 0.40f * std::sin(TWO_PI * 19.3f * age + st.phase[2]));
        r += env * 0.018f * std::sin(TWO_PI * 7.7f * age + st.phase[2]);
    }
    *yaw = g;
    *pitch = n;
    *roll = r;
}

void Effects::draw(double time, std::vector<Instance>& instances, bool flyingCasings) const {
    // --- Bullet holes --------------------------------------------------------------------
    for (const BulletHole& l : holes_) {
        if (time < l.start) continue;
        float f = 1.0f;
        if (l.fadeAt >= 0.0) {
            f = 1.0f - static_cast<float>(time - l.fadeAt) / HOLE_FADE_DURATION;
            if (f <= 0.0f) continue;
        }
        const float s = l.size * f;
        // Chipped rim of two rotated squares (star-like), with the dark hole on top.
        instances.push_back(makeColoredInstance(l.basis * rotationZ(l.rotation) * translation({0.0f, 0.0f, 0.0025f}) *
                                                    scaling({s, s, 0.003f}),
                                                l.ring, InstanceKind::Normal));
        instances.push_back(makeColoredInstance(l.basis * rotationZ(l.rotation + 0.785f) * translation({0.0f, 0.0f, 0.0025f}) *
                                                    scaling({0.78f * s, 0.78f * s, 0.003f}),
                                                l.ring, InstanceKind::Normal));
        instances.push_back(makeColoredInstance(l.basis * rotationZ(l.rotation + 0.4f) * translation({0.0f, 0.0f, 0.003f}) *
                                                    scaling({l.core * s, l.core * s, 0.004f}),
                                                l.center, InstanceKind::Normal));
    }

    // --- Blood decals --------------------------------------------------------------------
    static float bloodFresh[3], bloodDry[3];
    static bool bloodColorsReady = false;
    if (!bloodColorsReady) {
        linearFrom(0x8F1212, bloodFresh);
        linearFrom(0x450C0C, bloodDry);
        bloodColorsReady = true;
    }
    for (const BloodDecal& f : bloodDecals_) {
        const float age = static_cast<float>(time - f.start);
        if (age < 0.0f || age > BLOOD_LIFETIME) continue;
        // Spreads briefly, dries darker over a few seconds, and shrinks away at the end.
        const float g = (0.3f + 0.7f * smoothstep(age / std::max(f.growTime, 0.01f))) *
                        (1.0f - smoothstep((age - (BLOOD_LIFETIME - 2.0f)) / 2.0f));
        if (g <= 0.01f) continue;
        const float dry = smoothstep(age / 9.0f);
        float color[3];
        for (int k = 0; k < 3; ++k) color[k] = bloodFresh[k] + (bloodDry[k] - bloodFresh[k]) * dry;
        instances.push_back(makeColoredInstance(f.basis * rotationZ(f.rotation) * translation({0.0f, 0.0f, f.height}) *
                                                    scaling({f.width * g, f.length * g, 0.003f}),
                                                color, InstanceKind::Normal));
        if (f.star) {
            instances.push_back(makeColoredInstance(f.basis * rotationZ(f.rotation + 0.785f) *
                                                        translation({0.0f, 0.0f, f.height + 0.0004f}) *
                                                        scaling({0.76f * f.width * g, 0.76f * f.length * g, 0.003f}),
                                                    color, InstanceKind::Normal));
        }
    }

    // --- Particles -----------------------------------------------------------------------
    for (const Particle& t : particles_) {
        const float age = static_cast<float>(time - t.start);
        if (age < 0.0f || age > t.duration) continue;
        const float u = age / t.duration;
        Vec3 v;
        const Vec3 p = particlePos(t, age, &v);
        switch (t.style) {
        case 2: { // Spark: a streak along velocity that shortens over time
            const float speed = length(v);
            const Vec3 dir = speed > 1.0e-3f ? v * (1.0f / speed) : Vec3{0.0f, 1.0f, 0.0f};
            const float len = std::max(t.shape.z, speed * 0.022f) * (1.0f - 0.6f * u);
            instances.push_back(makeColoredInstance(alongDir(p, dir, t.shape.x * (1.0f - 0.5f * u), len), t.color, t.kind));
            break;
        }
        case 3: { // Flash: shrinks immediately
            const float g = 1.0f - u;
            instances.push_back(makeColoredInstance(translation(p) * rotationY(0.7f) * rotationX(0.6f) * scaling(t.shape * g),
                                                    t.color, t.kind));
            break;
        }
        default: {
            // Dust grows quickly and fades; debris shrinks only at the end.
            const float g = t.style == 1 ? (0.35f + 0.65f * smoothstep(u / 0.2f)) * (1.0f - smoothstep((u - 0.45f) / 0.55f))
                                         : 1.0f - smoothstep((u - 0.75f) / 0.25f);
            if (g <= 0.001f) break;
            const float w = t.spin + t.spinSpeed * age;
            instances.push_back(makeColoredInstance(translation(p) * rotationY(w) * rotationX(0.8f * w) * scaling(t.shape * g),
                                                    t.color, t.kind));
            break;
        }
        }
    }

    // --- Casings -------------------------------------------------------------------------
    static float colorRifle[2][3], colorPistol[1][3], colorShotgun[2][3];
    static bool casingColorsReady = false;
    if (!casingColorsReady) {
        for (int i = 0; i < 2; ++i) linearFrom(CASING_RIFLE[i].color, colorRifle[i]);
        linearFrom(CASING_PISTOL[0].color, colorPistol[0]);
        for (int i = 0; i < 2; ++i) linearFrom(CASING_SHOTGUN[i].color, colorShotgun[i]);
        casingColorsReady = true;
    }
    for (const Casing& h : casings_) {
        const float age = static_cast<float>(time - h.start);
        if (age < 0.0f) continue;
        if (!flyingCasings && (!h.landed || age < h.t[1])) continue;
        Vec3 p;
        float roll = h.rollSpeed * age, yaw = h.yaw + h.yawSpeed * age, size = 1.0f;
        if (!h.landed || age < h.t[1]) {
            p = h.p[0] + h.v[0] * age + Vec3{0.0f, -0.5f * GRAVITY * age * age, 0.0f};
            if (!h.landed && age > 3.0f) continue;
        } else {
            // After first bounce: spins slower and tips flat until resting.
            const float untilRest = std::min(age, h.t[3]);
            yaw = h.yaw + h.yawSpeed * (h.t[1] + 0.3f * (untilRest - h.t[1]));
            const float rollImpact = h.rollSpeed * h.t[1];
            const float flat = std::round(rollImpact / PI) * PI;
            roll = lerp(rollImpact, flat, smoothstep((untilRest - h.t[1]) / std::max(h.t[3] - h.t[1], 0.001f)));
            if (age < h.t[2]) {
                const float s = age - h.t[1];
                p = h.p[1] + h.v[1] * s + Vec3{0.0f, -0.5f * GRAVITY * s * s, 0.0f};
            } else if (age < h.t[3]) {
                const float s = age - h.t[2];
                p = h.p[2] + h.v[2] * s + Vec3{0.0f, -0.5f * GRAVITY * s * s, 0.0f};
            } else {
                p = h.p[3];
                const float resting = age - h.t[3];
                if (resting > CASING_LIFETIME) size = 1.0f - (resting - CASING_LIFETIME) / CASING_FADE_DURATION;
                if (size <= 0.0f) continue;
            }
        }
        const Mat4 transform = translation(p) * rotationY(yaw) * rotationX(roll);
        const CasingPart* parts =
            h.type == 2 ? CASING_SHOTGUN : (h.type == 1 ? CASING_PISTOL : (h.type == 3 ? CASING_SNIPER : CASING_RIFLE));
        const int count = h.type == 1 ? 1 : 2;
        for (int i = 0; i < count; ++i) {
            const float* color = h.type == 2 ? colorShotgun[i] : (h.type == 1 ? colorPistol[i] : colorRifle[i]);
            instances.push_back(makeColoredInstance(transform * translation({0.0f, 0.0f, parts[i].offset}) *
                                                        scaling(parts[i].size * size),
                                                    color, InstanceKind::Normal));
        }
    }

    // --- Dropped empty magazines ---------------------------------------------------------
    static float colorMag[3], colorMagBase[3];
    static bool magColorsReady = false;
    if (!magColorsReady) {
        linearFrom(0x1C1D1F, colorMag);
        linearFrom(0x2E3033, colorMagBase);
        magColorsReady = true;
    }
    for (const DroppedMag& m : magazines_) {
        const float age = static_cast<float>(time - m.start);
        if (age < 0.0f) continue;
        Vec3 p;
        float tilt = m.tiltSpeed * age, size = 1.0f;
        if (!m.landed || age < m.tLand) {
            if (!m.landed && age > 3.0f) continue;
            p = m.p0 + m.v0 * age + Vec3{0.0f, -0.5f * GRAVITY * age * age, 0.0f};
        } else {
            // After impact it tips flat onto its side and comes to rest.
            const float untilRest = std::min(age, m.tRest);
            tilt = lerp(m.tiltSpeed * m.tLand, (m.tiltSpeed > 0.0f ? 0.5f : -0.5f) * PI,
                        smoothstep((untilRest - m.tLand) / std::max(m.tRest - m.tLand, 0.05f)));
            if (age < m.tRest) {
                const float s = age - m.tLand;
                p = m.p1 + m.v1 * s + Vec3{0.0f, -0.5f * GRAVITY * s * s, 0.0f};
            } else {
                p = m.p2;
                const float resting = age - m.tRest;
                if (resting > MAG_LIFETIME) size = 1.0f - (resting - MAG_LIFETIME) / 0.5f;
                if (size <= 0.0f) continue;
            }
        }
        // Lying down, the long side (y) is horizontal; tilted around the transverse axis (z).
        const Mat4 transform = translation(p) * rotationY(m.yaw) * rotationZ(tilt);
        const Vec3 shape = m.type == 2   ? Vec3{0.022f, 0.100f, 0.034f}
                           : m.type == 1 ? Vec3{0.024f, 0.150f, 0.040f}
                           : m.type == 3 ? Vec3{0.030f, 0.080f, 0.086f} // Sniper box mag: short, wide 5-round mag
                           : m.type == 4 ? Vec3{0.084f, 0.116f, 0.100f} // M249 belt box
                                         : Vec3{0.028f, 0.180f, 0.058f};
        instances.push_back(makeColoredInstance(transform * scaling(shape * size), colorMag, InstanceKind::Normal));
        instances.push_back(makeColoredInstance(transform * translation({0.0f, -0.5f * shape.y, 0.0f}) *
                                                    scaling(Vec3{shape.x * 1.15f, 0.010f, shape.z * 1.1f} * size),
                                                colorMagBase, InstanceKind::Normal));
    }

    // --- Sniper supersonic tracers (0.18 s, bright core + lingering condensation trail) --
    if (!sniperTracers_.empty()) {
        static float colorCore[3], colorTrail[3];
        static bool tracerColorsReady = false;
        if (!tracerColorsReady) {
            linearFrom(0xFFF9E4, colorCore);
            linearFrom(0xFFD688, colorTrail);
            tracerColorsReady = true;
        }
        for (const SniperTracer& sp : sniperTracers_) {
            const float age = static_cast<float>(time - sp.start);
            if (age < 0.0f || age > sp.duration) continue;
            const Vec3 d = sp.to - sp.from;
            const float len = length(d);
            if (len < 1.2f) continue;
            const Vec3 dir = d * (1.0f / len);
            const float u = age / sp.duration;
            const float fade = (1.0f - u) * (1.0f - 0.35f * u);
            // Fast bright supersonic core in the first ~0.11 s
            if (age < 0.11f) {
                const float start = std::clamp(age * 720.0f + 1.8f, 0.0f, len);
                const float end = std::clamp(start + 44.0f, 0.0f, len);
                if (end - start > 0.4f) {
                    const float thickness = 0.024f * (1.0f - age / 0.11f * 0.45f);
                    const Vec3 mid = sp.from + dir * (0.5f * (start + end));
                    instances.push_back(makeColoredInstance(alongDir(mid, dir, thickness, end - start),
                                                            colorCore, InstanceKind::Emissive));
                }
            }
            // Fine supersonic trail fading out over the full 0.18 s along the flight path
            const float trailStart = std::min(2.2f, len * 0.25f);
            const float trailLen = len - trailStart;
            if (trailLen > 0.5f && fade > 0.04f) {
                const float thickness = 0.011f * fade;
                const Vec3 mid = sp.from + dir * (trailStart + 0.5f * trailLen);
                instances.push_back(makeColoredInstance(alongDir(mid, dir, thickness, trailLen),
                                                        colorTrail, InstanceKind::Emissive));
            }
        }
    }

    // --- Crossbow colored bolt trails (fade smoothly along the curved flight arc) ---
    for (const BoltTrailSegment& seg : boltTrails_) {
        const float age = static_cast<float>(time - seg.start);
        if (age < 0.0f || age > seg.duration) continue;
        const Vec3 d = seg.to - seg.from;
        const float len = length(d);
        if (len < 0.04f) continue;
        const Vec3 dir = d * (1.0f / len);
        const float u = age / seg.duration;
        const float fade = (1.0f - u) * (1.0f - 0.30f * u);
        if (fade <= 0.03f) continue;
        const Vec3 mid = seg.from + dir * (0.5f * len);
        instances.push_back(
            makeColoredInstance(alongDir(mid, dir, 0.024f * fade, len), seg.trailColor, InstanceKind::Emissive));
        if (fade > 0.15f) {
            instances.push_back(
                makeColoredInstance(alongDir(mid, dir, 0.011f * fade, len), seg.coreColor, InstanceKind::Emissive));
        }
    }
}

} // namespace milly
