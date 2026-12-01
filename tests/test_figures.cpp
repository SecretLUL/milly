#include <doctest/doctest.h>

#include "core/figures.h"

#include <cmath>
#include <set>

using namespace milly;

namespace {

// The eight corners of the unit cube that each part transforms.
struct Bounds {
    float minY = 1e9f, maxY = -1e9f;
    float maxDist = 0.0f; // largest horizontal distance to the figure position
};

Bounds measure(const FigurePose& pose, Vec3 pos) {
    Bounds b;
    for (const FigurePart& part : pose) {
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 local{(corner & 1) ? 0.5f : -0.5f, (corner & 2) ? 0.5f : -0.5f, (corner & 4) ? 0.5f : -0.5f};
            const Vec3 p = transformPoint(part.world, local);
            b.minY = std::min(b.minY, p.y);
            b.maxY = std::max(b.maxY, p.y);
            const float dx = p.x - pos.x, dz = p.z - pos.z;
            b.maxDist = std::max(b.maxDist, std::sqrt(dx * dx + dz * dz));
        }
    }
    return b;
}

} // namespace

TEST_CASE("Figure: consists of 15 distinct parts") {
    CHECK(PARTS_PER_FIGURE == 15);
    const FigurePose pose = computePose(Figure{});
    std::set<BodyPartKind> kinds;
    for (const FigurePart& part : pose) kinds.insert(part.kind);
    CHECK(kinds.size() == 15);
}

TEST_CASE("Figure: human-sized, above ground, and compact in every walk phase") {
    for (int step = 0; step < 64; ++step) {
        Figure f;
        f.pos = {3.0f, 0.0f, -2.0f};
        f.yaw = 0.7f;
        f.walkPhase = 2.0f * PI * static_cast<float>(step) / 64.0f;
        const Bounds b = measure(computePose(f), f.pos);
        CAPTURE(step);
        CHECK(b.maxY > 1.65f);      // at least 1.65 m tall
        CHECK(b.maxY < 1.95f);      // at most 1.95 m tall
        CHECK(b.minY > -0.06f);     // no part buried deep in the ground
        CHECK(b.minY < 0.15f);      // at least one foot is close to the ground
        CHECK(b.maxDist < 1.1f);    // nothing flies away
    }
}

TEST_CASE("Figure: walk cycle repeats after one stride") {
    Figure a, b;
    a.walkPhase = 0.4f;
    b.walkPhase = 0.4f + 2.0f * PI;
    const FigurePose pa = computePose(a), pb = computePose(b);
    for (int i = 0; i < PARTS_PER_FIGURE; ++i) {
        for (int k = 0; k < 16; ++k) CHECK(pa[i].world.m[k] == doctest::Approx(pb[i].world.m[k]).epsilon(0.001));
    }
}

TEST_CASE("Figure: legs move in opposite directions") {
    Figure f;
    f.walkPhase = PI / 2.0f; // left leg all the way forward
    const FigurePose pose = computePose(f);
    float zLeft = 0.0f, zRight = 0.0f;
    for (const FigurePart& part : pose) {
        if (part.kind == BodyPartKind::ThighLeft) zLeft = transformPoint(part.world, {}).z;
        if (part.kind == BodyPartKind::ThighRight) zRight = transformPoint(part.world, {}).z;
    }
    CHECK(zLeft > 0.03f);   // front (figure faces +Z)
    CHECK(zRight < -0.03f); // back
}

TEST_CASE("Figure: position and yaw move the entire figure") {
    Figure a;
    Figure b;
    b.pos = {10.0f, 0.0f, 5.0f};
    const FigurePose pa = computePose(a), pb = computePose(b);
    for (int i = 0; i < PARTS_PER_FIGURE; ++i) {
        const Vec3 ma = transformPoint(pa[i].world, {});
        const Vec3 mb = transformPoint(pb[i].world, {});
        CHECK(mb.x - ma.x == doctest::Approx(10.0f));
        CHECK(mb.y - ma.y == doctest::Approx(0.0f));
        CHECK(mb.z - ma.z == doctest::Approx(5.0f));
    }

    // Rotated 180 degrees, the weapon points in the opposite direction.
    Figure c;
    c.yaw = PI;
    const Vec3 weaponA = transformPoint(computePose(a)[14].world, {});
    const Vec3 weaponC = transformPoint(computePose(c)[14].world, {});
    CHECK(weaponA.z > 0.2f);
    CHECK(weaponC.z < -0.2f);
}

TEST_CASE("Figure: interpolated state lies between two ticks") {
    Figure a, b;
    a.pos = {0.0f, 0.0f, 0.0f};
    b.pos = {2.0f, 0.0f, 4.0f};
    a.walkPhase = 1.0f;
    b.walkPhase = 2.0f;
    const Figure m = lerp(a, b, 0.25f);
    CHECK(m.pos.x == doctest::Approx(0.5f));
    CHECK(m.pos.z == doctest::Approx(1.0f));
    CHECK(m.walkPhase == doctest::Approx(1.25f));
}
