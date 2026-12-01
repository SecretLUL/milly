// Effects: Phase-2 boss Commander VEX (landing, phase change, modules, exo jump, shield, flare, rockets, defeat).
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

void Effects::processVexEvent(const World& world, const Event& e, double time) {
    auto vexScale = [&]() -> float {
        const GameState& gs = world.state().game;
        if (gs.vex.soldierIndex >= 0 && static_cast<std::size_t>(gs.vex.soldierIndex) < gs.soldiers.size()) {
            const SoldierState& vs = gs.soldiers[static_cast<std::size_t>(gs.vex.soldierIndex)];
            if (vs.type == EnemyType::CommanderVex && vs.figure.bulk > 1.0f) {
                return std::clamp(vs.figure.bulk, 1.0f, VEX_SCALE_MAX);
            }
        }
        return enemyBulk(EnemyType::CommanderVex);
    };

    switch (e.kind) {
    case EventKind::VexLanding: {
        // Seismic impact on thruster descent: strong map-wide camera shake for ALL players,
        // plus massive dust/shockwave plumes, fire, debris, flash light, and scorch mark.
        const PlayerState& player = world.state().game.player;
        {
            const float d = length(e.pos - (player.pos + Vec3{0.0f, 1.4f, 0.0f}));
            const float nearFactor = std::clamp(1.0f - d / 65.0f, 0.0f, 1.0f);
            CameraShake st;
            st.start = time;
            st.strength = 0.92f + 0.43f * nearFactor;
            const float p0 = randRange(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f; // phase-offset so not all axes cross 0 simultaneously
            st.phase[2] = p0 + 0.7854f;
            shakes_.push_back(st);
            CameraKick k;
            k.start = time;
            k.duration = 0.38f;
            k.roll = degToRad(1.40f) * (rand01() < 0.5f ? -1.0f : 1.0f);
            k.fov = 0.032f;
            kicks_.push_back(k);
        }
        const float sk = vexScale();
        const float rSk = 0.55f + 0.45f * sk;
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.54f;
        fl.pos = e.pos + Vec3{0.0f, 0.70f * sk, 0.0f};
        fl.color[0] = 1.0f;
        fl.color[1] = 0.54f;
        fl.color[2] = 0.16f;
        fl.strength = 8.2f;
        fl.radius = 12.0f + 5.5f * sk;
        lights_.push_back(fl);

        float floorYVal = e.pos.y;
        const bool hasFloor = floorBelow(world.blocks(), e.pos + Vec3{0.0f, 0.5f, 0.0f}, &floorYVal);
        const float floorY = hasFloor ? floorYVal : e.pos.y;
        if (hasFloor) spawnScorch({e.pos.x, floorY, e.pos.z}, 1.85f * rSk, time);

        // Massive dust & shockwave ring on the ground (scaled to the ~5.5 m giant)
        for (int i = 0; i < 20; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 20.0f) + randRange(-0.10f, 0.10f);
            const Vec3 rDir{std::cos(w), 0.0f, std::sin(w)};
            Plume& d = newSmoke(time + static_cast<double>(randRange(0.0f, 0.04f)));
            d.duration = randRange(1.8f, 2.8f);
            d.pos = Vec3{e.pos.x, floorY + 0.30f * rSk, e.pos.z} + rDir * (0.65f * sk);
            d.vel = rDir * (randRange(9.5f, 17.0f) * (0.70f + 0.30f * rSk)) + Vec3{0.0f, randRange(0.8f, 2.0f) * rSk, 0.0f};
            d.drag = 2.5f;
            d.buoyancy = 0.22f;
            d.floorY = floorY + 0.20f * rSk;
            d.r0 = 0.45f * rSk;
            d.r1 = randRange(1.40f, 2.10f) * rSk;
            d.growth = 2.0f;
            d.shape = {1.0f, 0.62f, 1.0f};
            linearFrom(0x8C7E6E, d.color0);
            linearFrom(0xB8AE9E, d.color1);
            d.density = 0.95f;
            d.noise = 0.85f;
            d.fadeIn = 0.04f;
            d.fadeOut = 0.70f;
            d.spin = randRange(0.0f, 6.28f);
        }
        // Fire & thruster shockwave at impact point
        for (int i = 0; i < 10; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 10.0f) + randRange(-0.15f, 0.15f);
            Plume& f = newFire(time);
            f.duration = randRange(0.38f, 0.68f);
            f.pos = Vec3{e.pos.x, floorY + 0.25f * rSk, e.pos.z} + Vec3{std::cos(w), 0.0f, std::sin(w)} * (0.50f * sk);
            f.vel = Vec3{std::cos(w) * randRange(5.5f, 10.5f), randRange(1.8f, 4.2f), std::sin(w) * randRange(5.5f, 10.5f)} *
                    (0.75f + 0.25f * rSk);
            f.drag = 3.1f;
            f.buoyancy = 1.6f;
            f.r0 = 0.35f * rSk;
            f.r1 = randRange(0.90f, 1.45f) * rSk;
            f.growth = 2.2f;
            linearFrom(0xFFD060, f.color0);
            linearFrom(0xC82E0C, f.color1);
            f.density = 2.2f;
            f.emissive0 = 1.0f;
            f.emissive1 = 0.65f;
            f.additive = 0.45f;
            f.noise = 0.78f;
            f.fadeIn = 0.03f;
            f.fadeOut = 0.58f;
            f.spin = randRange(0.0f, 6.28f);
        }
        // Launched concrete chunks & bright thruster sparks
        for (int i = 0; i < 32; ++i) {
            const bool spark = (i % 2 == 0);
            Vec3 dir = randDir();
            dir.y = std::fabs(dir.y) * 0.75f + 0.22f;
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = spark ? randRange(0.40f, 0.90f) : randRange(1.2f, 2.0f);
            t.pos = Vec3{e.pos.x, floorY + 0.22f * rSk, e.pos.z} + Vec3{dir.x, 0.0f, dir.z} * (0.35f * sk);
            t.vel = normalized(dir) * randRange(7.0f, 18.0f);
            t.drag = spark ? 1.2f : 0.6f;
            t.gravity = GRAVITY;
            t.floorY = floorY + 0.04f;
            if (spark) {
                t.shape = {0.014f * rSk, 0.014f * rSk, 0.095f * rSk};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(rand01() < 0.5f ? 0xFFD878u : 0xFF681Cu, t.color);
            } else {
                const float g = randRange(0.055f, 0.135f) * rSk;
                t.shape = {g, 0.7f * g, 1.2f * g};
                linearFrom(rand01() < 0.5f ? 0x4E4A44u : 0x6A655Eu, t.color);
                t.spin = randRange(0.0f, 6.28f);
                t.spinSpeed = randRange(-14.0f, 14.0f);
            }
        }
        break;
    }
    case EventKind::VexPhaseChange: {
        const float sk = vexScale();
        const float rSk = 0.55f + 0.45f * sk;
        const bool phase3 = (e.value >= 3);
        const Vec3 center = e.pos + Vec3{0.0f, 1.32f * sk, 0.0f};
        // Noticeable camera shake on phase transition
        {
            const PlayerState& player = world.state().game.player;
            const float d = length(e.pos - (player.pos + Vec3{0.0f, 1.4f, 0.0f}));
            const float nearFactor = std::clamp(1.0f - d / 55.0f, 0.0f, 1.0f);
            CameraShake st;
            st.start = time;
            st.strength = (phase3 ? 0.52f : 0.42f) + 0.35f * nearFactor;
            const float p0 = randRange(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f;
            st.phase[2] = p0 + 0.7854f;
            shakes_.push_back(st);
        }
        FlashLight fl;
        fl.start = time;
        fl.duration = phase3 ? 0.56f : 0.42f;
        fl.pos = center;
        if (phase3) {
            fl.color[0] = 1.0f;
            fl.color[1] = 0.16f;
            fl.color[2] = 0.06f;
            fl.strength = 7.8f;
            fl.radius = 14.0f + 4.5f * sk;
        } else {
            fl.color[0] = 0.35f;
            fl.color[1] = 0.88f;
            fl.color[2] = 1.0f;
            fl.strength = 6.2f;
            fl.radius = 11.0f + 3.5f * sk;
        }
        lights_.push_back(fl);

        float floorYVal = e.pos.y;
        const bool hasFloor = floorBelow(world.blocks(), e.pos + Vec3{0.0f, 0.5f, 0.0f}, &floorYVal);
        const float floorY = hasFloor ? floorYVal : -1.0e6f;

        if (!phase3) {
            // Phase 2: Blown-off heavy armor plates spin apart + energy sparks.
            for (int i = 0; i < 22; ++i) {
                Vec3 dir = randDir();
                dir.y = std::fabs(dir.y) * 0.65f + 0.25f;
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(1.5f, 2.4f);
                t.pos = center + randDir() * (0.28f * sk);
                t.vel = normalized(dir) * randRange(6.0f, 13.5f);
                t.drag = 0.7f;
                t.gravity = GRAVITY;
                t.floorY = floorY + 0.05f;
                const float g = randRange(0.09f, 0.18f) * rSk;
                t.shape = {1.5f * g, 0.26f * g, 1.1f * g};
                linearFrom(i % 4 == 0 ? 0xC8962Au : 0x222933u, t.color);
                t.spin = randRange(0.0f, 6.28f);
                t.spinSpeed = randRange(-12.0f, 12.0f);
            }
            for (int i = 0; i < 30; ++i) {
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.30f, 0.68f);
                t.pos = center + randDir() * (0.20f * sk);
                t.vel = randDir() * randRange(5.0f, 14.5f);
                t.drag = 1.5f;
                t.gravity = GRAVITY * 0.7f;
                t.shape = {0.013f * rSk, 0.013f * rSk, 0.085f * rSk};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(i % 2 == 0 ? 0x38EEFFu : 0xFFA430u, t.color);
            }
        } else {
            // Phase 3: Overdrive ignition - blazing red fire shockwave & rising embers.
            for (int i = 0; i < 12; ++i) {
                Vec3 dir = randDir();
                dir.y = std::fabs(dir.y) * 0.7f + 0.15f;
                Plume& f = newFire(time + 0.015 * static_cast<double>(i));
                f.duration = randRange(0.45f, 0.85f);
                f.pos = center + dir * (0.35f * sk);
                f.vel = normalized(dir) * randRange(4.5f, 10.5f);
                f.drag = 2.6f;
                f.buoyancy = 2.2f;
                f.r0 = 0.42f * rSk;
                f.r1 = randRange(1.15f, 1.75f) * rSk;
                f.growth = 2.2f;
                linearFrom(0xFF6A18, f.color0);
                linearFrom(0x9E0E08, f.color1);
                f.density = 2.4f;
                f.emissive0 = 1.0f;
                f.emissive1 = 0.7f;
                f.additive = 0.55f;
                f.noise = 0.78f;
                f.fadeIn = 0.03f;
                f.fadeOut = 0.60f;
                f.spin = randRange(0.0f, 6.28f);
            }
            for (int i = 0; i < 34; ++i) {
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.36f, 0.85f);
                t.pos = center + randDir() * (0.32f * sk);
                t.vel = randDir() * randRange(6.0f, 15.5f) + Vec3{0.0f, 2.8f, 0.0f};
                t.drag = 1.4f;
                t.gravity = GRAVITY * 0.6f;
                t.shape = {0.014f * rSk, 0.014f * rSk, 0.095f * rSk};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(i % 2 == 0 ? 0xFF2410u : 0xFFAE38u, t.color);
            }
        }
        break;
    }
    case EventKind::VexModuleDestroyed: {
        const float sk = vexScale();
        const float rSk = 0.55f + 0.45f * sk;
        const bool isEnergy = (e.value == PART_VEX_MODULE_LEFT || e.value == PART_VEX_MODULE_RIGHT);
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.40f;
        fl.pos = e.pos;
        if (isEnergy) {
            fl.color[0] = 0.25f;
            fl.color[1] = 0.88f;
            fl.color[2] = 1.0f;
        } else {
            fl.color[0] = 1.0f;
            fl.color[1] = 0.50f;
            fl.color[2] = 0.14f;
        }
        fl.strength = 6.2f;
        fl.radius = 10.0f + 3.8f * sk;
        lights_.push_back(fl);

        for (int i = 0; i < 7; ++i) {
            Plume& f = newFire(time + 0.012 * static_cast<double>(i));
            f.duration = randRange(0.35f, 0.62f);
            f.pos = e.pos + randDir() * (0.20f * rSk);
            f.vel = randDir() * randRange(2.8f, 6.8f) + Vec3{0.0f, 1.5f, 0.0f};
            f.drag = 3.0f;
            f.buoyancy = 1.5f;
            f.r0 = 0.28f * rSk;
            f.r1 = randRange(0.75f, 1.25f) * rSk;
            f.growth = 2.4f;
            linearFrom(isEnergy ? 0x80F6FFu : 0xFFC854u, f.color0);
            linearFrom(isEnergy ? 0x1C78FFu : 0xB8280Cu, f.color1);
            f.density = 2.1f;
            f.emissive0 = 1.0f;
            f.emissive1 = 0.6f;
            f.additive = 0.55f;
            f.noise = 0.72f;
            f.fadeIn = 0.03f;
            f.fadeOut = 0.58f;
            f.spin = randRange(0.0f, 6.28f);
        }
        for (int i = 0; i < 6; ++i) {
            Plume& w = newSmoke(time + 0.06 + 0.02 * static_cast<double>(i));
            w.duration = randRange(1.5f, 2.5f);
            w.pos = e.pos + randDir() * (0.24f * rSk);
            w.vel = randDir() * randRange(1.0f, 2.4f) + Vec3{0.0f, 1.2f, 0.0f};
            w.drag = 1.2f;
            w.buoyancy = 0.35f;
            w.r0 = 0.24f * rSk;
            w.r1 = randRange(0.80f, 1.25f) * rSk;
            w.growth = 1.6f;
            linearFrom(0x1E1D1C, w.color0);
            linearFrom(0x4E4B48, w.color1);
            w.density = 0.72f;
            w.noise = 0.85f;
            w.fadeIn = 0.08f;
            w.fadeOut = 0.65f;
            w.spin = randRange(0.0f, 6.28f);
        }
        for (int i = 0; i < 20; ++i) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(1.0f, 1.8f);
            t.pos = e.pos;
            t.vel = randDir() * randRange(4.8f, 12.0f) + Vec3{0.0f, 2.4f, 0.0f};
            t.drag = 0.7f;
            t.gravity = GRAVITY;
            const float g = randRange(0.045f, 0.10f) * rSk;
            t.shape = {1.3f * g, 0.45f * g, g};
            linearFrom(isEnergy ? (i % 2 == 0 ? 0x263240u : 0x36D8FFu) : (i % 3 == 0 ? 0xC8962Au : 0x262C35u), t.color);
            t.spin = randRange(0.0f, 6.28f);
            t.spinSpeed = randRange(-14.0f, 14.0f);
        }
        for (int i = 0; i < 28; ++i) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.28f, 0.68f);
            t.pos = e.pos;
            t.vel = randDir() * randRange(5.0f, 14.0f);
            t.drag = 1.4f;
            t.gravity = GRAVITY * 0.75f;
            t.shape = {0.013f * rSk, 0.013f * rSk, 0.082f * rSk};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(isEnergy ? (i % 2 == 0 ? 0x42F2FFu : 0xC8FAFFu) : (i % 2 == 0 ? 0xFFD470u : 0xFF6218u), t.color);
        }
        {
            const PlayerState& player = world.state().game.player;
            const float d = length(e.pos - (player.pos + Vec3{0.0f, 1.4f, 0.0f}));
            const float n = std::clamp(1.0f - d / 42.0f, 0.25f, 1.0f);
            CameraShake st;
            st.start = time;
            st.strength = 0.48f * n;
            for (float& p : st.phase) p = randRange(0.0f, 6.2832f);
            shakes_.push_back(st);
        }
        break;
    }
    case EventKind::VexExoJump: {
        // Phase-3 exo-jump impact: shockwave ring of fire, dust, sparks & heavy camera shake.
        const float sk = vexScale();
        const float rSk = 0.55f + 0.45f * sk;
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.40f;
        fl.pos = e.pos + Vec3{0.0f, 0.55f * sk, 0.0f};
        fl.color[0] = 1.0f;
        fl.color[1] = 0.36f;
        fl.color[2] = 0.12f;
        fl.strength = 6.4f;
        fl.radius = 11.0f + 4.2f * sk;
        lights_.push_back(fl);

        float floorYVal = e.pos.y;
        const bool hasFloor = floorBelow(world.blocks(), e.pos + Vec3{0.0f, 0.5f, 0.0f}, &floorYVal);
        const float floorY = hasFloor ? floorYVal : e.pos.y;
        if (hasFloor) spawnScorch({e.pos.x, floorY, e.pos.z}, 1.50f * rSk, time);

        for (int i = 0; i < 18; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 18.0f) + randRange(-0.10f, 0.10f);
            const Vec3 rDir{std::cos(w), 0.0f, std::sin(w)};
            Plume& d = newSmoke(time);
            d.duration = randRange(1.2f, 2.0f);
            d.pos = Vec3{e.pos.x, floorY + 0.25f * rSk, e.pos.z} + rDir * (0.55f * sk);
            d.vel = rDir * (randRange(8.5f, 15.0f) * (0.75f + 0.25f * rSk)) + Vec3{0.0f, 0.85f * rSk, 0.0f};
            d.drag = 2.7f;
            d.buoyancy = 0.20f;
            d.floorY = floorY + 0.18f * rSk;
            d.r0 = 0.38f * rSk;
            d.r1 = randRange(1.15f, 1.65f) * rSk;
            d.shape = {1.0f, 0.58f, 1.0f};
            linearFrom(0x8A7868, d.color0);
            linearFrom(0xB4A898, d.color1);
            d.density = 0.88f;
            d.noise = 0.82f;
            d.fadeIn = 0.04f;
            d.fadeOut = 0.68f;
            d.spin = randRange(0.0f, 6.28f);
        }
        for (int i = 0; i < 28; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 28.0f);
            const Vec3 rDir{std::cos(w), randRange(0.06f, 0.32f), std::sin(w)};
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.28f, 0.54f);
            t.pos = Vec3{e.pos.x, floorY + 0.24f * rSk, e.pos.z} + Vec3{rDir.x, 0.0f, rDir.z} * (0.40f * sk);
            t.vel = normalized(rDir) * randRange(11.5f, 20.5f);
            t.drag = 2.4f;
            t.gravity = 2.2f;
            t.shape = {0.017f * rSk, 0.017f * rSk, 0.15f * rSk};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(i % 2 == 0 ? 0xFF3412u : 0xFFB038u, t.color);
        }
        {
            const PlayerState& player = world.state().game.player;
            const float d = length(e.pos - (player.pos + Vec3{0.0f, 1.4f, 0.0f}));
            const float nearFactor = std::clamp(1.0f - d / 50.0f, 0.0f, 1.0f);
            CameraShake st;
            st.start = time;
            st.strength = 0.48f + 0.48f * nearFactor;
            const float p0 = randRange(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f;
            st.phase[2] = p0 + 0.7854f;
            shakes_.push_back(st);
        }
        break;
    }
    case EventKind::VexShieldBreak: {
        // Shattering energy shield: bright cyan flash, energy wave & 40 glowing shield shards.
        const float sk = vexScale();
        const float rSk = 0.55f + 0.45f * sk;
        const Vec3 center = e.pos + Vec3{0.0f, 1.22f * sk, 0.0f};
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.46f;
        fl.pos = center;
        fl.color[0] = 0.24f;
        fl.color[1] = 0.90f;
        fl.color[2] = 1.0f;
        fl.strength = 7.0f;
        fl.radius = 12.0f + 4.2f * sk;
        lights_.push_back(fl);
        {
            Plume& k = newFire(time);
            k.duration = 0.36f;
            k.pos = center;
            k.r0 = 0.85f * sk;
            k.r1 = 2.40f * sk;
            k.growth = 3.2f;
            linearFrom(0x98F8FF, k.color0);
            linearFrom(0x1E78FF, k.color1);
            k.density = 1.75f;
            k.emissive0 = 1.0f;
            k.emissive1 = 0.75f;
            k.additive = 0.85f;
            k.noise = 0.40f;
            k.fadeIn = 0.02f;
            k.fadeOut = 0.75f;
        }
        for (int i = 0; i < 40; ++i) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.32f, 0.72f);
            t.pos = center + randDir() * (0.55f * sk);
            t.vel = randDir() * randRange(6.5f, 16.5f);
            t.drag = 2.0f;
            t.gravity = GRAVITY * 0.45f;
            t.shape = {0.018f * rSk, 0.018f * rSk, 0.13f * rSk};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(i % 2 == 0 ? 0x42F4FFu : 0xD4FFFFu, t.color);
        }
        {
            const PlayerState& player = world.state().game.player;
            const float d = length(e.pos - (player.pos + Vec3{0.0f, 1.4f, 0.0f}));
            const float nearFactor = std::clamp(1.0f - d / 45.0f, 0.20f, 1.0f);
            CameraShake st;
            st.start = time;
            st.strength = 0.46f * nearFactor;
            for (float& p : st.phase) p = randRange(0.0f, 6.2832f);
            shakes_.push_back(st);
        }
        break;
    }
    case EventKind::VexFlare: {
        // Red reinforcement flare ignites: red flash, spraying sparks & immediate red smoke plume
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.35f;
        fl.pos = e.pos + Vec3{0.0f, 0.45f, 0.0f};
        fl.color[0] = 1.0f;
        fl.color[1] = 0.18f;
        fl.color[2] = 0.10f;
        fl.strength = 4.2f;
        fl.radius = 12.0f;
        lights_.push_back(fl);
        for (int i = 0; i < 12; ++i) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.25f, 0.55f);
            t.pos = e.pos + Vec3{0.0f, 0.15f, 0.0f};
            t.vel = Vec3{randRange(-2.5f, 2.5f), randRange(2.5f, 6.5f), randRange(-2.5f, 2.5f)};
            t.drag = 1.8f;
            t.gravity = GRAVITY * 0.8f;
            t.shape = {0.010f, 0.010f, 0.055f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(i % 2 == 0 ? 0xFF2818u : 0xFFA490u, t.color);
        }
        for (int i = 0; i < 6; ++i) {
            Plume& w = newSmoke(time + 0.03 * static_cast<double>(i));
            w.duration = randRange(1.4f, 2.2f);
            w.pos = e.pos + Vec3{randRange(-0.25f, 0.25f), 0.25f, randRange(-0.25f, 0.25f)};
            w.vel = {randRange(-0.5f, 0.5f), randRange(1.4f, 2.4f), randRange(-0.5f, 0.5f)};
            w.drag = 1.1f;
            w.buoyancy = 0.4f;
            w.r0 = 0.22f;
            w.r1 = randRange(0.75f, 1.15f);
            w.growth = 1.5f;
            linearFrom(0xCC1E14, w.color0);
            linearFrom(0xFF5644, w.color1);
            w.density = 0.72f;
            w.emissive0 = 0.35f;
            w.emissive1 = 0.10f;
            w.noise = 0.85f;
            w.fadeIn = 0.08f;
            w.fadeOut = 0.65f;
            w.spin = randRange(0.0f, 6.28f);
        }
        break;
    }
    case EventKind::VexRocketSalvo: {
        // 3-rocket shoulder salvo: launch flash, propellant smoke & hot sparks on the shoulder
        const float sk = vexScale();
        const float rSk = 0.55f + 0.45f * sk;
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.26f;
        fl.pos = e.pos;
        fl.color[0] = 1.0f;
        fl.color[1] = 0.54f;
        fl.color[2] = 0.18f;
        fl.strength = 4.4f;
        fl.radius = 9.0f + 2.5f * sk;
        lights_.push_back(fl);
        for (int i = 0; i < 16; ++i) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.20f, 0.48f);
            t.pos = e.pos + randDir() * (0.15f * rSk);
            t.vel = randDir() * randRange(4.0f, 11.0f);
            t.drag = 1.6f;
            t.gravity = GRAVITY;
            t.shape = {0.011f * rSk, 0.011f * rSk, 0.068f * rSk};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(i % 2 == 0 ? 0xFFD270u : 0xFF6018u, t.color);
        }
        for (int i = 0; i < 6; ++i) {
            Plume& w = newSmoke(time + 0.015 * static_cast<double>(i));
            w.duration = randRange(1.0f, 1.6f);
            w.pos = e.pos + randDir() * (0.28f * rSk);
            w.vel = randDir() * randRange(1.2f, 2.8f) + Vec3{0.0f, 0.7f, 0.0f};
            w.drag = 2.4f;
            w.buoyancy = 0.25f;
            w.r0 = 0.20f * rSk;
            w.r1 = randRange(0.65f, 1.05f) * rSk;
            w.growth = 1.8f;
            linearFrom(0x88847C, w.color0);
            linearFrom(0xC0BCB4, w.color1);
            w.density = 0.58f;
            w.noise = 0.85f;
            w.fadeIn = 0.05f;
            w.fadeOut = 0.65f;
            w.spin = randRange(0.0f, 6.28f);
        }
        break;
    }
    case EventKind::VexDefeated: {
        // Grand end-boss victory: massive exo-suit explosion, flying armor, golden sparks & tremor.
        const float sk = vexScale();
        const float rSk = 0.55f + 0.45f * sk;
        const Vec3 center = e.pos + Vec3{0.0f, 1.25f * sk, 0.0f};
        spawnExplosion(world, center, 8.0f + 2.0f * sk, EXPLOSION_BARREL, time);
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.72f;
        fl.pos = center;
        fl.color[0] = 1.0f;
        fl.color[1] = 0.72f;
        fl.color[2] = 0.24f;
        fl.strength = 8.5f;
        fl.radius = 18.0f + 4.5f * sk;
        lights_.push_back(fl);
        for (int i = 0; i < 36; ++i) {
            Particle& t = particles_.emplace_back();
            t.start = time + static_cast<double>(randRange(0.0f, 0.14f));
            t.duration = randRange(0.70f, 1.55f);
            t.pos = center + randDir() * (0.50f * sk);
            t.vel = Vec3{randRange(-6.0f, 6.0f), randRange(5.0f, 13.0f), randRange(-6.0f, 6.0f)};
            t.drag = 1.2f;
            t.gravity = GRAVITY * 0.45f;
            t.shape = {0.016f * rSk, 0.016f * rSk, 0.11f * rSk};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(i % 2 == 0 ? 0xFFD84Cu : 0xFF7A20u, t.color);
        }
        {
            CameraShake st;
            st.start = time;
            st.strength = 0.85f;
            const float p0 = randRange(0.0f, 6.2832f);
            st.phase[0] = p0;
            st.phase[1] = p0 + 1.5708f;
            st.phase[2] = p0 + 0.7854f;
            shakes_.push_back(st);
        }
        break;
    }
    default: break;
    }
}

} // namespace milly
