// Tests for crowding behavior of many enemies at bottlenecks (Ammar, 24.11.2026):
// Inside the office building they should use both staircases, and many enemies
// in one spot must not deadlock each other.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/navigation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

struct BoxArea {
    float x0, x1, z0, z1, y0, y1;
    bool contains(Vec3 p) const { return p.x >= x0 && p.x <= x1 && p.z >= z0 && p.z <= z1 && p.y >= y0 && p.y <= y1; }
};

// The four staircases in the office building (core/map_industrial.cpp, office()).
const BoxArea GF_EAST{-32.15f, -30.15f, -16.7f, -12.5f, 0.6f, 3.2f};
const BoxArea GF_WEST{-53.85f, -51.85f, -22.6f, -18.4f, 0.6f, 3.2f};
const BoxArea UF_WEST{-53.85f, -51.85f, -16.7f, -12.5f, 4.1f, 6.7f};
const BoxArea UF_EAST{-32.15f, -30.15f, -22.6f, -18.4f, 4.1f, 6.7f};

struct Result {
    int enemies = 0;
    int gfEast = 0, gfWest = 0, ufEast = 0, ufWest = 0;
    int arrived = 0;          // arrived at the player's height
    float lastArrival = 0.0f; // seconds until the last one reached the top (arrived only)
    float meanArrival = 0.0f;
    float jamSeconds = 0.0f;  // sum: how long an enemy wanted to move but made no progress
    float longestJam = 0.0f;  // the enemy that was stuck the longest
    int stuckCount = 0;       // enemies that were stuck for more than 10 s total
};

// Player stands invulnerable at `playerPos`; `count` enemies stand at spawn points and learn
// where the player is from a gunshot. Measures which stairs they take, how long they take,
// and how long they are jammed (jam: enemy has a move target but moves slower than 0.3 m/s).
Result runScene(Vec3 playerPos, const std::vector<Vec3>& spawnPositions, int count, float duration, bool printLog) {
    Game game(buildIndustrialMap(), loadTestValues(), 11);
    game.stopWaves();
    game.setInvulnerable(true);
    game.teleportPlayer(playerPos, 0.0f);
    runTicks(game, 0, 30);
    std::vector<int> enemies;
    for (int i = 0; i < count; ++i) {
        const Vec3 base = spawnPositions[static_cast<std::size_t>(i) % spawnPositions.size()];
        const int row = i / static_cast<int>(spawnPositions.size());
        const Vec3 pos = base + Vec3{1.5f * static_cast<float>(row % 4), 0.0f, 1.5f * static_cast<float>(row / 4)};
        const EnemyType kind = i % 6 == 5 ? EnemyType::Armored : (i % 2 == 0 ? EnemyType::Rusher : EnemyType::Soldier);
        const int g = game.spawnEnemy(kind, pos, 0.0f);
        REQUIRE(g >= 0);
        enemies.push_back(g);
    }
    runTicks(game, 0, 2);
    game.step({BTN_FIRE, 0.0f, -0.6f}); // a shot in the air reveals the player
    Result e;
    e.enemies = count;
    struct Track {
        bool gfEast = false, gfWest = false, ufEast = false, ufWest = false;
        float arrival = -1.0f;
        float jam = 0.0f;
        Vec3 prev;
    };
    std::vector<Track> track(enemies.size());
    for (std::size_t i = 0; i < enemies.size(); ++i) track[i].prev = game.state().soldiers[static_cast<std::size_t>(enemies[i])].figure.pos;
    const int ticks = seconds(duration);
    for (int t = 0; t < ticks; ++t) {
        game.step({});
        const float height = game.state().player.pos.y;
        for (std::size_t i = 0; i < enemies.size(); ++i) {
            const Vec3 p = game.state().soldiers[static_cast<std::size_t>(enemies[i])].figure.pos;
            Track& l = track[i];
            l.gfEast = l.gfEast || GF_EAST.contains(p);
            l.gfWest = l.gfWest || GF_WEST.contains(p);
            l.ufEast = l.ufEast || UF_EAST.contains(p);
            l.ufWest = l.ufWest || UF_WEST.contains(p);
            if (l.arrival < 0.0f && std::fabs(p.y - height) < 0.4f) l.arrival = static_cast<float>(t) / 60.0f;
            const bool slow = std::hypot(p.x - l.prev.x, p.z - l.prev.z) * 60.0f < 0.3f;
            // Around the (here invulnerable) player, enemies stand close: that's combat, not a jam.
            const bool nearPlayer = length(p - game.state().player.pos) < 9.0f;
            if (slow && !nearPlayer && game.enemyMoving(enemies[i])) l.jam += 1.0f / 60.0f;
            l.prev = p;
        }
        if (printLog && t % 600 == 599) {
            int top = 0;
            for (const Track& l : track) top += l.arrival >= 0.0f ? 1 : 0;
            std::printf("    after %3d s: %d of %d at top\n", (t + 1) / 60, top, count);
        }
    }
    float sum = 0.0f;
    for (std::size_t i = 0; i < enemies.size(); ++i) {
        const Track& l = track[i];
        e.gfEast += l.gfEast;
        e.gfWest += l.gfWest;
        e.ufEast += l.ufEast;
        e.ufWest += l.ufWest;
        e.jamSeconds += l.jam;
        e.longestJam = std::max(e.longestJam, l.jam);
        e.stuckCount += l.jam > 10.0f ? 1 : 0;
        if (l.arrival >= 0.0f) {
            ++e.arrived;
            sum += l.arrival;
            e.lastArrival = std::max(e.lastArrival, l.arrival);
        }
        if (printLog) {
            const SoldierState& g = game.state().soldiers[static_cast<std::size_t>(enemies[i])];
            std::printf("    Enemy %2d (%s): GF %s, UF %s, top after %5.1f s, jam %5.1f s, pos %6.1f %4.1f %6.1f%s%s\n",
                        static_cast<int>(i),
                        g.type == EnemyType::Rusher ? "Rusher    " : (g.type == EnemyType::Soldier ? "Soldier   " : "Armored   "),
                        l.gfEast ? (l.gfWest ? "both" : "East ") : (l.gfWest ? "West " : "-    "),
                        l.ufEast ? (l.ufWest ? "both" : "East ") : (l.ufWest ? "West " : "-    "), l.arrival, l.jam,
                        g.figure.pos.x, g.figure.pos.y, g.figure.pos.z, game.enemyInCombat(enemies[i]) ? "" : "  NOT in combat",
                        game.enemyMoving(enemies[i]) ? "  moving" : "");
        }
    }
    e.meanArrival = e.arrived > 0 ? sum / static_cast<float>(e.arrived) : 0.0f;
    if (printLog) {
        std::printf("  => GF East %d / West %d, UF East %d / West %d, at top %d of %d (mean %.1f s, last %.1f s), "
                    "total jam %.1f s, longest %.1f s, stuck %d\n",
                    e.gfEast, e.gfWest, e.ufEast, e.ufWest, e.arrived, e.enemies, e.meanArrival, e.lastArrival,
                    e.jamSeconds, e.longestJam, e.stuckCount);
    }
    return e;
}

const std::vector<Vec3> YARD_EAST{{-18.0f, 0.0f, -22.0f}, {-18.0f, 0.0f, -14.0f}};
const std::vector<Vec3> YARD_NORTH{{-44.0f, 0.0f, -2.0f}, {-36.0f, 0.0f, -2.0f}};
const std::vector<Vec3> YARD_SOUTH{{-48.0f, 0.0f, -32.0f}, {-40.0f, 0.0f, -32.0f}};

} // namespace

// Ammar, 24.11.2026: "Enemies don't use both stairs in the office building, only one. When many
// are in one spot, they clump and make no progress." Before the fix, almost all enemies took the
// same staircase and several got stuck for > 10 s.
TEST_CASE("Crowding: in the office building enemies use both staircases and nobody gets stuck") {
    SUBCASE("Player on 1st floor (east side), 16 enemies approaching from south") {
        const Result e = runScene({-36.0f, 3.5f, -20.0f}, YARD_SOUTH, 16, 45.0f, false);
        MESSAGE("GF East " << e.gfEast << " / West " << e.gfWest << ", at top " << e.arrived << " of 16, longest jam "
                           << e.longestJam << " s");
        CHECK(e.gfEast >= 4);
        CHECK(e.gfWest >= 4);
        CHECK(e.arrived >= 12);
        CHECK(e.stuckCount == 0);
    }
    SUBCASE("Player on the roof (west side), 16 enemies approaching from north") {
        const Result e = runScene({-45.0f, 7.0f, -14.0f}, YARD_NORTH, 16, 60.0f, false);
        MESSAGE("GF East " << e.gfEast << " / West " << e.gfWest << ", to roof East " << e.ufEast << " / West " << e.ufWest
                           << ", at top " << e.arrived << " of 16, longest jam " << e.longestJam << " s");
        CHECK(e.gfEast >= 4);
        CHECK(e.gfWest >= 4);
        CHECK(e.ufEast >= 4);
        CHECK(e.ufWest >= 4);
        CHECK(e.arrived >= 12);
        CHECK(e.stuckCount == 0);
    }
}

TEST_CASE("Crowding: agents are distributed evenly across both stair sides") {
    const Map map = buildIndustrialMap();
    REQUIRE(map.climbLinks.size() == 4); // the four staircases in the office building
    Navigation nav;
    REQUIRE(nav.build(map.blocks, {}, nullptr, map.climbLinks));
    nav.removeIslands(map.playerSpawn);
    // Even with marked stairs, roof and 1st floor remain reachable.
    CHECK_FALSE(nav.findPath(map.playerSpawn, industrial::ON_ROOF).empty());
    std::vector<int> agents;
    int side[3] = {0, 0, 0};
    for (int i = 0; i < 10; ++i) {
        agents.push_back(nav.addAgent({-10.0f + static_cast<float>(i), 0.0f, 6.0f}, 3.0f));
        REQUIRE(agents.back() >= 0);
        ++side[nav.avoidSide(agents.back())];
    }
    CHECK(side[1] == 5);
    CHECK(side[2] == 5);
    // If three from one side are removed, the next three balance it out again.
    int removed = 0;
    for (int l : agents) {
        if (removed < 3 && nav.avoidSide(l) == 1) {
            nav.removeAgent(l);
            ++removed;
        }
    }
    for (int i = 0; i < 3; ++i) {
        CHECK(nav.avoidSide(nav.addAgent({static_cast<float>(i), 0.0f, 8.0f}, 3.0f)) == 1);
    }
}

TEST_CASE("Crowding: tight spots (stairs, doorway) are detected, open areas and single walls are not") {
    const Map map = buildIndustrialMap();
    Navigation nav;
    REQUIRE(nav.build(map.blocks, {}, nullptr, map.climbLinks));
    nav.removeIslands(map.playerSpawn);
    auto tightAt = [&nav](Vec3 pos) {
        const int l = nav.addAgent(pos, 3.0f);
        REQUIRE(l >= 0);
        // The agent is actually standing where it was placed.
        const Vec3 there = nav.position(l);
        REQUIRE(std::hypot(there.x - pos.x, there.z - pos.z) < 0.5f);
        REQUIRE(std::fabs(there.y - pos.y) < 0.5f);
        const bool tight = nav.isTight(l);
        nav.removeAgent(l);
        return tight;
    };
    CHECK(tightAt({-31.15f, 1.75f, -14.6f}));     // middle of east ground-floor stairs
    CHECK(tightAt({-52.85f, 5.25f, -14.6f}));     // middle of west roof stairs
    CHECK(tightAt({-39.3f, 0.0f, -8.0f}));        // in the north doorway of the office building
    CHECK_FALSE(tightAt({0.0f, 0.0f, 4.0f}));     // middle of the yard
    CHECK_FALSE(tightAt({-45.0f, 0.0f, -7.0f}));  // outdoors right next to north office wall
    CHECK_FALSE(tightAt({-42.0f, 7.0f, -12.0f})); // on the open roof
}

TEST_CASE("Crowding: two slow agents heading through the same doorway from both sides both get through") {
    // Before the fix, agents pushed each other at up to 2 m/s. Two Armored (1.8 m/s) stood
    // 1.5 m apart forever: walking and pushing cancelled out.
    std::vector<Block> blocks = buildEmptyMap().blocks;
    blocks.push_back(wall({-10.35f, 1.5f, 20.0f}, {19.3f, 3.0f, 0.2f})); // wall at z = 20 with a 1.4 m wide doorway
    blocks.push_back(wall({10.35f, 1.5f, 20.0f}, {19.3f, 3.0f, 0.2f}));
    Navigation nav;
    REQUIRE(nav.build(blocks));
    const int a = nav.addAgent({-0.9f, 0.0f, 19.0f}, 1.8f);
    const int b = nav.addAgent({0.9f, 0.0f, 19.0f}, 1.8f);
    REQUIRE(a >= 0);
    REQUIRE(b >= 0);
    REQUIRE(nav.setTarget(a, {-2.0f, 0.0f, 26.0f}));
    REQUIRE(nav.setTarget(b, {2.0f, 0.0f, 26.0f}));
    for (int t = 0; t < 60 * 20; ++t) nav.step(1.0f / 60.0f);
    CHECK(nav.position(a).z > 24.0f);
    CHECK(nav.position(b).z > 24.0f);
}

TEST_CASE("Crowding: multiple agents with the same target count as arrived when they cannot get closer") {
    // Before the fix they stood in a ring around the point, none "arrived", and enemy AI waited forever.
    Navigation nav;
    REQUIRE(nav.build(buildEmptyMap().blocks));
    std::vector<int> agents;
    for (int i = 0; i < 8; ++i) {
        const float angle = 2.0f * PI * static_cast<float>(i) / 8.0f;
        agents.push_back(nav.addAgent({8.0f * std::cos(angle), 0.0f, -15.0f + 8.0f * std::sin(angle)}, 3.0f));
        REQUIRE(agents.back() >= 0);
        REQUIRE(nav.setTarget(agents.back(), {0.0f, 0.0f, -15.0f}));
    }
    // Enemy AI polls every 1-2 seconds: each must report "arrived" at least once in that time.
    std::vector<bool> arrived(agents.size(), false);
    for (int t = 0; t < 60 * 12; ++t) {
        nav.step(1.0f / 60.0f);
        for (std::size_t k = 0; k < agents.size(); ++k) {
            if (t >= 60 * 6 && !nav.isMoving(agents[k])) arrived[k] = true;
        }
    }
    for (std::size_t k = 0; k < agents.size(); ++k) {
        CAPTURE(k);
        const Vec3 o = nav.position(agents[k]);
        CHECK(std::hypot(o.x, o.z + 15.0f) < 3.0f); // all standing close to target
        CHECK(arrived[k]);
    }
}

TEST_CASE("Crowding: a soldier in a narrow corridor keeps shooting; alone he stops, with someone behind he advances") {
    // 1.7 m wide corridor (0.9 m navmesh): a tight spot. Player stands in front at origin.
    for (const bool withFollower : {false, true}) {
        CAPTURE(withFollower);
        Map map = buildEmptyMap();
        map.waves = true;
        map.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
        map.blocks.push_back(wall({-1.0f, 1.5f, 9.0f}, {0.3f, 3.0f, 12.0f}));
        map.blocks.push_back(wall({1.0f, 1.5f, 9.0f}, {0.3f, 3.0f, 12.0f}));
        Game game(map, loadTestValues(), 7);
        game.stopWaves();
        game.setInvulnerable(true);
        const int soldier = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 7.5f}, PI);
        REQUIRE(soldier >= 0);
        if (withFollower) REQUIRE(game.spawnEnemy(EnemyType::Rusher, {0.0f, 0.0f, 10.5f}, PI) >= 0);
        int shots = 0;
        float closest = 100.0f;
        for (int t = 0; t < seconds(10.0f); ++t) {
            game.step({});
            shots += countEvents(game, EventKind::EnemyShot);
            closest = std::min(closest, game.state().soldiers[static_cast<std::size_t>(soldier)].figure.pos.z);
        }
        MESSAGE("Soldier shots: " << shots << ", closest distance: " << closest << " m");
        CHECK(shots >= 6);
        if (withFollower) CHECK(closest < 4.0f); // makes room for the rusher behind him
        else CHECK(closest > 4.5f);              // nobody wants past: he stays put and shoots
    }
}

// Detailed measurement for debugging and verification (nine cases, 90 to 120 s game time each).
// Runs only on request:
//   milly_tests.exe -tc="Crowding: measurement*" --no-skip            (all cases)
//   milly_tests.exe -tc="Crowding: measurement*" --no-skip -sc="3:*"  (only case 3)
TEST_CASE("Crowding: measurement in the office building (output only)" * doctest::skip()) {
    const Vec3 roofWest{-45.0f, 7.0f, -14.0f};
    const Vec3 roofCenter{-42.0f, 7.0f, -15.0f};
    const Vec3 floor1West{-47.0f, 3.5f, -13.0f};
    const Vec3 floor1East{-36.0f, 3.5f, -20.0f};
    const Map map = buildIndustrialMap();
    struct Case {
        const char* name;
        Vec3 player;
        const std::vector<Vec3>* start;
        int count;
        float duration;
    };
    const Case cases[] = {
        {"0: Roof West, 24 enemies from East", roofWest, &YARD_EAST, 24, 90.0f},
        {"1: Roof West, 24 enemies from North", roofWest, &YARD_NORTH, 24, 90.0f},
        {"2: Roof West, 24 enemies from South", roofWest, &YARD_SOUTH, 24, 90.0f},
        {"3: 1st Floor West, 24 from East", floor1West, &YARD_EAST, 24, 90.0f},
        {"4: 1st Floor West, 24 from North", floor1West, &YARD_NORTH, 24, 90.0f},
        {"5: 1st Floor East, 24 from South", floor1East, &YARD_SOUTH, 24, 90.0f},
        {"6: Roof Center, 24 from the four gates", roofCenter, &map.entrances, 24, 120.0f},
        {"7: Roof Center, 12 from the four gates", roofCenter, &map.entrances, 12, 120.0f},
        {"8: 1st Floor East, 24 from the four gates", floor1East, &map.entrances, 24, 120.0f},
    };
    for (const Case& f : cases) {
        SUBCASE(f.name) {
            std::printf("%s\n", f.name);
            runScene(f.player, *f.start, f.count, f.duration, true);
        }
    }
}
