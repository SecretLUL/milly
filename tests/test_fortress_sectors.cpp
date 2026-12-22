// Automated unit tests for Milly v4.0 "Operation Fortress" Milestone M2:
//   - Industrial map expansion: 4 outer sectors (A/B safe, C/D high-risk with Basalt breach airlocks)
//   - All 23 verified fixed fortification build pads (3 starter + 20 sector: 8 Choke, 10 Defense, 5 Heavy)
//   - Initial locked state: Jolt gate & back-passage boxes present, NavMesh FLAG_SECTOR_0..3 excluded
//   - Automatic wave-based sector unlocks (Waves 3, 8, 13, 18) + defendable 4,000 HP Sector Bases
//   - Strict 0-DMG Flawless Defense Bonus (+$150), +12% inter-wave regen, no cash repair, Base destroyed Game Over
//   - Dynamic Jolt removal + NavMesh unlock in < 1 ms without navmesh rebuild & Sandbox UnlockAllSectors
#include <doctest/doctest.h>

#include "client/coop_client.h"
#include "core/coop_server.h"
#include "core/fortress.h"
#include "core/game.h"
#include "core/input.h"
#include "core/map.h"
#include "core/navigation.h"
#include "core/net.h"
#include "core/values.h"
#include "core/world.h"
#include "helpers.h"

#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <thread>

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

// Raycasts straight across a gate block's center perpendicular to its thin axis.
bool gateBlocksRaycast(const Physics& phys, const Block& gate) {
    const bool alongX = gate.size.x >= gate.size.z;
    const Vec3 dir = alongX ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 origin = gate.center - dir * 1.5f;
    const RayHit hit = phys.raycast(origin, dir, 3.0f);
    return hit.hit && hit.distance > 0.5f && hit.distance < 2.5f;
}

} // namespace

TEST_CASE("Fortress M2 map: 4 outer sectors, Basalt breaches C/D, and all 23 build pads") {
    const Map map = buildFortressMap();
    CHECK(map.waves);
    CHECK(map.entrances.size() == 4);
    CHECK(map.barrels.size() == 14);
    REQUIRE(map.sectors.size() == FORTRESS_SECTOR_COUNT);
    REQUIRE(map.pads.size() == FORTRESS_PAD_COUNT);

    // Central Yard Main Command Base active from Wave 1.
    CHECK(map.hasMainBase);
    CHECK(map.mainBasePos.x == doctest::Approx(0.0f));
    CHECK(map.mainBasePos.z == doctest::Approx(10.0f));

    // Safe sectors A (North) & B (West); High-Risk C (East) & D (South); milestone choice waves [3, 7, 11, 15].
    CHECK(map.sectors[0].id == 0);
    CHECK(map.sectors[0].unlockWave == 3);
    CHECK_FALSE(map.sectors[0].hasBreach);
    CHECK(map.sectors[0].containsXZ(map.sectors[0].basePos));

    CHECK(map.sectors[1].id == 1);
    CHECK(map.sectors[1].unlockWave == 7);
    CHECK_FALSE(map.sectors[1].hasBreach);
    CHECK(map.sectors[1].containsXZ(map.sectors[1].basePos));

    CHECK(map.sectors[2].id == 2);
    CHECK(map.sectors[2].unlockWave == 11);
    CHECK(map.sectors[2].hasBreach);
    CHECK(map.sectors[2].breachSpawn.x == doctest::Approx(95.0f));
    CHECK(map.sectors[2].breachSpawn.z == doctest::Approx(1.0f));
    CHECK(map.sectors[2].containsXZ(map.sectors[2].breachSpawn));
    CHECK(map.sectors[2].containsXZ(map.sectors[2].basePos));

    CHECK(map.sectors[3].id == 3);
    CHECK(map.sectors[3].unlockWave == 15);
    CHECK(map.sectors[3].hasBreach);
    CHECK(map.sectors[3].breachSpawn.x == doctest::Approx(29.0f));
    CHECK(map.sectors[3].breachSpawn.z == doctest::Approx(80.0f));
    CHECK(map.sectors[3].containsXZ(map.sectors[3].breachSpawn));
    CHECK(map.sectors[3].containsXZ(map.sectors[3].basePos));

    // Verify all 4 Sector Base positions are well clear of every Build Pad (>= 3.5 m).
    for (int s = 0; s < FORTRESS_SECTOR_COUNT; ++s) {
        const Vec3 bp = map.sectors[static_cast<std::size_t>(s)].basePos;
        for (const PadDef& pad : map.pads) {
            if (std::fabs(pad.pos.y - bp.y) < 1.8f) {
                CHECK(horizontalDistance(bp, pad.pos) >= 3.5f);
            }
        }
    }

    // Verify all 23 build pads: sequential IDs, exact type & sector distribution, inside bounds.
    int typeCounts[3] = {0, 0, 0};
    int sectorCounts[5] = {0, 0, 0, 0, 0}; // index 0 = Central (-1), 1..4 = Sectors 0..3
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        const PadDef& pad = map.pads[static_cast<std::size_t>(i)];
        CHECK(pad.padId == static_cast<std::uint8_t>(i));
        REQUIRE(pad.padType <= 2);
        ++typeCounts[pad.padType];
        REQUIRE(pad.sectorId >= -1);
        REQUIRE(pad.sectorId < FORTRESS_SECTOR_COUNT);
        ++sectorCounts[pad.sectorId + 1];
        if (pad.sectorId >= 0) {
            CHECK(map.sectors[static_cast<std::size_t>(pad.sectorId)].containsXZ(pad.pos));
        }
    }
    CHECK(typeCounts[0] == 8);  // Choke
    CHECK(typeCounts[1] == 10); // Defense
    CHECK(typeCounts[2] == 5);  // Heavy
    CHECK(sectorCounts[0] == 3); // Central Yard starter
    CHECK(sectorCounts[1] == 4); // Sector A
    CHECK(sectorCounts[2] == 5); // Sector B
    CHECK(sectorCounts[3] == 5); // Sector C
    CHECK(sectorCounts[4] == 6); // Sector D
}

TEST_CASE("Fortress M2 Main Base + non-fatal Outposts + player-chosen sector unlocks (3, 7, 11, 15), regen & flawless bonus") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 42, Loadout{});
    g.setInvulnerable(true);

    const Navigation* nav = g.navigation();
    REQUIRE(nav != nullptr);
    REQUIRE(nav->ready());

    // 1. Wave 1: Main Base active (6,000 HP) with solid Jolt collider; all 4 outer sectors locked; 0 tokens -> ContributeSector rejected.
    CHECK(g.state().fortress.fortificationOnline);
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(values->fortress.mainBaseHpMax));
    CHECK(g.state().fortress.mainBaseHpMax == doctest::Approx(values->fortress.mainBaseHpMax));
    CHECK(g.findNearestSectorBase(g.map().mainBasePos, 20.0f) == FORTRESS_MAIN_BASE_ID);
    {
        const Vec3 mp = g.map().mainBasePos;
        const RayHit hit = g.physics().raycast(mp + Vec3{0.0f, 1.2f, 3.0f}, {0.0f, 0.0f, -1.0f}, 6.0f);
        CHECK(hit.hit);
        CHECK(hit.distance > 1.2f);
        CHECK(hit.distance < 3.0f);
    }
    CHECK(g.state().fortress.sectorUnlockedMask == 0u);
    CHECK(g.state().fortress.sectorUnlockTokens == 0u);
    CHECK(nav->unlockedSectors() == 0u);
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        const SectorDef& sec = g.map().sectors[static_cast<std::size_t>(i)];
        CHECK(gateBlocksRaycast(g.physics(), sec.gateBlock));
        CHECK(gateBlocksRaycast(g.physics(), sec.backGateBlock));
        CHECK(g.state().fortress.baseHp[static_cast<std::size_t>(i)] == doctest::Approx(0.0f));
    }
    const int cashStart = g.state().player.fortress.cash;
    CHECK(cashStart == values->fortress.startCash);
    g.awardFortressCash(0, 5000, false);
    g.step(makeFortressCmd(FortressCmd::ContributeSector, 0));
    CHECK(g.state().fortress.sectorUnlockedMask == 0u);
    CHECK(g.state().player.fortress.cash == cashStart + 5000);

    // 2. Completing Wave 2 -> Wave 3 Break grants 1 Sector Unlock Token; player chooses ANY sector (pick East = Sector 2 first!).
    g.startWave(2);
    g.step(Input{});
    CHECK(g.state().waves.phase == WavePhase::Combat);
    CHECK(g.state().fortress.sectorUnlockTokens == 0u);
    g.removeAllEnemies();
    g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK(g.state().fortress.sectorUnlockedMask == 0u); // Player decides!
    CHECK(g.state().fortress.sectorUnlockTokens == 1u);

    // Spend token on Sector 2 (East Artillery Deck) -> opens gate + activates 4,000 HP Outpost at zero cash cost!
    const int cashBeforeUnlock = g.state().player.fortress.cash;
    g.step(makeFortressCmd(FortressCmd::ContributeSector, 2));
    CHECK(g.state().player.fortress.cash == cashBeforeUnlock);
    CHECK(g.state().fortress.sectorUnlockTokens == 0u);
    CHECK(g.state().fortress.sectorUnlockedMask == (1u << 2));
    CHECK(nav->unlockedSectors() == (1u << 2));
    CHECK_FALSE(gateBlocksRaycast(g.physics(), g.map().sectors[2].gateBlock));
    CHECK_FALSE(gateBlocksRaycast(g.physics(), g.map().sectors[2].backGateBlock));
    CHECK(g.state().fortress.baseHp[2] == doctest::Approx(values->fortress.baseHpMax));
    CHECK(g.state().fortress.baseHpMax[2] == doctest::Approx(values->fortress.baseHpMax));
    CHECK(g.findNearestSectorBase(g.map().sectors[2].basePos, 20.0f) == 2);
    {
        const Vec3 bp = g.map().sectors[2].basePos;
        const RayHit hit = g.physics().raycast(bp + Vec3{0.0f, 1.2f, 3.0f}, {0.0f, 0.0f, -1.0f}, 6.0f);
        CHECK(hit.hit);
        CHECK(hit.distance > 1.5f);
        CHECK(hit.distance < 3.0f);
    }
    // Other sectors remain locked until player receives & spends further tokens.
    CHECK(gateBlocksRaycast(g.physics(), g.map().sectors[0].gateBlock));
    CHECK(gateBlocksRaycast(g.physics(), g.map().sectors[1].gateBlock));
    CHECK(gateBlocksRaycast(g.physics(), g.map().sectors[3].gateBlock));

    // 3. Wave 3 Combat with ZERO damage to Main Base + Outpost 2 -> Flawless Defense Bonus (+$150 x 2 bases)!
    g.startWave(3);
    g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    CHECK(g.state().fortress.baseDamagedWaveMask == 0u);
    CHECK_FALSE(g.state().fortress.mainBaseDamagedWave);
    const int cashBeforeFlawless = g.state().player.fortress.cash;
    const int expectedWave3Clear = values->fortress.waveClearBase + 3 * values->fortress.waveClearPerWave;
    g.removeAllEnemies();
    g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK(g.state().player.fortress.cash == cashBeforeFlawless + expectedWave3Clear + 2 * values->fortress.baseFlawlessBonus);

    // 4. Wave 4 Combat: Outpost 2 + Main Base take damage -> STRICT $0 Flawless Bonus, NO cash EmergencyRepair, +12% regen!
    g.startWave(4);
    g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    CHECK_FALSE(g.damageSectorBase(2, 1000.0f, false)); // Outpost 2: 4000 -> 3000 HP
    CHECK_FALSE(g.damageSectorBase(FORTRESS_MAIN_BASE_ID, 1200.0f, false)); // Main Base: 6000 -> 4800 HP
    CHECK(g.state().fortress.baseHp[2] == doctest::Approx(3000.0f));
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(4800.0f));
    CHECK((g.state().fortress.baseDamagedWaveMask & (1u << 2)) != 0u);
    CHECK(g.state().fortress.mainBaseDamagedWave);

    const int cashBeforeDamagedClear = g.state().player.fortress.cash;
    const int expectedWave4Clear = values->fortress.waveClearBase + 4 * values->fortress.waveClearPerWave;
    g.removeAllEnemies();
    g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK(g.state().player.fortress.cash == cashBeforeDamagedClear + expectedWave4Clear);
    const float expectedOutpostAfterRegen = 3000.0f + values->fortress.baseHpMax * values->fortress.baseWaveRegenFraction;
    const float expectedMainAfterRegen = 4800.0f + values->fortress.mainBaseHpMax * values->fortress.baseWaveRegenFraction;
    CHECK(g.state().fortress.baseHp[2] == doctest::Approx(expectedOutpostAfterRegen).epsilon(1.0f));
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(expectedMainAfterRegen).epsilon(1.0f));

    // Manual EmergencyRepair shop item must NOT repair Sector Outposts or Main Base!
    const int cashBeforeShopRepair = g.state().player.fortress.cash;
    g.step(makeFortressCmd(FortressCmd::BuyBaseSupport,
                           static_cast<std::uint8_t>(FortressBaseSupport::EmergencyRepair)));
    CHECK(g.state().fortress.baseHp[2] == doctest::Approx(expectedOutpostAfterRegen).epsilon(1.0f));
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(expectedMainAfterRegen).epsilon(1.0f));
    CHECK(g.state().player.fortress.cash == cashBeforeShopRepair);

    // 5. Wave 7, 11, 15 milestones grant 1 token each; player opens remaining sectors (0, 1, 3) in chosen order (incl. via [E] at gate)!
    g.testSetWaveBreak(6, 30.0f);  // nextWave == 7 -> +1 token
    CHECK(g.state().fortress.sectorUnlockTokens == 1u);
    // Open Sector 0 (North) via in-world [E] interaction right at its closed gate!
    g.teleportPlayer(g.map().sectors[0].gatePromptPos, PI);
    g.step(Input{});
    CHECK(g.state().player.canInteract);
    CHECK(g.state().player.interactKind == 7);
    g.step(Input{BTN_PLATE, 0.0f, 0.0f});
    CHECK((g.state().fortress.sectorUnlockedMask & 1u) != 0u);
    CHECK(g.state().fortress.sectorUnlockTokens == 0u);

    g.testSetWaveBreak(10, 30.0f); // nextWave == 11 -> +1 token
    CHECK(g.state().fortress.sectorUnlockTokens == 1u);
    g.step(makeFortressCmd(FortressCmd::ContributeSector, 1));
    CHECK((g.state().fortress.sectorUnlockedMask & (1u << 1)) != 0u);

    g.testSetWaveBreak(14, 30.0f); // nextWave == 15 -> +1 token
    CHECK(g.state().fortress.sectorUnlockTokens == 1u);
    g.step(makeFortressCmd(FortressCmd::ContributeSector, 3));
    CHECK(g.state().fortress.sectorUnlockedMask == 0x0Fu);

    // 6. Outpost destruction is NON-FATAL: collapses all turrets in that sector & disables its pads, while the round continues!
    g.awardFortressCash(0, 5000, false);
    g.step(makeFortressCmd(FortressCmd::PadBuild, 14, static_cast<std::uint8_t>(StructureKind::TwinAutocannon))); // Pad 14 is in Sector 2
    REQUIRE(g.state().fortress.pads[14].active());

    g.startWave(15);
    g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    CHECK(g.damageSectorBase(2, 10000.0f, false)); // Outpost 2 falls!
    CHECK(g.state().fortress.baseHp[2] == doctest::Approx(0.0f));
    CHECK((g.state().fortress.sectorLostMask & (1u << 2)) != 0u);
    CHECK_FALSE(g.state().fortress.pads[14].active()); // Turret on lost sector collapsed!
    CHECK_FALSE(g.state().fortress.baseDestroyed);     // Round DOES NOT END!
    CHECK(g.state().waves.phase == WavePhase::Combat);

    // Building on a lost sector's pad is permanently blocked!
    g.step(makeFortressCmd(FortressCmd::PadBuild, 14, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
    CHECK_FALSE(g.state().fortress.pads[14].active());

    // 7. Destroying the CENTRAL MAIN BASE (FORTRESS_MAIN_BASE_ID = 4) ends the round immediately!
    const float mainBeforeBomber = g.state().fortress.mainBaseHp;
    CHECK_FALSE(g.damageSectorBase(FORTRESS_MAIN_BASE_ID, 400.0f, true)); // Bomber 2.5x = 1000 dmg
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(mainBeforeBomber - 1000.0f));
    CHECK_FALSE(g.state().fortress.baseDestroyed);

    CHECK(g.damageSectorBase(FORTRESS_MAIN_BASE_ID, 10000.0f, false)); // Main Base destroyed!
    CHECK(g.state().fortress.mainBaseHp == doctest::Approx(0.0f));
    CHECK(g.state().fortress.baseDestroyed);
    CHECK(g.state().fortress.destroyedBaseSector == FORTRESS_MAIN_BASE_ID);
    CHECK(g.state().waves.phase == WavePhase::End);
}

TEST_CASE("Fortress M2 sectors: Sandbox UnlockAllSectors opens all 4 decks, Sector Bases & C/D breaches on NavMesh (< 1 ms toggle)") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(buildFortressMap(), values, 99, Loadout{});
    g.setWavesPaused(true); // Sandbox

    // Closed gates have NO [E] cash pay prompt anymore (automatic wave unlocks).
    g.teleportPlayer(g.map().sectors[0].gatePromptPos, PI);
    g.step(Input{});
    CHECK_FALSE(g.state().player.canInteract);

    // Sandbox UnlockAllSectors unlocks all 4 sectors, removes all Jolt gate boxes, activates all 4 Sector Bases,
    // and connects Breach C & D spawns.
    g.sandboxFortressGrant(FortressSandboxAction::UnlockAllSectors, 0);
    const Navigation* nav = g.navigation();
    REQUIRE(nav != nullptr);
    CHECK(g.state().fortress.sectorUnlockedMask == 0x0Fu);
    CHECK(nav->unlockedSectors() == 0x0Fu);

    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        const SectorDef& sec = g.map().sectors[static_cast<std::size_t>(i)];
        CAPTURE(i);
        CHECK_FALSE(gateBlocksRaycast(g.physics(), sec.gateBlock));
        CHECK_FALSE(gateBlocksRaycast(g.physics(), sec.backGateBlock));
        CHECK(g.state().fortress.baseHp[static_cast<std::size_t>(i)] == doctest::Approx(values->fortress.baseHpMax));
        // Every Sector Base is cleanly reachable on the NavMesh (0-collision placement verified!).
        const std::vector<Vec3> pathBase = nav->findPath(g.map().playerSpawn, sec.basePos);
        REQUIRE_FALSE(pathBase.empty());
        CHECK(horizontalDistance(pathBase.back(), sec.basePos) < 2.0f);
    }

    // All elevated decks and both High-Risk Basalt Breach spawns C & D are smoothly reachable on the NavMesh.
    const Vec3 checkpoints[] = {
        {-6.0f, 2.4f, -64.5f},  // Sector A Bastion Heavy Deck
        {-80.0f, 1.2f, -18.0f}, // Sector B Command Heavy Deck
        {79.0f, 2.4f, -15.0f},  // Sector C Artillery Heavy Deck
        {95.0f, 0.0f, 1.0f},    // Sector C Basalt Breach Airlock Spawn
        {22.0f, 2.4f, 62.5f},   // Sector D Fortress West Heavy Pad
        {36.0f, 2.4f, 62.5f},   // Sector D Fortress East Heavy Pad
        {29.0f, 0.0f, 80.0f},   // Sector D Basalt Breach Airlock Spawn
    };
    for (const Vec3& target : checkpoints) {
        CAPTURE(target.x);
        CAPTURE(target.y);
        CAPTURE(target.z);
        const std::vector<Vec3> path = nav->findPath(g.map().playerSpawn, target);
        REQUIRE_FALSE(path.empty());
        CHECK(path.back().y == doctest::Approx(target.y).epsilon(0.15));
    }

    // Verify NavMesh sector toggle itself is strictly < 1 ms (no navmesh rebuild).
    Navigation navTiming;
    REQUIRE(navTiming.build(g.map()));
    navTiming.removeIslands(g.map().playerSpawn);
    const auto nt0 = std::chrono::steady_clock::now();
    navTiming.setUnlockedSectors(0x0Fu);
    const auto nt1 = std::chrono::steady_clock::now();
    const double navToggleMs = std::chrono::duration<double, std::milli>(nt1 - nt0).count();
    CHECK(navToggleMs < 1.0);
}

TEST_CASE("Fortress M2 Game Over freeze: Solo freezes player, enemies, turrets, and events after Main Base destroyed") {
    Values v = *loadTestValues();
    v.waves.spawnInterval = 120.0f;
    const auto values = std::make_shared<const Values>(v);

    Game g(buildFortressMap(), values, 314, Loadout{});
    g.startWave(3);
    g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    REQUIRE(g.state().fortress.mainBaseHp == doctest::Approx(values->fortress.mainBaseHpMax));

    // Build an active TwinAutocannon on starter Pad 0 and place an enemy within its firing range.
    g.awardFortressCash(0, 5000, false);
    g.step(makeFortressCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
    REQUIRE(g.state().fortress.pads[0].active());

    const Vec3 basePos = g.map().mainBasePos;
    const int enemyIdx = g.spawnEnemy(EnemyType::Soldier, basePos + Vec3{4.0f, 0.0f, 2.5f}, PI);
    REQUIRE(enemyIdx >= 0);

    // Destroy Central Main Base while player is still alive -> immediate WavePhase::End.
    REQUIRE(g.damageSectorBase(FORTRESS_MAIN_BASE_ID, 10000.0f, false));
    REQUIRE(g.state().waves.phase == WavePhase::End);
    REQUIRE(g.state().fortress.baseDestroyed);
    REQUIRE(g.state().fortress.destroyedBaseSector == FORTRESS_MAIN_BASE_ID);
    REQUIRE_FALSE(g.state().player.dead);

    const Vec3 pPosEnd = g.state().player.pos;
    const float pHpEnd = g.state().player.health;
    const int pAmmoEnd = g.state().weapon.ammo;
    const Vec3 ePosEnd = g.state().soldiers[static_cast<std::size_t>(enemyIdx)].figure.pos;
    const float eHpEnd = g.state().soldiers[static_cast<std::size_t>(enemyIdx)].health;
    const std::uint16_t turretKillsEnd = g.state().fortress.pads[0].kills;
    const float turretYawEnd = g.state().fortress.pads[0].yaw;

    for (int t = 0; t < 60; ++t) {
        g.step(Input{BTN_FORWARD | BTN_FIRE, 0.0f, 0.0f});
        CHECK(g.events().empty());
        CHECK(g.progressEvents().empty());
    }
    CHECK(g.state().waves.phase == WavePhase::End);
    CHECK(g.state().fortress.baseDestroyed);
    CHECK(g.state().fortress.destroyedBaseSector == FORTRESS_MAIN_BASE_ID);
    CHECK(g.state().player.pos.x == doctest::Approx(pPosEnd.x));
    CHECK(g.state().player.pos.z == doctest::Approx(pPosEnd.z));
    CHECK(g.state().player.health == doctest::Approx(pHpEnd));
    CHECK(g.state().weapon.ammo == pAmmoEnd);
    CHECK(g.state().soldiers[static_cast<std::size_t>(enemyIdx)].figure.pos.x == doctest::Approx(ePosEnd.x));
    CHECK(g.state().soldiers[static_cast<std::size_t>(enemyIdx)].figure.pos.z == doctest::Approx(ePosEnd.z));
    CHECK(g.state().soldiers[static_cast<std::size_t>(enemyIdx)].health == doctest::Approx(eHpEnd));
    CHECK(g.state().fortress.pads[0].kills == turretKillsEnd);
    CHECK(g.state().fortress.pads[0].yaw == doctest::Approx(turretYawEnd));
}

TEST_CASE("Fortress M2 Game Over freeze: CoopServer + CoopClient publishes baseDestroyed + WavePhase::End and freezes gameplay") {
    Values v = *loadTestValues();
    v.waves.startEnemies = 1;
    v.waves.enemiesPerWave = 0;
    v.waves.spawnInterval = 120.0f;
    const auto values = std::make_shared<const Values>(v);

    CoopServer server(values, false);
    constexpr std::uint16_t TEST_PORT = 27989;
    std::string err;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &err), err);

    CoopClient client;
    REQUIRE(client.connect("127.0.0.1", TEST_PORT, "SoloBaseFail", Loadout{}, {}, false, true));

    double simTime = 0.0;
    auto pump = [&](World* world, int steps) {
        for (int i = 0; i < steps; ++i) {
            server.step();
            simTime += TICK_DURATION;
            client.updateNetwork(world, simTime);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };

    for (int i = 0; i < 120 && client.phase() != CoopClient::Phase::Lobby; ++i) {
        pump(nullptr, 1);
    }
    REQUIRE(client.phase() == CoopClient::Phase::Lobby);

    client.startRound();
    for (int i = 0; i < 120 && client.phase() != CoopClient::Phase::InGame; ++i) {
        pump(nullptr, 1);
    }
    REQUIRE(client.phase() == CoopClient::Phase::InGame);
    REQUIRE(server.game() != nullptr);

    World world(Scene::Fortress, client.roundSeed(), values, Loadout{});
    world.game()->enableCoop(true);
    for (int i = 0; i < 60 && !client.applyFirstSnapshotImmediately(world); ++i) {
        pump(&world, 1);
    }
    REQUIRE(world.state().game.waves.phase != WavePhase::End);

    // Start Wave 3 on the server, set low Main Base HP,
    // and place a Rusher right next to the Central Main Base reactor so live server AI destroys it!
    Game* srvGame = const_cast<Game*>(server.game());
    srvGame->startWave(3);
    srvGame->mutableState().fortress.mainBaseHp = 25.0f;
    const Vec3 bp = srvGame->map().mainBasePos;
    const int rusherIdx = srvGame->spawnEnemy(EnemyType::Rusher, bp + Vec3{0.0f, 0.0f, 2.3f}, PI);
    REQUIRE(rusherIdx >= 0);

    bool sawBaseDestroyedEvent = false;
    bool sawRoundOverEvent = false;
    for (int i = 0; i < 240; ++i) {
        server.step();
        simTime += TICK_DURATION;
        client.updateNetwork(&world, simTime);
        client.stepInGame(world, Input{});
        for (const Event& ev : world.events()) {
            if (ev.kind == EventKind::FortressSector &&
                (ev.value & 0xF0) == FORTRESS_SEC_EV_BASE_DESTROYED && (ev.value & 0x0F) == FORTRESS_MAIN_BASE_ID) {
                sawBaseDestroyedEvent = true;
            }
            if (ev.kind == EventKind::RoundOver) {
                sawRoundOverEvent = true;
            }
        }
        if (world.state().game.waves.phase == WavePhase::End && world.state().game.fortress.baseDestroyed &&
            sawBaseDestroyedEvent && sawRoundOverEvent) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    CHECK(world.state().game.waves.phase == WavePhase::End);
    CHECK(world.state().game.fortress.baseDestroyed);
    CHECK(world.state().game.fortress.destroyedBaseSector == FORTRESS_MAIN_BASE_ID);
    CHECK_FALSE(world.state().game.player.dead);
    CHECK(sawBaseDestroyedEvent);
    CHECK(sawRoundOverEvent);

    // Once Main Base is destroyed, subsequent movement/fire inputs must keep player, enemies, and events 100% frozen!
    const Vec3 frozenPos = world.state().game.player.pos;
    const int frozenAmmo = world.state().game.weapon.ammo;
    const Vec3 frozenEnemyPos = srvGame->state().soldiers[static_cast<std::size_t>(rusherIdx)].figure.pos;
    for (int i = 0; i < 30; ++i) {
        server.step();
        simTime += TICK_DURATION;
        client.updateNetwork(&world, simTime);
        client.stepInGame(world, Input{BTN_FORWARD | BTN_FIRE, 0.0f, 0.0f});
        CHECK(world.events().empty());
        CHECK(world.game()->progressEvents().empty());
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(world.state().game.waves.phase == WavePhase::End);
    CHECK(world.state().game.fortress.baseDestroyed);
    CHECK(world.state().game.fortress.destroyedBaseSector == FORTRESS_MAIN_BASE_ID);
    CHECK(world.state().game.player.pos.x == doctest::Approx(frozenPos.x));
    CHECK(world.state().game.player.pos.z == doctest::Approx(frozenPos.z));
    CHECK(world.state().game.weapon.ammo == frozenAmmo);
    CHECK(srvGame->state().soldiers[static_cast<std::size_t>(rusherIdx)].figure.pos.x == doctest::Approx(frozenEnemyPos.x));
    CHECK(srvGame->state().soldiers[static_cast<std::size_t>(rusherIdx)].figure.pos.z == doctest::Approx(frozenEnemyPos.z));

    client.disconnect();
    server.stop();
}
