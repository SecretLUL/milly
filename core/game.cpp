#include "core/game.h"

#include "core/checksum.h"
#include "core/game_helpers.h"
#include "core/net_bytes.h"
#include "core/net.h"
#include "core/tick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace milly {

using namespace game_helpers;

namespace {

constexpr float JUMP_BUFFER = 0.12f; // how long a jump button press remains buffered
constexpr float LEDGE_GRACE = 0.10f; // how long after leaving a ledge one can still jump

} // namespace

Game::Game(Map map, std::shared_ptr<const Values> values, std::uint64_t seed, Build build)
    : Game(std::move(map), std::move(values), seed, loadoutWith(build)) {}

Game::Game(Map map, std::shared_ptr<const Values> values, std::uint64_t seed, const Loadout& loadout)
    : map_(std::move(map)), values_(std::move(values)), loadout_(loadout), rng_(seed), pvpSeed_(seed),
      fortressSeed_(seed) {
    sanitize(loadout_, *values_);
    computeWeapons();
    physics_.buildMap(map_.blocks);
    s_.player.lethalKind = static_cast<std::uint8_t>(loadout_.lethal);
    s_.player.fieldKind = static_cast<std::uint8_t>(loadout_.field);
    s_.player.tacticalKind = tacticalToGrenadeKind(loadout_.effectiveTactical());

    const PlayerValues& pv = values_->player;
    physics_.createCharacter({pv.radius, pv.standHeight, pv.crouchHeight}, map_.playerSpawn);
    s_.player.pos = map_.playerSpawn;
    s_.player.yaw = map_.playerSpawnYaw;
    s_.player.eyeHeight = pv.standEyeHeight;
    s_.player.health = s_.player.healthMax = pv.maxHealth;
    refillWeapon();
    p_.prevYaw = s_.player.yaw;

    // On the firing range dummies stand still; otherwise soldiers patrol their routes.
    const int count = !map_.dummies.empty() ? static_cast<int>(map_.dummies.size())
                                            : (map_.patrols.empty() ? 0 : values_->soldier.count);
    soldiers_.resize(static_cast<std::size_t>(count));
    s_.soldiers.resize(static_cast<std::size_t>(count));
    for (std::size_t i = 0; i < soldiers_.size(); ++i) placeSoldier(i, true);
    // Wave mode (M3): navigation paths, cover, barrels, equipment, prep time.
    if (map_.waves) {
        prepareWaves();
        if (map_.fortress) initFortressSectors();
    }
}

// Can the player shoot and aim? Not while mantling, wielding a knife,
// holding a grenade, or inserting an armor plate.
bool Game::actionable() const {
    const PlayerState& p = s_.player;
    return !p.dead && !p.downed && !p.bledOut && !p.mantling && p_.knifeTime < 0.0f && p.grenadeInHand == 0 &&
           p.plateRatio <= 0.0f && p.revivingRatio <= 0.0f && p_.equipmentCooldown <= 0.0f && p_.switchTarget < 0 &&
           !p.mortarAiming && p.stunRemaining <= 0.0f;
}

void Game::emit(EventKind type, Vec3 pos, float strength, float delay) {
    Event ev{type, pos, strength, delay, static_cast<std::uint8_t>(weapon_.weaponClass)};
    ev.player = static_cast<std::int8_t>(activePlayer_);
    events_.push_back(ev);
}

void Game::emitImpact(EventKind type, Vec3 pos, Vec3 normal, Vec3 dir, float strength, float delay) {
    emit(type, pos, strength, delay);
    events_.back().normal = normal;
    events_.back().direction = dir;
}

const Build& Game::buildAtSlot(int slot) const {
    const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int idx = std::clamp(slot, 0, n - 1);
    if ((s_.player.overdrive.tempWeapon == OverdriveTempWeapon::PeaShooter ||
         s_.player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg) &&
        p_.tempWepSaved && idx == std::clamp(p_.tempWepSlot, 0, n - 1)) {
        static const Build EMPTY_BUILD{};
        return EMPTY_BUILD;
    }
    if (p_.rouletteActive && idx == std::clamp(p_.rouletteSlot, 0, n - 1)) {
        return p_.rouletteWeaponBuild;
    }
    if (p_.downedBackupPistolActive && idx == 1) {
        static const Build EMPTY_BUILD{};
        return EMPTY_BUILD;
    }
    if (p_.downedAkimboDisabled && idx == 1) {
        return p_.downedSingleBuild;
    }
    if (p_.loanWeaponActive && idx == std::clamp(p_.rentalWeaponSlot, 0, n - 1)) {
        return p_.loanWeaponBuild;
    }
    return loadout_.buildOf(weapons_[static_cast<std::size_t>(idx)].weaponClass);
}

const Build& Game::build() const {
    return buildAtSlot(s_.activeWeapon);
}

// Computes all loadout weapons (base weapon + attachments) and tracks whether the 3rd slot is active.
void Game::computeWeapons() {
    perk_ = computePerkEffect(*values_, loadout_);
    s_.weaponCount = perk_.thirdWeaponSlot ? 3 : 2;
    s_.activeWeapon = std::clamp(s_.activeWeapon, 0, s_.weaponCount - 1);
    for (int slot = 0; slot < MAX_WEAPON_SLOTS; ++slot) {
        const WeaponClass wc = loadout_.weaponInSlot(slot);
        WeaponValues& w = weapons_[static_cast<std::size_t>(slot)];
        w = computeWeapon(*values_, loadout_.buildOf(wc), wc);
        // Perks (M4b): "Fast Hands" and "Sprint Reflex" apply to every weapon.
        w.reloadTime *= perk_.reloadFactor;
        w.reloadEmpty *= perk_.reloadFactor;
        w.sprintToFire *= perk_.sprintToFireFactor;
    }
    if (map_.fortress) applyOverclockToWeapons();
    weapon_ = weapons_[static_cast<std::size_t>(s_.activeWeapon)];
}

void Game::syncWeaponState() {
    const int n = std::clamp(s_.weaponCount, 2, STATE_WEAPON_SLOTS);
    const int act = std::clamp(s_.activeWeapon, 0, n - 1);
    s_.weaponSlots[static_cast<std::size_t>(act)] = s_.weapon;
    s_.stowedWeapon = s_.weaponSlots[static_cast<std::size_t>((act + 1) % n)];
}

Vec3 Game::eye() const {
    return s_.player.pos + Vec3{0.0f, s_.player.eyeHeight, 0.0f};
}

int Game::livingSoldiers() const {
    int count = 0;
    for (const SoldierState& s : s_.soldiers) count += s.alive ? 1 : 0;
    return count;
}

void Game::setValues(std::shared_ptr<const Values> values) {
    const Values oldValues = *values_;
    const PlayerValues& oldPv = oldValues.player;
    values_ = std::move(values);
    const PlayerValues& newPv = values_->player;
    // If body dimensions changed, recreate the player capsule.
    if (oldPv.radius != newPv.radius || oldPv.standHeight != newPv.standHeight ||
        oldPv.crouchHeight != newPv.crouchHeight) {
        physics_.createCharacter({newPv.radius, newPv.standHeight, newPv.crouchHeight}, s_.player.pos);
    }
    // Recompute weapons with new values; builds (including any active rental weapon) remain intact.
    sanitize(loadout_, *values_);
    computeWeapons();
    if (p_.loanWeaponActive) {
        const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int lp = std::clamp(p_.rentalWeaponSlot, 0, n - 1);
        WeaponValues savedW = computeWeapon(*values_, loadout_.buildOf(p_.savedLoanKind), p_.savedLoanKind);
        savedW.reloadTime *= perk_.reloadFactor;
        savedW.reloadEmpty *= perk_.reloadFactor;
        savedW.sprintToFire *= perk_.sprintToFireFactor;
        p_.savedLoanWeapon = savedW;

        sanitize(p_.loanWeaponBuild, *values_, p_.loanWeaponKind);
        WeaponValues loanW = computeWeapon(*values_, p_.loanWeaponBuild, p_.loanWeaponKind);
        loanW.reloadTime *= perk_.reloadFactor;
        loanW.reloadEmpty *= perk_.reloadFactor;
        loanW.sprintToFire *= perk_.sprintToFireFactor;
        if ((p_.downedBackupPistolActive || p_.downedAkimboDisabled) && lp == 1) {
            p_.savedSecondaryWeapon = loanW;
        } else {
            weapons_[static_cast<std::size_t>(lp)] = loanW;
        }
    }
    if (p_.rouletteActive) {
        const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int rp = std::clamp(p_.rouletteSlot, 0, n - 1);
        sanitize(p_.rouletteWeaponBuild, *values_, p_.rouletteWeaponKind);
        WeaponValues rw = computeWeapon(*values_, p_.rouletteWeaponBuild, p_.rouletteWeaponKind);
        rw.reloadTime *= perk_.reloadFactor;
        rw.reloadEmpty *= perk_.reloadFactor;
        rw.sprintToFire *= perk_.sprintToFireFactor;
        if ((p_.downedBackupPistolActive || p_.downedAkimboDisabled) && rp == 1) {
            p_.savedSecondaryWeapon = rw;
        } else {
            weapons_[static_cast<std::size_t>(rp)] = rw;
        }
    }
    if (p_.tempWepSaved &&
        (s_.player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg ||
         s_.player.overdrive.tempWeapon == OverdriveTempWeapon::PeaShooter)) {
        const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int tp = std::clamp(p_.tempWepSlot, 0, n - 1);
        const bool keepRental = p_.loanWeaponActive && p_.rentalWeaponSlot == tp;
        const WeaponClass origKind = keepRental ? p_.loanWeaponKind : p_.savedTempKind;
        const Build& origBuild = keepRental ? p_.loanWeaponBuild : loadout_.buildOf(origKind);
        WeaponValues savedW = computeWeapon(*values_, origBuild, origKind);
        savedW.reloadTime *= perk_.reloadFactor;
        savedW.reloadEmpty *= perk_.reloadFactor;
        savedW.sprintToFire *= perk_.sprintToFireFactor;
        p_.savedTempWeapon = savedW;

        const WeaponValues tw = buildOverdriveTempWeaponValues(*values_, perk_, s_.player.overdrive.tempWeapon);
        if ((p_.downedBackupPistolActive || p_.downedAkimboDisabled) && tp == 1) {
            p_.savedSecondaryWeapon = tw;
        } else {
            weapons_[static_cast<std::size_t>(tp)] = tw;
        }
    }
    if (p_.downedBackupPistolActive) {
        if (!p_.loanWeaponActive || std::clamp(p_.rentalWeaponSlot, 0, MAX_WEAPON_SLOTS - 1) != 1) {
            p_.savedSecondaryWeapon = weapons_[1];
        }
        WeaponValues glock = computeWeapon(*values_, Build{}, WeaponClass::Pistol);
        glock.reloadTime *= perk_.reloadFactor;
        glock.reloadEmpty *= perk_.reloadFactor;
        glock.sprintToFire *= perk_.sprintToFireFactor;
        weapons_[1] = glock;
    } else if (p_.downedAkimboDisabled) {
        if (!p_.loanWeaponActive || std::clamp(p_.rentalWeaponSlot, 0, MAX_WEAPON_SLOTS - 1) != 1) {
            p_.savedSecondaryWeapon = weapons_[1];
        }
        const WeaponClass wc = p_.savedSecondaryWeapon.weaponClass;
        sanitize(p_.downedSingleBuild, *values_, wc);
        WeaponValues singleW = computeWeapon(*values_, p_.downedSingleBuild, wc);
        singleW.reloadTime *= perk_.reloadFactor;
        singleW.reloadEmpty *= perk_.reloadFactor;
        singleW.sprintToFire *= perk_.sprintToFireFactor;
        singleW.akimbo = false;
        weapons_[1] = singleW;
    }
    weapon_ = weapons_[static_cast<std::size_t>(std::clamp(s_.activeWeapon, 0, MAX_WEAPON_SLOTS - 1))];
    for (int slot = 0; slot < MAX_WEAPON_SLOTS; ++slot) {
        WeaponState& ws = s_.weaponSlots[static_cast<std::size_t>(slot)];
        const WeaponValues& wv = weapons_[static_cast<std::size_t>(slot)];
        const WeaponState newFull = fullWeapon(slot);
        ws.akimbo = wv.akimbo;
        ws.magazine = wv.magazine;
        ws.ammo = std::min(ws.ammo, wv.magazine);
        ws.ammoLeft = wv.akimbo ? std::min(ws.ammoLeft, wv.magazine) : 0;
        if (!wv.akimbo) {
            ws.muzzleFlashLeft = 0.0f;
            ws.akimboReloadMask = 0;
        }
        if (ws.reserveMax >= 0 && newFull.reserveMax >= 0) {
            const int delta = newFull.reserveMax - ws.reserveMax;
            ws.reserveMax = newFull.reserveMax;
            if (ws.reserve >= 0) ws.reserve = std::clamp(ws.reserve + (delta > 0 ? delta : 0), 0, ws.reserveMax);
        }
        ws.underbarrelKind = newFull.underbarrelKind;
        ws.underbarrelMag = newFull.underbarrelMag;
        ws.underbarrelAmmo = std::min(ws.underbarrelAmmo, ws.underbarrelMag);
        if (newFull.underbarrelReserveMax >= 0) {
            const int ubDelta = newFull.underbarrelReserveMax - ws.underbarrelReserveMax;
            ws.underbarrelReserveMax = newFull.underbarrelReserveMax;
            if (ws.underbarrelReserve >= 0) {
                ws.underbarrelReserve =
                    std::clamp(ws.underbarrelReserve + (ubDelta > 0 ? ubDelta : 0), 0, ws.underbarrelReserveMax);
            }
        }
    }
    const int actSlot = std::clamp(s_.activeWeapon, 0, MAX_WEAPON_SLOTS - 1);
    const WeaponState& actFull = s_.weaponSlots[static_cast<std::size_t>(actSlot)];
    s_.weapon.akimbo = weapon_.akimbo;
    s_.weapon.magazine = weapon_.magazine;
    s_.weapon.ammo = std::min(s_.weapon.ammo, weapon_.magazine);
    s_.weapon.ammoLeft = weapon_.akimbo ? std::min(s_.weapon.ammoLeft, weapon_.magazine) : 0;
    if (!weapon_.akimbo) {
        s_.weapon.muzzleFlashLeft = 0.0f;
        s_.weapon.akimboReloadMask = 0;
    }
    if (actFull.reserveMax >= 0) {
        const int delta = actFull.reserveMax - s_.weapon.reserveMax;
        s_.weapon.reserveMax = actFull.reserveMax;
        if (s_.weapon.reserve >= 0) {
            s_.weapon.reserve = std::clamp(s_.weapon.reserve + (delta > 0 ? delta : 0), 0, s_.weapon.reserveMax);
        }
    }
    s_.weapon.underbarrelKind = static_cast<int>(weapon_.underbarrel);
    s_.weapon.underbarrelMag = underbarrelMag();
    s_.weapon.underbarrelAmmo = std::min(s_.weapon.underbarrelAmmo, s_.weapon.underbarrelMag);
    if (actFull.underbarrelReserveMax >= 0) {
        s_.weapon.underbarrelReserveMax = actFull.underbarrelReserveMax;
        if (s_.weapon.underbarrelReserve >= 0) {
            s_.weapon.underbarrelReserve = std::min(s_.weapon.underbarrelReserve, s_.weapon.underbarrelReserveMax);
        }
    }
    syncWeaponState();

    // Live-reload active enemies (e.g. Juggernaut HP / helmet edited in config/enemies.toml).
    auto enemyBaseHp = [](const Values& v, EnemyType t) -> float {
        switch (t) {
        case EnemyType::Soldier: return v.soldier.health;
        case EnemyType::Rusher: return v.rusher.health;
        case EnemyType::Armored: return v.armored.health;
        case EnemyType::Juggernaut: return v.juggernaut.health;
        case EnemyType::Infiltrator: return v.infiltrator.health;
        case EnemyType::Grenadier: return v.grenadier.health;
        case EnemyType::Sniper: return v.sniperEnemy.health;
        case EnemyType::Bomber: return v.bomber.health;
        case EnemyType::Shieldbearer: return v.shieldbearer.health;
        case EnemyType::Pyro: return v.pyro.health;
        case EnemyType::Phantom: return v.phantom.health;
        case EnemyType::Technician: return v.technician.health;
        case EnemyType::CommanderVex: return v.commanderVex.health;
        case EnemyType::K9: return v.k9.health;
        }
        return 0.0f;
    };
    const std::size_t nSoldiers = std::min(s_.soldiers.size(), soldiers_.size());
    for (std::size_t i = 0; i < nSoldiers; ++i) {
        SoldierState& g = s_.soldiers[i];
        SoldierInternal& intern = soldiers_[i];
        if (!g.alive || g.dummy || intern.free) continue;
        const float oldHp = enemyBaseHp(oldValues, g.type);
        const float newHp = enemyBaseHp(*values_, g.type);
        if (oldHp > 0.0f && newHp > 0.0f && std::fabs(newHp - oldHp) > 1.0e-4f) {
            const float ratio = newHp / oldHp;
            g.health *= ratio;
            g.maxHealth = std::max(g.maxHealth * ratio, g.health);
            intern.maxHealth = g.maxHealth;
            if (g.type == EnemyType::CommanderVex && s_.vex.active && s_.vex.soldierIndex == static_cast<int>(i)) {
                s_.vex.health = g.health;
                s_.vex.healthMax = g.maxHealth;
            }
        }
        if (g.type == EnemyType::Armored || g.type == EnemyType::Juggernaut) {
            const float oldH = g.type == EnemyType::Juggernaut ? oldValues.juggernaut.helmet : oldValues.armored.helmet;
            const float newH = g.type == EnemyType::Juggernaut ? values_->juggernaut.helmet : values_->armored.helmet;
            if (std::fabs(newH - oldH) > 1.0e-4f) {
                if (newH <= 0.0f) {
                    g.helmet = false;
                    intern.helmetRem = 0.0f;
                    intern.helmetMax = 0.0f;
                    g.helmetHpFraction = 0.0f;
                } else if (g.helmet) {
                    const float r = intern.helmetMax > 0.0f ? std::clamp(intern.helmetRem / intern.helmetMax, 0.0f, 1.0f) : 1.0f;
                    intern.helmetMax = newH * (g.mini ? 0.5f : 1.0f);
                    intern.helmetRem = intern.helmetMax * r;
                    g.helmetHpFraction = r;
                }
            }
        } else if (g.type == EnemyType::Pyro && g.tankIntact) {
            const float oldT = oldValues.pyro.tankHp;
            const float newT = values_->pyro.tankHp;
            if (oldT > 0.0f && newT > 0.0f && std::fabs(newT - oldT) > 1.0e-4f) {
                intern.tankRem *= (newT / oldT);
            }
        } else if (g.type == EnemyType::Technician && g.droneActive) {
            const float oldD = oldValues.technician.droneHp;
            const float newD = values_->technician.droneHp;
            if (oldD > 0.0f && newD > 0.0f && std::fabs(newD - oldD) > 1.0e-4f) {
                intern.droneRem *= (newD / oldD);
                g.droneHpFraction = std::clamp(intern.droneRem / std::max(newD, 1.0f), 0.0f, 1.0f);
            }
        }
    }
}

void Game::teleportPlayer(Vec3 pos, float yaw) {
    physics_.teleportCharacter(pos);
    s_.player.pos = pos;
    s_.player.yaw = yaw;
    s_.player.vel = {};
    s_.player.moving = {};
    s_.player.mantling = false;
    s_.player.sliding = false;
    p_.slideTime = p_.slideEntrySpeed = p_.slidePeakSpeed = 0.0f;
    p_.recoilTargetYaw = p_.recoilTargetPitch = 0.0f;
    p_.recoilCarryYaw = p_.recoilCarryPitch = 0.0f;
    s_.player.recoilYaw = s_.player.recoilPitch = 0.0f;
    p_.prevYaw = yaw;
}

void Game::setHardcore(bool on) {
    s_.waves.hardcore = on;
    const float hpFactor = on ? values_->hardcore.playerHpFactor : 1.0f;
    const float armorFactor = on ? values_->hardcore.playerArmorFactor : 1.0f;
    auto adjustPlayer = [&](PlayerState& p, const PerkEffect& pk) {
        p.healthMax = std::max(values_->player.maxHealth * hpFactor, 1.0f);
        p.health = std::min(p.health, p.healthMax);
        if (s_.waves.phase == WavePhase::Prep || s_.waves.phase == WavePhase::Off) {
            p.health = p.healthMax;
        }
        if (map_.waves) {
            const ArmorValues& a = values_->armor;
            p.armorMax = static_cast<float>(a.plates + pk.vestPlates) * a.pointsPerPlate * armorFactor;
            p.armor = std::min(p.armor, p.armorMax);
            if (s_.waves.phase == WavePhase::Prep) p.armor = p.armorMax;
        }
    };
    if (coopActive_) {
        for (PlayerSlot& sl : slots_) {
            if (sl.occupied) adjustPlayer(sl.player, sl.perk);
        }
    }
    adjustPlayer(s_.player, perk_);
}

void Game::step(const Input& input) {
    events_.clear();
    progress_.clear();
    sounds_.clear();
    ++simTick_;

    if (map_.waves && s_.waves.phase == WavePhase::End) {
        // On solo player death, still tick down restartRemaining so the 0.7 s death camera collapse
        // completes and the Results screen opens cleanly; freeze all other gameplay simulation.
        if (s_.player.dead && s_.player.restartRemaining > 0.0f) {
            s_.player.restartRemaining = std::max(s_.player.restartRemaining - DT, 0.0f);
        }
        return;
    }

    // Tracers are only visible for a few ticks.
    for (Tracer& tracer : s_.tracers) tracer.age += DT;
    std::erase_if(s_.tracers, [](const Tracer& tracer) { return tracer.age > 0.07f; });

    for (Explosion& explosion : s_.explosions) explosion.age += DT;
    std::erase_if(s_.explosions, [](const Explosion& explosion) { return explosion.age > 0.6f; });

    movePlayer(input);
    handleWaveRisk(input, 0);
    if (!map_.fortress) handleOverdriveInput(input, 0);
    if (map_.fortress) handleFortressInput(input, 0);
    updateInteractHint();
    if ((input.buttons & BTN_PLATE) == 0) p_.ePlateLock = false;
    Input inEquip = input;
    Input inEvents = input;
    if (s_.player.interactKind == 3) {
        inEquip.buttons &= ~BTN_PLATE;
        if ((input.buttons & BTN_PLATE) != 0) p_.ePlateLock = true;
    } else if (tryInteractE(input)) {
        inEquip.buttons &= ~BTN_PLATE;
        inEvents.buttons &= ~BTN_PLATE;
        p_.ePlateLock = true;
    } else if (s_.player.interactKind == 4 && newlyPressed(input.buttons, p_.prevButtons, BTN_PLATE)) {
        inEquip.buttons &= ~BTN_PLATE;
        p_.ePlateLock = true;
    }
    if (p_.ePlateLock) inEquip.buttons &= ~BTN_PLATE;
    handleEquipment(inEquip);
    handleFieldEquipment(input);
    fieldNewPlayerTick();       // Skeleton 29.11.2026, group "field"
    handleStim(input);
    handleKillstreaks(inEvents);
    handlePing(input);
    if (!map_.fortress) updateOverdrivePlayerTick();
    updatePlayerBuffs();
    if (!map_.fortress) ksJuggernautPlayerTick();  // Skeleton 29.11.2026, group "juggernaut"
    if ((map_.fortress || !ksJuggernautWeapon(input)) && (map_.fortress || !handleOverdriveTempWeapon(input))) {
        switchWeapon(input);
        handleWeapon(input);
        if (p_.rouletteSwapPending) {
            p_.rouletteSwapPending = false;
            if (hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette) && !s_.player.dead &&
                !s_.player.downed && !s_.player.bledOut && !s_.player.ksJuggernaut.suitActive &&
                s_.player.overdrive.tempWeapon == OverdriveTempWeapon::None) {
                applyWeaponRouletteSwap(false);
            }
        }
    }
    handleInspect(input);
    p_.prevButtons = input.buttons;
    moveGrenades();
    moveFireZones();
    moveSmoke();
    moveWorldObjects();
    movePings();
    if (map_.waves) {
        moveBarrels();
        moveLoot();
        moveHelmets();
        // Skeleton 29.11.2026: world ticks for new field equipment & killstreaks (before moveMortars so
        // their kills in the same tick still count for loot).
        fieldNewWorldTick();
        if (!map_.fortress) {
            ksAirstrikeWorldTick();
            ksTurretWorldTick();
        }
        ksK9WorldTick();
        if (!map_.fortress) moveMortar();
        manageWaves();
        if (s_.waves.phase != WavePhase::End) {
            updateMiniObjective();
            moveEnemies();
            if (s_.waves.phase != WavePhase::End) moveSentries();
        }
        if (map_.fortress) {
            if (s_.waves.phase != WavePhase::End) {
                updateFortressWorldTick();
            } else {
                s_.fortress.breakReadyMask = 0;
                fortressPrevPhase_ = WavePhase::End;
            }
        }
    } else {
        moveSoldiers();
    }

    physics_.step(DT);
    for (std::size_t i = 0; i < soldiers_.size(); ++i) {
        if (soldiers_[i].corpse == 0) continue;
        physics_.readRagdoll(soldiers_[i].corpse, s_.soldiers[i].parts);
        s_.soldiers[i].corpseAge += DT;
    }
    updateCorpses();
    for (SoldierState& soldier : s_.soldiers) soldier.reactAge = std::min(soldier.reactAge + DT, 100.0f);

    updateView(input);
    updateHud();

    // Hardcore mode (v9+): mark all unmarked progress events this tick
    // (e.g. wave, sub-objective, mini-objective) and apply Hardcore XP bonus (+200%).
    if (s_.waves.hardcore) {
        const float hcBonus = std::max(values_->hardcore.xpBonus, 0.0f);
        for (ProgressEvent& pe : progress_) {
            if (!pe.hardcore) {
                pe.hardcore = true;
                if (pe.xp > 0 && hcBonus > 0.0f) {
                    const int extra = static_cast<int>(std::lround(static_cast<float>(pe.xp) * hcBonus));
                    if (extra > 0) {
                        pe.xp += extra;
                        s_.hud.xpTotal += extra;
                        s_.hud.xp.push_back({XpKind::HardcoreBonus, extra, 0.0f});
                    }
                }
            }
        }
    }

    p_.prevYaw = s_.player.yaw;
    p_.prevPitch = s_.player.pitch;
}

// ---------------------------------------------------------------------------
// Player: walk, sprint, jump, crouch, slide, climb
// ---------------------------------------------------------------------------

void Game::movePlayer(const Input& in) {
    const PlayerValues& w = values_->player;
    PlayerState& p = s_.player;
    if (std::isfinite(in.yaw)) p.yaw = in.yaw;
    if (std::isfinite(in.pitch)) p.pitch = std::clamp(in.pitch, -MAX_PITCH, MAX_PITCH);
    const float baseMaxHp = (pvpActive_ || map_.pvp) ? values_->pvp.maxHealth : w.maxHealth;
    const float hpFactor = (!pvpActive_ && !map_.pvp && s_.waves.hardcore) ? values_->hardcore.playerHpFactor : 1.0f;
    const bool oneShotFiesta = map_.waves && s_.waves.phase == WavePhase::Combat &&
                               hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta);
    p.healthMax = oneShotFiesta
                      ? static_cast<float>(std::max(values_->overdrive.oneshotPlayerHits, 1)) * 50.0f
                      : std::max(baseMaxHp * hpFactor, 1.0f);
    p.health = std::min(p.health, p.healthMax);
    if (map_.waves) {
        if (oneShotFiesta) {
            if (p.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon) {
                p.armorMax = std::max(values_->overdrive.vexModeArmor, 50.0f);
                p.armor = std::min(p.armor, p.armorMax);
            } else {
                p.armorMax = 0.0f;
                p.armor = 0.0f;
                p.plateRatio = 0.0f;
            }
        } else {
            const ArmorValues& a = values_->armor;
            const float armorFactor = s_.waves.hardcore ? values_->hardcore.playerArmorFactor : 1.0f;
            p.armorMax = static_cast<float>(a.plates + perk_.vestPlates) * a.pointsPerPlate * armorFactor;
            if (p.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon) {
                p.armorMax += std::max(values_->overdrive.vexModeArmor, 50.0f);
            }
            p.armor = std::min(p.armor, p.armorMax);
        }
    }

    if (p.dead || p.bledOut) {
        p_.sprinting = false;
        p.mortarAiming = false;
        p.mortarTargetValid = false;
        p.mortarRoofBlocked = false;
        // In wave mode and 1v1 PvP the round handles respawn/end (never trigger solo restart()).
        if (map_.waves || pvpActive_ || map_.pvp) {
            p.restartRemaining = std::max(p.restartRemaining - DT, 0.0f); // only for camera collapse
            return;
        }
        p.restartRemaining -= DT;
        if (p.restartRemaining <= 0.0f) restart();
        return;
    }

    // Co-op: downed — slow crawl, no sprint/jump/climb/regen.
    if (p.downed) {
        p_.sprinting = false;
        p.sliding = false;
        p.mantling = false;
        p.mortarAiming = false;
        p.mortarTargetValid = false;
        p.mortarRoofBlocked = false;
        physics_.setCrouched(true);
        float fwd = 0.0f, side = 0.0f;
        if (in.buttons & BTN_FORWARD) fwd += 1.0f;
        if (in.buttons & BTN_BACK) fwd -= 1.0f;
        if (in.buttons & BTN_RIGHT) side += 1.0f;
        if (in.buttons & BTN_LEFT) side -= 1.0f;
        const float sy = std::sin(p.yaw), cy = std::cos(p.yaw);
        const Vec3 wish = normalized({sy * fwd - cy * side, 0.0f, cy * fwd + sy * side});
        Vec3 flat = wish * 1.35f;
        // Important: vy = 0 on ground (like normal walking), otherwise negative vy blocks Jolt's WalkStairs!
        float vy = p.onGround ? 0.0f : p.vel.y - w.gravity * DT;
        const CharacterMotion move = physics_.moveCharacter({flat.x, vy, flat.z}, DT, w.gravity);
        p.pos = move.pos;
        p.moving = move.vel;
        p.onGround = move.onGround;
        p.vel = {flat.x, move.onGround ? 0.0f : move.vel.y, flat.z};
        p.crouchRatio = approach(p.crouchRatio, 1.0f, DT / w.crouchDuration);
        p.eyeHeight = lerp(w.standEyeHeight, 0.65f, smoothstep(p.crouchRatio));
        return;
    }

    // Revive protection (co-op) as well as boss effects (Phantom stun, Technician EMP) tick down.
    p.reviveShieldRemaining = std::max(p.reviveShieldRemaining - DT, 0.0f);
    p.stunRemaining = std::max(p.stunRemaining - DT, 0.0f);
    p.empRemaining = std::max(p.empRemaining - DT, 0.0f);
    p_.empShockRem = std::max(p_.empShockRem - DT, 0.0f);

    // Health regenerates when not hit for a while
    // (except under active wave risk "No Regen" or in Hardcore mode).
    p_.withoutHit += DT;
    const bool regenBlocked =
        (pvpActive_ && !values_->pvp.autoHeal) ||
        (map_.waves && s_.waves.phase == WavePhase::Combat &&
         (s_.waves.riskActive == WaveRisk::NoRegen || hasChaosMutator(s_.overdrive, ChaosMutator::Bloodlust) ||
          oneShotFiesta)) ||
        (s_.waves.hardcore && values_->hardcore.noRegen);
    if (!regenBlocked && p_.withoutHit >= w.regenDelay * perk_.regenFactor && p.health < p.healthMax) {
        p.health = std::min(p.health + w.regenPerSec * DT, p.healthMax);
    }

    const bool jumpNew = newlyPressed(in.buttons, p_.prevButtons, BTN_JUMP);
    const bool crouchNew = newlyPressed(in.buttons, p_.prevButtons, BTN_CROUCH);
    p_.jumpBuffer = jumpNew ? JUMP_BUFFER : std::max(p_.jumpBuffer - DT, 0.0f);
    p_.slideCooldown = std::max(p_.slideCooldown - DT, 0.0f);
    p_.climbCooldown = std::max(p_.climbCooldown - DT, 0.0f);

    // --- Climbing in progress: first up, then forward ---
    if (p.mantling) {
        p_.sprinting = false;
        p_.climbTime += DT;
        const float t = std::min(p_.climbTime / p_.climbDuration, 1.0f);
        p.mantleRatio = t;
        const float up = smoothstep(t / 0.7f);
        const float fwd = smoothstep((t - 0.3f) / 0.7f);
        const Vec3 pos{lerp(p_.climbFrom.x, p_.climbTo.x, fwd), lerp(p_.climbFrom.y, p_.climbTo.y, up),
                       lerp(p_.climbFrom.z, p_.climbTo.z, fwd)};
        physics_.teleportCharacter(pos);
        p.moving = (pos - p.pos) * (1.0f / DT);
        p.pos = pos;
        p.vel = {};
        p.onGround = false;
        p.crouchRatio = approach(p.crouchRatio, p_.climbCrouched ? 1.0f : 0.0f, DT / w.crouchDuration);
        p.eyeHeight = lerp(w.standEyeHeight, w.crouchEyeHeight, smoothstep(p.crouchRatio));
        if (t >= 1.0f) {
            p.mantling = false;
            p.mantleRatio = 0.0f;
            p.onGround = true;
            p_.airTime = 0.0f;
            p_.climbCooldown = 0.25f;
            p_.sinceClimb = 0.0f;
            p.vel = Vec3{std::sin(p.yaw), 0.0f, std::cos(p.yaw)} * 2.0f; // small forward momentum
        }
        return;
    }

    // --- Desired direction from buttons, relative to view direction ---
    float fwd = 0.0f, side = 0.0f;
    if (in.buttons & BTN_FORWARD) fwd += 1.0f;
    if (in.buttons & BTN_BACK) fwd -= 1.0f;
    if (in.buttons & BTN_RIGHT) side += 1.0f;
    if (in.buttons & BTN_LEFT) side -= 1.0f;
    const float sy = std::sin(p.yaw), cy = std::cos(p.yaw);
    // forward = (sin, 0, cos); right = (-cos, 0, sin)
    const Vec3 wish = normalized({sy * fwd - cy * side, 0.0f, cy * fwd + sy * side});
    const bool wantsMove = fwd != 0.0f || side != 0.0f;

    Vec3 flat = horizontal(p.vel);
    float vy = p.vel.y;
    const float flatSpeed = length(horizontal(p.moving)); // actual movement speed

    const bool stunned = p.stunRemaining > 0.0f;
    const bool empShock = p_.empShockRem > 0.0f;
    const bool wantsCrouch = (in.buttons & BTN_CROUCH) != 0 && !stunned;
    // Sprinting only works forward and not while aiming, firing, stunned, EMP-shocked, or during brief sprint-to-fire buffer.
    const bool wantsSprint = (in.buttons & BTN_SPRINT) && fwd > 0.0f && !wantsCrouch && !stunned && !empShock &&
                             !(in.buttons & (BTN_FIRE | BTN_AIM)) && p_.sprintShotBuffer <= 0.0f &&
                       p_.sprintShotBufferLeft <= 0.0f;

    // --- Slide: crouch out of a sprint ---
    const float slideFactor =
        (p.knifeEquipped ? values_->knife.equippedSlideFactor : weapon_.slideSpeedFactor) *
        std::max(perk_.slideSpeedFactor, 0.5f);
    if (empShock && p.sliding) {
        p.sliding = false;
        p_.slideTime = 0.0f;
    }
    if (crouchNew && p.onGround && !p.sliding && !empShock && p_.slideCooldown <= 0.0f && p_.sprinting &&
        flatSpeed >= w.slideMinSpeed) {
        p.sliding = true;
        p_.slideTime = 0.0f;
        p_.slideDir = length(flat) > 0.01f ? normalized(flat) : Vec3{sy, 0.0f, cy};
        p_.slideEntrySpeed = flatSpeed;
        p_.slidePeakSpeed = std::max(flatSpeed * 1.15f, w.slideStartSpeed * slideFactor);
        if (w.slideBoostDuration <= 1.0e-4f) {
            flat = p_.slideDir * p_.slidePeakSpeed;
        }
        emit(EventKind::SlideStart, p.pos);
    }
    if (p.sliding) {
        const float prevTime = p_.slideTime;
        p_.slideTime += DT;
        float speed = length(flat);
        if (w.slideBoostDuration > 1.0e-4f && prevTime < w.slideBoostDuration) {
            // Smooth cubic ease-in burst into peak slide momentum (snappy on tick 1, C1-continuous).
            const float u = std::clamp(p_.slideTime / w.slideBoostDuration, 0.0f, 1.0f);
            const float inv = 1.0f - u;
            const float ease = 1.0f - inv * inv * inv;
            speed = lerp(p_.slideEntrySpeed, p_.slidePeakSpeed, ease);
        } else {
            // Smooth ease-in/ease-out deceleration: light drag right after peak to carry momentum,
            // full drag mid-slide, and soft ease-out approaching end_speed.
            const float effFriction = w.slideFriction / std::max(slideFactor, 0.5f);
            const float glideTime = std::max(p_.slideTime - w.slideBoostDuration, 0.0f);
            const float rampIn = lerp(0.35f, 1.0f, smoothstep(glideTime / 0.22f));
            const float span = std::max(p_.slidePeakSpeed - w.slideEndSpeed, 0.5f);
            const float speedNorm = std::clamp((speed - w.slideEndSpeed) / span, 0.0f, 1.0f);
            const float easeOut = lerp(0.55f, 1.0f, smoothstep(speedNorm / 0.35f));
            speed = std::max(speed - effFriction * rampIn * easeOut * DT, 0.0f);
        }
        // Smooth lateral carving along slide direction (cannot flip backward).
        if (wantsMove) {
            const Vec3 lateral = wish - p_.slideDir * dot(wish, p_.slideDir);
            p_.slideDir = normalized(p_.slideDir + lateral * (2.2f * DT));
        }
        flat = p_.slideDir * speed;
        // End: key released, too slow, airborne, or stuck on an obstacle.
        const bool pastBoost = p_.slideTime > w.slideBoostDuration;
        if (!wantsCrouch || (pastBoost && speed < w.slideEndSpeed) || p_.airTime > 0.25f ||
            (pastBoost && flatSpeed < 0.5f * w.slideEndSpeed)) {
            p.sliding = false;
            p_.slideTime = 0.0f;
            p_.slideCooldown = w.slideCooldown;
        }
    }

    // --- Crouch: switch player capsule shape ---
    physics_.setCrouched(wantsCrouch || p.sliding); // standing up only works if there is room
    bool crouched = physics_.isCrouched();

    // --- Walk ---
    if (!p.sliding) {
        float target = w.walkSpeed;
        if (crouched) target = w.crouchSpeed;
        else if (wantsSprint) target = w.sprintSpeed * std::max(perk_.sprintSpeedFactor, 0.5f);
        const bool customZoomMode = p.mortarAiming || p.ksJuggernaut.suitActive ||
                                    p.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
        const float aimSpeed =
            customZoomMode
                ? 0.88f
                : std::clamp(w.adsSpeedFactor * weapon_.adsMoveSpeedFactor * std::max(perk_.adsMoveSpeedFactor, 0.5f),
                             0.25f, 1.35f);
        float weaponSpeed = weapon_.moveSpeedFactor;
        if (p.knifeEquipped) {
            float knifeBuffSpeed = 1.0f;
            if ((p.buffMask & 4u) != 0 || p.overdriveRemaining > 0.0f) {
                knifeBuffSpeed = std::max(knifeBuffSpeed, values_->killstreaks.overdriveSpeedFactor);
            }
            if ((p.buffMask & 2u) != 0 || p.buffSpeedRemaining > 0.0f) {
                knifeBuffSpeed = std::max(knifeBuffSpeed, values_->loot.speedBuffFactor);
            }
            if (p.vexBuffWaves > 0 && p.vexBuffKind == VexBuffKind::Speed) {
                knifeBuffSpeed *= std::max(values_->commanderVex.buffSpeedFactor, 1.0f);
            }
            if (s_.overdrive.midWaveEvent == MidWaveEvent::TurboFever) {
                knifeBuffSpeed *= std::max(values_->overdrive.turboSpeedFactor, 1.0f);
            }
            if (p_.bloodlustSpeedRem > 0.0f) {
                knifeBuffSpeed *= (1.0f + std::max(values_->overdrive.bloodlustSpeedBonus, 0.0f));
            }
            if (p.overdrive.godModeRemaining > 0.0f) {
                knifeBuffSpeed *= std::max(values_->overdrive.godModeSpeedFactor, 1.0f);
            }
            weaponSpeed = values_->knife.equippedSpeedFactor * knifeBuffSpeed;
        }
        const float stimFactor = p.stimRemaining > 0.0f ? std::max(values_->stim.speedFactor, 1.0f) : 1.0f;
        const float stunFactor = stunned ? 0.15f : 1.0f;
        const float empSpeedFactor =
            empShock ? std::clamp(values_->technician.empShockSpeedFactor, 0.25f, 1.0f) : 1.0f;
        target *= weaponSpeed * stimFactor * stunFactor * empSpeedFactor * ksJuggernautSpeedFactor() *
                  lerp(1.0f, aimSpeed, p.adsRatio);
        const Vec3 wishVel = wish * target;
        if (p.onGround) {
            flat = approach(flat, wishVel, (wantsMove ? w.acceleration : w.deceleration) * DT);
        } else if (wantsMove) {
            flat = approach(flat, wishVel, w.airControl * DT);
        }
    }
    p_.sprinting = wantsSprint && !crouched && !p.sliding && flatSpeed > 0.5f * w.walkSpeed;

    // --- Knife lunge: pulls the player the last few meters ---
    if (p_.knifeTime >= 0.0f && length(p_.lungeVel) > 0.01f && p.onGround) flat = p_.lungeVel;

    // --- Climb: hold jump and run toward a ledge ---
    if (!stunned && (in.buttons & BTN_JUMP) && fwd > 0.0f && !p.sliding && p_.climbCooldown <= 0.0f && tryClimb(in)) {
        p_.sprinting = false;
        return;
    }

    // --- Jump ---
    bool jumped = false;
    if (!stunned && p_.jumpBuffer > 0.0f && (p.onGround || p_.airTime < LEDGE_GRACE) && vy <= 0.01f) {
        const bool allowed = !crouched || p.sliding || physics_.setCrouched(false);
        if (allowed) {
            vy = std::sqrt(2.0f * w.gravity * w.jumpHeight);
            p_.jumpBuffer = 0.0f;
            p_.airTime = LEDGE_GRACE;
            jumped = true;
            if (p.sliding) {
                p.sliding = false;
                p_.slideTime = 0.0f;
                p_.slideCooldown = w.slideCooldown;
            }
            emit(EventKind::Jump, p.pos);
        }
    }
    if (!p.onGround || jumped) vy -= w.gravity * DT;
    else vy = 0.0f;

    // --- Move with collisions ---
    const bool wasOnGround = p.onGround;
    const float fallSpeed = -vy;
    const CharacterMotion move = physics_.moveCharacter({flat.x, vy, flat.z}, DT, w.gravity);
    p.pos = move.pos;
    p.moving = move.vel;
    const bool ground = move.onGround && vy <= 0.01f;
    if (ground) {
        p.vel = {flat.x, 0.0f, flat.z};
        p.moving.y = 0.0f; // steps and slopes do not count as jumping
        p_.airTime = 0.0f;
        if (!wasOnGround && fallSpeed > 2.0f) {
            emit(EventKind::Land, p.pos, std::min(fallSpeed / 12.0f, 1.0f));
            s_.view.landing = std::min(s_.view.landing + fallSpeed / 14.0f, 1.2f);
        }
    } else {
        // Hit head on ceiling: jump is over.
        if (vy > 0.0f && move.vel.y < 0.5f * vy) vy = std::max(move.vel.y, 0.0f);
        p.vel = {flat.x, vy, flat.z};
        p_.airTime += DT;
    }
    p.onGround = ground;

    // --- Audible footsteps ---
    crouched = physics_.isCrouched();
    if (ground && !p.sliding) {
        const float speed = length(horizontal(p.moving));
        if (speed > 1.0f) {
            p_.stepDist += speed * DT;
            const float stride = p_.sprinting ? 2.3f : (crouched ? 1.5f : 1.9f);
            if (p_.stepDist >= stride) {
                p_.stepDist -= stride;
                // On catwalks and containers footsteps sound like metal.
                bool metal = false;
                if (map_.waves) {
                    const Vec3 start = p.pos + Vec3{0.0f, 0.3f, 0.0f};
                    const RayHit below = physics_.raycast(start, Vec3{0.0f, -1.0f, 0.0f}, 0.6f);
                    if (below.hit) {
                        float tIn = 0.0f, tOut = 0.0f;
                        const int block = findBlock(start, Vec3{0.0f, -1.0f, 0.0f}, below.distance, &tIn, &tOut);
                        metal = block >= 0 && map_.blocks[static_cast<std::size_t>(block)].kind == BlockKind::Metal;
                    }
                }
                emit(metal ? EventKind::FootstepMetal : EventKind::Footstep, p.pos,
                     std::clamp(speed / w.sprintSpeed, 0.3f, 1.0f));
                // Enemies hear footsteps: loud when sprinting, barely audible when crouching.
                const PerceptionValues& pv = values_->perception;
                sound(p.pos,
                      perk_.stepHearFactor *
                          (p_.sprinting ? pv.hearRangeSprint : (crouched ? pv.hearRangeCrouch : pv.hearRangeWalk)),
                      false);
            }
        }
    }

    const float crouchDur = (p.sliding && crouched) ? std::min(w.crouchDuration, 0.12f) : w.crouchDuration;
    p.crouchRatio = approach(p.crouchRatio, crouched ? 1.0f : 0.0f, DT / std::max(crouchDur, 0.02f));
    p.eyeHeight = lerp(w.standEyeHeight, w.crouchEyeHeight, smoothstep(p.crouchRatio));
}

bool Game::tryClimb(const Input& in) {
    (void)in;
    const PlayerValues& w = values_->player;
    PlayerState& p = s_.player;
    const Vec3 forward{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
    const Vec3 up{0.0f, 1.0f, 0.0f};
    // In midair you can also reach lower ledges (already hanging on the wall).
    const float minHeight = p.onGround ? w.mantleMinHeight : 0.3f;
    const float distances[3] = {w.radius + 0.2f, w.radius + 0.5f * w.mantleReach, w.radius + w.mantleReach};

    for (float dist : distances) {
        // Probe from top to bottom: where is a walkable top edge (including railings) in front?
        const Vec3 top = p.pos + forward * dist + up * (w.mantleMaxHeight + 0.2f);
        const RayHit ledge = physics_.raycast(top, -up, w.mantleMaxHeight + 0.2f - minHeight, true);
        if (!ledge.hit || ledge.normal.y < 0.7f) continue;
        const float height = ledge.pos.y - p.pos.y;
        if (height < minHeight || height > w.mantleMaxHeight) continue;

        // Is there room on top? Crouched if necessary.
        const Vec3 target = ledge.pos + forward * 0.12f;
        const bool standing = physics_.characterFits(target, false);
        const bool crouched = !standing && physics_.characterFits(target, true);
        if (!standing && !crouched) continue;

        // Is the path upward clear (no ceiling above)?
        const float head = p.pos.y + (physics_.isCrouched() ? w.crouchHeight : w.standHeight);
        const float needed = ledge.pos.y + (crouched ? w.crouchHeight : w.standHeight);
        if (needed > head && physics_.raycast(p.pos + up * (head - p.pos.y - 0.1f), up, needed - head + 0.1f).hit) {
            continue;
        }

        p.mantling = true;
        p.sliding = false;
        p_.climbFrom = p.pos;
        p_.climbTo = target;
        p_.climbTime = 0.0f;
        p_.climbDuration = w.mantleDuration * (0.55f + 0.45f * height);
        p_.climbCrouched = crouched;
        physics_.setCrouched(crouched);
        p_.jumpBuffer = 0.0f;
        emit(EventKind::Mantle, p.pos);
        return true;
    }
    return false;
}

void Game::damagePlayer(float damage, Vec3 fromPos) {
    PlayerState& p = s_.player;
    if (p.dead || p.downed || p.bledOut || damage <= 0.0f) return;
    s_.hud.damage.push_back({yawTo(p.pos, fromPos), 0.0f});
    if (invulnerable_ || fieldNewDamageShield() || p.overdrive.godModeRemaining > 0.0f) return;

    const float armorBefore = p.armor + (p.ksJuggernaut.suitActive ? p.ksJuggernaut.armor : 0.0f);
    const float hpBefore = p.health;
    // v4.0 Flak Jacket perk: reduce incoming explosive damage (grenades, Bombers, barrels, VEX rockets, etc.).
    if (perk_.explosiveResistFactor < 0.999f) {
        switch (playerDamage_.cause) {
        case DownedCause::EnemyGrenade:
        case DownedCause::EnemyBomber:
        case DownedCause::EnemyPyroTank:
        case DownedCause::VexRocket:
        case DownedCause::VexShockwave:
        case DownedCause::Barrel:
        case DownedCause::SelfGrenade:
        case DownedCause::SelfC4:
        case DownedCause::SelfClaymore:
        case DownedCause::SelfLauncher:
        case DownedCause::SelfRocket:
        case DownedCause::SelfMortar:
        case DownedCause::ArtilleryPanic:
            damage *= std::clamp(perk_.explosiveResistFactor, 0.1f, 1.0f);
            break;
        default:
            break;
        }
    }
    // Skeleton 29.11.2026 (group "juggernaut"): suit & bonus armor absorb first.
    const float rawBeforeSuit = damage;
    damage = ksJuggernautDamage(damage);
    const float suitAbsorbed = std::max(rawBeforeSuit - damage, 0.0f);
    if (damage <= 0.0f) {
        const float armorAfter = p.armor + (p.ksJuggernaut.suitActive ? p.ksJuggernaut.armor : 0.0f);
        recordPlayerDamageLog(playerDamage_, rawBeforeSuit, suitAbsorbed, 0.0f, armorBefore, armorAfter, hpBefore,
                              p.health, false);
        return;
    }
    // Co-op revive protection: helper and revived player take less (or no) damage briefly.
    if (p.reviveShieldRemaining > 0.0f) {
        damage *= std::clamp(values_->coop.reviveShieldFactor, 0.0f, 1.0f);
        if (damage <= 0.0f) {
            if (suitAbsorbed > 0.0f) {
                const float armorAfter = p.armor + (p.ksJuggernaut.suitActive ? p.ksJuggernaut.armor : 0.0f);
                recordPlayerDamageLog(playerDamage_, rawBeforeSuit, suitAbsorbed, 0.0f, armorBefore, armorAfter,
                                      hpBefore, p.health, false);
            }
            return;
        }
    }
    p_.withoutHit = 0.0f;
    p_.waveDamageTaken = true;
    onDuelPlayerDamaged(activePlayer_);
    const bool bypassArmor = (playerDamage_.cause == DownedCause::Bloodlust);
    if (map_.waves && s_.waves.phase == WavePhase::Combat &&
        hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta) &&
        playerDamage_.cause != DownedCause::ToxicFog &&
        playerDamage_.cause != DownedCause::Bloodlust) {
        if (p_.oneShotGraceRem > 0.0f) return;
        p_.oneShotGraceRem = 0.70f;
        const int hits = std::max(values_->overdrive.oneshotPlayerHits, 1);
        damage = std::max(p.healthMax / static_cast<float>(hits), 1.0f);
    }
    const float rawEffective = suitAbsorbed + damage;
    float plateAbsorbed = 0.0f;
    // Armor absorbs first (M3). If a plate breaks, you hear it.
    if (!bypassArmor && p.armor > 0.0f) {
        const float armorFactor = s_.waves.hardcore ? values_->hardcore.playerArmorFactor : 1.0f;
        const float perPlate = std::max(values_->armor.pointsPerPlate * armorFactor, 1.0f);
        const float before = p.armor;
        plateAbsorbed = std::min(p.armor, damage);
        p.armor -= plateAbsorbed;
        damage -= plateAbsorbed;
        s_.hud.damageTaken += plateAbsorbed;
        if (std::ceil(before / perPlate - 1.0e-4f) > std::ceil(p.armor / perPlate - 1.0e-4f)) {
            emit(EventKind::PlateBreak, p.pos);
        }
        if (before > 0.0f && p.armor <= 0.0f && map_.waves && !pvpActive_ && p_.emergencyNukeCooldown <= 0.0f) {
            if (const int enTier = upgradeTier(RunUpgrade::EmergencyNuke); enTier > 0) {
                p_.emergencyNukeCooldown = std::max(values_->overdrive.emergencyNukeCooldown, 0.5f);
                triggerEmergencyNuke(enTier);
            }
        }
        if (damage <= 0.0f) {
            s_.hud.damageFlash = std::max(s_.hud.damageFlash, 0.5f);
            emit(EventKind::PlayerDamage, p.pos, 0.6f);
            const float armorAfter = p.armor + (p.ksJuggernaut.suitActive ? p.ksJuggernaut.armor : 0.0f);
            recordPlayerDamageLog(playerDamage_, rawEffective, suitAbsorbed + plateAbsorbed, 0.0f, armorBefore,
                                  armorAfter, hpBefore, p.health, false);
            return;
        }
    }
    const float hpLoss = std::min(p.health, damage);
    s_.hud.damageTaken += hpLoss;
    p.health -= damage;
    s_.hud.damageFlash = 1.0f;
    emit(EventKind::PlayerDamage, p.pos);
    // Skeleton 29.11.2026 (group "field"): emergency adrenaline can prevent down/death.
    if (p.health <= 0.0f && fieldNewBeforeDownOrDeath()) {
        const float armorAfter = p.armor + (p.ksJuggernaut.suitActive ? p.ksJuggernaut.armor : 0.0f);
        recordPlayerDamageLog(playerDamage_, rawEffective, suitAbsorbed + plateAbsorbed,
                              std::max(hpBefore - p.health, 0.0f), armorBefore, armorAfter, hpBefore, p.health, false);
        return;
    }
    if (p.health <= 0.0f && tryOverdriveFreeSelfRevive()) {
        const float armorAfter = p.armor + (p.ksJuggernaut.suitActive ? p.ksJuggernaut.armor : 0.0f);
        recordPlayerDamageLog(playerDamage_, rawEffective, suitAbsorbed + plateAbsorbed,
                              std::max(hpBefore - p.health, 0.0f), armorBefore, armorAfter, hpBefore, p.health, false);
        return;
    }
    const bool lethal = (p.health <= 0.0f);
    const float hpAfterClamped = lethal ? 0.0f : p.health;
    const float armorAfter = p.armor + (p.ksJuggernaut.suitActive ? p.ksJuggernaut.armor : 0.0f);
    recordPlayerDamageLog(playerDamage_, rawEffective, suitAbsorbed + plateAbsorbed,
                          std::max(hpBefore - hpAfterClamped, 0.0f), armorBefore, armorAfter, hpBefore,
                          hpAfterClamped, lethal);
    if (p.health <= 0.0f) {
        p.health = 0.0f;
        p.reviveShieldRemaining = 0.0f;
        p.sliding = false;
        p.mantling = false;
        p.plateRatio = 0.0f;
        p.grenadeInHand = 0;
        p.grenadeCook = 0.0f;
        // Structural guard against frozen knife/stim/inspect states when downed or killed.
        p_.knifeTime = -1.0f;
        p_.knifeTarget = -1;
        p_.knifeHit = false;
        p.knifeRatio = 0.0f;
        p.knifeEquipped = false;
        p.knifeStabKind = 0;
        p_.lungeVel = {};
        p.stimRatio = 0.0f;
        p.stimRemaining = 0.0f;
        p.mortarAiming = false;
        p.mortarTargetValid = false;
        p.mortarRoofBlocked = false;
        p.inspect = 0.0f;
        p.inspectReturn = 0.0f;
        p.stunRemaining = 0.0f;
        p.empRemaining = 0.0f;
        p_.empShockRem = 0.0f;
        p.sentryLockActive = false;
        p_.ePlateLock = false;
        p_.sprintShotBuffer = 0.0f;
    p_.sprintShotBufferLeft = 0.0f;
        p_.breathWant = false;
        // Co-op with at least 2 players: player goes down and can be revived (never in PvP).
        if (coopActive_ && !pvpActive_ && coopPlayerCount() >= 2) {
            p.downed = true;
            p.bleedoutRemaining = COOP_BLEEDOUT_DURATION;
            p.reviveProgress = 0.0f;
            s_.hud.streak = 0;
            p_.sinceKill = 1000.0f;
            p_.headStreak = 0;
            emit(EventKind::PlayerDowned, p.pos);
            events_.back().value = static_cast<int>(playerDamage_.cause);
            pushPlayerDownedFeed(activePlayer_, false, playerDamage_);
            captureDeathDamageSummary(playerDamage_, rawEffective, armorBefore, hpBefore, true);
            return;
        }
        p.dead = true;
        p.restartRemaining = values_->player.restartAfterDeath;
        emit(EventKind::PlayerDeath, p.pos);
        events_.back().value = static_cast<int>(playerDamage_.cause);
        pushPlayerDownedFeed(activePlayer_, true, playerDamage_);
        captureDeathDamageSummary(playerDamage_, rawEffective, armorBefore, hpBefore, false);
    }
}

std::string Game::damageSourceLabel(DownedCause cause, EnemyType enemy, bool mini) {
    switch (cause) {
    case DownedCause::EnemyGunfire:
    case DownedCause::EnemyMelee:
    case DownedCause::EnemyK9:
    case DownedCause::EnemyGrenade:
    case DownedCause::EnemyBomber:
    case DownedCause::EnemyFlamethrower:
    case DownedCause::EnemyPyroTank:
    case DownedCause::EnemyShuriken:
    case DownedCause::EnemyEmp:
    case DownedCause::EnemySentry:
    case DownedCause::EnemyFire:
    case DownedCause::VexLaser:
    case DownedCause::VexRocket:
    case DownedCause::VexShockwave:
    case DownedCause::VexNapalm:
        return (mini ? std::string("Mini-") : std::string()) + enemyTypeName(enemy);
    case DownedCause::Barrel:
    case DownedCause::SelfGrenade:
    case DownedCause::SelfFire:
    case DownedCause::SelfC4:
    case DownedCause::SelfClaymore:
    case DownedCause::SelfLauncher:
    case DownedCause::SelfRocket:
    case DownedCause::SelfMortar:
    case DownedCause::SelfNapalm:
    case DownedCause::FriendlyFire:
    case DownedCause::BledOut:
    case DownedCause::ToxicFog:
    case DownedCause::ArtilleryPanic:
    case DownedCause::Bloodlust:
    case DownedCause::Unknown:
        return std::string(downedCauseName(cause));
    }
    return std::string(downedCauseName(cause));
}

void Game::recordPlayerDamageLog(const PlayerDamageContext& ctx, float rawDmg, float armorDmg, float hpDmg,
                                 float armorBefore, float armorAfter, float hpBefore, float hpAfter, bool lethal,
                                 bool mergeContinuous) {
    if (rawDmg <= 0.0f && armorDmg <= 0.0f && hpDmg <= 0.0f) return;
    const std::string lbl = damageSourceLabel(ctx.cause, ctx.enemy, ctx.mini);
    const float totalTaken = armorDmg + hpDmg;
    bool mergedHit = false;
    if (mergeContinuous && !lethal && !p_.recentDamageHits.empty()) {
        DamageLogEntry& prev = p_.recentDamageHits.back();
        if (!prev.lethal && prev.cause == ctx.cause && prev.enemy == ctx.enemy && prev.mini == ctx.mini &&
            prev.wave == s_.waves.wave && (simTick_ - prev.tick) <= 15u) {
            prev.tick = simTick_;
            prev.rawDamage += rawDmg;
            prev.armorDamage += armorDmg;
            prev.healthDamage += hpDmg;
            prev.armorAfter = armorAfter;
            prev.hpAfter = hpAfter;
            mergedHit = true;
        }
    }
    if (!mergedHit) {
        DamageLogEntry e;
        e.tick = simTick_;
        e.wave = s_.waves.wave;
        e.cause = ctx.cause;
        e.enemy = ctx.enemy;
        e.mini = ctx.mini;
        e.rawDamage = rawDmg;
        e.armorDamage = armorDmg;
        e.healthDamage = hpDmg;
        e.armorBefore = armorBefore;
        e.armorAfter = armorAfter;
        e.hpBefore = hpBefore;
        e.hpAfter = hpAfter;
        e.lethal = lethal;
        p_.recentDamageHits.push_back(e);
        if (p_.recentDamageHits.size() > 128u) {
            p_.recentDamageHits.erase(p_.recentDamageHits.begin());
        }
    }

    auto it = std::find_if(p_.waveDamageBySource.begin(), p_.waveDamageBySource.end(),
                           [&](const DamageSourceTotal& dst) { return dst.label == lbl; });
    if (it == p_.waveDamageBySource.end()) {
        p_.waveDamageBySource.push_back({lbl, totalTaken, armorDmg, hpDmg, 1});
    } else {
        it->totalDamage += totalTaken;
        it->armorDamage += armorDmg;
        it->healthDamage += hpDmg;
        if (!mergedHit) ++it->hits;
    }
}

void Game::captureDeathDamageSummary(const PlayerDamageContext& ctx, float rawDmg, float armorBefore, float hpBefore,
                                     bool downedOnly) {
    DeathDamageSummary rep;
    rep.seq = ++deathReportSeq_;
    rep.tick = simTick_;
    rep.wave = s_.waves.wave;
    rep.fatalCause = ctx.cause;
    rep.fatalEnemy = ctx.enemy;
    rep.fatalMini = ctx.mini;
    rep.fatalDownedOnly = downedOnly;
    rep.fatalRawDamage = rawDmg;
    rep.hpBeforeFatal = hpBefore;
    rep.hpMax = s_.player.healthMax;
    rep.armorBeforeFatal = armorBefore;
    rep.armorMax = s_.player.armorMax + (s_.player.ksJuggernaut.suitActive ? s_.player.ksJuggernaut.armorMax : 0.0f);
    rep.mutators = s_.overdrive.mutators;
    rep.midWaveEvent = s_.overdrive.midWaveEvent;
    rep.duelKind = s_.overdrive.duelKind;
    rep.duelActive = s_.overdrive.duelActive;
    rep.waveRisk = s_.waves.riskActive;
    rep.specialWave = s_.waves.specialActive;
    rep.overdriveActive = s_.overdrive.active;
    rep.hardcore = s_.waves.hardcore;

    for (const DamageLogEntry& e : p_.recentDamageHits) {
        if (e.tick + 600u < simTick_) continue;
        const std::string lbl = damageSourceLabel(e.cause, e.enemy, e.mini);
        const float dmg = e.armorDamage + e.healthDamage;
        auto it = std::find_if(rep.recentBySource.begin(), rep.recentBySource.end(),
                               [&](const DamageSourceTotal& dst) { return dst.label == lbl; });
        if (it == rep.recentBySource.end()) {
            rep.recentBySource.push_back({lbl, dmg, e.armorDamage, e.healthDamage, 1});
        } else {
            it->totalDamage += dmg;
            it->armorDamage += e.armorDamage;
            it->healthDamage += e.healthDamage;
            ++it->hits;
        }
    }
    auto sortTotals = [](std::vector<DamageSourceTotal>& v) {
        std::sort(v.begin(), v.end(), [](const DamageSourceTotal& a, const DamageSourceTotal& b) {
            if (a.totalDamage != b.totalDamage) return a.totalDamage > b.totalDamage;
            return a.label < b.label;
        });
    };
    sortTotals(rep.recentBySource);

    rep.waveBySource = p_.waveDamageBySource;
    sortTotals(rep.waveBySource);

    const std::size_t nHits = p_.recentDamageHits.size();
    const std::size_t startIdx = (nHits > 16u) ? (nHits - 16u) : 0u;
    rep.lastHits.assign(p_.recentDamageHits.begin() + static_cast<std::ptrdiff_t>(startIdx), p_.recentDamageHits.end());
    p_.lastDeathReport = std::move(rep);
}

void Game::clearWaveDamageLogs() {
    auto clearOne = [](PlayerInternal& pi) {
        pi.recentDamageHits.clear();
        pi.waveDamageBySource.clear();
    };
    clearOne(p_);
    if (coopActive_) {
        for (PlayerSlot& sl : slots_) {
            clearOne(sl.internal);
        }
    }
}

const DeathDamageSummary* Game::lastDeathSummary() const {
    return p_.lastDeathReport.seq > 0 ? &p_.lastDeathReport : nullptr;
}

void Game::pushPlayerDownedFeed(int victimSlot, bool lethalDeath, const PlayerDamageContext& ctx) {
    if (ctx.suppressFeed) return;
    KillFeedEntry k;
    k.source = KillSource::PlayerDowned;
    k.weapon = static_cast<int>(ctx.cause);
    k.enemy = ctx.enemy;
    k.headshot = lethalDeath;
    if (coopActive_) {
        if (victimSlot >= 0 && victimSlot < MAX_COOP_PLAYERS &&
            slots_[static_cast<std::size_t>(victimSlot)].occupied) {
            k.victimName = slots_[static_cast<std::size_t>(victimSlot)].name;
        }
        if (ctx.cause == DownedCause::FriendlyFire && ctx.attackerSlot >= 0 &&
            ctx.attackerSlot < MAX_COOP_PLAYERS &&
            slots_[static_cast<std::size_t>(ctx.attackerSlot)].occupied) {
            k.playerName = slots_[static_cast<std::size_t>(ctx.attackerSlot)].name;
        }
    }
    s_.hud.killFeed.push_back(k);
    if (s_.hud.killFeed.size() > 5) s_.hud.killFeed.erase(s_.hud.killFeed.begin());
    if (coopActive_) {
        for (int q = 0; q < MAX_COOP_PLAYERS; ++q) {
            if (q == activePlayer_ || !slots_[static_cast<std::size_t>(q)].occupied) continue;
            auto& kf = slots_[static_cast<std::size_t>(q)].hud.killFeed;
            kf.push_back(k);
            if (kf.size() > 5) kf.erase(kf.begin());
        }
    }
}

void Game::restart() {
    const PlayerValues& w = values_->player;
    PlayerState& p = s_.player;
    const float yaw = p.yaw, pitch = p.pitch;
    p = PlayerState{};
    p.yaw = yaw;
    p.pitch = pitch;
    p.pos = map_.playerSpawn;
    p.eyeHeight = w.standEyeHeight;
    p.health = p.healthMax = w.maxHealth;
    physics_.setCrouched(false);
    physics_.teleportCharacter(p.pos);

    p_.loanWeaponActive = false;
    p_.rentalWeaponSlot = 0;
    p_.savedLoanReloadCounter = 0;
    p_.loanWeaponSeed = 0;
    p_.loanWeaponBuild = Build{};
    p_.loanWeaponEmptyTimer = 0.0f;
    p_.loanWeaponWave = 0;
    resetPlayerOverdriveInternal(p_);
    p_.downedBackupPistolActive = false;
    p_.downedAkimboDisabled = false;
    p_.downedSingleBuild = Build{};
    p_.weaponBeforeDown = 0;
    p_.recentDamageHits.clear();
    p_.waveDamageBySource.clear();
    p_.lastDeathReport = DeathDamageSummary{};
    computeWeapons();

    const int shotsSoFar = s_.weapon.shotNumber; // counter persists across death
    const int shotsLeftSoFar = s_.weapon.shotNumberLeft;
    s_.weapon = WeaponState{};
    s_.weapon.shotNumber = shotsSoFar;
    s_.weapon.shotNumberLeft = shotsLeftSoFar;
    refillWeapon();
    s_.weapon.shotNumber = shotsSoFar;
    s_.weapon.shotNumberLeft = shotsLeftSoFar;
    s_.grenades.clear();
    removeAllSentries();
    resetVexState();
    p_.recoilTargetYaw = p_.recoilTargetPitch = 0.0f;
    p_.recoilCarryYaw = p_.recoilCarryPitch = 0.0f;
    p_.airTime = p_.jumpBuffer = p_.slideCooldown = p_.climbCooldown = 0.0f;
    p_.slideTime = p_.slideEntrySpeed = p_.slidePeakSpeed = 0.0f;
    s_.view.slideRatio = 0.0f;
    p_.withoutHit = 0.0f;
    p_.waveDamageTaken = true;
    onDuelPlayerDamaged(activePlayer_);
    p_.knifeTime = -1.0f;
    p_.knifeTarget = -1;
    p_.knifeHit = false;
    p_.lungeVel = {};
    p_.ePlateLock = false;
    p_.sprintShotBuffer = 0.0f;
    p_.sprintShotBufferLeft = 0.0f;
    p_.breathWant = false;
    p_.knifeAltHand = false;
    s_.hud.damage.clear();
    s_.hud.damageFlash = 0.0f;
    // After death, streak and headshot streak reset (M5a).
    s_.hud.streak = 0;
    p_.sinceKill = 1000.0f;
    p_.headStreak = 0;
    for (SoldierInternal& soldier : soldiers_) soldier.combat = false;
    emit(EventKind::Restart, p.pos);
}

// ---------------------------------------------------------------------------
// View (weapon and camera) and HUD overlays
// ---------------------------------------------------------------------------

void Game::updateView(const Input& in) {
    (void)in;
    ViewState& v = s_.view;
    const PlayerState& p = s_.player;

    // Walk bobbing.
    const float speed = length(horizontal(p.moving));
    const bool walking = p.onGround && !p.sliding && !p.mantling && !p.dead;
    if (walking) v.bobPhase += speed * DT * (2.0f * PI / 2.2f);
    v.bobStrength = approach(v.bobStrength, walking ? std::clamp(speed / values_->player.walkSpeed, 0.0f, 1.5f) : 0.0f,
                             6.0f * DT);

    // Weapon lags slightly when looking around.
    const float dYaw = angleDiff(p_.prevYaw, p.yaw);
    const float dPitch = p.pitch - p_.prevPitch;
    v.swayYaw = std::clamp(v.swayYaw + 0.5f * dYaw, -0.06f, 0.06f);
    v.swayPitch = std::clamp(v.swayPitch + 0.5f * dPitch, -0.05f, 0.05f);
    const float back = std::exp(-12.0f * DT);
    v.swayYaw *= back;
    v.swayPitch *= back;

    v.weaponKick *= std::exp(-16.0f * DT);
    v.cameraKick *= std::exp(-24.0f * DT);
    v.cameraRoll *= std::exp(-18.0f * DT);
    v.landing *= std::exp(-9.0f * DT);
    // Smooth visual slide blend for camera dip, athletic lean, and speed-sense FOV (60 Hz deterministic).
    const float slideTarget = (p.sliding && !p.dead && !p.downed) ? 1.0f : 0.0f;
    const float slideRate = p.sliding ? 14.0f : 9.0f;
    v.slideRatio += (slideTarget - v.slideRatio) * (1.0f - std::exp(-slideRate * DT));
    if (v.slideRatio < 0.001f && slideTarget == 0.0f) v.slideRatio = 0.0f;
}

void Game::updateHud() {
    HudState& h = s_.hud;
    h.hitmarker = std::max(h.hitmarker - DT / (h.hitmarkerKill ? 0.40f : 0.18f), 0.0f);
    h.damageFlash = std::max(h.damageFlash - DT / 0.5f, 0.0f);
    for (XpPopup& xp : h.xp) xp.age += DT;
    std::erase_if(h.xp, [](const XpPopup& xp) { return xp.age > 1.8f; });
    for (DamageNumber& num : h.numbers) num.age += DT;
    std::erase_if(h.numbers, [](const DamageNumber& num) { return num.age > 1.1f; });
    for (DamageIndicator& dmg : h.damage) dmg.age += DT;
    std::erase_if(h.damage, [](const DamageIndicator& dmg) { return dmg.age > 1.2f; });
    for (DamageIndicator& d : h.detected) d.age += DT;
    std::erase_if(h.detected, [](const DamageIndicator& d) { return d.age > 1.5f; });
    h.flashblind = std::max(h.flashblind - DT, 0.0f);
    h.tinnitus = std::max(h.tinnitus - DT, 0.0f);
    // M5a: Kill feed (5 s per line), streaks and medals (4 s), streak timer.
    for (KillFeedEntry& k : h.killFeed) k.age += DT;
    std::erase_if(h.killFeed, [](const KillFeedEntry& k) { return k.age > 5.0f; });
    for (AwardPopup& m : h.awards) m.age += DT;
    std::erase_if(h.awards, [](const AwardPopup& m) { return m.age > 4.0f; });
    p_.sinceKill += DT;
    if (p_.sinceKill > values_->streaks.window) h.streak = 0;
    p_.adsTime = s_.player.adsRatio > 0.05f ? p_.adsTime + DT : 0.0f;
    p_.sinceWeaponSwitch = std::min(p_.sinceWeaponSwitch + DT, 100.0f);
    p_.sinceClimb = std::min(p_.sinceClimb + DT, 100.0f);
    p_.sinceFireKill = std::min(p_.sinceFireKill + DT, 100.0f);
    if (p_.sinceFireKill > values_->medals.pyroWindow) p_.fireKillStreak = 0;
}

// Per-round counters (core/game_state.h) have one slot per weapon. If a weapon is added,
// this catches it instead of silently failing to count its shots and hits.
static_assert(WEAPON_COUNTER_COUNT == WEAPON_COUNT, "Adjust WEAPON_COUNTER_COUNT in core/game_state.h to match WEAPON_COUNT");
static_assert(STATE_WEAPON_SLOTS == MAX_WEAPON_SLOTS, "Adjust STATE_WEAPON_SLOTS to match MAX_WEAPON_SLOTS");

std::uint64_t Game::checksum() const {
    Fnv1a fnv;
    auto bytes = [&fnv](const void* data, std::size_t count) { fnv.bytes(data, count); };
    auto num = [&](float val) { bytes(&val, sizeof val); };
    auto integer = [&](int val) { bytes(&val, sizeof val); };
    auto vec = [&](Vec3 v) {
        num(v.x);
        num(v.y);
        num(v.z);
    };

    const PlayerState& p = s_.player;
    vec(p.pos);
    vec(p.vel);
    vec(p.moving);
    num(p.yaw);
    num(p.pitch);
    num(p.recoilYaw);
    num(p.recoilPitch);
    num(p.adsRatio);
    num(p.crouchRatio);
    num(p.health);
    integer(s_.weapon.ammo);
    integer(s_.weapon.shotNumber);
    if (s_.weapon.akimbo) {
        integer(1);
        integer(s_.weapon.ammoLeft);
        integer(s_.weapon.shotNumberLeft);
    }
    integer(s_.weapon.fireMode);
    integer(s_.weapon.underbarrelActive ? 1 : 0);
    integer(s_.weapon.underbarrelAmmo);
    integer(s_.weapon.bipodDeployed ? 1 : 0);
    integer(static_cast<int>(s_.marks.size()));
    integer(static_cast<int>(s_.grenades.size()));
    for (const Grenade& grenade : s_.grenades) {
        vec(grenade.pos);
        vec(grenade.vel);
    }
    integer(s_.hud.xpTotal);
    integer(s_.hud.kills);
    for (const SoldierState& soldier : s_.soldiers) {
        vec(soldier.figure.pos);
        num(soldier.figure.yaw);
        num(soldier.health);
        integer(soldier.alive ? 1 : 0);
    }
    // M3: equipment, waves, barrels, navigation
    num(p.armor);
    integer(p.sparePlates);
    integer(p.fragGrenades);
    integer(p.tacticalGrenades);
    integer(s_.weapon.reserve);
    // M4
    integer(s_.activeWeapon);
    integer(s_.stowedWeapon.ammo);
    integer(s_.stowedWeapon.reserve);
    integer(s_.waves.wave);
    integer(s_.waves.left);
    integer(static_cast<int>(s_.waves.phase));
    integer(static_cast<int>(s_.smoke.size()));
    integer(static_cast<int>(s_.loot.size()));
    for (const Barrel& barrel : s_.barrels) integer(barrel.standing ? 1 : 0);
    for (const SoldierState& soldier : s_.soldiers) {
        integer(static_cast<int>(soldier.type));
        if (soldier.type == EnemyType::Shieldbearer) {
            integer(soldier.shieldWindow ? 1 : 0);
            num(soldier.shieldOpen);
        } else if (soldier.type == EnemyType::Pyro) {
            integer(soldier.tankIntact ? 1 : 0);
            integer(soldier.flameActive ? 1 : 0);
        } else if (soldier.type == EnemyType::Phantom) {
            num(soldier.katanaFraction);
        } else if (soldier.type == EnemyType::Technician) {
            integer(soldier.droneActive ? 1 : 0);
            num(soldier.droneHpFraction);
        } else if (soldier.type == EnemyType::Juggernaut) {
            integer(soldier.helmet ? 1 : 0);
            num(soldier.helmetHpFraction);
        }
    }
    num(p.stunRemaining);
    num(p.empRemaining);
    integer(p.sentryLockActive ? 1 : 0);
    integer(static_cast<int>(s_.sentries.size()));
    for (const SentryState& sentry : s_.sentries) {
        vec(sentry.pos);
        num(sentry.yaw);
        num(sentry.health);
        integer(sentry.prioPlayerId);
        integer(sentry.prioActive ? 1 : 0);
    }
    num(s_.waves.bossBlackoutRemaining);
    integer(static_cast<int>(p.vexBuffKind));
    integer(p.vexBuffWaves);
    integer(s_.vex.active ? 1 : 0);
    integer(s_.vex.soldierIndex);
    integer(static_cast<int>(s_.vex.phase));
    integer(static_cast<int>(s_.vex.moduleMask));
    integer(s_.vex.overheated ? 1 : 0);
    integer(s_.vex.shieldActive ? 1 : 0);
    integer(s_.vex.landingActive ? 1 : 0);
    integer(s_.vex.jumpActive ? 1 : 0);
    num(s_.vex.health);
    num(s_.vex.shield);
    integer(s_.vex.napalmActive ? 1 : 0);
    num(s_.vex.napalmRem);
    // Skeleton 29.11.2026: new field equipment & killstreaks. Packed via the group net format so every
    // field a group writes to the network is automatically included in the checksum (replays remain verifiable).
    {
        net_bytes::Writer fk(0);
        writeFieldExtraPlayer(fk, p.fieldExtra);
        writeKsAirstrikePlayer(fk, p.ksAirstrike);
        writeKsTurretPlayer(fk, p.ksTurret);
        writeKsJuggernautPlayer(fk, p.ksJuggernaut);
        writeFieldExtraWorld(fk, s_.fieldKs.field);
        writeKsAirstrikeWorld(fk, s_.fieldKs.airstrike);
        writeKsTurretWorld(fk, s_.fieldKs.turret);
        writeKsJuggernautWorld(fk, s_.fieldKs.juggernaut);
        writeKsK9World(fk, s_.fieldKs.k9);
        bytes(fk.buf.data(), fk.buf.size());
    }
    if (!s_.overdrive.empty() || hasOverdrivePlayer(p.overdrive)) {
        PacketOverdriveWorld ow;
        ow.serverTick = 0;
        ow.world = s_.overdrive;
        ow.player = p.overdrive;
        const auto odBytes = packOverdriveWorld(ow);
        bytes(odBytes.data(), odBytes.size());
    }
    if (map_.waves && (!s_.fortress.empty() || hasFortressPlayer(p.fortress))) {
        integer(p.fortress.cash);
        for (std::uint8_t oc : p.fortress.overclock) integer(static_cast<int>(oc));
        integer(static_cast<int>(p.fortress.k9PackLevel));
        integer(p.fortress.loadoutDropPending ? 1 : 0);
        integer(p.fortress.breakReady ? 1 : 0);
        integer(s_.fortress.fortificationOnline ? 1 : 0);
        integer(s_.fortress.overchargeActive ? 1 : 0);
        integer(s_.fortress.overchargeNextWave ? 1 : 0);
        integer(static_cast<int>(s_.fortress.sectorUnlockedMask));
        integer(static_cast<int>(s_.fortress.sectorLostMask));
        integer(static_cast<int>(s_.fortress.sectorUnlockTokens));
        integer(static_cast<int>(s_.fortress.breakReadyMask));
        num(s_.fortress.mainBaseHp);
        integer(s_.fortress.mainBaseDamagedWave ? 1 : 0);
        for (float bhp : s_.fortress.baseHp) num(bhp);
        integer(static_cast<int>(s_.fortress.baseDamagedWaveMask));
        integer(s_.fortress.baseDestroyed ? 1 : 0);
        integer(static_cast<int>(s_.fortress.destroyedBaseSector));
        integer(static_cast<int>(s_.fortress.activeRouteMask));
        integer(static_cast<int>(s_.fortress.nextWaveRouteMask));
        integer(static_cast<int>(s_.fortress.nextWaveEnemyCount));
        integer(static_cast<int>(s_.fortress.nextWaveBomberCount));
        integer(static_cast<int>(s_.fortress.nextWaveBossCount));
        integer(s_.fortress.nextWaveVex ? 1 : 0);
        integer(s_.fortress.victoryReached ? 1 : 0);
        integer(s_.fortress.victoryChoiceActive ? 1 : 0);
        integer(s_.fortress.endlessMode ? 1 : 0);
        for (const FortressPadState& pad : s_.fortress.pads) {
            if (!pad.active() && pad.rebuildCooldown <= 0.0f) continue;
            integer(static_cast<int>(pad.padId));
            integer(static_cast<int>(pad.kind));
            integer(static_cast<int>(pad.tier));
            integer(static_cast<int>(pad.branch));
            integer(static_cast<int>(pad.priority));
            num(pad.hp);
            integer(static_cast<int>(pad.kills));
        }
    }
    const std::uint64_t nav = nav_.checksum();
    bytes(&nav, sizeof nav);
    if (s_.vex.active && navVex_.ready()) {
        const std::uint64_t navVex = navVex_.checksum();
        bytes(&navVex, sizeof navVex);
    }
    const std::uint64_t physics = physics_.checksum();
    bytes(&physics, sizeof physics);
    return fnv.h;
}

} // namespace milly
