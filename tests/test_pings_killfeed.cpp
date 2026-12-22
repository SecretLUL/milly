// Automated tests for Items #7 (Kill feed downed causes) and #11 (More informative pings):
// 1. Downed/death cause tracking & kill-feed emission across solo and co-op damage sources
//    (enemy gunfire, bomber blast, technician sentry, enemy fire, barrel, self-grenade,
//     hardcore friendly fire, bleedout).
// 2. Detailed enemy/boss/entity ping identification (Juggernaut, Phantom, Pyro, Technician,
//    Commander VEX, Sniper, Shieldbearer, Bomber, Grenadier, Heavy, Infiltrator, Rusher,
//    Mercenary, Technician Sentry Gun, specific crates, and loot drops incl. rental weapon).
// 3. Protocol v17 packet round-trip for downed kill-feed entries & enriched pings + MTU budget.
#include "core/event.h"
#include "core/game.h"
#include "core/game_state.h"
#include "core/map.h"
#include "core/net.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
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

void lookAt(milly::Vec3 eye, milly::Vec3 target, float* yaw, float* pitch) {
    const milly::Vec3 d = target - eye;
    const float horiz = std::hypot(d.x, d.z);
    *yaw = std::atan2(d.x, d.z);
    *pitch = std::atan2(d.y, std::max(horiz, 1.0e-4f));
}

} // namespace

TEST_CASE("Kill feed downed causes: solo self-grenade, barrel, enemy fire, sentry, and bomber") {
    using namespace milly;
    auto values = std::make_shared<Values>(*testValues());
    values->handGrenade.fragCount = 5;
    Loadout lo;

    SUBCASE("Self-grenade kills player in solo -> SelfGrenade cause") {
        Game game(buildIndustrialMap(), values, 101, lo);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.setArmor(0.0f);
        game.mutableState().player.health = 15.0f;

        Input in;
        in.buttons = BTN_GRENADE;
        bool sawDeathEv = false;
        int deathEvVal = -1;
        for (int t = 0; t < 240; ++t) {
            game.step(in);
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::PlayerDeath) {
                    sawDeathEv = true;
                    deathEvVal = ev.value;
                }
            }
            if (game.state().player.dead) break;
        }
        REQUIRE(game.state().player.dead);
        CHECK(sawDeathEv);
        CHECK(deathEvVal == static_cast<int>(DownedCause::SelfGrenade));
        REQUIRE_FALSE(game.state().hud.killFeed.empty());
        const KillFeedEntry& k = game.state().hud.killFeed.back();
        CHECK(k.source == KillSource::PlayerDowned);
        CHECK(k.weapon == static_cast<int>(DownedCause::SelfGrenade));
        CHECK(k.headshot); // fatal death in solo
    }

    SUBCASE("Red barrel explosion kills player -> Barrel cause") {
        Game game(buildIndustrialMap(), values, 102, lo);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.setArmor(0.0f);
        game.mutableState().player.health = 20.0f;
        REQUIRE_FALSE(game.state().barrels.empty());
        game.mutableState().barrels[0].pos = {0.0f, 0.0f, 1.2f};
        game.mutableState().barrels[0].standing = true;
        game.mutableState().barrels[0].fuse = 0.02f;

        for (int t = 0; t < 15 && !game.state().player.dead; ++t) game.step(Input{});
        REQUIRE(game.state().player.dead);
        REQUIRE_FALSE(game.state().hud.killFeed.empty());
        const KillFeedEntry& k = game.state().hud.killFeed.back();
        CHECK(k.source == KillSource::PlayerDowned);
        CHECK(k.weapon == static_cast<int>(DownedCause::Barrel));
        CHECK(k.headshot);
    }

    SUBCASE("Enemy fire zone kills player -> EnemyFire + Pyro") {
        Game game(buildIndustrialMap(), values, 103, lo);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.setArmor(0.0f);
        game.mutableState().player.health = 5.0f;

        FireField ff;
        ff.pos = {0.0f, 0.0f, 0.0f};
        ff.radius = 4.0f;
        ff.duration = 5.0f;
        ff.damagePerSec = 120.0f;
        ff.owner = -1;
        ff.ownerEnemy = EnemyType::Pyro;
        game.mutableState().fireZones.push_back(ff);

        for (int t = 0; t < 30 && !game.state().player.dead; ++t) game.step(Input{});
        REQUIRE(game.state().player.dead);
        REQUIRE_FALSE(game.state().hud.killFeed.empty());
        const KillFeedEntry& k = game.state().hud.killFeed.back();
        CHECK(k.source == KillSource::PlayerDowned);
        CHECK(k.weapon == static_cast<int>(DownedCause::EnemyFire));
        CHECK(k.enemy == EnemyType::Pyro);
        CHECK(k.headshot);
    }

    SUBCASE("Technician Sentry Gun kills player -> EnemySentry + Technician") {
        Game game(buildIndustrialMap(), values, 104, lo);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.setArmor(0.0f);
        game.mutableState().player.health = 5.0f;
        const int sIdx = game.spawnSentryForTest(-1, {0.0f, 0.0f, 6.0f}, PI);
        REQUIRE(sIdx >= 0);

        for (int t = 0; t < 240 && !game.state().player.dead; ++t) game.step(Input{});
        REQUIRE(game.state().player.dead);
        REQUIRE_FALSE(game.state().hud.killFeed.empty());
        const KillFeedEntry& k = game.state().hud.killFeed.back();
        CHECK(k.source == KillSource::PlayerDowned);
        CHECK(k.weapon == static_cast<int>(DownedCause::EnemySentry));
        CHECK(k.enemy == EnemyType::Technician);
        CHECK(k.headshot);
    }

    SUBCASE("Bomber suicide detonation kills player -> EnemyBomber + Bomber") {
        Game game(buildIndustrialMap(), values, 105, lo);
        game.stopWaves();
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.setArmor(0.0f);
        game.mutableState().player.health = 15.0f;
        const int bIdx = game.spawnEnemy(EnemyType::Bomber, {0.0f, 0.0f, 1.5f}, PI);
        REQUIRE(bIdx >= 0);

        for (int t = 0; t < 240 && !game.state().player.dead; ++t) game.step(Input{});
        REQUIRE(game.state().player.dead);
        REQUIRE_FALSE(game.state().hud.killFeed.empty());
        const KillFeedEntry& k = game.state().hud.killFeed.back();
        CHECK(k.source == KillSource::PlayerDowned);
        CHECK(k.weapon == static_cast<int>(DownedCause::EnemyBomber));
        CHECK(k.enemy == EnemyType::Bomber);
        CHECK(k.headshot);
    }
}

TEST_CASE("Kill feed downed causes: co-op downed, friendly fire, and bleedout broadcast to squad") {
    using namespace milly;
    auto values = std::make_shared<Values>(*testValues());
    values->handGrenade.fragCount = 6;
    Loadout lo;

    SUBCASE("Co-op self-grenade downs player 0 -> both squad members get DOWNED kill-feed entry, then BLED OUT") {
        Game game(buildIndustrialMap(), values, 201, lo);
        game.enableCoop(true);
        REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(game.addCoopPlayer(1, "Mate", lo));
        game.stopWaves();

        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        game.teleportCoopPlayer(0, {0.0f, 0.0f, 0.0f}, 0.0f);
        game.teleportCoopPlayer(1, {8.0f, 0.0f, 8.0f}, 0.0f);

        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        bool sawDownedEvent = false;
        int downedEvVal = -1;
        for (int gr = 0; gr < 6 && !game.stateForPlayer(0).player.downed; ++gr) {
            inputs[0].buttons = BTN_GRENADE;
            for (int t = 0; t < 210 && !game.stateForPlayer(0).player.downed; ++t) {
                game.stepCoop(inputs, active);
                for (const Event& ev : game.events()) {
                    if (ev.kind == EventKind::PlayerDowned) {
                        sawDownedEvent = true;
                        downedEvVal = ev.value;
                    }
                }
            }
            inputs[0].buttons = 0;
            game.stepCoop(inputs, active);
        }

        REQUIRE(game.stateForPlayer(0).player.downed);
        CHECK(sawDownedEvent);
        CHECK(downedEvVal == static_cast<int>(DownedCause::SelfGrenade));

        const auto kf0 = game.stateForPlayer(0).hud.killFeed;
        const auto kf1 = game.stateForPlayer(1).hud.killFeed;
        REQUIRE_FALSE(kf0.empty());
        REQUIRE_FALSE(kf1.empty());
        CHECK(kf0.back().source == KillSource::PlayerDowned);
        CHECK(kf0.back().weapon == static_cast<int>(DownedCause::SelfGrenade));
        CHECK(kf0.back().victimName == "Ammar");
        CHECK_FALSE(kf0.back().headshot); // downed, not lethal death
        CHECK(kf1.back().source == KillSource::PlayerDowned);
        CHECK(kf1.back().weapon == static_cast<int>(DownedCause::SelfGrenade));
        CHECK(kf1.back().victimName == "Ammar");

        // Advance until bleedout finishes (~30 s = 1800 ticks).
        inputs[0].buttons = 0;
        for (int t = 0; t < 1900 && !game.stateForPlayer(0).player.bledOut; ++t) {
            game.stepCoop(inputs, active);
        }
        REQUIRE(game.stateForPlayer(0).player.bledOut);
        const auto kfBleed0 = game.stateForPlayer(0).hud.killFeed;
        const auto kfBleed1 = game.stateForPlayer(1).hud.killFeed;
        REQUIRE_FALSE(kfBleed0.empty());
        REQUIRE_FALSE(kfBleed1.empty());
        CHECK(kfBleed0.back().source == KillSource::PlayerDowned);
        CHECK(kfBleed0.back().weapon == static_cast<int>(DownedCause::BledOut));
        CHECK(kfBleed0.back().victimName == "Ammar");
        CHECK(kfBleed0.back().headshot);
        CHECK(kfBleed1.back().weapon == static_cast<int>(DownedCause::BledOut));
        CHECK(kfBleed1.back().victimName == "Ammar");
    }

    SUBCASE("Hardcore co-op friendly fire downs teammate -> FriendlyFire with attacker & victim names") {
        Game game(buildIndustrialMap(), values, 202, lo);
        game.enableCoop(true);
        game.setHardcore(true);
        REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(game.addCoopPlayer(1, "Mate", lo));
        game.stopWaves();

        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        game.teleportCoopPlayer(0, {0.0f, 0.0f, 4.0f}, PI);
        game.teleportCoopPlayer(1, {0.0f, 0.0f, 0.0f}, 0.0f);

        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        game.stepCoop(inputs, active);
        const Vec3 eye1 = game.stateForPlayer(1).player.pos + Vec3{0.0f, game.stateForPlayer(1).player.eyeHeight, 0.0f};
        const Vec3 target0 = game.stateForPlayer(0).player.pos + Vec3{0.0f, 1.25f, 0.0f};
        lookAt(eye1, target0, &inputs[1].yaw, &inputs[1].pitch);

        for (int t = 0; t < 240 && !game.stateForPlayer(0).player.downed; ++t) {
            inputs[1].buttons = BTN_AIM | ((t % 6 == 0) ? BTN_FIRE : 0u);
            game.stepCoop(inputs, active);
        }
        REQUIRE(game.stateForPlayer(0).player.downed);
        const auto kf1 = game.stateForPlayer(1).hud.killFeed;
        REQUIRE_FALSE(kf1.empty());
        CHECK(kf1.back().source == KillSource::PlayerDowned);
        CHECK(kf1.back().weapon == static_cast<int>(DownedCause::FriendlyFire));
        CHECK(kf1.back().playerName == "Mate");
        CHECK(kf1.back().victimName == "Ammar");
        CHECK_FALSE(kf1.back().headshot);
    }
}

TEST_CASE("Informative pings: identifies every enemy/boss type, Commander VEX, Sentry Gun, crates, and loot") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 301, lo);
    game.stopWaves();
    game.setInvulnerable(true);

    const Vec3 playerPos{0.0f, 0.0f, 0.0f};
    game.teleportPlayer(playerPos, 0.0f);
    game.step(Input{});
    const Vec3 eye = game.state().player.pos + Vec3{0.0f, game.state().player.eyeHeight, 0.0f};

    auto waitPingCooldown = [&]() {
        Input idle;
        for (int t = 0; t < 35; ++t) game.step(idle);
    };

    // 1. Test all regular enemies, specialists, and Phase-1 bosses.
    const std::array<EnemyType, 12> enemyTypes = {
        EnemyType::Soldier,     EnemyType::Rusher,    EnemyType::Armored,    EnemyType::Juggernaut,
        EnemyType::Infiltrator, EnemyType::Grenadier, EnemyType::Sniper,     EnemyType::Bomber,
        EnemyType::Shieldbearer, EnemyType::Pyro,     EnemyType::Phantom,    EnemyType::Technician,
    };

    for (EnemyType type : enemyTypes) {
        game.removeAllEnemies();
        waitPingCooldown();

        const Vec3 enemyPos{0.0f, 0.0f, 10.0f};
        const int idx = game.spawnEnemy(type, enemyPos, PI);
        REQUIRE(idx >= 0);

        Input pingIn;
        const float aimY = (type == EnemyType::Juggernaut) ? 1.35f : 1.25f;
        lookAt(eye, enemyPos + Vec3{0.0f, aimY, 0.0f}, &pingIn.yaw, &pingIn.pitch);
        pingIn.buttons = BTN_PING;
        game.step(pingIn);

        REQUIRE(game.state().pings.size() == 1);
        const WorldPing& p = game.state().pings[0];
        CHECK(p.kind == PingKind::Enemy);
        CHECK(p.targetIndex == idx);
        CHECK(p.detail == static_cast<std::uint8_t>(type));

        bool matchedEvent = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Ping && ev.value == static_cast<int>(PingKind::Enemy) &&
                ev.weapon == static_cast<std::uint8_t>(type)) {
                matchedEvent = true;
            }
        }
        CHECK(matchedEvent);
    }

    // 2. Commander VEX (giant ~6.5 m mech): aiming at upper torso (~3.8 m high) must still ping CommanderVex!
    game.removeAllEnemies();
    waitPingCooldown();
    const Vec3 vexPos{0.0f, 0.0f, 14.0f};
    const int vexIdx = game.spawnEnemy(EnemyType::CommanderVex, vexPos, PI);
    REQUIRE(vexIdx >= 0);
    {
        Input pingIn;
        lookAt(eye, vexPos + Vec3{0.0f, 3.8f, 0.0f}, &pingIn.yaw, &pingIn.pitch);
        pingIn.buttons = BTN_PING;
        game.step(pingIn);

        REQUIRE(game.state().pings.size() == 1);
        CHECK(game.state().pings[0].kind == PingKind::Enemy);
        CHECK(game.state().pings[0].targetIndex == vexIdx);
        CHECK(game.state().pings[0].detail == static_cast<std::uint8_t>(EnemyType::CommanderVex));
    }

    // 3. Technician Sentry Gun: ping identifies PingKind::Sentry and clears when sentry is destroyed.
    game.removeAllEnemies();
    waitPingCooldown();
    const int sentryIdx = game.spawnSentryForTest(-1, {0.0f, 0.0f, 7.0f}, PI);
    REQUIRE(sentryIdx >= 0);
    const std::uint16_t sentryId = game.state().sentries[static_cast<std::size_t>(sentryIdx)].id;
    {
        Input pingIn;
        lookAt(eye, {0.0f, 0.55f, 7.0f}, &pingIn.yaw, &pingIn.pitch);
        pingIn.buttons = BTN_PING;
        game.step(pingIn);

        REQUIRE(game.state().pings.size() == 1);
        CHECK(game.state().pings[0].kind == PingKind::Sentry);
        CHECK(game.state().pings[0].targetIndex == static_cast<int>(sentryId));
        CHECK(game.state().pings[0].detail == static_cast<std::uint8_t>(EnemyType::Technician));
    }
    game.mutableState().sentries.clear();
    game.step(Input{});
    CHECK(game.state().pings.empty());

    // 4. Specific crates (AmmoCrate, PlateCrate, SupplyCrate).
    const std::array<WorldObjectKind, 3> crateKinds = {
        WorldObjectKind::AmmoCrate, WorldObjectKind::PlateCrate, WorldObjectKind::SupplyCrate,
    };
    for (WorldObjectKind ck : crateKinds) {
        game.mutableState().worldObjects.clear();
        waitPingCooldown();
        WorldObject obj;
        obj.kind = ck;
        obj.pos = {-3.5f, 0.0f, 6.0f};
        game.mutableState().worldObjects.push_back(obj);

        Input pingIn;
        lookAt(eye, {-3.5f, 0.36f, 6.0f}, &pingIn.yaw, &pingIn.pitch);
        pingIn.buttons = BTN_PING;
        game.step(pingIn);

        REQUIRE(game.state().pings.size() == 1);
        CHECK(game.state().pings[0].kind == PingKind::Crate);
        CHECK(game.state().pings[0].detail == static_cast<std::uint8_t>(ck));
        CHECK(game.state().pings[0].targetIndex == static_cast<int>(ck));
    }

    // 5. Rental weapon loot drop encodes both LOOT_RENTAL_WEAPON and exact WeaponClass in targetIndex.
    game.mutableState().worldObjects.clear();
    game.mutableState().loot.clear();
    waitPingCooldown();
    LootDrop rental;
    rental.kind = LOOT_RENTAL_WEAPON;
    rental.rarity = LootRarity::Legendary;
    rental.weapon = static_cast<int>(WeaponClass::Rpg);
    rental.pos = {3.5f, 0.0f, 6.0f};
    game.mutableState().loot.push_back(rental);
    {
        Input pingIn;
        lookAt(eye, {3.5f, 0.28f, 6.0f}, &pingIn.yaw, &pingIn.pitch);
        pingIn.buttons = BTN_PING;
        game.step(pingIn);

        REQUIRE(game.state().pings.size() == 1);
        CHECK(game.state().pings[0].kind == PingKind::LootDrop);
        CHECK(game.state().pings[0].detail == static_cast<std::uint8_t>(LOOT_RENTAL_WEAPON));
        CHECK((game.state().pings[0].targetIndex & 0x0F) == LOOT_RENTAL_WEAPON);
        CHECK(((game.state().pings[0].targetIndex >> 4) - 1) == static_cast<int>(WeaponClass::Rpg));
    }
}

TEST_CASE("Protocol v17 round-trip and MTU budget for downed kill-feed entries and enriched pings") {
    using namespace milly;

    // 1. PacketEvents round-trip with PlayerDowned kill-feed entries & Ping event detail.
    PacketEvents ev;
    ev.serverTick = 900;

    KillFeedEntry kfEnemy;
    kfEnemy.source = KillSource::PlayerDowned;
    kfEnemy.weapon = static_cast<int>(DownedCause::EnemyFlamethrower);
    kfEnemy.enemy = EnemyType::Pyro;
    kfEnemy.headshot = false;
    kfEnemy.victimName = "Ammar";
    ev.killFeed.push_back(kfEnemy);

    KillFeedEntry kfFf;
    kfFf.source = KillSource::PlayerDowned;
    kfFf.weapon = static_cast<int>(DownedCause::FriendlyFire);
    kfFf.playerName = "Mate";
    kfFf.victimName = "Ammar";
    kfFf.headshot = false;
    ev.killFeed.push_back(kfFf);

    KillFeedEntry kfVex;
    kfVex.source = KillSource::PlayerDowned;
    kfVex.weapon = static_cast<int>(DownedCause::VexLaser);
    kfVex.enemy = EnemyType::CommanderVex;
    kfVex.headshot = true;
    kfVex.victimName = "Mate";
    ev.killFeed.push_back(kfVex);

    Event pingEv;
    pingEv.kind = EventKind::Ping;
    pingEv.pos = {10.0f, 2.0f, -5.0f};
    pingEv.value = static_cast<int>(PingKind::Enemy);
    pingEv.weapon = static_cast<std::uint8_t>(EnemyType::CommanderVex);
    pingEv.player = 0;
    ev.events.push_back(pingEv);

    const auto evBytes = packEvent(ev);
    PacketEvents evRead;
    REQUIRE(unpackEvent(evBytes.data(), evBytes.size(), evRead));
    REQUIRE(evRead.killFeed.size() == 3);
    CHECK(evRead.killFeed[0].source == KillSource::PlayerDowned);
    CHECK(evRead.killFeed[0].weapon == static_cast<int>(DownedCause::EnemyFlamethrower));
    CHECK(evRead.killFeed[0].enemy == EnemyType::Pyro);
    CHECK(evRead.killFeed[0].victimName == "Ammar");
    CHECK_FALSE(evRead.killFeed[0].headshot);
    CHECK(evRead.killFeed[1].weapon == static_cast<int>(DownedCause::FriendlyFire));
    CHECK(evRead.killFeed[1].playerName == "Mate");
    CHECK(evRead.killFeed[1].victimName == "Ammar");
    CHECK(evRead.killFeed[2].weapon == static_cast<int>(DownedCause::VexLaser));
    CHECK(evRead.killFeed[2].enemy == EnemyType::CommanderVex);
    CHECK(evRead.killFeed[2].headshot);
    REQUIRE(evRead.events.size() == 1);
    CHECK(evRead.events[0].kind == EventKind::Ping);
    CHECK(evRead.events[0].value == static_cast<int>(PingKind::Enemy));
    CHECK(evRead.events[0].weapon == static_cast<std::uint8_t>(EnemyType::CommanderVex));

    // 2. PacketSnapshot round-trip for enriched pings + 1,350 B MTU budget check.
    PacketSnapshot snap;
    snap.serverTick = 1234;
    snap.weaponCount = 2;
    for (int t = 0; t < 3; ++t) {
        TeammateState tm;
        tm.slot = t + 1;
        tm.name = "Mate" + std::to_string(t + 1);
        tm.active = true;
        snap.teammates.push_back(tm);
    }
    for (std::uint16_t i = 0; i < 24; ++i) {
        PacketSnapshot::EnemyEntry ee;
        ee.index = i;
        ee.state.type = static_cast<EnemyType>(i % ENEMY_TYPE_COUNT);
        ee.state.health = 100.0f;
        ee.state.maxHealth = 100.0f;
        snap.enemies.push_back(ee);
    }
    snap.pings.push_back({PingKind::Enemy, 0, {5.0f, 2.0f, 10.0f}, 9, 0.5f, 8.0f});
    snap.pings.push_back({PingKind::Sentry, 1, {-4.0f, 1.3f, 8.0f}, 42, 1.0f, 8.0f});
    snap.pings.push_back({PingKind::Crate, 2, {2.0f, 0.6f, -3.0f}, static_cast<int>(WorldObjectKind::AmmoCrate), 1.5f, 10.0f});
    snap.pings.push_back({PingKind::LootDrop, 3, {-1.0f, 0.4f, 4.0f},
                          LOOT_RENTAL_WEAPON | ((static_cast<int>(WeaponClass::Rpg) + 1) << 4), 0.2f, 10.0f});

    const auto snapBytes = packSnapshot(snap);
    CHECK(snapBytes.size() < 1350u);

    PacketSnapshot snapRead;
    REQUIRE(unpackSnapshot(snapBytes.data(), snapBytes.size(), snapRead));
    REQUIRE(snapRead.pings.size() == 4);
    CHECK(snapRead.pings[0].kind == PingKind::Enemy);
    CHECK(snapRead.pings[0].targetIndex == 9);
    CHECK(snapRead.pings[1].kind == PingKind::Sentry);
    CHECK(snapRead.pings[1].targetIndex == 42);
    CHECK(snapRead.pings[2].kind == PingKind::Crate);
    CHECK(snapRead.pings[2].targetIndex == static_cast<int>(WorldObjectKind::AmmoCrate));
    CHECK(snapRead.pings[3].kind == PingKind::LootDrop);
    CHECK((snapRead.pings[3].targetIndex & 0x0F) == LOOT_RENTAL_WEAPON);
    CHECK(((snapRead.pings[3].targetIndex >> 4) - 1) == static_cast<int>(WeaponClass::Rpg));
}

TEST_CASE("Operation Fortress Co-op Pings: closed Sector Gate and Build Pad pings + snapshot roundtrip") {
    using namespace milly;
    const auto values = testValues();
    Loadout lo;
    Game game(buildFortressMap(), values, 404, lo);
    game.stopWaves();
    game.setInvulnerable(true);

    REQUIRE(game.map().sectors.size() == FORTRESS_SECTOR_COUNT);
    REQUIRE(game.map().pads.size() == FORTRESS_PAD_COUNT);

    // 1. Pinging a closed Sector Gate yields PingKind::FortressGate with sectorId and expires once unlocked.
    const SectorDef& northSec = game.map().sectors[0];
    const Vec3 gateStand = northSec.gatePromptPos;
    float yaw = 0.0f, pitch = 0.0f;
    lookAt(gateStand + Vec3{0.0f, 1.65f, 0.0f}, northSec.gateBlock.center, &yaw, &pitch);
    game.teleportPlayer(gateStand, yaw);
    game.step(Input{0, yaw, pitch});
    game.step(Input{BTN_PING, yaw, pitch});

    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::FortressGate);
    CHECK(game.state().pings[0].targetIndex == northSec.id);
    CHECK(game.state().pings[0].detail == static_cast<std::uint8_t>(northSec.id));

    // Unlocking all sectors expires the closed-gate ping cleanly on next tick.
    game.sandboxFortressGrant(FortressSandboxAction::UnlockAllSectors);
    game.step(Input{0, yaw, pitch});
    CHECK(game.state().pings.empty());

    // 2. Pinging an unlocked empty starter Build Pad yields PingKind::FortressPad.
    const PadDef& starterPad = game.map().pads[0];
    const Vec3 padStand = starterPad.pos + Vec3{0.0f, 0.0f, 5.5f};
    lookAt(padStand + Vec3{0.0f, 1.65f, 0.0f}, starterPad.pos + Vec3{0.0f, 0.35f, 0.0f}, &yaw, &pitch);
    game.teleportPlayer(padStand, yaw);
    for (int t = 0; t < 40; ++t) game.step(Input{0, yaw, pitch}); // clear ping cooldown
    game.step(Input{BTN_PING, yaw, pitch});

    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::FortressPad);
    CHECK(game.state().pings[0].targetIndex == static_cast<int>(starterPad.padId));

    // 3. Built/damaged pad updates ping detail cleanly and roundtrips in PacketSnapshot.
    FortressPadState& padSt = game.mutableState().fortress.pads[starterPad.padId];
    padSt.padId = starterPad.padId;
    padSt.kind = StructureKind::TwinAutocannon;
    padSt.tier = 2;
    padSt.hp = 120.0f;
    padSt.hpMax = 300.0f;
    game.step(Input{0, yaw, pitch});
    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].detail == static_cast<std::uint8_t>(StructureKind::TwinAutocannon));

    PacketSnapshot snap;
    snap.serverTick = 555;
    snap.weaponCount = 2;
    snap.pings.push_back({PingKind::FortressGate, 0, northSec.gateBlock.center, 0, 0.5f, 10.0f, 0});
    snap.pings.push_back({PingKind::FortressPad, 1, starterPad.pos, static_cast<int>(starterPad.padId), 0.2f, 10.0f,
                          static_cast<std::uint8_t>(StructureKind::TwinAutocannon)});
    const auto bytes = packSnapshot(snap);
    PacketSnapshot readBack;
    REQUIRE(unpackSnapshot(bytes.data(), bytes.size(), readBack));
    REQUIRE(readBack.pings.size() == 2);
    CHECK(readBack.pings[0].kind == PingKind::FortressGate);
    CHECK(readBack.pings[0].targetIndex == 0);
    CHECK(readBack.pings[1].kind == PingKind::FortressPad);
    CHECK(readBack.pings[1].targetIndex == static_cast<int>(starterPad.padId));
}
