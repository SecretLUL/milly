// Group "geschuetz" (Wave 2, 29.11.2026): Tests for Player Sentry Turret and Hunter Drones.
// This file belongs to group "geschuetz". Tested in the game core (offline, co-op core)
// and live over the network (local CoopServer on 127.0.0.1:27973 + NetClient).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/net_bytes.h"

#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map openWaveMapTurret() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

Loadout loadoutTurret() {
    Loadout lo;
    lo.killstreaks = {KillstreakKind::PlayerSentry, KillstreakKind::HunterDrones, KillstreakKind::Uav};
    return lo;
}

// Readies a killstreak slot (test setup only; earning rules are tested in test_killstreaks_use.cpp).
void makeReady(Game& game, int slot) {
    game.mutableState().player.streakReadyMask =
        static_cast<std::uint8_t>(game.state().player.streakReadyMask | (1u << slot));
}

void pressKey(Game& game, std::uint32_t key, float yaw = 0.0f) {
    game.step({0u, yaw, 0.0f});
    game.step({key, yaw, 0.0f});
}

// Ammar (29.11.2026): Turret uses 2-step placement mode (killstreak key -> preview -> [LMB] deploy).
void deploySentryTest(Game& game, float yaw = 0.0f) {
    pressKey(game, BTN_STREAK_1, yaw);
    pressKey(game, BTN_FIRE, yaw);
}

int countEv(const Game& game, EventKind kind, int value = -9999) {
    int n = 0;
    for (const Event& e : game.events()) n += (e.kind == kind && (value == -9999 || e.value == value)) ? 1 : 0;
    return n;
}

int killstreakKillsCount(const Game& game) {
    int n = 0;
    for (const ProgressEvent& fe : game.progressEvents()) {
        if (fe.kind == ProgressEvent::Kind::Kill && fe.source == KillSource::Killstreak) ++n;
    }
    return n;
}

void blindEnemy(Game& game, int index) {
    game.mutableState().soldiers[static_cast<std::size_t>(index)].blinded = 1000.0f;
}

// A spot roughly `distance` m from the turret that it has clear line of sight to (Industrial Site has cover in the yard).
Vec3 freeTargetSpot(Game& game, const PlayerSentry& se, float distance) {
    const Vec3 m = se.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f};
    for (int i = 0; i < 24; ++i) {
        const float w = se.yaw + static_cast<float>((i % 2 == 0) ? i / 2 : -(i + 1) / 2) * 0.2618f;
        for (float d : {distance, distance * 0.7f, distance * 1.3f}) {
            const Vec3 p = se.pos + Vec3{std::sin(w) * d, 0.0f, std::cos(w) * d};
            const RayHit ground = game.physics().raycast(p + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 1.6f);
            if (!ground.hit || std::fabs(ground.pos.y - se.pos.y) > 0.3f) continue;
            const Vec3 r = ground.pos + Vec3{0.0f, 1.15f, 0.0f} - m;
            if (game.physics().raycast(m, normalized(r), length(r)).hit) continue;
            if (!game.physics().characterFits(ground.pos, false)) continue;
            return ground.pos;
        }
    }
    return se.pos + Vec3{0.0f, 0.0f, -distance};
}

Block wallBlock(Vec3 center, Vec3 size) {
    Block b = wall(center, size);
    b.kind = BlockKind::Wall;
    return b;
}

} // namespace

TEST_CASE("KS Turret: IDs, values, and net block of Sentry and Hunter Drones") {
    CHECK(killstreakFromId(killstreakId(KillstreakKind::PlayerSentry)) == KillstreakKind::PlayerSentry);
    CHECK(killstreakFromId(killstreakId(KillstreakKind::HunterDrones)) == KillstreakKind::HunterDrones);
    const auto values = loadTestValues();
    CHECK(values->killstreaks.sentry.kills == 10);
    CHECK(values->killstreaks.sentry.ammo == 120);
    CHECK(values->killstreaks.sentry.duration == doctest::Approx(45.0f));
    CHECK(values->killstreaks.sentry.hp == doctest::Approx(450.0f));
    CHECK(values->killstreaks.sentry.enemyHitClose == doctest::Approx(0.55f));
    CHECK(values->killstreaks.sentry.enemyHitDistant == doctest::Approx(0.25f));
    CHECK(values->killstreaks.drones.kills == 14);
    CHECK(values->killstreaks.drones.count == 5);
    CHECK(values->killstreaks.drones.flightHeight > 0.6f);
    CHECK(values->killstreaks.drones.flightHeight < 2.0f); // Doors are 2.3 m tall

    PacketFieldKsWorld p;
    PlayerSentry s;
    s.id = 7;
    s.owner = 2;
    s.ammo = 99;
    p.world.turret.sentries.push_back(s);
    const auto raw = packFieldKsWorld(p);
    PacketFieldKsWorld r;
    REQUIRE(unpackFieldKsWorld(raw.data(), raw.size(), r));
    REQUIRE(r.world.turret.sentries.size() == 1);
    CHECK(r.world.turret.sentries[0].ammo == 99);

    // Local player block: all fields in exactly one byte.
    for (std::uint8_t h = 0; h < 4; ++h) {
        KsTurretPlayer a;
        a.sentryPreview = (h & 1u) != 0u;
        a.previewClear = true;
        a.hint = h;
        net_bytes::Writer w(0x55); // Header byte (reader expects a packet kind)
        writeKsTurretPlayer(w, a);
        CHECK(w.buf.size() == 2); // Header + exactly 1 byte
        net_bytes::Reader l(w.buf.data(), w.buf.size(), 0x55);
        KsTurretPlayer b;
        REQUIRE(readKsTurretPlayer(l, b));
        CHECK(b == a);
    }
}

TEST_CASE("KS Turret: Sentry stands in front of player, shoots only at enemies and not through walls") {
    const auto values = loadTestValues();
    Map m = openWaveMapTurret();
    m.blocks.push_back(wallBlock({9.0f, 2.0f, 12.5f}, {0.5f, 4.0f, 15.0f})); // Wall between turret and enemy B
    Game game(m, values, 77, loadoutTurret());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    const int a = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 15.0f}, PI);
    const int b = game.spawnEnemy(EnemyType::Soldier, {12.0f, 0.0f, 12.0f}, -0.5f * PI);
    REQUIRE(a >= 0);
    REQUIRE(b >= 0);
    blindEnemy(game, a);
    const float hpB = game.state().soldiers[static_cast<std::size_t>(b)].health;

    makeReady(game, 0);
    game.step({});
    CHECK_FALSE(game.state().player.ksTurret.sentryPreview); // only ready: no ground ring yet!
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(game.state().player.ksTurret.sentryPreview); // Placement mode active ...
    CHECK(game.state().player.ksTurret.previewClear);   // ... and spot clear
    CHECK((game.state().player.streakReadyMask & 1u) != 0u); // not consumed yet
    game.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(countEv(game, EventKind::PlayerSentryDeploy) == 1);
    CHECK((game.state().player.streakReadyMask & 1u) == 0u); // slot consumed
    CHECK_FALSE(game.state().player.ksTurret.sentryPreview);
    REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
    const PlayerSentry se0 = game.state().fieldKs.turret.sentries[0];
    CHECK(se0.pos.z == doctest::Approx(values->killstreaks.sentry.placeDistance).epsilon(0.05));
    CHECK(std::fabs(se0.pos.x) < 0.05f);
    CHECK(se0.pos.y == doctest::Approx(0.0f).epsilon(0.05));
    CHECK(se0.ammo == values->killstreaks.sentry.ammo);
    CHECK(se0.owner == 0);

    int kills = 0, shots = 0, shotsDuringDeploy = 0, feedKind = -2;
    bool aimedAtB = false;
    for (int t = 0; t < seconds(6.0f); ++t) {
        game.step({});
        const int newlyKilled = killstreakKillsCount(game);
        kills += newlyKilled;
        if (newlyKilled > 0) feedKind = game.state().hud.killFeed.back().weapon; // Integration: kill feed icon
        const int n = countEv(game, EventKind::PlayerSentryShot);
        shots += n;
        if (!game.state().fieldKs.turret.sentries.empty()) {
            const PlayerSentry& se = game.state().fieldKs.turret.sentries[0];
            if (se.deployFraction < 1.0f) shotsDuringDeploy += n;
            if (se.targetEnemy == b) aimedAtB = true;
        }
    }
    CHECK(shotsDuringDeploy == 0);
    CHECK(shots > 0);
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(a)].alive); // A visible: eliminated
    CHECK(kills == 1);
    CHECK(feedKind == static_cast<int>(KillstreakKind::PlayerSentry)); // Kill feed shows "streak_sentry", not mortar
    CHECK_FALSE(aimedAtB);                                             // B behind wall: never targeted
    CHECK(game.state().soldiers[static_cast<std::size_t>(b)].alive);
    CHECK(game.state().soldiers[static_cast<std::size_t>(b)].health == doctest::Approx(hpB));
    // Turret kills do not count for own streak.
    CHECK(game.state().player.killstreak == 0);
    REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
    CHECK(game.state().fieldKs.turret.sentries[0].ammo == values->killstreaks.sentry.ammo - shots);
}

TEST_CASE("KS Turret: Sentry ends after full ammo or full active duration") {
    SUBCASE("120 shots") {
        Values w = *loadTestValues();
        w.killstreaks.sentry.hp = 100000.0f; // only ammo should end it
        const auto values = std::make_shared<const Values>(w);
        Game game(openWaveMapTurret(), values, 5, loadoutTurret());
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        makeReady(game, 0);
        deploySentryTest(game);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        int shots = 0, empty = 0, broken = 0;
        int ticks = 0;
        for (; ticks < seconds(values->killstreaks.sentry.duration - 1.0f) &&
               !game.state().fieldKs.turret.sentries.empty();
             ++ticks) {
            // Always an enemy in front of the turret
            bool alive = false;
            for (const SoldierState& g : game.state().soldiers) alive = alive || g.alive;
            if (!alive) {
                const int g = game.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 14.0f}, PI);
                REQUIRE(g >= 0);
                blindEnemy(game, g);
            }
            game.step({});
            shots += countEv(game, EventKind::PlayerSentryShot);
            empty += countEv(game, EventKind::PlayerSentryDestroyed, 2);
            broken += countEv(game, EventKind::PlayerSentryDestroyed, 1);
        }
        MESSAGE("Turret empty after " << ticks / 60.0f << " s");
        CHECK(game.state().fieldKs.turret.sentries.empty());
        CHECK(shots == values->killstreaks.sentry.ammo);
        CHECK(empty == 1);
        CHECK(broken == 0);
    }
    SUBCASE("45 s active duration") {
        const auto values = loadTestValues();
        Game game(openWaveMapTurret(), values, 6, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        makeReady(game, 0);
        deploySentryTest(game);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        const float total = values->killstreaks.sentry.deployTime + values->killstreaks.sentry.duration;
        int empty = 0;
        for (int t = 0; t < seconds(total - 0.5f); ++t) {
            game.step({});
            empty += countEv(game, EventKind::PlayerSentryDestroyed);
        }
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1); // shortly before, it is still working
        CHECK(game.state().fieldKs.turret.sentries[0].ammo == values->killstreaks.sentry.ammo); // no enemy, no shot
        for (int t = 0; t < seconds(1.0f); ++t) {
            game.step({});
            empty += countEv(game, EventKind::PlayerSentryDestroyed, 2);
        }
        CHECK(game.state().fieldKs.turret.sentries.empty());
        CHECK(empty == 1);
    }
}

TEST_CASE("KS Turret: enemies shoot at the Sentry and destroy it") {
    Values w = *loadTestValues();
    w.killstreaks.sentry.damage = 0.0f; // turret should not kill the enemy here
    w.killstreaks.sentry.hp = 90.0f;
    w.killstreaks.sentry.ammo = 5000; // fires without damage; should not run empty here
    const auto values = std::make_shared<const Values>(w);
    Game game(openWaveMapTurret(), values, 9, loadoutTurret());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    makeReady(game, 0);
    deploySentryTest(game);
    REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
    game.teleportPlayer({0.0f, 0.0f, -9.0f}, 0.0f); // player steps back, turret is closer to enemy
    const int g = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 12.0f}, PI);
    REQUIRE(g >= 0);
    int destroyed = 0, enemyShots = 0;
    float hpMin = 1.0e9f;
    for (int t = 0; t < seconds(30.0f) && destroyed == 0; ++t) {
        game.step({});
        destroyed += countEv(game, EventKind::PlayerSentryDestroyed, 1);
        enemyShots += countEv(game, EventKind::EnemyShot);
        for (const PlayerSentry& se : game.state().fieldKs.turret.sentries) hpMin = std::min(hpMin, se.health);
    }
    MESSAGE("Enemy shots until destruction: " << enemyShots);
    CHECK(destroyed == 1);
    CHECK(game.state().fieldKs.turret.sentries.empty());
    CHECK(hpMin < 90.0f);
}

TEST_CASE("KS Turret: no space in front of player = nothing consumed, HUD hint; only one turret per player") {
    const auto values = loadTestValues();
    Map m = openWaveMapTurret();
    m.blocks.push_back(wallBlock({0.0f, 2.0f, 1.0f}, {6.0f, 4.0f, 0.4f})); // Wall 0.8 m in front of player
    Game game(m, values, 11, loadoutTurret());
    game.setInvulnerable(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    makeReady(game, 0);
    game.step({});
    CHECK_FALSE(game.state().player.ksTurret.sentryPreview); // not selected yet -> no ring
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(game.state().player.ksTurret.sentryPreview);
    CHECK_FALSE(game.state().player.ksTurret.previewClear); // preview shows red
    game.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(game.state().fieldKs.turret.sentries.empty());
    CHECK((game.state().player.streakReadyMask & 1u) != 0u); // not consumed
    CHECK(game.state().player.ksTurret.sentryPreview);     // stays in placement mode
    CHECK(game.state().player.ksTurret.hint == KS_TURRET_HINT_NO_SPACE);
    for (int t = 0; t < seconds(3.0f); ++t) game.step({});
    CHECK(game.state().player.ksTurret.hint == KS_TURRET_HINT_NONE);

    // Turn around (facing -Z, there is space): now [LMB] works directly from placement mode.
    game.step({0u, PI, 0.0f});
    CHECK(game.state().player.ksTurret.previewClear);
    game.step({BTN_FIRE, PI, 0.0f});
    REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
    CHECK(game.state().fieldKs.turret.sentries[0].pos.z < -1.0f);
    CHECK((game.state().player.streakReadyMask & 1u) == 0u);
    CHECK_FALSE(game.state().player.ksTurret.sentryPreview);

    // Second turret while first is still working: not consumed, no placement mode, hint "already placed".
    makeReady(game, 0);
    game.step({0u, PI, 0.0f});
    game.step({BTN_STREAK_1, PI, 0.0f});
    CHECK(game.state().fieldKs.turret.sentries.size() == 1);
    CHECK((game.state().player.streakReadyMask & 1u) != 0u);
    CHECK_FALSE(game.state().player.ksTurret.sentryPreview);
    CHECK(game.state().player.ksTurret.hint == KS_TURRET_HINT_ALREADY_PLACED);
}

TEST_CASE("KS Turret: Hunter Drones pick different targets by priority (HVT, Sniper, Grenadier, Boss)") {
    const auto values = loadTestValues();
    Game game(openWaveMapTurret(), values, 21, loadoutTurret());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    const int nearEnemy = game.spawnEnemy(EnemyType::Soldier, {-3.0f, 0.0f, 7.0f}, PI);     // closest, normal
    const int hvt = game.spawnEnemy(EnemyType::Soldier, {4.0f, 0.0f, 11.0f}, PI);           // becomes HVT
    const int sniper = game.spawnEnemy(EnemyType::Sniper, {-9.0f, 0.0f, 18.0f}, PI);
    const int grenadier = game.spawnEnemy(EnemyType::Grenadier, {10.0f, 0.0f, 17.0f}, PI);
    const int boss = game.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 16.0f}, PI);
    for (int g : {nearEnemy, hvt, sniper, grenadier, boss}) {
        REQUIRE(g >= 0);
        blindEnemy(game, g);
    }
    game.testSetMiniObjective(MiniContractKind::Hvt, game.state().soldiers[static_cast<std::size_t>(hvt)].figure.pos, hvt,
                             60.0f);
    makeReady(game, 1);
    pressKey(game, BTN_STREAK_2);
    CHECK((game.state().player.streakReadyMask & 2u) == 0u);

    std::map<std::uint16_t, int> firstTarget; // drone id -> first target
    std::vector<std::uint16_t> order;
    int launches = 0;
    launches += countEv(game, EventKind::HunterDroneLaunch);
    for (int t = 0; t < seconds(2.2f); ++t) {
        game.step({});
        launches += countEv(game, EventKind::HunterDroneLaunch);
        for (const HunterDrone& d : game.state().fieldKs.turret.drones) {
            if (std::find(order.begin(), order.end(), d.id) == order.end()) order.push_back(d.id);
            if (d.targetEnemy >= 0 && !firstTarget.count(d.id)) firstTarget[d.id] = d.targetEnemy;
        }
    }
    CHECK(launches == values->killstreaks.drones.count);
    REQUIRE(order.size() == static_cast<std::size_t>(values->killstreaks.drones.count));
    REQUIRE(firstTarget.size() >= 4u);
    CHECK(firstTarget[order[0]] == hvt);
    CHECK(firstTarget[order[1]] == sniper);
    CHECK(firstTarget[order[2]] == grenadier);
    CHECK(firstTarget[order[3]] == boss);

    // Without HVT (with 3 drones): Sniper, Grenadier, then Boss (Juggernaut) before the close normal soldier.
    Values w3 = *values;
    w3.killstreaks.drones.count = 3;
    Game game2(openWaveMapTurret(), std::make_shared<const Values>(w3), 22, loadoutTurret());
    game2.setInvulnerable(true);
    game2.setEnemiesStandStill(true);
    game2.stopWaves();
    game2.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    const int n2 = game2.spawnEnemy(EnemyType::Soldier, {-3.0f, 0.0f, 7.0f}, PI);
    const int s2 = game2.spawnEnemy(EnemyType::Sniper, {-9.0f, 0.0f, 18.0f}, PI);
    const int g2 = game2.spawnEnemy(EnemyType::Grenadier, {10.0f, 0.0f, 17.0f}, PI);
    const int b2 = game2.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 22.0f}, PI);
    for (int g : {n2, s2, g2, b2}) blindEnemy(game2, g);
    makeReady(game2, 1);
    pressKey(game2, BTN_STREAK_2);
    std::set<int> targets;
    for (int t = 0; t < seconds(1.4f); ++t) {
        game2.step({});
        for (const HunterDrone& d : game2.state().fieldKs.turret.drones) {
            if (d.targetEnemy >= 0) targets.insert(d.targetEnemy);
        }
    }
    CHECK(targets.count(s2) == 1);
    CHECK(targets.count(g2) == 1);
    CHECK(targets.count(b2) == 1);
    CHECK(targets.count(n2) == 0);
}

TEST_CASE("KS Turret: drone kills count as killstreak, players take no explosion damage") {
    const auto values = loadTestValues();
    Game game(openWaveMapTurret(), values, 31, loadoutTurret());
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    // Enemy 3 m in front of player: player stands inside blast radius (4.5 m).
    const int g = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 3.0f}, PI);
    REQUIRE(g >= 0);
    blindEnemy(game, g);
    const float hp = game.state().player.health;
    const float armor = game.state().player.armor;
    makeReady(game, 1);
    pressKey(game, BTN_STREAK_2);
    int kills = 0, explosions = 0, droneExplosions = 0, feedKind = -2;
    for (int t = 0; t < seconds(3.0f); ++t) {
        game.step({});
        const int newlyKilled = killstreakKillsCount(game);
        kills += newlyKilled;
        if (newlyKilled > 0) feedKind = game.state().hud.killFeed.back().weapon; // Integration: kill feed icon
        explosions += countEv(game, EventKind::Explosion, EXPLOSION_HUNTER_DRONE);
        droneExplosions += countEv(game, EventKind::HunterDroneExplosion);
    }
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(g)].alive);
    CHECK(kills == 1);
    CHECK(feedKind == static_cast<int>(KillstreakKind::HunterDrones)); // Kill feed shows "streak_drohnen"
    CHECK(explosions >= 1);
    CHECK(droneExplosions == explosions);
    CHECK(game.state().player.killstreak == 0); // does not count for streak
    CHECK(game.state().player.health == doctest::Approx(hp));
    CHECK(game.state().player.armor == doctest::Approx(armor));
}

namespace {

// Lets a single drone hunt an enemy at `target` from `start` in the Industrial Site map. Checks every tick
// that the drone did not fly through a wall. Returns time until explosion (or -1).
float droneHuntsIndoors(Vec3 start, float yaw, Vec3 target, std::uint64_t seed, const char* name) {
    Values w = *loadTestValues();
    w.killstreaks.drones.count = 1;
    const auto values = std::make_shared<const Values>(w);
    Game game(buildIndustrialMap(), values, seed, loadoutTurret());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer(start, yaw);
    const int g = game.spawnEnemy(EnemyType::Soldier, target, 0.0f);
    REQUIRE(g >= 0);
    blindEnemy(game, g);
    const Vec3 chest = game.state().soldiers[static_cast<std::size_t>(g)].figure.pos + Vec3{0.0f, 1.15f, 0.0f};
    // No direct line of sight from start to target: the drone must go around walls.
    {
        const Vec3 a = start + Vec3{0.0f, 1.4f, 0.0f};
        const Vec3 d = chest - a;
        const RayHit t = game.physics().raycast(a, normalized(d), length(d), true);
        CHECK_MESSAGE(t.hit, "Indoor " << std::string(name) << ": target is directly visible");
    }
    makeReady(game, 1);
    pressKey(game, BTN_STREAK_2, yaw);
    std::map<std::uint16_t, Vec3> prevPos;
    int throughWall = 0;
    float untilExplosion = -1.0f;
    Vec3 explosionPos;
    float pathLength = 0.0f;
    for (int t = 0; t < seconds(12.0f) && untilExplosion < 0.0f; ++t) {
        game.step({0u, yaw, 0.0f});
        for (const HunterDrone& d : game.state().fieldKs.turret.drones) {
            const auto it = prevPos.find(d.id);
            if (it != prevPos.end()) {
                const Vec3 s = d.pos - it->second;
                const float l = length(s);
                pathLength += l;
                if (l > 1.0e-4f && game.physics().raycast(it->second, s * (1.0f / l), l, true).hit) ++throughWall;
            }
            prevPos[d.id] = d.pos;
        }
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::HunterDroneExplosion) {
                untilExplosion = static_cast<float>(t) / 60.0f;
                explosionPos = e.pos;
            }
        }
    }
    MESSAGE("Indoor " << std::string(name) << ": explosion after " << untilExplosion << " s, flight path " << pathLength
                      << " m, dist to target " << length(explosionPos - chest) << " m");
    CHECK(throughWall == 0);
    CHECK(untilExplosion > 0.0f);
    CHECK(length(explosionPos - chest) <= w.killstreaks.drones.detonateDistance + 0.3f); // at target, not stuck
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(g)].alive);
    return untilExplosion;
}

} // namespace

TEST_CASE("KS Turret: Hunter Drone finds an indoor target (Office, Warehouse) without getting stuck") {
    // Office (x -54..-30, z -24..-8): player outside east, enemy in west room of ground floor behind
    // partition wall (x = -42, two doors).
    const float office = droneHuntsIndoors({-26.0f, 0.0f, -12.0f}, -0.5f * PI, {-50.0f, 0.0f, -10.0f}, 41, "Office");
    CHECK(office < 8.0f);
    // Office, 1st floor (via stairs): enemy upstairs in east wing.
    const float upstairs = droneHuntsIndoors({-26.0f, 0.0f, -12.0f}, -0.5f * PI, {-36.0f, 3.5f, -20.0f}, 42, "Office 1st Floor");
    CHECK(upstairs < 10.0f);
    // Warehouse (x -24..16, z -39..-15): player outside south gate, enemy behind shelves.
    const float warehouse = droneHuntsIndoors({-6.0f, 0.0f, -8.0f}, PI, {-12.0f, 0.0f, -27.5f}, 43, "Warehouse");
    CHECK(warehouse < 8.0f);
}

TEST_CASE("KS Turret: co-op core - Sentry of a teammate (not slot 0) credits kills to its owner") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.sentry.kills = 1;
    w->killstreaks.uavKills = 30;
    Loadout lo = loadoutTurret();
    Game game(buildIndustrialMap(), w, 4712, lo);
    game.enableCoop(true);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Buddy", lo));
    game.stopWaves();
    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = active[1] = true;
    std::array<Input, MAX_COOP_PLAYERS> e{};
    e[0].yaw = e[1].yaw = PI;
    game.stepCoop(e, active);
    const Vec3 o1 = game.stateForPlayer(1).player.pos;

    // One own knife kill by slot 1 -> Sentry ready.
    const int g0 = game.spawnEnemy(EnemyType::Soldier, o1 + Vec3{0.0f, 0.0f, -1.15f}, 0.0f);
    REQUIRE(g0 >= 0);
    e[1].buttons = BTN_KNIFE;
    game.stepCoop(e, active);
    e[1].buttons = 0;
    for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 6; ++t) game.stepCoop(e, active);
    REQUIRE(game.stateForPlayer(1).player.killstreak == 1);
    REQUIRE((game.stateForPlayer(1).player.streakReadyMask & 1u) != 0u);
    CHECK_FALSE(game.stateForPlayer(1).player.ksTurret.sentryPreview);

    e[1].buttons = BTN_STREAK_1;
    game.stepCoop(e, active);
    CHECK(game.stateForPlayer(1).player.ksTurret.sentryPreview);
    e[1].buttons = BTN_FIRE;
    game.stepCoop(e, active);
    e[1].buttons = 0;
    REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
    const PlayerSentry se = game.state().fieldKs.turret.sentries[0];
    CHECK(se.owner == 1);
    CHECK((game.stateForPlayer(1).player.streakReadyMask & 1u) == 0u);

    // No enemy, only teammates in front of turret: it does not shoot at players.
    for (int t = 0; t < seconds(3.0f); ++t) {
        game.stepCoop(e, active);
        CHECK(countEv(game, EventKind::PlayerSentryShot) == 0);
    }
    REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
    CHECK(game.state().fieldKs.turret.sentries[0].targetEnemy == -1);

    // Enemy in front of turret: kill for slot 1, source Killstreak, streak stays at 1.
    const int g1 = game.spawnEnemy(EnemyType::Soldier, freeTargetSpot(game, se, 10.0f), 0.0f);
    REQUIRE(g1 >= 0);
    int kills1 = 0, killsOther = 0;
    for (int t = 0; t < seconds(5.0f); ++t) {
        game.stepCoop(e, active);
        for (const ProgressEvent& fe : game.progressEvents()) {
            if (fe.kind != ProgressEvent::Kind::Kill) continue;
            if (fe.source == KillSource::Killstreak && fe.player == 1) ++kills1;
            else ++killsOther;
        }
    }
    CHECK(kills1 == 1);
    CHECK(killsOther == 0);
    CHECK(game.stateForPlayer(1).player.killstreak == 1);
}

TEST_CASE("KS Turret: Hunter Drones pick a group over a single close enemy (prio_group)") {
    Values w = *loadTestValues();
    w.killstreaks.drones.count = 1;
    const auto values = std::make_shared<const Values>(w);
    Game game(openWaveMapTurret(), values, 23, loadoutTurret());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    const int alone = game.spawnEnemy(EnemyType::Soldier, {-4.0f, 0.0f, 6.0f}, PI); // close, but alone
    const int g1 = game.spawnEnemy(EnemyType::Soldier, {5.0f, 0.0f, 20.0f}, PI);     // group farther away
    const int g2 = game.spawnEnemy(EnemyType::Soldier, {6.5f, 0.0f, 21.0f}, PI);
    const int g3 = game.spawnEnemy(EnemyType::Soldier, {4.0f, 0.0f, 21.5f}, PI);
    for (int g : {alone, g1, g2, g3}) {
        REQUIRE(g >= 0);
        blindEnemy(game, g);
    }
    REQUIRE(values->killstreaks.drones.prioGroup > 1.0f);
    makeReady(game, 1);
    pressKey(game, BTN_STREAK_2);
    int firstTarget = -1;
    int kills = 0;
    for (int t = 0; t < seconds(4.0f); ++t) {
        game.step({});
        kills += killstreakKillsCount(game);
        for (const HunterDrone& d : game.state().fieldKs.turret.drones) {
            if (firstTarget < 0 && d.targetEnemy >= 0) firstTarget = d.targetEnemy;
        }
    }
    CHECK((firstTarget == g1 || firstTarget == g2 || firstTarget == g3));
    CHECK(game.state().soldiers[static_cast<std::size_t>(alone)].alive);
    MESSAGE("Group: one drone eliminates " << kills << " of 3 enemies in the group");
    CHECK(kills >= 2); // one drone hits multiple in the group
}

namespace {

// A NetClient for the co-op test: connects, readies up, tracks Snapshot, FieldKsWorld, and events.
struct TestClient {
    NetClient net;
    std::string name;
    bool round = false;
    int slot = -1;
    bool hasSnapshot = false;
    PacketSnapshot latest;
    PacketFieldKsWorld fieldKs;
    int fieldKsPackets = 0;
    int sentryShots = 0, sentryDeploy = 0, droneLaunches = 0, droneExplosions = 0;
    bool sawForeignTurret = false, sawForeignDrone = false, ownBlockSet = false;
    std::vector<NetClient::Message> msgs;

    void process() {
        net.poll(msgs);
        for (const auto& msg : msgs) {
            if (msg.kind == NetClient::Message::Kind::Connected) {
                PacketHello h;
                h.name = name;
                h.loadoutText = "primary=assault_rifle;killstreaks=sentry,drones,uav";
                net.send(packHello(h), true);
            } else if (msg.kind == NetClient::Message::Kind::Packet) {
                if (msg.packetKind == PacketKind::Welcome) {
                    PacketWelcome wk;
                    REQUIRE(unpackWelcome(msg.data.data(), msg.data.size(), wk));
                    REQUIRE(wk.accepted);
                    slot = wk.ownSlot;
                    PacketLobbyAction a;
                    a.ready = true;
                    net.send(packLobbyAction(a), true);
                } else if (msg.packetKind == PacketKind::RoundStart) {
                    round = true;
                } else if (msg.packetKind == PacketKind::Snapshot) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(msg.data.data(), msg.data.size(), sn)) {
                        latest = std::move(sn);
                        hasSnapshot = true;
                        if (hasKsTurretPlayer(latest.player.ksTurret)) ownBlockSet = true;
                    }
                } else if (msg.packetKind == PacketKind::FieldKsWorld) {
                    PacketFieldKsWorld fk;
                    if (unpackFieldKsWorld(msg.data.data(), msg.data.size(), fk)) {
                        fieldKs = std::move(fk);
                        ++fieldKsPackets;
                        for (const PlayerSentry& se : fieldKs.world.turret.sentries) {
                            if (se.owner != slot) sawForeignTurret = true;
                        }
                        for (const HunterDrone& d : fieldKs.world.turret.drones) {
                            if (d.owner != slot && length(d.vel) > 1.0f) sawForeignDrone = true;
                        }
                    }
                } else if (msg.packetKind == PacketKind::EventPacket) {
                    PacketEvents ep;
                    if (unpackEvent(msg.data.data(), msg.data.size(), ep)) {
                        for (const Event& ev : ep.events) {
                            sentryShots += ev.kind == EventKind::PlayerSentryShot ? 1 : 0;
                            sentryDeploy += ev.kind == EventKind::PlayerSentryDeploy ? 1 : 0;
                            droneLaunches += ev.kind == EventKind::HunterDroneLaunch ? 1 : 0;
                            droneExplosions += ev.kind == EventKind::HunterDroneExplosion ? 1 : 0;
                        }
                    }
                }
            }
        }
    }
};

} // namespace

TEST_CASE("KS Turret: real NetClient against local CoopServer - owner and second client see Sentry, "
          "shots, and drones") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.sentry.kills = 1;
    w->killstreaks.drones.kills = 2;
    w->killstreaks.uavKills = 30;

    CoopServer server(w, true);
    std::string error;
    constexpr std::uint16_t TEST_PORT = 27973; // Port for group "geschuetz"
    REQUIRE_MESSAGE(server.start(TEST_PORT, &error), error);
    // "second" is the other client (not the owner); they just play along and watch.
    TestClient owner, second;
    owner.name = "Ammar";
    second.name = "Buddy";
    REQUIRE_MESSAGE(owner.net.connect("127.0.0.1", TEST_PORT, &error), error);
    REQUIRE_MESSAGE(second.net.connect("127.0.0.1", TEST_PORT, &error), error);

    std::uint32_t seq = 1;
    const float yaw = PI;
    auto tick = [&](std::uint32_t keys) {
        for (TestClient* c : {&owner, &second}) {
            if (!c->round) continue;
            PacketClientInput ce;
            ce.seq = seq;
            ce.input.buttons = c == &owner ? keys : 0u;
            ce.input.yaw = yaw;
            c->net.send(packClientInput(ce), false);
        }
        ++seq;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.step();
        owner.process();
        second.process();
    };

    for (int i = 0; i < 600 && !(owner.round && second.round && owner.hasSnapshot && second.hasSnapshot); ++i) {
        tick(0);
    }
    REQUIRE(owner.round);
    REQUIRE(second.round);
    REQUIRE(owner.slot >= 0);
    REQUIRE(second.slot >= 0);
    REQUIRE(owner.slot != second.slot);

    Game* sp = const_cast<Game*>(server.game());
    REQUIRE(sp != nullptr);
    sp->setInvulnerable(true);
    sp->setEnemiesStandStill(true);
    sp->stopWaves();
    for (int i = 0; i < 10; ++i) tick(0);
    const Vec3 o0 = sp->stateForPlayer(owner.slot).player.pos;

    auto knifeKill = [&]() {
        const int g = sp->spawnEnemy(EnemyType::Soldier, o0 + Vec3{0.0f, 0.0f, -1.15f}, 0.0f);
        REQUIRE(g >= 0);
        tick(BTN_KNIFE);
        for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 12; ++t) tick(0);
    };
    auto wait = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) tick(0);
    };

    // 1 kill -> turret ready (NO preview yet); key starts placement mode, [LMB] deploys.
    knifeKill();
    wait(12);
    REQUIRE((owner.latest.player.streakReadyMask & 1u) != 0u);
    CHECK_FALSE(owner.latest.player.ksTurret.sentryPreview);
    tick(BTN_STREAK_1);
    wait(10);
    CHECK(owner.latest.player.ksTurret.sentryPreview); // placement mode arrives in snapshot
    tick(BTN_FIRE);
    wait(12);
    CHECK((owner.latest.player.streakReadyMask & 1u) == 0u);
    CHECK(owner.latest.hasFieldKs);
    CHECK(second.latest.hasFieldKs);
    REQUIRE(owner.fieldKsPackets > 0);
    REQUIRE(owner.fieldKs.world.turret.sentries.size() == 1);
    CHECK(owner.fieldKs.world.turret.sentries[0].owner == owner.slot);
    CHECK(owner.sentryDeploy >= 1);
    CHECK(second.sentryDeploy >= 1);
    CHECK(second.sawForeignTurret); // second client sees the other player's turret

    // Enemy in front of turret: both clients see shots and decreasing ammo.
    const PlayerSentry se = sp->state().fieldKs.turret.sentries[0];
    const int target = sp->spawnEnemy(EnemyType::Juggernaut, freeTargetSpot(*sp, se, 10.0f), 0.0f);
    REQUIRE(target >= 0);
    wait(seconds(4.0f));
    CHECK(owner.sentryShots > 0);
    CHECK(second.sentryShots > 0);
    REQUIRE(second.fieldKs.world.turret.sentries.size() == 1);
    CHECK(second.fieldKs.world.turret.sentries[0].ammo < w->killstreaks.sentry.ammo);
    MESSAGE("Second client: " << second.sentryShots << " turret shots seen, ammo "
                              << second.fieldKs.world.turret.sentries[0].ammo);

    // 2nd kill -> drones ready; both see them fly and explode.
    knifeKill();
    wait(12);
    REQUIRE((owner.latest.player.streakReadyMask & 2u) != 0u);
    if (!sp->state().soldiers[static_cast<std::size_t>(target)].alive) {
        REQUIRE(sp->spawnEnemy(EnemyType::Juggernaut, freeTargetSpot(*sp, se, 10.0f), 0.0f) >= 0);
    }
    tick(BTN_STREAK_2);
    wait(seconds(5.0f));
    CHECK(owner.droneLaunches >= 3);
    CHECK(second.droneLaunches >= 3);
    CHECK(second.sawForeignDrone);
    CHECK(second.droneExplosions >= 1);
    MESSAGE("Second client: " << second.droneLaunches << " drone launches, " << second.droneExplosions
                              << " drone explosions seen");
    // Second client has no killstreak of their own: their own turret block stays empty (0 bytes in snapshot).
    CHECK_FALSE(second.ownBlockSet);

    owner.net.disconnect();
    second.net.disconnect();
    server.stop();
}

namespace {

// Phantom in front of player, walking freely (without setEnemiesStandStill: otherwise teleport counter would be off anyway).
int spawnPhantom(Game& game, Vec3 pos) {
    const int p = game.spawnEnemy(EnemyType::Phantom, pos, PI);
    REQUIRE(p >= 0);
    REQUIRE(game.state().soldiers[static_cast<std::size_t>(p)].type == EnemyType::Phantom);
    return p;
}

} // namespace

TEST_CASE("KS Turret: turret and drone hits do not trigger Phantom teleport counter") {
    const auto values = loadTestValues();

    SUBCASE("Counter-check: a player bullet triggers the counter") {
        Game game(openWaveMapTurret(), values, 51, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const int p = spawnPhantom(game, {0.0f, 0.0f, 12.0f});
        int teleports = 0;
        for (int t = 0; t < seconds(3.0f) && teleports == 0; ++t) {
            const SoldierState& g = game.state().soldiers[static_cast<std::size_t>(p)];
            const AimAngles b = aimAt(game, g.figure.pos + Vec3{0.0f, 1.2f, 0.0f});
            game.step({(t % 2 == 0) ? static_cast<std::uint32_t>(BTN_FIRE) : 0u, b.yaw, b.pitch});
            teleports += countEv(game, EventKind::PhantomTeleport);
        }
        CHECK(teleports >= 1);
    }

    SUBCASE("Turret hits the Phantom: damage yes, teleport no") {
        Game game(openWaveMapTurret(), values, 52, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        makeReady(game, 0);
        deploySentryTest(game);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        for (int t = 0; t < seconds(1.3f); ++t) game.step({}); // let it unfold
        const int p = spawnPhantom(game, {0.0f, 0.0f, 14.0f});
        const float hp = game.state().soldiers[static_cast<std::size_t>(p)].health;
        int teleports = 0, shots = 0;
        float hpMin = hp;
        for (int t = 0; t < seconds(4.0f); ++t) {
            game.step({});
            teleports += countEv(game, EventKind::PhantomTeleport);
            shots += countEv(game, EventKind::PlayerSentryShot);
            const SoldierState& g = game.state().soldiers[static_cast<std::size_t>(p)];
            if (g.alive && g.type == EnemyType::Phantom) hpMin = std::min(hpMin, g.health);
        }
        MESSAGE("Phantom: " << shots << " turret shots, HP " << hp << " -> " << hpMin << ", teleports "
                            << teleports);
        CHECK(shots > 0);
        CHECK(hpMin < hp); // normal damage
        CHECK(teleports == 0);
    }

    SUBCASE("Drone explodes on the Phantom: damage yes, teleport no") {
        Values w = *values;
        w.killstreaks.drones.count = 1;
        Game game(openWaveMapTurret(), std::make_shared<const Values>(w), 53, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const int p = spawnPhantom(game, {0.0f, 0.0f, 12.0f});
        const float hp = game.state().soldiers[static_cast<std::size_t>(p)].health;
        makeReady(game, 1);
        pressKey(game, BTN_STREAK_2);
        int teleports = 0, explosions = 0;
        for (int t = 0; t < seconds(4.0f) && explosions == 0; ++t) {
            game.step({});
            teleports += countEv(game, EventKind::PhantomTeleport);
            explosions += countEv(game, EventKind::HunterDroneExplosion);
        }
        for (int t = 0; t < 10; ++t) {
            game.step({});
            teleports += countEv(game, EventKind::PhantomTeleport);
        }
        const SoldierState& g = game.state().soldiers[static_cast<std::size_t>(p)];
        CHECK(explosions == 1);
        CHECK((!g.alive || g.health < hp)); // normal damage
        CHECK(teleports == 0);
    }
}

TEST_CASE("KS Turret: Hunter Drones need line of sight to detonate (wall blocks) and full airspace for 3 drones") {
    auto values = loadTestValues();

    SUBCASE("Proximity fuze does not detonate through a thin partition wall") {
        // Thin wall at z = 10 (thickness 0.3 m): enemy stands at z = 10.6, drone on the other side at z = 9.4
        // (distance 1.2 m < detonateDistance 1.8 m, but without line of sight through the wall!).
        Map m = openWaveMapTurret();
        m.blocks.push_back({{0.0f, 2.0f, 10.0f}, {8.0f, 4.0f, 0.3f}, 0x969696u});
        Game game(std::move(m), values, 61, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        game.setEnemiesStandStill(true);
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const int g = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 10.6f}, PI);
        REQUIRE(g >= 0);

        HunterDrone d;
        d.id = 901;
        d.owner = 0;
        d.pos = {0.0f, 1.35f, 9.4f};
        d.vel = {0.0f, 0.0f, 0.0f};
        d.targetEnemy = static_cast<std::int16_t>(g);
        d.phase = HUNTER_PHASE_ATTACK;
        d.age = 1.0f;
        game.mutableState().fieldKs.turret.drones.push_back(d);

        game.step({});
        CHECK(countEv(game, EventKind::HunterDroneExplosion) == 0);
        CHECK(game.state().fieldKs.turret.drones.size() == 1u);
        CHECK(game.state().soldiers[static_cast<std::size_t>(g)].alive);
    }

    SUBCASE("Airspace with fewer free slots than swarm size does not consume the streak") {
        Game game(openWaveMapTurret(), values, 62, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        const std::size_t prefill = MAX_HUNTER_DRONES - static_cast<std::size_t>(std::max(values->killstreaks.drones.count - 1, 1));
        for (std::size_t i = 0; i < prefill; ++i) {
            HunterDrone d;
            d.id = static_cast<std::uint16_t>(1000 + i);
            d.owner = 0;
            d.pos = {static_cast<float>(i) - 6.0f, 4.0f, 12.0f};
            d.phase = HUNTER_PHASE_SEARCH;
            game.mutableState().fieldKs.turret.drones.push_back(d);
        }
        makeReady(game, 1);
        pressKey(game, BTN_STREAK_2);
        CHECK((game.state().player.streakReadyMask & 2u) != 0u); // not consumed
        CHECK(game.state().player.ksTurret.hint == KS_TURRET_HINT_AIRSPACE_FULL);
        CHECK(game.state().fieldKs.turret.drones.size() == prefill);
    }
}

TEST_CASE("KS Turret: placement mode (Ammar #9) - ready without ring, cancel consumes nothing, client prediction 0 ms") {
    const auto values = loadTestValues();
    Game game(openWaveMapTurret(), values, 63, loadoutTurret());
    game.setInvulnerable(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    makeReady(game, 0);
    game.step({});
    CHECK_FALSE(game.state().player.ksTurret.sentryPreview);

    // Cancel via [RMB], pressing Sentry key again, and weapon swap consumes nothing.
    for (const std::uint32_t cancelKey : {static_cast<std::uint32_t>(BTN_AIM),
                                          static_cast<std::uint32_t>(BTN_STREAK_1),
                                          static_cast<std::uint32_t>(BTN_WEAPON_2)}) {
        pressKey(game, BTN_STREAK_1);
        REQUIRE(game.state().player.ksTurret.sentryPreview);
        pressKey(game, cancelKey);
        CHECK_FALSE(game.state().player.ksTurret.sentryPreview);
        CHECK((game.state().player.streakReadyMask & 1u) != 0u);
        CHECK(game.state().fieldKs.turret.sentries.empty());
        for (int t = 0; t < 60 && game.state().player.swapRatio > 0.0f; ++t) game.step({});
    }
    // Cancel via EMP consumes nothing.
    pressKey(game, BTN_STREAK_1);
    REQUIRE(game.state().player.ksTurret.sentryPreview);
    game.testSetBossEffects(2.0f, 0.0f, false);
    game.step({});
    CHECK_FALSE(game.state().player.ksTurret.sentryPreview);
    CHECK((game.state().player.streakReadyMask & 1u) != 0u);

    // Client prediction: 0 ms entry & [RMB] cancel.
    Game client(openWaveMapTurret(), values, 64, loadoutTurret());
    client.mutableState().player.streakReadyMask = 1u;
    client.stepClientPrediction({});
    CHECK_FALSE(client.state().player.ksTurret.sentryPreview);
    client.stepClientPrediction({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(client.state().player.ksTurret.sentryPreview);
    CHECK(client.state().player.ksTurret.previewClear);
    client.stepClientPrediction({BTN_AIM, 0.0f, 0.0f});
    CHECK_FALSE(client.state().player.ksTurret.sentryPreview);
}

TEST_CASE("KS Turret (#3): Sentry laser strictly follows turret yaw/pitch while turning, never snaps to target") {
    Values w = *loadTestValues();
    w.killstreaks.sentry.turnSpeed = 90.0f; // slow enough to clearly observe multi-tick rotation
    const auto values = std::make_shared<const Values>(w);
    Game game(openWaveMapTurret(), values, 71, loadoutTurret());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f); // sentry deployed facing +Z (yaw = 0)
    makeReady(game, 0);
    deploySentryTest(game);
    REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
    // Let sentry finish unfolding facing +Z.
    for (int t = 0; t < seconds(w.killstreaks.sentry.deployTime + 0.1f); ++t) game.step({});
    REQUIRE(game.state().fieldKs.turret.sentries[0].deployFraction >= 0.99f);

    // Spawn an enemy 180 degrees behind the turret (-Z).
    const int rear = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, -14.0f}, 0.0f);
    REQUIRE(rear >= 0);
    blindEnemy(game, rear);

    // Advance until the sentry locks onto the rear enemy.
    bool sawTurning = false;
    bool alignedAtEnd = false;
    float prevAngleToTarget = PI + 1.0f;
    for (int t = 0; t < seconds(3.0f); ++t) {
        game.step({});
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        const PlayerSentry& se = game.state().fieldKs.turret.sentries[0];
        if (se.targetEnemy != rear) continue;

        const PlayerSentryLaser laser = computePlayerSentryLaser(se, w.killstreaks.sentry.range);
        REQUIRE(laser.active);
        const Vec3 barrelDir = lookDirection(se.yaw, se.pitch);
        // Laser direction must ALWAYS match barrel orientation (never bent/snapped toward target).
        CHECK(dot(laser.dir, barrelDir) == doctest::Approx(1.0f).epsilon(1.0e-4f));

        const Vec3 targetChest =
            game.state().soldiers[static_cast<std::size_t>(rear)].figure.pos + Vec3{0.0f, 1.15f, 0.0f};
        const Vec3 toTarget = normalized(targetChest - laser.start);
        const float angleToTarget = std::acos(std::clamp(dot(laser.dir, toTarget), -1.0f, 1.0f));
        if (!sawTurning) {
            // Immediately after lock-on, turret is still facing nearly +Z, so laser must NOT point at -Z yet.
            CHECK(angleToTarget > degToRad(120.0f));
            sawTurning = true;
        } else {
            CHECK(angleToTarget <= prevAngleToTarget + 0.02f);
        }
        prevAngleToTarget = angleToTarget;
        if (angleToTarget < degToRad(5.0f)) {
            alignedAtEnd = true;
            break;
        }
    }
    CHECK(sawTurning);
    CHECK(alignedAtEnd);
}

TEST_CASE("Killstreak tuning (#5, #6): Mortar & Sentry interpolation and Combat Overdrive fast reload") {
    SUBCASE("GameState::lerp smoothly interpolates mortar remaining time and player sentry yaw/pitch") {
        GameState a, b;
        MortarTarget ma;
        ma.pos = {10.0f, 0.0f, -5.0f};
        ma.remaining = 0.50f;
        ma.duration = 1.60f;
        ma.radius = 6.5f;
        ma.owner = 0;
        MortarTarget mb = ma;
        mb.remaining = 0.40f;
        a.mortarTargets.push_back(ma);
        b.mortarTargets.push_back(mb);

        PlayerSentry sa;
        sa.id = 4;
        sa.yaw = 0.0f;
        sa.pitch = 0.0f;
        sa.remaining = 40.0f;
        PlayerSentry sb = sa;
        sb.yaw = 0.8f;
        sb.pitch = 0.2f;
        sb.remaining = 39.0f;
        a.fieldKs.turret.sentries.push_back(sa);
        b.fieldKs.turret.sentries.push_back(sb);

        const GameState mid = lerp(a, b, 0.5f);
        REQUIRE(mid.mortarTargets.size() == 1);
        CHECK(mid.mortarTargets[0].remaining == doctest::Approx(0.45f));
        REQUIRE(mid.fieldKs.turret.sentries.size() == 1);
        CHECK(mid.fieldKs.turret.sentries[0].yaw == doctest::Approx(0.4f));
        CHECK(mid.fieldKs.turret.sentries[0].pitch == doctest::Approx(0.1f));
        CHECK(mid.fieldKs.turret.sentries[0].remaining == doctest::Approx(39.5f));
    }

    SUBCASE("Combat Overdrive grants faster reload speed and 30% recoil reduction") {
        const auto values = loadTestValues();
        CHECK(values->killstreaks.overdriveReloadFactor == doctest::Approx(0.70f));
        CHECK(values->killstreaks.overdriveRecoilFactor == doctest::Approx(0.70f));
        Loadout lo;
        lo.killstreaks = {KillstreakKind::Overdrive, KillstreakKind::Uav, KillstreakKind::MortarStrike};

        auto measureReloadTicks = [&](bool withOverdrive) {
            Game game(openWaveMapTurret(), values, 79, lo);
            game.setInvulnerable(true);
            game.stopWaves();
            game.step({});
            // Fire 1 round so we can reload.
            game.step({BTN_FIRE, 0.0f, 0.0f});
            game.step({});
            REQUIRE(game.state().weapon.ammo < game.state().weapon.magazine);
            if (withOverdrive) {
                makeReady(game, 0);
                pressKey(game, BTN_STREAK_1);
                REQUIRE(game.state().player.overdriveRemaining > 10.0f);
            }
            game.step({BTN_RELOAD, 0.0f, 0.0f});
            REQUIRE(game.state().weapon.reloading);
            int ticks = 0;
            while (game.state().weapon.reloading && ticks < seconds(10.0f)) {
                game.step({});
                ++ticks;
            }
            CHECK_FALSE(game.state().weapon.reloading);
            CHECK(game.state().weapon.ammo >= game.state().weapon.magazine);
            return ticks;
        };

        const int normalTicks = measureReloadTicks(false);
        const int overdriveTicks = measureReloadTicks(true);
        MESSAGE("Reload ticks: normal=" << normalTicks << ", overdrive=" << overdriveTicks);
        CHECK(static_cast<float>(overdriveTicks) ==
              doctest::Approx(static_cast<float>(normalTicks) * values->killstreaks.overdriveReloadFactor).epsilon(0.05));

        auto measureShotRecoil = [&](bool withOverdrive) {
            Game game(openWaveMapTurret(), values, 81, lo);
            game.setInvulnerable(true);
            game.stopWaves();
            game.step({});
            if (withOverdrive) {
                makeReady(game, 0);
                pressKey(game, BTN_STREAK_1);
                REQUIRE(game.state().player.overdriveRemaining > 10.0f);
            }
            game.step({BTN_FIRE, 0.0f, 0.0f});
            game.step({});
            return game.state().player.recoilPitch;
        };
        const float normalRecoil = measureShotRecoil(false);
        const float overdriveRecoil = measureShotRecoil(true);
        CHECK(normalRecoil > 0.0f);
        CHECK(overdriveRecoil ==
              doctest::Approx(normalRecoil * values->killstreaks.overdriveRecoilFactor).epsilon(0.05));
    }
}

TEST_CASE("KS Turret (#10): Enemies detect, navigate to, and damage sentries while prioritizing nearby players") {
    SUBCASE("Hidden player: enemy spots sentry, navigates closer, damages and destroys it with hit feedback") {
        Values w = *loadTestValues();
        w.killstreaks.sentry.damage = 0.0f; // let enemy live to attack sentry
        w.killstreaks.sentry.hp = 140.0f;
        w.killstreaks.sentry.ammo = 5000;
        const auto values = std::make_shared<const Values>(w);
        Map m = openWaveMapTurret();
        // Solid wall hiding player at z = -12 from enemy at z = 24, while sentry stands in the open at z = 1.5.
        m.blocks.push_back(wallBlock({0.0f, 2.0f, -6.0f}, {16.0f, 4.0f, 0.6f}));
        Game game(m, values, 73, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        makeReady(game, 0);
        deploySentryTest(game);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        game.teleportPlayer({0.0f, 0.0f, -12.0f}, 0.0f); // hide player behind wall

        // Spawn Soldier far out at z = 28 (outside normal combat hold distance, facing sentry).
        const int soldier = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 28.0f}, PI);
        REQUIRE(soldier >= 0);
        const float startDist = horizontalDistance(game.state().soldiers[static_cast<std::size_t>(soldier)].figure.pos,
                                                   game.state().fieldKs.turret.sentries[0].pos);
        float minDist = startDist;
        int hitSounds = 0, destroyed = 0;
        for (int t = 0; t < seconds(45.0f) && destroyed == 0; ++t) {
            game.step({});
            hitSounds += countEv(game, EventKind::ShieldHit);
            destroyed += countEv(game, EventKind::PlayerSentryDestroyed, 1);
            if (!game.state().fieldKs.turret.sentries.empty()) {
                minDist = std::min(minDist,
                                   horizontalDistance(game.state().soldiers[static_cast<std::size_t>(soldier)].figure.pos,
                                                      game.state().fieldKs.turret.sentries[0].pos));
            }
        }
        CHECK(minDist < startDist - 3.0f); // enemy navigated closer to the sentry
        CHECK(hitSounds > 0);              // crisp metallic hit feedback emitted
        CHECK(destroyed == 1);
        CHECK(game.state().fieldKs.turret.sentries.empty());
    }

    SUBCASE("Melee Infiltrator closes in and slashes sentry with knife") {
        Values w = *loadTestValues();
        w.killstreaks.sentry.damage = 0.0f;
        w.killstreaks.sentry.ammo = 5000;
        const auto values = std::make_shared<const Values>(w);
        Map m = openWaveMapTurret();
        m.blocks.push_back(wallBlock({0.0f, 2.0f, -6.0f}, {16.0f, 4.0f, 0.6f}));
        Game game(m, values, 74, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        makeReady(game, 0);
        deploySentryTest(game);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        const float startHp = game.state().fieldKs.turret.sentries[0].health;
        game.teleportPlayer({0.0f, 0.0f, -12.0f}, 0.0f);

        const int infil = game.spawnEnemy(EnemyType::Infiltrator, {0.0f, 0.0f, 6.0f}, PI);
        REQUIRE(infil >= 0);
        int knifeHits = 0;
        for (int t = 0; t < seconds(6.0f); ++t) {
            game.step({});
            knifeHits += countEv(game, EventKind::EnemyKnife, 1);
        }
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        CHECK(knifeHits >= 1);
        CHECK(game.state().fieldKs.turret.sentries[0].health < startHp);
    }

    SUBCASE("Bomber charges sentry and damages it with explosion") {
        Values w = *loadTestValues();
        w.killstreaks.sentry.damage = 0.0f;
        w.killstreaks.sentry.ammo = 5000;
        const auto values = std::make_shared<const Values>(w);
        Map m = openWaveMapTurret();
        m.blocks.push_back(wallBlock({0.0f, 2.0f, -6.0f}, {16.0f, 4.0f, 0.6f}));
        Game game(m, values, 75, loadoutTurret());
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        makeReady(game, 0);
        deploySentryTest(game);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        const float startHp = game.state().fieldKs.turret.sentries[0].health;
        game.teleportPlayer({0.0f, 0.0f, -12.0f}, 0.0f);

        const int bomber = game.spawnEnemy(EnemyType::Bomber, {0.0f, 0.0f, 7.5f}, PI);
        REQUIRE(bomber >= 0);
        for (int t = 0; t < seconds(5.0f); ++t) game.step({});
        CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(bomber)].alive);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1); // 450 HP survives a single Bomber blast!
        CHECK(game.state().fieldKs.turret.sentries[0].health < startHp - 80.0f);
    }

    SUBCASE("Priority: enemy does NOT ignore a nearby visible player right in front of them") {
        Values w = *loadTestValues();
        w.killstreaks.sentry.damage = 0.0f;
        w.killstreaks.sentry.ammo = 5000;
        const auto values = std::make_shared<const Values>(w);
        Game game(openWaveMapTurret(), values, 76, loadoutTurret());
        game.setEnemiesStandStill(true);
        game.stopWaves();
        // Place sentry at (0, 0, 1.5), player steps forward to (0, 0, 7.0), enemy spawns right in front of player at (0, 0, 12.0).
        // Distance enemy->player = 5.0 m, enemy->sentry = 10.5 m.
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        makeReady(game, 0);
        deploySentryTest(game);
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        const float sentryHp0 = game.state().fieldKs.turret.sentries[0].health;
        game.teleportPlayer({0.0f, 0.0f, 7.0f}, 0.0f);
        const float playerPool0 = game.state().player.health + game.state().player.armor;

        const int soldier = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 12.0f}, PI);
        REQUIRE(soldier >= 0);
        for (int t = 0; t < seconds(6.0f); ++t) game.step({});
        REQUIRE(game.state().fieldKs.turret.sentries.size() == 1);
        // Enemy must focus the nearby player (5 m) instead of shooting past them at the sentry (10.5 m).
        CHECK(game.state().player.health + game.state().player.armor < playerPool0);
        CHECK(game.state().fieldKs.turret.sentries[0].health == doctest::Approx(sentryHp0));
    }
}
