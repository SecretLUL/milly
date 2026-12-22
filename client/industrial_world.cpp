#include "client/industrial_world.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

// Color palette for the industrial yard (more natural and warmer than the gray test map).
constexpr unsigned int ASPHALT_FLOOR = 0x454A51;
constexpr unsigned int CONCRETE_FENCE = 0x73767A;
constexpr unsigned int CONCRETE_HALL = 0x80878E;
constexpr unsigned int CONCRETE_OFFICE = 0xBDB4A3;
constexpr unsigned int CONCRETE_CEILING = 0x9B9588;
constexpr unsigned int CONCRETE_BARRIER = 0x919496;
constexpr unsigned int STEEL_DARK = 0x4A515A;
constexpr unsigned int STEEL_LIGHT = 0x6B727C;
constexpr unsigned int RAILING_YELLOW = 0xD4A12A;
constexpr unsigned int WOOD_LIGHT = 0xA8885C;
constexpr unsigned int WOOD_DARK = 0x876B45;
constexpr unsigned int PIPE_RUST = 0x7E5E42;
constexpr unsigned int TANK_COLOR = 0xC4C2B8;
constexpr unsigned int WARN_YELLOW = 0xE2AE28;
constexpr unsigned int WARN_BLACK = 0x1F2124;
constexpr unsigned int WARN_RED = 0xB8322A;
constexpr unsigned int LAMP_WARM = 0xFFE6B0;

void addPart(std::vector<Instance>& list, const Mat4& transform, unsigned int color,
             InstanceKind kind = InstanceKind::Normal, Shape shape = Shape::Box) {
    list.push_back(makeInstance(transform, color, kind, shape));
}

void box(std::vector<Instance>& list, Vec3 center, Vec3 size, unsigned int color,
         InstanceKind kind = InstanceKind::Normal, Shape shape = Shape::Box, float yaw = 0.0f) {
    Mat4 m = translation(center);
    if (std::fabs(yaw) > 1.0e-4f) m = m * rotationY(yaw);
    addPart(list, m * scaling(size), color, kind, shape);
}

// Cylinder from point a to point b with diameter d.
void pipeSegment(std::vector<Instance>& list, Vec3 a, Vec3 b, float diameter, unsigned int color,
                 InstanceKind kind = InstanceKind::Rust) {
    const Vec3 d = b - a;
    const float len = length(d);
    if (len < 1.0e-3f) return;
    const Vec3 y = d * (1.0f / len);
    Vec3 x = cross(std::fabs(y.y) > 0.95f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, y);
    x = normalized(x);
    const Vec3 z = cross(x, y);
    const Vec3 center = (a + b) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * diameter, m.m[1] = x.y * diameter, m.m[2] = x.z * diameter;
    m.m[4] = y.x * len, m.m[5] = y.y * len, m.m[6] = y.z * len;
    m.m[8] = z.x * diameter, m.m[9] = z.y * diameter, m.m[10] = z.z * diameter;
    m.m[12] = center.x, m.m[13] = center.y, m.m[14] = center.z;
    addPart(list, m, color, kind, Shape::Cylinder);
}

// Replaces a solid railing block with an open steel railing.
void buildOpenRailing(std::vector<Instance>& list, const Block& b) {
    const bool alongX = b.size.x >= b.size.z;
    const float len = alongX ? b.size.x : b.size.z;
    const float bottom = b.center.y - 0.5f * b.size.y;
    const float top = b.center.y + 0.5f * b.size.y;
    const Vec3 dir = alongX ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 a = Vec3{b.center.x, 0.0f, b.center.z} - dir * (0.5f * len);
    const Vec3 e = Vec3{b.center.x, 0.0f, b.center.z} + dir * (0.5f * len);

    // Top handrail, middle bar, and narrow toe-board at the bottom.
    pipeSegment(list, a + Vec3{0, top - 0.03f, 0}, e + Vec3{0, top - 0.03f, 0}, 0.055f, RAILING_YELLOW, InstanceKind::Normal);
    pipeSegment(list, a + Vec3{0, bottom + 0.52f, 0}, e + Vec3{0, bottom + 0.52f, 0}, 0.035f, RAILING_YELLOW, InstanceKind::Normal);
    // Toe-board slightly shorter so perpendicular railings do not z-fight at corners.
    const float boardLen = std::max(len - 0.04f, 0.04f);
    box(list, {b.center.x, bottom + 0.06f, b.center.z},
        alongX ? Vec3{boardLen, 0.12f, 0.04f} : Vec3{0.04f, 0.12f, boardLen}, STEEL_DARK, InstanceKind::Grate);

    // Vertical posts roughly every 1.8 m.
    const int bays = std::max(1, static_cast<int>(std::round(len / 1.8f)));
    for (int i = 0; i <= bays; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(bays);
        const Vec3 p = a + dir * (len * u);
        pipeSegment(list, p + Vec3{0, bottom, 0}, p + Vec3{0, top - 0.02f, 0}, 0.045f, RAILING_YELLOW, InstanceKind::Normal);
    }
}

// Detailed low-poly forklift (fits inside the collision hull).
void buildForklift(std::vector<Instance>& list, Vec3 floorCenter) {
    const float x = floorCenter.x, y = floorCenter.y, z = floorCenter.z;
    // Body & counterweight
    box(list, {x, y + 0.62f, z - 0.15f}, {1.12f, 0.72f, 1.55f}, RAILING_YELLOW, InstanceKind::Normal, Shape::Bevel);
    box(list, {x, y + 0.55f, z - 0.85f}, {1.16f, 0.68f, 0.36f}, STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    // 4 round wheels (oriented along X)
    for (float sx : {-0.54f, 0.54f}) {
        for (float sz : {-0.62f, 0.48f}) {
            const float r = sz > 0 ? 0.54f : 0.44f;
            pipeSegment(list, {x + sx - 0.10f, y + 0.5f * r, z + sz}, {x + sx + 0.10f, y + 0.5f * r, z + sz}, r,
                        WARN_BLACK, InstanceKind::Normal);
            pipeSegment(list, {x + sx - 0.11f, y + 0.5f * r, z + sz}, {x + sx + 0.11f, y + 0.5f * r, z + sz}, r * 0.46f,
                        STEEL_LIGHT, InstanceKind::Grate);
        }
    }
    // Seat & steering wheel
    box(list, {x, y + 1.10f, z - 0.32f}, {0.48f, 0.16f, 0.44f}, WARN_BLACK, InstanceKind::Normal, Shape::Bevel);
    box(list, {x, y + 1.38f, z - 0.52f}, {0.46f, 0.46f, 0.12f}, WARN_BLACK, InstanceKind::Normal, Shape::Bevel);
    pipeSegment(list, {x, y + 0.96f, z + 0.18f}, {x, y + 1.38f, z + 0.02f}, 0.05f, STEEL_DARK, InstanceKind::Normal);
    // Roll cage (4 posts + roof + yellow beacon)
    for (float sx : {-0.48f, 0.48f}) {
        pipeSegment(list, {x + sx, y + 0.95f, z - 0.72f}, {x + sx, y + 1.96f, z - 0.60f}, 0.055f, WARN_BLACK, InstanceKind::Normal);
        pipeSegment(list, {x + sx, y + 0.95f, z + 0.42f}, {x + sx, y + 1.96f, z + 0.32f}, 0.055f, WARN_BLACK, InstanceKind::Normal);
    }
    box(list, {x, y + 1.98f, z - 0.14f}, {1.04f, 0.06f, 1.04f}, WARN_BLACK, InstanceKind::Grate);
    box(list, {x, y + 2.07f, z - 0.56f}, {0.13f, 0.14f, 0.13f}, WARN_YELLOW, InstanceKind::Emissive, Shape::Cylinder);
    // Front mast (+Z) + 2 forks
    for (float sx : {-0.34f, 0.34f}) {
        box(list, {x + sx, y + 1.15f, z + 0.66f}, {0.10f, 1.95f, 0.12f}, STEEL_DARK, InstanceKind::Grate);
        box(list, {x + sx * 0.95f, y + 0.10f, z + 1.00f}, {0.12f, 0.05f, 0.62f}, STEEL_LIGHT, InstanceKind::Rust);
    }
    box(list, {x, y + 0.42f, z + 0.70f}, {0.82f, 0.48f, 0.08f}, STEEL_DARK, InstanceKind::Grate);
}

// Large round industrial tank (visually replaces the 6-box octagon in the tank yard).
// ladderAngle: direction around cylinder in radians (0 = +X east, PI = -X west, -PI/2 = -Z north).
void buildRoundTank(std::vector<Instance>& list, float x, float z, float radius, float height, float ladderAngle = PI) {
    // Main body (cylinder) + top rim + flat roof + base ring
    box(list, {x, 0.18f, z}, {2.0f * radius + 0.30f, 0.36f, 2.0f * radius + 0.30f}, CONCRETE_BARRIER, InstanceKind::Concrete,
        Shape::Cylinder);
    box(list, {x, 0.5f * height, z}, {2.0f * radius, height, 2.0f * radius}, TANK_COLOR, InstanceKind::Rust, Shape::Cylinder);
    box(list, {x, height + 0.15f, z}, {2.0f * radius * 0.92f, 0.30f, 2.0f * radius * 0.92f}, STEEL_LIGHT, InstanceKind::Rust,
        Shape::Cylinder);
    // Warning band and reinforcement rings
    box(list, {x, 1.35f, z}, {2.0f * radius + 0.07f, 0.32f, 2.0f * radius + 0.07f}, WARN_RED, InstanceKind::Normal, Shape::Cylinder);
    for (float ry : {3.8f, 6.2f}) {
        box(list, {x, ry, z}, {2.0f * radius + 0.06f, 0.10f, 2.0f * radius + 0.06f}, STEEL_DARK, InstanceKind::Rust, Shape::Cylinder);
    }
    // Vertical ladder positioned on the outward side (clear of connecting pipes)
    const float ca = std::cos(ladderAngle), sa = std::sin(ladderAngle);
    const float outR = radius + 0.10f;
    const Vec3 lBase{x + ca * outR, 0.0f, z + sa * outR};
    const Vec3 lTang{-sa * 0.22f, 0.0f, ca * 0.22f};
    const Vec3 lA = lBase - lTang;
    const Vec3 lB = lBase + lTang;
    pipeSegment(list, {lA.x, 0.2f, lA.z}, {lA.x, height + 0.9f, lA.z}, 0.04f, STEEL_DARK, InstanceKind::Grate);
    pipeSegment(list, {lB.x, 0.2f, lB.z}, {lB.x, height + 0.9f, lB.z}, 0.04f, STEEL_DARK, InstanceKind::Grate);
    for (float sy = 0.6f; sy < height + 0.5f; sy += 0.45f) {
        pipeSegment(list, {lA.x, sy, lA.z}, {lB.x, sy, lB.z}, 0.025f, STEEL_LIGHT, InstanceKind::Normal);
    }
    // Roof vent pipe
    box(list, {x + 0.6f, height + 0.75f, z - 0.4f}, {0.36f, 0.95f, 0.36f}, STEEL_DARK, InstanceKind::Rust, Shape::Cylinder);
}

// Stack of wooden pallets (flat decoration without collision beside crates and on the ramp).
void buildPalletStack(std::vector<Instance>& list, float x, float y, float z, int count, float yaw) {
    for (int i = 0; i < count; ++i) {
        const float py = y + 0.14f * static_cast<float>(i);
        const Mat4 base = translation({x, py, z}) * rotationY(yaw + 0.04f * static_cast<float>(i));
        for (float sx : {-0.48f, 0.0f, 0.48f}) {
            addPart(list, base * translation({sx, 0.045f, 0.0f}) * scaling({0.10f, 0.09f, 0.96f}), WOOD_DARK, InstanceKind::Wood);
        }
        for (float sz : {-0.40f, -0.20f, 0.0f, 0.20f, 0.40f}) {
            addPart(list, base * translation({0.0f, 0.11f, sz}) * scaling({1.16f, 0.03f, 0.14f}), WOOD_LIGHT, InstanceKind::Wood);
        }
    }
}

// Yellow-black protective bollard (cylinder).
void buildBollard(std::vector<Instance>& list, float x, float y, float z) {
    box(list, {x, y + 0.45f, z}, {0.16f, 0.90f, 0.16f}, WARN_YELLOW, InstanceKind::Normal, Shape::Cylinder);
    box(list, {x, y + 0.66f, z}, {0.175f, 0.14f, 0.175f}, WARN_BLACK, InstanceKind::Normal, Shape::Cylinder);
    box(list, {x, y + 0.26f, z}, {0.175f, 0.14f, 0.175f}, WARN_BLACK, InstanceKind::Normal, Shape::Cylinder);
}

// Industrial generator / transformer housing (3.2 x 2.2 x 1.7 m, fits exact collision block).
void buildGenerator(std::vector<Instance>& list, const Block& b) {
    const Mat4 base = b.transform();
    // Steel base flush with floor (-1.10 .. -0.86)
    addPart(list, base * translation({0.0f, -0.98f, 0.0f}) * scaling({3.20f, 0.24f, 1.70f}),
            STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    // Main housing (-0.86 .. +1.06)
    addPart(list, base * translation({0.0f, 0.10f, 0.0f}) * scaling({3.06f, 1.92f, 1.56f}),
            0x5A6E58, InstanceKind::Normal, Shape::Bevel);
    // Rain hood on top (+1.06 .. +1.10)
    addPart(list, base * translation({0.0f, 1.08f, 0.0f}) * scaling({3.14f, 0.04f, 1.64f}),
            STEEL_DARK, InstanceKind::Rust);
    // Ventilation louvers & yellow warning stripes on both long sides
    for (float sz : {-1.0f, 1.0f}) {
        for (float gx : {-0.75f, 0.55f}) {
            addPart(list, base * translation({gx, 0.20f, sz * 0.80f}) * scaling({0.95f, 0.85f, 0.04f}),
                    WARN_BLACK, InstanceKind::Grate);
        }
        addPart(list, base * translation({0.0f, -0.66f, sz * 0.80f}) * scaling({2.88f, 0.14f, 0.03f}),
                WARN_YELLOW, InstanceKind::Normal);
    }
    // Control panel + green status LED on the front (+X)
    addPart(list, base * translation({1.55f, 0.15f, 0.0f}) * scaling({0.04f, 0.72f, 0.68f}),
            STEEL_LIGHT, InstanceKind::Grate);
    addPart(list, base * translation({1.58f, 0.36f, 0.18f}) * scaling({0.03f, 0.07f, 0.07f}),
            0x44E066, InstanceKind::Emissive);
    // Exhaust muffler + short tailpipe on the roof
    addPart(list, base * translation({-0.70f, 1.26f, 0.0f}) * rotationZ(0.5f * PI) * scaling({0.28f, 0.84f, 0.28f}),
            PIPE_RUST, InstanceKind::Rust, Shape::Cylinder);
    addPart(list, base * translation({-1.02f, 1.32f, 0.0f}) * scaling({0.12f, 0.44f, 0.12f}),
            STEEL_DARK, InstanceKind::Rust, Shape::Cylinder);
    addPart(list, base * translation({-0.38f, 1.16f, 0.0f}) * scaling({0.10f, 0.14f, 0.10f}),
            STEEL_DARK, InstanceKind::Rust, Shape::Cylinder);
}

// Roll-off dumpster / industrial debris skip (3.6 x 1.55 x 1.8 m, exact collision hull).
void buildDumpster(std::vector<Instance>& list, const Block& b) {
    const Mat4 base = b.transform();
    // Two steel skids at the bottom (-0.775 .. -0.655)
    for (float sz : {-0.62f, 0.62f}) {
        addPart(list, base * translation({0.0f, -0.715f, sz}) * scaling({3.52f, 0.12f, 0.16f}),
                STEEL_DARK, InstanceKind::Rust);
    }
    // Dumpster body (-0.655 .. +0.695)
    addPart(list, base * translation({0.0f, 0.02f, 0.0f}) * scaling({3.44f, 1.35f, 1.68f}),
            0x3D6278, InstanceKind::Rust, Shape::Bevel);
    // Top steel frame without corner overlap (+0.695 .. +0.775)
    for (float sz : {-0.84f, 0.84f}) {
        addPart(list, base * translation({0.0f, 0.735f, sz}) * scaling({3.56f, 0.08f, 0.10f}),
                STEEL_DARK, InstanceKind::Rust);
    }
    for (float sx : {-1.73f, 1.73f}) {
        addPart(list, base * translation({sx, 0.735f, 0.0f}) * scaling({0.10f, 0.08f, 1.58f}),
                STEEL_DARK, InstanceKind::Rust);
    }
    // Dark rubble/scrap fill just below the rim
    addPart(list, base * translation({0.0f, 0.62f, 0.0f}) * scaling({3.26f, 0.12f, 1.48f}),
            0x363A3F, InstanceKind::Concrete);
    // Vertical stiffening ribs on both long sides
    for (float sz : {-0.86f, 0.86f}) {
        for (float rx : {-1.20f, -0.60f, 0.0f, 0.60f, 1.20f}) {
            addPart(list, base * translation({rx, 0.02f, sz}) * scaling({0.08f, 1.26f, 0.05f}),
                    0x335368, InstanceKind::Rust);
        }
    }
    // Yellow hook bar on the front (+X)
    addPart(list, base * translation({1.76f, -0.10f, 0.0f}) * scaling({0.08f, 0.72f, 0.36f}),
            WARN_YELLOW, InstanceKind::Normal);
}

// Large standing wooden cable reel (1.6 x 1.65 x 1.1 m, exact collision hull).
void buildCableReel(std::vector<Instance>& list, const Block& b) {
    const Mat4 base = b.transform();
    // Two round wooden flange discs (along local Z axis)
    for (float sz : {-0.45f, 0.45f}) {
        addPart(list, base * translation({0.0f, -0.025f, sz}) * rotationX(0.5f * PI) * scaling({1.60f, 0.14f, 1.60f}),
                WOOD_LIGHT, InstanceKind::Wood, Shape::Cylinder);
    }
    // Wound dark heavy power cable between flanges
    addPart(list, base * translation({0.0f, -0.025f, 0.0f}) * rotationX(0.5f * PI) * scaling({1.16f, 0.76f, 1.16f}),
            0x26292E, InstanceKind::Corrugated, Shape::Cylinder);
    // Center steel axle
    addPart(list, base * translation({0.0f, -0.025f, 0.0f}) * rotationX(0.5f * PI) * scaling({0.26f, 1.08f, 0.26f}),
            STEEL_DARK, InstanceKind::Rust, Shape::Cylinder);
    // Two wooden chocks on the floor to prevent rolling
    for (float sx : {-0.58f, 0.58f}) {
        addPart(list, base * translation({sx, -0.745f, 0.0f}) * scaling({0.26f, 0.16f, 0.92f}),
                WOOD_DARK, InstanceKind::Wood);
    }
}

// Man-high concrete partition wall with steel rail and yellow warning stripe (arbitrary width, 2.2 x 0.5 m).
void buildConcreteWall(std::vector<Instance>& list, const Block& b) {
    const Mat4 base = b.transform();
    const float len = b.size.x;
    addPart(list, base * translation({0.0f, -0.98f, 0.0f}) * scaling({len, 0.24f, 0.50f}),
            CONCRETE_BARRIER, InstanceKind::Concrete);
    addPart(list, base * translation({0.0f, 0.06f, 0.0f}) * scaling({len - 0.04f, 1.84f, 0.42f}),
            CONCRETE_HALL, InstanceKind::Concrete, Shape::Bevel);
    addPart(list, base * translation({0.0f, 1.04f, 0.0f}) * scaling({len, 0.12f, 0.46f}),
            STEEL_DARK, InstanceKind::Rust);
    for (float sz : {-0.225f, 0.225f}) {
        addPart(list, base * translation({0.0f, 0.76f, sz}) * scaling({len - 0.30f, 0.14f, 0.03f}),
                WARN_YELLOW, InstanceKind::Normal);
    }
}

// Compact industrial control booth / utility kiosk (3.6 x 2.8 x 2.6 m).
void buildKiosk(std::vector<Instance>& list, const Block& b) {
    const Mat4 base = b.transform();
    // Concrete plinth (-1.40 .. -1.20)
    addPart(list, base * translation({0.0f, -1.30f, 0.0f}) * scaling({3.60f, 0.20f, 2.60f}),
            CONCRETE_BARRIER, InstanceKind::Concrete);
    // Corrugated cabin (-1.20 .. +1.10)
    addPart(list, base * translation({0.0f, -0.05f, 0.0f}) * scaling({3.48f, 2.30f, 2.48f}),
            0x7A828A, InstanceKind::Corrugated, Shape::Bevel);
    // Overhanging flat roof (+1.10 .. +1.40)
    addPart(list, base * translation({0.0f, 1.25f, 0.0f}) * scaling({3.74f, 0.30f, 2.74f}),
            STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    // Steel door + lamp + louver + warning sign on the +Z front
    addPart(list, base * translation({-0.65f, -0.15f, 1.26f}) * scaling({0.95f, 2.05f, 0.05f}),
            STEEL_LIGHT, InstanceKind::Grate);
    addPart(list, base * translation({-0.65f, 1.00f, 1.30f}) * scaling({0.38f, 0.10f, 0.08f}),
            LAMP_WARM, InstanceKind::Emissive);
    addPart(list, base * translation({0.85f, 0.35f, 1.26f}) * scaling({0.85f, 0.55f, 0.04f}),
            WARN_BLACK, InstanceKind::Grate);
    addPart(list, base * translation({0.85f, -0.22f, 1.26f}) * scaling({0.34f, 0.34f, 0.03f}),
            WARN_YELLOW, InstanceKind::Normal);
}

// Visible industrial portal gate over one of the four 6 m fence openings.
void buildPortalGate(std::vector<Instance>& list, bool alongX, float pos, float from, float to, unsigned int signColor) {
    const float mid = 0.5f * (from + to);
    const float width = to - from;
    const float h = 4.5f;
    auto pt = [&](float a, float y, float perp) -> Vec3 {
        return alongX ? Vec3{a, y, pos + perp} : Vec3{pos + perp, y, a};
    };
    auto sz = [&](float along, float height, float thick) -> Vec3 {
        return alongX ? Vec3{along, height, thick} : Vec3{thick, height, along};
    };
    // Heavy steel pillars left and right + top crossbar
    box(list, pt(from - 0.15f, 0.5f * h, 0.0f), sz(0.32f, h, 0.55f), STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    box(list, pt(to + 0.15f, 0.5f * h, 0.0f), sz(0.32f, h, 0.55f), STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    box(list, pt(mid, h - 0.22f, 0.0f), sz(width + 0.9f, 0.44f, 0.58f), STEEL_DARK, InstanceKind::Grate, Shape::Bevel);
    // Yellow-black warning bar + color-coded gate sign on top
    box(list, pt(mid, h - 0.50f, 0.0f), sz(width, 0.14f, 0.46f), WARN_YELLOW, InstanceKind::Normal);
    box(list, pt(mid, h + 0.35f, 0.0f), sz(2.6f, 0.72f, 0.12f), signColor, InstanceKind::Normal, Shape::Bevel);
    // Slid-open corrugated gate leaves beside the opening (do not block the path)
    box(list, pt(from - 1.55f, 1.55f, 0.32f), sz(2.6f, 2.95f, 0.12f), STEEL_LIGHT, InstanceKind::Corrugated);
    box(list, pt(to + 1.55f, 1.55f, 0.32f), sz(2.6f, 2.95f, 0.12f), STEEL_LIGHT, InstanceKind::Corrugated);
    // Small yellow warning beacons on top
    box(list, pt(from - 0.15f, h + 0.18f, 0.0f), {0.18f, 0.24f, 0.18f}, WARN_YELLOW, InstanceKind::Emissive, Shape::Cylinder);
    box(list, pt(to + 0.15f, h + 0.18f, 0.0f), {0.18f, 0.24f, 0.18f}, WARN_YELLOW, InstanceKind::Emissive, Shape::Cylinder);
}

// Fence crown atop the 3 m inner perimeter wall (and 3.2 m outer sector walls in Operation Fortress).
void buildFenceCrown(std::vector<Instance>& list, bool fortress) {
    auto segment = [&](bool alongX, float pos, float a0, float a1, float innerSign, float y0 = 3.0f) {
        const float len = a1 - a0;
        if (len < 0.5f) return;
        const float y1 = y0 + 1.15f;
        auto pt = [&](float a, float y, float perp) -> Vec3 {
            return alongX ? Vec3{a, y, pos + perp} : Vec3{pos + perp, y, a};
        };
        // Top and middle rails + barbed-wire outrigger
        pipeSegment(list, pt(a0, y1, 0.0f), pt(a1, y1, 0.0f), 0.04f, STEEL_LIGHT, InstanceKind::Rust);
        pipeSegment(list, pt(a0, y0 + 0.55f, 0.0f), pt(a1, y0 + 0.55f, 0.0f), 0.025f, STEEL_LIGHT, InstanceKind::Rust);
        pipeSegment(list, pt(a0, y1 + 0.32f, innerSign * 0.32f), pt(a1, y1 + 0.32f, innerSign * 0.32f), 0.025f,
                    STEEL_LIGHT, InstanceKind::Normal);
        const int n = std::max(1, static_cast<int>(std::round(len / 4.0f)));
        for (int i = 0; i <= n; ++i) {
            const float a = a0 + len * (static_cast<float>(i) / static_cast<float>(n));
            pipeSegment(list, pt(a, y0, 0.0f), pt(a, y1, 0.0f), 0.055f, STEEL_DARK, InstanceKind::Rust);
            pipeSegment(list, pt(a, y1, 0.0f), pt(a, y1 + 0.34f, innerSign * 0.34f), 0.04f, STEEL_DARK, InstanceKind::Rust);
        }
    };
    if (!fortress) {
        // Classic Wave Mode: closed 120 x 90 m perimeter with only the 4 original enemy airlock openings.
        segment(true, -45.0f, -60.0f, 19.8f, 1.0f);
        segment(true, -45.0f, 26.2f, 60.0f, 1.0f);
        segment(true, 45.0f, -60.0f, -8.2f, -1.0f);
        segment(true, 45.0f, -1.8f, 60.0f, -1.0f);
        segment(false, -60.0f, -45.0f, 2.8f, 1.0f);
        segment(false, -60.0f, 9.2f, 45.0f, 1.0f);
        segment(false, 60.0f, -45.0f, 15.8f, -1.0f);
        segment(false, 60.0f, 22.2f, 45.0f, -1.0f);
        return;
    }
    // Inner North (z = -45, openings: SecA gate -12..-6, SecA back 6..8.2, N spawn 20..26), inner = +Z
    segment(true, -45.0f, -60.0f, -12.2f, 1.0f);
    segment(true, -45.0f, -5.8f, 5.8f, 1.0f);
    segment(true, -45.0f, 8.4f, 19.8f, 1.0f);
    segment(true, -45.0f, 26.2f, 60.0f, 1.0f);
    // Inner South (z = +45, openings: S spawn -8..-2, SecD gate 12..18, SecD back 46..48.2), inner = -Z
    segment(true, 45.0f, -60.0f, -8.2f, -1.0f);
    segment(true, 45.0f, -1.8f, 11.8f, -1.0f);
    segment(true, 45.0f, 18.2f, 45.8f, -1.0f);
    segment(true, 45.0f, 48.4f, 60.0f, -1.0f);
    // Inner West (x = -60, openings: SecB back -33..-30.8, SecB gate -23.5..-17.5, W spawn 3..9), inner = +X
    segment(false, -60.0f, -45.0f, -33.2f, 1.0f);
    segment(false, -60.0f, -30.6f, -23.7f, 1.0f);
    segment(false, -60.0f, -17.3f, 2.8f, 1.0f);
    segment(false, -60.0f, 9.2f, 45.0f, 1.0f);
    // Inner East (x = +60, openings: SecC gate -24..-18, SecC back -4..-1.8, E spawn 16..22), inner = -X
    segment(false, 60.0f, -45.0f, -24.2f, -1.0f);
    segment(false, 60.0f, -17.8f, -4.2f, -1.0f);
    segment(false, 60.0f, -1.6f, 15.8f, -1.0f);
    segment(false, 60.0f, 22.2f, 45.0f, -1.0f);

    // Outer Sector A – North Bastion perimeter (y0 = 3.2 m)
    segment(true, -70.0f, -30.0f, 16.0f, 1.0f, 3.2f);
    segment(false, -30.0f, -70.0f, -45.2f, 1.0f, 3.2f);
    segment(false, 16.0f, -70.0f, -45.2f, -1.0f, 3.2f);
    // Outer Sector B – West Command Yard perimeter (y0 = 3.2 m)
    segment(false, -88.0f, -36.0f, -2.0f, 1.0f, 3.2f);
    segment(true, -36.0f, -88.0f, -60.2f, 1.0f, 3.2f);
    segment(true, -2.0f, -88.0f, -60.2f, -1.0f, 3.2f);
    // Outer Sector C – East Artillery Deck perimeter (y0 = 3.2 m, open at Breach C z = -2..4)
    segment(true, -38.0f, 60.2f, 90.0f, 1.0f, 3.2f);
    segment(true, 10.0f, 60.2f, 90.0f, -1.0f, 3.2f);
    segment(false, 90.0f, -38.0f, -2.2f, -1.0f, 3.2f);
    segment(false, 90.0f, 4.2f, 10.0f, -1.0f, 3.2f);
    // Outer Sector D – South Fortress perimeter (y0 = 3.2 m, open at Breach D x = 26..32)
    segment(false, 4.0f, 45.2f, 75.0f, 1.0f, 3.2f);
    segment(false, 54.0f, 45.2f, 75.0f, -1.0f, 3.2f);
    segment(true, 75.0f, 4.0f, 25.8f, -1.0f, 3.2f);
    segment(true, 75.0f, 32.2f, 54.0f, -1.0f, 3.2f);
}

// Static steel gantry frame & painted approach markings for an unlockable Operation Fortress sector gate.
// Leaves the 6 m x 3.2 m doorway clear for the dynamic rising steel gate in scene_fortress.cpp.
void buildSectorGateFrame(std::vector<Instance>& list, bool alongX, float pos, float from, float to, float yardSign,
                          unsigned int accentColor) {
    const float mid = 0.5f * (from + to);
    const float width = to - from;
    const float h = 4.35f;
    auto pt = [&](float a, float y, float perp) -> Vec3 {
        return alongX ? Vec3{a, y, pos + perp} : Vec3{pos + perp, y, a};
    };
    auto sz = [&](float along, float height, float thick) -> Vec3 {
        return alongX ? Vec3{along, height, thick} : Vec3{thick, height, along};
    };

    // Heavy steel side columns + overhead box gantry above the 3.2 m rising gate track
    box(list, pt(from - 0.22f, 0.5f * h, 0.0f), sz(0.42f, h, 0.68f), STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    box(list, pt(to + 0.22f, 0.5f * h, 0.0f), sz(0.42f, h, 0.68f), STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    box(list, pt(mid, h - 0.30f, 0.0f), sz(width + 1.0f, 0.56f, 0.72f), STEEL_DARK, InstanceKind::Grate, Shape::Bevel);
    // Color-coded sector accent header bar + yellow-black clearance stripe on both faces
    box(list, pt(mid, h + 0.16f, 0.0f), sz(width + 0.4f, 0.30f, 0.44f), accentColor, InstanceKind::Normal, Shape::Bevel);
    box(list, pt(mid, 3.68f, yardSign * 0.37f), sz(width, 0.16f, 0.04f), WARN_YELLOW, InstanceKind::Normal);
    // Approach flood-strip under the gantry facing the central yard
    box(list, pt(mid, 3.48f, yardSign * 0.34f), sz(2.4f, 0.08f, 0.14f), LAMP_WARM, InstanceKind::Emissive);

    // Painted floor approach markings on the central-yard side (zero height interference)
    const float stripY = 0.008f;
    const int stripes = 6;
    const float stripeLen = width / static_cast<float>(stripes);
    for (int s = 0; s < stripes; ++s) {
        const float a = from + (static_cast<float>(s) + 0.5f) * stripeLen;
        const unsigned int c = (s % 2 == 0) ? WARN_YELLOW : WARN_BLACK;
        box(list, pt(a, stripY, yardSign * 0.85f), sz(stripeLen - 0.04f, 0.012f, 0.48f), c, InstanceKind::Normal);
    }
    // Side lane guide bars + painted terminal box around gatePromptPos (1.8 m into the yard)
    box(list, pt(from + 0.15f, stripY, yardSign * 1.95f), sz(0.18f, 0.012f, 1.80f), WARN_YELLOW, InstanceKind::Normal);
    box(list, pt(to - 0.15f, stripY, yardSign * 1.95f), sz(0.18f, 0.012f, 1.80f), WARN_YELLOW, InstanceKind::Normal);
    box(list, pt(mid, stripY, yardSign * 2.75f), sz(width - 0.2f, 0.012f, 0.16f), accentColor, InstanceKind::Normal);

    // Protective bollards flanking the approach outside the 6 m clear width
    const Vec3 bLeft = pt(from - 0.45f, 0.0f, yardSign * 0.95f);
    const Vec3 bRight = pt(to + 0.45f, 0.0f, yardSign * 0.95f);
    buildBollard(list, bLeft.x, 0.0f, bLeft.z);
    buildBollard(list, bRight.x, 0.0f, bRight.z);
}

// Compact steel portal frame & yellow threshold bar for each 2.2 m sector back-passage.
void buildBackPassageFrame(std::vector<Instance>& list, bool alongX, float pos, float from, float to, float yardSign) {
    const float mid = 0.5f * (from + to);
    const float width = to - from;
    const float h = 3.55f;
    auto pt = [&](float a, float y, float perp) -> Vec3 {
        return alongX ? Vec3{a, y, pos + perp} : Vec3{pos + perp, y, a};
    };
    auto sz = [&](float along, float height, float thick) -> Vec3 {
        return alongX ? Vec3{along, height, thick} : Vec3{thick, height, along};
    };
    box(list, pt(from - 0.12f, 0.5f * h, 0.0f), sz(0.24f, h, 0.56f), STEEL_DARK, InstanceKind::Rust);
    box(list, pt(to + 0.12f, 0.5f * h, 0.0f), sz(0.24f, h, 0.56f), STEEL_DARK, InstanceKind::Rust);
    box(list, pt(mid, h - 0.16f, 0.0f), sz(width + 0.52f, 0.34f, 0.58f), STEEL_DARK, InstanceKind::Grate);
    box(list, pt(mid, h - 0.34f, yardSign * 0.30f), sz(width, 0.10f, 0.04f), WARN_YELLOW, InstanceKind::Normal);
    box(list, pt(mid, 0.008f, yardSign * 0.65f), sz(width, 0.012f, 0.28f), WARN_YELLOW, InstanceKind::Normal);
}

// High-risk Basalt Siege Breach airlock portal framing & glowing red warning beacons (Sectors C & D).
void buildBreachAirlockFrame(std::vector<Instance>& list, bool alongX, float wallPos, float from, float to,
                             float innerSign, float airlockDepth) {
    const float mid = 0.5f * (from + to);
    const float width = to - from;
    const float h = 4.45f;
    auto pt = [&](float a, float y, float perp) -> Vec3 {
        return alongX ? Vec3{a, y, wallPos + perp} : Vec3{wallPos + perp, y, a};
    };
    auto sz = [&](float along, float height, float thick) -> Vec3 {
        return alongX ? Vec3{along, height, thick} : Vec3{thick, height, along};
    };

    // Armored steel blast portal around the 6 m breach opening
    box(list, pt(from - 0.24f, 0.5f * h, 0.0f), sz(0.48f, h, 0.72f), STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    box(list, pt(to + 0.24f, 0.5f * h, 0.0f), sz(0.48f, h, 0.72f), STEEL_DARK, InstanceKind::Rust, Shape::Bevel);
    box(list, pt(mid, h - 0.34f, 0.0f), sz(width + 1.1f, 0.68f, 0.76f), STEEL_DARK, InstanceKind::Grate, Shape::Bevel);

    // Red-black danger chevron bar across the breach lintel
    const int segs = 6;
    const float segW = width / static_cast<float>(segs);
    for (int s = 0; s < segs; ++s) {
        const float a = from + (static_cast<float>(s) + 0.5f) * segW;
        const unsigned int c = (s % 2 == 0) ? WARN_RED : WARN_BLACK;
        box(list, pt(a, 3.60f, innerSign * 0.40f), sz(segW - 0.03f, 0.22f, 0.05f), c, InstanceKind::Normal);
        box(list, pt(a, 0.010f, innerSign * 0.85f), sz(segW - 0.04f, 0.012f, 0.48f), c, InstanceKind::Normal);
    }

    // Twin red warning beacons atop the portal pillars + central red strobe bar
    box(list, pt(from - 0.24f, h + 0.14f, 0.0f), {0.30f, 0.14f, 0.30f}, WARN_BLACK, InstanceKind::Normal, Shape::Cylinder);
    box(list, pt(from - 0.24f, h + 0.34f, 0.0f), {0.24f, 0.32f, 0.24f}, WARN_RED, InstanceKind::Emissive, Shape::Cylinder);
    box(list, pt(to + 0.24f, h + 0.14f, 0.0f), {0.30f, 0.14f, 0.30f}, WARN_BLACK, InstanceKind::Normal, Shape::Cylinder);
    box(list, pt(to + 0.24f, h + 0.34f, 0.0f), {0.24f, 0.32f, 0.24f}, WARN_RED, InstanceKind::Emissive, Shape::Cylinder);
    box(list, pt(mid, h + 0.16f, innerSign * 0.18f), sz(2.2f, 0.22f, 0.22f), WARN_BLACK, InstanceKind::Normal, Shape::Bevel);
    box(list, pt(mid, h + 0.16f, innerSign * 0.31f), sz(1.8f, 0.12f, 0.06f), WARN_RED, InstanceKind::Emissive);

    // Interior dark-steel bulkhead ribs & dim red alarm strips inside the 8 m breach airlock
    const float outerSign = -innerSign;
    for (float d = 2.6f; d <= airlockDepth - 1.5f; d += 2.8f) {
        box(list, pt(from + 0.24f, 1.6f, outerSign * d), sz(0.14f, 3.2f, 0.22f), STEEL_DARK, InstanceKind::Rust);
        box(list, pt(to - 0.24f, 1.6f, outerSign * d), sz(0.14f, 3.2f, 0.22f), STEEL_DARK, InstanceKind::Rust);
        box(list, pt(mid, 3.12f, outerSign * d), sz(width - 0.4f, 0.20f, 0.24f), STEEL_DARK, InstanceKind::Grate);
    }
    box(list, pt(mid, 2.70f, outerSign * (airlockDepth - 0.28f)), sz(2.4f, 0.16f, 0.08f), WARN_RED, InstanceKind::Emissive);
}

// Tall floodlight mast at yard corners (cylinder + crossbar + 3 floodlights).
void buildFloodlightMast(std::vector<Instance>& list, float x, float z, float yaw) {
    box(list, {x, 0.35f, z}, {0.65f, 0.70f, 0.65f}, CONCRETE_BARRIER, InstanceKind::Concrete, Shape::Bevel);
    box(list, {x, 6.2f, z}, {0.26f, 12.0f, 0.26f}, STEEL_LIGHT, InstanceKind::Rust, Shape::Cylinder);
    const Mat4 head = translation({x, 12.1f, z}) * rotationY(yaw);
    addPart(list, head * scaling({2.2f, 0.16f, 0.18f}), STEEL_DARK, InstanceKind::Grate);
    for (float sx : {-0.75f, 0.0f, 0.75f}) {
        addPart(list, head * translation({sx, 0.18f, 0.10f}) * rotationX(0.32f) * scaling({0.42f, 0.28f, 0.24f}),
                STEEL_DARK, InstanceKind::Normal, Shape::Bevel);
        addPart(list, head * translation({sx, 0.16f, 0.23f}) * rotationX(0.32f) * scaling({0.34f, 0.20f, 0.04f}),
                LAMP_WARM, InstanceKind::Emissive);
    }
}

// Architectural details for the 4 Operation Fortress outer sectors (floors, decks, ramps, beacons, lighting).
void buildOuterSectorDetails(std::vector<Instance>& list) {
    constexpr unsigned int SECTOR_CONCRETE = 0x52575E;
    constexpr unsigned int DECK_TOP_CONCRETE = 0x676C72;
    constexpr unsigned int ACCENT_NORTH = 0x3A6B9C;
    constexpr unsigned int ACCENT_WEST = 0x4E7D4A;
    constexpr unsigned int ACCENT_EAST = 0xD47A20;
    constexpr unsigned int ACCENT_SOUTH = 0xB8322A;

    // 1. Distinct concrete yard floor aprons in each outer sector (ultra-thin so pad mounts sit cleanly atop)
    box(list, {-7.0f, 0.004f, -57.5f}, {45.2f, 0.008f, 24.4f}, SECTOR_CONCRETE, InstanceKind::Concrete);  // Sec A
    box(list, {-74.0f, 0.004f, -19.0f}, {27.4f, 0.008f, 33.4f}, SECTOR_CONCRETE, InstanceKind::Concrete); // Sec B
    box(list, {75.0f, 0.004f, -14.0f}, {29.4f, 0.008f, 47.4f}, SECTOR_CONCRETE, InstanceKind::Concrete);  // Sec C
    box(list, {29.0f, 0.004f, 60.0f}, {49.4f, 0.008f, 29.4f}, SECTOR_CONCRETE, InstanceKind::Concrete);   // Sec D

    // 2. Main sector gate gantries & painted central-yard approaches + back-passage steel frames
    buildSectorGateFrame(list, true, -45.0f, -12.0f, -6.0f, 1.0f, ACCENT_NORTH);   // Gate 0 (North Bastion)
    buildBackPassageFrame(list, true, -45.0f, 6.0f, 8.2f, 1.0f);
    buildSectorGateFrame(list, false, -60.0f, -23.5f, -17.5f, 1.0f, ACCENT_WEST);  // Gate 1 (West Command)
    buildBackPassageFrame(list, false, -60.0f, -33.0f, -30.8f, 1.0f);
    buildSectorGateFrame(list, false, 60.0f, -24.0f, -18.0f, -1.0f, ACCENT_EAST);  // Gate 2 (East Artillery)
    buildBackPassageFrame(list, false, 60.0f, -4.0f, -1.8f, -1.0f);
    buildSectorGateFrame(list, true, 45.0f, 12.0f, 18.0f, -1.0f, ACCENT_SOUTH);    // Gate 3 (South Fortress)
    buildBackPassageFrame(list, true, 45.0f, 46.0f, 48.2f, -1.0f);

    // 3. Basalt Siege Breach airlock portals & red warning beacons (High-Risk Sectors C & D)
    buildBreachAirlockFrame(list, false, 90.0f, -2.0f, 4.0f, -1.0f, 8.0f); // Breach C (East)
    buildBreachAirlockFrame(list, true, 75.0f, 26.0f, 32.0f, -1.0f, 8.0f); // Breach D (South)

    // 4. Elevated deck architectural trim (steel pilasters, concrete top pads, yellow edge strips)
    // Sector A – North Bastion Deck (X -18..6, Z -68..-62, Y = 2.4 m)
    box(list, {-6.0f, 2.405f, -65.0f}, {23.6f, 0.010f, 5.6f}, DECK_TOP_CONCRETE, InstanceKind::Concrete);
    box(list, {-6.0f, 2.38f, -61.98f}, {9.0f, 0.08f, 0.08f}, WARN_YELLOW, InstanceKind::Normal);
    for (float x : {-17.2f, -11.5f, -6.0f, -0.5f, 5.2f}) {
        box(list, {x, 1.20f, -61.94f}, {0.34f, 2.40f, 0.14f}, STEEL_DARK, InstanceKind::Rust);
    }

    // Sector B – West Tunnel interior lights & Command Bunker Deck (X -86..-74, Z -24..-12, Y = 1.2 m)
    for (float tx : {-64.2f, -61.6f}) {
        box(list, {tx, 3.74f, -20.5f}, {0.32f, 0.10f, 2.8f}, STEEL_DARK, InstanceKind::Grate);
        box(list, {tx, 3.68f, -20.5f}, {0.16f, 0.05f, 2.2f}, LAMP_WARM, InstanceKind::Emissive);
    }
    box(list, {-65.54f, 4.00f, -20.5f}, {0.14f, 0.44f, 7.84f}, STEEL_DARK, InstanceKind::Rust);
    box(list, {-80.0f, 1.205f, -18.0f}, {11.6f, 0.010f, 11.6f}, DECK_TOP_CONCRETE, InstanceKind::Concrete);
    box(list, {-73.98f, 1.18f, -18.0f}, {0.08f, 0.08f, 5.0f}, WARN_YELLOW, InstanceKind::Normal);
    for (float z : {-23.0f, -18.0f, -13.0f}) {
        box(list, {-73.94f, 0.60f, z}, {0.14f, 1.20f, 0.34f}, STEEL_DARK, InstanceKind::Rust);
    }

    // Sector C – East Artillery Deck (X 72..86, Z -28..-10, Y = 2.4 m)
    box(list, {79.0f, 2.405f, -19.0f}, {13.6f, 0.010f, 17.6f}, DECK_TOP_CONCRETE, InstanceKind::Concrete);
    box(list, {71.98f, 2.38f, -21.0f}, {0.08f, 0.08f, 13.6f}, WARN_YELLOW, InstanceKind::Normal);
    for (float z : {-27.0f, -22.5f, -18.0f, -14.6f}) {
        box(list, {71.94f, 1.20f, z}, {0.14f, 2.40f, 0.34f}, STEEL_DARK, InstanceKind::Rust);
    }
    for (float x : {73.5f, 79.0f, 84.5f}) {
        box(list, {x, 1.20f, -9.94f}, {0.34f, 2.40f, 0.14f}, STEEL_DARK, InstanceKind::Rust);
    }

    // Sector D – South Fortress Twin Heavy Deck (X 16..42, Z 58..68, Y = 2.4 m)
    box(list, {29.0f, 2.405f, 63.0f}, {25.6f, 0.010f, 9.6f}, DECK_TOP_CONCRETE, InstanceKind::Concrete);
    box(list, {22.5f, 2.38f, 57.98f}, {8.0f, 0.08f, 0.08f}, WARN_YELLOW, InstanceKind::Normal);
    box(list, {35.5f, 2.38f, 57.98f}, {8.0f, 0.08f, 0.08f}, WARN_YELLOW, InstanceKind::Normal);
    box(list, {29.0f, 2.38f, 68.02f}, {8.0f, 0.08f, 0.08f}, WARN_RED, InstanceKind::Normal);
    for (float x : {17.2f, 23.0f, 29.0f, 35.0f, 40.8f}) {
        box(list, {x, 1.20f, 57.94f}, {0.34f, 2.40f, 0.14f}, STEEL_DARK, InstanceKind::Rust);
        box(list, {x, 1.20f, 68.06f}, {0.34f, 2.40f, 0.14f}, STEEL_DARK, InstanceKind::Rust);
    }

    // 5. Sector corner floodlight masts (tucked cleanly into perimeter corners) & pallets
    buildFloodlightMast(list, -28.5f, -68.5f, 0.65f);
    buildFloodlightMast(list, 14.5f, -68.5f, -0.65f);
    buildFloodlightMast(list, -86.5f, -34.5f, 0.85f);
    buildFloodlightMast(list, -86.5f, -3.5f, 2.25f);
    buildFloodlightMast(list, 88.5f, -36.5f, -0.85f);
    buildFloodlightMast(list, 88.5f, 8.5f, -2.25f);
    buildFloodlightMast(list, 5.5f, 73.5f, 2.40f);
    buildFloodlightMast(list, 52.5f, 73.5f, -2.40f);

    buildPalletStack(list, -26.5f, 0.0f, -52.5f, 2, 0.15f);
    buildPalletStack(list, -84.5f, 0.0f, -7.5f, 3, -0.20f);
    buildPalletStack(list, 64.5f, 0.0f, 7.5f, 2, 0.10f);
    buildPalletStack(list, 6.5f, 0.0f, 70.5f, 3, 0.35f);
}

// Props in and around the hall, office, yard, truck, and loading dock.
void buildYardProps(std::vector<Instance>& list, bool fortress) {
    buildFenceCrown(list, fortress);
    buildPortalGate(list, true, -45.0f, 20.0f, 26.0f, 0x3A6B9C); // North (blue)
    buildPortalGate(list, true, 45.0f, -8.0f, -2.0f, 0xB84A32);  // South (red-orange)
    buildPortalGate(list, false, -60.0f, 3.0f, 9.0f, 0x4E7D4A);  // West (green)
    buildPortalGate(list, false, 60.0f, 16.0f, 22.0f, 0xC98C28); // East (yellow-ochre)

    // --- Large Hall: hanging lamps, overhead crane, wall pipes, bollards ---
    for (float x : {-20.0f, -12.0f, -4.0f, 4.0f, 12.0f}) {
        for (float z : {-33.0f, -21.0f}) {
            pipeSegment(list, {x, 8.4f, z}, {x, 7.65f, z}, 0.04f, STEEL_DARK, InstanceKind::Normal);
            box(list, {x, 7.55f, z}, {0.65f, 0.22f, 0.65f}, STEEL_DARK, InstanceKind::Grate, Shape::Cylinder);
            box(list, {x, 7.42f, z}, {0.46f, 0.08f, 0.46f}, LAMP_WARM, InstanceKind::Emissive, Shape::Cylinder);
        }
    }
    // Yellow overhead bridge crane high up at x = -8..+2
    for (float z : {-38.4f, -15.6f}) {
        box(list, {-4.0f, 7.55f, z}, {39.0f, 0.35f, 0.30f}, STEEL_DARK, InstanceKind::Rust);
    }
    box(list, {-7.6f, 7.98f, -27.0f}, {0.55f, 0.50f, 23.2f}, RAILING_YELLOW, InstanceKind::Rust, Shape::Bevel);
    box(list, {-6.4f, 7.98f, -27.0f}, {0.55f, 0.50f, 23.2f}, RAILING_YELLOW, InstanceKind::Rust, Shape::Bevel);
    box(list, {-7.0f, 7.48f, -25.0f}, {1.6f, 0.45f, 1.4f}, STEEL_DARK, InstanceKind::Grate, Shape::Bevel);
    // Exterior lamp above the hall gate + protective bollards
    box(list, {-6.0f, 5.45f, -14.55f}, {1.8f, 0.16f, 0.35f}, STEEL_DARK, InstanceKind::Normal);
    box(list, {-6.0f, 5.36f, -14.50f}, {1.4f, 0.07f, 0.22f}, LAMP_WARM, InstanceKind::Emissive);
    buildBollard(list, -10.35f, 0.0f, -14.45f);
    buildBollard(list, -1.65f, 0.0f, -14.45f);
    // Wall piping along the exterior south wall of the hall (with clean wall clearance so nothing clips)
    pipeSegment(list, {-23.8f, 6.2f, -14.56f}, {15.8f, 6.2f, -14.56f}, 0.24f, PIPE_RUST, InstanceKind::Rust);
    pipeSegment(list, {-23.8f, 5.75f, -14.56f}, {15.8f, 5.75f, -14.56f}, 0.16f, STEEL_LIGHT, InstanceKind::Rust);

    // --- Office building: roof vents, canopy, window sills, roof coping (flush at corners without overlap) ---
    box(list, {-42.0f, 8.04f, -8.0f}, {24.4f, 0.10f, 0.42f}, STEEL_DARK, InstanceKind::Rust);
    box(list, {-42.0f, 8.04f, -24.0f}, {24.4f, 0.10f, 0.42f}, STEEL_DARK, InstanceKind::Rust);
    box(list, {-54.0f, 8.04f, -16.0f}, {0.42f, 0.10f, 15.56f}, STEEL_DARK, InstanceKind::Rust);
    box(list, {-30.0f, 8.04f, -16.0f}, {0.42f, 0.10f, 15.56f}, STEEL_DARK, InstanceKind::Rust);
    // Roof ventilation ducts
    pipeSegment(list, {-41.2f, 7.65f, -18.0f}, {-46.5f, 7.65f, -18.0f}, 0.42f, STEEL_LIGHT, InstanceKind::Grate);
    box(list, {-46.5f, 7.40f, -18.0f}, {0.55f, 0.85f, 0.55f}, STEEL_DARK, InstanceKind::Rust, Shape::Cylinder);
    // Sloped canopy (wedge) above the south office entrance (x -40..-38.6, z = -8)
    addPart(list, translation({-39.3f, 2.55f, -7.35f}) * rotationY(PI) * scaling({2.2f, 0.35f, 1.1f}),
            STEEL_DARK, InstanceKind::Corrugated, Shape::Wedge);
    box(list, {-39.3f, 2.38f, -7.65f}, {0.65f, 0.06f, 0.14f}, LAMP_WARM, InstanceKind::Emissive);
    // Exterior window sills on the south office wall
    for (float fy : {0.98f, 4.48f}) {
        for (float fx : {-49.5f, -44.5f, -34.5f}) {
            box(list, {fx, fy, -7.80f}, {3.15f, 0.08f, 0.22f}, STEEL_DARK, InstanceKind::Normal);
            box(list, {fx, fy + 1.24f, -7.82f}, {3.15f, 0.08f, 0.16f}, STEEL_DARK, InstanceKind::Normal);
        }
    }

    // --- Yard truck (x 17.75..20.25, z 5..17): wheels, windshield, headlights, exhaust ---
    for (float sx : {17.75f, 20.25f}) {
        for (float sz : {6.4f, 14.5f, 15.7f}) {
            pipeSegment(list, {sx - 0.18f, 0.55f, sz}, {sx + 0.18f, 0.55f, sz}, 1.08f, WARN_BLACK, InstanceKind::Normal);
            pipeSegment(list, {sx - 0.20f, 0.55f, sz}, {sx + 0.20f, 0.55f, sz}, 0.52f, STEEL_LIGHT, InstanceKind::Grate);
        }
    }
    // Windshield & grille on cab front (z = 5.0)
    box(list, {19.0f, 2.45f, 4.96f}, {2.1f, 0.85f, 0.08f}, 0x26384A, InstanceKind::Grate);
    box(list, {19.0f, 1.35f, 4.96f}, {1.6f, 0.65f, 0.08f}, WARN_BLACK, InstanceKind::Grate);
    box(list, {18.1f, 1.15f, 4.95f}, {0.32f, 0.18f, 0.06f}, LAMP_WARM, InstanceKind::Emissive);
    box(list, {19.9f, 1.15f, 4.95f}, {0.32f, 0.18f, 0.06f}, LAMP_WARM, InstanceKind::Emissive);
    pipeSegment(list, {17.65f, 1.2f, 7.75f}, {17.65f, 3.85f, 7.75f}, 0.12f, STEEL_LIGHT, InstanceKind::Rust);

    // --- Semi-trailers at the loading dock: round wheels instead of gray blocks ---
    for (float ax : {-46.0f, -40.0f, -34.0f}) {
        for (float sx : {-1.15f, 1.15f}) {
            for (float sz : {26.45f, 27.60f}) {
                pipeSegment(list, {ax + sx - 0.16f, 0.54f, sz}, {ax + sx + 0.16f, 0.54f, sz}, 1.06f, WARN_BLACK, InstanceKind::Normal);
                pipeSegment(list, {ax + sx - 0.18f, 0.54f, sz}, {ax + sx + 0.18f, 0.54f, sz}, 0.48f, STEEL_LIGHT, InstanceKind::Grate);
            }
        }
        // Rear warning stripe on trailer
        box(list, {ax, 1.32f, 17.46f}, {2.40f, 0.16f, 0.06f}, WARN_RED, InstanceKind::Normal);
    }

    // --- Floodlight masts at strategic corners (well clear of walkways) ---
    buildFloodlightMast(list, -26.5f, -38.5f, 0.55f);
    buildFloodlightMast(list, 28.5f, -38.5f, -0.55f);
    buildFloodlightMast(list, -23.0f, 36.0f, 2.35f);
    buildFloodlightMast(list, 29.0f, 36.0f, -2.35f);

    // --- Wooden pallets & bollards as ground-level details ---
    buildPalletStack(list, -12.6f, 0.0f, -5.8f, 3, 0.12f);
    buildPalletStack(list, 3.5f, 0.0f, -11.2f, 2, -0.25f);
    buildPalletStack(list, -48.0f, 1.2f, 35.5f, 4, 0.08f);
    buildPalletStack(list, -34.0f, 1.2f, 36.2f, 3, 0.40f);
    buildPalletStack(list, -17.0f, 0.0f, -19.2f, 2, 0.18f);
    buildBollard(list, -24.2f, 0.0f, 29.7f);
    buildBollard(list, -53.8f, 0.0f, 29.7f);
    buildBollard(list, 29.6f, 0.0f, -31.3f);
    buildBollard(list, 29.6f, 0.0f, 8.3f);
    // Additional pallets & bollards at the yard and perimeter cover
    buildPalletStack(list, -31.0f, 0.0f, 5.5f, 3, 0.22f);
    buildPalletStack(list, 4.9f, 0.0f, 37.4f, 2, -0.18f);
    buildPalletStack(list, 27.4f, 0.0f, -2.6f, 3, 0.15f);
    buildPalletStack(list, -40.0f, 0.0f, 43.2f, 2, 0.05f);
    buildBollard(list, -15.95f, 0.0f, 30.45f);
    buildBollard(list, -12.05f, 0.0f, 30.45f);
    buildBollard(list, -53.05f, 0.0f, -34.05f);

    // Operation Fortress (v4.0) outer sector architectural details, gate approaches & breach beacons
    if (fortress) buildOuterSectorDetails(list);
}

// Distant backdrop outside the fence (no shadows, zero collision): industrial skyline & hills.
void buildBackdrop(std::vector<Instance>& backdrop) {
    // Wide surrounding ground plane (so the player never sees an empty void)
    box(backdrop, {0.0f, -0.58f, 0.0f}, {520.0f, 0.16f, 520.0f}, 0x52504A, InstanceKind::Concrete);

    // 3 tall factory smokestacks (NW, NE, SE) with red-white warning bands
    struct Smokestack {
        float x, z, h, r;
    };
    const Smokestack stacks[] = {
        {-82.0f, -86.0f, 48.0f, 2.6f},
        {-72.0f, -92.0f, 38.0f, 2.1f},
        {94.0f, -72.0f, 54.0f, 2.9f},
    };
    for (const Smokestack& s : stacks) {
        box(backdrop, {s.x, 0.5f * s.h, s.z}, {2.0f * s.r, s.h, 2.0f * s.r}, 0x7A7874, InstanceKind::Concrete, Shape::Cylinder);
        box(backdrop, {s.x, s.h - 4.0f, s.z}, {2.0f * s.r + 0.16f, 2.8f, 2.0f * s.r + 0.16f}, WARN_RED, InstanceKind::Normal, Shape::Cylinder);
        box(backdrop, {s.x, s.h - 9.5f, s.z}, {2.0f * s.r + 0.16f, 2.8f, 2.0f * s.r + 0.16f}, 0xE2DFD8, InstanceKind::Normal, Shape::Cylinder);
        box(backdrop, {s.x, s.h - 15.0f, s.z}, {2.0f * s.r + 0.16f, 2.8f, 2.0f * s.r + 0.16f}, WARN_RED, InstanceKind::Normal, Shape::Cylinder);
    }

    // Tall yellow tower crane in the northeast behind the East Artillery Deck (clear of Sector C x <= 90)
    {
        const float kx = 108.0f, kz = -34.0f, kh = 38.0f;
        box(backdrop, {kx, 0.5f * kh, kz}, {2.4f, kh, 2.4f}, RAILING_YELLOW, InstanceKind::Grate);
        box(backdrop, {kx, kh - 2.0f, kz}, {3.2f, 3.0f, 3.2f}, STEEL_DARK, InstanceKind::Normal, Shape::Bevel);
        // Jib (slightly angled over the yard)
        const Mat4 top = translation({kx, kh, kz}) * rotationY(-0.42f);
        addPart(backdrop, top * translation({-12.0f, 0.0f, 0.0f}) * scaling({42.0f, 1.8f, 1.8f}), RAILING_YELLOW, InstanceKind::Grate);
        addPart(backdrop, top * translation({11.0f, -0.4f, 0.0f}) * scaling({4.5f, 2.4f, 2.4f}), CONCRETE_BARRIER, InstanceKind::Concrete);
        addPart(backdrop, top * translation({0.0f, 3.6f, 0.0f}) * scaling({2.2f, 6.0f, 2.2f}), RAILING_YELLOW, InstanceKind::Normal, Shape::Wedge);
        // Crane cable
        pipeSegment(backdrop, {kx, kh + 6.0f, kz}, {kx - 28.0f, kh + 0.5f, kz + 12.0f}, 0.14f, WARN_BLACK, InstanceKind::Normal);
    }

    // Neighboring industrial halls with sawtooth roofs (Shape::Wedge) all around (clear of outer sectors & breach airlocks)
    auto neighborHall = [&](float x, float z, float sx, float sy, float sz, unsigned int color, float yaw = 0.0f) {
        const Mat4 b = translation({x, 0.0f, z}) * rotationY(yaw);
        addPart(backdrop, b * translation({0.0f, 0.5f * sy, 0.0f}) * scaling({sx, sy, sz}), color, InstanceKind::Corrugated);
        // 3 sawtooth roof wedges on top
        const float partZ = sz / 3.0f;
        for (int i = -1; i <= 1; ++i) {
            addPart(backdrop, b * translation({0.0f, sy + 1.8f, static_cast<float>(i) * partZ}) * scaling({sx, 3.6f, partZ}),
                    STEEL_DARK, InstanceKind::Corrugated, Shape::Wedge);
        }
    };
    neighborHall(-45.0f, -94.0f, 52.0f, 14.0f, 28.0f, 0x6D747C, 0.04f);
    neighborHall(32.0f, -92.0f, 44.0f, 12.0f, 24.0f, 0x7A7770, -0.06f);
    neighborHall(-114.0f, -10.0f, 34.0f, 13.0f, 48.0f, 0x727880, 0.0f);
    neighborHall(-96.0f, 52.0f, 42.0f, 11.0f, 26.0f, 0x867E72, 0.12f);
    neighborHall(114.0f, 30.0f, 36.0f, 12.0f, 34.0f, 0x6C737B, -0.08f);
    neighborHall(10.0f, 102.0f, 56.0f, 11.0f, 24.0f, 0x787A7C, 0.02f);

    // Silo battery in the southeast behind the tank yard
    for (int i = 0; i < 4; ++i) {
        const float sx = 78.0f + 9.0f * static_cast<float>(i);
        box(backdrop, {sx, 11.0f, 74.0f}, {7.4f, 22.0f, 7.4f}, 0xB8B5AC, InstanceKind::Rust, Shape::Cylinder);
        box(backdrop, {sx, 22.4f, 74.0f}, {6.8f, 0.9f, 6.8f}, STEEL_DARK, InstanceKind::Rust, Shape::Cylinder);
    }

    // Distant low-poly hill range around the horizon (175..235 m)
    struct Hill {
        float x, z, w, h, d, yaw;
    };
    const Hill hills[] = {
        {-150, -185, 130, 26, 75, 0.25f}, {0, -195, 150, 32, 85, -0.15f}, {165, -180, 140, 28, 80, 0.35f},
        {215, -40, 130, 24, 90, 1.35f},   {210, 110, 145, 30, 85, 1.75f}, {95, 195, 140, 25, 80, 2.95f},
        {-75, 195, 155, 29, 85, -2.85f},  {-205, 115, 135, 24, 80, -1.65f}, {-215, -45, 145, 28, 85, -1.30f},
    };
    for (const Hill& g : hills) {
        box(backdrop, {g.x, 0.35f * g.h, g.z}, {g.w, g.h, g.d}, 0x5B6064, InstanceKind::Normal, Shape::Wedge, g.yaw);
    }
}

bool isTankBlock(const Block& b) {
    // The 3 tanks are in the southeast (x 33..52, z 25..43), height 8 m or band at y 1.2..1.5
    if (b.center.x < 33.0f || b.center.x > 52.5f || b.center.z < 25.5f || b.center.z > 43.0f) return false;
    return b.color == 0xC8C8C0 || (b.kind == BlockKind::Marker && b.color == 0x8C6F4E);
}

bool isForkliftBlock(const Block& b) {
    // All six collision blocks of each forklift (Metal in railing yellow).
    return b.kind == BlockKind::Metal && b.color == 0xC9A43A;
}

bool isForkliftBody(const Block& b) {
    return std::fabs(b.size.x - 1.16f) < 0.05f && std::fabs(b.size.z - 1.65f) < 0.05f;
}

bool isContainerBlock(const Block& b) {
    if (b.kind != BlockKind::Metal || std::fabs(b.size.y - 2.6f) > 0.1f) return false;
    const bool zLong = std::fabs(b.size.x - 2.44f) < 0.1f && b.size.z > 3.5f;
    const bool xLong = std::fabs(b.size.z - 2.44f) < 0.1f && b.size.x > 3.5f;
    return zLong || xLong;
}

bool isTruckTireBlock(const Block& b) {
    return b.color == 0x3A3C40;
}

} // namespace

void addIndustrialWorld(const std::vector<Block>& blocks, std::vector<Instance>& target,
                        std::vector<Instance>& shadowlessBackdrop, bool fortress) {
    // Cache once: the static world never changes during a round.
    static std::vector<Instance> staticWorld;
    static std::vector<Instance> backdrop;
    static std::size_t builtForCount = 0;
    static bool builtForFortress = false;

    if (staticWorld.empty() || builtForCount != blocks.size() || builtForFortress != fortress) {
        staticWorld.clear();
        backdrop.clear();
        staticWorld.reserve(blocks.size() + 1800);
        backdrop.reserve(128);
        builtForCount = blocks.size();
        builtForFortress = fortress;

        for (const Block& b : blocks) {
            // Visually replaced special objects (core collision matches the visible parts exactly)
            if (isTankBlock(b)) continue;
            if (isForkliftBlock(b)) {
                if (isForkliftBody(b)) {
                    buildForklift(staticWorld, {b.center.x, b.center.y - 0.48f, b.center.z + 0.205f});
                }
                continue;
            }
            if (b.kind == BlockKind::Railing) {
                buildOpenRailing(staticWorld, b);
                continue;
            }
            if (isTruckTireBlock(b)) {
                // Coarse tire blocks are replaced by round cylinder wheels (in buildYardProps).
                continue;
            }
            if (b.kind == BlockKind::Metal && b.color == 0x5A6E58) {
                buildGenerator(staticWorld, b);
                continue;
            }
            if (b.kind == BlockKind::Metal && b.color == 0x3D6278) {
                buildDumpster(staticWorld, b);
                continue;
            }
            if (b.kind == BlockKind::Crate && b.color == 0xB08A54) {
                buildCableReel(staticWorld, b);
                continue;
            }
            if (b.kind == BlockKind::Wall && b.color == 0x8C9196) {
                buildConcreteWall(staticWorld, b);
                continue;
            }
            if (b.kind == BlockKind::Wall && b.color == 0x7A828A) {
                buildKiosk(staticWorld, b);
                continue;
            }

            // Floor: dark industrial asphalt with markings
            if (b.kind == BlockKind::Floor) {
                addPart(staticWorld, b.modelMatrix(), ASPHALT_FLOOR, InstanceKind::Asphalt, Shape::Box);
                continue;
            }

            // Pipes (brown beams on pipe bridge & tank yard) -> round rusty cylinders + flanges
            if (b.color == 0x8C6F4E) {
                const bool alongX = b.size.x >= b.size.z;
                const float len = alongX ? b.size.x : b.size.z;
                const float d = std::max(b.size.y, 0.36f);
                const Vec3 localDir = alongX ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
                const Vec3 dir = std::fabs(b.yaw) > 1.0e-4f ? transformDirection(rotationY(b.yaw), localDir) : localDir;
                pipeSegment(staticWorld, b.center - dir * (0.5f * len), b.center + dir * (0.5f * len), d, PIPE_RUST, InstanceKind::Rust);
                // Flange rings every 3.5 m
                const int rings = std::max(1, static_cast<int>(len / 3.5f));
                for (int i = 1; i < rings; ++i) {
                    const float u = static_cast<float>(i) / static_cast<float>(rings) - 0.5f;
                    const Vec3 p = b.center + dir * (len * u);
                    pipeSegment(staticWorld, p - dir * 0.06f, p + dir * 0.06f, d * 1.24f, STEEL_DARK, InstanceKind::Rust);
                }
                continue;
            }

            // Containers -> corrugated metal with beveled edges + dark steel frame at the ends (including rotated)
            if (isContainerBlock(b)) {
                addPart(staticWorld, b.modelMatrix(), b.color, InstanceKind::Corrugated, Shape::Bevel);
                const Mat4 base = b.transform();
                const bool zLong = b.size.z >= b.size.x;
                const float len = zLong ? b.size.z : b.size.x;
                const float w = zLong ? b.size.x : b.size.z;
                const float edge = 0.5f * len - 0.09f;
                for (float s : {-edge, edge}) {
                    const Vec3 offset = zLong ? Vec3{0.0f, 0.0f, s} : Vec3{s, 0.0f, 0.0f};
                    const Vec3 size = zLong ? Vec3{w + 0.04f, b.size.y + 0.02f, 0.14f}
                                            : Vec3{0.14f, b.size.y + 0.02f, w + 0.04f};
                    addPart(staticWorld, base * translation(offset) * scaling(size), STEEL_DARK, InstanceKind::Rust);
                }
                continue;
            }

            // Wooden crates -> wood surface with beveled edges
            if (b.kind == BlockKind::Crate) {
                const unsigned int c = (b.color == 0xA7A39A) ? WOOD_LIGHT : (b.color == 0x8F8B82 ? WOOD_DARK : b.color);
                addPart(staticWorld, b.modelMatrix(), c, InstanceKind::Wood, Shape::Bevel);
                continue;
            }

            // Truck & trailers -> beveled edges + corrugated/normal metal
            if (b.kind == BlockKind::Metal && (b.color == 0xD8D8D0 || b.color == 0x3E6A8C)) {
                addPart(staticWorld, b.modelMatrix(), b.color, b.color == 0xD8D8D0 ? InstanceKind::Corrugated : InstanceKind::Normal,
                        Shape::Bevel);
                continue;
            }

            // Catwalk, pipe bridge & metal stairs -> steel grate
            if (b.kind == BlockKind::Metal) {
                addPart(staticWorld, b.modelMatrix(), STEEL_DARK, InstanceKind::Grate, Shape::Box);
                continue;
            }

            // Walls, office, barriers, ramps, hall -> concrete with seams & stains
            unsigned int color = b.color;
            if (b.color == 0x6F7276) color = CONCRETE_FENCE;
            else if (b.color == 0x7D8A96) color = CONCRETE_HALL;
            else if (b.color == 0xB5AFA2) color = CONCRETE_OFFICE;
            else if (b.color == 0x9E998D) color = CONCRETE_CEILING;
            else if (b.color == 0x9C9FA3) color = CONCRETE_BARRIER;
            const InstanceKind kind = (b.color == 0x5F6670 || b.color == 0x4F5A66) ? InstanceKind::Grate : InstanceKind::Concrete;
            addPart(staticWorld, b.modelMatrix(), color, kind, Shape::Box);
        }

        // The three round industrial tanks in the tank yard (exact coordinates from map_industrial.cpp)
        // Ladders face outward (west on Tanks 1 & 3, east on Tank 2) so none intersect the connecting pipes.
        buildRoundTank(staticWorld, 38.0f, 30.0f, 3.35f, 8.0f, PI);
        buildRoundTank(staticWorld, 48.0f, 30.0f, 3.35f, 8.0f, 0.0f);
        buildRoundTank(staticWorld, 43.0f, 38.5f, 3.35f, 8.0f, PI);

        // Yard props + horizon backdrop
        buildYardProps(staticWorld, fortress);
        buildBackdrop(backdrop);
    }

    target.insert(target.end(), staticWorld.begin(), staticWorld.end());
    shadowlessBackdrop.insert(shadowlessBackdrop.end(), backdrop.begin(), backdrop.end());
}

void addHallDust(std::vector<SoftParticle>& soft, bool thermal) {
    if (thermal) return;
    // Warm, very subtle light-dust clouds under the roof trusses and hall lamps.
    // Fixed in space (no time -> 100% pixel-identical on replay).
    float warm[3];
    linearFrom(0xFFE5B8, warm);
    struct LightPatch {
        float x, y, z, rx, ry, rz, seed;
    };
    const LightPatch patches[] = {
        {-16.0f, 5.2f, -31.0f, 5.5f, 4.2f, 5.5f, 1.3f},
        {-4.0f, 5.0f, -29.0f, 6.0f, 4.4f, 6.0f, 4.7f},
        {7.5f, 5.2f, -28.0f, 5.5f, 4.2f, 5.5f, 8.1f},
        {-9.0f, 4.6f, -21.0f, 6.5f, 4.0f, 5.5f, 12.4f},
        {4.0f, 4.8f, -21.0f, 6.0f, 4.0f, 5.5f, 17.9f},
    };
    for (const LightPatch& f : patches) {
        const Mat4 transform = translation({f.x, f.y, f.z}) * scaling({2.0f * f.rx, 2.0f * f.ry, 2.0f * f.rz});
        // Delicate density (0.0055 per meter), purely atmospheric – does not obscure visibility in the hall.
        soft.push_back(makeSoftParticle(transform, warm, 0.0055f, 0.80f, 0.65f, 0.55f, f.seed));
    }
}

} // namespace milly
