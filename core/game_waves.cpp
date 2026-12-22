// Wave mode flow (M3, PLAN.md section 2 and "Wave mode specifications"):
// Prep -> Wave 1 -> Pause (Refill) -> Wave 2 -> ... until the player dies.
// Each wave has more enemies and more specialists. Enemies spawn at the gates,
// never in line of sight and never too close to the player.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace game_helpers;

namespace {

// Collects all currently active spawn gates: the base perimeter airlocks plus any unlocked
// high-risk sector Basalt siege breaches (Sectors C & D when sectorUnlockedMask bit 2/3 is set).
std::vector<Vec3> collectActiveSpawnGates(const Map& map, std::uint8_t sectorUnlockedMask) {
    std::vector<Vec3> gates = map.entrances;
    for (const SectorDef& sec : map.sectors) {
        if (!sec.hasBreach || sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
        if ((sectorUnlockedMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u) {
            gates.push_back(sec.breachSpawn);
        }
    }
    return gates;
}

} // namespace

void Game::prepareWaves() {
    // Navigation from map; barrels stand in the way.
    std::vector<Block> blocks = map_.blocks;
    for (const Vec3& barrel : map_.barrels) {
        Block b;
        b.center = barrel + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f};
        b.size = {2.0f * BARREL_RADIUS, BARREL_HEIGHT, 2.0f * BARREL_RADIUS};
        blocks.push_back(b);
    }
    if (nav_.build(blocks, {}, nullptr, map_.climbLinks, map_.buildings, map_.sectors)) {
        nav_.removeIslands(map_.playerSpawn);
    }
    NavParams vexDims;
    vexDims.radius = 2.0f; // ~2.0 m clearance from all walls, buildings, containers, fences, tanks
    vexDims.height = 6.9f; // does not fit through doors (2.3 m), hall gates (5.0 m), ceilings, or pipe bridge
    vexDims.stepHeight = 0.6f;
    vexDims.climbEnabled = false;
    if (navVex_.build(blocks, vexDims, nullptr, {}, map_.buildings, map_.sectors)) {
        navVex_.removeIslands(map_.playerSpawn);
    }
    computeCovers();
    computeSniperPoints();
    placeBarrels();

    equip();
    s_.player.fieldCharge = std::clamp(values_->field.startCharge, 0.0f, 1.0f);

    enemyGrenadeTimer_ = values_->enemyGrenade.globalInterval; // first enemy grenade may come immediately
    s_.waves = WaveState{};
    s_.waves.phase = WavePhase::Prep;
    s_.waves.remaining = values_->waves.prepTime;
    resetOverdriveState();
}

// Equipment at the start of the round (with loadout perks, M4b).
void Game::equip() {
    PlayerState& p = s_.player;
    const ArmorValues& a = values_->armor;
    const float armorFactor = s_.waves.hardcore ? values_->hardcore.playerArmorFactor : 1.0f;
    p.armorMax = static_cast<float>(a.plates + perk_.vestPlates) * a.pointsPerPlate * armorFactor;
    p.armor = p.armorMax;
    p.sparePlates = a.startSparePlates;
    p.fragGrenades = values_->handGrenade.fragCount + perk_.fragGrenades;
    p.tacticalGrenades = values_->handGrenade.tacticalCount + perk_.tacticalGrenades;
}

int Game::maxSimultaneousEnemies() const {
    const WaveValues& w = values_->waves;
    const int wave = s_.waves.wave;
    if (!map_.fortress) {
        // Classic Wave Mode: original 12 -> 24 late pacing (+4 per extra co-op player).
        const int base = wave >= w.lateFromWave ? w.maxActiveLate : w.maxActive;
        if (!coopActive_) return base;
        const int extra = std::max(coopPlayerCount() - 1, 0) * 4;
        return std::min(base + extra, 56);
    }
    const bool coop = coopActive_ && coopPlayerCount() > 1;
    int cap = 0;
    if (wave >= w.lateFromWave) {
        cap = coop ? std::max(w.maxActiveLateCoop, 64) : std::max(w.maxActiveLateSolo, 54);
    } else if (wave >= w.midFromWave) {
        cap = coop ? std::max(w.maxActiveMidCoop, 48) : std::max(w.maxActiveMidSolo, 38);
    } else {
        cap = coop ? std::max(w.maxActiveEarlyCoop, 32) : std::max(w.maxActiveEarlySolo, 24);
    }
    if (coop) {
        const int extra = std::max(coopPlayerCount() - 2, 0) * 3;
        cap = std::min(cap + extra, 64);
    } else if (w.maxActive > w.maxActiveEarlySolo) {
        // Programmatic test override of legacy maxActive (e.g. maxActive = 64 to spawn entire wave at once).
        return std::max(cap, w.maxActive);
    }
    return std::clamp(cap, 1, 64);
}

bool Game::isBossWave(int wave) const {
    const BossWaveValues& bw = values_->bossWave;
    if (map_.fortress) {
        const int vWave = std::max(values_->fortress.victoryWave, 1);
        return wave >= vWave && (wave - vWave) % std::max(bw.everyWaves, 1) == 0;
    }
    return bw.fromWave > 0 && wave >= bw.fromWave && (wave - bw.fromWave) % std::max(bw.everyWaves, 1) == 0;
}

void Game::startWave(int number) {
    if (!map_.waves) return;
    startWaveInternal(std::max(number, 1));
}

void Game::stopWaves() {
    s_.waves.phase = WavePhase::Off;
    s_.waves.riskOffer = WaveRisk::None;
    s_.waves.riskActive = WaveRisk::None;
    s_.waves.riskAccepted = false;
    s_.waves.riskVotesMask = 0;
    s_.waves.specialPreview = SpecialWave::None;
    s_.waves.specialActive = SpecialWave::None;
    s_.waves.contractKind = MiniContractKind::None;
    s_.waves.contractActive = false;
    s_.waves.contractCompleted = false;
    s_.waves.contractTargetIndex = -1;
    s_.waves.contractRemaining = 0.0f;
    s_.waves.contractDuration = 0.0f;
    s_.waves.contractProgress = 0.0f;
    s_.waves.uavRemaining = 0.0f;
    s_.waves.bossBlackoutRemaining = 0.0f;
    s_.waves.paused = false;
    wavesPaused_ = false;
    objectiveWaitTimer_ = 0.0f;
    objectiveStartedForWave_ = false;
    clearWaveDamageLogs();
    queue_.clear();
    s_.mortarTargets.clear();
    resetVexState();
    endOverdriveWave();
    resetOverdriveState();
    removeAllSentries();
    std::erase_if(s_.worldObjects, [](const WorldObject& o) { return o.kind == WorldObjectKind::SupplyCrate; });
}

void Game::testSetWaveBreakWithRisk(int wave, WaveRisk risk, bool activated, float protectionRemaining) {
    if (!map_.waves) return;
    queue_.clear();
    WaveState& ws = s_.waves;
    ws.wave = std::max(wave, 1);
    if (activated) {
        ws.phase = WavePhase::Combat;
        ws.total = 12;
        ws.left = 9;
        ws.remaining = 0.0f;
        ws.sinceWaveStart = 6.0f;
        ws.riskOffer = WaveRisk::None;
        ws.riskActive = risk;
        ws.riskAccepted = false;
        ws.riskVotesMask = 0;
    } else {
        ws.phase = WavePhase::Break;
        ws.remaining = std::max(values_->waves.intermission - 3.0f, 8.0f);
        ws.sinceWaveStart = 6.0f;
        ws.riskOffer = risk;
        ws.riskActive = WaveRisk::None;
        ws.riskAccepted = false;
        ws.riskVotesMask = 0;
        updateWaveRiskThreshold();
    }
    if (protectionRemaining > 0.0f) {
        s_.player.reviveShieldRemaining = protectionRemaining;
    }
}

void Game::updateWaveRiskThreshold() {
    WaveState& ws = s_.waves;
    if (!coopActive_) {
        ws.riskVotesMask = static_cast<std::uint16_t>(ws.riskVotesMask & 0x01u);
        ws.riskRequired = 1;
        if (ws.phase == WavePhase::Break && ws.riskOffer != WaveRisk::None && !ws.riskAccepted &&
            (ws.riskVotesMask & 0x01u) != 0) {
            ws.riskAccepted = true;
            emit(EventKind::WaveRiskActive, s_.player.pos, static_cast<float>(ws.riskOffer));
            events_.back().value = static_cast<int>(ws.riskOffer);
        }
        return;
    }
    std::uint16_t occupiedMask = 0;
    int votes = 0;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (slots_[static_cast<std::size_t>(p)].occupied) {
            const std::uint16_t bit = static_cast<std::uint16_t>(1u << p);
            occupiedMask = static_cast<std::uint16_t>(occupiedMask | bit);
            if ((ws.riskVotesMask & bit) != 0) ++votes;
        }
    }
    ws.riskVotesMask = static_cast<std::uint16_t>(ws.riskVotesMask & occupiedMask);
    // Majority vote (> 50%): 1->1, 2->2, 3->2, 4->3, ..., 10->6 (Ammar, 28.11.2026)
    const int playerCount = std::max(1, coopPlayerCount());
    const int required = (playerCount / 2) + 1;
    ws.riskRequired = static_cast<std::uint8_t>(required);
    if (ws.phase == WavePhase::Break && ws.riskOffer != WaveRisk::None && !ws.riskAccepted &&
        votes >= required) {
        ws.riskAccepted = true;
        emit(EventKind::WaveRiskActive, s_.player.pos, static_cast<float>(ws.riskOffer));
        events_.back().value = static_cast<int>(ws.riskOffer);
        events_.back().player = -1;
    }
}

float Game::waveRiskXpBonus() const {
    if (!map_.waves || s_.waves.phase != WavePhase::Combat) return 0.0f;
    const WaveRiskValues& r = values_->waveRisk;
    switch (s_.waves.riskActive) {
    case WaveRisk::MoreSpecialists: return std::max(r.specialistsXpBonus, 0.0f);
    case WaveRisk::Aggressive: return std::max(r.aggressiveXpBonus, 0.0f);
    case WaveRisk::NoRegen: return std::max(r.noRegenXpBonus, 0.0f);
    case WaveRisk::None: break;
    }
    return 0.0f;
}

void Game::handleWaveRisk(const Input& in, int playerSlot) {
    if (!map_.waves) return;
    WaveState& ws = s_.waves;
    if (ws.phase != WavePhase::Break || ws.riskOffer == WaveRisk::None || ws.riskAccepted) return;
    if (!newlyPressed(in.buttons, p_.prevButtons, BTN_WAVE_RISK)) return;
    if (playerSlot < 0 || playerSlot >= MAX_COOP_PLAYERS) return;

    const std::uint16_t bit = static_cast<std::uint16_t>(1u << playerSlot);
    if ((ws.riskVotesMask & bit) != 0) return;
    ws.riskVotesMask = static_cast<std::uint16_t>(ws.riskVotesMask | bit);
    updateWaveRiskThreshold();
}

void Game::setWavesPaused(bool on) {
    if (!map_.waves) return;
    wavesPaused_ = on;
    s_.waves.paused = on;
}

void Game::removeAllEnemies() {
    if (!map_.waves) return;
    for (std::size_t i = 0; i < soldiers_.size(); ++i) {
        SoldierInternal& intern = soldiers_[i];
        SoldierState& g = s_.soldiers[i];
        if (!g.alive) continue;
        if (intern.agent >= 0) {
            navForSoldier(i).removeAgent(intern.agent);
            intern.agent = -1;
        }
        if (intern.cover >= 0 && static_cast<std::size_t>(intern.cover) < covers_.size()) {
            covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
            intern.cover = -1;
        }
        g.alive = false;
        g.corpse = false;
        g.health = 0.0f;
        g.blinded = 0.0f;
        g.burning = 0.0f;
        intern.combat = false;
        intern.burnRem = 0.0f;
        intern.free = true;
    }
    queue_.clear();
    removeAllSentries();
    resetVexState();
    std::erase_if(s_.grenades, [](const Grenade& g) { return g.fromEnemy; });
    s_.waves.left = 0;
}

void Game::jumpToWave(int number) {
    if (!map_.waves) return;
    removeAllEnemies();
    placeBarrels();
    setWavesPaused(false);
    startWaveInternal(std::max(number, 1));
}

void Game::skipWave() {
    if (!map_.waves) return;
    jumpToWave(std::max(s_.waves.wave + 1, 1));
}

int Game::spawnEnemyInSandbox(EnemyType type) {
    if (!map_.waves || !nav_.ready()) return -1;
    if (type == EnemyType::CommanderVex && s_.vex.active && s_.vex.soldierIndex >= 0 &&
        static_cast<std::size_t>(s_.vex.soldierIndex) < s_.soldiers.size() &&
        s_.soldiers[static_cast<std::size_t>(s_.vex.soldierIndex)].alive) {
        return -1;
    }
    const Vec3 playerPos = s_.player.pos;
    const Vec3 fwd{std::sin(s_.player.yaw), 0.0f, std::cos(s_.player.yaw)};
    const Vec3 right{-std::cos(s_.player.yaw), 0.0f, std::sin(s_.player.yaw)};
    const Navigation& targetNav = navFor(type);
    const bool avoidBldgs = type == EnemyType::Sniper || type == EnemyType::CommanderVex;

    auto spotFree = [&](Vec3 p) {
        if (horizontalDistance(p, playerPos) < 4.5f) return false;
        for (const SoldierState& g : s_.soldiers) {
            if (!g.alive) continue;
            if (horizontalDistance(p, g.figure.pos) < 1.15f && std::abs(p.y - g.figure.pos.y) < 1.8f) return false;
        }
        return true;
    };

    std::optional<Vec3> target;
    const float distsNormal[] = {12.0f, 16.0f, 9.0f, 20.0f, 7.0f};
    const float distsFar[] = {20.0f, 15.0f, 26.0f, 12.0f, 9.0f};
    const float* dists = (type == EnemyType::Sniper || type == EnemyType::Grenadier) ? distsFar : distsNormal;
    const float sides[] = {0.0f, 2.2f, -2.2f, 4.5f, -4.5f};

    for (int d = 0; d < 5 && !target; ++d) {
        for (float s : sides) {
            const Vec3 wish = playerPos + fwd * dists[d] + right * s;
            const auto pt = targetNav.nearestPoint(wish, 3.0f, false, avoidBldgs);
            if (!pt) continue;
            if (avoidBldgs && inBuilding(*pt)) continue;
            if (!spotFree(*pt)) continue;
            target = *pt;
            break;
        }
    }
    if (!target) {
        for (int attempt = 0; attempt < 12 && !target; ++attempt) {
            const auto pt = targetNav.randomPoint(playerPos, 20.0f, rng_);
            if (!pt) continue;
            if (avoidBldgs && inBuilding(*pt)) continue;
            if (spotFree(*pt)) target = *pt;
        }
    }
    if (!target) {
        if (const auto spread = scatterOnMap(avoidBldgs, &targetNav)) target = *spread;
    }
    int index = -1;
    if (target) {
        index = occupySlot(type, *target, yawTo(*target, playerPos));
    } else if (spawnEnemyInWave(type)) {
        for (int i = static_cast<int>(s_.soldiers.size()) - 1; i >= 0; --i) {
            if (s_.soldiers[static_cast<std::size_t>(i)].alive && s_.soldiers[static_cast<std::size_t>(i)].type == type) {
                index = i;
                break;
            }
        }
    }
    if (index >= 0 && s_.waves.phase == WavePhase::Combat) {
        ++s_.waves.left;
        ++s_.waves.total;
    }
    return index;
}

int Game::spawnVexInSandbox(int phase, bool landedImmediately) {
    if (!map_.waves || !nav_.ready()) return -1;
    if (s_.vex.active && s_.vex.soldierIndex >= 0 &&
        static_cast<std::size_t>(s_.vex.soldierIndex) < s_.soldiers.size() &&
        s_.soldiers[static_cast<std::size_t>(s_.vex.soldierIndex)].alive) {
        return -1;
    }
    bossFinalePending_ = false;
    bossAnnouncementActive_ = false;
    bossAnnouncementRem_ = 0.0f;
    const int index = spawnEnemyInSandbox(EnemyType::CommanderVex);
    if (index < 0) return -1;
    initVexState(index, phase, landedImmediately);
    if (landedImmediately) startCombat(static_cast<std::size_t>(index), true);
    emit(EventKind::VexAnnounce, s_.soldiers[static_cast<std::size_t>(index)].figure.pos, 1.0f);
    if (coopActive_) events_.back().player = -1;
    return index;
}

void Game::testClearRegularWave() {
    if (!map_.waves) return;
    for (std::size_t i = 0; i < soldiers_.size(); ++i) {
        SoldierInternal& intern = soldiers_[i];
        SoldierState& g = s_.soldiers[i];
        if (!g.alive || g.type == EnemyType::CommanderVex) continue;
        if (intern.agent >= 0) {
            navForSoldier(i).removeAgent(intern.agent);
            intern.agent = -1;
        }
        if (intern.cover >= 0 && static_cast<std::size_t>(intern.cover) < covers_.size()) {
            covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
            intern.cover = -1;
        }
        g.alive = false;
        g.corpse = false;
        g.health = 0.0f;
        intern.combat = false;
        intern.free = true;
    }
    queue_.clear();
    s_.waves.left = livingSoldiers();
}

int Game::spawnVexForBossWave(int number, Vec3 pos) {
    Vec3 lookTarget = s_.player.pos;
    if (coopActive_) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (slots_[static_cast<std::size_t>(p)].occupied) {
                lookTarget = slots_[static_cast<std::size_t>(p)].player.pos;
                break;
            }
        }
    }
    const int vexIdx = occupySlot(EnemyType::CommanderVex, pos, yawTo(pos, lookTarget));
    if (vexIdx >= 0) {
        const BossWaveValues& bw = values_->bossWave;
        const int bossIndex = std::max((number - bw.fromWave) / std::max(bw.everyWaves, 1), 0);
        const int playerCount = std::max(coopPlayerCount(), 1);
        const float fortressVexHpMult = map_.fortress ? 4.0f : 1.0f;
        const float hpScale = (1.0f + static_cast<float>(bossIndex) * std::max(bw.hpGrowthPerBoss, 0.0f)) *
                              coopScale(bw.coopHpFactorPerPlayer, playerCount) * fortressVexHpMult;
        SoldierState& vx = s_.soldiers[static_cast<std::size_t>(vexIdx)];
        SoldierInternal& vxi = soldiers_[static_cast<std::size_t>(vexIdx)];
        vx.health = values_->commanderVex.health * hpScale;
        vx.maxHealth = vx.health;
        vxi.maxHealth = vx.health;
        vxi.guaranteedLoot = true;
        initVexState(vexIdx, 1, false);
    }
    return vexIdx;
}

void Game::healAndArmorFull() {
    PlayerState& p = s_.player;
    const float hpFactor = s_.waves.hardcore ? values_->hardcore.playerHpFactor : 1.0f;
    p.healthMax = std::max(values_->player.maxHealth * hpFactor, 1.0f);
    p.health = p.healthMax;
    p_.withoutHit = values_->player.regenDelay;
    if (map_.waves) {
        const ArmorValues& a = values_->armor;
        const float armorFactor = s_.waves.hardcore ? values_->hardcore.playerArmorFactor : 1.0f;
        p.armorMax = static_cast<float>(a.plates + perk_.vestPlates) * a.pointsPerPlate * armorFactor;
        p.armor = p.armorMax;
        p.sparePlates = a.maxSparePlates;
        p.plateRatio = 0.0f;
    }
    s_.hud.flashblind = 0.0f;
    s_.hud.tinnitus = 0.0f;
}

void Game::refillAmmoAndGrenades() {
    const int n = std::clamp(s_.weaponCount, 2, STATE_WEAPON_SLOTS);
    const int act = std::clamp(s_.activeWeapon, 0, n - 1);
    s_.weaponSlots[static_cast<std::size_t>(act)] = s_.weapon;
    for (int k = 0; k < n; ++k) {
        WeaponState& ws = s_.weaponSlots[static_cast<std::size_t>(k)];
        ws.ammo = ws.magazine;
        if (ws.akimbo) ws.ammoLeft = ws.magazine;
        ws.reserve = ws.reserveMax;
        ws.underbarrelAmmo = ws.underbarrelMag;
        ws.underbarrelReserve = ws.underbarrelReserveMax;
        ws.reloading = false;
        ws.reloadRatio = 0.0f;
        ws.akimboReloadMask = 0;
    }
    s_.weapon = s_.weaponSlots[static_cast<std::size_t>(act)];
    s_.stowedWeapon = s_.weaponSlots[static_cast<std::size_t>((act + 1) % n)];
    p_.reloadRem = 0.0f;
    if (map_.waves) {
        s_.player.fragGrenades = std::max(s_.player.fragGrenades, values_->handGrenade.fragCount + perk_.fragGrenades);
        s_.player.tacticalGrenades = std::max(s_.player.tacticalGrenades, values_->handGrenade.tacticalCount + perk_.tacticalGrenades);
    }
}

void Game::grantAllKillstreaks() {
    if (!map_.waves || map_.fortress || pvpActive_) return;
    s_.player.streakReadyMask = 0x7u;
}

void Game::reequip() {
    if (map_.waves) equip();
}

void Game::endRoundNow() {
    WaveState& ws = s_.waves;
    if (ws.phase == WavePhase::Off || ws.phase == WavePhase::End) return;
    if (coopActive_) {
        // On server (online solo): defer to next tick so "Round over" arrives at the player
        // together with the rest of that tick's events (updateWaves). Until 24.11.2026 calling this
        // did nothing: server booked the round, let it keep running, and no summary appeared.
        endRoundManually_ = true;
        return;
    }
    ws.phase = WavePhase::End;
    queue_.clear();
    removeAllSentries();
    emit(EventKind::RoundOver, s_.player.pos, static_cast<float>(ws.wave));
}

void Game::startWaveInternal(int number) {
    const WaveValues& w = values_->waves;
    WaveState& ws = s_.waves;
    ws.wave = number;
    // Wave risk ("Double or Nothing"): if accepted during pause, applies to this wave only.
    if (ws.riskAccepted && ws.riskOffer != WaveRisk::None) {
        ws.riskActive = ws.riskOffer;
    } else {
        ws.riskActive = WaveRisk::None;
    }
    ws.riskOffer = WaveRisk::None;
    ws.riskAccepted = false;
    ws.riskVotesMask = 0;
    ws.riskRequired = 1;
    // Cleanly reset mini-objective for the new wave.
    ws.contractKind = MiniContractKind::None;
    ws.contractActive = false;
    ws.contractCompleted = false;
    ws.contractTargetIndex = -1;
    ws.contractPos = {};
    ws.contractRemaining = 0.0f;
    ws.contractDuration = 0.0f;
    ws.contractProgress = 0.0f;
    objectiveWaitTimer_ = 0.0f;
    objectiveStartedForWave_ = false;
    clearWaveDamageLogs();
    // Clear any transient Evacuate vote or active Evacuation when starting a regular wave (e.g. jumpToWave).
    s_.overdrive.evacVoteActive = false;
    s_.overdrive.evacVoteRemaining = 0.0f;
    s_.overdrive.voteEvacMask = 0;
    s_.overdrive.voteOverdriveMask = 0;
    s_.overdrive.evacActive = false;
    s_.overdrive.evacHolding = false;
    s_.overdrive.evacSucceeded = false;
    s_.overdrive.evacRemaining = 0.0f;
    evacSpawnTimer_ = 0.0f;
    resetVexState();
    std::erase_if(s_.worldObjects, [](const WorldObject& o) { return o.kind == WorldObjectKind::SupplyCrate; });
    // Grant milestone Sector Unlock Tokens & activate the announced Attack Route plan for this wave.
    if (map_.fortress) {
        s_.fortress.baseDamagedWaveMask = 0;
        s_.fortress.mainBaseDamagedWave = false;
        if (number >= values_->fortress.tacticalBreakWave) {
            s_.fortress.fortificationOnline = true;
        }
        grantFortressSectorTokensForWave(number);
        activateFortressWavePlan(number);
        fortressUsedDirMask_ = 0u;
    }

    // Special wave (v9): activate announced preview from pause (suppressed on boss waves).
    applySpecialWave(number);
    if (isBossWave(number)) {
        // Variant A: boss wave starts regularly with normal enemies first; Commander VEX arrives after
        // the last regular enemy + dramatic boss announcement (startDelay).
        ws.specialActive = SpecialWave::None;
        ws.specialPreview = SpecialWave::None;
        bossFinalePending_ = true;
    }
    if (map_.fortress) {
        ws.total = fortressWaveEnemyCount(number);
    } else {
        const int baseEnemies = w.startEnemies + w.enemiesPerWave * (number - 1);
        if (coopActive_) {
            const float scaling = 1.0f + 0.5f * static_cast<float>(std::max(coopPlayerCount() - 1, 0));
            ws.total = static_cast<int>(std::lround(static_cast<float>(baseEnemies) * scaling));
        } else {
            ws.total = baseEnemies;
        }
    }
    ProgressEvent pe; // "Reach Wave N" (M4b)
    pe.kind = ProgressEvent::Kind::Wave;
    pe.wave = number;
    pe.player = coopActive_ ? -1 : 0;
    progress_.push_back(pe);
    queue_.clear();
    if (ws.specialActive == SpecialWave::Ambush) {
        // Special wave "Ambush": fast blitz wave dominated by Rushers & Infiltrators.
        const float frac = std::clamp(values_->specialWaves.ambushRusherRatio, 0.1f, 0.95f);
        const int rusherCount = std::clamp(static_cast<int>(std::lround(static_cast<float>(ws.total) * frac)), 0, ws.total);
        const int infiltCount = std::max(ws.total - rusherCount, 0);
        for (int i = 0; i < rusherCount; ++i) queue_.push_back(EnemyType::Rusher);
        for (int i = 0; i < infiltCount; ++i) queue_.push_back(EnemyType::Infiltrator);
    } else {
        int armored = number >= w.armoredFromWave ? 1 + (number - w.armoredFromWave) / std::max(w.armoredEvery, 1) : 0;
        int rushers = number >= w.rusherFromWave
                          ? static_cast<int>(std::lround(static_cast<float>(ws.total) * w.rusherRatio))
                          : 0;
        armored = std::min(armored, ws.total);
        rushers = std::min(rushers, ws.total - armored);
        // New enemies (24.11.2026): each type enters from its wave, one more every few waves up to its cap.
        // They replace soldiers, together at most half of them (the bulk remains regular infantry).
        // Distribute round-robin so later types (Bomber, Shieldbearer) don't get starved when specialists abound.
        int slots = std::max((ws.total - armored - rushers) / 2, 0);
        auto desired = [&](int from, int every, int maxCount) {
            return number >= from ? std::max(std::min(1 + (number - from) / std::max(every, 1), maxCount), 0) : 0;
        };
        const std::array<EnemyType, 10> specType = {EnemyType::Juggernaut, EnemyType::Sniper,       EnemyType::Grenadier,
                                                    EnemyType::Infiltrator, EnemyType::Shieldbearer, EnemyType::Pyro,
                                                    EnemyType::Phantom,     EnemyType::Technician,   EnemyType::Bomber,
                                                    EnemyType::K9};
        const std::array<int, 10> specDesired = {
            desired(w.juggernautFromWave, w.juggernautEvery, w.juggernautMax),
            desired(w.sniperFromWave, w.sniperEvery, w.sniperMax),
            desired(w.grenadierFromWave, w.grenadierEvery, w.grenadierMax),
            desired(w.infiltratorFromWave, w.infiltratorEvery, w.infiltratorMax),
            desired(w.shieldbearerFromWave, w.shieldbearerEvery, w.shieldbearerMax),
            desired(w.pyroFromWave, w.pyroEvery, w.pyroMax),
            desired(w.phantomFromWave, w.phantomEvery, w.phantomMax),
            desired(w.technicianFromWave, w.technicianEvery, w.technicianMax),
            desired(w.bomberFromWave, w.bomberEvery, w.bomberMax),
            desired(w.k9FromWave, w.k9Every, w.k9Max),
        };
        std::array<int, 10> specCount{};
        while (slots > 0) {
            bool assigned = false;
            for (std::size_t k = 0; k < specType.size() && slots > 0; ++k) {
                if (specCount[k] < specDesired[k]) {
                    ++specCount[k];
                    --slots;
                    assigned = true;
                }
            }
            if (!assigned) break;
        }
        // Special wave "Juggernaut Assault": guaranteed Juggernaut boss + escort (Grenadiers/Armored).
        if (ws.specialActive == SpecialWave::JuggernautDeploy && ws.total > 0) {
            const int minJugg =
                std::clamp(1 + std::max(0, (number - values_->specialWaves.fromWave) / 6), 1, std::max(1, w.juggernautMax));
            specCount[0] = std::max(specCount[0], std::min(minJugg, ws.total));
            if (ws.total >= 4) specCount[2] = std::max(specCount[2], 1); // Grenadier escort
            if (ws.total >= 6) armored = std::max(armored, 1);          // Armored escort
            int sum = armored + rushers;
            for (int n : specCount) sum += n;
            while (sum > ws.total && rushers > 0) {
                --rushers;
                --sum;
            }
            while (sum > ws.total && armored > 1) {
                --armored;
                --sum;
            }
            for (std::size_t k = specType.size(); k > 1 && sum > ws.total; --k) {
                while (sum > ws.total && specCount[k - 1] > 0) {
                    --specCount[k - 1];
                    --sum;
                }
            }
        }
        for (int i = 0; i < armored; ++i) queue_.push_back(EnemyType::Armored);
        for (int i = 0; i < rushers; ++i) queue_.push_back(EnemyType::Rusher);
        for (std::size_t k = 0; k < specType.size(); ++k) {
            for (int i = 0; i < specCount[k]; ++i) queue_.push_back(specType[k]);
        }
    }
    // Wave risk "More Specialists": deterministically mix in extra specialists via rng_.
    if (ws.riskActive == WaveRisk::MoreSpecialists && values_->waveRisk.extraSpecialists > 0) {
        static constexpr EnemyType SPEC_POOL[] = {
            EnemyType::Armored, EnemyType::Infiltrator, EnemyType::Grenadier,
            EnemyType::Sniper,  EnemyType::Bomber,      EnemyType::Shieldbearer,
        };
        const int extra = values_->waveRisk.extraSpecialists;
        ws.total += extra;
        for (int i = 0; i < extra; ++i) {
            const EnemyType type = SPEC_POOL[rng_.nextInt(static_cast<std::uint32_t>(std::size(SPEC_POOL)))];
            queue_.push_back(type);
        }
    }
    while (static_cast<int>(queue_.size()) < ws.total) queue_.push_back(EnemyType::Soldier);
    // Shuffle (deterministically via rng_) so specialists don't all arrive first.
    for (std::size_t i = queue_.size(); i > 1; --i) {
        std::swap(queue_[i - 1], queue_[rng_.nextInt(static_cast<std::uint32_t>(i))]);
    }
    ws.left = ws.total;
    ws.phase = WavePhase::Combat;
    ws.sinceWaveStart = 0.0f;
    ws.gate = -1; // gate announcement resets each wave (display only)
    ws.gateMask = 0;
    spawnTimer_ = 0.0f;
    withoutContact_ = 0.0f;
    if (!map_.fortress) startOverdriveWave(number);
    emit(EventKind::WaveStart, s_.player.pos, static_cast<float>(number));
    if (coopActive_) events_.back().player = -1;
}

// Wave pause: refill ammo, armor and grenades, reset barrels.
void Game::refillAfterWave() {
    auto refillOne = [&](PlayerState& p, WeaponState& activeW,
                         std::array<WeaponState, STATE_WEAPON_SLOTS>& slots, WeaponState& stowed,
                         int activeIdx, int weaponCount, const PerkEffect& pk, int slot) {
        if (coopActive_ && (p.dead || p.downed || p.bledOut)) {
            // Co-op: bled-out or downed players rejoin for the next wave.
            p.dead = false;
            p.downed = false;
            p.bledOut = false;
            p.bleedoutRemaining = 0.0f;
            p.reviveProgress = 0.0f;
            p.health = p.healthMax;
            const Vec3 start = coopSpawnPoint(slot);
            p.pos = start;
            p.vel = {};
            p.moving = {};
            physics_.selectCharacter(slot);
            physics_.setCrouched(false);
            physics_.teleportCharacter(start);
        }
        if (p.dead) return;
        const int n = std::clamp(weaponCount, 2, STATE_WEAPON_SLOTS);
        const int act = std::clamp(activeIdx, 0, n - 1);
        slots[static_cast<std::size_t>(act)] = activeW;
        for (int k = 0; k < n; ++k) {
            WeaponState& ws = slots[static_cast<std::size_t>(k)];
            ws.ammo = ws.magazine;
            if (ws.akimbo) ws.ammoLeft = ws.magazine;
            ws.reserve = ws.reserveMax;
            ws.underbarrelAmmo = ws.underbarrelMag;
            ws.underbarrelReserve = ws.underbarrelReserveMax;
        }
        activeW = slots[static_cast<std::size_t>(act)];
        stowed = slots[static_cast<std::size_t>((act + 1) % n)];
        p.armor = p.armorMax;
        // Ammar (23.11.2026): each new wave grants +2 spare plates (up to max; Titan bonus plates stay).
        p.sparePlates = std::min(p.sparePlates + values_->armor.startSparePlates,
                                 std::max(p.sparePlates, values_->armor.maxSparePlates));
        p.fragGrenades = std::max(p.fragGrenades, values_->handGrenade.fragCount + pk.fragGrenades);
        p.tacticalGrenades = std::max(p.tacticalGrenades, values_->handGrenade.tacticalCount + pk.tacticalGrenades);
    };
    if (!coopActive_) {
        refillOne(s_.player, s_.weapon, s_.weaponSlots, s_.stowedWeapon, s_.activeWeapon, s_.weaponCount, perk_, 0);
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            refillOne(sl.player, sl.weaponState, sl.weaponSlots, sl.stowedWeapon, sl.activeWeapon, sl.weaponCount,
                      sl.perk, p);
        }
    }
    placeBarrels();
    respawnPermanentK9Packs();
}

void Game::manageWaves() {
    WaveState& ws = s_.waves;
    if (ws.phase == WavePhase::Off) return;
    ws.sinceWaveStart += DT;
    ws.sinceCheckpoint += DT;
    ws.sinceGate = std::min(ws.sinceGate + DT, 99.0f);
    for (float& since : ws.gateSince) since = std::min(since + DT, 99.0f);
    if (ws.phase == WavePhase::End) return;
    if (endRoundManually_ || s_.fortress.baseDestroyed ||
        (coopActive_ ? allCoopPlayersDefeated() : s_.player.dead)) {
        if (endRoundManually_) queue_.clear(); // no more spawns
        endRoundManually_ = false;
        ws.phase = WavePhase::End;
        removeAllSentries();
        emit(EventKind::RoundOver, s_.player.pos, static_cast<float>(ws.wave));
        if (coopActive_) events_.back().player = -1;
        return;
    }
    ws.time += DT;
    ws.paused = wavesPaused_;
    if (wavesPaused_) return;
    if (ws.phase == WavePhase::Combat && !s_.overdrive.evacActive) {
        toxicFogGraceRem_ = std::max(toxicFogGraceRem_ - DT, 0.0f);
    }
    const WaveValues& w = values_->waves;

    if (ws.phase == WavePhase::Prep || ws.phase == WavePhase::Break) {
        if (!map_.fortress && ws.phase == WavePhase::Break && s_.overdrive.evacVoteActive) {
            tickOverdriveVote();
            if (s_.overdrive.evacActive) return;
        }
        if (!map_.fortress && ws.phase == WavePhase::Break && !s_.overdrive.evacVoteActive &&
            delayedUpgradeDraftTimer_ > 0.0f) {
            delayedUpgradeDraftTimer_ = std::max(delayedUpgradeDraftTimer_ - DT, 0.0f);
            if (delayedUpgradeDraftTimer_ <= 0.0f) {
                offerRunUpgradeDraftToAll();
                if (anyPlayerHasUpgradePrompt()) {
                    ws.remaining = std::max(ws.remaining, std::max(values_->overdrive.upgradePickDuration, 4.5f));
                }
            }
        }
        if (map_.fortress && ws.phase == WavePhase::Break && s_.fortress.victoryChoiceActive) {
            return;
        }
        ws.remaining -= DT;
        if (!s_.overdrive.evacVoteActive && ws.remaining <= 0.0f) startWaveInternal(ws.wave + 1);
        return;
    }

    if (!map_.fortress && s_.overdrive.evacActive) {
        updateOverdriveEvac();
        return;
    }

    // Combat: count down boss blackout timer and spawn new enemies while there is room.
    if (ws.bossBlackoutRemaining > 0.0f) {
        ws.bossBlackoutRemaining = std::max(ws.bossBlackoutRemaining - DT, 0.0f);
    }
    float spawnFactor = (ws.specialActive == SpecialWave::Ambush)
                            ? std::clamp(values_->specialWaves.ambushSpawnFactor, 0.25f, 1.0f)
                            : 1.0f;
    if (map_.fortress) {
        spawnFactor *= std::clamp(values_->fortress.hordeSpawnIntervalScale, 0.2f, 2.0f);
    }
    if (s_.overdrive.midWaveEvent == MidWaveEvent::OverchargeFever) {
        spawnFactor /= std::max(values_->overdrive.overchargeSpawnFactor, 1.0f);
    }
    const float spawnInterval = std::max(w.spawnInterval * spawnFactor, 0.0f);
    spawnTimer_ = std::max(spawnTimer_ - DT, -spawnInterval);
    int living = livingSoldiers();
    const int maxCap = maxSimultaneousEnemies();

    // Helper for spawning one wave enemy while respecting announced Fortress attack routes
    // and optionally preferring gates unused in the current squad burst.
    auto spawnWithGateMask = [&](EnemyType type, std::uint32_t& usedGateMask) -> bool {
        if (!nav_.ready()) return false;
        std::vector<Vec3> gates = collectActiveSpawnGates(map_, s_.fortress.sectorUnlockedMask);
        if (gates.empty()) return false;
        if (map_.fortress && s_.fortress.activeRouteMask != 0u) {
            std::vector<Vec3> routed;
            for (const Vec3& g : gates) {
                const int dir = cardinalDirection(g);
                if ((s_.fortress.activeRouteMask & static_cast<std::uint8_t>(1u << dir)) != 0u) {
                    routed.push_back(g);
                }
            }
            if (!routed.empty()) gates = std::move(routed);
        }
        const Vec3 player = s_.player.pos;
        // In Operation Fortress, cycle evenly across all available cardinal directions (N/E/S/W)
        // so waves surround the fortress from every side rather than funneling into one choke.
        std::uint8_t availDirMask = 0u;
        if (map_.fortress) {
            for (const Vec3& gate : gates) {
                availDirMask = static_cast<std::uint8_t>(availDirMask | static_cast<std::uint8_t>(1u << cardinalDirection(gate)));
            }
            if ((availDirMask & ~fortressUsedDirMask_) == 0u) {
                fortressUsedDirMask_ = 0u;
            }
        }
        std::vector<std::size_t> goodUnused;
        std::vector<std::size_t> goodAny;
        std::vector<std::size_t> routeUnused;
        std::vector<std::size_t> dirFreshUnused;
        std::vector<std::size_t> dirFreshAny;
        std::size_t farthestUnused = gates.size();
        float farthestUnusedDist = -1.0f;
        std::size_t farthest = 0;
        float farthestDist = -1.0f;
        for (std::size_t e = 0; e < gates.size(); ++e) {
            const Vec3 gate = gates[e];
            float dMin = horizontalDistance(gate, player);
            bool visible = !coopActive_ && lineOfSightClear(eye(), gate + Vec3{0.0f, 1.6f, 0.0f});
            if (coopActive_) {
                dMin = 1.0e9f;
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (!isPlayerTargetable(p)) continue;
                    const PlayerState& ps = slots_[static_cast<std::size_t>(p)].player;
                    dMin = std::min(dMin, horizontalDistance(gate, ps.pos));
                    if (lineOfSightClear(ps.pos + Vec3{0.0f, ps.eyeHeight, 0.0f}, gate + Vec3{0.0f, 1.6f, 0.0f})) {
                        visible = true;
                    }
                }
                if (dMin > 1.0e8f) dMin = horizontalDistance(gate, map_.playerSpawn);
            }
            const bool unused = (e < 32u) && ((usedGateMask & (1u << e)) == 0u);
            const std::uint8_t dirBit = static_cast<std::uint8_t>(1u << cardinalDirection(gate));
            const bool dirFresh = map_.fortress && ((fortressUsedDirMask_ & dirBit) == 0u);
            if (unused) routeUnused.push_back(e);
            if (dirFresh && dMin >= w.minSpawnDistance) {
                dirFreshAny.push_back(e);
                if (unused) dirFreshUnused.push_back(e);
            }
            if (dMin > farthestDist) {
                farthestDist = dMin;
                farthest = e;
            }
            if (unused && dMin > farthestUnusedDist) {
                farthestUnusedDist = dMin;
                farthestUnused = e;
            }
            if (dMin < w.minSpawnDistance) continue;
            if (!map_.fortress && visible) continue;
            if (visible) continue;
            goodAny.push_back(e);
            if (unused) goodUnused.push_back(e);
        }
        std::size_t chosen = farthest;
        if (map_.fortress && !dirFreshUnused.empty()) {
            chosen = dirFreshUnused[rng_.nextInt(static_cast<std::uint32_t>(dirFreshUnused.size()))];
        } else if (map_.fortress && !dirFreshAny.empty()) {
            chosen = dirFreshAny[rng_.nextInt(static_cast<std::uint32_t>(dirFreshAny.size()))];
        } else if (!goodUnused.empty()) {
            chosen = goodUnused[rng_.nextInt(static_cast<std::uint32_t>(goodUnused.size()))];
        } else if (!goodAny.empty()) {
            chosen = goodAny[rng_.nextInt(static_cast<std::uint32_t>(goodAny.size()))];
        } else if (map_.fortress && !routeUnused.empty()) {
            // In Operation Fortress, attack fronts stay active even when watched by players.
            chosen = routeUnused[rng_.nextInt(static_cast<std::uint32_t>(routeUnused.size()))];
        } else if (farthestUnused < gates.size()) {
            chosen = farthestUnused;
        } else if (map_.fortress) {
            chosen = rng_.nextInt(static_cast<std::uint32_t>(gates.size()));
        }
        const Vec3 gate = gates[chosen];
        Vec3 pos = gate;
        if (const auto p = nav_.randomPoint(gate, 2.0f, rng_)) pos = *p;
        const bool spawned = occupySlot(type, pos, yawTo(pos, player)) >= 0;
        if (spawned) {
            if (chosen < 32u) usedGateMask |= (1u << chosen);
            const int dir = (std::abs(gate.z) >= std::abs(gate.x))
                                ? ((gate.z < 0.0f) ? 0 : 2)
                                : ((gate.x >= 0.0f) ? 1 : 3);
            if (map_.fortress) {
                fortressUsedDirMask_ = static_cast<std::uint8_t>(fortressUsedDirMask_ | static_cast<std::uint8_t>(1u << dir));
            }
            s_.waves.gateSince[static_cast<std::size_t>(dir)] = 0.0f;
            const std::uint8_t bit = static_cast<std::uint8_t>(1u << dir);
            if ((s_.waves.gateMask & bit) == 0) {
                s_.waves.gateMask = static_cast<std::uint8_t>(s_.waves.gateMask | bit);
                s_.waves.gate = dir;
                s_.waves.sinceGate = 0.0f;
            }
        }
        return spawned;
    };

    while (!queue_.empty() && living < maxCap && spawnTimer_ <= 0.0f) {
        int burstTarget = 1;
        if (map_.fortress && spawnInterval <= 5.0f) {
            if (ws.wave >= w.squadBurstFromWave && w.squadBurstMax >= w.squadBurstMin && w.squadBurstMax > 1) {
                const int bMin = std::max(w.squadBurstMin, 1);
                const int bMax = std::max(w.squadBurstMax, bMin);
                burstTarget = bMin + static_cast<int>(rng_.nextInt(static_cast<std::uint32_t>(bMax - bMin + 1)));
            } else {
                burstTarget = 2; // Waves 1-2: spawn in dense pairs from the announced front
            }
            burstTarget = std::min(burstTarget, std::min(static_cast<int>(queue_.size()), maxCap - living));
        }
        std::uint32_t usedGateMask = 0u;
        int spawnedCount = 0;
        for (int b = 0; b < burstTarget; ++b) {
            if (queue_.empty() || living >= maxCap) break;
            if (!spawnWithGateMask(queue_.back(), usedGateMask)) break;
            queue_.pop_back();
            ++living;
            ++spawnedCount;
        }
        if (spawnedCount <= 0) break;
        spawnTimer_ += spawnInterval * static_cast<float>(spawnedCount);
        if (spawnInterval <= 0.0f) continue;
    }

    if (!map_.fortress) updateOverdriveWorldTick();

    // Variant A (Phase 2 Boss Finale): after the last regular enemy of a boss wave,
    // start the 4.5s boss announcement (calm before the storm), then Commander VEX drops from the sky!
    if (bossAnnouncementActive_) {
        bossAnnouncementRem_ -= DT;
        if (bossAnnouncementRem_ <= 0.0f) {
            bossAnnouncementActive_ = false;
            bossAnnouncementRem_ = 0.0f;
            const int vexIdx = spawnVexForBossWave(ws.wave, bossLandingPos_);
            ws.left = std::max(ws.left, vexIdx >= 0 ? 1 : 0);
        }
        return;
    }
    if (bossFinalePending_ && queue_.empty() && living == 0) {
        bossFinalePending_ = false;
        bossAnnouncementActive_ = true;
        bossAnnouncementRem_ = std::max(values_->bossWave.startDelay, 0.0f);
        Vec3 pos{0.0f, 0.0f, 0.0f};
        const Navigation& vexNav = navFor(EnemyType::CommanderVex);
        if (vexNav.ready()) {
            if (const auto center = vexNav.nearestPoint(Vec3{0.0f, 0.0f, 0.0f}, 6.0f, false, true)) pos = *center;
            else if (const auto nearPt = vexNav.randomPoint(Vec3{0.0f, 0.0f, 0.0f}, 12.0f, rng_);
                     nearPt && !inBuilding(*nearPt)) {
                pos = *nearPt;
            } else if (const auto spread = scatterOnMap(true, &vexNav)) {
                pos = *spread;
            }
        }
        bossLandingPos_ = pos;
        ws.left = 1;
        ws.total += 1;
        emit(EventKind::VexAnnounce, bossLandingPos_, 1.0f);
        events_.back().value = ws.wave;
        if (coopActive_) events_.back().player = -1;
        if (bossAnnouncementRem_ <= 0.0f) {
            bossAnnouncementActive_ = false;
            spawnVexForBossWave(ws.wave, bossLandingPos_);
        }
        return;
    }

    // Wave cleared: pause, refill, risk offer & special wave preview for next wave, bonus XP every 5 waves.
    if (ws.left <= 0 && queue_.empty()) {
        const SpecialWave oldSpecial = ws.specialActive;
        const WaveRisk oldRisk = ws.riskActive;
        auto checkWaveMedals = [&]() {
            if (s_.player.dead || s_.player.bledOut) return;
            if (!p_.waveDamageTaken) awardMedal(Medal::Untouchable);
            if (oldRisk != WaveRisk::None) awardMedal(Medal::RiskTaker);
            if (s_.overdrive.active) {
                const OverdriveValues& odMedal = values_->overdrive;
                const int odStep = std::max(odMedal.voteEveryWaves, 1);
                if (ws.wave >= odMedal.fromWave + odStep && (ws.wave - odMedal.fromWave) % odStep == 0) {
                    awardMedal(Medal::OverdriveVeteran);
                }
                if (s_.overdrive.mutators[0] != ChaosMutator::None && s_.overdrive.mutators[1] != ChaosMutator::None) {
                    awardMedal(Medal::DoubleChaos);
                }
                if (p_.clownSurvivorRem > 0.0f) {
                    p_.clownSurvivorRem = 0.0f;
                    awardMedal(Medal::ClownSurvivor);
                }
            }
            // --- v4.0 Operation Fortress wave-end medals & peak counters ---
            if (s_.fortress.fortificationOnline) {
                int totalActive = 0;
                int ownedActive = 0;
                bool hasOwnedTier3 = false;
                int ownedHeavyKills = 0;
                const int selfSlot = coopActive_ ? activePlayer_ : 0;
                for (const FortressPadState& pad : s_.fortress.pads) {
                    if (!pad.active()) continue;
                    ++totalActive;
                    const bool isOwn = !coopActive_ || pad.owner == selfSlot || pad.owner < 0;
                    if (isOwn) {
                        ++ownedActive;
                        if (pad.tier >= 3) hasOwnedTier3 = true;
                        if (structurePadType(pad.kind) == PadType::Heavy) {
                            ownedHeavyKills += static_cast<int>(pad.kills);
                        }
                    }
                }
                const int prevBuilt = s_.hud.fortressStructuresBuilt;
                s_.hud.fortressStructuresBuilt = std::max(s_.hud.fortressStructuresBuilt, ownedActive);
                if (hasOwnedTier3 || (ownedActive >= 3 && prevBuilt < 3)) {
                    awardMedal(Medal::FortressArchitect);
                }
                int unlockedSectors = 0;
                for (int sid = 0; sid < FORTRESS_SECTOR_COUNT; ++sid) {
                    if ((s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sid)) != 0u) {
                        ++unlockedSectors;
                    }
                }
                if (unlockedSectors > s_.hud.fortressSectorsUnlocked) {
                    s_.hud.fortressSectorsUnlocked = unlockedSectors;
                    awardMedal(Medal::SectorBreacher);
                }
                if (ownedHeavyKills > s_.hud.heavyCannonKills) {
                    const int prevBuckets = s_.hud.heavyCannonKills / 5;
                    s_.hud.heavyCannonKills = ownedHeavyKills;
                    if (s_.hud.heavyCannonKills / 5 > prevBuckets) {
                        awardMedal(Medal::HeavyOrdnance);
                    }
                }
                if (ws.wave >= values_->fortress.tacticalBreakWave && totalActive >= 3) {
                    awardMedal(Medal::IronBastion);
                }
            }
            p_.waveDamageTaken = false;
            p_.blackoutKills = 0;
        };
        if (!coopActive_) {
            checkWaveMedals();
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
                const PlayerContextScope ctx(*this, p);
                checkWaveMedals();
            }
        }
        ws.phase = WavePhase::Break;
        {
            const int nextWaveForBreak = ws.wave + 1;
            const FortressValues& fv = values_->fortress;
            // Operation Fortress uses tactical breaks from tacticalBreakWave (Wave 1+);
            // Classic Wave Mode keeps its original Wave 3+ tactical break cadence.
            const int breakFromWave = map_.fortress ? fv.tacticalBreakWave : std::max(fv.tacticalBreakWave, 3);
            ws.remaining = (nextWaveForBreak >= breakFromWave)
                               ? std::max(w.intermission, fv.tacticalBreakSec)
                               : w.intermission;
            if (map_.fortress && nextWaveForBreak >= fv.tacticalBreakWave && !s_.fortress.fortificationOnline) {
                s_.fortress.fortificationOnline = true;
                emit(EventKind::FortressOnline, s_.player.pos, 1.0f);
                if (coopActive_) events_.back().player = -1;
            }
        }
        ws.riskActive = WaveRisk::None; // risk ends cleanly after the wave
        ws.riskOffer = WaveRisk::None;
        ws.riskAccepted = false;
        ws.riskVotesMask = 0;
        ws.specialActive = SpecialWave::None;
        ws.contractActive = false;
        ws.contractKind = MiniContractKind::None;
        ws.contractTargetIndex = -1;
        ws.contractProgress = 0.0f;
        ws.bossBlackoutRemaining = 0.0f;
        removeAllSentries();
        // Count down VEX 2-wave victory buff only after regular subsequent waves (not at the end of the boss wave).
        if (!isBossWave(ws.wave)) {
            auto tickVexBuff = [](PlayerState& ps) {
                if (ps.vexBuffWaves > 0) {
                    --ps.vexBuffWaves;
                    if (ps.vexBuffWaves == 0) ps.vexBuffKind = VexBuffKind::None;
                }
            };
            if (!coopActive_) {
                tickVexBuff(s_.player);
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (slots_[static_cast<std::size_t>(p)].occupied) {
                        tickVexBuff(slots_[static_cast<std::size_t>(p)].player);
                    }
                }
            }
        }
        std::erase_if(s_.worldObjects, [](const WorldObject& o) { return o.kind == WorldObjectKind::SupplyCrate; });
        if (oldSpecial == SpecialWave::Blackout) {
            emit(EventKind::SpecialWaveAnnounce, s_.player.pos, -1.0f);
            events_.back().value = static_cast<int>(SpecialWave::Blackout);
            if (coopActive_) events_.back().player = -1;
        }
        const WaveRiskValues& wr = values_->waveRisk;
        const int nextWave = ws.wave + 1;
        if (wr.fromWave > 0 && nextWave >= wr.fromWave &&
            (nextWave - wr.fromWave) % std::max(wr.everyWaves, 1) == 0) {
            ws.riskOffer = static_cast<WaveRisk>(1u + rng_.nextInt(WAVE_RISK_COUNT));
            updateWaveRiskThreshold();
        }
        chooseSpecialWavePreview(nextWave);
        // Return Overdrive mutators/roulette/mid-wave state + loan weapons on Combat -> Pause transition before refill.
        if (!map_.fortress) endOverdriveWave();
        if (!coopActive_) {
            if (p_.loanWeaponActive && ws.wave >= p_.loanWeaponWave) {
                returnLoanWeapon();
            }
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
                const PlayerContextScope ctx(*this, p);
                if (p_.loanWeaponActive && ws.wave >= p_.loanWeaponWave) {
                    returnLoanWeapon();
                }
            }
        }
        refillAfterWave();
        emit(EventKind::WaveEnd, s_.player.pos, static_cast<float>(ws.wave));
        if (coopActive_) events_.back().player = -1;
        if (w.checkpointEvery > 0 && ws.wave % w.checkpointEvery == 0) {
            const int xp = w.bonusXp * (ws.wave / w.checkpointEvery);
            if (!coopActive_) {
                s_.hud.xpTotal += xp;
                s_.hud.xp.push_back({XpKind::Milestone, xp, 0.0f});
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                    if (!sl.occupied) continue;
                    sl.hud.xpTotal += xp;
                    sl.hud.xp.push_back({XpKind::Milestone, xp, 0.0f});
                }
            }
            ProgressEvent pe;
            pe.kind = ProgressEvent::Kind::Checkpoint;
            pe.xp = xp;
            pe.wave = ws.wave;
            pe.player = coopActive_ ? -1 : 0;
            progress_.push_back(pe);
            ws.sinceCheckpoint = 0.0f;
            ws.checkpointXp = xp;
            emit(EventKind::Checkpoint, s_.player.pos, static_cast<float>(xp));
            if (coopActive_) events_.back().player = -1;
        }
        if (map_.fortress && ws.wave == values_->fortress.victoryWave && !s_.fortress.victoryReached) {
            triggerFortressWave20Victory();
        }
        const OverdriveValues& od = values_->overdrive;
        if (!map_.fortress && od.fromWave > 0 && ws.wave >= od.fromWave &&
            (ws.wave - od.fromWave) % std::max(od.voteEveryWaves, 1) == 0) {
            ws.remaining = std::max(ws.remaining, std::max(od.voteDuration, 1.0f));
            startOverdriveVote();
        } else if (!map_.fortress && s_.overdrive.active && shouldOfferUpgradeAfterWave(ws.wave)) {
            offerRunUpgradeDraftToAll();
            if (anyPlayerHasUpgradePrompt()) {
                ws.remaining = std::max(ws.remaining, std::max(od.upgradePickDuration, 1.0f));
            }
        }
    }
}

// Spawns an enemy at a gate the player cannot see and that is far enough away.
// Returns false if not possible right now.
bool Game::spawnEnemyInWave(EnemyType type) {
    return spawnEnemyAtGate(type, false);
}

bool Game::spawnMiniEnemyInWave(EnemyType type) {
    return spawnEnemyAtGate(type, true);
}

bool Game::spawnEnemyAtGate(EnemyType type, bool mini) {
    if (!nav_.ready()) return false;
    std::vector<Vec3> gates = collectActiveSpawnGates(map_, s_.fortress.sectorUnlockedMask);
    if (gates.empty()) return false;
    if (map_.fortress && s_.fortress.activeRouteMask != 0u) {
        std::vector<Vec3> routed;
        for (const Vec3& g : gates) {
            const int dir = cardinalDirection(g);
            if ((s_.fortress.activeRouteMask & static_cast<std::uint8_t>(1u << dir)) != 0u) {
                routed.push_back(g);
            }
        }
        if (!routed.empty()) gates = std::move(routed);
    }
    const WaveValues& w = values_->waves;
    const Vec3 player = s_.player.pos;
    std::vector<std::size_t> good;
    std::size_t farthest = 0;
    float farthestDist = -1.0f;
    for (std::size_t e = 0; e < gates.size(); ++e) {
        const Vec3 gate = gates[e];
        float dMin = horizontalDistance(gate, player);
        bool visible = !coopActive_ && lineOfSightClear(eye(), gate + Vec3{0.0f, 1.6f, 0.0f});
        if (coopActive_) {
            dMin = 1.0e9f;
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!isPlayerTargetable(p)) continue;
                const PlayerState& ps = slots_[static_cast<std::size_t>(p)].player;
                dMin = std::min(dMin, horizontalDistance(gate, ps.pos));
                if (lineOfSightClear(ps.pos + Vec3{0.0f, ps.eyeHeight, 0.0f}, gate + Vec3{0.0f, 1.6f, 0.0f})) visible = true;
            }
            if (dMin > 1.0e8f) dMin = horizontalDistance(gate, map_.playerSpawn);
        }
        if (dMin > farthestDist) {
            farthestDist = dMin;
            farthest = e;
        }
        if (dMin < w.minSpawnDistance) continue;
        if (visible) continue; // a player would see it
        good.push_back(e);
    }
    const Vec3 gate = good.empty() ? gates[farthest]
                                   : gates[good[rng_.nextInt(static_cast<std::uint32_t>(good.size()))]];
    Vec3 pos = gate;
    if (const auto p = nav_.randomPoint(gate, 2.0f, rng_)) pos = *p;
    const bool spawned = (mini ? occupyMiniSlot(type, pos, yawTo(pos, player))
                               : occupySlot(type, pos, yawTo(pos, player))) >= 0;
    // M5d, step 16.2: remember which gate enemies are currently arriving at for HUD (not a rule).
    if (spawned) {
        const int dir = (std::abs(gate.z) >= std::abs(gate.x))
                            ? ((gate.z < 0.0f) ? 0 : 2)
                            : ((gate.x >= 0.0f) ? 1 : 3);
        s_.waves.gateSince[static_cast<std::size_t>(dir)] = 0.0f;
        // Each gate is only announced once per wave (otherwise enemies arrive from everywhere alternately).
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << dir);
        if ((s_.waves.gateMask & bit) == 0) {
            s_.waves.gateMask = static_cast<std::uint8_t>(s_.waves.gateMask | bit);
            s_.waves.gate = dir;
            s_.waves.sinceGate = 0.0f;
        }
    }
    return spawned;
}

int Game::spawnEnemy(EnemyType type, Vec3 pos, float facing) {
    if (!map_.waves || !nav_.ready()) return -1;
    const int index = occupySlot(type, pos, facing);
    if (index >= 0) {
        // A manually placed enemy stands still first and does not start searching.
        SoldierInternal& intern = soldiers_[static_cast<std::size_t>(index)];
        intern.searchCenter = s_.soldiers[static_cast<std::size_t>(index)].figure.pos;
        intern.aiTimer = 1.0e9f;
    }
    return index;
}

int Game::occupySlot(EnemyType type, Vec3 pos, float facing) {
    // Find free slot (killed enemy whose body is already gone), otherwise append.
    std::size_t index = soldiers_.size();
    for (std::size_t i = 0; i < soldiers_.size(); ++i) {
        if (soldiers_[i].free) {
            index = i;
            break;
        }
    }
    if (index == soldiers_.size()) {
        soldiers_.emplace_back();
        s_.soldiers.emplace_back();
    }
    SoldierInternal& intern = soldiers_[index];
    SoldierState& g = s_.soldiers[index];
    intern = SoldierInternal{};
    g = SoldierState{};
    g.type = type;
    g.figure.bulk = enemyBulk(type);
    g.figure.quadruped = isQuadrupedEnemy(type);
    g.figure.pos = pos;
    g.figure.yaw = facing;
    g.figure.stride = 0.0f;
    float speed = values_->soldier.walkSpeed;
    switch (type) {
    case EnemyType::Soldier:
        g.health = values_->soldier.health;
        break;
    case EnemyType::Rusher:
        g.health = values_->rusher.health;
        speed = values_->rusher.walkSpeed;
        break;
    case EnemyType::Armored:
        g.health = values_->armored.health;
        g.helmet = values_->armored.helmet > 0.0f;
        intern.helmetRem = intern.helmetMax = values_->armored.helmet;
        g.helmetHpFraction = g.helmet ? 1.0f : 0.0f;
        speed = values_->armored.walkSpeed;
        break;
    case EnemyType::Juggernaut:
        g.health = values_->juggernaut.health;
        g.helmet = values_->juggernaut.helmet > 0.0f;
        intern.helmetRem = intern.helmetMax = values_->juggernaut.helmet;
        g.helmetHpFraction = g.helmet ? 1.0f : 0.0f;
        intern.belt = values_->juggernaut.belt;
        speed = values_->juggernaut.walkSpeed;
        break;
    case EnemyType::Infiltrator:
        g.health = values_->infiltrator.health;
        // Each Infiltrator approaches from a different side (deterministic via rng_).
        intern.flankSide = rng_.nextInt(2) == 0 ? 1.0f : -1.0f;
        intern.jukeSide = intern.flankSide;
        intern.jukeTimer = values_->infiltrator.zigzagInterval;
        speed = values_->infiltrator.walkSpeed;
        break;
    case EnemyType::Grenadier:
        g.health = values_->grenadier.health;
        speed = values_->grenadier.walkSpeed;
        break;
    case EnemyType::Sniper:
        g.health = values_->sniperEnemy.health;
        speed = values_->sniperEnemy.walkSpeed;
        break;
    case EnemyType::Bomber:
        g.health = values_->bomber.health;
        speed = values_->bomber.walkSpeed;
        break;
    case EnemyType::Shieldbearer:
        g.health = values_->shieldbearer.health;
        g.shieldWindow = true;
        g.shieldOpen = 0.0f;
        intern.windowRem = values_->shieldbearer.windowHp;
        speed = values_->shieldbearer.walkSpeed;
        break;
    case EnemyType::Pyro:
        g.health = values_->pyro.health;
        g.tankIntact = true;
        g.flameActive = false;
        intern.tankRem = values_->pyro.tankHp;
        intern.fireGrenadeCooldown = 2.5f;
        speed = values_->pyro.walkSpeed;
        break;
    case EnemyType::Phantom:
        g.health = values_->phantom.health;
        intern.jukeSide = rng_.nextInt(2) == 0 ? 1.0f : -1.0f;
        intern.jukeTimer = values_->phantom.zigzagInterval;
        intern.teleportCooldown = 0.0f;
        speed = values_->phantom.walkSpeed;
        break;
    case EnemyType::Technician:
        g.health = values_->technician.health;
        g.droneActive = true;
        g.shieldFieldActive = true;
        g.droneHpFraction = 1.0f;
        intern.droneRem = values_->technician.droneHp;
        intern.sentryCooldown = 2.0f;
        intern.empCooldown = 4.0f;
        speed = values_->technician.walkSpeed;
        break;
    case EnemyType::CommanderVex:
        g.health = values_->commanderVex.health;
        intern.guaranteedLoot = true;
        speed = values_->commanderVex.walkSpeed;
        break;
    case EnemyType::K9:
        g.health = values_->k9.health;
        intern.jukeSide = rng_.nextInt(2) == 0 ? 1.0f : -1.0f;
        intern.jukeTimer = values_->k9.zigzagInterval;
        intern.shoutTimer = rng_.range(0.4f, 1.2f);
        speed = values_->k9.walkSpeed;
        break;
    }
    if (map_.fortress && type != EnemyType::CommanderVex) {
        const float baseScale = isBossEnemy(type) ? std::clamp(values_->fortress.hordeBossHpScale, 0.1f, 2.5f)
                                                  : std::clamp(values_->fortress.hordeEnemyHpScale, 0.1f, 2.5f);
        // Progressive toughness per wave in Operation Fortress (+5% HP per wave after Wave 1)
        // so enemies stay dangerous and reward Overclock & Lv.5/6 turret upgrades.
        const float waveScale = 1.0f + 0.05f * static_cast<float>(std::max(s_.waves.wave - 1, 0));
        g.health = std::max(10.0f, std::round(g.health * baseScale * waveScale));
    }
    intern.maxHealth = g.health;
    g.maxHealth = g.health;
    if (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive) {
        speed *= values_->waveRisk.aggressiveSpeedFactor;
    }
    speed *= overdriveEnemySpeedFactor(g);
    // Climbable enemy types: agile melee & infantry (Rusher, Soldier, Infiltrator, Bomber, Phantom).
    // Heavily armored / shield-bearing / ranged specialists intentionally do not climb.
    const bool canClimb = type == EnemyType::Rusher || type == EnemyType::Soldier || type == EnemyType::Infiltrator ||
                          type == EnemyType::Bomber || type == EnemyType::Phantom || type == EnemyType::K9;
    Navigation& targetNav = navFor(type);
    const bool avoidBldgs = type == EnemyType::Sniper || type == EnemyType::CommanderVex;
    intern.agent = targetNav.addAgent(pos, speed, avoidBldgs, canClimb); // Sniper & VEX never enter buildings
    if (intern.agent < 0) {
        // No room on navmesh: release enemy slot again.
        g.alive = false;
        intern.free = true;
        return -1;
    }
    g.figure.pos = targetNav.position(intern.agent);
    intern.ai = Ai::Search;
    intern.searchCenter = s_.player.pos;
    if (const auto center = targetNav.randomPoint(s_.player.pos, values_->perception.searchRadius, rng_);
        center && (!avoidBldgs || !inBuilding(*center))) {
        intern.searchCenter = *center;
    } else if (const auto spread = scatterOnMap(avoidBldgs, &targetNav)) {
        intern.searchCenter = *spread;
    }
    intern.aiTimer = 0.0f;
    intern.lastPos = intern.searchCenter;
    const bool activeVexAlive = s_.vex.active && s_.vex.soldierIndex >= 0 &&
                                static_cast<std::size_t>(s_.vex.soldierIndex) < s_.soldiers.size() &&
                                s_.soldiers[static_cast<std::size_t>(s_.vex.soldierIndex)].alive;
    if (type == EnemyType::CommanderVex && !activeVexAlive) {
        initVexState(static_cast<int>(index), 1, true);
    }
    return static_cast<int>(index);
}

// Killed enemies: after a while the slot becomes free (the body stays on the ground longer, M5a).
void Game::clearEnemies() {
    for (std::size_t i = 0; i < soldiers_.size(); ++i) {
        SoldierInternal& intern = soldiers_[i];
        SoldierState& g = s_.soldiers[i];
        if (intern.free || g.alive) continue;
        intern.respawn -= DT;
        if (intern.respawn > 0.0f) continue;
        leaveCorpse(i); // body stays on ground (M5a), slot becomes free as before
        intern.free = true;
    }
}

} // namespace milly
