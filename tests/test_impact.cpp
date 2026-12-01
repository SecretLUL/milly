// Tests for impact events (M5a): the game core reports where and how a bullet
// hits a surface and where it exits behind a penetrated wall.
// The renderer uses this for bullet holes, dust, and sparks.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"

#include <cmath>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

std::shared_ptr<const Values> noSoldiers() {
    Values values = *loadTestValues();
    values.soldier.count = 0;
    return std::make_shared<const Values>(values);
}

Build buildWithPart(const Values& values, const char* id) {
    Build build;
    const AttachmentValues* a = findAttachment(values, id, WeaponClass::AssaultRifle);
    REQUIRE(a != nullptr);
    build.in(a->slot) = id;
    return build;
}

// Aims down sights at the point, fires once, and returns the events of that tick.
std::vector<Event> shootAt(Game& game, Vec3 point) {
    const AimAngles aim = aimAt(game, point);
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    return game.events();
}

std::vector<Event> filterEvents(const std::vector<Event>& all, EventKind kind) {
    std::vector<Event> hits;
    for (const Event& e : all) {
        if (e.kind == kind) hits.push_back(e);
    }
    return hits;
}

} // namespace

TEST_CASE("Impact: reports the hit surface and the bullet travel direction") {
    const auto values = noSoldiers();
    Map map = buildEmptyMap();
    // Wall 10 m in front of the player (facing +Z), front face at z = 9.75.
    map.blocks.push_back(wall({0.0f, 2.0f, 10.0f}, {6.0f, 4.0f, 0.5f}));
    Game game(map, values, 1);

    const std::vector<Event> impacts = filterEvents(shootAt(game, {0.0f, 1.6f, 10.0f}), EventKind::Impact);
    REQUIRE(impacts.size() == 1);
    const Event& e = impacts[0];
    CHECK(e.pos.z == doctest::Approx(9.75f).epsilon(0.002));
    // The normal points out of the wall, toward the shooter.
    CHECK(e.normal.z == doctest::Approx(-1.0f).epsilon(0.01));
    CHECK(std::fabs(e.normal.x) < 0.01f);
    CHECK(std::fabs(e.normal.y) < 0.01f);
    // The bullet travels toward +Z.
    CHECK(e.direction.z > 0.99f);
    CHECK(length(e.direction) == doctest::Approx(1.0f).epsilon(0.001));
    // The wall stops the bullet: no exit hole.
    CHECK(filterEvents(game.events(), EventKind::ExitHole).empty());
}

TEST_CASE("Impact: a penetrated wall also reports the exit hole on the back side") {
    const auto values = noSoldiers();
    const float thickness = range::THIN_WALL;
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, 1.5f, 10.0f}, {4.0f, 3.0f, thickness}));

    // Armor-piercing ammo penetrates the thin wall.
    Game game(map, values, 1, buildWithPart(*values, "armor_piercing"));
    REQUIRE(game.weapon().penetration >= thickness);
    const std::vector<Event> all = shootAt(game, {0.0f, 1.6f, 10.0f});
    const std::vector<Event> imp = filterEvents(all, EventKind::Impact);
    const std::vector<Event> exit = filterEvents(all, EventKind::ExitHole);
    // Behind the wall the bullet continues (until hitting the ground): the first impact is the wall.
    REQUIRE(!imp.empty());
    REQUIRE(exit.size() == 1);
    CHECK(imp[0].pos.z == doctest::Approx(10.0f - 0.5f * thickness).epsilon(0.002));
    CHECK(exit[0].pos.z == doctest::Approx(10.0f + 0.5f * thickness).epsilon(0.002));
    CHECK(exit[0].direction.z > 0.99f);
    // Same spot on the wall, just on the opposite side.
    CHECK(exit[0].pos.x == doctest::Approx(imp[0].pos.x).epsilon(0.01));
    CHECK(exit[0].pos.y == doctest::Approx(imp[0].pos.y).epsilon(0.01));

    // Normal ammo: the thin wall stops it, so no exit hole.
    Game normal(map, values, 1);
    const std::vector<Event> allNormal = shootAt(normal, {0.0f, 1.6f, 10.0f});
    CHECK(filterEvents(allNormal, EventKind::Impact).size() == 1);
    CHECK(filterEvents(allNormal, EventKind::ExitHole).empty());
}

TEST_CASE("Railing: bullets and lasers pass through, but the player is stopped and can mantle") {
    const auto values = noSoldiers();
    Map map = buildEmptyMap();
    // Open railing at z = 3 m (1 m high, 8 cm thick) and a solid wall behind it at z = 10 m.
    Block railing;
    railing.center = {0.0f, 0.5f, 3.0f};
    railing.size = {6.0f, 1.0f, 0.08f};
    railing.kind = BlockKind::Railing;
    map.blocks.push_back(railing);
    map.blocks.push_back(wall({0.0f, 2.0f, 10.0f}, {6.0f, 4.0f, 0.5f}));

    // 1. Shot with laser angled through the railing (at y = 0.5 m on the railing) hits the wall behind it.
    Game game(map, values, 1, buildWithPart(*values, "laser"));
    const std::vector<Event> impacts = filterEvents(shootAt(game, {0.0f, 0.5f, 3.0f}), EventKind::Impact);
    REQUIRE(impacts.size() == 1);
    CHECK(impacts[0].pos.z > 4.0f);
    CHECK(game.state().weapon.laserOn);
    CHECK(game.state().weapon.laserEnd.z > 4.0f);

    // 2. Running player still collides with the railing and does not fall through.
    Game runner(map, values, 1);
    runTicks(runner, BTN_FORWARD, seconds(2.0f), 0.0f, 0.0f);
    CHECK(runner.state().player.pos.z < 2.96f);

    // 3. Mantling onto the railing (from a short distance in front) still works.
    Map mantleMap = map;
    mantleMap.playerSpawn = {0.0f, 0.0f, 2.45f};
    Game mantler(mantleMap, values, 1);
    runTicks(mantler, 0, 2);
    mantler.step({BTN_FORWARD | BTN_JUMP, 0.0f, 0.0f});
    CHECK(mantler.state().player.mantling);

    // 4. Real pipe bridge on the industrial map: shot and laser through the south railing
    //    (z = -26.25 m, y = 5.2..6.2 m) do not stop on the railing, but fly freely into the yard.
    Map bridgeMap = buildIndustrialMap();
    bridgeMap.playerSpawn = {22.0f, 5.2f, -27.0f};
    bridgeMap.playerSpawnYaw = 0.0f;
    Game industrial(bridgeMap, values, 1, buildWithPart(*values, "laser"));
    const std::vector<Event> bridgeImpacts = filterEvents(shootAt(industrial, {22.0f, 6.0f, -26.25f}), EventKind::Impact);
    REQUIRE(bridgeImpacts.size() == 1);
    CHECK(bridgeImpacts[0].pos.z > -25.0f);
    CHECK(industrial.state().weapon.laserOn);
    CHECK(industrial.state().weapon.laserEnd.z > -25.0f);
}
