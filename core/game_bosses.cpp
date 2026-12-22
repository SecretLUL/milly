// Boss Offensive Phase 1: core logic for Pyromaniac, Phantom, Technician/Pioneer & Sentry Guns.
// Strictly deterministic (60 Hz, randomness only via rng_, no wall clock).
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace milly {

using namespace game_helpers;

namespace {

constexpr std::size_t MAX_SENTRIES_WORLD = 9;

Mat4 sentryTransform(const SentryState& s) {
    return translation(s.pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f}) *
           scaling({2.0f * SENTRY_RADIUS, SENTRY_HEIGHT, 2.0f * SENTRY_RADIUS});
}

bool getActiveBossPad(const Map& map, const FortressWorldState& fw, int padId,
                      Vec3& outPos, const FortressPadState*& outPad, Vec3 fromPos) {
    if (padId < 0 || padId >= FORTRESS_PAD_COUNT ||
        static_cast<std::size_t>(padId) >= map.pads.size()) {
        return false;
    }
    const FortressPadState& pad = fw.pads[static_cast<std::size_t>(padId)];
    if (!pad.active() || pad.hp <= 0.0f) return false;
    const PadDef& pd = map.pads[static_cast<std::size_t>(padId)];
    outPos = fortressPadTargetPos(pd.pos, pd.sectorId, pd.padType, fromPos);
    outPad = &pad;
    return true;
}

Vec3 bossPadAimPos(Vec3 padPos, StructureKind kind) {
    switch (structurePadType(kind)) {
    case PadType::Choke:
        return padPos + Vec3{0.0f, kind == StructureKind::FloorTrap ? 0.35f : 1.0f, 0.0f};
    case PadType::Heavy:
        return padPos + Vec3{0.0f, 1.85f, 0.0f};
    case PadType::Defense:
    default:
        return padPos + Vec3{0.0f, 1.15f, 0.0f};
    }
}

bool bossPadLosClear(const Physics& phys, Vec3 from, Vec3 padPos, StructureKind kind) {
    const Vec3 to = bossPadAimPos(padPos, kind);
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 0.05f) return true;
    const RayHit wall = phys.raycast(from, d * (1.0f / l), l);
    const float margin = kind == StructureKind::SteelBarricade ? 1.75f : 0.55f;
    return !(wall.hit && wall.distance < l - margin);
}

Vec3 bossPadStandoff(const Navigation& nav, Vec3 enemyPos, Vec3 padPos, float standoff) {
    Vec3 away = horizontal(enemyPos - padPos);
    const float l = length(away);
    if (l > 0.05f) away = away * (1.0f / l);
    else away = Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 wish = padPos + away * standoff;
    if (nav.ready()) {
        if (const auto pt = nav.nearestPoint(wish, 1.5f)) {
            if (horizontalDistance(*pt, padPos) >= 1.25f) return *pt;
        }
    }
    return wish;
}

constexpr int BOSS_SECTOR_BASE_OFFSET = 64;

struct BossSiegeTarget {
    bool isBase = false;
    int id = -1; // padId (0..22) or sectorId (0..3)
    Vec3 pos{};
    StructureKind kind = StructureKind::None;
};

bool resolveBossSiegeTarget(const Map& map, const FortressWorldState& fw, int targetId, BossSiegeTarget& out,
                            Vec3 fromPos) {
    if (targetId >= BOSS_SECTOR_BASE_OFFSET && targetId < BOSS_SECTOR_BASE_OFFSET + FORTRESS_BASE_COUNT) {
        if (fw.baseDestroyed) return false;
        const int sid = targetId - BOSS_SECTOR_BASE_OFFSET;
        if (sid == FORTRESS_MAIN_BASE_ID) {
            if (!map.hasMainBase || fw.mainBaseHp <= 0.0f) return false;
            out = {true, FORTRESS_MAIN_BASE_ID, map.mainBasePos, StructureKind::None};
            return true;
        }
        if (sid < 0 || sid >= FORTRESS_SECTOR_COUNT || static_cast<std::size_t>(sid) >= map.sectors.size()) {
            return false;
        }
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << sid);
        if ((fw.sectorUnlockedMask & bit) == 0u || (fw.sectorLostMask & bit) != 0u ||
            fw.baseHp[static_cast<std::size_t>(sid)] <= 0.0f) {
            return false;
        }
        out = {true, sid, map.sectors[static_cast<std::size_t>(sid)].basePos, StructureKind::None};
        return true;
    }
    Vec3 padPos{};
    const FortressPadState* pad = nullptr;
    if (getActiveBossPad(map, fw, targetId, padPos, pad, fromPos)) {
        out = {false, targetId, padPos, pad->kind};
        return true;
    }
    return false;
}

Vec3 bossSiegeAimPos(const BossSiegeTarget& t) {
    return t.isBase ? (t.pos + Vec3{0.0f, 1.25f, 0.0f}) : bossPadAimPos(t.pos, t.kind);
}

bool bossSiegeLosClear(const Physics& phys, Vec3 from, const BossSiegeTarget& t) {
    const Vec3 to = bossSiegeAimPos(t);
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 0.05f) return true;
    const RayHit wall = phys.raycast(from, d * (1.0f / l), l);
    const float margin = t.isBase ? 1.55f : (t.kind == StructureKind::SteelBarricade ? 1.75f : 0.55f);
    return !(wall.hit && wall.distance < l - margin);
}

Vec3 bossBaseStandoff(const Navigation& nav, Vec3 enemyPos, Vec3 basePos, float standoff) {
    Vec3 away = horizontal(enemyPos - basePos);
    const float l = length(away);
    if (l > 0.05f) away = away * (1.0f / l);
    else away = Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 wish = basePos + away * standoff;
    if (nav.ready()) {
        if (const auto pt = nav.nearestPoint(wish, 1.5f)) {
            if (horizontalDistance(*pt, basePos) >= 1.65f) return *pt;
        }
    }
    return wish;
}

} // namespace

// ---------------------------------------------------------------------------
// Test & Sandbox helpers
// ---------------------------------------------------------------------------

int Game::spawnSentryForTest(int technicianIndex, Vec3 pos, float yaw) {
    if (s_.sentries.size() >= MAX_SENTRIES_WORLD) return -1;
    Vec3 groundPos = pos;
    const RayHit ground = physics_.raycast(pos + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.0f);
    if (ground.hit) groundPos.y = ground.pos.y;

    const TechnicianValues& tk = values_->technician;
    SentryState s;
    s.id = nextSentryId_++;
    if (nextSentryId_ == 0) nextSentryId_ = 1;
    s.ownerEngineer = technicianIndex;
    s.pos = groundPos;
    s.yaw = yaw;
    s.pitch = 0.0f;
    s.health = tk.sentryHp;
    s.healthMax = tk.sentryHp;
    s.deployFraction = 1.0f;
    if (technicianIndex >= 0 && static_cast<std::size_t>(technicianIndex) < soldiers_.size()) {
        const int destr = soldiers_[static_cast<std::size_t>(technicianIndex)].droneDestroyer;
        if (destr >= 0) {
            s.prioPlayerId = destr;
            s.prioActive = true;
        }
    }
    s_.sentries.push_back(s);
    sentryInternal_.push_back(SentryInternal{});
    updateSentryAggroStatus();
    return static_cast<int>(s_.sentries.size()) - 1;
}

void Game::testSetBossEffects(float empRemaining, float stunnedRemaining, bool sentryTarget) {
    s_.player.empRemaining = std::max(empRemaining, 0.0f);
    p_.empShockRem = s_.player.empRemaining > 0.0f ? std::min(s_.player.empRemaining, values_->technician.empShockDuration) : 0.0f;
    s_.player.stunRemaining = std::max(stunnedRemaining, 0.0f);
    s_.player.sentryLockActive = sentryTarget;
    if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS &&
        slots_[static_cast<std::size_t>(activePlayer_)].occupied) {
        PlayerSlot& sl = slots_[static_cast<std::size_t>(activePlayer_)];
        sl.player.empRemaining = s_.player.empRemaining;
        sl.internal.empShockRem = p_.empShockRem;
        sl.player.stunRemaining = s_.player.stunRemaining;
        sl.player.sentryLockActive = s_.player.sentryLockActive;
    }
}

void Game::removeAllSentries() {
    s_.sentries.clear();
    sentryInternal_.clear();
    s_.player.sentryLockActive = false;
    if (coopActive_) {
        for (PlayerSlot& sl : slots_) {
            sl.player.sentryLockActive = false;
        }
    }
}

// ---------------------------------------------------------------------------
// 1. THE PYROMANIAC (Flamethrower, fire patches, incendiary grenades, back tank)
// ---------------------------------------------------------------------------

void Game::thinkPyromaniac(std::size_t index) {
    const SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const PyroValues& py = values_->pyro;
    if (intern.targetKind == EnemyTargetKind::Structure) {
        BossSiegeTarget st{};
        if (resolveBossSiegeTarget(map_, s_.fortress, intern.targetPadId, st, g.figure.pos)) {
            Navigation& n = navForSoldier(index);
            const float flatDist = horizontalDistance(g.figure.pos, st.pos);
            if (!st.isBase && st.kind == StructureKind::SteelBarricade) {
                if (flatDist <= 2.25f) {
                    if (intern.agent >= 0) n.stopAgent(intern.agent);
                } else {
                    setMoveTarget(index, bossPadStandoff(n, g.figure.pos, st.pos, 1.8f), flatDist > 6.0f);
                }
                intern.aiTimer = 0.30f;
                return;
            }
            const float hold = g.tankIntact ? py.flameRange * 0.78f : 16.0f;
            const bool los = (st.isBase && flatDist <= 3.0f) ||
                             (bossSiegeLosClear(physics_, enemyEye(index), st) &&
                              !smokeBetween(enemyEye(index), bossSiegeAimPos(st)));
            if (st.isBase && flatDist <= 2.55f) {
                if (intern.agent >= 0) n.stopAgent(intern.agent);
            } else if (!los || flatDist > hold) {
                setMoveTarget(index, st.isBase ? bossBaseStandoff(n, g.figure.pos, st.pos, 2.2f) : st.pos,
                              flatDist > hold + 4.0f);
            } else if (intern.agent >= 0) {
                n.stopAgent(intern.agent);
            }
            intern.aiTimer = 0.45f;
            return;
        }
    }
    const float d = horizontalDistance(g.figure.pos, intern.lastPos);

    if (g.tankIntact) {
        // With active flamethrower: consistently advance into burn range, but don't walk into the player.
        if (!intern.sees || d > py.flameRange * 0.72f) {
            setMoveTarget(index, intern.lastPos, d > py.flameRange + 2.0f);
        } else if (d < 3.6f) {
            stopEnemy(index);
        } else {
            setMoveTarget(index, intern.lastPos, false);
        }
        intern.aiTimer = 0.45f;
    } else {
        // Backup behavior after tank explosion: keep distance, backup pistol & incendiary grenades.
        if (d < 6.0f && backAway(index, 6.0f)) {
            intern.aiTimer = 0.9f;
            return;
        }
        if (!intern.sees || d > 16.0f) {
            setMoveTarget(index, intern.lastPos, d > 20.0f);
        } else {
            stopEnemy(index);
        }
        intern.aiTimer = 0.65f;
    }
}

bool Game::pyromaniacThrowsFireGrenade(std::size_t index, Vec3 targetPos) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const PyroValues& py = values_->pyro;
    if (intern.fireGrenadeCooldown > 0.0f || enemyBlinded(index) || intern.staggerTimer > 0.0f) return false;
    const Vec3 start = g.figure.pos + Vec3{0.0f, 1.75f, 0.0f};
    const Vec3 target = targetPos + Vec3{rng_.range(-1.4f, 1.4f), 0.1f, rng_.range(-1.4f, 1.4f)};
    const Vec3 flat = horizontal(target - start);
    const float dist = length(flat);
    if (dist < py.incendiaryDistMin || dist > py.incendiaryDistMax) return false;

    const float angle = degToRad(38.0f);
    const float height = target.y - start.y;
    const float grav = values_->handGrenade.gravity;
    const float denom = 2.0f * std::cos(angle) * std::cos(angle) * (dist * std::tan(angle) - height);
    if (denom <= 0.05f) return false;
    const float speed = std::clamp(std::sqrt(grav * dist * dist / denom), 8.0f, std::max(py.incendiarySpeed * 1.6f, 28.0f));

    Grenade gr;
    gr.pos = start;
    gr.vel = flat * (speed * std::cos(angle) / dist) + Vec3{0.0f, speed * std::sin(angle), 0.0f};
    gr.kind = GRENADE_MOLOTOV;
    gr.fromEnemy = true;
    gr.owner = -1;
    gr.ownerEnemy = EnemyType::Pyro;
    gr.radius = py.fireFieldRadius;
    gr.burnDuration = py.fireFieldDuration;
    gr.burnDamage = py.fireFieldDamagePerSec;
    s_.grenades.push_back(gr);

    intern.fireGrenadeCooldown = py.incendiaryPause * rng_.range(0.88f, 1.15f);
    g.throwRatio = 1.0f;
    emit(EventKind::GrenadeThrow, start);
    events_.back().player = -1;
    return true;
}

void Game::fightPyromaniac(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const PyroValues& py = values_->pyro;

    f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f);
    intern.fireGrenadeCooldown = std::max(intern.fireGrenadeCooldown - DT, 0.0f);
    intern.flameSoundTimer = std::max(intern.flameSoundTimer - DT, 0.0f);

    // Operation Fortress (M4/M5): Pyromaniac burns through blocking barricades, Heavy/Defense turrets & Sector Bases.
    if (intern.targetKind == EnemyTargetKind::Structure) {
        BossSiegeTarget st{};
        if (resolveBossSiegeTarget(map_, s_.fortress, intern.targetPadId, st, g.figure.pos)) {
            if (intern.staggerTimer > 0.0f || enemyBlinded(index)) {
                g.flameActive = false;
                intern.flameTimer = 0.0f;
                f.aim = approach(f.aim, 0.0f, 5.0f * DT);
                return;
            }
            const bool isBarricade = !st.isBase && st.kind == StructureKind::SteelBarricade;
            const Vec3 aimPt = bossSiegeAimPos(st);
            const float flatDist = horizontalDistance(f.pos, st.pos);
            const float aimDist = length(aimPt - enemyEye(index));
            const bool los = (isBarricade && flatDist <= 2.8f) ||
                             (st.isBase && flatDist <= 3.0f) ||
                             (bossSiegeLosClear(physics_, enemyEye(index), st) &&
                              !smokeBetween(enemyEye(index), aimPt));
            const float stopDist = st.isBase ? 2.55f : (isBarricade ? 2.20f : 0.0f);
            if (stopDist > 0.0f && flatDist <= stopDist && intern.agent >= 0 && navForSoldier(index).isMoving(intern.agent)) {
                navForSoldier(index).stopAgent(intern.agent);
            }
            const float hcFactor = s_.waves.hardcore ? values_->hardcore.enemyDamageFactor : 1.0f;
            const float baseDmgScale =
                map_.fortress ? std::clamp(values_->fortress.hordeEnemyBaseDmgScale, 0.1f, 2.0f) : 1.0f;
            auto applyDamage = [&](float amount) -> bool {
                return st.isBase ? damageSectorBase(st.id, amount * baseDmgScale, false)
                                 : damageFortressPad(st.id, amount, false);
            };
            auto onDestroyed = [&]() {
                g.flameActive = false;
                intern.targetKind = EnemyTargetKind::Player;
                intern.targetPadId = -1;
                intern.structureAggro = 0.0f;
                intern.aiTimer = 0.0f;
                if (!enemiesStandStill_) {
                    const Vec3 goal = length(horizontal(intern.lastPos)) > 0.05f ? intern.lastPos : s_.player.pos;
                    moveToContact(index, goal, true);
                }
            };
            if (g.tankIntact) {
                if (!los || aimDist > py.flameRange || intern.pause > 0.0f) {
                    g.flameActive = false;
                    intern.flameTimer = std::max(intern.flameTimer - DT, 0.0f);
                    f.aim = approach(f.aim, 0.55f, 3.0f * DT);
                    if (los) turnEnemyToward(index, st.pos, py.turnSpeed);
                    return;
                }
                if (!turnEnemyToward(index, st.pos, g.flameActive ? py.turnSpeed * 0.65f : py.turnSpeed)) {
                    g.flameActive = false;
                    f.aim = approach(f.aim, 0.75f, 4.0f * DT);
                    return;
                }
                if (intern.reaction > 0.0f) {
                    intern.reaction -= DT;
                    g.flameActive = false;
                    return;
                }
                g.flameActive = true;
                f.aim = 1.0f;
                intern.flameTimer += DT;
                const FigurePose pose = computePose(f);
                const Vec3 muzzle =
                    transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.55f});
                const Vec3 beamDir = normalized(aimPt - muzzle);
                if (intern.flameSoundTimer <= 0.0f) {
                    intern.flameSoundTimer = 0.25f;
                    emit(EventKind::PyroFlame, muzzle, py.flameRange);
                    events_.back().direction = beamDir;
                    events_.back().player = -1;
                }
                if (applyDamage(py.flameDamagePerSec * DT * hcFactor)) {
                    onDestroyed();
                    return;
                }
                if (intern.flameTimer >= py.flameDuration) {
                    intern.flameTimer = 0.0f;
                    g.flameActive = false;
                    intern.pause = py.flamePause * rng_.range(0.85f, 1.15f);
                }
                return;
            }
            g.flameActive = false;
            f.aim = approach(f.aim, los ? 1.0f : 0.35f, 4.0f * DT);
            if (!los || !turnEnemyToward(index, st.pos, py.turnSpeed * 1.2f)) return;
            if (intern.reaction > 0.0f) {
                intern.reaction -= DT;
                return;
            }
            if (aimDist > py.backupRange || intern.pause > 0.0f) return;
            intern.shotTimer -= DT;
            while (intern.shotTimer <= 0.0f) {
                const float offset = std::clamp(intern.shotTimer + DT, 0.0f, DT);
                const FigurePose pose = computePose(f);
                const Vec3 muzzle =
                    transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
                s_.tracers.push_back({muzzle, aimPt, 0.0f, false});
                emit(EventKind::EnemyPistol, muzzle, 1.0f, offset);
                const bool destroyed = applyDamage(py.backupDamage * hcFactor);
                intern.shotTimer += 60.0f / std::max(py.backupFireRate, 10.0f);
                if (destroyed) {
                    onDestroyed();
                    break;
                }
                if (++intern.inBurst >= std::max(py.backupBurst, 1)) {
                    intern.inBurst = 0;
                    intern.pause = py.backupPause * rng_.range(0.85f, 1.20f);
                    intern.shotTimer = 0.0f;
                    break;
                }
            }
            return;
        }
    }

    if (intern.staggerTimer > 0.0f || enemyBlinded(index) || s_.player.dead || s_.player.downed ||
        s_.player.bledOut) {
        g.flameActive = false;
        intern.flameTimer = 0.0f;
        f.aim = approach(f.aim, 0.0f, 5.0f * DT);
        return;
    }

    // Throw incendiary grenade to ignite cover or paths at medium/long range.
    const float distLast = horizontalDistance(f.pos, intern.lastPos);
    if ((intern.sees || intern.withoutSight <= 4.0f) && !g.flameActive && intern.fireGrenadeCooldown <= 0.0f &&
        distLast >= py.incendiaryDistMin && distLast <= py.incendiaryDistMax) {
        if (turnEnemyToward(index, intern.lastPos, py.turnSpeed)) {
            if (pyromaniacThrowsFireGrenade(index, intern.lastPos)) {
                return;
            }
        }
    }

    if (!g.tankIntact) {
        // Backup mode: flamethrower permanently disabled -> backup pistol.
        g.flameActive = false;
        intern.flameTimer = 0.0f;
        f.aim = approach(f.aim, intern.sees ? 1.0f : 0.35f, 4.0f * DT);
        if (!intern.sees) return;
        if (!turnEnemyToward(index, s_.player.pos, py.turnSpeed * 1.2f)) return;
        if (intern.reaction > 0.0f) {
            intern.reaction -= DT;
            return;
        }
        if (distance > py.backupRange || intern.pause > 0.0f) return;
        intern.shotTimer -= DT;
        while (intern.shotTimer <= 0.0f && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
            enemyShoots(index, std::clamp(intern.shotTimer + DT, 0.0f, DT));
            intern.shotTimer += 60.0f / std::max(py.backupFireRate, 10.0f);
            if (++intern.inBurst >= std::max(py.backupBurst, 1)) {
                intern.inBurst = 0;
                intern.pause = py.backupPause * rng_.range(0.85f, 1.20f);
                intern.shotTimer = 0.0f;
                break;
            }
        }
        return;
    }

    // Active flamethrower:
    if (!intern.sees || distance > py.flameRange) {
        g.flameActive = false;
        intern.flameTimer = std::max(intern.flameTimer - DT, 0.0f);
        f.aim = approach(f.aim, 0.55f, 3.0f * DT);
        if (intern.sees) turnEnemyToward(index, s_.player.pos, py.turnSpeed);
        return;
    }

    if (intern.pause > 0.0f) {
        g.flameActive = false;
        f.aim = approach(f.aim, 0.50f, 3.0f * DT);
        turnEnemyToward(index, s_.player.pos, py.turnSpeed);
        return;
    }

    if (!turnEnemyToward(index, s_.player.pos, g.flameActive ? py.turnSpeed * 0.65f : py.turnSpeed)) {
        g.flameActive = false;
        f.aim = approach(f.aim, 0.75f, 4.0f * DT);
        return;
    }
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        g.flameActive = false;
        f.aim = approach(f.aim, 0.80f, 4.0f * DT);
        return;
    }

    // Flame jet active!
    g.flameActive = true;
    f.aim = 1.0f;
    intern.flameTimer += DT;
    intern.flameZoneTimer += DT;

    const FigurePose pose = computePose(f);
    const Vec3 muzzle = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.55f});
    const Vec3 targetCenter = s_.player.pos + Vec3{0.0f, s_.player.eyeHeight * 0.55f, 0.0f};
    const Vec3 beamDir = normalized(targetCenter - muzzle);

    if (intern.flameSoundTimer <= 0.0f) {
        intern.flameSoundTimer = 0.25f;
        emit(EventKind::PyroFlame, muzzle, py.flameRange);
        events_.back().direction = beamDir;
        events_.back().player = -1;
    }

    float damageFactor = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                             ? values_->waveRisk.noRegenDamageFactor
                             : 1.0f;
    if (s_.waves.hardcore) damageFactor *= values_->hardcore.enemyDamageFactor;
    const float cosCone = std::cos(degToRad(py.flameAngle));
    const float tickDamage = py.flameDamagePerSec * DT * damageFactor;

    auto checkFlameOnPlayer = [&](PlayerState& ps) {
        if (ps.dead || ps.downed || ps.bledOut) return false;
        const Vec3 chest = ps.pos + Vec3{0.0f, ps.eyeHeight * 0.6f, 0.0f};
        const Vec3 diff = chest - muzzle;
        const float d = length(diff);
        if (d > py.flameRange || d < 0.05f) return false;
        const Vec3 dir = diff * (1.0f / d);
        if (d > 1.2f && dot(dir, beamDir) < cosCone) return false;
        const RayHit wall = physics_.raycast(muzzle, dir, d);
        if (wall.hit && wall.distance < d - 0.25f) return false;
        return true;
    };

    {
        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyFlamethrower, EnemyType::Pyro});
        if (!coopActive_) {
            if (checkFlameOnPlayer(s_.player)) {
                damagePlayer(tickDamage, f.pos);
            }
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!isPlayerTargetable(p)) continue;
                const PlayerContextScope ctx(*this, p);
                if (checkFlameOnPlayer(s_.player)) {
                    damagePlayer(tickDamage, f.pos);
                    intern.lastThreatened[static_cast<std::size_t>(p)] = 0.0f;
                }
            }
        }
    }

    // Periodically drops burning fire patches in front of / under the player (area denial!).
    if (intern.flameZoneTimer >= std::max(py.flameFieldInterval, 0.2f)) {
        intern.flameZoneTimer = 0.0f;
        const float patchDist = std::clamp(distance * 0.85f, 2.2f, py.flameRange);
        Vec3 patchPos = muzzle + horizontal(beamDir) * patchDist;
        const RayHit ground = physics_.raycast(patchPos + Vec3{0.0f, 1.2f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.5f);
        if (ground.hit) patchPos = ground.pos;
        else patchPos.y = s_.player.pos.y;
        spawnFireZoneWithValues(patchPos, -1, py.fireFieldRadius, py.fireFieldDuration, py.fireFieldDamagePerSec);
    }

    if (intern.flameTimer >= py.flameDuration) {
        intern.flameTimer = 0.0f;
        g.flameActive = false;
        intern.pause = py.flamePause * rng_.range(0.85f, 1.15f);
    }
}

void Game::hitPyroTank(std::size_t index, float damage, Vec3 pos, Vec3 dir) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (!g.alive || g.type != EnemyType::Pyro || !g.tankIntact) return;

    const float hcFactor = (s_.waves.hardcore && !g.dummy) ? values_->hardcore.playerDamageFactor : 1.0f;
    intern.tankRem -= damage * hcFactor;
    intern.alert = 3.0f;
    g.hitFlash = 1.0f;
    s_.hud.hitmarker = 1.0f;
    s_.hud.hitmarkerHead = false;
    s_.hud.hitmarkerKill = false;
    s_.hud.hitmarkerArmor = true;
    if (map_.waves) startCombat(index, false);
    emit(EventKind::HitBody, pos);
    showHit(index, static_cast<int>(BodyPartKind::Chest), pos, dir * (BULLET_IMPULSE * 0.8f), true, false);

    if (intern.tankRem <= 0.0f) {
        detonatePyroTank(index, pos);
    }
}

void Game::detonatePyroTank(std::size_t index, Vec3 pos) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (!g.alive || !g.tankIntact) return;

    const PyroValues& py = values_->pyro;
    g.tankIntact = false;
    g.flameActive = false;
    intern.tankRem = 0.0f;
    intern.flameTimer = 0.0f;
    intern.pause = 0.0f;
    intern.staggerTimer = std::max(intern.staggerTimer, py.tankStagger);
    g.staggered = true;
    if (map_.waves && intern.agent >= 0) navForSoldier(index).stopAgent(intern.agent);

    s_.explosions.push_back({pos, py.tankSplashRadius, 0.0f});
    emit(EventKind::PyroTankExplosion, pos, py.tankSplashRadius);
    events_.back().player = -1;
    emit(EventKind::Explosion, pos, py.tankSplashRadius);
    events_.back().value = EXPLOSION_PYRO_TANK;
    events_.back().player = -1;
    sound(pos, values_->perception.hearRangeExplosion, false);

    // Spawn burning fuel fire patch at explosion site.
    Vec3 groundPos = g.figure.pos;
    const RayHit ground = physics_.raycast(g.figure.pos + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.5f);
    if (ground.hit) groundPos = ground.pos;
    spawnFireZoneWithValues(groundPos, -1, py.fireFieldRadius, py.fireFieldDuration, py.fireFieldDamagePerSec);

    // 1. Massive instant damage to the Pyromaniac himself (unreduced).
    damageSoldier(index, py.tankExplosionDamage, static_cast<int>(BodyPartKind::Chest), pos,
                  Vec3{0.0f, 1.0f, 0.0f} * (1.8f * BULLET_IMPULSE), HitKind::Explosion, false);
    if (!coopActive_ || (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS)) {
        awardMedal(Medal::TankBuster);
    }

    // 2. Area damage to nearby other enemies, barrels, sentries, and players.
    auto hitsArea = [&](Vec3 point, float* frac) {
        const float d = length(point - pos);
        if (d >= py.tankSplashRadius) return false;
        if (d > 0.35f) {
            const RayHit los = physics_.raycast(pos, normalized(point - pos), d);
            if (los.hit && los.distance < d - 0.3f) return false;
        }
        *frac = 1.0f - d / py.tankSplashRadius;
        return true;
    };

    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        if (i == index || !s_.soldiers[i].alive) continue;
        const bool isVex = s_.soldiers[i].type == EnemyType::CommanderVex;
        const Vec3 center = s_.soldiers[i].figure.pos + Vec3{0.0f, isVex ? 1.15f : 0.9f, 0.0f};
        const float d = length(center - pos);
        const float maxR = py.tankSplashRadius + (isVex ? 0.65f : 0.0f);
        if (d >= maxR) continue;
        if (d > 0.35f) {
            const RayHit los = physics_.raycast(pos, normalized(center - pos), d);
            if (los.hit && los.distance < d - 0.3f) continue;
        }
        const float a = std::clamp(1.0f - d / maxR, 0.0f, 1.0f);
        damageSoldier(i, py.tankSplashDamage * a, static_cast<int>(BodyPartKind::Chest), center,
                      normalized(center - pos) * (1.5f * BULLET_IMPULSE), HitKind::Explosion, false);
    }
    for (std::size_t si = 0; si < s_.sentries.size();) {
        const Vec3 center = s_.sentries[si].pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f};
        float a = 0.0f;
        if (hitsArea(center, &a)) {
            const std::size_t before = s_.sentries.size();
            damageSentry(si, py.tankSplashDamage * a, center, normalized(center - pos));
            if (s_.sentries.size() < before) continue;
        }
        ++si;
    }
    for (Barrel& barrel : s_.barrels) {
        if (!barrel.standing || barrel.fuse >= 0.0f) continue;
        float a = 0.0f;
        if (hitsArea(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f}, &a)) {
            barrel.fuse = values_->barrel.chainDelay;
            if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
                barrel.owner = static_cast<std::int8_t>(activePlayer_);
            }
        }
    }
    {
        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyPyroTank, EnemyType::Pyro});
        if (!coopActive_) {
            float a = 0.0f;
            if (!s_.player.dead && hitsArea(s_.player.pos + Vec3{0.0f, 0.9f, 0.0f}, &a)) {
                damagePlayer(py.tankSplashDamage * a * 0.75f, pos);
            }
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (!isPlayerTargetable(p)) continue;
                const PlayerContextScope ctx(*this, p);
                float a = 0.0f;
                if (hitsArea(s_.player.pos + Vec3{0.0f, 0.9f, 0.0f}, &a)) {
                    damagePlayer(py.tankSplashDamage * a * 0.75f, pos);
                }
            }
        }
    }
    if (map_.waves && !pvpActive_ && !s_.fortress.baseDestroyed) {
        const float baseDmgScale =
            map_.fortress ? std::clamp(values_->fortress.hordeEnemyBaseDmgScale, 0.1f, 2.0f) : 1.0f;
        auto hitBasePyro = [&](int bid) {
            if (!isFortressBaseActive(bid)) return;
            const Vec3 center = fortressBasePos(bid) + Vec3{0.0f, 1.25f, 0.0f};
            const float d = length(center - pos);
            if (d >= py.tankSplashRadius) return;
            const float a = std::clamp(1.0f - d / std::max(py.tankSplashRadius, 0.5f), 0.25f, 1.0f);
            damageSectorBase(bid, py.tankSplashDamage * a * baseDmgScale, false);
        };
        hitBasePyro(FORTRESS_MAIN_BASE_ID);
        const std::size_t secCount = std::min<std::size_t>(map_.sectors.size(), FORTRESS_SECTOR_COUNT);
        for (std::size_t sid = 0; !s_.fortress.baseDestroyed && sid < secCount; ++sid) {
            hitBasePyro(static_cast<int>(sid));
        }
    }
}

// ---------------------------------------------------------------------------
// 2. THE PHANTOM (Zigzag rush, DMR/shurikens, teleport katana counter)
// ---------------------------------------------------------------------------

std::optional<Vec3> Game::findPhantomTeleportPoint(Vec3 shooterPos, float shooterYaw) const {
    if (!nav_.ready()) return std::nullopt;
    const PhantomValues& ph = values_->phantom;
    const float h = std::max(ph.teleportBehindDist, 1.1f);
    const Vec3 fwd{std::sin(shooterYaw), 0.0f, std::cos(shooterYaw)};
    const Vec3 back{-fwd.x, 0.0f, -fwd.z};
    const Vec3 right{-std::cos(shooterYaw), 0.0f, std::sin(shooterYaw)};

    auto losClear = [&](Vec3 p) -> bool {
        // No wall or railing between landing point and shooter (never lands behind a partition or railing).
        const Vec3 from = p + Vec3{0.0f, 0.85f, 0.0f};
        const Vec3 to = shooterPos + Vec3{0.0f, 0.85f, 0.0f};
        const Vec3 diff = to - from;
        const float l = length(diff);
        if (l <= 0.1f) return true;
        const RayHit wall = physics_.raycast(from, diff * (1.0f / l), l, true);
        return !(wall.hit && wall.distance < l - 0.15f);
    };

    auto validLanding = [&](Vec3 p) -> bool {
        if (std::fabs(p.y - shooterPos.y) > 1.25f) return false;
        const float d = horizontalDistance(p, shooterPos);
        if (d < 0.85f || d > 4.2f) return false;
        if (!physics_.characterFits(p, false)) return false;
        return losClear(p);
    };

    // Tier 1: Navmesh lookup including climb-only surfaces (container roofs, kiosks, dumpsters, etc.).
    auto checkNav = [&](Vec3 wish) -> std::optional<Vec3> {
        const auto p = nav_.nearestPoint(wish, 1.4f, true);
        if (!p || !validLanding(*p)) return std::nullopt;
        return p;
    };

    // Priority 1: Directly behind the shooter (slightly offset in tight corners).
    const std::array<Vec3, 13> candidates = {
        shooterPos + back * h,
        shooterPos + back * (h + 0.55f),
        shooterPos + back * (h * 0.8f) + right * 0.7f,
        shooterPos + back * (h * 0.8f) - right * 0.7f,
        shooterPos + back * (h + 0.4f) + right * 1.1f,
        shooterPos + back * (h + 0.4f) - right * 1.1f,
        // Priority 2: Beside the shooter (if back is against a wall).
        shooterPos + right * h,
        shooterPos - right * h,
        shooterPos + right * (h + 0.6f) + back * 0.4f,
        shooterPos - right * (h + 0.6f) + back * 0.4f,
        // Priority 3: In front of the shooter (emergency fallback in dead end).
        shooterPos + fwd * h + right * 0.6f,
        shooterPos + fwd * h - right * 0.6f,
        shooterPos + fwd * (h + 0.5f),
    };
    for (const Vec3& k : candidates) {
        if (const auto ok = checkNav(k)) return ok;
    }

    // Tier 2: Physics-grounded roof/ledge fallback for walkable solid surfaces without navmesh polygons
    // (e.g. 9 m warehouse hall wall tops & roof trusses, 3 m hall shelves, tanks, narrow parapets).
    auto hasSolidGroundAt = [&](Vec3 probe, float refY) -> bool {
        const RayHit hit = physics_.raycast({probe.x, refY + 0.25f, probe.z}, {0.0f, -1.0f, 0.0f}, 0.45f, false);
        return hit.hit && hit.normal.y >= 0.75f && std::fabs(hit.pos.y - refY) <= 0.15f;
    };

    auto checkPhysicsSurface = [&](Vec3 wish) -> std::optional<Vec3> {
        const RayHit ground =
            physics_.raycast({wish.x, shooterPos.y + 1.1f, wish.z}, {0.0f, -1.0f, 0.0f}, 2.35f, false);
        if (!ground.hit || ground.normal.y < 0.75f) return std::nullopt;
        const Vec3 p = ground.pos;
        if (!validLanding(p)) return std::nullopt;
        // Ensure a real continuous supporting surface under the feet (never floating on a razor edge).
        const Vec3 toShooter = normalized(horizontal(shooterPos - p));
        const bool supportX = hasSolidGroundAt({p.x + 0.12f, p.y, p.z}, p.y) &&
                              hasSolidGroundAt({p.x - 0.12f, p.y, p.z}, p.y);
        const bool supportZ = hasSolidGroundAt({p.x, p.y, p.z + 0.12f}, p.y) &&
                              hasSolidGroundAt({p.x, p.y, p.z - 0.12f}, p.y);
        const bool supportLine = length(toShooter) > 0.1f &&
                                 hasSolidGroundAt(p + toShooter * 0.12f, p.y) &&
                                 hasSolidGroundAt(p - toShooter * 0.12f, p.y);
        if (!supportX && !supportZ && !supportLine) return std::nullopt;
        return p;
    };

    // First try the same shooter-relative priorities (wide non-navmesh roofs/shelves/tanks).
    for (const Vec3& k : candidates) {
        if (const auto ok = checkPhysicsSurface(k)) return ok;
    }

    // For narrow linear surfaces (0.5 m hall walls, 0.3 m roof trusses) when the player looks diagonally,
    // probe cardinal then diagonal world directions ordered by how far behind the shooter each direction is.
    auto probeDirGroup = [&](std::array<Vec3, 4> dirs) -> std::optional<Vec3> {
        std::array<int, 4> order = {0, 1, 2, 3};
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            const float da = dot(dirs[static_cast<std::size_t>(a)], back);
            const float db = dot(dirs[static_cast<std::size_t>(b)], back);
            if (std::fabs(da - db) > 1.0e-5f) return da > db;
            return a < b;
        });
        const std::array<float, 4> dists = {h, 1.45f, 1.15f, h + 0.6f};
        const std::array<float, 3> nudges = {0.0f, 0.16f, -0.16f};
        for (const float dist : dists) {
            for (const int oi : order) {
                const Vec3 dir = dirs[static_cast<std::size_t>(oi)];
                const Vec3 perp{-dir.z, 0.0f, dir.x};
                for (const float nudge : nudges) {
                    const Vec3 wish = shooterPos + dir * dist + perp * nudge;
                    if (const auto ok = checkPhysicsSurface(wish)) return ok;
                }
            }
        }
        return std::nullopt;
    };

    if (const auto ok = probeDirGroup({Vec3{1.0f, 0.0f, 0.0f}, Vec3{-1.0f, 0.0f, 0.0f},
                                       Vec3{0.0f, 0.0f, 1.0f}, Vec3{0.0f, 0.0f, -1.0f}})) {
        return ok;
    }
    constexpr float INV_SQRT2 = 0.70710678f;
    return probeDirGroup({Vec3{INV_SQRT2, 0.0f, INV_SQRT2}, Vec3{-INV_SQRT2, 0.0f, INV_SQRT2},
                          Vec3{INV_SQRT2, 0.0f, -INV_SQRT2}, Vec3{-INV_SQRT2, 0.0f, -INV_SQRT2}});
}

bool Game::triggerPhantomTeleportCounter(std::size_t index, int shooterSlot) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const PhantomValues& ph = values_->phantom;

    if (!g.alive || g.type != EnemyType::Phantom || !map_.waves || enemiesStandStill_) return false;
    if (intern.teleportCooldown > 0.0f || intern.katanaTimer >= 0.0f || intern.staggerTimer > 0.0f ||
        intern.empDisruptTimer > 0.0f) {
        return false;
    }
    if (coopActive_ && !isPlayerTargetable(shooterSlot)) return false;
    if (!coopActive_ && (s_.player.dead || s_.player.downed || s_.player.bledOut)) return false;

    const PlayerContextScope ctx(*this, shooterSlot);
    const Vec3 shooterPos = s_.player.pos;
    const float shooterYaw = s_.player.yaw;

    const auto target = findPhantomTeleportPoint(shooterPos, shooterYaw);
    if (!target) return false;

    const Vec3 takeoff = g.figure.pos;
    Navigation& n = navForSoldier(index);
    const auto navSnap = n.nearestPoint(*target, 0.75f, true);
    const bool onNav = navSnap && horizontalDistance(*navSnap, *target) < 0.65f &&
                       std::fabs(navSnap->y - target->y) < 0.45f &&
                       physics_.characterFits(*navSnap, false);
    Vec3 landing = onNav ? *navSnap : *target;
    if (onNav) {
        if (intern.agent < 0) {
            intern.agent = n.addAgent(landing, ph.walkSpeed, false, true);
        } else {
            n.teleportAgent(intern.agent, landing);
            n.stopAgent(intern.agent);
        }
        if (intern.agent >= 0) {
            const Vec3 agentPos = n.position(intern.agent);
            if (horizontalDistance(agentPos, landing) <= 1.0f && std::fabs(agentPos.y - landing.y) <= 0.6f) {
                landing = agentPos;
            } else {
                // Guard against Detour snapping away from an elevated surface: detach onto roof perch cleanly.
                n.removeAgent(intern.agent);
                intern.agent = -1;
                landing = *target;
            }
        }
    } else if (intern.agent >= 0) {
        // Detach crowd agent on non-navmesh roofs so moveEnemyFigure does not snap Phantom back to the ground
        // and no phantom crowd obstacle remains on the floor below.
        n.removeAgent(intern.agent);
        intern.agent = -1;
    }
    if (intern.agent < 0) {
        intern.vel = {};
        g.figure.stride = 0.0f;
        g.figure.climb = 0.0f;
        g.move = {};
    }

    g.teleportFrom = takeoff;
    g.teleportEffect = 1.0f;
    g.figure.pos = landing;
    g.figure.yaw = yawTo(landing, shooterPos);
    g.figure.crouch = 0.0f;
    g.figure.aim = 1.0f;

    // 1. Teleport event (sound + shadow VFX from normal=takeoff to pos=landing).
    emit(EventKind::PhantomTeleport, landing, 1.0f);
    events_.back().normal = takeoff;
    events_.back().direction = normalized(horizontal(shooterPos - landing));
    events_.back().player = -1;

    // 2. Drop smoke cloud right next to the player (making co-op assistance harder).
    SmokeCloud cloud;
    cloud.pos = shooterPos + Vec3{0.0f, 0.2f, 0.0f};
    cloud.duration = ph.smokeDuration;
    cloud.radius = ph.smokeRadius;
    cloud.age = std::min(values_->smoke.buildup * 0.6f, ph.smokeDuration * 0.15f);
    s_.smoke.push_back(cloud);
    emit(EventKind::SmokeStart, cloud.pos);
    events_.back().player = -1;

    // 3. Stun shooter for 0.5 s (in co-op per player in context!).
    s_.player.stunRemaining = std::max(s_.player.stunRemaining, ph.stunDuration);
    s_.player.sliding = false;
    s_.player.plateRatio = 0.0f;
    s_.weapon.reloading = false;
    s_.weapon.reloadRatio = 0.0f;
    p_.reloadRem = 0.0f;

    // 4. Draw katana & initiate immediate slash + clean cooldown!
    intern.katanaTimer = 0.0f;
    intern.katanaHit = false;
    g.katanaFraction = 0.02f;
    intern.teleportCooldown = ph.teleportCooldown * (intern.isBodyguard ? 1.5f : 1.0f);
    intern.targetPlayer = shooterSlot >= 0 ? shooterSlot : 0;
    intern.lastPos = shooterPos;
    intern.lastSightPos = shooterPos;
    intern.ai = Ai::Combat;
    intern.sees = true;
    intern.reaction = 0.0f;
    intern.aiTimer = 0.35f;

    emit(EventKind::PhantomKatanaDraw, landing + Vec3{0.0f, 1.25f, 0.0f});
    events_.back().player = -1;
    return true;
}

void Game::thinkPhantom(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const PhantomValues& ph = values_->phantom;
    const Vec3 pos = g.figure.pos;
    if (intern.katanaTimer >= 0.0f) {
        stopEnemy(index);
        intern.aiTimer = 0.15f;
        return;
    }

    if (intern.targetKind == EnemyTargetKind::Structure && intern.agent >= 0) {
        BossSiegeTarget st{};
        if (resolveBossSiegeTarget(map_, s_.fortress, intern.targetPadId, st, pos)) {
            Navigation& n = navForSoldier(index);
            const float flatDist = horizontalDistance(pos, st.pos);
            const bool diffHeight = std::fabs(pos.y - st.pos.y) > 1.2f;
            if (!st.isBase && st.kind == StructureKind::SteelBarricade) {
                if (flatDist <= 2.25f) n.stopAgent(intern.agent);
                else setMoveTarget(index, bossPadStandoff(n, pos, st.pos, 1.8f), true);
            } else if (st.isBase) {
                if (flatDist <= std::max(ph.katanaRange + 0.5f, 2.55f) && !diffHeight) n.stopAgent(intern.agent);
                else setMoveTarget(index, bossBaseStandoff(n, pos, st.pos, 2.2f), true);
            } else if (flatDist <= ph.katanaRange * 0.85f && !diffHeight) {
                n.stopAgent(intern.agent);
            } else {
                setMoveTarget(index, st.pos, true);
            }
            intern.aiTimer = 0.25f;
            return;
        }
    }

    // Off-navmesh roof perch (e.g. 9 m warehouse hall wall/truss or 3 m shelf): stay and fight while the
    // player remains on the roof, and shadow-drop cleanly back onto the navmesh once they leave or break sight.
    if (intern.agent < 0) {
        Navigation& n = navForSoldier(index);
        if (n.ready()) {
            if (const auto directNav = n.nearestPoint(pos, 0.55f, true);
                directNav && std::fabs(directNav->y - pos.y) < 0.35f && physics_.characterFits(*directNav, false)) {
                intern.agent = n.addAgent(*directNav, ph.runSpeed, false, true);
                if (intern.agent >= 0) {
                    g.figure.pos = n.position(intern.agent);
                }
            }
        }
        if (intern.agent < 0) {
            const bool needDrop = std::fabs(pos.y - intern.lastPos.y) > 2.0f ||
                                  (!intern.sees && intern.withoutSight > 2.5f);
            if (needDrop && !enemiesStandStill_ && intern.staggerTimer <= 0.0f &&
                intern.empDisruptTimer <= 0.0f && n.ready()) {
                std::optional<Vec3> drop = n.nearestPoint({pos.x, intern.lastPos.y, pos.z}, 8.0f, true);
                if (!drop) drop = n.nearestPoint({pos.x, map_.playerSpawn.y, pos.z}, 12.0f, true);
                if (!drop) drop = n.nearestPoint(intern.lastPos, 8.0f, true);
                if (!drop) drop = scatterOnMap(false, &n);
                if (drop) {
                    intern.agent = n.addAgent(*drop, ph.runSpeed, false, true);
                    if (intern.agent >= 0) {
                        const Vec3 landed = n.position(intern.agent);
                        g.teleportFrom = pos;
                        g.teleportEffect = 1.0f;
                        g.figure.pos = landed;
                        intern.vel = {};
                        g.figure.stride = 0.0f;
                        g.figure.climb = 0.0f;
                        g.move = {};
                        emit(EventKind::PhantomTeleport, landed, 0.8f);
                        events_.back().normal = pos;
                        events_.back().direction = normalized(horizontal(intern.lastPos - landed));
                        events_.back().player = -1;
                        setMoveTarget(index, intern.lastPos, true);
                    }
                }
            }
            intern.aiTimer = 0.25f;
            return;
        }
    }

    const float d = horizontalDistance(pos, intern.lastPos);
    const bool diffHeight = std::fabs(pos.y - intern.lastPos.y) > 1.0f;
    if (d <= ph.katanaRange * 0.75f && !diffHeight && intern.sees) {
        stopEnemy(index);
        intern.aiTimer = 0.20f;
        return;
    }

    // Zigzag rush straight toward the player!
    if (ph.zigzagWidth > 0.0f && d > 3.5f && d < 32.0f && !diffHeight) {
        const Vec3 toTarget = horizontal(intern.lastPos - pos);
        const float dist = length(toTarget);
        if (dist > 2.5f) {
            const Vec3 fwd = toTarget * (1.0f / dist);
            const Vec3 side{-fwd.z, 0.0f, fwd.x};
            const float step = std::min(dist * 0.65f, 5.5f);
            auto tryJuke = [&](float s) -> std::optional<Vec3> {
                const Vec3 leg = pos + fwd * step + side * (s * ph.zigzagWidth);
                const auto p = nav_.nearestPoint(leg, 2.0f);
                if (p && nav_.isLineClear(pos, *p)) return p;
                return std::nullopt;
            };
            if (const auto juke = tryJuke(intern.jukeSide)) {
                setMoveTarget(index, *juke, true);
                intern.aiTimer = 0.25f;
                return;
            }
            if (const auto opp = tryJuke(-intern.jukeSide)) {
                intern.jukeSide = -intern.jukeSide;
                setMoveTarget(index, *opp, true);
                intern.aiTimer = 0.25f;
                return;
            }
        }
    }

    setMoveTarget(index, intern.lastPos, true);
    intern.aiTimer = 0.30f;
}

bool Game::phantomThrowsShurikenAt(std::size_t index, Vec3 target) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const PhantomValues& ph = values_->phantom;

    if (intern.staggerTimer > 0.0f || enemyBlinded(index)) {
        return false;
    }

    const Figure& f = g.figure;
    const Vec3 fwd{std::sin(f.yaw), 0.0f, std::cos(f.yaw)};
    const Vec3 right{-fwd.z, 0.0f, fwd.x};
    const Vec3 headCenter = f.pos + Vec3{0.0f, 1.38f, 0.0f};
    Vec3 start = headCenter + fwd * 0.42f + right * 0.16f;
    const Vec3 handStep = start - headCenter;
    const float handDist = length(handStep);
    if (handDist > 1.0e-4f) {
        const RayHit wall = physics_.raycast(headCenter, handStep * (1.0f / handDist), handDist + 0.08f);
        if (wall.hit) start = headCenter;
    }

    if (!lineOfSightClear(start, target)) return false;

    const float dist = length(target - start);
    if (dist < 0.25f) return false;
    const float speed = std::max(ph.shurikenSpeed, 5.0f);
    const float tFlight = dist / speed;
    const Vec3 targetComp = target + Vec3{0.0f, std::min(0.5f * ph.shurikenGravity * tFlight * tFlight, 1.4f), 0.0f};
    const Vec3 baseDir = normalized(targetComp - start);

    const float yawOff = degToRad(rng_.range(-ph.shurikenSpread, ph.shurikenSpread));
    const float pitchOff = degToRad(rng_.range(-ph.shurikenSpread * 0.5f, ph.shurikenSpread * 0.5f));
    const float c = std::cos(yawOff);
    const float sn = std::sin(yawOff);
    const Vec3 dir = normalized({baseDir.x * c + baseDir.z * sn, baseDir.y + std::sin(pitchOff),
                                 -baseDir.x * sn + baseDir.z * c});

    while (s_.grenades.size() >= 32) {
        auto it = std::find_if(s_.grenades.begin(), s_.grenades.end(),
                               [](const Grenade& gr) { return gr.kind == GRENADE_SHURIKEN; });
        if (it == s_.grenades.end()) break;
        s_.grenades.erase(it);
    }
    if (s_.grenades.size() >= 32) return false;

    Grenade gr;
    gr.pos = start;
    gr.vel = dir * speed;
    gr.kind = GRENADE_SHURIKEN;
    gr.fuse = 0.0f;
    gr.fromEnemy = true;
    gr.resting = false;
    gr.spin = static_cast<float>(intern.inBurst) * 0.72f;
    gr.owner = -1;
    gr.ownerEnemy = EnemyType::Phantom;
    gr.damage = ph.shurikenDamage;
    gr.gravity = ph.shurikenGravity;
    s_.grenades.push_back(gr);

    g.throwRatio = 1.0f;
    emit(EventKind::PhantomShurikenThrow, start);
    events_.back().direction = dir;
    events_.back().value = intern.inBurst + 1;
    events_.back().player = -1;
    return true;
}

bool Game::phantomThrowsShuriken(std::size_t index) {
    const PlayerState& p = s_.player;
    if (p.dead || p.downed || p.bledOut) return false;
    const Vec3 chest = p.pos + Vec3{0.0f, p.eyeHeight * 0.68f, 0.0f};
    if (phantomThrowsShurikenAt(index, chest)) return true;
    return phantomThrowsShurikenAt(index, eye());
}

void Game::fightPhantom(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const PhantomValues& ph = values_->phantom;
    const PlayerState& p = s_.player;

    f.crouch = approach(f.crouch, 0.0f, 5.0f * DT);
    intern.katanaCooldown = std::max(intern.katanaCooldown - DT, 0.0f);
    intern.pause = std::max(intern.pause - DT, 0.0f);

    // Operation Fortress (M4/M5): Phantom slices blocking barricades, Heavy/Defense turrets & Sector Bases.
    if (intern.targetKind == EnemyTargetKind::Structure) {
        BossSiegeTarget st{};
        if (resolveBossSiegeTarget(map_, s_.fortress, intern.targetPadId, st, f.pos)) {
            const bool isBarricade = !st.isBase && st.kind == StructureKind::SteelBarricade;
            const Vec3 aimPt = bossSiegeAimPos(st);
            const float flatDist = horizontalDistance(f.pos, st.pos);
            const float aimDist = length(aimPt - enemyEye(index));
            const bool sameHeight = std::fabs(f.pos.y - st.pos.y) < 1.9f;
            const bool los = (isBarricade && flatDist <= 2.8f) ||
                             (st.isBase && flatDist <= 3.0f) ||
                             (bossSiegeLosClear(physics_, enemyEye(index), st) &&
                              !smokeBetween(enemyEye(index), aimPt));
            const float hcFactor = s_.waves.hardcore ? values_->hardcore.enemyDamageFactor : 1.0f;
            const float stopDist = st.isBase ? 2.55f : (isBarricade ? 2.20f : 0.0f);
            if (stopDist > 0.0f && flatDist <= stopDist && intern.agent >= 0 && navForSoldier(index).isMoving(intern.agent)) {
                navForSoldier(index).stopAgent(intern.agent);
            }
            const float baseDmgScale =
                map_.fortress ? std::clamp(values_->fortress.hordeEnemyBaseDmgScale, 0.1f, 2.0f) : 1.0f;
            auto applyDamage = [&](float amount) -> bool {
                return st.isBase ? damageSectorBase(st.id, amount * baseDmgScale, false)
                                 : damageFortressPad(st.id, amount, false);
            };
            auto onDestroyed = [&]() {
                intern.katanaTimer = -1.0f;
                intern.katanaHit = false;
                g.katanaFraction = 0.0f;
                intern.targetKind = EnemyTargetKind::Player;
                intern.targetPadId = -1;
                intern.structureAggro = 0.0f;
                intern.aiTimer = 0.0f;
                if (!enemiesStandStill_) {
                    const Vec3 goal = length(horizontal(intern.lastPos)) > 0.05f ? intern.lastPos : s_.player.pos;
                    moveToContact(index, goal, true);
                }
            };
            if (intern.katanaTimer >= 0.0f) {
                intern.inBurst = 0;
                intern.shotTimer = 0.0f;
                intern.katanaTimer += DT;
                const float duration = std::max(ph.katanaDuration, 0.15f);
                g.katanaFraction = std::clamp(intern.katanaTimer / duration, 0.01f, 1.0f);
                f.aim = 1.0f;
                turnEnemyToward(index, st.pos, ph.turnSpeed * 2.2f);
                if (!intern.katanaHit && intern.katanaTimer >= ph.katanaWindup) {
                    intern.katanaHit = true;
                    const float slashReach = st.isBase ? std::max(ph.katanaRange + 1.05f, 3.20f)
                                                       : std::max(ph.katanaRange + 0.55f, 2.75f);
                    const bool hits = sameHeight && flatDist <= slashReach;
                    emit(EventKind::PhantomKatanaSlash, f.pos + Vec3{0.0f, 1.25f, 0.0f});
                    events_.back().direction = normalized(horizontal(st.pos - f.pos));
                    events_.back().value = hits ? 1 : 0;
                    events_.back().player = -1;
                    if (hits && applyDamage(ph.katanaDamage * hcFactor)) {
                        onDestroyed();
                        return;
                    }
                }
                if (intern.katanaTimer >= duration) {
                    intern.katanaTimer = -1.0f;
                    intern.katanaHit = false;
                    g.katanaFraction = 0.0f;
                    intern.katanaCooldown = ph.katanaPause;
                }
                return;
            }
            g.katanaFraction = 0.0f;
            if (intern.staggerTimer > 0.0f || enemyBlinded(index)) {
                f.aim = approach(f.aim, 0.0f, 5.0f * DT);
                return;
            }
            f.aim = approach(f.aim, 1.0f, 6.0f * DT);
            if (!los || !turnEnemyToward(index, st.pos, ph.turnSpeed)) return;
            if (intern.reaction > 0.0f) {
                intern.reaction -= DT;
                return;
            }
            const float drawReach = st.isBase ? std::max(ph.katanaRange + 0.85f, 3.00f)
                                              : std::max(ph.katanaRange + 0.35f, 2.55f);
            if (sameHeight && flatDist <= drawReach && intern.katanaCooldown <= 0.0f) {
                intern.inBurst = 0;
                intern.shotTimer = 0.0f;
                intern.katanaTimer = 0.0f;
                intern.katanaHit = false;
                g.katanaFraction = 0.02f;
                emit(EventKind::PhantomKatanaDraw, f.pos + Vec3{0.0f, 1.25f, 0.0f});
                events_.back().player = -1;
                return;
            }
            if (aimDist > ph.shurikenRange || intern.pause > 0.0f) return;
            intern.shotTimer -= DT;
            if (intern.shotTimer <= 0.0f) {
                const Vec3 start = f.pos + Vec3{0.0f, 1.38f, 0.0f};
                g.throwRatio = 1.0f;
                emit(EventKind::PhantomShurikenThrow, start);
                events_.back().direction = normalized(aimPt - start);
                events_.back().value = intern.inBurst + 1;
                events_.back().player = -1;
                s_.tracers.push_back({start, aimPt, 0.0f, false});
                if (applyDamage(ph.shurikenDamage * hcFactor)) {
                    onDestroyed();
                    return;
                }
                const int count = std::clamp(ph.shurikenCount, 1, 9);
                if (++intern.inBurst >= count) {
                    intern.inBurst = 0;
                    intern.pause = ph.shurikenPause * rng_.range(0.88f, 1.14f);
                    intern.shotTimer = 0.0f;
                } else {
                    intern.shotTimer = std::max(ph.shurikenBurstInterval, DT);
                }
            }
            return;
        }
    }

    if (intern.agent < 0) {
        f.climb = approach(f.climb, 0.0f, 8.0f * DT);
    }

    auto settleOffNav = [&]() {
        if (intern.agent >= 0) return;
        intern.vel = {};
        f.stride = approach(f.stride, 0.0f, 6.0f * DT);
        g.move = lerp(g.move, Vec3{}, 0.3f);
    };

    if (p.dead || p.downed || p.bledOut) {
        intern.katanaTimer = -1.0f;
        intern.katanaHit = false;
        intern.inBurst = 0;
        intern.shotTimer = 0.0f;
        g.katanaFraction = 0.0f;
        f.aim = approach(f.aim, 0.0f, 3.0f * DT);
        if (intern.agent < 0 && !enemiesStandStill_ && intern.staggerTimer <= 0.0f && intern.empDisruptTimer <= 0.0f) {
            Navigation& n = navForSoldier(index);
            if (n.ready()) {
                const Vec3 cur = f.pos;
                std::optional<Vec3> drop = n.nearestPoint({cur.x, map_.playerSpawn.y, cur.z}, 12.0f, true);
                if (!drop) drop = scatterOnMap(false, &n);
                if (drop) {
                    intern.agent = n.addAgent(*drop, ph.walkSpeed, false, true);
                    if (intern.agent >= 0) {
                        const Vec3 landed = n.position(intern.agent);
                        g.teleportFrom = cur;
                        g.teleportEffect = 1.0f;
                        f.pos = landed;
                        intern.vel = {};
                        f.stride = 0.0f;
                        f.climb = 0.0f;
                        g.move = {};
                        emit(EventKind::PhantomTeleport, landed, 0.8f);
                        events_.back().normal = cur;
                        events_.back().direction = {};
                        events_.back().player = -1;
                        return;
                    }
                }
            }
        }
        settleOffNav();
        return;
    }

    // Zigzag timer runs continuously in combat.
    intern.jukeTimer -= DT;
    if (intern.jukeTimer <= 0.0f) {
        intern.jukeSide = -intern.jukeSide;
        intern.jukeTimer = ph.zigzagInterval * rng_.range(0.85f, 1.15f);
        intern.aiTimer = std::min(intern.aiTimer, 0.05f);
    }

    const float nearDist = length(f.pos - p.pos);
    const bool sameHeight = std::fabs(f.pos.y - p.pos.y) < 1.8f;

    // Ongoing katana attack (after teleport counter or regular melee):
    if (intern.katanaTimer >= 0.0f) {
        settleOffNav();
        intern.inBurst = 0;
        intern.shotTimer = 0.0f;
        intern.katanaTimer += DT;
        const float duration = std::max(ph.katanaDuration, 0.15f);
        g.katanaFraction = std::clamp(intern.katanaTimer / duration, 0.01f, 1.0f);
        f.aim = 1.0f;
        turnEnemyToward(index, p.pos, ph.turnSpeed * 2.2f);
        if (!intern.katanaHit && intern.katanaTimer >= ph.katanaWindup) {
            intern.katanaHit = true;
            const bool hits = sameHeight && nearDist <= ph.katanaRange + 0.35f;
            emit(EventKind::PhantomKatanaSlash, f.pos + Vec3{0.0f, 1.25f, 0.0f});
            events_.back().direction = normalized(horizontal(p.pos - f.pos));
            events_.back().value = hits ? 1 : 0;
            events_.back().player = -1;
            if (hits) {
                float sf = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                               ? values_->waveRisk.noRegenDamageFactor
                               : 1.0f;
                if (s_.waves.hardcore) sf *= values_->hardcore.enemyDamageFactor;
                const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyMelee, EnemyType::Phantom});
                damagePlayer(ph.katanaDamage * sf, f.pos);
                if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
                    intern.lastThreatened[static_cast<std::size_t>(activePlayer_)] = 0.0f;
                }
            }
        }
        if (intern.katanaTimer >= duration) {
            intern.katanaTimer = -1.0f;
            intern.katanaHit = false;
            g.katanaFraction = 0.0f;
            intern.katanaCooldown = ph.katanaPause;
        }
        return;
    }

    g.katanaFraction = 0.0f;
    if (intern.staggerTimer > 0.0f || enemyBlinded(index)) {
        settleOffNav();
        intern.inBurst = 0;
        intern.shotTimer = 0.0f;
        f.aim = approach(f.aim, 0.0f, 5.0f * DT);
        return;
    }

    // Off-navmesh roof perch movement: step safely along continuous solid roof surfaces toward the player,
    // stopping cleanly before any dropoff or obstacle.
    if (intern.agent < 0) {
        bool movedOffNav = false;
        const float flatDist = horizontalDistance(f.pos, p.pos);
        if (!enemiesStandStill_ && intern.sees && sameHeight && flatDist > ph.katanaRange * 0.75f) {
            const Vec3 dir = normalized(horizontal(p.pos - f.pos));
            if (length(dir) > 0.1f) {
                float speed = ph.runSpeed;
                if (intern.cryoTimer > 0.0f) speed *= std::clamp(values_->cryoGrenade.speedFactor, 0.1f, 1.0f);
                const Vec3 cand = f.pos + dir * (speed * DT);
                const RayHit ground =
                    physics_.raycast({cand.x, f.pos.y + 0.45f, cand.z}, {0.0f, -1.0f, 0.0f}, 0.85f, false);
                const Vec3 lead = cand + dir * 0.12f;
                const RayHit groundAhead =
                    physics_.raycast({lead.x, f.pos.y + 0.45f, lead.z}, {0.0f, -1.0f, 0.0f}, 0.85f, false);
                if (ground.hit && ground.normal.y >= 0.75f && std::fabs(ground.pos.y - f.pos.y) <= 0.35f &&
                    groundAhead.hit && groundAhead.normal.y >= 0.75f &&
                    std::fabs(groundAhead.pos.y - ground.pos.y) <= 0.25f &&
                    physics_.characterFits(ground.pos, false)) {
                    const Vec3 stepVec = (ground.pos + Vec3{0.0f, 0.85f, 0.0f}) - (f.pos + Vec3{0.0f, 0.85f, 0.0f});
                    const float stepLen = length(stepVec);
                    const RayHit wall =
                        stepLen > 1.0e-4f
                            ? physics_.raycast(f.pos + Vec3{0.0f, 0.85f, 0.0f}, stepVec * (1.0f / stepLen),
                                               stepLen + 0.25f, true)
                            : RayHit{};
                    if (!wall.hit) {
                        const Vec3 prevPos = f.pos;
                        f.pos = ground.pos;
                        intern.vel = (f.pos - prevPos) * (1.0f / DT);
                        const float hSpeed = length(horizontal(intern.vel));
                        g.move = lerp(g.move, horizontal(intern.vel), 0.3f);
                        f.walkPhase += 2.0f * PI * hSpeed / STEP_CYCLE * DT;
                        f.stride = approach(f.stride, std::clamp(hSpeed / 2.0f, 0.0f, 1.0f), 5.0f * DT);
                        movedOffNav = true;
                    }
                }
            }
        }
        if (!movedOffNav) settleOffNav();
    }

    f.aim = approach(f.aim, 1.0f, 6.0f * DT);
    if (!intern.sees) {
        intern.inBurst = 0;
        intern.shotTimer = 0.0f;
        return;
    }
    if (!turnEnemyToward(index, p.pos, ph.turnSpeed)) return;
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        return;
    }

    // In close quarters draw katana immediately!
    if (sameHeight && nearDist <= ph.katanaRange * 0.9f && intern.katanaCooldown <= 0.0f) {
        intern.inBurst = 0;
        intern.shotTimer = 0.0f;
        intern.katanaTimer = 0.0f;
        intern.katanaHit = false;
        g.katanaFraction = 0.02f;
        emit(EventKind::PhantomKatanaDraw, f.pos + Vec3{0.0f, 1.25f, 0.0f});
        events_.back().player = -1;
        return;
    }

    // While zigzagging throw a fast 3-shuriken burst!
    if (distance > ph.shurikenRange || intern.pause > 0.0f) return;
    intern.shotTimer -= DT;
    if (intern.shotTimer <= 0.0f) {
        if (phantomThrowsShuriken(index)) {
            const int count = std::clamp(ph.shurikenCount, 1, 9);
            if (++intern.inBurst >= count) {
                intern.inBurst = 0;
                intern.pause = ph.shurikenPause * rng_.range(0.88f, 1.14f);
                intern.shotTimer = 0.0f;
            } else {
                intern.shotTimer = std::max(ph.shurikenBurstInterval, DT);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 3. THE TECHNICIAN / PIONEER (Shield Drone, Sentry Guns, EMP, Aggro Twist)
// ---------------------------------------------------------------------------

void Game::thinkEngineer(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    const TechnicianValues& tk = values_->technician;
    const Vec3 pos = s_.soldiers[index].figure.pos;
    if (intern.targetKind == EnemyTargetKind::Structure) {
        BossSiegeTarget st{};
        if (resolveBossSiegeTarget(map_, s_.fortress, intern.targetPadId, st, pos)) {
            Navigation& n = navForSoldier(index);
            const float flatDist = horizontalDistance(pos, st.pos);
            if (!st.isBase && st.kind == StructureKind::SteelBarricade) {
                if (flatDist <= 2.25f) {
                    if (intern.agent >= 0) n.stopAgent(intern.agent);
                } else {
                    setMoveTarget(index, bossPadStandoff(n, pos, st.pos, 1.8f), flatDist > 6.0f);
                }
                intern.aiTimer = 0.30f;
                return;
            }
            const bool los = (st.isBase && flatDist <= 3.0f) ||
                             (bossSiegeLosClear(physics_, enemyEye(index), st) &&
                              !smokeBetween(enemyEye(index), bossSiegeAimPos(st)));
            if (st.isBase && flatDist <= 2.55f) {
                if (intern.agent >= 0) n.stopAgent(intern.agent);
            } else if (!los || flatDist > 22.0f) {
                setMoveTarget(index, st.isBase ? bossBaseStandoff(n, pos, st.pos, 2.2f) : st.pos, flatDist > 24.0f);
            } else if (intern.agent >= 0) {
                n.stopAgent(intern.agent);
            }
            intern.aiTimer = 0.45f;
            return;
        }
    }
    const float d = horizontalDistance(pos, intern.lastPos);
    if (d < 7.0f && backAway(index, 7.0f)) {
        intern.aiTimer = 0.9f;
        return;
    }
    if (!intern.sees || d > tk.combatDistance + 3.0f) {
        setMoveTarget(index, intern.lastPos, d > tk.combatDistance + 8.0f);
    } else {
        stopEnemy(index);
    }
    intern.aiTimer = 0.65f;
}

bool Game::engineerPlacesSentry(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const TechnicianValues& tk = values_->technician;
    if (intern.sentryCooldown > 0.0f || intern.staggerTimer > 0.0f || enemyBlinded(index)) return false;
    if (s_.sentries.size() >= MAX_SENTRIES_WORLD) return false;

    int ownCount = 0;
    for (const SentryState& s : s_.sentries) {
        if (s.ownerEngineer == static_cast<int>(index)) ++ownCount;
    }
    if (ownCount >= tk.sentryMax) return false;

    const Vec3 fwd{std::sin(g.figure.yaw), 0.0f, std::cos(g.figure.yaw)};
    const Vec3 right{-std::cos(g.figure.yaw), 0.0f, std::sin(g.figure.yaw)};
    const std::array<Vec3, 4> attempts = {
        g.figure.pos + fwd * 1.45f + right * 0.55f,
        g.figure.pos + fwd * 1.45f - right * 0.55f,
        g.figure.pos + right * 1.55f,
        g.figure.pos - right * 1.55f,
    };

    std::optional<Vec3> spot;
    for (const Vec3& wish : attempts) {
        const auto p = nav_.nearestPoint(wish, 1.5f);
        if (!p || std::fabs(p->y - g.figure.pos.y) > 0.8f) continue;
        bool tooClose = false;
        for (const SentryState& s : s_.sentries) {
            if (horizontalDistance(s.pos, *p) < 1.5f) {
                tooClose = true;
                break;
            }
        }
        if (!tooClose) {
            spot = *p;
            break;
        }
    }
    if (!spot) return false;

    Vec3 groundPos = *spot;
    const RayHit ground = physics_.raycast(groundPos + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.0f);
    if (ground.hit) groundPos.y = ground.pos.y;

    SentryState s;
    s.id = nextSentryId_++;
    if (nextSentryId_ == 0) nextSentryId_ = 1;
    s.ownerEngineer = static_cast<int>(index);
    s.pos = groundPos;
    s.yaw = g.figure.yaw;
    s.health = tk.sentryHp;
    s.healthMax = tk.sentryHp;
    s.deployFraction = 0.0f;
    if (intern.droneDestroyer >= 0) {
        s.prioPlayerId = intern.droneDestroyer;
        s.prioActive = true;
    }
    s_.sentries.push_back(s);
    sentryInternal_.push_back(SentryInternal{});

    intern.sentryCooldown = tk.sentryCooldown * rng_.range(0.88f, 1.15f);
    g.throwRatio = 0.85f;
    emit(EventKind::SentryDeploy, groundPos);
    events_.back().player = -1;
    updateSentryAggroStatus();
    return true;
}

bool Game::engineerThrowsEmp(std::size_t index, Vec3 targetPos) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const TechnicianValues& tk = values_->technician;
    if (intern.empCooldown > 0.0f || intern.staggerTimer > 0.0f || enemyBlinded(index)) return false;

    const Vec3 start = g.figure.pos + Vec3{0.0f, 1.7f, 0.0f};
    const Vec3 target = targetPos + Vec3{rng_.range(-1.2f, 1.2f), 0.1f, rng_.range(-1.2f, 1.2f)};
    const Vec3 flat = horizontal(target - start);
    const float dist = length(flat);
    if (dist < tk.empRangeMin || dist > tk.empRangeMax) return false;

    const float angle = degToRad(40.0f);
    const float height = target.y - start.y;
    const float grav = values_->handGrenade.gravity;
    const float denom = 2.0f * std::cos(angle) * std::cos(angle) * (dist * std::tan(angle) - height);
    if (denom <= 0.05f) return false;
    const float speed = std::clamp(std::sqrt(grav * dist * dist / denom), 8.0f, 26.0f);

    Grenade gr;
    gr.pos = start;
    gr.vel = flat * (speed * std::cos(angle) / dist) + Vec3{0.0f, speed * std::sin(angle), 0.0f};
    gr.kind = GRENADE_EMP;
    gr.fuse = tk.empFuse;
    gr.fromEnemy = true;
    gr.owner = -1;
    gr.ownerEnemy = EnemyType::Technician;
    gr.radius = tk.empRadius;
    gr.damage = tk.empDamage;
    s_.grenades.push_back(gr);

    intern.empCooldown = tk.empCooldown * rng_.range(0.88f, 1.15f);
    g.throwRatio = 1.0f;
    emit(EventKind::GrenadeThrow, start);
    events_.back().player = -1;
    return true;
}

void Game::detonateEmpGrenade(Vec3 pos) {
    const TechnicianValues& tk = values_->technician;
    emit(EventKind::EmpExplosion, pos, tk.empRadius);
    events_.back().player = -1;
    sound(pos, values_->perception.hearRangeExplosion * 0.5f, false);

    // Short-circuit/destroy placed C4 & Claymores in EMP radius (without explosion).
    bool c4Removed = false;
    for (std::size_t i = 0; i < s_.worldObjects.size();) {
        const WorldObject& obj = s_.worldObjects[i];
        if (obj.kind != WorldObjectKind::C4 && obj.kind != WorldObjectKind::Claymore) {
            ++i;
            continue;
        }
        const Vec3 target = obj.pos + Vec3{0.0f, 0.12f, 0.0f};
        const float d = length(target - pos);
        if (d > tk.empRadius) {
            ++i;
            continue;
        }
        if (d > 2.5f) {
            const RayHit wall = physics_.raycast(pos, normalized(target - pos), d);
            if (wall.hit && wall.distance < d - 0.25f) {
                ++i;
                continue;
            }
        }
        if (obj.kind == WorldObjectKind::C4) c4Removed = true;
        emitImpact(EventKind::Impact, target, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.8f, 0.0f);
        s_.worldObjects.erase(s_.worldObjects.begin() + static_cast<std::ptrdiff_t>(i));
    }
    if (c4Removed) {
        auto stillHasC4 = [&](int slot) {
            for (const WorldObject& o : s_.worldObjects) {
                if (o.kind == WorldObjectKind::C4 && static_cast<int>(o.owner) == slot) return true;
            }
            return false;
        };
        if (!coopActive_) {
            s_.player.hasC4Active = stillHasC4(0);
        } else {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if (slots_[static_cast<std::size_t>(p)].occupied) {
                    slots_[static_cast<std::size_t>(p)].player.hasC4Active = stillHasC4(p);
                }
            }
            if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
                s_.player.hasC4Active = slots_[static_cast<std::size_t>(activePlayer_)].player.hasC4Active;
            }
        }
    }

    float damageFactor = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                             ? values_->waveRisk.noRegenDamageFactor
                             : 1.0f;
    if (s_.waves.hardcore) damageFactor *= values_->hardcore.enemyDamageFactor;

    auto applyEmp = [&]() {
        PlayerState& p = s_.player;
        if (p.dead || p.downed || p.bledOut) return;
        const Vec3 center = p.pos + Vec3{0.0f, 0.9f, 0.0f};
        const float d = length(center - pos);
        if (d > tk.empRadius) return;
        if (d > 0.35f) {
            const RayHit wall = physics_.raycast(pos, normalized(center - pos), d);
            if (wall.hit && wall.distance < d - 0.3f) return;
        }
        const float frac = 1.0f - d / std::max(tk.empRadius, 0.5f);
        p.empRemaining = std::max(p.empRemaining, tk.empDuration * (0.55f + 0.45f * frac));
        p_.empShockRem = std::max(p_.empShockRem, tk.empShockDuration * (0.65f + 0.35f * frac));
        p.plateRatio = 0.0f;
        p.sliding = false;
        p.mortarAiming = false;
        p.mortarTargetValid = false;
        p.mortarRoofBlocked = false;

        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyEmp, EnemyType::Technician});
        const float scale = 0.50f + 0.50f * frac;
        if (p.armor > 0.0f && tk.empArmorDamage > 0.0f) {
            const float armorDamage = tk.empArmorDamage * scale * damageFactor;
            if (armorDamage <= p.armor) {
                damagePlayer(armorDamage, pos);
            } else {
                const float remFrac = (armorDamage - p.armor) / std::max(armorDamage, 1.0f);
                const float hpRem = tk.empDamage * scale * damageFactor * remFrac;
                damagePlayer(p.armor + hpRem, pos);
            }
        } else if (tk.empDamage > 0.0f) {
            damagePlayer(tk.empDamage * scale * damageFactor, pos);
        }
    };

    if (!coopActive_) {
        applyEmp();
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (!isPlayerTargetable(p)) continue;
            const PlayerContextScope ctx(*this, p);
            applyEmp();
        }
    }
    ksTurretEmpSentries(pos, tk.empRadius, tk.empDamage * 2.0f * damageFactor);
    // Operation Fortress (M4): Technician EMP grenades disable nearby Fortress turrets for 4.0 s + light damage.
    if (map_.waves && !pvpActive_ && !map_.pads.empty()) {
        const std::size_t padCount = std::min<std::size_t>(map_.pads.size(), FORTRESS_PAD_COUNT);
        const float padEmpRadius = std::max(tk.empRadius, 5.5f);
        for (std::size_t pid = 0; pid < padCount; ++pid) {
            const FortressPadState& pad = s_.fortress.pads[pid];
            if (!pad.active() || pad.hp <= 0.0f) continue;
            const Vec3 center = bossPadAimPos(map_.pads[pid].pos, pad.kind);
            const float d = length(center - pos);
            if (d > padEmpRadius) continue;
            empDisableFortressPad(static_cast<int>(pid), 4.0f);
            const float frac = 0.5f + 0.5f * (1.0f - d / std::max(padEmpRadius, 0.5f));
            damageFortressPad(static_cast<int>(pid), std::max(tk.empDamage, 20.0f) * frac * damageFactor, false);
        }
    }
    if (map_.waves && !pvpActive_ && !s_.fortress.baseDestroyed) {
        const float baseDmgScale =
            map_.fortress ? std::clamp(values_->fortress.hordeEnemyBaseDmgScale, 0.1f, 2.0f) : 1.0f;
        const float empRad = std::max(tk.empRadius, 5.5f);
        auto hitBaseEmp = [&](int bid) {
            if (!isFortressBaseActive(bid)) return;
            const Vec3 center = fortressBasePos(bid) + Vec3{0.0f, 1.25f, 0.0f};
            const float d = length(center - pos);
            if (d > empRad) return;
            const float frac = 0.5f + 0.5f * (1.0f - d / std::max(empRad, 0.5f));
            damageSectorBase(bid, std::max(tk.empDamage, 20.0f) * frac * damageFactor * baseDmgScale, false);
        };
        hitBaseEmp(FORTRESS_MAIN_BASE_ID);
        const std::size_t secCount = std::min<std::size_t>(map_.sectors.size(), FORTRESS_SECTOR_COUNT);
        for (std::size_t sid = 0; !s_.fortress.baseDestroyed && sid < secCount; ++sid) {
            hitBaseEmp(static_cast<int>(sid));
        }
    }
}

void Game::fightEngineer(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const TechnicianValues& tk = values_->technician;

    f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f);
    intern.sentryCooldown = std::max(intern.sentryCooldown - DT, 0.0f);
    intern.empCooldown = std::max(intern.empCooldown - DT, 0.0f);

    // Operation Fortress (M4/M5): Technician targets active Defense/Heavy turrets with EMP pulses + Sector Bases with carbine fire.
    if (intern.targetKind == EnemyTargetKind::Structure) {
        BossSiegeTarget st{};
        if (resolveBossSiegeTarget(map_, s_.fortress, intern.targetPadId, st, f.pos)) {
            if (intern.staggerTimer > 0.0f || enemyBlinded(index)) {
                f.aim = approach(f.aim, 0.0f, 5.0f * DT);
                return;
            }
            const bool isBarricade = !st.isBase && st.kind == StructureKind::SteelBarricade;
            const bool isTurret = !st.isBase && structurePadType(st.kind) != PadType::Choke;
            const Vec3 aimPt = bossSiegeAimPos(st);
            const float flatDist = horizontalDistance(f.pos, st.pos);
            const float aimDist = length(aimPt - enemyEye(index));
            const bool los = (isBarricade && flatDist <= 2.8f) ||
                             (st.isBase && flatDist <= 3.0f) ||
                             (bossSiegeLosClear(physics_, enemyEye(index), st) &&
                              !smokeBetween(enemyEye(index), aimPt));
            const float stopDist = st.isBase ? 2.55f : (isBarricade ? 2.20f : 0.0f);
            if (stopDist > 0.0f && flatDist <= stopDist && intern.agent >= 0 && navForSoldier(index).isMoving(intern.agent)) {
                navForSoldier(index).stopAgent(intern.agent);
            }
            const float hcFactor = s_.waves.hardcore ? values_->hardcore.enemyDamageFactor : 1.0f;
            const float baseDmgScale =
                map_.fortress ? std::clamp(values_->fortress.hordeEnemyBaseDmgScale, 0.1f, 2.0f) : 1.0f;
            auto applyDamage = [&](float amount) -> bool {
                return st.isBase ? damageSectorBase(st.id, amount * baseDmgScale, false)
                                 : damageFortressPad(st.id, amount, false);
            };
            auto onDestroyed = [&]() {
                intern.targetKind = EnemyTargetKind::Player;
                intern.targetPadId = -1;
                intern.structureAggro = 0.0f;
                intern.aiTimer = 0.0f;
                if (!enemiesStandStill_) {
                    const Vec3 goal = length(horizontal(intern.lastPos)) > 0.05f ? intern.lastPos : s_.player.pos;
                    moveToContact(index, goal, true);
                }
            };
            f.aim = approach(f.aim, los ? 1.0f : 0.4f, 4.0f * DT);
            if (!los || !turnEnemyToward(index, st.pos, tk.turnSpeed)) return;
            if (intern.reaction > 0.0f) {
                intern.reaction -= DT;
                return;
            }
            // Priority: fire EMP pulse at Defense/Heavy turret (4.0 s EMP disable + light structure damage)!
            if (isTurret && intern.empCooldown <= 0.0f && flatDist <= 24.0f) {
                const FigurePose pose = computePose(f);
                const Vec3 muzzle =
                    transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
                s_.tracers.push_back({muzzle, aimPt, 0.0f, false});
                emit(EventKind::EmpExplosion, aimPt, 3.5f);
                events_.back().player = -1;
                g.throwRatio = 1.0f;
                intern.empCooldown = tk.empCooldown * rng_.range(0.88f, 1.15f);
                empDisableFortressPad(st.id, 4.0f);
                if (damageFortressPad(st.id, std::max(tk.empDamage, 25.0f) * hcFactor, false)) {
                    onDestroyed();
                }
                return;
            }
            // Fallback: carbine bursts while EMP is cooling down (or breaching a barricade / attacking a Sector Base).
            if (aimDist > tk.range || intern.pause > 0.0f) return;
            intern.shotTimer -= DT;
            while (intern.shotTimer <= 0.0f) {
                const float offset = std::clamp(intern.shotTimer + DT, 0.0f, DT);
                const FigurePose pose = computePose(f);
                const Vec3 muzzle =
                    transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
                s_.tracers.push_back({muzzle, aimPt, 0.0f, false});
                emit(EventKind::EnemyShot, muzzle, 1.0f, offset);
                const bool destroyed = applyDamage(tk.damage * hcFactor);
                intern.shotTimer += 60.0f / std::max(tk.fireRate, 10.0f);
                if (destroyed) {
                    onDestroyed();
                    break;
                }
                if (++intern.inBurst >= std::max(tk.burstCount, 1)) {
                    intern.inBurst = 0;
                    intern.pause = tk.burstPause * rng_.range(0.85f, 1.20f);
                    intern.shotTimer = 0.0f;
                    break;
                }
            }
            return;
        }
    }

    if (intern.staggerTimer > 0.0f || enemyBlinded(index) || s_.player.dead || s_.player.downed ||
        s_.player.bledOut) {
        f.aim = approach(f.aim, 0.0f, 5.0f * DT);
        return;
    }

    // 1. Priority: place up to 3 Sentry Guns as soon as in combat & off cooldown.
    if (!enemiesStandStill_ && intern.sentryCooldown <= 0.0f && engineerPlacesSentry(index)) {
        return;
    }

    // 2. Priority: throw EMP grenade to disrupt player's HUD & optics.
    const float distLast = horizontalDistance(f.pos, intern.lastPos);
    if ((intern.sees || intern.withoutSight <= 4.0f) && intern.empCooldown <= 0.0f &&
        distLast >= tk.empRangeMin && distLast <= tk.empRangeMax) {
        if (turnEnemyToward(index, intern.lastPos, tk.turnSpeed) && engineerThrowsEmp(index, intern.lastPos)) {
            return;
        }
    }

    // 3. Carbine bursts.
    f.aim = approach(f.aim, intern.sees ? 1.0f : 0.4f, 4.0f * DT);
    if (!intern.sees) return;
    if (!turnEnemyToward(index, s_.player.pos, tk.turnSpeed)) return;
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        return;
    }
    if (distance > tk.range || intern.pause > 0.0f) return;
    intern.shotTimer -= DT;
    while (intern.shotTimer <= 0.0f && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
        enemyShoots(index, std::clamp(intern.shotTimer + DT, 0.0f, DT));
        intern.shotTimer += 60.0f / std::max(tk.fireRate, 10.0f);
        if (++intern.inBurst >= std::max(tk.burstCount, 1)) {
            intern.inBurst = 0;
            intern.pause = tk.burstPause * rng_.range(0.85f, 1.20f);
            intern.shotTimer = 0.0f;
            break;
        }
    }
}

void Game::hitEngineerDrone(std::size_t index, float damage, Vec3 pos, Vec3 dir) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (!g.alive || g.type != EnemyType::Technician || !g.droneActive) return;

    const TechnicianValues& tk = values_->technician;
    const float hcFactor = (s_.waves.hardcore && !g.dummy) ? values_->hardcore.playerDamageFactor : 1.0f;
    intern.droneRem -= damage * hcFactor;
    g.droneHpFraction = std::clamp(intern.droneRem / std::max(tk.droneHp, 1.0f), 0.0f, 1.0f);
    intern.alert = 3.0f;
    g.hitFlash = 0.8f;
    s_.hud.hitmarker = 1.0f;
    s_.hud.hitmarkerHead = false;
    s_.hud.hitmarkerKill = false;
    s_.hud.hitmarkerArmor = true;
    if (map_.waves) startCombat(index, false);
    emit(EventKind::HitBody, pos);
    showHit(index, static_cast<int>(BodyPartKind::Head), pos, dir * (BULLET_IMPULSE * 0.7f), true, false);

    if (intern.droneRem <= 0.0f) {
        const int destroyer = activePlayer_ >= 0 ? activePlayer_ : -1;
        detonateEngineerDrone(index, pos, destroyer);
    }
}

void Game::detonateEngineerDrone(std::size_t index, Vec3 pos, int destroyerSlot) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (!g.alive || !g.droneActive) return;

    const TechnicianValues& tk = values_->technician;
    g.droneActive = false;
    g.shieldFieldActive = false;
    g.droneHpFraction = 0.0f;
    intern.droneRem = 0.0f;
    const bool hasDestroyer = destroyerSlot >= 0 && destroyerSlot < MAX_COOP_PLAYERS &&
                              (!coopActive_ ? destroyerSlot == 0 : slots_[static_cast<std::size_t>(destroyerSlot)].occupied);
    intern.droneDestroyer = hasDestroyer ? destroyerSlot : -1;
    intern.staggerTimer = std::max(intern.staggerTimer, tk.droneStagger);
    g.staggered = true;
    stopEnemy(index);

    s_.explosions.push_back({pos, tk.droneExplosionRadius, 0.0f});
    emit(EventKind::DroneExplosion, pos, tk.droneExplosionRadius);
    events_.back().value = intern.droneDestroyer;
    events_.back().player = -1;
    emit(EventKind::Explosion, pos, tk.droneExplosionRadius);
    events_.back().value = EXPLOSION_DRONE;
    events_.back().player = -1;
    sound(pos, values_->perception.hearRangeExplosion * 0.65f, false);

    // Instant damage to the Technician (shield field is now OFF!).
    damageSoldier(index, tk.droneExplosionDamage, static_cast<int>(BodyPartKind::Head), pos,
                  Vec3{0.0f, -1.0f, 0.0f} * (1.2f * BULLET_IMPULSE), HitKind::Explosion, false);
    if (intern.droneDestroyer >= 0) {
        const PlayerContextScope ctx(*this, intern.droneDestroyer);
        awardMedal(Medal::ShortCircuit);

        Vec3 destroyerChest{};
        bool destroyerTargetable = false;
        if (!coopActive_) {
            if (intern.droneDestroyer == 0 && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
                destroyerChest = s_.player.pos + Vec3{0.0f, s_.player.eyeHeight * 0.7f, 0.0f};
                destroyerTargetable = true;
            }
        } else if (isPlayerTargetable(intern.droneDestroyer)) {
            const PlayerState& ps = slots_[static_cast<std::size_t>(intern.droneDestroyer)].player;
            destroyerChest = ps.pos + Vec3{0.0f, ps.eyeHeight * 0.7f, 0.0f};
            destroyerTargetable = true;
        }

        // AGGRO TWIST: All active Sentry Guns prioritize the destroyer, and immediately lock if deployed with LOS.
        for (std::size_t si = 0; si < s_.sentries.size(); ++si) {
            SentryState& s = s_.sentries[si];
            s.prioPlayerId = intern.droneDestroyer;
            s.prioActive = true;
            const Vec3 muzzle = s.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f};
            const bool canLockNow = destroyerTargetable && s.deployFraction >= 1.0f &&
                                    length(destroyerChest - muzzle) <= tk.sentryRange &&
                                    lineOfSightClear(muzzle, destroyerChest);
            if (canLockNow) {
                s.targetPlayer = intern.droneDestroyer;
                if (si < sentryInternal_.size()) {
                    sentryInternal_[si].targetAnnounced = true;
                    sentryInternal_[si].lastTarget = intern.droneDestroyer;
                }
                emit(EventKind::SentryLock, muzzle);
                events_.back().value = 1; // 1 = Aggro priority active!
                events_.back().player = static_cast<std::int8_t>(intern.droneDestroyer);
            }
        }
    }
    updateSentryAggroStatus();
}

// ---------------------------------------------------------------------------
// Sentry Guns: control, red targeting laser, firing, hits & destruction
// ---------------------------------------------------------------------------

void Game::updateSentryAggroStatus() {
    auto isTargetForSlot = [&](int slot) {
        for (const SentryState& s : s_.sentries) {
            if (s.prioActive && s.prioPlayerId == slot && s.targetPlayer == slot && s.deployFraction >= 1.0f) {
                return true;
            }
        }
        return false;
    };
    if (!coopActive_) {
        s_.player.sentryLockActive = !s_.player.dead && isTargetForSlot(0);
    } else {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            PlayerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            sl.player.sentryLockActive = isPlayerTargetable(p) && isTargetForSlot(p);
        }
        if (activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
            s_.player.sentryLockActive = slots_[static_cast<std::size_t>(activePlayer_)].player.sentryLockActive;
        }
    }
}

void Game::moveSentries() {
    if (sentryInternal_.size() != s_.sentries.size()) sentryInternal_.resize(s_.sentries.size());
    if (s_.sentries.empty()) {
        updateSentryAggroStatus();
        return;
    }

    const TechnicianValues& tk = values_->technician;
    float damageFactor = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                             ? values_->waveRisk.noRegenDamageFactor
                             : 1.0f;
    if (s_.waves.hardcore) damageFactor *= values_->hardcore.enemyDamageFactor;

    auto playerData = [&](int slot, Vec3* targetChest, bool* valid) {
        *valid = false;
        if (!coopActive_) {
            if (slot != 0 || s_.player.dead || s_.player.downed || s_.player.bledOut) return;
            *targetChest = s_.player.pos + Vec3{0.0f, s_.player.eyeHeight * 0.7f, 0.0f};
            *valid = true;
        } else {
            if (!isPlayerTargetable(slot)) return;
            const PlayerState& ps = slots_[static_cast<std::size_t>(slot)].player;
            *targetChest = ps.pos + Vec3{0.0f, ps.eyeHeight * 0.7f, 0.0f};
            *valid = true;
        }
    };

    auto playerHasEmp = [&](int slot) -> bool {
        if (!coopActive_) return slot == 0 && s_.player.empRemaining > 0.01f;
        if (slot < 0 || slot >= MAX_COOP_PLAYERS || !slots_[static_cast<std::size_t>(slot)].occupied) return false;
        return slots_[static_cast<std::size_t>(slot)].player.empRemaining > 0.01f;
    };

    for (std::size_t i = 0; i < s_.sentries.size(); ++i) {
        SentryState& s = s_.sentries[i];
        SentryInternal& si = sentryInternal_[i];

        s.hitFlash = std::max(s.hitFlash - DT / 0.12f, 0.0f);
        s.muzzleFlash = std::max(s.muzzleFlash - DT / 0.06f, 0.0f);

        if (s.deployFraction < 1.0f) {
            s.deployFraction = std::min(s.deployFraction + DT / std::max(tk.sentryDeployDuration, 0.05f), 1.0f);
            s.laserOn = false;
            s.targetPlayer = -1;
            continue;
        }

        const Vec3 muzzle = s.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f};

        // Choose target: priority target after drone destruction ALWAYS has absolute priority!
        int chosen = -1;
        Vec3 chosenPoint{};
        float chosenDist = tk.sentryRange + 1.0f;

        if (s.prioActive && s.prioPlayerId >= 0) {
            Vec3 bp{};
            bool ok = false;
            playerData(s.prioPlayerId, &bp, &ok);
            if (ok) {
                const float d = length(bp - muzzle);
                if (d <= tk.sentryRange && lineOfSightClear(muzzle, bp)) {
                    chosen = s.prioPlayerId;
                    chosenPoint = bp;
                    chosenDist = d;
                }
            }
        }
        if (chosen < 0) {
            const int maxP = coopActive_ ? MAX_COOP_PLAYERS : 1;
            bool chosenEmp = false;
            for (int p = 0; p < maxP; ++p) {
                Vec3 bp{};
                bool ok = false;
                playerData(p, &bp, &ok);
                if (!ok) continue;
                const float d = length(bp - muzzle);
                if (d > tk.sentryRange) continue;
                const bool hasEmp = playerHasEmp(p);
                if (chosen >= 0) {
                    if (chosenEmp && !hasEmp) continue;
                    if (chosenEmp == hasEmp && d >= chosenDist) continue;
                }
                if (!lineOfSightClear(muzzle, bp)) continue;
                chosen = p;
                chosenPoint = bp;
                chosenDist = d;
                chosenEmp = hasEmp;
            }
        }

        if (chosen < 0) {
            s.laserOn = false;
            s.targetPlayer = -1;
            si.lockTimer = 0.0f;
            si.targetAnnounced = false;
            si.lastTarget = -1;
            s.pitch = approach(s.pitch, 0.0f, 1.5f * DT);
            continue;
        }

        const bool isPrioLock = s.prioActive && chosen == s.prioPlayerId;
        if (si.lastTarget != chosen || !si.targetAnnounced) {
            si.lastTarget = chosen;
            si.targetAnnounced = true;
            si.lockTimer = 0.0f;
            emit(EventKind::SentryLock, muzzle);
            events_.back().value = isPrioLock ? 1 : 0;
            events_.back().player = static_cast<std::int8_t>(chosen);
        }

        s.targetPlayer = chosen;
        const Vec3 toTarget = chosenPoint - muzzle;
        const float targetYaw = std::atan2(toTarget.x, toTarget.z);
        const float flatL = std::max(length(horizontal(toTarget)), 0.05f);
        const float targetPitch = std::clamp(std::atan2(toTarget.y, flatL), -0.75f, 0.75f);
        const bool targetEmp = playerHasEmp(chosen);
        const float turn =
            degToRad(tk.sentryTurnSpeed * (isPrioLock ? 1.5f : (targetEmp ? 1.35f : 1.0f))) * DT;
        const float yawDiff = angleDiff(s.yaw, targetYaw);
        s.yaw += std::clamp(yawDiff, -turn, turn);
        s.pitch = approach(s.pitch, targetPitch, turn);

        // Red targeting laser points along the current turret direction (up to wall or target).
        const Vec3 beamDir = lookDirection(s.yaw, s.pitch);
        const RayHit wall = physics_.raycast(muzzle, beamDir, tk.sentryRange);
        const float laserDist = wall.hit ? std::min(wall.distance, chosenDist) : chosenDist;
        const bool laserAligned =
            std::fabs(angleDiff(s.yaw, targetYaw)) < 0.04f && std::fabs(s.pitch - targetPitch) < 0.05f;
        s.laserOn = true;
        s.laserEnd = laserAligned ? chosenPoint : (muzzle + beamDir * laserDist);

        if (std::fabs(yawDiff) > 0.22f) continue;

        si.lockTimer += DT;
        float lockFactor = 1.0f;
        if (isPrioLock) lockFactor = std::min(lockFactor, tk.sentryPrioFactor);
        if (targetEmp) lockFactor = std::min(lockFactor, tk.empSentryFactor);
        const float lockTime = tk.sentryLockTime * lockFactor;
        if (si.lockTimer < lockTime) continue;

        si.shotTimer -= DT;
        if (si.shotTimer <= 0.0f) {
            si.shotTimer = 60.0f / std::max(tk.sentryFireRate, 30.0f);
            const PlayerContextScope ctx(*this, chosen);
            const PlayerState& ps = s_.player;
            if (!ps.dead && !ps.downed && !ps.bledOut) {
                float chance = lerp(tk.sentryHitClose, tk.sentryHitDistant,
                                   std::clamp((chosenDist - 4.0f) / std::max(tk.sentryRange - 4.0f, 1.0f), 0.0f, 1.0f));
                if (isPrioLock) chance = std::min(chance * 1.2f, 0.85f);
                const float speed = length(horizontal(ps.moving));
                if (speed > 1.15f * std::max(values_->player.walkSpeed, 0.1f)) chance *= 0.65f;
                const bool hits = rng_.unit() < chance;
                Vec3 end = chosenPoint;
                if (hits) {
                    const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemySentry, EnemyType::Technician});
                    damagePlayer(tk.sentryDamage * damageFactor, s.pos);
                } else {
                    const Vec3 dir = normalized(chosenPoint - muzzle);
                    const Vec3 side = normalized(cross(dir, Vec3{0.0f, 1.0f, 0.0f}));
                    const float dev = rng_.range(0.4f, 1.1f) * (rng_.nextInt(2) == 0 ? 1.0f : -1.0f);
                    const Vec3 r = normalized(chosenPoint + side * dev - muzzle);
                    const RayHit w = physics_.raycast(muzzle, r, 120.0f);
                    end = w.hit ? w.pos : muzzle + r * 120.0f;
                }
                s.muzzleFlash = 1.0f;
                s_.tracers.push_back({muzzle, end, 0.0f, false});
                emit(EventKind::SentryShot, muzzle);
                events_.back().direction = normalized(end - muzzle);
                events_.back().player = -1;
            }
        }
    }

    updateSentryAggroStatus();
}

float Game::rayHitsSentry(Vec3 start, Vec3 dir, float maxDist, int* index) const {
    float best = -1.0f;
    *index = -1;
    for (std::size_t i = 0; i < s_.sentries.size(); ++i) {
        const SentryState& s = s_.sentries[i];
        const Vec3 center = s.pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f};
        const float along = dot(center - start, dir);
        if (along < -1.0f || along > maxDist + 1.0f || length(center - (start + dir * along)) > 1.2f) continue;
        const float d = rayHitsBox(start, dir, sentryTransform(s));
        if (d >= 0.0f && d <= maxDist && (best < 0.0f || d < best)) {
            best = d;
            *index = static_cast<int>(i);
        }
    }
    return best;
}

void Game::damageSentry(std::size_t index, float damage, Vec3 pos, Vec3 dir) {
    if (index >= s_.sentries.size() || damage <= 0.0f) return;
    SentryState& s = s_.sentries[index];
    const float hcFactor = s_.waves.hardcore ? values_->hardcore.playerDamageFactor : 1.0f;
    s.health -= damage * hcFactor;
    s.hitFlash = 1.0f;

    s_.hud.hitmarker = 1.0f;
    s_.hud.hitmarkerHead = false;
    s_.hud.hitmarkerArmor = true;
    emitImpact(EventKind::Impact, pos, {}, dir, 0.8f, 0.0f);

    if (s.health <= 0.0f) {
        const Vec3 explPos = s.pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f};
        s_.hud.hitmarkerKill = true;
        s_.explosions.push_back({explPos, 2.2f, 0.0f});
        emit(EventKind::DroneExplosion, explPos, 2.2f);
        events_.back().value = -1; // -1 = Sentry destruction (no drone aggro)
        events_.back().player = -1;
        s_.sentries.erase(s_.sentries.begin() + static_cast<std::ptrdiff_t>(index));
        if (index < sentryInternal_.size()) {
            sentryInternal_.erase(sentryInternal_.begin() + static_cast<std::ptrdiff_t>(index));
        }
        updateSentryAggroStatus();
    } else {
        s_.hud.hitmarkerKill = false;
    }
}

// ---------------------------------------------------------------------------
// Player Special Weapon M2 Flamethrower (WeaponClass::Flamethrower)
// ---------------------------------------------------------------------------

void Game::fireFlamethrower(Vec3 start, Vec3 dir, float offset) {
    const WeaponValues& w = weapon_;
    const float maxRange = std::max(w.rangeMin, 6.0f);
    const float fullRange = std::clamp(w.rangeFull, 0.5f, maxRange);
    const RayHit wall = physics_.raycast(start, dir, maxRange);
    const float beamDist = wall.hit ? wall.distance : maxRange;
    const Vec3 end = start + dir * beamDist;

    const float burnSec = std::max(16.0f, w.burnDamagePerSec);
    const float burnDur = std::max(3.5f, w.burnDuration);

    // 1. Direct heat damage + afterburn to all enemies in the flame cone.
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        const SoldierState& g = s_.soldiers[i];
        if (!g.alive) continue;
        const Vec3 chest = g.figure.pos + Vec3{0.0f, 1.05f, 0.0f};
        const Vec3 diff = chest - start;
        const float along = dot(diff, dir);
        if (along < 0.25f || along > beamDist + 0.55f) continue;
        const float perp = length(diff - dir * along);
        const float coneRadius = 0.45f + 0.065f * along;
        if (perp > coneRadius) continue;

        const float d = std::max(length(diff), 0.1f);
        const RayHit los = physics_.raycast(start, diff * (1.0f / d), d);
        if (los.hit && los.distance < d - 0.30f) continue;

        float falloff = 1.0f;
        if (d >= maxRange) falloff = w.minDamageFactor;
        else if (d > fullRange) {
            falloff = lerp(1.0f, w.minDamageFactor, (d - fullRange) / std::max(maxRange - fullRange, 0.1f));
        }
        const bool armored = g.type == EnemyType::Armored || g.type == EnemyType::Juggernaut ||
                             g.type == EnemyType::Shieldbearer || g.type == EnemyType::Pyro ||
                             g.type == EnemyType::CommanderVex;
        const float protection = armored ? w.armoredDamageFactor : w.unarmoredDamageFactor;
        const float dmg = w.damage * falloff * protection;
        if (dmg > 0.0f) {
            p_.hitInShot = true;
            damageSoldier(i, dmg, static_cast<int>(BodyPartKind::Chest), chest, dir * (BULLET_IMPULSE * 0.25f),
                          HitKind::Bullet, false);
            if (s_.soldiers[i].alive) {
                soldiers_[i].burnRem = std::max(soldiers_[i].burnRem, burnDur);
                soldiers_[i].burnDamage = std::max(soldiers_[i].burnDamage, burnSec);
                soldiers_[i].burnSource = source_;
                soldiers_[i].burnPlayer = activePlayer_;
                s_.soldiers[i].burning = soldiers_[i].burnRem;
            }
        }
    }
    // 1b. Hardcore co-op Friendly Fire: teammates in the flame cone take heat damage.
    if (isFriendlyFireActive()) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            if (p == activePlayer_ || !isPlayerTargetable(p)) continue;
            const Vec3 chest = slots_[static_cast<std::size_t>(p)].player.pos + Vec3{0.0f, 1.05f, 0.0f};
            const Vec3 diff = chest - start;
            const float along = dot(diff, dir);
            if (along < 0.25f || along > beamDist + 0.55f) continue;
            const float perp = length(diff - dir * along);
            const float coneRadius = 0.45f + 0.065f * along;
            if (perp > coneRadius) continue;

            const float d = std::max(length(diff), 0.1f);
            const RayHit los = physics_.raycast(start, diff * (1.0f / d), d);
            if (los.hit && los.distance < d - 0.30f) continue;

            float falloff = 1.0f;
            if (d >= maxRange) falloff = w.minDamageFactor;
            else if (d > fullRange) {
                falloff = lerp(1.0f, w.minDamageFactor, (d - fullRange) / std::max(maxRange - fullRange, 0.1f));
            }
            const float dmg = w.damage * falloff;
            if (dmg > 0.0f) {
                damageTeammateFriendlyFire(p, dmg, start, chest, false);
            }
        }
    }

    // 2. Heat / damage Sentry Guns & red barrels in the flame jet.
    for (std::size_t si = 0; si < s_.sentries.size();) {
        const Vec3 center = s_.sentries[si].pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f};
        const Vec3 diff = center - start;
        const float along = dot(diff, dir);
        if (along >= 0.25f && along <= beamDist + 0.5f &&
            length(diff - dir * along) <= 0.50f + 0.06f * along) {
            const float d = std::max(length(diff), 0.1f);
            const RayHit los = physics_.raycast(start, diff * (1.0f / d), d);
            if (!los.hit || los.distance >= d - 0.25f) {
                const std::size_t before = s_.sentries.size();
                p_.hitInShot = true;
                damageSentry(si, w.damage * w.armoredDamageFactor, center, dir);
                if (s_.sentries.size() < before) continue;
            }
        }
        ++si;
    }
    for (std::size_t fi = 0; fi < s_.barrels.size(); ++fi) {
        if (!s_.barrels[fi].standing) continue;
        const Vec3 center = s_.barrels[fi].pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f};
        const Vec3 diff = center - start;
        const float along = dot(diff, dir);
        if (along >= 0.25f && along <= beamDist + 0.5f &&
            length(diff - dir * along) <= 0.50f + 0.06f * along) {
            damageBarrel(fi, w.damage);
        }
    }

    // 3. Burning fire patch at impact point (throttled every ~0.35s, faster for napalm gel kit).
    if (p_.flameZoneCooldown <= 0.0f) {
        p_.flameZoneCooldown = w.fireZone ? 0.24f : 0.35f;
        Vec3 patchPos = wall.hit ? (end - dir * 0.25f) : (start + dir * std::min(fullRange * 0.85f, beamDist));
        const RayHit ground = physics_.raycast(patchPos + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.5f);
        if (ground.hit) patchPos = ground.pos;
        else patchPos.y = s_.player.pos.y;
        const float radius = std::max(w.explosionRadius, 1.4f);
        spawnFireZoneWithValues(patchPos, static_cast<std::int8_t>(activePlayer_), radius, burnDur, burnSec);
    }

    // 4. Flame jet event (VFX for 3rd-person/co-op & player jet).
    emit(EventKind::PyroFlame, start + dir * 0.65f, beamDist, offset);
    events_.back().direction = dir;
    events_.back().value = static_cast<int>(WeaponClass::Flamethrower);
}

} // namespace milly
