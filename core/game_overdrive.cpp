// Post-Wave-10 Overdrive & Chaos Update (v3.0, Protocol v18):
// M1/M2: deterministic state lifecycle, Evacuate vs. Overdrive voting, Central Yard
// extraction defense, sandbox controls, and co-op visual aggregation.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace game_helpers;

void Game::resetPlayerOverdriveInternal(PlayerInternal& pi) {
    pi.rouletteActive = false;
    pi.rouletteSlot = 0;
    pi.rouletteWeaponSeed = 0;
    pi.rouletteWeaponBuild = Build{};
    pi.rouletteTimer = 0.0f;
    pi.rouletteKills = 0;
    pi.rouletteSwapPending = false;
    pi.toxicFogAccum = 0.0f;
    pi.bloodlustSpeedRem = 0.0f;
    pi.oneShotGraceRem = 0.0f;
    pi.endlessRushStacks = 0;
    pi.endlessRushRem = 0.0f;
    pi.endlessRushRefillPending = false;
    pi.fireTrailCooldown = 0.0f;
    pi.emergencyNukeCooldown = 0.0f;
    pi.kamikazeReloadCooldown = 0.0f;
    pi.chainLightningArcsTick = 0;
    pi.tempWepSaved = false;
    pi.tempWepSlot = 0;
    pi.savedTempReloadCounter = 0;
    pi.forbiddenMinigunSpin = 0.0f;
    pi.forbiddenMinigunSpinning = false;
    pi.forbiddenMinigunSoundCooldown = 0.0f;
    pi.forbiddenMinigunShotTimer = 0.0f;
    pi.forbiddenMinigunShotCounter = 0;
    pi.vexArmorApplied = false;
    pi.savedVexArmorMax = 0.0f;
    pi.vexCannonShotTimer = 0.0f;
    pi.vexCannonShotCounter = 0;
    pi.killTaxWavesRem = 0;
    pi.dictatorPromptQueued = false;
    pi.upgradePromptsQueued = 0;
    pi.clownSurvivorRem = 0.0f;
}

void Game::resetOverdriveState() {
    restoreAllOverdriveTempWeapons(false);
    restoreAllWeaponRoulettes();
    s_.overdrive = OverdriveWorldState{};
    s_.overdrive.evacZonePos = computeEvacZonePos();
    s_.overdrive.evacZoneRadius = std::max(values_->overdrive.evacZoneRadius, 2.0f);
    evacSpawnTimer_ = 0.0f;
    artilleryTimer_ = 0.0f;
    midWaveScheduleTimer_ = -1.0f;
    midWaveEventsRemaining_ = 0;
    lastMidWaveEvent_ = MidWaveEvent::None;
    miniQueue_.clear();
    miniSpawnTimer_ = 0.0f;
    chainReactionDepth_ = 0;
    toxicFogGraceRem_ = 0.0f;
    delayedUpgradeDraftTimer_ = 0.0f;
    environmentalDamage_ = false;
    nextCrateWave_ = 0;
    crateScheduledForWave_ = false;
    crateSpawnTimer_ = -1.0f;
    crateRouletteTickIdx_ = 0;
    crateForcedGroup_ = 0;
    crateForcedOutcome_ = MysteryOutcome::None;
    duelScheduledForWave_ = false;
    duelScheduleTimer_ = -1.0f;
    lastDuelKind_ = DuelKind::None;
    lastDuelReward_ = DuelReward::None;
    duelScores_.fill(0);
    duelScoreTick_.fill(0);
    duelSeqCounter_ = 0;
    duelLastLeader_ = -1;
    duelLastFinalSec_ = 6;
    dictatorMutatorPending_ = ChaosMutator::None;
    s_.player.overdrive = OverdrivePlayerState{};
    resetPlayerOverdriveInternal(p_);
    chainLightningDepth_ = 0;
    focusFireDepth_ = 0;
    if (coopActive_) {
        for (PlayerSlot& sl : slots_) {
            sl.player.overdrive = OverdrivePlayerState{};
            resetPlayerOverdriveInternal(sl.internal);
        }
    }
}

int Game::computeEvacBonusXp(int wave) const {
    const OverdriveValues& od = values_->overdrive;
    const int step = std::max(od.voteEveryWaves, 1);
    const int idx = std::max((wave - od.fromWave) / step, 0);
    return std::max(od.evacXpBase + idx * od.evacXpStep, 0);
}

Vec3 Game::computeEvacZonePos() const {
    Vec3 pos = map_.playerSpawn;
    if (nav_.ready()) {
        if (const auto snapped = nav_.nearestPoint(pos, 4.0f, false, true)) {
            pos = *snapped;
        }
    }
    return pos;
}

void Game::startOverdriveVote() {
    if (map_.fortress) return;
    s_.overdrive.evacVoteActive = true;
    s_.overdrive.evacVoteRemaining = std::max(values_->overdrive.voteDuration, 1.0f);
    s_.overdrive.voteEvacMask = 0;
    s_.overdrive.voteOverdriveMask = 0;
    s_.overdrive.evacZonePos = computeEvacZonePos();
    s_.overdrive.evacZoneRadius = std::max(values_->overdrive.evacZoneRadius, 2.0f);
    emit(EventKind::OverdriveVoteStart, s_.player.pos, static_cast<float>(s_.waves.wave));
    events_.back().value = s_.waves.wave;
    if (coopActive_) events_.back().player = -1;
}

void Game::handleOverdriveInput(const Input& in, int playerSlot) {
    if (!map_.waves || map_.fortress) return;
    if (playerSlot < 0 || playerSlot >= MAX_COOP_PLAYERS) return;
    const int choice = inputChoice(in.buttons);
    const int prevChoice = inputChoice(p_.prevButtons);
    if (choice == 0 || choice == prevChoice) return;

    if (s_.overdrive.evacVoteActive && s_.waves.phase == WavePhase::Break) {
        const std::uint16_t bit = static_cast<std::uint16_t>(1u << playerSlot);
        if (choice == 1) {
            s_.overdrive.voteEvacMask = static_cast<std::uint16_t>(s_.overdrive.voteEvacMask | bit);
            s_.overdrive.voteOverdriveMask = static_cast<std::uint16_t>(s_.overdrive.voteOverdriveMask & ~bit);
        } else if (choice == 2) {
            s_.overdrive.voteOverdriveMask = static_cast<std::uint16_t>(s_.overdrive.voteOverdriveMask | bit);
            s_.overdrive.voteEvacMask = static_cast<std::uint16_t>(s_.overdrive.voteEvacMask & ~bit);
        } else {
            return;
        }

        if (!coopActive_) {
            s_.overdrive.voteEvacMask = static_cast<std::uint16_t>(s_.overdrive.voteEvacMask & 0x01u);
            s_.overdrive.voteOverdriveMask = static_cast<std::uint16_t>(s_.overdrive.voteOverdriveMask & 0x01u);
            resolveOverdriveVote();
            return;
        }

        std::uint16_t occupiedMask = 0;
        int evacVotes = 0;
        int odVotes = 0;
        int playerCount = 0;
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            const std::uint16_t pBit = static_cast<std::uint16_t>(1u << p);
            occupiedMask = static_cast<std::uint16_t>(occupiedMask | pBit);
            ++playerCount;
            if ((s_.overdrive.voteEvacMask & pBit) != 0u) ++evacVotes;
            if ((s_.overdrive.voteOverdriveMask & pBit) != 0u) ++odVotes;
        }
        s_.overdrive.voteEvacMask = static_cast<std::uint16_t>(s_.overdrive.voteEvacMask & occupiedMask);
        s_.overdrive.voteOverdriveMask = static_cast<std::uint16_t>(s_.overdrive.voteOverdriveMask & occupiedMask);
        const int needed = (std::max(playerCount, 1) / 2) + 1;
        if (playerCount <= 1 || evacVotes >= needed || odVotes >= needed || (evacVotes + odVotes) >= playerCount) {
            resolveOverdriveVote();
        }
        return;
    }

    if (s_.player.overdrive.promptKind == OverdrivePromptKind::UpgradeCards && choice >= 1 && choice <= 3) {
        applyRunUpgradeChoice(playerSlot, choice - 1);
        return;
    }

    if (s_.player.overdrive.promptKind == OverdrivePromptKind::DictatorMutator && (choice == 1 || choice == 2)) {
        applyDictatorChoice(playerSlot, choice - 1);
        return;
    }

    if (s_.player.overdrive.promptKind == OverdrivePromptKind::None && choice == 1 &&
        s_.player.overdrive.tacticalNukeArmed && !s_.player.dead && !s_.player.bledOut &&
        s_.waves.phase == WavePhase::Combat &&
        (livingSoldiers() > 0 || !queue_.empty() || !miniQueue_.empty())) {
        detonateTacticalNuke(playerSlot);
    }
}

void Game::tickOverdriveVote() {
    if (!s_.overdrive.evacVoteActive) return;

    if (coopActive_) {
        std::uint16_t occupiedMask = 0;
        int evacVotes = 0;
        int odVotes = 0;
        int playerCount = 0;
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            const std::uint16_t pBit = static_cast<std::uint16_t>(1u << p);
            occupiedMask = static_cast<std::uint16_t>(occupiedMask | pBit);
            ++playerCount;
            if ((s_.overdrive.voteEvacMask & pBit) != 0u) ++evacVotes;
            if ((s_.overdrive.voteOverdriveMask & pBit) != 0u) ++odVotes;
        }
        s_.overdrive.voteEvacMask = static_cast<std::uint16_t>(s_.overdrive.voteEvacMask & occupiedMask);
        s_.overdrive.voteOverdriveMask = static_cast<std::uint16_t>(s_.overdrive.voteOverdriveMask & occupiedMask);
        const int needed = (std::max(playerCount, 1) / 2) + 1;
        if (playerCount > 0 && (evacVotes >= needed || odVotes >= needed || (evacVotes + odVotes) >= playerCount)) {
            resolveOverdriveVote();
            return;
        }
    }

    s_.overdrive.evacVoteRemaining = std::max(s_.overdrive.evacVoteRemaining - DT, 0.0f);
    s_.waves.remaining = std::max(s_.waves.remaining, s_.overdrive.evacVoteRemaining);
    if (s_.overdrive.evacVoteRemaining <= 0.0f) {
        resolveOverdriveVote();
    }
}

void Game::resolveOverdriveVote() {
    if (!s_.overdrive.evacVoteActive) return;

    int evacVotes = 0;
    int odVotes = 0;
    if (!coopActive_) {
        evacVotes = (s_.overdrive.voteEvacMask & 0x01u) != 0u ? 1 : 0;
        odVotes = (s_.overdrive.voteOverdriveMask & 0x01u) != 0u ? 1 : 0;
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            const std::uint16_t pBit = static_cast<std::uint16_t>(1u << p);
            if ((s_.overdrive.voteEvacMask & pBit) != 0u) ++evacVotes;
            if ((s_.overdrive.voteOverdriveMask & pBit) != 0u) ++odVotes;
        }
    }

    const bool chooseEvac = evacVotes > odVotes; // tie or timeout defaults to Overdrive
    s_.overdrive.evacVoteActive = false;
    s_.overdrive.evacVoteRemaining = 0.0f;
    s_.overdrive.voteEvacMask = 0;
    s_.overdrive.voteOverdriveMask = 0;

    if (chooseEvac) {
        startEvacuation();
        return;
    }

    const bool firstActivation = !s_.overdrive.active;
    s_.overdrive.active = true;
    if (firstActivation) {
        // Leave enough intermission time for the 1.0 s silence -> klaxon + bass drop + banner.
        s_.waves.remaining = std::clamp(s_.waves.remaining, 3.5f, 4.5f);
    } else {
        s_.waves.remaining = std::min(s_.waves.remaining, 2.0f);
    }
    emit(EventKind::OverdriveEngaged, s_.player.pos, static_cast<float>(s_.waves.wave));
    events_.back().value = firstActivation ? 1 : 2;
    if (coopActive_) events_.back().player = -1;
    if (shouldOfferUpgradeAfterWave(s_.waves.wave)) {
        if (firstActivation) {
            // Delay the first Overdrive draft until after the 1.0 s silence + klaxon sequence so audio silence
            // stays unbroken and the cards HUD does not jump downward when the hazard banner appears.
            delayedUpgradeDraftTimer_ = 1.5f;
            s_.waves.remaining =
                std::max(s_.waves.remaining, std::max(values_->overdrive.upgradePickDuration, 4.5f) + 1.5f);
        } else {
            offerRunUpgradeDraftToAll();
            if (anyPlayerHasUpgradePrompt()) {
                s_.waves.remaining = std::max(s_.waves.remaining, std::max(values_->overdrive.upgradePickDuration, 4.5f));
            }
        }
    }
    refreshOverdriveTeammateVisuals();
}

void Game::startEvacuation() {
    s_.overdrive.evacVoteActive = false;
    s_.overdrive.evacVoteRemaining = 0.0f;
    s_.overdrive.voteEvacMask = 0;
    s_.overdrive.voteOverdriveMask = 0;
    s_.overdrive.evacActive = true;
    s_.overdrive.evacHolding = false;
    s_.overdrive.evacSucceeded = false;
    s_.overdrive.evacRemaining = std::max(values_->overdrive.evacDuration, 5.0f);
    s_.overdrive.evacZonePos = computeEvacZonePos();
    s_.overdrive.evacZoneRadius = std::max(values_->overdrive.evacZoneRadius, 2.0f);

    WaveState& ws = s_.waves;
    ws.riskOffer = WaveRisk::None;
    ws.riskActive = WaveRisk::None;
    ws.riskAccepted = false;
    ws.riskVotesMask = 0;
    ws.riskRequired = 1;
    ws.specialPreview = SpecialWave::None;
    ws.specialActive = SpecialWave::None;
    ws.contractKind = MiniContractKind::None;
    ws.contractActive = false;
    ws.contractCompleted = false;
    ws.contractTargetIndex = -1;
    ws.contractRemaining = 0.0f;
    ws.contractDuration = 0.0f;
    ws.contractProgress = 0.0f;

    queue_.clear();
    evacSpawnTimer_ = 0.0f;
    ws.phase = WavePhase::Combat;
    ws.remaining = 0.0f;
    ws.sinceWaveStart = 0.0f;
    ws.total = 0;
    ws.left = 0;
    ws.gate = -1;
    ws.gateMask = 0;

    emit(EventKind::EvacStart, s_.overdrive.evacZonePos, s_.overdrive.evacZoneRadius);
    events_.back().value = ws.wave;
    if (coopActive_) events_.back().player = -1;
    refreshOverdriveTeammateVisuals();
}

void Game::updateOverdriveEvac() {
    const Vec3 zone = s_.overdrive.evacZonePos;
    const float radius = std::max(s_.overdrive.evacZoneRadius, 2.0f);
    auto playerInside = [&](const PlayerState& ps) {
        if (ps.dead || ps.downed || ps.bledOut) return false;
        return horizontalDistance(ps.pos, zone) <= radius && std::abs(ps.pos.y - zone.y) <= 4.0f;
    };

    bool anyInside = false;
    if (!coopActive_) {
        anyInside = playerInside(s_.player);
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (sl.occupied && playerInside(sl.player)) {
                anyInside = true;
                break;
            }
        }
    }

    s_.overdrive.evacHolding = anyInside;
    if (anyInside) {
        s_.overdrive.evacRemaining = std::max(s_.overdrive.evacRemaining - DT, 0.0f);
    }

    // Endless Rusher assault until the landing zone countdown hits zero.
    const float interval = std::max(values_->waves.spawnInterval * 0.55f, 0.55f);
    evacSpawnTimer_ = std::max(evacSpawnTimer_ - DT, -interval);
    int living = livingSoldiers();
    while (living < maxSimultaneousEnemies() && evacSpawnTimer_ <= 0.0f) {
        if (!spawnEnemyInWave(EnemyType::Rusher)) break;
        evacSpawnTimer_ += interval;
        ++living;
    }
    s_.waves.left = living;

    if (s_.overdrive.evacRemaining <= 0.0f) {
        s_.overdrive.evacActive = false;
        s_.overdrive.evacHolding = false;
        s_.overdrive.evacSucceeded = true;

        const int evacXp = computeEvacBonusXp(s_.waves.wave);
        if (!coopActive_) {
            if (evacXp > 0) {
                s_.hud.xpTotal += evacXp;
                s_.hud.xp.push_back({XpKind::Evacuation, evacXp, 0.0f});
            }
            if (!s_.player.dead && !s_.player.bledOut) {
                awardMedal(Medal::Extracted);
            }
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                if (!sl.occupied) continue;
                if (evacXp > 0) {
                    sl.hud.xpTotal += evacXp;
                    sl.hud.xp.push_back({XpKind::Evacuation, evacXp, 0.0f});
                }
                const PlayerContextScope ctx(*this, p);
                if (!s_.player.dead && !s_.player.bledOut) {
                    awardMedal(Medal::Extracted);
                }
            }
        }
        {
            ProgressEvent pe;
            pe.kind = ProgressEvent::Kind::Evacuation;
            pe.xp = evacXp;
            pe.wave = s_.waves.wave;
            pe.player = coopActive_ ? -1 : 0;
            progress_.push_back(pe);
        }

        queue_.clear();
        removeAllSentries();
        s_.grenades.clear();
        s_.mortarTargets.clear();
        s_.player.vel = {};
        s_.player.moving = {};
        if (coopActive_) {
            for (PlayerSlot& sl : slots_) {
                if (!sl.occupied) continue;
                sl.player.vel = {};
                sl.player.moving = {};
            }
        }
        s_.waves.phase = WavePhase::End;
        emit(EventKind::EvacSuccess, s_.overdrive.evacZonePos, static_cast<float>(s_.waves.wave));
        events_.back().value = evacXp;
        if (coopActive_) events_.back().player = -1;
        refreshOverdriveTeammateVisuals();
    }
}

void Game::sandboxSetOverdriveActive(bool on) {
    if (!map_.waves || map_.fortress) return;
    s_.overdrive.active = on;
    if (!on) {
        s_.overdrive.evacVoteActive = false;
        s_.overdrive.evacVoteRemaining = 0.0f;
        s_.overdrive.voteEvacMask = 0;
        s_.overdrive.voteOverdriveMask = 0;
        s_.overdrive.evacActive = false;
        s_.overdrive.evacHolding = false;
        endOverdriveWave();
    }
    refreshOverdriveTeammateVisuals();
}

void Game::sandboxSetMutator(int slot, ChaosMutator mutator) {
    if (!map_.waves || map_.fortress) return;
    const int idx = std::clamp(slot, 0, 1);
    const int other = 1 - idx;
    if (mutator != ChaosMutator::None) {
        s_.overdrive.active = true;
    }
    s_.overdrive.mutators[static_cast<std::size_t>(idx)] = mutator;
    if (!mutatorsCompatible(s_.overdrive.mutators[static_cast<std::size_t>(idx)],
                            s_.overdrive.mutators[static_cast<std::size_t>(other)])) {
        s_.overdrive.mutators[static_cast<std::size_t>(other)] = ChaosMutator::None;
    }
    if (!hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette)) {
        restoreAllWeaponRoulettes();
    } else if (mutator == ChaosMutator::WeaponRoulette) {
        if (!coopActive_) {
            applyWeaponRouletteSwap(true);
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
                const PlayerContextScope ctx(*this, p);
                applyWeaponRouletteSwap(true);
            }
        }
    }
    if (hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta)) {
        applyOneShotFiestaToPlayers();
    }
    if (mutator == ChaosMutator::ToxicFog) {
        toxicFogGraceRem_ = 2.0f;
    }
    if (mutator == ChaosMutator::ArtilleryPanic) {
        artilleryTimer_ = 1.5f;
    }
    if (hasAnyChaosMutator(s_.overdrive)) {
        emit(EventKind::ChaosMutatorAnnounce, s_.player.pos, 1.0f);
        events_.back().value = static_cast<int>(s_.overdrive.mutators[0]) |
                                (static_cast<int>(s_.overdrive.mutators[1]) << 8);
        if (coopActive_) events_.back().player = -1;
    }
    refreshOverdriveTeammateVisuals();
}

void Game::sandboxSetMidWaveEvent(MidWaveEvent ev) {
    if (!map_.waves || map_.fortress) return;
    if (ev == MidWaveEvent::None) {
        endMidWaveEvent();
    } else {
        s_.overdrive.active = true;
        startMidWaveEvent(ev);
    }
    refreshOverdriveTeammateVisuals();
}

void Game::sandboxGrantUpgrade(RunUpgrade upg, int slot) {
    if (!map_.waves || map_.fortress) return;
    const std::size_t idx = static_cast<std::size_t>(upg);
    if (idx >= static_cast<std::size_t>(RUN_UPGRADE_COUNT)) return;
    s_.overdrive.active = true;
    if (!coopActive_) {
        std::uint8_t& tier = s_.player.overdrive.upgradeTiers[idx];
        if (tier < RUN_UPGRADE_MAX_TIER) ++tier;
        updatePlayerBuffs();
    } else {
        const int targetSlot = (slot >= 0 && slot < MAX_COOP_PLAYERS)
                                   ? slot
                                   : ((activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) ? activePlayer_ : 0);
        if (slots_[static_cast<std::size_t>(targetSlot)].occupied) {
            const PlayerContextScope ctx(*this, targetSlot);
            std::uint8_t& tier = s_.player.overdrive.upgradeTiers[idx];
            if (tier < RUN_UPGRADE_MAX_TIER) ++tier;
            updatePlayerBuffs();
        }
    }
    refreshOverdriveTeammateVisuals();
}

void Game::sandboxTriggerUpgradeDraft() {
    if (!map_.waves || map_.fortress) return;
    s_.overdrive.active = true;
    offerRunUpgradeDraftToAll();
    if (s_.waves.phase == WavePhase::Break && anyPlayerHasUpgradePrompt()) {
        s_.waves.remaining = std::max(s_.waves.remaining, std::max(values_->overdrive.upgradePickDuration, 1.0f));
    }
}

void Game::sandboxTriggerEvacVote() {
    if (!map_.waves || map_.fortress) return;
    removeAllEnemies();
    setWavesPaused(false);
    s_.overdrive.evacActive = false;
    s_.overdrive.evacHolding = false;
    s_.overdrive.evacSucceeded = false;
    s_.waves.wave = std::max(s_.waves.wave, values_->overdrive.fromWave);
    s_.waves.phase = WavePhase::Break;
    s_.waves.remaining = std::max(values_->overdrive.voteDuration, 1.0f);
    s_.waves.paused = false;
    startOverdriveVote();
}

void Game::sandboxStartEvac() {
    if (!map_.waves || map_.fortress) return;
    removeAllEnemies();
    setWavesPaused(false);
    s_.waves.wave = std::max(s_.waves.wave, values_->overdrive.fromWave);
    s_.waves.paused = false;
    startEvacuation();
}

void Game::sandboxClearOverdrive() {
    resetOverdriveState();
}

void Game::testSetOverdriveShowcase(const std::string& mode) {
    if (!map_.waves) return;
    if (mode == "vote") {
        sandboxTriggerEvacVote();
    } else if (mode == "banner") {
        removeAllEnemies();
        setWavesPaused(true);
        s_.waves.wave = std::max(values_->overdrive.fromWave + 1, 8);
        s_.waves.phase = WavePhase::Combat;
        s_.waves.total = 28;
        s_.waves.left = 28;
        s_.waves.sinceWaveStart = 5.0f;
        s_.overdrive.active = true;
        emit(EventKind::OverdriveEngaged, s_.player.pos, static_cast<float>(values_->overdrive.fromWave));
        events_.back().value = 1;
    } else if (mode == "evac") {
        sandboxStartEvac();
        const Vec3 zone = s_.overdrive.evacZonePos;
        const Vec3 camPos = zone + Vec3{0.0f, 0.0f, 6.2f};
        teleportPlayer(camPos, PI);
    } else if (mode == "toxic" || mode == "mini" || mode == "overcharge" || mode == "turbo") {
        removeAllEnemies();
        setWavesPaused(true);
        s_.overdrive.active = true;
        s_.waves.phase = WavePhase::Combat;
        s_.waves.total = 32;
        s_.waves.left = 32;
        s_.waves.sinceWaveStart = 8.0f;

        const Vec3 center = map_.playerSpawn;
        teleportPlayer(center, 0.0f);
        const Vec3 fwd{0.0f, 0.0f, 1.0f};
        const Vec3 right{-1.0f, 0.0f, 0.0f};

        if (mode == "toxic") {
            s_.waves.wave = 11;
            s_.overdrive.mutators = {ChaosMutator::ToxicFog, ChaosMutator::None};
            toxicFogGraceRem_ = 0.0f;
            auto place = [&](EnemyType type, Vec3 offset) {
                Vec3 pos = center + offset;
                if (nav_.ready()) {
                    if (const auto snapped = nav_.nearestPoint(pos, 2.0f, false, false)) pos = *snapped;
                }
                const int idx = occupySlot(type, pos, yawTo(pos, center));
                if (idx >= 0) soldiers_[static_cast<std::size_t>(idx)].aiTimer = 1.0e9f;
            };
            place(EnemyType::Soldier, fwd * 6.0f);
            place(EnemyType::Armored, fwd * 7.5f - right * 2.1f);
            place(EnemyType::Rusher, fwd * 7.2f + right * 2.1f);
            emit(EventKind::ChaosMutatorAnnounce, center, 1.0f);
            events_.back().value = static_cast<int>(ChaosMutator::ToxicFog);
        } else if (mode == "mini") {
            s_.waves.wave = 12;
            s_.overdrive.mutators = {ChaosMutator::None, ChaosMutator::None};
            s_.overdrive.midWaveEvent = MidWaveEvent::MiniInvasion;
            s_.overdrive.midWaveRemaining = 12.0f;
            auto placeNormal = [&](EnemyType type, Vec3 offset) {
                Vec3 pos = center + offset;
                if (nav_.ready()) {
                    if (const auto snapped = nav_.nearestPoint(pos, 2.0f, false, false)) pos = *snapped;
                }
                const int idx = occupySlot(type, pos, yawTo(pos, center));
                if (idx >= 0) soldiers_[static_cast<std::size_t>(idx)].aiTimer = 1.0e9f;
            };
            auto placeMini = [&](EnemyType type, Vec3 offset) {
                Vec3 pos = center + offset;
                if (nav_.ready()) {
                    if (const auto snapped = nav_.nearestPoint(pos, 2.0f, false, false)) pos = *snapped;
                }
                const int idx = occupyMiniSlot(type, pos, yawTo(pos, center));
                if (idx >= 0) soldiers_[static_cast<std::size_t>(idx)].aiTimer = 1.0e9f;
            };
            // Reference standard Juggernaut on the right next to 0.5x Mini Juggernauts and Bombers
            placeNormal(EnemyType::Juggernaut, fwd * 7.4f + right * 2.8f);
            placeMini(EnemyType::Juggernaut, fwd * 6.2f + right * 0.4f);
            placeMini(EnemyType::Juggernaut, fwd * 7.0f - right * 1.1f);
            placeMini(EnemyType::Bomber, fwd * 5.6f - right * 2.1f);
            placeMini(EnemyType::Bomber, fwd * 5.8f - right * 0.5f);
            placeMini(EnemyType::Juggernaut, fwd * 8.1f - right * 2.2f);
            emit(EventKind::MidWaveEventStart, center, 15.0f);
            events_.back().value = static_cast<int>(MidWaveEvent::MiniInvasion);
        } else if (mode == "overcharge") {
            s_.waves.wave = 21;
            s_.overdrive.mutators = {ChaosMutator::OneShotFiesta, ChaosMutator::ArtilleryPanic};
            applyOneShotFiestaToPlayers();
            s_.overdrive.midWaveEvent = MidWaveEvent::OverchargeFever;
            s_.overdrive.midWaveRemaining = 12.0f;
            s_.mortarTargets.clear();
            const float rad = std::max(values_->overdrive.artilleryRadius, 3.5f);
            s_.mortarTargets.push_back({center + fwd * 8.5f - right * 2.5f, 1.3f, 1.8f, rad, -2});
            s_.mortarTargets.push_back({center + fwd * 10.5f + right * 2.8f, 0.9f, 1.8f, rad, -2});
            emit(EventKind::MidWaveEventStart, center, 15.0f);
            events_.back().value = static_cast<int>(MidWaveEvent::OverchargeFever);
        } else if (mode == "turbo") {
            s_.waves.wave = 22;
            s_.overdrive.mutators = {ChaosMutator::Bloodlust, ChaosMutator::ChainReaction};
            s_.overdrive.midWaveEvent = MidWaveEvent::TurboFever;
            s_.overdrive.midWaveRemaining = 16.0f;
            emit(EventKind::MidWaveEventStart, center, 20.0f);
            events_.back().value = static_cast<int>(MidWaveEvent::TurboFever);
        }
        setEnemiesStandStill(true);
    } else if (mode == "upgrades" || mode == "upgrade_vfx") {
        removeAllEnemies();
        setWavesPaused(true);
        resetOverdriveState();
        s_.overdrive.active = true;
        s_.waves.wave = 13;
        s_.waves.phase = WavePhase::Combat;
        s_.waves.total = 32;
        s_.waves.left = 32;
        s_.waves.sinceWaveStart = 12.0f;

        const Vec3 center = map_.playerSpawn;
        teleportPlayer(center, 0.0f);
        const Vec3 fwd{0.0f, 0.0f, 1.0f};
        const Vec3 right{-1.0f, 0.0f, 0.0f};

        sandboxGrantUpgrade(RunUpgrade::Multishot);
        sandboxGrantUpgrade(RunUpgrade::Multishot);
        sandboxGrantUpgrade(RunUpgrade::ChainLightning);
        sandboxGrantUpgrade(RunUpgrade::FireTrail);

        if (mode == "upgrades") {
            s_.overdrive.mutators = {ChaosMutator::ChainReaction, ChaosMutator::None};
            s_.player.overdrive.promptKind = OverdrivePromptKind::UpgradeCards;
            s_.player.overdrive.promptRemaining = 13.0f;
            s_.player.overdrive.promptOptions = {
                static_cast<std::uint8_t>(RunUpgrade::EndlessRush),
                static_cast<std::uint8_t>(RunUpgrade::ChainLightning),
                static_cast<std::uint8_t>(RunUpgrade::KamikazeReload),
            };
        } else {
            auto place = [&](EnemyType type, Vec3 offset) {
                Vec3 pos = center + offset;
                if (nav_.ready()) {
                    if (const auto snapped = nav_.nearestPoint(pos, 2.0f, false, false)) pos = *snapped;
                }
                const int idx = occupySlot(type, pos, yawTo(pos, center));
                if (idx >= 0) soldiers_[static_cast<std::size_t>(idx)].aiTimer = 1.0e9f;
                return idx;
            };
            const int i0 = place(EnemyType::Soldier, fwd * 6.5f - right * 1.6f);
            const int i1 = place(EnemyType::Armored, fwd * 7.8f);
            const int i2 = place(EnemyType::Soldier, fwd * 8.4f + right * 2.0f);
            if (i0 >= 0 && i1 >= 0 && i2 >= 0) {
                const Vec3 p0 = s_.soldiers[static_cast<std::size_t>(i0)].figure.pos + Vec3{0.0f, 1.15f, 0.0f};
                const Vec3 p1 = s_.soldiers[static_cast<std::size_t>(i1)].figure.pos + Vec3{0.0f, 1.15f, 0.0f};
                const Vec3 p2 = s_.soldiers[static_cast<std::size_t>(i2)].figure.pos + Vec3{0.0f, 1.15f, 0.0f};
                emit(EventKind::ChainLightningArc, p0, 2.0f);
                events_.back().direction = p1;
                events_.back().value = 0;
                emit(EventKind::ChainLightningArc, p1, 2.0f);
                events_.back().direction = p2;
                events_.back().value = 1;
            }
            spawnFireZoneWithValues(center + fwd * 4.2f - right * 1.1f, 0, 1.45f, 4.5f, 40.0f, true);
            spawnFireZoneWithValues(center + fwd * 5.2f + right * 0.4f, 0, 1.45f, 4.5f, 40.0f, true);
            emit(EventKind::UpgradeShockwave, center + fwd * 6.8f, 8.0f);
            events_.back().value = 1;
            setEnemiesStandStill(true);
        }
    } else if (mode == "crate" || mode == "forbidden_minigun" || mode == "forbidden_rpg" ||
               mode == "pea_shooter" || mode == "aggro_selfish") {
        removeAllEnemies();
        setWavesPaused(true);
        resetOverdriveState();
        s_.overdrive.active = true;
        s_.waves.wave = 14;
        s_.waves.phase = WavePhase::Combat;
        s_.waves.total = 32;
        s_.waves.left = 32;
        s_.waves.sinceWaveStart = 10.0f;

        const Vec3 center = map_.playerSpawn;
        teleportPlayer(center, 0.0f);
        const Vec3 fwd{0.0f, 0.0f, 1.0f};
        const Vec3 right{-1.0f, 0.0f, 0.0f};

        if (mode == "crate") {
            s_.overdrive.mutators = {ChaosMutator::ChainReaction, ChaosMutator::None};
            Vec3 cPos = center + fwd * 5.2f + right * 0.4f;
            if (nav_.ready()) {
                if (const auto snapped = nav_.nearestPoint(cPos, 2.0f, false, false)) cPos = *snapped;
            }
            const RayHit ground = physics_.raycast(cPos + Vec3{0.0f, 2.0f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 6.0f);
            if (ground.hit) cPos.y = ground.pos.y;
            spawnMysteryCrate(cPos);
        } else if (mode == "forbidden_minigun") {
            sandboxEquipTempWeapon(OverdriveTempWeapon::ForbiddenMinigun);
            s_.weapon.muzzleFlash = 1.0f;
            emit(EventKind::MysteryCrateResult, center + fwd * 3.0f, 1.0f);
            events_.back().value = static_cast<int>(MysteryOutcome::ForbiddenMinigun);
        } else if (mode == "forbidden_rpg") {
            sandboxEquipTempWeapon(OverdriveTempWeapon::ForbiddenRpg);
            emit(EventKind::MysteryCrateResult, center + fwd * 3.0f, 1.0f);
            events_.back().value = static_cast<int>(MysteryOutcome::ForbiddenRpg);
        } else if (mode == "pea_shooter") {
            sandboxEquipTempWeapon(OverdriveTempWeapon::PeaShooter);
            emit(EventKind::MysteryCrateResult, center + fwd * 3.0f, 1.0f);
            events_.back().value = static_cast<int>(MysteryOutcome::PeaShooter);
        } else if (mode == "aggro_selfish") {
            s_.player.overdrive.aggroMagnetRemaining = 12.0f;
            s_.player.overdrive.hudDisruptRemaining = 12.0f;
            s_.waves.uavRemaining = 15.0f;
            emit(EventKind::MysteryCrateResult, center + fwd * 3.0f, 1.0f);
            events_.back().value = static_cast<int>(MysteryOutcome::SelfishDeal);
        }
    } else if (mode == "duel" || mode == "duel_solo" || mode == "vex_mode" || mode == "dictator") {
        removeAllEnemies();
        setWavesPaused(true);
        resetOverdriveState();
        s_.overdrive.active = true;
        s_.waves.wave = 16;
        s_.waves.phase = WavePhase::Combat;
        s_.waves.total = 32;
        s_.waves.left = 32;
        s_.waves.sinceWaveStart = 12.0f;

        const Vec3 center = map_.playerSpawn;
        teleportPlayer(center, 0.0f);
        const Vec3 fwd{0.0f, 0.0f, 1.0f};
        const Vec3 right{-1.0f, 0.0f, 0.0f};

        if (mode == "duel") {
            s_.overdrive.mutators = {ChaosMutator::ChainReaction, ChaosMutator::None};
            s_.overdrive.duelActive = true;
            s_.overdrive.duelKind = DuelKind::Headhunter;
            s_.overdrive.duelReward = DuelReward::TacticalNuke;
            s_.overdrive.duelRemaining = 22.4f;
            s_.overdrive.duelSoloTarget = 0;
            s_.overdrive.duelTop3 = {DuelLeaderEntry{1, 7}, DuelLeaderEntry{0, 5}, DuelLeaderEntry{2, 3}};
            s_.player.overdrive.crownStacks = 1;
            s_.player.overdrive.freeSelfRevive = true;

            TeammateState tm1;
            tm1.slot = 1;
            tm1.name = "Ghost";
            tm1.pos = center + fwd * 5.2f + right * 0.6f;
            tm1.yaw = PI;
            tm1.health = 100.0f;
            tm1.healthMax = 100.0f;
            tm1.armor = 150.0f;
            tm1.armorMax = 150.0f;
            tm1.active = true;
            s_.teammates.push_back(tm1);

            TeammateState tm2;
            tm2.slot = 2;
            tm2.name = "Viper";
            tm2.pos = center + fwd * 7.2f - right * 2.2f;
            tm2.yaw = PI;
            tm2.health = 100.0f;
            tm2.healthMax = 100.0f;
            tm2.armor = 100.0f;
            tm2.armorMax = 150.0f;
            tm2.active = true;
            s_.teammates.push_back(tm2);

            s_.overdrive.teammateVisuals = {
                OverdriveTeammateVisual{1, 2, OverdriveTempWeapon::None, false, false, false},
                OverdriveTeammateVisual{2, 0, OverdriveTempWeapon::None, false, false, false},
            };

            KillFeedEntry roast;
            roast.source = KillSource::DuelRoast;
            roast.weapon = 0;
            roast.victimName = "Viper";
            s_.hud.killFeed.push_back(roast);

            emit(EventKind::DuelStart, center, 30.0f);
            events_.back().value =
                static_cast<int>(DuelKind::Headhunter) | (static_cast<int>(DuelReward::TacticalNuke) << 8);
        } else if (mode == "duel_solo") {
            s_.overdrive.mutators = {ChaosMutator::Bloodlust, ChaosMutator::None};
            startDuel(DuelKind::ParkourKiller, DuelReward::Crown);
            duelScores_[0] = 3;
            s_.overdrive.duelTop3[0] = {0, 3};
            s_.overdrive.duelRemaining = 18.6f;
            s_.player.overdrive.tacticalNukeArmed = true;
        } else if (mode == "vex_mode") {
            sandboxGrantDuelReward(DuelReward::CommanderVexMode);
            s_.weapon.muzzleFlash = 1.0f;
            emit(EventKind::DuelEnd, center, 1.0f);
            events_.back().value = static_cast<int>(DuelReward::CommanderVexMode) | 256;
            events_.back().player = 0;
        } else if (mode == "dictator") {
            offerDictatorPromptForActivePlayer(0);
            s_.player.overdrive.promptRemaining = 11.8f;
        }
    }
}

OverdrivePlayerState Game::overdrivePlayerForSlot(int slot) const {
    if (!coopActive_) return s_.player.overdrive;
    if (slot < 0 || slot >= MAX_COOP_PLAYERS) return {};
    const PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    if (!sl.occupied) return {};
    return (slot == activePlayer_) ? s_.player.overdrive : sl.player.overdrive;
}

void Game::refreshOverdriveTeammateVisuals() {
    s_.overdrive.teammateVisuals.clear();
    if (!coopActive_ || s_.overdrive.empty()) return;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        const OverdrivePlayerState& op = (p == activePlayer_) ? s_.player.overdrive : sl.player.overdrive;
        const bool godMode = op.godModeRemaining > 0.01f;
        const bool aggro = op.aggroMagnetRemaining > 0.01f;
        const bool hudDisrupt = op.hudDisruptRemaining > 0.01f;
        if (op.crownStacks > 0 || op.tempWeapon != OverdriveTempWeapon::None || godMode || aggro || hudDisrupt ||
            op.roundDuelWins > 0 || op.roundMysteryCrates > 0 || op.roundMaxCrownStacks > 0) {
            OverdriveTeammateVisual v;
            v.slot = static_cast<std::uint8_t>(p);
            v.crownStacks = op.crownStacks;
            v.tempWeapon = op.tempWeapon;
            v.godMode = godMode;
            v.aggroMagnet = aggro;
            v.hudDisrupted = hudDisrupt;
            v.roundDuelWins = op.roundDuelWins;
            v.roundMysteryCrates = op.roundMysteryCrates;
            v.roundMaxCrownStacks = op.roundMaxCrownStacks;
            s_.overdrive.teammateVisuals.push_back(v);
        }
    }
}

float Game::overdriveEnemySpeedFactor(const SoldierState& g) const {
    float mult = 1.0f;
    if (s_.overdrive.midWaveEvent == MidWaveEvent::TurboFever && g.type != EnemyType::CommanderVex) {
        mult *= std::max(values_->overdrive.turboSpeedFactor, 1.0f);
    }
    if (g.mini) {
        mult *= std::max(values_->overdrive.miniSpeedFactor, 1.0f);
    }
    return mult;
}

void Game::refreshAllEnemySpeeds() {
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        const SoldierState& g = s_.soldiers[i];
        SoldierInternal& intern = soldiers_[i];
        if (!g.alive || intern.free || intern.agent < 0) continue;
        float speed = values_->soldier.walkSpeed;
        if (g.type == EnemyType::Rusher) speed = intern.urgent ? values_->rusher.runSpeed : values_->rusher.walkSpeed;
        else if (g.type == EnemyType::Armored) speed = values_->armored.walkSpeed;
        else if (g.type == EnemyType::Juggernaut) speed = values_->juggernaut.walkSpeed;
        else if (g.type == EnemyType::Infiltrator) speed = intern.urgent ? values_->infiltrator.runSpeed : values_->infiltrator.walkSpeed;
        else if (g.type == EnemyType::Grenadier) speed = intern.urgent ? values_->grenadier.runSpeed : values_->grenadier.walkSpeed;
        else if (g.type == EnemyType::Sniper) speed = intern.urgent ? values_->sniperEnemy.runSpeed : values_->sniperEnemy.walkSpeed;
        else if (g.type == EnemyType::Bomber) speed = intern.urgent ? values_->bomber.runSpeed : values_->bomber.walkSpeed;
        else if (g.type == EnemyType::Shieldbearer) speed = values_->shieldbearer.walkSpeed;
        else if (g.type == EnemyType::Pyro) speed = intern.urgent ? values_->pyro.runSpeed : values_->pyro.walkSpeed;
        else if (g.type == EnemyType::Phantom) speed = intern.urgent ? values_->phantom.runSpeed : values_->phantom.walkSpeed;
        else if (g.type == EnemyType::Technician) speed = intern.urgent ? values_->technician.runSpeed : values_->technician.walkSpeed;
        else if (g.type == EnemyType::K9) speed = intern.urgent ? values_->k9.runSpeed : values_->k9.walkSpeed;
        else if (g.type == EnemyType::CommanderVex) {
            const std::uint8_t ph = (s_.vex.active && s_.vex.soldierIndex == static_cast<int>(i)) ? s_.vex.phase : 1;
            speed = vexMoveSpeedForPhase(ph);
        } else {
            speed = intern.urgent ? values_->soldier.runSpeed : values_->soldier.walkSpeed;
        }
        if (g.type != EnemyType::CommanderVex && s_.waves.phase == WavePhase::Combat &&
            s_.waves.riskActive == WaveRisk::Aggressive) {
            speed *= values_->waveRisk.aggressiveSpeedFactor;
        }
        speed *= ksJamPulseSpeedFactor(i);
        speed *= overdriveEnemySpeedFactor(g);
        navForSoldier(i).setSpeed(intern.agent, speed);
    }
}

void Game::applyOneShotFiestaToPlayers() {
    const float targetHp = static_cast<float>(std::max(values_->overdrive.oneshotPlayerHits, 1)) * 50.0f;
    auto applyOne = [&](PlayerState& p) {
        p.healthMax = targetHp;
        if (!p.dead && !p.downed && !p.bledOut) {
            p.health = targetHp;
        } else {
            p.health = std::min(p.health, targetHp);
        }
        if (p.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon) {
            p.armorMax = std::max(values_->overdrive.vexModeArmor, 50.0f);
            p.armor = std::min(p.armor, p.armorMax);
        } else {
            p.armorMax = 0.0f;
            p.armor = 0.0f;
            p.plateRatio = 0.0f;
        }
    };
    if (!coopActive_) {
        applyOne(s_.player);
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            applyOne(slots_[static_cast<std::size_t>(p)].player);
            if (p == activePlayer_) applyOne(s_.player);
        }
    }
}

void Game::applyWeaponRouletteSwap(bool initial) {
    if (!map_.waves) return;
    if (s_.player.ksJuggernaut.suitActive || s_.player.overdrive.tempWeapon != OverdriveTempWeapon::None) return;

    if (p_.downedBackupPistolActive || p_.downedAkimboDisabled) {
        endDownedPistol();
    }

    const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int curActive = std::clamp(s_.activeWeapon, 0, n - 1);
    const int slot = p_.rouletteActive ? std::clamp(p_.rouletteSlot, 0, n - 1) : curActive;
    const int oldShotNum = s_.weapon.shotNumber;
    const int oldShotNumLeft = s_.weapon.shotNumberLeft;
    const WeaponClass curKind = weapon_.weaponClass;

    p_.reloadCounterSlot[static_cast<std::size_t>(curActive)] = p_.reloadCounter;
    syncWeaponState();

    if (!p_.rouletteActive) {
        p_.savedRouletteWeapon = weapons_[static_cast<std::size_t>(slot)];
        p_.savedRouletteState = s_.weaponSlots[static_cast<std::size_t>(slot)];
        p_.savedRouletteKind = weapons_[static_cast<std::size_t>(slot)].weaponClass;
        p_.savedRouletteReloadCounter = p_.reloadCounterSlot[static_cast<std::size_t>(slot)];
        p_.rouletteActive = true;
        p_.rouletteSlot = slot;
    }

    WeaponClass nextKind = static_cast<WeaponClass>(rng_.nextInt(static_cast<std::uint32_t>(WEAPON_COUNT)));
    if (nextKind == curKind && WEAPON_COUNT > 1) {
        const int shift = 1 + static_cast<int>(rng_.nextInt(static_cast<std::uint32_t>(WEAPON_COUNT - 1)));
        nextKind = static_cast<WeaponClass>((static_cast<int>(curKind) + shift) % WEAPON_COUNT);
    }

    const std::uint32_t seed = rng_.nextInt(0x7FFFFFFEu) + 1u;
    const Build rBuild = generateRentalWeaponBuild(*values_, nextKind, seed);
    WeaponValues rw = computeWeapon(*values_, rBuild, nextKind);
    rw.reloadTime *= perk_.reloadFactor;
    rw.reloadEmpty *= perk_.reloadFactor;
    rw.sprintToFire *= perk_.sprintToFireFactor;

    weapons_[static_cast<std::size_t>(slot)] = rw;
    s_.activeWeapon = slot;
    weapon_ = rw;

    WeaponState ws = fullWeapon(slot);
    ws.reserve = -1;
    ws.reserveMax = -1;
    ws.underbarrelReserve = ws.underbarrelMag > 0 ? -1 : 0;
    ws.underbarrelReserveMax = ws.underbarrelReserve;
    ws.shotNumber = oldShotNum;
    ws.shotNumberLeft = oldShotNumLeft;
    s_.weaponSlots[static_cast<std::size_t>(slot)] = ws;
    s_.weapon = ws;
    s_.stowedWeapon = s_.weaponSlots[static_cast<std::size_t>((slot + 1) % n)];

    p_.rouletteWeaponKind = nextKind;
    p_.rouletteWeaponBuild = rBuild;
    p_.rouletteWeaponSeed = seed;
    s_.player.overdrive.rouletteSlot = static_cast<std::uint8_t>(slot);
    s_.player.overdrive.rouletteSeed = seed;
    p_.rouletteTimer = std::max(values_->overdrive.rouletteInterval, 2.0f);
    p_.rouletteKills = 0;
    p_.rouletteSwapPending = false;

    if (p_.fieldExtra.smLoadSlot == slot) {
        p_.fieldExtra.smLoadingSpecial = false;
        p_.fieldExtra.smLoadSlot = -1;
        p_.fieldExtra.smLoadKind = -1;
    }
    if (p_.fieldExtra.smSlot == slot) {
        p_.fieldExtra.smSlot = -1;
        p_.fieldExtra.smKind = -1;
        p_.fieldExtra.smRounds = 0;
        p_.fieldExtra.smMagsRemaining = 0;
        p_.fieldExtra.smLastAmmo = 0;
        p_.fieldExtra.smRefill = false;
        s_.player.fieldExtra.specialMagRounds = 0;
    }

    p_.reloadCounter = 0;
    p_.reloadCounterSlot[static_cast<std::size_t>(slot)] = 0;
    p_.reloadRem = 0.0f;
    p_.reloadDuration = 1.0f;
    p_.reloadUnderbarrel = false;
    p_.reloadWithChambered = false;
    p_.reloadWithChamberedLeft = false;
    p_.shellsLoaded = 0;
    p_.underbarrelTimer = 0.0f;
    p_.switchTarget = -1;
    p_.switchTime = 0.0f;
    p_.switchDuration = 0.0f;
    p_.switchSwapped = false;
    s_.player.swapRatio = 0.0f;
    p_.pumpTimer = -1.0f;
    p_.pumpReported = false;
    s_.weapon.pumpRatio = 0.0f;
    p_.shotTimer = p_.shotTimerLeft = 0.0f;
    p_.shotQueued = p_.shotQueuedLeft = 0;
    p_.shotInBurst = p_.shotInBurstLeft = 0;
    p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;
    p_.breathWant = false;
    s_.player.holdingBreath = false;
    s_.player.adsRatio = 0.0f;
    s_.player.knifeEquipped = false;
    s_.player.knifeStabKind = 0;

    updatePlayerBuffs();
    syncWeaponState();
    if (!initial) {
        emit(EventKind::WeaponRouletteSwap, eye());
    } else {
        emit(EventKind::WeaponDraw, eye());
    }
}

void Game::restoreWeaponRoulette() {
    if (!p_.rouletteActive) return;

    const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int slot = std::clamp(p_.rouletteSlot, 0, n - 1);
    const int oldShotNum = s_.weapon.shotNumber;
    const int oldShotNumLeft = s_.weapon.shotNumberLeft;

    const Build& origBuild = (p_.loanWeaponActive && p_.rentalWeaponSlot == slot)
                                 ? p_.loanWeaponBuild
                                 : loadout_.buildOf(p_.savedRouletteKind);
    const WeaponClass origKind = (p_.loanWeaponActive && p_.rentalWeaponSlot == slot)
                                     ? p_.loanWeaponKind
                                     : p_.savedRouletteKind;

    WeaponValues origW = computeWeapon(*values_, origBuild, origKind);
    origW.reloadTime *= perk_.reloadFactor;
    origW.reloadEmpty *= perk_.reloadFactor;
    origW.sprintToFire *= perk_.sprintToFireFactor;

    WeaponState origS = p_.savedRouletteState;
    if (origS.weaponClass != static_cast<int>(origKind) || origS.magazine <= 0) {
        weapons_[static_cast<std::size_t>(slot)] = origW;
        origS = fullWeapon(slot);
    } else {
        origS.akimbo = origW.akimbo;
        origS.magazine = origW.magazine;
        origS.ammo = std::clamp(origS.ammo, 0, origW.magazine + (origW.openBolt ? 0 : 1));
        origS.ammoLeft = origW.akimbo ? std::clamp(origS.ammoLeft, 0, origW.magazine + (origW.openBolt ? 0 : 1)) : 0;
        origS.reloading = false;
        origS.reloadRatio = 0.0f;
        origS.reloadTime = 0.0f;
        origS.chamberRatio = 0.0f;
        origS.akimboReloadMask = 0;
        origS.underbarrelActive = false;
        origS.pumpRatio = 0.0f;
        origS.laserOn = false;
        origS.bipodDeployed = false;
        origS.bipodRatio = 0.0f;
        origS.muzzleFlash = 0.0f;
        origS.muzzleFlashLeft = 0.0f;
    }
    origS.shotNumber = oldShotNum;
    origS.shotNumberLeft = oldShotNumLeft;
    p_.reloadCounterSlot[static_cast<std::size_t>(slot)] = p_.savedRouletteReloadCounter;

    if ((p_.downedBackupPistolActive || p_.downedAkimboDisabled) && slot == 1) {
        p_.savedSecondaryWeapon = origW;
        p_.savedSecondaryState = origS;
    } else {
        weapons_[static_cast<std::size_t>(slot)] = origW;
        s_.weaponSlots[static_cast<std::size_t>(slot)] = origS;
        if (s_.activeWeapon == slot) {
            weapon_ = origW;
            s_.weapon = origS;
            p_.reloadCounter = p_.savedRouletteReloadCounter;
            p_.reloadRem = 0.0f;
            p_.shotTimer = p_.shotTimerLeft = 0.0f;
            p_.shotQueued = p_.shotQueuedLeft = 0;
            p_.shotInBurst = p_.shotInBurstLeft = 0;
        }
    }

    p_.rouletteActive = false;
    p_.rouletteSlot = 0;
    p_.rouletteWeaponSeed = 0;
    p_.rouletteWeaponBuild = Build{};
    p_.rouletteTimer = 0.0f;
    p_.rouletteKills = 0;
    p_.rouletteSwapPending = false;
    s_.player.overdrive.rouletteSlot = 0;
    s_.player.overdrive.rouletteSeed = 0;
    updatePlayerBuffs();
    syncWeaponState();
}

void Game::restoreAllWeaponRoulettes() {
    if (!coopActive_) {
        restoreWeaponRoulette();
        return;
    }
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
        const PlayerContextScope ctx(*this, p);
        restoreWeaponRoulette();
    }
}

void Game::startOverdriveWave(int waveNumber) {
    if (map_.fortress) return;
    endOverdriveWave(false);
    if (!s_.overdrive.active) return;

    if (waveNumber > values_->overdrive.fromWave) {
        ProgressEvent pe;
        pe.kind = ProgressEvent::Kind::OverdriveWave;
        pe.wave = waveNumber;
        pe.player = coopActive_ ? -1 : 0;
        progress_.push_back(pe);
    }

    const OverdriveValues& od = values_->overdrive;
    const bool bossWave = isBossWave(waveNumber);
    std::vector<ChaosMutator> candidates;
    for (int i = 1; i <= CHAOS_MUTATOR_COUNT; ++i) {
        const ChaosMutator m = static_cast<ChaosMutator>(i);
        if (bossWave && !mutatorAllowedOnBossWave(m)) continue;
        candidates.push_back(m);
    }

    ChaosMutator m0 = ChaosMutator::None;
    ChaosMutator m1 = ChaosMutator::None;
    if (dictatorMutatorPending_ != ChaosMutator::None &&
        (!bossWave || mutatorAllowedOnBossWave(dictatorMutatorPending_))) {
        m0 = dictatorMutatorPending_;
    }
    dictatorMutatorPending_ = ChaosMutator::None;
    if (!candidates.empty()) {
        if (m0 == ChaosMutator::None) {
            m0 = candidates[rng_.nextInt(static_cast<std::uint32_t>(candidates.size()))];
        }
        if (waveNumber >= od.doubleMutatorFromWave) {
            std::vector<ChaosMutator> second;
            for (ChaosMutator c : candidates) {
                if (mutatorsCompatible(m0, c)) second.push_back(c);
            }
            if (!second.empty()) {
                m1 = second[rng_.nextInt(static_cast<std::uint32_t>(second.size()))];
            }
        }
    }
    s_.overdrive.mutators = {m0, m1};

    if (hasChaosMutator(s_.overdrive, ChaosMutator::ToxicFog)) {
        toxicFogGraceRem_ = std::max(od.toxicFogGrace, 0.0f);
    }
    if (hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta)) {
        applyOneShotFiestaToPlayers();
    }
    if (hasChaosMutator(s_.overdrive, ChaosMutator::ArtilleryPanic)) {
        artilleryTimer_ = std::max(od.artilleryInterval, 1.0f);
    }
    if (hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette)) {
        if (!coopActive_) {
            applyWeaponRouletteSwap(true);
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
                const PlayerContextScope ctx(*this, p);
                applyWeaponRouletteSwap(true);
            }
        }
    }

    if (hasAnyChaosMutator(s_.overdrive)) {
        emit(EventKind::ChaosMutatorAnnounce, s_.player.pos, static_cast<float>(waveNumber));
        events_.back().value = static_cast<int>(m0) | (static_cast<int>(m1) << 8);
        if (coopActive_) events_.back().player = -1;
    }

    // Stagger Overdrive mechanics wave-by-wave after the Wave 7 vote:
    // +1 (W8): Chaos Mutator, +2 (W9): Mid-Wave Events, +3 (W10): Mystery Crates, +4 (W11): 30s Duels.
    const int odStep = waveNumber - od.fromWave;
    if (odStep >= 2) {
        midWaveEventsRemaining_ = (waveNumber >= od.doubleMutatorFromWave) ? (1 + static_cast<int>(rng_.nextInt(2))) : 1;
        midWaveScheduleTimer_ = rng_.range(8.0f, 15.0f);
    } else {
        midWaveEventsRemaining_ = 0;
        midWaveScheduleTimer_ = -1.0f;
    }
    lastMidWaveEvent_ = MidWaveEvent::None;

    if (odStep >= 3) {
        const int minEvery = std::max(od.crateEveryMin, 1);
        const int maxEvery = std::max(od.crateEveryMax, minEvery);
        if (nextCrateWave_ <= 0) {
            nextCrateWave_ = waveNumber;
        }
        if (waveNumber >= nextCrateWave_) {
            crateScheduledForWave_ = true;
            crateSpawnTimer_ = rng_.range(6.0f, 11.5f);
            nextCrateWave_ = waveNumber + minEvery + static_cast<int>(rng_.nextInt(static_cast<std::uint32_t>(maxEvery - minEvery + 1)));
        }
    }
    if (odStep >= 4) {
        duelScheduledForWave_ = true;
        duelScheduleTimer_ = rng_.range(12.0f, 18.0f);
    } else {
        duelScheduledForWave_ = false;
        duelScheduleTimer_ = -1.0f;
    }
    if (!coopActive_) {
        if (p_.killTaxWavesRem > 0) s_.player.overdrive.killTaxActive = true;
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            sl.player.overdrive.killTaxActive = (sl.internal.killTaxWavesRem > 0);
            if (p == activePlayer_) s_.player.overdrive.killTaxActive = sl.player.overdrive.killTaxActive;
        }
    }
    refreshOverdriveTeammateVisuals();
}

void Game::endOverdriveWave(bool advanceWave) {
    if (s_.overdrive.duelActive) {
        finishDuel();
    }
    duelScheduledForWave_ = false;
    duelScheduleTimer_ = -1.0f;
    const bool hadOneShot = hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta);
    restoreAllOverdriveTempWeapons(true);
    restoreAllWeaponRoulettes();
    s_.overdrive.mutators = {ChaosMutator::None, ChaosMutator::None};
    s_.overdrive.crateActive = false;
    s_.overdrive.crateOpening = false;
    s_.overdrive.crateOpener = -1;
    s_.overdrive.crateRouletteRemaining = 0.0f;
    s_.overdrive.crateOutcome = MysteryOutcome::None;
    crateScheduledForWave_ = false;
    crateSpawnTimer_ = -1.0f;
    crateRouletteTickIdx_ = 0;
    if (s_.overdrive.midWaveEvent != MidWaveEvent::None) {
        endMidWaveEvent();
    }
    miniQueue_.clear();
    miniSpawnTimer_ = 0.0f;
    midWaveScheduleTimer_ = -1.0f;
    midWaveEventsRemaining_ = 0;
    artilleryTimer_ = 0.0f;
    toxicFogGraceRem_ = 0.0f;
    std::erase_if(s_.mortarTargets, [](const MortarTarget& mt) { return mt.owner == -2; });

    auto resetPlayerTransient = [&](PlayerState& ps, PlayerInternal& pi, const PerkEffect& pk) {
        pi.toxicFogAccum = 0.0f;
        pi.bloodlustSpeedRem = 0.0f;
        pi.oneShotGraceRem = 0.0f;
        if (advanceWave && pi.killTaxWavesRem > 0) {
            --pi.killTaxWavesRem;
        }
        ps.overdrive.killTaxActive = (pi.killTaxWavesRem > 0);
        if (hadOneShot && map_.waves) {
            const float hpFactor = s_.waves.hardcore ? values_->hardcore.playerHpFactor : 1.0f;
            const float armorFactor = s_.waves.hardcore ? values_->hardcore.playerArmorFactor : 1.0f;
            ps.healthMax = std::max(values_->player.maxHealth * hpFactor, 1.0f);
            ps.health = std::min(ps.health, ps.healthMax);
            const ArmorValues& av = values_->armor;
            ps.armorMax = static_cast<float>(av.plates + pk.vestPlates) * av.pointsPerPlate * armorFactor;
            if (ps.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon) {
                ps.armorMax += std::max(values_->overdrive.vexModeArmor, 50.0f);
            }
        }
    };
    if (!coopActive_) {
        resetPlayerTransient(s_.player, p_, perk_);
        updatePlayerBuffs();
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            const PlayerContextScope ctx(*this, p);
            resetPlayerTransient(s_.player, p_, perk_);
            updatePlayerBuffs();
        }
    }
    refreshOverdriveTeammateVisuals();
}

void Game::startMidWaveEvent(MidWaveEvent ev, EnemyType forcedMiniType) {
    if (ev == MidWaveEvent::None) {
        endMidWaveEvent();
        return;
    }
    const OverdriveValues& od = values_->overdrive;
    if (s_.overdrive.midWaveEvent == MidWaveEvent::MiniInvasion && !miniQueue_.empty()) {
        const int leftover = static_cast<int>(miniQueue_.size());
        s_.waves.left = std::max(s_.waves.left - leftover, livingSoldiers());
        s_.waves.total = std::max(s_.waves.total - leftover, s_.waves.left);
        miniQueue_.clear();
    }

    s_.overdrive.midWaveEvent = ev;
    lastMidWaveEvent_ = ev;
    switch (ev) {
    case MidWaveEvent::OverchargeFever:
        s_.overdrive.midWaveRemaining = std::max(od.overchargeDuration, 1.0f);
        break;
    case MidWaveEvent::TurboFever:
        s_.overdrive.midWaveRemaining = std::max(od.turboDuration, 1.0f);
        break;
    case MidWaveEvent::MiniInvasion: {
        s_.overdrive.midWaveRemaining = std::max(od.miniDuration, 1.0f);
        const EnemyType mType = (forcedMiniType == EnemyType::Juggernaut || forcedMiniType == EnemyType::Bomber)
                                    ? forcedMiniType
                                    : (rng_.nextInt(2) == 0 ? EnemyType::Juggernaut : EnemyType::Bomber);
        const int count = std::max(od.miniCount, 1);
        miniQueue_.assign(static_cast<std::size_t>(count), mType);
        s_.waves.total += count;
        s_.waves.left += count;
        miniSpawnTimer_ = 0.0f;
        break;
    }
    case MidWaveEvent::None:
        break;
    }

    refreshAllEnemySpeeds();
    if (!coopActive_) {
        updatePlayerBuffs();
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            const PlayerContextScope ctx(*this, p);
            updatePlayerBuffs();
        }
    }

    emit(EventKind::MidWaveEventStart, s_.player.pos, s_.overdrive.midWaveRemaining);
    events_.back().value = static_cast<int>(ev);
    if (coopActive_) events_.back().player = -1;
}

void Game::endMidWaveEvent() {
    const MidWaveEvent oldEv = s_.overdrive.midWaveEvent;
    if (oldEv == MidWaveEvent::None) return;

    if (oldEv == MidWaveEvent::MiniInvasion && !miniQueue_.empty()) {
        const int unspawned = static_cast<int>(miniQueue_.size());
        const int living = livingSoldiers();
        s_.waves.left = std::max(s_.waves.left - unspawned, living);
        s_.waves.total = std::max(s_.waves.total - unspawned, s_.waves.left);
        miniQueue_.clear();
    }

    s_.overdrive.midWaveEvent = MidWaveEvent::None;
    s_.overdrive.midWaveRemaining = 0.0f;
    refreshAllEnemySpeeds();
    if (!coopActive_) {
        updatePlayerBuffs();
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            const PlayerContextScope ctx(*this, p);
            updatePlayerBuffs();
        }
    }

    emit(EventKind::MidWaveEventEnd, s_.player.pos, 1.0f);
    events_.back().value = static_cast<int>(oldEv);
    if (coopActive_) events_.back().player = -1;
}

void Game::updateOverdrivePlayerTick() {
    if (map_.fortress) return;
    p_.bloodlustSpeedRem = std::max(p_.bloodlustSpeedRem - DT, 0.0f);
    p_.oneShotGraceRem = std::max(p_.oneShotGraceRem - DT, 0.0f);
    p_.chainLightningArcsTick = 0;
    p_.emergencyNukeCooldown = std::max(p_.emergencyNukeCooldown - DT, 0.0f);
    p_.kamikazeReloadCooldown = std::max(p_.kamikazeReloadCooldown - DT, 0.0f);
    p_.fireTrailCooldown = std::max(p_.fireTrailCooldown - DT, 0.0f);
    if (p_.endlessRushRem > 0.0f) {
        p_.endlessRushRem = std::max(p_.endlessRushRem - DT, 0.0f);
        if (p_.endlessRushRem <= 0.0f) {
            p_.endlessRushStacks = 0;
        }
    }
    flushEndlessRushRefill();
    if (!s_.overdrive.evacVoteActive) {
        tickRunUpgradePrompt(activePlayer_);
        tickDictatorPrompt(activePlayer_);
        if (s_.player.overdrive.promptKind == OverdrivePromptKind::None) {
            while (p_.upgradePromptsQueued > 0) {
                --p_.upgradePromptsQueued;
                if (offerRunUpgradeDraftForActivePlayer(activePlayer_)) break;
            }
            if (s_.player.overdrive.promptKind == OverdrivePromptKind::None && p_.dictatorPromptQueued) {
                offerDictatorPromptForActivePlayer(activePlayer_);
            }
        }
    }

    bool refreshVisuals = false;
    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.godModeRemaining > 0.0f) {
        op.godModeRemaining = std::max(op.godModeRemaining - DT, 0.0f);
        if (op.godModeRemaining <= 0.0f) refreshVisuals = true;
    }
    if (op.hudDisruptRemaining > 0.0f) {
        op.hudDisruptRemaining = std::max(op.hudDisruptRemaining - DT, 0.0f);
        if (op.hudDisruptRemaining <= 0.0f) refreshVisuals = true;
    }
    if (op.aggroMagnetRemaining > 0.0f) {
        op.aggroMagnetRemaining = std::max(op.aggroMagnetRemaining - DT, 0.0f);
        if (op.aggroMagnetRemaining <= 0.0f) refreshVisuals = true;
    }
    if (op.tempWeapon != OverdriveTempWeapon::None) {
        if (s_.player.dead || s_.player.bledOut) {
            restoreOverdriveTempWeapon();
        } else if (op.tempWeaponRemaining > 0.0f) {
            op.tempWeaponRemaining = std::max(op.tempWeaponRemaining - DT, 0.0f);
            if (op.tempWeaponRemaining <= 0.0f) {
                restoreOverdriveTempWeapon();
            }
        }
    }
    if (refreshVisuals) {
        updatePlayerBuffs();
        refreshOverdriveTeammateVisuals();
    }

    if (p_.clownSurvivorRem > 0.0f) {
        if (s_.player.dead || s_.player.downed || s_.player.bledOut) {
            p_.clownSurvivorRem = 0.0f;
        } else {
            p_.clownSurvivorRem = std::max(p_.clownSurvivorRem - DT, 0.0f);
            if (p_.clownSurvivorRem <= 0.0f) {
                awardMedal(Medal::ClownSurvivor);
            }
        }
    }

    if (!map_.waves || s_.waves.phase != WavePhase::Combat || s_.overdrive.evacActive) return;

    const OverdriveValues& od = values_->overdrive;
    PlayerState& p = s_.player;

    // v3.0 M4: Fire Trail (Hot Wheels) drops burning ground patches while sliding or sprinting.
    if (const int ftTier = upgradeTier(RunUpgrade::FireTrail); ftTier > 0 && !p.dead && !p.downed && !p.bledOut &&
        p.onGround && (p.sliding || p.sprintRatio > 0.55f) && length(horizontal(p.moving)) > 2.0f &&
        p_.fireTrailCooldown <= 0.0f) {
        const Vec3 flatDir = normalized(horizontal(p.moving));
        Vec3 trailPos = p.pos - flatDir * 0.65f;
        const RayHit ground = physics_.raycast(trailPos + Vec3{0.0f, 1.0f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 3.5f);
        if (ground.hit) trailPos = ground.pos;
        const float rad = ftTier == 1 ? 1.15f : (ftTier == 2 ? 1.45f : 1.80f);
        const float dur = ftTier == 1 ? od.fireTrailDurationT1 : (ftTier == 2 ? od.fireTrailDurationT2 : od.fireTrailDurationT3);
        const float dps = ftTier == 1 ? od.fireTrailDpsT1 : (ftTier == 2 ? od.fireTrailDpsT2 : od.fireTrailDpsT3);
        spawnFireZoneWithValues(trailPos, static_cast<std::int8_t>(std::max(activePlayer_, 0)), rad, dur, dps, true);
        p_.fireTrailCooldown = p.sliding ? 0.24f : 0.36f;
    }

    if (hasChaosMutator(s_.overdrive, ChaosMutator::ToxicFog) && toxicFogGraceRem_ <= 0.0f &&
        !p.dead && !p.downed && !p.bledOut) {
        if (p.pos.y < od.toxicFogHeight) {
            p_.toxicFogAccum += DT;
            while (p_.toxicFogAccum >= 0.25f) {
                p_.toxicFogAccum -= 0.25f;
                const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::ToxicFog, EnemyType::Soldier});
                damagePlayer(std::max(od.toxicFogDps, 0.0f) * 0.25f, p.pos);
            }
        } else {
            p_.toxicFogAccum = 0.0f;
        }
    }

    if (hasChaosMutator(s_.overdrive, ChaosMutator::Bloodlust) && s_.waves.sinceWaveStart >= 2.0f &&
        !p.dead && !p.downed && !p.bledOut && !invulnerable_ && !fieldNewDamageShield() &&
        p.overdrive.godModeRemaining <= 0.0f) {
        const float reviveFactor =
            (p.reviveShieldRemaining > 0.0f) ? std::clamp(values_->coop.reviveShieldFactor, 0.0f, 1.0f) : 1.0f;
        const float drain = std::max(od.bloodlustDrainDps, 0.0f) * DT * reviveFactor;
        if (drain > 0.0f) {
            if (p.ksJuggernaut.suitActive) {
                // Drain Juggernaut Suit armor at the normal Bloodlust rate without 60 Hz damagePlayer/hit-arrow spam.
                const float armorBefore = p.armor + p.ksJuggernaut.armor;
                const float hpBefore = p.health;
                const float suitLoss = std::min(p.ksJuggernaut.armor, drain);
                p.ksJuggernaut.armor -= suitLoss;
                s_.hud.damageTaken += suitLoss;
                p_.waveDamageTaken = true;
                recordPlayerDamageLog({DownedCause::Bloodlust, EnemyType::Soldier}, suitLoss, suitLoss, 0.0f,
                                      armorBefore, p.armor + p.ksJuggernaut.armor, hpBefore, p.health, false, true);
                if (p.ksJuggernaut.armor <= 0.5f) {
                    ksJuggernautDamage(1.0f);
                }
            } else {
                const float armorBefore = p.armor;
                const float hpBefore = p.health;
                const float loss = std::min(p.health, drain);
                p.health -= loss;
                s_.hud.damageTaken += loss;
                p_.waveDamageTaken = true;
                if (p.health <= 0.0f) {
                    p.health = 0.01f;
                    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::Bloodlust, EnemyType::Soldier});
                    damagePlayer(1.0f, p.pos);
                } else {
                    recordPlayerDamageLog({DownedCause::Bloodlust, EnemyType::Soldier}, loss, 0.0f, loss,
                                          armorBefore, p.armor, hpBefore, p.health, false, true);
                }
            }
        }
    }

    if (hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette) && !p.dead && !p.downed && !p.bledOut &&
        !p.ksJuggernaut.suitActive && p.overdrive.tempWeapon == OverdriveTempWeapon::None) {
        if (!p_.rouletteActive) {
            applyWeaponRouletteSwap(true);
        } else if (p_.rouletteSwapPending) {
            p_.rouletteSwapPending = false;
            applyWeaponRouletteSwap(false);
        } else {
            p_.rouletteTimer -= DT;
            if (p_.rouletteTimer <= 0.0f) {
                applyWeaponRouletteSwap(false);
            }
        }
    }
}

void Game::updateOverdriveWorldTick() {
    if (!map_.waves || map_.fortress || s_.waves.phase != WavePhase::Combat || s_.overdrive.evacActive || wavesPaused_) return;
    const OverdriveValues& od = values_->overdrive;
    updateMysteryCrateWorldTick();
    updateDuelWorldTick();

    // 1. Artillery Panic: red warning circles every 4s damaging both players and enemies equally.
    if (hasChaosMutator(s_.overdrive, ChaosMutator::ArtilleryPanic)) {
        artilleryTimer_ -= DT;
        if (artilleryTimer_ <= 0.0f) {
            artilleryTimer_ += std::max(od.artilleryInterval, 1.0f);
            const int salvoCount = (coopActive_ && coopPlayerCount() >= 3) ? 2 : 1;
            for (int k = 0; k < salvoCount && s_.mortarTargets.size() < 8; ++k) {
                std::vector<Vec3> anchors;
                if (!coopActive_) {
                    if (!s_.player.dead) anchors.push_back(s_.player.pos);
                } else {
                    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                        if (isPlayerTargetable(p)) anchors.push_back(slots_[static_cast<std::size_t>(p)].player.pos);
                    }
                }
                std::vector<Vec3> enemyAnchors;
                for (const SoldierState& g : s_.soldiers) {
                    if (g.alive && g.type != EnemyType::CommanderVex) enemyAnchors.push_back(g.figure.pos);
                }

                Vec3 target = map_.playerSpawn;
                const bool aimPlayer = enemyAnchors.empty() || (!anchors.empty() && rng_.unit() < 0.65f);
                if (aimPlayer && !anchors.empty()) {
                    const Vec3 anchor = anchors[rng_.nextInt(static_cast<std::uint32_t>(anchors.size()))];
                    const float ang = rng_.range(0.0f, 2.0f * PI);
                    const float dist = rng_.range(2.2f, 9.0f);
                    target = anchor + Vec3{std::cos(ang) * dist, 0.0f, std::sin(ang) * dist};
                } else if (!enemyAnchors.empty()) {
                    const Vec3 anchor = enemyAnchors[rng_.nextInt(static_cast<std::uint32_t>(enemyAnchors.size()))];
                    const float ang = rng_.range(0.0f, 2.0f * PI);
                    const float dist = rng_.range(0.5f, 4.0f);
                    target = anchor + Vec3{std::cos(ang) * dist, 0.0f, std::sin(ang) * dist};
                }

                if (nav_.ready()) {
                    if (const auto snapped = nav_.nearestPoint(target, 6.0f, false, false)) {
                        target = *snapped;
                    }
                }
                const RayHit ground = physics_.raycast(target + Vec3{0.0f, 2.5f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 8.0f);
                if (ground.hit) target.y = ground.pos.y;

                MortarTarget mt;
                mt.pos = target;
                mt.remaining = std::max(od.artilleryWarning, 0.5f);
                mt.duration = mt.remaining;
                mt.radius = std::max(od.artilleryRadius, 2.0f);
                mt.owner = -2;
                s_.mortarTargets.push_back(mt);
            }
        }
    }

    // 2. Mid-Wave Events (Overcharge Fever, Turbo Fever, Mini-Invasion)
    if (s_.overdrive.midWaveEvent != MidWaveEvent::None) {
        const float prev = s_.overdrive.midWaveRemaining;
        s_.overdrive.midWaveRemaining = std::max(prev - DT, 0.0f);
        if (prev > 3.0f && s_.overdrive.midWaveRemaining <= 3.0f) {
            emit(EventKind::MidWaveEventWarning, s_.player.pos, s_.overdrive.midWaveRemaining);
            events_.back().value = static_cast<int>(s_.overdrive.midWaveEvent);
            if (coopActive_) events_.back().player = -1;
        }
        if (s_.overdrive.midWaveEvent == MidWaveEvent::MiniInvasion) {
            miniSpawnTimer_ = std::max(miniSpawnTimer_ - DT, -0.45f);
            int living = livingSoldiers();
            while (!miniQueue_.empty() && living < maxSimultaneousEnemies() && miniSpawnTimer_ <= 0.0f) {
                if (!spawnMiniEnemyInWave(miniQueue_.back())) break;
                miniQueue_.pop_back();
                miniSpawnTimer_ += 0.45f;
                ++living;
            }
        }
        if (s_.overdrive.midWaveRemaining <= 0.0f) {
            endMidWaveEvent();
            if (midWaveEventsRemaining_ > 0) {
                midWaveScheduleTimer_ = rng_.range(9.0f, 15.0f);
            }
        }
    } else if (s_.overdrive.active && midWaveEventsRemaining_ > 0 && !bossAnnouncementActive_) {
        midWaveScheduleTimer_ -= DT;
        if (midWaveScheduleTimer_ <= 0.0f && s_.waves.left > 0) {
            std::vector<MidWaveEvent> pool;
            for (int e = 1; e <= MID_WAVE_EVENT_COUNT; ++e) {
                const MidWaveEvent cand = static_cast<MidWaveEvent>(e);
                if (cand != lastMidWaveEvent_) pool.push_back(cand);
            }
            if (pool.empty()) pool.push_back(MidWaveEvent::OverchargeFever);
            const MidWaveEvent chosen = pool[rng_.nextInt(static_cast<std::uint32_t>(pool.size()))];
            --midWaveEventsRemaining_;
            startMidWaveEvent(chosen);
        }
    }
}

int Game::occupyMiniSlot(EnemyType type, Vec3 pos, float facing) {
    const int idx = occupySlot(type, pos, facing);
    if (idx < 0) return -1;
    SoldierState& g = s_.soldiers[static_cast<std::size_t>(idx)];
    SoldierInternal& intern = soldiers_[static_cast<std::size_t>(idx)];
    g.mini = true;
    g.figure.scale = std::clamp(values_->overdrive.miniScale, 0.35f, 0.85f);
    if (type == EnemyType::Bomber) {
        g.health = std::max(g.health * 0.25f, 18.0f);
    } else {
        g.health = std::max(g.health * 0.35f, 25.0f);
    }
    g.maxHealth = g.health;
    intern.maxHealth = g.health;
    if (intern.helmetRem > 0.0f) {
        intern.helmetRem *= 0.5f;
        intern.helmetMax *= 0.5f;
        g.helmetHpFraction =
            (g.helmet && intern.helmetMax > 0.0f) ? std::clamp(intern.helmetRem / intern.helmetMax, 0.0f, 1.0f) : 0.0f;
    }
    refreshAllEnemySpeeds();
    return idx;
}

void Game::triggerChainReactionExplosion(Vec3 pos, std::size_t /*victimId*/) {
    if (chainReactionDepth_ >= 3) return;
    struct DepthGuard {
        int& d;
        explicit DepthGuard(int& v) : d(v) { ++d; }
        ~DepthGuard() { --d; }
    };
    const DepthGuard guard(chainReactionDepth_);
    const OverdriveValues& od = values_->overdrive;
    const float rad = std::max(od.chainRadius, 1.5f) * (chainReactionDepth_ == 1 ? 1.0f : 0.80f);
    const float dmg = std::max(od.chainDamage, 20.0f) * (chainReactionDepth_ == 1 ? 1.0f : 0.85f);

    emit(EventKind::ChainReactionBlast, pos, rad);
    const std::size_t evStart = events_.size();
    const DamageSource prevSource = source_;
    const bool prevDirect = explosionDirect_;
    source_ = {KillSource::Other, -1};
    explode(pos + Vec3{0.0f, 0.1f, 0.0f}, rad, dmg, /*selfDamageFactor=*/0.0f, /*spareEnemies=*/false);
    source_ = prevSource;
    explosionDirect_ = prevDirect;
    for (std::size_t k = evStart; k < events_.size(); ++k) {
        if (events_[k].kind == EventKind::Explosion) {
            events_[k].value = EXPLOSION_CHAIN_REACTION;
            break;
        }
    }
}

} // namespace milly
