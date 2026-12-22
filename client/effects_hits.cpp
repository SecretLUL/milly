// Effects: impacts on surfaces and enemies (bullet holes, particles, blood) plus casings and empty magazines.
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

namespace milly {

using namespace effects_internal;

namespace {

// Basis on a surface: z points out of the surface, x and y lie in it.
Mat4 surfaceBasis(Vec3 pos, Vec3 normal) {
    const Vec3 z = normalized(normal);
    const Vec3 x = normalized(cross(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z));
    const Vec3 y = cross(z, x);
    Mat4 m;
    m.m[0] = x.x, m.m[1] = x.y, m.m[2] = x.z;
    m.m[4] = y.x, m.m[5] = y.y, m.m[6] = y.z;
    m.m[8] = z.x, m.m[9] = z.y, m.m[10] = z.z;
    m.m[12] = pos.x, m.m[13] = pos.y, m.m[14] = pos.z;
    return m;
}

// Normal of the box face closest to point p (for exit holes).
Vec3 nearestFaceNormal(const Block& b, Vec3 p) {
    Vec3 axis[3];
    blockAxes(b, axis);
    const float half[3] = {0.5f * b.size.x, 0.5f * b.size.y, 0.5f * b.size.z};
    int best = 0;
    float bestRatio = -1.0f;
    float sign = 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float w = dot(p - b.center, axis[i]) / std::max(half[i], 1.0e-4f);
        if (std::fabs(w) > bestRatio) {
            bestRatio = std::fabs(w);
            best = i;
            sign = w < 0.0f ? -1.0f : 1.0f;
        }
    }
    return axis[best] * sign;
}

float casingRadius(int type) {
    if (type == 3) return 0.0065f; // sniper bolt-action
    return type == 2 ? 0.0105f : 0.0049f;
}

} // namespace

SurfaceKind surfaceOf(BlockKind kind) {
    switch (kind) {
    case BlockKind::Metal:
    case BlockKind::Railing: return SurfaceKind::Metal;
    case BlockKind::Crate: return SurfaceKind::Wood;
    case BlockKind::Target:
    case BlockKind::TargetWall: return SurfaceKind::Target;
    case BlockKind::Floor:
    case BlockKind::Wall:
    case BlockKind::Ramp:
    case BlockKind::ClimbWall:
    case BlockKind::Marker: return SurfaceKind::Concrete;
    }
    return SurfaceKind::Concrete;
}

void Effects::spawnBloodDecal(const Mat4& basis, float width, float length, float rotation, float growTime, bool star,
                              double start) {
    BloodDecal f;
    f.start = start;
    f.basis = basis;
    f.width = width;
    f.length = length;
    f.rotation = rotation;
    f.height = randRange(0.0016f, 0.0042f);
    f.growTime = growTime;
    f.star = star;
    bloodDecals_.push_back(f);
}

void Effects::spawnEnemyHit(const World& world, Vec3 pos, Vec3 dir, float strength, int kind, int blood, double time) {
    const bool armor = (kind & 1) != 0, dummy = (kind & 4) != 0;
    const bool head = (kind & 2) != 0, kill = (kind & 8) != 0;
    const bool cloud = blood >= 1;
    const Vec3 flight = length(dir) > 1.0e-4f ? normalized(dir) : Vec3{0.0f, 0.0f, 1.0f};
    const float amount = std::clamp(strength, 0.3f, 1.0f);
    auto count = [&](float base) { return std::max(1, static_cast<int>(std::lround(base * (0.6f + 0.6f * amount)))); };
    auto spawn = [&](float duration) -> Particle& {
        Particle& t = particles_.emplace_back();
        t.start = time;
        t.duration = duration;
        t.pos = pos;
        return t;
    };

    if (armor) {
        // Sparks: brief flash and bright streaks bouncing back toward the shooter.
        Particle& flash = spawn(0.05f);
        flash.gravity = 0.0f;
        flash.shape = {0.06f, 0.06f, 0.06f};
        flash.kind = InstanceKind::Emissive;
        flash.style = 3;
        linearFrom(0xFFF2CC, flash.color);
        for (int i = 0; i < count(7.0f); ++i) {
            Particle& t = spawn(randRange(0.10f, 0.26f));
            t.vel = normalized(-flight * 0.8f + randDir() * 0.75f) * randRange(3.0f, 7.0f);
            t.drag = 1.4f;
            t.gravity = GRAVITY;
            t.shape = {0.0055f, 0.0055f, 0.03f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFE7A6 : 0xFFB24E, t.color);
        }
        // A lethal hit through armor still bleeds (only on "High" blood setting).
        if (!(kill && blood >= 2 && !dummy)) return;
    }
    if (dummy) {
        // Training dummy: a puff of dust and a few bright fabric scraps.
        for (int i = 0; i < count(3.0f); ++i) {
            Particle& t = spawn(randRange(0.35f, 0.6f));
            t.vel = normalized(-flight * 0.5f + randDir() * 0.7f) * randRange(0.5f, 1.4f);
            t.drag = 4.5f;
            t.gravity = -0.3f;
            const float g = randRange(0.04f, 0.07f);
            t.shape = {g, g, g};
            t.style = 1;
            t.spin = randRange(0.0f, 6.0f);
            t.spinSpeed = randRange(-2.5f, 2.5f);
            linearFrom(0xD8CDB4, t.color);
        }
        for (int i = 0; i < count(4.0f); ++i) {
            Particle& t = spawn(randRange(0.35f, 0.6f));
            t.vel = normalized(flight * 0.6f + randDir() * 0.8f) * randRange(1.0f, 2.5f);
            t.drag = 2.5f;
            t.gravity = 3.0f;
            t.shape = {randRange(0.015f, 0.03f), 0.004f, randRange(0.015f, 0.03f)};
            t.spin = randRange(0.0f, 6.0f);
            t.spinSpeed = randRange(-9.0f, 9.0f);
            linearFrom(rand01() < 0.5f ? 0xE07A2E : 0xC9B99A, t.color);
        }
        return;
    }
    if (!cloud) return; // disabled in settings
    // Red cloud of small angular particles: some spray forward, some back.
    // Grows briefly and disappears after a quarter second; nothing stays on floor or wall.
    static const unsigned int RED[3] = {0x9E1A1A, 0x7A1010, 0xB82424};
    for (int i = 0; i < count(7.0f); ++i) {
        Particle& t = spawn(randRange(0.14f, 0.26f));
        const Vec3 base = rand01() < 0.6f ? flight : -flight * 0.7f;
        t.vel = normalized(base + randDir() * 0.7f) * randRange(0.8f, 2.4f) * (0.7f + 0.5f * amount);
        t.drag = 7.0f;
        t.gravity = 1.5f;
        const float g = randRange(0.025f, 0.05f) * (0.8f + 0.4f * amount);
        t.shape = {g, g, g};
        t.style = 1;
        t.spin = randRange(0.0f, 6.0f);
        t.spinSpeed = randRange(-4.0f, 4.0f);
        linearFrom(RED[static_cast<int>(rand01() * 2.999f)], t.color);
    }
    if (blood < 2) return;

    // ----- High blood setting: droplets, kill burst, floor and wall decals --------------------------------
    const std::vector<Block>& blocks = world.blocks();
    float floorYVal = 0.0f;
    const bool hasFloor = floorBelow(blocks, pos + Vec3{0.0f, 0.2f, 0.0f}, &floorYVal) && pos.y - floorYVal < 3.0f;
    Vec3 flat{flight.x, 0.0f, flight.z};
    flat = length(flat) > 0.15f ? normalized(flat) : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 perp{flat.z, 0.0f, -flat.x};

    // Droplets: continue in shot direction, fall, and rest briefly on the floor.
    auto droplets = [&](int n, float minSpeed, float maxSpeed, float spread, float up, float minSize, float maxSize) {
        for (int i = 0; i < n; ++i) {
            Particle& t = spawn(randRange(0.45f, 0.95f));
            t.vel = normalized(flight + randDir() * spread) * randRange(minSpeed, maxSpeed) +
                    Vec3{0.0f, randRange(0.0f, up), 0.0f};
            t.drag = 0.9f;
            t.gravity = GRAVITY;
            if (hasFloor) t.floorY = floorYVal + 0.012f;
            const float g = randRange(minSize, maxSize);
            t.shape = {g, g, 1.5f * g};
            t.spin = randRange(0.0f, 6.0f);
            t.spinSpeed = randRange(-7.0f, 7.0f);
            linearFrom(RED[static_cast<int>(rand01() * 2.999f)], t.color);
        }
    };
    if (kill) {
        droplets(count(22.0f), 2.2f, 6.5f, 0.55f, 1.8f, 0.026f, 0.055f);
        // Brief red burst: larger particles that fade quickly.
        for (int i = 0; i < count(10.0f); ++i) {
            Particle& t = spawn(randRange(0.30f, 0.50f));
            t.vel = normalized(flight + randDir() * 0.6f) * randRange(1.2f, 4.2f);
            t.drag = 5.0f;
            t.gravity = 2.5f;
            const float g = randRange(0.08f, 0.15f);
            t.shape = {g, g, g};
            t.style = 1;
            t.spin = randRange(0.0f, 6.0f);
            t.spinSpeed = randRange(-4.0f, 4.0f);
            linearFrom(RED[static_cast<int>(rand01() * 2.999f)], t.color);
        }
        // Headshot kill: additional upward and backward spray.
        if (head) {
            for (int i = 0; i < count(10.0f); ++i) {
                Particle& t = spawn(randRange(0.5f, 0.95f));
                t.vel = normalized(flight * 0.5f + Vec3{0.0f, 1.0f, 0.0f} + randDir() * 0.55f) * randRange(2.0f, 4.6f);
                t.drag = 0.9f;
                t.gravity = GRAVITY;
                if (hasFloor) t.floorY = floorYVal + 0.012f;
                const float g = randRange(0.024f, 0.050f);
                t.shape = {g, g, 1.5f * g};
                t.spin = randRange(0.0f, 6.0f);
                t.spinSpeed = randRange(-7.0f, 7.0f);
                linearFrom(RED[static_cast<int>(rand01() * 2.999f)], t.color);
            }
        }
    } else {
        droplets(count(6.0f), 1.4f, 4.0f, 0.45f, 1.0f, 0.016f, 0.030f);
    }

    // Floor decals: on kill, a large pool where the body falls plus splatters in shot direction.
    auto floorDecal = [&](Vec3 p, float width, float len, float rot, float grow, bool star, float delay) {
        float h = 0.0f;
        if (!floorBelow(blocks, {p.x, pos.y + 0.2f, p.z}, &h) || pos.y - h > 3.0f) return;
        // On a ramp, the decal lies tilted on the top face of the box below.
        Vec3 n{0.0f, 1.0f, 0.0f};
        if (const Block* below = blockAt(blocks, {p.x, h - 0.01f, p.z})) {
            const Vec3 face = nearestFaceNormal(*below, {p.x, h, p.z});
            if (face.y > 0.5f) n = face;
        }
        spawnBloodDecal(surfaceBasis({p.x, h, p.z}, n), width, len, rot, grow, star, time + static_cast<double>(delay));
    };
    const float alongShot = std::atan2(-flat.z, flat.x); // aligns the long side of a decal with the shot direction
    if (kill) {
        const float large = randRange(0.34f, 0.50f);
        floorDecal(pos + flat * randRange(0.5f, 0.9f), large, large * randRange(0.8f, 1.15f), randRange(0.0f, 3.0f), 0.9f, true,
                   0.25f);
        const int splatters = 4 + static_cast<int>(rand01() * 3.999f);
        for (int i = 0; i < splatters; ++i) {
            const float dist = randRange(0.6f, 2.8f);
            const float w = randRange(0.05f, 0.13f);
            floorDecal(pos + flat * dist + perp * (randRange(-0.3f, 0.3f) * dist), w, w * randRange(1.4f, 2.6f),
                       alongShot + randRange(-0.25f, 0.25f), 0.06f, rand01() < 0.5f, 0.22f + 0.07f * dist);
        }
    } else if (rand01() < 0.45f) {
        const float w = randRange(0.035f, 0.07f);
        floorDecal(pos + flat * randRange(0.3f, 1.1f) + perp * randRange(-0.25f, 0.25f), w, w * randRange(1.0f, 1.8f),
                   alongShot, 0.05f, false, 0.4f);
    }

    // Splatter on the wall (or floor) behind the target: nearest surface in shot direction.
    const float range = kill ? 3.6f : 1.8f;
    float nearest = range;
    const Block* wall = nullptr;
    for (const Block& b : blocks) {
        const Vec3 d = b.center - pos;
        const float radius = 0.5f * length(b.size) + range;
        if (dot(d, d) > radius * radius) continue;
        const float dist = rayHitsBox(pos, flight, b.modelMatrix());
        if (dist >= 0.05f && dist < nearest) {
            nearest = dist;
            wall = &b;
        }
    }
    if (wall) {
        const Vec3 hit = pos + flight * nearest;
        const Vec3 n = nearestFaceNormal(*wall, hit);
        const Mat4 basis = surfaceBasis(hit, n);
        const Vec3 bx{basis.m[0], basis.m[1], basis.m[2]}, by{basis.m[4], basis.m[5], basis.m[6]};
        const bool vertical = std::fabs(n.y) < 0.6f; // a wall: blood drips downward
        const float nearFactor = 1.0f - nearest / range;
        const double at = time + static_cast<double>(0.05f * nearest);
        auto onWall = [&](float spread, float wMin, float wMax, bool star) {
            const float w = randRange(wMin, wMax);
            const bool drips = vertical && rand01() < 0.45f;
            const float len = w * (drips ? randRange(1.8f, 3.2f) : randRange(0.8f, 1.3f));
            Vec3 p = hit + bx * randRange(-spread, spread) + by * randRange(-spread, spread);
            if (drips) p = p - Vec3{0.0f, 0.3f * len, 0.0f};
            spawnBloodDecal(surfaceBasis(p, n), w, len, drips ? 0.0f : randRange(0.0f, 3.0f), 0.07f, star && !drips, at);
        };
        if (kill) {
            onWall(0.06f, 0.16f + 0.14f * nearFactor, 0.22f + 0.18f * nearFactor, true);
            const int smallCount = 3 + static_cast<int>(std::lround(5.0f * nearFactor));
            for (int i = 0; i < smallCount; ++i) onWall(0.22f + 0.12f * nearest, 0.04f, 0.12f, rand01() < 0.4f);
        } else {
            onWall(0.08f + 0.08f * nearest, 0.03f, 0.075f, false);
            if (rand01() < nearFactor) onWall(0.10f + 0.08f * nearest, 0.025f, 0.05f, false);
        }
    }
    // A few droplets that fly backward and shrink before hitting anything.
    for (int i = 0; i < count(3.0f); ++i) {
        Particle& t = spawn(randRange(0.16f, 0.24f));
        t.vel = normalized(flight + randDir() * 0.5f) * randRange(2.5f, 4.5f);
        t.drag = 2.0f;
        t.gravity = GRAVITY;
        const float g = randRange(0.010f, 0.018f);
        t.shape = {g, g, g};
        t.spin = randRange(0.0f, 6.0f);
        t.spinSpeed = randRange(-8.0f, 8.0f);
        linearFrom(0x6E0C0C, t.color);
    }
}

void Effects::spawnMagazine(const World& world, int weaponClass, const Settings& settings, float aspectRatio,
                            double time, bool leftHand) {
    EjectionPoint ep;
    if (!magazinePoint(world, world.state().game, settings, aspectRatio, &ep, leftHand)) return;
    const WeaponClass k = static_cast<WeaponClass>(weaponClass);
    DroppedMag m;
    m.start = time;
    m.type = isPistol(k)                                                           ? 2
             : (actsLike(k, WeaponClass::Smg) || actsLike(k, WeaponClass::P90) || actsLike(k, WeaponClass::Vector)) ? 1
             : (actsLike(k, WeaponClass::Sniper) || actsLike(k, WeaponClass::BarrettM82))          ? 3
             : (actsLike(k, WeaponClass::Lmg) || actsLike(k, WeaponClass::PkpPecheneg) || actsLike(k, WeaponClass::Mg4)) ? 4
                                                                                   : 0;
    m.p0 = ep.pos;
    // Falls downward, slightly outward per hand, inheriting player velocity.
    const float sideSign = leftHand ? -1.0f : 1.0f;
    m.v0 = ep.up * randRange(-0.6f, -0.2f) + ep.right * (randRange(-0.15f, 0.25f) * sideSign) +
           ep.forward * randRange(0.0f, 0.3f) + world.state().game.player.vel;
    m.yaw = std::atan2(ep.forward.x, ep.forward.z) + randRange(-0.4f, 0.4f);
    m.tiltSpeed = randRange(4.0f, 7.0f) * (rand01() < 0.5f ? -1.0f : 1.0f);
    const float r = m.type == 2 ? 0.012f : 0.015f; // half thickness: how high the center rests above the floor
    float floorYVal = 0.0f;
    m.landed = floorBelow(world.blocks(), m.p0 + Vec3{0.0f, 0.05f, 0.0f}, &floorYVal);
    if (m.landed) {
        const float height = std::max(m.p0.y - (floorYVal + r), 0.0f);
        const float t1 = (m.v0.y + std::sqrt(m.v0.y * m.v0.y + 2.0f * GRAVITY * height)) / GRAVITY;
        m.tLand = std::max(t1, 0.02f);
        m.p1 = {m.p0.x + m.v0.x * m.tLand, floorYVal + r, m.p0.z + m.v0.z * m.tLand};
        const float impact = std::fabs(m.v0.y - GRAVITY * m.tLand);
        m.v1 = {m.v0.x * 0.3f, impact * 0.18f, m.v0.z * 0.3f};
        const float d = 2.0f * m.v1.y / GRAVITY;
        m.tRest = m.tLand + d;
        m.p2 = {m.p1.x + m.v1.x * d, floorYVal + r, m.p1.z + m.v1.z * d};
    }
    magazines_.push_back(m);
}

void Effects::spawnImpact(const World& world, Vec3 pos, Vec3 normal, Vec3 dir, float strength, bool exitHole,
                          double time) {
    const std::vector<Block>& blocks = world.blocks();
    const bool hasDir = length(dir) > 0.5f;
    const Vec3 flight = hasDir ? normalized(dir) : Vec3{0.0f, 0.0f, 1.0f};

    // Which surface was hit?
    const Block* block = nullptr;
    Vec3 n = normal;
    bool hasHole = true;
    if (exitHole) {
        block = blockAt(blocks, pos - flight * 0.01f);
        n = block ? nearestFaceNormal(*block, pos) : flight;
    } else if (length(normal) > 0.5f) {
        block = blockAt(blocks, pos - normal * 0.01f);
    } else {
        // Not a map surface (e.g. a barrel): sparks only, no hole.
        n = flight * -1.0f;
        hasHole = false;
    }
    n = normalized(n);
    SurfaceKind surface = block ? surfaceOf(block->kind) : (hasHole ? SurfaceKind::Concrete : SurfaceKind::Metal);
    const unsigned int color = block ? block->color : 0x707070u;
    if (surface == SurfaceKind::Target) hasHole = false; // targets have their own marks from the core simulation

    // --- Bullet hole ---------------------------------------------------------------------
    if (hasHole) {
        BulletHole hole;
        hole.start = time;
        hole.basis = surfaceBasis(pos, n);
        hole.rotation = randRange(0.0f, 0.5f * PI);
        unsigned int ring = darken(color, 0.55f), center = 0x161616;
        switch (surface) {
        case SurfaceKind::Metal:
            hole.size = 0.034f;
            hole.core = 0.45f;
            ring = 0xA7ABB0; // bare scratched metal
            center = 0x1C1D1F;
            break;
        case SurfaceKind::Wood:
            hole.size = 0.040f;
            hole.core = 0.45f;
            ring = blendColor(color, 0xD9BC8C, 0.55f); // fresh, light wood
            center = 0x24180F;
            break;
        default:
            hole.size = 0.052f;
            hole.core = 0.40f;
            break;
        }
        if (exitHole) hole.size *= 1.3f; // exit hole is more ragged
        hole.size *= randRange(0.85f, 1.15f);
        linearFrom(ring, hole.ring);
        linearFrom(center, hole.center);
        holes_.push_back(hole);
    }

    // --- Particles -----------------------------------------------------------------------
    // Spray direction: out of the surface, slightly angled toward reflection on entry.
    const Vec3 bounce = normalized(flight - n * (2.0f * dot(flight, n)));
    const Vec3 spray = exitHole ? flight : normalized(n * 0.75f + bounce * 0.25f);
    const float amount = std::clamp(strength, 0.3f, 1.5f);
    auto count = [&](float base) { return std::max(1, static_cast<int>(std::lround(base * amount))); };

    float floorYVal = -1.0e6f;
    if (surface != SurfaceKind::Metal) {
        float h = 0.0f;
        if (floorBelow(blocks, pos + n * 0.05f, &h)) floorYVal = h + 0.01f;
    }

    auto spawn = [&](float duration) -> Particle& {
        Particle& t = particles_.emplace_back();
        t.start = time;
        t.duration = duration;
        t.pos = pos + n * 0.02f;
        t.floorY = floorYVal;
        return t;
    };

    if (surface == SurfaceKind::Metal) {
        // Sparks: bright streaks that bounce and fall, plus a brief flash.
        Particle& flash = spawn(0.05f);
        flash.vel = {};
        flash.gravity = 0.0f;
        flash.shape = {0.05f, 0.05f, 0.05f};
        flash.kind = InstanceKind::Emissive;
        flash.style = 3;
        linearFrom(0xFFF2CC, flash.color);
        for (int i = 0; i < count(9.0f); ++i) {
            Particle& t = spawn(randRange(0.12f, 0.34f));
            const Vec3 r = randDir();
            const float speed = randRange(3.0f, 7.5f);
            t.vel = normalized(spray + r * 0.65f) * speed;
            t.drag = 1.2f;
            t.gravity = GRAVITY;
            t.shape = {0.0055f, 0.0055f, 0.03f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFE7A6 : 0xFFB24E, t.color);
        }
        for (int i = 0; i < count(1.0f); ++i) {
            Particle& t = spawn(randRange(0.3f, 0.5f));
            t.vel = normalized(spray + randDir() * 0.5f) * randRange(0.5f, 1.2f);
            t.drag = 4.0f;
            t.gravity = -0.2f;
            const float g = randRange(0.025f, 0.04f);
            t.shape = {g, g, g};
            t.style = 1;
            t.spin = randRange(0.0f, 6.0f);
            t.spinSpeed = randRange(-2.0f, 2.0f);
            linearFrom(0x6A6C6E, t.color);
        }
        if (!exitHole) {
            const float delay = static_cast<float>(time - (static_cast<double>(world.state().tick) - 1.0) * TICK_DURATION);
            EffectSound snd;
            snd.sound = SoundId::ImpactMetal;
            snd.pos = pos;
            snd.volume = 0.78f * amount;
            snd.pitch = 0.90f + 0.22f * soundRand01();
            snd.delay = delay;
            sounds_.push_back(snd);
            // Ricochet at shallow grazing angle on metal (~32%).
            const float angle = std::fabs(dot(normalized(dir), normalized(normal)));
            if (angle < 0.74f && soundRand01() < 0.32f) {
                EffectSound ric;
                ric.sound = SoundId::Ricochet;
                ric.pos = pos;
                ric.volume = 0.65f * amount;
                ric.pitch = 0.92f + 0.18f * soundRand01();
                ric.delay = delay + 0.015f;
                sounds_.push_back(ric);
            }
        }
        return;
    }

    // Impact sound matching material (wood vs. concrete/target).
    if (!exitHole) {
        EffectSound snd;
        snd.sound = surface == SurfaceKind::Wood ? SoundId::ImpactWood : SoundId::Impact;
        snd.pos = pos;
        snd.volume = amount;
        snd.pitch = 0.90f + 0.20f * soundRand01();
        snd.delay = static_cast<float>(time - (static_cast<double>(world.state().tick) - 1.0) * TICK_DURATION);
        sounds_.push_back(snd);
    }

    // Concrete, wood, and targets: dust cloud...
    const unsigned int dustColor =
        surface == SurfaceKind::Wood ? blendColor(color, 0xC9B28C, 0.6f) : blendColor(color, 0xD6D2C8, 0.6f);
    for (int i = 0; i < count(surface == SurfaceKind::Target ? 2.0f : 4.0f); ++i) {
        Particle& t = spawn(randRange(0.55f, 0.95f));
        t.vel = normalized(spray + randDir() * 0.6f) * randRange(0.6f, 1.9f);
        t.drag = 4.5f;
        t.gravity = -0.35f; // rises slowly
        const float g = randRange(0.045f, 0.085f);
        t.shape = {g, g, g};
        t.style = 1;
        t.spin = randRange(0.0f, 6.0f);
        t.spinSpeed = randRange(-2.5f, 2.5f);
        linearFrom(blendColor(dustColor, 0xFFFFFF, randRange(0.0f, 0.15f)), t.color);
    }
    // ...and chunks (concrete) or splinters (wood) flying out and falling.
    const bool wood = surface == SurfaceKind::Wood;
    for (int i = 0; i < count(wood ? 6.0f : (surface == SurfaceKind::Target ? 3.0f : 5.0f)); ++i) {
        Particle& t = spawn(randRange(0.5f, 0.85f));
        t.vel = normalized(spray + randDir() * 0.75f) * randRange(1.2f, 3.0f);
        t.drag = 1.2f;
        t.gravity = GRAVITY;
        if (wood) {
            t.shape = {0.006f, 0.006f, randRange(0.035f, 0.07f)};
            linearFrom(blendColor(color, 0xE2C796, randRange(0.4f, 0.7f)), t.color);
        } else {
            const float g = randRange(0.012f, 0.026f);
            t.shape = {g, 0.8f * g, 1.1f * g};
            linearFrom(surface == SurfaceKind::Target ? blendColor(color, 0xFFFFFF, 0.4f) : darken(color, randRange(0.6f, 0.85f)),
                          t.color);
        }
        t.spin = randRange(0.0f, 6.0f);
        t.spinSpeed = randRange(-18.0f, 18.0f);
    }
}

void Effects::spawnCasing(const World& world, int weaponClass, const Settings& settings, float aspectRatio,
                          double time, bool leftHand) {
    EjectionPoint ep;
    if (!hasGameRules(world.scene()) ||
        !ejectionPoint(world, world.state().game, settings, aspectRatio, &ep, leftHand)) {
        return;
    }
    const WeaponClass k = static_cast<WeaponClass>(weaponClass);

    Casing h;
    h.start = time;
    h.type = (actsLike(k, WeaponClass::Shotgun) || actsLike(k, WeaponClass::Aa12) || actsLike(k, WeaponClass::Browning725)) ? 2
             : (actsLike(k, WeaponClass::Sniper) || actsLike(k, WeaponClass::Kar98k) || actsLike(k, WeaponClass::BarrettM82)) ? 3
             : (actsLike(k, WeaponClass::AssaultRifle) || actsLike(k, WeaponClass::Lmg) || actsLike(k, WeaponClass::Dmr) ||
                actsLike(k, WeaponClass::AssaultRifleSilenced) || actsLike(k, WeaponClass::Deagle) || actsLike(k, WeaponClass::ScarH) ||
                actsLike(k, WeaponClass::Mk14Ebr) || actsLike(k, WeaponClass::FnFal) || actsLike(k, WeaponClass::PkpPecheneg) ||
                actsLike(k, WeaponClass::Mg4))
                 ? 0
                 : 1;
    // Ejection direction: mostly outward (right for right hand, left for left hand), only slightly up
    // (so the casing doesn't rise right in front of the eye and block the target), plus player velocity.
    float right = randRange(2.6f, 3.4f), up = randRange(0.45f, 0.85f), forward = randRange(-0.35f, 0.05f);
    if (isPistol(k)) {
        right = randRange(2.0f, 2.8f), up = randRange(0.8f, 1.3f), forward = randRange(-0.3f, 0.0f);
    } else if (actsLike(k, WeaponClass::Smg) || actsLike(k, WeaponClass::P90) || actsLike(k, WeaponClass::Vector)) {
        right = randRange(2.4f, 3.2f), up = randRange(0.4f, 0.8f), forward = randRange(-0.15f, 0.2f);
    } else if (actsLike(k, WeaponClass::Shotgun) || actsLike(k, WeaponClass::Aa12) || actsLike(k, WeaponClass::Browning725)) {
        right = randRange(1.6f, 2.2f), up = randRange(0.5f, 0.9f), forward = randRange(-0.2f, 0.1f);
    } else if (actsLike(k, WeaponClass::Sniper) || actsLike(k, WeaponClass::Kar98k) || actsLike(k, WeaponClass::BarrettM82)) {
        right = randRange(1.5f, 2.1f), up = randRange(0.7f, 1.1f), forward = randRange(-0.30f, -0.05f); // heavy sniper casing
    }
    if (actsLike(k, WeaponClass::Revolver)) {
        // Pushed out of the open cylinder all at once: the cases just tumble down toward the shooter.
        right = randRange(-0.45f, 0.15f), up = randRange(-0.35f, 0.25f), forward = randRange(-0.55f, -0.20f);
        ep.pos = ep.pos + ep.right * randRange(-0.014f, 0.014f) + ep.up * randRange(-0.014f, 0.014f);
    }
    const float sideSign = leftHand && !actsLike(k, WeaponClass::Revolver) ? -1.0f : 1.0f;
    const Vec3 v0 = ep.right * (right * sideSign) + ep.up * up + ep.forward * forward + world.state().game.player.vel;
    const Vec3 p0 = ep.pos;
    h.yaw = std::atan2(ep.forward.x, ep.forward.z) + randRange(-0.3f, 0.3f);
    h.yawSpeed = randRange(-9.0f, 9.0f);
    h.rollSpeed = (rand01() < 0.5f ? -1.0f : 1.0f) * randRange(16.0f, 30.0f);
    h.pitch = (h.type == 2 ? 1.15f : (h.type == 1 ? 3.0f : (h.type == 3 ? 2.1f : 2.6f))) * randRange(0.93f, 1.07f);
    h.p[0] = p0;
    h.v[0] = v0;

    // Where does it land? First check floor under ejection point, then under landing spot.
    const float r = casingRadius(h.type);
    auto landTime = [&](float floorYVal) {
        const float height = std::max(p0.y - (floorYVal + r), 0.0f);
        return (v0.y + std::sqrt(v0.y * v0.y + 2.0f * GRAVITY * height)) / GRAVITY;
    };
    float floorYVal = 0.0f;
    const std::vector<Block>& blocks = world.blocks();
    h.landed = floorBelow(blocks, p0 + Vec3{0.0f, 0.05f, 0.0f}, &floorYVal);
    if (h.landed) {
        float t1 = landTime(floorYVal);
        float floor2 = 0.0f;
        const Vec3 landPos{p0.x + v0.x * t1, p0.y + 0.05f, p0.z + v0.z * t1};
        if (floorBelow(blocks, landPos, &floor2) && std::fabs(floor2 - floorYVal) > 0.01f) {
            floorYVal = floor2;
            t1 = landTime(floorYVal);
        }
        // Flight, two bounces, then resting.
        h.t[1] = std::max(t1, 0.02f);
        h.p[1] = {p0.x + v0.x * h.t[1], floorYVal + r, p0.z + v0.z * h.t[1]};
        const float impact = std::fabs(v0.y - GRAVITY * h.t[1]);
        h.v[1] = {v0.x * 0.45f, impact * randRange(0.28f, 0.4f), v0.z * 0.45f};
        const float d1 = 2.0f * h.v[1].y / GRAVITY;
        h.t[2] = h.t[1] + d1;
        h.p[2] = {h.p[1].x + h.v[1].x * d1, floorYVal + r, h.p[1].z + h.v[1].z * d1};
        h.v[2] = {h.v[1].x * 0.5f, h.v[1].y * 0.3f, h.v[1].z * 0.5f};
        const float d2 = 2.0f * h.v[2].y / GRAVITY;
        h.t[3] = h.t[2] + d2;
        h.p[3] = {h.p[2].x + h.v[2].x * d2, floorYVal + r, h.p[2].z + h.v[2].z * d2};
    }
    casings_.push_back(h);
}

} // namespace milly
