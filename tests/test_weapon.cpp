#include <doctest/doctest.h>

#include "helpers.h"

#include <algorithm>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

// Project values with individual overrides for a test.
template <typename Change>
std::shared_ptr<const Values> valuesWith(Change change) {
    Values values = *loadTestValues();
    values.soldier.count = 0;
    change(values);
    return std::make_shared<const Values>(values);
}

// Steps the game and collects timestamps of all shots (in seconds).
std::vector<double> shotTimes(Game& game, std::uint32_t buttons, int ticks, int firstTick = 0) {
    std::vector<double> times;
    for (int t = 0; t < ticks; ++t) {
        game.step({buttons, 0.0f, 0.0f});
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::Shot) times.push_back((firstTick + t) * TICK_DURATION + e.delay);
        }
    }
    return times;
}

} // namespace

TEST_CASE("Weapon: fire rate from config, steady despite fixed tick rate") {
    const auto values = valuesWith([](Values& w) { w.assaultRifle.magazine = 1000; });
    const double interval = 60.0 / values->assaultRifle.fireRate;
    Game game(buildEmptyMap(), values, 1);

    const std::vector<double> times = shotTimes(game, BTN_FIRE, 180); // 3 seconds sustained fire
    const double expected = 3.0 / interval;
    CHECK(static_cast<double>(times.size()) >= expected - 1.0);
    CHECK(static_cast<double>(times.size()) <= expected + 1.0);
    CHECK(game.state().weapon.ammo == 1000 - static_cast<int>(times.size()));

    // Interval between two shots is accurate to fractions of a tick.
    REQUIRE(times.size() > 5);
    CHECK(times.front() == doctest::Approx(0.0)); // first shot fires immediately
    for (std::size_t i = 1; i < times.size(); ++i) {
        CHECK(times[i] - times[i - 1] == doctest::Approx(interval).epsilon(0.001));
    }
}

TEST_CASE("Weapon: a short click fires exactly one shot") {
    Game game(buildEmptyMap(), valuesWith([](Values&) {}), 1);
    const int before = game.state().weapon.ammo;
    game.step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(game, 0, 30);
    CHECK(game.state().weapon.ammo == before - 1);
    CHECK(game.state().weapon.shotNumber == 1);
}

TEST_CASE("Weapon: shooting magazine empty triggers automatic reload") {
    const auto values = valuesWith([](Values&) {});
    const WeaponValues& w = values->assaultRifle;
    Game game(buildEmptyMap(), values, 1);

    const float emptyAfter = static_cast<float>(w.magazine) * 60.0f / w.fireRate;
    const std::vector<double> times = shotTimes(game, BTN_FIRE, seconds(emptyAfter + 0.2f));
    CHECK(static_cast<int>(times.size()) == w.magazine); // exact magazine, no extra shot
    CHECK(game.state().weapon.ammo == 0);

    // Fire button still held: reloads (from empty with chambering, M5a), no shot fires meanwhile.
    const float duration = w.reloadTime + w.reloadEmpty;
    const std::vector<double> during = shotTimes(game, BTN_FIRE, seconds(duration - 0.1f));
    CHECK(during.empty());
    CHECK(game.state().weapon.reloading);
    CHECK(game.state().weapon.reloadRatio > 0.5f);

    runTicks(game, 0, seconds(0.6f));
    CHECK_FALSE(game.state().weapon.reloading);
    CHECK(game.state().weapon.ammo == w.magazine); // from empty: exact magazine, no +1 round
}

TEST_CASE("Weapon: manual reload takes as long as configured") {
    const auto values = valuesWith([](Values&) {});
    const WeaponValues& w = values->assaultRifle;
    Game game(buildEmptyMap(), values, 1);

    // One shot, then reload. One round is still in the chamber: counts as +1 (M5a: 30 + 1).
    game.step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(game, 0, 20);
    REQUIRE(game.state().weapon.ammo == w.magazine - 1);
    game.step({BTN_RELOAD, 0.0f, 0.0f});
    CHECK(game.state().weapon.reloading);
    CHECK(countEvents(game, EventKind::ReloadStart) == 1);

    int ticks = 1, doneEvents = 0;
    while (game.state().weapon.reloading && ticks < 2000) {
        game.step({0u, 0.0f, 0.0f});
        doneEvents += countEvents(game, EventKind::ReloadEnd);
        ++ticks;
    }
    CHECK(ticks == doctest::Approx(w.reloadTime * TICKS_PER_SECOND).epsilon(0.03));
    CHECK(doneEvents == 1);
    CHECK(game.state().weapon.ammo == w.magazine + 1);

    // With full magazine and round in chamber, weapon is full: reload does nothing.
    runTicks(game, 0, 5);
    game.step({BTN_RELOAD, 0.0f, 0.0f});
    CHECK_FALSE(game.state().weapon.reloading);
}

TEST_CASE("Chambering (M5a): empty reload takes longer, tactical reload does not") {
    const auto values = valuesWith([](Values& w) {
        w.assaultRifle.magazine = 4;
        w.assaultRifle.reloadEmpty = 0.5f;
    });
    const WeaponValues& w = values->assaultRifle;
    auto duration = [&](int shots) {
        Game game(buildEmptyMap(), values, 1);
        for (int i = 0; i < shots; ++i) {
            game.step({BTN_FIRE, 0.0f, 0.0f});
            runTicks(game, 0, 12);
        }
        if (!game.state().weapon.reloading) game.step({BTN_RELOAD, 0.0f, 0.0f});
        REQUIRE(game.state().weapon.reloading);
        const bool empty = game.state().weapon.ammo == 0;
        CHECK((game.state().weapon.chamberRatio > 0.0f) == empty);
        int ticks = 0;
        while (game.state().weapon.reloading && ticks < 2000) {
            game.step({0u, 0.0f, 0.0f});
            ++ticks;
        }
        return std::pair<int, int>{ticks, game.state().weapon.ammo};
    };
    const auto [withRound, ammoWith] = duration(1);
    const auto [fromEmpty, ammoEmpty] = duration(4); // shot dry: reloads automatically
    CHECK(withRound == doctest::Approx(w.reloadTime * TICKS_PER_SECOND).epsilon(0.03));
    CHECK(fromEmpty + 15 >= seconds(w.reloadTime + w.reloadEmpty) - 2); // game waits 0.25 s before reloading
    CHECK(fromEmpty <= seconds(w.reloadTime + w.reloadEmpty) + 2);
    CHECK(ammoWith == w.magazine + 1);
    CHECK(ammoEmpty == w.magazine);
}

TEST_CASE("Weapon: recoil follows pattern, is identical on every run, and recovers") {
    const auto values = valuesWith([](Values& w) { w.assaultRifle.magazine = 100; });
    const WeaponValues& w = values->assaultRifle;
    const float interval = 60.0f / w.fireRate;
    const int shots = 8;

    auto fire = [&](std::uint32_t extra) {
        Game game(buildEmptyMap(), values, 1);
        runTicks(game, extra, seconds(w.adsTime) + 3); // enter ADS first if requested
        while (game.state().weapon.shotNumber < shots) game.step({BTN_FIRE | extra, 0.0f, 0.0f});
        game.step({extra, 0.0f, 0.0f});
        return game.state().player;
    };

    // Expected: sum of pattern steps for the first 8 shots.
    float up = 0.0f, side = 0.0f;
    for (int i = 0; i < shots; ++i) {
        const RecoilStep& m = w.recoilPattern[static_cast<std::size_t>(i) % w.recoilPattern.size()];
        up += degToRad(w.recoilUp * m.up);
        side += degToRad(w.recoilSide * m.side);
    }
    REQUIRE(static_cast<int>(w.recoilPattern.size()) >= shots);
    (void)interval;

    const PlayerState hip = fire(0);
    CHECK(hip.recoilPitch > 0.6f * up); // weapon climbs
    CHECK(hip.recoilPitch <= up + 0.0001f);
    if (std::fabs(side) > 0.002f) {
        // positive "side" = right = yaw decreases.
        CHECK((hip.recoilYaw < 0.0f) == (side > 0.0f));
    }

    // Same input, same recoil (fixed, learnable pattern).
    const PlayerState again = fire(0);
    CHECK(again.recoilPitch == hip.recoilPitch);
    CHECK(again.recoilYaw == hip.recoilYaw);

    // In ADS, the configured factor applies.
    const PlayerState ads = fire(BTN_AIM);
    CHECK(ads.recoilPitch == doctest::Approx(hip.recoilPitch * w.recoilAdsFactor).epsilon(0.03));

    // After firing, the weapon returns to center.
    Game game(buildEmptyMap(), values, 1);
    while (game.state().weapon.shotNumber < shots) game.step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(game, 0, seconds(8.0f / w.recoilRecovery + 0.5f));
    CHECK(std::fabs(game.state().player.recoilPitch) < 0.02f * up + 0.0005f);
    CHECK(std::fabs(game.state().player.recoilYaw) < 0.001f);
}

TEST_CASE("Weapon: bullet flies where recoil lifted the weapon") {
    // Fire at a wall 20 m away without spread: each impact is higher than the previous one.
    const auto values = valuesWith([](Values& w) {
        w.assaultRifle.hipSpread = 0.0f;
        w.assaultRifle.moveSpread = 0.0f;
        w.assaultRifle.recoilSide = 0.0f;
        w.assaultRifle.recoilUp = 0.5f;
        w.assaultRifle.recoilPattern = {{0.0f, 1.0f}};
    });
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, 10.0f, 20.5f}, {40.0f, 20.0f, 1.0f})); // front face z = 20
    Game game(map, values, 1);

    std::vector<float> heights;
    int impacts = 0;
    while (game.state().weapon.shotNumber < 6) {
        const int before = game.state().weapon.shotNumber;
        game.step({BTN_FIRE, 0.0f, 0.0f});
        impacts += countEvents(game, EventKind::Impact);
        if (game.state().weapon.shotNumber > before) {
            REQUIRE_FALSE(game.state().tracers.empty());
            const Tracer& tracer = game.state().tracers.back();
            CHECK(tracer.fromPlayer);
            CHECK(tracer.to.z == doctest::Approx(20.0f).epsilon(0.001));
            heights.push_back(tracer.to.y);
        }
    }
    CHECK(impacts == 6);
    REQUIRE(heights.size() == 6);
    CHECK(heights[0] == doctest::Approx(values->player.standEyeHeight).epsilon(0.001)); // first shot: straight ahead
    for (std::size_t i = 1; i < heights.size(); ++i) CHECK(heights[i] > heights[i - 1]);
}

TEST_CASE("Weapon: spread from hip, in ADS, while moving, and in the air") {
    const auto values = valuesWith([](Values&) {});
    const WeaponValues& w = values->assaultRifle;

    Game game(buildEmptyMap(), values, 1);
    runTicks(game, 0, 5);
    CHECK(game.state().weapon.spreadDeg == doctest::Approx(w.hipSpread));

    runTicks(game, BTN_AIM, seconds(w.adsTime) + 2);
    CHECK(game.state().player.adsRatio == doctest::Approx(1.0f));
    CHECK(game.state().weapon.spreadDeg == doctest::Approx(w.adsSpread));

    runTicks(game, 0, seconds(w.adsTime) + 2);
    CHECK(game.state().player.adsRatio == doctest::Approx(0.0f));

    runTicks(game, BTN_FORWARD, 60);
    CHECK(game.state().weapon.spreadDeg == doctest::Approx(w.hipSpread + w.moveSpread * w.moveSpeedFactor).epsilon(0.03));

    runTicks(game, 0, 60);
    game.step({BTN_JUMP, 0.0f, 0.0f});
    runTicks(game, 0, 5);
    REQUIRE_FALSE(game.state().player.onGround);
    CHECK(game.state().weapon.spreadDeg == doctest::Approx(w.hipSpread + w.airSpread).epsilon(0.03));
}

TEST_CASE("Weapon: all shots stay within the spread cone") {
    const auto values = valuesWith([](Values& w) {
        w.assaultRifle.recoilUp = 0.0f; // measure spread only
        w.assaultRifle.recoilSide = 0.0f;
        w.assaultRifle.hipSpread = 2.0f;
    });
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, 10.0f, 20.5f}, {40.0f, 20.0f, 1.0f}));
    Game game(map, values, 7);

    const float eye = values->player.standEyeHeight;
    const float allowed = 20.0f * std::tan(degToRad(2.0f)) * 1.02f;
    float largest = 0.0f;
    int shots = 0;
    while (shots < 25) {
        const int before = game.state().weapon.shotNumber;
        game.step({BTN_FIRE, 0.0f, 0.0f});
        if (game.state().weapon.shotNumber == before) continue;
        ++shots;
        const Vec3 p = game.state().tracers.back().to;
        const float offset = std::sqrt(p.x * p.x + (p.y - eye) * (p.y - eye));
        CHECK(offset <= allowed);
        largest = std::max(largest, offset);
    }
    CHECK(largest > 0.3f * allowed); // actually spreads
}

TEST_CASE("Weapon: aiming takes adsTime and slows walking") {
    const auto values = valuesWith([](Values&) {});
    const WeaponValues& w = values->assaultRifle;
    Game game(buildEmptyMap(), values, 1);

    int ticks = 0;
    while (game.state().player.adsRatio < 1.0f && ticks < 600) {
        game.step({BTN_AIM, 0.0f, 0.0f});
        ++ticks;
    }
    CHECK(ticks >= seconds(w.adsTime) - 1);
    CHECK(ticks <= seconds(w.adsTime) + 1);

    runTicks(game, BTN_AIM | BTN_FORWARD | BTN_SPRINT, 90); // cannot sprint while aiming
    CHECK(game.state().player.adsRatio == doctest::Approx(1.0f));
    CHECK(flatSpeed(game) ==
          doctest::Approx(values->player.walkSpeed * w.moveSpeedFactor * values->player.adsSpeedFactor).epsilon(0.02));
}

TEST_CASE("Weapon: first shot out of sprint fires only after sprint-to-fire delay") {
    const auto values = valuesWith([](Values& w) { w.assaultRifle.sprintToFire = 0.25f; });
    Game game(buildEmptyMap(), values, 1);
    runTicks(game, BTN_FORWARD | BTN_SPRINT, 90);
    REQUIRE(game.state().player.sprintRatio == doctest::Approx(1.0f));
    REQUIRE(game.state().weapon.shotNumber == 0);

    int ticks = 0;
    while (game.state().weapon.shotNumber == 0 && ticks < 600) {
        game.step({BTN_FORWARD | BTN_SPRINT | BTN_FIRE, 0.0f, 0.0f});
        ++ticks;
    }
    CHECK(ticks >= seconds(0.25f));
    CHECK(ticks <= seconds(0.25f) + 2);
}

TEST_CASE("Weapon: cannot shoot while mantling or dead") {
    const auto values = valuesWith([](Values&) {});
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, 0.75f, 6.0f}, {8.0f, 1.5f, 7.0f}));
    Game game(map, values, 1);
    bool mantled = false;
    for (int t = 0; t < 110; ++t) {
        const int before = game.state().weapon.shotNumber;
        const bool wasMantling = game.state().player.mantling;
        game.step({BTN_FORWARD | BTN_JUMP | BTN_FIRE, 0.0f, 0.0f});
        if (wasMantling && game.state().player.mantling) {
            mantled = true;
            CHECK(game.state().weapon.shotNumber == before);
        }
    }
    CHECK(mantled);

    game.damagePlayer(100000.0f, {0.0f, 0.0f, 0.0f});
    REQUIRE(game.state().player.dead);
    const int before = game.state().weapon.shotNumber;
    const Vec3 pos = game.state().player.pos;
    runTicks(game, BTN_FORWARD | BTN_FIRE, 30);
    CHECK(game.state().weapon.shotNumber == before);
    CHECK(length(game.state().player.pos - pos) < 0.001f);
}

TEST_CASE("Weapon: scope camera kick reduction and workbench stat + no-auto-reset recoil carry") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. High-zoom optics (> 2.0x) reduce adsCameraKickFactor and report it in Workbench stats.
    const WeaponValues sksIron = computeWeapon(*values, Build{}, WeaponClass::Dmr);
    Build sks4xBuild;
    sks4xBuild.in(Slot::Optic) = "scope_4x";
    const WeaponValues sks4x = computeWeapon(*values, sks4xBuild, WeaponClass::Dmr);
    CHECK(sksIron.adsCameraKickFactor == doctest::Approx(1.0f));
    CHECK(sks4x.adsCameraKickFactor == doctest::Approx(0.75f));

    bool foundExtraKick = false;
    for (const ExtraStatChange& ch : extraStatChanges(sksIron, sks4x)) {
        if (std::string(ch.id) == "scope_camera_kick") {
            foundExtraKick = true;
            CHECK(ch.before == doctest::Approx(100.0f));
            CHECK(ch.after == doctest::Approx(75.0f));
            CHECK(ch.rating > 0);
        }
    }
    CHECK(foundExtraKick);

    bool foundDetailKick = false;
    for (const WeaponStat& st : weaponStats(sks4x)) {
        if (std::string(st.name) == "Scope Camera Kick") {
            foundDetailKick = true;
            CHECK(st.value == doctest::Approx(75.0f));
        }
    }
    CHECK(foundDetailKick);

    // Verify ADS cameraKick in-game is scaled by adsCameraKickFactor.
    auto shootOneAdsKick = [&](const Build& b) {
        Loadout lo;
        lo.primary = WeaponClass::Dmr;
        lo.buildOf(WeaponClass::Dmr) = b;
        Game g(buildEmptyMap(), values, 7, lo);
        runTicks(g, BTN_AIM, seconds(g.weapon().adsTime) + 5);
        g.step({BTN_AIM | BTN_FIRE, 0.0f, 0.0f});
        return g.state().view.cameraKick;
    };
    const float kickIron = shootOneAdsKick(Build{});
    const float kick4x = shootOneAdsKick(sks4xBuild);
    CHECK(kick4x == doctest::Approx(kickIron * 0.75f).epsilon(0.02));

    // 2. Releasing sustained fire drains core recoilPitch into consumeRecoilCarry() so total aim pitch stays lifted.
    Game g(buildEmptyMap(), values, 11);
    float liveYaw = 0.0f, livePitch = 0.0f;
    for (int t = 0; t < 18; ++t) {
        g.step({BTN_FIRE, liveYaw, livePitch});
        float cy = 0.0f, cp = 0.0f;
        g.consumeRecoilCarry(cy, cp);
        liveYaw += cy;
        livePitch += cp;
    }
    const float peakPitch = livePitch + g.state().player.recoilPitch;
    REQUIRE(peakPitch > 0.02f);

    // Release trigger for 2.5 seconds -> core recoil returns to 0 while carried into livePitch.
    for (int t = 0; t < seconds(2.5f); ++t) {
        g.step({0u, liveYaw, livePitch});
        float cy = 0.0f, cp = 0.0f;
        g.consumeRecoilCarry(cy, cp);
        liveYaw += cy;
        livePitch += cp;
    }
    CHECK(std::fabs(g.state().player.recoilPitch) < 0.0005f);
    CHECK(livePitch == doctest::Approx(peakPitch).epsilon(0.01));

    // ADS breath sway alone must NOT accumulate recoil carry.
    Loadout sniperLo;
    sniperLo.primary = WeaponClass::Sniper;
    Game swayGame(buildEmptyMap(), values, 13, sniperLo);
    runTicks(swayGame, BTN_AIM, seconds(2.0f));
    float sy = 0.0f, sp = 0.0f;
    swayGame.consumeRecoilCarry(sy, sp);
    CHECK(std::fabs(sy) < 1.0e-5f);
    CHECK(std::fabs(sp) < 1.0e-5f);
}
