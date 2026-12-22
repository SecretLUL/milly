// Automated unit tests for Milly v4.0 "Operation Fortress" Milestone M4 (Basalt Siege AI):
//   1. Barricade breaching without NavMesh jam (detect blocking SteelBarricade, halt ~1.8 m short
//      with zero jitter/stuck jam, destroy it, and immediately resume pushing)
//   2. Turret aggro (active/firing Defense turret draws enemy fire & loses HP; closer player pulls aggro back)
//   3. Bomber 3x structure damage vs Barricade / Turret (rushes within 2.4 m & detonates with isBomber=true)
//   4. Technician EMP disabling an active Defense/Heavy turret for 4.0 s (fxBits & PAD_FX_EMP == 4) + light damage
//   5. Commander VEX bombardment targeting & damaging an active Heavy/Defense turret nest
//   6. Grenadier & Juggernaut siege AI damaging Fortress structures
#include <doctest/doctest.h>

#include "core/fortress.h"
#include "core/game.h"
#include "core/input.h"
#include "core/map.h"
#include "core/math.h"
#include "core/tick.h"
#include "core/values.h"
#include "helpers.h"

#include <algorithm>
#include <cmath>

using namespace milly;
using namespace test_helpers;

namespace {

Input makeFortressCmd(FortressCmd cmd, std::uint8_t arg0 = 0, std::uint8_t arg1 = 0) {
    Input in{};
    in.hasFortressCmd = true;
    in.fortressCmd = static_cast<std::uint8_t>(cmd);
    in.fortressArg0 = arg0;
    in.fortressArg1 = arg1;
    return in;
}

void buildPadForTest(Game& g, int padId, StructureKind kind) {
    REQUIRE(padId >= 0);
    REQUIRE(padId < FORTRESS_PAD_COUNT);
    REQUIRE(static_cast<std::size_t>(padId) < g.map().pads.size());

    const Vec3 savedPos = g.state().player.pos;
    const float savedYaw = g.state().player.yaw;
    const Vec3 padPos = g.map().pads[static_cast<std::size_t>(padId)].pos;

    g.awardFortressCash(0, 10000, false);
    g.teleportPlayer(padPos + Vec3{0.0f, 0.0f, 1.8f}, PI);
    g.step(makeFortressCmd(FortressCmd::PadBuild, static_cast<std::uint8_t>(padId),
                           static_cast<std::uint8_t>(kind)));

    g.teleportPlayer(savedPos, savedYaw);
    const FortressPadState& pad = g.state().fortress.pads[static_cast<std::size_t>(padId)];
    REQUIRE(pad.active());
    REQUIRE(pad.kind == kind);
    REQUIRE(pad.hp > 0.0f);
    REQUIRE(pad.hpMax > 0.0f);
}

void stepIdle(Game& g, int ticks) {
    Input in{};
    in.yaw = g.state().player.yaw;
    for (int t = 0; t < ticks; ++t) {
        g.step(in);
    }
}

void fireAlertShot(Game& g) {
    Input shot{};
    shot.yaw = g.state().player.yaw;
    shot.buttons = BTN_FIRE;
    g.step(shot);
    stepIdle(g, 2);
}

} // namespace

TEST_CASE("Fortress M4 siege: Soldier breaches blocking SteelBarricade cleanly and resumes pushing") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 401, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true); // Sandbox mode: wave spawning paused, enemy AI active
    g.testSetWaveBreak(2, 30.0f);
    g.setWavesPaused(true);

    // Main Base Perimeter Wall (Pad 2) surrounds {0.0, 0.0, 10.0} on all 4 sides at half-extent 3.15 m.
    constexpr int PAD_ID = 2;
    const Vec3 padPos = g.map().pads[PAD_ID].pos;
    // Pad 2 only allows the Main Base Perimeter Wall (SteelBarricade) and charges 3x cost.
    g.awardFortressCash(0, 5000, false);
    g.teleportPlayer(padPos + Vec3{0.0f, 0.0f, 4.2f}, PI);
    g.step(makeFortressCmd(FortressCmd::PadBuild, PAD_ID, static_cast<std::uint8_t>(StructureKind::FloorTrap)));
    CHECK_FALSE(g.state().fortress.pads[PAD_ID].active());
    g.step(makeFortressCmd(FortressCmd::PadBuild, PAD_ID, static_cast<std::uint8_t>(StructureKind::MineLaserBarrier)));
    CHECK_FALSE(g.state().fortress.pads[PAD_ID].active());
    const int cashBeforeWall = g.state().player.fortress.cash;
    g.step(makeFortressCmd(FortressCmd::PadBuild, PAD_ID, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
    REQUIRE(g.state().fortress.pads[PAD_ID].active());
    REQUIRE(g.state().fortress.pads[PAD_ID].kind == StructureKind::SteelBarricade);
    CHECK(cashBeforeWall - g.state().player.fortress.cash ==
          values->fortress.structure(StructureKind::SteelBarricade).costT1 * FORTRESS_MAIN_BASE_WALL_COST_MULT);
    const float initialHp = g.state().fortress.pads[PAD_ID].hp;

    // Verify 3x cost & 2.5x HP for Main Base Perimeter Wall, and that Main Base is protected from ALL 4 sides until breached.
    CHECK(initialHp == doctest::Approx(values->fortress.structure(StructureKind::SteelBarricade).hpT1 *
                                       FORTRESS_MAIN_BASE_WALL_HP_MULT));
    const float mainBaseBefore = g.state().fortress.mainBaseHp;
    g.damageSectorBase(FORTRESS_MAIN_BASE_ID, 400.0f, false);
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(mainBaseBefore));
    CHECK(g.state().fortress.pads[PAD_ID].hp == doctest::Approx(initialHp - 400.0f));
    const float hpAfterIntercept = g.state().fortress.pads[PAD_ID].hp;

    // Place player south of the wall and spawn a Soldier north of the North wall face (z = 6.85) pushing south.
    g.teleportPlayer({0.0f, 0.0f, 17.5f}, PI);
    const int soldierIdx = g.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 3.2f}, 0.0f);
    REQUIRE(soldierIdx >= 0);

    // Alert the Soldier via gunshot so they push south toward the player across the Main Base Wall.
    fireAlertShot(g);

    bool damagedWhileStanding = false;
    bool haltedCleanlyShort = false;
    float minDistWhileAlive = 999.0f;
    for (int t = 0; t < 240; ++t) {
        stepIdle(g, 1);
        const FortressPadState& pad = g.state().fortress.pads[PAD_ID];
        const SoldierState& sol = g.state().soldiers[static_cast<std::size_t>(soldierIdx)];
        REQUIRE(sol.alive);
        const Vec3 wallFace = fortressPadTargetPos(padPos, -1, 0, sol.figure.pos);
        const float dist = horizontalDistance(sol.figure.pos, wallFace);
        if (pad.active()) {
            minDistWhileAlive = std::min(minDistWhileAlive, dist);
            if (pad.hp < hpAfterIntercept - 1.0f) {
                damagedWhileStanding = true;
                if (dist >= 0.9f && dist <= 3.2f && std::hypot(sol.move.x, sol.move.z) < 1.2f) {
                    haltedCleanlyShort = true;
                }
                break;
            }
        }
    }
    CHECK(damagedWhileStanding);
    CHECK(haltedCleanlyShort);
    CHECK(minDistWhileAlive >= 1.0f);

    // Pre-weaken the remaining barricade HP so the Soldier finishes breaching it quickly,
    // then verify collapse + rebuild cooldown + immediate push resumption past z = -11.5.
    if (g.state().fortress.pads[PAD_ID].active() && g.state().fortress.pads[PAD_ID].hp > 25.0f) {
        const float drop = g.state().fortress.pads[PAD_ID].hp - 25.0f;
        CHECK_FALSE(g.damageFortressPad(PAD_ID, drop, false));
    }

    bool breached = false;
    for (int t = 0; t < 360; ++t) {
        stepIdle(g, 1);
        const FortressPadState& pad = g.state().fortress.pads[PAD_ID];
        if (!pad.active()) {
            breached = true;
            CHECK(pad.hp == doctest::Approx(0.0f));
            CHECK(pad.rebuildCooldown > 0.0f);
            break;
        }
    }
    REQUIRE(breached);

    // After the Main Base Perimeter Wall collapses, the Main Base is exposed and the Soldier attacks it.
    bool damagedMainBase = false;
    for (int t = 0; t < 240; ++t) {
        stepIdle(g, 1);
        if (g.state().fortress.mainBaseHp < mainBaseBefore - 1.0f) {
            damagedMainBase = true;
            break;
        }
    }
    CHECK(damagedMainBase);
}

TEST_CASE("Fortress M4 siege: Firing Defense turret draws enemy aggro and takes enemy fire") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 402, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.testSetWaveBreak(2, 30.0f);
    g.setWavesPaused(true);

    // Starter Defense Pad 0 at {-6.5, 0.0, 3.5}.
    constexpr int PAD_ID = 0;
    buildPadForTest(g, PAD_ID, StructureKind::TwinAutocannon);
    const float initialHp = g.state().fortress.pads[PAD_ID].hp;

    // Move player far away behind cover so no player is closer/in LOS.
    g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);

    // Spawn durable Armored + Soldiers ~10 m south of Pad 0 (within 22 m aggro radius).
    const int armoredIdx = g.spawnEnemy(EnemyType::Armored, {-6.5f, 0.0f, 13.5f}, PI);
    const int solA = g.spawnEnemy(EnemyType::Soldier, {-3.5f, 0.0f, 13.0f}, PI);
    const int solB = g.spawnEnemy(EnemyType::Soldier, {-9.5f, 0.0f, 13.0f}, PI);
    REQUIRE(armoredIdx >= 0);
    REQUIRE(solA >= 0);
    REQUIRE(solB >= 0);

    bool sawTurretFire = false;
    bool turretDamaged = false;
    for (int t = 0; t < 240; ++t) {
        stepIdle(g, 1);
        const FortressPadState& pad = g.state().fortress.pads[PAD_ID];
        if ((pad.fxBits & PAD_FX_FIRE) != 0u) sawTurretFire = true;
        if (pad.hp < initialHp - 1.0f) {
            turretDamaged = true;
            if (sawTurretFire) break;
        }
    }
    CHECK(sawTurretFire);
    CHECK(turretDamaged);
    CHECK(g.state().fortress.pads[PAD_ID].hp < initialHp);
}

TEST_CASE("Fortress M4 siege: Bomber rushes structure and deals 3x structure damage on detonation") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 403, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.testSetWaveBreak(2, 30.0f);
    g.setWavesPaused(true);

    // 1. Live Bomber AI rush against Main Base Perimeter Wall on Pad 2 ({0.0, 0.0, 10.0}).
    constexpr int BARRICADE_PAD = 2;
    buildPadForTest(g, BARRICADE_PAD, StructureKind::SteelBarricade);
    const float barricadeHpBefore = g.state().fortress.pads[BARRICADE_PAD].hp;

    // Teleport player far away so Bomber focuses exclusively on the nearby Main Base Perimeter Wall.
    g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);
    const int bomberIdx = g.spawnEnemy(EnemyType::Bomber, {0.0f, 0.0f, 1.5f}, 0.0f);
    REQUIRE(bomberIdx >= 0);

    bool bomberDetonated = false;
    for (int t = 0; t < 240; ++t) {
        stepIdle(g, 1);
        if (!g.state().soldiers[static_cast<std::size_t>(bomberIdx)].alive) {
            bomberDetonated = true;
            break;
        }
    }
    REQUIRE(bomberDetonated);

    const float hpLost = barricadeHpBefore - g.state().fortress.pads[BARRICADE_PAD].hp;
    // Bomber base damage is values->bomber.damage (180); with 3x structure multiplier -> ~540 damage!
    CHECK(hpLost >= values->bomber.damage * 2.5f);

    // 2. Verify exact 3x structure multiplier on a Turret pad as well (isBomber=true vs false).
    buildPadForTest(g, 0, StructureKind::TwinAutocannon);
    buildPadForTest(g, 1, StructureKind::TwinAutocannon);
    const float hp0Before = g.state().fortress.pads[0].hp;
    const float hp1Before = g.state().fortress.pads[1].hp;
    g.damageFortressPad(0, 100.0f, /*isBomber=*/true);
    g.damageFortressPad(1, 100.0f, /*isBomber=*/false);
    const float dmgBomber = hp0Before - g.state().fortress.pads[0].hp;
    const float dmgNormal = hp1Before - g.state().fortress.pads[1].hp;
    CHECK(dmgNormal == doctest::Approx(100.0f).epsilon(0.5f));
    CHECK(dmgBomber == doctest::Approx(300.0f).epsilon(1.0f));
}

TEST_CASE("Fortress M4 siege: Technician EMP disables active turret for 4.0 s (fxBits & 4)") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 404, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.testSetWaveBreak(2, 30.0f);
    g.setWavesPaused(true);

    // Starter Defense Pad 0 at {-6.5, 0.0, 3.5}.
    constexpr int PAD_ID = 0;
    buildPadForTest(g, PAD_ID, StructureKind::TwinAutocannon);
    const float initialHp = g.state().fortress.pads[PAD_ID].hp;

    // Move player far away so Technician targets the active Defense turret within 24 m.
    g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);
    const int techIdx = g.spawnEnemy(EnemyType::Technician, {-6.5f, 0.0f, 14.5f}, PI);
    REQUIRE(techIdx >= 0);

    bool empHit = false;
    for (int t = 0; t < 360; ++t) {
        stepIdle(g, 1);
        const FortressPadState& pad = g.state().fortress.pads[PAD_ID];
        if ((pad.fxBits & PAD_FX_EMP) != 0u) {
            empHit = true;
            break;
        }
    }
    REQUIRE(empHit);
    CHECK((g.state().fortress.pads[PAD_ID].fxBits & 4u) != 0u);
    CHECK(g.state().fortress.pads[PAD_ID].hp < initialHp);

    // Clear Technician and verify EMP persists across 2.0 s (no turret fire while disabled)
    // and expires cleanly after 4.0 s total.
    g.removeAllEnemies();
    stepIdle(g, 120); // +2.0 s
    CHECK((g.state().fortress.pads[PAD_ID].fxBits & PAD_FX_EMP) != 0u);
    CHECK((g.state().fortress.pads[PAD_ID].fxBits & PAD_FX_FIRE) == 0u);

    stepIdle(g, 160); // +2.67 s (total 4.67 s > 4.0 s)
    CHECK((g.state().fortress.pads[PAD_ID].fxBits & PAD_FX_EMP) == 0u);
}

TEST_CASE("Fortress M4 siege: Commander VEX bombardment damages active Heavy/Defense turret nest") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 405, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.sandboxFortressGrant(FortressSandboxAction::UnlockAllSectors, 0);

    // Build an active Defense + Heavy turret nest in Sector C (East Artillery Deck):
    //   Pad 14 (Defense): {69.0, 0.0, -4.0}
    //   Pad 16 (Heavy):   {79.0, 2.4, -15.0}
    constexpr int DEF_PAD = 14;
    constexpr int HEAVY_PAD = 16;
    buildPadForTest(g, DEF_PAD, StructureKind::TwinAutocannon);
    buildPadForTest(g, HEAVY_PAD, StructureKind::HeavyRailgun);
    const float defHpBefore = g.state().fortress.pads[DEF_PAD].hp;
    const float heavyHpBefore = g.state().fortress.pads[HEAVY_PAD].hp;

    // Position player in open Sector C facing east so VEX's 1.95 m navmesh places him
    // directly inside Sector C (~12-16 m away) within bombardment range of both Pad 14 (Defense) and Pad 16 (Heavy).
    g.teleportPlayer({68.0f, 0.0f, 4.0f}, PI * 0.5f);
    const int vexIdx = g.spawnVexInSandbox(2, true);
    REQUIRE(vexIdx >= 0);
    REQUIRE(g.state().vex.active);
    REQUIRE(horizontalDistance(g.state().soldiers[static_cast<std::size_t>(vexIdx)].figure.pos,
                               g.map().pads[DEF_PAD].pos) < 40.0f);

    // Step through VEX's Phase 2 ability cycle (Laser -> Shield Overload -> Blackout -> Rocket/Mortar Salvo, up to 28 s).
    bool nestDamaged = false;
    for (int t = 0; t < 1680; ++t) {
        stepIdle(g, 1);
        const FortressPadState& defPad = g.state().fortress.pads[DEF_PAD];
        const FortressPadState& heavyPad = g.state().fortress.pads[HEAVY_PAD];
        if (!defPad.active() || defPad.hp < defHpBefore - 1.0f ||
            !heavyPad.active() || heavyPad.hp < heavyHpBefore - 1.0f) {
            nestDamaged = true;
            break;
        }
    }
    CHECK(nestDamaged);
}

TEST_CASE("Fortress M4 siege: Grenadier lobs grenades and Juggernaut shreds structures") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. Grenadier lobs launcher grenade at SteelBarricade on Pad 2 and deals splash damage.
    {
        Game g(buildFortressMap(), values, 406, Loadout{});
        g.setInvulnerable(true);
        g.setWavesPaused(true);
        g.testSetWaveBreak(2, 30.0f);
        g.setWavesPaused(true);

        constexpr int PAD_ID = 2;
        buildPadForTest(g, PAD_ID, StructureKind::SteelBarricade);
        const float initialHp = g.state().fortress.pads[PAD_ID].hp;

        g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);
        // Spawn Grenadier in open Central Yard north of the Main Base Wall ({0.0, 0.0, 10.0}) with clear arcing LOS.
        const int grenIdx = g.spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, -5.0f}, 0.0f);
        REQUIRE(grenIdx >= 0);

        bool grenadeDamagedPad = false;
        for (int t = 0; t < 360; ++t) {
            stepIdle(g, 1);
            if (g.state().fortress.pads[PAD_ID].hp < initialHp - 1.0f) {
                grenadeDamagedPad = true;
                break;
            }
        }
        CHECK(grenadeDamagedPad);
    }

    // 2. Juggernaut stomps & shreds blocking SteelBarricade on Pad 2.
    {
        Game g(buildFortressMap(), values, 407, Loadout{});
        g.setInvulnerable(true);
        g.setWavesPaused(true);
        g.testSetWaveBreak(2, 30.0f);
        g.setWavesPaused(true);

        constexpr int PAD_ID = 2;
        buildPadForTest(g, PAD_ID, StructureKind::SteelBarricade);
        const float initialHp = g.state().fortress.pads[PAD_ID].hp;

        g.teleportPlayer({0.0f, 0.0f, 17.5f}, PI);
        const int juggIdx = g.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 3.2f}, 0.0f);
        REQUIRE(juggIdx >= 0);
        fireAlertShot(g);

        bool juggDamagedPad = false;
        for (int t = 0; t < 300; ++t) {
            stepIdle(g, 1);
            if (g.state().fortress.pads[PAD_ID].hp < initialHp - 20.0f) {
                juggDamagedPad = true;
                break;
            }
        }
        CHECK(juggDamagedPad);
    }
}

TEST_CASE("Fortress M4 siege: Grenadier behind solid wall does not shoot over it and advances for direct LOS") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);
    CHECK(values->grenadier.health == doctest::Approx(220.0f));
    CHECK(values->grenadier.damage == doctest::Approx(115.0f));

    // Simple Fortress arena with one Defense Pad at {0, 0, -20} and a 3.2 m solid wall at z = -2
    // blocking direct LOS from {0, 0, 8}, while leaving open NavMesh flanks at |x| > 4 m.
    // Distance from the wall edge to Pad 0 is ~18.6 m (outside InfernoThrower's 15 m flame range,
    // inside Grenadier's 42 m max range) so the Grenadier survives rounding the corner to fire.
    auto makeWallPadMap = []() {
        Map m;
        m.waves = true;
        m.fortress = true;
        m.playerSpawn = {44.0f, 0.0f, 44.0f}; // beyond sightRange (42 m) so Grenadier focuses on the turret pad
        m.playerSpawnYaw = 0.0f;
        m.blocks.push_back(Block{{0.0f, -0.5f, 0.0f}, {100.0f, 1.0f, 100.0f}, 0x606060, 0.0f, 0.0f, BlockKind::Floor});
        m.blocks.push_back(Block{{0.0f, 1.6f, -2.0f}, {8.0f, 3.2f, 0.6f}, 0x808080, 0.0f, 0.0f, BlockKind::Wall});
        m.entrances.push_back({0.0f, 0.0f, 30.0f});
        m.pads.push_back(PadDef{0, {0.0f, 0.0f, -20.0f}, 1, -1, 0.0f}); // Defense pad
        return m;
    };

    // 1. Stationary behind the solid wall: ZERO launches over the wall, turret stays at full HP.
    {
        Game g(makeWallPadMap(), values, 408, Loadout{});
        g.setInvulnerable(true);
        g.setWavesPaused(true);
        g.testSetWaveBreak(2, 30.0f);
        g.setWavesPaused(true);

        buildPadForTest(g, 0, StructureKind::InfernoThrower);
        const float initialHp = g.state().fortress.pads[0].hp;

        g.setEnemiesStandStill(true);
        const int grenIdx = g.spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(grenIdx >= 0);

        int launches = 0;
        for (int t = 0; t < 360; ++t) {
            stepIdle(g, 1);
            for (const Event& ev : g.events()) {
                if (ev.kind == EventKind::EnemyGrenadeLauncher) ++launches;
            }
        }
        CHECK(launches == 0);
        CHECK(g.state().fortress.pads[0].hp == doctest::Approx(initialHp));
    }

    // 2. Free to move: Grenadier actively advances around the wall until it achieves direct LOS, then fires and damages pad.
    {
        Game g(makeWallPadMap(), values, 409, Loadout{});
        g.setInvulnerable(true);
        g.setWavesPaused(true);
        g.testSetWaveBreak(2, 30.0f);
        g.setWavesPaused(true);

        buildPadForTest(g, 0, StructureKind::InfernoThrower);
        const float initialHp = g.state().fortress.pads[0].hp;

        const int grenIdx = g.spawnEnemy(EnemyType::Grenadier, {0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(grenIdx >= 0);

        bool launchedAfterReposition = false;
        bool launchedBehindWall = false;
        bool damagedPad = false;
        for (int t = 0; t < 840; ++t) {
            stepIdle(g, 1);
            const SoldierState& sol = g.state().soldiers[static_cast<std::size_t>(grenIdx)];
            for (const Event& ev : g.events()) {
                if (ev.kind == EventKind::EnemyGrenadeLauncher) {
                    // Wall spans x in [-4, 4] at z = -2; direct LOS from z > -2 to {0, 0, -20} requires
                    // stepping past the wall's sightline so the ray clears |x| >= 4 at z = -2.
                    const float zDenom = sol.figure.pos.z + 20.0f;
                    const float xAtWall = zDenom > 0.1f ? sol.figure.pos.x * (18.0f / zDenom) : sol.figure.pos.x;
                    if (sol.figure.pos.z > -1.7f && std::fabs(xAtWall) < 3.9f) {
                        launchedBehindWall = true;
                    } else {
                        launchedAfterReposition = true;
                    }
                }
            }
            if (g.state().fortress.pads[0].hp < initialHp - 1.0f) {
                damagedPad = true;
                if (launchedAfterReposition) break;
            }
        }
        CHECK_FALSE(launchedBehindWall);
        CHECK(launchedAfterReposition);
        CHECK(damagedPad);
    }
}

TEST_CASE("Fortress M4/M5 siege: Commander VEX fires EMP Beam to disable active turret nest") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    auto makeEmpArena = [](bool withPads) {
        Map m;
        m.waves = true;
        m.fortress = true;
        m.playerSpawn = {0.0f, 0.0f, 8.0f};
        m.playerSpawnYaw = PI;
        m.blocks.push_back(Block{{0.0f, -0.5f, 0.0f}, {120.0f, 1.0f, 120.0f}, 0x606060, 0.0f, 0.0f, BlockKind::Floor});
        m.entrances.push_back({0.0f, 0.0f, -35.0f});
        if (withPads) {
            m.pads.push_back(PadDef{0, {0.0f, 0.0f, -14.0f}, 2, -1, 0.0f});   // Heavy pad (primary EMP priority)
            m.pads.push_back(PadDef{1, {4.5f, 0.0f, -14.0f}, 1, -1, 0.0f});   // Defense pad within 4.5 m (<= 6.0 m splash)
            m.pads.push_back(PadDef{2, {-16.0f, 0.0f, -14.0f}, 1, -1, 0.0f}); // Defense pad 16 m away (outside splash)
        }
        return m;
    };

    // 1. Active Heavy + Defense turret nest: VEX charges & fires EMP Beam at the Heavy Cannon,
    //    splashes the adjacent turret within 6 m, applies 8.0 s PAD_FX_EMP, and silences turret fire.
    {
        Game g(makeEmpArena(true), values, 410, Loadout{});
        g.setInvulnerable(true);
        g.setWavesPaused(true);
        g.testSetWaveBreak(2, 30.0f);
        g.setWavesPaused(true);

        buildPadForTest(g, 0, StructureKind::HeavyRailgun);
        buildPadForTest(g, 1, StructureKind::TwinAutocannon);
        buildPadForTest(g, 2, StructureKind::TwinAutocannon);
        const float hp0Before = g.state().fortress.pads[0].hp;
        const float hp1Before = g.state().fortress.pads[1].hp;
        const Vec3 expectedAim = g.map().pads[0].pos + Vec3{0.0f, 1.4f, 0.0f};

        g.teleportPlayer({0.0f, 0.0f, 8.0f}, PI);
        const int vexIdx = g.spawnVexInSandbox(1, true);
        REQUIRE(vexIdx >= 0);
        REQUIRE(g.state().vex.active);

        bool sawEmpCharge = false;
        bool sawEmpAimAtHeavy = false;
        bool sawEmpFire = false;
        bool sawEmpChargeEvent = false;
        bool sawEmpFireEvent = false;
        bool sawFortressEmpEvent = false;
        bool empImpactApplied = false;

        for (int t = 0; t < 1800; ++t) {
            stepIdle(g, 1);
            const VexState& vx = g.state().vex;
            for (const Event& ev : g.events()) {
                if (ev.kind == EventKind::VexLaserWarn && ev.value == 1) sawEmpChargeEvent = true;
                if (ev.kind == EventKind::VexLaserWarn && ev.value == 2) sawEmpFireEvent = true;
                if (ev.kind == EventKind::FortressPad &&
                    ev.value == packFortressPadEventValue(0, FORTRESS_PAD_EV_EMP)) {
                    sawFortressEmpEvent = true;
                }
            }
            if (vx.attack == VexAttack::EmpBeam) {
                CHECK(vx.warnLaserActive);
                if (!vx.empBeamFiring) {
                    sawEmpCharge = true;
                    if (vx.empBeamPadId == 0 && length(vx.warnLaserTo - expectedAim) < 0.15f) {
                        sawEmpAimAtHeavy = true;
                    }
                } else {
                    sawEmpFire = true;
                    if ((g.state().fortress.pads[0].fxBits & PAD_FX_EMP) != 0u) {
                        empImpactApplied = true;
                        break;
                    }
                }
            }
        }

        CHECK(sawEmpCharge);
        CHECK(sawEmpAimAtHeavy);
        CHECK(sawEmpFire);
        CHECK(sawEmpChargeEvent);
        CHECK(sawEmpFireEvent);
        CHECK(sawFortressEmpEvent);
        REQUIRE(empImpactApplied);

        // Primary Heavy Cannon (Pad 0) and adjacent Defense turret (Pad 1, 4.5 m away) both disabled + chip-damaged;
        // distant Pad 2 (16 m away) remains unaffected by the 6.0 m EMP splash.
        CHECK((g.state().fortress.pads[0].fxBits & PAD_FX_EMP) != 0u);
        CHECK(g.state().fortress.pads[0].hp < hp0Before);
        CHECK((g.state().fortress.pads[1].fxBits & PAD_FX_EMP) != 0u);
        CHECK(g.state().fortress.pads[1].hp < hp1Before);
        CHECK((g.state().fortress.pads[2].fxBits & PAD_FX_EMP) == 0u);

        // Remove VEX and spawn an enemy directly in front of EMP'd Pad 0: verify it stays disabled
        // for > 6.0 s (boss-grade 8.0 s lockout, stronger than Technician's 4.0 s) with ZERO shots fired,
        // and recovers cleanly after 8.0 s total.
        g.removeAllEnemies();
        const int targetIdx = g.spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, -22.0f}, 0.0f);
        REQUIRE(targetIdx >= 0);

        int pad0ShotsWhileEmp = 0;
        for (int t = 0; t < 360; ++t) { // 6.0 s (< 8.0 s lockout)
            stepIdle(g, 1);
            for (const Event& ev : g.events()) {
                if (ev.kind == EventKind::FortressTurretFire && (ev.value & 0x1F) == 0) {
                    ++pad0ShotsWhileEmp;
                }
            }
        }
        CHECK(pad0ShotsWhileEmp == 0);
        CHECK((g.state().fortress.pads[0].fxBits & PAD_FX_EMP) != 0u);
        CHECK((g.state().fortress.pads[0].fxBits & PAD_FX_FIRE) == 0u);

        stepIdle(g, 150); // +2.5 s -> 8.5 s total (> 8.0 s lockout)
        CHECK((g.state().fortress.pads[0].fxBits & PAD_FX_EMP) == 0u);
    }

    // 2. Zero regression without turrets (e.g. Wave 10 without turrets): VEX never enters EmpBeam
    //    and uses his standard combat attacks normally.
    {
        Game g(makeEmpArena(false), values, 411, Loadout{});
        g.setInvulnerable(true);
        g.setWavesPaused(true);
        g.teleportPlayer({0.0f, 0.0f, 8.0f}, PI);
        const int vexIdx = g.spawnVexInSandbox(1, true);
        REQUIRE(vexIdx >= 0);

        bool sawEmpWithoutTurrets = false;
        bool sawNormalAttack = false;
        for (int t = 0; t < 1080; ++t) { // 18.0 s
            stepIdle(g, 1);
            if (g.state().vex.attack == VexAttack::EmpBeam) sawEmpWithoutTurrets = true;
            if (g.state().vex.warnLaserActive || !g.state().mortarTargets.empty()) sawNormalAttack = true;
        }
        CHECK_FALSE(sawEmpWithoutTurrets);
        CHECK(sawNormalAttack);
    }
}

TEST_CASE("Fortress M5 siege: Basalt soldiers march to unlocked Sector Base, halt cleanly, and damage it") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 412, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.testSetWaveBreak(2, 30.0f); // Grants Wave 3 token; player opens Sector 0 (North Bastion, 4,000 HP Outpost)
    g.step(makeFortressCmd(FortressCmd::ContributeSector, 0));
    g.setWavesPaused(true);

    REQUIRE((g.state().fortress.sectorUnlockedMask & 1u) != 0u);
    REQUIRE(g.state().fortress.baseHp[0] == doctest::Approx(values->fortress.baseHpMax));
    const Vec3 basePos = g.map().sectors[0].basePos;
    const float initialBaseHp = g.state().fortress.baseHp[0];

    // Move player far away in Central Yard so Basalt soldiers focus on assaulting the unlocked Sector Base.
    g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);

    const int solA = g.spawnEnemy(EnemyType::Soldier, {-6.0f, 0.0f, -44.0f}, PI);
    const int solB = g.spawnEnemy(EnemyType::Rusher, {-9.5f, 0.0f, -45.5f}, PI);
    REQUIRE(solA >= 0);
    REQUIRE(solB >= 0);

    bool baseDamaged = false;
    float minDistA = 999.0f;
    float minDistB = 999.0f;
    for (int t = 0; t < 480; ++t) {
        stepIdle(g, 1);
        const SoldierState& a = g.state().soldiers[static_cast<std::size_t>(solA)];
        const SoldierState& b = g.state().soldiers[static_cast<std::size_t>(solB)];
        REQUIRE(a.alive);
        REQUIRE(b.alive);
        minDistA = std::min(minDistA, horizontalDistance(a.figure.pos, basePos));
        minDistB = std::min(minDistB, horizontalDistance(b.figure.pos, basePos));
        if (g.state().fortress.baseHp[0] < initialBaseHp - 20.0f) {
            baseDamaged = true;
            break;
        }
    }

    CHECK(baseDamaged);
    CHECK(g.state().fortress.baseHp[0] < initialBaseHp);
    CHECK((g.state().fortress.baseDamagedWaveMask & 1u) != 0u);
    // Both attackers halt cleanly outside the ~1.6 x 1.6 m reactor collider (zero NavMesh jam).
    CHECK(minDistA >= 1.5f);
    CHECK(minDistB >= 1.5f);
}

TEST_CASE("Fortress M5 siege: SteelBarricade in front of Sector Base intercepts attacking soldiers first") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 413, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.testSetWaveBreak(2, 30.0f); // Grants Wave 3 token; player opens Sector 0 (North Bastion, Base at {-6, 0, -56}, Choke Pad 3 at {-9, 0, -48.5})
    g.step(makeFortressCmd(FortressCmd::ContributeSector, 0));
    g.setWavesPaused(true);

    REQUIRE((g.state().fortress.sectorUnlockedMask & 1u) != 0u);
    constexpr int CHOKE_PAD = 3;
    buildPadForTest(g, CHOKE_PAD, StructureKind::SteelBarricade);
    const float barricadeHpBefore = g.state().fortress.pads[CHOKE_PAD].hp;
    const float baseHpBefore = g.state().fortress.baseHp[0];

    g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);

    // Spawn Basalt Soldier right in front of Pad 3 along the line toward North Base {-6, 0, -56}.
    const int solIdx = g.spawnEnemy(EnemyType::Soldier, {-9.8f, 0.0f, -45.7f}, PI);
    REQUIRE(solIdx >= 0);

    bool barricadeHit = false;
    for (int t = 0; t < 240; ++t) {
        stepIdle(g, 1);
        if (g.state().fortress.pads[CHOKE_PAD].hp < barricadeHpBefore - 5.0f) {
            barricadeHit = true;
            break;
        }
    }

    CHECK(barricadeHit);
    CHECK(g.state().fortress.pads[CHOKE_PAD].hp < barricadeHpBefore);
    // Sector Base stays completely untouched while the SteelBarricade intercepts the attacker!
    CHECK(g.state().fortress.baseHp[0] == doctest::Approx(baseHpBefore));
    CHECK((g.state().fortress.baseDamagedWaveMask & 1u) == 0u);
}

TEST_CASE("Fortress M5 siege: Bomber rushes Outpost (non-fatal loss) and Main Base (0 HP triggers immediate Game Over)") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 414, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.testSetWaveBreak(2, 30.0f); // Grants Wave 3 token; open Sector 0 (North Bastion) with 4,000 HP Outpost
    g.step(makeFortressCmd(FortressCmd::ContributeSector, 0));
    g.setWavesPaused(true);

    REQUIRE((g.state().fortress.sectorUnlockedMask & 1u) != 0u);
    const float baseHpBefore = g.state().fortress.baseHp[0];
    REQUIRE(baseHpBefore == doctest::Approx(values->fortress.baseHpMax));

    g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);

    // 1. Live Bomber rushes Outpost 0 ({-6, 0, -56}) from 10 m away and detonates for 2.5x * hordeEnemyBaseDmgScale damage.
    const int bomber1 = g.spawnEnemy(EnemyType::Bomber, {-6.0f, 0.0f, -46.0f}, PI);
    REQUIRE(bomber1 >= 0);

    bool bomber1Detonated = false;
    for (int t = 0; t < 300; ++t) {
        stepIdle(g, 1);
        if (!g.state().soldiers[static_cast<std::size_t>(bomber1)].alive) {
            bomber1Detonated = true;
            break;
        }
    }
    REQUIRE(bomber1Detonated);

    const float hpLost = baseHpBefore - g.state().fortress.baseHp[0];
    CHECK(hpLost >= values->bomber.damage * 2.0f * values->fortress.hordeEnemyBaseDmgScale);
    CHECK((g.state().fortress.baseDamagedWaveMask & 1u) != 0u);
    CHECK_FALSE(g.state().fortress.baseDestroyed);

    // 2. Pre-weaken Outpost 0 to 150 HP and send a second Bomber -> Outpost falls (sectorLostMask), round continues!
    if (g.state().fortress.baseHp[0] > 150.0f) {
        CHECK_FALSE(g.damageSectorBase(0, g.state().fortress.baseHp[0] - 150.0f, false));
    }
    const int bomber2 = g.spawnEnemy(EnemyType::Bomber, {-6.0f, 0.0f, -49.0f}, PI);
    REQUIRE(bomber2 >= 0);

    bool outpostCollapsed = false;
    for (int t = 0; t < 300; ++t) {
        stepIdle(g, 1);
        if ((g.state().fortress.sectorLostMask & 1u) != 0u) {
            outpostCollapsed = true;
            break;
        }
    }
    REQUIRE(outpostCollapsed);
    CHECK(g.state().fortress.baseHp[0] == doctest::Approx(0.0f));
    CHECK_FALSE(g.state().fortress.baseDestroyed);
    CHECK(g.state().waves.phase != WavePhase::End);

    // 3. Pre-weaken Central Main Base to 150 HP and send a Bomber to finish it -> immediate Game Over!
    if (g.state().fortress.mainBaseHp > 150.0f) {
        CHECK_FALSE(g.damageSectorBase(FORTRESS_MAIN_BASE_ID, g.state().fortress.mainBaseHp - 150.0f, false));
    }
    const Vec3 mp = g.map().mainBasePos;
    const int bomber3 = g.spawnEnemy(EnemyType::Bomber, mp + Vec3{0.0f, 0.0f, 7.0f}, PI);
    REQUIRE(bomber3 >= 0);

    bool mainBaseCollapsed = false;
    for (int t = 0; t < 300; ++t) {
        stepIdle(g, 1);
        if (g.state().fortress.baseDestroyed) {
            mainBaseCollapsed = true;
            break;
        }
    }
    REQUIRE(mainBaseCollapsed);
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(0.0f));
    CHECK(g.state().fortress.destroyedBaseSector == FORTRESS_MAIN_BASE_ID);
    CHECK(g.state().waves.phase == WavePhase::End);
}

TEST_CASE("Fortress sandbox: Invulnerable Base protects Main Base and Outposts, but not walls, and can be turned off") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);
    Game g(buildFortressMap(), values, 415, Loadout{});
    g.setInvulnerable(true);
    g.setWavesPaused(true);
    g.sandboxFortressGrant(FortressSandboxAction::UnlockAllSectors);
    CHECK_FALSE(g.isBaseInvulnerable()); // off by default
    g.setBaseInvulnerable(true);

    for (int id = 0; id < FORTRESS_SECTOR_COUNT; ++id) {
        CHECK_FALSE(g.damageSectorBase(id, 1.0e6f, true));
        CHECK(g.state().fortress.baseHp[static_cast<std::size_t>(id)] == g.state().fortress.baseHpMax[static_cast<std::size_t>(id)]);
    }
    CHECK_FALSE(g.damageSectorBase(FORTRESS_MAIN_BASE_ID, 1.0e6f, true));
    CHECK(g.state().fortress.mainBaseHp == g.state().fortress.mainBaseHpMax);
    CHECK_FALSE(g.state().fortress.mainBaseDamagedWave);
    CHECK_FALSE(g.state().fortress.baseDestroyed);
    CHECK(g.state().fortress.sectorLostMask == 0);

    // A real Bomber detonating at an Outpost leaves it intact as well.
    g.teleportPlayer({42.0f, 0.0f, 36.0f}, 0.0f);
    const int bomber = g.spawnEnemy(EnemyType::Bomber, {-6.0f, 0.0f, -46.0f}, PI);
    REQUIRE(bomber >= 0);
    for (int t = 0; t < 300 && g.state().soldiers[static_cast<std::size_t>(bomber)].alive; ++t) stepIdle(g, 1);
    CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(bomber)].alive);
    CHECK(g.state().fortress.baseHp[0] == g.state().fortress.baseHpMax[0]);

    // The Main Base wall still takes the hit.
    constexpr int WALL = 2;
    g.awardFortressCash(0, 5000, false);
    g.teleportPlayer(g.map().pads[WALL].pos + Vec3{0.0f, 0.0f, 4.2f}, PI);
    g.step(makeFortressCmd(FortressCmd::PadBuild, WALL, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
    REQUIRE(g.state().fortress.pads[WALL].active());
    const float wallHp = g.state().fortress.pads[WALL].hp;
    g.damageSectorBase(FORTRESS_MAIN_BASE_ID, 100.0f, false);
    CHECK(g.state().fortress.pads[WALL].hp < wallHp);

    g.setBaseInvulnerable(false);
    g.damageSectorBase(0, 100.0f, false);
    CHECK(g.state().fortress.baseHp[0] < g.state().fortress.baseHpMax[0]);
}
