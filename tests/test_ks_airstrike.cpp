// Group "luftschlag" (Wave 2, 29.11.2026): Tests for Jammer Pulse (EMP flyover) and Napalm Strike.
// This file belongs to group "luftschlag". Tested offline, in the server's co-op core,
// and live over the network (local CoopServer on 127.0.0.1:27972 with two NetClients; the second is not host).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/net_bytes.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map airWaveMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

Loadout airLoadout() {
    Loadout lo;
    lo.killstreaks = {KillstreakKind::JammerPulse, KillstreakKind::Napalm, KillstreakKind::Uav};
    return lo;
}

int countKind(const std::vector<Event>& list, EventKind kind) {
    int n = 0;
    for (const Event& e : list) n += e.kind == kind ? 1 : 0;
    return n;
}

const SoldierState& enemy(const Game& game, int index) {
    return game.state().soldiers[static_cast<std::size_t>(index)];
}

// Opens the Napalm tactical map tablet (slot 2 = BTN_STREAK_2) and builds Input helpers.
struct NapalmTablet {
    float yaw = 0.0f, pitch = 0.0f;
    Vec3 target{};
    float dir = 0.0f;
    Input e(std::uint32_t keys) const { return {keys, yaw, pitch}; }
    Input order(Vec3 pos, float angle) const {
        Input in{0, yaw, pitch};
        in.hasNapalmOrder = true;
        in.napalmX = pos.x;
        in.napalmZ = pos.z;
        in.napalmDir = angle;
        return in;
    }
    Input confirm() const { return order(target, dir); }
};

NapalmTablet openNapalmTablet(Game& game, Vec3 target, float dir = 0.0f) {
    NapalmTablet nb{0.0f, 0.0f, target, dir};
    game.step(nb.e(0));
    game.step(nb.e(BTN_STREAK_2));
    game.step(nb.e(0));
    return nb;
}

} // namespace

TEST_CASE("KS Airstrike: IDs, values, and net block (mask, times to 1/100 s) of Jammer Pulse and Napalm") {
    CHECK(killstreakFromId(killstreakId(KillstreakKind::JammerPulse)) == KillstreakKind::JammerPulse);
    CHECK(killstreakFromId(killstreakId(KillstreakKind::Napalm)) == KillstreakKind::Napalm);
    const auto values = loadTestValues();
    CHECK(killstreakKills(values->killstreaks, KillstreakKind::JammerPulse) == values->killstreaks.jammerPulse.kills);
    CHECK(values->killstreaks.napalm.duration > 0.0f);
    CHECK(values->killstreaks.napalm.playerDamageFactor == doctest::Approx(0.0f));

    PacketFieldKsWorld p;
    KsAirstrikeWorld& w = p.world.airstrike;
    w.jammerIncoming = 1.37f;
    w.jammerRemaining = 9.53f;
    w.jammerOwner = 3;
    w.jammerMask = {0x81u, 0x00u, 0x04u}; // Enemies 0, 7, and 18
    NapalmZone f;
    f.owner = 2;
    f.center = {12.5f, 0.25f, -8.0f};
    f.dir = 1.1f;
    f.length = 22.0f;
    f.width = 6.0f;
    f.warning = 0.83f;
    f.age = 3.47f;
    f.duration = 12.0f;
    w.napalm.push_back(f);
    const auto raw = packFieldKsWorld(p);
    PacketFieldKsWorld r;
    REQUIRE(unpackFieldKsWorld(raw.data(), raw.size(), r));
    const KsAirstrikeWorld& rw = r.world.airstrike;
    CHECK(rw.jammerIncoming == doctest::Approx(1.37f).epsilon(0.001));
    CHECK(rw.jammerRemaining == doctest::Approx(9.53f).epsilon(0.001));
    CHECK(rw.jammerOwner == 3);
    CHECK(rw.jammerMask == w.jammerMask);
    CHECK(jamPulseAffected(rw, 0));
    CHECK(jamPulseAffected(rw, 7));
    CHECK(jamPulseAffected(rw, 18));
    CHECK_FALSE(jamPulseAffected(rw, 1));
    CHECK_FALSE(jamPulseAffected(rw, 400));
    REQUIRE(rw.napalm.size() == 1);
    CHECK(rw.napalm[0].warning == doctest::Approx(0.83f).epsilon(0.001));
    CHECK(rw.napalm[0].age == doctest::Approx(3.47f).epsilon(0.001));
    CHECK(rw.napalm[0].center.x == doctest::Approx(12.5f));
    CHECK(rw.napalm[0].dir == doctest::Approx(1.1f).epsilon(0.001));

    // Carpet geometry: length in view direction, width across.
    NapalmZone g;
    g.center = {0.0f, 0.0f, 10.0f};
    g.dir = 0.0f; // +Z
    g.length = 22.0f;
    g.width = 6.0f;
    CHECK(inNapalmCarpet(g, {0.0f, 0.0f, 20.5f}));
    CHECK_FALSE(inNapalmCarpet(g, {0.0f, 0.0f, 21.5f}));
    CHECK(inNapalmCarpet(g, {2.9f, 0.0f, 10.0f}));
    CHECK_FALSE(inNapalmCarpet(g, {3.2f, 0.0f, 10.0f}));
    CHECK(napalmCellsAlong(g) == 11);
    CHECK(napalmCellsAcross(g) == 3);
}

TEST_CASE("KS Airstrike: Jammer Pulse briefly stuns all enemies, then 15 s less accurate & slower; bosses reduced") {
    const auto values = loadTestValues();
    const JammerPulseValues& jv = values->killstreaks.jammerPulse;
    Game game(airWaveMap(), values, 41, airLoadout());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    const int soldier = game.spawnEnemy(EnemyType::Soldier, {-4.0f, 0.0f, 14.0f}, PI);
    const int rusher = game.spawnEnemy(EnemyType::Rusher, {0.0f, 0.0f, 22.0f}, PI);
    const int shield = game.spawnEnemy(EnemyType::Shieldbearer, {4.0f, 0.0f, 14.0f}, PI);
    const int jugger = game.spawnEnemy(EnemyType::Juggernaut, {8.0f, 0.0f, 18.0f}, PI);
    const int sniper = game.spawnEnemy(EnemyType::Sniper, {-10.0f, 0.0f, 25.0f}, PI);
    const int pyro = game.spawnEnemy(EnemyType::Pyro, {-12.0f, 0.0f, 16.0f}, PI);
    const int phantom = game.spawnEnemy(EnemyType::Phantom, {12.0f, 0.0f, 20.0f}, PI);
    const int tech = game.spawnEnemy(EnemyType::Technician, {-14.0f, 0.0f, 28.0f}, PI);
    REQUIRE(pyro >= 0);
    REQUIRE(phantom >= 0);
    REQUIRE(tech >= 0);
    const std::vector<int> bosses = {jugger, pyro, phantom, tech};
    REQUIRE(soldier >= 0);
    REQUIRE(rusher >= 0);
    REQUIRE(shield >= 0);
    REQUIRE(jugger >= 0);
    REQUIRE(sniper >= 0);
    const std::vector<int> normals = {soldier, rusher, shield, sniper};

    game.mutableState().player.streakReadyMask = 0x7u;
    game.step({});
    const int xpBefore = game.state().hud.xpTotal;
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(countEvents(game, EventKind::JammerPulseIncoming) == 1);
    CHECK(game.state().hud.xpTotal == xpBefore); // Triggering grants no XP (Ammar, 29.11.2026)
    for (const ProgressEvent& fe : game.progressEvents()) CHECK(fe.xp == 0);
    CHECK((game.state().player.streakReadyMask & 1u) == 0u); // consumed
    const KsAirstrikeWorld& lw = game.state().fieldKs.airstrike;
    CHECK(lw.jammerIncoming > 0.0f);
    CHECK(lw.jammerOwner == 0);
    // During approach nothing takes effect yet.
    CHECK(KsAirstrikeLogic::debuffRem(game, static_cast<std::size_t>(soldier)) == doctest::Approx(0.0f));
    CHECK(KsAirstrikeLogic::hitFactor(game, static_cast<std::size_t>(soldier)) == doctest::Approx(1.0f));
    CHECK(enemy(game, soldier).blinded == doctest::Approx(0.0f));

    // A second Jammer Pulse during flyover is not consumed (slot stays ready).
    game.step({});
    game.mutableState().player.streakReadyMask |= 1u;
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
    CHECK(countEvents(game, EventKind::JammerPulseIncoming) == 0);
    CHECK((game.state().player.streakReadyMask & 1u) != 0u);
    game.mutableState().player.streakReadyMask &= static_cast<std::uint8_t>(~1u);

    // Flyover until map-wide pulse.
    int ticks = 3;
    int hits = 0;
    int affected = -1;
    while (game.state().fieldKs.airstrike.jammerIncoming > 0.0f && ticks < 600) {
        game.step({});
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::JammerPulseHit) {
                ++hits;
                affected = e.value;
            }
        }
        ++ticks;
    }
    CHECK(hits == 1);
    CHECK(affected == 8);
    CHECK(static_cast<float>(ticks) / 60.0f == doctest::Approx(jv.warningTime).epsilon(0.05));

    // All normal enemies: briefly stunned (flashed), 15 s debuff, factors per config, bit in mask.
    for (int n : normals) {
        INFO("Enemy " << n);
        const auto i = static_cast<std::size_t>(n);
        CHECK(enemy(game, n).blinded > jv.stunDuration - 0.05f);
        CHECK(KsAirstrikeLogic::debuffRem(game, i) == doctest::Approx(jv.debuffDuration).epsilon(0.01));
        CHECK(KsAirstrikeLogic::hitFactor(game, i) == doctest::Approx(jv.accuracyFactor));
        CHECK(KsAirstrikeLogic::speedFactor(game, i) == doctest::Approx(jv.speedFactor));
        CHECK(jamPulseAffected(lw, i));
    }
    // Bosses (Juggernaut, Pyromaniac, Phantom, Technician): only bossFactor of durations.
    for (int b : bosses) {
        INFO("Boss " << b);
        const auto bi = static_cast<std::size_t>(b);
        CHECK(enemy(game, b).blinded > 0.0f);
        CHECK(enemy(game, b).blinded <= jv.stunDuration * jv.bossFactor + 0.01f);
        CHECK(KsAirstrikeLogic::debuffRem(game, bi) == doctest::Approx(jv.debuffDuration * jv.bossFactor).epsilon(0.01));
        CHECK(jamPulseAffected(lw, bi));
    }
    // Specialist: Shield Bearer opens their shield.
    CHECK(enemy(game, shield).shieldOpen >= 0.85f);
    CHECK(lw.jammerRemaining == doctest::Approx(jv.debuffDuration).epsilon(0.01));

    // Enemies spawned after the pulse are not affected.
    const int spawnedAfter = game.spawnEnemy(EnemyType::Soldier, {-7.0f, 0.0f, 12.0f}, PI);
    REQUIRE(spawnedAfter >= 0);
    game.step({});
    CHECK(KsAirstrikeLogic::debuffRem(game, static_cast<std::size_t>(spawnedAfter)) == doctest::Approx(0.0f));
    CHECK(KsAirstrikeLogic::hitFactor(game, static_cast<std::size_t>(spawnedAfter)) == doctest::Approx(1.0f));
    CHECK(KsAirstrikeLogic::speedFactor(game, static_cast<std::size_t>(spawnedAfter)) == doctest::Approx(1.0f));
    CHECK_FALSE(jamPulseAffected(lw, static_cast<std::size_t>(spawnedAfter)));
    CHECK(enemy(game, spawnedAfter).blinded == doctest::Approx(0.0f));

    // After short stun: no longer flashed, but still slower & less accurate.
    float elapsed = 1.0f / 60.0f;
    auto waitUntil = [&](float secs) {
        while (elapsed < secs) {
            game.step({});
            elapsed += 1.0f / 60.0f;
        }
    };
    waitUntil(jv.stunDuration + 0.1f);
    CHECK(enemy(game, soldier).blinded == doctest::Approx(0.0f));
    CHECK(KsAirstrikeLogic::hitFactor(game, static_cast<std::size_t>(soldier)) == doctest::Approx(jv.accuracyFactor));

    // Boss debuff ends after debuffDuration * bossFactor, normal continues.
    waitUntil(jv.debuffDuration * jv.bossFactor + 0.1f);
    for (int b : bosses) {
        INFO("Boss " << b);
        const auto bi = static_cast<std::size_t>(b);
        REQUIRE(enemy(game, b).alive);
        CHECK(KsAirstrikeLogic::debuffRem(game, bi) == doctest::Approx(0.0f));
        CHECK(KsAirstrikeLogic::hitFactor(game, bi) == doctest::Approx(1.0f));
        CHECK(KsAirstrikeLogic::speedFactor(game, bi) == doctest::Approx(1.0f));
        CHECK_FALSE(jamPulseAffected(lw, bi));
    }
    CHECK(KsAirstrikeLogic::debuffRem(game, static_cast<std::size_t>(soldier)) > 0.0f);
    CHECK(jamPulseAffected(lw, static_cast<std::size_t>(soldier)));

    // After debuffDuration everything is over.
    waitUntil(jv.debuffDuration + 0.1f);
    for (int n : normals) {
        CHECK(KsAirstrikeLogic::debuffRem(game, static_cast<std::size_t>(n)) == doctest::Approx(0.0f));
        CHECK(KsAirstrikeLogic::hitFactor(game, static_cast<std::size_t>(n)) == doctest::Approx(1.0f));
        CHECK(KsAirstrikeLogic::speedFactor(game, static_cast<std::size_t>(n)) == doctest::Approx(1.0f));
    }
    CHECK(lw.jammerRemaining == doctest::Approx(0.0f));
    CHECK(lw.jammerMask.empty());
    CHECK(lw.jammerOwner == -1);
    CHECK(game.state().fieldKs.empty());
}

TEST_CASE("KS Airstrike: Napalm tactical tablet - cancel consumes nothing, map order confirms at custom coords/angle") {
    const auto values = loadTestValues();
    Game game(airWaveMap(), values, 43, airLoadout());
    game.setInvulnerable(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    game.step({});
    game.mutableState().player.streakReadyMask = 0x7u;
    const Vec3 target{18.5f, 0.0f, -22.25f};
    const float strikeDir = 1.05f;
    const PlayerState& s = game.state().player;
    const KsAirstrikePlayer& k = s.ksAirstrike;

    NapalmTablet nb = openNapalmTablet(game, target, strikeDir);
    REQUIRE(k.napalmAiming);
    CHECK((s.streakReadyMask & 2u) != 0u); // Opening tablet consumes nothing
    CHECK(k.napalmTargetValid);
    CHECK_FALSE(k.napalmRoofBlocked);
    // While tablet is open: no weapon in ADS, no shot even if BTN_FIRE is pressed without a map order.
    const int ammo0 = game.state().weapon.ammo;
    for (int i = 0; i < 10; ++i) game.step(nb.e(0));
    game.step(nb.e(BTN_FIRE));
    CHECK(k.napalmAiming);
    CHECK(game.state().weapon.ammo == ammo0);
    CHECK(game.state().fieldKs.airstrike.napalm.empty());

    // 1) Right-click cancels.
    game.step(nb.e(BTN_AIM));
    CHECK_FALSE(k.napalmAiming);
    CHECK((s.streakReadyMask & 2u) != 0u);
    CHECK(s.adsRatio == doctest::Approx(0.0f));
    CHECK(game.state().fieldKs.airstrike.napalm.empty());

    // 2) Pressing the killstreak key again cancels.
    game.step(nb.e(0));
    game.step(nb.e(BTN_STREAK_2));
    REQUIRE(k.napalmAiming);
    game.step(nb.e(0));
    game.step(nb.e(BTN_STREAK_2));
    CHECK_FALSE(k.napalmAiming);
    CHECK((s.streakReadyMask & 2u) != 0u);

    // 3) Weapon swap cancels.
    game.step(nb.e(0));
    game.step(nb.e(BTN_STREAK_2));
    REQUIRE(k.napalmAiming);
    game.step(nb.e(0));
    game.step(nb.e(BTN_WEAPON_2));
    CHECK_FALSE(k.napalmAiming);
    CHECK((s.streakReadyMask & 2u) != 0u);
    CHECK(game.state().fieldKs.airstrike.napalm.empty());
    runTicks(game, 0, 120, nb.yaw, nb.pitch);
    game.step(nb.e(BTN_WEAPON_1));
    runTicks(game, 0, 120, nb.yaw, nb.pitch);

    // 4) Tactical map order confirms at arbitrary map (x, z) and angle even while player faces away.
    nb = openNapalmTablet(game, target, strikeDir);
    REQUIRE(k.napalmAiming);
    for (int i = 0; i < 20; ++i) game.step(nb.e(0));
    const int ammo = game.state().weapon.ammo;
    REQUIRE(ammo > 0);
    const int xpBefore = game.state().hud.xpTotal;
    game.step(nb.confirm());
    CHECK_FALSE(k.napalmAiming);
    CHECK((s.streakReadyMask & 2u) == 0u);
    CHECK(countEvents(game, EventKind::NapalmCall) == 1);
    CHECK(game.state().hud.xpTotal == xpBefore); // Confirming grants no XP (Ammar, 29.11.2026)
    for (const ProgressEvent& fe : game.progressEvents()) CHECK(fe.xp == 0);
    CHECK(game.state().weapon.ammo == ammo);
    game.step(nb.e(BTN_FIRE)); // held: short lockout like Mortar
    CHECK(game.state().weapon.ammo == ammo);
    const auto& list = game.state().fieldKs.airstrike.napalm;
    REQUIRE(list.size() == 1u);
    CHECK(list[0].owner == 0);
    CHECK(list[0].center.x == doctest::Approx(target.x).epsilon(0.05));
    CHECK(list[0].center.z == doctest::Approx(target.z).epsilon(0.05));
    CHECK(list[0].dir == doctest::Approx(strikeDir).epsilon(0.001));
    CHECK(list[0].length == doctest::Approx(values->killstreaks.napalm.length));
    CHECK(list[0].width == doctest::Approx(values->killstreaks.napalm.width));
    CHECK(list[0].warning > 0.0f);

    // Afterwards the weapon is ready for normal use again.
    runTicks(game, 0, 30, nb.yaw, nb.pitch);
    runTicks(game, BTN_FIRE, 20, nb.yaw, nb.pitch);
    CHECK(game.state().weapon.ammo < ammo);

    // Without ready slot, the key does not open the tablet.
    game.step(nb.e(0));
    game.step(nb.e(BTN_STREAK_2));
    CHECK_FALSE(k.napalmAiming);
}

TEST_CASE("KS Airstrike: Napalm map bounds clamping (Industrial Compound and test map) and Recording round-trip") {
    const auto values = loadTestValues();
    // Industrial map clamps out-of-bounds orders cleanly to [-FENCE_X, +FENCE_X] x [-FENCE_Z, +FENCE_Z].
    {
        Map ind = buildIndustrialMap();
        const NapalmMapBounds b = napalmMapBounds(ind);
        CHECK(b.minX == doctest::Approx(-industrial::FENCE_X));
        CHECK(b.maxX == doctest::Approx(industrial::FENCE_X));
        CHECK(b.minZ == doctest::Approx(-industrial::FENCE_Z));
        CHECK(b.maxZ == doctest::Approx(industrial::FENCE_Z));

        Game game(ind, values, 44, airLoadout());
        game.setInvulnerable(true);
        game.stopWaves();
        game.step({});
        game.mutableState().player.streakReadyMask = 0x2u;
        NapalmTablet nb = openNapalmTablet(game, {250.0f, 0.0f, -180.0f}, -0.75f);
        game.step(nb.confirm());
        REQUIRE(game.state().fieldKs.airstrike.napalm.size() == 1u);
        const NapalmZone& z = game.state().fieldKs.airstrike.napalm[0];
        CHECK(z.center.x == doctest::Approx(industrial::FENCE_X));
        CHECK(z.center.z == doctest::Approx(-industrial::FENCE_Z));
        CHECK(z.dir == doctest::Approx(-0.75f).epsilon(0.001));
    }
    // Recording text round-trip preserves hasNapalmOrder cleanly and stays backward compatible.
    {
        Recording rec;
        rec.scene = "waves";
        rec.seed = 7;
        Input normal{BTN_FORWARD, 0.25f, -0.1f};
        Input ordered{0, 0.25f, -0.1f};
        ordered.hasNapalmOrder = true;
        ordered.napalmX = -14.5f;
        ordered.napalmZ = 22.25f;
        ordered.napalmDir = 1.2f;
        rec.ticks = {normal, ordered};
        const std::string txt = toText(rec);
        std::string err;
        const auto parsed = recordingFromText(txt, &err);
        REQUIRE_MESSAGE(parsed.has_value(), err);
        REQUIRE(parsed->ticks.size() == 2u);
        CHECK_FALSE(parsed->ticks[0].hasNapalmOrder);
        CHECK(parsed->ticks[1].hasNapalmOrder);
        CHECK(parsed->ticks[1].napalmX == doctest::Approx(-14.5f));
        CHECK(parsed->ticks[1].napalmZ == doctest::Approx(22.25f));
        CHECK(parsed->ticks[1].napalmDir == doctest::Approx(1.2f));
    }
}

TEST_CASE("KS Airstrike: Napalm burns enemies inside the carpet, not beside it; kills count as killstreak") {
    const auto values = loadTestValues();
    const NapalmValues& nv = values->killstreaks.napalm;
    Game game(airWaveMap(), values, 47, airLoadout());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    game.step({});
    const Vec3 target{0.0f, 0.0f, 16.0f};
    const int center = game.spawnEnemy(EnemyType::Soldier, target, PI);
    const int back = game.spawnEnemy(EnemyType::Soldier, target + Vec3{1.0f, 0.0f, 9.5f}, PI);
    const int beside = game.spawnEnemy(EnemyType::Soldier, target + Vec3{0.5f * nv.width + 3.0f, 0.0f, 0.0f}, PI);
    const int behind = game.spawnEnemy(EnemyType::Soldier, target + Vec3{0.0f, 0.0f, 0.5f * nv.length + 3.0f}, PI);
    const int jugger = game.spawnEnemy(EnemyType::Juggernaut, target + Vec3{-1.5f, 0.0f, -3.0f}, PI);
    REQUIRE(center >= 0);
    REQUIRE(back >= 0);
    REQUIRE(beside >= 0);
    REQUIRE(behind >= 0);
    REQUIRE(jugger >= 0);
    const float juggerHp = enemy(game, jugger).health;

    game.mutableState().player.streakReadyMask = 0x2u;
    NapalmTablet nb = openNapalmTablet(game, target, 0.0f);
    REQUIRE(game.state().player.ksAirstrike.napalmAiming);
    REQUIRE(game.state().player.ksAirstrike.napalmTargetValid);
    game.step(nb.confirm());
    REQUIRE(game.state().fieldKs.airstrike.napalm.size() == 1u);
    const int streakBefore = game.state().player.killstreak;

    // During warning (jet incoming) nothing burns yet.
    int impacts = 0, killstreakKills = 0, otherKills = 0, burnEvents = 0, feedNapalm = 0;
    float elapsed = 1.0f / 60.0f;
    auto tick = [&]() {
        game.step(nb.e(0));
        elapsed += 1.0f / 60.0f;
        impacts += countEvents(game, EventKind::NapalmImpact);
        burnEvents += countEvents(game, EventKind::NapalmBurn);
        for (const ProgressEvent& fe : game.progressEvents()) {
            if (fe.kind != ProgressEvent::Kind::Kill) continue;
            if (fe.source == KillSource::Killstreak) {
                ++killstreakKills;
                // Kill feed (Integration, Board #35): the new line carries KillstreakKind Napalm.
                const KillFeedEntry& k = game.state().hud.killFeed.back();
                feedNapalm += (k.source == KillSource::Killstreak && k.weapon == static_cast<int>(KillstreakKind::Napalm)) ? 1 : 0;
            } else {
                ++otherKills;
            }
        }
    };
    while (elapsed < nv.warningTime - 0.1f) tick();
    CHECK(impacts == 0);
    CHECK(enemy(game, center).health == doctest::Approx(values->soldier.health));
    CHECK(enemy(game, center).burning == doctest::Approx(0.0f));

    // Impact, fire front, 3 s burn.
    while (elapsed < nv.warningTime + NAPALM_IGNITE_DURATION + 3.0f) tick();
    CHECK(impacts == 1);
    CHECK(burnEvents >= 1);
    CHECK_FALSE(enemy(game, center).alive);
    CHECK_FALSE(enemy(game, back).alive);
    CHECK(enemy(game, beside).alive);
    CHECK(enemy(game, beside).health == doctest::Approx(values->soldier.health));
    CHECK(enemy(game, beside).burning == doctest::Approx(0.0f));
    CHECK(enemy(game, behind).alive);
    CHECK(enemy(game, behind).health == doctest::Approx(values->soldier.health));
    CHECK(enemy(game, jugger).alive); // Boss with high HP burns, but survives 3 s
    CHECK(enemy(game, jugger).burning > 0.0f);
    CHECK(enemy(game, jugger).health < juggerHp);
    CHECK(killstreakKills == 2);
    CHECK(feedNapalm == 2); // Integration: kill feed icon "streak_napalm"
    CHECK(otherKills == 0);
    CHECK(game.state().player.killstreak == streakBefore); // Napalm kills do not recharge the streak

    // After `duration` and afterburn (`1.5 s`), the carpet is gone and nothing keeps burning.
    while (elapsed < nv.warningTime + nv.duration + 1.8f) tick();
    CHECK(game.state().fieldKs.airstrike.napalm.empty());
    CHECK(game.state().fieldKs.empty());
    if (enemy(game, jugger).alive) CHECK(enemy(game, jugger).burning == doctest::Approx(0.0f));
}

TEST_CASE("KS Airstrike: Napalm does not damage players (playerDamageFactor 0), with factor > 0 it does") {
    for (const float factor : {0.0f, 0.5f}) {
        CAPTURE(factor);
        auto w = std::make_shared<Values>(*loadTestValues());
        w->killstreaks.napalm.playerDamageFactor = factor;
        Game game(airWaveMap(), w, 53, airLoadout());
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.step({});
        game.mutableState().player.streakReadyMask = 0x2u;
        // 8 m ahead: the 28 m long carpet reaches behind the player, standing in the middle of the fire.
        NapalmTablet nb = openNapalmTablet(game, {0.0f, 0.0f, 8.0f}, 0.0f);
        REQUIRE(game.state().player.ksAirstrike.napalmTargetValid);
        game.step(nb.confirm());
        REQUIRE(game.state().fieldKs.airstrike.napalm.size() == 1u);
        REQUIRE(inNapalmCarpet(game.state().fieldKs.airstrike.napalm[0], game.state().player.pos));
        const float before = game.state().player.health + game.state().player.armor;
        runTicks(game, 0, seconds(w->killstreaks.napalm.warningTime + 3.0f), nb.yaw, nb.pitch);
        const float after = game.state().player.health + game.state().player.armor;
        if (factor <= 0.0f) {
            CHECK(after == doctest::Approx(before));
        } else {
            CHECK(after < before - 10.0f);
        }
    }
}

TEST_CASE("KS Airstrike: Napalm tablet confirms over roofs (lands on roof top); sheltered enemies underneath do not burn") {
    const auto values = loadTestValues();
    Map m = airWaveMap();
    m.blocks.push_back(wall({0.0f, 4.2f, 15.0f}, {12.0f, 0.4f, 10.0f})); // Roof over z = 10 .. 20 at 4 m height
    Game game(m, values, 59, airLoadout());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    game.step({});
    game.mutableState().player.streakReadyMask = 0x2u;

    const int inOpen = game.spawnEnemy(EnemyType::Soldier, {1.0f, 0.0f, 5.0f}, PI);
    const int underRoof = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 13.0f}, PI);
    REQUIRE(inOpen >= 0);
    REQUIRE(underRoof >= 0);

    // Ordering directly over the roof succeeds without roof-block rejection; cells over the roof impact on top of the roof.
    NapalmTablet nb = openNapalmTablet(game, {0.0f, 0.0f, 12.0f}, 0.0f);
    const KsAirstrikePlayer& ks = game.state().player.ksAirstrike;
    REQUIRE(ks.napalmAiming);
    CHECK(ks.napalmTargetValid);
    CHECK_FALSE(ks.napalmRoofBlocked);
    game.step(nb.confirm());
    CHECK_FALSE(ks.napalmAiming);
    CHECK((game.state().player.streakReadyMask & 2u) == 0u);
    REQUIRE(game.state().fieldKs.airstrike.napalm.size() == 1u);
    const NapalmZone f = game.state().fieldKs.airstrike.napalm[0];
    CHECK(f.center.y > 4.0f); // center resolved on top of roof
    REQUIRE(inNapalmCarpet(f, enemy(game, inOpen).figure.pos));
    REQUIRE(inNapalmCarpet(f, enemy(game, underRoof).figure.pos));
    const std::vector<float> h = KsAirstrikeLogic::napalmHeights(game, 0);
    REQUIRE(h.size() == static_cast<std::size_t>(napalmCellsAlong(f) * napalmCellsAcross(f)));
    CHECK(*std::max_element(h.begin(), h.end()) > 4.0f);  // Cells over the roof: impact on top of roof
    CHECK(*std::min_element(h.begin(), h.end()) < 0.5f);  // Cells in the open: on the ground
    runTicks(game, 0, seconds(values->killstreaks.napalm.warningTime + NAPALM_IGNITE_DURATION + 3.0f), nb.yaw, nb.pitch);
    CHECK_FALSE(enemy(game, inOpen).alive);
    CHECK(enemy(game, underRoof).alive);
    CHECK(enemy(game, underRoof).health == doctest::Approx(values->soldier.health));
}

TEST_CASE("KS Airstrike: designator disappears on EMP and when downed; game remains deterministic") {
    const auto values = loadTestValues();
    auto run = [&](bool withEmp) {
        Game game(airWaveMap(), values, 61, airLoadout());
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.step({});
        game.mutableState().player.streakReadyMask = 0x3u;
        NapalmTablet nb = openNapalmTablet(game, {0.0f, 0.0f, 12.0f}, 0.0f);
        REQUIRE(game.state().player.ksAirstrike.napalmAiming);
        if (withEmp) {
            game.testSetBossEffects(2.0f, 0.0f);
            game.step(nb.e(0));
            CHECK_FALSE(game.state().player.ksAirstrike.napalmAiming);
            CHECK((game.state().player.streakReadyMask & 2u) != 0u);
        }
        game.step(nb.e(BTN_AIM));
        runTicks(game, 0, 5, nb.yaw, nb.pitch);
        game.step(nb.e(BTN_STREAK_1));
        runTicks(game, 0, 400, nb.yaw, nb.pitch);
        return game.checksum();
    };
    CHECK(run(false) == run(false));
    CHECK(run(true) == run(true));

    // Death: tablet also disappears without consuming the slot.
    Game game(airWaveMap(), values, 62, airLoadout());
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    game.step({});
    game.mutableState().player.streakReadyMask = 0x2u;
    NapalmTablet nb = openNapalmTablet(game, {0.0f, 0.0f, 12.0f}, 0.0f);
    REQUIRE(game.state().player.ksAirstrike.napalmAiming);
    game.damagePlayer(99999.0f, {0.0f, 0.0f, 10.0f});
    game.step(nb.e(0));
    CHECK(game.state().player.dead);
    CHECK_FALSE(game.state().player.ksAirstrike.napalmAiming);
    CHECK(game.state().fieldKs.airstrike.napalm.empty());
}

TEST_CASE("KS Airstrike: co-op client prediction (0 ms) - open tablet, map order confirm without shot, cancel, mortar key") {
    const auto values = loadTestValues();
    // 1) Open tablet, confirm via map order (locally just stow), right-click cancel
    {
        Game game(airWaveMap(), values, 67, airLoadout());
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.mutableState().player.streakReadyMask = 0x2u;
        auto vs = [&](std::uint32_t t) { game.stepClientPrediction({t, 0.0f, 0.0f}); };
        const KsAirstrikePlayer& k = game.state().player.ksAirstrike;
        vs(0);
        vs(BTN_STREAK_2);
        REQUIRE(k.napalmAiming);
        CHECK(countEvents(game, EventKind::WeaponDraw) == 1);
        vs(0);
        CHECK(k.napalmTargetValid);
        CHECK_FALSE(k.napalmRoofBlocked);
        const int ammo = game.state().weapon.ammo;
        for (int i = 0; i < 10; ++i) vs(0);
        // Raw BTN_FIRE without map order does not close tablet or shoot.
        vs(BTN_FIRE);
        CHECK(k.napalmAiming);
        CHECK(game.state().weapon.ammo == ammo);
        // Map order stows tablet locally at 0 ms without shooting.
        Input ord{0, 0.0f, 0.0f};
        ord.hasNapalmOrder = true;
        ord.napalmX = 12.0f;
        ord.napalmZ = 14.0f;
        ord.napalmDir = 0.5f;
        game.stepClientPrediction(ord);
        CHECK_FALSE(k.napalmAiming);
        CHECK((game.state().player.streakReadyMask & 2u) != 0u); // Bit comes from server
        CHECK(game.state().fieldKs.airstrike.napalm.empty());    // Zone comes from server
        CHECK(game.state().weapon.ammo == ammo);
        vs(BTN_FIRE);
        CHECK(game.state().weapon.ammo == ammo);
        for (int i = 0; i < 30; ++i) vs(0);
        vs(BTN_STREAK_2);
        REQUIRE(k.napalmAiming);
        vs(0);
        vs(BTN_AIM);
        CHECK_FALSE(k.napalmAiming);
        CHECK(game.state().player.adsRatio == doctest::Approx(0.0f));
    }
    // 2) Mortar key while Napalm tablet is open: client and server both switch to Mortar designator.
    Loadout lo;
    lo.killstreaks = {KillstreakKind::JammerPulse, KillstreakKind::Napalm, KillstreakKind::MortarStrike};
    for (const bool client : {true, false}) {
        CAPTURE(client);
        Game game(airWaveMap(), values, 69, lo);
        game.setInvulnerable(true);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.mutableState().player.streakReadyMask = 0x6u;
        const AimAngles b = aimAt(game, {0.0f, 0.0f, 14.0f});
        auto tick = [&](std::uint32_t t) {
            if (client) game.stepClientPrediction({t, b.yaw, b.pitch});
            else game.step({t, b.yaw, b.pitch});
        };
        tick(0);
        tick(BTN_STREAK_2);
        REQUIRE(game.state().player.ksAirstrike.napalmAiming);
        tick(0);
        tick(BTN_STREAK_3);
        CHECK_FALSE(game.state().player.ksAirstrike.napalmAiming);
        CHECK(game.state().player.mortarAiming);
        CHECK((game.state().player.streakReadyMask & 6u) == 6u);
    }
}

TEST_CASE("KS Airstrike: Napalm with knife equipped - no stab on confirm, weapon returns afterwards") {
    const auto values = loadTestValues();
    Game game(airWaveMap(), values, 71, airLoadout());
    game.setInvulnerable(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    const AimAngles b = aimAt(game, {0.0f, 0.0f, 14.0f});
    game.step({0, b.yaw, b.pitch});
    game.step({BTN_EQUIP_KNIFE, b.yaw, b.pitch});
    runTicks(game, 0, 90, b.yaw, b.pitch);
    REQUIRE(game.state().player.knifeEquipped);
    game.mutableState().player.streakReadyMask = 0x2u;
    NapalmTablet nb = openNapalmTablet(game, {0.0f, 0.0f, 14.0f}, 0.0f);
    REQUIRE(game.state().player.ksAirstrike.napalmAiming);
    CHECK_FALSE(game.state().player.knifeEquipped); // Knife stowed, tablet is open
    int stabs = 0;
    game.step(nb.confirm());
    stabs += countEvents(game, EventKind::KnifeSwing);
    CHECK(game.state().fieldKs.airstrike.napalm.size() == 1u);
    for (int i = 0; i < 40; ++i) {
        game.step(nb.e(0));
        stabs += countEvents(game, EventKind::KnifeSwing);
    }
    CHECK(stabs == 0);
    CHECK_FALSE(game.state().player.knifeEquipped);
    const int ammo = game.state().weapon.ammo;
    runTicks(game, BTN_FIRE, 20, nb.yaw, nb.pitch);
    CHECK(game.state().weapon.ammo < ammo); // Firearm is back in hand and fires
}

TEST_CASE("KS Airstrike: co-op core - player 2 (non-host) triggers both, all see effect and carpet") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.jammerPulse.kills = 1;
    w->killstreaks.napalm.kills = 2;
    w->killstreaks.uavKills = 3;
    w->killstreaks.mortarKills = 30;
    w->killstreaks.overdriveKills = 40;
    Loadout lo = airLoadout();
    Game game(airWaveMap(), w, 4712, lo);
    game.enableCoop(true);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Buddy", lo));
    game.stopWaves();

    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = active[1] = true;
    std::array<Input, MAX_COOP_PLAYERS> e{};
    e[0].yaw = 0.0f;
    e[1].yaw = 0.0f;
    game.stepCoop(e, active);
    const Vec3 o1 = game.stateForPlayer(1).player.pos;

    // Two knife kills by player 2 -> Jammer Pulse (1) and Napalm (2) ready.
    for (int n = 0; n < 2; ++n) {
        const int g = game.spawnEnemy(EnemyType::Soldier, o1 + Vec3{0.0f, 0.0f, 1.15f}, 0.0f);
        REQUIRE(g >= 0);
        e[1].buttons = BTN_KNIFE;
        game.stepCoop(e, active);
        e[1].buttons = 0;
        for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 6; ++t) game.stepCoop(e, active);
    }
    REQUIRE((game.stateForPlayer(1).player.streakReadyMask & 3u) == 3u);

    // Enemies far ahead that the pulse should hit.
    const int g1 = game.spawnEnemy(EnemyType::Soldier, o1 + Vec3{-3.0f, 0.0f, 25.0f}, PI);
    const int g2 = game.spawnEnemy(EnemyType::Grenadier, o1 + Vec3{3.0f, 0.0f, 25.0f}, PI);
    REQUIRE(g1 >= 0);
    REQUIRE(g2 >= 0);

    e[1].buttons = BTN_STREAK_1;
    game.stepCoop(e, active);
    e[1].buttons = 0;
    bool incomingEventForHost = false;
    for (const Event& ev : game.events()) {
        if (ev.kind == EventKind::JammerPulseIncoming) {
            CHECK(ev.player == 1);
            incomingEventForHost = true;
        }
    }
    CHECK(incomingEventForHost);
    CHECK((game.stateForPlayer(1).player.streakReadyMask & 1u) == 0u);
    CHECK(game.stateForPlayer(0).fieldKs.airstrike.jammerIncoming > 0.0f);
    CHECK(game.stateForPlayer(0).fieldKs.airstrike.jammerOwner == 1);
    for (int t = 0; t < seconds(w->killstreaks.jammerPulse.warningTime) + 2; ++t) game.stepCoop(e, active);
    const GameState view0 = game.stateForPlayer(0);
    CHECK(jamPulseAffected(view0.fieldKs.airstrike, static_cast<std::size_t>(g1)));
    CHECK(jamPulseAffected(view0.fieldKs.airstrike, static_cast<std::size_t>(g2)));
    CHECK(view0.fieldKs.airstrike.jammerRemaining > 10.0f);
    CHECK(KsAirstrikeLogic::hitFactor(game, static_cast<std::size_t>(g1)) ==
          doctest::Approx(w->killstreaks.jammerPulse.accuracyFactor));

    // Napalm: player 2 opens tablet (teammates see it via bit), confirms map coords; carpet is there for everyone.
    const Vec3 target = o1 + Vec3{0.0f, 0.0f, 14.0f};
    game.stepCoop(e, active);
    e[1].buttons = BTN_STREAK_2;
    game.stepCoop(e, active);
    e[1].buttons = 0;
    game.stepCoop(e, active);
    REQUIRE(game.stateForPlayer(1).player.ksAirstrike.napalmAiming);
    bool bitAtHost = false;
    for (const TeammateState& m : game.stateForPlayer(0).teammates) {
        if (m.slot == 1) bitAtHost = (m.ksAirstrikeBits & 1u) != 0u;
    }
    CHECK(bitAtHost);
    e[1].hasNapalmOrder = true;
    e[1].napalmX = target.x;
    e[1].napalmZ = target.z;
    e[1].napalmDir = 0.0f;
    game.stepCoop(e, active);
    e[1].hasNapalmOrder = false;
    CHECK((game.stateForPlayer(1).player.streakReadyMask & 2u) == 0u);
    REQUIRE(game.stateForPlayer(0).fieldKs.airstrike.napalm.size() == 1u);
    CHECK(game.stateForPlayer(0).fieldKs.airstrike.napalm[0].owner == 1);

    // Kills in the carpet belong to player 2 and count as killstreak.
    const int victim = game.spawnEnemy(EnemyType::Soldier, target, PI);
    REQUIRE(victim >= 0);
    int killsBy1 = 0;
    for (int t = 0; t < seconds(w->killstreaks.napalm.warningTime + 3.5f); ++t) {
        game.stepCoop(e, active);
        for (const ProgressEvent& fe : game.progressEvents()) {
            if (fe.kind == ProgressEvent::Kind::Kill && fe.source == KillSource::Killstreak && fe.player == 1) {
                ++killsBy1;
            }
        }
    }
    CHECK(killsBy1 >= 1);
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(victim)].alive);
}

TEST_CASE("KS Airstrike: real co-op against local CoopServer (port 27972) - non-host triggers, both clients see it") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.jammerPulse.kills = 1;
    w->killstreaks.napalm.kills = 2;
    w->killstreaks.uavKills = 3;
    w->killstreaks.mortarKills = 30;
    w->killstreaks.overdriveKills = 40;

    CoopServer server(w, true);
    std::string error;
    constexpr std::uint16_t TEST_PORT = 27972;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &error), error);

    struct Client {
        NetClient net;
        std::string name;
        bool welcome = false;
        bool round = false;
        int slot = -1;
        bool hasSnapshot = false;
        PacketSnapshot latest;
        PacketFieldKsWorld fieldKs;
        bool hasFieldKs = false;
        std::vector<Event> events;
        std::uint32_t seq = 1;
        Input input;
    };
    Client host, guest;
    host.name = "Ammar";
    guest.name = "Buddy";
    REQUIRE_MESSAGE(host.net.connect("127.0.0.1", TEST_PORT, &error), error);

    bool readySent = false;
    std::vector<NetClient::Message> msgs;
    auto process = [&](Client& c) {
        c.net.poll(msgs);
        for (const auto& msg : msgs) {
            if (msg.kind == NetClient::Message::Kind::Connected) {
                PacketHello h;
                h.name = c.name;
                h.loadoutText = "primary=assault_rifle;killstreaks=jammer_pulse,napalm,uav";
                c.net.send(packHello(h), true);
            } else if (msg.kind == NetClient::Message::Kind::Packet) {
                if (msg.packetKind == PacketKind::Welcome) {
                    PacketWelcome wk;
                    REQUIRE(unpackWelcome(msg.data.data(), msg.data.size(), wk));
                    REQUIRE(wk.accepted);
                    c.slot = wk.ownSlot;
                    c.welcome = true;
                } else if (msg.packetKind == PacketKind::RoundStart) {
                    c.round = true;
                } else if (msg.packetKind == PacketKind::Snapshot) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(msg.data.data(), msg.data.size(), sn)) {
                        c.latest = std::move(sn);
                        c.hasSnapshot = true;
                    }
                } else if (msg.packetKind == PacketKind::FieldKsWorld) {
                    PacketFieldKsWorld fk;
                    if (unpackFieldKsWorld(msg.data.data(), msg.data.size(), fk)) {
                        c.fieldKs = std::move(fk);
                        c.hasFieldKs = true;
                    }
                } else if (msg.packetKind == PacketKind::EventPacket) {
                    PacketEvents ep;
                    if (unpackEvent(msg.data.data(), msg.data.size(), ep)) {
                        for (const Event& ev : ep.events) c.events.push_back(ev);
                    }
                }
            }
        }
    };
    auto sendInput = [&](Client& c) {
        if (!c.round) return;
        PacketClientInput ce;
        ce.seq = c.seq++;
        ce.input = c.input;
        c.net.send(packClientInput(ce), false);
    };
    auto tick = [&]() {
        sendInput(host);
        sendInput(guest);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.step();
        process(host);
        if (guest.welcome || guest.slot >= -1) process(guest);
    };

    for (int i = 0; i < 200 && !host.welcome; ++i) tick();
    REQUIRE(host.welcome);
    REQUIRE_MESSAGE(guest.net.connect("127.0.0.1", TEST_PORT, &error), error);
    for (int i = 0; i < 200 && !guest.welcome; ++i) tick();
    REQUIRE(guest.welcome);
    REQUIRE(guest.slot != host.slot);
    if (!readySent) {
        PacketLobbyAction a;
        a.ready = true;
        host.net.send(packLobbyAction(a), true);
        guest.net.send(packLobbyAction(a), true);
        readySent = true;
    }
    for (int i = 0; i < 400 && !(host.round && guest.round && host.hasSnapshot && guest.hasSnapshot); ++i) tick();
    REQUIRE(host.round);
    REQUIRE(guest.round);
    REQUIRE(guest.hasSnapshot);

    Game* sp = const_cast<Game*>(server.game());
    REQUIRE(sp != nullptr);
    sp->setInvulnerable(true);
    sp->setEnemiesStandStill(true);
    sp->stopWaves();
    for (int i = 0; i < 10; ++i) tick();
    const Vec3 og = sp->stateForPlayer(guest.slot).player.pos;
    const float yawGuest = sp->stateForPlayer(guest.slot).player.yaw;
    const Vec3 forward{std::sin(yawGuest), 0.0f, std::cos(yawGuest)};
    guest.input.yaw = yawGuest;
    auto wait = [&](int n) {
        for (int t = 0; t < n; ++t) tick();
    };

    // Two knife kills by guest -> both killstreaks ready.
    for (int n = 0; n < 2; ++n) {
        const int g = sp->spawnEnemy(EnemyType::Soldier, og + forward * 1.15f, yawGuest + PI);
        REQUIRE(g >= 0);
        guest.input.buttons = BTN_KNIFE;
        tick();
        guest.input.buttons = 0;
        wait(static_cast<int>(w->knife.duration * 60.0f) + 12);
    }
    wait(12);
    REQUIRE((guest.latest.player.streakReadyMask & 3u) == 3u);

    // Jammer Pulse over the network.
    const int g1 = sp->spawnEnemy(EnemyType::Soldier, og + forward * 25.0f, yawGuest + PI);
    REQUIRE(g1 >= 0);
    host.events.clear();
    guest.events.clear();
    guest.input.buttons = BTN_STREAK_1;
    tick();
    guest.input.buttons = 0;
    wait(6);
    CHECK((guest.latest.player.streakReadyMask & 1u) == 0u);
    REQUIRE(host.hasFieldKs);
    CHECK(host.fieldKs.world.airstrike.jammerOwner == guest.slot);
    CHECK(host.fieldKs.world.airstrike.jammerIncoming > 0.0f);
    CHECK(countKind(host.events, EventKind::JammerPulseIncoming) == 1);
    CHECK(countKind(guest.events, EventKind::JammerPulseIncoming) == 1);
    wait(seconds(w->killstreaks.jammerPulse.warningTime) + 12);
    CHECK(countKind(host.events, EventKind::JammerPulseHit) == 1);
    CHECK(countKind(guest.events, EventKind::JammerPulseHit) == 1);
    CHECK(jamPulseAffected(host.fieldKs.world.airstrike, static_cast<std::size_t>(g1)));
    CHECK(jamPulseAffected(guest.fieldKs.world.airstrike, static_cast<std::size_t>(g1)));
    CHECK(guest.fieldKs.world.airstrike.jammerRemaining > 10.0f);
    // The stunned enemy arrives in the host's snapshot as "flashed" (stun visible).
    bool stunInSnapshot = false;
    for (const auto& ge : host.latest.enemies) {
        if (ge.index == static_cast<std::uint16_t>(g1)) stunInSnapshot = ge.state.blinded > 0.0f;
    }
    CHECK(stunInSnapshot);

    // Napalm over the network: open tactical tablet, send map strike order (x, z, dir) in PacketClientInput.
    guest.input.buttons = BTN_STREAK_2;
    tick();
    guest.input.buttons = 0;
    wait(10);
    REQUIRE(guest.latest.player.ksAirstrike.napalmAiming);
    bool bitAtHost = false;
    for (const TeammateState& m : host.latest.teammates) {
        if (m.slot == guest.slot) bitAtHost = (m.ksAirstrikeBits & 1u) != 0u;
    }
    CHECK(bitAtHost);
    const float orderX = 14.25f;
    const float orderZ = -18.5f;
    const float orderDir = 0.85f;
    guest.input.hasNapalmOrder = true;
    guest.input.napalmX = orderX;
    guest.input.napalmZ = orderZ;
    guest.input.napalmDir = orderDir;
    tick();
    guest.input.hasNapalmOrder = false;
    wait(12);
    CHECK((guest.latest.player.streakReadyMask & 2u) == 0u);
    CHECK_FALSE(guest.latest.player.ksAirstrike.napalmAiming);
    REQUIRE(host.fieldKs.world.airstrike.napalm.size() == 1u);
    REQUIRE(guest.fieldKs.world.airstrike.napalm.size() == 1u);
    CHECK(host.fieldKs.world.airstrike.napalm[0].owner == guest.slot);
    CHECK(host.fieldKs.world.airstrike.napalm[0].center.x == doctest::Approx(orderX).epsilon(0.1));
    CHECK(host.fieldKs.world.airstrike.napalm[0].center.z == doctest::Approx(orderZ).epsilon(0.1));
    CHECK(host.fieldKs.world.airstrike.napalm[0].dir == doctest::Approx(orderDir).epsilon(0.01));
    CHECK(countKind(host.events, EventKind::NapalmCall) == 1);
    wait(seconds(w->killstreaks.napalm.warningTime) + 12);
    CHECK(countKind(host.events, EventKind::NapalmImpact) == 1);
    CHECK(countKind(guest.events, EventKind::NapalmImpact) == 1);
    CHECK(host.fieldKs.world.airstrike.napalm[0].age > 0.0f);

    host.net.disconnect();
    guest.net.disconnect();
    server.stop();
}

TEST_CASE("KS Airstrike: [C] while aiming Napalm behaves like Mortar aiming (server and client prediction)") {
    const auto values = loadTestValues();
    Loadout lo;
    lo.killstreaks = {KillstreakKind::JammerPulse, KillstreakKind::Napalm, KillstreakKind::MortarStrike};
    // Server/Solo: Napalm and Mortar compared, each with full and half field charge.
    for (const bool napalm : {true, false}) {
        for (const float charge : {1.0f, 0.5f}) {
            CAPTURE(napalm);
            CAPTURE(charge);
            Game game(airWaveMap(), values, 73, lo);
            game.setInvulnerable(true);
            game.stopWaves();
            game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
            const AimAngles b = aimAt(game, {0.0f, 0.0f, 14.0f});
            game.step({0, b.yaw, b.pitch});
            game.mutableState().player.streakReadyMask = 0x6u;
            game.mutableState().player.fieldCharge = charge;
            game.step({napalm ? BTN_STREAK_2 : BTN_STREAK_3, b.yaw, b.pitch});
            game.step({0, b.yaw, b.pitch});
            auto aiming = [&]() {
                return napalm ? game.state().player.ksAirstrike.napalmAiming : game.state().player.mortarAiming;
            };
            REQUIRE(aiming());
            const std::size_t objectsBefore = game.state().worldObjects.size();
            game.step({BTN_FIELD_UPGRADE, b.yaw, b.pitch});
            if (charge >= 1.0f) {
                CHECK_FALSE(aiming());                                            // cancelled ...
                CHECK((game.state().player.streakReadyMask & 6u) == 6u);          // ... without consumption
                CHECK(game.state().worldObjects.size() == objectsBefore + 1u);    // box is placed
                CHECK(game.state().player.fieldCharge == doctest::Approx(0.0f));
            } else {
                CHECK(aiming()); // Charge not full: [C] does nothing, designator remains
                CHECK(game.state().worldObjects.size() == objectsBefore);
            }
            CHECK(game.state().fieldKs.airstrike.napalm.empty());
        }
    }
    // Co-op client prediction: [C] with full charge stows the Napalm device locally, with half charge it does not.
    for (const float charge : {1.0f, 0.5f}) {
        CAPTURE(charge);
        Game game(airWaveMap(), values, 74, airLoadout());
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.mutableState().player.streakReadyMask = 0x2u;
        game.mutableState().player.fieldCharge = charge;
        const AimAngles b = aimAt(game, {0.0f, 0.0f, 14.0f});
        auto vs = [&](std::uint32_t t) { game.stepClientPrediction({t, b.yaw, b.pitch}); };
        vs(0);
        vs(BTN_STREAK_2);
        vs(0);
        REQUIRE(game.state().player.ksAirstrike.napalmAiming);
        vs(BTN_FIELD_UPGRADE);
        CHECK(game.state().player.ksAirstrike.napalmAiming == (charge < 1.0f));
        CHECK((game.state().player.streakReadyMask & 2u) != 0u);
    }
}

TEST_CASE("KS Airstrike: Napalm 1.5s real afterburn continues dealing damage after carpet expires") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.napalm.duration = 2.0f; // short carpet so Juggernaut survives and takes afterburn afterward
    Game game(airWaveMap(), w, 91, airLoadout());
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();
    game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
    game.step({});
    const int jug = game.spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 14.0f}, PI);
    REQUIRE(jug >= 0);

    game.mutableState().player.streakReadyMask = 0x2u;
    NapalmTablet nb = openNapalmTablet(game, {0.0f, 0.0f, 14.0f}, 0.0f);
    game.step(nb.confirm());
    REQUIRE(game.state().fieldKs.airstrike.napalm.size() == 1u);

    // Run until the carpet itself expires.
    runTicks(game, 0, seconds(w->killstreaks.napalm.warningTime + w->killstreaks.napalm.duration) + 2, nb.yaw, nb.pitch);
    REQUIRE(game.state().fieldKs.airstrike.napalm.empty());
    REQUIRE(enemy(game, jug).alive);
    CHECK(enemy(game, jug).burning > 0.8f);
    const float hpAtExpiry = enemy(game, jug).health;

    // Run 1.6 s more: 1.5 s afterburn deals real burn damage and then stops.
    runTicks(game, 0, seconds(1.6f), nb.yaw, nb.pitch);
    CHECK(enemy(game, jug).health < hpAtExpiry - 20.0f);
    CHECK(enemy(game, jug).burning == doctest::Approx(0.0f));
}
