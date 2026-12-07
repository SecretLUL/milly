#include <doctest/doctest.h>

#include "helpers.h"
#include "core/bot.h"
#include "core/world.h"

#include <algorithm>

using namespace milly;
using namespace test_helpers;

namespace {

template <typename Mutator>
std::shared_ptr<const Values> valuesWith(int soldiers, Mutator mutator) {
    Values values = *loadTestValues();
    values.soldier.count = soldiers;
    mutator(values);
    return std::make_shared<const Values>(values);
}

// Empty area with one soldier standing at a position.
// Player starts at origin facing +Z; soldier faces the player.
Map mapWithSoldier(Vec3 pos) {
    Map map = buildEmptyMap();
    map.patrols = {{pos}};
    return map;
}

// Enters ADS, aims at a point, and fires exactly one shot.
void shootAt(Game& game, Vec3 point) {
    const AimAngles aim = aimAt(game, point);
    runTicks(game, BTN_AIM, seconds(game.values().assaultRifle.adsTime) + 2, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
}

const Vec3 CHEST{0.0f, 1.25f, 0.0f};
const Vec3 HEAD{0.0f, 1.66f, 0.0f};
const Vec3 THIGH{0.095f, 0.65f, 0.0f};

} // namespace

TEST_CASE("Enemies: body hit subtracts damage from config values") {
    const auto values = valuesWith(1, [](Values& v) {
        v.assaultRifle.damage = 20.0f; // one hit does not kill
        v.assaultRifle.bodyFactor = 1.0f;
        v.assaultRifle.rangeFull = 50.0f;
        v.soldier.health = 100.0f;
    });
    Game game(mapWithSoldier({0.0f, 0.0f, 10.0f}), values, 1);
    shootAt(game, Vec3{0.0f, 0.0f, 10.0f} + CHEST);

    CHECK(game.state().soldiers[0].health == doctest::Approx(80.0f));
    CHECK(game.state().soldiers[0].alive);
    CHECK(countEvents(game, EventKind::HitBody) == 1);
    CHECK(countEvents(game, EventKind::Kill) == 0);
    CHECK(game.state().hud.hitmarker > 0.5f);      // hitmarker appears
    CHECK_FALSE(game.state().hud.hitmarkerKill);
    CHECK(game.state().soldiers[0].figure.flinch > 0.5f);  // enemy visibly flinches
}

TEST_CASE("Enemies: hitboxes head, body, and arms/legs count differently") {
    const auto values = valuesWith(1, [](Values& v) {
        v.assaultRifle.damage = 10.0f;
        v.assaultRifle.headFactor = 3.0f;
        v.assaultRifle.bodyFactor = 1.0f;
        v.assaultRifle.limbFactor = 0.5f;
        v.assaultRifle.rangeFull = 50.0f;
        v.soldier.health = 100.0f;
    });
    const Vec3 pos{0.0f, 0.0f, 10.0f};

    Game head(mapWithSoldier(pos), values, 1);
    shootAt(head, pos + HEAD);
    CHECK(head.state().soldiers[0].health == doctest::Approx(70.0f));
    CHECK(countEvents(head, EventKind::HitHead) == 1);
    CHECK(head.state().hud.hitmarkerHead);

    Game chest(mapWithSoldier(pos), values, 1);
    shootAt(chest, pos + CHEST);
    CHECK(chest.state().soldiers[0].health == doctest::Approx(90.0f));

    Game leg(mapWithSoldier(pos), values, 1);
    shootAt(leg, pos + THIGH);
    CHECK(leg.state().soldiers[0].health == doctest::Approx(95.0f));
    CHECK(countEvents(leg, EventKind::HitBody) == 1);
}

TEST_CASE("Enemies: at long distance damage falls off") {
    const auto values = valuesWith(1, [](Values& v) {
        v.assaultRifle.damage = 20.0f;
        v.assaultRifle.bodyFactor = 1.0f;
        v.assaultRifle.rangeFull = 10.0f;
        v.assaultRifle.rangeMin = 20.0f;
        v.assaultRifle.minDamageFactor = 0.5f;
        v.soldier.health = 100.0f;
        v.soldier.sightRange = 1.0f; // soldier should not shoot back here
    });

    Game close(mapWithSoldier({0.0f, 0.0f, 8.0f}), values, 1);
    shootAt(close, Vec3{0.0f, 0.0f, 8.0f} + CHEST);
    CHECK(close.state().soldiers[0].health == doctest::Approx(80.0f)); // full damage

    Game mid(mapWithSoldier({0.0f, 0.0f, 15.0f}), values, 1);
    shootAt(mid, Vec3{0.0f, 0.0f, 15.0f} + CHEST);
    CHECK(mid.state().soldiers[0].health == doctest::Approx(85.0f).epsilon(0.01)); // 75%

    Game farGame(mapWithSoldier({0.0f, 0.0f, 35.0f}), values, 1);
    shootAt(farGame, Vec3{0.0f, 0.0f, 35.0f} + CHEST);
    CHECK(farGame.state().soldiers[0].health == doctest::Approx(90.0f)); // minimum damage 50%
}

TEST_CASE("Enemies: headshot kill grants XP, kill notice, and body falls over") {
    const auto values = valuesWith(1, [](Values& v) {
        v.assaultRifle.damage = 40.0f;
        v.assaultRifle.headFactor = 3.0f; // 120 damage: one headshot kills
        v.assaultRifle.rangeFull = 50.0f;
        v.soldier.health = 100.0f;
        v.soldier.respawnDelay = 6.0f;
        // Full-health enemy, one hit: since 2026-11-30 also awards Medal::OneShot.
        // Here we only test kill and headshot XP, so all medal XP are 0 (no third popup).
        v.medals = MedalValues{};
    });
    const SoldierValues& g = values->soldier;
    const Vec3 pos{0.0f, 0.0f, 10.0f};
    Game game(mapWithSoldier(pos), values, 1);
    shootAt(game, pos + HEAD);
    CHECK(game.state().hud.medals[static_cast<std::size_t>(Medal::OneShot)] == 1);

    const SoldierState& soldier = game.state().soldiers[0];
    const HudState& hud = game.state().hud;
    CHECK_FALSE(soldier.alive);
    CHECK(soldier.corpse);
    CHECK(game.livingSoldiers() == 0);
    CHECK(countEvents(game, EventKind::HitHead) == 1); // own sound for headshots
    CHECK(countEvents(game, EventKind::Kill) == 1);    // own sound for the kill
    CHECK(hud.kills == 1);
    CHECK(hud.headshots == 1);
    CHECK(hud.xpTotal == g.xpKill + g.xpHeadshot);
    REQUIRE(hud.xp.size() == 2); // two popups: Kill and Headshot
    CHECK(hud.xp[0].kind == XpKind::Kill);
    CHECK(hud.xp[0].points == g.xpKill);
    CHECK(hud.xp[1].kind == XpKind::Headshot);
    CHECK(hud.xp[1].points == g.xpHeadshot);
    CHECK(hud.hitmarkerKill); // the big red hitmarker

    // Two seconds later the body lies on the ground: flat, above ground, not flung away.
    runTicks(game, 0, seconds(2.0f));
    float highest = -1.0e9f, lowest = 1.0e9f, farthest = 0.0f;
    for (const Mat4& part : game.state().soldiers[0].parts) {
        const Vec3 p = positionOf(part);
        CHECK(std::isfinite(p.x + p.y + p.z));
        highest = std::max(highest, p.y);
        lowest = std::min(lowest, p.y);
        farthest = std::max(farthest, length(Vec3{p.x - pos.x, 0.0f, p.z - pos.z}));
    }
    CHECK(highest < 0.8f);  // nothing stands upright anymore (head was at 1.65 m)
    CHECK(lowest > -0.15f); // nothing fell through the ground
    CHECK(farthest < 4.0f); // nothing flew away

    // XP popups disappear again, total stays.
    CHECK(game.state().hud.xp.empty());
    CHECK(game.state().hud.xpTotal == g.xpKill + g.xpHeadshot);

    // After the respawn delay, the soldier respawns with full health.
    runTicks(game, 0, seconds(g.respawnDelay - 2.0f) + 5);
    CHECK(game.state().soldiers[0].alive);
    CHECK_FALSE(game.state().soldiers[0].corpse);
    CHECK(game.state().soldiers[0].health == doctest::Approx(g.health));
    CHECK(game.livingSoldiers() == 1);
}

TEST_CASE("Enemies: a wall protects the enemy and the player") {
    const auto values = valuesWith(1, [](Values&) {});
    Map map = mapWithSoldier({0.0f, 0.0f, 10.0f});
    map.blocks.push_back(wall({0.0f, 2.0f, 5.0f}, {8.0f, 4.0f, 0.5f}));
    Game game(map, values, 1);

    shootAt(game, Vec3{0.0f, 0.0f, 10.0f} + CHEST);
    CHECK(game.state().soldiers[0].health == doctest::Approx(values->soldier.health));
    CHECK(countEvents(game, EventKind::Impact) == 1);
    CHECK(countEvents(game, EventKind::HitBody) == 0);
    CHECK(game.state().hud.hitmarker == 0.0f);

    // Soldier does not see the player and does not shoot.
    int shots = 0;
    for (int t = 0; t < seconds(6.0f); ++t) {
        game.step({0u, 0.0f, 0.0f});
        shots += countEvents(game, EventKind::EnemyShot);
    }
    CHECK(shots == 0);
    CHECK(game.state().player.health == doctest::Approx(values->player.maxHealth));
}

TEST_CASE("Enemies: sees player, waits reaction time, and fires in bursts") {
    const auto values = valuesWith(1, [](Values& v) {
        v.soldier.damage = 0.01f; // player should survive the test
        v.soldier.reactionTime = 0.5f;
        v.soldier.burstCount = 3;
        v.soldier.burstPause = 1.0f;
    });
    Game game(mapWithSoldier({0.0f, 0.0f, 12.0f}), values, 3);

    int firstShot = -1, shots = 0, hits = 0;
    const int duration = seconds(20.0f);
    for (int t = 0; t < duration; ++t) {
        game.step({0u, 0.0f, 0.0f});
        const int added = countEvents(game, EventKind::EnemyShot);
        if (added > 0 && firstShot < 0) firstShot = t;
        shots += added;
        hits += countEvents(game, EventKind::PlayerDamage);
    }
    REQUIRE(firstShot >= 0);
    CHECK(firstShot >= seconds(0.5f) - 1); // not faster than reaction time
    CHECK(firstShot <= seconds(0.5f) + 20);

    // Bursts with pauses: significantly fewer shots than full auto.
    const float fullAuto = 20.0f * values->soldier.fireRate / 60.0f;
    CHECK(shots >= 20);
    CHECK(static_cast<float>(shots) < 0.5f * fullAuto);

    // Fairness: hits, but far from every shot lands.
    const float ratio = static_cast<float>(hits) / static_cast<float>(shots);
    CHECK(hits > 0);
    CHECK(ratio == doctest::Approx(values->soldier.hitClose).epsilon(0.5)); // roughly the chance for close targets
    CHECK(ratio < 0.95f);

    // HUD shows where damage comes from (soldier is at +Z, so yaw 0).
    Game again(mapWithSoldier({0.0f, 0.0f, 12.0f}), values, 3);
    for (int t = 0; t < duration && again.state().hud.damage.empty(); ++t) again.step({0u, 0.0f, 0.0f});
    REQUIRE_FALSE(again.state().hud.damage.empty());
    CHECK(std::fabs(again.state().hud.damage[0].yaw) < 0.05f);
    CHECK(again.state().hud.damageFlash > 0.5f);
}

TEST_CASE("Enemies: at long distance he hits less often") {
    const auto values = valuesWith(1, [](Values& v) {
        v.soldier.damage = 0.01f;
        v.soldier.hitClose = 0.6f;
        v.soldier.hitDistant = 0.1f;
        v.soldier.sightRange = 100.0f;
    });
    auto ratio = [&](float distance) {
        Map map = mapWithSoldier({0.0f, 0.0f, -35.0f + distance});
        map.playerSpawn = {0.0f, 0.0f, -35.0f};
        Game game(map, values, 5);
        int shots = 0, hits = 0;
        for (int t = 0; t < seconds(60.0f); ++t) {
            game.step({0u, 0.0f, 0.0f});
            shots += countEvents(game, EventKind::EnemyShot);
            hits += countEvents(game, EventKind::PlayerDamage);
        }
        REQUIRE(shots > 60);
        return static_cast<float>(hits) / static_cast<float>(shots);
    };
    const float close = ratio(10.0f), distant = ratio(55.0f);
    CHECK(close == doctest::Approx(0.6f).epsilon(0.3));
    CHECK(distant == doctest::Approx(0.1f).epsilon(0.9));
    CHECK(distant < 0.5f * close);
}

TEST_CASE("Enemies: from behind he only notices the player after being hit") {
    const auto values = valuesWith(1, [](Values& v) {
        v.assaultRifle.damage = 5.0f; // hit does not kill
        v.soldier.damage = 0.01f;
    });
    // Soldier stands at origin facing the spawn (-Z).
    Map map = mapWithSoldier({0.0f, 0.0f, 0.0f});
    map.playerSpawn = {0.0f, 0.0f, -20.0f};
    Game game(map, values, 1);
    game.teleportPlayer({0.0f, 0.0f, 20.0f}, PI); // now player stands 20 m behind him

    int shots = 0;
    for (int t = 0; t < seconds(5.0f); ++t) {
        game.step({0u, PI, 0.0f});
        shots += countEvents(game, EventKind::EnemyShot);
    }
    CHECK(shots == 0); // he noticed nothing
    const float facingBefore = game.state().soldiers[0].figure.yaw;

    // A hit in the back alerts him: he turns around and shoots back.
    const AimAngles aim = aimAt(game, CHEST);
    runTicks(game, BTN_AIM, seconds(values->assaultRifle.adsTime) + 2, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    REQUIRE(countEvents(game, EventKind::HitBody) == 1);
    for (int t = 0; t < seconds(5.0f); ++t) {
        game.step({0u, PI, 0.0f});
        shots += countEvents(game, EventKind::EnemyShot);
    }
    CHECK(shots > 0);
    CHECK(std::fabs(angleDiff(facingBefore, game.state().soldiers[0].figure.yaw)) > 2.5f);
}

TEST_CASE("Enemies: patrols his fixed path back and forth") {
    const auto values = valuesWith(1, [](Values& v) { v.soldier.walkSpeed = 2.0f; });
    Map map = buildEmptyMap();
    map.playerSpawn = {0.0f, 0.0f, -38.0f};
    map.blocks.push_back(wall({0.0f, 2.0f, -20.0f}, {80.0f, 4.0f, 1.0f})); // line-of-sight blocker to player
    map.patrols = {{{-5.0f, 0.0f, 10.0f}, {5.0f, 0.0f, 10.0f}}};
    Game game(map, values, 1);

    // 10 m at 2 m/s = 5 s. Shortly after he stands at the second point and waits.
    runTicks(game, 0, seconds(5.6f));
    CHECK(game.state().soldiers[0].figure.pos.x == doctest::Approx(5.0f).epsilon(0.02));
    CHECK(game.state().soldiers[0].figure.walkPhase > 5.0f); // legs moving
    CHECK(game.state().soldiers[0].figure.stride < 0.5f);    // now standing

    // At latest after 3 s pause and another 5 s walk he is back at the start.
    runTicks(game, 0, seconds(3.0f + 5.2f));
    CHECK(game.state().soldiers[0].figure.pos.x == doctest::Approx(-5.0f).epsilon(0.02));
    CHECK(game.state().player.health == doctest::Approx(values->player.maxHealth));
}

TEST_CASE("Player: health regenerates only after the delay") {
    const auto values = valuesWith(0, [](Values& v) {
        v.player.maxHealth = 100.0f;
        v.player.regenDelay = 4.0f;
        v.player.regenPerSec = 25.0f;
    });
    Game game(buildEmptyMap(), values, 1);
    game.damagePlayer(60.0f, {0.0f, 0.0f, 5.0f});
    CHECK(game.state().player.health == doctest::Approx(40.0f));
    CHECK(countEvents(game, EventKind::PlayerDamage) == 1);

    runTicks(game, 0, seconds(3.8f));
    CHECK(game.state().player.health == doctest::Approx(40.0f)); // no healing yet

    runTicks(game, 0, seconds(1.2f)); // 1 s after healing starts: about +25
    CHECK(game.state().player.health == doctest::Approx(65.0f).epsilon(0.05));

    // A new hit resets the delay.
    game.damagePlayer(10.0f, {0.0f, 0.0f, 5.0f});
    const float after = game.state().player.health;
    runTicks(game, 0, seconds(2.0f));
    CHECK(game.state().player.health == doctest::Approx(after));

    runTicks(game, 0, seconds(10.0f));
    CHECK(game.state().player.health == doctest::Approx(100.0f)); // never above max
}

TEST_CASE("Player: death, short pause, restart at spawn") {
    const auto values = valuesWith(0, [](Values& v) { v.player.restartAfterDeath = 3.0f; });
    const Map map = buildEmptyMap();
    Game game(map, values, 1);
    runTicks(game, BTN_FORWARD | BTN_FIRE, 60); // run away and spend ammo
    REQUIRE(game.state().weapon.ammo < values->assaultRifle.magazine);

    game.damagePlayer(500.0f, {0.0f, 0.0f, 50.0f});
    CHECK(game.state().player.dead);
    CHECK(game.state().player.health == 0.0f);
    CHECK(countEvents(game, EventKind::PlayerDeath) == 1);
    CHECK(game.state().player.restartRemaining == doctest::Approx(3.0f));

    runTicks(game, 0, seconds(2.8f));
    CHECK(game.state().player.dead); // still in the pause

    int restarts = 0;
    for (int t = 0; t < seconds(0.4f); ++t) {
        game.step({0u, 0.0f, 0.0f});
        restarts += countEvents(game, EventKind::Restart);
    }
    CHECK(restarts == 1);
    CHECK_FALSE(game.state().player.dead);
    CHECK(game.state().player.health == doctest::Approx(values->player.maxHealth));
    CHECK(length(game.state().player.pos - map.playerSpawn) < 0.05f);
    CHECK(game.state().weapon.ammo == values->assaultRifle.magazine);
}

TEST_CASE("Game: replaying the same recording twice produces the exact same state") {
    const auto values = loadTestValues();
    const Recording rec = generateTestRecording(2026, 2400, "game"); // 40 seconds bot

    auto playBack = [&](const Recording& r, std::uint64_t seed, WorldState* end = nullptr) {
        World world(Scene::Game, seed, values);
        for (std::size_t t = 0; t < r.ticks.size(); ++t) world.step(r.forTick(t));
        if (end) *end = world.state();
        return world.checksum();
    };

    WorldState end;
    const std::uint64_t first = playBack(rec, 1, &end);
    CHECK(playBack(rec, 1) == first);

    // The bot actually played: walked and shot (including across Burst/Semi fire modes).
    CHECK(end.game.weapon.shotNumber > 20);
    CHECK(length(end.game.player.pos - buildTestMap().playerSpawn) > 3.0f);

    // Counter-checks: different inputs or different seed produce a different state.
    CHECK(playBack(generateTestRecording(2027, 2400, "game"), 1) != first);
    CHECK(playBack(rec, 2) != first);
}

TEST_CASE("Game: combat bot scores kills, and its run is exactly repeatable") {
    // Fixed combat values so the test does not depend on config tuning.
    Values v = *loadTestValues();
    v.assaultRifle.damage = 34.0f;
    v.soldier.health = 100.0f;
    v.soldier.damage = 6.0f;
    v.soldier.respawnDelay = 4.0f;
    const auto values = std::make_shared<const Values>(v);

    const Recording rec = generateCombatRecording(values, 7, 3600); // 60 seconds
    CHECK(rec == generateCombatRecording(values, 7, 3600));        // same seed, same recording
    CHECK_FALSE(rec == generateCombatRecording(values, 8, 3600));

    struct Result {
        std::uint64_t checksum = 0;
        int kills = 0, shots = 0, hits = 0, damageTaken = 0, maxCorpses = 0;
    };
    auto playBack = [&]() {
        World world(Scene::Game, rec.seed, values);
        Result r;
        for (std::size_t t = 0; t < rec.ticks.size(); ++t) {
            world.step(rec.forTick(t));
            int corpses = 0;
            for (const SoldierState& soldier : world.state().game.soldiers) corpses += soldier.corpse ? 1 : 0;
            r.maxCorpses = std::max(r.maxCorpses, corpses);
            for (const Event& event : world.events()) {
                if (event.kind == EventKind::HitBody || event.kind == EventKind::HitHead) ++r.hits;
                if (event.kind == EventKind::PlayerDamage) ++r.damageTaken;
            }
        }
        r.checksum = world.checksum();
        r.kills = world.state().game.hud.kills;
        r.shots = world.state().game.weapon.shotNumber;
        return r;
    };

    const Result first = playBack();
    CHECK(first.shots > 50);
    CHECK(first.hits > 10);
    CHECK(first.kills >= 2);           // there were kills ...
    CHECK(first.maxCorpses >= 1);      // ... and fallen bodies
    CHECK(first.damageTaken > 0);      // enemies shot back

    // Second run: identical down to the last number, including ragdoll physics.
    const Result second = playBack();
    CHECK(second.checksum == first.checksum);
    CHECK(second.kills == first.kills);
    CHECK(second.hits == first.hits);
}

TEST_CASE("Game: soldiers never stand on top of each other, even after respawning") {
    Values v = *loadTestValues();
    v.assaultRifle.damage = 60.0f; // many kills so someone respawns often
    v.soldier.count = 6;           // testmap has this many patrol paths
    v.soldier.respawnDelay = 2.0f;
    v.soldier.damage = 1.0f;
    const auto values = std::make_shared<const Values>(v);
    const Recording rec = generateCombatRecording(values, 3, 5400); // 90 seconds

    World world(Scene::Game, rec.seed, values);
    float minDist = 1.0e9f;
    for (std::size_t t = 0; t < rec.ticks.size(); ++t) {
        world.step(rec.forTick(t));
        const std::vector<SoldierState>& soldiers = world.state().game.soldiers;
        for (std::size_t a = 0; a < soldiers.size(); ++a) {
            for (std::size_t b = a + 1; b < soldiers.size(); ++b) {
                if (!soldiers[a].alive || !soldiers[b].alive) continue;
                minDist = std::min(minDist, length(soldiers[a].figure.pos - soldiers[b].figure.pos));
            }
        }
    }
    CHECK(world.state().game.hud.kills >= 5); // many actually respawned
    CHECK(minDist > 0.8f);
}

TEST_CASE("Game: interpolated state at t = 1 is exactly the new tick") {
    const auto values = loadTestValues();
    World world(Scene::Game, 1, values);
    const Recording rec = generateTestRecording(4, 300, "spiel");
    WorldState prev;
    for (std::size_t t = 0; t < rec.ticks.size(); ++t) {
        prev = world.state();
        world.step(rec.forTick(t));
    }
    const WorldState curr = world.state();
    const WorldState end = mix(prev, curr, 1.0f);
    CHECK(end.game.player.pos.x == curr.game.player.pos.x);
    CHECK(end.game.player.pos.z == curr.game.player.pos.z);
    CHECK(end.game.player.recoilPitch == curr.game.player.recoilPitch);
    CHECK(end.game.view.bobPhase == curr.game.view.bobPhase);

    const WorldState half = mix(prev, curr, 0.5f);
    CHECK(half.game.player.pos.z ==
          doctest::Approx(0.5f * (prev.game.player.pos.z + curr.game.player.pos.z)));
}
