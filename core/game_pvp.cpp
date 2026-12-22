// 1v1 PvP Duel simulation (Phase 3): Killhouse round duel (First to 7),
// CoD/Arena TTK scaling, banned-gear fallbacks, Mirror Random Weapon (every 2 rounds),
// 60 s timer + 15 s Gunfight overtime tiebreaker zone (3 s uncontested hold / HP tiebreak / draw),
// unsuppressed shot compass blips, and per-player PvP XP/stat progress events.
#include "core/game.h"

#include "core/game_helpers.h"
#include "core/progress.h"
#include "core/tick.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace milly {

using namespace game_helpers;

namespace {

constexpr std::array<WeaponClass, 19> PVP_MIRROR_PRIMARIES = {
    WeaponClass::AssaultRifle,
    WeaponClass::Smg,
    WeaponClass::Shotgun,
    WeaponClass::Sniper,
    WeaponClass::Lmg,
    WeaponClass::Dmr,
    WeaponClass::AssaultRifleSilenced,
    WeaponClass::Aa12,
    WeaponClass::P90,
    WeaponClass::Vector,
    WeaponClass::Crossbow,
    WeaponClass::ScarH,
    WeaponClass::Browning725,
    WeaponClass::Kar98k,
    WeaponClass::Mk14Ebr,
    WeaponClass::FnFal,
    WeaponClass::BarrettM82,
    WeaponClass::PkpPecheneg,
    WeaponClass::Mg4,
};

constexpr std::array<WeaponClass, 3> PVP_MIRROR_SECONDARIES = {
    WeaponClass::Pistol,
    WeaponClass::Deagle,
    WeaponClass::Revolver,
};

constexpr std::array<LethalKind, 4> PVP_MIRROR_LETHALS = {
    LethalKind::Frag,
    LethalKind::Molotov,
    LethalKind::C4,
    LethalKind::ThrowingKnife,
};

constexpr std::array<TacticalKind, 5> PVP_MIRROR_TACTICALS = {
    TacticalKind::Flash,
    TacticalKind::Smoke,
    TacticalKind::Stim,
    TacticalKind::Emp,
    TacticalKind::Cryo,
};

void stripPvpBannedAttachments(Build& b, const Values& values) {
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const Slot sl = static_cast<Slot>(i);
        const std::string& id = b.in(sl);
        if (id.empty()) continue;
        if (const AttachmentValues* a = findAttachment(values, id)) {
            if (!Game::isPvpAllowedAttachment(*a)) b.in(sl).clear();
        } else if (sl == Slot::Underbarrel && id == "grenade_launcher") {
            b.in(sl).clear();
        }
    }
}

bool inKillhouseZone(Vec3 pos) {
    return std::fabs(pos.x) <= killhouse::ZONE_HALF_X + 0.15f &&
           std::fabs(pos.z) <= killhouse::ZONE_HALF_Z + 0.15f &&
           pos.y >= killhouse::ZONE_FLOOR_Y - 0.25f;
}

} // namespace

bool Game::isPvpBannedWeapon(WeaponClass wc) {
    return wc == WeaponClass::Rpg || wc == WeaponClass::GrenadeLauncher || wc == WeaponClass::Flamethrower;
}

bool Game::isPvpAllowedAttachment(const AttachmentValues& a) {
    return a.underbarrel != UnderbarrelKind::GrenadeLauncher && a.id != "grenade_launcher";
}

bool Game::isPvpAllowedLethal(LethalKind k) {
    return k != LethalKind::Claymore;
}

bool Game::isPvpAllowedTactical(TacticalKind k) {
    (void)k;
    return true;
}

bool Game::isPvpAllowedPerk(const PerkValues& p, const PvpValues& pv) {
    // Explicitly reject PvE-only Operation Fortress perks in 1v1 PvP (no-heal, economy, K9, structures, killstreaks).
    if (p.id == "vampire" || p.id == "war_profiteer" || p.id == "pack_master" || p.id == "field_engineer" ||
        p.id == "hardline" || p.killHeal != 0.0f || p.headshotKillHeal != 0.0f || p.cashBonus != 0.0f ||
        p.k9Hp != 0.0f || p.k9Damage != 0.0f || p.k9Speed != 0.0f || p.repairCost != 0.0f ||
        p.structureHp != 0.0f || p.killstreakDiscount != 0 || p.shopStreakDiscount != 0.0f) {
        return false;
    }
    if (p.reloadTime != 0.0f || p.sprintToFire != 0.0f) return true;
    if (p.thirdWeaponSlot) return true;
    if (p.reserveMags != 0 || p.reserveShotgunShells != 0) return true;
    // Allowed v4.0 combat/mobility perks in 1v1 PvP: marathon, stalker, quickswap, demolition_expert, flak_jacket.
    if (p.sprintSpeed != 0.0f || p.slideSpeed != 0.0f || p.adsMoveSpeed != 0.0f || p.swapTime != 0.0f ||
        p.throwTime != 0.0f || p.explosiveDamage != 0.0f || p.explosiveResist != 0.0f) {
        return true;
    }
    if (pv.armorEnabled && (p.plateInsert != 0.0f || p.vestPlates != 0)) return true;
    if (pv.autoHeal && p.regenDelay != 0.0f) return true;
    return false;
}

bool Game::isPvpAllowedPerkSlot(const Values& values, int slot) {
    for (const PerkValues& p : values.perks) {
        if (perkFitsSlot(values, p.id, slot) && isPvpAllowedPerk(p, values.pvp)) return true;
    }
    return false;
}

Loadout Game::sanitizePvpLoadout(const Loadout& loadout, const Values& values) {
    Loadout out = loadout;
    sanitize(out, values);
    if (isPvpBannedWeapon(out.primary)) out.primary = WeaponClass::AssaultRifle;
    if (isPvpBannedWeapon(out.secondary)) out.secondary = WeaponClass::Pistol;
    if (isPvpBannedWeapon(out.special)) out.special = WeaponClass::Crossbow;
    for (Build& b : out.builds) stripPvpBannedAttachments(b, values);
    if (!isPvpAllowedLethal(out.lethal)) out.lethal = LethalKind::Frag;
    for (std::string& perkId : out.perks) {
        if (perkId.empty()) continue;
        const PerkValues* pv = findPerk(values, perkId);
        if (!pv || !isPvpAllowedPerk(*pv, values.pvp)) {
            perkId.clear();
        }
    }
    return out;
}

void Game::enablePvp1v1(bool mirrorRandom) {
    enableCoop(true);
    pvpActive_ = true;
    s_.waves = WaveState{};
    s_.waves.phase = WavePhase::Off;
    s_.pvp = PvpState{};
    s_.pvp.active = true;
    s_.pvp.mirrorRandom = mirrorRandom;
    s_.pvp.roundsToWin = static_cast<std::uint8_t>(std::clamp(values_->pvp.roundsToWin, 1, 25));
    s_.pvp.phase = PvpPhase::Freeze;
    s_.pvp.round = 1;
    s_.pvp.timer = values_->pvp.freezeTime;
}

Loadout Game::generatePvpMirrorLoadout(int roundNum) const {
    const int swapEvery = std::max(values_->pvp.mirrorSwapRounds, 1);
    const int block = std::max(roundNum - 1, 0) / swapEvery;
    const std::uint64_t mixSeed =
        pvpSeed_ ^ (static_cast<std::uint64_t>(block + 1) * 0x9E3779B97F4A7C15ull) ^ 0x517CC1B727220A95ull;
    Random mrng(mixSeed == 0 ? 1ull : mixSeed);

    Loadout l;
    const std::uint32_t pIdx = mrng.nextInt(static_cast<std::uint32_t>(PVP_MIRROR_PRIMARIES.size()));
    const std::uint32_t sIdx = mrng.nextInt(static_cast<std::uint32_t>(PVP_MIRROR_SECONDARIES.size()));
    const std::uint32_t lIdx = mrng.nextInt(static_cast<std::uint32_t>(PVP_MIRROR_LETHALS.size()));
    const std::uint32_t tIdx = mrng.nextInt(static_cast<std::uint32_t>(PVP_MIRROR_TACTICALS.size()));

    l.primary = PVP_MIRROR_PRIMARIES[static_cast<std::size_t>(pIdx)];
    l.secondary = PVP_MIRROR_SECONDARIES[static_cast<std::size_t>(sIdx)];
    l.lethal = PVP_MIRROR_LETHALS[static_cast<std::size_t>(lIdx)];
    l.tactical = PVP_MIRROR_TACTICALS[static_cast<std::size_t>(tIdx)];
    l.smoke = (l.tactical == TacticalKind::Smoke);

    // Random valid attachments from the full catalog (fair mirror regardless of player unlock level), no cosmetics/perks.
    l.buildOf(l.primary) = generateRandomBuild(*values_, l.primary, nullptr, mrng, false, 0.25f);
    l.buildOf(l.secondary) = generateRandomBuild(*values_, l.secondary, nullptr, mrng, false, 0.35f);
    stripPvpBannedAttachments(l.buildOf(l.primary), *values_);
    stripPvpBannedAttachments(l.buildOf(l.secondary), *values_);
    l.perks.fill({});
    sanitize(l, *values_);
    return l;
}

void Game::applyClientPvpMirrorLoadout(int roundNum) {
    const int shotsSoFar = s_.weapon.shotNumber;
    const int shotsLeftSoFar = s_.weapon.shotNumberLeft;
    loadout_ = generatePvpMirrorLoadout(roundNum);
    computeWeapons();
    s_.activeWeapon = 0;
    refillWeapon();
    s_.weapon.shotNumber = shotsSoFar;
    s_.weapon.shotNumberLeft = shotsLeftSoFar;
    p_.reloadCounter = 0;
    p_.reloadCounterSlot.fill(0);
    p_.recoilTargetYaw = 0.0f;
    p_.recoilTargetPitch = 0.0f;
    p_.recoilCarryYaw = 0.0f;
    p_.recoilCarryPitch = 0.0f;
    p_.shotInBurst = p_.shotInBurstLeft = 0;
    p_.fireIdle = p_.fireIdleLeft = p_.fireIdleRight = 1.0f;
    p_.reloadRem = 0.0f;
    p_.shotQueued = p_.shotQueuedLeft = 0;
    p_.shotTimer = p_.shotTimerLeft = 0.0f;
    p_.pumpTimer = -1.0f;
    s_.weapon.pumpRatio = 0.0f;
    s_.view.weaponKick = 0.0f;
    s_.view.cameraKick = 0.0f;
    s_.view.cameraRoll = 0.0f;
    updatePlayerBuffs();
    syncWeaponState();
}

void Game::pvpSpawnForSlot(int slot, bool sidesSwapped, Vec3& posOut, float& yawOut) const {
    const int clampedSlot = std::clamp(slot, 0, 1);
    const int spawnIdx = sidesSwapped ? (1 - clampedSlot) : clampedSlot;
    const int oppIdx = 1 - spawnIdx;
    posOut = (spawnIdx >= 0 && spawnIdx < static_cast<int>(map_.pvpSpawns.size()))
                 ? map_.pvpSpawns[static_cast<std::size_t>(spawnIdx)]
                 : map_.playerSpawn;
    if (spawnIdx >= 0 && spawnIdx < static_cast<int>(map_.pvpSpawnYaws.size())) {
        yawOut = map_.pvpSpawnYaws[static_cast<std::size_t>(spawnIdx)];
    } else if (oppIdx >= 0 && oppIdx < static_cast<int>(map_.pvpSpawns.size())) {
        yawOut = yawTo(posOut, map_.pvpSpawns[static_cast<std::size_t>(oppIdx)]);
    } else {
        yawOut = map_.playerSpawnYaw;
    }
}

float Game::pvpSpawnYaw(int slot, bool sidesSwapped) const {
    Vec3 pos{};
    float yaw = map_.playerSpawnYaw;
    pvpSpawnForSlot(slot, sidesSwapped, pos, yaw);
    return yaw;
}

void Game::teleportCoopPlayer(int slot, Vec3 pos, float yaw) {
    if (slot < 0 || slot >= MAX_COOP_PLAYERS || !slots_[static_cast<std::size_t>(slot)].occupied) return;
    loadPlayerContext(slot);
    s_.player.pos = pos;
    s_.player.vel = {};
    s_.player.yaw = yaw;
    s_.player.pitch = 0.0f;
    physics_.teleportCharacter(pos);
    savePlayerContext(slot);
}

void Game::startPvpMatch() {
    if (!pvpActive_) return;
    s_.waves.time = 0.0f;
    s_.pvp.score = {0, 0};
    s_.pvp.deaths = {0, 0};
    s_.pvp.matchWinner = -1;
    s_.pvp.roundWinner = -1;
    s_.pvp.roundReason = PvpRoundReason::None;
    s_.pvp.roundsToWin = static_cast<std::uint8_t>(std::clamp(values_->pvp.roundsToWin, 1, 25));
    for (int slot = 0; slot < 2; ++slot) {
        if (!slots_[static_cast<std::size_t>(slot)].occupied) continue;
        slots_[static_cast<std::size_t>(slot)].hud = HudState{};
        slots_[static_cast<std::size_t>(slot)].shots = 0;
        slots_[static_cast<std::size_t>(slot)].hits = 0;
    }
    startPvpRound(1);
}

void Game::startPvpRound(int roundNum) {
    if (!pvpActive_) return;
    const PvpValues& pv = values_->pvp;
    const PlayerValues& plv = values_->player;

    s_.pvp.round = static_cast<std::uint8_t>(std::clamp(roundNum, 1, 255));
    s_.pvp.sidesSwapped = ((roundNum - 1) % 2) == 1;
    s_.pvp.phase = PvpPhase::Freeze;
    s_.pvp.timer = pv.freezeTime;
    s_.pvp.captureProgress = 0.0f;
    s_.pvp.captureHolder = -1;
    s_.pvp.captureContested = false;
    s_.pvp.roundWinner = -1;
    s_.pvp.roundReason = PvpRoundReason::None;
    s_.pvp.killerSlot = -1;
    s_.pvp.killerWeapon = -1;
    s_.pvp.killerSource = KillSource::Other;
    s_.pvp.killerRemainingHp = 0.0f;
    s_.pvp.killerHeadshot = false;
    s_.pvp.enemyShotBlipTimer = 0.0f;
    s_.pvp.enemyShotBlipYaw = 0.0f;

    // Clear transient round world objects
    s_.grenades.clear();
    s_.smoke.clear();
    s_.fireZones.clear();
    s_.explosions.clear();
    s_.tracers.clear();
    s_.worldObjects.clear();
    s_.pings.clear();
    s_.corpses.clear();
    s_.marks.clear();

    const Loadout mirrorKit = s_.pvp.mirrorRandom ? generatePvpMirrorLoadout(roundNum) : Loadout{};

    for (int slot = 0; slot < 2; ++slot) {
        PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
        if (!sl.occupied) continue;
        sl.enemyShotBlipTimer = 0.0f;
        sl.enemyShotBlipYaw = 0.0f;

        loadPlayerContext(slot);
        if (s_.pvp.mirrorRandom) {
            loadout_ = mirrorKit;
        } else {
            loadout_ = sanitizePvpLoadout(sl.loadout, *values_);
        }
        computeWeapons();

        Vec3 spawnPos{};
        float spawnYaw = 0.0f;
        pvpSpawnForSlot(slot, s_.pvp.sidesSwapped, spawnPos, spawnYaw);

        physics_.setCrouched(false);
        physics_.teleportCharacter(spawnPos);

        // Preserve persistent match HUD counters (kills, headshots, damage, xpTotal, weapons, etc.)
        s_.hud.flashblind = 0.0f;
        s_.hud.tinnitus = 0.0f;
        s_.hud.damageFlash = 0.0f;
        s_.hud.hitmarker = 0.0f;
        s_.hud.damage.clear();
        s_.hud.detected.clear();

        const int shotsSoFar = s_.weapon.shotNumber;
        const int shotsLeftSoFar = s_.weapon.shotNumberLeft;
        s_.player = PlayerState{};
        s_.player.pos = spawnPos;
        s_.player.yaw = spawnYaw;
        s_.player.pitch = 0.0f;
        s_.player.eyeHeight = plv.standEyeHeight;
        s_.player.health = s_.player.healthMax = pv.maxHealth;
        s_.player.armor = s_.player.armorMax = 0.0f;
        s_.player.sparePlates = 0;
        s_.player.fragGrenades = pv.lethalCount;
        s_.player.tacticalGrenades = pv.tacticalCount;
        s_.player.lethalKind = static_cast<std::uint8_t>(loadout_.lethal);
        s_.player.tacticalKind = tacticalToGrenadeKind(loadout_.effectiveTactical());
        s_.player.fieldCharge = 0.0f;

        refillWeapon();
        s_.weapon.shotNumber = shotsSoFar;
        s_.weapon.shotNumberLeft = shotsLeftSoFar;
        p_ = PlayerInternal{};
        p_.prevYaw = spawnYaw;
        p_.prevPitch = 0.0f;
        savePlayerContext(slot);
    }

    // Emit round start announcement for all players
    Event ev;
    ev.kind = EventKind::PvpRoundStart;
    ev.pos = {};
    ev.value = roundNum;
    ev.player = -1;
    events_.push_back(ev);
}

void Game::finishPvpRound(int winnerSlot, PvpRoundReason reason) {
    if (!pvpActive_) return;
    if (s_.pvp.phase == PvpPhase::RoundEnd || s_.pvp.phase == PvpPhase::MatchEnd) return;

    const PvpValues& pv = values_->pvp;
    s_.pvp.roundWinner = static_cast<std::int8_t>(winnerSlot);
    s_.pvp.roundReason = reason;

    if (winnerSlot == 0 || winnerSlot == 1) {
        ++s_.pvp.score[static_cast<std::size_t>(winnerSlot)];
        if (slots_[static_cast<std::size_t>(winnerSlot)].occupied && pv.roundWinXp > 0) {
            const PlayerContextScope ctx(*this, winnerSlot);
            s_.hud.xpTotal += pv.roundWinXp;
            s_.hud.xp.push_back({XpKind::PvpRoundWin, pv.roundWinXp, 0.0f});
            ProgressEvent pe;
            pe.kind = ProgressEvent::Kind::TeamBonus;
            pe.xp = pv.roundWinXp;
            pe.player = static_cast<std::int8_t>(winnerSlot);
            pe.pvp = true;
            progress_.push_back(pe);
        }
    }

    Event rev;
    rev.kind = EventKind::PvpRoundEnd;
    rev.value = winnerSlot;
    rev.player = -1;
    events_.push_back(rev);

    if (winnerSlot >= 0 && winnerSlot < 2 &&
        s_.pvp.score[static_cast<std::size_t>(winnerSlot)] >= s_.pvp.roundsToWin) {
        s_.pvp.phase = PvpPhase::MatchEnd;
        s_.pvp.matchWinner = static_cast<std::int8_t>(winnerSlot);
        s_.pvp.timer = pv.matchEndTime;

        // Award match win XP & record win/loss progress events for both players
        for (int slot = 0; slot < 2; ++slot) {
            if (!slots_[static_cast<std::size_t>(slot)].occupied) continue;
            const bool won = (slot == winnerSlot);
            if (won && pv.matchWinXp > 0) {
                const PlayerContextScope ctx(*this, slot);
                s_.hud.xpTotal += pv.matchWinXp;
                s_.hud.xp.push_back({XpKind::PvpMatchWin, pv.matchWinXp, 0.0f});
            }
            ProgressEvent pe;
            pe.kind = ProgressEvent::Kind::PvpMatchEnd;
            pe.wave = won ? 1 : 0; // 1 = win, 0 = loss
            pe.xp = won ? pv.matchWinXp : 0;
            pe.player = static_cast<std::int8_t>(slot);
            pe.pvp = true;
            progress_.push_back(pe);
        }

        Event mev;
        mev.kind = EventKind::PvpMatchEnd;
        mev.value = winnerSlot;
        mev.player = -1;
        events_.push_back(mev);
    } else {
        s_.pvp.phase = PvpPhase::RoundEnd;
        s_.pvp.timer = pv.roundEndTime;
    }
}

void Game::cancelPvpMatch() {
    if (!pvpActive_ || s_.pvp.phase == PvpPhase::MatchEnd) return;
    s_.pvp.phase = PvpPhase::MatchEnd;
    s_.pvp.matchWinner = -1;
    s_.pvp.roundWinner = -1;
    s_.pvp.roundReason = PvpRoundReason::Cancelled;
    s_.pvp.timer = 0.0f;

    Event mev;
    mev.kind = EventKind::PvpMatchEnd;
    mev.value = -1;
    mev.player = -1;
    events_.push_back(mev);
}

void Game::checkPvpRoundElimination() {
    if (!pvpActive_) return;
    if (s_.pvp.phase != PvpPhase::Combat && s_.pvp.phase != PvpPhase::Overtime) return;

    const bool occ0 = slots_[0].occupied;
    const bool occ1 = slots_[1].occupied;
    if (!occ0 || !occ1) return;

    const bool alive0 = !slots_[0].player.dead;
    const bool alive1 = !slots_[1].player.dead;
    if (alive0 && alive1) return;

    if (alive0 && !alive1) {
        finishPvpRound(0, PvpRoundReason::Elimination);
    } else if (!alive0 && alive1) {
        finishPvpRound(1, PvpRoundReason::Elimination);
    } else {
        // Mutual elimination on the same tick -> draw (no point)
        finishPvpRound(-1, PvpRoundReason::Draw);
    }
}

void Game::updatePvpTick() {
    if (!pvpActive_) return;
    const PvpValues& pv = values_->pvp;

    // Decay per-player compass shot blips
    for (int slot = 0; slot < 2; ++slot) {
        PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
        if (sl.enemyShotBlipTimer > 0.0f) {
            sl.enemyShotBlipTimer = std::max(0.0f, sl.enemyShotBlipTimer - DT);
        }
    }

    if (s_.pvp.phase == PvpPhase::MatchEnd || s_.pvp.phase == PvpPhase::Off) return;
    s_.waves.time += DT;

    switch (s_.pvp.phase) {
    case PvpPhase::Freeze:
        s_.pvp.timer = std::max(0.0f, s_.pvp.timer - DT);
        if (s_.pvp.timer <= 0.0f) {
            s_.pvp.phase = PvpPhase::Combat;
            s_.pvp.timer = pv.roundTime;
            Event ev;
            ev.kind = EventKind::PvpRoundStart;
            ev.value = 0; // 0 = GO!
            ev.player = -1;
            events_.push_back(ev);
        }
        break;

    case PvpPhase::Combat:
        checkPvpRoundElimination();
        if (s_.pvp.phase != PvpPhase::Combat) break;
        s_.pvp.timer = std::max(0.0f, s_.pvp.timer - DT);
        if (s_.pvp.timer <= 0.0f) {
            s_.pvp.phase = PvpPhase::Overtime;
            s_.pvp.timer = pv.overtimeTime;
            s_.pvp.captureProgress = 0.0f;
            s_.pvp.captureHolder = -1;
            s_.pvp.captureContested = false;
            Event ev;
            ev.kind = EventKind::PvpOvertime;
            ev.player = -1;
            events_.push_back(ev);
        }
        break;

    case PvpPhase::Overtime: {
        checkPvpRoundElimination();
        if (s_.pvp.phase != PvpPhase::Overtime) break;

        const bool in0 = slots_[0].occupied && !slots_[0].player.dead && inKillhouseZone(slots_[0].player.pos);
        const bool in1 = slots_[1].occupied && !slots_[1].player.dead && inKillhouseZone(slots_[1].player.pos);

        if (in0 && in1) {
            s_.pvp.captureContested = true;
        } else if (in0 || in1) {
            s_.pvp.captureContested = false;
            const std::int8_t holder = in0 ? 0 : 1;
            if (s_.pvp.captureHolder != holder) {
                s_.pvp.captureHolder = holder;
                s_.pvp.captureProgress = 0.0f;
            }
            s_.pvp.captureProgress = std::min(1.0f, s_.pvp.captureProgress + DT / std::max(pv.captureTime, 0.5f));
            if (s_.pvp.captureProgress >= 1.0f) {
                finishPvpRound(holder, PvpRoundReason::ZoneCapture);
                break;
            }
        } else {
            s_.pvp.captureContested = false;
            s_.pvp.captureProgress = std::max(0.0f, s_.pvp.captureProgress - 0.5f * DT);
            if (s_.pvp.captureProgress <= 0.0f) s_.pvp.captureHolder = -1;
        }

        s_.pvp.timer = std::max(0.0f, s_.pvp.timer - DT);
        if (s_.pvp.timer <= 0.0f) {
            const float hp0 = slots_[0].occupied ? slots_[0].player.health : 0.0f;
            const float hp1 = slots_[1].occupied ? slots_[1].player.health : 0.0f;
            if (hp0 > hp1 + 0.01f) {
                finishPvpRound(0, PvpRoundReason::HealthAdvantage);
            } else if (hp1 > hp0 + 0.01f) {
                finishPvpRound(1, PvpRoundReason::HealthAdvantage);
            } else {
                finishPvpRound(-1, PvpRoundReason::Draw);
            }
        }
        break;
    }

    case PvpPhase::RoundEnd:
        s_.pvp.timer = std::max(0.0f, s_.pvp.timer - DT);
        if (s_.pvp.timer <= 0.0f) {
            startPvpRound(static_cast<int>(s_.pvp.round) + 1);
        }
        break;

    case PvpPhase::MatchEnd:
    case PvpPhase::Off:
        break;
    }
}

float Game::computePvpBulletDamage(const BulletValues& k, int part, float dist, float wallFactor) const {
    const PvpValues& pv = values_->pvp;
    const BodyPartKind pt = static_cast<BodyPartKind>(part);
    const bool head = pt == BodyPartKind::Head || pt == BodyPartKind::Helmet;
    const bool body = pt == BodyPartKind::Chest || pt == BodyPartKind::Hips;

    float falloff = 1.0f;
    if (dist >= k.rangeMin) falloff = k.damageMinFactor;
    else if (dist > k.rangeFull) {
        falloff = lerp(1.0f, k.damageMinFactor, (dist - k.rangeFull) / std::max(k.rangeMin - k.rangeFull, 0.01f));
    }

    const float akimboFactor = (k.ammoApplies && weapon_.akimbo) ? std::max(pv.akimboDamageFactor, 0.0f) : 1.0f;

    const WeaponClass wc = weapon_.weaponClass;
    if (wc == WeaponClass::Sniper && k.ammoApplies) {
        const float base = head ? (pv.sniperBodyDamage * pv.headFactorCap)
                                : (body ? pv.sniperBodyDamage : pv.sniperLimbDamage);
        return base * falloff * wallFactor * pv.globalFactor * akimboFactor;
    }
    if (wc == WeaponClass::Crossbow && k.ammoApplies) {
        const float base = head ? (pv.crossbowBodyDamage * pv.headFactorCap)
                                : (body ? pv.crossbowBodyDamage : pv.crossbowLimbDamage);
        return base * wallFactor * pv.globalFactor * akimboFactor;
    }

    const bool isShotgun =
        (wc == WeaponClass::Shotgun || wc == WeaponClass::Aa12 || wc == WeaponClass::Browning725 || !k.ammoApplies);
    const float pelletFactor = isShotgun ? pv.shotgunPelletFactor : 1.0f;
    const float headMult = std::min(k.headFactor, pv.headFactorCap);
    const float zone = head ? headMult : (body ? k.bodyFactor : pv.limbFactor);
    return k.damage * zone * falloff * wallFactor * pelletFactor * pv.globalFactor * akimboFactor;
}

void Game::damagePvpOpponent(int targetSlot, float damage, Vec3 fromPos, Vec3 hitPos, int part, HitKind hitKind,
                             bool throughWall) {
    if (!pvpActive_ || damage <= 0.0f) return;
    if (s_.pvp.phase != PvpPhase::Combat && s_.pvp.phase != PvpPhase::Overtime) return;
    if (targetSlot < 0 || targetSlot >= 2 || targetSlot == activePlayer_) return;
    if (!isPlayerTargetable(targetSlot)) return;

    const int shooter = activePlayer_;
    const BodyPartKind pt = static_cast<BodyPartKind>(part);
    const bool head = (hitKind == HitKind::Bullet) && (pt == BodyPartKind::Head || pt == BodyPartKind::Helmet);

    float effectiveDamage = 0.0f;
    bool killed = false;
    {
        const PlayerContextScope ctx(*this, targetSlot);
        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::Unknown, EnemyType::Soldier, shooter, true});
        const float hpBefore = std::max(s_.player.health, 0.0f);
        damagePlayer(damage, fromPos);
        const float hpAfter = std::max(s_.player.health, 0.0f);
        effectiveDamage = std::max(0.0f, hpBefore - hpAfter);
        killed = s_.player.dead;
    }

    if (effectiveDamage <= 0.0f && !killed) return;

    const float dist = length(hitPos - fromPos);
    if (shooter >= 0 && shooter < 2) {
        s_.hud.damageSum += effectiveDamage;
        s_.hud.longestHit = std::max(s_.hud.longestHit, dist);
        if (hitKind == HitKind::Bullet && !p_.hitInShot) {
            ++s_.waves.hits;
            p_.hitInShot = true;
            if (source_.kind == KillSource::Weapon && source_.weapon >= 0 && source_.weapon < WEAPON_COUNTER_COUNT) {
                ++s_.hud.weapons[static_cast<std::size_t>(source_.weapon)].hits;
            }
        }
        s_.hud.hitmarker = 1.0f;
        s_.hud.hitmarkerHead = head;
        s_.hud.hitmarkerKill = killed;
        s_.hud.hitmarkerArmor = false;
        emit(killed ? EventKind::Kill : (head ? EventKind::HitHead : EventKind::HitBody), hitPos);
        if (hitKind == HitKind::Bullet) {
            Event impactEv;
            impactEv.kind = EventKind::EnemyHit;
            impactEv.pos = hitPos;
            impactEv.direction = normalized(hitPos - fromPos);
            impactEv.strength = 1.0f;
            impactEv.value = (head ? 1 : 0) | (killed ? 2 : 0);
            impactEv.player = -1;
            events_.push_back(impactEv);
        }
    }

    if (killed) {
        const PvpValues& pv = values_->pvp;
        ++s_.pvp.deaths[static_cast<std::size_t>(targetSlot)];

        // Record "Killed by" card info
        s_.pvp.killerSlot = static_cast<std::int8_t>(shooter);
        s_.pvp.killerSource = source_.kind;
        s_.pvp.killerWeapon = (source_.kind == KillSource::Weapon) ? static_cast<std::int8_t>(source_.weapon) : -1;
        s_.pvp.killerRemainingHp = (shooter >= 0 && shooter < 2) ? std::max(s_.player.health, 0.0f) : 0.0f;
        s_.pvp.killerHeadshot = head;

        // Record PvP death for the victim
        {
            ProgressEvent deathEv;
            deathEv.kind = ProgressEvent::Kind::PvpDeath;
            deathEv.player = static_cast<std::int8_t>(targetSlot);
            deathEv.pvp = true;
            progress_.push_back(deathEv);
        }

        if (shooter >= 0 && shooter < 2) {
            ++s_.hud.kills;
            if (head) ++s_.hud.headshots;
            ++s_.hud.streak;
            s_.hud.bestStreak = std::max(s_.hud.bestStreak, s_.hud.streak);
            if (hitKind == HitKind::Explosion) ++s_.hud.explosionKills;

            const int killXp = pv.killXp;
            const int hsXp = head ? pv.headshotBonusXp : 0;
            s_.hud.xpTotal += killXp + hsXp;
            s_.hud.xp.push_back({hitKind == HitKind::Knife ? XpKind::Knife : XpKind::Kill, killXp, 0.0f});
            if (hsXp > 0) s_.hud.xp.push_back({XpKind::Headshot, hsXp, 0.0f});

            // Kill feed entry visible to both players
            KillFeedEntry kf;
            kf.source = source_.kind;
            kf.weapon = source_.weapon;
            kf.headshot = head;
            kf.wallbang = throughWall;
            kf.playerName = slots_[static_cast<std::size_t>(shooter)].name;
            kf.victimName = slots_[static_cast<std::size_t>(targetSlot)].name;
            s_.hud.killFeed.push_back(kf);
            if (s_.hud.killFeed.size() > 5) s_.hud.killFeed.erase(s_.hud.killFeed.begin());
            {
                const PlayerContextScope vctx(*this, targetSlot);
                s_.hud.killFeed.push_back(kf);
                if (s_.hud.killFeed.size() > 5) s_.hud.killFeed.erase(s_.hud.killFeed.begin());
            }

            // General medals that make total sense in 1v1 PvP
            if (throughWall && hitKind == HitKind::Bullet) awardMedal(Medal::Wallbang);
            if (s_.player.health > 0.0f && s_.player.health <= values_->medals.closeCallMaxHp) {
                awardMedal(Medal::CloseCall);
            }
            if (hitKind == HitKind::Bullet && s_.player.adsRatio > 0.8f && p_.adsTime <= values_->medals.quickscopeMaxTime) {
                awardMedal(Medal::Quickscope);
            }

            // Progress event for player XP, weapon XP, camos, and separate PvP kill stats
            ProgressEvent pe;
            pe.kind = ProgressEvent::Kind::Kill;
            pe.source = source_.kind;
            pe.weapon = source_.weapon;
            pe.headshot = head;
            pe.xp = killXp + hsXp;
            pe.player = static_cast<std::int8_t>(shooter);
            pe.pvp = true;
            progress_.push_back(pe);
        }
    }
}

void Game::notifyPvpUnsuppressedShot(int shooterSlot, Vec3 shotPos) {
    if (!pvpActive_ || shooterSlot < 0 || shooterSlot >= 2) return;
    const float dur = values_->pvp.compassShotDuration;
    if (dur <= 0.0f) return;
    const int other = 1 - shooterSlot;
    PlayerSlot& osl = slots_[static_cast<std::size_t>(other)];
    if (!osl.occupied) return;
    osl.enemyShotBlipTimer = dur;
    osl.enemyShotBlipYaw = yawTo(osl.player.pos, shotPos);
}

PvpState Game::pvpStateForPlayer(int slot) const {
    PvpState st = s_.pvp;
    if (slot >= 0 && slot < MAX_COOP_PLAYERS && slots_[static_cast<std::size_t>(slot)].occupied) {
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
        st.enemyShotBlipTimer = sl.enemyShotBlipTimer;
        st.enemyShotBlipYaw = sl.enemyShotBlipYaw;
    }
    return st;
}

} // namespace milly
