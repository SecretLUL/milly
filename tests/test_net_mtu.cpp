#include <doctest/doctest.h>

#include "core/net.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using namespace milly;

// Compile-time guards on fixed-layout packet structs and wire-size constants.
// Unreliable ENet packets must stay strictly under NET_MTU_BUDGET_BYTES (1,350 B) to avoid UDP fragmentation.
static_assert(NET_MTU_BUDGET_BYTES == 1350, "ENet UDP MTU budget must remain 1,350 bytes");
static_assert(sizeof(NetAppearance) == 7, "NetAppearance grew beyond 7 fixed bytes");
static_assert(sizeof(PacketStatusResponse) < NET_MTU_BUDGET_BYTES, "PacketStatusResponse struct exceeds MTU budget");
static_assert(sizeof(PacketRoundStart) < NET_MTU_BUDGET_BYTES, "PacketRoundStart struct exceeds MTU budget");
static_assert(sizeof(PacketLobbyAction) < NET_MTU_BUDGET_BYTES, "PacketLobbyAction struct exceeds MTU budget");
static_assert(sizeof(ClientInputEntry) < NET_MTU_BUDGET_BYTES, "ClientInputEntry struct exceeds MTU budget");
static_assert(sizeof(PvpState) < NET_MTU_BUDGET_BYTES, "PvpState struct exceeds MTU budget");

static_assert(NET_WIRE_STATUS_REQUEST_BYTES < NET_MTU_BUDGET_BYTES, "StatusRequest wire size exceeds MTU budget");
static_assert(NET_WIRE_STATUS_RESPONSE_BYTES < NET_MTU_BUDGET_BYTES, "StatusResponse wire size exceeds MTU budget");
static_assert(NET_WIRE_ROUND_START_BYTES < NET_MTU_BUDGET_BYTES, "RoundStart wire size exceeds MTU budget");
static_assert(NET_WIRE_LOBBY_ACTION_BYTES < NET_MTU_BUDGET_BYTES, "LobbyAction wire size exceeds MTU budget");
static_assert(NET_WIRE_APPEARANCE_UPDATE_BYTES < NET_MTU_BUDGET_BYTES, "AppearanceUpdate wire size exceeds MTU budget");
static_assert(NET_WIRE_CLIENT_INPUT_MAX_BYTES < NET_MTU_BUDGET_BYTES, "ClientInput max wire size exceeds MTU budget");

void checkUnderMtu(const char* scenario, const std::vector<std::uint8_t>& raw) {
    const std::string name(scenario);
    const std::size_t bytes = raw.size();
    const std::size_t over = bytes >= NET_MTU_BUDGET_BYTES ? (bytes - NET_MTU_BUDGET_BYTES + 1) : 0;
    CHECK_MESSAGE(bytes < NET_MTU_BUDGET_BYTES,
                  "ENet MTU budget exceeded in [" << name << "]: " << bytes << " B >= " << NET_MTU_BUDGET_BYTES
                                                  << " B (over strict <1350 B limit by " << over << " B)");
    MESSAGE("MTU [" << name << "]: " << bytes << " / " << NET_MTU_BUDGET_BYTES << " B ("
                    << (bytes < NET_MTU_BUDGET_BYTES ? NET_MTU_BUDGET_BYTES - bytes : 0) << " B headroom)");
}

TeammateState makeFullTeammate(int slot, bool downed, bool rental) {
    TeammateState tm;
    tm.slot = slot;
    tm.name = "Player" + std::to_string(slot);
    tm.pos = {static_cast<float>(slot) * 2.5f, 0.0f, -4.0f};
    tm.vel = {2.1f, 0.0f, -1.2f};
    tm.yaw = 1.25f;
    tm.pitch = -0.15f;
    tm.crouchRatio = 0.5f;
    tm.sprintRatio = 0.8f;
    tm.adsRatio = 0.7f;
    tm.muzzleFlash = 0.4f;
    tm.onGround = true;
    tm.laserOn = true;
    tm.downed = downed;
    if (downed) {
        tm.bleedoutRemaining = 14.5f;
        tm.reviveProgress = 0.35f;
        tm.reviveShieldRemaining = 2.0f;
    }
    tm.health = downed ? 0.0f : 150.0f;
    tm.healthMax = 150.0f;
    tm.armor = 150.0f;
    tm.armorMax = 150.0f;
    tm.shotNumber = 120 + slot * 17;
    tm.stepPhase = 2.2f;
    tm.sparePlates = 3;
    tm.kills = 18 + slot * 5;
    tm.headshots = 6 + slot;
    tm.revives = 2;
    tm.pingMs = 35 + slot * 4;
    tm.damage = 4200 + slot * 300;
    tm.assists = 5;
    tm.saviorKills = 2;
    tm.explosionKills = 3;
    tm.specialistKills = 4;
    tm.damageTaken = 380;
    tm.activeWeaponKind = static_cast<std::uint8_t>(slot % WEAPON_COUNT);
    tm.hasRentalWeapon = rental;
    tm.rentalWeaponSeed = rental ? static_cast<std::uint32_t>(0x12345678u + slot) : 0u;
    tm.fieldNewBits = 3;
    tm.ksAirstrikeBits = 1;
    tm.ksTurretBits = 1;
    tm.ksJuggernautBits = 2;
    tm.active = true;
    return tm;
}

PacketSnapshot makeBaseCoopSnapshot() {
    PacketSnapshot snap;
    snap.serverTick = 12000;
    snap.ackedSeq = 11998;
    snap.waves.phase = WavePhase::Combat;
    snap.waves.wave = 15;
    snap.waves.total = 40;
    snap.waves.left = 24;
    snap.waves.remaining = 24.0f;
    snap.waves.time = 640.0f;
    snap.waves.riskOffer = WaveRisk::MoreSpecialists;
    snap.waves.riskActive = WaveRisk::Aggressive;
    snap.waves.riskAccepted = true;
    snap.waves.riskVotesMask = 0x03FFu;
    snap.waves.riskRequired = 6;
    snap.waves.specialPreview = SpecialWave::Blackout;
    snap.waves.specialActive = SpecialWave::Ambush;
    snap.waves.hardcore = true;
    snap.waves.uavRemaining = 22.0f;
    snap.waves.uavOwner = 0;
    snap.waves.contractKind = MiniContractKind::Hvt;
    snap.waves.contractActive = true;
    snap.waves.contractTargetIndex = 0;
    snap.waves.contractPos = {14.0f, 0.0f, -12.0f};
    snap.waves.contractRemaining = 28.0f;
    snap.waves.contractDuration = 45.0f;
    snap.waves.contractProgress = 0.5f;

    snap.weaponCount = STATE_WEAPON_SLOTS;
    snap.activeWeapon = 0;
    for (int i = 0; i < STATE_WEAPON_SLOTS; ++i) {
        snap.weaponSlots[static_cast<std::size_t>(i)].weaponClass = i;
        snap.weaponSlots[static_cast<std::size_t>(i)].magazine = 24;
        snap.weaponSlots[static_cast<std::size_t>(i)].reserve = 120;
    }

    snap.player.pos = {4.0f, 0.0f, -2.0f};
    snap.player.vel = {3.2f, 0.0f, 1.1f};
    snap.player.health = 110.0f;
    snap.player.healthMax = 150.0f;
    snap.player.armor = 120.0f;
    snap.player.armorMax = 180.0f;
    snap.player.sparePlates = 4;
    snap.player.fieldKind = static_cast<std::uint8_t>(FieldUpgradeKind::MedicStation);
    snap.player.killstreak = 280;
    snap.player.stunRemaining = 0.4f;
    snap.player.empRemaining = 2.5f;
    snap.player.sentryLockActive = true;
    snap.player.reviveShieldRemaining = 2.2f;
    snap.player.vexBuffKind = VexBuffKind::Damage;
    snap.player.vexBuffWaves = 2;

    snap.kills = 85;
    snap.headshots = 32;
    snap.xpTotal = 14200;
    snap.streak = 18;
    snap.bestStreak = 25;
    for (int i = 0; i < 6; ++i) snap.medals[static_cast<std::size_t>(i)] = i + 1;
    snap.weaponCounters[0] = {420, 290};
    snap.weaponCounters[1] = {60, 44};
    snap.weaponCounters[2] = {15, 11};
    snap.hasFieldKs = true;
    return snap;
}

} // namespace

TEST_CASE("ENet MTU budget: fixed-layout packets match wire-size constants and stay under 1350 B") {
    const auto statusReq = packStatusRequest();
    CHECK(statusReq.size() == NET_WIRE_STATUS_REQUEST_BYTES);
    checkUnderMtu("StatusRequest", statusReq);
    CHECK(unpackStatusRequest(statusReq.data(), statusReq.size()));

    PacketStatusResponse statusResp;
    statusResp.players = MAX_COOP_PLAYERS;
    statusResp.maxPlayers = MAX_COOP_PLAYERS;
    statusResp.inGame = true;
    statusResp.wave = 25;
    statusResp.accountRequired = true;
    statusResp.activeRooms = MAX_COOP_ROOMS;
    const auto statusRespRaw = packStatusResponse(statusResp);
    CHECK(statusRespRaw.size() == NET_WIRE_STATUS_RESPONSE_BYTES);
    checkUnderMtu("StatusResponse", statusRespRaw);
    PacketStatusResponse statusRespOut;
    CHECK(unpackStatusResponse(statusRespRaw.data(), statusRespRaw.size(), statusRespOut));

    PacketRoundStart roundStart;
    roundStart.seed = 0xDEADBEEFCAFE1234ull;
    roundStart.openMode = true;
    roundStart.ownSlot = 9;
    roundStart.hardcore = true;
    roundStart.isPvp1v1 = true;
    roundStart.mirrorRandom = true;
    const auto roundStartRaw = packRoundStart(roundStart);
    CHECK(roundStartRaw.size() == NET_WIRE_ROUND_START_BYTES);
    checkUnderMtu("RoundStart", roundStartRaw);
    PacketRoundStart roundStartOut;
    CHECK(unpackRoundStart(roundStartRaw.data(), roundStartRaw.size(), roundStartOut));

    PacketLobbyAction lobbyAct;
    lobbyAct.ready = true;
    lobbyAct.start = true;
    lobbyAct.setHardcore = true;
    lobbyAct.hardcore = true;
    lobbyAct.setMirrorRandom = true;
    lobbyAct.mirrorRandom = true;
    lobbyAct.rematchVote = true;
    const auto lobbyActRaw = packLobbyAction(lobbyAct);
    CHECK(lobbyActRaw.size() == NET_WIRE_LOBBY_ACTION_BYTES);
    checkUnderMtu("LobbyAction", lobbyActRaw);
    PacketLobbyAction lobbyActOut;
    CHECK(unpackLobbyAction(lobbyActRaw.data(), lobbyActRaw.size(), lobbyActOut));

    NetAppearance app{50, 3, 2, 1, 2, 4, 5};
    const auto appRaw = packAppearanceUpdate(app);
    CHECK(appRaw.size() == NET_WIRE_APPEARANCE_UPDATE_BYTES);
    checkUnderMtu("AppearanceUpdate", appRaw);
    NetAppearance appOut;
    CHECK(unpackAppearanceUpdate(appRaw.data(), appRaw.size(), appOut));
    CHECK(appOut == app);

    PacketClientInput ci;
    ci.seq = 99999;
    ci.targetTick = 99990;
    ci.targetTickFrac = 200;
    ci.input.buttons = 0xFFFFFFFFu;
    ci.input.yaw = 1.5f;
    ci.input.pitch = -0.35f;
    ci.spectatorSlot = MAX_COOP_PLAYERS - 1;
    for (int i = 0; i < 3; ++i) {
        ClientInputEntry e;
        e.seq = ci.seq - static_cast<std::uint32_t>(i + 1);
        e.targetTick = ci.targetTick - static_cast<std::uint32_t>(i + 1);
        e.targetTickFrac = 128;
        e.input = ci.input;
        ci.history.push_back(e);
    }
    // Normal ticks (no Napalm order): 0 extra wire bytes (87 B).
    const auto ciNormalRaw = packClientInput(ci);
    CHECK(ciNormalRaw.size() == 87u);
    checkUnderMtu("ClientInput (normal ticks, 3 history + spectator)", ciNormalRaw);
    PacketClientInput ciNormalOut;
    REQUIRE(unpackClientInput(ciNormalRaw.data(), ciNormalRaw.size(), ciNormalOut));
    CHECK_FALSE(ciNormalOut.input.hasNapalmOrder);
    CHECK(ciNormalOut.history.size() == 3);
    CHECK(ciNormalOut.spectatorSlot == MAX_COOP_PLAYERS - 1);

    // Napalm tactical map order in current + all 3 history entries (no FortressCmd): 111 B.
    ci.input.hasNapalmOrder = true;
    ci.input.napalmX = -42.5f;
    ci.input.napalmZ = 31.25f;
    ci.input.napalmDir = 1.15f;
    for (ClientInputEntry& e : ci.history) {
        e.input.hasNapalmOrder = true;
        e.input.napalmX = 18.75f;
        e.input.napalmZ = -24.0f;
        e.input.napalmDir = -0.65f;
    }
    const auto ciNapalmRaw = packClientInput(ci);
    CHECK(ciNapalmRaw.size() == 111u);
    checkUnderMtu("ClientInput (max 3 history + napalm orders + spectator)", ciNapalmRaw);
    PacketClientInput ciOut;
    REQUIRE(unpackClientInput(ciNapalmRaw.data(), ciNapalmRaw.size(), ciOut));
    CHECK(ciOut.history.size() == 3);
    CHECK(ciOut.spectatorSlot == MAX_COOP_PLAYERS - 1);
    CHECK(ciOut.input.hasNapalmOrder);
    CHECK_FALSE(ciOut.input.hasFortressCmd);
    CHECK(ciOut.input.napalmX == doctest::Approx(-42.5f).epsilon(0.07));
    CHECK(ciOut.input.napalmZ == doctest::Approx(31.25f).epsilon(0.07));
    CHECK(ciOut.input.napalmDir == doctest::Approx(1.15f).epsilon(0.001));
    CHECK(ciOut.history[0].input.hasNapalmOrder);
    CHECK(ciOut.history[0].input.napalmX == doctest::Approx(18.75f).epsilon(0.07));
    CHECK(ciOut.history[0].input.napalmZ == doctest::Approx(-24.0f).epsilon(0.07));
    CHECK(ciOut.history[0].input.napalmDir == doctest::Approx(-0.65f).epsilon(0.001));

    // Worst-case Protocol v27 ticks (Napalm + FortressCmd in current + all 3 history entries): 124 B.
    ci.input.hasFortressCmd = true;
    ci.input.fortressCmd = static_cast<std::uint8_t>(FortressCmd::BuyOverclock);
    ci.input.fortressArg0 = 1;
    ci.input.fortressArg1 = 2;
    for (std::size_t i = 0; i < ci.history.size(); ++i) {
        ci.history[i].input.hasFortressCmd = true;
        ci.history[i].input.fortressCmd = static_cast<std::uint8_t>(FortressCmd::PadUpgrade);
        ci.history[i].input.fortressArg0 = static_cast<std::uint8_t>(i + 3);
        ci.history[i].input.fortressArg1 = static_cast<std::uint8_t>(Tier3Branch::PathB);
    }
    const auto ciWorstRaw = packClientInput(ci);
    CHECK(ciWorstRaw.size() == NET_WIRE_CLIENT_INPUT_MAX_BYTES);
    checkUnderMtu("ClientInput (v27 worst-case: 3 history + napalm + fortress cmds)", ciWorstRaw);
    PacketClientInput ciWorstOut;
    REQUIRE(unpackClientInput(ciWorstRaw.data(), ciWorstRaw.size(), ciWorstOut));
    CHECK(ciWorstOut.input.hasFortressCmd);
    CHECK(ciWorstOut.input.fortressCmd == static_cast<std::uint8_t>(FortressCmd::BuyOverclock));
    CHECK(ciWorstOut.input.fortressArg0 == 1);
    CHECK(ciWorstOut.input.fortressArg1 == 2);
    REQUIRE(ciWorstOut.history.size() == 3);
    for (std::size_t i = 0; i < ciWorstOut.history.size(); ++i) {
        CHECK(ciWorstOut.history[i].input.hasFortressCmd);
        CHECK(ciWorstOut.history[i].input.fortressCmd == static_cast<std::uint8_t>(FortressCmd::PadUpgrade));
        CHECK(ciWorstOut.history[i].input.fortressArg0 == static_cast<std::uint8_t>(i + 3));
        CHECK(ciWorstOut.history[i].input.fortressArg1 == static_cast<std::uint8_t>(Tier3Branch::PathB));
    }
}

TEST_CASE("ENet MTU budget: worst-case PacketSnapshot scenarios stay strictly under 1350 B") {
    SUBCASE("4-player co-op full combat (3 teammates, 21 enemies, projectiles, world objects, pings, mortars)") {
        PacketSnapshot snap = makeBaseCoopSnapshot();
        for (int p = 1; p < 4; ++p) {
            snap.teammates.push_back(makeFullTeammate(p, p == 1, p == 2));
        }
        static constexpr EnemyType MIX[] = {
            EnemyType::Soldier, EnemyType::Rusher, EnemyType::Armored, EnemyType::Infiltrator,
            EnemyType::Grenadier, EnemyType::Sniper, EnemyType::Bomber, EnemyType::Shieldbearer,
        };
        for (std::uint16_t i = 0; i < 21; ++i) {
            PacketSnapshot::EnemyEntry ee;
            ee.index = i;
            ee.state.type = MIX[i % (sizeof(MIX) / sizeof(MIX[0]))];
            ee.state.health = 140.0f;
            ee.state.helmet = (i % 3 == 0);
            ee.state.armored = (i % 2 == 0);
            ee.state.figure.pos = {static_cast<float>(i) * 1.5f, 0.0f, 12.0f};
            snap.enemies.push_back(ee);
        }
        for (int i = 0; i < 3; ++i) {
            Grenade g;
            g.kind = i;
            g.pos = {static_cast<float>(i) * 2.0f, 1.5f, 4.0f};
            g.vel = {3.0f, 4.0f, -8.0f};
            g.fuse = 1.8f;
            snap.grenades.push_back(g);
        }
        snap.smoke.push_back(SmokeCloud{{3.0f, 0.0f, 6.0f}, 2.0f, 12.0f, 4.5f});
        snap.firePatches.push_back(FireField{{5.0f, 0.0f, 7.0f}, 3.6f, 1.2f, 7.0f, 48.0f, 0, EnemyType::Pyro});
        for (int i = 0; i < 3; ++i) {
            LootDrop l;
            l.kind = (i == 2) ? LOOT_RENTAL_WEAPON : LOOT_PLATE;
            l.rarity = LootRarity::Epic;
            l.weapon = (i == 2) ? static_cast<int>(WeaponClass::Vector) : -1;
            l.seed = (i == 2) ? 0xCAFEBABEu : 0u;
            l.pos = {static_cast<float>(i) * 2.0f, 0.1f, 3.0f};
            l.age = 4.0f;
            snap.loot.push_back(l);
        }
        for (int i = 0; i < 3; ++i) {
            WorldObject wo;
            wo.kind = static_cast<WorldObjectKind>(i);
            wo.owner = static_cast<std::int8_t>(i);
            wo.pos = {-2.0f * static_cast<float>(i), 0.0f, 2.0f};
            wo.charges = 6;
            wo.usedMask = 0x000Fu;
            snap.worldObjects.push_back(wo);
        }
        for (int i = 0; i < 3; ++i) {
            WorldPing pi;
            pi.kind = PingKind::Enemy;
            pi.player = static_cast<std::int8_t>(i);
            pi.pos = {static_cast<float>(i) * 4.0f, 1.2f, 10.0f};
            pi.targetIndex = i;
            pi.age = 1.0f;
            pi.duration = 8.0f;
            snap.pings.push_back(pi);
        }
        snap.mortarTargets.push_back(MortarTarget{{8.0f, 0.0f, 14.0f}, 1.4f, 2.5f, 6.5f, 0});

        const auto raw = packSnapshot(snap);
        checkUnderMtu("4p co-op full combat (21 enemies + projectiles + world objects)", raw);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        CHECK(out.teammates.size() == 3);
        CHECK(out.enemies.size() == 21);
        CHECK(out.grenades.size() == 3);
    }

    SUBCASE("10-player co-op heavy combat (9 full-stat teammates, 11 enemies, projectiles, world objects, pings)") {
        PacketSnapshot snap = makeBaseCoopSnapshot();
        for (int p = 1; p < MAX_COOP_PLAYERS; ++p) {
            snap.teammates.push_back(makeFullTeammate(p, p == 1, p == 2));
        }
        static constexpr EnemyType MIX[] = {
            EnemyType::Soldier, EnemyType::Rusher, EnemyType::Armored, EnemyType::Infiltrator,
            EnemyType::Grenadier, EnemyType::Sniper, EnemyType::Bomber, EnemyType::Shieldbearer,
        };
        for (std::uint16_t i = 0; i < 11; ++i) {
            PacketSnapshot::EnemyEntry ee;
            ee.index = i;
            ee.state.type = MIX[i % (sizeof(MIX) / sizeof(MIX[0]))];
            ee.state.health = 140.0f;
            ee.state.helmet = (i % 3 == 0);
            ee.state.armored = (i % 2 == 0);
            ee.state.figure.pos = {static_cast<float>(i) * 1.5f, 0.0f, 12.0f};
            snap.enemies.push_back(ee);
        }
        for (int i = 0; i < 2; ++i) {
            Grenade g;
            g.kind = i;
            g.pos = {static_cast<float>(i) * 2.0f, 1.5f, 4.0f};
            g.vel = {3.0f, 4.0f, -8.0f};
            g.fuse = 1.8f;
            snap.grenades.push_back(g);
        }
        snap.smoke.push_back(SmokeCloud{{3.0f, 0.0f, 6.0f}, 2.0f, 12.0f, 4.5f});
        snap.firePatches.push_back(FireField{{5.0f, 0.0f, 7.0f}, 3.6f, 1.2f, 7.0f, 48.0f, 0, EnemyType::Pyro});
        for (int i = 0; i < 2; ++i) {
            LootDrop l;
            l.kind = (i == 1) ? LOOT_RENTAL_WEAPON : LOOT_PLATE;
            l.rarity = LootRarity::Epic;
            l.weapon = (i == 1) ? static_cast<int>(WeaponClass::Vector) : -1;
            l.seed = (i == 1) ? 0xCAFEBABEu : 0u;
            l.pos = {static_cast<float>(i) * 2.0f, 0.1f, 3.0f};
            l.age = 4.0f;
            snap.loot.push_back(l);
        }
        for (int i = 0; i < 2; ++i) {
            WorldObject wo;
            wo.kind = static_cast<WorldObjectKind>(i);
            wo.owner = static_cast<std::int8_t>(i);
            wo.pos = {-2.0f * static_cast<float>(i), 0.0f, 2.0f};
            wo.charges = 6;
            wo.usedMask = 0x000Fu;
            snap.worldObjects.push_back(wo);
        }
        for (int i = 0; i < 2; ++i) {
            WorldPing pi;
            pi.kind = PingKind::Enemy;
            pi.player = static_cast<std::int8_t>(i);
            pi.pos = {static_cast<float>(i) * 4.0f, 1.2f, 10.0f};
            pi.targetIndex = i;
            pi.age = 1.0f;
            pi.duration = 8.0f;
            snap.pings.push_back(pi);
        }
        snap.mortarTargets.push_back(MortarTarget{{8.0f, 0.0f, 14.0f}, 1.4f, 2.5f, 6.5f, 0});

        const auto raw = packSnapshot(snap);
        checkUnderMtu("10p co-op heavy combat (9 teammates + 11 enemies + projectiles + world)", raw);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        CHECK(out.teammates.size() == 9);
        CHECK(out.enemies.size() == 11);
        CHECK(out.grenades.size() == 2);
    }

    SUBCASE("10-player Commander VEX boss wave (all telegraphs + blackout + all local field/KS blocks)") {
        PacketSnapshot snap = makeBaseCoopSnapshot();
        snap.waves.wave = 30;
        snap.waves.bossBlackoutRemaining = 14.0f;
        for (int p = 1; p < MAX_COOP_PLAYERS; ++p) {
            snap.teammates.push_back(makeFullTeammate(p, false, false));
        }
        for (std::uint16_t i = 0; i < 18; ++i) {
            PacketSnapshot::EnemyEntry ee;
            ee.index = i;
            ee.state.type = (i == 0) ? EnemyType::CommanderVex : EnemyType::Soldier;
            ee.state.health = (i == 0) ? 48000.0f : 130.0f;
            ee.state.figure.pos = {static_cast<float>(i), 0.0f, 15.0f};
            snap.enemies.push_back(ee);
        }
        snap.vex.active = true;
        snap.vex.soldierIndex = 0;
        snap.vex.phase = 3;
        snap.vex.overheated = true;
        snap.vex.shieldActive = true;
        snap.vex.health = 48000.0f;
        snap.vex.healthMax = 60600.0f;
        snap.vex.shield = 9500.0f;
        snap.vex.shieldMax = 12000.0f;
        snap.vex.moduleMask = 0x0Fu;
        snap.vex.warnLaserActive = true;
        snap.vex.warnLaserFrom = {0.0f, 2.4f, 15.0f};
        snap.vex.warnLaserTo = {4.0f, 1.3f, -2.0f};
        snap.vex.rocketLaserActive = true;
        snap.vex.rocketTargets = {Vec3{2, 0, 0}, Vec3{4, 0, -2}, Vec3{6, 0, 1}};
        snap.vex.flareActive = true;
        snap.vex.flarePos = {-6.0f, 0.0f, 8.0f};
        snap.vex.napalmActive = true;
        snap.vex.napalmStart = {-5.0f, 0.0f, 4.0f};
        snap.vex.napalmEnd = {7.0f, 0.0f, 4.0f};
        snap.vex.napalmRem = 6.0f;
        // All local-player field & killstreak blocks active simultaneously
        snap.player.fieldExtra.specialMagRounds = 200;
        snap.player.fieldExtra.adrenalineShieldRem = 1.5f;
        snap.player.fieldExtra.reviveFraction = 0.5f;
        snap.player.fieldExtra.inHealRing = true;
        snap.player.ksAirstrike.napalmAiming = true;
        snap.player.ksTurret.sentryPreview = true;
        snap.player.ksTurret.previewClear = true;
        snap.player.ksTurret.hint = KS_TURRET_HINT_AIRSPACE_FULL;
        snap.player.ksJuggernaut.suitActive = true;
        snap.player.ksJuggernaut.ammo = 250;
        snap.player.ksJuggernaut.armor = 600.0f;
        snap.player.ksJuggernaut.armorMax = 600.0f;
        snap.player.ksJuggernaut.spinUp = 1.0f;
        snap.player.ksJuggernaut.remaining = 30.0f;
        snap.player.ksJuggernaut.firing = true;

        const auto raw = packSnapshot(snap);
        checkUnderMtu("10p Commander VEX boss wave (all telegraphs + 18 enemies + all field/KS)", raw);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        CHECK(out.vex.active);
        CHECK(out.vex.napalmActive);
        CHECK(out.player.ksJuggernaut.suitActive);
    }

    SUBCASE("10-player Phase 1 mini-boss wave (4 mini-bosses + 3 active sentries + 3 shurikens + 8 escorts)") {
        PacketSnapshot snap = makeBaseCoopSnapshot();
        for (int p = 1; p < MAX_COOP_PLAYERS; ++p) {
            snap.teammates.push_back(makeFullTeammate(p, false, false));
        }
        const EnemyType bosses[4] = {EnemyType::Pyro, EnemyType::Phantom, EnemyType::Technician, EnemyType::Juggernaut};
        for (std::uint16_t i = 0; i < 4; ++i) {
            PacketSnapshot::EnemyEntry ee;
            ee.index = i;
            ee.state.type = bosses[i];
            ee.state.health = (bosses[i] == EnemyType::Juggernaut) ? 9500.0f : 1200.0f;
            ee.state.maxHealth = (bosses[i] == EnemyType::Juggernaut) ? 15000.0f : 1600.0f;
            ee.state.tankIntact = true;
            ee.state.flameActive = true;
            ee.state.droneActive = true;
            ee.state.shieldFieldActive = true;
            ee.state.figure.pos = {static_cast<float>(i) * 3.0f, 0.0f, 12.0f};
            snap.enemies.push_back(ee);
        }
        for (std::uint16_t i = 4; i < 12; ++i) {
            PacketSnapshot::EnemyEntry ee;
            ee.index = i;
            ee.state.type = EnemyType::Soldier;
            ee.state.health = 100.0f;
            ee.state.figure.pos = {static_cast<float>(i), 0.0f, 14.0f};
            snap.enemies.push_back(ee);
        }
        for (int i = 0; i < 3; ++i) {
            SentryState s;
            s.id = static_cast<std::uint16_t>(10 + i);
            s.ownerEngineer = 2;
            s.pos = {static_cast<float>(i) * 3.0f, 0.0f, 6.0f};
            s.health = 130.0f;
            s.healthMax = 130.0f;
            s.laserOn = true;
            s.laserEnd = {1.0f, 1.2f, -4.0f};
            s.targetPlayer = i;
            s.prioPlayerId = i;
            s.prioActive = true;
            snap.sentries.push_back(s);
        }
        for (int k = 0; k < 3; ++k) {
            Grenade sh;
            sh.kind = GRENADE_SHURIKEN;
            sh.pos = {static_cast<float>(k), 1.3f, 5.0f};
            sh.vel = {0.0f, 0.0f, -30.0f};
            sh.fromEnemy = true;
            sh.spin = 2.0f;
            snap.grenades.push_back(sh);
        }

        const auto raw = packSnapshot(snap);
        checkUnderMtu("10p Phase 1 mini-boss wave (4 bosses + 8 escorts + 3 sentries + 3 shurikens)", raw);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        CHECK(out.enemies.size() == 12);
        CHECK(out.sentries.size() == 3);
        CHECK(out.grenades.size() == 3);
    }

    SUBCASE("10-player bled-out spectator snapshot (full 3-weapon spectator state + 13 enemies)") {
        PacketSnapshot snap = makeBaseCoopSnapshot();
        snap.player.bledOut = true;
        for (int p = 1; p < MAX_COOP_PLAYERS; ++p) {
            snap.teammates.push_back(makeFullTeammate(p, false, false));
        }
        for (std::uint16_t i = 0; i < 13; ++i) {
            PacketSnapshot::EnemyEntry ee;
            ee.index = i;
            ee.state.type = EnemyType::Soldier;
            ee.state.health = 100.0f;
            ee.state.figure.pos = {static_cast<float>(i), 0.0f, 10.0f};
            snap.enemies.push_back(ee);
        }
        snap.spectator.active = true;
        snap.spectator.slot = 1;
        snap.spectator.player = snap.player;
        snap.spectator.player.bledOut = false;
        snap.spectator.weaponCount = STATE_WEAPON_SLOTS;
        snap.spectator.activeWeapon = 1;
        snap.spectator.weaponSlots = snap.weaponSlots;
        snap.spectator.view.cameraRoll = 0.08f;

        const auto raw = packSnapshot(snap);
        checkUnderMtu("10p bled-out spectator (3 spectator weapons + 13 enemies)", raw);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        CHECK(out.spectator.active);
        CHECK(out.spectator.slot == 1);
    }

    SUBCASE("1v1 PvP Duel worst-case snapshot (Killhouse overtime + killer card + projectiles)") {
        PacketSnapshot snap = makeBaseCoopSnapshot();
        snap.waves = WaveState{};
        snap.hasFieldKs = false;
        snap.teammates.push_back(makeFullTeammate(1, false, false));
        snap.pvp.active = true;
        snap.pvp.mirrorRandom = true;
        snap.pvp.phase = PvpPhase::Overtime;
        snap.pvp.round = 13;
        snap.pvp.roundsToWin = 7;
        snap.pvp.score = {6, 6};
        snap.pvp.deaths = {6, 6};
        snap.pvp.timer = 11.4f;
        snap.pvp.captureProgress = 0.65f;
        snap.pvp.captureHolder = 0;
        snap.pvp.captureContested = true;
        snap.pvp.sidesSwapped = true;
        snap.pvp.killerSlot = 1;
        snap.pvp.killerWeapon = static_cast<std::int8_t>(WeaponClass::Sniper);
        snap.pvp.killerSource = KillSource::Weapon;
        snap.pvp.killerRemainingHp = 42.5f;
        snap.pvp.killerHeadshot = true;
        snap.pvp.enemyShotBlipTimer = 1.2f;
        snap.pvp.enemyShotBlipYaw = 2.1f;
        for (int i = 0; i < 4; ++i) {
            Grenade g;
            g.kind = i % 3;
            g.pos = {static_cast<float>(i), 1.0f, 2.0f};
            g.vel = {2.0f, 3.0f, -5.0f};
            snap.grenades.push_back(g);
        }
        snap.smoke.push_back(SmokeCloud{{0.0f, 0.0f, 0.0f}, 3.0f, 12.0f, 4.0f});
        snap.firePatches.push_back(FireField{{2.0f, 0.0f, -2.0f}, 3.6f, 2.0f, 7.0f, 48.0f, 0, EnemyType::Pyro});
        snap.pings.push_back(WorldPing{PingKind::Location, 0, {1.0f, 0.0f, 3.0f}, -1, 1.0f, 8.0f, 0});

        const auto raw = packSnapshot(snap);
        checkUnderMtu("1v1 PvP Duel worst-case", raw);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        CHECK(out.pvp.active);
        CHECK(out.pvp.captureContested);
        CHECK(out.pvp.killerHeadshot);
    }
}

TEST_CASE("ENet MTU budget: PacketFieldKsWorld absolute hard-cap worst case stays strictly under 1350 B") {
    PacketFieldKsWorld pkt;
    pkt.serverTick = 54321;
    FieldKsWorld& w = pkt.world;

    for (std::size_t i = 0; i < MAX_MEDIC_STATIONS; ++i) {
        MedicStation st;
        st.owner = static_cast<std::int8_t>(i);
        st.pos = {static_cast<float>(i) * 2.0f, 0.0f, 3.0f};
        st.yaw = 0.75f;
        st.age = 4.0f;
        st.duration = 20.0f;
        st.health = 250.0f;
        w.field.stations.push_back(st);
    }
    w.airstrike.jammerIncoming = 1.5f;
    w.airstrike.jammerRemaining = 16.0f;
    w.airstrike.jammerOwner = 9;
    w.airstrike.jammerMask.assign(MAX_JAMMER_MASK_BYTES, 0xFFu);
    for (std::size_t i = 0; i < MAX_NAPALM_ZONES; ++i) {
        NapalmZone z;
        z.owner = static_cast<std::int8_t>(i);
        z.center = {12.0f, 0.0f, static_cast<float>(i) * 4.0f};
        z.dir = -0.5f;
        z.length = 22.0f;
        z.width = 6.0f;
        z.warning = 1.0f;
        z.age = 3.0f;
        z.duration = 12.0f;
        w.airstrike.napalm.push_back(z);
    }
    for (std::size_t i = 0; i < MAX_PLAYER_SENTRIES; ++i) {
        PlayerSentry s;
        s.id = static_cast<std::uint16_t>(100 + i);
        s.owner = static_cast<std::int8_t>(i);
        s.pos = {-6.0f, 0.0f, static_cast<float>(i) * 2.0f};
        s.yaw = 1.8f;
        s.pitch = -0.1f;
        s.health = 350.0f;
        s.healthMax = 400.0f;
        s.ammo = 150;
        s.remaining = 45.0f;
        s.deployFraction = 1.0f;
        s.targetEnemy = 42;
        s.muzzleFlash = 0.6f;
        w.turret.sentries.push_back(s);
    }
    for (std::size_t i = 0; i < MAX_HUNTER_DRONES; ++i) {
        HunterDrone d;
        d.id = static_cast<std::uint16_t>(500 + i);
        d.owner = static_cast<std::int8_t>(i % MAX_COOP_PLAYERS);
        d.pos = {2.0f, 7.0f, static_cast<float>(i)};
        d.vel = {1.0f, -2.5f, 15.0f};
        d.targetEnemy = static_cast<std::int16_t>(i);
        d.phase = 2;
        d.age = 2.5f;
        w.turret.drones.push_back(d);
    }
    for (std::size_t i = 0; i < MAX_FRIENDLY_K9; ++i) {
        FriendlyK9 dog;
        dog.id = static_cast<std::uint16_t>(800 + i);
        dog.owner = static_cast<std::int8_t>(i % MAX_COOP_PLAYERS);
        dog.pos = {-2.0f, 0.0f, static_cast<float>(i)};
        dog.yaw = 1.2f;
        dog.walkPhase = 2.0f;
        dog.stride = 1.0f;
        dog.biteRatio = 0.5f;
        dog.health = 120.0f;
        dog.healthMax = 140.0f;
        dog.remaining = 25.0f;
        dog.targetEnemy = static_cast<std::int16_t>(i);
        w.k9.dogs.push_back(dog);
    }

    const auto raw = packFieldKsWorld(pkt);
    checkUnderMtu("PacketFieldKsWorld (all MAX_* lists full)", raw);
    PacketFieldKsWorld out;
    REQUIRE(unpackFieldKsWorld(raw.data(), raw.size(), out));
    CHECK(out.world.field.stations.size() == MAX_MEDIC_STATIONS);
    CHECK(out.world.airstrike.jammerMask.size() == MAX_JAMMER_MASK_BYTES);
    CHECK(out.world.airstrike.napalm.size() == MAX_NAPALM_ZONES);
    CHECK(out.world.turret.sentries.size() == MAX_PLAYER_SENTRIES);
    CHECK(out.world.turret.drones.size() == MAX_HUNTER_DRONES);
    CHECK(out.world.k9.dogs.size() == MAX_FRIENDLY_K9);
}

TEST_CASE("ENet MTU budget: Protocol v18 PacketOverdriveWorld worst case + 10p Overdrive snapshot < 1350 B") {
    // 1. Worst-case PacketOverdriveWorld (every flag, 10 teammate visuals, 11 upgrades, prompt, duel top-3)
    PacketOverdriveWorld ow;
    ow.serverTick = 98765;
    ow.world.active = true;
    ow.world.evacVoteActive = true;
    ow.world.evacVoteRemaining = 19.5f;
    ow.world.voteEvacMask = 0x0155u;
    ow.world.voteOverdriveMask = 0x02AAu;
    ow.world.evacActive = true;
    ow.world.evacHolding = true;
    ow.world.evacSucceeded = false;
    ow.world.evacRemaining = 44.5f;
    ow.world.evacZonePos = {4.0f, 0.0f, 6.0f};
    ow.world.evacZoneRadius = 8.5f;
    ow.world.mutators = {ChaosMutator::ToxicFog, ChaosMutator::ArtilleryPanic};
    ow.world.midWaveEvent = MidWaveEvent::OverchargeFever;
    ow.world.midWaveRemaining = 14.8f;
    ow.world.crateActive = true;
    ow.world.crateOpening = true;
    ow.world.crateOpener = 4;
    ow.world.crateRouletteRemaining = 1.7f;
    ow.world.crateOutcome = MysteryOutcome::ForbiddenMinigun;
    ow.world.cratePos = {-12.0f, 0.0f, 18.0f};
    ow.world.duelActive = true;
    ow.world.duelKind = DuelKind::Headhunter;
    ow.world.duelReward = DuelReward::TacticalNuke;
    ow.world.duelRemaining = 27.3f;
    ow.world.duelSoloTarget = 6;
    ow.world.duelTop3 = {DuelLeaderEntry{2, 14}, DuelLeaderEntry{5, 11}, DuelLeaderEntry{0, 8}};
    for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
        OverdriveTeammateVisual tv;
        tv.slot = static_cast<std::uint8_t>(i);
        tv.crownStacks = 3;
        tv.tempWeapon = OverdriveTempWeapon::ForbiddenMinigun;
        tv.godMode = true;
        tv.aggroMagnet = true;
        tv.hudDisrupted = true;
        ow.world.teammateVisuals.push_back(tv);
    }
    ow.player.upgradeTiers.fill(RUN_UPGRADE_MAX_TIER);
    ow.player.promptKind = OverdrivePromptKind::UpgradeCards;
    ow.player.promptOptions = {0, 3, 7};
    ow.player.promptRemaining = 14.5f;
    ow.player.crownStacks = 4;
    ow.player.freeSelfRevive = true;
    ow.player.tacticalNukeArmed = true;
    ow.player.killTaxActive = true;
    ow.player.tempWeapon = OverdriveTempWeapon::VexCannon;
    ow.player.tempWeaponRemaining = 28.0f;
    ow.player.godModeRemaining = 19.5f;
    ow.player.hudDisruptRemaining = 14.5f;
    ow.player.aggroMagnetRemaining = 14.5f;

    const auto owRaw = packOverdriveWorld(ow);
    checkUnderMtu("PacketOverdriveWorld (all blocks + 10 teammates active)", owRaw);
    PacketOverdriveWorld owOut;
    REQUIRE(unpackOverdriveWorld(owRaw.data(), owRaw.size(), owOut));
    CHECK(owOut.world.active == ow.world.active);
    CHECK(owOut.world.evacVoteActive == ow.world.evacVoteActive);
    CHECK(owOut.world.voteEvacMask == ow.world.voteEvacMask);
    CHECK(owOut.world.voteOverdriveMask == ow.world.voteOverdriveMask);
    CHECK(owOut.world.evacActive == ow.world.evacActive);
    CHECK(owOut.world.evacHolding == ow.world.evacHolding);
    CHECK(owOut.world.mutators == ow.world.mutators);
    CHECK(owOut.world.midWaveEvent == ow.world.midWaveEvent);
    CHECK(owOut.world.crateActive == ow.world.crateActive);
    CHECK(owOut.world.crateOutcome == ow.world.crateOutcome);
    CHECK(owOut.world.duelActive == ow.world.duelActive);
    CHECK(owOut.world.duelKind == ow.world.duelKind);
    CHECK(owOut.world.duelReward == ow.world.duelReward);
    CHECK(owOut.world.duelTop3 == ow.world.duelTop3);
    CHECK(owOut.world.teammateVisuals == ow.world.teammateVisuals);
    CHECK(owOut.player.upgradeTiers == ow.player.upgradeTiers);
    CHECK(owOut.player.promptKind == OverdrivePromptKind::UpgradeCards);
    CHECK(owOut.player.crownStacks == 4);
    CHECK(owOut.player.tacticalNukeArmed);

    // 2. 10-player VEX + Overdrive Snapshot must add 0 extra bytes and stay strictly under 1350 B
    PacketSnapshot snap = makeBaseCoopSnapshot();
    snap.waves.bossBlackoutRemaining = 12.0f;
    snap.vex.active = true;
    snap.vex.soldierIndex = 0;
    snap.vex.phase = 3;
    snap.vex.health = 18500.0f;
    snap.vex.healthMax = 24000.0f;
    snap.vex.shield = 5200.0f;
    snap.vex.shieldMax = 6500.0f;
    snap.vex.warnLaserActive = true;
    snap.vex.rocketLaserActive = true;
    for (int slot = 1; slot < MAX_COOP_PLAYERS; ++slot) {
        snap.teammates.push_back(makeFullTeammate(slot, false, false));
    }
    for (int i = 0; i < 18; ++i) {
        PacketSnapshot::EnemyEntry e;
        e.index = static_cast<std::uint16_t>(i);
        e.state.type = (i == 0) ? EnemyType::CommanderVex : EnemyType::Bomber;
        e.state.health = (i == 0) ? 18500.0f : 120.0f;
        e.state.maxHealth = e.state.health;
        snap.enemies.push_back(e);
    }
    const auto baselineRaw = packSnapshot(snap);
    snap.hasOverdrive = true;
    for (std::size_t i = 1; i < snap.enemies.size(); ++i) snap.enemies[i].state.mini = true;
    const auto snapRaw = packSnapshot(snap);
    CHECK(snapRaw.size() == baselineRaw.size());
    checkUnderMtu("10p VEX + Overdrive + 17 Mini enemies Snapshot", snapRaw);
}

TEST_CASE("ENet MTU budget: Protocol v24 Akimbo roundtrip, 0-byte non-Akimbo overhead & worst-case < 1350 B") {
    CHECK(NET_PROTOCOL_VERSION == 27);

    // 1. Non-Akimbo baseline: verify exact 0-byte overhead and clean default Akimbo fields.
    PacketSnapshot nonAkimbo = makeBaseCoopSnapshot();
    for (int p = 1; p < MAX_COOP_PLAYERS; ++p) {
        TeammateState tm = makeFullTeammate(p, false, false);
        tm.akimbo = false;
        tm.muzzleFlashLeft = 0.0f;
        nonAkimbo.teammates.push_back(tm);
    }
    const auto nonAkimboRaw = packSnapshot(nonAkimbo);
    PacketSnapshot nonAkimboOut;
    REQUIRE(unpackSnapshot(nonAkimboRaw.data(), nonAkimboRaw.size(), nonAkimboOut));
    CHECK_FALSE(nonAkimboOut.weapon.akimbo);
    CHECK(nonAkimboOut.weapon.ammoLeft == 0);
    CHECK(nonAkimboOut.weapon.muzzleFlashLeft == doctest::Approx(0.0f));
    CHECK(nonAkimboOut.weapon.shotNumberLeft == 0);
    CHECK(nonAkimboOut.weapon.akimboReloadMask == 0);
    REQUIRE(nonAkimboOut.teammates.size() == MAX_COOP_PLAYERS - 1);
    for (const TeammateState& tm : nonAkimboOut.teammates) {
        CHECK_FALSE(tm.akimbo);
        CHECK(tm.muzzleFlashLeft == doctest::Approx(0.0f));
        CHECK(tm.adsRatio == doctest::Approx(0.7f).epsilon(0.08));
    }

    // 2. Teammate Akimbo + left muzzle flash adds 0 extra bytes on the wire (reuses adsRatio nibble since Akimbo has no ADS).
    PacketSnapshot tmAkimbo = nonAkimbo;
    for (std::size_t i = 0; i < tmAkimbo.teammates.size(); ++i) {
        TeammateState& tm = tmAkimbo.teammates[i];
        tm.activeWeaponKind = static_cast<int>(WeaponClass::Pistol);
        tm.akimbo = true;
        tm.adsRatio = 0.0f;
        tm.muzzleFlash = (i % 2 == 0) ? 0.8f : 0.2f;
        tm.muzzleFlashLeft = (i % 2 == 0) ? 0.4f : 0.93f;
    }
    const auto tmAkimboRaw = packSnapshot(tmAkimbo);
    CHECK(tmAkimboRaw.size() == nonAkimboRaw.size());
    PacketSnapshot tmAkimboOut;
    REQUIRE(unpackSnapshot(tmAkimboRaw.data(), tmAkimboRaw.size(), tmAkimboOut));
    REQUIRE(tmAkimboOut.teammates.size() == MAX_COOP_PLAYERS - 1);
    for (std::size_t i = 0; i < tmAkimboOut.teammates.size(); ++i) {
        const TeammateState& tm = tmAkimboOut.teammates[i];
        CHECK(tm.akimbo);
        CHECK(tm.adsRatio == doctest::Approx(0.0f));
        const float expectedR = (i % 2 == 0) ? 0.8f : 0.2f;
        const float expectedL = (i % 2 == 0) ? 0.4f : 0.93f;
        CHECK(tm.muzzleFlash == doctest::Approx(expectedR).epsilon(0.08));
        CHECK(tm.muzzleFlashLeft == doctest::Approx(expectedL).epsilon(0.08));
    }

    // 3. Own-player Akimbo roundtrip (ammoLeft, muzzleFlashLeft, shotNumberLeft, akimboReloadMask).
    PacketSnapshot akSnap = tmAkimbo;
    akSnap.activeWeapon = 1;
    akSnap.weaponCount = 3;
    // Slot 0: non-Akimbo Assault Rifle (0 extra bytes; stale left-hand fields must not travel)
    akSnap.weaponSlots[0].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
    akSnap.weaponSlots[0].akimbo = false;
    akSnap.weaponSlots[0].ammoLeft = 99;
    akSnap.weaponSlots[0].muzzleFlashLeft = 1.0f;
    akSnap.weaponSlots[0].shotNumberLeft = 42;
    // Slot 1 (active): Akimbo Glock 17 reloading both mags
    akSnap.weaponSlots[1].weaponClass = static_cast<int>(WeaponClass::Pistol);
    akSnap.weaponSlots[1].akimbo = true;
    akSnap.weaponSlots[1].ammo = 11;
    akSnap.weaponSlots[1].ammoLeft = 6;
    akSnap.weaponSlots[1].magazine = 17;
    akSnap.weaponSlots[1].reserve = 136;
    akSnap.weaponSlots[1].reserveMax = 136;
    akSnap.weaponSlots[1].reloading = true;
    akSnap.weaponSlots[1].reloadRatio = 0.42f;
    akSnap.weaponSlots[1].muzzleFlashLeft = 0.75f;
    akSnap.weaponSlots[1].shotNumberLeft = 147;
    akSnap.weaponSlots[1].akimboReloadMask = static_cast<std::uint8_t>(EVENT_RELOAD_RIGHT | EVENT_RELOAD_LEFT);
    // Slot 2 (stowed): Akimbo Vector
    akSnap.weaponSlots[2].weaponClass = static_cast<int>(WeaponClass::Vector);
    akSnap.weaponSlots[2].akimbo = true;
    akSnap.weaponSlots[2].ammo = 25;
    akSnap.weaponSlots[2].ammoLeft = 0;
    akSnap.weaponSlots[2].magazine = 25;
    akSnap.weaponSlots[2].reloading = false;
    akSnap.weaponSlots[2].muzzleFlashLeft = 0.25f;
    akSnap.weaponSlots[2].shotNumberLeft = 512;
    akSnap.weaponSlots[2].akimboReloadMask = static_cast<std::uint8_t>(EVENT_RELOAD_LEFT);

    const auto akRaw = packSnapshot(akSnap);
    // +5 B per Akimbo slot (i16 ammoLeft + u8 muzzleFlashLeft + 2-byte uvar shotNumberLeft >= 128) = +10 B total.
    CHECK(akRaw.size() == nonAkimboRaw.size() + 10u);
    PacketSnapshot akOut;
    REQUIRE(unpackSnapshot(akRaw.data(), akRaw.size(), akOut));
    CHECK_FALSE(akOut.weaponSlots[0].akimbo);
    CHECK(akOut.weaponSlots[0].ammoLeft == 0);
    CHECK(akOut.weaponSlots[0].muzzleFlashLeft == doctest::Approx(0.0f));
    CHECK(akOut.weaponSlots[0].shotNumberLeft == 0);
    CHECK(akOut.weaponSlots[0].akimboReloadMask == 0);
    CHECK(akOut.weapon.akimbo);
    CHECK(akOut.weapon.ammo == 11);
    CHECK(akOut.weapon.ammoLeft == 6);
    CHECK(akOut.weapon.reloading);
    CHECK(akOut.weapon.reloadRatio == doctest::Approx(0.42f));
    CHECK(akOut.weapon.muzzleFlashLeft == doctest::Approx(0.75f).epsilon(0.01));
    CHECK(akOut.weapon.shotNumberLeft == 147);
    CHECK(akOut.weapon.akimboReloadMask == (EVENT_RELOAD_RIGHT | EVENT_RELOAD_LEFT));
    CHECK(akOut.stowedWeapon.akimbo);
    CHECK(akOut.stowedWeapon.ammo == 25);
    CHECK(akOut.stowedWeapon.ammoLeft == 0);
    CHECK(akOut.stowedWeapon.muzzleFlashLeft == doctest::Approx(0.25f).epsilon(0.01));
    CHECK(akOut.stowedWeapon.shotNumberLeft == 512);
    CHECK(akOut.stowedWeapon.akimboReloadMask == EVENT_RELOAD_LEFT);

    // 4. Worst-case 10-player Akimbo combat + Akimbo spectator snapshot stays strictly under 1350 B.
    PacketSnapshot worst = akSnap;
    worst.weaponSlots[0].akimbo = true;
    worst.weaponSlots[0].ammoLeft = 18;
    worst.weaponSlots[0].muzzleFlashLeft = 0.9f;
    worst.weaponSlots[0].shotNumberLeft = 220;
    for (std::uint16_t i = 0; i < 11; ++i) {
        PacketSnapshot::EnemyEntry ee;
        ee.index = i;
        ee.state.type = static_cast<EnemyType>(i % 8);
        ee.state.health = 140.0f;
        ee.state.figure.pos = {static_cast<float>(i) * 1.5f, 0.0f, 12.0f};
        worst.enemies.push_back(ee);
    }
    worst.player.bledOut = true;
    worst.spectator.active = true;
    worst.spectator.slot = 1;
    worst.spectator.player = worst.player;
    worst.spectator.player.bledOut = false;
    worst.spectator.weaponCount = STATE_WEAPON_SLOTS;
    worst.spectator.activeWeapon = 1;
    worst.spectator.weaponSlots = worst.weaponSlots;
    worst.spectator.weapon = worst.weaponSlots[1];

    const auto worstRaw = packSnapshot(worst);
    checkUnderMtu("10p Akimbo worst-case (3 Akimbo slots + 9 Akimbo teammates + 11 enemies + Akimbo spectator)",
                  worstRaw);
    PacketSnapshot worstOut;
    REQUIRE(unpackSnapshot(worstRaw.data(), worstRaw.size(), worstOut));
    CHECK(worstOut.spectator.active);
    CHECK(worstOut.spectator.weapon.akimbo);
    CHECK(worstOut.spectator.weapon.ammoLeft == 6);
    CHECK(worstOut.spectator.weapon.shotNumberLeft == 147);
    CHECK(worstOut.spectator.weapon.muzzleFlashLeft == doctest::Approx(0.75f).epsilon(0.01));
    CHECK(worstOut.spectator.weapon.akimboReloadMask == (EVENT_RELOAD_RIGHT | EVENT_RELOAD_LEFT));
}

TEST_CASE("ENet MTU budget: Protocol v27 FortressPlayerState, 23-pad BaseWorld, and 10p + 56 enemies EnemyBatch < 1350 B") {
    CHECK(NET_PROTOCOL_VERSION == 27);
    CHECK(SNAPSHOT_INLINE_ENEMY_CAP == 20);

    // 1. Default FortressPlayerState adds 0 extra bytes; active state adds <= 5 B and round-trips cleanly.
    PacketSnapshot baseSnap = makeBaseCoopSnapshot();
    const auto baseRaw = packSnapshot(baseSnap);
    PacketSnapshot fSnap = baseSnap;
    fSnap.player.fortress.cash = 4850;
    fSnap.player.fortress.overclock = {3, 2, 1};
    fSnap.player.fortress.k9PackLevel = 4;
    fSnap.player.fortress.loadoutDropPending = true;
    fSnap.player.fortress.breakReady = true;
    const auto fOnlyRaw = packSnapshot(fSnap);
    CHECK(fOnlyRaw.size() <= baseRaw.size() + 5u);

    WorldObject dropCrate;
    dropCrate.kind = WorldObjectKind::LoadoutDrop;
    dropCrate.pos = {-4.5f, 0.0f, 7.25f};
    dropCrate.owner = 2;
    dropCrate.usedMask = 0x02A5u;
    dropCrate.duration = 45.0f;
    fSnap.worldObjects.push_back(dropCrate);
    const auto fRaw = packSnapshot(fSnap);
    PacketSnapshot fOut;
    REQUIRE(unpackSnapshot(fRaw.data(), fRaw.size(), fOut));
    CHECK(fOut.player.fortress.cash == 4850);
    CHECK(fOut.player.fortress.overclock[0] == 3);
    CHECK(fOut.player.fortress.overclock[1] == 2);
    CHECK(fOut.player.fortress.overclock[2] == 1);
    CHECK(fOut.player.fortress.k9PackLevel == 4);
    CHECK(fOut.player.fortress.loadoutDropPending);
    CHECK(fOut.player.fortress.breakReady);
    REQUIRE(!fOut.worldObjects.empty());
    CHECK(fOut.worldObjects.back().kind == WorldObjectKind::LoadoutDrop);
    CHECK(fOut.worldObjects.back().usedMask == 0x02A5u);

    // 2. Worst-case PacketBaseWorld: Main Base + 4 Outposts + forecast/victory + all 23 pads active/rebuilding <= 290 B << 1350 B.
    PacketBaseWorld bw;
    bw.serverTick = 123456u;
    bw.world.fortificationOnline = true;
    bw.world.overchargeActive = true;
    bw.world.overchargeNextWave = true;
    bw.world.sectorUnlockedMask = 0x0Fu;
    bw.world.sectorLostMask = 0x08u;
    bw.world.sectorUnlockTokens = 2u;
    bw.world.mainBaseHp = 4850.0f;
    bw.world.mainBaseHpMax = 6000.0f;
    bw.world.mainBaseDamagedWave = true;
    bw.world.mainBaseHitFlash = true;
    bw.world.baseHp = {4000.0f, 3250.0f, 1800.0f, 0.0f};
    bw.world.baseHpMax = {4000.0f, 4000.0f, 4000.0f, 4000.0f};
    bw.world.baseDamagedWaveMask = 0x0Au;
    bw.world.baseHitFlashMask = 0x05u;
    bw.world.baseDestroyed = true;
    bw.world.destroyedBaseSector = FORTRESS_MAIN_BASE_ID;
    bw.world.activeRouteMask = 0x06u;
    bw.world.nextWaveRouteMask = 0x0Bu;
    bw.world.nextWaveEnemyCount = 54u;
    bw.world.nextWaveBomberCount = 5u;
    bw.world.nextWaveBossCount = 3u;
    bw.world.nextWaveVex = true;
    bw.world.victoryReached = true;
    bw.world.victoryChoiceActive = true;
    bw.world.endlessMode = false;
    bw.world.victoryVoteClaimMask = 0x0015u;
    bw.world.victoryVoteEndlessMask = 0x002Au;
    bw.world.breakReadyMask = 0x03FFu;
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        FortressPadState& pad = bw.world.pads[static_cast<std::size_t>(i)];
        pad.padId = static_cast<std::uint8_t>(i);
        if (i == 2 || i == 17) {
            pad.kind = StructureKind::None;
            pad.tier = 0;
            pad.rebuildCooldown = 2.75f;
        } else {
            pad.kind = static_cast<StructureKind>((i % STRUCTURE_KIND_COUNT) + 1);
            pad.tier = static_cast<std::uint8_t>((i % FORTRESS_MAX_TIER) + 1);
            if (i == 6) pad.tier = FORTRESS_MASTERY_TIER;
            pad.branch = pad.tier >= FORTRESS_BRANCH_TIER
                             ? ((i % 2 == 0) ? Tier3Branch::PathA : Tier3Branch::PathB)
                             : Tier3Branch::None;
            pad.priority = static_cast<TargetPriority>(i % 4);
            pad.owner = static_cast<std::int8_t>(i % MAX_COOP_PLAYERS);
            pad.hp = 1450.0f + static_cast<float>(i * 15);
            pad.hpMax = 6500.0f;
            pad.yaw = -2.8f + 0.25f * static_cast<float>(i);
            pad.pitch = -0.35f + 0.03f * static_cast<float>(i);
            pad.kills = static_cast<std::uint16_t>(100 + i * 7);
            pad.fxBits = static_cast<std::uint8_t>(PAD_FX_FIRE | PAD_FX_OVERCHARGE);
        }
    }
    const auto bwRaw = packBaseWorld(bw);
    CHECK(bwRaw.size() <= 290u);
    checkUnderMtu("PacketBaseWorld (Main Base + 4 Outposts + forecast/victory + 23 pads)", bwRaw);
    PacketBaseWorld bwOut;
    REQUIRE(unpackBaseWorld(bwRaw.data(), bwRaw.size(), bwOut));
    CHECK(bwOut.serverTick == 123456u);
    CHECK(bwOut.world.fortificationOnline);
    CHECK(bwOut.world.overchargeActive);
    CHECK(bwOut.world.overchargeNextWave);
    CHECK(bwOut.world.sectorUnlockedMask == 0x0Fu);
    CHECK(bwOut.world.sectorLostMask == 0x08u);
    CHECK(bwOut.world.sectorUnlockTokens == 2u);
    CHECK(bwOut.world.mainBaseHp == doctest::Approx(4850.0f));
    CHECK(bwOut.world.mainBaseHpMax == doctest::Approx(6000.0f));
    CHECK(bwOut.world.mainBaseDamagedWave);
    CHECK(bwOut.world.mainBaseHitFlash);
    CHECK(bwOut.world.baseHp[0] == doctest::Approx(4000.0f));
    CHECK(bwOut.world.baseHp[1] == doctest::Approx(3250.0f));
    CHECK(bwOut.world.baseHp[2] == doctest::Approx(1800.0f));
    CHECK(bwOut.world.baseHp[3] == doctest::Approx(0.0f));
    CHECK(bwOut.world.baseHpMax[0] == doctest::Approx(4000.0f));
    CHECK(bwOut.world.baseDamagedWaveMask == 0x0Au);
    CHECK(bwOut.world.baseHitFlashMask == 0x05u);
    CHECK(bwOut.world.baseDestroyed);
    CHECK(bwOut.world.destroyedBaseSector == FORTRESS_MAIN_BASE_ID);
    CHECK(bwOut.world.activeRouteMask == 0x06u);
    CHECK(bwOut.world.nextWaveRouteMask == 0x0Bu);
    CHECK(bwOut.world.nextWaveEnemyCount == 54u);
    CHECK(bwOut.world.nextWaveBomberCount == 5u);
    CHECK(bwOut.world.nextWaveBossCount == 3u);
    CHECK(bwOut.world.nextWaveVex);
    CHECK(bwOut.world.victoryReached);
    CHECK(bwOut.world.victoryChoiceActive);
    CHECK_FALSE(bwOut.world.endlessMode);
    CHECK(bwOut.world.victoryVoteClaimMask == 0x0015u);
    CHECK(bwOut.world.victoryVoteEndlessMask == 0x002Au);
    CHECK(bwOut.world.breakReadyMask == 0x03FFu);
    CHECK(bwOut.world.pads[2].rebuildCooldown == doctest::Approx(2.75f).epsilon(0.02));
    CHECK_FALSE(bwOut.world.pads[2].active());
    CHECK(bwOut.world.pads[2].tier == 0);
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        if (i == 2 || i == 17) continue;
        CHECK(bwOut.world.pads[static_cast<std::size_t>(i)].tier == bw.world.pads[static_cast<std::size_t>(i)].tier);
        CHECK(bwOut.world.pads[static_cast<std::size_t>(i)].branch ==
              bw.world.pads[static_cast<std::size_t>(i)].branch);
    }
    CHECK(bwOut.world.pads[6].kind == bw.world.pads[6].kind);
    CHECK(bwOut.world.pads[6].tier == FORTRESS_MASTERY_TIER);
    CHECK(bwOut.world.pads[6].branch == Tier3Branch::PathA);
    CHECK(bwOut.world.pads[6].priority == static_cast<TargetPriority>(6 % 4));
    CHECK(bwOut.world.pads[6].owner == 6);
    CHECK(bwOut.world.pads[6].hp == doctest::Approx(bw.world.pads[6].hp).epsilon(1.0));
    CHECK(bwOut.world.pads[6].hpMax == doctest::Approx(6500.0f).epsilon(1.0));
    CHECK(bwOut.world.pads[6].yaw == doctest::Approx(bw.world.pads[6].yaw).epsilon(0.04));
    CHECK(bwOut.world.pads[6].pitch == doctest::Approx(bw.world.pads[6].pitch).epsilon(0.04));
    CHECK(bwOut.world.pads[6].kills == bw.world.pads[6].kills);
    CHECK(bwOut.world.pads[6].fxBits == static_cast<std::uint8_t>(PAD_FX_FIRE | PAD_FX_OVERCHARGE));

    // 3. 10-player worst-case: 56 active enemies + VEX split across inline Snapshot (20) + EnemyBatch (36), ALL < 1350 B!
    PacketSnapshot hordeSnap = makeBaseCoopSnapshot();
    hordeSnap.serverTick = 77777u;
    hordeSnap.player.fortress.cash = 9950;
    hordeSnap.player.fortress.overclock = {3, 3, 2};
    hordeSnap.player.fortress.k9PackLevel = 4;
    hordeSnap.hasFieldKs = true;
    hordeSnap.hasOverdrive = true;
    hordeSnap.hasBaseWorld = true;
    hordeSnap.hasEnemyBatch = true;
    hordeSnap.vex.active = true;
    hordeSnap.vex.soldierIndex = 0;
    hordeSnap.vex.phase = 3;
    hordeSnap.vex.health = 18500.0f;
    hordeSnap.vex.healthMax = 24000.0f;
    hordeSnap.vex.shield = 5200.0f;
    hordeSnap.vex.shieldMax = 6500.0f;
    hordeSnap.vex.warnLaserActive = true;
    hordeSnap.vex.rocketLaserActive = true;
    for (int slot = 1; slot < MAX_COOP_PLAYERS; ++slot) {
        hordeSnap.teammates.push_back(makeFullTeammate(slot, false, false));
    }

    static constexpr EnemyType HORDE_MIX[] = {
        EnemyType::Soldier, EnemyType::Rusher, EnemyType::Armored, EnemyType::Infiltrator,
        EnemyType::Grenadier, EnemyType::Sniper, EnemyType::Bomber, EnemyType::Shieldbearer,
        EnemyType::K9, EnemyType::Juggernaut,
    };
    PacketEnemyBatch batch;
    batch.serverTick = hordeSnap.serverTick;
    for (std::uint16_t i = 0; i < 56; ++i) {
        PacketSnapshot::EnemyEntry ee;
        ee.index = i;
        ee.state.type = (i == 0) ? EnemyType::CommanderVex
                                 : HORDE_MIX[i % (sizeof(HORDE_MIX) / sizeof(HORDE_MIX[0]))];
        ee.state.health = (i == 0) ? 18500.0f : (ee.state.type == EnemyType::Juggernaut ? 900.0f : 140.0f);
        ee.state.maxHealth = (i == 0) ? 24000.0f : (ee.state.type == EnemyType::Juggernaut ? 1200.0f : 140.0f);
        ee.state.helmet = (i % 3 == 0);
        ee.state.mini = (i % 7 == 0 && i > 0);
        ee.state.figure.pos = {-80.0f + static_cast<float>(i) * 2.8f, 0.0f, -65.0f + static_cast<float>(i % 14) * 9.5f};
        ee.state.figure.yaw = -3.0f + 0.1f * static_cast<float>(i);
        if (i < SNAPSHOT_INLINE_ENEMY_CAP) {
            hordeSnap.enemies.push_back(ee);
        } else {
            batch.enemies.push_back(ee);
        }
    }
    REQUIRE(hordeSnap.enemies.size() == SNAPSHOT_INLINE_ENEMY_CAP);
    REQUIRE(batch.enemies.size() == 36);

    const auto hordeSnapRaw = packSnapshot(hordeSnap);
    const auto batchRaw = packEnemyBatch(batch);
    checkUnderMtu("10p VEX + Fortress Snapshot (20 inline enemies, pos16)", hordeSnapRaw);
    checkUnderMtu("PacketEnemyBatch (36 overflow enemies -> 56 total active)", batchRaw);

    PacketSnapshot hordeSnapOut;
    PacketEnemyBatch batchOut;
    REQUIRE(unpackSnapshot(hordeSnapRaw.data(), hordeSnapRaw.size(), hordeSnapOut));
    REQUIRE(unpackEnemyBatch(batchRaw.data(), batchRaw.size(), batchOut));
    CHECK(hordeSnapOut.hasBaseWorld);
    CHECK(hordeSnapOut.hasEnemyBatch);
    REQUIRE(hordeSnapOut.enemies.size() == 20);
    REQUIRE(batchOut.enemies.size() == 36);
    CHECK(batchOut.serverTick == hordeSnapOut.serverTick);

    // Merge inline + batch just like CoopClient and verify all 56 enemies round-trip losslessly (within 1 cm pos16).
    std::vector<PacketSnapshot::EnemyEntry> merged = hordeSnapOut.enemies;
    merged.insert(merged.end(), batchOut.enemies.begin(), batchOut.enemies.end());
    REQUIRE(merged.size() == 56);
    for (std::uint16_t i = 0; i < 56; ++i) {
        CHECK(merged[i].index == i);
        const Vec3 expectedPos = {-80.0f + static_cast<float>(i) * 2.8f, 0.0f,
                                  -65.0f + static_cast<float>(i % 14) * 9.5f};
        CHECK(merged[i].state.figure.pos.x == doctest::Approx(expectedPos.x).epsilon(0.02));
        CHECK(merged[i].state.figure.pos.y == doctest::Approx(expectedPos.y).epsilon(0.02));
        CHECK(merged[i].state.figure.pos.z == doctest::Approx(expectedPos.z).epsilon(0.02));
    }
}
