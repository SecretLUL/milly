#include "core/map.h"

#include <cmath>
#include <initializer_list>

namespace milly {

namespace {

// Gray tones of the test map, with a few color accents for orientation.
constexpr std::uint32_t FLOOR_COLOR = 0x8A8D90;
constexpr std::uint32_t WALL_COLOR = 0x9C9FA3;
constexpr std::uint32_t BORDER_COLOR = 0x6F7276;
constexpr std::uint32_t CRATE_COLOR = 0xA7A39A;
constexpr std::uint32_t CRATE_DARK_COLOR = 0x8F8B82;
constexpr std::uint32_t RAMP_COLOR = 0xB0AA98;
constexpr std::uint32_t CLIMB_COLOR = 0x7FA08A;   // greenish: mantleable
constexpr std::uint32_t TOO_HIGH_COLOR = 0xA88080; // reddish: too high to mantle
constexpr std::uint32_t MARKER_COLOR = 0xD9A441;

void addBox(Map& m, Vec3 center, Vec3 size, std::uint32_t color, BlockKind kind) {
    Block b;
    b.center = center;
    b.size = size;
    b.color = color;
    b.kind = kind;
    m.blocks.push_back(b);
}

// Box resting on a floor at height `floorY`.
void addStandingBox(Map& m, float x, float z, Vec3 size, std::uint32_t color, BlockKind kind, float floorY = 0.0f) {
    addBox(m, {x, floorY + size.y * 0.5f, z}, size, color, kind);
}

void addFloorAndPerimeter(Map& m, float halfSize) {
    addBox(m, {0.0f, -0.5f, 0.0f}, {2.0f * halfSize + 10.0f, 1.0f, 2.0f * halfSize + 10.0f}, FLOOR_COLOR, BlockKind::Floor);
    const float height = 4.0f;
    addStandingBox(m, 0.0f, halfSize + 0.5f, {2.0f * halfSize + 2.0f, height, 1.0f}, BORDER_COLOR, BlockKind::Wall);
    addStandingBox(m, 0.0f, -halfSize - 0.5f, {2.0f * halfSize + 2.0f, height, 1.0f}, BORDER_COLOR, BlockKind::Wall);
    addStandingBox(m, halfSize + 0.5f, 0.0f, {1.0f, height, 2.0f * halfSize}, BORDER_COLOR, BlockKind::Wall);
    addStandingBox(m, -halfSize - 0.5f, 0.0f, {1.0f, height, 2.0f * halfSize}, BORDER_COLOR, BlockKind::Wall);
}

} // namespace

Map buildEmptyMap() {
    Map m;
    addFloorAndPerimeter(m, 40.0f);
    m.playerSpawn = {0.0f, 0.0f, 0.0f};
    return m;
}

Map buildMap(const std::string& scene) {
    if (scene == "range") return buildShootingRange();
    if (scene == "waves") return buildIndustrialMap(false);
    if (scene == "fortress") return buildIndustrialMap(true);
    if (scene == "pvp1v1" || scene == "killhouse") return buildKillhouseMap();
    return buildTestMap();
}

Map buildShootingRange() {
    using namespace range;
    Map m;
    m.damageNumbers = true;

    // Built in local coordinates (firing toward +Z, +X left), then rotated 180 degrees at the end.
    auto local = [](Vec3 v) { return Vec3{-v.x, v.y, -v.z}; };

    // --- Floor and walls: 40 m wide, 170 m long ---------------------------------------------
    addBox(m, {0.0f, -0.5f, 77.0f}, {44.0f, 1.0f, 174.0f}, FLOOR_COLOR, BlockKind::Floor);
    addStandingBox(m, 0.0f, 162.5f, {42.0f, 6.0f, 1.0f}, BORDER_COLOR, BlockKind::Wall); // backstop
    addStandingBox(m, 0.0f, -8.5f, {42.0f, 4.0f, 1.0f}, BORDER_COLOR, BlockKind::Wall);
    addStandingBox(m, 20.5f, 77.0f, {1.0f, 4.0f, 170.0f}, BORDER_COLOR, BlockKind::Wall);
    addStandingBox(m, -20.5f, 77.0f, {1.0f, 4.0f, 170.0f}, BORDER_COLOR, BlockKind::Wall);

    // --- Distance markers every 10 m ----------------------------------------------------------
    for (int i = 1; i <= 15; ++i) {
        const float z = 10.0f * static_cast<float>(i);
        const float height = (i % 5 == 0) ? 1.0f : 0.4f; // 50, 100, and 150 m are taller
        addStandingBox(m, 3.6f, z, {0.25f, height, 0.25f}, MARKER_COLOR, BlockKind::Marker);
        addStandingBox(m, -3.6f, z, {0.25f, height, 0.25f}, MARKER_COLOR, BlockKind::Marker);
    }

    // --- Shooting bays: yellow floor plates ---------------------------------------------------
    for (const Vec3& spot : {BAY_TARGETS, BAY_RECOIL, BAY_DUMMIES, BAY_WALLS}) {
        const Vec3 bay = local(spot);
        addBox(m, {bay.x, 0.01f, bay.z}, {1.2f, 0.02f, 1.2f}, MARKER_COLOR, BlockKind::Marker);
    }

    // --- Lane 1 (right of center): targets at 10, 25, 50, 100, and 150 m ----------------------
    for (int i = 0; i < TARGET_COUNT; ++i) {
        const float x = -TARGET_X[i], z = TARGET_DISTANCES[i];
        addStandingBox(m, x, z + 0.10f, {0.10f, TARGET_HEIGHT, 0.10f}, CRATE_DARK_COLOR, BlockKind::Wall); // post
        addBox(m, {x, TARGET_HEIGHT, z}, {1.0f, 1.0f, 0.06f}, 0xECECE6, BlockKind::Target);                 // target
        addBox(m, {x, TARGET_HEIGHT, z - 0.035f}, {0.6f, 0.6f, 0.01f}, 0x2E3134, BlockKind::Target);       // ring
        addBox(m, {x, TARGET_HEIGHT, z - 0.045f}, {0.2f, 0.2f, 0.01f}, 0xC8372B, BlockKind::Target);       // bullseye
    }

    // --- Lane 2 (far right): recoil pattern wall (15 m) ---------------------------------------
    const Vec3 wall = local(RECOIL_WALL);
    addBox(m, wall, {6.0f, 5.0f, 0.5f}, 0xD9D8D0, BlockKind::TargetWall);
    // Crosshair at 1.5 m height
    addBox(m, {wall.x, 1.5f, wall.z - 0.255f}, {0.30f, 0.04f, 0.01f}, 0xC8372B, BlockKind::Target);
    addBox(m, {wall.x, 1.5f, wall.z - 0.255f}, {0.04f, 0.30f, 0.01f}, 0xC8372B, BlockKind::Target);

    // --- Bipod ledge (left of spawn, keeping center lane clear) -------------------------------
    const Vec3 ledge = local(BIPOD_LEDGE);
    addStandingBox(m, ledge.x, ledge.z, {2.0f, ledge.y, 0.5f}, CLIMB_COLOR, BlockKind::ClimbWall);

    // --- Center lane: dummies at 30 and 60 m --------------------------------------------------
    m.dummies.push_back({{-1.2f, 0.0f, 30.0f}, PI, false});
    m.dummies.push_back({{1.2f, 0.0f, 60.0f}, PI, false});

    // --- Lane 4 (left): unarmored and armored dummy side by side (15 m) -----------------------
    m.dummies.push_back({{6.0f, 0.0f, 15.0f}, PI, false});
    m.dummies.push_back({{8.5f, 0.0f, 15.0f}, PI, true});

    // --- Lane 5 (far left): thin and thick walls with a dummy behind each ---------------------
    addStandingBox(m, 12.5f, 12.0f, {2.6f, 2.4f, THIN_WALL}, 0xB08D57, BlockKind::Wall); // wood
    addStandingBox(m, 16.5f, 12.0f, {2.6f, 2.4f, THICK_WALL}, WALL_COLOR, BlockKind::Wall); // concrete
    m.dummies.push_back({{12.5f, 0.0f, 14.0f}, PI, false});
    m.dummies.push_back({{16.5f, 0.0f, 14.0f}, PI, false});

    // --- Lane 6 (far left rear): dummy group for grenade launcher (40 m) ----------------------
    m.dummies.push_back({{12.0f, 0.0f, 40.0f}, PI, false});
    m.dummies.push_back({{10.4f, 0.0f, 41.2f}, PI, false});
    m.dummies.push_back({{13.6f, 0.0f, 41.2f}, PI, false});
    m.dummies.push_back({{10.8f, 0.0f, 38.6f}, PI, false});
    m.dummies.push_back({{13.2f, 0.0f, 38.6f}, PI, false});

    // --- Center lane rear: dummy at 150 m -----------------------------------------------------
    m.dummies.push_back({{0.0f, 0.0f, 150.0f}, PI, false});

    // --- Rotate everything 180 degrees --------------------------------------------------------
    // Player faces -Z with sun behind them: targets, wall, and dummies are front-lit.
    for (Block& block : m.blocks) block.center = local(block.center);
    for (DummySpot& dummy : m.dummies) {
        dummy.pos = local(dummy.pos);
        dummy.yaw = 0.0f; // faces spawn
    }
    m.playerSpawn = {0.0f, 0.0f, 0.0f};
    m.playerSpawnYaw = FIRE_DIRECTION_YAW;
    return m;
}

Map buildTestMap() {
    Map m;
    addFloorAndPerimeter(m, 30.0f);
    m.playerSpawn = {0.0f, 0.0f, -25.0f};
    m.playerSpawnYaw = 0.0f; // looking toward +Z, into the map

    // --- Cover in front of spawn --------------------------------------------------------------
    addStandingBox(m, 0.0f, m.playerSpawn.z + 3.0f, {14.0f, 2.0f, 0.5f}, CLIMB_COLOR, BlockKind::ClimbWall);

    // --- Distance markers along center lane (every 10 m from spawn) ---------------------------
    for (int i = 1; i <= 5; ++i) {
        const float z = m.playerSpawn.z + 10.0f * static_cast<float>(i);
        addStandingBox(m, 3.2f, z, {0.25f, 0.25f * static_cast<float>(i), 0.25f}, MARKER_COLOR, BlockKind::Marker);
        addStandingBox(m, -3.2f, z, {0.25f, 0.25f * static_cast<float>(i), 0.25f}, MARKER_COLOR, BlockKind::Marker);
    }

    // --- Mantle course left of spawn (+X): walls with increasing height -----------------------
    addStandingBox(m, 13.0f, -20.0f, {5.0f, 1.0f, 0.5f}, CLIMB_COLOR, BlockKind::ClimbWall);
    addStandingBox(m, 13.0f, -15.5f, {5.0f, 1.5f, 0.5f}, CLIMB_COLOR, BlockKind::ClimbWall);
    addStandingBox(m, 13.0f, -11.0f, {5.0f, 2.1f, 0.5f}, CLIMB_COLOR, BlockKind::ClimbWall);
    addStandingBox(m, 13.0f, -6.5f, {5.0f, 3.2f, 0.5f}, TOO_HIGH_COLOR, BlockKind::Wall);

    // --- Crates right of spawn (-X) -----------------------------------------------------------
    addStandingBox(m, -9.0f, -20.0f, {1.0f, 1.0f, 1.0f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -11.5f, -18.0f, {1.5f, 1.5f, 1.5f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, -14.0f, -21.0f, {2.0f, 1.0f, 1.0f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -16.0f, -16.0f, {1.5f, 1.5f, 1.5f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -16.0f, -16.0f, {1.0f, 1.0f, 1.0f}, CRATE_DARK_COLOR, BlockKind::Crate, 1.5f); // stacked
    addStandingBox(m, -20.0f, -12.0f, {3.0f, 2.0f, 1.5f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, -8.0f, -12.0f, {1.0f, 1.0f, 1.0f}, CRATE_COLOR, BlockKind::Crate);

    // --- Low passage right of center: crouch or slide only ------------------------------------
    addStandingBox(m, -8.5f, -2.0f, {0.5f, 2.2f, 2.0f}, WALL_COLOR, BlockKind::Wall);
    addStandingBox(m, -15.5f, -2.0f, {0.5f, 2.2f, 2.0f}, WALL_COLOR, BlockKind::Wall);
    addBox(m, {-12.0f, 1.25f + 0.475f, -2.0f}, {6.5f, 0.95f, 2.0f}, WALL_COLOR, BlockKind::Wall);
    addStandingBox(m, -20.5f, -2.0f, {9.5f, 2.2f, 0.5f}, WALL_COLOR, BlockKind::Wall);
    addStandingBox(m, -5.75f, -2.0f, {5.0f, 2.2f, 0.5f}, WALL_COLOR, BlockKind::Wall);

    // --- Center cover -------------------------------------------------------------------------
    addStandingBox(m, 0.0f, 2.0f, {6.0f, 1.2f, 0.5f}, WALL_COLOR, BlockKind::ClimbWall);
    addStandingBox(m, 5.0f, -8.0f, {1.5f, 1.5f, 1.5f}, CRATE_COLOR, BlockKind::Crate);
    addStandingBox(m, -2.0f, -10.0f, {2.5f, 1.0f, 1.0f}, CRATE_DARK_COLOR, BlockKind::Crate);

    // --- Elevated platform rear left (+X, +Z), top at 2.5 m ------------------------------------
    const float ph = 2.5f;
    addStandingBox(m, 15.0f, 15.0f, {12.0f, ph, 10.0f}, WALL_COLOR, BlockKind::Wall);
    addStandingBox(m, 15.0f, 19.8f, {12.0f, 1.0f, 0.4f}, WALL_COLOR, BlockKind::Wall, ph);
    addStandingBox(m, 20.8f, 15.0f, {0.4f, 1.0f, 10.0f}, WALL_COLOR, BlockKind::Wall, ph);

    // Ramp from front (-Z) onto platform: 8 m long, 3 m wide.
    {
        const float run = 8.0f;
        const float angle = std::atan2(ph, run);
        const float len = std::sqrt(run * run + ph * ph);
        const float thickness = 0.4f;
        Block ramp;
        ramp.size = {3.0f, thickness, len};
        ramp.center = {11.0f, ph * 0.5f - 0.5f * thickness * std::cos(angle), 6.0f + 0.5f * thickness * std::sin(angle)};
        ramp.pitch = -angle;
        ramp.color = RAMP_COLOR;
        ramp.kind = BlockKind::Ramp;
        m.blocks.push_back(ramp);
    }

    // Stairs from side (-X) onto platform: 10 steps of 25 cm.
    for (int step = 1; step <= 10; ++step) {
        const float height = 0.25f * static_cast<float>(step);
        const float x = 9.0f - 0.35f * static_cast<float>(10 - step) - 0.175f;
        addStandingBox(m, x, 16.5f, {0.35f, height, 3.0f}, RAMP_COLOR, BlockKind::Ramp);
    }

    // --- House rear right (-X, +Z): 10 x 8 m, open roof, door and window ----------------------
    {
        const float hx = -17.0f, hz = 15.0f;
        const float wh = 3.0f, wd = 0.3f;
        addStandingBox(m, hx - 2.85f, hz - 4.0f, {4.3f, wh, wd}, WALL_COLOR, BlockKind::Wall);
        addStandingBox(m, hx + 2.85f, hz - 4.0f, {4.3f, wh, wd}, WALL_COLOR, BlockKind::Wall);
        addBox(m, {hx, 2.2f + 0.4f, hz - 4.0f}, {1.4f, 0.8f, wd}, WALL_COLOR, BlockKind::Wall);
        addStandingBox(m, hx, hz + 4.0f, {10.0f, wh, wd}, WALL_COLOR, BlockKind::Wall);
        addStandingBox(m, hx - 5.0f, hz, {wd, wh, 8.0f}, WALL_COLOR, BlockKind::Wall);
        addStandingBox(m, hx + 5.0f, hz - 2.5f, {wd, wh, 3.0f}, WALL_COLOR, BlockKind::Wall);
        addStandingBox(m, hx + 5.0f, hz + 2.5f, {wd, wh, 3.0f}, WALL_COLOR, BlockKind::Wall);
        addStandingBox(m, hx + 5.0f, hz, {wd, 1.0f, 2.0f}, WALL_COLOR, BlockKind::ClimbWall);
        addBox(m, {hx + 5.0f, 2.2f + 0.4f, hz}, {wd, 0.8f, 2.0f}, WALL_COLOR, BlockKind::Wall);
        addStandingBox(m, hx - 3.0f, hz + 2.5f, {1.5f, 1.0f, 1.0f}, CRATE_COLOR, BlockKind::Crate);
    }

    // --- Rear center containers ---------------------------------------------------------------
    addStandingBox(m, 2.0f, 21.0f, {2.5f, 2.6f, 6.0f}, CRATE_DARK_COLOR, BlockKind::Crate);
    addStandingBox(m, -6.0f, 24.0f, {1.5f, 1.5f, 1.5f}, CRATE_COLOR, BlockKind::Crate);

    // --- Fixed enemy patrol paths -------------------------------------------------------------
    m.patrols = {
        {{-6.0f, 0.0f, 8.0f}, {5.0f, 0.0f, 8.0f}},
        {{11.0f, ph, 12.5f}, {18.5f, ph, 17.5f}},
        {{-17.0f, 0.0f, 14.0f}},
        {{-9.0f, 0.0f, 27.0f}, {11.0f, 0.0f, 27.0f}},
        {{-25.0f, 0.0f, 0.5f}, {-25.0f, 0.0f, 9.0f}},
        {{25.0f, 0.0f, -4.0f}, {25.0f, 0.0f, 8.0f}, {17.0f, 0.0f, 3.0f}},
    };
    return m;
}

} // namespace milly
