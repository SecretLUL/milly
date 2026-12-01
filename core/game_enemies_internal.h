// Internal constants and co-op anti-camp helpers for core/game_enemies.cpp and core/game_enemies_specialists.cpp.
#pragma once

#include "core/game_helpers.h"
#include "core/game_state.h"
#include "core/map.h"
#include "core/navigation.h"
#include "core/random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace milly::enemy_internal {

using namespace game_helpers;

inline constexpr float ENEMY_EYE_CROUCHED = 1.0f;

// Co-op anti-camp protection for downed players (while at least one teammate is standing).
inline constexpr float DOWNED_STANDING_NEAR = 5.0f;   // standing teammate right next to downed player (e.g. reviving)
inline constexpr float DOWNED_COMBAT_NEAR = 9.5f;     // enemy actively fighting at close range against a standing player
inline constexpr float DOWNED_AVOID_RADIUS = 8.5f;    // avoid waypoints / sounds within this radius of isolated downed player
inline constexpr float DOWNED_ANTI_CAMP_RADIUS = 8.0f; // actively move enemies away within this radius of isolated downed player
inline constexpr float DOWNED_STOP_MIN = 9.5f;        // do not stop closer than this to an isolated downed player
inline constexpr float DOWNED_COVER_MIN = 10.5f;      // cover, search points, grenade targets & sniper spots at least this far
inline constexpr float DOWNED_EVADE_TARGET = 12.5f;   // target distance when actively moving away from downed player
inline constexpr float DOWNED_HEIGHT_TOL = 3.5f;      // height difference for same floor

struct CoopDownedInfo {
    std::array<Vec3, MAX_COOP_PLAYERS> standing{};
    int standingCount = 0;
    std::array<Vec3, MAX_COOP_PLAYERS> isolatedDowned{};
    int isolatedCount = 0;

    bool hasStanding() const { return standingCount > 0; }
    bool hasIsolated() const { return standingCount > 0 && isolatedCount > 0; }

    bool standingNear(Vec3 pos, float radius, float heightTol = DOWNED_HEIGHT_TOL) const {
        for (int i = 0; i < standingCount; ++i) {
            if (std::fabs(pos.y - standing[static_cast<std::size_t>(i)].y) > heightTol) continue;
            if (horizontalDistance(pos, standing[static_cast<std::size_t>(i)]) < radius) return true;
        }
        return false;
    }

    int nearIsolatedDowned(Vec3 pos, float radius) const {
        int best = -1;
        float bestD = radius;
        for (int i = 0; i < isolatedCount; ++i) {
            const Vec3& dp = isolatedDowned[static_cast<std::size_t>(i)];
            if (std::fabs(pos.y - dp.y) > DOWNED_HEIGHT_TOL) continue;
            const float d = horizontalDistance(pos, dp);
            if (d < bestD) {
                bestD = d;
                best = i;
            }
        }
        return best;
    }

    float minDistToIsolatedDowned(Vec3 pos) const {
        float best = 1.0e9f;
        for (int i = 0; i < isolatedCount; ++i) {
            const Vec3& dp = isolatedDowned[static_cast<std::size_t>(i)];
            if (std::fabs(pos.y - dp.y) > DOWNED_HEIGHT_TOL) continue;
            best = std::min(best, horizontalDistance(pos, dp));
        }
        return best;
    }
};

template <typename Slots>
inline CoopDownedInfo readCoopDownedInfo(bool coopActive, const Slots& slots) {
    CoopDownedInfo info;
    if (!coopActive) return info;
    std::array<Vec3, MAX_COOP_PLAYERS> allDowned{};
    int downedCount = 0;
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        const auto& sl = slots[static_cast<std::size_t>(p)];
        if (!sl.occupied || sl.player.dead || sl.player.bledOut) continue;
        if (sl.player.downed) {
            allDowned[static_cast<std::size_t>(downedCount++)] = sl.player.pos;
        } else {
            info.standing[static_cast<std::size_t>(info.standingCount++)] = sl.player.pos;
        }
    }
    if (info.standingCount == 0) return info;
    for (int b = 0; b < downedCount; ++b) {
        const Vec3& dp = allDowned[static_cast<std::size_t>(b)];
        if (!info.standingNear(dp, DOWNED_STANDING_NEAR)) {
            info.isolatedDowned[static_cast<std::size_t>(info.isolatedCount++)] = dp;
        }
    }
    return info;
}

inline bool movingAwayFromDowned(Vec3 enemyPos, Vec3 vel, Vec3 downedPos) {
    const Vec3 v = horizontal(vel);
    const float speed = length(v);
    if (speed < 0.45f) return false;
    const Vec3 away = horizontal(enemyPos - downedPos);
    const float dist = length(away);
    if (dist < 0.15f) return true;
    return dot(v * (1.0f / speed), away * (1.0f / dist)) > 0.15f;
}

inline bool movingTowardDowned(Vec3 enemyPos, Vec3 vel, Vec3 downedPos) {
    const Vec3 v = horizontal(vel);
    const float speed = length(v);
    if (speed < 0.4f) return false;
    const Vec3 toDowned = horizontal(downedPos - enemyPos);
    const float dist = length(toDowned);
    if (dist < 0.2f) return false;
    return dot(v * (1.0f / speed), toDowned * (1.0f / dist)) > 0.35f;
}

// Deterministically finds a walkable point outside the anti-camp radius of all isolated downed players
// (preferring the direction of the standing target player `standPos`, and outdoors for snipers).
inline std::optional<Vec3> findEvadeTargetFromDowned(const Navigation& nav, const CoopDownedInfo& info,
                                                     Vec3 enemyPos, Vec3 standPos, Vec3 downedPos,
                                                     bool avoidBuildings, float minDistStanding,
                                                     const std::vector<Building>& buildings,
                                                     const std::vector<Vec3>& entrances,
                                                     Random& rng, std::size_t id) {
    auto inBldg = [&](Vec3 p) {
        for (const Building& bldg : buildings) {
            if (bldg.contains(p)) return true;
        }
        return false;
    };
    auto inGate = [&](Vec3 p) {
        for (const Vec3& gate : entrances) {
            if (horizontalDistance(p, gate) < 6.0f) return true;
        }
        return false;
    };
    auto valid = [&](Vec3 p) {
        if (info.nearIsolatedDowned(p, DOWNED_COVER_MIN) >= 0) return false;
        if (avoidBuildings && (inBldg(p) || inGate(p))) return false;
        return true;
    };

    // 1. Advance directly toward standing teammate if they are far enough from the downed player
    //    (not for Snipers/Grenadiers with minimum range).
    if (!avoidBuildings && minDistStanding <= 0.0f &&
        info.nearIsolatedDowned(standPos, DOWNED_COVER_MIN) < 0) {
        if (const auto p = nav.nearestPoint(standPos, 3.0f, false, avoidBuildings); p && valid(*p)) {
            const Vec3 toStand = horizontal(*p - enemyPos);
            const Vec3 toDown = horizontal(downedPos - enemyPos);
            const float lStand = length(toStand);
            const float lDown = length(toDown);
            const bool rightBetween =
                lStand > 2.0f && lDown > 0.3f && lDown < lStand &&
                dot(toStand * (1.0f / lStand), toDown * (1.0f / lDown)) > 0.80f;
            if (!rightBetween) return *p;
        }
    }

    // 2. Check points around the downed player at >= 12.5 m distance (preferring standing player direction).
    Vec3 base = horizontal(standPos - downedPos);
    if (length(base) < 0.25f) base = horizontal(enemyPos - downedPos);
    if (length(base) < 0.25f) {
        const float a = static_cast<float>(id % 8) * (0.25f * PI);
        base = {std::sin(a), 0.0f, std::cos(a)};
    } else {
        base = normalized(base);
    }
    const float baseAngle = std::atan2(base.x, base.z);
    const float sideSign = (id & 1u) == 0u ? 1.0f : -1.0f;
    const float angleOffsets[8] = {
        0.0f,
        0.55f * sideSign,
        -0.55f * sideSign,
        1.15f * sideSign,
        -1.15f * sideSign,
        1.85f * sideSign,
        -1.85f * sideSign,
        PI,
    };
    const float radii[2] = {DOWNED_EVADE_TARGET, DOWNED_EVADE_TARGET + 4.0f};

    std::optional<Vec3> best;
    float bestScore = -1.0e9f;
    for (float r : radii) {
        for (float da : angleOffsets) {
            const float a = baseAngle + da;
            const Vec3 desired{downedPos.x + std::sin(a) * r, enemyPos.y, downedPos.z + std::cos(a) * r};
            const auto p = nav.nearestPoint(desired, 3.5f, false, avoidBuildings);
            if (!p || !valid(*p)) continue;
            const float toStand = horizontalDistance(*p, standPos);
            const float toEnemy = horizontalDistance(*p, enemyPos);
            float score = -0.35f * toEnemy;
            if (minDistStanding > 0.0f) {
                score += toStand >= minDistStanding ? 20.0f : -(minDistStanding - toStand) * 3.0f;
            } else {
                score -= 0.85f * toStand;
            }
            if (score > bestScore) {
                bestScore = score;
                best = *p;
            }
        }
        if (best) return best;
    }

    // 3. Fallback: random points on the map outside the anti-camp radius (or greatest distance).
    std::optional<Vec3> fallback;
    float fallbackDist = -1.0f;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const auto p = nav.randomPointOnMap(rng, avoidBuildings);
        if (!p) break;
        if (valid(*p)) return *p;
        const float d = info.minDistToIsolatedDowned(*p);
        if (d > fallbackDist) {
            fallbackDist = d;
            fallback = *p;
        }
    }
    return fallback;
}

} // namespace milly::enemy_internal
