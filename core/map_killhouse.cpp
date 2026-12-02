// Killhouse / Training Hall (1v1 PvP): ~30 x 22 m closed indoor 3-lane training hall.
// Exact 180-degree rotational symmetry ((x, z) -> (-x, -z)) guarantees identical angles,
// cover, firing slits, mantle ledges, and distances to the center tiebreaker platform.
#include "core/map.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

constexpr std::uint32_t KH_FLOOR = 0x565B62;
constexpr std::uint32_t KH_WALL_OUTER = 0x6A7078;
constexpr std::uint32_t KH_CEILING = 0x4A5058;
constexpr std::uint32_t KH_PLYWOOD = 0xB8935F;
constexpr std::uint32_t KH_PLYWOOD_DARK = 0x9B794B;
constexpr std::uint32_t KH_CRATE = 0x8F7248;
constexpr std::uint32_t KH_CRATE_LIGHT = 0xA98959;
constexpr std::uint32_t KH_PLATFORM = 0x7A7E84;
constexpr std::uint32_t KH_SANDBAG = 0x9E9172;
constexpr std::uint32_t KH_BLUE_ACCENT = 0x3898E8;
constexpr std::uint32_t KH_ORANGE_ACCENT = 0xE88A2E;

void addRegion(Map& m, float x0, float x1, float y0, float y1, float z0, float z1, std::uint32_t color,
               BlockKind kind) {
    const float ax0 = std::min(x0, x1), ax1 = std::max(x0, x1);
    const float ay0 = std::min(y0, y1), ay1 = std::max(y0, y1);
    const float az0 = std::min(z0, z1), az1 = std::max(z0, z1);
    Block b;
    b.center = {0.5f * (ax0 + ax1), 0.5f * (ay0 + ay1), 0.5f * (az0 + az1)};
    b.size = {ax1 - ax0, ay1 - ay0, az1 - az0};
    b.color = color;
    b.kind = kind;
    m.blocks.push_back(b);
}

// Adds a region and its exact 180-degree rotated mirror around (0, 0).
void addMirrored(Map& m, float x0, float x1, float y0, float y1, float z0, float z1, std::uint32_t color,
                 BlockKind kind) {
    addRegion(m, x0, x1, y0, y1, z0, z1, color, kind);
    addRegion(m, -x1, -x0, y0, y1, -z1, -z0, color, kind);
}

// Adds a thin penetrable plywood divider along X with a horizontal eye-level firing slit.
void addMirroredSlitWallX(Map& m, float x0, float x1, float zCenter, float thickness, float height,
                          float slitX0, float slitX1, float slitY0, float slitY1) {
    const float z0 = zCenter - 0.5f * thickness;
    const float z1 = zCenter + 0.5f * thickness;
    // Bottom wall below firing slit
    addMirrored(m, x0, x1, 0.0f, slitY0, z0, z1, KH_PLYWOOD, BlockKind::Wall);
    // Top lintel above firing slit
    addMirrored(m, x0, x1, slitY1, height, z0, z1, KH_PLYWOOD_DARK, BlockKind::Wall);
    // Left and right jambs framing the firing slit
    if (slitX0 > x0 + 0.05f) addMirrored(m, x0, slitX0, slitY0, slitY1, z0, z1, KH_PLYWOOD, BlockKind::Wall);
    if (slitX1 < x1 - 0.05f) addMirrored(m, slitX1, x1, slitY0, slitY1, z0, z1, KH_PLYWOOD, BlockKind::Wall);
}

// 5 smooth steps along X rising from xBottom (y=0) to xTop (y=height).
void addStairsX(Map& m, float xBottom, float xTop, float z0, float z1, float height, std::uint32_t color) {
    constexpr int STEPS = 5;
    const float dx = (xTop - xBottom) / static_cast<float>(STEPS);
    for (int i = 1; i <= STEPS; ++i) {
        const float a = xBottom + dx * static_cast<float>(i - 1);
        const float b = a + dx;
        const float topY = height * static_cast<float>(i) / static_cast<float>(STEPS);
        addRegion(m, a, b, 0.0f, topY, z0, z1, color, BlockKind::Ramp);
    }
}

} // namespace

Map buildKillhouseMap() {
    using namespace killhouse;
    Map m;
    m.pvp = true;
    m.waves = false;

    // Two opposing spawns (North = Blue side facing +Z, South = Orange side facing -Z).
    m.playerSpawn = SPAWN_NORTH;
    m.playerSpawnYaw = SPAWN_NORTH_YAW;
    m.pvpSpawns = {SPAWN_NORTH, SPAWN_SOUTH};
    m.pvpSpawnYaws = {SPAWN_NORTH_YAW, SPAWN_SOUTH_YAW};

    // --- 1. Closed Indoor Hall Shell (22 m x 30 m x 6.6 m) ---
    addRegion(m, -HALF_X - 1.0f, HALF_X + 1.0f, -0.5f, 0.0f, -HALF_Z - 1.0f, HALF_Z + 1.0f, KH_FLOOR,
              BlockKind::Floor);
    // Perimeter concrete walls
    addRegion(m, -HALF_X - 0.6f, HALF_X + 0.6f, 0.0f, CEILING_Y, -HALF_Z - 0.6f, -HALF_Z, KH_WALL_OUTER,
              BlockKind::Wall);
    addRegion(m, -HALF_X - 0.6f, HALF_X + 0.6f, 0.0f, CEILING_Y, HALF_Z, HALF_Z + 0.6f, KH_WALL_OUTER,
              BlockKind::Wall);
    addRegion(m, -HALF_X - 0.6f, -HALF_X, 0.0f, CEILING_Y, -HALF_Z, HALF_Z, KH_WALL_OUTER, BlockKind::Wall);
    addRegion(m, HALF_X, HALF_X + 0.6f, 0.0f, CEILING_Y, -HALF_Z, HALF_Z, KH_WALL_OUTER, BlockKind::Wall);
    // Solid indoor ceiling (keeps grenades indoors; rendered shadowless in killhouse_world.cpp)
    addRegion(m, -HALF_X - 0.6f, HALF_X + 0.6f, CEILING_Y, CEILING_Y + 0.5f, -HALF_Z - 0.6f, HALF_Z + 0.6f,
              KH_CEILING, BlockKind::Metal);

    // Subtle colored orientation stripes mounted on the North (Blue) and South (Orange) back walls
    addRegion(m, -5.5f, 5.5f, 2.65f, 3.05f, -HALF_Z + 0.01f, -HALF_Z + 0.09f, KH_BLUE_ACCENT, BlockKind::Marker);
    addRegion(m, -5.5f, 5.5f, 2.65f, 3.05f, HALF_Z - 0.09f, HALF_Z - 0.01f, KH_ORANGE_ACCENT, BlockKind::Marker);

    // --- 2. Raised Center Tiebreaker Platform (0, 0) ---
    addRegion(m, -ZONE_HALF_X, ZONE_HALF_X, 0.0f, ZONE_FLOOR_Y, -ZONE_HALF_Z, ZONE_HALF_Z, KH_PLATFORM,
              BlockKind::ClimbWall);
    // Symmetrical East & West wooden steps leading onto the center platform
    addStairsX(m, -ZONE_HALF_X - 2.0f, -ZONE_HALF_X, -0.95f, 0.95f, ZONE_FLOOR_Y, KH_CRATE_LIGHT);
    addStairsX(m, ZONE_HALF_X + 2.0f, ZONE_HALF_X, -0.95f, 0.95f, ZONE_FLOOR_Y, KH_CRATE_LIGHT);
    // Diagonal waist-high corner shields on top of the platform (tactical cover without blocking sightlines)
    addMirrored(m, -ZONE_HALF_X, -0.85f, ZONE_FLOOR_Y, ZONE_FLOOR_Y + 0.96f, -ZONE_HALF_Z, -ZONE_HALF_Z + 0.16f,
                KH_SANDBAG, BlockKind::Wall);
    addMirrored(m, -ZONE_HALF_X, -ZONE_HALF_X + 0.16f, ZONE_FLOOR_Y, ZONE_FLOOR_Y + 0.96f, -ZONE_HALF_Z + 0.16f,
                -1.10f, KH_SANDBAG, BlockKind::Wall);

    // --- 3. Spawn Baffle & Flanking Crates (prevents spawn-to-spawn instant sniping) ---
    addMirrored(m, -1.9f, 1.9f, 0.0f, 2.55f, -10.05f, -9.81f, KH_PLYWOOD_DARK, BlockKind::Wall);
    // Wide 1.4 m exits left and right of the baffle, flanked by mantleable crate stacks
    addMirrored(m, -4.6f, -3.3f, 0.0f, 1.15f, -10.55f, -9.35f, KH_CRATE, BlockKind::ClimbWall);
    addMirrored(m, 3.3f, 4.5f, 0.0f, 0.95f, -10.45f, -9.45f, KH_CRATE_LIGHT, BlockKind::ClimbWall);
    // Rear corner sandbag cover for late-round retakes
    addMirrored(m, -9.2f, -7.4f, 0.0f, 1.02f, -11.4f, -10.7f, KH_SANDBAG, BlockKind::ClimbWall);

    // --- 4. Center Lane Plywood Dividers with Firing Slits & Barricades ---
    // Penetrable 0.12 m OSB/plywood divider with horizontal eye-level firing slit
    addMirroredSlitWallX(m, -4.1f, -1.5f, -5.65f, 0.12f, 2.60f, -3.65f, -1.95f, 1.20f, 1.72f);
    // Opposite side waist-high crate/sandbag cover overlooking the center platform
    addMirrored(m, 1.5f, 3.9f, 0.0f, 1.05f, -6.05f, -5.25f, KH_SANDBAG, BlockKind::ClimbWall);

    // --- 5. Outer Side Lanes (3-lane tactical CQB & vertical mantle angles) ---
    // NW plywood shoot-house wall with doorway (X in [-7.3, -5.7]) and firing slit
    addMirroredSlitWallX(m, -HALF_X, -7.3f, -6.65f, 0.12f, 2.75f, -10.2f, -8.1f, 1.22f, 1.72f);
    addMirrored(m, -5.7f, -5.3f, 0.0f, 2.75f, -6.71f, -6.59f, KH_PLYWOOD_DARK, BlockKind::Wall);

    // NE crate cluster with mantle step onto tall lookout crate
    addMirrored(m, 6.8f, 8.3f, 0.0f, 1.70f, -8.6f, -7.1f, KH_CRATE, BlockKind::Crate);
    addMirrored(m, 8.3f, 9.4f, 0.0f, 0.85f, -8.45f, -7.25f, KH_CRATE_LIGHT, BlockKind::ClimbWall);
    addMirrored(m, 6.0f, 7.25f, 0.0f, 1.15f, -4.4f, -3.2f, KH_CRATE, BlockKind::ClimbWall);

    // Mid-flank elevated mantle deck (West mirrored to East) overlooking center platform & flank lane
    addMirrored(m, -HALF_X, -8.65f, 0.0f, 1.48f, -2.5f, 0.7f, KH_PLATFORM, BlockKind::ClimbWall);
    // Step crate to climb up cleanly from the North side
    addMirrored(m, -10.55f, -9.05f, 0.0f, 0.76f, -3.6f, -2.5f, KH_CRATE_LIGHT, BlockKind::ClimbWall);
    // Chest-high penetrable plywood guard rail on the elevated deck facing center
    addMirrored(m, -8.77f, -8.65f, 1.48f, 2.42f, -2.35f, 0.55f, KH_PLYWOOD, BlockKind::Wall);
    // Forward flank cover box (1.4 m corridor between stairs at -4.2 and box at -5.8; 1.4 m to deck at -8.65)
    addMirrored(m, -7.2f, -5.85f, 0.0f, 1.18f, -1.75f, -0.40f, KH_CRATE, BlockKind::ClimbWall);

    return m;
}

} // namespace milly
