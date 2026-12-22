// Milly v4.0 "Operation Fortress": 14-Family / 28-Tier-3-Branch Turret & Structure
// Simulation Engine (Milestones M3 + M5 Heavy Giant Cannons + M4 Siege AI Pad Hooks).
// Strict 60 Hz deterministic core (zero wall clocks, zero non-deterministic ordering).
#include "core/game.h"

#include "core/figures.h"
#include "core/game_helpers.h"
#include "core/tick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace milly {

using namespace game_helpers;

namespace {

constexpr float PAD_INTERACT_RANGE = 3.6f;
constexpr float PAD_INTERACT_HEIGHT = 2.2f;
constexpr std::size_t MAX_FORTRESS_FIRE_POOLS = 24;
constexpr std::size_t MAX_FORTRESS_PROJECTILES = 64;
constexpr std::size_t MAX_FORTRESS_AUTO_MINES = 30;
constexpr std::size_t MAX_VISUAL_FIRE_ZONES = 12;
constexpr std::size_t MAX_TRACERS_BUDGET = 96;

int investedStructureCost(const FortressValues& fv, StructureKind kind, int tier) {
    return fv.structure(kind).totalInvestedCost(tier);
}

int computeRepairCost(const FortressValues& fv, const FortressPadState& pad, float repairDiscountFactor,
                      int costMult = 1) {
    if (!pad.active() || pad.hpMax <= 1.0f || pad.hp >= pad.hpMax - 0.5f) return 0;
    const float missingRatio = std::clamp(1.0f - (pad.hp / pad.hpMax), 0.0f, 1.0f);
    const int baseCost = investedStructureCost(fv, pad.kind, static_cast<int>(pad.tier)) * std::max(costMult, 1);
    const float raw = static_cast<float>(baseCost) * fv.repairCostRatio * missingRatio * repairDiscountFactor;
    return std::max(25, static_cast<int>(std::lround(raw)));
}

int computeSellRefund(const FortressValues& fv, const FortressPadState& pad, int costMult = 1) {
    if (!pad.active()) return 0;
    const int total = investedStructureCost(fv, pad.kind, static_cast<int>(pad.tier)) * std::max(costMult, 1);
    return std::max(0, static_cast<int>(std::lround(static_cast<float>(total) * fv.sellRefundRatio)));
}

bool isMainBaseWallPad(const Map& map, const PadDef* pd) {
    return map.hasMainBase && pd != nullptr && isMainBaseWallPadDef(pd->sectorId, pd->padType);
}

float padMuzzleHeight(StructureKind kind) {
    switch (structurePadType(kind)) {
    case PadType::Choke:
        return kind == StructureKind::SteelBarricade ? 1.80f : 0.85f;
    case PadType::Defense:
        return 1.65f;
    case PadType::Heavy:
        return 2.40f;
    }
    return 1.50f;
}

Vec3 safeDir(Vec3 v, Vec3 fallback = {0.0f, 0.0f, 1.0f}) {
    const float l = length(v);
    return l > 1.0e-4f ? (v * (1.0f / l)) : fallback;
}

Vec3 safeSide(Vec3 dir) {
    Vec3 s = cross(dir, Vec3{0.0f, 1.0f, 0.0f});
    return safeDir(s, {1.0f, 0.0f, 0.0f});
}

Vec3 enemyTargetCenter(const SoldierState& e) {
    if (e.type == EnemyType::K9) {
        return e.figure.pos + Vec3{0.0f, 0.48f, 0.0f};
    }
    if (e.type == EnemyType::CommanderVex) {
        const float scale = std::max(1.0f, e.figure.bulk);
        return e.figure.pos + Vec3{0.0f, 1.05f * scale, 0.0f};
    }
    const float s = e.figure.scale > 0.1f ? e.figure.scale : 1.0f;
    return e.figure.pos + Vec3{0.0f, (1.12f - 0.40f * std::clamp(e.figure.crouch, 0.0f, 1.0f)) * s, 0.0f};
}

Vec3 enemyTargetHead(const SoldierState& e) {
    if (e.type == EnemyType::K9) {
        return e.figure.pos + Vec3{0.0f, 0.60f, 0.0f};
    }
    if (e.type == EnemyType::CommanderVex) {
        const float scale = std::max(1.0f, e.figure.bulk);
        return e.figure.pos + Vec3{0.0f, 1.65f * scale, 0.0f};
    }
    const float s = e.figure.scale > 0.1f ? e.figure.scale : 1.0f;
    return e.figure.pos + Vec3{0.0f, (1.58f - 0.52f * std::clamp(e.figure.crouch, 0.0f, 1.0f)) * s, 0.0f};
}

float enemyNominalSpeed(const Values& v, const SoldierState& e) {
    float base = v.soldier.runSpeed;
    switch (e.type) {
    case EnemyType::K9: base = v.k9.runSpeed; break;
    case EnemyType::Rusher: base = v.rusher.runSpeed; break;
    case EnemyType::Bomber: base = v.bomber.runSpeed; break;
    case EnemyType::Phantom: base = v.phantom.runSpeed; break;
    case EnemyType::Infiltrator: base = v.infiltrator.runSpeed; break;
    case EnemyType::Soldier: base = v.soldier.runSpeed; break;
    case EnemyType::Grenadier: base = v.grenadier.runSpeed; break;
    case EnemyType::Sniper: base = v.sniperEnemy.runSpeed; break;
    case EnemyType::Technician: base = v.technician.runSpeed; break;
    case EnemyType::Pyro: base = v.pyro.runSpeed; break;
    case EnemyType::CommanderVex: base = v.commanderVex.phase3Speed; break;
    case EnemyType::Armored: base = v.armored.walkSpeed; break;
    case EnemyType::Juggernaut: base = v.juggernaut.walkSpeed; break;
    case EnemyType::Shieldbearer: base = v.shieldbearer.walkSpeed; break;
    }
    return base + 0.05f * length(horizontal(e.move));
}

float enemyStrengthScore(const GameState& s, std::size_t idx, const SoldierState& e) {
    float score = std::max(e.health, 0.0f);
    if (e.type == EnemyType::CommanderVex) {
        score += 10000.0f;
        if (s.vex.active && s.vex.soldierIndex == static_cast<int>(idx) && s.vex.shieldActive) {
            score += std::max(s.vex.shield, 0.0f);
        }
    } else if (isBossEnemy(e.type)) {
        score += 2000.0f;
    } else if (e.type == EnemyType::Shieldbearer || e.type == EnemyType::Armored || e.type == EnemyType::Bomber) {
        score += 300.0f;
    }
    return score;
}

bool isOffensiveTurret(StructureKind kind) {
    return kind != StructureKind::None && kind != StructureKind::SteelBarricade && kind != StructureKind::FloorTrap;
}

void pushTracerCapped(GameState& s, Vec3 from, Vec3 to) {
    if (s.tracers.size() < MAX_TRACERS_BUDGET) {
        s.tracers.push_back({from, to, 0.0f, true});
    }
}

void aimPadToward(FortressPadState& pad, Vec3 muzzle, Vec3 targetPos, float turnRateRad, float dt) {
    const Vec3 delta = targetPos - muzzle;
    const float flat = std::max(length(horizontal(delta)), 0.05f);
    const float wantYaw = std::atan2(delta.x, delta.z);
    const float wantPitch = std::clamp(std::atan2(delta.y, flat), -0.85f, 0.95f);
    const float maxStep = turnRateRad * dt;
    pad.yaw += std::clamp(angleDiff(pad.yaw, wantYaw), -maxStep, maxStep);
    pad.pitch = approach(pad.pitch, wantPitch, maxStep);
}

} // namespace

// ---------------------------------------------------------------------------
// Perk & Pad Lookup Helpers
// ---------------------------------------------------------------------------

float Game::fortressStructureHpFactor(const PerkEffect& pk, const Loadout& lo) const {
    if (!map_.fortress || pvpActive_ || map_.pvp) return 1.0f;
    if (std::fabs(pk.structureHpFactor - 1.0f) > 1.0e-4f) return std::max(pk.structureHpFactor, 0.5f);
    float bonus = 0.0f;
    for (const std::string& id : lo.perks) {
        if (const PerkValues* pv = findPerk(*values_, id)) bonus += pv->structureHp;
    }
    return std::max(1.0f + bonus, 0.5f);
}

float Game::fortressRepairCostFactor(const PerkEffect& pk, const Loadout& lo) const {
    if (!map_.fortress || pvpActive_ || map_.pvp) return 1.0f;
    if (std::fabs(pk.repairCostFactor - 1.0f) > 1.0e-4f) return std::clamp(pk.repairCostFactor, 0.1f, 2.0f);
    float mod = 0.0f;
    for (const std::string& id : lo.perks) {
        if (const PerkValues* pv = findPerk(*values_, id)) mod += pv->repairCost;
    }
    return std::clamp(1.0f + mod, 0.1f, 2.0f);
}

const PadDef* Game::findFortressPadDef(int padId) const {
    if (padId < 0 || padId >= FORTRESS_PAD_COUNT) return nullptr;
    if (static_cast<std::size_t>(padId) < map_.pads.size() &&
        map_.pads[static_cast<std::size_t>(padId)].padId == static_cast<std::uint8_t>(padId)) {
        return &map_.pads[static_cast<std::size_t>(padId)];
    }
    for (const PadDef& pd : map_.pads) {
        if (pd.padId == static_cast<std::uint8_t>(padId)) return &pd;
    }
    return nullptr;
}

bool Game::isFortressPadUnlocked(int padId) const {
    if (!map_.waves || !map_.fortress || pvpActive_) return false;
    if (!s_.fortress.fortificationOnline && !wavesPaused_) return false;
    const PadDef* pd = findFortressPadDef(padId);
    if (!pd) return false;
    if (pd->sectorId < 0) return true;
    if (pd->sectorId >= FORTRESS_SECTOR_COUNT) return false;
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << pd->sectorId);
    return (s_.fortress.sectorUnlockedMask & bit) != 0u && (s_.fortress.sectorLostMask & bit) == 0u;
}

int Game::findNearbyUnlockedFortressPad(Vec3 pos) const {
    if (!map_.waves || !map_.fortress || pvpActive_) return -1;
    if (!s_.fortress.fortificationOnline && !wavesPaused_) return -1;
    int bestPad = -1;
    float bestDist = PAD_INTERACT_RANGE + 0.001f;
    for (const PadDef& pd : map_.pads) {
        const int id = static_cast<int>(pd.padId);
        if (!isFortressPadUnlocked(id)) continue;
        if (std::fabs(pd.pos.y - pos.y) > PAD_INTERACT_HEIGHT) continue;
        const float rawDist = horizontalDistance(pos, pd.pos);
        const float d = isMainBaseWallPad(map_, &pd) ? std::max(0.0f, rawDist - FORTRESS_MAIN_BASE_WALL_HALF_EXTENT)
                                                     : rawDist;
        if (d < bestDist) {
            bestDist = d;
            bestPad = id;
        }
    }
    return bestPad;
}

// ---------------------------------------------------------------------------
// Barricade Jolt Physics Management & Reset
// ---------------------------------------------------------------------------

void Game::clearFortressBarricadeBox(int padId) {
    if (padId < 0 || padId >= FORTRESS_PAD_COUNT) return;
    int& handle = padPhysicsHandles_[static_cast<std::size_t>(padId)];
    if (handle > 0) {
        physics_.removeBox(handle);
        handle = 0;
    }
    if (isMainBaseWallPad(map_, findFortressPadDef(padId))) {
        for (int& wh : mainBaseWallHandles_) {
            if (wh > 0) {
                physics_.removeBox(wh);
                wh = 0;
            }
        }
    }
}

void Game::syncFortressBarricadeBox(int padId) {
    if (padId < 0 || padId >= FORTRESS_PAD_COUNT) return;
    clearFortressBarricadeBox(padId);
    const FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (!pad.active() || pad.kind != StructureKind::SteelBarricade) return;
    const PadDef* pd = findFortressPadDef(padId);
    if (!pd) return;

    if (isMainBaseWallPad(map_, pd)) {
        // Full 360-degree armored perimeter enclosure around the Main Command Base (N/S/E/W sealed corners).
        const float r = FORTRESS_MAIN_BASE_WALL_HALF_EXTENT;
        const float thick = 0.62f;
        const float span = 2.0f * r + thick;
        const float h = 1.85f;
        const Vec3 offsets[4] = {
            {0.0f, 0.5f * h, -r},
            {0.0f, 0.5f * h, r},
            {-r, 0.5f * h, 0.0f},
            {r, 0.5f * h, 0.0f},
        };
        const Vec3 sizes[4] = {
            {span, h, thick},
            {span, h, thick},
            {thick, h, span},
            {thick, h, span},
        };
        for (int s = 0; s < 4; ++s) {
            Block b;
            b.center = pd->pos + offsets[s];
            b.size = sizes[s];
            b.yaw = 0.0f;
            b.pitch = 0.0f;
            b.kind = BlockKind::Metal;
            b.color = 0x5C6672;
            mainBaseWallHandles_[static_cast<std::size_t>(s)] = physics_.addBox(b);
        }
        return;
    }

    Block b;
    b.center = pd->pos + Vec3{0.0f, 0.825f, 0.0f};
    b.size = {3.2f, 1.65f, 0.65f};
    b.yaw = pd->defaultYaw;
    b.pitch = 0.0f;
    b.kind = BlockKind::Metal;
    b.color = 0x5C6672;
    padPhysicsHandles_[static_cast<std::size_t>(padId)] = physics_.addBox(b);
}

void Game::resetFortressDefenseState() {
    for (int& wh : mainBaseWallHandles_) {
        if (wh > 0) {
            physics_.removeBox(wh);
            wh = 0;
        }
    }
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        clearFortressBarricadeBox(i);
        padInternal_[static_cast<std::size_t>(i)] = FortressPadInternal{};
        padCommandAmpBonus_[static_cast<std::size_t>(i)] = 0.0f;
    }
    fortressFirePools_.clear();
    fortressProjectiles_.clear();
    fortressAutoMines_.clear();
    enemyThermiteRem_.clear();
}

// ---------------------------------------------------------------------------
// Pad Commands: Build / Upgrade / Repair / Sell / SetPriority
// ---------------------------------------------------------------------------

bool Game::handleFortressPadBuild(int playerSlot, int padId, StructureKind kind) {
    if (!isFortressPadUnlocked(padId)) return false;
    const PadDef* pd = findFortressPadDef(padId);
    if (!pd) return false;

    const int kindInt = static_cast<int>(kind);
    if (kindInt < 1 || kindInt > STRUCTURE_KIND_COUNT) return false;
    if (static_cast<std::uint8_t>(structurePadType(kind)) != pd->padType) return false;
    const bool mainWall = isMainBaseWallPad(map_, pd);
    if (mainWall && kind != StructureKind::SteelBarricade) return false;

    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (pad.active() || pad.rebuildCooldown > 0.0f) return false;

    const FortressValues& fv = values_->fortress;
    const StructureValues& sv = fv.structure(kind);
    const int cost = sv.costT1 * (mainWall ? FORTRESS_MAIN_BASE_WALL_COST_MULT : 1);
    PlayerState& ps = s_.player;
    if (cost < 0 || ps.fortress.cash < cost) return false;

    ps.fortress.cash -= cost;
    if (cost > 0) {
        emit(EventKind::FortressCash, ps.pos);
        events_.back().value = -cost;
        events_.back().player = static_cast<std::int8_t>(playerSlot);
    }

    const float hpFactor = fortressStructureHpFactor(perk_, loadout_) * (mainWall ? FORTRESS_MAIN_BASE_WALL_HP_MULT : 1.0f);
    pad = FortressPadState{};
    pad.padId = static_cast<std::uint8_t>(padId);
    pad.kind = kind;
    pad.tier = 1;
    pad.branch = Tier3Branch::None;
    pad.priority = defaultTargetPriority(kind);
    pad.owner = static_cast<std::int8_t>(playerSlot);
    pad.hpMax = std::max(sv.hpFor(1, Tier3Branch::None) * hpFactor, 1.0f);
    pad.hp = pad.hpMax;
    pad.yaw = pd->defaultYaw;
    pad.pitch = 0.0f;
    pad.rebuildCooldown = 0.0f;
    pad.kills = 0;
    pad.fxBits = s_.fortress.overchargeActive ? PAD_FX_OVERCHARGE : 0u;

    FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(padId)];
    pi = FortressPadInternal{};
    pi.investedCash = cost;

    if (kind == StructureKind::SteelBarricade) {
        syncFortressBarricadeBox(padId);
    }

    emit(EventKind::FortressPad, pd->pos, 1.0f);
    events_.back().value = packFortressPadEventValue(padId, FORTRESS_PAD_EV_BUILD);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    return true;
}

bool Game::handleFortressPadUpgrade(int playerSlot, int padId, Tier3Branch branch) {
    if (!isFortressPadUnlocked(padId)) return false;
    const PadDef* pd = findFortressPadDef(padId);
    if (!pd) return false;

    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (!pad.active() || pad.tier >= FORTRESS_MAX_TIER) return false;

    const int oldTier = static_cast<int>(pad.tier);
    const Tier3Branch oldBranch = pad.branch;
    const int newTier = oldTier + 1;
    Tier3Branch newBranch = Tier3Branch::None;
    if (newTier == static_cast<int>(FORTRESS_BRANCH_TIER)) {
        if (branch != Tier3Branch::PathA && branch != Tier3Branch::PathB) return false;
        newBranch = branch;
    } else if (newTier > static_cast<int>(FORTRESS_BRANCH_TIER)) {
        if (oldBranch != Tier3Branch::PathA && oldBranch != Tier3Branch::PathB) return false;
        newBranch = oldBranch;
    }

    const FortressValues& fv = values_->fortress;
    const StructureValues& sv = fv.structure(pad.kind);
    const bool mainWall = isMainBaseWallPad(map_, pd);
    const float wallHpMult = mainWall ? FORTRESS_MAIN_BASE_WALL_HP_MULT : 1.0f;
    const int cost = sv.upgradeCost(oldTier) * (mainWall ? FORTRESS_MAIN_BASE_WALL_COST_MULT : 1);
    PlayerState& ps = s_.player;
    if (cost < 0 || ps.fortress.cash < cost) return false;

    ps.fortress.cash -= cost;
    if (cost > 0) {
        emit(EventKind::FortressCash, ps.pos);
        events_.back().value = -cost;
        events_.back().player = static_cast<std::int8_t>(playerSlot);
    }

    // Preserve damaged HP ratio strictly (NO free heal on upgrade!).
    const float hpRatio = pad.hpMax > 1.0f ? std::clamp(pad.hp / pad.hpMax, 0.0f, 1.0f) : 1.0f;
    const float oldBaseHp = std::max(sv.hpFor(oldTier, oldBranch) * wallHpMult, 1.0f);
    const float existingBonus = std::clamp(pad.hpMax / oldBaseHp, 1.0f, 2.0f);
    const float actorBonus = fortressStructureHpFactor(perk_, loadout_);
    const float hpBonus = std::max(existingBonus, actorBonus);

    pad.tier = static_cast<std::uint8_t>(newTier);
    pad.branch = newBranch;
    pad.hpMax = std::max(sv.hpFor(newTier, newBranch) * wallHpMult * hpBonus, 1.0f);
    pad.hp = std::clamp(pad.hpMax * hpRatio, 1.0f, pad.hpMax);

    FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(padId)];
    pi.investedCash += cost;

    emit(EventKind::FortressPad, pd->pos, 1.0f);
    events_.back().value = packFortressPadEventValue(padId, FORTRESS_PAD_EV_UPGRADE);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    return true;
}

bool Game::handleFortressPadRepair(int playerSlot, int padId) {
    if (!isFortressPadUnlocked(padId)) return false;
    const PadDef* pd = findFortressPadDef(padId);
    if (!pd) return false;

    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (!pad.active() || pad.hpMax <= 1.0f || pad.hp >= pad.hpMax - 0.5f) return false;

    const float discount = fortressRepairCostFactor(perk_, loadout_);
    const int costMult = isMainBaseWallPad(map_, pd) ? FORTRESS_MAIN_BASE_WALL_COST_MULT : 1;
    const int cost = computeRepairCost(values_->fortress, pad, discount, costMult);
    PlayerState& ps = s_.player;
    if (cost <= 0 || ps.fortress.cash < cost) return false;

    ps.fortress.cash -= cost;
    emit(EventKind::FortressCash, ps.pos);
    events_.back().value = -cost;
    events_.back().player = static_cast<std::int8_t>(playerSlot);

    pad.hp = pad.hpMax;
    padInternal_[static_cast<std::size_t>(padId)].hitFlashRem = 0.0f;
    pad.fxBits = static_cast<std::uint8_t>(pad.fxBits & ~PAD_FX_HIT_FLASH);

    emit(EventKind::FortressPad, pd->pos, 1.0f);
    events_.back().value = packFortressPadEventValue(padId, FORTRESS_PAD_EV_REPAIR);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    return true;
}

bool Game::handleFortressPadSell(int playerSlot, int padId) {
    if (!isFortressPadUnlocked(padId)) return false;
    const PadDef* pd = findFortressPadDef(padId);
    if (!pd) return false;

    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (!pad.active()) return false;

    const int costMult = isMainBaseWallPad(map_, pd) ? FORTRESS_MAIN_BASE_WALL_COST_MULT : 1;
    const int refund = computeSellRefund(values_->fortress, pad, costMult);
    clearFortressBarricadeBox(padId);

    pad = FortressPadState{};
    pad.padId = static_cast<std::uint8_t>(padId);
    padInternal_[static_cast<std::size_t>(padId)] = FortressPadInternal{};
    std::erase_if(fortressAutoMines_,
                  [padId](const FortressAutoMine& m) { return static_cast<int>(m.padId) == padId; });

    if (refund > 0) {
        awardFortressCash(playerSlot, refund, false);
    }

    emit(EventKind::FortressPad, pd->pos, 1.0f);
    events_.back().value = packFortressPadEventValue(padId, FORTRESS_PAD_EV_SELL);
    events_.back().player = static_cast<std::int8_t>(playerSlot);
    return true;
}

bool Game::handleFortressPadSetPriority(int playerSlot, int padId, TargetPriority priority) {
    (void)playerSlot;
    if (!isFortressPadUnlocked(padId)) return false;
    if (static_cast<std::uint8_t>(priority) > static_cast<std::uint8_t>(TargetPriority::Densest)) return false;

    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (!pad.active()) return false;
    pad.priority = priority;
    return true;
}

// ---------------------------------------------------------------------------
// 4 Exact M4 Basalt Siege AI Hooks
// ---------------------------------------------------------------------------

bool Game::damageFortressPad(int padId, float damage, bool isBomber) {
    if (!map_.waves || pvpActive_ || padId < 0 || padId >= FORTRESS_PAD_COUNT || damage <= 0.0f) return false;
    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (!pad.active()) return false;

    const PadDef* pd = findFortressPadDef(padId);
    const Vec3 padPos = pd ? pd->pos : Vec3{};
    const float finalDamage = isBomber ? (damage * 3.0f) : damage;

    pad.hp = std::max(pad.hp - finalDamage, 0.0f);
    FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(padId)];
    pi.hitFlashRem = 0.25f;
    pad.fxBits = static_cast<std::uint8_t>(pad.fxBits | PAD_FX_HIT_FLASH);

    if (pad.hp <= 0.0f) {
        clearFortressBarricadeBox(padId);
        std::erase_if(fortressAutoMines_,
                      [padId](const FortressAutoMine& m) { return static_cast<int>(m.padId) == padId; });

        const float cd = std::max(values_->fortress.rebuildCooldownSec, 0.5f);
        pad = FortressPadState{};
        pad.padId = static_cast<std::uint8_t>(padId);
        pad.rebuildCooldown = cd;
        pi = FortressPadInternal{};

        emit(EventKind::FortressPad, padPos, 1.0f);
        events_.back().value = packFortressPadEventValue(padId, FORTRESS_PAD_EV_COLLAPSE);
        events_.back().player = -1;

        const Vec3 blastPos = padPos + Vec3{0.0f, 0.85f, 0.0f};
        s_.explosions.push_back({blastPos, 4.5f, 0.0f});
        emit(EventKind::Explosion, blastPos, 4.5f);
        events_.back().value = EXPLOSION_FORTRESS;
        events_.back().player = -1;
        return true;
    }

    if (pi.underAttackAlertCd <= 0.0f) {
        pi.underAttackAlertCd = 1.5f;
        emit(EventKind::FortressPad, padPos, 1.0f);
        events_.back().value = packFortressPadEventValue(padId, FORTRESS_PAD_EV_UNDER_ATTACK);
        events_.back().player = -1;
    }
    return false;
}

void Game::empDisableFortressPad(int padId, float durationSec) {
    if (!map_.waves || pvpActive_ || padId < 0 || padId >= FORTRESS_PAD_COUNT || durationSec <= 0.0f) return;
    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    if (!pad.active()) return;

    FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(padId)];
    pi.empRem = std::max(pi.empRem, durationSec);
    pad.fxBits = static_cast<std::uint8_t>(pad.fxBits | PAD_FX_EMP);

    const PadDef* pd = findFortressPadDef(padId);
    emit(EventKind::FortressPad, pd ? pd->pos : Vec3{}, durationSec);
    events_.back().value = packFortressPadEventValue(padId, FORTRESS_PAD_EV_EMP);
    events_.back().player = -1;
}

int Game::findBlockingBarricadePad(Vec3 pos, Vec3 moveDir, float maxDist) const {
    if (!map_.waves || pvpActive_ || maxDist <= 0.0f) return -1;
    const Vec3 flatMove = horizontal(moveDir);
    const float moveLen = length(flatMove);
    const Vec3 moveUnit = moveLen > 0.05f ? (flatMove * (1.0f / moveLen)) : Vec3{};

    int bestBarricade = -1;
    float bestBarricadeDist = maxDist + 0.001f;
    int bestChoke = -1;
    float bestChokeDist = maxDist + 0.001f;

    for (const PadDef& pd : map_.pads) {
        const int id = static_cast<int>(pd.padId);
        if (id < 0 || id >= FORTRESS_PAD_COUNT) continue;
        const FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(id)];
        if (!pad.active() || pad.hp <= 0.0f) continue;
        if (pad.kind != StructureKind::SteelBarricade && pad.kind != StructureKind::MineLaserBarrier) continue;
        if (std::fabs(pd.pos.y - pos.y) > 2.2f) continue;

        const Vec3 flatDelta = horizontal(pd.pos - pos);
        const float centerDist = length(flatDelta);
        const bool mainWall = isMainBaseWallPad(map_, &pd);
        const float d = mainWall ? std::max(0.0f, centerDist - FORTRESS_MAIN_BASE_WALL_HALF_EXTENT) : centerDist;
        if (d > maxDist) continue;
        if (moveLen > 0.05f && centerDist > 0.40f) {
            const float forwardDot = dot(flatDelta * (1.0f / centerDist), moveUnit);
            if (forwardDot < (mainWall ? 0.05f : 0.20f)) continue;
        }
        if (pad.kind == StructureKind::SteelBarricade) {
            if (d < bestBarricadeDist) {
                bestBarricadeDist = d;
                bestBarricade = id;
            }
        } else if (d < bestChokeDist) {
            bestChokeDist = d;
            bestChoke = id;
        }
    }
    return bestBarricade >= 0 ? bestBarricade : bestChoke;
}

int Game::findNearestStructurePad(Vec3 pos, float maxDist, bool preferTurret) const {
    if (!map_.waves || pvpActive_ || maxDist <= 0.0f) return -1;
    int bestPad = -1;
    float bestScore = 1.0e9f;

    for (const PadDef& pd : map_.pads) {
        const int id = static_cast<int>(pd.padId);
        if (id < 0 || id >= FORTRESS_PAD_COUNT) continue;
        const FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(id)];
        if (!pad.active() || pad.hp <= 0.0f) continue;

        const float d = length(pd.pos - pos);
        if (d > maxDist) continue;

        float score = d;
        if (preferTurret) {
            const FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(id)];
            const bool activeTurret = isOffensiveTurret(pad.kind);
            const bool firing = pi.recentlyFiredRem > 0.0f || (pad.fxBits & PAD_FX_FIRE) != 0u;
            if (activeTurret && firing) score *= 0.60f;
            else if (activeTurret) score *= 0.85f;
            else score *= 1.40f;
        }
        if (score < bestScore) {
            bestScore = score;
            bestPad = id;
        }
    }
    return bestPad;
}

// ---------------------------------------------------------------------------
// Core Damage, Targeting & VFX Helpers for Fortress Structures
// ---------------------------------------------------------------------------

void Game::emitFortressTurretFire(int padId, Vec3 muzzle, Vec3 dir, Vec3 targetPos, float strength) {
    if (padId < 0 || padId >= FORTRESS_PAD_COUNT) return;
    FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
    FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(padId)];
    pi.fireFxRem = 0.14f;
    pi.recentlyFiredRem = 4.0f;
    pad.fxBits = static_cast<std::uint8_t>(pad.fxBits | PAD_FX_FIRE);

    emit(EventKind::FortressTurretFire, muzzle, strength);
    Event& ev = events_.back();
    ev.value = packFortressTurretFireValue(padId, pad.kind, pad.branch);
    ev.direction = dir;
    ev.normal = targetPos;
    ev.player = pad.owner;
}

bool Game::fortressDamageEnemy(int padId, StructureKind kind, int ownerSlot, std::size_t enemyId, float damage,
                               int part, Vec3 hitPos, Vec3 impulse, HitKind hitKind, bool armorPiercing,
                               bool ignoreShield, bool headshot) {
    if (enemyId >= s_.soldiers.size() || damage <= 0.0f) return false;
    SoldierState& e = s_.soldiers[enemyId];
    if (!e.alive || e.dummy) return false;

    // Resolve a valid player context so Fortress kills award XP & cash cleanly without envKill suppression.
    int resolvedOwner = 0;
    if (coopActive_) {
        if (ownerSlot >= 0 && ownerSlot < MAX_COOP_PLAYERS &&
            slots_[static_cast<std::size_t>(ownerSlot)].occupied) {
            resolvedOwner = ownerSlot;
        } else {
            resolvedOwner = -1;
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (slots_[static_cast<std::size_t>(p)].occupied) {
                    resolvedOwner = p;
                    break;
                }
            }
            if (resolvedOwner < 0) return false;
        }
    }

    const PlayerContextScope ctx(*this, resolvedOwner);
    const SourceScope src(source_, {KillSource::Fortress, static_cast<int>(kind)});

    // Thermite Armor-Breaker vulnerability (+60% damage & armor bypass on normal enemies; reduced on Commander VEX).
    const bool isVex = (e.type == EnemyType::CommanderVex);
    const bool thermited = (enemyId < enemyThermiteRem_.size() && enemyThermiteRem_[enemyId] > 0.0f);
    if (thermited) {
        if (isVex) {
            damage *= 1.20f;
        } else {
            const float thermMult = std::max(values_->fortress.structure(StructureKind::FloorTrap).branchBSpecial, 1.25f);
            damage *= thermMult;
            armorPiercing = true;
        }
    }
    // Raid Boss anti-turret plating: turrets still help and clear minions, but cannot AFK-delete Commander VEX.
    if (isVex) {
        damage *= 0.40f;
    }

    // Apply armor / shield reduction unless bypassed by AP / shield-piercing weapons.
    float prot = 1.0f;
    bool armorHit = false;
    const Values& w = *values_;
    if (e.type == EnemyType::Shieldbearer) {
        if (ignoreShield || armorPiercing) {
            e.shieldOpen = std::max(e.shieldOpen, 0.85f);
        } else if (e.shieldOpen < 0.5f && hitKind == HitKind::Bullet) {
            prot = std::max(w.shieldbearer.shieldApFactor, 0.35f);
            armorHit = true;
        }
    }
    if (!armorPiercing) {
        if (isHeavyArmored(e.type)) {
            prot *= (e.type == EnemyType::Juggernaut ? w.juggernaut.armorFactor : w.armored.armorFactor);
            armorHit = true;
        } else if (e.type == EnemyType::Pyro) {
            prot *= w.pyro.armorFactor;
            armorHit = true;
        } else if (e.type == EnemyType::CommanderVex && !headshot) {
            prot *= w.commanderVex.armorFactor;
            armorHit = true;
        }
    } else if (isHeavyArmored(e.type) && e.helmet && headshot) {
        knockHelmetOff(enemyId, hitPos, length(impulse) > 1.0e-4f ? normalized(impulse) : Vec3{0.0f, 1.0f, 0.0f});
    }

    const bool savedVexBypass = vexBypassShield_;
    if (ignoreShield && isVex && s_.vex.active &&
        s_.vex.soldierIndex == static_cast<int>(enemyId) && s_.vex.shieldActive && s_.vex.shield > 0.0f) {
        // Against Fortress Raid Boss VEX, shield-piercing turrets apply extra shield pressure without bypassing his shield.
        const float shieldDrain = damage * 0.40f;
        s_.vex.shield = std::max(s_.vex.shield - shieldDrain, 0.0f);
        if (s_.vex.shield <= 0.0f) {
            s_.vex.shieldActive = false;
            emit(EventKind::VexShieldBreak, hitPos, 1.0f);
            events_.back().player = -1;
        }
    }

    // Suppress player hitmarker spam on non-lethal automated turret ticks and suppress Phantom teleport counter.
    HudState& hud = s_.hud;
    const float prevMark = hud.hitmarker;
    const bool prevHead = hud.hitmarkerHead;
    const bool prevKill = hud.hitmarkerKill;
    const bool prevArmor = hud.hitmarkerArmor;
    const bool isPhantom = (e.type == EnemyType::Phantom);
    const float prevTpCd = soldiers_[enemyId].teleportCooldown;
    if (isPhantom) soldiers_[enemyId].teleportCooldown = std::max(prevTpCd, 1.0f);

    const int usePart = headshot ? static_cast<int>(BodyPartKind::Head) : part;
    damageSoldier(enemyId, damage * prot, usePart, hitPos, impulse, hitKind, armorHit);

    if (isPhantom) soldiers_[enemyId].teleportCooldown = prevTpCd;
    vexBypassShield_ = savedVexBypass;

    const bool killed = !s_.soldiers[enemyId].alive;
    if (!killed) {
        hud.hitmarker = prevMark;
        hud.hitmarkerHead = prevHead;
        hud.hitmarkerKill = prevKill;
        hud.hitmarkerArmor = prevArmor;
        soldiers_[enemyId].structureAggro = std::max(soldiers_[enemyId].structureAggro, 5.0f);
        if (soldiers_[enemyId].targetPadId < 0 && padId >= 0 && padId < FORTRESS_PAD_COUNT) {
            soldiers_[enemyId].targetPadId = static_cast<std::int8_t>(padId);
        }
        return false;
    }

    if (padId >= 0 && padId < FORTRESS_PAD_COUNT) {
        FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
        if (pad.active() && pad.kills < 65535u) {
            ++pad.kills;
        }
    }
    checkHvtKill(enemyId);
    return true;
}

int Game::selectFortressTarget(int padId, Vec3 muzzle, float range, TargetPriority prio, bool requireLos,
                               bool airburstLos) const {
    if (range <= 0.0f) return -1;
    const PadDef* pd = findFortressPadDef(padId);
    const float splashClusterR =
        (padId >= 0 && padId < FORTRESS_PAD_COUNT && s_.fortress.pads[static_cast<std::size_t>(padId)].active())
            ? std::max(values_->fortress.structure(s_.fortress.pads[static_cast<std::size_t>(padId)].kind).splashRadius,
                       4.5f)
            : 5.0f;
    (void)pd;

    int best = -1;
    float bestScore = -1.0e12f;

    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        const SoldierState& e = s_.soldiers[i];
        if (!e.alive || e.dummy || soldiers_[i].free) continue;
        const Vec3 target = enemyTargetCenter(e);
        const float dist = length(target - muzzle);
        if (dist > range) continue;
        if (requireLos) {
            const bool directClear = lineOfSightClear(muzzle, target);
            const bool airClear =
                airburstLos && lineOfSightClear(muzzle, e.figure.pos + Vec3{0.0f, 2.35f, 0.0f});
            if (!directClear && !airClear) continue;
        }

        float score = 0.0f;
        switch (prio) {
        case TargetPriority::Nearest:
            score = -dist;
            break;
        case TargetPriority::Strongest:
            score = enemyStrengthScore(s_, i, e) * 10.0f - dist * 0.25f;
            break;
        case TargetPriority::Fastest:
            score = enemyNominalSpeed(*values_, e) * 100.0f - dist * 0.25f;
            break;
        case TargetPriority::Densest: {
            int cluster = 0;
            for (std::size_t j = 0; j < s_.soldiers.size(); ++j) {
                const SoldierState& other = s_.soldiers[j];
                if (!other.alive || other.dummy || soldiers_[j].free) continue;
                if (length(other.figure.pos - e.figure.pos) <= splashClusterR) {
                    ++cluster;
                }
            }
            score = static_cast<float>(cluster) * 100.0f - dist * 0.5f;
            break;
        }
        }
        if (score > bestScore) {
            bestScore = score;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// ---------------------------------------------------------------------------
// Explosions, Fire Pools, Projectiles & Auto-Claymore Mines
// ---------------------------------------------------------------------------

void Game::detonateFortressExplosion(int padId, StructureKind kind, Tier3Branch branch, int ownerSlot, Vec3 pos,
                                     float radius, float damage, bool armorPiercing, bool spawnFirePool,
                                     float firePoolRadius, float firePoolDur, float firePoolDps, int clusterCount) {
    if (radius <= 0.0f) return;
    s_.explosions.push_back({pos, radius, 0.0f});
    emit(EventKind::Explosion, pos, radius);
    events_.back().value = EXPLOSION_FORTRESS;
    events_.back().player = static_cast<std::int8_t>(ownerSlot);
    sound(pos, values_->perception.hearRangeExplosion * 0.8f, false);

    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        SoldierState& e = s_.soldiers[i];
        if (!e.alive || e.dummy || soldiers_[i].free) continue;
        const Vec3 center = enemyTargetCenter(e);
        const float d = length(center - pos);
        if (d > radius) continue;
        if (d > 1.2f) {
            const RayHit wall = physics_.raycast(pos + Vec3{0.0f, 0.25f, 0.0f},
                                                 normalized(center - (pos + Vec3{0.0f, 0.25f, 0.0f})), d);
            if (wall.hit && wall.distance < d - 0.35f) continue;
        }
        const float frac = 0.35f + 0.65f * (1.0f - d / std::max(radius, 0.1f));
        const Vec3 imp = d > 0.05f ? normalized(center - pos) * (1.5f * BULLET_IMPULSE) : Vec3{0.0f, BULLET_IMPULSE, 0.0f};
        if (e.type == EnemyType::Shieldbearer) {
            e.shieldOpen = std::max(e.shieldOpen, 0.85f);
            soldiers_[i].staggerTimer = std::max(soldiers_[i].staggerTimer, 1.4f);
        }
        fortressDamageEnemy(padId, kind, ownerSlot, i, damage * frac, static_cast<int>(BodyPartKind::Chest), center,
                            imp, HitKind::Explosion, armorPiercing, armorPiercing, false);
    }

    // Damage enemy Technician sentry guns inside blast radius too.
    for (std::size_t si = s_.sentries.size(); si-- > 0;) {
        const Vec3 sPos = s_.sentries[si].pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f};
        const float d = length(sPos - pos);
        if (d <= radius) {
            const float frac = 1.0f - d / std::max(radius, 0.1f);
            damageSentry(si, damage * frac, sPos, d > 0.05f ? normalized(sPos - pos) : Vec3{0.0f, 1.0f, 0.0f});
        }
    }

    if (spawnFirePool && firePoolDur > 0.0f && firePoolDps > 0.0f) {
        if (fortressFirePools_.size() >= MAX_FORTRESS_FIRE_POOLS) {
            fortressFirePools_.erase(fortressFirePools_.begin());
        }
        FortressFirePool fp;
        fp.pos = pos;
        fp.radius = std::max(firePoolRadius, 2.0f);
        fp.remaining = firePoolDur;
        fp.damagePerSec = firePoolDps;
        fp.padId = static_cast<std::uint8_t>(std::clamp(padId, 0, FORTRESS_PAD_COUNT - 1));
        fp.kind = kind;
        fp.owner = static_cast<std::int8_t>(ownerSlot);
        fortressFirePools_.push_back(fp);

        // Synced visual-only FireField (damagePerSec = 0 so moveFireZones never steals Fortress kill credit!).
        if (s_.fireZones.size() < MAX_VISUAL_FIRE_ZONES) {
            FireField vis;
            vis.pos = pos;
            vis.radius = fp.radius;
            vis.age = 0.0f;
            vis.duration = firePoolDur;
            vis.damagePerSec = 0.0f;
            vis.owner = static_cast<std::int8_t>(std::max(ownerSlot, 0));
            vis.noSelfDamage = true;
            s_.fireZones.push_back(vis);
        }
    }

    if (clusterCount > 0) {
        const int n = std::clamp(clusterCount, 1, 8);
        for (int c = 0; c < n; ++c) {
            if (fortressProjectiles_.size() >= MAX_FORTRESS_PROJECTILES) break;
            const float ang = (2.0f * PI * static_cast<float>(c)) / static_cast<float>(n);
            const float outR = 4.5f;
            const Vec3 landPos{pos.x + std::cos(ang) * outR, pos.y, pos.z + std::sin(ang) * outR};
            FortressProjectile sub;
            sub.kind = FortressProjectile::Kind::ClusterBomblet;
            sub.pos = pos + Vec3{0.0f, 1.0f, 0.0f};
            const float flightTime = 0.45f;
            sub.vel = Vec3{(landPos.x - sub.pos.x) / flightTime, 7.5f, (landPos.z - sub.pos.z) / flightTime};
            sub.targetPos = landPos;
            sub.damage = damage * 0.48f;
            sub.splashRadius = 4.5f;
            sub.maxAge = 1.6f;
            sub.padId = static_cast<std::uint8_t>(std::clamp(padId, 0, FORTRESS_PAD_COUNT - 1));
            sub.sourceKind = kind;
            sub.branch = branch;
            sub.owner = static_cast<std::int8_t>(ownerSlot);
            fortressProjectiles_.push_back(sub);
        }
    }
}

void Game::updateFortressFirePools() {
    for (std::size_t i = 0; i < fortressFirePools_.size();) {
        FortressFirePool& fp = fortressFirePools_[i];
        fp.remaining -= DT;
        if (fp.remaining <= 0.0f) {
            fortressFirePools_.erase(fortressFirePools_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        const float tickDmg = fp.damagePerSec * DT;
        for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
            SoldierState& e = s_.soldiers[si];
            if (!e.alive || e.dummy || soldiers_[si].free) continue;
            if (std::fabs(e.figure.pos.y - fp.pos.y) > 2.2f) continue;
            if (horizontalDistance(e.figure.pos, fp.pos) > fp.radius) continue;
            e.burning = std::max(e.burning, 0.4f);
            fortressDamageEnemy(static_cast<int>(fp.padId), fp.kind, fp.owner, si, tickDmg,
                                static_cast<int>(BodyPartKind::Chest), e.figure.pos + Vec3{0.0f, 0.9f, 0.0f}, {},
                                HitKind::Burn, false, false, false);
        }
        ++i;
    }
}

void Game::updateFortressProjectiles() {
    for (std::size_t i = 0; i < fortressProjectiles_.size();) {
        FortressProjectile& pr = fortressProjectiles_[i];
        pr.age += DT;
        bool impact = (pr.age >= pr.maxAge);

        const bool ballistic =
            (pr.kind == FortressProjectile::Kind::HowitzerShell ||
             pr.kind == FortressProjectile::Kind::ClusterBomblet ||
             pr.kind == FortressProjectile::Kind::ThermobaricShell);
        if (ballistic) {
            const float grav = (pr.kind == FortressProjectile::Kind::ClusterBomblet) ? 28.0f : 22.0f;
            pr.vel.y -= grav * DT;
            const Vec3 nextPos = pr.pos + pr.vel * DT;
            const Vec3 step = nextPos - pr.pos;
            const float stepLen = length(step);
            if (stepLen > 1.0e-4f) {
                const RayHit wall = physics_.raycast(pr.pos, step * (1.0f / stepLen), stepLen);
                if (wall.hit) {
                    pr.pos = wall.pos;
                    impact = true;
                } else {
                    pr.pos = nextPos;
                }
            }
            if (!impact && pr.vel.y < 0.0f && pr.pos.y <= pr.targetPos.y + 0.35f) {
                pr.pos.y = pr.targetPos.y + 0.15f;
                impact = true;
            }
        } else {
            // Guided MLRS / Swarm / Bunker-Buster missiles home smoothly onto live target or targetPos.
            Vec3 aimPos = pr.targetPos;
            if (pr.targetEnemy >= 0 && static_cast<std::size_t>(pr.targetEnemy) < s_.soldiers.size() &&
                s_.soldiers[static_cast<std::size_t>(pr.targetEnemy)].alive) {
                aimPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(pr.targetEnemy)]);
                pr.targetPos = aimPos;
            }
            const float speed =
                (pr.kind == FortressProjectile::Kind::BunkerBusterMissile) ? 34.0f : 42.0f;
            const Vec3 toTarget = aimPos - pr.pos;
            const float dist = length(toTarget);
            if (dist <= speed * DT + 0.8f) {
                pr.pos = aimPos;
                impact = true;
            } else {
                const Vec3 desiredDir = toTarget * (1.0f / dist);
                const float blend = pr.age < 0.20f ? 0.25f : 0.65f;
                const Vec3 curDir = length(pr.vel) > 0.1f ? normalized(pr.vel) : desiredDir;
                const Vec3 steer = normalized(curDir * (1.0f - blend) + desiredDir * blend);
                pr.vel = steer * speed;
                const Vec3 step = pr.vel * DT;
                const float stepLen = length(step);
                const RayHit wall = physics_.raycast(pr.pos, steer, stepLen);
                if (wall.hit) {
                    pr.pos = wall.pos;
                    impact = true;
                } else {
                    pr.pos = pr.pos + step;
                }
            }
        }

        if (impact) {
            const FortressProjectile copy = pr;
            fortressProjectiles_.erase(fortressProjectiles_.begin() + static_cast<std::ptrdiff_t>(i));
            const bool isThermo = (copy.kind == FortressProjectile::Kind::ThermobaricShell);
            const bool thermoMastery = isThermo && copy.special >= 0.5f;
            const bool isClusterParent =
                (copy.kind == FortressProjectile::Kind::HowitzerShell && copy.branch == Tier3Branch::PathA);
            const bool isBunkerBuster = (copy.kind == FortressProjectile::Kind::BunkerBusterMissile);
            detonateFortressExplosion(static_cast<int>(copy.padId), copy.sourceKind, copy.branch, copy.owner, copy.pos,
                                      copy.splashRadius, copy.damage, isBunkerBuster || isThermo, isThermo,
                                      thermoMastery ? 10.0f : 7.5f, thermoMastery ? 12.0f : 8.0f,
                                      thermoMastery ? 135.0f : 85.0f,
                                      isClusterParent ? static_cast<int>(std::lround(copy.special)) : 0);
            continue;
        }
        ++i;
    }
}

void Game::updateFortressAutoMines() {
    for (std::size_t i = 0; i < fortressAutoMines_.size();) {
        FortressAutoMine& m = fortressAutoMines_[i];
        m.remaining -= DT;
        if (m.remaining <= 0.0f) {
            fortressAutoMines_.erase(fortressAutoMines_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        bool triggered = false;
        for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
            const SoldierState& e = s_.soldiers[si];
            if (!e.alive || e.dummy || soldiers_[si].free) continue;
            if (std::fabs(e.figure.pos.y - m.pos.y) > 2.0f) continue;
            if (horizontalDistance(e.figure.pos, m.pos) <= 3.5f) {
                triggered = true;
                break;
            }
        }
        if (triggered) {
            const FortressAutoMine copy = m;
            fortressAutoMines_.erase(fortressAutoMines_.begin() + static_cast<std::ptrdiff_t>(i));
            const Vec3 blastPos = copy.pos + Vec3{0.0f, 0.25f, 0.0f};
            detonateFortressExplosion(static_cast<int>(copy.padId), StructureKind::MineLaserBarrier,
                                      Tier3Branch::PathB, copy.owner, blastPos, copy.splashRadius, copy.damage, false,
                                      false, 0.0f, 0.0f, 0.0f, 0);
            if (copy.padId < FORTRESS_PAD_COUNT && s_.fortress.pads[copy.padId].active()) {
                emitFortressTurretFire(static_cast<int>(copy.padId), blastPos,
                                       Vec3{std::sin(copy.yaw), 0.0f, std::cos(copy.yaw)}, blastPos, 1.0f);
            }
            continue;
        }
        ++i;
    }
}

// ---------------------------------------------------------------------------
// Main 60 Hz Defense Tick (All 14 Families & All 28 Tier-3 A/B Forms)
// ---------------------------------------------------------------------------

void Game::updateFortressDefenseTick() {
    if (!map_.waves || !map_.fortress || pvpActive_) return;

    // Keep enemyThermiteRem_ parallel to s_.soldiers and tick down.
    if (enemyThermiteRem_.size() != s_.soldiers.size()) {
        enemyThermiteRem_.resize(s_.soldiers.size(), 0.0f);
    }
    for (std::size_t i = 0; i < enemyThermiteRem_.size(); ++i) {
        if (!s_.soldiers[i].alive) {
            enemyThermiteRem_[i] = 0.0f;
        } else if (enemyThermiteRem_[i] > 0.0f) {
            enemyThermiteRem_[i] = std::max(enemyThermiteRem_[i] - DT, 0.0f);
        }
    }

    // Tick rebuild cooldowns, transient FX timers, EMP disable timers, and recompute Command Amplifier aura.
    padCommandAmpBonus_.fill(0.0f);
    const FortressValues& fv = values_->fortress;
    const float overchargeDmg =
        s_.fortress.overchargeActive ? std::max(fv.overchargeDamageFactor, 1.0f) : 1.0f;
    const float overchargeRof =
        s_.fortress.overchargeActive ? std::max(fv.overchargeFireRateFactor, 1.0f) : 1.0f;

    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(i)];
        FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(i)];

        if (!pad.active()) {
            if (pad.rebuildCooldown > 0.0f) {
                pad.rebuildCooldown = std::max(pad.rebuildCooldown - DT, 0.0f);
            }
            pad.fxBits = 0u;
            continue;
        }

        if (pi.empRem > 0.0f) pi.empRem = std::max(pi.empRem - DT, 0.0f);
        if (pi.fireFxRem > 0.0f) pi.fireFxRem = std::max(pi.fireFxRem - DT, 0.0f);
        if (pi.hitFlashRem > 0.0f) pi.hitFlashRem = std::max(pi.hitFlashRem - DT, 0.0f);
        if (pi.recentlyFiredRem > 0.0f) pi.recentlyFiredRem = std::max(pi.recentlyFiredRem - DT, 0.0f);
        if (pi.underAttackAlertCd > 0.0f) pi.underAttackAlertCd = std::max(pi.underAttackAlertCd - DT, 0.0f);

        std::uint8_t fx = 0u;
        if (pi.fireFxRem > 0.0f) fx = static_cast<std::uint8_t>(fx | PAD_FX_FIRE);
        if (pi.hitFlashRem > 0.0f) fx = static_cast<std::uint8_t>(fx | PAD_FX_HIT_FLASH);
        if (pi.empRem > 0.0f) fx = static_cast<std::uint8_t>(fx | PAD_FX_EMP);
        if (s_.fortress.overchargeActive) fx = static_cast<std::uint8_t>(fx | PAD_FX_OVERCHARGE);
        pad.fxBits = fx;

        // Pass 1: Repair & Support Hub Path B (Command Amplifier) aura (+25% at Lv.5, +40% & wider radius at Lv.6 Mastery).
        if (pad.kind == StructureKind::RepairSupportHub && pad.tier >= FORTRESS_BRANCH_TIER &&
            pad.branch == Tier3Branch::PathB && pi.empRem <= 0.0f) {
            const PadDef* hubDef = findFortressPadDef(i);
            if (hubDef) {
                const StructureValues& hubSv = fv.structure(StructureKind::RepairSupportHub);
                const bool ampMastery = pad.tier >= FORTRESS_MASTERY_TIER;
                const float auraRange = std::max(hubSv.range, 18.0f) + (ampMastery ? 6.0f : 0.0f);
                const float auraBonus = ampMastery ? std::max(hubSv.branchBSpecial + 0.15f, 0.40f)
                                                   : std::max(hubSv.branchBSpecial, 0.25f);
                for (int j = 0; j < FORTRESS_PAD_COUNT; ++j) {
                    if (j == i) continue;
                    const PadDef* otherDef = findFortressPadDef(j);
                    if (!otherDef) continue;
                    if (length(otherDef->pos - hubDef->pos) <= auraRange) {
                        padCommandAmpBonus_[static_cast<std::size_t>(j)] =
                            std::max(padCommandAmpBonus_[static_cast<std::size_t>(j)], auraBonus);
                    }
                }
            }
        }
    }

    // Pass 2: Advance active fire pools, arcing artillery/MLRS projectiles, and deployed auto-mines.
    updateFortressFirePools();
    updateFortressProjectiles();
    updateFortressAutoMines();

    // Pass 3: Tick every active non-EMP pad structure in deterministic pad index order (0..22).
    for (int padId = 0; padId < FORTRESS_PAD_COUNT; ++padId) {
        FortressPadState& pad = s_.fortress.pads[static_cast<std::size_t>(padId)];
        if (!pad.active()) continue;
        FortressPadInternal& pi = padInternal_[static_cast<std::size_t>(padId)];
        if (pi.empRem > 0.0f) {
            pi.focusTime = 0.0f;
            continue;
        }

        const PadDef* pd = findFortressPadDef(padId);
        if (!pd) continue;

        const StructureValues& sv = fv.structure(pad.kind);
        const bool isSpecialized = pad.tier >= FORTRESS_BRANCH_TIER;
        const bool isMastery = pad.tier >= FORTRESS_MASTERY_TIER;
        const float ampMult = 1.0f + padCommandAmpBonus_[static_cast<std::size_t>(padId)];
        const float effDmg = sv.damageFor(pad.tier, pad.branch) * overchargeDmg * ampMult;
        const float effRof = sv.fireRateFor(pad.tier, pad.branch) * overchargeRof * ampMult;
        const Vec3 muzzle = pd->pos + Vec3{0.0f, padMuzzleHeight(pad.kind), 0.0f};
        const int ownerSlot = pad.owner >= 0 ? static_cast<int>(pad.owner) : 0;

        pi.fireTimer = std::max(pi.fireTimer - DT, 0.0f);
        pi.specialTimer = std::max(pi.specialTimer - DT, 0.0f);

        switch (pad.kind) {
        // -------------------------------------------------------------------
        // 1. STEEL BARRICADE (Lv.1 wall, Lv.2-4 studs, Lv.5-A Mega Armor + Laser, Lv.5-B Shockwall, Lv.6 Mastery)
        // -------------------------------------------------------------------
        case StructureKind::SteelBarricade: {
            if (pad.tier <= 1 || effRof <= 0.0f) break;
            const bool mainWall = isMainBaseWallPad(map_, pd);
            const float wallRadiusPad = mainWall ? FORTRESS_MAIN_BASE_WALL_HALF_EXTENT : 0.0f;
            auto wallFaceMuzzle = [&](Vec3 towardPos) -> Vec3 {
                if (!mainWall) return muzzle;
                const Vec3 d = horizontal(towardPos - pd->pos);
                const float dl = length(d);
                if (dl < 0.05f) return muzzle;
                // Snap emitter to the outer face of the 4-sided perimeter wall facing the attacker.
                const Vec3 u = d * (1.0f / dl);
                const float scale = FORTRESS_MAIN_BASE_WALL_HALF_EXTENT / std::max(std::fabs(u.x), std::fabs(u.z));
                return pd->pos + Vec3{u.x * scale, 1.45f, u.z * scale};
            };
            if (isSpecialized && pad.branch == Tier3Branch::PathA) {
                // Path A: Mega Armor Wall + embrasure mini-laser (Lv.6 Mastery: twin-pulse laser + extended range).
                const float laserRange = std::max(sv.branchASpecial, sv.range) + (isMastery ? 3.0f : 0.0f) + wallRadiusPad;
                const int target = selectFortressTarget(padId, muzzle, laserRange, pad.priority, !mainWall);
                if (target < 0) break;
                const Vec3 tPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
                const Vec3 wMuzzle = wallFaceMuzzle(tPos);
                aimPadToward(pad, wMuzzle, tPos, degToRad(360.0f), DT);
                if (pi.fireTimer <= 0.0f) {
                    pi.fireTimer = 1.0f / effRof;
                    const Vec3 dir = normalized(tPos - wMuzzle);
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(target), effDmg,
                                        static_cast<int>(BodyPartKind::Chest), tPos, dir * (BULLET_IMPULSE * 0.5f),
                                        HitKind::Bullet, true, isMastery, false);
                    pushTracerCapped(s_, wMuzzle, tPos);
                    if (isMastery) {
                        // Lv.6 Mastery twin-pulse embrasure laser: arcs to a second target in range or double-taps primary.
                        int second = target;
                        float bestD = laserRange + 0.01f;
                        for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                            if (static_cast<int>(si) == target) continue;
                            const SoldierState& e = s_.soldiers[si];
                            if (!e.alive || e.dummy || soldiers_[si].free) continue;
                            const Vec3 c = enemyTargetCenter(e);
                            const float d = length(c - muzzle);
                            const Vec3 wm2 = wallFaceMuzzle(c);
                            if (d < bestD && lineOfSightClear(wm2, c)) {
                                bestD = d;
                                second = static_cast<int>(si);
                            }
                        }
                        if (s_.soldiers[static_cast<std::size_t>(second)].alive) {
                            const Vec3 sPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(second)]);
                            const Vec3 wm2 = wallFaceMuzzle(sPos);
                            const Vec3 sDir = normalized(sPos - wm2);
                            fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(second),
                                                effDmg * 0.75f, static_cast<int>(BodyPartKind::Chest), sPos,
                                                sDir * (BULLET_IMPULSE * 0.4f), HitKind::Bullet, true, true, false);
                            pushTracerCapped(s_, wm2, sPos);
                        }
                    }
                    emitFortressTurretFire(padId, wMuzzle, dir, tPos, isMastery ? 1.1f : 0.9f);
                }
            } else if (isSpecialized && pad.branch == Tier3Branch::PathB) {
                // Path B: High-Voltage Shockwall (Lv.6 Mastery: wider shock radius + longer stun + chain shock).
                if (pi.fireTimer > 0.0f) break;
                const float shockRange = std::max(sv.range, 4.5f) + (isMastery ? 2.0f : 0.0f) + wallRadiusPad;
                const float stunSec = std::max(sv.branchBSpecial, 1.5f) + (isMastery ? 0.8f : 0.0f);
                bool zapped = false;
                Vec3 lastTargetPos = muzzle + Vec3{std::sin(pad.yaw), 0.0f, std::cos(pad.yaw)};
                for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                    SoldierState& e = s_.soldiers[si];
                    if (!e.alive || e.dummy || soldiers_[si].free) continue;
                    const Vec3 tPos = enemyTargetCenter(e);
                    if (length(tPos - pd->pos) > shockRange) continue;
                    const Vec3 wMuzzle = wallFaceMuzzle(tPos);
                    zapped = true;
                    lastTargetPos = tPos;
                    const float bossScale = isBossEnemy(e.type) ? 0.55f : 1.0f;
                    soldiers_[si].staggerTimer = std::max(soldiers_[si].staggerTimer, stunSec * bossScale);
                    e.staggered = true;
                    if (e.type == EnemyType::Shieldbearer) e.shieldOpen = 1.0f;
                    if (e.type == EnemyType::Bomber && soldiers_[si].fuseTimer >= 0.0f) {
                        soldiers_[si].fuseTimer = std::max(soldiers_[si].fuseTimer, 0.6f);
                    }
                    if (navForSoldier(si).ready() && soldiers_[si].agent >= 0) {
                        navForSoldier(si).stopAgent(soldiers_[si].agent);
                    }
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, si, effDmg, static_cast<int>(BodyPartKind::Chest),
                                        tPos, normalized(tPos - wMuzzle) * (BULLET_IMPULSE * 0.6f), HitKind::Bullet,
                                        false, false, false);
                    emit(EventKind::ChainLightningArc, wMuzzle, isMastery ? 3.0f : 2.0f);
                    events_.back().direction = tPos;
                    events_.back().value = 0;
                    events_.back().player = -1;
                    if (isMastery) {
                        // Lv.6 Mastery chain shock to nearest neighbor within 5 m of shocked enemy.
                        int chainIdx = -1;
                        float bestChain = 5.0f;
                        for (std::size_t cj = 0; cj < s_.soldiers.size(); ++cj) {
                            if (cj == si || !s_.soldiers[cj].alive || s_.soldiers[cj].dummy || soldiers_[cj].free) continue;
                            const float cd = length(enemyTargetCenter(s_.soldiers[cj]) - tPos);
                            if (cd < bestChain) {
                                bestChain = cd;
                                chainIdx = static_cast<int>(cj);
                            }
                        }
                        if (chainIdx >= 0) {
                            const Vec3 cPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(chainIdx)]);
                            const float cBoss = isBossEnemy(s_.soldiers[static_cast<std::size_t>(chainIdx)].type) ? 0.55f : 1.0f;
                            soldiers_[static_cast<std::size_t>(chainIdx)].staggerTimer =
                                std::max(soldiers_[static_cast<std::size_t>(chainIdx)].staggerTimer, stunSec * 0.65f * cBoss);
                            s_.soldiers[static_cast<std::size_t>(chainIdx)].staggered = true;
                            fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(chainIdx),
                                                effDmg * 0.65f, static_cast<int>(BodyPartKind::Chest), cPos, {},
                                                HitKind::Bullet, false, false, false);
                            emit(EventKind::ChainLightningArc, tPos, 2.5f);
                            events_.back().direction = cPos;
                            events_.back().value = 1;
                            events_.back().player = -1;
                        }
                    }
                }
                if (zapped) {
                    pi.fireTimer = 1.0f / effRof;
                    const Vec3 wMuzzle = wallFaceMuzzle(lastTargetPos);
                    emitFortressTurretFire(padId, wMuzzle, normalized(lastTargetPos - wMuzzle), lastTargetPos, 1.0f);
                }
            } else {
                // Lv.2-4: melee defensive arc against attackers hugging the barricade/perimeter wall.
                if (pi.fireTimer > 0.0f) break;
                const int target = selectFortressTarget(padId, pd->pos + Vec3{0.0f, 0.9f, 0.0f},
                                                        sv.range + wallRadiusPad, TargetPriority::Nearest, false);
                if (target >= 0) {
                    const Vec3 tPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
                    const Vec3 wMuzzle = wallFaceMuzzle(tPos);
                    pi.fireTimer = 1.0f / effRof;
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(target), effDmg,
                                        static_cast<int>(BodyPartKind::Chest), tPos, {}, HitKind::Bullet, false, false,
                                        false);
                    emitFortressTurretFire(padId, wMuzzle, normalized(tPos - wMuzzle), tPos, 0.7f);
                }
            }
            break;
        }

        // -------------------------------------------------------------------
        // 2. FLOOR TRAP (Lv.1-4 slow+dmg, Lv.5-A Cryo Stasis Grid, Lv.5-B Thermite Armor-Breaker, Lv.6 Mastery)
        // -------------------------------------------------------------------
        case StructureKind::FloorTrap: {
            if (pi.fireTimer > 0.0f || effRof <= 0.0f) break;
            const bool isCryo = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isThermite = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const float trapRange = std::max(sv.range, 4.2f) + ((isMastery && (isCryo || isThermite)) ? 1.2f : 0.0f);
            bool hitAny = false;
            Vec3 lastTargetPos = pd->pos + Vec3{0.0f, 0.5f, 0.0f};

            for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                SoldierState& e = s_.soldiers[si];
                if (!e.alive || e.dummy || soldiers_[si].free) continue;
                if (std::fabs(e.figure.pos.y - pd->pos.y) > 2.2f) continue;
                if (horizontalDistance(e.figure.pos, pd->pos) > trapRange) continue;

                hitAny = true;
                const Vec3 tPos = enemyTargetCenter(e);
                lastTargetPos = tPos;
                SoldierInternal& intern = soldiers_[si];

                if (isCryo) {
                    const bool alreadySlowed = intern.cryoTimer > 0.05f;
                    const float slowDur = (isBossEnemy(e.type) ? 2.2f : 3.8f) + (isMastery ? 1.5f : 0.0f);
                    intern.cryoTimer = std::max(intern.cryoTimer, slowDur);
                    e.cryoSlow = intern.cryoTimer;
                    intern.aiTimer = 0.0f;
                    const bool staggerTarget =
                        (isMastery && !isBossEnemy(e.type)) ||
                        e.type == EnemyType::Rusher || e.type == EnemyType::K9 || e.type == EnemyType::Bomber;
                    if (staggerTarget) {
                        intern.staggerTimer = std::max(intern.staggerTimer, isMastery ? 1.35f : 0.85f);
                        e.staggered = true;
                        if (navForSoldier(si).ready() && intern.agent >= 0) {
                            navForSoldier(si).stopAgent(intern.agent);
                        }
                    }
                    // Lv.6 Mastery brittle bonus: +35% damage against cryo-chilled enemies.
                    const float cryoDmg = (isMastery && alreadySlowed) ? (effDmg * 1.35f) : effDmg;
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, si, cryoDmg, static_cast<int>(BodyPartKind::Chest),
                                        tPos, {}, HitKind::Explosion, false, false, false);
                } else if (isThermite) {
                    enemyThermiteRem_[si] = std::max(enemyThermiteRem_[si], isMastery ? 7.0f : 4.5f);
                    const float burnSec = isMastery ? 4.0f : 2.5f;
                    intern.burnRem = std::max(intern.burnRem, burnSec);
                    intern.burnDamage = std::max(intern.burnDamage, effDmg * (isMastery ? 0.55f : 0.25f));
                    intern.burnSource = {KillSource::Fortress, static_cast<int>(pad.kind)};
                    intern.burnPlayer = ownerSlot;
                    e.burning = std::max(e.burning, burnSec);
                    if (e.type == EnemyType::Shieldbearer) {
                        e.shieldOpen = 1.0f;
                        e.shieldWindow = false;
                        intern.windowRem = 0.0f;
                    }
                    if (isHeavyArmored(e.type) && e.helmet) {
                        intern.helmetRem -= effDmg * (isMastery ? 1.90f : 1.25f);
                        e.helmetHpFraction =
                            intern.helmetMax > 0.0f ? std::clamp(intern.helmetRem / intern.helmetMax, 0.0f, 1.0f) : 0.0f;
                        if (intern.helmetRem <= 0.0f) {
                            knockHelmetOff(si, enemyTargetHead(e), {0.0f, 1.0f, 0.0f});
                        }
                    }
                    if (e.type == EnemyType::Technician && e.droneActive) {
                        hitEngineerDrone(si, effDmg * (isMastery ? 1.30f : 0.85f), tPos + Vec3{0.0f, 0.7f, 0.0f},
                                         {0.0f, 1.0f, 0.0f});
                    }
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, si, effDmg, static_cast<int>(BodyPartKind::Chest),
                                        tPos, {}, HitKind::Burn, true, true, false);
                } else {
                    // Base Lv.1-4: slowing interference floor field + pulse damage.
                    const float slowDur = isBossEnemy(e.type) ? 1.0f : 1.8f;
                    intern.cryoTimer = std::max(intern.cryoTimer, slowDur);
                    e.cryoSlow = intern.cryoTimer;
                    intern.aiTimer = 0.0f;
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, si, effDmg, static_cast<int>(BodyPartKind::Chest),
                                        tPos, {}, HitKind::Bullet, false, false, false);
                }
            }
            if (hitAny) {
                pi.fireTimer = 1.0f / effRof;
                if (isCryo) {
                    emit(EventKind::CryoBurst, pd->pos + Vec3{0.0f, 0.25f, 0.0f}, trapRange);
                    events_.back().player = -1;
                }
                emitFortressTurretFire(padId, pd->pos + Vec3{0.0f, 0.2f, 0.0f}, normalized(lastTargetPos - pd->pos),
                                       lastTargetPos, 0.85f);
            }
            break;
        }

        // -------------------------------------------------------------------
        // 3. MINE & LASER BARRIER (Lv.1-4 tripwire, Lv.5-A Plasma Cutter, Lv.5-B Auto-Claymore, Lv.6 Mastery)
        // -------------------------------------------------------------------
        case StructureKind::MineLaserBarrier: {
            if (effRof <= 0.0f) break;
            if (isSpecialized && pad.branch == Tier3Branch::PathA) {
                // Path A: Plasma Cutter Grid (Lv.6 Mastery: +2 m wider beam grid, ignores shields, 1.30x faster ticks).
                if (pi.fireTimer > 0.0f) break;
                const float beamRange = std::max(sv.branchASpecial, sv.range) + (isMastery ? 2.0f : 0.0f);
                bool sliced = false;
                Vec3 lastHit = muzzle;
                for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                    SoldierState& e = s_.soldiers[si];
                    if (!e.alive || e.dummy || soldiers_[si].free) continue;
                    const Vec3 tPos = enemyTargetCenter(e);
                    if (std::fabs(e.figure.pos.y - pd->pos.y) > 2.4f) continue;
                    if (horizontalDistance(e.figure.pos, pd->pos) > beamRange) continue;
                    sliced = true;
                    lastHit = tPos;
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, si, effDmg, static_cast<int>(BodyPartKind::Chest),
                                        tPos, normalized(tPos - muzzle) * (BULLET_IMPULSE * 0.8f), HitKind::Bullet,
                                        true, isMastery, false);
                    pushTracerCapped(s_, muzzle, tPos);
                }
                if (sliced) {
                    pi.fireTimer = 1.0f / (effRof * (isMastery ? 1.30f : 1.0f));
                    emitFortressTurretFire(padId, muzzle, normalized(lastHit - muzzle), lastHit, 1.0f);
                }
            } else if (isSpecialized && pad.branch == Tier3Branch::PathB) {
                // Path B: Auto-Claymore Dispenser (Lv.5: 5 mines; Lv.6 Mastery: 8 mines + larger blast + 1.35x faster restock).
                if (pi.fireTimer > 0.0f) break;
                const int baseMaxMines = std::clamp(static_cast<int>(std::lround(sv.branchBSpecial)), 1, 6);
                const int maxMines = isMastery ? std::min(baseMaxMines + 3, 9) : baseMaxMines;
                int ownMines = 0;
                for (const FortressAutoMine& m : fortressAutoMines_) {
                    if (static_cast<int>(m.padId) == padId) ++ownMines;
                }
                if (ownMines < maxMines && fortressAutoMines_.size() < MAX_FORTRESS_AUTO_MINES) {
                    const int slotIdx = pi.burstParity++ % maxMines;
                    const Vec3 fwd{std::sin(pd->defaultYaw), 0.0f, std::cos(pd->defaultYaw)};
                    const Vec3 right{-fwd.z, 0.0f, fwd.x};
                    const float distOut = 1.3f + 0.55f * static_cast<float>(slotIdx);
                    const float side = (static_cast<float>(slotIdx % 3) - 1.0f) * 1.15f;
                    Vec3 minePos = pd->pos + fwd * distOut + right * side;
                    const RayHit wall = physics_.raycast(pd->pos + Vec3{0.0f, 0.4f, 0.0f},
                                                         normalized(minePos - pd->pos), length(minePos - pd->pos));
                    if (wall.hit) minePos = pd->pos + fwd * 0.8f;

                    FortressAutoMine mine;
                    mine.pos = minePos;
                    mine.yaw = pd->defaultYaw;
                    mine.damage = effDmg;
                    mine.splashRadius = std::max(sv.splashRadius, 4.2f) + (isMastery ? 1.5f : 0.0f);
                    mine.remaining = 30.0f;
                    mine.padId = static_cast<std::uint8_t>(padId);
                    mine.owner = static_cast<std::int8_t>(ownerSlot);
                    fortressAutoMines_.push_back(mine);

                    pi.fireTimer = 1.0f / (effRof * (isMastery ? 1.35f : 1.0f));
                    emit(EventKind::ClaymorePlace, minePos, 0.8f);
                    events_.back().player = static_cast<std::int8_t>(ownerSlot);
                    emitFortressTurretFire(padId, muzzle, fwd, minePos, 0.8f);
                }
            } else {
                // Base Lv.1-4: proximity tripwire blast when enemy enters choke range.
                if (pi.fireTimer > 0.0f) break;
                const int target = selectFortressTarget(padId, muzzle, sv.range, pad.priority, false);
                if (target >= 0) {
                    const Vec3 blastPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
                    pi.fireTimer = 1.0f / effRof;
                    detonateFortressExplosion(padId, pad.kind, pad.branch, ownerSlot, blastPos,
                                              std::max(sv.splashRadius, 4.0f), effDmg, false, false, 0.0f, 0.0f, 0.0f,
                                              0);
                    emitFortressTurretFire(padId, muzzle, normalized(blastPos - muzzle), blastPos, 1.0f);
                }
            }
            break;
        }

        // -------------------------------------------------------------------
        // 4. TWIN AUTOCANNON (Lv.1-4 dual-barrel, Lv.5-A Quad Shredder, Lv.5-B AP Explosive, Lv.6 Mastery)
        // -------------------------------------------------------------------
        case StructureKind::TwinAutocannon: {
            if (effRof <= 0.0f) break;
            const Vec3 pivotPos = pd->pos + Vec3{0.0f, FORTRESS_DEFENSE_BASE_Y + twinAutocannonPivotY(pad.tier), 0.0f};
            const int target = selectFortressTarget(padId, pivotPos, sv.range, pad.priority, true);
            if (target < 0) break;
            const Vec3 tPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
            aimPadToward(pad, pivotPos, tPos, degToRad(540.0f), DT);
            const Vec3 aimDelta = tPos - pivotPos;
            const float wantYaw = std::atan2(aimDelta.x, aimDelta.z);
            if (std::fabs(angleDiff(pad.yaw, wantYaw)) > degToRad(22.0f)) break;

            const bool isQuad = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isApExp = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const float quadRof = (isQuad && isMastery) ? (effRof * 1.30f) : effRof;
            const float interval = 1.0f / quadRof;
            int shotsThisTick = 0;
            const int maxShotsPerTick = isQuad ? (isMastery ? 6 : 4) : 2;
            while (pi.fireTimer <= 0.0f && shotsThisTick < maxShotsPerTick) {
                if (!s_.soldiers[static_cast<std::size_t>(target)].alive) break;
                pi.fireTimer += interval;
                ++shotsThisTick;
                const int barrelIdx = pi.burstParity++;
                const Vec3 barrelMuzzle =
                    twinAutocannonMuzzleWorld(pd->pos, pad.tier, pad.branch, pad.yaw, pad.pitch, barrelIdx);
                const Vec3 dir = safeDir(tPos - barrelMuzzle);

                if (isApExp) {
                    const float blastRad = std::max(sv.branchBSpecial, 3.0f) + (isMastery ? 1.4f : 0.0f);
                    const float blastDmg = effDmg * (isMastery ? 1.25f : 1.0f);
                    detonateFortressExplosion(padId, pad.kind, pad.branch, ownerSlot, tPos, blastRad, blastDmg, true,
                                              false, 0.0f, 0.0f, 0.0f, 0);
                } else {
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(target), effDmg,
                                        static_cast<int>(BodyPartKind::Chest), tPos, dir * (BULLET_IMPULSE * 0.7f),
                                        HitKind::Bullet, isQuad && isMastery, false, false);
                }
                pushTracerCapped(s_, barrelMuzzle, tPos);
                if (shotsThisTick == 1) {
                    emitFortressTurretFire(padId, barrelMuzzle, dir, tPos, 1.0f);
                    if (!events_.empty() && events_.back().kind == EventKind::FortressTurretFire) {
                        events_.back().value |= ((barrelIdx & 3) << 11);
                    }
                }
            }
            break;
        }

        // -------------------------------------------------------------------
        // 5. INFERNO THROWER (Lv.1-4 flame cone+burn, Lv.5-A Napalm Rain, Lv.5-B Cryo Frost, Lv.6 Mastery)
        // -------------------------------------------------------------------
        case StructureKind::InfernoThrower: {
            if (effRof <= 0.0f) break;
            const int target = selectFortressTarget(padId, muzzle, sv.range, pad.priority, true);
            if (target < 0) break;
            const Vec3 tPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
            aimPadToward(pad, muzzle, tPos, degToRad(260.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / effRof;
            const Vec3 coneDir = safeDir(horizontal(tPos - muzzle), {std::sin(pad.yaw), 0.0f, std::cos(pad.yaw)});
            const bool isNapalm = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isCryo = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const float cosHalf = std::cos(degToRad((isCryo && isMastery) ? 36.0f : 28.0f));
            const float pulseDmg = effDmg * 0.45f;

            for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                SoldierState& e = s_.soldiers[si];
                if (!e.alive || e.dummy || soldiers_[si].free) continue;
                const Vec3 c = enemyTargetCenter(e);
                const float d = length(c - muzzle);
                if (d > sv.range) continue;
                const Vec3 flat = horizontal(c - muzzle);
                const float fl = length(flat);
                if (fl > 0.6f && dot(flat * (1.0f / fl), coneDir) < cosHalf) continue;
                if (!lineOfSightClear(muzzle, c)) continue;

                if (isCryo) {
                    SoldierInternal& intern = soldiers_[si];
                    const bool chilled = intern.cryoTimer > 0.05f;
                    const float dur = (isBossEnemy(e.type) ? 2.4f : 4.2f) + (isMastery ? 1.8f : 0.0f);
                    intern.cryoTimer = std::max(intern.cryoTimer, dur);
                    e.cryoSlow = intern.cryoTimer;
                    intern.aiTimer = 0.0f;
                    if ((isMastery && !isBossEnemy(e.type)) || e.type == EnemyType::Rusher || e.type == EnemyType::K9) {
                        intern.staggerTimer = std::max(intern.staggerTimer, isMastery ? 1.20f : 0.75f);
                        e.staggered = true;
                        if (navForSoldier(si).ready() && intern.agent >= 0) {
                            navForSoldier(si).stopAgent(intern.agent);
                        }
                    }
                    const float frostDmg = (isMastery && chilled) ? (pulseDmg * 1.30f) : pulseDmg;
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, si, frostDmg, static_cast<int>(BodyPartKind::Chest),
                                        c, {}, HitKind::Explosion, false, false, false);
                } else {
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, si, pulseDmg, static_cast<int>(BodyPartKind::Chest),
                                        c, {}, HitKind::Burn, false, false, false);
                    if (s_.soldiers[si].alive) {
                        soldiers_[si].burnRem = std::max(soldiers_[si].burnRem, (isNapalm && isMastery) ? 4.8f : 3.0f);
                        soldiers_[si].burnDamage =
                            std::max(soldiers_[si].burnDamage, effDmg * ((isNapalm && isMastery) ? 0.70f : 0.50f));
                        soldiers_[si].burnSource = {KillSource::Fortress, static_cast<int>(pad.kind)};
                        soldiers_[si].burnPlayer = ownerSlot;
                        s_.soldiers[si].burning = soldiers_[si].burnRem;
                    }
                }
            }

            if (isNapalm && pi.specialTimer <= 0.0f) {
                pi.specialTimer = isMastery ? 0.85f : 1.25f;
                const Vec3 poolPos = s_.soldiers[static_cast<std::size_t>(target)].figure.pos;
                if (fortressFirePools_.size() >= MAX_FORTRESS_FIRE_POOLS) {
                    fortressFirePools_.erase(fortressFirePools_.begin());
                }
                FortressFirePool fp;
                fp.pos = poolPos;
                fp.radius = std::max(sv.splashRadius, 3.2f) + (isMastery ? 1.4f : 0.0f);
                fp.remaining = std::max(sv.branchASpecial, 5.0f) + (isMastery ? 3.0f : 0.0f);
                fp.damagePerSec = effDmg * (isMastery ? 0.90f : 0.65f);
                fp.padId = static_cast<std::uint8_t>(padId);
                fp.kind = pad.kind;
                fp.owner = static_cast<std::int8_t>(ownerSlot);
                fortressFirePools_.push_back(fp);

                if (s_.fireZones.size() < MAX_VISUAL_FIRE_ZONES) {
                    FireField vis;
                    vis.pos = poolPos;
                    vis.radius = fp.radius;
                    vis.age = 0.0f;
                    vis.duration = fp.remaining;
                    vis.damagePerSec = 0.0f;
                    vis.owner = static_cast<std::int8_t>(ownerSlot);
                    vis.noSelfDamage = true;
                    s_.fireZones.push_back(vis);
                }
            } else if (isCryo && pi.specialTimer <= 0.0f) {
                pi.specialTimer = 0.75f;
                emit(EventKind::CryoBurst, tPos, sv.splashRadius + (isMastery ? 1.2f : 0.0f));
                events_.back().player = -1;
            }
            emitFortressTurretFire(padId, muzzle, normalized(tPos - muzzle), tPos, 0.9f);
            break;
        }

        // -------------------------------------------------------------------
        // 6. TESLA COIL (Lv.1-4 arc chain 3/4, Lv.5-A Storm 6 chains -> Lv.6 9 chains, Lv.5-B EMP -> Lv.6 Mega EMP)
        // -------------------------------------------------------------------
        case StructureKind::TeslaCoil: {
            if (effRof <= 0.0f) break;
            const int primary = selectFortressTarget(padId, muzzle, sv.range, pad.priority, true);
            if (primary < 0) break;
            const Vec3 primaryPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(primary)]);
            aimPadToward(pad, muzzle, primaryPos, degToRad(360.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / effRof;
            const bool isStorm = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isEmp = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const int stormBase = std::clamp(static_cast<int>(std::lround(sv.branchASpecial)), 4, 8);
            const int maxTargets = isStorm ? (isMastery ? std::max(stormBase + 3, 9) : stormBase)
                                           : (isEmp && isMastery ? 6 : (pad.tier >= 2 ? 4 : 3));
            const float hopRadius = isStorm
                                        ? (sv.splashRadius + (isMastery ? 3.5f : 1.5f))
                                        : (std::max(sv.splashRadius, 7.5f) + (isEmp && isMastery ? 2.5f : 0.0f));
            const float hopDecay = (isStorm && isMastery) ? 0.90f : 0.82f;

            std::vector<int> hitIds;
            hitIds.reserve(static_cast<std::size_t>(maxTargets));
            hitIds.push_back(primary);

            Vec3 curPos = muzzle;
            for (int hop = 0; hop < maxTargets; ++hop) {
                const int curIdx = hitIds[static_cast<std::size_t>(hop)];
                const Vec3 ePos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(curIdx)]);
                const float hopDmg = (hop == 0) ? effDmg : (effDmg * hopDecay);

                if (isEmp) {
                    SoldierState& es = s_.soldiers[static_cast<std::size_t>(curIdx)];
                    SoldierInternal& ein = soldiers_[static_cast<std::size_t>(curIdx)];
                    const float bossScale = isBossEnemy(es.type) ? 0.55f : 1.0f;
                    const float stunDur = (std::max(sv.branchBSpecial, 2.0f) + (isMastery ? 1.2f : 0.0f)) * bossScale;
                    ein.staggerTimer = std::max(ein.staggerTimer, stunDur);
                    es.staggered = true;
                    ein.empDisruptTimer = std::max(ein.empDisruptTimer, (isMastery ? 6.5f : 4.5f) * bossScale);
                    es.empDisrupted = ein.empDisruptTimer;
                    if (es.type == EnemyType::Shieldbearer) es.shieldOpen = 1.0f;
                    if (es.type == EnemyType::Phantom) {
                        ein.teleportCooldown = std::max(ein.teleportCooldown, isMastery ? 7.5f : 5.0f);
                    }
                    if (es.type == EnemyType::Technician && es.droneActive) {
                        hitEngineerDrone(static_cast<std::size_t>(curIdx), hopDmg * (isMastery ? 1.8f : 1.4f),
                                         ePos + Vec3{0.0f, 0.7f, 0.0f}, normalized(ePos - curPos));
                    }
                    if (navForSoldier(static_cast<std::size_t>(curIdx)).ready() && ein.agent >= 0) {
                        navForSoldier(static_cast<std::size_t>(curIdx)).stopAgent(ein.agent);
                    }
                }

                fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(curIdx), hopDmg,
                                    static_cast<int>(BodyPartKind::Chest), ePos, {}, HitKind::Bullet, isEmp, false,
                                    false);
                emit(EventKind::ChainLightningArc, curPos, static_cast<float>(pad.tier));
                events_.back().direction = ePos;
                events_.back().value = hop;
                events_.back().player = -1;
                curPos = ePos;

                if (hop + 1 >= maxTargets) break;
                int nextIdx = -1;
                float bestHopDist = hopRadius + 0.001f;
                for (std::size_t j = 0; j < s_.soldiers.size(); ++j) {
                    if (!s_.soldiers[j].alive || s_.soldiers[j].dummy || soldiers_[j].free) continue;
                    if (std::find(hitIds.begin(), hitIds.end(), static_cast<int>(j)) != hitIds.end()) continue;
                    const float d = length(enemyTargetCenter(s_.soldiers[j]) - ePos);
                    if (d < bestHopDist) {
                        bestHopDist = d;
                        nextIdx = static_cast<int>(j);
                    }
                }
                if (nextIdx < 0) break;
                hitIds.push_back(nextIdx);
            }

            // EMP Disruptor also fries enemy Technician sentry guns within range!
            if (isEmp) {
                const float empSentryRange = sv.range + (isMastery ? 5.0f : 0.0f);
                for (std::size_t si = s_.sentries.size(); si-- > 0;) {
                    const Vec3 sPos = s_.sentries[si].pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f};
                    if (length(sPos - muzzle) <= empSentryRange) {
                        damageSentry(si, effDmg * (isMastery ? 2.4f : 1.8f), sPos, normalized(sPos - muzzle));
                    }
                }
                emit(EventKind::EmpExplosion, primaryPos, isMastery ? 8.0f : 5.5f);
                events_.back().player = -1;
            }
            emitFortressTurretFire(padId, muzzle, normalized(primaryPos - muzzle), primaryPos, 1.0f);
            break;
        }

        // -------------------------------------------------------------------
        // 7. REPAIR & SUPPORT HUB (Lv.1-4 repair+ammo, Lv.5-A 2 Drones -> Lv.6 3 Drones, Lv.5-B +25% -> Lv.6 +40% Amp)
        // -------------------------------------------------------------------
        case StructureKind::RepairSupportHub: {
            if (effRof <= 0.0f) break;
            const bool isDroneHangar = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const float repairRange =
                isDroneHangar ? (sv.range * (isMastery ? 1.60f : 1.35f)) : sv.range;

            if (pi.fireTimer <= 0.0f) {
                if (isDroneHangar) {
                    // Path A: 2 autonomous repair drones at Lv.5, 3 drones + faster repair at Lv.6 Mastery.
                    const int baseDrones = std::clamp(static_cast<int>(std::lround(sv.branchASpecial)), 1, 4);
                    const int droneCount = isMastery ? std::max(baseDrones + 1, 3) : baseDrones;
                    const float healPerDrone = effDmg * (isMastery ? 1.35f : 1.0f);
                    std::array<int, FORTRESS_PAD_COUNT> cands{};
                    int candCount = 0;
                    for (int j = 0; j < FORTRESS_PAD_COUNT; ++j) {
                        if (j == padId) continue;
                        const FortressPadState& other = s_.fortress.pads[static_cast<std::size_t>(j)];
                        if (!other.active() || other.hp >= other.hpMax - 0.1f) continue;
                        const PadDef* oDef = findFortressPadDef(j);
                        if (!oDef || length(oDef->pos - pd->pos) > repairRange) continue;
                        cands[static_cast<std::size_t>(candCount++)] = j;
                    }
                    std::sort(cands.begin(), cands.begin() + candCount, [&](int a, int b) {
                        const FortressPadState& pa = s_.fortress.pads[static_cast<std::size_t>(a)];
                        const FortressPadState& pb = s_.fortress.pads[static_cast<std::size_t>(b)];
                        const float ra = pa.hpMax > 1.0f ? (pa.hp / pa.hpMax) : 1.0f;
                        const float rb = pb.hpMax > 1.0f ? (pb.hp / pb.hpMax) : 1.0f;
                        if (std::fabs(ra - rb) > 1.0e-4f) return ra < rb;
                        return a < b;
                    });
                    if (candCount > 0) {
                        pi.fireTimer = 1.0f / effRof;
                    }
                    for (int d = 0; d < std::min(droneCount, candCount); ++d) {
                        const int targetPad = cands[static_cast<std::size_t>(d)];
                        FortressPadState& other = s_.fortress.pads[static_cast<std::size_t>(targetPad)];
                        other.hp = std::min(other.hp + healPerDrone, other.hpMax);
                        const PadDef* oDef = findFortressPadDef(targetPad);
                        if (oDef && d == 0) {
                            emitFortressTurretFire(padId, muzzle, normalized(oDef->pos - muzzle), oDef->pos, 0.7f);
                        }
                    }
                } else {
                    // Base Lv.1-4 & Path B: passive auto-repair aura for all damaged neighboring pads in range.
                    bool healedAny = false;
                    Vec3 healedPos = muzzle;
                    for (int j = 0; j < FORTRESS_PAD_COUNT; ++j) {
                        if (j == padId) continue;
                        FortressPadState& other = s_.fortress.pads[static_cast<std::size_t>(j)];
                        if (!other.active() || other.hp >= other.hpMax - 0.1f) continue;
                        const PadDef* oDef = findFortressPadDef(j);
                        if (!oDef || length(oDef->pos - pd->pos) > repairRange) continue;
                        other.hp = std::min(other.hp + effDmg, other.hpMax);
                        healedAny = true;
                        healedPos = oDef->pos;
                    }
                    if (healedAny) {
                        pi.fireTimer = 1.0f / effRof;
                        emitFortressTurretFire(padId, muzzle, normalized(healedPos - muzzle), healedPos, 0.6f);
                    }
                }
            }

            // Player ammo & armor plate resupply aura every 3.0 s.
            if (pi.specialTimer <= 0.0f) {
                pi.specialTimer = 3.0f;
                const float supplyRange = std::max(sv.range * 0.55f, 9.0f);
                auto resupplyActivePlayer = [&]() {
                    PlayerState& ps = s_.player;
                    if (ps.dead || ps.downed || ps.bledOut) return;
                    if (length(ps.pos - pd->pos) > supplyRange) return;
                    const int maxPlates = std::max(ps.sparePlates, values_->armor.maxSparePlates);
                    if (ps.sparePlates < maxPlates) {
                        ps.sparePlates = std::min(ps.sparePlates + 1, maxPlates);
                    }
                    const int nSlots = std::clamp(s_.weaponCount, 2, STATE_WEAPON_SLOTS);
                    for (int sl = 0; sl < nSlots; ++sl) {
                        WeaponState& ws = s_.weaponSlots[static_cast<std::size_t>(sl)];
                        if (ws.reserveMax > 0 && ws.reserve >= 0 && ws.reserve < ws.reserveMax) {
                            ws.reserve = std::min(ws.reserve + std::max(ws.magazine, 1), ws.reserveMax);
                            if (sl == s_.activeWeapon) s_.weapon.reserve = ws.reserve;
                        }
                    }
                    syncWeaponState();
                };
                if (!coopActive_) {
                    resupplyActivePlayer();
                } else {
                    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                        if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
                        const PlayerContextScope ctx(*this, p);
                        resupplyActivePlayer();
                    }
                }
            }
            break;
        }

        // -------------------------------------------------------------------
        // 8. SNIPER TURRET (Lv.1-4 precision 75m, Lv.5-A Headhunter, Lv.5-B Anti-Materiel, Lv.6 Mastery)
        // -------------------------------------------------------------------
        case StructureKind::SniperTurret: {
            if (effRof <= 0.0f) break;
            const int target = selectFortressTarget(padId, muzzle, sv.range, pad.priority, true);
            if (target < 0) break;
            const bool isHeadhunter = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isAntiMateriel = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const SoldierState& tgt = s_.soldiers[static_cast<std::size_t>(target)];
            const Vec3 tPos = isHeadhunter ? enemyTargetHead(tgt) : enemyTargetCenter(tgt);
            aimPadToward(pad, muzzle, tPos, degToRad(260.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / (effRof * ((isHeadhunter && isMastery) ? 1.20f : 1.0f));
            const Vec3 dir = normalized(tPos - muzzle);
            Vec3 endPos = tPos;

            if (isHeadhunter) {
                const float headMult = std::max(sv.branchASpecial, 2.0f) + (isMastery ? 0.80f : 0.0f);
                fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(target), effDmg * headMult,
                                    static_cast<int>(BodyPartKind::Head), tPos, dir * (BULLET_IMPULSE * 1.4f),
                                    HitKind::Bullet, true, isMastery, true);
            } else if (isAntiMateriel) {
                // Pierces up to 3 enemies at Lv.5, 5 enemies + +35% boss/armored bonus at Lv.6 Mastery!
                const int basePierce = std::clamp(static_cast<int>(std::lround(sv.branchBSpecial)), 2, 5);
                const int maxPierce = isMastery ? std::max(basePierce + 2, 5) : basePierce;
                struct LineHit {
                    std::size_t idx;
                    float along;
                    Vec3 pos;
                };
                std::vector<LineHit> lineHits;
                for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                    const SoldierState& e = s_.soldiers[si];
                    if (!e.alive || e.dummy || soldiers_[si].free) continue;
                    const Vec3 c = enemyTargetCenter(e);
                    const float along = dot(c - muzzle, dir);
                    if (along < 0.0f || along > sv.range) continue;
                    const float perp = length(c - (muzzle + dir * along));
                    const float hitRad = (e.type == EnemyType::CommanderVex) ? 2.4f : (isMastery ? 1.15f : 0.95f);
                    if (perp <= hitRad || static_cast<int>(si) == target) {
                        lineHits.push_back({si, along, c});
                    }
                }
                std::sort(lineHits.begin(), lineHits.end(), [](const LineHit& a, const LineHit& b) {
                    if (std::fabs(a.along - b.along) > 1.0e-4f) return a.along < b.along;
                    return a.idx < b.idx;
                });
                const int count = std::min<int>(static_cast<int>(lineHits.size()), maxPierce);
                for (int h = 0; h < count; ++h) {
                    const LineHit& lh = lineHits[static_cast<std::size_t>(h)];
                    endPos = lh.pos;
                    const EnemyType et = s_.soldiers[lh.idx].type;
                    if (isHeavyArmored(et) && s_.soldiers[lh.idx].helmet) {
                        knockHelmetOff(lh.idx, enemyTargetHead(s_.soldiers[lh.idx]), dir);
                    }
                    float hitDmg = effDmg;
                    if (isMastery && (isBossEnemy(et) || isHeavyArmored(et))) hitDmg *= 1.35f;
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, lh.idx, hitDmg,
                                        static_cast<int>(BodyPartKind::Chest), lh.pos, dir * (BULLET_IMPULSE * 1.8f),
                                        HitKind::Bullet, true, true, false);
                }
            } else {
                fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(target), effDmg,
                                    static_cast<int>(BodyPartKind::Chest), tPos, dir * (BULLET_IMPULSE * 1.2f),
                                    HitKind::Bullet, false, false, false);
            }
            pushTracerCapped(s_, muzzle, endPos);
            emitFortressTurretFire(padId, muzzle, dir, endPos, 1.0f);
            break;
        }

        // -------------------------------------------------------------------
        // 9. FLAK SHOTGUN TURRET (Lv.1-4 buckshot, Lv.5-A Dragon's Breath, Lv.5-B Concussion, Lv.6 Mastery)
        // -------------------------------------------------------------------
        case StructureKind::FlakShotgunTurret: {
            if (effRof <= 0.0f) break;
            const bool isDragonsBreath = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isConcussion = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const float effRange = sv.range + ((isDragonsBreath && isMastery) ? 2.5f : 0.0f);
            const int target = selectFortressTarget(padId, muzzle, effRange, pad.priority, true);
            if (target < 0) break;
            const Vec3 tPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
            aimPadToward(pad, muzzle, tPos, degToRad(340.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / effRof;
            const Vec3 shotDir = safeDir(tPos - muzzle);
            const Vec3 coneDir = safeDir(horizontal(tPos - muzzle), {std::sin(pad.yaw), 0.0f, std::cos(pad.yaw)});
            const float coneDeg = isMastery ? (isDragonsBreath ? 34.0f : (isConcussion ? 30.0f : 24.0f)) : 24.0f;
            const float cosHalf = std::cos(degToRad(coneDeg));

            for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                SoldierState& e = s_.soldiers[si];
                if (!e.alive || e.dummy || soldiers_[si].free) continue;
                const Vec3 c = enemyTargetCenter(e);
                const float d = length(c - muzzle);
                if (d > effRange) continue;
                const Vec3 flat = horizontal(c - muzzle);
                const float fl = length(flat);
                if (static_cast<int>(si) != target && fl > 0.6f && dot(flat * (1.0f / fl), coneDir) < cosHalf) {
                    continue;
                }
                if (!lineOfSightClear(muzzle, c)) continue;

                const float falloff = std::clamp(1.0f - 0.45f * (d / std::max(effRange, 1.0f)), 0.50f, 1.0f);
                const Vec3 toEnemyDir = d > 0.05f ? normalized(c - muzzle) : shotDir;
                fortressDamageEnemy(padId, pad.kind, ownerSlot, si, effDmg * falloff,
                                    static_cast<int>(BodyPartKind::Chest), c,
                                    toEnemyDir * (BULLET_IMPULSE * SHOTGUN_THROW), HitKind::Bullet, false, false,
                                    false);

                if (!s_.soldiers[si].alive) continue;
                if (isDragonsBreath) {
                    soldiers_[si].burnRem = std::max(soldiers_[si].burnRem, isMastery ? 6.0f : 4.0f);
                    soldiers_[si].burnDamage =
                        std::max(soldiers_[si].burnDamage, std::max(sv.branchASpecial, 40.0f) * (isMastery ? 1.45f : 1.0f));
                    soldiers_[si].burnSource = {KillSource::Fortress, static_cast<int>(pad.kind)};
                    soldiers_[si].burnPlayer = ownerSlot;
                    s_.soldiers[si].burning = soldiers_[si].burnRem;
                } else if (isConcussion) {
                    const float bossScale = isBossEnemy(e.type) ? 0.40f : 1.0f;
                    soldiers_[si].staggerTimer = std::max(soldiers_[si].staggerTimer, (isMastery ? 2.4f : 1.5f) * bossScale);
                    e.staggered = true;
                    if (e.type == EnemyType::Shieldbearer) e.shieldOpen = 1.0f;
                    if (e.type != EnemyType::CommanderVex) {
                        const Vec3 pushDir = fl > 0.05f ? (flat * (1.0f / fl)) : coneDir;
                        const float pushScale = isMastery ? 1.55f : 1.0f;
                        const float wantPush = std::clamp(sv.branchBSpecial * 0.35f * pushScale, 1.0f, 4.5f) * bossScale;
                        const RayHit wall = physics_.raycast(e.figure.pos + Vec3{0.0f, 0.8f, 0.0f}, pushDir,
                                                             wantPush + 0.45f);
                        const float safeDist = wall.hit ? std::max(wall.distance - 0.45f, 0.0f) : wantPush;
                        if (safeDist > 0.10f) {
                            Vec3 pushed = e.figure.pos + pushDir * safeDist;
                            if (navForSoldier(si).ready()) {
                                if (const auto snapped = navForSoldier(si).nearestPoint(pushed, 1.8f, false)) {
                                    if (std::fabs(snapped->y - e.figure.pos.y) <= 1.2f) pushed = *snapped;
                                }
                                if (soldiers_[si].agent >= 0) {
                                    navForSoldier(si).teleportAgent(soldiers_[si].agent, pushed);
                                }
                            }
                            e.figure.pos = pushed;
                        }
                    }
                }
            }
            // Multi-pellet visual tracers (3 fan lines).
            const Vec3 side = safeSide(shotDir);
            pushTracerCapped(s_, muzzle, tPos);
            pushTracerCapped(s_, muzzle, tPos + side * 0.9f);
            pushTracerCapped(s_, muzzle, tPos - side * 0.9f);
            emitFortressTurretFire(padId, muzzle, shotDir, tPos, 1.0f);
            break;
        }

        // -------------------------------------------------------------------
        // 10. SIEGE HOWITZER (Heavy: Lv.5-A 5 -> Lv.6 8 Cluster Bombs, Lv.5-B -> Lv.6 Mega Thermobaric Crater)
        // -------------------------------------------------------------------
        case StructureKind::SiegeHowitzer: {
            if (effRof <= 0.0f) break;
            const int target = selectFortressTarget(padId, muzzle, sv.range, pad.priority, false);
            if (target < 0) break;
            const Vec3 landPos = s_.soldiers[static_cast<std::size_t>(target)].figure.pos;
            aimPadToward(pad, muzzle, landPos + Vec3{0.0f, 4.0f, 0.0f}, degToRad(180.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / effRof;
            if (fortressProjectiles_.size() < MAX_FORTRESS_PROJECTILES) {
                const bool isCluster = (isSpecialized && pad.branch == Tier3Branch::PathA);
                const bool isThermo = (isSpecialized && pad.branch == Tier3Branch::PathB);
                FortressProjectile shell;
                shell.kind = isThermo ? FortressProjectile::Kind::ThermobaricShell
                                      : FortressProjectile::Kind::HowitzerShell;
                shell.pos = muzzle;
                shell.targetPos = landPos;
                shell.targetEnemy = target;
                const float flatDist = std::max(horizontalDistance(muzzle, landPos), 2.0f);
                const float flightTime = std::clamp(flatDist / 38.0f, 0.45f, 1.6f);
                const float grav = 22.0f;
                shell.vel = Vec3{(landPos.x - muzzle.x) / flightTime,
                                 (landPos.y - muzzle.y + 0.5f * grav * flightTime * flightTime) / flightTime,
                                 (landPos.z - muzzle.z) / flightTime};
                shell.damage = effDmg;
                shell.splashRadius = isThermo ? (std::max(sv.branchBSpecial, 10.0f) + (isMastery ? 3.0f : 0.0f))
                                              : std::max(sv.splashRadius, 7.5f);
                shell.special = isCluster ? (isMastery ? std::max(sv.branchASpecial + 3.0f, 8.0f) : sv.branchASpecial)
                                          : (isThermo && isMastery ? 1.0f : 0.0f);
                shell.maxAge = flightTime + 1.0f;
                shell.padId = static_cast<std::uint8_t>(padId);
                shell.sourceKind = pad.kind;
                shell.branch = pad.branch;
                shell.owner = static_cast<std::int8_t>(ownerSlot);
                fortressProjectiles_.push_back(shell);
            }
            emitFortressTurretFire(padId, muzzle, normalized(landPos - muzzle), landPos, 1.3f);
            break;
        }

        // -------------------------------------------------------------------
        // 11. HEAVY RAILGUN (Heavy: Lv.5-A Hyper Piercer -> Lv.6 10-line VEX Melt, Lv.5-B Twin Gauss -> Lv.6 Plasma Splash)
        // -------------------------------------------------------------------
        case StructureKind::HeavyRailgun: {
            if (effRof <= 0.0f) break;
            const bool isHyper = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isTwinGauss = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const int target = selectFortressTarget(padId, muzzle, sv.range, pad.priority, !isHyper);
            if (target < 0) break;
            const Vec3 tPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
            aimPadToward(pad, muzzle, tPos, degToRad(220.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / (effRof * ((isTwinGauss && isMastery) ? 1.25f : 1.0f));
            const Vec3 dir = safeDir(tPos - muzzle);
            const Vec3 side = safeSide(dir);
            const Vec3 railMuzzle =
                isTwinGauss ? (muzzle + side * ((pi.burstParity++ & 1) == 0 ? 0.35f : -0.35f)) : muzzle;

            const int hyperBase = std::clamp(static_cast<int>(std::lround(sv.branchASpecial)), 4, 10);
            const int maxPierce = isHyper ? (isMastery ? std::max(hyperBase + 4, 10) : hyperBase)
                                          : (isTwinGauss ? (isMastery ? 4 : 3) : 2);
            struct RailHit {
                std::size_t idx;
                float along;
                Vec3 pos;
            };
            std::vector<RailHit> hits;
            for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                const SoldierState& e = s_.soldiers[si];
                if (!e.alive || e.dummy || soldiers_[si].free) continue;
                const Vec3 c = enemyTargetCenter(e);
                const float along = dot(c - railMuzzle, dir);
                if (along < 0.0f || along > sv.range) continue;
                const float perp = length(c - (railMuzzle + dir * along));
                const float hitRad =
                    (e.type == EnemyType::CommanderVex) ? 2.6f : (isHyper ? (isMastery ? 1.85f : 1.35f) : 1.05f);
                if (perp <= hitRad || static_cast<int>(si) == target) {
                    hits.push_back({si, along, c});
                }
            }
            std::sort(hits.begin(), hits.end(), [](const RailHit& a, const RailHit& b) {
                if (std::fabs(a.along - b.along) > 1.0e-4f) return a.along < b.along;
                return a.idx < b.idx;
            });

            Vec3 beamEnd = tPos;
            const int nHits = std::min<int>(static_cast<int>(hits.size()), maxPierce);
            for (int h = 0; h < nHits; ++h) {
                const RailHit& rh = hits[static_cast<std::size_t>(h)];
                beamEnd = rh.pos;
                float dmg = effDmg;
                if (isHyper && (isBossEnemy(s_.soldiers[rh.idx].type))) {
                    dmg *= isMastery ? 1.65f : 1.35f; // Melts Commander VEX & bosses!
                }
                if (isHeavyArmored(s_.soldiers[rh.idx].type) && s_.soldiers[rh.idx].helmet) {
                    knockHelmetOff(rh.idx, enemyTargetHead(s_.soldiers[rh.idx]), dir);
                }
                fortressDamageEnemy(padId, pad.kind, ownerSlot, rh.idx, dmg, static_cast<int>(BodyPartKind::Chest),
                                    rh.pos, dir * (BULLET_IMPULSE * 2.2f), HitKind::Bullet, true, true, false);
            }
            if (isTwinGauss && isMastery) {
                // Lv.6 Mastery Twin Gauss: plasma splash burst on impact!
                detonateFortressExplosion(padId, pad.kind, pad.branch, ownerSlot, tPos, 3.2f, effDmg * 0.45f, true,
                                          false, 0.0f, 0.0f, 0.0f, 0);
            }
            pushTracerCapped(s_, railMuzzle, beamEnd);
            emitFortressTurretFire(padId, railMuzzle, dir, beamEnd, 1.3f);
            break;
        }

        // -------------------------------------------------------------------
        // 12. CIWS PHALANX (Heavy: Lv.5-A Vulcan Storm -> Lv.6 Hyper-ROF AP, Lv.5-B Flak Airburst -> Lv.6 Wide Dome)
        // -------------------------------------------------------------------
        case StructureKind::CiwsPhalanx: {
            if (effRof <= 0.0f) break;
            const bool isVulcan = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isAirburst = (isSpecialized && pad.branch == Tier3Branch::PathB);
            const int target = selectFortressTarget(padId, muzzle, sv.range, pad.priority, true, isAirburst);
            if (target < 0) break;
            const Vec3 tPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(target)]);
            aimPadToward(pad, muzzle, tPos, degToRad(380.0f), DT);

            const float vulcanTargetRof = isMastery ? std::max(sv.branchASpecial + 15.0f, 55.0f) : sv.branchASpecial;
            const float actualRof = isVulcan ? std::max(effRof, vulcanTargetRof * overchargeRof * ampMult) : effRof;
            const float interval = 1.0f / std::max(actualRof, 1.0f);
            int shots = 0;
            const int maxShotsPerTick = isVulcan ? (isMastery ? 6 : 4) : 3;
            while (pi.fireTimer <= 0.0f && shots < maxShotsPerTick) {
                if (!s_.soldiers[static_cast<std::size_t>(target)].alive) break;
                pi.fireTimer += interval;
                ++shots;
                const Vec3 dir = normalized(tPos - muzzle);
                if (isAirburst) {
                    // Airburst detonates slightly above cover, hitting enemies behind cover!
                    const Vec3 burstPos = s_.soldiers[static_cast<std::size_t>(target)].figure.pos + Vec3{0.0f, 1.9f, 0.0f};
                    const float burstR = std::max(sv.branchBSpecial, 4.0f) + (isMastery ? 2.2f : 0.0f);
                    const float minEdgeFrac = isMastery ? 0.65f : 0.45f;
                    for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                        const SoldierState& e = s_.soldiers[si];
                        if (!e.alive || e.dummy || soldiers_[si].free) continue;
                        const Vec3 c = enemyTargetCenter(e);
                        const float d = length(c - burstPos);
                        if (d > burstR) continue;
                        const float frac = minEdgeFrac + (1.0f - minEdgeFrac) * (1.0f - d / burstR);
                        fortressDamageEnemy(padId, pad.kind, ownerSlot, si, effDmg * frac,
                                            static_cast<int>(BodyPartKind::Chest), c, dir * (BULLET_IMPULSE * 0.6f),
                                            HitKind::Explosion, false, false, false);
                    }
                    if (shots == 1) {
                        s_.explosions.push_back({burstPos, burstR * 0.45f, 0.0f});
                    }
                } else {
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(target), effDmg,
                                        static_cast<int>(BodyPartKind::Chest), tPos, dir * (BULLET_IMPULSE * 0.55f),
                                        HitKind::Bullet, isVulcan && isMastery, false, false);
                }
                if (shots == 1) {
                    pushTracerCapped(s_, muzzle, tPos);
                    emitFortressTurretFire(padId, muzzle, dir, tPos, 1.15f);
                }
            }
            break;
        }

        // -------------------------------------------------------------------
        // 13. MLRS LAUNCHER (Heavy: Lv.5-A 8 -> Lv.6 12 Swarm Salvo, Lv.5-B -> Lv.6 Twin Bunker-Buster)
        // -------------------------------------------------------------------
        case StructureKind::MlrsLauncher: {
            if (effRof <= 0.0f) break;
            const int primary = selectFortressTarget(padId, muzzle, sv.range, pad.priority, false);
            if (primary < 0) break;
            const Vec3 primaryPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(primary)]);
            aimPadToward(pad, muzzle, primaryPos + Vec3{0.0f, 3.0f, 0.0f}, degToRad(200.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / effRof;
            const bool isSwarm = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isBunkerBuster = (isSpecialized && pad.branch == Tier3Branch::PathB);

            if (isBunkerBuster) {
                const int misCount = isMastery ? 2 : 1;
                const Vec3 side = safeSide(safeDir(primaryPos - muzzle));
                for (int m = 0; m < misCount; ++m) {
                    if (fortressProjectiles_.size() >= MAX_FORTRESS_PROJECTILES) break;
                    FortressProjectile mis;
                    mis.kind = FortressProjectile::Kind::BunkerBusterMissile;
                    const float lat = misCount == 2 ? (m == 0 ? -0.65f : 0.65f) : 0.0f;
                    mis.pos = muzzle + side * lat + Vec3{0.0f, 0.6f + 0.35f * static_cast<float>(m), 0.0f};
                    mis.vel = normalized(primaryPos - mis.pos + Vec3{0.0f, 10.0f + 2.5f * static_cast<float>(m), 0.0f}) *
                              (34.0f - 3.0f * static_cast<float>(m));
                    mis.targetPos = primaryPos;
                    mis.targetEnemy = primary;
                    mis.damage = effDmg * (isMastery ? 1.15f : 1.0f);
                    mis.splashRadius = std::max(sv.branchBSpecial, 9.0f) + (isMastery ? 2.5f : 0.0f);
                    mis.maxAge = 5.0f;
                    mis.padId = static_cast<std::uint8_t>(padId);
                    mis.sourceKind = pad.kind;
                    mis.branch = pad.branch;
                    mis.owner = static_cast<std::int8_t>(ownerSlot);
                    fortressProjectiles_.push_back(mis);
                }
            } else {
                // Collect up to salvoCount targets in range (Lv.5 Swarm: 8; Lv.6 Mastery Swarm: 12!).
                const int swarmBase = std::clamp(static_cast<int>(std::lround(sv.branchASpecial)), 4, 10);
                const int salvoCount = isSwarm ? (isMastery ? std::max(swarmBase + 4, 12) : swarmBase)
                                               : (pad.tier >= 2 ? 4 : 3);
                std::vector<int> targets;
                targets.push_back(primary);
                for (std::size_t si = 0; si < s_.soldiers.size() && static_cast<int>(targets.size()) < salvoCount; ++si) {
                    if (static_cast<int>(si) == primary) continue;
                    const SoldierState& e = s_.soldiers[si];
                    if (!e.alive || e.dummy || soldiers_[si].free) continue;
                    if (length(enemyTargetCenter(e) - muzzle) <= sv.range) {
                        targets.push_back(static_cast<int>(si));
                    }
                }
                const float perRocketDmg = isSwarm ? (effDmg * 0.45f) : (effDmg * 0.55f);
                const float perRocketRad = isSwarm ? (isMastery ? 5.5f : 4.5f) : std::max(sv.splashRadius, 5.5f);
                for (int r = 0; r < salvoCount; ++r) {
                    if (fortressProjectiles_.size() >= MAX_FORTRESS_PROJECTILES) break;
                    const int tgtIdx = targets[static_cast<std::size_t>(r) % targets.size()];
                    const Vec3 tgtPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(tgtIdx)]);
                    const float fanAng = (static_cast<float>(r) - 0.5f * static_cast<float>(salvoCount - 1)) * 0.14f;
                    const Vec3 baseDir = safeDir(tgtPos - muzzle + Vec3{0.0f, 8.0f, 0.0f});
                    const Vec3 side = safeSide(baseDir);
                    FortressProjectile rkt;
                    rkt.kind = isSwarm ? FortressProjectile::Kind::SwarmMicroRocket
                                       : FortressProjectile::Kind::MlrsRocket;
                    rkt.pos = muzzle + side * (fanAng * 2.0f) + Vec3{0.0f, 0.4f, 0.0f};
                    rkt.vel = normalized(baseDir + side * fanAng) * 42.0f;
                    rkt.targetPos = tgtPos;
                    rkt.targetEnemy = tgtIdx;
                    rkt.damage = perRocketDmg;
                    rkt.splashRadius = perRocketRad;
                    rkt.maxAge = 4.5f;
                    rkt.padId = static_cast<std::uint8_t>(padId);
                    rkt.sourceKind = pad.kind;
                    rkt.branch = pad.branch;
                    rkt.owner = static_cast<std::int8_t>(ownerSlot);
                    fortressProjectiles_.push_back(rkt);
                }
            }
            emitFortressTurretFire(padId, muzzle, normalized(primaryPos - muzzle), primaryPos, 1.25f);
            break;
        }

        // -------------------------------------------------------------------
        // 14. HELIOS LASER (Heavy: Lv.5-A Focus Melt -> Lv.6 Hyper Melt, Lv.5-B 3-Beam -> Lv.6 5-Beam Prism)
        // -------------------------------------------------------------------
        case StructureKind::HeliosLaser: {
            if (effRof <= 0.0f) break;
            const bool isFocusMelt = (isSpecialized && pad.branch == Tier3Branch::PathA);
            const bool isPrismSplit = (isSpecialized && pad.branch == Tier3Branch::PathB);

            // Preserve existing locked target for Focus Meltdown while alive & in range & LOS!
            int primary = -1;
            if (isFocusMelt && pi.lockedTarget >= 0 &&
                static_cast<std::size_t>(pi.lockedTarget) < s_.soldiers.size()) {
                const SoldierState& prevE = s_.soldiers[static_cast<std::size_t>(pi.lockedTarget)];
                if (prevE.alive && !prevE.dummy && !soldiers_[static_cast<std::size_t>(pi.lockedTarget)].free) {
                    const Vec3 prevPos = enemyTargetCenter(prevE);
                    if (length(prevPos - muzzle) <= sv.range && lineOfSightClear(muzzle, prevPos)) {
                        primary = pi.lockedTarget;
                    }
                }
            }
            if (primary < 0) {
                primary = selectFortressTarget(padId, muzzle, sv.range, pad.priority, true);
            }
            if (primary < 0) {
                pi.lockedTarget = -1;
                pi.focusTime = 0.0f;
                break;
            }

            if (primary == pi.lockedTarget) {
                pi.focusTime = std::min(pi.focusTime + DT, 8.0f);
            } else {
                pi.lockedTarget = primary;
                pi.focusTime = 0.0f;
            }

            const Vec3 primaryPos = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(primary)]);
            aimPadToward(pad, muzzle, primaryPos, degToRad(360.0f), DT);
            if (pi.fireTimer > 0.0f) break;

            pi.fireTimer = 1.0f / effRof;
            // effDmg is canonical DPS for Helios; divide by base 10 Hz tick cadence to get per-beam-tick damage.
            const float baseTickDmg = effDmg / 10.0f;

            if (isPrismSplit) {
                const int prismBase = std::clamp(static_cast<int>(std::lround(sv.branchBSpecial)), 2, 4);
                const int maxBeams = isMastery ? std::max(prismBase + 2, 5) : prismBase;
                std::vector<int> beamTargets;
                beamTargets.push_back(primary);
                for (std::size_t si = 0;
                     si < s_.soldiers.size() && static_cast<int>(beamTargets.size()) < maxBeams; ++si) {
                    if (static_cast<int>(si) == primary) continue;
                    const SoldierState& e = s_.soldiers[si];
                    if (!e.alive || e.dummy || soldiers_[si].free) continue;
                    const Vec3 c = enemyTargetCenter(e);
                    if (length(c - muzzle) <= sv.range && lineOfSightClear(muzzle, c)) {
                        beamTargets.push_back(static_cast<int>(si));
                    }
                }
                for (int bt : beamTargets) {
                    const Vec3 bp = enemyTargetCenter(s_.soldiers[static_cast<std::size_t>(bt)]);
                    fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(bt), baseTickDmg,
                                        static_cast<int>(BodyPartKind::Chest), bp, {}, HitKind::Bullet, isMastery,
                                        false, false);
                    if (isMastery && s_.soldiers[static_cast<std::size_t>(bt)].alive) {
                        soldiers_[static_cast<std::size_t>(bt)].burnRem =
                            std::max(soldiers_[static_cast<std::size_t>(bt)].burnRem, 2.0f);
                        soldiers_[static_cast<std::size_t>(bt)].burnDamage =
                            std::max(soldiers_[static_cast<std::size_t>(bt)].burnDamage, effDmg * 0.25f);
                        soldiers_[static_cast<std::size_t>(bt)].burnSource = {KillSource::Fortress,
                                                                              static_cast<int>(pad.kind)};
                        soldiers_[static_cast<std::size_t>(bt)].burnPlayer = ownerSlot;
                        s_.soldiers[static_cast<std::size_t>(bt)].burning =
                            soldiers_[static_cast<std::size_t>(bt)].burnRem;
                    }
                    pushTracerCapped(s_, muzzle, bp);
                }
                emitFortressTurretFire(padId, muzzle, normalized(primaryPos - muzzle), primaryPos, 1.15f);
            } else {
                float ramp = 1.0f;
                bool armorMelt = false;
                if (isFocusMelt) {
                    const float maxMult = isMastery ? std::max(sv.branchASpecial * 2.5f, 7.5f)
                                                    : std::max(sv.branchASpecial * 1.5f, 4.5f);
                    const float expRate = isMastery ? 0.78f : 0.55f;
                    ramp = std::min(1.0f + 0.55f * (std::exp(expRate * pi.focusTime) - 1.0f), maxMult);
                    armorMelt = (pi.focusTime >= (isMastery ? 0.4f : 1.0f));
                }
                fortressDamageEnemy(padId, pad.kind, ownerSlot, static_cast<std::size_t>(primary), baseTickDmg * ramp,
                                    static_cast<int>(BodyPartKind::Chest), primaryPos, {}, HitKind::Bullet, armorMelt,
                                    armorMelt, false);
                if (s_.soldiers[static_cast<std::size_t>(primary)].alive) {
                    s_.soldiers[static_cast<std::size_t>(primary)].burning =
                        std::max(s_.soldiers[static_cast<std::size_t>(primary)].burning, 0.3f);
                }
                pushTracerCapped(s_, muzzle, primaryPos);
                emitFortressTurretFire(padId, muzzle, normalized(primaryPos - muzzle), primaryPos,
                                       isFocusMelt ? std::clamp(0.9f + 0.25f * ramp, 1.0f, 2.0f) : 1.1f);
            }
            break;
        }

        case StructureKind::None:
            break;
        }
    }
}

} // namespace milly
