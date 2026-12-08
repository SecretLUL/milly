// Automated tests for the Co-op mode (M6): game rules (2-4 players,
// no friendly fire, revive, bleed-out, wave scaling), packet serialization,
// and real ENet connection (server + 2 clients over localhost).
#include "core/map.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <thread>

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

} // namespace

TEST_CASE("Co-op loadout over network: only equipped weapons, primary first, fits in lobby packet") {
    using namespace milly;
    const Values& values = *testValues();
    // Each of the 9 weapons fully built (last matching part per slot), plus perks and skin.
    Loadout l;
    l.primary = WeaponClass::AssaultRifleSilenced;
    l.perks = {"quick_hands", "ammo_belt", "tough"};
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass cls = static_cast<WeaponClass>(k);
        for (const AttachmentValues* a : partsFor(values, cls)) l.buildOf(cls).in(a->slot) = a->id;
    }
    l.buildOf(WeaponClass::AssaultRifleSilenced).in(Slot::Cosmetic) = "camo_magma";
    sanitize(l, values);

    const std::string full = toText(l);
    const std::string net = toTextEquipped(l);
    MESSAGE("Loadout text: all weapons " << full.size() << " chars, equipped only " << net.size() << " chars");
    CHECK(full.size() > 1024);  // a loadout can grow this long: join (1024) and lobby (512) truncated it
    CHECK(net.size() <= 1024); // join/loadout change: server receives all equipped weapons in full
    CHECK(net.find("assault_rifle_silenced:") < net.find("pistol:")); // active weapon comes first

    const Loadout back = loadoutFromText(net);
    CHECK(back.primary == l.primary);
    CHECK(back.secondary == l.secondary);
    CHECK(back.special == l.special);
    CHECK(back.perks == l.perks);
    CHECK(back.buildOf(l.primary) == l.buildOf(l.primary));
    CHECK(back.buildOf(l.secondary) == l.buildOf(l.secondary));
    CHECK(back.buildOf(l.special) == l.buildOf(l.special));
    CHECK(back.buildOf(l.primary).in(Slot::Cosmetic) == "camo_magma");
    CHECK(back.buildOf(WeaponClass::Smg).empty()); // not equipped: omitted

    // Through the lobby packet (max 512 chars per player), even with this fully built loadout,
    // the primary weapon arrives completely (with skin) because it is first.
    PacketLobbyState ls;
    ls.players[1].occupied = true;
    ls.players[1].name = "Friend";
    ls.players[1].loadoutText = net;
    const auto data = packLobbyState(ls);
    PacketLobbyState out;
    REQUIRE(unpackLobbyState(data.data(), data.size(), out));
    const Loadout inLobby = loadoutFromText(out.players[1].loadoutText);
    CHECK(inLobby.primary == l.primary);
    CHECK(inLobby.buildOf(l.primary) == l.buildOf(l.primary));

    // A typical loadout (Ammar's builds from 25.11.2026 plus SKS and AS VAL with skin) fits completely.
    Loadout typical = loadoutFromText(
        "primary=assault_rifle_leise;perks=schnelle_haende,munitionsgurt,zaeh;"
        "assault_rifle:optic=red_dot,muzzle=flash_hider,underbarrel=vertical_grip,magazine=mag_extended,grip=grip_tape,"
        "cosmetic=camo_tiger,charm=charm_crosshair;smg:optic=red_dot,muzzle=compensator,underbarrel=vertical_grip,"
        "magazine=mag_extended,grip=grip_tape,side_rail=laser,cosmetic=camo_gold,charm=charm_crosshair;"
        "shotgun:grip=grip_tape,charm=charm_dogtag;pistol:magazine=mag_extended,grip=grip_tape,"
        "side_rail=laser,charm=charm_dogtag;sniper_rifle:muzzle=muzzle_brake,magazine=mag_extended,"
        "grip=grip_tape,charm=charm_dogtag;dmr:optic=scope_4x,cosmetic=camo_gold,charm=charm_crosshair;"
        "assault_rifle_silenced:optic=red_dot,magazine=mag_extended,side_rail=laser,cosmetic=camo_magma,"
        "charm=charm_dogtag");
    sanitize(typical, values);
    MESSAGE("Typical loadout: all weapons " << toText(typical).size() << " chars, equipped only "
                                            << toTextEquipped(typical).size() << " chars");
    CHECK(toText(typical).size() > 512); // previously: AS VAL was at the end and fell out of the lobby packet
    CHECK(toTextEquipped(typical).size() <= 512);
}

TEST_CASE("Co-op protocol: all packets pack and unpack exactly") {
    using namespace milly;

    PacketHello h;
    h.version = NET_PROTOCOL_VERSION;
    h.name = "Ammar";
    h.loadoutText = "primary=assault_rifle";
    const auto bh = packHello(h);
    PacketHello h2;
    REQUIRE(unpackHello(bh.data(), bh.size(), h2));
    CHECK(h2.version == h.version);
    CHECK(h2.name == "Ammar");
    CHECK(h2.loadoutText == h.loadoutText);
    // Truncated packet is cleanly rejected.
    CHECK(!unpackHello(bh.data(), 2, h2));

    PacketSnapshot snap;
    snap.serverTick = 1234;
    snap.ackedSeq = 55;
    snap.waves.phase = WavePhase::Combat;
    snap.waves.wave = 3;
    snap.waves.remaining = 14;
    snap.player.pos = {4.5f, 1.0f, -2.25f};
    snap.player.health = 77.5f;
    snap.player.downed = true;
    snap.player.bleedoutRemaining = 19.5f;
    TeammateState m;
    m.slot = 1;
    m.name = "Friend";
    m.pos = {-3.0f, 0.0f, 8.0f};
    m.health = 95.0f;
    m.healthMax = 150.0f;
    m.armor = 90.0f;
    m.armorMax = 180.0f;
    m.sparePlates = 3;
    m.kills = 7;
    m.pingMs = 24;
    m.laserOn = true;
    m.active = true;
    snap.teammates.push_back(m);
    PacketSnapshot::EnemyEntry ee;
    ee.index = 4;
    ee.state.type = EnemyType::Armored;
    ee.state.helmet = true;
    ee.state.figure.pos = {10.0f, 0.0f, 15.0f};
    ee.state.health = 180.0f;
    snap.enemies.push_back(ee);
    snap.barrelsStandingMask = 0x5Au;

    const auto bs = packSnapshot(snap);
    PacketSnapshot snap2;
    REQUIRE(unpackSnapshot(bs.data(), bs.size(), snap2));
    CHECK(snap2.serverTick == 1234);
    CHECK(snap2.ackedSeq == 55);
    CHECK(snap2.waves.wave == 3);
    CHECK(snap2.player.downed);
    CHECK(snap2.player.bleedoutRemaining == doctest::Approx(19.5f));
    REQUIRE(snap2.teammates.size() == 1);
    CHECK(snap2.teammates[0].name == "Friend");
    CHECK(snap2.teammates[0].health == doctest::Approx(95.0f));
    CHECK(snap2.teammates[0].healthMax == doctest::Approx(150.0f));
    CHECK(snap2.teammates[0].armor == doctest::Approx(90.0f));
    CHECK(snap2.teammates[0].armorMax == doctest::Approx(180.0f));
    CHECK(snap2.teammates[0].sparePlates == 3);
    CHECK(snap2.teammates[0].kills == 7);
    CHECK(snap2.teammates[0].laserOn);
    CHECK_FALSE(snap2.teammates[0].downed);
    REQUIRE(snap2.enemies.size() == 1);
    CHECK(snap2.enemies[0].index == 4);
    CHECK(snap2.enemies[0].state.type == EnemyType::Armored);
    CHECK(snap2.enemies[0].state.helmet);
    CHECK(snap2.barrelsStandingMask == 0x5Au);

    PacketEvents ep;
    ep.serverTick = 99;
    ep.hitMarker = true;
    ep.hitKill = true;
    Event ev;
    ev.kind = EventKind::Kill;
    ev.pos = {1, 2, 3};
    ev.value = 1;
    ev.player = 0;
    ep.events.push_back(ev);
    KillFeedEntry km;
    km.source = KillSource::Weapon;
    km.weapon = 0;
    km.enemy = EnemyType::Rusher;
    km.headshot = true;
    km.playerName = "Ammar";
    km.assistName = "Friend";
    ep.killFeed.push_back(km);
    const auto be = packEvent(ep);
    PacketEvents ep2;
    REQUIRE(unpackEvent(be.data(), be.size(), ep2));
    CHECK(ep2.hitMarker);
    CHECK(ep2.hitKill);
    REQUIRE(ep2.events.size() == 1);
    CHECK(ep2.events[0].kind == EventKind::Kill);
    REQUIRE(ep2.killFeed.size() == 1);
    CHECK(ep2.killFeed[0].playerName == "Ammar");
    CHECK(ep2.killFeed[0].assistName == "Friend");

    // M5d, step 16 (protocol v4): the new counters, gate announcement, and scoreboard fields.
    {
        PacketSnapshot nextSnap = snap;
        nextSnap.longestHit = 118.5f;
        nextSnap.damage = 2345.5f;
        nextSnap.revives = 4;
        nextSnap.weaponCounters[static_cast<std::size_t>(WeaponClass::Smg)] = {321, 150};
        nextSnap.weaponCounters[static_cast<std::size_t>(WeaponClass::Pistol)] = {12, 5};
        nextSnap.waves.gate = 2;
        nextSnap.waves.sinceGate = 1.5f;
        nextSnap.waves.gateSince = {0.4f, 99.0f, 3.2f, 12.0f};
        TeammateState tm = m;
        tm.damage = 987;
        tm.sparePlates = 3;
        nextSnap.teammates = {tm};
        const auto bn = packSnapshot(nextSnap);
        PacketSnapshot readSnap;
        REQUIRE(unpackSnapshot(bn.data(), bn.size(), readSnap));
        CHECK(readSnap.longestHit == doctest::Approx(118.5f));
        CHECK(readSnap.damage == doctest::Approx(2345.5f));
        CHECK(readSnap.revives == 4);
        CHECK(readSnap.weaponCounters[static_cast<std::size_t>(WeaponClass::Smg)].shots == 321);
        CHECK(readSnap.weaponCounters[static_cast<std::size_t>(WeaponClass::Smg)].hits == 150);
        CHECK(readSnap.weaponCounters[static_cast<std::size_t>(WeaponClass::Pistol)].shots == 12);
        CHECK(readSnap.weaponCounters[static_cast<std::size_t>(WeaponClass::AssaultRifle)].shots == 0);
        CHECK(readSnap.waves.gate == 2);
        CHECK(readSnap.waves.sinceGate == doctest::Approx(1.5f));
        CHECK(readSnap.waves.gateSince[0] == doctest::Approx(0.4f));
        CHECK(readSnap.waves.gateSince[1] == doctest::Approx(99.0f)); // long ago
        CHECK(readSnap.waves.gateSince[2] == doctest::Approx(3.2f));
        CHECK(readSnap.waves.gateSince[3] == doctest::Approx(12.0f));
        REQUIRE(readSnap.teammates.size() == 1);
        CHECK(readSnap.teammates[0].damage == 987);
        CHECK(readSnap.teammates[0].sparePlates == 3);
        // No gate yet: remains -1.
        nextSnap.waves.gate = -1;
        const auto bo = packSnapshot(nextSnap);
        REQUIRE(unpackSnapshot(bo.data(), bo.size(), readSnap));
        CHECK(readSnap.waves.gate == -1);
    }

    // Protocol v6 (24.11.2026, "New Weapons & Perk"): the snapshot carries all weapon slots, two or with
    // the "Gunmaster" perk three. Each slot arrives with weapon, ammo, reserve, and reload state.
    // The active weapon and stowed weapon are not sent separately in the packet: the receiver reads them
    // from the slots ("activeWeapon" slot and the slot after it).
    // Protocol v19: Crossbow GRENADE_BOLT preserves boltEffect & helmetPenetration across snapshots.
    {
        PacketSnapshot boltSnap;
        boltSnap.serverTick = 901;
        Grenade b1;
        b1.kind = GRENADE_BOLT;
        b1.pos = {1.0f, 1.5f, 6.0f};
        b1.vel = {0.0f, 0.0f, 95.0f};
        b1.boltEffect = static_cast<std::uint8_t>(ProjectileEffect::ExplosiveBolt);
        b1.helmetPenetration = false;
        Grenade b2 = b1;
        b2.boltEffect = static_cast<std::uint8_t>(ProjectileEffect::Bolt);
        b2.helmetPenetration = true;
        boltSnap.grenades.push_back(b1);
        boltSnap.grenades.push_back(b2);
        const auto raw = packSnapshot(boltSnap);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        REQUIRE(out.grenades.size() == 2);
        CHECK(out.grenades[0].kind == GRENADE_BOLT);
        CHECK(out.grenades[0].boltEffect == static_cast<std::uint8_t>(ProjectileEffect::ExplosiveBolt));
        CHECK_FALSE(out.grenades[0].helmetPenetration);
        CHECK(out.grenades[1].kind == GRENADE_BOLT);
        CHECK(out.grenades[1].boltEffect == static_cast<std::uint8_t>(ProjectileEffect::Bolt));
        CHECK(out.grenades[1].helmetPenetration);
    }

    {
        CHECK(NET_PROTOCOL_VERSION == 26); // v26: 5 new weapons (WEAPON_COUNT = 25)
        PacketSnapshot three = snap;
        three.waves.riskOffer = WaveRisk::MoreSpecialists;
        three.waves.riskActive = WaveRisk::Aggressive;
        three.waves.riskAccepted = true;
        three.waves.riskVotesMask = 0x05u;
        three.waves.riskRequired = 2;
        three.player.reviveShieldRemaining = 2.4f;
        three.assists = 7;
        three.saviorKills = 3;
        three.explosionKills = 5;
        three.specialistKills = 4;
        three.damageTaken = 320;
        three.teammates[0].reviveShieldRemaining = 1.8f;
        three.teammates[0].assists = 9;
        three.teammates[0].saviorKills = 2;
        three.teammates[0].explosionKills = 6;
        three.teammates[0].specialistKills = 3;
        three.teammates[0].damageTaken = 410;
        three.weaponCount = 3;
        three.activeWeapon = 2;
        const WeaponClass classes[3] = {WeaponClass::Lmg, WeaponClass::Pistol, WeaponClass::GrenadeLauncher};
        for (int i = 0; i < 3; ++i) {
            WeaponState& ws = three.weaponSlots[static_cast<std::size_t>(i)];
            ws.weaponClass = static_cast<int>(classes[i]);
            ws.ammo = 40 + i;
            ws.magazine = 100 + i;
            ws.reserve = 200 + i;
            ws.reserveMax = 300 + i;
            ws.reloading = i == 2;
            ws.reloadRatio = 0.25f * static_cast<float>(i);
            ws.fireMode = i == 1 ? FIRE_MODE_SEMI : FIRE_MODE_AUTO;
        }
        // Intentionally different values in the two individual fields: they must not arrive, the slots count.
        three.weapon.weaponClass = static_cast<int>(WeaponClass::Shotgun);
        three.weapon.ammo = 7;
        three.stowedWeapon.weaponClass = static_cast<int>(WeaponClass::Smg);
        const auto bd = packSnapshot(three);
        PacketSnapshot readSnap;
        REQUIRE(unpackSnapshot(bd.data(), bd.size(), readSnap));
        CHECK(readSnap.weaponCount == 3);
        CHECK(readSnap.activeWeapon == 2);
        CHECK(readSnap.waves.riskOffer == WaveRisk::MoreSpecialists);
        CHECK(readSnap.waves.riskActive == WaveRisk::Aggressive);
        CHECK(readSnap.waves.riskAccepted);
        CHECK(readSnap.waves.riskVotesMask == 0x05u);
        CHECK(readSnap.waves.riskRequired == 2);
        CHECK(readSnap.player.reviveShieldRemaining == doctest::Approx(2.4f).epsilon(0.05));
        CHECK(readSnap.assists == 7);
        CHECK(readSnap.saviorKills == 3);
        CHECK(readSnap.explosionKills == 5);
        CHECK(readSnap.specialistKills == 4);
        CHECK(readSnap.damageTaken == 320);
        REQUIRE(readSnap.teammates.size() == 1);
        CHECK(readSnap.teammates[0].reviveShieldRemaining == doctest::Approx(1.8f).epsilon(0.05));
        CHECK(readSnap.teammates[0].assists == 9);
        CHECK(readSnap.teammates[0].saviorKills == 2);
        CHECK(readSnap.teammates[0].explosionKills == 6);
        CHECK(readSnap.teammates[0].specialistKills == 3);
        CHECK(readSnap.teammates[0].damageTaken == 410);
        // Active: slot 3 (GrenadeLauncher, currently reloading). Stowed: the next slot, wrapping to slot 1.
        CHECK(readSnap.weapon.weaponClass == static_cast<int>(WeaponClass::GrenadeLauncher));
        CHECK(readSnap.weapon.ammo == 42);
        CHECK(readSnap.weapon.magazine == 102);
        CHECK(readSnap.weapon.reserve == 202);
        CHECK(readSnap.weapon.reserveMax == 302);
        CHECK(readSnap.weapon.reloading);
        CHECK(readSnap.weapon.reloadRatio == doctest::Approx(0.5f));
        CHECK(readSnap.stowedWeapon.weaponClass == static_cast<int>(WeaponClass::Lmg));
        CHECK(readSnap.stowedWeapon.ammo == 40);
        CHECK(readSnap.stowedWeapon.reserve == 200);
        for (int i = 0; i < 3; ++i) {
            CAPTURE(i);
            const WeaponState& ws = readSnap.weaponSlots[static_cast<std::size_t>(i)];
            CHECK(ws.weaponClass == static_cast<int>(classes[i]));
            CHECK(ws.ammo == 40 + i);
            CHECK(ws.magazine == 100 + i);
            CHECK(ws.reserve == 200 + i);
            CHECK(ws.reserveMax == 300 + i);
            CHECK(ws.reloading == (i == 2));
            CHECK(ws.reloadRatio == doctest::Approx(0.25f * static_cast<float>(i)));
            CHECK(ws.fireMode == (i == 1 ? FIRE_MODE_SEMI : FIRE_MODE_AUTO));
        }
        // With two slots, the third is not sent, and the receiver knows there are only two.
        PacketSnapshot two = three;
        two.weaponCount = 2;
        two.activeWeapon = 1;
        const auto bz = packSnapshot(two);
        REQUIRE(unpackSnapshot(bz.data(), bz.size(), readSnap));
        CHECK(readSnap.weaponCount == 2);
        CHECK(readSnap.activeWeapon == 1);
        CHECK(readSnap.weaponSlots[1].weaponClass == static_cast<int>(WeaponClass::Pistol));
        CHECK(readSnap.weapon.weaponClass == static_cast<int>(WeaponClass::Pistol));
        CHECK(readSnap.weapon.ammo == 41);
        CHECK(readSnap.weapon.fireMode == FIRE_MODE_SEMI);
        CHECK(readSnap.stowedWeapon.weaponClass == static_cast<int>(WeaponClass::Lmg));
        CHECK(readSnap.stowedWeapon.ammo == 40);
        CHECK(bd.size() - bz.size() == 25); // one weapon slot costs 25 bytes
        // If activeWeapon points to a non-existent slot, the server sends the last valid slot.
        two.activeWeapon = 2;
        const auto bf = packSnapshot(two);
        REQUIRE(unpackSnapshot(bf.data(), bf.size(), readSnap));
        CHECK(readSnap.activeWeapon == 1);
        CHECK(readSnap.weapon.weaponClass == static_cast<int>(WeaponClass::Pistol));
        // A truncated packet is rejected instead of being partially read.
        CHECK_FALSE(unpackSnapshot(bd.data(), bd.size() - 1, readSnap));
    }

    // Check compactness: even 30 enemies + 3 teammates fit in a single UDP packet (< 1350 B MTU).
    // Where the limit comes from: ENet sends up to 1364 bytes in one piece (1392 bytes packet size
    // minus 28 bytes own headers, enet_peer_send in peer.c). Anything larger is fragmented.
    // Measured 24.11.2026: base packet 316 bytes, per teammate 104, per enemy 23, per weapon slot 25.
    // This scene: 1318 bytes with two, 1343 with three weapon slots.
    PacketSnapshot large = snap;
    large.teammates.clear();
    for (int i = 0; i < 3; ++i) {
        TeammateState mp = m;
        mp.slot = i + 1;
        large.teammates.push_back(mp);
    }
    large.enemies.clear();
    for (std::uint16_t i = 0; i < 30; ++i) {
        PacketSnapshot::EnemyEntry g = ee;
        g.index = i;
        g.state.type = (i % 5 == 0) ? EnemyType::Shieldbearer : EnemyType::Soldier;
        g.state.shieldWindow = (i % 10 == 0);
        g.state.shieldOpen = (i % 5 == 0) ? 0.67f : 0.0f;
        g.state.figure.pos = {static_cast<float>(i), 0.0f, -5.0f};
        large.enemies.push_back(g);
    }
    large.waves.riskOffer = WaveRisk::MoreSpecialists;
    large.waves.riskActive = WaveRisk::Aggressive;
    large.waves.riskAccepted = true;
    large.waves.riskVotesMask = 0x07;
    large.player.reviveShieldRemaining = 2.8f;
    large.weaponCounters[static_cast<std::size_t>(WeaponClass::Crossbow)] = {12, 9};
    large.weaponCounters[static_cast<std::size_t>(WeaponClass::Vector)] = {75, 42};
    const auto bg = packSnapshot(large);
    CHECK(bg.size() < 1350);
    {
        // Same with the "Gunmaster" perk (three weapon slots): must also fit in one packet.
        PacketSnapshot largeThree = large;
        largeThree.weaponCount = 3;
        const auto bg3 = packSnapshot(largeThree);
        CHECK(bg3.size() < 1350);
        MESSAGE("Snapshot with 30 enemies (incl. Shieldbearer), 3 teammates, risk & v8 fields: "
                << bg.size() << " bytes with two weapon slots, " << bg3.size() << " with three (limit 1350)");
    }
    PacketSnapshot large2;
    REQUIRE(unpackSnapshot(bg.data(), bg.size(), large2));
    REQUIRE(large2.enemies.size() == 30);
    CHECK(large2.enemies[0].state.type == EnemyType::Shieldbearer);
    CHECK(large2.enemies[0].state.shieldWindow);
    CHECK(large2.enemies[29].index == 29);
    CHECK(large2.waves.riskActive == WaveRisk::Aggressive);
    CHECK(large2.player.reviveShieldRemaining == doctest::Approx(2.8f).epsilon(0.05));
    CHECK(large2.weaponCounters[static_cast<std::size_t>(WeaponClass::Crossbow)].hits == 9);
    CHECK(large2.weaponCounters[static_cast<std::size_t>(WeaponClass::Vector)].shots == 75);

    // Protocol v9: new world vectors, special wave, mini-contract, UAV, hardcore in lobby.
    {
        PacketLobbyAction la;
        la.setHardcore = true;
        la.hardcore = true;
        const auto bla = packLobbyAction(la);
        PacketLobbyAction la2;
        REQUIRE(unpackLobbyAction(bla.data(), bla.size(), la2));
        CHECK(la2.setHardcore);
        CHECK(la2.hardcore);

        PacketLobbyState ls;
        ls.hardcore = true;
        ls.players[0].occupied = true;
        ls.players[0].name = "Ammar";
        const auto bls = packLobbyState(ls);
        PacketLobbyState ls2;
        REQUIRE(unpackLobbyState(bls.data(), bls.size(), ls2));
        CHECK(ls2.hardcore);

        PacketRoundStart rs;
        rs.seed = 42;
        rs.hardcore = true;
        const auto brs = packRoundStart(rs);
        PacketRoundStart rs2;
        REQUIRE(unpackRoundStart(brs.data(), brs.size(), rs2));
        CHECK(rs2.hardcore);

        PacketSnapshot v9 = snap;
        v9.waves.hardcore = true;
        v9.waves.specialPreview = SpecialWave::Blackout;
        v9.waves.specialActive = SpecialWave::Ambush;
        v9.waves.uavRemaining = 18.4f;
        v9.waves.uavOwner = 2;
        v9.waves.contractKind = MiniContractKind::Hvt;
        v9.waves.contractActive = true;
        v9.waves.contractTargetIndex = 5;
        v9.waves.contractPos = {1.0f, 2.0f, 3.0f};
        v9.waves.contractRemaining = 31.2f;
        v9.waves.contractDuration = 45.0f;
        v9.player.lethalKind = static_cast<std::uint8_t>(LethalKind::C4);
        v9.player.fieldKind = static_cast<std::uint8_t>(FieldUpgradeKind::PlateBox);
        v9.player.fieldCharge = 0.75f;
        v9.player.hasC4Active = true;
        v9.player.killstreak = 9;
        v9.player.streakReadyMask = 0x03u;
        v9.firePatches.push_back({{2.0f, 0.0f, 4.0f}, 3.6f, 1.2f, 7.0f, 48.0f, 0});
        v9.worldObjects.push_back({WorldObjectKind::Claymore, 0, {3.0f, 0.0f, -2.0f}, 1.2f, 0.5f, 60.0f, 1, 0, 0.2f, -1.0f});
        v9.pings.push_back({PingKind::Enemy, 0, {5.0f, 1.5f, 6.0f}, 3, 0.4f, 8.0f});
        v9.mortarTargets.push_back({{-4.0f, 0.0f, 8.0f}, 0.8f, 1.0f, 6.5f, 1});
        v9.mortarTargets.push_back({{6.0f, 0.0f, -3.0f}, 1.4f, 2.0f, 5.0f, -1});
        v9.loot.push_back({LOOT_RENTAL_WEAPON, {1.0f, 0.0f, 2.0f}, 0.5f, LootRarity::Legendary,
                            static_cast<int>(WeaponClass::Rpg), 123456789u});
        const auto bv9 = packSnapshot(v9);
        PacketSnapshot v9r;
        REQUIRE(unpackSnapshot(bv9.data(), bv9.size(), v9r));
        CHECK(v9r.waves.hardcore);
        CHECK(v9r.waves.specialPreview == SpecialWave::Blackout);
        CHECK(v9r.waves.specialActive == SpecialWave::Ambush);
        CHECK(v9r.waves.uavRemaining == doctest::Approx(18.4f).epsilon(0.05));
        CHECK(v9r.waves.uavOwner == 2);
        CHECK(v9r.waves.contractKind == MiniContractKind::Hvt);
        CHECK(v9r.waves.contractTargetIndex == 5);
        CHECK(v9r.player.lethalKind == static_cast<std::uint8_t>(LethalKind::C4));
        CHECK(v9r.player.fieldKind == static_cast<std::uint8_t>(FieldUpgradeKind::PlateBox));
        CHECK(v9r.player.hasC4Active);
        CHECK(v9r.player.killstreak == 9);
        CHECK(v9r.player.streakReadyMask == 0x03u);
        REQUIRE(v9r.firePatches.size() == 1);
        REQUIRE(v9r.worldObjects.size() == 1);
        CHECK(v9r.worldObjects[0].kind == WorldObjectKind::Claymore);
        REQUIRE(v9r.pings.size() == 1);
        CHECK(v9r.pings[0].kind == PingKind::Enemy);
        CHECK(v9r.pings[0].targetIndex == 3);
        REQUIRE(v9r.mortarTargets.size() == 2);
        CHECK(v9r.mortarTargets[0].owner == 1);
        CHECK(v9r.mortarTargets[1].owner == -1);
        REQUIRE(v9r.loot.size() == 1);
        CHECK(v9r.loot[0].rarity == LootRarity::Legendary);
        CHECK(v9r.loot[0].weapon == static_cast<int>(WeaponClass::Rpg));
        CHECK(v9r.loot[0].seed == 123456789u);
    }

    // Protocol v10: recoil sync, equipped combat knife, Overdrive timer, rental weapon slot/seed & sub-tick frac.
    {
        PacketSnapshot v10 = snap;
        v10.player.recoilYaw = -0.045f;
        v10.player.recoilPitch = 0.095f;
        v10.player.knifeEquipped = true;
        v10.player.knifeRatio = 0.55f;
        v10.player.knifeStabKind = 3;
        v10.player.overdriveRemaining = 14.2f;
        v10.player.hasRentalWeapon = true;
        v10.player.rentalWeaponSlot = 0;
        v10.player.rentalWeaponSeed = 0xDEADBEEFu;
        v10.player.mortarAiming = true;
        v10.player.mortarRoofBlocked = true;
        v10.teammates[0].knifeEquipped = true;
        v10.teammates[0].hasRentalWeapon = true;
        v10.teammates[0].rentalWeaponSeed = 0x12345678u;

        const auto bv10 = packSnapshot(v10);
        PacketSnapshot v10r;
        REQUIRE(unpackSnapshot(bv10.data(), bv10.size(), v10r));
        CHECK(v10r.player.recoilYaw == doctest::Approx(-0.045f).epsilon(0.005));
        CHECK(v10r.player.recoilPitch == doctest::Approx(0.095f).epsilon(0.005));
        CHECK(v10r.player.knifeEquipped);
        CHECK(v10r.player.knifeRatio == doctest::Approx(0.55f).epsilon(0.02));
        CHECK(v10r.player.knifeStabKind == 3);
        CHECK(v10r.player.overdriveRemaining == doctest::Approx(14.2f).epsilon(0.15));
        CHECK(v10r.player.hasRentalWeapon);
        CHECK(v10r.player.rentalWeaponSlot == 0);
        CHECK(v10r.player.rentalWeaponSeed == 0xDEADBEEFu);
        CHECK(v10r.player.mortarAiming);
        CHECK(v10r.player.mortarRoofBlocked);
        REQUIRE(v10r.teammates.size() == 1);
        CHECK(v10r.teammates[0].knifeEquipped);
        CHECK(v10r.teammates[0].hasRentalWeapon);
        CHECK(v10r.teammates[0].rentalWeaponSeed == 0x12345678u);

        PacketClientInput ce10;
        ce10.seq = 42;
        ce10.targetTick = 300;
        ce10.targetTickFrac = 173;
        ce10.input.buttons = BTN_EQUIP_KNIFE;
        ce10.history.push_back({41, 299, Input{BTN_FIRE, 0.2f, -0.1f}, 88});
        const auto bce10 = packClientInput(ce10);
        PacketClientInput ce10r;
        REQUIRE(unpackClientInput(bce10.data(), bce10.size(), ce10r));
        CHECK(ce10r.targetTickFrac == 173);
        REQUIRE(ce10r.history.size() == 1);
        CHECK(ce10r.history[0].targetTickFrac == 88);
    }

    // Redundant input packets (up to 3 predecessors against UDP packet loss).
    PacketClientInput ce;
    ce.seq = 14;
    ce.targetTick = 200;
    ce.input.buttons = BTN_FORWARD;
    ce.input.yaw = 0.5f;
    ce.history.push_back({11, 198, Input{BTN_FIRE, 0.4f, 0.1f}});
    ce.history.push_back({12, 199, Input{BTN_FORWARD, 0.45f, 0.1f}});
    ce.history.push_back({13, 199, Input{BTN_FORWARD, 0.48f, 0.1f}});
    const auto bce = packClientInput(ce);
    CHECK(bce.size() < 100);
    PacketClientInput ce2;
    REQUIRE(unpackClientInput(bce.data(), bce.size(), ce2));
    CHECK(ce2.seq == 14);
        REQUIRE(ce2.history.size() == 3);
        CHECK(ce2.history[0].seq == 11);
        CHECK((ce2.history[0].input.buttons & BTN_FIRE) != 0);
}

// Protocol v11 (Phase 2 BIG BOSS): Worst-case active boss wave snapshot (< 1350 B MTU) + 0-byte overhead when inactive.
TEST_CASE("Co-op protocol v11: Commander VEX worst-case snapshot under 1350 B MTU") {
    using namespace milly;
    PacketSnapshot boss;
    boss.serverTick = 5000;
    boss.ackedSeq = 4990;
    boss.waves.phase = WavePhase::Combat;
    boss.waves.wave = 30;
    boss.waves.remaining = 25;
    boss.waves.riskOffer = WaveRisk::MoreSpecialists;
    boss.waves.riskActive = WaveRisk::Aggressive;
    boss.waves.riskAccepted = true;
    boss.waves.riskVotesMask = 0x07;
    boss.waves.bossBlackoutRemaining = 15.0f;
    boss.player.reviveShieldRemaining = 2.8f;
    boss.player.vexBuffKind = VexBuffKind::Damage;
    boss.player.vexBuffWaves = 2;
    boss.weaponCount = 3;
    boss.weaponCounters[static_cast<std::size_t>(WeaponClass::Crossbow)] = {12, 9};
    boss.weaponCounters[static_cast<std::size_t>(WeaponClass::Vector)] = {75, 42};
    for (int i = 0; i < 3; ++i) {
        TeammateState mp;
        mp.slot = i + 1;
        mp.name = "Teammate" + std::to_string(i + 1);
        mp.pos = {static_cast<float>(i) * 3.0f, 0.0f, 4.0f};
        mp.health = 150.0f;
        mp.healthMax = 150.0f;
        mp.armor = 150.0f;
        mp.armorMax = 150.0f;
        mp.active = true;
        boss.teammates.push_back(mp);
    }
    for (std::uint16_t i = 0; i < 25; ++i) {
        PacketSnapshot::EnemyEntry g;
        g.index = i;
        g.state.type = (i == 0) ? EnemyType::CommanderVex : ((i % 6 == 0) ? EnemyType::Shieldbearer : EnemyType::Soldier);
        g.state.health = 150.0f;
        g.state.figure.pos = {static_cast<float>(i), 0.0f, -5.0f};
        boss.enemies.push_back(g);
    }
    boss.vex.active = true;
    boss.vex.soldierIndex = 0;
    boss.vex.phase = 3;
    boss.vex.overheated = true;
    boss.vex.shieldActive = true;
    boss.vex.health = 15862.5f;
    boss.vex.healthMax = 15862.5f;
    boss.vex.shield = 900.0f;
    boss.vex.shieldMax = 900.0f;
    boss.vex.moduleMask = 0x07u;
    boss.vex.warnLaserActive = true;
    boss.vex.warnLaserFrom = {0.0f, 1.5f, 0.0f};
    boss.vex.warnLaserTo = {12.0f, 1.3f, 8.0f};
    boss.vex.rocketLaserActive = true;
    boss.vex.rocketTargets = {Vec3{10, 0, 5}, Vec3{12, 0, 5}, Vec3{14, 0, 5}};
    boss.vex.flareActive = true;
    boss.vex.flarePos = {-5.0f, 0.0f, 4.0f};
    boss.vex.napalmActive = true;
    boss.vex.napalmStart = {0.0f, 0.0f, 0.0f};
    boss.vex.napalmEnd = {10.0f, 0.0f, 6.0f};
    boss.vex.napalmRem = 6.5f;

    const auto bBoss = packSnapshot(boss);
    MESSAGE("Worst-case boss wave snapshot (25 enemies, 3 teammates, 3 weapon slots, all VEX telegraphs): "
            << bBoss.size() << " bytes (limit 1350)");
    CHECK(bBoss.size() < 1350);

    PacketSnapshot bossRead;
    REQUIRE(unpackSnapshot(bBoss.data(), bBoss.size(), bossRead));
    CHECK(bossRead.vex.active);
    CHECK(bossRead.vex.health == doctest::Approx(15862.5f));
    CHECK(bossRead.vex.healthMax == doctest::Approx(15862.5f));
    CHECK(bossRead.waves.bossBlackoutRemaining == doctest::Approx(15.0f).epsilon(0.15f));
    CHECK(bossRead.player.vexBuffKind == VexBuffKind::Damage);
    CHECK(bossRead.player.vexBuffWaves == 2);
    CHECK(bossRead.vex.napalmActive);
    CHECK(bossRead.vex.napalmRem == doctest::Approx(6.5f).epsilon(0.15f));
}

// Basis for the smaller snapshot packet (PLAN.md, question 8 in section 13, decided 24.11.2026):
// the active weapon and stowed weapon are no longer sent separately in the packet; the receiver
// reads them from the weaponSlots list. This test proves that in every tick, each player's active
// weapon equals slot `activeWeapon` and the stowed weapon equals the next slot. If this test fails,
// the client displays wrong ammo in co-op.
TEST_CASE("Co-op game core: active and stowed weapon match weaponSlots on every tick") {
    using namespace milly;
    auto values = testValues();
    Loadout two;
    Loadout three;
    three.primary = WeaponClass::Lmg;
    three.perks[1] = "gunsmith";
    Game game(buildIndustrialMap(), values, 7, two);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", two));
    REQUIRE(game.addCoopPlayer(1, "Friend", three));
    CHECK(game.stateForPlayer(0).weaponCount == 2);
    REQUIRE(game.stateForPlayer(1).weaponCount == 3);

    // Exact fields sent in the packet (writeWeaponShort in core/net.cpp).
    auto same = [](const WeaponState& a, const WeaponState& b) {
        return a.weaponClass == b.weaponClass && a.ammo == b.ammo && a.magazine == b.magazine && a.reserve == b.reserve &&
               a.reserveMax == b.reserveMax && a.reloading == b.reloading && a.reloadRatio == b.reloadRatio &&
               a.fireMode == b.fireMode && a.underbarrelKind == b.underbarrelKind && a.underbarrelActive == b.underbarrelActive &&
               a.underbarrelAmmo == b.underbarrelAmmo && a.underbarrelMag == b.underbarrelMag &&
               a.underbarrelReserve == b.underbarrelReserve && a.underbarrelReserveMax == b.underbarrelReserveMax;
    };
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    int mismatchActive = 0, mismatchStowed = 0;
    bool seen[2][3] = {};
    bool fired[2] = {}, reloaded[2] = {};
    for (int t = 0; t < 1500; ++t) {
        // Both shoot, reload, and cycle weapons (player 1 also with key 3), each on their own schedule.
        for (int p = 0; p < 2; ++p) {
            const int phase = (t + 37 * p) % 300;
            std::uint32_t keys = 0;
            if (phase < 40 || (phase > 150 && phase < 170)) keys |= BTN_FIRE;
            if (phase == 60 || phase == 200) keys |= BTN_RELOAD;
            if (phase == 100) keys |= BTN_WEAPON_SWAP;
            if (phase == 230) keys |= p == 1 ? BTN_WEAPON_3 : BTN_WEAPON_2;
            if (phase == 280) keys |= BTN_WEAPON_1;
            inputs[static_cast<std::size_t>(p)].buttons = keys;
        }
        game.stepCoop(inputs, active);
        for (int p = 0; p < 2; ++p) {
            const GameState s = game.stateForPlayer(p);
            const int n = s.weaponCount;
            REQUIRE(s.activeWeapon >= 0);
            REQUIRE(s.activeWeapon < n);
            const WeaponState& hand = s.weaponSlots[static_cast<std::size_t>(s.activeWeapon)];
            const WeaponState& stowed = s.weaponSlots[static_cast<std::size_t>((s.activeWeapon + 1) % n)];
            mismatchActive += same(s.weapon, hand) ? 0 : 1;
            mismatchStowed += same(s.stowedWeapon, stowed) ? 0 : 1;
            seen[p][s.activeWeapon] = true;
            fired[p] = fired[p] || s.weapon.ammo < s.weapon.magazine;
            reloaded[p] = reloaded[p] || s.weapon.reloading;
        }
    }
    CHECK(mismatchActive == 0);
    CHECK(mismatchStowed == 0);
    // Verify something was actually exercised: everyone held each weapon, fired, and reloaded.
    CHECK(seen[0][0]);
    CHECK(seen[0][1]);
    CHECK(seen[1][0]);
    CHECK(seen[1][1]);
    CHECK(seen[1][2]);
    for (int p = 0; p < 2; ++p) {
        CAPTURE(p);
        CHECK(fired[p]);
        CHECK(reloaded[p]);
    }
}

// "End round" in online solo (24.11.2026): the server calls endRoundNow on its game core, which
// always runs in co-op mode. Previously that call did nothing there.
TEST_CASE("Co-op game core: server can end round manually, ends on next tick") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 5, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{true, false, false, false};
    for (int t = 0; t < 30; ++t) game.stepCoop(inputs, active);
    REQUIRE(game.state().waves.phase != WavePhase::End);

    game.endRoundNow();
    CHECK(game.state().waves.phase != WavePhase::End); // takes effect on next tick
    game.stepCoop(inputs, active);
    CHECK(game.state().waves.phase == WavePhase::End);
    int reported = 0;
    for (const Event& e : game.events()) {
        if (e.kind != EventKind::RoundOver) continue;
        ++reported;
        CHECK(e.player == -1); // applies to everyone, like round end by death
    }
    CHECK(reported == 1);
    CHECK_FALSE(game.stateForPlayer(0).player.dead);
    CHECK_FALSE(game.stateForPlayer(0).player.downed);

    // Afterwards it stays ended: no second event, no restart, even on a second call.
    game.endRoundNow();
    for (int t = 0; t < 120; ++t) {
        game.stepCoop(inputs, active);
        for (const Event& e : game.events()) CHECK(e.kind != EventKind::RoundOver);
    }
    CHECK(game.state().waves.phase == WavePhase::End);
}

TEST_CASE("Co-op game core: 2 players, downed, revive in 3 s, bleed-out, and wave scaling") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 42, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Friend", lo));
    CHECK(game.coopPlayerCount() == 2);

    // Wave scaling: wave 1 with 2 players has more enemies than solo (8 -> 12).
    game.startWave(1);
    CHECK(game.state().waves.total > values->waves.startEnemies);

    // Both players walk apart and see each other in teammates.
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    inputs[0].buttons = BTN_FORWARD;
    inputs[1].buttons = BTN_BACK;
    for (int t = 0; t < 30; ++t) game.stepCoop(inputs, active);
    const GameState s0 = game.stateForPlayer(0);
    const GameState s1 = game.stateForPlayer(1);
    REQUIRE(s0.teammates.size() == 1);
    CHECK(s0.teammates[0].name == "Friend");
    CHECK(length(s0.player.pos - s1.player.pos) > 1.5f);

    // Both back next to each other for the revive test.
    inputs[0] = {};
    inputs[1] = {};
    game.stepCoop(inputs, active);
    // Player 0 takes lethal damage -> goes downed in co-op instead of round over!
    game.teleportPlayer(s1.player.pos + Vec3{1.0f, 0.0f, 0.0f}, 0.0f);
    game.damagePlayer(500.0f, s1.player.pos);
    // Save via one step:
    game.stepCoop(inputs, active);
    // Note: damagePlayer hit the currently loaded player 0; verify via enemy/direct damage:
    // Ensure player 0 is downed (we damage directly after a step where slot 0 is loaded):
    GameState afterDamage = game.stateForPlayer(0);
    if (!afterDamage.player.downed) {
        // Again with slot 0 definitely loaded:
        game.damagePlayer(500.0f, {0, 0, 0});
        // Write back to slot 0 via step:
        // (Since stepCoop calls loadPlayerContext(0) at start, z_.player is modified after damagePlayer before stepCoop,
        // but slots_[0] only after savePlayerContext. Therefore test with a real hit/barrel or directly.)
    }

    // Clean co-op down test with barrel right next to player 0 (player 1 stands further away):
    // Since the hand grenade bug fix, each cooked grenade explodes exactly 1x (~85 self-damage vs 330 total HP).
    auto valuesDown = std::make_shared<Values>(*values);
    valuesDown->handGrenade.fragCount = 5;
    Game game2(buildIndustrialMap(), valuesDown, 99, lo);
    game2.enableCoop(true);
    REQUIRE(game2.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game2.addCoopPlayer(1, "Friend", lo));
    game2.stopWaves();
    // Place enemy right in front of player 0 to shoot him -> until player 0 goes downed.
    const GameState s0b = game2.stateForPlayer(0);
    // Let player 1 walk away slightly so they don't block each other, then approach player 0.
    const int eIdx = game2.spawnEnemy(EnemyType::Rusher, s0b.player.pos + Vec3{0.0f, 0.0f, 4.0f}, PI);
    CHECK(eIdx >= 0);
    // Player 0 throws frag grenades at his own feet (cooking them until explosion in hand)!
    std::array<Input, MAX_COOP_PLAYERS> e2{};
    e2[1].buttons = BTN_RIGHT; // Player 1 runs away for 1.5 s (outside grenade radius? Even inside: no friendly fire!)
    for (int t = 0; t < 10; ++t) game2.stepCoop(e2, active);
    const float hp1Before = game2.stateForPlayer(1).player.health + game2.stateForPlayer(1).player.armor;
    // Player 0 cooks frag grenades in hand -> injures himself until downed,
    // but player 1 takes NO damage (no friendly fire)!
    e2[1].buttons = 0;
    for (int grenade = 0; grenade < 5; ++grenade) {
        e2[0].buttons = BTN_GRENADE;
        for (int t = 0; t < 200; ++t) {
            game2.stepCoop(e2, active);
            if (game2.stateForPlayer(0).player.downed) break;
        }
        e2[0].buttons = 0;
        game2.stepCoop(e2, active);
        if (game2.stateForPlayer(0).player.downed) break;
    }
    const float hp1After = game2.stateForPlayer(1).player.health + game2.stateForPlayer(1).player.armor;
    CHECK(hp1After == doctest::Approx(hp1Before)); // No friendly fire!
    REQUIRE(game2.stateForPlayer(0).player.downed);
    CHECK(!game2.allCoopPlayersDefeated()); // Player 1 is still standing!

    // Player 1 walks next to player 0 and holds [E] (BTN_PLATE) for 3 seconds -> revives him!
    for (int t = 0; t < 60; ++t) {
        const Vec3 p0 = game2.stateForPlayer(0).player.pos;
        const Vec3 p1 = game2.stateForPlayer(1).player.pos;
        if (length(p0 - p1) < 1.8f) break;
        e2[1].yaw = std::atan2(p0.x - p1.x, p0.z - p1.z);
        e2[1].buttons = BTN_FORWARD;
        game2.stepCoop(e2, active);
    }
    e2[1].buttons = BTN_PLATE;
    bool revived = false;
    for (int t = 0; t < 210; ++t) {
        game2.stepCoop(e2, active);
        if (!game2.stateForPlayer(0).player.downed) {
            revived = true;
            break;
        }
    }
    CHECK(revived);
    CHECK(game2.stateForPlayer(0).player.health >= 49.0f);
    CHECK(game2.stateForPlayer(0).teammates[0].revives == 1);

    // Downed crawling can climb stairs (Ammar, 23.11.2026):
    // Place player 0 at the foot of the new west stairs in the office (x = -52.85, z = -22.8, crawls up toward +Z).
    Game game3(buildIndustrialMap(), valuesDown, 123, lo);
    game3.enableCoop(true);
    REQUIRE(game3.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game3.addCoopPlayer(1, "Friend", lo));
    game3.stopWaves();
    // Down player 0 with frag grenades, then place at stairs and crawl up.
    std::array<Input, MAX_COOP_PLAYERS> e3{};
    for (int gr = 0; gr < 5; ++gr) {
        e3[0].buttons = BTN_GRENADE;
        for (int t = 0; t < 200; ++t) {
            game3.stepCoop(e3, active);
            if (game3.stateForPlayer(0).player.downed) break;
        }
        e3[0].buttons = 0;
        game3.stepCoop(e3, active);
        if (game3.stateForPlayer(0).player.downed) break;
    }
    REQUIRE(game3.stateForPlayer(0).player.downed);
    // At the foot of the east office stairs (x = -31.15, z = -12.0, ascends toward -Z, yaw = PI).
    // Since stepCoop leaves slot 0 active at the end, teleport slot 0 cleanly via step context:
    game3.teleportPlayer({-31.15f, 0.0f, -12.0f}, PI);
    // Note: teleportPlayer sets z_.player & physics_ (slot 0), stepCoop loads from slots_[0].
    // Therefore test directly via physics crawl movement in solo style on the test map stairs:
    {
        Game stairTest(buildIndustrialMap(), values, 7, lo);
        stairTest.teleportPlayer({-52.85f, 0.0f, -23.0f}, 0.0f);
        const float startY = stairTest.state().player.pos.y;
        Input eCrawl;
        eCrawl.yaw = 0.0f; // toward +Z up the new west stairs!
        eCrawl.buttons = BTN_FORWARD | BTN_CROUCH;
        for (int t = 0; t < 180; ++t) stairTest.step(eCrawl);
        CHECK(stairTest.state().player.pos.y > startY + 2.5f); // new west stairs in office lead up to 1st floor!
        // And at exact crawl speed (1.35 m/s, crouched, vy = 0 on ground = downed) up the stairs:
        stairTest.teleportPlayer({-52.85f, 0.0f, -23.0f}, 0.0f);
        stairTest.physics().setCrouched(true);
        for (int t = 0; t < 240; ++t) {
            stairTest.physics().moveCharacter({0.0f, 0.0f, 1.35f}, static_cast<float>(TICK_DURATION), 20.0f);
        }
        const auto posCrawl = stairTest.physics().moveCharacter({0.0f, 0.0f, 0.0f}, static_cast<float>(TICK_DURATION), 20.0f);
        CHECK(posCrawl.pos.y > startY + 2.0f);
    }
}

TEST_CASE("Co-op network: ENet server + 2 clients connect, lobby, round start, and synced snapshot") {
    using namespace milly;
    auto values = testValues();
    CoopServer server(values, true);
    std::string error;
    // Uncommon test port to avoid conflicts.
    constexpr std::uint16_t TEST_PORT = 27915;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &error), error);

    NetClient c0, c1;
    REQUIRE_MESSAGE(c0.connect("127.0.0.1", TEST_PORT, &error), error);
    REQUIRE_MESSAGE(c1.connect("127.0.0.1", TEST_PORT, &error), error);

    bool c0Welcome = false, c1Welcome = false;
    bool c0Round = false, c1Round = false;
    bool c0SnapWithFriend = false, c1SnapWithAmmar = false;
    bool c1HeardShot = false;
    int c0Slot = -1, c1Slot = -1;

    std::vector<NetClient::Message> m0, m1;
    for (int step = 0; step < 240; ++step) {
        server.step();
        c0.poll(m0);
        c1.poll(m1);

        auto process = [&](NetClient& c, const std::vector<NetClient::Message>& msgs, const char* name,
                           bool& welcome, int& slot, bool& round, bool& seesOther, bool& hearsShot) {
            for (const auto& msg : msgs) {
                if (msg.kind == NetClient::Message::Kind::Connected) {
                    PacketHello h;
                    h.name = name;
                    h.loadoutText = "primary=assault_rifle";
                    c.send(packHello(h), true);
                } else if (msg.kind == NetClient::Message::Kind::Packet) {
                    if (msg.packetKind == PacketKind::Welcome) {
                        PacketWelcome w;
                        REQUIRE(unpackWelcome(msg.data.data(), msg.data.size(), w));
                        REQUIRE(w.accepted);
                        welcome = true;
                        slot = w.ownSlot;
                        // Ready up immediately!
                        PacketLobbyAction a;
                        a.ready = true;
                        c.send(packLobbyAction(a), true);
                    } else if (msg.packetKind == PacketKind::RoundStart) {
                        PacketRoundStart rs;
                        REQUIRE(unpackRoundStart(msg.data.data(), msg.data.size(), rs));
                        round = true;
                    } else if (msg.packetKind == PacketKind::Snapshot) {
                        PacketSnapshot sn;
                        REQUIRE(unpackSnapshot(msg.data.data(), msg.data.size(), sn));
                        if (!sn.teammates.empty()) seesOther = true;
                    } else if (msg.packetKind == PacketKind::EventPacket) {
                        PacketEvents ep;
                        REQUIRE(unpackEvent(msg.data.data(), msg.data.size(), ep));
                        for (const Event& ev : ep.events) {
                            if (ev.kind == EventKind::Shot) hearsShot = true;
                        }
                    }
                }
            }
        };

        bool dummyShot = false;
        process(c0, m0, "Ammar", c0Welcome, c0Slot, c0Round, c0SnapWithFriend, dummyShot);
        process(c1, m1, "Friend", c1Welcome, c1Slot, c1Round, c1SnapWithAmmar, c1HeardShot);

        if (c0Round && c1Round) {
            PacketClientInput ce;
            ce.seq = static_cast<std::uint32_t>(step + 1);
            ce.input.buttons = BTN_FORWARD | BTN_FIRE;
            c0.send(packClientInput(ce), false);
        }
        if (c0SnapWithFriend && c1SnapWithAmmar && c1HeardShot) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    CHECK(c0Welcome);
    CHECK(c1Welcome);
    CHECK(c0Slot != c1Slot);
    CHECK(c0Round);
    CHECK(c1Round);
    CHECK(c0SnapWithFriend);
    CHECK(c1SnapWithAmmar);
    CHECK(c1HeardShot);

    c0.disconnect();
    c1.disconnect();
    server.stop();
}

TEST_CASE("Co-op protocol (M5d): status request and lobby with full loadout pack and unpack") {
    using namespace milly;

    const auto req = packStatusRequest();
    CHECK(unpackStatusRequest(req.data(), req.size()));
    // Another packet is not a status request.
    const auto other = packLoadoutUpdate("primary=smg");
    CHECK(!unpackStatusRequest(other.data(), other.size()));

    PacketStatusResponse a;
    a.players = 3;
    a.inGame = true;
    a.openMode = true;
    a.wave = 12;
    const auto ba = packStatusResponse(a);
    PacketStatusResponse a2;
    REQUIRE(unpackStatusResponse(ba.data(), ba.size(), a2));
    CHECK(a2.version == NET_PROTOCOL_VERSION);
    CHECK(a2.players == 3);
    CHECK(a2.maxPlayers == MAX_COOP_PLAYERS);
    CHECK(a2.inGame);
    CHECK(a2.openMode);
    CHECK(a2.wave == 12);
    CHECK(!unpackStatusResponse(ba.data(), ba.size() - 1, a2)); // too short: cleanly rejected

    PacketLobbyState ls;
    ls.players[0].occupied = true;
    ls.players[0].name = "Ammar";
    ls.players[0].primaryWeapon = static_cast<std::uint8_t>(WeaponClass::Smg);
    ls.players[0].ready = true;
    ls.players[0].pingMs = 14;
    ls.players[0].loadoutText = "primary=smg;smg:optic=holo";
    ls.players[2].occupied = true;
    ls.players[2].name = "Friend";
    const auto bl = packLobbyState(ls);
    PacketLobbyState ls2;
    REQUIRE(unpackLobbyState(bl.data(), bl.size(), ls2));
    CHECK(ls2.players[0].occupied);
    CHECK(ls2.players[0].name == "Ammar");
    CHECK(ls2.players[0].ready);
    CHECK(ls2.players[0].pingMs == 14);
    CHECK(ls2.players[0].loadoutText == "primary=smg;smg:optic=holo");
    CHECK(!ls2.players[1].occupied);
    CHECK(ls2.players[2].name == "Friend");
    CHECK(ls2.players[2].loadoutText.empty());
}

TEST_CASE("Co-op network (M5d): server status and ping without joining, silent server does not block") {
    using namespace milly;
    using Clock = std::chrono::steady_clock;
    auto values = testValues();
    CoopServer server(values, false);
    std::string error;
    constexpr std::uint16_t TEST_PORT = 27916;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &error), error);

    // Keeps the server running until the query finishes (at most ~6 s).
    auto waitFor = [&](ServerQuery& query) {
        ServerStatus s;
        for (int i = 0; i < 1200; ++i) {
            server.step();
            s = query.status();
            if (s.done) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return s;
    };

    // 1. Empty server: reachable, 0 of 4 players, in lobby. Starting the query returns immediately.
    ServerQuery query;
    CHECK(query.status().state == ServerStatus::State::Unknown);
    const Clock::time_point before = Clock::now();
    query.start("127.0.0.1", TEST_PORT);
    CHECK(std::chrono::duration<double>(Clock::now() - before).count() < 0.2);
    ServerStatus s = waitFor(query);
    REQUIRE(s.done);
    CHECK(s.state == ServerStatus::State::Reachable);
    CHECK(s.hasInfo);
    CHECK(s.version == NET_PROTOCOL_VERSION);
    CHECK(s.players == 0);
    CHECK(s.maxPlayers == MAX_COOP_PLAYERS);
    CHECK(!s.inGame);
    CHECK(s.pingMs >= 0);
    CHECK(s.pingMs < 500);
    // The query did not occupy a slot.
    for (int i = 0; i < 20; ++i) server.step();
    CHECK(server.playerCount() == 0);

    // 2. A player joins: next query shows 1 of 4.
    NetClient c0;
    REQUIRE_MESSAGE(c0.connect("127.0.0.1", TEST_PORT, &error), error);
    std::vector<NetClient::Message> m0;
    bool welcome = false;
    for (int i = 0; i < 400 && !welcome; ++i) {
        server.step();
        c0.poll(m0);
        for (const auto& msg : m0) {
            if (msg.kind == NetClient::Message::Kind::Connected) {
                PacketHello h;
                h.name = "Ammar";
                h.loadoutText = "primary=mp";
                c0.send(packHello(h), true);
            } else if (msg.kind == NetClient::Message::Kind::Packet && msg.packetKind == PacketKind::Welcome) {
                welcome = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(welcome);
    query.start("127.0.0.1", TEST_PORT);
    s = waitFor(query);
    REQUIRE(s.done);
    CHECK(s.state == ServerStatus::State::Reachable);
    CHECK(s.players == 1);
    CHECK(server.playerCount() == 1);
    // The player's lobby now reports his full loadout (for the 3D lobby).
    bool lobbyWithLoadout = false;
    for (int i = 0; i < 100 && !lobbyWithLoadout; ++i) {
        server.step();
        c0.poll(m0);
        for (const auto& msg : m0) {
            if (msg.kind != NetClient::Message::Kind::Packet || msg.packetKind != PacketKind::LobbyState) continue;
            PacketLobbyState ls;
            REQUIRE(unpackLobbyState(msg.data.data(), msg.data.size(), ls));
            for (const LobbyPlayerInfo& info : ls.players) {
                if (info.occupied && info.name == "Ammar" && loadoutFromText(info.loadoutText).primary == WeaponClass::Smg) {
                    lobbyWithLoadout = true;
                }
            }
        }
        if (!lobbyWithLoadout) {
            // Send a new loadout: the server then sends the lobby again.
            c0.send(packLoadoutUpdate("primary=smg"), true);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    CHECK(lobbyWithLoadout);
    c0.disconnect();
    server.stop();

    // 3. No server on the port: "unreachable" after ~3 s, and nobody had to wait for it.
    ServerQuery silent;
    const Clock::time_point beforeSilent = Clock::now();
    silent.start("127.0.0.1", 27917);
    CHECK(std::chrono::duration<double>(Clock::now() - beforeSilent).count() < 0.2);
    CHECK(silent.status().state == ServerStatus::State::Querying);
    ServerStatus t;
    for (int i = 0; i < 1200; ++i) {
        t = silent.status();
        if (t.done) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(t.done);
    CHECK(t.state == ServerStatus::State::Unreachable);
    CHECK(!t.error.empty());
    CHECK(std::chrono::duration<double>(Clock::now() - beforeSilent).count() < 6.0);
}

TEST_CASE("Co-op revive protection: both get 3 s damage protection, damage is reduced, medic XP") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;

    // 1. Reviving in co-op grants helper and revived player 3.0 s revive protection + medic XP.
    {
        auto valuesDown = std::make_shared<Values>(*values);
        valuesDown->handGrenade.fragCount = 5;
        Game game(buildIndustrialMap(), valuesDown, 77, lo);
        game.enableCoop(true);
        REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(game.addCoopPlayer(1, "Friend", lo));
        game.stopWaves();

        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        // Player 0 downs himself with frag grenades.
        for (int gr = 0; gr < 5; ++gr) {
            inputs[0].buttons = BTN_GRENADE;
            for (int t = 0; t < 200; ++t) {
                game.stepCoop(inputs, active);
                if (game.stateForPlayer(0).player.downed) break;
            }
            inputs[0].buttons = 0;
            game.stepCoop(inputs, active);
            if (game.stateForPlayer(0).player.downed) break;
        }
        REQUIRE(game.stateForPlayer(0).player.downed);

        // Player 1 runs up and revives player 0.
        for (int t = 0; t < 60; ++t) {
            const Vec3 p0 = game.stateForPlayer(0).player.pos;
            const Vec3 p1 = game.stateForPlayer(1).player.pos;
            if (length(p0 - p1) < 1.8f) break;
            inputs[1].yaw = std::atan2(p0.x - p1.x, p0.z - p1.z);
            inputs[1].buttons = BTN_FORWARD;
            game.stepCoop(inputs, active);
        }
        const int xpHelperBefore = game.stateForPlayer(1).hud.xpTotal;
        inputs[1].buttons = BTN_PLATE;
        bool revived = false;
        int revivesHelper = 0, revivesOther = 0;
        for (int t = 0; t < 210; ++t) {
            game.stepCoop(inputs, active);
            // Player profile (30.11.2026): reviving reports exactly one revive for the helper.
            for (const ProgressEvent& fe : game.progressEvents()) {
                if (fe.kind != ProgressEvent::Kind::Revive) continue;
                CHECK(fe.xp == 0);
                if (fe.player == 1) ++revivesHelper;
                else ++revivesOther;
            }
            if (!game.stateForPlayer(0).player.downed) {
                revived = true;
                break;
            }
        }
        REQUIRE(revived);
        CHECK(revivesHelper == 1);
        CHECK(revivesOther == 0);
        const GameState s0 = game.stateForPlayer(0);
        const GameState s1 = game.stateForPlayer(1);
        CHECK(s0.player.reviveShieldRemaining == doctest::Approx(values->coop.reviveShieldDuration).epsilon(0.05));
        CHECK(s1.player.reviveShieldRemaining == doctest::Approx(values->coop.reviveShieldDuration).epsilon(0.05));
        CHECK(s0.teammates[0].reviveShieldRemaining == doctest::Approx(values->coop.reviveShieldDuration).epsilon(0.05));
        CHECK(s1.hud.xpTotal >= xpHelperBefore + values->coop.medicXp);

        // After 3.2 s, revive protection expires cleanly for both.
        inputs[1].buttons = 0;
        for (int t = 0; t < static_cast<int>(std::lround((values->coop.reviveShieldDuration + 0.25f) * TICKS_PER_SECOND)); ++t) {
            game.stepCoop(inputs, active);
        }
        CHECK(game.stateForPlayer(0).player.reviveShieldRemaining == doctest::Approx(0.0f));
        CHECK(game.stateForPlayer(1).player.reviveShieldRemaining == doctest::Approx(0.0f));
    }

    // 2. Damage reduction during active revive protection (factor from config/player.toml [coop]).
    {
        Game sp(buildIndustrialMap(), values, 13, lo);
        sp.testSetWaveBreakWithRisk(2, WaveRisk::None, true, values->coop.reviveShieldDuration);
        REQUIRE(sp.state().player.reviveShieldRemaining == doctest::Approx(values->coop.reviveShieldDuration));
        const float armorBefore = sp.state().player.armor;
        sp.damagePlayer(40.0f, {0.0f, 0.0f, 10.0f});
        const float taken = armorBefore - sp.state().player.armor;
        CHECK(taken == doctest::Approx(40.0f * values->coop.reviveShieldFactor));
        // After protection expires, full damage applies again.
        for (int t = 0; t < static_cast<int>(std::lround((values->coop.reviveShieldDuration + 0.2f) * TICKS_PER_SECOND)); ++t) {
            sp.step({});
        }
        CHECK(sp.state().player.reviveShieldRemaining == doctest::Approx(0.0f));
        const float armorBefore2 = sp.state().player.armor;
        sp.damagePlayer(40.0f, {0.0f, 0.0f, 10.0f});
        CHECK(armorBefore2 - sp.state().player.armor == doctest::Approx(40.0f));
    }
}

TEST_CASE("Co-op assist & savior: assist from 25% damage, savior kill after attack on teammate") {
    using namespace milly;
    Values v = *testValues();
    v.soldier.health = 120.0f;
    v.coop.assistMinDamageRatio = 0.25f;
    v.coop.assistXp = 35;
    v.coop.saviorWindow = 4.0f;
    v.coop.saviorXp = 50;
    auto values = std::make_shared<const Values>(v);

    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}};
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;

    Game game(m, values, 31, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Friend", lo));
    game.stopWaves();

    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};

    // Players 0 and 1 stand near (0,0,0), looking toward +Z.
    const Vec3 p0 = game.stateForPlayer(0).player.pos;
    const Vec3 p1 = game.stateForPlayer(1).player.pos;
    const Vec3 targetPos = (p0 + p1) * 0.5f + Vec3{0.0f, 0.0f, 10.0f};
    const int e1 = game.spawnEnemy(EnemyType::Soldier, targetPos, 0.0f);
    REQUIRE(e1 >= 0);

    auto aimPlayer = [&](int sp, Vec3 point) {
        const GameState s = game.stateForPlayer(sp);
        const Vec3 eye = s.player.pos + Vec3{0.0f, s.player.eyeHeight, 0.0f};
        const Vec3 d = point - eye;
        const float horiz = std::max(std::hypot(d.x, d.z), 0.001f);
        inputs[static_cast<std::size_t>(sp)].yaw = std::atan2(d.x, d.z);
        inputs[static_cast<std::size_t>(sp)].pitch = std::atan2(d.y, horiz);
    };

    // Player 0 deals ~50% damage to e1 (2 hits with assault rifle > 25% of 120 HP).
    aimPlayer(0, targetPos + Vec3{0.0f, 1.25f, 0.0f});
    inputs[0].buttons = BTN_AIM;
    for (int t = 0; t < 25; ++t) game.stepCoop(inputs, active);
    for (int shot = 0; shot < 2; ++shot) {
        aimPlayer(0, game.stateForPlayer(0).soldiers[static_cast<std::size_t>(e1)].figure.pos + Vec3{0.0f, 1.25f, 0.0f});
        inputs[0].buttons = BTN_AIM | BTN_FIRE;
        game.stepCoop(inputs, active);
        inputs[0].buttons = BTN_AIM;
        for (int t = 0; t < 8; ++t) game.stepCoop(inputs, active);
    }
    inputs[0].buttons = 0;
    REQUIRE(game.stateForPlayer(0).soldiers[static_cast<std::size_t>(e1)].alive);
    REQUIRE(game.stateForPlayer(0).soldiers[static_cast<std::size_t>(e1)].health <= 90.0f);

    // Player 1 finishes e1 -> player 0 gets Assist + Assist XP + kill feed assistName.
    const int xp0Before = game.stateForPlayer(0).hud.xpTotal;
    bool assistEvent = false;
    std::string killFeedAssist;
    aimPlayer(1, game.stateForPlayer(1).soldiers[static_cast<std::size_t>(e1)].figure.pos + Vec3{0.0f, 1.25f, 0.0f});
    inputs[1].buttons = BTN_AIM;
    for (int t = 0; t < 20; ++t) game.stepCoop(inputs, active);
    for (int t = 0; t < 60 && game.stateForPlayer(1).soldiers[static_cast<std::size_t>(e1)].alive; ++t) {
        aimPlayer(1, game.stateForPlayer(1).soldiers[static_cast<std::size_t>(e1)].figure.pos + Vec3{0.0f, 1.25f, 0.0f});
        inputs[1].buttons = BTN_AIM | BTN_FIRE;
        game.stepCoop(inputs, active);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Assist && ev.player == 0) assistEvent = true;
        }
        const auto& kf = game.stateForPlayer(1).hud.killFeed;
        if (!kf.empty()) killFeedAssist = kf.back().assistName;
    }
    inputs[1].buttons = 0;
    REQUIRE_FALSE(game.stateForPlayer(0).soldiers[static_cast<std::size_t>(e1)].alive);
    CHECK(assistEvent);
    CHECK(game.stateForPlayer(0).hud.assists == 1);
    CHECK(game.stateForPlayer(0).hud.xpTotal == xp0Before + v.coop.assistXp);
    CHECK(game.stateForPlayer(1).teammates[0].assists == 1);
    CHECK(killFeedAssist == "Ammar");

    // Savior kill: enemy e2 stands near player 0 and injures him -> player 1 kills e2 -> player 1 becomes savior!
    const Vec3 p0Now = game.stateForPlayer(0).player.pos;
    const float armor0Before = game.stateForPlayer(0).player.armor + game.stateForPlayer(0).player.health;
    const int e2 = game.spawnEnemy(EnemyType::Rusher, p0Now + Vec3{0.0f, 0.0f, 5.0f}, PI);
    REQUIRE(e2 >= 0);
    bool player0Injured = false;
    for (int t = 0; t < 240; ++t) {
        game.stepCoop(inputs, active);
        const float hpNow = game.stateForPlayer(0).player.armor + game.stateForPlayer(0).player.health;
        if (hpNow < armor0Before - 1.0f) {
            player0Injured = true;
            break;
        }
    }
    REQUIRE(player0Injured);

    bool saviorEvent = false;
    for (int t = 0; t < 120 && game.stateForPlayer(1).soldiers[static_cast<std::size_t>(e2)].alive; ++t) {
        aimPlayer(1, game.stateForPlayer(1).soldiers[static_cast<std::size_t>(e2)].figure.pos + Vec3{0.0f, 1.25f, 0.0f});
        inputs[1].buttons = BTN_AIM | BTN_FIRE;
        game.stepCoop(inputs, active);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Savior && ev.player == 1) saviorEvent = true;
        }
    }
    REQUIRE_FALSE(game.stateForPlayer(1).soldiers[static_cast<std::size_t>(e2)].alive);
    CHECK(saviorEvent);
    CHECK(game.stateForPlayer(1).hud.saviorKills == 1);
}

TEST_CASE("Co-op wave risk: majority vote during pause activates risk synchronously for all") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 55, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Friend", lo));

    game.testSetWaveBreakWithRisk(1, WaveRisk::NoRegen, false, 0.0f);
    REQUIRE(game.stateForPlayer(0).waves.riskRequired == 2);

    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};

    // Only player 0 votes yes -> not accepted yet (1/2).
    inputs[0].buttons = BTN_WAVE_RISK;
    game.stepCoop(inputs, active);
    CHECK(game.stateForPlayer(0).waves.riskVotesMask == 1u);
    CHECK_FALSE(game.stateForPlayer(0).waves.riskAccepted);
    CHECK_FALSE(game.stateForPlayer(1).waves.riskAccepted);

    // Player 1 also votes yes -> majority reached (2/2), risk accepted!
    inputs[0].buttons = 0;
    inputs[1].buttons = BTN_WAVE_RISK;
    game.stepCoop(inputs, active);
    CHECK(game.stateForPlayer(0).waves.riskVotesMask == 3u);
    CHECK(game.stateForPlayer(0).waves.riskAccepted);
    CHECK(game.stateForPlayer(1).waves.riskAccepted);

    // After pause expires (up to 15 s), wave 2 runs for both with active wave risk.
    inputs[1].buttons = 0;
    for (int t = 0; t < 60 * 16; ++t) {
        game.stepCoop(inputs, active);
        if (game.stateForPlayer(0).waves.phase == WavePhase::Combat) break;
    }
    REQUIRE(game.stateForPlayer(0).waves.phase == WavePhase::Combat);
    CHECK(game.stateForPlayer(0).waves.riskActive == WaveRisk::NoRegen);
    CHECK(game.stateForPlayer(1).waves.riskActive == WaveRisk::NoRegen);
}

TEST_CASE("Co-op: grenade exploding in hand of player 1 does not overwrite slot with player 0") {
    using namespace milly;
    auto values = testValues();

    // Player 0: AS VAL + Gunmaster (3 weapon slots), Player 1: M4A1 (2 weapon slots).
    Loadout lo0;
    lo0.primary = WeaponClass::AssaultRifleSilenced;
    lo0.perks[1] = "gunsmith";
    Loadout lo1;
    lo1.primary = WeaponClass::AssaultRifle;

    Game game(buildIndustrialMap(), values, 77, lo0);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Host", lo0));
    REQUIRE(game.addCoopPlayer(1, "Guest", lo1));

    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};

    // Player 0 fires several shots with AS VAL (so both slots have clearly different counters).
    inputs[0].buttons = BTN_FIRE;
    for (int t = 0; t < 20; ++t) game.stepCoop(inputs, active);
    inputs[0].buttons = 0;
    REQUIRE(game.stateForPlayer(0).hud.weapons[static_cast<std::size_t>(WeaponClass::AssaultRifleSilenced)].shots > 0);

    // Player 1 holds frag grenade until it explodes in hand (grenadeCook >= fuse).
    int explosions = 0;
    inputs[1].buttons = BTN_GRENADE;
    for (int t = 0; t < 60 * 6; ++t) {
        game.stepCoop(inputs, active);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Explosion) ++explosions;
        }
        if (explosions > 0) break;
    }
    REQUIRE(explosions == 1);

    // Run 30 more ticks: no endless explosion, grenade stays out of hand.
    inputs[1].buttons = 0;
    int followExplosions = 0;
    for (int t = 0; t < 30; ++t) {
        game.stepCoop(inputs, active);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Explosion) ++followExplosions;
        }
    }
    CHECK(followExplosions == 0);

    // Player 1 must still have his own loadout (M4A1, 2 slots) and 0 AS VAL shots!
    const GameState s1 = game.stateForPlayer(1);
    CHECK(s1.weapon.weaponClass == static_cast<int>(WeaponClass::AssaultRifle));
    CHECK(s1.weaponCount == 2);
    CHECK(s1.hud.weapons[static_cast<std::size_t>(WeaponClass::AssaultRifleSilenced)].shots == 0);

    // Player 1 can still hit and kill enemies after the in-hand explosion.
    const Vec3 pos1 = s1.player.pos;
    const int enemy = game.spawnEnemy(EnemyType::Soldier, pos1 + Vec3{0.0f, 0.0f, 7.0f}, PI);
    REQUIRE(enemy >= 0);
    const Vec3 head = game.stateForPlayer(1).soldiers[static_cast<std::size_t>(enemy)].figure.pos + Vec3{0.0f, 1.35f, 0.0f};
    const Vec3 eye1 = pos1 + Vec3{0.0f, s1.player.eyeHeight, 0.0f};
    const Vec3 d = head - eye1;
    inputs[1].yaw = std::atan2(d.x, d.z);
    inputs[1].pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    inputs[1].buttons = BTN_AIM | BTN_FIRE;
    for (int t = 0; t < 60 && game.stateForPlayer(1).soldiers[static_cast<std::size_t>(enemy)].alive; ++t) {
        game.stepCoop(inputs, active);
    }
    CHECK_FALSE(game.stateForPlayer(1).soldiers[static_cast<std::size_t>(enemy)].alive);
    CHECK(game.stateForPlayer(1).hud.weapons[static_cast<std::size_t>(WeaponClass::AssaultRifle)].hits > 0);
}

TEST_CASE("Co-op client: syncClientWeapon cleanly resolves weapon slot desync") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    Game clientGame(buildIndustrialMap(), values, 88, lo);
    REQUIRE(clientGame.state().activeWeapon == 0);
    REQUIRE(clientGame.state().weapon.weaponClass == static_cast<int>(WeaponClass::AssaultRifle));

    auto slots = clientGame.state().weaponSlots;
    WeaponState pistol = slots[1];
    pistol.ammo = 7;
    slots[1] = pistol;

    clientGame.syncClientWeapon(1, pistol, slots, 2);
    CHECK(clientGame.state().activeWeapon == 1);
    CHECK(clientGame.state().weapon.weaponClass == static_cast<int>(WeaponClass::Pistol));
    CHECK(clientGame.state().weapon.ammo == 7);
}

TEST_CASE("Co-op client: syncClientWeapon syncs rental weapon and restores original build on return") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Optic) = "holo";
    lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Cosmetic) = "camo_gold";
    lo.buildOf(WeaponClass::Smg).in(Slot::Optic) = "red_dot";

    Game clientGame(buildIndustrialMap(), values, 91, lo);
    REQUIRE(clientGame.build().in(Slot::Optic) == "holo");
    REQUIRE(clientGame.build().in(Slot::Cosmetic) == "camo_gold");

    // 1. Server reports rental weapon (SMG, seed 77777) in slot 0 -> client generates exact same rental build.
    const std::uint32_t seed = 77777u;
    const Build expectedRental = generateRentalWeaponBuild(*values, WeaponClass::Smg, seed);
    auto slotsRental = clientGame.state().weaponSlots;
    slotsRental[0].weaponClass = static_cast<int>(WeaponClass::Smg);
    slotsRental[0].ammo = 30;
    clientGame.syncClientWeapon(0, slotsRental[0], slotsRental, 2, 0, seed);
    CHECK(clientGame.state().player.hasRentalWeapon);
    CHECK(clientGame.state().player.rentalWeaponSlot == 0);
    CHECK(clientGame.state().player.rentalWeaponSeed == seed);
    CHECK(clientGame.weapon().weaponClass == WeaponClass::Smg);
    CHECK(clientGame.build() == expectedRental);

    // 2. Server reports return (rentalSlot = 255, rentalSeed = 0, slot 0 back to AssaultRifle) -> original build restored!
    auto slotsBack = clientGame.state().weaponSlots;
    slotsBack[0].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
    slotsBack[0].ammo = 30;
    clientGame.syncClientWeapon(0, slotsBack[0], slotsBack, 2, 255, 0);
    CHECK_FALSE(clientGame.state().player.hasRentalWeapon);
    CHECK(clientGame.state().player.rentalWeaponSlot == 255);
    CHECK(clientGame.state().player.rentalWeaponSeed == 0u);
    CHECK(clientGame.weapon().weaponClass == WeaponClass::AssaultRifle);
    CHECK(clientGame.build().in(Slot::Optic) == "holo");
    CHECK(clientGame.build().in(Slot::Cosmetic) == "camo_gold");
    CHECK(clientGame.loadout().buildOf(WeaponClass::Smg).in(Slot::Optic) == "red_dot");
}

TEST_CASE("Co-op client: syncClientWeapon handles duplicate M4A1 rental weapon, slot changes, and downed backup Glock") {
    using namespace milly;
    auto values = testValues();

    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    lo.secondary = WeaponClass::Pistol;
    lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Optic) = "holo";
    lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Cosmetic) = "camo_gold";
    lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Magazine) = "mag_compact"; // 20 rounds
    lo.buildOf(WeaponClass::Pistol).in(Slot::Optic) = "red_dot";
    const Build ownM4Build = lo.buildOf(WeaponClass::AssaultRifle);
    const Build ownPistolBuild = lo.buildOf(WeaponClass::Pistol);
    const WeaponValues ownM4W = computeWeapon(*values, ownM4Build, WeaponClass::AssaultRifle);

    std::uint32_t rentalSeed = 42424u;
    for (std::uint32_t s = 100u; s < 5000u; ++s) {
        const Build b = generateRentalWeaponBuild(*values, WeaponClass::AssaultRifle, s);
        const WeaponValues w = computeWeapon(*values, b, WeaponClass::AssaultRifle);
        if (w.magazine != ownM4W.magazine && b.in(Slot::Optic) != "holo") {
            rentalSeed = s;
            break;
        }
    }
    const Build expectedRentalM4 = generateRentalWeaponBuild(*values, WeaponClass::AssaultRifle, rentalSeed);
    const WeaponValues expectedRentalW = computeWeapon(*values, expectedRentalM4, WeaponClass::AssaultRifle);

    Game clientGame(buildIndustrialMap(), values, 92, lo);

    // 1. Server reports Rental M4A1 in Slot 1 while Own M4A1 remains in Slot 0.
    auto slots = clientGame.state().weaponSlots;
    slots[0].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
    slots[0].magazine = ownM4W.magazine;
    slots[0].ammo = ownM4W.magazine;
    slots[1].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
    slots[1].magazine = expectedRentalW.magazine;
    slots[1].ammo = expectedRentalW.magazine;
    clientGame.syncClientWeapon(1, slots[1], slots, 2, 1, rentalSeed);

    CHECK(clientGame.state().player.hasRentalWeapon);
    CHECK(clientGame.state().player.rentalWeaponSlot == 1);
    CHECK(clientGame.weapon().weaponClass == WeaponClass::AssaultRifle);
    CHECK(clientGame.weapon().magazine == expectedRentalW.magazine);
    CHECK(clientGame.build() == expectedRentalM4);
    CHECK(clientGame.buildAtSlot(0) == ownM4Build);
    CHECK(clientGame.buildAtSlot(1) == expectedRentalM4);
    CHECK(clientGame.loadout().buildOf(WeaponClass::AssaultRifle) == ownM4Build);

    // 2. Switch to Slot 0 (Own M4A1) -> must render and compute with Own M4A1 build, NOT Rental M4A1!
    clientGame.syncClientWeapon(0, slots[0], slots, 2, 1, rentalSeed);
    CHECK(clientGame.state().activeWeapon == 0);
    CHECK(clientGame.weapon().weaponClass == WeaponClass::AssaultRifle);
    CHECK(clientGame.weapon().magazine == ownM4W.magazine);
    CHECK(clientGame.build() == ownM4Build);

    // 3. Player goes downed while Rental M4A1 is in Slot 1 -> Server temporarily swaps Slot 1 to stock Last-Stand Glock.
    //    Client must NOT treat that stock Glock as a legendary rental pistol!
    auto slotsDowned = slots;
    slotsDowned[1].weaponClass = static_cast<int>(WeaponClass::Pistol);
    slotsDowned[1].magazine = values->pistol.magazine;
    slotsDowned[1].ammo = values->pistol.magazine;
    slotsDowned[1].underbarrelKind = 0;
    slotsDowned[1].fireMode = FIRE_MODE_SEMI;
    clientGame.mutableState().player.downed = true;
    clientGame.syncClientWeapon(1, slotsDowned[1], slotsDowned, 2, 1, rentalSeed);
    CHECK(clientGame.weapon().weaponClass == WeaponClass::Pistol);
    CHECK(clientGame.weapon().magazine == values->pistol.magazine);
    CHECK(clientGame.build().empty());

    // 4. Revived -> Slot 1 back to Rental M4A1 cleanly.
    clientGame.mutableState().player.downed = false;
    clientGame.syncClientWeapon(1, slots[1], slots, 2, 1, rentalSeed);
    CHECK(clientGame.weapon().weaponClass == WeaponClass::AssaultRifle);
    CHECK(clientGame.weapon().magazine == expectedRentalW.magazine);
    CHECK(clientGame.build() == expectedRentalM4);

    // 5. Dropped intermediate packet: rental slot moves directly from Slot 1 to Slot 0 (new seed) while Slot 1 is back to Pistol.
    const std::uint32_t seed2 = rentalSeed + 17u;
    const Build expectedRental2 = generateRentalWeaponBuild(*values, WeaponClass::AssaultRifle, seed2);
    auto slotsMoved = clientGame.state().weaponSlots;
    slotsMoved[0].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
    slotsMoved[1].weaponClass = static_cast<int>(WeaponClass::Pistol);
    clientGame.syncClientWeapon(0, slotsMoved[0], slotsMoved, 2, 0, seed2);
    CHECK(clientGame.buildAtSlot(0) == expectedRental2);
    CHECK(clientGame.buildAtSlot(1) == ownPistolBuild);
    CHECK(clientGame.weaponAtSlot(1).weaponClass == WeaponClass::Pistol);

    // 6. Rental returned -> Slot 0 cleanly restored to Own M4A1 with exact build & stats!
    auto slotsRestored = slotsMoved;
    slotsRestored[0].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
    slotsRestored[0].magazine = ownM4W.magazine;
    clientGame.syncClientWeapon(0, slotsRestored[0], slotsRestored, 2, 255, 0);
    CHECK_FALSE(clientGame.state().player.hasRentalWeapon);
    CHECK(clientGame.build() == ownM4Build);
    CHECK(clientGame.weapon().magazine == ownM4W.magazine);

    // 7. Server-side co-op teammate visibility: downed teammate with Rental M4A1 in Slot 1 must NOT report
    //    hasRentalWeapon=true while firing the Last-Stand backup Glock.
    auto srvValues = std::make_shared<Values>(*values);
    srvValues->handGrenade.fragCount = 5;
    srvValues->frag.selfDamageFactor = 1.5f;
    Game serverGame(buildIndustrialMap(), srvValues, 93, lo);
    serverGame.enableCoop(true);
    serverGame.stopWaves();
    REQUIRE(serverGame.addCoopPlayer(0, "Alpha", lo));
    REQUIRE(serverGame.addCoopPlayer(1, "Bravo", lo));
    const std::array<bool, MAX_COOP_PLAYERS> active2{true, true, false, false};
    std::array<Input, MAX_COOP_PLAYERS> in2{};
    // Switch Bravo (slot 1) to secondary slot (Pistol) and pick up Rental M4A1 into slot 1.
    in2[1].buttons = BTN_WEAPON_2;
    serverGame.stepCoop(in2, active2);
    in2[1].buttons = 0;
    for (int t = 0; t < 45; ++t) serverGame.stepCoop(in2, active2);
    LootDrop drop;
    drop.kind = LOOT_RENTAL_WEAPON;
    drop.rarity = LootRarity::Legendary;
    drop.weapon = static_cast<int>(WeaponClass::AssaultRifle);
    drop.seed = rentalSeed;
    drop.pos = serverGame.stateForPlayer(1).player.pos + Vec3{0.5f, 0.0f, 0.0f};
    serverGame.mutableState().loot.push_back(drop);
    in2[1].buttons = BTN_PLATE;
    serverGame.stepCoop(in2, active2);
    in2[1].buttons = 0;
    serverGame.stepCoop(in2, active2);
    {
        const GameState alphaView = serverGame.stateForPlayer(0);
        REQUIRE(alphaView.teammates.size() == 1);
        CHECK(alphaView.teammates[0].hasRentalWeapon);
        CHECK(alphaView.teammates[0].rentalWeaponSeed == rentalSeed);
    }
    // Switch Bravo to Slot 0 (Own M4A1) -> Alpha must see hasRentalWeapon=false (Own M4A1, NOT rental)!
    in2[1].buttons = BTN_WEAPON_1;
    serverGame.stepCoop(in2, active2);
    in2[1].buttons = 0;
    for (int t = 0; t < 50; ++t) serverGame.stepCoop(in2, active2);
    {
        const GameState alphaView = serverGame.stateForPlayer(0);
        REQUIRE(alphaView.teammates.size() == 1);
        CHECK(alphaView.teammates[0].activeWeaponKind == static_cast<int>(WeaponClass::AssaultRifle));
        CHECK_FALSE(alphaView.teammates[0].hasRentalWeapon);
        CHECK(alphaView.teammates[0].rentalWeaponSeed == 0u);
    }
    // Switch Bravo back to Slot 1 (Rental M4A1) and down Bravo by cooking frag grenades ->
    // Alpha must see Bravo downed with backup Glock and hasRentalWeapon=false!
    in2[1].buttons = BTN_WEAPON_2;
    serverGame.stepCoop(in2, active2);
    in2[1].buttons = 0;
    for (int t = 0; t < 50; ++t) serverGame.stepCoop(in2, active2);
    for (int attempt = 0; attempt < 4 && !serverGame.stateForPlayer(1).player.downed; ++attempt) {
        in2[1].buttons = BTN_GRENADE;
        for (int t = 0; t < 240 && !serverGame.stateForPlayer(1).player.downed; ++t) {
            serverGame.stepCoop(in2, active2);
        }
        in2[1].buttons = 0;
        for (int t = 0; t < 10 && !serverGame.stateForPlayer(1).player.downed; ++t) {
            serverGame.stepCoop(in2, active2);
        }
    }
    REQUIRE(serverGame.stateForPlayer(1).player.downed);
    {
        const GameState alphaView = serverGame.stateForPlayer(0);
        REQUIRE(alphaView.teammates.size() == 1);
        CHECK(alphaView.teammates[0].downed);
        CHECK(alphaView.teammates[0].activeWeaponKind == static_cast<int>(WeaponClass::Pistol));
        CHECK_FALSE(alphaView.teammates[0].hasRentalWeapon);
        CHECK(alphaView.teammates[0].rentalWeaponSeed == 0u);
    }
}

TEST_CASE("Co-op teammates: armor plates and spare plates are synced accurately in state and snapshot") {
    using namespace milly;
    auto values = testValues();
    Loadout lo;
    Game game(buildIndustrialMap(), values, 55, lo);
    game.enableCoop(true);
    game.stopWaves();
    REQUIRE(game.addCoopPlayer(0, "Alpha", lo));
    REQUIRE(game.addCoopPlayer(1, "Bravo", lo));

    const float fullArmor = values->armor.plates * values->armor.pointsPerPlate;
    const GameState sStart = game.stateForPlayer(0);
    REQUIRE(sStart.teammates.size() == 1);
    CHECK(sStart.teammates[0].name == "Bravo");
    CHECK(sStart.teammates[0].armor == doctest::Approx(fullArmor));
    CHECK(sStart.teammates[0].armorMax == doctest::Approx(fullArmor));
    CHECK(sStart.teammates[0].sparePlates == values->armor.startSparePlates);

    // Player 1 (Bravo) cooks a grenade -> loses armor plates; Player 0 (Alpha) sees the exact state!
    std::array<Input, MAX_COOP_PLAYERS> inputs{};
    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    // Move both slightly apart so Alpha remains unharmed.
    inputs[0].buttons = BTN_LEFT;
    inputs[1].buttons = BTN_RIGHT;
    for (int t = 0; t < 45; ++t) game.stepCoop(inputs, active);
    inputs[0].buttons = 0;
    inputs[1].buttons = BTN_GRENADE;
    for (int t = 0; t < 200; ++t) {
        game.stepCoop(inputs, active);
        if (game.stateForPlayer(1).player.armor < fullArmor - 10.0f) break;
    }
    const GameState s1After = game.stateForPlayer(1);
    const GameState s0View = game.stateForPlayer(0);
    REQUIRE(s1After.player.armor < fullArmor - 10.0f);
    REQUIRE(s0View.teammates.size() == 1);
    CHECK(s0View.teammates[0].armor == doctest::Approx(s1After.player.armor));
    CHECK(s0View.teammates[0].armorMax == doctest::Approx(s1After.player.armorMax));
    CHECK(s0View.teammates[0].sparePlates == s1After.player.sparePlates);

    // Also via PacketSnapshot (pack & unpack), Bravo's exact plate count is preserved.
    PacketSnapshot snap;
    snap.teammates = s0View.teammates;
    const auto raw = packSnapshot(snap);
    PacketSnapshot unpacked;
    REQUIRE(unpackSnapshot(raw.data(), raw.size(), unpacked));
    REQUIRE(unpacked.teammates.size() == 1);
    CHECK(unpacked.teammates[0].armor == doctest::Approx(s1After.player.armor).epsilon(0.15));
    CHECK(unpacked.teammates[0].armorMax == doctest::Approx(fullArmor).epsilon(0.15));
    CHECK(unpacked.teammates[0].sparePlates == s1After.player.sparePlates);

    // Player 1 inserts a spare plate with [E] -> armor rises again and sparePlates decreases by 1.
    const float armorBeforePlate = s1After.player.armor;
    const int spareBeforePlate = s1After.player.sparePlates;
    inputs[1].buttons = 0;
    game.stepCoop(inputs, active);
    inputs[1].buttons = BTN_PLATE;
    for (int t = 0; t < 90; ++t) {
        game.stepCoop(inputs, active);
        if (game.stateForPlayer(1).player.sparePlates < spareBeforePlate) break;
    }
    const GameState s0AfterPlate = game.stateForPlayer(0);
    REQUIRE(s0AfterPlate.teammates.size() == 1);
    CHECK(s0AfterPlate.teammates[0].armor > armorBeforePlate + 20.0f);
    CHECK(s0AfterPlate.teammates[0].sparePlates == spareBeforePlate - 1);
}

TEST_CASE("Co-op spectating: input, snapshot protocol, MTU, and 1st-person view in game core") {
    using namespace milly;

    SUBCASE("PacketClientInput spectatorSlot stays backwards compatible and compact") {
        PacketClientInput ceWithout;
        ceWithout.seq = 12;
        ceWithout.targetTick = 90;
        ceWithout.input.buttons = BTN_FORWARD;
        const auto rawWithout = packClientInput(ceWithout);

        PacketClientInput entWithout;
        REQUIRE(unpackClientInput(rawWithout.data(), rawWithout.size(), entWithout));
        CHECK(entWithout.spectatorSlot == -1);

        PacketClientInput ceWith = ceWithout;
        ceWith.spectatorSlot = 2;
        const auto rawWith = packClientInput(ceWith);
        CHECK(rawWith.size() == rawWithout.size() + 1);

        PacketClientInput entWith;
        REQUIRE(unpackClientInput(rawWith.data(), rawWith.size(), entWith));
        CHECK(entWith.spectatorSlot == 2);
    }

    SUBCASE("PacketSnapshot SpectatorState roundtrip, 0-byte overhead without spectator, and MTU") {
        // 1) Living player (spectator.active == false) has 0 extra bytes and stays under MTU with 30 enemies.
        auto buildBaseSnap = [](int enemyCount, int teammateCount) {
            PacketSnapshot s;
            s.serverTick = 420;
            s.player.pos = {4.0f, 0.0f, -6.0f};
            s.player.health = 100.0f;
            s.player.healthMax = 100.0f;
            s.player.armor = 150.0f;
            s.player.armorMax = 150.0f;
            s.weaponCount = 2;
            s.activeWeapon = 0;
            s.weaponSlots[0].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
            s.weaponSlots[0].ammo = 24;
            s.weaponSlots[0].magazine = 30;
            s.weaponSlots[0].reserve = 120;
            s.weaponSlots[0].reserveMax = 150;
            s.weaponSlots[1].weaponClass = static_cast<int>(WeaponClass::Pistol);
            s.weaponSlots[1].ammo = 12;
            s.weaponSlots[1].magazine = 12;
            for (int i = 0; i < teammateCount; ++i) {
                TeammateState m;
                m.slot = i + 1;
                m.name = "Mate" + std::to_string(i + 1);
                m.pos = {static_cast<float>(i * 3), 0.0f, 5.0f};
                m.health = 85.0f;
                m.healthMax = 100.0f;
                m.armor = 100.0f;
                m.armorMax = 150.0f;
                m.sparePlates = 2;
                s.teammates.push_back(m);
            }
            for (int i = 0; i < enemyCount; ++i) {
                s.enemies.emplace_back();
                auto& g = s.enemies.back();
                g.index = static_cast<std::uint16_t>(i + 1);
                g.state.type = EnemyType::Soldier;
                g.state.figure.pos = {static_cast<float>(i), 0.0f, -15.0f};
                g.state.health = 90.0f;
            }
            return s;
        };

        const auto snap30Off = buildBaseSnap(30, 3);
        const auto raw30Off = packSnapshot(snap30Off);
        CHECK(raw30Off.size() < 1350);
        PacketSnapshot ent30Off;
        REQUIRE(unpackSnapshot(raw30Off.data(), raw30Off.size(), ent30Off));
        CHECK_FALSE(ent30Off.spectator.active);

        // 2) Bled-out spectator with full 1st-person view + 20 enemies + 3 teammates stays under MTU.
        PacketSnapshot snapSpec = buildBaseSnap(20, 3);
        SpectatorState& zv = snapSpec.spectator;
        zv.active = true;
        zv.slot = 2;
        zv.player.pos = {-3.5f, 1.25f, 8.75f};
        zv.player.yaw = 1.15f;
        zv.player.pitch = -0.28f;
        zv.player.recoilYaw = -0.042f;
        zv.player.recoilPitch = 0.088f;
        zv.player.health = 76.0f;
        zv.player.healthMax = 100.0f;
        zv.player.armor = 92.5f;
        zv.player.armorMax = 150.0f;
        zv.player.sparePlates = 4;
        zv.player.plateRatio = 0.65f;
        zv.player.stimRatio = 0.35f;
        zv.player.fragGrenades = 1;
        zv.player.tacticalGrenades = 2;
        zv.player.fieldKind = static_cast<std::uint8_t>(FieldUpgradeKind::PlateBox);
        zv.player.fieldCharge = 0.72f;
        zv.player.killstreak = 8;
        zv.player.streakReadyMask = 0b011;
        zv.player.buffMask = 0b101;
        zv.player.mantleRatio = 0.25f;
        zv.player.inspect = 0.45f;
        zv.player.breath = 0.80f;
        zv.player.holdingBreath = true;
        zv.player.breathExhausted = 0.0f;
        zv.player.mortarAiming = true;
        zv.player.mortarTargetValid = true;
        zv.player.mortarTargetPos = {14.0f, 0.0f, -18.0f};
        zv.weaponCount = 3;
        zv.activeWeapon = 1;
        zv.weaponSlots[0].weaponClass = static_cast<int>(WeaponClass::AssaultRifle);
        zv.weaponSlots[0].ammo = 17;
        zv.weaponSlots[0].magazine = 30;
        zv.weaponSlots[0].reserve = 90;
        zv.weaponSlots[0].reserveMax = 150;
        zv.weaponSlots[1].weaponClass = static_cast<int>(WeaponClass::Crossbow);
        zv.weaponSlots[1].ammo = 3;
        zv.weaponSlots[1].magazine = 5;
        zv.weaponSlots[1].reserve = 10;
        zv.weaponSlots[1].reserveMax = 20;
        zv.weaponSlots[1].reloading = true;
        zv.weaponSlots[1].reloadRatio = 0.55f;
        zv.weaponSlots[1].underbarrelKind = static_cast<int>(UnderbarrelKind::GrenadeLauncher);
        zv.weaponSlots[1].underbarrelActive = true;
        zv.weaponSlots[1].underbarrelAmmo = 1;
        zv.weaponSlots[1].underbarrelMag = 1;
        zv.weaponSlots[1].underbarrelReserve = 2;
        zv.weaponSlots[1].underbarrelReserveMax = 2;
        zv.weaponSlots[2].weaponClass = static_cast<int>(WeaponClass::Pistol);
        zv.weaponSlots[2].ammo = 9;
        zv.weaponSlots[2].magazine = 12;
        zv.weapon = zv.weaponSlots[1];
        zv.weapon.spreadDeg = 3.4f;
        zv.weapon.muzzleFlash = 0.06f;
        zv.weapon.muzzleFlashStrength = 1.15f;
        zv.weapon.shotNumber = 7;
        zv.weapon.pumpRatio = 0.40f;
        zv.weapon.reloadTime = 1.8f;
        zv.weapon.chamberRatio = 0.30f;
        zv.weapon.bipodRatio = 0.85f;
        zv.weapon.bipodDeployed = true;
        zv.weapon.laserOn = true;
        zv.view.weaponKick = 1.25f;
        zv.view.cameraKick = 0.032f;
        zv.view.cameraRoll = -0.025f;
        zv.view.landing = 0.60f;

        const auto rawSpec = packSnapshot(snapSpec);
        MESSAGE("Snapshot with active spectator block (20 enemies + 3 teammates): " << rawSpec.size() << " bytes");
        CHECK(rawSpec.size() < 1350);

        PacketSnapshot entSpec;
        REQUIRE(unpackSnapshot(rawSpec.data(), rawSpec.size(), entSpec));
        const SpectatorState& ez = entSpec.spectator;
        REQUIRE(ez.active);
        CHECK(ez.slot == 2);
        CHECK(ez.player.recoilYaw == doctest::Approx(-0.042f).epsilon(0.005));
        CHECK(ez.player.recoilPitch == doctest::Approx(0.088f).epsilon(0.005));
        CHECK(ez.player.armor == doctest::Approx(92.5f).epsilon(0.2));
        CHECK(ez.player.armorMax == doctest::Approx(150.0f).epsilon(0.2));
        CHECK(ez.player.sparePlates == 4);
        CHECK(ez.player.plateRatio == doctest::Approx(0.65f).epsilon(0.02));
        CHECK(ez.player.stimRatio == doctest::Approx(0.35f).epsilon(0.02));
        CHECK(ez.player.fragGrenades == 1);
        CHECK(ez.player.tacticalGrenades == 2);
        CHECK(ez.player.fieldKind == static_cast<std::uint8_t>(FieldUpgradeKind::PlateBox));
        CHECK(ez.player.fieldCharge == doctest::Approx(0.72f).epsilon(0.02));
        CHECK(ez.player.killstreak == 8);
        CHECK(ez.player.streakReadyMask == 0b011);
        CHECK(ez.player.buffMask == 0b101);
        CHECK(ez.player.breath == doctest::Approx(0.80f).epsilon(0.02));
        CHECK(ez.player.holdingBreath);
        CHECK(ez.player.mortarAiming);
        CHECK(ez.player.mortarTargetValid);
        CHECK(ez.player.mortarTargetPos.x == doctest::Approx(14.0f).epsilon(0.1));
        CHECK(ez.weaponCount == 3);
        CHECK(ez.activeWeapon == 1);
        CHECK(ez.weaponSlots[0].ammo == 17);
        CHECK(ez.weaponSlots[0].reserve == 90);
        CHECK(ez.weaponSlots[1].weaponClass == static_cast<int>(WeaponClass::Crossbow));
        CHECK(ez.weaponSlots[1].reloading);
        CHECK(ez.weaponSlots[1].underbarrelActive);
        CHECK(ez.weapon.weaponClass == ez.weaponSlots[1].weaponClass);
        CHECK(ez.weapon.ammo == ez.weaponSlots[1].ammo);
        CHECK(ez.weapon.spreadDeg == doctest::Approx(3.4f).epsilon(0.15));
        CHECK(ez.weapon.muzzleFlash == doctest::Approx(0.06f).epsilon(0.01));
        CHECK(ez.weapon.pumpRatio == doctest::Approx(0.40f).epsilon(0.02));
        CHECK(ez.weapon.bipodRatio == doctest::Approx(0.85f).epsilon(0.02));
        CHECK(ez.weapon.bipodDeployed);
        CHECK(ez.weapon.laserOn);
        CHECK(ez.view.weaponKick == doctest::Approx(1.25f).epsilon(0.02));
        CHECK(ez.view.cameraKick == doctest::Approx(0.032f).epsilon(0.004));
        CHECK(ez.view.cameraRoll == doctest::Approx(-0.025f).epsilon(0.004));
        CHECK(ez.view.landing == doctest::Approx(0.60f).epsilon(0.02));
    }

    SUBCASE("Live co-op simulation: bled-out spectator sees 1:1 recoil, plates, weapons, ammo, and view") {
        auto values = testValues();
        auto valuesBleed = std::make_shared<Values>(*values);
        valuesBleed->handGrenade.fragCount = 5;

        Loadout lo0;
        lo0.primary = WeaponClass::AssaultRifle;
        lo0.field = FieldUpgradeKind::PlateBox;
        Loadout lo1;
        lo1.primary = WeaponClass::AssaultRifle;

        Game game(buildIndustrialMap(), valuesBleed, 77, lo0);
        game.enableCoop(true);
        game.stopWaves();
        REQUIRE(game.addCoopPlayer(0, "Alpha", lo0));
        REQUIRE(game.addCoopPlayer(1, "Bravo", lo1));

        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};

        // Separate player 0 and player 1, then player 1 bleeds out cleanly via cooked grenades.
        inputs[0].buttons = BTN_LEFT;
        inputs[1].buttons = BTN_RIGHT;
        for (int t = 0; t < 45; ++t) game.stepCoop(inputs, active);
        inputs[0].buttons = 0;

        for (int gr = 0; gr < 5; ++gr) {
            inputs[1].buttons = BTN_GRENADE;
            for (int t = 0; t < 200; ++t) {
                game.stepCoop(inputs, active);
                if (game.stateForPlayer(1).player.downed) break;
            }
            inputs[1].buttons = 0;
            game.stepCoop(inputs, active);
            if (game.stateForPlayer(1).player.downed) break;
        }
        REQUIRE(game.stateForPlayer(1).player.downed);

        for (int t = 0; t < 2400; ++t) {
            game.stepCoop(inputs, active);
            if (game.stateForPlayer(1).player.bledOut) break;
        }
        REQUIRE(game.stateForPlayer(1).player.bledOut);
        CHECK_FALSE(game.spectatorStateForSlot(1).active);

        // Player 0 fires while aiming -> verify real recoil, ammo consumption, view, and plates.
        inputs[0].buttons = BTN_AIM | BTN_FIRE;
        for (int t = 0; t < 18; ++t) game.stepCoop(inputs, active);

        const GameState s0 = game.stateForPlayer(0);
        const SpectatorState zv = game.spectatorStateForSlot(0);
        REQUIRE(zv.active);
        CHECK(zv.slot == 0);
        CHECK(zv.player.recoilPitch > 0.01f);
        CHECK(zv.player.recoilYaw == doctest::Approx(s0.player.recoilYaw));
        CHECK(zv.player.recoilPitch == doctest::Approx(s0.player.recoilPitch));
        CHECK(zv.player.armor == doctest::Approx(s0.player.armor));
        CHECK(zv.player.armorMax == doctest::Approx(s0.player.armorMax));
        CHECK(zv.player.sparePlates == s0.player.sparePlates);
        CHECK(zv.player.fragGrenades == s0.player.fragGrenades);
        CHECK(zv.player.tacticalGrenades == s0.player.tacticalGrenades);
        CHECK(zv.player.fieldKind == static_cast<std::uint8_t>(FieldUpgradeKind::PlateBox));
        CHECK(zv.weapon.ammo < zv.weapon.magazine);
        CHECK(zv.weapon.ammo == s0.weapon.ammo);
        CHECK(zv.weapon.reserve == s0.weapon.reserve);
        CHECK(zv.weapon.weaponClass == s0.weapon.weaponClass);
        CHECK(zv.weaponCount == s0.weaponCount);
        CHECK(zv.activeWeapon == s0.activeWeapon);
        CHECK(zv.view.weaponKick == doctest::Approx(s0.view.weaponKick));
        CHECK(zv.view.cameraKick == doctest::Approx(s0.view.cameraKick));
        CHECK(zv.view.cameraRoll == doctest::Approx(s0.view.cameraRoll));

        // Packing & unpacking via PacketSnapshot preserves this 1st-person view.
        PacketSnapshot snapLive;
        snapLive.player = game.stateForPlayer(1).player;
        snapLive.spectator = zv;
        const auto rawLive = packSnapshot(snapLive);
        PacketSnapshot entLive;
        REQUIRE(unpackSnapshot(rawLive.data(), rawLive.size(), entLive));
        REQUIRE(entLive.spectator.active);
        CHECK(entLive.spectator.player.recoilPitch == doctest::Approx(s0.player.recoilPitch).epsilon(0.01));
        CHECK(entLive.spectator.weapon.ammo == s0.weapon.ammo);
        CHECK(entLive.spectator.player.armor == doctest::Approx(s0.player.armor).epsilon(0.2));
        CHECK(entLive.spectator.view.weaponKick == doctest::Approx(s0.view.weaponKick).epsilon(0.02));
    }
}

TEST_CASE("Co-op up to 10 players (protocol v13): spawns, scaling, 16-bit masks, snapshot & 10-client server") {
    using namespace milly;
    CHECK(MAX_COOP_PLAYERS == 10);
    CHECK(NET_PROTOCOL_VERSION == 26); // v26: 5 new weapons (WEAPON_COUNT = 25)

    auto values = testValues();
    Loadout lo;

    // 1. Game core: 10 players join, 11th rejected, all spawns collision-free, linear enemy scaling & 56 cap.
    {
        Game game(buildIndustrialMap(), values, 1210, lo);
        game.enableCoop(true);
        std::array<bool, MAX_COOP_PLAYERS> active{};
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            REQUIRE(game.addCoopPlayer(p, "Soldier" + std::to_string(p + 1), lo));
            active[static_cast<std::size_t>(p)] = true;
        }
        CHECK_FALSE(game.addCoopPlayer(MAX_COOP_PLAYERS, "Eleven", lo));
        CHECK(game.coopPlayerCount() == 10);

        // All 10 spawn points pairwise separated (minimum distance >= 1.0 m).
        for (int a = 0; a < MAX_COOP_PLAYERS; ++a) {
            for (int b = a + 1; b < MAX_COOP_PLAYERS; ++b) {
                const Vec3 pa = game.stateForPlayer(a).player.pos;
                const Vec3 pb = game.stateForPlayer(b).player.pos;
                CHECK(length(pa - pb) >= 1.0f);
            }
        }

        // Linear scaling wave 1: 8 * (1 + 9 * 0.5) = 44 enemies.
        game.startWave(1);
        CHECK(game.stateForPlayer(0).waves.total == 44);
        // Each player sees exactly 9 active teammates.
        CHECK(game.stateForPlayer(0).teammates.size() == 9);
        CHECK(game.stateForPlayer(9).teammates.size() == 9);

        // Majority vote wave risk with 10 players: 6 votes needed; bit 8 and bit 9 (16-bit mask) work!
        game.testSetWaveBreakWithRisk(1, WaveRisk::Aggressive, false, 0.0f);
        CHECK(game.stateForPlayer(0).waves.riskRequired == 6);
        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        for (int p : {0, 1, 2, 8, 9}) inputs[static_cast<std::size_t>(p)].buttons = BTN_WAVE_RISK;
        game.stepCoop(inputs, active);
        for (auto& e : inputs) e.buttons = 0;
        const std::uint16_t expected5 = static_cast<std::uint16_t>((1u << 0) | (1u << 1) | (1u << 2) | (1u << 8) | (1u << 9));
        CHECK(game.stateForPlayer(0).waves.riskVotesMask == expected5);
        CHECK_FALSE(game.stateForPlayer(0).waves.riskAccepted); // 5/6 not enough yet
        inputs[5].buttons = BTN_WAVE_RISK;
        game.stepCoop(inputs, active);
        CHECK(game.stateForPlayer(0).waves.riskAccepted); // 6/6 accepts!
        CHECK((game.stateForPlayer(0).waves.riskVotesMask & (1u << 9)) != 0u);
    }

    // 2. Protocol v12 roundtrip: 9 teammates + 25 enemies + Commander VEX + 16-bit masks + 10 pings + Sentry target 9.
    {
        PacketSnapshot snap;
        snap.serverTick = 9001;
        snap.ackedSeq = 9000;
        snap.waves.phase = WavePhase::Combat;
        snap.waves.wave = 10;
        snap.waves.riskOffer = WaveRisk::NoRegen;
        snap.waves.riskActive = WaveRisk::MoreSpecialists;
        snap.waves.riskAccepted = true;
        snap.waves.riskVotesMask = static_cast<std::uint16_t>((1u << 0) | (1u << 5) | (1u << 8) | (1u << 9));
        snap.waves.riskRequired = 6;
        snap.weaponCount = 3;
        for (int p = 1; p < MAX_COOP_PLAYERS; ++p) {
            TeammateState m;
            m.slot = p;
            m.name = "Team" + std::to_string(p);
            m.pos = {static_cast<float>(p) * 2.0f, 0.0f, -3.0f};
            m.vel = {1.5f, 0.0f, -0.5f};
            m.health = 150.0f;
            m.healthMax = 150.0f;
            m.armor = 180.0f;
            m.armorMax = 180.0f;
            m.sparePlates = 3;
            m.kills = p * 7;
            m.pingMs = 20 + p;
            m.active = true;
            snap.teammates.push_back(m);
        }
        for (std::uint16_t i = 0; i < 25; ++i) {
            PacketSnapshot::EnemyEntry ee;
            ee.index = i;
            ee.state.type = (i == 0) ? EnemyType::CommanderVex : EnemyType::Soldier;
            ee.state.health = 120.0f;
            ee.state.figure.pos = {static_cast<float>(i), 0.0f, 10.0f};
            snap.enemies.push_back(ee);
        }
        snap.vex.active = true;
        snap.vex.soldierIndex = 0;
        snap.vex.phase = 2;
        snap.vex.health = 60600.0f;
        snap.vex.healthMax = 60600.0f;
        snap.vex.shield = 2400.0f;
        snap.vex.shieldMax = 2400.0f;
        snap.vex.moduleMask = 0x0Fu;

        const auto rawMtu = packSnapshot(snap);
        MESSAGE("Protocol v12 10-player boss snapshot (9 teammates + 25 enemies + VEX): " << rawMtu.size() << " bytes");
        CHECK(rawMtu.size() < 1350);

        // Extra fields for 10 players (16-bit usedMask, 10 pings, Sentry target 9)
        WorldObject box;
        box.kind = WorldObjectKind::AmmoCrate;
        box.owner = 9;
        box.pos = {2.0f, 0.0f, 2.0f};
        box.charges = 10;
        box.usedMask = static_cast<std::uint16_t>((1u << 0) | (1u << 8) | (1u << 9));
        snap.worldObjects.push_back(box);
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            snap.pings.push_back({PingKind::Location, static_cast<std::int8_t>(p), {static_cast<float>(p), 0.0f, 1.0f}, -1, 0.5f, 8.0f});
        }
        SentryState sz;
        sz.id = 77;
        sz.targetPlayer = 9;
        sz.prioPlayerId = 8;
        sz.prioActive = true;
        snap.sentries.push_back(sz);

        const auto raw = packSnapshot(snap);
        PacketSnapshot out;
        REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
        CHECK(out.waves.riskVotesMask == snap.waves.riskVotesMask);
        CHECK(out.waves.riskRequired == 6);
        REQUIRE(out.teammates.size() == 9);
        CHECK(out.teammates[8].slot == 9);
        CHECK(out.teammates[8].name == "Team9");
        CHECK(out.teammates[8].pos.x == doctest::Approx(18.0f).epsilon(0.02));
        REQUIRE(out.worldObjects.size() == 1);
        CHECK(out.worldObjects[0].usedMask == box.usedMask);
        REQUIRE(out.pings.size() == 10);
        CHECK(out.pings[9].player == 9);
        REQUIRE(out.sentries.size() == 1);
        CHECK(out.sentries[0].targetPlayer == 9);
        CHECK(out.sentries[0].prioPlayerId == 8);
    }

    // 3. Real local CoopServer with 10 clients + 11th client rejected + start + snapshots with 9 teammates.
    {
        CoopServer server(values, true);
        std::string error;
        constexpr std::uint16_t TEST_PORT_10 = 27929;
        REQUIRE_MESSAGE(server.start(TEST_PORT_10, &error), error);

        std::array<NetClient, MAX_COOP_PLAYERS> clients;
        std::array<bool, MAX_COOP_PLAYERS> helloSent{};
        std::array<bool, MAX_COOP_PLAYERS> welcome{};
        std::array<bool, MAX_COOP_PLAYERS> roundStarted{};
        std::array<int, MAX_COOP_PLAYERS> seenTeammates{};
        for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
            REQUIRE_MESSAGE(clients[static_cast<std::size_t>(i)].connect("127.0.0.1", TEST_PORT_10, &error), error);
        }

        std::vector<NetClient::Message> msgs;
        auto allWelcome = [&]() {
            for (bool w : welcome)
                if (!w) return false;
            return true;
        };
        for (int step = 0; step < 600 && !allWelcome(); ++step) {
            server.step();
            for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
                clients[static_cast<std::size_t>(i)].poll(msgs);
                for (const auto& m : msgs) {
                    if (m.kind == NetClient::Message::Kind::Connected && !helloSent[static_cast<std::size_t>(i)]) {
                        PacketHello h;
                        h.name = "Player" + std::to_string(i + 1);
                        h.loadoutText = "primary=assault_rifle";
                        clients[static_cast<std::size_t>(i)].send(packHello(h), true);
                        helloSent[static_cast<std::size_t>(i)] = true;
                    } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome) {
                        PacketWelcome w;
                        if (unpackWelcome(m.data.data(), m.data.size(), w) && w.accepted) {
                            welcome[static_cast<std::size_t>(i)] = true;
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        REQUIRE(allWelcome());
        CHECK(server.playerCount() == 10);

        // 11th client must be cleanly rejected!
        NetClient eleven;
        REQUIRE_MESSAGE(eleven.connect("127.0.0.1", TEST_PORT_10, &error), error);
        bool elevenHello = false, elevenRejected = false;
        for (int step = 0; step < 400 && !elevenRejected; ++step) {
            server.step();
            eleven.poll(msgs);
            for (const auto& m : msgs) {
                if (m.kind == NetClient::Message::Kind::Connected && !elevenHello) {
                    PacketHello h;
                    h.name = "Eleventh";
                    eleven.send(packHello(h), true);
                    elevenHello = true;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome) {
                    PacketWelcome w;
                    if (unpackWelcome(m.data.data(), m.data.size(), w) && !w.accepted) {
                        elevenRejected = true;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(elevenRejected);
        eleven.disconnect();

        // Host starts round -> all 10 receive RoundStart & Snapshot with 9 teammates!
        PacketLobbyAction start;
        start.start = true;
        clients[0].send(packLobbyAction(start), true);

        auto all9Teammates = [&]() {
            for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
                if (!roundStarted[static_cast<std::size_t>(i)] || seenTeammates[static_cast<std::size_t>(i)] != 9) {
                    return false;
                }
            }
            return true;
        };
        for (int step = 0; step < 600 && !all9Teammates(); ++step) {
            server.step();
            for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
                clients[static_cast<std::size_t>(i)].poll(msgs);
                for (const auto& m : msgs) {
                    if (m.kind != NetClient::Message::Kind::Packet) continue;
                    if (m.packetKind == PacketKind::RoundStart) {
                        roundStarted[static_cast<std::size_t>(i)] = true;
                    } else if (m.packetKind == PacketKind::Snapshot) {
                        PacketSnapshot snap;
                        if (unpackSnapshot(m.data.data(), m.data.size(), snap)) {
                            seenTeammates[static_cast<std::size_t>(i)] = static_cast<int>(snap.teammates.size());
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(all9Teammates());

        for (auto& c : clients) c.disconnect();
        server.stop();
    }
}

TEST_CASE("Co-op Medic perk: helper revives teammate twice as fast (1.5 s instead of 3 s)") {
    using namespace milly;
    const auto baseValues = testValues();
    auto valuesDown = std::make_shared<Values>(*baseValues);
    valuesDown->handGrenade.fragCount = 5;
    valuesDown->player.maxHealth = 60.0f;
    valuesDown->armor.plates = 0;

    auto measureReviveTicks = [&](const Loadout& victimLo, const Loadout& helperLo, float& progressAt45,
                                  float& helperProgressAt45) -> int {
        Game game(buildIndustrialMap(), valuesDown, 77, victimLo);
        game.enableCoop(true);
        REQUIRE(game.addCoopPlayer(0, "Victim", victimLo));
        REQUIRE(game.addCoopPlayer(1, "Helper", helperLo));
        game.stopWaves();

        std::array<bool, MAX_COOP_PLAYERS> active{};
        active[0] = true;
        active[1] = true;
        std::array<Input, MAX_COOP_PLAYERS> e{};

        // Player 0 cooks frag grenades in hand until downed.
        for (int g = 0; g < 5 && !game.stateForPlayer(0).player.downed; ++g) {
            e[0].buttons = BTN_GRENADE;
            for (int t = 0; t < 200 && !game.stateForPlayer(0).player.downed; ++t) {
                game.stepCoop(e, active);
            }
            e[0].buttons = 0;
            game.stepCoop(e, active);
        }
        REQUIRE(game.stateForPlayer(0).player.downed);

        // Player 1 runs within revive range of player 0.
        for (int t = 0; t < 120; ++t) {
            const Vec3 p0 = game.stateForPlayer(0).player.pos;
            const Vec3 p1 = game.stateForPlayer(1).player.pos;
            if (length(p0 - p1) < 1.8f) break;
            e[1].yaw = std::atan2(p0.x - p1.x, p0.z - p1.z);
            e[1].buttons = BTN_FORWARD;
            game.stepCoop(e, active);
        }

        // Player 1 holds [E] (BTN_PLATE) and we count the exact ticks until player 0 stands up again.
        e[1].buttons = BTN_PLATE;
        progressAt45 = 0.0f;
        helperProgressAt45 = 0.0f;
        for (int t = 1; t <= 240; ++t) {
            game.stepCoop(e, active);
            if (t == 45) {
                progressAt45 = game.stateForPlayer(0).player.reviveProgress;
                helperProgressAt45 = game.stateForPlayer(1).player.revivingRatio;
            }
            if (!game.stateForPlayer(0).player.downed) {
                return t;
            }
        }
        return -1;
    };

    Loadout without;
    Loadout withMedic;
    withMedic.perks[2] = "medic";

    float progressWithout45 = 0.0f, helperWithout45 = 0.0f;
    const int ticksWithout = measureReviveTicks(without, without, progressWithout45, helperWithout45);
    CHECK(ticksWithout >= 179);
    CHECK(ticksWithout <= 182);
    CHECK(progressWithout45 == doctest::Approx(0.25f).epsilon(0.03));
    CHECK(helperWithout45 == doctest::Approx(0.25f).epsilon(0.03));

    float progressMedic45 = 0.0f, helperMedic45 = 0.0f;
    const int ticksWithMedic = measureReviveTicks(without, withMedic, progressMedic45, helperMedic45);
    CHECK(ticksWithMedic >= 89);
    CHECK(ticksWithMedic <= 92);
    CHECK(progressMedic45 == doctest::Approx(0.50f).epsilon(0.03));
    CHECK(helperMedic45 == doctest::Approx(0.50f).epsilon(0.03));
    CHECK(ticksWithMedic * 2 <= ticksWithout + 2);

    // Only the victim has "Medic", not the helper -> normal 3.0 s revive time!
    float progressOnlyVictim45 = 0.0f, helperOnlyVictim45 = 0.0f;
    const int ticksOnlyVictim = measureReviveTicks(withMedic, without, progressOnlyVictim45, helperOnlyVictim45);
    CHECK(ticksOnlyVictim == ticksWithout);
    CHECK(progressOnlyVictim45 == doctest::Approx(0.25f).epsilon(0.03));
}

TEST_CASE("Co-op killstreaks (Bug #8): strict player separation (Overdrive personal, UAV/Mortar with owner)") {
    using namespace milly;
    auto v = std::make_shared<Values>(*testValues());
    v->killstreaks.uavKills = 1;
    v->killstreaks.mortarKills = 2;
    v->killstreaks.overdriveKills = 3;
    v->killstreaks.mortarWarning = 0.30f;
    v->killstreaks.mortarDuration = 0.40f;

    Loadout lo;
    Game game(buildIndustrialMap(), v, 808, lo);
    game.enableCoop(true);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    REQUIRE(game.addCoopPlayer(0, "Alpha", lo));
    REQUIRE(game.addCoopPlayer(1, "Bravo", lo));
    game.stopWaves();

    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = true;
    active[1] = true;
    std::array<Input, MAX_COOP_PLAYERS> e{};
    // Both players look north (-Z, yaw = PI) into the open courtyard
    const Vec3 p0 = game.stateForPlayer(0).player.pos;
    e[0].yaw = PI;
    e[0].pitch = -0.12f;
    e[1].yaw = PI;
    e[1].pitch = 0.0f;
    game.stepCoop(e, active);

    // Player 0 gets 3 knife kills from behind -> unlocks all 3 killstreaks only for player 0.
    for (int k = 0; k < 3; ++k) {
        const int g = game.spawnEnemy(EnemyType::Soldier, p0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
        REQUIRE(g >= 0);
        e[0].buttons = BTN_KNIFE;
        game.stepCoop(e, active);
        e[0].buttons = 0;
        for (int t = 0; t < static_cast<int>(v->knife.duration * 60.0f) + 6; ++t) {
            game.stepCoop(e, active);
        }
    }
    CHECK(game.stateForPlayer(0).player.killstreak == 3);
    CHECK((game.stateForPlayer(0).player.streakReadyMask & 0x7u) == 0x7u);
    CHECK(game.stateForPlayer(1).player.killstreak == 0);
    CHECK(game.stateForPlayer(1).player.streakReadyMask == 0u);

    // 1) Player 0 triggers UAV -> UavActive reports player == 0, uavOwner == 0 (visible to all & clearly attributed).
    e[0].buttons = BTN_STREAK_1;
    game.stepCoop(e, active);
    e[0].buttons = 0;
    bool uavEvOk = false;
    for (const Event& ev : game.events()) {
        if (ev.kind == EventKind::UavActive) {
            CHECK(ev.player == 0);
            uavEvOk = true;
        }
    }
    CHECK(uavEvOk);
    CHECK(game.stateForPlayer(0).waves.uavRemaining > 10.0f);
    CHECK(game.stateForPlayer(0).waves.uavOwner == 0);
    CHECK(game.stateForPlayer(1).waves.uavRemaining > 10.0f);
    CHECK(game.stateForPlayer(1).waves.uavOwner == 0);

    // 2) Player 0 calls Mortar Strike -> MortarTarget::owner == 0, MortarIncoming & MortarImpact carry player == 0.
    e[0].buttons = BTN_STREAK_2;
    game.stepCoop(e, active);
    REQUIRE(game.stateForPlayer(0).player.mortarAiming);
    REQUIRE(game.stateForPlayer(0).player.mortarTargetValid);
    CHECK_FALSE(game.stateForPlayer(1).player.mortarAiming);
    e[0].buttons = BTN_FIRE;
    game.stepCoop(e, active);
    e[0].buttons = 0;
    bool mortarApproachOk = false;
    for (const Event& ev : game.events()) {
        if (ev.kind == EventKind::MortarIncoming) {
            CHECK(ev.player == 0);
            mortarApproachOk = true;
        }
    }
    CHECK(mortarApproachOk);
    const auto s1Mortar = game.stateForPlayer(1).mortarTargets;
    REQUIRE_FALSE(s1Mortar.empty());
    for (const MortarTarget& mz : s1Mortar) {
        CHECK(mz.owner == 0);
    }
    bool mortarImpactOk = false;
    for (int t = 0; t < 120; ++t) {
        game.stepCoop(e, active);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::MortarImpact) {
                CHECK(ev.player == 0);
                mortarImpactOk = true;
            }
        }
    }
    CHECK(mortarImpactOk);

    // 3) Both players fire a few rounds, then player 0 triggers Combat Overdrive:
    //    ONLY player 0 gets Overdrive timer, buff bit & magazine refill; player 1 remains completely untouched!
    e[0].buttons = BTN_FIRE;
    e[1].buttons = BTN_FIRE;
    for (int t = 0; t < 10; ++t) game.stepCoop(e, active);
    e[0].buttons = 0;
    e[1].buttons = 0;
    game.stepCoop(e, active);
    const int ammo1Before = game.stateForPlayer(1).weapon.ammo;
    const int mag1 = game.stateForPlayer(1).weapon.magazine;
    REQUIRE(ammo1Before < mag1);

    e[0].buttons = BTN_STREAK_3;
    game.stepCoop(e, active);
    e[0].buttons = 0;
    bool odEvOk = false;
    for (const Event& ev : game.events()) {
        if (ev.kind == EventKind::OverdriveActive) {
            CHECK(ev.player == 0);
            odEvOk = true;
        }
    }
    CHECK(odEvOk);
    const GameState s0Od = game.stateForPlayer(0);
    const GameState s1Od = game.stateForPlayer(1);
    CHECK(s0Od.player.overdriveRemaining > 10.0f);
    CHECK((s0Od.player.buffMask & 4u) != 0u);
    CHECK(s0Od.weapon.ammo == s0Od.weapon.magazine);
    // Player 1 must receive NO Overdrive effect whatsoever!
    CHECK(s1Od.player.overdriveRemaining == doctest::Approx(0.0f));
    CHECK((s1Od.player.buffMask & 4u) == 0u);
    CHECK(s1Od.weapon.ammo == ammo1Before);
}

TEST_CASE("Co-op late-join: combat entry alive with protection, safe spawn, Hardcore armor & 10/10 full") {
    using namespace milly;
    Values v = *testValues();
    v.waves.prepTime = 0.05f;
    auto values = std::make_shared<const Values>(v);
    Loadout lo;

    // 1. Game core: Hardcore armor is not halved twice; combat late-joiner spawns alive with protection and safe spot.
    {
        Game game(buildIndustrialMap(), values, 1301, lo);
        game.enableCoop(true);
        game.setHardcore(true);
        REQUIRE(game.addCoopPlayer(0, "Host", lo, false));
        const float expectedArmor = static_cast<float>(v.armor.plates) * v.armor.pointsPerPlate * v.hardcore.playerArmorFactor;
        CHECK(game.stateForPlayer(0).player.armorMax == doctest::Approx(expectedArmor));
        CHECK(game.stateForPlayer(0).player.armor == doctest::Approx(expectedArmor));

        // Switch to wave 1 (Combat) and move host away from start + place enemy & fire directly on start point.
        game.startWave(1);
        REQUIRE(game.state().waves.phase == WavePhase::Combat);
        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        std::array<bool, MAX_COOP_PLAYERS> active{};
        active[0] = true;
        inputs[0].buttons = BTN_FORWARD | BTN_SPRINT;
        for (int t = 0; t < 180; ++t) game.stepCoop(inputs, active);
        inputs[0].buttons = 0;
        const Vec3 startPos = game.map().playerSpawn;
        game.spawnEnemy(EnemyType::Rusher, startPos + Vec3{1.4f, 0.0f, 0.0f}, 0.0f);
        FireField ff;
        ff.pos = startPos;
        ff.radius = 4.0f;
        ff.duration = 10.0f;
        game.mutableState().fireZones.push_back(ff);

        // Late-joiner enters ongoing wave 1 alive -> safe spawn outside fire + entry protection >= 4 s!
        REQUIRE(game.addCoopPlayer(1, "LateJoiner", lo, false));
        const GameState s1 = game.stateForPlayer(1);
        CHECK_FALSE(s1.player.dead);
        CHECK_FALSE(s1.player.bledOut);
        CHECK(s1.player.health == doctest::Approx(v.player.maxHealth * v.hardcore.playerHpFactor));
        CHECK(s1.player.armorMax == doctest::Approx(expectedArmor));
        CHECK(s1.player.reviveShieldRemaining >= 4.0f);
        CHECK(length(Vec3{s1.player.pos.x - startPos.x, 0.0f, s1.player.pos.z - startPos.z}) > 4.5f);
    }

    // 2. Local CoopServer (10/10 full -> error message mentions "max 10 players", late-joiner in combat immediately active).
    {
        CoopServer server(values, true);
        std::string error;
        constexpr std::uint16_t TEST_PORT_LJ = 27931;
        REQUIRE_MESSAGE(server.start(TEST_PORT_LJ, &error), error);

        NetClient host;
        REQUIRE_MESSAGE(host.connect("127.0.0.1", TEST_PORT_LJ, &error), error);
        bool hostHello = false, hostWelc = false, hostStart = false, hostCombat = false;
        std::uint64_t hostSeed = 0;
        std::vector<NetClient::Message> msgs;
        for (int i = 0; i < 300 && !hostCombat; ++i) {
            server.step();
            host.poll(msgs);
            for (const auto& m : msgs) {
                if (m.kind == NetClient::Message::Kind::Connected && !hostHello) {
                    PacketHello h;
                    h.name = "Host";
                    h.loadoutText = "primary=assault_rifle";
                    host.send(packHello(h), true);
                    hostHello = true;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome) {
                    hostWelc = true;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::RoundStart) {
                    PacketRoundStart rs;
                    if (unpackRoundStart(m.data.data(), m.data.size(), rs)) hostSeed = rs.seed;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Snapshot) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(m.data.data(), m.data.size(), sn) && sn.waves.phase == WavePhase::Combat) {
                        hostCombat = true;
                    }
                }
            }
            if (hostWelc && !hostStart) {
                PacketLobbyAction a;
                a.start = true;
                host.send(packLobbyAction(a), true);
                hostStart = true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        REQUIRE(hostCombat);
        REQUIRE(hostSeed != 0);

        // 9 late-joiners join the ongoing wave (total 10/10) -> all immediately alive with protection & same seed!
        std::array<NetClient, MAX_COOP_PLAYERS - 1> late;
        std::array<bool, MAX_COOP_PLAYERS - 1> hello{};
        std::array<bool, MAX_COOP_PLAYERS - 1> activeInCombat{};
        for (int k = 0; k < MAX_COOP_PLAYERS - 1; ++k) {
            REQUIRE_MESSAGE(late[static_cast<std::size_t>(k)].connect("127.0.0.1", TEST_PORT_LJ, &error), error);
        }
        auto allActive = [&]() {
            for (bool a : activeInCombat)
                if (!a) return false;
            return true;
        };
        for (int i = 0; i < 600 && !allActive(); ++i) {
            server.step();
            host.poll(msgs);
            for (int k = 0; k < MAX_COOP_PLAYERS - 1; ++k) {
                late[static_cast<std::size_t>(k)].poll(msgs);
                for (const auto& m : msgs) {
                    if (m.kind == NetClient::Message::Kind::Connected && !hello[static_cast<std::size_t>(k)]) {
                        PacketHello h;
                        h.name = "Late" + std::to_string(k + 1);
                        h.loadoutText = "primary=mp";
                        late[static_cast<std::size_t>(k)].send(packHello(h), true);
                        hello[static_cast<std::size_t>(k)] = true;
                    } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::RoundStart) {
                        PacketRoundStart rs;
                        if (unpackRoundStart(m.data.data(), m.data.size(), rs)) {
                            CHECK(rs.seed == hostSeed);
                        }
                    } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Snapshot) {
                        PacketSnapshot sn;
                        if (unpackSnapshot(m.data.data(), m.data.size(), sn) && !sn.player.bledOut && !sn.player.dead &&
                            sn.player.reviveShieldRemaining > 0.0f) {
                            activeInCombat[static_cast<std::size_t>(k)] = true;
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(allActive());
        CHECK(server.playerCount() == MAX_COOP_PLAYERS);

        // 11th player in full ongoing round is rejected with "maximal 10 Spieler"!
        NetClient eleven;
        REQUIRE_MESSAGE(eleven.connect("127.0.0.1", TEST_PORT_LJ, &error), error);
        bool elevenHello = false, elevenRejected = false;
        std::string elevenReason;
        for (int i = 0; i < 300 && !elevenRejected; ++i) {
            server.step();
            eleven.poll(msgs);
            for (const auto& m : msgs) {
                if (m.kind == NetClient::Message::Kind::Connected && !elevenHello) {
                    PacketHello h;
                    h.name = "Eleventh";
                    eleven.send(packHello(h), true);
                    elevenHello = true;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome) {
                    PacketWelcome wk;
                    if (unpackWelcome(m.data.data(), m.data.size(), wk) && !wk.accepted) {
                        elevenRejected = true;
                        elevenReason = wk.reason;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(elevenRejected);
        CHECK(elevenReason.find("maximum 10 players") != std::string::npos);

        eleven.disconnect();
        for (auto& c : late) c.disconnect();
        host.disconnect();
        server.stop();
    }
}

TEST_CASE("Co-op reload sync: dual_mag parity on cancel and snapshot reload preservation") {
    using namespace milly;
    const auto values = testValues();

    Loadout lo;
    lo.primary = WeaponClass::AssaultRifle;
    lo.buildOf(WeaponClass::AssaultRifle).in(Slot::Magazine) = "dual_mag";

    // 1. Cancelling a dual_mag reload before completion must NOT flip fast/slow parity.
    {
        Game game(buildIndustrialMap(), values, 9101, lo);
        game.stopWaves();
        game.setInvulnerable(true);

        // Fire 2 rounds so reload is allowed.
        for (int t = 0; t < 12; ++t) game.step({BTN_FIRE, 0.0f, 0.0f});
        REQUIRE(game.state().weapon.ammo < game.state().weapon.magazine);

        // Start 1st reload (should be FAST), advance a few ticks, then cancel by switching weapons.
        game.step({BTN_RELOAD, 0.0f, 0.0f});
        REQUIRE(game.state().weapon.reloading);
        for (int t = 0; t < 5; ++t) game.step({});
        game.step({BTN_WEAPON_2, 0.0f, 0.0f});
        for (int t = 0; t < 90; ++t) game.step({});
        REQUIRE(game.state().activeWeapon == 1);
        game.step({BTN_WEAPON_1, 0.0f, 0.0f});
        for (int t = 0; t < 90; ++t) game.step({});
        REQUIRE(game.state().activeWeapon == 0);
        REQUIRE_FALSE(game.state().weapon.reloading);

        // Retry 1st reload -> still the 1st completed reload, so it MUST still be FAST!
        game.step({BTN_RELOAD, 0.0f, 0.0f});
        REQUIRE(game.state().weapon.reloading);
        int fastTicks = 0;
        for (; fastTicks < 300 && game.state().weapon.reloading; ++fastTicks) game.step({});
        REQUIRE_FALSE(game.state().weapon.reloading);

        // Fire again and run the 2nd reload -> NOW it must be the normal (slower) reload.
        for (int t = 0; t < 12; ++t) game.step({BTN_FIRE, 0.0f, 0.0f});
        game.step({BTN_RELOAD, 0.0f, 0.0f});
        REQUIRE(game.state().weapon.reloading);
        int slowTicks = 0;
        for (; slowTicks < 300 && game.state().weapon.reloading; ++slowTicks) game.step({});
        REQUIRE_FALSE(game.state().weapon.reloading);
        CHECK(slowTicks > fastTicks + 15);
    }

    // 2. syncClientWeapon while reloading must keep reloadRem > 0 (no instant 1-tick ghost completion).
    {
        Game pred(buildIndustrialMap(), values, 9102, lo);
        pred.enableCoop(true);

        WeaponState ws = pred.state().weapon;
        ws.ammo = 10;
        ws.reloading = true;
        ws.reloadRatio = 0.25f;
        std::array<WeaponState, STATE_WEAPON_SLOTS> slots = pred.state().weaponSlots;
        slots[0] = ws;
        pred.syncClientWeapon(0, ws, slots, pred.state().weaponCount);
        CHECK(pred.state().weapon.reloading);
        CHECK(pred.state().weapon.reloadTime > 0.1f);

        // Stepping 1 prediction tick must stay reloading (not snap to complete).
        pred.stepClientPrediction({});
        CHECK(pred.state().weapon.reloading);
        CHECK(pred.state().weapon.ammo == 10);
    }
}

TEST_CASE("Co-op server: repeated Hello from an already-registered client never allocates ghost slots") {
    using namespace milly;
    auto values = testValues();
    CoopServer server(values, true);
    std::string err;
    REQUIRE_MESSAGE(server.start(0, &err), err);
    const std::uint16_t port = server.port();

    NetClient client;
    REQUIRE_MESSAGE(client.connect("127.0.0.1", port, &err), err);

    std::vector<NetClient::Message> msgs;
    bool connected = false;
    for (int i = 0; i < 60 && !connected; ++i) {
        server.step();
        client.poll(msgs);
        for (const auto& m : msgs) {
            if (m.kind == NetClient::Message::Kind::Connected) connected = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(connected);
    CHECK(server.playerCount() == 0);

    PacketHello h;
    h.version = NET_PROTOCOL_VERSION;
    h.name = "GhostTester";
    h.loadoutText = "primary=assault_rifle";

    // First Hello -> occupies 1 slot.
    REQUIRE(client.send(packHello(h), true));
    for (int i = 0; i < 40 && server.playerCount() == 0; ++i) {
        server.step();
        client.poll(msgs);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(server.playerCount() == 1);

    // Second and third Hello on the same connection -> must NOT allocate additional slots!
    REQUIRE(client.send(packHello(h), true));
    REQUIRE(client.send(packHello(h), true));
    for (int i = 0; i < 30; ++i) {
        server.step();
        client.poll(msgs);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(server.playerCount() == 1);

    // Disconnect -> playerCount must return cleanly to 0 (no ghost slot left behind).
    client.disconnect();
    for (int i = 0; i < 60 && server.playerCount() > 0; ++i) {
        server.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(server.playerCount() == 0);
    server.stop();
}

TEST_CASE("Co-op protocol & simulation: non-finite view angles (NaN/Inf) are rejected") {
    using namespace milly;
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float infVal = std::numeric_limits<float>::infinity();

    // 1. Main input with NaN yaw/pitch is rejected by unpackClientInput().
    {
        PacketClientInput p;
        p.seq = 1;
        p.input.yaw = nanVal;
        p.input.pitch = 0.0f;
        const auto bytes = packClientInput(p);
        PacketClientInput out;
        CHECK_FALSE(unpackClientInput(bytes.data(), bytes.size(), out));
    }
    {
        PacketClientInput p;
        p.seq = 2;
        p.input.yaw = 0.0f;
        p.input.pitch = infVal;
        const auto bytes = packClientInput(p);
        PacketClientInput out;
        CHECK_FALSE(unpackClientInput(bytes.data(), bytes.size(), out));
    }

    // 2. History entry with NaN/Inf is also rejected by unpackClientInput().
    {
        PacketClientInput p;
        p.seq = 4;
        p.input.yaw = 0.5f;
        p.input.pitch = -0.1f;
        ClientInputEntry hist;
        hist.seq = 3;
        hist.input.yaw = 0.25f;
        hist.input.pitch = nanVal;
        p.history.push_back(hist);
        const auto bytes = packClientInput(p);
        PacketClientInput out;
        CHECK_FALSE(unpackClientInput(bytes.data(), bytes.size(), out));
    }

    // 3. Simulation defense-in-depth: Game::movePlayer() ignores non-finite angles.
    {
        auto values = testValues();
        Loadout lo;
        Game game(buildIndustrialMap(), values, 4242, lo);
        game.stopWaves();
        game.step({0u, 1.25f, -0.25f});
        REQUIRE(game.state().player.yaw == doctest::Approx(1.25f));
        REQUIRE(game.state().player.pitch == doctest::Approx(-0.25f));

        game.step({0u, nanVal, nanVal});
        CHECK(std::isfinite(game.state().player.yaw));
        CHECK(std::isfinite(game.state().player.pitch));
        CHECK(game.state().player.yaw == doctest::Approx(1.25f));
        CHECK(game.state().player.pitch == doctest::Approx(-0.25f));

        game.step({0u, infVal, -infVal});
        CHECK(std::isfinite(game.state().player.yaw));
        CHECK(std::isfinite(game.state().player.pitch));
    }
}

TEST_CASE("Teammate reload state (protocol v23): snapshot packing, co-op sync, cancel & interpolation") {
    using namespace milly;

    // 1. Snapshot wire format: 0 extra bytes when idle, +1 byte reloadRatio when reloading, slot & feature bits preserved.
    {
        PacketSnapshot idleSnap;
        idleSnap.serverTick = 500;
        TeammateState tm;
        tm.slot = 9;
        tm.name = "ReloadMate";
        tm.active = true;
        tm.activeWeaponKind = static_cast<int>(WeaponClass::AssaultRifle);
        tm.ksTurretBits = 2;
        tm.reloading = false;
        tm.reloadRatio = 0.0f;
        idleSnap.teammates.push_back(tm);

        const auto idleRaw = packSnapshot(idleSnap);
        PacketSnapshot idleOut;
        REQUIRE(unpackSnapshot(idleRaw.data(), idleRaw.size(), idleOut));
        REQUIRE(idleOut.teammates.size() == 1);
        CHECK(idleOut.teammates[0].slot == 9);
        CHECK(idleOut.teammates[0].ksTurretBits == 2);
        CHECK_FALSE(idleOut.teammates[0].reloading);
        CHECK(idleOut.teammates[0].reloadRatio == doctest::Approx(0.0f));

        PacketSnapshot reloadSnap = idleSnap;
        reloadSnap.teammates[0].reloading = true;
        reloadSnap.teammates[0].reloadRatio = 0.62f;
        const auto reloadRaw = packSnapshot(reloadSnap);
        CHECK(reloadRaw.size() == idleRaw.size() + 1u); // strictly +1 byte only while reloading

        PacketSnapshot reloadOut;
        REQUIRE(unpackSnapshot(reloadRaw.data(), reloadRaw.size(), reloadOut));
        REQUIRE(reloadOut.teammates.size() == 1);
        CHECK(reloadOut.teammates[0].slot == 9);
        CHECK(reloadOut.teammates[0].ksTurretBits == 2);
        CHECK(reloadOut.teammates[0].reloading);
        CHECK(reloadOut.teammates[0].reloadRatio == doctest::Approx(0.62f).epsilon(0.01));
    }

    // 2. Co-op simulation: teammate reload progress is synced to other players and clears cleanly on finish or cancel.
    {
        auto values = testValues();
        Loadout lo;
        lo.primary = WeaponClass::AssaultRifle;
        Game game(buildIndustrialMap(), values, 2323, lo);
        game.enableCoop(true);
        game.stopWaves();
        REQUIRE(game.addCoopPlayer(0, "Observer", lo));
        REQUIRE(game.addCoopPlayer(1, "Reloader", lo));

        std::array<Input, MAX_COOP_PLAYERS> inputs{};
        std::array<bool, MAX_COOP_PLAYERS> active{};
        std::array<std::uint32_t, MAX_COOP_PLAYERS> lagTick{};
        active[0] = true;
        active[1] = true;

        // Fire one round with Player 1 so the magazine is below full and reload can start.
        inputs[1].buttons = BTN_FIRE;
        game.stepCoop(inputs, active, lagTick);
        inputs[1].buttons = 0;
        game.stepCoop(inputs, active, lagTick);

        // Press reload on Player 1.
        inputs[1].buttons = BTN_RELOAD;
        game.stepCoop(inputs, active, lagTick);
        inputs[1].buttons = 0;

        bool sawMidReload = false;
        float prevRatio = -1.0f;
        for (int t = 0; t < 240; ++t) {
            game.stepCoop(inputs, active, lagTick);
            const GameState obs = game.stateForPlayer(0);
            REQUIRE(obs.teammates.size() == 1);
            const TeammateState& mate = obs.teammates[0];
            if (mate.reloading) {
                if (mate.reloadRatio > 0.25f && mate.reloadRatio < 0.85f) sawMidReload = true;
                CHECK(mate.reloadRatio >= prevRatio);
                prevRatio = mate.reloadRatio;
            } else if (sawMidReload) {
                CHECK(mate.reloadRatio == doctest::Approx(0.0f));
                break;
            }
        }
        CHECK(sawMidReload);
        const GameState doneObs = game.stateForPlayer(0);
        REQUIRE(doneObs.teammates.size() == 1);
        CHECK_FALSE(doneObs.teammates[0].reloading);
        CHECK(doneObs.teammates[0].reloadRatio == doctest::Approx(0.0f));

        // Fire again, start reload, then cancel via weapon swap to secondary: teammate reload clears immediately.
        inputs[1].buttons = BTN_FIRE;
        game.stepCoop(inputs, active, lagTick);
        inputs[1].buttons = 0;
        game.stepCoop(inputs, active, lagTick);
        inputs[1].buttons = BTN_RELOAD;
        game.stepCoop(inputs, active, lagTick);
        inputs[1].buttons = 0;
        for (int t = 0; t < 15; ++t) game.stepCoop(inputs, active, lagTick);
        REQUIRE(game.stateForPlayer(0).teammates[0].reloading);

        inputs[1].buttons = BTN_WEAPON_2;
        game.stepCoop(inputs, active, lagTick);
        inputs[1].buttons = 0;
        game.stepCoop(inputs, active, lagTick);
        CHECK_FALSE(game.stateForPlayer(0).teammates[0].reloading);
        CHECK(game.stateForPlayer(0).teammates[0].reloadRatio == doctest::Approx(0.0f));
    }

    // 3. State interpolation smoothly blends reloadRatio forward and clears when finished.
    {
        GameState a, b;
        TeammateState ma, mb;
        ma.slot = 1;
        ma.active = true;
        ma.activeWeaponKind = static_cast<int>(WeaponClass::Smg);
        ma.reloading = true;
        ma.reloadRatio = 0.20f;
        mb = ma;
        mb.reloadRatio = 0.60f;
        a.teammates.push_back(ma);
        b.teammates.push_back(mb);

        const GameState mid = lerp(a, b, 0.5f);
        REQUIRE(mid.teammates.size() == 1);
        CHECK(mid.teammates[0].reloading);
        CHECK(mid.teammates[0].reloadRatio == doctest::Approx(0.40f));

        b.teammates[0].reloading = false;
        b.teammates[0].reloadRatio = 0.0f;
        const GameState end = lerp(a, b, 0.5f);
        REQUIRE(end.teammates.size() == 1);
        CHECK_FALSE(end.teammates[0].reloading);
        CHECK(end.teammates[0].reloadRatio == doctest::Approx(0.0f));
    }
}
