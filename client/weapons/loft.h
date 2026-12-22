// Contour-lofted weapon bodies: rounded stocks, grips and frames built from ring tables traced off a
// calibrated side profile (values in millimeters) instead of stacked boxes. Shared by client/weapons/*.cpp.
#pragma once

#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace milly {

// One contour ring of a lofted body, in millimeters.
//   loftZ: pos = z, hi/lo = top/bottom edge (y), hiArc/loArc = height of the rounded top/bottom.
//   loftY: pos = y, hi/lo = front/back edge (z), hiArc/loArc = depth of the rounded front/back.
// An arc of 0 leaves that side flat.
struct LoftRing {
    float pos, hi, lo, width, hiArc, loArc;
};

inline constexpr float LOFT_MM = 0.001f;

// Pushes a part with an explicit (possibly sheared) basis, honoring the active camo colors.
inline void loftPart(WeaponBuilder& b, Vec3 center, Vec3 x, Vec3 y, Vec3 z, unsigned int color, InstanceKind kind,
                     Shape shape) {
    Mat4 m;
    m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z;
    m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z;
    m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
    m.m[12] = center.x; m.m[13] = center.y; m.m[14] = center.z;
    const bool camoable = kind == InstanceKind::WeaponSteel || kind == InstanceKind::WeaponPolymer;
    b.raw(m, color, (camoable && b.isCamoed() && b.isCamoColor(color)) ? b.camoKind : kind, shape);
}

// Lofts a rounded body through consecutive rings. Every segment is an elliptic cylinder along the upper
// edge, one along the lower edge and flat flanks in between. All pieces are sheared (not rotated), so the
// end faces of neighboring segments share a plane and the silhouette stays free of steps and gaps.
// `lean` tilts all rings (offset along the loft axis per unit of edge height), e.g. for a canted butt pad.
inline void loft(WeaponBuilder& b, const LoftRing* rings, int count, bool alongZ, unsigned int color, InstanceKind kind,
                 float lean = 0.0f) {
    constexpr float OVERLAP = 0.25f;    // mm per end, closes hairline cracks between segments
    constexpr float FLANK_STEP = 0.30f; // mm, keeps both flank boxes from being coplanar
    auto at = [&](float pos, float edge) {
        const float p = pos + lean * edge;
        return alongZ ? Vec3{0.0f, edge * LOFT_MM, p * LOFT_MM} : Vec3{0.0f, p * LOFT_MM, edge * LOFT_MM};
    };
    for (int i = 0; i + 1 < count; ++i) {
        LoftRing p = rings[i], q = rings[i + 1];
        if (p.pos > q.pos) std::swap(p, q);
        const float len = q.pos - p.pos;
        const float width = 0.5f * (p.width + q.width);
        const float minSize = std::min(p.hi - p.lo, q.hi - q.lo);
        const float hiArc = std::min(0.5f * (p.hiArc + q.hiArc), minSize);
        const float loArc = std::min(0.5f * (p.loArc + q.loArc), minSize);

        // Body of constant thickness `size` centered on the line (p.pos, eP) .. (q.pos, eQ).
        auto piece = [&](float eP, float eQ, float size, float w, Shape shape) {
            const float slope = (eQ - eP) / len;
            const Vec3 a = at(p.pos - OVERLAP, eP - slope * OVERLAP);
            const Vec3 e = at(q.pos + OVERLAP, eQ + slope * OVERLAP);
            const Vec3 x{w * LOFT_MM, 0.0f, 0.0f};
            const Vec3 axis = e - a;
            const Vec3 mid = (a + e) * 0.5f;
            const Vec3 across = at(0.0f, size) - at(0.0f, 0.0f);
            if (shape == Shape::Cylinder) loftPart(b, mid, x, axis, alongZ ? across * -1.0f : across, color, kind, shape);
            else if (alongZ) loftPart(b, mid, x, across, axis, color, kind, shape);
            else loftPart(b, mid, x, axis, across, color, kind, shape);
        };
        const float hiP = p.hi - 0.5f * hiArc, hiQ = q.hi - 0.5f * hiArc;
        const float loP = p.lo + 0.5f * loArc, loQ = q.lo + 0.5f * loArc;
        if (hiArc > 0.01f) piece(hiP, hiQ, hiArc, width, Shape::Cylinder);
        if (loArc > 0.01f) piece(loP, loQ, loArc, width, Shape::Cylinder);
        const float gapP = hiP - loP, gapQ = hiQ - loQ;
        const float gap = std::max(gapP, gapQ);
        if (gap <= 0.2f) continue;
        if (std::min(gapP, gapQ) < 0.5f * gap + 0.4f) {
            // Strong taper: parallelogram along the upper edge plus a triangle down to the lower edge
            const float h = std::max(std::min(gapP, gapQ), 0.0f);
            if (h > 0.05f) piece(hiP - 0.5f * h, hiQ - 0.5f * h, h, width, Shape::Box);
            const bool wideAtQ = gapQ > gapP;
            const Vec3 tip = wideAtQ ? at(p.pos, loP) : at(q.pos, loQ);
            const Vec3 near = wideAtQ ? at(q.pos, hiQ - h) : at(p.pos, hiP - h);
            const Vec3 far = wideAtQ ? at(q.pos, loQ) : at(p.pos, loP);
            const Vec3 y = far - near, z = near - tip;
            const float flip = y.y * z.z - y.z * z.y > 0.0f ? 1.0f : -1.0f;
            loftPart(b, (tip + far) * 0.5f, {flip * (width - FLANK_STEP) * LOFT_MM, 0.0f, 0.0f}, y, z, color, kind, Shape::Wedge);
        } else if (std::fabs(gapP - gapQ) < 0.8f) {
            piece(0.5f * (hiP + loP), 0.5f * (hiQ + loQ), 0.5f * (gapP + gapQ), width, Shape::Box);
        } else {
            const float h = 0.5f * gap + 0.4f;
            piece(hiP - 0.5f * h, hiQ - 0.5f * h, h, width, Shape::Box);
            piece(loP + 0.5f * h, loQ + 0.5f * h, h, width - FLANK_STEP, Shape::Box);
        }
    }
}

template <std::size_t N>
void loftZ(WeaponBuilder& b, const LoftRing (&rings)[N], unsigned int color,
           InstanceKind kind = InstanceKind::WeaponPolymer, float lean = 0.0f) {
    loft(b, rings, static_cast<int>(N), true, color, kind, lean);
}
template <std::size_t N>
void loftY(WeaponBuilder& b, const LoftRing (&rings)[N], unsigned int color,
           InstanceKind kind = InstanceKind::WeaponPolymer) {
    loft(b, rings, static_cast<int>(N), false, color, kind);
}

// Linear interpolation of a ring table (sorted by descending pos).
template <std::size_t N>
LoftRing ringAt(const LoftRing (&r)[N], float pos) {
    for (std::size_t i = 0; i + 1 < N; ++i) {
        if (pos <= r[i].pos && pos >= r[i + 1].pos) {
            const float t = (r[i].pos - pos) / (r[i].pos - r[i + 1].pos);
            auto mix = [t](float a, float c) { return a + (c - a) * t; };
            return {pos, mix(r[i].hi, r[i + 1].hi), mix(r[i].lo, r[i + 1].lo), mix(r[i].width, r[i + 1].width),
                    mix(r[i].hiArc, r[i + 1].hiArc), mix(r[i].loArc, r[i + 1].loArc)};
        }
    }
    return pos > r[0].pos ? r[0] : r[N - 1];
}

// Elliptic roller across X (thumb pieces): `depth` along z, `height` along y, tilted around X.
inline void rollerX(WeaponBuilder& b, Vec3 center, float width, float depth, float height, float tilt, unsigned int color) {
    b.part(center, {height, width, depth}, color, rotationX(tilt) * rotationZ(0.5f * PI), InstanceKind::WeaponSteel,
           Shape::Cylinder);
}

// Wraps a sleeve around the section yTop .. yBottom of a loftY body (grip tape, rubber sleeves): follows the
// contour and stands `grow` mm proud of it on all sides.
template <std::size_t N>
void bandY(WeaponBuilder& b, const LoftRing (&rings)[N], float yTop, float yBottom, float grow, unsigned int color,
           int segments = 1, InstanceKind kind = InstanceKind::WeaponPolymer) {
    LoftRing band[13];
    const int n = std::clamp(segments, 1, 12);
    for (int i = 0; i <= n; ++i) {
        LoftRing r = ringAt(rings, yTop + (yBottom - yTop) * static_cast<float>(i) / static_cast<float>(n));
        r.hi += grow;
        r.lo -= grow;
        r.width += 2.0f * grow;
        band[i] = r;
    }
    loft(b, band, n + 1, false, color, kind);
}

// Fine parallel cuts across a flat loftY panel (checkering, stippling): lines `spacing` mm apart at `angle`
// (radians, from +z towards +y), clipped to the panel outline and standing `grow` mm proud of its flanks.
template <std::size_t N>
void hatchY(WeaponBuilder& b, const LoftRing (&rings)[N], float angle, float spacing, float thickness, float grow,
            unsigned int color, InstanceKind kind = InstanceKind::Normal) {
    float pz[2 * N], py[2 * N];
    for (std::size_t i = 0; i < N; ++i) {
        pz[i] = rings[i].hi;
        py[i] = rings[i].pos;
        pz[2 * N - 1 - i] = rings[i].lo;
        py[2 * N - 1 - i] = rings[i].pos;
    }
    const float dz = std::cos(angle), dy = std::sin(angle);
    float lo = 1.0e9f, hi = -1.0e9f;
    for (std::size_t i = 0; i < 2 * N; ++i) {
        const float d = py[i] * dz - pz[i] * dy;
        lo = std::min(lo, d);
        hi = std::max(hi, d);
    }
    for (float off = lo + 0.5f * spacing; off < hi; off += spacing) {
        float t0 = 1.0e9f, t1 = -1.0e9f;
        for (std::size_t i = 0; i < 2 * N; ++i) {
            const std::size_t j = (i + 1) % (2 * N);
            const float a = py[i] * dz - pz[i] * dy - off, c = py[j] * dz - pz[j] * dy - off;
            if ((a < 0.0f) == (c < 0.0f)) continue;
            const float f = a / (a - c);
            const float t = (pz[i] + (pz[j] - pz[i]) * f) * dz + (py[i] + (py[j] - py[i]) * f) * dy;
            t0 = std::min(t0, t);
            t1 = std::max(t1, t);
        }
        if (t1 - t0 < 1.5f) continue;
        const float t = 0.5f * (t0 + t1);
        const float cy = off * dz + t * dy, cz = t * dz - off * dy;
        b.part({0.0f, cy * LOFT_MM, cz * LOFT_MM},
               {(rings[0].width + 2.0f * grow) * LOFT_MM, thickness * LOFT_MM, (t1 - t0 - 0.6f) * LOFT_MM}, color,
               rotationX(-angle), kind);
    }
}

// Flat facet along Z between two edge lines of a cross-section (mm): a triangular prism with its slanted face
// running from (xOuter, yOuter) to (xInner, yInner) on the given side (-1 left, +1 right).
inline void facetZ(WeaponBuilder& b, float side, float xOuter, float yOuter, float xInner, float yInner, float z0,
                   float z1, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel) {
    const float h = yInner - yOuter; // > 0: slopes in towards the top, < 0: towards the bottom
    const float flip = side * (h > 0.0f ? 1.0f : -1.0f);
    const Vec3 center{side * 0.5f * (xOuter + xInner) * LOFT_MM, 0.5f * (yOuter + yInner) * LOFT_MM,
                      0.5f * (z0 + z1) * LOFT_MM};
    loftPart(b, center, {0.0f, 0.0f, flip * (z1 - z0) * LOFT_MM}, {0.0f, h * LOFT_MM, 0.0f},
             {-side * (xOuter - xInner) * LOFT_MM, 0.0f, 0.0f}, color, kind, Shape::Wedge);
}

} // namespace milly
