// Tests for M3: Waves mode, enemy AI, armor, knife, grenades, barrels.
// They use the real config files (config/*.toml) and verify the configured
// numbers in the running game core.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"

#include <cmath>

using namespace milly;
using namespace test_helpers;

namespace {

// Empty area (80 x 80 m) in waves mode, without automatic waves.
// Player stands at origin facing +Z.
Map wavesMap(std::vector<Block> extra = {}) {
    Map m = buildEmptyMap();
    m.waves = true;
    for (const Block& b : extra) m.blocks.push_back(b);
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return m;
}

std::unique_ptr<Game> newGame(Map map, std::shared_ptr<const Values> values = nullptr, Build build = {}) {
    auto game = std::make_unique<Game>(std::move(map), values ? values : loadTestValues(), 7, build);
    game->stopWaves();
    return game;
}

template <typename Mutator>
std::shared_ptr<const Values> valuesWith(Mutator mutator) {
    Values v = *loadTestValues();
    mutator(v);
    return std::make_shared<const Values>(v);
}

// Ticks until enemy spots the player (-1 = never).
int ticksUntilSpotted(Game& game, int enemyIdx, int maxTicks, std::uint32_t buttons = 0) {
    for (int t = 0; t < maxTicks; ++t) {
        game.step({buttons, 0.0f, 0.0f});
        if (game.enemyInCombat(enemyIdx)) return t + 1;
    }
    return -1;
}

Build buildWith(const Values& values, const std::string& text) {
    Build build = buildFromText(text);
    sanitize(build, values);
    REQUIRE_FALSE(build.empty());
    return build;
}

} // namespace

TEST_CASE("Waves: starting equipment per config files") {
    const auto values = loadTestValues();
    Game game(buildIndustrialMap(), values, 1);
    const PlayerState& s = game.state().player;
    CHECK(s.armor == doctest::Approx(values->armor.plates * values->armor.pointsPerPlate));
    CHECK(s.health == doctest::Approx(values->player.maxHealth));
    CHECK(s.sparePlates == values->armor.startSparePlates);
    CHECK(s.fragGrenades == 2);
    CHECK(s.tacticalGrenades == 2);
    CHECK(game.state().weapon.reserve == game.weapon().magazine * game.weapon().reserveMags);
    CHECK(game.state().waves.phase == WavePhase::Prep);
    CHECK(game.state().waves.remaining == doctest::Approx(20.0f));
    CHECK(game.state().barrels.size() == 14);
    MESSAGE("Cover points on industrial map: " << game.coverCount());
    CHECK(game.coverCount() > 150);
    // Outside waves mode everything remains as in M1 and M2.
    Game testmap(buildTestMap(), values, 1);
    CHECK(testmap.state().player.armor == 0.0f);
    CHECK(testmap.state().weapon.reserve == -1);
}

TEST_CASE("Waves: after prep comes wave 1 with 8 enemies, out of sight and far away") {
    const auto values = loadTestValues();
    Game game(buildIndustrialMap(), values, 3);
    runTicks(game, 0, seconds(values->waves.prepTime) + 2);
    const WaveState& w = game.state().waves;
    REQUIRE(w.phase == WavePhase::Combat);
    CHECK(w.wave == 1);
    CHECK(w.total == 8);
    // After 15 s all 8 have spawned (at most 12 simultaneously), all far from player.
    int maxActive = 0;
    for (int t = 0; t < seconds(15.0f); ++t) {
        game.step({});
        maxActive = std::max(maxActive, game.livingSoldiers());
    }
    CHECK(maxActive == 8);
    CHECK(game.livingSoldiers() == 8);
    for (const SoldierState& g : game.state().soldiers) CHECK(g.type == EnemyType::Soldier);
}

TEST_CASE("Waves: composition (Rushers from wave 2, Armored from wave 4, wave 10 has 35)") {
    // Allow all enemies of a wave simultaneously so we can count them (without boss wave for formula check).
    const auto values = valuesWith([](Values& v) {
        v.waves.maxActive = v.waves.maxActiveLate = 64;
        v.bossWave.fromWave = 1000;
    });
    auto count = [&](int wave, int* rushers, int* armored) {
        Game game(buildIndustrialMap(), values, 5);
        game.setInvulnerable(true); // only count enemy composition, even if AI attacks aggressively
        game.startWave(wave);
        *rushers = *armored = 0;
        runTicks(game, 0, seconds(60.0f));
        for (const SoldierState& g : game.state().soldiers) {
            *rushers += g.type == EnemyType::Rusher ? 1 : 0;
            *armored += g.type == EnemyType::Armored ? 1 : 0;
        }
        return game.state().waves.total;
    };
    int st = 0, gp = 0;
    CHECK(count(1, &st, &gp) == 8);
    CHECK(st == 0);
    CHECK(gp == 0);
    CHECK(count(2, &st, &gp) == 11);
    CHECK(st == static_cast<int>(std::lround(11.0f * values->waves.rusherRatio)));
    CHECK(gp == 0);
    CHECK(count(4, &st, &gp) == 17);
    CHECK(gp == 1);
    CHECK(count(7, &st, &gp) == 26);
    CHECK(gp == 2);
    CHECK(count(10, &st, &gp) == 35);
    CHECK(gp == 3);
}

TEST_CASE("Enemy AI: spotting time varies by distance, crouching, and laser") {
    const auto values = loadTestValues();
    // Enemy at 10 m, looking at player: approx. 0.25 s.
    auto measure = [&](float distance, std::uint32_t buttons, const Build& build = {}) {
        auto game = newGame(wavesMap(), values, build);
        const int eIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, distance}, PI);
        REQUIRE(eIdx >= 0);
        return ticksUntilSpotted(*game, eIdx, seconds(10.0f), buttons);
    };
    const int close = measure(10.0f, 0);
    const int distant = measure(35.0f, 0);
    const int closeCrouched = measure(10.0f, BTN_CROUCH);
    CAPTURE(close);
    CAPTURE(distant);
    CAPTURE(closeCrouched);
    // 0.25 s times 1.3 (player stands still) = 0.33 s = 20 ticks
    CHECK(close == doctest::Approx(seconds(0.25f * 1.3f)).epsilon(0.15));
    CHECK(distant > 2 * close);
    CHECK(closeCrouched > close);
    // With laser it is faster.
    const Build laser = buildWith(*values, "side_rail=laser");
    const int withLaser = measure(30.0f, BTN_AIM, laser);
    const int withoutLaser = measure(30.0f, BTN_AIM);
    CAPTURE(withLaser);
    CAPTURE(withoutLaser);
    CHECK(withLaser < withoutLaser);
    CHECK(withLaser == doctest::Approx(withoutLaser / values->perception.laserFactor).epsilon(0.15));
}

TEST_CASE("Enemy AI: an enemy looking away or behind a wall spots nothing") {
    // Behind his back (enemy looking away) and farther than closeRange.
    auto game = newGame(wavesMap());
    const int away = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 15.0f}, 0.0f);
    CHECK(ticksUntilSpotted(*game, away, seconds(3.0f)) == -1);
    // Behind a wall.
    auto withWall = newGame(wavesMap({wall({0.0f, 1.5f, 6.0f}, {6.0f, 3.0f, 0.4f})}));
    const int behind = withWall->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 12.0f}, PI);
    CHECK(ticksUntilSpotted(*withWall, behind, seconds(3.0f)) == -1);
}

TEST_CASE("Enemy AI: unsuppressed shots are heard far, suppressed only up close") {
    const auto values = loadTestValues();
    auto hearsShot = [&](float distance, const Build& build) {
        // Enemy behind player (looking away), so he can only hear.
        auto game = newGame(wavesMap(), values, build);
        const int eIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, -distance}, PI);
        runTicks(*game, 0, 5);
        game->step({BTN_FIRE, 0.0f, 0.0f});
        game->step({0, 0.0f, 0.0f});
        return game->enemyInCombat(eIdx);
    };
    const Build stock;
    const Build suppressed = buildWith(*values, "muzzle=silencer");
    const float loud = values->perception.hearRangeShot;
    CHECK(hearsShot(35.0f, stock));
    CHECK(hearsShot(loud * 0.9f, stock));
    CHECK_FALSE(hearsShot(35.0f, suppressed));
    CHECK(hearsShot(8.0f, suppressed));
    // With suppressor, shot is heard at approx. 15 m (see M3 spec).
    Game probe(wavesMap(), values, 1, suppressed);
    const float hearRange = loud * probe.weapon().loudness;
    MESSAGE("Hear range with suppressor: " << hearRange << " m");
    CHECK(hearRange == doctest::Approx(15.0f).epsilon(0.05));
}

TEST_CASE("Enemy AI: smoke blocks line of sight") {
    const auto values = loadTestValues();
    auto game = newGame(wavesMap(), values);
    game->setTacticalGrenade(GRENADE_SMOKE);
    // Throw smoke grenade 6 m in front of player (hold briefly, throw downward).
    for (int t = 0; t < 3; ++t) game->step({BTN_TACTICAL, 0.0f, -0.6f});
    runTicks(*game, 0, seconds(values->handGrenade.fuse + values->smoke.buildup + 0.5f), 0.0f, -0.6f);
    REQUIRE(game->state().smoke.size() == 1);
    const Vec3 cloud = game->state().smoke[0].pos;
    MESSAGE("Smoke cloud at z = " << cloud.z);
    // Enemy on the other side of the cloud, looking at player.
    const int eIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, cloud.z + 8.0f}, PI);
    CHECK(ticksUntilSpotted(*game, eIdx, seconds(5.0f)) == -1);
    // After smoke clears he sees again.
    CHECK(ticksUntilSpotted(*game, eIdx, seconds(values->smoke.duration)) > 0);
}

TEST_CASE("Armor: absorbs damage first, plates can be inserted") {
    const auto values = loadTestValues();
    auto game = newGame(wavesMap(), values);
    const PlayerState& s = game->state().player;
    // Numbers come from config/player.toml (since 2026-11-25: 150 health, 3 plates of 60 each).
    const float perPlate = values->armor.pointsPerPlate;
    const float full = static_cast<float>(values->armor.plates) * perPlate;
    const float healthy = values->player.maxHealth;
    REQUIRE(perPlate > 10.0f);
    game->damagePlayer(perPlate + 10.0f, {0.0f, 0.0f, 10.0f});
    CHECK(s.armor == doctest::Approx(full - perPlate - 10.0f));
    CHECK(s.health == doctest::Approx(healthy));
    CHECK(countEvents(*game, EventKind::PlateBreak) == 1); // slightly more than one plate: one broke
    game->damagePlayer(s.armor + 30.0f, {0.0f, 0.0f, 10.0f});
    CHECK(s.armor == doctest::Approx(0.0f));
    CHECK(s.health == doctest::Approx(healthy - 30.0f));
    // Plate 1: cannot shoot while inserting, but sprinting no longer cancels it (Ammar, 2026-11-23).
    const int spare = s.sparePlates;
    const int ammo = game->state().weapon.ammo;
    runTicks(*game, BTN_PLATE | BTN_FIRE, 20);
    CHECK(game->state().weapon.ammo == ammo);
    CHECK(s.plateRatio > 0.0f);
    runTicks(*game, BTN_FORWARD | BTN_SPRINT, seconds(values->armor.insertDuration));
    CHECK(s.armor == doctest::Approx(perPlate));
    CHECK(s.sparePlates == spare - 1);
    CHECK(s.plateRatio == 0.0f);
    // Plate 2: even mid-sprint a new plate can be started and finished.
    runTicks(*game, BTN_FORWARD | BTN_SPRINT, 15);
    runTicks(*game, BTN_FORWARD | BTN_SPRINT | BTN_PLATE, seconds(values->armor.insertDuration) + 2);
    CHECK(s.armor == doctest::Approx(2.0f * perPlate));
    CHECK(s.sparePlates == spare - 2);
}

TEST_CASE("Knife: instant kill from behind, 150 damage from front, lunge up to 3 m") {
    const auto values = loadTestValues();
    // From behind: enemy faces away (+Z), stands 1.5 m in front.
    {
        auto game = newGame(wavesMap(), values);
        const int eIdx = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 1.5f}, 0.0f);
        runTicks(*game, 0, 2);
        runTicks(*game, BTN_KNIFE, 1);
        runTicks(*game, 0, seconds(values->knife.duration) + 2);
        CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(eIdx)].alive);
    }
    // From front: Armored takes 150 * armorFactor.
    {
        auto game = newGame(wavesMap(), values);
        const int eIdx = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 1.5f}, PI);
        runTicks(*game, 0, 2);
        runTicks(*game, BTN_KNIFE, 1);
        runTicks(*game, 0, seconds(values->knife.duration) + 2);
        const SoldierState& es = game->state().soldiers[static_cast<std::size_t>(eIdx)];
        CHECK(es.alive);
        CHECK(es.health ==
              doctest::Approx(values->armored.health - values->knife.damage * values->armored.armorFactor));
    }
    // Lunge: enemy 2.8 m away (beyond 2 m), still gets hit.
    {
        auto game = newGame(wavesMap(), values);
        const int eIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 2.8f}, PI);
        runTicks(*game, 0, 2);
        const float before = game->state().player.pos.z;
        runTicks(*game, BTN_KNIFE, 1);
        runTicks(*game, 0, seconds(values->knife.duration) + 2);
        CHECK(game->state().player.pos.z > before + 0.5f);
        CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(eIdx)].alive); // 150 > 100
    }
}

TEST_CASE("Grenades: fuse runs from press, frag kills nearby, cooking too long is dangerous") {
    const auto values = loadTestValues();
    {
        auto game = newGame(wavesMap(), values);
        // Enemies in a row in front of player (facing away); cook grenade briefly and throw.
        std::vector<int> enemies;
        for (float z = 6.0f; z <= 18.0f; z += 2.0f) enemies.push_back(game->spawnEnemy(EnemyType::Soldier, {0.6f, 0.0f, z}, 0.0f));
        const float pitch = -0.05f;
        runTicks(*game, BTN_GRENADE, seconds(1.0f), 0.0f, pitch);
        CHECK(game->state().player.fragGrenades == 1);
        CHECK(game->state().grenades.empty());
        game->step({0, 0.0f, pitch});
        REQUIRE(game->state().grenades.size() == 1);
        // Explodes after remaining fuse (3 s - 1 s cooked).
        int explodedAfter = -1;
        for (int t = 0; t < seconds(5.0f); ++t) {
            game->step({0, 0.0f, pitch});
            if (countEvents(*game, EventKind::Explosion) > 0) {
                explodedAfter = t + 1;
                break;
            }
        }
        CHECK(explodedAfter == doctest::Approx(seconds(values->handGrenade.fuse - 1.0f)).epsilon(0.05));
        const Explosion& e = game->state().explosions.back();
        MESSAGE("Explosion at z = " << e.pos.z);
        CHECK(e.radius == doctest::Approx(values->frag.radius));
        // Anyone close (under 2 m) is dead; anyone far (over 7 m) is alive.
        for (int eIdx : enemies) {
            const SoldierState& es = game->state().soldiers[static_cast<std::size_t>(eIdx)];
            const float d = length(es.figure.pos + Vec3{0.0f, 0.9f, 0.0f} - e.pos);
            CAPTURE(d);
            if (d < 1.5f) CHECK_FALSE(es.alive);
            if (d > values->frag.radius) CHECK(es.alive);
        }
    }
    {
        // Cooked too long: goes off in hand, player takes their share.
        auto game = newGame(wavesMap(), values);
        runTicks(*game, BTN_GRENADE, seconds(values->handGrenade.fuse) + 2);
        CHECK(game->state().explosions.size() == 1);
        const PlayerState& s = game->state().player;
        const float before = static_cast<float>(values->armor.plates) * values->armor.pointsPerPlate +
                             values->player.maxHealth;
        CHECK(s.armor + s.health < before - 50.0f);
    }
}

TEST_CASE("Grenades: flashbang blinds enemies, they do not shoot") {
    const auto values = loadTestValues();
    auto game = newGame(wavesMap(), values);
    game->setTacticalGrenade(GRENADE_FLASH);
    const int eIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 9.0f}, PI);
    runTicks(*game, BTN_TACTICAL, 3, 0.0f, -0.25f);
    runTicks(*game, 0, 1, 0.0f, -0.25f);                                     // release: throw
    runTicks(*game, 0, seconds(values->handGrenade.fuse) + 2, PI, 0.0f); // player looks away
    REQUIRE(game->state().soldiers[static_cast<std::size_t>(eIdx)].blinded > 0.0f);
    CHECK(game->state().soldiers[static_cast<std::size_t>(eIdx)].blinded > values->flash.blindDuration - 0.5f);
    // Player looked away: barely flashed.
    CHECK(game->state().hud.flashblind < 0.5f * values->flash.playerDuration);
    // While blind, he does not shoot, even though player stands in front of him.
    const float health = game->state().player.health + game->state().player.armor;
    runTicks(*game, 0, seconds(values->flash.blindDuration - 1.0f), PI, 0.0f);
    CHECK(game->state().player.health + game->state().player.armor == doctest::Approx(health));
}

TEST_CASE("Barrels: explode after 3 hits, chain reaction, damage to enemies") {
    const auto values = loadTestValues();
    Map map = wavesMap();
    map.barrels = {{0.0f, 0.0f, 12.0f}, {2.5f, 0.0f, 12.0f}};
    auto game = newGame(map, values);
    const int eIdx = game->spawnEnemy(EnemyType::Soldier, {4.0f, 0.0f, 13.0f}, PI);
    const Vec3 barrel{0.0f, 0.45f, 12.0f};
    int shots = 0;
    while (game->state().barrels[0].standing && shots < 6) {
        const AimAngles aim = aimAt(*game, barrel);
        runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 25, aim.yaw, aim.pitch);
        game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        ++shots;
        runTicks(*game, BTN_AIM, 2, aim.yaw, aim.pitch);
    }
    CHECK(shots == 3);
    CHECK_FALSE(game->state().barrels[0].standing);
    runTicks(*game, 0, seconds(values->barrel.chainDelay) + 3);
    CHECK_FALSE(game->state().barrels[1].standing);
    CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(eIdx)].alive);
}

TEST_CASE("Armored: helmet absorbs headshots and then flies off") {
    const auto values = loadTestValues();
    auto game = newGame(wavesMap(), values);
    const int eIdx = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 12.0f}, 0.0f);
    const SoldierState& es = game->state().soldiers[static_cast<std::size_t>(eIdx)];
    REQUIRE(es.helmet);
    int headshots = 0;
    while (es.helmet && headshots < 10) {
        const FigurePose pose = computePose(es.figure);
        const Vec3 head = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
        const AimAngles aim = aimAt(*game, head);
        runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 30, aim.yaw, aim.pitch);
        game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        ++headshots;
        runTicks(*game, BTN_AIM, 2, aim.yaw, aim.pitch);
    }
    MESSAGE("Headshots until helmet flies off: " << headshots);
    CHECK_FALSE(es.helmet);
    CHECK(es.health == doctest::Approx(values->armored.health)); // helmet absorbed everything
    CHECK(game->state().helmets.size() == 1);
}

TEST_CASE("Ammo: limited reserve in waves mode, intermission refills") {
    const auto values = loadTestValues();
    auto game = newGame(wavesMap(), values);
    const int magazine = game->weapon().magazine;
    const WeaponState& ws = game->state().weapon;
    REQUIRE(ws.reserve == magazine * 5);
    // Fire a few shots, reload: reserve drops by exact amount.
    runTicks(*game, BTN_FIRE, 10, 0.0f, 0.5f);
    const int spent = magazine - ws.ammo;
    runTicks(*game, BTN_RELOAD, 1, 0.0f, 0.5f);
    runTicks(*game, 0, seconds(game->weapon().reloadTime) + 2, 0.0f, 0.5f);
    // One round was still chambered: it counts (M5a), so one more comes from reserve.
    CHECK(ws.ammo == magazine + 1);
    CHECK(ws.reserve == magazine * 5 - spent - 1);
    // Shoot completely empty: at the end nothing is left, reload no longer works.
    for (int i = 0; i < 20 && (ws.reserve > 0 || ws.ammo > 0); ++i) {
        runTicks(*game, BTN_FIRE, seconds(4.0f), 0.0f, 0.5f);
        runTicks(*game, 0, seconds(game->weapon().reloadTime) + 2, 0.0f, 0.5f);
    }
    CHECK(ws.reserve == 0);
    CHECK(ws.ammo == 0);
    CHECK_FALSE(ws.reloading);
}

TEST_CASE("Waves: intermission refills, bonus XP after wave 5, death ends the round") {
    Values v = *loadTestValues();
    // Only objective bonus XP counts here: streaks and medals (M5a) give nothing.
    v.streaks = StreakValues{}; // all bonus XP 0
    v.medals = MedalValues{};   // all bonus XP 0
    v.waves.startEnemies = 1;
    v.waves.enemiesPerWave = 0;
    v.waves.rusherFromWave = 1000;
    v.waves.armoredFromWave = 1000;
    const auto values = std::make_shared<const Values>(v);
    Game game(buildIndustrialMap(), values, 11);
    game.setInvulnerable(true);
    game.startWave(5);
    runTicks(game, 0, seconds(3.0f));
    REQUIRE(game.livingSoldiers() == 1);
    game.damagePlayer(40.0f, {0.0f, 0.0f, 0.0f}); // invulnerable: nothing happens
    CHECK(game.state().player.armor ==
          doctest::Approx(static_cast<float>(values->armor.plates) * values->armor.pointsPerPlate));
    // Defeat the single enemy (grenade launcher would be too tedious: directly via test interface).
    const int xpBefore = game.state().hud.xpTotal;
    for (std::size_t i = 0; i < game.state().soldiers.size(); ++i) {
        if (!game.state().soldiers[i].alive) continue;
        const Vec3 pos = game.state().soldiers[i].figure.pos;
        game.teleportPlayer(pos + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
    }
    runTicks(game, 0, 2);
    runTicks(game, BTN_KNIFE, 1);
    runTicks(game, 0, seconds(1.0f));
    CHECK(game.state().waves.phase == WavePhase::Break);
    CHECK(game.state().hud.xpTotal == xpBefore + v.soldier.xpKill + v.waves.bonusXp);
    // Intermission over (Wave 5 -> 6 uses 30 s Fortress tactical break): wave 6.
    runTicks(game, 0, seconds(std::max(v.waves.intermission, v.fortress.tacticalBreakSec)) + 2);
    CHECK(game.state().waves.wave == 6);
    // Death: round is over, no restart.
    game.setInvulnerable(false);
    game.damagePlayer(1000.0f, {0.0f, 0.0f, 0.0f});
    runTicks(game, 0, seconds(5.0f));
    CHECK(game.state().player.dead);
    CHECK(game.state().waves.phase == WavePhase::End);
}

TEST_CASE("Enemy AI: Soldiers in combat seek cover, Rushers charge in") {
    const auto values = loadTestValues();
    // A few crates as cover.
    std::vector<Block> crates;
    for (int i = -2; i <= 2; ++i) crates.push_back(wall({6.0f * static_cast<float>(i), 0.6f, 18.0f}, {2.0f, 1.2f, 1.0f}));
    auto game = newGame(wavesMap(crates), values);
    game->setInvulnerable(true);
    const int soldier = game->spawnEnemy(EnemyType::Soldier, {1.0f, 0.0f, 25.0f}, PI);
    const int rusher = game->spawnEnemy(EnemyType::Rusher, {-8.0f, 0.0f, 30.0f}, PI);
    bool wasInCover = false;
    float rusherClosest = 100.0f;
    for (int t = 0; t < seconds(12.0f); ++t) {
        game->step({});
        wasInCover = wasInCover || game->enemyInCover(soldier);
        const Vec3 p = game->state().soldiers[static_cast<std::size_t>(rusher)].figure.pos;
        rusherClosest = std::min(rusherClosest, std::hypot(p.x, p.z));
    }
    CHECK(game->enemyInCombat(soldier));
    CHECK(wasInCover);
    CHECK(rusherClosest < 5.0f);
}

TEST_CASE("Enemy AI: hiding for too long draws a grenade") {
    const auto values = loadTestValues();
    // Player stands behind a high wall; enemy has crates as cover
    // and knows after a shot where the player is.
    auto game = newGame(wavesMap({wall({0.0f, 1.5f, 3.0f}, {8.0f, 3.0f, 0.4f}),
                                  wall({0.0f, 0.6f, 17.0f}, {4.0f, 1.2f, 1.0f})}),
                        values);
    game->setInvulnerable(true);
    const int eIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 20.0f}, PI);
    runTicks(*game, 0, 2);
    // One shot reveals the player.
    game->step({BTN_FIRE, 0.0f, 0.3f});
    REQUIRE(game->enemyInCombat(eIdx));
    int throwTick = -1;
    for (int t = 0; t < seconds(20.0f); ++t) {
        game->step({});
        if (countEvents(*game, EventKind::GrenadeThrow) > 0) {
            throwTick = t;
            break;
        }
    }
    MESSAGE("Grenade after " << throwTick / 60.0 << " s");
    // He only throws once he hasn't seen the player for a while (hiddenTime = 5 s).
    CHECK(throwTick >= seconds(values->enemyGrenade.hiddenDelay) - 10);
    CHECK(throwTick < seconds(values->enemyGrenade.hiddenDelay + 6.0f));
    REQUIRE(game->state().grenades.size() == 1);
    CHECK(game->state().grenades[0].fromEnemy);
}

TEST_CASE("Enemy AI: after 60 s without contact everyone learns where the player is") {
    const auto values = loadTestValues();
    auto game = newGame(wavesMap({wall({0.0f, 1.5f, 4.0f}, {8.0f, 3.0f, 0.4f})}), values);
    const int eIdx = game->spawnEnemy(EnemyType::Soldier, {20.0f, 0.0f, 30.0f}, 0.0f);
    runTicks(*game, 0, seconds(values->perception.contactDelay - 1.0f));
    CHECK_FALSE(game->enemyInCombat(eIdx));
    const Vec3 before = game->state().soldiers[static_cast<std::size_t>(eIdx)].figure.pos;
    runTicks(*game, 0, seconds(6.0f));
    const Vec3 after = game->state().soldiers[static_cast<std::size_t>(eIdx)].figure.pos;
    // He now runs toward the player.
    CHECK(std::hypot(after.x, after.z) < std::hypot(before.x, before.z) - 5.0f);
}

TEST_CASE("Waves: bot fights, and its recording replays identically") {
    const auto values = loadTestValues();
    const int ticks = 60 * 50; // 20 s prep, then 30 s combat
    const Recording rec = generateCombatRecording(values, 3, ticks, "waves");
    CHECK(rec.scene == "waves");
    CHECK(rec == generateCombatRecording(values, 3, ticks, "waves")); // same seed, same recording
    auto play = [&](int* kills) {
        Game game(buildIndustrialMap(), values, rec.seed, loadoutFromText(rec.build));
        for (int t = 0; t < ticks; ++t) game.step(rec.forTick(static_cast<std::size_t>(t)));
        *kills = game.state().hud.kills;
        return game.checksum();
    };
    int killsA = 0, killsB = 0;
    const std::uint64_t a = play(&killsA);
    const std::uint64_t b = play(&killsB);
    MESSAGE("Bot kills in 30 s combat: " << killsA);
    CHECK(a == b);
    CHECK(killsA == killsB);
    CHECK(killsA > 0);
}

TEST_CASE("Waves: new enemies spawn far away and out of sight of the player") {
    const auto values = loadTestValues();
    Game game(buildIndustrialMap(), values, 21);
    game.setInvulnerable(true);
    game.startWave(3);
    std::size_t known = 0;
    int checked = 0;
    for (int t = 0; t < seconds(30.0f); ++t) {
        game.step({});
        const auto& soldiers = game.state().soldiers;
        for (std::size_t i = known; i < soldiers.size(); ++i) {
            // Just spawned: check distance and sight to player.
            const Vec3 pos = soldiers[i].figure.pos;
            const Vec3 player = game.state().player.pos;
            CAPTURE(pos.x);
            CAPTURE(pos.z);
            CHECK(std::hypot(pos.x - player.x, pos.z - player.z) >= values->waves.minSpawnDistance);
            CHECK_FALSE(game.visibleFromPlayer(pos + Vec3{0.0f, 1.6f, 0.0f}));
            ++checked;
        }
        known = soldiers.size();
    }
    CHECK(checked == std::min(14, values->waves.maxActive)); // Wave 3: 14 enemies, at most 12 simultaneously
}

TEST_CASE("Armored: body armor halves damage, armor-piercing ammo deals full damage") {
    const auto values = loadTestValues();
    auto bodyHit = [&](const Build& build) {
        auto game = newGame(wavesMap(), values, build);
        game->setInvulnerable(true);
        // He looks away: so the shot hits the chest from behind, no arms in front.
        const int eIdx = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 8.0f}, 0.0f);
        const SoldierState& es = game->state().soldiers[static_cast<std::size_t>(eIdx)];
        const FigurePose pose = computePose(es.figure);
        const Vec3 chest = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Chest)].world, {0.0f, 0.1f, 0.0f});
        const AimAngles aim = aimAt(*game, chest);
        runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 30, aim.yaw, aim.pitch);
        const float before = es.health;
        game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        return before - es.health;
    };
    const float w = values->assaultRifle.damage * values->assaultRifle.bodyFactor;
    CHECK(bodyHit({}) == doctest::Approx(w * values->armored.armorFactor));
    const Build ap = buildWith(*values, "ammo=armor_piercing");
    Game probe(wavesMap(), values, 1, ap);
    CHECK(bodyHit(ap) == doctest::Approx(probe.weapon().damage * values->assaultRifle.bodyFactor *
                                         values->armored.armorFactor * probe.weapon().armoredDamageFactor));
    CHECK(bodyHit(ap) == doctest::Approx(probe.weapon().damage * values->assaultRifle.bodyFactor)); // full damage
}

TEST_CASE("Flashlight: blinds enemies in cone up to 10 m, at most 2 s at a time") {
    const auto values = loadTestValues();
    const Build light = buildWith(*values, "side_rail=flashlight");
    auto game = newGame(wavesMap(), values, light);
    game->setInvulnerable(true);
    const int nearIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 6.0f}, PI);
    const int farIdx = game->spawnEnemy(EnemyType::Soldier, {0.6f, 0.0f, 16.0f}, PI);
    const AimAngles aim = aimAt(*game, {0.0f, 1.6f, 6.0f});
    runTicks(*game, 0, 10, aim.yaw, aim.pitch);
    CHECK(game->state().soldiers[static_cast<std::size_t>(nearIdx)].blinded > 0.0f);
    CHECK(game->state().soldiers[static_cast<std::size_t>(farIdx)].blinded == 0.0f);
    runTicks(*game, 0, seconds(values->perception.flashlightMax + 0.5f), aim.yaw, aim.pitch);
    CHECK(game->state().soldiers[static_cast<std::size_t>(nearIdx)].blinded == 0.0f);
}

TEST_CASE("LootDrop: Armored drops a plate, walking over it picks it up") {
    const auto values = loadTestValues();
    // An Armored 6 m in front of player, facing away; a stab from behind kills him.
    auto game = newGame(wavesMap(), values);
    const int eIdx = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 6.0f}, 0.0f);
    game->teleportPlayer({0.0f, 0.0f, 4.6f}, 0.0f);
    const int spare = game->state().player.sparePlates;
    runTicks(*game, 0, 2);
    runTicks(*game, BTN_KNIFE, 1);
    runTicks(*game, 0, seconds(values->knife.hitDelay) + 2);
    REQUIRE_FALSE(game->state().soldiers[static_cast<std::size_t>(eIdx)].alive);
    // Step back right after the kill: plate lies next to the body.
    game->teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    runTicks(*game, 0, 2);
    const int alreadyPickedUp = game->state().player.sparePlates - spare;
    std::vector<LootDrop> loot = game->state().loot;
    if (alreadyPickedUp == 0) {
        REQUIRE_FALSE(loot.empty());
        CHECK(loot.front().kind == LOOT_PLATE);
        // Walk over it
        game->teleportPlayer(loot.front().pos, 0.0f);
        game->step({});
        CHECK(countEvents(*game, EventKind::Pickup) == 1);
    }
    CHECK(game->state().player.sparePlates == spare + 1);
}

TEST_CASE("Ammo: underbarrel weapon also has a limited reserve in waves mode") {
    const auto values = loadTestValues();
    auto game = newGame(wavesMap(), values, buildWith(*values, "underbarrel=grenade_launcher"));
    game->setInvulnerable(true);
    const WeaponState& ws = game->state().weapon;
    REQUIRE(ws.underbarrelReserve == values->ammo.grenadeLauncherReserve);
    runTicks(*game, BTN_UNDERBARREL, 1, 0.0f, -0.3f);
    runTicks(*game, 0, 30, 0.0f, -0.3f);
    // Fire all grenades: click each time, then let reload finish.
    for (int i = 0; i < 10; ++i) {
        runTicks(*game, BTN_FIRE, 1, 0.0f, -0.3f);
        runTicks(*game, 0, seconds(values->grenadeLauncher.reloadTime + 1.0f), 0.0f, -0.3f);
    }
    CHECK(ws.underbarrelReserve == 0);
    CHECK(ws.underbarrelAmmo == 0);
    CHECK_FALSE(ws.reloading);
}

TEST_CASE("Waves: 'End Round' from pause menu ends the round immediately without player dying") {
    Values v = *loadTestValues();
    v.waves.startEnemies = 2;
    const auto values = std::make_shared<const Values>(v);
    Game game(buildIndustrialMap(), values, 11);
    game.setInvulnerable(true);
    // Before round (prep) also works: phase End, wave stays 0.
    {
        Game early(buildIndustrialMap(), values, 11);
        REQUIRE(early.state().waves.phase == WavePhase::Prep);
        early.endRoundNow();
        CHECK(early.state().waves.phase == WavePhase::End);
        CHECK(early.state().waves.wave == 0);
    }
    game.startWave(3);
    runTicks(game, 0, seconds(3.0f));
    REQUIRE(game.state().waves.phase == WavePhase::Combat);
    REQUIRE(game.livingSoldiers() >= 1);
    const float timeBefore = game.state().waves.time;
    const int xpBefore = game.state().hud.xpTotal;

    game.endRoundNow();
    CHECK(game.state().waves.phase == WavePhase::End);
    CHECK(game.state().waves.wave == 3);
    CHECK_FALSE(game.state().player.dead);
    bool reported = false;
    for (const Event& e : game.events()) reported = reported || e.kind == EventKind::RoundOver;
    CHECK(reported);

    // Nothing follows afterward: no new wave, round timer frozen, XP preserved.
    const int alive = game.livingSoldiers();
    runTicks(game, 0, seconds(v.waves.intermission + v.waves.prepTime + 5.0f));
    CHECK(game.state().waves.phase == WavePhase::End);
    CHECK(game.state().waves.wave == 3);
    CHECK(game.state().waves.time == doctest::Approx(timeBefore));
    CHECK(game.state().hud.xpTotal == xpBefore);
    CHECK(game.livingSoldiers() <= alive);

    // A second call changes nothing (no second event).
    runTicks(game, 0, 1);
    game.endRoundNow();
    bool again = false;
    for (const Event& e : game.events()) again = again || e.kind == EventKind::RoundOver;
    CHECK_FALSE(again);
}

TEST_CASE("Enemy AI: when player stands unreachable (warehouse roof, container), all spread out on the map") {
    // Ammar, 2026-11-25: In wave 4 and wave 6 enemies stayed at spawn when the player stood on the
    // warehouse roof (no navmesh within 2 m height -> target lookup failed).
    const Map map = buildIndustrialMap();
    const auto values = loadTestValues();
    auto inSpawn = [&](Vec3 p) {
        for (const Vec3& gate : map.entrances) {
            if (std::hypot(p.x - gate.x, p.z - gate.z) < 6.0f) return true;
        }
        return false;
    };
    struct Case {
        const char* name;
        int wave;
        Vec3 pos;
        bool shoot;
    };
    const Case cases[] = {
        {"Wave 4, warehouse roof, still", 4, {-4.0f, 9.0f, -27.0f}, false},
        {"Wave 4, warehouse roof, shot", 4, {-4.0f, 9.0f, -27.0f}, true},
        {"Wave 6 (with Sniper/Grenadier), warehouse roof, still", 6, {-4.0f, 9.0f, -27.0f}, false},
        {"Wave 4, lone container without stairs, still", 4, {39.2f, 2.6f, -17.0f}, false},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        Game game(map, values, 17);
        game.setInvulnerable(true);
        game.teleportPlayer(c.pos, 0.0f);
        game.startWave(c.wave);
        // Run 35 s: all 12 simultaneous enemies spawn and leave the spawn gates.
        for (int t = 0; t < seconds(35.0f); ++t) {
            const std::uint32_t btn = (c.shoot && t == seconds(12.0f)) ? BTN_FIRE : 0u;
            game.step({btn, 0.0f, -0.5f});
        }
        int alive = 0, stillInSpawn = 0;
        float minX = 1.0e9f, maxX = -1.0e9f, minZ = 1.0e9f, maxZ = -1.0e9f;
        for (const SoldierState& g : game.state().soldiers) {
            if (!g.alive) continue;
            ++alive;
            if (inSpawn(g.figure.pos)) ++stillInSpawn;
            minX = std::min(minX, g.figure.pos.x);
            maxX = std::max(maxX, g.figure.pos.x);
            minZ = std::min(minZ, g.figure.pos.z);
            maxZ = std::max(maxZ, g.figure.pos.z);
        }
        MESSAGE(std::string(c.name) << ": " << alive << " enemies, in spawn " << stillInSpawn << ", spread X "
                                    << (maxX - minX) << " m / Z " << (maxZ - minZ) << " m");
        // Classic Wave Mode uses maxActive = 12 (a Bomber may self-detonate under a 2.6 m container).
        const int expectedAlive = std::min(game.state().waves.total, values->waves.maxActive);
        CHECK(alive >= expectedAlive - 2);
        CHECK(alive <= expectedAlive);
        CHECK(stillInSpawn == 0);
        // On the low container (2.6 m) they spot the player and surround him in combat (~15+ m);
        // up on the warehouse roof (9 m) they spread wide across the whole map (> 25 m).
        CHECK(std::max(maxX - minX, maxZ - minZ) > (c.pos.y > 5.0f ? 25.0f : 12.0f));
    }
}

TEST_CASE("Waves: Shieldbearer spawns from shieldbearer_min_wave and scales cleanly up to shieldbearer_max") {
    const auto values = valuesWith([](Values& v) { v.waves.maxActive = v.waves.maxActiveLate = 64; });
    const WaveValues& wv = values->waves;
    REQUIRE(wv.shieldbearerFromWave >= 2);
    REQUIRE(wv.shieldbearerMax >= 1);

    auto countShieldbearers = [&](int wave) {
        Game game(buildIndustrialMap(), values, 19);
        game.setInvulnerable(true);
        game.startWave(wave);
        runTicks(game, 0, seconds(60.0f));
        int count = 0;
        for (const SoldierState& g : game.state().soldiers) {
            if (g.type == EnemyType::Shieldbearer) ++count;
        }
        return count;
    };

    // Before its start wave no Shieldbearer spawns.
    CHECK(countShieldbearers(wv.shieldbearerFromWave - 1) == 0);
    // From shieldbearer_min_wave at least one spawns.
    CHECK(countShieldbearers(wv.shieldbearerFromWave) == 1);
    // In later waves the count rises up to at most shieldbearer_max.
    const int late = countShieldbearers(wv.shieldbearerFromWave + wv.shieldbearerEvery * 3);
    CHECK(late >= 2);
    CHECK(late <= wv.shieldbearerMax);
}

TEST_CASE("Wave risk: deterministic offer in intermission, accept by key, bonus XP, effect and reset") {
    Values v = *loadTestValues();
    v.streaks = StreakValues{};
    v.medals = MedalValues{};
    v.waves.maxActive = v.waves.maxActiveLate = 64;
    v.waves.startEnemies = 2;
    v.waves.enemiesPerWave = 0;
    v.waves.rusherFromWave = 1000;
    v.waves.armoredFromWave = 1000;
    v.waves.intermission = 2.0f;
    v.waveRisk.fromWave = 2;
    v.waveRisk.everyWaves = 1;
    v.waveRisk.extraSpecialists = 2;
    v.waveRisk.specialistsXpBonus = 0.50f;
    v.waveRisk.aggressiveXpBonus = 0.35f;
    v.waveRisk.noRegenXpBonus = 0.60f;
    v.waveRisk.noRegenDamageFactor = 1.50f;
    const auto values = std::make_shared<const Values>(v);

    // 1. Determinism: same seed yields the same risk offer after wave 1.
    auto offerAfterWave1 = [&](std::uint64_t seed) {
        Game sp(buildIndustrialMap(), values, seed);
        sp.setInvulnerable(true);
        sp.startWave(1);
        runTicks(sp, 0, seconds(4.0f));
        // Eliminate both enemies with the knife.
        for (int attempt = 0; attempt < 10 && sp.state().waves.phase == WavePhase::Combat; ++attempt) {
            for (const SoldierState& g : sp.state().soldiers) {
                if (!g.alive) continue;
                sp.teleportPlayer(g.figure.pos + Vec3{0.0f, 0.0f, -1.1f}, 0.0f);
                runTicks(sp, BTN_KNIFE, 1);
                runTicks(sp, 0, seconds(0.7f));
                break;
            }
        }
        REQUIRE(sp.state().waves.phase == WavePhase::Break);
        return sp.state().waves.riskOffer;
    };
    const WaveRisk rA = offerAfterWave1(42);
    const WaveRisk rB = offerAfterWave1(42);
    CHECK(rA != WaveRisk::None);
    CHECK(rA == rB);

    // 2. MoreSpecialists: accepting in intermission activates risk in wave 2, spawns extra specialists,
    //    grants +50% weapon & player XP and resets cleanly after the wave.
    {
        Game sp(buildIndustrialMap(), values, 19);
        sp.setInvulnerable(true);
        sp.testSetWaveBreakWithRisk(1, WaveRisk::MoreSpecialists, false, 0.0f);
        REQUIRE(sp.state().waves.phase == WavePhase::Break);
        REQUIRE(sp.state().waves.riskOffer == WaveRisk::MoreSpecialists);
        CHECK_FALSE(sp.state().waves.riskAccepted);

        // Key H (BTN_WAVE_RISK) accepts the risk.
        sp.step({BTN_WAVE_RISK, 0.0f, 0.0f});
        CHECK(sp.state().waves.riskAccepted);
        CHECK(countEvents(sp, EventKind::WaveRiskActive) == 1);

        // After intermission (8 s) wave 2 starts with active risk and extra specialists.
        runTicks(sp, 0, seconds(12.5f));
        REQUIRE(sp.state().waves.phase == WavePhase::Combat);
        CHECK(sp.state().waves.wave == 2);
        CHECK(sp.state().waves.riskActive == WaveRisk::MoreSpecialists);
        CHECK(sp.state().waves.total == v.waves.startEnemies + v.waveRisk.extraSpecialists);
        int specialists = 0;
        for (const SoldierState& g : sp.state().soldiers) {
            if (g.alive && isSpecialistEnemy(g.type)) ++specialists;
        }
        CHECK(specialists >= v.waveRisk.extraSpecialists);

        // Kill during MoreSpecialists grants +50% XP (both HUD and ProgressEvent).
        const int gSoldier = sp.spawnEnemy(EnemyType::Soldier, sp.state().player.pos + Vec3{0.0f, 0.0f, 1.3f}, 0.0f);
        REQUIRE(gSoldier >= 0);
        const int xpBefore = sp.state().hud.xpTotal;
        int progressKillXp = 0;
        runTicks(sp, BTN_KNIFE, 1);
        for (int t = 0; t < seconds(0.7f); ++t) {
            sp.step({});
            for (const ProgressEvent& fe : sp.progressEvents()) {
                if (fe.kind == ProgressEvent::Kind::Kill) progressKillXp += fe.xp;
            }
        }
        REQUIRE_FALSE(sp.state().soldiers[static_cast<std::size_t>(gSoldier)].alive);
        const int expectedXp = static_cast<int>(std::lround(static_cast<float>(v.soldier.xpKill) * 1.50f));
        CHECK(sp.state().hud.xpTotal - xpBefore == expectedXp);
        CHECK(progressKillXp == expectedXp);

        // Clear wave 2 completely -> in the intermission afterward riskActive is None again.
        for (int attempt = 0; attempt < 25 && sp.state().waves.phase == WavePhase::Combat; ++attempt) {
            for (const SoldierState& g : sp.state().soldiers) {
                if (!g.alive) continue;
                sp.teleportPlayer(g.figure.pos + Vec3{0.0f, 0.0f, -1.1f}, 0.0f);
                runTicks(sp, BTN_KNIFE, 1);
                runTicks(sp, 0, seconds(0.7f));
                break;
            }
        }
        REQUIRE(sp.state().waves.phase == WavePhase::Break);
        CHECK(sp.state().waves.riskActive == WaveRisk::None);
    }

    // 3. Aggressive: specialist kill guarantees an armor plate (even on Sniper without regular plate chance).
    {
        Game sp(wavesMap(), values, 7);
        sp.testSetWaveBreakWithRisk(3, WaveRisk::Aggressive, true, 0.0f);
        REQUIRE(sp.state().waves.riskActive == WaveRisk::Aggressive);
        const int sn = sp.spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 6.0f}, 0.0f);
        REQUIRE(sn >= 0);
        sp.teleportPlayer({0.0f, 0.0f, 4.7f}, 0.0f);
        const int spareBefore = sp.state().player.sparePlates;
        runTicks(sp, 0, 2);
        runTicks(sp, BTN_KNIFE, 1);
        runTicks(sp, 0, seconds(values->knife.hitDelay) + 3);
        REQUIRE_FALSE(sp.state().soldiers[static_cast<std::size_t>(sn)].alive);
        bool platePresent = sp.state().player.sparePlates > spareBefore;
        for (const LootDrop& b : sp.state().loot) platePresent = platePresent || b.kind == LOOT_PLATE;
        CHECK(platePresent);
    }

    // 4. NoRegen: blocks automatic health regeneration.
    {
        Game sp(wavesMap(), values, 9);
        sp.testSetWaveBreakWithRisk(4, WaveRisk::NoRegen, true, 0.0f);
        REQUIRE(sp.state().waves.riskActive == WaveRisk::NoRegen);
        const float armor = sp.state().player.armor;
        sp.damagePlayer(armor + 40.0f, {0.0f, 0.0f, 10.0f});
        const float hpAfterHit = sp.state().player.health;
        REQUIRE(hpAfterHit < sp.state().player.healthMax - 30.0f);
        runTicks(sp, 0, seconds(values->player.regenDelay + 3.0f));
        CHECK(sp.state().player.health == doctest::Approx(hpAfterHit));
    }
}

TEST_CASE("Sandbox: pause/resume waves, switch wave, spawn and clear enemies") {
    const auto values = loadTestValues();
    Game game(buildIndustrialMap(), values, 42);
    REQUIRE(game.state().waves.phase == WavePhase::Prep);
    CHECK_FALSE(game.wavesPaused());

    // Pause waves: prep countdown freezes and does not auto-start wave 1.
    const float remBefore = game.state().waves.remaining;
    game.setWavesPaused(true);
    CHECK(game.wavesPaused());
    CHECK(game.state().waves.paused);
    runTicks(game, 0, seconds(5.0f));
    CHECK(game.state().waves.phase == WavePhase::Prep);
    CHECK(game.state().waves.remaining == doctest::Approx(remBefore));

    // Jump directly to wave 4: unpauses, starts combat in wave 4.
    game.setInvulnerable(true);
    CHECK(game.isInvulnerable());
    game.jumpToWave(4);
    CHECK_FALSE(game.wavesPaused());
    CHECK(game.state().waves.phase == WavePhase::Combat);
    CHECK(game.state().waves.wave == 4);
    runTicks(game, 0, seconds(4.0f));
    CHECK(game.livingSoldiers() > 0);

    // Pause waves during combat + clear all enemies: nothing respawns and wave does not advance.
    game.setWavesPaused(true);
    game.removeAllEnemies();
    CHECK(game.livingSoldiers() == 0);
    CHECK(game.state().waves.left == 0);
    runTicks(game, 0, seconds(4.0f));
    CHECK(game.livingSoldiers() == 0);
    CHECK(game.state().waves.phase == WavePhase::Combat);
    CHECK(game.state().waves.wave == 4);

    // Spawn all 13 enemy types in sandbox: each lands on a safe point with minimum distance.
    const Vec3 playerPos = game.state().player.pos;
    const EnemyType types[ENEMY_TYPE_COUNT] = {
        EnemyType::Soldier,       EnemyType::Rusher,       EnemyType::Armored,     EnemyType::Juggernaut,
        EnemyType::Infiltrator,   EnemyType::Grenadier,    EnemyType::Sniper,      EnemyType::Bomber,
        EnemyType::Shieldbearer,  EnemyType::Pyro,         EnemyType::Phantom,     EnemyType::Technician,
        EnemyType::CommanderVex,  EnemyType::K9,
    };
    for (EnemyType type : types) {
        const int idx = game.spawnEnemyInSandbox(type);
        REQUIRE(idx >= 0);
        const SoldierState& g = game.state().soldiers[static_cast<std::size_t>(idx)];
        CHECK(g.alive);
        CHECK(g.type == type);
        CHECK(std::hypot(g.figure.pos.x - playerPos.x, g.figure.pos.z - playerPos.z) >= 4.0f);
    }
    CHECK(game.livingSoldiers() == ENEMY_TYPE_COUNT);
    CHECK(game.state().waves.left == ENEMY_TYPE_COUNT);

    // Skip to next wave clears old enemies and starts wave 5.
    game.skipWave();
    CHECK(game.state().waves.wave == 5);
    CHECK(game.state().waves.phase == WavePhase::Combat);
    CHECK_FALSE(game.wavesPaused());
    CHECK(game.livingSoldiers() == 0);
    runTicks(game, 0, seconds(2.0f));
    CHECK(game.livingSoldiers() > 0);

    // Reduce to 3 remaining enemies (checks condition for last-3-enemies arrow indicator).
    game.setWavesPaused(true);
    game.removeAllEnemies();
    REQUIRE(game.spawnEnemyInSandbox(EnemyType::Soldier) >= 0);
    REQUIRE(game.spawnEnemyInSandbox(EnemyType::Rusher) >= 0);
    REQUIRE(game.spawnEnemyInSandbox(EnemyType::Juggernaut) >= 0);
    CHECK(game.livingSoldiers() == 3);
    CHECK(game.state().waves.left == 3);
}

TEST_CASE("Sandbox: heal/plates and ammo/grenades refill completely") {
    const auto values = loadTestValues();
    Game game(buildIndustrialMap(), values, 19);
    game.stopWaves();
    // Hurt player, spend ammo, throw grenade.
    game.damagePlayer(game.state().player.armorMax + 40.0f, {0.0f, 0.0f, 10.0f});
    runTicks(game, BTN_FIRE, 15, 0.0f, 0.2f);
    runTicks(game, BTN_GRENADE, 3, 0.0f, 0.0f);
    runTicks(game, 0, 2, 0.0f, 0.0f);
    REQUIRE(game.state().player.health < game.state().player.healthMax);
    REQUIRE(game.state().player.armor == doctest::Approx(0.0f));
    REQUIRE(game.state().weapon.ammo < game.state().weapon.magazine);
    REQUIRE(game.state().player.fragGrenades < values->handGrenade.fragCount);

    game.healAndArmorFull();
    CHECK(game.state().player.health == doctest::Approx(game.state().player.healthMax));
    CHECK(game.state().player.armor == doctest::Approx(game.state().player.armorMax));
    CHECK(game.state().player.sparePlates == values->armor.maxSparePlates);

    game.refillAmmoAndGrenades();
    CHECK(game.state().weapon.ammo == game.state().weapon.magazine);
    CHECK(game.state().weapon.reserve == game.state().weapon.reserveMax);
    CHECK(game.state().player.fragGrenades == values->handGrenade.fragCount);
    CHECK(game.state().player.tacticalGrenades == values->handGrenade.tacticalCount);

    REQUIRE(game.state().player.streakReadyMask == 0u);
    game.grantAllKillstreaks();
    CHECK(game.state().player.streakReadyMask == 0x7u);
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(game.state().player.streakReadyMask == 0x6u);
}

TEST_CASE("Enemy mantling: Rusher climbs lone container, attacks on top, stays killable while mantling and deterministic") {
    const auto values = loadTestValues();
    const Vec3 onContainer{-18.8f, 2.6f, 21.0f}; // lone yard container (2.6 m high, no stairs)
    const Vec3 startGround{-24.0f, 0.0f, 21.0f};

    auto run = [&](bool shootWhileClimbing) {
        struct Result {
            bool climbed = false;
            bool midHeight = false;
            bool reachedTop = false;
            bool shotOnTop = false;
            bool killedWhileClimbing = false;
            float corpseMaxY = 99.0f;
            float juggernautMaxY = 0.0f;
            float shieldMaxY = 0.0f;
            std::uint64_t checksum = 0;
        } r;
        Game game(buildIndustrialMap(), values, 42);
        game.stopWaves();
        game.setInvulnerable(true);
        // For the shoot-down test, player stands right at the west edge of the container so he sees the Rusher
        // already in the lower half of the wall and can shoot him down while mantling.
        const Vec3 playerPos = shootWhileClimbing ? Vec3{-19.70f, 2.6f, 21.0f} : onContainer;
        game.teleportPlayer(playerPos, -0.5f * PI); // faces west toward Rusher
        const int st = game.spawnEnemy(EnemyType::Rusher, startGround, 0.5f * PI);
        const int jg = game.spawnEnemy(EnemyType::Juggernaut, {-25.5f, 0.0f, 19.0f}, 0.5f * PI);
        const int sc = game.spawnEnemy(EnemyType::Shieldbearer, {-25.5f, 0.0f, 23.0f}, 0.5f * PI);
        REQUIRE(st >= 0);
        REQUIRE(jg >= 0);
        REQUIRE(sc >= 0);

        // One shot alerts enemies to the player on the container.
        runTicks(game, 0, 2, -0.5f * PI, 0.0f);
        game.step({BTN_FIRE, -0.5f * PI, -0.25f});

        bool killShotFired = false;
        for (int t = 0; t < seconds(12.0f); ++t) {
            const SoldierState& g = game.state().soldiers[static_cast<std::size_t>(st)];
            if (shootWhileClimbing && !killShotFired && g.alive && g.figure.climb > 0.5f &&
                g.figure.pos.y > 0.30f && g.figure.pos.y < 1.35f) {
                // Mid-climb: aim at head/upper body and kill.
                const FigurePose pose = computePose(g.figure);
                const Vec3 head = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
                const AimAngles aim = aimAt(game, head);
                game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
                if (!game.state().soldiers[static_cast<std::size_t>(st)].alive) {
                    r.killedWhileClimbing = true;
                    killShotFired = true;
                }
                continue;
            }
            game.step({0u, -0.5f * PI, -0.15f});
            const SoldierState& gs = game.state().soldiers[static_cast<std::size_t>(st)];
            if (gs.alive) {
                if (gs.figure.climb > 0.5f) r.climbed = true;
                if (gs.figure.pos.y > 0.6f && gs.figure.pos.y < 2.1f) r.midHeight = true;
                if (gs.figure.pos.y > 2.35f &&
                    std::hypot(gs.figure.pos.x - onContainer.x, gs.figure.pos.z - onContainer.z) < 4.5f) {
                    r.reachedTop = true;
                    if (countEvents(game, EventKind::EnemyShotgun) > 0) r.shotOnTop = true;
                }
            } else if (gs.corpse && killShotFired && t > seconds(10.0f)) {
                float maxY = -100.0f;
                for (const Mat4& m : gs.parts) maxY = std::max(maxY, m.m[13]);
                r.corpseMaxY = std::min(r.corpseMaxY, maxY);
            }
            r.juggernautMaxY = std::max(r.juggernautMaxY, game.state().soldiers[static_cast<std::size_t>(jg)].figure.pos.y);
            r.shieldMaxY = std::max(r.shieldMaxY, game.state().soldiers[static_cast<std::size_t>(sc)].figure.pos.y);
        }
        r.checksum = game.checksum();
        return r;
    };

    const auto first = run(false);
    const auto second = run(false);
    CHECK(first.climbed);
    CHECK(first.midHeight);
    CHECK(first.reachedTop);
    CHECK(first.shotOnTop);
    CHECK(first.juggernautMaxY < 0.5f); // heavy Juggernaut does not climb containers
    CHECK(first.shieldMaxY < 0.5f);     // Shieldbearer does not climb containers
    CHECK(first.checksum == second.checksum);

    // While mantling, normally hittable and killable; body falls down cleanly.
    const auto killed = run(true);
    CHECK(killed.killedWhileClimbing);
    CHECK(killed.corpseMaxY < 0.9f);
}
