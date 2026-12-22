// Effects: Juggernaut and Phase-1 bosses (Pyro, Phantom, Technician with sentry and drone, EMP grenade).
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

void Effects::processBossEvent(const World& world, const Event& e, double time, bool remotePlayer) {
    switch (e.kind) {
    case EventKind::PyroFlame: {
        // Flamethrower jet (Pyro boss & player M2 flamethrower): streaming soft fire clouds + sparks + light.
        const bool isPlayerFlame = actsLike(static_cast<WeaponClass>(e.value), WeaponClass::Flamethrower);
        const Vec3 dir = length(e.direction) > 1.0e-3f ? normalized(e.direction) : Vec3{0.0f, 0.0f, 1.0f};
        const float range = std::clamp(e.strength, 3.0f, 16.0f);
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.14f;
        fl.pos = e.pos + dir * (isPlayerFlame ? 2.0f : 1.6f);
        fl.color[0] = 1.0f;
        fl.color[1] = 0.46f;
        fl.color[2] = 0.10f;
        fl.strength = 3.2f;
        fl.radius = 9.5f;
        lights_.push_back(fl);
        const int clouds = isPlayerFlame ? 3 : 4;
        for (int k = 0; k < clouds; ++k) {
            Plume& f = newFire(time + 0.012 * static_cast<double>(k));
            f.duration = randRange(0.24f, 0.44f);
            f.pos = e.pos + dir * ((isPlayerFlame ? 0.40f : 0.25f) + 0.35f * static_cast<float>(k));
            f.vel = normalized(dir + randDir() * (isPlayerFlame ? 0.16f : 0.20f)) *
                    (range * randRange(1.45f, 2.05f));
            f.drag = 2.6f;
            f.buoyancy = 1.6f;
            f.r0 = isPlayerFlame ? 0.12f : 0.16f;
            f.r1 = randRange(0.50f, 0.80f);
            f.growth = 1.8f;
            linearFrom(0xFFE064, f.color0);
            linearFrom(0xC8280A, f.color1);
            f.colorShift = 0.65f;
            f.density = 2.1f;
            f.emissive0 = 1.0f;
            f.emissive1 = 0.7f;
            f.additive = 0.55f;
            f.noise = 0.78f;
            f.fadeIn = 0.05f;
            f.fadeOut = 0.55f;
            f.spin = randRange(0.0f, 6.28f);
        }
        for (int k = 0; k < 4; ++k) {
            Particle& spark = particles_.emplace_back();
            spark.start = time;
            spark.duration = randRange(0.24f, 0.52f);
            spark.pos = e.pos + dir * 0.3f;
            spark.vel = normalized(dir + randDir() * 0.32f) * randRange(7.0f, 14.0f);
            spark.drag = 1.8f;
            spark.gravity = 1.8f;
            spark.shape = {0.010f, 0.010f, 0.048f};
            spark.kind = InstanceKind::Emissive;
            spark.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFE27Au : 0xFF6618u, spark.color);
        }
        break;
    }
    case EventKind::PyroTankExplosion: {
        // Massive fuel tank detonation: large fireball explosion + napalm jet + orange-red debris.
        const float rad = std::clamp(e.strength > 0.5f ? e.strength : 6.5f, 4.0f, 12.0f);
        spawnExplosion(world, e.pos, rad, EXPLOSION_PYRO_TANK, time);
        break;
    }
    case EventKind::EnemyDmr: {
        // Phantom: legacy/unused
        break;
    }
    case EventKind::PhantomShurikenThrow: {
        // Brief metallic-cyan wrist spark flash on 3-round shuriken burst
        const Vec3 dir = length(e.direction) > 1.0e-3f ? normalized(e.direction) : Vec3{0.0f, 0.0f, 1.0f};
        for (int k = 0; k < 6; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time + static_cast<double>(k) * 0.008;
            t.duration = randRange(0.10f, 0.22f);
            t.pos = e.pos;
            t.vel = normalized(dir + randDir() * 0.55f) * randRange(3.5f, 7.5f);
            t.drag = 2.6f;
            t.gravity = 1.4f;
            t.shape = {0.007f, 0.007f, 0.055f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(k % 2 == 0 ? 0x9AF8FFu : 0xE6FFFFu, t.color);
        }
        break;
    }
    case EventKind::PhantomTeleport: {
        // Distinctive teleport VFX: dark shadow smoke + electric cyan/violet sparks at departure & landing points.
        const Vec3 landing = e.pos;
        const Vec3 departure = length(e.normal) > 0.05f ? e.normal : e.pos;
        for (const Vec3& point : {departure, landing}) {
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.22f;
            fl.pos = point + Vec3{0.0f, 1.15f, 0.0f};
            fl.color[0] = 0.20f;
            fl.color[1] = 0.98f;
            fl.color[2] = 0.92f;
            fl.strength = 3.2f;
            fl.radius = 8.5f;
            lights_.push_back(fl);
            for (int k = 0; k < 6; ++k) {
                Plume& w = newSmoke(time + 0.01 * static_cast<double>(k));
                w.duration = randRange(0.65f, 1.15f);
                w.pos = point + Vec3{randRange(-0.35f, 0.35f), randRange(0.35f, 1.65f), randRange(-0.35f, 0.35f)};
                w.vel = {randRange(-1.6f, 1.6f), randRange(0.4f, 1.4f), randRange(-1.6f, 1.6f)};
                w.drag = 3.2f;
                w.buoyancy = 0.35f;
                w.r0 = 0.22f;
                w.r1 = randRange(0.65f, 0.95f);
                w.growth = 2.0f;
                linearFrom(0x101C24, w.color0);
                linearFrom(0x1E3A44, w.color1);
                w.density = 1.15f;
                w.emissive0 = 0.35f;
                w.emissive1 = 0.0f;
                w.noise = 0.85f;
                w.fadeIn = 0.04f;
                w.fadeOut = 0.65f;
                w.spin = randRange(0.0f, 6.28f);
            }
            for (int k = 0; k < 14; ++k) {
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.18f, 0.45f);
                t.pos = point + Vec3{randRange(-0.25f, 0.25f), randRange(0.4f, 1.6f), randRange(-0.25f, 0.25f)};
                t.vel = randDir() * randRange(3.5f, 9.0f);
                t.drag = 2.2f;
                t.gravity = 1.2f;
                t.shape = {0.010f, 0.010f, 0.065f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(rand01() < 0.65f ? 0x38FFE8u : 0x7E4BFFu, t.color);
            }
        }
        break;
    }
    case EventKind::PhantomKatanaDraw: {
        // Bright metallic-cyan blade flash when drawing the katana.
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.14f;
        fl.pos = e.pos + Vec3{0.0f, 1.45f, 0.0f};
        fl.color[0] = 0.35f;
        fl.color[1] = 1.0f;
        fl.color[2] = 0.92f;
        fl.strength = 2.6f;
        fl.radius = 6.5f;
        lights_.push_back(fl);
        for (int k = 0; k < 8; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.12f, 0.26f);
            t.pos = e.pos + Vec3{0.0f, 1.42f, 0.0f};
            t.vel = randDir() * randRange(2.8f, 6.5f);
            t.drag = 2.5f;
            t.gravity = 2.0f;
            t.shape = {0.008f, 0.008f, 0.055f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xB8FFF6u : 0x3CFFE0u, t.color);
        }
        break;
    }
    case EventKind::PhantomKatanaSlash: {
        // Wide katana arc: glowing blade sparks in an arc + heavy camera kick on hit.
        const Vec3 dir = length(e.direction) > 1.0e-3f ? normalized(e.direction) : Vec3{0.0f, 0.0f, 1.0f};
        const Vec3 perp{-dir.z, 0.0f, dir.x};
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.16f;
        fl.pos = e.pos;
        fl.color[0] = 0.42f;
        fl.color[1] = 1.0f;
        fl.color[2] = 0.92f;
        fl.strength = 3.2f;
        fl.radius = 7.5f;
        lights_.push_back(fl);
        for (int k = 0; k < 16; ++k) {
            const float u = static_cast<float>(k) / 15.0f;
            const float w = (u - 0.5f) * 2.2f;
            const Vec3 pos = e.pos + (dir * std::cos(w) + perp * std::sin(w)) * 0.85f;
            Particle& t = particles_.emplace_back();
            t.start = time + static_cast<double>(u) * 0.04;
            t.duration = randRange(0.16f, 0.32f);
            t.pos = pos;
            t.vel = normalized(dir * 0.6f + perp * (u < 0.5f ? -1.0f : 1.0f) + randDir() * 0.35f) *
                    randRange(3.5f, 8.0f);
            t.drag = 3.0f;
            t.gravity = 1.5f;
            t.shape = {0.011f, 0.011f, 0.085f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(e.value == 1 && k % 3 == 0 ? 0xFF3A3A : (k % 2 == 0 ? 0x52FFE8 : 0xE6FFFF), t.color);
        }
        if (e.value == 1 && !remotePlayer) {
            CameraKick k;
            k.start = time;
            k.duration = 0.34f;
            k.roll = degToRad(1.85f) * (rand01() < 0.5f ? -1.0f : 1.0f);
            k.fov = 0.038f;
            kicks_.push_back(k);
        }
        break;
    }
    case EventKind::SentryDeploy: {
        // Technician places sentry gun: brief bluish activation pulse + assembly sparks
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.18f;
        fl.pos = e.pos + Vec3{0.0f, 0.75f, 0.0f};
        fl.color[0] = 0.25f;
        fl.color[1] = 0.85f;
        fl.color[2] = 1.0f;
        fl.strength = 2.4f;
        fl.radius = 6.5f;
        lights_.push_back(fl);
        for (int k = 0; k < 8; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.18f, 0.36f);
            t.pos = e.pos + Vec3{0.0f, 0.55f, 0.0f};
            t.vel = randDir() * randRange(2.2f, 5.5f) + Vec3{0.0f, 1.2f, 0.0f};
            t.drag = 1.6f;
            t.gravity = GRAVITY;
            t.shape = {0.008f, 0.008f, 0.042f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0x54E8FFu : 0xFFAE38u, t.color);
        }
        break;
    }
    case EventKind::SentryLock: {
        // Lock-on flash on sentry (extra bright red on aggro priority after drone kill)
        FlashLight fl;
        fl.start = time;
        fl.duration = e.value == 1 ? 0.25f : 0.14f;
        fl.pos = e.pos + Vec3{0.0f, SENTRY_HEIGHT, 0.0f};
        fl.color[0] = 1.0f;
        fl.color[1] = e.value == 1 ? 0.12f : 0.24f;
        fl.color[2] = 0.08f;
        fl.strength = e.value == 1 ? 3.4f : 1.8f;
        fl.radius = e.value == 1 ? 8.5f : 5.5f;
        lights_.push_back(fl);
        break;
    }
    case EventKind::SentryShot: {
        // Sentry gun fires: strong muzzle flash + sparks
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.075f;
        fl.pos = e.pos;
        fl.color[0] = 1.0f;
        fl.color[1] = 0.62f;
        fl.color[2] = 0.20f;
        fl.strength = 2.4f;
        fl.radius = 8.0f;
        lights_.push_back(fl);
        for (int k = 0; k < 3; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.10f, 0.22f);
            t.pos = e.pos;
            t.vel = randDir() * randRange(2.8f, 6.2f);
            t.drag = 1.8f;
            t.gravity = GRAVITY;
            t.shape = {0.006f, 0.006f, 0.036f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFD472u : 0xFF7A28u, t.color);
        }
        break;
    }
    case EventKind::DroneExplosion: {
        // Technician shield drone explodes above him: electric cyan fire burst + metal debris + sparks.
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.36f;
        fl.pos = e.pos;
        fl.color[0] = 0.38f;
        fl.color[1] = 0.88f;
        fl.color[2] = 1.0f;
        fl.strength = 5.4f;
        fl.radius = 13.0f;
        lights_.push_back(fl);
        spawnExplosion(world, e.pos, 3.6f, EXPLOSION_DRONE, time);
        for (int k = 0; k < 24; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.28f, 0.68f);
            t.pos = e.pos;
            t.vel = randDir() * randRange(4.5f, 12.0f);
            t.drag = 1.4f;
            t.gravity = GRAVITY * 0.7f;
            t.shape = {0.011f, 0.011f, 0.072f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.65f ? 0x42F2FFu : 0xFFA838u, t.color);
        }
        break;
    }
    case EventKind::EmpExplosion: {
        // EMP grenade detonates: large electric cyan-blue pulse ring + crackling arcs + camera shake.
        const float rad = std::clamp(e.strength > 0.5f ? e.strength : 6.0f, 3.0f, 12.0f);
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.42f;
        fl.pos = e.pos + Vec3{0.0f, 0.5f, 0.0f};
        fl.color[0] = 0.25f;
        fl.color[1] = 0.80f;
        fl.color[2] = 1.0f;
        fl.strength = 6.2f;
        fl.radius = std::max(rad * 2.4f, 14.0f);
        lights_.push_back(fl);

        // Glowing blue EMP core sphere (dissipates rapidly outward)
        {
            Plume& k = newFire(time);
            k.duration = 0.30f;
            k.pos = e.pos + Vec3{0.0f, 0.35f, 0.0f};
            k.r0 = 0.45f;
            k.r1 = rad * 0.85f;
            k.growth = 3.2f;
            k.shape = {1.0f, 0.55f, 1.0f};
            linearFrom(0x88F4FF, k.color0);
            linearFrom(0x1C6EFF, k.color1);
            k.density = 1.8f;
            k.emissive0 = 1.0f;
            k.emissive1 = 0.8f;
            k.additive = 0.85f;
            k.noise = 0.35f;
            k.fadeIn = 0.02f;
            k.fadeOut = 0.75f;
        }
        // Rapidly expanding ring of 28 electric EMP spark streaks.
        for (int i = 0; i < 28; ++i) {
            const float w = static_cast<float>(i) * (2.0f * PI / 28.0f) + randRange(-0.08f, 0.08f);
            const Vec3 rDir{std::cos(w), randRange(0.05f, 0.35f), std::sin(w)};
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.28f, 0.52f);
            t.pos = e.pos + Vec3{0.0f, 0.28f, 0.0f};
            t.vel = normalized(rDir) * (rad * randRange(2.2f, 3.4f));
            t.drag = 2.6f;
            t.gravity = 1.5f;
            t.shape = {0.016f, 0.016f, 0.14f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(i % 2 == 0 ? 0x52F0FFu : 0x3A86FFu, t.color);
        }
        // Upward-shooting electric discharge sparks
        for (int i = 0; i < 14; ++i) {
            Particle& t = particles_.emplace_back();
            t.start = time + static_cast<double>(randRange(0.0f, 0.08f));
            t.duration = randRange(0.32f, 0.70f);
            t.pos = e.pos + Vec3{randRange(-0.5f, 0.5f), 0.25f, randRange(-0.5f, 0.5f)};
            t.vel = {randRange(-2.5f, 2.5f), randRange(4.0f, 9.5f), randRange(-2.5f, 2.5f)};
            t.drag = 1.8f;
            t.gravity = GRAVITY * 0.5f;
            t.shape = {0.012f, 0.012f, 0.09f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xB6F8FFu : 0x36D4FFu, t.color);
        }
        const PlayerState& player = world.state().game.player;
        if (!player.dead) {
            const float d = length(e.pos - (player.pos + Vec3{0.0f, 1.4f, 0.0f}));
            const float n = std::clamp(1.0f - d / (rad * 2.2f + 4.0f), 0.0f, 1.0f);
            if (n > 0.0f) {
                const bool inRadius = d <= rad + 1.5f;
                CameraShake st;
                st.start = time;
                st.strength = inRadius ? 0.85f : (0.55f * n * n);
                for (float& p : st.phase) p = randRange(0.0f, 6.2832f);
                shakes_.push_back(st);
                if (inRadius) {
                    CameraKick k;
                    k.start = time;
                    k.duration = 0.24f;
                    k.roll = 0.032f;
                    k.fov = 0.030f;
                    kicks_.push_back(k);
                }
            }
        }
        break;
    }
    default: break;
    }
}

void Effects::trackJuggernauts(const World& world, double startTime, double endTime) {
    if (!hasGameRules(world.scene())) return;
    const GameState& gs = world.state().game;
    const std::vector<SoldierState>& soldiers = gs.soldiers;
    if (juggernauts_.size() != soldiers.size()) juggernauts_.resize(soldiers.size());
    const float dt = static_cast<float>(TICK_DURATION);
    const Vec3 playerPos = gs.player.pos;
    for (std::size_t i = 0; i < soldiers.size(); ++i) {
        const SoldierState& g = soldiers[i];
        JuggernautEffect& je = juggernauts_[i];
        if (g.type != EnemyType::Juggernaut) {
            je = JuggernautEffect{};
            continue;
        }
        je.spinupCooldown = std::max(je.spinupCooldown - dt, 0.0f);
        je.steamRem = std::max(je.steamRem - dt, 0.0f);
        if (!g.alive) {
            // Short-circuit sparks & dark smoke when a Juggernaut finally falls.
            if (je.wasAlive) {
                const Vec3 headPos = g.figure.pos + Vec3{0.0f, 1.85f, 0.0f};
                for (int k = 0; k < 14; ++k) {
                    Particle& t = particles_.emplace_back();
                    t.start = startTime;
                    t.duration = randRange(0.22f, 0.55f);
                    t.pos = headPos;
                    t.vel = randDir() * randRange(2.5f, 6.5f) + Vec3{0.0f, 1.6f, 0.0f};
                    t.drag = 1.4f;
                    t.gravity = GRAVITY;
                    t.shape = {0.008f, 0.008f, 0.05f};
                    t.kind = InstanceKind::Emissive;
                    t.style = 2;
                    linearFrom(rand01() < 0.55f ? 0xFF3A1E : 0xFFC05C, t.color);
                }
            }
            je = JuggernautEffect{};
            continue;
        }

        const Vec3 headPos = g.figure.pos + Vec3{0.0f, 1.88f, 0.0f};
        const float dist = length(g.figure.pos - playerPos);

        // 1. Grim war horn once on first engagement or when the colossus gets dangerously close.
        if (!je.hornPlayed && (g.figure.aim > 0.30f || dist < 28.0f)) {
            je.hornPlayed = true;
            EffectSound horn;
            horn.sound = SoundId::JuggernautHorn;
            horn.pos = headPos;
            horn.volume = 0.90f;
            horn.pitch = 0.96f + 0.08f * soundRand01();
            sounds_.push_back(horn);
        }

        // 2. Minigun spinup warning & revving up as soon as he enters the spinup phase (>= 0.58).
        if (g.figure.aim >= 0.58f && je.lastStop < 0.58f && je.spinupCooldown <= 0.0f) {
            je.spinupCooldown = 1.2f;
            EffectSound spinup;
            spinup.sound = SoundId::JuggernautSpinup;
            spinup.pos = g.figure.pos + Vec3{0.0f, 1.35f, 0.0f};
            spinup.volume = 0.95f;
            spinup.pitch = 0.97f + 0.06f * soundRand01();
            sounds_.push_back(spinup);
        }

        // 3. After sustained fire, steam hisses from the glowing minigun barrels.
        if (je.lastStop >= 0.92f && g.figure.aim < 0.60f) {
            je.steamRem = 2.0f;
        }
        if (je.steamRem > 0.0f && rand01() < 0.35f) {
            const Vec3 forward{std::sin(g.figure.yaw), 0.0f, std::cos(g.figure.yaw)};
            const Vec3 right{-forward.z, 0.0f, forward.x};
            Plume& w = newFire(startTime + static_cast<double>(randRange(0.0f, dt)));
            w.duration = randRange(0.55f, 0.95f);
            w.pos = g.figure.pos + Vec3{0.0f, 1.28f, 0.0f} + forward * 0.95f + right * 0.16f;
            w.vel = {randRange(-0.2f, 0.2f), randRange(0.6f, 1.1f), randRange(-0.2f, 0.2f)};
            w.drag = 1.6f;
            w.buoyancy = 0.45f;
            w.r0 = 0.05f;
            w.r1 = 0.22f;
            w.growth = 1.4f;
            linearFrom(0xCFCBC4, w.color0);
            linearFrom(0x908C86, w.color1);
            w.density = 0.35f * std::min(je.steamRem, 1.0f);
            w.noise = 0.85f;
            w.fadeIn = 0.12f;
            w.fadeOut = 0.65f;
            w.spin = randRange(0.0f, 6.28f);
        }

        // 4. Menacing pulsing red warning light around visor & chest (casts eerie red light on walls/crates).
        if (dist < 36.0f) {
            const float pulse = 0.78f + 0.22f * std::sin(static_cast<float>(endTime) * 5.2f + 1.9f * static_cast<float>(i));
            const float activeBoost = g.figure.aim >= 0.58f ? 1.35f : 1.0f;
            FlashLight aura;
            aura.start = startTime;
            aura.duration = 0.036f; // cleanly bridges the time until the next tick
            aura.pos = headPos + Vec3{std::sin(g.figure.yaw) * 0.28f, -0.08f, std::cos(g.figure.yaw) * 0.28f};
            aura.color[0] = 1.0f;
            aura.color[1] = 0.10f;
            aura.color[2] = 0.05f;
            aura.strength = 1.15f * pulse * activeBoost;
            aura.radius = 4.6f;
            lights_.push_back(aura);
        }

        je.wasAlive = true;
        je.lastStop = g.figure.aim;
    }
}

void Effects::trackBosses(const World& world, double startTime, double endTime) {
    (void)endTime;
    if (!hasGameRules(world.scene())) return;
    const GameState& gs = world.state().game;
    const float dt = static_cast<float>(TICK_DURATION);

    // 1. Living Phase-1 bosses: smoking destroyed Pyro tank + Technician drone sparks
    for (const SoldierState& g : gs.soldiers) {
        if (!g.alive) continue;
        if (g.type == EnemyType::Pyro && !g.tankIntact) {
            // Destroyed back tank emits continuous dark smoke + occasional ember sparks.
            const PyroTankGeometry tg = computePyroTank(g.figure);
            if (rand01() < 0.42f) {
                Plume& w = newSmoke(startTime + static_cast<double>(randRange(0.0f, dt)));
                w.duration = randRange(0.95f, 1.55f);
                w.pos = tg.center + Vec3{randRange(-0.12f, 0.12f), 0.10f, randRange(-0.12f, 0.12f)};
                w.vel = {randRange(-0.25f, 0.25f), randRange(0.85f, 1.45f), randRange(-0.25f, 0.25f)};
                w.drag = 1.2f;
                w.buoyancy = 0.25f;
                w.r0 = 0.08f;
                w.r1 = randRange(0.32f, 0.48f);
                w.growth = 1.5f;
                linearFrom(0x1E1B1A, w.color0);
                linearFrom(0x4E4A46, w.color1);
                w.density = 0.65f;
                w.noise = 0.85f;
                w.fadeIn = 0.10f;
                w.fadeOut = 0.65f;
                w.spin = randRange(0.0f, 6.28f);
            }
            if (rand01() < 0.24f) {
                Particle& spark = particles_.emplace_back();
                spark.start = startTime + static_cast<double>(randRange(0.0f, dt));
                spark.duration = randRange(0.22f, 0.48f);
                spark.pos = tg.center;
                spark.vel = randDir() * randRange(1.4f, 3.8f) + Vec3{0.0f, 1.0f, 0.0f};
                spark.drag = 1.4f;
                spark.gravity = GRAVITY * 0.7f;
                spark.shape = {0.008f, 0.008f, 0.036f};
                spark.kind = InstanceKind::Emissive;
                spark.style = 2;
                linearFrom(rand01() < 0.5f ? 0xFF8C24u : 0xFFE070u, spark.color);
            }
        } else if (g.type == EnemyType::Technician && g.droneActive) {
            // Damaged shield drone sprays electric sparks; active shield field spawns fine cyan particles.
            const DroneGeometry dg = computeTechnicianDrone(g.figure);
            const float sparkChance = g.droneHpFraction < 0.50f ? 0.40f : (g.shieldFieldActive ? 0.14f : 0.0f);
            if (rand01() < sparkChance) {
                Particle& spark = particles_.emplace_back();
                spark.start = startTime + static_cast<double>(randRange(0.0f, dt));
                spark.duration = randRange(0.18f, 0.40f);
                spark.pos = dg.center + Vec3{randRange(-0.14f, 0.14f), randRange(-0.08f, 0.08f), randRange(-0.14f, 0.14f)};
                spark.vel = randDir() * randRange(1.0f, 2.8f);
                spark.drag = 2.4f;
                spark.gravity = g.droneHpFraction < 0.50f ? GRAVITY * 0.6f : -0.4f;
                spark.shape = {0.007f, 0.007f, 0.034f};
                spark.kind = InstanceKind::Emissive;
                spark.style = 2;
                linearFrom(g.droneHpFraction < 0.50f && rand01() < 0.45f ? 0xFFA232u : 0x38ECFFu, spark.color);
            }
        }
    }

    // 2. Heavily damaged sentry guns visibly smoke & spark
    for (const SentryState& sg : gs.sentries) {
        const float hpRatio = sg.healthMax > 0.0f ? (sg.health / sg.healthMax) : 1.0f;
        if (hpRatio >= 0.45f) continue;
        if (rand01() < 0.28f) {
            Plume& w = newSmoke(startTime + static_cast<double>(randRange(0.0f, dt)));
            w.duration = randRange(0.75f, 1.25f);
            w.pos = sg.pos + Vec3{randRange(-0.10f, 0.10f), SENTRY_MUZZLE_HEIGHT + 0.06f, randRange(-0.10f, 0.10f)};
            w.vel = {randRange(-0.2f, 0.2f), randRange(0.7f, 1.2f), randRange(-0.2f, 0.2f)};
            w.drag = 1.4f;
            w.buoyancy = 0.25f;
            w.r0 = 0.06f;
            w.r1 = 0.26f;
            w.growth = 1.5f;
            linearFrom(0x282624, w.color0);
            linearFrom(0x5A5652, w.color1);
            w.density = 0.50f;
            w.noise = 0.8f;
            w.fadeIn = 0.10f;
            w.fadeOut = 0.65f;
            w.spin = randRange(0.0f, 6.28f);
        }
        if (rand01() < 0.20f) {
            Particle& t = particles_.emplace_back();
            t.start = startTime + static_cast<double>(randRange(0.0f, dt));
            t.duration = randRange(0.16f, 0.36f);
            t.pos = sg.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f};
            t.vel = randDir() * randRange(1.8f, 4.2f) + Vec3{0.0f, 0.8f, 0.0f};
            t.drag = 1.8f;
            t.gravity = GRAVITY;
            t.shape = {0.007f, 0.007f, 0.036f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFB84Cu : 0x52E6FFu, t.color);
        }
    }

    // 3. Flying EMP grenades & Phantom shurikens emit fine sparks
    for (const Grenade& g : gs.grenades) {
        if (g.kind == GRENADE_SHURIKEN) {
            if (rand01() < 0.35f) {
                Particle& t = particles_.emplace_back();
                t.start = startTime + static_cast<double>(randRange(0.0f, dt));
                t.duration = randRange(0.08f, 0.18f);
                t.pos = g.pos;
                t.vel = randDir() * randRange(0.8f, 2.2f);
                t.drag = 2.8f;
                t.gravity = 0.8f;
                t.shape = {0.005f, 0.005f, 0.032f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(rand01() < 0.5f ? 0x86F4FFu : 0xE2FCFFu, t.color);
            }
            continue;
        }
        if (g.kind != GRENADE_EMP) continue;
        if (rand01() < 0.55f) {
            Particle& t = particles_.emplace_back();
            t.start = startTime + static_cast<double>(randRange(0.0f, dt));
            t.duration = randRange(0.12f, 0.26f);
            t.pos = g.pos;
            t.vel = randDir() * randRange(1.2f, 3.2f);
            t.drag = 2.6f;
            t.gravity = 1.5f;
            t.shape = {0.007f, 0.007f, 0.038f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0x4CEEFFu : 0xA8F6FFu, t.color);
        }
    }

    // 4. Phase 2 BIG BOSS (Commander VEX): smoke/sparks on blown-off modules, overdrive embers & napalm sparks
    if (gs.vex.active) {
        if (gs.vex.soldierIndex >= 0 && static_cast<std::size_t>(gs.vex.soldierIndex) < gs.soldiers.size()) {
            const SoldierState& vex = gs.soldiers[static_cast<std::size_t>(gs.vex.soldierIndex)];
            if (vex.alive && vex.type == EnemyType::CommanderVex) {
                const float vScale = std::clamp(std::max(1.0f, vex.figure.bulk), 1.0f, VEX_SCALE_MAX);
                const float rSk = 0.55f + 0.45f * vScale;
                auto moduleSmoke = [&](Vec3 pos, bool cyan) {
                    if (rand01() < 0.30f) {
                        Plume& w = newSmoke(startTime + static_cast<double>(randRange(0.0f, dt)));
                        w.duration = randRange(0.85f, 1.45f);
                        w.pos = pos;
                        w.vel = {randRange(-0.28f, 0.28f), randRange(0.9f, 1.6f), randRange(-0.28f, 0.28f)};
                        w.drag = 1.3f;
                        w.buoyancy = 0.25f;
                        w.r0 = 0.07f * rSk;
                        w.r1 = randRange(0.28f, 0.46f) * rSk;
                        w.growth = 1.5f;
                        linearFrom(0x1E1B1A, w.color0);
                        linearFrom(0x524E4A, w.color1);
                        w.density = 0.55f;
                        w.noise = 0.85f;
                        w.fadeIn = 0.10f;
                        w.fadeOut = 0.65f;
                        w.spin = randRange(0.0f, 6.28f);
                    }
                    if (rand01() < 0.22f) {
                        Particle& t = particles_.emplace_back();
                        t.start = startTime + static_cast<double>(randRange(0.0f, dt));
                        t.duration = randRange(0.20f, 0.44f);
                        t.pos = pos;
                        t.vel = randDir() * randRange(1.6f, 4.4f) + Vec3{0.0f, 1.0f, 0.0f};
                        t.drag = 1.6f;
                        t.gravity = GRAVITY * 0.7f;
                        t.shape = {0.010f * rSk, 0.010f * rSk, 0.052f * rSk};
                        t.kind = InstanceKind::Emissive;
                        t.style = 2;
                        linearFrom(cyan ? 0x3CEEFFu : 0xFF8C24u, t.color);
                    }
                };
                if ((gs.vex.moduleMask & 0x01u) == 0u) moduleSmoke(computeVexRocketPod(vex.figure).center, false);
                if ((gs.vex.moduleMask & 0x02u) == 0u) moduleSmoke(computeVexEnergyModule(vex.figure, true).center, true);
                if ((gs.vex.moduleMask & 0x04u) == 0u) moduleSmoke(computeVexEnergyModule(vex.figure, false).center, true);

                // Phase 3 Overdrive: glowing heat embers continuously rise from the exo-suit
                if ((gs.vex.overheated || gs.vex.phase >= 3) && rand01() < 0.55f) {
                    Particle& t = particles_.emplace_back();
                    t.start = startTime + static_cast<double>(randRange(0.0f, dt));
                    t.duration = randRange(0.50f, 1.05f);
                    t.pos = vex.figure.pos + Vec3{randRange(-0.42f * vScale, 0.42f * vScale),
                                                  randRange(0.85f * vScale, 1.95f * vScale),
                                                  randRange(-0.42f * vScale, 0.42f * vScale)};
                    t.vel = {randRange(-0.8f, 0.8f), randRange(1.8f, 3.6f), randRange(-0.8f, 0.8f)};
                    t.drag = 1.4f;
                    t.gravity = -0.35f;
                    t.shape = {0.012f * rSk, 0.012f * rSk, 0.038f * rSk};
                    t.kind = InstanceKind::Emissive;
                    t.style = 2;
                    linearFrom(rand01() < 0.5f ? 0xFF2810u : 0xFFAA30u, t.color);
                }
            }
        }
        // Burning napalm fire line: continuously rising ember sparks along the line
        if (gs.vex.napalmActive && rand01() < 0.75f) {
            const float u = rand01();
            const Vec3 p = lerp(gs.vex.napalmStart, gs.vex.napalmEnd, u) +
                           Vec3{randRange(-0.45f, 0.45f), 0.22f, randRange(-0.45f, 0.45f)};
            Particle& ember = particles_.emplace_back();
            ember.start = startTime + static_cast<double>(randRange(0.0f, dt));
            ember.duration = randRange(0.50f, 1.05f);
            ember.pos = p;
            ember.vel = {randRange(-0.9f, 0.9f), randRange(1.8f, 3.8f), randRange(-0.9f, 0.9f)};
            ember.drag = 1.5f;
            ember.gravity = -0.40f;
            ember.shape = {0.012f, 0.012f, 0.028f};
            ember.kind = InstanceKind::Emissive;
            ember.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFD464u : 0xFF5A14u, ember.color);
        }
    }
}

} // namespace milly
