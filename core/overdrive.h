// Post-Wave-10 Overdrive & Chaos Update state, rules, and display helpers (Protocol v18).
// Kept self-contained like core/field_new.h and core/ks_*.h so Snapshot overhead stays zero outside Overdrive.
#pragma once

#include "core/math.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace milly {

enum class ChaosMutator : std::uint8_t {
    None = 0,
    ToxicFog = 1,
    WeaponRoulette = 2,
    ChainReaction = 3,
    OneShotFiesta = 4,
    Bloodlust = 5,
    ArtilleryPanic = 6,
};
inline constexpr int CHAOS_MUTATOR_COUNT = 6;

enum class MidWaveEvent : std::uint8_t {
    None = 0,
    OverchargeFever = 1,
    TurboFever = 2,
    MiniInvasion = 3,
};
inline constexpr int MID_WAVE_EVENT_COUNT = 3;

enum class RunUpgrade : std::uint8_t {
    Multishot = 0,
    ChainLightning = 1,
    EndlessRush = 2,
    FireTrail = 3,
    EmergencyNuke = 4,
    KamikazeReload = 5,
    VampireArmor = 6,
    ClusterGrenades = 7,
    FocusFire = 8,
    MedicNova = 9,
    SacrificeBuff = 10,
};
inline constexpr int RUN_UPGRADE_COUNT = 11;
inline constexpr int RUN_UPGRADE_MAX_TIER = 3;

enum class MysteryOutcome : std::uint8_t {
    None = 0,
    ForbiddenMinigun = 1,
    ForbiddenRpg = 2,
    GodModeStim = 3,
    InstantUpgrade = 4,
    HonorDrop = 5,
    ClownTrap = 6,
    AggroMagnet = 7,
    SelfishDeal = 8,
    PeaShooter = 9,
};
inline constexpr int MYSTERY_OUTCOME_COUNT = 9;

enum class DuelKind : std::uint8_t {
    None = 0,
    MeleePsycho = 1,
    Headhunter = 2,
    Demolitionist = 3,
    ParkourKiller = 4,
    Untouchable = 5,
};
inline constexpr int DUEL_KIND_COUNT = 5;

enum class DuelReward : std::uint8_t {
    None = 0,
    ExtraUpgrade = 1,
    Crown = 2,
    FreeSelfRevive = 3,
    CommanderVexMode = 4,
    TacticalNuke = 5,
    DictatorChoice = 6,
    KillTax = 7,
};
inline constexpr int DUEL_REWARD_COUNT = 7;

enum class OverdrivePromptKind : std::uint8_t {
    None = 0,
    EvacOrOverdrive = 1,
    UpgradeCards = 2,
    DictatorMutator = 3,
};

enum class OverdriveTempWeapon : std::uint8_t {
    None = 0,
    ForbiddenMinigun = 1,
    ForbiddenRpg = 2,
    PeaShooter = 3,
    VexCannon = 4,
};

inline bool isCoopOnlyUpgrade(RunUpgrade u) {
    return u == RunUpgrade::FocusFire || u == RunUpgrade::MedicNova || u == RunUpgrade::SacrificeBuff;
}

inline bool isCoopOnlyMystery(MysteryOutcome m) {
    return m == MysteryOutcome::AggroMagnet || m == MysteryOutcome::SelfishDeal;
}

inline bool isCoopOnlyDuelReward(DuelReward r) {
    return r == DuelReward::KillTax;
}

inline bool mutatorsCompatible(ChaosMutator a, ChaosMutator b) {
    if (a == ChaosMutator::None || b == ChaosMutator::None) return true;
    if (a == b) return false;
    if ((a == ChaosMutator::OneShotFiesta && b == ChaosMutator::Bloodlust) ||
        (b == ChaosMutator::OneShotFiesta && a == ChaosMutator::Bloodlust)) {
        return false;
    }
    return true;
}

inline bool mutatorAllowedOnBossWave(ChaosMutator m) {
    return m != ChaosMutator::OneShotFiesta && m != ChaosMutator::ToxicFog;
}

inline const char* chaosMutatorName(ChaosMutator m) {
    switch (m) {
    case ChaosMutator::None: return "None";
    case ChaosMutator::ToxicFog: return "Toxic Fog";
    case ChaosMutator::WeaponRoulette: return "Weapon Roulette";
    case ChaosMutator::ChainReaction: return "Chain Reaction";
    case ChaosMutator::OneShotFiesta: return "One-Shot Fiesta";
    case ChaosMutator::Bloodlust: return "Bloodlust";
    case ChaosMutator::ArtilleryPanic: return "Artillery Panic";
    }
    return "None";
}

inline const char* midWaveEventName(MidWaveEvent e) {
    switch (e) {
    case MidWaveEvent::None: return "None";
    case MidWaveEvent::OverchargeFever: return "Overcharge Fever";
    case MidWaveEvent::TurboFever: return "Turbo Fever";
    case MidWaveEvent::MiniInvasion: return "Mini-Invasion";
    }
    return "None";
}

inline const char* runUpgradeName(RunUpgrade u) {
    switch (u) {
    case RunUpgrade::Multishot: return "Multishot";
    case RunUpgrade::ChainLightning: return "Chain Lightning";
    case RunUpgrade::EndlessRush: return "Endless Rush";
    case RunUpgrade::FireTrail: return "Fire Trail";
    case RunUpgrade::EmergencyNuke: return "Emergency Nuke";
    case RunUpgrade::KamikazeReload: return "Kamikaze Reload";
    case RunUpgrade::VampireArmor: return "Vampire Armor";
    case RunUpgrade::ClusterGrenades: return "Cluster Grenades";
    case RunUpgrade::FocusFire: return "Focus Fire";
    case RunUpgrade::MedicNova: return "Medic Nova";
    case RunUpgrade::SacrificeBuff: return "Sacrifice Buff";
    }
    return "Unknown";
}

inline const char* duelKindName(DuelKind k) {
    switch (k) {
    case DuelKind::None: return "None";
    case DuelKind::MeleePsycho: return "Melee Psycho";
    case DuelKind::Headhunter: return "Headhunter";
    case DuelKind::Demolitionist: return "Demolitionist";
    case DuelKind::ParkourKiller: return "Parkour Killer";
    case DuelKind::Untouchable: return "Untouchable";
    }
    return "None";
}

inline const char* duelRewardName(DuelReward r) {
    switch (r) {
    case DuelReward::None: return "None";
    case DuelReward::ExtraUpgrade: return "Extra Upgrade";
    case DuelReward::Crown: return "The Crown";
    case DuelReward::FreeSelfRevive: return "Free Self-Revive";
    case DuelReward::CommanderVexMode: return "Commander VEX Mode";
    case DuelReward::TacticalNuke: return "Tactical Nuke";
    case DuelReward::DictatorChoice: return "Dictator Choice";
    case DuelReward::KillTax: return "Kill Tax";
    }
    return "None";
}

struct OverdrivePlayerState {
    std::array<std::uint8_t, RUN_UPGRADE_COUNT> upgradeTiers{};
    OverdrivePromptKind promptKind = OverdrivePromptKind::None;
    std::array<std::uint8_t, 3> promptOptions{};
    float promptRemaining = 0.0f;
    std::uint8_t crownStacks = 0;
    bool freeSelfRevive = false;
    bool tacticalNukeArmed = false;
    bool killTaxActive = false;
    OverdriveTempWeapon tempWeapon = OverdriveTempWeapon::None;
    float tempWeaponRemaining = 0.0f;
    float godModeRemaining = 0.0f;
    float hudDisruptRemaining = 0.0f;
    float aggroMagnetRemaining = 0.0f;
    std::uint8_t roundDuelWins = 0;
    std::uint8_t roundMysteryCrates = 0;
    std::uint8_t roundMaxCrownStacks = 0;
    std::uint8_t rouletteSlot = 0;
    std::uint32_t rouletteSeed = 0;

    bool operator==(const OverdrivePlayerState&) const = default;
};

inline bool hasOverdrivePlayer(const OverdrivePlayerState& p) {
    for (std::uint8_t t : p.upgradeTiers) {
        if (t > 0) return true;
    }
    return p.promptKind != OverdrivePromptKind::None || p.crownStacks > 0 || p.freeSelfRevive ||
           p.tacticalNukeArmed || p.killTaxActive || p.tempWeapon != OverdriveTempWeapon::None ||
           p.godModeRemaining > 0.01f || p.hudDisruptRemaining > 0.01f || p.aggroMagnetRemaining > 0.01f ||
           p.roundDuelWins > 0 || p.roundMysteryCrates > 0 || p.roundMaxCrownStacks > 0 ||
           p.rouletteSeed != 0u;
}

inline int totalUpgradeTiers(const OverdrivePlayerState& p) {
    int sum = 0;
    for (std::uint8_t t : p.upgradeTiers) sum += static_cast<int>(t);
    return sum;
}

struct OverdriveTeammateVisual {
    std::uint8_t slot = 0;
    std::uint8_t crownStacks = 0;
    OverdriveTempWeapon tempWeapon = OverdriveTempWeapon::None;
    bool godMode = false;
    bool aggroMagnet = false;
    bool hudDisrupted = false;
    std::uint8_t roundDuelWins = 0;
    std::uint8_t roundMysteryCrates = 0;
    std::uint8_t roundMaxCrownStacks = 0;

    bool operator==(const OverdriveTeammateVisual&) const = default;
};

struct DuelLeaderEntry {
    std::int8_t slot = -1;
    std::uint16_t score = 0;

    bool operator==(const DuelLeaderEntry&) const = default;
};

struct OverdriveWorldState {
    bool active = false;
    // Evacuate vs. Overdrive vote (after Wave 10 VEX, then every 5 waves)
    bool evacVoteActive = false;
    float evacVoteRemaining = 0.0f;
    std::uint16_t voteEvacMask = 0;
    std::uint16_t voteOverdriveMask = 0;
    // Option A: 45s Central Yard extraction
    bool evacActive = false;
    bool evacHolding = false;
    bool evacSucceeded = false;
    float evacRemaining = 0.0f;
    Vec3 evacZonePos{};
    float evacZoneRadius = 8.5f;
    // Chaos Mutators (up to 2 from Wave 21+) & Mid-Wave Events
    std::array<ChaosMutator, 2> mutators{ChaosMutator::None, ChaosMutator::None};
    MidWaveEvent midWaveEvent = MidWaveEvent::None;
    float midWaveRemaining = 0.0f;
    // Mystery Crate ("Trick or Treat")
    bool crateActive = false;
    bool crateOpening = false;
    std::int8_t crateOpener = -1;
    float crateRouletteRemaining = 0.0f;
    MysteryOutcome crateOutcome = MysteryOutcome::None;
    Vec3 cratePos{};
    // 30-Second Team Duel / Solo Target Challenge
    bool duelActive = false;
    DuelKind duelKind = DuelKind::None;
    DuelReward duelReward = DuelReward::None;
    float duelRemaining = 0.0f;
    std::uint16_t duelSoloTarget = 0;
    std::array<DuelLeaderEntry, 3> duelTop3{};
    // Compact teammate Overdrive visuals (crown, temp weapon, god mode, aggro, HUD disrupt)
    std::vector<OverdriveTeammateVisual> teammateVisuals;

    bool empty() const {
        return !active && !evacVoteActive && !evacActive && !evacSucceeded &&
               mutators[0] == ChaosMutator::None && mutators[1] == ChaosMutator::None &&
               midWaveEvent == MidWaveEvent::None && !crateActive && !duelActive &&
               teammateVisuals.empty();
    }
};

inline bool hasChaosMutator(const OverdriveWorldState& ow, ChaosMutator m) {
    return m != ChaosMutator::None && (ow.mutators[0] == m || ow.mutators[1] == m);
}

inline bool hasAnyChaosMutator(const OverdriveWorldState& ow) {
    return ow.mutators[0] != ChaosMutator::None || ow.mutators[1] != ChaosMutator::None;
}

} // namespace milly
