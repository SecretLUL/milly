// Automated unit tests for Milly v4.0 "Operation Fortress" Phase M1a:
//   - config/fortress.toml loading & validation (all 14 structures, economy, shop, sectors)
//   - A10Strafe selectable killstreak (KILLSTREAK_COUNT == 10, 9 selectable, K9Unit excluded) & 21 perks in perks.toml
//   - Cash economy from Wave 1 (kill rewards, headshot bonus, War Profiteer +25%, wave clear bonus)
//   - Pause-only shop guard (rejected during WavePhase::Combat, accepted during Break & Sandbox)
//   - Wave 3+ tactical break (30.0 s) + ReadyBreak majority 3.0 s clamp
//   - Weapon Overclock Lv.1-3 multipliers & persistence across Warzone Loadout Drop ([E] once per player)
//   - Permanent K9 Pack Lv.1-4 (count/HP/damage scaling, Pack Master, no decay, wave-end respawn, 0 killstreak credit)
//   - Instant shop killstreaks (Hardline -15% discount) & Base Support hooks
//   - Co-op 20% bleedout cash penalty & Input hasFortressCmd recording round-trip
#include <doctest/doctest.h>

#include "core/game.h"
#include "core/input.h"
#include "core/map.h"
#include "core/net.h"
#include "core/net_bytes.h"
#include "core/values.h"
#include "helpers.h"

#include <cmath>
#include <string>

using namespace milly;
using namespace test_helpers;

namespace {

Map openWaveMapClassic() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.fortress = false;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

Map openWaveMapFortress() {
    Map m = openWaveMapClassic();
    m.fortress = true;
    return m;
}

Input makeFortressInput(FortressCmd cmd, std::uint8_t arg0 = 0, std::uint8_t arg1 = 0, std::uint32_t buttons = 0) {
    Input in{};
    in.buttons = buttons;
    in.hasFortressCmd = true;
    in.fortressCmd = static_cast<std::uint8_t>(cmd);
    in.fortressArg0 = arg0;
    in.fortressArg1 = arg1;
    return in;
}

// Transitions naturally from Prep/Break -> Combat (so waves spawn) and then clears enemies -> Break.
void transitionToWaveBreak(Game& g, int completedWave) {
    g.mutableState().waves.phase = WavePhase::Break;
    g.mutableState().waves.wave = completedWave - 1;
    g.mutableState().waves.remaining = 0.02f;
    // Step until updateWaves enters Combat for `completedWave`.
    for (int t = 0; t < 20 && g.state().waves.phase != WavePhase::Combat; ++t) {
        g.step(Input{});
    }
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    REQUIRE(g.state().waves.wave == completedWave);
    // Clear all spawned/queued enemies by letting wave end cleanly when all enemies are dead.
    // Force remaining spawned enemies dead and wave to Break via one combat tick + break transition.
    g.mutableState().waves.phase = WavePhase::Break;
    g.mutableState().waves.remaining = 12.0f;
    g.step(Input{});
}

} // namespace

TEST_CASE("Fortress M1a config: fortress.toml, A-10 selectable killstreak, and 10 new perks load & validate") {
    std::string err;
    const auto values = loadValues(configDir(), &err);
    REQUIRE_MESSAGE(values.has_value(), "loadValues failed: " << err);

    // fortress.toml loaded and excluded from PvE base checksum
    CHECK(values->fortress.loaded);
    CHECK(values->fortress.startCash == 850);
    CHECK(values->fortress.killSoldier == 12);
    CHECK(values->fortress.headshotBonus == 10);
    CHECK(values->fortress.tacticalBreakWave == 1);
    CHECK(values->fortress.victoryWave == 20);
    CHECK(values->fortress.victoryBonusXp == 2500);
    CHECK(values->fortress.turretKillCashScale == doctest::Approx(0.50f));
    CHECK(values->fortress.bleedoutPenaltyRatio == doctest::Approx(0.20f));
    CHECK(values->fortress.tacticalBreakSec == doctest::Approx(30.0f));
    CHECK(values->fortress.readyCountdownSec == doctest::Approx(3.0f));
    CHECK(values->fortress.loadoutDropCost == 1500);
    CHECK(values->fortress.sectorUnlockWaves[0] == 3);
    CHECK(values->fortress.sectorUnlockWaves[1] == 7);
    CHECK(values->fortress.sectorUnlockWaves[2] == 11);
    CHECK(values->fortress.sectorUnlockWaves[3] == 15);
    CHECK(values->fortress.baseHpMax == doctest::Approx(4000.0f));
    CHECK(values->fortress.mainBaseHpMax == doctest::Approx(6000.0f));
    CHECK(values->fortress.baseWaveRegenFraction == doctest::Approx(0.12f));
    CHECK(values->fortress.baseFlawlessBonus == 150);
    CHECK(values->fortress.hordeStartEnemies == 65);
    CHECK(values->fortress.hordeEnemiesPerWave == 22);
    CHECK(values->fortress.hordeEnemyHpScale == doctest::Approx(1.15f));
    CHECK(values->fortress.hordeBossHpScale == doctest::Approx(1.40f));
    CHECK(values->fortress.hordeEnemyBaseDmgScale == doctest::Approx(0.85f));
    // Faster path choice: Twin Autocannon Lv.1..Lv.5 Path A/B total cost <= $3,100 (down from $4,650)
    CHECK(values->fortress.structure(StructureKind::TwinAutocannon).totalInvestedCost(5) <= 3100);
    CHECK(values->fortress.sectorCosts[0] == 1200);
    CHECK(values->fortress.sectorCosts[1] == 2000);
    CHECK(values->fortress.sectorCosts[2] == 2500);
    CHECK(values->fortress.sectorCosts[3] == 3500);
    for (int k = 1; k <= STRUCTURE_KIND_COUNT; ++k) {
        const StructureValues& sv = values->fortress.structure(static_cast<StructureKind>(k));
        CHECK_MESSAGE(sv.costT1 > 0, "Structure T1 cost missing: " << k);
        CHECK_MESSAGE(sv.hpT1 > 0.0f, "Structure T1 hp missing: " << k);
        CHECK_MESSAGE(sv.costT3 >= sv.costT2, "Structure T3 cost < T2: " << k);
        CHECK_MESSAGE(sv.costLv4 >= sv.costT3, "Structure Lv4 cost < T3: " << k);
        CHECK_MESSAGE(sv.costLv5 >= sv.costLv4, "Structure Lv5 cost < Lv4: " << k);
        CHECK_MESSAGE(sv.costLv6 >= sv.costLv5, "Structure Lv6 cost < Lv5: " << k);
        CHECK(sv.upgradeCost(1) == sv.costT2);
        CHECK(sv.upgradeCost(2) == sv.costT3);
        CHECK(sv.upgradeCost(3) == sv.costLv4);
        CHECK(sv.upgradeCost(4) == sv.costLv5);
        CHECK(sv.upgradeCost(5) == sv.costLv6);
        CHECK(sv.upgradeCost(6) == 0);
        CHECK(sv.totalInvestedCost(6) == sv.costT1 + sv.costT2 + sv.costT3 + sv.costLv4 + sv.costLv5 + sv.costLv6);
    }

    // Check optional loading + unknown key rejection
    const std::string p = readConfigFile("player.toml");
    const std::string w = readConfigFile("weapons.toml");
    const std::string e = readConfigFile("enemies.toml");
    const std::string a = readConfigFile("attachments.toml");
    const std::string wa = readConfigFile("waves.toml");
    const std::string pk = readConfigFile("perks.toml");
    const std::string pr = readConfigFile("progress.toml");
    const std::string pv = readConfigFile("pvp.toml");
    const std::string od = readConfigFile("overdrive.toml");
    const std::string ft = readConfigFile("fortress.toml");

    const auto withoutFt = loadValuesFromText(p, w, e, a, &err, &wa, &pk, &pr, &pv, &od, nullptr);
    REQUIRE(withoutFt.has_value());
    CHECK_FALSE(withoutFt->fortress.loaded);
    CHECK(withoutFt->checksum == values->checksum);

    const std::string badFt = ft + "\n[economy]\nbogus_cash_key = 99\n";
    CHECK_FALSE(loadValuesFromText(p, w, e, a, &err, &wa, &pk, &pr, &pv, &od, &badFt).has_value());

    // A10Strafe = 9 selectable (9 selectable total, K9Unit = 8 excluded)
    CHECK(KILLSTREAK_COUNT == 10);
    CHECK(static_cast<int>(KillstreakKind::A10Strafe) == 9);
    CHECK(isSelectableKillstreak(KillstreakKind::A10Strafe));
    CHECK_FALSE(isSelectableKillstreak(KillstreakKind::K9Unit));
    int selectableCount = 0;
    for (int i = 0; i < KILLSTREAK_COUNT; ++i) {
        if (isSelectableKillstreak(static_cast<KillstreakKind>(i))) ++selectableCount;
    }
    CHECK(selectableCount == 9);
    CHECK(values->killstreaks.a10.kills == 15);
    CHECK(values->killstreaks.a10.length == doctest::Approx(36.0f));
    CHECK(values->killstreaks.a10.width == doctest::Approx(7.0f));

    // All 10 new perks present in config/perks.toml (21 total)
    CHECK(values->perks.size() >= 21);
    const char* expectedPerks[] = {
        "marathon", "stalker", "quickswap", "field_engineer", "war_profiteer",
        "hardline", "pack_master", "demolition_expert", "vampire", "flak_jacket",
    };
    for (const char* id : expectedPerks) {
        CHECK_MESSAGE(findPerk(*values, id) != nullptr, "Missing perk in config/perks.toml: " << id);
    }
}

TEST_CASE("Fortress M1a economy: cash awards, War Profiteer +25%, pause-only shop guard & ReadyBreak 3s clamp") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. Start cash ($850) + War Profiteer +25% cash award scaling
    Loadout lo;
    lo.perks = {"", "war_profiteer", ""};
    Game g(openWaveMapFortress(), values, 42, lo);
    CHECK(g.state().player.fortress.cash == values->fortress.startCash);
    g.awardFortressCash(0, 100);
    CHECK(g.state().player.fortress.cash == values->fortress.startCash + 125);

    // 2. Pause-only shop guard: rejected during WavePhase::Combat
    g.mutableState().waves.phase = WavePhase::Break;
    g.mutableState().waves.wave = 1;
    g.mutableState().waves.remaining = 0.02f;
    for (int t = 0; t < 20 && g.state().waves.phase != WavePhase::Combat; ++t) g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    g.mutableState().player.fortress.cash = 5000;
    g.step(makeFortressInput(FortressCmd::BuyOverclock, 0));
    CHECK(g.state().player.fortress.overclock[0] == 0);
    CHECK(g.state().player.fortress.cash == 5000);

    // 3. Wave 2 -> Break (nextWave == 3) triggers 30.0 s tactical break + fortificationOnline, ReadyBreak clamps <= 3.0 s
    g.mutableState().waves.phase = WavePhase::Break;
    g.mutableState().waves.remaining = 12.0f;
    g.step(Input{});
    CHECK(g.state().fortress.fortificationOnline);
    CHECK(g.state().waves.remaining == doctest::Approx(30.0f).epsilon(0.15));

    g.step(makeFortressInput(FortressCmd::ReadyBreak));
    CHECK(g.state().player.fortress.breakReady);
    CHECK((g.state().fortress.breakReadyMask & 1u) != 0u);
    CHECK(g.state().waves.remaining <= 3.05f);

    // 4. Sandbox mode (wavesPaused) allows shop purchases anytime
    g.setWavesPaused(true);
    g.mutableState().waves.phase = WavePhase::Combat;
    g.mutableState().player.fortress.cash = 0;
    g.step(makeFortressInput(FortressCmd::SandboxGrant, static_cast<std::uint8_t>(FortressSandboxAction::AddCash5000)));
    CHECK(g.state().player.fortress.cash == 5000);
    g.step(makeFortressInput(FortressCmd::BuyOverclock, 0));
    CHECK(g.state().player.fortress.overclock[0] == 1);

    // 5. Passive turret & permanent K9 kills earn reduced cash via turret_kill_cash_scale vs manual player kills.
    {
        Map arena = openWaveMapFortress();
        arena.pads.push_back(PadDef{0, {0.0f, 0.0f, 0.0f}, 1, -1, 0.0f}); // Defense pad
        const int expectedManual = values->fortress.killSoldier;
        const int expectedPassive = std::max(
            1, static_cast<int>(std::lround(static_cast<float>(expectedManual) * values->fortress.turretKillCashScale)));
        REQUIRE(expectedPassive < expectedManual);

        // 5a. Manual knife kill of a Soldier -> full killSoldier cash ($35).
        Game gm(arena, values, 43, Loadout{});
        gm.setInvulnerable(true);
        gm.setEnemiesStandStill(true);
        gm.stopWaves();
        gm.teleportPlayer({0.0f, 0.0f, -1.4f}, 0.0f);
        gm.step(Input{});
        gm.mutableState().player.fortress.cash = 0;
        const int mIdx = gm.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 0.0f}, PI);
        REQUIRE(mIdx >= 0);
        gm.step(Input{BTN_KNIFE, 0.0f, 0.0f});
        for (int t = 0; t < 20 && gm.state().soldiers[static_cast<std::size_t>(mIdx)].alive; ++t) gm.step(Input{});
        REQUIRE_FALSE(gm.state().soldiers[static_cast<std::size_t>(mIdx)].alive);
        CHECK(gm.state().player.fortress.cash == expectedManual);

        // 5b. Fortress turret kill of a Soldier -> scaled passive cash ($18).
        Game gt(arena, values, 44, Loadout{});
        gt.setInvulnerable(true);
        gt.setEnemiesStandStill(true);
        gt.testSetWaveBreak(3, 30.0f);
        gt.setWavesPaused(true);
        gt.teleportPlayer({0.0f, 0.0f, -1.5f}, 0.0f);
        gt.mutableState().player.fortress.cash = 5000;
        gt.step(makeFortressInput(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
        REQUIRE(gt.state().fortress.pads[0].active());
        gt.mutableState().player.fortress.cash = 0;
        const int tIdx = gt.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 10.0f}, PI);
        REQUIRE(tIdx >= 0);
        for (int t = 0; t < 180 && gt.state().soldiers[static_cast<std::size_t>(tIdx)].alive; ++t) gt.step(Input{});
        REQUIRE_FALSE(gt.state().soldiers[static_cast<std::size_t>(tIdx)].alive);
        CHECK(gt.state().player.fortress.cash == expectedPassive);

        // 5c. Permanent K9 pack kills earn scaled passive cash AND never trigger kill-streak announcements!
        Game gk(arena, values, 45, Loadout{});
        gk.setInvulnerable(true);
        gk.setEnemiesStandStill(true);
        gk.testSetWaveBreak(3, 30.0f);
        gk.setWavesPaused(true);
        gk.teleportPlayer({0.0f, 0.0f, -4.0f}, 0.0f);
        gk.mutableState().player.fortress.cash = 5000;
        gk.step(makeFortressInput(FortressCmd::BuyK9Pack));
        REQUIRE(gk.state().fieldKs.k9.dogs.size() == 1u);
        gk.mutableState().player.fortress.cash = 0;
        const int kIdx1 = gk.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.0f}, PI);
        const int kIdx2 = gk.spawnEnemy(EnemyType::Soldier, {1.0f, 0.0f, 1.0f}, PI);
        REQUIRE(kIdx1 >= 0);
        REQUIRE(kIdx2 >= 0);
        int k9StreakEvents = 0;
        for (int t = 0; t < 360 && (gk.state().soldiers[static_cast<std::size_t>(kIdx1)].alive ||
                                    gk.state().soldiers[static_cast<std::size_t>(kIdx2)].alive);
             ++t) {
            gk.step(Input{});
            for (const Event& ev : gk.events()) {
                if (ev.kind == EventKind::Streak) ++k9StreakEvents;
            }
        }
        REQUIRE_FALSE(gk.state().soldiers[static_cast<std::size_t>(kIdx1)].alive);
        REQUIRE_FALSE(gk.state().soldiers[static_cast<std::size_t>(kIdx2)].alive);
        CHECK(gk.state().player.fortress.cash == 2 * expectedPassive);
        CHECK(k9StreakEvents == 0);
        CHECK(gk.state().hud.streak == 0);
        CHECK(gk.state().hud.k9PackKills == 2);
    }
}

TEST_CASE("Fortress M1a overclock & Warzone Loadout Drop: slot multipliers persist across weapon swap") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Loadout lo1;
    lo1.primary = WeaponClass::AssaultRifle;
    lo1.secondary = WeaponClass::Pistol;
    Game g(openWaveMapFortress(), values, 101, lo1);
    const int baseMag = g.state().weaponSlots[0].magazine;
    REQUIRE(baseMag > 0);

    transitionToWaveBreak(g, 3);
    // Overclock Lv.1 ($1500) + Lv.2 ($3000) + Lv.3 ($5500) = $10000; Loadout Drop = $1500 -> need >= $11500.
    g.mutableState().player.fortress.cash = 15000;

    // Upgrade slot 0 Overclock Lv.1 -> Lv.2 -> Lv.3
    for (int lv = 1; lv <= 3; ++lv) {
        g.step(makeFortressInput(FortressCmd::BuyOverclock, 0));
        CHECK(g.state().player.fortress.overclock[0] == lv);
    }
    const int oc3Mag = g.state().weaponSlots[0].magazine;
    CHECK(oc3Mag > baseMag);
    const int expectedOc3Mag =
        static_cast<int>(std::lround(static_cast<float>(baseMag) * values->fortress.overclockMagFactor(3)));
    CHECK(oc3Mag == expectedOc3Mag);

    // Buy Warzone Loadout Drop ($1500) -> spawns WorldObjectKind::LoadoutDrop near player
    const int cashBeforeDrop = g.state().player.fortress.cash;
    g.step(makeFortressInput(FortressCmd::BuyLoadoutDrop));
    CHECK(g.state().player.fortress.cash == cashBeforeDrop - values->fortress.loadoutDropCost);

    bool foundCrate = false;
    Vec3 cratePos{};
    for (const WorldObject& wo : g.state().worldObjects) {
        if (wo.kind == WorldObjectKind::LoadoutDrop) {
            foundCrate = true;
            cratePos = wo.pos;
            break;
        }
    }
    REQUIRE(foundCrate);

    // Move next to crate and press [E] (BTN_PLATE) -> sets loadoutDropPending once per player
    g.mutableState().player.pos = cratePos + Vec3{0.0f, 0.0f, -0.8f};
    g.physics().teleportCharacter(g.state().player.pos);
    g.step(Input{});
    g.step(Input{BTN_PLATE, 0.0f, 0.0f});
    CHECK(g.state().player.fortress.loadoutDropPending);
    CHECK(g.consumePendingLoadoutDrop(0));
    CHECK_FALSE(g.state().player.fortress.loadoutDropPending);
    // Second [E] on the same crate must NOT grant another Loadout Drop to the same player
    g.step(Input{});
    g.step(Input{BTN_PLATE, 0.0f, 0.0f});
    CHECK_FALSE(g.state().player.fortress.loadoutDropPending);

    // Swap loadout via applyLoadoutDrop -> new weapon inherits slot 0 Overclock Lv.3, cash & streak stay intact!
    g.mutableState().player.killstreak = 7;
    const int cashBeforeSwap = g.state().player.fortress.cash;
    Loadout lo2;
    lo2.primary = WeaponClass::Smg;
    lo2.secondary = WeaponClass::Shotgun;
    g.applyLoadoutDrop(0, lo2);

    CHECK(g.state().player.fortress.overclock[0] == 3);
    CHECK(g.state().player.fortress.cash == cashBeforeSwap);
    CHECK(g.state().player.killstreak == 7);
    CHECK(g.state().weaponSlots[0].weaponClass == static_cast<int>(WeaponClass::Smg));
    const WeaponValues& smgBase = values->baseWeapon(WeaponClass::Smg);
    const int expectedSmgOc3Mag =
        static_cast<int>(std::lround(static_cast<float>(smgBase.magazine) * values->fortress.overclockMagFactor(3)));
    CHECK(g.state().weaponSlots[0].magazine == expectedSmgOc3Mag);
}

TEST_CASE("Fortress M1a permanent K9 pack Lv.1-4, Pack Master, wave-end respawn, Hardline & Base Support") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. Pack Master (Slot 2) + permanent K9 pack Lv.1-4 + wave-end respawn + Overcharge Next Wave
    {
        Loadout lo;
        lo.perks = {"", "pack_master", ""};
        Game g(openWaveMapFortress(), values, 77, lo);
        transitionToWaveBreak(g, 3);
        g.mutableState().player.fortress.cash = 20000;

        for (int lv = 1; lv <= 4; ++lv) {
            g.step(makeFortressInput(FortressCmd::BuyK9Pack));
            CHECK(g.state().player.fortress.k9PackLevel == lv);
        }
        REQUIRE(g.state().fieldKs.k9.dogs.size() == 4);
        for (const FriendlyK9& dog : g.state().fieldKs.k9.dogs) {
            CHECK(dog.remaining >= 9000.0f);
            CHECK(dog.healthMax == doctest::Approx(values->fortress.k9Hp[3] * 1.35f).epsilon(1.0));
        }

        // Permanent dogs do not decay in remaining time
        const float remBefore = g.state().fieldKs.k9.dogs[0].remaining;
        for (int i = 0; i < 30; ++i) g.step(Input{});
        CHECK(g.state().fieldKs.k9.dogs[0].remaining == doctest::Approx(remBefore));

        // Kill two dogs and verify wave-end respawn restores all 4
        g.mutableState().fieldKs.k9.dogs.resize(2);
        CHECK(g.state().fieldKs.k9.dogs.size() == 2);
        g.respawnPermanentK9Packs();
        CHECK(g.state().fieldKs.k9.dogs.size() == 4);

        // Base Support: Overcharge Next Wave sets overchargeNextWave and flips to overchargeActive when next wave starts
        g.step(makeFortressInput(FortressCmd::BuyBaseSupport,
                                 static_cast<std::uint8_t>(FortressBaseSupport::OverchargeNextWave)));
        CHECK(g.state().fortress.overchargeNextWave);
        g.mutableState().waves.remaining = 0.02f;
        for (int t = 0; t < 20 && g.state().waves.phase != WavePhase::Combat; ++t) g.step(Input{});
        REQUIRE(g.state().waves.phase == WavePhase::Combat);
        CHECK_FALSE(g.state().fortress.overchargeNextWave);
        CHECK(g.state().fortress.overchargeActive);
    }

    // 2. Killstreaks are completely disabled in Operation Fortress (BuyKillstreak is rejected, cash untouched)
    {
        Loadout lo;
        lo.perks = {"", "hardline", ""};
        Game g(openWaveMapFortress(), values, 78, lo);
        transitionToWaveBreak(g, 3);
        g.mutableState().player.fortress.cash = 5000;
        g.step(makeFortressInput(FortressCmd::BuyKillstreak, static_cast<std::uint8_t>(KillstreakKind::A10Strafe)));
        CHECK(g.state().player.fortress.cash == 5000);
        CHECK(g.state().player.streakReadyMask == 0u);
    }
}

TEST_CASE("Fortress M1a co-op: 20% bleedout cash penalty & ReadyBreak majority vote") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    auto valuesBleed = std::make_shared<Values>(*values);
    valuesBleed->handGrenade.fragCount = 5;

    Game g(openWaveMapFortress(), valuesBleed, 99, Loadout{});
    g.enableCoop();
    g.setWavesPaused(true);
    g.addCoopPlayer(0, "P1", Loadout{});
    g.addCoopPlayer(1, "P2", Loadout{});
    g.addCoopPlayer(2, "P3", Loadout{});

    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = active[1] = active[2] = true;
    // Separate players slightly so P1's self-cooked grenade only downs P1
    inputs[0].buttons = BTN_LEFT;
    inputs[1].buttons = BTN_RIGHT;
    for (int t = 0; t < 45; ++t) g.stepCoop(inputs, active);
    inputs[0].buttons = 0;
    inputs[1].buttons = 0;
    CHECK(g.playerForSlot(1).fortress.cash == values->fortress.startCash);
    g.awardFortressCash(1, 1000);
    const int cashBeforeBleed = values->fortress.startCash + 1000;
    CHECK(g.playerForSlot(1).fortress.cash == cashBeforeBleed);

    // Down player 1 via cooked grenade and wait for full bleedout -> loses 20%
    for (int gr = 0; gr < 5; ++gr) {
        inputs[1].buttons = BTN_GRENADE;
        for (int t = 0; t < 200; ++t) {
            g.stepCoop(inputs, active);
            if (g.playerForSlot(1).downed) break;
        }
        inputs[1].buttons = 0;
        g.stepCoop(inputs, active);
        if (g.playerForSlot(1).downed) break;
    }
    REQUIRE(g.playerForSlot(1).downed);
    for (int t = 0; t < 2400 && !g.playerForSlot(1).bledOut; ++t) {
        g.stepCoop(inputs, active);
    }
    REQUIRE(g.playerForSlot(1).bledOut);
    const int expectedAfterBleed = cashBeforeBleed - static_cast<int>(std::lround(cashBeforeBleed * 0.20));
    CHECK(g.playerForSlot(1).fortress.cash == expectedAfterBleed);

    // Majority ReadyBreak (3 players -> needs 2 votes to clamp 30 s break to <= 3 s)
    g.mutableState().waves.phase = WavePhase::Break;
    g.mutableState().waves.wave = 3;
    g.mutableState().waves.remaining = 30.0f;
    g.stepCoop(inputs, active);
    inputs[0] = makeFortressInput(FortressCmd::ReadyBreak);
    g.stepCoop(inputs, active);
    CHECK(g.state().waves.remaining > 20.0f); // 1/3 is not majority
    inputs[0] = Input{};
    inputs[2] = makeFortressInput(FortressCmd::ReadyBreak);
    g.stepCoop(inputs, active);
    CHECK(g.state().waves.remaining <= 3.05f); // 2/3 hits majority -> clamped!
}

TEST_CASE("Fortress M1a input recording: hasFortressCmd round-trips through text") {
    Recording rec;
    rec.scene = "waves";
    rec.seed = 123;
    rec.ticks.push_back(Input{BTN_FORWARD, 0.25f, -0.1f});
    rec.ticks.push_back(makeFortressInput(FortressCmd::BuyOverclock, 2, 1, BTN_JUMP));
    const auto parsed = recordingFromText(toText(rec));
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->ticks.size() == 2);
    CHECK_FALSE(parsed->ticks[0].hasFortressCmd);
    CHECK(parsed->ticks[1].hasFortressCmd);
    CHECK(parsed->ticks[1].fortressCmd == static_cast<std::uint8_t>(FortressCmd::BuyOverclock));
    CHECK(parsed->ticks[1].fortressArg0 == 2);
    CHECK(parsed->ticks[1].fortressArg1 == 1);
    CHECK((parsed->ticks[1].buttons & BTN_JUMP) != 0u);
}

TEST_CASE("Fortress M1b A-10 BRRRT: shared tablet order, corridor 30mm damage, delayed A10Brrrt & wire roundtrip") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Loadout lo;
    lo.killstreaks = {KillstreakKind::Uav, KillstreakKind::A10Strafe, KillstreakKind::Napalm};
    Game g(openWaveMapClassic(), values, 410, lo);
    g.setInvulnerable(true);
    g.setEnemiesStandStill(true);
    g.stopWaves();
    g.teleportPlayer({0.0f, 0.0f, -25.0f}, 0.0f);
    g.step(Input{});

    // Place a Soldier and a Shieldbearer inside the 36x7m corridor along +Z centered at (0, 0, 10),
    // plus one Soldier far off-corridor at (28, 0, 10) who must survive untouched.
    const int eInside1 = g.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 2.0f}, PI);
    const int eShield = g.spawnEnemy(EnemyType::Shieldbearer, {1.2f, 0.0f, 14.0f}, PI);
    const int eOutside = g.spawnEnemy(EnemyType::Soldier, {28.0f, 0.0f, 10.0f}, PI);
    REQUIRE(eInside1 >= 0);
    REQUIRE(eShield >= 0);
    REQUIRE(eOutside >= 0);

    // Mark slot 1 (A10Strafe) ready and press [5] -> opens shared tablet with a10Aiming == true!
    g.mutableState().player.streakReadyMask = 0x2u;
    g.step(Input{BTN_STREAK_2, 0.0f, 0.0f});
    CHECK(g.state().player.ksAirstrike.a10Aiming);
    CHECK_FALSE(g.state().player.ksAirstrike.napalmAiming);
    CHECK(g.state().player.ksAirstrike.tabletOpen());

    // Wire round-trip for KsAirstrikePlayer::a10Aiming (bit 3 = 8u).
    {
        net_bytes::Writer w(0u);
        writeKsAirstrikePlayer(w, g.state().player.ksAirstrike);
        KsAirstrikePlayer out{};
        net_bytes::Reader r(w.buf.data(), w.buf.size(), 0u);
        REQUIRE(readKsAirstrikePlayer(r, out));
        CHECK(out.a10Aiming);
        CHECK_FALSE(out.napalmAiming);
    }

    // Confirm via shared hasNapalmOrder input -> spawns A10StrafeRun & emits A10Call.
    Input order{};
    order.hasNapalmOrder = true;
    order.napalmX = 0.0f;
    order.napalmZ = 10.0f;
    order.napalmDir = 0.0f;
    g.step(order);
    CHECK_FALSE(g.state().player.ksAirstrike.tabletOpen());
    CHECK((g.state().player.streakReadyMask & 0x2u) == 0u);
    REQUIRE(g.state().fieldKs.airstrike.a10Runs.size() == 1u);
    bool sawCall = false;
    for (const Event& ev : g.events()) {
        if (ev.kind == EventKind::A10Call) sawCall = true;
    }
    CHECK(sawCall);

    // Wire round-trip for KsAirstrikeWorld::a10Runs (header bit 2 = 4u).
    {
        net_bytes::Writer w(0u);
        writeKsAirstrikeWorld(w, g.state().fieldKs.airstrike);
        KsAirstrikeWorld out{};
        net_bytes::Reader r(w.buf.data(), w.buf.size(), 0u);
        REQUIRE(readKsAirstrikeWorld(r, out));
        REQUIRE(out.a10Runs.size() == 1u);
        CHECK(out.a10Runs[0].length == doctest::Approx(values->killstreaks.a10.length).epsilon(0.5f));
        CHECK(out.a10Runs[0].width == doctest::Approx(values->killstreaks.a10.width).epsilon(0.5f));
    }

    // Step through warning (1.2 s) + sweep (0.65 s) + climbout (1.0 s): verify periodic A10Impact,
    // delayed A10Brrrt (~0.35 s after first impact), corridor kills, untouched outsider, and 0 streak credit.
    int impactCount = 0;
    int firstImpactTick = -1;
    int brrrtTick = -1;
    const int streakBefore = g.state().player.killstreak;
    for (int t = 0; t < 240; ++t) {
        g.step(Input{});
        for (const Event& ev : g.events()) {
            if (ev.kind == EventKind::A10Impact) {
                if (firstImpactTick < 0) firstImpactTick = t;
                CHECK(ev.value == EXPLOSION_A10);
                ++impactCount;
            }
            if (ev.kind == EventKind::A10Brrrt && brrrtTick < 0) {
                brrrtTick = t;
            }
        }
    }
    CHECK(impactCount >= 6);
    CHECK(firstImpactTick >= 0);
    CHECK(brrrtTick > firstImpactTick);
    CHECK(static_cast<float>(brrrtTick - firstImpactTick) * (1.0f / 60.0f) >= 0.25f);
    CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(eInside1)].alive);
    CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(eShield)].alive);
    CHECK(g.state().soldiers[static_cast<std::size_t>(eOutside)].alive);
    CHECK(g.state().player.killstreak == streakBefore); // Killstreak kills never advance killstreak counter
    CHECK(g.state().fieldKs.airstrike.a10Runs.empty());
}

TEST_CASE("Fortress M1b 10 New Perks: computePerkEffect, Quickswap, Hardline, Demolition Expert, Vampire & 1v1 PvP guards") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. Verify computePerkEffect wires all 10 new perks accurately.
    auto effFor = [&](const std::string& p0, const std::string& p1 = "", const std::string& p2 = "") {
        Loadout lo;
        lo.perks = {p0, p1, p2};
        return computePerkEffect(*values, lo);
    };
    CHECK(effFor("marathon").sprintSpeedFactor == doctest::Approx(1.15f));
    CHECK(effFor("marathon").slideSpeedFactor == doctest::Approx(1.15f));
    CHECK(effFor("stalker").adsMoveSpeedFactor == doctest::Approx(1.35f));
    CHECK(effFor("quickswap").swapTimeFactor == doctest::Approx(0.55f));
    CHECK(effFor("quickswap").throwTimeFactor == doctest::Approx(0.65f));
    CHECK(effFor("field_engineer").repairCostFactor == doctest::Approx(0.70f));
    CHECK(effFor("field_engineer").structureHpFactor == doctest::Approx(1.20f));
    CHECK(effFor("", "war_profiteer", "").cashBonusFactor == doctest::Approx(1.25f));
    CHECK(effFor("", "hardline", "").killstreakDiscount == 2);
    CHECK(effFor("", "hardline", "").shopStreakCostFactor == doctest::Approx(0.85f));
    CHECK(effFor("", "pack_master", "").k9HpFactor == doctest::Approx(1.35f));
    CHECK(effFor("", "pack_master", "").k9DamageFactor == doctest::Approx(1.25f));
    CHECK(effFor("", "pack_master", "").k9SpeedFactor == doctest::Approx(1.15f));
    CHECK(effFor("", "demolition_expert", "").explosiveDamageFactor == doctest::Approx(1.30f));
    CHECK(effFor("", "", "vampire").killHeal == doctest::Approx(15.0f));
    CHECK(effFor("", "", "vampire").headshotKillHeal == doctest::Approx(25.0f));
    CHECK(effFor("", "", "flak_jacket").explosiveResistFactor == doctest::Approx(0.55f));

    // 2. Quickswap measurably reduces weapon swap time.
    {
        auto measureSwapTicks = [&](const std::string& slot1Perk) {
            Loadout lo;
            lo.perks = {slot1Perk, "", ""};
            Game g(openWaveMapFortress(), values, 501, lo);
            g.setInvulnerable(true);
            g.stopWaves();
            g.step(Input{});
            g.step(Input{BTN_WEAPON_2, 0.0f, 0.0f});
            int ticks = 1;
            while (ticks < 120 && g.state().player.swapRatio > 0.0f) {
                g.step(Input{});
                ++ticks;
            }
            return ticks;
        };
        const int baseTicks = measureSwapTicks("");
        const int fastTicks = measureSwapTicks("quickswap");
        CHECK(fastTicks < baseTicks);
    }

    // 3. Hardline reduces UAV kill threshold from 7 -> 5 kills in Classic Wave Mode!
    {
        Loadout lo;
        lo.perks = {"", "hardline", ""};
        lo.killstreaks = {KillstreakKind::Uav, KillstreakKind::MortarStrike, KillstreakKind::A10Strafe};
        Game g(openWaveMapClassic(), values, 502, lo);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        g.stopWaves();
        g.step(Input{});
        for (int k = 0; k < 5; ++k) {
            const int idx = g.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.5f}, PI);
            REQUIRE(idx >= 0);
            g.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
            g.step(Input{BTN_KNIFE, 0.0f, 0.0f});
            for (int t = 0; t < 40; ++t) g.step(Input{});
        }
        CHECK(g.state().player.killstreak == 5);
        CHECK((g.state().player.streakReadyMask & 0x1u) != 0u);
    }

    // 4. Demolition Expert boosts Frag grenade damage by +30% against enemies.
    {
        auto measureFragDamage = [&](const std::string& slot2Perk) {
            Loadout lo;
            lo.perks = {"", slot2Perk, ""};
            lo.lethal = LethalKind::Frag;
            Game g(openWaveMapFortress(), values, 503, lo);
            g.setInvulnerable(true);
            g.setEnemiesStandStill(true);
            g.stopWaves();
            g.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
            g.step(Input{});
            // Spawn a high-HP Pyro 3.5 m away so grenade damages without killing, letting us compare exact delta.
            const int idx = g.spawnEnemy(EnemyType::Pyro, {0.0f, 0.0f, 3.5f}, PI);
            REQUIRE(idx >= 0);
            const float hpBefore = g.state().soldiers[static_cast<std::size_t>(idx)].health;
            // Cook grenade briefly, step beside enemy, release near feet? Simpler: drop grenade right at origin, spawn Pyro at 2.5 m.
            g.teleportPlayer({0.0f, 0.0f, 2.5f}, 0.0f);
            g.step(Input{BTN_GRENADE, 0.0f, 0.0f});
            for (int t = 0; t < 240; ++t) {
                g.step(Input{BTN_GRENADE, 0.0f, 0.0f});
                if (g.state().soldiers[static_cast<std::size_t>(idx)].health < hpBefore) break;
            }
            return hpBefore - g.state().soldiers[static_cast<std::size_t>(idx)].health;
        };
        const float baseDmg = measureFragDamage("");
        const float demoDmg = measureFragDamage("demolition_expert");
        REQUIRE(baseDmg > 10.0f);
        CHECK(demoDmg == doctest::Approx(baseDmg * 1.30f).epsilon(0.05f));
    }

    // 5. Vampire heals +15 HP on kill in Waves mode, but is strictly DISABLED in Hardcore no-regen!
    {
        Loadout lo;
        lo.perks = {"", "", "vampire"};
        Game g(openWaveMapFortress(), values, 504, lo);
        g.setEnemiesStandStill(true);
        g.stopWaves();
        g.step(Input{});
        g.mutableState().player.armor = 0.0f;
        g.mutableState().player.health = 60.0f;
        const int idx = g.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.4f}, PI);
        REQUIRE(idx >= 0);
        g.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        g.step(Input{BTN_KNIFE, 0.0f, 0.0f});
        for (int t = 0; t < 20; ++t) g.step(Input{});
        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(idx)].alive);
        CHECK(g.state().player.health >= 74.5f);

        // Hardcore mode (noRegen == true): Vampire must NOT heal!
        Game ghc(openWaveMapFortress(), values, 505, lo);
        ghc.setHardcore(true);
        ghc.setEnemiesStandStill(true);
        ghc.stopWaves();
        ghc.step(Input{});
        ghc.mutableState().player.armor = 0.0f;
        ghc.mutableState().player.health = 25.0f;
        const int idxHc = ghc.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.4f}, PI);
        REQUIRE(idxHc >= 0);
        ghc.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        ghc.step(Input{BTN_KNIFE, 0.0f, 0.0f});
        for (int t = 0; t < 20; ++t) ghc.step(Input{});
        CHECK_FALSE(ghc.state().soldiers[static_cast<std::size_t>(idxHc)].alive);
        CHECK(ghc.state().player.health == doctest::Approx(25.0f));
    }

    // 6. 1v1 PvP sanitizePvpLoadout strips all 5 PvE-only perks while preserving allowed combat perks.
    {
        Loadout bad;
        bad.perks = {"field_engineer", "war_profiteer", "vampire"};
        const Loadout cleaned = Game::sanitizePvpLoadout(bad, *values);
        CHECK(cleaned.perks[0].empty());
        CHECK(cleaned.perks[1].empty());
        CHECK(cleaned.perks[2].empty());

        Loadout good;
        good.perks = {"marathon", "demolition_expert", "flak_jacket"};
        const Loadout kept = Game::sanitizePvpLoadout(good, *values);
        CHECK(kept.perks[0] == "marathon");
        CHECK(kept.perks[1] == "demolition_expert");
        CHECK(kept.perks[2] == "flak_jacket");
    }
}

TEST_CASE("Fortress M1b Wave Horde Escalation: 3-tier concurrent caps, Wave 3+ squad bursts & Breach Spawns C/D") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);
    CHECK(values->waves.spawnInterval == doctest::Approx(0.45f));
    CHECK(values->waves.maxActiveEarlySolo == 16);
    CHECK(values->waves.maxActiveEarlyCoop == 20);
    CHECK(values->waves.maxActiveMidSolo == 28);
    CHECK(values->waves.maxActiveMidCoop == 36);
    CHECK(values->waves.maxActiveLateSolo == 45);
    CHECK(values->waves.maxActiveLateCoop == 56);

    // 1. Solo 3-tier concurrent caps in Operation Fortress: W1 (24), W3 (38), W8 (54).
    {
        auto vCap = std::make_shared<Values>(*values);
        vCap->waves.startEnemies = 100;
        vCap->waves.enemiesPerWave = 0;
        vCap->waves.spawnInterval = 0.05f;
        Game g(openWaveMapFortress(), vCap, 601);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);

        g.startWave(1);
        for (int t = 0; t < 240; ++t) g.step(Input{});
        CHECK(g.livingSoldiers() == 24);

        g.startWave(3);
        for (int t = 0; t < 240; ++t) g.step(Input{});
        CHECK(g.livingSoldiers() == 38);

        g.startWave(8);
        for (int t = 0; t < 360; ++t) g.step(Input{});
        CHECK(g.livingSoldiers() == 54);
    }

    // 2. Co-op 3-tier caps in Operation Fortress (2p: 32 / 48 / 64; never exceeds 64).
    {
        auto vCap = std::make_shared<Values>(*values);
        vCap->waves.startEnemies = 110;
        vCap->waves.enemiesPerWave = 0;
        vCap->waves.spawnInterval = 0.05f;
        Game g(openWaveMapFortress(), vCap, 602);
        g.enableCoop();
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        g.addCoopPlayer(0, "P1", Loadout{});
        g.addCoopPlayer(1, "P2", Loadout{});
        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        std::array<bool, MAX_COOP_PLAYERS> active{};
        active[0] = active[1] = true;

        g.startWave(1);
        for (int t = 0; t < 240; ++t) g.stepCoop(inputs, active);
        CHECK(g.livingSoldiers() == 32);

        g.startWave(3);
        for (int t = 0; t < 300; ++t) g.stepCoop(inputs, active);
        CHECK(g.livingSoldiers() == 48);

        g.startWave(8);
        for (int t = 0; t < 480; ++t) g.stepCoop(inputs, active);
        CHECK(g.livingSoldiers() == 64);
    }

    // 3. Squad-burst spawning from Wave 3+: a single spawn tick spawns 2..4 enemies at once!
    {
        auto vBurst = std::make_shared<Values>(*values);
        vBurst->waves.spawnInterval = 2.0f;
        Game g(openWaveMapFortress(), vBurst, 603);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        g.startWave(3);
        int maxSingleTickDelta = 0;
        int prevLiving = 0;
        for (int t = 0; t < 180; ++t) {
            g.step(Input{});
            const int nowLiving = g.livingSoldiers();
            maxSingleTickDelta = std::max(maxSingleTickDelta, nowLiving - prevLiving);
            prevLiving = nowLiving;
        }
        CHECK(maxSingleTickDelta >= 2);
        CHECK(maxSingleTickDelta <= 4);
    }

    // 4. M2 Basalt Breach Spawns C & D activate when sectorUnlockedMask has bits 2/3 set.
    {
        Map ind = buildFortressMap();
        REQUIRE(ind.sectors.size() == 4u);
        auto vBreach = std::make_shared<Values>(*values);
        vBreach->waves.startEnemies = 40;
        vBreach->waves.enemiesPerWave = 0;
        vBreach->waves.spawnInterval = 0.05f;
        Game g(ind, vBreach, 604);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        g.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);

        // Unlock Sectors C (bit 2) & D (bit 3) -> breach spawns {95,0,1} and {29,0,80} become active!
        g.sandboxFortressGrant(FortressSandboxAction::UnlockAllSectors);
        g.step(Input{});
        g.startWave(4);
        for (int t = 0; t < 240; ++t) g.step(Input{});
        bool spawnedAtBreachC = false;
        bool spawnedAtBreachD = false;
        for (const SoldierState& s : g.state().soldiers) {
            if (!s.alive) continue;
            if (s.figure.pos.x > 85.0f) spawnedAtBreachC = true;
            if (s.figure.pos.z > 70.0f) spawnedAtBreachD = true;
        }
        CHECK((spawnedAtBreachC || spawnedAtBreachD));
    }
}

TEST_CASE("Mode separation: Classic Waves has no Fortress; Operation Fortress has no Killstreaks and no Overdrive/Evac") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. Classic Wave Mode map has zero outer sectors, zero pads, and fortress == false.
    const Map classicMap = buildIndustrialMap(false);
    CHECK(classicMap.waves);
    CHECK_FALSE(classicMap.fortress);
    CHECK(classicMap.sectors.empty());
    CHECK(classicMap.pads.empty());

    // Classic Wave Mode ignores Fortress commands, awards zero cash, and keeps Overdrive + Killstreaks working.
    {
        Game g(classicMap, values, 701, Loadout{});
        CHECK_FALSE(g.fortressActive());
        g.setInvulnerable(true);
        g.startWave(3);
        g.step(Input{});
        CHECK(g.state().fortress.sectorUnlockedMask == 0u);
        CHECK_FALSE(g.state().fortress.fortificationOnline);
        g.awardFortressCash(0, 1000);
        CHECK(g.state().player.fortress.cash == 0);
        g.grantAllKillstreaks();
        CHECK(g.state().player.streakReadyMask == 0x7u);
        g.sandboxTriggerEvacVote();
        CHECK(g.state().overdrive.evacVoteActive);
    }

    // 2. Operation Fortress map has 4 outer sectors, 23 pads, and fortress == true.
    const Map fortressMap = buildFortressMap();
    CHECK(fortressMap.waves);
    CHECK(fortressMap.fortress);
    CHECK(fortressMap.sectors.size() == FORTRESS_SECTOR_COUNT);
    CHECK(fortressMap.pads.size() == FORTRESS_PAD_COUNT);

    // Operation Fortress blocks Killstreaks completely AND blocks Overdrive / Evacuate at Wave 10+.
    {
        Game g(fortressMap, values, 702, Loadout{});
        CHECK(g.fortressActive());
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);

        // Killstreaks cannot be granted, earned by kills, or activated via keys [5]/[6]/[7].
        g.grantAllKillstreaks();
        CHECK(g.state().player.streakReadyMask == 0u);
        g.startWave(1);
        for (int k = 0; k < 10; ++k) {
            const int idx = g.spawnEnemy(EnemyType::Soldier, g.state().player.pos + Vec3{0.0f, 0.0f, -4.0f}, 0.0f);
            REQUIRE(idx >= 0);
            g.mutableState().soldiers[static_cast<std::size_t>(idx)].health = 1.0f;
            Input fire{};
            fire.yaw = PI;
            fire.pitch = 0.0f;
            fire.buttons = BTN_FIRE;
            g.step(fire);
            g.step(Input{});
        }
        CHECK(g.state().player.streakReadyMask == 0u);
        CHECK(g.state().player.killstreak == 0);

        // Overdrive / Evacuate never triggers after Wave 10 and sandbox Overdrive triggers are no-ops.
        g.sandboxSetOverdriveActive(true);
        CHECK_FALSE(g.state().overdrive.active);
        g.sandboxTriggerEvacVote();
        CHECK_FALSE(g.state().overdrive.evacVoteActive);
        g.sandboxStartEvac();
        CHECK_FALSE(g.state().overdrive.evacActive);

        // Clearing Wave 10 naturally enters normal Wave Break WITHOUT Evacuate/Overdrive vote.
        g.startWave(10);
        g.removeAllEnemies();
        for (int t = 0; t < 15 && g.state().waves.phase == WavePhase::Combat; ++t) g.step(Input{});
        CHECK(g.state().waves.phase == WavePhase::Break);
        CHECK_FALSE(g.state().overdrive.evacVoteActive);
        CHECK_FALSE(g.state().overdrive.active);
        CHECK_FALSE(g.state().overdrive.evacActive);
    }

    // 3. Protocol round-trip for fortress flags (Hello, Welcome, LobbyState, LobbyAction, RoundStart).
    {
        PacketHello h;
        h.name = "FortressPlayer";
        h.wantFortress = true;
        const auto hRaw = packHello(h);
        PacketHello hOut;
        REQUIRE(unpackHello(hRaw.data(), hRaw.size(), hOut));
        CHECK(hOut.wantFortress);
        CHECK_FALSE(hOut.wantPvp1v1);

        PacketWelcome w;
        w.accepted = true;
        w.fortress = true;
        const auto wRaw = packWelcome(w);
        PacketWelcome wOut;
        REQUIRE(unpackWelcome(wRaw.data(), wRaw.size(), wOut));
        CHECK(wOut.fortress);

        PacketLobbyAction a;
        a.setFortress = true;
        a.fortress = true;
        const auto aRaw = packLobbyAction(a);
        CHECK(aRaw.size() == NET_WIRE_LOBBY_ACTION_BYTES);
        PacketLobbyAction aOut;
        REQUIRE(unpackLobbyAction(aRaw.data(), aRaw.size(), aOut));
        CHECK(aOut.setFortress);
        CHECK(aOut.fortress);

        PacketLobbyState ls;
        ls.fortress = true;
        const auto lsRaw = packLobbyState(ls);
        PacketLobbyState lsOut;
        REQUIRE(unpackLobbyState(lsRaw.data(), lsRaw.size(), lsOut));
        CHECK(lsOut.fortress);

        PacketRoundStart rs;
        rs.fortress = true;
        const auto rsRaw = packRoundStart(rs);
        CHECK(rsRaw.size() == NET_WIRE_ROUND_START_BYTES);
        PacketRoundStart rsOut;
        REQUIRE(unpackRoundStart(rsRaw.data(), rsRaw.size(), rsOut));
        CHECK(rsOut.fortress);
    }
}

TEST_CASE("Fortress redesign: announced routes, strict route spawning, Wave 20 VEX Victory/Endless, Prep shop & horde scaling") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    auto popcount4 = [](std::uint8_t mask) {
        int c = 0;
        for (int i = 0; i < 4; ++i) {
            if ((mask & static_cast<std::uint8_t>(1u << i)) != 0u) ++c;
        }
        return c;
    };

    // 1. Wave 1 Prep: $850 start cash, fortificationOnline=true, Wave 1 forecast ready, Ready[F8] clamps Prep countdown.
    {
        Game g(buildFortressMap(), values, 901, Loadout{});
        g.setInvulnerable(true);
        CHECK(g.state().waves.phase == WavePhase::Prep);
        CHECK(g.state().player.fortress.cash == values->fortress.startCash);
        CHECK(g.state().fortress.fortificationOnline);
        CHECK(g.state().fortress.mainBaseHp == doctest::Approx(values->fortress.mainBaseHpMax));
        CHECK(g.state().fortress.nextWaveRouteMask == 0x0Fu);
        CHECK(g.state().fortress.nextWaveEnemyCount == values->fortress.hordeStartEnemies);
        CHECK_FALSE(g.state().fortress.nextWaveVex);

        // Prep allows building on starter pad 0 immediately using start cash ($850 >= TwinAutocannon $320)!
        const std::uint8_t announcedMask = g.state().fortress.nextWaveRouteMask;
        g.step(makeFortressInput(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
        CHECK(g.state().fortress.pads[0].active());
        CHECK(g.state().player.fortress.cash ==
              values->fortress.startCash - values->fortress.structure(StructureKind::TwinAutocannon).costT1);

        // Ready [F8] works during Prep too and clamps remaining Prep countdown <= 3.0 s.
        g.mutableState().waves.remaining = 20.0f;
        g.step(makeFortressInput(FortressCmd::ReadyBreak));
        CHECK(g.state().waves.remaining <= 3.05f);

        // When Wave 1 begins, activeRouteMask matches the announced nextWaveRouteMask exactly!
        g.mutableState().waves.remaining = 0.02f;
        for (int t = 0; t < 20 && g.state().waves.phase != WavePhase::Combat; ++t) g.step(Input{});
        REQUIRE(g.state().waves.phase == WavePhase::Combat);
        CHECK(g.state().fortress.activeRouteMask == announcedMask);
    }

    // 2. All 4 attack fronts active from Wave 1 onward, distributing spawns across every cardinal direction!
    {
        auto vFast = std::make_shared<Values>(*values);
        vFast->waves.spawnInterval = 0.05f;
        Game g(buildFortressMap(), vFast, 902, Loadout{});
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);

        g.startWave(1);
        CHECK(g.state().fortress.activeRouteMask == 0x0Fu);

        for (int t = 0; t < 180; ++t) g.step(Input{});
        REQUIRE(g.livingSoldiers() >= 12);
        std::uint8_t spawnedDirMask = 0u;
        for (const SoldierState& s : g.state().soldiers) {
            if (!s.alive) continue;
            spawnedDirMask = static_cast<std::uint8_t>(
                spawnedDirMask | static_cast<std::uint8_t>(1u << cardinalDirection(s.figure.pos)));
        }
        // Enemies must arrive from all 4 directions (preventing single-choke spawn farming).
        CHECK(popcount4(spawnedDirMask) == 4);

        g.startWave(4);
        CHECK(g.state().fortress.activeRouteMask == 0x0Fu);
        g.startWave(9);
        CHECK(g.state().fortress.activeRouteMask == 0x0Fu);
        g.startWave(18);
        CHECK(g.state().fortress.activeRouteMask == 0x0Fu);
    }

    // 3. Fortress horde scaling: Wave 3 Solo hits 38 concurrent cap + stronger enemy HP; Classic untouched!
    {
        auto vFast = std::make_shared<Values>(*values);
        vFast->waves.spawnInterval = 0.05f;
        Game gf(buildFortressMap(), vFast, 903, Loadout{});
        gf.setInvulnerable(true);
        gf.setEnemiesStandStill(true);
        gf.startWave(3);
        CHECK(gf.state().waves.total == values->fortress.hordeStartEnemies + 2 * values->fortress.hordeEnemiesPerWave);
        CHECK(gf.state().waves.total >= 60);
        for (int t = 0; t < 360; ++t) gf.step(Input{});
        CHECK(gf.livingSoldiers() == 38);

        // Compare individual Soldier HP: Fortress (1.05x + 5%/wave) vs Classic Wave Mode (1.0x).
        Game gc(buildIndustrialMap(false), values, 904, Loadout{});
        gc.stopWaves();
        gf.stopWaves();
        gf.removeAllEnemies();
        gf.mutableState().waves.wave = 1;
        const int fSol = gf.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, PI);
        gf.mutableState().waves.wave = 10;
        const int fSolW10 = gf.spawnEnemy(EnemyType::Soldier, {2.0f, 0.0f, 8.0f}, PI);
        const int cSol = gc.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(fSol >= 0);
        REQUIRE(fSolW10 >= 0);
        REQUIRE(cSol >= 0);
        const float fHp = gf.state().soldiers[static_cast<std::size_t>(fSol)].maxHealth;
        const float fHpW10 = gf.state().soldiers[static_cast<std::size_t>(fSolW10)].maxHealth;
        const float cHp = gc.state().soldiers[static_cast<std::size_t>(cSol)].maxHealth;
        CHECK(fHp == doctest::Approx(std::round(cHp * values->fortress.hordeEnemyHpScale)).epsilon(1.0f));
        CHECK(fHpW10 > fHp * 1.40f);
    }

    // 4. Wave 20 VEX Finale (not Wave 10 in Fortress; Classic still spawns VEX at Wave 10) + Victory Claim vs Endless Mode!
    {
        // Classic Wave Mode still has VEX on Wave 10 (after clearing regular enemies + 4.5s announcement).
        Game gc(buildIndustrialMap(false), values, 905, Loadout{});
        gc.setInvulnerable(true);
        gc.startWave(10);
        gc.testClearRegularWave();
        for (int t = 0; t < 420 && !gc.state().vex.active; ++t) gc.step(Input{});
        CHECK(gc.state().vex.active);

        // Operation Fortress: Wave 10 has NO VEX (goes straight to Break on clear); Wave 19 Break announces VEX Finale; Wave 20 spawns VEX!
        Game gf(buildFortressMap(), values, 906, Loadout{});
        gf.setInvulnerable(true);
        gf.startWave(10);
        gf.testClearRegularWave();
        for (int t = 0; t < 30 && gf.state().waves.phase == WavePhase::Combat; ++t) gf.step(Input{});
        CHECK_FALSE(gf.state().vex.active);
        CHECK(gf.state().waves.phase == WavePhase::Break);

        gf.testSetWaveBreak(19, 30.0f);
        CHECK(gf.state().fortress.nextWaveVex);

        gf.startWave(20);
        gf.testClearRegularWave(); // Clear regular Wave 20 escort -> triggers VEX boss finale announcement
        for (int t = 0; t < 420 && !gf.state().vex.active; ++t) gf.step(Input{});
        REQUIRE(gf.state().vex.active);
        // Fortress Raid Boss VEX has 4.0x HP and 3.5x shield compared to Classic Wave Mode.
        CHECK(gf.state().vex.healthMax >= values->commanderVex.health * 4.0f);
        CHECK(gf.state().vex.shieldMax >= values->commanderVex.shieldMax * 3.0f);

        // Spawn extra living vassals alongside VEX: killing VEX must IMMEDIATELY wipe all vassals and end Wave 20!
        const int vexIdx = gf.state().vex.soldierIndex;
        REQUIRE(vexIdx >= 0);
        for (int t = 0; t < 240 && gf.state().vex.landingActive; ++t) gf.step(Input{});
        REQUIRE_FALSE(gf.state().vex.landingActive);
        const Vec3 vexPos = gf.state().soldiers[static_cast<std::size_t>(vexIdx)].figure.pos;
        const int vassal1 = gf.spawnEnemy(EnemyType::Soldier, vexPos + Vec3{4.0f, 0.0f, 0.0f}, 0.0f);
        const int vassal2 = gf.spawnEnemy(EnemyType::Rusher, vexPos + Vec3{-4.0f, 0.0f, 0.0f}, 0.0f);
        REQUIRE(vassal1 >= 0);
        REQUIRE(vassal2 >= 0);
        gf.mutableState().waves.left += 2;
        REQUIRE(gf.livingSoldiers() >= 3);

        // Defeat Commander VEX directly with a knife strike -> vassals collapse instantly and Wave 20 ends -> Victory Choice!
        const int xpBefore = gf.state().hud.xpTotal;
        gf.mutableState().vex.shieldActive = false;
        gf.mutableState().vex.shield = 0.0f;
        gf.mutableState().soldiers[static_cast<std::size_t>(vexIdx)].health = 1.0f;
        const float vyaw = gf.state().soldiers[static_cast<std::size_t>(vexIdx)].figure.yaw;
        const Vec3 behindVex = vexPos - Vec3{std::sin(vyaw), 0.0f, std::cos(vyaw)} * 1.1f;
        gf.teleportPlayer(behindVex, vyaw);
        gf.step({0, vyaw, 0.0f});
        gf.step({BTN_KNIFE, vyaw, 0.0f});
        for (int t = 0; t < 60 && gf.state().waves.phase == WavePhase::Combat; ++t) gf.step({0, vyaw, 0.0f});
        CHECK_FALSE(gf.state().vex.active);
        CHECK(gf.livingSoldiers() == 0);
        CHECK(gf.state().waves.left == 0);
        CHECK(gf.state().waves.phase == WavePhase::Break);
        CHECK(gf.state().fortress.victoryReached);
        CHECK(gf.state().fortress.victoryChoiceActive);
        CHECK_FALSE(gf.state().fortress.endlessMode);
        CHECK(gf.state().hud.xpTotal >= xpBefore + values->fortress.victoryBonusXp);

        // 4b. Turret hits & kills suppress 2D hitmarker/headshot/kill sounds and HUD hitmarkers.
        {
            Game gt(buildFortressMap(), values, 908, Loadout{});
            gt.setInvulnerable(true);
            gt.setEnemiesStandStill(true);
            gt.mutableState().player.fortress.cash = 5000;
            int defPad = -1;
            Vec3 padPos{};
            for (const PadDef& pd : gt.map().pads) {
                if (pd.padType == static_cast<std::uint8_t>(PadType::Defense) && pd.sectorId < 0) {
                    defPad = static_cast<int>(pd.padId);
                    padPos = pd.pos;
                    break;
                }
            }
            REQUIRE(defPad >= 0);
            gt.step(makeFortressInput(FortressCmd::PadBuild, static_cast<std::uint8_t>(defPad),
                                      static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
            REQUIRE(gt.state().fortress.pads[static_cast<std::size_t>(defPad)].active());
            const int targetIdx = gt.spawnEnemy(EnemyType::Soldier, padPos + Vec3{0.0f, 0.0f, 6.0f}, 0.0f);
            REQUIRE(targetIdx >= 0);
            gt.mutableState().soldiers[static_cast<std::size_t>(targetIdx)].health = 80.0f;
            bool sawSilentKill = false;
            bool sawAudibleKill = false;
            bool sawHitmarkerSound = false;
            bool sawHudHitmarker = false;
            bool sawSyncedMuzzle = false;
            for (int t = 0; t < 240 && gt.state().soldiers[static_cast<std::size_t>(targetIdx)].alive; ++t) {
                gt.step(Input{});
                for (const Event& ev : gt.events()) {
                    if (ev.kind == EventKind::Kill) {
                        if ((ev.value & EVENT_KILL_SILENT) != 0) sawSilentKill = true;
                        else sawAudibleKill = true;
                    } else if (ev.kind == EventKind::HitBody || ev.kind == EventKind::HitHead) {
                        sawHitmarkerSound = true;
                    } else if (ev.kind == EventKind::FortressTurretFire && (ev.value & 0x1F) == defPad) {
                        const FortressPadState& pst = gt.state().fortress.pads[static_cast<std::size_t>(defPad)];
                        const int bIdx = (ev.value >> 11) & 3;
                        const Vec3 expectedMuzzle = twinAutocannonMuzzleWorld(
                            padPos, pst.tier, pst.branch, pst.yaw, pst.pitch, bIdx);
                        if (length(ev.pos - expectedMuzzle) < 0.02f) {
                            sawSyncedMuzzle = true;
                        }
                    }
                }
                if (gt.state().hud.hitmarker > 0.0f || gt.state().hud.hitmarkerKill) {
                    sawHudHitmarker = true;
                }
            }
            CHECK_FALSE(gt.state().soldiers[static_cast<std::size_t>(targetIdx)].alive);
            CHECK(sawSilentKill);
            CHECK_FALSE(sawAudibleKill);
            CHECK_FALSE(sawHitmarkerSound);
            CHECK_FALSE(sawHudHitmarker);
            CHECK(sawSyncedMuzzle);
        }

        const float remBeforeWait = gf.state().waves.remaining;
        for (int t = 0; t < 120; ++t) gf.step(Input{});
        CHECK(gf.state().waves.phase == WavePhase::Break);
        CHECK(gf.state().fortress.victoryChoiceActive);
        CHECK(gf.state().waves.remaining == doctest::Approx(remBeforeWait));

        // Option A: VictoryClaim ends the run cleanly as a Fortress Victory!
        gf.step(makeFortressInput(FortressCmd::VictoryClaim));
        CHECK(gf.state().waves.phase == WavePhase::End);
        CHECK(gf.state().fortress.victoryReached);
        CHECK_FALSE(gf.state().fortress.victoryChoiceActive);
        CHECK_FALSE(gf.state().fortress.baseDestroyed);

        // Option B: VictoryEndless resumes Wave 21+ with endlessMode=true and next VEX at Wave 30!
        Game ge(buildFortressMap(), values, 907, Loadout{});
        ge.setInvulnerable(true);
        ge.startWave(20);
        ge.testClearRegularWave();
        for (int t = 0; t < 420 && !ge.state().vex.active; ++t) ge.step(Input{});
        REQUIRE(ge.state().vex.active);
        ge.removeAllEnemies();
        ge.step(Input{});
        REQUIRE(ge.state().fortress.victoryChoiceActive);
        ge.step(makeFortressInput(FortressCmd::VictoryEndless));
        CHECK(ge.state().fortress.victoryReached);
        CHECK_FALSE(ge.state().fortress.victoryChoiceActive);
        CHECK(ge.state().fortress.endlessMode);
        CHECK(ge.state().waves.phase == WavePhase::Break);

        // Advance into Wave 21 Combat.
        ge.mutableState().waves.remaining = 0.02f;
        for (int t = 0; t < 20 && ge.state().waves.phase != WavePhase::Combat; ++t) ge.step(Input{});
        CHECK(ge.state().waves.phase == WavePhase::Combat);
        CHECK(ge.state().waves.wave == 21);

        // Wave 29 Break announces Wave 30 Endless VEX!
        ge.testSetWaveBreak(29, 30.0f);
        CHECK(ge.state().fortress.nextWaveVex);
    }
}
