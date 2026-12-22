// Molotov fire zones, C4, Claymore, Stim syringe,
// Field Equipment (Ammo Crate / Plate Crate), and unified [E] interaction.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace milly {

using namespace game_helpers;

namespace {

constexpr std::size_t MAX_FIRE_ZONES = 8;
constexpr std::size_t MAX_WORLD_OBJECTS = 24;

std::uint16_t playerBit(int slot) {
    return static_cast<std::uint16_t>(1u << std::clamp(slot, 0, MAX_COOP_PLAYERS - 1));
}

} // namespace

void Game::spawnFireZone(Vec3 pos, std::int8_t owner) {
    const MolotovValues& mw = values_->molotov;
    spawnFireZoneWithValues(pos, owner, mw.radius, mw.duration, mw.damagePerSec);
}

void Game::spawnFireZoneWithValues(Vec3 pos, std::int8_t owner, float radius, float duration, float damagePerSec,
                                   bool noSelfDamage) {
    if (s_.fireZones.size() >= MAX_FIRE_ZONES) {
        auto it = std::find_if(s_.fireZones.begin(), s_.fireZones.end(),
                               [](const FireField& f) { return f.noSelfDamage; });
        s_.fireZones.erase(it != s_.fireZones.end() ? it : s_.fireZones.begin());
    }
    FireField ff;
    ff.pos = pos;
    ff.radius = std::max(radius, 0.5f);
    ff.age = 0.0f;
    ff.duration = std::max(duration, 0.5f);
    ff.damagePerSec = std::max(damagePerSec, 0.0f);
    ff.owner = owner;
    ff.noSelfDamage = noSelfDamage;
    s_.fireZones.push_back(ff);
}

void Game::rechargeFieldBySeconds(float seconds) {
    if (seconds <= 0.0f || s_.player.fieldCharge >= 1.0f) return;
    const auto kind = static_cast<FieldUpgradeKind>(
        std::clamp(static_cast<int>(s_.player.fieldKind), 0, FIELD_COUNT - 1));
    const float cd = fieldUpgradeCooldownSec(values_->field, kind);
    s_.player.fieldCharge = std::clamp(s_.player.fieldCharge + seconds / cd, 0.0f, 1.0f);
}

void Game::handleFieldEquipment(const Input& e) {
    if (pvpActive_ && !values_->pvp.fieldEnabled) return;
    PlayerState& s = s_.player;
    const FieldUpgradeValues& fw = values_->field;

    // Time cooldown ticks only during active combat waves (not in prep/break).
    if (map_.waves && s_.waves.phase == WavePhase::Combat && !wavesPaused_ && !s.dead && !s.bledOut) {
        rechargeFieldBySeconds(DT);
    }

    const bool free = !s.dead && !s.downed && !s.bledOut && !s.mantling && !s.ksJuggernaut.suitActive &&
                      s.empRemaining <= 0.0f && s.revivingRatio <= 0.0f && s.grenadeInHand == 0 && p_.knifeTime < 0.0f &&
                      s.plateRatio <= 0.0f && s.stimRatio <= 0.0f;
    if (!free || s.fieldCharge < 0.999f) return;
    if (!newlyPressed(e.buttons, p_.prevButtons, BTN_FIELD_UPGRADE)) return;

    if (s.mortarAiming) {
        s.mortarAiming = false;
        s.mortarTargetValid = false;
        s.mortarRoofBlocked = false;
    }
    if (s.ksTurret.sentryPreview) {
        s.ksTurret.sentryPreview = false;
        s.ksTurret.previewClear = false;
    }

    {
        const auto kind = static_cast<FieldUpgradeKind>(std::clamp(static_cast<int>(s.fieldKind), 0, FIELD_COUNT - 1));
        if (!isFieldCrate(kind)) {
            (void)fieldNewActivate(kind);
            return;
        }
    }

    // Find placement point ~1.15 m in front of player on the ground.
    const Vec3 fwd{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
    const Vec3 start = s.pos + Vec3{0.0f, 0.85f, 0.0f};
    const RayHit wall = physics_.raycast(start, fwd, 1.30f);
    const float dist = wall.hit ? std::max(wall.distance - 0.35f, 0.35f) : 1.15f;
    Vec3 target = s.pos + fwd * dist;
    const RayHit ground = physics_.raycast(target + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.5f);
    if (ground.hit) {
        target.y = ground.pos.y;
    }

    // Max 1 active crate per player: remove own old crate first.
    const std::int8_t ownerId = static_cast<std::int8_t>(activePlayer_);
    std::erase_if(s_.worldObjects, [ownerId](const WorldObject& o) {
        return o.owner == ownerId &&
               (o.kind == WorldObjectKind::AmmoCrate || o.kind == WorldObjectKind::PlateCrate);
    });

    if (s_.worldObjects.size() >= MAX_WORLD_OBJECTS) {
        auto it = std::find_if(s_.worldObjects.begin(), s_.worldObjects.end(),
                               [](const WorldObject& o) { return o.kind != WorldObjectKind::SupplyCrate; });
        if (it != s_.worldObjects.end()) s_.worldObjects.erase(it);
        else s_.worldObjects.erase(s_.worldObjects.begin());
    }

    const FieldUpgradeKind fieldKind = static_cast<FieldUpgradeKind>(
        std::clamp(static_cast<int>(s.fieldKind), 0, FIELD_COUNT - 1));
    WorldObject obj;
    obj.kind = fieldKind == FieldUpgradeKind::PlateBox ? WorldObjectKind::PlateCrate : WorldObjectKind::AmmoCrate;
    obj.owner = ownerId;
    obj.pos = target;
    obj.yaw = s.yaw;
    obj.age = 0.0f;
    obj.duration = fw.duration;
    obj.charges = std::max(fw.charges, coopActive_ ? coopPlayerCount() : 1);
    obj.usedMask = 0;
    s_.worldObjects.push_back(obj);

    s.fieldCharge = 0.0f;
    s.throwRatio = 0.75f;
    p_.equipmentCooldown = 0.25f;
    s_.weapon.reloading = false;
    s_.weapon.reloadRatio = 0.0f;

    emit(EventKind::FieldCratePlace, obj.pos);
    events_.back().value = static_cast<int>(fieldKind);
}

void Game::handleStim(const Input& e) {
    PlayerState& s = s_.player;
    const StimValues& sw = values_->stim;

    if (s.stimRatio > 0.0f) {
        s.stimRatio = std::max(s.stimRatio - DT / std::max(sw.useDuration, 0.10f), 0.0f);
    }
    if (s.stimRemaining > 0.0f) {
        if (s.dead || s.downed || s.bledOut) {
            s.stimRemaining = 0.0f;
            s.stimRatio = 0.0f;
        } else {
            s.stimRemaining = std::max(s.stimRemaining - DT, 0.0f);
        }
    }

    if (s.tacticalKind != GRENADE_STIM) return;
    const bool free = !s.dead && !s.downed && !s.bledOut && !s.mantling && !s.ksJuggernaut.suitActive &&
                      s.revivingRatio <= 0.0f && s.grenadeInHand == 0 && p_.knifeTime < 0.0f && s.plateRatio <= 0.0f &&
                      s.stimRatio <= 0.0f;
    if (!free || s.tacticalGrenades <= 0) return;
    if (!newlyPressed(e.buttons, p_.prevButtons, BTN_TACTICAL)) return;

    --s.tacticalGrenades;
    const float healAmt = pvpActive_ ? values_->pvp.stimHeal : sw.heal;
    s.health = std::min(s.health + healAmt, s.healthMax);
    s.stimRemaining = sw.speedDuration;
    s.stimRatio = 1.0f;
    p_.equipmentCooldown = std::min(sw.useDuration, 0.45f);
    s_.weapon.reloading = false;
    s_.weapon.reloadRatio = 0.0f;
    emit(EventKind::StimUse, eye());
}

void Game::updateInteractHint() {
    PlayerState& s = s_.player;
    s.canInteract = false;
    s.interactKind = 0;
    if (s.dead || s.downed || s.bledOut || s.canRevive || s.revivingTarget >= 0) return;

    // Priority 1b: v3.0 M5 Mystery Crate ([E] open)
    if (map_.waves && s_.overdrive.crateActive && !s_.overdrive.crateOpening &&
        horizontalDistance(s.pos, s_.overdrive.cratePos) <= 2.8f &&
        std::fabs(s.pos.y - s_.overdrive.cratePos.y) <= 2.2f) {
        s.canInteract = true;
        s.interactKind = 5;
        return;
    }

    // Priority 1c: v4.0 Warzone Loadout Drop Crate ([E] open 1-5 preset picker, once per player per crate).
    {
        const std::uint16_t bit = playerBit(activePlayer_);
        for (const WorldObject& obj : s_.worldObjects) {
            if (obj.kind != WorldObjectKind::LoadoutDrop) continue;
            if ((obj.usedMask & bit) != 0) continue;
            if (std::fabs(obj.pos.y - s.pos.y) > 2.2f) continue;
            if (horizontalDistance(obj.pos, s.pos) <= 2.8f) {
                s.canInteract = true;
                s.interactKind = 6;
                return;
            }
        }
    }

    // Priority 2 (after co-op revive): active Supply Crate ([E] hold).
    if (map_.waves && s_.waves.contractActive && s_.waves.contractKind == MiniContractKind::Supply &&
        horizontalDistance(s.pos, s_.waves.contractPos) <= 2.8f &&
        std::fabs(s.pos.y - s_.waves.contractPos.y) <= 2.2f) {
        s.canInteract = true;
        s.interactKind = 3;
        return;
    }

    // Priority 3: Field Equipment Crates (Ammo Crate / Plate Crate).
    const float range = std::max(values_->field.range, 0.5f);
    const std::uint16_t bit = playerBit(activePlayer_);
    float best = range + 0.001f;
    std::uint8_t bestKind = 0;

    for (const WorldObject& obj : s_.worldObjects) {
        if (obj.kind != WorldObjectKind::AmmoCrate && obj.kind != WorldObjectKind::PlateCrate) continue;
        if (obj.charges <= 0 || (obj.usedMask & bit) != 0) continue;
        if (std::fabs(obj.pos.y - s.pos.y) > 1.8f) continue;
        const float d = horizontalDistance(obj.pos, s.pos);
        if (d < best) {
            best = d;
            bestKind = obj.kind == WorldObjectKind::AmmoCrate ? 1 : 2;
        }
    }
    if (bestKind != 0) {
        s.canInteract = true;
        s.interactKind = bestKind;
        return;
    }

    // Priority 4: Rare loot drops & legendary loan weapons.
    if (map_.waves && !s_.loot.empty()) {
        for (const LootDrop& l : s_.loot) {
            if (l.kind < LOOT_BUFF_DAMAGE) continue;
            if (l.kind == LOOT_RENTAL_WEAPON && s.ksJuggernaut.suitActive) continue;
            if (std::fabs(l.pos.y - s.pos.y) > 1.8f) continue;
            if (horizontalDistance(l.pos, s.pos) < 2.4f) {
                s.canInteract = true;
                s.interactKind = 4;
                return;
            }
        }
    }

    // Priority 5: v4.0 Operation Fortress closed sector gates ([E] contribute / unlock).
    if (findNearbyClosedSectorGate() >= 0) {
        s.canInteract = true;
        s.interactKind = 7;
        return;
    }
}

bool Game::tryInteractE(const Input& e) {
    PlayerState& s = s_.player;
    if (!newlyPressed(e.buttons, p_.prevButtons, BTN_PLATE)) return false;
    if (s.dead || s.downed || s.bledOut || s.mantling || s.revivingRatio > 0.0f || s.canRevive ||
        s.interactKind == 3) {
        return false;
    }

    if (map_.waves && s_.overdrive.crateActive && !s_.overdrive.crateOpening &&
        horizontalDistance(s.pos, s_.overdrive.cratePos) <= 2.8f &&
        std::fabs(s.pos.y - s_.overdrive.cratePos.y) <= 2.2f) {
        if (openMysteryCrate(activePlayer_)) {
            s.canInteract = false;
            s.interactKind = 0;
            p_.ePlateLock = true;
            return true;
        }
    }

    // Warzone Loadout Drop Crate ([E]): grants per-player one-time preset picker authorization.
    {
        const std::uint16_t bit = playerBit(activePlayer_);
        for (WorldObject& obj : s_.worldObjects) {
            if (obj.kind != WorldObjectKind::LoadoutDrop) continue;
            if ((obj.usedMask & bit) != 0) continue;
            if (std::fabs(obj.pos.y - s.pos.y) > 2.2f) continue;
            if (horizontalDistance(obj.pos, s.pos) <= 2.8f) {
                obj.usedMask = static_cast<std::uint16_t>(obj.usedMask | bit);
                s.fortress.loadoutDropPending = true;
                s.canInteract = false;
                s.interactKind = 0;
                p_.ePlateLock = true;
                emit(EventKind::Pickup, obj.pos);
                return true;
            }
        }
    }

    const float range = std::max(values_->field.range, 0.5f);
    const std::uint16_t bit = playerBit(activePlayer_);
    int bestIdx = -1;
    float best = range + 0.001f;

    for (std::size_t i = 0; i < s_.worldObjects.size(); ++i) {
        const WorldObject& obj = s_.worldObjects[i];
        if (obj.kind != WorldObjectKind::AmmoCrate && obj.kind != WorldObjectKind::PlateCrate) continue;
        if (obj.charges <= 0 || (obj.usedMask & bit) != 0) continue;
        if (std::fabs(obj.pos.y - s.pos.y) > 1.8f) continue;
        const float d = horizontalDistance(obj.pos, s.pos);
        if (d < best) {
            best = d;
            bestIdx = static_cast<int>(i);
        }
    }
    if (bestIdx < 0) {
        const int secId = findNearbyClosedSectorGate();
        if (secId >= 0 && contributeFortressSector(activePlayer_, secId)) {
            p_.ePlateLock = true;
            return true;
        }
        return false;
    }

    WorldObject& obj = s_.worldObjects[static_cast<std::size_t>(bestIdx)];
    const WorldObjectKind kind = obj.kind;
    const Vec3 cratePos = obj.pos;
    obj.usedMask = static_cast<std::uint16_t>(obj.usedMask | bit);
    --obj.charges;

    if (kind == WorldObjectKind::AmmoCrate) {
        refillAmmoAndGrenades();
        emit(EventKind::FieldCrateUse, cratePos);
        events_.back().value = static_cast<int>(FieldUpgradeKind::AmmoBox);
    } else {
        s.armor = s.armorMax;
        const int maxPlates = std::max(s.sparePlates, values_->armor.maxSparePlates);
        s.sparePlates = std::min(s.sparePlates + values_->field.platesBonus, maxPlates);
        s.plateRatio = 0.0f;
        emit(EventKind::FieldCrateUse, cratePos);
        events_.back().value = static_cast<int>(FieldUpgradeKind::PlateBox);
    }

    if (obj.charges <= 0) {
        s_.worldObjects.erase(s_.worldObjects.begin() + bestIdx);
    }
    s.canInteract = false;
    s.interactKind = 0;
    p_.ePlateLock = true;
    return true;
}

void Game::detonateAllC4(int playerSlot) {
    std::vector<Vec3> positions;
    for (std::size_t i = 0; i < s_.worldObjects.size();) {
        const WorldObject& obj = s_.worldObjects[i];
        if (obj.kind == WorldObjectKind::C4 && static_cast<int>(obj.owner) == playerSlot) {
            positions.push_back(obj.pos);
            s_.worldObjects.erase(s_.worldObjects.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
    if (positions.empty()) return;

    const PlayerContextScope ctx(*this, playerSlot);

    emit(EventKind::C4Detonate, eye());
    const SourceScope source(source_, {KillSource::Grenade, -1});
    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::SelfC4, EnemyType::Soldier});
    const C4Values& c4 = values_->c4;
    const float c4Dmg = pvpActive_ ? values_->pvp.c4Damage : c4.damage;
    const int killsBefore = s_.hud.kills;
    for (const Vec3& pos : positions) {
        const std::size_t evStart = events_.size();
        explode(pos + Vec3{0.0f, 0.14f, 0.0f}, c4.radius, c4Dmg, c4.selfDamageFactor, false, 0.0f, 0.0f,
                c4.armorFactor, 1.0f, false);
        for (std::size_t k = evStart; k < events_.size(); ++k) {
            if (events_[k].kind == EventKind::Explosion) {
                events_[k].value = EXPLOSION_C4;
                break;
            }
        }
    }
    if (s_.hud.kills > killsBefore) awardMedal(Medal::Trap);
    s_.player.hasC4Active = false;
}

void Game::moveFireZones() {
    const MolotovValues& mw = values_->molotov;
    for (std::size_t i = 0; i < s_.fireZones.size();) {
        FireField& ff = s_.fireZones[i];
        ff.age += DT;
        if (ff.age > ff.duration) {
            s_.fireZones.erase(s_.fireZones.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        {
            const float tickDamage = ff.damagePerSec * DT;
            if (ff.owner < 0) {
                float sf = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                               ? values_->waveRisk.noRegenDamageFactor
                               : 1.0f;
                if (s_.waves.hardcore) sf *= values_->hardcore.enemyDamageFactor;
                if (!coopActive_) {
                    if (!s_.player.dead && !s_.player.downed && !s_.player.bledOut &&
                        std::fabs(s_.player.pos.y - ff.pos.y) <= 1.6f &&
                        horizontalDistance(s_.player.pos, ff.pos) <= ff.radius) {
                        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyFire, ff.ownerEnemy});
                        damagePlayer(tickDamage * sf, ff.pos);
                    }
                } else {
                    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                        if (!isPlayerTargetable(p)) continue;
                        const PlayerContextScope ctx(*this, p);
                        if (std::fabs(s_.player.pos.y - ff.pos.y) <= 1.6f &&
                            horizontalDistance(s_.player.pos, ff.pos) <= ff.radius) {
                            const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyFire, ff.ownerEnemy});
                            damagePlayer(tickDamage * sf, ff.pos);
                        }
                    }
                }
            } else {
                const PlayerContextScope ctx(*this, ff.owner);
                const SourceScope source(source_, {KillSource::Grenade, -1});

                for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                    SoldierState& g = s_.soldiers[si];
                    if (!g.alive) continue;
                    if (std::fabs(g.figure.pos.y - ff.pos.y) > 1.8f) continue;
                    if (horizontalDistance(g.figure.pos, ff.pos) > ff.radius) continue;
                    g.burning = std::max(g.burning, 0.35f);
                    damageSoldier(si, tickDamage, static_cast<int>(BodyPartKind::Chest), g.figure.pos + Vec3{0.0f, 0.85f, 0.0f}, {},
                                  HitKind::Burn, false);
                }

                if (!ff.noSelfDamage && !s_.player.dead && !s_.player.downed && !s_.player.bledOut &&
                    std::fabs(s_.player.pos.y - ff.pos.y) <= 1.6f && horizontalDistance(s_.player.pos, ff.pos) <= ff.radius) {
                    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::SelfFire, EnemyType::Soldier});
                    damagePlayer(tickDamage * mw.selfDamageFactor, ff.pos);
                }
                if (!ff.noSelfDamage && canPlayerHitOtherPlayers()) {
                    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                        if (p == activePlayer_ || !isPlayerTargetable(p)) continue;
                        const Vec3 pPos = slots_[static_cast<std::size_t>(p)].player.pos;
                        if (std::fabs(pPos.y - ff.pos.y) <= 1.6f && horizontalDistance(pPos, ff.pos) <= ff.radius) {
                            if (pvpActive_) {
                                damagePvpOpponent(p, tickDamage * values_->pvp.molotovDpsFactor, ff.pos,
                                                  pPos + Vec3{0.0f, 0.9f, 0.0f},
                                                  static_cast<int>(BodyPartKind::Chest), HitKind::Burn, false);
                            } else {
                                damageTeammateFriendlyFire(p, tickDamage * mw.selfDamageFactor, ff.pos,
                                                           pPos + Vec3{0.0f, 0.9f, 0.0f}, false);
                            }
                        }
                    }
                }
            }
        }
        ++i;
    }
}

void Game::moveWorldObjects() {
    const ClaymoreValues& cw = values_->claymore;
    const float cosCone = std::cos(degToRad(cw.angleDeg));
    std::array<bool, MAX_COOP_PLAYERS> hasC4{};

    for (std::size_t i = 0; i < s_.worldObjects.size();) {
        WorldObject& obj = s_.worldObjects[i];
        obj.age += DT;
        if (obj.kind != WorldObjectKind::SupplyCrate && obj.duration > 0.0f && obj.age >= obj.duration) {
            s_.worldObjects.erase(s_.worldObjects.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        if (obj.kind == WorldObjectKind::C4) {
            if (obj.owner >= 0 && obj.owner < MAX_COOP_PLAYERS) {
                hasC4[static_cast<std::size_t>(obj.owner)] = true;
            }
            ++i;
            continue;
        }

        if (obj.kind == WorldObjectKind::AmmoCrate || obj.kind == WorldObjectKind::PlateCrate) {
            if (obj.charges <= 0) {
                s_.worldObjects.erase(s_.worldObjects.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            ++i;
            continue;
        }

        if (obj.kind == WorldObjectKind::ThrowingKnife) {
            bool pickedUp = false;
            if (obj.age > 0.20f) {
                const float pickupR = std::max(values_->throwingKnife.pickupRadius, 0.8f);
                auto tryRetrieve = [&](int slot, PlayerState& ps, const PerkEffect& pk) -> bool {
                    if (ps.dead || ps.downed || ps.bledOut) return false;
                    if (static_cast<LethalKind>(ps.lethalKind) != LethalKind::ThrowingKnife) return false;
                    const int maxKnives =
                        (pvpActive_ ? values_->pvp.lethalCount : values_->handGrenade.fragCount) + pk.fragGrenades;
                    if (ps.fragGrenades >= maxKnives) return false;
                    if (horizontalDistance(obj.pos, ps.pos) > pickupR ||
                        std::fabs(obj.pos.y - (ps.pos.y + 0.7f)) > 1.8f) {
                        return false;
                    }
                    ++ps.fragGrenades;
                    const int prev = activePlayer_;
                    activePlayer_ = slot;
                    emit(EventKind::Pickup, obj.pos);
                    activePlayer_ = prev;
                    return true;
                };
                if (!coopActive_) {
                    pickedUp = tryRetrieve(0, s_.player, perk_);
                } else {
                    if (obj.owner >= 0 && obj.owner < MAX_COOP_PLAYERS &&
                        slots_[static_cast<std::size_t>(obj.owner)].occupied) {
                        PlayerSlot& sl = slots_[static_cast<std::size_t>(obj.owner)];
                        pickedUp = tryRetrieve(obj.owner, sl.player, sl.perk);
                    }
                    for (int p = 0; p < MAX_COOP_PLAYERS && !pickedUp; ++p) {
                        if (p == obj.owner || !slots_[static_cast<std::size_t>(p)].occupied) continue;
                        PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                        pickedUp = tryRetrieve(p, sl.player, sl.perk);
                    }
                }
            }
            if (pickedUp) {
                s_.worldObjects.erase(s_.worldObjects.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            ++i;
            continue;
        }

        if (obj.kind == WorldObjectKind::Claymore) {
            if (obj.armRem > 0.0f) {
                obj.armRem = std::max(obj.armRem - DT, 0.0f);
                ++i;
                continue;
            }
            if (obj.triggerRem >= 0.0f) {
                obj.triggerRem -= DT;
                if (obj.triggerRem <= 0.0f) {
                    const WorldObject copy = obj;
                    s_.worldObjects.erase(s_.worldObjects.begin() + static_cast<std::ptrdiff_t>(i));

                    {
                    const PlayerContextScope ctx(*this, copy.owner);
                    const SourceScope source(source_, {KillSource::Grenade, -1});
                    const Vec3 explPos = copy.pos + Vec3{0.0f, 0.25f, 0.0f};
                    const Vec3 fwd{std::sin(copy.yaw), 0.0f, std::cos(copy.yaw)};

                    s_.explosions.push_back({explPos, cw.radius, 0.0f});
                    emit(EventKind::Explosion, explPos, cw.radius);
                    events_.back().value = EXPLOSION_CLAYMORE;
                    sound(explPos, values_->perception.hearRangeExplosion, false);

                    auto inCone = [&](Vec3 point, float* frac) -> bool {
                        const float d = length(point - explPos);
                        if (d >= cw.radius) return false;
                        const Vec3 flat = horizontal(point - copy.pos);
                        const float df = length(flat);
                        if (df > 0.85f && dot(flat * (1.0f / df), fwd) < cosCone) return false;
                        if (d > 0.3f) {
                            const RayHit sight = physics_.raycast(explPos, normalized(point - explPos), d);
                            if (sight.hit && sight.distance < d - 0.3f) return false;
                        }
                        *frac = 1.0f - d / cw.radius;
                        return true;
                    };

                    const int killsBefore = s_.hud.kills;
                    for (std::size_t si = 0; si < s_.soldiers.size(); ++si) {
                        if (!s_.soldiers[si].alive) continue;
                        const Vec3 center = s_.soldiers[si].figure.pos + Vec3{0.0f, 0.9f, 0.0f};
                        float frac = 0.0f;
                        if (!inCone(center, &frac)) continue;
                        float typeFactor =
                            s_.soldiers[si].type == EnemyType::Juggernaut ? values_->juggernaut.explosionFactor : 1.0f;
                        if (s_.soldiers[si].type == EnemyType::Shieldbearer) {
                            const float angle = std::fabs(
                                angleDiff(s_.soldiers[si].figure.yaw, yawTo(s_.soldiers[si].figure.pos, explPos)));
                            if (angle < degToRad(90.0f) && s_.soldiers[si].shieldOpen < 0.5f) {
                                typeFactor = values_->shieldbearer.explosionFactor;
                            }
                            if (map_.waves) {
                                soldiers_[si].staggerTimer =
                                    std::max(soldiers_[si].staggerTimer, values_->shieldbearer.staggerExplosion);
                                navForSoldier(si).stopAgent(soldiers_[si].agent);
                            }
                            s_.soldiers[si].shieldOpen = std::max(s_.soldiers[si].shieldOpen, 0.85f);
                        }
                        const bool shieldDamped = s_.soldiers[si].type == EnemyType::Shieldbearer && typeFactor < 0.99f;
                        const float claymoreDmg = cw.damage * perk_.explosiveDamageFactor;
                        damageSoldier(si, claymoreDmg * frac * typeFactor, static_cast<int>(BodyPartKind::Chest), center,
                                      normalized(center - explPos) * (1.5f * BULLET_IMPULSE), HitKind::Explosion,
                                      shieldDamped);
                    }
                    if (s_.hud.kills > killsBefore) {
                        awardMedal(Medal::Trap);
                    }
                    if (s_.hud.kills - killsBefore >= 2) {
                        awardMedal(Medal::DirectHit);
                    }
                    if (isFriendlyFireActive()) {
                        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                            if (p == activePlayer_ || !isPlayerTargetable(p)) continue;
                            const Vec3 center = slots_[static_cast<std::size_t>(p)].player.pos + Vec3{0.0f, 0.9f, 0.0f};
                            float ffFrac = 0.0f;
                            if (inCone(center, &ffFrac)) {
                                damageTeammateFriendlyFire(p, cw.damage * ffFrac, explPos, center, false);
                            }
                        }
                    }
                    float selfFrac = 0.0f;
                    if (!s_.player.dead && !s_.player.downed &&
                        inCone(s_.player.pos + Vec3{0.0f, 0.9f, 0.0f}, &selfFrac)) {
                        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::SelfClaymore, EnemyType::Soldier});
                        damagePlayer(cw.damage * selfFrac * cw.selfDamageFactor, explPos);
                    }
                    for (Barrel& barrel : s_.barrels) {
                        if (!barrel.standing || barrel.fuse >= 0.0f) continue;
                        float a = 0.0f;
                        if (inCone(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f}, &a)) {
                            barrel.fuse = values_->barrel.chainDelay;
                            if (copy.owner >= 0 && copy.owner < MAX_COOP_PLAYERS) {
                                barrel.owner = copy.owner;
                            }
                        }
                    }
                    }
                    continue;
                }
                ++i;
                continue;
            }

            // Armed & waiting: check if a living enemy enters the laser tripwires in the front cone.
            const Vec3 fwd{std::sin(obj.yaw), 0.0f, std::cos(obj.yaw)};
            const Vec3 sensor = obj.pos + Vec3{0.0f, 0.25f, 0.0f};
            for (const SoldierState& g : s_.soldiers) {
                if (!g.alive) continue;
                if (std::fabs(g.figure.pos.y - obj.pos.y) > 1.6f) continue;
                const Vec3 flat = horizontal(g.figure.pos - obj.pos);
                const float d = length(flat);
                if (d > cw.triggerRange) continue;
                if (d > 0.25f && dot(flat * (1.0f / d), fwd) < cosCone) continue;
                if (!lineOfSightClear(sensor, g.figure.pos + Vec3{0.0f, 0.9f, 0.0f})) continue;
                obj.triggerRem = cw.triggerDelay;
                emit(EventKind::ClaymoreTrigger, obj.pos);
                break;
            }
            ++i;
            continue;
        }

        ++i;
    }

    if (!coopActive_) {
        s_.player.hasC4Active = hasC4[static_cast<std::size_t>(std::clamp(activePlayer_, 0, MAX_COOP_PLAYERS - 1))];
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].occupied) continue;
            slots_[static_cast<std::size_t>(p)].player.hasC4Active = hasC4[static_cast<std::size_t>(p)];
        }
    }

    for (const ProgressEvent& fe : progress_) {
        if (fe.kind != ProgressEvent::Kind::Kill) continue;
        if (!coopActive_) {
            rechargeFieldBySeconds(values_->field.killBonus);
        } else if (fe.player >= 0 && fe.player < MAX_COOP_PLAYERS &&
                   slots_[static_cast<std::size_t>(fe.player)].occupied) {
            const PlayerContextScope ctx(*this, fe.player);
            rechargeFieldBySeconds(values_->field.killBonus);
        }
    }
}

} // namespace milly
