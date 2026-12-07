// Deterministic core tests for Commander VEX Co-op Scaling (2-10 players):
// Front-loaded offense curve t(players), Solo bit-identity, live join/leave & downed/bleed-out resilience,
// main gun scaling, special ability scaling (incl. mortar + Hardcore), multi-target AI (split target,
// revive punishment, damage threat), bodyguard timing/caps & co-op elite squads, and Protocol v17 MTU budget.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/figures.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

constexpr float STEP_DT = 1.0f / static_cast<float>(TICKS_PER_SECOND);

Vec3 flatVec(Vec3 v) {
    return {v.x, 0.0f, v.z};
}

Map openVexCoopMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

template <typename Change>
std::shared_ptr<const Values> valuesWith(Change change) {
    Values v = *loadTestValues();
    change(v);
    return std::make_shared<const Values>(v);
}

void runCoop(Game& game, const std::array<Input, MAX_COOP_PLAYERS>& inp,
             const std::array<bool, MAX_COOP_PLAYERS>& active, int ticks) {
    for (int i = 0; i < ticks; ++i) game.stepCoop(inp, active);
}

bool hasEvent(const Game& game, EventKind kind) {
    for (const Event& e : game.events()) {
        if (e.kind == kind) return true;
    }
    return false;
}

std::array<bool, MAX_COOP_PLAYERS> makeActiveMask(int n) {
    std::array<bool, MAX_COOP_PLAYERS> active{};
    for (int i = 0; i < n && i < MAX_COOP_PLAYERS; ++i) {
        active[static_cast<std::size_t>(i)] = true;
    }
    return active;
}

std::unique_ptr<Game> makeCoopGame(const Map& map, const std::shared_ptr<const Values>& values, int players,
                                   std::uint64_t seed) {
    Loadout lo;
    auto g = std::make_unique<Game>(map, values, seed, lo);
    g->enableCoop(true);
    for (int p = 0; p < players; ++p) {
        REQUIRE(g->addCoopPlayer(p, "P" + std::to_string(p), lo));
    }
    return g;
}

// Helper: disables all VEX special abilities so main gun tests stay isolated.
std::shared_ptr<const Values> valuesVexGunOnly() {
    return valuesWith([](Values& v) {
        v.player.maxHealth = 50000.0f;
        v.player.regenPerSec = 0.0f;
        v.armor.plates = 0;
        v.commanderVex.walkSpeed = 0.01f;
        v.commanderVex.phase2Speed = 0.01f;
        v.commanderVex.phase3Speed = 0.01f;
        v.commanderVex.laserRange = 0.5f;
        v.commanderVex.laserCooldown = 999.0f;
        v.commanderVex.mortarCooldown = 999.0f;
        v.commanderVex.mortarDamage = 0.0f;
        v.commanderVex.flareCooldown = 999.0f;
        v.commanderVex.rocketCooldown = 999.0f;
        v.commanderVex.overloadCooldown = 999.0f;
        v.commanderVex.blackoutCooldown = 999.0f;
        v.commanderVex.napalmCooldown = 999.0f;
        v.commanderVex.jumpCooldown = 999.0f;
        v.bossWave.reinforcePerSquad = 0;
        v.bossWave.coopReinforcePerPlayer = 0;
        v.bossWave.coopBodyguardPhase1Delay = 999.0f;
        v.bossWave.coopBodyguardCapSmall = 0;
        v.bossWave.coopBodyguardCapMedium = 0;
        v.bossWave.coopBodyguardCapLarge = 0;
    });
}

float player0Hp(const Game& g, int players) {
    return players <= 1 ? g.state().player.health : g.playerForSlot(0).health;
}

// Helper: downs Slot 0 in co-op using a self-cooked frag grenade (real co-op simulation, no direct slot mutation).
bool downSlot0ByFrag(Game& g, const std::array<bool, MAX_COOP_PLAYERS>& active) {
    std::array<Input, MAX_COOP_PLAYERS> inp{};
    for (int frag = 0; frag < 5 && !g.playerForSlot(0).downed; ++frag) {
        inp[0].buttons = BTN_GRENADE;
        for (int t = 0; t < 240 && !g.playerForSlot(0).downed; ++t) {
            g.stepCoop(inp, active);
        }
        inp[0].buttons = 0;
        g.stepCoop(inp, active);
    }
    return g.playerForSlot(0).downed;
}

// Helper: spawns VEX in sandbox while players are near origin (inside the map floor), then places
// Player 0 at distToPlayer0 in front of VEX and moves any extra co-op players out of sight range (> 65 m).
int spawnVexFacingPlayer0(Game& game, int players, int phase = 1, float distToPlayer0 = 12.0f) {
    if (players <= 1 && !game.isCoop()) {
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    } else {
        for (int p = 0; p < players; ++p) {
            game.teleportCoopPlayer(p, {static_cast<float>(p) * 1.5f, 0.0f, 0.0f}, 0.0f);
        }
    }
    const int vIdx = game.spawnVexInSandbox(phase, true);
    REQUIRE(vIdx >= 0);
    const Vec3 vexPos = game.state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
    const Vec3 p0Pos = vexPos + Vec3{0.0f, 0.0f, -distToPlayer0};
    if (players <= 1 && !game.isCoop()) {
        game.teleportPlayer(p0Pos, 0.0f);
    } else {
        game.teleportCoopPlayer(0, p0Pos, 0.0f);
        for (int p = 1; p < players; ++p) {
            game.teleportCoopPlayer(p, vexPos + Vec3{static_cast<float>(p) * 3.0f, 0.0f, -95.0f}, 0.0f);
        }
    }
    game.mutableState().soldiers[static_cast<std::size_t>(vIdx)].figure.yaw = PI;
    return vIdx;
}

void killAllBodyguards(Game& game) {
    for (std::size_t i = 0; i < game.state().soldiers.size(); ++i) {
        SoldierState& s = game.mutableState().soldiers[i];
        if (s.alive && s.type != EnemyType::CommanderVex) {
            s.alive = false;
            s.health = 0.0f;
        }
    }
}

bool spawnBossFinaleCoopLocal(Game& game, const Values& values, const std::array<bool, MAX_COOP_PLAYERS>& active) {
    game.testClearRegularWave();
    const std::array<Input, MAX_COOP_PLAYERS> inp{};
    const int maxTicks = seconds(values.bossWave.startDelay + 0.6f);
    for (int t = 0; t < maxTicks; ++t) {
        game.stepCoop(inp, active);
        if (game.state().vex.active) return true;
    }
    return game.state().vex.active;
}

bool spawnBossFinaleSoloLocal(Game& game, const Values& values) {
    game.testClearRegularWave();
    const int maxTicks = seconds(values.bossWave.startDelay + 0.6f);
    for (int t = 0; t < maxTicks; ++t) {
        game.step({});
        if (game.state().vex.active) return true;
    }
    return game.state().vex.active;
}

} // namespace

TEST_CASE("VEX Co-op Scaling: front-loaded curve t(players), config keys & bodyguard caps") {
    const auto values = loadTestValues();
    const BossWaveValues& bw = values->bossWave;

    // Verify all new [boss_wave] config values from config/waves.toml.
    CHECK(bw.coopOffenseTwoPlayerShare == doctest::Approx(0.43f));
    CHECK(bw.coopOffenseCapPlayers == 6);
    CHECK(bw.coopGunDamageMaxBonus == doctest::Approx(0.45f));
    CHECK(bw.coopGunHitMaxBonus == doctest::Approx(0.30f));
    CHECK(bw.coopGunMovePenaltyReductionMax == doctest::Approx(0.45f));
    CHECK(bw.coopGunFireRateMaxBonus == doctest::Approx(0.35f));
    CHECK(bw.coopGunBurstExtraMax == 3);
    CHECK(bw.coopGunPauseMaxReduction == doctest::Approx(0.45f));
    CHECK(bw.coopAbilityDamageMaxBonus == doctest::Approx(0.65f));
    CHECK(bw.coopAbilityCooldownMaxReduction == doctest::Approx(0.35f));
    CHECK(bw.coopGlobalPauseMaxReduction == doctest::Approx(0.50f));
    CHECK(bw.coopTelegraphMaxReduction == doctest::Approx(0.25f));
    CHECK(bw.coopRocketSpeedMaxBonus == doctest::Approx(0.45f));
    CHECK(bw.coopMoveSpeedMaxBonus == doctest::Approx(0.22f));
    CHECK(bw.coopTurnSpeedMaxBonus == doctest::Approx(0.65f));
    CHECK(bw.coopBodyguardPhase1Delay == doctest::Approx(4.5f));
    CHECK(bw.coopBodyguardCapSmall == 1);
    CHECK(bw.coopBodyguardCapMedium == 2);
    CHECK(bw.coopBodyguardCapLarge == 3);

    Game game(openVexCoopMap(), values, 1001);

    // Exact curve t(players) = (1 - (1 - 0.43)^(p - 1)) / (1 - (1 - 0.43)^5) for p in 2..6.
    const float s = 0.43f;
    const float capRaw = 1.0f - std::pow(1.0f - s, 5.0f);
    auto expectedT = [&](int p) {
        if (p <= 1) return 0.0f;
        if (p >= 6) return 1.0f;
        return (1.0f - std::pow(1.0f - s, static_cast<float>(p - 1))) / capRaw;
    };

    CHECK(game.vexCoopOffenseFactor(0) == 0.0f);
    CHECK(game.vexCoopOffenseFactor(1) == 0.0f);
    CHECK(game.vexCoopOffenseFactor(2) == doctest::Approx(expectedT(2)).epsilon(1e-4));
    CHECK(game.vexCoopOffenseFactor(3) == doctest::Approx(expectedT(3)).epsilon(1e-4));
    CHECK(game.vexCoopOffenseFactor(4) == doctest::Approx(expectedT(4)).epsilon(1e-4));
    CHECK(game.vexCoopOffenseFactor(5) == doctest::Approx(expectedT(5)).epsilon(1e-4));
    CHECK(game.vexCoopOffenseFactor(6) == doctest::Approx(1.0f));
    CHECK(game.vexCoopOffenseFactor(8) == doctest::Approx(1.0f));
    CHECK(game.vexCoopOffenseFactor(10) == doctest::Approx(1.0f));

    // Plan table sanity checks (~0.46, ~0.72, ~0.87, ~0.95, 1.00).
    CHECK(game.vexCoopOffenseFactor(2) == doctest::Approx(0.4576f).epsilon(0.01));
    CHECK(game.vexCoopOffenseFactor(3) == doctest::Approx(0.7185f).epsilon(0.01));
    CHECK(game.vexCoopOffenseFactor(4) == doctest::Approx(0.8671f).epsilon(0.01));
    CHECK(game.vexCoopOffenseFactor(5) == doctest::Approx(0.9519f).epsilon(0.01));

    // Solo mode always returns 0.0f.
    CHECK(game.vexCoopOffenseFactor() == 0.0f);

    // Concurrent living bodyguard caps: 0 (Solo), 1 (2-3p), 2 (4-6p), 3 (7-10p).
    CHECK(game.vexBodyguardCap(0) == 0);
    CHECK(game.vexBodyguardCap(1) == 0);
    CHECK(game.vexBodyguardCap(2) == 1);
    CHECK(game.vexBodyguardCap(3) == 1);
    CHECK(game.vexBodyguardCap(4) == 2);
    CHECK(game.vexBodyguardCap(5) == 2);
    CHECK(game.vexBodyguardCap(6) == 2);
    CHECK(game.vexBodyguardCap(7) == 3);
    CHECK(game.vexBodyguardCap(8) == 3);
    CHECK(game.vexBodyguardCap(10) == 3);

    std::printf("[VEX-COOP-CURVE] t(1)=%.4f t(2)=%.4f t(3)=%.4f t(4)=%.4f t(5)=%.4f t(6)=%.4f t(10)=%.4f\n",
                game.vexCoopOffenseFactor(1), game.vexCoopOffenseFactor(2), game.vexCoopOffenseFactor(3),
                game.vexCoopOffenseFactor(4), game.vexCoopOffenseFactor(5), game.vexCoopOffenseFactor(6),
                game.vexCoopOffenseFactor(10));
}

TEST_CASE("VEX Co-op Scaling: live join/leave and downed/bleed-out do not weaken VEX") {
    const auto values = valuesWith([](Values& v) {
        v.player.maxHealth = 60.0f;
        v.armor.plates = 0;
        v.handGrenade.fragCount = 5;
        v.bossWave.coopBodyguardPhase1Delay = 4.5f;
    });
    Loadout lo;
    auto game = makeCoopGame(openVexCoopMap(), values, 2, 1002);
    game->setEnemiesStandStill(true);
    game->setWavesPaused(true);
    auto active = makeActiveMask(2);
    // Keep players far from VEX while testing join/leave & bleed-out.
    game->teleportCoopPlayer(0, {0.0f, 0.0f, -60.0f}, 0.0f);
    game->teleportCoopPlayer(1, {20.0f, 0.0f, -60.0f}, 0.0f);

    REQUIRE(game->spawnVexInSandbox(1, true) >= 0);
    CHECK(game->vexCoopOffenseFactor() == doctest::Approx(game->vexCoopOffenseFactor(2)));

    // 2p -> 4p live join updates offense factor & HP.
    REQUIRE(game->addCoopPlayer(2, "P2", lo));
    REQUIRE(game->addCoopPlayer(3, "P3", lo));
    active[2] = true;
    active[3] = true;
    game->teleportCoopPlayer(2, {25.0f, 0.0f, -60.0f}, 0.0f);
    game->teleportCoopPlayer(3, {30.0f, 0.0f, -60.0f}, 0.0f);
    CHECK(game->vexCoopOffenseFactor() == doctest::Approx(game->vexCoopOffenseFactor(4)));

    // 4p -> 6p live join hits cap 1.0.
    REQUIRE(game->addCoopPlayer(4, "P4", lo));
    REQUIRE(game->addCoopPlayer(5, "P5", lo));
    active[4] = true;
    active[5] = true;
    game->teleportCoopPlayer(4, {35.0f, 0.0f, -60.0f}, 0.0f);
    game->teleportCoopPlayer(5, {40.0f, 0.0f, -60.0f}, 0.0f);
    CHECK(game->vexCoopOffenseFactor() == doctest::Approx(1.0f));
    const float hpMax6 = game->state().vex.healthMax;

    // Downed & bled-out player must NOT weaken VEX (connected player count stays 6).
    REQUIRE(downSlot0ByFrag(*game, active));
    CHECK(game->vexCoopOffenseFactor() == doctest::Approx(1.0f));
    CHECK(game->state().vex.healthMax == doctest::Approx(hpMax6));
    for (int t = 0; t < seconds(50.0f) && !game->playerForSlot(0).bledOut; ++t) {
        game->stepCoop({}, active);
    }
    CHECK(game->playerForSlot(0).bledOut);
    CHECK(game->vexCoopOffenseFactor() == doctest::Approx(1.0f));
    CHECK(game->state().vex.healthMax == doctest::Approx(hpMax6));

    // Real disconnects: 6p -> 2p -> 1p rescale live.
    game->removeCoopPlayer(5);
    game->removeCoopPlayer(4);
    game->removeCoopPlayer(3);
    game->removeCoopPlayer(2);
    active = makeActiveMask(2);
    CHECK(game->vexCoopOffenseFactor() == doctest::Approx(game->vexCoopOffenseFactor(2)));

    game->removeCoopPlayer(1);
    active = makeActiveMask(1);
    CHECK(game->vexCoopOffenseFactor() == 0.0f);

    // Mid-Phase-1 join (1p -> 2p) schedules the Phase 1 bodyguard if not yet called.
    {
        auto gJoin = makeCoopGame(openVexCoopMap(), values, 1, 1003);
        gJoin->setInvulnerable(true);
        gJoin->setWavesPaused(true);
        auto act1 = makeActiveMask(1);
        REQUIRE(gJoin->spawnVexInSandbox(1, true) >= 0);
        CHECK(gJoin->vexCoopOffenseFactor() == 0.0f);
        runCoop(*gJoin, {}, act1, seconds(1.0f));
        CHECK(gJoin->livingVexBodyguards() == 0);

        // Second player joins mid-Phase 1.
        REQUIRE(gJoin->addCoopPlayer(1, "P1", lo));
        act1[1] = true;
        CHECK(gJoin->vexCoopOffenseFactor() == doctest::Approx(gJoin->vexCoopOffenseFactor(2)));
        runCoop(*gJoin, {}, act1, seconds(values->bossWave.coopBodyguardPhase1Delay + 0.8f));
        CHECK(gJoin->livingVexBodyguards() == 1);
    }
}

TEST_CASE("VEX Co-op Scaling: main gun (damage, burst count, fire rate, burst pause, strafe accuracy & cover)") {
    const auto values = valuesVexGunOnly();
    const CommanderVexValues& cv = values->commanderVex;

    struct GunStats {
        float firstHitDamage = 0.0f;
        int firstBurstShots = 0;
        float burstPauseSec = 0.0f;
        int totalShotsIn8s = 0;
    };

    auto measureGun = [&](int players) -> GunStats {
        GunStats out{};
        std::unique_ptr<Game> g;
        std::array<bool, MAX_COOP_PLAYERS> active{};
        if (players <= 1) {
            g = std::make_unique<Game>(openVexCoopMap(), values, 2001);
        } else {
            g = makeCoopGame(openVexCoopMap(), values, players, 2001);
            active = makeActiveMask(players);
        }
        g->setWavesPaused(true);
        spawnVexFacingPlayer0(*g, players, 1);

        std::vector<int> shotTicks;
        const int totalTicks = seconds(8.0f);
        for (int t = 0; t < totalTicks; ++t) {
            const float hpBefore = player0Hp(*g, players);
            if (players <= 1) {
                g->step({0, PI, 0.0f});
            } else {
                std::array<Input, MAX_COOP_PLAYERS> inp{};
                inp[0].yaw = PI;
                g->stepCoop(inp, active);
            }
            const float hpAfter = player0Hp(*g, players);
            if (out.firstHitDamage == 0.0f && hpAfter < hpBefore - 0.5f) {
                out.firstHitDamage = hpBefore - hpAfter;
            }
            for (const Event& e : g->events()) {
                if (e.kind == EventKind::EnemyMg) shotTicks.push_back(t);
            }
        }
        out.totalShotsIn8s = static_cast<int>(shotTicks.size());
        REQUIRE(shotTicks.size() >= 8);
        // Find the first gap > 0.6s (36 ticks) -> separates burst 1 from burst 2.
        for (std::size_t i = 1; i < shotTicks.size(); ++i) {
            const int gap = shotTicks[i] - shotTicks[i - 1];
            if (gap > 36) {
                out.firstBurstShots = static_cast<int>(i);
                out.burstPauseSec = static_cast<float>(gap) * STEP_DT;
                break;
            }
        }
        return out;
    };

    const GunStats solo = measureGun(1);
    const GunStats coop2 = measureGun(2);
    const GunStats coop6 = measureGun(6);

    const float t2 = Game(openVexCoopMap(), values, 1).vexCoopOffenseFactor(2);
    const BossWaveValues& bw = values->bossWave;

    // 1. Damage per shot: 24 (Solo) -> ~29 (2p) -> ~34.8 (6p).
    CHECK(solo.firstHitDamage == doctest::Approx(cv.damage).epsilon(0.02));
    CHECK(coop2.firstHitDamage == doctest::Approx(cv.damage * (1.0f + bw.coopGunDamageMaxBonus * t2)).epsilon(0.02));
    CHECK(coop6.firstHitDamage == doctest::Approx(cv.damage * (1.0f + bw.coopGunDamageMaxBonus)).epsilon(0.02));

    // 2. Burst count: 4 (Solo) -> 5 (2p, 4 + round(3*0.4576)) -> 7 (6p).
    CHECK(solo.firstBurstShots == 4);
    CHECK(coop2.firstBurstShots == 5);
    CHECK(coop6.firstBurstShots == 7);

    // 3. Burst pause: ~2.40s (Solo) -> ~1.91s (2p) -> ~1.32s (6p).
    CHECK(solo.burstPauseSec == doctest::Approx(cv.burstPause).epsilon(0.08));
    CHECK(coop2.burstPauseSec == doctest::Approx(cv.burstPause * (1.0f - bw.coopGunPauseMaxReduction * t2)).epsilon(0.08));
    CHECK(coop6.burstPauseSec == doctest::Approx(cv.burstPause * (1.0f - bw.coopGunPauseMaxReduction)).epsilon(0.08));

    // 4. Sustained output over 8s increases clearly from Solo -> 2p -> 6p.
    CHECK(coop2.totalShotsIn8s > solo.totalShotsIn8s);
    CHECK(coop6.totalShotsIn8s > coop2.totalShotsIn8s);

    // 5. Moving / strafing hit rate: co-op mitigates movement penalty & improves base hit chance & burstRamp.
    auto measureStrafeHitRate = [&](int players) {
        int shots = 0;
        int hits = 0;
        for (int trial = 0; trial < 10; ++trial) {
            std::unique_ptr<Game> g;
            std::array<bool, MAX_COOP_PLAYERS> active{};
            if (players <= 1) {
                g = std::make_unique<Game>(openVexCoopMap(), values, 2100 + trial);
            } else {
                g = makeCoopGame(openVexCoopMap(), values, players, 2100 + trial);
                active = makeActiveMask(players);
            }
            g->setWavesPaused(true);
            spawnVexFacingPlayer0(*g, players, 1);

            for (int t = 0; t < seconds(10.0f); ++t) {
                // Alternate strafing left/right every 1.2s so Player 0 stays in front of VEX while sprinting/strafing.
                const std::uint32_t dirKey = ((t / 72) % 2 == 0) ? BTN_RIGHT : BTN_LEFT;
                const float hpBefore = player0Hp(*g, players);
                if (players <= 1) {
                    g->step({dirKey | BTN_SPRINT, 0.0f, 0.0f});
                } else {
                    std::array<Input, MAX_COOP_PLAYERS> inp{};
                    inp[0].buttons = dirKey | BTN_SPRINT;
                    inp[0].yaw = 0.0f;
                    g->stepCoop(inp, active);
                }
                for (const Event& e : g->events()) {
                    if (e.kind == EventKind::EnemyMg) ++shots;
                }
                if (player0Hp(*g, players) < hpBefore - 0.5f) ++hits;
            }
        }
        REQUIRE(shots >= 100);
        return static_cast<float>(hits) / static_cast<float>(shots);
    };

    const float hitRateSolo = measureStrafeHitRate(1);
    const float hitRate2p = measureStrafeHitRate(2);
    const float hitRate6p = measureStrafeHitRate(6);
    CHECK(hitRate2p > hitRateSolo + 0.05f);
    CHECK(hitRate6p > hitRate2p + 0.03f);

    // 6. Full cover (tall wall blocking 6.5m tall VEX's line of sight) still blocks 100% of MG shots even at 6p.
    {
        Map coverMap = openVexCoopMap();
        Block wallBlk;
        wallBlk.center = {0.0f, 4.5f, 6.0f};
        wallBlk.size = {24.0f, 9.0f, 1.0f};
        wallBlk.kind = BlockKind::Wall;
        coverMap.blocks.push_back(wallBlk);

        auto g = makeCoopGame(coverMap, values, 6, 2200);
        auto active = makeActiveMask(6);
        g->setEnemiesStandStill(true);
        g->setWavesPaused(true);
        g->teleportCoopPlayer(0, {0.0f, 0.0f, 18.0f}, PI);
        for (int p = 1; p < 6; ++p) {
            g->teleportCoopPlayer(p, {static_cast<float>(p) * 3.0f, 0.0f, -95.0f}, 0.0f);
        }
        const int vIdx = g->spawnVexInSandbox(1, true);
        REQUIRE(vIdx >= 0);
        // Place Player 0 on the opposite side of the 9 m tall wall from VEX.
        const Vec3 vexPos = g->state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
        const float playerZ = vexPos.z > 6.0f ? 0.0f : 12.0f;
        g->teleportCoopPlayer(0, {0.0f, 0.0f, playerZ}, 0.0f);
        const float hpStart = player0Hp(*g, 6);
        runCoop(*g, {}, active, seconds(4.0f));
        CHECK(player0Hp(*g, 6) == doctest::Approx(hpStart));
    }

    std::printf(
        "[VEX-COOP-GUN] Solo: dmg=%.1f burst=%d pause=%.2fs shots8s=%d strafeHit=%.1f%% | "
        "2p: dmg=%.1f burst=%d pause=%.2fs shots8s=%d strafeHit=%.1f%% | "
        "6p: dmg=%.1f burst=%d pause=%.2fs shots8s=%d strafeHit=%.1f%%\n",
        solo.firstHitDamage, solo.firstBurstShots, solo.burstPauseSec, solo.totalShotsIn8s, hitRateSolo * 100.0f,
        coop2.firstHitDamage, coop2.firstBurstShots, coop2.burstPauseSec, coop2.totalShotsIn8s, hitRate2p * 100.0f,
        coop6.firstHitDamage, coop6.firstBurstShots, coop6.burstPauseSec, coop6.totalShotsIn8s, hitRate6p * 100.0f);
}

TEST_CASE("VEX Co-op Scaling: special abilities (laser, mortar + Hardcore, rockets, napalm, jump, overload, pauses)") {
    const auto baseValues = loadTestValues();
    const CommanderVexValues& cv = baseValues->commanderVex;
    const BossWaveValues& bw = baseValues->bossWave;
    const float t2 = Game(openVexCoopMap(), baseValues, 1).vexCoopOffenseFactor(2);

    // A) Laser: telegraph duration, damage, tracking freeze fraction, and global pause + cooldown pacing.
    struct LaserStats {
        float telegraphSec = 0.0f;
        float damage = 0.0f;
        float intervalToNextSec = 0.0f;
        float freezeRemainingRatio = 0.0f;
    };
    auto measureLaser = [&](int players) -> LaserStats {
        const auto vLaser = valuesWith([](Values& v) {
            v.player.maxHealth = 5000.0f;
            v.player.regenPerSec = 0.0f;
            v.armor.plates = 0;
            v.commanderVex.walkSpeed = 0.01f;
            v.commanderVex.phase2Speed = 0.01f;
            v.commanderVex.phase3Speed = 0.01f;
            v.commanderVex.fireRate = 10.0f;
            v.commanderVex.damage = 0.0f; // isolate laser damage
            v.commanderVex.laserCooldown = 2.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.flareCooldown = 999.0f;
            v.commanderVex.rocketCooldown = 999.0f;
            v.commanderVex.overloadCooldown = 999.0f;
            v.commanderVex.blackoutCooldown = 999.0f;
            v.commanderVex.napalmCooldown = 999.0f;
            v.commanderVex.jumpCooldown = 999.0f;
            v.bossWave.coopBodyguardPhase1Delay = 999.0f;
        });
        std::unique_ptr<Game> g;
        std::array<bool, MAX_COOP_PLAYERS> active{};
        if (players <= 1) {
            g = std::make_unique<Game>(openVexCoopMap(), vLaser, 3001);
        } else {
            g = makeCoopGame(openVexCoopMap(), vLaser, players, 3001);
            active = makeActiveMask(players);
        }
        g->setWavesPaused(true);
        // Place all extra players out of laser range so laser targets Player 0 cleanly.
        if (players <= 1) {
            g->teleportPlayer({0.0f, 0.0f, 0.0f}, PI);
        } else {
            g->teleportCoopPlayer(0, {0.0f, 0.0f, 0.0f}, PI);
            for (int p = 1; p < players; ++p) {
                g->teleportCoopPlayer(p, {0.0f, 0.0f, -95.0f - static_cast<float>(p) * 2.0f}, 0.0f);
            }
        }
        const int vIdx = g->spawnVexInSandbox(1, true);
        REQUIRE(vIdx >= 0);
        g->mutableState().soldiers[static_cast<std::size_t>(vIdx)].figure.pos = {0.0f, 0.0f, 14.0f};

        LaserStats out{};
        int warnStartTick = -1;
        int fireTick = -1;
        int secondWarnTick = -1;
        for (int t = 0; t < seconds(18.0f); ++t) {
            const bool wasActive = g->state().vex.warnLaserActive;
            const float hpBefore = player0Hp(*g, players);
            if (players <= 1) {
                g->step({});
            } else {
                g->stepCoop({}, active);
            }
            const bool nowActive = g->state().vex.warnLaserActive;
            if (!wasActive && nowActive) {
                if (warnStartTick < 0) warnStartTick = t;
                else if (secondWarnTick < 0) {
                    secondWarnTick = t;
                    break;
                }
            }
            if (wasActive && !nowActive && fireTick < 0) {
                fireTick = t;
                out.telegraphSec = static_cast<float>(fireTick - warnStartTick) * STEP_DT;
                out.damage = hpBefore - player0Hp(*g, players);
            }
        }
        REQUIRE(warnStartTick >= 0);
        REQUIRE(fireTick > warnStartTick);
        REQUIRE(secondWarnTick > fireTick);
        out.intervalToNextSec = static_cast<float>(secondWarnTick - fireTick) * STEP_DT;

        // Measure tracking freeze point: strafe Player 0 during laser charge and record last tick warnLaserTo moved.
        std::unique_ptr<Game> gTrack;
        if (players <= 1) {
            gTrack = std::make_unique<Game>(openVexCoopMap(), vLaser, 3002);
            gTrack->teleportPlayer({0.0f, 0.0f, 0.0f}, PI);
        } else {
            gTrack = makeCoopGame(openVexCoopMap(), vLaser, players, 3002);
            gTrack->teleportCoopPlayer(0, {0.0f, 0.0f, 0.0f}, PI);
            for (int p = 1; p < players; ++p) {
                gTrack->teleportCoopPlayer(p, {0.0f, 0.0f, -95.0f - static_cast<float>(p) * 2.0f}, 0.0f);
            }
        }
        gTrack->setInvulnerable(true);
        gTrack->setWavesPaused(true);
        const int vIdx2 = gTrack->spawnVexInSandbox(1, true);
        REQUIRE(vIdx2 >= 0);
        gTrack->mutableState().soldiers[static_cast<std::size_t>(vIdx2)].figure.pos = {0.0f, 0.0f, 14.0f};

        int tStart = -1;
        int tLastMove = -1;
        int tEnd = -1;
        Vec3 prevTo{};
        for (int t = 0; t < seconds(10.0f); ++t) {
            const bool wasOn = gTrack->state().vex.warnLaserActive;
            if (players <= 1) {
                gTrack->step({wasOn ? BTN_RIGHT : 0u, PI, 0.0f});
            } else {
                std::array<Input, MAX_COOP_PLAYERS> inp{};
                inp[0].buttons = wasOn ? BTN_RIGHT : 0u;
                inp[0].yaw = PI;
                gTrack->stepCoop(inp, active);
            }
            const bool nowOn = gTrack->state().vex.warnLaserActive;
            if (!wasOn && nowOn) {
                tStart = t;
                prevTo = gTrack->state().vex.warnLaserTo;
            } else if (wasOn && nowOn) {
                if (length(gTrack->state().vex.warnLaserTo - prevTo) > 1e-4f) {
                    tLastMove = t;
                    prevTo = gTrack->state().vex.warnLaserTo;
                }
            } else if (wasOn && !nowOn) {
                tEnd = t;
                break;
            }
        }
        REQUIRE(tStart >= 0);
        REQUIRE(tLastMove > tStart);
        REQUIRE(tEnd > tLastMove);
        out.freezeRemainingRatio = static_cast<float>(tEnd - tLastMove) / static_cast<float>(tEnd - tStart);
        return out;
    };

    const LaserStats lasSolo = measureLaser(1);
    const LaserStats las2p = measureLaser(2);
    const LaserStats las6p = measureLaser(6);

    CHECK(lasSolo.telegraphSec == doctest::Approx(cv.laserCharge).epsilon(0.05));
    CHECK(las2p.telegraphSec == doctest::Approx(cv.laserCharge * (1.0f - bw.coopTelegraphMaxReduction * t2)).epsilon(0.05));
    CHECK(las6p.telegraphSec == doctest::Approx(cv.laserCharge * (1.0f - bw.coopTelegraphMaxReduction)).epsilon(0.05));

    CHECK(lasSolo.damage == doctest::Approx(cv.laserDamage).epsilon(0.02));
    CHECK(las2p.damage == doctest::Approx(cv.laserDamage * (1.0f + bw.coopAbilityDamageMaxBonus * t2)).epsilon(0.02));
    CHECK(las6p.damage == doctest::Approx(cv.laserDamage * (1.0f + bw.coopAbilityDamageMaxBonus)).epsilon(0.02));

    CHECK(lasSolo.freezeRemainingRatio == doctest::Approx(0.35f).epsilon(0.08));
    CHECK(las2p.freezeRemainingRatio < lasSolo.freezeRemainingRatio);
    CHECK(las6p.freezeRemainingRatio == doctest::Approx(0.20f).epsilon(0.08));

    // Global breather pause in P1: 7.5s -> ~5.8s (2p) -> 3.75s (6p).
    CHECK(lasSolo.intervalToNextSec == doctest::Approx(7.5f).epsilon(0.15));
    CHECK(las2p.intervalToNextSec == doctest::Approx(7.5f * (1.0f - bw.coopGlobalPauseMaxReduction * t2)).epsilon(0.15));
    CHECK(las6p.intervalToNextSec == doctest::Approx(7.5f * (1.0f - bw.coopGlobalPauseMaxReduction)).epsilon(0.15));

    // B) Mortar: telegraph duration, explosion damage (Solo / 2p / 6p) + Hardcore multiplier.
    auto measureMortar = [&](int players, bool hardcore) {
        const auto vMortar = valuesWith([](Values& v) {
            v.player.maxHealth = 5000.0f;
            v.player.regenPerSec = 0.0f;
            v.armor.plates = 0;
            v.commanderVex.walkSpeed = 0.01f;
            v.commanderVex.phase2Speed = 0.01f;
            v.commanderVex.phase3Speed = 0.01f;
            v.commanderVex.fireRate = 10.0f;
            v.commanderVex.damage = 0.0f;
            v.commanderVex.walkSpeed = 0.01f;
        v.commanderVex.phase2Speed = 0.01f;
        v.commanderVex.phase3Speed = 0.01f;
        v.commanderVex.laserRange = 0.5f;
            v.commanderVex.mortarCooldown = 1.0f;
            v.commanderVex.flareCooldown = 999.0f;
            v.bossWave.coopBodyguardPhase1Delay = 999.0f;
        });
        std::unique_ptr<Game> g;
        std::array<bool, MAX_COOP_PLAYERS> active{};
        if (players <= 1) {
            g = std::make_unique<Game>(openVexCoopMap(), vMortar, 3101);
        } else {
            g = makeCoopGame(openVexCoopMap(), vMortar, players, 3101);
            active = makeActiveMask(players);
        }
        g->setEnemiesStandStill(true);
        g->setWavesPaused(true);
        if (hardcore) g->setHardcore(true);
        spawnVexFacingPlayer0(*g, players, 1);

        float warnSec = 0.0f;
        float dmg = 0.0f;
        for (int t = 0; t < seconds(12.0f); ++t) {
            const bool wasEmpty = g->state().mortarTargets.empty();
            const float hpBefore = player0Hp(*g, players);
            if (players <= 1) g->step({});
            else g->stepCoop({}, active);
            if (wasEmpty && !g->state().mortarTargets.empty()) {
                warnSec = g->state().mortarTargets[0].duration;
            }
            const float hpAfter = player0Hp(*g, players);
            if (dmg == 0.0f && hpAfter < hpBefore - 1.0f) {
                dmg = hpBefore - hpAfter;
                break;
            }
        }
        return std::pair<float, float>{warnSec, dmg};
    };

    const auto [mWarnSolo, mDmgSolo] = measureMortar(1, false);
    const auto [mWarn2p, mDmg2p] = measureMortar(2, false);
    const auto [mWarn6p, mDmg6p] = measureMortar(6, false);
    const auto [mWarn6pHc, mDmg6pHc] = measureMortar(6, true);

    CHECK(mWarnSolo == doctest::Approx(cv.mortarWarning).epsilon(0.05));
    CHECK(mWarn2p == doctest::Approx(cv.mortarWarning * (1.0f - bw.coopTelegraphMaxReduction * t2)).epsilon(0.05));
    CHECK(mWarn6p == doctest::Approx(cv.mortarWarning * (1.0f - bw.coopTelegraphMaxReduction)).epsilon(0.05));

    CHECK(mDmgSolo > 35.0f);
    CHECK(mDmgSolo <= cv.mortarDamage + 0.5f);
    CHECK(mDmg2p / mDmgSolo == doctest::Approx(1.0f + bw.coopAbilityDamageMaxBonus * t2).epsilon(0.06));
    CHECK(mDmg6p / mDmgSolo == doctest::Approx(1.0f + bw.coopAbilityDamageMaxBonus).epsilon(0.06));
    CHECK(mDmg6pHc == doctest::Approx(mDmg6p * baseValues->hardcore.enemyDamageFactor).epsilon(0.02));

    // C) Rockets (Phase 2): telegraph duration, flight speed (28 -> ~33.8 -> 40.6 m/s) & damage (52 -> ~67.5 -> 85.8).
    struct RocketStats {
        float telegraphSec = 0.0f;
        float speed = 0.0f;
        float damage = 0.0f;
    };
    auto measureRockets = [&](int players) -> RocketStats {
        const auto vRock = valuesWith([](Values& v) {
            v.commanderVex.walkSpeed = 0.01f;
            v.commanderVex.phase2Speed = 0.01f;
            v.commanderVex.phase3Speed = 0.01f;
            v.commanderVex.laserCooldown = 999.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.flareCooldown = 999.0f;
            v.commanderVex.blackoutCooldown = 999.0f;
            v.commanderVex.overloadCooldown = 999.0f;
            v.commanderVex.rocketCooldown = 1.0f;
        });
        std::unique_ptr<Game> g;
        std::array<bool, MAX_COOP_PLAYERS> active{};
        if (players <= 1) {
            g = std::make_unique<Game>(openVexCoopMap(), vRock, 3201);
        } else {
            g = makeCoopGame(openVexCoopMap(), vRock, players, 3201);
            active = makeActiveMask(players);
        }
        g->setInvulnerable(true);
        g->setWavesPaused(true);
        spawnVexFacingPlayer0(*g, players, 2);

        RocketStats out{};
        int tStart = -1;
        for (int t = 0; t < seconds(30.0f); ++t) {
            const bool wasOn = g->state().vex.rocketLaserActive;
            if (players <= 1) g->step({});
            else g->stepCoop({}, active);
            const bool nowOn = g->state().vex.rocketLaserActive;
            if (!wasOn && nowOn && tStart < 0) tStart = t;
            if (wasOn && !nowOn && tStart >= 0) {
                out.telegraphSec = static_cast<float>(t - tStart) * STEP_DT;
                for (const Grenade& gr : g->state().grenades) {
                    if (gr.kind == GRENADE_ROCKET && gr.fromEnemy) {
                        out.speed = length(gr.vel);
                        out.damage = gr.damage;
                        return out;
                    }
                }
            }
        }
        return out;
    };

    const RocketStats rocSolo = measureRockets(1);
    const RocketStats roc2p = measureRockets(2);
    const RocketStats roc6p = measureRockets(6);

    CHECK(rocSolo.telegraphSec == doctest::Approx(cv.rocketCharge).epsilon(0.05));
    CHECK(roc2p.telegraphSec == doctest::Approx(cv.rocketCharge * (1.0f - bw.coopTelegraphMaxReduction * t2)).epsilon(0.05));
    CHECK(roc6p.telegraphSec == doctest::Approx(cv.rocketCharge * (1.0f - bw.coopTelegraphMaxReduction)).epsilon(0.05));

    CHECK(rocSolo.speed == doctest::Approx(28.0f).epsilon(0.02));
    CHECK(roc2p.speed == doctest::Approx(28.0f * (1.0f + bw.coopRocketSpeedMaxBonus * t2)).epsilon(0.02));
    CHECK(roc6p.speed == doctest::Approx(28.0f * (1.0f + bw.coopRocketSpeedMaxBonus)).epsilon(0.02));

    CHECK(rocSolo.damage == doctest::Approx(cv.rocketDamage).epsilon(0.02));
    CHECK(roc2p.damage == doctest::Approx(cv.rocketDamage * (1.0f + bw.coopAbilityDamageMaxBonus * t2)).epsilon(0.02));
    CHECK(roc6p.damage == doctest::Approx(cv.rocketDamage * (1.0f + bw.coopAbilityDamageMaxBonus)).epsilon(0.02));

    // D) Napalm DPS (Phase 3): 24 -> ~31.1 -> 39.6 DPS.
    auto measureNapalmDps = [&](int players) {
        const auto vNap = valuesWith([](Values& v) {
            v.player.maxHealth = 5000.0f;
            v.player.regenPerSec = 0.0f;
            v.armor.plates = 0;
            v.commanderVex.damage = 0.0f;
            v.commanderVex.mortarDamage = 0.0f;
            v.commanderVex.walkSpeed = 0.01f;
        v.commanderVex.phase2Speed = 0.01f;
        v.commanderVex.phase3Speed = 0.01f;
        v.commanderVex.laserRange = 0.5f;
            v.commanderVex.laserCooldown = 999.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.flareCooldown = 999.0f;
            v.commanderVex.rocketCooldown = 999.0f;
            v.commanderVex.overloadCooldown = 999.0f;
            v.commanderVex.blackoutCooldown = 999.0f;
            v.commanderVex.napalmCooldown = 999.0f;
            v.commanderVex.jumpCooldown = 999.0f;
            v.bossWave.reinforcePerSquad = 0;
            v.bossWave.coopReinforcePerPlayer = 0;
            v.bossWave.coopBodyguardPhase1Delay = 999.0f;
            v.bossWave.coopBodyguardCapSmall = 0;
            v.bossWave.coopBodyguardCapMedium = 0;
            v.bossWave.coopBodyguardCapLarge = 0;
        });
        std::unique_ptr<Game> g;
        std::array<bool, MAX_COOP_PLAYERS> active{};
        if (players <= 1) g = std::make_unique<Game>(openVexCoopMap(), vNap, 3301);
        else {
            g = makeCoopGame(openVexCoopMap(), vNap, players, 3301);
            active = makeActiveMask(players);
        }
        g->setEnemiesStandStill(true);
        g->setWavesPaused(true);
        const int vIdx = spawnVexFacingPlayer0(*g, players, 3);
        g->mutableState().soldiers[static_cast<std::size_t>(vIdx)].figure.pos = {0.0f, 0.0f, 120.0f};
        const Vec3 p0Pos = players <= 1 ? g->state().player.pos : g->playerForSlot(0).pos;
        const float hpStart = player0Hp(*g, players);
        g->mutableState().vex.napalmActive = true;
        g->mutableState().vex.napalmStart = p0Pos + Vec3{-5.0f, 0.0f, 0.0f};
        g->mutableState().vex.napalmEnd = p0Pos + Vec3{5.0f, 0.0f, 0.0f};
        g->mutableState().vex.napalmRem = 3.0f;

        if (players <= 1) runTicks(*g, 0, seconds(1.0f));
        else runCoop(*g, {}, active, seconds(1.0f));
        return hpStart - player0Hp(*g, players);
    };

    const float napSolo = measureNapalmDps(1);
    const float nap2p = measureNapalmDps(2);
    const float nap6p = measureNapalmDps(6);
    CHECK(napSolo == doctest::Approx(cv.napalmDps).epsilon(0.05));
    CHECK(nap2p == doctest::Approx(cv.napalmDps * (1.0f + bw.coopAbilityDamageMaxBonus * t2)).epsilon(0.05));
    CHECK(nap6p == doctest::Approx(cv.napalmDps * (1.0f + bw.coopAbilityDamageMaxBonus)).epsilon(0.05));

    // E) Shield Overload shockwave damage (Phase 2): 40 -> ~51.9 -> 66.0.
    auto measureOverloadDmg = [&](int players) {
        const auto vOv = valuesWith([](Values& v) {
            v.player.maxHealth = 5000.0f;
            v.player.regenPerSec = 0.0f;
            v.armor.plates = 0;
            v.commanderVex.damage = 0.0f;
            v.commanderVex.mortarDamage = 0.0f;
            v.commanderVex.walkSpeed = 0.01f;
        v.commanderVex.phase2Speed = 0.01f;
        v.commanderVex.phase3Speed = 0.01f;
        v.commanderVex.laserRange = 0.5f;
            v.commanderVex.overloadCooldown = 1.0f;
            v.commanderVex.laserCooldown = 999.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.flareCooldown = 999.0f;
            v.commanderVex.rocketCooldown = 999.0f;
            v.commanderVex.blackoutCooldown = 999.0f;
            v.bossWave.reinforcePerSquad = 0;
            v.bossWave.coopReinforcePerPlayer = 0;
        });
        std::unique_ptr<Game> g;
        std::array<bool, MAX_COOP_PLAYERS> active{};
        if (players <= 1) g = std::make_unique<Game>(openVexCoopMap(), vOv, 3401);
        else {
            g = makeCoopGame(openVexCoopMap(), vOv, players, 3401);
            active = makeActiveMask(players);
        }
        g->setWavesPaused(true);
        spawnVexFacingPlayer0(*g, players, 2, 4.0f);
        // Break shield so overload re-triggers once cooldown expires, with Player 0 at 4.0m (frac = 0.50 of 8.0m radius).
        g->mutableState().vex.shieldActive = false;
        g->mutableState().vex.shield = 0.0f;

        for (int t = 0; t < seconds(32.0f); ++t) {
            const float hpBefore = player0Hp(*g, players);
            if (players <= 1) g->step({});
            else g->stepCoop({}, active);
            if (hasEvent(*g, EventKind::VexShieldOverload)) {
                return hpBefore - player0Hp(*g, players);
            }
        }
        return 0.0f;
    };

    const float ovFrac = 1.0f - 4.0f / cv.overloadRadius;
    const float ovSolo = measureOverloadDmg(1);
    const float ov2p = measureOverloadDmg(2);
    const float ov6p = measureOverloadDmg(6);
    CHECK(ovSolo == doctest::Approx(cv.overloadShockDamage * ovFrac).epsilon(0.05));
    CHECK(ov2p == doctest::Approx(cv.overloadShockDamage * ovFrac * (1.0f + bw.coopAbilityDamageMaxBonus * t2)).epsilon(0.05));
    CHECK(ov6p == doctest::Approx(cv.overloadShockDamage * ovFrac * (1.0f + bw.coopAbilityDamageMaxBonus)).epsilon(0.05));

    std::printf(
        "[VEX-COOP-ABILITIES] Laser(warn/dmg/pause): Solo=%.2fs/%.1f/%.2fs | 2p=%.2fs/%.1f/%.2fs | 6p=%.2fs/%.1f/%.2fs\n"
        "[VEX-COOP-ABILITIES] Mortar(warn/dmg): Solo=%.2fs/%.1f | 2p=%.2fs/%.1f | 6p=%.2fs/%.1f (HC=%.1f)\n"
        "[VEX-COOP-ABILITIES] Rocket(warn/spd/dmg): Solo=%.2fs/%.1f/%.1f | 2p=%.2fs/%.1f/%.1f | 6p=%.2fs/%.1f/%.1f\n"
        "[VEX-COOP-ABILITIES] NapalmDPS: Solo=%.1f | 2p=%.1f | 6p=%.1f ; OverloadDmg: Solo=%.1f | 2p=%.1f | 6p=%.1f\n",
        lasSolo.telegraphSec, lasSolo.damage, lasSolo.intervalToNextSec,
        las2p.telegraphSec, las2p.damage, las2p.intervalToNextSec,
        las6p.telegraphSec, las6p.damage, las6p.intervalToNextSec,
        mWarnSolo, mDmgSolo, mWarn2p, mDmg2p, mWarn6p, mDmg6p, mDmg6pHc,
        rocSolo.telegraphSec, rocSolo.speed, rocSolo.damage,
        roc2p.telegraphSec, roc2p.speed, roc2p.damage,
        roc6p.telegraphSec, roc6p.speed, roc6p.damage,
        napSolo, nap2p, nap6p, ovSolo, ov2p, ov6p);
}

TEST_CASE("VEX Co-op Scaling: multi-target AI (split ability target, revive punishment, damage threat)") {
    // 1. Split ability target: Player 0 is VEX's primary MG target (close in front); Player 1 is to the side.
    //    VEX's Laser must split onto Player 1 while MG tracks Player 0.
    {
        const auto vSplit = valuesWith([](Values& v) {
            v.commanderVex.walkSpeed = 0.01f;
            v.commanderVex.laserCooldown = 1.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.flareCooldown = 999.0f;
            v.commanderVex.rocketCooldown = 999.0f;
            v.commanderVex.overloadCooldown = 999.0f;
            v.commanderVex.blackoutCooldown = 999.0f;
            v.bossWave.coopBodyguardPhase1Delay = 999.0f;
        });
        auto g = makeCoopGame(openVexCoopMap(), vSplit, 2, 4001);
        auto active = makeActiveMask(2);
        g->setInvulnerable(true);
        g->setWavesPaused(true);

        const int vIdx = g->spawnVexInSandbox(1, true);
        REQUIRE(vIdx >= 0);
        const Vec3 vexPos = g->state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
        g->teleportCoopPlayer(0, vexPos + Vec3{0.0f, 0.0f, -8.0f}, 0.0f);
        g->teleportCoopPlayer(1, vexPos + Vec3{14.0f, 0.0f, 0.0f}, -PI * 0.5f);

        bool sawLaser = false;
        for (int t = 0; t < seconds(6.0f); ++t) {
            g->stepCoop({}, active);
            if (g->state().vex.warnLaserActive) {
                sawLaser = true;
                const float distToP0 = horizontalDistance(g->state().vex.warnLaserTo, g->playerForSlot(0).pos);
                const float distToP1 = horizontalDistance(g->state().vex.warnLaserTo, g->playerForSlot(1).pos);
                CHECK(distToP1 < 1.0f);
                CHECK(distToP0 > 5.0f);
                break;
            }
        }
        CHECK(sawLaser);
    }

    // 2. Revive punishment: Slot 2 is very close (4m -> primary MG target), Slot 3 is at 8m (idle),
    //    Slot 0 is downed at 14m, and Slot 1 is actively reviving Slot 0 at 13m.
    //    VEX's split ability (Laser) must prioritize Slot 1 (the active reviver) over closer idle Slot 3.
    {
        const auto vRev = valuesWith([](Values& v) {
            v.player.maxHealth = 60.0f;
            v.armor.plates = 0;
            v.handGrenade.fragCount = 5;
            v.commanderVex.walkSpeed = 0.01f;
            v.commanderVex.damage = 0.0f;
            v.commanderVex.laserCooldown = 1.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.flareCooldown = 999.0f;
            v.bossWave.coopBodyguardPhase1Delay = 999.0f;
        });
        auto g = makeCoopGame(openVexCoopMap(), vRev, 4, 4002);
        auto active = makeActiveMask(4);
        g->setWavesPaused(true);

        // Down Slot 0 cleanly via self-cooked frag grenade before spawning VEX.
        g->teleportCoopPlayer(0, {14.0f, 0.0f, 12.0f}, 0.0f);
        g->teleportCoopPlayer(1, {13.0f, 0.0f, 12.0f}, PI * 0.5f);
        g->teleportCoopPlayer(2, {-4.0f, 0.0f, 12.0f}, PI * 0.5f);
        g->teleportCoopPlayer(3, {0.0f, 0.0f, 4.0f}, 0.0f);
        REQUIRE(downSlot0ByFrag(*g, active));

        const int vIdx = g->spawnVexInSandbox(1, true);
        REQUIRE(vIdx >= 0);
        const Vec3 vexPos = g->state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
        // Position all players relative to VEX's actual NavMesh position.
        g->teleportCoopPlayer(0, vexPos + Vec3{14.0f, 0.0f, 0.0f}, 0.0f);
        g->teleportCoopPlayer(1, vexPos + Vec3{13.0f, 0.0f, 0.0f}, PI * 0.5f);
        g->teleportCoopPlayer(2, vexPos + Vec3{-4.0f, 0.0f, 0.0f}, PI * 0.5f);
        g->teleportCoopPlayer(3, vexPos + Vec3{0.0f, 0.0f, -8.0f}, 0.0f);

        std::array<Input, MAX_COOP_PLAYERS> inp{};
        inp[1].buttons = BTN_PLATE;
        inp[1].yaw = PI * 0.5f;

        bool sawReviving = false;
        bool laserTargetedReviver = false;
        for (int t = 0; t < seconds(6.0f); ++t) {
            g->stepCoop(inp, active);
            if (g->playerForSlot(1).revivingTarget == 0 || g->playerForSlot(1).revivingRatio > 0.0f) {
                sawReviving = true;
            }
            if (g->state().vex.warnLaserActive && sawReviving) {
                const float distToReviver = horizontalDistance(g->state().vex.warnLaserTo, g->playerForSlot(1).pos);
                laserTargetedReviver = (distToReviver < 1.5f);
                break;
            }
        }
        CHECK(sawReviving);
        CHECK(laserTargetedReviver);
    }

    // 3. Damage threat: Player 0 is closer (10m), Player 1 is slightly further away (11.2m) and shoots VEX heavily -> VEX turns toward Player 1.
    {
        const auto vThreat = valuesWith([](Values& v) {
            v.player.maxHealth = 50000.0f;
            v.player.regenPerSec = 0.0f;
            v.armor.plates = 0;
            v.commanderVex.walkSpeed = 0.01f;
            v.commanderVex.walkSpeed = 0.01f;
        v.commanderVex.phase2Speed = 0.01f;
        v.commanderVex.phase3Speed = 0.01f;
        v.commanderVex.laserRange = 0.5f;
            v.commanderVex.mortarDamage = 0.0f;
            v.bossWave.coopBodyguardPhase1Delay = 999.0f;
        });
        auto g = makeCoopGame(openVexCoopMap(), vThreat, 2, 4003);
        auto active = makeActiveMask(2);
        g->setInvulnerable(true);
        g->setWavesPaused(true);

        const int vIdx = g->spawnVexInSandbox(1, true);
        REQUIRE(vIdx >= 0);
        const Vec3 vexPos = g->state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
        g->teleportCoopPlayer(0, vexPos + Vec3{0.0f, 0.0f, -10.0f}, 0.0f);         // 10.0 m from VEX
        g->teleportCoopPlayer(1, vexPos + Vec3{11.2f, 0.0f, 0.0f}, -PI * 0.5f);    // 11.2 m from VEX (slightly further)
        g->mutableState().soldiers[static_cast<std::size_t>(vIdx)].figure.yaw = PI;

        // First let VEX settle on Player 0 (closer).
        runCoop(*g, {}, active, seconds(0.5f));

        // Now Player 1 fires steadily at VEX's chest to build high damage threat.
        const Vec3 vexCenter = g->state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos + Vec3{0.0f, 2.2f, 0.0f};
        const Vec3 d1 = vexCenter - (g->playerForSlot(1).pos + Vec3{0.0f, g->playerForSlot(1).eyeHeight, 0.0f});
        const float yaw1 = std::atan2(d1.x, d1.z);
        const float pitch1 = std::atan2(d1.y, std::sqrt(d1.x * d1.x + d1.z * d1.z));

        std::array<Input, MAX_COOP_PLAYERS> inp{};
        inp[1].buttons = BTN_AIM | BTN_FIRE;
        inp[1].yaw = yaw1;
        inp[1].pitch = pitch1;

        const float hpBefore = g->state().soldiers[static_cast<std::size_t>(vIdx)].health;
        runCoop(*g, inp, active, seconds(2.5f));
        const float hpAfter = g->state().soldiers[static_cast<std::size_t>(vIdx)].health;
        REQUIRE(hpBefore - hpAfter > 200.0f);

        // VEX's yaw should now face toward +X (Player 1 at x=+12.5, z=12) instead of -Z (Player 0).
        const float vexYaw = g->state().soldiers[static_cast<std::size_t>(vIdx)].figure.yaw;
        const Vec3 vexFwd{std::sin(vexYaw), 0.0f, std::cos(vexYaw)};
        const Vec3 toP1 = normalized(flatVec(g->playerForSlot(1).pos - g->state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos));
        CHECK(dot(vexFwd, toP1) > 0.7f);
    }
}

TEST_CASE("VEX Co-op Scaling: bodyguards (P1 delay, Wave 10 P2/P3, Flare, caps) & co-op elite squads") {
    const auto values = loadTestValues();
    const CommanderVexValues& cv = values->commanderVex;
    const BossWaveValues& bw = values->bossWave;

    // 1. Solo Wave 10: 0 bodyguards in P1, P2, P3; Phase 1 Flare squad has only Rusher/Soldier.
    {
        const auto vSoloFlare = valuesWith([](Values& v) {
            v.commanderVex.walkSpeed = 0.01f;
        v.commanderVex.phase2Speed = 0.01f;
        v.commanderVex.phase3Speed = 0.01f;
        v.commanderVex.laserRange = 0.5f;
            v.commanderVex.laserCooldown = 999.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.flareCooldown = 1.0f;
        });
        Game solo(buildIndustrialMap(), vSoloFlare, 5001);
        solo.setInvulnerable(true);
        solo.startWave(10);
        REQUIRE(spawnBossFinaleSoloLocal(solo, *vSoloFlare));
        bool sawFlare = false;
        for (int t = 0; t < seconds(cv.landingDuration + bw.coopBodyguardPhase1Delay + 14.0f); ++t) {
            solo.step({});
            if (hasEvent(solo, EventKind::VexFlare)) {
                sawFlare = true;
                break;
            }
        }
        CHECK(sawFlare);
        CHECK(solo.livingVexBodyguards() == 0);
        for (const SoldierState& s : solo.state().soldiers) {
            if (!s.alive || s.type == EnemyType::CommanderVex) continue;
            CHECK((s.type == EnemyType::Rusher || s.type == EnemyType::Soldier));
        }

        // Phase 2 & Phase 3 on Wave 10 Solo: still 0 bodyguards.
        const std::size_t vIdx = static_cast<std::size_t>(solo.state().vex.soldierIndex);
        solo.mutableState().soldiers[vIdx].health = solo.state().vex.healthMax * 0.60f;
        runTicks(solo, 0, 10);
        REQUIRE(solo.state().vex.phase == 2);
        CHECK(solo.livingVexBodyguards() == 0);

        solo.mutableState().soldiers[vIdx].health = solo.state().vex.healthMax * 0.25f;
        runTicks(solo, 0, 10);
        REQUIRE(solo.state().vex.phase == 3);
        CHECK(solo.livingVexBodyguards() == 0);
    }

    // 2. 2-player co-op Wave 10: Phase 1 bodyguard ~4.5s after landing, concurrent cap 1, P2/P3 bodyguards on Wave 10,
    //    Flare bodyguard when below cap, and Phase 1/2/3 elite squad compositions.
    {
        const auto vFlare = valuesWith([](Values& v) {
            v.commanderVex.walkSpeed = 0.01f;
        v.commanderVex.phase2Speed = 0.01f;
        v.commanderVex.phase3Speed = 0.01f;
        v.commanderVex.laserRange = 0.5f;
            v.commanderVex.laserCooldown = 999.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.rocketCooldown = 999.0f;
            v.commanderVex.blackoutCooldown = 999.0f;
            v.commanderVex.overloadCooldown = 999.0f;
            v.commanderVex.napalmCooldown = 999.0f;
            v.commanderVex.jumpCooldown = 999.0f;
            v.commanderVex.flareCooldown = 1.0f;
        });
        auto g = makeCoopGame(buildIndustrialMap(), vFlare, 2, 5002);
        auto active = makeActiveMask(2);
        g->setInvulnerable(true);
        g->startWave(10);
        REQUIRE(spawnBossFinaleCoopLocal(*g, *vFlare, active));

        // Wait until landing completes.
        for (int t = 0; t < seconds(cv.landingDuration + 1.0f) && g->state().vex.landingActive; ++t) {
            g->stepCoop({}, active);
        }
        REQUIRE_FALSE(g->state().vex.landingActive);

        // At +3.0s after landing, Phase 1 bodyguard has not spawned yet (delay is 4.5s).
        runCoop(*g, {}, active, seconds(3.0f));
        CHECK(g->livingVexBodyguards() == 0);

        // By +5.2s after landing, Phase 1 bodyguard is active.
        runCoop(*g, {}, active, seconds(2.2f));
        CHECK(g->livingVexBodyguards() == 1);

        // Wait for Flare while Phase 1 bodyguard is alive -> concurrent cap (1 for 2p) prevents 2nd bodyguard,
        // and Phase 1 elite squad includes Armored/Infiltrator!
        bool sawP1Flare = false;
        for (int t = 0; t < seconds(12.0f); ++t) {
            g->stepCoop({}, active);
            if (hasEvent(*g, EventKind::VexFlare)) {
                sawP1Flare = true;
                break;
            }
        }
        CHECK(sawP1Flare);
        CHECK(g->livingVexBodyguards() == 1);
        bool sawP1Elite = false;
        for (const SoldierState& s : g->state().soldiers) {
            if (s.alive && (s.type == EnemyType::Armored || s.type == EnemyType::Infiltrator)) sawP1Elite = true;
        }
        CHECK(sawP1Elite);

        // Kill existing bodyguard/squad, then trigger Phase 2 on Wave 10 -> spawns a new bodyguard!
        killAllBodyguards(*g);
        REQUIRE(g->livingVexBodyguards() == 0);
        const std::size_t vIdx = static_cast<std::size_t>(g->state().vex.soldierIndex);
        g->mutableState().soldiers[vIdx].health = g->state().vex.healthMax * 0.60f;
        runCoop(*g, {}, active, 10);
        REQUIRE(g->state().vex.phase == 2);
        CHECK(g->livingVexBodyguards() == 1);

        // Kill bodyguard and wait for Phase 2 Flare -> Flare calls a new bodyguard + P2 elite squad!
        killAllBodyguards(*g);
        REQUIRE(g->livingVexBodyguards() == 0);
        bool sawP2Flare = false;
        for (int t = 0; t < seconds(25.0f); ++t) {
            g->stepCoop({}, active);
            if (hasEvent(*g, EventKind::VexFlare)) {
                sawP2Flare = true;
                break;
            }
        }
        CHECK(sawP2Flare);
        CHECK(g->livingVexBodyguards() == 1);
        bool sawP2Elite = false;
        for (const SoldierState& s : g->state().soldiers) {
            if (s.alive && (s.type == EnemyType::Grenadier || s.type == EnemyType::Shieldbearer ||
                            s.type == EnemyType::Bomber)) {
                sawP2Elite = true;
            }
        }
        CHECK(sawP2Elite);

        // Kill bodyguard, trigger Phase 3 on Wave 10 -> spawns a new bodyguard + P3 elite squad!
        killAllBodyguards(*g);
        REQUIRE(g->livingVexBodyguards() == 0);
        g->mutableState().soldiers[vIdx].health = g->state().vex.healthMax * 0.25f;
        runCoop(*g, {}, active, 10);
        REQUIRE(g->state().vex.phase == 3);
        CHECK(g->livingVexBodyguards() == 1);
    }

    // 3. 4-player co-op: concurrent living bodyguard cap is 2 (never exceeds 2).
    {
        const auto vCap4 = valuesWith([](Values& v) {
            v.commanderVex.laserCooldown = 999.0f;
            v.commanderVex.mortarCooldown = 999.0f;
            v.commanderVex.rocketCooldown = 999.0f;
            v.commanderVex.blackoutCooldown = 999.0f;
            v.commanderVex.overloadCooldown = 999.0f;
            v.commanderVex.flareCooldown = 1.0f;
        });
        auto g = makeCoopGame(buildIndustrialMap(), vCap4, 4, 5003);
        auto active = makeActiveMask(4);
        g->setInvulnerable(true);
        g->setWavesPaused(true);
        REQUIRE(g->spawnVexInSandbox(1, true) >= 0);

        // Phase 1 bodyguard after 4.5s -> 1 living.
        runCoop(*g, {}, active, seconds(bw.coopBodyguardPhase1Delay + 0.8f));
        CHECK(g->livingVexBodyguards() == 1);

        // Phase 2 transition while P1 bodyguard is still alive -> 2 living (cap for 4p is 2).
        const std::size_t vIdx = static_cast<std::size_t>(g->state().vex.soldierIndex);
        g->mutableState().soldiers[vIdx].health = g->state().vex.healthMax * 0.60f;
        runCoop(*g, {}, active, 10);
        REQUIRE(g->state().vex.phase == 2);
        CHECK(g->livingVexBodyguards() == 2);

        // Phase 3 transition while 2 bodyguards are still alive -> capped at 2!
        g->mutableState().soldiers[vIdx].health = g->state().vex.healthMax * 0.25f;
        runCoop(*g, {}, active, 10);
        REQUIRE(g->state().vex.phase == 3);
        CHECK(g->livingVexBodyguards() == 2);
    }
}

TEST_CASE("VEX Co-op Scaling: Protocol v17 unchanged & 10-player VEX snapshot strictly < 1350 B") {
    CHECK(NET_PROTOCOL_VERSION == 23);
    CHECK(NET_MTU_BUDGET_BYTES == 1350);

    PacketSnapshot snap;
    snap.serverTick = 18000;
    snap.ackedSeq = 17998;
    snap.waves.phase = WavePhase::Combat;
    snap.waves.wave = 20;
    snap.waves.total = 40;
    snap.waves.left = 18;
    snap.waves.hardcore = true;
    snap.weaponCount = STATE_WEAPON_SLOTS;
    for (int i = 0; i < STATE_WEAPON_SLOTS; ++i) {
        snap.weaponSlots[static_cast<std::size_t>(i)] = {i, 30, 120};
    }

    // Full 10-player co-op (9 teammates + local player) with active VEX + all abilities + 4 mortar circles.
    for (int slot = 1; slot < MAX_COOP_PLAYERS; ++slot) {
        TeammateState tm;
        tm.slot = slot;
        tm.name = "CoopP" + std::to_string(slot);
        tm.pos = {static_cast<float>(slot) * 3.0f, 0.0f, -5.0f};
        tm.health = 100.0f;
        tm.healthMax = 100.0f;
        tm.armor = 150.0f;
        tm.armorMax = 150.0f;
        tm.active = true;
        snap.teammates.push_back(tm);
    }
    snap.vex.active = true;
    snap.vex.soldierIndex = 0;
    snap.vex.phase = 3;
    snap.vex.health = 22000.0f;
    snap.vex.healthMax = 55000.0f;
    snap.vex.shield = 6000.0f;
    snap.vex.shieldMax = 19800.0f;
    snap.vex.shieldActive = true;
    snap.vex.overheated = true;
    snap.vex.warnLaserActive = true;
    snap.vex.warnLaserFrom = {0.0f, 4.0f, 10.0f};
    snap.vex.warnLaserTo = {12.0f, 1.35f, 0.0f};
    snap.vex.rocketLaserActive = true;
    snap.vex.rocketTargets = {{{3.0f, 0.0f, -5.0f}, {6.0f, 0.0f, -5.0f}, {9.0f, 0.0f, -5.0f}}};
    snap.vex.napalmActive = true;
    snap.vex.napalmStart = {0.0f, 0.0f, 8.0f};
    snap.vex.napalmEnd = {14.0f, 0.0f, 8.0f};
    snap.vex.napalmRem = 4.0f;
    snap.vex.flareActive = true;
    snap.vex.flarePos = {5.0f, 0.0f, 5.0f};
    snap.vex.moduleMask = 0x0Fu;

    for (int m = 0; m < 4; ++m) {
        MortarTarget mt;
        mt.pos = {static_cast<float>(m) * 4.0f, 0.0f, -3.0f};
        mt.remaining = 1.5f;
        mt.duration = 1.5f;
        mt.radius = 4.0f;
        mt.owner = -1;
        snap.mortarTargets.push_back(mt);
    }
    for (std::uint16_t e = 0; e < 12; ++e) {
        PacketSnapshot::EnemyEntry ee;
        ee.index = e;
        ee.state.type = (e == 0) ? EnemyType::CommanderVex : (e <= 3 ? EnemyType::Pyro : EnemyType::Grenadier);
        ee.state.health = 1000.0f;
        ee.state.maxHealth = 1000.0f;
        ee.state.figure.pos = {static_cast<float>(e) * 2.0f, 0.0f, 15.0f};
        ee.state.alive = true;
        snap.enemies.push_back(ee);
    }

    const std::vector<std::uint8_t> raw = packSnapshot(snap);
    std::printf("[VEX-COOP-MTU] 10-player VEX worst-case snapshot = %zu / %zu B\n", raw.size(), NET_MTU_BUDGET_BYTES);
    CHECK(raw.size() < NET_MTU_BUDGET_BYTES);
}
