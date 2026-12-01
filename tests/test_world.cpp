#include <doctest/doctest.h>

#include "core/input.h"
#include "core/tick.h"
#include "core/world.h"

#include <cmath>

using namespace milly;

namespace {

std::uint64_t replayRecording(const Recording& rec, std::size_t ticks) {
    World world(*sceneFromName(rec.scene), rec.seed);
    for (std::size_t t = 0; t < ticks; ++t) world.step(rec.forTick(t));
    return world.checksum();
}

} // namespace

TEST_CASE("World: replaying the same recording twice yields the exact same state") {
    const Recording rec = generateTestRecording(2026, 1200);
    const std::uint64_t first = replayRecording(rec, 1200);
    const std::uint64_t second = replayRecording(rec, 1200);
    CHECK(first == second);

    // Counter-check: a different recording yields a different state.
    CHECK(replayRecording(generateTestRecording(2027, 1200), 1200) != first);
    // And one tick more or less as well.
    CHECK(replayRecording(rec, 1199) != first);
}

TEST_CASE("World: recording replayed via text yields the same state") {
    const Recording rec = generateTestRecording(11, 900);
    const auto loaded = recordingFromText(toText(rec));
    REQUIRE(loaded.has_value());
    CHECK(replayRecording(*loaded, 900) == replayRecording(rec, 900));
}

TEST_CASE("Trial: look follows input, pitch is clamped") {
    World world(Scene::Probe, 1);
    world.step({0u, 1.25f, 0.5f});
    CHECK(world.state().player.yaw == 1.25f);
    CHECK(world.state().player.pitch == 0.5f);
    world.step({0u, 0.0f, 9.0f});
    CHECK(world.state().player.pitch < PI / 2.0f); // never past vertical
    world.step({0u, 0.0f, -9.0f});
    CHECK(world.state().player.pitch > -PI / 2.0f);
}

TEST_CASE("Trial: walking follows look direction") {
    // 60 ticks = 1 second forward, looking toward +Z.
    World fwd(Scene::Probe, 1);
    for (int i = 0; i < 60; ++i) fwd.step({BTN_FORWARD, 0.0f, 0.0f});
    CHECK(fwd.state().player.pos.z == doctest::Approx(4.5f).epsilon(0.001));
    CHECK(fwd.state().player.pos.x == doctest::Approx(0.0f));
    CHECK(fwd.state().tick == 60);

    // Sprinting is faster.
    World sprint(Scene::Probe, 1);
    for (int i = 0; i < 60; ++i) sprint.step({BTN_FORWARD | BTN_SPRINT, 0.0f, 0.0f});
    CHECK(sprint.state().player.pos.z > fwd.state().player.pos.z + 1.0f);

    // Walking right while looking toward +Z goes toward -X.
    World right(Scene::Probe, 1);
    for (int i = 0; i < 60; ++i) right.step({BTN_RIGHT, 0.0f, 0.0f});
    CHECK(right.state().player.pos.x == doctest::Approx(-4.5f).epsilon(0.001));

    // Walking diagonally is not faster than straight ahead.
    World diag(Scene::Probe, 1);
    for (int i = 0; i < 60; ++i) diag.step({BTN_FORWARD | BTN_RIGHT, 0.0f, 0.0f});
    const Vec3 p = diag.state().player.pos;
    CHECK(length(p) == doctest::Approx(4.5f).epsilon(0.001));

    // Turned 90 degrees left, "forward" goes toward +X.
    World turned(Scene::Probe, 1);
    for (int i = 0; i < 60; ++i) turned.step({BTN_FORWARD, PI / 2.0f, 0.0f});
    CHECK(turned.state().player.pos.x == doctest::Approx(4.5f).epsilon(0.001));
}

TEST_CASE("Trial: player stays on the floor area") {
    World world(Scene::Probe, 1);
    for (int i = 0; i < 60 * 60; ++i) world.step({BTN_FORWARD | BTN_SPRINT, 0.3f, 0.0f});
    CHECK(std::fabs(world.state().player.pos.x) <= GROUND_SIZE / 2.0f);
    CHECK(std::fabs(world.state().player.pos.z) <= GROUND_SIZE / 2.0f);
}

TEST_CASE("Trial: test sound once automatically and once per key press") {
    World world(Scene::Probe, 1);
    int sounds = 0;
    for (int t = 0; t < 120; ++t) {
        Input e;
        if (t >= 60 && t < 80) e.buttons = BTN_TEST_SOUND; // held for 20 ticks
        world.step(e);
        for (const Event& ev : world.events()) {
            if (ev.kind == EventKind::TestSound) ++sounds;
        }
    }
    CHECK(sounds == 2); // automatically at tick 30 + once for the held press
}

TEST_CASE("Stress: 50 figures with 15 parts each on 100 x 100 m floor") {
    World world(Scene::Stress, 1);
    CHECK(world.state().figures.size() == 50);
    CHECK(STRESS_FIGURES * PARTS_PER_FIGURE == 750);
    REQUIRE_FALSE(world.blocks().empty());
    CHECK(world.blocks()[0].size.x == 100.0f);
    CHECK(world.blocks()[0].size.z == 100.0f);
    // Top of the floor is at height 0.
    CHECK(world.blocks()[0].center.y + world.blocks()[0].size.y / 2.0f == doctest::Approx(0.0f));
}

TEST_CASE("Stress: figures walk in a circle and stay on the circle") {
    World world(Scene::Stress, 1);
    const Vec3 start = world.state().figures[0].pos;
    for (int t = 0; t < 600; ++t) {
        world.step({});
        for (const Figure& f : world.state().figures) {
            CHECK(std::sqrt(f.pos.x * f.pos.x + f.pos.z * f.pos.z) ==
                  doctest::Approx(STRESS_CIRCLE_RADIUS).epsilon(0.0001));
            CHECK(f.pos.y == 0.0f);
        }
    }
    // After 10 seconds the figure has walked a good distance.
    CHECK(length(world.state().figures[0].pos - start) > 5.0f);
}

TEST_CASE("Stress: figures face their walking direction") {
    World world(Scene::Stress, 1);
    world.step({});
    const Figure before = world.state().figures[7];
    world.step({});
    const Figure after = world.state().figures[7];
    const Vec3 move = after.pos - before.pos;
    const Vec3 look = lookDirection(after.yaw, 0.0f);
    const float d = (move.x * look.x + move.z * look.z) / length(move);
    CHECK(d > 0.99f);
}

TEST_CASE("Stress: all figures are within the camera field of view") {
    World world(Scene::Stress, 1);
    const Player& s = world.state().player;
    CHECK(s.pos.y + EYE_HEIGHT == doctest::Approx(1.7f)); // eye height
    const Vec3 look = lookDirection(s.yaw, 0.0f);
    for (int t = 0; t < 300; ++t) {
        world.step({});
        for (const Figure& f : world.state().figures) {
            const Vec3 to = f.pos - s.pos;
            const float forward = to.x * look.x + to.z * look.z;
            const float side = std::fabs(to.x * look.z - to.z * look.x);
            CHECK(forward > 5.0f);
            // Half horizontal FOV stays under 35 degrees.
            CHECK(std::atan2(side, forward) < 35.0f * PI / 180.0f);
        }
    }
}

TEST_CASE("Stress: same seed, same run; different seed, different walk phases") {
    World a(Scene::Stress, 5), b(Scene::Stress, 5), c(Scene::Stress, 6);
    for (int t = 0; t < 300; ++t) {
        a.step({});
        b.step({});
        c.step({});
    }
    CHECK(a.checksum() == b.checksum());
    CHECK(a.checksum() != c.checksum());
}

TEST_CASE("World: interpolated state lies between two ticks") {
    World world(Scene::Probe, 1);
    world.step({BTN_FORWARD, 0.0f, 0.0f});
    const WorldState a = world.state();
    world.step({BTN_FORWARD, 0.2f, 0.1f});
    const WorldState b = world.state();
    const WorldState m = mix(a, b, 0.5f);
    CHECK(m.player.yaw == doctest::Approx(0.1f));
    CHECK(m.player.pitch == doctest::Approx(0.05f));
    CHECK(m.player.pos.z == doctest::Approx((a.player.pos.z + b.player.pos.z) / 2.0f));
    // t = 1 yields the exact new tick (important for screenshots without interpolation).
    const WorldState end = mix(a, b, 1.0f);
    CHECK(end.player.pos.z == b.player.pos.z);
    CHECK(end.player.yaw == b.player.yaw);
}
