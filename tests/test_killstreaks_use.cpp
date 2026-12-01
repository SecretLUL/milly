// Regression test for the killstreak bug (Ammar, 29.11.2026: "Even though kills are reached, you can't use them").
//
// Cause: Each killstreak could only be earned once per "life". The streak kept counting after use
// (display e.g. "5/5"), but the slot never became ready again until you died or went downed. In solo waves
// you only die once (then the round is over), so you effectively got each killstreak only once per round.
// Tested offline (game core alone), in the server's co-op core, and live over the network
// (local CoopServer + NetClient on 127.0.0.1, like Ammar's online solo against the NAS server).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/coop_server.h"
#include "core/net.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map openWaveMapKs() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

int countEvent(const std::vector<Event>& list, EventKind kind, int value = -1) {
    int n = 0;
    for (const Event& e : list) n += (e.kind == kind && (value < 0 || e.value == value)) ? 1 : 0;
    return n;
}

// Offline: a knife stab from behind kills a freshly spawned soldier; returns the seen
// KillstreakReady events (only those with this value = KillstreakKind + 1, or all if -1).
int knifeKillOffline(Game& game, const Values& values, int index, int readyValue = -1) {
    const Vec3 pos{static_cast<float>((index % 6) * 3), 0.0f, 8.0f + static_cast<float>(index / 6) * 3.0f};
    const int g = game.spawnEnemy(EnemyType::Soldier, pos, 0.0f);
    REQUIRE(g >= 0);
    game.teleportPlayer(pos + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
    int ready = 0;
    for (int t = 0; t < 2; ++t) {
        game.step({});
        ready += countEvent(game.events(), EventKind::KillstreakReady, readyValue);
    }
    game.step({BTN_KNIFE, 0.0f, 0.0f});
    ready += countEvent(game.events(), EventKind::KillstreakReady, readyValue);
    for (int t = 0; t < seconds(values.knife.duration) + 3; ++t) {
        game.step({});
        ready += countEvent(game.events(), EventKind::KillstreakReady, readyValue);
    }
    return ready;
}

} // namespace

TEST_CASE("Killstreaks (Bugfix 29.11.2026): earn and use again offline after deployment (real kill counts)") {
    const auto values = loadTestValues();
    const KillstreakValues& ks = values->killstreaks;
    const int nUav = ks.uavKills;
    REQUIRE(nUav > 0);

    Game game(openWaveMapKs(), values, 29);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    const std::array<KillstreakKind, KILLSTREAK_SLOTS> slots = game.loadout().killstreaks;
    REQUIRE(slots[0] == KillstreakKind::Uav);

    // nUav kills (default 5) -> UAV (slot 0) ready.
    int index = 0;
    for (int k = 0; k < nUav; ++k) knifeKillOffline(game, *values, index++);
    CHECK(game.state().player.killstreak == nUav);
    REQUIRE((game.state().player.streakReadyMask & 1u) != 0u);

    // Deploy UAV: slot empty, counter restarts from 0 (previously: stayed stuck at "5/5" forever).
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(countEvent(game.events(), EventKind::UavActive) == 1);
    CHECK((game.state().player.streakReadyMask & 1u) == 0u);
    CHECK(killstreakProgress(game.state().player.killstreak, nUav) == 0);
    game.step({});

    // nUav more kills: UAV must be ready again.
    for (int k = 0; k < nUav; ++k) {
        knifeKillOffline(game, *values, index++);
        if (k + 1 < nUav) {
            CHECK((game.state().player.streakReadyMask & 1u) == 0u);
            CHECK(killstreakProgress(game.state().player.killstreak, nUav) == k + 1);
        }
    }
    const int streak = game.state().player.killstreak;
    CHECK(streak == 2 * nUav);
    CHECK((game.state().player.streakReadyMask & 1u) != 0u);
    // The other (never used) slots are ready iff their kill count is reached.
    for (int p = 1; p < KILLSTREAK_SLOTS; ++p) {
        const int n = killstreakKills(ks, slots[static_cast<std::size_t>(p)]);
        const bool ready = (game.state().player.streakReadyMask & (1u << p)) != 0u;
        CHECK(ready == (n > 0 && streak >= n));
    }

    // Deploying again works.
    game.step({});
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(countEvent(game.events(), EventKind::UavActive) == 1);
    CHECK((game.state().player.streakReadyMask & 1u) == 0u);

    // Holding a ready streak does not grant a second one on the next multiple (no stacking, no duplicate event).
    for (int k = 0; k < nUav; ++k) knifeKillOffline(game, *values, index++);
    REQUIRE((game.state().player.streakReadyMask & 1u) != 0u);
    int uavReadyEv = 0;
    for (int k = 0; k < nUav; ++k) {
        uavReadyEv += knifeKillOffline(game, *values, index++, static_cast<int>(KillstreakKind::Uav) + 1);
    }
    CHECK(uavReadyEv == 0);
    CHECK((game.state().player.streakReadyMask & 1u) != 0u);
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(countEvent(game.events(), EventKind::UavActive) == 1);

    // Death resets the streak to 0 as before (ready slots are preserved).
    game.setInvulnerable(false);
    game.damagePlayer(9999.0f, {0.0f, 0.0f, 10.0f});
    game.step({});
    CHECK(game.state().player.killstreak == 0);
}

TEST_CASE("Killstreaks (Bugfix 29.11.2026): display progress x/N restarts after each multiple") {
    CHECK(killstreakProgress(0, 5) == 0);
    CHECK(killstreakProgress(3, 5) == 3);
    CHECK(killstreakProgress(5, 5) == 0);
    CHECK(killstreakProgress(7, 5) == 2);
    CHECK(killstreakProgress(7, 0) == 0);
    CHECK(killstreakProgress(-1, 5) == 0);
}

TEST_CASE("Killstreaks (Bugfix 29.11.2026): Mortar Strike kills do not count for the streak (no self-recharging)") {
    Values w = *loadTestValues();
    w.killstreaks.uavKills = 1;
    w.killstreaks.mortarKills = 2;
    w.killstreaks.overdriveKills = 50;
    w.killstreaks.mortarWarning = 0.4f;
    w.killstreaks.mortarDuration = 0.6f;
    w.killstreaks.mortarSpread = 1.0f;
    const auto values = std::make_shared<const Values>(w);

    Game game(openWaveMapKs(), values, 31);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();

    knifeKillOffline(game, *values, 0);
    knifeKillOffline(game, *values, 1);
    REQUIRE(game.state().player.killstreak == 2);
    REQUIRE((game.state().player.streakReadyMask & 2u) != 0u); // Mortar (slot 1) ready
    // Keep UAV (slot 0, 1 kill) unready; it must not be "recharged" by mortar kills.
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    REQUIRE((game.state().player.streakReadyMask & 1u) == 0u);

    // Mortar strike on two enemies (like test_waves_events.cpp).
    const int target1 = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 18.0f}, PI);
    const int target2 = game.spawnEnemy(EnemyType::Soldier, {0.8f, 0.0f, 18.5f}, PI);
    REQUIRE(target1 >= 0);
    REQUIRE(target2 >= 0);
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    game.step({0, 0.0f, -0.09f});
    game.step({BTN_STREAK_2, 0.0f, -0.09f});
    REQUIRE(game.state().player.mortarAiming);
    game.step({BTN_FIRE, 0.0f, -0.09f});
    int mortarKills = 0, feedMortar = 0;
    for (int t = 0; t < seconds(2.5f); ++t) {
        game.step({});
        for (const ProgressEvent& fe : game.progressEvents()) {
            if (fe.kind == ProgressEvent::Kind::Kill && fe.source == KillSource::Killstreak) ++mortarKills;
        }
    }
    // Kill feed (Integration, Board #35): Mortar kills carry the KillstreakKind (icon "streak_moerser").
    for (const KillFeedEntry& k : game.state().hud.killFeed) {
        feedMortar += (k.source == KillSource::Killstreak && k.weapon == static_cast<int>(KillstreakKind::MortarStrike)) ? 1 : 0;
    }
    CHECK(mortarKills == 2);
    CHECK(feedMortar == 2);
    // Streak unchanged at 2: neither UAV nor Mortar recharged from own mortar kills.
    CHECK(game.state().player.killstreak == 2);
    CHECK((game.state().player.streakReadyMask & 3u) == 0u);

    // An own kill counts normally again: streak 3 -> UAV (1) ready again, Mortar (2) not yet.
    knifeKillOffline(game, *values, 2);
    CHECK(game.state().player.killstreak == 3);
    CHECK((game.state().player.streakReadyMask & 1u) != 0u);
    CHECK((game.state().player.streakReadyMask & 2u) == 0u);
}

TEST_CASE("Killstreaks (Bugfix 29.11.2026): server co-op game core (online solo) - earn and use again") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.uavKills = 2;
    w->killstreaks.mortarKills = 30;
    w->killstreaks.overdriveKills = 40;

    Loadout lo;
    Game game(buildIndustrialMap(), w, 4711, lo);
    game.enableCoop(true);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    game.stopWaves();

    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = true;
    std::array<Input, MAX_COOP_PLAYERS> e{};
    e[0].yaw = PI;
    game.stepCoop(e, active);
    const Vec3 o0 = game.stateForPlayer(0).player.pos;

    auto knifeKill = [&]() {
        const int g = game.spawnEnemy(EnemyType::Soldier, o0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
        REQUIRE(g >= 0);
        e[0].buttons = BTN_KNIFE;
        game.stepCoop(e, active);
        e[0].buttons = 0;
        for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 6; ++t) game.stepCoop(e, active);
    };

    knifeKill();
    knifeKill();
    CHECK(game.stateForPlayer(0).player.killstreak == 2);
    REQUIRE((game.stateForPlayer(0).player.streakReadyMask & 1u) != 0u);

    e[0].buttons = BTN_STREAK_1;
    game.stepCoop(e, active);
    e[0].buttons = 0;
    CHECK(game.stateForPlayer(0).waves.uavRemaining > 0.0f);
    CHECK((game.stateForPlayer(0).player.streakReadyMask & 1u) == 0u);
    game.stepCoop(e, active);

    knifeKill();
    knifeKill();
    CHECK(game.stateForPlayer(0).player.killstreak == 4);
    CHECK((game.stateForPlayer(0).player.streakReadyMask & 1u) != 0u);
}

TEST_CASE("Killstreaks (Bugfix 29.11.2026): real NetClient against local CoopServer - killstreak key works a second time") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.uavKills = 2;
    w->killstreaks.mortarKills = 30;
    w->killstreaks.overdriveKills = 40;

    CoopServer server(w, true);
    std::string error;
    constexpr std::uint16_t TEST_PORT = 27943;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &error), error);
    NetClient client;
    REQUIRE_MESSAGE(client.connect("127.0.0.1", TEST_PORT, &error), error);

    bool round = false;
    int slot = -1;
    PacketSnapshot latest;
    bool hasSnapshot = false;
    std::uint32_t seq = 1;
    std::vector<NetClient::Message> msgs;

    auto process = [&]() {
        client.poll(msgs);
        for (const auto& msg : msgs) {
            if (msg.kind == NetClient::Message::Kind::Connected) {
                PacketHello h;
                h.name = "Ammar";
                h.loadoutText = "primary=assault_rifle";
                client.send(packHello(h), true);
            } else if (msg.kind == NetClient::Message::Kind::Packet) {
                if (msg.packetKind == PacketKind::Welcome) {
                    PacketWelcome wk;
                    REQUIRE(unpackWelcome(msg.data.data(), msg.data.size(), wk));
                    REQUIRE(wk.accepted);
                    slot = wk.ownSlot;
                    PacketLobbyAction a;
                    a.ready = true;
                    client.send(packLobbyAction(a), true);
                } else if (msg.packetKind == PacketKind::RoundStart) {
                    round = true;
                } else if (msg.packetKind == PacketKind::Snapshot) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(msg.data.data(), msg.data.size(), sn)) {
                        latest = std::move(sn);
                        hasSnapshot = true;
                    }
                }
            }
        }
    };
    // One tick: send input, server steps, client reads.
    auto tick = [&](std::uint32_t keys) {
        if (round) {
            PacketClientInput ce;
            ce.seq = seq++;
            ce.input.buttons = keys;
            ce.input.yaw = PI;
            client.send(packClientInput(ce), false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.step();
        process();
    };

    for (int i = 0; i < 400 && !(round && hasSnapshot); ++i) tick(0);
    REQUIRE(round);
    REQUIRE(hasSnapshot);
    REQUIRE(slot >= 0);

    // Test setup on server (like test_coop.cpp: player invulnerable, enemies stand still, no waves).
    Game* sp = const_cast<Game*>(server.game());
    REQUIRE(sp != nullptr);
    sp->setInvulnerable(true);
    sp->setEnemiesStandStill(true);
    sp->stopWaves();
    for (int i = 0; i < 10; ++i) tick(0);
    const Vec3 o0 = sp->stateForPlayer(slot).player.pos;

    auto knifeKill = [&]() {
        const int g = sp->spawnEnemy(EnemyType::Soldier, o0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
        REQUIRE(g >= 0);
        tick(BTN_KNIFE);
        for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 12; ++t) tick(0);
    };
    auto waitForSnapshot = [&]() {
        for (int t = 0; t < 12; ++t) tick(0);
    };

    knifeKill();
    knifeKill();
    waitForSnapshot();
    CHECK(latest.player.killstreak == 2);
    REQUIRE((latest.player.streakReadyMask & 1u) != 0u);

    // Killstreak key slot 1 (BTN_STREAK_1, default [5]) over network: UAV active, slot empty.
    tick(BTN_STREAK_1);
    waitForSnapshot();
    CHECK(latest.waves.uavRemaining > 0.0f);
    CHECK((latest.player.streakReadyMask & 1u) == 0u);

    // Two more kills: client sees UAV ready again and can trigger it again.
    knifeKill();
    knifeKill();
    waitForSnapshot();
    CHECK(latest.player.killstreak == 4);
    CHECK((latest.player.streakReadyMask & 1u) != 0u);
    tick(BTN_STREAK_1);
    waitForSnapshot();
    CHECK((latest.player.streakReadyMask & 1u) == 0u);

    client.disconnect();
    server.stop();
}

TEST_CASE("Killstreaks (Integration, Ammar #32): triggering UAV, Mortar, and Overdrive grants no XP anymore") {
    // Previously triggering granted a fixed +50/75/100 XP (XpKind::Killstreak + Progress "TeamBonus"). Ammar: "Triggering
    // should not grant any XP at all." Kills from killstreaks still grant score and XP (checked by Mortar test above).
    const auto values = loadTestValues();
    Loadout lo;
    lo.killstreaks = {KillstreakKind::Uav, KillstreakKind::MortarStrike, KillstreakKind::Overdrive};
    Game game(openWaveMapKs(), values, 31, lo);
    game.setInvulnerable(true);
    game.stopWaves();
    game.step({});
    const int xpBefore = game.state().hud.xpTotal;
    const std::size_t xpPopupsBefore = game.state().hud.xp.size();
    game.mutableState().player.streakReadyMask = 0x7u;

    int teamBonusXp = 0, uav = 0, mortar = 0, overdrive = 0;
    auto tick = [&](std::uint32_t keys) {
        game.step({keys, 0.0f, -0.6f}); // look angled downward: mortar finds ground
        for (const ProgressEvent& fe : game.progressEvents()) {
            if (fe.kind == ProgressEvent::Kind::TeamBonus) teamBonusXp += fe.xp;
        }
        uav += countEvent(game.events(), EventKind::UavActive);
        mortar += countEvent(game.events(), EventKind::MortarIncoming);
        overdrive += countEvent(game.events(), EventKind::OverdriveActive);
    };
    tick(0);
    tick(BTN_STREAK_1); // UAV
    tick(0);
    tick(BTN_STREAK_2); // Mortar: pull out designator ...
    for (int t = 0; t < 5; ++t) tick(0);
    tick(BTN_FIRE); // ... and confirm
    for (int t = 0; t < 30; ++t) tick(0);
    tick(BTN_STREAK_3); // Overdrive
    tick(0);

    CHECK(uav >= 1); // all three were actually triggered
    CHECK(mortar >= 1);
    CHECK(overdrive >= 1);
    CHECK((game.state().player.streakReadyMask & 0x7u) == 0u);
    CHECK(game.state().hud.xpTotal == xpBefore); // no XP
    CHECK(teamBonusXp == 0);
    bool killstreakXp = false;
    const auto& xpList = game.state().hud.xp;
    for (std::size_t i = xpPopupsBefore; i < xpList.size(); ++i) killstreakXp |= xpList[i].kind == XpKind::Killstreak;
    CHECK_FALSE(killstreakXp);
}
