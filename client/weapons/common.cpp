#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <string>

namespace milly {

PartBox computePartBox(const Mat4& transform) {
    // Analytical instead of looping over all 8 corners (Refactoring Phase 4): per axis, the extreme
    // corner is where each matrix column contributes with its absolute value. Sums run in the same
    // order as transformPoint, so results are bit-identical to the old corner loop.
    const float* m = transform.m;
    PartBox box;
    auto axisBounds = [m](int i, float& lo, float& hi) {
        const float a = 0.5f * std::fabs(m[i]), b = 0.5f * std::fabs(m[i + 4]), c = 0.5f * std::fabs(m[i + 8]);
        hi = a + b + c + m[i + 12];
        lo = -a + -b + -c + m[i + 12];
    };
    axisBounds(0, box.min.x, box.max.x);
    axisBounds(1, box.min.y, box.max.y);
    axisBounds(2, box.min.z, box.max.z);
    return box;
}

namespace {

PartBox buildFrustumAxis(WeaponBuilder& b, Vec3 center, float dStart, float dEnd, float length, int axis,
                         unsigned int color, InstanceKind kind) {
    const float absL = std::fabs(length);
    dStart = std::max(0.0f, dStart);
    dEnd = std::max(0.0f, dEnd);
    auto rotFor = [&](bool flipped) -> Mat4 {
        if (axis == 2) return rotationX(flipped ? -0.5f * PI : 0.5f * PI); // Z: +Z normal, -Z flipped
        if (axis == 0) return rotationZ(flipped ? 0.5f * PI : -0.5f * PI); // X: +X normal, -X flipped
        return flipped ? rotationX(PI) : Mat4{};                           // Y: +Y normal, -Y flipped
    };
    if (std::fabs(dStart - dEnd) < 0.0005f) {
        return b.part(center, {0.5f * (dStart + dEnd), absL, 0.5f * (dStart + dEnd)}, color, rotFor(false), kind,
                      Shape::Cylinder);
    }
    const bool flipped = dEnd > dStart;
    const float dLarge = std::max(dStart, dEnd);
    const float dSmall = std::min(dStart, dEnd);
    if (dSmall <= 0.001f) {
        return b.part(center, {dLarge, absL, dLarge}, color, rotFor(flipped), kind, Shape::Cone);
    }
    const float ratio = dSmall / std::max(dLarge, 1e-5f);
    if (ratio >= 0.44f && ratio <= 0.56f) {
        return b.part(center, {dLarge, absL, dLarge}, color, rotFor(flipped), kind, Shape::Frustum);
    }
    // Arbitrary diameter ratio: smooth transition from overlapping discs with exact total length absL.
    const int steps = std::clamp(static_cast<int>(std::ceil((dLarge - dSmall) / 0.0022f)), 3, 10);
    const float stepL = absL / static_cast<float>(steps);
    PartBox total{};
    bool first = true;
    for (int i = 0; i < steps; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(steps);
        const float segStart = -0.5f * absL + static_cast<float>(i) * stepL - (i > 0 ? 0.12f * stepL : 0.0f);
        const float segEnd =
            -0.5f * absL + static_cast<float>(i + 1) * stepL + (i + 1 < steps ? 0.12f * stepL : 0.0f);
        const float pos = 0.5f * (segStart + segEnd);
        const float segL = segEnd - segStart;
        const float d = dStart + (dEnd - dStart) * t;
        Vec3 p = center;
        if (axis == 0) p.x += pos;
        else if (axis == 1) p.y += pos;
        else p.z += pos;
        const PartBox tb = b.part(p, {d, segL, d}, color, rotFor(false), kind, Shape::Cylinder);
        total = first ? tb : total.merged(tb);
        first = false;
    }
    b.lastBox = total;
    return total;
}

} // namespace

PartBox WeaponBuilder::frustumZ(Vec3 center, float dBack, float dFront, float length, unsigned int color, InstanceKind kind) {
    return buildFrustumAxis(*this, center, dBack, dFront, length, 2, color, kind);
}

PartBox WeaponBuilder::frustumY(Vec3 center, float dBottom, float dTop, float height, unsigned int color, InstanceKind kind) {
    return buildFrustumAxis(*this, center, dBottom, dTop, height, 1, color, kind);
}

PartBox WeaponBuilder::frustumX(Vec3 center, float dLeft, float dRight, float length, unsigned int color, InstanceKind kind) {
    return buildFrustumAxis(*this, center, dLeft, dRight, length, 0, color, kind);
}

PartBox WeaponBuilder::arc(Vec3 start, Vec3 control, Vec3 end, float width, float thickness, int segments,
                           unsigned int color, InstanceKind kind, Shape shape) {
    const int n = std::clamp(segments, 2, 24);
    auto pointAt = [&](float t) -> Vec3 {
        const float u = 1.0f - t;
        return start * (u * u) + control * (2.0f * u * t) + end * (t * t);
    };
    // Pick a consistent reference axis from the curve plane so the cross-section never flips 90 deg mid-arc.
    Vec3 curveRef{1.0f, 0.0f, 0.0f};
    const Vec3 plane = cross(control - start, end - control);
    if (length(plane) > 1e-5f) {
        curveRef = normalized(plane);
        if (std::fabs(curveRef.x) >= 0.5f && curveRef.x < 0.0f) curveRef = curveRef * -1.0f;
        else if (std::fabs(curveRef.x) < 0.5f && curveRef.y < 0.0f) curveRef = curveRef * -1.0f;
    } else {
        const Vec3 totalDir = end - start;
        if (length(totalDir) > 1e-5f) {
            const Vec3 d = normalized(totalDir);
            curveRef = (std::fabs(d.x) < 0.9f) ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
        }
    }

    PartBox total{};
    bool first = true;
    for (int i = 0; i < n; ++i) {
        const Vec3 a = pointAt(static_cast<float>(i) / static_cast<float>(n));
        const Vec3 e = pointAt(static_cast<float>(i + 1) / static_cast<float>(n));
        const Vec3 diff = e - a;
        const float l = length(diff);
        if (l < 1e-5f) continue;
        const Vec3 dir = diff * (1.0f / l);
        Vec3 ref = curveRef;
        if (std::fabs(dot(dir, ref)) > 0.98f) {
            ref = (std::fabs(dir.x) < 0.9f) ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
        }
        const Vec3 up = normalized(cross(dir, ref));
        const Vec3 right = normalized(cross(up, dir));
        Mat4 rot{};
        rot.m[0] = right.x; rot.m[1] = right.y; rot.m[2] = right.z;
        rot.m[4] = up.x;    rot.m[5] = up.y;    rot.m[6] = up.z;
        rot.m[8] = dir.x;   rot.m[9] = dir.y;   rot.m[10] = dir.z;

        // 1.5 mm overlap at inner joints for seamless connectivity; 0.34 mm alternating width
        // (= 0.17 mm per side > 0.12 mm Z-fight threshold) reliably prevents coplanar side Z-fighting.
        const float overStart = (i > 0) ? 0.0015f : 0.0f;
        const float overEnd = (i + 1 < n) ? 0.0015f : 0.0f;
        const float segL = l + overStart + overEnd;
        const Vec3 segCenter = (a + e) * 0.5f + dir * (0.5f * (overEnd - overStart));
        const float segWidth = (i & 1) ? std::max(0.001f, width - 0.00034f) : width;
        const PartBox tb = part(segCenter, {segWidth, thickness, segL}, color, rot, kind, shape);
        total = first ? tb : total.merged(tb);
        first = false;
    }
    lastBox = total;
    return total;
}

// Small Picatinny notches on a top rail.
void drawRailNotches(WeaponBuilder& b, float y, float zStart, float zEnd, float width) {
    for (float z = zStart; z <= zEnd + 0.001f; z += 0.018f) {
        b.steel({0.0f, y, z}, {width, 0.0028f, 0.008f}, STEEL, Mat4{}, Shape::Box);
    }
}

// ---------------------------------------------------------------------------
// Shared parts, authored at assault rifle mount points
// ---------------------------------------------------------------------------

// Muzzle at barrel end (bore axis at height 0.010). Returns the frontmost Z coordinate.
float drawMuzzle(WeaponBuilder& b, const std::string& muzzle, float barrelEnd) {
    float front = barrelEnd;
    if (muzzle == "silencer") {
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.009f}, 0.042f, 0.016f, STEEL);                  // QD mount
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.019f}, 0.044f, 0.005f, PIN, InstanceKind::WeaponBare); // locking collar
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.090f}, 0.038f, 0.158f, 0x24262A);               // body
        for (int i = 0; i < 4; ++i) {
            b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.042f + 0.032f * static_cast<float>(i)}, 0.0398f, 0.005f, DARK);
        }
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.168f}, 0.035f, 0.009f, STEEL);                  // endcap
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.172f}, 0.016f, 0.004f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.17f;
    } else if (muzzle == "silencer_heavy") {
        // Long, thick cylindrical monolithic heavy suppressor with cooling flutes/ribs, QD collar & heavy front cap.
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.011f}, 0.044f, 0.026f, STEEL);                  // rear QD mount
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.024f}, 0.052f, 0.010f, DARK);                   // heavy locking collar
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.024f}, 0.0536f, 0.0036f, PIN, InstanceKind::WeaponBare); // ratchet ring
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.123f}, 0.048f, 0.194f, 0x202328);               // thick monolithic tube
        // Longitudinal machined cooling flutes (4 cardinal flats, 0.6 mm proud of tube, clear of outer ribs)
        b.steel({0.0f, 0.010f, barrelEnd + 0.119f}, {0.0492f, 0.0065f, 0.154f}, STEEL, Mat4{}, Shape::Box);
        b.steel({0.0f, 0.010f, barrelEnd + 0.119f}, {0.0065f, 0.0492f, 0.154f}, STEEL, Mat4{}, Shape::Box);
        // 6 circumferential cooling ribs along suppressor body
        for (int i = 0; i < 6; ++i) {
            b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.044f + 0.028f * static_cast<float>(i)}, 0.0518f, 0.0060f, DARK);
        }
        // Heavy stepped front cap & deep muzzle bore
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.222f}, 0.045f, 0.014f, STEEL);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.230f}, 0.036f, 0.006f, DARK);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.2335f}, 0.017f, 0.003f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.235f;
    } else if (muzzle == "silencer_shotgun_heavy") {
        // Massive Salvo-12 style rectangular-beveled, segmented block suppressor hanging eccentrically
        // below the bore axis (keeps iron sights unobstructed!).
        constexpr unsigned int SALVO_GRAY = 0x585D64;
        constexpr unsigned int SALVO_TRIM = 0x4B5057;
        // Rear upper thread collar & knurled lock nut at bore axis (y = 0.010)
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.009f}, 0.029f, 0.022f, DARK);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.014f}, 0.033f, 0.008f, STEEL);
        // Rear eccentric mounting block bridging bore axis downward into main block
        b.steel({0.0f, -0.006f, barrelEnd + 0.025f}, {0.038f, 0.056f, 0.016f}, DARK);
        // Massive matte-gray beveled rectangular body (top = +0.023, bottom = -0.035, 13 mm above bore)
        b.steel({0.0f, -0.006f, barrelEnd + 0.139f}, {0.042f, 0.058f, 0.216f}, SALVO_GRAY);
        // Stepped upper crown & lower keel rails for authentic beveled rectangular Salvo-12 cross-section
        b.steel({0.0f, 0.0242f, barrelEnd + 0.139f}, {0.030f, 0.0040f, 0.214f}, SALVO_TRIM);
        b.steel({0.0f, -0.0362f, barrelEnd + 0.139f}, {0.030f, 0.0040f, 0.214f}, SALVO_TRIM);
        // 9 modular segment seam dividers cleanly proud on all 4 sides
        for (int i = 0; i < 9; ++i) {
            const float sz = barrelEnd + 0.051f + 0.022f * static_cast<float>(i);
            b.steel({0.0f, -0.006f, sz}, {0.0434f, 0.0594f, 0.0026f}, 0x22252A, Mat4{}, Shape::Box);
        }
        // Dark front endcap (inset 0.75 mm in X/Y from main body -> zero side Z-fighting)
        b.steel({0.0f, -0.006f, barrelEnd + 0.252f}, {0.0405f, 0.0565f, 0.014f}, DARK);
        // Upper 12ga bore aperture aligned with bore axis (y = 0.010)
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.2595f}, 0.022f, 0.003f, STEEL);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.2612f}, 0.0175f, 0.0025f, BLACK, InstanceKind::Normal);
        // Two side tie-rod caps on front endcap
        for (float sx : {-1.0f, 1.0f}) {
            b.cylinderZ({sx * 0.0135f, -0.006f, barrelEnd + 0.2598f}, 0.0065f, 0.0032f, PIN, InstanceKind::WeaponBare);
        }
        // Lower circular emblem ring on front endcap
        b.cylinderZ({0.0f, -0.022f, barrelEnd + 0.2596f}, 0.014f, 0.0028f, STEEL);
        b.cylinderZ({0.0f, -0.022f, barrelEnd + 0.2612f}, 0.0095f, 0.0020f, DARK);
        front = barrelEnd + 0.263f;
    } else if (muzzle == "heavy_brake") {
        // Angular dual-chamber heavy muzzle brake with deep side baffle chambers, top gas ports & heavy lock nut.
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.005f}, 0.031f, 0.014f, PIN, InstanceKind::WeaponBare); // heavy lock nut
        b.steel({0.0f, 0.010f, barrelEnd + 0.016f}, {0.044f, 0.033f, 0.012f}, DARK);                  // rear flange
        b.steel({0.0f, 0.010f, barrelEnd + 0.052f}, {0.046f, 0.031f, 0.068f}, STEEL);                 // brake core
        // Three proud angular baffle walls framing the two deep lateral blast chambers
        b.steel({0.0f, 0.010f, barrelEnd + 0.024f}, {0.050f, 0.0335f, 0.009f}, DARK);
        b.steel({0.0f, 0.010f, barrelEnd + 0.052f}, {0.050f, 0.0335f, 0.010f}, DARK);
        b.steel({0.0f, 0.010f, barrelEnd + 0.080f}, {0.050f, 0.0335f, 0.011f}, DARK);
        // Two deep side baffle chambers + top anti-rise gas ports
        for (float pz : {barrelEnd + 0.038f, barrelEnd + 0.066f}) {
            b.part({0.0f, 0.010f, pz}, {0.0478f, 0.019f, 0.016f}, BLACK, Mat4{}, InstanceKind::Normal);
            b.part({0.0f, 0.0262f, pz}, {0.014f, 0.0028f, 0.011f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.0868f}, 0.017f, 0.003f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.088f;
    } else if (muzzle == "muzzle_brake") {
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.004f}, 0.026f, 0.008f, PIN, InstanceKind::WeaponBare); // jam nut
        b.steel({0.0f, 0.010f, barrelEnd + 0.030f}, {0.036f, 0.027f, 0.052f}, STEEL);
        b.part({0.0f, 0.010f, barrelEnd + 0.019f}, {0.039f, 0.012f, 0.011f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, 0.010f, barrelEnd + 0.038f}, {0.039f, 0.012f, 0.011f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, 0.024f, barrelEnd + 0.028f}, {0.010f, 0.003f, 0.006f}, BLACK, Mat4{}, InstanceKind::Normal); // top port
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.057f}, 0.014f, 0.003f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.056f;
    } else if (muzzle == "compensator") {
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.004f}, 0.025f, 0.008f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, 0.010f, barrelEnd + 0.028f}, {0.027f, 0.032f, 0.048f}, STEEL);
        b.part({0.0f, 0.027f, barrelEnd + 0.017f}, {0.012f, 0.004f, 0.010f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, 0.027f, barrelEnd + 0.036f}, {0.012f, 0.004f, 0.010f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, 0.014f, barrelEnd + 0.027f}, {0.029f, 0.006f, 0.010f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.053f}, 0.014f, 0.003f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.052f;
    } else if (muzzle == "flash_hider") {
        // Three long prongs with round collar.
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.008f}, 0.029f, 0.016f, STEEL);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.017f}, 0.026f, 0.006f, DARK);
        b.steel({0.0f, 0.021f, barrelEnd + 0.046f}, {0.007f, 0.0055f, 0.068f}, DARK);
        b.steel({-0.0105f, 0.004f, barrelEnd + 0.046f}, {0.0055f, 0.007f, 0.068f}, DARK);
        b.steel({0.0105f, 0.004f, barrelEnd + 0.046f}, {0.0055f, 0.007f, 0.068f}, DARK);
        front = barrelEnd + 0.08f;
    } else if (muzzle == "choke_tight") {
        // Slim round extension with knurled collar (shotgun).
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.035f}, 0.025f, 0.070f, STEEL);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.011f}, 0.030f, 0.010f, DARK);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.056f}, 0.030f, 0.014f, PIN, InstanceKind::WeaponBare);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.071f}, 0.016f, 0.003f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.07f;
    } else if (muzzle == "choke_wide") {
        // Round funnel with stepped rings.
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.014f}, 0.028f, 0.028f, STEEL);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.038f}, 0.036f, 0.024f, STEEL);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.056f}, 0.044f, 0.016f, DARK);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.065f}, 0.032f, 0.003f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.065f;
    } else if (!muzzle.empty()) {
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.03f}, 0.032f, 0.06f, STEEL);
        front = barrelEnd + 0.06f;
    } else {
        // Classic A2 birdcage flash hider (round with small slots).
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.005f}, 0.024f, 0.010f, STEEL);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.025f}, 0.025f, 0.036f, DARK);
        b.part({0.0f, 0.019f, barrelEnd + 0.026f}, {0.005f, 0.007f, 0.018f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, 0.014f, barrelEnd + 0.026f}, {0.026f, 0.004f, 0.018f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.cylinderZ({0.0f, 0.010f, barrelEnd + 0.045f}, 0.013f, 0.003f, BLACK, InstanceKind::Normal);
        front = barrelEnd + 0.045f;
    }
    return front;
}

// Stock (when slot is empty, the tactical SOPMOD/Crane stock of the assault rifle).
void drawStock(WeaponBuilder& b, const std::string& stock, unsigned int polymerColor) {
    if (stock == "stock_light") {
        // Minimalist skeleton stock with buffer tube, angled strut, and slim buttpad.
        b.cylinderZ({0.0f, 0.008f, -0.125f}, 0.032f, 0.020f, STEEL); // castle nut (firmly docked)
        b.cylinderZ({0.0f, 0.008f, -0.215f}, 0.020f, 0.185f, DARK);
        b.steel({0.0f, -0.038f, -0.245f}, {0.012f, 0.012f, 0.145f}, DARK, rotationX(-0.36f));
        b.polymer({0.0f, -0.028f, -0.312f}, {0.030f, 0.098f, 0.020f}, polymerColor);
        b.polymer({0.0f, -0.028f, -0.324f}, {0.031f, 0.100f, 0.009f}, RUBBER);
        b.cylinderX({-0.015f, -0.014f, -0.312f}, 0.010f, 0.006f, PIN, InstanceKind::WeaponBare); // QD socket flush in pad
    } else if (stock == "stock_heavy") {
        // Precision stock with adjustable cheek riser, thumbwheel, and thick buttpad.
        b.cylinderZ({0.0f, 0.008f, -0.125f}, 0.034f, 0.022f, STEEL);
        b.polymer({0.0f, -0.012f, -0.225f}, {0.046f, 0.084f, 0.205f}, polymerColor);
        b.wedge({0.0f, -0.068f, -0.255f}, {0.040f, 0.036f, 0.140f}, polymerColor, rotationX(PI),
                InstanceKind::WeaponPolymer);
        b.polymer({0.0f, 0.036f, -0.220f}, {0.036f, 0.018f, 0.120f}, b.tone(polymerColor, 0.78f)); // cheek riser
        b.cylinderY({0.0f, 0.022f, -0.185f}, 0.008f, 0.026f, PIN, InstanceKind::WeaponBare);        // guide rod
        b.cylinderY({0.0f, 0.022f, -0.255f}, 0.008f, 0.026f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({0.0f, -0.004f, -0.295f}, 0.018f, 0.050f, DARK); // adjustment wheel
        b.polymer({0.0f, -0.030f, -0.332f}, {0.048f, 0.118f, 0.024f}, RUBBER);
    } else if (stock == "no_stock") {
        b.steel({0.0f, -0.002f, -0.128f}, {0.042f, 0.054f, 0.020f}, DARK);
        b.cylinderZ({0.0f, 0.006f, -0.141f}, 0.024f, 0.009f, STEEL);
        b.cylinderZ({0.0f, 0.006f, -0.147f}, 0.012f, 0.005f, PIN, InstanceKind::WeaponBare); // QD ring
    } else if (stock == "stock_assault") {
        // Collapsed PDW wire stock with twin rods and minimalist L-buttpad.
        b.steel({0.0f, -0.002f, -0.128f}, {0.044f, 0.052f, 0.022f}, DARK);
        b.cylinderZ({-0.019f, 0.002f, -0.202f}, 0.009f, 0.145f, BOLT_METAL, InstanceKind::WeaponBare);
        b.cylinderZ({0.019f, 0.002f, -0.202f}, 0.009f, 0.145f, BOLT_METAL, InstanceKind::WeaponBare);
        b.polymer({0.0f, -0.018f, -0.278f}, {0.044f, 0.088f, 0.016f}, polymerColor);
        b.polymer({0.0f, -0.018f, -0.289f}, {0.046f, 0.092f, 0.008f}, RUBBER);
        b.cylinderX({-0.022f, 0.002f, -0.268f}, 0.010f, 0.004f, PIN, InstanceKind::WeaponBare);
    } else {
        // Tactical Crane/SOPMOD stock with buffer tube, castle nut, cheek welds, and adjustment latch.
        b.cylinderZ({0.0f, 0.008f, -0.126f}, 0.034f, 0.014f, STEEL);                                       // castle nut
        b.cylinderZ({0.0f, 0.008f, -0.190f}, 0.027f, 0.125f, DARK);                                        // buffer tube
        b.cylinderZ({-0.015f, 0.004f, -0.242f}, 0.022f, 0.150f, polymerColor, InstanceKind::WeaponPolymer); // left cheek weld
        b.cylinderZ({0.015f, 0.004f, -0.242f}, 0.022f, 0.150f, polymerColor, InstanceKind::WeaponPolymer);  // right cheek weld
        b.polymer({0.0f, -0.004f, -0.245f}, {0.038f, 0.050f, 0.155f}, polymerColor);
        // Angled lower strut (rises forward toward buffer tube) + adjustment lever
        b.polymer({0.0f, -0.046f, -0.258f}, {0.028f, 0.020f, 0.132f}, b.tone(polymerColor, 0.85f), rotationX(-0.30f));
        b.steel({0.0f, -0.036f, -0.228f}, {0.022f, 0.014f, 0.042f}, DARK, rotationX(-0.24f)); // adjustment lever
        b.cylinderX({-0.021f, 0.000f, -0.282f}, 0.011f, 0.004f, PIN, InstanceKind::WeaponBare); // QD sling socket
        // Contoured rubber buttpad with ribs
        b.polymer({0.0f, -0.028f, -0.324f}, {0.042f, 0.106f, 0.020f}, RUBBER);
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.060f + 0.022f * static_cast<float>(i), -0.335f}, {0.036f, 0.007f, 0.005f}, BLACK,
                      Mat4{}, Shape::Box);
        }
    }
}

// Pistol grip (when slot is empty, contoured standard grip; angles backward at bottom).
void drawGrip(WeaponBuilder& b, const std::string& grip, unsigned int polymerColor) {
    const Mat4 tilt = rotationX(0.28f);
    if (grip == "grip_ergonomic") {
        b.polymer({0.0f, -0.080f, -0.075f}, {0.038f, 0.098f, 0.050f}, polymerColor, tilt);
        b.polymer({0.0f, -0.080f, -0.075f}, {0.041f, 0.068f, 0.034f}, b.tone(polymerColor, 0.82f), tilt);
        b.polymer({0.0f, -0.040f, -0.105f}, {0.042f, 0.014f, 0.030f}, polymerColor);
        b.polymer({0.0f, -0.123f, -0.089f}, {0.042f, 0.012f, 0.054f}, RUBBER, tilt);
    } else if (grip == "grip_control") {
        // Full-coverage rubberized control grip with thicker profile, finger grooves & 1st-person thumb pad.
        b.polymer({0.0f, -0.080f, -0.075f}, {0.039f, 0.098f, 0.050f}, RUBBER, tilt);
        b.polymer({0.0f, -0.080f, -0.076f}, {0.042f, 0.072f, 0.034f}, 0x282C33, tilt);
        b.polymer({0.0f, -0.040f, -0.104f}, {0.040f, 0.015f, 0.028f}, RUBBER); // beavertail backstrap
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.056f - 0.022f * f, -0.047f - 0.0063f * f}, {0.034f, 0.0085f, 0.009f}, DARK, tilt);
        }
        b.polymer({0.0f, -0.125f, -0.089f}, {0.042f, 0.012f, 0.055f}, DARK, tilt); // reinforced rubber heel
        // Dark rubber thumb pad on upper left receiver above grip (clearly visible in first-person, clear of charms!)
        b.polymer({-0.0200f, -0.022f, -0.068f}, {0.0078f, 0.018f, 0.032f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0238f, -0.022f, -0.077f + 0.009f * static_cast<float>(i)}, {0.0014f, 0.012f, 0.0034f},
                      0x323740, Mat4{}, Shape::Box);
        }
    } else {
        b.polymer({0.0f, -0.078f, -0.075f}, {0.033f, 0.092f, 0.044f}, polymerColor, tilt);
        b.polymer({0.0f, -0.080f, -0.075f}, {0.0355f, 0.064f, 0.030f}, b.tone(polymerColor, 0.82f), tilt);
        b.polymer({0.0f, -0.070f, -0.052f}, {0.022f, 0.010f, 0.007f}, polymerColor, tilt); // finger groove
        b.polymer({0.0f, -0.122f, -0.088f}, {0.036f, 0.009f, 0.046f}, RUBBER, tilt);       // baseplate
        if (grip == "grip_tape") {
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.054f - 0.025f * static_cast<float>(i), -0.068f - 0.007f * static_cast<float>(i)},
                          {0.038f, 0.012f, 0.048f}, 0x8F7F5E, tilt);
            }
            // In first-person, the hand covers the grip: the tape therefore continues on the left
            // receiver above the grip (where the thumb rests) so it remains visible in hand.
            b.polymer({-0.0210f, -0.024f, -0.080f}, {0.005f, 0.020f, 0.044f}, 0x8F7F5E);
        } else if (grip == "grip_quick_ads") {
            // Slim competition quick-ADS tape (deep charcoal with distinctive red wrap stripes).
            b.polymer({0.0f, -0.078f, -0.075f}, {0.036f, 0.082f, 0.046f}, RUBBER, tilt);
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.056f - 0.024f * static_cast<float>(i), -0.069f - 0.007f * static_cast<float>(i)},
                          {0.0385f, 0.009f, 0.0485f}, 0xC83A28, tilt);
            }
            b.polymer({-0.0210f, -0.024f, -0.080f}, {0.005f, 0.018f, 0.044f}, 0xC83A28); // thumb accent in hand
        } else if (!grip.empty()) {
            b.steel({0.0f, -0.122f, -0.088f}, {0.038f, 0.010f, 0.050f}, STEEL, tilt);
        }
    }
}

// Trigger guard, trigger, and left-side receiver markings (upgraded triggers & full-auto selector conversion).
void drawTrigger(WeaponBuilder& b, const std::string& trigger, bool fullAutoSelector) {
    const unsigned int accent = triggerAccentColor(trigger);
    b.steel({0.0f, -0.066f, -0.018f}, {0.012f, 0.0055f, 0.058f}, DARK); // trigger guard bottom
    b.steel({0.0f, -0.052f, 0.011f}, {0.012f, 0.028f, 0.006f}, DARK, rotationX(0.18f)); // guard front
    b.steel({0.0f, -0.050f, -0.022f}, {0.0055f, 0.022f, 0.0065f}, accent ? accent : PIN, rotationX(-0.22f));
    b.cylinderX({-0.0215f, -0.010f, -0.045f}, 0.011f, 0.008f, PIN, InstanceKind::WeaponBare); // fire selector axle left
    if (accent) {
        // Colored trigger pin on left receiver side: the trigger shoe itself is covered by the hand.
        b.cylinderX({-0.0215f, -0.020f, -0.022f}, 0.012f, 0.010f, accent);
        b.steel({-0.0225f, -0.020f, -0.004f}, {0.008f, 0.006f, 0.018f}, accent, Mat4{}, Shape::Box);
    }
    if (fullAutoSelector) {
        b.steel({-0.0245f, -0.010f, -0.055f}, {0.0045f, 0.008f, 0.026f}, YELLOW, rotationX(-0.6f));
        b.cylinderX({-0.0245f, -0.010f, -0.045f}, 0.012f, 0.004f, DARK);
    } else {
        b.steel({-0.0245f, -0.010f, -0.054f}, {0.0035f, 0.006f, 0.019f}, DARK, rotationX(-0.35f)); // safety
    }
}

// An optic (non-empty). Returns the sight line height (in assault rifle space).
float drawOptic(WeaponBuilder& b, const std::string& optic) {
    if (optic == "red_dot") {
        // Compact reflex frame with clamp base, flat emitter, and brightness dial.
        const float z0 = -0.010f, y = 0.0675f, top = 0.078f, a = 0.016f;
        b.steel({0.0f, 0.054f, z0}, {0.030f, 0.010f, 0.054f}, DARK);                                 // clamp base
        b.steel({-0.0160f, 0.0525f, z0}, {0.0030f, 0.0070f, 0.042f}, STEEL);                          // clamp bar
        b.cylinderX({-0.0180f, 0.0525f, z0 - 0.008f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare); // clamp screws
        b.cylinderX({-0.0180f, 0.0525f, z0 + 0.016f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, 0.0590f, z0 - 0.026f}, {0.020f, 0.003f, 0.016f}, STEEL);                       // flat emitter
        b.cylinderX({0.0215f, 0.066f, z0 - 0.002f}, 0.013f, 0.007f, STEEL);                           // brightness dial
        b.cylinderX({0.0255f, 0.066f, z0 - 0.002f}, 0.008f, 0.002f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, 0.0580f, z0}, {2.0f * a + 0.0032f, 0.0030f, 0.032f}, DARK);                    // wide base
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * a, 0.0655f, z0}, {0.0032f, 0.0140f, 0.028f}, DARK, Mat4{}, Shape::Box);   // post
            b.steel({side * (a - 0.003f), top - 0.003f, z0}, {0.0032f, 0.0100f, 0.028f}, DARK,
                    rotationZ(side * 0.25f * PI), Shape::Box);                                        // beveled corner
        }
        b.steel({0.0f, top, z0}, {2.0f * (a - 0.006f) + 0.002f, 0.0032f, 0.028f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0f, top + 0.0022f, z0}, {0.012f, 0.0014f, 0.020f}, STEEL);                         // top rib
        return y;
    }
    if (optic == "red_dot_mini") {
        // Small open window with thin frame directly on the pistol slide (M4).
        // No glass pane: a solid box would be opaque and block the target.
        const float y = 0.0665f, top = 0.0735f, a = 0.012f;
        b.steel({0.0f, 0.0535f, -0.008f}, {0.026f, 0.0075f, 0.034f}, DARK);
        b.cylinderY({-0.008f, 0.0575f, -0.019f}, 0.004f, 0.002f, PIN, InstanceKind::WeaponBare); // mount screws
        b.cylinderY({0.008f, 0.0575f, -0.019f}, 0.004f, 0.002f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, 0.0585f, -0.002f}, {2.0f * a + 0.0025f, 0.004f, 0.012f}, DARK, Mat4{}, Shape::Box);
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * a, 0.0630f, -0.002f}, {0.0025f, 0.0130f, 0.012f}, DARK, Mat4{}, Shape::Box);
            b.steel({side * (a - 0.002f), top - 0.002f, -0.002f}, {0.0025f, 0.0068f, 0.012f}, DARK,
                    rotationZ(side * 0.25f * PI), Shape::Box);                                   // beveled corner
        }
        b.steel({0.0f, top, -0.002f}, {2.0f * (a - 0.004f) + 0.002f, 0.0025f, 0.012f}, DARK, Mat4{}, Shape::Box);
        return y;
    }
    if (optic == "optic_micro") {
        // Ultralight open competition micro sight with flat skeleton mount and wide sight window.
        const float z0 = -0.008f, y = 0.0665f, top = 0.0750f, a = 0.0155f;
        b.steel({0.0f, 0.0525f, z0}, {0.025f, 0.0070f, 0.040f}, DARK);
        b.steel({0.0f, 0.0565f, z0}, {2.0f * a + 0.0024f, 0.0028f, 0.020f}, STEEL, Mat4{}, Shape::Box);
        b.steel({0.0f, 0.0575f, z0 - 0.018f}, {0.014f, 0.0026f, 0.012f}, 0xC83A28); // red micro emitter accent
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * a, 0.0645f, z0}, {0.0024f, 0.0140f, 0.014f}, DARK, Mat4{}, Shape::Box);
            b.steel({side * (a - 0.0028f), top - 0.0025f, z0}, {0.0024f, 0.0082f, 0.014f}, DARK,
                    rotationZ(side * 0.25f * PI), Shape::Box);
        }
        b.steel({0.0f, top, z0}, {2.0f * (a - 0.0055f) + 0.002f, 0.0024f, 0.014f}, DARK, Mat4{}, Shape::Box);
        b.cylinderX({0.0175f, 0.0540f, z0}, 0.0065f, 0.004f, PIN, InstanceKind::WeaponBare);
        return y;
    }
    if (optic == "holo") {
        // Holographic sight with protective hood: rear window in a hood with forward-sloping cheeks,
        // keypad below, flat battery compartment in front, large clamp screw & yellow warning label on left.
        const float y = 0.0695f, top = 0.082f, a = 0.0140f, wall = 0.0036f, outer = a + 0.5f * wall;
        const float back = -0.030f, hoodDepth = 0.028f, hoodZ = back + 0.5f * hoodDepth;
        const float hoodFront = back + hoodDepth;
        b.steel({0.0f, 0.0520f, 0.004f}, {2.0f * outer, 0.0060f, 0.068f}, DARK);                      // base
        b.steel({0.0f, 0.0558f, 0.018f}, {2.0f * outer - 0.006f, 0.0055f, 0.036f}, STEEL);            // battery compartment
        b.steel({0.0f, 0.0535f, 0.0405f}, {2.0f * outer - 0.004f, 0.0088f, 0.005f}, DARK);            // front cap
        b.bare({0.0f, 0.0535f, 0.0436f}, {0.0050f, 0.0060f, 0.0014f}, PIN);                           // latch
        // Hood: sill, two walls, beveled corners, roof. Cheeks slope down toward battery compartment in front.
        b.steel({0.0f, 0.0580f, hoodZ}, {2.0f * outer, 0.0060f, hoodDepth}, DARK, Mat4{}, Shape::Box);
        const float wallTop = top - 0.0035f, cheekTop = top - 0.002f;
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * a, 0.5f * (0.0565f + wallTop), hoodZ}, {wall, wallTop - 0.0565f, hoodDepth}, DARK,
                    Mat4{}, Shape::Box);
            b.steel({side * (a - 0.002f), top - 0.002f, hoodZ}, {wall, 0.0075f, hoodDepth}, DARK,
                    rotationZ(side * 0.25f * PI), Shape::Box);                                        // beveled corner
            b.wedge({side * a, 0.5f * (0.0570f + cheekTop), hoodFront + 0.010f}, {wall, cheekTop - 0.0570f, 0.020f},
                    DARK, rotationY(PI));                                                             // cheek
        }
        b.steel({0.0f, top, hoodZ}, {2.0f * (a - 0.004f) + 0.002f, wall, hoodDepth}, DARK, Mat4{}, Shape::Box);
        // Rear keypad below window: two arrow buttons, one round button, two screws.
        b.part({0.0f, 0.0540f, back - 0.0006f}, {0.0246f, 0.0082f, 0.0012f}, RUBBER, Mat4{}, InstanceKind::WeaponPolymer);
        for (float side : {-1.0f, 1.0f}) {
            b.part({side * 0.0072f, 0.0527f, back - 0.0015f}, {0.0060f, 0.0042f, 0.0012f}, 0x3A3F46, Mat4{},
                   InstanceKind::WeaponPolymer, Shape::Bevel);
            b.cylinderZ({side * 0.0098f, 0.0566f, back - 0.0013f}, 0.0026f, 0.0010f, PIN, InstanceKind::WeaponBare);
        }
        b.cylinderZ({0.0f, 0.0556f, back - 0.0015f}, 0.0046f, 0.0014f, 0x3A3F46, InstanceKind::WeaponPolymer);
        // Left: large slotted clamp screw, two small screws, yellow warning label on hood.
        b.cylinderX({-(outer + 0.0024f), 0.0530f, 0.010f}, 0.0100f, 0.0050f, STEEL);
        b.part({-(outer + 0.0051f), 0.0530f, 0.010f}, {0.0008f, 0.0014f, 0.0085f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.cylinderX({-(outer + 0.0004f), 0.0520f, -0.020f}, 0.0030f, 0.0020f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({-(outer + 0.0004f), 0.0520f, 0.030f}, 0.0030f, 0.0020f, PIN, InstanceKind::WeaponBare);
        b.part({-outer - 0.0002f, 0.0670f, hoodZ}, {0.0008f, 0.0062f, 0.0140f}, YELLOW, Mat4{}, InstanceKind::Normal);
        b.part({-outer - 0.0006f, 0.0689f, hoodZ}, {0.0006f, 0.0014f, 0.0120f}, BLACK, Mat4{}, InstanceKind::Normal);
        // Right: two elevation/windage adjustment screws.
        b.cylinderX({outer + 0.0006f, 0.0675f, hoodZ - 0.006f}, 0.0062f, 0.0016f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({outer + 0.0006f, 0.0675f, hoodZ + 0.006f}, 0.0062f, 0.0016f, PIN, InstanceKind::WeaponBare);
        return y;
    }
    if (optic == "thermal") {
        const float y = 0.090f;
        b.polymer({0.0f, y, 0.01f}, {0.054f, 0.054f, 0.145f}, 0x2F3A33);
        b.cylinderZ({0.0f, y, 0.086f}, 0.048f, 0.024f, DARK);
        b.cylinderZ({0.0f, y, 0.095f}, 0.051f, 0.006f, STEEL);                          // focus ring
        b.cylinderZ({0.0f, y, 0.099f}, 0.040f, 0.005f, 0x4E2E68, InstanceKind::Glass); // germanium lens
        b.cylinderZ({0.0f, y, -0.068f}, 0.038f, 0.022f, RUBBER, InstanceKind::WeaponPolymer); // eyecup
        b.cylinderZ({0.0f, y, -0.080f}, 0.028f, 0.004f, GLASS, InstanceKind::Glass);
        b.steel({0.0f, y + 0.031f, 0.0f}, {0.024f, 0.010f, 0.046f}, DARK);             // control pad
        for (int i = 0; i < 3; ++i) {
            b.cylinderY({-0.006f + 0.006f * static_cast<float>(i), y + 0.037f, 0.0f}, 0.0045f, 0.003f, PIN,
                        InstanceKind::WeaponBare); // buttons
        }
        b.steel({0.0f, 0.056f, 0.01f}, {0.032f, 0.014f, 0.095f}, DARK);
        b.cylinderX({-0.018f, 0.056f, -0.020f}, 0.008f, 0.005f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({-0.018f, 0.056f, 0.040f}, 0.008f, 0.005f, PIN, InstanceKind::WeaponBare);
        return y;
    }
    // Scope: round tube with smoothly stepped objective & ocular bells, glossy lenses, turrets, and clamp rings.
    float len = 0.17f, thick = 0.033f;
    const bool quickscope = optic == "scope_quickscope";
    if (optic == "scope_short") len = 0.12f;
    else if (quickscope) {
        len = 0.145f;
        thick = 0.034f;
    } else if (optic == "scope_long") {
        len = 0.25f;
        thick = 0.037f;
    }
    const float y = 0.088f, centerZ = 0.02f;
    b.cylinderZ({0.0f, y, centerZ}, thick, len, DARK);                                                    // main tube
    b.cylinderZ({0.0f, y, centerZ + 0.5f * len + 0.004f}, thick + 0.008f, 0.014f, DARK);                  // front taper
    b.cylinderZ({0.0f, y, centerZ + 0.5f * len + 0.024f}, thick + 0.016f, 0.036f, DARK);                  // objective
    b.cylinderZ({0.0f, y, centerZ + 0.5f * len + 0.042f}, thick + 0.009f, 0.004f, GLASS, InstanceKind::Glass); // front lens
    b.cylinderZ({0.0f, y, centerZ - 0.5f * len - 0.005f}, thick + 0.006f, 0.012f, quickscope ? BRONZE : STEEL); // zoom ring
    if (quickscope) {
        // Throw lever & bronze ring on compact optic
        b.steel({0.018f, y + 0.014f, centerZ - 0.5f * len - 0.005f}, {0.006f, 0.016f, 0.006f}, BRONZE, rotationZ(-0.6f));
        b.cylinderZ({0.0f, y, centerZ + 0.5f * len + 0.036f}, thick + 0.0175f, 0.004f, BRONZE);
    }
    b.cylinderZ({0.0f, y, centerZ - 0.5f * len - 0.020f}, thick + 0.010f, 0.024f, DARK);                  // ocular
    b.cylinderZ({0.0f, y, centerZ - 0.5f * len - 0.032f}, thick + 0.003f, 0.004f, GLASS, InstanceKind::Glass); // rear lens
    // Turrets with silver index ring
    b.cylinderY({0.0f, y + 0.5f * thick + 0.007f, centerZ}, 0.017f, 0.015f, STEEL);
    b.cylinderY({0.0f, y + 0.5f * thick + 0.003f, centerZ}, 0.018f, 0.0025f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.5f * thick + 0.007f, y, centerZ}, 0.017f, 0.015f, STEEL);
    b.cylinderX({0.5f * thick + 0.003f, y, centerZ}, 0.018f, 0.0025f, PIN, InstanceKind::WeaponBare);
    for (float z : {centerZ - 0.30f * len, centerZ + 0.30f * len}) {
        b.steel({0.0f, 0.060f, z}, {0.024f, 0.024f, 0.016f}, STEEL);
        b.cylinderZ({0.0f, y, z}, thick + 0.008f, 0.016f, STEEL);
        b.cylinderX({-0.014f, 0.056f, z}, 0.006f, 0.004f, PIN, InstanceKind::WeaponBare); // ring clamp screw
    }
    return y;
}

// Magazine at assault rifle well (offset: pulled out during reload). Returns bottom Y.
float drawMagazine(WeaponBuilder& b, const std::string& magazine, Vec3 offset) {
    float magBottom = -0.150f;
    if (magazine == "drum") {
        // Feed tower docked into magwell + cylinderZ drum housing (cartridges aligned toward barrel)
        b.steel(Vec3{0.0f, -0.064f, 0.036f} + offset, {0.028f, 0.056f, 0.056f}, DARK);
        const Vec3 drumCenter = Vec3{0.0f, -0.138f, 0.038f} + offset;
        b.cylinderZ(drumCenter, 0.116f, 0.058f, DARK);
        b.cylinderZ(drumCenter, 0.119f, 0.010f, STEEL);                                                     // center reinforcement ring
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, 0.030f}, 0.078f, 0.005f, STEEL);                          // front plate
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, 0.033f}, 0.032f, 0.004f, DARK);                           // front hub
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.030f}, 0.078f, 0.005f, STEEL);                         // rear cover plate
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.034f}, 0.038f, 0.006f, DARK);                          // rear winder boss
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.037f}, 0.016f, 0.004f, PIN, InstanceKind::WeaponBare); // winding key
        magBottom = -0.196f;
    } else if (magazine == "dual_mag") {
        const Mat4 tilt = rotationX(-0.14f);
        b.steel(Vec3{-0.015f, -0.088f, 0.037f} + offset, {0.025f, 0.125f, 0.055f}, DARK, tilt);
        b.steel(Vec3{0.017f, -0.104f, 0.039f} + offset, {0.025f, 0.125f, 0.055f}, STEEL, tilt);
        b.polymer(Vec3{0.001f, -0.110f, 0.039f} + offset, {0.064f, 0.020f, 0.061f}, 0x5A5C45, tilt);
        b.cylinderX(Vec3{-0.032f, -0.110f, 0.039f} + offset, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
        magBottom = -0.168f;
    } else if (magazine == "mag_compact") {
        // Short, light 20-round polymer compact mag with Ranger pull tab.
        b.polymer(Vec3{0.0f, -0.072f, 0.036f} + offset, {0.026f, 0.068f, 0.052f}, DARK, rotationX(-0.04f));
        b.polymer(Vec3{0.0f, -0.107f, 0.038f} + offset, {0.031f, 0.010f, 0.057f}, RUBBER, rotationX(-0.04f));
        b.steel(Vec3{0.0f, -0.118f, 0.038f} + offset, {0.018f, 0.012f, 0.022f}, PIN, rotationX(-0.04f)); // pull loop
        magBottom = -0.118f;
    } else if (magazine == "mag_fast") {
        // Standard 30-round magazine with flared fast-reload rubber bumper and accent Ranger pull loop.
        const float a = -0.22f;
        const Mat4 lowRot = rotationX(a);
        const Vec3 down{0.0f, -std::cos(a), -std::sin(a)};
        const Vec3 fwd{0.0f, -std::sin(a), std::cos(a)};
        b.steel(Vec3{0.0f, -0.074f, 0.036f} + offset, {0.027f, 0.070f, 0.054f}, DARK, rotationX(-0.08f));
        b.steel(Vec3{0.0f, -0.124f, 0.044f} + offset, {0.027f, 0.064f, 0.054f}, DARK, lowRot);
        b.steel(Vec3{0.0f, -0.098f, 0.040f} + offset, {0.0295f, 0.056f, 0.014f}, STEEL, rotationX(-0.15f), Shape::Box);
        // Flared rubberized fast-reload bumper baseplate
        const Vec3 bp = Vec3{0.0f, -0.157f, 0.053f} + offset;
        b.polymer(bp, {0.038f, 0.014f, 0.066f}, RUBBER, lowRot);
        // Sculpted U-shaped rubber Ranger pull loop in high-visibility tactical accent color
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        b.polymer(bp + down * 0.013f + fwd * 0.014f, {0.020f, 0.018f, 0.006f}, LOOP_ACCENT, lowRot);
        b.polymer(bp + down * 0.013f - fwd * 0.014f, {0.020f, 0.018f, 0.006f}, LOOP_ACCENT, lowRot);
        b.polymer(bp + down * 0.022f, {0.022f, 0.0065f, 0.035f}, LOOP_ACCENT, lowRot);
        magBottom = -0.150f;
    } else if (!magazine.empty()) {
        // Extended curved STANAG/PMAG (curved forward at bottom, seamless).
        b.polymer(Vec3{0.0f, -0.084f, 0.036f} + offset, {0.027f, 0.092f, 0.054f}, DARK, rotationX(-0.10f));
        b.polymer(Vec3{0.0f, -0.160f, 0.052f} + offset, {0.027f, 0.090f, 0.054f}, DARK, rotationX(-0.26f));
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer(Vec3{0.0f, -0.124f - 0.025f * f, 0.043f + 0.0065f * f} + offset, {0.0295f, 0.007f, 0.046f}, STEEL,
                      rotationX(-0.24f), Shape::Box);
        }
        b.steel(Vec3{0.0f, -0.204f, 0.064f} + offset, {0.032f, 0.011f, 0.060f}, STEEL, rotationX(-0.26f));
        magBottom = -0.205f;
    } else {
        // Standard 30-round magazine (cleanly curved forward, seamless transition).
        b.steel(Vec3{0.0f, -0.074f, 0.036f} + offset, {0.027f, 0.070f, 0.054f}, DARK, rotationX(-0.08f));
        b.steel(Vec3{0.0f, -0.124f, 0.044f} + offset, {0.027f, 0.064f, 0.054f}, DARK, rotationX(-0.22f));
        b.steel(Vec3{0.0f, -0.098f, 0.040f} + offset, {0.0295f, 0.056f, 0.014f}, STEEL, rotationX(-0.15f), Shape::Box);
        b.steel(Vec3{0.0f, -0.155f, 0.052f} + offset, {0.032f, 0.010f, 0.059f}, STEEL, rotationX(-0.22f));
    }
    return magBottom;
}

// Colored tag on left receiver: shows ammo type (magazine is barely visible in hand).
void drawAmmoTag(WeaponBuilder& b, unsigned int color) {
    b.polymer({-0.0245f, 0.014f, 0.070f}, {0.004f, 0.022f, 0.040f}, color);
    b.steel({-0.0245f, 0.014f, 0.070f}, {0.005f, 0.008f, 0.050f}, BLACK, Mat4{}, Shape::Box);
}

// Underbarrel part. Returns where the left hand grips (in assault rifle space).
Vec3 drawUnderbarrel(WeaponBuilder& b, WeaponModel& model, const std::string& underbarrel, float bipodRatio,
                     unsigned int polymerColor) {
    Vec3 leftHand{-0.004f, -0.030f, 0.20f};
    if (underbarrel == "vertical_grip") {
        b.steel({0.0f, -0.028f, 0.24f}, {0.030f, 0.012f, 0.038f}, DARK);
        b.cylinderX({-0.016f, -0.028f, 0.24f}, 0.006f, 0.004f, PIN, InstanceKind::WeaponBare);
        b.cylinderY({0.0f, -0.072f, 0.24f}, 0.026f, 0.082f, polymerColor, InstanceKind::WeaponPolymer);
        for (int i = 0; i < 4; ++i) {
            b.cylinderY({0.0f, -0.048f - 0.014f * static_cast<float>(i), 0.24f}, 0.0282f, 0.005f, b.tone(polymerColor, 0.78f),
                        InstanceKind::WeaponPolymer);
        }
        b.cylinderY({0.0f, -0.112f, 0.24f}, 0.029f, 0.009f, RUBBER, InstanceKind::WeaponPolymer);
        leftHand = {-0.004f, -0.072f, 0.24f};
    } else if (underbarrel == "angled_grip") {
        b.steel({0.0f, -0.028f, 0.235f}, {0.028f, 0.010f, 0.105f}, DARK);
        b.polymer({0.0f, -0.044f, 0.235f}, {0.0256f, 0.028f, 0.105f}, polymerColor, rotationX(-0.36f));
        b.polymer({0.0f, -0.044f, 0.285f}, {0.026f, 0.026f, 0.016f}, RUBBER); // front handstop
        leftHand = {-0.004f, -0.050f, 0.215f};
    } else if (underbarrel == "handstop") {
        // Ultralight CNC skeleton handstop: flat rail with curved finger hook front & barricade stop.
        b.steel({0.0f, -0.027f, 0.245f}, {0.024f, 0.007f, 0.090f}, DARK);
        b.steel({0.0f, -0.042f, 0.278f}, {0.020f, 0.026f, 0.018f}, polymerColor, rotationX(-0.42f)); // front finger hook
        b.steel({0.0f, -0.036f, 0.212f}, {0.018f, 0.016f, 0.014f}, STEEL, rotationX(0.30f));        // rear stop
        b.cylinderX({0.0f, -0.027f, 0.245f}, 0.0055f, 0.026f, PIN, InstanceKind::WeaponBare);
        leftHand = {-0.004f, -0.040f, 0.228f};
    } else if (underbarrel == "hipfire_grip") {
        // Compact, slightly forward-angled CQB vertical foregrip with rubberized grip & wide handstop flange.
        const Mat4 cqbTilt = rotationX(-0.22f);
        b.steel({0.0f, -0.028f, 0.240f}, {0.030f, 0.012f, 0.044f}, DARK);
        b.cylinderX({-0.016f, -0.028f, 0.240f}, 0.006f, 0.004f, PIN, InstanceKind::WeaponBare);
        b.polymer({0.0f, -0.038f, 0.248f}, {0.032f, 0.011f, 0.054f}, polymerColor);                   // wide handstop flange
        b.polymer({0.0f, -0.048f, 0.272f}, {0.028f, 0.018f, 0.012f}, RUBBER, rotationX(-0.32f));      // front stop lip
        b.polymer({0.0f, -0.068f, 0.246f}, {0.026f, 0.064f, 0.030f}, RUBBER, cqbTilt);                // rubberized grip
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.049f - 0.012f * f, 0.242f + 0.0027f * f}, {0.029f, 0.0055f, 0.033f},
                      b.tone(polymerColor, 0.76f), cqbTilt);
        }
        b.polymer({0.0f, -0.098f, 0.253f}, {0.029f, 0.008f, 0.034f}, DARK, cqbTilt);                  // flared base cap
        leftHand = {-0.004f, -0.068f, 0.246f};
    } else if (underbarrel == "stubby_grip") {
        // Short, chunky stability stubby grip with side finger grooves and wide rail clamp.
        b.steel({0.0f, -0.028f, 0.240f}, {0.034f, 0.013f, 0.056f}, DARK);                             // wide rail clamp
        b.cylinderX({-0.018f, -0.028f, 0.224f}, 0.0065f, 0.004f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({-0.018f, -0.028f, 0.256f}, 0.0065f, 0.004f, PIN, InstanceKind::WeaponBare);
        b.cylinderY({0.0f, -0.040f, 0.240f}, 0.036f, 0.014f, DARK);                                   // upper collar
        b.cylinderY({0.0f, -0.063f, 0.240f}, 0.034f, 0.042f, polymerColor, InstanceKind::WeaponPolymer); // chunky stubby
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.050f - 0.011f * static_cast<float>(i), 0.240f}, {0.0368f, 0.0045f, 0.024f}, RUBBER,
                      Mat4{}, Shape::Box);                                                            // side finger grooves
        }
        b.cylinderY({0.0f, -0.084f, 0.240f}, 0.036f, 0.010f, RUBBER, InstanceKind::WeaponPolymer);    // rubber cap
        b.cylinderY({0.0f, -0.090f, 0.240f}, 0.028f, 0.004f, STEEL);                                  // bottom plug
        leftHand = {-0.004f, -0.060f, 0.240f};
    } else if (underbarrel == "bipod") {
        // Two round legs with pivot block, spring rings, and rubber feet.
        const float open = std::clamp(bipodRatio, 0.0f, 1.0f);
        b.steel({0.0f, -0.030f, 0.32f}, {0.042f, 0.014f, 0.028f}, STEEL);
        b.cylinderX({0.0f, -0.034f, 0.32f}, 0.010f, 0.048f, PIN, InstanceKind::WeaponBare); // pivot axle
        for (float side : {-1.0f, 1.0f}) {
            const Mat4 joint = translation({side * 0.018f, -0.034f, 0.32f}) * rotationZ(side * 0.30f * open) *
                               rotationX(-1.45f * open);
            b.raw(joint * translation({0.0f, 0.0f, -0.07f}) * rotationX(0.5f * PI) * scaling({0.012f, 0.13f, 0.012f}),
                  DARK, InstanceKind::WeaponSteel, Shape::Cylinder);
            b.raw(joint * translation({0.0f, 0.0f, -0.155f}) * rotationX(0.5f * PI) * scaling({0.009f, 0.10f, 0.009f}),
                  PIN, InstanceKind::WeaponBare, Shape::Cylinder); // extendable inner leg
            b.raw(joint * translation({0.0f, 0.0f, -0.205f}) * scaling({0.017f, 0.013f, 0.015f}), RUBBER,
                  InstanceKind::WeaponPolymer, Shape::Bevel);
        }
    } else if (underbarrel == "grenade_launcher") {
        b.cylinderZ({0.0f, -0.052f, 0.25f}, 0.044f, 0.23f, STEEL);
        b.cylinderZ({0.0f, -0.052f, 0.185f}, 0.048f, 0.095f, polymerColor, InstanceKind::WeaponPolymer); // ribbed grip
        for (int i = 0; i < 4; ++i) {
            b.cylinderZ({0.0f, -0.052f, 0.155f + 0.020f * static_cast<float>(i)}, 0.050f, 0.006f, b.tone(polymerColor, 0.72f),
                        InstanceKind::WeaponPolymer);
        }
        b.cylinderZ({0.0f, -0.052f, 0.366f}, 0.036f, 0.006f, 0x0A0A0B, InstanceKind::Normal);
        b.steel({0.0f, -0.050f, 0.115f}, {0.030f, 0.034f, 0.050f}, DARK);
        b.steel({0.0f, 0.040f, 0.16f}, {0.006f, 0.024f, 0.004f}, YELLOW, Mat4{}, Shape::Box);
        leftHand = {-0.004f, -0.082f, 0.22f};
    } else if (underbarrel == "shotgun") {
        b.steel({0.0f, -0.028f, 0.245f}, {0.024f, 0.016f, 0.16f}, DARK); // rail clamp bridge
        b.cylinderZ({0.0f, -0.044f, 0.27f}, 0.026f, 0.30f, STEEL);
        b.cylinderZ({0.0f, -0.068f, 0.24f}, 0.020f, 0.20f, DARK);
        b.cylinderZ({0.0f, -0.068f, 0.20f}, 0.034f, 0.082f, polymerColor, InstanceKind::WeaponPolymer); // round mini pump
        b.cylinderZ({0.0f, -0.044f, 0.422f}, 0.018f, 0.006f, 0x0A0A0B, InstanceKind::Normal);
        leftHand = {-0.004f, -0.078f, 0.20f};
    } else if (!underbarrel.empty()) {
        b.polymer({0.0f, -0.045f, 0.24f}, {0.030f, 0.030f, 0.10f}, polymerColor);
    }
    (void)model;
    return leftHand;
}

// Laser or flashlight on side rail. Returns beam origin (in assault rifle space).
Vec3 drawSideRail(WeaponBuilder& b, const std::string& side) {
    if (side == "laser") {
        b.steel({-0.024f, 0.012f, 0.298f}, {0.016f, 0.016f, 0.044f}, STEEL); // side mount clamp
        b.polymer({-0.038f, 0.012f, 0.298f}, {0.021f, 0.023f, 0.060f}, DARK);
        b.cylinderZ({-0.038f, 0.016f, 0.328f}, 0.012f, 0.009f, STEEL);
        b.cylinderZ({-0.038f, 0.006f, 0.326f}, 0.009f, 0.007f, STEEL); // IR secondary lens
        b.cylinderZ({-0.038f, 0.016f, 0.333f}, 0.007f, 0.003f, 0xFF2A1E, InstanceKind::Emissive);
        b.cylinderY({-0.038f, 0.025f, 0.292f}, 0.012f, 0.005f, PIN, InstanceKind::WeaponBare); // mode dial
        return {-0.038f, 0.016f, 0.335f};
    }
    if (side == "tactical_laser") {
        // Compact tactical aim laser in slim FDE/bronze housing with green laser diode.
        b.steel({-0.024f, 0.012f, 0.302f}, {0.014f, 0.014f, 0.038f}, DARK); // side mount clamp
        b.steel({-0.036f, 0.012f, 0.302f}, {0.018f, 0.019f, 0.054f}, BRONZE);
        b.polymer({-0.036f, 0.012f, 0.280f}, {0.020f, 0.016f, 0.016f}, DARK); // rear pressure switch
        b.cylinderZ({-0.036f, 0.014f, 0.330f}, 0.011f, 0.010f, DARK);
        b.cylinderZ({-0.036f, 0.014f, 0.336f}, 0.007f, 0.003f, 0x38FF68, InstanceKind::Emissive); // green lens
        b.cylinderY({-0.036f, 0.023f, 0.302f}, 0.010f, 0.004f, PIN, InstanceKind::WeaponBare);
        return {-0.036f, 0.014f, 0.338f};
    }
    if (side == "flashlight") {
        b.steel({-0.028f, 0.012f, 0.290f}, {0.012f, 0.016f, 0.036f}, STEEL); // side mount
        b.cylinderZ({-0.040f, 0.012f, 0.290f}, 0.024f, 0.078f, DARK);
        b.cylinderZ({-0.040f, 0.012f, 0.249f}, 0.021f, 0.008f, RUBBER, InstanceKind::WeaponPolymer); // rear tailcap switch
        b.cylinderZ({-0.040f, 0.012f, 0.335f}, 0.032f, 0.020f, STEEL);                             // bezel
        b.cylinderZ({-0.040f, 0.012f, 0.327f}, 0.034f, 0.004f, DARK);                              // cooling fin
        b.cylinderZ({-0.040f, 0.012f, 0.346f}, 0.024f, 0.003f, 0xFFF4D6, InstanceKind::Emissive);
        return {-0.040f, 0.012f, 0.348f};
    }
    if (side == "counterweight") {
        // Solid milled steel/tungsten barrel counterweight block on left rail (deliberately NO emissive lens).
        b.steel({-0.024f, 0.012f, 0.298f}, {0.014f, 0.016f, 0.058f}, DARK);   // rail clamp base
        b.steel({-0.038f, 0.012f, 0.298f}, {0.022f, 0.026f, 0.072f}, 0x5A616C); // milled tungsten billet (beveled)
        b.steel({-0.0494f, 0.012f, 0.298f}, {0.0018f, 0.006f, 0.056f}, DARK, Mat4{}, Shape::Box); // side fuller groove
        b.cylinderX({-0.0495f, 0.012f, 0.278f}, 0.0085f, 0.006f, PIN, InstanceKind::WeaponBare);  // rear clamp bolt
        b.cylinderX({-0.0495f, 0.012f, 0.318f}, 0.0085f, 0.006f, PIN, InstanceKind::WeaponBare);  // front clamp bolt
        b.steel({-0.038f, 0.012f, 0.2615f}, {0.018f, 0.022f, 0.005f}, DARK);  // rear endcap
        b.steel({-0.038f, 0.012f, 0.3345f}, {0.018f, 0.022f, 0.005f}, DARK);  // front endcap
        return {-0.038f, 0.012f, 0.336f};
    }
    if (!side.empty()) b.steel({-0.038f, 0.012f, 0.30f}, {0.020f, 0.022f, 0.05f}, DARK);
    return {-0.040f, 0.012f, 0.34f};
}

// Charm mount & pendant (clean standoff lug + swivel eyelet outside the left hull wall, zero clipping).
// `wallMount` is the exact point on the weapon's outer left (-X) hull surface in weapon coordinates.
void drawCharmAt(WeaponBuilder& b, Vec3 wallMount, const std::string& model, unsigned int color,
                 float swing, float tilt, float scale) {
    const Mat4 prevBasis = b.base;
    const bool prevIdentity = b.identity;
    const Mat4 mountBasis = translation(wallMount) * scaling({scale, scale, scale});
    b.setBasis(prevIdentity ? mountBasis : prevBasis * mountBasis);

    // --- 1. Fixed mount hardware (rigidly attached to weapon hull) ---
    b.model.charmMountBegin = b.model.parts.size();
    // Base plate docked 4 mm into the receiver wall, protruding 2.5 mm outside (-X).
    b.steel({0.0008f, 0.0f, 0.0f}, {0.0066f, 0.0095f, 0.0110f}, DARK);
    // Standoff QD post extending outward in -X (gives full clearance for widest trophy charms).
    b.cylinderX({-0.0068f, 0.0f, 0.0f}, 0.0048f, 0.0104f, STEEL);
    // Brushed swivel collar flange.
    b.cylinderX({-0.0121f, 0.0f, 0.0f}, 0.0064f, 0.0026f, PIN, InstanceKind::WeaponBare);
    // Fixed outer eyelet loop ring.
    b.cylinderZ({-0.0143f, 0.0f, 0.0f}, 0.0058f, 0.0028f, PIN, InstanceKind::WeaponBare);

    // Exact hinge pivot in local mount space (15.5 mm outside wallMount, scaled by `scale`).
    const Vec3 pivotLocal{-0.0155f, -0.0016f, 0.0f};
    b.model.charmPivot = b.point(pivotLocal);
    b.model.charmOutward = normalized(transformDirection(b.base, {-1.0f, 0.0f, 0.0f}));
    b.model.charmScale = length(transformDirection(b.base, {1.0f, 0.0f, 0.0f}));

    // --- 2. Swinging charm parts (jump ring + chain + pendant, animated by CharmPendulum) ---
    b.model.charmPartBegin = b.model.parts.size();
    if (std::fabs(swing) > 1.0e-5f || std::fabs(tilt) > 1.0e-5f) {
        const Mat4 pivotRot =
            translation(pivotLocal) * rotationZ(swing) * rotationX(tilt) * translation(pivotLocal * -1.0f);
        b.setBasis(b.base * pivotRot);
    }

    // Swinging jump ring hooked through the fixed eyelet + vertical chain stem.
    b.cylinderX(pivotLocal + Vec3{0.0f, -0.0014f, 0.0f}, 0.0046f, 0.0026f, PIN, InstanceKind::WeaponBare);
    b.cylinderY(pivotLocal + Vec3{0.0f, -0.0150f, 0.0f}, 0.0026f, 0.0250f, PIN, InstanceKind::WeaponBare);

    const Vec3 c = pivotLocal + Vec3{0.0f, -0.0365f, 0.0f};
    if (model == "charm_dogtag") {
        b.bare(c + Vec3{0.0f, 0.001f, 0.002f}, {0.0028f, 0.025f, 0.016f}, color, rotationY(0.25f));
        b.bare(c + Vec3{-0.0024f, -0.001f, -0.003f}, {0.0028f, 0.025f, 0.016f}, darken(color, 0.85f),
               rotationY(-0.35f));
    } else if (model == "charm_cube") {
        const Vec3 cubeC = c + Vec3{0.0f, 0.003f, 0.0f};
        const Mat4 cubeRot = rotationY(0.6f);
        b.polymer(cubeC, {0.015f, 0.015f, 0.015f}, color, cubeRot);
        // Die pips aligned cleanly with the rotated cube faces (flush, zero Z-fighting).
        b.part(cubeC + transformDirection(cubeRot, {-0.0072f, 0.0f, 0.0f}), {0.0016f, 0.0036f, 0.0036f}, 0xF2F2F2,
               cubeRot, InstanceKind::Normal);
        b.part(cubeC + transformDirection(cubeRot, {0.0f, 0.0024f, 0.0072f}), {0.0030f, 0.0030f, 0.0016f}, 0xF2F2F2,
               cubeRot, InstanceKind::Normal);
        b.part(cubeC + transformDirection(cubeRot, {0.0f, -0.0024f, 0.0072f}), {0.0030f, 0.0030f, 0.0016f}, 0xF2F2F2,
               cubeRot, InstanceKind::Normal);
        b.part(cubeC + transformDirection(cubeRot, {-0.0032f, 0.0072f, 0.0032f}), {0.0028f, 0.0016f, 0.0028f},
               0xF2F2F2, cubeRot, InstanceKind::Normal);
    } else if (model == "charm_star") {
        for (int i = 0; i < 3; ++i) {
            b.bare(c, {0.0040f - 0.0006f * static_cast<float>(i), 0.025f, 0.0068f}, color,
                   rotationX(static_cast<float>(i) * PI / 3.0f));
        }
    } else if (model == "trophy_juggernaut_helmet") {
        // Mini Juggernaut full helmet: heavy olive-brown bomb-suit dome, hazard stripe & glowing amber visor.
        constexpr unsigned int OLIVE = 0x565440;
        constexpr unsigned int OLIVE_DARK = 0x3A382B;
        constexpr unsigned int WARN_YELLOW = 0xE6B824;
        b.cylinderY(c + Vec3{0.0f, 0.009f, 0.0f}, 0.0145f, 0.006f, OLIVE);          // upper dome
        b.cylinderY(c + Vec3{0.0f, 0.002f, 0.0f}, 0.0195f, 0.012f, OLIVE);          // main helmet
        b.cylinderY(c + Vec3{0.0f, -0.006f, 0.0f}, 0.0210f, 0.008f, OLIVE_DARK);    // heavy neck guard
        b.cylinderY(c + Vec3{0.0f, 0.006f, 0.0f}, 0.0204f, 0.0025f, WARN_YELLOW, InstanceKind::Normal); // hazard band
        // Armored visor frame + glowing visor plate (facing outward toward player)
        b.steel(c + Vec3{-0.0078f, 0.000f, 0.0f}, {0.006f, 0.0105f, 0.0145f}, DARK);
        b.part(c + Vec3{-0.0112f, 0.000f, 0.0f}, {0.002f, 0.0052f, 0.0105f}, 0xFF981A, Mat4{}, InstanceKind::Emissive);
        // Side ear cups / screws
        b.cylinderZ(c + Vec3{0.0f, -0.001f, 0.0098f}, 0.0058f, 0.0038f, PIN, InstanceKind::WeaponBare);
        b.cylinderZ(c + Vec3{0.0f, -0.001f, -0.0098f}, 0.0058f, 0.0038f, PIN, InstanceKind::WeaponBare);
    } else if (model == "trophy_red_barrel") {
        // Mini explosive barrel: crimson cylinder with metal ribs, black-yellow hazard ring & bung plugs.
        constexpr unsigned int BARREL_RED = 0xCC241C;
        constexpr unsigned int BARREL_RIM = 0x941914;
        b.cylinderY(c, 0.016f, 0.025f, BARREL_RED, InstanceKind::Normal);
        // Ribbed metal rings top, mid, bottom
        b.cylinderY(c + Vec3{0.0f, 0.012f, 0.0f}, 0.0175f, 0.0024f, BARREL_RIM, InstanceKind::WeaponSteel);
        b.cylinderY(c + Vec3{0.0f, -0.012f, 0.0f}, 0.0175f, 0.0024f, BARREL_RIM, InstanceKind::WeaponSteel);
        b.cylinderY(c + Vec3{0.0f, 0.005f, 0.0f}, 0.0172f, 0.0018f, DARK, InstanceKind::WeaponSteel);
        b.cylinderY(c + Vec3{0.0f, -0.005f, 0.0f}, 0.0172f, 0.0018f, DARK, InstanceKind::WeaponSteel);
        // Glowing yellow hazard band in center with black divider line
        b.cylinderY(c, 0.0168f, 0.0062f, 0xF2C220, InstanceKind::Emissive);
        b.cylinderY(c, 0.0171f, 0.0018f, BLACK, InstanceKind::WeaponPolymer);
        // Top bung caps
        b.cylinderY(c + Vec3{0.003f, 0.0135f, 0.002f}, 0.003f, 0.0025f, PIN, InstanceKind::WeaponBare);
        b.cylinderY(c + Vec3{-0.003f, 0.0135f, -0.002f}, 0.002f, 0.002f, PIN, InstanceKind::WeaponBare);
    } else if (model == "trophy_sniper_round") {
        // Polished .338 Lapua sniper round: brass casing + copper spitzer bullet pointing down.
        const Vec3 sc = c + Vec3{0.0f, -0.003f, 0.0f};
        constexpr unsigned int BRASS = 0xD8B044;
        constexpr unsigned int BRASS_D = 0xAD862A;
        constexpr unsigned int COPPER = 0xC86B34;
        b.cylinderY(sc + Vec3{0.0f, 0.014f, 0.0f}, 0.0085f, 0.0022f, BRASS_D, InstanceKind::WeaponBare); // rim
        b.cylinderY(sc + Vec3{0.0f, 0.012f, 0.0f}, 0.0068f, 0.0020f, DARK, InstanceKind::WeaponSteel);   // extractor groove
        b.cylinderY(sc + Vec3{0.0f, 0.004f, 0.0f}, 0.0082f, 0.0145f, BRASS, InstanceKind::WeaponBare);   // main case
        b.cylinderY(sc + Vec3{0.0f, -0.0045f, 0.0f}, 0.0068f, 0.0032f, BRASS, InstanceKind::WeaponBare); // shoulder
        b.cylinderY(sc + Vec3{0.0f, -0.0075f, 0.0f}, 0.0054f, 0.0032f, BRASS_D, InstanceKind::WeaponBare); // neck
        // Copper bullet with tapered tip
        b.cylinderY(sc + Vec3{0.0f, -0.0115f, 0.0f}, 0.0052f, 0.0055f, COPPER, InstanceKind::WeaponBare);
        b.cylinderY(sc + Vec3{0.0f, -0.0155f, 0.0f}, 0.0038f, 0.0035f, COPPER, InstanceKind::WeaponBare);
        b.cylinderY(sc + Vec3{0.0f, -0.0185f, 0.0f}, 0.0020f, 0.0030f, COPPER, InstanceKind::WeaponBare);
        b.cylinderY(sc + Vec3{0.0f, -0.0205f, 0.0f}, 0.0010f, 0.0016f, BOLT_METAL, InstanceKind::WeaponBare); // steel tip
    } else if (model == "trophy_bomber_detonator") {
        // Defused detonator: compact dark explosive pack, blinking red LED, status LED & antenna stub.
        b.polymer(c, {0.012f, 0.022f, 0.017f}, DARK);                                     // detonator housing
        b.steel(c + Vec3{0.0f, 0.004f, 0.0f}, {0.0135f, 0.0035f, 0.0182f}, 0x4A4436);       // top strap
        b.steel(c + Vec3{0.0f, -0.005f, 0.0f}, {0.0135f, 0.0035f, 0.0182f}, 0x4A4436);      // bottom strap
        // Control panel (-X facing player)
        b.part(c + Vec3{-0.0063f, 0.000f, 0.0f}, {0.0014f, 0.010f, 0.011f}, BLACK, Mat4{}, InstanceKind::WeaponPolymer);
        // Glowing red detonator LED + small orange warning LED
        b.cylinderX(c + Vec3{-0.0072f, 0.003f, 0.0025f}, 0.0036f, 0.0018f, 0xFF2018, InstanceKind::Emissive);
        b.cylinderX(c + Vec3{-0.0072f, -0.0025f, -0.0025f}, 0.0024f, 0.0016f, 0xFF981A, InstanceKind::Emissive);
        // Toggle switch & antenna stub on top
        b.cylinderY(c + Vec3{0.001f, 0.015f, 0.005f}, 0.0020f, 0.011f, PIN, InstanceKind::WeaponBare);
        b.cylinderY(c + Vec3{0.001f, 0.021f, 0.005f}, 0.0034f, 0.0026f, 0xCC2820, InstanceKind::Normal);
    } else if (model == "trophy_hardcore_skull") {
        // Hardcore skull: sharply faceted ivory/gold skull with dark eye sockets & crossed accents.
        constexpr unsigned int IVORY = 0xE6DFCC;
        constexpr unsigned int BONE_D = 0xC2B89E;
        constexpr unsigned int GOLD_ACCENT = 0xD8AE38;
        // Crossed gold accent blades behind skull (staggered in X -> zero coplanar Z-fighting)
        b.bare(c + Vec3{0.0056f, 0.000f, 0.0f}, {0.0020f, 0.026f, 0.0042f}, GOLD_ACCENT, rotationX(0.75f));
        b.bare(c + Vec3{0.0062f, 0.000f, 0.0f}, {0.0020f, 0.026f, 0.0042f}, GOLD_ACCENT, rotationX(-0.75f));
        // Cranium, brow, cheekbones, and mandible
        b.part(c + Vec3{0.0f, 0.004f, 0.0f}, {0.015f, 0.014f, 0.016f}, IVORY, Mat4{}, InstanceKind::Normal, Shape::Bevel);
        b.part(c + Vec3{-0.001f, -0.001f, 0.0f}, {0.014f, 0.007f, 0.017f}, IVORY, Mat4{}, InstanceKind::Normal, Shape::Bevel);
        b.part(c + Vec3{-0.001f, -0.0085f, 0.0f}, {0.011f, 0.0075f, 0.011f}, BONE_D, Mat4{}, InstanceKind::Normal, Shape::Bevel);
        // Deep dark eye sockets with faint ember dot + nasal cavity + teeth grooves (facing -X)
        b.part(c + Vec3{-0.0075f, 0.0015f, 0.0040f}, {0.0024f, 0.0046f, 0.0046f}, BLACK, Mat4{}, InstanceKind::WeaponPolymer);
        b.part(c + Vec3{-0.0075f, 0.0015f, -0.0040f}, {0.0024f, 0.0046f, 0.0046f}, BLACK, Mat4{}, InstanceKind::WeaponPolymer);
        b.part(c + Vec3{-0.0086f, 0.0015f, 0.0040f}, {0.0010f, 0.0016f, 0.0016f}, 0xFF3822, Mat4{}, InstanceKind::Emissive);
        b.part(c + Vec3{-0.0086f, 0.0015f, -0.0040f}, {0.0010f, 0.0016f, 0.0016f}, 0xFF3822, Mat4{}, InstanceKind::Emissive);
        b.part(c + Vec3{-0.0075f, -0.0032f, 0.0f}, {0.0022f, 0.0030f, 0.0024f}, BLACK, Mat4{}, InstanceKind::WeaponPolymer);
        for (int z = -1; z <= 1; ++z) {
            b.part(c + Vec3{-0.0066f, -0.0092f, static_cast<float>(z) * 0.0032f}, {0.0012f, 0.0042f, 0.0010f},
                   BLACK, Mat4{}, InstanceKind::WeaponPolymer);
        }
    } else if (model == "trophy_overdrive_hazard") {
        // Black-and-yellow Overdrive hazard diamond emblem with raised warning sign & brass corner rivets.
        constexpr unsigned int HAZ_YELLOW = 0xF2C220;
        constexpr unsigned int HAZ_DARK = 0x181B20;
        constexpr unsigned int HAZ_BRASS = 0xD8AE38;
        const Mat4 rot45 = rotationX(0.785398f);
        b.part(c, {0.0048f, 0.022f, 0.022f}, HAZ_DARK, rot45, InstanceKind::WeaponSteel, Shape::Bevel);
        b.part(c + Vec3{-0.0028f, 0.0f, 0.0f}, {0.0014f, 0.0165f, 0.0165f}, HAZ_YELLOW, rot45,
               InstanceKind::Emissive, Shape::Bevel);
        b.part(c + Vec3{0.0028f, 0.0f, 0.0f}, {0.0014f, 0.0165f, 0.0165f}, HAZ_YELLOW, rot45,
               InstanceKind::Emissive, Shape::Bevel);
        // Warning exclamation mark on both sides (staggered outside yellow plates -> no Z-fighting)
        for (float sx : {-0.0038f, 0.0038f}) {
            b.part(c + Vec3{sx, 0.0025f, 0.0f}, {0.0010f, 0.0076f, 0.0026f}, HAZ_DARK, Mat4{},
                   InstanceKind::WeaponPolymer);
            b.part(c + Vec3{sx, -0.0045f, 0.0f}, {0.0010f, 0.0026f, 0.0026f}, HAZ_DARK, Mat4{},
                   InstanceKind::WeaponPolymer);
        }
        // Brass corner rivets at the four diamond tips
        for (const Vec3& off : {Vec3{0.0f, 0.0115f, 0.0f}, Vec3{0.0f, -0.0115f, 0.0f},
                                Vec3{0.0f, 0.0f, 0.0115f}, Vec3{0.0f, 0.0f, -0.0115f}}) {
            b.cylinderX(c + off, 0.0018f, 0.0056f, HAZ_BRASS, InstanceKind::WeaponBare);
        }
    } else if (model == "trophy_mini_cannon") {
        // Miniature fortress artillery cannon: armored steel pedestal, brass trunnions, tapered barrel & glowing amber muzzle ring.
        constexpr unsigned int GUNMETAL = 0x2A313C;
        constexpr unsigned int ARMOR_DARK = 0x1A1F26;
        constexpr unsigned int BRASS = 0xE8A638;
        constexpr unsigned int AMBER_GLOW = 0xFFB838;
        // Pedestal base & angled carriage cheeks
        b.part(c + Vec3{0.0f, -0.0095f, 0.0f}, {0.011f, 0.0040f, 0.015f}, ARMOR_DARK, Mat4{},
               InstanceKind::WeaponSteel, Shape::Bevel);
        b.part(c + Vec3{-0.0042f, -0.0040f, 0.0f}, {0.0024f, 0.0095f, 0.010f}, GUNMETAL, Mat4{},
               InstanceKind::WeaponSteel, Shape::Bevel);
        b.part(c + Vec3{0.0042f, -0.0040f, 0.0f}, {0.0024f, 0.0095f, 0.010f}, GUNMETAL, Mat4{},
               InstanceKind::WeaponSteel, Shape::Bevel);
        // Brass trunnion axle & top suspension lug docking cleanly into the charm chain stem (c.y + 0.0090)
        b.cylinderX(c + Vec3{0.0f, 0.0005f, 0.0f}, 0.0026f, 0.0135f, BRASS, InstanceKind::WeaponBare);
        b.cylinderY(c + Vec3{0.0f, 0.0072f, 0.0f}, 0.0034f, 0.0076f, BRASS, InstanceKind::WeaponBare);
        // Breech block + recoil cradle + main cannon barrel (pitched slightly upward along +Z)
        const Mat4 elev = rotationX(-0.22f);
        const Mat4 elevCylZ = elev * rotationX(0.5f * PI);
        b.part(c + Vec3{0.0f, 0.0010f, -0.0065f}, {0.0085f, 0.0085f, 0.0085f}, GUNMETAL, elev,
               InstanceKind::WeaponSteel, Shape::Bevel);
        b.part(c + Vec3{0.0f, 0.0022f, 0.0010f}, {0.0072f, 0.0125f, 0.0072f}, BRASS, elevCylZ,
               InstanceKind::WeaponBare, Shape::Cylinder);
        b.part(c + Vec3{0.0f, 0.0042f, 0.0095f}, {0.0052f, 0.0115f, 0.0052f}, GUNMETAL, elevCylZ,
               InstanceKind::WeaponSteel, Shape::Cylinder);
        // Slotted heavy muzzle brake & subtle glowing amber sight collar
        b.part(c + Vec3{0.0f, 0.0058f, 0.0158f}, {0.0076f, 0.0070f, 0.0042f}, ARMOR_DARK, elev,
               InstanceKind::WeaponSteel, Shape::Bevel);
        b.part(c + Vec3{0.0f, 0.0032f, 0.0052f}, {0.0078f, 0.0020f, 0.0078f}, AMBER_GLOW, elevCylZ,
               InstanceKind::Emissive, Shape::Cylinder);
    } else {
        b.steel(c + Vec3{0.0f, 0.002f, 0.0f}, {0.006f, 0.022f, 0.016f}, color);
    }

    b.model.charmPartEnd = b.model.parts.size();
    b.model.hasCharm = b.model.charmPartEnd > b.model.charmPartBegin;
    b.base = prevBasis;
    b.identity = prevIdentity;
}

void drawCharm(WeaponBuilder& b, const std::string& model, unsigned int color, float swing, float tilt) {
    drawCharmAt(b, M4_CHARM, model, color, swing, tilt, 1.0f);
}

// Single forearm with sleeve, cuff, tactical watch (left), and glove with knuckle guard (M5b).
void drawPlayerForearm(WeaponBuilder& b, Vec3 center, const Mat4& rot, float length, float thickness, bool left) {
    const Mat4 basis = translation(center) * rot;
    b.raw(basis * scaling({thickness, thickness * 0.94f, length}), SLEEVE, InstanceKind::Normal, Shape::Bevel);
    b.raw(basis * translation({0.0f, 0.0f, 0.5f * length - 0.022f}) * scaling({thickness * 1.05f, thickness * 0.98f, 0.040f}),
          CUFF, InstanceKind::WeaponPolymer, Shape::Bevel);
    if (left) {
        const float watchZ = 0.5f * length - 0.036f;
        b.raw(basis * translation({0.0f, 0.0f, watchZ}) * scaling({thickness * 1.09f, thickness * 1.02f, 0.018f}),
              0x1A1B1D, InstanceKind::WeaponPolymer, Shape::Bevel);
        b.raw(basis * translation({0.0f, 0.5f * thickness + 0.003f, watchZ}) * scaling({0.026f, 0.009f, 0.026f}),
              0x282C32, InstanceKind::WeaponSteel, Shape::Cylinder);
        b.raw(basis * translation({0.0f, 0.5f * thickness + 0.008f, watchZ}) * scaling({0.019f, 0.002f, 0.019f}),
              0x14262E, InstanceKind::Glass, Shape::Cylinder);
    }
}

// Hands and forearms of a long gun: right hand on grip (in weapon space), left hand forward (M5b).
void drawLongGunHands(WeaponBuilder& b, Vec3 rightHand, Vec3 leftHand) {
    const Vec3 v = rightHand - Vec3{0.004f, -0.078f, -0.078f};
    const Mat4 rRot = rotationX(0.28f);
    b.polymer(Vec3{0.004f, -0.078f, -0.078f} + v, {0.052f, 0.072f, 0.056f}, GLOVE, rRot);
    b.polymer(Vec3{0.029f, -0.076f, -0.068f} + v, {0.008f, 0.052f, 0.026f}, KNUCKLE, rRot);
    b.polymer(Vec3{-0.018f, -0.044f, -0.088f} + v, {0.018f, 0.018f, 0.042f}, GLOVE, rotationY(0.25f));
    drawPlayerForearm(b, Vec3{0.050f, -0.150f, -0.215f} + v, rotationY(-0.30f) * rotationX(-0.45f), 0.32f, 0.062f, false);

    b.polymer(leftHand, {0.058f, 0.042f, 0.088f}, GLOVE);
    b.polymer(leftHand + Vec3{-0.029f, 0.004f, 0.014f}, {0.008f, 0.024f, 0.046f}, KNUCKLE);
    b.polymer(leftHand + Vec3{-0.022f, 0.022f, -0.010f}, {0.018f, 0.016f, 0.046f}, GLOVE, rotationX(0.20f));
    drawPlayerForearm(b, leftHand + Vec3{-0.1195f, -0.1298f, -0.2102f}, rotationY(0.52f) * rotationX(-0.52f), 0.50f,
                      0.062f, true);
}

} // namespace milly
