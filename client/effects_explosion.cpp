// Effects: explosions, fire, and smoke (including Molotov, RPG launch, fire fields, rockets, and burning enemies).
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

// ---------------------------------------------------------------------------------------------
// Explosions, fire, smoke
// ---------------------------------------------------------------------------------------------

Effects::Plume& Effects::newFire(double time) {
    Plume& s = fire_.emplace_back();
    s.start = time;
    s.seed = randRange(0.0f, 100.0f);
    return s;
}

Effects::Plume& Effects::newSmoke(double time) {
    Plume& s = smoke_.emplace_back();
    s.start = time;
    s.seed = randRange(0.0f, 100.0f);
    return s;
}

void Effects::spawnExplosion(const World& world, Vec3 pos, float radius, int source, double time) {
    const float r = std::clamp(radius, 2.0f, 12.0f);
    const float s = r / 7.0f; // scale relative to frag grenade (7 m)
    const bool barrel = source == EXPLOSION_BARREL || source == EXPLOSION_PYRO_TANK;
    const bool drone = source == EXPLOSION_DRONE;
    const bool fortress = source == EXPLOSION_FORTRESS;
    const std::vector<Block>& blocks = world.blocks();
    float floorYVal = 0.0f;
    const bool hasFloor = floorBelow(blocks, pos + Vec3{0.0f, 0.3f, 0.0f}, &floorYVal) && pos.y - floorYVal < 1.6f;
    const float floorY = hasFloor ? floorYVal : -1.0e6f;

    // Flash: bright sphere that vanishes in just over a tenth of a second.
    {
        FlashLight fl;
        fl.start = time;
        fl.duration = fortress ? 0.56f : (barrel ? 0.50f : 0.38f);
        fl.pos = pos + Vec3{0.0f, 0.55f * s, 0.0f};
        fl.color[0] = 1.0f;
        fl.color[1] = fortress ? 0.58f : (barrel ? 0.52f : 0.60f);
        fl.color[2] = fortress ? 0.18f : 0.16f;
        fl.strength = fortress ? 8.2f : (barrel ? 7.0f : 5.2f);
        fl.radius = std::max(radius * 2.7f, fortress ? 19.0f : (barrel ? 17.0f : 13.0f));
        lights_.push_back(fl);

        Plume& b = newFire(time);
        b.duration = fortress ? 0.17f : 0.13f;
        b.pos = pos;
        b.r0 = (fortress ? 1.0f : 0.8f) * s;
        b.r1 = (fortress ? 2.2f : 1.8f) * s;
        b.growth = 4.0f;
        linearFrom(0xFFF1C8, b.color0);
        linearFrom(0xFFB860, b.color1);
        b.density = 2.0f;
        b.emissive0 = b.emissive1 = 1.0f;
        b.additive = 1.0f;
        b.noise = 0.3f;
        b.fadeIn = 0.01f;
        b.fadeOut = 0.8f;
    }
    // Fireball: multiple glowing puffs that billow outward, rise, and shift from yellow through orange to dark red.
    const int puffs = fortress ? 11 : (barrel ? 9 : 7);
    for (int i = 0; i < puffs; ++i) {
        Vec3 dir = randDir();
        if (dir.y < 0.0f) dir.y *= -0.4f;
        Plume& f = newFire(time + static_cast<double>(randRange(0.0f, 0.04f)));
        f.duration = randRange(0.45f, 0.8f);
        f.pos = pos + dir * (randRange(0.1f, 0.5f) * s);
        f.vel = dir * (randRange(2.5f, 6.0f) * s) + Vec3{0.0f, randRange(0.5f, 2.0f), 0.0f};
        f.drag = 3.5f;
        f.buoyancy = 2.5f;
        f.floorY = floorY + 0.3f * s;
        f.r0 = randRange(0.6f, 0.9f) * s;
        f.r1 = randRange(1.3f, 1.9f) * s;
        f.growth = 3.0f;
        f.shape = {1.0f, randRange(0.9f, 1.25f), 1.0f};
        linearFrom(0xFFB347, f.color0);
        linearFrom(0x6E1E0A, f.color1);
        f.colorShift = 0.55f;
        f.density = 2.6f;
        f.emissive0 = 1.0f;
        f.emissive1 = 0.6f;
        f.additive = 0.3f;
        f.noise = 0.75f;
        f.fadeIn = 0.03f;
        f.fadeOut = 0.55f;
        f.spin = randRange(0.0f, 6.28f);
        f.spinSpeed = randRange(-1.5f, 1.5f);
    }
    // Fire tongues: small flames that shoot outward fast and burn out.
    for (int i = 0; i < 6; ++i) {
        Vec3 dir = randDir();
        dir.y = std::fabs(dir.y) * 0.8f + 0.15f;
        dir = normalized(dir);
        Plume& f = newFire(time);
        f.duration = randRange(0.22f, 0.36f);
        f.pos = pos + dir * (0.3f * s);
        f.vel = dir * (randRange(9.0f, 15.0f) * s);
        f.drag = 6.0f;
        f.buoyancy = 1.0f;
        f.floorY = floorY + 0.1f;
        f.r0 = 0.30f * s;
        f.r1 = 0.10f * s;
        f.growth = 1.0f;
        linearFrom(0xFFC45A, f.color0);
        linearFrom(0xB8361A, f.color1);
        f.density = 2.2f;
        f.emissive0 = f.emissive1 = 1.0f;
        f.additive = 0.45f;
        f.noise = 0.5f;
        f.fadeIn = 0.02f;
        f.fadeOut = 0.5f;
    }
    // Smoke: dark clouds that rise after the fire, expand, and slowly dissipate.
    const int clouds = fortress ? 14 : (barrel ? 12 : 9);
    for (int i = 0; i < clouds; ++i) {
        Vec3 dir = randDir();
        dir.y = std::fabs(dir.y);
        Plume& w = newSmoke(time + static_cast<double>(randRange(0.12f, 0.35f)));
        w.duration = randRange(3.5f, 6.0f) * (barrel ? 1.3f : 1.0f);
        w.pos = pos + dir * (randRange(0.2f, 1.0f) * s) + Vec3{0.0f, 0.3f * s, 0.0f};
        w.vel = dir * (randRange(0.8f, 2.2f) * s) + Vec3{0.0f, randRange(0.6f, 1.4f), 0.0f};
        w.drag = 0.9f;
        w.buoyancy = 0.25f;
        w.floorY = floorY + 0.5f * s;
        w.r0 = randRange(0.6f, 0.9f) * s;
        w.r1 = randRange(1.6f, 2.4f) * s;
        w.growth = 1.6f;
        linearFrom(barrel ? 0x1E1C1B : 0x2E2B28, w.color0);
        linearFrom(barrel ? 0x3E3B39 : 0x5C5853, w.color1);
        w.colorShift = 0.7f;
        // Semi-transparent: enemies see through this smoke (only smoke grenades block vision),
        // so players should still be able to spot them behind it (readability over spectacle).
        w.density = barrel ? 0.9f : 0.7f;
        w.noise = 0.85f;
        w.fadeIn = 0.08f;
        w.fadeOut = 0.6f;
        w.spin = randRange(0.0f, 6.28f);
        w.spinSpeed = randRange(-0.3f, 0.3f);
    }
    // Ground dust ring: spreads outward and settles.
    if (hasFloor) {
        const Block* below = blockAt(blocks, {pos.x, floorYVal - 0.01f, pos.z});
        const unsigned int dust = blendColor(below ? below->color : 0x8A8580u, 0xCFC6B4, 0.6f);
        for (int i = 0; i < 10; ++i) {
            const float angle = 0.6283f * static_cast<float>(i) + randRange(0.0f, 0.5f);
            const Vec3 dir{std::cos(angle), 0.0f, std::sin(angle)};
            Plume& d = newSmoke(time + static_cast<double>(randRange(0.0f, 0.05f)));
            d.duration = randRange(1.3f, 2.2f);
            d.pos = Vec3{pos.x, floorYVal + 0.25f * s, pos.z} + dir * (0.5f * s);
            d.vel = dir * (randRange(6.0f, 10.0f) * s) + Vec3{0.0f, 0.5f, 0.0f};
            d.drag = 2.8f;
            d.buoyancy = 0.15f;
            d.floorY = floorYVal + 0.15f;
            d.r0 = 0.35f * s;
            d.r1 = randRange(0.9f, 1.3f) * s;
            d.shape = {1.0f, 0.6f, 1.0f};
            linearFrom(dust, d.color0);
            linearFrom(blendColor(dust, 0xFFFFFF, 0.1f), d.color1);
            d.density = 0.8f;
            d.noise = 0.8f;
            d.fadeIn = 0.05f;
            d.fadeOut = 0.7f;
            d.spin = randRange(0.0f, 6.28f);
        }
    }
    // Debris (solid chunks, heavy steel armor plates for fortress blasts, red sheet metal for barrels).
    const int debrisCount = fortress ? 20 : (barrel ? 16 : 12);
    for (int i = 0; i < debrisCount; ++i) {
        Vec3 dir = randDir();
        dir.y = std::fabs(dir.y) * 0.9f + 0.25f;
        dir = normalized(dir);
        Particle t;
        t.start = time;
        t.duration = randRange(1.2f, fortress ? 2.4f : 2.0f);
        t.pos = pos + dir * (0.2f * s);
        t.vel = dir * (randRange(6.0f, fortress ? 15.5f : 13.0f) * std::sqrt(s));
        t.drag = 0.6f;
        t.gravity = GRAVITY;
        t.floorY = hasFloor ? floorYVal + 0.03f : -1.0e6f;
        const float g = randRange(0.04f, fortress ? 0.14f : 0.10f) * s;
        if (fortress) {
            t.shape = (i % 3 == 0) ? Vec3{1.8f * g, 0.22f * g, 1.3f * g} : Vec3{1.2f * g, 0.55f * g, 0.9f * g};
            const unsigned int fCol = (i % 5 == 0) ? 0xE6B229u : ((i % 2 == 0) ? 0x3A434Eu : 0x6E7884u);
            linearFrom(fCol, t.color);
        } else {
            t.shape = barrel && i % 3 != 2 ? Vec3{1.4f * g, 0.25f * g, g} : Vec3{g, 0.7f * g, 1.2f * g};
            linearFrom(barrel ? (i % 3 != 2 ? (source == EXPLOSION_PYRO_TANK ? 0xEE4214u : 0xA82E25u) : 0x2A2725u)
                                 : (drone ? (i % 2 == 0 ? 0x263440u : 0x42D8FFu) : (rand01() < 0.5f ? 0x3A3530u : 0x56504Au)),
                          t.color);
        }
        t.spin = randRange(0.0f, 6.0f);
        t.spinSpeed = randRange(-14.0f, 14.0f);
        particles_.push_back(t);
        if (i % 2 != 0) continue;
        for (int k = 1; k <= 14; ++k) {
            const float tk = 0.03f * static_cast<float>(k);
            if (tk > 0.8f * t.duration) break;
            const Vec3 pk = particlePos(t, tk, nullptr);
            Plume& trail = newFire(time + static_cast<double>(tk));
            trail.duration = randRange(0.7f, 1.1f);
            trail.pos = pk;
            trail.vel = {0.0f, 0.3f, 0.0f};
            trail.drag = 1.0f;
            trail.buoyancy = 0.2f;
            trail.r0 = std::max(0.07f * s, 0.05f);
            trail.r1 = 0.30f * s;
            trail.growth = 1.5f;
            linearFrom(0x3A3734, trail.color0);
            linearFrom(0x5E5A56, trail.color1);
            trail.density = 0.45f;
            trail.noise = 0.8f;
            trail.fadeIn = 0.08f;
            trail.fadeOut = 0.7f;
            trail.spin = randRange(0.0f, 6.28f);
        }
    }
    // Sparks: bright streaks that fly far and fall.
    for (int i = 0; i < (fortress ? 28 : (barrel ? 22 : 16)); ++i) {
        Vec3 dir = randDir();
        dir.y = std::fabs(dir.y) * 0.8f + 0.1f;
        Particle t;
        t.start = time;
        t.duration = randRange(0.4f, 0.9f);
        t.pos = pos;
        t.vel = normalized(dir) * randRange(7.0f, 16.0f);
        t.drag = 1.0f;
        t.gravity = GRAVITY;
        t.floorY = floorY;
        t.shape = {0.008f, 0.008f, 0.05f};
        t.kind = InstanceKind::Emissive;
        t.style = 2;
        linearFrom(rand01() < 0.5f ? 0xFFD27Au : 0xFFB04Au, t.color);
        particles_.push_back(t);
    }
    // Barrel: a jet of flame shoots upward, followed by dense black smoke.
    if (barrel) {
        for (int k = 0; k < 8; ++k) {
            Plume& f = newFire(time + 0.02 * k);
            f.duration = randRange(0.45f, 0.7f);
            f.pos = pos + Vec3{randRange(-0.1f, 0.1f), 0.2f, randRange(-0.1f, 0.1f)};
            f.vel = {randRange(-0.6f, 0.6f), randRange(8.0f, 11.0f), randRange(-0.6f, 0.6f)};
            f.drag = 2.6f;
            f.buoyancy = 1.5f;
            f.r0 = 0.30f;
            f.r1 = randRange(0.55f, 0.8f);
            f.growth = 2.0f;
            f.shape = {1.0f, 1.8f, 1.0f};
            linearFrom(0xFFD27A, f.color0);
            linearFrom(0xA82E14, f.color1);
            f.colorShift = 0.6f;
            f.density = 2.4f;
            f.emissive0 = 1.0f;
            f.emissive1 = 0.7f;
            f.additive = 0.4f;
            f.noise = 0.7f;
            f.fadeIn = 0.03f;
            f.fadeOut = 0.5f;
            f.spin = randRange(0.0f, 6.28f);
        }
        for (int k = 0; k < 5; ++k) {
            Plume& w = newSmoke(time + 0.25 + 0.05 * k);
            w.duration = randRange(3.0f, 5.0f);
            w.pos = pos + Vec3{randRange(-0.3f, 0.3f), 1.0f + 0.5f * static_cast<float>(k), randRange(-0.3f, 0.3f)};
            w.vel = {randRange(-0.4f, 0.4f), randRange(5.0f, 7.0f), randRange(-0.4f, 0.4f)};
            w.drag = 1.2f;
            w.buoyancy = 0.3f;
            w.r0 = 0.5f;
            w.r1 = randRange(1.4f, 1.9f);
            w.growth = 1.6f;
            linearFrom(0x161514, w.color0);
            linearFrom(0x34312F, w.color1);
            w.density = 0.9f;
            w.noise = 0.85f;
            w.fadeIn = 0.1f;
            w.fadeOut = 0.6f;
            w.spin = randRange(0.0f, 6.28f);
        }
    }
    // Scorch mark on the ground (only if the explosion was close to the ground).
    if (hasFloor) spawnScorch({pos.x, floorYVal, pos.z}, 0.20f * r * (1.0f - 0.4f * (pos.y - floorYVal) / 1.6f), time);

    // Camera shake: stronger when closer; nothing beyond 8 m + 3 * radius.
    const PlayerState& player = world.state().game.player;
    if (!player.dead) {
        const float d = length(pos - (player.pos + Vec3{0.0f, 1.5f, 0.0f}));
        const float n = std::clamp(1.0f - d / (8.0f + 3.0f * r), 0.0f, 1.0f);
        if (n > 0.0f) {
            CameraShake st;
            st.start = time;
            st.strength = n * n * std::clamp(r / (fortress ? 5.0f : 6.0f), fortress ? 0.68f : 0.5f, fortress ? 1.45f : 1.3f);
            for (float& p : st.phase) p = randRange(0.0f, 6.2832f);
            shakes_.push_back(st);
        }
    }
}

void Effects::spawnScorch(Vec3 pos, float radius, double time) {
    radius = std::clamp(radius, 0.4f, 2.5f);
    // Barrels respawn at the same spot after each wave break: the new scorch replaces the old one
    // instead of stacking on top of each other.
    std::erase_if(scorches_, [&](const Plume& f) {
        const float dx = f.pos.x - pos.x, dz = f.pos.z - pos.z;
        return std::sqrt(dx * dx + dz * dz) < 0.8f * std::max(radius, f.r1) && std::fabs(f.pos.y - pos.y) < 0.3f;
    });
    Plume f;
    f.start = time;
    f.duration = SCORCH_LIFETIME;
    f.pos = pos;
    f.r0 = 0.6f * radius;
    f.r1 = radius;
    f.growth = 40.0f; // reaches nearly full size in an instant
    f.shape = {1.0f, 0.06f / radius, 1.0f}; // flat: 12 cm tall, lower half embedded in the ground
    linearFrom(0x15110E, f.color0);
    linearFrom(0x15110E, f.color1);
    f.density = 4.0f; // ~2 when viewed from above (half lies below the floor)
    f.noise = 0.85f;
    f.seed = randRange(0.0f, 100.0f);
    f.fadeIn = 0.005f;
    f.fadeOut = 3.0f / SCORCH_LIFETIME;
    f.spin = randRange(0.0f, 6.28f);
    scorches_.push_back(f);
    if (scorches_.size() > static_cast<std::size_t>(EFFECT_MAX_SCORCHES)) scorches_.erase(scorches_.begin());
}

void Effects::spawnFlame(Vec3 pos, float size, double time) {
    Plume& f = newFire(time);
    f.duration = randRange(0.25f, 0.42f);
    f.pos = pos;
    f.vel = {randRange(-0.15f, 0.15f), randRange(0.9f, 1.6f), randRange(-0.15f, 0.15f)};
    f.drag = 1.5f;
    f.buoyancy = 1.5f;
    f.r0 = size;
    f.r1 = 0.35f * size;
    f.growth = 1.2f;
    f.shape = {0.8f, 2.4f, 0.8f};
    linearFrom(0xFFC864, f.color0);
    linearFrom(0xC8301A, f.color1);
    f.colorShift = 0.7f;
    f.density = 2.2f;
    f.emissive0 = f.emissive1 = 1.0f;
    f.additive = 0.5f;
    f.noise = 0.85f;
    f.fadeIn = 0.1f;
    f.fadeOut = 0.4f;
    f.spin = randRange(0.0f, 6.28f);
}

void Effects::updateBurningEnemies(const World& world, double startTime) {
    const std::vector<SoldierState>& soldiers = world.state().game.soldiers;
    wasBurning_.resize(soldiers.size(), 0.0f);
    afterburnUntil_.resize(soldiers.size(), -1.0);
    const float dt = static_cast<float>(TICK_DURATION);
    for (std::size_t i = 0; i < soldiers.size(); ++i) {
        const SoldierState& g = soldiers[i];
        if (g.alive) {
            afterburnUntil_[i] = -1.0;
            if (g.cryoSlow > 0.01f && rand01() < 0.45f) {
                // Drifting frost crystals & icy mist on Cryo-slowed enemies.
                Particle& t = particles_.emplace_back();
                t.start = startTime + static_cast<double>(randRange(0.0f, dt));
                t.duration = randRange(0.35f, 0.65f);
                t.pos = g.figure.pos + Vec3{randRange(-0.32f, 0.32f), randRange(0.35f, 1.65f), randRange(-0.32f, 0.32f)};
                t.vel = {randRange(-0.35f, 0.35f), randRange(-0.45f, 0.25f), randRange(-0.35f, 0.35f)};
                t.drag = 1.6f;
                t.gravity = 0.6f;
                t.shape = {0.018f, 0.018f, 0.040f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(rand01() < 0.5f ? 0xDCF9FFu : 0x66DCFFu, t.color);
            }
            if (g.empDisrupted > 0.01f && rand01() < 0.38f) {
                // Electric cyan EMP arcs crackling on EMP-stunned / revealed enemies.
                Particle& t = particles_.emplace_back();
                t.start = startTime + static_cast<double>(randRange(0.0f, dt));
                t.duration = randRange(0.14f, 0.28f);
                t.pos = g.figure.pos + Vec3{randRange(-0.30f, 0.30f), randRange(0.40f, 1.65f), randRange(-0.30f, 0.30f)};
                t.vel = {randRange(-1.4f, 1.4f), randRange(0.3f, 1.8f), randRange(-1.4f, 1.4f)};
                t.drag = 3.0f;
                t.gravity = 0.2f;
                t.shape = {0.012f, 0.012f, 0.075f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(rand01() < 0.5f ? 0x5CF2FFu : 0x2C9CFFu, t.color);
            }
            if (g.burning > 0.0f) {
                // Two flames per tick at random spots on the body, plus smoke above the head.
                // Tapers off during the last half-second of burn time.
                const FigurePose pose = computePose(g.figure);
                const float strength = std::clamp(g.burning / 0.5f, 0.2f, 1.0f);
                for (int k = 0; k < 2; ++k) {
                    const int idx = static_cast<int>(rand01() * 13.999f);
                    const FigurePart& part = pose[static_cast<std::size_t>(idx)];
                    if (part.kind == BodyPartKind::Weapon || rand01() > strength) continue;
                    const Vec3 local{randRange(-0.5f, 0.5f), randRange(-0.3f, 0.5f), randRange(-0.5f, 0.5f)};
                    spawnFlame(transformPoint(part.world, local), randRange(0.06f, 0.10f),
                               startTime + static_cast<double>(randRange(0.0f, dt)));
                }
                if (rand01() < 0.35f * strength) {
                    Plume& w = newSmoke(startTime + static_cast<double>(randRange(0.0f, dt)));
                    w.duration = randRange(1.2f, 1.8f);
                    w.pos = g.figure.pos + Vec3{randRange(-0.15f, 0.15f), 1.75f, randRange(-0.15f, 0.15f)};
                    w.vel = {randRange(-0.2f, 0.2f), randRange(0.9f, 1.4f), randRange(-0.2f, 0.2f)};
                    w.drag = 0.8f;
                    w.buoyancy = 0.2f;
                    w.r0 = 0.08f;
                    w.r1 = randRange(0.3f, 0.4f);
                    w.growth = 1.5f;
                    linearFrom(0x2F2C2A, w.color0);
                    linearFrom(0x5A5652, w.color1);
                    w.density = 0.9f;
                    w.noise = 0.7f;
                    w.fadeIn = 0.1f;
                    w.fadeOut = 0.6f;
                }
            }
        } else if (g.corpse) {
            // Was he still burning in the previous tick? Then the body burns briefly after death.
            if (wasBurning_[i] > 0.0f && afterburnUntil_[i] < startTime) {
                afterburnUntil_[i] = startTime + static_cast<double>(AFTERBURN_DURATION);
            }
            if (afterburnUntil_[i] > startTime) {
                const float rem = static_cast<float>((afterburnUntil_[i] - startTime) / static_cast<double>(AFTERBURN_DURATION));
                for (int k = 0; k < 2; ++k) {
                    if (rand01() > rem) continue;
                    const int idx = static_cast<int>(rand01() * 13.999f); // excluding the weapon (last part)
                    const Vec3 local{randRange(-0.5f, 0.5f), randRange(-0.5f, 0.5f), randRange(-0.5f, 0.5f)};
                    spawnFlame(transformPoint(g.parts[static_cast<std::size_t>(idx)], local),
                               randRange(0.05f, 0.09f) * (0.5f + 0.5f * rem),
                               startTime + static_cast<double>(randRange(0.0f, dt)));
                }
            }
        }
        wasBurning_[i] = g.alive ? g.burning : 0.0f;
    }
}

void Effects::processMolotovRocketEvent(const World& world, const Event& e, double time) {
    switch (e.kind) {
    case EventKind::MolotovBreak: {
        // Shattering glass, immediate fire cloud, scorch mark & warm flash light.
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.28f;
        fl.pos = e.pos + Vec3{0.0f, 0.35f, 0.0f};
        fl.color[0] = 1.0f;
        fl.color[1] = 0.56f;
        fl.color[2] = 0.16f;
        fl.strength = 3.2f;
        fl.radius = 9.0f;
        lights_.push_back(fl);
        for (int k = 0; k < 14; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.35f, 0.75f);
            t.pos = e.pos + Vec3{0.0f, 0.12f, 0.0f};
            Vec3 r = randDir();
            r.y = std::fabs(r.y) * 0.7f + 0.25f;
            t.vel = normalized(r) * randRange(3.5f, 8.5f);
            t.drag = 1.2f;
            t.gravity = GRAVITY;
            t.shape = {0.016f, 0.008f, 0.022f};
            t.kind = k < 6 ? InstanceKind::Emissive : InstanceKind::Glass;
            linearFrom(k < 6 ? 0xFFA832u : 0xB88446u, t.color);
            t.spin = randRange(0.0f, 6.28f);
            t.spinSpeed = randRange(-14.0f, 14.0f);
        }
        for (int k = 0; k < 6; ++k) {
            Plume& f = newFire(time + 0.015 * static_cast<double>(k));
            f.duration = randRange(0.35f, 0.58f);
            f.pos = e.pos + Vec3{randRange(-0.5f, 0.5f), 0.18f, randRange(-0.5f, 0.5f)};
            f.vel = {randRange(-2.2f, 2.2f), randRange(1.4f, 3.0f), randRange(-2.2f, 2.2f)};
            f.drag = 3.2f;
            f.buoyancy = 1.4f;
            f.r0 = 0.24f;
            f.r1 = 0.62f;
            f.growth = 1.8f;
            linearFrom(0xFFD25A, f.color0);
            linearFrom(0xCC3410, f.color1);
            f.density = 2.1f;
            f.emissive0 = f.emissive1 = 1.0f;
            f.additive = 0.5f;
            f.noise = 0.8f;
            f.fadeIn = 0.04f;
            f.fadeOut = 0.55f;
            f.spin = randRange(0.0f, 6.28f);
        }
        float floorYVal = e.pos.y;
        if (floorBelow(world.blocks(), e.pos + Vec3{0.0f, 0.4f, 0.0f}, &floorYVal)) {
            spawnScorch({e.pos.x, floorYVal, e.pos.z}, 1.85f, time);
        }
        break;
    }
    case EventKind::RocketLaunch: {
        // RPG-7 launch: strong flash light, propellant smoke and sparks.
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.14f;
        fl.pos = e.pos;
        fl.color[0] = 1.0f;
        fl.color[1] = 0.68f;
        fl.color[2] = 0.24f;
        fl.strength = 3.6f;
        fl.radius = 11.0f;
        lights_.push_back(fl);
        for (int k = 0; k < 5; ++k) {
            Plume& w = newSmoke(time + 0.01 * static_cast<double>(k));
            w.duration = randRange(0.9f, 1.5f);
            w.pos = e.pos + Vec3{randRange(-0.25f, 0.25f), randRange(-0.15f, 0.20f), randRange(-0.25f, 0.25f)};
            w.vel = {randRange(-1.4f, 1.4f), randRange(0.3f, 1.0f), randRange(-1.4f, 1.4f)};
            w.drag = 2.6f;
            w.buoyancy = 0.3f;
            w.r0 = 0.18f;
            w.r1 = 0.72f;
            w.growth = 1.8f;
            linearFrom(0x88847C, w.color0);
            linearFrom(0xB8B4AC, w.color1);
            w.density = 0.55f;
            w.noise = 0.85f;
            w.fadeIn = 0.05f;
            w.fadeOut = 0.65f;
            w.spin = randRange(0.0f, 6.28f);
        }
        for (int k = 0; k < 10; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.18f, 0.42f);
            t.pos = e.pos;
            t.vel = randDir() * randRange(3.5f, 9.0f);
            t.drag = 1.6f;
            t.gravity = GRAVITY;
            t.shape = {0.008f, 0.008f, 0.045f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFD27Au : 0xFF7A28u, t.color);
        }
        break;
    }
    default: break;
    }
}

void Effects::updateFireFieldsAndRockets(const World& world, double startTime) {
    // Molotov fire fields (soft flames, embers, smoke, crackle) & RPG rocket smoke trail.
    if (hasGameRules(world.scene())) {
        const GameState& gs = world.state().game;
        const float dt = static_cast<float>(TICK_DURATION);
        for (const FireField& ff : gs.fireZones) {
            const float rem = std::clamp((ff.duration - ff.age) / 1.2f, 0.0f, 1.0f);
            if (rem <= 0.02f) continue;
            // 2 soft flames per tick plus occasional embers and smoke wisps.
            for (int k = 0; k < 2; ++k) {
                const float ang = randRange(0.0f, 6.2832f);
                const float rad = std::sqrt(rand01()) * ff.radius * 0.88f;
                const Vec3 pos = ff.pos + Vec3{std::cos(ang) * rad, 0.08f, std::sin(ang) * rad};
                spawnFlame(pos, randRange(0.16f, 0.28f) * (0.5f + 0.5f * rem),
                           startTime + static_cast<double>(randRange(0.0f, dt)));
            }
            if (rand01() < 0.55f * rem) {
                const float ang = randRange(0.0f, 6.2832f);
                const float rad = std::sqrt(rand01()) * ff.radius * 0.85f;
                Particle& ember = particles_.emplace_back();
                ember.start = startTime + static_cast<double>(randRange(0.0f, dt));
                ember.duration = randRange(0.55f, 1.15f);
                ember.pos = ff.pos + Vec3{std::cos(ang) * rad, 0.14f, std::sin(ang) * rad};
                ember.vel = {randRange(-0.8f, 0.8f), randRange(1.4f, 3.2f), randRange(-0.8f, 0.8f)};
                ember.drag = 1.6f;
                ember.gravity = -0.35f; // rises with the heat
                ember.shape = {0.012f, 0.012f, 0.022f};
                ember.kind = InstanceKind::Emissive;
                ember.style = 2;
                linearFrom(rand01() < 0.5f ? 0xFFD264u : 0xFF6A1Cu, ember.color);
            }
            if (rand01() < 0.24f * rem) {
                const float ang = randRange(0.0f, 6.2832f);
                const float rad = std::sqrt(rand01()) * ff.radius * 0.75f;
                Plume& w = newSmoke(startTime + static_cast<double>(randRange(0.0f, dt)));
                w.duration = randRange(1.4f, 2.2f);
                w.pos = ff.pos + Vec3{std::cos(ang) * rad, 0.45f, std::sin(ang) * rad};
                w.vel = {randRange(-0.35f, 0.35f), randRange(1.1f, 1.9f), randRange(-0.35f, 0.35f)};
                w.drag = 1.1f;
                w.buoyancy = 0.25f;
                w.r0 = 0.22f;
                w.r1 = randRange(0.65f, 0.95f);
                w.growth = 1.5f;
                linearFrom(0x221E1C, w.color0);
                linearFrom(0x4A4440, w.color1);
                w.density = 0.48f * rem;
                w.noise = 0.85f;
                w.fadeIn = 0.12f;
                w.fadeOut = 0.65f;
                w.spin = randRange(0.0f, 6.28f);
            }
            // Periodic crackle (~every 0.65 s per fire field)
            if (ff.age > 0.25f && static_cast<int>(ff.age / 0.65f) != static_cast<int>((ff.age - dt) / 0.65f)) {
                EffectSound cr;
                cr.sound = SoundId::FireCrackle;
                cr.pos = ff.pos + Vec3{0.0f, 0.4f, 0.0f};
                cr.volume = 0.58f * rem;
                cr.pitch = 0.92f + 0.16f * soundRand01();
                sounds_.push_back(cr);
            }
        }
        // Flying RPG-7 rockets: dense smoke trail + glowing propellant sparks.
        for (const Grenade& g : gs.grenades) {
            if (g.kind != GRENADE_ROCKET) continue;
            const Vec3 dir = length(g.vel) > 0.1f ? normalized(g.vel) : Vec3{0.0f, 0.0f, 1.0f};
            const Vec3 tail = g.pos - dir * 0.38f;
            for (int k = 0; k < 2; ++k) {
                Plume& w = newSmoke(startTime + static_cast<double>(k) * 0.5 * static_cast<double>(dt));
                w.duration = randRange(1.1f, 1.7f);
                w.pos = tail - dir * (0.28f * static_cast<float>(k));
                w.vel = dir * -1.4f + Vec3{randRange(-0.4f, 0.4f), randRange(0.1f, 0.5f), randRange(-0.4f, 0.4f)};
                w.drag = 2.4f;
                w.buoyancy = 0.22f;
                w.r0 = 0.12f;
                w.r1 = randRange(0.42f, 0.62f);
                w.growth = 1.6f;
                linearFrom(0xC8C4BC, w.color0);
                linearFrom(0x88847E, w.color1);
                w.density = 0.62f;
                w.noise = 0.85f;
                w.fadeIn = 0.04f;
                w.fadeOut = 0.68f;
                w.spin = randRange(0.0f, 6.28f);
            }
            Particle& spark = particles_.emplace_back();
            spark.start = startTime;
            spark.duration = randRange(0.10f, 0.22f);
            spark.pos = tail;
            spark.vel = dir * -randRange(4.0f, 9.0f) + randDir() * 1.4f;
            spark.drag = 2.0f;
            spark.gravity = 3.0f;
            spark.shape = {0.010f, 0.010f, 0.045f};
            spark.kind = InstanceKind::Emissive;
            spark.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFE28Au : 0xFF7C24u, spark.color);
        }
    }
}

} // namespace milly
