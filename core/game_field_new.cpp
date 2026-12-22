// Field equipment: Medic Station, Special Magazine, Emergency Adrenaline.
#include "core/game.h"

#include "core/game_helpers.h"
#include "core/net_bytes.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace net_bytes;
using namespace game_helpers;

namespace {

constexpr float MEDIC_HUM_INTERVAL = 1.2f;     // seconds between hum pulses (EventKind::MedicHeals)
constexpr float MEDIC_HEIGHT_TOLERANCE = 2.4f; // vertical meters: ring applies on roughly the same floor

FieldUpgradeKind fieldKindOf(const PlayerState& s) {
    return static_cast<FieldUpgradeKind>(std::clamp(static_cast<int>(s.fieldKind), 0, FIELD_COUNT - 1));
}

} // namespace

struct FieldNewLogic {
    // Is a player at this position inside a station's ring? Requires clear LOS between case and player.
    static bool inRing(const Game& gm, Vec3 pos, bool downed = false) {
        const float radius = std::max(gm.values_->medicStation.radius, 0.1f);
        const Vec3 chest = pos + Vec3{0.0f, downed ? 0.45f : 1.0f, 0.0f};
        for (const MedicStation& st : gm.s_.fieldKs.field.stations) {
            if (st.age >= st.duration) continue;
            if (std::fabs(pos.y - st.pos.y) > MEDIC_HEIGHT_TOLERANCE) continue;
            if (horizontalDistance(pos, st.pos) > radius) continue;
            const Vec3 box = st.pos + Vec3{0.0f, 0.45f, 0.0f};
            const Vec3 d = chest - box;
            const float l = length(d);
            if (l > 0.3f) {
                const RayHit sight = gm.physics_.raycast(box, d * (1.0f / l), l);
                if (sight.hit && sight.distance < l - 0.3f) continue;
            }
            return true;
        }
        return false;
    }

    // Can the weapon in hand load special ammo? (Projectile weapons, flamethrower, knife, and suit cannot.)
    static bool weaponEligible(const Game& gm) {
        const PlayerState& s = gm.s_.player;
        if (s.knifeEquipped || s.ksJuggernaut.suitActive) return false;
        const WeaponValues& w = gm.weapon_;
        if (w.isProjectile || actsLike(w.weaponClass, WeaponClass::Flamethrower) || actsLike(w.weaponClass, WeaponClass::Rpg)) return false;
        return w.magazine > 0;
    }

    static void cancelSpecialReload(FieldExtraPlayerInternal& in) {
        in.smLoadingSpecial = false;
        in.smLoadSlot = -1;
        in.smLoadKind = -1;
    }

    static void clearSpecialMag(FieldExtraPlayerInternal& in, FieldExtraPlayer& f) {
        in.smSlot = -1;
        in.smKind = -1;
        in.smRounds = 0;
        in.smMagsRemaining = 0;
        in.smLastAmmo = 0;
        in.smRefill = false;
        f.specialMagRounds = 0;
    }

    static void endSpecialMag(Game& gm, bool reportEmpty) {
        FieldExtraPlayerInternal& in = gm.p_.fieldExtra;
        const bool wasActive = in.smSlot >= 0;
        clearSpecialMag(in, gm.s_.player.fieldExtra);
        if (wasActive && reportEmpty) {
            gm.emit(EventKind::SpecialMagEmpty, gm.eye());
            gm.events_.back().value = 0;
        }
    }

    static int totalMagAmmo(const WeaponState& ws) { return ws.akimbo ? (ws.ammo + ws.ammoLeft) : ws.ammo; }

    // Per tick: sync special rounds with the magazine (held or stowed weapon).
    static void maintainSpecialMag(Game& gm) {
        FieldExtraPlayerInternal& in = gm.p_.fieldExtra;
        PlayerState& s = gm.s_.player;
        if (in.smLoadingSpecial) {
            const bool valid = !s.dead && !s.downed && !s.bledOut && !s.knifeEquipped &&
                               !s.ksJuggernaut.suitActive && !gm.s_.weapon.underbarrelActive &&
                               gm.s_.activeWeapon == in.smLoadSlot &&
                               static_cast<int>(gm.weapon_.weaponClass) == in.smLoadKind &&
                               gm.s_.weapon.reloading && !gm.p_.reloadUnderbarrel;
            if (!valid) cancelSpecialReload(in);
        }
        if (in.smSlot < 0) {
            s.fieldExtra.specialMagRounds = 0;
            return;
        }
        if (s.dead || s.downed || s.bledOut) {
            endSpecialMag(gm, false);
            return;
        }
        const int slot = std::clamp(in.smSlot, 0, MAX_WEAPON_SLOTS - 1);
        const bool inHand = !s.knifeEquipped && gm.s_.activeWeapon == slot;
        const WeaponClass kind = inHand ? gm.weapon_.weaponClass : gm.weapons_[static_cast<std::size_t>(slot)].weaponClass;
        if (static_cast<int>(kind) != in.smKind || slot >= gm.s_.weaponCount) {
            endSpecialMag(gm, false);
            return;
        }
        if (inHand) {
            const WeaponState& ws = gm.s_.weapon;
            const int curAmmo = totalMagAmmo(ws);
            const bool mainReloading = ws.reloading && !gm.p_.reloadUnderbarrel && !in.smLoadingSpecial;
            if (mainReloading && !in.smRefill) {
                if (in.smMagsRemaining > 0) {
                    --in.smMagsRemaining;
                    in.smRefill = true;
                } else {
                    endSpecialMag(gm, false);
                    return;
                }
            }
            if (in.smRefill) {
                if (!mainReloading) {
                    in.smRefill = false;
                    if (curAmmo > in.smLastAmmo) in.smRounds = curAmmo;
                }
            } else if (curAmmo > in.smLastAmmo) {
                endSpecialMag(gm, false);
                return;
            }
            in.smRounds = std::min(in.smRounds, curAmmo);
            in.smLastAmmo = curAmmo;
            if (in.smRounds <= 0 && !in.smRefill) {
                endSpecialMag(gm, true);
                return;
            }
            s.fieldExtra.specialMagRounds = in.smRefill ? 0 : in.smRounds;
        } else {
            const WeaponState& ps = gm.s_.weaponSlots[static_cast<std::size_t>(slot)];
            const int curAmmo = totalMagAmmo(ps);
            if (curAmmo > in.smLastAmmo && !in.smRefill) {
                endSpecialMag(gm, false);
                return;
            }
            in.smRounds = std::min(in.smRounds, curAmmo);
            in.smLastAmmo = curAmmo;
            if (in.smRounds <= 0 && !in.smRefill) {
                endSpecialMag(gm, false);
                return;
            }
            s.fieldExtra.specialMagRounds = 0;
        }
    }

    // Explosions since last world tick damage stations (each explosion hits once; walls protect).
    static void explosionsHitStations(Game& gm) {
        FieldExtraWorldInternal& wi = gm.fieldNewWorld_;
        const std::vector<Explosion>& all = gm.s_.explosions;
        std::size_t newFrom = 0;
        for (const float oldAge : wi.explosionAges) {
            const float now = oldAge + DT;
            if (now > 0.6f) continue;
            if (newFrom >= all.size() || all[newFrom].age != now) break;
            ++newFrom;
        }
        std::vector<MedicStation>& stations = gm.s_.fieldKs.field.stations;
        const float fullDmg = std::max(gm.values_->medicStation.explosionDamage, 0.0f);
        for (std::size_t i = newFrom; i < all.size(); ++i) {
            const Explosion& e = all[i];
            if (e.age > 1.5f * DT) continue;
            if (stations.empty() || fullDmg <= 0.0f || e.radius <= 0.0f) continue;
            for (MedicStation& st : stations) {
                if (st.health <= 0.0f) continue;
                const Vec3 center = st.pos + Vec3{0.0f, 0.25f, 0.0f};
                const float d = length(center - e.pos);
                if (d >= e.radius) continue;
                if (d > 0.3f) {
                    const RayHit sight = gm.physics_.raycast(e.pos, normalized(center - e.pos), d);
                    if (sight.hit && sight.distance < d - 0.35f) continue;
                }
                st.health -= fullDmg * (1.0f - d / e.radius);
                if (st.health <= 0.0f) {
                    st.health = -1.0f;
                }
            }
        }
        wi.explosionAges.clear();
        for (const Explosion& e : all) wi.explosionAges.push_back(e.age);
    }

    static void updatePlayerInRing(Game& gm, PlayerState& s) {
        const bool alive = !s.dead && !s.bledOut;
        const bool inside = alive && !gm.s_.fieldKs.field.stations.empty() && inRing(gm, s.pos, s.downed);
        s.fieldExtra.inHealRing = inside;
        if (!inside || s.downed) return;
        if (s.health < s.healthMax) {
            s.health = std::min(s.health + std::max(gm.values_->medicStation.healPerSec, 0.0f) * DT, s.healthMax);
        }
    }

    static bool placeStation(Game& gm) {
        PlayerState& s = gm.s_.player;
        const MedicStationValues& sw = gm.values_->medicStation;
        const Vec3 fwd{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
        const Vec3 start = s.pos + Vec3{0.0f, 0.85f, 0.0f};
        const RayHit wall = gm.physics_.raycast(start, fwd, 1.30f);
        const float dist = wall.hit ? std::max(wall.distance - 0.35f, 0.35f) : 1.15f;
        Vec3 target = s.pos + fwd * dist;
        const RayHit ground = gm.physics_.raycast(target + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.5f);
        if (ground.hit) target.y = ground.pos.y;

        std::vector<MedicStation>& stations = gm.s_.fieldKs.field.stations;
        const std::int8_t owner = static_cast<std::int8_t>(std::max(gm.activePlayer_, 0));
        for (const MedicStation& old : stations) {
            if (old.owner != owner) continue;
            gm.emit(EventKind::MedicStationEnded, old.pos);
            gm.events_.back().value = 0;
        }
        std::erase_if(stations, [owner](const MedicStation& st) { return st.owner == owner; });
        if (stations.size() >= MAX_MEDIC_STATIONS) stations.erase(stations.begin());

        MedicStation st;
        st.owner = owner;
        st.pos = target;
        st.yaw = s.yaw;
        st.age = 0.0f;
        st.duration = std::max(sw.duration, 1.0f);
        st.health = std::max(sw.stationHp, 0.0f);
        stations.push_back(st);

        s.fieldCharge = 0.0f;
        s.throwRatio = 0.75f;
        gm.p_.equipmentCooldown = std::max(gm.p_.equipmentCooldown, 0.25f);
        gm.s_.weapon.reloading = false;
        gm.s_.weapon.reloadRatio = 0.0f;
        gm.emit(EventKind::MedicStationPlaced, st.pos);
        gm.events_.back().value = owner;
        return true;
    }

    static bool startSpecialReload(Game& gm, bool client) {
        PlayerState& s = gm.s_.player;
        FieldExtraPlayerInternal& in = gm.p_.fieldExtra;
        if (!weaponEligible(gm)) {
            if (!client) {
                gm.emit(EventKind::SpecialMagEmpty, gm.eye());
                gm.events_.back().value = 1;
            }
            return false;
        }
        if (in.smLoadingSpecial) return false;

        const WeaponValues& w = gm.weapon_;
        WeaponState& ws = gm.s_.weapon;
        if (ws.underbarrelActive) ws.underbarrelActive = false;

        const bool single = w.singleReload && !w.akimbo;
        float duration = single ? std::max(w.reloadTime * 2.0f, 0.9f) : w.reloadTime;
        ws.chamberRatio = 0.0f;
        gm.p_.reloadWithChambered = !w.openBolt && ws.ammo > 0;
        gm.p_.reloadWithChamberedLeft = w.akimbo && !w.openBolt && ws.ammoLeft > 0;
        if (w.akimbo) {
            ws.akimboReloadMask = static_cast<std::uint8_t>(EVENT_RELOAD_RIGHT | EVENT_RELOAD_LEFT);
            const bool anyEmpty = (ws.ammo == 0 || ws.ammoLeft == 0);
            if (anyEmpty && w.reloadEmpty > 0.0f) {
                ws.chamberRatio = w.reloadEmpty / (duration + w.reloadEmpty);
                duration += w.reloadEmpty;
            }
        } else {
            ws.akimboReloadMask = 0;
            if (!single && ws.ammo == 0 && w.reloadEmpty > 0.0f) {
                ws.chamberRatio = w.reloadEmpty / (duration + w.reloadEmpty);
                duration += w.reloadEmpty;
            }
        }
        ws.reloading = true;
        ws.reloadRatio = 0.0f;
        ws.reloadTime = 0.0f;
        gm.p_.reloadRem = gm.p_.reloadDuration = std::max(duration, 0.02f);
        gm.p_.reloadUnderbarrel = false;
        gm.p_.shotQueued = 0;
        gm.p_.shotQueuedLeft = 0;
        gm.p_.pumpTimer = -1.0f;
        ws.pumpRatio = 0.0f;
        gm.p_.switchTarget = -1;
        s.swapRatio = 0.0f;
        s.adsRatio = 0.0f;

        in.smLoadingSpecial = true;
        in.smLoadSlot = std::clamp(gm.s_.activeWeapon, 0, MAX_WEAPON_SLOTS - 1);
        in.smLoadKind = static_cast<int>(w.weaponClass);
        gm.emit(EventKind::ReloadStart, gm.eye());
        if (w.akimbo) {
            gm.events_.back().value = EVENT_RELOAD_AKIMBO | static_cast<int>(ws.akimboReloadMask);
        }
        return true;
    }

    static void completeSpecialMag(Game& gm) {
        PlayerState& s = gm.s_.player;
        FieldExtraPlayerInternal& in = gm.p_.fieldExtra;
        if (!in.smLoadingSpecial) return;
        const bool valid = !s.dead && !s.downed && !s.bledOut && !s.knifeEquipped &&
                           !s.ksJuggernaut.suitActive && !gm.s_.weapon.underbarrelActive &&
                           gm.s_.activeWeapon == in.smLoadSlot &&
                           static_cast<int>(gm.weapon_.weaponClass) == in.smLoadKind;
        cancelSpecialReload(in);
        if (!valid) return;

        const WeaponValues& w = gm.weapon_;
        WeaponState& ws = gm.s_.weapon;
        const int full = w.magazine + ((!w.openBolt && gm.p_.reloadWithChambered) ? 1 : 0);
        ws.ammo = std::max(ws.ammo, full);
        if (w.akimbo) {
            const int fullLeft = w.magazine + ((!w.openBolt && gm.p_.reloadWithChamberedLeft) ? 1 : 0);
            ws.ammoLeft = std::max(ws.ammoLeft, fullLeft);
        }
        ws.reloading = false;
        ws.reloadRatio = 0.0f;
        ws.chamberRatio = 0.0f;
        ws.akimboReloadMask = 0;

        in.smSlot = std::clamp(gm.s_.activeWeapon, 0, MAX_WEAPON_SLOTS - 1);
        in.smKind = static_cast<int>(w.weaponClass);
        const int totalAmmo = totalMagAmmo(ws);
        in.smRounds = totalAmmo;
        in.smMagsRemaining = std::max(gm.values_->specialMagazine.magazines - 1, 0);
        in.smLastAmmo = totalAmmo;
        in.smRefill = false;
        s.fieldExtra.specialMagRounds = in.smRounds;

        s.fieldCharge = 0.0f;
        gm.emit(EventKind::ReloadEnd, gm.eye());
        gm.emit(EventKind::SpecialMagLoaded, gm.eye());
        gm.events_.back().value = in.smRounds;
        gm.syncWeaponState();
    }

    static bool loadSpecialMag(Game& gm) { return startSpecialReload(gm, false); }

    static void clientPrediction(Game& gm, const Input& e) {
        PlayerState& s = gm.s_.player;
        FieldExtraPlayerInternal& in = gm.p_.fieldExtra;
        if (in.smLoadingSpecial) {
            const bool valid = !s.dead && !s.downed && !s.bledOut && !s.knifeEquipped &&
                               !s.ksJuggernaut.suitActive && !gm.s_.weapon.underbarrelActive &&
                               gm.s_.activeWeapon == in.smLoadSlot &&
                               static_cast<int>(gm.weapon_.weaponClass) == in.smLoadKind &&
                               gm.s_.weapon.reloading && !gm.p_.reloadUnderbarrel;
            if (!valid) cancelSpecialReload(in);
        }
        if (fieldKindOf(s) != FieldUpgradeKind::SpecialMagazine) return;
        const bool free = !s.dead && !s.downed && !s.bledOut && !s.mantling && s.empRemaining <= 0.0f &&
                          s.revivingRatio <= 0.0f && s.grenadeInHand == 0 && s.knifeRatio <= 0.0f &&
                          s.plateRatio <= 0.0f && s.stimRatio <= 0.0f && !s.ksJuggernaut.suitActive;
        if (!free || s.fieldCharge < 0.999f) return;
        if (!newlyPressed(e.buttons, gm.p_.prevButtons, BTN_FIELD_UPGRADE)) return;
        (void)startSpecialReload(gm, true);
    }
};

bool Game::fieldNewActivate(FieldUpgradeKind kind) {
    switch (kind) {
    case FieldUpgradeKind::MedicStation:
        return FieldNewLogic::placeStation(*this);
    case FieldUpgradeKind::SpecialMagazine:
        return FieldNewLogic::loadSpecialMag(*this);
    case FieldUpgradeKind::EmergencyAdrenaline:
        return false; // passive: triggers automatically on lethal hit
    default:
        return false;
    }
}

void Game::fieldNewPlayerTick() {
    PlayerState& s = s_.player;
    FieldExtraPlayer& f = s.fieldExtra;
    FieldExtraPlayerInternal& in = p_.fieldExtra;

    if (s.dead || s.bledOut) {
        f.adrenalineShieldRem = 0.0f;
        f.reviveFraction = 0.0f;
    } else {
        f.adrenalineShieldRem = std::max(f.adrenalineShieldRem - DT, 0.0f);
        const float revDur = std::max(values_->adrenaline.standUpDuration, 0.05f);
        f.reviveFraction = std::max(f.reviveFraction - DT / revDur, 0.0f);
    }
    const bool ready = fieldKindOf(s) == FieldUpgradeKind::EmergencyAdrenaline && s.fieldCharge >= 0.999f &&
                       !s.dead && !s.bledOut;
    if (ready && !in.adrenalineWasReady && map_.waves && s_.waves.phase == WavePhase::Combat) {
        emit(EventKind::AdrenalineReady, s.pos);
    }
    in.adrenalineWasReady = ready;

    FieldNewLogic::maintainSpecialMag(*this);
}

void Game::fieldNewWorldTick() {
    std::vector<MedicStation>& stations = s_.fieldKs.field.stations;
    FieldNewLogic::explosionsHitStations(*this);

    for (MedicStation& st : stations) {
        const float prev = st.age;
        st.age += DT;
        if (st.age < st.duration && std::floor(st.age / MEDIC_HUM_INTERVAL) != std::floor(prev / MEDIC_HUM_INTERVAL)) {
            emit(EventKind::MedicStationHeal, st.pos, 0.6f);
            events_.back().value = -1;
            events_.back().player = -1;
        }
    }
    for (const MedicStation& st : stations) {
        const bool destroyed = st.health < 0.0f;
        if (st.age < st.duration && !destroyed) continue;
        emit(EventKind::MedicStationEnded, st.pos);
        events_.back().value = destroyed ? 1 : 0;
        events_.back().player = -1;
    }
    std::erase_if(stations, [](const MedicStation& st) { return st.age >= st.duration || st.health < 0.0f; });

    if (coopActive_) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            FieldNewLogic::updatePlayerInRing(*this, sl.player);
            if (sl.player.downed || sl.player.dead || sl.player.bledOut) {
                FieldNewLogic::clearSpecialMag(sl.internal.fieldExtra, sl.player.fieldExtra);
            }
        }
    } else {
        FieldNewLogic::updatePlayerInRing(*this, s_.player);
    }
}

void Game::fieldNewBullet(BulletValues& b) {
    FieldExtraPlayerInternal& in = p_.fieldExtra;
    PlayerState& s = s_.player;
    if (in.smSlot < 0 || in.smRounds <= 0 || in.smRefill) return;
    if (s.knifeEquipped || s_.activeWeapon != in.smSlot || static_cast<int>(weapon_.weaponClass) != in.smKind) return;
    if (p_.weaponBeforeDown >= 100) return;
    const SpecialMagazineValues& sm = values_->specialMagazine;
    b.damage *= std::max(sm.damageFactor, 0.0f);
    b.helmetPenetration = std::max(b.helmetPenetration, std::clamp(sm.helmetPenetration, 0.0f, 1.0f));
    b.armorPenetration = std::max(b.armorPenetration, std::clamp(sm.armorPenetration, 0.0f, 1.0f));
    --in.smRounds;
    s.fieldExtra.specialMagRounds = in.smRounds;
    emit(EventKind::SpecialMagShot, eye());
    events_.back().direction = lookDirection(s.yaw + s.recoilYaw,
                                 std::clamp(s.pitch + s.recoilPitch, -MAX_PITCH, MAX_PITCH));
    events_.back().value = in.smRounds;
}

bool Game::fieldNewBeforeDownOrDeath() {
    PlayerState& s = s_.player;
    const bool adrenalineReady = fieldKindOf(s) == FieldUpgradeKind::EmergencyAdrenaline && s.fieldCharge >= 0.999f &&
                                 s.empRemaining <= 0.0f;
    if (!adrenalineReady) {
        FieldNewLogic::endSpecialMag(*this, false);
        return false;
    }
    const AdrenalineValues& aw = values_->adrenaline;
    s.fieldCharge = 0.0f;
    s.health = std::clamp(s.healthMax * aw.hpRatio, 1.0f, std::max(s.healthMax, 1.0f));
    s.fieldExtra.adrenalineShieldRem = std::max(aw.invulnerableDuration, 0.0f);
    s.fieldExtra.reviveFraction = aw.standUpDuration > 0.0f ? 1.0f : 0.0f;
    s.stunRemaining = 0.0f;
    p_.equipmentCooldown = std::max(p_.equipmentCooldown, std::max(aw.standUpDuration, 0.0f));
    p_.fieldExtra.adrenalineWasReady = false;
    emit(EventKind::AdrenalineStandUp, s.pos);
    events_.back().value = static_cast<int>(std::lround(s.health));
    return true;
}

bool Game::fieldNewDamageShield() const {
    return s_.player.fieldExtra.adrenalineShieldRem > 0.0f && !s_.player.dead && !s_.player.bledOut;
}

bool Game::fieldNewLoadingSpecial() const {
    return p_.fieldExtra.smLoadingSpecial;
}

void Game::fieldNewCompleteSpecialMag() {
    FieldNewLogic::completeSpecialMag(*this);
}

void Game::fieldNewClientPrediction(const Input& e) {
    FieldNewLogic::clientPrediction(*this, e);
}

float Game::fieldNewReviveDurationFactor(int helper, int victim) const {
    if (s_.fieldKs.field.stations.empty()) return 1.0f;
    auto posOfSlot = [&](int slot, Vec3* pos) {
        if (slot < 0 || slot >= MAX_COOP_PLAYERS) return false;
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
        if (!sl.occupied) return false;
        *pos = sl.player.pos;
        return true;
    };
    Vec3 pos;
    const bool inside = (posOfSlot(helper, &pos) && FieldNewLogic::inRing(*this, pos, false)) ||
                        (posOfSlot(victim, &pos) && FieldNewLogic::inRing(*this, pos, true));
    return inside ? std::clamp(values_->medicStation.reviveFactor, 0.05f, 1.0f) : 1.0f;
}

// ---------------------------------------------------------------------------------------------------------------------
// Network (Protocol v14+)
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t fieldExtraTeammateBits(const FieldExtraPlayer& s) {
    return static_cast<std::uint8_t>((s.specialMagRounds > 0 ? 1u : 0u) | (s.inHealRing ? 2u : 0u));
}

bool hasFieldExtraPlayer(const FieldExtraPlayer& s) {
    return s.specialMagRounds > 0 || s.adrenalineShieldRem > 0.01f || s.reviveFraction > 0.005f || s.inHealRing;
}

void writeFieldExtraPlayer(Writer& w, const FieldExtraPlayer& s) {
    const bool sm = s.specialMagRounds > 0;
    const bool shield = s.adrenalineShieldRem > 0.01f;
    const bool rev = s.reviveFraction > 0.005f;
    w.u8(static_cast<std::uint8_t>((sm ? 1u : 0u) | (shield ? 2u : 0u) | (rev ? 4u : 0u) | (s.inHealRing ? 8u : 0u)));
    if (sm) w.uvar(static_cast<std::uint32_t>(s.specialMagRounds));
    if (shield) w.u8(packTenths8(s.adrenalineShieldRem));
    if (rev) w.u8(packNorm8(s.reviveFraction));
}

bool readFieldExtraPlayer(Reader& r, FieldExtraPlayer& s) {
    s = FieldExtraPlayer{};
    std::uint8_t f = 0;
    if (!r.u8(f)) return false;
    if ((f & 1u) != 0u) {
        std::uint32_t n = 0;
        if (!r.uvar(n)) return false;
        s.specialMagRounds = static_cast<int>(std::min<std::uint32_t>(n, 100000u));
    }
    if ((f & 2u) != 0u) {
        std::uint8_t z = 0;
        if (!r.u8(z)) return false;
        s.adrenalineShieldRem = unpackTenths8(z);
    }
    if ((f & 4u) != 0u) {
        std::uint8_t a = 0;
        if (!r.u8(a)) return false;
        s.reviveFraction = unpackNorm8(a);
    }
    s.inHealRing = (f & 8u) != 0u;
    return true;
}

bool hasFieldExtraWorld(const FieldExtraWorld& w) {
    return !w.stations.empty();
}

void writeFieldExtraWorld(Writer& w, const FieldExtraWorld& world) {
    const std::size_t n = std::min(world.stations.size(), MAX_MEDIC_STATIONS);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const MedicStation& st = world.stations[i];
        w.i8(st.owner);
        w.pos16(st.pos);
        w.i16(packAngle16(st.yaw));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(st.age, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(st.duration, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(st.health, 0.0f, 65535.0f)), 0l, 65535l)));
    }
}

bool readFieldExtraWorld(Reader& r, FieldExtraWorld& world) {
    world = FieldExtraWorld{};
    std::uint8_t n = 0;
    if (!r.u8(n) || n > MAX_MEDIC_STATIONS) return false;
    world.stations.resize(n);
    for (MedicStation& st : world.stations) {
        std::int16_t g = 0;
        std::uint16_t age = 0, dur = 0, hp = 0;
        if (!r.i8(st.owner) || !r.pos16(st.pos) || !r.i16(g) || !r.u16(age) || !r.u16(dur) || !r.u16(hp)) return false;
        st.yaw = unpackAngle16(g);
        st.age = static_cast<float>(age) * 0.1f;
        st.duration = static_cast<float>(dur) * 0.1f;
        st.health = static_cast<float>(hp);
    }
    return true;
}

} // namespace milly
