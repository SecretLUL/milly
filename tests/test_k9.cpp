// Automated unit tests for K9 Dogs:
//   1. EnemyType::K9 (config, Wave 3+ spawning, compact quadruped hitboxes, fast zigzag + lunge/bite, audio events)
//   2. KillstreakKind::K9Unit (12 kills, level 28 unlock, 3 friendly dogs for 30 s, autonomous pathfinding & biting,
//      boss DPS, damageable/killable by enemies, Milly killstreak rule: 0 streak progress & 0 activation XP,
//      expiry, determinism, and Co-op PacketSnapshot / PacketFieldKsWorld sync).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/figures.h"
#include "core/game.h"
#include "core/net.h"
#include "core/progress.h"

#include <cmath>

using namespace milly;
using namespace test_helpers;

namespace {

Map openWaveMapK9() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

void measurePoseBounds(const FigurePose& pose, float* minY, float* maxY, float* maxHeadY) {
    *minY = 1.0e9f;
    *maxY = -1.0e9f;
    *maxHeadY = -1.0e9f;
    const Vec3 corners[8] = {
        {-0.5f, -0.5f, -0.5f}, {+0.5f, -0.5f, -0.5f}, {-0.5f, +0.5f, -0.5f}, {+0.5f, +0.5f, -0.5f},
        {-0.5f, -0.5f, +0.5f}, {+0.5f, -0.5f, +0.5f}, {-0.5f, +0.5f, +0.5f}, {+0.5f, +0.5f, +0.5f},
    };
    for (const FigurePart& part : pose) {
        if (part.kind == BodyPartKind::Weapon || part.kind == BodyPartKind::Helmet) continue;
        for (const Vec3& c : corners) {
            const Vec3 p = transformPoint(part.world, c);
            *minY = std::min(*minY, p.y);
            *maxY = std::max(*maxY, p.y);
            if (part.kind == BodyPartKind::Head) *maxHeadY = std::max(*maxHeadY, p.y);
        }
    }
}

} // namespace

TEST_CASE("Enemy K9: config values, metadata, and compact low quadruped hitboxes") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    CHECK(static_cast<int>(EnemyType::K9) == 13);
    CHECK(ENEMY_TYPE_COUNT == 14);
    CHECK(isQuadrupedEnemy(EnemyType::K9));
    CHECK_FALSE(isQuadrupedEnemy(EnemyType::Soldier));
    CHECK(isSpecialistEnemy(EnemyType::K9));
    CHECK_FALSE(isBossEnemy(EnemyType::K9));
    CHECK_FALSE(isHeavyArmored(EnemyType::K9));
    CHECK(std::string(enemyTypeName(EnemyType::K9)) == "K9 Dog");

    // Approved Enemy K9 tuning from config/enemies.toml & config/waves.toml
    CHECK(values->k9.health == doctest::Approx(60.0f));
    CHECK(values->k9.runSpeed >= 8.5f);
    CHECK(values->k9.runSpeed <= 9.5f);
    CHECK(values->k9.biteDamage == doctest::Approx(40.0f));
    CHECK(values->waves.k9FromWave == 3);
    CHECK(values->waves.k9Every >= 1);
    CHECK(values->waves.k9Max >= 1);

    // Quadruped hitbox must be compact & low-profile (< 0.90 m tall vs humanoid ~1.75 m).
    Figure k9{};
    k9.pos = {0.0f, 0.0f, 0.0f};
    k9.yaw = 0.0f;
    k9.quadruped = true;
    k9.stride = 1.0f;
    Figure human{};
    human.pos = {0.0f, 0.0f, 0.0f};
    human.quadruped = false;

    float k9Min = 0, k9Max = 0, k9HeadMax = 0;
    float huMin = 0, huMax = 0, huHeadMax = 0;
    measurePoseBounds(computePose(k9), &k9Min, &k9Max, &k9HeadMax);
    measurePoseBounds(computePose(human), &huMin, &huMax, &huHeadMax);

    CHECK(k9Max < 0.90f);
    CHECK(k9HeadMax < 0.85f);
    CHECK(huMax > 1.65f);

    // Ray at humanoid chest height (y = 1.25 m) MUST miss the low K9 hitbox, while ray at y = 0.50 m hits!
    const FigurePose k9Pose = computePose(k9);
    bool highHit = false;
    bool lowHit = false;
    bool headHit = false;
    for (const FigurePart& part : k9Pose) {
        if (part.kind == BodyPartKind::Weapon || part.kind == BodyPartKind::Helmet) continue;
        if (rayHitsBox({0.0f, 1.25f, 5.0f}, {0.0f, 0.0f, -1.0f}, part.world) >= 0.0f) highHit = true;
        if (rayHitsBox({0.0f, 0.48f, 5.0f}, {0.0f, 0.0f, -1.0f}, part.world) >= 0.0f) lowHit = true;
        if (part.kind == BodyPartKind::Head &&
            rayHitsBox({0.0f, 0.65f, 5.0f}, {0.0f, 0.0f, -1.0f}, part.world) >= 0.0f) {
            headHit = true;
        }
    }
    CHECK_FALSE(highHit);
    CHECK(lowHit);
    CHECK(headHit);
}

TEST_CASE("Enemy K9: spawns from Wave 3+ (not Wave 1-2), barks, lunges, and bites for ~40 HP") {
    const auto values = loadTestValues();
    Game game(openWaveMapK9(), values, 42);

    // Wave 1 & Wave 2: no Enemy K9s should appear.
    for (int w = 1; w <= 2; ++w) {
        game.jumpToWave(w);
        runTicks(game, 0, seconds(8.0f));
        for (const SoldierState& s : game.state().soldiers) {
            if (s.alive) CHECK(s.type != EnemyType::K9);
        }
    }

    // Wave 3: Enemy K9s are part of the wave pool and spawn cleanly.
    game.jumpToWave(3);
    bool sawK9InWave3 = false;
    for (int step = 0; step < 30 && !sawK9InWave3; ++step) {
        runTicks(game, 0, seconds(1.0f));
        for (const SoldierState& s : game.state().soldiers) {
            if (s.alive && s.type == EnemyType::K9) {
                sawK9InWave3 = true;
                CHECK(s.figure.quadruped);
                CHECK(s.maxHealth == doctest::Approx(values->k9.health));
                break;
            }
        }
    }
    CHECK(sawK9InWave3);

    // Direct combat check: spawned Enemy K9 barks, sprints toward player, lunges and bites for ~40 HP.
    Game duel(openWaveMapK9(), values, 77);
    duel.stopWaves();
    duel.removeAllEnemies();
    const Vec3 pPos = duel.state().player.pos;
    // Strip armor so HP delta directly reflects biteDamage.
    duel.mutableState().player.armor = 0.0f;
    duel.mutableState().player.health = 100.0f;
    duel.mutableState().player.healthMax = 100.0f;

    const int k9Idx = duel.spawnEnemy(EnemyType::K9, pPos + Vec3{0.0f, 0.0f, 8.5f}, PI);
    REQUIRE(k9Idx >= 0);
    bool sawBark = false;
    bool sawBite = false;
    float minHp = 100.0f;
    for (int t = 0; t < seconds(5.0f); ++t) {
        Input in{};
        in.yaw = 0.0f;
        duel.step(in);
        for (const Event& ev : duel.events()) {
            if (ev.kind == EventKind::K9Bark) sawBark = true;
            if (ev.kind == EventKind::K9Bite && ev.value == 0) sawBite = true;
        }
        minHp = std::min(minHp, duel.state().player.health);
        if (sawBark && sawBite && minHp <= 65.0f) break;
    }
    CHECK(sawBark);
    CHECK(sawBite);
    CHECK(minHp <= 65.0f); // 100 - 40 = 60 HP (or less after second bite)
}

TEST_CASE("K9 Unit killstreak: config, 12 kills, level 28 unlock, spawns 3 friendly dogs for 30 s") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    CHECK(static_cast<int>(KillstreakKind::K9Unit) == 8);
    CHECK(KILLSTREAK_COUNT == 9);
    CHECK(std::string(killstreakId(KillstreakKind::K9Unit)) == "k9");
    CHECK(killstreakFromId("k9") == KillstreakKind::K9Unit);
    CHECK(killstreakKills(values->killstreaks, KillstreakKind::K9Unit) == 12);
    CHECK(values->killstreaks.k9.count == 3);
    CHECK(values->killstreaks.k9.duration == doctest::Approx(30.0f));
    CHECK(values->killstreaks.k9.hp == doctest::Approx(140.0f));
    CHECK(values->killstreaks.k9.biteDamage >= 120.0f);
    CHECK(values->progress.killstreakUnlockLevel[static_cast<std::size_t>(KillstreakKind::K9Unit)] == 28);

    // Loadout serialization roundtrip with K9Unit equipped.
    Loadout lo;
    lo.killstreaks = {KillstreakKind::Uav, KillstreakKind::K9Unit, KillstreakKind::Overdrive};
    const std::string serialized = toText(lo);
    CHECK(serialized.find("k9") != std::string::npos);
    CHECK(loadoutFromText(serialized).killstreaks == lo.killstreaks);

    // Activation spawns 3 friendly K9 dogs, emits deploy whistle+bark, grants 0 XP.
    Game game(openWaveMapK9(), values, 99);
    game.setLoadout(lo);
    game.stopWaves();
    game.removeAllEnemies();
    game.grantAllKillstreaks();

    const int xpBefore = game.state().hud.xpTotal;
    bool sawDeployBark = false;
    {
        game.step(Input{});
        Input in{};
        in.buttons = BTN_STREAK_2; // slot 1 = K9Unit
        game.step(in);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::K9Bark && ev.value == 1) sawDeployBark = true;
        }
    }
    CHECK(sawDeployBark);
    CHECK(game.state().hud.xpTotal == xpBefore); // activating grants 0 XP
    REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);
    for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
        CHECK(dog.owner == 0);
        CHECK(dog.health == doctest::Approx(140.0f));
        CHECK(dog.remaining > 29.0f);
        CHECK(dog.remaining <= 30.0f);
    }

    // Dogs expire cleanly after 30 s.
    runTicks(game, 0, seconds(31.0f));
    CHECK(game.state().fieldKs.k9.dogs.empty());
}

TEST_CASE("K9 Unit killstreak: hunts & bites enemies, obeys Milly killstreak rule, and takes damage from enemies") {
    const auto values = loadTestValues();
    Loadout lo;
    lo.killstreaks = {KillstreakKind::K9Unit, KillstreakKind::Uav, KillstreakKind::Overdrive};

    Game game(openWaveMapK9(), values, 123);
    game.setLoadout(lo);
    game.stopWaves();
    game.removeAllEnemies();
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);

    const Vec3 pPos = game.state().player.pos;
    // Place 2 regular soldiers nearby so friendly K9s hunt and kill them.
    const int e0 = game.spawnEnemy(EnemyType::Soldier, pPos + Vec3{-2.0f, 0.0f, 7.0f}, PI);
    const int e1 = game.spawnEnemy(EnemyType::Soldier, pPos + Vec3{+2.0f, 0.0f, 7.0f}, PI);
    REQUIRE(e0 >= 0);
    REQUIRE(e1 >= 0);

    game.grantAllKillstreaks();
    const int streakBefore = game.state().player.killstreak;
    const int killsBefore = game.state().hud.kills;
    {
        game.step(Input{});
        Input in{};
        in.buttons = BTN_STREAK_1; // slot 0 = K9Unit
        game.step(in);
    }
    REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);

    bool sawFriendlyBite = false;
    for (int t = 0; t < seconds(6.0f); ++t) {
        game.step(Input{});
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::K9Bite && ev.value == 1) sawFriendlyBite = true;
        }
        if (game.livingSoldiers() == 0) break;
    }
    CHECK(sawFriendlyBite);
    CHECK(game.livingSoldiers() == 0);
    CHECK(game.state().hud.kills == killsBefore + 2);
    // Milly killstreak rule: friendly K9 kills MUST NOT advance player.killstreak!
    CHECK(game.state().player.killstreak == streakBefore);

    // Friendly K9s also deal heavy DPS to bosses (e.g. Juggernaut) and can be damaged/killed by enemies!
    Game bossFight(openWaveMapK9(), values, 321);
    bossFight.setLoadout(lo);
    bossFight.stopWaves();
    bossFight.removeAllEnemies();
    bossFight.setInvulnerable(true);
    const Vec3 bp = bossFight.state().player.pos;
    const int juggIdx = bossFight.spawnEnemy(EnemyType::Juggernaut, bp + Vec3{0.0f, 0.0f, 9.0f}, PI);
    REQUIRE(juggIdx >= 0);
    const float juggStartHp = bossFight.state().soldiers[static_cast<std::size_t>(juggIdx)].health;
    bossFight.grantAllKillstreaks();
    {
        bossFight.step(Input{});
        Input in{};
        in.buttons = BTN_STREAK_1;
        bossFight.step(in);
    }
    REQUIRE(bossFight.state().fieldKs.k9.dogs.size() == 3);

    bool dogDamaged = false;
    for (int t = 0; t < seconds(6.0f); ++t) {
        bossFight.step(Input{});
        for (const FriendlyK9& dog : bossFight.state().fieldKs.k9.dogs) {
            if (dog.health < dog.healthMax - 0.1f) dogDamaged = true;
        }
        if (bossFight.state().fieldKs.k9.dogs.size() < 3) dogDamaged = true;
    }
    const SoldierState& juggAfter = bossFight.state().soldiers[static_cast<std::size_t>(juggIdx)];
    CHECK((!juggAfter.alive || juggAfter.health < juggStartHp - 300.0f));
    CHECK(dogDamaged);
}

TEST_CASE("K9 Dogs: determinism and Co-op network packet roundtrip (Enemy K9 + Friendly K9)") {
    const auto values = loadTestValues();
    Loadout lo;
    lo.killstreaks = {KillstreakKind::K9Unit, KillstreakKind::Uav, KillstreakKind::Overdrive};

    // Determinism check: two identical simulations with both Enemy K9 and Friendly K9 produce identical checksums.
    auto runSim = [&]() {
        Game g(openWaveMapK9(), values, 555);
        g.setLoadout(lo);
        g.stopWaves();
        g.removeAllEnemies();
        g.setInvulnerable(true);
        const Vec3 p = g.state().player.pos;
        g.spawnEnemy(EnemyType::K9, p + Vec3{-3.0f, 0.0f, 10.0f}, PI);
        g.spawnEnemy(EnemyType::K9, p + Vec3{+3.0f, 0.0f, 10.0f}, PI);
        g.grantAllKillstreaks();
        g.step(Input{});
        Input act{};
        act.buttons = BTN_STREAK_1;
        g.step(act);
        runTicks(g, 0, seconds(3.0f));
        return g.checksum();
    };
    CHECK(runSim() == runSim());

    // Network roundtrip: Enemy K9 in PacketSnapshot + MAX_FRIENDLY_K9 in PacketFieldKsWorld under MTU.
    PacketSnapshot snap;
    snap.serverTick = 1234;
    snap.hasFieldKs = true;
    decltype(snap.enemies)::value_type ne{};
    ne.index = 7;
    ne.state.alive = true;
    ne.state.type = EnemyType::K9;
    ne.state.figure.pos = {4.5f, 0.0f, -6.25f};
    ne.state.figure.yaw = 1.25f;
    ne.state.figure.quadruped = true;
    ne.state.health = 45.0f;
    snap.enemies.push_back(ne);
    const auto snapRaw = packSnapshot(snap);
    CHECK(snapRaw.size() < NET_MTU_BUDGET_BYTES);
    PacketSnapshot snapOut;
    REQUIRE(unpackSnapshot(snapRaw.data(), snapRaw.size(), snapOut));
    REQUIRE(snapOut.enemies.size() == 1);
    CHECK(snapOut.enemies[0].state.type == EnemyType::K9);
    CHECK(snapOut.enemies[0].state.figure.quadruped);
    CHECK(snapOut.enemies[0].state.health == doctest::Approx(45.0f).epsilon(0.15f));

    PacketFieldKsWorld fk;
    fk.serverTick = 1234;
    for (std::size_t i = 0; i < MAX_FRIENDLY_K9; ++i) {
        FriendlyK9 dog;
        dog.id = static_cast<std::uint16_t>(10 + i);
        dog.owner = static_cast<std::int8_t>(i % 4);
        dog.pos = {static_cast<float>(i) * 1.5f, 0.0f, -3.0f};
        dog.yaw = 0.8f;
        dog.walkPhase = 1.5f;
        dog.stride = 0.8f;
        dog.biteRatio = 0.5f;
        dog.health = 112.5f;
        dog.healthMax = 140.0f;
        dog.remaining = 22.5f;
        dog.targetEnemy = 3;
        fk.world.k9.dogs.push_back(dog);
    }
    const auto fkRaw = packFieldKsWorld(fk);
    CHECK(fkRaw.size() < NET_MTU_BUDGET_BYTES);
    PacketFieldKsWorld fkOut;
    REQUIRE(unpackFieldKsWorld(fkRaw.data(), fkRaw.size(), fkOut));
    REQUIRE(fkOut.world.k9.dogs.size() == MAX_FRIENDLY_K9);
    CHECK(fkOut.world.k9.dogs[0].id == 10);
    CHECK(fkOut.world.k9.dogs[0].health == doctest::Approx(112.5f).epsilon(0.2f));
    CHECK(fkOut.world.k9.dogs[0].remaining == doctest::Approx(22.5f).epsilon(0.3f));
    CHECK(fkOut.world.k9.dogs[0].targetEnemy == 3);
}

TEST_CASE("K9 + New Equipment: Cryo slows K9, EMP stuns K9, and Throwing Knife 1-hit kills K9") {
    const auto values = loadTestValues();
    const Map map = openWaveMapK9();

    // 1. Cryo Grenade chills & slows Enemy K9 cleanly.
    {
        Loadout lo;
        lo.tactical = TacticalKind::Cryo;
        Game g(map, values, 1, lo);
        g.setWavesPaused(true);
        g.setEnemiesStandStill(true);
        g.removeAllEnemies();
        g.setInvulnerable(true);
        const Vec3 p = g.state().player.pos;
        const int idx = g.spawnEnemy(EnemyType::K9, p + Vec3{0.0f, 0.0f, 5.5f}, PI);
        REQUIRE(idx >= 0);
        g.step(Input{});
        g.step({BTN_TACTICAL, 0.0f, -0.25f});
        runTicks(g, 0, seconds(2.5f), 0.0f, -0.25f);
        REQUIRE(g.state().soldiers.size() == 1);
        CHECK(g.state().soldiers[0].cryoSlow > 0.5f);
    }

    // 2. EMP Grenade stuns & disrupts Enemy K9 cleanly.
    {
        Loadout lo;
        lo.tactical = TacticalKind::Emp;
        Game g(map, values, 1, lo);
        g.setWavesPaused(true);
        g.setEnemiesStandStill(true);
        g.removeAllEnemies();
        g.setInvulnerable(true);
        const Vec3 p = g.state().player.pos;
        const int idx = g.spawnEnemy(EnemyType::K9, p + Vec3{0.0f, 0.0f, 5.5f}, PI);
        REQUIRE(idx >= 0);
        g.step(Input{});
        g.step({BTN_TACTICAL, 0.0f, -0.25f});
        runTicks(g, 0, seconds(2.5f), 0.0f, -0.25f);
        REQUIRE(g.state().soldiers.size() == 1);
        CHECK(g.state().soldiers[0].empDisrupted > 0.5f);
        CHECK(g.state().soldiers[0].staggered);
    }

    // 3. Throwing Knife 1-hit kills Enemy K9 (low quadruped hitbox).
    {
        Loadout lo;
        lo.lethal = LethalKind::ThrowingKnife;
        Game g(map, values, 1, lo);
        g.setWavesPaused(true);
        g.setEnemiesStandStill(true);
        g.removeAllEnemies();
        g.setInvulnerable(true);
        const Vec3 p = g.state().player.pos;
        const Vec3 k9Pos = p + Vec3{0.0f, 0.0f, 5.0f};
        const int idx = g.spawnEnemy(EnemyType::K9, k9Pos, PI);
        REQUIRE(idx >= 0);
        g.step(Input{});
        const AimAngles aim = aimAt(g, k9Pos + Vec3{0.0f, 0.45f, 0.0f});
        g.step({BTN_GRENADE, aim.yaw, aim.pitch});
        runTicks(g, 0, seconds(1.0f), aim.yaw, aim.pitch);
        REQUIRE(g.state().soldiers.size() == 1);
        CHECK_FALSE(g.state().soldiers[0].alive);
    }
}

TEST_CASE("K9 Unit killstreak: descends and climbs office building stairs without running into walls") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);
    Loadout lo;
    lo.killstreaks = {KillstreakKind::K9Unit, KillstreakKind::Uav, KillstreakKind::Overdrive};

    // 1. Activated on office 1st floor (y = 3.5 m): dogs descend stairs to ground floor (y = 0 m)
    //    and kill enemies both directly below inside the office and outside in the yard.
    {
        Game game(buildIndustrialMap(), values, 401, lo);
        game.stopWaves();
        game.removeAllEnemies();
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.teleportPlayer({-37.0f, 3.5f, -17.0f}, 0.0f);

        const int eYard = game.spawnEnemy(EnemyType::Soldier, {-22.0f, 0.0f, -16.0f}, PI);
        const int eGroundOffice = game.spawnEnemy(EnemyType::Soldier, {-37.0f, 0.0f, -15.0f}, PI);
        REQUIRE(eYard >= 0);
        REQUIRE(eGroundOffice >= 0);

        game.grantAllKillstreaks();
        game.step(Input{});
        Input act{};
        act.buttons = BTN_STREAK_1;
        game.step(act);

        REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y >= 3.0f);
        }

        float minDogY = 10.0f;
        for (int t = 0; t < seconds(12.0f); ++t) {
            game.step(Input{});
            for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
                minDogY = std::min(minDogY, dog.pos.y);
            }
            if (game.livingSoldiers() == 0 && minDogY < 0.5f) break;
        }
        CHECK(minDogY < 0.5f);
        CHECK(game.livingSoldiers() == 0);
    }

    // 2. Activated on office roof (y = 7.0 m): dogs descend two flights of stairs to the yard (y = 0 m).
    {
        Game game(buildIndustrialMap(), values, 402, lo);
        game.stopWaves();
        game.removeAllEnemies();
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.teleportPlayer({-46.0f, 7.0f, -16.0f}, 0.0f);

        const int eYard = game.spawnEnemy(EnemyType::Soldier, {-22.0f, 0.0f, -16.0f}, PI);
        REQUIRE(eYard >= 0);

        game.grantAllKillstreaks();
        game.step(Input{});
        Input act{};
        act.buttons = BTN_STREAK_1;
        game.step(act);

        REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y >= 6.5f);
        }

        float minDogY = 10.0f;
        for (int t = 0; t < seconds(16.0f); ++t) {
            game.step(Input{});
            for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
                minDogY = std::min(minDogY, dog.pos.y);
            }
            if (game.livingSoldiers() == 0 && minDogY < 0.5f) break;
        }
        CHECK(minDogY < 0.5f);
        CHECK(game.livingSoldiers() == 0);
    }

    // 3. Activated downstairs: dogs climb stairs to hunt an upstairs enemy, then escort owner back downstairs.
    {
        Game game(buildIndustrialMap(), values, 403, lo);
        game.stopWaves();
        game.removeAllEnemies();
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.teleportPlayer({-24.0f, 0.0f, -19.0f}, 0.0f);

        const int eUpstairs = game.spawnEnemy(EnemyType::Soldier, {-37.0f, 3.5f, -17.0f}, PI);
        REQUIRE(eUpstairs >= 0);

        game.grantAllKillstreaks();
        game.step(Input{});
        Input act{};
        act.buttons = BTN_STREAK_1;
        game.step(act);
        REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);

        float maxDogY = 0.0f;
        for (int t = 0; t < seconds(12.0f); ++t) {
            game.step(Input{});
            for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
                maxDogY = std::max(maxDogY, dog.pos.y);
            }
            if (game.livingSoldiers() == 0 && maxDogY >= 3.0f) break;
        }
        CHECK(maxDogY >= 3.0f);
        CHECK(game.livingSoldiers() == 0);

        // No enemies left: owner stands downstairs, so dogs descend stairs to rejoin escort formation.
        runTicks(game, 0, seconds(10.0f));
        REQUIRE_FALSE(game.state().fieldKs.k9.dogs.empty());
        bool anyDescended = false;
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            if (dog.pos.y < 0.5f) anyDescended = true;
        }
        CHECK(anyDescended);
    }
}

TEST_CASE("K9 Unit killstreak: jumps down from warehouse roof, trusses, and elevated off-navmesh perches") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);
    Loadout lo;
    lo.killstreaks = {KillstreakKind::K9Unit, KillstreakKind::Uav, KillstreakKind::Overdrive};

    // 1. Activated on warehouse (Main Hall) 9 m south roof wall: dogs jump down in a smooth arc,
    //    land on the ground/navmesh, and kill enemies outside in the yard and inside the hall.
    auto runWarehouseRoof = [&](std::uint32_t seed) {
        Game game(buildIndustrialMap(), values, seed, lo);
        game.stopWaves();
        game.removeAllEnemies();
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.teleportPlayer({-6.0f, 9.0f, -15.0f}, 0.0f);

        const int eYard = game.spawnEnemy(EnemyType::Soldier, {-6.0f, 0.0f, -4.0f}, PI);
        const int eHall = game.spawnEnemy(EnemyType::Soldier, {-6.0f, 0.0f, -21.0f}, 0.0f);
        REQUIRE(eYard >= 0);
        REQUIRE(eHall >= 0);

        game.grantAllKillstreaks();
        game.step(Input{});
        Input act{};
        act.buttons = BTN_STREAK_1;
        game.step(act);

        REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y >= 8.5f);
        }

        bool sawMidAirArc = false;
        float minDogY = 12.0f;
        for (int t = 0; t < seconds(10.0f); ++t) {
            game.step(Input{});
            bool allDown = !game.state().fieldKs.k9.dogs.empty();
            for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
                if (dog.pos.y > 1.5f && dog.pos.y < 7.5f) sawMidAirArc = true;
                minDogY = std::min(minDogY, dog.pos.y);
                if (dog.pos.y >= 1.0f) allDown = false;
            }
            if (game.livingSoldiers() == 0 && allDown) break;
        }
        CHECK(sawMidAirArc);
        CHECK(minDogY < 0.5f);
        CHECK(game.livingSoldiers() == 0);
        // Verify all surviving dogs actually left the 9 m roof (none stayed stuck upstairs).
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y < 1.0f);
        }
        return game.checksum();
    };
    // Deterministic across identical runs.
    CHECK(runWarehouseRoof(501) == runWarehouseRoof(501));

    // 2. Activated on warehouse 9 m steel roof truss: dogs jump down onto the hall floor and engage enemy.
    {
        Game game(buildIndustrialMap(), values, 502, lo);
        game.stopWaves();
        game.removeAllEnemies();
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.teleportPlayer({-12.0f, 9.0f, -28.0f}, 0.0f);

        const int eHall = game.spawnEnemy(EnemyType::Soldier, {-8.0f, 0.0f, -20.0f}, PI);
        REQUIRE(eHall >= 0);

        game.grantAllKillstreaks();
        game.step(Input{});
        Input act{};
        act.buttons = BTN_STREAK_1;
        game.step(act);

        REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y >= 8.5f);
        }

        float minDogY = 12.0f;
        for (int t = 0; t < seconds(10.0f); ++t) {
            game.step(Input{});
            bool allDown = !game.state().fieldKs.k9.dogs.empty();
            for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
                minDogY = std::min(minDogY, dog.pos.y);
                if (dog.pos.y >= 1.0f) allDown = false;
            }
            if (game.livingSoldiers() == 0 && allDown) break;
        }
        CHECK(minDogY < 0.5f);
        CHECK(game.livingSoldiers() == 0);
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y < 1.0f);
        }
    }

    // 3. Activated on a 2-high container roof without stairs (y = 5.2 m): dogs run to the roof edge,
    //    jump down cleanly, and eliminate the enemy below.
    {
        Game game(buildIndustrialMap(), values, 503, lo);
        game.stopWaves();
        game.removeAllEnemies();
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.teleportPlayer({46.7f, 5.2f, -17.0f}, 0.0f);

        const int eGround = game.spawnEnemy(EnemyType::Soldier, {46.7f, 0.0f, -11.5f}, PI);
        REQUIRE(eGround >= 0);

        game.grantAllKillstreaks();
        game.step(Input{});
        Input act{};
        act.buttons = BTN_STREAK_1;
        game.step(act);

        REQUIRE(game.state().fieldKs.k9.dogs.size() == 3);
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y >= 4.8f);
        }

        float minDogY = 12.0f;
        for (int t = 0; t < seconds(10.0f); ++t) {
            game.step(Input{});
            bool allDown = !game.state().fieldKs.k9.dogs.empty();
            for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
                minDogY = std::min(minDogY, dog.pos.y);
                if (dog.pos.y >= 1.0f) allDown = false;
            }
            if (game.livingSoldiers() == 0 && allDown) break;
        }
        CHECK(minDogY < 0.5f);
        CHECK(game.livingSoldiers() == 0);
        for (const FriendlyK9& dog : game.state().fieldKs.k9.dogs) {
            CHECK(dog.pos.y < 1.0f);
        }
    }
}
