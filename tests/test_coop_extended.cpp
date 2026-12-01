// Automated tests for Track C (Mega-Update v9):
// 1. Context-sensitive ping system (enemy tracking & death, barrel, crate, loot, world geometry,
//    cooldown & replacement per player, co-op snapshot v9 roundtrip).
// 2. Downed pistol / Last Stand in co-op (existing pistol vs. saving special weapon & backup Glock,
//    shooting/reloading/kill while downed, blocked movement/grenades/weapon switch, clean restore on revive).
#include "core/map.h"
#include "core/net.h"
#include "core/game.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <memory>
#include <string>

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

void downPlayer0(milly::Game& game, const std::array<bool, milly::MAX_COOP_PLAYERS>& active) {
    std::array<milly::Input, milly::MAX_COOP_PLAYERS> inputs{};
    for (int gr = 0; gr < 5; ++gr) {
        inputs[0].buttons = milly::BTN_GRENADE;
        for (int t = 0; t < 210; ++t) {
            game.stepCoop(inputs, active);
            if (game.stateForPlayer(0).player.downed) return;
        }
        inputs[0].buttons = 0;
        game.stepCoop(inputs, active);
        if (game.stateForPlayer(0).player.downed) return;
    }
}

void revivePlayer0(milly::Game& game, const std::array<bool, milly::MAX_COOP_PLAYERS>& active) {
    std::array<milly::Input, milly::MAX_COOP_PLAYERS> inputs{};
    for (int t = 0; t < 90; ++t) {
        const milly::Vec3 p0 = game.stateForPlayer(0).player.pos;
        const milly::Vec3 p1 = game.stateForPlayer(1).player.pos;
        if (milly::length(p0 - p1) < 1.8f) break;
        inputs[1].yaw = std::atan2(p0.x - p1.x, p0.z - p1.z);
        inputs[1].buttons = milly::BTN_FORWARD;
        game.stepCoop(inputs, active);
    }
    inputs[1].buttons = milly::BTN_PLATE;
    for (int t = 0; t < 220; ++t) {
        game.stepCoop(inputs, active);
        if (!game.stateForPlayer(0).player.downed) break;
    }
}

} // namespace

TEST_CASE("Ping system: enemy tracking, death, barrel, crate, loot, world geometry, and per-player replacement") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 42, lo);
    game.stopWaves();
    game.setInvulnerable(true);

    // Place player on an open area.
    const Vec3 playerPos{0.0f, 0.0f, 0.0f};
    game.teleportPlayer(playerPos, 0.0f);
    game.step(Input{});
    const Vec3 eye = game.state().player.pos + Vec3{0.0f, game.state().player.eyeHeight, 0.0f};

    // 1. Ping enemy -> detects PingKind::Enemy, tracks movement, disappears on death.
    const Vec3 enemyStart{0.0f, 0.0f, 9.0f};
    const int eIdx = game.spawnEnemy(EnemyType::Soldier, enemyStart, PI);
    REQUIRE(eIdx >= 0);

    Input e;
    lookAt(eye, enemyStart + Vec3{0.0f, 1.3f, 0.0f}, &e.yaw, &e.pitch);
    e.buttons = BTN_PING;
    game.step(e);

    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::Enemy);
    CHECK(game.state().pings[0].targetIndex == eIdx);
    CHECK(game.state().pings[0].duration == doctest::Approx(8.0f));
    bool hasPingEvent = false;
    for (const Event& ev : game.events()) {
        if (ev.kind == EventKind::Ping && ev.value == static_cast<int>(PingKind::Enemy)) hasPingEvent = true;
    }
    CHECK(hasPingEvent);

    // If the enemy moves, the ping moves with it.
    const Vec3 posBefore = game.state().pings[0].pos;
    game.mutableState().soldiers[static_cast<std::size_t>(eIdx)].figure.pos = {3.5f, 0.0f, 11.0f};
    e.buttons = 0;
    game.step(e);
    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].pos.x == doctest::Approx(3.5f).epsilon(0.25));
    CHECK(length(game.state().pings[0].pos - posBefore) > 2.5f);

    // When the tracked enemy dies, the ping is cleaned up immediately.
    game.mutableState().soldiers[static_cast<std::size_t>(eIdx)].alive = false;
    game.step(e);
    CHECK(game.state().pings.empty());

    // Wait out cooldown (0.5 s).
    for (int t = 0; t < 35; ++t) game.step(e);

    // 2. Ping red barrel -> PingKind::Barrel.
    REQUIRE_FALSE(game.state().barrels.empty());
    game.mutableState().barrels[0].pos = {0.0f, 0.0f, 6.0f};
    game.mutableState().barrels[0].standing = true;
    lookAt(eye, {0.0f, 0.45f, 6.0f}, &e.yaw, &e.pitch);
    e.buttons = BTN_PING;
    game.step(e);
    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::Barrel);

    // Cooldown applies: immediate second ping press does not replace yet.
    e.buttons = 0;
    game.step(e);
    lookAt(eye, {0.0f, 0.0f, -6.0f}, &e.yaw, &e.pitch);
    e.buttons = BTN_PING;
    game.step(e);
    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::Barrel);

    // After cooldown expires: pinging crate replaces the old ping of the same player -> still exactly 1 ping.
    e.buttons = 0;
    for (int t = 0; t < 35; ++t) game.step(e);
    WorldObject box;
    box.kind = WorldObjectKind::AmmoCrate;
    box.pos = {-4.0f, 0.0f, 5.0f};
    game.mutableState().worldObjects.push_back(box);
    lookAt(eye, {-4.0f, 0.35f, 5.0f}, &e.yaw, &e.pitch);
    e.buttons = BTN_PING;
    game.step(e);
    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::Crate);

    // 4. Ping loot -> PingKind::LootDrop.
    e.buttons = 0;
    for (int t = 0; t < 35; ++t) game.step(e);
    LootDrop drop;
    drop.kind = LOOT_PLATE;
    drop.pos = {4.0f, 0.0f, 5.0f};
    drop.rarity = LootRarity::Epic;
    game.mutableState().loot.push_back(drop);
    lookAt(eye, {4.0f, 0.28f, 5.0f}, &e.yaw, &e.pitch);
    e.buttons = BTN_PING;
    game.step(e);
    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::LootDrop);

    // 5. Ping world geometry (ground) -> PingKind::Location.
    e.buttons = 0;
    for (int t = 0; t < 35; ++t) game.step(e);
    lookAt(eye, {0.0f, 0.0f, -6.0f}, &e.yaw, &e.pitch);
    e.buttons = BTN_PING;
    game.step(e);
    REQUIRE(game.state().pings.size() == 1);
    CHECK(game.state().pings[0].kind == PingKind::Location);
    CHECK(game.state().pings[0].duration == doctest::Approx(10.0f));
    CHECK(game.state().pings[0].pos.y == doctest::Approx(0.06f).epsilon(0.25));
}

TEST_CASE("Ping system: co-op snapshot v9 roundtrip preserves multiple player pings exactly") {
    using namespace milly;
    PacketSnapshot snap;
    snap.serverTick = 512;
    snap.pings.push_back({PingKind::Enemy, 0, {12.5f, 1.7f, -4.0f}, 7, 1.2f, 8.0f});
    snap.pings.push_back({PingKind::Barrel, 1, {-3.0f, 1.0f, 8.2f}, 2, 0.5f, 10.0f});
    snap.pings.push_back({PingKind::Crate, 2, {1.0f, 0.6f, 2.0f}, -1, 2.0f, 10.0f});
    snap.pings.push_back({PingKind::LootDrop, 3, {0.0f, 0.4f, -9.5f}, -1, 0.1f, 10.0f});

    const auto bytes = packSnapshot(snap);
    PacketSnapshot readSnap;
    REQUIRE(unpackSnapshot(bytes.data(), bytes.size(), readSnap));
    REQUIRE(readSnap.pings.size() == 4);
    CHECK(readSnap.pings[0].kind == PingKind::Enemy);
    CHECK(readSnap.pings[0].player == 0);
    CHECK(readSnap.pings[0].targetIndex == 7);
    CHECK(readSnap.pings[0].pos.x == doctest::Approx(12.5f).epsilon(0.1));
    CHECK(readSnap.pings[1].kind == PingKind::Barrel);
    CHECK(readSnap.pings[1].player == 1);
    CHECK(readSnap.pings[2].kind == PingKind::Crate);
    CHECK(readSnap.pings[2].player == 2);
    CHECK(readSnap.pings[3].kind == PingKind::LootDrop);
    CHECK(readSnap.pings[3].player == 3);
}

TEST_CASE("Downed pistol in co-op: draw existing pistol, kill enemy, restrictions & restore") {
    using namespace milly;
    auto values = std::make_shared<Values>(*testValues());
    values->handGrenade.fragCount = 5;
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    lo.secondary = WeaponClass::Deagle;

    Game game(buildIndustrialMap(), values, 77, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Friend", lo));
    game.stopWaves();

    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    // Let player 1 step aside briefly so he stays out of self-grenade range.
    inputs[1].buttons = BTN_RIGHT;
    for (int t = 0; t < 15; ++t) game.stepCoop(inputs, active);
    inputs[1].buttons = 0;

    REQUIRE(game.stateForPlayer(0).activeWeapon == 0);
    REQUIRE(game.stateForPlayer(0).weapon.weaponClass == static_cast<int>(WeaponClass::AssaultRifle));

    // Player 0 goes downed -> immediately draws existing Deagle in slot 1!
    downPlayer0(game, active);
    const GameState sDown = game.stateForPlayer(0);
    REQUIRE(sDown.player.downed);
    CHECK(sDown.activeWeapon == 1);
    CHECK(sDown.weapon.weaponClass == static_cast<int>(WeaponClass::Deagle));
    // Teammate also sees the pistol as active weapon while downed.
    const GameState s1 = game.stateForPlayer(1);
    REQUIRE(s1.teammates.size() == 1);
    CHECK(s1.teammates[0].downed);
    CHECK(s1.teammates[0].activeWeaponKind == static_cast<int>(WeaponClass::Deagle));

    // Crawling (~1.35 m/s) is allowed while downed; sprint, jump, grenades, and weapon switch stay blocked!
    const Vec3 posDown = sDown.player.pos;
    const int grenadesBefore = sDown.player.fragGrenades;
    inputs[0].buttons = BTN_FORWARD | BTN_SPRINT | BTN_JUMP | BTN_WEAPON_1 | BTN_GRENADE;
    for (int t = 0; t < 20; ++t) game.stepCoop(inputs, active);
    const GameState sBlock = game.stateForPlayer(0);
    const float crawlDist = length(sBlock.player.pos - posDown);
    CHECK(crawlDist > 0.15f);
    CHECK(crawlDist < 0.75f);
    CHECK(sBlock.player.sprintRatio == doctest::Approx(0.0f));
    CHECK(sBlock.activeWeapon == 1);
    CHECK(sBlock.weapon.weaponClass == static_cast<int>(WeaponClass::Deagle));
    CHECK(sBlock.player.grenadeInHand == 0);
    CHECK(sBlock.player.fragGrenades == grenadesBefore);

    // Ping also works while downed!
    inputs[0].buttons = BTN_PING;
    game.stepCoop(inputs, active);
    CHECK_FALSE(game.stateForPlayer(0).pings.empty());

    // Aim, shoot, and kill a nearby enemy with the pistol while downed!
    const Vec3 ePos = sBlock.player.pos + Vec3{0.0f, 0.0f, 4.5f};
    const int eIdx = game.spawnEnemy(EnemyType::Soldier, ePos, PI);
    REQUIRE(eIdx >= 0);
    game.setEnemiesStandStill(true);
    const int killsBefore = game.stateForPlayer(0).hud.kills;
    const int xpBefore = game.stateForPlayer(0).hud.xpTotal;
    const int ammoBefore = game.stateForPlayer(0).weapon.ammo;

    const Vec3 eyeDown = sBlock.player.pos + Vec3{0.0f, 0.65f, 0.0f};
    lookAt(eyeDown, ePos + Vec3{0.0f, 1.25f, 0.0f}, &inputs[0].yaw, &inputs[0].pitch);
    for (int shot = 0; shot < 8; ++shot) {
        inputs[0].buttons = BTN_AIM | BTN_FIRE;
        game.stepCoop(inputs, active);
        inputs[0].buttons = BTN_AIM;
        for (int w = 0; w < 20; ++w) game.stepCoop(inputs, active);
        if (!game.state().soldiers[static_cast<std::size_t>(eIdx)].alive) break;
    }
    const GameState sAfterKill = game.stateForPlayer(0);
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(eIdx)].alive);
    CHECK(sAfterKill.weapon.ammo < ammoBefore);
    CHECK(sAfterKill.hud.kills == killsBefore + 1);
    CHECK(sAfterKill.hud.xpTotal > xpBefore);
    CHECK(sAfterKill.player.downed); // stays downed until revived!

    // Revive by player 1 -> restores original primary weapon (AssaultRifle, slot 0).
    revivePlayer0(game, active);
    const GameState sRevived = game.stateForPlayer(0);
    REQUIRE_FALSE(sRevived.player.downed);
    CHECK(sRevived.activeWeapon == 0);
    CHECK(sRevived.weapon.weaponClass == static_cast<int>(WeaponClass::AssaultRifle));
}

TEST_CASE("Downed pistol in co-op: save special weapon (RPG-7/M32 GL) in slot 1, draw backup Glock, and restore") {
    using namespace milly;
    auto values = std::make_shared<Values>(*testValues());
    values->handGrenade.fragCount = 5;
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    lo.secondary = WeaponClass::Rpg;

    Game game(buildIndustrialMap(), values, 108, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Friend", lo));
    game.stopWaves();

    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    inputs[1].buttons = BTN_RIGHT;
    for (int t = 0; t < 15; ++t) game.stepCoop(inputs, active);
    inputs[1].buttons = 0;

    // Before: slot 1 contains the RPG-7.
    REQUIRE(game.stateForPlayer(0).weaponSlots[1].weaponClass == static_cast<int>(WeaponClass::Rpg));
    const int rpgAmmoBefore = game.stateForPlayer(0).weaponSlots[1].ammo;
    const int rpgReserveBefore = game.stateForPlayer(0).weaponSlots[1].reserve;

    // Player 0 goes downed -> RPG-7 is saved, slot 1 gets a standard Glock with full mag + 2 reserve mags!
    downPlayer0(game, active);
    const GameState sDown = game.stateForPlayer(0);
    REQUIRE(sDown.player.downed);
    CHECK(sDown.activeWeapon == 1);
    CHECK(sDown.weapon.weaponClass == static_cast<int>(WeaponClass::Pistol));
    CHECK(sDown.weapon.ammo == sDown.weapon.magazine);
    CHECK(sDown.weapon.magazine > 0);
    CHECK(sDown.weapon.reserve == sDown.weapon.magazine * 2);

    // Fire a few rounds with the backup Glock and reload.
    inputs[0].buttons = BTN_FIRE;
    game.stepCoop(inputs, active);
    inputs[0].buttons = 0;
    for (int t = 0; t < 15; ++t) game.stepCoop(inputs, active);
    CHECK(game.stateForPlayer(0).weapon.ammo == sDown.weapon.magazine - 1);

    // After revive by player 1: original weapon (AssaultRifle) in hand AND saved RPG-7 in slot 1 restored!
    revivePlayer0(game, active);
    const GameState sRevived = game.stateForPlayer(0);
    REQUIRE_FALSE(sRevived.player.downed);
    CHECK(sRevived.activeWeapon == 0);
    CHECK(sRevived.weapon.weaponClass == static_cast<int>(WeaponClass::AssaultRifle));
    CHECK(sRevived.weaponSlots[1].weaponClass == static_cast<int>(WeaponClass::Rpg));
    CHECK(sRevived.weaponSlots[1].ammo == rpgAmmoBefore);
    CHECK(sRevived.weaponSlots[1].reserve == rpgReserveBefore);
}

TEST_CASE("Downed knife bug (ShiShi): going downed mid-knife-swing and reviving resets knife cleanly to 0") {
    using namespace milly;
    auto values = std::make_shared<Values>(*testValues());
    values->handGrenade.fragCount = 5;
    values->frag.damage = 1200.0f;
    values->frag.selfDamageFactor = 1.0f;
    values->frag.radius = 2.0f;
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    lo.secondary = WeaponClass::Pistol;

    Game game(buildIndustrialMap(), values, 141, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "ShiShi", lo));
    REQUIRE(game.addCoopPlayer(1, "Savior", lo));
    game.stopWaves();

    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    // Let savior step aside briefly.
    inputs[1].buttons = BTN_RIGHT;
    for (int t = 0; t < 20; ++t) game.stepCoop(inputs, active);
    inputs[1].buttons = 0;

    // Player 0 cooks a grenade almost to the end and throws it right at his feet.
    const int cookTicks = static_cast<int>(std::lround((values->handGrenade.fuse - 0.30f) * 60.0f));
    inputs[0].pitch = -1.35f;
    inputs[0].buttons = BTN_GRENADE;
    for (int t = 0; t < cookTicks; ++t) game.stepCoop(inputs, active);
    // Release -> grenade lands at feet (~0.30 s remaining fuse).
    inputs[0].buttons = 0;
    for (int t = 0; t < 4; ++t) game.stepCoop(inputs, active);

    // Start a knife swing right before the explosion!
    inputs[0].pitch = 0.0f;
    inputs[0].buttons = BTN_KNIFE;
    game.stepCoop(inputs, active);
    inputs[0].buttons = 0;
    bool hadKnifeProgress = game.stateForPlayer(0).player.knifeRatio > 0.0f;
    for (int t = 0; t < 45; ++t) {
        game.stepCoop(inputs, active);
        if (!game.stateForPlayer(0).player.downed && game.stateForPlayer(0).player.knifeRatio > 0.0f) {
            hadKnifeProgress = true;
        }
        if (game.stateForPlayer(0).player.downed) break;
    }
    REQUIRE(hadKnifeProgress);
    REQUIRE(game.stateForPlayer(0).player.downed);
    // Immediately on going downed, the knife must be cleanly cancelled!
    CHECK(game.stateForPlayer(0).player.knifeRatio == doctest::Approx(0.0f));
    CHECK_FALSE(game.stateForPlayer(0).player.knifeEquipped);

    // After revive by player 1, knifeRatio == 0 & knifeEquipped == false, and LMB fires normally!
    revivePlayer0(game, active);
    const GameState sRevived = game.stateForPlayer(0);
    REQUIRE_FALSE(sRevived.player.downed);
    CHECK(sRevived.player.knifeRatio == doctest::Approx(0.0f));
    CHECK_FALSE(sRevived.player.knifeEquipped);

    const int shotsBefore = sRevived.weapon.shotNumber;
    inputs[0].buttons = BTN_FIRE;
    game.stepCoop(inputs, active);
    CHECK(game.stateForPlayer(0).weapon.shotNumber == shotsBefore + 1);
    CHECK(game.stateForPlayer(0).player.knifeRatio == doctest::Approx(0.0f));
}

TEST_CASE("Downed crawling in co-op: crawling possible and paused during active revive") {
    using namespace milly;
    Values v = *testValues();
    v.handGrenade.fragCount = 5;
    auto values = std::make_shared<const Values>(v);
    Loadout lo;
    Game game(buildIndustrialMap(), values, 152, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Friend", lo));
    game.stopWaves();

    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    inputs[1].buttons = BTN_RIGHT;
    for (int t = 0; t < 20; ++t) game.stepCoop(inputs, active);
    inputs[1].buttons = 0;

    downPlayer0(game, active);
    REQUIRE(game.stateForPlayer(0).player.downed);

    // 1. Without active revive, player 0 crawls at ~1.35 m/s (0.5 s -> ~0.675 m).
    const Vec3 startCrawl = game.stateForPlayer(0).player.pos;
    inputs[0].buttons = BTN_FORWARD;
    for (int t = 0; t < 30; ++t) game.stepCoop(inputs, active);
    const float dist = length(game.stateForPlayer(0).player.pos - startCrawl);
    CHECK(dist > 0.35f);
    CHECK(dist < 0.95f);

    // 2. Player 1 runs up and holds [E] (revive active) -> player 0 freezes despite BTN_FORWARD!
    inputs[0].buttons = 0;
    for (int t = 0; t < 90; ++t) {
        const Vec3 p0 = game.stateForPlayer(0).player.pos;
        const Vec3 p1 = game.stateForPlayer(1).player.pos;
        if (length(p0 - p1) < 1.5f) break;
        inputs[1].yaw = std::atan2(p0.x - p1.x, p0.z - p1.z);
        inputs[1].buttons = BTN_FORWARD;
        game.stepCoop(inputs, active);
    }
    inputs[1].buttons = BTN_PLATE;
    game.stepCoop(inputs, active);
    game.stepCoop(inputs, active);
    REQUIRE(game.stateForPlayer(0).player.reviveProgress > 0.0f);

    const Vec3 posDuringRevive = game.stateForPlayer(0).player.pos;
    inputs[0].buttons = BTN_FORWARD;
    for (int t = 0; t < 25; ++t) game.stepCoop(inputs, active);
    CHECK(game.stateForPlayer(0).player.reviveProgress > 0.1f);
    CHECK(length(game.stateForPlayer(0).player.pos - posDuringRevive) < 0.05f);
}

TEST_CASE("Co-op wave risk: majority threshold (> 50%) plus joining and leaving mid-pause") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 163, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "P0", lo));
    REQUIRE(game.addCoopPlayer(1, "P1", lo));
    REQUIRE(game.addCoopPlayer(2, "P2", lo));
    REQUIRE(game.addCoopPlayer(3, "P3", lo));

    game.testSetWaveBreakWithRisk(1, WaveRisk::MoreSpecialists, false, 0.0f);
    CHECK(game.stateForPlayer(0).waves.riskRequired == 3); // 4 players -> majority = 3

    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = active[1] = active[2] = active[3] = true;

    // P0 and P1 vote yes -> 2/3, NOT accepted yet!
    inputs[0].buttons = BTN_WAVE_RISK;
    inputs[1].buttons = BTN_WAVE_RISK;
    game.stepCoop(inputs, active);
    inputs[0].buttons = 0;
    inputs[1].buttons = 0;
    CHECK(game.stateForPlayer(0).waves.riskRequired == 3);
    CHECK(game.stateForPlayer(0).waves.riskVotesMask == 0x03u);
    CHECK_FALSE(game.stateForPlayer(0).waves.riskAccepted);

    // P4 and P5 join mid-pause (6 players) -> majority rises to 4 (2/4, still not accepted).
    REQUIRE(game.addCoopPlayer(4, "P4", lo));
    REQUIRE(game.addCoopPlayer(5, "P5", lo));
    active[4] = active[5] = true;
    game.stepCoop(inputs, active);
    CHECK(game.stateForPlayer(0).waves.riskRequired == 4);
    CHECK_FALSE(game.stateForPlayer(0).waves.riskAccepted);

    // P2..P5 leave mid-pause (only 2 players left) -> majority drops to 2, the 2 votes suffice immediately!
    for (int p = 2; p <= 5; ++p) {
        game.removeCoopPlayer(p);
        active[static_cast<std::size_t>(p)] = false;
    }
    CHECK(game.stateForPlayer(0).waves.riskRequired == 2);
    CHECK(game.stateForPlayer(0).waves.riskAccepted);
}

TEST_CASE("Co-op AI anti-camping: enemy leaves downed player 0 and switches to standing player 1") {
    using namespace milly;
    auto values = std::make_shared<Values>(*testValues());
    values->handGrenade.fragCount = 5;
    values->frag.damage = 1200.0f;
    values->frag.selfDamageFactor = 1.0f;
    values->frag.radius = 0.8f;
    values->rusher.health = 5000.0f;
    Loadout lo;
    Game game(buildIndustrialMap(), values, 174, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Downed", lo));
    REQUIRE(game.addCoopPlayer(1, "Standing", lo));
    game.stopWaves();

    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    // Let player 1 run well away from the later down location (~16 m away).
    inputs[1].yaw = 0.0f;
    inputs[1].buttons = BTN_FORWARD | BTN_SPRINT;
    for (int t = 0; t < 160; ++t) game.stepCoop(inputs, active);
    inputs[1].buttons = 0;
    const Vec3 pos0Before = game.stateForPlayer(0).player.pos;
    const Vec3 pos1 = game.stateForPlayer(1).player.pos;
    REQUIRE(length(pos1 - pos0Before) > 12.0f);

    // Place a Rusher right next to player 0 (~3.5 m away) so it actively sees player 0.
    const Vec3 dir01 = normalized(Vec3{pos1.x - pos0Before.x, 0.0f, pos1.z - pos0Before.z});
    const Vec3 enemyStart = pos0Before + dir01 * 3.5f;
    const int eIdx = game.spawnEnemy(EnemyType::Rusher, enemyStart, std::atan2(-dir01.x, -dir01.z));
    REQUIRE(eIdx >= 0);

    // Player 0 goes downed with a tight self-grenade (radius 0.8 m); Rusher stays alive unharmed!
    downPlayer0(game, active);
    REQUIRE(game.stateForPlayer(0).player.downed);
    REQUIRE_FALSE(game.stateForPlayer(1).player.downed);
    REQUIRE(game.state().soldiers[static_cast<std::size_t>(eIdx)].alive);
    const Vec3 pos0Down = game.stateForPlayer(0).player.pos;
    const float dist1Start =
        length(game.state().soldiers[static_cast<std::size_t>(eIdx)].figure.pos - pos1);

    // Run 4 seconds (240 ticks): enemy must NOT keep camping player 0, but advance toward player 1!
    for (int t = 0; t < 240; ++t) game.stepCoop(inputs, active);
    const Vec3 ePosAfter = game.state().soldiers[static_cast<std::size_t>(eIdx)].figure.pos;
    const float dist0After = length(Vec3{ePosAfter.x - pos0Down.x, 0.0f, ePosAfter.z - pos0Down.z});
    const float dist1After = length(Vec3{ePosAfter.x - pos1.x, 0.0f, ePosAfter.z - pos1.z});
    CHECK(dist0After > 6.5f);
    CHECK(dist1After < dist1Start - 3.0f);
}

TEST_CASE("Co-op prediction: reload is immediately cancelled and synced by armor plate or knife") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    Game game(buildIndustrialMap(), values, 188, lo);
    game.stopWaves();

    // Prepare weapon for client prediction: spend 5 rounds, armor damaged, spare plates available.
    game.mutableState().player.armor = 0.0f;
    game.mutableState().player.armorMax = 180.0f;
    game.mutableState().player.sparePlates = 2;

    Input e{};
    e.buttons = BTN_FIRE;
    for (int t = 0; t < 35 && game.state().weapon.ammo > 25; ++t) {
        game.stepClientPrediction(e);
    }
    const int ammoAfterShot = game.state().weapon.ammo;
    REQUIRE(ammoAfterShot < 30);

    // 1. Start reload -> reloading immediately becomes true.
    e.buttons = BTN_RELOAD;
    game.stepClientPrediction(e);
    REQUIRE(game.state().weapon.reloading);

    e.buttons = 0;
    for (int t = 0; t < 5; ++t) game.stepClientPrediction(e);
    REQUIRE(game.state().weapon.reloading);

    // 2. Key E (armor plate) during reload -> client immediately cancels reload (no sneaky full reload!).
    e.buttons = BTN_PLATE;
    game.stepClientPrediction(e);
    CHECK_FALSE(game.state().weapon.reloading);

    // Even after 120 ticks, ammo remains at ammoAfterShot.
    for (int t = 0; t < 120; ++t) game.stepClientPrediction(e);
    CHECK_FALSE(game.state().weapon.reloading);
    CHECK(game.state().weapon.ammo == ammoAfterShot);

    // 3. Server snapshot with active plate (plateRatio > 0) also blocks/cancels client reload.
    e.buttons = 0;
    game.stepClientPrediction(e);
    e.buttons = BTN_RELOAD;
    game.stepClientPrediction(e);
    REQUIRE(game.state().weapon.reloading);
    game.mutableState().player.plateRatio = 0.25f;
    e.buttons = 0;
    game.stepClientPrediction(e);
    CHECK_FALSE(game.state().weapon.reloading);
    game.mutableState().player.plateRatio = 0.0f;

    // 4. syncClientReload heals desyncs cleanly and finishes reloading after remaining time.
    game.syncClientReload(true, 0.5f, ammoAfterShot);
    CHECK(game.state().weapon.reloading);
    CHECK(game.state().weapon.ammo == ammoAfterShot);
    CHECK(game.state().weapon.reloadRatio == doctest::Approx(0.5f));

    for (int t = 0; t < 120; ++t) {
        game.stepClientPrediction(e);
        if (!game.state().weapon.reloading) break;
    }
    CHECK_FALSE(game.state().weapon.reloading);
    CHECK(game.state().weapon.ammo > ammoAfterShot);
}
