// Internal effect helpers shared across client/effects*.cpp.
// Dedicated namespace milly::effects_internal so small helpers never collide with milly::.
// Include only in effects .cpp files.
#pragma once

#include "client/effects.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace milly::effects_internal {

inline constexpr float GRAVITY = 9.81f;
inline constexpr float HOLE_FADE_DURATION = 0.6f;   // seconds for an old bullet hole to fade out
inline constexpr float CASING_FADE_DURATION = 0.5f; // seconds for a resting casing to fade out

// The three unit axes of a map block (without scale).
inline void blockAxes(const Block& b, Vec3 axes[3]) {
    const Mat4 m = b.transform();
    axes[0] = {m.m[0], m.m[1], m.m[2]};
    axes[1] = {m.m[4], m.m[5], m.m[6]};
    axes[2] = {m.m[8], m.m[9], m.m[10]};
}

// The map block containing point p (if multiple overlap, the smallest one, e.g. a floor marking).
// Otherwise nullptr.
inline const Block* blockAt(const std::vector<Block>& blocks, Vec3 p) {
    constexpr float MARGIN = 0.004f;
    const Block* best = nullptr;
    float smallestVol = 1.0e30f;
    for (const Block& b : blocks) {
        const Vec3 d = p - b.center;
        // Quick reject via half space diagonal.
        const float radius = 0.5f * length(b.size) + MARGIN;
        if (dot(d, d) > radius * radius) continue;
        Vec3 axes[3];
        blockAxes(b, axes);
        if (std::fabs(dot(d, axes[0])) > 0.5f * b.size.x + MARGIN) continue;
        if (std::fabs(dot(d, axes[1])) > 0.5f * b.size.y + MARGIN) continue;
        if (std::fabs(dot(d, axes[2])) > 0.5f * b.size.z + MARGIN) continue;
        const float vol = b.size.x * b.size.y * b.size.z;
        if (vol < smallestVol) {
            smallestVol = vol;
            best = &b;
        }
    }
    return best;
}

// Height of the nearest top surface below point p. false: no floor in range.
inline bool floorBelow(const std::vector<Block>& blocks, Vec3 p, float* height) {
    float nearest = 60.0f;
    bool found = false;
    for (const Block& b : blocks) {
        const Vec3 d = p - b.center;
        const float halfWidth = 0.5f * std::max(b.size.x, b.size.z) + 0.5f * b.size.y;
        if (std::fabs(d.x) > halfWidth + 0.1f || std::fabs(d.z) > halfWidth + 0.1f) continue;
        const float dist = rayHitsBox(p, {0.0f, -1.0f, 0.0f}, b.modelMatrix());
        if (dist >= 0.0f && dist < nearest) {
            nearest = dist;
            found = true;
        }
    }
    if (found) *height = p.y - nearest;
    return found;
}

// Position and velocity of a particle after elapsed time `age` (closed-form: gravity and drag).
inline Vec3 particlePos(const Effects::Particle& pt, float age, Vec3* vel) {
    const Vec3 g{0.0f, -pt.gravity, 0.0f};
    Vec3 p, v;
    if (pt.drag > 1.0e-4f) {
        const float k = pt.drag;
        const float e = std::exp(-k * age);
        const Vec3 terminal = g * (1.0f / k); // terminal velocity
        v = terminal + (pt.vel - terminal) * e;
        p = pt.pos + terminal * age + (pt.vel - terminal) * ((1.0f - e) / k);
    } else {
        v = pt.vel + g * age;
        p = pt.pos + pt.vel * age + g * (0.5f * age * age);
    }
    if (p.y < pt.floorY) p.y = pt.floorY;
    if (vel) *vel = v;
    return p;
}

} // namespace milly::effects_internal
