// Juggernaut Suit killstreak (20 kills): custom 6-barrel minigun (450 rounds), heavy bonus armor,
// and slower movement speed. Without the suit active, all hooks are neutral.
#include "core/game.h"

#include "core/game_helpers.h"
#include "core/net_bytes.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace net_bytes;
using namespace game_helpers;

struct KsJuggernautLogic {
    static const JuggernautSuitValues& values(const Game& gm) { return gm.values_->killstreaks.juggernaut; }

    // Approximate world position of the minigun muzzle (weapon hangs low on the right hip).
    static Vec3 muzzle(const Game& gm, Vec3 dir) {
        const PlayerState& s = gm.s_.player;
        const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
        return gm.eye() + dir * 0.95f + right * 0.14f + Vec3{0.0f, -0.32f, 0.0f};
    }

    static constexpr float ZOOM_TIME = 0.18f;
    static constexpr float SPIN_SOUND_COOLDOWN = 0.35f;
    static constexpr float SPINUP_SOUND_MAX_PREV = 0.85f;
    static constexpr float SPINDOWN_SOUND_MIN_PREV = 0.25f;

    // Housekeeping normally handled by handleWeapon(): no reload, no laser; recoil and sway decay.
    // Slight RMB zoom is allowed for the minigun (once equipped) and for the mortar laser targeter.
    // No sprinting while in the suit: keeping sprintShotBuffer > 0 prevents movePlayer() from sprinting.
    static void housekeeping(Game& gm, const Input& e, float equipRem, bool empty) {
        PlayerState& s = gm.s_.player;
        WeaponState& ws = gm.s_.weapon;
        const WeaponValues& w = gm.weapon_;
        gm.p_.sprinting = false;
        gm.p_.sprintShotBuffer = DT;
        gm.p_.breathWant = false;
        s.holdingBreath = false;
        const bool mortarZoom = s.mortarAiming && !s.dead && !s.downed && !s.bledOut && !s.mantling &&
                                s.stunRemaining <= 0.0f && s.sprintRatio < 0.5f;
        const bool minigunZoom = !s.mortarAiming && gm.actionable() && equipRem <= 0.0f && !empty &&
                                 s.sprintRatio <= 0.001f && !s.ksAirstrike.napalmAiming && !s.ksTurret.sentryPreview;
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
        gm.p_.shotQueued = 0;
        gm.p_.shotQueuedLeft = 0;
        gm.p_.pumpTimer = -1.0f;
        gm.stepRecoilRecovery(std::max(w.recoilRecovery, 4.0f), std::max(w.recoilSpeed, 8.0f), true, true);
        if (s.breathExhausted > 0.0f) s.breathExhausted = std::max(s.breathExhausted - DT, 0.0f);
        else s.breath = std::min(s.breath + DT / BREATH_RECOVERY, 1.0f);
    }

    static bool canFire(const Game& gm, float equipRem, bool empty) {
        const PlayerState& s = gm.s_.player;
        return gm.actionable() && equipRem <= 0.0f && !empty && s.ksJuggernaut.ammo > 0 &&
               s.sprintRatio <= 0.001f && !s.ksAirstrike.napalmAiming;
    }

    static void kick(Game& gm, int shot) {
        ViewState& a = gm.s_.view;
        a.weaponKick = std::min(a.weaponKick + 0.30f, 0.9f);
        a.cameraKick = std::min(a.cameraKick + 0.06f, 0.30f);
        a.cameraRoll += ((shot & 1) ? 0.10f : -0.10f);
    }

    static void fireShot(Game& gm, float offset) {
        PlayerState& s = gm.s_.player;
        KsJuggernautPlayerInternal& in = gm.p_.ksJuggernaut;
        const JuggernautSuitValues& w = values(gm);
        const Game::SourceScope source(gm.source_, {KillSource::Killstreak, static_cast<int>(KillstreakKind::JuggernautSuit)});
        gm.p_.hitInShot = false;

        const float spread = degToRad(w.spread) * std::sqrt(gm.rng_.unit());
        const float around = 2.0f * PI * gm.rng_.unit();
        const float yaw = s.yaw + s.recoilYaw + spread * std::cos(around);
        const float pitch =
            std::clamp(s.pitch + s.recoilPitch + spread * std::sin(around), -MAX_PITCH, MAX_PITCH);
        const Vec3 dir = lookDirection(yaw, pitch);

        Game::BulletValues b;
        b.damage = w.damage;
        b.headFactor = w.headFactor;
        b.bodyFactor = 1.0f;
        b.limbFactor = w.limbFactor;
        b.rangeFull = w.rangeFull;
        b.rangeMin = std::max(w.rangeMin, w.rangeFull + 0.01f);
        b.damageMinFactor = w.minDamageFactor;
        b.penetration = 0.0f;
        b.ammoApplies = false;
        const Vec3 end = gm.traceBullet(gm.eye(), dir, b, offset);

        ++in.shotCounter;
        const Vec3 muzz = muzzle(gm, dir);
        if (w.tracerEvery > 0 && in.shotCounter % w.tracerEvery == 0) {
            gm.s_.tracers.push_back({muzz, end, 0.0f, true});
        }
        kick(gm, in.shotCounter);
        gm.emit(EventKind::MinigunShot, muzz, 1.0f, offset);
        gm.events_.back().direction = dir;
        gm.sound(s.pos, gm.values_->perception.hearRangeShot, true);
    }

    static void unequip(Game& gm) {
        PlayerState& s = gm.s_.player;
        s.ksJuggernaut = KsJuggernautPlayer{};
        gm.p_.ksJuggernaut = KsJuggernautPlayerInternal{};
        gm.p_.sprintShotBuffer = 0.0f;
        gm.emit(EventKind::SuitOff, s.pos);
        if (s.dead || s.downed || s.bledOut) return;
        const int count = std::clamp(gm.s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int active = std::clamp(gm.s_.activeWeapon, 0, count - 1);
        gm.p_.switchTarget = active;
        gm.p_.switchDuration = std::max(2.0f * gm.weapons_[static_cast<std::size_t>(active)].drawTime, 2.0f * DT);
        gm.p_.switchTime = 0.5f * gm.p_.switchDuration;
        gm.p_.switchSwapped = true;
        s.swapRatio = 1.0f;
        gm.emit(EventKind::WeaponDraw, gm.eye());
    }
};

bool Game::ksJuggernautActivate(KillstreakKind kind, int slot) {
    (void)slot;
    if (kind != KillstreakKind::JuggernautSuit) return false;
    PlayerState& s = s_.player;
    KsJuggernautPlayer& j = s.ksJuggernaut;
    if (j.suitActive) return false;
    const bool free = !s.dead && !s.downed && !s.bledOut && !s.mantling && p_.knifeTime < 0.0f &&
                      s.grenadeInHand == 0 && s.plateRatio <= 0.0f && s.stimRatio <= 0.0f &&
                      s.revivingRatio <= 0.0f && !s.mortarAiming && !s.ksAirstrike.napalmAiming;
    if (!free) return false;
    const JuggernautSuitValues& w = KsJuggernautLogic::values(*this);
    j = KsJuggernautPlayer{};
    j.suitActive = true;
    j.ammo = std::max(w.ammo, 1);
    j.armor = j.armorMax = std::max(w.bonusArmor, 1.0f);
    j.remaining = w.duration;
    p_.ksJuggernaut = KsJuggernautPlayerInternal{};
    p_.ksJuggernaut.equipRem = w.equipTime;
    p_.switchTarget = -1;
    s.swapRatio = 0.0f;
    s.knifeEquipped = false;
    p_.sprinting = false;
    p_.sprintShotBuffer = DT;
    s.adsRatio = 0.0f;
    s.holdingBreath = false;
    s_.weapon.reloading = false;
    s_.weapon.reloadRatio = 0.0f;
    s_.weapon.laserOn = false;
    p_.shotQueued = 0;
    p_.pumpTimer = -1.0f;
    emit(EventKind::SuitOn, s.pos);
    return true;
}

void Game::ksJuggernautPlayerTick() {
    PlayerState& s = s_.player;
    KsJuggernautPlayer& j = s.ksJuggernaut;
    KsJuggernautPlayerInternal& in = p_.ksJuggernaut;
    if (!j.suitActive) return;
    if (s.dead || s.downed || s.bledOut) {
        KsJuggernautLogic::unequip(*this);
        return;
    }
    const JuggernautSuitValues& w = KsJuggernautLogic::values(*this);
    in.equipRem = std::max(in.equipRem - DT, 0.0f);
    if (w.duration > 0.0f) {
        j.remaining = std::max(j.remaining - DT, 0.0f);
        if (j.remaining <= 0.0f) {
            KsJuggernautLogic::unequip(*this);
            return;
        }
    }
    if (in.emptyRem >= 0.0f) {
        in.emptyRem -= DT;
        if (in.emptyRem < 0.0f) {
            KsJuggernautLogic::unequip(*this);
            return;
        }
    }
    // Heavy footsteps: each footstep of this player this tick gets a muffled suit step added.
    std::size_t n = events_.size();
    for (std::size_t i = 0; i < n; ++i) {
        const Event ev = events_[i];
        if ((ev.kind == EventKind::Footstep || ev.kind == EventKind::FootstepMetal) &&
            ev.player == static_cast<std::int8_t>(activePlayer_)) {
            emit(EventKind::SuitHit, ev.pos, ev.strength);
            events_.back().value = 1;
        }
    }
}

bool Game::ksJuggernautWeapon(const Input& e) {
    PlayerState& s = s_.player;
    KsJuggernautPlayer& j = s.ksJuggernaut;
    if (!j.suitActive) return false;
    KsJuggernautPlayerInternal& in = p_.ksJuggernaut;
    const JuggernautSuitValues& w = KsJuggernautLogic::values(*this);
    KsJuggernautLogic::housekeeping(*this, e, in.equipRem, in.emptyRem >= 0.0f);

    in.spinSoundCooldown = std::max(in.spinSoundCooldown - DT, 0.0f);
    const bool trigger = (e.buttons & BTN_FIRE) != 0;
    const bool wants = trigger && KsJuggernautLogic::canFire(*this, in.equipRem, in.emptyRem >= 0.0f);
    const float prev = j.spinUp;
    if (wants) j.spinUp = std::min(j.spinUp + DT / std::max(w.spinupTime, DT), 1.0f);
    else j.spinUp = std::max(j.spinUp - DT / std::max(w.spindownTime, DT), 0.0f);
    if (wants && !in.spinning) {
        in.spinning = true;
        if (prev < KsJuggernautLogic::SPINUP_SOUND_MAX_PREV && in.spinSoundCooldown <= 0.0f) {
            in.spinSoundCooldown = KsJuggernautLogic::SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpinup, KsJuggernautLogic::muzzle(*this, lookDirection(s.yaw, s.pitch)), prev);
        }
    } else if (!wants && in.spinning) {
        in.spinning = false;
        if (prev > KsJuggernautLogic::SPINDOWN_SOUND_MIN_PREV && in.spinSoundCooldown <= 0.0f) {
            in.spinSoundCooldown = KsJuggernautLogic::SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpindown, KsJuggernautLogic::muzzle(*this, lookDirection(s.yaw, s.pitch)),
                 std::max(prev, 0.05f));
        }
    }

    j.firing = false;
    if (wants && j.spinUp >= 1.0f) {
        const float interval = 60.0f / std::max(w.fireRate, 1.0f);
        in.shotTimer -= DT;
        while (in.shotTimer <= 0.0f && j.ammo > 0) {
            KsJuggernautLogic::fireShot(*this, std::clamp(in.shotTimer + DT, 0.0f, DT));
            in.shotTimer += interval;
            --j.ammo;
        }
        j.firing = true;
        if (j.ammo <= 0) {
            j.ammo = 0;
            in.emptyRem = std::max(w.spindownTime, 0.1f);
            in.spinning = false;
            emit(EventKind::MinigunEmpty, KsJuggernautLogic::muzzle(*this, lookDirection(s.yaw, s.pitch)));
        }
    } else {
        in.shotTimer = 0.0f;
    }
    return true;
}

float Game::ksJuggernautDamage(float damage) {
    PlayerState& s = s_.player;
    KsJuggernautPlayer& j = s.ksJuggernaut;
    if (!j.suitActive) return damage;
    const JuggernautSuitValues& w = KsJuggernautLogic::values(*this);
    damage *= std::clamp(w.damageFactor, 0.0f, 1.0f);
    const float absorbed = std::min(j.armor, damage);
    j.armor -= absorbed;
    damage -= absorbed;
    s_.hud.damageTaken += absorbed;
    if (absorbed > 0.0f) {
        s_.hud.damageFlash = std::max(s_.hud.damageFlash, 0.30f);
        emit(EventKind::SuitHit, s.pos, j.armorMax > 0.0f ? j.armor / j.armorMax : 0.0f);
    }
    if (j.armor <= 0.5f) KsJuggernautLogic::unequip(*this);
    return damage;
}

float Game::ksJuggernautSpeedFactor() const {
    const KsJuggernautPlayer& j = s_.player.ksJuggernaut;
    return j.suitActive ? std::clamp(KsJuggernautLogic::values(*this).speedFactor, 0.1f, 2.0f) : 1.0f;
}

bool Game::ksJuggernautClientPrediction(const Input& e) {
    PlayerState& s = s_.player;
    KsJuggernautPlayer& j = s.ksJuggernaut;
    KsJuggernautPlayerInternal& in = p_.ksJuggernaut;
    if (!j.suitActive) {
        if (in.clientActive) p_.sprintShotBuffer = 0.0f;
        in = KsJuggernautPlayerInternal{};
        return false;
    }
    const JuggernautSuitValues& w = KsJuggernautLogic::values(*this);
    if (!in.clientActive) {
        in.clientActive = true;
        in.clientEquipRem = w.equipTime;
        in.clientSpinUp = 0.0f;
        in.clientShotTimer = 0.0f;
        p_.switchTarget = -1;
        s.swapRatio = 0.0f;
        s.adsRatio = 0.0f;
        s_.weapon.reloading = false;
        s_.weapon.reloadRatio = 0.0f;
        p_.reloadRem = 0.0f;
        p_.shotQueued = 0;
        p_.pumpTimer = -1.0f;
    }
    in.clientEquipRem = std::max(in.clientEquipRem - DT, 0.0f);
    in.clientSpinSoundCooldown = std::max(in.clientSpinSoundCooldown - DT, 0.0f);
    KsJuggernautLogic::housekeeping(*this, e, in.clientEquipRem, j.ammo <= 0);

    const bool trigger = (e.buttons & BTN_FIRE) != 0;
    const bool wants = trigger && KsJuggernautLogic::canFire(*this, in.clientEquipRem, false);
    const Vec3 look = lookDirection(s.yaw, s.pitch);
    const float prev = in.clientSpinUp;
    if (wants) in.clientSpinUp = std::min(in.clientSpinUp + DT / std::max(w.spinupTime, DT), 1.0f);
    else in.clientSpinUp = std::max(in.clientSpinUp - DT / std::max(w.spindownTime, DT), 0.0f);
    if (j.ammo <= 0 && !in.clientEmptyReported) {
        in.clientEmptyReported = true;
        in.clientSpinning = false;
        emit(EventKind::MinigunEmpty, KsJuggernautLogic::muzzle(*this, look));
    }
    if (wants && !in.clientSpinning) {
        in.clientSpinning = true;
        if (prev < KsJuggernautLogic::SPINUP_SOUND_MAX_PREV && in.clientSpinSoundCooldown <= 0.0f) {
            in.clientSpinSoundCooldown = KsJuggernautLogic::SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpinup, KsJuggernautLogic::muzzle(*this, look), prev);
        }
    } else if (!wants && in.clientSpinning) {
        in.clientSpinning = false;
        if (prev > KsJuggernautLogic::SPINDOWN_SOUND_MIN_PREV && in.clientSpinSoundCooldown <= 0.0f) {
            in.clientSpinSoundCooldown = KsJuggernautLogic::SPIN_SOUND_COOLDOWN;
            emit(EventKind::MinigunSpindown, KsJuggernautLogic::muzzle(*this, look), std::max(prev, 0.05f));
        }
    }
    bool firing = false;
    if (wants && in.clientSpinUp >= 1.0f) {
        const float interval = 60.0f / std::max(w.fireRate, 1.0f);
        in.clientShotTimer -= DT;
        while (in.clientShotTimer <= 0.0f) {
            ++in.shotCounter;
            KsJuggernautLogic::kick(*this, in.shotCounter);
            emit(EventKind::MinigunShot, KsJuggernautLogic::muzzle(*this, look), 1.0f,
                 std::clamp(in.clientShotTimer + DT, 0.0f, DT));
            events_.back().direction = look;
            in.clientShotTimer += interval;
        }
        firing = true;
    } else {
        in.clientShotTimer = 0.0f;
    }
    j.spinUp = in.clientSpinUp;
    j.firing = firing;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Network (Protocol v14+)
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t ksJuggernautTeammateBits(const KsJuggernautPlayer& s) {
    return static_cast<std::uint8_t>((s.suitActive ? 1u : 0u) | (s.suitActive && s.firing ? 2u : 0u));
}

bool hasKsJuggernautPlayer(const KsJuggernautPlayer& s) {
    return s.suitActive || s.spinUp > 0.005f;
}

void writeKsJuggernautPlayer(Writer& w, const KsJuggernautPlayer& s) {
    w.u8(static_cast<std::uint8_t>((s.suitActive ? 1u : 0u) | (s.firing ? 2u : 0u)));
    w.uvar(static_cast<std::uint32_t>(std::max(s.ammo, 0)));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.armor, 0.0f, 65535.0f)), 0l, 65535l)));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.armorMax, 0.0f, 65535.0f)), 0l, 65535l)));
    w.u8(packNorm8(s.spinUp));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.remaining, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
}

bool readKsJuggernautPlayer(Reader& r, KsJuggernautPlayer& s) {
    s = KsJuggernautPlayer{};
    std::uint8_t f = 0, spinUp = 0;
    std::uint32_t ammo = 0;
    std::uint16_t ar = 0, arMax = 0, rem = 0;
    if (!r.u8(f) || !r.uvar(ammo) || !r.u16(ar) || !r.u16(arMax) || !r.u8(spinUp) || !r.u16(rem)) return false;
    s.suitActive = (f & 1u) != 0u;
    s.firing = (f & 2u) != 0u;
    s.ammo = static_cast<int>(std::min<std::uint32_t>(ammo, 100000u));
    s.armor = static_cast<float>(ar);
    s.armorMax = static_cast<float>(arMax);
    s.spinUp = unpackNorm8(spinUp);
    s.remaining = static_cast<float>(rem) * 0.1f;
    return true;
}

bool hasKsJuggernautWorld(const KsJuggernautWorld& w) {
    return w.reserved != 0;
}

void writeKsJuggernautWorld(Writer& w, const KsJuggernautWorld& world) {
    w.u8(world.reserved);
}

bool readKsJuggernautWorld(Reader& r, KsJuggernautWorld& world) {
    world = KsJuggernautWorld{};
    return r.u8(world.reserved);
}

} // namespace milly
