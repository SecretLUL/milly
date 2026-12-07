// Tests for the four new enemies from 2026-11-24 (PLAN.md, section 6): Juggernaut, Infiltrator, Grenadier, Sniper.
// They use the real config files (config/enemies.toml, config/waves.toml) and verify the configured
// numbers in the running game core.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

// Empty area (80 x 80 m) in waves mode, without automatic waves. Player stands at origin, facing +Z.
Map openArea(std::vector<Block> extra = {}) {
    Map m = buildEmptyMap();
    m.waves = true;
    for (const Block& b : extra) m.blocks.push_back(b);
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return m;
}

std::unique_ptr<Game> newGame(Map map, std::shared_ptr<const Values> values, Build build = {}) {
    auto game = std::make_unique<Game>(std::move(map), std::move(values), 7, build);
    game->stopWaves();
    return game;
}

template <typename Mutator>
std::shared_ptr<const Values> valuesWith(Mutator mutator) {
    Values v = *loadTestValues();
    mutator(v);
    return std::make_shared<const Values>(v);
}

const SoldierState& enemy(const Game& game, int index) {
    return game.state().soldiers[static_cast<std::size_t>(index)];
}

float flatDist(Vec3 a, Vec3 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

// Was the player hit in this tick? (Damage direction is also recorded for invulnerable players.)
bool playerHit(const Game& game) {
    for (const DamageIndicator& d : game.state().hud.damage) {
        if (d.age < 0.02f) return true;
    }
    return false;
}

// Does the player see the enemy's head (and thus the enemy sees the player)?
bool visibleFromEnemy(const Game& game, int index) {
    return game.visibleFromPlayer(enemy(game, index).figure.pos + Vec3{0.0f, 1.6f, 0.0f});
}

int expectedSpecialists(int wave, int minWave, int every, int maxCount) {
    return wave >= minWave ? std::min(1 + (wave - minWave) / std::max(every, 1), maxCount) : 0;
}

} // namespace

TEST_CASE("New enemies: they appear from their wave, and Rushers and Armored remain as before") {
    // Allow all enemies of a wave simultaneously so we can count them.
    const auto values = valuesWith([](Values& v) { v.waves.maxActive = v.waves.maxActiveLate = 64; });
    const WaveValues& wv = values->waves;
    struct Count {
        int total = 0;
        int per[ENEMY_TYPE_COUNT] = {};
    };
    auto count = [&](int wave) {
        Game game(buildIndustrialMap(), values, 5);
        game.setInvulnerable(true);
        game.startWave(wave);
        runTicks(game, 0, seconds(45.0f));
        Count c;
        c.total = game.state().waves.total;
        for (const SoldierState& s : game.state().soldiers) ++c.per[static_cast<int>(s.type)];
        return c;
    };
    auto typeIdx = [](EnemyType t) { return static_cast<int>(t); };
    for (int wave : {2, 3, 6, 8}) {
        CAPTURE(wave);
        const Count c = count(wave);
        CHECK(c.total == wv.startEnemies + wv.enemiesPerWave * (wave - 1));
        int sum = 0;
        for (int n : c.per) sum += n;
        CHECK(sum == c.total); // all spawned
        // As before the new enemies: about one third Rushers from wave 2, Armored from wave 4.
        const int rushers = wave >= wv.rusherFromWave
                                ? static_cast<int>(std::lround(static_cast<float>(c.total) * wv.rusherRatio))
                                : 0;
        const int armored = wave >= wv.armoredFromWave ? 1 + (wave - wv.armoredFromWave) / wv.armoredEvery : 0;
        CHECK(c.per[typeIdx(EnemyType::Rusher)] == rushers);
        CHECK(c.per[typeIdx(EnemyType::Armored)] == armored);
        // Round-robin specialist distribution capped at half of remaining soldier slots (incl. K9).
        int slots = std::max((c.total - armored - rushers) / 2, 0);
        const std::array<EnemyType, 10> specOrder = {EnemyType::Juggernaut, EnemyType::Sniper,       EnemyType::Grenadier,
                                                     EnemyType::Infiltrator, EnemyType::Shieldbearer, EnemyType::Pyro,
                                                     EnemyType::Phantom,     EnemyType::Technician,   EnemyType::Bomber,
                                                     EnemyType::K9};
        const std::array<int, 10> specWant = {
            expectedSpecialists(wave, wv.juggernautFromWave, wv.juggernautEvery, wv.juggernautMax),
            expectedSpecialists(wave, wv.sniperFromWave, wv.sniperEvery, wv.sniperMax),
            expectedSpecialists(wave, wv.grenadierFromWave, wv.grenadierEvery, wv.grenadierMax),
            expectedSpecialists(wave, wv.infiltratorFromWave, wv.infiltratorEvery, wv.infiltratorMax),
            expectedSpecialists(wave, wv.shieldbearerFromWave, wv.shieldbearerEvery, wv.shieldbearerMax),
            expectedSpecialists(wave, wv.pyroFromWave, wv.pyroEvery, wv.pyroMax),
            expectedSpecialists(wave, wv.phantomFromWave, wv.phantomEvery, wv.phantomMax),
            expectedSpecialists(wave, wv.technicianFromWave, wv.technicianEvery, wv.technicianMax),
            expectedSpecialists(wave, wv.bomberFromWave, wv.bomberEvery, wv.bomberMax),
            expectedSpecialists(wave, wv.k9FromWave, wv.k9Every, wv.k9Max),
        };
        std::array<int, 10> specExp{};
        while (slots > 0) {
            bool assigned = false;
            for (std::size_t k = 0; k < specOrder.size() && slots > 0; ++k) {
                if (specExp[k] < specWant[k]) {
                    ++specExp[k];
                    --slots;
                    assigned = true;
                }
            }
            if (!assigned) break;
        }
        for (std::size_t k = 0; k < specOrder.size(); ++k) {
            CHECK(c.per[typeIdx(specOrder[k])] == specExp[k]);
        }
        MESSAGE("Wave " << wave << ": " << c.total << " enemies, Soldiers " << c.per[0] << ", Rushers " << c.per[1]
                        << ", Armored " << c.per[2] << ", Juggernauts " << c.per[3] << ", Infiltrators " << c.per[4]
                        << ", Grenadiers " << c.per[5] << ", Snipers " << c.per[6]);
    }
    // Specialists replace at most half of the soldiers: in a wave with only one enemy, none spawn.
    const auto tiny = valuesWith([](Values& v) {
        v.waves.startEnemies = 1;
        v.waves.enemiesPerWave = 0;
        v.waves.rusherFromWave = v.waves.armoredFromWave = 1000;
        v.waves.juggernautFromWave = v.waves.infiltratorFromWave = v.waves.grenadierFromWave = v.waves.sniperFromWave = 1;
    });
    Game game(buildIndustrialMap(), tiny, 5);
    game.setInvulnerable(true);
    game.startWave(9);
    runTicks(game, 0, seconds(5.0f));
    REQUIRE(game.state().soldiers.size() == 1);
    CHECK(game.state().soldiers[0].type == EnemyType::Soldier);
}

TEST_CASE("Juggernaut: helmet and armor per config, a stab from behind does not kill him") {
    const auto values = loadTestValues();
    const JuggernautValues& j = values->juggernaut;
    // One shot at a body part; Juggernaut faces away (so no arms in front of chest).
    auto hit = [&](BodyPartKind part, const Build& build) {
        auto game = newGame(openArea(), values, build);
        game->setInvulnerable(true);
        const int eIdx = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 8.0f}, 0.0f);
        const SoldierState& es = enemy(*game, eIdx);
        const FigurePose pose = computePose(es.figure);
        const Vec3 point = transformPoint(pose[static_cast<std::size_t>(part)].world, {0.0f, 0.1f, 0.0f});
        const AimAngles aim = aimAt(*game, point);
        runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 30, aim.yaw, aim.pitch);
        const float before = es.health;
        game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        return before - es.health;
    };
    const auto& rifle = values->assaultRifle;
    CHECK(hit(BodyPartKind::Chest, {}) == doctest::Approx(rifle.damage * rifle.bodyFactor * j.armorFactor));
    CHECK(hit(BodyPartKind::ShinLeft, {}) == doctest::Approx(rifle.damage * rifle.limbFactor * j.limbFactor));
    // Helmet absorbs headshots until it flies off; until then Juggernaut loses no health.
    {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        const int eIdx = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 12.0f}, 0.0f);
        const SoldierState& es = enemy(*game, eIdx);
        REQUIRE(es.helmet);
        CHECK(es.health == doctest::Approx(j.health));
        int headshots = 0;
        while (es.helmet && headshots < 40) {
            const FigurePose pose = computePose(es.figure);
            const Vec3 head = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
            const AimAngles aim = aimAt(*game, head);
            runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 30, aim.yaw, aim.pitch);
            game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
            ++headshots;
            runTicks(*game, BTN_AIM, 2, aim.yaw, aim.pitch);
        }
        MESSAGE("Headshots with assault rifle until Juggernaut helmet flies off: " << headshots);
        CHECK_FALSE(es.helmet);
        CHECK(es.health == doctest::Approx(j.health));
        CHECK(game->state().helmets.size() == 1);
    }
    // Knife from behind: full knife damage, but no instant kill.
    {
        auto game = newGame(openArea(), values);
        const int eIdx = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 1.5f}, 0.0f);
        runTicks(*game, 0, 2);
        runTicks(*game, BTN_KNIFE, 1);
        runTicks(*game, 0, seconds(values->knife.duration) + 2);
        CHECK(enemy(*game, eIdx).alive);
        CHECK(enemy(*game, eIdx).health == doctest::Approx(j.health - values->knife.damage));
    }
}

TEST_CASE("Juggernaut: hitboxes are as thick as his armor suit, helmet as big as it looks") {
    const auto values = loadTestValues();
    // Shot from behind at a point beside body center (side meters beside, height meters above ground).
    // Returns whether it hit the enemy.
    auto hits = [&](EnemyType type, float side, float height, bool noHelmet) {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        const int eIdx = game->spawnEnemy(type, {0.0f, 0.0f, 8.0f}, 0.0f); // facing away, does not notice player
        if (noHelmet) game->mutableState().soldiers[static_cast<std::size_t>(eIdx)].helmet = false;
        const AimAngles aim = aimAt(*game, {side, height, 8.0f});
        runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 30, aim.yaw, aim.pitch);
        const int before = game->state().waves.hits;
        game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        return game->state().waves.hits > before;
    };
    // Juggernaut figure is bulkier (Figure::bulk), all others as before.
    {
        auto game = newGame(openArea(), values);
        const int j = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 8.0f}, 0.0f);
        const int s = game->spawnEnemy(EnemyType::Soldier, {3.0f, 0.0f, 8.0f}, 0.0f);
        CHECK(enemy(*game, j).figure.bulk == 1.0f);
        CHECK(enemy(*game, s).figure.bulk == 0.0f);
    }
    // Shin, 19 cm beside center: air on Soldier, leg armor on Juggernaut.
    CHECK_FALSE(hits(EnemyType::Soldier, 0.19f, 0.25f, false));
    CHECK(hits(EnemyType::Juggernaut, 0.19f, 0.25f, false));
    CHECK(hits(EnemyType::Juggernaut, -0.19f, 0.25f, false));
    // Hip, 20.5 cm beside center: misses Soldier, hits Juggernaut skirt.
    CHECK_FALSE(hits(EnemyType::Soldier, 0.205f, 0.99f, false));
    CHECK(hits(EnemyType::Juggernaut, 0.205f, 0.99f, false));
    // Far to the side misses Juggernaut too.
    CHECK_FALSE(hits(EnemyType::Juggernaut, 0.40f, 0.99f, false));
    // Head, 15 cm beside center at 1.95 m height: Juggernaut's oversized helmet is hit;
    // once shot off, it's air. On normal Soldier 1.95 m is completely above the head!
    CHECK(hits(EnemyType::Juggernaut, 0.15f, 1.95f, false));
    CHECK_FALSE(hits(EnemyType::Juggernaut, 0.15f, 1.95f, true));
    CHECK(hits(EnemyType::Juggernaut, 0.0f, 1.95f, true)); // head itself remains hittable
    CHECK_FALSE(hits(EnemyType::Soldier, 0.0f, 1.95f, false));
    CHECK_FALSE(hits(EnemyType::Soldier, 0.15f, 1.78f, false));
}

TEST_CASE("Juggernaut: dynamic helmetHpFraction and live-reload enemy HP/helmet updates") {
    const auto values = loadTestValues();
    auto game = newGame(openArea(), values);
    game->setInvulnerable(true);
    game->setEnemiesStandStill(true);
    const int eIdx = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 10.0f}, 0.0f);
    REQUIRE(eIdx >= 0);
    const SoldierState& es = enemy(*game, eIdx);
    REQUIRE(es.helmet);
    CHECK(es.helmetHpFraction == doctest::Approx(1.0f));
    CHECK(es.maxHealth == doctest::Approx(values->juggernaut.health));

    // Shoot helmet once -> helmetHpFraction drops proportionally, health stays untouched.
    const FigurePose pose = computePose(es.figure);
    const Vec3 head = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
    const AimAngles aim = aimAt(*game, head);
    runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 10, aim.yaw, aim.pitch);
    game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    REQUIRE(es.helmet);
    const float fracAfterOneHit = es.helmetHpFraction;
    CHECK(fracAfterOneHit < 1.0f);
    CHECK(fracAfterOneHit > 0.0f);
    CHECK(es.health == doctest::Approx(values->juggernaut.health));

    // Live-reload config with doubled Juggernaut HP & helmet: active Juggernaut scales dynamically
    // while preserving the remaining helmet fraction!
    Values edited = *values;
    edited.juggernaut.health *= 2.0f;
    edited.juggernaut.helmet *= 2.0f;
    game->setValues(std::make_shared<const Values>(edited));
    CHECK(es.maxHealth == doctest::Approx(edited.juggernaut.health));
    CHECK(es.health == doctest::Approx(edited.juggernaut.health));
    CHECK(es.helmetHpFraction == doctest::Approx(fracAfterOneHit).epsilon(0.001));

    // Also verify downward live-reload preserves remaining helmet fraction.
    edited.juggernaut.helmet = 150.0f;
    game->setValues(std::make_shared<const Values>(edited));
    CHECK(es.helmetHpFraction == doctest::Approx(fracAfterOneHit).epsilon(0.001));

    // Break the rest of the helmet -> helmetHpFraction hits 0.0f cleanly.
    int safety = 0;
    while (es.helmet && safety < 60) {
        const FigurePose p2 = computePose(es.figure);
        const Vec3 h2 = transformPoint(p2[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
        const AimAngles a2 = aimAt(*game, h2);
        game->step({BTN_AIM | BTN_FIRE, a2.yaw, a2.pitch});
        ++safety;
        runTicks(*game, BTN_AIM, 25, a2.yaw, a2.pitch);
    }
    CHECK_FALSE(es.helmet);
    CHECK(es.helmetHpFraction == doctest::Approx(0.0f));
}

TEST_CASE("Juggernaut: boss HP, minigun spin-up, sustained fire, cool-down and reload") {
    const auto values = loadTestValues();
    const JuggernautValues& j = values->juggernaut;
    CHECK(j.health >= 1500.0f);
    CHECK(j.helmet >= 400.0f);
    CHECK(j.spinup > 0.2f);
    auto game = newGame(openArea(), values);
    game->setInvulnerable(true);
    game->setEnemiesStandStill(true);
    const int eIdx = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 8.0f}, PI);
    std::vector<int> shots; // tick of each shot
    int heavySteps = 0;
    int spinUpTicks = 0;
    for (int t = 0; t < seconds(35.0f) && static_cast<int>(shots.size()) < j.belt + 5; ++t) {
        game->step({});
        const float aimWeight = enemy(*game, eIdx).figure.aim;
        if (shots.empty() && aimWeight >= 0.58f && aimWeight < 0.95f) ++spinUpTicks;
        for (int k = countEvents(*game, EventKind::EnemyLmg); k > 0; --k) shots.push_back(t);
        heavySteps += countEvents(*game, EventKind::EnemyStepHeavy);
    }
    REQUIRE(static_cast<int>(shots.size()) >= j.belt + 5);
    CHECK(enemy(*game, eIdx).alive);
    CHECK(heavySteps == 0); // standing still (test enemy)
    CHECK(spinUpTicks >= seconds(j.spinup) - 3); // visible/audible spin-up phase before first shot
    auto gap = [&](int after) {
        return static_cast<float>(shots[static_cast<std::size_t>(after)] - shots[static_cast<std::size_t>(after - 1)]) /
               static_cast<float>(TICKS_PER_SECOND);
    };
    // First burst arrives continuously at the fire rate.
    const float burst = static_cast<float>(shots[static_cast<std::size_t>(j.burstCount - 1)] - shots[0]) /
                        static_cast<float>(TICKS_PER_SECOND);
    CHECK(burst == doctest::Approx(static_cast<float>(j.burstCount - 1) * 60.0f / j.fireRate).epsilon(0.05));
    // Then cool-down pause + another minigun spin-up.
    CHECK(gap(j.burstCount) >= 0.85f * j.cooldown + j.spinup - 0.08f);
    CHECK(gap(j.burstCount) <= 1.2f * j.cooldown + j.spinup + 0.15f);
    // After the whole belt, long reload pause + another spin-up.
    CHECK(gap(j.belt) >= j.reload + j.spinup - 0.08f);
    CHECK(gap(j.belt) <= j.reload + j.spinup + 0.55f);
    MESSAGE("Juggernaut: spin-up " << static_cast<float>(spinUpTicks) / 60.0f << " s, burst " << burst << " s, cool-down+spin-up "
                                   << gap(j.burstCount) << " s, reload+spin-up " << gap(j.belt) << " s");
}

TEST_CASE("Juggernaut: walks slowly, and his heavy footsteps are reported") {
    const auto values = loadTestValues();
    auto game = newGame(openArea(), values);
    game->setInvulnerable(true);
    const int eIdx = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 30.0f}, PI);
    const Vec3 start = enemy(*game, eIdx).figure.pos;
    int heavy = 0, normal = 0;
    runTicks(*game, 0, seconds(2.0f)); // spot and start walking
    const Vec3 a = enemy(*game, eIdx).figure.pos;
    for (int t = 0; t < seconds(8.0f); ++t) {
        game->step({});
        heavy += countEvents(*game, EventKind::EnemyStepHeavy);
        normal += countEvents(*game, EventKind::EnemyFootstep);
    }
    const Vec3 b = enemy(*game, eIdx).figure.pos;
    const float speed = flatDist(a, b) / 8.0f;
    MESSAGE("Juggernaut: speed " << speed << " m/s, heavy steps in 8 s: " << heavy);
    CHECK(flatDist(b, {}) < flatDist(start, {})); // gets closer
    CHECK(speed == doctest::Approx(values->juggernaut.walkSpeed).epsilon(0.15));
    CHECK(heavy >= 8);
    CHECK(normal == 0);
}

TEST_CASE("Infiltrator: flanks silently without warning to the back and stabs with knife") {
    const auto values = loadTestValues();
    const InfiltratorValues& inf = values->infiltrator;
    auto game = newGame(openArea(), values);
    game->setArmor(0.0f);
    const int eIdx = game->spawnEnemy(EnemyType::Infiltrator, {0.0f, 0.0f, 30.0f}, PI);
    int warning = -1, stab = -1, hit = -1, firstShot = -1;
    float lateral = 0.0f, closest = 100.0f, fastest = 0.0f;
    float hpBeforeStab = 0.0f, hpAfterStab = 0.0f;
    Vec3 prev = enemy(*game, eIdx).figure.pos;
    for (int t = 0; t < seconds(20.0f) && hit < 0; ++t) {
        const float hp = game->state().player.health;
        game->step({});
        const Vec3 p = enemy(*game, eIdx).figure.pos;
        lateral = std::max(lateral, std::fabs(p.x));
        closest = std::min(closest, flatDist(p, {}));
        fastest = std::max(fastest, flatDist(p, prev) * static_cast<float>(TICKS_PER_SECOND));
        prev = p;
        if (warning < 0 && countEvents(*game, EventKind::EnemyClose) > 0) warning = t;
        if (firstShot < 0 && countEvents(*game, EventKind::EnemySmg) > 0) firstShot = t;
        for (const Event& e : game->events()) {
            if (e.kind != EventKind::EnemyKnife) continue;
            if (stab < 0) stab = t;
            if (e.value == 1) {
                hit = t;
                hpBeforeStab = hp;
                hpAfterStab = game->state().player.health;
            }
        }
    }
    MESSAGE("Infiltrator: warning " << warning << " (expected -1 = removed), first SMG shot after "
                                    << static_cast<float>(firstShot) / 60.0f << " s, stab hits after "
                                    << static_cast<float>(hit) / 60.0f << " s; max lateral dist " << lateral
                                    << " m, top speed " << fastest << " m/s");
    CHECK(lateral > 3.0f); // not on the straight line
    CHECK(fastest > 0.85f * inf.runSpeed);
    CHECK(warning < 0); // warning signal was completely removed
    REQUIRE(hit >= 0);
    CHECK(firstShot >= 0);
    CHECK(closest < inf.knifeRange + 0.6f);
    // Stab deals at least normal knife damage (from behind even backstab damage).
    CHECK(hpBeforeStab - hpAfterStab >= std::min(inf.knifeDamage, hpBeforeStab) - 0.01f);
    // He sneaks: his footsteps are only reported very close and quietly.
    auto quiet = newGame(openArea(), values);
    quiet->setInvulnerable(true);
    quiet->spawnEnemy(EnemyType::Infiltrator, {0.0f, 0.0f, 38.0f}, PI);
    int stepsFar = 0;
    for (int t = 0; t < seconds(2.5f); ++t) {
        quiet->step({});
        stepsFar += countEvents(*quiet, EventKind::EnemyFootstep);
    }
    CHECK(stepsFar == 0);
}

TEST_CASE("Grenadier: grenade in an arc at the player, not at close range, and does not hurt enemies") {
    const auto values = loadTestValues();
    const GrenadierValues& gr = values->grenadier;
    // At 25 m: launch, enemy grenade in flight, explosion near player, damage.
    {
        auto game = newGame(openArea(), values);
        game->setEnemiesStandStill(true);
        game->setArmor(0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, 25.0f}, PI);
        int launch = -1, explosion = -1, combat = -1;
        Vec3 pos;
        bool inFlight = false;
        float highest = 0.0f;
        for (int t = 0; t < seconds(12.0f) && explosion < 0; ++t) {
            game->step({});
            if (combat < 0 && game->enemyInCombat(eIdx)) combat = t;
            if (launch < 0 && countEvents(*game, EventKind::EnemyGrenadeLauncher) > 0) launch = t;
            for (const Grenade& grenade : game->state().grenades) {
                inFlight = inFlight || (grenade.fromEnemy && grenade.kind == GRENADE_LAUNCHER);
                highest = std::max(highest, grenade.pos.y);
            }
            for (const Event& e : game->events()) {
                if (e.kind != EventKind::Explosion) continue;
                explosion = t;
                pos = e.pos;
            }
        }
        REQUIRE(launch >= 0);
        REQUIRE(explosion >= 0);
        const float flight = static_cast<float>(explosion - launch) / 60.0f;
        MESSAGE("Grenadier at 25 m: launch " << static_cast<float>(launch - combat) / 60.0f << " s after spotting, flight "
                                             << flight << " s, apex " << highest << " m, impact "
                                             << flatDist(pos, {}) << " m from player, health after "
                                             << game->state().player.health);
        CHECK(inFlight);
        CHECK(launch - combat >= seconds(gr.aimTime) - 2); // visibly aims first
        CHECK(flight > 0.6f);                              // time to dodge
        CHECK(flight < 3.0f);                              // flat arc
        CHECK(flatDist(pos, {}) <= gr.spread * 1.5f + 1.0f);
        CHECK(game->state().player.health < values->player.maxHealth);
        CHECK(enemy(*game, eIdx).health == doctest::Approx(gr.health));
    }
    // Closer than minRange he does not fire.
    {
        auto game = newGame(openArea(), values);
        game->setEnemiesStandStill(true);
        game->setInvulnerable(true);
        game->spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, gr.rangeMin - 3.0f}, PI);
        int launches = 0;
        for (int t = 0; t < seconds(10.0f); ++t) {
            game->step({});
            launches += countEvents(*game, EventKind::EnemyGrenadeLauncher);
        }
        CHECK(launches == 0);
    }
    // Free to move, he backs away when the player is too close.
    {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        const int eIdx = game->spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, 5.0f}, PI);
        runTicks(*game, 0, seconds(6.0f));
        CHECK(flatDist(enemy(*game, eIdx).figure.pos, {}) > gr.rangeMin);
    }
    // A soldier right next to the player stays unharmed (enemy grenades do not hurt enemies).
    {
        auto game = newGame(openArea(), values);
        game->setEnemiesStandStill(true);
        game->setInvulnerable(true);
        game->spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, 25.0f}, PI);
        const int neighbor = game->spawnEnemy(EnemyType::Soldier, {1.2f, 0.0f, 0.5f}, 0.0f);
        int explosions = 0;
        float closest = 100.0f;
        for (int t = 0; t < seconds(14.0f); ++t) {
            game->step({});
            for (const Event& e : game->events()) {
                if (e.kind != EventKind::Explosion) continue;
                ++explosions;
                closest = std::min(closest, length(e.pos - (enemy(*game, neighbor).figure.pos + Vec3{0.0f, 0.9f, 0.0f})));
            }
        }
        MESSAGE("Grenadier: " << explosions << " explosions in 14 s, closest " << closest << " m from Soldier");
        REQUIRE(explosions >= 2);
        CHECK(closest < gr.radius); // he stood inside the explosion radius
        CHECK(enemy(*game, neighbor).health == doctest::Approx(values->soldier.health));
    }
}

TEST_CASE("Grenadier: stepping behind a wall just beside the last seen spot still gets hit") {
    const auto values = loadTestValues();
    const GrenadierValues& gr = values->grenadier;
    // Player stands beside the end of a 3 m high wall, Grenadier spots him. Then player steps
    // two paces to the side behind the wall (like in real play: just beside where he was seen).
    auto game = newGame(openArea({wall({2.6f, 1.5f, 2.0f}, {4.0f, 3.0f, 0.4f})}), values);
    game->setEnemiesStandStill(true);
    game->setInvulnerable(true);
    const int eIdx = game->spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, 26.0f}, PI);
    int t = 0;
    for (; t < seconds(3.0f) && !game->enemyInCombat(eIdx); ++t) game->step({});
    REQUIRE(game->enemyInCombat(eIdx));
    game->teleportPlayer({1.8f, 0.0f, 0.8f}, 0.0f); // 1.2 m behind the wall, 2 m beside the old spot
    int explosions = 0, hits = 0, launches = 0;
    for (t = 0; t < seconds(gr.noSightMaxTime + 6.0f); ++t) {
        game->step({});
        launches += countEvents(*game, EventKind::EnemyGrenadeLauncher);
        explosions += countEvents(*game, EventKind::Explosion);
        hits += playerHit(*game) ? 1 : 0;
    }
    CHECK_FALSE(visibleFromEnemy(*game, eIdx)); // he did not see the player the whole time
    CHECK(launches == explosions);
    MESSAGE("Grenadier against player behind wall: " << explosions << " explosions, " << hits << " reached player");
    CHECK(explosions >= 1);
    // Grenade aims at the last seen spot (here in the open beside the wall);
    // the explosion reaches around the corner. Cover only helps beyond the explosion radius.
    CHECK(hits >= 1);
}

TEST_CASE("Grenadier: if player stands behind a low wall, the grenade arcs high over it") {
    const auto values = loadTestValues();
    const GrenadierValues& gr = values->grenadier;
    // 1.2 m high wall one meter in front of the player: Grenadier only sees the head. Flat arc would
    // hit the front of the wall (protecting the player), so he must use the high arc.
    auto game = newGame(openArea({wall({0.0f, 0.6f, 1.0f}, {8.0f, 1.2f, 0.3f})}), values);
    game->setEnemiesStandStill(true);
    game->setInvulnerable(true);
    const int eIdx = game->spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, 25.0f}, PI);
    int launch = -1, explosion = -1, hits = 0;
    float highest = 0.0f;
    Vec3 pos;
    for (int t = 0; t < seconds(14.0f) && explosion < 0; ++t) {
        game->step({});
        if (launch < 0 && countEvents(*game, EventKind::EnemyGrenadeLauncher) > 0) launch = t;
        for (const Grenade& grenade : game->state().grenades) highest = std::max(highest, grenade.pos.y);
        for (const Event& e : game->events()) {
            if (e.kind != EventKind::Explosion) continue;
            explosion = t;
            pos = e.pos;
        }
        hits += playerHit(*game) ? 1 : 0;
    }
    REQUIRE(game->enemyInCombat(eIdx));
    REQUIRE(launch >= 0);
    REQUIRE(explosion >= 0);
    const float flight = static_cast<float>(explosion - launch) / 60.0f;
    MESSAGE("Grenadier over low wall: flight " << flight << " s, apex " << highest << " m, impact at z = "
                                               << pos.z << " (wall is at z = 1), " << hits
                                               << "x damage on player");
    CHECK(highest > 8.0f);          // the high arc
    CHECK(flight > 2.5f);           // long in flight: time to run away
    CHECK(pos.z < 0.85f);           // landed on player's side
    CHECK(flatDist(pos, {}) <= gr.spread * 1.5f + 1.0f);
    CHECK(hits >= 1);
}

TEST_CASE("Sniper: sees farther than a Soldier, aims first (aimWeight = glint), shoots, cycles bolt") {
    const auto values = loadTestValues();
    const SniperValues& sn = values->sniperEnemy;
    const float dist = 65.0f;
    REQUIRE(dist > values->soldier.sightRange);
    REQUIRE(dist < sn.sightRange);
    // Counter-check: a Soldier does not notice the player at this distance.
    {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({0.0f, 0.0f, -35.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 30.0f}, PI);
        runTicks(*game, 0, seconds(6.0f));
        CHECK_FALSE(game->enemyInCombat(eIdx));
    }
    auto game = newGame(openArea(), values);
    game->setInvulnerable(true);
    game->setEnemiesStandStill(true);
    game->teleportPlayer({0.0f, 0.0f, -35.0f}, 0.0f);
    const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 30.0f}, PI);
    const SoldierState& es = enemy(*game, eIdx);
    std::vector<int> shots;
    int combat = -1, glintBeforeFirstShot = 0, glintShortlyAfterShot = 0, hits = 0;
    for (int t = 0; t < seconds(40.0f) && shots.size() < 6; ++t) {
        game->step({});
        if (combat < 0 && game->enemyInCombat(eIdx)) combat = t;
        const bool glints = es.figure.aim >= 0.8f; // renderer draws scope glint from here
        if (shots.empty() && glints) ++glintBeforeFirstShot;
        if (!shots.empty() && t - shots.back() == seconds(1.0f) && glints) ++glintShortlyAfterShot;
        if (countEvents(*game, EventKind::EnemySniper) > 0) {
            shots.push_back(t);
            hits += playerHit(*game) ? 1 : 0;
        }
    }
    REQUIRE(combat >= 0);
    REQUIRE(shots.size() == 6);
    const float warning = static_cast<float>(glintBeforeFirstShot) / 60.0f;
    const float gap = static_cast<float>(shots[1] - shots[0]) / 60.0f;
    MESSAGE("Sniper at " << dist << " m: spotted after " << static_cast<float>(combat) / 60.0f << " s, first shot after "
                         << static_cast<float>(shots[0]) / 60.0f << " s, preceded by " << warning
                         << " s glint; between two shots " << gap << " s; " << hits
                         << " of 6 shots hit stationary player");
    // Warning: scope glints at least for aimTime before the shot fires.
    CHECK(warning >= sn.aimTime - 0.05f);
    CHECK(warning <= sn.aimTime + 0.6f);
    // While cycling bolt he lowers the rifle: one second after the shot no glint.
    CHECK(glintShortlyAfterShot == 0);
    // Between two shots: bolt cycle plus re-aiming.
    CHECK(gap >= 0.9f * sn.boltTime + sn.aimTime - 0.05f);
    CHECK(gap <= 1.2f * sn.boltTime + sn.aimTime + 0.8f);
    CHECK(es.figure.pos.z == doctest::Approx(30.0f).epsilon(0.05)); // he stays at his post
}

TEST_CASE("Sniper: running gets hit much less often than standing still") {
    const auto values = loadTestValues();
    const SniperValues& sn = values->sniperEnemy;
    // buttons: what the player does; turns around every 3 s (to stay on the area).
    auto ratio = [&](std::uint32_t buttons, int* shotsOut) {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({0.0f, 0.0f, -30.0f}, 0.0f);
        game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 30.0f}, PI);
        int shots = 0, hits = 0;
        for (int t = 0; t < seconds(240.0f) && shots < 40; ++t) {
            const float yaw = (t / seconds(3.0f)) % 2 == 0 ? 0.5f * PI : -0.5f * PI; // back and forth perpendicular to sniper
            game->step({buttons, buttons != 0 ? yaw : 0.0f, 0.0f});
            if (countEvents(*game, EventKind::EnemySniper) > 0) {
                ++shots;
                hits += playerHit(*game) ? 1 : 0;
            }
        }
        *shotsOut = shots;
        return shots > 0 ? static_cast<float>(hits) / static_cast<float>(shots) : -1.0f;
    };
    int nStill = 0, nWalk = 0, nSprint = 0;
    const float still = ratio(0, &nStill);
    const float walk = ratio(BTN_FORWARD, &nWalk);
    const float sprint = ratio(BTN_FORWARD | BTN_SPRINT, &nSprint);
    MESSAGE("Sniper hit rate over " << nStill << " shots each: standing " << still << " (target " << sn.hitStill
                                    << "), walking " << walk << " (target " << sn.hitMoving << "), sprinting "
                                    << sprint << " (target " << sn.hitSprinting << ")");
    REQUIRE(nStill == 40);
    REQUIRE(nWalk == 40);
    REQUIRE(nSprint == 40);
    CHECK(still == doctest::Approx(sn.hitStill).epsilon(0.2));
    CHECK(walk < still - 0.2f);
    CHECK(sprint < walk);
    CHECK(sprint <= sn.hitSprinting + 0.15f);
}

TEST_CASE("Sniper: when player gets too close, he retreats") {
    const auto values = loadTestValues();
    auto game = newGame(openArea(), values);
    game->setInvulnerable(true);
    const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 7.0f}, PI);
    runTicks(*game, 0, seconds(6.0f));
    const float dist = flatDist(enemy(*game, eIdx).figure.pos, {});
    MESSAGE("Sniper that stood 7 m in front of player is " << dist << " m away after 6 s");
    CHECK(dist > values->sniperEnemy.fleeDistance);
}

// Ammar, 2026-11-25: "When I am inside a building, the Sniper should not rush in. He should keep his distance
// and try to snipe me from afar."
namespace {

struct SniperMetrics {
    int snipers = 0;            // how many snipers were in the game
    int ticksInBuilding = 0;    // how many ticks any sniper stood inside a building
    float closest = 1.0e9f;     // closest a sniper got to the player
    float tooClose = 0.0f;      // meters closer than allowed (0 = never)
    float atEnd = 1.0e9f;       // closest sniper at the end
    int shots = 0, hits = 0;
    float shotDistMin = 1.0e9f, shotDistMax = 0.0f;
    int playerShots = 0;        // how many times the player fired
};

// A real wave 3 with Snipers and Soldiers on the industrial map. Player stands invulnerable and still.
// before: stand at spawn in the yard for this many seconds (snipers see him there), then teleport to `pos`.
// Measurement starts after teleporting. buttons: what the player does (e.g. BTN_FIRE: shoots inside building).
SniperMetrics measureSniper(std::uint32_t seed, Vec3 pos, float before, float duration, std::uint32_t buttons = 0) {
    const auto values = valuesWith([](Values& v) {
        v.waves.sniperFromWave = 1;
        v.waves.sniperEvery = 1;
        v.waves.sniperMax = 3;
        // Allow all enemies of the wave simultaneously: player kills nobody, otherwise the rest never spawn.
        v.waves.maxActive = v.waves.maxActiveLate = 64;
        v.waves.juggernautFromWave = v.waves.infiltratorFromWave = v.waves.grenadierFromWave = 99;
    });
    const Map map = buildIndustrialMap();
    Game game(map, values, seed);
    game.setInvulnerable(true);
    if (before <= 0.0f) game.teleportPlayer(pos, 0.0f);
    game.startWave(3);
    if (before > 0.0f) {
        runTicks(game, 0, seconds(before));
        game.teleportPlayer(pos, 0.0f);
    }
    // Allowed: never closer than holdDist; if already closer at start of measurement, not even closer.
    // (Checked with 3 m margin: needs 2 m to turn away, plus avoids other enemies.)
    const float hold = values->sniperEnemy.holdDistance;
    std::vector<float> limit;
    SniperMetrics m;
    for (int t = 0; t < seconds(duration); ++t) {
        // Shooting: 2 s bursts, then reload and 1 s pause.
        std::uint32_t now = buttons;
        if ((buttons & BTN_FIRE) != 0) {
            if (t % seconds(3.0f) >= seconds(2.0f)) now &= ~static_cast<std::uint32_t>(BTN_FIRE);
            if (t % seconds(3.0f) == seconds(2.0f)) now = BTN_RELOAD;
        }
        game.step({now, 0.0f, 0.0f});
        m.playerShots += countEvents(game, EventKind::Shot);
        const Vec3 player = game.state().player.pos;
        const auto& soldiers = game.state().soldiers;
        limit.resize(soldiers.size(), -1.0f);
        for (std::size_t i = 0; i < soldiers.size(); ++i) {
            const SoldierState& s = soldiers[i];
            if (s.type != EnemyType::Sniper || !s.alive) continue;
            const float d = flatDist(s.figure.pos, player);
            if (limit[i] < 0.0f) {
                limit[i] = std::min(d, hold);
                ++m.snipers;
            }
            m.closest = std::min(m.closest, d);
            if (t == seconds(duration) - 1) m.atEnd = std::min(m.atEnd, d);
            m.tooClose = std::max(m.tooClose, limit[i] - d);
            bool inside = false;
            for (const Building& bld : map.buildings) inside = inside || bld.contains(s.figure.pos);
            m.ticksInBuilding += inside ? 1 : 0;
        }
        for (const Event& e : game.events()) {
            if (e.kind != EventKind::EnemySniper) continue;
            ++m.shots;
            m.hits += playerHit(game) ? 1 : 0;
            const float dist = flatDist(e.pos, player);
            m.shotDistMin = std::min(m.shotDistMin, dist);
            m.shotDistMax = std::max(m.shotDistMax, dist);
        }
    }
    return m;
}

struct SniperSpot {
    const char* name;
    Vec3 pos;
};
// Spots in the two buildings: hidden behind shelves in the hall, in the office (ground floor and 1st floor),
// and in the hall 5 m behind the big gate (visible from the yard).
const SniperSpot SNIPER_SPOTS[] = {{"Hall, behind shelves", {-4.0f, 0.0f, -34.0f}},
                                   {"Office, ground floor", {-47.0f, 0.0f, -16.0f}},
                                   {"Office, 1st floor", {-47.0f, 3.5f, -16.0f}},
                                   {"Hall, behind big gate", {-6.0f, 0.0f, -20.0f}}};

void logSniperMetrics(const char* label, const char* name, std::uint32_t seed, const SniperMetrics& m) {
    MESSAGE(std::string(label) << ", " << std::string(name) << ", seed " << seed << ": " << m.snipers << " Snipers, " << m.ticksInBuilding
                << " ticks inside building, closest to player " << m.closest << " m (closer than allowed: "
                << m.tooClose << " m), at end " << m.atEnd << " m, " << m.shots
                << " shots (" << m.hits << " hits) from " << (m.shots > 0 ? m.shotDistMin : 0.0f) << " to "
                << m.shotDistMax << " m");
}

} // namespace

TEST_CASE("Sniper: if player starts inside a building, Sniper stays outside and keeps distance") {
    int shotsAtGate = 0;
    for (const SniperSpot& o : SNIPER_SPOTS) {
        for (std::uint32_t seed : {3u, 11u}) {
            CAPTURE(o.name);
            CAPTURE(seed);
            // 150 s: long enough for all enemies to learn player's position (contactAfter) and for
            // Sniper to go investigate after 30 s without sight.
            const SniperMetrics m = measureSniper(seed, o.pos, 0.0f, 150.0f);
            logSniperMetrics("Inside from start", o.name, seed, m);
            CHECK(m.snipers >= 2);
            CHECK(m.ticksInBuilding == 0);
            CHECK(m.tooClose < 3.0f);
            if (o.pos.z == -20.0f) shotsAtGate += m.shots;
        }
    }
    // He tries from afar: anyone standing behind the open gate gets shot at from outside.
    CHECK(shotsAtGate > 0);
}

TEST_CASE("Sniper: even when player shoots inside building (revealing himself), Sniper stays outside") {
    // Every unsuppressed shot reveals the player's position to enemies.
    int shotsAtGate = 0;
    for (const SniperSpot& o : SNIPER_SPOTS) {
        for (std::uint32_t seed : {3u, 11u}) {
            CAPTURE(o.name);
            CAPTURE(seed);
            const SniperMetrics m = measureSniper(seed, o.pos, 0.0f, 150.0f, BTN_FIRE);
            logSniperMetrics("Inside and shooting", o.name, seed, m);
            MESSAGE("  player fired " << m.playerShots << " times");
            CHECK(m.playerShots > 50);
            CHECK(m.snipers >= 2);
            CHECK(m.ticksInBuilding == 0);
            CHECK(m.tooClose < 3.0f);
            if (o.pos.z == -20.0f) shotsAtGate += m.shots;
        }
    }
    CHECK(shotsAtGate > 0);
}

TEST_CASE("Sniper: if player enters a building in front of him, Sniper does not chase inside") {
    for (const SniperSpot& o : SNIPER_SPOTS) {
        for (std::uint32_t seed : {3u, 11u}) {
            CAPTURE(o.name);
            CAPTURE(seed);
            // 60 s in the yard (snipers see him and shoot), then inside building: measure 120 s.
            const SniperMetrics m = measureSniper(seed, o.pos, 60.0f, 120.0f);
            logSniperMetrics("First in yard, then inside", o.name, seed, m);
            CHECK(m.snipers >= 2);
            CHECK(m.ticksInBuilding == 0);
            CHECK(m.tooClose < 3.0f);
        }
    }
}

TEST_CASE("New enemies: XP per type, and Juggernaut always drops an armor plate") {
    const auto values = loadTestValues();
    struct Case {
        EnemyType type;
        int xp;
    };
    const Case cases[] = {{EnemyType::Juggernaut, values->juggernaut.xpKill},
                          {EnemyType::Infiltrator, values->infiltrator.xpKill},
                          {EnemyType::Grenadier, values->grenadier.xpKill},
                          {EnemyType::Sniper, values->sniperEnemy.xpKill}};
    for (const Case& c : cases) {
        CAPTURE(static_cast<int>(c.type));
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        // Enemy faces away; knife from behind (Juggernaut takes multiple stabs).
        const int eIdx = game->spawnEnemy(c.type, {0.0f, 0.0f, 1.5f}, 0.0f);
        int xp = 0;
        bool killReported = false;
        bool plate = false; // was a plate ever on the ground? (Player stands next to it and picks it up immediately.)
        for (int stab = 0; stab < 120 && enemy(*game, eIdx).alive; ++stab) {
            const AimAngles aim = aimAt(*game, enemy(*game, eIdx).figure.pos + Vec3{0.0f, 1.2f, 0.0f});
            for (int t = 0; t < seconds(values->knife.duration) + 30; ++t) {
                game->step({t == 0 ? BTN_KNIFE : 0u, aim.yaw, 0.0f});
                for (const LootDrop& b : game->state().loot) plate = plate || b.kind == LOOT_PLATE;
                plate = plate || countEvents(*game, EventKind::Pickup) > 0;
                for (const ProgressEvent& e : game->progressEvents()) {
                    if (e.kind != ProgressEvent::Kind::Kill) continue;
                    killReported = true;
                    xp = e.xp;
                    CHECK(e.enemy == c.type);
                }
            }
        }
        CHECK_FALSE(enemy(*game, eIdx).alive);
        CHECK(killReported);
        CHECK(xp == c.xp);
        if (c.type == EnemyType::Juggernaut) CHECK(plate);
    }
}

TEST_CASE("New enemies: a bot round with all four types completes and replays identically") {
    // All four appear in wave 1 already (as Ammar can configure for testing).
    const auto values = valuesWith([](Values& v) {
        v.waves.juggernautFromWave = v.waves.infiltratorFromWave = v.waves.grenadierFromWave = v.waves.sniperFromWave = 1;
    });
    const int ticks = 60 * 140; // 20 s prep, then 120 s combat
    const Recording rec = generateCombatRecording(values, 3, ticks, "wellen");
    struct Result {
        std::uint64_t checksum = 0;
        int kills = 0, lmg = 0, smg = 0, sniper = 0, grenades = 0, stabs = 0, warnings = 0, heavySteps = 0;
        int per[ENEMY_TYPE_COUNT] = {};
        int inCombat[ENEMY_TYPE_COUNT] = {};           // how many noticed the player
        float maxTravel[ENEMY_TYPE_COUNT] = {};        // from gate
        float closestToPlayer[ENEMY_TYPE_COUNT] = {};  // smallest distance to player
        float atEnd = 0.0f;                            // player health at end
        int wave = 0;
    };
    auto play = [&]() {
        Result r;
        Game game(buildIndustrialMap(), values, rec.seed, loadoutFromText(rec.build));
        std::vector<Vec3> start;
        std::vector<char> wasAlive, fought;
        for (float& n : r.closestToPlayer) n = 1000.0f;
        for (int t = 0; t < ticks; ++t) {
            game.step(rec.forTick(static_cast<std::size_t>(t)));
            r.lmg += countEvents(game, EventKind::EnemyLmg);
            r.smg += countEvents(game, EventKind::EnemySmg);
            r.sniper += countEvents(game, EventKind::EnemySniper);
            r.grenades += countEvents(game, EventKind::EnemyGrenadeLauncher);
            r.stabs += countEvents(game, EventKind::EnemyKnife);
            r.warnings += countEvents(game, EventKind::EnemyClose);
            r.heavySteps += countEvents(game, EventKind::EnemyStepHeavy);
            const auto& soldiers = game.state().soldiers;
            start.resize(soldiers.size());
            wasAlive.resize(soldiers.size(), 0);
            fought.resize(soldiers.size(), 0);
            const Vec3 player = game.state().player.pos;
            for (std::size_t i = 0; i < soldiers.size(); ++i) {
                const int type = static_cast<int>(soldiers[i].type);
                if (soldiers[i].alive && !wasAlive[i]) { // newly spawned (even in a dead enemy's slot)
                    start[i] = soldiers[i].figure.pos;
                    fought[i] = 0;
                    ++r.per[type];
                }
                wasAlive[i] = soldiers[i].alive ? 1 : 0;
                if (!soldiers[i].alive) continue;
                r.maxTravel[type] = std::max(r.maxTravel[type], flatDist(soldiers[i].figure.pos, start[i]));
                r.closestToPlayer[type] = std::min(r.closestToPlayer[type], flatDist(soldiers[i].figure.pos, player));
                if (!fought[i] && game.enemyInCombat(static_cast<int>(i))) {
                    fought[i] = 1;
                    ++r.inCombat[type];
                }
            }
        }
        r.atEnd = game.state().player.health;
        r.wave = game.state().waves.wave;
        r.kills = game.state().hud.kills;
        r.checksum = game.checksum();
        return r;
    };
    const Result a = play();
    const Result b = play();
    MESSAGE("Bot round, 120 s combat: " << a.kills << " kills, wave " << a.wave << ", health at end " << a.atEnd
                                        << "; spawned: Juggernauts " << a.per[3] << ", Infiltrators "
                                        << a.per[4] << ", Grenadiers " << a.per[5] << ", Snipers " << a.per[6] << "; LMG shots "
                                        << a.lmg << ", SMG shots " << a.smg << ", Sniper shots " << a.sniper << ", grenades "
                                        << a.grenades << ", knife stabs " << a.stabs << ", warnings " << a.warnings
                                        << ", heavy steps " << a.heavySteps);
    MESSAGE("Max travel from gate (m): Juggernaut " << a.maxTravel[3] << ", Infiltrator " << a.maxTravel[4]
                                                    << ", Grenadier " << a.maxTravel[5] << ", Sniper "
                                                    << a.maxTravel[6]);
    MESSAGE("Closest distance to player (m): Juggernaut " << a.closestToPlayer[3] << ", Infiltrator "
                                                          << a.closestToPlayer[4] << ", Grenadier "
                                                          << a.closestToPlayer[5] << ", Sniper "
                                                          << a.closestToPlayer[6]);
    MESSAGE("Noticed player: Juggernaut " << a.inCombat[3] << " of " << a.per[3] << ", Infiltrator " << a.inCombat[4]
                                          << " of " << a.per[4] << ", Grenadier " << a.inCombat[5] << " of "
                                          << a.per[5] << ", Sniper " << a.inCombat[6] << " of " << a.per[6]);
    CHECK(a.checksum == b.checksum);
    CHECK(a.kills == b.kills);
    // Every type spawned and moving away from the gate (nobody stuck at entrance).
    for (EnemyType type : {EnemyType::Juggernaut, EnemyType::Infiltrator, EnemyType::Grenadier, EnemyType::Sniper}) {
        CAPTURE(static_cast<int>(type));
        CHECK(a.per[static_cast<int>(type)] >= 1);
        CHECK(a.maxTravel[static_cast<int>(type)] > 5.0f);
    }
    CHECK(a.heavySteps > 0);
}

TEST_CASE("New enemies: on the industrial map all four find the player and attack in their own way") {
    // Wave 1 with one of each of the four new enemies. Player stands invulnerable at spawn doing nothing;
    // we count what the enemies do over three minutes.
    const auto values = valuesWith([](Values& v) {
        v.waves.juggernautFromWave = v.waves.infiltratorFromWave = v.waves.grenadierFromWave = v.waves.sniperFromWave = 1;
    });
    Game game(buildIndustrialMap(), values, 9);
    game.setInvulnerable(true);
    game.startWave(1);
    int lmg = 0, smg = 0, sniper = 0, grenades = 0, stabs = 0, stabHits = 0, warnings = 0, heavy = 0;
    int firstLmg = -1, firstSmg = -1, firstSniper = -1, firstGrenade = -1, firstStab = -1, firstWarning = -1;
    int explosionsClose = 0, sniperHits = 0;
    float sniperDist = 0.0f, grenadierDist = 0.0f;
    const Vec3 player = game.state().player.pos;
    for (int t = 0; t < seconds(180.0f); ++t) {
        game.step({});
        for (const Event& e : game.events()) {
            const float dist = flatDist(e.pos, player);
            switch (e.kind) {
            case EventKind::EnemyLmg:
                ++lmg;
                if (firstLmg < 0) firstLmg = t;
                break;
            case EventKind::EnemySmg:
                ++smg;
                if (firstSmg < 0) firstSmg = t;
                break;
            case EventKind::EnemySniper:
                ++sniper;
                sniperHits += playerHit(game) ? 1 : 0;
                sniperDist = std::max(sniperDist, dist);
                if (firstSniper < 0) firstSniper = t;
                break;
            case EventKind::EnemyGrenadeLauncher:
                ++grenades;
                grenadierDist = std::max(grenadierDist, dist);
                if (firstGrenade < 0) firstGrenade = t;
                break;
            case EventKind::EnemyKnife:
                ++stabs;
                stabHits += e.value == 1 ? 1 : 0;
                if (firstStab < 0) firstStab = t;
                break;
            case EventKind::EnemyClose:
                ++warnings;
                if (firstWarning < 0) firstWarning = t;
                break;
            case EventKind::EnemyStepHeavy: ++heavy; break;
            case EventKind::Explosion: explosionsClose += dist < values->grenadier.radius ? 1 : 0; break;
            default: break;
            }
        }
    }
    auto sec = [](int tick) { return tick < 0 ? -1.0f : static_cast<float>(tick) / 60.0f; };
    MESSAGE("Industrial map, 3 minutes, player at spawn:");
    MESSAGE("  Juggernaut: " << lmg << " LMG shots (first after " << sec(firstLmg) << " s), " << heavy << " heavy steps");
    MESSAGE("  Infiltrator: warning " << warnings << "x (first after " << sec(firstWarning) << " s), " << smg
                                      << " SMG shots (first after " << sec(firstSmg) << " s), " << stabs << " stabs, "
                                      << stabHits << " hits (first after " << sec(firstStab) << " s)");
    MESSAGE("  Grenadier: " << grenades << " grenades (first after " << sec(firstGrenade) << " s, from up to " << grenadierDist
                            << " m), " << explosionsClose << " explosions closer than " << values->grenadier.radius << " m");
    MESSAGE("  Sniper: " << sniper << " shots (first after " << sec(firstSniper) << " s, from up to " << sniperDist
                         << " m), " << sniperHits << " hits");
    CHECK(lmg > 0);
    CHECK(heavy > 0);
    CHECK(warnings == 0); // Infiltrator warning signal was removed
    CHECK(stabs > 0);
    CHECK(grenades > 0);
    CHECK(explosionsClose > 0);
    CHECK(sniper > 0);
    // Sniper keeps distance, Grenadier stays outside his minRange.
    CHECK(sniperDist > values->sniperEnemy.fleeDistance);
    CHECK(grenadierDist >= values->grenadier.rangeMin);
}

// ---------------------------------------------------------------------------
// Co-op (how Ammar's online solo also runs): same game core, via player slots, snapshots and event packets.
// ---------------------------------------------------------------------------

TEST_CASE("New enemies in Co-op: two players, all four attack, and every run is identical") {
    const auto values = valuesWith([](Values& v) {
        v.waves.juggernautFromWave = v.waves.infiltratorFromWave = v.waves.grenadierFromWave = v.waves.sniperFromWave = 1;
    });
    struct Result {
        std::uint64_t checksum = 0;
        int lmg = 0, smg = 0, sniper = 0, grenades = 0, stabs = 0, warnings = 0, heavy = 0, explosionsClose = 0;
        int per[ENEMY_TYPE_COUNT] = {};
        int juggernautBulk = 0, othersBulk = 0;
    };
    auto play = [&]() {
        Result r;
        Loadout lo;
        Game game(buildIndustrialMap(), values, 42, lo);
        game.enableCoop(true);
        REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(game.addCoopPlayer(1, "Freund", lo));
        game.setInvulnerable(true);
        game.startWave(1);
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        std::vector<char> wasAlive;
        for (int t = 0; t < seconds(150.0f); ++t) {
            game.stepCoop(inp, active);
            const Vec3 a = game.stateForPlayer(0).player.pos, b = game.stateForPlayer(1).player.pos;
            for (const Event& ev : game.events()) {
                r.lmg += ev.kind == EventKind::EnemyLmg ? 1 : 0;
                r.smg += ev.kind == EventKind::EnemySmg ? 1 : 0;
                r.sniper += ev.kind == EventKind::EnemySniper ? 1 : 0;
                r.grenades += ev.kind == EventKind::EnemyGrenadeLauncher ? 1 : 0;
                r.stabs += ev.kind == EventKind::EnemyKnife ? 1 : 0;
                r.warnings += ev.kind == EventKind::EnemyClose ? 1 : 0;
                r.heavy += ev.kind == EventKind::EnemyStepHeavy ? 1 : 0;
                if (ev.kind == EventKind::Explosion &&
                    std::min(flatDist(ev.pos, a), flatDist(ev.pos, b)) < values->grenadier.radius) {
                    ++r.explosionsClose;
                }
                // Infiltrator warning only goes to the hunted player; everything else is heard by all.
                if (ev.kind == EventKind::EnemyClose) CHECK(ev.player >= 0);
            }
            const auto& soldiers = game.state().soldiers;
            wasAlive.resize(soldiers.size(), 0);
            for (std::size_t i = 0; i < soldiers.size(); ++i) {
                if (soldiers[i].alive && !wasAlive[i]) {
                    ++r.per[static_cast<int>(soldiers[i].type)];
                    if (soldiers[i].figure.bulk > 0.0f) ++(soldiers[i].type == EnemyType::Juggernaut ? r.juggernautBulk : r.othersBulk);
                }
                wasAlive[i] = soldiers[i].alive ? 1 : 0;
            }
        }
        r.checksum = game.checksum();
        return r;
    };
    const Result a = play();
    const Result b = play();
    MESSAGE("Co-op, 2 players, 150 s: spawned Juggernauts " << a.per[3] << ", Infiltrators " << a.per[4] << ", Grenadiers "
                                                              << a.per[5] << ", Snipers " << a.per[6] << "; LMG shots " << a.lmg
                                                              << ", SMG shots " << a.smg << ", Sniper shots " << a.sniper
                                                              << ", grenades " << a.grenades << " (" << a.explosionsClose
                                                              << " close to a player), knife stabs " << a.stabs
                                                              << ", warnings " << a.warnings << ", heavy steps "
                                                              << a.heavy);
    CHECK(a.checksum == b.checksum);
    for (EnemyType type : {EnemyType::Juggernaut, EnemyType::Infiltrator, EnemyType::Grenadier, EnemyType::Sniper}) {
        CAPTURE(static_cast<int>(type));
        CHECK(a.per[static_cast<int>(type)] >= 1);
    }
    CHECK(a.juggernautBulk == a.per[static_cast<int>(EnemyType::Juggernaut)]);
    CHECK(a.othersBulk == 0);
    CHECK(a.lmg > 0);
    CHECK(a.heavy > 0);
    CHECK(a.sniper > 0);
    CHECK(a.grenades > 0);
    CHECK(a.explosionsClose > 0);
    CHECK(a.stabs > 0);
    CHECK(a.warnings == 0); // Infiltrator warning signal was removed
}

TEST_CASE("New enemies in Co-op: Grenadier's grenade hurts the player he shoots at") {
    const auto values = loadTestValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 99, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Freund", lo));
    game.stopWaves();
    game.setEnemiesStandStill(true);
    const PlayerState before = game.stateForPlayer(0).player;
    // A spot 15 to 30 m from player with clear line of sight (map has obstacles; try a few angles).
    int eIdx = -1;
    for (float angle = 0.0f; angle < 6.2f && eIdx < 0; angle += 0.39f) {
        const Vec3 pos = before.pos + Vec3{std::sin(angle) * 20.0f, 0.0f, std::cos(angle) * 20.0f};
        if (!game.visibleFromPlayer(pos + Vec3{0.0f, 1.6f, 0.0f})) continue;
        eIdx = game.spawnEnemy(EnemyType::Grenadier, pos, angle + PI);
        if (eIdx >= 0 && flatDist(enemy(game, eIdx).figure.pos, before.pos) < 12.0f) eIdx = -2; // slid too close
    }
    REQUIRE(eIdx >= 0);
    std::array<Input, MAX_COOP_PLAYERS> inp{};
    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    int launches = 0, explosions = 0;
    bool grenadeInSnapshot = false;
    for (int t = 0; t < seconds(20.0f) && explosions == 0; ++t) {
        game.stepCoop(inp, active);
        launches += countEvents(game, EventKind::EnemyGrenadeLauncher);
        explosions += countEvents(game, EventKind::Explosion);
        for (const Grenade& grenade : game.stateForPlayer(1).grenades) {
            grenadeInSnapshot = grenadeInSnapshot || (grenade.fromEnemy && grenade.kind == GRENADE_LAUNCHER);
        }
    }
    REQUIRE(launches >= 1);
    REQUIRE(explosions >= 1);
    CHECK(grenadeInSnapshot); // other player also sees the grenade flying
    const PlayerState after = game.stateForPlayer(0).player;
    MESSAGE("Co-op: hit player's armor " << before.armor << " -> " << after.armor << ", health "
                                                        << before.health << " -> " << after.health);
    CHECK(after.armor + after.health < before.armor + before.health);
    CHECK(enemy(game, eIdx).health == doctest::Approx(values->grenadier.health)); // he himself stays unharmed
}

TEST_CASE("New enemies in Net: type, bulk figure, aimWeight (glint) and enemy grenade arrive at client") {
    PacketSnapshot snap;
    const EnemyType types[] = {EnemyType::Juggernaut, EnemyType::Infiltrator, EnemyType::Grenadier, EnemyType::Sniper};
    for (std::uint16_t i = 0; i < 4; ++i) {
        PacketSnapshot::EnemyEntry e;
        e.index = i;
        e.state.type = types[i];
        e.state.helmet = types[i] == EnemyType::Juggernaut;
        e.state.health = 700.0f;
        e.state.figure.pos = {static_cast<float>(i), 0.0f, 5.0f};
        e.state.figure.aim = types[i] == EnemyType::Sniper ? 1.0f : 0.3f;
        e.state.figure.bulk = enemyBulk(types[i]);
        snap.enemies.push_back(e);
    }
    Grenade grenade;
    grenade.kind = GRENADE_LAUNCHER;
    grenade.fromEnemy = true;
    grenade.pos = {1.0f, 2.0f, 3.0f};
    snap.grenades.push_back(grenade);
    const auto bytes = packSnapshot(snap);
    PacketSnapshot read;
    REQUIRE(unpackSnapshot(bytes.data(), bytes.size(), read));
    REQUIRE(read.enemies.size() == 4);
    for (std::size_t i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(read.enemies[i].state.type == types[i]);
        CHECK(read.enemies[i].state.figure.bulk == enemyBulk(types[i])); // not in packet, derived from type
    }
    CHECK(read.enemies[0].state.helmet);
    CHECK(read.enemies[0].state.health == doctest::Approx(700.0f));
    // Client draws scope glint from aimWeight 0.8: the value must survive transmission.
    CHECK(read.enemies[3].state.figure.aim >= 0.8f);
    CHECK(read.enemies[1].state.figure.aim < 0.8f);
    REQUIRE(read.grenades.size() == 1);
    CHECK(read.grenades[0].fromEnemy);
    CHECK(read.grenades[0].kind == GRENADE_LAUNCHER);
    // The new events survive the event packet.
    PacketEvents ep;
    const EventKind kinds[] = {EventKind::EnemyLmg,             EventKind::EnemySmg,   EventKind::EnemySniper,
                               EventKind::EnemyGrenadeLauncher, EventKind::EnemyKnife, EventKind::EnemyStepHeavy,
                               EventKind::EnemyClose};
    for (EventKind kind : kinds) {
        Event ev;
        ev.kind = kind;
        ev.value = kind == EventKind::EnemyKnife ? 1 : 0;
        ep.events.push_back(ev);
    }
    KillFeedEntry km;
    km.enemy = EnemyType::Sniper;
    ep.killFeed.push_back(km);
    const auto eb = packEvent(ep);
    PacketEvents ep2;
    REQUIRE(unpackEvent(eb.data(), eb.size(), ep2));
    REQUIRE(ep2.events.size() == 7);
    for (std::size_t i = 0; i < 7; ++i) CHECK(ep2.events[i].kind == kinds[i]);
    CHECK(ep2.events[4].value == 1);
    REQUIRE(ep2.killFeed.size() == 1);
    CHECK(ep2.killFeed[0].enemy == EnemyType::Sniper);
}

TEST_CASE("New enemies in Co-op: client drops dead Juggernaut with his bulky figure") {
    const auto values = loadTestValues();
    Game client(buildIndustrialMap(), values, 5);
    const Vec3 pos = client.state().player.pos + Vec3{0.0f, 0.0f, 3.0f};
    client.spawnClientCorpse(EnemyType::Juggernaut, true, pos, 0.0f, 0.0f, static_cast<int>(BodyPartKind::Chest), {0.0f, 0.0f, 160.0f});
    client.spawnClientCorpse(EnemyType::Soldier, true, pos + Vec3{3.0f, 0.0f, 0.0f}, 0.0f, 0.0f,
                              static_cast<int>(BodyPartKind::Chest), {0.0f, 0.0f, 160.0f});
    REQUIRE(client.state().corpses.size() == 2);
    auto width = [](const Corpse& b, BodyPartKind part) {
        const Mat4& m = b.parts[static_cast<std::size_t>(part)];
        return length(Vec3{m.m[0], m.m[1], m.m[2]});
    };
    for (int t = 0; t < seconds(4.0f); ++t) client.updateClientCorpses();
    const Corpse& juggernaut = client.state().corpses[0];
    const Corpse& soldier = client.state().corpses[1];
    CHECK(juggernaut.type == EnemyType::Juggernaut);
    CHECK(width(juggernaut, BodyPartKind::Chest) == doctest::Approx(0.62f).epsilon(0.02));
    CHECK(width(soldier, BodyPartKind::Chest) == doctest::Approx(0.40f).epsilon(0.02));
    CHECK(width(juggernaut, BodyPartKind::Helmet) == doctest::Approx(0.35f).epsilon(0.02));
    for (const Corpse& b : client.state().corpses) {
        for (const Mat4& m : b.parts) {
            for (float f : m.m) CHECK(std::isfinite(f));
        }
        // Fallen over: chest lies significantly lower than standing (there about 1.3 m).
        CHECK(b.parts[static_cast<std::size_t>(BodyPartKind::Chest)].m[13] < pos.y + 0.8f);
    }
}

TEST_CASE("Bomber (Suicide Runner): charges screaming, explodes with heavy damage without killing full player") {
    const auto values = loadTestValues();
    const BomberValues& b = values->bomber;
    CHECK(b.health > 0.0f);
    CHECK(b.runSpeed > values->soldier.runSpeed);
    // Full player (150 HP + 180 armor = 330) survives even a direct hit in the center.
    const float playerTotal = values->player.maxHealth +
                              static_cast<float>(values->armor.plates) * values->armor.pointsPerPlate;
    CHECK(b.damage < playerTotal);
    CHECK(b.damage > values->player.maxHealth); // without armor or strong hit, noticeably brutal!

    // 1. Charge, battle cry and explosion near player (with full armor: survives badly hurt).
    {
        Game game(openArea(), values, 11);
        game.stopWaves();
        const Vec3 pos = game.state().player.pos;
        const int idx = game.spawnEnemy(EnemyType::Bomber, pos + Vec3{0.0f, 0.0f, 10.0f}, PI);
        REQUIRE(idx >= 0);

        bool cry = false, beep = false, explosion = false;
        for (int t = 0; t < seconds(6.0f); ++t) {
            game.step(Input{});
            for (const Event& e : game.events()) {
                if (e.kind == EventKind::EnemyScream && (e.value == 0 || e.value == 1)) cry = true;
                if (e.kind == EventKind::EnemyScream && e.value == 2) beep = true;
                if (e.kind == EventKind::Explosion) explosion = true;
            }
            if (explosion) break;
        }
        CHECK(cry);
        CHECK(beep);
        CHECK(explosion);
        CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(idx)].alive);
        // Player with full armor survives, but took noticeable damage!
        CHECK_FALSE(game.state().player.dead);
        const float rem = game.state().player.health + game.state().player.armor;
        CHECK(rem < playerTotal - 80.0f);
        CHECK(game.state().player.health > 0.0f);
    }

    // 2. When shot dead, explodes on death with larger radius and kills nearby enemies (and Bombers).
    {
        CHECK(b.deathRadius > b.radius);
        Game game(openArea(), values, 12);
        game.stopWaves();
        const Vec3 pos = game.state().player.pos;
        const int idx = game.spawnEnemy(EnemyType::Bomber, pos + Vec3{0.0f, 0.0f, 12.0f}, PI);
        // Nearby stand a normal Soldier (3.8 m to the side) and a second Bomber (4.2 m to the side):
        // both must die from the death explosion (incl. clean chain reaction without infinite loop).
        const int neighbor = game.spawnEnemy(EnemyType::Soldier, pos + Vec3{3.0f, 0.0f, 12.0f}, PI);
        const int bomber2 = game.spawnEnemy(EnemyType::Bomber, pos + Vec3{-4.2f, 0.0f, 12.0f}, PI);
        REQUIRE(idx >= 0);
        REQUIRE(neighbor >= 0);
        REQUIRE(bomber2 >= 0);
        // Aim directly at the first Bomber and fire until he drops.
        int explosions = 0;
        for (int t = 0; t < seconds(2.5f); ++t) {
            const SoldierState& s = game.state().soldiers[static_cast<std::size_t>(idx)];
            const AimAngles aim = aimAt(game, s.figure.pos + Vec3{0.0f, 1.35f, 0.0f});
            game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::Explosion) ++explosions;
            }
            if (!s.alive) break;
        }
        CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(idx)].alive);
        CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(neighbor)].alive);
        CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(bomber2)].alive);
        CHECK(explosions >= 2); // Bomber 1 explodes on death and triggers Bomber 2
        CHECK(game.state().hud.kills >= 3);
        // Player at safe distance stays unharmed.
        CHECK(game.state().player.health == doctest::Approx(values->player.maxHealth));
    }

    // 3. Network transmission: EnemyType::Bomber (index 7) and EventKind::EnemyScream survive pack/unpack.
    {
        PacketSnapshot snap;
        PacketSnapshot::EnemyEntry ge;
        ge.index = 0;
        ge.state.type = EnemyType::Bomber;
        ge.state.health = b.health;
        ge.state.figure.aim = 1.0f;
        snap.enemies.push_back(ge);
        const auto bytes = packSnapshot(snap);
        PacketSnapshot read;
        REQUIRE(unpackSnapshot(bytes.data(), bytes.size(), read));
        REQUIRE(read.enemies.size() == 1);
        CHECK(read.enemies[0].state.type == EnemyType::Bomber);

        PacketEvents ep;
        Event ev;
        ev.kind = EventKind::EnemyScream;
        ev.value = 1;
        ep.events.push_back(ev);
        const auto eb = packEvent(ep);
        PacketEvents ep2;
        REQUIRE(unpackEvent(eb.data(), eb.size(), ep2));
        REQUIRE(ep2.events.size() == 1);
        CHECK(ep2.events[0].kind == EventKind::EnemyScream);
        CHECK(ep2.events[0].value == 1);
    }
}

TEST_CASE("Shieldbearer (Breacher): shield block, viewport -> headshot, legs/back, flash/explosion & net") {
    const auto values = loadTestValues();
    const ShieldbearerValues& st = values->shieldbearer;
    CHECK(st.health > values->soldier.health);
    CHECK(st.windowHp > 0.0f);
    CHECK(st.walkSpeed < values->soldier.walkSpeed);
    CHECK(st.turnSpeed < values->soldier.turnSpeed);

    // 1. Shield plate blocks normal bullets (0 damage, metal ricochet + sparks); strong AP ammo deals reduced damage.
    {
        Game game(openArea(), values, 31);
        game.stopWaves();
        game.setEnemiesStandStill(true);
        const Vec3 pos = game.state().player.pos;
        const int idx = game.spawnEnemy(EnemyType::Shieldbearer, pos + Vec3{0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(idx >= 0);
        const float hpStart = enemy(game, idx).health;
        CHECK(enemy(game, idx).shieldWindow);

        // Aim at chest center (y = 1.10 m) through the shield and fire.
        const AimAngles chest = aimAt(game, enemy(game, idx).figure.pos + Vec3{0.0f, 1.10f, 0.0f});
        runTicks(game, BTN_AIM, seconds(0.4f), chest.yaw, chest.pitch);
        bool shieldHit = false, sparks = false;
        for (int t = 0; t < 15; ++t) {
            game.step({BTN_AIM | (t == 0 ? BTN_FIRE : 0u), chest.yaw, chest.pitch});
            for (const Event& e : game.events()) {
                if (e.kind == EventKind::ShieldHit) shieldHit = true;
                if (e.kind == EventKind::EnemyHit && (e.value & 1) != 0) sparks = true;
            }
        }
        CHECK(shieldHit);
        CHECK(sparks);
        CHECK(enemy(game, idx).health == doctest::Approx(hpStart)); // normal bullet completely blocked!

        // With armor-piercing ammo (AP): reduced damage gets through the shield plate.
        Build apBuild = buildFromText("ammo=armor_piercing");
        sanitize(apBuild, *values);
        REQUIRE_FALSE(apBuild.empty());
        Game apGame(openArea(), values, 32, apBuild);
        apGame.stopWaves();
        apGame.setEnemiesStandStill(true);
        const int apIdx = apGame.spawnEnemy(EnemyType::Shieldbearer, apGame.state().player.pos + Vec3{0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(apIdx >= 0);
        const AimAngles apChest = aimAt(apGame, enemy(apGame, apIdx).figure.pos + Vec3{0.0f, 1.10f, 0.0f});
        runTicks(apGame, BTN_AIM, seconds(0.4f), apChest.yaw, apChest.pitch);
        apGame.step({BTN_AIM | BTN_FIRE, apChest.yaw, apChest.pitch});
        CHECK(enemy(apGame, apIdx).health < hpStart);
        CHECK(enemy(apGame, apIdx).health > hpStart - apGame.weapon().damage); // significantly reduced
    }

    // 2. Shatter the shield viewport -> then direct headshot through the cutout is possible!
    {
        Game game(openArea(), values, 33);
        game.stopWaves();
        game.setEnemiesStandStill(true);
        game.setInvulnerable(true);
        const Vec3 pos = game.state().player.pos;
        const int idx = game.spawnEnemy(EnemyType::Shieldbearer, pos + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(idx >= 0);
        const float hpStart = enemy(game, idx).health;
        const AimAngles windowAim = aimAt(game, enemy(game, idx).figure.pos + Vec3{0.0f, 1.61f, 0.0f});
        runTicks(game, BTN_AIM, seconds(0.45f), windowAim.yaw, windowAim.pitch);

        // First shot hits the glass viewport (still intact -> no HP damage).
        bool windowHit = false, windowShattered = false;
        game.step({BTN_AIM | BTN_FIRE, windowAim.yaw, windowAim.pitch});
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::ShieldWindowHit) windowHit = true;
        }
        CHECK(windowHit);
        CHECK(enemy(game, idx).shieldWindow);
        CHECK(enemy(game, idx).health == doctest::Approx(hpStart));

        // Keep shooting controlled shots at the viewport until it shatters.
        for (int shot = 0; shot < 12 && enemy(game, idx).shieldWindow; ++shot) {
            runTicks(game, BTN_AIM, seconds(0.35f), windowAim.yaw, windowAim.pitch);
            game.step({BTN_AIM | BTN_FIRE, windowAim.yaw, windowAim.pitch});
            for (const Event& e : game.events()) {
                if (e.kind == EventKind::ShieldWindowHit && e.value == 1) windowShattered = true;
            }
        }
        CHECK(windowShattered);
        CHECK_FALSE(enemy(game, idx).shieldWindow);
        CHECK(enemy(game, idx).health == doctest::Approx(hpStart));

        // Now aim through the broken window: direct headshot!
        runTicks(game, BTN_AIM, seconds(0.35f), windowAim.yaw, windowAim.pitch);
        bool headHit = false;
        game.step({BTN_AIM | BTN_FIRE, windowAim.yaw, windowAim.pitch});
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::HitHead) headHit = true;
        }
        CHECK(headHit);
        CHECK(enemy(game, idx).health < hpStart - 30.0f);
    }

    // 3. Feet/shins under the shield and back/flanks remain normally vulnerable.
    {
        Game game(openArea(), values, 34);
        game.stopWaves();
        game.setEnemiesStandStill(true);
        const Vec3 pos = game.state().player.pos;
        const int idx = game.spawnEnemy(EnemyType::Shieldbearer, pos + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(idx >= 0);
        const float hpStart = enemy(game, idx).health;
        // Aim at left shin (y = 0.25 m, x = +0.095 m) below the shield edge (0.46 m).
        const AimAngles leg = aimAt(game, enemy(game, idx).figure.pos + Vec3{0.095f, 0.25f, 0.0f});
        runTicks(game, BTN_AIM, seconds(0.45f), leg.yaw, leg.pitch);
        game.step({BTN_AIM | BTN_FIRE, leg.yaw, leg.pitch});
        CHECK(enemy(game, idx).health < hpStart);

        // Back hit: Shieldbearer faces away (+Z), player shoots from behind at chest/back.
        Game backGame(openArea(), values, 35);
        backGame.stopWaves();
        backGame.setEnemiesStandStill(true);
        const int rIdx = backGame.spawnEnemy(EnemyType::Shieldbearer, backGame.state().player.pos + Vec3{0.0f, 0.0f, 8.0f}, 0.0f);
        REQUIRE(rIdx >= 0);
        const AimAngles back = aimAt(backGame, enemy(backGame, rIdx).figure.pos + Vec3{0.0f, 1.30f, 0.0f});
        runTicks(backGame, BTN_AIM, seconds(0.45f), back.yaw, back.pitch);
        backGame.step({BTN_AIM | BTN_FIRE, back.yaw, back.pitch});
        CHECK(enemy(backGame, rIdx).health < hpStart - 15.0f);
    }

    // 4. Flashbang and explosion stagger him and open his guard (frontal body shot possible!).
    {
        // 4a: Flashbang opens his guard.
        Game game(openArea(), values, 36);
        game.stopWaves();
        game.setEnemiesStandStill(true);
        game.setInvulnerable(true);
        game.setTacticalGrenade(GRENADE_FLASH);
        const Vec3 pos = game.state().player.pos;
        const int idx = game.spawnEnemy(EnemyType::Shieldbearer, pos + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(idx >= 0);
        const AimAngles aim = aimAt(game, enemy(game, idx).figure.pos + Vec3{0.0f, 1.15f, 0.0f});
        // Briefly cook flashbang and throw in front of Shieldbearer.
        game.step({BTN_TACTICAL, aim.yaw, aim.pitch + 0.05f});
        game.step({0u, aim.yaw, aim.pitch + 0.05f});
        bool flashed = false;
        for (int t = 0; t < seconds(3.5f); ++t) {
            game.step({0u, aim.yaw, aim.pitch});
            if (enemy(game, idx).shieldOpen > 0.75f) {
                flashed = true;
                break;
            }
        }
        CHECK(flashed);
        CHECK(enemy(game, idx).shieldOpen > 0.75f);
        // Now shoot frontally at chest: guard is open -> full body hit!
        const float hpBefore = enemy(game, idx).health;
        runTicks(game, BTN_AIM, seconds(0.30f), aim.yaw, aim.pitch);
        game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        CHECK(enemy(game, idx).health < hpBefore - 15.0f);

        // 4b: Frag grenade/explosion deals damage and opens his guard.
        Game explGame(openArea(), values, 37);
        explGame.stopWaves();
        explGame.setEnemiesStandStill(true);
        explGame.setInvulnerable(true);
        const int eIdx = explGame.spawnEnemy(EnemyType::Shieldbearer, explGame.state().player.pos + Vec3{0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(eIdx >= 0);
        const float hpExplStart = enemy(explGame, eIdx).health;
        const AimAngles eAim = aimAt(explGame, enemy(explGame, eIdx).figure.pos + Vec3{0.0f, 0.6f, 0.0f});
        explGame.step({BTN_GRENADE, eAim.yaw, eAim.pitch + 0.08f});
        explGame.step({0u, eAim.yaw, eAim.pitch + 0.08f});
        bool explOpen = false;
        for (int t = 0; t < seconds(4.0f); ++t) {
            explGame.step({0u, eAim.yaw, eAim.pitch});
            if (enemy(explGame, eIdx).shieldOpen > 0.7f) {
                explOpen = true;
                break;
            }
        }
        CHECK(explOpen);
        CHECK(enemy(explGame, eIdx).health < hpExplStart);
    }

    // 5. Advancing, pistol shots & determinism (identical seed -> identical checksum).
    {
        auto run = [&]() {
            Game game(openArea(), values, 38);
            game.stopWaves();
            game.setInvulnerable(true);
            const Vec3 pos = game.state().player.pos;
            const int idx = game.spawnEnemy(EnemyType::Shieldbearer, pos + Vec3{0.0f, 0.0f, 14.0f}, PI);
            REQUIRE(idx >= 0);
            bool pistol = false;
            for (int t = 0; t < seconds(4.0f); ++t) {
                game.step({});
                for (const Event& e : game.events()) {
                    if (e.kind == EventKind::EnemyPistol) pistol = true;
                }
            }
            CHECK(pistol);
            // Advances purposefully toward player (distance significantly less than 14 m).
            CHECK(enemy(game, idx).figure.pos.z < pos.z + 12.0f);
            return game.checksum();
        };
        CHECK(run() == run());
    }

    // 6. Network transmission (Protocol v8): EnemyType::Shieldbearer (index 8), shieldWindow & shieldOpen.
    {
        PacketSnapshot snap;
        PacketSnapshot::EnemyEntry ge;
        ge.index = 7;
        ge.state.type = EnemyType::Shieldbearer;
        ge.state.health = st.health;
        ge.state.shieldWindow = true;
        ge.state.shieldOpen = 1.0f;
        snap.enemies.push_back(ge);
        PacketSnapshot::EnemyEntry ge2 = ge;
        ge2.index = 8;
        ge2.state.shieldWindow = false;
        ge2.state.shieldOpen = 0.0f;
        snap.enemies.push_back(ge2);
        const auto bytes = packSnapshot(snap);
        PacketSnapshot read;
        REQUIRE(unpackSnapshot(bytes.data(), bytes.size(), read));
        REQUIRE(read.enemies.size() == 2);
        CHECK(read.enemies[0].index == 7);
        CHECK(read.enemies[0].state.type == EnemyType::Shieldbearer);
        CHECK(read.enemies[0].state.shieldWindow);
        CHECK(read.enemies[0].state.shieldOpen == doctest::Approx(1.0f));
        CHECK(read.enemies[1].index == 8);
        CHECK(read.enemies[1].state.type == EnemyType::Shieldbearer);
        CHECK_FALSE(read.enemies[1].state.shieldWindow);
        CHECK(read.enemies[1].state.shieldOpen == doctest::Approx(0.0f));

        PacketEvents ep;
        Event e1, e2, e3;
        e1.kind = EventKind::EnemyPistol;
        e2.kind = EventKind::ShieldHit;
        e3.kind = EventKind::ShieldWindowHit;
        e3.value = 1;
        ep.events = {e1, e2, e3};
        const auto eb = packEvent(ep);
        PacketEvents ep2;
        REQUIRE(unpackEvent(eb.data(), eb.size(), ep2));
        REQUIRE(ep2.events.size() == 3);
        CHECK(ep2.events[0].kind == EventKind::EnemyPistol);
        CHECK(ep2.events[1].kind == EventKind::ShieldHit);
        CHECK(ep2.events[2].kind == EventKind::ShieldWindowHit);
        CHECK(ep2.events[2].value == 1);
    }
}

TEST_CASE("Integration: Crossbow bolts against Shieldbearer (block, AP window penetration, explosive bolt)") {
    const auto values = loadTestValues();

    auto shootCrossbowAt = [&](const std::string& ammo, float targetY, bool& shieldHit, bool& windowShattered,
                               float& hpAfter, float& shieldOpenAfter, bool& windowAfter) {
        Loadout lo = loadoutFromText("secondary=crossbow" + (ammo.empty() ? "" : (";crossbow:ammo=" + ammo)));
        REQUIRE(sanitize(lo, *values) == 0);
        Game game(openArea(), values, 77, lo);
        game.stopWaves();
        game.setEnemiesStandStill(true);
        game.setInvulnerable(true);
        // Switch to slot 1 (Crossbow).
        game.step({BTN_WEAPON_2, 0.0f, 0.0f});
        runTicks(game, 0, seconds(1.0f));
        REQUIRE(game.state().weapon.weaponClass == static_cast<int>(WeaponClass::Crossbow));

        const Vec3 pos = game.state().player.pos;
        const int idx = game.spawnEnemy(EnemyType::Shieldbearer, pos + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(idx >= 0);
        const AimAngles aim = aimAt(game, enemy(game, idx).figure.pos + Vec3{0.0f, targetY, 0.0f});
        runTicks(game, BTN_AIM, seconds(0.4f), aim.yaw, aim.pitch);
        game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        shieldHit = false;
        windowShattered = false;
        for (int t = 0; t < seconds(1.2f); ++t) {
            game.step({BTN_AIM, aim.yaw, aim.pitch});
            for (const Event& e : game.events()) {
                if (e.kind == EventKind::ShieldHit) shieldHit = true;
                if (e.kind == EventKind::ShieldWindowHit && e.value == 1) windowShattered = true;
            }
        }
        hpAfter = enemy(game, idx).health;
        shieldOpenAfter = enemy(game, idx).shieldOpen;
        windowAfter = enemy(game, idx).shieldWindow;
    };

    const float hpStart = values->shieldbearer.health;
    bool shieldHit = false, windowShattered = false, windowAfter = true;
    float hpAfter = 0.0f, shieldOpenAfter = 0.0f;

    // 1. Standard bolt at shield plate (chest height): blocked (0 damage, ShieldHit).
    shootCrossbowAt("", 1.10f, shieldHit, windowShattered, hpAfter, shieldOpenAfter, windowAfter);
    CHECK(shieldHit);
    CHECK(hpAfter == doctest::Approx(hpStart));

    // 2. Armor-piercing bolt at shield plate: reduced AP penetration.
    shootCrossbowAt("bolt_ap", 1.10f, shieldHit, windowShattered, hpAfter, shieldOpenAfter, windowAfter);
    CHECK(shieldHit);
    CHECK(hpAfter < hpStart);
    CHECK(hpAfter > hpStart - 120.0f);

    // 3. Armor-piercing bolt at glass viewport: penetrates glass immediately -> headshot!
    shootCrossbowAt("bolt_ap", 1.61f, shieldHit, windowShattered, hpAfter, shieldOpenAfter, windowAfter);
    CHECK(windowShattered);
    CHECK_FALSE(windowAfter);
    CHECK(hpAfter < hpStart - 100.0f);

    // 4. Explosive-tip bolt at shield plate: sticks to shield, explodes and opens guard!
    shootCrossbowAt("bolt_explosive", 1.10f, shieldHit, windowShattered, hpAfter, shieldOpenAfter, windowAfter);
    CHECK(shieldHit);
    CHECK(hpAfter < hpStart);
    CHECK(shieldOpenAfter > 0.4f);
}

// ---------------------------------------------------------------------------
// Sniper upgrade: damage 75, vantage points, corner hold, fast reposition,
// penetration through light wooden cover (crates).
// ---------------------------------------------------------------------------

TEST_CASE("Sniper upgrade: damage 80 and new TOML values load and validate cleanly") {
    const auto values = loadTestValues();
    const SniperValues& sn = values->sniperEnemy;
    CHECK(sn.damage == doctest::Approx(80.0f));
    CHECK(sn.aimTime == doctest::Approx(1.5f));
    CHECK(sn.cornerHold == doctest::Approx(2.5f));
    CHECK(sn.repositionTime == doctest::Approx(2.2f));
    CHECK(sn.runSpeed == doctest::Approx(4.8f));
    CHECK(sn.holdDistance == doctest::Approx(24.0f));
    CHECK(sn.penetrationFactor == doctest::Approx(0.55f));
    CHECK(sn.penetrationThickness == doctest::Approx(1.65f));

    // TOML validation: invalid values are rejected; omitted optional fields keep sensible defaults.
    const std::string player = readConfigFile("player.toml");
    const std::string weapons = readConfigFile("weapons.toml");
    const std::string enemiesText = readConfigFile("enemies.toml");
    const std::string attachments = readConfigFile("attachments.toml");
    {
        std::string bad = enemiesText;
        const auto pos = bad.find("penetration_factor");
        REQUIRE(pos != std::string::npos);
        const auto end = bad.find('\n', pos);
        bad.replace(pos, end - pos, "penetration_factor = 1.5");
        std::string error;
        CHECK_FALSE(loadValuesFromText(player, weapons, bad, attachments, &error).has_value());
        CHECK(error.find("penetration_factor") != std::string::npos);
    }
    {
        std::string withoutNew = enemiesText;
        for (const char* key : {"corner_hold", "penetration_factor", "penetration_thickness"}) {
            const auto pos = withoutNew.find(key);
            if (pos != std::string::npos) {
                const auto end = withoutNew.find('\n', pos);
                withoutNew.erase(pos, end == std::string::npos ? withoutNew.size() - pos : end - pos + 1);
            }
        }
        std::string error;
        const auto loaded = loadValuesFromText(player, weapons, withoutNew, attachments, &error);
        REQUIRE_MESSAGE(loaded.has_value(), error);
        CHECK(loaded->sniperEnemy.cornerHold == doctest::Approx(2.5f));
        CHECK(loaded->sniperEnemy.penetrationFactor == doctest::Approx(0.55f));
        CHECK(loaded->sniperEnemy.penetrationThickness == doctest::Approx(1.65f));
    }

    // Direct hit deals exactly configured sniper damage (80 at 0 armor and 100% hit chance while standing).
    {
        const auto certain = valuesWith([](Values& v) { v.sniperEnemy.hitStill = 1.0f; });
        auto game = newGame(openArea(), certain);
        game->setArmor(0.0f);
        game->setEnemiesStandStill(true);
        game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 28.0f}, PI);
        const float before = game->state().player.health;
        int shot = -1;
        for (int t = 0; t < seconds(6.0f) && shot < 0; ++t) {
            game->step({});
            if (countEvents(*game, EventKind::EnemySniper) > 0) shot = t;
        }
        REQUIRE(shot >= 0);
        CHECK(before - game->state().player.health == doctest::Approx(certain->sniperEnemy.damage));
    }
}

TEST_CASE("Sniper upgrade: prefers reachable vantage points and falls back to ground flanks without sight") {
    const auto values = loadTestValues();
    // 1. Industrial map: elevated outdoor positions (pipe bridge, container deck, loading ramp) are auto-detected.
    {
        Game ind(buildIndustrialMap(), values, 7);
        CHECK(ind.sniperVantageCount() >= 6);
    }

    // Helper map: 3 m high walkable platform with stairs at the back and 2 m high ground cover in front.
    auto buildVantageMap = [&](bool vantageBlocked) {
        std::vector<Block> extra;
        // 2 m high cover across in front of player: no sight on ground, clear sight from 3 m vantage point above.
        Block barrier;
        barrier.center = {0.0f, 1.0f, 10.0f};
        barrier.size = {28.0f, 2.0f, 0.6f};
        barrier.kind = BlockKind::Wall;
        extra.push_back(barrier);
        // Elevated platform (top y = 3.0 m, x -3..3, z 22..28).
        Block platform;
        platform.center = {0.0f, 1.5f, 25.0f};
        platform.size = {6.0f, 3.0f, 6.0f};
        platform.kind = BlockKind::Metal;
        extra.push_back(platform);
        // Walkable stairs from behind (z = 35 -> 28, y = 0 -> 3.0 m, 12 steps of 25 cm).
        for (int i = 1; i <= 12; ++i) {
            const float h = 3.0f * static_cast<float>(i) / 12.0f;
            const float z0 = 35.0f - 7.0f * static_cast<float>(i) / 12.0f;
            const float z1 = 35.0f - 7.0f * static_cast<float>(i - 1) / 12.0f;
            Block step;
            step.center = {0.0f, 0.5f * h, 0.5f * (z0 + z1)};
            step.size = {2.4f, h, z1 - z0};
            step.kind = BlockKind::Metal;
            extra.push_back(step);
        }
        if (vantageBlocked) {
            // 6 m high wall right in front of the platform: vantage is blind, but ground flank at x > 14 has sight.
            Block highWall;
            highWall.center = {0.0f, 3.0f, 18.0f};
            highWall.size = {10.0f, 6.0f, 0.6f};
            highWall.kind = BlockKind::Wall;
            extra.push_back(highWall);
        }
        Map m = openArea(extra);
        m.entrances = {{-35.0f, 0.0f, -35.0f}};
        return m;
    };

    // 2. Vantage point has clear sight over ground cover -> Sniper climbs up and shoots from above.
    {
        auto game = newGame(buildVantageMap(false), values);
        game->setInvulnerable(true);
        game->teleportPlayer({0.0f, 0.0f, -6.0f}, 0.0f);
        REQUIRE(game->sniperVantageCount() >= 1);
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {10.0f, 0.0f, 33.0f}, PI);
        REQUIRE(eIdx >= 0);
        // One shot from player reveals his position -> Sniper enters combat and seeks the vantage point.
        game->step({BTN_FIRE, 0.0f, 0.0f});
        REQUIRE(game->enemyInCombat(eIdx));
        float maxHeight = 0.0f;
        int shotsAbove = 0;
        for (int t = 0; t < seconds(14.0f); ++t) {
            game->step({});
            const float y = enemy(*game, eIdx).figure.pos.y;
            maxHeight = std::max(maxHeight, y);
            if (y >= 2.2f && countEvents(*game, EventKind::EnemySniper) > 0) ++shotsAbove;
        }
        MESSAGE("Sniper vantage: reached height " << maxHeight << " m, shots from above: " << shotsAbove);
        CHECK(maxHeight >= 2.5f);
        CHECK(shotsAbove >= 1);
    }

    // 3. Fallback: if vantage point is blocked without line of sight, Sniper picks a clear ground flank instead.
    {
        auto game = newGame(buildVantageMap(true), values);
        game->setInvulnerable(true);
        game->teleportPlayer({0.0f, 0.0f, -6.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {10.0f, 0.0f, 33.0f}, PI);
        REQUIRE(eIdx >= 0);
        game->step({BTN_FIRE, 0.0f, 0.0f});
        REQUIRE(game->enemyInCombat(eIdx));
        float maxHeight = 0.0f;
        int shots = 0;
        for (int t = 0; t < seconds(14.0f); ++t) {
            game->step({});
            maxHeight = std::max(maxHeight, enemy(*game, eIdx).figure.pos.y);
            shots += countEvents(*game, EventKind::EnemySniper);
        }
        MESSAGE("Sniper fallback on blind vantage: max height " << maxHeight << " m, shots from ground flank: " << shots);
        CHECK(maxHeight < 1.5f);
        CHECK(shots >= 1);
    }
}

TEST_CASE("Sniper upgrade: corner hold keeps aim progress during brief cover duck and decays on timeout or hit") {
    const auto values = loadTestValues();
    const SniperValues& sn = values->sniperEnemy;
    // 3 m high thick concrete wall right beside the player (no penetration).
    const Block wallBlock = wall({2.5f, 1.5f, 0.0f}, {3.0f, 3.0f, 0.6f});

    // 1. Brief duck (1.0 s < corner_hold): aimWeight and aim progress remain -> fast shot on re-peek.
    {
        auto game = newGame(openArea({wallBlock}), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({0.0f, 0.0f, -1.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 28.0f}, PI);
        const SoldierState& es = enemy(*game, eIdx);
        for (int t = 0; t < seconds(3.0f) && !game->enemyInCombat(eIdx); ++t) game->step({});
        REQUIRE(game->enemyInCombat(eIdx));
        // Aim for 1.45 s in combat (reaction ~0.5 s + ~0.95 s aiming of 1.5 s -> no shot yet).
        int preShots = 0;
        for (int t = 0; t < seconds(1.45f); ++t) {
            game->step({});
            preShots += countEvents(*game, EventKind::EnemySniper);
        }
        REQUIRE(preShots == 0);
        REQUIRE(es.figure.aim >= 0.85f);

        // Duck behind the thick concrete wall for 1.0 s (< corner_hold = 2.5 s).
        game->teleportPlayer({2.5f, 0.0f, -1.5f}, 0.0f);
        REQUIRE_FALSE(visibleFromEnemy(*game, eIdx));
        int shotsBehindWall = 0;
        float minAimWeight = 1.0f;
        for (int t = 0; t < seconds(1.0f); ++t) {
            game->step({});
            shotsBehindWall += countEvents(*game, EventKind::EnemySniper);
            minAimWeight = std::min(minAimWeight, es.figure.aim);
        }
        CHECK(shotsBehindWall == 0);
        CHECK(minAimWeight >= 0.80f); // visibly holds aim on the corner

        // Re-peek: shot must arrive significantly faster than a full aimTime!
        game->teleportPlayer({0.0f, 0.0f, -1.0f}, 0.0f);
        int untilShot = -1;
        for (int t = 0; t < seconds(3.0f) && untilShot < 0; ++t) {
            game->step({});
            if (countEvents(*game, EventKind::EnemySniper) > 0) untilShot = t;
        }
        REQUIRE(untilShot >= 0);
        const float secUntilShot = static_cast<float>(untilShot) / 60.0f;
        MESSAGE("Corner hold after 1.0 s cover: shot after " << secUntilShot << " s (full aimTime: " << sn.aimTime << " s)");
        CHECK(secUntilShot < sn.aimTime - 0.45f);
    }

    // 2. Counter-check: if player stays away longer than corner_hold, aim decays -> full aimTime needed.
    {
        auto game = newGame(openArea({wallBlock}), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({0.0f, 0.0f, -1.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 28.0f}, PI);
        const SoldierState& es = enemy(*game, eIdx);
        for (int t = 0; t < seconds(3.0f) && !game->enemyInCombat(eIdx); ++t) game->step({});
        REQUIRE(game->enemyInCombat(eIdx));
        runTicks(*game, 0, seconds(1.45f));

        game->teleportPlayer({2.5f, 0.0f, -1.5f}, 0.0f);
        runTicks(*game, 0, seconds(sn.cornerHold + 1.0f));
        CHECK(es.figure.aim < 0.6f); // rifle lowered again

        game->teleportPlayer({0.0f, 0.0f, -1.0f}, 0.0f);
        int untilShot = -1;
        for (int t = 0; t < seconds(4.0f) && untilShot < 0; ++t) {
            game->step({});
            if (countEvents(*game, EventKind::EnemySniper) > 0) untilShot = t;
        }
        REQUIRE(untilShot >= 0);
        const float secUntilShot = static_cast<float>(untilShot) / 60.0f;
        MESSAGE("After corner_hold expired: shot after " << secUntilShot << " s");
        CHECK(secUntilShot >= sn.aimTime - 0.10f);
    }

    // 3. Counter-check: hitting the Sniper (flinch) knocks him out of aim and resets aim progress.
    {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({0.0f, 0.0f, -1.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        const SoldierState& es = enemy(*game, eIdx);
        for (int t = 0; t < seconds(3.0f) && !game->enemyInCombat(eIdx); ++t) game->step({});
        REQUIRE(game->enemyInCombat(eIdx));
        const AimAngles aim = aimAt(*game, es.figure.pos + Vec3{0.0f, 1.15f, 0.0f});
        runTicks(*game, BTN_AIM, seconds(1.45f), aim.yaw, aim.pitch);
        const float hpBefore = es.health;
        game->step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        REQUIRE(es.alive);
        REQUIRE(es.health < hpBefore); // hit landed -> flinch
        int untilShot = -1;
        for (int t = 0; t < seconds(4.0f) && untilShot < 0; ++t) {
            game->step({});
            if (countEvents(*game, EventKind::EnemySniper) > 0) untilShot = t;
        }
        REQUIRE(untilShot >= 0);
        const float secUntilShot = static_cast<float>(untilShot) / 60.0f;
        MESSAGE("After hit/flinch on Sniper: shot after " << secUntilShot << " s");
        CHECK(secUntilShot >= sn.aimTime - 0.15f);
    }
}

TEST_CASE("Sniper upgrade: fast reposition (~2.2 s) and flank sprint without sight") {
    const auto values = loadTestValues();
    const SniperValues& sn = values->sniperEnemy;
    // 12 m wide, 4 m high concrete wall between player and Sniper.
    const Block wallBlock = wall({0.0f, 2.0f, 12.0f}, {12.0f, 4.0f, 0.6f});
    auto game = newGame(openArea({wallBlock}), values);
    game->setInvulnerable(true);
    // Player stands briefly clearly beside the wall (sightline crosses z = 12 at x = 7 > 6), so Sniper sees him.
    game->teleportPlayer({14.0f, 0.0f, -4.0f}, 0.0f);
    const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 28.0f}, PI);
    const SoldierState& es = enemy(*game, eIdx);
    for (int t = 0; t < seconds(3.0f) && !game->enemyInCombat(eIdx); ++t) game->step({});
    REQUIRE(game->enemyInCombat(eIdx));

    // Now step behind the wide wall: line of sight is completely broken.
    game->teleportPlayer({0.0f, 0.0f, -4.0f}, 0.0f);
    REQUIRE_FALSE(visibleFromEnemy(*game, eIdx));
    const Vec3 startPos = es.figure.pos;
    Vec3 prev = startPos;
    int movedAt = -1, shotAt = -1;
    float maxSpeed = 0.0f;
    for (int t = 0; t < seconds(12.0f); ++t) {
        game->step({});
        const Vec3 p = es.figure.pos;
        if (movedAt < 0 && flatDist(p, startPos) > 0.5f) movedAt = t;
        maxSpeed = std::max(maxSpeed, flatDist(p, prev) * static_cast<float>(TICKS_PER_SECOND));
        prev = p;
        if (shotAt < 0 && countEvents(*game, EventKind::EnemySniper) > 0) shotAt = t;
    }
    REQUIRE(movedAt >= 0);
    const float repoSec = static_cast<float>(movedAt) / 60.0f;
    MESSAGE("Sniper reposition after " << repoSec << " s (target ~" << sn.repositionTime
                                       << " s), top speed " << maxSpeed << " m/s (target " << sn.runSpeed
                                       << "), shot after " << static_cast<float>(shotAt) / 60.0f << " s");
    CHECK(repoSec >= sn.repositionTime - 0.15f);
    CHECK(repoSec <= sn.repositionTime + 1.0f);
    CHECK(maxSpeed >= 0.80f * sn.runSpeed);
    CHECK(shotAt >= 0); // flanked around the wall and regained sight
}

TEST_CASE("Sniper upgrade: penetration through light wooden cover (crate), concrete/container block 100%, no blind wallhacking") {
    const auto values = valuesWith([](Values& v) { v.sniperEnemy.hitStill = 1.0f; });
    const SniperValues& sn = values->sniperEnemy;

    auto buildCover = [](BlockKind kind, Vec3 center, Vec3 size) {
        Block b;
        b.center = center;
        b.size = size;
        b.kind = kind;
        return b;
    };

    // 1. Light wooden cover (crate, 1.2 m deep): after direct sight contact, Sniper penetrates crate with reduced damage.
    {
        const Block crate = buildCover(BlockKind::Crate, {2.2f, 0.9f, 1.5f}, {2.4f, 1.8f, 1.2f});
        auto game = newGame(openArea({crate}), values);
        game->setArmor(0.0f);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({-0.2f, 0.0f, 0.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        for (int t = 0; t < seconds(3.0f) && !game->enemyInCombat(eIdx); ++t) game->step({});
        REQUIRE(game->enemyInCombat(eIdx));
        // Let him aim briefly, then duck right behind the wooden crate.
        runTicks(*game, 0, seconds(0.7f));
        game->teleportPlayer({2.2f, 0.0f, 0.0f}, 0.0f);
        REQUIRE_FALSE(visibleFromEnemy(*game, eIdx));

        const float hpBefore = game->state().player.health;
        int shots = 0, impacts = 0, exits = 0;
        for (int t = 0; t < seconds(3.0f) && shots == 0; ++t) {
            game->step({});
            shots += countEvents(*game, EventKind::EnemySniper);
            impacts += countEvents(*game, EventKind::Impact);
            exits += countEvents(*game, EventKind::ExitHole);
        }
        const float dmg = hpBefore - game->state().player.health;
        MESSAGE("Sniper penetration through wooden crate: shots " << shots << ", impacts " << impacts
                                                                 << ", exits " << exits << ", damage " << dmg
                                                                 << " (expected " << sn.damage * sn.penetrationFactor << ")");
        CHECK(shots == 1);
        CHECK(impacts >= 1);
        CHECK(exits >= 1);
        CHECK(dmg == doctest::Approx(sn.damage * sn.penetrationFactor));
    }

    // 2. Hard cover (concrete wall 0.5 m and metal container 2.44 m): blocks 100%.
    const Block hardCover[2] = {
        buildCover(BlockKind::Wall, {2.2f, 1.5f, 1.5f}, {3.0f, 3.0f, 0.5f}),
        buildCover(BlockKind::Metal, {2.2f, 1.3f, 2.2f}, {2.44f, 2.6f, 2.44f}),
    };
    for (int idx = 0; idx < 2; ++idx) {
        CAPTURE(idx);
        auto game = newGame(openArea({hardCover[idx]}), values);
        game->setArmor(0.0f);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({-0.2f, 0.0f, 0.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        for (int t = 0; t < seconds(3.0f) && !game->enemyInCombat(eIdx); ++t) game->step({});
        REQUIRE(game->enemyInCombat(eIdx));
        runTicks(*game, 0, seconds(0.7f));
        game->teleportPlayer({2.2f, 0.0f, 0.0f}, 0.0f);
        REQUIRE_FALSE(visibleFromEnemy(*game, eIdx));

        const float hpBefore = game->state().player.health;
        int shots = 0;
        for (int t = 0; t < seconds(3.5f); ++t) {
            game->step({});
            shots += countEvents(*game, EventKind::EnemySniper);
        }
        CHECK(shots == 0);
        CHECK(game->state().player.health == doctest::Approx(hpBefore));
    }

    // 3. Fairness: no blind wallhacking if the Sniper never saw the player directly before.
    {
        const Block crate = buildCover(BlockKind::Crate, {2.2f, 0.9f, 1.5f}, {2.4f, 1.8f, 1.2f});
        auto game = newGame(openArea({crate}), values);
        game->setArmor(0.0f);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({2.2f, 0.0f, 0.0f}, 0.0f); // hidden behind crate from the start
        const int eIdx = game->spawnEnemy(EnemyType::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        REQUIRE_FALSE(visibleFromEnemy(*game, eIdx));
        // Player shoots once: Sniper hears the shot and enters combat, but must not shoot blindly through cover.
        game->step({BTN_FIRE, 0.0f, 0.0f});
        REQUIRE(game->enemyInCombat(eIdx));
        const float hpBefore = game->state().player.health;
        int shots = 0;
        for (int t = 0; t < seconds(3.5f); ++t) {
            game->step({});
            shots += countEvents(*game, EventKind::EnemySniper);
        }
        CHECK(shots == 0);
        CHECK(game->state().player.health == doctest::Approx(hpBefore));
    }
}

// ---------------------------------------------------------------------------
// Infiltrator upgrade: no warning, backstab 115 vs frontal 60, true rear
// flanking, one-time tactical smoke, deterministic evasive zig-zags.
// ---------------------------------------------------------------------------

TEST_CASE("Infiltrator upgrade: no warning, backstab 120 vs frontal stab 70 and new TOML values") {
    const auto values = loadTestValues();
    const InfiltratorValues& inf = values->infiltrator;
    CHECK(inf.health == doctest::Approx(120.0f));
    CHECK(inf.damage == doctest::Approx(5.0f));
    CHECK(inf.warnDistance == doctest::Approx(0.0f));
    CHECK(inf.flankMaxTime == doctest::Approx(4.5f));
    CHECK(inf.knifeDamage == doctest::Approx(50.0f));
    CHECK(inf.knifeBackstabDamage == doctest::Approx(100.0f));
    CHECK(inf.knifeBackstabAngle == doctest::Approx(75.0f));
    CHECK(inf.smokeDuration == doctest::Approx(0.0f));
    CHECK(inf.smokeRadius == doctest::Approx(4.2f));
    CHECK(inf.zigzagWidth == doctest::Approx(2.6f));
    CHECK(inf.zigzagInterval == doctest::Approx(0.75f));

    // Pure knife damage measurement without stray SMG hits.
    const auto knifeOnly = valuesWith([](Values& v) {
        v.infiltrator.hitClose = 0.0f;
        v.infiltrator.hitDistant = 0.0f;
    });

    auto measureStab = [&](Vec3 enemyPos, float enemyFacing) {
        auto game = newGame(openArea(), knifeOnly);
        game->setArmor(0.0f);
        game->setEnemiesStandStill(true);
        game->teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f); // player faces +Z
        game->spawnEnemy(EnemyType::Infiltrator, enemyPos, enemyFacing);
        const float hpBefore = game->state().player.health;
        int warnings = 0;
        bool hit = false;
        for (int t = 0; t < seconds(5.0f) && !hit; ++t) {
            game->step({});
            warnings += countEvents(*game, EventKind::EnemyClose);
            for (const Event& e : game->events()) {
                if (e.kind == EventKind::EnemyKnife && e.value == 1) hit = true;
            }
        }
        REQUIRE(hit);
        CHECK(warnings == 0);
        return hpBefore - game->state().player.health;
    };

    // Frontal (+Z) and side (90 deg): normal stab = configured knifeDamage (70).
    CHECK(measureStab({0.0f, 0.0f, 1.4f}, PI) == doctest::Approx(inf.knifeDamage));
    CHECK(measureStab({1.4f, 0.0f, 0.0f}, -0.5f * PI) == doctest::Approx(inf.knifeDamage));
    // Directly from behind (-Z) and diagonally from behind (45 deg behind back, within +-75 deg): backstab = 120!
    CHECK(measureStab({0.0f, 0.0f, -1.4f}, 0.0f) == doctest::Approx(inf.knifeBackstabDamage));
    CHECK(measureStab({1.0f, 0.0f, -1.0f}, -0.25f * PI) == doctest::Approx(inf.knifeBackstabDamage));
}

TEST_CASE("Infiltrator upgrade: true rear flanking based on player look direction") {
    // Briefly disable smoke to measure the pure flanking route around the field of view to the back.
    const auto noSmoke = valuesWith([](Values& v) { v.infiltrator.smokeDuration = 0.0f; });

    // Case 1: player faces +Z (yaw = 0), Infiltrator starts frontally at z = +22 -> flanks to the back (z < -0.5).
    {
        auto game = newGame(openArea(), noSmoke);
        game->setInvulnerable(true);
        game->teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const int eIdx = game->spawnEnemy(EnemyType::Infiltrator, {0.0f, 0.0f, 22.0f}, PI);
        float maxSide = 0.0f, minZ = 100.0f;
        int stabTick = -1;
        Vec3 stabPos;
        for (int t = 0; t < seconds(16.0f) && stabTick < 0; ++t) {
            game->step({});
            const Vec3 p = enemy(*game, eIdx).figure.pos;
            maxSide = std::max(maxSide, std::fabs(p.x));
            minZ = std::min(minZ, p.z);
            if (countEvents(*game, EventKind::EnemyKnife) > 0) {
                stabTick = t;
                stabPos = p;
            }
        }
        MESSAGE("Infiltrator flank (+Z look): max |x| = " << maxSide << " m, min z = " << minZ << " m, stab at ("
                                                          << stabPos.x << ", " << stabPos.z << ")");
        REQUIRE(stabTick >= 0);
        CHECK(maxSide > 5.0f);
        CHECK(minZ < -0.5f); // genuinely walked behind the player's back
    }

    // Case 2: player faces -Z (yaw = PI), Infiltrator starts frontally at z = -22 -> flanks to the back (z > +0.5).
    {
        auto game = newGame(openArea(), noSmoke);
        game->setInvulnerable(true);
        game->teleportPlayer({0.0f, 0.0f, 0.0f}, PI);
        const int eIdx = game->spawnEnemy(EnemyType::Infiltrator, {0.0f, 0.0f, -22.0f}, 0.0f);
        float maxSide = 0.0f, maxZ = -100.0f;
        int stabTick = -1;
        for (int t = 0; t < seconds(16.0f) && stabTick < 0; ++t) {
            game->step({0, PI, 0.0f});
            const Vec3 p = enemy(*game, eIdx).figure.pos;
            maxSide = std::max(maxSide, std::fabs(p.x));
            maxZ = std::max(maxZ, p.z);
            if (countEvents(*game, EventKind::EnemyKnife) > 0) stabTick = t;
        }
        MESSAGE("Infiltrator flank (-Z look): max |x| = " << maxSide << " m, max z = " << maxZ << " m");
        REQUIRE(stabTick >= 0);
        CHECK(maxSide > 5.0f);
        CHECK(maxZ > 0.5f); // mirrors cleanly with player's look direction
    }
}

TEST_CASE("Infiltrator upgrade: smoke cloud disabled by default") {
    const auto values = loadTestValues();
    REQUIRE(values->infiltrator.smokeDuration == doctest::Approx(0.0f));

    // 1. Spotted frontally at range -> drops NO smoke clouds.
    {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f); // looking directly +Z at Infiltrator
        game->spawnEnemy(EnemyType::Infiltrator, {0.0f, 0.0f, 18.0f}, PI);
        int smokeStarts = 0;
        for (int t = 0; t < seconds(4.0f); ++t) {
            game->step({});
            smokeStarts += countEvents(*game, EventKind::SmokeStart);
        }
        CHECK(smokeStarts == 0);
        CHECK(game->state().smoke.empty());
    }

    // 2. Shot while facing away -> drops NO smoke clouds.
    {
        auto game = newGame(openArea(), values);
        game->setInvulnerable(true);
        game->teleportPlayer({0.0f, 0.0f, 0.0f}, PI);
        const int eIdx = game->spawnEnemy(EnemyType::Infiltrator, {12.0f, 0.0f, 12.0f}, 0.25f * PI); // facing away
        const SoldierState& es = enemy(*game, eIdx);
        const AimAngles aim = aimAt(*game, es.figure.pos + Vec3{0.0f, 1.15f, 0.0f});
        runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 10, aim.yaw, aim.pitch);
        REQUIRE(game->state().smoke.empty());
        int smokeStarts = 0;
        for (int t = 0; t < seconds(4.0f); ++t) {
            const AimAngles b = aimAt(*game, es.figure.pos + Vec3{0.0f, 1.15f, 0.0f});
            game->step({BTN_AIM | (t == 0 ? BTN_FIRE : 0u), b.yaw, b.pitch});
            smokeStarts += countEvents(*game, EventKind::SmokeStart);
        }
        CHECK(smokeStarts == 0);
        CHECK(game->state().smoke.empty());
    }
}

TEST_CASE("Infiltrator upgrade: deterministic evasive zig-zags while sprinting") {
    const auto noSmoke = valuesWith([](Values& v) { v.infiltrator.smokeDuration = 0.0f; });
    auto runZigZag = [&]() {
        auto game = newGame(openArea(), noSmoke);
        game->setInvulnerable(true);
        // Player faces -Z: Infiltrator at +Z is already behind him and sprints in zig-zags.
        game->teleportPlayer({0.0f, 0.0f, 0.0f}, PI);
        const int eIdx = game->spawnEnemy(EnemyType::Infiltrator, {0.0f, 0.0f, 26.0f}, PI);
        int dir = 0, changes = 0;
        Vec3 prev = enemy(*game, eIdx).figure.pos;
        for (int t = 0; t < seconds(6.0f); ++t) {
            game->step({0, PI, 0.0f});
            const Vec3 p = enemy(*game, eIdx).figure.pos;
            const float vx = (p.x - prev.x) * static_cast<float>(TICKS_PER_SECOND);
            prev = p;
            if (flatDist(p, {}) < 4.0f) break;
            if (vx > 0.8f && dir != 1) {
                if (dir != 0) ++changes;
                dir = 1;
            } else if (vx < -0.8f && dir != -1) {
                if (dir != 0) ++changes;
                dir = -1;
            }
        }
        return std::pair<int, std::uint64_t>{changes, game->checksum()};
    };
    const auto a = runZigZag();
    const auto b = runZigZag();
    MESSAGE("Infiltrator zig-zag: " << a.first << " direction changes while sprinting");
    CHECK(a.first >= 2);
    CHECK(a.second == b.second); // 100% deterministic
}

TEST_CASE("Phantom: teleports onto warehouse roof, trusses, shelves & climb-only containers without floating") {
    const auto values = loadTestValues();

    auto aimCompensated = [](const Game& game, Vec3 target, std::uint32_t buttons) {
        const PlayerState& ps = game.state().player;
        const Vec3 eye = ps.pos + Vec3{0.0f, ps.eyeHeight, 0.0f};
        const Vec3 d = target - eye;
        const float flat = std::max(std::hypot(d.x, d.z), 1.0e-4f);
        Input in{};
        in.buttons = buttons;
        in.yaw = std::atan2(d.x, d.z) - ps.recoilYaw;
        in.pitch = std::clamp(std::atan2(d.y, flat) - ps.recoilPitch, -1.4f, 1.4f);
        return in;
    };

    auto shootUntilTeleport = [&](Game& game, int idx, int maxTicks = 45) {
        bool teleported = false;
        for (int t = 0; t < maxTicks && !teleported; ++t) {
            const Vec3 chest = enemy(game, idx).figure.pos + Vec3{0.0f, 1.2f, 0.0f};
            game.step(aimCompensated(game, chest, BTN_FIRE | BTN_AIM));
            if (countEvents(game, EventKind::PhantomTeleport) > 0) teleported = true;
        }
        return teleported;
    };

    auto groundedAt = [](Game& game, Vec3 pos) {
        const RayHit hit = game.physics().raycast({pos.x, pos.y + 0.35f, pos.z}, {0.0f, -1.0f, 0.0f}, 0.65f, false);
        return hit.hit && hit.normal.y >= 0.75f && std::fabs(hit.pos.y - pos.y) <= 0.25f;
    };

    // 1. Warehouse ("Lagerhalle") 9 m south wall top (0.5 m wide, zero navmesh) with diagonal player aim:
    // Phantom teleports onto the 9 m roof, stays up there (does not snap back to ground), lands katana slash,
    // and shadow-drops cleanly back onto the navmesh once the player leaves the roof.
    auto runWarehouseWall = [&]() {
        Game game(buildIndustrialMap(), values, 411);
        game.stopWaves();
        game.setInvulnerable(false);

        const Vec3 roofPos{-4.0f, 9.0f, -15.0f};
        const Vec3 phantomGround{2.0f, 0.0f, -5.0f};
        game.teleportPlayer(roofPos, 0.54f);
        const int idx = game.spawnEnemy(EnemyType::Phantom, phantomGround, PI);
        REQUIRE(idx >= 0);

        REQUIRE(shootUntilTeleport(game, idx));
        const Vec3 landed = enemy(game, idx).figure.pos;
        CHECK(landed.y == doctest::Approx(9.0f).epsilon(0.35));
        CHECK(flatDist(landed, roofPos) >= 0.80f);
        CHECK(flatDist(landed, roofPos) <= 4.25f);
        CHECK(game.physics().characterFits(landed, false));
        CHECK(groundedAt(game, landed));

        // Must stay on the 9 m roof across subsequent ticks (never snap back to y = 0) and connect katana slash.
        bool sawSlashHit = false;
        float minRoofY = landed.y;
        for (int t = 0; t < seconds(1.0f); ++t) {
            game.step({0, 0.54f, 0.0f});
            const Vec3 p = enemy(game, idx).figure.pos;
            minRoofY = std::min(minRoofY, p.y);
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::PhantomKatanaSlash && ev.value == 1) sawSlashHit = true;
            }
        }
        CHECK(minRoofY > 8.5f);
        CHECK(sawSlashHit);

        // Once the player drops back to the yard floor, Phantom shadow-drops cleanly back onto the navmesh.
        game.setInvulnerable(true);
        game.teleportPlayer({0.0f, 0.0f, 4.0f}, PI);
        bool returnedToNav = false;
        for (int t = 0; t < seconds(3.0f) && !returnedToNav; ++t) {
            game.step({0, PI, 0.0f});
            if (enemy(game, idx).figure.pos.y < 6.0f) returnedToNav = true;
        }
        CHECK(returnedToNav);
        CHECK(groundedAt(game, enemy(game, idx).figure.pos));
        return game.checksum();
    };
    const std::uint64_t hashA = runWarehouseWall();
    const std::uint64_t hashB = runWarehouseWall();
    CHECK(hashA == hashB); // 100% deterministic

    // 2. Warehouse 9 m roof truss (0.3 m wide, zero navmesh) and 3 m warehouse shelf (zero navmesh):
    for (const std::pair<Vec3, Vec3>& spot :
         {std::pair<Vec3, Vec3>{{-4.0f, 9.0f, -27.0f}, {-2.5f, 0.0f, -20.0f}},
          std::pair<Vec3, Vec3>{{-10.0f, 3.0f, -24.0f}, {-8.0f, 0.0f, -18.0f}}}) {
        CAPTURE(spot.first.x);
        CAPTURE(spot.first.y);
        CAPTURE(spot.first.z);
        Game game(buildIndustrialMap(), values, 412);
        game.stopWaves();
        game.setInvulnerable(true);
        game.teleportPlayer(spot.first, 0.0f);
        const int idx = game.spawnEnemy(EnemyType::Phantom, spot.second, PI);
        REQUIRE(idx >= 0);

        REQUIRE(shootUntilTeleport(game, idx));
        const Vec3 landed = enemy(game, idx).figure.pos;
        CHECK(landed.y == doctest::Approx(spot.first.y).epsilon(0.35));
        CHECK(flatDist(landed, spot.first) <= 4.25f);
        CHECK(game.physics().characterFits(landed, false));
        CHECK(groundedAt(game, landed));
        // Remains elevated after stepping several ticks.
        runTicks(game, 0, 15, 0.0f, 0.0f);
        CHECK(enemy(game, idx).figure.pos.y == doctest::Approx(spot.first.y).epsilon(0.35));
    }

    // 3. Climb-only container roof (FLAG_CLIMB only, excluded from default nearestPoint):
    {
        Game game(buildIndustrialMap(), values, 413);
        game.stopWaves();
        game.setInvulnerable(true);
        const Vec3 containerRoof{-18.8f, 2.6f, 21.0f};
        const Vec3 phantomGround{-10.0f, 0.0f, 21.0f};
        game.teleportPlayer(containerRoof, 0.5f * PI);
        const int idx = game.spawnEnemy(EnemyType::Phantom, phantomGround, -0.5f * PI);
        REQUIRE(idx >= 0);

        REQUIRE(shootUntilTeleport(game, idx));
        const Vec3 landed = enemy(game, idx).figure.pos;
        CHECK(landed.y == doctest::Approx(2.6f).epsilon(0.35));
        CHECK(flatDist(landed, containerRoof) <= 4.25f);
        CHECK(game.physics().characterFits(landed, false));
        CHECK(groundedAt(game, landed));
    }

    // 4. Safety check: player perched on a tiny isolated 0.20 m pillar surrounded by a 6 m drop ->
    // Phantom must NOT teleport floating in midair.
    {
        auto game = newGame(openArea({wall({0.0f, 3.0f, 0.0f}, {0.20f, 6.0f, 0.20f})}), values);
        game->setInvulnerable(true);
        game->teleportPlayer({0.0f, 6.0f, 0.0f}, 0.0f);
        const int idx = game->spawnEnemy(EnemyType::Phantom, {0.0f, 0.0f, 10.0f}, PI);
        REQUIRE(idx >= 0);
        const float hpBefore = enemy(*game, idx).health;

        const bool teleported = shootUntilTeleport(*game, idx, 35);
        CHECK_FALSE(teleported);
        CHECK(enemy(*game, idx).health < hpBefore); // shot actually hit the Phantom
        CHECK(enemy(*game, idx).figure.pos.y < 0.5f);
    }
}
