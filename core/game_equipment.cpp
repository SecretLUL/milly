// Player equipment and world objects (M3): armor plates, knife,
// hand grenades (frag, flash, smoke), grenade launcher rounds,
// exploding barrels, enemy loot drops, flying helmets, smoke clouds.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace game_helpers;

namespace {

Mat4 barrelTransform(const Barrel& barrel) {
    return translation(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f}) *
           scaling({2.0f * BARREL_RADIUS, BARREL_HEIGHT, 2.0f * BARREL_RADIUS});
}

struct KnifeAttack {
    float duration = 0.5f;
    float hitDelay = 0.15f;
    float damage = 150.0f;
    float range = 2.0f;
    float lungeRange = 3.0f;
    float coneDeg = 55.0f;
    float shieldStagger = 0.65f;
    float lockAfter = 0.08f;
};

KnifeAttack knifeAttack(const KnifeValues& k, std::uint8_t type) {
    if (type == 1 || type == 2) {
        return {std::max(k.quickDuration, 0.05f), k.quickHitDelay, k.quickDamage, k.quickRange,
                std::max(k.quickRange, 2.3f), 60.0f, 0.65f, 0.02f};
    }
    if (type == 3) {
        return {std::max(k.heavyDuration, 0.05f), k.heavyHitDelay, k.heavyDamage, k.heavyRange,
                k.heavyRange + 0.3f, 50.0f, 1.15f, 0.06f};
    }
    return {std::max(k.duration, 0.05f), k.hitDelay, k.damage, k.range, k.lungeRange, 55.0f, 0.65f, 0.08f};
}

} // namespace

void Game::setSmoke(Vec3 pos) {
    SmokeCloud cloud;
    cloud.pos = pos;
    cloud.duration = values_->smoke.duration;
    cloud.radius = values_->smoke.radius;
    cloud.age = values_->smoke.buildup; // already fully expanded
    s_.smoke.push_back(cloud);
}

void Game::setTacticalGrenade(int type) {
    loadout_.tactical = tacticalFromGrenadeKind(type);
    loadout_.smoke = loadout_.tactical == TacticalKind::Smoke;
    s_.player.tacticalKind = tacticalToGrenadeKind(loadout_.tactical);
}

// ---------------------------------------------------------------------------
// Keys E (Plate), F (Knife), G and Q (Grenades)
// ---------------------------------------------------------------------------

void Game::handleEquipment(const Input& in) {
    PlayerState& p = s_.player;
    WeaponState& ws = s_.weapon;
    const float throwAnimDur = std::max(0.35f * perk_.throwTimeFactor, 0.08f);
    p.throwRatio = std::max(p.throwRatio - DT / throwAnimDur, 0.0f);
    p_.equipmentCooldown = std::max(p_.equipmentCooldown - DT, 0.0f);
    p_.doubleGTimer = std::max(p_.doubleGTimer - DT, 0.0f);
    const bool free = !p.dead && !p.downed && !p.bledOut && !p.mantling && p.revivingRatio <= 0.0f;

    // --- Knife (F = quick stab; equipped: LMB = slash combo, RMB = heavy stab) ---
    const KnifeValues& k = values_->knife;
    if (p_.knifeTime >= 0.0f) {
        if (p.dead || p.downed || p.bledOut) {
            p_.knifeTime = -1.0f;
            p_.knifeTarget = -1;
            p_.knifeHit = false;
            p.knifeRatio = 0.0f;
            p.knifeStabKind = 0;
            p_.lungeVel = {};
        } else {
            const KnifeAttack attack = knifeAttack(k, p.knifeStabKind);
            p_.knifeTime += DT;
            p.knifeRatio = std::clamp(p_.knifeTime / attack.duration, 0.0f, 1.0f);
            if (!p_.knifeHit && p_.knifeTime >= attack.hitDelay) {
                p_.knifeHit = true;
                p_.lungeVel = {};
                checkKnifeSlash();
            }
            if (p_.knifeTime >= attack.duration) {
                p_.knifeTime = -1.0f;
                p_.knifeTarget = -1;
                p.knifeRatio = 0.0f;
                p.knifeStabKind = 0;
                p_.lungeVel = {};
                p_.equipmentCooldown = attack.lockAfter;
            }
        }
    } else {
        // Structural guard: without an active knife timer, visible fraction is always exactly 0.
        p.knifeRatio = 0.0f;
        p.knifeStabKind = 0;
        if (free && !p.ksJuggernaut.suitActive && p.grenadeInHand == 0 && p.stimRatio <= 0.0f && !p.mortarAiming) {
            int startType = -1;
            if (p.knifeEquipped && p_.switchTarget < 0) {
                if ((in.buttons & BTN_FIRE) != 0 || newlyPressed(in.buttons, p_.prevButtons, BTN_KNIFE)) {
                    p_.knifeAltHand = !p_.knifeAltHand;
                    startType = p_.knifeAltHand ? 1 : 2;
                } else if (newlyPressed(in.buttons, p_.prevButtons, BTN_AIM)) {
                    startType = 3;
                }
            } else if (!p.knifeEquipped && newlyPressed(in.buttons, p_.prevButtons, BTN_KNIFE)) {
                startType = 0;
            }
            if (startType >= 0) {
                p.knifeStabKind = static_cast<std::uint8_t>(startType);
                const KnifeAttack attack = knifeAttack(k, p.knifeStabKind);
                p.plateRatio = 0.0f;
                ws.reloading = false;
                ws.reloadRatio = 0.0f;
                p_.knifeTime = 0.0f;
                p_.knifeHit = false;
                p_.knifeTarget = -1;
                p_.lungeVel = {};
                // Find target: closest living enemy in front of player within lunge range.
                const Vec3 forward{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
                float bestDist = attack.lungeRange + 0.01f;
                for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
                    const SoldierState& g = s_.soldiers[i];
                    if (!g.alive) continue;
                    const Vec3 d = horizontal(g.figure.pos - p.pos);
                    const float dist = length(d);
                    if (dist > bestDist || std::fabs(g.figure.pos.y - p.pos.y) > 1.2f) continue;
                    if (dist > 0.2f && dot(d * (1.0f / dist), forward) < std::cos(degToRad(40.0f))) continue;
                    if (!lineOfSightClear(eye(), g.figure.pos + Vec3{0.0f, 1.2f, 0.0f})) continue;
                    bestDist = dist;
                    p_.knifeTarget = static_cast<int>(i);
                }
                if (p_.knifeTarget >= 0 && bestDist > attack.range * 0.7f && attack.hitDelay > 0.0f) {
                    const Vec3 d = horizontal(s_.soldiers[static_cast<std::size_t>(p_.knifeTarget)].figure.pos - p.pos);
                    const float dist = bestDist - attack.range * 0.6f;
                    p_.lungeVel = normalized(d) * std::min(dist / attack.hitDelay, 14.0f);
                }
                emit(EventKind::KnifeSwing, eye());
                events_.back().value = startType;
            }
        }
    }

    // --- Insert armor plate (holding E inserts more sequentially; also works while sprinting) ---
    const ArmorValues& a = values_->armor;
    if (p.plateRatio > 0.0f) {
        if (p.dead || p.downed || p.bledOut || p.mantling || p_.knifeTime >= 0.0f || p.ksJuggernaut.suitActive) {
            p.plateRatio = 0.0f;
        } else {
            p.plateRatio += DT / std::max(a.insertDuration * perk_.plateFactor, 0.05f);
            if (p.plateRatio >= 1.0f) {
                const float armorFactor = s_.waves.hardcore ? values_->hardcore.playerArmorFactor : 1.0f;
                p.armor = std::min(p.armor + a.pointsPerPlate * armorFactor, p.armorMax);
                p.sparePlates = std::max(p.sparePlates - 1, 0);
                p.plateRatio = 0.0f;
                emit(EventKind::PlateDone, p.pos);
            }
        }
    } else if ((in.buttons & BTN_PLATE) && !p_.ePlateLock && free && !p.ksJuggernaut.suitActive &&
               p.sparePlates > 0 && p.armor < p.armorMax - 0.01f && p_.knifeTime < 0.0f &&
               p.grenadeInHand == 0) {
        p.plateRatio = 1.0e-4f;
        ws.reloading = false;
        ws.reloadRatio = 0.0f;
        emit(EventKind::PlateStart, p.pos);
    }

    // --- C4 remote detonator (key H / BTN_DETONATE_C4, anytime own C4 is active and no EMP or Juggernaut suit) ---
    if (free && !p.ksJuggernaut.suitActive && p.empRemaining <= 0.0f && p.hasC4Active && p_.knifeTime < 0.0f &&
        p.grenadeInHand == 0 && p.plateRatio <= 0.0f && newlyPressed(in.buttons, p_.prevButtons, BTN_DETONATE_C4)) {
        p_.doubleGTimer = 0.0f;
        p_.equipmentCooldown = 0.25f;
        detonateAllC4(activePlayer_);
        return;
    }

    // --- Grenades & lethal/tactical equipment ---
    const HandGrenadeValues& hg = values_->handGrenade;
    if (p.grenadeInHand != 0) {
        p.grenadeCook += DT;
        const std::uint32_t btn = p.grenadeInHand == GRENADE_FRAG ? BTN_GRENADE : BTN_TACTICAL;
        const float fuseMax = p.grenadeInHand == GRENADE_EMP
                                  ? values_->empGrenade.fuse
                                  : (p.grenadeInHand == GRENADE_CRYO ? values_->cryoGrenade.fuse : hg.fuse);
        if (p.grenadeCook >= fuseMax) {
            // Held too long: grenade detonates in hand.
            Grenade g;
            g.pos = eye() + Vec3{0.0f, -0.3f, 0.0f};
            g.kind = p.grenadeInHand;
            g.owner = static_cast<std::int8_t>(activePlayer_);
            p.grenadeInHand = 0;
            p.grenadeCook = 0.0f;
            detonateGrenade(g);
        } else if (!(in.buttons & btn) || p.dead) {
            if (!p.dead) throwGrenade(p.grenadeInHand, p.grenadeCook);
            p.grenadeInHand = 0;
            p.grenadeCook = 0.0f;
        }
    } else if (free && !p.ksJuggernaut.suitActive && p_.knifeTime < 0.0f && p.plateRatio <= 0.0f && p.stimRatio <= 0.0f) {
        int type = 0;
        const bool infGrenades = (s_.overdrive.midWaveEvent == MidWaveEvent::OverchargeFever);
        const LethalKind lethal =
            static_cast<LethalKind>(std::clamp(static_cast<int>(p.lethalKind), 0, LETHAL_COUNT - 1));
        if (newlyPressed(in.buttons, p_.prevButtons, BTN_GRENADE)) {
            if (lethal == LethalKind::Frag) {
                if (infGrenades || p.fragGrenades > 0) {
                    type = GRENADE_FRAG;
                    if (!infGrenades) --p.fragGrenades;
                }
            } else if (lethal == LethalKind::Molotov) {
                if (infGrenades || p.fragGrenades > 0) {
                    if (!infGrenades) --p.fragGrenades;
                    ws.reloading = false;
                    ws.reloadRatio = 0.0f;
                    throwGrenade(GRENADE_MOLOTOV, 0.0f);
                }
            } else if (lethal == LethalKind::C4) {
                if (p.empRemaining <= 0.0f && p.hasC4Active && ((!infGrenades && p.fragGrenades <= 0) || p_.doubleGTimer > 0.0f)) {
                    p_.doubleGTimer = 0.0f;
                    p_.equipmentCooldown = 0.25f;
                    detonateAllC4(activePlayer_);
                } else if (infGrenades || p.fragGrenades > 0) {
                    if (!infGrenades) --p.fragGrenades;
                    p_.doubleGTimer = 0.35f;
                    ws.reloading = false;
                    ws.reloadRatio = 0.0f;
                    throwGrenade(GRENADE_C4, 0.0f);
                } else if (p.empRemaining <= 0.0f && p.hasC4Active) {
                    p_.doubleGTimer = 0.0f;
                    detonateAllC4(activePlayer_);
                }
            } else if (lethal == LethalKind::Claymore) {
                if ((infGrenades || p.fragGrenades > 0) && p.onGround) {
                    const Vec3 forward{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
                    const Vec3 start = p.pos + Vec3{0.0f, 0.75f, 0.0f};
                    const RayHit wall = physics_.raycast(start, forward, 1.15f);
                    const float dist = wall.hit ? std::max(wall.distance - 0.30f, 0.30f) : 1.00f;
                    Vec3 target = p.pos + forward * dist;
                    const RayHit ground = physics_.raycast(target + Vec3{0.0f, 0.9f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.0f);
                    if (ground.hit) target.y = ground.pos.y;

                    // Cap at maxActive Claymores per player (remove oldest).
                    const int maxActive = std::max(values_->claymore.maxActive, 1);
                    int ownCount = 0;
                    int oldestIdx = -1;
                    for (std::size_t idx = 0; idx < s_.worldObjects.size(); ++idx) {
                        if (s_.worldObjects[idx].kind == WorldObjectKind::Claymore &&
                            static_cast<int>(s_.worldObjects[idx].owner) == activePlayer_) {
                            if (oldestIdx < 0) oldestIdx = static_cast<int>(idx);
                            ++ownCount;
                        }
                    }
                    if (ownCount >= maxActive && oldestIdx >= 0) {
                        s_.worldObjects.erase(s_.worldObjects.begin() + oldestIdx);
                    }
                    if (s_.worldObjects.size() >= 16) {
                        auto it = std::find_if(s_.worldObjects.begin(), s_.worldObjects.end(),
                                               [](const WorldObject& o) { return o.kind != WorldObjectKind::SupplyCrate; });
                        if (it != s_.worldObjects.end()) s_.worldObjects.erase(it);
                        else s_.worldObjects.erase(s_.worldObjects.begin());
                    }

                    WorldObject cm;
                    cm.kind = WorldObjectKind::Claymore;
                    cm.owner = static_cast<std::int8_t>(activePlayer_);
                    cm.pos = target;
                    cm.yaw = p.yaw;
                    cm.age = 0.0f;
                    cm.duration = 120.0f;
                    cm.charges = 1;
                    cm.armRem = values_->claymore.armTime;
                    cm.triggerRem = -1.0f;
                    s_.worldObjects.push_back(cm);

                    if (!infGrenades) --p.fragGrenades;
                    p.throwRatio = 0.8f;
                    p_.equipmentCooldown = std::max(0.30f * perk_.throwTimeFactor, 0.08f);
                    ws.reloading = false;
                    ws.reloadRatio = 0.0f;
                    emit(EventKind::ClaymorePlace, cm.pos);
                }
            } else if (lethal == LethalKind::ThrowingKnife) {
                if (infGrenades || p.fragGrenades > 0) {
                    if (!infGrenades) --p.fragGrenades;
                    ws.reloading = false;
                    ws.reloadRatio = 0.0f;
                    throwGrenade(GRENADE_THROWING_KNIFE, 0.0f);
                }
            }
        } else if (p.tacticalKind != GRENADE_STIM && newlyPressed(in.buttons, p_.prevButtons, BTN_TACTICAL) &&
                   (infGrenades || p.tacticalGrenades > 0)) {
            type = p.tacticalKind;
            if (!infGrenades) --p.tacticalGrenades;
        }
        if (type != 0) {
            p.grenadeInHand = type;
            p.grenadeCook = 0.0f;
            ws.reloading = false;
            ws.reloadRatio = 0.0f;
            emit(EventKind::GrenadePin, eye());
        }
    }
}

void Game::throwGrenade(int type, float cooked) {
    const PlayerState& p = s_.player;
    const HandGrenadeValues& hg = values_->handGrenade;
    const bool isKnife = type == GRENADE_THROWING_KNIFE;
    const float lift = isKnife ? 2.5f : hg.throwLift;
    const float pitch = std::clamp(p.pitch + p.recoilPitch + degToRad(lift), -1.4f, 1.4f);
    const Vec3 dir = lookDirection(p.yaw + p.recoilYaw, pitch);
    const Vec3 right{-std::cos(p.yaw), 0.0f, std::sin(p.yaw)};
    Grenade g;
    g.pos = eye() + dir * 0.3f + right * (isKnife ? 0.10f : 0.15f);
    // If a wall is directly in front of the face, start the grenade in front of the wall.
    const RayHit wall = physics_.raycast(eye(), normalized(g.pos - eye()), length(g.pos - eye()) + 0.1f);
    if (wall.hit) g.pos = eye();
    if (isKnife) {
        const ThrowingKnifeValues& tk = values_->throwingKnife;
        g.vel = dir * tk.speed + horizontal(p.vel) * 0.35f;
        g.kind = GRENADE_THROWING_KNIFE;
        g.damage = tk.damage;
        g.gravity = tk.gravity;
        g.headFactor = tk.headFactor;
        g.unarmoredDamageFactor = tk.unarmoredFactor;
        g.armoredDamageFactor = tk.armoredFactor;
        g.fuse = 0.0f;
        g.owner = static_cast<std::int8_t>(activePlayer_);
        s_.grenades.push_back(g);
        s_.player.throwRatio = 1.0f;
        p_.equipmentCooldown = std::max(0.25f * perk_.throwTimeFactor, 0.08f);
        emit(EventKind::ThrowingKnifeThrow, eye());
        return;
    }
    const float throwSpeed = type == GRENADE_C4 ? values_->c4.throwSpeed : hg.throwSpeed;
    const float fuseBase = type == GRENADE_EMP ? values_->empGrenade.fuse
                                               : (type == GRENADE_CRYO ? values_->cryoGrenade.fuse : hg.fuse);
    g.vel = dir * throwSpeed + horizontal(p.vel);
    g.kind = type;
    g.fuse = (type == GRENADE_MOLOTOV || type == GRENADE_C4) ? 0.0f : std::max(fuseBase - cooked, 0.05f);
    g.owner = static_cast<std::int8_t>(activePlayer_);
    s_.grenades.push_back(g);
    s_.player.throwRatio = 1.0f;
    p_.equipmentCooldown = std::max(0.35f * perk_.throwTimeFactor, 0.08f);
    emit(EventKind::GrenadeThrow, eye());
}

// Move grenades: launcher grenades explode on first impact.
// Hand grenades bounce, roll to a stop, and detonate after the fuse.
void Game::moveGrenades() {
    const GrenadeLauncherValues& gl = values_->grenadeLauncher;
    const HandGrenadeValues& hg = values_->handGrenade;
    for (std::size_t i = 0; i < s_.grenades.size();) {
        Grenade& g = s_.grenades[i];
        g.age += DT;
        bool detonate = false;
        bool removeWithoutDetonation = false;

        // RPG-7 fires in game.cpp with boltEffect == Rocket -> immediately adopt as GRENADE_ROCKET.
        if (g.kind == GRENADE_BOLT && static_cast<ProjectileEffect>(g.boltEffect) == ProjectileEffect::Rocket) {
            g.kind = GRENADE_ROCKET;
            emit(EventKind::RocketLaunch, g.pos);
        }

        if (g.kind == GRENADE_ROCKET) {
            moveRocket(g, detonate);
        } else if (g.kind == GRENADE_MOLOTOV) {
            moveMolotov(g, hg, detonate);
        } else if (g.kind == GRENADE_C4) {
            moveC4(g, hg, removeWithoutDetonation);
        } else if (g.kind == GRENADE_SHURIKEN) {
            moveShuriken(g, removeWithoutDetonation);
        } else if (g.kind == GRENADE_THROWING_KNIFE) {
            moveThrowingKnife(g, removeWithoutDetonation);
        } else if (g.kind == GRENADE_BOLT) {
            moveBolt(g, detonate);
        } else if (g.kind == GRENADE_LAUNCHER) {
            moveLauncherGrenade(g, gl, detonate);
        } else {
            moveHandGrenade(g, hg, detonate);
        }

        if (removeWithoutDetonation) {
            s_.grenades.erase(s_.grenades.begin() + static_cast<std::ptrdiff_t>(i));
        } else if (detonate) {
            const Grenade copy = g;
            s_.grenades.erase(s_.grenades.begin() + static_cast<std::ptrdiff_t>(i));
            detonateGrenade(copy);
        } else {
            ++i;
        }
    }
}

// Rocket (RPG): one tick of flight; detonate = impact on world, player, enemy, barrel, or sentry.
void Game::moveRocket(Grenade& g, bool& detonate) {
    const float grav = g.gravity > 0.0f ? g.gravity : values_->rpg.projectileGravity;
    g.vel.y -= grav * DT;
    const Vec3 step = g.vel * DT;
    const float dist = length(step);
    Vec3 pos = g.pos + step;
    if (dist > 1.0e-5f) {
        const Vec3 dir = step * (1.0f / dist);
        float nearest = dist;
        const RayHit wall = physics_.raycast(g.pos, dir, dist);
        if (wall.hit) {
            nearest = wall.distance;
            detonate = true;
        }
        if (g.fromEnemy || isFriendlyFireActive()) {
            auto checkPlayer = [&](const PlayerState& ps) {
                if (ps.dead || ps.downed || ps.bledOut) return;
                const Vec3 center = ps.pos + Vec3{0.0f, 0.9f, 0.0f};
                const float along = std::clamp(dot(center - g.pos, dir), 0.0f, nearest);
                if (length(center - (g.pos + dir * along)) > 0.6f) return;
                nearest = along;
                detonate = true;
            };
            if (!coopActive_) {
                if (g.fromEnemy) checkPlayer(s_.player);
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (!g.fromEnemy && p == g.owner) continue;
                    if (isPlayerTargetable(p)) checkPlayer(slots_[static_cast<std::size_t>(p)].player);
                }
            }
        }
        for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
            const SoldierState& soldier = s_.soldiers[si];
            if (!soldier.alive || g.fromEnemy) continue;
            const bool isVex = soldier.type == EnemyType::CommanderVex;
            const float vexScale = isVex ? std::max(1.0f, soldier.figure.bulk) : 1.0f;
            const Vec3 sCenter =
            soldier.figure.pos + Vec3{0.0f, isVex ? (1.05f * vexScale) : (soldier.figure.quadruped ? 0.45f : 0.9f), 0.0f};
            if (length(sCenter - g.pos) > dist + (isVex ? (2.2f * vexScale) : 2.0f)) continue;
            for (const FigurePart& part : computePose(soldier.figure)) {
                if (part.kind == BodyPartKind::Weapon) continue;
                const float d = rayHitsBox(g.pos, dir, part.world);
                if (d >= 0.0f && d < nearest) {
                    nearest = d;
                    detonate = true;
                    g.directHit = true;
                }
            }
            if (soldier.type == EnemyType::Shieldbearer) {
                const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
                const Mat4 parts[5] = {sg.plateBottom, sg.plateTop, sg.plateLeft, sg.plateRight, sg.window};
                for (int sIdx = 0; sIdx < (soldier.shieldWindow ? 5 : 4); ++sIdx) {
                    const float d = rayHitsBox(g.pos, dir, parts[sIdx]);
                    if (d >= 0.0f && d < nearest) {
                        nearest = d;
                        detonate = true;
                        g.directHit = true;
                    }
                }
            }
            if (isVex) {
                const std::uint8_t mask = vexModuleMaskFor(si);
                const Mat4 modules[4] = {
                    computeVexRocketPod(soldier.figure).box,
                    computeVexEnergyModule(soldier.figure, true).box,
                    computeVexEnergyModule(soldier.figure, false).box,
                    computeVexArmor(soldier.figure).box,
                };
                for (int m = 0; m < 4; ++m) {
                    if ((mask & static_cast<std::uint8_t>(1u << m)) == 0) continue;
                    const float d = rayHitsBox(g.pos, dir, modules[m]);
                    if (d >= 0.0f && d < nearest) {
                        nearest = d;
                        detonate = true;
                        g.directHit = true;
                    }
                }
            }
        }
        if (!s_.barrels.empty()) {
            int barrel = -1;
            const float d = rayHitsBarrel(g.pos, dir, dist, &barrel);
            if (barrel >= 0 && d < nearest) {
                nearest = d;
                detonate = true;
            }
        }
        if (!s_.sentries.empty() && !g.fromEnemy) {
            int sentry = -1;
            const float d = rayHitsSentry(g.pos, dir, dist, &sentry);
            if (sentry >= 0 && d < nearest) {
                nearest = d;
                detonate = true;
            }
        }
        if (detonate) pos = g.pos + dir * std::max(nearest - 0.05f, 0.0f);
    }
    g.pos = pos;
    if (g.age > 10.0f) detonate = true;
}

// Molotov: one tick of flight; detonate = shatters on world, enemy, or player.
void Game::moveMolotov(Grenade& g, const HandGrenadeValues& hg, bool& detonate) {
    // Molotov cocktail: shatters on first impact with world or enemy and spawns a fire patch.
    g.vel.y -= hg.gravity * DT;
    const Vec3 step = g.vel * DT;
    const float dist = length(step);
    Vec3 pos = g.pos + step;
    if (dist > 1.0e-5f) {
        const Vec3 dir = step * (1.0f / dist);
        float nearest = dist;
        const RayHit wall = physics_.raycast(g.pos, dir, dist + 0.06f);
        if (wall.hit) {
            nearest = std::max(wall.distance - 0.05f, 0.0f);
            detonate = true;
        }
        for (const SoldierState& soldier : s_.soldiers) {
            if (!soldier.alive || g.fromEnemy) continue;
            const bool isVex = soldier.type == EnemyType::CommanderVex;
            if (isVex) {
                const float vexScale = std::max(1.0f, soldier.figure.bulk);
                const Vec3 sCenter = soldier.figure.pos + Vec3{0.0f, 1.05f * vexScale, 0.0f};
                if (length(sCenter - g.pos) > dist + 2.2f * vexScale) continue;
                const Vec3 dFlat{dir.x, 0.0f, dir.z};
                const float d2 = dFlat.x * dFlat.x + dFlat.z * dFlat.z;
                float along = 0.0f;
                if (d2 > 1.0e-5f) {
                    along = std::clamp(((soldier.figure.pos.x - g.pos.x) * dFlat.x +
                                        (soldier.figure.pos.z - g.pos.z) * dFlat.z) / d2,
                                       0.0f, nearest);
                }
                const Vec3 hit = g.pos + dir * along;
                const Vec3 axis{soldier.figure.pos.x,
                                std::clamp(hit.y, soldier.figure.pos.y + 0.4f,
                                           soldier.figure.pos.y + 2.0f * vexScale),
                                soldier.figure.pos.z};
                if (length(axis - hit) < 0.55f * vexScale) {
                    nearest = along;
                    detonate = true;
                }
                continue;
            }
            const Vec3 center = soldier.figure.pos + Vec3{0.0f, 0.9f, 0.0f};
            if (length(center - g.pos) > dist + 1.5f) continue;
            const float along = std::clamp(dot(center - g.pos, dir), 0.0f, nearest);
            if (length(center - (g.pos + dir * along)) < 0.55f) {
                nearest = along;
                detonate = true;
            }
        }
        if (g.fromEnemy || isFriendlyFireActive()) {
            auto checkPlayer = [&](const PlayerState& ps) {
                if (ps.dead || ps.downed || ps.bledOut) return;
                const Vec3 center = ps.pos + Vec3{0.0f, 0.9f, 0.0f};
                const float along = std::clamp(dot(center - g.pos, dir), 0.0f, nearest);
                if (length(center - (g.pos + dir * along)) < 0.6f) {
                    nearest = along;
                    detonate = true;
                }
            };
            if (!coopActive_) {
                if (g.fromEnemy) checkPlayer(s_.player);
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (!g.fromEnemy && p == g.owner) continue;
                    if (isPlayerTargetable(p)) checkPlayer(slots_[static_cast<std::size_t>(p)].player);
                }
            }
        }
        if (detonate) pos = g.pos + dir * nearest;
    }
    g.pos = pos;
    g.spin += 8.0f * DT;
    if (g.age > 8.0f) detonate = true;
}

// C4: one tick of flight; sticks to first surface (removeWithoutDetonation).
void Game::moveC4(Grenade& g, const HandGrenadeValues& hg, bool& removeWithoutDetonation) {
    // C4 explosive charge: flies briefly and sticks to the first hit surface as WorldObjectKind::C4.
    g.vel.y -= hg.gravity * DT;
    const Vec3 step = g.vel * DT;
    const float dist = length(step);
    if (dist > 1.0e-5f) {
        const Vec3 dir = step * (1.0f / dist);
        const RayHit wall = physics_.raycast(g.pos, dir, dist + 0.06f);
        if (wall.hit) {
            const Vec3 stickPos = g.pos + dir * std::max(wall.distance - 0.03f, 0.0f);
            const bool onWall = std::fabs(wall.normal.y) < 0.7f;
            const float stickYaw = onWall ? std::atan2(wall.normal.x, wall.normal.z)
                                          : std::atan2(g.vel.x, g.vel.z);

            const int maxActive = std::max(values_->c4.maxActive, 1);
            int ownCount = 0;
            int oldestIdx = -1;
            for (std::size_t idx = 0; idx < s_.worldObjects.size(); ++idx) {
                if (s_.worldObjects[idx].kind == WorldObjectKind::C4 && s_.worldObjects[idx].owner == g.owner) {
                    if (oldestIdx < 0) oldestIdx = static_cast<int>(idx);
                    ++ownCount;
                }
            }
            if (ownCount >= maxActive && oldestIdx >= 0) {
                s_.worldObjects.erase(s_.worldObjects.begin() + oldestIdx);
            }
            if (s_.worldObjects.size() >= 16) {
                auto it = std::find_if(s_.worldObjects.begin(), s_.worldObjects.end(),
                                       [](const WorldObject& o) { return o.kind != WorldObjectKind::SupplyCrate; });
                if (it != s_.worldObjects.end()) s_.worldObjects.erase(it);
                else s_.worldObjects.erase(s_.worldObjects.begin());
            }

            WorldObject c4;
            c4.kind = WorldObjectKind::C4;
            c4.owner = g.owner;
            c4.pos = stickPos;
            c4.yaw = stickYaw;
            c4.age = 0.0f;
            c4.duration = 180.0f;
            c4.charges = onWall ? 1 : 0; // 1 = vertical wall, 0 = flat on floor/ceiling
            s_.worldObjects.push_back(c4);

            if (!coopActive_) {
                s_.player.hasC4Active = true;
            } else if (g.owner >= 0 && g.owner < MAX_COOP_PLAYERS &&
                       slots_[static_cast<std::size_t>(g.owner)].occupied) {
                slots_[static_cast<std::size_t>(g.owner)].player.hasC4Active = true;
            }

            emit(EventKind::C4Stick, stickPos);
            events_.back().player = g.owner;
            removeWithoutDetonation = true;
        } else {
            g.pos = g.pos + step;
            g.spin += 5.0f * DT;
        }
    }
    if (!removeWithoutDetonation && g.age > 8.0f) removeWithoutDetonation = true;
}

// Phantom shuriken: one tick of flight; hits player or wall (removeWithoutDetonation).
void Game::moveShuriken(Grenade& g, bool& removeWithoutDetonation) {
    // Phantom shuriken: flies fast with a slight arc, spins rapidly, hits player capsule or wall.
    g.vel.y -= g.gravity * DT;
    g.spin += 28.0f * DT;
    const Vec3 step = g.vel * DT;
    const float dist = length(step);
    if (dist > 1.0e-5f) {
        const Vec3 dir = step * (1.0f / dist);
        const RayHit wall = physics_.raycast(g.pos, dir, dist);
        float nearest = wall.hit ? wall.distance : dist;
        int hitPlayer = -1;
        Vec3 hitPos = g.pos + dir * nearest;

        auto checkPlayerCapsule = [&](const PlayerState& ps, int slot) {
            if (ps.dead || ps.downed || ps.bledOut) return;
            const float y0 = ps.pos.y + 0.20f;
            const float y1 = ps.pos.y + ps.eyeHeight + 0.12f;
            const Vec3 pBottom{ps.pos.x, y0, ps.pos.z};
            const Vec3 pTop{ps.pos.x, y1, ps.pos.z};
            const float xz2 = dir.x * dir.x + dir.z * dir.z;
            float tCand[5] = {
                0.0f,
                nearest,
                std::clamp(dot(pBottom - g.pos, dir), 0.0f, nearest),
                std::clamp(dot(pTop - g.pos, dir), 0.0f, nearest),
                0.0f,
            };
            if (xz2 > 1.0e-6f) {
                const float tXz =
                    ((ps.pos.x - g.pos.x) * dir.x + (ps.pos.z - g.pos.z) * dir.z) / xz2;
                tCand[4] = std::clamp(tXz, 0.0f, nearest);
            }
            float bestT = nearest + 1.0f;
            for (float tk : tCand) {
                const Vec3 q = g.pos + dir * tk;
                const float cy = std::clamp(q.y, y0, y1);
                const float d = length(q - Vec3{ps.pos.x, cy, ps.pos.z});
                if (d <= 0.40f && tk < bestT) {
                    bestT = tk;
                }
            }
            if (bestT <= nearest) {
                nearest = bestT;
                hitPlayer = slot;
                hitPos = g.pos + dir * bestT;
            }
        };

        if (!coopActive_) {
            checkPlayerCapsule(s_.player, 0);
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (isPlayerTargetable(p)) checkPlayerCapsule(slots_[static_cast<std::size_t>(p)].player, p);
            }
        }

        if (hitPlayer >= 0) {
            float sf = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                           ? values_->waveRisk.noRegenDamageFactor
                           : 1.0f;
            if (s_.waves.hardcore) sf *= values_->hardcore.enemyDamageFactor;
            const Vec3 fromPos = g.pos - dir * 1.5f;
            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyShuriken, EnemyType::Phantom});
            if (coopActive_) {
                const PlayerContextScope ctx(*this, hitPlayer);
                damagePlayer(g.damage * sf, fromPos);
            } else {
                damagePlayer(g.damage * sf, fromPos);
            }
            emit(EventKind::KnifeHit, hitPos);
            events_.back().player = -1;
            removeWithoutDetonation = true;
        } else if (ksTurretCheckShurikenHit(g.pos, dir, nearest,
                                            g.damage * (s_.waves.hardcore ? values_->hardcore.enemyDamageFactor : 1.0f))) {
            removeWithoutDetonation = true;
        } else if (wall.hit) {
            emitImpact(EventKind::Impact, wall.pos, wall.normal, dir, 0.55f, 0.0f);
            removeWithoutDetonation = true;
        } else {
            g.pos = g.pos + step;
        }
    }
    if (!removeWithoutDetonation && g.age > 3.5f) removeWithoutDetonation = true;
}

void Game::spawnStuckThrowingKnife(Vec3 pos, float yaw, float pitch, int ownerSlot) {
    const int maxStuck = std::max(values_->throwingKnife.maxStuck, 1);
    int ownCount = 0;
    int oldestIdx = -1;
    for (std::size_t idx = 0; idx < s_.worldObjects.size(); ++idx) {
        if (s_.worldObjects[idx].kind == WorldObjectKind::ThrowingKnife &&
            static_cast<int>(s_.worldObjects[idx].owner) == ownerSlot) {
            if (oldestIdx < 0) oldestIdx = static_cast<int>(idx);
            ++ownCount;
        }
    }
    if (ownCount >= maxStuck && oldestIdx >= 0) {
        s_.worldObjects.erase(s_.worldObjects.begin() + oldestIdx);
    }
    if (s_.worldObjects.size() >= 20) {
        auto it = std::find_if(s_.worldObjects.begin(), s_.worldObjects.end(),
                               [](const WorldObject& o) { return o.kind != WorldObjectKind::SupplyCrate; });
        if (it != s_.worldObjects.end()) s_.worldObjects.erase(it);
        else s_.worldObjects.erase(s_.worldObjects.begin());
    }
    WorldObject kn;
    kn.kind = WorldObjectKind::ThrowingKnife;
    kn.owner = static_cast<std::int8_t>(ownerSlot);
    kn.pos = pos;
    kn.yaw = yaw;
    kn.age = 0.0f;
    kn.duration = values_->throwingKnife.lifetime;
    kn.charges = 1;
    // Pack pitch [-1.6..1.6] into unsigned armRem [0.4..3.6] so co-op snapshots preserve blade angle cleanly.
    kn.armRem = std::clamp(pitch + 2.0f, 0.2f, 3.8f);
    kn.triggerRem = -1.0f;
    s_.worldObjects.push_back(kn);
}

// Throwing Knife: fast, silent high-arc lethal projectile; 1-hit kills regular enemies and drops retrievable knife.
void Game::moveThrowingKnife(Grenade& g, bool& removeWithoutDetonation) {
    const ThrowingKnifeValues& tk = values_->throwingKnife;
    const float grav = g.gravity > 0.0f ? g.gravity : tk.gravity;
    g.vel.y -= grav * DT;
    g.spin += 22.0f * DT;
    const Vec3 step = g.vel * DT;
    const float dist = length(step);
    if (dist <= 1.0e-5f) {
        if (g.age > 6.0f) removeWithoutDetonation = true;
        return;
    }
    const Vec3 dir = step * (1.0f / dist);
    float nearest = dist;
    bool hit = false;
    Vec3 wallNormal{0.0f, 1.0f, 0.0f};
    int bestSoldier = -1, bestPart = -1;
    int bestTeammate = -1, bestTeammatePart = -1;
    int barrelHit = -1;
    int sentryHit = -1;

    const RayHit wall = physics_.raycast(g.pos, dir, dist);
    if (wall.hit) {
        nearest = wall.distance;
        wallNormal = wall.normal;
        hit = true;
    }
    for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
        const SoldierState& soldier = s_.soldiers[si];
        if (!soldier.alive || g.fromEnemy) continue;
        const bool isVex = soldier.type == EnemyType::CommanderVex;
        const float vexScale = isVex ? std::max(1.0f, soldier.figure.bulk) : 1.0f;
        const Vec3 sCenter =
            soldier.figure.pos + Vec3{0.0f, isVex ? (1.05f * vexScale) : (soldier.figure.quadruped ? 0.45f : 0.9f), 0.0f};
        if (length(sCenter - g.pos) > dist + (isVex ? (2.2f * vexScale) : 2.0f)) continue;
        const FigurePose pose = computePose(soldier.figure);
        const bool helmetOff = soldier.type == EnemyType::Juggernaut && !soldier.helmet;
        for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
            if (pose[static_cast<std::size_t>(t)].kind == BodyPartKind::Weapon) continue;
            if (helmetOff && pose[static_cast<std::size_t>(t)].kind == BodyPartKind::Helmet) continue;
            const float d = rayHitsBox(g.pos, dir, pose[static_cast<std::size_t>(t)].world);
            if (d >= 0.0f && d < nearest) {
                nearest = d;
                hit = true;
                bestSoldier = static_cast<int>(si);
                bestPart = t;
            }
        }
        if (soldier.type == EnemyType::Shieldbearer) {
            const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
            const Mat4 plates[4] = {sg.plateBottom, sg.plateTop, sg.plateLeft, sg.plateRight};
            for (const Mat4& p : plates) {
                const float d = rayHitsBox(g.pos, dir, p);
                if (d >= 0.0f && d < nearest) {
                    nearest = d;
                    hit = true;
                    bestSoldier = static_cast<int>(si);
                    bestPart = PART_SHIELD_PLATE;
                }
            }
            if (soldier.shieldWindow) {
                const float d = rayHitsBox(g.pos, dir, sg.window);
                if (d >= 0.0f && d < nearest) {
                    nearest = d;
                    hit = true;
                    bestSoldier = static_cast<int>(si);
                    bestPart = PART_SHIELD_WINDOW;
                }
            }
        }
    }
    if (!s_.barrels.empty()) {
        int barrel = -1;
        const float d = rayHitsBarrel(g.pos, dir, dist, &barrel);
        if (barrel >= 0 && d < nearest) {
            nearest = d;
            hit = true;
            barrelHit = barrel;
            bestSoldier = -1;
        }
    }
    if (!s_.sentries.empty() && !g.fromEnemy) {
        int sentry = -1;
        const float d = rayHitsSentry(g.pos, dir, dist, &sentry);
        if (sentry >= 0 && d < nearest) {
            nearest = d;
            hit = true;
            sentryHit = sentry;
            barrelHit = -1;
            bestSoldier = -1;
        }
    }
    if (!g.fromEnemy && canPlayerHitOtherPlayers()) {
        int ffSlot = -1, ffPart = -1;
        const float d = rayHitsTeammate(g.pos, dir, nearest, g.owner, &ffSlot, &ffPart);
        if (ffSlot >= 0 && d >= 0.0f && d < nearest) {
            nearest = d;
            hit = true;
            bestTeammate = ffSlot;
            bestTeammatePart = ffPart;
            bestSoldier = -1;
            barrelHit = -1;
            sentryHit = -1;
        }
    }

    if (!hit) {
        g.pos = g.pos + step;
        if (g.age > 6.0f) removeWithoutDetonation = true;
        return;
    }

    const Vec3 hitPos = g.pos + dir * nearest;
    const float yawK = std::atan2(dir.x, dir.z);
    const float pitchK = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    const PlayerContextScope ctx(*this, g.fromEnemy ? -1 : g.owner);
    const SourceScope src(source_, {KillSource::Grenade, -1});

    if (bestSoldier >= 0) {
        const std::size_t idx = static_cast<std::size_t>(bestSoldier);
        const SoldierState& soldier = s_.soldiers[idx];
        const float baseDmg = g.damage > 0.0f ? g.damage : tk.damage;
        if (bestPart == PART_SHIELD_PLATE) {
            emit(EventKind::ShieldHit, hitPos);
            showHit(idx, static_cast<int>(BodyPartKind::Chest), hitPos, dir * (BULLET_IMPULSE * 0.4f), true, false);
        } else {
            const BodyPartKind partKind = bestPart == PART_SHIELD_WINDOW ? BodyPartKind::Head
                                                                         : static_cast<BodyPartKind>(bestPart);
            const bool isHead = partKind == BodyPartKind::Head || partKind == BodyPartKind::Helmet;
            const bool isArmored = isHeavyArmored(soldier.type) || soldier.type == EnemyType::CommanderVex || soldier.armored;
            const float zoneFactor = isHead ? tk.headFactor : 1.0f;
            const float armorFac = isArmored ? tk.armoredFactor : tk.unarmoredFactor;
            damageSoldier(idx, baseDmg * zoneFactor * armorFac, static_cast<int>(partKind), hitPos,
                          dir * (BULLET_IMPULSE * 0.9f), HitKind::Knife, isArmored);
        }
        emitImpact(EventKind::ThrowingKnifeStick, hitPos, dir * -1.0f, dir, 1.0f, 0.0f);
        // Drop retrievable knife at the floor beneath the impact point so player can reclaim it.
        Vec3 dropPos = hitPos;
        const RayHit floorHit = physics_.raycast(hitPos + Vec3{0.0f, 0.35f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.0f);
        if (floorHit.hit) dropPos = floorHit.pos + Vec3{0.0f, 0.04f, 0.0f};
        spawnStuckThrowingKnife(dropPos, yawK, 0.95f, g.owner);
    } else if (bestTeammate >= 0) {
        const BodyPartKind pt = static_cast<BodyPartKind>(bestTeammatePart);
        const bool isHead = pt == BodyPartKind::Head || pt == BodyPartKind::Helmet;
        const float baseDmg = g.damage > 0.0f ? g.damage : tk.damage;
        if (pvpActive_) {
            const float pvpDmg = isHead ? (baseDmg * tk.headFactor) : baseDmg;
            damagePvpOpponent(bestTeammate, pvpDmg * values_->pvp.globalFactor, g.pos, hitPos, bestTeammatePart,
                              HitKind::Knife, false);
        } else {
            damageTeammateFriendlyFire(bestTeammate, baseDmg * (isHead ? tk.headFactor : 1.0f), g.pos, hitPos, isHead);
        }
        emitImpact(EventKind::ThrowingKnifeStick, hitPos, dir * -1.0f, dir, 1.0f, 0.0f);
        Vec3 dropPos = hitPos;
        const RayHit floorHit = physics_.raycast(hitPos + Vec3{0.0f, 0.35f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.0f);
        if (floorHit.hit) dropPos = floorHit.pos + Vec3{0.0f, 0.04f, 0.0f};
        spawnStuckThrowingKnife(dropPos, yawK, 0.95f, g.owner);
    } else if (sentryHit >= 0) {
        damageSentry(static_cast<std::size_t>(sentryHit), (g.damage > 0.0f ? g.damage : tk.damage) * tk.armoredFactor,
                     hitPos, dir);
        emitImpact(EventKind::ThrowingKnifeStick, hitPos, dir * -1.0f, dir, 0.85f, 0.0f);
        Vec3 dropPos = hitPos;
        const RayHit floorHit = physics_.raycast(hitPos + Vec3{0.0f, 0.35f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.0f);
        if (floorHit.hit) dropPos = floorHit.pos + Vec3{0.0f, 0.04f, 0.0f};
        spawnStuckThrowingKnife(dropPos, yawK, 0.95f, g.owner);
    } else if (barrelHit >= 0) {
        damageBarrel(static_cast<std::size_t>(barrelHit), g.damage > 0.0f ? g.damage : tk.damage);
        emitImpact(EventKind::ThrowingKnifeStick, hitPos, dir * -1.0f, dir, 0.8f, 0.0f);
    } else {
        // Missed enemy: stick cleanly into wall/ground for retrieval!
        const Vec3 stuckPos = hitPos - dir * 0.03f;
        emitImpact(EventKind::ThrowingKnifeStick, stuckPos, wallNormal, dir, 0.7f, 0.0f);
        spawnStuckThrowingKnife(stuckPos, yawK, pitchK, g.owner);
    }
    removeWithoutDetonation = true;
}

// Crossbow bolt: one tick of flight/sticking including hit effect; detonate = bolt triggers.
void Game::moveBolt(Grenade& g, bool& detonate) {
    // Tactical crossbow: fast, flat bolt. Hits directly (with hit zones),
    // explosive bolts stick briefly until fuse and detonate; flash/smoke bolts trigger on impact.
    const ProjectileEffect effect = static_cast<ProjectileEffect>(g.boltEffect);
    if (g.resting) {
        if (g.stuckToSoldier >= 0 && g.stuckToSoldier < static_cast<int>(s_.soldiers.size()) &&
            s_.soldiers[static_cast<std::size_t>(g.stuckToSoldier)].alive) {
            g.pos = s_.soldiers[static_cast<std::size_t>(g.stuckToSoldier)].figure.pos + g.stuckOffset;
        }
        g.fuse -= DT;
        if (g.fuse <= 0.0f || g.age > 8.0f) detonate = true;
    } else {
        g.vel.y -= g.gravity * DT;
        const Vec3 step = g.vel * DT;
        const float dist = length(step);
        Vec3 pos = g.pos + step;
        bool hit = false;
        int bestSoldier = -1, bestPart = -1;
        int bestTeammate = -1, bestTeammatePart = -1;
        int barrelHit = -1;
        int sentryHit = -1;
        Vec3 wallNormal{};
        if (dist > 1.0e-5f) {
            const Vec3 dir = step * (1.0f / dist);
            float nearest = dist;
            const RayHit wall = physics_.raycast(g.pos, dir, dist);
            if (wall.hit) {
                nearest = wall.distance;
                wallNormal = wall.normal;
                hit = true;
            }
            for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                const SoldierState& soldier = s_.soldiers[si];
                if (!soldier.alive || g.fromEnemy) continue;
                const bool isVex = soldier.type == EnemyType::CommanderVex;
                const float vexScale = isVex ? std::max(1.0f, soldier.figure.bulk) : 1.0f;
                const Vec3 sCenter =
            soldier.figure.pos + Vec3{0.0f, isVex ? (1.05f * vexScale) : (soldier.figure.quadruped ? 0.45f : 0.9f), 0.0f};
                if (length(sCenter - g.pos) > dist + (isVex ? (2.2f * vexScale) : 2.0f)) continue;
                const FigurePose pose = computePose(soldier.figure);
                const bool helmetOff = soldier.type == EnemyType::Juggernaut && !soldier.helmet;
                for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                    if (pose[static_cast<std::size_t>(t)].kind == BodyPartKind::Weapon) continue;
                    if (helmetOff && pose[static_cast<std::size_t>(t)].kind == BodyPartKind::Helmet) continue;
                    const float d = rayHitsBox(g.pos, dir, pose[static_cast<std::size_t>(t)].world);
                    if (d >= 0.0f && d < nearest) {
                        nearest = d;
                        hit = true;
                        bestSoldier = static_cast<int>(si);
                        bestPart = t;
                        barrelHit = -1;
                    }
                }
                // Shieldbearer (Breacher): steel plate + destructible glass viewport catch bolts.
                if (soldier.type == EnemyType::Shieldbearer) {
                    const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
                    const Mat4 plates[4] = {sg.plateBottom, sg.plateTop, sg.plateLeft, sg.plateRight};
                    for (const Mat4& p : plates) {
                        const float d = rayHitsBox(g.pos, dir, p);
                        if (d >= 0.0f && d < nearest) {
                            nearest = d;
                            hit = true;
                            bestSoldier = static_cast<int>(si);
                            bestPart = PART_SHIELD_PLATE;
                            barrelHit = -1;
                        }
                    }
                    if (soldier.shieldWindow) {
                        const float d = rayHitsBox(g.pos, dir, sg.window);
                        if (d >= 0.0f && d < nearest) {
                            nearest = d;
                            hit = true;
                            bestSoldier = static_cast<int>(si);
                            bestPart = PART_SHIELD_WINDOW;
                            barrelHit = -1;
                        }
                    }
                }
                if (soldier.type == EnemyType::Pyro && soldier.tankIntact) {
                    const float d = rayHitsBox(g.pos, dir, computePyroTank(soldier.figure).box);
                    if (d >= 0.0f && d < nearest) {
                        nearest = d;
                        hit = true;
                        bestSoldier = static_cast<int>(si);
                        bestPart = PART_PYRO_TANK;
                        barrelHit = -1;
                    }
                }
                if (soldier.type == EnemyType::Technician && soldier.droneActive) {
                    const float d = rayHitsBox(g.pos, dir, computeTechnicianDrone(soldier.figure).box);
                    if (d >= 0.0f && d < nearest) {
                        nearest = d;
                        hit = true;
                        bestSoldier = static_cast<int>(si);
                        bestPart = PART_TECHNICIAN_DRONE;
                        barrelHit = -1;
                    }
                }
                if (isVex) {
                    const std::uint8_t mask = vexModuleMaskFor(si);
                    auto checkVex = [&](std::uint8_t bit, int partId, const VexModuleGeometry& geom) {
                        if ((mask & bit) == 0) return;
                        const float d = rayHitsBox(g.pos, dir, geom.box);
                        if (d >= 0.0f && d < nearest) {
                            nearest = d;
                            hit = true;
                            bestSoldier = static_cast<int>(si);
                            bestPart = partId;
                            barrelHit = -1;
                        }
                    };
                    checkVex(0x01u, PART_VEX_ROCKET_POD, computeVexRocketPod(soldier.figure));
                    checkVex(0x02u, PART_VEX_MODULE_LEFT, computeVexEnergyModule(soldier.figure, true));
                    checkVex(0x04u, PART_VEX_MODULE_RIGHT, computeVexEnergyModule(soldier.figure, false));
                    checkVex(0x08u, PART_VEX_ARMOR, computeVexArmor(soldier.figure));
                }
            }
            if (!s_.barrels.empty()) {
                int barrel = -1;
                const float d = rayHitsBarrel(g.pos, dir, dist, &barrel);
                if (barrel >= 0 && d < nearest) {
                    nearest = d;
                    hit = true;
                    barrelHit = barrel;
                    sentryHit = -1;
                    bestSoldier = -1;
                }
            }
            if (!s_.sentries.empty() && !g.fromEnemy) {
                int sentry = -1;
                const float d = rayHitsSentry(g.pos, dir, dist, &sentry);
                if (sentry >= 0 && d < nearest) {
                    nearest = d;
                    hit = true;
                    sentryHit = sentry;
                    barrelHit = -1;
                    bestSoldier = -1;
                }
            }
            if (!g.fromEnemy && canPlayerHitOtherPlayers()) {
                int ffSlot = -1, ffPart = -1;
                const float d = rayHitsTeammate(g.pos, dir, nearest, g.owner, &ffSlot, &ffPart);
                if (ffSlot >= 0 && d >= 0.0f && d < nearest) {
                    nearest = d;
                    hit = true;
                    bestTeammate = ffSlot;
                    bestTeammatePart = ffPart;
                    bestSoldier = -1;
                    barrelHit = -1;
                    sentryHit = -1;
                }
            }
            if (hit) {
                const Vec3 hitPos = g.pos + dir * nearest;
                pos = hitPos - dir * 0.04f;
                {
                    const PlayerContextScope ctx(*this, g.fromEnemy ? -1 : g.owner);
                    const SourceScope src(source_, {KillSource::Weapon, g.weapon});

                    if (bestSoldier >= 0) {
                        boltHitsSoldier(g, bestSoldier, bestPart, hitPos, dir);
                    } else if (bestTeammate >= 0) {
                        const BodyPartKind pt = static_cast<BodyPartKind>(bestTeammatePart);
                        const bool head = pt == BodyPartKind::Head || pt == BodyPartKind::Helmet;
                        const bool body = pt == BodyPartKind::Chest || pt == BodyPartKind::Hips;
                        if (pvpActive_) {
                            const PvpValues& pv = values_->pvp;
                            const float dmg = head ? (pv.crossbowBodyDamage * pv.headFactorCap)
                                                   : (body ? pv.crossbowBodyDamage : pv.crossbowLimbDamage);
                            damagePvpOpponent(bestTeammate, dmg * pv.globalFactor, g.pos, hitPos, bestTeammatePart,
                                              HitKind::Bullet, false);
                        } else {
                            const float zone = head ? g.headFactor : (body ? g.bodyFactor : g.limbFactor);
                            damageTeammateFriendlyFire(bestTeammate, g.damage * zone, g.pos, hitPos, head);
                        }
                    } else if (sentryHit >= 0) {
                        damageSentry(static_cast<std::size_t>(sentryHit), g.damage * g.armoredDamageFactor,
                                     hitPos, dir);
                    } else if (barrelHit >= 0) {
                        emitImpact(EventKind::Impact, hitPos, {}, dir, 0.7f, 0.0f);
                        damageBarrel(static_cast<std::size_t>(barrelHit), g.damage);
                    } else {
                        emitImpact(EventKind::Impact, hitPos, wallNormal, dir, 0.5f, 0.0f);
                        float tIn = 0.0f, tOut = 0.0f;
                        const int block = findBlock(g.pos, dir, nearest, &tIn, &tOut);
                        if (block >= 0) {
                            const BlockKind bType = map_.blocks[static_cast<std::size_t>(block)].kind;
                            if (bType == BlockKind::Target || bType == BlockKind::TargetWall) {
                                s_.marks.push_back({hitPos, wallNormal});
                                if (s_.marks.size() > MAX_BULLET_HOLES) s_.marks.erase(s_.marks.begin());
                            }
                        }
                    }
                }

                if (effect == ProjectileEffect::ExplosiveBolt && g.fuse > 0.0f) {
                    g.resting = true;
                    g.vel = {};
                    if (bestSoldier >= 0 && s_.soldiers[static_cast<std::size_t>(bestSoldier)].alive) {
                        g.stuckToSoldier = bestSoldier;
                        g.stuckOffset = pos - s_.soldiers[static_cast<std::size_t>(bestSoldier)].figure.pos;
                    }
                } else {
                    detonate = true;
                }
            }
        }
        g.pos = pos;
        if (g.age > 8.0f) detonate = true;
    }
}

// Crossbow bolt hits an enemy (shield, helmet, armor, hit zones, burn).
void Game::boltHitsSoldier(Grenade& g, int bestSoldier, int bestPart, Vec3 hitPos, Vec3 dir) {
    g.directHit = true;
    const std::size_t idx = static_cast<std::size_t>(bestSoldier);
    const SoldierState& soldier = s_.soldiers[idx];
    ++s_.waves.hits;
    if (g.weapon >= 0 && g.weapon < WEAPON_COUNT) {
        ++s_.hud.weapons[static_cast<std::size_t>(g.weapon)].hits;
    }
    if (!soldier.dummy) {
        s_.hud.longestHit =
            std::max(s_.hud.longestHit, length(hitPos - eye()));
    }
    if (bestPart == PART_SHIELD_PLATE) {
        SoldierInternal& intern = soldiers_[idx];
        intern.alert = 3.0f;
        s_.soldiers[idx].hitFlash = 0.4f;
        s_.hud.hitmarker = 1.0f;
        s_.hud.hitmarkerHead = false;
        s_.hud.hitmarkerKill = false;
        s_.hud.hitmarkerArmor = true;
        emit(EventKind::ShieldHit, hitPos);
        if (map_.waves) startCombat(idx, false);
        const bool strongAp = g.helmetPenetration || g.armoredDamageFactor > 1.05f;
        if (strongAp && values_->shieldbearer.shieldApFactor > 0.0f) {
            const float apDamage = g.damage * g.bodyFactor *
                                   values_->shieldbearer.shieldApFactor *
                                   g.armoredDamageFactor;
            damageSoldier(idx, apDamage, static_cast<int>(BodyPartKind::Chest), hitPos,
                          dir * (BULLET_IMPULSE * 0.45f), HitKind::Bullet, true);
        } else {
            showHit(idx, static_cast<int>(BodyPartKind::Chest), hitPos,
                    dir * (BULLET_IMPULSE * 0.35f), true, false);
            if (!events_.empty() && events_.back().kind == EventKind::EnemyHit) {
                events_.back().value |= 16; // blocked: metal sparks, no pain sound
            }
        }
    } else if (bestPart == PART_SHIELD_WINDOW) {
        SoldierInternal& intern = soldiers_[idx];
        intern.alert = 3.0f;
        if (map_.waves) startCombat(idx, false);
        if (g.helmetPenetration) {
            intern.windowRem = 0.0f;
            s_.soldiers[idx].shieldWindow = false;
            emit(EventKind::ShieldWindowHit, hitPos);
            events_.back().value = 1;
            damageSoldier(idx, g.damage * g.headFactor * g.unarmoredDamageFactor,
                          static_cast<int>(BodyPartKind::Head), hitPos, dir * BULLET_IMPULSE,
                          HitKind::Bullet, false);
        } else {
            intern.windowRem -= g.damage * g.armoredDamageFactor;
            const bool shattered = intern.windowRem <= 0.0f;
            if (shattered) {
                intern.windowRem = 0.0f;
                s_.soldiers[idx].shieldWindow = false;
            }
            s_.soldiers[idx].hitFlash = 1.0f;
            s_.hud.hitmarker = 1.0f;
            s_.hud.hitmarkerHead = false;
            s_.hud.hitmarkerKill = false;
            s_.hud.hitmarkerArmor = true;
            emit(EventKind::ShieldWindowHit, hitPos);
            events_.back().value = shattered ? 1 : 0;
            showHit(idx, static_cast<int>(BodyPartKind::Head), hitPos,
                    dir * (BULLET_IMPULSE * 0.45f), true, true);
            if (!shattered && !events_.empty() &&
                events_.back().kind == EventKind::EnemyHit) {
                events_.back().value |= 16;
            }
        }
    } else if (bestPart == PART_PYRO_TANK) {
        hitPyroTank(idx, g.damage * g.armoredDamageFactor, hitPos, dir);
    } else if (bestPart == PART_TECHNICIAN_DRONE) {
        hitEngineerDrone(idx, g.damage * g.armoredDamageFactor, hitPos, dir);
    } else if (bestPart >= PART_VEX_ROCKET_POD && bestPart <= PART_VEX_ARMOR) {
        hitVexModule(idx, bestPart, g.damage * g.armoredDamageFactor, hitPos, dir);
    } else {
        const BodyPartKind pt = static_cast<BodyPartKind>(bestPart);
        const bool head = pt == BodyPartKind::Head || pt == BodyPartKind::Helmet;
        const bool body = pt == BodyPartKind::Chest || pt == BodyPartKind::Hips;
        const float zone = head ? g.headFactor : (body ? g.bodyFactor : g.limbFactor);
        float protection = 1.0f;
        bool armored = false;
        bool helmetBlocked = false;
        if (isHeavyArmored(soldier.type)) {
            const bool jug = soldier.type == EnemyType::Juggernaut;
            const float aFac = jug ? values_->juggernaut.armorFactor : values_->armored.armorFactor;
            if (head && soldier.helmet && g.helmetPenetration) {
                emit(EventKind::HelmetHit, hitPos);
                knockHelmetOff(idx, hitPos, dir);
            } else if (head && soldier.helmet) {
                SoldierInternal& intern = soldiers_[idx];
                intern.helmetRem -= g.damage * zone * aFac * g.armoredDamageFactor;
                s_.soldiers[idx].helmetHpFraction =
                    (intern.helmetMax > 0.0f) ? std::clamp(intern.helmetRem / intern.helmetMax, 0.0f, 1.0f) : 0.0f;
                intern.alert = 3.0f;
                s_.soldiers[idx].hitFlash = 1.0f;
                s_.hud.hitmarker = 1.0f;
                s_.hud.hitmarkerHead = false;
                s_.hud.hitmarkerKill = false;
                s_.hud.hitmarkerArmor = true;
                emit(EventKind::HelmetHit, hitPos);
                showHit(idx, bestPart, hitPos, dir * BULLET_IMPULSE, true, true);
                if (map_.waves) startCombat(idx, false);
                if (intern.helmetRem <= 0.0f) knockHelmetOff(idx, hitPos, dir);
                helmetBlocked = true;
            }
            if (!helmetBlocked) {
                const bool limbs = jug && !head && !body;
                if (body) protection = aFac * g.armoredDamageFactor;
                else if (limbs) protection = std::min(values_->juggernaut.limbFactor * g.armoredDamageFactor, 1.0f);
                else protection = g.unarmoredDamageFactor;
                armored = body || limbs;
            }
        } else if (soldier.type == EnemyType::CommanderVex) {
            const CommanderVexValues& cv = values_->commanderVex;
            if (body) {
                protection = cv.armorFactor * g.armoredDamageFactor;
                armored = true;
            } else if (!head) {
                protection = std::min(cv.limbFactor * g.armoredDamageFactor, 1.0f);
                armored = true;
            } else {
                protection = cv.headFactor * g.unarmoredDamageFactor;
            }
        } else {
            const bool armoredSpot = soldier.armored && (head || body);
            if (armoredSpot) protection = values_->dummy.armorFactor;
            protection *= armoredSpot ? g.armoredDamageFactor : g.unarmoredDamageFactor;
            armored = armoredSpot;
        }
        if (!helmetBlocked) {
            damageSoldier(idx, g.damage * zone * protection, bestPart, hitPos, dir * BULLET_IMPULSE,
                          HitKind::Bullet, armored);
            if (g.burnDuration > 0.0f && g.burnDamage > 0.0f && s_.soldiers[idx].alive) {
                soldiers_[idx].burnRem = g.burnDuration;
                soldiers_[idx].burnDamage = g.burnDamage;
                soldiers_[idx].burnSource = source_;
                soldiers_[idx].burnPlayer = activePlayer_;
                s_.soldiers[idx].burning = g.burnDuration;
            }
        }
    }
}

// Grenade launcher / Grenadier round: one tick of flight; detonate = first impact.
void Game::moveLauncherGrenade(Grenade& g, const GrenadeLauncherValues& gl, bool& detonate) {
    const float grav = g.gravity > 0.0f ? g.gravity : gl.gravity;
    g.vel.y -= grav * DT;
    const Vec3 step = g.vel * DT;
    const float dist = length(step);
    Vec3 pos = g.pos + step;
    if (dist > 1.0e-5f) {
        const Vec3 dir = step * (1.0f / dist);
        float nearest = dist;
        const RayHit wall = physics_.raycast(g.pos, dir, dist);
        if (wall.hit) {
            nearest = wall.distance;
            detonate = true;
        }
        // A Grenadier's grenade (24.11.2026) flies past enemies and detonates on direct player hit.
        if (g.fromEnemy || isFriendlyFireActive()) {
            auto checkPlayer = [&](const PlayerState& ps) {
                if (ps.dead || ps.downed || ps.bledOut) return;
                const Vec3 center = ps.pos + Vec3{0.0f, 0.9f, 0.0f};
                const float along = std::clamp(dot(center - g.pos, dir), 0.0f, nearest);
                if (length(center - (g.pos + dir * along)) > 0.6f) return;
                nearest = along;
                detonate = true;
            };
            if (!coopActive_) {
                if (g.fromEnemy) checkPlayer(s_.player);
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (!g.fromEnemy && p == g.owner) continue;
                    if (isPlayerTargetable(p)) checkPlayer(slots_[static_cast<std::size_t>(p)].player);
                }
            }
        }
        for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
            const SoldierState& soldier = s_.soldiers[si];
            if (!soldier.alive || g.fromEnemy) continue;
            const bool isVex = soldier.type == EnemyType::CommanderVex;
            const float vexScale = isVex ? std::max(1.0f, soldier.figure.bulk) : 1.0f;
            const Vec3 sCenter =
            soldier.figure.pos + Vec3{0.0f, isVex ? (1.05f * vexScale) : (soldier.figure.quadruped ? 0.45f : 0.9f), 0.0f};
            if (length(sCenter - g.pos) > dist + (isVex ? (2.2f * vexScale) : 2.0f)) continue;
            for (const FigurePart& part : computePose(soldier.figure)) {
                if (part.kind == BodyPartKind::Weapon) continue;
                const float d = rayHitsBox(g.pos, dir, part.world);
                if (d >= 0.0f && d < nearest) {
                    nearest = d;
                    detonate = true;
                    g.directHit = true;
                }
            }
            if (soldier.type == EnemyType::Shieldbearer) {
                const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
                const Mat4 parts[5] = {sg.plateBottom, sg.plateTop, sg.plateLeft, sg.plateRight, sg.window};
                for (int sIdx = 0; sIdx < (soldier.shieldWindow ? 5 : 4); ++sIdx) {
                    const float d = rayHitsBox(g.pos, dir, parts[sIdx]);
                    if (d >= 0.0f && d < nearest) {
                        nearest = d;
                        detonate = true;
                        g.directHit = true;
                    }
                }
            }
            if (isVex) {
                const std::uint8_t mask = vexModuleMaskFor(si);
                const Mat4 modules[4] = {
                    computeVexRocketPod(soldier.figure).box,
                    computeVexEnergyModule(soldier.figure, true).box,
                    computeVexEnergyModule(soldier.figure, false).box,
                    computeVexArmor(soldier.figure).box,
                };
                for (int m = 0; m < 4; ++m) {
                    if ((mask & static_cast<std::uint8_t>(1u << m)) == 0) continue;
                    const float d = rayHitsBox(g.pos, dir, modules[m]);
                    if (d >= 0.0f && d < nearest) {
                        nearest = d;
                        detonate = true;
                        g.directHit = true;
                    }
                }
            }
        }
        if (!s_.barrels.empty()) {
            int barrel = -1;
            const float d = rayHitsBarrel(g.pos, dir, dist, &barrel);
            if (barrel >= 0 && d < nearest) {
                nearest = d;
                detonate = true;
            }
        }
        if (!s_.sentries.empty() && !g.fromEnemy) {
            int sentry = -1;
            const float d = rayHitsSentry(g.pos, dir, dist, &sentry);
            if (sentry >= 0 && d < nearest) {
                nearest = d;
                detonate = true;
            }
        }
        if (detonate) pos = g.pos + dir * std::max(nearest - 0.05f, 0.0f);
    }
    g.pos = pos;
    if (g.age > 8.0f) detonate = true;
}

// Hand grenades (frag, flash, smoke, EMP ...): flight, bounce, roll out, fuse.
void Game::moveHandGrenade(Grenade& g, const HandGrenadeValues& hg, bool& detonate) {
    // Hand grenade: flies, bounces, rolls to a stop.
    if (!g.resting) {
        g.vel.y -= hg.gravity * DT;
        Vec3 step = g.vel * DT;
        // At most two bounces per tick.
        for (int bounce = 0; bounce < 2; ++bounce) {
            const float dist = length(step);
            if (dist < 1.0e-5f) break;
            const Vec3 dir = step * (1.0f / dist);
            const RayHit wall = physics_.raycast(g.pos, dir, dist + 0.06f);
            if (!wall.hit) {
                g.pos = g.pos + step;
                break;
            }
            const float until = std::max(wall.distance - 0.06f, 0.0f);
            g.pos = g.pos + dir * until;
            const Vec3 n = wall.normal;
            const float normalVel = dot(g.vel, n);
            if (normalVel < 0.0f) {
                const Vec3 tangent = g.vel - n * normalVel;
                if (-normalVel > 2.0f) emit(EventKind::GrenadeBounce, g.pos, std::min(-normalVel / 10.0f, 1.0f));
                g.vel = tangent * (1.0f - hg.friction) - n * (normalVel * hg.bounce);
            }
            step = dir * (dist - until);
            step = step - n * dot(step, n);
            // If nearly still on a flat surface, come to rest.
            if (n.y > 0.7f && length(g.vel) < 0.8f) {
                g.resting = true;
                g.vel = {};
                break;
            }
        }
        g.spin += length(g.vel) * DT * 4.0f;
    }
    g.fuse -= DT;
    if (g.fuse <= 0.0f || g.age > 30.0f) detonate = true;
}

void Game::detonateGrenade(const Grenade& g) {
    // Co-op: safely switch owner context (and fully restore previous active player).
    const PlayerContextScope ctx(*this, g.fromEnemy ? -1 : g.owner);

    // What do kills from this explosion count toward? (M4b)
    DamageSource q{KillSource::Grenade, -1};
    if (g.kind == GRENADE_LAUNCHER || g.kind == GRENADE_BOLT || g.kind == GRENADE_ROCKET) q = {KillSource::Weapon, g.weapon};
    if (g.fromEnemy) q = {KillSource::Other, -1};
    const SourceScope src(source_, q);
    switch (g.kind) {
    case GRENADE_ROCKET: {
        const WeaponValues& rw = values_->rpg;
        const float rad = g.radius > 0.0f ? g.radius : rw.explosionRadius;
        const float dmg = g.damage > 0.0f ? g.damage : rw.damage;
        const float selfDmg = g.damage > 0.0f ? g.selfDamageFactor : rw.selfDamageFactor;
        const float armFactor = g.damage > 0.0f ? g.armoredDamageFactor : rw.armoredDamageFactor;
        const float unarmFactor = g.damage > 0.0f ? g.unarmoredDamageFactor : rw.unarmoredDamageFactor;
        const std::size_t evStart = events_.size();
        {
            const PlayerDamageScope dmgCtx(
                playerDamage_,
                g.fromEnemy ? PlayerDamageContext{DownedCause::VexRocket, g.ownerEnemy}
                            : PlayerDamageContext{DownedCause::SelfRocket, EnemyType::Soldier});
            explode(g.pos, rad, dmg, g.fromEnemy ? 1.0f : selfDmg, g.fromEnemy, g.burnDamage, g.burnDuration,
                    armFactor, unarmFactor, g.directHit && !g.fromEnemy);
        }
        for (std::size_t k = evStart; k < events_.size(); ++k) {
            if (events_[k].kind == EventKind::Explosion) {
                events_[k].value = EXPLOSION_ROCKET;
                break;
            }
        }
        if (g.fireZone && !g.fromEnemy) {
            Vec3 groundPos = g.pos;
            const RayHit ground = physics_.raycast(g.pos + Vec3{0.0f, 0.55f, 0.0f}, {0.0f, -1.0f, 0.0f}, 5.5f);
            if (ground.hit) groundPos = ground.pos;
            const float zoneRadius = std::clamp(rad * 0.50f, 3.2f, 6.0f);
            const float zoneDur = std::max(g.burnDuration, 4.5f);
            const float zoneDps = std::max(g.burnDamage, 28.0f);
            spawnFireZoneWithValues(groundPos, g.owner, zoneRadius, zoneDur, zoneDps);
        }
        break;
    }
    case GRENADE_MOLOTOV: {
        const MolotovValues& mw = values_->molotov;
        // Direct impact damage in tight shatter radius (player Molotov on enemies).
        if (!g.fromEnemy && mw.impactDamage > 0.0f) {
            for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                if (!s_.soldiers[si].alive) continue;
                const bool isVex = s_.soldiers[si].type == EnemyType::CommanderVex;
                const float vexScale = isVex ? std::max(1.0f, s_.soldiers[si].figure.bulk) : 1.0f;
                const Vec3 center = isVex
                                        ? Vec3{s_.soldiers[si].figure.pos.x,
                                               std::clamp(g.pos.y, s_.soldiers[si].figure.pos.y + 0.4f,
                                                          s_.soldiers[si].figure.pos.y + 2.0f * vexScale),
                                               s_.soldiers[si].figure.pos.z}
                                        : (s_.soldiers[si].figure.pos + Vec3{0.0f, 0.9f, 0.0f});
                const float maxD = isVex ? (1.4f * vexScale) : 2.0f;
                const float d = length(center - g.pos);
                if (d > maxD) continue;
                const float frac = 1.0f - d / maxD;
                s_.soldiers[si].burning = std::max(s_.soldiers[si].burning, 0.8f);
                damageSoldier(si, mw.impactDamage * frac, static_cast<int>(BodyPartKind::Chest), center, {},
                              HitKind::Burn, false);
            }
            if (isFriendlyFireActive()) {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (p == activePlayer_ || !isPlayerTargetable(p)) continue;
                    const Vec3 center = slots_[static_cast<std::size_t>(p)].player.pos + Vec3{0.0f, 0.9f, 0.0f};
                    const float d = length(center - g.pos);
                    if (d > 2.0f) continue;
                    const float frac = 1.0f - d / 2.0f;
                    damageTeammateFriendlyFire(p, mw.impactDamage * frac, g.pos, center, false);
                }
            }
        }
        Vec3 groundPos = g.pos;
        const RayHit ground = physics_.raycast(g.pos + Vec3{0.0f, 0.45f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.5f);
        if (ground.hit) groundPos = ground.pos;
        if (g.fromEnemy) {
            spawnFireZoneWithValues(groundPos, -1, g.radius > 0.0f ? g.radius : mw.radius,
                                     g.burnDuration > 0.0f ? g.burnDuration : mw.duration,
                                     g.burnDamage > 0.0f ? g.burnDamage : mw.damagePerSec);
        } else {
            spawnFireZone(groundPos, g.owner);
        }
        emit(EventKind::MolotovBreak, g.pos);
        sound(g.pos, values_->perception.hearRangeExplosion * 0.45f, false);
        break;
    }
    case GRENADE_EMP:
        if (g.fromEnemy) detonateEmpGrenade(g.pos + Vec3{0.0f, 0.15f, 0.0f});
        else detonatePlayerEmpGrenade(g.pos + Vec3{0.0f, 0.15f, 0.0f}, g.owner);
        break;
    case GRENADE_CRYO:
        detonateCryoGrenade(g.pos + Vec3{0.0f, 0.15f, 0.0f}, g.owner);
        break;
    case GRENADE_THROWING_KNIFE:
    case GRENADE_SHURIKEN:
        break;
    case GRENADE_BOLT: {
        const ProjectileEffect effect = static_cast<ProjectileEffect>(g.boltEffect);
        if (effect == ProjectileEffect::ExplosiveBolt && g.radius > 0.0f) {
            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::SelfLauncher, EnemyType::Soldier});
            explode(g.pos, g.radius, g.damage, g.selfDamageFactor, false, g.burnDamage, g.burnDuration,
                    g.armoredDamageFactor, g.unarmoredDamageFactor, g.directHit);
        } else if (effect == ProjectileEffect::FlashBolt) {
            flashbang(g.pos + Vec3{0.0f, 0.15f, 0.0f});
        } else if (effect == ProjectileEffect::SmokeBolt) {
            SmokeCloud cloud;
            cloud.pos = g.pos;
            cloud.duration = values_->smoke.duration;
            cloud.radius = values_->smoke.radius;
            cloud.age = std::min(values_->smoke.buildup * 0.25f, values_->smoke.duration * 0.1f);
            s_.smoke.push_back(cloud);
            emit(EventKind::SmokeStart, g.pos);
        }
        break;
    }
    case GRENADE_LAUNCHER: {
        const GrenadeLauncherValues& gl = values_->grenadeLauncher;
        const float rad = g.radius > 0.0f ? g.radius : gl.radius;
        const float dmg = g.damage > 0.0f ? g.damage : gl.damage;
        const float selfDmg = g.damage > 0.0f ? g.selfDamageFactor : gl.selfDamageFactor;
        // A Grenadier's grenade does not hurt enemies (like enemy hand grenades; Ammar, 24.11.2026)
        // and hits players for full damage.
        shotUnderbarrel_ = g.underbarrel;
        {
            const PlayerDamageScope dmgCtx(
                playerDamage_,
                g.fromEnemy ? PlayerDamageContext{DownedCause::EnemyGrenade, EnemyType::Grenadier}
                            : PlayerDamageContext{DownedCause::SelfLauncher, EnemyType::Soldier});
            explode(g.pos, rad, dmg, g.fromEnemy ? 1.0f : selfDmg, g.fromEnemy, g.burnDamage, g.burnDuration,
                    g.armoredDamageFactor, g.unarmoredDamageFactor, g.directHit && !g.fromEnemy);
        }
        shotUnderbarrel_ = false;
        if (!g.fromEnemy && !g.isClusterChild) {
            const OverdriveValues& od = values_->overdrive;
            int clusterCount = static_cast<int>(g.bonusCluster);
            if (const int cgTier = upgradeTier(RunUpgrade::ClusterGrenades); cgTier > 0) {
                clusterCount += (cgTier == 1 ? od.clusterCountT1 : (cgTier == 2 ? od.clusterCountT2 : od.clusterCountT3));
            }
            if (clusterCount > 0) spawnClusterMiniGrenades(g, clusterCount);
        }
        break;
    }
    case GRENADE_FRAG:
        if (g.fromEnemy) {
            const EnemyGrenadeValues& eg = values_->enemyGrenade;
            // Enemies do not kill each other with their grenades (Ammar, 24.11.2026).
            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyGrenade, g.ownerEnemy});
            explode(g.pos + Vec3{0.0f, 0.15f, 0.0f}, eg.radius, eg.damage, 1.0f, true);
        } else {
            const FragValues& fv = values_->frag;
            const float baseDmg = pvpActive_ ? values_->pvp.fragDamage : fv.damage;
            const float fragDmg = g.damage > 0.0f ? g.damage : baseDmg;
            const float fragRad = g.radius > 0.0f ? g.radius : fv.radius;
            const float selfDmg = g.damage > 0.0f ? g.selfDamageFactor : fv.selfDamageFactor;
            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::SelfGrenade, EnemyType::Soldier});
            explode(g.pos + Vec3{0.0f, 0.15f, 0.0f}, fragRad, fragDmg, selfDmg);
            if (!g.isClusterChild) {
                const OverdriveValues& od = values_->overdrive;
                int clusterCount = static_cast<int>(g.bonusCluster);
                if (const int cgTier = upgradeTier(RunUpgrade::ClusterGrenades); cgTier > 0) {
                    clusterCount += (cgTier == 1 ? od.clusterCountT1 : (cgTier == 2 ? od.clusterCountT2 : od.clusterCountT3));
                }
                if (clusterCount > 0) spawnClusterMiniGrenades(g, clusterCount);
            }
        }
        break;
    case GRENADE_FLASH:
        flashbang(g.pos + Vec3{0.0f, 0.15f, 0.0f});
        break;
    case GRENADE_SMOKE: {
        SmokeCloud cloud;
        cloud.pos = g.pos;
        cloud.duration = values_->smoke.duration;
        cloud.radius = values_->smoke.radius;
        s_.smoke.push_back(cloud);
        emit(EventKind::SmokeStart, g.pos);
        break;
    }
    default:
        break;
    }
}

// Player EMP Grenade (TacticalKind::Emp): electromagnetic pulse that stuns nearby enemies,
// reveals/disrupts Infiltrators & Phantoms, disables Technician drones & sentry turrets,
// and forces Shieldbearers' shields open.
void Game::detonatePlayerEmpGrenade(Vec3 pos, int ownerSlot) {
    const EmpGrenadeValues& ev = values_->empGrenade;
    emit(EventKind::EmpExplosion, pos, ev.radius);
    events_.back().player = static_cast<std::int8_t>(ownerSlot);
    sound(pos, values_->perception.hearRangeExplosion * 0.45f, false);

    auto inRange = [&](Vec3 target) -> bool {
        const float d = length(target - pos);
        if (d > ev.radius) return false;
        if (d > 2.5f) {
            const RayHit wall = physics_.raycast(pos, normalized(target - pos), d);
            if (wall.hit && wall.distance < d - 0.3f) return false;
        }
        return true;
    };

    bool hitAny = false;
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        SoldierState& g = s_.soldiers[i];
        if (!g.alive) continue;
        const Vec3 center = g.figure.pos + Vec3{0.0f, g.figure.quadruped ? 0.45f : 0.9f, 0.0f};
        if (!inRange(center)) continue;
        hitAny = true;
        SoldierInternal& intern = soldiers_[i];
        const bool isBoss = isBossEnemy(g.type);
        const float bossScale = isBoss ? 0.60f : 1.0f;

        // 1. Brief electromagnetic stun + disruption across all nearby enemies.
        const float stun = ev.stunDuration * bossScale;
        intern.staggerTimer = std::max(intern.staggerTimer, stun);
        g.staggered = true;
        intern.empDisruptTimer = std::max(intern.empDisruptTimer, ev.disruptDuration * bossScale);
        g.empDisrupted = intern.empDisruptTimer;
        intern.alert = std::max(intern.alert, 3.0f);
        g.hitFlash = std::max(g.hitFlash, 0.85f);
        if (map_.waves) {
            startCombat(i, false);
            navForSoldier(i).stopAgent(intern.agent);
        }

        // 2. Reveal & disrupt stealth specialists (Infiltrator / Phantom): cancel stealth smoke & teleport counter.
        if (g.type == EnemyType::Infiltrator || g.type == EnemyType::Phantom) {
            intern.empDisruptTimer = std::max(intern.empDisruptTimer, ev.disruptDuration);
            g.empDisrupted = intern.empDisruptTimer;
            intern.smokeRetreatRem = 0.0f;
            if (g.type == EnemyType::Phantom) {
                intern.teleportCooldown = std::max(intern.teleportCooldown, ev.disruptDuration);
            }
        }

        // 3. Disrupt Shieldbearer: pop ballistic shield wide open!
        if (g.type == EnemyType::Shieldbearer) {
            g.shieldOpen = 1.0f;
            intern.staggerTimer = std::max(intern.staggerTimer, ev.shieldOpenTime);
        }

        // 4. Disable Technician shield drone!
        if (g.type == EnemyType::Technician && g.droneActive) {
            const Vec3 dronePos = g.figure.pos + Vec3{0.0f, 1.85f, 0.0f};
            hitEngineerDrone(i, ev.droneDamage, dronePos, normalized(dronePos - pos));
        }
    }

    // 5. Disable/destroy nearby enemy Technician Sentry turrets.
    for (std::size_t si = s_.sentries.size(); si-- > 0;) {
        const Vec3 sPos = s_.sentries[si].pos + Vec3{0.0f, 0.5f, 0.0f};
        if (!inRange(sPos)) continue;
        hitAny = true;
        damageSentry(si, ev.turretDamage, sPos, normalized(sPos - pos));
    }

    // 6. 1v1 PvP: apply brief EMP HUD disruption to opponent in radius.
    if (pvpActive_) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (p == ownerSlot || !isPlayerTargetable(p)) continue;
            PlayerState& opp = slots_[static_cast<std::size_t>(p)].player;
            if (!inRange(opp.pos + Vec3{0.0f, 0.9f, 0.0f})) continue;
            hitAny = true;
            opp.empRemaining = std::max(opp.empRemaining, 2.5f);
            slots_[static_cast<std::size_t>(p)].internal.empShockRem =
                std::max(slots_[static_cast<std::size_t>(p)].internal.empShockRem, 1.0f);
        }
    }

    if (hitAny) {
        s_.hud.hitmarker = 1.0f;
        s_.hud.hitmarkerHead = false;
        s_.hud.hitmarkerKill = false;
        s_.hud.hitmarkerArmor = false;
    }
}

// Cryo / Concussion Grenade (TacticalKind::Cryo): frost blast that heavily slows enemies
// (~45% speed for ~5s) and lowers their accuracy & fire rate.
void Game::detonateCryoGrenade(Vec3 pos, int ownerSlot) {
    const CryoGrenadeValues& cv = values_->cryoGrenade;
    emit(EventKind::CryoBurst, pos, cv.radius);
    events_.back().player = static_cast<std::int8_t>(ownerSlot);
    sound(pos, values_->perception.hearRangeExplosion * 0.45f, false);

    bool hitAny = false;
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        SoldierState& g = s_.soldiers[i];
        if (!g.alive) continue;
        const Vec3 center = g.figure.pos + Vec3{0.0f, g.figure.quadruped ? 0.45f : 0.9f, 0.0f};
        const float d = length(center - pos);
        if (d > cv.radius) continue;
        if (d > 2.0f) {
            const RayHit wall = physics_.raycast(pos, normalized(center - pos), d);
            if (wall.hit && wall.distance < d - 0.3f) continue;
        }
        hitAny = true;
        SoldierInternal& intern = soldiers_[i];
        const float frac = 1.0f - d / std::max(cv.radius, 0.5f);
        const float bossScale = isBossEnemy(g.type) ? 0.65f : 1.0f;
        const float dur = cv.slowDuration * (0.60f + 0.40f * frac) * bossScale;
        intern.cryoTimer = std::max(intern.cryoTimer, dur);
        g.cryoSlow = intern.cryoTimer;
        intern.aiTimer = 0.0f; // apply slowed nav speed immediately
        g.hitFlash = std::max(g.hitFlash, 0.7f);
        if (map_.waves) startCombat(i, false);
        if (cv.impactDamage > 0.0f) {
            const float dmg = cv.impactDamage * (0.45f + 0.55f * frac);
            damageSoldier(i, dmg, static_cast<int>(BodyPartKind::Chest), center, {}, HitKind::Explosion, false);
        }
    }

    if (pvpActive_) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (p == ownerSlot || !isPlayerTargetable(p)) continue;
            PlayerState& opp = slots_[static_cast<std::size_t>(p)].player;
            const float d = length(opp.pos + Vec3{0.0f, 0.9f, 0.0f} - pos);
            if (d > cv.radius) continue;
            hitAny = true;
            opp.stunRemaining = std::max(opp.stunRemaining, 2.2f);
        }
    }

    if (hitAny && s_.hud.hitmarker < 0.8f) {
        s_.hud.hitmarker = 1.0f;
        s_.hud.hitmarkerHead = false;
        s_.hud.hitmarkerKill = false;
        s_.hud.hitmarkerArmor = false;
    }
}

// Area damage: full at impact, falls off to 0 at radius edge.
// Walls block it. The player also takes their share.
void Game::explode(Vec3 pos, float radius, float damage, float selfDamageFactor, bool spareEnemies,
                   float burnDamage, float burnDuration, float damageArmored, float damageUnarmored,
                   bool directHit) {
    s_.explosions.push_back({pos, radius, 0.0f});
    // M5a, step 5: radius and source for rendering (fireball, barrel jet).
    emit(EventKind::Explosion, pos, radius);
    events_.back().value =
        source_.kind == KillSource::Barrel
            ? EXPLOSION_BARREL
            : (source_.kind == KillSource::Weapon
                   ? (actsLike(static_cast<WeaponClass>(source_.weapon), WeaponClass::Rpg) ? EXPLOSION_ROCKET : EXPLOSION_LAUNCHER)
                   : EXPLOSION_GRENADE);
    sound(pos, values_->perception.hearRangeExplosion, false);

    auto hits = [&](Vec3 center, float* frac) {
        const float d = length(center - pos);
        if (d >= radius) return false;
        if (d > 0.3f) {
            const RayHit los = physics_.raycast(pos, normalized(center - pos), d);
            if (los.hit && los.distance < d - 0.3f) return false;
        }
        *frac = 1.0f - d / radius;
        return true;
    };

    const bool playerExplosive =
        !spareEnemies && (source_.kind == KillSource::Grenade || source_.kind == KillSource::Weapon);
    const float targetDamage = playerExplosive ? (damage * perk_.explosiveDamageFactor) : damage;

    const int killsBefore = s_.hud.kills;
    bool enemyHit = false;
    explosionDirect_ = directHit && source_.kind == KillSource::Weapon;
    for (std::size_t i = 0; i < s_.soldiers.size() && !spareEnemies; ++i) {
        if (!s_.soldiers[i].alive) continue;
        const bool isVex = s_.soldiers[i].type == EnemyType::CommanderVex;
        const Vec3 center =
            isVex ? Vec3{s_.soldiers[i].figure.pos.x,
                         std::clamp(pos.y, s_.soldiers[i].figure.pos.y + 0.6f,
                                    s_.soldiers[i].figure.pos.y + 1.85f * std::max(1.0f, s_.soldiers[i].figure.bulk)),
                         s_.soldiers[i].figure.pos.z}
                  : (s_.soldiers[i].figure.pos + Vec3{0.0f, 0.9f, 0.0f});
        float frac = 0.0f;
        if (!hits(center, &frac)) continue;
        enemyHit = true;
        const bool isArmored = isHeavyArmored(s_.soldiers[i].type) || isVex || s_.soldiers[i].armored ||
                               (damageArmored > 1.05f && s_.soldiers[i].type == EnemyType::Shieldbearer);
        // Juggernaut armor absorbs part of every explosion; Shieldbearer dampens frontal explosions,
        // but staggers from the blast wave and briefly opens cover.
        float typeFactor = s_.soldiers[i].type == EnemyType::Juggernaut
                               ? values_->juggernaut.explosionFactor
                               : (s_.soldiers[i].type == EnemyType::Pyro
                                      ? values_->pyro.explosionFactor
                                      : (isVex ? values_->commanderVex.explosionFactor : 1.0f));
        if (s_.soldiers[i].type == EnemyType::Shieldbearer) {
            const float angle = std::fabs(angleDiff(s_.soldiers[i].figure.yaw, yawTo(s_.soldiers[i].figure.pos, pos)));
            if (angle < degToRad(90.0f) && s_.soldiers[i].shieldOpen < 0.5f) {
                typeFactor = values_->shieldbearer.explosionFactor;
            }
            if (map_.waves) {
                soldiers_[i].staggerTimer = std::max(soldiers_[i].staggerTimer, values_->shieldbearer.staggerExplosion);
                navForSoldier(i).stopAgent(soldiers_[i].agent);
            }
            s_.soldiers[i].shieldOpen = std::max(s_.soldiers[i].shieldOpen, 0.85f);
        }
        const float mult = (isArmored ? damageArmored : damageUnarmored) * typeFactor;
        damageSoldier(i, targetDamage * frac * mult, static_cast<int>(BodyPartKind::Chest), center,
                      normalized(center - pos) * (1.5f * BULLET_IMPULSE), HitKind::Explosion,
                      (isArmored && mult > 1.05f) || (s_.soldiers[i].type == EnemyType::Shieldbearer && typeFactor < 0.99f));
        if (burnDuration > 0.0f && burnDamage > 0.0f && s_.soldiers[i].alive) {
            soldiers_[i].burnRem = std::max(soldiers_[i].burnRem, burnDuration);
            soldiers_[i].burnDamage = std::max(soldiers_[i].burnDamage, burnDamage);
            soldiers_[i].burnSource = source_;
            soldiers_[i].burnPlayer = activePlayer_;
            s_.soldiers[i].burning = soldiers_[i].burnRem;
        }
    }
    if (!spareEnemies) {
        for (std::size_t si = 0; si < s_.sentries.size();) {
            const Vec3 center = s_.sentries[si].pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f};
            float a = 0.0f;
            if (hits(center, &a)) {
                const std::size_t before = s_.sentries.size();
                damageSentry(si, targetDamage * a * damageArmored, center, normalized(center - pos));
                if (s_.sentries.size() < before) continue;
            }
            ++si;
        }
    } else {
        ksTurretDamageSentriesInExplosion(pos, radius, damage);
        ksK9DamageInExplosion(pos, radius, damage);
    }
    explosionDirect_ = false;
    if (enemyHit && source_.kind == KillSource::Weapon && source_.weapon >= 0 && source_.weapon < WEAPON_COUNT) {
        ++s_.waves.hits;
        ++s_.hud.weapons[static_cast<std::size_t>(source_.weapon)].hits;
    }
    // Medals (M5a): two or more kills with a barrel or own grenade.
    if (s_.hud.kills - killsBefore >= 2) {
        if (source_.kind == KillSource::Barrel) awardMedal(Medal::Fireworks);
        else if (source_.kind == KillSource::Grenade || source_.kind == KillSource::Weapon) awardMedal(Medal::DirectHit);
    }
    float frac = 0.0f;
    if (!coopActive_) {
        if (!s_.player.dead && hits(s_.player.pos + Vec3{0.0f, 0.9f, 0.0f}, &frac)) {
            damagePlayer(damage * frac * selfDamageFactor, pos);
        }
    } else {
        // Co-op: enemy grenades and barrels (source_.kind == Other or Barrel) hurt all players.
        // Own grenades/C4/RPG/launcher/mortar hurt only the thrower in normal co-op,
        // and in Hardcore mode (Friendly Fire) also hit teammates.
        const bool hitsAll = source_.kind == KillSource::Other || source_.kind == KillSource::Barrel;
        if (hitsAll) {
            const int saved = activePlayer_;
            if (saved >= 0 && saved < MAX_COOP_PLAYERS && slots_[static_cast<std::size_t>(saved)].occupied) {
                savePlayerContext(saved);
            }
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!isPlayerTargetable(p)) continue;
                loadPlayerContext(p);
                float a = 0.0f;
                if (hits(s_.player.pos + Vec3{0.0f, 0.9f, 0.0f}, &a)) {
                    damagePlayer(damage * a * selfDamageFactor, pos);
                }
                savePlayerContext(p);
            }
            if (saved >= 0 && saved < MAX_COOP_PLAYERS && slots_[static_cast<std::size_t>(saved)].occupied) {
                loadPlayerContext(saved);
            } else {
                activePlayer_ = saved;
            }
        } else {
            if (canPlayerHitOtherPlayers()) {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (p == activePlayer_ || !isPlayerTargetable(p)) continue;
                    const Vec3 center = slots_[static_cast<std::size_t>(p)].player.pos + Vec3{0.0f, 0.9f, 0.0f};
                    float a = 0.0f;
                    if (hits(center, &a)) {
                        if (pvpActive_) {
                            damagePvpOpponent(p, targetDamage * a, pos, center, static_cast<int>(BodyPartKind::Chest),
                                              HitKind::Explosion, false);
                        } else {
                            damageTeammateFriendlyFire(p, targetDamage * a, pos, center, false);
                        }
                    }
                }
            }
            if (activePlayer_ >= 0 && !s_.player.dead && !s_.player.downed &&
                hits(s_.player.pos + Vec3{0.0f, 0.9f, 0.0f}, &frac)) {
                damagePlayer(damage * frac * selfDamageFactor, pos);
            }
        }
    }
    // Nearby barrels detonate shortly after (chain reaction).
    for (std::size_t i = 0; i < s_.barrels.size(); ++i) {
        Barrel& barrel = s_.barrels[i];
        if (!barrel.standing || barrel.fuse >= 0.0f) continue;
        float a = 0.0f;
        if (hits(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f}, &a)) {
            barrel.fuse = values_->barrel.chainDelay;
            barrel.chainIgnited = true;
            if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
                barrel.owner = static_cast<std::int8_t>(activePlayer_);
            }
        }
    }
}

// Flashbang: anyone looking at it is blinded for a few seconds.
void Game::flashbang(Vec3 pos) {
    const FlashValues& f = values_->flash;
    emit(EventKind::FlashBang, pos);
    sound(pos, values_->perception.hearRangeExplosion * 0.6f, false);
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        SoldierState& g = s_.soldiers[i];
        if (!g.alive || g.dummy) continue;
        const Vec3 head = g.figure.pos + Vec3{0.0f, 1.6f, 0.0f};
        const float d = length(head - pos);
        if (d > f.radius || !lineOfSightClear(pos, head)) continue;
        // Looking away reduces blind duration; at very close range even that does not help.
        const float angle = std::fabs(angleDiff(g.figure.yaw, yawTo(g.figure.pos, pos)));
        const float factor = d < 3.0f ? 1.0f : (angle < degToRad(100.0f) ? 1.0f : 0.4f);
        g.blinded = std::max(g.blinded, f.blindDuration * factor);
        if (g.type == EnemyType::Shieldbearer) {
            if (map_.waves) {
                soldiers_[i].staggerTimer = std::max(soldiers_[i].staggerTimer, values_->shieldbearer.staggerFlash * factor);
            }
            g.shieldOpen = std::max(g.shieldOpen, 0.85f);
        }
        if (map_.waves) {
            SoldierInternal& intern = soldiers_[i];
            intern.detection = 0.0f;
            navForSoldier(i).stopAgent(intern.agent);
        }
    }
    // The player (and in Hardcore co-op with Friendly Fire, teammates): blinded if looking.
    auto flashActivePlayer = [&]() {
        const PlayerState& p = s_.player;
        if (p.dead || (coopActive_ && (activePlayer_ < 0 || p.downed || p.bledOut))) return;
        const float d = length(eye() - pos);
        if (d > 1.3f * f.radius || !lineOfSightClear(pos, eye())) return;
        const Vec3 look = lookDirection(p.yaw, p.pitch);
        const float toward = d < 0.5f ? 1.0f : dot(look, (pos - eye()) * (1.0f / d));
        const float strength = std::clamp((toward + 0.2f) / 1.2f, 0.0f, 1.0f) * std::clamp(1.3f - d / f.radius, 0.3f, 1.0f);
        s_.hud.flashblind = std::max(s_.hud.flashblind, f.playerDuration * strength);
        s_.hud.tinnitus = std::max(s_.hud.tinnitus, f.playerDuration * std::clamp(1.4f - d / f.radius, 0.2f, 1.0f));
        emit(EventKind::PlayerFlashed, eye(), std::clamp(1.4f - d / f.radius, 0.2f, 1.0f));
    };
    flashActivePlayer();
    if (canPlayerHitOtherPlayers()) {
        const int thrower = activePlayer_;
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (p == thrower || !isPlayerTargetable(p)) continue;
            const PlayerContextScope ctx(*this, p);
            flashActivePlayer();
        }
    }
}

// Knife stab hits (at hitDelay). From behind it kills immediately.
void Game::checkKnifeSlash() {
    const KnifeValues& k = values_->knife;
    const PlayerState& p = s_.player;
    const KnifeAttack attack = knifeAttack(k, p.knifeStabKind);
    const Vec3 forward{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
    int target = -1;
    float best = attack.range + 0.45f;
    const float cosCone = std::cos(degToRad(attack.coneDeg));
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        const SoldierState& g = s_.soldiers[i];
        if (!g.alive) continue;
        const Vec3 d = horizontal(g.figure.pos - p.pos);
        const float dist = length(d);
        const float vexRangeBonus = g.type == EnemyType::CommanderVex ? 1.15f : 0.0f;
        if (dist > best + vexRangeBonus || std::fabs(g.figure.pos.y - p.pos.y) > 1.2f) continue;
        if (dist > 0.3f && dot(d * (1.0f / dist), forward) < cosCone) continue;
        best = std::min(best, dist);
        target = static_cast<int>(i);
    }
    if (target < 0) {
        // If no enemy hit: check if a Sentry Gun stands directly in front of the player.
        int sentryTarget = -1;
        float bestS = attack.range + 0.45f;
        for (std::size_t si = 0; si < s_.sentries.size(); ++si) {
            const Vec3 d = horizontal(s_.sentries[si].pos - p.pos);
            const float dist = length(d);
            if (dist > bestS || std::fabs(s_.sentries[si].pos.y - p.pos.y) > 1.2f) continue;
            if (dist > 0.3f && dot(d * (1.0f / dist), forward) < cosCone) continue;
            bestS = dist;
            sentryTarget = static_cast<int>(si);
        }
        if (sentryTarget >= 0) {
            const Vec3 sPos = s_.sentries[static_cast<std::size_t>(sentryTarget)].pos + Vec3{0.0f, 0.6f, 0.0f};
            emit(EventKind::KnifeHit, sPos);
            damageSentry(static_cast<std::size_t>(sentryTarget), attack.damage, sPos, forward);
            return;
        }
        if (canPlayerHitOtherPlayers()) {
            int ffTarget = -1;
            float bestP = attack.range + 0.45f;
            for (int pl = 0; pl < MAX_COOP_PLAYERS; ++pl) {
                if (pl == activePlayer_ || !isPlayerTargetable(pl)) continue;
                const Vec3 pPos = slots_[static_cast<std::size_t>(pl)].player.pos;
                const Vec3 d = horizontal(pPos - p.pos);
                const float dist = length(d);
                if (dist > bestP || std::fabs(pPos.y - p.pos.y) > 1.2f) continue;
                if (dist > 0.3f && dot(d * (1.0f / dist), forward) < cosCone) continue;
                bestP = dist;
                ffTarget = pl;
            }
            if (ffTarget >= 0) {
                const Vec3 tPos = slots_[static_cast<std::size_t>(ffTarget)].player.pos + Vec3{0.0f, 1.15f, 0.0f};
                emit(EventKind::KnifeHit, tPos);
                if (pvpActive_) {
                    const PvpValues& pv = values_->pvp;
                    const float targetYaw = slots_[static_cast<std::size_t>(ffTarget)].player.yaw;
                    const float angle = std::fabs(angleDiff(targetYaw, yawTo(slots_[static_cast<std::size_t>(ffTarget)].player.pos, p.pos)));
                    const bool fromBehind = angle > degToRad(k.backstabAngle);
                    const bool heavy = (p.knifeStabKind == 3);
                    const float dmg = heavy ? pv.knifeHeavyDamage
                                            : (fromBehind ? pv.knifeBackstabDamage : pv.knifeFrontDamage);
                    const SourceScope src(source_, {KillSource::Knife, -1});
                    damagePvpOpponent(ffTarget, dmg, p.pos, tPos, static_cast<int>(BodyPartKind::Chest),
                                      HitKind::Knife, false);
                } else {
                    damageTeammateFriendlyFire(ffTarget, attack.damage, p.pos, tPos, false);
                }
            }
        }
        return;
    }
    SoldierState& g = s_.soldiers[static_cast<std::size_t>(target)];
    // From behind: the player stands behind the enemy (measured against their facing).
    const float angle = std::fabs(angleDiff(g.figure.yaw, yawTo(g.figure.pos, p.pos)));
    const bool fromBehind = angle > degToRad(k.backstabAngle) && !g.dummy;
    float damage = fromBehind ? g.health + 1.0f
                              : attack.damage * (g.type == EnemyType::Armored ? values_->armored.armorFactor : 1.0f);
    // Bosses are not killed by a single stab: Juggernaut dampened, phase-1 bosses take strong but non-instant-kill stab.
    if (g.type == EnemyType::Juggernaut) damage = attack.damage * (fromBehind ? 1.0f : values_->juggernaut.armorFactor);
    else if (g.type == EnemyType::CommanderVex) damage = attack.damage * (fromBehind ? 1.0f : values_->commanderVex.armorFactor);
    else if (isBossEnemy(g.type)) damage = attack.damage * (fromBehind ? 1.5f : 1.0f);
    // Shieldbearer: lethal from behind/flanked; frontally the closed shield absorbs most of the stab,
    // but knocks them off balance (heavy stab opens the shield noticeably longer).
    if (g.type == EnemyType::Shieldbearer && !fromBehind && angle < degToRad(85.0f) && g.shieldOpen < 0.5f) {
        damage = attack.damage * 0.25f;
        soldiers_[static_cast<std::size_t>(target)].staggerTimer =
            std::max(soldiers_[static_cast<std::size_t>(target)].staggerTimer, attack.shieldStagger);
        if (p.knifeStabKind == 3) {
            g.shieldOpen = std::max(g.shieldOpen, 0.70f);
        }
        emit(EventKind::ShieldHit, g.figure.pos + Vec3{0.0f, 1.15f, 0.0f});
    }
    const Vec3 pos = g.figure.pos + Vec3{0.0f, 1.2f, 0.0f};
    // Medal "Silent" (M5a): from behind, and the enemy has not yet detected the player.
    const SoldierInternal& intern = soldiers_[static_cast<std::size_t>(target)];
    slashSilent_ = fromBehind && !intern.combat && intern.ai != Ai::Combat;
    damageSoldier(static_cast<std::size_t>(target), damage, static_cast<int>(BodyPartKind::Chest), pos,
                  forward * BULLET_IMPULSE, HitKind::Knife);
    slashSilent_ = false;
}

// ---------------------------------------------------------------------------
// Barrels
// ---------------------------------------------------------------------------

void Game::placeBarrels() {
    const PlayerState& p = s_.player;
    s_.barrels.resize(map_.barrels.size());
    barrelBodies_.resize(map_.barrels.size(), 0);
    for (std::size_t i = 0; i < map_.barrels.size(); ++i) {
        Barrel& barrel = s_.barrels[i];
        if (barrel.standing && barrelBodies_[i] != 0) continue;
        // Do not place where a player is currently standing.
        bool blocked = false;
        if (!coopActive_) {
            blocked = horizontalDistance(map_.barrels[i], p.pos) < 1.0f && std::fabs(map_.barrels[i].y - p.pos.y) < 2.0f;
        } else {
            for (int pl = 0; pl < MAX_COOP_PLAYERS; ++pl) {
                if (!slots_[static_cast<std::size_t>(pl)].occupied) continue;
                const Vec3 pPos = slots_[static_cast<std::size_t>(pl)].player.pos;
                if (horizontalDistance(map_.barrels[i], pPos) < 1.0f && std::fabs(map_.barrels[i].y - pPos.y) < 2.0f) {
                    blocked = true;
                    break;
                }
            }
        }
        if (blocked) continue;
        barrel.pos = map_.barrels[i];
        barrel.health = values_->barrel.health;
        barrel.standing = true;
        barrel.fuse = -1.0f;
        barrel.owner = -1;
        Block block;
        block.center = barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f};
        block.size = {2.0f * BARREL_RADIUS, BARREL_HEIGHT, 2.0f * BARREL_RADIUS};
        barrelBodies_[i] = physics_.addBox(block);
    }
}

void Game::damageBarrel(std::size_t index, float damage) {
    Barrel& barrel = s_.barrels[index];
    if (!barrel.standing) return;
    if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
        barrel.owner = static_cast<std::int8_t>(activePlayer_);
    }
    barrel.health -= damage;
    if (barrel.health <= 0.0f && barrel.fuse < 0.0f) barrel.fuse = 0.0f;
}

void Game::moveBarrels() {
    const BarrelValues& b = values_->barrel;
    const std::size_t progressBefore = progress_.size();
    for (std::size_t i = 0; i < s_.barrels.size(); ++i) {
        Barrel& barrel = s_.barrels[i];
        if (!barrel.standing || barrel.fuse < 0.0f) continue;
        barrel.fuse -= DT;
        if (barrel.fuse > 0.0f) continue;
        const std::int8_t barrelOwner = barrel.owner;
        const bool wasChain = barrel.chainIgnited;
        barrel.standing = false;
        barrel.fuse = -1.0f;
        barrel.owner = -1;
        barrel.chainIgnited = false;
        if (barrelBodies_[i] != 0) physics_.removeBox(barrelBodies_[i]);
        barrelBodies_[i] = 0;
        {
            const PlayerContextScope ctx(*this, barrelOwner);
            const SourceScope src(source_, {KillSource::Barrel, -1});
            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::Barrel, EnemyType::Soldier});
            const int killsBefore = s_.hud.kills;
            explode(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f}, b.radius, b.damage, 1.0f);
            if (wasChain && s_.hud.kills - killsBefore >= 2) awardMedal(Medal::ChainReaction);
        }
    }
    // Barrel kills also shorten field equipment cooldown.
    for (std::size_t k = progressBefore; k < progress_.size(); ++k) {
        if (progress_[k].kind != ProgressEvent::Kind::Kill) continue;
        if (!coopActive_) {
            rechargeFieldBySeconds(values_->field.killBonus);
        } else if (progress_[k].player >= 0 && progress_[k].player < MAX_COOP_PLAYERS &&
                   slots_[static_cast<std::size_t>(progress_[k].player)].occupied) {
            const PlayerContextScope ctx(*this, progress_[k].player);
            rechargeFieldBySeconds(values_->field.killBonus);
        }
    }
}

float Game::rayHitsBarrel(Vec3 start, Vec3 dir, float maxDist, int* index) const {
    float best = -1.0f;
    *index = -1;
    for (std::size_t i = 0; i < s_.barrels.size(); ++i) {
        const Barrel& barrel = s_.barrels[i];
        if (!barrel.standing) continue;
        // Coarse pre-check: ray must pass near the barrel.
        const Vec3 center = barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f};
        const float along = dot(center - start, dir);
        if (along < -1.0f || along > maxDist + 1.0f || length(center - (start + dir * along)) > 1.0f) continue;
        const float d = rayHitsBox(start, dir, barrelTransform(barrel));
        if (d >= 0.0f && d <= maxDist && (best < 0.0f || d < best)) {
            best = d;
            *index = static_cast<int>(i);
        }
    }
    return best;
}

// ---------------------------------------------------------------------------
// LootDrop, Helmets, Smoke
// ---------------------------------------------------------------------------

void Game::dropLoot(std::size_t index) {
    const SoldierState& g = s_.soldiers[index];
    const LootValues& lv = values_->loot;
    const Vec3 pos = g.figure.pos;
    const Vec3 side{std::cos(g.figure.yaw), 0.0f, -std::sin(g.figure.yaw)};
    // Perk "Scavenger" (M4b): more frequent loot. Drawn the same number of times as without perk.
    // Armored and Juggernaut always drop a plate; under wave risk "Aggressive"
    // every specialist is guaranteed to drop an armor plate.
    const bool guaranteedBoth = soldiers_[index].guaranteedLoot || g.type == EnemyType::CommanderVex;
    const bool guaranteedRiskDrop =
        s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive && isSpecialistEnemy(g.type);
    if (guaranteedBoth || isHeavyArmored(g.type) || guaranteedRiskDrop ||
        rng_.unit() < lv.plateChance * perk_.lootFactor) {
        s_.loot.push_back({LOOT_PLATE, pos + side * 0.4f, 0.0f});
    }
    if (guaranteedBoth || rng_.unit() < lv.magChance * perk_.lootFactor) {
        s_.loot.push_back({LOOT_MAG, pos - side * 0.4f, 0.0f});
    }
}

void Game::moveLoot() {
    const float lifetime = values_->loot.lifetime;
    // One magazine refills all equipped weapons (2 or 3 with Perk "Weapon Master") by one magazine.
    // For special weapons (grenade launcher), each loot magazine gives 2 grenades so they don't overflow immediately.
    auto needsAmmo = [](const WeaponState& ws) { return ws.reserve >= 0 && ws.reserve < ws.reserveMax; };
    auto refill = [this](WeaponState& ws) {
        if (ws.reserve < 0) return;
        const int cl = std::clamp(ws.weaponClass, 0, WEAPON_COUNT - 1);
        const WeaponValues& wv = values_->baseWeapon(static_cast<WeaponClass>(cl));
        const int amount = wv.isProjectile
                               ? (wv.projectileEffect == ProjectileEffect::Rocket
                                      ? 1
                                      : (wv.projectileEffect == ProjectileEffect::Explosion ? 2 : 4))
                               : (ws.akimbo ? ws.magazine * 2 : ws.magazine);
        ws.reserve = std::min(ws.reserve + amount, ws.reserveMax);
    };
    auto tryPickup = [&](LootDrop& l, PlayerState& p, WeaponState& activeW,
                         std::array<WeaponState, STATE_WEAPON_SLOTS>& slots, WeaponState& stowed,
                         int activeIdx, int weaponCount, int playerSlot) -> bool {
        if (p.dead || p.downed || p.bledOut) return false;
        if (horizontalDistance(l.pos, p.pos) >= 1.3f || std::fabs(l.pos.y - p.pos.y) >= 1.5f) return false;
        bool taken = false;
        const int n = std::clamp(weaponCount, 2, STATE_WEAPON_SLOTS);
        const int act = std::clamp(activeIdx, 0, n - 1);
        slots[static_cast<std::size_t>(act)] = activeW;
        if (l.kind == LOOT_PLATE && p.sparePlates < values_->armor.maxSparePlates) {
            ++p.sparePlates;
            taken = true;
        } else if (l.kind == LOOT_MAG) {
            bool needed = false;
            for (int k = 0; k < n; ++k) needed = needed || needsAmmo(slots[static_cast<std::size_t>(k)]);
            if (needed) {
                for (int k = 0; k < n; ++k) refill(slots[static_cast<std::size_t>(k)]);
                activeW = slots[static_cast<std::size_t>(act)];
                stowed = slots[static_cast<std::size_t>((act + 1) % n)];
                taken = true;
            }
        }
        if (taken) {
            const int prev = activePlayer_;
            activePlayer_ = playerSlot;
            emit(EventKind::Pickup, l.pos);
            activePlayer_ = prev;
        }
        return taken;
    };
    for (std::size_t i = 0; i < s_.loot.size();) {
        LootDrop& l = s_.loot[i];
        l.age += DT;
        bool gone = l.age > lifetime;
        if (!gone) {
            if (!coopActive_) {
                gone = tryPickup(l, s_.player, s_.weapon, s_.weaponSlots, s_.stowedWeapon, s_.activeWeapon,
                                 s_.weaponCount, activePlayer_);
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS && !gone; ++p) {
                    PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                    if (!sl.occupied) continue;
                    gone = tryPickup(l, sl.player, sl.weaponState, sl.weaponSlots, sl.stowedWeapon,
                                     sl.activeWeapon, sl.weaponCount, p);
                }
            }
        }
        if (gone) s_.loot.erase(s_.loot.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

void Game::moveHelmets() {
    for (std::size_t i = 0; i < s_.helmets.size();) {
        FlyingHelmet& h = s_.helmets[i];
        h.age += DT;
        h.vel.y -= 15.0f * DT;
        const Vec3 step = h.vel * DT;
        const float dist = length(step);
        if (dist > 1.0e-5f) {
            const Vec3 dir = step * (1.0f / dist);
            const RayHit wall = physics_.raycast(h.pos, dir, dist + 0.08f);
            if (wall.hit) {
                h.pos = h.pos + dir * std::max(wall.distance - 0.08f, 0.0f);
                const float normalVel = dot(h.vel, wall.normal);
                if (normalVel < -2.0f) emit(EventKind::GrenadeBounce, h.pos, 0.5f);
                h.vel = (h.vel - wall.normal * normalVel) * 0.6f - wall.normal * (normalVel * 0.3f);
                h.rotSpeed *= 0.6f;
            } else {
                h.pos = h.pos + step;
            }
        }
        h.rot += h.rotSpeed * DT;
        if (h.age > 8.0f) s_.helmets.erase(s_.helmets.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

void Game::moveSmoke() {
    for (SmokeCloud& r : s_.smoke) r.age += DT;
    std::erase_if(s_.smoke, [](const SmokeCloud& r) { return r.age > r.duration; });
}

// Is there a smoke cloud between two points (or is one inside it)?
bool Game::smokeBetween(Vec3 a, Vec3 b) const {
    const float buildup = values_->smoke.buildup;
    for (const SmokeCloud& r : s_.smoke) {
        const float radius = r.sightRadius(buildup);
        if (radius < 0.3f) continue;
        const Vec3 center = r.sightCenter(buildup);
        const Vec3 ab = b - a;
        const float l2 = dot(ab, ab);
        const float t = l2 > 1.0e-6f ? std::clamp(dot(center - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
        if (length(a + ab * t - center) < radius) return true;
    }
    return false;
}

} // namespace milly
