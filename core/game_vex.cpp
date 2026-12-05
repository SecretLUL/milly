// Phase 2 BIG BOSS: Commander VEX (airdrop, 3 escalating phases, destructible modules,
// bodyguard call-in & special rules, co-op scaling, guaranteed resupply & 2-wave buff).
#include "core/game.h"

#include "core/game_helpers.h"
#include "core/tick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace game_helpers;

namespace {

constexpr float VEX_ROCKET_SPEED = 28.0f;
constexpr float VEX_JUMP_HEIGHT = 6.2f;
constexpr float VEX_BODY_RADIUS = 1.95f;
constexpr float VEX_BODY_HEIGHT = 6.75f;
constexpr std::size_t VEX_MAX_MORTAR_TARGETS = 8;
// At most this many mortar circles per VEX salvo (as before in Phase 3): each circle costs 16 B in the
// snapshot, which in the 10-player boss case is already close to 1,350 B -> rotate in co-op instead of more circles.
constexpr int VEX_MAX_CIRCLES_PER_SALVO = 4;

// Global breather pause (seconds) between two special abilities (slow-paced colossus pacing).
float vexGlobalPause(std::uint8_t phase, float t, float maxReduction) {
    float base = 7.5f;
    if (phase >= 3) base = 5.5f;
    else if (phase == 2) base = 6.5f;
    if (t <= 0.0f) return base;
    return std::max(base * (1.0f - maxReduction * t), 0.5f);
}

bool isPlayerActivelyReviving(const PlayerState& p) {
    return p.revivingTarget >= 0 || p.revivingRatio > 0.0f;
}

float distPointToSegmentFlat(Vec3 p, Vec3 a, Vec3 b) {
    const Vec3 ab{b.x - a.x, 0.0f, b.z - a.z};
    const float l2 = ab.x * ab.x + ab.z * ab.z;
    if (l2 < 1.0e-5f) return horizontalDistance(p, a);
    const float t = std::clamp(((p.x - a.x) * ab.x + (p.z - a.z) * ab.z) / l2, 0.0f, 1.0f);
    const Vec3 proj{a.x + ab.x * t, 0.0f, a.z + ab.z * t};
    return horizontalDistance(p, proj);
}

float enemyDamageScalar(const GameState& s, const Values& w) {
    float f = 1.0f;
    if (s.waves.phase == WavePhase::Combat && s.waves.riskActive == WaveRisk::NoRegen) {
        f *= w.waveRisk.noRegenDamageFactor;
    }
    if (s.waves.hardcore) {
        f *= w.hardcore.enemyDamageFactor;
    }
    return f;
}

} // namespace

float Game::vexCoopOffenseFactor(int players) const {
    if (players <= 1) return 0.0f;
    const BossWaveValues& bw = values_->bossWave;
    const float s = std::clamp(bw.coopOffenseTwoPlayerShare, 0.01f, 0.99f);
    const int cap = std::max(bw.coopOffenseCapPlayers, 2);
    if (players >= cap) return 1.0f;
    const float raw = 1.0f - std::pow(1.0f - s, static_cast<float>(players - 1));
    const float capRaw = 1.0f - std::pow(1.0f - s, static_cast<float>(cap - 1));
    if (capRaw <= 1.0e-6f) return 1.0f;
    return std::clamp(raw / capRaw, 0.0f, 1.0f);
}

float Game::vexCoopOffenseFactor() const {
    if (!coopActive_) return 0.0f;
    const int players = s_.vex.active ? vexInternal_.coopPlayers : coopPlayerCount();
    return vexCoopOffenseFactor(players);
}

int Game::vexBodyguardCap(int players) const {
    if (players <= 1) return 0;
    const BossWaveValues& bw = values_->bossWave;
    if (players <= 3) return std::max(bw.coopBodyguardCapSmall, 0);
    if (players <= 6) return std::max(bw.coopBodyguardCapMedium, 0);
    return std::max(bw.coopBodyguardCapLarge, 0);
}

int Game::livingVexBodyguards() const {
    int count = 0;
    const std::size_t n = std::min(s_.soldiers.size(), soldiers_.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (s_.soldiers[i].alive && soldiers_[i].isBodyguard) ++count;
    }
    return count;
}

float Game::vexMoveSpeedForPhase(std::uint8_t phase) const {
    const CommanderVexValues& cv = values_->commanderVex;
    float speed = phase >= 3 ? cv.phase3Speed : (phase == 2 ? cv.phase2Speed : cv.walkSpeed);
    const float t = vexCoopOffenseFactor();
    if (t > 0.0f) {
        speed *= 1.0f + values_->bossWave.coopMoveSpeedMaxBonus * t;
    }
    if (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive) {
        speed *= values_->waveRisk.aggressiveSpeedFactor;
    }
    return speed;
}

void Game::resetVexState() {
    s_.vex = VexState{};
    vexInternal_ = VexInternal{};
    s_.waves.bossBlackoutRemaining = 0.0f;
    vexBypassShield_ = false;
    bossFinalePending_ = false;
    bossAnnouncementActive_ = false;
    bossAnnouncementRem_ = 0.0f;
    bossLandingPos_ = {};
}

void Game::initVexState(int soldierIdx, int phase, bool landedImmediately) {
    if (soldierIdx < 0 || static_cast<std::size_t>(soldierIdx) >= s_.soldiers.size()) return;
    const CommanderVexValues& cv = values_->commanderVex;
    const BossWaveValues& bw = values_->bossWave;
    SoldierState& g = s_.soldiers[static_cast<std::size_t>(soldierIdx)];
    SoldierInternal& intern = soldiers_[static_cast<std::size_t>(soldierIdx)];

    s_.vex = VexState{};
    vexInternal_ = VexInternal{};
    s_.vex.active = true;
    s_.vex.soldierIndex = static_cast<std::int16_t>(soldierIdx);
    s_.vex.phase = static_cast<std::uint8_t>(std::clamp(phase, 1, 3));
    s_.vex.moduleMask = 0x0Fu;
    s_.vex.healthMax = std::max(g.maxHealth, g.health);

    // Co-op: record player count on spawn; join/leave adjusts it proportionally later.
    vexInternal_.coopPlayers = std::max(coopPlayerCount(), 1);
    const float moduleScale = coopScale(bw.coopShieldModuleFactorPerPlayer, vexInternal_.coopPlayers);
    s_.vex.shieldMax = cv.shieldMax * moduleScale;
    s_.vex.shield = 0.0f;
    vexInternal_.moduleRocketHp = cv.moduleRocketsHp * moduleScale;
    vexInternal_.moduleLeftHp = cv.moduleLeftHp * moduleScale;
    vexInternal_.moduleRightHp = cv.moduleRightHp * moduleScale;
    vexInternal_.moduleArmorHp = cv.moduleArmorHp * moduleScale;

    const float tOffense = vexCoopOffenseFactor();
    const float coopCdFactor =
        (tOffense > 0.0f) ? std::max(1.0f - bw.coopAbilityCooldownMaxReduction * tOffense, 0.25f) : 1.0f;

    if (s_.vex.phase == 2) {
        g.health = std::min(g.health, s_.vex.healthMax * std::max(cv.phase2Threshold - 0.04f, 0.1f));
        s_.vex.moduleMask = static_cast<std::uint8_t>(s_.vex.moduleMask & ~0x08u);
        vexInternal_.moduleArmorHp = 0.0f;
        vexInternal_.phase2Switched = true;
        if (map_.waves && intern.agent >= 0) {
            navForSoldier(static_cast<std::size_t>(soldierIdx))
                .setSpeed(intern.agent, vexMoveSpeedForPhase(2));
        }
    } else if (s_.vex.phase >= 3) {
        g.health = std::min(g.health, s_.vex.healthMax * std::max(cv.phase3Threshold - 0.04f, 0.05f));
        s_.vex.moduleMask = static_cast<std::uint8_t>(s_.vex.moduleMask & ~0x08u);
        vexInternal_.moduleArmorHp = 0.0f;
        s_.vex.overheated = true;
        vexInternal_.phase2Switched = true;
        vexInternal_.phase3Switched = true;
        if (map_.waves && intern.agent >= 0) {
            navForSoldier(static_cast<std::size_t>(soldierIdx))
                .setSpeed(intern.agent, vexMoveSpeedForPhase(3));
        }
    } else if (tOffense > 0.0f && map_.waves && intern.agent >= 0) {
        navForSoldier(static_cast<std::size_t>(soldierIdx))
            .setSpeed(intern.agent, vexMoveSpeedForPhase(1));
    }
    s_.vex.health = std::max(g.health, 1.0f);

    vexInternal_.landingGroundPos = g.figure.pos;
    if (!landedImmediately) {
        s_.vex.landingActive = true;
        vexInternal_.landingTimer = 0.0f;
        g.figure.pos.y = vexInternal_.landingGroundPos.y + cv.landingHeight;
        if (map_.waves && intern.agent >= 0) navForSoldier(static_cast<std::size_t>(soldierIdx)).stopAgent(intern.agent);
        vexInternal_.attackWait = 4.0f;
    } else {
        s_.vex.landingActive = false;
        vexInternal_.attackWait = 0.5f;
        if (coopActive_ && vexInternal_.coopPlayers >= 2 && s_.vex.phase == 1) {
            vexInternal_.bodyguardP1DelayRem = bw.coopBodyguardPhase1Delay;
        }
    }

    const float cdFactor =
        (s_.vex.phase >= 3 ? cv.overdriveCooldownFactor : 1.0f) * (tOffense > 0.0f ? coopCdFactor : 1.0f);
    vexInternal_.laserCd = 3.0f * cdFactor;
    vexInternal_.mortarCd = 5.0f * cdFactor;
    vexInternal_.flareCd = 9.0f * cdFactor;
    vexInternal_.rocketCd = 4.0f * cdFactor;
    vexInternal_.overloadCd = 8.0f * cdFactor;
    vexInternal_.blackoutCd = 10.0f * cdFactor;
    vexInternal_.napalmCd = (tOffense > 0.0f) ? (4.0f * coopCdFactor) : 4.0f;
    vexInternal_.jumpCd = (tOffense > 0.0f) ? (7.0f * coopCdFactor) : 7.0f;
}

// Co-op: if someone joins or leaves mid-VEX fight, health, shield, and modules are
// rescaled proportionally (percentage stays identical, no unwanted phase transition).
// Dead/bled-out players stay counted so dying doesn't make VEX easier.
void Game::adaptVexToPlayerCount() {
    if (!s_.vex.active || s_.vex.soldierIndex < 0 || static_cast<std::size_t>(s_.vex.soldierIndex) >= s_.soldiers.size()) {
        return;
    }
    const int oldCount = std::max(vexInternal_.coopPlayers, 1);
    const int newCount = std::max(coopPlayerCount(), 1);
    if (oldCount == newCount) return;
    const BossWaveValues& bw = values_->bossWave;
    const float hpFactor = coopScale(bw.coopHpFactorPerPlayer, newCount) / coopScale(bw.coopHpFactorPerPlayer, oldCount);
    const float moduleFactor =
        coopScale(bw.coopShieldModuleFactorPerPlayer, newCount) / coopScale(bw.coopShieldModuleFactorPerPlayer, oldCount);
    vexInternal_.coopPlayers = newCount;

    const std::size_t idx = static_cast<std::size_t>(s_.vex.soldierIndex);
    SoldierState& g = s_.soldiers[idx];
    SoldierInternal& intern = soldiers_[idx];
    if (g.alive) {
        g.health = std::max(g.health * hpFactor, 1.0f);
        g.maxHealth *= hpFactor;
        intern.maxHealth *= hpFactor;
        s_.vex.healthMax *= hpFactor;
        s_.vex.health = g.health;
        // Assist threshold depends on max health -> scale damage dealt per player too.
        for (float& s : intern.damageFromPlayer) s *= hpFactor;
    }
    s_.vex.shieldMax *= moduleFactor;
    s_.vex.shield = std::min(s_.vex.shield * moduleFactor, s_.vex.shieldMax);
    vexInternal_.moduleRocketHp *= moduleFactor;
    vexInternal_.moduleLeftHp *= moduleFactor;
    vexInternal_.moduleRightHp *= moduleFactor;
    vexInternal_.moduleArmorHp *= moduleFactor;

    if (g.alive && map_.waves && intern.agent >= 0) {
        navForSoldier(idx).setSpeed(intern.agent, vexMoveSpeedForPhase(s_.vex.phase) * ksJamPulseSpeedFactor(idx));
    }
    if (oldCount <= 1 && newCount >= 2 && coopActive_ && s_.vex.phase == 1 && !s_.vex.landingActive &&
        !vexInternal_.bodyguardP1Called && vexInternal_.bodyguardP1DelayRem <= 0.0f) {
        vexInternal_.bodyguardP1DelayRem = bw.coopBodyguardPhase1Delay;
    }
}

std::uint8_t Game::vexModuleMaskFor(std::size_t index) const {
    if (s_.vex.active && s_.vex.soldierIndex == static_cast<int>(index)) return s_.vex.moduleMask;
    return 0x0Fu;
}

bool Game::processVexShieldHit(std::size_t index, float& damage, Vec3 pos) {
    if (!s_.vex.active || s_.vex.soldierIndex != static_cast<int>(index)) return false;
    if (!s_.vex.shieldActive || s_.vex.shield <= 0.0f || vexBypassShield_) return false;

    const float absorbed = std::min(s_.vex.shield, damage);
    s_.vex.shield -= absorbed;
    damage -= absorbed;
    if (s_.vex.shield <= 0.0f) {
        s_.vex.shield = 0.0f;
        s_.vex.shieldActive = false;
        emit(EventKind::VexShieldBreak, pos, 1.0f);
        if (coopActive_) events_.back().player = -1;
    }
    return damage <= 0.0f;
}

void Game::hitVexModule(std::size_t index, int part, float damage, Vec3 pos, Vec3 dir) {
    if (index >= s_.soldiers.size()) return;
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (!g.alive) return;

    const CommanderVexValues& cv = values_->commanderVex;
    intern.alert = 3.0f;
    g.hitFlash = 0.6f;
    if (map_.waves) startCombat(index, false);

    damageSoldier(index, damage, static_cast<int>(BodyPartKind::Chest), pos, dir * (BULLET_IMPULSE * 0.5f),
                  HitKind::Bullet, true);

    if (!g.alive || !s_.vex.active || s_.vex.soldierIndex != static_cast<int>(index)) return;

    std::uint8_t bit = 0;
    float* modHp = nullptr;
    if (part == PART_VEX_ROCKET_POD) {
        bit = 0x01u;
        modHp = &vexInternal_.moduleRocketHp;
    } else if (part == PART_VEX_MODULE_LEFT) {
        bit = 0x02u;
        modHp = &vexInternal_.moduleLeftHp;
    } else if (part == PART_VEX_MODULE_RIGHT) {
        bit = 0x04u;
        modHp = &vexInternal_.moduleRightHp;
    } else if (part == PART_VEX_ARMOR) {
        bit = 0x08u;
        modHp = &vexInternal_.moduleArmorHp;
    }
    if (!modHp || (s_.vex.moduleMask & bit) == 0u) return;

    const float hcFactor = (s_.waves.hardcore && !g.dummy) ? values_->hardcore.playerDamageFactor : 1.0f;
    *modHp -= damage * hcFactor;
    if (*modHp > 0.0f) return;

    *modHp = 0.0f;
    const float moduleScale = coopScale(values_->bossWave.coopShieldModuleFactorPerPlayer, vexInternal_.coopPlayers);
    s_.vex.moduleMask = static_cast<std::uint8_t>(s_.vex.moduleMask & ~bit);
    intern.staggerTimer = std::max(intern.staggerTimer, cv.moduleStagger);
    g.staggered = true;
    if (map_.waves && intern.agent >= 0) navForSoldier(index).stopAgent(intern.agent);

    if (part == PART_VEX_ROCKET_POD) {
        s_.vex.rocketLaserActive = false;
        vexInternal_.rocketChargeRem = 0.0f;
    } else if (part == PART_VEX_MODULE_LEFT || part == PART_VEX_MODULE_RIGHT) {
        const float remFactor =
            ((s_.vex.moduleMask & 0x02u) != 0u ? 0.5f : 0.0f) + ((s_.vex.moduleMask & 0x04u) != 0u ? 0.5f : 0.0f);
        s_.vex.shieldMax = cv.shieldMax * moduleScale * remFactor;
        s_.vex.shield = std::min(s_.vex.shield, s_.vex.shieldMax);
        if ((s_.vex.moduleMask & 0x06u) == 0u) {
            const bool wasShieldActive = s_.vex.shieldActive;
            s_.vex.shieldActive = false;
            s_.vex.shield = 0.0f;
            if (wasShieldActive) {
                emit(EventKind::VexShieldBreak, pos, 1.0f);
                if (coopActive_) events_.back().player = -1;
            }
        }
    }

    emit(EventKind::VexModuleDestroyed, pos, 1.0f);
    events_.back().value = part;
    if (coopActive_) events_.back().player = -1;
    if (!coopActive_ || (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS)) {
        awardMedal(Medal::Dismantled);
    }

    if (cv.moduleBreakBonusDamage > 0.0f) {
        vexBypassShield_ = true;
        damageSoldier(index, cv.moduleBreakBonusDamage * moduleScale, static_cast<int>(BodyPartKind::Chest), pos,
                      dir * BULLET_IMPULSE, HitKind::Bullet, false);
        vexBypassShield_ = false;
    }
}

void Game::processVexDeath(std::size_t index) {
    if (!s_.vex.active || s_.vex.soldierIndex < 0 || s_.vex.soldierIndex != static_cast<int>(index)) {
        return;
    }
    const CommanderVexValues& cv = values_->commanderVex;
    const Vec3 pos = index < s_.soldiers.size() ? s_.soldiers[index].figure.pos : Vec3{};
    s_.vex.active = false;
    s_.vex.soldierIndex = -1;
    s_.vex.health = 0.0f;
    s_.vex.shield = 0.0f;
    s_.vex.shieldActive = false;
    s_.vex.landingActive = false;
    s_.vex.jumpActive = false;
    s_.vex.overheated = false;
    s_.vex.warnLaserActive = false;
    s_.vex.rocketLaserActive = false;
    s_.vex.flareActive = false;
    s_.vex.napalmActive = false;
    s_.vex.napalmRem = 0.0f;
    s_.waves.bossBlackoutRemaining = 0.0f;
    vexInternal_ = VexInternal{};
    vexBypassShield_ = false;

    const VexBuffKind buffType = static_cast<VexBuffKind>(1u + rng_.nextInt(4));
    const std::uint8_t buffWaves = static_cast<std::uint8_t>(std::clamp(cv.buffWaves, 1, 255));
    const int bonusXp = std::max(cv.teamBonusXp, 0);

    if (!coopActive_) {
        s_.player.vexBuffKind = buffType;
        s_.player.vexBuffWaves = buffWaves;
        if (bonusXp > 0) {
            s_.hud.xpTotal += bonusXp;
            s_.hud.xp.push_back({XpKind::BossKill, bonusXp, 0.0f});
        }
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            sl.player.vexBuffKind = buffType;
            sl.player.vexBuffWaves = buffWaves;
            if (bonusXp > 0) {
                sl.hud.xpTotal += bonusXp;
                sl.hud.xp.push_back({XpKind::BossKill, bonusXp, 0.0f});
            }
            if (p == activePlayer_) {
                s_.player.vexBuffKind = buffType;
                s_.player.vexBuffWaves = buffWaves;
                if (bonusXp > 0) {
                    s_.hud.xpTotal += bonusXp;
                    s_.hud.xp.push_back({XpKind::BossKill, bonusXp, 0.0f});
                }
            }
        }
    }
    if (bonusXp > 0) {
        ProgressEvent pe;
        pe.kind = ProgressEvent::Kind::TeamBonus;
        pe.xp = bonusXp;
        pe.wave = s_.waves.wave;
        pe.player = coopActive_ ? -1 : 0;
        progress_.push_back(pe);
    }
    emit(EventKind::VexDefeated, pos, 1.0f);
    events_.back().value = static_cast<int>(buffType);
    if (coopActive_) events_.back().player = -1;
}

int Game::chooseVexTargetPlayer(std::size_t index) const {
    if (!coopActive_) {
        if (s_.player.dead || s_.player.downed || s_.player.bledOut) return -1;
        return 0;
    }
    if (const int mag = activeAggroMagnetSlot(); mag >= 0) {
        return mag;
    }
    const SoldierState& g = s_.soldiers[index];
    const SoldierInternal& intern = soldiers_[index];
    const float t = vexCoopOffenseFactor();

    float maxDmg = 0.0f;
    if (t > 0.0f) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!isPlayerTargetable(p)) continue;
            maxDmg = std::max(maxDmg, intern.damageFromPlayer[static_cast<std::size_t>(p)]);
        }
    }

    int best = -1;
    float bestScore = 1.0e9f;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (!isPlayerTargetable(p)) continue;
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        float d = length(sl.player.pos - g.figure.pos);
        const Vec3 pEye = sl.player.pos + Vec3{0.0f, sl.player.eyeHeight, 0.0f};
        if (lineOfSightClear(enemyEye(index), pEye)) d *= 0.72f;
        if (t > 0.0f) {
            // Co-op: lower target stickiness, stronger threat weight on top damage dealers,
            // and strong revive-punishment priority so revives require cover/distraction.
            if (p == intern.targetPlayer) d *= lerp(0.85f, 0.95f, t);
            const float dmg = intern.damageFromPlayer[static_cast<std::size_t>(p)];
            if (dmg > 50.0f) {
                const float dmgRatio = std::clamp(dmg / std::max(maxDmg, 150.0f), 0.0f, 1.0f);
                d *= lerp(1.0f, 0.62f, dmgRatio * (0.5f + 0.5f * t));
            }
            if (isPlayerActivelyReviving(sl.player)) {
                d *= 0.42f;
            }
        } else {
            if (p == intern.targetPlayer) d *= 0.85f;
            if (intern.damageFromPlayer[static_cast<std::size_t>(p)] > 150.0f) d *= 0.88f;
        }
        if (d < bestScore) {
            bestScore = d;
            best = p;
        }
    }
    return best;
}

int Game::chooseVexAbilityTarget(std::size_t index, int primarySlot) const {
    if (!coopActive_) {
        if (s_.player.dead || s_.player.downed || s_.player.bledOut) return -1;
        return 0;
    }
    const bool primaryValid = primarySlot >= 0 && primarySlot < MAX_COOP_PLAYERS && isPlayerTargetable(primarySlot);
    if (vexCoopOffenseFactor() <= 0.0f) {
        if (primaryValid) return primarySlot;
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (isPlayerTargetable(p)) return p;
        }
        return -1;
    }

    const SoldierState& g = s_.soldiers[index];
    const SoldierInternal& intern = soldiers_[index];
    int bestOther = -1;
    float bestScore = -1.0e9f;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (p == primarySlot || !isPlayerTargetable(p)) continue;
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        float score = 0.0f;
        if (isPlayerActivelyReviving(sl.player)) {
            score += 100000.0f;
        }
        const float dmg = intern.damageFromPlayer[static_cast<std::size_t>(p)];
        score += std::min(dmg, 10000.0f) * 2.0f;
        if (p != vexInternal_.lastAbilityTarget) {
            score += 150.0f;
        }
        const float dist = length(sl.player.pos - g.figure.pos);
        score -= 0.5f * dist;
        if (score > bestScore) {
            bestScore = score;
            bestOther = p;
        }
    }
    if (bestOther >= 0) return bestOther;
    return primaryValid ? primarySlot : -1;
}

Vec3 Game::vexTargetPosFor(std::size_t index) const {
    if (!coopActive_) return s_.player.pos;
    const int target = soldiers_[index].targetPlayer;
    if (target >= 0 && target < MAX_COOP_PLAYERS && slots_[static_cast<std::size_t>(target)].occupied && isPlayerTargetable(target)) {
        return slots_[static_cast<std::size_t>(target)].player.pos;
    }
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (isPlayerTargetable(p)) return slots_[static_cast<std::size_t>(p)].player.pos;
    }
    return map_.playerSpawn;
}

void Game::applyVexShockwave(Vec3 pos, float radius, float damage, float kickStrength, bool kickAll) {
    const float sf = enemyDamageScalar(s_, *values_);
    auto applyToActivePlayer = [&]() {
        if (s_.player.dead || s_.player.bledOut) return;
        const float d = length(s_.player.pos - pos);
        if (kickAll) {
            const float frac = radius > 0.1f ? std::clamp(1.0f - d / (radius * 3.0f), 0.55f, 1.0f) : 0.65f;
            s_.view.cameraKick = std::max(s_.view.cameraKick, kickStrength * frac);
            s_.view.landing = std::max(s_.view.landing, 0.85f * frac);
        }
        if (s_.player.downed || d >= radius || radius <= 0.1f) return;
        const float frac = 1.0f - d / radius;
        if (!kickAll) {
            s_.view.cameraKick = std::max(s_.view.cameraKick, kickStrength * frac);
        }
        if (damage > 0.0f) {
            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::VexShockwave, EnemyType::CommanderVex});
            damagePlayer(damage * frac * sf, pos);
        }
    };

    if (!coopActive_) {
        applyToActivePlayer();
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied || sl.player.dead || sl.player.bledOut) continue;
            const PlayerContextScope ctx(*this, p);
            applyToActivePlayer();
        }
    }
}

bool Game::vexBodyCollides(Vec3 groundPos, float radius, float height, float minBlockHeight) const {
    const float zy0 = groundPos.y + 0.15f;
    const float zy1 = groundPos.y + height;
    const float r2 = radius * radius;
    for (const Block& b : map_.blocks) {
        if (b.kind == BlockKind::Floor || b.kind == BlockKind::Marker || b.kind == BlockKind::Railing) continue;
        const float hx = 0.5f * b.size.x;
        const float hy = 0.5f * b.size.y;
        const float hz = 0.5f * b.size.z;
        if (std::fabs(b.pitch) < 1.0e-4f) {
            const float by0 = b.center.y - hy;
            const float by1 = b.center.y + hy;
            if (by1 <= minBlockHeight) continue;
            if (by1 <= zy0 || by0 >= zy1) continue;
            const float dx = groundPos.x - b.center.x;
            const float dz = groundPos.z - b.center.z;
            const float c = std::cos(b.yaw);
            const float s = std::sin(b.yaw);
            // Rotate world offset into the local space of the Y-rotated box (transpose of rotationY).
            const float lx = c * dx - s * dz;
            const float lz = s * dx + c * dz;
            const float nx = std::clamp(lx, -hx, hx);
            const float nz = std::clamp(lz, -hz, hz);
            const float ex = lx - nx;
            const float ez = lz - nz;
            if (ex * ex + ez * ez < r2) return true;
        } else {
            const float cY = std::cos(b.yaw), sY = std::sin(b.yaw);
            const float cX = std::cos(b.pitch), sX = std::sin(b.pitch);
            const float maxWorldY = b.center.y + std::fabs(cX) * hy + std::fabs(sX) * hz;
            if (maxWorldY <= minBlockHeight) continue;
            const float minWorldY = b.center.y - std::fabs(cX) * hy - std::fabs(sX) * hz;
            if (maxWorldY <= zy0 || minWorldY >= zy1) continue;
            const int stepsY = std::max(2, static_cast<int>(std::ceil((zy1 - zy0) / 0.5f)));
            for (int k = 0; k <= stepsY; ++k) {
                const float wy = lerp(zy0, zy1, static_cast<float>(k) / static_cast<float>(stepsY));
                const float dx = groundPos.x - b.center.x;
                const float dy = wy - b.center.y;
                const float dz = groundPos.z - b.center.z;
                // First rotationY(-yaw), then rotationX(-tilt).
                const float yx = cY * dx - sY * dz;
                const float yz = sY * dx + cY * dz;
                const float ly = cX * dy + sX * yz;
                const float lz = -sX * dy + cX * yz;
                const float nx = std::clamp(yx, -hx, hx);
                const float ny = std::clamp(ly, -hy, hy);
                const float nz = std::clamp(lz, -hz, hz);
                const float ex = yx - nx;
                const float ey = ly - ny;
                const float ez = lz - nz;
                if (ex * ex + ez * ez < r2 && std::fabs(ey) < 0.25f) return true;
            }
        }
    }
    return false;
}

bool Game::vexJumpPathClear(Vec3 start, Vec3 target) const {
    if (inBuildingWithMargin(start, VEX_BODY_RADIUS) || inBuildingWithMargin(target, VEX_BODY_RADIUS)) {
        return false;
    }
    if (vexBodyCollides(target, VEX_BODY_RADIUS, VEX_BODY_HEIGHT, 0.0f)) {
        return false;
    }
    const float flatDist = horizontalDistance(start, target);
    const int steps = std::max(16, static_cast<int>(std::ceil(flatDist / 0.5f)));
    const float groundMinY = std::min(start.y, target.y);
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        Vec3 p = lerp(start, target, t);
        if (inBuildingWithMargin(p, VEX_BODY_RADIUS)) return false;
        if (vexBodyCollides({p.x, groundMinY, p.z}, VEX_BODY_RADIUS, VEX_BODY_HEIGHT, 1.6f)) {
            return false;
        }
        p.y += VEX_JUMP_HEIGHT * 4.0f * t * (1.0f - t);
        if (vexBodyCollides(p, VEX_BODY_RADIUS, VEX_BODY_HEIGHT, 0.0f)) {
            return false;
        }
    }
    const Vec3 from = start + Vec3{0.0f, 2.5f, 0.0f};
    const Vec3 to = target + Vec3{0.0f, 2.5f, 0.0f};
    const float dist = length(to - from);
    if (dist > 0.2f) {
        const RayHit wall = physics_.raycast(from, (to - from) * (1.0f / dist), dist);
        if (wall.hit && wall.distance < dist - 0.5f) return false;
    }
    return true;
}

void Game::callVexReinforcements(Vec3 focusPos, int count, bool withBodyguard, int forcedPhase) {
    if (!map_.waves || !nav_.ready()) return;
    const CommanderVexValues& cv = values_->commanderVex;
    const int phase = forcedPhase > 0 ? forcedPhase : std::clamp<int>(s_.vex.phase, 1, 3);

    auto spawnSingle = [&](EnemyType type) -> int {
        Vec3 spawnPos = focusPos;
        if (!map_.entrances.empty()) {
            const std::size_t eIdx = rng_.nextInt(static_cast<std::uint32_t>(map_.entrances.size()));
            const Vec3 gate = map_.entrances[eIdx];
            spawnPos = gate;
            if (const auto p = nav_.randomPoint(gate, 2.2f, rng_)) spawnPos = *p;
        } else if (const auto p = nav_.randomPoint(focusPos, 14.0f, rng_)) {
            spawnPos = *p;
        }
        const int idx = occupySlot(type, spawnPos, yawTo(spawnPos, focusPos));
        if (idx >= 0) {
            SoldierInternal& si = soldiers_[static_cast<std::size_t>(idx)];
            si.guaranteedLoot = true;
            if (s_.waves.phase == WavePhase::Combat) {
                ++s_.waves.left;
                ++s_.waves.total;
            }
            startCombat(static_cast<std::size_t>(idx), false);
        }
        return idx;
    };

    const bool isCoopScaled = coopActive_ && vexInternal_.coopPlayers >= 2;
    const bool allowBodyguard =
        withBodyguard && (!isCoopScaled || livingVexBodyguards() < vexBodyguardCap(vexInternal_.coopPlayers));
    if (allowBodyguard) {
        std::array<EnemyType, 4> candidates{};
        int nCand = 0;
        candidates[nCand++] = EnemyType::Pyro;
        candidates[nCand++] = EnemyType::Technician;
        if (!isBlackoutActive(s_)) {
            candidates[nCand++] = EnemyType::Phantom;
        }
        if (s_.waves.wave >= 20 || (coopActive_ && vexInternal_.coopPlayers >= 2)) {
            candidates[nCand++] = EnemyType::Juggernaut;
        }
        const EnemyType guardType = candidates[rng_.nextInt(static_cast<std::uint32_t>(nCand))];
        const int guardIdx = spawnSingle(guardType);
        if (guardIdx >= 0) {
            SoldierState& gz = s_.soldiers[static_cast<std::size_t>(guardIdx)];
            SoldierInternal& gi = soldiers_[static_cast<std::size_t>(guardIdx)];
            const float baseGuardHp = std::max(gz.maxHealth, 100.0f);
            const float moduleScale =
                coopScale(values_->bossWave.coopShieldModuleFactorPerPlayer, vexInternal_.coopPlayers);
            const float guardHp = std::max(baseGuardHp * cv.bodyguardHpFactor * moduleScale, 100.0f);
            gz.health = guardHp;
            gz.maxHealth = guardHp;
            gi.maxHealth = guardHp;
            gi.isBodyguard = true;
            gi.guaranteedLoot = true;
            if (guardType == EnemyType::Technician) gi.sentryCooldown = 0.5f;
            emit(EventKind::VexBodyguardCall, gz.figure.pos, 1.0f);
            events_.back().value = static_cast<int>(guardType);
            if (coopActive_) events_.back().player = -1;
        }
    }

    const int freeLimit = std::max(maxSimultaneousEnemies() + 4 - livingSoldiers(), 0);
    const int spawnCount = std::min(std::max(count, 0), freeLimit);
    for (int k = 0; k < spawnCount; ++k) {
        EnemyType t = EnemyType::Soldier;
        if (isCoopScaled) {
            if (phase <= 1) {
                static constexpr std::array<EnemyType, 4> P1_ELITE = {
                    EnemyType::Armored, EnemyType::Infiltrator, EnemyType::Rusher, EnemyType::Soldier};
                t = P1_ELITE[static_cast<std::size_t>(k) % P1_ELITE.size()];
            } else if (phase == 2) {
                static constexpr std::array<EnemyType, 4> P2_ELITE = {
                    EnemyType::Grenadier, EnemyType::Shieldbearer, EnemyType::Bomber, EnemyType::Infiltrator};
                t = P2_ELITE[static_cast<std::size_t>(k) % P2_ELITE.size()];
            } else {
                static constexpr std::array<EnemyType, 5> P3_ELITE = {
                    EnemyType::Armored, EnemyType::Grenadier, EnemyType::Shieldbearer, EnemyType::Bomber,
                    EnemyType::Infiltrator};
                t = P3_ELITE[static_cast<std::size_t>(k) % P3_ELITE.size()];
            }
        } else if (phase <= 1) {
            t = (k % 2 == 0) ? EnemyType::Rusher : EnemyType::Soldier;
        } else if (phase == 2) {
            if (k % 3 == 0) t = EnemyType::Infiltrator;
            else if (k % 3 == 1) t = EnemyType::Bomber;
            else t = EnemyType::Rusher;
        } else {
            if (k % 2 == 0) t = EnemyType::Shieldbearer;
            else t = EnemyType::Rusher;
        }
        spawnSingle(t);
    }
}

void Game::triggerVexPhase2Transition(std::size_t index) {
    if (vexInternal_.phase2Switched || index >= s_.soldiers.size()) return;
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const CommanderVexValues& cv = values_->commanderVex;

    vexInternal_.phase2Switched = true;
    s_.vex.phase = 2;
    s_.vex.moduleMask = static_cast<std::uint8_t>(s_.vex.moduleMask & ~0x08u);
    vexInternal_.moduleArmorHp = 0.0f;

    const float tOffense = vexCoopOffenseFactor();
    const float coopCdFactor =
        (tOffense > 0.0f) ? std::max(1.0f - values_->bossWave.coopAbilityCooldownMaxReduction * tOffense, 0.25f) : 1.0f;
    if (map_.waves && intern.agent >= 0) {
        navForSoldier(index).setSpeed(intern.agent, vexMoveSpeedForPhase(2) * ksJamPulseSpeedFactor(index));
    }

    // Smoke and flashblind salvo on transition (without blinding VEX himself).
    const Vec3 smokePositions[2] = {
        g.figure.pos + Vec3{1.4f, 0.2f, 0.0f},
        g.figure.pos + Vec3{-1.4f, 0.2f, 0.0f},
    };
    for (const Vec3& sp : smokePositions) {
        SmokeCloud sc;
        sc.pos = sp;
        sc.duration = values_->smoke.duration;
        sc.radius = values_->smoke.radius;
        s_.smoke.push_back(sc);
        emit(EventKind::SmokeStart, sp);
        if (coopActive_) events_.back().player = -1;
    }

    const float vexScale = std::max(1.0f, g.figure.bulk);
    const Vec3 flashblindPos = g.figure.pos + Vec3{0.0f, 1.35f * vexScale, 0.0f};
    emit(EventKind::FlashBang, flashblindPos);
    if (coopActive_) events_.back().player = -1;
    const FlashValues& fv = values_->flash;
    auto flashblindActivePlayer = [&]() {
        const PlayerState& p = s_.player;
        if (p.dead || p.downed || p.bledOut) return;
        const float d = length(eye() - flashblindPos);
        if (d > 1.5f * fv.radius || !lineOfSightClear(flashblindPos, eye())) return;
        const Vec3 look = lookDirection(p.yaw, p.pitch);
        const float toward = d < 0.5f ? 1.0f : dot(look, (flashblindPos - eye()) * (1.0f / d));
        const float strength =
            std::clamp((toward + 0.25f) / 1.25f, 0.25f, 1.0f) * std::clamp(1.4f - d / (fv.radius * 1.25f), 0.35f, 1.0f);
        s_.hud.flashblind = std::max(s_.hud.flashblind, fv.playerDuration * strength);
        s_.hud.tinnitus = std::max(s_.hud.tinnitus, fv.playerDuration * 0.75f);
        emit(EventKind::PlayerFlashed, eye(), strength);
    };
    if (!coopActive_) {
        flashblindActivePlayer();
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!isPlayerTargetable(p)) continue;
            const PlayerContextScope ctx(*this, p);
            flashblindActivePlayer();
        }
    }

    // Activate shield overload if VEX is in Phase 2 (not on direct breakthrough to Phase 3)
    // and at least 1 energy module is still intact.
    const float hpFrac = g.health / std::max(s_.vex.healthMax, 1.0f);
    if (hpFrac > cv.phase3Threshold && (s_.vex.moduleMask & 0x06u) != 0u && s_.vex.shieldMax > 0.0f) {
        s_.vex.shieldActive = true;
        s_.vex.shield = s_.vex.shieldMax;
        vexInternal_.overloadCd = (tOffense > 0.0f) ? (cv.overloadCooldown * coopCdFactor) : cv.overloadCooldown;
        emit(EventKind::VexShieldOverload, g.figure.pos, 1.0f);
        if (coopActive_) events_.back().player = -1;
    }
    vexInternal_.attackWait = std::max(vexInternal_.attackWait, 5.0f);
    vexInternal_.rocketCd = (tOffense > 0.0f) ? (6.0f * coopCdFactor) : 6.0f;
    vexInternal_.blackoutCd = (tOffense > 0.0f) ? (15.0f * coopCdFactor) : 15.0f;

    emit(EventKind::VexPhaseChange, g.figure.pos, 1.0f);
    events_.back().value = 2;
    if (coopActive_) events_.back().player = -1;

    // Co-op (2+ players): call a bodyguard on Phase 2 transition (even on Wave 10).
    if (coopActive_ && vexInternal_.coopPlayers >= 2 && !vexInternal_.bodyguardP2Called) {
        vexInternal_.bodyguardP2Called = true;
        const Vec3 pos = g.figure.pos; // copy before vector reallocation in callVexReinforcements
        callVexReinforcements(pos, 0, true, 2);
    }
}

void Game::triggerVexPhase3Transition(std::size_t index) {
    if (vexInternal_.phase3Switched || index >= s_.soldiers.size()) return;
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const CommanderVexValues& cv = values_->commanderVex;

    vexInternal_.phase3Switched = true;
    s_.vex.phase = 3;
    s_.vex.overheated = true;
    s_.vex.moduleMask = static_cast<std::uint8_t>(s_.vex.moduleMask & ~0x08u);
    vexInternal_.moduleArmorHp = 0.0f;

    const float tOffense = vexCoopOffenseFactor();
    const float coopCdFactor =
        (tOffense > 0.0f) ? std::max(1.0f - values_->bossWave.coopAbilityCooldownMaxReduction * tOffense, 0.25f) : 1.0f;
    if (map_.waves && intern.agent >= 0) {
        navForSoldier(index).setSpeed(intern.agent, vexMoveSpeedForPhase(3) * ksJamPulseSpeedFactor(index));
    }

    const float cdF = std::clamp(cv.overdriveCooldownFactor, 0.25f, 1.0f);
    vexInternal_.laserCd *= cdF;
    vexInternal_.mortarCd *= cdF;
    vexInternal_.flareCd *= cdF;
    vexInternal_.rocketCd *= cdF;
    vexInternal_.overloadCd *= cdF;
    vexInternal_.blackoutCd *= cdF;
    vexInternal_.attackWait = std::max(vexInternal_.attackWait, 4.5f);
    vexInternal_.napalmCd = (tOffense > 0.0f) ? (6.0f * coopCdFactor) : 6.0f;
    vexInternal_.jumpCd = (tOffense > 0.0f) ? (11.0f * coopCdFactor) : 11.0f;

    emit(EventKind::VexPhaseChange, g.figure.pos, 1.0f);
    events_.back().value = 3;
    if (coopActive_) events_.back().player = -1;

    const int playerCount = std::max(vexInternal_.coopPlayers, 1);
    const bool isWave10Solo = (s_.waves.wave > 0 && s_.waves.wave < 20 && (!coopActive_ || playerCount <= 1));
    bool withBodyguard = false;
    if (!isWave10Solo && !vexInternal_.bodyguardP3Called) {
        vexInternal_.bodyguardP3Called = true;
        withBodyguard = true;
    }
    const Vec3 pos = g.figure.pos; // copy before vector reallocation in callVexReinforcements
    callVexReinforcements(pos, 2 + values_->bossWave.coopReinforcePerPlayer * (playerCount - 1), withBodyguard, 3);
}

void Game::updateVexWorld() {
    if (!s_.vex.active) return;
    const CommanderVexValues& cv = values_->commanderVex;
    const BossWaveValues& bw = values_->bossWave;
    const float tOffense = vexCoopOffenseFactor();
    const float coopDmgFactor = (tOffense > 0.0f) ? (1.0f + bw.coopAbilityDamageMaxBonus * tOffense) : 1.0f;
    const float coopCdFactor =
        (tOffense > 0.0f) ? std::max(1.0f - bw.coopAbilityCooldownMaxReduction * tOffense, 0.25f) : 1.0f;
    const float telegraphFactor =
        (tOffense > 0.0f) ? std::max(1.0f - bw.coopTelegraphMaxReduction * tOffense, 0.35f) : 1.0f;
    const float rocketSpeed =
        (tOffense > 0.0f) ? (VEX_ROCKET_SPEED * (1.0f + bw.coopRocketSpeedMaxBonus * tOffense)) : VEX_ROCKET_SPEED;

    // 1. Update burning napalm carpet globally (solo & all co-op players).
    if (s_.vex.napalmActive && s_.vex.napalmRem > 0.0f) {
        s_.vex.napalmRem = std::max(s_.vex.napalmRem - DT, 0.0f);
        const float halfWidth = std::max(cv.napalmWidth * 0.5f, 0.6f);
        const float lineY = 0.5f * (s_.vex.napalmStart.y + s_.vex.napalmEnd.y);
        const float tickDamage = (tOffense > 0.0f)
                                     ? (cv.napalmDps * coopDmgFactor * enemyDamageScalar(s_, *values_) * DT)
                                     : (cv.napalmDps * enemyDamageScalar(s_, *values_) * DT);
        auto burnActive = [&]() {
            if (s_.player.dead || s_.player.downed || s_.player.bledOut) return;
            if (std::fabs(s_.player.pos.y - lineY) > 1.8f) return;
            if (distPointToSegmentFlat(s_.player.pos, s_.vex.napalmStart, s_.vex.napalmEnd) <= halfWidth) {
                const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::VexNapalm, EnemyType::CommanderVex});
                damagePlayer(tickDamage, s_.vex.napalmStart);
            }
        };
        if (!coopActive_) {
            burnActive();
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!isPlayerTargetable(p)) continue;
                const PlayerContextScope ctx(*this, p);
                burnActive();
            }
        }
        if (s_.vex.napalmRem <= 0.0f) {
            s_.vex.napalmActive = false;
        }
    }

    if (s_.vex.soldierIndex < 0 || static_cast<std::size_t>(s_.vex.soldierIndex) >= s_.soldiers.size()) {
        return;
    }
    const std::size_t idx = static_cast<std::size_t>(s_.vex.soldierIndex);
    float hpFrac = 1.0f;
    {
        SoldierState& g = s_.soldiers[idx];
        SoldierInternal& intern = soldiers_[idx];
        if (!g.alive) return;

        s_.vex.health = std::max(g.health, 0.0f);

        // 2. Count down flare timer.
        if (s_.vex.flareActive) {
            vexInternal_.flareRem -= DT;
            if (vexInternal_.flareRem <= 0.0f) {
                s_.vex.flareActive = false;
                vexInternal_.flareRem = 0.0f;
            }
        }

        // 3. Rocket-thruster landing in the middle of the arena (independent of combat state).
        if (s_.vex.landingActive) {
            vexInternal_.landingTimer += DT;
            const float duration = std::max(cv.landingDuration, 0.1f);
            const float t = std::clamp(vexInternal_.landingTimer / duration, 0.0f, 1.0f);
            g.figure.pos = vexInternal_.landingGroundPos;
            g.figure.pos.y = vexInternal_.landingGroundPos.y + cv.landingHeight * (1.0f - t * t);
            g.figure.stride = 0.0f;
            g.move = {};
            if (t >= 1.0f) {
                s_.vex.landingActive = false;
                g.figure.pos = vexInternal_.landingGroundPos;
                if (map_.waves && intern.agent >= 0) {
                    navForSoldier(idx).teleportAgent(intern.agent, vexInternal_.landingGroundPos);
                }
                applyVexShockwave(vexInternal_.landingGroundPos, cv.landingRadius, cv.landingDamage, 2.2f, true);
                emit(EventKind::VexLanding, vexInternal_.landingGroundPos, 1.0f);
                if (coopActive_) events_.back().player = -1;
                vexInternal_.attackWait = std::max(vexInternal_.attackWait, 4.0f);
                if (coopActive_ && vexInternal_.coopPlayers >= 2 && s_.vex.phase == 1 && !vexInternal_.bodyguardP1Called) {
                    vexInternal_.bodyguardP1DelayRem = bw.coopBodyguardPhase1Delay;
                }
                if (map_.waves) startCombat(idx, true);
            }
            return;
        }

        // 4. Phase-3 Exo-Jump trajectory.
        if (s_.vex.jumpActive) {
            vexInternal_.jumpTimer += DT;
            const float duration = std::max(cv.jumpDuration, 0.2f);
            const float t = std::clamp(vexInternal_.jumpTimer / duration, 0.0f, 1.0f);
            Vec3 p = lerp(vexInternal_.jumpStart, vexInternal_.jumpTarget, t);
            p.y += VEX_JUMP_HEIGHT * 4.0f * t * (1.0f - t);
            g.figure.pos = p;
            g.figure.yaw = yawTo(vexInternal_.jumpStart, vexInternal_.jumpTarget);
            g.figure.stride = 0.0f;
            g.move = {};
            if (t >= 1.0f) {
                s_.vex.jumpActive = false;
                g.figure.pos = vexInternal_.jumpTarget;
                if (map_.waves && intern.agent >= 0) {
                    navForSoldier(idx).teleportAgent(intern.agent, vexInternal_.jumpTarget);
                }
                const float jumpDmg = (tOffense > 0.0f) ? (cv.jumpDamage * coopDmgFactor) : cv.jumpDamage;
                applyVexShockwave(vexInternal_.jumpTarget, cv.jumpRadius, jumpDmg, 1.8f, true);
                emit(EventKind::VexExoJump, vexInternal_.jumpTarget, 1.0f);
                if (coopActive_) events_.back().player = -1;
                vexInternal_.jumpCd = (tOffense > 0.0f)
                                          ? (cv.jumpCooldown * cv.overdriveCooldownFactor * coopCdFactor)
                                          : (cv.jumpCooldown * cv.overdriveCooldownFactor);
                vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
            }
            return;
        }

        hpFrac = g.health / std::max(s_.vex.healthMax, 1.0f);
    }

    // 5. Phase transitions (66% and 33% HP) and co-op Phase 1 delayed bodyguard (~4.5s after landing).
    // Important: callVexReinforcements() inside transitions may reallocate s_.soldiers / soldiers_,
    // so fetch g & intern from the vector again after transitions.
    if (coopActive_ && vexInternal_.coopPlayers >= 2 && !vexInternal_.bodyguardP1Called &&
        vexInternal_.bodyguardP1DelayRem > 0.0f) {
        vexInternal_.bodyguardP1DelayRem = std::max(vexInternal_.bodyguardP1DelayRem - DT, 0.0f);
        if (vexInternal_.bodyguardP1DelayRem <= 0.0f) {
            vexInternal_.bodyguardP1Called = true;
            const Vec3 pos = s_.soldiers[idx].figure.pos; // copy before vector reallocation
            callVexReinforcements(pos, 0, true, 1);
        }
    }
    if (s_.vex.phase < 2 && !vexInternal_.phase2Switched && hpFrac <= cv.phase2Threshold) {
        triggerVexPhase2Transition(idx);
    }
    if (s_.vex.phase < 3 && !vexInternal_.phase3Switched && hpFrac <= cv.phase3Threshold) {
        triggerVexPhase3Transition(idx);
    }

    SoldierState& g = s_.soldiers[idx];
    SoldierInternal& intern = soldiers_[idx];

    // 6. Shield module monitoring in Phase 2/3: active shield does NOT regenerate (higher shield HP instead);
    //    if both energy modules fail, the shield breaks immediately.
    if (s_.vex.shieldActive && (s_.vex.moduleMask & 0x06u) == 0u) {
        s_.vex.shieldActive = false;
        s_.vex.shield = 0.0f;
        s_.vex.shieldMax = 0.0f;
        emit(EventKind::VexShieldBreak, g.figure.pos, 1.0f);
        if (coopActive_) events_.back().player = -1;
    }

    // 7. Count down cooldowns & global breather pause (active telegraphs 8 & 9 always stay active!).
    vexInternal_.attackWait = std::max(vexInternal_.attackWait - DT, 0.0f);
    vexInternal_.laserCd = std::max(vexInternal_.laserCd - DT, 0.0f);
    vexInternal_.mortarCd = std::max(vexInternal_.mortarCd - DT, 0.0f);
    vexInternal_.flareCd = std::max(vexInternal_.flareCd - DT, 0.0f);
    if (s_.vex.phase >= 2) {
        vexInternal_.rocketCd = std::max(vexInternal_.rocketCd - DT, 0.0f);
        if (!s_.vex.shieldActive) {
            vexInternal_.overloadCd = std::max(vexInternal_.overloadCd - DT, 0.0f);
        }
        vexInternal_.blackoutCd = std::max(vexInternal_.blackoutCd - DT, 0.0f);
    }
    if (s_.vex.phase >= 3) {
        vexInternal_.napalmCd = std::max(vexInternal_.napalmCd - DT, 0.0f);
        vexInternal_.jumpCd = std::max(vexInternal_.jumpCd - DT, 0.0f);
    }

    const float baseCdFactor = s_.vex.phase >= 3 ? std::clamp(cv.overdriveCooldownFactor, 0.25f, 1.0f) : 1.0f;
    const float cdFactor = (tOffense > 0.0f) ? (baseCdFactor * coopCdFactor) : baseCdFactor;
    const float sf = enemyDamageScalar(s_, *values_);
    const bool blocked = intern.staggerTimer > 0.0f || enemyBlinded(idx);
    const Vec3 targetPos = vexTargetPosFor(idx);
    const bool hasLivingPlayer = (!coopActive_ && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) ||
                                 (coopActive_ && !allCoopPlayersDefeated());

    // 8. Ongoing piercing warning laser (Phase 1+).
    const float vexScale = std::max(1.0f, g.figure.bulk);
    if (s_.vex.warnLaserActive) {
        vexInternal_.laserChargeRem -= DT;
        s_.vex.warnLaserFrom = g.figure.pos + Vec3{0.0f, 1.42f * vexScale, 0.0f};
        const float laserTotalCharge = (tOffense > 0.0f) ? (cv.laserCharge * telegraphFactor) : cv.laserCharge;
        const float freezeFrac = (tOffense > 0.0f) ? lerp(0.35f, 0.20f, tOffense) : 0.35f;
        if (vexInternal_.laserChargeRem > laserTotalCharge * freezeFrac && hasLivingPlayer) {
            Vec3 laserTrackPos = targetPos;
            if (coopActive_ && tOffense > 0.0f && vexInternal_.lastAbilityTarget >= 0 &&
                vexInternal_.lastAbilityTarget < MAX_COOP_PLAYERS &&
                isPlayerTargetable(vexInternal_.lastAbilityTarget)) {
                laserTrackPos = slots_[static_cast<std::size_t>(vexInternal_.lastAbilityTarget)].player.pos;
            }
            s_.vex.warnLaserTo = laserTrackPos + Vec3{0.0f, 1.35f, 0.0f};
        }
        if (blocked) {
            s_.vex.warnLaserActive = false;
            vexInternal_.laserChargeRem = 0.0f;
            vexInternal_.laserCd = cv.laserCooldown * cdFactor * 0.5f;
        } else if (vexInternal_.laserChargeRem <= 0.0f) {
            const Vec3 from = s_.vex.warnLaserFrom;
            const Vec3 diff = s_.vex.warnLaserTo - from;
            const float dl = length(diff);
            const Vec3 dir = dl > 1.0e-4f ? diff * (1.0f / dl) : Vec3{std::sin(g.figure.yaw), 0.0f, std::cos(g.figure.yaw)};
            const RayHit wall = physics_.raycast(from, dir, cv.laserRange);
            const float beamLen = wall.hit ? std::min(wall.distance + 0.8f, cv.laserRange) : cv.laserRange;
            const Vec3 end = from + dir * beamLen;
            const float laserDmg = (tOffense > 0.0f) ? (cv.laserDamage * coopDmgFactor * sf) : (cv.laserDamage * sf);

            auto checkLaserHit = [&]() {
                if (s_.player.dead || s_.player.downed || s_.player.bledOut) return;
                const Vec3 m = s_.player.pos + Vec3{0.0f, 1.0f, 0.0f};
                const float along = std::clamp(dot(m - from, dir), 0.0f, beamLen);
                const Vec3 point = from + dir * along;
                if (length(m - point) <= 0.65f) {
                    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::VexLaser, EnemyType::CommanderVex});
                    damagePlayer(laserDmg, from);
                }
            };
            if (!coopActive_) {
                checkLaserHit();
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (!isPlayerTargetable(p)) continue;
                    const PlayerContextScope ctx(*this, p);
                    checkLaserHit();
                }
            }
            s_.tracers.push_back({from, end, 0.0f, false});
            emit(EventKind::EnemySniper, from, 1.0f);
            if (coopActive_) events_.back().player = -1;
            s_.vex.warnLaserActive = false;
            vexInternal_.laserChargeRem = 0.0f;
            vexInternal_.laserCd = cv.laserCooldown * cdFactor;
            vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        }
    }

    // 9. Ongoing 3-target laser rocket fan (Phase 2+, requires intact rocket module).
    if (s_.vex.rocketLaserActive) {
        vexInternal_.rocketChargeRem -= DT;
        if ((s_.vex.moduleMask & 0x01u) == 0u || blocked) {
            s_.vex.rocketLaserActive = false;
            vexInternal_.rocketChargeRem = 0.0f;
        } else if (vexInternal_.rocketChargeRem <= 0.0f) {
            const VexModuleGeometry rl = computeVexRocketPod(g.figure);
            const Vec3 start = rl.center + Vec3{0.0f, 0.15f * vexScale, 0.0f};
            const int count = std::clamp(cv.rocketCount, 1, 3);
            const float rocketDmg = (tOffense > 0.0f) ? (cv.rocketDamage * coopDmgFactor * sf) : (cv.rocketDamage * sf);
            for (int r = 0; r < count; ++r) {
                const Vec3 tPoint = s_.vex.rocketTargets[static_cast<std::size_t>(r)];
                const Vec3 diff = tPoint - start;
                const float l = length(diff);
                const Vec3 dir = l > 0.1f ? diff * (1.0f / l) : Vec3{std::sin(g.figure.yaw), 0.0f, std::cos(g.figure.yaw)};
                Grenade gr;
                gr.kind = GRENADE_ROCKET;
                gr.pos = start + dir * (0.45f * vexScale);
                gr.vel = dir * rocketSpeed;
                gr.fromEnemy = true;
                gr.owner = -1;
                gr.ownerEnemy = EnemyType::CommanderVex;
                gr.damage = rocketDmg;
                gr.radius = cv.rocketRadius;
                gr.gravity = 0.01f;
                gr.selfDamageFactor = 1.0f;
                s_.grenades.push_back(gr);
            }
            emit(EventKind::RocketLaunch, start, 1.0f);
            if (coopActive_) events_.back().player = -1;
            s_.vex.rocketLaserActive = false;
            vexInternal_.rocketChargeRem = 0.0f;
            vexInternal_.rocketCd = cv.rocketCooldown * cdFactor;
            vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        }
    }

    if (blocked || !hasLivingPlayer || intern.ai != Ai::Combat || vexInternal_.attackWait > 0.0f ||
        s_.vex.warnLaserActive || s_.vex.rocketLaserActive) {
        return;
    }

    // 10. Trigger abilities (one by priority per tick, then global slow-paced pause).
    const float dist = length(targetPos - g.figure.pos);
    const int splitSlot = (coopActive_ && tOffense > 0.0f) ? chooseVexAbilityTarget(idx, intern.targetPlayer) : -1;
    const Vec3 splitPos = (splitSlot >= 0 && splitSlot < MAX_COOP_PLAYERS && isPlayerTargetable(splitSlot))
                              ? slots_[static_cast<std::size_t>(splitSlot)].player.pos
                              : targetPos;

    const Navigation& vNav = navForSoldier(idx);
    if (s_.vex.phase >= 3 && vexInternal_.jumpCd <= 0.0f && !s_.vex.warnLaserActive && !s_.vex.rocketLaserActive &&
        !enemiesStandStill_ && vNav.ready()) {
        int jumpSlot = intern.targetPlayer;
        Vec3 jumpGoalPos = targetPos;
        if (coopActive_ && tOffense > 0.0f && splitSlot >= 0) {
            const float splitDist = length(splitPos - g.figure.pos);
            if (!inBuilding(splitPos) && splitDist >= 4.0f && splitDist <= 32.0f) {
                jumpSlot = splitSlot;
                jumpGoalPos = splitPos;
            }
        }
        const float jumpDist = length(jumpGoalPos - g.figure.pos);
        if (!inBuilding(jumpGoalPos) && jumpDist >= 4.0f && jumpDist <= 32.0f) {
            Vec3 wish = jumpGoalPos;
            const Vec3 dir = horizontal(g.figure.pos - jumpGoalPos);
            if (length(dir) > 0.1f) wish = jumpGoalPos + normalized(dir) * 3.0f;
            std::optional<Vec3> landed = vNav.nearestPoint(wish, 3.0f, false, true);
            if (!landed) landed = vNav.nearestPoint(jumpGoalPos, 3.5f, false, true);
            if (landed && horizontalDistance(g.figure.pos, *landed) >= 3.0f &&
                vexJumpPathClear(g.figure.pos, *landed)) {
                s_.vex.jumpActive = true;
                vexInternal_.jumpTimer = 0.0f;
                vexInternal_.jumpStart = g.figure.pos;
                vexInternal_.jumpTarget = *landed;
                if (coopActive_ && tOffense > 0.0f && jumpSlot >= 0) {
                    vexInternal_.lastAbilityTarget = jumpSlot;
                }
                vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
                if (intern.agent >= 0) navForSoldier(idx).stopAgent(intern.agent);
                return;
            }
        }
    }

    if (s_.vex.phase >= 3 && vexInternal_.napalmCd <= 0.0f && !s_.vex.napalmActive) {
        const Vec3 napalmGoalPos = (coopActive_ && tOffense > 0.0f && splitSlot >= 0) ? splitPos : targetPos;
        const Vec3 dir = length(horizontal(napalmGoalPos - g.figure.pos)) > 0.1f
                             ? normalized(horizontal(napalmGoalPos - g.figure.pos))
                             : Vec3{std::sin(g.figure.yaw), 0.0f, std::cos(g.figure.yaw)};
        Vec3 nStart = g.figure.pos + dir * 1.2f;
        Vec3 nEnd = nStart + dir * cv.napalmLength;
        const RayHit bStart = physics_.raycast(nStart + Vec3{0.0f, 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 8.0f);
        if (bStart.hit) nStart.y = bStart.pos.y;
        const RayHit bEnd = physics_.raycast(nEnd + Vec3{0.0f, 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 8.0f);
        if (bEnd.hit) nEnd.y = bEnd.pos.y;
        s_.vex.napalmActive = true;
        s_.vex.napalmStart = nStart;
        s_.vex.napalmEnd = nEnd;
        s_.vex.napalmRem = cv.napalmDuration;
        if (coopActive_ && tOffense > 0.0f && splitSlot >= 0) {
            vexInternal_.lastAbilityTarget = splitSlot;
        }
        vexInternal_.napalmCd = cv.napalmCooldown * cdFactor;
        vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        return;
    }

    if (s_.vex.phase >= 2 && vexInternal_.blackoutCd <= 0.0f) {
        s_.waves.bossBlackoutRemaining = std::max(s_.waves.bossBlackoutRemaining, cv.blackoutDuration);
        vexInternal_.blackoutCd = cv.blackoutCooldown * cdFactor;
        vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        const Vec3 pos = g.figure.pos; // copy before vector reallocation in callVexReinforcements
        emit(EventKind::VexBlackoutHack, pos, 1.0f);
        if (coopActive_) events_.back().player = -1;
        const int extra = bw.coopReinforcePerPlayer * (std::max(vexInternal_.coopPlayers, 1) - 1);
        callVexReinforcements(pos, 2 + extra, false, 2);
        return;
    }

    if (s_.vex.phase >= 2 && !s_.vex.shieldActive && vexInternal_.overloadCd <= 0.0f &&
        (s_.vex.moduleMask & 0x06u) != 0u && s_.vex.shieldMax > 0.0f) {
        s_.vex.shieldActive = true;
        s_.vex.shield = s_.vex.shieldMax;
        vexInternal_.overloadCd = cv.overloadCooldown * cdFactor;
        vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        const float overloadDmg =
            (tOffense > 0.0f) ? (cv.overloadShockDamage * coopDmgFactor) : cv.overloadShockDamage;
        applyVexShockwave(g.figure.pos, cv.overloadRadius, overloadDmg, 1.6f, false);
        emit(EventKind::VexShieldOverload, g.figure.pos, 1.0f);
        if (coopActive_) events_.back().player = -1;
        return;
    }

    if (s_.vex.phase >= 2 && (s_.vex.moduleMask & 0x01u) != 0u && vexInternal_.rocketCd <= 0.0f &&
        !s_.vex.rocketLaserActive && !s_.vex.warnLaserActive && dist <= cv.laserRange) {
        const Vec3 dir = length(horizontal(targetPos - g.figure.pos)) > 0.1f
                             ? normalized(horizontal(targetPos - g.figure.pos))
                             : Vec3{std::sin(g.figure.yaw), 0.0f, std::cos(g.figure.yaw)};
        const Vec3 side{-dir.z, 0.0f, dir.x};
        const std::array<float, 3> offsets = {0.0f, -2.5f, 2.5f};
        std::array<Vec3, 3> rawTargets{};
        for (std::size_t r = 0; r < 3; ++r) rawTargets[r] = targetPos + side * offsets[r];
        // Co-op: center rocket stays on primary target, the other two target up to 2 additional
        // players in range (nearest first). If teammates are absent, fan stays +-2.5m around primary.
        if (coopActive_) {
            int mainSlot = intern.targetPlayer;
            if (mainSlot < 0 || mainSlot >= MAX_COOP_PLAYERS || !isPlayerTargetable(mainSlot)) {
                mainSlot = -1;
                for (int p = 0; p < MAX_COOP_PLAYERS && mainSlot < 0; ++p) {
                    if (isPlayerTargetable(p)) mainSlot = p;
                }
            }
            std::array<int, MAX_COOP_PLAYERS> others{};
            std::array<float, MAX_COOP_PLAYERS> otherDist{};
            int nOthers = 0;
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (p == mainSlot || !isPlayerTargetable(p)) continue;
                const float d = length(slots_[static_cast<std::size_t>(p)].player.pos - g.figure.pos);
                if (d > cv.laserRange) continue;
                otherDist[static_cast<std::size_t>(p)] = d;
                others[static_cast<std::size_t>(nOthers++)] = p;
            }
            std::sort(others.begin(), others.begin() + nOthers, [&](int a, int b) {
                const float da = otherDist[static_cast<std::size_t>(a)];
                const float db = otherDist[static_cast<std::size_t>(b)];
                return da < db || (da == db && a < b);
            });
            for (int k = 0; k < nOthers && k < 2; ++k) {
                rawTargets[static_cast<std::size_t>(k + 1)] =
                    slots_[static_cast<std::size_t>(others[static_cast<std::size_t>(k)])].player.pos;
            }
        }
        for (int r = 0; r < 3; ++r) {
            Vec3 tp = rawTargets[static_cast<std::size_t>(r)];
            const RayHit ground = physics_.raycast(tp + Vec3{0.0f, 6.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 12.0f);
            if (ground.hit) tp.y = ground.pos.y + 0.35f;
            s_.vex.rocketTargets[static_cast<std::size_t>(r)] = tp;
        }
        s_.vex.rocketLaserActive = true;
        vexInternal_.rocketChargeRem = (tOffense > 0.0f) ? (cv.rocketCharge * telegraphFactor) : cv.rocketCharge;
        vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        emit(EventKind::VexRocketSalvo, computeVexRocketPod(g.figure).center, 1.0f);
        if (coopActive_) events_.back().player = -1;
        return;
    }

    if (vexInternal_.laserCd <= 0.0f && !s_.vex.warnLaserActive && !s_.vex.rocketLaserActive) {
        int laserSlot = intern.targetPlayer;
        Vec3 laserGoalPos = targetPos;
        bool laserReady = false;
        if (coopActive_ && tOffense > 0.0f && splitSlot >= 0) {
            const float splitDist = length(splitPos - g.figure.pos);
            if (splitDist <= cv.laserRange && lineOfSightClear(enemyEye(idx), splitPos + Vec3{0.0f, 1.35f, 0.0f})) {
                laserSlot = splitSlot;
                laserGoalPos = splitPos;
                laserReady = true;
            }
        }
        if (!laserReady && dist <= cv.laserRange &&
            lineOfSightClear(enemyEye(idx), targetPos + Vec3{0.0f, 1.35f, 0.0f})) {
            laserSlot = intern.targetPlayer;
            laserGoalPos = targetPos;
            laserReady = true;
        }
        if (laserReady) {
            s_.vex.warnLaserActive = true;
            vexInternal_.laserChargeRem = (tOffense > 0.0f) ? (cv.laserCharge * telegraphFactor) : cv.laserCharge;
            vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
            if (coopActive_ && tOffense > 0.0f && laserSlot >= 0) {
                vexInternal_.lastAbilityTarget = laserSlot;
            }
            s_.vex.warnLaserFrom = g.figure.pos + Vec3{0.0f, 1.42f * vexScale, 0.0f};
            s_.vex.warnLaserTo = laserGoalPos + Vec3{0.0f, 1.35f, 0.0f};
            emit(EventKind::VexLaserWarn, s_.vex.warnLaserFrom, 1.0f);
            events_.back().direction = normalized(s_.vex.warnLaserTo - s_.vex.warnLaserFrom);
            if (coopActive_) events_.back().player = -1;
            return;
        }
    }

    if (vexInternal_.mortarCd <= 0.0f && s_.mortarTargets.size() < VEX_MAX_MORTAR_TARGETS) {
        std::array<int, MAX_COOP_PLAYERS> living{};
        int nLiv = 0;
        if (coopActive_) {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (isPlayerTargetable(p)) living[static_cast<std::size_t>(nLiv++)] = p;
            }
        }
        // Co-op: at least one circle per living player, but never more than VEX_MAX_CIRCLES_PER_SALVO
        // (snapshot budget < 1,350 B). With more players, the starting player rotates from salvo to salvo.
        const int baseCircles =
            std::clamp(cv.mortarCount + (s_.vex.phase >= 3 ? 1 : 0), 1, VEX_MAX_CIRCLES_PER_SALVO);
        const int circleCount = std::clamp(std::max(baseCircles, nLiv), 1, VEX_MAX_CIRCLES_PER_SALVO);
        const int startPlayer = nLiv > 0 ? vexInternal_.mortarOffset % nLiv : 0;
        const float mortarWarn = (tOffense > 0.0f) ? (cv.mortarWarning * telegraphFactor) : cv.mortarWarning;
        Vec3 firstPos = targetPos;
        bool placed = false;
        for (int m = 0; m < circleCount && s_.mortarTargets.size() < VEX_MAX_MORTAR_TARGETS; ++m) {
            Vec3 focus = targetPos;
            bool direct = (m == 0);
            if (nLiv > 0) {
                const int slot = living[static_cast<std::size_t>((startPlayer + m) % nLiv)];
                focus = slots_[static_cast<std::size_t>(slot)].player.pos;
                direct = m < nLiv; // first circle per player lands right on them
            }
            const float ang = rng_.range(0.0f, 2.0f * PI);
            const float rad = direct ? rng_.range(0.0f, 1.2f) : rng_.range(1.5f, 4.2f);
            Vec3 point{focus.x + std::cos(ang) * rad, focus.y, focus.z + std::sin(ang) * rad};
            const RayHit ground = physics_.raycast(point + Vec3{0.0f, 32.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 64.0f);
            if (ground.hit) point.y = ground.pos.y;
            MortarTarget mt;
            mt.pos = point;
            mt.remaining = mortarWarn + static_cast<float>(m) * 0.2f;
            mt.duration = mt.remaining;
            mt.radius = cv.mortarRadius;
            mt.owner = -1;
            s_.mortarTargets.push_back(mt);
            if (!placed) {
                firstPos = point;
                placed = true;
            }
        }
        if (placed) {
            emit(EventKind::MortarIncoming, firstPos, 1.0f);
            if (coopActive_) events_.back().player = -1;
        }
        // 2520 = lcm(1..10): modulo stays even for every player count up to 10.
        vexInternal_.mortarOffset = (vexInternal_.mortarOffset + circleCount) % 2520;
        vexInternal_.mortarCd = cv.mortarCooldown * cdFactor;
        vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        return;
    }

    if (vexInternal_.flareCd <= 0.0f) {
        Vec3 flare = g.figure.pos;
        if (nav_.ready()) {
            if (const auto p = nav_.randomPoint(g.figure.pos, 5.0f, rng_)) flare = *p;
        }
        s_.vex.flareActive = true;
        s_.vex.flarePos = flare;
        vexInternal_.flareRem = 3.0f;
        vexInternal_.flareCd = cv.flareCooldown * cdFactor;
        vexInternal_.attackWait = vexGlobalPause(s_.vex.phase, tOffense, bw.coopGlobalPauseMaxReduction);
        emit(EventKind::VexFlare, flare, 1.0f);
        if (coopActive_) events_.back().player = -1;

        const int squadSize =
            bw.reinforcePerSquad + bw.coopReinforcePerPlayer * (std::max(vexInternal_.coopPlayers, 1) - 1);
        const bool callGuard = coopActive_ && vexInternal_.coopPlayers >= 2 &&
                               livingVexBodyguards() < vexBodyguardCap(vexInternal_.coopPlayers);
        callVexReinforcements(flare, squadSize, callGuard, s_.vex.phase);
    }
}

void Game::thinkVex(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const CommanderVexValues& cv = values_->commanderVex;
    const bool isActiveVex = s_.vex.active && s_.vex.soldierIndex == static_cast<int>(index);
    Navigation& vNav = navForSoldier(index);

    if (isActiveVex && (s_.vex.landingActive || s_.vex.jumpActive)) {
        if (intern.agent >= 0) vNav.stopAgent(intern.agent);
        intern.aiTimer = 0.1f;
        return;
    }

    if (enemiesStandStill_) {
        if (intern.agent >= 0) vNav.stopAgent(intern.agent);
        intern.aiTimer = 0.25f;
        return;
    }

    if (isActiveVex && coopActive_) {
        const int newTarget = chooseVexTargetPlayer(index);
        if (newTarget >= 0 && newTarget != intern.targetPlayer) {
            intern.targetPlayer = newTarget;
            intern.lastPos = slots_[static_cast<std::size_t>(newTarget)].player.pos;
        }
    }
    const Vec3 targetPos = isActiveVex ? vexTargetPosFor(index) : s_.player.pos;
    const float dist = horizontalDistance(g.figure.pos, targetPos);
    const float desiredDist = s_.vex.phase >= 3 ? cv.combatDistance * 0.7f : cv.combatDistance;
    if (dist > desiredDist || !intern.sees) {
        setMoveTarget(index, targetPos, s_.vex.phase >= 2);
    } else {
        vNav.stopAgent(intern.agent);
    }
    intern.aiTimer = 0.3f;
}

void Game::moveVex(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const CommanderVexValues& cv = values_->commanderVex;
    Figure& f = g.figure;
    const bool isActiveVex = s_.vex.active && s_.vex.soldierIndex == static_cast<int>(index);

    if (isActiveVex && (s_.vex.landingActive || s_.vex.jumpActive)) {
        f.aim = approach(f.aim, 0.0f, 4.0f * DT);
        return;
    }

    if (enemyBlinded(index) || intern.staggerTimer > 0.0f) {
        f.aim = approach(f.aim, 0.0f, 4.0f * DT);
        if (intern.agent >= 0) navForSoldier(index).stopAgent(intern.agent);
        return;
    }

    f.aim = approach(f.aim, 1.0f, 5.0f * DT);
    const Vec3 targetPos = intern.sees ? s_.player.pos : intern.lastPos;
    const float tOffense = isActiveVex ? vexCoopOffenseFactor() : 0.0f;
    const BossWaveValues& bw = values_->bossWave;
    const float turnSpeed =
        (tOffense > 0.0f) ? (cv.turnSpeed * (1.0f + bw.coopTurnSpeedMaxBonus * tOffense)) : cv.turnSpeed;
    turnEnemyToward(index, targetPos, turnSpeed);

    if (isActiveVex && s_.vex.warnLaserActive) return;
    if (!intern.sees || s_.player.dead || s_.player.downed || s_.player.bledOut) return;

    const float pauseFactor = (isActiveVex && s_.vex.phase >= 3) ? cv.overdriveCooldownFactor : 1.0f;
    const float coopPauseFactor =
        (tOffense > 0.0f) ? std::max(1.0f - bw.coopGunPauseMaxReduction * tOffense, 0.25f) : 1.0f;
    const float fireRate =
        (tOffense > 0.0f) ? (cv.fireRate * (1.0f + bw.coopGunFireRateMaxBonus * tOffense)) : cv.fireRate;
    const int burstCount =
        (tOffense > 0.0f)
            ? (cv.burstCount + static_cast<int>(std::lround(static_cast<float>(bw.coopGunBurstExtraMax) * tOffense)))
            : cv.burstCount;
    const float burstPause =
        (tOffense > 0.0f) ? (cv.burstPause * pauseFactor * coopPauseFactor) : (cv.burstPause * pauseFactor);

    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
    } else if (intern.pause > 0.0f) {
        intern.pause -= DT;
    } else {
        intern.shotTimer -= DT;
        while (intern.shotTimer <= 0.0f && !s_.player.dead && !s_.player.downed && !s_.player.bledOut &&
               intern.staggerTimer <= 0.0f) {
            enemyShoots(index, std::clamp(intern.shotTimer + DT, 0.0f, DT));
            intern.shotTimer += 60.0f / std::max(fireRate, 10.0f);
            if (++intern.inBurst >= burstCount) {
                intern.inBurst = 0;
                intern.pause = burstPause;
                intern.shotTimer = 0.0f;
                break;
            }
        }
    }
}

} // namespace milly
