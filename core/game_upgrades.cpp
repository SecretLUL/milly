// Post-Wave-10 Overdrive & Chaos Update (v3.0 M4):
// Run-Upgrades (11 upgrades x 3 tiers), 1-of-3 card drafts, Co-op Solo filtering,
// full-bleedout tier loss penalty, and all combat/utility upgrade procs.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace milly {

using namespace game_helpers;

namespace {

struct DepthGuard {
    int& depth;
    explicit DepthGuard(int& d) : depth(d) { ++depth; }
    ~DepthGuard() { --depth; }
};

float tierValue(int tier, float t1, float t2, float t3) {
    if (tier >= 3) return t3;
    if (tier == 2) return t2;
    return tier == 1 ? t1 : 0.0f;
}

} // namespace

int Game::upgradeTier(RunUpgrade u) const {
    if (!map_.waves || pvpActive_) return 0;
    const std::size_t idx = static_cast<std::size_t>(u);
    if (idx >= static_cast<std::size_t>(RUN_UPGRADE_COUNT)) return 0;
    return std::clamp<int>(s_.player.overdrive.upgradeTiers[idx], 0, RUN_UPGRADE_MAX_TIER);
}

bool Game::shouldOfferUpgradeAfterWave(int wave) const {
    const OverdriveValues& od = values_->overdrive;
    if (wave < od.fromWave) return false;
    if (isBossWave(wave)) return true;
    if (!s_.overdrive.active) return false;
    const int every = std::max(od.upgradeEveryWaves, 1);
    return (wave - od.fromWave) % every == 0;
}

bool Game::offerRunUpgradeDraftForActivePlayer(int playerSlot) {
    if (!map_.waves || pvpActive_) return false;
    const bool soloRules = isOverdriveSoloRules();
    std::vector<std::uint8_t> pool;
    pool.reserve(RUN_UPGRADE_COUNT);
    for (int i = 0; i < RUN_UPGRADE_COUNT; ++i) {
        const auto u = static_cast<RunUpgrade>(i);
        if (soloRules && isCoopOnlyUpgrade(u)) continue;
        if (s_.player.overdrive.upgradeTiers[static_cast<std::size_t>(i)] >= RUN_UPGRADE_MAX_TIER) continue;
        pool.push_back(static_cast<std::uint8_t>(i));
    }
    if (pool.empty()) return false;

    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::None) {
        if (p_.upgradePromptsQueued < 8) ++p_.upgradePromptsQueued;
        return true;
    }

    for (std::size_t i = pool.size(); i > 1; --i) {
        std::swap(pool[i - 1], pool[rng_.nextInt(static_cast<std::uint32_t>(i))]);
    }

    op.promptKind = OverdrivePromptKind::UpgradeCards;
    op.promptRemaining = std::max(values_->overdrive.upgradePickDuration, 1.0f);
    op.promptOptions = {0xFFu, 0xFFu, 0xFFu};
    const std::size_t nCards = std::min<std::size_t>(pool.size(), 3);
    for (std::size_t k = 0; k < nCards; ++k) {
        op.promptOptions[k] = pool[k];
    }

    emit(EventKind::UpgradeDraftStart, s_.player.pos, op.promptRemaining);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    return true;
}

void Game::offerRunUpgradeDraftToAll() {
    if (!map_.waves || pvpActive_) return;
    s_.overdrive.active = true;
    if (!coopActive_) {
        offerRunUpgradeDraftForActivePlayer(0);
        return;
    }
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
        const PlayerContextScope ctx(*this, p);
        offerRunUpgradeDraftForActivePlayer(p);
    }
    refreshOverdriveTeammateVisuals();
}

bool Game::anyPlayerHasUpgradePrompt() const {
    if (!coopActive_) {
        return s_.player.overdrive.promptKind != OverdrivePromptKind::None ||
               p_.upgradePromptsQueued > 0 || p_.dictatorPromptQueued;
    }
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        const OverdrivePlayerState& op = (p == activePlayer_) ? s_.player.overdrive : sl.player.overdrive;
        const PlayerInternal& pi = (p == activePlayer_) ? p_ : sl.internal;
        if (op.promptKind != OverdrivePromptKind::None || pi.upgradePromptsQueued > 0 || pi.dictatorPromptQueued) {
            return true;
        }
    }
    return false;
}

void Game::applyRunUpgradeChoice(int playerSlot, int optionIdx) {
    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::UpgradeCards) return;
    if (optionIdx < 0 || optionIdx >= 3) return;
    const std::uint8_t rawOpt = op.promptOptions[static_cast<std::size_t>(optionIdx)];
    if (rawOpt >= static_cast<std::uint8_t>(RUN_UPGRADE_COUNT)) return;

    std::uint8_t& tier = op.upgradeTiers[static_cast<std::size_t>(rawOpt)];
    if (tier < RUN_UPGRADE_MAX_TIER) {
        ++tier;
    }
    op.promptKind = OverdrivePromptKind::None;
    op.promptOptions = {0, 0, 0};
    op.promptRemaining = 0.0f;

    emit(EventKind::UpgradePicked, s_.player.pos, 1.0f);
    events_.back().value = static_cast<int>(rawOpt) | (static_cast<int>(tier) << 8);
    events_.back().player = static_cast<std::int8_t>(playerSlot);

    updatePlayerBuffs();
    refreshOverdriveTeammateVisuals();

    while (p_.upgradePromptsQueued > 0) {
        --p_.upgradePromptsQueued;
        if (offerRunUpgradeDraftForActivePlayer(playerSlot)) return;
    }
    if (p_.dictatorPromptQueued) {
        offerDictatorPromptForActivePlayer(playerSlot);
        return;
    }

    if (s_.waves.phase == WavePhase::Break && !s_.overdrive.evacVoteActive && !anyPlayerHasUpgradePrompt() &&
        s_.waves.remaining > 4.5f) {
        s_.waves.remaining = 3.5f;
    }
}

void Game::tickRunUpgradePrompt(int playerSlot) {
    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::UpgradeCards) return;
    op.promptRemaining = std::max(op.promptRemaining - DT, 0.0f);
    if (op.promptRemaining > 0.0f) return;

    std::array<int, 3> valid{};
    int validCount = 0;
    for (int k = 0; k < 3; ++k) {
        if (op.promptOptions[static_cast<std::size_t>(k)] < static_cast<std::uint8_t>(RUN_UPGRADE_COUNT)) {
            valid[static_cast<std::size_t>(validCount++)] = k;
        }
    }
    if (validCount == 0) {
        op.promptKind = OverdrivePromptKind::None;
        op.promptOptions = {0, 0, 0};
        return;
    }
    const int pick = valid[rng_.nextInt(static_cast<std::uint32_t>(validCount))];
    applyRunUpgradeChoice(playerSlot, pick);
}

void Game::penalizeBleedoutUpgradeLoss(int playerSlot) {
    if (!map_.waves || pvpActive_) return;
    OverdrivePlayerState& op = s_.player.overdrive;
    std::vector<std::uint8_t> owned;
    owned.reserve(RUN_UPGRADE_COUNT);
    for (int i = 0; i < RUN_UPGRADE_COUNT; ++i) {
        if (op.upgradeTiers[static_cast<std::size_t>(i)] > 0) {
            owned.push_back(static_cast<std::uint8_t>(i));
        }
    }
    if (owned.empty()) return;

    const std::uint8_t chosen = owned[rng_.nextInt(static_cast<std::uint32_t>(owned.size()))];
    std::uint8_t& tier = op.upgradeTiers[static_cast<std::size_t>(chosen)];
    if (tier > 0) --tier;

    emit(EventKind::UpgradeLost, s_.player.pos, 1.0f);
    events_.back().value = static_cast<int>(chosen) | (static_cast<int>(tier) << 8);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    updatePlayerBuffs();
    refreshOverdriveTeammateVisuals();
}

void Game::flushEndlessRushRefill() {
    if (!p_.endlessRushRefillPending) return;
    p_.endlessRushRefillPending = false;
    if (s_.player.dead || s_.player.downed || s_.player.bledOut || s_.player.ksJuggernaut.suitActive ||
        s_.player.knifeEquipped || weapon_.magazine <= 0) {
        return;
    }

    s_.weapon.ammo = std::max(s_.weapon.ammo, weapon_.magazine);
    if (weapon_.akimbo) s_.weapon.ammoLeft = std::max(s_.weapon.ammoLeft, weapon_.magazine);
    if (s_.weapon.reloading && !p_.reloadUnderbarrel && !p_.fieldExtra.smLoadingSpecial) {
        s_.weapon.reloading = false;
        s_.weapon.reloadRatio = 0.0f;
        s_.weapon.reloadTime = 0.0f;
        s_.weapon.chamberRatio = 0.0f;
        s_.weapon.akimboReloadMask = 0;
        p_.reloadRem = 0.0f;
        p_.reloadUnderbarrel = false;
        emit(EventKind::ReloadEnd, eye());
    }
    syncWeaponState();
}

void Game::triggerChainLightning(std::size_t sourceId, Vec3 hitPos, int tier) {
    if (tier <= 0 || chainLightningDepth_ > 0 || p_.chainLightningArcsTick >= 8) return;
    const DepthGuard guard(chainLightningDepth_);
    const OverdriveValues& od = values_->overdrive;
    const int maxJumps = std::clamp(tier + 1, 2, 4); // T1: 2, T2: 3, T3: 4
    const float radius = std::max(od.chainLightningRadius, 1.5f);
    const float dmg = tierValue(tier, od.chainLightningDmgT1, od.chainLightningDmgT2, od.chainLightningDmgT3);
    if (dmg <= 0.0f) return;

    std::array<std::size_t, 5> visited{};
    int visitedCount = 0;
    visited[static_cast<std::size_t>(visitedCount++)] = sourceId;
    Vec3 curPos = hitPos;

    const DamageSource prevSource = source_;
    const bool prevDirect = explosionDirect_;
    source_ = {KillSource::Other, -1};
    explosionDirect_ = false;

    for (int hop = 0; hop < maxJumps && p_.chainLightningArcsTick < 8; ++hop) {
        int bestIdx = -1;
        float bestDist = radius + 1.0e-4f;
        Vec3 bestCenter{};
        for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
            const SoldierState& g = s_.soldiers[i];
            if (!g.alive || g.dummy) continue;
            bool seen = false;
            for (int v = 0; v < visitedCount; ++v) {
                if (visited[static_cast<std::size_t>(v)] == i) {
                    seen = true;
                    break;
                }
            }
            if (seen) continue;
            const Vec3 center = g.figure.pos + Vec3{0.0f, 1.05f * g.figure.scale, 0.0f};
            const float d = length(center - curPos);
            if (d <= radius && d < bestDist - 1.0e-4f) {
                bestDist = d;
                bestIdx = static_cast<int>(i);
                bestCenter = center;
            }
        }
        if (bestIdx < 0) break;

        emit(EventKind::ChainLightningArc, curPos, static_cast<float>(tier));
        events_.back().direction = bestCenter;
        events_.back().value = hop;
        ++p_.chainLightningArcsTick;

        const Vec3 arcDir = length(bestCenter - curPos) > 1.0e-4f ? normalized(bestCenter - curPos) : Vec3{0.0f, 1.0f, 0.0f};
        damageSoldier(static_cast<std::size_t>(bestIdx), dmg, static_cast<int>(BodyPartKind::Chest), bestCenter,
                      arcDir * 14.0f, HitKind::Explosion, false);

        curPos = bestCenter;
        if (visitedCount < static_cast<int>(visited.size())) {
            visited[static_cast<std::size_t>(visitedCount++)] = static_cast<std::size_t>(bestIdx);
        }
    }

    source_ = prevSource;
    explosionDirect_ = prevDirect;
}

void Game::triggerEmergencyNuke(int tier) {
    if (tier <= 0) return;
    const OverdriveValues& od = values_->overdrive;
    const float radius = tierValue(tier, od.emergencyNukeRadiusT1, od.emergencyNukeRadiusT2, od.emergencyNukeRadiusT3);
    const float dmg = tierValue(tier, od.emergencyNukeDmgT1, od.emergencyNukeDmgT2, od.emergencyNukeDmgT3);
    const Vec3 origin = s_.player.pos;

    emit(EventKind::UpgradeShockwave, origin + Vec3{0.0f, 0.45f, 0.0f}, radius);
    events_.back().value = 1; // 1 = Emergency Nuke (gold/orange blast wave)
    sound(origin, values_->perception.hearRangeExplosion * 0.7f, false);

    const DamageSource prevSource = source_;
    const bool prevDirect = explosionDirect_;
    source_ = {KillSource::Other, -1};
    explosionDirect_ = false;

    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        SoldierState& g = s_.soldiers[i];
        SoldierInternal& intern = soldiers_[i];
        if (!g.alive || g.dummy) continue;
        const Vec3 center = g.figure.pos + Vec3{0.0f, 0.95f * g.figure.scale, 0.0f};
        const float d = length(center - (origin + Vec3{0.0f, 0.9f, 0.0f}));
        if (d > radius) continue;

        const Vec3 flat = horizontal(g.figure.pos - origin);
        const Vec3 pushDir = length(flat) > 1.0e-3f ? normalized(flat) : Vec3{0.0f, 0.0f, 1.0f};
        if (g.type != EnemyType::CommanderVex) {
            intern.staggerTimer = std::max(intern.staggerTimer, 1.35f);
            g.staggered = true;
            g.figure.flinch = 1.0f;
            if (map_.waves && intern.agent >= 0) {
                Navigation& nav = navForSoldier(i);
                nav.stopAgent(intern.agent);
                const float pushStep = std::clamp((1.0f - d / std::max(radius, 0.5f)) * 2.2f, 0.5f, 2.2f);
                const Vec3 pushed = g.figure.pos + pushDir * pushStep;
                if (const auto snapped = nav.nearestPoint(pushed, 1.2f, false, g.type == EnemyType::Sniper)) {
                    if (nav.isLineClear(g.figure.pos, *snapped)) {
                        nav.teleportAgent(intern.agent, *snapped);
                        g.figure.pos = *snapped;
                    }
                }
            }
        }
        const float frac = std::max(0.35f, 1.0f - d / std::max(radius, 0.5f));
        damageSoldier(i, dmg * frac, static_cast<int>(BodyPartKind::Chest), center, pushDir * 48.0f,
                      HitKind::Explosion, false);
    }

    source_ = prevSource;
    explosionDirect_ = prevDirect;
}

void Game::triggerKamikazeReload(int tier) {
    if (tier <= 0) return;
    const OverdriveValues& od = values_->overdrive;
    const HandGrenadeValues& hg = values_->handGrenade;
    const PlayerState& p = s_.player;

    const float pitch = std::clamp(p.pitch + p.recoilPitch + degToRad(hg.throwLift * 0.85f), -1.4f, 1.4f);
    const Vec3 dir = lookDirection(p.yaw + p.recoilYaw, pitch);
    const Vec3 right{-std::cos(p.yaw), 0.0f, std::sin(p.yaw)};

    Grenade g;
    g.pos = eye() + dir * 0.35f + right * 0.10f;
    const RayHit wall = physics_.raycast(eye(), normalized(g.pos - eye()), length(g.pos - eye()) + 0.1f);
    if (wall.hit) g.pos = eye();
    g.vel = dir * (hg.throwSpeed * 1.15f) + horizontal(p.vel);
    g.kind = GRENADE_FRAG;
    g.fuse = (tier >= 3) ? std::max(hg.fuse * 0.65f, 0.6f) : hg.fuse;
    g.owner = static_cast<std::int8_t>(activePlayer_);
    g.damage = tierValue(tier, od.kamikazeDmgT1, od.kamikazeDmgT2, od.kamikazeDmgT3);
    g.radius = values_->frag.radius * (tier == 1 ? 1.0f : (tier == 2 ? 1.15f : 1.30f));
    g.selfDamageFactor = values_->frag.selfDamageFactor * 0.35f;
    g.bonusCluster = (tier >= 3) ? 2 : 0;
    s_.grenades.push_back(g);

    emit(EventKind::GrenadeThrow, eye());
    emit(EventKind::UpgradeProc, eye());
    events_.back().value = static_cast<int>(RunUpgrade::KamikazeReload);
}

void Game::spawnClusterMiniGrenades(const Grenade& parent, int count) {
    const int n = std::clamp(count, 1, 8);
    const float baseDmg = std::max(values_->frag.damage * 0.55f, 35.0f);
    const float baseRad = std::max(values_->frag.radius * 0.65f, 2.0f);
    const float selfDmg = values_->frag.selfDamageFactor * 0.25f;

    for (int i = 0; i < n; ++i) {
        const float ang = (2.0f * PI * static_cast<float>(i)) / static_cast<float>(n) + rng_.range(-0.22f, 0.22f);
        const float horizSpd = rng_.range(4.2f, 6.8f);
        const float vertSpd = rng_.range(4.2f, 6.2f);
        Grenade child;
        child.pos = parent.pos + Vec3{std::cos(ang) * 0.16f, 0.28f, std::sin(ang) * 0.16f};
        child.vel = Vec3{std::cos(ang) * horizSpd, vertSpd, std::sin(ang) * horizSpd};
        child.kind = GRENADE_FRAG;
        child.fuse = rng_.range(0.55f, 0.85f);
        child.owner = parent.owner;
        child.damage = baseDmg;
        child.radius = baseRad;
        child.selfDamageFactor = selfDmg;
        child.isClusterChild = true;
        s_.grenades.push_back(child);
    }
}

void Game::triggerFocusFireExplosion(Vec3 pos, int tier) {
    if (tier <= 0 || focusFireDepth_ > 0) return;
    const DepthGuard guard(focusFireDepth_);
    const float radius = 4.5f + 0.5f * static_cast<float>(std::clamp(tier, 1, RUN_UPGRADE_MAX_TIER));
    const float dmg = std::max(values_->overdrive.focusFireBlastDmg, 20.0f);

    emit(EventKind::FocusFireBlast, pos, radius);
    const std::size_t evStart = events_.size();
    const DamageSource prevSource = source_;
    const bool prevDirect = explosionDirect_;
    source_ = {KillSource::Other, -1};
    explosionDirect_ = false;
    explode(pos + Vec3{0.0f, 0.1f, 0.0f}, radius, dmg, 0.0f, false);
    source_ = prevSource;
    explosionDirect_ = prevDirect;
    for (std::size_t k = evStart; k < events_.size(); ++k) {
        if (events_[k].kind == EventKind::Explosion) {
            events_[k].value = EXPLOSION_FOCUS_FIRE;
            break;
        }
    }
}

void Game::triggerMedicNova(int helperSlot, int victimSlot, Vec3 pos, int tier) {
    if (tier <= 0 || !coopActive_) return;
    const OverdriveValues& od = values_->overdrive;
    const float radius = tierValue(tier, od.medicNovaRadiusT1, od.medicNovaRadiusT2, od.medicNovaRadiusT3);
    const float dmg = tierValue(tier, od.medicNovaDmgT1, od.medicNovaDmgT2, od.medicNovaDmgT3);

    {
        const PlayerContextScope ctx(*this, helperSlot);
        emit(EventKind::UpgradeShockwave, pos + Vec3{0.0f, 0.45f, 0.0f}, radius);
        events_.back().value = 2; // 2 = Medic Nova (emerald/cyan protective wave)
        sound(pos, values_->perception.hearRangeExplosion * 0.65f, false);

        const DamageSource prevSource = source_;
        const bool prevDirect = explosionDirect_;
        source_ = {KillSource::Other, -1};
        explosionDirect_ = false;

        for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
            SoldierState& g = s_.soldiers[i];
            SoldierInternal& intern = soldiers_[i];
            if (!g.alive || g.dummy) continue;
            const Vec3 center = g.figure.pos + Vec3{0.0f, 0.95f * g.figure.scale, 0.0f};
            const float d = length(center - (pos + Vec3{0.0f, 0.9f, 0.0f}));
            if (d > radius) continue;

            const Vec3 flat = horizontal(g.figure.pos - pos);
            const Vec3 pushDir = length(flat) > 1.0e-3f ? normalized(flat) : Vec3{0.0f, 0.0f, 1.0f};
            if (g.type != EnemyType::CommanderVex) {
                intern.staggerTimer = std::max(intern.staggerTimer, 1.35f);
                g.staggered = true;
                g.figure.flinch = 1.0f;
                if (map_.waves && intern.agent >= 0) {
                    navForSoldier(i).stopAgent(intern.agent);
                }
            }
            const float frac = std::max(0.35f, 1.0f - d / std::max(radius, 0.5f));
            damageSoldier(i, dmg * frac, static_cast<int>(BodyPartKind::Chest), center, pushDir * 42.0f,
                          HitKind::Explosion, false);
        }

        source_ = prevSource;
        explosionDirect_ = prevDirect;
    }

    auto applyBurst = [&](int slot) {
        if (slot < 0 || slot >= MAX_COOP_PLAYERS) return;
        PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
        if (!sl.occupied || sl.player.dead || sl.player.bledOut) return;
        PlayerState& ps = (slot == activePlayer_) ? s_.player : sl.player;
        ps.reviveShieldRemaining =
            std::max(ps.reviveShieldRemaining, values_->coop.reviveShieldDuration + 2.0f * static_cast<float>(tier));
        const float share = 0.25f * static_cast<float>(tier);
        ps.health = std::min(ps.healthMax, ps.health + ps.healthMax * share);
        if (ps.armorMax > 0.0f) {
            ps.armor = std::min(ps.armorMax, ps.armor + ps.armorMax * share);
        }
        sl.player = ps;
    };
    applyBurst(helperSlot);
    if (victimSlot != helperSlot) applyBurst(victimSlot);
}

int Game::focusFireTierForEnemy(std::size_t id) const {
    if (!coopActive_ || !map_.waves || pvpActive_) return 0;
    if (id >= soldiers_.size()) return 0;
    const std::uint16_t mask = soldiers_[id].damagedByMask;
    if (std::popcount(mask) < 2) return 0;

    int bestTier = 0;
    const std::size_t ffIdx = static_cast<std::size_t>(RunUpgrade::FocusFire);
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if ((mask & static_cast<std::uint16_t>(1u << p)) == 0u) continue;
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        const OverdrivePlayerState& op = (p == activePlayer_) ? s_.player.overdrive : sl.player.overdrive;
        bestTier = std::max<int>(bestTier, std::clamp<int>(op.upgradeTiers[ffIdx], 0, RUN_UPGRADE_MAX_TIER));
    }
    return bestTier;
}

bool Game::anyTeammateDowned(int excludeSlot) const {
    if (!coopActive_) return false;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (p == excludeSlot) continue;
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        const PlayerState& ps = (p == activePlayer_) ? s_.player : sl.player;
        if (ps.downed && !ps.bledOut && !ps.dead) return true;
    }
    return false;
}

} // namespace milly
