// Enemy specialists in wave mode: Juggernaut, Infiltrator, Grenadier,
// Sniper, Bomber, and Shieldbearer.
#include "core/game.h"

#include "core/game_enemies_internal.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace milly {

using namespace game_helpers;
using namespace enemy_internal;

namespace {

bool getActiveStructurePad(const Map& map, const FortressWorldState& fw, int padId,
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

Vec3 padAimCenter(Vec3 padPos, StructureKind kind) {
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

bool padLosClear(const Physics& phys, Vec3 from, Vec3 padPos, StructureKind kind) {
    const Vec3 to = padAimCenter(padPos, kind);
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 0.05f) return true;
    const RayHit wall = phys.raycast(from, d * (1.0f / l), l);
    const float margin = kind == StructureKind::SteelBarricade ? 1.75f : 0.55f;
    return !(wall.hit && wall.distance < l - margin);
}

Vec3 padStandoff(const Navigation& nav, Vec3 enemyPos, Vec3 padPos, float standoff) {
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

constexpr int SPEC_SECTOR_BASE_OFFSET = 64;

struct SpecSiegeTarget {
    bool isBase = false;
    int id = -1; // padId (0..22) or sectorId (0..3)
    Vec3 pos{};
    StructureKind kind = StructureKind::None;
};

bool resolveSpecSiegeTarget(const Map& map, const FortressWorldState& fw, int targetId, SpecSiegeTarget& out,
                            Vec3 fromPos) {
    if (targetId >= SPEC_SECTOR_BASE_OFFSET && targetId < SPEC_SECTOR_BASE_OFFSET + FORTRESS_BASE_COUNT) {
        if (fw.baseDestroyed) return false;
        const int sid = targetId - SPEC_SECTOR_BASE_OFFSET;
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
    if (getActiveStructurePad(map, fw, targetId, padPos, pad, fromPos)) {
        out = {false, targetId, padPos, pad->kind};
        return true;
    }
    return false;
}

Vec3 siegeAimCenter(const SpecSiegeTarget& t) {
    return t.isBase ? (t.pos + Vec3{0.0f, 1.25f, 0.0f}) : padAimCenter(t.pos, t.kind);
}

bool siegeLosClear(const Physics& phys, Vec3 from, const SpecSiegeTarget& t) {
    const Vec3 to = siegeAimCenter(t);
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 0.05f) return true;
    const RayHit wall = phys.raycast(from, d * (1.0f / l), l);
    const float margin = t.isBase ? 1.55f : (t.kind == StructureKind::SteelBarricade ? 1.75f : 0.55f);
    return !(wall.hit && wall.distance < l - margin);
}

Vec3 baseStandoff(const Navigation& nav, Vec3 enemyPos, Vec3 basePos, float standoff) {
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

// --- Juggernaut: advances slowly toward the player and lays down LMG fire ---

void Game::thinkJuggernaut(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    const Vec3 pos = s_.soldiers[index].figure.pos;
    if (intern.targetKind == EnemyTargetKind::Structure) {
        SpecSiegeTarget st{};
        if (resolveSpecSiegeTarget(map_, s_.fortress, intern.targetPadId, st, pos)) {
            Navigation& n = navForSoldier(index);
            const float flatDist = horizontalDistance(pos, st.pos);
            if (!st.isBase && st.kind == StructureKind::SteelBarricade) {
                if (flatDist <= 2.25f) {
                    if (intern.agent >= 0) n.stopAgent(intern.agent);
                } else {
                    setMoveTarget(index, padStandoff(n, pos, st.pos, 1.8f), false);
                }
                intern.aiTimer = 0.30f;
                return;
            }
            const bool los = (st.isBase && flatDist <= 3.0f) ||
                             (siegeLosClear(physics_, enemyEye(index), st) &&
                              !smokeBetween(enemyEye(index), siegeAimCenter(st)));
            const float maxHold = st.isBase ? std::min(values_->juggernaut.combatDistance + 2.0f, 12.0f)
                                            : (values_->juggernaut.combatDistance + 4.0f);
            if (st.isBase && flatDist <= 2.65f) {
                if (intern.agent >= 0) n.stopAgent(intern.agent);
            } else if (!los || flatDist > maxHold) {
                setMoveTarget(index, st.isBase ? baseStandoff(n, pos, st.pos, 2.3f) : st.pos, false);
            } else if (intern.agent >= 0) {
                n.stopAgent(intern.agent);
            }
            intern.aiTimer = 0.45f;
            return;
        }
    }
    const float d = horizontalDistance(pos, intern.lastPos);
    if (!intern.sees || d > values_->juggernaut.combatDistance) setMoveTarget(index, intern.lastPos, false);
    else stopEnemy(index);
    intern.aiTimer = 0.6f;
}

// Sustained fire in long, relentless bursts from the rotary minigun.
// Before each burst the barrel spins up audibly and visibly (spinup); in between are two windows
// to engage: cooling the glowing barrels (short) and reloading the belt (long).
// f.aim cleanly communicates state to rendering (including over co-op snapshots):
//   ~0.25 = reloading, ~0.45 = cooling, ~0.50 = advancing, 0.60..0.90 = minigun spinup, 1.0 = sustained fire.
void Game::fightJuggernaut(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const JuggernautValues& j = values_->juggernaut;
    f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
    // Cooling and reloading continue even if he cannot currently see the player.
    intern.pause = std::max(intern.pause - DT, 0.0f);
    if (intern.reload > 0.0f) {
        intern.reload -= DT;
        if (intern.reload <= 0.0f) {
            intern.reload = 0.0f;
            intern.belt = j.belt;
        }
    }
    if (intern.reload > 0.0f) {
        intern.aimTimer = 0.0f;
        f.aim = approach(f.aim, 0.25f, 3.0f * DT);
        return;
    }

    // Operation Fortress (M4/M5): Juggernaut stomps/shreds blocking barricades, Heavy/Defense turrets & Sector Bases.
    if (intern.targetKind == EnemyTargetKind::Structure) {
        SpecSiegeTarget st{};
        if (resolveSpecSiegeTarget(map_, s_.fortress, intern.targetPadId, st, f.pos)) {
            const bool isBarricade = !st.isBase && st.kind == StructureKind::SteelBarricade;
            const Vec3 aimPt = siegeAimCenter(st);
            const float flatDist = horizontalDistance(f.pos, st.pos);
            const float aimDist = length(aimPt - enemyEye(index));
            const bool los = (isBarricade && flatDist <= 2.8f) ||
                             (st.isBase && flatDist <= 3.0f) ||
                             (siegeLosClear(physics_, enemyEye(index), st) &&
                              !smokeBetween(enemyEye(index), aimPt));
            intern.knifeCooldown = std::max(intern.knifeCooldown - DT, 0.0f);
            const float stopDist = st.isBase ? 2.60f : (isBarricade ? 2.20f : 0.0f);
            if (stopDist > 0.0f && flatDist <= stopDist && intern.agent >= 0 && navForSoldier(index).isMoving(intern.agent)) {
                navForSoldier(index).stopAgent(intern.agent);
            }
            if (intern.pause > 0.0f) {
                intern.aimTimer = 0.0f;
                f.aim = approach(f.aim, 0.45f, 3.0f * DT);
                if (los && !enemyBlinded(index)) turnEnemyToward(index, st.pos, j.turnSpeed);
                return;
            }
            if (!los || enemyBlinded(index) || aimDist > j.range) {
                intern.aimTimer = std::max(intern.aimTimer - 1.5f * DT, 0.0f);
                f.aim = approach(f.aim, 0.50f, 3.0f * DT);
                return;
            }
            if (!turnEnemyToward(index, st.pos, j.turnSpeed)) {
                intern.aimTimer = std::max(intern.aimTimer - 1.2f * DT, 0.0f);
                f.aim = approach(f.aim, 0.52f, 3.0f * DT);
                return;
            }
            if (intern.reaction > 0.0f) {
                intern.reaction -= DT;
                f.aim = approach(f.aim, 0.55f, 4.0f * DT);
                return;
            }
            const float hcFactor = s_.waves.hardcore ? values_->hardcore.enemyDamageFactor : 1.0f;
            auto applyDamage = [&](float amount) -> bool {
                const float baseDmgScale =
                    map_.fortress ? std::clamp(values_->fortress.hordeEnemyBaseDmgScale, 0.1f, 2.0f) : 1.0f;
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
                    moveToContact(index, goal, false);
                }
            };
            // Heavy Juggernaut stomp smashing blocking barricades or Sector Bases at close range.
            const float stompReach = st.isBase ? 3.20f : 2.65f;
            if ((isBarricade || st.isBase) && flatDist <= stompReach && intern.knifeCooldown <= 0.0f) {
                intern.knifeCooldown = 1.6f;
                emit(EventKind::EnemyStepHeavy, f.pos, 1.4f);
                if (applyDamage(65.0f * hcFactor)) {
                    onDestroyed();
                    return;
                }
            }
            if (intern.aimTimer < j.spinup) {
                intern.aimTimer += DT;
                const float spinFrac = j.spinup > 0.001f ? std::clamp(intern.aimTimer / j.spinup, 0.0f, 1.0f) : 1.0f;
                f.aim = 0.60f + 0.30f * spinFrac;
                if (intern.aimTimer < j.spinup) return;
            }
            f.aim = 1.0f;
            intern.shotTimer -= DT;
            while (intern.shotTimer <= 0.0f) {
                const float offset = std::clamp(intern.shotTimer + DT, 0.0f, DT);
                const FigurePose pose = computePose(f);
                const Vec3 muzzle =
                    transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
                const Vec3 dir = normalized(aimPt - muzzle);
                emitImpact(EventKind::Impact, aimPt, dir * -1.0f, dir, 0.85f, offset);
                s_.tracers.push_back({muzzle, aimPt, 0.0f, false});
                emit(EventKind::EnemyLmg, muzzle, 1.0f, offset);
                const bool destroyed = applyDamage(j.damage * 1.35f * hcFactor);
                intern.shotTimer += 60.0f / std::max(j.fireRate, 10.0f);
                if (destroyed) {
                    onDestroyed();
                    break;
                }
                if (--intern.belt <= 0) {
                    intern.reload = j.reload;
                    intern.inBurst = 0;
                    intern.aimTimer = 0.0f;
                    intern.shotTimer = 0.0f;
                    break;
                }
                if (++intern.inBurst >= j.burstCount) {
                    intern.inBurst = 0;
                    intern.pause = j.cooldown * rng_.range(0.85f, 1.2f);
                    intern.aimTimer = 0.0f;
                    intern.shotTimer = 0.0f;
                    break;
                }
            }
            return;
        }
    }

    if (intern.pause > 0.0f) {
        intern.aimTimer = 0.0f;
        f.aim = approach(f.aim, 0.45f, 3.0f * DT);
        if (intern.sees && !enemyBlinded(index) && !s_.player.dead && !s_.player.downed &&
            !s_.player.bledOut) {
            turnEnemyToward(index, s_.player.pos, j.turnSpeed);
        }
        return;
    }
    if (!intern.sees || enemyBlinded(index) || distance > j.range || s_.player.dead || s_.player.downed ||
        s_.player.bledOut) {
        intern.aimTimer = std::max(intern.aimTimer - 1.5f * DT, 0.0f);
        f.aim = approach(f.aim, 0.50f, 3.0f * DT);
        return;
    }
    // Turns sluggishly: circling around him briefly takes you out of the line of fire.
    if (!turnEnemyToward(index, s_.player.pos, j.turnSpeed)) {
        intern.aimTimer = std::max(intern.aimTimer - 1.2f * DT, 0.0f);
        f.aim = approach(f.aim, 0.52f, 3.0f * DT);
        return;
    }
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        f.aim = approach(f.aim, 0.55f, 4.0f * DT);
        return;
    }
    // Audible and visible rotary minigun spinup before firing.
    if (intern.aimTimer < j.spinup) {
        intern.aimTimer += DT;
        const float spinFrac = j.spinup > 0.001f ? std::clamp(intern.aimTimer / j.spinup, 0.0f, 1.0f) : 1.0f;
        f.aim = 0.60f + 0.30f * spinFrac;
        if (intern.aimTimer < j.spinup) return;
    }
    f.aim = 1.0f;
    intern.shotTimer -= DT;
    while (intern.shotTimer <= 0.0f && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
        enemyShoots(index, std::clamp(intern.shotTimer + DT, 0.0f, DT));
        intern.shotTimer += 60.0f / j.fireRate;
        if (--intern.belt <= 0) {
            intern.reload = j.reload;
            intern.inBurst = 0;
            intern.aimTimer = 0.0f;
            intern.shotTimer = 0.0f;
            break;
        }
        if (++intern.inBurst >= j.burstCount) {
            intern.inBurst = 0;
            intern.pause = j.cooldown * rng_.range(0.85f, 1.2f);
            intern.aimTimer = 0.0f;
            intern.shotTimer = 0.0f;
            break;
        }
    }
}

// --- Infiltrator: very fast and silent, flanks behind view cone, tactical smoke, zigzag sprint, SMG & knife ---

bool Game::infiltratorThrowsSmoke(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const InfiltratorValues& in = values_->infiltrator;
    if (intern.smokeUsed || enemiesStandStill_ || !g.alive || intern.empDisruptTimer > 0.0f) return false;
    if (s_.player.dead || s_.player.downed || s_.player.bledOut) return false;
    if (coopActive_ && activePlayer_ >= 0 && !isPlayerTargetable(activePlayer_)) return false;
    if (in.smokeDuration <= 0.0f || in.smokeRadius <= 0.0f) return false;
    const Vec3 pos = g.figure.pos;
    const Vec3 toPlayer = normalized(horizontal(s_.player.pos - pos));
    const Vec3 smokePos = pos + toPlayer * 1.2f + Vec3{0.0f, 0.25f, 0.0f};
    SmokeCloud cloud;
    cloud.pos = smokePos;
    cloud.duration = in.smokeDuration;
    cloud.radius = in.smokeRadius;
    cloud.age = std::min(values_->smoke.buildup * 0.45f, in.smokeDuration * 0.1f);
    s_.smoke.push_back(cloud);
    emit(EventKind::SmokeStart, smokePos);
    intern.smokeUsed = true;
    intern.flankSide = -intern.flankSide; // immediately break out to the opposite flank
    intern.smokeRetreatRem = 3.2f;
    intern.aiTimer = 0.0f;
    g.throwRatio = 1.0f;
    return true;
}

void Game::thinkInfiltrator(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    const InfiltratorValues& in = values_->infiltrator;
    const PlayerState& p = s_.player;
    const Vec3 pos = s_.soldiers[index].figure.pos;
    const float d = horizontalDistance(pos, intern.lastPos);
    const Vec3 playerFwd{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
    const Vec3 playerBack{-playerFwd.x, 0.0f, -playerFwd.z};
    const Vec3 playerSide{-playerFwd.z, 0.0f, playerFwd.x};
    const Vec3 fromPlayer = normalized(horizontal(pos - p.pos));
    const float inFront = length(fromPlayer) > 0.1f ? dot(fromPlayer, playerFwd) : 1.0f;

    // Spotted frontally at medium/long range: pop tactical smoke once and break out to the opposite side.
    if (!intern.smokeUsed && intern.sees && inFront > 0.72f && d >= 8.0f && d <= 26.0f) {
        infiltratorThrowsSmoke(index);
    }

    // Close enough (<= flankMaxTime) or player is elevated on a container/platform: rush directly & climb up.
    const bool diffHeight = std::fabs(pos.y - intern.lastPos.y) > 1.0f;
    if (d <= in.flankMaxTime || (diffHeight && d <= 14.0f) || in.flankDistance <= 0.0f) {
        if (d > 0.75f * in.knifeRange || diffHeight || !intern.sees) setMoveTarget(index, intern.lastPos, true);
        else stopEnemy(index);
        intern.aiTimer = 0.25f;
        return;
    }

    // True rear flanking based on the player's current view direction:
    // In front of player -> break sharply sideways out of view; to the side -> curve behind;
    // already behind player -> close in directly from behind.
    auto flankWish = [&](float side) {
        if (inFront > 0.20f || intern.smokeRetreatRem > 0.0f) {
            const float width = intern.smokeRetreatRem > 0.0f ? in.flankDistance * 1.1f : in.flankDistance;
            return intern.lastPos + playerSide * (side * width) + playerBack * 3.5f;
        }
        if (inFront >= -0.35f) {
            const float sideRem = std::clamp((d - in.flankMaxTime) / std::max(in.flankDistance, 1.0f), 0.25f, 0.75f);
            return intern.lastPos + playerBack * std::clamp(d * 0.45f, 3.0f, 5.5f) +
                   playerSide * (side * in.flankDistance * sideRem);
        }
        return intern.lastPos + playerBack * std::min(1.4f, 0.3f * d);
    };

    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    auto pointClearOfDowned = [&](Vec3 pt) {
        return !state.hasIsolated() || state.nearIsolatedDowned(pt, DOWNED_ANTI_CAMP_RADIUS) < 0;
    };

    Vec3 baseTarget = intern.lastPos;
    if (const auto pt = nav_.nearestPoint(flankWish(intern.flankSide), 4.0f); pt && pointClearOfDowned(*pt)) {
        baseTarget = *pt;
    } else if (const auto opp = nav_.nearestPoint(flankWish(-intern.flankSide), 4.0f);
               opp && pointClearOfDowned(*opp)) {
        intern.flankSide = -intern.flankSide;
        baseTarget = *opp;
    }

    // Deterministic evasive jukes (zigzag) while sprinting, cleanly on the navmesh.
    if (in.zigzagWidth > 0.0f && d > in.knifeRange + 1.5f && d < 28.0f) {
        const Vec3 toTarget = horizontal(baseTarget - pos);
        const float dist = length(toTarget);
        if (dist > 3.0f) {
            const Vec3 fwd = toTarget * (1.0f / dist);
            const Vec3 side{-fwd.z, 0.0f, fwd.x};
            const float strength = (inFront > 0.25f || intern.alert > 0.0f) ? 1.0f : 0.65f;
            const float step = std::min(dist * 0.7f, 6.5f);
            auto tryJuke = [&](float s) -> std::optional<Vec3> {
                const Vec3 leg = pos + fwd * step + side * (s * in.zigzagWidth * strength);
                const auto pt = nav_.nearestPoint(leg, 2.0f);
                if (pt && pointClearOfDowned(*pt) && nav_.isLineClear(pos, *pt)) return pt;
                return std::nullopt;
            };
            if (const auto juke = tryJuke(intern.jukeSide)) {
                setMoveTarget(index, *juke, true);
                intern.aiTimer = 0.28f;
                return;
            }
            if (const auto oppJuke = tryJuke(-intern.jukeSide)) {
                intern.jukeSide = -intern.jukeSide;
                setMoveTarget(index, *oppJuke, true);
                intern.aiTimer = 0.28f;
                return;
            }
        }
    }

    setMoveTarget(index, baseTarget, true);
    intern.aiTimer = 0.35f;
}

void Game::fightInfiltrator(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const InfiltratorValues& in = values_->infiltrator;
    const PlayerState& p = s_.player;
    f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
    intern.knifeCooldown = std::max(intern.knifeCooldown - DT, 0.0f);
    intern.smokeRetreatRem = std::max(intern.smokeRetreatRem - DT, 0.0f);
    if (p.dead || p.downed || p.bledOut) {
        intern.knifeTimer = -1.0f;
        f.aim = approach(f.aim, 0.0f, 3.0f * DT);
        return;
    }
    f.aim = approach(f.aim, 1.0f, 5.0f * DT);
    intern.jukeTimer -= DT;
    if (intern.jukeTimer <= 0.0f) {
        intern.jukeSide = -intern.jukeSide;
        intern.jukeTimer = in.zigzagInterval * rng_.range(0.85f, 1.20f);
        intern.aiTimer = std::min(intern.aiTimer, 0.05f);
    }
    const float nearDist = length(f.pos - p.pos);
    const bool sameHeight = std::fabs(f.pos.y - p.pos.y) < 1.5f;

    // Stab in progress: wind up first (visible), then hit if player is still in range.
    // From behind (+-knifeBackstabAngle behind player's back): heavy backstab!
    if (intern.knifeTimer >= 0.0f) {
        intern.knifeTimer += DT;
        turnEnemyToward(index, p.pos, values_->soldier.turnSpeed);
        if (intern.knifeTimer >= in.knifeWindup) {
            intern.knifeTimer = -1.0f;
            intern.knifeCooldown = in.knifePause;
            const bool hits = !p.dead && !p.downed && !p.bledOut && sameHeight && nearDist < in.knifeRange + 0.6f;
            emit(EventKind::EnemyKnife, f.pos + Vec3{0.0f, 1.2f, 0.0f});
            events_.back().value = hits ? 1 : 0;
            if (hits) {
                float sf = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                               ? values_->waveRisk.noRegenDamageFactor
                               : 1.0f;
                if (s_.waves.hardcore) sf *= values_->hardcore.enemyDamageFactor;
                const Vec3 playerFwd{std::sin(p.yaw), 0.0f, std::cos(p.yaw)};
                const Vec3 diff = horizontal(f.pos - p.pos);
                const float diffL = length(diff);
                const bool fromBehind = diffL > 0.05f &&
                                        dot(diff * (1.0f / diffL), Vec3{-playerFwd.x, 0.0f, -playerFwd.z}) >=
                                            std::cos(degToRad(in.knifeBackstabAngle));
                const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyMelee, EnemyType::Infiltrator});
                damagePlayer((fromBehind ? in.knifeBackstabDamage : in.knifeDamage) * sf, f.pos);
                if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
                    intern.lastThreatened[static_cast<std::size_t>(activePlayer_)] = 0.0f;
                    if (s_.player.downed) {
                        intern.sees = false;
                        intern.aiTimer = 0.0f;
                    }
                }
            }
        }
        return;
    }
    if (!intern.sees || enemyBlinded(index)) return;
    if (!turnEnemyToward(index, p.pos, values_->soldier.turnSpeed)) return;
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        return;
    }
    if (sameHeight && nearDist < in.knifeRange && intern.knifeCooldown <= 0.0f) {
        intern.knifeTimer = 0.0f;
        g.throwRatio = 1.0f; // visible windup (grenade throw arm motion)
        return;
    }
    // Short bursts from the suppressed SMG, even while moving.
    if (distance > in.range) return;
    if (intern.pause > 0.0f) {
        intern.pause -= DT;
        return;
    }
    intern.shotTimer -= DT;
    while (intern.shotTimer <= 0.0f && !p.dead && !p.downed && !p.bledOut) {
        enemyShoots(index, std::clamp(intern.shotTimer + DT, 0.0f, DT));
        intern.shotTimer += 60.0f / in.fireRate;
        if (++intern.inBurst >= in.burstCount) {
            intern.inBurst = 0;
            intern.pause = in.burstPause * rng_.range(0.8f, 1.3f);
            intern.shotTimer = 0.0f;
            break;
        }
    }
}

// --- Grenadier: direct-fire heavy grenadier (requires clear line of sight; advances around walls) ---

void Game::thinkGrenadier(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    const GrenadierValues& gr = values_->grenadier;
    const Vec3 pos = s_.soldiers[index].figure.pos;
    intern.aiTimer = rng_.range(0.65f, 1.05f);
    intern.retreating = false;

    if (intern.targetKind == EnemyTargetKind::Structure) {
        SpecSiegeTarget st{};
        if (resolveSpecSiegeTarget(map_, s_.fortress, intern.targetPadId, st, pos)) {
            Navigation& n = navForSoldier(index);
            const float d = horizontalDistance(pos, st.pos);
            const bool isBarricade = !st.isBase && st.kind == StructureKind::SteelBarricade;
            const Vec3 eEye = enemyEye(index);
            const bool los = (isBarricade && d <= 2.8f) ||
                             (siegeLosClear(physics_, eEye, st) && !smokeBetween(eEye, siegeAimCenter(st)));
            if (isBarricade && d <= 3.5f) {
                if (d <= 2.25f) {
                    if (intern.agent >= 0) n.stopAgent(intern.agent);
                } else {
                    setMoveTarget(index, padStandoff(n, pos, st.pos, 1.8f), true);
                }
                intern.aiTimer = 0.35f;
                return;
            }
            const float minRange = isBarricade ? 1.4f : std::min(gr.rangeMin, 3.5f);
            if (!los || d > gr.rangeMax - 3.0f || intern.noLineOfFire >= 2.0f) {
                intern.noLineOfFire = 0.0f;
                const Vec3 dest = isBarricade ? padStandoff(n, pos, st.pos, 1.8f)
                                              : (st.isBase ? baseStandoff(n, pos, st.pos, 2.5f) : st.pos);
                setMoveTarget(index, dest, true);
                intern.aiTimer = 0.45f;
                return;
            }
            if (!isBarricade && d < minRange) {
                setMoveTarget(index,
                              st.isBase ? baseStandoff(n, pos, st.pos, minRange + 2.0f)
                                        : padStandoff(n, pos, st.pos, minRange + 2.0f),
                              true);
                intern.aiTimer = 0.45f;
                return;
            }
            if (intern.agent >= 0) n.stopAgent(intern.agent);
            intern.aiTimer = 0.55f;
            return;
        }
    }

    const float d = horizontalDistance(pos, intern.lastPos);
    if (intern.sees && d < gr.rangeMin + 2.0f) {
        // Too close for the grenade launcher while visible: gain distance.
        intern.retreating = backAway(index, 9.0f);
        if (!intern.retreating) stopEnemy(index);
        return;
    }
    // No direct line of sight, too far away, or flat trajectory blocked by cover: actively advance along NavMesh.
    if (!intern.sees || d > gr.rangeMax - 4.0f || intern.noLineOfFire >= 2.0f) {
        intern.noLineOfFire = 0.0f;
        setMoveTarget(index, intern.lastPos, true);
        intern.aiTimer = rng_.range(0.45f, 0.70f);
        return;
    }
    stopEnemy(index); // direct LOS and in range: stand and fire (fightGrenadier)
}

void Game::fightGrenadier(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const GrenadierValues& gr = values_->grenadier;
    f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f);
    const float speed = length(horizontal(intern.vel));

    // Operation Fortress (M4/M5): Grenadier fires direct-LOS grenades at active turret/barricade pads & Sector Bases.
    if (intern.targetKind == EnemyTargetKind::Structure) {
        SpecSiegeTarget st{};
        if (resolveSpecSiegeTarget(map_, s_.fortress, intern.targetPadId, st, f.pos)) {
            const bool isBarricade = !st.isBase && st.kind == StructureKind::SteelBarricade;
            const float d = horizontalDistance(f.pos, st.pos);
            const Vec3 eEye = enemyEye(index);
            const bool los = (isBarricade && d <= 2.8f) ||
                             (siegeLosClear(physics_, eEye, st) && !smokeBetween(eEye, siegeAimCenter(st)));
            if (isBarricade && d <= 2.20f && intern.agent >= 0 && navForSoldier(index).isMoving(intern.agent)) {
                navForSoldier(index).stopAgent(intern.agent);
            }
            if (!los && intern.agent >= 0 && !navForSoldier(index).isMoving(intern.agent)) {
                intern.aiTimer = std::min(intern.aiTimer, 0.10f);
            }
            const bool ready = los && !intern.retreating && speed <= 1.5f && !enemyBlinded(index);
            f.aim = approach(f.aim, ready && intern.pause <= 0.0f ? 1.0f : 0.3f, 4.0f * DT);
            if (!ready) {
                intern.aimTimer = 0.0f;
                return;
            }
            if (!turnEnemyToward(index, st.pos, values_->soldier.turnSpeed)) return;
            if (intern.reaction > 0.0f) {
                intern.reaction -= DT;
                return;
            }
            if (intern.pause > 0.0f) return;
            const float minRange = isBarricade ? 1.4f : std::min(gr.rangeMin, 3.5f);
            if (d < minRange || d > gr.rangeMax) {
                intern.aimTimer = 0.0f;
                return;
            }
            intern.aimTimer += DT;
            if (intern.aimTimer < gr.aimTime) return;
            intern.aimTimer = 0.0f;
            if (!enemyFiresGrenade(index, st.pos)) {
                intern.pause = 0.65f;
                intern.noLineOfFire += 1.0f;
                if (intern.noLineOfFire >= 2.0f) intern.aiTimer = std::min(intern.aiTimer, 0.10f);
                return;
            }
            intern.noLineOfFire = 0.0f;
            intern.pause = gr.pause * rng_.range(0.85f, 1.15f);
            return;
        }
    }

    // Direct-fire only: require live line of sight to the player (never lob blindly over walls/cover).
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    const bool targetOnDowned = state.hasIsolated() && state.nearIsolatedDowned(intern.lastPos, DOWNED_COVER_MIN) >= 0;
    if (!intern.sees && intern.agent >= 0 && !navForSoldier(index).isMoving(intern.agent)) {
        intern.aiTimer = std::min(intern.aiTimer, 0.10f);
    }
    const bool ready = intern.sees && !targetOnDowned && !intern.retreating && speed <= 1.5f && !enemyBlinded(index) &&
                       !s_.player.dead && !s_.player.downed && !s_.player.bledOut;
    // Aiming is visible: raises the grenade launcher shortly before firing.
    f.aim = approach(f.aim, ready && intern.pause <= 0.0f ? 1.0f : 0.3f, 4.0f * DT);
    if (!ready) {
        intern.aimTimer = 0.0f;
        return;
    }
    const Vec3 targetPos = intern.lastPos;
    if (!turnEnemyToward(index, targetPos, values_->soldier.turnSpeed)) return;
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        return;
    }
    if (intern.pause > 0.0f) return;
    const float d = horizontalDistance(f.pos, targetPos);
    if (d < gr.rangeMin || d > gr.rangeMax) {
        intern.aimTimer = 0.0f;
        return;
    }
    intern.aimTimer += DT;
    if (intern.aimTimer < gr.aimTime) return;
    intern.aimTimer = 0.0f;
    if (!enemyFiresGrenade(index, targetPos)) {
        intern.pause = 0.75f; // direct trajectory blocked: advance/reposition (thinkGrenadier)
        intern.noLineOfFire += 1.0f;
        if (intern.noLineOfFire >= 2.0f) intern.aiTimer = std::min(intern.aiTimer, 0.10f);
        return;
    }
    intern.noLineOfFire = 0.0f;
    intern.pause = gr.pause * rng_.range(0.9f, 1.25f);
    // After firing, take a few steps sideways so they don't stand rooted to the spot.
    if (const auto spot = nav_.randomPoint(f.pos, 5.0f, rng_);
        spot && (!state.hasIsolated() || state.nearIsolatedDowned(*spot, DOWNED_STOP_MIN) < 0)) {
        setMoveTarget(index, *spot, false);
        intern.aiTimer = std::max(intern.aiTimer, 2.0f);
    }
}

bool Game::enemyFiresGrenade(std::size_t index, Vec3 targetPos) {
    const SoldierState& g = s_.soldiers[index];
    const GrenadierValues& gr = values_->grenadier;
    const FigurePose pose = computePose(g.figure);
    const Vec3 start = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
    const Vec3 eEye = enemyEye(index);
    // Does not aim precisely; walking, sprinting, sliding, or jumping makes you harder to hit.
    const bool targetingStructure = soldiers_[index].targetKind == EnemyTargetKind::Structure;
    SpecSiegeTarget siegeTarget{};
    bool closeBarricade = false;
    // Direct line-of-sight requirement: never fire blindly over walls or solid cover.
    if (targetingStructure) {
        if (!resolveSpecSiegeTarget(map_, s_.fortress, soldiers_[index].targetPadId, siegeTarget, g.figure.pos)) return false;
        closeBarricade = !siegeTarget.isBase && siegeTarget.kind == StructureKind::SteelBarricade &&
                         horizontalDistance(g.figure.pos, siegeTarget.pos) <= 2.8f;
        const Vec3 aimPt = siegeAimCenter(siegeTarget);
        const bool directLos = closeBarricade ||
                               ((siegeLosClear(physics_, eEye, siegeTarget) ||
                                 siegeLosClear(physics_, start, siegeTarget)) &&
                                !smokeBetween(eEye, aimPt));
        if (!directLos) return false;
    } else {
        const Vec3 pChest = targetPos + Vec3{0.0f, 0.9f, 0.0f};
        const Vec3 pHead = targetPos + Vec3{0.0f, 1.55f, 0.0f};
        const bool directLos = lineOfSightClear(eEye, pChest) || lineOfSightClear(eEye, pHead) ||
                               lineOfSightClear(start, pChest) || lineOfSightClear(start, pHead);
        if (!directLos) return false;
    }

    float spread = gr.spread;
    if (targetingStructure) {
        spread = gr.spread * 0.45f;
    } else {
        const float playerSpeed = length(horizontal(s_.player.moving));
        const float walkBase = std::max(values_->player.walkSpeed, 0.1f);
        float spreadFactor = 1.0f;
        if (s_.player.sliding || !s_.player.onGround) spreadFactor = 2.0f;
        else if (playerSpeed > 1.15f * walkBase) spreadFactor = 1.8f;
        else if (playerSpeed > 0.5f * walkBase) spreadFactor = 1.35f;
        spread = gr.spread * spreadFactor;
    }
    const Vec3 target = targetPos + Vec3{rng_.range(-spread, spread), 0.1f, rng_.range(-spread, spread)};
    const Vec3 flat = horizontal(target - start);
    const float dist = length(flat);
    if (dist < (targetingStructure ? 1.35f : 2.0f)) return false;
    const Vec3 fwd = flat * (1.0f / dist);
    const float height = target.y - start.y;
    const float v = gr.speed, grav = gr.gravity;
    // Direct flat trajectory only (no high-angle mortar lobbing over walls/cover).
    const float underRoot = v * v * v * v - grav * (grav * dist * dist + 2.0f * height * v * v);
    if (underRoot < 0.0f) return false; // too far away
    const float root = std::sqrt(underRoot);
    auto velFor = [&](float angle) { return fwd * (v * std::cos(angle)) + Vec3{0.0f, v * std::sin(angle), 0.0f}; };
    // Verify the flat arc is unobstructed and that the landing point has clear sight to the actual target.
    const Vec3 targetChest = targetPos + Vec3{0.0f, 0.85f, 0.0f};
    auto impactReachesTarget = [&](Vec3 impact) {
        if (targetingStructure) {
            return closeBarricade || siegeLosClear(physics_, impact, siegeTarget);
        }
        const Vec3 toTarget = targetChest - impact;
        const float farDist = length(toTarget);
        if (farDist < 0.3f) return true;
        const RayHit cover = physics_.raycast(impact, toTarget * (1.0f / farDist), farDist);
        return !(cover.hit && cover.distance < farDist - 0.3f);
    };
    auto arcClear = [&](float angle) {
        const Vec3 vel = velFor(angle);
        const float duration = dist / std::max(v * std::cos(angle), 0.1f);
        Vec3 p = start;
        for (int i = 1; i <= 12; ++i) {
            const float t = duration * static_cast<float>(i) / 12.0f;
            const Vec3 q = start + vel * t + Vec3{0.0f, -0.5f * grav * t * t, 0.0f};
            const Vec3 seg = q - p;
            const float l = length(seg);
            if (l > 1.0e-4f) {
                const Vec3 flight = seg * (1.0f / l);
                const RayHit wall = physics_.raycast(p, flight, l);
                if (wall.hit) {
                    const Vec3 impact = wall.pos - flight * 0.15f;
                    if (targetingStructure) {
                        const float hitTol = siegeTarget.isBase ? 2.15f : 1.85f;
                        return length(wall.pos - targetPos) <= hitTol && impactReachesTarget(impact);
                    }
                    if (length(wall.pos - targetPos) > 0.6f * gr.radius) return false;
                    return impactReachesTarget(impact);
                }
            }
            p = q;
        }
        return impactReachesTarget(target + Vec3{0.0f, 0.25f, 0.0f});
    };
    const float angle = std::atan((v * v - root) / (grav * dist));
    if (!arcClear(angle)) return false;
    Grenade grenade;
    grenade.pos = start;
    grenade.vel = velFor(angle);
    grenade.kind = GRENADE_LAUNCHER;
    grenade.fromEnemy = true;
    grenade.owner = -1;
    grenade.ownerEnemy = EnemyType::Grenadier;
    grenade.damage = gr.damage * (s_.waves.hardcore ? values_->hardcore.enemyDamageFactor : 1.0f);
    grenade.radius = gr.radius;
    grenade.gravity = gr.gravity;
    grenade.selfDamageFactor = 1.0f;
    s_.grenades.push_back(grenade);
    emit(EventKind::EnemyGrenadeLauncher, start);
    return true;
}

// --- Sniper: lurks from afar, aims (scope glints), then fires once ---

// Never chases the player and never enters a building (Ammar, 25.11.2026: "don't rush in", "stay at
// range and snipe from afar"). In all three states (Search, Investigate, Combat) they seek an outdoor
// position at least holdDistance away, ideally with sightlines to where they suspect the player is.
// If no better spot is found, they stay put and search again next time.

bool Game::inBuilding(Vec3 pos) const {
    for (const Building& bld : map_.buildings) {
        if (bld.contains(pos)) return true;
    }
    return false;
}

bool Game::inBuildingWithMargin(Vec3 pos, float margin) const {
    for (const Building& bld : map_.buildings) {
        if (pos.x >= bld.x0 - margin && pos.x <= bld.x1 + margin && pos.z >= bld.z0 - margin && pos.z <= bld.z1 + margin) {
            return true;
        }
    }
    return false;
}

// Checks whether only penetrable light cover (wooden crates, cable drums, or very thin partitions <= 16 cm)
// lies between `from` and `to` up to the allowed total thickness — no thick concrete walls, containers, or smoke.
bool Game::sniperPenetrationClear(Vec3 from, Vec3 to, PenetrationInfo* info) const {
    if (info) *info = {};
    const SniperValues& sn = values_->sniperEnemy;
    if (sn.penetrationFactor <= 0.0f || sn.penetrationThickness <= 0.0f) return false;
    if (smokeBetween(from, to)) return false;
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 0.05f) return false;
    const Vec3 dir = d * (1.0f / l);
    float distAlong = 0.0f;
    float totalThickness = 0.0f;
    bool throughWall = false;
    PenetrationInfo result;
    for (int round = 0; round < 3; ++round) {
        const float rest = l - distAlong;
        if (rest <= 0.15f) break;
        const RayHit wall = physics_.raycast(from + dir * distAlong, dir, rest);
        if (!wall.hit || distAlong + wall.distance >= l - 0.15f) {
            if (info) *info = result;
            return throughWall;
        }
        const float hitDist = distAlong + wall.distance;
        float tIn = 0.0f, tOut = 0.0f;
        const int blockIdx = findBlock(from, dir, hitDist, &tIn, &tOut);
        if (blockIdx < 0) return false;
        const Block& b = map_.blocks[static_cast<std::size_t>(blockIdx)];
        const float thickness = std::max(0.0f, tOut - tIn);
        const bool lightCrate = b.kind == BlockKind::Crate;
        const bool thinPartition = (b.kind == BlockKind::Wall || b.kind == BlockKind::Metal) && thickness <= 0.16f;
        if ((!lightCrate && !thinPartition) || thickness <= 0.0f || totalThickness + thickness > sn.penetrationThickness) {
            return false;
        }
        if (!throughWall) {
            result.entryPos = wall.pos;
            result.entryNormal = wall.normal;
        }
        result.exitPos = from + dir * tOut;
        totalThickness += thickness;
        result.thickness = totalThickness;
        result.throughWall = true;
        throughWall = true;
        distAlong = tOut + 0.01f;
    }
    if (throughWall && distAlong < l - 0.15f) {
        const RayHit wall = physics_.raycast(from + dir * distAlong, dir, l - distAlong);
        if (wall.hit && distAlong + wall.distance < l - 0.15f) return false;
    }
    if (info) *info = result;
    return throughWall;
}

// Outdoors, outside spawn gates, and far enough from both the suspected spot and the player.
bool Game::sniperSpotValid(Vec3 spot, Vec3 around) const {
    const float keep = values_->sniperEnemy.holdDistance;
    if (inBuilding(spot) || inSpawn(spot) || horizontalDistance(spot, around) < keep ||
        horizontalDistance(spot, s_.player.pos) < keep) {
        return false;
    }
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    if (state.hasIsolated() && state.nearIsolatedDowned(spot, DOWNED_COVER_MIN) >= 0) return false;
    return true;
}

// How well can `around` be seen from this spot? 5: chest or head there is clearly visible.
// Otherwise 0 to 4: how many points 4 m beside it are visible (e.g. through a door or window into a building).
int Game::sniperSightScore(Vec3 spot, Vec3 around) const {
    const Vec3 eyePos = spot + Vec3{0.0f, SOLDIER_EYE_HEIGHT, 0.0f};
    if (lineOfSightClear(eyePos, around + Vec3{0.0f, 1.1f, 0.0f}) || lineOfSightClear(eyePos, around + Vec3{0.0f, 1.6f, 0.0f})) return 5;
    int level = 0;
    const Vec3 beside[4] = {{4.0f, 1.3f, 0.0f}, {-4.0f, 1.3f, 0.0f}, {0.0f, 1.3f, 4.0f}, {0.0f, 1.3f, -4.0f}};
    for (const Vec3& v : beside) level += lineOfSightClear(eyePos, around + v) ? 1 : 0;
    return level;
}

bool Game::sniperVantageOccupied(std::size_t index, Vec3 spot) const {
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        if (i == index || !s_.soldiers[i].alive || soldiers_[i].free) continue;
        if (s_.soldiers[i].type != EnemyType::Sniper) continue;
        if (horizontalDistance(s_.soldiers[i].figure.pos, spot) < 2.5f &&
            std::fabs(s_.soldiers[i].figure.pos.y - spot.y) < 1.2f) {
            return true;
        }
        if (soldiers_[i].hasVantage && horizontalDistance(soldiers_[i].vantage, spot) < 2.5f &&
            std::fabs(soldiers_[i].vantage.y - spot.y) < 1.2f) {
            return true;
        }
    }
    return false;
}

float Game::sniperVantageScore(std::size_t index, Vec3 spot, Vec3 around, float pathLength, int* levelOut) const {
    const int level = sniperSightScore(spot, around);
    if (levelOut) *levelOut = level;
    float score = static_cast<float>(level) * 30.0f;
    // Strongly prefer elevated vantage points (container roofs, pipe bridge, loading ramp, platforms)
    // when they offer a line of fire over low cover.
    if (spot.y >= 0.85f && level >= 1) {
        const float height = std::min(spot.y, 6.5f);
        score += level >= 5 ? (48.0f + 4.0f * height) : (20.0f + 2.5f * height);
    }
    score -= 0.70f * pathLength;
    const float dist = horizontalDistance(spot, around);
    if (dist > 55.0f) score -= 0.5f * (dist - 55.0f);
    // Slightly prefer lateral flanking around containers/cover.
    const Vec3 pos = s_.soldiers[index].figure.pos;
    const Vec3 oldDir = normalized(horizontal(pos - around));
    const Vec3 newDir = normalized(horizontal(spot - around));
    if (length(oldDir) > 0.1f && length(newDir) > 0.1f && pathLength > 1.0f) {
        const float side = 1.0f - std::clamp(dot(oldDir, newDir), -1.0f, 1.0f);
        score += 10.0f * std::min(side, 1.0f);
    }
    return score;
}

bool Game::sniperPathAllowed(const std::vector<Vec3>& path, bool fromBuilding, float neverCloser, float* lengthOut) const {
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    const bool avoidDowned =
        state.hasIsolated() && !path.empty() && state.nearIsolatedDowned(path.front(), DOWNED_ANTI_CAMP_RADIUS) < 0;
    float sum = 0.0f;
    for (std::size_t e = 1; e < path.size(); ++e) {
        const Vec3 from = path[e - 1], to = path[e];
        const float l = length(to - from);
        const int pieces = std::max(1, static_cast<int>(std::ceil(l / 0.75f)));
        for (int s = 1; s <= pieces; ++s) {
            const Vec3 p = from + (to - from) * (static_cast<float>(s) / static_cast<float>(pieces));
            if (horizontalDistance(p, s_.player.pos) < neverCloser) return false;
            if (avoidDowned && state.nearIsolatedDowned(p, 6.5f) >= 0) return false;
            // Anyone who (exceptionally) is already inside a building is allowed to walk out.
            if (!fromBuilding && inBuilding(p)) return false;
        }
        sum += l;
    }
    *lengthOut = sum;
    return true;
}

void Game::findSniperVantage(std::size_t index, Vec3 around, bool forceSwitch) {
    SoldierInternal& intern = soldiers_[index];
    const SniperValues& sn = values_->sniperEnemy;
    const Vec3 pos = s_.soldiers[index].figure.pos;
    // Already heading to a position that is still valid and promises sight: keep moving.
    if (intern.hasVantage && sniperSpotValid(intern.vantage, around) &&
        horizontalDistance(intern.vantage, around) <= sn.sightRange - 4.0f &&
        (sniperSightScore(intern.vantage, around) >= 1 || intern.vantage.y >= 0.85f)) {
        return;
    }
    intern.hasVantage = false;
    // How good is the current spot? -1: too close or inside a building (must leave).
    // With forceSwitch (in combat without sight for a while despite current position): don't stare at the
    // empty last spot, actively flank to a new angle or high ground!
    const bool hereGood = sniperSpotValid(pos, around);
    int hereLevel = -1;
    const float hereScore =
        (hereGood && !forceSwitch) ? sniperVantageScore(index, pos, around, 0.0f, &hereLevel) : -1.0e9f;
    // Already on high ground with direct sight (and no need to switch): stay there and lurk!
    if (hereGood && !forceSwitch && hereLevel >= 5 && pos.y >= 0.85f) {
        nav_.stopAgent(intern.agent);
        return;
    }

    const float ringInner = sn.holdDistance + 1.0f;
    const float ringOuter = std::max(ringInner + 6.0f, std::min(0.65f * sn.sightRange, sn.holdDistance + 28.0f));
    // On the way there, never get closer to the player than holdDistance. If already closer, don't get
    // closer than now (2 m leeway to turn around). And never walk through a building.
    const float neverCloser = std::min(horizontalDistance(pos, s_.player.pos) - 2.0f, sn.holdDistance);
    const bool amInside = inBuilding(pos);
    const float maxSight = sn.sightRange - 4.0f;

    float bestScore = (hereGood && !forceSwitch) ? hereScore + 12.0f : -1.0e9f;
    std::vector<Vec3> bestPath;

    const float minDistNew = forceSwitch ? 6.0f : 2.0f;
    auto checkCandidate = [&](Vec3 spot) {
        if (!sniperSpotValid(spot, around)) return;
        if (horizontalDistance(spot, around) > maxSight) return;
        if (horizontalDistance(spot, pos) < minDistNew && std::fabs(spot.y - pos.y) < 0.7f) return;
        if (sniperVantageOccupied(index, spot)) return;
        // Cheap upper bound (straight line <= path length) before running pathfinding.
        int level = 0;
        const float upperBound = sniperVantageScore(index, spot, around, length(spot - pos), &level);
        if (upperBound <= bestScore && ((hereGood && !forceSwitch) || !bestPath.empty())) return;
        float pathLen = 0.0f;
        std::vector<Vec3> path = nav_.findPath(pos, spot, !amInside); // only outdoor paths around buildings
        if (path.size() < 2 || !sniperPathAllowed(path, amInside, neverCloser, &pathLen)) return;
        const float score = sniperVantageScore(index, spot, around, pathLen, &level);
        if (hereGood && !forceSwitch && score <= bestScore) return;
        if ((!hereGood || forceSwitch) && !bestPath.empty() && score <= bestScore) return;
        bestScore = score;
        bestPath = std::move(path);
    };

    // 1. Check reachable elevated vantage points first (high ground over cover).
    for (const Vec3& high : sniperVantages_) checkCandidate(high);

    // 2. Targeted lateral flank angles relative to the current sightline (around containers & cover).
    const float baseAngle = yawTo(around, pos);
    const float flanks[8] = {0.45f, -0.45f, 0.90f, -0.90f, 1.35f, -1.35f, 1.85f, -1.85f};
    for (int k = 0; k < 8; ++k) {
        const float angle = baseAngle + flanks[k];
        const float r = std::clamp(ringInner + ((k & 1) == 0 ? 2.5f : 10.0f), ringInner, ringOuter);
        const auto spot = nav_.nearestPoint({around.x + std::sin(angle) * r, 0.0f, around.z + std::cos(angle) * r}, 3.0f);
        if (spot) checkCandidate(*spot);
    }

    // 3. Random ring points for broad coverage across the whole map.
    for (int attempt = 0; attempt < 12; ++attempt) {
        const float angle = rng_.range(0.0f, 2.0f * PI);
        const float r = rng_.range(ringInner, ringOuter);
        const auto spot = nav_.nearestPoint({around.x + std::sin(angle) * r, pos.y, around.z + std::cos(angle) * r}, 3.0f);
        if (spot) checkCandidate(*spot);
    }

    if (bestPath.empty() && inSpawn(pos)) {
        // Sniper should never stay in spawn (Ammar, 25.11.2026): find a reachable outdoor spot at range.
        for (int attempt = 0; attempt < 12; ++attempt) {
            const auto spot = scatterOnMap(true);
            if (!spot || horizontalDistance(*spot, s_.player.pos) < sn.holdDistance) continue;
            float pathLen = 0.0f;
            std::vector<Vec3> path = nav_.findPath(pos, *spot, !amInside);
            if (path.size() < 2 || !sniperPathAllowed(path, amInside, neverCloser, &pathLen)) continue;
            bestPath = std::move(path);
            break;
        }
    }
    if (bestPath.empty()) {
        nav_.stopAgent(intern.agent); // nothing better found: stay here, search again next time
        return;
    }
    // In combat and when relocating, they run; otherwise walk. Follows the verified path corner by corner
    // (followSniperPath): otherwise the nav library picks its own path to a distant goal, which might pass
    // closer to the player than the verified one.
    intern.vantage = bestPath.back();
    intern.vantagePath = std::move(bestPath);
    intern.pathStep = 1;
    setMoveTarget(index, intern.vantagePath[1], intern.ai == Ai::Combat || !hereGood);
    intern.hasVantage = !enemiesStandStill_ && !enemyBlinded(index);
    if (intern.hasVantage) intern.cornerHoldRem = 0.0f;
}

void Game::followSniperPath(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    if (!intern.hasVantage) return;
    if (intern.pathStep >= intern.vantagePath.size() || enemiesStandStill_ || enemyBlinded(index)) {
        intern.hasVantage = false;
        return;
    }
    const bool last = intern.pathStep + 1 >= intern.vantagePath.size();
    const Vec3 pos = s_.soldiers[index].figure.pos;
    const Vec3 corner = intern.vantagePath[intern.pathStep];
    // At the corner: just before it (so they don't brake at every corner) or unable to progress.
    // On stairs and ramps also check height difference so they only switch to the next corner at the top.
    const bool arrived = !nav_.isMoving(intern.agent) ||
                         (!last && horizontalDistance(pos, corner) < 1.5f && std::fabs(pos.y - corner.y) < 1.0f);
    if (!arrived) return;
    if (last) {
        intern.hasVantage = false; // arrived
        return;
    }
    ++intern.pathStep;
    setMoveTarget(index, intern.vantagePath[intern.pathStep], intern.urgent);
    intern.hasVantage = true;
}

void Game::thinkSniper(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    const SniperValues& sn = values_->sniperEnemy;
    const Vec3 pos = s_.soldiers[index].figure.pos;
    intern.retreating = false;
    if (intern.ai == Ai::Search) {
        // Like the others, occasionally learns roughly where the player is via radio.
        if (!nav_.isMoving(intern.agent) && rng_.unit() < 0.3f) {
            if (const auto center = nav_.randomPoint(s_.player.pos, values_->perception.searchRadius, rng_)) {
                intern.searchCenter = *center;
            } else if (const auto spread = scatterOnMap(true)) {
                intern.searchCenter = *spread;
            }
        }
        findSniperVantage(index, intern.searchCenter);
        intern.aiTimer = rng_.range(1.8f, 2.8f);
        return;
    }
    if (intern.ai == Ai::Investigate) {
        intern.aiTimer = 1.8f;
        if (!nav_.isMoving(intern.agent)) {
            intern.investigateRem -= intern.aiTimer;
            if (intern.investigateRem <= 0.0f) {
                intern.ai = Ai::Search;
                intern.searchCenter = intern.lastPos;
            }
        }
        findSniperVantage(index, intern.lastPos);
        return;
    }
    // --- Combat ---
    intern.aiTimer = 0.4f;
    const bool stillClimbing = intern.hasVantage && intern.vantage.y >= 0.85f && pos.y < intern.vantage.y - 0.45f;
    if (intern.sees) {
        // If the player gets too close, back off; if currently mantling onto high ground,
        // finish the last steps cleanly to the top instead of stopping mid-stairs.
        if (horizontalDistance(pos, intern.lastPos) < sn.fleeDistance && backAway(index, 12.0f)) {
            intern.retreating = true;
            intern.cornerHoldRem = 0.0f;
            intern.aiTimer = 1.4f;
            return;
        }
        if (!stillClimbing) stopEnemy(index);
        return;
    }
    // Lurks for a long time (at least 30 s). Afterward leaves combat, but does not run to investigate —
    // keeps searching from outdoors.
    const float forget =
        std::max({values_->soldier.forgetDelay + 3.0f, values_->enemyGrenade.hiddenDelay + 4.0f, 30.0f});
    if (intern.withoutSight > forget) {
        intern.ai = Ai::Investigate;
        intern.investigateRem = values_->behavior.searchAfterContact;
        intern.aiTimer = 0.0f;
        return;
    }
    if (intern.withoutSight < sn.repositionTime) {
        stopEnemy(index); // briefly hold the angle in case the player peeks again
        intern.aiTimer = std::clamp(sn.repositionTime - intern.withoutSight, 0.08f, 0.35f);
        return;
    }
    // Seek a new position (preferring high ground or lateral flank) — even if the old empty spot
    // was still visible because the player ducked into cover behind it.
    findSniperVantage(index, intern.lastPos, true);
    intern.aiTimer = 1.2f;
}

// Outside combat an enemy only sees forward. When the Sniper stands and waits, they look toward where
// they suspect the player is; otherwise they would never spot them from their perch.
void Game::sniperLooksAtSpot(std::size_t index) {
    const SoldierInternal& intern = soldiers_[index];
    const Vec3 spot = intern.ai == Ai::Search ? intern.searchCenter : intern.lastPos;
    if (length(horizontal(intern.vel)) > 0.3f) return; // while walking, faces movement direction
    if (horizontalDistance(s_.soldiers[index].figure.pos, spot) < 2.0f) return;
    turnEnemyToward(index, spot, values_->soldier.turnSpeed);
}

void Game::fightSniper(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const SniperValues& sn = values_->sniperEnemy;
    f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f); // cycling bolt
    const float speed = length(horizontal(intern.vel));
    const bool able = !intern.retreating && !enemyBlinded(index) && !s_.player.dead &&
                      !s_.player.downed && !s_.player.bledOut;
    const bool stillClimbing = intern.hasVantage && intern.vantage.y >= 0.85f && f.pos.y < intern.vantage.y - 0.45f;
    const bool canAim = intern.sees && able && !stillClimbing;
    // If they see the player, stop and aim (unless mantling the last steps onto high ground).
    if (canAim && speed > 0.3f) stopEnemy(index);

    // Penetration through light cover: if the player ducks behind a wooden crate or thin partition
    // right after line-of-sight contact (within cornerHold window and near last seen point), the Sniper
    // tracks and penetrates the cover.
    bool canPenetrate = false;
    if (!intern.sees && able && intern.pause <= 0.0f && speed <= 1.5f && !intern.hasVantage &&
        intern.cornerHoldRem > 0.0f && intern.sinceDirectSight <= sn.cornerHold && distance <= sn.sightRange &&
        horizontalDistance(s_.player.pos, intern.lastSightPos) <= 3.5f) {
        const Vec3 eEye = enemyEye(index);
        const Vec3 chest = s_.player.pos + Vec3{0.0f, s_.player.eyeHeight * 0.6f, 0.0f};
        canPenetrate = sniperPenetrationClear(eEye, chest) || sniperPenetrationClear(eEye, eye());
    }

    const bool aimingDirect = canAim && speed <= 1.5f && intern.pause <= 0.0f;
    if (aimingDirect) intern.cornerHoldRem = sn.cornerHold;

    // Corner-Hold: on brief loss of sight, Sniper keeps aiming and aim progress for `cornerHold`
    // seconds on the last edge; repositioning, cycling bolt, or getting hit clears the hold immediately.
    const bool movingOrPause = intern.pause > 0.0f || speed > 1.5f || intern.hasVantage || !able;
    if (movingOrPause) intern.cornerHoldRem = 0.0f;
    const bool holdingCorner = !aimingDirect && !movingOrPause && intern.cornerHoldRem > 0.0f;
    if (holdingCorner) intern.cornerHoldRem = std::max(intern.cornerHoldRem - DT, 0.0f);

    const bool aiming = aimingDirect || canPenetrate || holdingCorner;
    // While aiming the scope glints (rendered from around 0.8): the warning before the shot.
    // While cycling bolt or moving, the rifle is lowered so nothing glints.
    f.aim = approach(f.aim, aiming ? 1.0f : 0.3f, (aiming ? 4.0f : 3.0f) * DT);

    if (!aimingDirect && !canPenetrate) {
        if (holdingCorner) {
            turnEnemyToward(index, intern.lastSightPos, values_->soldier.turnSpeed);
            // Aim progress is preserved (with a short reaction buffer so they engage immediately on re-peek).
            intern.aimTimer = std::min(intern.aimTimer, std::max(0.0f, sn.aimTime - 0.15f));
        } else {
            intern.aimTimer = std::max(intern.aimTimer - 2.0f * DT, 0.0f);
        }
        return;
    }

    if (!turnEnemyToward(index, s_.player.pos, values_->soldier.turnSpeed)) return;
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        return;
    }
    if (f.aim < 0.9f) return;
    intern.aimTimer += DT;
    // Very close: aims faster (a hasty shot).
    const float needed = sn.aimTime * (distance < sn.fleeDistance ? 0.6f : 1.0f);
    if (intern.aimTimer < needed) return;
    intern.aimTimer = 0.0f;
    intern.cornerHoldRem = 0.0f;
    intern.pause = sn.boltTime * rng_.range(0.9f, 1.2f);
    enemyShoots(index, 0.0f);
}

// --- Bomber: charges screaming with raised arms and explodes near the player ---

void Game::thinkBomber(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    intern.aiTimer = 0.25f;
    if (intern.targetKind == EnemyTargetKind::Structure) {
        SpecSiegeTarget st{};
        const Vec3 pos = s_.soldiers[index].figure.pos;
        if (resolveSpecSiegeTarget(map_, s_.fortress, intern.targetPadId, st, pos)) {
            const Vec3 dest = st.isBase
                                  ? baseStandoff(navForSoldier(index), pos, st.pos, 2.1f)
                                  : (st.kind == StructureKind::SteelBarricade
                                         ? padStandoff(navForSoldier(index), pos, st.pos, 1.55f)
                                         : st.pos);
            setMoveTarget(index, dest, true);
            intern.aiTimer = 0.20f;
            return;
        }
    }
    setMoveTarget(index, intern.lastPos, true);
}

void Game::detonateBomber(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    if (!g.alive) return;

    const Vec3 explPos = g.figure.pos + Vec3{0.0f, 1.0f * g.figure.scale, 0.0f};
    const BomberValues& b = values_->bomber;
    const Vec3 impulse{0.0f, 5.5f, 0.0f};

    g.health = 0.0f;
    g.alive = false;
    g.burning = 0.0f;
    g.corpseAge = 0.0f;
    intern.burnRem = 0.0f;
    intern.combat = false;
    if (noCorpsePhysics_) {
        g.corpse = false;
        intern.corpse = 0;
        emit(EventKind::EnemyDied, g.figure.pos, g.figure.yaw, g.figure.crouch);
        events_.back().direction = impulse;
        events_.back().normal = intern.vel;
        events_.back().value = (static_cast<int>(g.type) & 0xF) | ((static_cast<int>(BodyPartKind::Chest) & 0xFF) << 4);
        events_.back().player = -1;
    } else {
        g.corpse = true;
        intern.corpse = physics_.createRagdoll(computePose(g.figure), intern.vel, static_cast<int>(BodyPartKind::Chest), impulse);
        physics_.readRagdoll(intern.corpse, g.parts);
    }
    if (map_.waves) {
        intern.respawn = 12.0f;
        navForSoldier(index).removeAgent(intern.agent);
        intern.agent = -1;
        if (intern.cover >= 0) covers_[static_cast<std::size_t>(intern.cover)].occupied = -1;
        intern.cover = -1;
        g.blinded = 0.0f;
        s_.waves.left = std::max(s_.waves.left - 1, 0);
    }

    const DamageSource prev = source_;
    source_ = {KillSource::Other, -1};
    // Spares other enemies (like enemy grenades), but deals full damage to nearby players.
    const float hcFactor = s_.waves.hardcore ? values_->hardcore.enemyDamageFactor : 1.0f;
    const float blastRadius = g.mini ? (b.radius * 0.65f) : b.radius;
    const float blastDamage = (g.mini ? (b.damage * 0.30f) : b.damage) * hcFactor;
    {
        const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyBomber, EnemyType::Bomber, -1, false, g.mini});
        explode(explPos, blastRadius, blastDamage, 1.0f, true);
    }
    // Operation Fortress (M4/M5): Bomber deals massive 3x structure damage to pads and 2.5x damage to Sector Bases!
    if (map_.waves && !pvpActive_ && !map_.pads.empty()) {
        const std::size_t padCount = std::min<std::size_t>(map_.pads.size(), FORTRESS_PAD_COUNT);
        const float structRadius = std::max(blastRadius, 3.8f);
        for (std::size_t pid = 0; pid < padCount; ++pid) {
            const FortressPadState& pad = s_.fortress.pads[pid];
            if (!pad.active() || pad.hp <= 0.0f) continue;
            const PadDef& pd = map_.pads[pid];
            const Vec3 padCenter =
                padAimCenter(fortressPadTargetPos(pd.pos, pd.sectorId, pd.padType, explPos), pad.kind);
            const float d = length(padCenter - explPos);
            if (d > structRadius) continue;
            const float falloff =
                d <= 2.6f ? 1.0f : std::clamp(1.0f - (d - 2.6f) / std::max(structRadius - 2.6f, 0.5f), 0.30f, 1.0f);
            damageFortressPad(static_cast<int>(pid), blastDamage * falloff, /*isBomber=*/true);
        }
    }
    if (map_.waves && !pvpActive_ && !s_.fortress.baseDestroyed) {
        const float baseDmgScale =
            map_.fortress ? std::clamp(values_->fortress.hordeEnemyBaseDmgScale, 0.1f, 2.0f) : 1.0f;
        const float baseRadius = std::max(blastRadius, 4.2f);
        auto hitBaseBomber = [&](int bid) {
            if (!isFortressBaseActive(bid)) return;
            const Vec3 baseCenter = fortressBasePos(bid) + Vec3{0.0f, 1.25f, 0.0f};
            const float d = length(baseCenter - explPos);
            if (d > baseRadius) return;
            const float falloff =
                d <= 3.0f ? 1.0f : std::clamp(1.0f - (d - 3.0f) / std::max(baseRadius - 3.0f, 0.5f), 0.35f, 1.0f);
            damageSectorBase(bid, blastDamage * falloff * baseDmgScale, /*isBomber=*/true);
        };
        hitBaseBomber(FORTRESS_MAIN_BASE_ID);
        const std::size_t secCount = std::min<std::size_t>(map_.sectors.size(), FORTRESS_SECTOR_COUNT);
        for (std::size_t sid = 0; !s_.fortress.baseDestroyed && sid < secCount; ++sid) {
            hitBaseBomber(static_cast<int>(sid));
        }
    }
    source_ = prev;
}

void Game::fightBomber(std::size_t index, float distance) {
    (void)distance;
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const BomberValues& b = values_->bomber;
    const PlayerState& p = s_.player;

    // Raise arms during charge (aim -> 1) and never crouch.
    f.aim = approach(f.aim, 1.0f, 6.0f * DT);
    f.crouch = approach(f.crouch, 0.0f, 5.0f * DT);
    intern.shoutTimer = std::max(intern.shoutTimer - DT, 0.0f);

    const float nearDist = length(f.pos - p.pos);
    const bool sameHeight = std::fabs(f.pos.y - p.pos.y) < 2.2f;
    const bool targetInvalid = p.dead || p.downed || p.bledOut;

    // Fuse already lit: keep charging briefly, then boom!
    // In co-op, cancel if neither a standing player nor an active Fortress structure is near the blast anymore.
    if (intern.fuseTimer >= 0.0f) {
        Vec3 fuseAimPos = p.pos;
        bool nearStructure = false;
        if (intern.targetKind == EnemyTargetKind::Structure) {
            SpecSiegeTarget st{};
            if (resolveSpecSiegeTarget(map_, s_.fortress, intern.targetPadId, st, f.pos)) {
                fuseAimPos = st.pos;
                nearStructure = horizontalDistance(f.pos, st.pos) <= std::max(b.detonateDistance + 2.8f, 4.8f) &&
                                std::fabs(f.pos.y - st.pos.y) < 2.6f;
            }
        }
        if (coopActive_ && !nearStructure) {
            const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
            if (state.hasStanding() && !state.standingNear(f.pos, b.detonateDistance + 2.5f, 2.5f)) {
                intern.fuseTimer = -1.0f;
                return;
            }
        }
        intern.fuseTimer += DT;
        turnEnemyToward(index, fuseAimPos, values_->soldier.turnSpeed);
        if (intern.fuseTimer >= b.detonateTime) {
            detonateBomber(index);
        }
        return;
    }

    // Operation Fortress (M4/M5): Bomber rushes nearby Barricades, Turret pads & Sector Bases and detonates!
    if (intern.targetKind == EnemyTargetKind::Structure) {
        SpecSiegeTarget st{};
        if (resolveSpecSiegeTarget(map_, s_.fortress, intern.targetPadId, st, f.pos)) {
            const float targetDist = horizontalDistance(f.pos, st.pos);
            const bool targetSameHeight = std::fabs(f.pos.y - st.pos.y) < 2.4f;
            const float stopDist = st.isBase ? 2.25f : (st.kind == StructureKind::SteelBarricade ? 1.85f : 0.0f);
            if (stopDist > 0.0f && targetDist <= stopDist && intern.agent >= 0 &&
                navForSoldier(index).isMoving(intern.agent)) {
                navForSoldier(index).stopAgent(intern.agent);
            }
            turnEnemyToward(index, st.pos, values_->soldier.turnSpeed);
            if (targetDist <= b.screamDistance && intern.shoutTimer <= 0.0f && !enemyBlinded(index)) {
                intern.shoutTimer = b.screamPause * rng_.range(0.82f, 1.25f);
                emit(EventKind::EnemyScream, f.pos + Vec3{0.0f, 1.55f, 0.0f});
                events_.back().value = static_cast<int>(rng_.nextInt(2));
                events_.back().player = -1;
            }
            const float detDist = st.isBase ? 2.75f : 2.4f;
            if (targetSameHeight && targetDist <= detDist && !enemyBlinded(index)) {
                intern.fuseTimer = 0.0f;
                emit(EventKind::EnemyScream, f.pos + Vec3{0.0f, 1.35f, 0.0f});
                events_.back().value = 2; // rapid fuse beeping before detonation
                events_.back().player = -1;
            }
            return;
        }
    }

    if (targetInvalid) return;
    turnEnemyToward(index, p.pos, values_->soldier.turnSpeed);

    // Battle cry while charging: "AAAAAAAA!" (value 0) or "FOR OUR LEADER!" (value 1).
    if (nearDist <= b.screamDistance && intern.shoutTimer <= 0.0f && !enemyBlinded(index)) {
        intern.shoutTimer = b.screamPause * rng_.range(0.82f, 1.25f);
        emit(EventKind::EnemyScream, f.pos + Vec3{0.0f, 1.55f, 0.0f});
        events_.back().value = static_cast<int>(rng_.nextInt(2)); // 0 = AAAAAAAA, 1 = FOR OUR LEADER
        events_.back().player = -1;
    }

    // Close enough to standing player: trigger fuse!
    if (sameHeight && nearDist <= b.detonateDistance && !enemyBlinded(index)) {
        intern.fuseTimer = 0.0f;
        emit(EventKind::EnemyScream, f.pos + Vec3{0.0f, 1.35f, 0.0f});
        events_.back().value = 2; // rapid fuse beeping before detonation
        events_.back().player = -1;
    }
}

// --- Shieldbearer (Breacher): advances slowly behind ballistic shield and fires pistol ---

void Game::thinkShield(std::size_t index) {
    SoldierInternal& intern = soldiers_[index];
    const float d = horizontalDistance(s_.soldiers[index].figure.pos, intern.lastPos);
    if (!intern.sees || d > values_->shieldbearer.combatDistance) {
        setMoveTarget(index, intern.lastPos, false);
    } else {
        stopEnemy(index);
    }
    intern.aiTimer = 0.5f;
}

void Game::fightShield(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const ShieldbearerValues& sb = values_->shieldbearer;
    f.crouch = approach(f.crouch, 0.0f, 4.0f * DT);
    // While staggered (explosion/flash), cover is open and they can neither aim nor turn.
    if (intern.staggerTimer > 0.0f || enemyBlinded(index) || s_.player.dead || s_.player.downed ||
        s_.player.bledOut) {
        f.aim = approach(f.aim, 0.0f, 5.0f * DT);
        return;
    }
    f.aim = approach(f.aim, 1.0f, 4.0f * DT);
    if (!intern.sees) return;
    // Limited turn speed: circling briskly or attacking from two sides in co-op flanks the shield!
    if (!turnEnemyToward(index, s_.player.pos, sb.turnSpeed)) return;
    if (intern.reaction > 0.0f) {
        intern.reaction -= DT;
        return;
    }
    if (distance > sb.range) return;
    if (intern.pause > 0.0f) {
        intern.pause -= DT;
        return;
    }
    intern.shotTimer -= DT;
    while (intern.shotTimer <= 0.0f && !s_.player.dead && !s_.player.downed && !s_.player.bledOut) {
        enemyShoots(index, std::clamp(intern.shotTimer + DT, 0.0f, DT));
        intern.shotTimer += 60.0f / sb.fireRate;
        if (++intern.inBurst >= sb.burstCount) {
            intern.inBurst = 0;
            intern.pause = sb.burstPause * rng_.range(0.85f, 1.25f);
            intern.shotTimer = 0.0f;
            break;
        }
    }
}

void Game::thinkK9(std::size_t index) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    const K9Values& kv = values_->k9;
    const Vec3 pos = g.figure.pos;
    const float d = horizontalDistance(pos, intern.lastPos);
    const bool diffHeight = std::fabs(pos.y - intern.lastPos.y) > 1.0f;

    // Close range or height difference: sprint straight at the target to pounce/bite.
    if (d <= kv.lungeRange + 1.0f || diffHeight || kv.zigzagWidth <= 0.0f) {
        if (d > kv.biteRange * 0.65f || diffHeight || !intern.sees) {
            setMoveTarget(index, intern.lastPos, true);
        } else {
            stopEnemy(index);
        }
        intern.aiTimer = 0.18f;
        return;
    }

    // Subtle evasive zigzag approach on navmesh when charging from mid-range (3.5..26 m).
    const CoopDownedInfo state = readCoopDownedInfo(coopActive_, slots_);
    auto pointClearOfDowned = [&](Vec3 pt) {
        return !state.hasIsolated() || state.nearIsolatedDowned(pt, DOWNED_ANTI_CAMP_RADIUS) < 0;
    };
    if (d > kv.lungeRange && d < 26.0f) {
        const Vec3 toTarget = horizontal(intern.lastPos - pos);
        const float dist = length(toTarget);
        if (dist > 2.5f) {
            const Vec3 fwd = toTarget * (1.0f / dist);
            const Vec3 side{-fwd.z, 0.0f, fwd.x};
            const float step = std::min(dist * 0.65f, 5.5f);
            auto tryJuke = [&](float s) -> std::optional<Vec3> {
                const Vec3 leg = pos + fwd * step + side * (s * kv.zigzagWidth);
                const auto pt = nav_.nearestPoint(leg, 2.0f);
                if (pt && pointClearOfDowned(*pt) && nav_.isLineClear(pos, *pt)) return pt;
                return std::nullopt;
            };
            if (const auto juke = tryJuke(intern.jukeSide)) {
                setMoveTarget(index, *juke, true);
                intern.aiTimer = 0.24f;
                return;
            }
            if (const auto opp = tryJuke(-intern.jukeSide)) {
                intern.jukeSide = -intern.jukeSide;
                setMoveTarget(index, *opp, true);
                intern.aiTimer = 0.24f;
                return;
            }
        }
    }

    setMoveTarget(index, intern.lastPos, true);
    intern.aiTimer = 0.25f;
}

void Game::fightK9(std::size_t index, float distance) {
    SoldierState& g = s_.soldiers[index];
    SoldierInternal& intern = soldiers_[index];
    Figure& f = g.figure;
    const K9Values& kv = values_->k9;
    const PlayerState& p = s_.player;

    f.crouch = approach(f.crouch, 0.0f, 6.0f * DT);
    intern.knifeCooldown = std::max(intern.knifeCooldown - DT, 0.0f);
    intern.shoutTimer = std::max(intern.shoutTimer - DT, 0.0f);

    if (p.dead || p.downed || p.bledOut || enemyBlinded(index) || intern.staggerTimer > 0.0f) {
        intern.knifeTimer = -1.0f;
        f.aim = approach(f.aim, 0.0f, 5.0f * DT);
        return;
    }

    // Zigzag side toggle while chasing.
    intern.jukeTimer -= DT;
    if (intern.jukeTimer <= 0.0f) {
        intern.jukeSide = -intern.jukeSide;
        intern.jukeTimer = kv.zigzagInterval * rng_.range(0.82f, 1.22f);
        intern.aiTimer = std::min(intern.aiTimer, 0.05f);
    }

    const float nearDist = length(f.pos - p.pos);
    const bool sameHeight = std::fabs(f.pos.y - p.pos.y) < 1.65f;

    // Periodic bark / growl audio warning so players hear K9s closing in!
    if (intern.shoutTimer <= 0.0f && distance <= kv.barkRange) {
        const bool closeGrowl = distance <= kv.lungeRange * 1.6f;
        intern.shoutTimer = kv.barkInterval * (closeGrowl ? rng_.range(0.55f, 0.85f) : rng_.range(0.85f, 1.25f));
        emit(EventKind::K9Bark, f.pos + Vec3{0.0f, 0.65f, 0.0f});
        events_.back().value = closeGrowl ? 3 : 0; // 0 = aggressive bark, 3 = close snarl/growl
        events_.back().player = -1;
    }

    // Active lunge/pounce toward the player.
    if (intern.knifeTimer >= 0.0f) {
        intern.knifeTimer += DT;
        f.aim = approach(f.aim, 1.0f, 12.0f * DT);
        turnEnemyToward(index, p.pos, kv.turnSpeed * (intern.cryoTimer > 0.0f ? 0.65f : 1.0f));
        if (!enemiesStandStill_ && intern.agent >= 0) {
            float lungeSpd = kv.lungeSpeed;
            if (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::Aggressive) {
                lungeSpd *= values_->waveRisk.aggressiveSpeedFactor;
            }
            if (intern.cryoTimer > 0.0f) lungeSpd *= std::clamp(values_->cryoGrenade.speedFactor, 0.1f, 1.0f);
            lungeSpd *= ksJamPulseSpeedFactor(index) * overdriveEnemySpeedFactor(g);
            navForSoldier(index).setSpeed(intern.agent, lungeSpd);
            navForSoldier(index).setTarget(intern.agent, p.pos);
        }
        const bool reachedBite = sameHeight && nearDist <= kv.biteRange;
        if (reachedBite || intern.knifeTimer >= kv.lungeDuration) {
            intern.knifeTimer = -1.0f;
            intern.knifeCooldown = kv.biteCooldown;
            g.throwRatio = 1.0f; // jaw-snap / bite animation
            const bool hits = !p.dead && !p.downed && !p.bledOut && sameHeight && nearDist <= kv.biteRange + 0.55f;
            emit(EventKind::K9Bite, f.pos + Vec3{0.0f, 0.65f, 0.0f});
            events_.back().value = 0; // enemy bite
            events_.back().strength = hits ? 1.0f : 0.45f;
            events_.back().player = -1;
            if (hits) {
                float sf = (s_.waves.phase == WavePhase::Combat && s_.waves.riskActive == WaveRisk::NoRegen)
                               ? values_->waveRisk.noRegenDamageFactor
                               : 1.0f;
                if (s_.waves.hardcore) sf *= values_->hardcore.enemyDamageFactor;
                const PlayerDamageScope dmgCtx(playerDamage_, {DownedCause::EnemyK9, EnemyType::K9});
                damagePlayer(kv.biteDamage * sf, f.pos);
                if (coopActive_ && activePlayer_ >= 0 && activePlayer_ < MAX_COOP_PLAYERS) {
                    intern.lastThreatened[static_cast<std::size_t>(activePlayer_)] = 0.0f;
                    if (s_.player.downed) {
                        intern.sees = false;
                        intern.aiTimer = 0.0f;
                    }
                }
            }
            // Restore regular sprint speed on next move update.
            setMoveTarget(index, intern.lastPos, true);
        }
        return;
    }

    f.aim = approach(f.aim, 0.0f, 5.0f * DT);
    if (!intern.sees) return;
    if (!turnEnemyToward(index, p.pos, kv.turnSpeed)) return;

    // Trigger lunge/pounce when closing inside lungeRange and off cooldown.
    if (sameHeight && nearDist <= kv.lungeRange && intern.knifeCooldown <= 0.0f) {
        intern.knifeTimer = 0.0f;
        emit(EventKind::K9Bark, f.pos + Vec3{0.0f, 0.65f, 0.0f});
        events_.back().value = 3; // lunge snarl
        events_.back().player = -1;
    }
}

} // namespace milly
