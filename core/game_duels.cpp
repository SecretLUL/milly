// Post-Wave-10 Overdrive & Chaos Update (v3.0 M6):
// 30-second Team Duels / Solo Target Challenges, deterministic tiebreakers, Loser Roast,
// and all 7 high-impact rewards (Extra Upgrade, The Crown, Free Self-Revive, Commander VEX Mode,
// Tactical Nuke, Dictator Choice, and Kill Tax).
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace milly {

using namespace game_helpers;

namespace {

template <typename SlotArray>
int firstValidCoopSlot(const SlotArray& slots, int preferred) {
    if (preferred >= 0 && preferred < MAX_COOP_PLAYERS && slots[static_cast<std::size_t>(preferred)].occupied) {
        return preferred;
    }
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (slots[static_cast<std::size_t>(p)].occupied) return p;
    }
    return 0;
}

} // namespace

void Game::startDuel(DuelKind forcedKind, DuelReward forcedReward) {
    if (!map_.waves || pvpActive_) return;
    const OverdriveValues& od = values_->overdrive;

    DuelKind kind = forcedKind;
    if (kind == DuelKind::None) {
        std::vector<DuelKind> pool;
        pool.reserve(DUEL_KIND_COUNT);
        for (int i = 1; i <= DUEL_KIND_COUNT; ++i) {
            const auto k = static_cast<DuelKind>(i);
            if (k != lastDuelKind_) pool.push_back(k);
        }
        kind = pool.empty() ? DuelKind::Headhunter : pool[rng_.nextInt(static_cast<std::uint32_t>(pool.size()))];
    }

    const bool soloRules = isOverdriveSoloRules();
    DuelReward reward = forcedReward;
    if (reward == DuelReward::None || (soloRules && isCoopOnlyDuelReward(reward))) {
        std::vector<DuelReward> pool;
        pool.reserve(DUEL_REWARD_COUNT);
        for (int i = 1; i <= DUEL_REWARD_COUNT; ++i) {
            const auto r = static_cast<DuelReward>(i);
            if (soloRules && isCoopOnlyDuelReward(r)) continue;
            if (r != lastDuelReward_) pool.push_back(r);
        }
        reward = pool.empty() ? DuelReward::TacticalNuke
                              : pool[rng_.nextInt(static_cast<std::uint32_t>(pool.size()))];
    }

    lastDuelKind_ = kind;
    lastDuelReward_ = reward;

    OverdriveWorldState& ow = s_.overdrive;
    ow.duelActive = true;
    ow.duelKind = kind;
    ow.duelReward = reward;
    ow.duelRemaining = std::max(od.duelDuration, 5.0f);
    duelScores_.fill(0);
    duelScoreTick_.fill(0);
    duelLastLeader_ = -1;
    duelLastFinalSec_ = 6;

    if (soloRules) {
        int tgt = 5;
        switch (kind) {
        case DuelKind::MeleePsycho: tgt = std::max(od.soloTargetMelee, 1); break;
        case DuelKind::Headhunter: tgt = std::max(od.soloTargetHeadshot, 1); break;
        case DuelKind::Demolitionist: tgt = std::max(od.soloTargetExplosive, 1); break;
        case DuelKind::ParkourKiller: tgt = std::max(od.soloTargetParkour, 1); break;
        case DuelKind::Untouchable: tgt = std::max(od.soloTargetUntouchable, 1); break;
        case DuelKind::None: break;
        }
        ow.duelSoloTarget = static_cast<std::uint16_t>(std::clamp(tgt, 1, 999));
    } else {
        ow.duelSoloTarget = 0;
    }

    refreshDuelTop3(false);

    emit(EventKind::DuelStart, s_.player.pos, ow.duelRemaining);
    events_.back().value = static_cast<int>(kind) | (static_cast<int>(reward) << 8);
    events_.back().player = coopActive_ ? -1 : 0;
}

void Game::refreshDuelTop3(bool emitLeadChange) {
    OverdriveWorldState& ow = s_.overdrive;
    ow.duelTop3 = {DuelLeaderEntry{}, DuelLeaderEntry{}, DuelLeaderEntry{}};
    if (!coopActive_) {
        ow.duelTop3[0] = {0, duelScores_[0]};
        return;
    }

    struct Candidate {
        int slot = 0;
        std::uint16_t score = 0;
        std::uint64_t reachedTick = 0;
    };
    std::vector<Candidate> list;
    list.reserve(MAX_COOP_PLAYERS);
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
        list.push_back({p, duelScores_[static_cast<std::size_t>(p)], duelScoreTick_[static_cast<std::size_t>(p)]});
    }
    std::sort(list.begin(), list.end(), [](const Candidate& a, const Candidate& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.reachedTick != b.reachedTick) return a.reachedTick < b.reachedTick;
        return a.slot < b.slot;
    });
    const std::size_t topN = std::min<std::size_t>(list.size(), 3);
    for (std::size_t i = 0; i < topN; ++i) {
        ow.duelTop3[i] = {static_cast<std::int8_t>(list[i].slot), list[i].score};
    }

    if (emitLeadChange && ow.duelSoloTarget == 0 && topN > 0 && list[0].score > 0 && list[0].slot != duelLastLeader_) {
        duelLastLeader_ = list[0].slot;
        emit(EventKind::DuelLeadChange, slots_[static_cast<std::size_t>(duelLastLeader_)].player.pos, 1.0f);
        events_.back().player = static_cast<std::int8_t>(duelLastLeader_);
        events_.back().value = static_cast<int>(list[0].score);
    }
}

void Game::recordDuelKill(int killerSlot, HitKind hitKind, bool head) {
    OverdriveWorldState& ow = s_.overdrive;
    if (!ow.duelActive || !map_.waves || pvpActive_) return;
    const int safeSlot = coopActive_ ? killerSlot : 0;
    if (safeSlot < 0 || safeSlot >= MAX_COOP_PLAYERS) return;
    if (coopActive_ && !slots_[static_cast<std::size_t>(safeSlot)].occupied) return;

    bool qualifies = false;
    switch (ow.duelKind) {
    case DuelKind::MeleePsycho:
        qualifies = (hitKind == HitKind::Knife || source_.kind == KillSource::Knife);
        break;
    case DuelKind::Headhunter:
        qualifies = head;
        break;
    case DuelKind::Demolitionist:
        qualifies = (hitKind == HitKind::Explosion || source_.kind == KillSource::Grenade ||
                     source_.kind == KillSource::Barrel ||
                     (source_.kind == KillSource::Weapon &&
                      (source_.weapon == static_cast<int>(WeaponClass::GrenadeLauncher) ||
                       source_.weapon == static_cast<int>(WeaponClass::Rpg))));
        break;
    case DuelKind::ParkourKiller: {
        const PlayerState& ps = coopActive_ ? ((safeSlot == activePlayer_) ? s_.player
                                                                           : slots_[static_cast<std::size_t>(safeSlot)].player)
                                            : s_.player;
        const float sinceClimb = coopActive_ ? ((safeSlot == activePlayer_)
                                                    ? p_.sinceClimb
                                                    : slots_[static_cast<std::size_t>(safeSlot)].internal.sinceClimb)
                                             : p_.sinceClimb;
        qualifies = ps.sliding || !ps.onGround || ps.mantling || sinceClimb <= 2.5f;
        break;
    }
    case DuelKind::Untouchable:
        qualifies = true;
        break;
    case DuelKind::None:
        break;
    }
    if (!qualifies) return;

    std::uint16_t& score = duelScores_[static_cast<std::size_t>(safeSlot)];
    if (score < 60000u) ++score;
    duelScoreTick_[static_cast<std::size_t>(safeSlot)] = ++duelSeqCounter_;
    refreshDuelTop3(true);

    if (ow.duelSoloTarget > 0 && score >= ow.duelSoloTarget) {
        finishDuel();
    }
}

void Game::onDuelPlayerDamaged(int playerSlot) {
    OverdriveWorldState& ow = s_.overdrive;
    if (!ow.duelActive || ow.duelKind != DuelKind::Untouchable) return;
    if (playerDamage_.cause == DownedCause::Bloodlust) return;
    const int safeSlot = coopActive_ ? playerSlot : 0;
    if (safeSlot < 0 || safeSlot >= MAX_COOP_PLAYERS) return;
    if (duelScores_[static_cast<std::size_t>(safeSlot)] == 0) return;

    duelScores_[static_cast<std::size_t>(safeSlot)] = 0;
    duelScoreTick_[static_cast<std::size_t>(safeSlot)] = 0;
    refreshDuelTop3(true);
}

void Game::updateDuelWorldTick() {
    OverdriveWorldState& ow = s_.overdrive;
    if (!map_.waves || s_.waves.phase != WavePhase::Combat || ow.evacActive || wavesPaused_) return;

    if (!ow.duelActive) {
        if (duelScheduledForWave_ && !bossAnnouncementActive_ && s_.waves.left > 0) {
            duelScheduleTimer_ -= DT;
            if (duelScheduleTimer_ <= 0.0f) {
                duelScheduledForWave_ = false;
                startDuel();
            }
        }
        return;
    }

    ow.duelRemaining = std::max(ow.duelRemaining - DT, 0.0f);
    const int sec = static_cast<int>(std::ceil(ow.duelRemaining));
    if (sec >= 1 && sec <= 5 && sec < duelLastFinalSec_) {
        duelLastFinalSec_ = sec;
        emit(EventKind::DuelFinalTick, s_.player.pos, 1.0f);
        events_.back().value = 5 - sec;
        if (coopActive_) events_.back().player = -1;
    }

    if (ow.duelRemaining <= 0.0f) {
        finishDuel();
    }
}

void Game::finishDuel() {
    OverdriveWorldState& ow = s_.overdrive;
    if (!ow.duelActive) return;

    refreshDuelTop3(false);
    const bool soloChallenge = (ow.duelSoloTarget > 0);
    int winnerSlot = -1;
    if (soloChallenge) {
        if (ow.duelTop3[0].slot >= 0 && ow.duelTop3[0].score >= ow.duelSoloTarget) {
            winnerSlot = static_cast<int>(ow.duelTop3[0].slot);
        }
    } else if (ow.duelTop3[0].slot >= 0 && ow.duelTop3[0].score > 0) {
        winnerSlot = static_cast<int>(ow.duelTop3[0].slot);
    }

    const DuelReward reward = ow.duelReward;
    ow.duelActive = false;
    ow.duelRemaining = 0.0f;

    emit(EventKind::DuelEnd, s_.player.pos, 1.0f);
    events_.back().value = static_cast<int>(reward) | (winnerSlot >= 0 ? 256 : 0) | (soloChallenge ? 512 : 0);
    events_.back().player = static_cast<std::int8_t>(winnerSlot);

    if (winnerSlot >= 0) {
        {
            const int safeWinner = coopActive_ ? firstValidCoopSlot(slots_, winnerSlot) : 0;
            const PlayerContextScope ctx(*this, safeWinner);
            ++s_.hud.duelWins;
            if (s_.player.overdrive.roundDuelWins < 255) ++s_.player.overdrive.roundDuelWins;
            awardMedal(Medal::DuelChampion);
            ProgressEvent pe;
            pe.kind = ProgressEvent::Kind::DuelWin;
            pe.wave = s_.waves.wave;
            pe.player = static_cast<std::int8_t>(safeWinner);
            progress_.push_back(pe);
        }
        grantDuelReward(winnerSlot, reward);
    }

    if (coopActive_ && winnerSlot >= 0) {
        int roasts = 0;
        int firstRoastIdx = -1;
        for (int p = 0; p < MAX_COOP_PLAYERS && roasts < 3; ++p) {
            const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied || p == winnerSlot) continue;
            if (duelScores_[static_cast<std::size_t>(p)] > 0) continue;

            const int roastIdx = static_cast<int>(rng_.nextInt(6));
            if (firstRoastIdx < 0) firstRoastIdx = roastIdx;
            KillFeedEntry kf;
            kf.source = KillSource::DuelRoast;
            kf.weapon = roastIdx;
            kf.victimName = sl.name;
            for (int dst = 0; dst < MAX_COOP_PLAYERS; ++dst) {
                PlayerSlot& dstSlot = slots_[static_cast<std::size_t>(dst)];
                if (!dstSlot.occupied) continue;
                dstSlot.hud.killFeed.push_back(kf);
                if (dstSlot.hud.killFeed.size() > 5) {
                    dstSlot.hud.killFeed.erase(dstSlot.hud.killFeed.begin());
                }
            }
            ++roasts;
        }
        if (firstRoastIdx >= 0) {
            emit(EventKind::DuelRoast, s_.player.pos, 1.0f);
            events_.back().value = firstRoastIdx;
            events_.back().player = -1;
        }
    }
}

void Game::grantDuelReward(int winnerSlot, DuelReward reward) {
    if (reward == DuelReward::None) return;
    const int safeSlot = coopActive_ ? firstValidCoopSlot(slots_, winnerSlot) : 0;
    {
        const PlayerContextScope ctx(*this, safeSlot);
        OverdrivePlayerState& op = s_.player.overdrive;

        switch (reward) {
        case DuelReward::ExtraUpgrade:
            if (!offerRunUpgradeDraftForActivePlayer(safeSlot)) {
                s_.player.health = s_.player.healthMax;
                if (s_.player.armorMax > 0.0f) s_.player.armor = s_.player.armorMax;
            }
            break;
        case DuelReward::Crown:
            if (op.crownStacks < 31) ++op.crownStacks;
            if (op.crownStacks > op.roundMaxCrownStacks) op.roundMaxCrownStacks = op.crownStacks;
            s_.hud.maxCrownStacks = std::max<int>(s_.hud.maxCrownStacks, op.roundMaxCrownStacks);
            awardMedal(Medal::Crowned);
            updatePlayerBuffs();
            break;
        case DuelReward::FreeSelfRevive:
            op.freeSelfRevive = true;
            break;
        case DuelReward::CommanderVexMode:
            equipOverdriveTempWeapon(OverdriveTempWeapon::VexCannon, std::max(values_->overdrive.vexModeDuration, 5.0f));
            break;
        case DuelReward::TacticalNuke:
            op.tacticalNukeArmed = true;
            break;
        case DuelReward::DictatorChoice:
            if (op.promptKind == OverdrivePromptKind::None) {
                offerDictatorPromptForActivePlayer(safeSlot);
            } else {
                p_.dictatorPromptQueued = true;
            }
            break;
        case DuelReward::KillTax:
            if (!isOverdriveSoloRules()) {
                op.killTaxActive = true;
                p_.killTaxWavesRem = (s_.waves.phase == WavePhase::Combat) ? 2 : 1;
            }
            break;
        case DuelReward::None:
            break;
        }
    }
    refreshOverdriveTeammateVisuals();
}

bool Game::offerDictatorPromptForActivePlayer(int playerSlot) {
    if (!map_.waves || pvpActive_) return false;
    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::None) {
        p_.dictatorPromptQueued = true;
        return true;
    }
    const bool nextBoss = isBossWave(s_.waves.wave + 1);
    std::vector<std::uint8_t> pool;
    pool.reserve(CHAOS_MUTATOR_COUNT);
    for (int i = 1; i <= CHAOS_MUTATOR_COUNT; ++i) {
        const auto m = static_cast<ChaosMutator>(i);
        if (nextBoss && !mutatorAllowedOnBossWave(m)) continue;
        pool.push_back(static_cast<std::uint8_t>(i));
    }
    if (pool.size() < 2) return false;

    for (std::size_t i = pool.size(); i > 1; --i) {
        std::swap(pool[i - 1], pool[rng_.nextInt(static_cast<std::uint32_t>(i))]);
    }

    op.promptKind = OverdrivePromptKind::DictatorMutator;
    op.promptOptions = {pool[0], pool[1], 0};
    op.promptRemaining = std::max(values_->overdrive.upgradePickDuration, 1.0f);
    p_.dictatorPromptQueued = false;

    if (s_.waves.phase == WavePhase::Break) {
        s_.waves.remaining = std::max(s_.waves.remaining, op.promptRemaining);
    }
    emit(EventKind::UpgradeDraftStart, s_.player.pos, op.promptRemaining);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    events_.back().value = static_cast<int>(OverdrivePromptKind::DictatorMutator);
    return true;
}

void Game::applyDictatorChoice(int playerSlot, int optionIdx) {
    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::DictatorMutator) return;
    if (optionIdx < 0 || optionIdx >= 2) return;

    const std::uint8_t raw = op.promptOptions[static_cast<std::size_t>(optionIdx)];
    if (raw == 0 || raw > static_cast<std::uint8_t>(CHAOS_MUTATOR_COUNT)) return;

    dictatorMutatorPending_ = static_cast<ChaosMutator>(raw);
    op.promptKind = OverdrivePromptKind::None;
    op.promptOptions = {0, 0, 0};
    op.promptRemaining = 0.0f;

    emit(EventKind::DictatorChosen, s_.player.pos, 1.0f);
    events_.back().value = static_cast<int>(dictatorMutatorPending_);
    events_.back().player = static_cast<std::int8_t>(playerSlot);

    while (p_.upgradePromptsQueued > 0) {
        --p_.upgradePromptsQueued;
        if (offerRunUpgradeDraftForActivePlayer(playerSlot)) return;
    }

    if (s_.waves.phase == WavePhase::Break && !s_.overdrive.evacVoteActive && !anyPlayerHasUpgradePrompt() &&
        s_.waves.remaining > 4.5f) {
        s_.waves.remaining = 3.5f;
    }
}

void Game::tickDictatorPrompt(int playerSlot) {
    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::DictatorMutator) return;
    op.promptRemaining = std::max(op.promptRemaining - DT, 0.0f);
    if (op.promptRemaining > 0.0f) return;
    applyDictatorChoice(playerSlot, static_cast<int>(rng_.nextInt(2)));
}

void Game::detonateTacticalNuke(int callerSlot) {
    if (!map_.waves || pvpActive_ || !s_.player.overdrive.tacticalNukeArmed) return;
    if (s_.waves.phase != WavePhase::Combat || (livingSoldiers() == 0 && queue_.empty() && miniQueue_.empty())) return;
    const int safeSlot = coopActive_ ? firstValidCoopSlot(slots_, callerSlot) : 0;
    const OverdriveValues& od = values_->overdrive;

    s_.player.overdrive.tacticalNukeArmed = false;

    std::vector<std::size_t> normals;
    normals.reserve(s_.soldiers.size());
    int vexIdx = -1;
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        const SoldierState& g = s_.soldiers[i];
        if (!g.alive || g.dummy) continue;
        if (g.type == EnemyType::CommanderVex) vexIdx = static_cast<int>(i);
        else normals.push_back(i);
    }

    for (std::size_t i = normals.size(); i > 1; --i) {
        std::swap(normals[i - 1], normals[rng_.nextInt(static_cast<std::uint32_t>(i))]);
    }

    const float clearShare = std::clamp(od.nukeWaveClearShare, 0.80f, 1.0f);
    const int killTarget = normals.empty()
                               ? 0
                               : std::clamp(static_cast<int>(std::lround(static_cast<float>(normals.size()) * clearShare)),
                                            1, static_cast<int>(normals.size()));

    const SourceScope srcGuard(source_, {KillSource::Other, -1});
    const bool prevDirect = explosionDirect_;
    explosionDirect_ = false;
    int killed = 0;
    for (int k = 0; k < killTarget; ++k) {
        const std::size_t idx = normals[static_cast<std::size_t>(k)];
        SoldierState& g = s_.soldiers[idx];
        if (!g.alive) continue;
        const Vec3 hitPos = g.figure.pos + Vec3{0.0f, 1.0f * g.figure.scale, 0.0f};
        damageSoldier(idx, g.health + 10000.0f, static_cast<int>(BodyPartKind::Chest), hitPos,
                      Vec3{0.0f, 36.0f, 0.0f}, HitKind::Explosion, false);
        if (!s_.soldiers[idx].alive) ++killed;
    }

    // Thin remaining wave spawn queue proportionally so the wave feels genuinely wiped.
    if (!queue_.empty()) {
        const int removeQueue =
            std::clamp(static_cast<int>(std::floor(static_cast<float>(queue_.size()) * clearShare)),
                       0, static_cast<int>(queue_.size()));
        if (removeQueue > 0) {
            queue_.erase(queue_.end() - removeQueue, queue_.end());
            s_.waves.left = std::max(s_.waves.left - removeQueue, livingSoldiers());
            s_.waves.total = std::max(s_.waves.total - removeQueue, s_.waves.left);
            killed += removeQueue;
        }
    }

    // Also thin active Mini-Invasion spawn queue proportionally.
    if (!miniQueue_.empty()) {
        const int removeMini =
            std::clamp(static_cast<int>(std::floor(static_cast<float>(miniQueue_.size()) * clearShare)),
                       0, static_cast<int>(miniQueue_.size()));
        if (removeMini > 0) {
            miniQueue_.erase(miniQueue_.end() - removeMini, miniQueue_.end());
            s_.waves.left = std::max(s_.waves.left - removeMini, livingSoldiers());
            s_.waves.total = std::max(s_.waves.total - removeMini, s_.waves.left);
            killed += removeMini;
        }
    }

    if (vexIdx >= 0 && s_.soldiers[static_cast<std::size_t>(vexIdx)].alive) {
        SoldierState& vg = s_.soldiers[static_cast<std::size_t>(vexIdx)];
        const Vec3 hitPos = vg.figure.pos + Vec3{0.0f, 1.3f * vg.figure.scale, 0.0f};
        if (s_.vex.shieldActive || s_.vex.shield > 0.0f) {
            s_.vex.shield = 0.0f;
            s_.vex.shieldActive = false;
            emit(EventKind::VexShieldBreak, hitPos, 1.0f);
        }
        struct VexBypassGuard {
            bool& flag;
            bool old;
            explicit VexBypassGuard(bool& f) : flag(f), old(f) { f = true; }
            ~VexBypassGuard() { flag = old; }
        } bypass(vexBypassShield_);
        const float vexShare = std::clamp(od.nukeVexHpShare, 0.35f, 0.45f);
        const float vexDmg = std::max(vg.maxHealth * vexShare, 150.0f);
        damageSoldier(static_cast<std::size_t>(vexIdx), vexDmg, static_cast<int>(BodyPartKind::Chest), hitPos,
                      Vec3{0.0f, 22.0f, 0.0f}, HitKind::Explosion, false);
    }

    explosionDirect_ = prevDirect;

    const Vec3 fwd{std::sin(s_.player.yaw), 0.0f, std::cos(s_.player.yaw)};
    const Vec3 blastCenter = s_.player.pos + fwd * 8.0f + Vec3{0.0f, 0.6f, 0.0f};
    s_.explosions.push_back({blastCenter, 18.0f, 0.0f});
    emit(EventKind::Explosion, blastCenter, 18.0f);
    events_.back().value = EXPLOSION_TACTICAL_NUKE;
    emit(EventKind::TacticalNukeDetonate, blastCenter, 1.0f);
    events_.back().player = static_cast<std::int8_t>(safeSlot);
    events_.back().value = killed;
    refreshOverdriveTeammateVisuals();
}

bool Game::tryOverdriveFreeSelfRevive() {
    PlayerState& p = s_.player;
    if (!p.overdrive.freeSelfRevive || pvpActive_) return false;
    p.overdrive.freeSelfRevive = false;
    p.health = std::max(p.healthMax * 0.75f, 1.0f);
    p.stunRemaining = 0.0f;
    p.fieldExtra.adrenalineShieldRem = std::max(p.fieldExtra.adrenalineShieldRem, 2.5f);
    p.fieldExtra.reviveFraction = 1.0f;

    const float radius = 8.5f;
    const Vec3 origin = p.pos;
    emit(EventKind::UpgradeShockwave, origin + Vec3{0.0f, 0.45f, 0.0f}, radius);
    events_.back().value = 3; // Free Self-Revive wave
    emit(EventKind::AdrenalineStandUp, origin);
    events_.back().value = static_cast<int>(std::lround(p.health));

    const SourceScope srcGuard(source_, {KillSource::Other, -1});
    const bool prevDirect = explosionDirect_;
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
            intern.staggerTimer = std::max(intern.staggerTimer, 1.5f);
            g.staggered = true;
            g.figure.flinch = 1.0f;
            if (map_.waves && intern.agent >= 0) {
                Navigation& nav = navForSoldier(i);
                nav.stopAgent(intern.agent);
                const float pushStep = std::clamp((1.0f - d / radius) * 2.5f, 0.6f, 2.5f);
                const Vec3 pushed = g.figure.pos + pushDir * pushStep;
                if (const auto snapped = nav.nearestPoint(pushed, 1.2f, false, g.type == EnemyType::Sniper)) {
                    if (nav.isLineClear(g.figure.pos, *snapped)) {
                        nav.teleportAgent(intern.agent, *snapped);
                        g.figure.pos = *snapped;
                    }
                }
            }
        }
        damageSoldier(i, 140.0f * std::max(0.4f, 1.0f - d / radius), static_cast<int>(BodyPartKind::Chest),
                      center, pushDir * 42.0f, HitKind::Explosion, false);
    }
    explosionDirect_ = prevDirect;
    refreshOverdriveTeammateVisuals();
    return true;
}

void Game::penalizeBleedoutCrownLoss(int playerSlot) {
    if (!map_.waves || pvpActive_) return;
    if (s_.player.overdrive.crownStacks == 0) return;
    const int lost = static_cast<int>(s_.player.overdrive.crownStacks);
    s_.player.overdrive.crownStacks = 0;
    emit(EventKind::CrownLost, s_.player.pos, 1.0f);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    events_.back().value = lost;
    updatePlayerBuffs();
    refreshOverdriveTeammateVisuals();
}

void Game::applyKillTaxOnTeammateKill(int killerSlot) {
    if (!coopActive_ || !map_.waves || pvpActive_) return;
    if (killerSlot < 0 || killerSlot >= MAX_COOP_PLAYERS) return;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (p == killerSlot) continue;
        PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied || sl.player.dead || sl.player.downed || sl.player.bledOut) continue;
        if (!sl.player.overdrive.killTaxActive) continue;

        sl.player.health = std::min(sl.player.health + sl.player.healthMax * 0.12f, sl.player.healthMax);
        const int slotIdx = std::clamp(sl.activeWeapon, 0, MAX_WEAPON_SLOTS - 1);
        const WeaponValues& wv = sl.weapons[static_cast<std::size_t>(slotIdx)];
        if (!sl.player.knifeEquipped && !sl.player.ksJuggernaut.suitActive && wv.magazine > 0) {
            sl.weaponState.ammo = std::max(sl.weaponState.ammo, wv.magazine);
            if (sl.weaponState.reloading && !sl.internal.reloadUnderbarrel && !sl.internal.fieldExtra.smLoadingSpecial) {
                sl.weaponState.reloading = false;
                sl.weaponState.reloadRatio = 0.0f;
                sl.weaponState.reloadTime = 0.0f;
                sl.weaponState.chamberRatio = 0.0f;
                sl.internal.reloadRem = 0.0f;
                sl.internal.reloadUnderbarrel = false;
            }
            sl.weaponSlots[static_cast<std::size_t>(slotIdx)] = sl.weaponState;
        }
    }
}

bool Game::handleVexCannon(const Input& e) {
    PlayerState& s = s_.player;
    if (s.overdrive.tempWeapon != OverdriveTempWeapon::VexCannon || s.ksJuggernaut.suitActive) {
        return false;
    }

    WeaponState& ws = s_.weapon;
    const WeaponValues& w = weapon_;
    p_.sprinting = false;
    p_.sprintShotBuffer = DT;
    p_.breathWant = false;
    s.holdingBreath = false;
    s.knifeEquipped = false;
    s.adsRatio = approach(s.adsRatio, 0.0f, DT / 0.12f);
    s.sprintRatio = std::max(s.sprintRatio - DT / 0.20f, 0.0f);
    ws.reloading = false;
    ws.reloadRatio = 0.0f;
    ws.pumpRatio = 0.0f;
    ws.bipodDeployed = false;
    ws.bipodRatio = approach(ws.bipodRatio, 0.0f, DT / 0.18f);
    ws.laserOn = false;
    ws.muzzleFlash = std::max(ws.muzzleFlash - DT / 0.06f, 0.0f);
    p_.shotQueued = 0;
    p_.pumpTimer = -1.0f;

    const float factor = std::exp(-std::max(w.recoilRecovery, 4.0f) * DT);
    p_.recoilTargetYaw *= factor;
    p_.recoilTargetPitch *= factor;
    if (s.swayYaw != 0.0f || s.swayPitch != 0.0f) {
        s.recoilYaw -= s.swayYaw;
        s.recoilPitch -= s.swayPitch;
        s.swayYaw = s.swayPitch = 0.0f;
        p_.swayStrength = 0.0f;
    }
    const float follow = 1.0f - std::exp(-std::max(w.recoilSpeed, 8.0f) * DT);
    s.recoilYaw += (p_.recoilTargetYaw - s.recoilYaw) * follow;
    s.recoilPitch += (p_.recoilTargetPitch - s.recoilPitch) * follow;
    if (s.breathExhausted > 0.0f) s.breathExhausted = std::max(s.breathExhausted - DT, 0.0f);
    else s.breath = std::min(s.breath + DT / BREATH_RECOVERY, 1.0f);

    const bool trigger = (e.buttons & BTN_FIRE) != 0;
    const bool wants = trigger && actionable() && s.sprintRatio <= 0.001f && !s.ksAirstrike.napalmAiming;
    p_.vexCannonShotTimer -= DT;
    if (!wants) {
        p_.vexCannonShotTimer = std::max(p_.vexCannonShotTimer, 0.0f);
        syncWeaponState();
        return true;
    }

    const OverdriveValues& od = values_->overdrive;
    const float crownDmg = 1.0f + std::max(od.crownDamageBonus, 0.0f) * static_cast<float>(s.overdrive.crownStacks);
    const float crownRof = 1.0f + std::max(od.crownRofBonus, 0.0f) * static_cast<float>(s.overdrive.crownStacks);
    const float rpm = 360.0f * crownRof * (s_.overdrive.midWaveEvent == MidWaveEvent::TurboFever
                                               ? std::max(od.turboSpeedFactor, 1.0f)
                                               : 1.0f);
    const float interval = 60.0f / std::max(rpm, 60.0f);

    const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
    while (p_.vexCannonShotTimer <= 0.0f) {
        const float offset = std::clamp(p_.vexCannonShotTimer + DT, 0.0f, DT);
        const SourceScope source(source_, {KillSource::Other, -1});
        p_.hitInShot = false;
        const float spread = degToRad(0.75f) * std::sqrt(rng_.unit());
        const float around = 2.0f * PI * rng_.unit();
        const float yaw = s.yaw + s.recoilYaw + spread * std::cos(around);
        const float pitch = std::clamp(s.pitch + s.recoilPitch + spread * std::sin(around), -MAX_PITCH, MAX_PITCH);
        const Vec3 dir = lookDirection(yaw, pitch);

        BulletValues b;
        b.damage = 135.0f * crownDmg;
        b.headFactor = 1.6f;
        b.bodyFactor = 1.0f;
        b.limbFactor = 0.90f;
        b.rangeFull = 65.0f;
        b.rangeMin = 120.0f;
        b.damageMinFactor = 0.75f;
        b.penetration = 0.6f;
        b.ammoApplies = false;
        const Vec3 end = traceBullet(eye(), dir, b, offset);

        const std::size_t evBefore = events_.size();
        const bool prevDirect = explosionDirect_;
        explosionDirect_ = false;
        explode(end + Vec3{0.0f, 0.08f, 0.0f}, 2.6f, 65.0f * crownDmg, 0.0f, false);
        explosionDirect_ = prevDirect;
        for (std::size_t k = evBefore; k < events_.size(); ++k) {
            if (events_[k].kind == EventKind::Explosion) {
                events_[k].value = EXPLOSION_VEX_CANNON;
                break;
            }
        }

        ++p_.vexCannonShotCounter;
        ++ws.shotNumber;
        ws.muzzleFlash = 1.0f;
        const Vec3 shotMuzz = eye() + dir * 0.90f + right * 0.16f + Vec3{0.0f, -0.18f, 0.0f};
        s_.tracers.push_back({shotMuzz, end, 0.0f, true});
        p_.recoilTargetPitch = std::clamp(p_.recoilTargetPitch + degToRad(0.65f), -0.4f, 0.4f);
        p_.recoilTargetYaw += rng_.range(-degToRad(0.28f), degToRad(0.28f));
        s_.view.weaponKick = std::min(s_.view.weaponKick + 0.42f, 0.95f);
        s_.view.cameraKick = std::min(s_.view.cameraKick + 0.10f, 0.34f);
        s_.view.cameraRoll += ((p_.vexCannonShotCounter & 1) ? 0.09f : -0.09f);
        emit(EventKind::VexCannonShot, shotMuzz, 1.0f, offset);
        events_.back().direction = dir;
        sound(s.pos, values_->perception.hearRangeShot * 1.25f, true);

        p_.vexCannonShotTimer += interval;
    }

    syncWeaponState();
    return true;
}

bool Game::handleVexCannonClientPrediction(const Input& e) {
    PlayerState& s = s_.player;
    if (s.overdrive.tempWeapon != OverdriveTempWeapon::VexCannon || s.ksJuggernaut.suitActive) {
        return false;
    }

    WeaponState& ws = s_.weapon;
    p_.sprinting = false;
    p_.sprintShotBuffer = DT;
    p_.breathWant = false;
    s.holdingBreath = false;
    s.knifeEquipped = false;
    s.adsRatio = approach(s.adsRatio, 0.0f, DT / 0.12f);
    s.sprintRatio = std::max(s.sprintRatio - DT / 0.20f, 0.0f);
    ws.reloading = false;
    ws.reloadRatio = 0.0f;
    ws.muzzleFlash = std::max(ws.muzzleFlash - DT / 0.06f, 0.0f);

    const bool wants = (e.buttons & BTN_FIRE) != 0 && actionable() && s.sprintRatio <= 0.001f &&
                       !s.ksAirstrike.napalmAiming;
    p_.vexCannonShotTimer -= DT;
    if (!wants) {
        p_.vexCannonShotTimer = std::max(p_.vexCannonShotTimer, 0.0f);
        return true;
    }

    const OverdriveValues& od = values_->overdrive;
    const float crownRof = 1.0f + std::max(od.crownRofBonus, 0.0f) * static_cast<float>(s.overdrive.crownStacks);
    const float rpm = 360.0f * crownRof * (s_.overdrive.midWaveEvent == MidWaveEvent::TurboFever
                                               ? std::max(od.turboSpeedFactor, 1.0f)
                                               : 1.0f);
    const float interval = 60.0f / std::max(rpm, 60.0f);
    const Vec3 look = lookDirection(s.yaw, s.pitch);
    const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
    const Vec3 muzz = eye() + look * 0.90f + right * 0.16f + Vec3{0.0f, -0.18f, 0.0f};
    while (p_.vexCannonShotTimer <= 0.0f) {
        const float offset = std::clamp(p_.vexCannonShotTimer + DT, 0.0f, DT);
        ++p_.vexCannonShotCounter;
        ws.muzzleFlash = 1.0f;
        s_.view.weaponKick = std::min(s_.view.weaponKick + 0.42f, 0.95f);
        s_.view.cameraKick = std::min(s_.view.cameraKick + 0.10f, 0.34f);
        s_.view.cameraRoll += ((p_.vexCannonShotCounter & 1) ? 0.09f : -0.09f);
        emit(EventKind::VexCannonShot, muzz, 1.0f, offset);
        events_.back().direction = look;
        p_.vexCannonShotTimer += interval;
    }
    return true;
}

void Game::sandboxStartDuel(DuelKind forcedKind, DuelReward forcedReward) {
    if (!map_.waves) return;
    s_.overdrive.active = true;
    duelScheduledForWave_ = false;
    startDuel(forcedKind, forcedReward);
}

void Game::sandboxGrantDuelReward(DuelReward reward, int slot) {
    if (!map_.waves) return;
    s_.overdrive.active = true;
    const int target = (slot >= 0 && slot < MAX_COOP_PLAYERS)
                           ? slot
                           : ((activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) ? activePlayer_ : 0);
    grantDuelReward(target, reward);
}

} // namespace milly
