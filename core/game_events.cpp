// Special waves, mid-wave mini-objectives (HVT & Supply Crate),
// rare loot drops / loan weapons, and killstreak rewards (UAV, Mortar Strike, Combat Overdrive).
// Fully deterministic via game seed and tick counter (no std::chrono, no std::random_device).
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace milly {

using namespace game_helpers;

namespace {

constexpr std::uint8_t BUFF_BIT_DAMAGE = 1u << 0;
constexpr std::uint8_t BUFF_BIT_SPEED = 1u << 1;
constexpr std::uint8_t BUFF_BIT_OVERDRIVE = 1u << 2;

constexpr float SUPPLY_RANGE = 2.8f;
constexpr float LOOT_INTERACT_RANGE = 2.4f;
constexpr float LOOT_WALK_RANGE = 1.35f;
constexpr std::size_t MAX_WORLD_OBJECTS = 16;
constexpr std::size_t MAX_MORTAR_TARGETS = 8;

// Deterministic event RNG from game state (leaves Game::rng_ untouched for AI/spawns).
Random eventRng(const GameState& s, Vec3 pos, std::uint64_t salt) {
    auto quant = [](float v) -> std::uint64_t {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::llround(v * 100.0f)));
    };
    std::uint64_t h = 0x9E3779B97F4A7C15ull ^ salt;
    auto mix = [&](std::uint64_t v) {
        h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    };
    mix(static_cast<std::uint64_t>(s.waves.wave));
    mix(quant(s.waves.time));
    mix(static_cast<std::uint64_t>(s.hud.kills));
    mix(static_cast<std::uint64_t>(s.loot.size()));
    mix(quant(pos.x));
    mix(quant(pos.y));
    mix(quant(pos.z));
    return Random(h != 0ull ? h : 1ull);
}

} // namespace

// ---------------------------------------------------------------------------
// 1. Special Waves (Blackout, Ambush, Juggernaut Deploy)
// ---------------------------------------------------------------------------

void Game::chooseSpecialWavePreview(int nextWave) {
    if (!map_.waves || isBossWave(nextWave)) {
        s_.waves.specialPreview = SpecialWave::None;
        return;
    }
    const SpecialWaveValues& sw = values_->specialWaves;
    if (sw.fromWave <= 0 || nextWave < sw.fromWave ||
        (nextWave - sw.fromWave) % std::max(sw.everyWaves, 1) != 0) {
        s_.waves.specialPreview = SpecialWave::None;
        return;
    }

    static constexpr SpecialWave ALL[3] = {
        SpecialWave::Blackout,
        SpecialWave::Ambush,
        SpecialWave::JuggernautDeploy,
    };
    SpecialWave candidates[3];
    std::uint32_t count = 0;
    for (SpecialWave kind : ALL) {
        if (kind != lastSpecialWave_) candidates[count++] = kind;
    }
    if (count == 0) {
        for (SpecialWave kind : ALL) candidates[count++] = kind;
    }
    const SpecialWave choice = candidates[rng_.nextInt(count)];
    s_.waves.specialPreview = choice;
    emit(EventKind::SpecialWaveAnnounce, s_.player.pos, 0.0f);
    events_.back().value = static_cast<int>(choice);
    if (coopActive_) events_.back().player = -1;
}

void Game::applySpecialWave(int number) {
    if (!map_.waves || isBossWave(number)) {
        s_.waves.specialActive = SpecialWave::None;
        s_.waves.specialPreview = SpecialWave::None;
        return;
    }
    if (s_.waves.specialPreview != SpecialWave::None) {
        s_.waves.specialActive = s_.waves.specialPreview;
        s_.waves.specialPreview = SpecialWave::None;
        lastSpecialWave_ = s_.waves.specialActive;
        emit(EventKind::SpecialWaveAnnounce, s_.player.pos, 1.0f);
        events_.back().value = static_cast<int>(s_.waves.specialActive);
        if (coopActive_) events_.back().player = -1;
    } else {
        s_.waves.specialActive = SpecialWave::None;
    }
}

float Game::specialWaveXpBonus() const {
    if (!map_.waves || s_.waves.phase != WavePhase::Combat) return 0.0f;
    const SpecialWaveValues& sw = values_->specialWaves;
    switch (s_.waves.specialActive) {
    case SpecialWave::Blackout: return std::max(sw.blackoutXpBonus, 0.0f);
    case SpecialWave::Ambush: return std::max(sw.ambushXpBonus, 0.0f);
    case SpecialWave::JuggernautDeploy: return std::max(sw.juggernautXpBonus, 0.0f);
    case SpecialWave::None: break;
    }
    return 0.0f;
}

// ---------------------------------------------------------------------------
// 2. Mid-Wave Mini-Objectives (HVT & Supply Crate) + World Tick Events
// ---------------------------------------------------------------------------

void Game::updateMiniObjective() {
    if (!map_.waves) return;
    WaveState& ws = s_.waves;

    // Recon drone (UAV) ticks down globally.
    if (ws.uavRemaining > 0.0f) {
        ws.uavRemaining = std::max(ws.uavRemaining - DT, 0.0f);
        if (ws.uavRemaining <= 0.0f) ws.uavOwner = -1;
    } else if (ws.uavOwner >= 0) {
        ws.uavOwner = -1;
    }

    // Blackout: reduces enemy sight range by blackoutSightFactor.
    if (isBlackoutActive(s_)) {
        const float sightFactor = std::clamp(values_->specialWaves.blackoutSightFactor, 0.2f, 1.0f);
        for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
            const SoldierState& g = s_.soldiers[i];
            SoldierInternal& intern = soldiers_[i];
            if (!g.alive || intern.free || g.dummy) continue;
            if (intern.ai != Ai::Search || intern.alert > 0.0f) continue;

            float minDist = 1.0e9f;
            if (!coopActive_) {
                minDist = length(eye() - enemyEye(i));
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (!isPlayerTargetable(p)) continue;
                    const PlayerState& ps = slots_[static_cast<std::size_t>(p)].player;
                    minDist = std::min(minDist, length((ps.pos + Vec3{0.0f, ps.eyeHeight, 0.0f}) - enemyEye(i)));
                }
            }
            const float maxSight = enemySightRange(g.type) * sightFactor;
            if (minDist > maxSight) {
                intern.detection = 0.0f;
                intern.sees = false;
            }
        }
    }

    if (ws.phase != WavePhase::Combat || wavesPaused_) return;
    const MiniContractValues& mo = values_->miniContract;

    // 1) Start a new mini-objective when time and wave match (never during a boss wave).
    if (!objectiveStartedForWave_ && !ws.contractActive && !isBossWave(ws.wave) && mo.fromWave > 0 &&
        ws.wave >= mo.fromWave && (ws.wave - mo.fromWave) % std::max(mo.everyWaves, 1) == 0) {
        objectiveWaitTimer_ += DT;
        if (objectiveWaitTimer_ >= mo.startDelaySec && ws.left > 0) {
            const int cycle = (ws.wave - mo.fromWave) / std::max(mo.everyWaves, 1);
            const bool supplyAllowed = !map_.fortress && mo.supplyCrateEnabled;
            const MiniContractKind desired =
                (supplyAllowed && (cycle % 2 != 0)) ? MiniContractKind::Supply : MiniContractKind::Hvt;

            if (desired == MiniContractKind::Hvt) {
                int bestIdx = -1;
                float bestScore = -1.0f;
                for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
                    const SoldierState& g = s_.soldiers[i];
                    if (!g.alive || soldiers_[i].free || g.dummy) continue;
                    const float score = g.health + (isSpecialistEnemy(g.type) ? 120.0f : 0.0f);
                    if (score > bestScore) {
                        bestScore = score;
                        bestIdx = static_cast<int>(i);
                    }
                }
                if (bestIdx >= 0) {
                    SoldierState& hvt = s_.soldiers[static_cast<std::size_t>(bestIdx)];
                    SoldierInternal& hvtIntern = soldiers_[static_cast<std::size_t>(bestIdx)];
                    const float factor = std::max(mo.hvtHpFactor, 1.0f);
                    hvt.health *= factor;
                    hvtIntern.maxHealth = std::max(hvtIntern.maxHealth * factor, hvt.health);
                    hvt.maxHealth = hvtIntern.maxHealth;
                    hvt.helmet = true;
                    hvtIntern.helmetRem = std::max(hvtIntern.helmetRem, values_->armored.helmet);
                    hvtIntern.helmetMax = std::max(hvtIntern.helmetMax, hvtIntern.helmetRem);
                    hvt.helmetHpFraction =
                        hvtIntern.helmetMax > 0.0f ? std::clamp(hvtIntern.helmetRem / hvtIntern.helmetMax, 0.0f, 1.0f) : 0.0f;

                    ws.contractKind = MiniContractKind::Hvt;
                    ws.contractActive = true;
                    ws.contractCompleted = false;
                    ws.contractTargetIndex = bestIdx;
                    ws.contractPos = hvt.figure.pos;
                    ws.contractDuration = std::max(mo.duration, 5.0f);
                    ws.contractRemaining = ws.contractDuration;
                    ws.contractProgress = 0.0f;
                    objectiveStartedForWave_ = true;

                    emit(EventKind::ContractStart, ws.contractPos, 1.0f);
                    events_.back().value = static_cast<int>(MiniContractKind::Hvt);
                    if (coopActive_) events_.back().player = -1;
                }
            } else {
                Vec3 cratePos = map_.playerSpawn + Vec3{5.0f, 0.0f, 5.0f};
                if (nav_.ready()) {
                    Random crateRng = eventRng(s_, s_.player.pos, 0x4E414348ull);
                    bool found = false;
                    for (int attempt = 0; attempt < 12 && !found; ++attempt) {
                        if (const auto p = nav_.randomPoint(map_.playerSpawn, 26.0f, crateRng)) {
                            if (!inSpawn(*p) && horizontalDistance(*p, s_.player.pos) >= 6.0f &&
                                horizontalDistance(*p, s_.player.pos) <= 38.0f) {
                                cratePos = *p;
                                found = true;
                            }
                        }
                    }
                    if (!found) {
                        if (const auto p = nav_.randomPoint(map_.playerSpawn, 22.0f, crateRng)) {
                            cratePos = *p;
                        } else if (const auto p2 = nav_.nearestPoint(cratePos, 4.0f)) {
                            cratePos = *p2;
                        }
                    }
                }
                std::erase_if(s_.worldObjects, [](const WorldObject& o) { return o.kind == WorldObjectKind::SupplyCrate; });
                if (s_.worldObjects.size() < MAX_WORLD_OBJECTS) {
                    WorldObject crate;
                    crate.kind = WorldObjectKind::SupplyCrate;
                    crate.owner = -1;
                    crate.pos = cratePos;
                    crate.yaw = 0.0f;
                    crate.age = 0.0f;
                    crate.duration = std::max(mo.duration, 5.0f);
                    crate.charges = 1;
                    s_.worldObjects.push_back(crate);
                }

                ws.contractKind = MiniContractKind::Supply;
                ws.contractActive = true;
                ws.contractCompleted = false;
                ws.contractTargetIndex = -1;
                ws.contractPos = cratePos;
                ws.contractDuration = std::max(mo.duration, 5.0f);
                ws.contractRemaining = ws.contractDuration;
                ws.contractProgress = 0.0f;
                objectiveStartedForWave_ = true;

                emit(EventKind::ContractStart, ws.contractPos, 1.0f);
                events_.back().value = static_cast<int>(MiniContractKind::Supply);
                if (coopActive_) events_.back().player = -1;
            }
        }
    }

    // 2) Check & tick down active mini-objective.
    if (!ws.contractActive) return;

    if (ws.contractKind == MiniContractKind::Hvt) {
        if (ws.contractTargetIndex >= 0 && static_cast<std::size_t>(ws.contractTargetIndex) < s_.soldiers.size()) {
            const SoldierState& hvt = s_.soldiers[static_cast<std::size_t>(ws.contractTargetIndex)];
            if (!hvt.alive) {
                checkHvtKill(static_cast<std::size_t>(ws.contractTargetIndex));
                return;
            }
            ws.contractPos = hvt.figure.pos;
        }
    } else if (ws.contractKind == MiniContractKind::Supply) {
        bool cratePresent = false;
        for (WorldObject& obj : s_.worldObjects) {
            if (obj.kind == WorldObjectKind::SupplyCrate) {
                obj.pos = ws.contractPos;
                cratePresent = true;
                break;
            }
        }
        if (!cratePresent && s_.worldObjects.size() < MAX_WORLD_OBJECTS) {
            WorldObject crate;
            crate.kind = WorldObjectKind::SupplyCrate;
            crate.owner = -1;
            crate.pos = ws.contractPos;
            crate.duration = std::max(ws.contractDuration, 5.0f);
            crate.charges = 1;
            s_.worldObjects.push_back(crate);
        }
        bool someoneSecuring = false;
        if (!coopActive_) {
            if (!s_.player.dead && !s_.player.downed &&
                horizontalDistance(s_.player.pos, ws.contractPos) <= SUPPLY_RANGE &&
                std::fabs(s_.player.pos.y - ws.contractPos.y) <= 2.2f &&
                (p_.prevButtons & BTN_PLATE) != 0) {
                someoneSecuring = true;
            }
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                if (!sl.occupied || sl.player.dead || sl.player.downed || sl.player.bledOut) continue;
                if (horizontalDistance(sl.player.pos, ws.contractPos) <= SUPPLY_RANGE &&
                    std::fabs(sl.player.pos.y - ws.contractPos.y) <= 2.2f &&
                    (sl.internal.prevButtons & BTN_PLATE) != 0) {
                    someoneSecuring = true;
                    break;
                }
            }
        }
        if (!someoneSecuring && ws.contractProgress > 0.0f) {
            ws.contractProgress = std::max(ws.contractProgress - DT * 0.45f, 0.0f);
        }
    }

    ws.contractRemaining = std::max(ws.contractRemaining - DT, 0.0f);
    if (ws.contractRemaining <= 0.0f) {
        const MiniContractKind failedKind = ws.contractKind;
        ws.contractActive = false;
        ws.contractCompleted = false;
        ws.contractTargetIndex = -1;
        ws.contractProgress = 0.0f;
        std::erase_if(s_.worldObjects, [](const WorldObject& o) { return o.kind == WorldObjectKind::SupplyCrate; });
        emit(EventKind::ContractFailed, ws.contractPos, 1.0f);
        events_.back().value = static_cast<int>(failedKind);
        if (coopActive_) events_.back().player = -1;
    }
}

void Game::checkHvtKill(std::size_t id) {
    WaveState& ws = s_.waves;
    if (!ws.contractActive || ws.contractKind != MiniContractKind::Hvt) return;
    if (ws.contractTargetIndex != static_cast<int>(id)) return;

    const Vec3 pos = id < s_.soldiers.size() ? s_.soldiers[id].figure.pos : ws.contractPos;
    ws.contractPos = pos;
    ws.contractActive = false;
    ws.contractCompleted = true;
    ws.contractTargetIndex = -1;
    ws.contractProgress = 1.0f;

    const int xp = std::max(values_->miniContract.hvtXp, 0);
    auto reward = [&](PlayerState& s, HudState& hud) {
        if (!s.dead && !s.bledOut) {
            s.armor = s.armorMax;
            s.sparePlates = std::min(s.sparePlates + 1, std::max(s.sparePlates, values_->armor.maxSparePlates));
        }
        if (xp > 0) {
            hud.xpTotal += xp;
            hud.xp.push_back({XpKind::Objective, xp, 0.0f});
        }
    };
    if (!coopActive_) {
        reward(s_.player, s_.hud);
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            reward(sl.player, sl.hud);
        }
    }
    if (xp > 0) {
        ProgressEvent pe;
        pe.kind = ProgressEvent::Kind::TeamBonus;
        pe.xp = xp;
        pe.wave = ws.wave;
        pe.player = coopActive_ ? -1 : 0;
        progress_.push_back(pe);
    }
    emit(EventKind::ContractComplete, pos, static_cast<float>(xp));
    events_.back().value = static_cast<int>(MiniContractKind::Hvt);
    if (coopActive_) events_.back().player = -1;
}

// ---------------------------------------------------------------------------
// 3. Rare LootDrop Drops, Loan Weapons & Player Buffs
// ---------------------------------------------------------------------------

void Game::spawnRareLoot(Vec3 pos, bool guaranteed) {
    if (!map_.waves) return;
    const LootValues& bw = values_->loot;
    const float factor = std::max(perk_.lootFactor, 0.5f);
    Random lootRng = eventRng(s_, pos, guaranteed ? 0xB307E111ull : 0xB307E000ull);

    LootRarity rarity = LootRarity::Normal;
    if (guaranteed) {
        rarity = (lootRng.unit() < 0.35f) ? LootRarity::Legendary : LootRarity::Epic;
    } else {
        const float pLeg = std::max(bw.legendaryChance * factor, 0.0f);
        const float pEpi = std::max(bw.epicChance * factor, 0.0f);
        const float pRare = std::max(bw.rareChance * factor, 0.0f);
        const float roll = lootRng.unit();
        if (roll < pLeg) rarity = LootRarity::Legendary;
        else if (roll < pLeg + pEpi) rarity = LootRarity::Epic;
        else if (roll < pLeg + pEpi + pRare) rarity = LootRarity::Rare;
        else return;
    }

    LootDrop item;
    item.pos = pos;
    item.age = 0.0f;
    item.rarity = rarity;
    const float angle = lootRng.range(0.0f, 2.0f * PI);
    const float offset = guaranteed ? 0.9f : 0.55f;
    const Vec3 dir{std::cos(angle), 0.0f, std::sin(angle)};
    Vec3 target = pos + dir * offset;
    const RayHit wall = physics_.raycast(pos + Vec3{0.0f, 0.45f, 0.0f}, dir, offset + 0.35f);
    if (wall.hit) {
        const float safe = std::max(wall.distance - 0.35f, 0.0f);
        target = pos + dir * safe;
    }
    const RayHit ground = physics_.raycast(target + Vec3{0.0f, 1.2f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 4.5f);
    if (ground.hit) {
        target.y = ground.pos.y;
    } else {
        const RayHit groundFallback = physics_.raycast(pos + Vec3{0.0f, 1.2f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 4.5f);
        target = pos;
        if (groundFallback.hit) target.y = groundFallback.pos.y;
    }
    item.pos = target;

    switch (rarity) {
    case LootRarity::Rare:
        item.kind = LOOT_BUFF_ARMOR;
        break;
    case LootRarity::Epic:
        item.kind = (lootRng.nextInt(2) == 0) ? LOOT_BUFF_SPEED : LOOT_BUFF_DAMAGE;
        break;
    case LootRarity::Legendary: {
        static constexpr WeaponClass LOAN_POOL[] = {
            WeaponClass::AssaultRifle,
            WeaponClass::Smg,
            WeaponClass::Shotgun,
            WeaponClass::Sniper,
            WeaponClass::Lmg,
            WeaponClass::GrenadeLauncher,
            WeaponClass::Dmr,
            WeaponClass::AssaultRifleSilenced,
            WeaponClass::Deagle,
            WeaponClass::Aa12,
            WeaponClass::P90,
            WeaponClass::Vector,
            WeaponClass::Crossbow,
            WeaponClass::Rpg,
            WeaponClass::ScarH,
            WeaponClass::Browning725,
            WeaponClass::Kar98k,
            WeaponClass::Mk14Ebr,
            WeaponClass::FnFal,
            WeaponClass::BarrettM82,
            WeaponClass::PkpPecheneg,
            WeaponClass::Mg4,
        };
        const WeaponClass wk = LOAN_POOL[lootRng.nextInt(static_cast<std::uint32_t>(std::size(LOAN_POOL)))];
        item.kind = LOOT_RENTAL_WEAPON;
        item.weapon = static_cast<int>(wk);
        item.seed = lootRng.nextInt(0x7FFFFFFEu) + 1u;
        break;
    }
    case LootRarity::Normal:
        return;
    }

    s_.loot.push_back(item);
    emit(EventKind::LootRare, item.pos, 0.0f);
    events_.back().value = static_cast<int>(item.rarity);
    if (coopActive_) events_.back().player = -1;
}

bool Game::pickUpLootItem(std::size_t index) {
    if (index >= s_.loot.size()) return false;
    PlayerState& s = s_.player;
    if (s.dead || s.downed || s.bledOut) return false;

    const LootDrop item = s_.loot[index];
    const LootValues& bw = values_->loot;
    int bonusXp = 0;

    switch (item.kind) {
    case LOOT_BUFF_ARMOR: {
        s.armor = s.armorMax;
        s.sparePlates = std::min(s.sparePlates + 2, values_->armor.maxSparePlates + 2);
        bonusXp = 25;
        break;
    }
    case LOOT_BUFF_SPEED: {
        s.buffSpeedRemaining = std::max(s.buffSpeedRemaining, bw.buffDuration);
        s.buffMask = static_cast<std::uint8_t>(s.buffMask | BUFF_BIT_SPEED);
        bonusXp = 40;
        break;
    }
    case LOOT_BUFF_DAMAGE: {
        s.buffDamageRemaining = std::max(s.buffDamageRemaining, bw.buffDuration);
        s.buffMask = static_cast<std::uint8_t>(s.buffMask | BUFF_BIT_DAMAGE);
        bonusXp = 40;
        break;
    }
    case LOOT_RENTAL_WEAPON: {
        if (s.ksJuggernaut.suitActive || p_.rouletteActive ||
            s.overdrive.tempWeapon != OverdriveTempWeapon::None) {
            return false;
        }
        const int wkIdx = std::clamp(item.weapon, 0, WEAPON_COUNT - 1);
        const WeaponClass wk = static_cast<WeaponClass>(wkIdx);
        const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int prevActive = std::clamp(s_.activeWeapon, 0, n - 1);
        const int oldShotNum = s_.weapon.shotNumber;
        const int oldShotNumLeft = s_.weapon.shotNumberLeft;
        p_.reloadCounterSlot[static_cast<std::size_t>(prevActive)] = p_.reloadCounter;
        syncWeaponState();

        int targetSlot = prevActive;
        if (!p_.loanWeaponActive) {
            p_.savedLoanWeapon = weapons_[static_cast<std::size_t>(prevActive)];
            p_.savedLoanState = s_.weaponSlots[static_cast<std::size_t>(prevActive)];
            p_.savedLoanKind = weapons_[static_cast<std::size_t>(prevActive)].weaponClass;
            p_.savedLoanReloadCounter = p_.reloadCounterSlot[static_cast<std::size_t>(prevActive)];
            p_.loanWeaponActive = true;
            p_.rentalWeaponSlot = prevActive;
        } else {
            targetSlot = std::clamp(p_.rentalWeaponSlot, 0, n - 1);
            if (prevActive != targetSlot) {
                WeaponState& prevWs = s_.weaponSlots[static_cast<std::size_t>(prevActive)];
                prevWs.laserOn = false;
                prevWs.reloading = false;
                prevWs.reloadRatio = 0.0f;
                prevWs.reloadTime = 0.0f;
                prevWs.chamberRatio = 0.0f;
                prevWs.underbarrelActive = false;
                prevWs.muzzleFlash = 0.0f;
                prevWs.muzzleFlashLeft = 0.0f;
                prevWs.akimboReloadMask = 0;
                prevWs.pumpRatio = 0.0f;
                prevWs.bipodDeployed = false;
                prevWs.bipodRatio = 0.0f;
                s_.activeWeapon = targetSlot;
            }
        }
        if (p_.fieldExtra.smLoadSlot == targetSlot) {
            p_.fieldExtra.smLoadingSpecial = false;
            p_.fieldExtra.smLoadSlot = -1;
            p_.fieldExtra.smLoadKind = -1;
        }
        if (p_.fieldExtra.smSlot == targetSlot) {
            p_.fieldExtra.smSlot = -1;
            p_.fieldExtra.smKind = -1;
            p_.fieldExtra.smRounds = 0;
            p_.fieldExtra.smMagsRemaining = 0;
            p_.fieldExtra.smLastAmmo = 0;
            p_.fieldExtra.smRefill = false;
            s.fieldExtra.specialMagRounds = 0;
        }
        p_.loanWeaponEmptyTimer = 0.0f;
        p_.loanWeaponWave = (s_.waves.phase == WavePhase::Break || s_.waves.phase == WavePhase::Prep)
                                ? (s_.waves.wave + 1)
                                : s_.waves.wave;

        const Build loanBuild = generateRentalWeaponBuild(*values_, wk, item.seed);
        p_.loanWeaponKind = wk;
        p_.loanWeaponSeed = item.seed;
        p_.loanWeaponBuild = loanBuild;
        WeaponValues loanWeapon = computeWeapon(*values_, loanBuild, wk);
        loanWeapon.reloadTime *= perk_.reloadFactor;
        loanWeapon.reloadEmpty *= perk_.reloadFactor;
        loanWeapon.sprintToFire *= perk_.sprintToFireFactor;

        weapons_[static_cast<std::size_t>(targetSlot)] = loanWeapon;
        weapon_ = loanWeapon;
        s_.weaponSlots[static_cast<std::size_t>(targetSlot)] = fullWeapon(targetSlot);
        s_.weaponSlots[static_cast<std::size_t>(targetSlot)].shotNumber = oldShotNum;
        s_.weaponSlots[static_cast<std::size_t>(targetSlot)].shotNumberLeft = oldShotNumLeft;
        s_.weapon = s_.weaponSlots[static_cast<std::size_t>(targetSlot)];
        p_.reloadCounter = 0;
        p_.reloadCounterSlot[static_cast<std::size_t>(targetSlot)] = 0;
        p_.reloadRem = 0.0f;
        p_.reloadDuration = 1.0f;
        p_.reloadUnderbarrel = false;
        p_.reloadWithChambered = false;
        p_.reloadWithChamberedLeft = false;
        p_.shellsLoaded = 0;
        p_.underbarrelTimer = 0.0f;
        s_.weapon.reloading = false;
        s_.weapon.reloadRatio = 0.0f;
        s_.weapon.reloadTime = 0.0f;
        s_.weapon.chamberRatio = 0.0f;
        s_.weapon.akimboReloadMask = 0;
        s_.weapon.underbarrelActive = false;
        p_.switchTarget = -1;
        p_.switchTime = 0.0f;
        p_.switchDuration = 0.0f;
        p_.switchSwapped = false;
        s.swapRatio = 0.0f;
        p_.pumpTimer = -1.0f;
        p_.pumpReported = false;
        s_.weapon.pumpRatio = 0.0f;
        p_.shotTimer = p_.shotTimerLeft = 0.0f;
        p_.shotQueued = p_.shotQueuedLeft = 0;
        p_.shotInBurst = p_.shotInBurstLeft = 0;
        p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;
        p_.breathWant = false;
        s.holdingBreath = false;
        s.adsRatio = 0.0f;
        s.knifeEquipped = false;
        s.knifeStabKind = 0;
        s.rentalWeaponSlot = static_cast<std::uint8_t>(targetSlot);
        s.rentalWeaponSeed = item.seed;
        s.hasRentalWeapon = true;
        p_.ePlateLock = true;
        updatePlayerBuffs();
        syncWeaponState();
        bonusXp = 60;
        break;
    }
    default:
        return false;
    }

    s_.loot.erase(s_.loot.begin() + static_cast<std::ptrdiff_t>(index));
    if (bonusXp > 0) {
        s_.hud.xpTotal += bonusXp;
        s_.hud.xp.push_back({XpKind::LootDrop, bonusXp, 0.0f});
        ProgressEvent pe;
        pe.kind = ProgressEvent::Kind::TeamBonus;
        pe.xp = bonusXp;
        pe.wave = s_.waves.wave;
        pe.player = static_cast<std::int8_t>(activePlayer_);
        progress_.push_back(pe);
    }
    emit(EventKind::LootRare, item.pos, 1.0f);
    events_.back().value = static_cast<int>(item.rarity);
    return true;
}

void Game::returnLoanWeapon() {
    if (!p_.loanWeaponActive) {
        s_.player.hasRentalWeapon = false;
        s_.player.rentalWeaponSlot = 255;
        s_.player.rentalWeaponSeed = 0;
        p_.loanWeaponSeed = 0;
        p_.loanWeaponBuild = Build{};
        p_.loanWeaponEmptyTimer = 0.0f;
        return;
    }

    const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int slot = std::clamp(p_.rentalWeaponSlot, 0, n - 1);
    const int oldShotNum = s_.weapon.shotNumber;
    const int oldShotNumLeft = s_.weapon.shotNumberLeft;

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

    WeaponValues origWeapon = computeWeapon(*values_, loadout_.buildOf(p_.savedLoanKind), p_.savedLoanKind);
    origWeapon.reloadTime *= perk_.reloadFactor;
    origWeapon.reloadEmpty *= perk_.reloadFactor;
    origWeapon.sprintToFire *= perk_.sprintToFireFactor;

    WeaponState origS = p_.savedLoanState;
    if (origS.weaponClass != static_cast<int>(p_.savedLoanKind) || origS.magazine <= 0) {
        weapons_[static_cast<std::size_t>(slot)] = origWeapon;
        origS = fullWeapon(slot);
    } else {
        origS.akimbo = origWeapon.akimbo;
        origS.magazine = origWeapon.magazine;
        origS.ammo = std::clamp(std::max(origS.ammo, origS.magazine), 0,
                                origWeapon.magazine + (origWeapon.openBolt ? 0 : 1));
        origS.ammoLeft = origWeapon.akimbo
                             ? std::clamp(std::max(origS.ammoLeft, origS.magazine), 0,
                                          origWeapon.magazine + (origWeapon.openBolt ? 0 : 1))
                             : 0;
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
    p_.reloadCounterSlot[static_cast<std::size_t>(slot)] = p_.savedLoanReloadCounter;

    if ((p_.downedBackupPistolActive || p_.downedAkimboDisabled) && slot == 1) {
        p_.savedSecondaryWeapon = origWeapon;
        p_.savedSecondaryState = origS;
    } else {
        weapons_[static_cast<std::size_t>(slot)] = origWeapon;
        s_.weaponSlots[static_cast<std::size_t>(slot)] = origS;
        if (s_.activeWeapon == slot) {
            weapon_ = origWeapon;
            s_.weapon = origS;
            p_.reloadCounter = p_.savedLoanReloadCounter;
            p_.reloadRem = 0.0f;
            p_.reloadDuration = 1.0f;
            p_.reloadUnderbarrel = false;
            p_.reloadWithChambered = false;
            p_.reloadWithChamberedLeft = false;
            p_.shellsLoaded = 0;
            p_.underbarrelTimer = 0.0f;
            s_.weapon.reloading = false;
            s_.weapon.reloadRatio = 0.0f;
            s_.weapon.reloadTime = 0.0f;
            s_.weapon.chamberRatio = 0.0f;
            s_.weapon.akimboReloadMask = 0;
            s_.weapon.underbarrelActive = false;
            p_.switchTarget = -1;
            p_.switchTime = 0.0f;
            p_.switchDuration = 0.0f;
            p_.switchSwapped = false;
            s_.player.swapRatio = 0.0f;
            p_.pumpTimer = -1.0f;
            p_.pumpReported = false;
            s_.weapon.pumpRatio = 0.0f;
            p_.shotTimer = p_.shotTimerLeft = 0.0f;
            p_.shotQueued = p_.shotQueuedLeft = 0;
            p_.shotInBurst = p_.shotInBurstLeft = 0;
            p_.sprintShotBuffer = p_.sprintShotBufferLeft = 0.0f;
            p_.breathWant = false;
            s_.player.holdingBreath = false;
            s_.player.adsRatio = 0.0f;
        }
    }

    p_.loanWeaponActive = false;
    p_.rentalWeaponSlot = 0;
    p_.savedLoanReloadCounter = 0;
    p_.loanWeaponSeed = 0;
    p_.loanWeaponBuild = Build{};
    p_.loanWeaponEmptyTimer = 0.0f;
    p_.loanWeaponWave = 0;
    s_.player.hasRentalWeapon = false;
    s_.player.rentalWeaponSlot = 255;
    s_.player.rentalWeaponSeed = 0;

    updatePlayerBuffs();
    syncWeaponState();
    emit(EventKind::WeaponDraw, eye());
}

void Game::updatePlayerBuffs() {
    PlayerState& s = s_.player;

    if (s.dead || s.downed || s.bledOut) {
        if (s.killstreak > 0) {
            resetKillstreak();
        }
        if (s.dead) {
            s.buffDamageRemaining = 0.0f;
            s.buffSpeedRemaining = 0.0f;
            s.overdriveRemaining = 0.0f;
            s.buffMask = 0;
        }
    }

    s.buffDamageRemaining = std::max(s.buffDamageRemaining - DT, 0.0f);
    s.buffSpeedRemaining = std::max(s.buffSpeedRemaining - DT, 0.0f);
    s.overdriveRemaining = std::max(s.overdriveRemaining - DT, 0.0f);

    if (s.buffDamageRemaining <= 0.0f) s.buffMask = static_cast<std::uint8_t>(s.buffMask & ~BUFF_BIT_DAMAGE);
    else s.buffMask = static_cast<std::uint8_t>(s.buffMask | BUFF_BIT_DAMAGE);

    if (s.buffSpeedRemaining <= 0.0f) s.buffMask = static_cast<std::uint8_t>(s.buffMask & ~BUFF_BIT_SPEED);
    else s.buffMask = static_cast<std::uint8_t>(s.buffMask | BUFF_BIT_SPEED);

    if (s.overdriveRemaining <= 0.0f) s.buffMask = static_cast<std::uint8_t>(s.buffMask & ~BUFF_BIT_OVERDRIVE);
    else s.buffMask = static_cast<std::uint8_t>(s.buffMask | BUFF_BIT_OVERDRIVE);

    const int active = std::clamp(s_.activeWeapon, 0, MAX_WEAPON_SLOTS - 1);
    const WeaponValues& base = weapons_[static_cast<std::size_t>(active)];
    float dmgMult = 1.0f;
    float speedMult = 1.0f;
    float rateMult = 1.0f;
    if (s.overdriveRemaining > 0.0f) {
        dmgMult = std::max(dmgMult, values_->killstreaks.overdriveDamageFactor);
        speedMult = std::max(speedMult, values_->killstreaks.overdriveSpeedFactor);
        rateMult = std::max(rateMult, values_->killstreaks.overdriveFireRateFactor);
    }
    if (s.buffDamageRemaining > 0.0f) {
        dmgMult = std::max(dmgMult, values_->loot.damageBuffFactor);
    }
    if (s.buffSpeedRemaining > 0.0f) {
        speedMult = std::max(speedMult, values_->loot.speedBuffFactor);
    }
    const CommanderVexValues& kv = values_->commanderVex;
    if (s.vexBuffWaves > 0 && s.vexBuffKind != VexBuffKind::None) {
        if (s.vexBuffKind == VexBuffKind::Damage) dmgMult *= std::max(kv.buffDamageFactor, 1.0f);
        else if (s.vexBuffKind == VexBuffKind::Speed) speedMult *= std::max(kv.buffSpeedFactor, 1.0f);
        else if (s.vexBuffKind == VexBuffKind::FireRate) rateMult *= std::max(kv.buffFireRateFactor, 1.0f);
    }
    const OverdriveValues& od = values_->overdrive;
    if (s_.overdrive.midWaveEvent == MidWaveEvent::TurboFever) {
        const float tf = std::max(od.turboSpeedFactor, 1.0f);
        speedMult *= tf;
        rateMult *= tf;
    }
    if (p_.bloodlustSpeedRem > 0.0f) {
        speedMult *= (1.0f + std::max(od.bloodlustSpeedBonus, 0.0f));
    }
    if (s.overdrive.godModeRemaining > 0.0f) {
        speedMult *= std::max(od.godModeSpeedFactor, 1.0f);
    }
    if (p_.endlessRushRem > 0.0f && p_.endlessRushStacks > 0) {
        if (const int erTier = upgradeTier(RunUpgrade::EndlessRush); erTier > 0) {
            const float perStack = erTier == 1 ? od.endlessRushRofT1 : (erTier == 2 ? od.endlessRushRofT2 : od.endlessRushRofT3);
            rateMult *= (1.0f + std::max(perStack, 0.0f) * static_cast<float>(p_.endlessRushStacks));
        }
    }
    if (coopActive_ && anyTeammateDowned(activePlayer_)) {
        if (const int sbTier = upgradeTier(RunUpgrade::SacrificeBuff); sbTier > 0) {
            const float bonus = sbTier == 1 ? od.sacrificeRofT1 : (sbTier == 2 ? od.sacrificeRofT2 : od.sacrificeRofT3);
            rateMult *= (1.0f + std::max(bonus, 0.0f));
        }
    }
    if (s.overdrive.crownStacks > 0) {
        const float stacks = static_cast<float>(s.overdrive.crownStacks);
        dmgMult *= (1.0f + std::max(od.crownDamageBonus, 0.0f) * stacks);
        rateMult *= (1.0f + std::max(od.crownRofBonus, 0.0f) * stacks);
    }
    weapon_.damage = base.damage * dmgMult;
    weapon_.moveSpeedFactor = base.moveSpeedFactor * speedMult;
    weapon_.fireRate = base.fireRate * rateMult;

    if (s_.weapon.reloading && p_.reloadRem > 0.0f) {
        float reloadFactor = 1.0f;
        if ((s.buffMask & BUFF_BIT_OVERDRIVE) != 0) {
            reloadFactor = std::min(reloadFactor, std::clamp(values_->killstreaks.overdriveReloadFactor, 0.2f, 1.0f));
        }
        if ((s.buffMask & BUFF_BIT_SPEED) != 0) {
            reloadFactor = std::min(reloadFactor, std::clamp(values_->loot.reloadBuffFactor, 0.45f, 1.0f));
        }
        if (s.vexBuffWaves > 0 && s.vexBuffKind == VexBuffKind::Reload) {
            reloadFactor *= std::clamp(kv.buffReloadFactor, 0.45f, 1.0f);
        }
        if (s_.overdrive.midWaveEvent == MidWaveEvent::TurboFever) {
            reloadFactor /= std::max(od.turboSpeedFactor, 1.0f);
        }
        reloadFactor = std::max(reloadFactor, 0.15f);
        if (reloadFactor < 0.999f) {
            const float extraDt = DT * (1.0f / reloadFactor - 1.0f);
            p_.reloadRem = std::max(p_.reloadRem - extraDt, 0.0f);
            s_.weapon.reloadTime += extraDt;
        }
    }
}

// ---------------------------------------------------------------------------
// 4. Killstreak Rewards (UAV, Mortar Strike, Combat Overdrive) + [E] Events
// ---------------------------------------------------------------------------

void Game::recordKillstreakKill() {
    if (!map_.waves || map_.fortress || pvpActive_) return;
    PlayerState& s = s_.player;
    if (s.dead || s.downed || s.bledOut) return;

    ++s.killstreak;
    const KillstreakValues& ks = values_->killstreaks;

    for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
        const KillstreakKind kind = loadout_.killstreaks[static_cast<std::size_t>(slot)];
        const int rawNeeded = killstreakKills(ks, kind);
        const int needed = rawNeeded > 0 ? std::max(1, rawNeeded - perk_.killstreakDiscount) : 0;
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << slot);
        if (needed > 0 && s.killstreak % needed == 0 && (s.streakReadyMask & bit) == 0) {
            s.streakReadyMask = static_cast<std::uint8_t>(s.streakReadyMask | bit);
            emit(EventKind::KillstreakReady, s.pos, 1.0f);
            events_.back().value = static_cast<int>(kind) + 1;
        }
    }
}

void Game::resetKillstreak() {
    s_.player.killstreak = 0;
}

void Game::updateMortarTarget() {
    PlayerState& s = s_.player;
    if (!s.mortarAiming) {
        s.mortarTargetValid = false;
        s.mortarRoofBlocked = false;
        return;
    }
    const Vec3 look = lookDirection(s.yaw, s.pitch);
    const RayHit hit = physics_.raycast(eye(), look, 120.0f);
    if (!hit.hit || hit.distance < 2.0f) {
        s.mortarTargetValid = false;
        s.mortarRoofBlocked = false;
        return;
    }
    Vec3 target = hit.pos;
    if (hit.normal.y < 0.45f) {
        const Vec3 inFront = hit.pos + hit.normal * 0.25f + Vec3{0.0f, 0.45f, 0.0f};
        const RayHit ground = physics_.raycast(inFront, Vec3{0.0f, -1.0f, 0.0f}, 24.0f);
        if (ground.hit) target = ground.pos;
    }
    s.mortarTargetPos = target;
    s.mortarTargetValid = true;
    const RayHit sky = physics_.raycast(target + Vec3{0.0f, 0.35f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}, 50.0f);
    s.mortarRoofBlocked = sky.hit;
}

void Game::handleKillstreaks(const Input& e) {
    if (!map_.waves) return;
    PlayerState& s = s_.player;
    if (s.dead || s.downed || s.bledOut) {
        s.mortarAiming = false;
        s.mortarTargetValid = false;
        s.mortarRoofBlocked = false;
        s.ksTurret.sentryPreview = false;
        s.ksTurret.previewClear = false;
        return;
    }

    WaveState& ws = s_.waves;

    // Return loan weapon automatically once completely empty (including underbarrel).
    if (p_.loanWeaponActive) {
        const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
        const int lp = std::clamp(p_.rentalWeaponSlot, 0, n - 1);
        const WeaponState& lw = (s_.activeWeapon == lp) ? s_.weapon : s_.weaponSlots[static_cast<std::size_t>(lp)];
        const bool mainEmpty = (lw.ammo <= 0) && (!lw.akimbo || lw.ammoLeft <= 0) && (lw.reserve == 0);
        const bool ubEmpty =
            (lw.underbarrelKind == 0) || (lw.underbarrelAmmo <= 0 && lw.underbarrelReserve == 0);
        if (mainEmpty && ubEmpty && !lw.reloading) {
            p_.loanWeaponEmptyTimer += DT;
            const bool dryAttempt =
                (s_.activeWeapon == lp) && !s.knifeEquipped &&
                (newlyPressed(e.buttons, p_.prevButtons, BTN_FIRE) ||
                 (lw.akimbo && newlyPressed(e.buttons, p_.prevButtons, BTN_AIM)) ||
                 newlyPressed(e.buttons, p_.prevButtons, BTN_RELOAD));
            if (p_.loanWeaponEmptyTimer >= 0.40f || dryAttempt) {
                returnLoanWeapon();
            }
        } else {
            p_.loanWeaponEmptyTimer = 0.0f;
        }
    }

    // --- Event interactions ([E] for Supply Crate & rare loot / loan weapons) ---
    bool hasEventInteraction = false;
    if (!s.canRevive && s.revivingTarget < 0 && ws.contractActive && ws.contractKind == MiniContractKind::Supply &&
        horizontalDistance(s.pos, ws.contractPos) <= SUPPLY_RANGE &&
        std::fabs(s.pos.y - ws.contractPos.y) <= 2.2f) {
        s.canInteract = true;
        s.interactKind = 3;
        hasEventInteraction = true;
        if ((e.buttons & BTN_PLATE) != 0) {
            s.plateRatio = 0.0f;
            p_.ePlateLock = true;
            const float dur = std::max(values_->miniContract.supplyHoldDuration, 0.25f);
            ws.contractProgress = std::min(ws.contractProgress + DT / dur, 1.0f);
            if (ws.contractProgress >= 1.0f) {
                const Vec3 cratePos = ws.contractPos;
                ws.contractActive = false;
                ws.contractCompleted = true;
                ws.contractProgress = 1.0f;
                s.canInteract = false;
                s.interactKind = 0;
                std::erase_if(s_.worldObjects, [](const WorldObject& o) { return o.kind == WorldObjectKind::SupplyCrate; });

                const int xp = std::max(values_->miniContract.supplyXp, 0);
                auto refillPlayerSupply = [&](PlayerState& ps, WeaponState& activeW,
                                              std::array<WeaponState, STATE_WEAPON_SLOTS>& slots,
                                              WeaponState& stowed, int activeIdx, int wCount,
                                              HudState& hud) {
                    if (!ps.dead && !ps.bledOut) {
                        ps.armor = ps.armorMax;
                        ps.sparePlates =
                            std::min(ps.sparePlates + 2, std::max(ps.sparePlates, values_->armor.maxSparePlates));
                        const int n = std::clamp(wCount, 2, STATE_WEAPON_SLOTS);
                        const int act = std::clamp(activeIdx, 0, n - 1);
                        slots[static_cast<std::size_t>(act)] = activeW;
                        for (int k = 0; k < n; ++k) {
                            WeaponState& wsk = slots[static_cast<std::size_t>(k)];
                            wsk.ammo = wsk.magazine;
                            if (wsk.akimbo) wsk.ammoLeft = wsk.magazine;
                            wsk.reserve = wsk.reserveMax;
                            wsk.underbarrelAmmo = wsk.underbarrelMag;
                            wsk.underbarrelReserve = wsk.underbarrelReserveMax;
                        }
                        activeW = slots[static_cast<std::size_t>(act)];
                        stowed = slots[static_cast<std::size_t>((act + 1) % n)];
                    }
                    if (xp > 0) {
                        hud.xpTotal += xp;
                        hud.xp.push_back({XpKind::Objective, xp, 0.0f});
                    }
                };
                if (!coopActive_) {
                    refillPlayerSupply(s_.player, s_.weapon, s_.weaponSlots, s_.stowedWeapon, s_.activeWeapon,
                                       s_.weaponCount, s_.hud);
                } else {
                    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                        PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                        if (!sl.occupied) continue;
                        if (p == activePlayer_) {
                            refillPlayerSupply(s_.player, s_.weapon, s_.weaponSlots, s_.stowedWeapon,
                                               s_.activeWeapon, s_.weaponCount, s_.hud);
                        } else {
                            refillPlayerSupply(sl.player, sl.weaponState, sl.weaponSlots, sl.stowedWeapon,
                                               sl.activeWeapon, sl.weaponCount, sl.hud);
                        }
                    }
                }
                if (xp > 0) {
                    ProgressEvent pe;
                    pe.kind = ProgressEvent::Kind::TeamBonus;
                    pe.xp = xp;
                    pe.wave = ws.wave;
                    pe.player = coopActive_ ? -1 : 0;
                    progress_.push_back(pe);
                }
                emit(EventKind::ContractComplete, cratePos, static_cast<float>(xp));
                events_.back().value = static_cast<int>(MiniContractKind::Supply);
                if (coopActive_) events_.back().player = -1;
                spawnRareLoot(cratePos, true);
            }
        }
    }

    if (!hasEventInteraction && !s.canRevive && s.revivingTarget < 0 && !s_.loot.empty()) {
        for (std::size_t i = 0; i < s_.loot.size();) {
            const LootDrop& l = s_.loot[i];
            if (l.kind >= LOOT_BUFF_DAMAGE && l.kind != LOOT_RENTAL_WEAPON &&
                std::fabs(l.pos.y - s.pos.y) <= 1.8f &&
                horizontalDistance(l.pos, s.pos) <= LOOT_WALK_RANGE) {
                if (pickUpLootItem(i)) continue;
            }
            ++i;
        }

        int bestLoan = -1;
        float bestLoanDist = LOOT_INTERACT_RANGE;
        int bestBuff = -1;
        float bestBuffDist = LOOT_INTERACT_RANGE;
        for (std::size_t i = 0; i < s_.loot.size(); ++i) {
            const LootDrop& l = s_.loot[i];
            if (l.kind < LOOT_BUFF_DAMAGE) continue;
            if (std::fabs(l.pos.y - s.pos.y) > 1.8f) continue;
            const float d = horizontalDistance(l.pos, s.pos);
            if (l.kind == LOOT_RENTAL_WEAPON) {
                if (s.ksJuggernaut.suitActive) continue;
                if (d < bestLoanDist) {
                    bestLoanDist = d;
                    bestLoan = static_cast<int>(i);
                }
            } else if (d < bestBuffDist) {
                bestBuffDist = d;
                bestBuff = static_cast<int>(i);
            }
        }
        const int targetIdx = (bestLoan >= 0) ? bestLoan : bestBuff;
        if (targetIdx >= 0) {
            if (!s.canInteract) {
                s.canInteract = true;
                s.interactKind = 4;
            }
            if (newlyPressed(e.buttons, p_.prevButtons, BTN_PLATE)) {
                s.plateRatio = 0.0f;
                p_.ePlateLock = true;
                if (pickUpLootItem(static_cast<std::size_t>(targetIdx))) {
                    s.canInteract = false;
                    s.interactKind = 0;
                }
            }
        }
    }

    // --- Killstreak activation (keys 4 / 5 / 6) ---
    // Operation Fortress and 1v1 PvP disable player killstreaks completely.
    if (map_.fortress || pvpActive_) return;
    const KillstreakValues& ks = values_->killstreaks;

    auto activateKillstreak = [&](KillstreakKind kind) {
        switch (kind) {
        case KillstreakKind::Uav: {
            ws.uavRemaining = std::max(ws.uavRemaining, ks.uavDuration);
            ws.uavOwner = static_cast<std::int8_t>(activePlayer_);
            emit(EventKind::UavActive, s.pos, ks.uavDuration);
            break;
        }
        case KillstreakKind::MortarStrike: {
            const Vec3 target = s.mortarTargetValid ? s.mortarTargetPos : [&]() {
                const Vec3 look = lookDirection(s.yaw, s.pitch);
                const RayHit hit = physics_.raycast(eye(), look, 120.0f);
                if (hit.hit && hit.distance >= 2.0f && look.y < 0.45f) return hit.pos;
                return s.pos + normalized(horizontal(look)) * 18.0f;
            }();

            const int salvos = std::clamp(ks.mortarSalvos, 1, static_cast<int>(MAX_MORTAR_TARGETS));
            const float warn = std::max(ks.mortarWarning, 0.25f);
            const float spread = salvos > 1 ? std::max(ks.mortarDuration, 0.4f) / static_cast<float>(salvos - 1) : 0.0f;
            Random mortarRng = eventRng(s_, target, 0xA4711E00ull);
            for (int i = 0; i < salvos && s_.mortarTargets.size() < MAX_MORTAR_TARGETS; ++i) {
                Vec3 impact = target;
                if (i > 0 && ks.mortarSpread > 0.0f) {
                    const float a = mortarRng.range(0.0f, 2.0f * PI);
                    const float r = ks.mortarSpread * std::sqrt(mortarRng.unit());
                    impact.x += std::cos(a) * r;
                    impact.z += std::sin(a) * r;
                }
                const RayHit ground = physics_.raycast(Vec3{impact.x, impact.y + 32.0f, impact.z},
                                                       Vec3{0.0f, -1.0f, 0.0f}, 64.0f);
                if (ground.hit) impact.y = ground.pos.y;

                MortarTarget mt;
                mt.pos = impact;
                mt.remaining = warn + static_cast<float>(i) * spread;
                mt.duration = mt.remaining;
                mt.radius = std::max(ks.mortarRadius, 2.0f);
                mt.owner = static_cast<std::int8_t>(activePlayer_);
                s_.mortarTargets.push_back(mt);
            }

            emit(EventKind::MortarIncoming, target, 1.0f);
            break;
        }
        case KillstreakKind::Overdrive: {
            const float dur = std::max(ks.overdriveDuration, 5.0f);
            if (!s.dead && !s.bledOut && !s.downed) {
                s.buffMask = static_cast<std::uint8_t>(s.buffMask | BUFF_BIT_OVERDRIVE);
                s.overdriveRemaining = std::max(s.overdriveRemaining, dur);
                s_.weapon.ammo = std::max(s_.weapon.ammo, s_.weapon.magazine);
                if (s_.weapon.akimbo) s_.weapon.ammoLeft = std::max(s_.weapon.ammoLeft, s_.weapon.magazine);
                s_.weapon.reloading = false;
                s_.weapon.reloadRatio = 0.0f;
                s_.weapon.akimboReloadMask = 0;
                p_.reloadRem = 0.0f;
                syncWeaponState();
            }
            emit(EventKind::OverdriveActive, s.pos, dur);
            break;
        }
        default:
            break;
        }
    };

    static constexpr std::array<InputButton, KILLSTREAK_SLOTS> STREAK_KEYS = {
        BTN_STREAK_1,
        BTN_STREAK_2,
        BTN_STREAK_3,
    };
    auto findMortarSlot = [&]() -> int {
        for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
            if (loadout_.killstreaks[static_cast<std::size_t>(slot)] == KillstreakKind::MortarStrike &&
                (s.streakReadyMask & static_cast<std::uint8_t>(1u << slot)) != 0) {
                return slot;
            }
        }
        return -1;
    };
    auto endMortarAiming = [&](float cooldown) {
        s.mortarAiming = false;
        s.mortarTargetValid = false;
        s.mortarRoofBlocked = false;
        s.adsRatio = 0.0f;
        if (cooldown > 0.0f) p_.equipmentCooldown = std::max(p_.equipmentCooldown, cooldown);
    };

    if (s.empRemaining > 0.0f) {
        if (s.mortarAiming) endMortarAiming(0.0f);
        s.ksTurret.sentryPreview = false;
        s.ksTurret.previewClear = false;
        return;
    }

    if (!s.mortarAiming && ksAirstrikeAiming(e)) return;
    if (!s.mortarAiming && !s.ksAirstrike.tabletOpen() && ksTurretAiming(e)) return;

    if (s.mortarAiming) {
        const int mortarSlot = findMortarSlot();
        const bool busy = s.mantling || p_.knifeTime >= 0.0f || s.grenadeInHand != 0 || s.plateRatio > 0.0f ||
                          s.stimRatio > 0.0f || s.revivingRatio > 0.0f;
        if (mortarSlot < 0 || busy) {
            endMortarAiming(0.0f);
            return;
        }
        updateMortarTarget();

        const bool cancel =
            newlyPressed(e.buttons, p_.prevButtons, STREAK_KEYS[static_cast<std::size_t>(mortarSlot)]) ||
            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_1) ||
            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_2) ||
            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_3) ||
            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_SWAP) ||
            newlyPressed(e.buttons, p_.prevButtons, BTN_EQUIP_KNIFE);
        if (cancel) {
            endMortarAiming(0.18f);
            emit(EventKind::WeaponDraw, eye());
            return;
        }

        if (newlyPressed(e.buttons, p_.prevButtons, BTN_FIRE) && s.mortarTargetValid) {
            s.streakReadyMask = static_cast<std::uint8_t>(s.streakReadyMask & ~(1u << mortarSlot));
            activateKillstreak(KillstreakKind::MortarStrike);
            endMortarAiming(0.25f);
        }
        return;
    }

    for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << slot);
        if (newlyPressed(e.buttons, p_.prevButtons, STREAK_KEYS[static_cast<std::size_t>(slot)]) &&
            (s.streakReadyMask & bit) != 0) {
            const KillstreakKind kind = loadout_.killstreaks[static_cast<std::size_t>(slot)];
            if (kind == KillstreakKind::MortarStrike) {
                const bool free = !s.mantling && p_.knifeTime < 0.0f && s.grenadeInHand == 0 &&
                                  s.plateRatio <= 0.0f && s.stimRatio <= 0.0f && s.revivingRatio <= 0.0f;
                if (free) {
                    s.mortarAiming = true;
                    s.adsRatio = 0.0f;
                    s_.weapon.reloading = false;
                    s_.weapon.reloadRatio = 0.0f;
                    p_.switchTarget = -1;
                    s.swapRatio = 0.0f;
                    updateMortarTarget();
                    emit(EventKind::WeaponDraw, eye());
                }
                break;
            }
            if (static_cast<int>(kind) >= static_cast<int>(KillstreakKind::JammerPulse)) {
                if (activateNewKillstreak(kind, slot)) {
                    s.streakReadyMask = static_cast<std::uint8_t>(s.streakReadyMask & ~bit);
                }
                break;
            }
            s.streakReadyMask = static_cast<std::uint8_t>(s.streakReadyMask & ~bit);
            activateKillstreak(kind);
        }
    }
}

bool Game::activateNewKillstreak(KillstreakKind kind, int slot) {
    switch (kind) {
    case KillstreakKind::JammerPulse:
    case KillstreakKind::Napalm:
    case KillstreakKind::A10Strafe:
        return ksAirstrikeActivate(kind, slot);
    case KillstreakKind::PlayerSentry:
    case KillstreakKind::HunterDrones:
        return ksTurretActivate(kind, slot);
    case KillstreakKind::JuggernautSuit:
        return ksJuggernautActivate(kind, slot);
    case KillstreakKind::K9Unit:
        return ksK9Activate(kind, slot);
    default:
        return false;
    }
}

void Game::moveMortar() {
    if (!s_.mortarTargets.empty()) {
        const KillstreakValues& ks = values_->killstreaks;
        const float warn = std::max(ks.mortarWarning, 0.25f);

        for (std::size_t i = 0; i < s_.mortarTargets.size();) {
            MortarTarget& mt = s_.mortarTargets[i];
            const float prev = mt.remaining;
            mt.remaining -= DT;

            if (prev > warn && mt.remaining <= warn) {
                emit(EventKind::MortarIncoming, mt.pos, 0.85f);
                events_.back().player = mt.owner;
            }

            if (mt.remaining > 0.0f) {
                ++i;
                continue;
            }

            const MortarTarget hit = mt;
            s_.mortarTargets.erase(s_.mortarTargets.begin() + static_cast<std::ptrdiff_t>(i));

            if (hit.owner == -2) {
                const OverdriveValues& od = values_->overdrive;
                const float rad = hit.radius > 0.0f ? hit.radius : od.artilleryRadius;
                const std::size_t evStart = events_.size();
                {
                    struct EnvGuard {
                        bool& flag;
                        bool prev;
                        explicit EnvGuard(bool& f) : flag(f), prev(f) { f = true; }
                        ~EnvGuard() { flag = prev; }
                    } envGuard(environmentalDamage_);
                    const SourceScope source(source_, {KillSource::Other, -1});
                    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::ArtilleryPanic, EnemyType::Soldier});
                    explode(hit.pos + Vec3{0.0f, 0.25f, 0.0f}, rad, od.artilleryDamage, 1.0f, false);
                }
                for (std::size_t k = evStart; k < events_.size(); ++k) {
                    if (events_[k].kind == EventKind::Explosion) {
                        events_[k].value = EXPLOSION_ARTILLERY_PANIC;
                        if (coopActive_) events_[k].player = -1;
                        break;
                    }
                }
                emit(EventKind::MortarImpact, hit.pos, rad);
                if (coopActive_) events_.back().player = -1;
            } else if (hit.owner < 0) {
                const CommanderVexValues& kv = values_->commanderVex;
                float sf = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                               ? values_->waveRisk.noRegenDamageFactor
                               : 1.0f;
                if (s_.waves.hardcore) sf *= values_->hardcore.enemyDamageFactor;
                const float vexCoopT = vexCoopOffenseFactor();
                if (vexCoopT > 0.0f) {
                    sf *= (1.0f + values_->bossWave.coopAbilityDamageMaxBonus * vexCoopT);
                }
                const float rad = hit.radius > 0.0f ? hit.radius : kv.mortarRadius;
                const std::size_t evStart = events_.size();
                {
                    const SourceScope source(source_, {KillSource::Other, -1});
                    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::VexRocket, EnemyType::CommanderVex});
                    explode(hit.pos + Vec3{0.0f, 0.25f, 0.0f}, rad, kv.mortarDamage * sf, 1.0f, true);
                }
                for (std::size_t k = evStart; k < events_.size(); ++k) {
                    if (events_[k].kind == EventKind::Explosion) {
                        events_[k].value = EXPLOSION_MORTAR;
                        if (coopActive_) events_[k].player = -1;
                        break;
                    }
                }
                emit(EventKind::MortarImpact, hit.pos, rad);
                if (coopActive_) events_.back().player = -1;
            } else {
                const PlayerContextScope ctx(*this, hit.owner);

                const std::size_t evStart = events_.size();
                {
                    const SourceScope source(source_, {KillSource::Killstreak, static_cast<int>(KillstreakKind::MortarStrike)});
                    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::SelfMortar, EnemyType::Soldier});
                    explode(hit.pos + Vec3{0.0f, 0.25f, 0.0f}, hit.radius, ks.mortarDamage, 0.15f, false);
                }
                for (std::size_t k = evStart; k < events_.size(); ++k) {
                    if (events_[k].kind == EventKind::Explosion) {
                        events_[k].value = EXPLOSION_MORTAR;
                        break;
                    }
                }
                emit(EventKind::MortarImpact, hit.pos, hit.radius);
                events_.back().player = hit.owner;
            }
        }
    }

    if (!map_.waves) return;
    if (s_.waves.contractActive && s_.waves.contractKind == MiniContractKind::Hvt &&
        s_.waves.contractTargetIndex >= 0 &&
        static_cast<std::size_t>(s_.waves.contractTargetIndex) < s_.soldiers.size() &&
        !s_.soldiers[static_cast<std::size_t>(s_.waves.contractTargetIndex)].alive) {
        checkHvtKill(static_cast<std::size_t>(s_.waves.contractTargetIndex));
    }

    struct KillInfo {
        Vec3 pos;
        std::int8_t player = 0;
        bool countsForStreak = true;
    };
    std::vector<KillInfo> tickKills;
    for (const Event& ev : events_) {
        if (ev.kind == EventKind::Kill) {
            tickKills.push_back({ev.pos, ev.player, true});
        }
    }
    if (tickKills.empty()) return;
    {
        std::size_t k = 0;
        for (const ProgressEvent& pe : progress_) {
            if (pe.kind != ProgressEvent::Kind::Kill) continue;
            if (k < tickKills.size() &&
                (pe.source == KillSource::Killstreak || pe.source == KillSource::Fortress)) {
                tickKills[k].countsForStreak = false;
            }
            ++k;
        }
    }

    for (const KillInfo& ki : tickKills) {
        if (!ki.countsForStreak) {
            // no streak, but loot like any other kill
        } else if (!coopActive_) {
            recordKillstreakKill();
        } else if (ki.player >= 0 && ki.player < MAX_COOP_PLAYERS &&
                   slots_[static_cast<std::size_t>(ki.player)].occupied) {
            const PlayerContextScope ctx(*this, ki.player);
            recordKillstreakKill();
        }
        spawnRareLoot(ki.pos, false);
    }

    const float spBonus = specialWaveXpBonus();
    if (spBonus > 0.0f) {
        for (ProgressEvent& pe : progress_) {
            if (pe.kind != ProgressEvent::Kind::Kill || pe.xp <= 0) continue;
            const int extra = static_cast<int>(std::lround(static_cast<float>(pe.xp) * spBonus));
            if (extra <= 0) continue;
            pe.xp += extra;
            if (!coopActive_) {
                s_.hud.xpTotal += extra;
                s_.hud.xp.push_back({XpKind::Objective, extra, 0.0f});
            } else if (pe.player >= 0 && pe.player < MAX_COOP_PLAYERS &&
                       slots_[static_cast<std::size_t>(pe.player)].occupied) {
                PlayerSlot& sl = slots_[static_cast<std::size_t>(pe.player)];
                sl.hud.xpTotal += extra;
                sl.hud.xp.push_back({XpKind::Objective, extra, 0.0f});
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 5. Deterministic Test Setters for Tests & Verification Screenshots
// ---------------------------------------------------------------------------

void Game::testSetSpecialWave(SpecialWave preview, SpecialWave active) {
    s_.waves.specialPreview = preview;
    s_.waves.specialActive = active;
    if (active != SpecialWave::None) {
        lastSpecialWave_ = active;
        if (s_.waves.sinceWaveStart < 2.0f) s_.waves.sinceWaveStart = 2.0f;
    }
}

void Game::testSetMiniObjective(MiniContractKind kind, Vec3 pos, int targetIndex, float remaining) {
    WaveState& ws = s_.waves;
    ws.contractKind = kind;
    ws.contractActive = (kind != MiniContractKind::None);
    ws.contractCompleted = false;
    ws.contractPos = pos;
    ws.contractTargetIndex = targetIndex;
    ws.contractRemaining = std::max(remaining, 0.0f);
    ws.contractDuration = std::max(remaining, 1.0f);
    ws.contractProgress = 0.0f;
    objectiveStartedForWave_ = (kind != MiniContractKind::None);

    std::erase_if(s_.worldObjects, [](const WorldObject& o) { return o.kind == WorldObjectKind::SupplyCrate; });
    if (kind == MiniContractKind::Hvt && targetIndex >= 0 && static_cast<std::size_t>(targetIndex) < s_.soldiers.size()) {
        SoldierState& hvt = s_.soldiers[static_cast<std::size_t>(targetIndex)];
        if (hvt.alive) {
            const float factor = std::max(values_->miniContract.hvtHpFactor, 1.0f);
            hvt.health *= factor;
            soldiers_[static_cast<std::size_t>(targetIndex)].maxHealth =
                std::max(soldiers_[static_cast<std::size_t>(targetIndex)].maxHealth * factor, hvt.health);
            hvt.maxHealth = soldiers_[static_cast<std::size_t>(targetIndex)].maxHealth;
            hvt.helmet = true;
            SoldierInternal& hvtIntern = soldiers_[static_cast<std::size_t>(targetIndex)];
            hvtIntern.helmetRem = std::max(hvtIntern.helmetRem, values_->armored.helmet);
            hvtIntern.helmetMax = std::max(hvtIntern.helmetMax, hvtIntern.helmetRem);
            hvt.helmetHpFraction =
                hvtIntern.helmetMax > 0.0f ? std::clamp(hvtIntern.helmetRem / hvtIntern.helmetMax, 0.0f, 1.0f) : 0.0f;
            ws.contractPos = hvt.figure.pos;
        }
    } else if (kind == MiniContractKind::Supply && s_.worldObjects.size() < MAX_WORLD_OBJECTS) {
        WorldObject crate;
        crate.kind = WorldObjectKind::SupplyCrate;
        crate.owner = -1;
        crate.pos = pos;
        crate.age = 3.0f;
        crate.duration = ws.contractDuration;
        crate.charges = 1;
        s_.worldObjects.push_back(crate);
    }
}

void Game::testActivateMortarTarget(float fieldCharge) {
    int mortarSlot = 1;
    for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
        if (loadout_.killstreaks[static_cast<std::size_t>(slot)] == KillstreakKind::MortarStrike) {
            mortarSlot = slot;
            break;
        }
    }
    s_.player.streakReadyMask = static_cast<std::uint8_t>(s_.player.streakReadyMask | (1u << mortarSlot));
    s_.player.mortarAiming = true;
    updateMortarTarget();
    if (fieldCharge >= 0.0f) {
        s_.player.fieldCharge = std::clamp(fieldCharge, 0.0f, 1.0f);
    }
}

} // namespace milly
