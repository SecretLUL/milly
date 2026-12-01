// Small math helpers shared by all parts of the game simulation (game*.cpp).
// Core-only; the renderer does not need them.
#pragma once

#include "core/math.h"
#include "core/tick.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly::game_helpers {

inline constexpr float DT = static_cast<float>(TICK_DURATION);
inline constexpr float MAX_PITCH = 1.5f;         // just under vertical
inline constexpr float BULLET_IMPULSE = 160.0f;  // impulse on a falling ragdoll
inline constexpr float SHOTGUN_THROW = 2.2f;     // shotgun throws ragdoll this much harder
inline constexpr float SOLDIER_EYE_HEIGHT = 1.6f;
inline constexpr float STEP_CYCLE = 1.6f;        // meters per double step of a soldier

inline Vec3 horizontal(Vec3 v) {
    return {v.x, 0.0f, v.z};
}

// Moves `val` toward `target` by at most `step`.
inline Vec3 approach(Vec3 val, Vec3 target, float step) {
    const Vec3 d = target - val;
    const float l = length(d);
    if (l <= step || l < 1.0e-6f) return target;
    return val + d * (step / l);
}

inline bool newlyPressed(std::uint32_t now, std::uint32_t prev, std::uint32_t key) {
    return (now & key) && !(prev & key);
}

// Co-op scaling: 1 + factor * (players - 1), e.g. 0.50 -> 2 players 1.5x, 4 players 2.5x.
inline float coopScale(float factorPerPlayer, int players) {
    return 1.0f + std::max(factorPerPlayer, 0.0f) * static_cast<float>(std::max(players - 1, 0));
}

} // namespace milly::game_helpers
