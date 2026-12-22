// Milly v4.0 "Operation Fortress": canonical data structures, enums & helpers
// shared across simulation, networking (Protocol v27), and rendering.
#pragma once

#include "core/math.h"
#include "core/values_types.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace milly {

inline constexpr int FORTRESS_SECTOR_COUNT = 4;
inline constexpr int FORTRESS_MAIN_BASE_ID = FORTRESS_SECTOR_COUNT; // 4 = Central Yard Main Base (0..3 = Sector Outposts)
inline constexpr int FORTRESS_BASE_COUNT = FORTRESS_SECTOR_COUNT + 1;
inline constexpr int FORTRESS_PAD_COUNT = 23;
inline constexpr int FORTRESS_OVERCLOCK_MAX = 3;
inline constexpr int FORTRESS_K9_PACK_MAX = 4;
inline constexpr std::uint8_t FORTRESS_BRANCH_TIER = 5;
inline constexpr std::uint8_t FORTRESS_MASTERY_TIER = 6;
inline constexpr std::uint8_t FORTRESS_MAX_TIER = 6;

enum class PadType : std::uint8_t {
    Choke = 0,
    Defense = 1,
    Heavy = 2,
};

enum class StructureKind : std::uint8_t {
    None = 0,
    // Choke (1..3)
    SteelBarricade = 1,
    FloorTrap = 2,
    MineLaserBarrier = 3,
    // Defense (4..9)
    TwinAutocannon = 4,
    InfernoThrower = 5,
    TeslaCoil = 6,
    RepairSupportHub = 7,
    SniperTurret = 8,
    FlakShotgunTurret = 9,
    // Heavy Giant Cannons (10..14)
    SiegeHowitzer = 10,
    HeavyRailgun = 11,
    CiwsPhalanx = 12,
    MlrsLauncher = 13,
    HeliosLaser = 14,
};
inline constexpr int STRUCTURE_KIND_COUNT = 14;

enum class Tier3Branch : std::uint8_t {
    None = 0,
    PathA = 1,
    PathB = 2,
};

enum class TargetPriority : std::uint8_t {
    Nearest = 0,
    Strongest = 1,
    Fastest = 2,
    Densest = 3,
};

// Discrete Operation Fortress commands carried conditionally inside Input (3 wire bytes when active).
enum class FortressCmd : std::uint8_t {
    None = 0,
    ReadyBreak = 1,            // toggle break-ready state (arg0/arg1 unused)
    BuyLoadoutDrop = 2,        // buy Warzone Loadout Drop crate ($1500)
    BuyOverclock = 3,          // arg0 = weapon slot (0..2)
    BuyK9Pack = 4,             // upgrade permanent K9 pack (Lv.0->1->2->3->4)
    BuyKillstreak = 5,         // arg0 = KillstreakKind (Uav/MortarStrike/A10Strafe/Napalm/JuggernautSuit)
    BuyBaseSupport = 6,        // arg0 = FortressBaseSupport (0=EmergencyRepair, 1=OverchargeNextWave)
    UseLoadoutDropPreset = 7,  // arg0 = preset index (0..4) for offline/replay Loadout Drop
    ContributeSector = 8,      // arg0 = sector index (0..3): spend 1 Sector Unlock Token to open chosen sector
    PadBuild = 9,              // arg0 = padId (0..22), arg1 = StructureKind (1..14)
    PadUpgrade = 10,           // arg0 = padId (0..22), arg1 = Tier3Branch (0 for Lv.1->4, 1=PathA / 2=PathB for Lv.4->5, preserved for Lv.5->6 Mastery)
    PadRepair = 11,            // arg0 = padId (0..22)
    PadSell = 12,              // arg0 = padId (0..22)
    PadSetPriority = 13,       // arg0 = padId (0..22), arg1 = TargetPriority (0..3)
    SandboxGrant = 14,         // arg0 = FortressSandboxAction (0=+$5000, 1=UnlockAllSectors, 2=RepairAllPads)
    VictoryClaim = 15,         // after Wave 20 VEX defeat: claim victory and end the run
    VictoryEndless = 16,       // after Wave 20 VEX defeat: continue into Endless Mode (Wave 21+)
};

enum class FortressBaseSupport : std::uint8_t {
    EmergencyRepair = 0,
    OverchargeNextWave = 1,
};

enum class FortressSandboxAction : std::uint8_t {
    AddCash5000 = 0,
    UnlockAllSectors = 1,
    RepairAllPads = 2,
};

// Siege AI target category (used by M4 Basalt Siege AI on Game::SoldierInternal).
enum class EnemyTargetKind : std::uint8_t {
    Player = 0,
    Structure = 1,
};

// Bit flags in FortressPadState::fxBits (4 bits on wire).
inline constexpr std::uint8_t PAD_FX_FIRE = 1u << 0;
inline constexpr std::uint8_t PAD_FX_HIT_FLASH = 1u << 1;
inline constexpr std::uint8_t PAD_FX_EMP = 1u << 2;
inline constexpr std::uint8_t PAD_FX_OVERCHARGE = 1u << 3;

// EventKind::FortressShop Event::value subtypes.
inline constexpr int FORTRESS_SHOP_EV_LOADOUT_DROP_CALL = 0;
inline constexpr int FORTRESS_SHOP_EV_OVERCLOCK = 1;
inline constexpr int FORTRESS_SHOP_EV_K9_PACK = 2;
inline constexpr int FORTRESS_SHOP_EV_INSTANT_KS = 3;
inline constexpr int FORTRESS_SHOP_EV_EMERGENCY_REPAIR = 4;
inline constexpr int FORTRESS_SHOP_EV_OVERCHARGE_WAVE = 5;
inline constexpr int FORTRESS_SHOP_EV_BREAK_READY = 6;
inline constexpr int FORTRESS_SHOP_EV_LOADOUT_APPLIED = 7;

// EventKind::FortressSector Event::value subtypes (baseId in bits 0..3: 0..3 = Outpost, 4 = Main Base; action in bits 4..7).
inline constexpr int FORTRESS_SEC_EV_UNLOCKED = 16;       // sector gate opened & Outpost activated
inline constexpr int FORTRESS_SEC_EV_BASE_ATTACK = 32;    // Main Base or Outpost under attack (took damage)
inline constexpr int FORTRESS_SEC_EV_BASE_DESTROYED = 48; // Outpost overrun (0..3) OR Main Base destroyed (4 -> Mission Failed)
inline constexpr int FORTRESS_SEC_EV_FLAWLESS_BONUS = 64; // Base took 0 damage this wave -> Flawless Bonus
inline constexpr int FORTRESS_SEC_EV_TOKEN_GRANTED = 80;  // Milestone reached -> +1 player-choice Sector Unlock Token
inline constexpr int FORTRESS_SEC_EV_VICTORY = 96;        // Wave 20 Commander VEX defeated -> Fortress Victory!

// EventKind::FortressPad action codes packed in bits 5..7 of Event::value.
inline constexpr int FORTRESS_PAD_EV_BUILD = 0;
inline constexpr int FORTRESS_PAD_EV_UPGRADE = 1;
inline constexpr int FORTRESS_PAD_EV_REPAIR = 2;
inline constexpr int FORTRESS_PAD_EV_SELL = 3;
inline constexpr int FORTRESS_PAD_EV_COLLAPSE = 4;
inline constexpr int FORTRESS_PAD_EV_EMP = 5;
inline constexpr int FORTRESS_PAD_EV_UNDER_ATTACK = 6;

struct FortressPlayerState {
    int cash = 0;
    std::array<std::uint8_t, MAX_WEAPON_SLOTS> overclock{}; // Lv.0..3 per weapon slot (persists across Loadout Drop)
    std::uint8_t k9PackLevel = 0;                           // 0..4 permanent K9 pack
    bool loadoutDropPending = false;                        // true after [E] on LoadoutDrop crate until preset chosen
    bool breakReady = false;                                // toggled ready during tactical wave break

    bool operator==(const FortressPlayerState&) const = default;
};

struct FortressPadState {
    std::uint8_t padId = 0;
    StructureKind kind = StructureKind::None;
    std::uint8_t tier = 0; // 0 = empty, 1..6 (5 = Path A/B specialization, 6 = Path Mastery)
    Tier3Branch branch = Tier3Branch::None;
    TargetPriority priority = TargetPriority::Nearest;
    std::int8_t owner = -1;
    float hp = 0.0f;
    float hpMax = 0.0f;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float rebuildCooldown = 0.0f; // 3.0 s after collapse
    std::uint16_t kills = 0;
    std::uint8_t fxBits = 0; // bit0=fire, bit1=hitFlash, bit2=emp, bit3=overcharge

    bool active() const { return kind != StructureKind::None && tier > 0; }
    bool operator==(const FortressPadState&) const = default;
};

struct FortressWorldState {
    bool fortificationOnline = false;
    bool overchargeActive = false;
    bool overchargeNextWave = false;
    std::uint8_t sectorUnlockedMask = 0;       // bit 0..3: outer sector opened
    std::uint8_t sectorLostMask = 0;           // bit 0..3: outer outpost fell (sector & pads lost, round continues)
    std::uint8_t sectorUnlockTokens = 0;       // 0..4 unspent player-choice sector unlock tokens
    std::uint8_t sectorTokenMilestoneMask = 0; // bit 0..3: milestone wave already granted its unlock token
    std::array<std::uint16_t, FORTRESS_SECTOR_COUNT> sectorPaid{};
    float mainBaseHp = 0.0f;                   // Central Yard Main Command Base HP (0 -> Mission Failed)
    float mainBaseHpMax = 0.0f;
    bool mainBaseDamagedWave = false;
    bool mainBaseHitFlash = false;
    std::array<float, FORTRESS_SECTOR_COUNT> baseHp{};
    std::array<float, FORTRESS_SECTOR_COUNT> baseHpMax{};
    std::uint8_t baseDamagedWaveMask = 0; // bit i = sector i outpost took >0 damage this wave
    std::uint8_t baseHitFlashMask = 0;    // bit i = sector i outpost hit recently (~1.5 s)
    bool baseDestroyed = false;           // true ONLY when Central Main Base reaches 0 HP -> Mission Failed
    std::int8_t destroyedBaseSector = -1; // FORTRESS_MAIN_BASE_ID (4) when Main Base destroyed
    // Announced Attack Routes & Wave Forecast (bits 0..3 = N, E, S, W)
    std::uint8_t activeRouteMask = 0;      // active spawn routes for current Combat wave
    std::uint8_t nextWaveRouteMask = 0;    // announced spawn routes for upcoming wave (Prep / Break)
    std::uint16_t nextWaveEnemyCount = 0;  // planned total enemies for upcoming wave
    std::uint8_t nextWaveBomberCount = 0;  // planned Bombers for upcoming wave
    std::uint8_t nextWaveBossCount = 0;    // planned mini-bosses (Juggernaut/Pyro/Phantom/Technician)
    bool nextWaveVex = false;              // upcoming wave is Commander VEX Finale
    // Wave 20 Victory & Optional Endless Mode
    bool victoryReached = false;           // Wave 20 VEX defeated
    bool victoryChoiceActive = false;      // waiting for Claim Victory vs Continue Endless choice
    bool endlessMode = false;              // player chose Wave 21+ Endless Mode
    std::uint16_t victoryVoteClaimMask = 0;
    std::uint16_t victoryVoteEndlessMask = 0;
    std::uint16_t breakReadyMask = 0;
    std::array<FortressPadState, FORTRESS_PAD_COUNT> pads{};

    bool empty() const {
        if (fortificationOnline || overchargeActive || overchargeNextWave ||
            sectorUnlockedMask != 0 || sectorLostMask != 0 || sectorUnlockTokens != 0 ||
            mainBaseHp > 0.0f || mainBaseHpMax > 0.0f || mainBaseDamagedWave || mainBaseHitFlash ||
            baseDamagedWaveMask != 0 || baseHitFlashMask != 0 || baseDestroyed ||
            activeRouteMask != 0 || nextWaveRouteMask != 0 || nextWaveEnemyCount != 0 ||
            nextWaveBomberCount != 0 || nextWaveBossCount != 0 || nextWaveVex ||
            victoryReached || victoryChoiceActive || endlessMode ||
            victoryVoteClaimMask != 0 || victoryVoteEndlessMask != 0 || breakReadyMask != 0) {
            return false;
        }
        for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
            if (sectorPaid[static_cast<std::size_t>(i)] != 0 || baseHp[static_cast<std::size_t>(i)] > 0.0f) {
                return false;
            }
        }
        for (const FortressPadState& pad : pads) {
            if (pad.kind != StructureKind::None || pad.tier != 0 || pad.rebuildCooldown > 0.0f) {
                return false;
            }
        }
        return true;
    }

    bool operator==(const FortressWorldState&) const = default;
};

inline bool hasFortressPlayer(const FortressPlayerState& fp) {
    return fp.cash != 0 || fp.overclock[0] != 0 || fp.overclock[1] != 0 || fp.overclock[2] != 0 ||
           fp.k9PackLevel != 0 || fp.loadoutDropPending || fp.breakReady;
}

inline PadType structurePadType(StructureKind kind) {
    const int k = static_cast<int>(kind);
    if (k >= 1 && k <= 3) return PadType::Choke;
    if (k >= 4 && k <= 9) return PadType::Defense;
    return PadType::Heavy;
}

inline PadType padTypeFor(StructureKind kind) { return structurePadType(kind); }

// Main Base Perimeter Wall (Central Yard starter Choke slot, enclosing the Main Command Base 360°):
// Costs 3x and has 2.5x durability compared to a single-lane Choke barricade, using the exact same
// Lv.1..6 & Path A/B upgrade tree.
inline constexpr float FORTRESS_MAIN_BASE_WALL_HALF_EXTENT = 3.15f;
inline constexpr int FORTRESS_MAIN_BASE_WALL_COST_MULT = 3;
inline constexpr float FORTRESS_MAIN_BASE_WALL_HP_MULT = 2.5f;

inline bool isMainBaseWallPadDef(std::int8_t sectorId, std::uint8_t padType) {
    return sectorId < 0 && padType == static_cast<std::uint8_t>(PadType::Choke);
}

// Projects onto the nearest outer face of the 360-degree Main Base Perimeter Wall from `fromPos`
// (or returns `padPos` itself for regular single-pad structures).
inline Vec3 fortressPadTargetPos(Vec3 padPos, std::int8_t sectorId, std::uint8_t padType, Vec3 fromPos) {
    if (!isMainBaseWallPadDef(sectorId, padType)) return padPos;
    const float r = FORTRESS_MAIN_BASE_WALL_HALF_EXTENT;
    const float dx = fromPos.x - padPos.x;
    const float dz = fromPos.z - padPos.z;
    if (std::max(std::fabs(dx), std::fabs(dz)) < 0.05f) return padPos + Vec3{0.0f, 0.0f, -r};
    if (std::fabs(dx) >= std::fabs(dz)) {
        return {padPos.x + (dx >= 0.0f ? r : -r), padPos.y, padPos.z + std::clamp(dz, -r, r)};
    }
    return {padPos.x + std::clamp(dx, -r, r), padPos.y, padPos.z + (dz >= 0.0f ? r : -r)};
}

inline TargetPriority defaultTargetPriority(StructureKind kind) {
    switch (kind) {
    case StructureKind::SniperTurret:
    case StructureKind::HeavyRailgun:
    case StructureKind::HeliosLaser:
        return TargetPriority::Strongest;
    case StructureKind::FloorTrap:
    case StructureKind::FlakShotgunTurret:
    case StructureKind::CiwsPhalanx:
        return TargetPriority::Fastest;
    case StructureKind::InfernoThrower:
    case StructureKind::TeslaCoil:
    case StructureKind::SiegeHowitzer:
    case StructureKind::MlrsLauncher:
        return TargetPriority::Densest;
    default:
        return TargetPriority::Nearest;
    }
}

inline TargetPriority defaultPriorityFor(StructureKind kind) { return defaultTargetPriority(kind); }

inline int packFortressPadEventValue(int padId, int action) {
    return (padId & 0x1F) | ((action & 0x07) << 5);
}

inline int packFortressTurretFireValue(int padId, StructureKind kind, Tier3Branch branch) {
    return (padId & 0x1F) | ((static_cast<int>(kind) & 0x0F) << 5) | ((static_cast<int>(branch) & 0x03) << 9);
}

inline const char* structureId(StructureKind kind) {
    switch (kind) {
    case StructureKind::SteelBarricade: return "steel_barricade";
    case StructureKind::FloorTrap: return "floor_trap";
    case StructureKind::MineLaserBarrier: return "mine_laser_barrier";
    case StructureKind::TwinAutocannon: return "twin_autocannon";
    case StructureKind::InfernoThrower: return "inferno_thrower";
    case StructureKind::TeslaCoil: return "tesla_coil";
    case StructureKind::RepairSupportHub: return "repair_support_hub";
    case StructureKind::SniperTurret: return "sniper_turret";
    case StructureKind::FlakShotgunTurret: return "flak_shotgun_turret";
    case StructureKind::SiegeHowitzer: return "siege_howitzer";
    case StructureKind::HeavyRailgun: return "heavy_railgun";
    case StructureKind::CiwsPhalanx: return "ciws_phalanx";
    case StructureKind::MlrsLauncher: return "mlrs_launcher";
    case StructureKind::HeliosLaser: return "helios_laser";
    default: return "";
    }
}

inline const char* structureIcon(StructureKind kind) {
    switch (kind) {
    case StructureKind::SteelBarricade: return "fortress_barricade";
    case StructureKind::FloorTrap: return "fortress_floor_trap";
    case StructureKind::MineLaserBarrier: return "fortress_mine_laser";
    case StructureKind::TwinAutocannon: return "fortress_autocannon";
    case StructureKind::InfernoThrower: return "fortress_inferno";
    case StructureKind::TeslaCoil: return "fortress_tesla";
    case StructureKind::RepairSupportHub: return "fortress_repair_hub";
    case StructureKind::SniperTurret: return "fortress_sniper";
    case StructureKind::FlakShotgunTurret: return "fortress_flak_shotgun";
    case StructureKind::SiegeHowitzer: return "fortress_howitzer";
    case StructureKind::HeavyRailgun: return "fortress_railgun";
    case StructureKind::CiwsPhalanx: return "fortress_ciws";
    case StructureKind::MlrsLauncher: return "fortress_mlrs";
    case StructureKind::HeliosLaser: return "fortress_helios";
    default: return "fortress_autocannon";
    }
}

inline const char* structureName(StructureKind kind) {
    switch (kind) {
    case StructureKind::SteelBarricade: return "Steel Barricade";
    case StructureKind::FloorTrap: return "Floor Trap";
    case StructureKind::MineLaserBarrier: return "Mine & Laser Barrier";
    case StructureKind::TwinAutocannon: return "Twin Autocannon";
    case StructureKind::InfernoThrower: return "Inferno Thrower";
    case StructureKind::TeslaCoil: return "Tesla Arc Tower";
    case StructureKind::RepairSupportHub: return "Repair & Support Hub";
    case StructureKind::SniperTurret: return "Sniper Turret";
    case StructureKind::FlakShotgunTurret: return "Flak Shotgun Turret";
    case StructureKind::SiegeHowitzer: return "Siege Howitzer";
    case StructureKind::HeavyRailgun: return "Heavy Railgun";
    case StructureKind::CiwsPhalanx: return "CIWS Phalanx";
    case StructureKind::MlrsLauncher: return "MLRS Rocket Launcher";
    case StructureKind::HeliosLaser: return "Helios Laser Tower";
    default: return "Empty";
    }
}

inline const char* tier3BranchName(StructureKind kind, Tier3Branch branch) {
    if (branch == Tier3Branch::None) return "";
    const bool a = (branch == Tier3Branch::PathA);
    switch (kind) {
    case StructureKind::SteelBarricade: return a ? "Mega Armor Wall" : "High-Voltage Shockwall";
    case StructureKind::FloorTrap: return a ? "Cryo Stasis Grid" : "Thermite Armor-Breaker";
    case StructureKind::MineLaserBarrier: return a ? "Plasma Cutter Grid" : "Auto-Claymore Dispenser";
    case StructureKind::TwinAutocannon: return a ? "Quad Shredder" : "AP Explosive Buster";
    case StructureKind::InfernoThrower: return a ? "Napalm Rain" : "Cryo Frost-Thrower";
    case StructureKind::TeslaCoil: return a ? "Storm Coil" : "EMP Disruptor";
    case StructureKind::RepairSupportHub: return a ? "Engineer Drone Hangar" : "Command Amplifier";
    case StructureKind::SniperTurret: return a ? "Headhunter" : "Anti-Materiel Cannon";
    case StructureKind::FlakShotgunTurret: return a ? "Dragon's Breath Volley" : "Concussion Blast Flak";
    case StructureKind::SiegeHowitzer: return a ? "Cluster Bomb Howitzer" : "Thermobaric Fire Crater";
    case StructureKind::HeavyRailgun: return a ? "Hyper Piercer" : "Twin Gauss Volley";
    case StructureKind::CiwsPhalanx: return a ? "Vulcan Storm" : "Flak Airburst";
    case StructureKind::MlrsLauncher: return a ? "8-Rocket Swarm Salvo" : "Bunker-Buster Missile";
    case StructureKind::HeliosLaser: return a ? "Focus Meltdown" : "Prism Split-Beam";
    default: return "";
    }
}

// Canonical Twin Autocannon barrel geometry shared 1:1 between simulation (tracers/sparks) and 3D renderer.
inline constexpr float FORTRESS_DEFENSE_BASE_Y = 0.105f;

inline float twinAutocannonPivotY(int tier) {
    return tier >= 3 ? 1.24f : (tier >= 2 ? 1.16f : 1.06f);
}

inline Mat4 twinAutocannonHeadMatrix(Vec3 padPos, int tier, float yaw, float pitch) {
    return translation(padPos + Vec3{0.0f, FORTRESS_DEFENSE_BASE_Y + twinAutocannonPivotY(tier), 0.0f}) *
           rotationY(yaw) * rotationX(-pitch);
}

inline Vec3 twinAutocannonMuzzleLocal(int tier, Tier3Branch branch, int barrelIdx) {
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && branch == Tier3Branch::PathB;
    if (pathA) {
        static constexpr float BX[4] = {-0.26f, 0.26f, -0.26f, 0.26f};
        static constexpr float BY[4] = {0.10f, 0.10f, -0.10f, -0.10f};
        const int idx = ((barrelIdx % 4) + 4) % 4;
        return {BX[idx], BY[idx], 1.44f};
    }
    if (pathB) {
        const float sx = ((barrelIdx & 1) == 0) ? -0.22f : 0.22f;
        return {sx, 0.02f, 1.67f};
    }
    const float sx = ((barrelIdx & 1) == 0) ? -0.18f : 0.18f;
    const float lz = tier >= 2 ? (0.46f + 1.04f + 0.08f) : (0.46f + 0.88f + 0.02f);
    return {sx, 0.02f, lz};
}

inline Vec3 twinAutocannonMuzzleWorld(Vec3 padPos, int tier, Tier3Branch branch, float yaw, float pitch, int barrelIdx) {
    return transformPoint(twinAutocannonHeadMatrix(padPos, tier, yaw, pitch),
                          twinAutocannonMuzzleLocal(tier, branch, barrelIdx));
}

} // namespace milly
