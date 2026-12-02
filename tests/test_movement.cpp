#include <doctest/doctest.h>

#include "helpers.h"

#include <algorithm>

using namespace milly;
using namespace test_helpers;

// All tests use the real values from the config directory. They check
// relationships (e.g. "sprint is as fast as sprintSpeed") rather than hardcoded
// numbers so they remain valid after tuning values.

TEST_CASE("Movement: player stands still on the ground") {
    Game game(buildEmptyMap(), valuesWithSoldiers(0), 1);
    runTicks(game, 0, 120);
    const PlayerState& s = game.state().player;
    CHECK(s.onGround);
    CHECK(s.pos.y == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));
    CHECK(std::fabs(s.pos.x) < 0.01f);
    CHECK(std::fabs(s.pos.z) < 0.01f);
    CHECK(s.eyeHeight == doctest::Approx(game.values().player.standEyeHeight));
}

TEST_CASE("Movement: walking, sprinting, and crouching reach speeds from config") {
    const auto values = valuesWithSoldiers(0);
    const PlayerValues& w = values->player;
    const float weaponFactor = values->assaultRifle.moveSpeedFactor;

    Game walk(buildEmptyMap(), values, 1);
    runTicks(walk, BTN_FORWARD, 120);
    CHECK(flatSpeed(walk) == doctest::Approx(w.walkSpeed * weaponFactor).epsilon(0.02));
    CHECK(walk.state().player.pos.z > 0.85f * 2.0f * w.walkSpeed * weaponFactor); // 2 seconds forward
    CHECK(walk.state().player.pos.z <= 2.0f * w.walkSpeed * weaponFactor + 0.01f);
    CHECK(std::fabs(walk.state().player.pos.x) < 0.02f);

    Game sprint(buildEmptyMap(), values, 1);
    runTicks(sprint, BTN_FORWARD | BTN_SPRINT, 120);
    CHECK(flatSpeed(sprint) == doctest::Approx(w.sprintSpeed * weaponFactor).epsilon(0.02));

    Game crouch(buildEmptyMap(), values, 1);
    runTicks(crouch, BTN_FORWARD | BTN_CROUCH, 120);
    CHECK(flatSpeed(crouch) == doctest::Approx(w.crouchSpeed * weaponFactor).epsilon(0.02));
    CHECK(crouch.state().player.eyeHeight == doctest::Approx(w.crouchEyeHeight));
    CHECK(crouch.state().player.crouchRatio == doctest::Approx(1.0f));
}

TEST_CASE("Movement: walk direction follows look, diagonal is not faster") {
    const auto values = valuesWithSoldiers(0);
    const float speed = values->player.walkSpeed * values->assaultRifle.moveSpeedFactor;

    Game left(buildEmptyMap(), values, 1);
    runTicks(left, BTN_FORWARD, 120, PI / 2.0f); // turned 90 degrees left: forward = +X
    CHECK(left.state().player.pos.x > 0.8f * 2.0f * speed);
    CHECK(std::fabs(left.state().player.pos.z) < 0.05f);

    Game right(buildEmptyMap(), values, 1);
    runTicks(right, BTN_RIGHT, 120); // looking toward +Z: right = -X
    CHECK(right.state().player.pos.x < -0.8f * 2.0f * speed);

    Game diag(buildEmptyMap(), values, 1);
    runTicks(diag, BTN_FORWARD | BTN_RIGHT, 120);
    CHECK(flatSpeed(diag) == doctest::Approx(speed).epsilon(0.02));

    // Sprinting only works forward.
    Game back(buildEmptyMap(), values, 1);
    runTicks(back, BTN_BACK | BTN_SPRINT, 120);
    CHECK(flatSpeed(back) == doctest::Approx(speed).epsilon(0.02));
}

TEST_CASE("Movement: releasing keys decelerates to a stop") {
    Game game(buildEmptyMap(), valuesWithSoldiers(0), 1);
    runTicks(game, BTN_FORWARD | BTN_SPRINT, 90);
    runTicks(game, 0, 60);
    CHECK(flatSpeed(game) < 0.01f);
}

TEST_CASE("Movement: jump reaches height from config, no double jump") {
    const auto values = valuesWithSoldiers(0);
    const float target = values->player.jumpHeight;

    auto jump = [&](bool pressAgainInAir) {
        Game game(buildEmptyMap(), values, 1);
        runTicks(game, 0, 10);
        game.step({BTN_JUMP, 0.0f, 0.0f});
        CHECK(countEvents(game, EventKind::Jump) == 1);
        float highest = 0.0f;
        int landings = 0;
        for (int t = 0; t < 120; ++t) {
            std::uint32_t buttons = 0;
            if (pressAgainInAir && t >= 8 && t < 12) buttons = BTN_JUMP; // press again mid-air
            game.step({buttons, 0.0f, 0.0f});
            highest = std::max(highest, game.state().player.pos.y);
            landings += countEvents(game, EventKind::Land);
        }
        CHECK(landings == 1);
        CHECK(game.state().player.onGround);
        CHECK(game.state().player.pos.y == doctest::Approx(0.0f).scale(1.0).epsilon(0.02));
        return highest;
    };

    const float single = jump(false);
    CHECK(single > 0.88f * target);
    CHECK(single < 1.03f * target);
    CHECK(jump(true) == doctest::Approx(single)); // second press mid-air has no effect
}

TEST_CASE("Movement: slide starts from sprint, boosts smoothly, glides, and ends") {
    const auto values = valuesWithSoldiers(0);
    const PlayerValues& w = values->player;
    Game game(buildEmptyMap(), values, 1);

    runTicks(game, BTN_FORWARD | BTN_SPRINT, 60);
    const float sprintSpd = flatSpeed(game);
    REQUIRE(sprintSpd >= w.slideMinSpeed); // otherwise config values are inconsistent
    const float zStart = game.state().player.pos.z;

    game.step({BTN_FORWARD | BTN_SPRINT | BTN_CROUCH, 0.0f, 0.0f});
    CHECK(game.state().player.sliding);
    CHECK(countEvents(game, EventKind::SlideStart) == 1);
    CHECK(flatSpeed(game) > sprintSpd); // immediate boost feel on tick 1

    const int boostTicks = std::max(1, static_cast<int>(std::ceil(w.slideBoostDuration * 60.0f - 1.0e-4f)));
    int ticks = 1;
    float peakSpeed = flatSpeed(game);
    float peakViewSlide = game.state().view.slideRatio;
    float prev = flatSpeed(game);
    float maxDecelStep = 0.0f;
    while (game.state().player.sliding && ticks < 600) {
        game.step({BTN_FORWARD | BTN_CROUCH, 0.0f, 0.0f});
        const float cur = flatSpeed(game);
        peakSpeed = std::max(peakSpeed, cur);
        peakViewSlide = std::max(peakViewSlide, game.state().view.slideRatio);
        if (game.state().player.sliding) {
            if (ticks >= boostTicks) {
                CHECK(cur <= prev + 0.001f); // monotonic smooth deceleration after ease-in boost
                maxDecelStep = std::max(maxDecelStep, prev - cur);
            }
            prev = cur;
        }
        CHECK(countEvents(game, EventKind::SlideStart) == 0);
        ++ticks;
    }
    CHECK(peakSpeed >= 0.98f * w.slideStartSpeed);
    CHECK(peakSpeed > sprintSpd * 1.40f); // noticeable speed/momentum boost over sprint
    CHECK(peakViewSlide > 0.85f);         // smooth visual slide camera blend active
    CHECK(maxDecelStep <= (w.slideFriction / 60.0f) + 0.01f); // never harsher than configured friction
    CHECK(ticks >= seconds(0.65f));
    CHECK(ticks <= seconds(1.50f));
    const float slidDist = game.state().player.pos.z - zStart;
    CHECK(slidDist > 6.0f); // meaningful high-momentum glide distance

    // Afterward, player is crouched (key still held), visual slide blend eases smoothly back to 0,
    // and cooldown prevents immediate slide chaining.
    runTicks(game, BTN_FORWARD | BTN_CROUCH, 40);
    CHECK_FALSE(game.state().player.sliding);
    CHECK(game.state().player.crouchRatio == doctest::Approx(1.0f));
    CHECK(game.state().view.slideRatio < 0.05f);
}

TEST_CASE("Movement: slide cooldown prevents instant chaining and slide carving is deterministic") {
    const auto values = valuesWithSoldiers(0);
    const PlayerValues& w = values->player;

    auto runSequence = [&]() {
        Game g(buildEmptyMap(), values, 42);
        runTicks(g, BTN_FORWARD | BTN_SPRINT, 60);
        // Slide with gentle right carve, then release crouch mid-slide.
        runTicks(g, BTN_FORWARD | BTN_SPRINT | BTN_CROUCH | BTN_RIGHT, 20);
        REQUIRE(g.state().player.sliding);
        runTicks(g, BTN_FORWARD | BTN_SPRINT, 4);
        CHECK_FALSE(g.state().player.sliding);
        // Attempt to re-slide immediately during cooldown: must be blocked.
        g.step({BTN_FORWARD | BTN_SPRINT | BTN_CROUCH, 0.0f, 0.0f});
        CHECK_FALSE(g.state().player.sliding);
        // Wait out cooldown while sprinting, then re-slide cleanly.
        runTicks(g, BTN_FORWARD | BTN_SPRINT, seconds(w.slideCooldown) + 6);
        g.step({BTN_FORWARD | BTN_SPRINT | BTN_CROUCH, 0.0f, 0.0f});
        CHECK(g.state().player.sliding);
        runTicks(g, BTN_FORWARD | BTN_CROUCH, 15);
        return g.checksum();
    };

    const std::uint64_t a = runSequence();
    const std::uint64_t b = runSequence();
    CHECK(a == b);
}

TEST_CASE("Movement: normal walking only crouches, does not slide") {
    Game game(buildEmptyMap(), valuesWithSoldiers(0), 1);
    runTicks(game, BTN_FORWARD, 60);
    runTicks(game, BTN_FORWARD | BTN_CROUCH, 30);
    CHECK_FALSE(game.state().player.sliding);
    CHECK(game.state().player.crouchRatio == doctest::Approx(1.0f));
}

TEST_CASE("Movement: jump cancels slide and preserves momentum") {
    const auto values = valuesWithSoldiers(0);
    Game game(buildEmptyMap(), values, 1);
    runTicks(game, BTN_FORWARD | BTN_SPRINT, 60);
    runTicks(game, BTN_FORWARD | BTN_SPRINT | BTN_CROUCH, 6);
    REQUIRE(game.state().player.sliding);
    game.step({BTN_FORWARD | BTN_CROUCH | BTN_JUMP, 0.0f, 0.0f});
    CHECK_FALSE(game.state().player.sliding);
    CHECK_FALSE(game.state().player.onGround);
    CHECK(flatSpeed(game) > values->player.walkSpeed); // faster than normal walking
}

TEST_CASE("Movement: walls block movement") {
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, 2.0f, 5.0f}, {10.0f, 4.0f, 1.0f})); // front face at z = 4.5
    const auto values = valuesWithSoldiers(0);
    Game game(map, values, 1);
    runTicks(game, BTN_FORWARD | BTN_SPRINT, 240);
    const float z = game.state().player.pos.z;
    CHECK(z < 4.5f - values->player.radius + 0.03f);
    CHECK(z > 4.5f - values->player.radius - 0.15f);
    CHECK(flatSpeed(game) < 0.3f);
}

TEST_CASE("Movement: mantling over ledges up to max height") {
    const auto values = valuesWithSoldiers(0);
    const PlayerValues& w = values->player;

    // Walks toward a wall of the given height with jump key held.
    struct Result {
        bool mantled = false;
        bool stoodOnTop = false;
        int mantleEvents = 0;
    };
    auto tryMantle = [&](float height) {
        Map map = buildEmptyMap();
        map.blocks.push_back(wall({0.0f, height / 2.0f, 6.0f}, {8.0f, height, 7.0f})); // front face z = 2.5
        Game game(map, values, 1);
        Result r;
        for (int t = 0; t < 110; ++t) {
            game.step({BTN_FORWARD | BTN_JUMP, 0.0f, 0.0f});
            const PlayerState& s = game.state().player;
            r.mantled = r.mantled || s.mantling;
            r.mantleEvents += countEvents(game, EventKind::Mantle);
            if (s.onGround && std::fabs(s.pos.y - height) < 0.05f && s.pos.z > 2.5f) r.stoodOnTop = true;
        }
        return r;
    };

    const float low = 0.5f * (w.mantleMinHeight + w.mantleMaxHeight);
    const Result mid = tryMantle(low);
    CHECK(mid.mantled);
    CHECK(mid.stoodOnTop);
    CHECK(mid.mantleEvents == 1);

    const Result nearMax = tryMantle(w.mantleMaxHeight - 0.05f);
    CHECK(nearMax.mantled);
    CHECK(nearMax.stoodOnTop);

    const Result tooHigh = tryMantle(w.mantleMaxHeight + w.jumpHeight + 0.5f);
    CHECK_FALSE(tooHigh.mantled);
    CHECK_FALSE(tooHigh.stoodOnTop);
}

TEST_CASE("Movement: without jump key held, player does not mantle") {
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, 0.75f, 6.0f}, {8.0f, 1.5f, 7.0f}));
    Game game(map, valuesWithSoldiers(0), 1);
    for (int t = 0; t < 120; ++t) {
        game.step({BTN_FORWARD, 0.0f, 0.0f});
        CHECK_FALSE(game.state().player.mantling);
    }
    CHECK(game.state().player.pos.y < 0.05f);
}

TEST_CASE("Movement: low passage only while crouched, cannot stand up underneath") {
    const auto values = valuesWithSoldiers(0);
    const PlayerValues& w = values->player;
    const float clearance = 0.5f * (w.crouchHeight + w.standHeight); // between crouched and standing
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, clearance + 0.5f, 6.0f}, {8.0f, 1.0f, 4.0f})); // z 4..8

    Game standing(map, values, 1);
    runTicks(standing, BTN_FORWARD, 240);
    CHECK(standing.state().player.pos.z < 4.0f); // cannot get through

    Game crouched(map, values, 1);
    // Crouch and walk under the beam.
    int ticks = 0;
    while (crouched.state().player.pos.z < 6.0f && ticks++ < 600) crouched.step({BTN_FORWARD | BTN_CROUCH, 0.0f, 0.0f});
    REQUIRE(crouched.state().player.pos.z >= 6.0f);
    // Release all keys under the beam: cannot stand up.
    runTicks(crouched, 0, 45);
    CHECK(crouched.state().player.crouchRatio == doctest::Approx(1.0f));
    CHECK(crouched.state().player.eyeHeight == doctest::Approx(w.crouchEyeHeight));
    // Keep crouching out the other side, then player stands up automatically.
    ticks = 0;
    while (crouched.state().player.pos.z < 9.0f && ticks++ < 600) crouched.step({BTN_FORWARD | BTN_CROUCH, 0.0f, 0.0f});
    runTicks(crouched, 0, 45);
    CHECK(crouched.state().player.pos.z >= 9.0f);
    CHECK(crouched.state().player.crouchRatio == doctest::Approx(0.0f));
    CHECK(crouched.state().player.eyeHeight == doctest::Approx(w.standEyeHeight));
}

TEST_CASE("Movement: stairs and ramps on the test map lead onto the platform") {
    const auto values = valuesWithSoldiers(0);

    Game ramp(buildTestMap(), values, 1);
    ramp.teleportPlayer({11.0f, 0.0f, 0.0f}, 0.0f); // in front of the ramp, facing +Z
    runTicks(ramp, BTN_FORWARD, 200);
    CHECK(ramp.state().player.pos.y == doctest::Approx(2.5f).epsilon(0.02));
    CHECK(ramp.state().player.pos.z > 10.0f);
    CHECK(ramp.state().player.onGround);

    Game stairs(buildTestMap(), values, 1);
    stairs.teleportPlayer({3.5f, 0.0f, 16.5f}, PI / 2.0f); // in front of the stairs, facing +X
    runTicks(stairs, BTN_FORWARD, 200, PI / 2.0f);
    CHECK(stairs.state().player.pos.y == doctest::Approx(2.5f).epsilon(0.02));
    CHECK(stairs.state().player.pos.x > 9.0f);
    CHECK(stairs.state().player.onGround);
}

TEST_CASE("TestMap: standing still at spawn does not get shot") {
    // One minute without any input, with all soldiers and real config values.
    Game game(buildTestMap(), loadTestValues(), 1);
    int hits = 0;
    for (int t = 0; t < 3600; ++t) {
        game.step({0u, 0.0f, 0.0f});
        hits += countEvents(game, EventKind::PlayerDamage);
    }
    CHECK(hits == 0);
    CHECK_FALSE(game.state().player.dead);
    CHECK(game.state().player.health == doctest::Approx(game.values().player.maxHealth));
}

TEST_CASE("TestMap: green walls can be mantled, red wall cannot") {
    const auto values = valuesWithSoldiers(0);
    // Walls of the mantle course at x = 13, plus the cover at spawn.
    struct WallSpec {
        float x, z, height;
        bool mantleable;
    };
    const WallSpec walls[] = {{13.0f, -20.0f, 1.0f, true}, {13.0f, -15.5f, 1.5f, true}, {13.0f, -11.0f, 2.1f, true},
                              {0.0f, -22.0f, 2.0f, true},  {13.0f, -6.5f, 3.2f, false}};
    for (const WallSpec& w : walls) {
        CAPTURE(w.z);
        CAPTURE(w.height);
        REQUIRE(w.height <= values->player.mantleMaxHeight + (w.mantleable ? 0.0f : 10.0f));
        Game game(buildTestMap(), values, 1);
        game.teleportPlayer({w.x, 0.0f, w.z - 2.2f}, 0.0f); // 2 m in front, facing +Z
        bool mantled = false;
        for (int t = 0; t < 150; ++t) {
            game.step({BTN_FORWARD | BTN_JUMP, 0.0f, 0.0f});
            mantled = mantled || game.state().player.mantling;
        }
        const float z = game.state().player.pos.z;
        if (w.mantleable) {
            CHECK(mantled);
            CHECK(z > w.z + 0.5f); // arrived on the other side
        } else {
            CHECK_FALSE(mantled);
            CHECK(z < w.z - 0.25f); // still in front of it
        }
    }
}

TEST_CASE("TestMap: low passage only works crouched or sliding") {
    const auto values = valuesWithSoldiers(0);
    const float centerX = -12.0f, passageZ = -2.0f;

    Game standing(buildTestMap(), values, 1);
    standing.teleportPlayer({centerX, 0.0f, passageZ - 4.0f}, 0.0f);
    runTicks(standing, BTN_FORWARD, 240);
    CHECK(standing.state().player.pos.z < passageZ - 1.0f); // gets stuck in front

    Game crouched(buildTestMap(), values, 1);
    crouched.teleportPlayer({centerX, 0.0f, passageZ - 4.0f}, 0.0f);
    runTicks(crouched, BTN_FORWARD | BTN_CROUCH, 300);
    CHECK(crouched.state().player.pos.z > passageZ + 1.5f); // made it through

    Game sliding(buildTestMap(), values, 1);
    sliding.teleportPlayer({centerX, 0.0f, passageZ - 9.0f}, 0.0f);
    runTicks(sliding, BTN_FORWARD | BTN_SPRINT, 45); // run-up
    bool slid = false;
    for (int t = 0; t < 120; ++t) {
        sliding.step({BTN_FORWARD | BTN_SPRINT | BTN_CROUCH, 0.0f, 0.0f});
        slid = slid || sliding.state().player.sliding;
    }
    CHECK(slid);
    CHECK(sliding.state().player.pos.z > passageZ + 1.5f);
}

TEST_CASE("TestMap: window lets you mantle into the house") {
    const auto values = valuesWithSoldiers(0);
    Game game(buildTestMap(), values, 1);
    // The window is in the wall at x = -12 (sill 1 m high, opening 1.2 m).
    const float towardMinusX = -PI / 2.0f;
    game.teleportPlayer({-9.5f, 0.0f, 15.0f}, towardMinusX);
    bool mantled = false;
    for (int t = 0; t < 180; ++t) {
        game.step({BTN_FORWARD | BTN_JUMP, towardMinusX, 0.0f});
        mantled = mantled || game.state().player.mantling;
    }
    CHECK(mantled);
    CHECK(game.state().player.pos.x < -12.5f); // inside
    CHECK(game.state().player.pos.x > -22.0f); // and not through the back wall
    CHECK(game.state().player.pos.y == doctest::Approx(0.0f).scale(1.0).epsilon(0.05));
    // Inside there is room to stand: the player stands up automatically.
    runTicks(game, 0, 30, towardMinusX);
    CHECK(game.state().player.crouchRatio == doctest::Approx(0.0f));
}

TEST_CASE("TestMap: spawn point and enemy paths are free of obstacles") {
    const Map map = buildTestMap();
    CHECK(map.patrols.size() >= 4);

    // Is a point (with some margin) inside an unrotated box?
    auto blocked = [&](Vec3 p) {
        for (const Block& b : map.blocks) {
            if (b.kind == BlockKind::Floor || b.pitch != 0.0f || b.yaw != 0.0f) continue;
            const float margin = 0.3f;
            if (std::fabs(p.x - b.center.x) < 0.5f * b.size.x + margin &&
                std::fabs(p.z - b.center.z) < 0.5f * b.size.z + margin && p.y > b.center.y - 0.5f * b.size.y &&
                p.y < b.center.y + 0.5f * b.size.y) {
                return true;
            }
        }
        return false;
    };

    CHECK_FALSE(blocked(map.playerSpawn + Vec3{0.0f, 0.9f, 0.0f}));
    for (const std::vector<Vec3>& path : map.patrols) {
        REQUIRE_FALSE(path.empty());
        for (std::size_t i = 0; i < path.size(); ++i) {
            const Vec3 from = path[i];
            const Vec3 to = path[(i + 1) % path.size()];
            const int steps = std::max(1, static_cast<int>(length(to - from) / 0.25f));
            for (int k = 0; k <= steps; ++k) {
                const Vec3 p = lerp(from, to, static_cast<float>(k) / static_cast<float>(steps));
                CAPTURE(p.x);
                CAPTURE(p.z);
                CHECK_FALSE(blocked(p + Vec3{0.0f, 0.9f, 0.0f}));
            }
        }
    }

    // On the real map the player stands calmly on the ground at spawn.
    Game game(map, valuesWithSoldiers(0), 1);
    runTicks(game, 0, 60);
    CHECK(game.state().player.onGround);
    CHECK(length(game.state().player.pos - map.playerSpawn) < 0.02f);
}

TEST_CASE("Stairs fix: all 7 industrial stairs smooth up & down (walk, sprint, diagonal, crouch) and raycast intact") {
    const auto values = valuesWithSoldiers(0);
    const Map industrial = buildIndustrialMap();

    struct StairCase {
        const char* name;
        Vec3 start;
        float yaw;
        float targetY;
    };
    const StairCase stairs[] = {
        {"Office GF East", {-31.15f, 0.0f, -11.6f}, PI, 3.5f},
        {"Office GF West", {-52.85f, 0.0f, -23.5f}, 0.0f, 3.5f},
        {"Office UF East", {-31.15f, 3.5f, -23.5f}, 0.0f, 7.0f},
        {"Office UF West", {-52.85f, 3.5f, -11.6f}, PI, 7.0f},
        {"Hall West", {-22.75f, 0.0f, -29.5f}, PI, 5.2f},
        {"Container Yard", {32.2f, 0.0f, -16.7f}, PI, 5.2f},
        {"Loading Dock", {-27.0f, 0.0f, 25.5f}, 0.0f, 1.2f},
    };

    for (const StairCase& f : stairs) {
        CAPTURE(f.name);
        // 1) Sprint up: reaches target height without airborne gaps (!onGround) and without falling back.
        {
            Game s(industrial, values, 1);
            s.stopWaves();
            s.teleportPlayer(f.start, f.yaw);
            runTicks(s, 0, 5, f.yaw);
            int airTicks = 0;
            float maxY = f.start.y;
            float maxDrop = 0.0f;
            for (int t = 0; t < 240; ++t) {
                s.step({BTN_FORWARD | BTN_SPRINT, f.yaw, 0.0f});
                const float y = s.state().player.pos.y;
                if (y > f.start.y + 0.15f && y < f.targetY - 0.05f && !s.state().player.onGround) ++airTicks;
                if (y < maxY - 0.02f) maxDrop = std::max(maxDrop, maxY - y);
                maxY = std::max(maxY, y);
                if (y >= f.targetY - 0.03f && t > 20) break;
            }
            CHECK(s.state().player.pos.y == doctest::Approx(f.targetY).epsilon(0.06));
            CHECK(airTicks == 0);
            CHECK(maxDrop < 0.08f);
            CHECK(s.state().player.onGround);

            // And sprinting straight back down -> ground contact stays stable!
            const float downYaw = f.yaw + PI;
            int airDown = 0;
            for (int t = 0; t < 240; ++t) {
                s.step({BTN_FORWARD | BTN_SPRINT, downYaw, 0.0f});
                const float y = s.state().player.pos.y;
                if (y > f.start.y + 0.15f && y < f.targetY - 0.15f && !s.state().player.onGround) ++airDown;
                if (y <= f.start.y + 0.05f && t > 20) break;
            }
            CHECK(s.state().player.pos.y == doctest::Approx(f.start.y).epsilon(0.06));
            CHECK(airDown == 0);
        }

        // 2) Walk & crouch up: also smooth up to target height.
        for (std::uint32_t mode : {static_cast<std::uint32_t>(BTN_FORWARD), static_cast<std::uint32_t>(BTN_FORWARD | BTN_CROUCH)}) {
            Game s(industrial, values, 1);
            s.stopWaves();
            s.teleportPlayer(f.start, f.yaw);
            runTicks(s, 0, 5, f.yaw);
            for (int t = 0; t < 360; ++t) {
                s.step({mode, f.yaw, 0.0f});
                if (s.state().player.pos.y >= f.targetY - 0.03f) break;
            }
            CHECK(s.state().player.pos.y == doctest::Approx(f.targetY).epsilon(0.06));
            CHECK(s.state().player.onGround);
        }
    }

    // 3) Diagonal ascent along a side wall (Office GF East, slightly angled toward wall): does not snag!
    {
        Game s(industrial, values, 1);
        s.stopWaves();
        s.teleportPlayer({-31.15f, 0.0f, -11.6f}, PI + 0.25f);
        runTicks(s, 0, 5, PI + 0.25f);
        for (int t = 0; t < 280; ++t) {
            s.step({BTN_FORWARD | BTN_SPRINT, PI + 0.25f, 0.0f});
            if (s.state().player.pos.y >= 3.45f) break;
        }
        CHECK(s.state().player.pos.y == doctest::Approx(3.5f).epsilon(0.06));
    }

    // 4) Bullets / sight rays still hit the real stair steps (STAIR_STEP) accurately!
    {
        Game s(industrial, values, 1);
        const RayHit hit = s.physics().raycast({-31.15f, 4.0f, -14.6f}, {0.0f, -1.0f, 0.0f}, 6.0f);
        CHECK(hit.hit);
        CHECK(hit.pos.y > 0.5f);
        CHECK(hit.pos.y < 3.4f);
    }
}
