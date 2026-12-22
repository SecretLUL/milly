// Automated tests for 1v1 PvP Duel Mode (Killhouse, balance, round flow,
// Mirror Random Weapon, separate PvP progression, Protocol v17, and local 2-client server).
#include "core/account.h"
#include "core/coop_server.h"
#include "core/game.h"
#include "core/map.h"
#include "core/net.h"
#include "core/progress.h"
#include "core/tick.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

std::shared_ptr<const milly::Values> testValues() {
    static std::shared_ptr<const milly::Values> cache;
    if (!cache) {
        std::string error;
        auto v = milly::loadValues(std::string(MILLY_SOURCE_DIR) + "/config", &error);
        REQUIRE_MESSAGE(v.has_value(), error);
        cache = std::make_shared<const milly::Values>(*v);
    }
    return cache;
}

std::string readTextFile(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

TEST_CASE("PvP config: pvp.toml loads cleanly, validates keys, and keeps PvE checksum unchanged") {
    using namespace milly;
    const Values& v = *testValues();

    CHECK(v.pvp.maxHealth == doctest::Approx(100.0f));
    CHECK(v.pvp.armorEnabled == false);
    CHECK(v.pvp.autoHeal == false);
    CHECK(v.pvp.killstreaksEnabled == false);
    CHECK(v.pvp.fieldEnabled == false);
    CHECK(v.pvp.lethalCount == 1);
    CHECK(v.pvp.tacticalCount == 1);
    CHECK(v.pvp.stimHeal == doctest::Approx(40.0f));
    CHECK(v.pvp.roundsToWin == 7);
    CHECK(v.pvp.freezeTime == doctest::Approx(3.0f));
    CHECK(v.pvp.roundTime == doctest::Approx(60.0f));
    CHECK(v.pvp.overtimeTime == doctest::Approx(15.0f));
    CHECK(v.pvp.captureTime == doctest::Approx(3.0f));
    CHECK(v.pvp.mirrorSwapRounds == 2);
    CHECK(v.pvp.headFactorCap == doctest::Approx(1.55f));
    CHECK(v.pvp.knifeFrontDamage == doctest::Approx(65.0f));
    CHECK(v.pvp.knifeBackstabDamage >= 100.0f);
    CHECK(v.pvp.knifeHeavyDamage >= 100.0f);
    CHECK(v.pvp.killXp == 200);
    CHECK(v.pvp.headshotBonusXp == 50);
    CHECK(v.pvp.roundWinXp == 100);
    CHECK(v.pvp.matchWinXp == 500);

    // Modifying pvp.toml does NOT change the PvE simulation checksum (FILES_IN_CHECKSUM = 6).
    const std::string cfg = std::string(MILLY_SOURCE_DIR) + "/config/";
    const std::string pToml = readTextFile(cfg + "player.toml");
    const std::string wToml = readTextFile(cfg + "weapons.toml");
    const std::string eToml = readTextFile(cfg + "enemies.toml");
    const std::string aToml = readTextFile(cfg + "attachments.toml");
    const std::string waToml = readTextFile(cfg + "waves.toml");
    const std::string pkToml = readTextFile(cfg + "perks.toml");
    const std::string prToml = readTextFile(cfg + "progress.toml");
    const std::string pvpToml = readTextFile(cfg + "pvp.toml");

    std::string err;
    std::string altPvp = pvpToml;
    const std::size_t pos = altPvp.find("rounds_to_win");
    REQUIRE(pos != std::string::npos);
    const std::size_t eq = altPvp.find('7', pos);
    REQUIRE(eq != std::string::npos);
    altPvp[eq] = '5';
    auto v2 = loadValuesFromText(pToml, wToml, eToml, aToml, &err, &waToml, &pkToml, &prToml, &altPvp);
    REQUIRE_MESSAGE(v2.has_value(), err);
    CHECK(v2->pvp.roundsToWin == 5);
    CHECK(v2->checksum == v.checksum);

    // Unknown key in pvp.toml fails strict validation.
    err.clear();
    const std::string badPvp = pvpToml + "\nunknown_pvp_key = 123\n";
    auto bad = loadValuesFromText(pToml, wToml, eToml, aToml, &err, &waToml, &pkToml, &prToml, &badPvp);
    CHECK_FALSE(bad.has_value());
    CHECK_FALSE(err.empty());
}

TEST_CASE("Killhouse indoor map: 180-degree symmetry, clear spawns, blocked spawn LOS & center zone") {
    using namespace milly;
    const Map m = buildKillhouseMap();

    CHECK(m.pvp);
    CHECK(!m.waves);
    CHECK(m.blocks.size() > 20);

    // Spawns are strictly 180-degree rotationally symmetric around (0, 0).
    CHECK(m.pvpSpawns[0].x == doctest::Approx(-m.pvpSpawns[1].x));
    CHECK(m.pvpSpawns[0].z == doctest::Approx(-m.pvpSpawns[1].z));
    CHECK(m.pvpSpawns[0].y == doctest::Approx(0.0f));
    CHECK(m.pvpSpawns[1].y == doctest::Approx(0.0f));

    // Every structural block in Killhouse has a 180-degree symmetric twin (or is centered at 0,0).
    for (const Block& b : m.blocks) {
        if (b.kind == BlockKind::Marker) continue;
        bool hasTwin = false;
        for (const Block& o : m.blocks) {
            if (std::fabs(b.center.x + o.center.x) < 0.02f &&
                std::fabs(b.center.z + o.center.z) < 0.02f &&
                std::fabs(b.center.y - o.center.y) < 0.02f &&
                std::fabs(b.size.x - o.size.x) < 0.02f &&
                std::fabs(b.size.y - o.size.y) < 0.02f &&
                std::fabs(b.size.z - o.size.z) < 0.02f) {
                hasTwin = true;
                break;
            }
        }
        CHECK_MESSAGE(hasTwin, "Asymmetric block at (" << b.center.x << ", " << b.center.y << ", " << b.center.z << ")");
    }

    // Both spawns have clean physics standing clearance.
    Game g(m, testValues(), 42);
    CHECK(g.physics().characterFits(m.pvpSpawns[0], false));
    CHECK(g.physics().characterFits(m.pvpSpawns[1], false));

    // Direct spawn-to-spawn line-of-sight at eye height is blocked (prevents instant spawn sniping).
    const Vec3 eye0 = m.pvpSpawns[0] + Vec3{0.0f, 1.6f, 0.0f};
    const Vec3 eye1 = m.pvpSpawns[1] + Vec3{0.0f, 1.6f, 0.0f};
    const Vec3 diff = eye1 - eye0;
    const float dist = length(diff);
    const Vec3 dir = diff * (1.0f / dist);
    bool blocked = false;
    for (const Block& b : m.blocks) {
        if (b.kind == BlockKind::Marker) continue;
        const float d = rayHitsBox(eye0, dir, b.modelMatrix());
        if (d >= 0.0f && d < dist - 0.1f) {
            blocked = true;
            break;
        }
    }
    CHECK(blocked);

    // Center platform exists at killhouse::ZONE_FLOOR_Y and supports a standing player.
    const Vec3 platStand{0.0f, killhouse::ZONE_FLOOR_Y + 0.02f, 0.0f};
    CHECK(g.physics().characterFits(platStand, false));
}

TEST_CASE("PvP combat: bans, 100 HP/0 armor, 1+1 grenades, Stim +40, real gunplay, Knife & compass blip") {
    using namespace milly;
    const auto values = testValues();
    const Values& v = *values;

    // 1. Loadout sanitization removes banned weapons, underbarrel GL, and Claymore without mutating original.
    Loadout banned;
    banned.primary = WeaponClass::Rpg;
    banned.secondary = WeaponClass::Pistol;
    banned.special = WeaponClass::Flamethrower;
    banned.lethal = LethalKind::Claymore;
    banned.tactical = TacticalKind::Stim;
    banned.buildOf(WeaponClass::AssaultRifle).in(Slot::Underbarrel) = "ub_grenade";
    banned.perks = {"grenade_belt", "quick_hands", "tough"};

    const Loadout safe = Game::sanitizePvpLoadout(banned, v);
    CHECK(safe.primary == WeaponClass::AssaultRifle);
    CHECK(!Game::isPvpBannedWeapon(safe.special));
    CHECK(safe.lethal == LethalKind::Frag);
    CHECK(safe.tactical == TacticalKind::Stim);
    CHECK(safe.buildOf(WeaponClass::AssaultRifle).in(Slot::Underbarrel).empty());
    CHECK(banned.primary == WeaponClass::Rpg);
    CHECK(banned.lethal == LethalKind::Claymore);

    // 2. Live 2-player PvP match: 100 HP, 0 armor, 1+1 grenades (ignoring Grenade Belt), Freeze lock,
    //    real AR body shot + unsuppressed compass blip, no auto-heal, Stim +40 HP, and instant death (no downed).
    Game g(buildKillhouseMap(), values, 101, safe);
    g.enableCoop(true);
    g.enablePvp1v1(false);
    REQUIRE(g.addCoopPlayer(0, "Alpha", safe));
    REQUIRE(g.addCoopPlayer(1, "Bravo", safe));
    g.startPvpMatch();

    const GameState init0 = g.stateForPlayer(0);
    CHECK(init0.pvp.active);
    CHECK(init0.pvp.phase == PvpPhase::Freeze);
    CHECK(init0.player.health == doctest::Approx(100.0f));
    CHECK(init0.player.healthMax == doctest::Approx(100.0f));
    CHECK(init0.player.armor == doctest::Approx(0.0f));
    CHECK(init0.player.armorMax == doctest::Approx(0.0f));
    CHECK(init0.player.sparePlates == 0);
    CHECK(init0.player.fragGrenades == 1);
    CHECK(init0.player.tacticalGrenades == 1);

    std::array<Input, MAX_COOP_PLAYERS> inp{};
    std::array<bool, MAX_COOP_PLAYERS> act{};
    act[0] = true;
    act[1] = true;

    // During Freeze, movement & firing are locked.
    const Vec3 startPos0 = init0.player.pos;
    inp[0].buttons = BTN_FORWARD | BTN_FIRE;
    for (int i = 0; i < 60; ++i) g.stepCoop(inp, act);
    CHECK(length(g.stateForPlayer(0).player.pos - startPos0) < 0.05f);
    CHECK(g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze);

    // Advance past 3.0 s freeze -> Combat phase.
    inp[0].buttons = 0;
    for (int i = 0; i < 150; ++i) g.stepCoop(inp, act);
    REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Combat);

    // Place Alpha & Bravo facing each other in the north spawn hall (clear line of sight, 5 m apart).
    const Vec3 posA{0.0f, 0.0f, -8.5f};
    const Vec3 posB{0.0f, 0.0f, -3.5f};
    g.teleportCoopPlayer(0, posA, 0.0f);  // facing +Z toward Bravo
    g.teleportCoopPlayer(1, posB, PI);    // facing -Z toward Alpha
    inp[0].yaw = 0.0f;
    inp[0].pitch = -0.08f; // chest level at 5 m
    inp[1].yaw = PI;
    inp[1].pitch = 0.0f;

    // Alpha fires 1 unsuppressed AR shot -> hits Bravo for CoD TTK body damage (~25-35 dmg) & sets red compass blip!
    inp[0].buttons = BTN_AIM | BTN_FIRE;
    g.stepCoop(inp, act);
    inp[0].buttons = 0;
    g.stepCoop(inp, act);
    const GameState bravoHit1 = g.stateForPlayer(1);
    const float dmg1 = 100.0f - bravoHit1.player.health;
    CHECK(dmg1 >= 18.0f);
    CHECK(dmg1 <= 45.0f); // AR takes 3-5 body hits, never 1-shots!
    CHECK(bravoHit1.pvp.enemyShotBlipTimer > 1.0f); // Unsuppressed shot triggers red compass blip!

    // Wait 6 seconds -> NO automatic health regeneration in PvP!
    const float hpAfterHit = bravoHit1.player.health;
    for (int i = 0; i < 360; ++i) g.stepCoop(inp, act);
    CHECK(g.stateForPlayer(1).player.health == doctest::Approx(hpAfterHit));

    // Bravo takes a second shot, then uses Stim -> heals +40 HP (capped at 100) and consumes the 1 tactical!
    inp[0].buttons = BTN_AIM | BTN_FIRE;
    g.stepCoop(inp, act);
    inp[0].buttons = 0;
    g.stepCoop(inp, act);
    const float hpBeforeStim = g.stateForPlayer(1).player.health;
    REQUIRE(hpBeforeStim < 65.0f);
    inp[1].buttons = BTN_TACTICAL;
    g.stepCoop(inp, act);
    inp[1].buttons = 0;
    for (int i = 0; i < 90; ++i) g.stepCoop(inp, act);
    CHECK(g.stateForPlayer(1).player.health == doctest::Approx(std::min(100.0f, hpBeforeStim + 40.0f)));
    CHECK(g.stateForPlayer(1).player.tacticalGrenades == 0);

    // Alpha keeps firing until Bravo dies -> instant death (NO downed state!), round ends immediately!
    inp[0].buttons = BTN_AIM | BTN_FIRE;
    for (int i = 0; i < 90 && g.stateForPlayer(0).pvp.phase == PvpPhase::Combat; ++i) {
        g.stepCoop(inp, act);
    }
    inp[0].buttons = 0;
    const GameState bravoDead = g.stateForPlayer(1);
    CHECK(bravoDead.player.dead);
    CHECK(!bravoDead.player.downed);
    CHECK(bravoDead.pvp.phase == PvpPhase::RoundEnd);
    CHECK(bravoDead.pvp.roundWinner == 0);
    CHECK(bravoDead.pvp.score[0] == 1);
    CHECK(bravoDead.pvp.deaths[1] == 1);
    CHECK(bravoDead.pvp.killerSlot == 0);
    CHECK(bravoDead.pvp.killerRemainingHp == doctest::Approx(100.0f));

    // 3. Sniper 1-shot torso & suppressed weapon leaves opponent compass blip silent!
    {
        Loadout snpLo;
        snpLo.primary = WeaponClass::Sniper;
        snpLo.secondary = WeaponClass::Pistol;
        snpLo.buildOf(WeaponClass::Sniper).in(Slot::Muzzle) = "silencer";
        sanitize(snpLo, v);

        Game gs(buildKillhouseMap(), values, 102, snpLo);
        gs.enableCoop(true);
        gs.enablePvp1v1(false);
        REQUIRE(gs.addCoopPlayer(0, "SniperA", snpLo));
        REQUIRE(gs.addCoopPlayer(1, "TargetB", safe));
        gs.startPvpMatch();
        for (int i = 0; i < 200 && gs.stateForPlayer(0).pvp.phase == PvpPhase::Freeze; ++i) gs.stepCoop(inp, act);
        REQUIRE(gs.stateForPlayer(0).pvp.phase == PvpPhase::Combat);

        gs.teleportCoopPlayer(0, {0.0f, 0.0f, -8.5f}, 0.0f);
        gs.teleportCoopPlayer(1, {0.0f, 0.0f, -4.0f}, PI);
        inp[0].yaw = 0.0f;
        inp[0].pitch = -0.06f; // upper torso
        inp[0].buttons = BTN_AIM;
        for (int i = 0; i < 25; ++i) gs.stepCoop(inp, act); // fully ADS
        inp[0].buttons = BTN_AIM | BTN_FIRE;
        gs.stepCoop(inp, act);
        inp[0].buttons = 0;
        gs.stepCoop(inp, act);
        const GameState tState = gs.stateForPlayer(1);
        CHECK(tState.player.dead); // Sniper 1-shots torso in PvP!
        CHECK(tState.pvp.enemyShotBlipTimer == doctest::Approx(0.0f)); // Suppressed stays off compass!
    }

    // 4. Knife rules: front quick stab = ~65 dmg (survives), backstab = 1-hit kill!
    {
        Game gk(buildKillhouseMap(), values, 103, safe);
        gk.enableCoop(true);
        gk.enablePvp1v1(false);
        REQUIRE(gk.addCoopPlayer(0, "Knifer", safe));
        REQUIRE(gk.addCoopPlayer(1, "Target", safe));
        gk.startPvpMatch();
        std::array<Input, MAX_COOP_PLAYERS> ki{};
        for (int i = 0; i < 200 && gk.stateForPlayer(0).pvp.phase == PvpPhase::Freeze; ++i) gk.stepCoop(ki, act);
        REQUIRE(gk.stateForPlayer(0).pvp.phase == PvpPhase::Combat);

        // Front quick stab: facing each other at 1.2 m -> ~65 dmg (2 hits needed from front).
        gk.teleportCoopPlayer(0, {0.0f, 0.0f, -8.0f}, 0.0f);
        gk.teleportCoopPlayer(1, {0.0f, 0.0f, -6.8f}, PI);
        ki[0].yaw = 0.0f;
        ki[1].yaw = PI;
        ki[0].buttons = BTN_KNIFE;
        for (int i = 0; i < 12; ++i) gk.stepCoop(ki, act);
        ki[0].buttons = 0;
        for (int i = 0; i < 25; ++i) gk.stepCoop(ki, act);
        const GameState frontHit = gk.stateForPlayer(1);
        CHECK(!frontHit.player.dead);
        CHECK(frontHit.player.health == doctest::Approx(35.0f).epsilon(1.0));

        // Now wait cooldown, turn target around so knifer is behind target's back -> backstab 1-hit kill!
        for (int i = 0; i < 60; ++i) gk.stepCoop(ki, act);
        gk.teleportCoopPlayer(0, {0.0f, 0.0f, -8.0f}, 0.0f);
        gk.teleportCoopPlayer(1, {0.0f, 0.0f, -6.8f}, 0.0f); // same facing (+Z) = knifer is directly behind!
        ki[1].yaw = 0.0f;
        ki[0].buttons = BTN_KNIFE;
        for (int i = 0; i < 12; ++i) gk.stepCoop(ki, act);
        ki[0].buttons = 0;
        for (int i = 0; i < 20; ++i) gk.stepCoop(ki, act);
        CHECK(gk.stateForPlayer(1).player.dead);
        CHECK(gk.stateForPlayer(1).pvp.phase == PvpPhase::RoundEnd);
        CHECK(gk.stateForPlayer(1).pvp.killerSource == KillSource::Knife);
    }
}

TEST_CASE("PvP 1v1 round flow: side swap, First-to-7, Overtime tiebreaker & Mirror Random Weapon") {
    using namespace milly;
    const auto values = testValues();
    Loadout lo;
    lo.primary = WeaponClass::Sniper; // 1-shot torso for crisp deterministic round wins
    lo.secondary = WeaponClass::Pistol;

    // --- Part A: Side swap & First to 7 ---
    {
        auto fastVals = std::make_shared<Values>(*values);
        fastVals->pvp.freezeTime = 0.25f;
        fastVals->pvp.roundEndTime = 0.25f;

        Game g(buildKillhouseMap(), fastVals, 202, lo);
        g.enableCoop(true);
        g.enablePvp1v1(false);
        REQUIRE(g.addCoopPlayer(0, "P0", lo));
        REQUIRE(g.addCoopPlayer(1, "P1", lo));
        g.startPvpMatch();

        std::array<Input, MAX_COOP_PLAYERS> inp{};
        std::array<bool, MAX_COOP_PLAYERS> act{};
        act[0] = true;
        act[1] = true;

        const float r1SpawnZ0 = g.stateForPlayer(0).player.pos.z;
        for (int r = 1; r <= 7; ++r) {
            for (int t = 0; t < 40 && g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze; ++t) g.stepCoop(inp, act);
            REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Combat);
            if (r == 2) {
                CHECK(g.stateForPlayer(0).player.pos.z * r1SpawnZ0 < 0.0f);
                CHECK(g.stateForPlayer(0).pvp.sidesSwapped);
            }
            // P0 eliminates P1 cleanly with 1 sniper shot.
            g.teleportCoopPlayer(0, {0.0f, 0.0f, -8.5f}, 0.0f);
            g.teleportCoopPlayer(1, {0.0f, 0.0f, -4.0f}, PI);
            inp[0].yaw = 0.0f;
            inp[0].pitch = -0.06f;
            inp[0].buttons = BTN_AIM;
            for (int t = 0; t < 25; ++t) g.stepCoop(inp, act);
            inp[0].buttons = BTN_AIM | BTN_FIRE;
            g.stepCoop(inp, act);
            inp[0].buttons = 0;
            g.stepCoop(inp, act);

            CHECK(g.stateForPlayer(0).pvp.score[0] == r);
            if (r < 7) {
                CHECK(g.stateForPlayer(0).pvp.phase == PvpPhase::RoundEnd);
                for (int t = 0; t < 40 && g.stateForPlayer(0).pvp.phase == PvpPhase::RoundEnd; ++t) g.stepCoop(inp, act);
                CHECK(g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze);
                CHECK(g.stateForPlayer(0).pvp.round == r + 1);
            } else {
                CHECK(g.stateForPlayer(0).pvp.phase == PvpPhase::MatchEnd);
                CHECK(g.stateForPlayer(0).pvp.matchWinner == 0);
                const float matchEndTime = g.stateForPlayer(0).waves.time;
                CHECK(matchEndTime > 0.0f);
                for (int t = 0; t < 180; ++t) g.stepCoop(inp, act);
                CHECK(g.stateForPlayer(0).pvp.phase == PvpPhase::MatchEnd);
                CHECK(g.stateForPlayer(0).waves.time == doctest::Approx(matchEndTime));
                CHECK(g.stateForPlayer(1).waves.time == doctest::Approx(matchEndTime));
            }
        }
    }

    // --- Part A2: Cancelled match freezes waves.time and startPvpMatch resets it ---
    {
        auto fastVals = std::make_shared<Values>(*values);
        fastVals->pvp.freezeTime = 0.25f;

        Game g(buildKillhouseMap(), fastVals, 203, lo);
        g.enableCoop(true);
        g.enablePvp1v1(false);
        REQUIRE(g.addCoopPlayer(0, "P0", lo));
        REQUIRE(g.addCoopPlayer(1, "P1", lo));
        g.startPvpMatch();

        std::array<Input, MAX_COOP_PLAYERS> inp{};
        std::array<bool, MAX_COOP_PLAYERS> act{};
        act[0] = true;
        act[1] = true;
        for (int t = 0; t < 40 && g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze; ++t) g.stepCoop(inp, act);
        REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Combat);

        g.cancelPvpMatch();
        REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::MatchEnd);
        const float cancelTime = g.stateForPlayer(0).waves.time;
        CHECK(cancelTime > 0.0f);
        for (int t = 0; t < 120; ++t) g.stepCoop(inp, act);
        CHECK(g.stateForPlayer(0).waves.time == doctest::Approx(cancelTime));
        CHECK(g.stateForPlayer(1).waves.time == doctest::Approx(cancelTime));

        g.startPvpMatch();
        CHECK(g.stateForPlayer(0).waves.time == doctest::Approx(0.0f));
    }

    // --- Part B: Overtime tiebreaker (Draw on equal HP, Contested pause, 3 s Uncontested Zone Capture) ---
    {
        auto fastVals = std::make_shared<Values>(*values);
        fastVals->pvp.freezeTime = 0.2f;
        fastVals->pvp.roundTime = 0.4f;
        fastVals->pvp.overtimeTime = 0.9f;
        fastVals->pvp.captureTime = 0.35f;
        fastVals->pvp.roundEndTime = 0.2f;

        Game g(buildKillhouseMap(), fastVals, 303, lo);
        g.enableCoop(true);
        g.enablePvp1v1(false);
        REQUIRE(g.addCoopPlayer(0, "P0", lo));
        REQUIRE(g.addCoopPlayer(1, "P1", lo));
        g.startPvpMatch();

        std::array<Input, MAX_COOP_PLAYERS> inp{};
        std::array<bool, MAX_COOP_PLAYERS> act{};
        act[0] = true;
        act[1] = true;

        // Round 1: Neither takes damage nor captures -> Overtime expires with equal HP -> Draw (0-0)!
        for (int t = 0; t < 180 && g.stateForPlayer(0).pvp.phase != PvpPhase::RoundEnd; ++t) g.stepCoop(inp, act);
        REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::RoundEnd);
        CHECK(g.stateForPlayer(0).pvp.roundReason == PvpRoundReason::Draw);
        CHECK(g.stateForPlayer(0).pvp.roundWinner == -1);
        CHECK(g.stateForPlayer(0).pvp.score[0] == 0);
        CHECK(g.stateForPlayer(0).pvp.score[1] == 0);

        // Advance to Round 2 Overtime.
        for (int t = 0; t < 120 && g.stateForPlayer(0).pvp.phase != PvpPhase::Overtime; ++t) g.stepCoop(inp, act);
        REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Overtime);

        // Both players step onto the center platform -> CONTESTED (progress paused at 0)!
        g.teleportCoopPlayer(0, {-0.8f, killhouse::ZONE_FLOOR_Y + 0.02f, 0.0f}, 0.0f);
        g.teleportCoopPlayer(1, {0.8f, killhouse::ZONE_FLOOR_Y + 0.02f, 0.0f}, PI);
        for (int t = 0; t < 10; ++t) g.stepCoop(inp, act);
        CHECK(g.stateForPlayer(0).pvp.captureContested);
        CHECK(g.stateForPlayer(0).pvp.captureProgress == doctest::Approx(0.0f));

        // Move P1 off the platform -> P0 captures uncontested and wins via ZoneCapture!
        g.teleportCoopPlayer(1, {0.0f, 0.0f, 8.5f}, PI);
        for (int t = 0; t < 40 && g.stateForPlayer(0).pvp.phase == PvpPhase::Overtime; ++t) g.stepCoop(inp, act);
        REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::RoundEnd);
        CHECK(g.stateForPlayer(0).pvp.roundReason == PvpRoundReason::ZoneCapture);
        CHECK(g.stateForPlayer(0).pvp.roundWinner == 0);
        CHECK(g.stateForPlayer(0).pvp.score[0] == 1);
    }

    // --- Part C: Mirror Random Weapon gives identical allowed kit with no perks, rotating every 2 rounds ---
    {
        Game gm(buildKillhouseMap(), values, 9999, lo);
        gm.enableCoop(true);
        gm.enablePvp1v1(true);
        const Loadout kit1 = gm.generatePvpMirrorLoadout(1);
        const Loadout kit2 = gm.generatePvpMirrorLoadout(2);
        const Loadout kit3 = gm.generatePvpMirrorLoadout(3);
        CHECK(toTextEquipped(kit1) == toTextEquipped(kit2)); // same kit for rounds 1 & 2
        CHECK(!Game::isPvpBannedWeapon(kit1.primary));
        CHECK(kit1.lethal != LethalKind::Claymore);
        for (const std::string& perk : kit1.perks) CHECK(perk.empty());
        bool changed = (toTextEquipped(kit1) != toTextEquipped(kit3));
        for (int r = 5; r <= 13 && !changed; r += 2) {
            if (toTextEquipped(kit1) != toTextEquipped(gm.generatePvpMirrorLoadout(r))) changed = true;
        }
        CHECK(changed);
    }
}

TEST_CASE("PvP progression: separate PvP stats, XP/camos granted, and save.toml roundtrip") {
    using namespace milly;
    const Values& v = *testValues();
    Progress prog;

    // Record a PvP headshot kill -> updates pvpKills/pvpHeadshots, NOT PvE stats.kills; awards player & weapon XP.
    ProgressEvent killEv;
    killEv.kind = ProgressEvent::Kind::Kill;
    killEv.source = KillSource::Weapon;
    killEv.pvp = true;
    killEv.weapon = static_cast<int>(WeaponClass::AssaultRifle);
    killEv.headshot = true;
    killEv.xp = v.pvp.killXp + v.pvp.headshotBonusXp;
    recordProgressEvent(prog, v, killEv);

    CHECK(prog.stats.kills == 0);
    CHECK(prog.stats.headshots == 0);
    CHECK(prog.stats.pvpKills == 1);
    CHECK(prog.stats.pvpHeadshots == 1);
    CHECK(prog.playerXp == 250);
    CHECK(prog.weapon(WeaponClass::AssaultRifle).xp == 250);
    CHECK(prog.weapon(WeaponClass::AssaultRifle).kills == 1);

    // Record a PvP death and a PvP match win (wave == 1 means win).
    ProgressEvent deathEv;
    deathEv.kind = ProgressEvent::Kind::PvpDeath;
    deathEv.pvp = true;
    recordProgressEvent(prog, v, deathEv);
    CHECK(prog.stats.pvpDeaths == 1);

    ProgressEvent winEv;
    winEv.kind = ProgressEvent::Kind::PvpMatchEnd;
    winEv.pvp = true;
    winEv.xp = v.pvp.matchWinXp;
    winEv.wave = 1;
    recordProgressEvent(prog, v, winEv);
    CHECK(prog.stats.pvpMatches == 1);
    CHECK(prog.stats.pvpWins == 1);
    CHECK(prog.stats.pvpLosses == 0);
    CHECK(prog.playerXp == 750);

    // Roundtrip through save.toml serialization.
    const std::string saved = toText(prog);
    Progress loaded;
    std::string err;
    REQUIRE_MESSAGE(progressFromText(saved, &loaded, &err), err);
    CHECK(loaded.stats.pvpMatches == 1);
    CHECK(loaded.stats.pvpWins == 1);
    CHECK(loaded.stats.pvpLosses == 0);
    CHECK(loaded.stats.pvpKills == 1);
    CHECK(loaded.stats.pvpDeaths == 1);
    CHECK(loaded.stats.pvpHeadshots == 1);
}

TEST_CASE("Protocol v17: PvP packets roundtrip and stay well under 1350 B MTU") {
    using namespace milly;
    CHECK(NET_PROTOCOL_VERSION == 27);

    // 1. PacketHello: wantPvp1v1 = false adds 0 bytes; wantPvp1v1 = true roundtrips (+2 bytes).
    PacketHello hCoop;
    hCoop.name = "Alpha";
    hCoop.loadoutText = "primary=assault_rifle";
    hCoop.hasAppearance = true;
    hCoop.appearance.skin = 1;
    hCoop.appearance.level = 5;
    PacketHello hPvp = hCoop;
    hPvp.wantPvp1v1 = true;
    const auto bCoop = packHello(hCoop);
    const auto bPvp = packHello(hPvp);
    CHECK(bPvp.size() == bCoop.size() + 2);
    PacketHello hOut;
    REQUIRE(unpackHello(bPvp.data(), bPvp.size(), hOut));
    CHECK(hOut.wantPvp1v1);
    REQUIRE(unpackHello(bCoop.data(), bCoop.size(), hOut));
    CHECK(!hOut.wantPvp1v1);

    // 2. PacketLobbyAction, PacketWelcome, PacketLobbyState, PacketRoundStart.
    PacketLobbyAction la;
    la.setMirrorRandom = true;
    la.mirrorRandom = true;
    la.rematchVote = true;
    const auto bla = packLobbyAction(la);
    PacketLobbyAction la2;
    REQUIRE(unpackLobbyAction(bla.data(), bla.size(), la2));
    CHECK(la2.setMirrorRandom);
    CHECK(la2.mirrorRandom);
    CHECK(la2.rematchVote);

    PacketWelcome w;
    w.ownSlot = 1;
    w.isPvp1v1 = true;
    w.mirrorRandom = true;
    const auto bw = packWelcome(w);
    PacketWelcome w2;
    REQUIRE(unpackWelcome(bw.data(), bw.size(), w2));
    CHECK(w2.isPvp1v1);
    CHECK(w2.mirrorRandom);

    PacketLobbyState ls;
    ls.isPvp1v1 = true;
    ls.mirrorRandom = true;
    ls.rematchVotesMask = 0x03u;
    ls.players[0].occupied = true;
    ls.players[0].name = "Alpha";
    const auto bls = packLobbyState(ls);
    PacketLobbyState ls2;
    REQUIRE(unpackLobbyState(bls.data(), bls.size(), ls2));
    CHECK(ls2.isPvp1v1);
    CHECK(ls2.mirrorRandom);
    CHECK(ls2.rematchVotesMask == 0x03u);

    PacketRoundStart rs;
    rs.seed = 555;
    rs.isPvp1v1 = true;
    rs.mirrorRandom = true;
    const auto brs = packRoundStart(rs);
    PacketRoundStart rs2;
    REQUIRE(unpackRoundStart(brs.data(), brs.size(), rs2));
    CHECK(rs2.isPvp1v1);
    CHECK(rs2.mirrorRandom);

    // 3. PacketSnapshot: PvP state roundtrips and stays far under 1350 B MTU.
    PacketSnapshot snap;
    snap.serverTick = 900;
    snap.pvp.active = true;
    snap.pvp.phase = PvpPhase::Overtime;
    snap.pvp.round = 6;
    snap.pvp.roundsToWin = 7;
    snap.pvp.score = {3, 2};
    snap.pvp.deaths = {2, 3};
    snap.pvp.timer = 11.5f;
    snap.pvp.captureProgress = 0.65f;
    snap.pvp.captureHolder = 0;
    snap.pvp.captureContested = false;
    snap.pvp.mirrorRandom = true;
    snap.pvp.sidesSwapped = true;
    snap.pvp.killerSlot = 1;
    snap.pvp.killerWeapon = static_cast<std::int8_t>(WeaponClass::Sniper);
    snap.pvp.killerSource = KillSource::Weapon;
    snap.pvp.killerHeadshot = true;
    snap.pvp.killerRemainingHp = 42.0f;
    snap.pvp.enemyShotBlipTimer = 1.25f;
    snap.pvp.enemyShotBlipYaw = 1.4f;
    TeammateState op;
    op.active = true;
    op.slot = 1;
    op.name = "Opponent";
    snap.teammates.push_back(op);

    const auto bs = packSnapshot(snap);
    CHECK(bs.size() < 1350);
    MESSAGE("1v1 PvP snapshot size: " << bs.size() << " bytes (limit 1350)");
    PacketSnapshot snap2;
    REQUIRE(unpackSnapshot(bs.data(), bs.size(), snap2));
    CHECK(snap2.pvp.active);
    CHECK(snap2.pvp.phase == PvpPhase::Overtime);
    CHECK(snap2.pvp.round == 6);
    CHECK(snap2.pvp.roundsToWin == 7);
    CHECK(snap2.pvp.score[0] == 3);
    CHECK(snap2.pvp.score[1] == 2);
    CHECK(snap2.pvp.deaths[0] == 2);
    CHECK(snap2.pvp.deaths[1] == 3);
    CHECK(snap2.pvp.timer == doctest::Approx(11.5f).epsilon(0.05));
    CHECK(snap2.pvp.captureProgress == doctest::Approx(0.65f).epsilon(0.02));
    CHECK(snap2.pvp.captureHolder == 0);
    CHECK(snap2.pvp.mirrorRandom);
    CHECK(snap2.pvp.sidesSwapped);
    CHECK(snap2.pvp.killerSlot == 1);
    CHECK(snap2.pvp.killerHeadshot);
    CHECK(snap2.pvp.killerRemainingHp == doctest::Approx(42.0f).epsilon(0.5));
    CHECK(snap2.pvp.enemyShotBlipTimer == doctest::Approx(1.25f).epsilon(0.05));
    CHECK(snap2.pvp.enemyShotBlipYaw == doctest::Approx(1.4f).epsilon(0.05));

    // 4. PacketEvents: victimName & ProgressEvent::pvp roundtrip.
    PacketEvents ev;
    KillFeedEntry kf;
    kf.weapon = static_cast<int>(WeaponClass::AssaultRifle);
    kf.playerName = "Alpha";
    kf.victimName = "Bravo";
    kf.headshot = true;
    ev.killFeed.push_back(kf);
    ProgressEvent pe;
    pe.kind = ProgressEvent::Kind::Kill;
    pe.pvp = true;
    pe.xp = 250;
    ev.progress.push_back(pe);
    const auto bev = packEvent(ev);
    PacketEvents ev2;
    REQUIRE(unpackEvent(bev.data(), bev.size(), ev2));
    REQUIRE(ev2.killFeed.size() == 1);
    CHECK(ev2.killFeed[0].victimName == "Bravo");
    REQUIRE(ev2.progress.size() == 1);
    CHECK(ev2.progress[0].pvp);
}

TEST_CASE("Live local 1v1 PvP server: Self-Hosted lobby, mirror toggle, 2-player guard & mid-match cancel") {
    using namespace milly;
    constexpr std::uint16_t TEST_PORT = 27961;
    const auto values = testValues();

    CoopServer server(values, false);
    std::string err;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &err), err);

    NetClient c0, c1;
    REQUIRE_MESSAGE(c0.connect("127.0.0.1", TEST_PORT, &err), err);
    REQUIRE_MESSAGE(c1.connect("127.0.0.1", TEST_PORT, &err), err);

    std::vector<NetClient::Message> m0, m1;
    bool w0 = false, w1 = false;
    bool mirrorSeen = false;
    bool roundStarted0 = false, roundStarted1 = false;
    bool snapPvpActive = false;
    bool cancelledSeen = false;

    auto pump = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            server.step();
            c0.poll(m0);
            c1.poll(m1);
            for (const auto& msg : m0) {
                if (msg.kind == NetClient::Message::Kind::Connected) {
                    PacketHello h;
                    h.name = "Alpha";
                    h.loadoutText = "primary=assault_rifle";
                    h.wantPvp1v1 = true;
                    c0.send(packHello(h), true);
                } else if (msg.kind == NetClient::Message::Kind::Packet) {
                    if (msg.packetKind == PacketKind::Welcome) {
                        PacketWelcome w;
                        REQUIRE(unpackWelcome(msg.data.data(), msg.data.size(), w));
                        CHECK(w.isPvp1v1);
                        w0 = true;
                    } else if (msg.packetKind == PacketKind::LobbyState) {
                        PacketLobbyState ls;
                        if (unpackLobbyState(msg.data.data(), msg.data.size(), ls)) {
                            if (ls.isPvp1v1 && ls.mirrorRandom) mirrorSeen = true;
                        }
                    } else if (msg.packetKind == PacketKind::RoundStart) {
                        PacketRoundStart rs;
                        if (unpackRoundStart(msg.data.data(), msg.data.size(), rs)) {
                            CHECK(rs.isPvp1v1);
                            CHECK(rs.mirrorRandom);
                            roundStarted0 = true;
                        }
                    } else if (msg.packetKind == PacketKind::Snapshot) {
                        PacketSnapshot sn;
                        if (unpackSnapshot(msg.data.data(), msg.data.size(), sn)) {
                            if (sn.pvp.active) snapPvpActive = true;
                            if (sn.pvp.active && sn.pvp.roundReason == PvpRoundReason::Cancelled &&
                                sn.pvp.phase == PvpPhase::MatchEnd) {
                                cancelledSeen = true;
                            }
                        }
                    }
                }
            }
            for (const auto& msg : m1) {
                if (msg.kind == NetClient::Message::Kind::Packet) {
                    if (msg.packetKind == PacketKind::Welcome) {
                        PacketWelcome w;
                        REQUIRE(unpackWelcome(msg.data.data(), msg.data.size(), w));
                        CHECK(w.isPvp1v1);
                        w1 = true;
                    } else if (msg.packetKind == PacketKind::RoundStart) {
                        PacketRoundStart rs;
                        if (unpackRoundStart(msg.data.data(), msg.data.size(), rs)) {
                            CHECK(rs.isPvp1v1);
                            roundStarted1 = true;
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    };

    // Wait for c0 Welcome first (alone in 1v1 lobby).
    for (int i = 0; i < 60 && !w0; ++i) pump(5);
    REQUIRE(w0);

    // Host toggles Mirror Random Weapon ON and tries to start with only 1 player -> MUST NOT start!
    {
        PacketLobbyAction a;
        a.setMirrorRandom = true;
        a.mirrorRandom = true;
        c0.send(packLobbyAction(a), true);
        PacketLobbyAction tryStart;
        tryStart.start = true;
        c0.send(packLobbyAction(tryStart), true);
    }
    pump(40);
    CHECK(mirrorSeen);
    CHECK(!roundStarted0);

    // Now c1 sends Hello with wantPvp1v1 = true -> joins the same PVP1 room.
    {
        PacketHello h;
        h.name = "Bravo";
        h.loadoutText = "primary=smg";
        h.wantPvp1v1 = true;
        c1.send(packHello(h), true);
    }
    for (int i = 0; i < 60 && !w1; ++i) pump(5);
    REQUIRE(w1);

    // Host starts the 1v1 duel with 2 players present -> both receive RoundStart & PvP snapshots!
    {
        PacketLobbyAction startNow;
        startNow.start = true;
        c0.send(packLobbyAction(startNow), true);
    }
    for (int i = 0; i < 80 && !(roundStarted0 && roundStarted1 && snapPvpActive); ++i) pump(5);
    CHECK(roundStarted0);
    CHECK(roundStarted1);
    CHECK(snapPvpActive);

    // Mid-match disconnect of c1 -> match is cancelled cleanly for c0!
    c1.disconnect();
    for (int i = 0; i < 100 && !cancelledSeen; ++i) pump(5);
    CHECK(cancelledSeen);

    c0.disconnect();
    server.stop();
}

TEST_CASE("1v1 PvP client sync: mirror loadout, recoil reconciliation, hitbox & death guard") {
    using namespace milly;
    const auto values = testValues();
    constexpr std::uint32_t SEED = 424242u;

    // 1. Mirror Random client loadout matches server weapon class & magazine across rounds.
    {
        Game serverGame(buildKillhouseMap(), values, SEED);
        serverGame.enableCoop(true);
        serverGame.enablePvp1v1(true);
        Loadout loA, loB;
        loA.primary = WeaponClass::AssaultRifle;
        loB.primary = WeaponClass::Smg;
        REQUIRE(serverGame.addCoopPlayer(0, "Alpha", loA));
        REQUIRE(serverGame.addCoopPlayer(1, "Bravo", loB));
        serverGame.startPvpMatch();

        Game clientGame(buildKillhouseMap(), values, SEED, loA);
        clientGame.enablePvp1v1(true);

        for (int round = 1; round <= 3; ++round) {
            const Loadout expected = serverGame.generatePvpMirrorLoadout(round);
            clientGame.applyClientPvpMirrorLoadout(round);
            CHECK(clientGame.state().weapon.weaponClass == static_cast<int>(expected.primary));
            CHECK(clientGame.state().weapon.magazine == clientGame.weapon().magazine);
            CHECK(clientGame.state().weapon.ammo == clientGame.state().weapon.magazine);
            CHECK_FALSE(clientGame.state().weapon.reloading);
            if (round == 1) {
                CHECK(serverGame.stateForPlayer(0).weapon.weaponClass == static_cast<int>(expected.primary));
                CHECK(serverGame.stateForPlayer(1).weapon.weaponClass == static_cast<int>(expected.primary));
            }
        }
    }

    // 2. syncClientRecoil reconciles internal recoil target (no snap-back during prediction).
    {
        Game clientGame(buildKillhouseMap(), values, SEED);
        clientGame.enablePvp1v1(false);
        clientGame.mutableState().pvp.phase = PvpPhase::Combat;
        // Fire a few shots to build up recoil & internal target.
        for (int t = 0; t < 10; ++t) clientGame.stepClientPrediction({BTN_FIRE, 0.0f, 0.0f});
        REQUIRE(clientGame.state().player.recoilPitch > 0.005f);

        // Server snapshot reconciles recoil down to a lower value -> must NOT bounce back up!
        clientGame.syncClientRecoil(0.0f, 0.002f, false);
        CHECK(clientGame.state().player.recoilPitch == doctest::Approx(0.002f));
        clientGame.stepClientPrediction({0u, 0.0f, 0.0f});
        CHECK(clientGame.state().player.recoilPitch <= 0.0025f);
    }

    // 3. PvP bullet hit emits EnemyHit event & dead PvP player never triggers solo restart().
    {
        Game game(buildKillhouseMap(), values, SEED);
        game.enableCoop(true);
        game.enablePvp1v1(false);
        Loadout lo;
        lo.primary = WeaponClass::AssaultRifle;
        REQUIRE(game.addCoopPlayer(0, "Alpha", lo));
        REQUIRE(game.addCoopPlayer(1, "Bravo", lo));
        game.startPvpMatch();

        std::array<Input, MAX_COOP_PLAYERS> in{};
        std::array<bool, MAX_COOP_PLAYERS> act{true, true, false, false};
        // Finish countdown to enter Combat.
        for (int t = 0; t < 260 && game.state().pvp.phase != PvpPhase::Combat; ++t) {
            game.stepCoop(in, act);
        }
        REQUIRE(game.state().pvp.phase == PvpPhase::Combat);

        // Place players facing each other cleanly on the center lane.
        game.teleportCoopPlayer(0, {0.0f, 0.0f, -4.0f}, 0.0f);
        game.teleportCoopPlayer(1, {0.0f, 0.0f, 4.0f}, PI);
        game.stepCoop(in, act);

        // Player 0 shoots Player 1 in the chest -> EnemyHit event emitted.
        bool sawEnemyHit = false;
        const float hpBefore = game.stateForPlayer(1).player.health + game.stateForPlayer(1).player.armor;
        in[0].yaw = 0.0f;
        in[0].pitch = -0.02f;
        in[0].buttons = BTN_FIRE | BTN_AIM;
        for (int t = 0; t < 15; ++t) {
            game.stepCoop(in, act);
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::EnemyHit) sawEnemyHit = true;
            }
        }
        const float hpAfter = game.stateForPlayer(1).player.health + game.stateForPlayer(1).player.armor;
        CHECK(hpAfter < hpBefore);
        CHECK(sawEnemyHit);

        // Dead PvP client prediction must never auto-restart after >3 s.
        Game pred(buildKillhouseMap(), values, SEED);
        pred.enablePvp1v1(false);
        pred.mutableState().player.dead = true;
        pred.mutableState().player.health = 0.0f;
        for (int t = 0; t < 240; ++t) pred.stepClientPrediction({});
        CHECK(pred.state().player.dead);
    }
}

TEST_CASE("PvP 1v1 spawn facing: players face opponent on Round 1 and after every side swap") {
    using namespace milly;
    const auto values = testValues();

    Game g(buildKillhouseMap(), values, 777);
    g.enableCoop(true);
    g.enablePvp1v1(false);
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    REQUIRE(g.addCoopPlayer(0, "Blue", lo));
    REQUIRE(g.addCoopPlayer(1, "Orange", lo));
    g.startPvpMatch();

    auto checkFacingOpponent = [&](int expectedRound, bool expectedSwapped) {
        const GameState s0 = g.stateForPlayer(0);
        const GameState s1 = g.stateForPlayer(1);
        REQUIRE(s0.pvp.phase == PvpPhase::Freeze);
        CHECK(s0.pvp.round == expectedRound);
        CHECK(s0.pvp.sidesSwapped == expectedSwapped);

        const Vec3 dir0 = lookDirection(s0.player.yaw, s0.player.pitch);
        const Vec3 toOpp0 = normalized(s1.player.pos - s0.player.pos);
        CHECK(dot(dir0, toOpp0) == doctest::Approx(1.0f).epsilon(0.01));
        CHECK(s0.player.pitch == doctest::Approx(0.0f));

        const Vec3 dir1 = lookDirection(s1.player.yaw, s1.player.pitch);
        const Vec3 toOpp1 = normalized(s0.player.pos - s1.player.pos);
        CHECK(dot(dir1, toOpp1) == doctest::Approx(1.0f).epsilon(0.01));
        CHECK(s1.player.pitch == doctest::Approx(0.0f));

        // Expected helper yaws match exact player state.
        CHECK(std::fabs(angleDiff(s0.player.yaw, g.pvpSpawnYaw(0, expectedSwapped))) < 0.01f);
        CHECK(std::fabs(angleDiff(s1.player.yaw, g.pvpSpawnYaw(1, expectedSwapped))) < 0.01f);
    };

    // Round 1 (no swap): Slot 0 on North faces +Z, Slot 1 on South faces -Z.
    checkFacingOpponent(1, false);

    // Advance into Combat, turn both players to weird angles, eliminate Slot 1, and advance to Round 2 (swapped!).
    std::array<Input, MAX_COOP_PLAYERS> inp{};
    std::array<bool, MAX_COOP_PLAYERS> act{};
    act[0] = true;
    act[1] = true;
    for (int t = 0; t < 240 && g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze; ++t) g.stepCoop(inp, act);
    REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Combat);

    // Deliberately face players sideways/backwards during Round 1 & RoundEnd.
    inp[0].yaw = 1.35f;
    inp[0].pitch = 0.42f;
    inp[1].yaw = -0.95f;
    inp[1].pitch = -0.35f;
    g.stepCoop(inp, act);
    CHECK(g.stateForPlayer(0).player.yaw == doctest::Approx(1.35f));

    // Eliminate Slot 1 cleanly via close-range duel, then keep sending stale Round 1 angles until Round 2 starts.
    g.teleportCoopPlayer(0, {0.0f, 0.0f, -4.0f}, 0.0f);
    g.teleportCoopPlayer(1, {0.0f, 0.0f, 1.0f}, PI);
    inp[0].yaw = 0.0f;
    inp[0].pitch = 0.0f;
    inp[0].buttons = BTN_FIRE | BTN_AIM;
    for (int t = 0; t < 180 && g.stateForPlayer(0).pvp.phase == PvpPhase::Combat; ++t) g.stepCoop(inp, act);
    REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::RoundEnd);

    // Turn away during RoundEnd; when Round 2 triggers, both players must snap back to facing each other!
    inp[0].buttons = 0;
    inp[0].yaw = 1.9f;
    inp[0].pitch = 0.3f;
    inp[1].yaw = -1.7f;
    inp[1].pitch = -0.25f;
    for (int t = 0; t < 300 && g.stateForPlayer(0).pvp.round < 2; ++t) g.stepCoop(inp, act);
    checkFacingOpponent(2, true);
}

TEST_CASE("PvP 1v1 countdown: reload is blocked during Freeze and allowed once Combat begins") {
    using namespace milly;
    const auto values = testValues();

    // 1. Authoritative server stepCoop blocks BTN_RELOAD during Freeze (even for +1 tactical chamber reload).
    Game g(buildKillhouseMap(), values, 555);
    g.enableCoop(true);
    g.enablePvp1v1(false);
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle; // closed-bolt AR: magazine=30, +1 tactical reload normally possible at 30
    REQUIRE(g.addCoopPlayer(0, "Alpha", lo));
    REQUIRE(g.addCoopPlayer(1, "Bravo", lo));
    g.startPvpMatch();
    REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze);

    std::array<Input, MAX_COOP_PLAYERS> inp{};
    std::array<bool, MAX_COOP_PLAYERS> act{};
    act[0] = true;
    act[1] = true;
    inp[0].buttons = BTN_RELOAD;
    bool sawReloadEventInFreeze = false;
    for (int t = 0; t < 20; ++t) {
        g.stepCoop(inp, act);
        CHECK_FALSE(g.stateForPlayer(0).weapon.reloading);
        for (const Event& ev : g.events()) {
            if (ev.kind == EventKind::ReloadStart) sawReloadEventInFreeze = true;
        }
    }
    CHECK_FALSE(sawReloadEventInFreeze);

    // 2. Client prediction stepClientPrediction also blocks BTN_RELOAD during Freeze (no local reload animation/sound).
    Game clientPred(buildKillhouseMap(), values, 555);
    clientPred.enablePvp1v1(false);
    REQUIRE(clientPred.state().pvp.phase == PvpPhase::Freeze);
    bool sawClientReloadInFreeze = false;
    for (int t = 0; t < 15; ++t) {
        clientPred.stepClientPrediction({BTN_RELOAD, 0.0f, 0.0f});
        CHECK_FALSE(clientPred.state().weapon.reloading);
        for (const Event& ev : clientPred.events()) {
            if (ev.kind == EventKind::ReloadStart) sawClientReloadInFreeze = true;
        }
    }
    CHECK_FALSE(sawClientReloadInFreeze);

    // 3. Once Freeze expires and Combat is live, pressing BTN_RELOAD cleanly triggers reload!
    inp[0].buttons = 0;
    for (int t = 0; t < 240 && g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze; ++t) g.stepCoop(inp, act);
    REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Combat);

    inp[0].buttons = BTN_RELOAD;
    g.stepCoop(inp, act);
    CHECK(g.stateForPlayer(0).weapon.reloading);
    bool sawReloadInCombat = false;
    for (const Event& ev : g.events()) {
        if (ev.kind == EventKind::ReloadStart) sawReloadInCombat = true;
    }
    CHECK(sawReloadInCombat);
}

TEST_CASE("PvP 1v1 allowed loadout item predicates filter banned weapons, attachments, lethals & inactive perks") {
    using namespace milly;
    const Values& v = *testValues();

    // Weapons: RPG, M32 GL, Flamethrower banned; standard guns + Crossbow allowed.
    CHECK_FALSE(Game::isPvpAllowedWeapon(WeaponClass::Rpg));
    CHECK_FALSE(Game::isPvpAllowedWeapon(WeaponClass::GrenadeLauncher));
    CHECK_FALSE(Game::isPvpAllowedWeapon(WeaponClass::Flamethrower));
    CHECK(Game::isPvpAllowedWeapon(WeaponClass::AssaultRifle));
    CHECK(Game::isPvpAllowedWeapon(WeaponClass::Crossbow));
    CHECK(Game::isPvpAllowedWeapon(WeaponClass::Pistol));
    CHECK(Game::isPvpAllowedWeapon(WeaponClass::Vector));

    // Attachments: Underbarrel GL banned; other underbarrels / optics / muzzles allowed.
    const AttachmentValues* ubgl = findAttachment(v, "grenade_launcher");
    REQUIRE(ubgl != nullptr);
    CHECK_FALSE(Game::isPvpAllowedAttachment(*ubgl));
    if (const AttachmentValues* redDot = findAttachment(v, "red_dot")) {
        CHECK(Game::isPvpAllowedAttachment(*redDot));
    }
    if (const AttachmentValues* ubShotgun = findAttachment(v, "underbarrel_shotgun")) {
        CHECK(Game::isPvpAllowedAttachment(*ubShotgun));
    }

    // Equipment: Claymore banned; Frag/Molotov/C4 & all Tacticals allowed.
    CHECK_FALSE(Game::isPvpAllowedLethal(LethalKind::Claymore));
    CHECK(Game::isPvpAllowedLethal(LethalKind::Frag));
    CHECK(Game::isPvpAllowedLethal(LethalKind::Molotov));
    CHECK(Game::isPvpAllowedLethal(LethalKind::C4));
    CHECK(Game::isPvpAllowedTactical(TacticalKind::Flash));
    CHECK(Game::isPvpAllowedTactical(TacticalKind::Smoke));
    CHECK(Game::isPvpAllowedTactical(TacticalKind::Stim));

    // Perks: only perks with actual effect under pvp.toml rules are allowed.
    auto checkPerk = [&](const std::string& id, bool expected) {
        const PerkValues* found = nullptr;
        for (const PerkValues& p : v.perks) {
            if (p.id == id) {
                found = &p;
                break;
            }
        }
        REQUIRE_MESSAGE(found != nullptr, "Missing perk in perks.toml: " << id);
        CHECK_MESSAGE(Game::isPvpAllowedPerk(*found, v.pvp) == expected, "Perk: " << id);
    };
    checkPerk("quick_hands", true);
    checkPerk("sprint_reflex", true);
    checkPerk("gunsmith", true);
    checkPerk("ammo_belt", true);
    checkPerk("plate_pro", false);
    checkPerk("grenade_belt", false);
    checkPerk("looter", false);
    checkPerk("quiet_step", false);
    checkPerk("tough", false);
    checkPerk("medic", false);
    checkPerk("heavy_vest", false);
    // v4.0 Operation Fortress perks: 5 combat/mobility perks allowed, 5 PvE-only perks rejected.
    checkPerk("marathon", true);
    checkPerk("stalker", true);
    checkPerk("quickswap", true);
    checkPerk("demolition_expert", true);
    checkPerk("flak_jacket", true);
    checkPerk("vampire", false);
    checkPerk("war_profiteer", false);
    checkPerk("pack_master", false);
    checkPerk("field_engineer", false);
    checkPerk("hardline", false);

    // All 3 perk slots now have usable PvP perks (Slot 2 Survival has Flak Jacket).
    CHECK(Game::isPvpAllowedPerkSlot(v, 0));
    CHECK(Game::isPvpAllowedPerkSlot(v, 1));
    CHECK(Game::isPvpAllowedPerkSlot(v, 2));
}

TEST_CASE("1v1 PvP Mirror Random ignores mid-match LoadoutUpdate and preserves primary weapon damage") {
    using namespace milly;
    constexpr std::uint16_t TEST_PORT = 27963;
    const auto values = testValues();

    // 1. Live server: mid-match LoadoutUpdate in 1v1 Mirror Random must NOT override the active mirror weapon.
    {
        CoopServer server(values, false);
        std::string err;
        REQUIRE_MESSAGE(server.start(TEST_PORT, &err), err);

        NetClient c0, c1;
        REQUIRE_MESSAGE(c0.connect("127.0.0.1", TEST_PORT, &err), err);
        REQUIRE_MESSAGE(c1.connect("127.0.0.1", TEST_PORT, &err), err);

        std::vector<NetClient::Message> m0, m1;
        bool w0 = false, w1 = false;
        bool roundStarted0 = false, roundStarted1 = false;

        auto pump = [&](int steps) {
            for (int i = 0; i < steps; ++i) {
                server.step();
                c0.poll(m0);
                c1.poll(m1);
                for (const auto& msg : m0) {
                    if (msg.kind == NetClient::Message::Kind::Connected) {
                        PacketHello h;
                        h.name = "Alpha";
                        h.loadoutText = "primary=assault_rifle";
                        h.wantPvp1v1 = true;
                        c0.send(packHello(h), true);
                    } else if (msg.kind == NetClient::Message::Kind::Packet) {
                        if (msg.packetKind == PacketKind::Welcome) {
                            w0 = true;
                        } else if (msg.packetKind == PacketKind::RoundStart) {
                            roundStarted0 = true;
                        }
                    }
                }
                for (const auto& msg : m1) {
                    if (msg.kind == NetClient::Message::Kind::Connected) {
                        PacketHello h;
                        h.name = "Bravo";
                        h.loadoutText = "primary=smg";
                        h.wantPvp1v1 = true;
                        c1.send(packHello(h), true);
                    } else if (msg.kind == NetClient::Message::Kind::Packet) {
                        if (msg.packetKind == PacketKind::Welcome) {
                            w1 = true;
                        } else if (msg.packetKind == PacketKind::RoundStart) {
                            roundStarted1 = true;
                        }
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
        };

        for (int i = 0; i < 60 && !(w0 && w1); ++i) pump(5);
        REQUIRE(w0);
        REQUIRE(w1);

        {
            PacketLobbyAction a;
            a.setMirrorRandom = true;
            a.mirrorRandom = true;
            c0.send(packLobbyAction(a), true);
            PacketLobbyAction startNow;
            startNow.start = true;
            c0.send(packLobbyAction(startNow), true);
        }
        for (int i = 0; i < 80 && !(roundStarted0 && roundStarted1); ++i) pump(5);
        REQUIRE(roundStarted0);
        REQUIRE(roundStarted1);
        REQUIRE(server.game() != nullptr);

        const int mirrorPrimary = server.game()->stateForPlayer(0).weapon.weaponClass;
        Loadout custom;
        custom.primary = (mirrorPrimary == static_cast<int>(WeaponClass::AssaultRifle)) ? WeaponClass::Smg
                                                                                        : WeaponClass::AssaultRifle;
        c0.send(packLoadoutUpdate(toTextEquipped(custom)), true);
        pump(30);

        CHECK(server.game()->stateForPlayer(0).weapon.weaponClass == mirrorPrimary);

        c1.disconnect();
        c0.disconnect();
        server.stop();
    }

    // 2. Every primary weapon in the 1v1 Mirror Random pool deals damage to the opponent in Combat.
    {
        constexpr std::array<WeaponClass, 19> MIRROR_PRIMARIES = {
            WeaponClass::AssaultRifle,
            WeaponClass::Smg,
            WeaponClass::Shotgun,
            WeaponClass::Sniper,
            WeaponClass::Lmg,
            WeaponClass::Dmr,
            WeaponClass::AssaultRifleSilenced,
            WeaponClass::Aa12,
            WeaponClass::P90,
            WeaponClass::Vector,
            WeaponClass::Crossbow,
            WeaponClass::ScarH,
            WeaponClass::Browning725,
            WeaponClass::Kar98k,
            WeaponClass::Mk14Ebr,
            WeaponClass::FnFal,
            WeaponClass::BarrettM82,
            WeaponClass::PkpPecheneg,
            WeaponClass::Mg4,
        };
        for (WeaponClass wc : MIRROR_PRIMARIES) {
            Game game(buildKillhouseMap(), values, 9001u + static_cast<std::uint32_t>(wc));
            game.enableCoop(true);
            game.enablePvp1v1(false);
            Loadout lo;
            lo.primary = wc;
            REQUIRE(game.addCoopPlayer(0, "Alpha", lo));
            REQUIRE(game.addCoopPlayer(1, "Bravo", lo));
            game.startPvpMatch();

            std::array<Input, MAX_COOP_PLAYERS> in{};
            std::array<bool, MAX_COOP_PLAYERS> act{true, true, false, false};
            for (int t = 0; t < 260 && game.state().pvp.phase != PvpPhase::Combat; ++t) {
                game.stepCoop(in, act);
            }
            REQUIRE(game.state().pvp.phase == PvpPhase::Combat);

            game.teleportCoopPlayer(0, {0.0f, 0.0f, -4.0f}, 0.0f);
            game.teleportCoopPlayer(1, {0.0f, 0.0f, 4.0f}, PI);
            game.stepCoop(in, act);

            const float hpBefore = game.stateForPlayer(1).player.health;
            in[0].yaw = 0.0f;
            in[0].pitch = -0.03f;
            // Aim down sights first so single-shot weapons (Sniper/Crossbow/DMR) aren't fired with hip-fire spread.
            in[0].buttons = BTN_AIM;
            for (int t = 0; t < 30; ++t) game.stepCoop(in, act);
            in[0].buttons = BTN_FIRE | BTN_AIM;
            for (int t = 0; t < 5; ++t) game.stepCoop(in, act);
            in[0].buttons = BTN_AIM;
            for (int t = 0; t < 20; ++t) game.stepCoop(in, act);

            const float hpAfter = game.stateForPlayer(1).player.health;
            CHECK_MESSAGE(hpAfter < hpBefore, "Mirror primary dealt 0 damage: " << std::string(weaponId(wc)));
        }
    }
}
