// Tests for Track B (Mega-Update v9): special waves, mid-wave mini-contracts (HVT & supply crate),
// rare loot drops & rental weapons, buffs and killstreak rewards (UAV, mortar strike, combat overdrive).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"

#include <cmath>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map openWavesMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

template <typename Mutator>
std::shared_ptr<const Values> valuesWith(Mutator mutator) {
    Values v = *loadTestValues();
    mutator(v);
    return std::make_shared<const Values>(v);
}

// Reliably kills an enemy by knife stab from behind.
void killEnemyByKnife(Game& game, const Values& values, std::size_t idx) {
    const SoldierState& g = game.state().soldiers[idx];
    const float dir = g.figure.yaw;
    const Vec3 behind = g.figure.pos - Vec3{std::sin(dir), 0.0f, std::cos(dir)} * 1.1f;
    game.teleportPlayer(behind, dir);
    game.step({0, dir, 0.0f});
    game.step({BTN_KNIFE, dir, 0.0f});
    runTicks(game, 0, seconds(values.knife.duration) + 3, dir, 0.0f);
}

bool hasEvent(const Game& game, EventKind kind) {
    for (const Event& e : game.events()) {
        if (e.kind == kind) return true;
    }
    return false;
}

} // namespace

TEST_CASE("Events: special wave preview in intermission from wave 3, deterministic without direct repeat") {
    const auto values = valuesWith([](Values& v) {
        v.waves.startEnemies = 1;
        v.waves.enemiesPerWave = 0;
        v.waves.intermission = 2.0f;
        v.waves.spawnInterval = 0.0f;
    });

    auto simulateUntilWave = [&](std::uint64_t seed, int targetWave, std::vector<SpecialWave>& previews) {
        Game game(openWavesMap(), values, seed);
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.startWave(2);
        for (int w = 2; w < targetWave; ++w) {
            // Wait until enemy spawns, then kill all enemies -> intermission -> next wave
            for (int t = 0; t < seconds(5.0f) && game.livingSoldiers() == 0; ++t) game.step({});
            REQUIRE(game.livingSoldiers() >= 1);
            for (std::size_t i = 0; i < game.state().soldiers.size(); ++i) {
                if (game.state().soldiers[i].alive) {
                    killEnemyByKnife(game, *values, i);
                }
            }
            for (int t = 0; t < 15 && game.state().waves.phase != WavePhase::Break; ++t) game.step({});
            REQUIRE(game.state().waves.phase == WavePhase::Break);
            previews.push_back(game.state().waves.specialPreview);
            // Let intermission expire -> next wave starts
            runTicks(game, 0, seconds(values->waves.intermission) + 5);
            REQUIRE(game.state().waves.phase == WavePhase::Combat);
            REQUIRE(game.state().waves.wave == w + 1);
        }
    };

    std::vector<SpecialWave> runA, runB;
    simulateUntilWave(42, 7, runA);
    simulateUntilWave(42, 7, runB);
    REQUIRE(runA.size() == 5); // Previews for waves 3, 4, 5, 6, 7
    CHECK(runA == runB);       // 100% deterministic with same seed
    CHECK(runA[0] != SpecialWave::None); // Wave 3 = special wave
    CHECK(runA[1] == SpecialWave::None); // Wave 4 = normal
    CHECK(runA[2] == SpecialWave::None); // Wave 5 = normal
    CHECK(runA[3] != SpecialWave::None); // Wave 6 = special wave
    CHECK(runA[3] != runA[0]);           // no two identical special waves in a row
    CHECK(runA[4] == SpecialWave::None); // Wave 7 = normal
}

TEST_CASE("Events: Blackout shortens enemy sight range, gives +25% XP bonus and reports PowerOn after wave end") {
    const auto values = loadTestValues();
    // Soldier sightRange normal = 42 m, Blackout = 42 * 0.72 = 30.24 m.
    auto checkSpotting = [&](SpecialWave active, float distance) {
        Game game(openWavesMap(), values, 11);
        game.setInvulnerable(true);
        game.stopWaves();
        game.testSetSpecialWave(SpecialWave::None, active);
        const int eIdx = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, distance}, PI);
        REQUIRE(eIdx >= 0);
        for (int t = 0; t < seconds(4.5f); ++t) {
            game.step({});
            if (game.enemyInCombat(eIdx)) return true;
        }
        return false;
    };

    CHECK(checkSpotting(SpecialWave::None, 35.0f));
    CHECK_FALSE(checkSpotting(SpecialWave::Blackout, 35.0f));
    CHECK(checkSpotting(SpecialWave::Blackout, 20.0f));

    // XP bonus (+25%) & PowerOn event at wave end
    const auto miniValues = valuesWith([](Values& v) {
        v.waves.startEnemies = 1;
        v.waves.enemiesPerWave = 0;
        v.waves.spawnInterval = 0.0f;
        v.streaks = StreakValues{};
        v.medals = MedalValues{};
    });
    auto killXpWith = [&](SpecialWave preview, bool* powerOnReported) {
        Game game(openWavesMap(), miniValues, 15);
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.testSetSpecialWave(preview, SpecialWave::None);
        game.startWave(3);
        for (int t = 0; t < seconds(3.0f) && game.livingSoldiers() == 0; ++t) game.step({});
        REQUIRE(game.livingSoldiers() == 1);
        const SoldierState& g = game.state().soldiers[0];
        const float dir = g.figure.yaw;
        game.teleportPlayer(g.figure.pos - Vec3{std::sin(dir), 0.0f, std::cos(dir)} * 1.1f, dir);
        game.step({0, dir, 0.0f});
        bool sawPowerOn = false;
        game.step({BTN_KNIFE, dir, 0.0f});
        for (int t = 0; t < seconds(miniValues->knife.duration) + 5; ++t) {
            game.step({0, dir, 0.0f});
            for (const Event& e : game.events()) {
                if (e.kind == EventKind::SpecialWaveAnnounce &&
                    e.value == static_cast<int>(SpecialWave::Blackout) && e.strength < 0.0f) {
                    sawPowerOn = true;
                }
            }
        }
        if (powerOnReported) *powerOnReported = sawPowerOn;
        return game.state().hud.xpTotal;
    };

    const int xpNormal = killXpWith(SpecialWave::None, nullptr);
    bool powerOn = false;
    const int xpBlackout = killXpWith(SpecialWave::Blackout, &powerOn);
    CHECK(xpBlackout > xpNormal);
    CHECK(powerOn);
}

TEST_CASE("Events: special waves Assault (Rushers/Infiltrators + faster spawn) and Juggernaut Squad") {
    const auto values = valuesWith([](Values& v) {
        v.waves.maxActive = v.waves.maxActiveLate = 64;
        v.waves.spawnInterval = 1.0f;
    });

    // 1) Assault: 65% Rushers, rest Infiltrators, faster spawning
    {
        Game normal(buildIndustrialMap(), values, 7);
        normal.setInvulnerable(true);
        normal.startWave(3);
        runTicks(normal, 0, seconds(6.0f));
        const int aliveNormal = normal.livingSoldiers();

        Game assault(buildIndustrialMap(), values, 7);
        assault.setInvulnerable(true);
        assault.testSetSpecialWave(SpecialWave::Ambush, SpecialWave::None);
        assault.startWave(3);
        CHECK(assault.state().waves.specialActive == SpecialWave::Ambush);
        runTicks(assault, 0, seconds(6.0f));
        CHECK(assault.livingSoldiers() > aliveNormal); // faster spawn!

        runTicks(assault, 0, seconds(25.0f));
        int rushers = 0, infiltrators = 0, others = 0;
        for (const SoldierState& g : assault.state().soldiers) {
            if (g.type == EnemyType::Rusher) ++rushers;
            else if (g.type == EnemyType::Infiltrator) ++infiltrators;
            else ++others;
        }
        CHECK(others == 0);
        CHECK(rushers == static_cast<int>(std::lround(assault.state().waves.total *
                                                       values->specialWaves.ambushRusherRatio)));
        CHECK(infiltrators == assault.state().waves.total - rushers);
    }

    // 2) Juggernaut Squad: guaranteed Juggernaut + escort already in wave 3
    {
        Game jugg(buildIndustrialMap(), values, 9);
        jugg.setInvulnerable(true);
        jugg.testSetSpecialWave(SpecialWave::JuggernautDeploy, SpecialWave::None);
        jugg.startWave(3);
        CHECK(jugg.state().waves.specialActive == SpecialWave::JuggernautDeploy);
        runTicks(jugg, 0, seconds(30.0f));
        int juggs = 0, grenadiers = 0, armored = 0;
        for (const SoldierState& g : jugg.state().soldiers) {
            if (g.type == EnemyType::Juggernaut) ++juggs;
            else if (g.type == EnemyType::Grenadier) ++grenadiers;
            else if (g.type == EnemyType::Armored) ++armored;
        }
        CHECK(juggs >= 1);
        CHECK(grenadiers >= 1);
        CHECK(armored >= 1);
    }
}

TEST_CASE("Events: mini-contract HVT (HP boost, helmet, reward on kill) and Supply Crate (secure + guaranteed loot + timeout)") {
    const auto values = loadTestValues();

    // 1) HVT contract: automatically from wave `minWave` after `startAfterSec` -> HP boost + helmet -> kill grants team XP & ContractComplete
    {
        const auto wFast = valuesWith([](Values& v) {
            // In-game mini-contracts only start from wave 4 (config/waves.toml). Test sets the wave itself
            // so wave 2 only has simple Soldiers and does not depend on balance numbers.
            v.miniContract.fromWave = 2;
            v.miniContract.startDelaySec = 1.0f;
            v.miniContract.duration = 20.0f;
            v.waves.spawnInterval = 0.0f;
        });
        Game game(openWavesMap(), wFast, 23);
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.startWave(2);
        runTicks(game, 0, seconds(1.5f));
        REQUIRE(game.state().waves.contractActive);
        REQUIRE(game.state().waves.contractKind == MiniContractKind::Hvt);
        const int idx = game.state().waves.contractTargetIndex;
        REQUIRE(idx >= 0);
        REQUIRE(static_cast<std::size_t>(idx) < game.state().soldiers.size());
        const SoldierState& hvt = game.state().soldiers[static_cast<std::size_t>(idx)];
        CHECK(hvt.helmet);
        CHECK(hvt.health > wFast->soldier.health * 1.1f);

        game.setArmor(10.0f);
        const int xpBefore = game.state().hud.xpTotal;
        // Kill HVT by knife from behind (standing still so he doesn't turn away)
        const float dir = hvt.figure.yaw;
        const Vec3 behind = hvt.figure.pos - Vec3{std::sin(dir), 0.0f, std::cos(dir)} * 1.1f;
        game.teleportPlayer(behind, dir);
        game.step({0, dir, 0.0f});
        bool done = false;
        game.step({BTN_KNIFE, dir, 0.0f});
        for (int t = 0; t < seconds(wFast->knife.duration) + 5; ++t) {
            game.step({0, dir, 0.0f});
            if (hasEvent(game, EventKind::ContractComplete)) done = true;
        }
        CHECK(done);
        CHECK_FALSE(game.state().waves.contractActive);
        CHECK(game.state().waves.contractCompleted);
        CHECK(game.state().hud.xpTotal >= xpBefore + wFast->miniContract.hvtXp);
        CHECK(game.state().player.armor == doctest::Approx(game.state().player.armorMax));
    }

    // 2) Supply Crate: holding [E] secures it -> team XP, full armor & guaranteed Epic/Legendary loot
    {
        Game game(openWavesMap(), values, 29);
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.startWave(4);
        const Vec3 cratePos{4.0f, 0.0f, 0.0f};
        game.testSetMiniObjective(MiniContractKind::Supply, cratePos, -1, 30.0f);
        game.setArmor(0.0f);
        game.teleportPlayer(cratePos + Vec3{-1.0f, 0.0f, 0.0f}, 0.0f);

        const int xpBefore = game.state().hud.xpTotal;
        bool done = false;
        for (int t = 0; t < seconds(values->miniContract.supplyHoldDuration) + 12; ++t) {
            game.step({BTN_PLATE, 0.0f, 0.0f});
            if (hasEvent(game, EventKind::ContractComplete)) {
                done = true;
                break;
            }
        }
        CHECK(done);
        CHECK_FALSE(game.state().waves.contractActive);
        CHECK(game.state().waves.contractCompleted);
        CHECK(game.state().hud.xpTotal >= xpBefore + values->miniContract.supplyXp);
        CHECK(game.state().player.armor == doctest::Approx(game.state().player.armorMax));
        bool rareLootPresent = false;
        for (const LootDrop& b : game.state().loot) {
            if (b.rarity == LootRarity::Epic || b.rarity == LootRarity::Legendary) {
                rareLootPresent = true;
            }
        }
        CHECK(rareLootPresent);
    }

    // 3) Timeout: expiry reports ContractFailed and cleans up the Supply Crate
    {
        Game game(openWavesMap(), values, 31);
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.startWave(4);
        game.testSetMiniObjective(MiniContractKind::Supply, {12.0f, 0.0f, 0.0f}, -1, 0.5f);
        bool failed = false;
        for (int t = 0; t < seconds(1.0f); ++t) {
            game.step({});
            if (hasEvent(game, EventKind::ContractFailed)) failed = true;
        }
        CHECK(failed);
        CHECK_FALSE(game.state().waves.contractActive);
        CHECK_FALSE(game.state().waves.contractCompleted);
        for (const WorldObject& o : game.state().worldObjects) {
            CHECK(o.kind != WorldObjectKind::SupplyCrate);
        }
    }
}

TEST_CASE("Events: rare loot drops (Titan Plates, Adrenaline, Overcharge) & deterministic rental weapon") {
    const auto values = loadTestValues();

    // 1) Rare: Titan Plates (full armor + +2 spare plates)
    {
        Game game(openWavesMap(), values, 5);
        game.stopWaves();
        game.setArmor(20.0f);
        const int platesBefore = game.state().player.sparePlates;
        LootDrop titan;
        titan.kind = LOOT_BUFF_ARMOR;
        titan.rarity = LootRarity::Rare;
        titan.pos = game.state().player.pos + Vec3{0.5f, 0.0f, 0.0f};
        game.mutableState().loot.push_back(titan);

        game.step({});
        CHECK(game.state().player.armor == doctest::Approx(game.state().player.armorMax));
        CHECK(game.state().player.sparePlates == platesBefore + 2);
        CHECK(game.state().loot.empty());
    }

    // 2) Epic: Overcharge (+25% damage) & Adrenaline (+20% speed)
    {
        Game game(openWavesMap(), values, 5);
        game.stopWaves();
        const float baseDamage = game.weapon().damage;
        const float baseSpeed = game.weapon().moveSpeedFactor;

        LootDrop dmgDrop;
        dmgDrop.kind = LOOT_BUFF_DAMAGE;
        dmgDrop.rarity = LootRarity::Epic;
        dmgDrop.pos = game.state().player.pos + Vec3{0.4f, 0.0f, 0.0f};
        game.mutableState().loot.push_back(dmgDrop);
        game.step({});
        CHECK(game.state().player.buffDamageRemaining > 40.0f);
        CHECK((game.state().player.buffMask & 1u) != 0);
        CHECK(game.weapon().damage == doctest::Approx(baseDamage * values->loot.damageBuffFactor));

        LootDrop speedDrop;
        speedDrop.kind = LOOT_BUFF_SPEED;
        speedDrop.rarity = LootRarity::Epic;
        speedDrop.pos = game.state().player.pos + Vec3{-0.4f, 0.0f, 0.0f};
        game.mutableState().loot.push_back(speedDrop);
        game.step({});
        CHECK(game.state().player.buffSpeedRemaining > 40.0f);
        CHECK((game.state().player.buffMask & 2u) != 0);
        CHECK(game.weapon().moveSpeedFactor == doctest::Approx(baseSpeed * values->loot.speedBuffFactor));
    }

    // 3) Legendary: Rental weapon - pick up with [E], fully modded & 100% deterministic from (weapon, seed)
    {
        auto takeRental = [&](std::uint32_t seed) {
            Game game(openWavesMap(), values, 13);
            game.stopWaves();
            LootDrop rental;
            rental.kind = LOOT_RENTAL_WEAPON;
            rental.rarity = LootRarity::Legendary;
            rental.weapon = static_cast<int>(WeaponClass::Smg);
            rental.seed = seed;
            rental.pos = game.state().player.pos + Vec3{0.8f, 0.0f, 0.0f};
            game.mutableState().loot.push_back(rental);

            // Without [E] the rental weapon stays on the ground (no accidental overwrite when walking over!)
            game.step({});
            CHECK(game.state().loot.size() == 1);
            CHECK(game.state().player.canInteract);
            CHECK(game.state().player.interactKind == 4);

            // Pick up with [E]
            game.step({BTN_PLATE, 0.0f, 0.0f});
            CHECK(game.state().loot.empty());
            CHECK(game.state().player.hasRentalWeapon);
            CHECK(game.weapon().weaponClass == WeaponClass::Smg);
            CHECK(game.build().count() >= 4);
            CHECK_FALSE(game.build().in(Slot::Cosmetic).empty());
            return game.build();
        };

        const Build buildA = takeRental(98765u);
        const Build buildB = takeRental(98765u);
        CHECK(buildA == buildB);
    }
}

TEST_CASE("Events: Killstreaks (UAV, Mortar Strike with kills, Combat Overdrive) and reset on death") {
    const auto values = valuesWith([](Values& v) {
        v.killstreaks.uavKills = 2;
        v.killstreaks.mortarKills = 3;
        v.killstreaks.overdriveKills = 4;
        v.killstreaks.mortarWarning = 0.4f;
        v.killstreaks.mortarDuration = 0.6f;
        v.killstreaks.mortarSpread = 1.0f;
    });

    Game game(openWavesMap(), values, 19);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    const float baseDamage = game.weapon().damage;
    const float baseSpeed = game.weapon().moveSpeedFactor;

    // Kill 4 enemies in a row -> all 3 killstreaks are unlocked!
    int readySeen = 0;
    for (int k = 0; k < 4; ++k) {
        const Vec3 pos{static_cast<float>(k * 3), 0.0f, 8.0f};
        const int g = game.spawnEnemy(EnemyType::Soldier, pos, 0.0f);
        REQUIRE(g >= 0);
        game.teleportPlayer(pos + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
        runTicks(game, 0, 2);
        game.step({BTN_KNIFE, 0.0f, 0.0f});
        for (int t = 0; t < seconds(values->knife.duration) + 3; ++t) {
            game.step({});
            if (hasEvent(game, EventKind::KillstreakReady)) ++readySeen;
        }
    }
    CHECK(game.state().player.killstreak == 4);
    CHECK(readySeen == 3);
    CHECK((game.state().player.streakReadyMask & 0x7u) == 0x7u);

    // 1) Trigger UAV (Key 4 / BTN_STREAK_1)
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(hasEvent(game, EventKind::UavActive));
    CHECK(game.state().waves.uavRemaining == doctest::Approx(values->killstreaks.uavDuration).epsilon(0.05));
    CHECK(game.state().waves.uavOwner == 0);
    CHECK((game.state().player.streakReadyMask & 1u) == 0);
    runTicks(game, 0, seconds(2.0f));
    CHECK(game.state().waves.uavRemaining < values->killstreaks.uavDuration - 1.5f);

    // 2) Trigger Mortar Strike (Variant A: [5] pulls out designator, LMB confirms)
    const int target1 = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 18.0f}, PI);
    const int target2 = game.spawnEnemy(EnemyType::Soldier, {0.8f, 0.0f, 18.5f}, PI);
    REQUIRE(target1 >= 0);
    REQUIRE(target2 >= 0);
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    game.step({0, 0.0f, -0.09f});
    game.step({BTN_STREAK_2, 0.0f, -0.09f});
    CHECK(game.state().player.mortarAiming);
    CHECK(game.state().player.mortarTargetValid);
    CHECK((game.state().player.streakReadyMask & 2u) != 0);
    game.step({BTN_FIRE, 0.0f, -0.09f});
    CHECK_FALSE(game.state().player.mortarAiming);
    CHECK(hasEvent(game, EventKind::MortarIncoming));
    CHECK(game.state().mortarTargets.size() == static_cast<std::size_t>(values->killstreaks.mortarSalvos));
    CHECK((game.state().player.streakReadyMask & 2u) == 0);

    bool mortarExplosion = false;
    bool mortarImpact = false;
    bool killstreakSource = false;
    for (int t = 0; t < seconds(2.5f); ++t) {
        game.step({});
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::Explosion && e.value == EXPLOSION_MORTAR) mortarExplosion = true;
            if (e.kind == EventKind::MortarImpact) mortarImpact = true;
        }
        for (const ProgressEvent& fe : game.progressEvents()) {
            if (fe.kind == ProgressEvent::Kind::Kill && fe.source == KillSource::Killstreak) {
                killstreakSource = true;
            }
        }
    }
    CHECK(mortarExplosion);
    CHECK(mortarImpact);
    CHECK(killstreakSource);
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(target1)].alive);
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(target2)].alive);
    CHECK(game.state().mortarTargets.empty());

    // 3) Trigger Combat Overdrive (key 6 / BTN_STREAK_3)
    game.step({BTN_STREAK_3, 0.0f, 0.0f});
    CHECK(hasEvent(game, EventKind::OverdriveActive));
    CHECK((game.state().player.buffMask & 4u) != 0);
    CHECK(game.weapon().damage == doctest::Approx(baseDamage * values->killstreaks.overdriveDamageFactor));
    CHECK(game.weapon().moveSpeedFactor == doctest::Approx(baseSpeed * values->killstreaks.overdriveSpeedFactor));

    // 4) Death resets killstreak to 0
    game.setInvulnerable(false);
    game.damagePlayer(999.0f, {0.0f, 0.0f, 10.0f});
    game.step({});
    CHECK(game.state().player.dead);
    CHECK(game.state().player.killstreak == 0);
}

TEST_CASE("Events: Rental weapon full lifecycle (original build, 2nd rental weapon, wave end, and empty ammo)") {
    // 1) Save original + build, 2nd rental weapon does not overwrite original, wave end restores original + build.
    {
        const auto values = valuesWith([](Values& v) {
            v.waves.startEnemies = 1;
            v.waves.enemiesPerWave = 0;
            v.waves.spawnInterval = 0.0f;
            v.waves.intermission = 2.0f;
        });
        Loadout lo;
        lo.primary = WeaponClass::AssaultRifle;
        lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Optic) = "holo";
        lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Cosmetic) = "camo_gold";
        lo.buildOf(WeaponClass::Smg).in(Slot::Optic) = "red_dot";
        lo.buildOf(WeaponClass::Lmg).in(Slot::Optic) = "scope_4x";

        Game game(buildIndustrialMap(), values, 71, lo);
        game.setInvulnerable(true);
        game.setEnemiesStandStill(true);
        game.startWave(2);
        for (int t = 0; t < seconds(3.0f) && game.livingSoldiers() == 0; ++t) game.step({});
        REQUIRE(game.livingSoldiers() == 1);

        // Pick up 1st rental weapon (SMG) via [E].
        LootDrop rental1;
        rental1.kind = LOOT_RENTAL_WEAPON;
        rental1.rarity = LootRarity::Legendary;
        rental1.weapon = static_cast<int>(WeaponClass::Smg);
        rental1.seed = 11111u;
        rental1.pos = game.state().player.pos + Vec3{0.7f, 0.0f, 0.0f};
        game.mutableState().loot.push_back(rental1);
        game.step({BTN_PLATE, 0.0f, 0.0f});
        REQUIRE(game.state().player.hasRentalWeapon);
        CHECK(game.state().player.rentalWeaponSlot == 0);
        CHECK(game.state().player.rentalWeaponSeed == 11111u);
        CHECK(game.weapon().weaponClass == WeaponClass::Smg);
        game.step({});

        // Pick up 2nd rental weapon (LMG) -> restores SMG build and keeps original Assault Rifle saved!
        LootDrop rental2;
        rental2.kind = LOOT_RENTAL_WEAPON;
        rental2.rarity = LootRarity::Legendary;
        rental2.weapon = static_cast<int>(WeaponClass::Lmg);
        rental2.seed = 22222u;
        rental2.pos = game.state().player.pos + Vec3{0.7f, 0.0f, 0.0f};
        game.mutableState().loot.push_back(rental2);
        game.step({BTN_PLATE, 0.0f, 0.0f});
        REQUIRE(game.state().player.hasRentalWeapon);
        CHECK(game.state().player.rentalWeaponSlot == 0);
        CHECK(game.state().player.rentalWeaponSeed == 22222u);
        CHECK(game.weapon().weaponClass == WeaponClass::Lmg);
        CHECK(game.loadout().buildOf(WeaponClass::Smg).in(Slot::Optic) == "red_dot");
        game.step({});

        // End wave (kill enemies) -> automatic return restores original Assault Rifle + all builds!
        for (std::size_t i = 0; i < game.state().soldiers.size(); ++i) {
            if (game.state().soldiers[i].alive) killEnemyByKnife(game, *values, i);
        }
        for (int t = 0; t < 20 && game.state().waves.phase != WavePhase::Break; ++t) game.step({});
        REQUIRE(game.state().waves.phase == WavePhase::Break);
        CHECK_FALSE(game.state().player.hasRentalWeapon);
        CHECK(game.state().player.rentalWeaponSlot == 255);
        CHECK(game.state().player.rentalWeaponSeed == 0u);
        CHECK(game.weapon().weaponClass == WeaponClass::AssaultRifle);
        CHECK(game.build().in(Slot::Optic) == "holo");
        CHECK(game.build().in(Slot::Cosmetic) == "camo_gold");
        CHECK(game.loadout().buildOf(WeaponClass::Lmg).in(Slot::Optic) == "scope_4x");
    }

    // 2) Completely empty ammo (0/0) automatically returns the rental weapon and restores original + build.
    {
        const auto values = valuesWith([](Values& v) {
            v.pistol.magazine = 3;
            v.pistol.reserveMags = 0;
        });
        Loadout lo;
        lo.primary = WeaponClass::AssaultRifle;
        lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Optic) = "red_dot";
        lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Cosmetic) = "camo_magma";

        Game game(buildIndustrialMap(), values, 72, lo);
        game.setInvulnerable(true);
        game.stopWaves();

        LootDrop rental;
        rental.kind = LOOT_RENTAL_WEAPON;
        rental.rarity = LootRarity::Legendary;
        rental.weapon = static_cast<int>(WeaponClass::Deagle);
        rental.seed = 33333u;
        rental.pos = game.state().player.pos + Vec3{0.6f, 0.0f, 0.0f};
        game.mutableState().loot.push_back(rental);
        game.step({BTN_PLATE, 0.0f, 0.0f});
        REQUIRE(game.state().player.hasRentalWeapon);
        REQUIRE(game.weapon().weaponClass == WeaponClass::Deagle);

        // Set ammo and reserve directly to 0/0 (simulates empty rental weapon) -> returned after 0.40 s!
        game.mutableState().weapon.ammo = 0;
        game.mutableState().weapon.reserve = 0;
        game.mutableState().weaponSlots[0].ammo = 0;
        game.mutableState().weaponSlots[0].reserve = 0;

        runTicks(game, 0, seconds(0.6f));
        CHECK_FALSE(game.state().player.hasRentalWeapon);
        CHECK(game.weapon().weaponClass == WeaponClass::AssaultRifle);
        CHECK(game.build().in(Slot::Optic) == "red_dot");
        CHECK(game.build().in(Slot::Cosmetic) == "camo_magma");
    }
}

TEST_CASE("Events: Mortar designator (Variant A cancel, sky check, roof warning & fast salvo)") {
    const auto values = loadTestValues();
    Map m = buildIndustrialMap();
    // Roof slab in the north (+Z) between z = 12..24, x = -6..6 at height 6 m; south (-Z) remains open sky.
    m.blocks.push_back({{0.0f, 6.0f, 18.0f}, {12.0f, 0.4f, 12.0f}, 0x555555, 0.0f, 0.0f, BlockKind::Wall});

    Game game(m, values, 101);
    game.setInvulnerable(true);
    game.stopWaves();
    game.mutableState().player.streakReadyMask = (1u << 1); // Mortar slot ready

    // 1) [5] activates designator without consuming; right-click, [5] again, and weapon swap cancel without consuming.
    game.step({BTN_STREAK_2, 0.0f, -0.10f});
    CHECK(game.state().player.mortarAiming);
    CHECK((game.state().player.streakReadyMask & 2u) != 0);
    CHECK(game.state().weapon.shotNumber == 0);
    game.step({0, 0.0f, -0.10f});

    game.step({BTN_AIM, 0.0f, -0.10f});
    CHECK_FALSE(game.state().player.mortarAiming);
    CHECK((game.state().player.streakReadyMask & 2u) != 0);
    game.step({0, 0.0f, -0.10f});

    game.step({BTN_STREAK_2, 0.0f, -0.10f});
    REQUIRE(game.state().player.mortarAiming);
    game.step({0, 0.0f, -0.10f});
    game.step({BTN_STREAK_2, 0.0f, -0.10f});
    CHECK_FALSE(game.state().player.mortarAiming);
    CHECK((game.state().player.streakReadyMask & 2u) != 0);
    game.step({0, 0.0f, -0.10f});

    game.step({BTN_STREAK_2, 0.0f, -0.10f});
    REQUIRE(game.state().player.mortarAiming);
    game.step({0, 0.0f, -0.10f});
    game.step({BTN_WEAPON_2, 0.0f, -0.10f});
    CHECK_FALSE(game.state().player.mortarAiming);
    CHECK((game.state().player.streakReadyMask & 2u) != 0);
    runTicks(game, 0, seconds(0.4f));

    // 2) Looking at the sky: invalid target -> left-click triggers nothing and does not fire weapon.
    game.step({BTN_STREAK_2, 0.0f, 0.80f});
    REQUIRE(game.state().player.mortarAiming);
    CHECK_FALSE(game.state().player.mortarTargetValid);
    game.step({0, 0.0f, 0.80f});
    game.step({BTN_FIRE, 0.0f, 0.80f});
    CHECK(game.state().player.mortarAiming);
    CHECK((game.state().player.streakReadyMask & 2u) != 0);
    CHECK(game.state().weapon.shotNumber == 0);
    game.step({0, 0.0f, 0.80f});

    // 3) Roof warning under the roof (+Z, ground at z ~ 16 m) vs. open sky (-Z).
    game.step({0, 0.0f, -0.10f});
    CHECK(game.state().player.mortarTargetValid);
    CHECK(game.state().player.mortarRoofBlocked);

    game.step({0, PI, -0.10f});
    CHECK(game.state().player.mortarTargetValid);
    CHECK_FALSE(game.state().player.mortarRoofBlocked);
    const Vec3 targetPos = game.state().player.mortarTargetPos;

    // 4) Left-click requests salvo (without weapon shot), tighter spread & faster impact times.
    game.step({BTN_FIRE, PI, -0.10f});
    CHECK_FALSE(game.state().player.mortarAiming);
    CHECK((game.state().player.streakReadyMask & 2u) == 0);
    CHECK(game.state().weapon.shotNumber == 0);
    REQUIRE(game.state().mortarTargets.size() == static_cast<std::size_t>(values->killstreaks.mortarSalvos));

    const float minRemaining = values->killstreaks.mortarWarning;
    const float maxRemaining = values->killstreaks.mortarWarning + values->killstreaks.mortarDuration;
    for (std::size_t i = 0; i < game.state().mortarTargets.size(); ++i) {
        const MortarTarget& mt = game.state().mortarTargets[i];
        CHECK(mt.remaining >= minRemaining - 0.05f);
        CHECK(mt.remaining <= maxRemaining + 0.05f);
        const float dist = std::hypot(mt.pos.x - targetPos.x, mt.pos.z - targetPos.z);
        if (i == 0) CHECK(dist <= 0.05f);
        else CHECK(dist <= values->killstreaks.mortarSpread + 0.05f);
    }
}
