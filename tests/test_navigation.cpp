// Tests for enemy navigation (Recast/Detour, from M3).
#include <doctest/doctest.h>

#include "core/map.h"
#include "core/navigation.h"
#include "core/random.h"

#include <cmath>

using namespace milly;

namespace {

Block makeBox(Vec3 center, Vec3 size, float yaw = 0.0f, float pitch = 0.0f) {
    Block b;
    b.center = center;
    b.size = size;
    b.yaw = yaw;
    b.pitch = pitch;
    return b;
}

float heightAt(const Navigation& nav, Vec3 pos) {
    const auto p = nav.nearestPoint(pos, 0.5f);
    REQUIRE(p.has_value());
    return p->y;
}

// Steps all agents until the given agent reaches its target or time runs out.
int walkUntilArrived(Navigation& nav, int agent, Vec3 target, float maxSeconds) {
    const int ticks = static_cast<int>(maxSeconds * 60.0f);
    for (int t = 0; t < ticks; ++t) {
        nav.step(1.0f / 60.0f);
        const Vec3 o = nav.position(agent);
        if (std::hypot(o.x - target.x, o.z - target.z) < 0.6f && std::fabs(o.y - target.y) < 0.6f) return t;
    }
    return -1;
}

} // namespace

TEST_CASE("NavMesh: builds a navmesh from the test map") {
    Navigation nav;
    std::string err;
    REQUIRE(nav.build(buildTestMap().blocks, {}, &err));
    CHECK(nav.ready());
    CHECK(nav.polyCount() > 20);
    // Floor is walkable, and the upper platform is too (top at 2.5 m).
    CHECK(heightAt(nav, {0.0f, 0.0f, -20.0f}) == doctest::Approx(0.0f).epsilon(0.2));
    CHECK(heightAt(nav, {15.0f, 2.5f, 15.0f}) == doctest::Approx(2.5f).epsilon(0.1));
    // Inside a crate there is no navmesh.
    CHECK_FALSE(nav.nearestPoint({-20.0f, 1.0f, -12.0f}, 0.2f).has_value());
}

TEST_CASE("NavMesh: paths go around obstacles and up via ramp or stairs") {
    Navigation nav;
    REQUIRE(nav.build(buildTestMap().blocks));
    const Vec3 start{0.0f, 0.0f, -25.0f}; // player spawn, behind the wall
    const Vec3 top{16.0f, 2.5f, 14.0f};   // on the platform
    const std::vector<Vec3> path = nav.findPath(start, top);
    REQUIRE(path.size() >= 3);
    CHECK(path.back().y == doctest::Approx(2.5f).epsilon(0.1));
    const float len = nav.pathLength(start, top);
    // Straight-line distance ~42 m; path must go around the wall and up, so longer, but not absurd.
    CHECK(len > 42.0f);
    CHECK(len < 90.0f);
    // Into the enclosed house, a path only leads through the door.
    const float intoHouse = nav.pathLength({-17.0f, 0.0f, 5.0f}, {-17.0f, 0.0f, 15.0f});
    CHECK(intoHouse > 9.5f);
    CHECK(intoHouse < 14.0f);
}

TEST_CASE("NavMesh: rotated and tilted boxes are handled properly") {
    std::vector<Block> blocks;
    blocks.push_back(makeBox({0.0f, -0.5f, 0.0f}, {40.0f, 1.0f, 40.0f}));                    // floor
    blocks.push_back(makeBox({0.0f, 1.0f, 0.0f}, {12.0f, 2.0f, 1.0f}, 0.7853982f));          // wall rotated 45 deg
    const float angle = std::atan2(2.0f, 8.0f);
    blocks.push_back(makeBox({10.0f, 1.0f, 0.0f}, {3.0f, 0.3f, 8.25f}, 0.0f, -angle));       // ramp toward +Z
    blocks.push_back(makeBox({10.0f, 1.0f, 7.0f}, {6.0f, 2.0f, 6.0f}));                      // platform at top
    Navigation nav;
    std::string err;
    REQUIRE(nav.build(blocks, {}, &err));
    // On top of the wall there is navmesh, but no path to it. Removing such islands leaves only reachable areas.
    const int before = nav.polyCount();
    CHECK(nav.removeIslands({-3.0f, 0.0f, -3.0f}) < before);
    // Inside and on the rotated wall there is no navmesh, right next to it there is.
    const auto inWall = nav.nearestPoint({0.0f, 0.0f, 0.0f}, 0.2f);
    CHECK_FALSE(inWall.has_value());
    CHECK(nav.nearestPoint({-3.0f, 0.0f, -3.0f}, 0.3f).has_value());
    // Path across the wall must go around the outside.
    CHECK(nav.pathLength({-3.0f, 0.0f, -3.0f}, {3.0f, 0.0f, 3.0f}) > 10.0f);
    // Up the ramp onto the platform (top at 2 m).
    const std::vector<Vec3> path = nav.findPath({10.0f, 0.0f, -10.0f}, {10.0f, 2.0f, 8.0f});
    REQUIRE_FALSE(path.empty());
    CHECK(path.back().y == doctest::Approx(2.0f).epsilon(0.1));
}

TEST_CASE("Agents: reach their target and avoid each other") {
    Navigation nav;
    REQUIRE(nav.build(buildTestMap().blocks));
    // Two agents walk toward each other.
    const int a = nav.addAgent({-8.0f, 0.0f, 8.0f}, 3.0f);
    const int b = nav.addAgent({8.0f, 0.0f, 8.0f}, 3.0f);
    REQUIRE(a >= 0);
    REQUIRE(b >= 0);
    REQUIRE(nav.setTarget(a, {8.0f, 0.0f, 8.0f}));
    REQUIRE(nav.setTarget(b, {-8.0f, 0.0f, 8.0f}));
    float closest = 100.0f;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.step(1.0f / 60.0f);
        const Vec3 pa = nav.position(a), pb = nav.position(b);
        closest = std::min(closest, std::hypot(pa.x - pb.x, pa.z - pb.z));
    }
    // They passed each other without walking through one another.
    CHECK(nav.position(a).x > 6.0f);
    CHECK(nav.position(b).x < -6.0f);
    CHECK(closest > 0.6f);
    CHECK_FALSE(nav.isMoving(a));

    // Ein Läufer findet über die Rampe auf die Plattform.
    const int c = nav.addAgent({0.0f, 0.0f, -20.0f}, 4.0f);
    const Vec3 top{16.0f, 2.5f, 14.0f};
    REQUIRE(nav.setTarget(c, top));
    CHECK(nav.isMoving(c));
    CHECK(walkUntilArrived(nav, c, top, 30.0f) > 0);
}

TEST_CASE("Agents: two runs with the same seed are bit-identical") {
    auto run = []() {
        Navigation nav;
        REQUIRE(nav.build(buildTestMap().blocks));
        Random rng(42);
        std::vector<int> agents;
        for (int i = 0; i < 20; ++i) {
            const auto pos = nav.randomPoint({0.0f, 0.0f, 0.0f}, 25.0f, rng);
            REQUIRE(pos.has_value());
            agents.push_back(nav.addAgent(*pos, 3.5f));
        }
        for (int t = 0; t < 60 * 20; ++t) {
            if (t % 120 == 0) {
                for (int l : agents) {
                    const auto target = nav.randomPoint(nav.position(l), 15.0f, rng);
                    if (target) nav.setTarget(l, *target);
                }
            }
            nav.setObstacle({0.0f, 0.0f, 0.0f}, {}, true);
            nav.step(1.0f / 60.0f);
        }
        return nav.checksum();
    };
    const std::uint64_t first = run();
    const std::uint64_t second = run();
    CHECK(first == second);
}

TEST_CASE("Agents: the player is an obstacle that nobody walks through") {
    Navigation nav;
    REQUIRE(nav.build(buildEmptyMap().blocks));
    const int a = nav.addAgent({0.0f, 0.0f, -10.0f}, 3.0f);
    REQUIRE(nav.setTarget(a, {0.0f, 0.0f, 10.0f}));
    float closest = 100.0f;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.setObstacle({0.0f, 0.0f, 0.0f}, {}, true);
        nav.step(1.0f / 60.0f);
        const Vec3 p = nav.position(a);
        closest = std::min(closest, std::hypot(p.x, p.z));
    }
    CHECK(nav.position(a).z > 8.0f);
    CHECK(closest > 0.5f);
}

TEST_CASE("Industrial map: all areas are reachable on foot, including from every gate") {
    const Map map = buildIndustrialMap();
    CHECK(map.waves);
    CHECK(map.entrances.size() == 4);
    CHECK(map.barrels.size() == 14);
    Navigation nav;
    std::string err;
    REQUIRE(nav.build(map.blocks, {}, &err));
    const int all = nav.polyCount();
    const int reachable = nav.removeIslands(map.playerSpawn);
    MESSAGE("NavMesh polys: " << all << ", reachable: " << reachable);
    CHECK(reachable > 100);
    const Vec3 targets[] = {industrial::ON_CATWALK, industrial::ON_ROOF, industrial::ON_CONTAINERS,
                            industrial::ON_RAMP};
    for (const Vec3& target : targets) {
        CAPTURE(target.x);
        CAPTURE(target.z);
        const auto point = nav.nearestPoint(target, 0.8f);
        REQUIRE(point.has_value());
        CHECK(point->y == doctest::Approx(target.y).epsilon(0.05));
        const std::vector<Vec3> path = nav.findPath(map.playerSpawn, target);
        CHECK_FALSE(path.empty());
    }
    for (const Vec3& gate : map.entrances) {
        CAPTURE(gate.x);
        CAPTURE(gate.z);
        const float len = nav.pathLength(gate, map.playerSpawn);
        CHECK(len > 30.0f);
        CHECK(len < 120.0f);
    }
    // All new outer areas around the new cover are also smoothly walkable.
    const Vec3 zones[] = {{-42.0f, 0.0f, 10.0f}, {-40.0f, 0.0f, -34.0f}, {42.0f, 0.0f, -34.0f},
                          {40.0f, 0.0f, 18.0f},  {4.0f, 0.0f, 32.0f},    {23.0f, 0.0f, -22.0f}};
    for (const Vec3& pos : zones) {
        CAPTURE(pos.x);
        CAPTURE(pos.z);
        CHECK_FALSE(nav.findPath(map.playerSpawn, pos).empty());
    }
}

TEST_CASE("Industrial map: cover breaks map-wide sightlines between gates and outer zones") {
    const Map map = buildIndustrialMap();
    auto lineBlocked = [&](Vec3 from, Vec3 to) {
        const Vec3 d = to - from;
        const float dist = length(d);
        const Vec3 dir = d * (1.0f / dist);
        for (const Block& b : map.blocks) {
            if (b.kind == BlockKind::Floor || b.kind == BlockKind::Railing || b.kind == BlockKind::Marker) continue;
            const float hit = rayHitsBox(from, dir, b.modelMatrix());
            if (hit > 0.0f && hit < dist) return true;
        }
        return false;
    };
    // West gate -> East gate, West gate -> East yard, North gate -> SE lane, South gate -> Hall gate, SW -> East gate.
    CHECK(lineBlocked({-56.0f, 1.7f, 6.0f}, {56.0f, 1.7f, 19.0f}));
    CHECK(lineBlocked({-56.0f, 1.7f, 6.0f}, {25.0f, 1.7f, 6.0f}));
    CHECK(lineBlocked({23.0f, 1.7f, -41.0f}, {23.0f, 1.7f, 22.0f}));
    CHECK(lineBlocked({-5.0f, 1.7f, 41.0f}, {-6.0f, 1.7f, -18.0f}));
    CHECK(lineBlocked({-52.0f, 1.7f, 15.0f}, {56.0f, 1.7f, 19.0f}));
}

TEST_CASE("Climbing: off-mesh links connect single containers & barriers for climbers, not for non-climbers") {
    const Map map = buildIndustrialMap();
    Navigation nav;
    std::string err;
    REQUIRE(nav.build(map.blocks, {}, &err, map.climbLinks, map.buildings));
    nav.removeIslands(map.playerSpawn);
    MESSAGE("Generated climb/vault links on industrial map: " << nav.climbLinkCount());
    CHECK(nav.climbLinkCount() >= 40);

    // Single containers (no stairs): Yard container (-20..-17.56, 18..24.1) and Container yard row B (38..40.44, -20..-13.9).
    const Vec3 yardContainer{-18.8f, 2.6f, 21.0f};
    const Vec3 rowBContainer{39.2f, 2.6f, -17.0f};
    for (const Vec3& roof : {yardContainer, rowBContainer}) {
        CAPTURE(roof.x);
        CAPTURE(roof.z);
        // For non-climbers the container roof remains unreachable (no point on top, no path up).
        CHECK_FALSE(nav.nearestPoint(roof, 0.8f, false).has_value());
        const std::vector<Vec3> pathWithout = nav.findPath(map.playerSpawn, roof, false, false);
        CHECK((pathWithout.empty() || pathWithout.back().y < 0.5f));
        // For climbers there is both a navmesh poly and a complete path up!
        const auto p = nav.nearestPoint(roof, 0.8f, true);
        REQUIRE(p.has_value());
        CHECK(p->y == doctest::Approx(2.6f).epsilon(0.15));
        const std::vector<Vec3> path = nav.findPath(map.playerSpawn, roof, false, true);
        REQUIRE_FALSE(path.empty());
        CHECK(path.back().y == doctest::Approx(2.6f).epsilon(0.15));
    }

    // 9 m hall roof and 3 m fence remain unreachable for EVERYONE (even climbers).
    CHECK_FALSE(nav.nearestPoint({-4.0f, 9.0f, -27.0f}, 0.8f, true).has_value());
    CHECK_FALSE(nav.nearestPoint({0.0f, 3.0f, -45.0f}, 0.5f, true).has_value());

    // A climb-capable agent climbs onto the yard container smoothly and back down afterward.
    const int climber = nav.addAgent({-23.5f, 0.0f, 21.0f}, 5.5f, false, true);
    REQUIRE(climber >= 0);
    REQUIRE(nav.setTarget(climber, yardContainer));
    int climbTicks = 0;
    bool midHeightSeen = false;
    int arrivedTop = -1;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.step(1.0f / 60.0f);
        const Vec3 p = nav.position(climber);
        if (nav.isClimbing(climber)) ++climbTicks;
        if (p.y > 0.6f && p.y < 2.1f) midHeightSeen = true;
        if (arrivedTop < 0 && std::hypot(p.x - yardContainer.x, p.z - yardContainer.z) < 0.8f &&
            std::fabs(p.y - 2.6f) < 0.35f) {
            arrivedTop = t;
            break;
        }
    }
    MESSAGE("Yard container climbed after " << arrivedTop << " ticks, of which " << climbTicks << " climb ticks");
    CHECK(arrivedTop > 0);
    CHECK(climbTicks >= 30); // no instant teleport (at least 0.5 s climb duration)
    CHECK(midHeightSeen);

    // Climbing back down also works smoothly.
    const Vec3 groundTarget{-23.5f, 0.0f, 21.0f};
    REQUIRE(nav.setTarget(climber, groundTarget));
    int arrivedBottom = -1;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.step(1.0f / 60.0f);
        const Vec3 p = nav.position(climber);
        if (std::hypot(p.x - groundTarget.x, p.z - groundTarget.z) < 0.8f && std::fabs(p.y) < 0.35f) {
            arrivedBottom = t;
            break;
        }
    }
    CHECK(arrivedBottom > 0);
}

TEST_CASE("Climbing: agent vaults waist-high concrete barrier smoothly without getting stuck") {
    std::vector<Block> blocks;
    blocks.push_back(makeBox({0.0f, -0.5f, 0.0f}, {30.0f, 1.0f, 30.0f}));       // floor
    blocks.push_back(makeBox({0.0f, 0.5f, 0.0f}, {16.0f, 1.0f, 0.6f}));         // 1 m high, 16 m wide concrete barrier
    Navigation nav;
    REQUIRE(nav.build(blocks));
    CHECK(nav.climbLinkCount() >= 1);

    const int agent = nav.addAgent({0.0f, 0.0f, -4.0f}, 5.0f, false, true);
    REQUIRE(agent >= 0);
    REQUIRE(nav.setTarget(agent, {0.0f, 0.0f, 4.0f}));
    float maxY = 0.0f;
    int climbTicks = 0;
    for (int t = 0; t < 60 * 6; ++t) {
        nav.step(1.0f / 60.0f);
        const Vec3 p = nav.position(agent);
        maxY = std::max(maxY, p.y);
        if (nav.isClimbing(agent)) ++climbTicks;
    }
    CHECK(nav.position(agent).z > 3.2f);
    CHECK(std::fabs(nav.position(agent).x) < 2.0f); // climbed straight over instead of walking 8 m around
    CHECK(maxY > 0.85f);
    CHECK(climbTicks >= 20);
}
