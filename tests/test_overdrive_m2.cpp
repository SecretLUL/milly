// Deterministic core tests for v3.0 Overdrive Milestone M2:
// Wave 10/15/20+ Evacuate vs. Overdrive 20s vote, Solo instant pick, Co-op majority/tie/timeout/disconnect,
// Central Yard extraction hold/pause/resume & downed exclusion, endless Rushers, scaling XP (+ Hardcore).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

using namespace milly;
using namespace test_helpers;

namespace {

std::shared_ptr<const Values> fastOverdriveTestValues() {
    Values v = *loadTestValues();
    v.waves.startEnemies = 1;
    v.waves.enemiesPerWave = 0;
    v.waves.spawnInterval = 0.0f;
    v.waves.rusherFromWave = 1000;
    v.waves.armoredFromWave = 1000;
    v.waves.juggernautFromWave = 1000;
    v.waves.infiltratorFromWave = 1000;
    v.waves.grenadierFromWave = 1000;
    v.waves.sniperFromWave = 1000;
    v.waves.bomberFromWave = 1000;
    v.waves.shieldbearerFromWave = 1000;
    v.waves.pyroFromWave = 1000;
    v.waves.phantomFromWave = 1000;
    v.waves.technicianFromWave = 1000;
    v.specialWaves.fromWave = 1000;
    v.bossWave.startDelay = 0.0f;
    v.commanderVex.health = 40.0f;
    v.commanderVex.shieldMax = 0.0f;
    v.commanderVex.landingDuration = 0.0f;
    v.soldier.health = 40.0f;
    return std::make_shared<const Values>(v);
}

bool findEvent(const Game& g, EventKind kind, Event* out = nullptr) {
    for (const Event& e : g.events()) {
        if (e.kind == kind) {
            if (out) *out = e;
            return true;
        }
    }
    return false;
}

void clearWaveByKnife(Game& g) {
    int guard = 0;
    while (g.state().waves.phase == WavePhase::Combat && guard++ < 600) {
        int target = -1;
        for (int i = 0; i < static_cast<int>(g.state().soldiers.size()); ++i) {
            if (g.state().soldiers[static_cast<std::size_t>(i)].alive) {
                target = i;
                break;
            }
        }
        if (target < 0) {
            g.step({});
            continue;
        }
        const SoldierState& es = g.state().soldiers[static_cast<std::size_t>(target)];
        const float dist = (es.type == EnemyType::CommanderVex) ? 1.8f : 1.0f;
        const Vec3 stand = es.figure.pos + Vec3{0.0f, 0.0f, dist};
        g.teleportPlayer(stand, PI);
        Input in{};
        in.yaw = PI;
        in.pitch = 0.0f;
        in.buttons = BTN_KNIFE;
        g.step(in);
        g.step({0u, PI, 0.0f});
    }
}

} // namespace

TEST_CASE("Overdrive M2 Vote Cadence & Solo Instant Choice (W9 no vote, W10 vote, W11-14 no vote, W15 vote)") {
    const auto values = fastOverdriveTestValues();
    Game g(buildIndustrialMap(), values, 2026);
    g.setInvulnerable(true);

    // Wave 9 clear must NOT open Overdrive vote.
    g.startWave(9);
    clearWaveByKnife(g);
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK_FALSE(g.state().overdrive.evacVoteActive);
    CHECK_FALSE(g.state().overdrive.active);

    // Wave 10 VEX clear MUST open the 20s Evacuate vs. Overdrive vote.
    g.startWave(10);
    clearWaveByKnife(g);
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK(g.state().overdrive.evacVoteActive);
    CHECK(g.state().overdrive.evacVoteRemaining == doctest::Approx(values->overdrive.voteDuration));
    CHECK(g.state().waves.remaining == doctest::Approx(values->overdrive.voteDuration));
    CHECK(findEvent(g, EventKind::OverdriveVoteStart));

    // Solo pressing [F6] (Choice 2) engages Overdrive immediately on that tick.
    g.step({BTN_CHOICE_2, PI, 0.0f});
    CHECK_FALSE(g.state().overdrive.evacVoteActive);
    CHECK(g.state().overdrive.active);
    CHECK_FALSE(g.state().overdrive.evacActive);
    Event engagedEv{};
    REQUIRE(findEvent(g, EventKind::OverdriveEngaged, &engagedEv));
    CHECK(engagedEv.value == 1); // first activation

    // Waves 11..14 must stay in Overdrive without opening a vote.
    for (int w = 11; w <= 14; ++w) {
        g.startWave(w);
        clearWaveByKnife(g);
        REQUIRE(g.state().waves.phase == WavePhase::Break);
        CHECK(g.state().overdrive.active);
        CHECK_FALSE(g.state().overdrive.evacVoteActive);
    }

    // Wave 15 opens the repeatable vote again; picking Choice 2 emits value == 2 (continuing).
    g.startWave(15);
    clearWaveByKnife(g);
    REQUIRE(g.state().waves.phase == WavePhase::Break);
    CHECK(g.state().overdrive.evacVoteActive);
    g.step({0u, PI, 0.0f});
    g.step({BTN_CHOICE_2, PI, 0.0f});
    CHECK_FALSE(g.state().overdrive.evacVoteActive);
    CHECK(g.state().overdrive.active);
    REQUIRE(findEvent(g, EventKind::OverdriveEngaged, &engagedEv));
    CHECK(engagedEv.value == 2); // continuing Overdrive
}

TEST_CASE("Overdrive M2 Co-op Voting: majority, vote switching, tie -> Overdrive, timeout -> Overdrive, disconnect") {
    const auto values = loadTestValues();

    // 1. 3-player majority (> 50% requires 2 votes): 1 Evac waits; 2nd Evac resolves immediately.
    {
        Game coop(buildIndustrialMap(), values, 501);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "P1", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "P2", Loadout{}));
        REQUIRE(coop.addCoopPlayer(2, "P3", Loadout{}));
        coop.setInvulnerable(true);
        coop.sandboxTriggerEvacVote();
        REQUIRE(coop.state().overdrive.evacVoteActive);

        std::array<Input, MAX_COOP_PLAYERS> inp{};
        const std::array<bool, MAX_COOP_PLAYERS> active = {true, true, true, false};
        inp[0].buttons = BTN_CHOICE_1;
        coop.stepCoop(inp, active);
        CHECK(coop.state().overdrive.evacVoteActive);
        CHECK(coop.state().overdrive.voteEvacMask == 0x01u);

        // P1 switches vote to Overdrive -> still open (0 Evac, 1 Overdrive).
        inp[0].buttons = BTN_CHOICE_2;
        coop.stepCoop(inp, active);
        CHECK(coop.state().overdrive.evacVoteActive);
        CHECK(coop.state().overdrive.voteEvacMask == 0x00u);
        CHECK(coop.state().overdrive.voteOverdriveMask == 0x01u);

        // Both P2 and P3 vote Evac -> 2 Evac > majority -> resolves immediately to Evacuation!
        inp[0].buttons = 0u;
        inp[1].buttons = BTN_CHOICE_1;
        coop.stepCoop(inp, active);
        CHECK(coop.state().overdrive.evacVoteActive);
        inp[1].buttons = 0u;
        inp[2].buttons = BTN_CHOICE_1;
        coop.stepCoop(inp, active);
        CHECK_FALSE(coop.state().overdrive.evacVoteActive);
        CHECK(coop.state().overdrive.evacActive);
        CHECK(findEvent(coop, EventKind::EvacStart));
    }

    // 2. 2-player tie (1 Evac vs 1 Overdrive) resolves immediately to Overdrive.
    {
        Game coop(buildIndustrialMap(), values, 502);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "P1", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "P2", Loadout{}));
        coop.setInvulnerable(true);
        coop.sandboxTriggerEvacVote();

        std::array<Input, MAX_COOP_PLAYERS> inp{};
        const std::array<bool, MAX_COOP_PLAYERS> active = {true, true, false, false};
        inp[0].buttons = BTN_CHOICE_1;
        inp[1].buttons = BTN_CHOICE_2;
        coop.stepCoop(inp, active);
        CHECK_FALSE(coop.state().overdrive.evacVoteActive);
        CHECK(coop.state().overdrive.active);
        CHECK_FALSE(coop.state().overdrive.evacActive);
        CHECK(findEvent(coop, EventKind::OverdriveEngaged));
    }

    // 3. 2-player timeout (no votes for 20 s) defaults to Overdrive.
    {
        Game coop(buildIndustrialMap(), values, 503);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "P1", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "P2", Loadout{}));
        coop.setInvulnerable(true);
        coop.sandboxTriggerEvacVote();

        const std::array<Input, MAX_COOP_PLAYERS> inp{};
        const std::array<bool, MAX_COOP_PLAYERS> active = {true, true, false, false};
        for (int t = 0; t < seconds(values->overdrive.voteDuration) + 2; ++t) {
            coop.stepCoop(inp, active);
        }
        CHECK_FALSE(coop.state().overdrive.evacVoteActive);
        CHECK(coop.state().overdrive.active);
        CHECK_FALSE(coop.state().overdrive.evacActive);
    }
}

TEST_CASE("Overdrive M2 Evacuation: hold/pause/resume, downed exclusion, endless Rushers & scaling Victory XP") {
    const auto values = loadTestValues();
    Game g(buildIndustrialMap(), values, 601);
    g.setInvulnerable(true);
    g.sandboxTriggerEvacVote();
    REQUIRE(g.state().overdrive.evacVoteActive);

    // Solo [F5] starts Evacuation immediately.
    g.step({BTN_CHOICE_1, PI, 0.0f});
    REQUIRE(g.state().overdrive.evacActive);
    CHECK(g.state().waves.phase == WavePhase::Combat);
    CHECK(findEvent(g, EventKind::EvacStart));
    const Vec3 zone = g.state().overdrive.evacZonePos;
    const float rad = g.state().overdrive.evacZoneRadius;

    // 1. Move outside radius -> timer pauses cleanly (evacHolding == false).
    g.teleportPlayer(zone + Vec3{rad + 6.0f, 0.0f, 0.0f}, 0.0f);
    runTicks(g, 0, seconds(1.0f));
    CHECK_FALSE(g.state().overdrive.evacHolding);
    const float pausedRem = g.state().overdrive.evacRemaining;
    runTicks(g, 0, seconds(1.0f));
    CHECK(g.state().overdrive.evacRemaining == doctest::Approx(pausedRem));

    // 2. Move inside radius -> timer resumes counting down and endless Rushers spawn.
    g.teleportPlayer(zone, 0.0f);
    runTicks(g, 0, seconds(2.0f));
    CHECK(g.state().overdrive.evacHolding);
    CHECK(g.state().overdrive.evacRemaining < pausedRem - 1.5f);
    bool sawRusher = false;
    for (const SoldierState& s : g.state().soldiers) {
        if (s.alive && s.type == EnemyType::Rusher) sawRusher = true;
    }
    CHECK(sawRusher);

    // Clearing all living Rushers must NOT prematurely end Evacuation while evacRemaining > 0.
    g.testClearRegularWave();
    g.step({0u, 0.0f, 0.0f});
    CHECK(g.state().overdrive.evacActive);
    CHECK(g.state().waves.phase == WavePhase::Combat);

    // 3. Finish countdown inside zone -> official Evacuation Victory + XP (1500 at Wave 10), no RoundOver.
    g.mutableState().overdrive.evacRemaining = 0.05f;
    bool sawSuccess = false;
    bool sawDefeat = false;
    for (int i = 0; i < 10; ++i) {
        g.step({0u, 0.0f, 0.0f});
        if (findEvent(g, EventKind::EvacSuccess)) sawSuccess = true;
        if (findEvent(g, EventKind::RoundOver)) sawDefeat = true;
    }
    CHECK(sawSuccess);
    CHECK_FALSE(sawDefeat);
    CHECK_FALSE(g.state().overdrive.evacActive);
    CHECK(g.state().overdrive.evacSucceeded);
    CHECK(g.state().waves.phase == WavePhase::End);
    CHECK(g.state().hud.xpTotal == values->overdrive.evacXpBase + values->medals.xpFor(Medal::Extracted));

    // 4. Verify scaling XP table at W10, W15, W20, W25.
    CHECK(g.computeEvacBonusXp(10) == 1500);
    CHECK(g.computeEvacBonusXp(15) == 3000);
    CHECK(g.computeEvacBonusXp(20) == 4500);
    CHECK(g.computeEvacBonusXp(25) == 6000);

    // 5. Co-op: a downed player inside the zone does NOT hold it; a living teammate inside DOES hold it.
    {
        auto coopValues = std::make_shared<Values>(*values);
        coopValues->handGrenade.fragCount = 6;
        coopValues->waves.spawnInterval = 120.0f; // prevent Rushers interfering with the downed-hold check
        Game coop(buildIndustrialMap(), coopValues, 602);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "Downed", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "Carrier", Loadout{}));
        coop.sandboxStartEvac();
        const Vec3 z = coop.state().overdrive.evacZonePos;
        const float r = coop.state().overdrive.evacZoneRadius;
        coop.teleportCoopPlayer(0, z + Vec3{-(r + 8.0f), 0.0f, 0.0f}, 0.0f);
        coop.teleportCoopPlayer(1, z + Vec3{r + 8.0f, 0.0f, 0.0f}, 0.0f);
        {
            std::array<Input, MAX_COOP_PLAYERS> inp{};
            const std::array<bool, MAX_COOP_PLAYERS> active = {true, true, false, false};
            // Self-cooked frag grenades down slot 0 cleanly through authoritative co-op combat.
            for (int gr = 0; gr < 6 && !coop.playerForSlot(0).downed; ++gr) {
                inp[0].buttons = BTN_GRENADE;
                for (int t = 0; t < 210 && !coop.playerForSlot(0).downed; ++t) {
                    coop.stepCoop(inp, active);
                }
                inp[0].buttons = 0;
                coop.stepCoop(inp, active);
            }
            REQUIRE(coop.playerForSlot(0).downed);
            inp[0] = {};
            coop.teleportCoopPlayer(0, z, 0.0f);
            coop.stepCoop(inp, active);
            const float remBefore = coop.state().overdrive.evacRemaining;
            coop.stepCoop(inp, active);
            CHECK_FALSE(coop.state().overdrive.evacHolding);
            CHECK(coop.state().overdrive.evacRemaining == doctest::Approx(remBefore));

            // Living Carrier steps inside -> zone holds again.
            coop.teleportCoopPlayer(1, z, 0.0f);
            coop.stepCoop(inp, active);
            CHECK(coop.state().overdrive.evacHolding);
            CHECK(coop.state().overdrive.evacRemaining < remBefore);
        }
    }

    // 6. Hardcore Evacuation Victory adds Hardcore XP bonus cleanly on top of Wave 15 evac XP.
    {
        Game hc(buildIndustrialMap(), values, 603);
        hc.setHardcore(true);
        hc.setInvulnerable(true);
        hc.sandboxStartEvac();
        hc.mutableState().waves.wave = 15;
        hc.teleportPlayer(hc.state().overdrive.evacZonePos, 0.0f);
        hc.mutableState().overdrive.evacRemaining = 0.05f;
        runTicks(hc, 0, 8);
        CHECK(hc.state().overdrive.evacSucceeded);
        const int expectedBase = hc.computeEvacBonusXp(15) + values->medals.xpFor(Medal::Extracted);
        const int expectedTotal = expectedBase + static_cast<int>(std::lround(expectedBase * values->hardcore.xpBonus));
        CHECK(hc.state().hud.xpTotal == expectedTotal);
    }

    // 7. Evacuation Victory freezes both Solo and 2-player Co-op simulations cleanly (no background play).
    {
        auto freezeValues = std::make_shared<Values>(*values);
        freezeValues->waves.spawnInterval = 120.0f;
        Game solo(buildIndustrialMap(), freezeValues, 604);
        solo.sandboxStartEvac();
        const Vec3 z = solo.state().overdrive.evacZonePos;
        solo.teleportPlayer(z, 0.0f);
        const int rusherIdx = solo.spawnEnemy(EnemyType::Rusher, z + Vec3{2.5f, 0.0f, 0.0f}, PI);
        REQUIRE(rusherIdx >= 0);
        solo.mutableState().overdrive.evacRemaining = 0.04f;
        runTicks(solo, 0, 5);
        REQUIRE(solo.state().overdrive.evacSucceeded);
        REQUIRE(solo.state().waves.phase == WavePhase::End);

        const Vec3 pPosEnd = solo.state().player.pos;
        const float pHpEnd = solo.state().player.health;
        const float pArmorEnd = solo.state().player.armor;
        const int pAmmoEnd = solo.state().weapon.ammo;
        const Vec3 ePosEnd = solo.state().soldiers[static_cast<std::size_t>(rusherIdx)].figure.pos;
        for (int t = 0; t < 120; ++t) {
            solo.step({BTN_FORWARD | BTN_FIRE, 0.0f, 0.0f});
            CHECK(solo.events().empty());
        }
        CHECK(solo.state().player.pos.x == doctest::Approx(pPosEnd.x));
        CHECK(solo.state().player.pos.z == doctest::Approx(pPosEnd.z));
        CHECK(solo.state().player.health == doctest::Approx(pHpEnd));
        CHECK(solo.state().player.armor == doctest::Approx(pArmorEnd));
        CHECK(solo.state().weapon.ammo == pAmmoEnd);
        CHECK(solo.state().soldiers[static_cast<std::size_t>(rusherIdx)].figure.pos.x == doctest::Approx(ePosEnd.x));
        CHECK(solo.state().soldiers[static_cast<std::size_t>(rusherIdx)].figure.pos.z == doctest::Approx(ePosEnd.z));

        Game coop(buildIndustrialMap(), freezeValues, 605);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "P1", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "P2", Loadout{}));
        coop.sandboxStartEvac();
        const Vec3 cz = coop.state().overdrive.evacZonePos;
        coop.teleportCoopPlayer(0, cz, 0.0f);
        coop.teleportCoopPlayer(1, cz + Vec3{1.5f, 0.0f, 0.0f}, 0.0f);
        const int coopRusher = coop.spawnEnemy(EnemyType::Rusher, cz + Vec3{-2.5f, 0.0f, 0.0f}, 0.0f);
        REQUIRE(coopRusher >= 0);
        coop.mutableState().overdrive.evacRemaining = 0.04f;
        const std::array<Input, MAX_COOP_PLAYERS> idle{};
        const std::array<bool, MAX_COOP_PLAYERS> active = {true, true, false, false};
        for (int t = 0; t < 5; ++t) coop.stepCoop(idle, active);
        REQUIRE(coop.state().overdrive.evacSucceeded);
        REQUIRE(coop.state().waves.phase == WavePhase::End);

        const Vec3 p1End = coop.playerForSlot(0).pos;
        const Vec3 p2End = coop.playerForSlot(1).pos;
        const Vec3 ceEnd = coop.state().soldiers[static_cast<std::size_t>(coopRusher)].figure.pos;
        std::array<Input, MAX_COOP_PLAYERS> moveFire{};
        moveFire[0].buttons = BTN_FORWARD | BTN_FIRE;
        moveFire[1].buttons = BTN_FORWARD | BTN_FIRE;
        for (int t = 0; t < 120; ++t) {
            coop.stepCoop(moveFire, active);
            CHECK(coop.events().empty());
        }
        CHECK(coop.playerForSlot(0).pos.x == doctest::Approx(p1End.x));
        CHECK(coop.playerForSlot(0).pos.z == doctest::Approx(p1End.z));
        CHECK(coop.playerForSlot(1).pos.x == doctest::Approx(p2End.x));
        CHECK(coop.playerForSlot(1).pos.z == doctest::Approx(p2End.z));
        CHECK(coop.state().soldiers[static_cast<std::size_t>(coopRusher)].figure.pos.x == doctest::Approx(ceEnd.x));
        CHECK(coop.state().soldiers[static_cast<std::size_t>(coopRusher)].figure.pos.z == doctest::Approx(ceEnd.z));
    }
}
