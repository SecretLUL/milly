// The Map: static boxes, player spawn point, and enemy patrol/spawn paths.
#pragma once

#include "core/math.h"

#include <cstdint>
#include <string>
#include <vector>

namespace milly {

// Intended purpose of a box; the renderer picks materials/appearance from this.
enum class BlockKind : std::uint8_t {
    Floor,
    Wall,
    Crate,
    Ramp,
    ClimbWall, // mantleable wall
    Marker,    // distance markers and visual guides
    Target,    // shooting range: bullet impacts remain visible
    TargetWall, // shooting range: large grid wall, bullet impacts remain visible
    Metal,     // catwalk, container, metal stairs: metal footstep audio
    Railing,   // thin railing on catwalks
};

// A static box in the map.
struct Block {
    Vec3 center;
    Vec3 size;
    std::uint32_t color = 0x808080; // 0xRRGGBB
    float pitch = 0.0f;             // rotation around X axis (for ramps), radians
    float yaw = 0.0f;               // rotation around vertical axis, radians
    BlockKind kind = BlockKind::Wall;

    // Translation and rotation only, without scale.
    Mat4 transform() const { return translation(center) * rotationY(yaw) * rotationX(pitch); }
    // Transforms the unit cube to this box's world position, orientation, and size.
    Mat4 modelMatrix() const { return transform() * scaling(size); }
};

// Shooting range dummy placement.
struct DummySpot {
    Vec3 pos;
    float yaw = 0.0f;
    bool armored = false;
};

// A stair/climb link that has a counterpart (e.g., east and west stairs in the office building).
// Enemies split up: half avoid side 1, the other half avoid side 2 (core/navigation).
struct ClimbLink {
    Vec3 from, to; // bounding box around the stairs (min and max corners)
    int side = 1;  // 1 or 2
};

// Ground footprint of a building (top-down, all floors and roof).
// Snipers never enter buildings: they pick positions outside.
struct Building {
    float x0 = 0.0f, x1 = 0.0f, z0 = 0.0f, z1 = 0.0f;
    bool contains(Vec3 p) const { return p.x >= x0 && p.x <= x1 && p.z >= z0 && p.z <= z1; }
};

// Unlockable outer sector on the Industrial map (Operation Fortress, v4.0).
// Gate blocks are stored here (not in Map::blocks) so Recast builds a connected navmesh
// across all sectors while Physics registers the closed gates dynamically until unlocked.
struct SectorDef {
    int id = 0;                 // 0..3 (A..D)
    int unlockWave = 3;         // automatic unlock wave (3, 8, 13, 18)
    int cost = 0;               // legacy cash cost (sectors now auto-open by wave)
    bool hasBreach = false;     // true for high-risk Sectors C & D (activates outer Basalt siege airlock)
    float x0 = 0.0f, x1 = 0.0f; // world X bounds (x0 <= x1)
    float z0 = 0.0f, z1 = 0.0f; // world Z bounds (z0 <= z1)
    Block gateBlock;            // main 6 m steel gate blocking the perimeter opening while locked
    Block backGateBlock;        // secondary 2.2 m connecting passage gate while locked
    Vec3 gatePromptPos;         // central-yard approach position for gate beacon/marker
    Vec3 basePos;               // defendable Sector Base Command Reactor position (ground level)
    Vec3 breachSpawn;           // outer Basalt siege airlock spawn point (used when hasBreach is true)
    const char* name = "";      // English fallback display name
    const char* nameKey = "";   // localization key in assets/lang/en.toml

    bool containsXZ(Vec3 p) const {
        if (p.x >= x0 && p.x <= x1 && p.z >= z0 && p.z <= z1) return true;
        if (hasBreach && std::fabs(p.x - breachSpawn.x) <= 5.5f && std::fabs(p.z - breachSpawn.z) <= 5.5f) {
            return true;
        }
        return false;
    }
};

// Fixed fortification build pad (23 total on Industrial map: 3 Central Yard starter + 20 outer sector).
// padType matches fortress::PadType (0 = Choke, 1 = Defense, 2 = Heavy) without coupling map.h to fortress.h.
struct PadDef {
    std::uint8_t padId = 0;    // 0..22
    Vec3 pos;                  // center point on floor or elevated deck
    std::uint8_t padType = 0;  // 0 = Choke, 1 = Defense, 2 = Heavy
    std::int8_t sectorId = -1; // -1 = Central Yard starter, 0..3 = outer sector A..D
    float defaultYaw = 0.0f;   // initial turret/structure facing angle in radians
};

struct Map {
    std::vector<Block> blocks;
    // Paired stairs for enemy pathing.
    std::vector<ClimbLink> climbLinks;
    // Building footprints (for snipers staying outdoors).
    std::vector<Building> buildings;
    Vec3 playerSpawn;
    float playerSpawnYaw = 0.0f;
    // Fixed enemy patrol paths. A 1-point path means stationary guard.
    std::vector<std::vector<Vec3>> patrols;
    // Range dummies. If a map has dummies, it has no soldiers.
    std::vector<DummySpot> dummies;
    // Show floating damage numbers on hit (shooting range only).
    bool damageNumbers = false;

    // --- Wave Mode ---
    bool waves = false;
    // Enemy spawn points (inside the airlocks by the gates).
    std::vector<Vec3> entrances;
    // Explosive barrels (center of bottom face).
    std::vector<Vec3> barrels;

    // --- Operation Fortress (v4.0) ---
    // Dedicated base-defense & economy mode on the expanded Industrial map.
    // False for Classic Wave Mode (no outer sectors, Sector Bases, build pads, or shop).
    bool fortress = false;
    // Central Yard Main Command Base (destroying this ends the round; outer sector bases are non-fatal outposts).
    bool hasMainBase = false;
    Vec3 mainBasePos{};
    // Unlockable outer sectors and fixed fortification build pads.
    std::vector<SectorDef> sectors;
    std::vector<PadDef> pads;

    // --- PvP Mode ---
    bool pvp = false;
    std::vector<Vec3> pvpSpawns;
    std::vector<float> pvpSpawnYaws;
};

// Gray test map: ~60 x 60 m with crates, ramp, stairs, climbable walls,
// an elevated platform, and a low passage.
Map buildTestMap();

// Shooting range: targets at 10, 25, 50, 100, and 150 m, recoil wall,
// armored and unarmored dummies, thin/thick penetration walls, bipod ledge, and dummy group.
Map buildShootingRange();

// Key locations in the shooting range (for tests and labels).
// Player spawns at origin looking toward -Z (sun at back, targets brightly lit; +X is right).
namespace range {
inline constexpr float FIRE_DIRECTION_YAW = PI; // looking downrange (-Z)
inline constexpr int TARGET_COUNT = 5;
inline constexpr float TARGET_DISTANCES[TARGET_COUNT] = {10.0f, 25.0f, 50.0f, 100.0f, 150.0f};
inline constexpr float TARGET_X[TARGET_COUNT] = {4.5f, 5.5f, 6.3f, 8.0f, 10.5f};
// Shooting bays (yellow floor plates): exact distances from here.
inline constexpr Vec3 BAY_TARGETS{6.0f, 0.0f, 0.0f};
inline constexpr Vec3 BAY_RECOIL{15.0f, 0.0f, 0.0f};
inline constexpr Vec3 BAY_DUMMIES{-7.25f, 0.0f, 0.0f};
inline constexpr Vec3 BAY_WALLS{-14.5f, 0.0f, 0.0f};
inline constexpr float TARGET_HEIGHT = 1.5f;              // target center height
inline constexpr Vec3 RECOIL_WALL{15.0f, 2.5f, -15.0f};   // wall center
inline constexpr float RECOIL_WALL_FRONT = -14.75f;       // z of front face
inline constexpr Vec3 BIPOD_LEDGE{-3.0f, 1.3f, -3.0f};    // center of top edge of bipod ledge
inline constexpr int DUMMY_30M = 0, DUMMY_60M = 1, DUMMY_UNARMORED = 2, DUMMY_ARMORED = 3;
inline constexpr int DUMMY_BEHIND_THIN = 4, DUMMY_BEHIND_THICK = 5, DUMMY_GROUP = 6; // 6 to 10
inline constexpr int DUMMY_150M = 11; // center lane, 150 m
inline constexpr float THIN_WALL = 0.12f, THICK_WALL = 0.45f;
} // namespace range

// Industrial compound: ~120 x 90 m with perimeter fence, main hall with catwalk,
// office building with roof, container yard, pipe bridge, loading ramp, tank farm, four gates.
// When fortress == true, adds the 4 unlockable outer sectors, Sector Bases & 23 build pads.
// North is -Z: player spawns in the yard facing the hall.
Map buildIndustrialMap(bool fortress = false);
inline Map buildFortressMap() { return buildIndustrialMap(true); }

namespace industrial {
inline constexpr float FENCE_X = 60.0f, FENCE_Z = 45.0f; // fence at |x| = 60, |z| = 45
inline constexpr float CATWALK_HEIGHT = 5.2f;          // hall catwalk and pipe bridge
inline constexpr Vec3 START{0.0f, 0.0f, 4.0f};
// Test checkpoints for pathfinding: on catwalk, on office roof, on stacked containers, on ramp.
inline constexpr Vec3 ON_CATWALK{0.0f, CATWALK_HEIGHT, -37.75f};
inline constexpr Vec3 ON_ROOF{-42.0f, 7.0f, -16.0f};
inline constexpr Vec3 ON_CONTAINERS{34.5f, CATWALK_HEIGHT, -26.0f};
inline constexpr Vec3 ON_RAMP{-40.0f, 1.2f, 34.0f};
} // namespace industrial

// Killhouse / Training Hall (1v1 PvP): ~30 x 22 m closed indoor 3-lane hall with
// plywood dividers, firing slits, crates, mantle ledges, and raised center tiebreaker platform.
Map buildKillhouseMap();

namespace killhouse {
inline constexpr float HALF_X = 11.0f;           // 22 m wide (X in [-11, +11])
inline constexpr float HALF_Z = 15.0f;           // 30 m long (Z in [-15, +15])
inline constexpr float CEILING_Y = 6.6f;         // indoor hall roof height
inline constexpr Vec3 SPAWN_NORTH{0.0f, 0.0f, -12.8f}; // Blue side, facing +Z
inline constexpr float SPAWN_NORTH_YAW = 0.0f;
inline constexpr Vec3 SPAWN_SOUTH{0.0f, 0.0f, 12.8f};  // Orange side, facing -Z
inline constexpr float SPAWN_SOUTH_YAW = PI;
inline constexpr float ZONE_HALF_X = 2.2f;       // raised center tiebreaker platform
inline constexpr float ZONE_HALF_Z = 2.2f;
inline constexpr float ZONE_FLOOR_Y = 1.05f;
} // namespace killhouse

// Empty flat area with minimal obstacles (for automated tests).
Map buildEmptyMap();

// Builds map for a scene: "game" = test map, "range" = shooting range, "waves" = classic industrial,
// "fortress" = Operation Fortress industrial, "pvp1v1" = killhouse.
Map buildMap(const std::string& scene);

} // namespace milly
