#include "core/bot.h"

#include "core/map.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/random.h"

#include <algorithm>
#include <cmath>

namespace milly {

// ---------------------------------------------------------------------------
// WaveBot (M3)
// ---------------------------------------------------------------------------

WaveBot::WaveBot(std::uint64_t seed) : rngState_(seed ^ 0x5EED5EEDull) {}

float WaveBot::rand() {
    Random r(rngState_);
    rngState_ = r.next();
    return static_cast<float>(rngState_ >> 40) / 16777216.0f;
}

Input WaveBot::next(const Game& game) {
    const GameState& s = game.state();
    const PlayerState& p = s.player;
    const float dt = static_cast<float>(TICK_DURATION);
    if (!started_) {
        started_ = true;
        yaw_ = p.yaw;
        lastPos_ = p.pos;
    }
    Input in;
    in.yaw = yaw_;
    in.pitch = pitch_;
    if (p.dead) return in;
    const Vec3 eye = p.pos + Vec3{0.0f, p.eyeHeight, 0.0f};
    const Navigation* nav = game.navigation();

    // --- Targets: visible enemy (to shoot) and nearest enemy (to walk toward) ---
    int visible = -1, nearest = -1;
    float visibleDist = 70.0f, nearestDist = 1.0e9f;
    int visibleCount = 0;
    for (std::size_t i = 0; i < s.soldiers.size(); ++i) {
        const SoldierState& g = s.soldiers[i];
        if (!g.alive) continue;
        const float d = length(g.figure.pos - p.pos);
        if (d < nearestDist) {
            nearestDist = d;
            nearest = static_cast<int>(i);
        }
        if (d < 70.0f && game.visibleFromPlayer(g.figure.pos + Vec3{0.0f, 1.25f, 0.0f})) {
            ++visibleCount;
            if (d < visibleDist) {
                visibleDist = d;
                visible = static_cast<int>(i);
            }
        }
    }

    // Weapon empty (magazine and reserve)? Switch to other weapon (M4); if that's
    // empty too, only the knife remains.
    const bool empty = s.weapon.ammo == 0 && s.weapon.reserve == 0 && !s.weapon.reloading;
    const bool otherHasAmmo = s.stowedWeapon.ammo > 0 || s.stowedWeapon.reserve != 0;
    const bool outOfAmmo = empty && !otherHasAmmo;
    // Nearby loot the bot can use (like a human picking up magazines).
    int lootIdx = -1;
    float lootDist = 25.0f;
    for (std::size_t i = 0; i < s.loot.size(); ++i) {
        const LootDrop& l = s.loot[i];
        auto needs = [](const WeaponState& w) { return w.reserve >= 0 && w.reserve < w.reserveMax; };
        const bool useful = (l.kind == LOOT_MAG && (needs(s.weapon) || needs(s.stowedWeapon))) ||
                            (l.kind == LOOT_PLATE && p.sparePlates < 5);
        const float d = horizontalDistance(l.pos, p.pos);
        if (useful && d < lootDist && std::fabs(l.pos.y - p.pos.y) < 1.5f) {
            lootDist = d;
            lootIdx = static_cast<int>(i);
        }
    }

    // --- Where to go? Via navmesh to loot, nearest enemy, or wander ---
    Vec3 moveTarget = p.pos;
    bool walking = false;
    if ((visible < 0 || outOfAmmo) && nav) {
        Vec3 target = p.pos;
        if (lootIdx >= 0) {
            target = s.loot[static_cast<std::size_t>(lootIdx)].pos;
        } else if (nearest >= 0) {
            target = s.soldiers[static_cast<std::size_t>(nearest)].figure.pos;
        } else {
            if (!hasWanderTarget_ || horizontalDistance(p.pos, wanderTarget_) < 2.0f) {
                Random pick(rngState_ + 17);
                rand();
                if (const auto pt = nav->randomPoint(p.pos, 25.0f, pick)) {
                    wanderTarget_ = *pt;
                    hasWanderTarget_ = true;
                }
            }
            target = wanderTarget_;
        }
        if (--pathTimer_ <= 0) {
            pathTimer_ = 45;
            path_ = nav->findPath(p.pos, target);
        }
        // Next corner of the path not yet reached.
        while (!path_.empty() && horizontalDistance(path_.front(), p.pos) < 0.9f) path_.erase(path_.begin());
        if (!path_.empty()) {
            moveTarget = path_.front();
            walking = true;
        }
    }

    // --- Look around: view turns at limited speed toward target ---
    float wishYaw = yaw_, wishPitch = 0.0f;
    if (visible >= 0 && !(outOfAmmo && walking && visibleDist > 3.0f)) {
        const Vec3 point = s.soldiers[static_cast<std::size_t>(visible)].figure.pos + Vec3{0.0f, 1.25f, 0.0f};
        const Vec3 d = point - eye;
        wishYaw = std::atan2(d.x, d.z) - p.recoilYaw;
        wishPitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) - p.recoilPitch;
    } else if (walking) {
        wishYaw = std::atan2(moveTarget.x - p.pos.x, moveTarget.z - p.pos.z);
    }
    const float turnSpeed = 6.0f * dt;
    const float yawDiff = angleDiff(yaw_, wishYaw);
    const float pitchDiff = wishPitch - pitch_;
    yaw_ += std::clamp(yawDiff, -turnSpeed, turnSpeed);
    pitch_ = std::clamp(pitch_ + std::clamp(pitchDiff, -turnSpeed, turnSpeed), -1.2f, 1.2f);
    in.yaw = yaw_;
    in.pitch = pitch_;

    // --- Move ---
    if (outOfAmmo && walking) {
        // Toward enemy (or loot); stop very close and stab.
        if (std::fabs(yawDiff) < 0.6f && !(visible >= 0 && visibleDist < 1.8f)) in.buttons |= BTN_FORWARD;
    } else if (visible >= 0) {
        // Strafe sideways, occasionally crouch; too close: back up.
        if (--strafeRem_ <= 0) {
            strafeRem_ = 50 + static_cast<int>(rand() * 70.0f);
            const float w = rand();
            strafe_ = w < 0.4f ? BTN_LEFT : (w < 0.8f ? BTN_RIGHT : 0u);
            if (rand() < 0.25f) strafe_ |= BTN_CROUCH;
        }
        in.buttons |= strafe_;
        // Distance matching weapon (M4): with shotgun the bot closes in,
        // with short range (SMG) closer than with assault rifle.
        const WeaponValues& w = game.weapon();
        const float nearDist = w.pellets > 1 ? 2.5f : 6.0f;
        const float farDist = std::min(35.0f, std::max(1.3f * w.rangeFull, 8.0f));
        if (visibleDist < nearDist) in.buttons |= BTN_BACK;
        else if (visibleDist > farDist) in.buttons |= BTN_FORWARD;
    } else if (walking) {
        if (std::fabs(yawDiff) < 0.6f) in.buttons |= BTN_FORWARD;
        if (horizontalDistance(moveTarget, p.pos) > 6.0f && nearestDist > 15.0f) in.buttons |= BTN_SPRINT;
        // Stuck? Jump (also climbs over ledges).
        if (length(p.moving) < 0.5f && (in.buttons & BTN_FORWARD)) ++stuckRem_;
        else stuckRem_ = 0;
        if (stuckRem_ > 30) {
            in.buttons |= BTN_JUMP;
            if (stuckRem_ > 90) {
                stuckRem_ = 0;
                path_.clear();
                pathTimer_ = 0;
            }
        }
    }

    // --- Fight ---
    const bool onTarget = visible >= 0 && std::fabs(yawDiff) < 0.03f && std::fabs(pitchDiff) < 0.03f;
    if (visible >= 0) {
        if (visibleDist > 12.0f) in.buttons |= BTN_AIM;
        if (onTarget) in.buttons |= BTN_FIRE;
    } else if (s.weapon.ammo < s.weapon.magazine / 2 && !s.weapon.reloading && s.weapon.reserve != 0) {
        in.buttons |= BTN_RELOAD;
    }
    if (s.weapon.fireMode != FIRE_MODE_AUTO && (s.waves.time > 0.0f) && (static_cast<int>(s.waves.time * 60.0f) % 8) >= 4) {
        in.buttons &= ~static_cast<std::uint32_t>(BTN_FIRE);
    }
    // Knife when an enemy is very close.
    if (knifeTimer_ > 0) --knifeTimer_;
    if (visible >= 0 && visibleDist < (outOfAmmo ? 2.8f : 2.2f) && knifeTimer_ == 0) {
        in.buttons |= BTN_KNIFE;
        knifeTimer_ = 50;
    }
    // Grenades: frag at medium-range enemies, tactical occasionally.
    if (grenadeTimer_ > 0) --grenadeTimer_;
    if (tacticalTimer_ > 0) --tacticalTimer_;
    if (holdGrenade_ > 0) {
        --holdGrenade_;
        in.buttons = (in.buttons & ~static_cast<std::uint32_t>(BTN_FIRE | BTN_AIM)) | grenadeBtn_;
        in.pitch = std::clamp(pitch_ + 0.12f, -1.2f, 1.2f);
    } else if (visible >= 0 && visibleDist > 9.0f && visibleDist < 25.0f) {
        if (grenadeTimer_ == 0 && p.fragGrenades > 0) {
            grenadeBtn_ = BTN_GRENADE;
            holdGrenade_ = 30;
            grenadeTimer_ = 1200;
        } else if (tacticalTimer_ == 0 && p.tacticalGrenades > 0 && visibleCount >= 2) {
            grenadeBtn_ = BTN_TACTICAL;
            holdGrenade_ = 10;
            tacticalTimer_ = 1500;
        }
    }
    // Insert plates when no enemy is currently visible.
    if (visible < 0 && p.sparePlates > 0 && p.armor <= p.armorMax - 49.0f) {
        in.buttons = (in.buttons & ~static_cast<std::uint32_t>(BTN_SPRINT)) | BTN_PLATE;
    }
    // Weapon switch (M4): empty -> other weapon; with pistol in hand, back
    // to primary as soon as it has ammo again and no enemy is visible.
    if (switchTimer_ > 0) --switchTimer_;
    if (switchTimer_ == 0 && p.swapRatio <= 0.0f && holdGrenade_ == 0) {
        // With shotgun: distant enemies with pistol, close ones with shotgun again.
        const WeaponValues& primary = game.weaponAtSlot(0);
        const bool shotgun = primary.pellets > 1;
        const bool pistolHasAmmo = s.activeWeapon == 0 ? otherHasAmmo : (s.weapon.ammo > 0 || s.weapon.reserve != 0);
        const bool far = shotgun && visible >= 0 && visibleDist > 1.8f * primary.rangeFull;
        const bool near = shotgun && visible >= 0 && visibleDist < 1.2f * primary.rangeFull;
        const bool toPistol = s.activeWeapon == 0 && far && pistolHasAmmo && !s.weapon.reloading;
        const bool toShotgun = s.activeWeapon == 1 && near && otherHasAmmo;
        const bool back = s.activeWeapon == 1 && visible < 0 && otherHasAmmo;
        if ((empty && otherHasAmmo) || back || toPistol || toShotgun) {
            in.buttons |= s.activeWeapon == 0 ? BTN_WEAPON_2 : BTN_WEAPON_1;
            switchTimer_ = 40;
        }
    }
    lastPos_ = p.pos;
    return in;
}

namespace {
Recording combatRecording(std::shared_ptr<const Values> values, std::uint64_t seed, int ticks, const std::string& scene,
                          const Loadout& loadout, bool weaponSwitch);
} // namespace

Recording generateCombatRecording(std::shared_ptr<const Values> values, std::uint64_t seed, int ticks,
                                    const std::string& scene, const Build& build) {
    return combatRecording(std::move(values), seed, ticks, scene, loadoutWith(build), false);
}

Recording generateCombatRecording(std::shared_ptr<const Values> values, std::uint64_t seed, int ticks,
                                    const std::string& scene, const Loadout& loadout) {
    return combatRecording(std::move(values), seed, ticks, scene, loadout, true);
}

namespace {
// Bot for test map, firing range, and wave mode.
Recording combatRecording(std::shared_ptr<const Values> values, std::uint64_t seed, int ticks, const std::string& scene,
                          const Loadout& loadout, bool weaponSwitch) {
    if (scene == "waves" || scene == "fortress") {
        Recording rec;
        rec.scene = scene;
        rec.seed = seed;
        rec.valuesChecksum = values->checksum;
        rec.ticks.reserve(static_cast<std::size_t>(std::max(ticks, 0)));
        Game game(buildMap(rec.scene), values, seed, loadout);
        rec.build = toText(game.loadout());
        WaveBot bot(seed);
        for (int t = 0; t < ticks; ++t) {
            const Input in = bot.next(game);
            rec.ticks.push_back(in);
            game.step(in);
        }
        return rec;
    }
    Recording rec;
    rec.scene = scene == "range" ? "range" : "game";
    rec.seed = seed;
    rec.valuesChecksum = values->checksum;
    rec.ticks.reserve(static_cast<std::size_t>(std::max(ticks, 0)));

    // Bot plays in its own copy of the game and observes its state.
    // Same map, same values, and same seed as during playback.
    Game game(buildMap(rec.scene), values, seed, loadout);
    rec.build = toText(game.loadout());
    Random rng(seed ^ 0xB07B07ull);
    const float dt = static_cast<float>(TICK_DURATION);

    float yaw = game.state().player.yaw, pitch = 0.0f;
    std::uint32_t moveButtons = BTN_FORWARD;
    int moveRem = 0;       // ticks until the bot picks a new movement direction
    int jumpRem = 90;      // ticks until next jump
    float wanderYaw = yaw; // where it looks when no target is present

    for (int t = 0; t < ticks; ++t) {
        const GameState& s = game.state();
        const PlayerState& p = s.player;
        const Vec3 eye = p.pos + Vec3{0.0f, p.eyeHeight, 0.0f};

        // --- Pick target: nearest living soldier in range ---
        int target = -1;
        float targetDist = 55.0f;
        for (std::size_t i = 0; i < s.soldiers.size(); ++i) {
            if (!s.soldiers[i].alive) continue;
            const float d = length(s.soldiers[i].figure.pos - p.pos);
            if (d < targetDist) {
                targetDist = d;
                target = static_cast<int>(i);
            }
        }

        // --- Look around: view turns at limited speed toward target ---
        float wishYaw = wanderYaw, wishPitch = -0.08f;
        if (target >= 0) {
            const Vec3 point = s.soldiers[static_cast<std::size_t>(target)].figure.pos + Vec3{0.0f, 1.28f, 0.0f};
            const Vec3 d = point - eye;
            // Compensate for recoil, just like a player pulling down the mouse.
            wishYaw = std::atan2(d.x, d.z) - p.recoilYaw;
            wishPitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) - p.recoilPitch;
        }
        const float turnSpeed = 5.5f * dt; // radians per tick
        const float yawDiff = angleDiff(yaw, wishYaw);
        const float pitchDiff = wishPitch - pitch;
        yaw += std::clamp(yawDiff, -turnSpeed, turnSpeed);
        pitch = std::clamp(pitch + std::clamp(pitchDiff, -turnSpeed, turnSpeed), -1.2f, 1.2f);

        // --- Move: pick a new direction every few seconds ---
        if (--moveRem <= 0) {
            moveRem = 40 + static_cast<int>(rng.nextInt(120));
            const std::uint32_t choice = rng.nextInt(8);
            moveButtons = BTN_FORWARD;
            if (choice == 0) moveButtons = BTN_FORWARD | BTN_LEFT;
            if (choice == 1) moveButtons = BTN_FORWARD | BTN_RIGHT;
            if (choice == 2) moveButtons = BTN_LEFT;
            if (choice == 3) moveButtons = BTN_RIGHT;
            if (choice == 4) moveButtons = 0;
            if (rng.nextInt(3) == 0) moveButtons |= BTN_SPRINT;
            wanderYaw += rng.range(-1.6f, 1.6f);
        }

        Input in;
        in.yaw = yaw;
        in.pitch = pitch;
        in.buttons = moveButtons;

        // --- Fight: aim and fire as soon as view is on target ---
        const bool onTarget = target >= 0 && std::fabs(yawDiff) < 0.03f && std::fabs(pitchDiff) < 0.03f;
        if (target >= 0) {
            in.buttons &= ~static_cast<std::uint32_t>(BTN_SPRINT);
            if (targetDist > 12.0f) in.buttons |= BTN_AIM;
            if (onTarget) in.buttons |= BTN_FIRE;
            if (targetDist < 8.0f) in.buttons = (in.buttons & ~static_cast<std::uint32_t>(BTN_FORWARD)) | BTN_BACK;
        } else if (s.weapon.ammo < s.weapon.magazine / 2 && !s.weapon.reloading) {
            in.buttons |= BTN_RELOAD;
        }

        // --- Use attachments: toggle fire mode, fire underbarrel ---
        const bool hasUnderbarrel = game.weapon().underbarrel != UnderbarrelKind::None;
        const bool hasFireModes = game.weapon().fireModes;
        if (hasFireModes && t % 420 == 200) in.buttons |= BTN_FIRE_MODE;
        if (hasUnderbarrel) {
            const int phase = t % 600;
            if (phase == 300 || phase == 420) in.buttons |= BTN_UNDERBARREL; // 2 seconds of underbarrel weapon
            if (s.weapon.underbarrelActive) {
                // One click every 40 ticks (underbarrel only fires on new button press).
                in.buttons &= ~static_cast<std::uint32_t>(BTN_FIRE);
                if (onTarget && phase % 40 == 10) in.buttons |= BTN_FIRE;
            }
        }
        // Semi-auto and burst need a new click for every shot.
        if (s.weapon.fireMode != FIRE_MODE_AUTO && (t % 8) >= 4) in.buttons &= ~static_cast<std::uint32_t>(BTN_FIRE);
        // Weapon switch (M4): sometimes switch to pistol with key 2, sometimes back with scroll wheel.
        if (weaponSwitch) {
            const int phase = t % 900;
            if (phase == 650) in.buttons |= BTN_WEAPON_2;
            if (phase == 820) in.buttons |= (t / 900) % 2 == 0 ? BTN_WEAPON_SWAP : BTN_WEAPON_1;
        }

        // --- Jump, climb and slide so everything gets exercised ---
        if (--jumpRem <= 0) {
            jumpRem = 80 + static_cast<int>(rng.nextInt(200));
            if (rng.nextInt(3) == 0 && (in.buttons & BTN_SPRINT)) in.buttons |= BTN_CROUCH; // slide
            else in.buttons |= BTN_JUMP;
        } else if (jumpRem < 12 && target < 0) {
            in.buttons |= BTN_JUMP; // hold button briefly so mantling also triggers
        }

        rec.ticks.push_back(in);
        game.step(in);
    }
    return rec;
}

} // namespace

} // namespace milly
