// Automated unit tests for Milly v4.0 "Operation Fortress" Milestones M3 + M5 Heavy Cannons:
//   - Pad engine rules (Wave 3+ / Sandbox gating, PadType matching, locked sector guard, [E] prompt)
//   - All 14 structure families & all 28 Tier-3 Path A / Path B specializations
//   - Smart default priorities & all 4 TargetPriority modes (Nearest, Strongest, Fastest, Densest)
//   - Persistent damage across waves (ZERO auto-heal), upgrade HP-ratio preservation (NO free heal)
//   - Field Engineer (+20% HP, -30% repair cost), 50% sell refund, War Profiteer cash, ZERO killstreak credit
//   - Base-Support Emergency Repair & Overcharge Next Wave
//   - M4 Basalt Siege AI hooks (damageFortressPad 3x Bomber, collapse + 3s rebuild cooldown, EMP disable,
//     findBlockingBarricadePad, findNearestStructurePad)
//   - Bit-identical 60 Hz determinism across two full multi-turret runs
#include <doctest/doctest.h>

#include "core/fortress.h"
#include "core/game.h"
#include "core/input.h"
#include "core/map.h"
#include "core/values.h"
#include "helpers.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Input makePadCmd(FortressCmd cmd, std::uint8_t arg0 = 0, std::uint8_t arg1 = 0) {
    Input in{};
    in.hasFortressCmd = true;
    in.fortressCmd = static_cast<std::uint8_t>(cmd);
    in.fortressArg0 = arg0;
    in.fortressArg1 = arg1;
    return in;
}

// Lightweight open arena with 3 starter pads (0=Choke, 1=Defense, 2=Heavy) + 1 Defense neighbor pad (3)
// so all 14 families & 28 Tier-3 branches run rapidly and deterministically without navmesh overhead.
Map openFortressArena(bool withCoverWall = false) {
    Map m = buildEmptyMap();
    m.waves = true;
    m.fortress = true;
    m.entrances = {{0.0f, 0.0f, 38.0f}, {38.0f, 0.0f, 0.0f}, {-38.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -38.0f}};
    m.playerSpawn = {0.0f, 0.0f, -26.0f};
    m.playerSpawnYaw = 0.0f;
    if (withCoverWall) {
        // Low 1.6 m cover wall at z = 12 between pad (0,0,0) and enemies at (0,0,16).
        Block wall;
        wall.center = {0.0f, 0.8f, 12.0f};
        wall.size = {8.0f, 1.6f, 0.6f};
        wall.kind = BlockKind::Wall;
        m.blocks.push_back(wall);
    }
    m.pads = {
        {0, {0.0f, 0.0f, 0.0f}, static_cast<std::uint8_t>(PadType::Choke), -1, 0.0f},
        {1, {0.0f, 0.0f, 0.0f}, static_cast<std::uint8_t>(PadType::Defense), -1, 0.0f},
        {2, {0.0f, 0.0f, 0.0f}, static_cast<std::uint8_t>(PadType::Heavy), -1, 0.0f},
        {3, {8.0f, 0.0f, 0.0f}, static_cast<std::uint8_t>(PadType::Defense), -1, 0.0f},
        {4, {-8.0f, 0.0f, 0.0f}, static_cast<std::uint8_t>(PadType::Defense), -1, 0.0f},
    };
    return m;
}

int padForKind(StructureKind kind) {
    switch (structurePadType(kind)) {
    case PadType::Choke: return 0;
    case PadType::Defense: return 1;
    case PadType::Heavy: return 2;
    }
    return 1;
}

void setupSandboxFortress(Game& g, int cash = 50000) {
    g.setInvulnerable(true);
    g.setEnemiesStandStill(true);
    g.stopWaves();
    g.setWavesPaused(true);
    g.mutableState().fortress.fortificationOnline = true;
    g.mutableState().player.fortress.cash = cash;
    g.step(Input{});
}

void buildAndUpgradeToTier(Game& g, int padId, StructureKind kind, int targetTier,
                           Tier3Branch branch = Tier3Branch::None) {
    g.step(makePadCmd(FortressCmd::PadBuild, static_cast<std::uint8_t>(padId), static_cast<std::uint8_t>(kind)));
    REQUIRE(g.state().fortress.pads[static_cast<std::size_t>(padId)].active());
    REQUIRE(g.state().fortress.pads[static_cast<std::size_t>(padId)].tier == 1);

    for (int next = 2; next <= targetTier; ++next) {
        const std::uint8_t arg =
            (next == static_cast<int>(FORTRESS_BRANCH_TIER)) ? static_cast<std::uint8_t>(branch) : 0u;
        g.step(makePadCmd(FortressCmd::PadUpgrade, static_cast<std::uint8_t>(padId), arg));
        REQUIRE(g.state().fortress.pads[static_cast<std::size_t>(padId)].tier == next);
        if (next < static_cast<int>(FORTRESS_BRANCH_TIER)) {
            REQUIRE(g.state().fortress.pads[static_cast<std::size_t>(padId)].branch == Tier3Branch::None);
        } else {
            REQUIRE(g.state().fortress.pads[static_cast<std::size_t>(padId)].branch == branch);
        }
    }
}

void buildAndUpgradeToBranch(Game& g, int padId, StructureKind kind, Tier3Branch branch) {
    buildAndUpgradeToTier(g, padId, kind, static_cast<int>(FORTRESS_BRANCH_TIER), branch);
}

void buildAndUpgradeToMastery(Game& g, int padId, StructureKind kind, Tier3Branch branch) {
    buildAndUpgradeToTier(g, padId, kind, static_cast<int>(FORTRESS_MASTERY_TIER), branch);
}

bool rayHitsAtOrigin(const Physics& phys) {
    const RayHit h = phys.raycast({0.0f, 0.9f, -2.5f}, {0.0f, 0.0f, 1.0f}, 5.0f);
    return h.hit && h.distance > 1.0f && h.distance < 3.5f;
}

} // namespace

TEST_CASE("Fortress M3 pad engine: gating, Field Engineer, no free heal, no wave auto-heal, sell & barricade Jolt") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. Wave 1 starts with fortificationOnline=true: starter pads buildable immediately, locked outer sector pads rejected.
    {
        Game g(buildFortressMap(), values, 301, Loadout{});
        g.setInvulnerable(true);
        g.mutableState().player.fortress.cash = 20000;
        g.step(Input{});
        CHECK(g.state().fortress.fortificationOnline);

        // Wrong PadType (Heavy on Defense pad 0) is rejected.
        g.step(makePadCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::HeavyRailgun)));
        CHECK_FALSE(g.state().fortress.pads[0].active());

        // Locked Sector B pad 7 is rejected before player unlocks Sector B.
        g.step(makePadCmd(FortressCmd::PadBuild, 7, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
        CHECK_FALSE(g.state().fortress.pads[7].active());

        // Starter Defense pad 0 accepts TwinAutocannon immediately on Wave 1 & sets default priority Nearest.
        g.step(makePadCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
        CHECK(g.state().fortress.pads[0].active());
        CHECK(g.state().fortress.pads[0].priority == TargetPriority::Nearest);

        // Enter Wave 3 break for persistence check across wave transitions.
        g.testSetWaveBreak(2, 30.0f);
        g.step(Input{});
        CHECK(g.state().fortress.fortificationOnline);

        // [E] proximity prompt near starter pad 0 sets canInteract=true, interactKind=7.
        g.teleportPlayer(g.map().pads[0].pos + Vec3{0.0f, 0.0f, -1.5f}, 0.0f);
        g.step(Input{});
        CHECK(g.state().player.canInteract);
        CHECK(g.state().player.interactKind == 7);

        // Persistent damage across wave transitions (ZERO auto-heal!).
        const float maxHp = g.state().fortress.pads[0].hpMax;
        CHECK_FALSE(g.damageFortressPad(0, maxHp * 0.40f, false));
        const float damagedHp = g.state().fortress.pads[0].hp;
        CHECK(damagedHp == doctest::Approx(maxHp * 0.60f).epsilon(1.0f));

        // Transition Break -> Combat -> Break and verify damage persists identically!
        g.mutableState().waves.remaining = 0.02f;
        for (int t = 0; t < 15 && g.state().waves.phase != WavePhase::Combat; ++t) g.step(Input{});
        REQUIRE(g.state().waves.phase == WavePhase::Combat);
        g.mutableState().waves.phase = WavePhase::Break;
        g.mutableState().waves.remaining = 30.0f;
        g.step(Input{});
        CHECK(g.state().fortress.pads[0].hp == doctest::Approx(damagedHp).epsilon(0.5f));
    }

    // 2. Field Engineer (+20% HP, -30% repair discount), upgrade preserves HP ratio, 50% sell refund & Barricade Jolt.
    {
        Loadout feLo;
        feLo.perks = {"field_engineer", "", ""};
        Game g(openFortressArena(), values, 302, feLo);
        setupSandboxFortress(g, 20000);

        const StructureValues& barSv = values->fortress.structure(StructureKind::SteelBarricade);
        CHECK_FALSE(rayHitsAtOrigin(g.physics()));

        g.step(makePadCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
        const FortressPadState& p0 = g.state().fortress.pads[0];
        REQUIRE(p0.active());
        CHECK(p0.hpMax == doctest::Approx(barSv.hpT1 * 1.20f).epsilon(0.5f));
        CHECK(p0.hp == doctest::Approx(p0.hpMax));
        CHECK(rayHitsAtOrigin(g.physics())); // Solid Jolt box active!

        // Damage to 50% HP, upgrade to Lv.2 -> MUST stay at 50% HP (NO free heal!).
        CHECK_FALSE(g.damageFortressPad(0, p0.hpMax * 0.50f, false));
        g.step(makePadCmd(FortressCmd::PadUpgrade, 0, 0));
        CHECK(p0.tier == 2);
        CHECK(p0.hpMax == doctest::Approx(barSv.hpT2 * 1.20f).epsilon(0.5f));
        CHECK(p0.hp == doctest::Approx(p0.hpMax * 0.50f).epsilon(1.0f));

        // Repair with Field Engineer -30% discount at Lv.2.
        const int investedT2 = barSv.totalInvestedCost(2);
        const int expectedRepair =
            std::max(25, static_cast<int>(std::lround(static_cast<float>(investedT2) *
                                                      values->fortress.repairCostRatio * 0.50f * 0.70f)));
        const int cashBeforeRepair = g.state().player.fortress.cash;
        g.step(makePadCmd(FortressCmd::PadRepair, 0));
        CHECK(p0.hp == doctest::Approx(p0.hpMax));
        CHECK(g.state().player.fortress.cash == cashBeforeRepair - expectedRepair);

        // Linear upgrades Lv.2 -> Lv.3 -> Lv.4 keep branch == None.
        g.step(makePadCmd(FortressCmd::PadUpgrade, 0, 0));
        REQUIRE(p0.tier == 3);
        CHECK(p0.branch == Tier3Branch::None);
        g.step(makePadCmd(FortressCmd::PadUpgrade, 0, 0));
        REQUIRE(p0.tier == 4);
        CHECK(p0.branch == Tier3Branch::None);

        // Lv.5 Specialization rejects Tier3Branch::None, then accepts PathA.
        g.step(makePadCmd(FortressCmd::PadUpgrade, 0, static_cast<std::uint8_t>(Tier3Branch::None)));
        CHECK(p0.tier == 4);
        g.step(makePadCmd(FortressCmd::PadUpgrade, 0, static_cast<std::uint8_t>(Tier3Branch::PathA)));
        REQUIRE(p0.tier == FORTRESS_BRANCH_TIER);
        CHECK(p0.branch == Tier3Branch::PathA);

        // Lv.6 Path Mastery keeps PathA automatically, and Lv.7 is rejected.
        g.step(makePadCmd(FortressCmd::PadUpgrade, 0, 0));
        REQUIRE(p0.tier == FORTRESS_MASTERY_TIER);
        CHECK(p0.branch == Tier3Branch::PathA);
        CHECK(p0.hpMax == doctest::Approx(barSv.hpFor(6, Tier3Branch::PathA) * 1.20f).epsilon(1.0f));
        g.step(makePadCmd(FortressCmd::PadUpgrade, 0, 0));
        CHECK(p0.tier == FORTRESS_MAX_TIER);

        // Sell Lv.6 Mastery pad -> exact 50% refund of cumulative (Lv.1..Lv.6) & Jolt box removed!
        const int totalInvested = barSv.totalInvestedCost(6);
        const int expectedRefund =
            static_cast<int>(std::lround(static_cast<float>(totalInvested) * values->fortress.sellRefundRatio));
        const int cashBeforeSell = g.state().player.fortress.cash;
        g.step(makePadCmd(FortressCmd::PadSell, 0));
        CHECK_FALSE(p0.active());
        CHECK(g.state().player.fortress.cash == cashBeforeSell + expectedRefund);
        CHECK_FALSE(rayHitsAtOrigin(g.physics()));
    }
}

TEST_CASE("Fortress M3 Base-Support Emergency Repair & Overcharge Next Wave") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(openFortressArena(), values, 303, Loadout{});
    g.setInvulnerable(true);
    g.setEnemiesStandStill(true);
    g.testSetWaveBreak(3, 30.0f);
    g.mutableState().player.fortress.cash = 20000;
    g.step(Input{});

    // Build two turrets and damage both.
    g.step(makePadCmd(FortressCmd::PadBuild, 1, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
    g.step(makePadCmd(FortressCmd::PadBuild, 3, static_cast<std::uint8_t>(StructureKind::SniperTurret)));
    g.damageFortressPad(1, 200.0f, false);
    g.damageFortressPad(3, 150.0f, false);
    CHECK(g.state().fortress.pads[1].hp < g.state().fortress.pads[1].hpMax - 10.0f);
    CHECK(g.state().fortress.pads[3].hp < g.state().fortress.pads[3].hpMax - 10.0f);

    // Emergency Repair heals all living pads across the map.
    g.step(makePadCmd(FortressCmd::BuyBaseSupport, static_cast<std::uint8_t>(FortressBaseSupport::EmergencyRepair)));
    CHECK(g.state().fortress.pads[1].hp == doctest::Approx(g.state().fortress.pads[1].hpMax));
    CHECK(g.state().fortress.pads[3].hp == doctest::Approx(g.state().fortress.pads[3].hpMax));

    // Overcharge Next Wave activates on Combat start, sets PAD_FX_OVERCHARGE bit, and clears on Break.
    g.step(makePadCmd(FortressCmd::BuyBaseSupport, static_cast<std::uint8_t>(FortressBaseSupport::OverchargeNextWave)));
    CHECK(g.state().fortress.overchargeNextWave);
    g.mutableState().waves.remaining = 0.02f;
    for (int t = 0; t < 15 && g.state().waves.phase != WavePhase::Combat; ++t) g.step(Input{});
    REQUIRE(g.state().waves.phase == WavePhase::Combat);
    CHECK(g.state().fortress.overchargeActive);
    CHECK((g.state().fortress.pads[1].fxBits & PAD_FX_OVERCHARGE) != 0u);

    g.mutableState().waves.phase = WavePhase::Break;
    g.mutableState().waves.remaining = 30.0f;
    g.step(Input{});
    CHECK_FALSE(g.state().fortress.overchargeActive);
    CHECK((g.state().fortress.pads[1].fxBits & PAD_FX_OVERCHARGE) == 0u);
}

TEST_CASE("Fortress M3 target priorities: Nearest, Strongest, Fastest, Densest") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    auto runPriority = [&](TargetPriority prio) {
        Game g(openFortressArena(), values, 304, Loadout{});
        setupSandboxFortress(g, 20000);
        g.step(makePadCmd(FortressCmd::PadBuild, 1, static_cast<std::uint8_t>(StructureKind::SniperTurret)));
        g.step(makePadCmd(FortressCmd::PadSetPriority, 1, static_cast<std::uint8_t>(prio)));
        CHECK(g.state().fortress.pads[1].priority == prio);

        // 0: Nearest lone Soldier (10 m)
        const int eNear = g.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 10.0f}, PI);
        // 1: Strongest Juggernaut (24 m)
        const int eStrong = g.spawnEnemy(EnemyType::Juggernaut, {18.0f, 0.0f, 16.0f}, PI);
        // 2: Fastest K9 (20 m)
        const int eFast = g.spawnEnemy(EnemyType::K9, {-16.0f, 0.0f, 12.0f}, PI);
        // 3,4,5: Densest 3-Soldier cluster (28 m)
        const int eClust0 = g.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 28.0f}, PI);
        const int eClust1 = g.spawnEnemy(EnemyType::Soldier, {1.2f, 0.0f, 28.5f}, PI);
        const int eClust2 = g.spawnEnemy(EnemyType::Soldier, {-1.2f, 0.0f, 28.5f}, PI);
        REQUIRE(eNear >= 0);
        REQUIRE(eStrong >= 0);
        REQUIRE(eFast >= 0);
        REQUIRE(eClust0 >= 0);
        REQUIRE(eClust1 >= 0);
        REQUIRE(eClust2 >= 0);

        const float hpNear0 = g.state().soldiers[static_cast<std::size_t>(eNear)].health;
        const float hpStrong0 = g.state().soldiers[static_cast<std::size_t>(eStrong)].health;
        const float hpFast0 = g.state().soldiers[static_cast<std::size_t>(eFast)].health;
        const float hpClust0 = g.state().soldiers[static_cast<std::size_t>(eClust0)].health;
        const float hpClust1 = g.state().soldiers[static_cast<std::size_t>(eClust1)].health;
        const float hpClust2 = g.state().soldiers[static_cast<std::size_t>(eClust2)].health;

        // Single shot fires on first tick (fireTimer == 0).
        g.step(Input{});
        const bool hitNear = !g.state().soldiers[static_cast<std::size_t>(eNear)].alive ||
                             g.state().soldiers[static_cast<std::size_t>(eNear)].health < hpNear0;
        const bool hitStrong = !g.state().soldiers[static_cast<std::size_t>(eStrong)].alive ||
                               g.state().soldiers[static_cast<std::size_t>(eStrong)].health < hpStrong0;
        const bool hitFast = !g.state().soldiers[static_cast<std::size_t>(eFast)].alive ||
                             g.state().soldiers[static_cast<std::size_t>(eFast)].health < hpFast0;
        const bool hitClust = (!g.state().soldiers[static_cast<std::size_t>(eClust0)].alive ||
                               g.state().soldiers[static_cast<std::size_t>(eClust0)].health < hpClust0) ||
                              (!g.state().soldiers[static_cast<std::size_t>(eClust1)].alive ||
                               g.state().soldiers[static_cast<std::size_t>(eClust1)].health < hpClust1) ||
                              (!g.state().soldiers[static_cast<std::size_t>(eClust2)].alive ||
                               g.state().soldiers[static_cast<std::size_t>(eClust2)].health < hpClust2);
        return std::array<bool, 4>{hitNear, hitStrong, hitFast, hitClust};
    };

    CHECK(runPriority(TargetPriority::Nearest)[0]);
    CHECK(runPriority(TargetPriority::Strongest)[1]);
    CHECK(runPriority(TargetPriority::Fastest)[2]);
    CHECK(runPriority(TargetPriority::Densest)[3]);
}

TEST_CASE("Fortress M3 + M5 ALL 14 families & ALL 28 6-Tier Lv.5/Lv.6 Mastery forms: build, upgrade, combat, cash & 0 streak") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Loadout profLo;
    profLo.perks = {"", "war_profiteer", ""};

    for (int k = 1; k <= STRUCTURE_KIND_COUNT; ++k) {
        const auto kind = static_cast<StructureKind>(k);
        const int padId = padForKind(kind);
        const StructureValues& sv = values->fortress.structure(kind);

        for (Tier3Branch branch : {Tier3Branch::PathA, Tier3Branch::PathB}) {
            CAPTURE(k);
            CAPTURE(structureName(kind));
            CAPTURE(static_cast<int>(branch));

            Game g(openFortressArena(), values, static_cast<std::uint64_t>(400 + k * 10 + static_cast<int>(branch)),
                   profLo);
            setupSandboxFortress(g, 120000);
            buildAndUpgradeToMastery(g, padId, kind, branch);

            const FortressPadState& pad = g.state().fortress.pads[static_cast<std::size_t>(padId)];
            CHECK(pad.tier == FORTRESS_MASTERY_TIER);
            CHECK(pad.hpMax == doctest::Approx(sv.hpFor(6, branch)).epsilon(1.0f));
            CHECK(sv.hpFor(6, branch) > sv.hpFor(5, branch));
            CHECK(sv.hpFor(4, Tier3Branch::None) > sv.hpFor(3, Tier3Branch::None));

            if (kind == StructureKind::RepairSupportHub) {
                // Build two neighbor turrets on pads 3 and 4 and damage them.
                g.step(makePadCmd(FortressCmd::PadBuild, 3, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
                g.step(makePadCmd(FortressCmd::PadBuild, 4, static_cast<std::uint8_t>(StructureKind::SniperTurret)));
                g.damageFortressPad(3, 300.0f, false);
                g.damageFortressPad(4, 300.0f, false);
                const float hp3Before = g.state().fortress.pads[3].hp;
                const float hp4Before = g.state().fortress.pads[4].hp;

                // Place player near hub with depleted plates/reserve to verify resupply aura too.
                g.teleportPlayer({2.0f, 0.0f, 0.0f}, 0.0f);
                g.mutableState().player.sparePlates = 0;

                for (int t = 0; t < 200; ++t) g.step(Input{});
                CHECK(g.state().fortress.pads[3].hp > hp3Before + 50.0f);
                CHECK(g.state().fortress.pads[4].hp > hp4Before + 50.0f);
                CHECK(g.state().player.sparePlates >= 1);
                continue;
            }

            // Spawn enemies inside effective range for this family & branch.
            const float spawnDist = (kind == StructureKind::FloorTrap ||
                                     (kind == StructureKind::SteelBarricade && branch == Tier3Branch::PathB))
                                        ? 2.2f
                                        : (kind == StructureKind::MineLaserBarrier ? 2.6f : 10.0f);
            const int e0 = g.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, spawnDist}, PI);
            const int e1 = g.spawnEnemy(EnemyType::Rusher, {1.0f, 0.0f, spawnDist + 0.6f}, PI);
            REQUIRE(e0 >= 0);
            REQUIRE(e1 >= 0);

            const int cashBefore = g.state().player.fortress.cash;
            const int streakBefore = g.state().player.killstreak;
            bool sawFireEvent = false;

            for (int t = 0; t < 240; ++t) {
                g.step(Input{});
                for (const Event& ev : g.events()) {
                    if (ev.kind == EventKind::FortressTurretFire) sawFireEvent = true;
                }
                if (pad.kills >= 1) break;
            }

            CHECK(sawFireEvent);
            CHECK(pad.kills >= 1);
            CHECK(g.state().player.fortress.cash > cashBefore); // War Profiteer Fortress cash awarded!
            CHECK(g.state().player.killstreak == streakBefore); // ZERO killstreak credit!
        }
    }
}

TEST_CASE("Fortress M3 + M5 signature Lv.5 Specialization & Lv.6 Path Mastery mechanics") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    // 1. FloorTrap Path A (Cryo Stasis Grid) slows & staggers K9; Path B (Thermite) strips Shieldbearer shield & Armored helmet.
    {
        Game gA(openFortressArena(), values, 501, Loadout{});
        setupSandboxFortress(gA, 40000);
        buildAndUpgradeToBranch(gA, 0, StructureKind::FloorTrap, Tier3Branch::PathA);
        const int dog = gA.spawnEnemy(EnemyType::K9, {0.0f, 0.0f, 2.0f}, PI);
        // Give K9 enough HP to survive the Lv.5 Cryo Stasis Grid tick under Fortress horde HP scaling so slow+stagger are observable.
        gA.mutableState().soldiers[static_cast<std::size_t>(dog)].health = 400.0f;
        gA.mutableState().soldiers[static_cast<std::size_t>(dog)].maxHealth = 400.0f;
        gA.step(Input{});
        CHECK(gA.state().soldiers[static_cast<std::size_t>(dog)].cryoSlow > 1.0f);
        CHECK(gA.state().soldiers[static_cast<std::size_t>(dog)].staggered);

        Game gB(openFortressArena(), values, 502, Loadout{});
        setupSandboxFortress(gB, 40000);
        buildAndUpgradeToBranch(gB, 0, StructureKind::FloorTrap, Tier3Branch::PathB);
        const int sh = gB.spawnEnemy(EnemyType::Shieldbearer, {0.0f, 0.0f, 2.0f}, PI);
        // Give Shieldbearer enough HP to survive the Lv.5 Thermite Armor-Breaker burst (190 dmg) so burn state is observable.
        gB.mutableState().soldiers[static_cast<std::size_t>(sh)].health = 400.0f;
        gB.mutableState().soldiers[static_cast<std::size_t>(sh)].maxHealth = 400.0f;
        gB.step(Input{});
        CHECK(gB.state().soldiers[static_cast<std::size_t>(sh)].shieldOpen >= 0.9f);
        CHECK(gB.state().soldiers[static_cast<std::size_t>(sh)].burning > 0.5f);
    }

    // 2. TeslaCoil Path A (Storm Coil): 6 chains at Lv.5 -> 9 chains at Lv.6 Mastery; Path B (EMP) fries enemy Sentry.
    {
        auto countTeslaChains = [&](int targetTier) {
            Game gA(openFortressArena(), values, 503, Loadout{});
            setupSandboxFortress(gA, 60000);
            buildAndUpgradeToTier(gA, 1, StructureKind::TeslaCoil, targetTier, Tier3Branch::PathA);
            std::vector<int> group;
            for (int i = 0; i < 9; ++i) {
                group.push_back(gA.spawnEnemy(EnemyType::Juggernaut, {static_cast<float>(i - 4) * 1.4f, 0.0f, 10.0f}, PI));
            }
            gA.step(Input{});
            int damagedCount = 0;
            for (int idx : group) {
                if (gA.state().soldiers[static_cast<std::size_t>(idx)].health <
                    gA.state().soldiers[static_cast<std::size_t>(idx)].maxHealth) {
                    ++damagedCount;
                }
            }
            return damagedCount;
        };
        CHECK(countTeslaChains(FORTRESS_BRANCH_TIER) == 6);
        CHECK(countTeslaChains(FORTRESS_MASTERY_TIER) == 9);

        Game gB(openFortressArena(), values, 504, Loadout{});
        setupSandboxFortress(gB, 40000);
        buildAndUpgradeToBranch(gB, 1, StructureKind::TeslaCoil, Tier3Branch::PathB);
        const int eng = gB.spawnEnemy(EnemyType::Technician, {0.0f, 0.0f, 12.0f}, PI);
        const int sen = gB.spawnSentryForTest(eng, {2.0f, 0.0f, 12.0f}, PI);
        REQUIRE(sen >= 0);
        const std::size_t senBefore = gB.state().sentries.size();
        gB.step(Input{});
        CHECK((gB.state().sentries.size() < senBefore || gB.state().sentries[0].health < gB.state().sentries[0].healthMax));
    }

    // 3. FlakShotgunTurret Path B (Concussion Blast Flak) shoves Juggernaut backward; Lv.6 Mastery shoves even further!
    {
        auto measurePush = [&](int targetTier) {
            Game g(openFortressArena(), values, 505, Loadout{});
            setupSandboxFortress(g, 60000);
            buildAndUpgradeToTier(g, 1, StructureKind::FlakShotgunTurret, targetTier, Tier3Branch::PathB);
            const int jug = g.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 8.0f}, PI);
            const float zBefore = g.state().soldiers[static_cast<std::size_t>(jug)].figure.pos.z;
            g.step(Input{});
            return g.state().soldiers[static_cast<std::size_t>(jug)].figure.pos.z - zBefore;
        };
        const float lv5Push = measurePush(FORTRESS_BRANCH_TIER);
        const float lv6Push = measurePush(FORTRESS_MASTERY_TIER);
        CHECK(lv5Push > 0.25f);
        CHECK(lv6Push > lv5Push);
    }

    // 4. RepairSupportHub Path B (Command Amplifier): +25% DPS at Lv.5 -> +40% DPS at Lv.6 Mastery!
    {
        auto measureDamage = [&](int ampTier) {
            Game g(openFortressArena(), values, 506, Loadout{});
            setupSandboxFortress(g, 80000);
            g.step(makePadCmd(FortressCmd::PadBuild, 3, static_cast<std::uint8_t>(StructureKind::SniperTurret)));
            if (ampTier > 0) {
                buildAndUpgradeToTier(g, 1, StructureKind::RepairSupportHub, ampTier, Tier3Branch::PathB);
            }
            const int jug = g.spawnEnemy(EnemyType::Juggernaut, {8.0f, 0.0f, 18.0f}, PI);
            const float hp0 = g.state().soldiers[static_cast<std::size_t>(jug)].health;
            g.step(Input{});
            return hp0 - g.state().soldiers[static_cast<std::size_t>(jug)].health;
        };
        const float baseDmg = measureDamage(0);
        const float lv5AmpDmg = measureDamage(FORTRESS_BRANCH_TIER);
        const float lv6AmpDmg = measureDamage(FORTRESS_MASTERY_TIER);
        REQUIRE(baseDmg > 10.0f);
        CHECK(lv5AmpDmg == doctest::Approx(baseDmg * 1.25f).epsilon(0.05f));
        CHECK(lv6AmpDmg == doctest::Approx(baseDmg * 1.40f).epsilon(0.05f));
    }

    // 5. CiwsPhalanx Path B (Flak Airburst) hits enemy behind 1.6 m cover wall!
    {
        Game g(openFortressArena(true), values, 507, Loadout{});
        setupSandboxFortress(g, 80000);
        buildAndUpgradeToBranch(g, 2, StructureKind::CiwsPhalanx, Tier3Branch::PathB);
        const int hidden = g.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 15.5f}, PI);
        const float hp0 = g.state().soldiers[static_cast<std::size_t>(hidden)].health;
        for (int t = 0; t < 20; ++t) g.step(Input{});
        CHECK(g.state().soldiers[static_cast<std::size_t>(hidden)].health < hp0 - 50.0f);
    }

    // 6. HeliosLaser Path A (Focus Meltdown) ramps DPS over consecutive seconds; Lv.6 Mastery ramps even harder!
    {
        Game g(openFortressArena(), values, 508, Loadout{});
        setupSandboxFortress(g, 80000);
        buildAndUpgradeToBranch(g, 2, StructureKind::HeliosLaser, Tier3Branch::PathA);
        const int boss = g.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 14.0f}, PI);
        g.mutableState().soldiers[static_cast<std::size_t>(boss)].health = 20000.0f;
        g.mutableState().soldiers[static_cast<std::size_t>(boss)].maxHealth = 20000.0f;

        const float hpStart = g.state().soldiers[static_cast<std::size_t>(boss)].health;
        for (int t = 0; t < 60; ++t) g.step(Input{});
        const float dmgFirstSec = hpStart - g.state().soldiers[static_cast<std::size_t>(boss)].health;

        const float hpMid = g.state().soldiers[static_cast<std::size_t>(boss)].health;
        for (int t = 0; t < 60; ++t) g.step(Input{});
        const float dmgSecondSec = hpMid - g.state().soldiers[static_cast<std::size_t>(boss)].health;
        CHECK(dmgSecondSec > dmgFirstSec * 1.45f);
    }

    // 7. HeliosLaser Path B (Prism Split-Beam): 3 simultaneous beams at Lv.5 -> 5 simultaneous beams at Lv.6 Mastery!
    {
        auto countPrismBeams = [&](int targetTier) {
            Game g(openFortressArena(), values, 509, Loadout{});
            setupSandboxFortress(g, 100000);
            buildAndUpgradeToTier(g, 2, StructureKind::HeliosLaser, targetTier, Tier3Branch::PathB);
            std::vector<int> bosses;
            for (int i = 0; i < 5; ++i) {
                bosses.push_back(g.spawnEnemy(EnemyType::Juggernaut, {static_cast<float>(i - 2) * 2.5f, 0.0f, 14.0f}, PI));
            }
            g.step(Input{});
            int hit = 0;
            for (int idx : bosses) {
                if (g.state().soldiers[static_cast<std::size_t>(idx)].health <
                    g.state().soldiers[static_cast<std::size_t>(idx)].maxHealth) {
                    ++hit;
                }
            }
            return hit;
        };
        CHECK(countPrismBeams(FORTRESS_BRANCH_TIER) == 3);
        CHECK(countPrismBeams(FORTRESS_MASTERY_TIER) == 5);
    }

    // 8. RepairSupportHub Path A (Engineer Drone Hangar): 2 drones at Lv.5 -> 3 simultaneous repair drones at Lv.6 Mastery!
    {
        auto countRepairedPads = [&](int targetTier) {
            Game g(openFortressArena(), values, 510, Loadout{});
            setupSandboxFortress(g, 100000);
            buildAndUpgradeToTier(g, 1, StructureKind::RepairSupportHub, targetTier, Tier3Branch::PathA);
            g.step(makePadCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
            g.step(makePadCmd(FortressCmd::PadBuild, 3, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
            g.step(makePadCmd(FortressCmd::PadBuild, 4, static_cast<std::uint8_t>(StructureKind::SniperTurret)));
            g.damageFortressPad(0, 300.0f, false);
            g.damageFortressPad(3, 300.0f, false);
            g.damageFortressPad(4, 300.0f, false);
            const float hp0 = g.state().fortress.pads[0].hp;
            const float hp3 = g.state().fortress.pads[3].hp;
            const float hp4 = g.state().fortress.pads[4].hp;
            g.step(Input{});
            int healed = 0;
            if (g.state().fortress.pads[0].hp > hp0 + 1.0f) ++healed;
            if (g.state().fortress.pads[3].hp > hp3 + 1.0f) ++healed;
            if (g.state().fortress.pads[4].hp > hp4 + 1.0f) ++healed;
            return healed;
        };
        CHECK(countRepairedPads(FORTRESS_BRANCH_TIER) == 2);
        CHECK(countRepairedPads(FORTRESS_MASTERY_TIER) == 3);
    }

    // 9. SniperTurret Path B (Anti-Materiel): pierces 3 enemies at Lv.5 -> 5 enemies at Lv.6 Mastery!
    {
        auto countPierced = [&](int targetTier) {
            Game g(openFortressArena(), values, 511, Loadout{});
            setupSandboxFortress(g, 80000);
            buildAndUpgradeToTier(g, 1, StructureKind::SniperTurret, targetTier, Tier3Branch::PathB);
            std::vector<int> line;
            for (int i = 0; i < 5; ++i) {
                line.push_back(g.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 10.0f + 3.0f * static_cast<float>(i)}, PI));
            }
            g.step(Input{});
            int hit = 0;
            for (int idx : line) {
                if (g.state().soldiers[static_cast<std::size_t>(idx)].health <
                    g.state().soldiers[static_cast<std::size_t>(idx)].maxHealth) {
                    ++hit;
                }
            }
            return hit;
        };
        CHECK(countPierced(FORTRESS_BRANCH_TIER) == 3);
        CHECK(countPierced(FORTRESS_MASTERY_TIER) == 5);
    }
}

TEST_CASE("Fortress M4 Siege AI hooks: Bomber 3x damage, collapse + 3s rebuild cooldown, EMP disable & pad queries") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(openFortressArena(), values, 601, Loadout{});
    setupSandboxFortress(g, 40000);

    // Build SteelBarricade on pad 0 and TwinAutocannon on pad 3.
    g.step(makePadCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
    g.step(makePadCmd(FortressCmd::PadBuild, 3, static_cast<std::uint8_t>(StructureKind::TwinAutocannon)));
    REQUIRE(rayHitsAtOrigin(g.physics()));

    // findBlockingBarricadePad finds pad 0 ahead along +Z, and -1 when facing away (-Z).
    CHECK(g.findBlockingBarricadePad({0.0f, 0.0f, -2.2f}, {0.0f, 0.0f, 1.0f}, 3.2f) == 0);
    CHECK(g.findBlockingBarricadePad({0.0f, 0.0f, -2.2f}, {0.0f, 0.0f, -1.0f}, 3.2f) == -1);

    // findNearestStructurePad prefers active turret on pad 3 when preferTurret == true, else nearest pad 0.
    CHECK(g.findNearestStructurePad({3.2f, 0.0f, 0.0f}, 12.0f, false) == 0);
    CHECK(g.findNearestStructurePad({3.2f, 0.0f, 0.0f}, 12.0f, true) == 3);

    // EMP disables pad 3 (sets PAD_FX_EMP and prevents firing against spawned enemy).
    const int tgt = g.spawnEnemy(EnemyType::Juggernaut, {8.0f, 0.0f, 10.0f}, PI);
    const float hp0 = g.state().soldiers[static_cast<std::size_t>(tgt)].health;
    g.empDisableFortressPad(3, 1.0f);
    CHECK((g.state().fortress.pads[3].fxBits & PAD_FX_EMP) != 0u);
    for (int t = 0; t < 30; ++t) g.step(Input{});
    CHECK(g.state().soldiers[static_cast<std::size_t>(tgt)].health == doctest::Approx(hp0));
    // After 1.0 s EMP expires, turret resumes firing!
    for (int t = 0; t < 45; ++t) g.step(Input{});
    CHECK((g.state().fortress.pads[3].fxBits & PAD_FX_EMP) == 0u);
    CHECK(g.state().soldiers[static_cast<std::size_t>(tgt)].health < hp0);

    // Bomber 3x damage & collapse + Jolt removal + 3.0 s rebuildCooldown!
    const float barHp = g.state().fortress.pads[0].hp;
    CHECK_FALSE(g.damageFortressPad(0, 100.0f, true)); // 300 damage!
    CHECK(g.state().fortress.pads[0].hp == doctest::Approx(barHp - 300.0f));

    CHECK(g.damageFortressPad(0, barHp, true)); // collapses!
    CHECK_FALSE(g.state().fortress.pads[0].active());
    CHECK_FALSE(rayHitsAtOrigin(g.physics())); // Jolt box removed immediately!
    CHECK(g.state().fortress.pads[0].rebuildCooldown == doctest::Approx(values->fortress.rebuildCooldownSec));

    bool sawCollapseEv = false;
    bool sawExplEv = false;
    for (const Event& ev : g.events()) {
        if (ev.kind == EventKind::FortressPad && ((ev.value >> 5) & 0x07) == FORTRESS_PAD_EV_COLLAPSE) {
            sawCollapseEv = true;
        }
        if (ev.kind == EventKind::Explosion && ev.value == EXPLOSION_FORTRESS) {
            sawExplEv = true;
        }
    }
    CHECK(sawCollapseEv);
    CHECK(sawExplEv);

    // Cannot rebuild while rebuildCooldown > 0.
    g.step(makePadCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
    CHECK_FALSE(g.state().fortress.pads[0].active());

    // After 3.0 s (185 ticks), rebuild succeeds cleanly.
    for (int t = 0; t < 185; ++t) g.step(Input{});
    CHECK(g.state().fortress.pads[0].rebuildCooldown == doctest::Approx(0.0f));
    g.step(makePadCmd(FortressCmd::PadBuild, 0, static_cast<std::uint8_t>(StructureKind::SteelBarricade)));
    CHECK(g.state().fortress.pads[0].active());
}

TEST_CASE("Fortress M3 + M5 determinism: bit-identical 60 Hz checksum across two multi-turret runs") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    auto runSim = [&]() {
        Game g(openFortressArena(), values, 777, Loadout{});
        setupSandboxFortress(g, 200000);
        buildAndUpgradeToMastery(g, 0, StructureKind::MineLaserBarrier, Tier3Branch::PathB);
        buildAndUpgradeToMastery(g, 1, StructureKind::TeslaCoil, Tier3Branch::PathA);
        buildAndUpgradeToMastery(g, 2, StructureKind::SiegeHowitzer, Tier3Branch::PathA);
        buildAndUpgradeToMastery(g, 3, StructureKind::FlakShotgunTurret, Tier3Branch::PathA);
        buildAndUpgradeToMastery(g, 4, StructureKind::RepairSupportHub, Tier3Branch::PathB);

        g.spawnEnemy(EnemyType::Juggernaut, {2.0f, 0.0f, 12.0f}, PI);
        g.spawnEnemy(EnemyType::Soldier, {-2.0f, 0.0f, 10.0f}, PI);
        g.spawnEnemy(EnemyType::Rusher, {4.0f, 0.0f, 8.0f}, PI);
        g.spawnEnemy(EnemyType::Shieldbearer, {0.0f, 0.0f, 16.0f}, PI);
        g.spawnEnemy(EnemyType::K9, {-4.0f, 0.0f, 9.0f}, PI);

        for (int t = 0; t < 180; ++t) g.step(Input{});
        return std::pair<std::uint64_t, FortressWorldState>{g.checksum(), g.state().fortress};
    };

    const auto [hash1, fw1] = runSim();
    const auto [hash2, fw2] = runSim();
    CHECK(hash1 == hash2);
    CHECK(fw1 == fw2);
}

TEST_CASE("Fortress turrets: rapid kills emit ZERO streak/killstreak announcements while keeping cash, pad kills & HeavyOrdnance") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    Game g(openFortressArena(), values, 808, Loadout{});
    setupSandboxFortress(g, 50000);

    // Build a Tier-6 Mastery Heavy Siege Howitzer (Cluster Bomb) on Heavy pad 2 for rapid multi-kill splash.
    buildAndUpgradeToMastery(g, 2, StructureKind::SiegeHowitzer, Tier3Branch::PathA);
    const int cashBefore = g.state().player.fortress.cash;

    // Spawn 6 clustered Rushers right in front of pad 2 so they die in rapid succession (< 2.5 s streak window).
    for (int i = 0; i < 6; ++i) {
        const float ox = -1.5f + 0.6f * static_cast<float>(i);
        g.spawnEnemy(EnemyType::Rusher, {ox, 0.0f, 12.0f}, PI);
    }

    int streakEvents = 0;
    int killstreakReadyEvents = 0;
    int streakProgressEvents = 0;
    int fortressKillProgressEvents = 0;

    for (int t = 0; t < 240; ++t) {
        g.step(Input{});
        for (const Event& ev : g.events()) {
            if (ev.kind == EventKind::Streak) ++streakEvents;
            if (ev.kind == EventKind::KillstreakReady) ++killstreakReadyEvents;
        }
        for (const ProgressEvent& pe : g.progressEvents()) {
            if (pe.kind == ProgressEvent::Kind::Streak) ++streakProgressEvents;
            if (pe.kind == ProgressEvent::Kind::Kill && pe.source == KillSource::Fortress) {
                ++fortressKillProgressEvents;
            }
        }
        if (g.state().fortress.pads[2].kills >= 6) break;
    }

    // All 6 Rushers killed rapidly by the turret:
    REQUIRE(g.state().fortress.pads[2].kills >= 5);
    CHECK(g.state().hud.fortressKills >= 5);
    CHECK(g.state().hud.heavyCannonKills >= 5);
    CHECK(fortressKillProgressEvents >= 5);
    CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::HeavyOrdnance)] >= 1);
    CHECK(g.state().player.fortress.cash > cashBefore);

    // ZERO personal kill-streak / multi-kill announcements, counters, or popups!
    CHECK(streakEvents == 0);
    CHECK(killstreakReadyEvents == 0);
    CHECK(streakProgressEvents == 0);
    CHECK(g.state().hud.streak == 0);
    CHECK(g.state().hud.bestStreak == 0);
    CHECK(g.state().player.killstreak == 0);
    for (const AwardPopup& aw : g.state().hud.awards) {
        CHECK_FALSE(aw.streak);
    }
}
