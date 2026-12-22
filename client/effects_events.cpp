// Effects: process() dispatches tick events to event groups; plus smaller groups and per-tick work
// (XP chain, magazine drop, impact sounds, whizz/falls, cleanup).
#include "client/effects.h"

#include "client/color.h"
#include "client/effects_internal.h"
#include "client/scene_frame.h"
#include "client/settings.h"
#include "core/event.h"
#include "core/figures.h"
#include "core/fortress.h"
#include "core/tick.h"
#include "core/world.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace effects_internal;

void Effects::process(const World& world, const Settings& settings, float aspectRatio, int ownSlot) {
    sounds_.clear();
    const double endTime = static_cast<double>(world.state().tick) * TICK_DURATION;
    const double startTime = endTime - TICK_DURATION;

    for (const Event& e : world.events()) {
        const double time = startTime + static_cast<double>(e.delay);
        const bool remotePlayer = ownSlot >= 0 && e.player >= 0 && e.player != ownSlot;
        switch (e.kind) {
        case EventKind::Impact: spawnImpact(world, e.pos, e.normal, e.direction, e.strength, false, time); break;
        case EventKind::ExitHole: spawnImpact(world, e.pos, e.normal, e.direction, e.strength, true, time); break;
        case EventKind::Explosion:
            if (e.value == EXPLOSION_FORBIDDEN_MINIGUN) {
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.14f;
                fl.pos = e.pos;
                fl.color[0] = 1.0f;
                fl.color[1] = 0.78f;
                fl.color[2] = 0.22f;
                fl.strength = 4.2f;
                fl.radius = 6.5f;
                lights_.push_back(fl);
                for (int i = 0; i < 8; ++i) {
                    Particle& t = particles_.emplace_back();
                    t.start = time;
                    t.duration = randRange(0.14f, 0.26f);
                    t.pos = e.pos;
                    t.vel = randDir() * randRange(4.0f, 9.5f);
                    t.vel.y = std::fabs(t.vel.y) + 1.5f;
                    t.drag = 3.0f;
                    t.gravity = 7.0f;
                    t.shape = {0.014f, 0.014f, 0.10f};
                    t.kind = InstanceKind::Emissive;
                    t.style = 2;
                    linearFrom((i % 2 == 0) ? 0xFFE46Au : 0xFF9824u, t.color);
                }
            } else {
                spawnExplosion(world, e.pos, e.strength, e.value, time);
            }
            break;
        // Kicks on headshot kill, sniper kill, and own damage; plate break for HUD.
        case EventKind::Kill:
        case EventKind::Medal:
        case EventKind::PlayerDamage:
            processKickEvent(world, e, time, remotePlayer);
            break;
        case EventKind::PlateBreak: plateBreakTime_ = time; break;
        case EventKind::FireModeSwitch:
            if (!remotePlayer) fireModeSwitchTime_ = time;
            break;
        case EventKind::WeaponDraw:
            if (!remotePlayer) fireModeSwitchTime_ = -100.0;
            break;
        case EventKind::ReloadStart:
            if (!remotePlayer) {
                reloadIsAkimbo_ = (e.value & EVENT_RELOAD_AKIMBO) != 0;
                reloadAkimboMask_ = static_cast<std::uint8_t>(e.value & (EVENT_RELOAD_RIGHT | EVENT_RELOAD_LEFT));
                if (actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Browning725) && hasGameRules(world.scene()) &&
                    !world.state().game.weapon.underbarrelActive) {
                    // Break-action ejector kicks 1 (tactical) or 2 (empty / double salvo) spent red 12ga hulls out
                    // right as the barrels snap open (~0.34 s into reload).
                    const bool twoShells = world.state().game.weapon.ammo <= 0;
                    spawnCasing(world, e.weapon, settings, aspectRatio, time + 0.34);
                    if (twoShells) spawnCasing(world, e.weapon, settings, aspectRatio, time + 0.40);
                }
            }
            break;
        case EventKind::Shot:
        case EventKind::ShotSuppressed:
        case EventKind::ShotgunShot:
            processShotEvent(world, e, settings, aspectRatio, time, remotePlayer);
            break;
        case EventKind::EnemyLmg:
        case EventKind::EnemyStepHeavy:
        case EventKind::EnemySniper:
        case EventKind::EnemyShot:
            processEnemyShotEvent(world, e, time);
            break;
        case EventKind::Pump:
            // Chambering from empty (value 1) pumps without ejecting a casing.
            if (!remotePlayer && e.value != 1) {
                const bool isKar = actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Kar98k);
                const bool isSniper = actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Sniper);
                const int k = isKar      ? static_cast<int>(WeaponClass::Kar98k)
                              : isSniper ? static_cast<int>(WeaponClass::Sniper)
                                         : static_cast<int>(WeaponClass::Shotgun);
                // Bolt-action rifles: casing ejects when the bolt is pulled rearward (~0.26-0.30 s later).
                const double ejectDelay = isKar ? 0.26 : (isSniper ? 0.30 : 0.0);
                spawnCasing(world, k, settings, aspectRatio, time + ejectDelay);
            }
            break;
        case EventKind::EnemyHit:
            spawnEnemyHit(world, e.pos, e.direction, e.strength, e.value, settings.blood, time);
            break;
        case EventKind::MolotovBreak:
        case EventKind::RocketLaunch:
            processMolotovRocketEvent(world, e, time);
            break;
        // --- Phase 1 Bosses: Pyro, Phantom, Technician ---
        case EventKind::PyroFlame:
        case EventKind::PyroTankExplosion:
        case EventKind::EnemyDmr:
        case EventKind::PhantomShurikenThrow:
        case EventKind::PhantomTeleport:
        case EventKind::PhantomKatanaDraw:
        case EventKind::PhantomKatanaSlash:
        case EventKind::SentryDeploy:
        case EventKind::SentryLock:
        case EventKind::SentryShot:
        case EventKind::DroneExplosion:
        case EventKind::EmpExplosion:
            processBossEvent(world, e, time, remotePlayer);
            break;
        case EventKind::CryoBurst: {
            // Cryo / Concussion frost blast: icy cyan shockwave + cold flash light + crystalline shards & mist!
            const float rad = std::clamp(e.strength > 0.5f ? e.strength : 7.0f, 3.0f, 12.0f);
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.45f;
            fl.pos = e.pos + Vec3{0.0f, 0.5f, 0.0f};
            fl.color[0] = 0.45f;
            fl.color[1] = 0.90f;
            fl.color[2] = 1.0f;
            fl.strength = 5.4f;
            fl.radius = std::max(rad * 2.2f, 12.0f);
            lights_.push_back(fl);

            {
                Plume& k = newFire(time);
                k.duration = 0.42f;
                k.pos = e.pos + Vec3{0.0f, 0.35f, 0.0f};
                k.r0 = 0.45f;
                k.r1 = rad * 0.88f;
                k.growth = 2.8f;
                k.shape = {1.0f, 0.50f, 1.0f};
                linearFrom(0xDFFAFF, k.color0);
                linearFrom(0x52D6FF, k.color1);
                k.density = 1.5f;
                k.emissive0 = 0.95f;
                k.emissive1 = 0.55f;
                k.additive = 0.72f;
                k.noise = 0.50f;
                k.fadeIn = 0.02f;
                k.fadeOut = 0.78f;
            }
            // Lingering cold frost mist puffs
            for (int i = 0; i < 10; ++i) {
                const float ang = static_cast<float>(i) * (2.0f * PI / 10.0f) + randRange(-0.2f, 0.2f);
                const float dist = randRange(0.25f, 0.72f) * rad;
                Plume& w = newSmoke(time + static_cast<double>(randRange(0.0f, 0.06f)));
                w.duration = randRange(1.6f, 2.5f);
                w.pos = e.pos + Vec3{std::cos(ang) * dist * 0.4f, randRange(0.2f, 0.65f), std::sin(ang) * dist * 0.4f};
                w.vel = {std::cos(ang) * randRange(1.4f, 3.2f), randRange(0.2f, 0.9f), std::sin(ang) * randRange(1.4f, 3.2f)};
                w.drag = 2.2f;
                w.buoyancy = -0.25f;
                w.r0 = 0.35f;
                w.r1 = randRange(1.3f, 2.0f);
                w.growth = 1.5f;
                linearFrom(0xC6F2FF, w.color0);
                linearFrom(0x7CCEF0, w.color1);
                w.density = 0.75f;
                w.emissive0 = 0.28f;
                w.emissive1 = 0.05f;
                w.noise = 0.75f;
                w.fadeIn = 0.08f;
                w.fadeOut = 0.65f;
                w.spin = randRange(0.0f, 6.28f);
            }
            // Crystalline ice shards radiating outward
            for (int i = 0; i < 32; ++i) {
                const float w = static_cast<float>(i) * (2.0f * PI / 32.0f) + randRange(-0.1f, 0.1f);
                const Vec3 rDir{std::cos(w), randRange(0.08f, 0.55f), std::sin(w)};
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.35f, 0.75f);
                t.pos = e.pos + Vec3{0.0f, 0.30f, 0.0f};
                t.vel = normalized(rDir) * (rad * randRange(1.4f, 2.5f));
                t.drag = 2.0f;
                t.gravity = GRAVITY * 0.55f;
                t.shape = {0.024f, 0.024f, 0.075f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(i % 2 == 0 ? 0xE6FCFFu : 0x60DCFFu, t.color);
            }
            break;
        }
        case EventKind::ThrowingKnifeStick: {
            // Crisp metallic spark / impact dust when throwing knife embeds in surface or hits target.
            for (int i = 0; i < 8; ++i) {
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.18f, 0.36f);
                t.pos = e.pos;
                t.vel = e.normal * randRange(1.2f, 3.2f) +
                        Vec3{randRange(-1.8f, 1.8f), randRange(0.4f, 2.2f), randRange(-1.8f, 1.8f)};
                t.drag = 2.4f;
                t.gravity = GRAVITY * 0.7f;
                t.shape = {0.010f, 0.010f, 0.045f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(i % 2 == 0 ? 0xFFE8B0u : 0xDCE8F4u, t.color);
            }
            break;
        }
        // --- Phase 2 BIG BOSS: Commander VEX ---
        case EventKind::VexLanding:
        case EventKind::VexPhaseChange:
        case EventKind::VexModuleDestroyed:
        case EventKind::VexExoJump:
        case EventKind::VexShieldBreak:
        case EventKind::VexFlare:
        case EventKind::VexRocketSalvo:
        case EventKind::VexDefeated:
            processVexEvent(world, e, time);
            break;
        // --- v3.0 Overdrive & Evacuation (M2) ---
        case EventKind::OverdriveEngaged:
            if (e.value == 1) {
                CameraShake st;
                st.start = time + 1.0; // synced with 1.0 s silence -> klaxon & bass drop
                st.strength = 0.72f;
                const float p0 = randRange(0.0f, 6.2832f);
                st.phase[0] = p0;
                st.phase[1] = p0 + 1.5708f;
                st.phase[2] = p0 + 0.7854f;
                shakes_.push_back(st);
                CameraKick r;
                r.start = time + 1.0;
                r.duration = 0.35f;
                r.roll = degToRad(0.95f) * (rand01() < 0.5f ? -1.0f : 1.0f);
                r.fov = 0.025f;
                kicks_.push_back(r);
            }
            break;
        case EventKind::MidWaveEventStart: {
            CameraKick r;
            r.start = time;
            r.duration = 0.28f;
            r.roll = degToRad(0.65f) * (rand01() < 0.5f ? -1.0f : 1.0f);
            r.fov = 0.022f;
            kicks_.push_back(r);
            break;
        }
        case EventKind::ChainReactionBlast: {
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.26f;
            fl.pos = e.pos;
            fl.color[0] = 1.0f;
            fl.color[1] = 0.72f;
            fl.color[2] = 0.22f;
            fl.strength = 4.6f;
            fl.radius = std::max(e.strength * 2.0f, 8.0f);
            lights_.push_back(fl);
            break;
        }
        case EventKind::ChainLightningArc: {
            // Jagged electric cyan-blue lightning segments between e.pos -> e.direction + target sparks.
            const Vec3 delta = e.direction - e.pos;
            const float segDist = length(delta);
            if (segDist > 0.05f) {
                const Vec3 dir = delta * (1.0f / segDist);
                Vec3 up{0.0f, 1.0f, 0.0f};
                if (std::abs(dot(dir, up)) > 0.92f) up = Vec3{1.0f, 0.0f, 0.0f};
                const Vec3 side = normalized(cross(dir, up));
                const Vec3 perp = normalized(cross(dir, side));
                constexpr int NODES = 6;
                Vec3 prevPt = e.pos;
                for (int n = 1; n <= NODES; ++n) {
                    const float u = static_cast<float>(n) / static_cast<float>(NODES);
                    Vec3 nextPt = lerp(e.pos, e.direction, u);
                    if (n < NODES) {
                        const float jitScale = std::min(0.32f, 0.08f * segDist);
                        nextPt += side * randRange(-jitScale, jitScale) + perp * randRange(-jitScale, jitScale);
                    }
                    const Vec3 sub = nextPt - prevPt;
                    const float subLen = std::max(length(sub), 0.05f);
                    Particle& bolt = particles_.emplace_back();
                    bolt.start = time;
                    bolt.duration = 0.28f;
                    bolt.pos = (prevPt + nextPt) * 0.5f;
                    bolt.vel = (sub * (1.0f / subLen)) * 0.01f; // orient streak along segment
                    bolt.drag = 0.0f;
                    bolt.gravity = 0.0f;
                    bolt.shape = {0.042f, 0.042f, subLen * 1.15f};
                    bolt.kind = InstanceKind::Emissive;
                    bolt.style = 2;
                    linearFrom((n % 2 == 0) ? 0x62F4FFu : 0x3C92FFu, bolt.color);
                    prevPt = nextPt;
                }
            }
            for (int k = 0; k < 6; ++k) {
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.16f, 0.30f);
                t.pos = e.direction;
                t.vel = {randRange(-3.2f, 3.2f), randRange(1.0f, 4.5f), randRange(-3.2f, 3.2f)};
                t.drag = 3.5f;
                t.gravity = 4.0f;
                t.shape = {0.015f, 0.015f, 0.10f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(rand01() < 0.5f ? 0x9EF9FFu : 0x3CC8FFu, t.color);
            }
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.22f;
            fl.pos = e.direction;
            fl.color[0] = 0.30f;
            fl.color[1] = 0.84f;
            fl.color[2] = 1.0f;
            fl.strength = 4.8f;
            fl.radius = 7.5f;
            lights_.push_back(fl);
            break;
        }
        case EventKind::UpgradeShockwave: {
            // value == 1: Emergency Nuke (gold/orange); value == 2: Medic Nova (emerald/cyan)
            const float rad = std::clamp(e.strength, 4.0f, 14.0f);
            const bool isMedic = (e.value == 2);
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.45f;
            fl.pos = e.pos + Vec3{0.0f, 0.6f, 0.0f};
            fl.color[0] = isMedic ? 0.28f : 1.0f;
            fl.color[1] = isMedic ? 0.96f : 0.72f;
            fl.color[2] = isMedic ? 0.64f : 0.22f;
            fl.strength = 6.5f;
            fl.radius = rad * 2.1f;
            lights_.push_back(fl);

            Plume& core = newFire(time);
            core.duration = 0.34f;
            core.pos = e.pos + Vec3{0.0f, 0.35f, 0.0f};
            core.r0 = 0.55f;
            core.r1 = rad * 0.75f;
            core.growth = 3.4f;
            core.shape = {1.0f, 0.45f, 1.0f};
            linearFrom(isMedic ? 0x6EF7B8u : 0xFFE164u, core.color0);
            linearFrom(isMedic ? 0x1FB6FFu : 0xFF7B1Cu, core.color1);
            core.density = 1.6f;
            core.emissive0 = 1.0f;
            core.emissive1 = 0.7f;
            core.additive = 0.85f;
            core.noise = 0.30f;
            core.fadeIn = 0.02f;
            core.fadeOut = 0.75f;

            for (int i = 0; i < 32; ++i) {
                const float w = static_cast<float>(i) * (2.0f * PI / 32.0f);
                const Vec3 rDir{std::cos(w), randRange(0.02f, 0.16f), std::sin(w)};
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.28f, 0.46f);
                t.pos = e.pos + Vec3{0.0f, 0.22f, 0.0f};
                t.vel = normalized(rDir) * (rad * randRange(2.1f, 3.0f));
                t.drag = 2.4f;
                t.gravity = 0.6f;
                t.shape = {0.020f, 0.020f, 0.18f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom(isMedic ? ((i % 2 == 0) ? 0x58F79Eu : 0x4CE6FFu) : ((i % 2 == 0) ? 0xFFDD4Au : 0xFF8C24u),
                           t.color);
            }
            if (!isMedic) {
                CameraKick r;
                r.start = time;
                r.duration = 0.26f;
                r.roll = degToRad(0.75f) * (rand01() < 0.5f ? -1.0f : 1.0f);
                r.fov = 0.03f;
                kicks_.push_back(r);
            }
            break;
        }
        case EventKind::FocusFireBlast: {
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.30f;
            fl.pos = e.pos;
            fl.color[0] = 1.0f;
            fl.color[1] = 0.42f;
            fl.color[2] = 0.85f;
            fl.strength = 5.0f;
            fl.radius = std::max(e.strength * 2.0f, 9.0f);
            lights_.push_back(fl);
            for (int i = 0; i < 20; ++i) {
                const float w = static_cast<float>(i) * (2.0f * PI / 20.0f);
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.22f, 0.40f);
                t.pos = e.pos;
                t.vel = Vec3{std::cos(w) * 6.5f, randRange(1.2f, 5.2f), std::sin(w) * 6.5f};
                t.drag = 2.5f;
                t.gravity = 4.0f;
                t.shape = {0.016f, 0.016f, 0.12f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                linearFrom((i % 2 == 0) ? 0xFF66D6u : 0xFFD95Au, t.color);
            }
            break;
        }
        case EventKind::MysteryCrateResult: {
            const auto oc = static_cast<MysteryOutcome>(e.value);
            const bool isTrick = (oc == MysteryOutcome::ClownTrap || oc == MysteryOutcome::AggroMagnet ||
                                  oc == MysteryOutcome::SelfishDeal || oc == MysteryOutcome::PeaShooter);
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.42f;
            fl.pos = e.pos + Vec3{0.0f, 0.9f, 0.0f};
            fl.color[0] = isTrick ? 0.95f : 1.0f;
            fl.color[1] = isTrick ? 0.25f : 0.80f;
            fl.color[2] = isTrick ? 0.88f : 0.24f;
            fl.strength = 5.5f;
            fl.radius = 10.0f;
            lights_.push_back(fl);
            for (int i = 0; i < 28; ++i) {
                const float w = static_cast<float>(i) * (2.0f * PI / 28.0f);
                Particle& t = particles_.emplace_back();
                t.start = time;
                t.duration = randRange(0.32f, 0.60f);
                t.pos = e.pos + Vec3{0.0f, 0.8f, 0.0f};
                t.vel = Vec3{std::cos(w) * randRange(3.5f, 7.5f), randRange(2.0f, 7.5f), std::sin(w) * randRange(3.5f, 7.5f)};
                t.drag = 2.4f;
                t.gravity = 7.5f;
                t.shape = {0.022f, 0.022f, 0.14f};
                t.kind = InstanceKind::Emissive;
                t.style = 2;
                const unsigned int col = isTrick ? ((i % 2 == 0) ? 0xFF42E6u : 0x72FF3Cu)
                                                 : ((i % 2 == 0) ? 0xFFE052u : 0x52FFAAu);
                linearFrom(col, t.color);
            }
            break;
        }
        case EventKind::DuelStart: {
            CameraKick kick;
            kick.start = time;
            kick.duration = 0.24f;
            kick.fov = 0.025f;
            kicks_.push_back(kick);
            break;
        }
        case EventKind::TacticalNukeDetonate: {
            CameraShake sh;
            sh.start = time;
            sh.strength = 1.0f;
            sh.phase[0] = randRange(0.0f, 20.0f);
            sh.phase[1] = randRange(0.0f, 20.0f);
            sh.phase[2] = randRange(0.0f, 20.0f);
            shakes_.push_back(sh);

            FlashLight fl;
            fl.start = time;
            fl.duration = 0.72f;
            fl.pos = e.pos + Vec3{0.0f, 2.2f, 0.0f};
            fl.color[0] = 1.0f;
            fl.color[1] = 0.82f;
            fl.color[2] = 0.42f;
            fl.strength = 12.0f;
            fl.radius = 28.0f;
            lights_.push_back(fl);

            Plume& fireball = newFire(time);
            fireball.duration = 0.95f;
            fireball.pos = e.pos + Vec3{0.0f, 1.0f, 0.0f};
            fireball.vel = {0.0f, 5.2f, 0.0f};
            fireball.r0 = 1.2f;
            fireball.r1 = 10.5f;
            fireball.growth = 2.6f;
            fireball.shape = {1.15f, 1.45f, 1.15f};
            linearFrom(0xFFE678u, fireball.color0);
            linearFrom(0xFF5418u, fireball.color1);
            fireball.density = 1.9f;
            fireball.emissive0 = 1.0f;
            fireball.emissive1 = 0.7f;
            fireball.additive = 0.85f;
            fireball.noise = 0.38f;
            fireball.fadeIn = 0.02f;
            fireball.fadeOut = 0.65f;

            for (int i = 0; i < 42; ++i) {
                const float w = static_cast<float>(i) * (2.0f * PI / 42.0f);
                Particle& p = particles_.emplace_back();
                p.start = time;
                p.duration = randRange(0.45f, 0.95f);
                p.pos = e.pos + Vec3{0.0f, 0.45f, 0.0f};
                const float radial = (i % 3 == 0) ? randRange(12.0f, 24.0f) : randRange(3.5f, 11.0f);
                const float up = (i % 3 == 0) ? randRange(1.2f, 4.5f) : randRange(8.0f, 19.0f);
                p.vel = Vec3{std::cos(w) * radial, up, std::sin(w) * radial};
                p.drag = 2.1f;
                p.gravity = (i % 3 == 0) ? 3.5f : 11.0f;
                p.shape = {0.06f, 0.06f, 0.34f};
                p.kind = InstanceKind::Emissive;
                p.style = 2;
                linearFrom((i % 2 == 0) ? 0xFFE678u : 0xFF6B24u, p.color);
            }
            for (int i = 0; i < 8; ++i) {
                const float w = static_cast<float>(i) * (2.0f * PI / 8.0f);
                Plume& sm = newSmoke(time);
                sm.duration = randRange(1.1f, 1.7f);
                sm.pos = e.pos + Vec3{std::cos(w) * 2.2f, 0.9f, std::sin(w) * 2.2f};
                sm.vel = Vec3{std::cos(w) * 3.8f, randRange(3.2f, 7.5f), std::sin(w) * 3.8f};
                sm.r0 = 1.4f;
                sm.r1 = 5.5f;
                sm.growth = 2.0f;
                linearFrom((i % 2 == 0) ? 0xFF9C3Cu : 0x48382Cu, sm.color0);
                linearFrom(0x28201Cu, sm.color1);
                sm.density = 0.85f;
                sm.fadeIn = 0.08f;
                sm.fadeOut = 0.65f;
            }
            break;
        }
        case EventKind::VexCannonShot: {
            FlashLight fl;
            fl.start = time;
            fl.duration = 0.08f;
            fl.pos = e.pos;
            fl.color[0] = 1.0f;
            fl.color[1] = 0.45f;
            fl.color[2] = 0.14f;
            fl.strength = 4.2f;
            fl.radius = 6.5f;
            lights_.push_back(fl);
            for (int i = 0; i < 6; ++i) {
                Particle& p = particles_.emplace_back();
                p.start = time;
                p.duration = randRange(0.10f, 0.18f);
                p.pos = e.pos;
                p.vel = e.direction * randRange(9.0f, 16.0f) +
                        Vec3{randRange(-2.5f, 2.5f), randRange(-2.5f, 2.5f), randRange(-2.5f, 2.5f)};
                p.drag = 4.5f;
                p.gravity = 2.0f;
                p.shape = {0.015f, 0.015f, 0.12f};
                p.kind = InstanceKind::Emissive;
                p.style = 2;
                linearFrom((i % 2 == 0) ? 0xFF7B20u : 0xFFE38Au, p.color);
            }
            break;
        }
        // --- v4.0 Operation Fortress: Structure Lifecycle Collapse/EMP & 14-Family / Heavy Cannon Firing VFX ---
        case EventKind::FortressPad: {
            const int action = (e.value >> 5) & 0x07;
            if (action == FORTRESS_PAD_EV_COLLAPSE) {
                // Heavy steel debris chunks, fiery smoke plume, sparks & local camera shake!
                const Vec3 center = e.pos + Vec3{0.0f, 0.85f, 0.0f};
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.55f;
                fl.pos = center + Vec3{0.0f, 0.45f, 0.0f};
                fl.color[0] = 1.0f;
                fl.color[1] = 0.52f;
                fl.color[2] = 0.14f;
                fl.strength = 7.8f;
                fl.radius = 18.0f;
                lights_.push_back(fl);

                for (int i = 0; i < 6; ++i) {
                    Plume& f = newFire(time + 0.015 * static_cast<double>(i));
                    f.duration = randRange(0.50f, 0.90f);
                    f.pos = center + Vec3{randRange(-0.7f, 0.7f), randRange(-0.2f, 0.6f), randRange(-0.7f, 0.7f)};
                    f.vel = {randRange(-2.8f, 2.8f), randRange(2.4f, 5.6f), randRange(-2.8f, 2.8f)};
                    f.drag = 2.8f;
                    f.buoyancy = 2.4f;
                    f.r0 = randRange(0.55f, 0.85f);
                    f.r1 = randRange(1.45f, 2.25f);
                    f.growth = 2.8f;
                    linearFrom(0xFFC24Au, f.color0);
                    linearFrom(0x6E1E0Au, f.color1);
                    f.density = 2.4f;
                    f.emissive0 = 1.0f;
                    f.emissive1 = 0.55f;
                    f.additive = 0.35f;
                    f.noise = 0.75f;
                    f.fadeIn = 0.03f;
                    f.fadeOut = 0.55f;
                }
                for (int i = 0; i < 8; ++i) {
                    Plume& sm = newSmoke(time + 0.08 + 0.03 * static_cast<double>(i));
                    sm.duration = randRange(3.2f, 5.2f);
                    sm.pos = center + Vec3{randRange(-0.9f, 0.9f), randRange(0.1f, 0.9f), randRange(-0.9f, 0.9f)};
                    sm.vel = {randRange(-1.4f, 1.4f), randRange(1.4f, 3.2f), randRange(-1.4f, 1.4f)};
                    sm.drag = 0.95f;
                    sm.buoyancy = 0.35f;
                    sm.r0 = randRange(0.55f, 0.85f);
                    sm.r1 = randRange(1.8f, 2.6f);
                    sm.growth = 1.6f;
                    linearFrom(0x1E1D1Cu, sm.color0);
                    linearFrom(0x4A4642u, sm.color1);
                    sm.density = 0.82f;
                    sm.noise = 0.85f;
                    sm.fadeIn = 0.08f;
                    sm.fadeOut = 0.62f;
                }
                // Tumbling armored steel girders & hazard plates
                for (int i = 0; i < 18; ++i) {
                    Vec3 dir = randDir();
                    dir.y = std::fabs(dir.y) * 0.9f + 0.35f;
                    dir = normalized(dir);
                    Particle& d = particles_.emplace_back();
                    d.start = time;
                    d.duration = randRange(1.4f, 2.4f);
                    d.pos = center + dir * 0.3f;
                    d.vel = dir * randRange(5.5f, 13.5f);
                    d.drag = 0.55f;
                    d.gravity = GRAVITY;
                    d.floorY = e.pos.y + 0.04f;
                    const float sz = randRange(0.08f, 0.18f);
                    d.shape = (i % 3 == 0) ? Vec3{1.9f * sz, 0.24f * sz, 1.3f * sz}
                                           : Vec3{1.1f * sz, 0.55f * sz, 0.85f * sz};
                    const unsigned int c = (i % 5 == 0) ? 0xE6B229u : ((i % 2 == 0) ? 0x3A434Eu : 0x707B88u);
                    linearFrom(c, d.color);
                    d.spin = randRange(0.0f, 6.28f);
                    d.spinSpeed = randRange(-14.0f, 14.0f);
                }
                // High-energy molten welding sparks
                for (int i = 0; i < 24; ++i) {
                    Vec3 dir = randDir();
                    dir.y = std::fabs(dir.y) * 0.85f + 0.15f;
                    Particle& sp = particles_.emplace_back();
                    sp.start = time;
                    sp.duration = randRange(0.45f, 0.95f);
                    sp.pos = center;
                    sp.vel = normalized(dir) * randRange(7.0f, 16.5f);
                    sp.drag = 1.1f;
                    sp.gravity = GRAVITY;
                    sp.floorY = e.pos.y + 0.02f;
                    sp.shape = {0.012f, 0.012f, 0.09f};
                    sp.kind = InstanceKind::Emissive;
                    sp.style = 2;
                    linearFrom((i % 2 == 0) ? 0xFFE688u : 0xFF8C24u, sp.color);
                }
                const PlayerState& player = world.state().game.player;
                if (!player.dead) {
                    const float d = length(center - (player.pos + Vec3{0.0f, 1.5f, 0.0f}));
                    const float n = std::clamp(1.0f - d / 26.0f, 0.0f, 1.0f);
                    if (n > 0.0f) {
                        CameraShake sh;
                        sh.start = time;
                        sh.strength = n * n * 0.92f;
                        for (float& ph : sh.phase) ph = randRange(0.0f, 6.2832f);
                        shakes_.push_back(sh);
                    }
                }
            } else if (action == FORTRESS_PAD_EV_EMP) {
                const Vec3 center = e.pos + Vec3{0.0f, 1.0f, 0.0f};
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.34f;
                fl.pos = center;
                fl.color[0] = 0.56f;
                fl.color[1] = 0.42f;
                fl.color[2] = 1.0f;
                fl.strength = 5.4f;
                fl.radius = 12.0f;
                lights_.push_back(fl);
                for (int i = 0; i < 18; ++i) {
                    Particle& sp = particles_.emplace_back();
                    sp.start = time;
                    sp.duration = randRange(0.22f, 0.48f);
                    sp.pos = center + Vec3{randRange(-0.5f, 0.5f), randRange(-0.4f, 0.6f), randRange(-0.5f, 0.5f)};
                    sp.vel = randDir() * randRange(3.5f, 9.5f);
                    sp.drag = 3.0f;
                    sp.gravity = 1.5f;
                    sp.shape = {0.016f, 0.016f, 0.14f};
                    sp.kind = InstanceKind::Emissive;
                    sp.style = 2;
                    linearFrom((i % 2 == 0) ? 0xA86BFFu : 0x52E4FFu, sp.color);
                }
            } else if (action == FORTRESS_PAD_EV_BUILD || action == FORTRESS_PAD_EV_UPGRADE ||
                       action == FORTRESS_PAD_EV_REPAIR) {
                const bool isRepair = (action == FORTRESS_PAD_EV_REPAIR);
                const bool isUpg = (action == FORTRESS_PAD_EV_UPGRADE);
                const unsigned int colA = isRepair ? 0x3EF28Eu : (isUpg ? 0xFFD24Cu : 0x46E2FFu);
                const unsigned int colB = isRepair ? 0xA6FFD0u : 0xFFFFFFu;
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.24f;
                fl.pos = e.pos + Vec3{0.0f, 1.0f, 0.0f};
                linearFrom(colA, fl.color);
                fl.strength = 3.6f;
                fl.radius = 9.0f;
                lights_.push_back(fl);
                for (int i = 0; i < 12; ++i) {
                    const float ang = static_cast<float>(i) * (2.0f * PI / 12.0f);
                    Particle& sp = particles_.emplace_back();
                    sp.start = time;
                    sp.duration = randRange(0.25f, 0.48f);
                    sp.pos = e.pos + Vec3{std::cos(ang) * 0.75f, 0.45f, std::sin(ang) * 0.75f};
                    sp.vel = Vec3{std::cos(ang) * randRange(1.2f, 3.0f), randRange(2.2f, 5.2f),
                                  std::sin(ang) * randRange(1.2f, 3.0f)};
                    sp.drag = 2.6f;
                    sp.gravity = 4.0f;
                    sp.shape = {0.014f, 0.014f, 0.08f};
                    sp.kind = InstanceKind::Emissive;
                    sp.style = 2;
                    linearFrom((i % 2 == 0) ? colA : colB, sp.color);
                }
            }
            break;
        }
        case EventKind::FortressTurretFire: {
            const auto kind = static_cast<StructureKind>((e.value >> 5) & 0x0F);
            const auto branch = static_cast<Tier3Branch>((e.value >> 9) & 0x03);
            const Vec3 dir = length(e.direction) > 0.05f ? normalized(e.direction) : Vec3{0.0f, 0.0f, 1.0f};

            if (kind == StructureKind::SiegeHowitzer) {
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.22f;
                fl.pos = e.pos;
                fl.color[0] = 1.0f;
                fl.color[1] = 0.62f;
                fl.color[2] = 0.18f;
                fl.strength = 7.2f;
                fl.radius = 18.0f;
                lights_.push_back(fl);
                for (int k = 0; k < 6; ++k) {
                    Plume& sm = newSmoke(time + 0.01 * static_cast<double>(k));
                    sm.duration = randRange(1.2f, 2.0f);
                    sm.pos = e.pos + dir * 0.35f + Vec3{randRange(-0.35f, 0.35f), randRange(-0.2f, 0.3f), randRange(-0.35f, 0.35f)};
                    sm.vel = dir * randRange(2.5f, 6.0f) + Vec3{randRange(-1.8f, 1.8f), randRange(0.5f, 2.0f), randRange(-1.8f, 1.8f)};
                    sm.drag = 2.4f;
                    sm.buoyancy = 0.45f;
                    sm.r0 = 0.32f;
                    sm.r1 = randRange(1.05f, 1.55f);
                    sm.growth = 2.0f;
                    linearFrom(0x8A847Cu, sm.color0);
                    linearFrom(0xC0BAB0u, sm.color1);
                    sm.density = 0.60f;
                    sm.noise = 0.80f;
                    sm.fadeIn = 0.04f;
                    sm.fadeOut = 0.65f;
                }
                for (int k = 0; k < 14; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.18f, 0.38f);
                    p.pos = e.pos;
                    p.vel = dir * randRange(10.0f, 20.0f) + randDir() * randRange(2.0f, 5.5f);
                    p.drag = 3.2f;
                    p.gravity = 5.0f;
                    p.shape = {0.018f, 0.018f, 0.16f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom((k % 2 == 0) ? 0xFFE484u : 0xFF741Cu, p.color);
                }
                const PlayerState& player = world.state().game.player;
                if (!player.dead) {
                    const float d = length(e.pos - (player.pos + Vec3{0.0f, 1.5f, 0.0f}));
                    const float n = std::clamp(1.0f - d / 16.0f, 0.0f, 1.0f);
                    if (n > 0.0f) {
                        CameraShake sh;
                        sh.start = time;
                        sh.strength = n * n * 0.48f;
                        for (float& ph : sh.phase) ph = randRange(0.0f, 6.2832f);
                        shakes_.push_back(sh);
                    }
                }
            } else if (kind == StructureKind::HeavyRailgun) {
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.24f;
                fl.pos = e.pos;
                fl.color[0] = 0.30f;
                fl.color[1] = 0.82f;
                fl.color[2] = 1.0f;
                fl.strength = 7.4f;
                fl.radius = 18.0f;
                lights_.push_back(fl);
                // High-energy electromagnetic plasma burst + streaking blue sparks along firing vector
                for (int k = 0; k < 16; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.16f, 0.36f);
                    p.pos = e.pos + dir * randRange(0.0f, 2.4f);
                    p.vel = dir * randRange(14.0f, 28.0f) + randDir() * randRange(1.2f, 4.2f);
                    p.drag = 3.6f;
                    p.gravity = 0.4f;
                    p.shape = {0.020f, 0.020f, 0.24f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom((k % 2 == 0) ? 0xDFF6FFu : 0x32C4FFu, p.color);
                }
            } else if (kind == StructureKind::MlrsLauncher) {
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.20f;
                fl.pos = e.pos;
                fl.color[0] = 1.0f;
                fl.color[1] = 0.56f;
                fl.color[2] = 0.16f;
                fl.strength = 6.2f;
                fl.radius = 15.0f;
                lights_.push_back(fl);
                for (int k = 0; k < 5; ++k) {
                    Plume& sm = newSmoke(time + 0.015 * static_cast<double>(k));
                    sm.duration = randRange(1.1f, 1.8f);
                    sm.pos = e.pos - dir * 0.6f + Vec3{randRange(-0.4f, 0.4f), randRange(-0.2f, 0.3f), randRange(-0.4f, 0.4f)};
                    sm.vel = dir * -randRange(3.5f, 7.5f) + Vec3{randRange(-1.2f, 1.2f), randRange(0.4f, 1.4f), randRange(-1.2f, 1.2f)};
                    sm.drag = 2.4f;
                    sm.buoyancy = 0.35f;
                    sm.r0 = 0.28f;
                    sm.r1 = randRange(0.95f, 1.45f);
                    sm.growth = 1.8f;
                    linearFrom(0xB8B2AAu, sm.color0);
                    linearFrom(0x706C66u, sm.color1);
                    sm.density = 0.62f;
                    sm.noise = 0.85f;
                    sm.fadeIn = 0.04f;
                    sm.fadeOut = 0.68f;
                }
                for (int k = 0; k < 12; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.15f, 0.34f);
                    p.pos = e.pos - dir * 0.4f;
                    p.vel = dir * -randRange(5.0f, 12.0f) + randDir() * 2.4f;
                    p.drag = 2.0f;
                    p.gravity = GRAVITY;
                    p.shape = {0.014f, 0.014f, 0.11f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom((k % 2 == 0) ? 0xFFE47Au : 0xFF6A18u, p.color);
                }
            } else if (kind == StructureKind::HeliosLaser) {
                const bool prism = (branch == Tier3Branch::PathB);
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.14f;
                fl.pos = e.pos;
                fl.color[0] = prism ? 0.55f : 1.0f;
                fl.color[1] = prism ? 0.92f : 0.85f;
                fl.color[2] = prism ? 1.0f : 0.32f;
                fl.strength = 5.4f;
                fl.radius = 14.0f;
                lights_.push_back(fl);
                for (int k = 0; k < 5; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.10f, 0.22f);
                    p.pos = e.pos;
                    p.vel = dir * randRange(8.0f, 16.0f) + randDir() * 2.2f;
                    p.drag = 3.5f;
                    p.gravity = 0.0f;
                    p.shape = {0.016f, 0.016f, 0.14f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom(prism ? ((k % 2 == 0) ? 0x62F4FFu : 0xFFE678u) : ((k % 2 == 0) ? 0xFFFBE0u : 0xFFCA38u),
                               p.color);
                }
            } else if (kind == StructureKind::CiwsPhalanx) {
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.07f;
                fl.pos = e.pos;
                fl.color[0] = 1.0f;
                fl.color[1] = 0.72f;
                fl.color[2] = 0.24f;
                fl.strength = 4.4f;
                fl.radius = 11.0f;
                lights_.push_back(fl);
                for (int k = 0; k < 5; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.08f, 0.16f);
                    p.pos = e.pos;
                    p.vel = dir * randRange(12.0f, 22.0f) + randDir() * 2.6f;
                    p.drag = 4.2f;
                    p.gravity = 1.8f;
                    p.shape = {0.014f, 0.014f, 0.13f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom((k % 2 == 0) ? 0xFFE680u : 0xFF8C24u, p.color);
                }
            } else if (kind == StructureKind::InfernoThrower) {
                const bool cryo = (branch == Tier3Branch::PathB);
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.12f;
                fl.pos = e.pos;
                fl.color[0] = cryo ? 0.42f : 1.0f;
                fl.color[1] = cryo ? 0.88f : 0.54f;
                fl.color[2] = cryo ? 1.0f : 0.14f;
                fl.strength = 3.8f;
                fl.radius = 9.0f;
                lights_.push_back(fl);
                for (int k = 0; k < 6; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.18f, 0.36f);
                    p.pos = e.pos;
                    p.vel = dir * randRange(6.5f, 13.0f) + randDir() * 1.8f;
                    p.drag = 3.2f;
                    p.gravity = cryo ? 0.8f : -1.2f;
                    p.shape = {0.024f, 0.024f, 0.09f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom(cryo ? ((k % 2 == 0) ? 0xDCF9FFu : 0x52DCFFu) : ((k % 2 == 0) ? 0xFFD45Cu : 0xFF6018u),
                               p.color);
                }
            } else if (kind == StructureKind::TeslaCoil) {
                const bool emp = (branch == Tier3Branch::PathB);
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.18f;
                fl.pos = e.pos;
                fl.color[0] = emp ? 0.62f : 0.32f;
                fl.color[1] = emp ? 0.45f : 0.86f;
                fl.color[2] = 1.0f;
                fl.strength = 5.0f;
                fl.radius = 12.0f;
                lights_.push_back(fl);
                for (int k = 0; k < 10; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.12f, 0.24f);
                    p.pos = e.pos;
                    p.vel = dir * randRange(4.0f, 10.0f) + randDir() * 4.0f;
                    p.drag = 3.4f;
                    p.gravity = 0.5f;
                    p.shape = {0.015f, 0.015f, 0.13f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom(emp ? 0xA86BFFu : 0x52EEFFu, p.color);
                }
            } else if (kind == StructureKind::FlakShotgunTurret) {
                const bool sonic = (branch == Tier3Branch::PathB);
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.12f;
                fl.pos = e.pos;
                fl.color[0] = sonic ? 0.50f : 1.0f;
                fl.color[1] = sonic ? 0.90f : 0.64f;
                fl.color[2] = sonic ? 1.0f : 0.20f;
                fl.strength = 4.6f;
                fl.radius = 11.0f;
                lights_.push_back(fl);
                for (int k = 0; k < 10; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.12f, 0.26f);
                    p.pos = e.pos;
                    p.vel = dir * randRange(8.5f, 15.0f) + randDir() * 3.4f;
                    p.drag = 3.6f;
                    p.gravity = sonic ? 0.4f : 3.5f;
                    p.shape = {0.016f, 0.016f, 0.12f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom(sonic ? 0x7CEBFFu : ((k % 2 == 0) ? 0xFFD868u : 0xFF681Cu), p.color);
                }
            } else {
                // TwinAutocannon, SniperTurret & Choke emitters
                const bool railSniper = (kind == StructureKind::SniperTurret && branch == Tier3Branch::PathB);
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.08f;
                fl.pos = e.pos;
                fl.color[0] = railSniper ? 0.38f : 1.0f;
                fl.color[1] = railSniper ? 0.84f : 0.72f;
                fl.color[2] = railSniper ? 1.0f : 0.26f;
                fl.strength = kind == StructureKind::SniperTurret ? 4.2f : 2.8f;
                fl.radius = 8.5f;
                lights_.push_back(fl);
                for (int k = 0; k < 4; ++k) {
                    Particle& p = particles_.emplace_back();
                    p.start = time;
                    p.duration = randRange(0.08f, 0.16f);
                    p.pos = e.pos;
                    p.vel = dir * randRange(8.0f, 15.0f) + randDir() * 2.0f;
                    p.drag = 4.0f;
                    p.gravity = 2.0f;
                    p.shape = {0.012f, 0.012f, 0.10f};
                    p.kind = InstanceKind::Emissive;
                    p.style = 2;
                    linearFrom(railSniper ? 0x5CE6FFu : 0xFFD878u, p.color);
                }
            }
            break;
        }
        default: break;
        }
    }

    countXp(world, endTime);

    // Burning enemies, Juggernaut & Phase-1 boss effects, and barrel smoke.
    updateBurningEnemies(world, startTime);
    trackJuggernauts(world, startTime, endTime);
    trackBosses(world, startTime, endTime);
    updateBarrelSmoke(world, settings, aspectRatio, startTime, endTime);

    updateFireFieldsAndRockets(world, startTime);
    trackCrossbowBolts(world, startTime, endTime);
    if (hasGameRules(world.scene()) && world.state().game.overdrive.evacActive && (world.state().tick % 6u) == 0u) {
        const Vec3 base = world.state().game.overdrive.evacZonePos + Vec3{0.0f, 0.25f, 0.0f};
        Plume& f = newSmoke(startTime);
        f.duration = 2.6f;
        f.pos = base + Vec3{randRange(-0.14f, 0.14f), 0.0f, randRange(-0.14f, 0.14f)};
        f.vel = Vec3{randRange(-0.45f, 0.45f), randRange(1.5f, 2.3f), randRange(-0.45f, 0.45f)};
        f.drag = 0.75f;
        f.buoyancy = 1.85f;
        f.r0 = 0.22f;
        f.r1 = 1.35f;
        f.growth = 1.4f;
        linearFrom(0x4CE898, f.color0);
        linearFrom(0xD2F5E0, f.color1);
        f.density = 0.85f;
        f.emissive0 = 0.35f;
        f.emissive1 = 0.05f;
        f.noise = 0.72f;
        f.fadeIn = 0.08f;
        f.fadeOut = 0.70f;
        f.spin = randRange(0.0f, 6.28f);
    }
    checkMagazineDrop(world, settings, aspectRatio, endTime);
    checkCylinderEjection(world, settings, aspectRatio, endTime);
    checkImpactSounds(startTime, endTime);
    checkWhizzAndFalls(world);
    cleanup(settings, startTime, endTime);
}

void Effects::processKickEvent(const World& world, const Event& e, double time, bool remotePlayer) {
    switch (e.kind) {
    case EventKind::Kill: {
        if ((e.value & EVENT_KILL_SILENT) != 0) break;
        const bool isSniper =
            !remotePlayer && world.weapon() &&
            (actsLike(world.weapon()->weaponClass, WeaponClass::Sniper) || actsLike(world.weapon()->weaponClass, WeaponClass::Kar98k) ||
             actsLike(world.weapon()->weaponClass, WeaponClass::BarrettM82));
        if ((e.value & EVENT_KILL_HEADSHOT) != 0) {
            CameraKick r;
            r.start = time;
            r.duration = isSniper ? 0.26f : 0.22f;
            r.roll = degToRad(isSniper ? 0.95f : 0.6f) * (rand01() < 0.5f ? -1.0f : 1.0f);
            r.fov = isSniper ? -0.075f : -0.05f; // stronger snap on sniper headshot
            kicks_.push_back(r);
            if (isSniper) {
                FlashLight fl;
                fl.start = time;
                fl.duration = 0.09f;
                fl.pos = e.pos + Vec3{0.0f, 0.25f, 0.0f};
                fl.color[0] = 1.0f;
                fl.color[1] = 0.88f;
                fl.color[2] = 0.58f;
                fl.strength = 2.6f;
                fl.radius = 6.5f;
                lights_.push_back(fl);
            }
        } else if (isSniper) {
            // Sniper body kill also gets a crisp, rewarding FOV snap.
            CameraKick r;
            r.start = time;
            r.duration = 0.18f;
            r.roll = degToRad(0.42f) * (rand01() < 0.5f ? -1.0f : 1.0f);
            r.fov = -0.042f;
            kicks_.push_back(r);
        }
        break;
    }
    case EventKind::Medal:
        if (!remotePlayer && hasGameRules(world.scene())) {
            bool collateral = false;
            for (const AwardPopup& aw : world.state().game.hud.awards) {
                if (!aw.streak && aw.medal == Medal::Collateral && aw.age <= static_cast<float>(TICK_DURATION) * 1.5f) {
                    collateral = true;
                    break;
                }
            }
            if (collateral) {
                CameraKick r;
                r.start = time;
                r.duration = 0.30f;
                r.roll = degToRad(1.1f) * (rand01() < 0.5f ? -1.0f : 1.0f);
                r.fov = -0.085f;
                kicks_.push_back(r);
            }
        }
        break;
    case EventKind::PlayerDamage: {
        CameraKick r;
        r.start = time;
        r.duration = 0.25f;
        r.roll = degToRad(randRange(0.8f, 1.3f)) * std::clamp(e.strength, 0.3f, 1.0f) * (rand01() < 0.5f ? -1.0f : 1.0f);
        r.fov = 0.02f * std::clamp(e.strength, 0.3f, 1.0f); // briefly wider (knockback)
        kicks_.push_back(r);
        break;
    }
    default: break;
    }
}

void Effects::processShotEvent(const World& world, const Event& e, const Settings& settings,
                               float aspectRatio, double time, bool remotePlayer) {
    switch (e.kind) {
    case EventKind::Shot:
    case EventKind::ShotSuppressed:
    case EventKind::ShotgunShot: {
        const bool suppressed = e.kind == EventKind::ShotSuppressed;
        const bool shotgun = e.kind == EventKind::ShotgunShot;
        // Brief muzzle flash light on surroundings and weapon.
        if (remotePlayer) {
            // Co-op: teammate shots flash at the teammate - not at own weapon and do not heat own barrel.
            FlashLight fl;
            fl.start = time;
            fl.duration = suppressed ? 0.05f : 0.075f;
            fl.pos = e.pos;
            fl.color[0] = 1.0f;
            fl.color[1] = 0.72f;
            fl.color[2] = 0.28f;
            fl.strength = suppressed ? 0.55f : 2.1f;
            fl.radius = suppressed ? 3.8f : 7.5f;
            lights_.push_back(fl);
            break;
        }
        const bool leftHand = (e.value & EVENT_HAND_LEFT) != 0;
        {
            EjectionPoint ep;
            if (muzzlePoint(world, world.state().game, settings, aspectRatio, &ep, leftHand)) {
                FlashLight fl;
                fl.start = time;
                fl.duration = suppressed ? 0.055f : 0.08f;
                fl.pos = ep.pos + ep.forward * 0.20f;
                fl.color[0] = 1.0f;
                fl.color[1] = 0.72f;
                fl.color[2] = 0.28f;
                fl.strength = suppressed ? 0.65f : (shotgun ? 3.2f : 2.4f);
                fl.radius = suppressed ? 4.2f : (shotgun ? 10.0f : 8.5f);
                lights_.push_back(fl);
            }
        }
        if (shotgun) break;
        // Sniper / Kar98k / Barrett M82A1: spawn long, bright supersonic tracer (0.18 s) from the fresh core tracer of this tick.
        if ((actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Sniper) ||
             actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Kar98k) ||
             actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::BarrettM82)) &&
            hasGameRules(world.scene())) {
            for (const Tracer& l : world.state().game.tracers) {
                if (!l.fromPlayer || l.age > static_cast<float>(TICK_DURATION) * 1.5f) continue;
                SniperTracer sp;
                sp.start = time;
                sp.duration = 0.18f;
                sp.from = l.from;
                sp.to = l.to;
                sniperTracers_.push_back(sp);
            }
        }
        // Barrel heats up (barrel smoke after sustained fire, tracked independently per Akimbo hand).
        const float heatAdd =
            (actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Shotgun) ||
             actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Browning725) ||
             actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Sniper) ||
             actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Kar98k) ||
             actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::BarrettM82))
                ? 2.0f
                : 1.0f;
        if (leftHand) {
            heatLeft_ = std::min(heatLeft_ + heatAdd, 40.0f);
            lastShotLeft_ = time;
        } else {
            heat_ = std::min(heat_ + heatAdd, 40.0f);
            lastShot_ = time;
        }
        // Shotguns eject on pump, bolt-action rifles on chambering (with semi-auto kit, on shot).
        // Grenade launcher, revolver, crossbow, RPG, and flamethrower do not eject casings.
        if (!actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Shotgun) &&
            !actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Browning725) &&
            !actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::GrenadeLauncher) &&
            !actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Revolver) &&
            !actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Crossbow) &&
            !actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Rpg) &&
            !actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Flamethrower) &&
            !((actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Sniper) ||
               actsLike(static_cast<WeaponClass>(e.weapon), WeaponClass::Kar98k)) &&
              world.weapon() && world.weapon()->pumpAction)) {
            spawnCasing(world, e.weapon, settings, aspectRatio, time, leftHand);
        }
        break;
    }
    default: break;
    }
}

void Effects::processEnemyShotEvent(const World& world, const Event& e, double time) {
    switch (e.kind) {
    case EventKind::EnemyLmg: { // Juggernaut: heavy rotary minigun fire with sparks, smoke & flash
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.085f;
        fl.pos = e.pos;
        fl.color[0] = 1.0f;
        fl.color[1] = 0.48f;
        fl.color[2] = 0.14f;
        fl.strength = 3.2f;
        fl.radius = 10.5f;
        lights_.push_back(fl);
        // Punchy rotary thump on top of base LMG sound
        EffectSound shot;
        shot.sound = SoundId::JuggernautShot;
        shot.pos = e.pos;
        shot.volume = 0.80f;
        shot.pitch = 0.94f + 0.12f * soundRand01();
        shot.delay = e.delay;
        sounds_.push_back(shot);
        // Glowing muzzle sparks from the spinning barrels
        for (int k = 0; k < 4; ++k) {
            Particle& t = particles_.emplace_back();
            t.start = time;
            t.duration = randRange(0.12f, 0.26f);
            t.pos = e.pos;
            t.vel = randDir() * randRange(3.2f, 7.5f) + Vec3{0.0f, randRange(0.4f, 1.8f), 0.0f};
            t.drag = 2.0f;
            t.gravity = GRAVITY;
            t.shape = {0.007f, 0.007f, 0.045f};
            t.kind = InstanceKind::Emissive;
            t.style = 2;
            linearFrom(rand01() < 0.5f ? 0xFFB84C : 0xFF6A20, t.color);
        }
        if (rand01() < 0.45f) {
            Plume& w = newFire(time);
            w.duration = randRange(0.35f, 0.60f);
            w.pos = e.pos;
            w.vel = {randRange(-0.4f, 0.4f), randRange(0.5f, 1.1f), randRange(-0.4f, 0.4f)};
            w.drag = 2.5f;
            w.buoyancy = 0.4f;
            w.r0 = 0.08f;
            w.r1 = 0.28f;
            w.growth = 1.6f;
            linearFrom(0x36322E, w.color0);
            linearFrom(0x64605C, w.color1);
            w.density = 0.45f;
            w.noise = 0.8f;
            w.fadeIn = 0.08f;
            w.fadeOut = 0.65f;
            w.spin = randRange(0.0f, 6.28f);
        }
        break;
    }
    case EventKind::EnemyStepHeavy: { // Juggernaut: heavy metal stomp + ground tremor + dust
        EffectSound step;
        step.sound = SoundId::JuggernautStep;
        step.pos = e.pos;
        step.volume = 0.96f;
        step.pitch = 0.93f + 0.14f * soundRand01();
        step.delay = 0.0f;
        sounds_.push_back(step);
        // Noticeable camera tremor as the colossus stomps closer (up to 18 m).
        const PlayerState& sp = world.state().game.player;
        if (!sp.dead) {
            const float d = length(e.pos - sp.pos);
            if (d < 18.0f) {
                const float nearFactor = 1.0f - d / 18.0f;
                CameraShake st;
                st.start = time;
                st.strength = 0.28f * std::pow(nearFactor, 1.6f);
                for (float& p : st.phase) p = randRange(0.0f, 6.2832f);
                shakes_.push_back(st);
            }
        }
        // Dust puffs under the heavy armored boots.
        for (int k = 0; k < 2; ++k) {
            Plume& d = newFire(time);
            d.duration = randRange(0.45f, 0.75f);
            d.pos = e.pos + Vec3{randRange(-0.18f, 0.18f), 0.08f, randRange(-0.18f, 0.18f)};
            d.vel = {randRange(-0.9f, 0.9f), randRange(0.25f, 0.55f), randRange(-0.9f, 0.9f)};
            d.drag = 3.5f;
            d.buoyancy = 0.15f;
            d.r0 = 0.10f;
            d.r1 = 0.30f;
            d.growth = 1.6f;
            linearFrom(0x6E6A63, d.color0);
            linearFrom(0x8E8980, d.color1);
            d.density = 0.35f;
            d.noise = 0.8f;
            d.fadeIn = 0.10f;
            d.fadeOut = 0.65f;
            d.spin = randRange(0.0f, 6.28f);
        }
        break;
    }
    case EventKind::EnemySniper: // Sniper
    case EventKind::EnemyShot: {
        // Brief flash light on enemy shots.
        FlashLight fl;
        fl.start = time;
        fl.duration = 0.075f;
        fl.pos = e.pos + Vec3{0.0f, 1.35f, 0.0f};
        fl.color[0] = 1.0f;
        fl.color[1] = 0.66f;
        fl.color[2] = 0.24f;
        fl.strength = 2.0f;
        fl.radius = 7.5f;
        lights_.push_back(fl);
        break;
    }
    default: break;
    }
}

void Effects::countXp(const World& world, double endTime) {
    // XP chain for the list under the crosshair. New entries have an age of 1 tick after this tick
    // (the core ages them at the end of the tick).
    for (const XpPopup& xp : world.state().game.hud.xp) {
        if (xp.age > 1.5f * static_cast<float>(TICK_DURATION)) continue;
        if (endTime - xpChainLast_ > static_cast<double>(XP_CHAIN_WINDOW)) xpChain_ = 0;
        xpChain_ += xp.points;
        xpChainLast_ = endTime;
    }
}

void Effects::checkMagazineDrop(const World& world, const Settings& settings, float aspectRatio, double endTime) {
    // Empty magazine: drops in the tick where reload progress crosses the threshold.
    // Not for shotguns (shells), not for underbarrel weapons, and not if reload was cancelled beforehand.
    const GameState& gs = world.state().game;
    const WeaponState& w = gs.weapon;
    const WeaponValues* weapon = world.weapon();
    const bool magWeapon = weapon && hasGameRules(world.scene()) && w.reloading && !w.underbarrelActive &&
                           !weapon->singleReload && !actsLike(weapon->weaponClass, WeaponClass::Browning725) &&
                           !actsLike(weapon->weaponClass, WeaponClass::Kar98k) &&
                           !actsLike(weapon->weaponClass, WeaponClass::GrenadeLauncher) &&
                           !actsLike(weapon->weaponClass, WeaponClass::Revolver) && !actsLike(weapon->weaponClass, WeaponClass::Crossbow) &&
                           !actsLike(weapon->weaponClass, WeaponClass::Rpg) && !actsLike(weapon->weaponClass, WeaponClass::Flamethrower);
    if (magWeapon) {
        const float threshold = isPistol(weapon->weaponClass) ? MAG_DROP_PISTOL : MAG_DROP_LONG_GUN;
        if (lastReloadClass_ == w.weaponClass && lastReloadRatio_ >= 0.0f && lastReloadRatio_ < threshold &&
            w.reloadRatio >= threshold) {
            if (reloadIsAkimbo_ || w.akimbo) {
                const std::uint8_t mask = reloadIsAkimbo_ ? reloadAkimboMask_ : w.akimboReloadMask;
                if ((mask & EVENT_RELOAD_RIGHT) != 0) {
                    spawnMagazine(world, w.weaponClass, settings, aspectRatio, endTime, false);
                }
                if ((mask & EVENT_RELOAD_LEFT) != 0) {
                    spawnMagazine(world, w.weaponClass, settings, aspectRatio, endTime, true);
                }
            } else {
                spawnMagazine(world, w.weaponClass, settings, aspectRatio, endTime, false);
            }
        }
        lastReloadRatio_ = w.reloadRatio;
        lastReloadClass_ = w.weaponClass;
    } else {
        lastReloadRatio_ = -1.0f;
        lastReloadClass_ = -1;
        reloadIsAkimbo_ = false;
        reloadAkimboMask_ = 0;
    }
}

void Effects::checkCylinderEjection(const World& world, const Settings& settings, float aspectRatio, double endTime) {
    // Revolver: one empty case per fired round drops out when the ejector rod is pushed (once per reload,
    // matching the visual in revolverReloadMotion / akimboReloadMotion).
    const WeaponState& w = world.state().game.weapon;
    const WeaponValues* weapon = world.weapon();
    if (!weapon || !actsLike(weapon->weaponClass, WeaponClass::Revolver) || !w.reloading || w.underbarrelActive) {
        cylinderEjected_ = false;
        return;
    }
    if (cylinderEjected_ || w.reloadRatio < REVOLVER_EJECT) return;
    cylinderEjected_ = true;
    const auto drop = [&](int ammo, bool leftHand) {
        const int fired = std::clamp(w.magazine - ammo, 0, 6);
        for (int i = 0; i < fired; ++i) spawnCasing(world, w.weaponClass, settings, aspectRatio, endTime, leftHand);
    };
    const int mask = w.akimbo && w.akimboReloadMask != 0 ? w.akimboReloadMask : (w.akimbo ? 3 : EVENT_RELOAD_RIGHT);
    if ((mask & EVENT_RELOAD_RIGHT) != 0) drop(w.ammo, false);
    if ((mask & EVENT_RELOAD_LEFT) != 0) drop(w.ammoLeft, true);
}

void Effects::checkImpactSounds(double startTime, double endTime) {
    for (const DroppedMag& m : magazines_) {
        if (!m.landed) continue;
        const double when = m.start + static_cast<double>(m.tLand);
        if (when <= startTime || when > endTime) continue;
        EffectSound snd;
        snd.sound = SoundId::MetalStep;
        snd.pos = m.p1;
        snd.volume = 0.38f;
        snd.pitch = m.type == 2 ? 1.25f : 0.85f;
        snd.delay = static_cast<float>(when - startTime);
        sounds_.push_back(snd);
    }

    // Casings clink on first and second bounce (separate sounds for brass & shotgun shells).
    for (const Casing& h : casings_) {
        if (!h.landed) continue;
        for (int k = 1; k <= 2; ++k) {
            const double when = h.start + static_cast<double>(h.t[k]);
            if (when <= startTime || when > endTime) continue;
            EffectSound snd;
            snd.sound = h.type == 2 ? SoundId::CasingShotgun : SoundId::CasingBrass;
            snd.pos = h.p[k];
            snd.volume = (k == 1 ? 0.58f : 0.28f);
            const float base = h.type == 2 ? 1.0f : (h.type == 1 ? 1.12f : (h.type == 3 ? 0.86f : 1.0f));
            snd.pitch = base * (0.94f + 0.12f * soundRand01()) * (k == 1 ? 1.0f : 1.07f);
            snd.delay = static_cast<float>(when - startTime);
            sounds_.push_back(snd);
        }
    }
}

void Effects::checkWhizzAndFalls(const World& world) {
    // Whizz of enemy bullets passing close to the head (left/right in 3D).
    if (hasGameRules(world.scene())) {
        const GameState& gs = world.state().game;
        const Vec3 eye = gs.player.pos + Vec3{0.0f, gs.player.eyeHeight, 0.0f};
        for (const Tracer& l : gs.tracers) {
            if (l.fromPlayer || l.age > static_cast<float>(TICK_DURATION) * 1.15f) continue;
            const Vec3 path = l.to - l.from;
            const float len2 = dot(path, path);
            if (len2 < 1.0f) continue;
            const float t = dot(eye - l.from, path) / len2;
            if (t <= 0.04f || t >= 0.98f) continue;
            const Vec3 nearPt = l.from + path * t;
            const float dist = length(nearPt - eye);
            if (dist > 0.22f && dist < 2.85f) {
                EffectSound snd;
                snd.sound = SoundId::BulletWhizz;
                snd.pos = nearPt;
                snd.volume = std::clamp(1.12f - dist / 2.9f, 0.35f, 1.0f);
                snd.pitch = 0.92f + 0.16f * soundRand01();
                snd.delay = 0.0f;
                sounds_.push_back(snd);
            }
        }

        // Falling bodies and weapons (on first floor contact).
        const auto& soldiers = gs.soldiers;
        if (corpseImpact_.size() != soldiers.size()) corpseImpact_.assign(soldiers.size(), 0);
        const std::vector<Block>& blocks = world.blocks();
        for (std::size_t i = 0; i < soldiers.size(); ++i) {
            const SoldierState& s = soldiers[i];
            if (!s.corpse || s.corpseAge < 0.04f) {
                corpseImpact_[i] = 0;
                continue;
            }
            if (s.corpseAge > 2.4f || corpseImpact_[i] == 3) continue;
            if ((corpseImpact_[i] & 1) == 0 && s.corpseAge >= 0.14f) {
                const Mat4& chest = s.parts[static_cast<std::size_t>(BodyPartKind::Chest)];
                const Vec3 pos{chest.m[12], chest.m[13], chest.m[14]};
                float floorYVal = 0.0f;
                if (floorBelow(blocks, pos + Vec3{0.0f, 0.4f, 0.0f}, &floorYVal) && pos.y <= floorYVal + 0.44f) {
                    corpseImpact_[i] |= 1;
                    EffectSound snd;
                    snd.sound = SoundId::BodyFall;
                    snd.pos = pos;
                    snd.volume = 0.85f;
                    snd.pitch = 0.92f + 0.16f * soundRand01();
                    sounds_.push_back(snd);
                }
            }
            if ((corpseImpact_[i] & 2) == 0 && s.corpseAge >= 0.10f) {
                const Mat4& weapon = s.parts[static_cast<std::size_t>(BodyPartKind::Weapon)];
                const Vec3 pos{weapon.m[12], weapon.m[13], weapon.m[14]};
                float floorYVal = 0.0f;
                if (floorBelow(blocks, pos + Vec3{0.0f, 0.4f, 0.0f}, &floorYVal) && pos.y <= floorYVal + 0.28f) {
                    corpseImpact_[i] |= 2;
                    EffectSound snd;
                    snd.sound = SoundId::WeaponDrop;
                    snd.pos = pos;
                    snd.volume = 0.75f;
                    snd.pitch = 0.92f + 0.16f * soundRand01();
                    sounds_.push_back(snd);
                }
            }
        }
    }
}

void Effects::cleanup(const Settings& settings, double startTime, double endTime) {
    // Cleanup: remove expired items, and never exceed caps.
    std::erase_if(particles_, [&](const Particle& t) { return t.start + static_cast<double>(t.duration) < endTime; });
    std::erase_if(casings_, [&](const Casing& h) {
        const double gone = h.landed ? static_cast<double>(h.t[3] + CASING_LIFETIME + CASING_FADE_DURATION) : 3.0;
        return h.start + gone < endTime;
    });
    std::erase_if(holes_, [&](const BulletHole& l) { return l.fadeAt >= 0.0 && l.fadeAt + HOLE_FADE_DURATION < endTime; });
    // Effect density from graphics settings (0 = Low 35%, 1 = Medium 65%, 2 = Full 100%).
    const float amountFactor = settings.effectDensity <= 0 ? 0.35f : (settings.effectDensity == 1 ? 0.65f : 1.0f);
    const int maxHoles = std::max(16, static_cast<int>(std::lround(EFFECT_MAX_HOLES * amountFactor)));
    const int maxParticles = std::max(100, static_cast<int>(std::lround(EFFECT_MAX_PARTICLES * amountFactor)));
    const int maxFire = std::max(100, static_cast<int>(std::lround(EFFECT_MAX_FIRE * amountFactor)));
    const int maxSmoke = std::max(60, static_cast<int>(std::lround(EFFECT_MAX_SMOKE * amountFactor)));

    int visible = 0;
    for (const BulletHole& l : holes_) visible += l.fadeAt < 0.0 ? 1 : 0;
    for (BulletHole& l : holes_) {
        if (visible <= maxHoles) break;
        if (l.fadeAt < 0.0) {
            l.fadeAt = startTime; // oldest holes fade out
            --visible;
        }
    }
    auto cap = [](auto& list, std::size_t limit) {
        if (list.size() > limit) list.erase(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(list.size() - limit));
    };
    cap(holes_, static_cast<std::size_t>(maxHoles + 64));
    cap(particles_, static_cast<std::size_t>(maxParticles));
    cap(casings_, static_cast<std::size_t>(EFFECT_MAX_CASINGS));
    std::erase_if(magazines_, [&](const DroppedMag& m) {
        return m.start + static_cast<double>((m.landed ? m.tRest : 3.0f) + MAG_LIFETIME + 0.5f) < endTime;
    });
    cap(magazines_, static_cast<std::size_t>(EFFECT_MAX_MAGS));
    // Particles whose start time is still in the future (e.g. smoke trails) are kept.
    auto expired = [&](const Plume& w) { return w.start + static_cast<double>(w.duration) < endTime; };
    std::erase_if(fire_, expired);
    std::erase_if(smoke_, expired);
    std::erase_if(scorches_, expired);
    std::erase_if(bloodDecals_, [&](const BloodDecal& f) { return f.start + static_cast<double>(BLOOD_LIFETIME) < endTime; });
    cap(bloodDecals_,
        static_cast<std::size_t>(std::max(40, static_cast<int>(std::lround(EFFECT_MAX_BLOOD * amountFactor)))));
    std::erase_if(shakes_, [&](const CameraShake& st) { return st.start + 1.5 < endTime; });
    std::erase_if(kicks_, [&](const CameraKick& r) { return r.start + static_cast<double>(r.duration) < endTime; });
    if (kicks_.size() > 16) kicks_.erase(kicks_.begin(), kicks_.begin() + static_cast<std::ptrdiff_t>(kicks_.size() - 16));
    std::erase_if(lights_, [&](const FlashLight& fl) { return fl.start + static_cast<double>(fl.duration) < endTime; });
    cap(lights_, 32);
    std::erase_if(sniperTracers_, [&](const SniperTracer& sp) { return sp.start + static_cast<double>(sp.duration) < endTime; });
    cap(sniperTracers_, 12);
    std::erase_if(boltTrails_, [&](const BoltTrailSegment& bt) { return bt.start + static_cast<double>(bt.duration) < endTime; });
    cap(boltTrails_, 256);
    cap(fire_, static_cast<std::size_t>(maxFire));
    cap(smoke_, static_cast<std::size_t>(maxSmoke));
}

void Effects::trackCrossbowBolts(const World& world, double startTime, double /*endTime*/) {
    if (!hasGameRules(world.scene())) {
        trackedBolts_.clear();
        return;
    }
    const GameState& gs = world.state().game;
    const Vec3 eyePos = gs.player.pos + Vec3{0.0f, gs.player.eyeHeight, 0.0f};
    std::vector<bool> used(trackedBolts_.size(), false);
    std::vector<TrackedBolt> nextTracked;

    for (const Grenade& g : gs.grenades) {
        if (g.kind != GRENADE_BOLT || g.resting) continue;
        const float speed = length(g.vel);
        if (speed < 1.0f) continue;

        std::size_t bestIdx = trackedBolts_.size();
        float bestDist = 2.5f;
        for (std::size_t i = 0; i < trackedBolts_.size(); ++i) {
            if (used[i]) continue;
            const TrackedBolt& prev = trackedBolts_[i];
            if (prev.boltEffect != g.boltEffect || prev.ap != g.helmetPenetration) continue;
            const Vec3 pred = prev.pos + prev.vel * static_cast<float>(TICK_DURATION);
            const float d = length(g.pos - pred);
            if (d < bestDist) {
                bestDist = d;
                bestIdx = i;
            }
        }

        Vec3 from{};
        if (bestIdx < trackedBolts_.size()) {
            used[bestIdx] = true;
            from = trackedBolts_[bestIdx].pos;
        } else {
            const Vec3 dir = g.vel * (1.0f / speed);
            from = g.pos - dir * std::min(speed * static_cast<float>(TICK_DURATION), 1.5f);
        }

        nextTracked.push_back({g.pos, g.vel, g.boltEffect, g.helmetPenetration});

        const Vec3 seg = g.pos - from;
        const float segLen = length(seg);
        if (segLen < 0.04f || length(g.pos - eyePos) < 0.55f) continue;

        Vec3 clippedFrom = from;
        if (length(from - eyePos) < 0.55f) {
            const Vec3 dir = seg * (1.0f / segLen);
            const float shift = std::min(0.55f, segLen * 0.7f);
            clippedFrom = from + dir * shift;
        }

        const CrossbowBoltPalette pal = crossbowBoltPalette(g.boltEffect, g.helmetPenetration);
        BoltTrailSegment segOut;
        segOut.start = startTime;
        segOut.duration = 0.42f;
        segOut.from = clippedFrom;
        segOut.to = g.pos;
        linearFrom(pal.coreHex, segOut.coreColor);
        linearFrom(pal.trailHex, segOut.trailColor);
        boltTrails_.push_back(segOut);
    }

    trackedBolts_ = std::move(nextTracked);
}

} // namespace milly
