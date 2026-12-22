// Milly v4.0 "Operation Fortress": Cash Economy ($), Pause-Only Shop,
// Weapon Slot Overclock (Lv.1-3), Permanent K9 Pack (Lv.1-4), Warzone Loadout Drop,
// Wave 3+ Tactical Break (30 s + Ready 3 s skip), and Base Support hooks.
#include "core/game.h"

#include "core/game_helpers.h"
#include "core/tick.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace milly {

using namespace game_helpers;

namespace {

constexpr std::size_t MAX_WORLD_OBJECTS = 24;

bool isShopKillstreak(KillstreakKind kind) {
    return kind == KillstreakKind::Uav || kind == KillstreakKind::MortarStrike ||
           kind == KillstreakKind::A10Strafe || kind == KillstreakKind::Napalm ||
           kind == KillstreakKind::JuggernautSuit;
}

int baseCashForEnemy(const FortressValues& fv, EnemyType type) {
    switch (type) {
    case EnemyType::Soldier: return fv.killSoldier;
    case EnemyType::Rusher: return fv.killRusher;
    case EnemyType::Armored: return fv.killArmored;
    case EnemyType::K9: return fv.killK9;
    case EnemyType::CommanderVex: return fv.killVex;
    case EnemyType::Juggernaut:
    case EnemyType::Pyro:
    case EnemyType::Phantom:
    case EnemyType::Technician:
        return fv.killMiniboss;
    case EnemyType::Infiltrator:
    case EnemyType::Grenadier:
    case EnemyType::Sniper:
    case EnemyType::Bomber:
    case EnemyType::Shieldbearer:
        return fv.killSpecialist;
    }
    return fv.killSoldier;
}

} // namespace

float Game::fortressCashBonusFactor(const PerkEffect& pk, const Loadout& lo) const {
    if (!map_.fortress || pvpActive_ || map_.pvp) return 1.0f;
    if (std::fabs(pk.cashBonusFactor - 1.0f) > 1.0e-4f) return std::max(pk.cashBonusFactor, 0.1f);
    float bonus = 0.0f;
    for (const std::string& id : lo.perks) {
        if (const PerkValues* pv = findPerk(*values_, id)) bonus += pv->cashBonus;
    }
    return std::max(1.0f + bonus, 0.1f);
}

float Game::fortressShopStreakCostFactor(const PerkEffect& pk, const Loadout& lo) const {
    if (!map_.fortress || pvpActive_ || map_.pvp) return 1.0f;
    if (std::fabs(pk.shopStreakCostFactor - 1.0f) > 1.0e-4f) return std::clamp(pk.shopStreakCostFactor, 0.1f, 2.0f);
    float mod = 0.0f;
    for (const std::string& id : lo.perks) {
        if (const PerkValues* pv = findPerk(*values_, id)) mod += pv->shopStreakDiscount;
    }
    return std::clamp(1.0f + mod, 0.1f, 2.0f);
}

float Game::fortressK9HpFactor(const PerkEffect& pk, const Loadout& lo) const {
    if (!map_.fortress || pvpActive_ || map_.pvp) return 1.0f;
    if (std::fabs(pk.k9HpFactor - 1.0f) > 1.0e-4f) return std::max(pk.k9HpFactor, 0.1f);
    float mod = 0.0f;
    for (const std::string& id : lo.perks) {
        if (const PerkValues* pv = findPerk(*values_, id)) mod += pv->k9Hp;
    }
    return std::max(1.0f + mod, 0.1f);
}

float Game::fortressK9DamageFactor(const PerkEffect& pk, const Loadout& lo) const {
    if (!map_.fortress || pvpActive_ || map_.pvp) return 1.0f;
    if (std::fabs(pk.k9DamageFactor - 1.0f) > 1.0e-4f) return std::max(pk.k9DamageFactor, 0.1f);
    float mod = 0.0f;
    for (const std::string& id : lo.perks) {
        if (const PerkValues* pv = findPerk(*values_, id)) mod += pv->k9Damage;
    }
    return std::max(1.0f + mod, 0.1f);
}

float Game::fortressK9SpeedFactor(const PerkEffect& pk, const Loadout& lo) const {
    if (!map_.fortress || pvpActive_ || map_.pvp) return 1.0f;
    if (std::fabs(pk.k9SpeedFactor - 1.0f) > 1.0e-4f) return std::max(pk.k9SpeedFactor, 0.1f);
    float mod = 0.0f;
    for (const std::string& id : lo.perks) {
        if (const PerkValues* pv = findPerk(*values_, id)) mod += pv->k9Speed;
    }
    return std::max(1.0f + mod, 0.1f);
}

void Game::applyOverclockToWeapons() {
    if (!map_.waves || !map_.fortress || pvpActive_) return;
    const FortressValues& fv = values_->fortress;
    for (int slot = 0; slot < MAX_WEAPON_SLOTS; ++slot) {
        const int lv = std::clamp<int>(s_.player.fortress.overclock[static_cast<std::size_t>(slot)], 0,
                                       FORTRESS_OVERCLOCK_MAX);
        if (lv <= 0) continue;
        WeaponValues& w = weapons_[static_cast<std::size_t>(slot)];
        w.damage *= fv.overclockDmgFactor(lv);
        w.magazine = std::max(1, static_cast<int>(std::lround(static_cast<float>(w.magazine) * fv.overclockMagFactor(lv))));
        const float relF = std::clamp(fv.overclockReloadFactor(lv), 0.2f, 1.0f);
        w.reloadTime *= relF;
        w.reloadEmpty *= relF;
    }
    weapon_ = weapons_[static_cast<std::size_t>(std::clamp(s_.activeWeapon, 0, MAX_WEAPON_SLOTS - 1))];
}

int Game::fortressReadyThreshold() const {
    if (!coopActive_) return 1;
    const int n = std::max(coopPlayerCount(), 1);
    return n / 2 + 1;
}

void Game::awardFortressCash(int slot, int baseAmount, bool applyWarProfiteer) {
    if (!map_.waves || !map_.fortress || pvpActive_ || baseAmount == 0) return;

    auto creditActive = [&](int targetSlot) {
        int amount = baseAmount;
        if (amount > 0 && applyWarProfiteer) {
            const float factor = fortressCashBonusFactor(perk_, loadout_);
            amount = static_cast<int>(std::lround(static_cast<float>(amount) * factor));
        }
        if (amount == 0) return;
        s_.player.fortress.cash = std::max(0, s_.player.fortress.cash + amount);
        emit(EventKind::FortressCash, s_.player.pos);
        events_.back().value = amount;
        events_.back().player = static_cast<std::int8_t>(targetSlot);
    };

    if (!coopActive_) {
        creditActive(0);
        return;
    }
    if (slot < 0) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            const PlayerContextScope ctx(*this, p);
            creditActive(p);
        }
        return;
    }
    if (slot >= MAX_COOP_PLAYERS || !slots_[static_cast<std::size_t>(slot)].occupied) return;
    const PlayerContextScope ctx(*this, slot);
    creditActive(slot);
}

void Game::penalizeBleedoutCashLoss(int playerSlot) {
    if (!map_.waves || !map_.fortress || pvpActive_) return;
    const int before = s_.player.fortress.cash;
    if (before <= 0) return;
    const float ratio = std::clamp(values_->fortress.bleedoutPenaltyRatio, 0.0f, 1.0f);
    const int loss = static_cast<int>(std::lround(static_cast<float>(before) * ratio));
    if (loss <= 0) return;
    s_.player.fortress.cash = std::max(0, before - loss);
    emit(EventKind::FortressCash, s_.player.pos);
    events_.back().value = -loss;
    events_.back().player = static_cast<std::int8_t>(playerSlot);
}

void Game::spawnLoadoutDropCrate(int ownerSlot) {
    const PlayerState& ps = s_.player;
    const Vec3 fwd{std::sin(ps.yaw), 0.0f, std::cos(ps.yaw)};
    const Vec3 start = ps.pos + Vec3{0.0f, 0.85f, 0.0f};
    const RayHit wall = physics_.raycast(start, fwd, 2.5f);
    const float dist = wall.hit ? std::max(wall.distance - 0.55f, 0.65f) : 2.2f;
    Vec3 target = ps.pos + fwd * dist;
    const RayHit ground = physics_.raycast(target + Vec3{0.0f, 1.5f, 0.0f}, {0.0f, -1.0f, 0.0f}, 5.0f);
    if (ground.hit) target.y = ground.pos.y;

    if (s_.worldObjects.size() >= MAX_WORLD_OBJECTS) {
        auto it = std::find_if(s_.worldObjects.begin(), s_.worldObjects.end(), [](const WorldObject& o) {
            return o.kind != WorldObjectKind::SupplyCrate && o.kind != WorldObjectKind::LoadoutDrop;
        });
        if (it != s_.worldObjects.end()) s_.worldObjects.erase(it);
        else s_.worldObjects.erase(s_.worldObjects.begin());
    }

    WorldObject crate;
    crate.kind = WorldObjectKind::LoadoutDrop;
    crate.owner = static_cast<std::int8_t>(ownerSlot);
    crate.pos = target;
    crate.yaw = ps.yaw;
    crate.age = 0.0f;
    crate.duration = std::max(values_->fortress.loadoutDropDuration, 10.0f);
    crate.charges = MAX_COOP_PLAYERS;
    crate.usedMask = 0;
    s_.worldObjects.push_back(crate);
}

bool Game::consumePendingLoadoutDrop(int slot) {
    if (!map_.waves || pvpActive_) return false;
    if (!coopActive_) {
        if (!s_.player.fortress.loadoutDropPending) return false;
        s_.player.fortress.loadoutDropPending = false;
        return true;
    }
    if (slot < 0 || slot >= MAX_COOP_PLAYERS || !slots_[static_cast<std::size_t>(slot)].occupied) return false;
    PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    if (!sl.player.fortress.loadoutDropPending) return false;
    sl.player.fortress.loadoutDropPending = false;
    if (slot == activePlayer_) s_.player.fortress.loadoutDropPending = false;
    return true;
}

void Game::setLoadoutDropPresets(const std::array<Loadout, 5>& presets) {
    loadoutDropPresets_ = presets;
    hasLoadoutDropPresets_ = true;
}

bool Game::applyLoadoutDrop(int slot, const Loadout& loadout) {
    if (!map_.waves || pvpActive_) return false;

    auto applyInActiveContext = [&](int targetSlot) -> bool {
        if (s_.player.dead || s_.player.bledOut) return false;
        // Preserve fortress state (cash, slot overclock Lv.1-3, K9 pack Lv.1-4, breakReady),
        // combat vitals, and killstreak state across Warzone Loadout Drop weapon swaps.
        const FortressPlayerState savedFortress = s_.player.fortress;
        const float savedHp = s_.player.health;
        const float savedArmor = s_.player.armor;
        const int savedSparePlates = s_.player.sparePlates;
        const float savedFieldCharge = s_.player.fieldCharge;
        const int savedKillstreak = s_.player.killstreak;
        const std::uint8_t savedStreakMask = s_.player.streakReadyMask;

        setLoadout(loadout);

        s_.player.fortress = savedFortress;
        s_.player.fortress.loadoutDropPending = false;
        s_.player.health = std::min(savedHp, s_.player.healthMax);
        const ArmorValues& av = values_->armor;
        const float armorFactor = s_.waves.hardcore ? values_->hardcore.playerArmorFactor : 1.0f;
        s_.player.armorMax = static_cast<float>(av.plates + perk_.vestPlates) * av.pointsPerPlate * armorFactor;
        s_.player.armor = std::min(savedArmor, s_.player.armorMax);
        s_.player.sparePlates = savedSparePlates;
        s_.player.fieldCharge = savedFieldCharge;
        s_.player.killstreak = savedKillstreak;
        s_.player.streakReadyMask = savedStreakMask;
        // Re-apply overclock explicitly in case setLoadout sanitized/rebuilt slots.
        computeWeapons();
        refillWeapon();
        updatePlayerBuffs();

        emit(EventKind::FortressShop, s_.player.pos);
        events_.back().value = FORTRESS_SHOP_EV_LOADOUT_APPLIED;
        events_.back().player = static_cast<std::int8_t>(targetSlot);
        return true;
    };

    if (!coopActive_) {
        return applyInActiveContext(0);
    }
    if (slot < 0 || slot >= MAX_COOP_PLAYERS || !slots_[static_cast<std::size_t>(slot)].occupied) return false;
    const PlayerContextScope ctx(*this, slot);
    return applyInActiveContext(slot);
}

void Game::respawnPermanentK9Packs() {
    if (!map_.waves || !map_.fortress || pvpActive_) return;
    if (!coopActive_) {
        if (s_.player.fortress.k9PackLevel > 0) {
            ksK9SyncPermanentPack(0, true);
        }
        return;
    }
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied || sl.player.fortress.k9PackLevel == 0) continue;
        ksK9SyncPermanentPack(p, true);
    }
}

void Game::activateShopKillstreak(int ownerSlot, KillstreakKind kind) {
    // Killstreaks are disabled in Operation Fortress (no earned or shop-bought killstreaks).
    (void)ownerSlot;
    (void)kind;
    return;
}

void Game::initFortressSectors() {
    if (!map_.waves || !map_.fortress || pvpActive_) return;

    const FortressValues& fv = values_->fortress;

    // Ensure pad IDs are populated from tick 0 and clear stale defense handles/timers.
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        s_.fortress.pads[static_cast<std::size_t>(i)].padId = static_cast<std::uint8_t>(i);
    }
    resetFortressDefenseState();

    // Credit Wave 1 starting cash & unlock Central Yard fortification pads from Wave 1 when configured.
    if (!coopActive_) {
        s_.player.fortress.cash = std::max(0, fv.startCash);
    }
    if (fv.tacticalBreakWave <= 1) {
        s_.fortress.fortificationOnline = true;
    }

    // Clear any previously registered gate, Main Base & Outpost bodies before re-registering.
    if (mainBaseHandle_ > 0) {
        physics_.removeBox(mainBaseHandle_);
        mainBaseHandle_ = 0;
    }
    mainBaseHitFlashRem_ = 0.0f;
    mainBaseAlertCd_ = 0.0f;
    s_.fortress.mainBaseHp = 0.0f;
    s_.fortress.mainBaseHpMax = 0.0f;
    s_.fortress.mainBaseDamagedWave = false;
    s_.fortress.mainBaseHitFlash = false;

    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        if (sectorGateHandles_[idx] > 0) {
            physics_.removeBox(sectorGateHandles_[idx]);
            sectorGateHandles_[idx] = 0;
        }
        if (sectorBackGateHandles_[idx] > 0) {
            physics_.removeBox(sectorBackGateHandles_[idx]);
            sectorBackGateHandles_[idx] = 0;
        }
        if (sectorBaseHandles_[idx] > 0) {
            physics_.removeBox(sectorBaseHandles_[idx]);
            sectorBaseHandles_[idx] = 0;
        }
        sectorBaseHitFlashRem_[idx] = 0.0f;
        sectorBaseAlertCd_[idx] = 0.0f;
        s_.fortress.baseHp[idx] = 0.0f;
        s_.fortress.baseHpMax[idx] = 0.0f;
    }
    s_.fortress.sectorLostMask = 0;
    s_.fortress.sectorUnlockTokens = 0;
    s_.fortress.sectorTokenMilestoneMask = 0;
    s_.fortress.baseDamagedWaveMask = 0;
    s_.fortress.baseHitFlashMask = 0;
    s_.fortress.baseDestroyed = false;
    s_.fortress.destroyedBaseSector = -1;
    s_.fortress.activeRouteMask = 0;
    s_.fortress.nextWaveRouteMask = 0;
    s_.fortress.nextWaveEnemyCount = 0;
    s_.fortress.nextWaveBomberCount = 0;
    s_.fortress.nextWaveBossCount = 0;
    s_.fortress.nextWaveVex = false;
    s_.fortress.victoryReached = false;
    s_.fortress.victoryChoiceActive = false;
    s_.fortress.endlessMode = false;
    s_.fortress.victoryVoteClaimMask = 0;
    s_.fortress.victoryVoteEndlessMask = 0;
    fortressPlannedWave_ = 0;
    fortressPrevRouteMask_ = 0;
    fortressUsedDirMask_ = 0;

    // Activate Central Yard Main Command Base from Wave 1 (destroying this ends the round).
    if (map_.hasMainBase) {
        const float maxMainHp = std::max(fv.mainBaseHpMax, 100.0f);
        s_.fortress.mainBaseHpMax = maxMainHp;
        s_.fortress.mainBaseHp = maxMainHp;
        Block hqBox;
        hqBox.center = map_.mainBasePos + Vec3{0.0f, 1.35f, 0.0f};
        hqBox.size = {2.0f, 2.7f, 2.0f};
        hqBox.color = 0x2A3B4C;
        hqBox.kind = BlockKind::Metal;
        mainBaseHandle_ = physics_.addBox(hqBox);
    }

    if (!map_.sectors.empty()) {
        // Ensure nav_ and navVex_ have sector polygon flags tagged (even if prepareWaves did not pass map_.sectors).
        bool needsSectorNavBuild = !nav_.ready();
        if (!needsSectorNavBuild) {
            const SectorDef& s0 = map_.sectors.front();
            const Vec3 probe{0.5f * (s0.x0 + s0.x1), 0.0f, 0.5f * (s0.z0 + s0.z1)};
            if (nav_.unlockedSectors() == 0 && nav_.nearestPoint(probe, 2.5f).has_value()) {
                needsSectorNavBuild = true;
            }
        }
        if (needsSectorNavBuild) {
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
            vexDims.radius = 2.0f;
            vexDims.height = 6.9f;
            vexDims.stepHeight = 0.6f;
            vexDims.climbEnabled = false;
            if (navVex_.build(blocks, vexDims, nullptr, {}, map_.buildings, map_.sectors)) {
                navVex_.removeIslands(map_.playerSpawn);
            }
        }

        // Register dynamic Jolt physics boxes for every locked outer sector gate & back-passage.
        for (const SectorDef& sec : map_.sectors) {
            if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
            const std::size_t idx = static_cast<std::size_t>(sec.id);
            const bool unlocked = (s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u;
            if (unlocked) continue;
            if (sec.gateBlock.size.x > 0.0f && sec.gateBlock.size.y > 0.0f && sec.gateBlock.size.z > 0.0f) {
                sectorGateHandles_[idx] = physics_.addBox(sec.gateBlock);
            }
            if (sec.backGateBlock.size.x > 0.0f && sec.backGateBlock.size.y > 0.0f && sec.backGateBlock.size.z > 0.0f) {
                sectorBackGateHandles_[idx] = physics_.addBox(sec.backGateBlock);
            }
        }
        nav_.setUnlockedSectors(s_.fortress.sectorUnlockedMask);
        navVex_.setUnlockedSectors(s_.fortress.sectorUnlockedMask);
    }

    // Plan Wave 1 attack route & enemy forecast immediately for Prep HUD display.
    planFortressNextWave(1);
}

Vec3 Game::fortressBasePos(int baseId) const {
    if (baseId == FORTRESS_MAIN_BASE_ID) {
        return map_.hasMainBase ? map_.mainBasePos : map_.playerSpawn;
    }
    if (baseId >= 0 && baseId < FORTRESS_SECTOR_COUNT && static_cast<std::size_t>(baseId) < map_.sectors.size()) {
        return map_.sectors[static_cast<std::size_t>(baseId)].basePos;
    }
    return map_.playerSpawn;
}

bool Game::isFortressBaseActive(int baseId) const {
    if (!map_.waves || !map_.fortress || pvpActive_ || s_.fortress.baseDestroyed) return false;
    if (baseId == FORTRESS_MAIN_BASE_ID) {
        return map_.hasMainBase && s_.fortress.mainBaseHp > 0.0f;
    }
    if (baseId < 0 || baseId >= FORTRESS_SECTOR_COUNT || static_cast<std::size_t>(baseId) >= map_.sectors.size()) {
        return false;
    }
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << baseId);
    return (s_.fortress.sectorUnlockedMask & bit) != 0u &&
           (s_.fortress.sectorLostMask & bit) == 0u &&
           s_.fortress.baseHp[static_cast<std::size_t>(baseId)] > 0.0f;
}

void Game::unlockFortressSector(int sectorId, int actorSlot) {
    if (!map_.waves || !map_.fortress || pvpActive_ || sectorId < 0 || sectorId >= FORTRESS_SECTOR_COUNT) return;
    const std::size_t idx = static_cast<std::size_t>(sectorId);
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << sectorId);
    if ((s_.fortress.sectorUnlockedMask & bit) != 0u) return;

    const SectorDef* secDef = nullptr;
    for (const SectorDef& sec : map_.sectors) {
        if (sec.id == sectorId) {
            secDef = &sec;
            break;
        }
    }

    s_.fortress.sectorUnlockedMask = static_cast<std::uint8_t>(s_.fortress.sectorUnlockedMask | bit);
    s_.fortress.sectorLostMask = static_cast<std::uint8_t>(s_.fortress.sectorLostMask & ~bit);

    if (sectorGateHandles_[idx] > 0) {
        physics_.removeBox(sectorGateHandles_[idx]);
        sectorGateHandles_[idx] = 0;
    }
    if (sectorBackGateHandles_[idx] > 0) {
        physics_.removeBox(sectorBackGateHandles_[idx]);
        sectorBackGateHandles_[idx] = 0;
    }

    // Activate this sector's defendable Outpost Reactor (full HP + solid Jolt collider box).
    const float maxHp = std::max(values_->fortress.baseHpMax, 100.0f);
    s_.fortress.baseHpMax[idx] = maxHp;
    s_.fortress.baseHp[idx] = maxHp;
    s_.fortress.baseDamagedWaveMask = static_cast<std::uint8_t>(s_.fortress.baseDamagedWaveMask & ~bit);
    s_.fortress.baseHitFlashMask = static_cast<std::uint8_t>(s_.fortress.baseHitFlashMask & ~bit);
    sectorBaseHitFlashRem_[idx] = 0.0f;
    sectorBaseAlertCd_[idx] = 0.0f;
    if (secDef && sectorBaseHandles_[idx] <= 0) {
        Block reactorBox;
        reactorBox.center = secDef->basePos + Vec3{0.0f, 1.2f, 0.0f};
        reactorBox.size = {1.6f, 2.4f, 1.6f};
        reactorBox.color = 0x2A3B4C;
        reactorBox.kind = BlockKind::Metal;
        sectorBaseHandles_[idx] = physics_.addBox(reactorBox);
    }

    nav_.setUnlockedSectors(s_.fortress.sectorUnlockedMask);
    navVex_.setUnlockedSectors(s_.fortress.sectorUnlockedMask);

    const Vec3 evPos = secDef ? secDef->basePos : s_.player.pos;
    emit(EventKind::FortressSector, evPos, 1.0f);
    events_.back().value = (sectorId & 0x0F) | FORTRESS_SEC_EV_UNLOCKED;
    events_.back().player = static_cast<std::int8_t>(actorSlot);
}

void Game::grantFortressSectorTokensForWave(int waveNumber) {
    if (!map_.waves || !map_.fortress || pvpActive_ || map_.sectors.empty() || waveNumber <= 0) return;
    const FortressValues& fv = values_->fortress;
    int unlockedCount = 0;
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        if ((s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << i)) != 0u) ++unlockedCount;
    }
    for (int m = 0; m < FORTRESS_SECTOR_COUNT; ++m) {
        const std::uint8_t mBit = static_cast<std::uint8_t>(1u << m);
        if ((s_.fortress.sectorTokenMilestoneMask & mBit) != 0u) continue;
        const int cfgWave = fv.sectorUnlockWave(m);
        const int fallbackWave = (static_cast<std::size_t>(m) < map_.sectors.size())
                                     ? map_.sectors[static_cast<std::size_t>(m)].unlockWave
                                     : (3 + m * 4);
        const int unlockW = cfgWave > 0 ? cfgWave : fallbackWave;
        if (waveNumber >= unlockW) {
            s_.fortress.sectorTokenMilestoneMask = static_cast<std::uint8_t>(s_.fortress.sectorTokenMilestoneMask | mBit);
            if (unlockedCount + static_cast<int>(s_.fortress.sectorUnlockTokens) < FORTRESS_SECTOR_COUNT) {
                ++s_.fortress.sectorUnlockTokens;
                emit(EventKind::FortressSector, s_.player.pos, 1.0f);
                events_.back().value = (m & 0x0F) | FORTRESS_SEC_EV_TOKEN_GRANTED;
                events_.back().player = -1;
            }
        }
    }
}

void Game::autoUnlockFortressSectorsForWave(int waveNumber) {
    // Player-chosen sector progression: milestone waves grant free Sector Unlock Tokens
    // so the player decides WHICH sector opens next (via [E] at any gate or Base-Command HQ).
    grantFortressSectorTokensForWave(waveNumber);
}

bool Game::damageSectorBase(int baseId, float damage, bool isBomber) {
    if (!map_.waves || !map_.fortress || pvpActive_ || damage <= 0.0f) return false;
    if (s_.fortress.baseDestroyed) return false;

    const float mult = isBomber ? 2.5f : 1.0f;
    const float effDmg = damage * mult;

    // 1. Central Yard Main Command Base (FORTRESS_MAIN_BASE_ID = 4) -> fatal Game Over if destroyed!
    if (baseId == FORTRESS_MAIN_BASE_ID) {
        if (!map_.hasMainBase || s_.fortress.mainBaseHp <= 0.0f) return false;
        // Full 360° Main Base Perimeter Wall intercepts ALL attacks aimed at the Main Base until breached!
        for (const PadDef& pd : map_.pads) {
            if (!isMainBaseWallPadDef(pd.sectorId, pd.padType)) continue;
            const int wallPadId = static_cast<int>(pd.padId);
            if (wallPadId >= 0 && wallPadId < FORTRESS_PAD_COUNT &&
                s_.fortress.pads[static_cast<std::size_t>(wallPadId)].active() &&
                s_.fortress.pads[static_cast<std::size_t>(wallPadId)].hp > 0.0f) {
                damageFortressPad(wallPadId, damage, isBomber);
                return false;
            }
        }
        if (baseInvulnerable_) return false; // after the wall check: walls keep taking damage
        const Vec3 basePos = map_.mainBasePos;
        s_.fortress.mainBaseHp = std::max(0.0f, s_.fortress.mainBaseHp - effDmg);
        s_.fortress.mainBaseDamagedWave = true;
        s_.fortress.mainBaseHitFlash = true;
        mainBaseHitFlashRem_ = 1.5f;

        if (s_.fortress.mainBaseHp <= 0.0f) {
            if (mainBaseHandle_ > 0) {
                physics_.removeBox(mainBaseHandle_);
                mainBaseHandle_ = 0;
            }
            s_.fortress.baseDestroyed = true;
            s_.fortress.destroyedBaseSector = static_cast<std::int8_t>(FORTRESS_MAIN_BASE_ID);

            const Vec3 blastPos = basePos + Vec3{0.0f, 1.35f, 0.0f};
            s_.explosions.push_back({blastPos, 12.0f, 0.0f});
            emit(EventKind::Explosion, blastPos, 12.0f);
            events_.back().value = EXPLOSION_FORTRESS;
            events_.back().player = -1;

            emit(EventKind::FortressSector, basePos, 1.0f);
            events_.back().value = (FORTRESS_MAIN_BASE_ID & 0x0F) | FORTRESS_SEC_EV_BASE_DESTROYED;
            events_.back().player = -1;

            if (s_.waves.phase != WavePhase::End && s_.waves.phase != WavePhase::Off) {
                s_.waves.phase = WavePhase::End;
                queue_.clear();
                removeAllSentries();
                emit(EventKind::RoundOver, basePos, static_cast<float>(s_.waves.wave));
                if (coopActive_) events_.back().player = -1;
            }
            return true;
        }

        if (mainBaseAlertCd_ <= 0.0f) {
            mainBaseAlertCd_ = 4.0f;
            emit(EventKind::FortressSector, basePos, 1.0f);
            events_.back().value = (FORTRESS_MAIN_BASE_ID & 0x0F) | FORTRESS_SEC_EV_BASE_ATTACK;
            events_.back().player = -1;
        }
        return false;
    }

    // 2. Outer Sector Outpost (baseId 0..3) -> falling loses sector & all its build pads, NOT the round!
    if (baseId < 0 || baseId >= FORTRESS_SECTOR_COUNT) return false;
    const std::size_t idx = static_cast<std::size_t>(baseId);
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << baseId);
    if ((s_.fortress.sectorUnlockedMask & bit) == 0u || (s_.fortress.sectorLostMask & bit) != 0u) return false;
    if (s_.fortress.baseHp[idx] <= 0.0f || baseInvulnerable_) return false;

    const SectorDef* secDef = nullptr;
    for (const SectorDef& sec : map_.sectors) {
        if (sec.id == baseId) {
            secDef = &sec;
            break;
        }
    }
    const Vec3 basePos = secDef ? secDef->basePos : s_.player.pos;

    s_.fortress.baseHp[idx] = std::max(0.0f, s_.fortress.baseHp[idx] - effDmg);
    s_.fortress.baseDamagedWaveMask = static_cast<std::uint8_t>(s_.fortress.baseDamagedWaveMask | bit);
    s_.fortress.baseHitFlashMask = static_cast<std::uint8_t>(s_.fortress.baseHitFlashMask | bit);
    sectorBaseHitFlashRem_[idx] = 1.5f;

    if (s_.fortress.baseHp[idx] <= 0.0f) {
        if (sectorBaseHandles_[idx] > 0) {
            physics_.removeBox(sectorBaseHandles_[idx]);
            sectorBaseHandles_[idx] = 0;
        }
        s_.fortress.sectorLostMask = static_cast<std::uint8_t>(s_.fortress.sectorLostMask | bit);

        // Collapse every built structure inside the fallen sector and disable its build pads.
        for (const PadDef& pd : map_.pads) {
            if (pd.sectorId != baseId) continue;
            const int pid = static_cast<int>(pd.padId);
            if (pid < 0 || pid >= FORTRESS_PAD_COUNT) continue;
            FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(pid)];
            const bool wasActive = pad.active();
            clearFortressBarricadeBox(pid);
            std::erase_if(fortressAutoMines_,
                          [pid](const FortressAutoMine& m) { return static_cast<int>(m.padId) == pid; });
            pad = FortressPadState{};
            pad.padId = static_cast<std::uint8_t>(pid);
            padInternal_[static_cast<std::size_t>(pid)] = FortressPadInternal{};
            if (wasActive) {
                emit(EventKind::FortressPad, pd.pos, 1.0f);
                events_.back().value = packFortressPadEventValue(pid, FORTRESS_PAD_EV_COLLAPSE);
                events_.back().player = -1;
            }
        }

        const Vec3 blastPos = basePos + Vec3{0.0f, 1.2f, 0.0f};
        s_.explosions.push_back({blastPos, 10.0f, 0.0f});
        emit(EventKind::Explosion, blastPos, 10.0f);
        events_.back().value = EXPLOSION_FORTRESS;
        events_.back().player = -1;

        emit(EventKind::FortressSector, basePos, 1.0f);
        events_.back().value = (baseId & 0x0F) | FORTRESS_SEC_EV_BASE_DESTROYED;
        events_.back().player = -1;
        return true;
    }

    if (sectorBaseAlertCd_[idx] <= 0.0f) {
        sectorBaseAlertCd_[idx] = 4.0f;
        emit(EventKind::FortressSector, basePos, 1.0f);
        events_.back().value = (baseId & 0x0F) | FORTRESS_SEC_EV_BASE_ATTACK;
        events_.back().player = -1;
    }
    return false;
}

int Game::findNearestSectorBase(Vec3 pos, float maxDist) const {
    if (!map_.waves || !map_.fortress || pvpActive_ || s_.fortress.baseDestroyed) return -1;
    int bestBase = -1;
    float bestDist = maxDist + 0.001f;
    if (isFortressBaseActive(FORTRESS_MAIN_BASE_ID)) {
        const float d = horizontalDistance(pos, map_.mainBasePos);
        if (d < bestDist) {
            bestDist = d;
            bestBase = FORTRESS_MAIN_BASE_ID;
        }
    }
    for (const SectorDef& sec : map_.sectors) {
        if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
        if (!isFortressBaseActive(sec.id)) continue;
        const float d = horizontalDistance(pos, sec.basePos);
        if (d < bestDist) {
            bestDist = d;
            bestBase = sec.id;
        }
    }
    return bestBase;
}

int Game::findNearbyClosedSectorGate() const {
    if (!map_.waves || !map_.fortress || pvpActive_ || s_.fortress.baseDestroyed) return -1;
    if (s_.fortress.sectorUnlockTokens == 0) return -1;
    const PlayerState& ps = s_.player;
    if (ps.dead || ps.downed || ps.bledOut) return -1;
    int bestSec = -1;
    float bestDist = 4.0f;
    for (const SectorDef& sec : map_.sectors) {
        if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
        if ((s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u) continue;
        if (std::fabs(ps.pos.y - sec.gatePromptPos.y) > 2.2f) continue;
        const float dPrompt = horizontalDistance(ps.pos, sec.gatePromptPos);
        const float dGate = horizontalDistance(ps.pos, sec.gateBlock.center);
        const float d = std::min(dPrompt, dGate);
        if ((dPrompt <= 3.4f || dGate <= 3.8f) && d < bestDist) {
            bestDist = d;
            bestSec = sec.id;
        }
    }
    return bestSec;
}

bool Game::contributeFortressSector(int playerSlot, int sectorId) {
    if (!map_.waves || !map_.fortress || pvpActive_ || s_.fortress.baseDestroyed) return false;
    if (sectorId < 0 || sectorId >= FORTRESS_SECTOR_COUNT) return false;
    if (s_.fortress.sectorUnlockTokens == 0) return false;
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << sectorId);
    if ((s_.fortress.sectorUnlockedMask & bit) != 0u) return false;
    --s_.fortress.sectorUnlockTokens;
    unlockFortressSector(sectorId, playerSlot);
    return true;
}

int Game::fortressWaveEnemyCount(int waveNumber) const {
    const WaveValues& w = values_->waves;
    const FortressValues& fv = values_->fortress;
    const int n = std::max(waveNumber, 1);
    const int hordeBase = fv.hordeStartEnemies + fv.hordeEnemiesPerWave * (n - 1);
    const int legacyBase = w.startEnemies + w.enemiesPerWave * (n - 1);
    // Respect programmatic test overrides when waves.startEnemies was raised above the horde curve.
    const int baseEnemies = (w.startEnemies > fv.hordeStartEnemies) ? std::max(hordeBase, legacyBase) : hordeBase;
    if (coopActive_) {
        const float scaling = 1.0f + std::max(fv.hordeCoopScalePerPlayer, 0.0f) *
                                         static_cast<float>(std::max(coopPlayerCount() - 1, 0));
        return std::max(1, static_cast<int>(std::lround(static_cast<float>(baseEnemies) * scaling)));
    }
    return std::max(1, baseEnemies);
}

void Game::planFortressNextWave(int nextWave) {
    if (!map_.waves || !map_.fortress || pvpActive_) return;
    const int number = std::max(nextWave, 1);
    fortressPlannedWave_ = number;

    // 1. Activate ALL available cardinal directions (N/E/S/W) from Wave 1 onward so enemies
    // attack from every front instead of funneling into a single turret choke point.
    std::uint8_t availMask = 0u;
    for (const Vec3& gate : map_.entrances) {
        const int dir = cardinalDirection(gate);
        availMask = static_cast<std::uint8_t>(availMask | static_cast<std::uint8_t>(1u << dir));
    }
    if (availMask == 0u) {
        availMask = 0x0Fu;
    }
    const std::uint8_t routeMask = availMask;

    // 2. Compute upcoming wave enemy total, Bomber count, mini-boss count, and VEX Finale flag.
    const WaveValues& w = values_->waves;
    const int total = fortressWaveEnemyCount(number);
    int armored = number >= w.armoredFromWave ? 1 + (number - w.armoredFromWave) / std::max(w.armoredEvery, 1) : 0;
    int rushers = number >= w.rusherFromWave
                      ? static_cast<int>(std::lround(static_cast<float>(total) * w.rusherRatio))
                      : 0;
    armored = std::min(armored, total);
    rushers = std::min(rushers, total - armored);
    int slots = std::max((total - armored - rushers) / 2, 0);
    auto desired = [&](int from, int every, int maxCount) {
        return number >= from ? std::max(std::min(1 + (number - from) / std::max(every, 1), maxCount), 0) : 0;
    };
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
        for (std::size_t k = 0; k < specCount.size() && slots > 0; ++k) {
            if (specCount[k] < specDesired[k]) {
                ++specCount[k];
                --slots;
                assigned = true;
            }
        }
        if (!assigned) break;
    }

    const int bombers = specCount[8];
    const int bosses = specCount[0] + specCount[5] + specCount[6] + specCount[7];

    s_.fortress.nextWaveRouteMask = routeMask;
    s_.fortress.nextWaveEnemyCount = static_cast<std::uint16_t>(std::clamp(total, 0, 65535));
    s_.fortress.nextWaveBomberCount = static_cast<std::uint8_t>(std::clamp(bombers, 0, 255));
    s_.fortress.nextWaveBossCount = static_cast<std::uint8_t>(std::clamp(bosses, 0, 255));
    s_.fortress.nextWaveVex = isBossWave(number);
}

void Game::activateFortressWavePlan(int waveNumber) {
    if (!map_.waves || !map_.fortress || pvpActive_) return;
    if (fortressPlannedWave_ != waveNumber || s_.fortress.nextWaveRouteMask == 0u) {
        planFortressNextWave(waveNumber);
    }
    s_.fortress.activeRouteMask = s_.fortress.nextWaveRouteMask;
    fortressPrevRouteMask_ = s_.fortress.activeRouteMask;
}

void Game::triggerFortressWave20Victory() {
    if (!map_.waves || !map_.fortress || pvpActive_ || s_.fortress.victoryReached) return;
    s_.fortress.victoryReached = true;
    s_.fortress.victoryChoiceActive = true;
    s_.fortress.victoryVoteClaimMask = 0;
    s_.fortress.victoryVoteEndlessMask = 0;

    const int bonusXp = std::max(values_->fortress.victoryBonusXp, 0);
    if (bonusXp > 0) {
        if (!coopActive_) {
            s_.hud.xpTotal += bonusXp;
            s_.hud.xp.push_back({XpKind::Milestone, bonusXp, 0.0f});
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                if (!sl.occupied) continue;
                sl.hud.xpTotal += bonusXp;
                sl.hud.xp.push_back({XpKind::Milestone, bonusXp, 0.0f});
            }
            if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS &&
                slots_[static_cast<std::size_t>(activePlayer_)].occupied) {
                s_.hud = slots_[static_cast<std::size_t>(activePlayer_)].hud;
            }
        }
        ProgressEvent pe;
        pe.kind = ProgressEvent::Kind::Checkpoint;
        pe.xp = bonusXp;
        pe.wave = s_.waves.wave;
        pe.player = coopActive_ ? -1 : 0;
        progress_.push_back(pe);
    }

    emit(EventKind::FortressSector, fortressBasePos(FORTRESS_MAIN_BASE_ID), 1.0f);
    events_.back().value = (FORTRESS_MAIN_BASE_ID & 0x0F) | FORTRESS_SEC_EV_VICTORY;
    events_.back().player = -1;
}

void Game::resolveFortressVictoryChoice(bool claimVictory) {
    if (!s_.fortress.victoryChoiceActive) return;
    s_.fortress.victoryChoiceActive = false;
    s_.fortress.victoryVoteClaimMask = 0;
    s_.fortress.victoryVoteEndlessMask = 0;
    if (claimVictory) {
        s_.fortress.endlessMode = false;
        s_.fortress.breakReadyMask = 0;
        s_.waves.phase = WavePhase::End;
        queue_.clear();
        removeAllSentries();
        emit(EventKind::RoundOver, fortressBasePos(FORTRESS_MAIN_BASE_ID), static_cast<float>(s_.waves.wave));
        if (coopActive_) events_.back().player = -1;
    } else {
        s_.fortress.endlessMode = true;
        s_.waves.phase = WavePhase::Break;
        s_.waves.remaining = std::max(values_->fortress.tacticalBreakSec, values_->waves.intermission);
        planFortressNextWave(s_.waves.wave + 1);
    }
}

void Game::sandboxFortressGrant(FortressSandboxAction action, int slot) {
    if (!map_.waves || !map_.fortress || pvpActive_) return;
    switch (action) {
    case FortressSandboxAction::AddCash5000:
        awardFortressCash(slot, 5000, false);
        break;
    case FortressSandboxAction::UnlockAllSectors:
        s_.fortress.fortificationOnline = true;
        s_.fortress.sectorUnlockTokens = 0;
        for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
            unlockFortressSector(i, slot);
        }
        break;
    case FortressSandboxAction::RepairAllPads:
        for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
            FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(i)];
            pad.rebuildCooldown = 0.0f;
            padInternal_[static_cast<std::size_t>(i)].empRem = 0.0f;
            padInternal_[static_cast<std::size_t>(i)].hitFlashRem = 0.0f;
            pad.fxBits = static_cast<std::uint8_t>(pad.fxBits & ~(PAD_FX_EMP | PAD_FX_HIT_FLASH));
            if (pad.active()) {
                pad.hp = pad.hpMax;
            }
        }
        break;
    }
}

void Game::testSetWaveBreak(int completedWave, float remainingSec) {
    if (!map_.waves || pvpActive_) return;
    s_.waves.wave = std::max(completedWave, 1);
    s_.waves.phase = WavePhase::Break;
    const FortressValues& fv = values_->fortress;
    const float defaultDur =
        (map_.fortress && s_.waves.wave + 1 >= fv.tacticalBreakWave) ? fv.tacticalBreakSec : values_->waves.intermission;
    s_.waves.remaining = remainingSec >= 0.0f ? remainingSec : defaultDur;
    s_.fortress.breakReadyMask = 0;
    s_.player.fortress.breakReady = false;
    if (coopActive_) {
        for (PlayerSlot& sl : slots_) {
            if (sl.occupied) sl.player.fortress.breakReady = false;
        }
    }
    if (map_.fortress) {
        if (s_.waves.wave + 1 >= fv.tacticalBreakWave) {
            s_.fortress.fortificationOnline = true;
        }
        grantFortressSectorTokensForWave(s_.waves.wave + 1);
        planFortressNextWave(s_.waves.wave + 1);
    }
    fortressPrevPhase_ = WavePhase::Break;
    fortressPrevWave_ = s_.waves.wave;
}

void Game::handleFortressInput(const Input& in, int playerSlot) {
    if (!in.hasFortressCmd || !map_.waves || !map_.fortress || pvpActive_) return;
    const FortressCmd cmd = static_cast<FortressCmd>(in.fortressCmd);
    if (cmd == FortressCmd::None) return;

    PlayerState& ps = s_.player;
    const FortressValues& fv = values_->fortress;
    const bool alivePlayer = !ps.dead && !ps.downed && !ps.bledOut;
    const bool shopAllowed =
        (s_.waves.phase == WavePhase::Break || s_.waves.phase == WavePhase::Prep || wavesPaused_) && alivePlayer;

    auto spendCash = [&](int cost) -> bool {
        if (cost < 0 || ps.fortress.cash < cost) return false;
        ps.fortress.cash -= cost;
        if (cost > 0) {
            emit(EventKind::FortressCash, ps.pos);
            events_.back().value = -cost;
            events_.back().player = static_cast<std::int8_t>(playerSlot);
        }
        return true;
    };

    switch (cmd) {
    case FortressCmd::ReadyBreak: {
        if ((s_.waves.phase != WavePhase::Break && s_.waves.phase != WavePhase::Prep) || ps.bledOut ||
            s_.fortress.victoryChoiceActive) {
            return;
        }
        const std::uint16_t bit = static_cast<std::uint16_t>(1u << std::clamp(playerSlot, 0, MAX_COOP_PLAYERS - 1));
        ps.fortress.breakReady = !ps.fortress.breakReady;
        if (ps.fortress.breakReady) s_.fortress.breakReadyMask = static_cast<std::uint16_t>(s_.fortress.breakReadyMask | bit);
        else s_.fortress.breakReadyMask = static_cast<std::uint16_t>(s_.fortress.breakReadyMask & ~bit);

        int readyCount = 0;
        if (!coopActive_) {
            readyCount = ps.fortress.breakReady ? 1 : 0;
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
                if ((s_.fortress.breakReadyMask & static_cast<std::uint16_t>(1u << p)) != 0u) ++readyCount;
            }
        }
        if (readyCount >= fortressReadyThreshold()) {
            s_.waves.remaining = std::min(s_.waves.remaining, std::max(fv.readyCountdownSec, 1.0f));
        }
        emit(EventKind::FortressShop, ps.pos);
        events_.back().value = FORTRESS_SHOP_EV_BREAK_READY;
        events_.back().player = static_cast<std::int8_t>(playerSlot);
        return;
    }

    case FortressCmd::BuyLoadoutDrop: {
        if (!shopAllowed) return;
        if (!spendCash(fv.loadoutDropCost)) return;
        spawnLoadoutDropCrate(playerSlot);
        emit(EventKind::FortressShop, ps.pos);
        events_.back().value = FORTRESS_SHOP_EV_LOADOUT_DROP_CALL;
        events_.back().player = static_cast<std::int8_t>(playerSlot);
        return;
    }

    case FortressCmd::BuyOverclock: {
        if (!shopAllowed) return;
        const int slot = static_cast<int>(in.fortressArg0);
        const int maxSlots = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        if (slot < 0 || slot >= maxSlots) return;
        const int curLv = static_cast<int>(ps.fortress.overclock[static_cast<std::size_t>(slot)]);
        if (curLv >= FORTRESS_OVERCLOCK_MAX) return;
        const int cost = fv.overclockNextCost(curLv);
        if (!spendCash(cost)) return;

        ps.fortress.overclock[static_cast<std::size_t>(slot)] = static_cast<std::uint8_t>(curLv + 1);
        computeWeapons();
        // Refresh magazine capacity and refill the newly overclocked weapon slot cleanly.
        WeaponState& ws = s_.weaponSlots[static_cast<std::size_t>(slot)];
        const WeaponState newFull = fullWeapon(slot);
        ws.magazine = newFull.magazine;
        ws.ammo = newFull.magazine;
        if (ws.akimbo) ws.ammoLeft = newFull.magazine;
        ws.reserveMax = newFull.reserveMax;
        ws.reserve = newFull.reserveMax;
        if (slot == s_.activeWeapon) {
            s_.weapon.magazine = ws.magazine;
            s_.weapon.ammo = ws.ammo;
            if (s_.weapon.akimbo) s_.weapon.ammoLeft = ws.ammoLeft;
            s_.weapon.reserveMax = ws.reserveMax;
            s_.weapon.reserve = ws.reserve;
            s_.weapon.reloading = false;
            s_.weapon.reloadRatio = 0.0f;
            p_.reloadRem = 0.0f;
        }
        syncWeaponState();
        updatePlayerBuffs();
        emit(EventKind::FortressShop, ps.pos);
        events_.back().value = FORTRESS_SHOP_EV_OVERCLOCK;
        events_.back().player = static_cast<std::int8_t>(playerSlot);
        return;
    }

    case FortressCmd::BuyK9Pack: {
        if (!shopAllowed) return;
        const int curLv = static_cast<int>(ps.fortress.k9PackLevel);
        if (curLv >= FORTRESS_K9_PACK_MAX) return;
        const int cost = fv.k9NextCost(curLv);
        if (!spendCash(cost)) return;

        ps.fortress.k9PackLevel = static_cast<std::uint8_t>(curLv + 1);
        if (coopActive_ && playerSlot >= 0 && playerSlot < MAX_COOP_PLAYERS) {
            slots_[static_cast<std::size_t>(playerSlot)].player.fortress.k9PackLevel = ps.fortress.k9PackLevel;
        }
        ksK9SyncPermanentPack(playerSlot, false);
        emit(EventKind::FortressShop, ps.pos);
        events_.back().value = FORTRESS_SHOP_EV_K9_PACK;
        events_.back().player = static_cast<std::int8_t>(playerSlot);
        return;
    }

    case FortressCmd::BuyKillstreak: {
        // Killstreaks are completely disabled in Operation Fortress (no earned or shop-bought streaks).
        return;
    }

    case FortressCmd::BuyBaseSupport: {
        if (!shopAllowed) return;
        const auto support = static_cast<FortressBaseSupport>(in.fortressArg0);
        if (support == FortressBaseSupport::EmergencyRepair) {
            bool anyDamaged = false;
            for (const FortressPadState& pad : s_.fortress.pads) {
                if (pad.active() && pad.hp < pad.hpMax - 0.5f) {
                    anyDamaged = true;
                    break;
                }
            }
            if (!anyDamaged) return;
            if (!spendCash(fv.emergencyRepairCost)) return;
            for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
                FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(i)];
                if (pad.active() && pad.hp < pad.hpMax - 0.5f) {
                    pad.hp = pad.hpMax;
                    padInternal_[static_cast<std::size_t>(i)].hitFlashRem = 0.0f;
                    pad.fxBits = static_cast<std::uint8_t>(pad.fxBits & ~PAD_FX_HIT_FLASH);
                    const PadDef* pd = findFortressPadDef(i);
                    emit(EventKind::FortressPad, pd ? pd->pos : ps.pos, 1.0f);
                    events_.back().value = packFortressPadEventValue(i, FORTRESS_PAD_EV_REPAIR);
                    events_.back().player = static_cast<std::int8_t>(playerSlot);
                }
            }
            emit(EventKind::FortressShop, ps.pos);
            events_.back().value = FORTRESS_SHOP_EV_EMERGENCY_REPAIR;
            events_.back().player = static_cast<std::int8_t>(playerSlot);
        } else if (support == FortressBaseSupport::OverchargeNextWave) {
            if (s_.fortress.overchargeNextWave) return;
            if (!spendCash(fv.overchargeNextWaveCost)) return;
            s_.fortress.overchargeNextWave = true;
            emit(EventKind::FortressShop, ps.pos);
            events_.back().value = FORTRESS_SHOP_EV_OVERCHARGE_WAVE;
            events_.back().player = static_cast<std::int8_t>(playerSlot);
        }
        return;
    }

    case FortressCmd::UseLoadoutDropPreset: {
        if (!alivePlayer || !hasLoadoutDropPresets_) return;
        const int idx = static_cast<int>(in.fortressArg0);
        if (idx < 0 || idx >= 5) return;
        if (!consumePendingLoadoutDrop(playerSlot)) return;
        applyLoadoutDrop(playerSlot, loadoutDropPresets_[static_cast<std::size_t>(idx)]);
        return;
    }

    case FortressCmd::SandboxGrant: {
        if (!wavesPaused_) return;
        sandboxFortressGrant(static_cast<FortressSandboxAction>(in.fortressArg0), playerSlot);
        return;
    }

    case FortressCmd::ContributeSector: {
        contributeFortressSector(playerSlot, static_cast<int>(in.fortressArg0));
        return;
    }

    // M3 / M5 Pad Defense commands (allowed anytime during Combat, Break, or Sandbox once unlocked)
    case FortressCmd::PadBuild:
        if (alivePlayer) {
            handleFortressPadBuild(playerSlot, static_cast<int>(in.fortressArg0),
                                   static_cast<StructureKind>(in.fortressArg1));
        }
        return;

    case FortressCmd::PadUpgrade:
        if (alivePlayer) {
            handleFortressPadUpgrade(playerSlot, static_cast<int>(in.fortressArg0),
                                     static_cast<Tier3Branch>(in.fortressArg1));
        }
        return;

    case FortressCmd::PadRepair:
        if (alivePlayer) {
            handleFortressPadRepair(playerSlot, static_cast<int>(in.fortressArg0));
        }
        return;

    case FortressCmd::PadSell:
        if (alivePlayer) {
            handleFortressPadSell(playerSlot, static_cast<int>(in.fortressArg0));
        }
        return;

    case FortressCmd::PadSetPriority:
        if (alivePlayer) {
            handleFortressPadSetPriority(playerSlot, static_cast<int>(in.fortressArg0),
                                         static_cast<TargetPriority>(in.fortressArg1));
        }
        return;

    case FortressCmd::VictoryClaim:
    case FortressCmd::VictoryEndless: {
        if (!s_.fortress.victoryChoiceActive) return;
        const bool wantClaim = (cmd == FortressCmd::VictoryClaim);
        if (!coopActive_) {
            resolveFortressVictoryChoice(wantClaim);
            return;
        }
        const std::uint16_t bit = static_cast<std::uint16_t>(1u << std::clamp(playerSlot, 0, MAX_COOP_PLAYERS - 1));
        if (wantClaim) {
            s_.fortress.victoryVoteClaimMask = static_cast<std::uint16_t>(s_.fortress.victoryVoteClaimMask | bit);
            s_.fortress.victoryVoteEndlessMask = static_cast<std::uint16_t>(s_.fortress.victoryVoteEndlessMask & ~bit);
        } else {
            s_.fortress.victoryVoteEndlessMask = static_cast<std::uint16_t>(s_.fortress.victoryVoteEndlessMask | bit);
            s_.fortress.victoryVoteClaimMask = static_cast<std::uint16_t>(s_.fortress.victoryVoteClaimMask & ~bit);
        }
        int claimVotes = 0, endlessVotes = 0, totalPlayers = 0;
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            ++totalPlayers;
            const std::uint16_t pBit = static_cast<std::uint16_t>(1u << p);
            if ((s_.fortress.victoryVoteClaimMask & pBit) != 0u) ++claimVotes;
            if ((s_.fortress.victoryVoteEndlessMask & pBit) != 0u) ++endlessVotes;
        }
        const int needed = fortressReadyThreshold();
        if (claimVotes >= needed) {
            resolveFortressVictoryChoice(true);
        } else if (endlessVotes >= needed || (claimVotes + endlessVotes) >= std::max(totalPlayers, 1)) {
            resolveFortressVictoryChoice(claimVotes > endlessVotes);
        }
        return;
    }

    case FortressCmd::None:
        return;
    }
}

void Game::onFortressWaveBreakStarted() {
    const FortressValues& fv = values_->fortress;
    // 1. Wave-clear cash reward for all players.
    const int waveBonus = fv.waveClearBase + std::max(s_.waves.wave, 0) * fv.waveClearPerWave;
    if (waveBonus > 0) {
        awardFortressCash(-1, waveBonus, false);
    }

    // 1b. Main Base & Active Outpost wave-end rewards & light inter-wave regeneration (+12% max HP).
    // Strict 0-DMG Flawless Defense Bonus: ONLY intact bases that took 0 damage during the cleared wave earn cash!
    if (!s_.fortress.baseDestroyed) {
        const float regenFrac = std::clamp(fv.baseWaveRegenFraction, 0.0f, 1.0f);
        if (map_.hasMainBase && s_.fortress.mainBaseHp > 0.0f && s_.fortress.mainBaseHpMax > 0.0f) {
            if (!s_.fortress.mainBaseDamagedWave && fv.baseFlawlessBonus > 0) {
                awardFortressCash(-1, fv.baseFlawlessBonus, true);
                emit(EventKind::FortressSector, map_.mainBasePos, 1.0f);
                events_.back().value = (FORTRESS_MAIN_BASE_ID & 0x0F) | FORTRESS_SEC_EV_FLAWLESS_BONUS;
                events_.back().player = -1;
            }
            if (regenFrac > 0.0f && s_.fortress.mainBaseHp < s_.fortress.mainBaseHpMax) {
                s_.fortress.mainBaseHp = std::min(s_.fortress.mainBaseHpMax,
                                                  s_.fortress.mainBaseHp + s_.fortress.mainBaseHpMax * regenFrac);
            }
        }
        for (const SectorDef& sec : map_.sectors) {
            if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
            const std::size_t idx = static_cast<std::size_t>(sec.id);
            const std::uint8_t bit = static_cast<std::uint8_t>(1u << sec.id);
            if ((s_.fortress.sectorUnlockedMask & bit) == 0u || (s_.fortress.sectorLostMask & bit) != 0u) continue;
            if (s_.fortress.baseHp[idx] <= 0.0f || s_.fortress.baseHpMax[idx] <= 0.0f) continue;

            if ((s_.fortress.baseDamagedWaveMask & bit) == 0u && fv.baseFlawlessBonus > 0) {
                awardFortressCash(-1, fv.baseFlawlessBonus, true);
                emit(EventKind::FortressSector, sec.basePos, 1.0f);
                events_.back().value = (sec.id & 0x0F) | FORTRESS_SEC_EV_FLAWLESS_BONUS;
                events_.back().player = -1;
            }
            if (regenFrac > 0.0f && s_.fortress.baseHp[idx] < s_.fortress.baseHpMax[idx]) {
                s_.fortress.baseHp[idx] = std::min(s_.fortress.baseHpMax[idx],
                                                   s_.fortress.baseHp[idx] + s_.fortress.baseHpMax[idx] * regenFrac);
            }
        }
    }

    // 2. Reset per-break ready state & previous wave's overcharge flag (NO pad auto-heal!).
    s_.fortress.breakReadyMask = 0;
    s_.fortress.overchargeActive = false;
    for (FortressPadState& pad : s_.fortress.pads) {
        pad.fxBits = static_cast<std::uint8_t>(pad.fxBits & ~PAD_FX_OVERCHARGE);
    }
    s_.player.fortress.breakReady = false;
    if (coopActive_) {
        for (PlayerSlot& sl : slots_) {
            if (sl.occupied) sl.player.fortress.breakReady = false;
        }
    }

    // 3. Tactical break (30 s), "FORTIFICATION ONLINE", Sector Unlock Token grants & Next Wave Route Forecast.
    const int nextWave = s_.waves.wave + 1;
    if (nextWave >= fv.tacticalBreakWave) {
        s_.waves.remaining = std::max(s_.waves.remaining, fv.tacticalBreakSec);
        if (!s_.fortress.fortificationOnline) {
            s_.fortress.fortificationOnline = true;
            emit(EventKind::FortressOnline, s_.player.pos, 1.0f);
            if (coopActive_) events_.back().player = -1;
        }
    }
    grantFortressSectorTokensForWave(nextWave);
    planFortressNextWave(nextWave);

    // 4. Respawn fallen dogs of each player's permanent K9 pack at wave end.
    respawnPermanentK9Packs();
}

void Game::onFortressWaveCombatStarted() {
    s_.fortress.breakReadyMask = 0;
    s_.fortress.baseDamagedWaveMask = 0;
    s_.fortress.mainBaseDamagedWave = false;
    s_.player.fortress.breakReady = false;
    if (coopActive_) {
        for (PlayerSlot& sl : slots_) {
            if (sl.occupied) sl.player.fortress.breakReady = false;
        }
    }
    if (s_.waves.wave >= values_->fortress.tacticalBreakWave) {
        s_.fortress.fortificationOnline = true;
    }
    grantFortressSectorTokensForWave(s_.waves.wave);
    activateFortressWavePlan(s_.waves.wave);
    s_.fortress.overchargeActive = s_.fortress.overchargeNextWave;
    s_.fortress.overchargeNextWave = false;
    for (FortressPadState& pad : s_.fortress.pads) {
        if (pad.active() && s_.fortress.overchargeActive) {
            pad.fxBits = static_cast<std::uint8_t>(pad.fxBits | PAD_FX_OVERCHARGE);
        } else {
            pad.fxBits = static_cast<std::uint8_t>(pad.fxBits & ~PAD_FX_OVERCHARGE);
        }
    }
}

void Game::updateFortressWorldTick() {
    if (!map_.waves || !map_.fortress || pvpActive_) return;

    // Ensure pad IDs are initialized deterministically.
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        s_.fortress.pads[static_cast<std::size_t>(i)].padId = static_cast<std::uint8_t>(i);
    }

    // Keep dynamic gate Physics bodies & NavMesh sector filters synced with sectorUnlockedMask.
    bool navSyncNeeded = false;
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        const bool unlocked = (s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << i)) != 0u;
        if (unlocked && (sectorGateHandles_[idx] > 0 || sectorBackGateHandles_[idx] > 0)) {
            if (sectorGateHandles_[idx] > 0) {
                physics_.removeBox(sectorGateHandles_[idx]);
                sectorGateHandles_[idx] = 0;
            }
            if (sectorBackGateHandles_[idx] > 0) {
                physics_.removeBox(sectorBackGateHandles_[idx]);
                sectorBackGateHandles_[idx] = 0;
            }
            navSyncNeeded = true;
        }
    }
    if (navSyncNeeded || nav_.unlockedSectors() != (s_.fortress.sectorUnlockedMask & 0x0Fu)) {
        nav_.setUnlockedSectors(s_.fortress.sectorUnlockedMask);
        navVex_.setUnlockedSectors(s_.fortress.sectorUnlockedMask);
    }

    // Tick Main Base & Sector Outpost hit-flash & attack alert cooldowns cleanly at 60 Hz.
    if (mainBaseHitFlashRem_ > 0.0f) {
        mainBaseHitFlashRem_ = std::max(mainBaseHitFlashRem_ - DT, 0.0f);
    }
    s_.fortress.mainBaseHitFlash = (mainBaseHitFlashRem_ > 0.0f);
    if (mainBaseAlertCd_ > 0.0f) {
        mainBaseAlertCd_ = std::max(mainBaseAlertCd_ - DT, 0.0f);
    }
    std::uint8_t flashMask = 0u;
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        if (sectorBaseHitFlashRem_[idx] > 0.0f) {
            sectorBaseHitFlashRem_[idx] = std::max(sectorBaseHitFlashRem_[idx] - DT, 0.0f);
            if (sectorBaseHitFlashRem_[idx] > 0.0f) {
                flashMask = static_cast<std::uint8_t>(flashMask | static_cast<std::uint8_t>(1u << i));
            }
        }
        if (sectorBaseAlertCd_[idx] > 0.0f) {
            sectorBaseAlertCd_[idx] = std::max(sectorBaseAlertCd_[idx] - DT, 0.0f);
        }
    }
    s_.fortress.baseHitFlashMask = flashMask;

    const FortressValues& fv = values_->fortress;

    // 0. Run 60 Hz 14-family turret & structure defense simulation BEFORE cash awards so
    //    Fortress turret kills immediately credit cash (with War Profiteer) in the same tick.
    updateFortressDefenseTick();

    // 1. Award kill cash ($) from this tick's ProgressEvent::Kind::Kill entries (Wave 1+).
    // Passive autonomous kills (Fortress turrets/structures & permanent K9 pack) earn reduced cash
    // via turret_kill_cash_scale so manual gunplay stays rewarding and turrets cannot print infinite cash.
    for (const ProgressEvent& pe : progress_) {
        if (pe.kind != ProgressEvent::Kind::Kill) continue;
        int base = baseCashForEnemy(fv, pe.enemy);
        if (pe.headshot) base += fv.headshotBonus;
        if (base <= 0) continue;
        const bool passiveTurretOrK9 =
            pe.source == KillSource::Fortress ||
            (pe.source == KillSource::Killstreak && pe.weapon == static_cast<int>(KillstreakKind::K9Unit));
        if (passiveTurretOrK9) {
            const float scale = std::clamp(fv.turretKillCashScale, 0.0f, 2.0f);
            base = scale <= 0.0f ? 0 : std::max(1, static_cast<int>(std::lround(static_cast<float>(base) * scale)));
            if (base <= 0) continue;
        }
        const int slot = coopActive_ ? static_cast<int>(pe.player) : 0;
        if (slot >= 0) {
            awardFortressCash(slot, base, true);
        }
    }

    // 2. Award HVT contract completion cash bonus (boosted by War Profiteer).
    for (std::size_t i = 0; i < events_.size(); ++i) {
        const Event& ev = events_[i];
        if (ev.kind == EventKind::ContractComplete && ev.value == static_cast<int>(MiniContractKind::Hvt)) {
            if (fv.hvtBonus > 0) {
                awardFortressCash(-1, fv.hvtBonus, true);
            }
            break;
        }
    }

    // 3. Detect WavePhase transitions cleanly without touching core/game_waves.cpp.
    const WavePhase nowPhase = s_.waves.phase;
    if (fortressPrevPhase_ == WavePhase::Combat && nowPhase == WavePhase::Break) {
        onFortressWaveBreakStarted();
    } else if (fortressPrevPhase_ != WavePhase::Combat && nowPhase == WavePhase::Combat) {
        onFortressWaveCombatStarted();
    } else if (nowPhase == WavePhase::End) {
        s_.fortress.breakReadyMask = 0;
    }
    fortressPrevPhase_ = nowPhase;
    fortressPrevWave_ = s_.waves.wave;

    // 4. [E] proximity interact hint for unlocked Build Pads (lower priority than crates/gates).
    auto applyPadInteractHint = [&](PlayerState& ps) {
        if (ps.canInteract || ps.dead || ps.downed || ps.bledOut || ps.canRevive || ps.revivingTarget >= 0) return;
        if (findNearbyUnlockedFortressPad(ps.pos) >= 0) {
            ps.canInteract = true;
            ps.interactKind = 7;
        }
    };
    if (!coopActive_) {
        applyPadInteractHint(s_.player);
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            applyPadInteractHint(slots_[static_cast<std::size_t>(p)].player);
        }
        if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
            applyPadInteractHint(s_.player);
        }
    }
}

} // namespace milly
