// Combat & hit logic: soldier damage, hitboxes, helmets,
// range soldiers, fallen corpses, and kill evaluation, streaks, and medals.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace game_helpers;

void Game::knockHelmetOff(std::size_t id, Vec3 pos, Vec3 dir) {
    s_.soldiers[id].helmet = false;
    s_.soldiers[id].helmetHpFraction = 0.0f;
    soldiers_[id].helmetRem = 0.0f;
    FlyingHelmet helmet;
    helmet.pos = pos;
    helmet.vel = dir * 4.0f + Vec3{rng_.range(-1.0f, 1.0f), 4.5f, rng_.range(-1.0f, 1.0f)};
    helmet.rotSpeed = rng_.range(8.0f, 14.0f);
    s_.helmets.push_back(helmet);
    emit(EventKind::HelmetOff, pos);
}

void Game::hitSoldier(std::size_t id, int part, float distance, Vec3 dir, const BulletValues& k, float factor) {
    const WeaponValues& w = weapon_;
    const SoldierState& soldier = s_.soldiers[id];

    const BodyPartKind pt = static_cast<BodyPartKind>(part);
    const bool head = pt == BodyPartKind::Head || pt == BodyPartKind::Helmet;
    const bool body = pt == BodyPartKind::Chest || pt == BodyPartKind::Hips;
    const float zone = head ? k.headFactor : (body ? k.bodyFactor : k.limbFactor);

    float falloff = 1.0f;
    if (distance >= k.rangeMin) falloff = k.damageMinFactor;
    else if (distance > k.rangeFull) {
        falloff = lerp(1.0f, k.damageMinFactor, (distance - k.rangeFull) / (k.rangeMin - k.rangeFull));
    }

    if (k.ammoApplies && !p_.hitInShot) {
        ++s_.waves.hits;
        p_.hitInShot = true;
        if (const int kind = static_cast<int>(w.weaponClass); kind >= 0 && kind < WEAPON_COUNTER_COUNT) {
            ++s_.hud.weapons[static_cast<std::size_t>(kind)].hits;
        }
    }
    if (!soldier.dummy) s_.hud.longestHit = std::max(s_.hud.longestHit, distance);
    const Vec3 pos = eye() + dir * distance;

    if (part == PART_SHIELD_PLATE) {
        SoldierInternal& intern = soldiers_[id];
        intern.alert = 3.0f;
        s_.soldiers[id].hitFlash = 0.4f;
        s_.hud.hitmarker = 1.0f;
        s_.hud.hitmarkerHead = false;
        s_.hud.hitmarkerKill = false;
        s_.hud.hitmarkerArmor = true;
        emit(EventKind::ShieldHit, pos);
        if (map_.waves) startCombat(id, false);
        const bool strongAp = k.ammoApplies && (w.helmetPenetration || w.armoredDamageFactor > 1.05f);
        if (strongAp && values_->shieldbearer.shieldApFactor > 0.0f) {
            const float apDmg =
                k.damage * k.bodyFactor * falloff * factor * values_->shieldbearer.shieldApFactor * w.armoredDamageFactor;
            damageSoldier(id, apDmg, static_cast<int>(BodyPartKind::Chest), pos, dir * (BULLET_IMPULSE * k.throwForce * 0.45f),
                          HitKind::Bullet, true);
        } else {
            showHit(id, static_cast<int>(BodyPartKind::Chest), pos, dir * (BULLET_IMPULSE * k.throwForce * 0.35f), true, false);
            if (!events_.empty() && events_.back().kind == EventKind::EnemyHit) {
                events_.back().value |= 16; // blocked: metal sparks, no pain sound
            }
        }
        return;
    }
    if (part == PART_SHIELD_WINDOW) {
        SoldierInternal& intern = soldiers_[id];
        const float vsArmor = k.ammoApplies ? w.armoredDamageFactor : 1.0f;
        intern.alert = 3.0f;
        if (map_.waves) startCombat(id, false);
        if (k.ammoApplies && w.helmetPenetration) {
            intern.windowRem = 0.0f;
            s_.soldiers[id].shieldWindow = false;
            emit(EventKind::ShieldWindowHit, pos);
            events_.back().value = 1;
            damageSoldier(id, k.damage * k.headFactor * falloff * factor * w.unarmoredDamageFactor,
                          static_cast<int>(BodyPartKind::Head), pos, dir * (BULLET_IMPULSE * k.throwForce), HitKind::Bullet, false);
            return;
        }
        const float hcFactor = (s_.waves.hardcore && !soldier.dummy) ? values_->hardcore.playerDamageFactor : 1.0f;
        intern.windowRem -= k.damage * falloff * factor * vsArmor * hcFactor;
        const bool shattered = intern.windowRem <= 0.0f;
        if (shattered) {
            intern.windowRem = 0.0f;
            s_.soldiers[id].shieldWindow = false;
        }
        s_.soldiers[id].hitFlash = 1.0f;
        s_.hud.hitmarker = 1.0f;
        s_.hud.hitmarkerHead = false;
        s_.hud.hitmarkerKill = false;
        s_.hud.hitmarkerArmor = true;
        emit(EventKind::ShieldWindowHit, pos);
        events_.back().value = shattered ? 1 : 0;
        showHit(id, static_cast<int>(BodyPartKind::Head), pos, dir * (BULLET_IMPULSE * k.throwForce * 0.45f), true, true);
        if (!shattered && !events_.empty() && events_.back().kind == EventKind::EnemyHit) {
            events_.back().value |= 16;
        }
        return;
    }
    if (part == PART_PYRO_TANK) {
        const float vsArmor = k.ammoApplies ? w.armoredDamageFactor : 1.0f;
        hitPyroTank(id, k.damage * falloff * factor * vsArmor, pos, dir);
        return;
    }
    if (part == PART_TECHNICIAN_DRONE) {
        const float vsArmor = k.ammoApplies ? w.armoredDamageFactor : 1.0f;
        hitEngineerDrone(id, k.damage * falloff * factor * vsArmor, pos, dir);
        return;
    }
    if (part >= PART_VEX_ROCKET_POD && part <= PART_VEX_ARMOR) {
        const float vsArmor = k.ammoApplies ? w.armoredDamageFactor : 1.0f;
        hitVexModule(id, part, k.damage * falloff * factor * vsArmor, pos, dir);
        return;
    }

    float prot = 1.0f;
    bool armor = false;
    if (isHeavyArmored(soldier.type)) {
        const bool juggernaut = soldier.type == EnemyType::Juggernaut;
        const float armorFactor = juggernaut ? values_->juggernaut.armorFactor : values_->armored.armorFactor;
        const float vsArmor = k.ammoApplies ? w.armoredDamageFactor : 1.0f;
        if (head && soldier.helmet &&
            ((k.ammoApplies && w.helmetPenetration) || k.helmetPenetration >= 0.999f ||
             (hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta) && !soldier.dummy &&
              soldier.type != EnemyType::CommanderVex))) {
            emit(EventKind::HelmetHit, pos);
            knockHelmetOff(id, pos, dir);
        } else if (head && soldier.helmet) {
            SoldierInternal& intern = soldiers_[id];
            const float hcFactor = (s_.waves.hardcore && !soldier.dummy) ? values_->hardcore.playerDamageFactor : 1.0f;
            intern.helmetRem -= k.damage * zone * falloff * factor * armorFactor * vsArmor * hcFactor;
            s_.soldiers[id].helmetHpFraction =
                (intern.helmetMax > 0.0f) ? std::clamp(intern.helmetRem / intern.helmetMax, 0.0f, 1.0f) : 0.0f;
            intern.alert = 3.0f;
            s_.soldiers[id].hitFlash = 1.0f;
            s_.hud.hitmarker = 1.0f;
            s_.hud.hitmarkerHead = false;
            s_.hud.hitmarkerKill = false;
            s_.hud.hitmarkerArmor = true;
            emit(EventKind::HelmetHit, pos);
            showHit(id, part, pos, dir * (BULLET_IMPULSE * k.throwForce), true, true);
            if (map_.waves) startCombat(id, false);
            if (intern.helmetRem <= 0.0f) knockHelmetOff(id, pos, dir);
            return;
        }
        const bool limbs = juggernaut && !head && !body;
        if (body) prot = armorFactor * vsArmor;
        else if (limbs) prot = std::min(values_->juggernaut.limbFactor * vsArmor, 1.0f);
        else if (k.ammoApplies) prot = w.unarmoredDamageFactor;
        armor = body || limbs;
    } else if (soldier.type == EnemyType::Pyro && body) {
        prot = values_->pyro.armorFactor * (k.ammoApplies ? w.armoredDamageFactor : 1.0f);
        armor = true;
    } else if (soldier.type == EnemyType::CommanderVex) {
        const CommanderVexValues& kv = values_->commanderVex;
        const float vsArmor = k.ammoApplies ? w.armoredDamageFactor : 1.0f;
        if (body) {
            prot = kv.armorFactor * vsArmor;
            armor = true;
        } else if (!head) {
            prot = std::min(kv.limbFactor * vsArmor, 1.0f);
            armor = true;
        } else {
            prot = kv.headFactor * (k.ammoApplies ? w.unarmoredDamageFactor : 1.0f);
        }
    } else {
        const bool armoredSpot = soldier.armored && (head || body);
        if (armoredSpot) prot = values_->dummy.armorFactor;
        if (k.ammoApplies) prot *= armoredSpot ? w.armoredDamageFactor : w.unarmoredDamageFactor;
        armor = armoredSpot;
    }
    if (armor && k.armorPenetration > 0.0f && prot < 1.0f) {
        prot = lerp(prot, 1.0f, std::clamp(k.armorPenetration, 0.0f, 1.0f));
    }

    damageSoldier(id, k.damage * zone * falloff * factor * prot, part, pos, dir * (BULLET_IMPULSE * k.throwForce), HitKind::Bullet,
                  armor);

    if (k.ammoApplies && w.burnDuration > 0.0f && s_.soldiers[id].alive) {
        soldiers_[id].burnRem = w.burnDuration;
        soldiers_[id].burnDamage = w.burnDamagePerSec;
        soldiers_[id].burnSource = source_;
        soldiers_[id].burnPlayer = activePlayer_;
        s_.soldiers[id].burning = w.burnDuration;
    }
}

void Game::showHit(std::size_t id, int part, Vec3 pos, Vec3 impulse, bool armor, bool head, bool kill) {
    SoldierState& soldier = s_.soldiers[id];
    const float impact = length(impulse);
    const float strength = std::clamp(impact / (BULLET_IMPULSE * SHOTGUN_THROW), 0.3f, 1.0f);
    const Vec3 dir = impact > 1.0e-4f ? impulse * (1.0f / impact) : normalized(pos - eye());
    if (soldier.reactAge <= 0.0f) {
        soldier.reactStrength = std::max(soldier.reactStrength, strength);
    } else {
        soldier.reactPart = static_cast<std::int8_t>(part);
        soldier.reactDir = dir;
        soldier.reactStrength = strength;
        soldier.reactAge = 0.0f;
    }
    int count = 0;
    for (const Event& e : events_) count += e.kind == EventKind::EnemyHit ? 1 : 0;
    if (count >= 24) return;
    emit(EventKind::EnemyHit, pos, strength);
    events_.back().direction = dir;
    events_.back().value = (armor ? 1 : 0) | (head ? 2 : 0) | (soldier.dummy ? 4 : 0) | (kill ? 8 : 0);
}

void Game::damageSoldier(std::size_t id, float damage, int part, Vec3 pos, Vec3 impulse, HitKind hitKind,
                         bool armor) {
    const SoldierValues& g = values_->soldier;
    SoldierState& soldier = s_.soldiers[id];
    SoldierInternal& intern = soldiers_[id];
    if (!soldier.alive || damage <= 0.0f) return;
    if (s_.waves.hardcore && !soldier.dummy) {
        damage *= values_->hardcore.playerDamageFactor;
    }
    const bool oneShotEnemy = hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta) && !soldier.dummy &&
                              soldier.type != EnemyType::CommanderVex;
    if (oneShotEnemy) {
        damage = std::max(damage, soldier.health + 1.0f);
    } else if (soldier.type == EnemyType::Technician && soldier.droneActive) {
        damage *= std::clamp(values_->technician.droneShieldFactor, 0.05f, 1.0f);
        armor = true;
    }

    const bool turretSource = (source_.kind == KillSource::Fortress);
    if (soldier.type == EnemyType::CommanderVex && s_.vex.active && s_.vex.soldierIndex == static_cast<int>(id) &&
        s_.vex.shieldActive && s_.vex.shield > 0.0f && !vexBypassShield_) {
        armor = true;
        if (processVexShieldHit(id, damage, pos)) {
            intern.alert = 3.0f;
            if (map_.waves) startCombat(id, false);
            soldier.hitFlash = 1.0f;
            showHit(id, part, pos, impulse, true, false, false);
            if (!turretSource) {
                s_.hud.hitmarker = 1.0f;
                s_.hud.hitmarkerHead = false;
                s_.hud.hitmarkerKill = false;
                s_.hud.hitmarkerArmor = true;
                emit(EventKind::HitBody, pos);
            }
            return;
        }
    }

    const BodyPartKind pt = static_cast<BodyPartKind>(part);
    const bool head = hitKind == HitKind::Bullet && (pt == BodyPartKind::Head || pt == BodyPartKind::Helmet);
    const bool burn = hitKind == HitKind::Burn;

    if (!soldier.dummy) {
        if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
            intern.damagedByMask = static_cast<std::uint16_t>(intern.damagedByMask | (1u << activePlayer_));
            if (focusFireDepth_ == 0) {
                if (const int ffTier = focusFireTierForEnemy(id); ffTier > 0) {
                    const OverdriveValues& od = values_->overdrive;
                    const float ffMult = ffTier == 1 ? od.focusFireMultT1 : (ffTier == 2 ? od.focusFireMultT2 : od.focusFireMultT3);
                    damage *= std::max(ffMult, 1.0f);
                }
            }
        }
    }
    const float effectiveDamage = std::min(damage, std::max(soldier.health, 0.0f));
    const bool wasFull = soldier.health >= intern.maxHealth - 0.5f;
    if (!soldier.dummy) {
        s_.hud.damageSum += effectiveDamage;
        if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
            intern.damageFromPlayer[static_cast<std::size_t>(activePlayer_)] += effectiveDamage;
        }
    }
    soldier.health -= damage;
    if (soldier.type == EnemyType::CommanderVex && s_.vex.active && s_.vex.soldierIndex == static_cast<int>(id)) {
        s_.vex.health = std::max(soldier.health, 0.0f);
    }
    const bool kill = soldier.health <= 0.0f;
    hitWasFull_ = kill && wasFull;
    intern.alert = 3.0f;
    if (map_.waves && !kill && hitKind != HitKind::Burn && hitKind != HitKind::Explosion) {
        startCombat(id, false);
    }
    if (!burn) {
        soldier.hitFlash = 1.0f;
        if (soldier.type != EnemyType::Juggernaut && soldier.type != EnemyType::CommanderVex) {
            soldier.figure.flinch = 1.0f;
        }
        if (soldier.type == EnemyType::Sniper) {
            intern.aimTimer = 0.0f;
            intern.cornerHoldRem = 0.0f;
        }
        if (soldier.type == EnemyType::Infiltrator && !kill && map_.waves &&
            horizontalDistance(soldier.figure.pos, s_.player.pos) >= 3.5f) {
            infiltratorThrowsSmoke(id);
        }
        if (soldier.type == EnemyType::Phantom && !kill && map_.waves &&
            (hitKind == HitKind::Bullet || hitKind == HitKind::Knife)) {
            triggerPhantomTeleportCounter(id, activePlayer_);
        }
        showHit(id, part, pos, impulse, armor, head, kill);
    }

    const bool envKill = environmentalDamage_ || (coopActive_ && activePlayer_ < 0);

    HudState& hud = s_.hud;
    if (!envKill && !turretSource && (!burn || kill)) {
        hud.hitmarker = 1.0f;
        hud.hitmarkerHead = head;
        hud.hitmarkerKill = false;
        hud.hitmarkerArmor = armor && !burn;
    }
    if (!envKill && !burn && !turretSource) {
        int sounds = 0;
        for (const Event& e : events_) {
            sounds += (e.kind == EventKind::HitBody || e.kind == EventKind::HitHead) ? 1 : 0;
        }
        if (hitKind == HitKind::Knife) emit(EventKind::KnifeHit, pos);
        else if (sounds < 3) emit(head ? EventKind::HitHead : EventKind::HitBody, pos);
    }

    if (!envKill && (map_.damageNumbers || damageNumbersOn_)) {
        auto addOrAccumulateNumber = [&](Vec3 numPos, float dmgAmount, bool isHead, bool isKill, bool isBurn) {
            DamageNumber* same = nullptr;
            for (DamageNumber& num : hud.numbers) {
                if (!num.kill && num.target == static_cast<int>(id)) same = &num;
            }
            if (same) {
                same->damage += dmgAmount;
                same->pos = numPos;
                same->age = 0.0f;
                same->head = same->head || isHead;
                same->kill = same->kill || isKill;
                if (!isBurn) same->burn = false;
            } else {
                hud.numbers.push_back({numPos, dmgAmount, 0.0f, isHead, isKill, isBurn, static_cast<int>(id)});
            }
        };
        if (burn) {
            intern.burnSum += damage;
            intern.burnTimer += DT;
            if (intern.burnTimer >= 0.5f || kill || intern.burnRem <= 0.0f) {
                addOrAccumulateNumber(soldier.figure.pos + Vec3{0.0f, 1.9f, 0.0f}, intern.burnSum, false, kill, true);
                intern.burnSum = intern.burnTimer = 0.0f;
            }
        } else {
            addOrAccumulateNumber(pos, damage, head, kill, false);
        }
        if (hud.numbers.size() > 40) hud.numbers.erase(hud.numbers.begin());
    }
    const bool shouldChainLightning = !envKill && !soldier.dummy &&
                                      (hitKind == HitKind::Bullet || hitKind == HitKind::Knife) &&
                                      chainLightningDepth_ == 0 && upgradeTier(RunUpgrade::ChainLightning) > 0;
    if (!kill) {
        if (shouldChainLightning) {
            triggerChainLightning(id, pos, upgradeTier(RunUpgrade::ChainLightning));
        }
        return;
    }

    soldier.health = 0.0f;
    soldier.alive = false;
    soldier.burning = 0.0f;
    soldier.flameActive = false;
    soldier.droneActive = false;
    soldier.shieldFieldActive = false;
    soldier.staggered = false;
    soldier.katanaFraction = 0.0f;
    soldier.teleportEffect = 0.0f;
    soldier.corpseAge = 0.0f;
    intern.burnRem = 0.0f;
    if (noCorpsePhysics_) {
        soldier.corpse = false;
        intern.corpse = 0;
        emit(EventKind::EnemyDied, soldier.figure.pos, soldier.figure.yaw, soldier.figure.crouch);
        events_.back().direction = impulse;
        events_.back().normal = intern.vel;
        events_.back().value = (static_cast<int>(soldier.type) & 0xF) | ((part & 0xFF) << 4) |
                               (soldier.helmet ? (1 << 12) : 0) | (soldier.mini ? (1 << 13) : 0);
        events_.back().player = -1;
    } else {
        soldier.corpse = true;
        intern.corpse = physics_.createRagdoll(computePose(soldier.figure), intern.vel, part, impulse);
        physics_.readRagdoll(intern.corpse, soldier.parts);
    }
    intern.combat = false;
    intern.respawn = intern.dummy ? values_->dummy.respawnDelay : g.respawnDelay;
    if (map_.waves) {
        intern.respawn = 12.0f;
        navForSoldier(id).removeAgent(intern.agent);
        intern.agent = -1;
        if (intern.cover >= 0) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
        intern.cover = -1;
        soldier.blinded = 0.0f;
        dropLoot(id);
        s_.waves.left = std::max(s_.waves.left - 1, 0);
    }

    if (soldier.type == EnemyType::K9 && !soldier.dummy) {
        emit(EventKind::K9Whine, soldier.figure.pos + Vec3{0.0f, 0.55f, 0.0f});
        events_.back().value = 0;
        events_.back().player = -1;
    }
    if (!envKill) {
        int xp = g.xpKill;
        if (soldier.type == EnemyType::Rusher) xp = values_->rusher.xpKill;
        if (soldier.type == EnemyType::Armored) xp = values_->armored.xpKill;
        if (soldier.type == EnemyType::Juggernaut) xp = values_->juggernaut.xpKill;
        if (soldier.type == EnemyType::Infiltrator) xp = values_->infiltrator.xpKill;
        if (soldier.type == EnemyType::Grenadier) xp = values_->grenadier.xpKill;
        if (soldier.type == EnemyType::Sniper) xp = values_->sniperEnemy.xpKill;
        if (soldier.type == EnemyType::Bomber) xp = values_->bomber.xpKill;
        if (soldier.type == EnemyType::Shieldbearer) xp = values_->shieldbearer.xpKill;
        if (soldier.type == EnemyType::Pyro) xp = values_->pyro.xpKill;
        if (soldier.type == EnemyType::Phantom) xp = values_->phantom.xpKill;
        if (soldier.type == EnemyType::Technician) xp = values_->technician.xpKill;
        if (soldier.type == EnemyType::CommanderVex) xp = values_->commanderVex.xpKill;
        if (soldier.type == EnemyType::K9) xp = values_->k9.xpKill;
        const int headXp = soldier.type == EnemyType::CommanderVex ? values_->commanderVex.xpHeadshot : g.xpHeadshot;
        ++hud.kills;
        if (!soldier.dummy) {
            if (hitKind == HitKind::Explosion || source_.kind == KillSource::Grenade || source_.kind == KillSource::Barrel ||
                (source_.kind == KillSource::Weapon && actsLike(static_cast<WeaponClass>(source_.weapon), WeaponClass::GrenadeLauncher))) {
                ++hud.explosionKills;
            }
            if (isSpecialistEnemy(soldier.type)) {
                ++hud.specialistKills;
            }
        }
        if (!turretSource) {
            hud.hitmarkerKill = true;
        }
        hud.xpTotal += xp;
        const XpKind killXpKind = (soldier.type == EnemyType::CommanderVex && !soldier.dummy)
                                      ? XpKind::BossKill
                                      : (hitKind == HitKind::Knife ? XpKind::Knife : XpKind::Kill);
        hud.xp.push_back({killXpKind, xp, 0.0f});
        if (head) {
            ++hud.headshots;
            hud.xpTotal += headXp;
            hud.xp.push_back({XpKind::Headshot, headXp, 0.0f});
        }
        int riskExtraXp = 0;
        const float riskBonus = soldier.dummy ? 0.0f : waveRiskXpBonus();
        if (riskBonus > 0.0f) {
            riskExtraXp = static_cast<int>(std::lround(static_cast<float>(xp + (head ? headXp : 0)) * riskBonus));
            if (riskExtraXp > 0) {
                hud.xpTotal += riskExtraXp;
                hud.xp.push_back({XpKind::WaveRisk, riskExtraXp, 0.0f});
            }
        }
        int hardcoreExtraXp = 0;
        if (!soldier.dummy && s_.waves.hardcore && values_->hardcore.xpBonus > 0.0f) {
            const int baseKillXp = xp + (head ? headXp : 0) + riskExtraXp;
            hardcoreExtraXp = static_cast<int>(std::lround(static_cast<float>(baseKillXp) * values_->hardcore.xpBonus));
            if (hardcoreExtraXp > 0) {
                hud.xpTotal += hardcoreExtraXp;
                hud.xp.push_back({XpKind::HardcoreBonus, hardcoreExtraXp, 0.0f});
            }
        }
        ProgressEvent pe;
        pe.kind = ProgressEvent::Kind::Kill;
        pe.enemy = soldier.type;
        pe.source = hitKind == HitKind::Knife ? KillSource::Knife : source_.kind;
        pe.weapon = (pe.source == KillSource::Weapon || pe.source == KillSource::Killstreak) ? source_.weapon : -1;
        pe.headshot = head || (hitKind == HitKind::Explosion && explosionDirect_);
        pe.xp = xp + (head ? headXp : 0) + riskExtraXp + hardcoreExtraXp;
        pe.player = static_cast<std::int8_t>(activePlayer_);
        pe.hardcore = s_.waves.hardcore;
        progress_.push_back(pe);
        emit(EventKind::Kill, pos, 1.0f, 0.025f);
        events_.back().value =
            (head ? EVENT_KILL_HEADSHOT : 0) | (pe.source == KillSource::Fortress ? EVENT_KILL_SILENT : 0);

        if (coopActive_ && !soldier.dummy && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
            const CoopValues& kw = values_->coop;
            const float assistThreshold = std::max(intern.maxHealth * kw.assistMinDamageRatio, 1.0f);
            const int shooter = activePlayer_;
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (p == shooter) continue;
                PlayerSlot& helper = slots_[static_cast<std::size_t>(p)];
                if (!helper.occupied) continue;
                if (intern.damageFromPlayer[static_cast<std::size_t>(p)] < assistThreshold) continue;
                ++helper.hud.assists;
                if (kw.assistXp > 0) {
                    helper.hud.xpTotal += kw.assistXp;
                    helper.hud.xp.push_back({XpKind::Assist, kw.assistXp, 0.0f});
                    ProgressEvent ape;
                    ape.kind = ProgressEvent::Kind::TeamBonus;
                    ape.xp = kw.assistXp;
                    ape.player = static_cast<std::int8_t>(p);
                    progress_.push_back(ape);
                }
                activePlayer_ = p;
                emit(EventKind::Assist, pos, 0.8f, 0.05f);
                activePlayer_ = shooter;
            }
            bool saved = false;
            for (int q = 0; q < MAX_COOP_PLAYERS; ++q) {
                if (q == shooter) continue;
                if (!slots_[static_cast<std::size_t>(q)].occupied) continue;
                if (intern.lastThreatened[static_cast<std::size_t>(q)] <= kw.saviorWindow) {
                    saved = true;
                    break;
                }
            }
            if (saved) {
                ++hud.saviorKills;
                if (kw.saviorXp > 0) {
                    hud.xpTotal += kw.saviorXp;
                    hud.xp.push_back({XpKind::Savior, kw.saviorXp, 0.0f});
                    ProgressEvent rpe;
                    rpe.kind = ProgressEvent::Kind::TeamBonus;
                    rpe.xp = kw.saviorXp;
                    rpe.player = static_cast<std::int8_t>(shooter);
                    progress_.push_back(rpe);
                }
                emit(EventKind::Savior, pos, 0.9f, 0.08f);
            }
        }

        evaluateKill(id, head, hitKind);
    }

    if (isBossEnemy(soldier.type) && !intern.dummy) {
        ProgressEvent bpe;
        bpe.kind = ProgressEvent::Kind::BossWin;
        bpe.enemy = soldier.type;
        bpe.wave = s_.waves.wave;
        bpe.player = coopActive_ ? static_cast<std::int8_t>(-1) : static_cast<std::int8_t>(0);
        bpe.hardcore = s_.waves.hardcore;
        progress_.push_back(bpe);
    }

    if (soldier.type == EnemyType::CommanderVex && !intern.dummy) {
        processVexDeath(id);
    }

    if (soldier.type == EnemyType::Bomber && !intern.dummy) {
        const BomberValues& bm = values_->bomber;
        const Vec3 explPos = soldier.figure.pos + Vec3{0.0f, 1.0f * soldier.figure.scale, 0.0f};
        const float deathRad = soldier.mini ? (bm.deathRadius * 0.55f) : bm.deathRadius;
        const float deathDmg = soldier.mini ? (bm.deathDamage * 0.35f) : bm.deathDamage;
        const float playerSelfFactor = soldier.mini ? 0.35f : 1.0f;
        const DamageSource prevSource = source_;
        const bool prevDirect = explosionDirect_;
        const int killsBefore = s_.hud.kills;
        // Preserve Fortress & K9 sources so turret/K9-triggered Bomber chain kills never trigger personal streaks.
        const bool suppressChainStreak =
            prevSource.kind == KillSource::Fortress ||
            (prevSource.kind == KillSource::Killstreak && prevSource.weapon == static_cast<int>(KillstreakKind::K9Unit));
        source_ = suppressChainStreak ? prevSource : DamageSource{KillSource::Other, -1};
        {
            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyBomber, EnemyType::Bomber, -1, false,
                                                           soldier.mini});
            explode(explPos, deathRad, deathDmg, playerSelfFactor, false);
        }
        source_ = prevSource;
        explosionDirect_ = prevDirect;
        if (!envKill && s_.hud.kills > killsBefore &&
            (source_.kind == KillSource::Weapon || source_.kind == KillSource::Knife ||
             source_.kind == KillSource::Grenade || source_.kind == KillSource::Barrel)) {
            awardMedal(Medal::ChainReaction);
        }
    }

    // --- v4.0 Operation Fortress: Vampire perk heal on kill (disabled in 1v1 PvP, One-Shot Fiesta, Hardcore no-regen) ---
    if (!envKill && !intern.dummy) {
        const bool vampireAllowed = !pvpActive_ && !map_.pvp &&
                                    !hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta) &&
                                    !(s_.waves.hardcore && values_->hardcore.noRegen);
        if (vampireAllowed && !s_.player.dead && !s_.player.downed && !s_.player.bledOut &&
            (perk_.killHeal > 0.0f || perk_.headshotKillHeal > 0.0f)) {
            const float heal = head ? std::max(perk_.headshotKillHeal, perk_.killHeal) : perk_.killHeal;
            if (heal > 0.0f) {
                s_.player.health = std::min(s_.player.health + heal, s_.player.healthMax);
            }
        }
    }

    // --- v3.0 Overdrive M3, M4 & M6 Kill Effects ---
    if (!envKill && !intern.dummy) {
        recordDuelKill(activePlayer_, hitKind, head);
        applyKillTaxOnTeammateKill(activePlayer_);
        const OverdriveValues& od = values_->overdrive;
        if (hasChaosMutator(s_.overdrive, ChaosMutator::Bloodlust) && !s_.player.dead && !s_.player.downed &&
            !s_.player.bledOut) {
            const float heal = s_.player.healthMax * std::max(od.bloodlustKillHealShare, 0.0f);
            s_.player.health = std::min(s_.player.health + heal, s_.player.healthMax);
            p_.bloodlustSpeedRem = std::max(od.bloodlustSpeedDuration, 0.1f);
        }
        if (hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette) && p_.rouletteActive &&
            activePlayer_ >= 0 && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
            ++p_.rouletteKills;
            if (p_.rouletteKills >= std::max(od.rouletteKills, 1)) {
                p_.rouletteKills = 0;
                p_.rouletteSwapPending = true;
            }
        }
        if (upgradeTier(RunUpgrade::EndlessRush) > 0 && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
            p_.endlessRushRefillPending = true;
            ++p_.endlessRushStacks;
            p_.endlessRushRem = std::max(od.endlessRushWindow, 0.5f);
            updatePlayerBuffs();
        }
        if (head && !s_.player.dead && !s_.player.downed && !s_.player.bledOut && s_.player.armorMax > 0.0f) {
            if (const int vaTier = upgradeTier(RunUpgrade::VampireArmor); vaTier > 0) {
                const float share = vaTier == 1 ? od.vampireArmorT1 : (vaTier == 2 ? od.vampireArmorT2 : od.vampireArmorT3);
                s_.player.armor = std::min(s_.player.armor + s_.player.armorMax * std::max(share, 0.0f), s_.player.armorMax);
                emit(EventKind::UpgradeProc, eye());
                events_.back().value = static_cast<int>(RunUpgrade::VampireArmor);
            }
        }
        if (shouldChainLightning) {
            triggerChainLightning(id, pos, upgradeTier(RunUpgrade::ChainLightning));
        }
        if (focusFireDepth_ == 0) {
            if (const int ffTier = focusFireTierForEnemy(id); ffTier > 0) {
                triggerFocusFireExplosion(soldier.figure.pos + Vec3{0.0f, 1.0f * soldier.figure.scale, 0.0f}, ffTier);
            }
        }
        if (hasChaosMutator(s_.overdrive, ChaosMutator::ChainReaction) &&
            (head || (chainReactionDepth_ > 0 && hitKind == HitKind::Explosion))) {
            const Vec3 blastPos = head ? pos : (soldier.figure.pos + Vec3{0.0f, 1.25f * soldier.figure.scale, 0.0f});
            triggerChainReactionExplosion(blastPos, id);
        }
    }
}

// ---------------------------------------------------------------------------
// Soldiers (fixed patrol paths, sight, shooting)
// ---------------------------------------------------------------------------

void Game::placeSoldier(std::size_t id, bool initial) {
    const SoldierValues& g = values_->soldier;
    SoldierInternal& intern = soldiers_[id];
    if (intern.corpse != 0) {
        if (!map_.dummies.empty()) physics_.removeRagdoll(intern.corpse);
        else leaveCorpse(id);
    }

    if (!map_.dummies.empty()) {
        const DummySpot& spot = map_.dummies[id];
        intern = SoldierInternal{};
        intern.dummy = true;
        SoldierState& dummy = s_.soldiers[id];
        dummy = SoldierState{};
        dummy.dummy = true;
        dummy.armored = spot.armored;
        dummy.figure.pos = spot.pos;
        dummy.figure.yaw = spot.yaw;
        dummy.figure.stride = 0.0f;
        dummy.health = values_->dummy.health;
        return;
    }

    const int paths = static_cast<int>(map_.patrols.size());
    int path = static_cast<int>(id) % paths;
    int start = (static_cast<int>(id) / paths) %
                static_cast<int>(map_.patrols[static_cast<std::size_t>(path)].size());
    if (!initial) {
        std::vector<int> free, freeAndFar;
        for (int w = 0; w < paths; ++w) {
            bool occupied = false;
            for (std::size_t i = 0; i < soldiers_.size(); ++i) {
                if (i != id && s_.soldiers[i].alive && soldiers_[i].path == w) occupied = true;
            }
            if (occupied) continue;
            free.push_back(w);
            if (length(map_.patrols[static_cast<std::size_t>(w)][0] - s_.player.pos) >= 14.0f) {
                freeAndFar.push_back(w);
            }
        }
        const std::vector<int>& choice = !freeAndFar.empty() ? freeAndFar : free;
        if (!choice.empty()) {
            path = choice[rng_.nextInt(static_cast<std::uint32_t>(choice.size()))];
        } else {
            path = static_cast<int>(rng_.nextInt(static_cast<std::uint32_t>(paths)));
        }
        start = static_cast<int>(rng_.nextInt(
            static_cast<std::uint32_t>(map_.patrols[static_cast<std::size_t>(path)].size())));
    }
    const std::vector<Vec3>& points = map_.patrols[static_cast<std::size_t>(path)];
    const int count = static_cast<int>(points.size());

    intern = SoldierInternal{};
    intern.path = path;
    intern.waypoint = count > 1 ? (start + 1) % count : 0;
    intern.wait = initial ? 0.5f * static_cast<float>(id % 4) : 0.5f;

    SoldierState& soldier = s_.soldiers[id];
    soldier = SoldierState{};
    soldier.figure.pos = points[static_cast<std::size_t>(start)];
    soldier.figure.yaw = count > 1 ? yawTo(soldier.figure.pos, points[static_cast<std::size_t>(intern.waypoint)])
                                   : yawTo(soldier.figure.pos, map_.playerSpawn);
    soldier.figure.stride = 0.0f;
    soldier.health = g.health;
    soldier.maxHealth = g.health;
    intern.maxHealth = g.health;
}

void Game::leaveCorpse(std::size_t id) {
    SoldierInternal& intern = soldiers_[id];
    SoldierState& g = s_.soldiers[id];
    if (intern.corpse == 0) return;
    if (g.corpseAge >= CORPSE_DURATION) {
        physics_.removeRagdoll(intern.corpse);
    } else {
        Corpse c;
        c.id = intern.corpse;
        c.parts = g.parts;
        c.age = g.corpseAge;
        c.type = g.type;
        c.armored = g.armored;
        c.helmet = g.helmet;
        s_.corpses.push_back(c);
    }
    intern.corpse = 0;
    g.corpse = false;
}

void Game::updateCorpses() {
    std::vector<Corpse>& list = s_.corpses;
    const float fadeStart = CORPSE_DURATION - CORPSE_FADE;
    const bool fortressMode = map_.fortress;
    const float fortressMaxHold = 10.5f; // fade out after ~12 s total in huge Operation Fortress horde waves
    const int maxVisible = fortressMode ? 12 : CORPSES_MAX;

    for (Corpse& c : list) {
        c.age += DT;
        if (fortressMode && c.age >= fortressMaxHold && c.age < fadeStart) {
            c.age = fadeStart;
        }
        physics_.readRagdoll(c.id, c.parts);
    }
    for (std::size_t i = 0; i < list.size();) {
        if (list[i].age < CORPSE_DURATION) {
            ++i;
            continue;
        }
        physics_.removeRagdoll(list[i].id);
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
    }

    // In Operation Fortress, also trim dead soldier slots holding ragdolls so total corpses stay capped cleanly.
    if (fortressMode) {
        for (std::size_t i = 0; i < soldiers_.size(); ++i) {
            if (soldiers_[i].corpse == 0) continue;
            SoldierState& gs = s_.soldiers[i];
            if (gs.corpseAge >= CORPSE_DURATION) {
                physics_.removeRagdoll(soldiers_[i].corpse);
                soldiers_[i].corpse = 0;
                gs.corpse = false;
            } else if (gs.corpseAge >= fortressMaxHold && gs.corpseAge < fadeStart) {
                gs.corpseAge = fadeStart;
            }
        }
    }

    int stay = 0;
    for (const Corpse& c : list) stay += c.age < fadeStart ? 1 : 0;
    if (fortressMode) {
        for (std::size_t i = 0; i < soldiers_.size(); ++i) {
            if (soldiers_[i].corpse != 0 && s_.soldiers[i].corpseAge < fadeStart) ++stay;
        }
    }
    for (Corpse& c : list) {
        if (stay <= maxVisible) break;
        if (c.age >= fadeStart) continue;
        c.age = fadeStart;
        --stay;
    }
    if (fortressMode && stay > maxVisible) {
        // Fade the oldest dead soldier ragdolls first when many enemies die within a few seconds.
        while (stay > maxVisible) {
            std::size_t oldestIdx = soldiers_.size();
            float oldestAge = -1.0f;
            for (std::size_t i = 0; i < soldiers_.size(); ++i) {
                if (soldiers_[i].corpse == 0) continue;
                const float age = s_.soldiers[i].corpseAge;
                if (age >= fadeStart) continue;
                if (age > oldestAge) {
                    oldestAge = age;
                    oldestIdx = i;
                }
            }
            if (oldestIdx >= soldiers_.size()) break;
            s_.soldiers[oldestIdx].corpseAge = fadeStart;
            --stay;
        }
    }
}

void Game::moveSoldiers() {
    const SoldierValues& g = values_->soldier;
    const PlayerState& player = s_.player;
    const Vec3 targetPoint = player.pos + Vec3{0.0f, player.eyeHeight * 0.75f, 0.0f};

    for (std::size_t i = 0; i < soldiers_.size(); ++i) {
        SoldierInternal& intern = soldiers_[i];
        SoldierState& soldier = s_.soldiers[i];
        soldier.hitFlash = std::max(soldier.hitFlash - DT / 0.12f, 0.0f);

        if (!soldier.alive) {
            intern.respawn -= DT;
            if (intern.respawn <= 0.0f) placeSoldier(i, false);
            continue;
        }

        Figure& f = soldier.figure;
        f.flinch = std::max(f.flinch - DT / 0.25f, 0.0f);
        intern.alert = std::max(intern.alert - DT, 0.0f);

        if (intern.burnRem > 0.0f) {
            const float damage = intern.burnDamage * std::min(DT, intern.burnRem);
            intern.burnRem = std::max(intern.burnRem - DT, 0.0f);
            soldier.burning = intern.burnRem;
            const SourceScope source(source_, intern.burnSource);
            damageSoldier(i, damage, static_cast<int>(BodyPartKind::Chest), f.pos + Vec3{0.0f, 1.2f, 0.0f}, Vec3{},
                          HitKind::Burn);
            if (!soldier.alive) continue;
        }
        if (intern.dummy) continue;

        const Vec3 eyeSoldier = f.pos + Vec3{0.0f, SOLDIER_EYE_HEIGHT, 0.0f};
        const Vec3 toPlayer = targetPoint - eyeSoldier;
        const float dist = length(toPlayer);
        bool sees = false;
        if (!player.dead && dist < g.sightRange && dist > 0.01f) {
            const float angle = std::fabs(angleDiff(f.yaw, yawTo(f.pos, player.pos)));
            const bool inView = dist < g.closeRange || intern.alert > 0.0f || intern.combat ||
                                angle < 0.5f * degToRad(g.sightAngle);
            if (inView) sees = !physics_.raycast(eyeSoldier, normalized(toPlayer), dist).hit;
        }
        if (sees) {
            intern.withoutSight = 0.0f;
            if (!intern.combat) {
                intern.combat = true;
                intern.reaction = g.reactionTime;
                intern.inBurst = 0;
                intern.pause = 0.0f;
                intern.shotTimer = 0.0f;
            }
        } else {
            intern.withoutSight += DT;
            if (intern.combat && intern.withoutSight > g.forgetDelay) intern.combat = false;
        }
        if (player.dead) intern.combat = false;

        if (intern.combat) {
            intern.vel = {};
            f.stride = approach(f.stride, 0.0f, 5.0f * DT);
            f.aim = approach(f.aim, 1.0f, 5.0f * DT);
            if (!sees) continue;

            const float diff = angleDiff(f.yaw, yawTo(f.pos, player.pos));
            const float turn = degToRad(g.turnSpeed) * DT;
            f.yaw += std::clamp(diff, -turn, turn);
            if (std::fabs(diff) > 0.2f) continue;

            if (intern.reaction > 0.0f) {
                intern.reaction -= DT;
            } else if (intern.pause > 0.0f) {
                intern.pause -= DT;
            } else {
                intern.shotTimer -= DT;
                while (intern.shotTimer <= 0.0f && !s_.player.dead) {
                    soldierShoots(i, std::clamp(intern.shotTimer + DT, 0.0f, DT));
                    intern.shotTimer += 60.0f / g.fireRate;
                    if (++intern.inBurst >= g.burstCount) {
                        intern.inBurst = 0;
                        intern.pause = g.burstPause * rng_.range(0.8f, 1.3f);
                        intern.shotTimer = 0.0f;
                        break;
                    }
                }
            }
            continue;
        }

        f.aim = approach(f.aim, 0.0f, 3.0f * DT);
        const std::vector<Vec3>& points = map_.patrols[static_cast<std::size_t>(intern.path)];
        if (points.size() < 2 || intern.wait > 0.0f) {
            intern.wait = std::max(intern.wait - DT, 0.0f);
            intern.vel = {};
            f.stride = approach(f.stride, 0.0f, 5.0f * DT);
            continue;
        }
        const Vec3 target = points[static_cast<std::size_t>(intern.waypoint)];
        const Vec3 path = horizontal(target - f.pos);
        const float rem = length(path);
        const float step = g.walkSpeed * DT;
        if (rem <= step) {
            f.pos = target;
            intern.vel = {};
            intern.wait = 1.5f + rng_.range(0.0f, 1.5f);
            const int count = static_cast<int>(points.size());
            if (intern.waypoint + intern.pathDir < 0 || intern.waypoint + intern.pathDir >= count) {
                intern.pathDir = -intern.pathDir;
            }
            intern.waypoint += intern.pathDir;
        } else {
            const Vec3 dir = path * (1.0f / rem);
            f.pos = f.pos + dir * step;
            f.pos.y = target.y;
            intern.vel = dir * g.walkSpeed;
            const float diff = angleDiff(f.yaw, std::atan2(dir.x, dir.z));
            const float turn = degToRad(g.turnSpeed) * DT;
            f.yaw += std::clamp(diff, -turn, turn);
            f.walkPhase += 2.0f * PI * g.walkSpeed / STEP_CYCLE * DT;
            f.stride = approach(f.stride, 1.0f, 5.0f * DT);
        }
    }
}

void Game::soldierShoots(std::size_t id, float offset) {
    const SoldierValues& g = values_->soldier;
    const PlayerState& player = s_.player;
    const Figure& f = s_.soldiers[id].figure;

    const FigurePose pose = computePose(f);
    const Vec3 muzzle = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
    const Vec3 target = player.pos + Vec3{0.0f, player.eyeHeight * 0.7f, 0.0f};
    const float dist = length(target - muzzle);

    float chance = lerp(g.hitClose, g.hitDistant, std::clamp((dist - 10.0f) / 40.0f, 0.0f, 1.0f));
    if (length(horizontal(player.moving)) > 1.15f * values_->player.walkSpeed) chance *= g.hitMoving;
    const bool hits = rng_.unit() < chance;

    Vec3 end = target;
    if (hits) {
        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyGunfire, s_.soldiers[id].type, -1, false,
                                                       s_.soldiers[id].mini});
        damagePlayer(g.damage, f.pos);
    } else {
        const Vec3 dir = normalized(target - muzzle);
        const Vec3 side = normalized(cross(dir, Vec3{0.0f, 1.0f, 0.0f}));
        const float lateral = rng_.range(0.5f, 1.4f) * (rng_.nextInt(2) == 0 ? 1.0f : -1.0f);
        const float high = rng_.range(-0.4f, 0.9f);
        const Vec3 miss = normalized(target + side * lateral + Vec3{0.0f, high, 0.0f} - muzzle);
        const RayHit wall = physics_.raycast(muzzle, miss, 200.0f);
        end = wall.hit ? wall.pos : muzzle + miss * 200.0f;
        if (wall.hit) emitImpact(EventKind::Impact, end, wall.normal, miss, 0.6f, offset);
    }
    s_.tracers.push_back({muzzle, end, 0.0f, false});
    emit(EventKind::EnemyShot, muzzle, 1.0f, offset);
}

// ---------------------------------------------------------------------------
// Streaks, Kill Feed, and Medals
// ---------------------------------------------------------------------------

void Game::evaluateKill(std::size_t id, bool head, HitKind hitKind) {
    const SoldierState& soldier = s_.soldiers[id];
    const PlayerState& s = s_.player;
    HudState& hud = s_.hud;
    const MedalValues& mw = values_->medals;
    const bool bullet = hitKind == HitKind::Bullet;

    KillFeedEntry k;
    k.source = hitKind == HitKind::Knife ? KillSource::Knife : source_.kind;
    k.weapon = (k.source == KillSource::Weapon || k.source == KillSource::Killstreak) ? source_.weapon : -1;
    k.enemy = soldier.type;
    k.dummy = soldier.dummy;
    k.headshot = head;
    k.wallbang = bullet && bulletThroughWall_;
    if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
        k.playerName = slots_[static_cast<std::size_t>(activePlayer_)].name;
        if (!soldier.dummy) {
            const SoldierInternal& intern = soldiers_[id];
            const float threshold = std::max(intern.maxHealth * values_->coop.assistMinDamageRatio, 1.0f);
            int bestAssister = -1;
            float bestDamage = threshold - 0.001f;
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (p == activePlayer_ || !slots_[static_cast<std::size_t>(p)].occupied) continue;
                const float ds = intern.damageFromPlayer[static_cast<std::size_t>(p)];
                if (ds >= threshold && ds > bestDamage) {
                    bestDamage = ds;
                    bestAssister = p;
                }
            }
            if (bestAssister >= 0) {
                k.assistName = slots_[static_cast<std::size_t>(bestAssister)].name;
            }
        }
    }
    hud.killFeed.push_back(k);
    if (hud.killFeed.size() > 5) hud.killFeed.erase(hud.killFeed.begin());
    if (coopActive_) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (p == activePlayer_ || !slots_[static_cast<std::size_t>(p)].occupied) continue;
            auto& kf = slots_[static_cast<std::size_t>(p)].hud.killFeed;
            kf.push_back(k);
            if (kf.size() > 5) kf.erase(kf.begin());
        }
    }

    // Fortress structures and K9 dogs never advance personal multi-kill streaks/announcer events
    // or personal weapon-skill medals; they still credit kill feed, cash, kills, and their medals below.
    const bool fortressKill = (k.source == KillSource::Fortress);
    const bool k9Kill =
        (k.source == KillSource::Killstreak && k.weapon == static_cast<int>(KillstreakKind::K9Unit));
    if (!fortressKill && !k9Kill) {
        hud.streak = p_.sinceKill <= values_->streaks.window ? hud.streak + 1 : 1;
        p_.sinceKill = 0.0f;
        hud.bestStreak = std::max(hud.bestStreak, hud.streak);
        if (hud.streak >= 2) awardStreak(hud.streak);

        const SoldierInternal& soldierIntern = soldiers_[id];
        if (bullet && length(soldier.figure.pos - s.pos) >= mw.longshotMinDist) awardMedal(Medal::Longshot);
        if (bullet && bulletThroughWall_) awardMedal(Medal::Wallbang);
        p_.headStreak = head ? p_.headStreak + 1 : 0;
        if (p_.headStreak >= 3) {
            awardMedal(Medal::Headhunter);
            p_.headStreak = 0;
        }
        if (hitKind == HitKind::Knife && slashSilent_) awardMedal(Medal::Silent);
        if (!s.dead && s.health < mw.closeCallMaxHp) awardMedal(Medal::CloseCall);
        const bool inJump = !s.onGround && p_.airTime >= 0.1f;
        if ((bullet || hitKind == HitKind::Knife) && (s.sliding || inJump)) awardMedal(Medal::OnTheMove);
        if (head && isHeavyArmored(soldier.type)) awardMedal(Medal::CanOpener);

        const int activeHandAmmo = shotLeftHand_ ? s_.weapon.ammoLeft : s_.weapon.ammo;
        if (bullet && !shotUnderbarrel_ && weapon_.magazine > 1 && activeHandAmmo == 1) {
            awardMedal(Medal::LastRound);
        }
        if (bullet && !soldier.dummy && hitWasFull_ && soldierIntern.maxHealth >= 50.0f) {
            awardMedal(Medal::OneShot);
        }
        if (bullet && !shotUnderbarrel_ &&
            (actsLike(weapon_.weaponClass, WeaponClass::Sniper) || actsLike(weapon_.weaponClass, WeaponClass::Kar98k) ||
             actsLike(weapon_.weaponClass, WeaponClass::BarrettM82)) &&
            s.adsRatio >= 0.85f && p_.adsTime <= mw.quickscopeMaxTime) {
            awardMedal(Medal::Quickscope);
        }
        if ((bullet || hitKind == HitKind::Knife) && p_.sinceWeaponSwitch <= mw.quickdrawMaxTime) {
            awardMedal(Medal::Quickdraw);
        }
        if (bullet && smokeBetween(s.pos, soldier.figure.pos)) {
            awardMedal(Medal::SmokeGhost);
        }
        if (shotUnderbarrel_) {
            awardMedal(Medal::UnderbarrelAce);
        }
        if (soldier.type == EnemyType::Bomber && length(soldier.figure.pos - s.pos) < mw.defusedMaxDist) {
            awardMedal(Medal::Defused);
        }
        if (head && soldier.type == EnemyType::Shieldbearer && !soldier.shieldWindow) {
            awardMedal(Medal::ThroughTheVisor);
        }
        if (soldier.type == EnemyType::Sniper && soldierIntern.aimTimer > 0.0f) {
            awardMedal(Medal::CounterSniper);
        }
        if ((bullet || hitKind == HitKind::Knife) && (s.pos.y - soldier.figure.pos.y) >= mw.deathFromAboveMinHeight) {
            awardMedal(Medal::DeathFromAbove);
        }
        if ((bullet || hitKind == HitKind::Knife) && p_.sinceClimb <= mw.parkourMaxTime) {
            awardMedal(Medal::Parkour);
        }
        if (soldier.blinded > 0.0f && !soldier.dummy) {
            awardMedal(Medal::Blinded);
        }
        if (hitKind == HitKind::Burn ||
            (source_.kind == KillSource::Weapon && actsLike(static_cast<WeaponClass>(source_.weapon), WeaponClass::Flamethrower))) {
            p_.fireKillStreak = (p_.sinceFireKill <= mw.pyroWindow) ? p_.fireKillStreak + 1 : 1;
            p_.sinceFireKill = 0.0f;
            if (p_.fireKillStreak >= 2) {
                awardMedal(Medal::Pyromaniac);
                p_.fireKillStreak = 0;
            }
        }
        if (map_.waves && isBlackoutActive(s_)) {
            ++p_.blackoutKills;
            if (p_.blackoutKills >= mw.nightHunterKills) {
                awardMedal(Medal::NightHunter);
                p_.blackoutKills = 0;
            }
        }
        if (s.downed && !soldier.dummy) {
            awardMedal(Medal::LastBreath);
        }
    }
    // --- v4.0 Operation Fortress kill-driven medals & round stats ---
    if (!soldier.dummy) {
        if (source_.kind == KillSource::Fortress) {
            ++hud.fortressKills;
            bool isHeavyCannon = source_.weapon >= static_cast<int>(StructureKind::SiegeHowitzer) &&
                                 source_.weapon <= static_cast<int>(StructureKind::HeliosLaser);
            if (!isHeavyCannon && source_.weapon < 0) {
                for (const FortressPadState& pad : s_.fortress.pads) {
                    if (pad.active() && structurePadType(pad.kind) == PadType::Heavy &&
                        (pad.fxBits & PAD_FX_FIRE) != 0u) {
                        isHeavyCannon = true;
                        break;
                    }
                }
            }
            if (isHeavyCannon) {
                ++hud.heavyCannonKills;
                if (hud.heavyCannonKills % 5 == 0) {
                    awardMedal(Medal::HeavyOrdnance);
                }
            }
        } else if (source_.kind == KillSource::Killstreak) {
            if (source_.weapon == static_cast<int>(KillstreakKind::A10Strafe)) {
                ++hud.a10Kills;
                if (hud.a10Kills % 3 == 0) {
                    awardMedal(Medal::BrrrtOperator);
                }
            } else if (source_.weapon == static_cast<int>(KillstreakKind::K9Unit)) {
                ++hud.k9PackKills;
                if (hud.k9PackKills % 3 == 0) {
                    awardMedal(Medal::PackAlpha);
                }
            }
        }
    }
}

namespace {

constexpr std::size_t MAX_AWARD_POPUPS = 24;

// Keep hud.awards capped at <= MAX_AWARD_POPUPS: prefer evicting the oldest streak
// popup(s) before evicting still-visible medals, without evicting the newly added entry.
void trimAwards(std::vector<AwardPopup>& awards) {
    while (awards.size() > MAX_AWARD_POPUPS) {
        const auto searchEnd = awards.end() - 1;
        const auto oldestStreak = std::find_if(awards.begin(), searchEnd,
                                               [](const AwardPopup& aw) { return aw.streak; });
        if (oldestStreak != searchEnd) {
            awards.erase(oldestStreak);
        } else {
            awards.erase(awards.begin());
        }
    }
}

} // namespace

void Game::awardStreak(int kills) {
    int xp = values_->streaks.xpFor(kills);
    if (s_.waves.hardcore && values_->hardcore.xpBonus > 0.0f && xp > 0) {
        xp = static_cast<int>(std::lround(static_cast<float>(xp) * (1.0f + values_->hardcore.xpBonus)));
    }
    HudState& hud = s_.hud;
    hud.xpTotal += xp;
    if (xp > 0) hud.xp.push_back({XpKind::Streak, xp, 0.0f});
    AwardPopup a;
    a.streak = true;
    a.kills = kills;
    a.xp = xp;
    hud.awards.push_back(a);
    trimAwards(hud.awards);
    ProgressEvent pe;
    pe.kind = ProgressEvent::Kind::Streak;
    pe.source = source_.kind;
    pe.weapon = (source_.kind == KillSource::Weapon) ? source_.weapon : -1;
    pe.streak = kills;
    pe.xp = xp;
    pe.player = static_cast<std::int8_t>(activePlayer_);
    pe.hardcore = s_.waves.hardcore;
    progress_.push_back(pe);
    emit(EventKind::Streak, s_.player.pos, 1.0f, 0.07f);
    events_.back().value = kills;
}

void Game::awardMedal(Medal medal) {
    const MedalValues& w = values_->medals;
    int xp = w.xpFor(medal);
    if (s_.waves.hardcore && values_->hardcore.xpBonus > 0.0f && xp > 0) {
        xp = static_cast<int>(std::lround(static_cast<float>(xp) * (1.0f + values_->hardcore.xpBonus)));
    }
    HudState& hud = s_.hud;
    hud.xpTotal += xp;
    ++hud.medals[static_cast<std::size_t>(medal)];
    if (xp > 0) hud.xp.push_back({XpKind::Medal, xp, 0.0f});
    AwardPopup a;
    a.medal = medal;
    a.xp = xp;
    hud.awards.push_back(a);
    trimAwards(hud.awards);
    ProgressEvent pe;
    pe.kind = ProgressEvent::Kind::Medal;
    pe.source = source_.kind;
    pe.weapon = (source_.kind == KillSource::Weapon) ? source_.weapon : -1;
    pe.medal = medal;
    pe.xp = xp;
    pe.player = static_cast<std::int8_t>(activePlayer_);
    pe.hardcore = s_.waves.hardcore;
    progress_.push_back(pe);
    emit(EventKind::Medal, s_.player.pos, 1.0f, 0.07f);
    events_.back().value = static_cast<int>(medal);
}

} // namespace milly
