// Tests for M5a, step 5 (explosions, fire, smoke). Almost all of it is rendering;
// the game core only reports how large an explosion is and where it comes from
// (for fireball and muzzle/blast flash), and determines the sphere through which
// nobody can see in smoke (the renderer draws that exact sphere opaque).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"

#include <cmath>

using namespace milly;
using namespace test_helpers;

namespace {

// Empty area in wave mode without waves; player stands at the origin facing +Z.
Map openMap() {
    Map k = buildEmptyMap();
    k.waves = true;
    k.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return k;
}

std::unique_ptr<Game> newGame(Map map, std::shared_ptr<const Values> values, Build build = {}) {
    auto game = std::make_unique<Game>(std::move(map), values, 7, build);
    game->stopWaves();
    game->setInvulnerable(true);
    return game;
}

// The explosion of this tick (nullptr: none).
const Event* findExplosion(const Game& game) {
    for (const Event& e : game.events()) {
        if (e.kind == EventKind::Explosion) return &e;
    }
    return nullptr;
}

// Steps the game until something explodes (at most ticks), returning a copy of the event.
bool waitForExplosion(Game& game, int ticks, Event* out, std::uint32_t buttons = 0, float yaw = 0.0f,
                      float pitch = 0.0f) {
    for (int t = 0; t < ticks; ++t) {
        game.step({buttons, yaw, pitch});
        if (const Event* e = findExplosion(game)) {
            *out = *e;
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("Explosion: frag grenade reports its radius and source Grenade") {
    const auto values = loadTestValues();
    auto game = newGame(openMap(), values);
    runTicks(*game, BTN_GRENADE, seconds(0.5f), 0.0f, -0.05f);
    Event e;
    REQUIRE(waitForExplosion(*game, seconds(6.0f), &e, 0, 0.0f, -0.05f));
    CHECK(e.strength == doctest::Approx(values->frag.radius));
    CHECK(e.value == EXPLOSION_GRENADE);
    CHECK(game->state().explosions.back().radius == doctest::Approx(e.strength));
}

TEST_CASE("Explosion: a barrel reports its radius and source Barrel (for blast flash)") {
    const auto values = loadTestValues();
    Map map = openMap();
    map.barrels = {{0.0f, 0.0f, 10.0f}};
    auto game = newGame(map, values);
    const AimAngles aim = aimAt(*game, {0.0f, 0.45f, 10.0f});
    runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 25, aim.yaw, aim.pitch);
    Event e;
    REQUIRE(waitForExplosion(*game, seconds(4.0f), &e, BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch));
    CHECK(e.strength == doctest::Approx(values->barrel.radius));
    CHECK(e.value == EXPLOSION_BARREL);
    CHECK_FALSE(game->state().barrels[0].standing);
}

TEST_CASE("Explosion: grenade launcher reports its radius and source Launcher") {
    const auto values = loadTestValues();
    const AttachmentValues* part = findAttachment(*values, "grenade_launcher", WeaponClass::AssaultRifle);
    REQUIRE(part != nullptr);
    Build build;
    build.in(part->slot) = "grenade_launcher";
    auto game = newGame(openMap(), values, build);
    game->step({BTN_UNDERBARREL, 0.0f, 0.0f});
    REQUIRE(game->state().weapon.underbarrelActive);
    runTicks(*game, 0, 30);
    // At the ground 10 m ahead.
    const float pitch = -std::atan2(game->state().player.eyeHeight, 10.0f);
    game->step({BTN_FIRE, 0.0f, pitch});
    Event e;
    REQUIRE(waitForExplosion(*game, 300, &e, 0, 0.0f, pitch));
    CHECK(e.strength == doctest::Approx(values->grenadeLauncher.radius));
    CHECK(e.value == EXPLOSION_LAUNCHER);
}

TEST_CASE("Smoke cloud: anyone inside or behind smoke is occluded exactly within the visual sphere") {
    // The renderer draws the cloud fully opaque up to this sphere (M5a, step 5). Here we verify
    // that the game core uses the exact same sphere: just inside occluded, just outside clear.
    const auto values = loadTestValues();
    auto game = newGame(openMap(), values);
    const Vec3 cloud{0.0f, 0.0f, 20.0f};
    game->setSmoke(cloud);
    REQUIRE(game->state().smoke.size() == 1);
    const SmokeCloud& r = game->state().smoke[0];
    const float radius = r.sightRadius(values->smoke.buildup);
    const Vec3 center = r.sightCenter(values->smoke.buildup);
    CHECK(radius == doctest::Approx(0.85f * values->smoke.radius));
    CHECK(center.y == doctest::Approx(0.4f * radius));

    // Points at center height, offset sideways (from the player's view the center is at z = 20).
    auto point = [&](float side, float depth) { return Vec3{side, center.y, center.z + depth}; };
    // Inside the sphere: occluded, even near the edge.
    CHECK_FALSE(game->visibleFromPlayer(center));
    CHECK_FALSE(game->visibleFromPlayer(point(0.98f * radius, 0.0f)));
    CHECK_FALSE(game->visibleFromPlayer(point(-0.98f * radius, 0.0f)));
    // Behind the cloud, line of sight passes through the sphere: occluded.
    CHECK_FALSE(game->visibleFromPlayer(point(0.0f, 2.0f * radius)));
    // Just outside, to the side: clear (line of sight does not graze the sphere).
    CHECK(game->visibleFromPlayer(point(1.05f * radius, -radius)));
    CHECK(game->visibleFromPlayer(point(-1.05f * radius, -radius)));
}
