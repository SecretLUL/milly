// Industrial compound map. Built from boxes in code.
// North is -Z, East is +X. Perimeter fence is at |x| = 60 and |z| = 45.
#include "core/map.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace milly {

namespace {

constexpr std::uint32_t FLOOR_COLOR = 0x8A8D90;
constexpr std::uint32_t FENCE_COLOR = 0x6F7276;
constexpr std::uint32_t HALL_COLOR = 0x7D8A96;
constexpr std::uint32_t STEEL_COLOR = 0x5F6670;
constexpr std::uint32_t RAILING_COLOR = 0xC9A43A;
constexpr std::uint32_t SHELF_COLOR = 0x4F5A66;
constexpr std::uint32_t OFFICE_COLOR = 0xB5AFA2;
constexpr std::uint32_t OFFICE_CEILING_COLOR = 0x9E998D;
constexpr std::uint32_t CONCRETE_COLOR = 0x9C9FA3;
constexpr std::uint32_t CRATE_COLOR = 0xA7A39A;
constexpr std::uint32_t CRATE_DARK_COLOR = 0x8F8B82;
constexpr std::uint32_t TANK_COLOR = 0xC8C8C0;
constexpr std::uint32_t PIPE_COLOR = 0x8C6F4E;
constexpr std::uint32_t TRAILER_COLOR = 0xD8D8D0;
constexpr std::uint32_t TRUCK_COLOR = 0x3E6A8C;
constexpr std::uint32_t TIRE_COLOR = 0x3A3C40;
constexpr std::uint32_t GENERATOR_COLOR = 0x5A6E58;
constexpr std::uint32_t DUMPSTER_COLOR = 0x3D6278;
constexpr std::uint32_t SPOOL_COLOR = 0xB08A54;
constexpr std::uint32_t CONCRETE_WALL_COLOR = 0x8C9196;
constexpr std::uint32_t KIOSK_COLOR = 0x7A828A;
constexpr std::uint32_t CONTAINER_COLORS[5] = {0xA34A3A, 0x3E6A8C, 0x4F7A4A, 0xC07A35, 0x7A7F86};

constexpr float CONTAINER_WIDTH = 2.44f, CONTAINER_LENGTH = 6.1f, CONTAINER_HEIGHT = 2.6f;

void addBox(Map& m, Vec3 center, Vec3 size, std::uint32_t color, BlockKind kind, float yaw = 0.0f) {
    Block b;
    b.center = center;
    b.size = size;
    b.color = color;
    b.kind = kind;
    b.yaw = yaw;
    m.blocks.push_back(b);
}

// Axis-aligned box between two corners.
void addRegion(Map& m, float x0, float x1, float y0, float y1, float z0, float z1, std::uint32_t color,
               BlockKind kind = BlockKind::Wall) {
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);
    if (z1 < z0) std::swap(z0, z1);
    if (x1 - x0 < 1.0e-3f || y1 - y0 < 1.0e-3f || z1 - z0 < 1.0e-3f) return;
    addBox(m, {0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1)}, {x1 - x0, y1 - y0, z1 - z0}, color, kind);
}

// Box centered at (x, z) resting on `floorY`.
void addStandingBox(Map& m, float x, float z, Vec3 size, std::uint32_t color, BlockKind kind, float floorY = 0.0f) {
    addBox(m, {x, floorY + 0.5f * size.y, z}, size, color, kind);
}

// Opening in a wall: from/to along wall, bottom/top in height.
struct Opening {
    float from, to, bottom, top;
};

// Wall with openings (doors, windows, gates). alongX: wall runs along X at z = pos, else along Z at x = pos.
void addWall(Map& m, bool alongX, float pos, float thickness, float a0, float a1, float y0, float y1,
             std::vector<Opening> openings, std::uint32_t color, BlockKind kind = BlockKind::Wall) {
    std::sort(openings.begin(), openings.end(), [](const Opening& a, const Opening& b) { return a.from < b.from; });
    auto piece = [&](float from, float to, float bottom, float top) {
        if (alongX) addRegion(m, from, to, bottom, top, pos - 0.5f * thickness, pos + 0.5f * thickness, color, kind);
        else addRegion(m, pos - 0.5f * thickness, pos + 0.5f * thickness, bottom, top, from, to, color, kind);
    };
    float cur = a0;
    for (const Opening& o : openings) {
        if (o.from > cur) piece(cur, o.from, y0, y1);
        if (o.bottom > y0) piece(o.from, o.to, y0, o.bottom);
        if (o.top < y1) piece(o.from, o.to, o.top, y1);
        cur = std::max(cur, o.to);
    }
    if (cur < a1) piece(cur, a1, y0, y1);
}

// Stairs rising along Z: bottom at zBottom, top at zTop. Steps <= 25 cm high, each extending to floor.
// side: 0 = only stair; 1 or 2 = paired stair so enemies split between both.
void addStairsZ(Map& m, float x0, float x1, float zBottom, float zTop, float floorY, float height, std::uint32_t color,
                BlockKind kind, int side = 0) {
    if (side != 0) {
        ClimbLink link;
        link.from = {std::min(x0, x1), floorY - 0.2f, std::min(zBottom, zTop)};
        link.to = {std::max(x0, x1), floorY + height + 0.3f, std::max(zBottom, zTop)};
        link.side = side;
        m.climbLinks.push_back(link);
    }
    const int steps = static_cast<int>(std::ceil(height / 0.25f - 1.0e-4f));
    const float depth = (zTop - zBottom) / static_cast<float>(steps);
    for (int i = 1; i <= steps; ++i) {
        const float a = zBottom + depth * static_cast<float>(i - 1);
        addRegion(m, x0, x1, floorY, floorY + height * static_cast<float>(i) / static_cast<float>(steps), a, a + depth, color,
                  kind);
    }
}

// Ramp rising along +Z from (zBottom, floorY) to (zBottom + run, floorY + height).
void addRampZ(Map& m, float x, float width, float zBottom, float run, float floorY, float height, std::uint32_t color) {
    const float angle = std::atan2(height, run);
    const float len = std::sqrt(run * run + height * height);
    const float thickness = 0.4f;
    Block ramp;
    ramp.size = {width, thickness, len};
    ramp.center = {x, floorY + 0.5f * height - 0.5f * thickness * std::cos(angle),
                   zBottom + 0.5f * run + 0.5f * thickness * std::sin(angle)};
    ramp.pitch = -angle;
    ramp.color = color;
    ramp.kind = BlockKind::Ramp;
    m.blocks.push_back(ramp);
}

// Ramp rising along X from (xBottom, floorY) to (xTop, floorY + height) across z0..z1,
// with stepped concrete fill underneath so nothing can clip or walk beneath tall ramps.
void addRampX(Map& m, float xBottom, float xTop, float z0, float z1, float floorY, float height, std::uint32_t color) {
    const float dx = xTop - xBottom;
    const float run = std::fabs(dx);
    if (run < 1.0e-3f) return;
    const float dirX = dx >= 0.0f ? 1.0f : -1.0f;
    const float width = std::fabs(z1 - z0);
    const float zCenter = 0.5f * (z0 + z1);
    const float angle = std::atan2(height, run);
    const float len = std::sqrt(run * run + height * height);
    const float thickness = 0.4f;
    Block ramp;
    ramp.size = {width, thickness, len};
    ramp.center = {0.5f * (xBottom + xTop) + dirX * 0.5f * thickness * std::sin(angle),
                   floorY + 0.5f * height - 0.5f * thickness * std::cos(angle), zCenter};
    ramp.pitch = -angle;
    ramp.yaw = dirX * 0.5f * PI;
    ramp.color = color;
    ramp.kind = BlockKind::Ramp;
    m.blocks.push_back(ramp);

    // Stepped concrete under-fill strictly beneath the ramp top plane.
    const float za = std::min(z0, z1) + 0.02f;
    const float zb = std::max(z0, z1) - 0.02f;
    const auto xAt = [&](float u) { return xBottom + dx * u; };
    addRegion(m, xAt(0.35f), xAt(0.60f), floorY, floorY + 0.30f * height, za, zb, color, BlockKind::Wall);
    addRegion(m, xAt(0.60f), xAt(0.82f), floorY, floorY + 0.55f * height, za, zb, color, BlockKind::Wall);
    addRegion(m, xAt(0.82f), xAt(1.00f), floorY, floorY + 0.76f * height, za, zb, color, BlockKind::Wall);
}

Block makeGateBlock(Vec3 center, Vec3 size) {
    Block b;
    b.center = center;
    b.size = size;
    b.color = STEEL_COLOR;
    b.kind = BlockKind::Metal;
    return b;
}

void addContainer(Map& m, float x0, float z0, int level, int colorIdx) {
    addRegion(m, x0, x0 + CONTAINER_WIDTH, CONTAINER_HEIGHT * static_cast<float>(level),
              CONTAINER_HEIGHT * static_cast<float>(level + 1), z0, z0 + CONTAINER_LENGTH,
              CONTAINER_COLORS[colorIdx % 5], BlockKind::Metal);
}

void addRotatedContainer(Map& m, float cx, float cz, float yaw, int colorIdx, float length = CONTAINER_LENGTH) {
    addBox(m, {cx, 0.5f * CONTAINER_HEIGHT, cz}, {CONTAINER_WIDTH, CONTAINER_HEIGHT, length},
           CONTAINER_COLORS[colorIdx % 5], BlockKind::Metal, yaw);
}

void addGenerator(Map& m, float x, float z, float yaw) {
    addBox(m, {x, 1.1f, z}, {3.2f, 2.2f, 1.7f}, GENERATOR_COLOR, BlockKind::Metal, yaw);
}

void addDumpster(Map& m, float x, float z, float yaw) {
    addBox(m, {x, 0.775f, z}, {3.6f, 1.55f, 1.8f}, DUMPSTER_COLOR, BlockKind::Metal, yaw);
}

void addCableSpool(Map& m, float x, float z, float yaw) {
    addBox(m, {x, 0.825f, z}, {1.6f, 1.65f, 1.1f}, SPOOL_COLOR, BlockKind::Crate, yaw);
}

void addConcreteWall(Map& m, float x, float z, float length, float yaw) {
    addBox(m, {x, 1.1f, z}, {length, 2.2f, 0.50f}, CONCRETE_WALL_COLOR, BlockKind::Wall, yaw);
}

void addBarrier(Map& m, float x, float z, float length, float yaw) {
    addBox(m, {x, 0.525f, z}, {length, 1.05f, 0.65f}, CONCRETE_COLOR, BlockKind::Wall, yaw);
}

void addKiosk(Map& m, float x, float z, float yaw = 0.0f) {
    addBox(m, {x, 1.4f, z}, {3.6f, 2.8f, 2.6f}, KIOSK_COLOR, BlockKind::Wall, yaw);
}

void addCrateStack(Map& m, float x, float z, float yaw = 0.0f) {
    addBox(m, {x, 0.6f, z}, {2.4f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate, yaw);
    const float topX = x - 0.5f * std::cos(yaw);
    const float topZ = z + 0.5f * std::sin(yaw);
    addBox(m, {topX, 1.8f, topZ}, {1.2f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate, yaw);
}

// Forklift with accurate collision parts matching the visual model.
void addForklift(Map& m, float x, float z) {
    addRegion(m, x - 0.58f, x + 0.58f, 0.0f, 0.96f, z - 1.03f, z + 0.62f, RAILING_COLOR, BlockKind::Metal); // body & wheels
    addRegion(m, x - 0.52f, x + 0.52f, 1.94f, 2.02f, z - 0.66f, z + 0.38f, RAILING_COLOR, BlockKind::Metal); // cage roof
    addRegion(m, x - 0.41f, x + 0.41f, 0.0f, 0.66f, z + 0.60f, z + 0.74f, RAILING_COLOR, BlockKind::Metal); // fork carriage
    addRegion(m, x - 0.39f, x - 0.29f, 0.18f, 2.12f, z + 0.60f, z + 0.72f, RAILING_COLOR, BlockKind::Metal); // left mast
    addRegion(m, x + 0.29f, x + 0.39f, 0.18f, 2.12f, z + 0.60f, z + 0.72f, RAILING_COLOR, BlockKind::Metal); // right mast
    addRegion(m, x - 0.38f, x + 0.38f, 0.0f, 0.14f, z + 0.74f, z + 1.32f, RAILING_COLOR, BlockKind::Metal); // flat forks
}

// Octagonal tank built from six boxes.
void addTank(Map& m, float x, float z, float apothem, float height) {
    const float side = 2.0f * apothem * std::tan(0.3926991f);
    addStandingBox(m, x, z, {2.0f * apothem, height, side}, TANK_COLOR, BlockKind::Wall);
    addStandingBox(m, x, z, {side, height, 2.0f * apothem}, TANK_COLOR, BlockKind::Wall);
    const float mid = 0.5f * (apothem + 0.5f * side);
    const float diag = 0.7071068f;
    const float vx[4] = {1.0f, -1.0f, 1.0f, -1.0f};
    const float vz[4] = {1.0f, -1.0f, -1.0f, 1.0f};
    for (int e = 0; e < 4; ++e) {
        const Vec3 normal{vx[e] * diag, 0.0f, vz[e] * diag};
        const Vec3 center = Vec3{x + vx[e] * mid, 0.5f * height, z + vz[e] * mid} - normal * (0.25f * side);
        const bool same = vx[e] == vz[e];
        const Vec3 size = same ? Vec3{side, height, 0.5f * side} : Vec3{0.5f * side, height, side};
        addBox(m, center, size, TANK_COLOR, BlockKind::Wall, 0.7853982f);
    }
    addStandingBox(m, x, z, {2.0f * apothem + 0.04f, 0.3f, side + 0.04f}, PIPE_COLOR, BlockKind::Marker, 1.2f);
}

void addFenceAndGates(Map& m, bool fortress) {
    using namespace industrial;
    const float h = 3.0f, d = 0.4f;
    const float xa = -FENCE_X - 0.2f, xb = FENCE_X + 0.2f;
    if (fortress) {
        // Perimeter walls with the 4 base enemy airlock gates plus the 4 Operation Fortress sector gates & back-passages.
        // Closed sector gate blocks live in Map::sectors (dynamic Physics boxes), never in static Map::blocks.
        addWall(m, true, -FENCE_Z, d, xa, xb, 0.0f, h,
                {{-12.0f, -6.0f, 0.0f, h}, {6.0f, 8.2f, 0.0f, h}, {20.0f, 26.0f, 0.0f, h}}, FENCE_COLOR); // North
        addWall(m, true, FENCE_Z, d, xa, xb, 0.0f, h,
                {{-8.0f, -2.0f, 0.0f, h}, {12.0f, 18.0f, 0.0f, h}, {46.0f, 48.2f, 0.0f, h}}, FENCE_COLOR); // South
        addWall(m, false, -FENCE_X, d, -FENCE_Z + 0.2f, FENCE_Z - 0.2f, 0.0f, h,
                {{-33.0f, -30.8f, 0.0f, h}, {-23.5f, -17.5f, 0.0f, h}, {3.0f, 9.0f, 0.0f, h}}, FENCE_COLOR); // West
        addWall(m, false, FENCE_X, d, -FENCE_Z + 0.2f, FENCE_Z - 0.2f, 0.0f, h,
                {{-24.0f, -18.0f, 0.0f, h}, {-4.0f, -1.8f, 0.0f, h}, {16.0f, 22.0f, 0.0f, h}}, FENCE_COLOR); // East
    } else {
        // Classic Wave Mode: closed 120 x 90 m perimeter with only the 4 original enemy airlock gates.
        addWall(m, true, -FENCE_Z, d, xa, xb, 0.0f, h, {{20.0f, 26.0f, 0.0f, h}}, FENCE_COLOR); // North, gate at x 20..26
        addWall(m, true, FENCE_Z, d, xa, xb, 0.0f, h, {{-8.0f, -2.0f, 0.0f, h}}, FENCE_COLOR);  // South, gate at x -8..-2
        addWall(m, false, -FENCE_X, d, -FENCE_Z + 0.2f, FENCE_Z - 0.2f, 0.0f, h, {{3.0f, 9.0f, 0.0f, h}}, FENCE_COLOR);  // West
        addWall(m, false, FENCE_X, d, -FENCE_Z + 0.2f, FENCE_Z - 0.2f, 0.0f, h, {{16.0f, 22.0f, 0.0f, h}}, FENCE_COLOR); // East
    }

    // Airlocks outside the gates where enemies spawn out of sight.
    const float t = 8.0f;
    addWall(m, false, 20.0f, d, -FENCE_Z - t + 0.2f, -FENCE_Z - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, false, 26.0f, d, -FENCE_Z - t + 0.2f, -FENCE_Z - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, true, -FENCE_Z - t, d, 19.8f, 26.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, false, -8.0f, d, FENCE_Z + 0.2f, FENCE_Z + t - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, false, -2.0f, d, FENCE_Z + 0.2f, FENCE_Z + t - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, true, FENCE_Z + t, d, -8.2f, -1.8f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, true, 3.0f, d, -FENCE_X - t + 0.2f, -FENCE_X - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, true, 9.0f, d, -FENCE_X - t + 0.2f, -FENCE_X - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, false, -FENCE_X - t, d, 2.8f, 9.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, true, 16.0f, d, FENCE_X + 0.2f, FENCE_X + t - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, true, 22.0f, d, FENCE_X + 0.2f, FENCE_X + t - 0.2f, 0.0f, h, {}, FENCE_COLOR);
    addWall(m, false, FENCE_X + t, d, 15.8f, 22.2f, 0.0f, h, {}, FENCE_COLOR);
    m.entrances = {{23.0f, 0.0f, -FENCE_Z - 5.0f},
                   {-5.0f, 0.0f, FENCE_Z + 5.0f},
                   {-FENCE_X - 5.0f, 0.0f, 6.0f},
                   {FENCE_X + 5.0f, 0.0f, 19.0f}};
}

// Main hall in the north: x -24..16, z -39..-15, 9 m high, open top (roof trusses only).
void addHall(Map& m) {
    const float h = 9.0f, d = 0.5f, x0 = -24.0f, x1 = 16.0f, z0 = -39.0f, z1 = -15.0f;
    const float lh = industrial::CATWALK_HEIGHT;
    addWall(m, true, z1, d, x0 - 0.25f, x1 + 0.25f, 0.0f, h, {{-10.0f, -2.0f, 0.0f, 5.0f}, {8.0f, 9.4f, 0.0f, 2.3f}}, HALL_COLOR);
    addWall(m, true, z0, d, x0 - 0.25f, x1 + 0.25f, 0.0f, h, {{-20.0f, -18.6f, 0.0f, 2.3f}, {4.0f, 5.4f, 0.0f, 2.3f}}, HALL_COLOR);
    addWall(m, false, x0, d, z0 + 0.25f, z1 - 0.25f, 0.0f, h, {{-22.0f, -20.6f, 0.0f, 2.3f}}, HALL_COLOR);
    addWall(m, false, x1, d, z0 + 0.25f, z1 - 0.25f, 0.0f, h,
            {{-28.0f, -26.0f, lh, lh + 2.4f}, {-20.0f, -18.6f, 0.0f, 2.3f}}, HALL_COLOR);
    m.buildings.push_back({x0, x1, z0, z1});
    for (float x : {-20.0f, -12.0f, -4.0f, 4.0f, 12.0f}) {
        addRegion(m, x - 0.15f, x + 0.15f, 8.4f, 9.0f, z0 + 0.25f, z1 - 0.25f, STEEL_COLOR);
    }

    // Catwalk along north and east walls
    const float inner = 0.25f;
    addRegion(m, x0 + inner, x1 - inner, lh - 0.2f, lh, z0 + inner, -36.75f, STEEL_COLOR, BlockKind::Metal);
    addRegion(m, 13.75f, x1 - inner, lh - 0.2f, lh, -36.75f, -17.0f, STEEL_COLOR, BlockKind::Metal);
    addRegion(m, -21.75f, 13.75f, lh, lh + 1.0f, -36.79f, -36.71f, RAILING_COLOR, BlockKind::Railing);
    addRegion(m, 13.71f, 13.79f, lh, lh + 1.0f, -36.75f, -17.0f, RAILING_COLOR, BlockKind::Railing);
    addRegion(m, 13.75f, x1 - inner, lh, lh + 1.0f, -17.04f, -16.96f, RAILING_COLOR, BlockKind::Railing);
    for (float x : {-16.0f, -6.0f, 4.0f}) addRegion(m, x - 0.1f, x + 0.1f, 0.0f, lh - 0.2f, -36.95f, -36.75f, STEEL_COLOR);
    for (float z : {-30.0f, -22.0f}) addRegion(m, 13.75f, 13.95f, 0.0f, lh - 0.2f, z - 0.1f, z + 0.1f, STEEL_COLOR);
    addStairsZ(m, x0 + inner, -21.75f, -30.45f, -36.75f, 0.0f, lh, STEEL_COLOR, BlockKind::Metal);

    // Shelves (3 m high)
    addRegion(m, -18.0f, -6.0f, 0.0f, 3.0f, -31.6f, -30.4f, SHELF_COLOR);
    addRegion(m, -2.0f, 10.0f, 0.0f, 3.0f, -31.6f, -30.4f, SHELF_COLOR);
    addRegion(m, -18.0f, -6.0f, 0.0f, 3.0f, -24.6f, -23.4f, SHELF_COLOR);
    addRegion(m, -2.0f, 10.0f, 0.0f, 3.0f, -24.6f, -23.4f, SHELF_COLOR);
    // Crates and forklift
    addStandingBox(m, -14.0f, -19.0f, {1.2f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -15.2f, -19.0f, {1.2f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, -14.6f, -19.0f, {1.2f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate, 1.2f);
    addStandingBox(m, 5.0f, -19.5f, {2.4f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, 10.5f, -34.0f, {1.2f, 1.2f, 2.4f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -10.0f, -34.5f, {2.4f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate);
    addForklift(m, 1.0f, -20.0f);
}

// Pipe bridge from hall catwalk to stacked containers.
void addPipeBridge(Map& m) {
    const float lh = industrial::CATWALK_HEIGHT;
    addRegion(m, 16.25f, 30.0f, lh - 0.2f, lh, -27.75f, -26.25f, STEEL_COLOR, BlockKind::Metal);
    addRegion(m, 16.25f, 30.0f, lh, lh + 1.0f, -27.79f, -27.71f, RAILING_COLOR, BlockKind::Railing);
    addRegion(m, 16.25f, 30.0f, lh, lh + 1.0f, -26.29f, -26.21f, RAILING_COLOR, BlockKind::Railing);
    addRegion(m, 16.25f, 30.0f, lh - 0.75f, lh - 0.35f, -28.4f, -28.0f, PIPE_COLOR);
    addRegion(m, 16.25f, 30.0f, lh - 0.75f, lh - 0.35f, -26.0f, -25.6f, PIPE_COLOR);
    addRegion(m, 22.8f, 23.2f, 0.0f, lh - 0.75f, -28.4f, -25.6f, STEEL_COLOR);
}

// Container yard in the east: x 30..58, z -31..8.
void addContainerYard(Map& m) {
    const float w = CONTAINER_WIDTH;
    // Row A (North)
    addContainer(m, 30.0f, -31.0f, 0, 0);
    addContainer(m, 30.0f, -31.0f, 1, 1);
    addContainer(m, 30.0f + w, -31.0f, 0, 2);
    addContainer(m, 30.0f + w, -31.0f, 1, 3);
    addContainer(m, 38.0f, -31.0f, 0, 4);
    addContainer(m, 45.5f, -31.0f, 0, 1);
    addContainer(m, 45.5f + w, -31.0f, 0, 0);
    addContainer(m, 45.5f + w, -31.0f, 1, 2);
    addContainer(m, 53.0f, -31.0f, 0, 3);
    addStairsZ(m, 31.2f, 33.2f, -17.6f, -24.9f, 0.0f, industrial::CATWALK_HEIGHT, STEEL_COLOR, BlockKind::Metal);
    // Row B
    addContainer(m, 38.0f, -20.0f, 0, 2);
    addContainer(m, 38.0f + w, -20.0f, 0, 3);
    addContainer(m, 45.5f, -20.0f, 0, 0);
    addContainer(m, 45.5f, -20.0f, 1, 4);
    addContainer(m, 53.0f, -20.0f, 0, 1);
    // Row C
    addContainer(m, 30.0f, -9.0f, 0, 3);
    addContainer(m, 30.0f + w, -9.0f, 0, 1);
    addContainer(m, 38.0f + w, -9.0f, 0, 4);
    addContainer(m, 38.0f + w, -9.0f, 1, 0);
    addContainer(m, 53.0f, -9.0f, 0, 2);
    // Row D (South)
    addContainer(m, 30.0f, 2.0f, 0, 4);
    addContainer(m, 38.0f, 2.0f, 0, 2);
    addContainer(m, 45.5f, 2.0f, 0, 3);
    addContainer(m, 45.5f + w, 2.0f, 0, 1);
    addContainer(m, 45.5f + w, 2.0f, 1, 0);
    // Crates for mantling onto containers
    addStandingBox(m, 37.3f, -16.0f, {1.2f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, 29.3f, -5.0f, {1.2f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, 52.3f, -6.0f, {1.2f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, 44.8f, 5.0f, {1.2f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate);
}

// Office building in the west: x -54..-30, z -24..-8, two floors and walkable roof.
void addOffice(Map& m) {
    const float x0 = -54.0f, x1 = -30.0f, z0 = -24.0f, z1 = -8.0f, d = 0.3f, hd = 0.15f;
    const float f1 = 3.5f, roof = 7.0f;
    m.buildings.push_back({x0, x1, z0, z1});
    // Ground floor (0 .. f1)
    addWall(m, true, z1, d, x0 - hd, x1 + hd, 0.0f, f1,
            {{-40.0f, -38.6f, 0.0f, 2.3f}, {-51.0f, -48.0f, 1.0f, 2.2f}, {-46.0f, -43.0f, 1.0f, 2.2f},
             {-36.0f, -33.0f, 1.0f, 2.2f}},
            OFFICE_COLOR);
    addWall(m, true, z0, d, x0 - hd, x1 + hd, 0.0f, f1,
            {{-51.0f, -48.0f, 1.0f, 2.2f}, {-46.0f, -44.6f, 0.0f, 2.3f}, {-38.0f, -35.0f, 1.0f, 2.2f}},
            OFFICE_COLOR);
    addWall(m, false, x0, d, z0 + hd, z1 - hd, 0.0f, f1, {{-20.0f, -17.0f, 1.0f, 2.2f}, {-14.0f, -11.0f, 1.0f, 2.2f}},
            OFFICE_COLOR);
    addWall(m, false, x1, d, z0 + hd, z1 - hd, 0.0f, f1, {{-20.0f, -18.6f, 0.0f, 2.3f}, {-14.0f, -11.0f, 1.0f, 2.2f}},
            OFFICE_COLOR);
    addWall(m, false, -42.0f, 0.2f, z0 + hd, z1 - hd, 0.0f, 3.2f,
            {{-21.5f, -20.1f, 0.0f, 2.3f}, {-17.0f, -15.6f, 0.0f, 2.3f}}, OFFICE_COLOR);
    // Floor slab between ground and 1st floor with two stairwells (East & West)
    addRegion(m, -51.85f, -32.15f, 3.2f, f1, z0 + hd, z1 - hd, OFFICE_CEILING_COLOR);
    addRegion(m, -32.15f, x1 - hd, 3.2f, f1, z0 + hd, -16.7f, OFFICE_CEILING_COLOR);
    addRegion(m, -32.15f, x1 - hd, 3.2f, f1, -12.3f, z1 - hd, OFFICE_CEILING_COLOR);
    addRegion(m, x0 + hd, -51.85f, 3.2f, f1, z0 + hd, -22.8f, OFFICE_CEILING_COLOR);
    addRegion(m, x0 + hd, -51.85f, 3.2f, f1, -18.4f, z1 - hd, OFFICE_CEILING_COLOR);
    addStairsZ(m, -32.15f, x1 - hd, -12.5f, -16.7f, 0.0f, f1, CONCRETE_COLOR, BlockKind::Ramp, 1);
    addStairsZ(m, x0 + hd, -51.85f, -22.6f, -18.4f, 0.0f, f1, CONCRETE_COLOR, BlockKind::Ramp, 2);
    // 1st floor (f1 .. roof)
    const float u = f1 + 1.0f, o = f1 + 2.2f;
    addWall(m, true, z1, d, x0 - hd, x1 + hd, f1, roof,
            {{-51.0f, -48.0f, u, o}, {-46.0f, -43.0f, u, o}, {-36.0f, -33.0f, u, o}}, OFFICE_COLOR);
    addWall(m, true, z0, d, x0 - hd, x1 + hd, f1, roof, {{-51.0f, -48.0f, u, o}, {-44.0f, -41.0f, u, o}, {-38.0f, -35.0f, u, o}},
            OFFICE_COLOR);
    addWall(m, false, x0, d, z0 + hd, z1 - hd, f1, roof, {{-20.0f, -17.0f, u, o}, {-14.0f, -11.0f, u, o}}, OFFICE_COLOR);
    addWall(m, false, x1, d, z0 + hd, z1 - hd, f1, roof, {{-22.0f, -19.0f, u, o}, {-14.0f, -11.0f, u, o}}, OFFICE_COLOR);
    addWall(m, false, -42.0f, 0.2f, z0 + hd, z1 - hd, f1, 6.7f,
            {{-21.5f, -20.1f, f1, f1 + 2.3f}, {-12.0f, -10.6f, f1, f1 + 2.3f}}, OFFICE_COLOR);
    // Roof with two stairwells and parapet
    addRegion(m, -51.85f, -32.15f, 6.7f, roof, z0 + hd, z1 - hd, OFFICE_CEILING_COLOR);
    addRegion(m, x0 + hd, -51.85f, 6.7f, roof, z0 + hd, -16.7f, OFFICE_CEILING_COLOR);
    addRegion(m, x0 + hd, -51.85f, 6.7f, roof, -12.3f, z1 - hd, OFFICE_CEILING_COLOR);
    addRegion(m, -32.15f, x1 - hd, 6.7f, roof, z0 + hd, -22.8f, OFFICE_CEILING_COLOR);
    addRegion(m, -32.15f, x1 - hd, 6.7f, roof, -18.4f, z1 - hd, OFFICE_CEILING_COLOR);
    addStairsZ(m, x0 + hd, -51.85f, -12.5f, -16.7f, f1, roof - f1, CONCRETE_COLOR, BlockKind::Ramp, 2);
    addStairsZ(m, -32.15f, x1 - hd, -22.6f, -18.4f, f1, roof - f1, CONCRETE_COLOR, BlockKind::Ramp, 1);
    addWall(m, true, z1, d, x0 - hd, x1 + hd, roof, roof + 1.0f, {}, OFFICE_COLOR);
    addWall(m, true, z0, d, x0 - hd, x1 + hd, roof, roof + 1.0f, {}, OFFICE_COLOR);
    addWall(m, false, x0, d, z0 + hd, z1 - hd, roof, roof + 1.0f, {}, OFFICE_COLOR);
    addWall(m, false, x1, d, z0 + hd, z1 - hd, roof, roof + 1.0f, {}, OFFICE_COLOR);
    // Desks and HVAC unit
    addStandingBox(m, -48.0f, -13.0f, {2.0f, 0.8f, 1.0f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, -36.5f, -21.0f, {2.0f, 0.8f, 1.0f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, -47.0f, -20.0f, {1.0f, 0.8f, 2.0f}, CRATE_DARK_COLOR, BlockKind::Crate, f1);
    addStandingBox(m, -36.0f, -11.0f, {2.0f, 0.8f, 1.0f}, CRATE_DARK_COLOR, BlockKind::Crate, f1);
    addStandingBox(m, -40.0f, -18.0f, {2.0f, 1.2f, 2.0f}, STEEL_COLOR, BlockKind::Crate, roof);
}

// Loading ramp in the southwest: 1.2 m platform with three truck trailers.
void addLoadingRamp(Map& m) {
    const float rh = 1.2f;
    addRegion(m, -54.0f, -24.0f, 0.0f, rh, 30.0f, 38.0f, CONCRETE_COLOR, BlockKind::Wall);
    addRampZ(m, -52.0f, 4.0f, 24.0f, 6.0f, 0.0f, rh, CONCRETE_COLOR);
    addStairsZ(m, -28.0f, -26.0f, 26.4f, 30.0f, 0.0f, rh, CONCRETE_COLOR, BlockKind::Ramp);
    for (float x : {-46.0f, -40.0f, -34.0f}) {
        addRegion(m, x - 1.25f, x + 1.25f, rh, 4.0f, 17.5f, 29.9f, TRAILER_COLOR, BlockKind::Metal);
        addRegion(m, x - 1.25f, x + 1.25f, 0.0f, rh, 26.0f, 28.0f, TIRE_COLOR);
        addRegion(m, x - 1.0f, x - 0.8f, 0.0f, rh, 19.5f, 19.7f, STEEL_COLOR);
        addRegion(m, x + 0.8f, x + 1.0f, 0.0f, rh, 19.5f, 19.7f, STEEL_COLOR);
    }
    addStandingBox(m, -50.0f, 35.0f, {1.2f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate, rh);
    addStandingBox(m, -30.0f, 34.0f, {2.4f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate, rh);
    addStandingBox(m, -38.0f, 36.0f, {1.2f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate, rh);
}

// Tank farm in the southeast: three tanks, pipes, and a pump house.
void addTankFarm(Map& m) {
    addTank(m, 38.0f, 30.0f, 3.2f, 8.0f);
    addTank(m, 48.0f, 30.0f, 3.2f, 8.0f);
    addTank(m, 43.0f, 38.5f, 3.2f, 8.0f);
    addRegion(m, 41.2f, 44.8f, 2.0f, 2.4f, 29.8f, 30.2f, PIPE_COLOR);
    // Diagonal connecting pipe seated cleanly inside Tank 1 (38, 30) and Tank 3 (43, 38.5).
    addBox(m, {40.5f, 2.2f, 34.25f}, {0.4f, 0.4f, 3.9f}, PIPE_COLOR, BlockKind::Wall, std::atan2(5.0f, 8.5f));
    addRegion(m, 53.0f, 57.0f, 0.0f, 2.8f, 36.0f, 41.0f, OFFICE_COLOR);
    addRegion(m, 33.0f, 36.0f, 0.0f, 1.0f, 24.0f, 24.6f, CONCRETE_COLOR);
    addRegion(m, 51.0f, 54.0f, 0.0f, 1.0f, 24.0f, 24.6f, CONCRETE_COLOR);
}

// Central yard: spawn, cover, truck, container, gatehouse.
void addYard(Map& m) {
    addStandingBox(m, -10.0f, -6.0f, {2.4f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -10.6f, -6.0f, {1.2f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate, 1.2f);
    addStandingBox(m, 8.0f, -8.0f, {1.2f, 0.9f, 1.0f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -12.0f, -12.0f, {1.2f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, 2.0f, -11.0f, {1.2f, 1.2f, 2.4f}, CRATE_COLOR, BlockKind::Crate);
    // In Operation Fortress, nudge the crate clear of the 360-degree Main Base Perimeter Wall at (0, 0, 10).
    addStandingBox(m, m.fortress ? 5.8f : 4.0f, 10.0f, {1.2f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -3.0f, 20.0f, {2.4f, 1.2f, 1.2f}, CRATE_DARK_COLOR, BlockKind::Crate);

    addRegion(m, 12.5f, 15.5f, 0.0f, 1.0f, 1.7f, 2.3f, CONCRETE_COLOR);
    addRegion(m, -17.5f, -14.5f, 0.0f, 1.0f, 11.7f, 12.3f, CONCRETE_COLOR);
    addRegion(m, 5.7f, 6.3f, 0.0f, 1.0f, 14.5f, 17.5f, CONCRETE_COLOR);
    addRegion(m, -2.5f, 2.5f, 0.0f, 1.0f, -1.3f, -0.7f, CONCRETE_COLOR);
    addRegion(m, -26.3f, -25.7f, 0.0f, 1.1f, -4.0f, 0.0f, CONCRETE_COLOR);
    addRegion(m, 20.0f, 23.0f, 0.0f, 1.0f, 26.0f, 26.6f, CONCRETE_COLOR);

    // Truck
    addRegion(m, 17.75f, 20.25f, 1.1f, 4.0f, 8.0f, 17.0f, TRUCK_COLOR, BlockKind::Metal);
    addRegion(m, 17.75f, 20.25f, 0.5f, 3.2f, 5.0f, 7.8f, TRUCK_COLOR, BlockKind::Metal);
    addRegion(m, 17.75f, 20.25f, 0.0f, 0.5f, 5.2f, 7.6f, TIRE_COLOR);
    addRegion(m, 17.75f, 20.25f, 0.0f, 1.1f, 14.0f, 16.0f, TIRE_COLOR);

    addContainer(m, -20.0f, 18.0f, 0, 2);
    addRegion(m, -14.0f, -10.0f, 0.0f, 2.8f, 38.0f, 42.0f, OFFICE_COLOR);

    // Additional industrial cover breaking up long sightlines
    addRotatedContainer(m, -47.0f, 7.5f, 0.28f, 0);
    addConcreteWall(m, -51.5f, 3.2f, 4.0f, 1.40f); // seals north-edge LOS crack into West Airlock for squad-burst spawns
    addGenerator(m, -36.0f, 10.5f, -0.18f);
    addCableSpool(m, -42.2f, 14.2f, 0.35f);
    addCableSpool(m, -40.0f, 13.4f, -0.45f);
    addForklift(m, -27.5f, 13.0f);
    addCrateStack(m, -29.0f, 5.5f, 0.0f);
    addBarrier(m, -52.0f, 14.5f, 3.2f, 0.35f);

    addRotatedContainer(m, -4.5f, 33.0f, 1.45f, 1);
    addKiosk(m, -14.0f, 29.0f);
    addCableSpool(m, -10.8f, 29.3f, 0.20f);
    addDumpster(m, 8.5f, 25.5f, -0.30f);
    addRotatedContainer(m, 19.0f, 35.5f, 0.42f, 3);
    addCrateStack(m, 3.0f, 37.5f, 0.0f);
    addBarrier(m, 11.5f, 36.0f, 3.4f, -0.35f);

    addRotatedContainer(m, 45.5f, 17.5f, -0.25f, 2);
    addGenerator(m, 33.0f, 15.5f, 0.22f);
    addDumpster(m, 53.5f, 11.5f, 0.0f);
    addCableSpool(m, 26.2f, 19.3f, 0.50f);
    addCableSpool(m, 28.4f, 20.3f, -0.20f);
    addBarrier(m, 39.5f, 12.0f, 3.2f, 0.25f);

    addRotatedContainer(m, 23.0f, -35.5f, 1.35f, 4, 4.0f);
    addGenerator(m, 22.5f, -14.5f, -0.35f);
    addCrateStack(m, 25.5f, -2.5f, 0.0f);
    addBarrier(m, 21.0f, -5.0f, 3.0f, 0.40f);
    addRotatedContainer(m, 42.0f, -38.0f, 1.48f, 0);
    addDumpster(m, 53.5f, -37.5f, 0.15f);
    addCableSpool(m, 34.5f, -36.5f, -0.30f);

    addRotatedContainer(m, -45.0f, -38.5f, 1.42f, 2);
    addKiosk(m, -55.0f, -35.5f);
    addDumpster(m, -33.5f, -37.5f, -0.25f);
    addCrateStack(m, -29.0f, -29.0f, 1.5707963f);
    addCrateStack(m, -25.2f, -13.0f, 1.5707963f);
    addCableSpool(m, -58.5f, -16.0f, 0.20f);
    addStandingBox(m, -58.4f, -26.5f, {1.2f, 1.2f, 2.0f}, CRATE_DARK_COLOR, BlockKind::Crate);

    addConcreteWall(m, 11.5f, -5.5f, 4.0f, 0.25f);
    addStandingBox(m, 14.5f, -6.5f, {1.2f, 1.2f, 1.2f}, CRATE_COLOR, BlockKind::Crate);
    addConcreteWall(m, -18.5f, -9.5f, 4.2f, -0.15f);
    addCrateStack(m, -15.5f, 2.5f, -0.20f);
    addCableSpool(m, -18.2f, 3.0f, 0.40f);
    addDumpster(m, 10.5f, 11.5f, 0.35f);
    addCrateStack(m, -9.5f, 15.5f, 0.18f);

    addCrateStack(m, -38.0f, 43.2f, 0.0f);
    addBarrier(m, -56.5f, 19.0f, 3.0f, 0.35f);
}

// Operation Fortress (v4.0): 4 unlockable outer sectors around the 120 x 90 m compound.
// Sectors 0 (North) and 1 (West) are safe fallback bastions with no outer enemy spawn.
// Sectors 2 (East) and 3 (South) are high-risk artillery/fortress decks with Basalt siege breach airlocks.
void addOuterSectors(Map& m) {
    const float h = 3.2f, d = 0.4f;
    const float tAirlock = 8.0f;

    // --- Sector 0 (A) – North Bastion ($1,200, SAFE) ---
    // Bounds: X in [-30, +16], Z in [-70, -45] (4 m clear of North airlock at x = 20..26).
    {
        addWall(m, true, -70.0f, d, -30.2f, 16.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, false, -30.0f, d, -69.8f, -45.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, false, 16.0f, d, -69.8f, -45.2f, 0.0f, h, {}, FENCE_COLOR);

        // Raised Bastion Deck (Y = 2.4 m) + west ramp
        const float dh = 2.4f;
        addRegion(m, -18.0f, 6.0f, 0.0f, dh, -68.0f, -62.0f, CONCRETE_COLOR, BlockKind::Wall);
        addRampX(m, -22.0f, -18.0f, -66.0f, -62.0f, 0.0f, dh, CONCRETE_COLOR);
        // Deck railings (open ramp entrance on west and central firing bay on south)
        addRegion(m, -18.0f, 6.0f, dh, dh + 1.0f, -67.98f, -67.90f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 5.90f, 5.98f, dh, dh + 1.0f, -67.90f, -62.06f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -17.98f, -17.90f, dh, dh + 1.0f, -67.90f, -66.0f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -18.0f, -10.5f, dh, dh + 1.0f, -62.08f, -62.00f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -1.5f, 6.0f, dh, dh + 1.0f, -62.08f, -62.00f, RAILING_COLOR, BlockKind::Railing);

        // Sector cover (well clear of pads 3..6 and gates)
        addBarrier(m, -14.5f, -53.5f, 3.2f, 0.20f);
        addBarrier(m, -1.0f, -55.0f, 3.4f, -0.15f);
        addCrateStack(m, -26.5f, -50.5f, 0.0f);
        addCrateStack(m, 12.5f, -59.5f, 1.5707963f);
        addGenerator(m, 12.0f, -66.5f, 0.0f);

        SectorDef sec;
        sec.id = 0;
        sec.unlockWave = 3;
        sec.cost = 1200;
        sec.hasBreach = false;
        sec.x0 = -30.0f;
        sec.x1 = 16.0f;
        sec.z0 = -70.0f;
        sec.z1 = -45.0f;
        sec.gateBlock = makeGateBlock({-9.0f, 1.6f, -45.0f}, {6.0f, 3.2f, 0.45f});
        sec.backGateBlock = makeGateBlock({7.1f, 1.6f, -45.0f}, {2.2f, 3.2f, 0.45f});
        sec.gatePromptPos = {-9.0f, 0.0f, -43.2f};
        sec.basePos = {-6.0f, 0.0f, -56.0f};
        sec.name = "North Bastion";
        sec.nameKey = "fortress.sector.north";
        m.sectors.push_back(sec);
    }

    // --- Sector 1 (B) – West Tunnel & Command Yard ($2,000, SAFE) ---
    // Bounds: X in [-88, -60], Z in [-36, -2] (5 m clear of West airlock at z = 3..9).
    {
        addWall(m, false, -88.0f, d, -36.2f, -1.8f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, true, -36.0f, d, -87.8f, -60.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, true, -2.0f, d, -87.8f, -60.2f, 0.0f, h, {}, FENCE_COLOR);

        // Reinforced concrete entry tunnel flanking Main Gate 1 (Z = -23.5..-17.5, clear height 3.8 m)
        addRegion(m, -65.5f, -60.2f, 0.0f, 3.8f, -24.4f, -24.0f, CONCRETE_COLOR, BlockKind::Wall);
        addRegion(m, -65.5f, -60.2f, 0.0f, 3.8f, -17.0f, -16.6f, CONCRETE_COLOR, BlockKind::Wall);
        addRegion(m, -65.5f, -60.2f, 3.8f, 4.2f, -24.4f, -16.6f, CONCRETE_COLOR, BlockKind::Wall);

        // Command Bunker Deck (Y = 1.2 m) + south stairs
        const float dh = 1.2f;
        addRegion(m, -86.0f, -74.0f, 0.0f, dh, -24.0f, -12.0f, CONCRETE_COLOR, BlockKind::Wall);
        addStairsZ(m, -80.0f, -76.0f, -9.0f, -12.0f, 0.0f, dh, CONCRETE_COLOR, BlockKind::Ramp);
        // Deck railings (open stairs on south and firing bay on east)
        addRegion(m, -86.0f, -74.0f, dh, dh + 1.0f, -23.98f, -23.90f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -85.98f, -85.90f, dh, dh + 1.0f, -23.90f, -12.06f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -85.90f, -80.0f, dh, dh + 1.0f, -12.08f, -12.00f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -76.0f, -74.0f, dh, dh + 1.0f, -12.08f, -12.00f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -74.08f, -74.00f, dh, dh + 1.0f, -23.90f, -20.5f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, -74.08f, -74.00f, dh, dh + 1.0f, -15.5f, -12.08f, RAILING_COLOR, BlockKind::Railing);

        // Sector cover (well clear of pads 7..11, tunnel, and stairs)
        addBarrier(m, -66.5f, -8.5f, 3.2f, -0.25f);
        addCrateStack(m, -84.5f, -5.5f, 0.0f);
        addDumpster(m, -82.5f, -32.0f, 0.15f);

        SectorDef sec;
        sec.id = 1;
        sec.unlockWave = 7;
        sec.cost = 2000;
        sec.hasBreach = false;
        sec.x0 = -88.0f;
        sec.x1 = -60.0f;
        sec.z0 = -36.0f;
        sec.z1 = -2.0f;
        sec.gateBlock = makeGateBlock({-60.0f, 1.6f, -20.5f}, {0.45f, 3.2f, 6.0f});
        sec.backGateBlock = makeGateBlock({-60.0f, 1.6f, -31.9f}, {0.45f, 3.2f, 2.2f});
        sec.gatePromptPos = {-58.2f, 0.0f, -20.5f};
        sec.basePos = {-71.0f, 0.0f, -19.5f};
        sec.name = "West Command Yard";
        sec.nameKey = "fortress.sector.west";
        m.sectors.push_back(sec);
    }

    // --- Sector 2 (C) – East Artillery Deck ($2,500, HIGH-RISK + Basalt Breach C) ---
    // Bounds: X in [+60, +90], Z in [-38, +10] (6 m clear of East airlock at z = 16..22).
    {
        addWall(m, true, -38.0f, d, 60.2f, 90.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, true, 10.0f, d, 60.2f, 90.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, false, 90.0f, d, -37.8f, 9.8f, 0.0f, h, {{-2.0f, 4.0f, 0.0f, h}}, FENCE_COLOR);

        // Basalt Siege Breach Airlock C: X in [90, 98], Z in [-2, +4], spawn {95, 0, 1}
        addWall(m, true, -2.0f, d, 90.2f, 90.0f + tAirlock - 0.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, true, 4.0f, d, 90.2f, 90.0f + tAirlock - 0.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, false, 90.0f + tAirlock, d, -2.2f, 4.2f, 0.0f, h, {}, FENCE_COLOR);

        // Elevated Artillery Deck (Y = 2.4 m) + west ramp
        const float dh = 2.4f;
        addRegion(m, 72.0f, 86.0f, 0.0f, dh, -28.0f, -10.0f, CONCRETE_COLOR, BlockKind::Wall);
        addRampX(m, 66.0f, 72.0f, -14.0f, -10.0f, 0.0f, dh, CONCRETE_COLOR);
        // Deck railings (open west firing overlook & ramp entry)
        addRegion(m, 72.0f, 86.0f, dh, dh + 1.0f, -27.98f, -27.90f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 85.90f, 85.98f, dh, dh + 1.0f, -27.90f, -10.08f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 72.0f, 86.0f, dh, dh + 1.0f, -10.08f, -10.00f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 72.00f, 72.08f, dh, dh + 1.0f, -27.90f, -25.8f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 72.00f, 72.08f, dh, dh + 1.0f, -21.0f, -18.5f, RAILING_COLOR, BlockKind::Railing);

        // Sector cover (well clear of pads 12..16, ramp, and breach lane)
        addBarrier(m, 65.5f, -30.5f, 3.4f, 0.25f);
        addCrateStack(m, 64.5f, 5.5f, 0.0f);
        addBarrier(m, 76.5f, 5.5f, 3.6f, -0.15f);
        addRotatedContainer(m, 83.0f, -34.5f, 1.5707963f, 3, 4.5f);

        SectorDef sec;
        sec.id = 2;
        sec.unlockWave = 11;
        sec.cost = 2500;
        sec.hasBreach = true;
        sec.x0 = 60.0f;
        sec.x1 = 90.0f;
        sec.z0 = -38.0f;
        sec.z1 = 10.0f;
        sec.gateBlock = makeGateBlock({60.0f, 1.6f, -21.0f}, {0.45f, 3.2f, 6.0f});
        sec.backGateBlock = makeGateBlock({60.0f, 1.6f, -2.9f}, {0.45f, 3.2f, 2.2f});
        sec.gatePromptPos = {58.2f, 0.0f, -21.0f};
        sec.basePos = {76.0f, 0.0f, -3.5f};
        sec.breachSpawn = {95.0f, 0.0f, 1.0f};
        sec.name = "East Artillery Deck";
        sec.nameKey = "fortress.sector.east";
        m.sectors.push_back(sec);
    }

    // --- Sector 3 (D) – South Fortress ($3,500, HIGH-RISK + Basalt Breach D) ---
    // Bounds: X in [+4, +54], Z in [+45, +75] (6 m clear of South airlock at x = -8..-2).
    {
        addWall(m, false, 4.0f, d, 45.2f, 75.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, false, 54.0f, d, 45.2f, 75.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, true, 75.0f, d, 4.2f, 53.8f, 0.0f, h, {{26.0f, 32.0f, 0.0f, h}}, FENCE_COLOR);

        // Basalt Siege Breach Airlock D: X in [26, 32], Z in [75, 83], spawn {29, 0, 80}
        addWall(m, false, 26.0f, d, 75.2f, 75.0f + tAirlock - 0.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, false, 32.0f, d, 75.2f, 75.0f + tAirlock - 0.2f, 0.0f, h, {}, FENCE_COLOR);
        addWall(m, true, 75.0f + tAirlock, d, 25.8f, 32.2f, 0.0f, h, {}, FENCE_COLOR);

        // Twin Heavy Fortress Deck (Y = 2.4 m) + symmetric west & east ramps
        const float dh = 2.4f;
        addRegion(m, 16.0f, 42.0f, 0.0f, dh, 58.0f, 68.0f, CONCRETE_COLOR, BlockKind::Wall);
        addRampX(m, 10.0f, 16.0f, 58.0f, 62.0f, 0.0f, dh, CONCRETE_COLOR);
        addRampX(m, 48.0f, 42.0f, 58.0f, 62.0f, 0.0f, dh, CONCRETE_COLOR);
        // Deck railings (open ramps, twin north firing bays, and center south breach overlook)
        addRegion(m, 16.0f, 25.0f, dh, dh + 1.0f, 67.90f, 67.98f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 33.0f, 42.0f, dh, dh + 1.0f, 67.90f, 67.98f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 16.00f, 16.08f, dh, dh + 1.0f, 62.0f, 67.90f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 41.90f, 41.98f, dh, dh + 1.0f, 62.0f, 67.90f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 26.5f, 31.5f, dh, dh + 1.0f, 58.00f, 58.08f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 16.0f, 18.5f, dh, dh + 1.0f, 58.00f, 58.08f, RAILING_COLOR, BlockKind::Railing);
        addRegion(m, 39.5f, 42.0f, dh, dh + 1.0f, 58.00f, 58.08f, RAILING_COLOR, BlockKind::Railing);

        // Sector cover (well clear of pads 17..22, ramps, and breach lane)
        addBarrier(m, 30.0f, 52.0f, 4.0f, 0.0f);
        addCrateStack(m, 8.5f, 68.5f, 0.30f);
        addGenerator(m, 49.0f, 69.0f, 0.0f);
        addBarrier(m, 18.5f, 71.5f, 3.2f, 0.25f);
        addBarrier(m, 39.5f, 71.5f, 3.2f, -0.25f);

        SectorDef sec;
        sec.id = 3;
        sec.unlockWave = 15;
        sec.cost = 3500;
        sec.hasBreach = true;
        sec.x0 = 4.0f;
        sec.x1 = 54.0f;
        sec.z0 = 45.0f;
        sec.z1 = 75.0f;
        sec.gateBlock = makeGateBlock({15.0f, 1.6f, 45.0f}, {6.0f, 3.2f, 0.45f});
        sec.backGateBlock = makeGateBlock({47.1f, 1.6f, 45.0f}, {2.2f, 3.2f, 0.45f});
        sec.gatePromptPos = {15.0f, 0.0f, 43.2f};
        sec.basePos = {29.0f, 0.0f, 55.2f};
        sec.breachSpawn = {29.0f, 0.0f, 80.0f};
        sec.name = "South Fortress";
        sec.nameKey = "fortress.sector.south";
        m.sectors.push_back(sec);
    }
}

// All 23 verified fixed fortification build pads (0=Choke, 1=Defense, 2=Heavy).
// 3 Central Yard starter (-1) + 4 SecA (0) + 5 SecB (1) + 5 SecC (2) + 6 SecD (3) = 23 total (8 Choke, 10 Defense, 5 Heavy).
void addBuildPads(Map& m) {
    constexpr std::uint8_t CHOKE = 0;
    constexpr std::uint8_t DEFENSE = 1;
    constexpr std::uint8_t HEAVY = 2;
    m.pads = {
        // Central Yard Starter (sectorId = -1, active Wave 1+; Pad 2 is the 360° Main Base Perimeter Wall)
        {0, {-6.5f, 0.0f, 3.5f}, DEFENSE, -1, PI},
        {1, {7.5f, 0.0f, 3.5f}, DEFENSE, -1, PI},
        {2, {0.0f, 0.0f, 10.0f}, CHOKE, -1, 0.0f},

        // Sector 0 – North Bastion (sectorId = 0)
        {3, {-9.0f, 0.0f, -48.5f}, CHOKE, 0, 0.0f},
        {4, {-20.0f, 0.0f, -56.0f}, DEFENSE, 0, 0.4f},
        {5, {6.0f, 0.0f, -54.0f}, DEFENSE, 0, -0.3f},
        {6, {-6.0f, 2.4f, -64.5f}, HEAVY, 0, 0.0f},

        // Sector 1 – West Tunnel & Command Yard (sectorId = 1)
        {7, {-63.5f, 0.0f, -20.5f}, CHOKE, 1, 1.57f},
        {8, {-63.5f, 0.0f, -31.9f}, CHOKE, 1, 1.57f},
        {9, {-72.0f, 0.0f, -11.0f}, DEFENSE, 1, 1.2f},
        {10, {-72.0f, 0.0f, -28.0f}, DEFENSE, 1, 1.8f},
        {11, {-80.0f, 1.2f, -18.0f}, HEAVY, 1, 1.57f},

        // Sector 2 – East Artillery Deck (sectorId = 2)
        {12, {63.5f, 0.0f, -21.0f}, CHOKE, 2, -1.57f},
        {13, {84.5f, 0.0f, 1.0f}, CHOKE, 2, 1.57f},
        {14, {69.0f, 0.0f, -4.0f}, DEFENSE, 2, -1.2f},
        {15, {78.0f, 2.4f, -24.0f}, DEFENSE, 2, -1.57f},
        {16, {79.0f, 2.4f, -15.0f}, HEAVY, 2, -1.57f},

        // Sector 3 – South Fortress (sectorId = 3)
        {17, {15.0f, 0.0f, 48.5f}, CHOKE, 3, PI},
        {18, {29.0f, 0.0f, 71.5f}, CHOKE, 3, 0.0f},
        {19, {8.5f, 0.0f, 56.0f}, DEFENSE, 3, 2.5f},
        {20, {47.0f, 0.0f, 51.0f}, DEFENSE, 3, PI},
        {21, {22.0f, 2.4f, 62.5f}, HEAVY, 3, PI},
        {22, {36.0f, 2.4f, 62.5f}, HEAVY, 3, PI},
    };
}

} // namespace

Map buildIndustrialMap(bool fortress) {
    using namespace industrial;
    Map m;
    m.waves = true;
    m.fortress = fortress;
    if (fortress) {
        addBox(m, {0.0f, -0.5f, 0.0f}, {220.0f, 1.0f, 180.0f}, FLOOR_COLOR, BlockKind::Floor);
    } else {
        addBox(m, {0.0f, -0.5f, 0.0f}, {2.0f * FENCE_X + 30.0f, 1.0f, 2.0f * FENCE_Z + 30.0f}, FLOOR_COLOR,
               BlockKind::Floor);
    }
    addFenceAndGates(m, fortress);
    addHall(m);
    addPipeBridge(m);
    addContainerYard(m);
    addOffice(m);
    addLoadingRamp(m);
    addTankFarm(m);
    addYard(m);
    if (fortress) {
        m.hasMainBase = true;
        m.mainBasePos = {0.0f, 0.0f, 10.0f};
        addOuterSectors(m);
        addBuildPads(m);
    }

    m.playerSpawn = START;
    m.playerSpawnYaw = PI;

    m.barrels = {
        {-8.3f, 0.0f, -6.0f},  {11.8f, 0.0f, 2.0f},   {-17.2f, 0.0f, 13.0f}, {16.8f, 0.0f, 9.0f},  {-20.0f, 0.0f, -18.0f},
        {12.0f, 0.0f, -33.0f}, {-4.0f, 0.0f, -27.0f}, {36.5f, 0.0f, -15.0f}, {44.0f, 0.0f, -5.0f}, {42.5f, 0.0f, 25.0f},
        {52.5f, 0.0f, 33.0f},  {-30.0f, 1.2f, 36.0f}, {-28.0f, 0.0f, -6.0f}, {18.0f, 0.0f, -42.0f},
    };
    return m;
}

} // namespace milly
