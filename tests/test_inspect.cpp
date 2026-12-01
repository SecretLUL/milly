// Tests for weapon inspection (M5a, step 4; PLAN.md decision 6, key I): the renderer
// rotates the weapon, the game core only counts time. It does not block anything,
// any other action cancels it, and it does not alter gameplay.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/bot.h"
#include "core/world.h"

#include <memory>

using namespace milly;
using namespace test_helpers;

namespace {

std::unique_ptr<Game> rangeGame() {
    return std::make_unique<Game>(buildShootingRange(), loadTestValues(), 5, Build{});
}

void pressKey(Game& game, std::uint32_t btn) {
    game.step({btn, game.state().player.yaw, game.state().player.pitch});
    game.step({0, game.state().player.yaw, game.state().player.pitch});
}

} // namespace

TEST_CASE("Weapon inspect: key I starts it, after 3.2 s it finishes") {
    auto game = rangeGame();
    runTicks(*game, 0, 10);
    CHECK(game->state().player.inspect == 0.0f);
    pressKey(*game, BTN_INSPECT);
    CHECK(game->state().player.inspect > 0.0f);
    runTicks(*game, 0, seconds(1.5f));
    CHECK(game->state().player.inspect > 1.4f);
    runTicks(*game, 0, seconds(INSPECT_DURATION - 1.5f) + 2);
    CHECK(game->state().player.inspect == 0.0f);
    // Holding the key does not restart it automatically: pressing once and holding 4 s yields one inspect.
    runTicks(*game, 0, 5);
    runTicks(*game, BTN_INSPECT, 1);
    CHECK(game->state().player.inspect > 0.0f);
    runTicks(*game, BTN_INSPECT, seconds(4.0f));
    CHECK(game->state().player.inspect == 0.0f);
}

TEST_CASE("Weapon inspect: after cancellation, weapon smoothly returns instead of snapping") {
    auto game = rangeGame();
    runTicks(*game, 0, 10);
    pressKey(*game, BTN_INSPECT);
    runTicks(*game, 0, 40);
    const float was = game->state().player.inspect;
    game->step({BTN_FIRE, game->state().player.yaw, game->state().player.pitch});
    CHECK(game->state().player.inspect == 0.0f);
    CHECK(game->state().player.inspectReturn > 0.0f);
    CHECK(game->state().player.inspectCancel == doctest::Approx(was));
    runTicks(*game, 0, seconds(INSPECT_RETURN) + 1);
    CHECK(game->state().player.inspectReturn == 0.0f);
}

TEST_CASE("Weapon inspect: firing, aiming, and reloading cancel it immediately and execute immediately") {
    SUBCASE("Firing") {
        auto game = rangeGame();
        runTicks(*game, 0, 10);
        pressKey(*game, BTN_INSPECT);
        runTicks(*game, 0, 30);
        const int shots = game->state().weapon.shotNumber;
        game->step({BTN_FIRE, game->state().player.yaw, game->state().player.pitch});
        CHECK(game->state().player.inspect == 0.0f);
        CHECK(game->state().weapon.shotNumber == shots + 1); // shot fires on the same tick
    }
    SUBCASE("Aiming") {
        auto game = rangeGame();
        runTicks(*game, 0, 10);
        pressKey(*game, BTN_INSPECT);
        game->step({BTN_AIM, game->state().player.yaw, game->state().player.pitch});
        CHECK(game->state().player.inspect == 0.0f);
    }
    SUBCASE("Reloading") {
        auto game = rangeGame();
        runTicks(*game, 0, 10);
        runTicks(*game, BTN_FIRE, 3); // fire a few rounds so reload is allowed
        runTicks(*game, 0, 30);
        pressKey(*game, BTN_INSPECT);
        REQUIRE(game->state().player.inspect > 0.0f);
        game->step({BTN_RELOAD, game->state().player.yaw, game->state().player.pitch});
        CHECK(game->state().player.inspect == 0.0f);
        CHECK(game->state().weapon.reloading);
    }
    SUBCASE("Does not start while reloading") {
        auto game = rangeGame();
        runTicks(*game, 0, 10);
        runTicks(*game, BTN_FIRE, 3);
        runTicks(*game, 0, 30);
        pressKey(*game, BTN_RELOAD);
        REQUIRE(game->state().weapon.reloading);
        pressKey(*game, BTN_INSPECT);
        CHECK(game->state().player.inspect == 0.0f);
    }
}

TEST_CASE("Weapon inspect does not alter gameplay (same checksum with and without key I)") {
    // Test map with shooting soldiers: walk, stand, shoot, look around. In quiet moments
    // weapon is inspected (once to completion, once cancelled by shots). Everything else is identical.
    const auto values = valuesWithSoldiers(4);
    auto makeInput = [](int t, bool withI) {
        Input e;
        const int phase = t % 300;
        if (phase < 120) e.buttons |= BTN_FORWARD;
        if (phase == 150 || (phase >= 160 && phase < 175)) e.buttons |= BTN_FIRE;
        if (withI && (phase == 130 || phase == 200)) e.buttons |= BTN_INSPECT;
        e.yaw = 0.0025f * static_cast<float>(t);
        e.pitch = 0.0f;
        return e;
    };
    auto play = [&](bool withI, int* inspected, int* shots) {
        World world(Scene::Game, 11, values);
        *inspected = 0;
        for (int t = 0; t < 1800; ++t) {
            world.step(makeInput(t, withI));
            *inspected += world.state().game.player.inspect > 0.0f ? 1 : 0;
        }
        *shots = world.state().game.weapon.shotNumber;
        return world.checksum();
    };
    int without = 0, with = 0, shotsWithout = 0, shotsWith = 0;
    const std::uint64_t a = play(false, &without, &shotsWithout);
    const std::uint64_t b = play(true, &with, &shotsWith);
    MESSAGE("Weapon inspected in " << with << " of 1800 ticks; shots " << shotsWithout << " / " << shotsWith);
    CHECK(without == 0);
    CHECK(with > 300);
    CHECK(shotsWithout == shotsWith);
    CHECK(a == b);
}

TEST_CASE("Chambering (M5a): times are in config/weapons.toml and arrive in game") {
    const auto values = loadTestValues();
    CHECK(values->assaultRifle.reloadEmpty == doctest::Approx(0.5f));
    CHECK(values->smg.reloadEmpty == doctest::Approx(0.5f));
    CHECK(values->shotgun.reloadEmpty == doctest::Approx(0.4f));
    CHECK(values->pistol.reloadEmpty == doctest::Approx(0.3f));
    Game game(buildShootingRange(), values, 5, Build{});
    CHECK(game.weapon().reloadEmpty == doctest::Approx(0.5f));
}
