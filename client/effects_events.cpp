// Effects: process() dispatches tick events to event groups; plus smaller groups and per-tick work
// (XP chain, magazine drop, impact sounds, whizz/falls, cleanup).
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
        case EventKind::Explosion: spawnExplosion(world, e.pos, e.strength, e.value, time); break;
        // Kicks on headshot kill, sniper kill, and own damage; plate break for HUD.
        case EventKind::Kill:
        case EventKind::Medal:
        case EventKind::PlayerDamage:
            processKickEvent(world, e, time, remotePlayer);
            break;
        case EventKind::PlateBreak: plateBreakTime_ = time; break;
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
                const int k = e.weapon == static_cast<std::uint8_t>(WeaponClass::Sniper)
                                  ? static_cast<int>(WeaponClass::Sniper)
                                  : static_cast<int>(WeaponClass::Shotgun);
                // Sniper: casing ejects when the bolt is pulled all the way back (~0.3 s later).
                spawnCasing(world, k, settings, aspectRatio,
                            time + (k == static_cast<int>(WeaponClass::Shotgun) ? 0.0 : 0.30));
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
    checkMagazineDrop(world, settings, aspectRatio, endTime);
    checkImpactSounds(startTime, endTime);
    checkWhizzAndFalls(world);
    cleanup(settings, startTime, endTime);
}

void Effects::processKickEvent(const World& world, const Event& e, double time, bool remotePlayer) {
    switch (e.kind) {
    case EventKind::Kill: {
        const bool isSniper =
            !remotePlayer && world.weapon() && world.weapon()->weaponClass == WeaponClass::Sniper;
        if (e.value == 1) {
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
        {
            EjectionPoint ep;
            if (muzzlePoint(world, world.state().game, settings, aspectRatio, &ep)) {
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
        // Sniper: spawn long, bright supersonic tracer (0.18 s) from the fresh core tracer of this tick.
        if (e.weapon == static_cast<std::uint8_t>(WeaponClass::Sniper) && hasGameRules(world.scene())) {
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
        // Barrel heats up (barrel smoke after sustained fire).
        heat_ = std::min(heat_ + ((e.weapon == static_cast<std::uint8_t>(WeaponClass::Shotgun) ||
                                    e.weapon == static_cast<std::uint8_t>(WeaponClass::Sniper))
                                       ? 2.0f
                                       : 1.0f),
                         40.0f);
        lastShot_ = time;
        // Shotguns eject on pump, bolt-action rifles on chambering (with semi-auto kit, on shot).
        // Grenade launcher, revolver, crossbow, RPG, and flamethrower do not eject casings.
        if (e.weapon != static_cast<std::uint8_t>(WeaponClass::Shotgun) &&
            e.weapon != static_cast<std::uint8_t>(WeaponClass::GrenadeLauncher) &&
            e.weapon != static_cast<std::uint8_t>(WeaponClass::Revolver) &&
            e.weapon != static_cast<std::uint8_t>(WeaponClass::Crossbow) &&
            e.weapon != static_cast<std::uint8_t>(WeaponClass::Rpg) &&
            e.weapon != static_cast<std::uint8_t>(WeaponClass::Flamethrower) &&
            !(e.weapon == static_cast<std::uint8_t>(WeaponClass::Sniper) && world.weapon() && world.weapon()->pumpAction)) {
            spawnCasing(world, e.weapon, settings, aspectRatio, time);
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
                           !weapon->singleReload && weapon->weaponClass != WeaponClass::GrenadeLauncher &&
                           weapon->weaponClass != WeaponClass::Revolver && weapon->weaponClass != WeaponClass::Crossbow &&
                           weapon->weaponClass != WeaponClass::Rpg && weapon->weaponClass != WeaponClass::Flamethrower;
    if (magWeapon) {
        const float threshold = isPistol(weapon->weaponClass) ? MAG_DROP_PISTOL : MAG_DROP_LONG_GUN;
        if (lastReloadClass_ == w.weaponClass && lastReloadRatio_ >= 0.0f && lastReloadRatio_ < threshold &&
            w.reloadRatio >= threshold) {
            spawnMagazine(world, w.weaponClass, settings, aspectRatio, endTime);
        }
        lastReloadRatio_ = w.reloadRatio;
        lastReloadClass_ = w.weaponClass;
    } else {
        lastReloadRatio_ = -1.0f;
        lastReloadClass_ = -1;
    }
}

void Effects::checkImpactSounds(double startTime, double endTime) {
    for (const DroppedMag& m : magazines_) {
        if (!m.landed) continue;
        const double when = m.start + static_cast<double>(m.tLand);
        if (when <= startTime || when > endTime) continue;
        EffectSound snd;
        snd.sound = SoundId::ImpactMetal;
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
    cap(fire_, static_cast<std::size_t>(maxFire));
    cap(smoke_, static_cast<std::size_t>(maxSmoke));
}

} // namespace milly
