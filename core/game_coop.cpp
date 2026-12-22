// Co-op mode (M6): up to 10 players in wave mode on the same map.
// Each player has their own PlayerSlot with their own physics character, loadout,
// weapons, armor, HUD, and progress events. In single-player (coopActive_ == false)
// no function in this file is called; solo simulation remains bit-identical.
#include "core/game.h"

#include "core/game_helpers.h"
#include "core/tick.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace game_helpers;

namespace {

// Matches hitBox() in game_weapons.cpp (+12% head/chest/arms + neck fill) so
// PvP / teammate silhouettes register reliably despite movement and flinch.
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

Build stripAkimboFromBuild(const Build& b, const Values& values, WeaponClass wc) {
    Build out = b;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const Slot sl = static_cast<Slot>(i);
        const std::string& id = out.in(sl);
        if (id.empty()) continue;
        if (const AttachmentValues* a = findAttachment(values, id, wc); a && a->akimbo) {
            out.in(sl).clear();
        }
    }
    return out;
}

} // namespace

Vec3 Game::coopSpawnPoint(int slot) const {
    static constexpr Vec3 OFFSET[MAX_COOP_PLAYERS] = {
        {-1.4f, 0.0f, 0.0f},
        {1.4f, 0.0f, 0.0f},
        {0.0f, 0.0f, -1.4f},
        {0.0f, 0.0f, 1.4f},
        {-1.4f, 0.0f, -1.4f},
        {1.4f, 0.0f, -1.4f},
        {-1.4f, 0.0f, 1.4f},
        {1.4f, 0.0f, 1.4f},
        {-2.8f, 0.0f, 0.0f},
        {2.8f, 0.0f, 0.0f},
    };
    const int idx = std::clamp(slot, 0, MAX_COOP_PLAYERS - 1);
    const Vec3 target = map_.playerSpawn + OFFSET[idx];
    if (physics_.characterFits(target, false)) return target;
    for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
        const Vec3 alt = map_.playerSpawn + OFFSET[(idx + i) % MAX_COOP_PLAYERS];
        if (physics_.characterFits(alt, false)) return alt;
    }
    return map_.playerSpawn;
}

Vec3 Game::coopSafeSpawnPoint(int slot) const {
    const Vec3 fallback = coopSpawnPoint(slot);
    if (s_.waves.phase != WavePhase::Combat) return fallback;

    static constexpr Vec3 OFFSET[MAX_COOP_PLAYERS] = {
        {-1.4f, 0.0f, 0.0f},  {1.4f, 0.0f, 0.0f},  {0.0f, 0.0f, -1.4f}, {0.0f, 0.0f, 1.4f},  {-1.4f, 0.0f, -1.4f},
        {1.4f, 0.0f, -1.4f},  {-1.4f, 0.0f, 1.4f}, {1.4f, 0.0f, 1.4f},  {-2.8f, 0.0f, 0.0f}, {2.8f, 0.0f, 0.0f},
    };
    static constexpr Vec3 TEAM_OFFSET[4] = {
        {1.6f, 0.0f, 0.0f},
        {-1.6f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.6f},
        {0.0f, 0.0f, -1.6f},
    };

    const int idx = std::clamp(slot, 0, MAX_COOP_PLAYERS - 1);
    std::vector<Vec3> candidates;
    candidates.reserve(MAX_COOP_PLAYERS + 4 * MAX_COOP_PLAYERS);
    for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
        const Vec3 p = map_.playerSpawn + OFFSET[(idx + i) % MAX_COOP_PLAYERS];
        if (physics_.characterFits(p, false)) candidates.push_back(p);
    }
    for (int q = 0; q < MAX_COOP_PLAYERS; ++q) {
        if (q == slot || !isPlayerTargetable(q)) continue;
        const Vec3 base = slots_[static_cast<std::size_t>(q)].player.pos;
        for (const Vec3& v : TEAM_OFFSET) {
            const Vec3 p = base + v;
            if (physics_.characterFits(p, false)) candidates.push_back(p);
        }
    }
    if (candidates.empty()) return fallback;

    auto score = [&](const Vec3& p, bool isDefault) {
        float minEnemy = 50.0f;
        for (const SoldierState& g : s_.soldiers) {
            if (!g.alive) continue;
            float d = horizontalDistance(p, g.figure.pos);
            if (g.type == EnemyType::CommanderVex) d *= 0.5f;
            minEnemy = std::min(minEnemy, d);
        }
        float val = minEnemy;
        for (const FireField& fp : s_.fireZones) {
            if (horizontalDistance(p, fp.pos) < fp.radius + 1.5f) val -= 1000.0f;
        }
        const float mortarR = values_->killstreaks.mortarRadius + 1.5f;
        for (const MortarTarget& mt : s_.mortarTargets) {
            if (horizontalDistance(p, mt.pos) < mortarR) val -= 1000.0f;
        }
        for (int q = 0; q < MAX_COOP_PLAYERS; ++q) {
            if (q == slot || !isPlayerTargetable(q)) continue;
            if (horizontalDistance(p, slots_[static_cast<std::size_t>(q)].player.pos) < 1.0f) val -= 4.0f;
        }
        if (isDefault && minEnemy >= 10.0f) val += 1.0f;
        return val;
    };

    Vec3 best = candidates.front();
    float bestScore = score(best, true);
    for (std::size_t i = 1; i < candidates.size(); ++i) {
        const float w = score(candidates[i], false);
        if (w > bestScore) {
            bestScore = w;
            best = candidates[i];
        }
    }
    return best;
}

void Game::enableCoop(bool withoutRagdollPhysics) {
    coopActive_ = true;
    noCorpsePhysics_ = withoutRagdollPhysics;
    coopTick_ = 0;
    activePlayer_ = 0;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        slots_[static_cast<std::size_t>(p)] = PlayerSlot{};
        physics_.removeCharacterAtSlot(p);
        nav_.setObstacleAtSlot(p, {}, {}, false);
        navVex_.setObstacleAtSlot(p, {}, {}, false);
    }
    for (auto& e : enemyHistory_) e = EnemyHistoryEntry{};
    lagTeammatesActive_ = false;
    lagTeammateTargetable_.fill(false);
    if (map_.waves) {
        s_.waves = WaveState{};
        s_.waves.phase = WavePhase::Prep;
        s_.waves.remaining = values_->waves.prepTime;
    }
}

void Game::loadPlayerContext(int slot) {
    if (slot < 0 || slot >= MAX_COOP_PLAYERS) return;
    const PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    activePlayer_ = slot;
    physics_.selectCharacter(slot);
    loadout_ = sl.loadout;
    weapons_ = sl.weapons;
    perk_ = sl.perk;
    weapon_ = sl.weapon;
    s_.player = sl.player;
    s_.weapon = sl.weaponState;
    s_.stowedWeapon = sl.stowedWeapon;
    s_.weaponSlots = sl.weaponSlots;
    s_.weaponCount = sl.weaponCount;
    s_.activeWeapon = sl.activeWeapon;
    s_.view = sl.view;
    s_.hud = sl.hud;
    s_.waves.shots = sl.shots;
    s_.waves.hits = sl.hits;
    p_ = sl.internal;
}

void Game::loadPlayerView(int slot) {
    if (slot < 0 || slot >= MAX_COOP_PLAYERS) return;
    const PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    activePlayer_ = slot;
    s_.player = sl.player;
    s_.weapon = sl.weaponState;
}

void Game::savePlayerContext(int slot) {
    if (slot < 0 || slot >= MAX_COOP_PLAYERS) return;
    PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    sl.loadout = loadout_;
    sl.weapons = weapons_;
    sl.perk = perk_;
    sl.weapon = weapon_;
    sl.player = s_.player;
    sl.weaponState = s_.weapon;
    sl.stowedWeapon = s_.stowedWeapon;
    sl.weaponSlots = s_.weaponSlots;
    sl.weaponCount = s_.weaponCount;
    sl.activeWeapon = s_.activeWeapon;
    sl.view = s_.view;
    sl.hud = s_.hud;
    sl.shots = s_.waves.shots;
    sl.hits = s_.waves.hits;
    sl.internal = p_;
}

bool Game::addCoopPlayer(int slot, const std::string& name, const Loadout& loadout, bool asSpectator) {
    if (!coopActive_ || slot < 0 || slot >= MAX_COOP_PLAYERS) return false;
    PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    sl = PlayerSlot{};
    sl.occupied = true;
    sl.name = name.empty() ? ("Player " + std::to_string(slot + 1)) : name;
    sl.loadout = pvpActive_ ? sanitizePvpLoadout(loadout, *values_) : loadout;
    sanitize(sl.loadout, *values_);

    const PlayerValues& pv = values_->player;
    Vec3 start = (s_.waves.phase == WavePhase::Combat && !asSpectator) ? coopSafeSpawnPoint(slot)
                                                                       : coopSpawnPoint(slot);
    float startYaw = map_.playerSpawnYaw;
    if (pvpActive_ && slot < 2) {
        pvpSpawnForSlot(slot, s_.pvp.sidesSwapped, start, startYaw);
    }
    physics_.createCharacterAtSlot(slot, {pv.radius, pv.standHeight, pv.crouchHeight}, start);

    loadPlayerContext(slot);
    s_.activeWeapon = 0;
    computeWeapons();
    s_.player = PlayerState{};
    s_.player.pos = start;
    s_.player.yaw = startYaw;
    s_.player.eyeHeight = pv.standEyeHeight;
    s_.player.health = s_.player.healthMax = pvpActive_ ? values_->pvp.maxHealth : pv.maxHealth;
    s_.player.lethalKind = static_cast<std::uint8_t>(loadout_.lethal);
    s_.player.fieldKind = static_cast<std::uint8_t>(loadout_.field);
    s_.player.tacticalKind = tacticalToGrenadeKind(loadout_.effectiveTactical());
    s_.player.fieldCharge = pvpActive_ ? 0.0f : std::clamp(values_->field.startCharge, 0.0f, 1.0f);
    refillWeapon();
    if (pvpActive_) {
        s_.player.armor = s_.player.armorMax = 0.0f;
        s_.player.sparePlates = 0;
        s_.player.fragGrenades = values_->pvp.lethalCount;
        s_.player.tacticalGrenades = values_->pvp.tacticalCount;
    } else if (map_.waves) {
        equip();
        if (map_.fortress) {
            s_.player.fortress.cash = std::max(0, values_->fortress.startCash);
        }
    }
    if (s_.waves.hardcore) {
        const float hpF = values_->hardcore.playerHpFactor;
        s_.player.healthMax = std::max(pv.maxHealth * hpF, 1.0f);
        s_.player.health = s_.player.healthMax;
        // Note: equip() already scales armorMax/armor by playerArmorFactor (do not double-scale!).
    }
    if (asSpectator) {
        s_.player.health = 0.0f;
        s_.player.dead = true;
        s_.player.bledOut = true;
        s_.player.downed = false;
    } else if (s_.waves.phase == WavePhase::Combat) {
        // Brief spawn protection for late joiners in the middle of an active wave.
        s_.player.reviveShieldRemaining = std::max(values_->coop.reviveShieldDuration, 4.0f);
    }
    p_.prevYaw = s_.player.yaw;
    savePlayerContext(slot);
    updateWaveRiskThreshold();
    adaptVexToPlayerCount();
    return true;
}

void Game::removeCoopPlayer(int slot) {
    if (!coopActive_ || slot < 0 || slot >= MAX_COOP_PLAYERS) return;
    slots_[static_cast<std::size_t>(slot)] = PlayerSlot{};
    physics_.removeCharacterAtSlot(slot);
    nav_.setObstacleAtSlot(slot, {}, {}, false);
    navVex_.setObstacleAtSlot(slot, {}, {}, false);
    updateWaveRiskThreshold();
    adaptVexToPlayerCount();
    refreshOverdriveTeammateVisuals();
}

void Game::setCoopLoadout(int slot, const Loadout& loadout) {
    if (!coopActive_ || slot < 0 || slot >= MAX_COOP_PLAYERS) return;
    if (!slots_[static_cast<std::size_t>(slot)].occupied) return;
    loadPlayerContext(slot);
    setLoadout(loadout);
    if (map_.waves && !s_.player.dead && !s_.player.downed) equip();
    savePlayerContext(slot);
}

void Game::setCoopPing(int slot, int pingMs) {
    if (slot < 0 || slot >= MAX_COOP_PLAYERS) return;
    slots_[static_cast<std::size_t>(slot)].pingMs = std::max(pingMs, 0);
}

int Game::coopPlayerCount() const {
    if (!coopActive_) return 1;
    int n = 0;
    for (const PlayerSlot& sl : slots_) n += sl.occupied ? 1 : 0;
    return n;
}

bool Game::isPlayerTargetable(int slot) const {
    if (slot < 0 || slot >= MAX_COOP_PLAYERS) return false;
    const PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    return sl.occupied && !sl.player.dead && !sl.player.downed && !sl.player.bledOut;
}

bool Game::isFriendlyFireActive() const {
    return !downedFiring_ && coopActive_ && s_.waves.hardcore && values_->hardcore.friendlyFire;
}

Figure Game::teammateFigure(int slot) const {
    Figure fig;
    if (slot < 0 || slot >= MAX_COOP_PLAYERS) return fig;
    if (lagTeammatesActive_ && lagTeammateTargetable_[static_cast<std::size_t>(slot)]) {
        return lagTeammateFigures_[static_cast<std::size_t>(slot)];
    }
    const PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    const PlayerState& ps = (slot == activePlayer_) ? s_.player : sl.player;
    fig.pos = ps.pos;
    fig.yaw = ps.yaw;
    fig.walkPhase = sl.stepPhase;
    const float speed = std::hypot(ps.moving.x, ps.moving.z);
    fig.stride = std::clamp(speed / 5.0f, 0.0f, 1.2f);
    fig.aim = std::max(0.45f, ps.adsRatio);
    fig.crouch = ps.crouchRatio;
    return fig;
}

float Game::rayHitsTeammate(Vec3 start, Vec3 dir, float maxDist, int ignoreSlot,
                            int* targetSlot, int* targetPart) const {
    if (targetSlot) *targetSlot = -1;
    if (targetPart) *targetPart = -1;
    if (!canPlayerHitOtherPlayers()) return -1.0f;

    float best = -1.0f;
    int bestSlot = -1;
    int bestPart = -1;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (p == ignoreSlot || !isPlayerTargetable(p)) continue;
        const Figure fig = teammateFigure(p);
        const Vec3 center = fig.pos + Vec3{0.0f, 0.9f, 0.0f};
        const float along = dot(center - start, dir);
        if (along < -1.5f || along > maxDist + 1.5f ||
            length(center - (start + dir * along)) > 1.5f) {
            continue;
        }
        const FigurePose pose = computePose(fig);
        for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
            if (pose[static_cast<std::size_t>(t)].kind == BodyPartKind::Weapon) continue;
            // Match PvE enemy hitboxes (+12% head/chest/arms & neck fill) so PvP silhouettes register reliably.
            const float d = rayHitsBox(start, dir, hitBox(pose[static_cast<std::size_t>(t)]));
            if (d >= 0.0f && d <= maxDist && (best < 0.0f || d < best)) {
                best = d;
                bestSlot = p;
                bestPart = t;
            }
        }
    }
    if (targetSlot) *targetSlot = bestSlot;
    if (targetPart) *targetPart = bestPart;
    return best;
}

void Game::damageTeammateFriendlyFire(int targetSlot, float damage, Vec3 fromPos, Vec3 hitPos,
                                      bool head, bool emitWarning) {
    if (!isFriendlyFireActive()) return;
    if (targetSlot < 0 || targetSlot >= MAX_COOP_PLAYERS || targetSlot == activePlayer_) return;
    if (!isPlayerTargetable(targetSlot)) return;

    const float ffDamage = damage * std::max(values_->hardcore.friendlyFireFactor, 0.0f);
    if (ffDamage <= 0.0f) return;

    const int shooter = activePlayer_;
    bool tookDamage = false;
    bool newlyDowned = false;
    {
        const PlayerContextScope ctx(*this, targetSlot);
        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::FriendlyFire, EnemyType::Soldier, shooter, false});
        const float hpBefore = s_.player.health + s_.player.armor;
        const bool wasDowned = s_.player.downed;
        damagePlayer(ffDamage, fromPos);
        const float hpAfter = s_.player.health + s_.player.armor;
        tookDamage = (hpAfter < hpBefore - 1.0e-4f) || s_.player.downed;
        newlyDowned = !wasDowned && s_.player.downed;
        if (newlyDowned) {
            slots_[static_cast<std::size_t>(targetSlot)].downedByFriendlyFire = true;
        }
    }

    if (tookDamage && emitWarning) {
        bool send = newlyDowned;
        if (shooter >= 0 && shooter < MAX_COOP_PLAYERS) {
            PlayerSlot& slS = slots_[static_cast<std::size_t>(shooter)];
            if (slS.ffWarnCooldown <= 0.0f) send = true;
            if (send) slS.ffWarnCooldown = 0.14f;
        } else {
            send = true;
        }
        if (send) {
            if (shooter >= 0 && shooter < MAX_COOP_PLAYERS) {
                Event evS;
                evS.kind = EventKind::FriendlyFireHit;
                evS.pos = hitPos;
                evS.strength = newlyDowned ? 1.0f : 0.7f;
                evS.value = (targetSlot & 0x0F) | (newlyDowned ? 16 : 0) | (head ? 64 : 0);
                evS.player = static_cast<std::int8_t>(shooter);
                events_.push_back(evS);
            }
            Event evO;
            evO.kind = EventKind::FriendlyFireHit;
            evO.pos = fromPos;
            evO.strength = newlyDowned ? 1.0f : 0.7f;
            evO.value = 32 | ((shooter >= 0 ? shooter : 0) & 0x0F) | (newlyDowned ? 16 : 0) | (head ? 64 : 0);
            evO.player = static_cast<std::int8_t>(targetSlot);
            events_.push_back(evO);
        }
    }
}

bool Game::allCoopPlayersDefeated() const {
    if (!coopActive_) return s_.player.dead;
    int occupied = 0;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        ++occupied;
        if (!sl.player.dead && !sl.player.downed && !sl.player.bledOut) return false;
    }
    return occupied > 0;
}

void Game::saveEnemyHistory() {
    EnemyHistoryEntry& e = enemyHistory_[coopTick_ % LAG_HISTORY_SIZE];
    e.tick = coopTick_;
    e.figures.resize(s_.soldiers.size());
    e.alive.resize(s_.soldiers.size());
    e.shieldOpen.resize(s_.soldiers.size());
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        e.figures[i] = s_.soldiers[i].figure;
        e.alive[i] = s_.soldiers[i].alive;
        e.shieldOpen[i] = s_.soldiers[i].shieldOpen;
    }
    const bool oldLag = lagTeammatesActive_;
    lagTeammatesActive_ = false;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const bool targetable = isPlayerTargetable(p);
        e.playerTargetable[static_cast<std::size_t>(p)] = targetable;
        if (targetable) {
            e.playerFigures[static_cast<std::size_t>(p)] = teammateFigure(p);
        }
    }
    lagTeammatesActive_ = oldLag;
}

bool Game::applyLagCompensation(std::uint32_t targetTick, std::vector<Figure>& backup,
                                std::uint8_t targetTickFrac, std::vector<float>* shieldBackup) {
    if (targetTick == 0 || coopTick_ <= 1 || targetTick >= coopTick_) return false;
    std::uint32_t t = targetTick;
    if (coopTick_ - t >= LAG_HISTORY_SIZE) {
        t = coopTick_ - static_cast<std::uint32_t>(LAG_HISTORY_SIZE - 1);
        targetTickFrac = 0;
    }
    const EnemyHistoryEntry& e = enemyHistory_[t % LAG_HISTORY_SIZE];
    if (e.tick != t) return false;

    const float frac = static_cast<float>(targetTickFrac) / 255.0f;
    const EnemyHistoryEntry* eNext = nullptr;
    if (frac > 0.001f && t + 1 < coopTick_) {
        const EnemyHistoryEntry& cand = enemyHistory_[(t + 1) % LAG_HISTORY_SIZE];
        if (cand.tick == t + 1) eNext = &cand;
    }

    backup.resize(s_.soldiers.size());
    if (shieldBackup) shieldBackup->resize(s_.soldiers.size());
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        backup[i] = s_.soldiers[i].figure;
        if (shieldBackup) (*shieldBackup)[i] = s_.soldiers[i].shieldOpen;
        if (i < e.figures.size() && e.alive[i] && s_.soldiers[i].alive) {
            if (eNext && i < eNext->figures.size() && eNext->alive[i]) {
                s_.soldiers[i].figure = lerp(e.figures[i], eNext->figures[i], frac);
                if (i < e.shieldOpen.size() && i < eNext->shieldOpen.size()) {
                    s_.soldiers[i].shieldOpen = lerp(e.shieldOpen[i], eNext->shieldOpen[i], frac);
                }
            } else {
                s_.soldiers[i].figure = e.figures[i];
                if (i < e.shieldOpen.size()) {
                    s_.soldiers[i].shieldOpen = e.shieldOpen[i];
                }
            }
        }
    }
    lagTeammatesActive_ = true;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const std::size_t pi = static_cast<std::size_t>(p);
        lagTeammateTargetable_[pi] = e.playerTargetable[pi];
        if (e.playerTargetable[pi]) {
            if (eNext && eNext->playerTargetable[pi]) {
                lagTeammateFigures_[pi] = lerp(e.playerFigures[pi], eNext->playerFigures[pi], frac);
            } else {
                lagTeammateFigures_[pi] = e.playerFigures[pi];
            }
        }
    }
    return true;
}

void Game::restoreEnemies(const std::vector<Figure>& backup,
                          const std::vector<float>* shieldBackup) {
    const std::size_t n = std::min(backup.size(), s_.soldiers.size());
    for (std::size_t i = 0; i < n; ++i) {
        s_.soldiers[i].figure = backup[i];
        if (shieldBackup && i < shieldBackup->size()) {
            s_.soldiers[i].shieldOpen = (*shieldBackup)[i];
        }
    }
    lagTeammatesActive_ = false;
}

void Game::updateCoopStatus(const std::array<Input, MAX_COOP_PLAYERS>& inputs) {
    std::array<bool, MAX_COOP_PLAYERS> beingRevived{};

    // Check reviving: a standing player holds [E] within range of a downed teammate.
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        PlayerSlot& helper = slots_[static_cast<std::size_t>(p)];
        helper.player.revivingRatio = 0.0f;
        helper.player.revivingTarget = -1;
        helper.player.canRevive = false;
        if (!isPlayerTargetable(p)) continue;

        int nearest = -1;
        float bestDist = COOP_REVIVE_RANGE;
        for (int q = 0; q < MAX_COOP_PLAYERS; ++q) {
            if (q == p) continue;
            const PlayerSlot& victim = slots_[static_cast<std::size_t>(q)];
            if (!victim.occupied || !victim.player.downed || victim.player.bledOut) continue;
            const float d = length(victim.player.pos - helper.player.pos);
            if (d <= bestDist) {
                bestDist = d;
                nearest = q;
            }
        }
        if (nearest < 0) continue;
        helper.player.canRevive = true;

        const bool holdingE = (inputs[static_cast<std::size_t>(p)].buttons & BTN_PLATE) != 0;
        const bool canActNow = !helper.player.mantling && helper.internal.knifeTime < 0.0f && helper.player.grenadeInHand == 0;
        if (!holdingE || !canActNow) continue;

        PlayerSlot& victim = slots_[static_cast<std::size_t>(nearest)];
        beingRevived[static_cast<std::size_t>(nearest)] = true;
        helper.player.plateRatio = 0.0f; // Revive takes priority over armor plate
        helper.internal.ePlateLock = true;
        const float reviveDuration =
            std::max(COOP_REVIVE_DURATION * helper.perk.reviveFactor * fieldNewReviveDurationFactor(p, nearest), 0.05f);
        victim.player.reviveProgress =
            std::min(victim.player.reviveProgress + DT / reviveDuration, 1.0f);
        helper.player.revivingRatio = victim.player.reviveProgress;
        helper.player.revivingTarget = nearest;

        if (victim.player.reviveProgress >= 1.0f) {
            const bool wasFriendlyFire = victim.downedByFriendlyFire;
            victim.downedByFriendlyFire = false;
            victim.player.downed = false;
            victim.player.bledOut = false;
            victim.player.dead = false;
            const bool oneShotFiesta = map_.waves && s_.waves.phase == WavePhase::Combat &&
                                       hasChaosMutator(s_.overdrive, ChaosMutator::OneShotFiesta);
            victim.player.health = oneShotFiesta ? victim.player.healthMax
                                                 : std::max(victim.player.healthMax * 0.5f, 50.0f);
            victim.player.bleedoutRemaining = 0.0f;
            victim.player.reviveProgress = 0.0f;
            victim.internal.withoutHit = 0.0f;
            // Co-op revive protection: helper and revived player receive brief damage protection.
            const float protDuration = values_->coop.reviveShieldDuration;
            victim.player.reviveShieldRemaining = std::max(victim.player.reviveShieldRemaining, protDuration);
            helper.player.reviveShieldRemaining = std::max(helper.player.reviveShieldRemaining, protDuration);
            ++helper.revives;
            // Anti-farming: being downed by Friendly Fire grants no XP, medal, or field bonus on revive.
            if (!wasFriendlyFire) {
                int mxp = values_->medals.xpFor(Medal::GuardianAngel);
                if (s_.waves.hardcore && values_->hardcore.xpBonus > 0.0f && mxp > 0) {
                    mxp = static_cast<int>(std::lround(static_cast<float>(mxp) * (1.0f + values_->hardcore.xpBonus)));
                }
                helper.hud.xpTotal += mxp;
                ++helper.hud.medals[static_cast<std::size_t>(Medal::GuardianAngel)];
                if (mxp > 0) helper.hud.xp.push_back({XpKind::Medal, mxp, 0.0f});
                AwardPopup ma;
                ma.medal = Medal::GuardianAngel;
                ma.xp = mxp;
                helper.hud.awards.push_back(ma);
                if (helper.hud.awards.size() > 24) {
                    helper.hud.awards.erase(helper.hud.awards.begin());
                }
                ProgressEvent mpe;
                mpe.kind = ProgressEvent::Kind::Medal;
                mpe.medal = Medal::GuardianAngel;
                mpe.xp = mxp;
                mpe.player = static_cast<std::int8_t>(p);
                mpe.hardcore = s_.waves.hardcore;
                progress_.push_back(mpe);
                emit(EventKind::Medal, helper.player.pos, 1.0f, 0.07f);
                events_.back().value = static_cast<int>(Medal::GuardianAngel);
                events_.back().player = static_cast<std::int8_t>(p);
            }
            helper.player.revivingRatio = 0.0f;
            helper.player.revivingTarget = -1;
            // Anti-farming: being downed by Friendly Fire grants no XP or field bonus on revive.
            if (!wasFriendlyFire && values_->field.reviveBonus > 0.0f && helper.player.fieldCharge < 1.0f) {
                const auto fType = static_cast<FieldUpgradeKind>(
                    std::clamp(static_cast<int>(helper.player.fieldKind), 0, FIELD_COUNT - 1));
                const float cd = fieldUpgradeCooldownSec(values_->field, fType);
                helper.player.fieldCharge =
                    std::clamp(helper.player.fieldCharge + values_->field.reviveBonus / cd, 0.0f, 1.0f);
            }
            // Player profile (30.11.2026): revive counts permanently for the helper (not after
            // Friendly-Fire down, otherwise farmable). Without XP - medic reward below gives XP.
            if (!wasFriendlyFire) {
                ProgressEvent rpe;
                rpe.kind = ProgressEvent::Kind::Revive;
                rpe.player = static_cast<std::int8_t>(p);
                rpe.hardcore = s_.waves.hardcore;
                progress_.push_back(rpe);
            }
            // Medic reward for helper (not after Friendly-Fire down).
            if (!wasFriendlyFire && values_->coop.medicXp > 0) {
                helper.hud.xpTotal += values_->coop.medicXp;
                helper.hud.xp.push_back({XpKind::Medic, values_->coop.medicXp, 0.0f});
                ProgressEvent mpe;
                mpe.kind = ProgressEvent::Kind::TeamBonus;
                mpe.xp = values_->coop.medicXp;
                mpe.player = static_cast<std::int8_t>(p);
                progress_.push_back(mpe);
            }
            activePlayer_ = nearest;
            emit(EventKind::PlayerRevived, victim.player.pos);
            events_.back().value = p; // who helped
            // Cleanly end Last-Stand pistol and restore original weapon.
            loadPlayerContext(nearest);
            endDownedPistol();
            savePlayerContext(nearest);
            if (map_.waves && !pvpActive_) {
                const int mnTier = std::clamp<int>(
                    helper.player.overdrive.upgradeTiers[static_cast<std::size_t>(RunUpgrade::MedicNova)], 0,
                    RUN_UPGRADE_MAX_TIER);
                if (mnTier > 0) {
                    triggerMedicNova(p, nearest, victim.player.pos, mnTier);
                }
            }
        }
    }

    // Bleedout timer for all downed players.
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (sl.ffWarnCooldown > 0.0f) sl.ffWarnCooldown = std::max(sl.ffWarnCooldown - DT, 0.0f);
        if (!sl.occupied || !sl.player.downed) {
            sl.downedByFriendlyFire = false;
            continue;
        }
        if (!beingRevived[static_cast<std::size_t>(p)]) {
            sl.player.reviveProgress = 0.0f;
            sl.player.bleedoutRemaining -= DT;
            if (sl.player.bleedoutRemaining <= 0.0f) {
                sl.player.bleedoutRemaining = 0.0f;
                sl.player.downed = false;
                sl.downedByFriendlyFire = false;
                sl.player.bledOut = true;
                sl.player.dead = true;
                loadPlayerContext(p);
                endDownedPistol();
                penalizeBleedoutUpgradeLoss(p);
                penalizeBleedoutCrownLoss(p);
                penalizeBleedoutCashLoss(p);
                pushPlayerDownedFeed(p, true, {DownedCause::BledOut, EnemyType::Soldier, -1, false});
                savePlayerContext(p);
                refreshOverdriveTeammateVisuals();
                activePlayer_ = p;
                emit(EventKind::PlayerBledOut, sl.player.pos);
            }
        }
    }
}

int Game::chooseEnemyTargetCoop(std::size_t index) const {
    if (const int mag = activeAggroMagnetSlot(); mag >= 0) {
        return mag;
    }
    const SoldierState& g = s_.soldiers[index];
    const SoldierInternal& intern = soldiers_[index];
    // If previous target is still targetable and close/visible, slightly prefer it (prevents jitter).
    int best = -1;
    float bestScore = 1.0e9f;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (!isPlayerTargetable(p)) continue;
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        float d = length(sl.player.pos - g.figure.pos);
        if (p == intern.targetPlayer) d *= 0.85f; // hysteresis against target flicker
        if (d < bestScore) {
            bestScore = d;
            best = p;
        }
    }
    return best;
}

void Game::moveEnemiesCoop() {
    const PerceptionValues& pv = values_->perception;
    clearEnemies();
    hearSounds();
    enemyGrenadeTimer_ += DT;

    bool anyoneSees = false;
    const std::size_t count = s_.soldiers.size();
    for (std::size_t i = 0; i < count; ++i) {
        SoldierState& g = s_.soldiers[i];
        SoldierInternal& intern = soldiers_[i];
        if (intern.free) continue;
        g.hitFlash = std::max(g.hitFlash - DT / 0.12f, 0.0f);
        if (!g.alive) continue;
        Figure& f = g.figure;
        tickEnemyStatus(i);
        for (float& lt : intern.lastThreatened) lt = std::min(lt + DT, 999.0f);

        // Incendiary ammo: credit the original shooter (intern.burnPlayer / intern.burnSource).
        if (intern.burnRem > 0.0f) {
            const float dmg = intern.burnDamage * std::min(DT, intern.burnRem);
            intern.burnRem = std::max(intern.burnRem - DT, 0.0f);
            g.burning = intern.burnRem;
            int shooter = intern.burnPlayer;
            if (shooter < 0 || shooter >= MAX_COOP_PLAYERS || !slots_[static_cast<std::size_t>(shooter)].occupied) {
                shooter = intern.targetPlayer;
            }
            if (shooter < 0 || shooter >= MAX_COOP_PLAYERS || !slots_[static_cast<std::size_t>(shooter)].occupied) {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (slots_[static_cast<std::size_t>(p)].occupied) {
                        shooter = p;
                        break;
                    }
                }
            }
            if (shooter >= 0) {
                loadPlayerContext(shooter);
                const SourceScope src(source_, intern.burnSource);
                damageSoldier(i, dmg, static_cast<int>(BodyPartKind::Chest), f.pos + Vec3{0.0f, 1.2f, 0.0f}, Vec3{},
                              HitKind::Burn);
                savePlayerContext(shooter);
            }
            if (!g.alive) continue;
        }

        // Check flashlight of all living players.
        bool lit = false;
        const Vec3 head = enemyEye(i);
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!isPlayerTargetable(p)) continue;
            const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.weapon.flashlight || sl.player.empRemaining > 0.0f) continue;
            const Vec3 pEye = sl.player.pos + Vec3{0.0f, sl.player.eyeHeight, 0.0f};
            const Vec3 look = lookDirection(sl.player.yaw + sl.player.recoilYaw,
                                            sl.player.pitch + sl.player.recoilPitch);
            if (checkEnemyFlashlightFrom(pEye, look, head)) {
                lit = true;
                break;
            }
        }
        updateEnemyFlashlight(i, lit);

        // Determine target player: first check if any player is visible (nearest visible wins).
        // Refactoring Phase 5: For sight checks, the lightweight view context (player + weapon) suffices
        // instead of the full loadout. Only the last targetable player is fully loaded so post-loop state matches.
        int seenPlayer = -1;
        float seenDist = 1.0e9f;
        int lastTargetable = -1;
        for (int p = MAX_COOP_PLAYERS - 1; p >= 0; --p) {
            if (isPlayerTargetable(p)) {
                lastTargetable = p;
                break;
            }
        }
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!isPlayerTargetable(p)) continue;
            if (p == lastTargetable) {
                loadPlayerContext(p);
            } else {
                loadPlayerView(p);
            }
            float d = 0.0f;
            if (enemySeesPlayer(i, &d) && d < seenDist) {
                seenDist = d;
                seenPlayer = p;
            }
        }
        const int prevTarget = intern.targetPlayer;
        const int magTarget = activeAggroMagnetSlot();
        const bool isCoopVex =
            s_.soldiers[i].type == EnemyType::CommanderVex && s_.vex.active &&
            s_.vex.soldierIndex == static_cast<int>(i) && vexCoopOffenseFactor() > 0.0f;
        if (magTarget >= 0) {
            intern.targetPlayer = magTarget;
            intern.lastPos = slots_[static_cast<std::size_t>(magTarget)].player.pos;
        } else if (isCoopVex) {
            if (!isPlayerTargetable(intern.targetPlayer)) {
                const int neu = chooseVexTargetPlayer(i);
                if (neu >= 0) {
                    intern.targetPlayer = neu;
                    intern.lastPos = slots_[static_cast<std::size_t>(neu)].player.pos;
                }
            }
        } else if (seenPlayer >= 0) {
            intern.targetPlayer = seenPlayer;
        } else if (!isPlayerTargetable(intern.targetPlayer)) {
            const int neu = chooseEnemyTargetCoop(i);
            if (neu >= 0) intern.targetPlayer = neu;
        }
        if (intern.targetPlayer != prevTarget) {
            intern.cornerHoldRem = 0.0f;
            intern.sinceDirectSight = 999.0f;
            if (s_.soldiers[i].type == EnemyType::Sniper) intern.aimTimer = 0.0f;
        }

        const int target = intern.targetPlayer;
        if (!isPlayerTargetable(target)) {
            f.aim = approach(f.aim, 0.0f, 3.0f * DT);
            f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
            continue;
        }

        loadPlayerContext(target);
        bool seesTarget = (seenPlayer == target);
        float distance = seesTarget ? seenDist : length(eye() - enemyEye(i));
        if (isCoopVex && !seesTarget) {
            float d = 0.0f;
            if (enemySeesPlayer(i, &d)) {
                seesTarget = true;
                distance = d;
            }
        }
        if (stepEnemySightAndCombat(i, seesTarget, distance, target)) anyoneSees = true;
        savePlayerContext(target);
    }

    // Long without contact: enemies learn the position of their respective target player.
    withoutContact_ = anyoneSees || allCoopPlayersDefeated() ? 0.0f : withoutContact_ + DT;
    if (withoutContact_ > pv.contactDelay) {
        withoutContact_ = 0.0f;
        for (std::size_t i = 0; i < count; ++i) {
            if (!s_.soldiers[i].alive || soldiers_[i].free) continue;
            SoldierInternal& intern = soldiers_[i];
            if (intern.targetSentryId != 0) continue;
            const int target = chooseEnemyTargetCoop(i);
            if (target < 0) continue;
            intern.targetPlayer = target;
            const Vec3 targetPos = slots_[static_cast<std::size_t>(target)].player.pos;
            intern.lastPos = targetPos;
            if (intern.ai != Ai::Combat) {
                intern.ai = Ai::Investigate;
                intern.investigateRem = values_->behavior.searchAfterContact;
            }
            moveToContact(i, targetPos, true);
        }
    }

    // All standing players are obstacles for enemy pathfinding.
    const bool vexNavActive = navVex_.ready();
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        const bool targetable = isPlayerTargetable(p);
        nav_.setObstacleAtSlot(p, sl.player.pos, sl.player.moving, targetable);
        if (vexNavActive) navVex_.setObstacleAtSlot(p, sl.player.pos, sl.player.moving, targetable);
    }
    nav_.step(DT);
    if (vexNavActive) navVex_.step(DT);
    for (std::size_t i = 0; i < count; ++i) {
        if (s_.soldiers[i].alive && !soldiers_[i].free && soldiers_[i].agent >= 0) moveEnemyFigure(i);
    }
    activePlayer_ = -1;
    updateVexWorld();
}

void Game::stepCoop(const std::array<Input, MAX_COOP_PLAYERS>& inputs,
                    const std::array<bool, MAX_COOP_PLAYERS>& active,
                    const std::array<std::uint32_t, MAX_COOP_PLAYERS>& lagTick,
                    const std::array<std::uint8_t, MAX_COOP_PLAYERS>& lagFrac) {
    if (!coopActive_) return;
    ++coopTick_;
    ++simTick_;
    events_.clear();
    progress_.clear();
    sounds_.clear();

    if (map_.waves && !pvpActive_ && s_.waves.phase == WavePhase::End) {
        return;
    }

    for (Tracer& tracer : s_.tracers) tracer.age += DT;
    std::erase_if(s_.tracers, [](const Tracer& tracer) { return tracer.age > 0.07f; });
    for (Explosion& explosion : s_.explosions) explosion.age += DT;
    std::erase_if(s_.explosions, [](const Explosion& explosion) { return explosion.age > 0.6f; });

    // 1. Update revive & bleedout timers before players operate their equipment
    // (so [E] while reviving does not start an armor plate).
    updateCoopStatus(inputs);

    // 2. Each occupied player simulates their step.
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        Input in = active[static_cast<std::size_t>(p)] ? inputs[static_cast<std::size_t>(p)] : Input{};
        if (!active[static_cast<std::size_t>(p)]) {
            in.yaw = sl.player.yaw;
            in.pitch = sl.player.pitch;
        }
        if (pvpActive_ && (s_.pvp.phase == PvpPhase::Freeze || s_.pvp.phase == PvpPhase::RoundEnd ||
                           s_.pvp.phase == PvpPhase::MatchEnd)) {
            constexpr std::uint32_t BLOCKED = BTN_FORWARD | BTN_BACK | BTN_LEFT | BTN_RIGHT | BTN_JUMP | BTN_SPRINT |
                                              BTN_CROUCH | BTN_FIRE | BTN_AIM | BTN_RELOAD | BTN_KNIFE | BTN_GRENADE |
                                              BTN_TACTICAL | BTN_DETONATE_C4 | BTN_FIELD_UPGRADE | BTN_STREAK_1 |
                                              BTN_STREAK_2 | BTN_STREAK_3 | BTN_PLATE | BTN_UNDERBARREL | BTN_FIRE_MODE;
            in.buttons &= ~BLOCKED;
        }
        // If the player is currently reviving someone, block BTN_PLATE for armor plates.
        Input inEquip = in;
        if (sl.player.revivingTarget >= 0 || sl.player.canRevive || (pvpActive_ && !values_->pvp.armorEnabled)) {
            inEquip.buttons &= ~BTN_PLATE;
        }
        loadPlayerContext(p);
        if ((in.buttons & BTN_PLATE) == 0) {
            p_.ePlateLock = false;
        }
        // Track C: synchronize downed pistol (activate on transition to downed, otherwise cleanly end).
        if (s_.player.downed && !s_.player.bledOut && !s_.player.dead) {
            activateDownedPistol();
        } else if (p_.weaponBeforeDown >= 100) {
            endDownedPistol();
        }

        const bool isDowned = s_.player.downed && !s_.player.bledOut && !s_.player.dead;
        if (isDowned) {
            // Downed: slow crawl (WASD, paused while being revived), look around, aim, fire pistol,
            // reload & ping allowed; sprint, jump, crouch/slide, plates, grenades, weapon switch & killstreaks blocked.
            Input inMove = in;
            if (s_.player.reviveProgress > 0.0f) {
                inMove.buttons &= ~(BTN_FORWARD | BTN_BACK | BTN_LEFT | BTN_RIGHT | BTN_JUMP | BTN_SPRINT |
                                    BTN_CROUCH);
            } else {
                inMove.buttons &= ~(BTN_JUMP | BTN_SPRINT | BTN_CROUCH);
            }
            movePlayer(inMove);
            handleWaveRisk(in, p);
            if (!map_.fortress) handleOverdriveInput(in, p);
            if (map_.fortress) handleFortressInput(in, p);
            s_.player.canInteract = false;
            s_.player.interactKind = 0;
            s_.player.throwRatio = std::max(s_.player.throwRatio - DT / 0.35f, 0.0f);
            handlePing(in);
            if (!map_.fortress) updateOverdrivePlayerTick();
            updatePlayerBuffs();

            std::vector<Figure> backup;
            std::vector<float> shieldBackup;
            const bool hasLag = lagTick[static_cast<std::size_t>(p)] != 0 &&
                                applyLagCompensation(lagTick[static_cast<std::size_t>(p)], backup,
                                                     lagFrac[static_cast<std::size_t>(p)], &shieldBackup);
            if (isDownedActionable()) {
                Input inWep = in;
                inWep.buttons &= (BTN_FIRE | BTN_AIM | BTN_RELOAD | BTN_FIRE_MODE);
                const float savedHp = s_.player.health;
                const float savedBleed = s_.player.bleedoutRemaining;
                const bool oldInvuln = invulnerable_;
                s_.player.downed = false;
                invulnerable_ = true;
                {
                    const BoolScope downedFireGuard(downedFiring_, true);
                    handleWeapon(inWep);
                }
                invulnerable_ = oldInvuln;
                s_.player.downed = true;
                s_.player.dead = false;
                s_.player.bledOut = false;
                s_.player.health = savedHp;
                s_.player.bleedoutRemaining = savedBleed;
            } else {
                Input inEmpty{};
                inEmpty.yaw = in.yaw;
                inEmpty.pitch = in.pitch;
                handleWeapon(inEmpty);
            }
            if (hasLag) restoreEnemies(backup, &shieldBackup);
            if (p_.rouletteSwapPending) {
                p_.rouletteSwapPending = false;
                if (hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette) && !s_.player.dead &&
                    !s_.player.downed && !s_.player.bledOut && !s_.player.ksJuggernaut.suitActive) {
                    applyWeaponRouletteSwap(false);
                }
            }

            updateView(inMove);
            updateHud();
        } else {
            movePlayer(in);
            handleWaveRisk(in, p);
            if (!map_.fortress) handleOverdriveInput(in, p);
            if (map_.fortress) handleFortressInput(in, p);
            updateInteractHint();
            Input inEvents = in;
            if (sl.player.revivingTarget >= 0 || sl.player.canRevive) {
                inEquip.buttons &= ~BTN_PLATE;
                inEvents.buttons &= ~BTN_PLATE;
                if ((in.buttons & BTN_PLATE) != 0) p_.ePlateLock = true;
            } else if (s_.player.interactKind == 3) {
                inEquip.buttons &= ~BTN_PLATE;
                if ((in.buttons & BTN_PLATE) != 0) p_.ePlateLock = true;
            } else if (tryInteractE(inEquip)) {
                inEquip.buttons &= ~BTN_PLATE;
                inEvents.buttons &= ~BTN_PLATE;
                p_.ePlateLock = true;
            } else if (s_.player.interactKind == 4 && newlyPressed(in.buttons, p_.prevButtons, BTN_PLATE)) {
                inEquip.buttons &= ~BTN_PLATE;
                p_.ePlateLock = true;
            }
            if (p_.ePlateLock) {
                inEquip.buttons &= ~BTN_PLATE;
            }
            handleEquipment(inEquip);
            if (!pvpActive_ || values_->pvp.fieldEnabled) {
                handleFieldEquipment(in);
                fieldNewPlayerTick(); // Skeleton 29.11.2026, group "field"
            }
            handleStim(in);
            if (!pvpActive_ || values_->pvp.killstreaksEnabled) {
                handleKillstreaks(inEvents);
            }
            handlePing(in);
            if (!map_.fortress) updateOverdrivePlayerTick();
            updatePlayerBuffs();
            if (!map_.fortress && (!pvpActive_ || values_->pvp.killstreaksEnabled)) {
                ksJuggernautPlayerTick(); // Skeleton 29.11.2026, group "juggernaut"
            }

            // Lag compensation when shooting: use historical enemy positions & shield states.
            std::vector<Figure> backup;
            std::vector<float> shieldBackup;
            const bool hasLag = lagTick[static_cast<std::size_t>(p)] != 0 &&
                                applyLagCompensation(lagTick[static_cast<std::size_t>(p)], backup,
                                                     lagFrac[static_cast<std::size_t>(p)], &shieldBackup);
            // Skeleton 29.11.2026 (group "juggernaut"): in the suit, the minigun leads (with same lag compensation).
            if ((map_.fortress || !ksJuggernautWeapon(in)) && (map_.fortress || !handleOverdriveTempWeapon(in))) {
                switchWeapon(in);
                handleWeapon(in);
                if (p_.rouletteSwapPending) {
                    p_.rouletteSwapPending = false;
                    if (hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette) && !s_.player.dead &&
                        !s_.player.downed && !s_.player.bledOut && !s_.player.ksJuggernaut.suitActive &&
                        s_.player.overdrive.tempWeapon == OverdriveTempWeapon::None) {
                        applyWeaponRouletteSwap(false);
                    }
                }
            }
            if (hasLag) restoreEnemies(backup, &shieldBackup);
            if (p_.rouletteSwapPending) {
                p_.rouletteSwapPending = false;
                if (hasChaosMutator(s_.overdrive, ChaosMutator::WeaponRoulette) && !s_.player.dead &&
                    !s_.player.downed && !s_.player.bledOut && !s_.player.ksJuggernaut.suitActive &&
                    s_.player.overdrive.tempWeapon == OverdriveTempWeapon::None) {
                    applyWeaponRouletteSwap(false);
                }
            }

            handleInspect(in);
            updateView(in);
            updateHud();
        }

        const float speed = length(horizontal(s_.player.moving));
        if (s_.player.onGround && !s_.player.sliding && !s_.player.mantling && !s_.player.dead) {
            if (s_.player.downed) {
                if (speed > 0.05f) {
                    sl.stepPhase += speed * DT * (1.2f * PI / STEP_CYCLE);
                }
            } else {
                sl.stepPhase += speed * DT * (2.0f * PI / STEP_CYCLE);
            }
        }

        p_.prevButtons = in.buttons;
        p_.prevYaw = s_.player.yaw;
        p_.prevPitch = s_.player.pitch;
        savePlayerContext(p);
    }

    // 3. Shared world objects, waves, and enemies.
    activePlayer_ = -1;
    moveGrenades();
    moveFireZones();
    moveSmoke();
    moveWorldObjects();
    movePings();
    if (pvpActive_) {
        updatePvpTick();
    } else if (map_.waves) {
        moveBarrels();
        moveLoot();
        moveHelmets();
        // Skeleton 29.11.2026: world ticks for new field equipment & killstreaks (activePlayer_ = -1).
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
            moveEnemiesCoop();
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
    }

    // Track C: apply transitions after enemy/explosion/wave logic in the same tick to the downed pistol.
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        if (sl.player.downed && !sl.player.bledOut && !sl.player.dead && sl.internal.weaponBeforeDown < 100) {
            loadPlayerContext(p);
            activateDownedPistol();
            savePlayerContext(p);
        } else if (!sl.player.downed && sl.internal.weaponBeforeDown >= 100) {
            loadPlayerContext(p);
            endDownedPistol();
            savePlayerContext(p);
        }
    }

    // Hardcore mode (v9+): mark all unmarked progress events this tick
    // (Wave, SubObjective, MiniObjective, TeamBonus) in co-op and credit Hardcore XP bonus (+200%).
    if (s_.waves.hardcore) {
        const float hcBonus = std::max(values_->hardcore.xpBonus, 0.0f);
        for (ProgressEvent& pe : progress_) {
            if (!pe.hardcore) {
                pe.hardcore = true;
                if (pe.xp > 0 && hcBonus > 0.0f) {
                    const int extra = static_cast<int>(std::lround(static_cast<float>(pe.xp) * hcBonus));
                    if (extra > 0) {
                        pe.xp += extra;
                        if (pe.player < 0) {
                            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                                PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
                                if (!sl.occupied) continue;
                                sl.hud.xpTotal += extra;
                                sl.hud.xp.push_back({XpKind::HardcoreBonus, extra, 0.0f});
                            }
                        } else if (pe.player < MAX_COOP_PLAYERS &&
                                   slots_[static_cast<std::size_t>(pe.player)].occupied) {
                            PlayerSlot& sl = slots_[static_cast<std::size_t>(pe.player)];
                            sl.hud.xpTotal += extra;
                            sl.hud.xp.push_back({XpKind::HardcoreBonus, extra, 0.0f});
                        }
                    }
                }
            }
        }
    }

    if (!noCorpsePhysics_) {
        physics_.step(DT);
        for (std::size_t i = 0; i < soldiers_.size(); ++i) {
            if (soldiers_[i].corpse == 0) continue;
            physics_.readRagdoll(soldiers_[i].corpse, s_.soldiers[i].parts);
            s_.soldiers[i].corpseAge += DT;
        }
        updateCorpses();
    }
    for (SoldierState& soldier : s_.soldiers) soldier.reactAge = std::min(soldier.reactAge + DT, 100.0f);
    saveEnemyHistory();

    // Leave first occupied player as default view.
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (slots_[static_cast<std::size_t>(p)].occupied) {
            loadPlayerContext(p);
            break;
        }
    }
}

const PlayerState& Game::playerForSlot(int slot) const {
    if (!coopActive_ || slot < 0 || slot >= MAX_COOP_PLAYERS) return s_.player;
    const PlayerSlot& own = slots_[static_cast<std::size_t>(slot)];
    return own.occupied ? own.player : s_.player;
}

Game::PlayerSnapshotData Game::playerSnapshotData(int slot) const {
    if (coopActive_ && slot >= 0 && slot < MAX_COOP_PLAYERS) {
        const PlayerSlot& own = slots_[static_cast<std::size_t>(slot)];
        if (own.occupied) {
            return {&own.player,
                    &own.weaponState,
                    &own.stowedWeapon,
                    &own.weaponSlots,
                    own.weaponCount,
                    own.activeWeapon,
                    &own.hud,
                    own.revives,
                    own.shots,
                    own.hits};
        }
    }
    return {&s_.player,
            &s_.weapon,
            &s_.stowedWeapon,
            &s_.weaponSlots,
            s_.weaponCount,
            s_.activeWeapon,
            &s_.hud,
            s_.hud.revives,
            s_.waves.shots,
            s_.waves.hits};
}

void Game::buildTeammateList(int withoutSlot, std::vector<TeammateState>& out) const {
    out.clear();
    if (!coopActive_ || withoutSlot < 0 || withoutSlot >= MAX_COOP_PLAYERS) return;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (p == withoutSlot) continue;
        const PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        TeammateState m;
        m.slot = p;
        m.name = sl.name;
        m.pos = sl.player.pos;
        m.vel = sl.player.moving;
        m.yaw = sl.player.yaw;
        m.pitch = sl.player.pitch;
        m.crouchRatio = sl.player.crouchRatio;
        m.sprintRatio = sl.player.sprintRatio;
        m.adsRatio = sl.player.adsRatio;
        m.onGround = sl.player.onGround;
        m.sliding = sl.player.sliding;
        m.mantling = sl.player.mantling;
        m.downed = sl.player.downed;
        m.bledOut = sl.player.bledOut;
        m.dead = sl.player.dead;
        m.bleedoutRemaining = sl.player.bleedoutRemaining;
        m.reviveProgress = sl.player.reviveProgress;
        m.health = sl.player.health;
        m.healthMax = sl.player.healthMax;
        m.armor = sl.player.armor;
        m.armorMax = sl.player.armorMax;
        m.activeWeaponKind = sl.weaponState.weaponClass;
        m.reloading = sl.weaponState.reloading;
        m.reloadRatio = sl.weaponState.reloading ? std::clamp(sl.weaponState.reloadRatio, 0.0f, 1.0f) : 0.0f;
        m.muzzleFlash = sl.weaponState.muzzleFlash;
        m.akimbo = sl.weaponState.akimbo;
        m.muzzleFlashLeft = sl.weaponState.akimbo ? sl.weaponState.muzzleFlashLeft : 0.0f;
        m.laserOn = sl.weaponState.laserOn;
        m.knifeEquipped = sl.player.knifeEquipped;
        const bool isDownedBackup = sl.player.downed && sl.internal.downedBackupPistolActive && sl.activeWeapon == 1;
        const bool hasActiveLoan = sl.player.hasRentalWeapon && sl.player.rentalWeaponSeed != 0u &&
                                   static_cast<int>(sl.player.rentalWeaponSlot) == sl.activeWeapon && !isDownedBackup;
        m.hasRentalWeapon = hasActiveLoan;
        // Skeleton 29.11.2026: 2 bits per group for 3rd-person rendering
        m.fieldNewBits = fieldExtraTeammateBits(sl.player.fieldExtra);
        m.ksAirstrikeBits = ksAirstrikeTeammateBits(sl.player.ksAirstrike);
        m.ksTurretBits = ksTurretTeammateBits(sl.player.ksTurret);
        m.ksJuggernautBits = ksJuggernautTeammateBits(sl.player.ksJuggernaut);
        m.rentalWeaponSeed = hasActiveLoan ? sl.player.rentalWeaponSeed : 0u;
        m.shotNumber = sl.weaponState.shotNumber;
        m.stepPhase = sl.stepPhase;
        m.kills = sl.hud.kills;
        m.headshots = sl.hud.headshots;
        m.revives = sl.revives;
        m.damage = static_cast<int>(sl.hud.damageSum + 0.5f);
        m.sparePlates = sl.player.sparePlates;
        m.pingMs = sl.pingMs;
        m.active = true;
        m.reviveShieldRemaining = sl.player.reviveShieldRemaining;
        m.assists = sl.hud.assists;
        m.saviorKills = sl.hud.saviorKills;
        m.explosionKills = sl.hud.explosionKills;
        m.specialistKills = sl.hud.specialistKills;
        m.damageTaken = static_cast<int>(sl.hud.damageTaken + 0.5f);
        m.duelWins = sl.player.overdrive.roundDuelWins;
        m.mysteryCrates = sl.player.overdrive.roundMysteryCrates;
        m.maxCrownStacks = sl.player.overdrive.roundMaxCrownStacks;
        out.push_back(std::move(m));
    }
}

GameState Game::stateForPlayer(int slot) const {
    GameState r = s_;
    r.teammates.clear();
    if (!coopActive_ || slot < 0 || slot >= MAX_COOP_PLAYERS) return r;
    const PlayerSlot& own = slots_[static_cast<std::size_t>(slot)];
    if (own.occupied) {
        r.player = own.player;
        r.weapon = own.weaponState;
        r.stowedWeapon = own.stowedWeapon;
        r.weaponSlots = own.weaponSlots;
        r.weaponCount = own.weaponCount;
        r.activeWeapon = own.activeWeapon;
        r.view = own.view;
        r.hud = own.hud;
        r.hud.revives = own.revives; // M5d: for the co-op award "Lifesaver"
        r.waves.shots = own.shots;
        r.waves.hits = own.hits;
    }
    if (pvpActive_) r.pvp = pvpStateForPlayer(slot);
    buildTeammateList(slot, r.teammates);
    return r;
}

SpectatorState Game::spectatorStateForSlot(int targetSlot) const {
    SpectatorState spec;
    if (!coopActive_ || targetSlot < 0 || targetSlot >= MAX_COOP_PLAYERS) return spec;
    const PlayerSlot& sl = slots_[static_cast<std::size_t>(targetSlot)];
    if (!sl.occupied || sl.player.dead || sl.player.bledOut) return spec;
    spec.active = true;
    spec.slot = targetSlot;
    spec.player = sl.player;
    spec.weapon = sl.weaponState;
    spec.stowedWeapon = sl.stowedWeapon;
    spec.weaponSlots = sl.weaponSlots;
    spec.weaponCount = sl.weaponCount;
    spec.activeWeapon = sl.activeWeapon;
    spec.view = sl.view;
    return spec;
}

void Game::takeCoopPopups(int slot, std::vector<KillFeedEntry>& killFeed, std::vector<XpPopup>& xp,
                          std::vector<AwardPopup>& awards, std::vector<DamageIndicator>& damage,
                          std::vector<DamageIndicator>& detected, bool& hitMarker, bool& hitKill,
                          bool& hitHead, bool& hitArmor, float& damageFlash) {
    killFeed.clear();
    xp.clear();
    awards.clear();
    damage.clear();
    detected.clear();
    hitMarker = hitKill = hitHead = hitArmor = false;
    damageFlash = 0.0f;
    if (!coopActive_ || slot < 0 || slot >= MAX_COOP_PLAYERS) return;
    PlayerSlot& sl = slots_[static_cast<std::size_t>(slot)];
    if (!sl.occupied) return;
    HudState& h = sl.hud;
    killFeed.swap(h.killFeed);
    xp.swap(h.xp);
    awards.swap(h.awards);
    damage.swap(h.damage);
    detected.swap(h.detected);
    if (h.hitmarker > 0.5f) {
        hitMarker = true;
        hitKill = h.hitmarkerKill;
        hitHead = h.hitmarkerHead;
        hitArmor = h.hitmarkerArmor;
        h.hitmarker = 0.0f;
    }
    if (h.damageFlash > 0.05f) {
        damageFlash = h.damageFlash;
        h.damageFlash = 0.0f;
    }
}

void Game::stepClientPrediction(const Input& inputIn) {
    Input input = inputIn;
    if (s_.pvp.active && (s_.pvp.phase == PvpPhase::Freeze || s_.pvp.phase == PvpPhase::RoundEnd ||
                          s_.pvp.phase == PvpPhase::MatchEnd)) {
        constexpr std::uint32_t BLOCKED = BTN_FORWARD | BTN_BACK | BTN_LEFT | BTN_RIGHT | BTN_JUMP | BTN_SPRINT |
                                          BTN_CROUCH | BTN_FIRE | BTN_AIM | BTN_RELOAD | BTN_KNIFE | BTN_GRENADE |
                                          BTN_TACTICAL | BTN_DETONATE_C4 | BTN_FIELD_UPGRADE | BTN_STREAK_1 |
                                          BTN_STREAK_2 | BTN_STREAK_3 | BTN_PLATE | BTN_UNDERBARREL | BTN_FIRE_MODE;
        input.buttons &= ~BLOCKED;
    }
    events_.clear();
    progress_.clear();
    sounds_.clear();

    if (map_.waves && !s_.pvp.active && s_.waves.phase == WavePhase::End) {
        return;
    }

    for (Tracer& tracer : s_.tracers) tracer.age += DT;
    std::erase_if(s_.tracers, [](const Tracer& tracer) { return tracer.age > 0.07f; });
    for (Explosion& explosion : s_.explosions) explosion.age += DT;
    std::erase_if(s_.explosions, [](const Explosion& explosion) { return explosion.age > 0.6f; });

    auto withoutEnemyDamage = [&](auto&& fn) {
        std::array<bool, 96> wasAlive{};
        const std::size_t n = std::min(s_.soldiers.size(), wasAlive.size());
        for (std::size_t i = 0; i < n; ++i) {
            wasAlive[i] = s_.soldiers[i].alive;
            s_.soldiers[i].alive = false;
        }
        fn();
        for (std::size_t i = 0; i < n; ++i) {
            s_.soldiers[i].alive = wasAlive[i];
        }
    };

    // If the player is bled out / dead, they do not move themselves.
    if (!s_.player.bledOut && !s_.player.dead) {
        // Mirror equipment lock, stim timer & buff multipliers locally (prevents rubberbanding & shot desync).
        p_.equipmentCooldown = std::max(p_.equipmentCooldown - DT, 0.0f);
        if (s_.player.stimRatio > 0.0f) {
            s_.player.stimRatio = std::max(s_.player.stimRatio - DT / std::max(values_->stim.useDuration, 0.10f), 0.0f);
        }
        if (s_.player.stimRemaining > 0.0f) {
            if (s_.player.downed) {
                s_.player.stimRemaining = 0.0f;
                s_.player.stimRatio = 0.0f;
            } else {
                s_.player.stimRemaining = std::max(s_.player.stimRemaining - DT, 0.0f);
            }
        }
        updatePlayerBuffs();

        // Health comes authoritatively from the server — suppress local regeneration in movePlayer()
        // so the HUD doesn't flicker between client regen and server snapshot (56/57).
        const float serverHp = s_.player.health;
        if (s_.player.downed) {
            Input inMove = input;
            if (s_.player.reviveProgress > 0.0f) {
                inMove.buttons &= ~(BTN_FORWARD | BTN_BACK | BTN_LEFT | BTN_RIGHT | BTN_JUMP | BTN_SPRINT |
                                    BTN_CROUCH);
            } else {
                inMove.buttons &= ~(BTN_JUMP | BTN_SPRINT | BTN_CROUCH);
            }
            movePlayer(inMove);
            s_.player.health = serverHp;
            if (isDownedActionable()) {
                Input inWep = input;
                inWep.buttons &= (BTN_FIRE | BTN_AIM | BTN_RELOAD | BTN_FIRE_MODE);
                withoutEnemyDamage([&]() {
                    s_.player.downed = false;
                    {
                        const BoolScope downedFireGuard(downedFiring_, true);
                        handleWeapon(inWep);
                    }
                    s_.player.downed = true;
                });
            }
        } else {
            movePlayer(input);
            s_.player.health = serverHp;
            if (!map_.fortress && s_.player.mortarAiming) {
                int mortarSlot = -1;
                for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
                    if (loadout_.killstreaks[static_cast<std::size_t>(slot)] == KillstreakKind::MortarStrike &&
                        (s_.player.streakReadyMask & static_cast<std::uint8_t>(1u << slot)) != 0) {
                        mortarSlot = slot;
                        break;
                    }
                }
                const bool busy = s_.player.mantling || s_.player.knifeRatio > 0.0f ||
                                  s_.player.grenadeInHand != 0 || s_.player.plateRatio > 0.0f ||
                                  s_.player.stimRatio > 0.0f || s_.player.revivingRatio > 0.0f;
                if (mortarSlot < 0 || busy) {
                    s_.player.mortarAiming = false;
                    s_.player.mortarTargetValid = false;
                    s_.player.mortarRoofBlocked = false;
                } else {
                    updateMortarTarget();
                    static constexpr std::array<InputButton, KILLSTREAK_SLOTS> STREAK_BTNS = {
                        BTN_STREAK_1,
                        BTN_STREAK_2,
                        BTN_STREAK_3,
                    };
                    const bool cancel =
                        newlyPressed(input.buttons, p_.prevButtons, STREAK_BTNS[static_cast<std::size_t>(mortarSlot)]) ||
                        newlyPressed(input.buttons, p_.prevButtons, BTN_WEAPON_1) ||
                        newlyPressed(input.buttons, p_.prevButtons, BTN_WEAPON_2) ||
                        newlyPressed(input.buttons, p_.prevButtons, BTN_WEAPON_3) ||
                        newlyPressed(input.buttons, p_.prevButtons, BTN_WEAPON_SWAP) ||
                        newlyPressed(input.buttons, p_.prevButtons, BTN_EQUIP_KNIFE);
                    const bool confirm =
                        newlyPressed(input.buttons, p_.prevButtons, BTN_FIRE) && s_.player.mortarTargetValid;
                    if (cancel || confirm) {
                        s_.player.mortarAiming = false;
                        s_.player.mortarTargetValid = false;
                        s_.player.mortarRoofBlocked = false;
                        s_.player.adsRatio = 0.0f;
                        p_.equipmentCooldown = std::max(p_.equipmentCooldown, confirm ? 0.25f : 0.18f);
                    }
                }
            } else if (!map_.fortress) {
                const bool free = !s_.player.mantling && s_.player.knifeRatio <= 0.0f &&
                                  s_.player.grenadeInHand == 0 && s_.player.plateRatio <= 0.0f &&
                                  s_.player.stimRatio <= 0.0f && s_.player.revivingRatio <= 0.0f;
                static constexpr std::array<InputButton, KILLSTREAK_SLOTS> STREAK_BTNS = {
                    BTN_STREAK_1,
                    BTN_STREAK_2,
                    BTN_STREAK_3,
                };
                if (free) {
                    for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
                        if (loadout_.killstreaks[static_cast<std::size_t>(slot)] == KillstreakKind::MortarStrike &&
                            (s_.player.streakReadyMask & static_cast<std::uint8_t>(1u << slot)) != 0 &&
                            newlyPressed(input.buttons, p_.prevButtons, STREAK_BTNS[static_cast<std::size_t>(slot)])) {
                            s_.player.mortarAiming = true;
                            s_.player.adsRatio = 0.0f;
                            s_.weapon.reloading = false;
                            s_.weapon.reloadRatio = 0.0f;
                            s_.weapon.akimboReloadMask = 0;
                            p_.reloadRem = 0.0f;
                            p_.switchTarget = -1;
                            s_.player.swapRatio = 0.0f;
                            updateMortarTarget();
                            break;
                        }
                    }
                }
            }
            // Mirror server equipment lock locally (prevents sneaky reloading during plate/knife/grenade/stim).
            if (s_.player.plateRatio > 0.0f || s_.player.knifeRatio > 0.0f || s_.player.grenadeInHand != 0 ||
                s_.player.throwRatio > 0.5f || s_.player.stimRatio > 0.0f || s_.player.revivingRatio > 0.0f) {
                s_.weapon.reloading = false;
                s_.weapon.reloadRatio = 0.0f;
                s_.weapon.akimboReloadMask = 0;
                p_.reloadRem = 0.0f;
                if (s_.player.knifeRatio > 0.0f || s_.player.stimRatio > 0.0f) {
                    p_.equipmentCooldown = std::max(p_.equipmentCooldown, DT);
                }
            }
            // 0-ms instant cancel on equipment input during reload (before next server snapshot).
            if (s_.weapon.reloading && !s_.player.mantling) {
                const bool startsPlate =
                    (input.buttons & BTN_PLATE) != 0 && !s_.player.ksJuggernaut.suitActive &&
                    s_.player.sparePlates > 0 && s_.player.armor < s_.player.armorMax - 0.01f &&
                    !s_.player.canRevive && !s_.player.canInteract;
                const bool startsKnife = newlyPressed(input.buttons, p_.prevButtons, BTN_KNIFE);
                const bool startsGrenade =
                    newlyPressed(input.buttons, p_.prevButtons, BTN_GRENADE) && s_.player.fragGrenades > 0;
                const bool startsTactical =
                    newlyPressed(input.buttons, p_.prevButtons, BTN_TACTICAL) && s_.player.tacticalGrenades > 0;
                const bool startsField =
                    newlyPressed(input.buttons, p_.prevButtons, BTN_FIELD_UPGRADE) && s_.player.fieldCharge >= 0.999f &&
                    static_cast<FieldUpgradeKind>(std::clamp(static_cast<int>(s_.player.fieldKind), 0, FIELD_COUNT - 1)) !=
                        FieldUpgradeKind::SpecialMagazine;
                if (startsPlate || startsKnife || startsGrenade || startsTactical || startsField) {
                    s_.weapon.reloading = false;
                    s_.weapon.reloadRatio = 0.0f;
                    s_.weapon.akimboReloadMask = 0;
                    p_.reloadRem = 0.0f;
                }
            }
            // Skeleton 29.11.2026: predict Special Mag ("field"), Napalm targeter ("airstrike"),
            // Sentry placement mode ("turret"), and Suit Minigun ("juggernaut") locally.
            fieldNewClientPrediction(input);
            if (!map_.fortress) {
                ksAirstrikeClientPrediction(input);
                ksTurretClientPrediction(input);
            }
            if ((map_.fortress || !ksJuggernautClientPrediction(input)) &&
                (map_.fortress || !handleOverdriveTempWeaponClientPrediction(input))) {
                switchWeapon(input);
                // Local weapon animation (aim, recoil, reload, fire for instant feel).
                // Enemy hits come authoritatively from the server!
                withoutEnemyDamage([&]() { handleWeapon(input); });
            }
            handleInspect(input);
        }
    }
    updateView(input);
    updateHud();
    updateClientCorpses();

    p_.prevButtons = input.buttons;
    p_.prevYaw = s_.player.yaw;
    p_.prevPitch = s_.player.pitch;
}

void Game::syncClientWeapon(int activeSlot, const WeaponState& activeWeapon,
                            const std::array<WeaponState, STATE_WEAPON_SLOTS>& slots,
                            int slotCount, std::uint8_t loanSlot, std::uint32_t loanSeed) {
    const int n = std::clamp(slotCount, 2, STATE_WEAPON_SLOTS);
    const int act = std::clamp(activeSlot, 0, n - 1);
    const int prevActiveSlot = std::clamp(s_.activeWeapon, 0, n - 1);
    const bool prevHadLoan = p_.loanWeaponActive;
    const int prevLoanSlot = p_.rentalWeaponSlot;
    const std::uint32_t prevLoanSeed = p_.loanWeaponSeed;

    p_.reloadCounterSlot[static_cast<std::size_t>(prevActiveSlot)] = p_.reloadCounter;
    s_.weaponCount = n;
    s_.activeWeapon = act;
    s_.weaponSlots = slots;
    s_.weapon = activeWeapon;

    auto buildWeaponWithPerks = [&](const Build& b, WeaponClass wc) {
        WeaponValues w = computeWeapon(*values_, b, wc);
        w.reloadTime *= perk_.reloadFactor;
        w.reloadEmpty *= perk_.reloadFactor;
        w.sprintToFire *= perk_.sprintToFireFactor;
        return w;
    };

    const bool hasLoan = (loanSlot < static_cast<std::uint8_t>(n)) && (loanSeed != 0u);
    const int lp = hasLoan ? static_cast<int>(loanSlot) : -1;
    const WeaponClass slot1Class =
        static_cast<WeaponClass>(std::clamp(slots[1].weaponClass, 0, WEAPON_COUNT - 1));
    const bool slot1IsDownedBackup =
        s_.player.downed && slot1Class == WeaponClass::Pistol &&
        ((hasLoan && lp == 1 && prevHadLoan && prevLoanSlot == 1 && p_.loanWeaponKind != WeaponClass::Pistol) ||
         (!hasLoan && !isPistol(loadout_.weaponInSlot(1))) ||
         (hasLoan && lp == 1 && !prevHadLoan && slots[1].magazine == values_->pistol.magazine &&
          slots[1].underbarrelKind == 0 && slots[1].fireMode == FIRE_MODE_SEMI));
    p_.downedBackupPistolActive = slot1IsDownedBackup;

    const bool rentalChanged =
        (prevHadLoan != hasLoan) || (hasLoan && (prevLoanSlot != lp || prevLoanSeed != loanSeed));
    if (hasLoan) {
        s_.player.hasRentalWeapon = true;
        s_.player.rentalWeaponSlot = loanSlot;
        s_.player.rentalWeaponSeed = loanSeed;
        p_.loanWeaponActive = true;
        p_.rentalWeaponSlot = lp;
        p_.loanWeaponSeed = loanSeed;
        if (!(slot1IsDownedBackup && lp == 1)) {
            const WeaponClass loanWc = static_cast<WeaponClass>(
                std::clamp(slots[static_cast<std::size_t>(lp)].weaponClass, 0, WEAPON_COUNT - 1));
            p_.loanWeaponKind = loanWc;
            p_.loanWeaponBuild = generateRentalWeaponBuild(*values_, loanWc, loanSeed);
        }
        if (rentalChanged) {
            p_.reloadCounterSlot[static_cast<std::size_t>(lp)] = 0;
        }
    } else {
        if (prevHadLoan && prevLoanSlot >= 0 && prevLoanSlot < MAX_WEAPON_SLOTS) {
            p_.reloadCounterSlot[static_cast<std::size_t>(prevLoanSlot)] = 0;
        }
        p_.loanWeaponActive = false;
        p_.rentalWeaponSlot = 0;
        p_.loanWeaponSeed = 0;
        p_.loanWeaponBuild = Build{};
        s_.player.hasRentalWeapon = false;
        s_.player.rentalWeaponSlot = 255;
        s_.player.rentalWeaponSeed = 0;
    }

    // v3.0 Overdrive: sync WeaponRoulette and temporary weapons (ForbiddenRpg, PeaShooter) on client.
    const OverdriveTempWeapon tw = s_.player.overdrive.tempWeapon;
    const bool hasTempWepSlot =
        (tw == OverdriveTempWeapon::ForbiddenRpg || tw == OverdriveTempWeapon::PeaShooter);
    if (hasTempWepSlot) {
        p_.tempWepSaved = true;
        p_.tempWepSlot = act;
    } else {
        p_.tempWepSaved = false;
        p_.tempWepSlot = 0;
    }

    const bool hasRoulette =
        !hasTempWepSlot && s_.player.overdrive.rouletteSeed != 0u &&
        static_cast<int>(s_.player.overdrive.rouletteSlot) < n;
    const int rp = hasRoulette ? std::clamp<int>(s_.player.overdrive.rouletteSlot, 0, n - 1) : -1;
    if (hasRoulette) {
        const WeaponClass rWc = static_cast<WeaponClass>(
            std::clamp(slots[static_cast<std::size_t>(rp)].weaponClass, 0, WEAPON_COUNT - 1));
        p_.rouletteActive = true;
        p_.rouletteSlot = rp;
        p_.rouletteWeaponSeed = s_.player.overdrive.rouletteSeed;
        p_.rouletteWeaponKind = rWc;
        p_.rouletteWeaponBuild = generateRentalWeaponBuild(*values_, rWc, p_.rouletteWeaponSeed);
    } else {
        p_.rouletteActive = false;
        p_.rouletteSlot = 0;
        p_.rouletteWeaponSeed = 0;
        p_.rouletteWeaponBuild = Build{};
    }

    // Rebuild every slot cleanly from its authoritative build (never mutating loadout_), so
    // duplicate weapon classes (e.g. own M4A1 in slot 0 + rental M4A1 in slot 1) or changed
    // rental/roulette/temp slots never retain stale attachment stats.
    p_.downedAkimboDisabled = false;
    p_.downedSingleBuild = Build{};
    for (int i = 0; i < n; ++i) {
        const int wcIdx = std::clamp(slots[static_cast<std::size_t>(i)].weaponClass, 0, WEAPON_COUNT - 1);
        const WeaponClass wc = static_cast<WeaponClass>(wcIdx);
        if (hasTempWepSlot && i == act) {
            weapons_[static_cast<std::size_t>(i)] = buildOverdriveTempWeaponValues(*values_, perk_, tw);
        } else if (slot1IsDownedBackup && i == 1) {
            weapons_[static_cast<std::size_t>(i)] = buildWeaponWithPerks(Build{}, WeaponClass::Pistol);
        } else if (hasRoulette && i == rp) {
            weapons_[static_cast<std::size_t>(i)] = buildWeaponWithPerks(p_.rouletteWeaponBuild, wc);
        } else if (hasLoan && i == lp) {
            weapons_[static_cast<std::size_t>(i)] = buildWeaponWithPerks(p_.loanWeaponBuild, wc);
        } else {
            weapons_[static_cast<std::size_t>(i)] = buildWeaponWithPerks(loadout_.buildOf(wc), wc);
        }
        if (s_.player.downed && i == 1 && !slot1IsDownedBackup && isPistol(wc) &&
            weapons_[static_cast<std::size_t>(i)].akimbo) {
            const Build& srcBuild = (hasRoulette && i == rp)
                                        ? p_.rouletteWeaponBuild
                                        : ((hasLoan && i == lp) ? p_.loanWeaponBuild : loadout_.buildOf(wc));
            p_.downedSingleBuild = stripAkimboFromBuild(srcBuild, *values_, wc);
            p_.downedAkimboDisabled = true;
            weapons_[static_cast<std::size_t>(i)] = buildWeaponWithPerks(p_.downedSingleBuild, wc);
            weapons_[static_cast<std::size_t>(i)].akimbo = false;
        }
    }
    applyOverclockToWeapons();
    weapon_ = weapons_[static_cast<std::size_t>(act)];
    s_.weapon.akimbo = weapon_.akimbo;
    if (!weapon_.akimbo) {
        s_.weapon.ammoLeft = 0;
        s_.weapon.muzzleFlashLeft = 0.0f;
        s_.weapon.shotNumberLeft = 0;
        s_.weapon.akimboReloadMask = 0;
    }
    p_.reloadCounter = p_.reloadCounterSlot[static_cast<std::size_t>(act)];

    updatePlayerBuffs();
    syncWeaponState();
    p_.switchTarget = -1;
    p_.switchTime = 0.0f;
    p_.switchSwapped = false;
    s_.player.swapRatio = 0.0f;
    p_.shotQueued = 0;
    p_.shotQueuedLeft = 0;
    p_.pumpTimer = -1.0f;
    s_.weapon.pumpRatio = 0.0f;
    if (activeWeapon.reloading) {
        syncClientReload(true, activeWeapon.reloadRatio, activeWeapon.ammo, activeWeapon.ammoLeft);
        if (weapon_.akimbo && activeWeapon.akimboReloadMask != 0) {
            s_.weapon.akimboReloadMask = activeWeapon.akimboReloadMask;
            syncWeaponState();
        }
    } else {
        p_.reloadRem = 0.0f;
    }
}

void Game::syncClientReload(bool serverReloading, float serverReloadFraction, int serverAmmo, int serverAmmoLeft) {
    WeaponState& ws = s_.weapon;
    const bool wasReloading = ws.reloading;
    const int prevAmmo = ws.ammo;
    const int prevAmmoLeft = ws.ammoLeft;
    ws.reloading = serverReloading;
    ws.ammo = serverAmmo;
    if (serverAmmoLeft >= 0) ws.ammoLeft = serverAmmoLeft;
    ws.reloadRatio = serverReloading ? std::clamp(serverReloadFraction, 0.0f, 1.0f) : 0.0f;
    if (serverReloading) {
        const bool single = weapon_.singleReload && !weapon_.akimbo;
        float duration = weapon_.reloadTime;
        const bool anyEmpty = weapon_.akimbo ? (ws.ammo == 0 || ws.ammoLeft == 0) : (serverAmmo == 0);
        if (ws.underbarrelActive) {
            duration = (weapon_.underbarrel == UnderbarrelKind::GrenadeLauncher ? values_->grenadeLauncher.reloadTime
                                                                               : values_->underbarrelShotgun.reloadTime) *
                       perk_.reloadFactor;
        } else if (single && p_.fieldExtra.smLoadingSpecial) {
            duration = std::max(weapon_.reloadTime * 2.0f, 0.9f);
        } else if (!single) {
            if ((p_.reloadCounter % 2) == 0) duration *= weapon_.fastReloadFactor;
            if (anyEmpty && weapon_.reloadEmpty > 0.0f) {
                duration += weapon_.reloadEmpty;
            }
        }
        p_.reloadDuration = std::max(duration, 0.02f);
        p_.reloadRem = std::max(p_.reloadDuration * (1.0f - ws.reloadRatio), DT);
        p_.reloadUnderbarrel = ws.underbarrelActive;
        p_.reloadWithChambered = !ws.underbarrelActive && !weapon_.openBolt && serverAmmo > 0;
        p_.reloadWithChamberedLeft = !ws.underbarrelActive && weapon_.akimbo && !weapon_.openBolt && ws.ammoLeft > 0;
        if (!ws.underbarrelActive && weapon_.akimbo) {
            const int rCap = weapon_.magazine + (p_.reloadWithChambered ? 1 : 0);
            const int lCap = weapon_.magazine + (p_.reloadWithChamberedLeft ? 1 : 0);
            ws.akimboReloadMask = static_cast<std::uint8_t>(
                (ws.ammo < rCap ? EVENT_RELOAD_RIGHT : 0) | (ws.ammoLeft < lCap ? EVENT_RELOAD_LEFT : 0));
        } else {
            ws.akimboReloadMask = 0;
        }
        ws.reloadTime = p_.reloadDuration * ws.reloadRatio;
        p_.shotQueued = 0;
        p_.shotQueuedLeft = 0;
        p_.pumpTimer = -1.0f;
        ws.pumpRatio = 0.0f;
        ws.chamberRatio = (!ws.underbarrelActive && !single && anyEmpty && weapon_.reloadEmpty > 0.0f)
                                 ? (weapon_.reloadEmpty / p_.reloadDuration)
                                 : 0.0f;
    } else {
        const bool anyRefilled = (serverAmmo > prevAmmo) || (weapon_.akimbo && ws.ammoLeft > prevAmmoLeft);
        if (wasReloading && !p_.reloadUnderbarrel && !(weapon_.singleReload && !weapon_.akimbo) && anyRefilled) {
            ++p_.reloadCounter;
        }
        p_.reloadRem = 0.0f;
        ws.reloadTime = 0.0f;
        ws.chamberRatio = 0.0f;
        ws.akimboReloadMask = 0;
    }
    syncWeaponState();
}

void Game::syncClientRecoil(float yaw, float pitch, bool hardReset) {
    s_.player.recoilYaw = yaw;
    s_.player.recoilPitch = pitch;
    if (hardReset) {
        s_.player.swayYaw = 0.0f;
        s_.player.swayPitch = 0.0f;
        p_.swayStrength = 0.0f;
        p_.recoilTargetYaw = yaw;
        p_.recoilTargetPitch = pitch;
        p_.recoilCarryYaw = 0.0f;
        p_.recoilCarryPitch = 0.0f;
        p_.shotInBurst = p_.shotInBurstLeft = 0;
        p_.fireIdle = p_.fireIdleLeft = p_.fireIdleRight = 1.0f;
        s_.view.weaponKick = 0.0f;
        s_.view.cameraKick = 0.0f;
        s_.view.cameraRoll = 0.0f;
    } else {
        p_.recoilTargetYaw = yaw - s_.player.swayYaw;
        p_.recoilTargetPitch = pitch - s_.player.swayPitch;
    }
}

void Game::consumeRecoilCarry(float& yaw, float& pitch) {
    yaw = p_.recoilCarryYaw;
    pitch = p_.recoilCarryPitch;
    p_.recoilCarryYaw = 0.0f;
    p_.recoilCarryPitch = 0.0f;
}

void Game::spawnClientCorpse(EnemyType type, bool helmet, Vec3 pos, float facing, float crouch, int part, Vec3 impulse,
                             bool mini) {
    Figure f;
    f.pos = pos;
    f.yaw = facing;
    f.crouch = crouch;
    f.bulk = enemyBulk(type);
    f.quadruped = isQuadrupedEnemy(type);
    f.scale = mini ? std::clamp(values_->overdrive.miniScale, 0.35f, 0.85f) : 1.0f;
    const int id = physics_.createRagdoll(computePose(f), Vec3{}, part, impulse);
    if (id <= 0) return;
    Corpse b;
    b.id = id;
    b.age = 0.0f;
    b.type = type;
    b.armored = type == EnemyType::Armored;
    b.helmet = helmet;
    physics_.readRagdoll(id, b.parts);
    s_.corpses.push_back(b);
}

void Game::updateClientCorpses() {
    physics_.step(DT);
    updateCorpses();
}

void Game::testMakeCoopFieldAndKillstreaksReady(int onlySlot) {
    if (!coopActive_) return;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        if (onlySlot >= 0 && p != onlySlot) continue;
        PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.occupied) continue;
        sl.player.streakReadyMask = 0x7u;
        sl.player.fieldCharge = 1.0f;
        if (p == activePlayer_) {
            s_.player.streakReadyMask = 0x7u;
            s_.player.fieldCharge = 1.0f;
        }
    }
}

void Game::testSetCoopTestEnemies() {
    if (!coopActive_ || !map_.waves) return;
    removeAllEnemies();
    setWavesPaused(true);
    setEnemiesStandStill(true);
    setInvulnerable(true);
    s_.waves.wave = 1;
    s_.waves.phase = WavePhase::Combat;
    s_.waves.remaining = 0.0f;
    const Vec3 base = map_.playerSpawn;
    const float y = map_.playerSpawnYaw;
    const Vec3 fwd{std::sin(y), 0.0f, std::cos(y)};
    const Vec3 right{-std::cos(y), 0.0f, std::sin(y)};
    const float towardPlayer = y + PI;
    int placed = 0;
    if (spawnEnemy(EnemyType::Soldier, base + fwd * 9.0f - right * 2.6f, towardPlayer) >= 0) ++placed;
    if (spawnEnemy(EnemyType::Juggernaut, base + fwd * 10.0f - right * 0.8f, towardPlayer) >= 0) ++placed;
    if (spawnEnemy(EnemyType::Grenadier, base + fwd * 12.0f + right * 1.0f, towardPlayer) >= 0) ++placed;
    if (spawnEnemy(EnemyType::Sniper, base + fwd * 12.0f + right * 2.8f, towardPlayer) >= 0) ++placed;
    if (spawnEnemy(EnemyType::Infiltrator, base + fwd * 8.0f + right * 4.0f, towardPlayer) >= 0) ++placed;
    s_.waves.total = placed;
    s_.waves.left = placed;
}

} // namespace milly
