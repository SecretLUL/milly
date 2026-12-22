// Weapon logic: inspection, loadout/build, weapon switching, firing,
// recoil, sway/breath, bullet penetration, and underbarrel weapons.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace milly {

using namespace game_helpers;

namespace {

constexpr float SHOT_RANGE = 400.0f;
constexpr int SWITCH_TARGET_KNIFE = MAX_WEAPON_SLOTS; // special target in switchWeapon: combat knife (key 4)

// Generous hitbox tolerance (+12% on head/chest/arms + neck fill) so visible
// silhouette grazing shots register reliably despite hit flinch and movement.
Mat4 hitBox(const FigurePart& part) {
    switch (part.kind) {
    case BodyPartKind::Head:
        return part.world * translation({0.0f, -0.06f, 0.0f}) * scaling({1.12f, 1.18f, 1.12f});
    case BodyPartKind::Chest:
        return part.world * scaling({1.12f, 1.08f, 1.12f});
    case BodyPartKind::UpperArmLeft:
    case BodyPartKind::LowerArmLeft:
    case BodyPartKind::UpperArmRight:
    case BodyPartKind::LowerArmRight:
        return part.world * scaling({1.14f, 1.06f, 1.14f});
    default:
        return part.world;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Weapon: fire, recoil, ADS, reload, fire modes, underbarrel weapons
// ---------------------------------------------------------------------------

// Weapon inspect (key I): renderer rotates and shows the weapon. Only time advances here.
// Uses no RNG and no physics, so it never alters gameplay.
void Game::handleInspect(const Input& e) {
    PlayerState& s = s_.player;
    const WeaponState& ws = s_.weapon;
    constexpr std::uint32_t CANCEL = BTN_FIRE | BTN_AIM | BTN_RELOAD | BTN_SPRINT |
                                     BTN_FIRE_MODE | BTN_UNDERBARREL | BTN_KNIFE | BTN_GRENADE |
                                     BTN_TACTICAL | BTN_PLATE | BTN_WEAPON_1 | BTN_WEAPON_2 |
                                     BTN_WEAPON_3 | BTN_EQUIP_KNIFE | BTN_WEAPON_SWAP |
                                     BTN_FIELD_UPGRADE | BTN_STREAK_1 | BTN_STREAK_2 |
                                     BTN_STREAK_3 | BTN_DETONATE_C4;
    const bool busy = s.dead || s.mantling || ws.reloading || s.adsRatio > 0.05f || s.sprintRatio > 0.05f ||
                      s.knifeRatio > 0.0f || s.grenadeInHand != 0 || s.plateRatio > 0.0f ||
                      s.throwRatio > 0.0f || s.swapRatio > 0.0f || ws.pumpRatio > 0.0f || s.mortarAiming;
    s.inspectReturn = std::max(s.inspectReturn - DT, 0.0f);
    if (s.inspect > 0.0f) {
        if ((e.buttons & CANCEL) || busy) {
            s.inspectCancel = s.inspect;
            s.inspectReturn = INSPECT_RETURN;
            s.inspect = 0.0f;
        } else {
            s.inspect += DT;
            if (s.inspect >= INSPECT_DURATION) s.inspect = 0.0f;
        }
    } else if (newlyPressed(e.buttons, p_.prevButtons, BTN_INSPECT) && !busy && !(e.buttons & CANCEL)) {
        s.inspect = DT;
    }
}

int Game::underbarrelMag() const {
    if (weapon_.underbarrel == UnderbarrelKind::GrenadeLauncher) return values_->grenadeLauncher.magazine;
    if (weapon_.underbarrel == UnderbarrelKind::Shotgun) return values_->underbarrelShotgun.magazine;
    return 0;
}

// State of a freshly loaded weapon (slot 0 = Primary, 1 = Secondary, 2 = Special).
WeaponState Game::fullWeapon(int slot) const {
    const WeaponValues& w = weapons_[static_cast<std::size_t>(std::clamp(slot, 0, MAX_WEAPON_SLOTS - 1))];
    WeaponState ws;
    ws.weaponClass = static_cast<int>(w.weaponClass);
    ws.akimbo = w.akimbo;
    ws.magazine = ws.ammo = w.magazine;
    ws.ammoLeft = w.akimbo ? w.magazine : 0;
    ws.underbarrelKind = static_cast<int>(w.underbarrel);
    ws.underbarrelMag = ws.underbarrelAmmo = w.underbarrel == UnderbarrelKind::GrenadeLauncher
                                                 ? values_->grenadeLauncher.magazine
                                                 : (w.underbarrel == UnderbarrelKind::Shotgun ? values_->underbarrelShotgun.magazine : 0);
    ws.fireMode = w.defaultFireMode();
    ws.muzzleFlashStrength = w.muzzleFlashFactor;
    if (map_.waves || map_.pvp) {
        const AmmoValues& m = values_->ammo;
        if (isSpecialWeapon(w.weaponClass) || w.isProjectile) {
            ws.reserve = ws.reserveMax = w.magazine * w.reserveMags + perk_.reserveSpecialFor(w.weaponClass) +
                                         (perk_.reserveMags > 0 ? w.magazine : 0);
        } else {
            const int perkMags = w.akimbo ? perk_.reserveMags * 2 : perk_.reserveMags;
            ws.reserve = ws.reserveMax = w.singleReload
                                             ? w.magazine * w.reserveMags + perk_.reserveShotgunShells
                                             : w.magazine * (w.reserveMags + perkMags);
        }
        const int ub = w.underbarrel == UnderbarrelKind::GrenadeLauncher
                           ? m.grenadeLauncherReserve
                           : (w.underbarrel == UnderbarrelKind::Shotgun ? m.shotgunReserve : 0);
        ws.underbarrelReserve = ws.underbarrelReserveMax = ub;
    } else {
        ws.reserve = ws.reserveMax = -1;
        ws.underbarrelReserve = ws.underbarrelReserveMax = -1;
    }
    return ws;
}

void Game::refillWeapon() {
    const WeaponState old = s_.weapon;
    s_.activeWeapon = 0;
    weapon_ = weapons_[0];
    for (int i = 0; i < MAX_WEAPON_SLOTS; ++i) {
        s_.weaponSlots[static_cast<std::size_t>(i)] = fullWeapon(i);
    }
    s_.weapon = s_.weaponSlots[0];
    s_.weapon.shotNumber = old.shotNumber;
    s_.weapon.shotNumberLeft = old.shotNumberLeft;
    s_.weapon.spreadDeg = old.spreadDeg;
    s_.weapon.muzzleFlash = old.muzzleFlash;
    s_.weapon.muzzleFlashLeft = old.muzzleFlashLeft;
    s_.weapon.laserEnd = old.laserEnd;
    syncWeaponState();
    p_.shotTimer = p_.shotTimerLeft = p_.reloadRem = 0.0f;
    p_.shotInBurst = p_.shotInBurstLeft = 0;
    p_.shotQueued = p_.shotQueuedLeft = 0;
    p_.fireIdle = p_.fireIdleLeft = p_.fireIdleRight = 10.0f;
    p_.reloadWithChambered = p_.reloadWithChamberedLeft = false;
    p_.reloadCounter = 0;
    p_.reloadCounterSlot.fill(0);
    p_.underbarrelTimer = 0.0f;
    p_.switchTarget = -1;
    p_.switchTime = 0.0f;
    s_.player.swapRatio = 0.0f;
    s_.player.knifeEquipped = false;
    s_.player.knifeStabKind = 0;
    s_.player.mortarAiming = false;
    s_.player.mortarTargetValid = false;
    s_.player.mortarRoofBlocked = false;
    p_.shellsLoaded = 0;
    p_.pumpTimer = -1.0f;
    p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;
    p_.breathWant = false;
}

void Game::setBuild(const Build& build) {
    Loadout l = loadout_;
    l.buildOf(l.primary) = build;
    l.smoke = build.smoke;
    setLoadout(l);
}

void Game::setLoadout(const Loadout& loadout) {
    loadout_ = loadout;
    sanitize(loadout_, *values_);
    s_.activeWeapon = 0;
    p_.loanWeaponActive = false;
    p_.rentalWeaponSlot = 0;
    p_.savedLoanReloadCounter = 0;
    p_.loanWeaponSeed = 0;
    p_.loanWeaponBuild = Build{};
    p_.loanWeaponEmptyTimer = 0.0f;
    p_.loanWeaponWave = 0;
    p_.rouletteActive = false;
    p_.rouletteSlot = 0;
    p_.rouletteWeaponSeed = 0;
    p_.rouletteWeaponBuild = Build{};
    p_.rouletteTimer = 0.0f;
    p_.rouletteKills = 0;
    p_.rouletteSwapPending = false;
    p_.tempWepSaved = false;
    p_.tempWepSlot = 0;
    p_.savedTempReloadCounter = 0;
    p_.forbiddenMinigunSpin = 0.0f;
    p_.forbiddenMinigunSpinning = false;
    p_.forbiddenMinigunSoundCooldown = 0.0f;
    p_.forbiddenMinigunShotTimer = 0.0f;
    p_.forbiddenMinigunShotCounter = 0;
    p_.vexArmorApplied = false;
    p_.savedVexArmorMax = 0.0f;
    p_.vexCannonShotTimer = 0.0f;
    p_.vexCannonShotCounter = 0;
    s_.player.overdrive.tempWeapon = OverdriveTempWeapon::None;
    s_.player.overdrive.tempWeaponRemaining = 0.0f;
    s_.player.overdrive.rouletteSlot = 0;
    s_.player.overdrive.rouletteSeed = 0;
    p_.downedBackupPistolActive = false;
    p_.downedAkimboDisabled = false;
    p_.downedSingleBuild = Build{};
    p_.weaponBeforeDown = 0;
    s_.player.hasRentalWeapon = false;
    s_.player.rentalWeaponSlot = 255;
    s_.player.rentalWeaponSeed = 0;
    computeWeapons();
    s_.player.lethalKind = static_cast<std::uint8_t>(loadout_.lethal);
    s_.player.fieldKind = static_cast<std::uint8_t>(loadout_.field);
    s_.player.tacticalKind = tacticalToGrenadeKind(loadout_.effectiveTactical());
    refillWeapon();
    if (map_.waves && s_.waves.phase == WavePhase::Prep) equip();
}

// ---------------------------------------------------------------------------
// Weapon Switching
// ---------------------------------------------------------------------------

void Game::switchWeapon(const Input& e) {
    PlayerState& s = s_.player;
    if (p_.switchTarget < 0) {
        s.swapRatio = 0.0f;
        const int count = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int active = std::clamp(s_.activeWeapon, 0, count - 1);
        const int current = s.knifeEquipped ? SWITCH_TARGET_KNIFE : active;
        if (s.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg) return;
        int desired = -1;
        if (s.overdrive.tempWeapon == OverdriveTempWeapon::PeaShooter) {
            if (newlyPressed(e.buttons, p_.prevButtons, BTN_EQUIP_KNIFE)) {
                desired = s.knifeEquipped ? std::clamp(p_.tempWepSlot, 0, count - 1) : SWITCH_TARGET_KNIFE;
            }
        } else {
            if (newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_SWAP)) {
                if (s.knifeEquipped) desired = 0;
                else if (active + 1 < count) desired = active + 1;
                else desired = SWITCH_TARGET_KNIFE;
            }
            if (newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_1)) desired = 0;
            if (newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_2)) desired = 1;
            if (newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_3) && count >= 3) desired = 2;
            if (newlyPressed(e.buttons, p_.prevButtons, BTN_EQUIP_KNIFE)) {
                desired = s.knifeEquipped ? active : SWITCH_TARGET_KNIFE;
            }
        }
        if (desired < 0 || desired == current || s.dead || s.downed || s.bledOut || s.mantling) return;
        if (p_.knifeTime >= 0.0f || s.grenadeInHand != 0 || s.plateRatio > 0.0f || s.mortarAiming) return;

        p_.switchTarget = desired;
        p_.switchTime = 0.0f;
        const float drawTime = (desired == SWITCH_TARGET_KNIFE)
                                   ? values_->knife.drawTime
                                   : weapons_[static_cast<std::size_t>(desired)].drawTime;
        p_.switchDuration = std::max(drawTime * perk_.swapTimeFactor, 2.0f * DT);
        p_.switchSwapped = false;
        WeaponState& ws = s_.weapon;
        ws.reloading = false;
        ws.reloadRatio = 0.0f;
        ws.akimboReloadMask = 0;
        ws.underbarrelActive = false;
        p_.shotQueued = 0;
        p_.shotQueuedLeft = 0;
        p_.pumpTimer = -1.0f;
        ws.pumpRatio = 0.0f;
    }

    p_.switchTime += DT;
    const float half = 0.5f * p_.switchDuration;
    if (!p_.switchSwapped && p_.switchTime >= half) {
        swapWeapon(p_.switchTarget);
        p_.sinceWeaponSwitch = 0.0f;
        p_.switchSwapped = true;
        emit(EventKind::WeaponDraw, eye());
    }
    s.swapRatio = p_.switchTime < half ? p_.switchTime / half : std::max(1.0f - (p_.switchTime - half) / half, 0.0f);
    if (p_.switchTime >= p_.switchDuration - 0.5f * DT || s.dead) {
        if (!p_.switchSwapped) {
            swapWeapon(p_.switchTarget);
            p_.sinceWeaponSwitch = 0.0f;
        }
        p_.switchTarget = -1;
        s.swapRatio = 0.0f;
    }
}

void Game::swapWeapon(int target) {
    const int count = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int active = std::clamp(s_.activeWeapon, 0, count - 1);
    if (target == SWITCH_TARGET_KNIFE) {
        p_.reloadCounterSlot[static_cast<std::size_t>(active)] = p_.reloadCounter;
        s_.weapon.laserOn = false;
        s_.weapon.reloading = false;
        s_.weapon.reloadRatio = 0.0f;
        s_.weapon.akimboReloadMask = 0;
        s_.weapon.underbarrelActive = false;
        s_.weapon.muzzleFlash = 0.0f;
        s_.weapon.muzzleFlashLeft = 0.0f;
        s_.weapon.pumpRatio = 0.0f;
        s_.weapon.bipodDeployed = false;
        s_.weapon.bipodRatio = 0.0f;
        s_.weaponSlots[static_cast<std::size_t>(active)] = s_.weapon;
        s_.player.knifeEquipped = true;
        s_.player.adsRatio = 0.0f;
        s_.player.holdingBreath = false;
        syncWeaponState();
        p_.shotTimer = p_.shotTimerLeft = p_.reloadRem = 0.0f;
        p_.shotInBurst = p_.shotInBurstLeft = 0;
        p_.shotQueued = p_.shotQueuedLeft = 0;
        p_.fireIdle = p_.fireIdleLeft = p_.fireIdleRight = 10.0f;
        p_.reloadWithChambered = p_.reloadWithChamberedLeft = false;
        p_.underbarrelTimer = 0.0f;
        p_.shellsLoaded = 0;
        p_.pumpTimer = -1.0f;
        p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;
        p_.breathWant = false;
        return;
    }
    s_.player.knifeEquipped = false;
    target = std::clamp(target, 0, count - 1);
    p_.reloadCounterSlot[static_cast<std::size_t>(active)] = p_.reloadCounter;
    s_.weapon.laserOn = false;
    s_.weapon.reloading = false;
    s_.weapon.reloadRatio = 0.0f;
    s_.weapon.akimboReloadMask = 0;
    s_.weapon.underbarrelActive = false;
    s_.weapon.muzzleFlashLeft = 0.0f;
    s_.weaponSlots[static_cast<std::size_t>(active)] = s_.weapon;
    s_.activeWeapon = target;
    weapon_ = weapons_[static_cast<std::size_t>(target)];
    s_.weapon = s_.weaponSlots[static_cast<std::size_t>(target)];
    p_.reloadCounter = p_.reloadCounterSlot[static_cast<std::size_t>(target)];
    WeaponState& ws = s_.weapon;
    ws.akimbo = weapon_.akimbo;
    ws.reloading = false;
    ws.reloadRatio = 0.0f;
    ws.akimboReloadMask = 0;
    ws.underbarrelActive = false;
    ws.muzzleFlash = 0.0f;
    ws.muzzleFlashLeft = 0.0f;
    ws.pumpRatio = 0.0f;
    ws.bipodDeployed = false;
    ws.bipodRatio = 0.0f;
    ws.laserOn = false;
    s_.player.holdingBreath = false;
    syncWeaponState();
    p_.shotTimer = p_.shotTimerLeft = p_.reloadRem = 0.0f;
    p_.shotInBurst = p_.shotInBurstLeft = 0;
    p_.shotQueued = p_.shotQueuedLeft = 0;
    p_.fireIdle = p_.fireIdleLeft = p_.fireIdleRight = 10.0f;
    p_.reloadWithChambered = p_.reloadWithChamberedLeft = false;
    p_.underbarrelTimer = 0.0f;
    p_.shellsLoaded = 0;
    p_.pumpTimer = -1.0f;
    p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;
    p_.breathWant = false;
}

void Game::stepRecoilRecovery(float recoveryRate, float followSpeed, bool recovering, bool clearSway) {
    PlayerState& s = s_.player;
    const float pureYawBefore = s.recoilYaw - s.swayYaw;
    const float purePitchBefore = s.recoilPitch - s.swayPitch;
    if (clearSway) {
        s.swayYaw = 0.0f;
        s.swayPitch = 0.0f;
        p_.swayStrength = 0.0f;
    }
    s.recoilYaw = pureYawBefore;
    s.recoilPitch = purePitchBefore;
    if (recovering) {
        const float factor = std::exp(-recoveryRate * DT);
        p_.recoilTargetYaw *= factor;
        p_.recoilTargetPitch *= factor;
        if (std::fabs(p_.recoilTargetYaw) < 1.0e-6f) p_.recoilTargetYaw = 0.0f;
        if (std::fabs(p_.recoilTargetPitch) < 1.0e-6f) p_.recoilTargetPitch = 0.0f;
    }
    const float follow = 1.0f - std::exp(-followSpeed * DT);
    s.recoilYaw += (p_.recoilTargetYaw - s.recoilYaw) * follow;
    s.recoilPitch += (p_.recoilTargetPitch - s.recoilPitch) * follow;
    if (std::fabs(s.recoilYaw) < 1.0e-6f && p_.recoilTargetYaw == 0.0f) s.recoilYaw = 0.0f;
    if (std::fabs(s.recoilPitch) < 1.0e-6f && p_.recoilTargetPitch == 0.0f) s.recoilPitch = 0.0f;
    if (recovering) {
        const float dYaw = s.recoilYaw - pureYawBefore;
        const float dPitch = s.recoilPitch - purePitchBefore;
        if (std::fabs(s.recoilYaw) < std::fabs(pureYawBefore)) p_.recoilCarryYaw -= dYaw;
        if (std::fabs(s.recoilPitch) < std::fabs(purePitchBefore)) p_.recoilCarryPitch -= dPitch;
    }
}

void Game::handleWeapon(const Input& e) {
    const WeaponValues& w = weapon_;
    PlayerState& s = s_.player;
    WeaponState& ws = s_.weapon;
    ws.magazine = w.magazine;
    ws.akimbo = w.akimbo;
    if (!w.akimbo) {
        ws.ammoLeft = 0;
        ws.muzzleFlashLeft = 0.0f;
        ws.akimboReloadMask = 0;
    }
    ws.underbarrelKind = static_cast<int>(w.underbarrel);
    ws.underbarrelMag = underbarrelMag();
    ws.muzzleFlashStrength = w.muzzleFlashFactor;
    if (w.underbarrel == UnderbarrelKind::None) ws.underbarrelActive = false;
    if (!w.hasFireMode(ws.fireMode)) ws.fireMode = w.defaultFireMode();
    ws.weaponClass = static_cast<int>(w.weaponClass);

    const bool overchargeFever = (s_.overdrive.midWaveEvent == MidWaveEvent::OverchargeFever);
    const bool overdriveNoReload = overchargeFever || (s.overdrive.godModeRemaining > 0.0f) ||
                                   (s.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg);
    if (overdriveNoReload) {
        if (ws.reloading && !fieldNewLoadingSpecial()) {
            ws.reloading = false;
            ws.reloadRatio = 0.0f;
            ws.akimboReloadMask = 0;
            p_.reloadRem = 0.0f;
        }
        ws.ammo = std::max(ws.ammo, w.magazine);
        if (w.akimbo) ws.ammoLeft = std::max(ws.ammoLeft, w.magazine);
        if (ws.underbarrelMag > 0) {
            ws.underbarrelAmmo = std::max(ws.underbarrelAmmo, ws.underbarrelMag);
        }
    }

    const bool fireHeld = (e.buttons & BTN_FIRE) != 0;
    const bool fireNew = newlyPressed(e.buttons, p_.prevButtons, BTN_FIRE);
    const bool aimHeld = (e.buttons & BTN_AIM) != 0;
    const bool aimNew = newlyPressed(e.buttons, p_.prevButtons, BTN_AIM);
    const bool reloadNew = newlyPressed(e.buttons, p_.prevButtons, BTN_RELOAD);
    const bool canAct = this->actionable();

    // Combat knife, mortar designator, or sentry placement mode active: no firing, reloading, or laser.
    // Mortar designator allows slight RMB zoom via adsRatio; knife and sentry keep adsRatio at 0.
    if (s.knifeEquipped || s.mortarAiming || s.ksTurret.sentryPreview) {
        p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;
        p_.breathWant = false;
        s.holdingBreath = false;
        if (s.mortarAiming) {
            const bool mortarZoom = (e.buttons & BTN_AIM) != 0 && !s.dead && !s.downed && !s.bledOut &&
                                    !s.mantling && p_.knifeTime < 0.0f && s.grenadeInHand == 0 &&
                                    s.plateRatio <= 0.0f && s.revivingRatio <= 0.0f && s.stunRemaining <= 0.0f &&
                                    s.sprintRatio < 0.5f;
            s.adsRatio = approach(s.adsRatio, mortarZoom ? 1.0f : 0.0f, DT / 0.18f);
        } else {
            s.adsRatio = approach(s.adsRatio, 0.0f, DT / std::max(w.adsTime, 0.05f));
        }
        if (p_.sprinting && canAct) s.sprintRatio = std::min(s.sprintRatio + DT / 0.15f, 1.0f);
        else s.sprintRatio = std::max(s.sprintRatio - DT / 0.12f, 0.0f);
        ws.reloading = false;
        ws.reloadRatio = 0.0f;
        ws.akimboReloadMask = 0;
        ws.pumpRatio = 0.0f;
        ws.bipodDeployed = false;
        ws.bipodRatio = approach(ws.bipodRatio, 0.0f, DT / 0.18f);
        ws.laserOn = false;
        ws.muzzleFlash = std::max(ws.muzzleFlash - DT / 0.05f, 0.0f);
        ws.muzzleFlashLeft = std::max(ws.muzzleFlashLeft - DT / 0.05f, 0.0f);
        p_.shotTimer = std::max(p_.shotTimer - DT, 0.0f);
        p_.shotTimerLeft = std::max(p_.shotTimerLeft - DT, 0.0f);
        p_.fireIdle += DT;
        p_.fireIdleLeft += DT;
        p_.fireIdleRight += DT;
        p_.shotQueued = 0;
        p_.shotQueuedLeft = 0;
        p_.pumpTimer = -1.0f;
        stepRecoilRecovery(w.recoilRecovery, w.recoilSpeed, true, true);
        if (s.breathExhausted > 0.0f) s.breathExhausted = std::max(s.breathExhausted - DT, 0.0f);
        else s.breath = std::min(s.breath + DT / BREATH_RECOVERY, 1.0f);
        syncWeaponState();
        return;
    }

    // --- Fire mode (key V, whenever the weapon has >1 allowed fire mode) ---
    if (newlyPressed(e.buttons, p_.prevButtons, BTN_FIRE_MODE) && canAct && w.canSwitchFireMode()) {
        ws.fireMode = w.nextFireMode(ws.fireMode);
        p_.shotQueued = 0;
        p_.shotQueuedLeft = 0;
        emit(EventKind::FireModeSwitch, eye());
        events_.back().value = ws.fireMode;
    }
    // --- Underbarrel weapon (key X) ---
    if (newlyPressed(e.buttons, p_.prevButtons, BTN_UNDERBARREL) && canAct && !ws.reloading &&
        w.underbarrel != UnderbarrelKind::None) {
        ws.underbarrelActive = !ws.underbarrelActive;
        p_.shotQueued = 0;
        p_.shotQueuedLeft = 0;
        p_.underbarrelTimer = std::max(p_.underbarrelTimer, 0.25f);
        p_.shotTimer = std::max(p_.shotTimer, 0.25f);
        emit(EventKind::UnderbarrelSwitch, eye());
    }

    if (p_.sprinting && canAct) s.sprintRatio = std::min(s.sprintRatio + DT / 0.15f, 1.0f);
    else s.sprintRatio = std::max(s.sprintRatio - DT / std::max(w.sprintToFire, 0.01f), 0.0f);

    // --- Reloading ---
    const bool single = w.singleReload && !w.akimbo;
    auto shellDuration = [&]() {
        const float dur = w.reloadTime;
        return p_.shellsLoaded < w.fastShells ? dur * w.fastReloadFactor : dur;
    };
    auto startReload = [&]() {
        float dur = w.reloadTime;
        if (ws.underbarrelActive) {
            dur = (w.underbarrel == UnderbarrelKind::GrenadeLauncher ? values_->grenadeLauncher.reloadTime
                                                                    : values_->underbarrelShotgun.reloadTime) *
                  perk_.reloadFactor;
        } else if (single) {
            p_.shellsLoaded = 0;
            dur = shellDuration();
        } else {
            // Dual-mag cadence: 1st completed reload (counter 0) is fast, 2nd (counter 1) is normal.
            // Counter increments only on completion so cancelled reloads never flip client/server parity.
            if (p_.reloadCounter % 2 == 0) dur *= w.fastReloadFactor;
        }
        ws.chamberRatio = 0.0f;
        p_.reloadWithChambered = !ws.underbarrelActive && !w.openBolt && ws.ammo > 0;
        p_.reloadWithChamberedLeft = !ws.underbarrelActive && w.akimbo && !w.openBolt && ws.ammoLeft > 0;
        if (!ws.underbarrelActive && w.akimbo) {
            const int rCap = w.magazine + (p_.reloadWithChambered ? 1 : 0);
            const int lCap = w.magazine + (p_.reloadWithChamberedLeft ? 1 : 0);
            ws.akimboReloadMask = static_cast<std::uint8_t>(
                (ws.ammo < rCap ? EVENT_RELOAD_RIGHT : 0) | (ws.ammoLeft < lCap ? EVENT_RELOAD_LEFT : 0));
            const bool anyEmpty = (ws.ammo == 0 || ws.ammoLeft == 0);
            if (anyEmpty && w.reloadEmpty > 0.0f) {
                ws.chamberRatio = w.reloadEmpty / (dur + w.reloadEmpty);
                dur += w.reloadEmpty;
            }
        } else {
            ws.akimboReloadMask = 0;
            if (!ws.underbarrelActive && ws.ammo == 0 && w.reloadEmpty > 0.0f) {
                ws.chamberRatio = w.reloadEmpty / (dur + w.reloadEmpty);
                dur += w.reloadEmpty;
            }
        }
        ws.reloading = true;
        ws.reloadRatio = 0.0f;
        ws.reloadTime = 0.0f;
        p_.reloadRem = p_.reloadDuration = std::max(dur, 0.02f);
        p_.reloadUnderbarrel = ws.underbarrelActive;
        p_.shotQueued = 0;
        p_.shotQueuedLeft = 0;
        p_.pumpTimer = -1.0f;
        ws.pumpRatio = 0.0f;
        emit(EventKind::ReloadStart, eye());
        if (!ws.underbarrelActive && w.akimbo) {
            events_.back().value = EVENT_RELOAD_AKIMBO | static_cast<int>(ws.akimboReloadMask);
        }
        if (map_.waves && !pvpActive_ && !ws.underbarrelActive && !fieldNewLoadingSpecial() &&
            p_.kamikazeReloadCooldown <= 0.0f) {
            if (const int krTier = upgradeTier(RunUpgrade::KamikazeReload); krTier > 0) {
                triggerKamikazeReload(krTier);
                p_.kamikazeReloadCooldown = 2.0f;
            }
        }
    };
    if (ws.reloading && single && !p_.reloadUnderbarrel && !fieldNewLoadingSpecial() && fireNew && ws.ammo > 0) {
        ws.reloading = false;
        ws.reloadRatio = 0.0f;
        emit(EventKind::ReloadEnd, eye());
    }
    if (ws.reloading) ws.reloadTime += DT;
    if (ws.reloading && single && !p_.reloadUnderbarrel && !fieldNewLoadingSpecial()) {
        p_.reloadRem -= DT;
        const float prevFrac = ws.reloadRatio;
        ws.reloadRatio = std::clamp(1.0f - p_.reloadRem / p_.reloadDuration, 0.0f, 1.0f);
        const float pumpMid = 1.0f - 0.5f * ws.chamberRatio;
        if (ws.chamberRatio > 0.0f && prevFrac < pumpMid && ws.reloadRatio >= pumpMid) {
            emit(EventKind::Pump, eye());
            events_.back().value = 1; // 1 = chambering: no shell
        }
        if (s.dead) {
            ws.reloading = false;
            ws.reloadRatio = 0.0f;
        } else if (p_.reloadRem <= 0.0f) {
            ++ws.ammo;
            if (ws.reserve > 0) --ws.reserve;
            ++p_.shellsLoaded;
            emit(EventKind::ShellInsert, eye());
            ws.chamberRatio = 0.0f;
            const int maxSingle = w.magazine + (w.openBolt ? 0 : 1);
            if (ws.ammo < maxSingle && ws.reserve != 0) {
                p_.reloadRem = p_.reloadDuration = std::max(shellDuration(), 0.02f);
                ws.reloadRatio = 0.0f;
            } else {
                ws.reloading = false;
                ws.reloadRatio = 0.0f;
                emit(EventKind::ReloadEnd, eye());
            }
        }
    } else if (ws.reloading) {
        p_.reloadRem -= DT;
        const float prevFrac = ws.reloadRatio;
        ws.reloadRatio = std::clamp(1.0f - p_.reloadRem / p_.reloadDuration, 0.0f, 1.0f);
        if (ws.chamberRatio > 0.0f && !p_.reloadUnderbarrel) {
            const float from = 1.0f - ws.chamberRatio;
            const float back = from + 0.30f * ws.chamberRatio, fwd = from + 0.55f * ws.chamberRatio;
            if (prevFrac < back && ws.reloadRatio >= back) {
                emit(EventKind::Chamber, eye());
                events_.back().value = 0;
            }
            if (prevFrac < fwd && ws.reloadRatio >= fwd) {
                emit(EventKind::Chamber, eye());
                events_.back().value = 1;
            }
        }
        if (p_.reloadRem <= 0.0f || s.dead) {
            ws.reloading = false;
            ws.reloadRatio = 0.0f;
            ws.akimboReloadMask = 0;
            if (!s.dead) {
                if (fieldNewLoadingSpecial()) {
                    fieldNewCompleteSpecialMag();
                } else {
                    if (p_.reloadUnderbarrel) {
                        const int need = ws.underbarrelMag - ws.underbarrelAmmo;
                        const int take = ws.underbarrelReserve < 0 ? need : std::min(need, ws.underbarrelReserve);
                        ws.underbarrelAmmo += take;
                        if (ws.underbarrelReserve >= 0) ws.underbarrelReserve -= take;
                    } else if (w.akimbo) {
                        const int targetR = w.magazine + (!w.openBolt && p_.reloadWithChambered ? 1 : 0);
                        const int targetL = w.magazine + (!w.openBolt && p_.reloadWithChamberedLeft ? 1 : 0);
                        const int needR = std::max(targetR - ws.ammo, 0);
                        const int needL = std::max(targetL - ws.ammoLeft, 0);
                        const int totalNeed = needR + needL;
                        if (ws.reserve < 0 || ws.reserve >= totalNeed) {
                            ws.ammo += needR;
                            ws.ammoLeft += needL;
                            if (ws.reserve >= 0) ws.reserve -= totalNeed;
                        } else if (ws.reserve > 0) {
                            // Low reserve: balance both magazines fairly without losing or creating bullets.
                            int avail = ws.reserve;
                            int addR = 0, addL = 0;
                            if (needR > 0 && needL > 0) {
                                while (avail > 0 && (addR < needR || addL < needL)) {
                                    const bool canR = addR < needR;
                                    const bool canL = addL < needL;
                                    if (canL && (!canR || (ws.ammoLeft + addL) <= (ws.ammo + addR))) {
                                        ++addL;
                                    } else {
                                        ++addR;
                                    }
                                    --avail;
                                }
                            } else if (needR > 0) {
                                addR = std::min(needR, avail);
                                avail -= addR;
                            } else if (needL > 0) {
                                addL = std::min(needL, avail);
                                avail -= addL;
                            }
                            ws.ammo += addR;
                            ws.ammoLeft += addL;
                            ws.reserve = avail;
                        }
                        ++p_.reloadCounter;
                    } else {
                        const int need = w.magazine + (!w.openBolt && p_.reloadWithChambered ? 1 : 0) - ws.ammo;
                        const int take = ws.reserve < 0 ? need : std::min(need, ws.reserve);
                        ws.ammo += std::max(take, 0);
                        if (ws.reserve >= 0) ws.reserve -= std::max(take, 0);
                        ++p_.reloadCounter;
                    }
                    ws.chamberRatio = 0.0f;
                    emit(EventKind::ReloadEnd, eye());
                }
            }
        }
    }
    const bool pvpLocked = (pvpActive_ || s_.pvp.active) &&
                           (s_.pvp.phase == PvpPhase::Freeze || s_.pvp.phase == PvpPhase::RoundEnd ||
                            s_.pvp.phase == PvpPhase::MatchEnd);
    const bool magNotFull = ws.underbarrelActive
                                ? ws.underbarrelAmmo < ws.underbarrelMag
                                : (w.akimbo
                                       ? (ws.ammo < w.magazine + (!w.openBolt && ws.ammo > 0 ? 1 : 0) ||
                                          ws.ammoLeft < w.magazine + (!w.openBolt && ws.ammoLeft > 0 ? 1 : 0))
                                       : ws.ammo < w.magazine + (!w.openBolt && (single || ws.ammo > 0) ? 1 : 0));
    const bool hasReserve = ws.underbarrelActive ? ws.underbarrelReserve != 0 : ws.reserve != 0;
    const bool pumpDone = !w.pumpAction || ws.underbarrelActive || p_.shotTimer <= 0.0f;
    if (reloadNew && !pvpLocked && canAct && !ws.reloading && magNotFull && hasReserve && pumpDone) startReload();

    // --- ADS (disabled in Akimbo: RMB fires the right-hand weapon instead) ---
    const bool aiming = !w.akimbo && aimHeld && canAct && !ws.reloading && s.sprintRatio < 0.5f;
    s.adsRatio = w.akimbo ? 0.0f : approach(s.adsRatio, aiming ? 1.0f : 0.0f, DT / w.adsTime);

    // --- Bipod ---
    bool deployed = false;
    if (w.bipod && canAct && s.onGround && !s.sliding && s.adsRatio > 0.6f &&
        length(horizontal(s.moving)) < 1.0f) {
        if (s.crouchRatio > 0.8f) {
            deployed = true;
        } else {
            const Vec3 fwd{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            const RayHit rest = physics_.raycast(eye() + fwd * 0.75f, Vec3{0.0f, -1.0f, 0.0f}, 0.5f, true);
            deployed = rest.hit && rest.normal.y > 0.7f && rest.distance > 0.05f;
        }
    }
    if (deployed && !ws.bipodDeployed) emit(EventKind::BipodDeploy, eye());
    ws.bipodDeployed = deployed;
    ws.bipodRatio = approach(ws.bipodRatio, deployed ? 1.0f : 0.0f, DT / 0.18f);

    // --- Spread ---
    const float speedFrac = std::clamp(length(horizontal(s.moving)) / values_->player.walkSpeed, 0.0f, 1.5f);
    const float hip = w.hipSpread + w.moveSpread * speedFrac + (s.onGround ? 0.0f : w.airSpread);
    const float adsSpread = (ws.fireMode == FIRE_MODE_SEMI && w.fireModes)
                                ? w.adsSpread * values_->fireModes.semiAdsSpreadFactor
                                : w.adsSpread;
    ws.spreadDeg = lerp(hip, adsSpread, smoothstep(std::clamp(s.adsRatio / 0.80f, 0.0f, 1.0f)));
    if (ws.underbarrelActive && w.underbarrel == UnderbarrelKind::Shotgun) ws.spreadDeg = values_->underbarrelShotgun.spread;

    // --- Firing ---
    p_.flameZoneCooldown = std::max(p_.flameZoneCooldown - DT, 0.0f);
    float interval = 60.0f / w.fireRate;
    if (ws.fireMode == FIRE_MODE_BURST) interval /= std::max(w.burstFireRateFactor, 0.05f);
    const bool readyToFire = canAct && !ws.reloading && s.sprintRatio <= 0.001f;
    p_.sprintShotBuffer = std::max(p_.sprintShotBuffer - DT, 0.0f);
    p_.sprintShotBufferLeft = std::max(p_.sprintShotBufferLeft - DT, 0.0f);
    if (!canAct || ws.reloading || s.dead) {
        p_.sprintShotBuffer = 0.0f;
        p_.sprintShotBufferLeft = 0.0f;
    } else if (w.akimbo && !ws.underbarrelActive) {
        if (fireNew && s.sprintRatio > 0.001f) p_.sprintShotBufferLeft = 0.10f;
        if (aimNew && s.sprintRatio > 0.001f) p_.sprintShotBuffer = 0.10f;
    } else if (fireNew && s.sprintRatio > 0.001f && !ws.underbarrelActive) {
        p_.sprintShotBuffer = 0.10f;
    }

    if (!ws.underbarrelActive && w.akimbo) {
        // Akimbo CoD-style controls: BTN_FIRE (LMB) = left weapon, BTN_AIM (RMB) = right weapon.
        auto stepAkimboHand = [&](bool leftHand, bool held, bool newly, int& ammo,
                                  float& shotTimer, int& shotQueued, float& sprintBuf) -> int {
            bool wants = held || sprintBuf > 0.0f;
            if (ws.fireMode != FIRE_MODE_AUTO) {
                if (newly && shotQueued <= 0 && canAct && !ws.reloading) {
                    shotQueued = ws.fireMode == FIRE_MODE_BURST ? std::max(w.burstCount, 1) : 1;
                }
                if (!held && !readyToFire && sprintBuf <= 0.0f) shotQueued = 0;
                wants = shotQueued > 0;
            }
            shotTimer -= DT;
            if (!(wants && readyToFire)) shotTimer = std::max(shotTimer, 0.0f);
            int shotsNow = 0;
            while (wants && readyToFire && shotTimer <= 0.0f && ammo > 0 && shotsNow < 8) {
                ++shotsNow;
                fire(std::clamp(shotTimer + DT, 0.0f, DT), leftHand);
                shotTimer += interval;
                if (!overdriveNoReload) {
                    --ammo;
                } else {
                    ammo = std::max(ammo, w.magazine);
                }
                flushEndlessRushRefill();
                sprintBuf = 0.0f;
                if (ws.fireMode == FIRE_MODE_AUTO) {
                    if (!held) wants = false;
                } else {
                    shotQueued = std::max(shotQueued - 1, 0);
                    if (shotQueued <= 0) {
                        if (ws.fireMode == FIRE_MODE_BURST) {
                            const float baseInterval = 60.0f / std::max(w.fireRate, 60.0f);
                            shotTimer = std::max(shotTimer, baseInterval * values_->fireModes.burstPauseFactor);
                        }
                        wants = false;
                    }
                }
            }
            if (ammo == 0) {
                shotTimer = std::max(shotTimer, 0.0f);
                shotQueued = 0;
            }
            return shotsNow;
        };

        const int leftShots = stepAkimboHand(true, fireHeld, fireNew, ws.ammoLeft,
                                             p_.shotTimerLeft, p_.shotQueuedLeft, p_.sprintShotBufferLeft);
        const int rightShots = stepAkimboHand(false, aimHeld, aimNew, ws.ammo,
                                              p_.shotTimer, p_.shotQueued, p_.sprintShotBuffer);
        p_.fireIdle += DT;
        p_.fireIdleLeft += DT;
        p_.fireIdleRight += DT;
        if (canAct && !ws.reloading) {
            const bool leftDry = fireNew && leftShots == 0 && ws.ammoLeft == 0;
            const bool rightDry = aimNew && rightShots == 0 && ws.ammo == 0;
            if (leftDry) {
                emit(EventKind::DryFire, eye());
                events_.back().value = EVENT_HAND_AKIMBO | EVENT_HAND_LEFT;
            }
            if (rightDry) {
                emit(EventKind::DryFire, eye());
                events_.back().value = EVENT_HAND_AKIMBO;
            }
            if (ws.ammoLeft == 0 && ws.ammo == 0 && hasReserve) {
                if (leftDry || rightDry || p_.fireIdle > 0.25f) {
                    startReload();
                }
            }
        }
        ws.pumpRatio = 0.0f;
    } else if (!ws.underbarrelActive) {
        p_.shotTimerLeft = std::max(p_.shotTimerLeft - DT, 0.0f);
        p_.shotQueuedLeft = 0;
        bool wants = fireHeld || p_.sprintShotBuffer > 0.0f;
        if (ws.fireMode != FIRE_MODE_AUTO) {
            const bool canBuffer = !w.pumpAction || p_.shotTimer <= 0.15f;
            if (fireNew && p_.shotQueued <= 0 && canAct && !ws.reloading && canBuffer) {
                p_.shotQueued = ws.fireMode == FIRE_MODE_BURST ? std::max(w.burstCount, 1) : 1;
            }
            if (!fireHeld && !readyToFire && p_.sprintShotBuffer <= 0.0f) p_.shotQueued = 0;
            wants = p_.shotQueued > 0;
        }
        p_.shotTimer -= DT;
        if (!(wants && readyToFire)) p_.shotTimer = std::max(p_.shotTimer, 0.0f);
        int shotsNow = 0;
        while (wants && readyToFire && p_.shotTimer <= 0.0f && ws.ammo > 0 && shotsNow < 8) {
            ++shotsNow;
            fire(std::clamp(p_.shotTimer + DT, 0.0f, DT));
            p_.shotTimer += interval;
            if (!overdriveNoReload) {
                --ws.ammo;
            } else {
                ws.ammo = std::max(ws.ammo, w.magazine);
            }
            flushEndlessRushRefill();
            if ((actsLike(w.weaponClass, WeaponClass::Sniper) || actsLike(w.weaponClass, WeaponClass::Kar98k)) && ws.ammo == 0) {
                p_.pumpTimer = -1.0f;
                ws.pumpRatio = 0.0f;
                p_.shotTimer = 0.0f;
            }
            p_.sprintShotBuffer = 0.0f;
            if (ws.fireMode == FIRE_MODE_AUTO) {
                if (!fireHeld) wants = false;
            } else {
                p_.shotQueued = std::max(p_.shotQueued - 1, 0);
                if (p_.shotQueued <= 0) {
                    if (ws.fireMode == FIRE_MODE_BURST) {
                        const float baseInterval = 60.0f / std::max(w.fireRate, 60.0f);
                        p_.shotTimer = std::max(p_.shotTimer, baseInterval * values_->fireModes.burstPauseFactor);
                    }
                    wants = false;
                }
            }
        }
        if (ws.ammo == 0) {
            p_.shotTimer = std::max(p_.shotTimer, 0.0f);
            p_.shotQueued = 0;
        }
        p_.fireIdle += DT;
        p_.fireIdleLeft += DT;
        p_.fireIdleRight += DT;
        if (canAct && ws.ammo == 0 && !ws.reloading && pumpDone) {
            const float autoReloadDelay =
                (actsLike(w.weaponClass, WeaponClass::Sniper) || actsLike(w.weaponClass, WeaponClass::Kar98k)) ? 0.30f : 0.25f;
            if (fireNew && shotsNow == 0) {
                emit(EventKind::DryFire, eye());
                if (hasReserve) startReload();
            } else if (p_.fireIdle > autoReloadDelay && hasReserve) {
                startReload();
            }
        }
        if (w.pumpAction && p_.pumpTimer >= 0.0f) {
            p_.pumpTimer += DT;
            const float phase = p_.pumpTimer / std::max(interval, DT);
            if (!p_.pumpReported && phase >= 0.2f) {
                p_.pumpReported = true;
                emit(EventKind::Pump, eye());
            }
            ws.pumpRatio = phase < 0.2f ? 0.0f : std::sin(PI * std::clamp((phase - 0.2f) / 0.75f, 0.0f, 1.0f));
            if (phase >= 0.95f) {
                p_.pumpTimer = -1.0f;
                ws.pumpRatio = 0.0f;
            }
        } else {
            ws.pumpRatio = 0.0f;
        }
    } else {
        p_.shotTimer = std::max(p_.shotTimer - DT, 0.0f);
        p_.shotTimerLeft = std::max(p_.shotTimerLeft - DT, 0.0f);
        p_.underbarrelTimer = std::max(p_.underbarrelTimer - DT, 0.0f);
        bool fired = false;
        if (fireNew && readyToFire && p_.underbarrelTimer <= 0.0f) {
            if (ws.underbarrelAmmo > 0) {
                fireUnderbarrel(0.0f);
                if (!overdriveNoReload) {
                    --ws.underbarrelAmmo;
                } else {
                    ws.underbarrelAmmo = std::max(ws.underbarrelAmmo, ws.underbarrelMag);
                }
                p_.underbarrelTimer = w.underbarrel == UnderbarrelKind::Shotgun ? values_->underbarrelShotgun.fireInterval : 0.3f;
                fired = true;
            } else {
                emit(EventKind::DryFire, eye());
                if (hasReserve) startReload();
            }
        }
        p_.fireIdle += DT;
        p_.fireIdleLeft += DT;
        p_.fireIdleRight += DT;
        if (!fired && canAct && ws.underbarrelAmmo == 0 && !ws.reloading && p_.fireIdle > 0.4f && hasReserve) {
            startReload();
        }
    }

    // --- Recoil ---
    const bool recovering = p_.fireIdle > std::min(1.6f * interval, 0.18f);
    if (w.akimbo) {
        if (p_.fireIdleRight > 0.30f) p_.shotInBurst = 0;
        if (p_.fireIdleLeft > 0.30f) p_.shotInBurstLeft = 0;
    } else {
        if (p_.fireIdle > 0.30f) p_.shotInBurst = 0;
        p_.shotInBurstLeft = 0;
    }
    stepRecoilRecovery(w.recoilRecovery, w.recoilSpeed, recovering, false);
    handleSway(e, canAct, deployed);
    if (s.swayYaw != 0.0f || s.swayPitch != 0.0f) {
        s.recoilYaw += s.swayYaw;
        s.recoilPitch += s.swayPitch;
    }

    ws.muzzleFlash = std::max(ws.muzzleFlash - DT / 0.05f, 0.0f);
    ws.muzzleFlashLeft = std::max(ws.muzzleFlashLeft - DT / 0.05f, 0.0f);

    // --- Laser ---
    ws.laserOn = w.laser && !s.dead && !s.downed && !s.bledOut && !s.mantling && s.empRemaining <= 0.0f &&
                 p_.knifeTime < 0.0f && s.grenadeInHand == 0 && s.plateRatio <= 0.0f && s.throwRatio <= 0.0f &&
                 p_.switchTarget < 0;
    if (ws.laserOn) {
        const Vec3 dir = lookDirection(
            s.yaw + s.recoilYaw, std::clamp(s.pitch + s.recoilPitch, -MAX_PITCH, MAX_PITCH));
        const RayHit hit = physics_.raycast(eye(), dir, 150.0f);
        ws.laserEnd = hit.hit ? hit.pos : eye() + dir * 150.0f;
        float nearest = hit.hit ? hit.distance : 150.0f;
        for (const SoldierState& soldier : s_.soldiers) {
            if (!soldier.alive) continue;
            const Vec3 center = soldier.figure.pos + Vec3{0.0f, 0.9f, 0.0f};
            const float along = dot(center - eye(), dir);
            if (along < -2.0f || along > nearest + 2.0f || length(center - (eye() + dir * along)) > 2.0f) continue;
            for (const FigurePart& part : computePose(soldier.figure)) {
                if (part.kind == BodyPartKind::Weapon) continue;
                const float d = rayHitsBox(eye(), dir, part.world);
                if (d >= 0.0f && d < nearest) nearest = d;
            }
        }
        ws.laserEnd = eye() + dir * nearest;
    }
    syncWeaponState();
}

void Game::handleSway(const Input& e, bool canAct, bool bipodDeployed) {
    const WeaponValues& w = weapon_;
    PlayerState& s = s_.player;
    const bool sways = w.sway > 0.0f;
    const bool inAds = sways && canAct && s.adsRatio >= 0.45f && !s.dead;

    const bool sprintKey = (e.buttons & BTN_SPRINT) != 0;
    const bool adsKey = !w.akimbo && (e.buttons & BTN_AIM) != 0;
    if (newlyPressed(e.buttons, p_.prevButtons, BTN_SPRINT) && adsKey && !p_.sprinting) {
        p_.breathWant = true;
    }
    if (!sprintKey || !adsKey || p_.sprinting || s.dead || !canAct) {
        p_.breathWant = false;
    }
    if (inAds && !s.holdingBreath && s.breathExhausted <= 0.0f && s.breath > 0.2f && p_.breathWant) {
        s.holdingBreath = true;
        p_.breathWant = false;
        emit(EventKind::HoldBreath, eye());
    }
    if (s.holdingBreath && (!sprintKey || !inAds)) {
        s.holdingBreath = false;
        emit(EventKind::ReleaseBreath, eye());
    }
    if (s.holdingBreath) {
        s.breath -= DT / BREATH_DURATION;
        if (s.breath <= 0.0f) {
            s.breath = 0.0f;
            s.holdingBreath = false;
            s.breathExhausted = BREATH_EXHAUSTED;
            emit(EventKind::ReleaseBreath, eye());
            events_.back().value = 1;
        }
    } else if (s.breathExhausted > 0.0f) {
        s.breathExhausted = std::max(s.breathExhausted - DT, 0.0f);
    } else {
        s.breath = std::min(s.breath + DT / BREATH_RECOVERY, 1.0f);
    }

    float target = 0.0f;
    if (inAds) {
        float factor = lerp(1.0f, 0.5f, s.crouchRatio);
        const float speed = std::clamp(length(horizontal(s.moving)) / values_->player.walkSpeed, 0.0f, 1.5f);
        factor *= 1.0f + speed;
        if (bipodDeployed) factor = 0.1f;
        if (s.holdingBreath) factor *= 0.05f;
        else if (s.breathExhausted > 0.0f) factor *= 2.0f;
        target = degToRad(w.sway) * factor * smoothstep(std::clamp((s.adsRatio - 0.45f) / 0.55f, 0.0f, 1.0f));
    }
    if (!sways && p_.swayStrength == 0.0f) {
        s.swayYaw = s.swayPitch = 0.0f;
        return;
    }
    p_.swayStrength += (target - p_.swayStrength) * (1.0f - std::exp(-6.0f * DT));
    if (target == 0.0f && p_.swayStrength < 1.0e-6f) p_.swayStrength = 0.0f;
    p_.swayTime += DT;
    const float t = p_.swayTime;
    s.swayYaw = p_.swayStrength * (0.65f * std::sin(1.3f * t) + 0.35f * std::sin(2.9f * t + 1.7f));
    s.swayPitch = p_.swayStrength * 0.8f * (0.6f * std::sin(1.05f * t + 0.6f) + 0.4f * std::sin(2.3f * t + 2.4f));
    if (p_.swayStrength == 0.0f) s.swayYaw = s.swayPitch = 0.0f;
}

int Game::findBlock(Vec3 start, Vec3 dir, float distance, float* entry, float* exit) const {
    int best = -1;
    float bestDist = 1.0e9f;
    for (std::size_t i = 0; i < map_.blocks.size(); ++i) {
        if (map_.blocks[i].kind == BlockKind::Railing) continue;
        float en = 0.0f, ex = 0.0f;
        if (!rayThroughBox(start, dir, map_.blocks[i].modelMatrix(), &en, &ex)) continue;
        if (en - 0.01f > distance || distance + 0.002f > ex) continue;
        const float d = std::fabs(en - distance);
        if (d < bestDist) {
            bestDist = d;
            best = static_cast<int>(i);
            *entry = en;
            *exit = ex;
        }
    }
    return best;
}

Vec3 Game::traceBullet(Vec3 start, Vec3 dir, const BulletValues& k, float offset) {
    float fromDist = 0.0f;
    float factor = 1.0f;
    float rem = k.penetration;
    bool throughWall = false;
    std::array<int, 6> pierced{};
    int pierceCount = 0;
    for (int round = 0; round < 4 + k.pierceEnemies; ++round) {
        const Vec3 from = start + dir * fromDist;

        int bestSoldier = -1, bestPart = -1;
        float bestDist = SHOT_RANGE;
        for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
            const SoldierState& soldier = s_.soldiers[i];
            if (!soldier.alive) continue;
            if (std::find(pierced.begin(), pierced.begin() + pierceCount, static_cast<int>(i)) !=
                pierced.begin() + pierceCount) {
                continue;
            }
            const bool isVex = soldier.type == EnemyType::CommanderVex;
            const float vexScale = isVex ? std::max(1.0f, soldier.figure.bulk) : 1.0f;
            const Vec3 center = soldier.figure.pos + Vec3{0.0f, isVex ? (1.05f * vexScale) : 0.9f, 0.0f};
            const float broadRadius = isVex ? (2.2f * vexScale) : 2.0f;
            const float along = dot(center - from, dir);
            if (along < -broadRadius || length(center - (from + dir * along)) > broadRadius) continue;

            const FigurePose pose = computePose(soldier.figure);
            const bool helmetGone =
                (soldier.type == EnemyType::Juggernaut && !soldier.helmet) || soldier.type == EnemyType::K9;
            for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                if (pose[static_cast<std::size_t>(t)].kind == BodyPartKind::Weapon) continue;
                if (helmetGone && pose[static_cast<std::size_t>(t)].kind == BodyPartKind::Helmet) continue;
                float d = rayHitsBox(from, dir, hitBox(pose[static_cast<std::size_t>(t)]));
                if (d < 0.0f) continue;
                d += fromDist;
                if (d < bestDist) {
                    bestDist = d;
                    bestSoldier = static_cast<int>(i);
                    bestPart = t;
                }
            }
            if (soldier.type == EnemyType::Shieldbearer) {
                const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
                const Mat4 plates[4] = {sg.plateBottom, sg.plateTop, sg.plateLeft, sg.plateRight};
                for (const Mat4& p : plates) {
                    float d = rayHitsBox(from, dir, p);
                    if (d < 0.0f) continue;
                    d += fromDist;
                    if (d < bestDist) {
                        bestDist = d;
                        bestSoldier = static_cast<int>(i);
                        bestPart = PART_SHIELD_PLATE;
                    }
                }
                if (soldier.shieldWindow) {
                    float d = rayHitsBox(from, dir, sg.window);
                    if (d >= 0.0f && d + fromDist < bestDist) {
                        bestDist = d + fromDist;
                        bestSoldier = static_cast<int>(i);
                        bestPart = PART_SHIELD_WINDOW;
                    }
                }
            }
            if (soldier.type == EnemyType::Pyro && soldier.tankIntact) {
                const PyroTankGeometry tg = computePyroTank(soldier.figure);
                const float d = rayHitsBox(from, dir, tg.box);
                if (d >= 0.0f && d + fromDist < bestDist) {
                    bestDist = d + fromDist;
                    bestSoldier = static_cast<int>(i);
                    bestPart = PART_PYRO_TANK;
                }
            }
            if (soldier.type == EnemyType::Technician && soldier.droneActive) {
                const DroneGeometry dg = computeTechnicianDrone(soldier.figure);
                const float d = rayHitsBox(from, dir, dg.box);
                if (d >= 0.0f && d + fromDist < bestDist) {
                    bestDist = d + fromDist;
                    bestSoldier = static_cast<int>(i);
                    bestPart = PART_TECHNICIAN_DRONE;
                }
            }
            if (isVex) {
                const std::uint8_t mask = vexModuleMaskFor(i);
                auto checkVexModule = [&](std::uint8_t bit, int partId, const VexModuleGeometry& geom) {
                    if ((mask & bit) == 0) return;
                    const float d = rayHitsBox(from, dir, geom.box);
                    if (d >= 0.0f && d + fromDist < bestDist) {
                        bestDist = d + fromDist;
                        bestSoldier = static_cast<int>(i);
                        bestPart = partId;
                    }
                };
                checkVexModule(0x01u, PART_VEX_ROCKET_POD, computeVexRocketPod(soldier.figure));
                checkVexModule(0x02u, PART_VEX_MODULE_LEFT, computeVexEnergyModule(soldier.figure, true));
                checkVexModule(0x04u, PART_VEX_MODULE_RIGHT, computeVexEnergyModule(soldier.figure, false));
                checkVexModule(0x08u, PART_VEX_ARMOR, computeVexArmor(soldier.figure));
            }
        }

        const RayHit wall = physics_.raycast(from, dir, SHOT_RANGE - fromDist);
        const float wallDist = wall.hit ? fromDist + wall.distance : SHOT_RANGE;
        int ffSlot = -1, ffPart = -1;
        float ffDist = SHOT_RANGE;
        if (canPlayerHitOtherPlayers()) {
            const float dFf = rayHitsTeammate(from, dir, SHOT_RANGE - fromDist, activePlayer_, &ffSlot, &ffPart);
            if (ffSlot >= 0 && dFf >= 0.0f) ffDist = fromDist + dFf;
        }
        if (!s_.barrels.empty()) {
            int barrel = -1;
            const float d = rayHitsBarrel(from, dir, SHOT_RANGE - fromDist, &barrel);
            if (barrel >= 0 && fromDist + d <= wallDist + 0.02f && (bestSoldier < 0 || fromDist + d < bestDist) &&
                (ffSlot < 0 || fromDist + d < ffDist)) {
                const Vec3 pos = start + dir * (fromDist + d);
                emitImpact(EventKind::Impact, pos, {}, dir, 0.8f, offset);
                damageBarrel(static_cast<std::size_t>(barrel), k.damage * factor);
                return pos;
            }
        }
        if (!s_.sentries.empty()) {
            int sentry = -1;
            const float d = rayHitsSentry(from, dir, SHOT_RANGE - fromDist, &sentry);
            if (sentry >= 0 && fromDist + d <= wallDist + 0.02f && (bestSoldier < 0 || fromDist + d < bestDist) &&
                (ffSlot < 0 || fromDist + d < ffDist)) {
                const Vec3 pos = start + dir * (fromDist + d);
                damageSentry(static_cast<std::size_t>(sentry), k.damage * factor, pos, dir);
                return pos;
            }
        }
        if (ffSlot >= 0 && ffDist < wallDist && (bestSoldier < 0 || ffDist < bestDist)) {
            const BodyPartKind pt = static_cast<BodyPartKind>(ffPart);
            const bool head = pt == BodyPartKind::Head || pt == BodyPartKind::Helmet;
            const bool body = pt == BodyPartKind::Chest || pt == BodyPartKind::Hips;
            const Vec3 hitPos = start + dir * ffDist;
            if (pvpActive_) {
                const float dmg = computePvpBulletDamage(k, ffPart, ffDist, factor);
                damagePvpOpponent(ffSlot, dmg, start, hitPos, ffPart, HitKind::Bullet, throughWall);
            } else {
                const float zone = head ? k.headFactor : (body ? k.bodyFactor : k.limbFactor);
                float falloff = 1.0f;
                if (ffDist >= k.rangeMin) falloff = k.damageMinFactor;
                else if (ffDist > k.rangeFull) {
                    falloff = lerp(1.0f, k.damageMinFactor,
                                   (ffDist - k.rangeFull) / std::max(k.rangeMin - k.rangeFull, 0.01f));
                }
                damageTeammateFriendlyFire(ffSlot, k.damage * zone * falloff * factor, start, hitPos, head);
            }
            return hitPos;
        }
        if (bestSoldier >= 0 && bestDist < wallDist) {
            bulletThroughWall_ = throughWall;
            hitSoldier(static_cast<std::size_t>(bestSoldier), bestPart, bestDist, dir, k, factor);
            bulletThroughWall_ = false;
            if (bestPart == PART_SHIELD_PLATE || bestPart == PART_SHIELD_WINDOW ||
                bestPart == PART_PYRO_TANK || bestPart == PART_TECHNICIAN_DRONE ||
                (bestPart >= PART_VEX_ROCKET_POD && bestPart <= PART_VEX_ARMOR)) {
                return start + dir * bestDist;
            }
            if (pierceCount < k.pierceEnemies && pierceCount < static_cast<int>(pierced.size())) {
                pierced[static_cast<std::size_t>(pierceCount++)] = bestSoldier;
                factor *= k.pierceFactor;
                fromDist = bestDist + 0.01f;
                continue;
            }
            return start + dir * bestDist;
        }
        if (!wall.hit) return start + dir * SHOT_RANGE;

        emitImpact(EventKind::Impact, wall.pos, wall.normal, dir, 1.0f, offset);
        float entry = 0.0f, exit = 0.0f;
        const int block = findBlock(start, dir, wallDist, &entry, &exit);
        if (block >= 0) {
            const BlockKind type = map_.blocks[static_cast<std::size_t>(block)].kind;
            if (type == BlockKind::Target || type == BlockKind::TargetWall) {
                s_.marks.push_back({wall.pos, wall.normal});
                if (s_.marks.size() > MAX_BULLET_HOLES) s_.marks.erase(s_.marks.begin());
            }
        }
        const float thickness = exit - entry;
        if (block < 0 || rem <= 0.0f || thickness > rem) return wall.pos;

        emitImpact(EventKind::ExitHole, start + dir * exit, {}, dir, 1.0f, offset);
        throughWall = true;
        rem -= thickness;
        factor *= weapon_.penetrationDamageFactor;
        fromDist = exit + 0.005f;
    }
    return start + dir * fromDist;
}

void Game::fire(float offset, bool leftHand) {
    const WeaponValues& w = weapon_;
    PlayerState& s = s_.player;
    WeaponState& ws = s_.weapon;
    const BoolScope leftHandGuard(shotLeftHand_, w.akimbo && leftHand);
    p_.hitInShot = false;
    const SourceScope source(source_, {KillSource::Weapon, static_cast<int>(w.weaponClass)});
    const int killsBefore = s_.hud.kills;

    const float spread = degToRad(ws.spreadDeg) * std::sqrt(rng_.unit());
    const float around = 2.0f * PI * rng_.unit();
    const float yaw = s.yaw + s.recoilYaw + spread * std::cos(around);
    const float pitch = std::clamp(s.pitch + s.recoilPitch + spread * std::sin(around), -MAX_PITCH, MAX_PITCH);
    const Vec3 dir = lookDirection(yaw, pitch);
    const Vec3 start = eye();
    const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
    const float hip = 1.0f - smoothstep(s.adsRatio);
    const float handSide = w.akimbo ? (leftHand ? -0.18f : 0.18f) : (0.11f * hip);
    const int extraShots = upgradeTier(RunUpgrade::Multishot);
    const float extraSpreadRad = degToRad(std::max(values_->overdrive.multishotSpreadDeg, 0.2f));
    auto multishotDir = [&](int extraIdx, int totalExtra) {
        const float side = (extraIdx % 2 == 0) ? 1.0f : -1.0f;
        const float ring = 1.0f + 0.35f * static_cast<float>(extraIdx / 2);
        const float ang = (2.0f * PI * static_cast<float>(extraIdx)) / static_cast<float>(std::max(totalExtra, 1));
        const float offY = extraSpreadRad * ring * ((extraIdx == 0 && totalExtra == 1) ? 0.22f : std::sin(ang) * 0.45f);
        const float offX = extraSpreadRad * ring * (totalExtra == 1 ? 1.0f : side * (0.6f + 0.4f * std::abs(std::cos(ang))));
        return lookDirection(yaw + offX, std::clamp(pitch + offY, -MAX_PITCH, MAX_PITCH));
    };

    if (actsLike(w.weaponClass, WeaponClass::Flamethrower)) {
        fireFlamethrower(start, dir, offset);
        for (int m = 0; m < extraShots; ++m) {
            fireFlamethrower(start, multishotDir(m, extraShots), offset);
        }
        if (s_.hud.kills - killsBefore >= 2) awardMedal(Medal::Collateral);
    } else if (w.isProjectile) {
        const bool quadRpg = (s.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg);
        const int baseProj = quadRpg ? 4 : 1;
        const int totalProj = baseProj + extraShots;
        auto salvoDir = [&](int m) {
            if (quadRpg && m < 4) {
                constexpr float kYawOff[4] = {-1.15f, 1.15f, -1.15f, 1.15f};
                constexpr float kPitchOff[4] = {0.80f, 0.80f, -0.80f, -0.80f};
                return lookDirection(yaw + degToRad(kYawOff[m]),
                                     std::clamp(pitch + degToRad(kPitchOff[m]), -MAX_PITCH, MAX_PITCH));
            }
            if (m == 0) return dir;
            return multishotDir(m - baseProj, extraShots);
        };
        for (int m = 0; m < totalProj; ++m) {
            const Vec3 pDir = salvoDir(m);
            Grenade g;
            g.pos = start + pDir * 0.28f;
            const RayHit wall = physics_.raycast(start, pDir, 0.35f);
            if (wall.hit) g.pos = start;
            g.vel = pDir * w.projectileSpeed;
            g.kind = w.projectileEffect == ProjectileEffect::Explosion ? GRENADE_LAUNCHER : GRENADE_BOLT;
            g.weapon = static_cast<int>(w.weaponClass);
            g.owner = static_cast<std::int8_t>(activePlayer_);
            g.damage = w.damage;
            g.radius = w.explosionRadius;
            g.gravity = w.projectileGravity;
            g.selfDamageFactor = w.selfDamageFactor;
            g.burnDamage = w.burnDamagePerSec;
            g.burnDuration = w.burnDuration;
            g.armoredDamageFactor = w.armoredDamageFactor;
            g.unarmoredDamageFactor = w.unarmoredDamageFactor;
            g.boltEffect = static_cast<std::uint8_t>(w.projectileEffect);
            g.headFactor = w.headFactor;
            g.bodyFactor = w.bodyFactor;
            g.limbFactor = w.limbFactor;
            g.helmetPenetration = w.helmetPenetration;
            g.fuse = w.projectileFuse;
            g.fireZone = w.fireZone;
            s_.grenades.push_back(g);
        }
    } else {
        BulletValues k;
        k.damage = w.damage;
        k.headFactor = w.headFactor;
        k.bodyFactor = w.bodyFactor;
        k.limbFactor = w.limbFactor;
        k.rangeFull = w.rangeFull;
        k.rangeMin = w.rangeMin;
        k.damageMinFactor = w.minDamageFactor;
        k.penetration = w.penetration;
        k.ammoApplies = true;
        fieldNewBullet(k);
        if (w.pellets <= 1) {
            k.pierceEnemies = w.enemyPenetration;
            k.pierceFactor = w.enemyPenetrationFactor;
            const Vec3 end = traceBullet(start, dir, k, offset);
            if (w.tracer) {
                const Vec3 muzzle = start + dir * 0.9f + right * handSide + Vec3{0.0f, -0.05f - 0.07f * hip, 0.0f};
                s_.tracers.push_back({muzzle, end, 0.0f, true});
            }
            for (int m = 0; m < extraShots; ++m) {
                const Vec3 eDir = multishotDir(m, extraShots);
                const Vec3 eEnd = traceBullet(start, eDir, k, offset);
                if (w.tracer) {
                    const Vec3 muzzle = start + eDir * 0.9f + right * handSide + Vec3{0.0f, -0.05f - 0.07f * hip, 0.0f};
                    s_.tracers.push_back({muzzle, eEnd, 0.0f, true});
                }
            }
        } else {
            k.throwForce = SHOTGUN_THROW;
            const float cone = degToRad(w.pelletSpread + (extraShots > 0 ? values_->overdrive.multishotSpreadDeg : 0.0f));
            const int totalPellets = w.pellets + extraShots * std::max(w.pellets / 2, 1);
            for (int i = 0; i < totalPellets; ++i) {
                const float dist = cone * std::sqrt(rng_.unit());
                const float aroundP = 2.0f * PI * rng_.unit();
                const Vec3 r = lookDirection(yaw + dist * std::cos(aroundP),
                                       std::clamp(pitch + dist * std::sin(aroundP), -MAX_PITCH, MAX_PITCH));
                const Vec3 end = traceBullet(start, r, k, offset);
                if (w.tracer) {
                    const Vec3 muzzle = start + r * 0.9f + right * handSide + Vec3{0.0f, -0.05f - 0.07f * hip, 0.0f};
                    s_.tracers.push_back({muzzle, end, 0.0f, true});
                }
            }
        }
        if (s_.hud.kills - killsBefore >= 2) awardMedal(Medal::Collateral);
    }
    if (w.pumpAction) {
        p_.pumpTimer = 0.0f;
        p_.pumpReported = false;
    }

    const float odRecoil =
        s.overdriveRemaining > 0.0f ? std::clamp(values_->killstreaks.overdriveRecoilFactor, 0.1f, 1.0f) : 1.0f;
    float modeRecoil = 1.0f;
    if (ws.fireMode == FIRE_MODE_BURST && !w.forceBurst) {
        modeRecoil = values_->fireModes.burstRecoilFactor;
    } else if (ws.fireMode == FIRE_MODE_SEMI && w.fireModes) {
        modeRecoil = values_->fireModes.semiRecoilFactor;
    }
    const std::vector<RecoilStep>& pattern = w.recoilPattern;
    int& burstStep = (w.akimbo && leftHand) ? p_.shotInBurstLeft : p_.shotInBurst;
    if (!pattern.empty()) {
        const int count = static_cast<int>(pattern.size());
        int i = burstStep;
        if (i >= count) {
            const int loop = std::min(4, count);
            i = count - loop + (i - count) % loop;
        }
        const float factor = lerp(1.0f, w.recoilAdsFactor, s.adsRatio) * (ws.bipodDeployed ? w.bipodFactor : 1.0f) *
                             odRecoil * modeRecoil;
        const float sideSign = (w.akimbo && leftHand) ? -1.0f : 1.0f;
        p_.recoilTargetPitch += degToRad(w.recoilUp * pattern[static_cast<std::size_t>(i)].up) * factor;
        p_.recoilTargetYaw -= degToRad(w.recoilSide * pattern[static_cast<std::size_t>(i)].side * sideSign) * factor;
    }
    ++burstStep;
    p_.fireIdle = 0.0f;
    if (w.akimbo && leftHand) p_.fireIdleLeft = 0.0f;
    else p_.fireIdleRight = 0.0f;

    if (w.akimbo && leftHand) {
        ws.muzzleFlashLeft = 1.0f;
        ++ws.shotNumberLeft;
    } else {
        ws.muzzleFlash = 1.0f;
        ++ws.shotNumber;
    }
    const float kickScale = lerp(1.0f, w.adsCameraKickFactor, s.adsRatio) * odRecoil * modeRecoil;
    const float effKick = w.cameraKick * kickScale;
    s_.view.weaponKick = std::min(s_.view.weaponKick + 1.0f, 1.6f);
    s_.view.cameraKick = std::min(s_.view.cameraKick + effKick, 2.5f * std::max(effKick, 0.01f));
    const float rollSign = w.akimbo ? (leftHand ? -0.6f : 0.6f) : ((ws.shotNumber & 1) ? 0.6f : -0.6f);
    s_.view.cameraRoll += rollSign * effKick;
    if (w.isProjectile && w.projectileEffect == ProjectileEffect::Explosion) emit(EventKind::GrenadeLaunch, start, 1.0f, offset);
    else if (s.overdrive.tempWeapon == OverdriveTempWeapon::PeaShooter) emit(EventKind::PeaShooterShot, start, 1.0f, offset);
    else {
        emit(w.suppressor ? EventKind::ShotSuppressed : EventKind::Shot, start, 1.0f, offset);
        if (w.akimbo) {
            events_.back().value = EVENT_HAND_AKIMBO | (leftHand ? EVENT_HAND_LEFT : 0);
        }
    }
    sound(s.pos, values_->perception.hearRangeShot * w.loudness, true);
    if (pvpActive_ && !w.suppressor && !actsLike(w.weaponClass, WeaponClass::Crossbow)) {
        notifyPvpUnsuppressedShot(activePlayer_, s.pos);
    }
    ++s_.waves.shots;
    if (const int kind = static_cast<int>(w.weaponClass); kind >= 0 && kind < WEAPON_COUNTER_COUNT) {
        ++s_.hud.weapons[static_cast<std::size_t>(kind)].shots;
    }
}

void Game::fireUnderbarrel(float offset) {
    PlayerState& s = s_.player;
    WeaponState& ws = s_.weapon;
    const SourceScope source(source_, {KillSource::Weapon, static_cast<int>(weapon_.weaponClass)});
    const Vec3 start = eye();
    const float yaw = s.yaw + s.recoilYaw;
    const float pitch = std::clamp(s.pitch + s.recoilPitch, -MAX_PITCH, MAX_PITCH);
    float kick = 0.0f;

    if (weapon_.underbarrel == UnderbarrelKind::GrenadeLauncher) {
        const GrenadeLauncherValues& g = values_->grenadeLauncher;
        s_.grenades.push_back({start, lookDirection(yaw, pitch) * g.speed, 0.0f});
        s_.grenades.back().weapon = static_cast<int>(weapon_.weaponClass);
        s_.grenades.back().owner = static_cast<std::int8_t>(activePlayer_);
        s_.grenades.back().underbarrel = true;
        kick = g.recoilUp;
        emit(EventKind::GrenadeLaunch, start, 1.0f, offset);
    } else {
        const UnderbarrelShotgunValues& sh = values_->underbarrelShotgun;
        BulletValues k;
        k.damage = sh.damage;
        k.headFactor = k.bodyFactor = k.limbFactor = 1.0f;
        k.rangeFull = sh.rangeFull;
        k.rangeMin = sh.rangeMin;
        k.damageMinFactor = sh.minDamageFactor;
        k.throwForce = SHOTGUN_THROW;
        const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
        const int killsBefore = s_.hud.kills;
        shotUnderbarrel_ = true;
        for (int i = 0; i < sh.pellets; ++i) {
            const float spread = degToRad(sh.spread) * std::sqrt(rng_.unit());
            const float around = 2.0f * PI * rng_.unit();
            const Vec3 dir = lookDirection(
                yaw + spread * std::cos(around), std::clamp(pitch + spread * std::sin(around), -MAX_PITCH, MAX_PITCH));
            const Vec3 end = traceBullet(start, dir, k, offset);
            s_.tracers.push_back({start + dir * 0.9f + right * 0.08f + Vec3{0.0f, -0.12f, 0.0f}, end, 0.0f, true});
        }
        shotUnderbarrel_ = false;
        if (s_.hud.kills - killsBefore >= 2) awardMedal(Medal::Collateral);
        kick = sh.recoilUp;
        ws.muzzleFlash = 1.0f;
        ws.muzzleFlashStrength = 1.0f;
        emit(EventKind::ShotgunShot, start, 1.0f, offset);
    }

    const float odRecoil =
        s.overdriveRemaining > 0.0f ? std::clamp(values_->killstreaks.overdriveRecoilFactor, 0.1f, 1.0f) : 1.0f;
    p_.recoilTargetPitch += degToRad(kick) * lerp(1.0f, weapon_.recoilAdsFactor, s.adsRatio) * odRecoil;
    sound(s.pos, values_->perception.hearRangeShot, true);
    p_.fireIdle = 0.0f;
    ++ws.shotNumber;
    const float effKick = weapon_.cameraKick * lerp(1.0f, weapon_.adsCameraKickFactor, s.adsRatio) * odRecoil;
    s_.view.weaponKick = 1.6f;
    s_.view.cameraKick = std::min(s_.view.cameraKick + 2.0f * effKick, 3.0f * std::max(effKick, 0.01f));
}

} // namespace milly
