// Small math building blocks for the game core (vectors and 4x4 matrices).
// Custom implementation so the core has no graphics library dependency.
//
// Coordinates: +X right, +Y up, +Z forward. Lengths in meters,
// angles in radians.
#pragma once

#include <algorithm>
#include <cmath>

namespace milly {

inline constexpr float PI = 3.14159265358979323846f;

inline float degToRad(float deg) { return deg * PI / 180.0f; }

// Smooth transition 0..1 (smoothstep). Shared by core, renderer, and weapons.
inline float smoothstep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3& operator+=(Vec3& a, Vec3 b) {
    a = a + b;
    return a;
}
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
// Unit-length vector in the same direction (zero vector remains zero vector).
inline Vec3 normalized(Vec3 a) {
    const float l = length(a);
    return l > 1.0e-8f ? a * (1.0f / l) : Vec3{};
}

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 lerp(Vec3 a, Vec3 b, float t) {
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)};
}

// Approaches target from value, by at most step.
inline float approach(float value, float target, float step) {
    if (value < target) return std::min(value + step, target);
    return std::max(value - step, target);
}

// Shortest signed difference between two angles, result in -PI..PI.
inline float angleDiff(float from, float to) {
    float d = std::fmod(to - from, 2.0f * PI);
    if (d > PI) d -= 2.0f * PI;
    if (d < -PI) d += 2.0f * PI;
    return d;
}

// Look direction from yaw (rotation around vertical axis) and pitch (up/down).
// Yaw 0 looks toward +Z. Larger yaw turns left, smaller turns right.
inline Vec3 lookDirection(float yaw, float pitch) {
    const float cp = std::cos(pitch);
    return {std::sin(yaw) * cp, std::sin(pitch), std::cos(yaw) * cp};
}

// Yaw pointing from one point to another (horizontal only).
inline float yawTo(Vec3 from, Vec3 to) { return std::atan2(to.x - from.x, to.z - from.z); }

// Distance in the horizontal plane (ignoring height).
inline float horizontalDistance(Vec3 a, Vec3 b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

// 4x4 matrix, stored column-major (as expected by the GPU):
// m[col * 4 + row].
struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            r.m[col * 4 + row] = sum;
        }
    }
    return r;
}

inline Mat4 translation(Vec3 v) {
    Mat4 r;
    r.m[12] = v.x;
    r.m[13] = v.y;
    r.m[14] = v.z;
    return r;
}

inline Mat4 scaling(Vec3 s) {
    Mat4 r;
    r.m[0] = s.x;
    r.m[5] = s.y;
    r.m[10] = s.z;
    return r;
}

inline Mat4 rotationX(float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    Mat4 r;
    r.m[5] = c;
    r.m[6] = s;
    r.m[9] = -s;
    r.m[10] = c;
    return r;
}

inline Mat4 rotationY(float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    Mat4 r;
    r.m[0] = c;
    r.m[2] = -s;
    r.m[8] = s;
    r.m[10] = c;
    return r;
}

inline Mat4 rotationZ(float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    Mat4 r;
    r.m[0] = c;
    r.m[1] = s;
    r.m[4] = -s;
    r.m[5] = c;
    return r;
}

inline Vec3 transformPoint(const Mat4& a, Vec3 p) {
    return {a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12],
            a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
            a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]};
}

// Like transformPoint, but without translation (for directions).
inline Vec3 transformDirection(const Mat4& a, Vec3 dir) {
    return {a.m[0] * dir.x + a.m[4] * dir.y + a.m[8] * dir.z, a.m[1] * dir.x + a.m[5] * dir.y + a.m[9] * dir.z,
            a.m[2] * dir.x + a.m[6] * dir.y + a.m[10] * dir.z};
}

inline Vec3 positionOf(const Mat4& a) { return {a.m[12], a.m[13], a.m[14]}; }

// Inverts an affine matrix composed of rotation, scale, and translation (no perspective).
// Returns false if the matrix is singular (e.g., zero scale).
inline bool invert(const Mat4& a, Mat4* result) {
    const float a00 = a.m[0], a01 = a.m[4], a02 = a.m[8];
    const float a10 = a.m[1], a11 = a.m[5], a12 = a.m[9];
    const float a20 = a.m[2], a21 = a.m[6], a22 = a.m[10];
    const float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
    if (std::fabs(det) < 1.0e-12f) return false;
    const float f = 1.0f / det;
    Mat4 r;
    r.m[0] = (a11 * a22 - a12 * a21) * f;
    r.m[4] = (a02 * a21 - a01 * a22) * f;
    r.m[8] = (a01 * a12 - a02 * a11) * f;
    r.m[1] = (a12 * a20 - a10 * a22) * f;
    r.m[5] = (a00 * a22 - a02 * a20) * f;
    r.m[9] = (a02 * a10 - a00 * a12) * f;
    r.m[2] = (a10 * a21 - a11 * a20) * f;
    r.m[6] = (a01 * a20 - a00 * a21) * f;
    r.m[10] = (a00 * a11 - a01 * a10) * f;
    const Vec3 t{a.m[12], a.m[13], a.m[14]};
    r.m[12] = -(r.m[0] * t.x + r.m[4] * t.y + r.m[8] * t.z);
    r.m[13] = -(r.m[1] * t.x + r.m[5] * t.y + r.m[9] * t.z);
    r.m[14] = -(r.m[2] * t.x + r.m[6] * t.y + r.m[10] * t.z);
    *result = r;
    return true;
}

// Element-wise interpolation between two matrices. Sufficient for small steps
// between two ticks.
inline Mat4 lerp(const Mat4& a, const Mat4& b, float t) {
    Mat4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = lerp(a.m[i], b.m[i], t);
    return r;
}

// Checks if a ray intersects the unit cube (edge length 1, centered at origin)
// placed in world space by `transform`. Returns entry and exit distances along
// the ray (in multiples of `dir`). If the ray starts inside the box, entry is 0.
inline bool rayThroughBox(Vec3 origin, Vec3 dir, const Mat4& transform, float* entry, float* exitDist) {
    Mat4 inv;
    if (!invert(transform, &inv)) return false;
    const Vec3 s = transformPoint(inv, origin);
    const Vec3 r = transformDirection(inv, dir);
    float tNear = 0.0f, tFar = 1.0e30f;
    const float sv[3] = {s.x, s.y, s.z};
    const float rv[3] = {r.x, r.y, r.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(rv[axis]) < 1.0e-9f) {
            if (sv[axis] < -0.5f || sv[axis] > 0.5f) return false;
            continue;
        }
        float t1 = (-0.5f - sv[axis]) / rv[axis];
        float t2 = (0.5f - sv[axis]) / rv[axis];
        if (t1 > t2) std::swap(t1, t2);
        tNear = std::max(tNear, t1);
        tFar = std::min(tFar, t2);
        if (tNear > tFar) return false;
    }
    *entry = tNear;
    *exitDist = tFar;
    return true;
}

// Checks if a ray hits the unit cube (edge length 1, centered at origin) placed
// in world space by `transform`. Returns distance along the ray (in multiples
// of `dir`) or a negative value on miss.
inline float rayHitsBox(Vec3 origin, Vec3 dir, const Mat4& transform) {
    Mat4 inv;
    if (!invert(transform, &inv)) return -1.0f;
    const Vec3 s = transformPoint(inv, origin);
    const Vec3 r = transformDirection(inv, dir);
    float tNear = 0.0f, tFar = 1.0e30f;
    const float sv[3] = {s.x, s.y, s.z};
    const float rv[3] = {r.x, r.y, r.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(rv[axis]) < 1.0e-9f) {
            if (sv[axis] < -0.5f || sv[axis] > 0.5f) return -1.0f;
            continue;
        }
        float t1 = (-0.5f - sv[axis]) / rv[axis];
        float t2 = (0.5f - sv[axis]) / rv[axis];
        if (t1 > t2) std::swap(t1, t2);
        tNear = std::max(tNear, t1);
        tFar = std::min(tFar, t2);
        if (tNear > tFar) return -1.0f;
    }
    return tNear;
}

} // namespace milly
