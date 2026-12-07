#include <doctest/doctest.h>

#include "core/net.h"
#include "helpers.h"

#include <cstdint>
#include <string>

using namespace milly;
using namespace test_helpers;

TEST_CASE("Overdrive config: overdrive.toml loads, validates errors, and stays excluded from PvE checksum") {
    std::string err;
    const auto values = loadValues(configDir(), &err);
    REQUIRE_MESSAGE(values.has_value(), "loadValues failed: " << err);
    CHECK(values->overdrive.loaded);
    CHECK(values->overdrive.fromWave == 7);
    CHECK(values->overdrive.voteEveryWaves == 5);
    CHECK(values->overdrive.doubleMutatorFromWave == 13);
    CHECK(values->overdrive.crateEveryMin <= values->overdrive.crateEveryMax);

    const std::string p = readConfigFile("player.toml");
    const std::string w = readConfigFile("weapons.toml");
    const std::string e = readConfigFile("enemies.toml");
    const std::string a = readConfigFile("attachments.toml");
    const std::string wa = readConfigFile("waves.toml");
    const std::string pk = readConfigFile("perks.toml");
    const std::string pr = readConfigFile("progress.toml");
    const std::string pv = readConfigFile("pvp.toml");
    const std::string od = readConfigFile("overdrive.toml");

    const auto withoutOd = loadValuesFromText(p, w, e, a, &err, &wa, &pk, &pr, &pv, nullptr);
    REQUIRE(withoutOd.has_value());
    CHECK_FALSE(withoutOd->overdrive.loaded);
    CHECK(withoutOd->checksum == values->checksum);

    // Unknown key rejected
    const std::string badUnknown = od + "\n[general]\nbogus_key = 1\n";
    CHECK_FALSE(loadValuesFromText(p, w, e, a, &err, &wa, &pk, &pr, &pv, &badUnknown).has_value());

    // crate_every_min > crate_every_max rejected
    const std::string badRange = "[general]\nfrom_wave = 10\nvote_every_waves = 5\nvote_duration = 20.0\n"
                                 "evac_duration = 45.0\nevac_zone_radius = 8.5\ndouble_mutator_from_wave = 21\n"
                                 "evac_xp_base = 1500\nevac_xp_step = 1500\nupgrade_every_waves = 3\n"
                                 "upgrade_pick_duration = 15.0\ncrate_every_min = 4\ncrate_every_max = 2\n"
                                 "crate_roulette_duration = 2.0\nduel_duration = 30.0\n";
    CHECK_FALSE(loadValuesFromText(p, w, e, a, &err, &wa, &pk, &pr, &pv, &badRange).has_value());
}

TEST_CASE("Overdrive input: 2-bit choice channel avoids OR corruption and roundtrips through Recordings") {
    CHECK(inputChoice(0u) == 0);
    CHECK(inputChoice(BTN_CHOICE_1) == 1);
    CHECK(inputChoice(BTN_CHOICE_2) == 2);
    CHECK(inputChoice(BTN_CHOICE_3) == 3);
    CHECK(encodeInputChoice(2) == BTN_CHOICE_2);

    // Merging Choice 1 and Choice 2 must never produce Choice 3 via bitwise OR.
    const std::uint32_t merged = mergeInputChoice(BTN_FORWARD | BTN_CHOICE_1, BTN_FIRE | BTN_CHOICE_2);
    CHECK((merged & BTN_FORWARD) != 0u);
    CHECK((merged & BTN_FIRE) != 0u);
    CHECK(inputChoice(merged) == 2);

    // Zero incoming choice preserves existing choice.
    const std::uint32_t preserved = mergeInputChoice(BTN_CHOICE_1, BTN_JUMP);
    CHECK((preserved & BTN_JUMP) != 0u);
    CHECK(inputChoice(preserved) == 1);

    Recording rec;
    rec.scene = "waves";
    rec.seed = 42;
    rec.ticks.push_back({BTN_FORWARD | BTN_CHOICE_1, 0.5f, -0.1f});
    rec.ticks.push_back({BTN_CHOICE_2, 0.5f, -0.1f});
    rec.ticks.push_back({BTN_RELOAD | BTN_CHOICE_3, 0.5f, -0.1f});
    const auto parsed = recordingFromText(toText(rec));
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->ticks.size() == 3);
    CHECK(inputChoice(parsed->ticks[0].buttons) == 1);
    CHECK(inputChoice(parsed->ticks[1].buttons) == 2);
    CHECK(inputChoice(parsed->ticks[2].buttons) == 3);
    CHECK((parsed->ticks[2].buttons & BTN_RELOAD) != 0u);
}

TEST_CASE("Overdrive core rules: Solo filters, mutator conflict matrix, and boss exclusions") {
    CHECK(isCoopOnlyUpgrade(RunUpgrade::FocusFire));
    CHECK(isCoopOnlyUpgrade(RunUpgrade::MedicNova));
    CHECK(isCoopOnlyUpgrade(RunUpgrade::SacrificeBuff));
    CHECK_FALSE(isCoopOnlyUpgrade(RunUpgrade::Multishot));
    CHECK_FALSE(isCoopOnlyUpgrade(RunUpgrade::VampireArmor));

    CHECK(isCoopOnlyMystery(MysteryOutcome::AggroMagnet));
    CHECK(isCoopOnlyMystery(MysteryOutcome::SelfishDeal));
    CHECK_FALSE(isCoopOnlyMystery(MysteryOutcome::ClownTrap));

    CHECK(isCoopOnlyDuelReward(DuelReward::KillTax));
    CHECK_FALSE(isCoopOnlyDuelReward(DuelReward::TacticalNuke));

    CHECK_FALSE(mutatorsCompatible(ChaosMutator::OneShotFiesta, ChaosMutator::Bloodlust));
    CHECK_FALSE(mutatorsCompatible(ChaosMutator::Bloodlust, ChaosMutator::OneShotFiesta));
    CHECK_FALSE(mutatorsCompatible(ChaosMutator::ToxicFog, ChaosMutator::ToxicFog));
    CHECK(mutatorsCompatible(ChaosMutator::ToxicFog, ChaosMutator::ChainReaction));

    CHECK_FALSE(mutatorAllowedOnBossWave(ChaosMutator::OneShotFiesta));
    CHECK_FALSE(mutatorAllowedOnBossWave(ChaosMutator::ToxicFog));
    CHECK(mutatorAllowedOnBossWave(ChaosMutator::ArtilleryPanic));
    CHECK(mutatorAllowedOnBossWave(ChaosMutator::WeaponRoulette));
}

TEST_CASE("Overdrive sandbox & state: mutator conflicts, tier cap, and clean reset") {
    auto values = loadTestValues();
    Game game(buildIndustrialMap(), values, 777, Loadout{});

    game.sandboxSetOverdriveActive(true);
    CHECK(game.state().overdrive.active);

    game.sandboxSetMutator(0, ChaosMutator::OneShotFiesta);
    game.sandboxSetMutator(1, ChaosMutator::Bloodlust);
    // Setting Bloodlust in slot 1 must automatically clear incompatible OneShotFiesta in slot 0.
    CHECK(game.state().overdrive.mutators[0] == ChaosMutator::None);
    CHECK(game.state().overdrive.mutators[1] == ChaosMutator::Bloodlust);

    game.sandboxSetMidWaveEvent(MidWaveEvent::TurboFever);
    CHECK(game.state().overdrive.midWaveEvent == MidWaveEvent::TurboFever);
    CHECK(game.state().overdrive.midWaveRemaining == doctest::Approx(values->overdrive.turboDuration));

    for (int i = 0; i < 5; ++i) game.sandboxGrantUpgrade(RunUpgrade::Multishot);
    CHECK(game.state().player.overdrive.upgradeTiers[static_cast<std::size_t>(RunUpgrade::Multishot)] ==
          RUN_UPGRADE_MAX_TIER);

    game.sandboxClearOverdrive();
    CHECK(game.state().overdrive.empty());
    CHECK_FALSE(hasOverdrivePlayer(game.state().player.overdrive));
}

TEST_CASE("Overdrive networking: Protocol v18 OverdriveWorld and SoldierState::mini roundtrip") {
    CHECK(NET_PROTOCOL_VERSION == 23);

    // 1. Minimal OverdriveWorld packet roundtrip
    PacketOverdriveWorld minPkt;
    minPkt.serverTick = 1234;
    minPkt.world.active = true;
    const auto minRaw = packOverdriveWorld(minPkt);
    PacketOverdriveWorld minOut;
    REQUIRE(unpackOverdriveWorld(minRaw.data(), minRaw.size(), minOut));
    CHECK(minOut.serverTick == 1234);
    CHECK(minOut.world.active);
    CHECK_FALSE(minOut.world.crateActive);
    CHECK_FALSE(hasOverdrivePlayer(minOut.player));

    // 2. Snapshot bit 7 (hasOverdrive) + SoldierState::mini bit 5 (for non-Shieldbearer)
    PacketSnapshot snap;
    snap.serverTick = 999;
    snap.hasOverdrive = true;
    PacketSnapshot::EnemyEntry miniJugg;
    miniJugg.index = 3;
    miniJugg.state.type = EnemyType::Juggernaut;
    miniJugg.state.mini = true;
    miniJugg.state.health = 220.0f;
    miniJugg.state.maxHealth = 220.0f;
    snap.enemies.push_back(miniJugg);

    PacketSnapshot::EnemyEntry shield;
    shield.index = 4;
    shield.state.type = EnemyType::Shieldbearer;
    shield.state.shieldWindow = true;
    shield.state.mini = true; // Shieldbearer shares bit 5 for shieldWindow, so mini stays false
    shield.state.health = 100.0f;
    snap.enemies.push_back(shield);

    const auto snapRaw = packSnapshot(snap);
    PacketSnapshot snapOut;
    REQUIRE(unpackSnapshot(snapRaw.data(), snapRaw.size(), snapOut));
    CHECK(snapOut.hasOverdrive);
    REQUIRE(snapOut.enemies.size() == 2);
    CHECK(snapOut.enemies[0].state.mini);
    CHECK_FALSE(snapOut.enemies[0].state.shieldWindow);
    CHECK(snapOut.enemies[1].state.shieldWindow);
    CHECK_FALSE(snapOut.enemies[1].state.mini);
}

TEST_CASE("Combat death damage summary tracks top damaging troop, mini flag, and leaves checksum unchanged") {
    CHECK(Game::damageSourceLabel(DownedCause::EnemyBomber, EnemyType::Bomber, false) == "Bomber");
    CHECK(Game::damageSourceLabel(DownedCause::EnemyBomber, EnemyType::Bomber, true) == "Mini-Bomber");
    CHECK(Game::damageSourceLabel(DownedCause::EnemyGunfire, EnemyType::Juggernaut, true) == "Mini-Juggernaut");
    CHECK(Game::damageSourceLabel(DownedCause::ToxicFog, EnemyType::Soldier, false) == "Toxic Fog");
    CHECK(Game::damageSourceLabel(DownedCause::ArtilleryPanic, EnemyType::Soldier, false) == "Artillery Panic");

    const auto values = loadTestValues();
    REQUIRE(values);
    const Map map = buildIndustrialMap();

    auto runScenario = [&](Game& g) {
        g.sandboxSetOverdriveActive(true);
        g.startWave(8);
        g.setWavesPaused(true);
        g.removeAllEnemies();
        g.setArmor(0.0f);
        REQUIRE(g.spawnEnemyInSandbox(EnemyType::Bomber) >= 0);
        REQUIRE(g.spawnEnemyInSandbox(EnemyType::Soldier) >= 0);

        for (int t = 0; t < 480 && !g.state().player.dead; ++t) {
            g.step(Input{});
        }
        // If enemies didn't finish the player yet (e.g. One-Shot Fiesta 3-hit cap + 0.70s grace), apply lethal follow-up hits.
        for (int hit = 0; hit < 4 && !g.state().player.dead; ++hit) {
            g.damagePlayer(500.0f, g.state().player.pos + Vec3{0.0f, 0.0f, 2.0f});
            for (int k = 0; k < 50 && !g.state().player.dead; ++k) {
                g.step(Input{});
            }
        }
    };

    Game a(map, values, 4242);
    Game b(map, values, 4242);
    runScenario(a);
    runScenario(b);

    CHECK(a.checksum() == b.checksum());
    REQUIRE(a.state().player.dead);

    const DeathDamageSummary* dr = a.lastDeathSummary();
    REQUIRE(dr != nullptr);
    CHECK(dr->seq >= 1u);
    CHECK(dr->wave == 8);
    CHECK(dr->overdriveActive);
    CHECK(dr->mutators == a.state().overdrive.mutators);
    CHECK_FALSE(dr->lastHits.empty());
    CHECK(dr->lastHits.back().lethal);
    REQUIRE_FALSE(dr->waveBySource.empty());
    REQUIRE_FALSE(dr->recentBySource.empty());
    for (std::size_t i = 1; i < dr->waveBySource.size(); ++i) {
        CHECK(dr->waveBySource[i - 1].totalDamage >= dr->waveBySource[i].totalDamage);
    }
    for (std::size_t i = 1; i < dr->recentBySource.size(); ++i) {
        CHECK(dr->recentBySource[i - 1].totalDamage >= dr->recentBySource[i].totalDamage);
    }
}
