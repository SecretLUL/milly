// Post-Wave-10 Overdrive & Chaos Update (v3.0 M5):
// Mystery Crate ("Trick or Treat") spawn/claim/roulette, 60% Treat / 40% Trick outcomes,
// Solo Co-op filtering, temporary weapons (Forbidden Minigun, Quad-Salvo RPG, Pea Shooter),
// God-Mode Stim, Aggro Magnet, and Selfish Deal.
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

Vec3 Game::chooseMysteryCratePos() {
    Vec3 cratePos = map_.playerSpawn + Vec3{5.5f, 0.0f, 4.5f};
    if (nav_.ready()) {
        bool found = false;
        for (int attempt = 0; attempt < 16 && !found; ++attempt) {
            if (const auto p = nav_.randomPoint(map_.playerSpawn, 28.0f, rng_)) {
                if (inSpawn(*p)) continue;
                const float playerDist = horizontalDistance(*p, s_.player.pos);
                const float evacDist = horizontalDistance(*p, s_.overdrive.evacZonePos);
                if (playerDist < 6.0f || playerDist > 34.0f || evacDist < 4.5f) continue;
                if (s_.waves.contractActive && horizontalDistance(*p, s_.waves.contractPos) < 4.5f) continue;
                cratePos = *p;
                found = true;
            }
        }
        if (!found) {
            if (const auto p = nav_.randomPoint(map_.playerSpawn, 22.0f, rng_)) {
                cratePos = *p;
            } else if (const auto p2 = nav_.nearestPoint(cratePos, 5.0f, false, false)) {
                cratePos = *p2;
            }
        }
    }
    const RayHit ground = physics_.raycast(cratePos + Vec3{0.0f, 2.5f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 8.0f);
    if (ground.hit) cratePos.y = ground.pos.y;
    return cratePos;
}

void Game::spawnMysteryCrate(Vec3 pos) {
    OverdriveWorldState& ow = s_.overdrive;
    ow.crateActive = true;
    ow.crateOpening = false;
    ow.crateOpener = -1;
    ow.crateRouletteRemaining = 0.0f;
    ow.crateOutcome = MysteryOutcome::None;
    ow.cratePos = pos;
    crateRouletteTickIdx_ = 0;

    emit(EventKind::MysteryCrateSpawn, pos, 1.0f);
    if (coopActive_) events_.back().player = -1;
}

bool Game::openMysteryCrate(int openerSlot) {
    OverdriveWorldState& ow = s_.overdrive;
    if (!map_.waves || !ow.crateActive || ow.crateOpening) return false;
    const int safeSlot = coopActive_ ? firstValidCoopSlot(slots_, openerSlot) : 0;

    ow.crateOpening = true;
    ow.crateOpener = static_cast<std::int8_t>(safeSlot);
    ow.crateRouletteRemaining = std::max(values_->overdrive.crateRouletteDuration, 0.25f);
    ow.crateOutcome = MysteryOutcome::None;
    crateRouletteTickIdx_ = 0;

    emit(EventKind::MysteryCrateOpen, ow.cratePos, ow.crateRouletteRemaining);
    events_.back().player = static_cast<std::int8_t>(safeSlot);
    emit(EventKind::MysteryCrateTick, ow.cratePos, 1.0f);
    events_.back().value = 0;
    if (coopActive_) events_.back().player = -1;
    return true;
}

MysteryOutcome Game::rollMysteryOutcome() {
    if (crateForcedOutcome_ != MysteryOutcome::None) {
        return crateForcedOutcome_;
    }
    const OverdriveValues& od = values_->overdrive;
    const bool isTreat = crateForcedGroup_ == 1
                             ? true
                             : (crateForcedGroup_ == 2 ? false : (rng_.unit() < std::clamp(od.jackpotChance, 0.0f, 1.0f)));
    if (isTreat) {
        const std::uint32_t cat = rng_.nextInt(4);
        switch (cat) {
        case 0: return rng_.nextInt(2) == 0 ? MysteryOutcome::ForbiddenMinigun : MysteryOutcome::ForbiddenRpg;
        case 1: return MysteryOutcome::GodModeStim;
        case 2: return MysteryOutcome::InstantUpgrade;
        default: return MysteryOutcome::HonorDrop;
        }
    }

    const bool soloRules = isOverdriveSoloRules();
    std::vector<MysteryOutcome> tricks;
    tricks.reserve(4);
    for (MysteryOutcome m : {MysteryOutcome::ClownTrap, MysteryOutcome::AggroMagnet,
                             MysteryOutcome::SelfishDeal, MysteryOutcome::PeaShooter}) {
        if (soloRules && isCoopOnlyMystery(m)) continue;
        tricks.push_back(m);
    }
    if (tricks.empty()) return MysteryOutcome::PeaShooter;
    return tricks[rng_.nextInt(static_cast<std::uint32_t>(tricks.size()))];
}

void Game::triggerHonorAirstrike(int callerSlot) {
    const KillstreakValues& ks = values_->killstreaks;
    const int safeSlot = coopActive_ ? firstValidCoopSlot(slots_, callerSlot) : 0;

    std::vector<Vec3> targets;
    for (const SoldierState& g : s_.soldiers) {
        if (g.alive && !g.dummy) targets.push_back(g.figure.pos);
    }

    const int salvos = std::clamp(std::max(ks.mortarSalvos, 3), 1, 5);
    const float warn = std::max(ks.mortarWarning * 0.75f, 0.45f);
    const float rad = std::max(ks.mortarRadius, 4.5f);
    Vec3 focus = s_.overdrive.cratePos;
    if (!targets.empty()) {
        focus = targets[rng_.nextInt(static_cast<std::uint32_t>(targets.size()))];
    } else {
        const PlayerState& caller = coopActive_ ? slots_[static_cast<std::size_t>(safeSlot)].player : s_.player;
        const Vec3 fwd{std::sin(caller.yaw), 0.0f, std::cos(caller.yaw)};
        focus = caller.pos + fwd * 14.0f;
    }

    for (int i = 0; i < salvos && s_.mortarTargets.size() < 8; ++i) {
        Vec3 impact = !targets.empty()
                          ? targets[static_cast<std::size_t>(i) % targets.size()]
                          : focus + Vec3{rng_.range(-5.0f, 5.0f), 0.0f, rng_.range(-5.0f, 5.0f)};
        if (i > 0 && !targets.empty()) {
            const float a = rng_.range(0.0f, 2.0f * PI);
            const float r = rng_.range(0.5f, 3.0f);
            impact.x += std::cos(a) * r;
            impact.z += std::sin(a) * r;
        }
        const RayHit ground =
            physics_.raycast(Vec3{impact.x, impact.y + 24.0f, impact.z}, Vec3{0.0f, -1.0f, 0.0f}, 48.0f);
        if (ground.hit) impact.y = ground.pos.y;

        MortarTarget mt;
        mt.pos = impact;
        mt.remaining = warn + 0.25f * static_cast<float>(i);
        mt.duration = mt.remaining;
        mt.radius = rad;
        mt.owner = static_cast<std::int8_t>(safeSlot);
        s_.mortarTargets.push_back(mt);
    }
    emit(EventKind::MortarIncoming, focus, 1.0f);
    if (coopActive_) events_.back().player = -1;
}

void Game::applyMysteryOutcome(int openerSlot, MysteryOutcome outcome) {
    const OverdriveValues& od = values_->overdrive;
    const int safeSlot = coopActive_ ? firstValidCoopSlot(slots_, openerSlot) : 0;

    {
        const PlayerContextScope ctx(*this, safeSlot);
        ++s_.hud.mysteryCrates;
        if (s_.player.overdrive.roundMysteryCrates < 255) ++s_.player.overdrive.roundMysteryCrates;
        ProgressEvent pe;
        pe.kind = ProgressEvent::Kind::MysteryCrate;
        pe.wave = s_.waves.wave;
        pe.player = static_cast<std::int8_t>(safeSlot);
        progress_.push_back(pe);
    }

    switch (outcome) {
    case MysteryOutcome::ForbiddenMinigun: {
        const PlayerContextScope ctx(*this, safeSlot);
        equipOverdriveTempWeapon(OverdriveTempWeapon::ForbiddenMinigun, 0.0f);
        break;
    }
    case MysteryOutcome::ForbiddenRpg: {
        const PlayerContextScope ctx(*this, safeSlot);
        equipOverdriveTempWeapon(OverdriveTempWeapon::ForbiddenRpg, 0.0f);
        break;
    }
    case MysteryOutcome::GodModeStim: {
        const PlayerContextScope ctx(*this, safeSlot);
        s_.player.overdrive.godModeRemaining = std::max(od.godModeDuration, 1.0f);
        s_.player.health = s_.player.healthMax;
        if (!s_.player.knifeEquipped && !s_.player.ksJuggernaut.suitActive && weapon_.magazine > 0) {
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
            }
        }
        updatePlayerBuffs();
        syncWeaponState();
        break;
    }
    case MysteryOutcome::InstantUpgrade: {
        const PlayerContextScope ctx(*this, safeSlot);
        if (!offerRunUpgradeDraftForActivePlayer(safeSlot)) {
            s_.player.health = s_.player.healthMax;
            if (s_.player.armorMax > 0.0f) s_.player.armor = s_.player.armorMax;
        }
        break;
    }
    case MysteryOutcome::HonorDrop: {
        auto grantHonor = [&](int slot) {
            PlayerState& ps = s_.player;
            if (!ps.dead && !ps.bledOut) {
                if (ps.armorMax > 0.0f) ps.armor = ps.armorMax;
                const int maxPlates = std::max(ps.sparePlates, values_->armor.maxSparePlates);
                ps.sparePlates = std::min(ps.sparePlates + 2, maxPlates);
                for (int k = 0; k < KILLSTREAK_SLOTS; ++k) {
                    const KillstreakKind kind = loadout_.killstreaks[static_cast<std::size_t>(k)];
                    if (kind == KillstreakKind::MortarStrike || kind == KillstreakKind::Napalm) {
                        const std::uint8_t bit = static_cast<std::uint8_t>(1u << k);
                        if ((ps.streakReadyMask & bit) == 0) {
                            ps.streakReadyMask = static_cast<std::uint8_t>(ps.streakReadyMask | bit);
                            emit(EventKind::KillstreakReady, ps.pos, 1.0f);
                            events_.back().value = static_cast<int>(kind) + 1;
                            events_.back().player = static_cast<std::int8_t>(slot);
                            break;
                        }
                    }
                }
            }
        };
        if (!coopActive_) {
            grantHonor(0);
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
                const PlayerContextScope ctx(*this, p);
                grantHonor(p);
            }
        }
        triggerHonorAirstrike(safeSlot);
        break;
    }
    case MysteryOutcome::ClownTrap: {
        const Vec3 center = s_.overdrive.cratePos;
        SmokeCloud cloud;
        cloud.pos = center + Vec3{0.0f, 0.2f, 0.0f};
        cloud.duration = values_->smoke.duration;
        cloud.radius = values_->smoke.radius;
        cloud.age = std::min(values_->smoke.buildup * 0.6f, cloud.duration * 0.15f);
        s_.smoke.push_back(cloud);
        emit(EventKind::SmokeStart, cloud.pos);
        if (coopActive_) events_.back().player = -1;

        const Vec3 openerPos = coopActive_ ? slots_[static_cast<std::size_t>(safeSlot)].player.pos : s_.player.pos;
        const bool spawnBombers = (rng_.nextInt(2) == 0);
        const int desiredCount = spawnBombers ? std::max(od.clownBomberCount, 1) : std::max(od.clownMiniRusherCount, 1);

        int living = livingSoldiers();
        const int cap = maxSimultaneousEnemies();
        int spawned = 0;
        for (int k = 0; k < desiredCount && living < cap; ++k) {
            const float ang = (2.0f * PI * static_cast<float>(k)) / static_cast<float>(desiredCount) + rng_.range(-0.25f, 0.25f);
            const float rad = rng_.range(4.5f, 9.0f);
            Vec3 pos = openerPos + Vec3{std::cos(ang) * rad, 0.0f, std::sin(ang) * rad};
            if (nav_.ready()) {
                if (const auto snapped = nav_.nearestPoint(pos, 5.0f, false, false)) {
                    pos = *snapped;
                } else if (const auto fallback = nav_.randomPoint(openerPos, 10.0f, rng_)) {
                    pos = *fallback;
                }
            }
            const float facing = yawTo(pos, openerPos);
            const int idx = spawnBombers ? occupySlot(EnemyType::Bomber, pos, facing)
                                         : occupyMiniSlot(EnemyType::Rusher, pos, facing);
            if (idx < 0) break;
            ++spawned;
            ++living;
            ++s_.waves.total;
            ++s_.waves.left;
            SoldierInternal& intern = soldiers_[static_cast<std::size_t>(idx)];
            intern.ai = Ai::Combat;
            intern.urgent = true;
            intern.detection = 1.0f;
            intern.targetPlayer = safeSlot;
            intern.lastPos = openerPos;
            startCombat(static_cast<std::size_t>(idx), true);
        }
        refreshAllEnemySpeeds();
        if (spawned > 0) {
            const PlayerContextScope ctx(*this, safeSlot);
            if (!s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
                p_.clownSurvivorRem = 15.0f;
            }
        }
        break;
    }
    case MysteryOutcome::AggroMagnet: {
        const PlayerContextScope ctx(*this, safeSlot);
        s_.player.overdrive.aggroMagnetRemaining = std::max(od.aggroDuration, 1.0f);
        break;
    }
    case MysteryOutcome::SelfishDeal: {
        const MysteryOutcome weaponChoice =
            rng_.nextInt(2) == 0 ? MysteryOutcome::ForbiddenMinigun : MysteryOutcome::ForbiddenRpg;
        {
            const PlayerContextScope ctx(*this, safeSlot);
            equipOverdriveTempWeapon(weaponChoice == MysteryOutcome::ForbiddenMinigun
                                         ? OverdriveTempWeapon::ForbiddenMinigun
                                         : OverdriveTempWeapon::ForbiddenRpg,
                                     0.0f);
        }
        if (coopActive_) {
            const float flashDur = std::max(od.selfishFlashDuration, 0.25f);
            const float disruptDur = std::max(od.selfishHudDisruptDuration, 1.0f);
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (p == safeSlot || !slots_[static_cast<std::size_t>(p)].occupied) continue;
                const PlayerContextScope ctx(*this, p);
                if (s_.player.dead || s_.player.bledOut) continue;
                s_.hud.flashblind = std::max(s_.hud.flashblind, flashDur);
                s_.player.overdrive.hudDisruptRemaining = std::max(s_.player.overdrive.hudDisruptRemaining, disruptDur);
                emit(EventKind::PlayerFlashed, s_.player.pos, 1.0f);
                events_.back().player = static_cast<std::int8_t>(p);
            }
        }
        break;
    }
    case MysteryOutcome::PeaShooter: {
        const PlayerContextScope ctx(*this, safeSlot);
        equipOverdriveTempWeapon(OverdriveTempWeapon::PeaShooter, std::max(od.peaShooterDuration, 1.0f));
        break;
    }
    case MysteryOutcome::None:
        break;
    }

    refreshOverdriveTeammateVisuals();
}

WeaponValues Game::buildOverdriveTempWeaponValues(const Values& values, const PerkEffect& perk,
                                                  OverdriveTempWeapon kind) {
    WeaponValues rw{};
    if (kind == OverdriveTempWeapon::ForbiddenRpg) {
        rw = computeWeapon(values, Build{}, WeaponClass::Rpg);
        rw.magazine = 4;
        rw.fireRate = 110.0f;
        rw.setFixedFireMode(FIRE_MODE_SEMI);
        rw.selfDamageFactor *= 0.25f;
        rw.reloadTime *= 0.55f;
        rw.reloadEmpty *= 0.55f;
    } else if (kind == OverdriveTempWeapon::PeaShooter) {
        rw = computeWeapon(values, Build{}, WeaponClass::Pistol);
        rw.magazine = 1;
        rw.damage = 12.0f;
        rw.headFactor = 1.25f;
        rw.bodyFactor = 1.0f;
        rw.limbFactor = 0.85f;
        rw.recoilUp = 0.25f;
        rw.recoilSide = 0.15f;
        rw.cameraKick = 0.08f;
        rw.reloadTime = 0.65f;
        rw.reloadEmpty = 0.65f;
        rw.setFixedFireMode(FIRE_MODE_SEMI);
        rw.loudness = 0.25f;
    } else {
        rw = computeWeapon(values, Build{}, WeaponClass::Lmg);
    }
    rw.reloadTime *= perk.reloadFactor;
    rw.reloadEmpty *= perk.reloadFactor;
    rw.sprintToFire *= perk.sprintToFireFactor;
    return rw;
}

void Game::equipOverdriveTempWeapon(OverdriveTempWeapon kind, float durationSec) {
    if (!map_.waves || kind == OverdriveTempWeapon::None) return;
    if (s_.player.overdrive.tempWeapon != OverdriveTempWeapon::None) {
        restoreOverdriveTempWeapon();
    }
    if (p_.rouletteActive) {
        restoreWeaponRoulette();
    }
    if (p_.downedBackupPistolActive) {
        endDownedPistol();
    }

    const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int slot = std::clamp(s_.activeWeapon, 0, n - 1);
    const int oldShotNum = s_.weapon.shotNumber;
    const int oldShotNumLeft = s_.weapon.shotNumberLeft;

    p_.switchTarget = -1;
    p_.switchTime = 0.0f;
    p_.switchDuration = 0.0f;
    p_.switchSwapped = false;
    s_.player.swapRatio = 0.0f;
    s_.player.knifeEquipped = false;
    s_.player.knifeStabKind = 0;
    s_.player.adsRatio = 0.0f;
    s_.player.holdingBreath = false;
    p_.breathWant = false;
    p_.pumpTimer = -1.0f;
    p_.pumpReported = false;
    s_.weapon.pumpRatio = 0.0f;
    s_.weapon.reloading = false;
    s_.weapon.reloadRatio = 0.0f;
    s_.weapon.reloadTime = 0.0f;
    s_.weapon.chamberRatio = 0.0f;
    s_.weapon.akimboReloadMask = 0;
    p_.reloadRem = 0.0f;
    p_.reloadUnderbarrel = false;
    p_.shotTimer = p_.shotTimerLeft = 0.0f;
    p_.shotQueued = p_.shotQueuedLeft = 0;
    p_.shotInBurst = p_.shotInBurstLeft = 0;
    p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;

    s_.player.overdrive.tempWeapon = kind;
    s_.player.overdrive.tempWeaponRemaining = std::max(durationSec, 0.0f);

    if (kind == OverdriveTempWeapon::ForbiddenMinigun || kind == OverdriveTempWeapon::VexCannon) {
        p_.tempWepSaved = false;
        p_.forbiddenMinigunSpin = 0.0f;
        p_.forbiddenMinigunSpinning = false;
        p_.forbiddenMinigunSoundCooldown = 0.0f;
        p_.forbiddenMinigunShotTimer = 0.0f;
        p_.forbiddenMinigunShotCounter = 0;
        p_.vexCannonShotTimer = 0.0f;
        p_.vexCannonShotCounter = 0;
        if (kind == OverdriveTempWeapon::VexCannon) {
            p_.savedVexArmorMax = s_.player.armorMax;
            p_.vexArmorApplied = true;
            const float bonusArmor = std::max(values_->overdrive.vexModeArmor, 50.0f);
            s_.player.armorMax += bonusArmor;
            s_.player.armor = std::max(s_.player.armor, 0.0f) + bonusArmor;
        }
        syncWeaponState();
        updatePlayerBuffs();
        emit(EventKind::WeaponDraw, eye());
        refreshOverdriveTeammateVisuals();
        return;
    }

    p_.reloadCounterSlot[static_cast<std::size_t>(slot)] = p_.reloadCounter;
    syncWeaponState();

    p_.tempWepSaved = true;
    p_.tempWepSlot = slot;
    p_.savedTempWeapon = weapons_[static_cast<std::size_t>(slot)];
    p_.savedTempState = s_.weaponSlots[static_cast<std::size_t>(slot)];
    p_.savedTempKind = weapons_[static_cast<std::size_t>(slot)].weaponClass;
    p_.savedTempReloadCounter = p_.reloadCounterSlot[static_cast<std::size_t>(slot)];

    const WeaponValues rw = buildOverdriveTempWeaponValues(*values_, perk_, kind);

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
    updatePlayerBuffs();
    syncWeaponState();
    emit(EventKind::WeaponDraw, eye());
    refreshOverdriveTeammateVisuals();
}

void Game::restoreOverdriveTempWeapon() {
    OverdrivePlayerState& op = s_.player.overdrive;
    if (op.tempWeapon == OverdriveTempWeapon::None && !p_.tempWepSaved) return;

    if (p_.tempWepSaved) {
        const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int slot = std::clamp(p_.tempWepSlot, 0, n - 1);
        const int oldShotNum = s_.weapon.shotNumber;
        const int oldShotNumLeft = s_.weapon.shotNumberLeft;

        const bool keepRental = p_.loanWeaponActive && p_.rentalWeaponSlot == slot;
        const WeaponClass origKind = keepRental ? p_.loanWeaponKind : p_.savedTempKind;
        const Build& origBuild = keepRental ? p_.loanWeaponBuild : loadout_.buildOf(origKind);

        WeaponValues origW = computeWeapon(*values_, origBuild, origKind);
        origW.reloadTime *= perk_.reloadFactor;
        origW.reloadEmpty *= perk_.reloadFactor;
        origW.sprintToFire *= perk_.sprintToFireFactor;

        WeaponState origS = p_.savedTempState;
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
        p_.reloadCounterSlot[static_cast<std::size_t>(slot)] = p_.savedTempReloadCounter;

        if ((p_.downedBackupPistolActive || p_.downedAkimboDisabled) && slot == 1) {
            p_.savedSecondaryWeapon = origW;
            p_.savedSecondaryState = origS;
        } else {
            weapons_[static_cast<std::size_t>(slot)] = origW;
            s_.weaponSlots[static_cast<std::size_t>(slot)] = origS;
            if (s_.activeWeapon == slot) {
                weapon_ = origW;
                s_.weapon = origS;
                p_.reloadCounter = p_.savedTempReloadCounter;
                p_.reloadRem = 0.0f;
                p_.shotTimer = p_.shotTimerLeft = 0.0f;
                p_.shotQueued = p_.shotQueuedLeft = 0;
                p_.shotInBurst = p_.shotInBurstLeft = 0;
            }
        }
        p_.tempWepSaved = false;
        p_.tempWepSlot = 0;
        p_.savedTempWeapon = WeaponValues{};
        p_.savedTempState = WeaponState{};
        p_.savedTempReloadCounter = 0;
    }

    if (p_.vexArmorApplied) {
        s_.player.armorMax = p_.savedVexArmorMax;
        s_.player.armor = std::min(s_.player.armor, s_.player.armorMax);
        p_.vexArmorApplied = false;
        p_.savedVexArmorMax = 0.0f;
    }

    op.tempWeapon = OverdriveTempWeapon::None;
    op.tempWeaponRemaining = 0.0f;
    p_.forbiddenMinigunSpin = 0.0f;
    p_.forbiddenMinigunSpinning = false;
    p_.forbiddenMinigunSoundCooldown = 0.0f;
    p_.forbiddenMinigunShotTimer = 0.0f;
    p_.forbiddenMinigunShotCounter = 0;
    p_.vexCannonShotTimer = 0.0f;
    p_.vexCannonShotCounter = 0;

    updatePlayerBuffs();
    syncWeaponState();
    emit(EventKind::WeaponDraw, eye());
    refreshOverdriveTeammateVisuals();
}

void Game::restoreAllOverdriveTempWeapons(bool keepVexCannon) {
    auto shouldRestore = [&]() {
        if (keepVexCannon && s_.player.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon &&
            s_.player.overdrive.tempWeaponRemaining > 0.0f && !s_.player.dead && !s_.player.bledOut) {
            return false;
        }
        return true;
    };
    if (!coopActive_) {
        if (shouldRestore()) restoreOverdriveTempWeapon();
        return;
    }
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
        const PlayerContextScope ctx(*this, p);
        if (shouldRestore()) restoreOverdriveTempWeapon();
    }
}

bool Game::handleOverdriveTempWeapon(const Input& e) {
    if (s_.player.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon && !s_.player.ksJuggernaut.suitActive) {
        return handleVexCannon(e);
    }
    PlayerState& s = s_.player;
    if (s.overdrive.tempWeapon != OverdriveTempWeapon::ForbiddenMinigun || s.ksJuggernaut.suitActive) {
        return false;
    }

    WeaponState& ws = s_.weapon;
    const WeaponValues& w = weapon_;
    constexpr float ZOOM_TIME = 0.18f;
    constexpr float SPIN_SOUND_COOLDOWN = 0.35f;
    constexpr float SPINUP_SOUND_MAX_PREV = 0.85f;
    constexpr float SPINDOWN_SOUND_MIN_PREV = 0.25f;

    p_.sprinting = false;
    p_.sprintShotBuffer = DT;
    p_.breathWant = false;
    s.holdingBreath = false;
    s.knifeEquipped = false;
    const bool mortarZoom = s.mortarAiming && !s.dead && !s.downed && !s.bledOut && !s.mantling &&
                            s.stunRemaining <= 0.0f && s.sprintRatio < 0.5f;
    const bool minigunZoom = !s.mortarAiming && actionable() && s.sprintRatio <= 0.001f &&
                             !s.ksAirstrike.napalmAiming && !s.ksTurret.sentryPreview;
    const bool aiming = (e.buttons & BTN_AIM) != 0 && (mortarZoom || minigunZoom);
    s.adsRatio = approach(s.adsRatio, aiming ? 1.0f : 0.0f, DT / ZOOM_TIME);
    s.sprintRatio = std::max(s.sprintRatio - DT / 0.20f, 0.0f);
    ws.reloading = false;
    ws.reloadRatio = 0.0f;
    ws.pumpRatio = 0.0f;
    ws.bipodDeployed = false;
    ws.bipodRatio = approach(ws.bipodRatio, 0.0f, DT / 0.18f);
    ws.laserOn = false;
    ws.muzzleFlash = std::max(ws.muzzleFlash - DT / 0.05f, 0.0f);
    ws.muzzleFlashLeft = std::max(ws.muzzleFlashLeft - DT / 0.05f, 0.0f);
    p_.shotQueued = 0;
    p_.shotQueuedLeft = 0;
    p_.pumpTimer = -1.0f;

    stepRecoilRecovery(std::max(w.recoilRecovery, 4.0f), std::max(w.recoilSpeed, 8.0f), true, true);
    if (s.breathExhausted > 0.0f) s.breathExhausted = std::max(s.breathExhausted - DT, 0.0f);
    else s.breath = std::min(s.breath + DT / BREATH_RECOVERY, 1.0f);

    p_.forbiddenMinigunSoundCooldown = std::max(p_.forbiddenMinigunSoundCooldown - DT, 0.0f);
    const bool trigger = (e.buttons & BTN_FIRE) != 0;
    const bool wants = trigger && actionable() && s.sprintRatio <= 0.001f && !s.ksAirstrike.napalmAiming;
    const float prevSpin = p_.forbiddenMinigunSpin;
    if (wants) p_.forbiddenMinigunSpin = std::min(p_.forbiddenMinigunSpin + DT / 0.35f, 1.0f);
    else p_.forbiddenMinigunSpin = std::max(p_.forbiddenMinigunSpin - DT / 0.45f, 0.0f);

    const Vec3 look = lookDirection(s.yaw, s.pitch);
    const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
    const Vec3 muzz = eye() + look * 0.95f + right * 0.14f + Vec3{0.0f, -0.32f, 0.0f};
    if (wants && !p_.forbiddenMinigunSpinning) {
        p_.forbiddenMinigunSpinning = true;
        if (prevSpin < SPINUP_SOUND_MAX_PREV && p_.forbiddenMinigunSoundCooldown <= 0.0f) {
            p_.forbiddenMinigunSoundCooldown = SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpinup, muzz, prevSpin);
        }
    } else if (!wants && p_.forbiddenMinigunSpinning) {
        p_.forbiddenMinigunSpinning = false;
        if (prevSpin > SPINDOWN_SOUND_MIN_PREV && p_.forbiddenMinigunSoundCooldown <= 0.0f) {
            p_.forbiddenMinigunSoundCooldown = SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpindown, muzz, std::max(prevSpin, 0.05f));
        }
    }

    if (wants && p_.forbiddenMinigunSpin >= 1.0f) {
        constexpr float FIRE_RPM = 900.0f;
        const float interval = 60.0f / FIRE_RPM;
        p_.forbiddenMinigunShotTimer -= DT;
        while (p_.forbiddenMinigunShotTimer <= 0.0f) {
            const float offset = std::clamp(p_.forbiddenMinigunShotTimer + DT, 0.0f, DT);
            const SourceScope source(source_, {KillSource::Other, -1});
            p_.hitInShot = false;
            const float spread = degToRad(1.9f) * std::sqrt(rng_.unit());
            const float around = 2.0f * PI * rng_.unit();
            const float yaw = s.yaw + s.recoilYaw + spread * std::cos(around);
            const float pitch = std::clamp(s.pitch + s.recoilPitch + spread * std::sin(around), -MAX_PITCH, MAX_PITCH);
            const Vec3 dir = lookDirection(yaw, pitch);

            BulletValues b;
            b.damage = 55.0f;
            b.headFactor = 1.5f;
            b.bodyFactor = 1.0f;
            b.limbFactor = 0.85f;
            b.rangeFull = 45.0f;
            b.rangeMin = 90.0f;
            b.damageMinFactor = 0.65f;
            b.penetration = 0.0f;
            b.ammoApplies = false;
            const Vec3 end = traceBullet(eye(), dir, b, offset);

            // Explosive HE rounds: trigger a compact 2.4 m AoE blast on impact without friendly self-damage.
            const std::size_t evBefore = events_.size();
            const bool prevDirect = explosionDirect_;
            explosionDirect_ = false;
            explode(end + Vec3{0.0f, 0.08f, 0.0f}, 2.4f, 45.0f, 0.0f, false);
            explosionDirect_ = prevDirect;
            for (std::size_t k = evBefore; k < events_.size(); ++k) {
                if (events_[k].kind == EventKind::Explosion) {
                    events_[k].value = EXPLOSION_FORBIDDEN_MINIGUN;
                    break;
                }
            }

            ++p_.forbiddenMinigunShotCounter;
            ++ws.shotNumber;
            ws.muzzleFlash = 1.0f;
            const Vec3 shotMuzz = eye() + dir * 0.95f + right * 0.14f + Vec3{0.0f, -0.32f, 0.0f};
            if ((p_.forbiddenMinigunShotCounter % 2) == 0) {
                s_.tracers.push_back({shotMuzz, end, 0.0f, true});
            }
            s_.view.weaponKick = std::min(s_.view.weaponKick + 0.30f, 0.9f);
            s_.view.cameraKick = std::min(s_.view.cameraKick + 0.06f, 0.28f);
            s_.view.cameraRoll += ((p_.forbiddenMinigunShotCounter & 1) ? 0.08f : -0.08f);
            emit(EventKind::MinigunShot, shotMuzz, 1.0f, offset);
            events_.back().direction = dir;
            sound(s.pos, values_->perception.hearRangeShot, true);

            p_.forbiddenMinigunShotTimer += interval;
        }
    } else {
        p_.forbiddenMinigunShotTimer = 0.0f;
    }

    syncWeaponState();
    return true;
}

bool Game::handleOverdriveTempWeaponClientPrediction(const Input& e) {
    if (s_.player.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon && !s_.player.ksJuggernaut.suitActive) {
        return handleVexCannonClientPrediction(e);
    }
    PlayerState& s = s_.player;
    if (s.overdrive.tempWeapon != OverdriveTempWeapon::ForbiddenMinigun || s.ksJuggernaut.suitActive) {
        return false;
    }

    constexpr float ZOOM_TIME = 0.18f;
    constexpr float SPIN_SOUND_COOLDOWN = 0.35f;
    constexpr float SPINUP_SOUND_MAX_PREV = 0.85f;
    constexpr float SPINDOWN_SOUND_MIN_PREV = 0.25f;

    WeaponState& ws = s_.weapon;
    p_.sprinting = false;
    p_.sprintShotBuffer = DT;
    p_.breathWant = false;
    s.holdingBreath = false;
    s.knifeEquipped = false;
    const bool mortarZoom = s.mortarAiming && !s.dead && !s.downed && !s.bledOut && !s.mantling &&
                            s.stunRemaining <= 0.0f && s.sprintRatio < 0.5f;
    const bool minigunZoom = !s.mortarAiming && actionable() && s.sprintRatio <= 0.001f &&
                             !s.ksAirstrike.napalmAiming && !s.ksTurret.sentryPreview;
    const bool aiming = (e.buttons & BTN_AIM) != 0 && (mortarZoom || minigunZoom);
    s.adsRatio = approach(s.adsRatio, aiming ? 1.0f : 0.0f, DT / ZOOM_TIME);
    s.sprintRatio = std::max(s.sprintRatio - DT / 0.20f, 0.0f);
    ws.reloading = false;
    ws.reloadRatio = 0.0f;
    ws.muzzleFlash = std::max(ws.muzzleFlash - DT / 0.05f, 0.0f);

    p_.forbiddenMinigunSoundCooldown = std::max(p_.forbiddenMinigunSoundCooldown - DT, 0.0f);
    const bool wants = (e.buttons & BTN_FIRE) != 0 && actionable() && s.sprintRatio <= 0.001f &&
                       !s.ksAirstrike.napalmAiming;
    const float prevSpin = p_.forbiddenMinigunSpin;
    if (wants) p_.forbiddenMinigunSpin = std::min(p_.forbiddenMinigunSpin + DT / 0.35f, 1.0f);
    else p_.forbiddenMinigunSpin = std::max(p_.forbiddenMinigunSpin - DT / 0.45f, 0.0f);

    const Vec3 look = lookDirection(s.yaw, s.pitch);
    const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
    const Vec3 muzz = eye() + look * 0.95f + right * 0.14f + Vec3{0.0f, -0.32f, 0.0f};
    if (wants && !p_.forbiddenMinigunSpinning) {
        p_.forbiddenMinigunSpinning = true;
        if (prevSpin < SPINUP_SOUND_MAX_PREV && p_.forbiddenMinigunSoundCooldown <= 0.0f) {
            p_.forbiddenMinigunSoundCooldown = SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpinup, muzz, prevSpin);
        }
    } else if (!wants && p_.forbiddenMinigunSpinning) {
        p_.forbiddenMinigunSpinning = false;
        if (prevSpin > SPINDOWN_SOUND_MIN_PREV && p_.forbiddenMinigunSoundCooldown <= 0.0f) {
            p_.forbiddenMinigunSoundCooldown = SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpindown, muzz, std::max(prevSpin, 0.05f));
        }
    }

    if (wants && p_.forbiddenMinigunSpin >= 1.0f) {
        const float interval = 60.0f / 900.0f;
        p_.forbiddenMinigunShotTimer -= DT;
        while (p_.forbiddenMinigunShotTimer <= 0.0f) {
            const float offset = std::clamp(p_.forbiddenMinigunShotTimer + DT, 0.0f, DT);
            ++p_.forbiddenMinigunShotCounter;
            ws.muzzleFlash = 1.0f;
            s_.view.weaponKick = std::min(s_.view.weaponKick + 0.30f, 0.9f);
            s_.view.cameraKick = std::min(s_.view.cameraKick + 0.06f, 0.28f);
            s_.view.cameraRoll += ((p_.forbiddenMinigunShotCounter & 1) ? 0.08f : -0.08f);
            emit(EventKind::MinigunShot, muzz, 1.0f, offset);
            events_.back().direction = look;
            p_.forbiddenMinigunShotTimer += interval;
        }
    } else {
        p_.forbiddenMinigunShotTimer = 0.0f;
    }
    return true;
}

int Game::activeAggroMagnetSlot() const {
    if (!coopActive_ || !map_.waves || s_.overdrive.evacActive) return -1;
    int best = -1;
    float bestRem = 0.0f;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (!isPlayerTargetable(p)) continue;
        const PlayerState& ps = (p == activePlayer_) ? s_.player : slots_[static_cast<std::size_t>(p)].player;
        if (ps.overdrive.aggroMagnetRemaining > bestRem) {
            bestRem = ps.overdrive.aggroMagnetRemaining;
            best = p;
        }
    }
    return best;
}

void Game::updateMysteryCrateWorldTick() {
    OverdriveWorldState& ow = s_.overdrive;
    if (!map_.waves || s_.waves.phase != WavePhase::Combat || ow.evacActive || wavesPaused_) return;

    if (crateScheduledForWave_ && !ow.crateActive && !bossAnnouncementActive_ && s_.waves.left > 0) {
        crateSpawnTimer_ -= DT;
        if (crateSpawnTimer_ <= 0.0f) {
            crateScheduledForWave_ = false;
            spawnMysteryCrate(chooseMysteryCratePos());
        }
    }

    if (!ow.crateActive || !ow.crateOpening) return;

    const float totalDur = std::max(values_->overdrive.crateRouletteDuration, 0.25f);
    ow.crateRouletteRemaining = std::max(ow.crateRouletteRemaining - DT, 0.0f);
    const float elapsed = std::max(totalDur - ow.crateRouletteRemaining, 0.0f);
    while (crateRouletteTickIdx_ < 7 && elapsed >= static_cast<float>(crateRouletteTickIdx_ + 1) * (totalDur / 8.0f)) {
        ++crateRouletteTickIdx_;
        emit(EventKind::MysteryCrateTick, ow.cratePos, 1.0f);
        events_.back().value = crateRouletteTickIdx_;
        if (coopActive_) events_.back().player = -1;
    }

    if (ow.crateRouletteRemaining <= 0.0f) {
        const MysteryOutcome outcome = rollMysteryOutcome();
        const int opener = coopActive_ ? firstValidCoopSlot(slots_, ow.crateOpener) : 0;
        ow.crateOutcome = outcome;
        ow.crateActive = false;
        ow.crateOpening = false;
        crateForcedGroup_ = 0;
        crateForcedOutcome_ = MysteryOutcome::None;

        emit(EventKind::MysteryCrateResult, ow.cratePos, 1.0f);
        events_.back().value = static_cast<int>(outcome);
        events_.back().player = static_cast<std::int8_t>(opener);
        applyMysteryOutcome(opener, outcome);
    }
}

void Game::sandboxSpawnMysteryCrate(int forcedGroup, MysteryOutcome forcedOutcome) {
    if (!map_.waves || map_.fortress) return;
    s_.overdrive.active = true;
    crateForcedGroup_ = std::clamp(forcedGroup, 0, 2);
    crateForcedOutcome_ = forcedOutcome;
    crateScheduledForWave_ = false;

    const Vec3 fwd{std::sin(s_.player.yaw), 0.0f, std::cos(s_.player.yaw)};
    Vec3 pos = s_.player.pos + fwd * 3.8f;
    if (nav_.ready()) {
        if (const auto snapped = nav_.nearestPoint(pos, 3.0f, false, false)) {
            pos = *snapped;
        }
    }
    const RayHit ground = physics_.raycast(pos + Vec3{0.0f, 2.0f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 6.0f);
    if (ground.hit) pos.y = ground.pos.y;
    spawnMysteryCrate(pos);
}

void Game::sandboxEquipTempWeapon(OverdriveTempWeapon w) {
    if (!map_.waves || map_.fortress) return;
    s_.overdrive.active = true;
    const float dur = (w == OverdriveTempWeapon::PeaShooter) ? std::max(values_->overdrive.peaShooterDuration, 1.0f)
                                                            : 0.0f;
    equipOverdriveTempWeapon(w, dur);
}

} // namespace milly
