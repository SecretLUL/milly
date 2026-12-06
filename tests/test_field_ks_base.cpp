// Base scaffold 29.11.2026 (Worker "basis"): 3 new field equipment & 5 new killstreaks.
// Checks IDs (loadout text roundtrip), sortKillstreaks, unlock levels, load & validate values,
// net protocol v14 (field kind 3 bits, killstreak counter > 255, group blocks, teammate bits) and
// worst-case packet sizes (Snapshot < 1350 B, dedicated FeldKsWorld packet < 1350 B).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/coop_server.h"
#include "core/net.h"

#include <chrono>
#include <set>
#include <string>
#include <thread>

using namespace milly;
using namespace test_helpers;

TEST_CASE("Base scaffold Field & Killstreaks: all IDs roundtrip, numeric values unchanged") {
    // Existing numeric values are stored in save files/loadouts: never shift them.
    CHECK(static_cast<int>(FieldUpgradeKind::AmmoBox) == 0);
    CHECK(static_cast<int>(FieldUpgradeKind::PlateBox) == 1);
    CHECK(static_cast<int>(KillstreakKind::Uav) == 0);
    CHECK(static_cast<int>(KillstreakKind::MortarStrike) == 1);
    CHECK(static_cast<int>(KillstreakKind::Overdrive) == 2);
    CHECK(FIELD_COUNT == 5);
    CHECK(KILLSTREAK_COUNT == 8);

    std::set<std::string> fieldIds, fieldIcons;
    for (int i = 0; i < FIELD_COUNT; ++i) {
        const auto kind = static_cast<FieldUpgradeKind>(i);
        const std::string id = fieldUpgradeId(kind);
        CHECK(fieldUpgradeFromId(id) == kind);
        CHECK(std::string(fieldUpgradeInfo(kind).id) == id);
        fieldIds.insert(id);
        fieldIcons.insert(fieldUpgradeInfo(kind).icon);
        // Loadout text roundtrip
        Loadout l;
        l.field = kind;
        CHECK(loadoutFromText(toText(l)).field == kind);
    }
    CHECK(fieldIds.size() == static_cast<std::size_t>(FIELD_COUNT));
    CHECK(fieldIcons.size() == static_cast<std::size_t>(FIELD_COUNT));

    std::set<std::string> ksIds, ksIcons;
    for (int i = 0; i < KILLSTREAK_COUNT; ++i) {
        const auto kind = static_cast<KillstreakKind>(i);
        const std::string id = killstreakId(kind);
        CHECK(killstreakFromId(id) == kind);
        CHECK(killstreakInfo(kind).kind == kind);
        CHECK(std::string(killstreakInfo(kind).id) == id);
        ksIds.insert(id);
        ksIcons.insert(killstreakInfo(kind).icon);
    }
    CHECK(ksIds.size() == static_cast<std::size_t>(KILLSTREAK_COUNT));
    CHECK(ksIcons.size() == static_cast<std::size_t>(KILLSTREAK_COUNT));
    // Legacy ID "mortar" (before workbench redesign) still applies.
    CHECK(killstreakFromId("mortar") == KillstreakKind::MortarStrike);

    // Three new killstreaks in the slots: loadout text roundtrip.
    Loadout l;
    l.killstreaks = {KillstreakKind::JuggernautSuit, KillstreakKind::JammerPulse, KillstreakKind::Napalm};
    const std::string text = toText(l);
    CHECK(text.find("killstreaks=juggernaut,jammer_pulse,napalm") != std::string::npos);
    CHECK(loadoutFromText(text).killstreaks == l.killstreaks);
    l.killstreaks = {KillstreakKind::PlayerSentry, KillstreakKind::HunterDrones, KillstreakKind::Uav};
    CHECK(loadoutFromText(toTextEquipped(l)).killstreaks == l.killstreaks);
}

TEST_CASE("Base scaffold Field & Killstreaks: sortKillstreaks and setKillstreakSlot with new kinds") {
    // Duplicates are replaced (by the first unused kind), valid new kinds stay in their slot.
    std::array<KillstreakKind, KILLSTREAK_SLOTS> ks = {KillstreakKind::Napalm, KillstreakKind::Napalm,
                                                        KillstreakKind::PlayerSentry};
    CHECK(sortKillstreaks(ks) == 1);
    CHECK(ks[0] == KillstreakKind::Napalm);
    CHECK(ks[1] == KillstreakKind::Uav);
    CHECK(ks[2] == KillstreakKind::PlayerSentry);
    // Invalid number (e.g. from a corrupted save) is replaced.
    ks = {static_cast<KillstreakKind>(200), KillstreakKind::JuggernautSuit, KillstreakKind::Uav};
    CHECK(sortKillstreaks(ks) == 1);
    CHECK(ks[0] == KillstreakKind::MortarStrike);

    Loadout l;
    setKillstreakSlot(l, 0, KillstreakKind::HunterDrones);
    CHECK(l.killstreaks[0] == KillstreakKind::HunterDrones);
    setKillstreakSlot(l, 2, KillstreakKind::HunterDrones); // swaps with slot 0
    CHECK(l.killstreaks[2] == KillstreakKind::HunterDrones);
    CHECK(l.killstreaks[0] == KillstreakKind::Overdrive);
    std::set<KillstreakKind> unique(l.killstreaks.begin(), l.killstreaks.end());
    CHECK(unique.size() == 3);
}

TEST_CASE("Base scaffold Field & Killstreaks: load values, kill counts without ties, unlock levels") {
    const auto values = loadTestValues();
    const KillstreakValues& ks = values->killstreaks;
    // Tuned killstreak values (unique kill counts, no ties).
    CHECK(ks.jammerPulse.kills == 8);
    CHECK(ks.sentry.kills == 10);
    CHECK(ks.drones.kills == 14);
    CHECK(ks.napalm.kills == 11);
    CHECK(ks.juggernaut.kills == 20);
    std::set<int> kills;
    for (int i = 0; i < KILLSTREAK_COUNT; ++i) {
        const int n = killstreakKills(ks, static_cast<KillstreakKind>(i));
        CHECK(n > 0);
        kills.insert(n);
    }
    CHECK(kills.size() == static_cast<std::size_t>(KILLSTREAK_COUNT)); // no ties
    CHECK(values->medicStation.radius == doctest::Approx(4.5f));
    CHECK(values->medicStation.duration == doctest::Approx(19.0f));
    CHECK(values->specialMagazine.damageFactor == doctest::Approx(1.37f));
    CHECK(values->field.cooldownAdrenaline == doctest::Approx(150.0f));
    CHECK(ks.sentry.duration == doctest::Approx(45.0f));
    CHECK(ks.sentry.ammo == 120);
    CHECK(ks.sentry.hp == doctest::Approx(450.0f));
    CHECK(ks.drones.count == 5);
    CHECK(ks.mortarDamage == doctest::Approx(500.0f));
    CHECK(ks.mortarRadius == doctest::Approx(7.5f));
    CHECK(ks.mortarSpread == doctest::Approx(4.5f));
    CHECK(ks.overdriveDamageFactor == doctest::Approx(1.30f));
    CHECK(ks.overdriveSpeedFactor == doctest::Approx(1.25f));
    CHECK(ks.overdriveFireRateFactor == doctest::Approx(1.30f));
    CHECK(ks.overdriveReloadFactor == doctest::Approx(0.70f));
    CHECK(ks.overdriveRecoilFactor == doctest::Approx(0.70f));
    CHECK(ks.napalm.length == doctest::Approx(28.0f));
    CHECK(ks.napalm.width == doctest::Approx(8.5f));
    CHECK(ks.napalm.damagePerSec == doctest::Approx(80.0f));
    CHECK(ks.napalm.duration == doctest::Approx(12.0f));
    CHECK(ks.juggernaut.ammo == 450);
    CHECK(ks.juggernaut.fireRate == doctest::Approx(1400.0f));
    CHECK(ks.juggernaut.spread == doctest::Approx(1.8f));
    CHECK(ks.jammerPulse.debuffDuration == doctest::Approx(15.0f));
    for (int i = 0; i < FIELD_COUNT; ++i) {
        CHECK(fieldUpgradeCooldownSec(values->field, static_cast<FieldUpgradeKind>(i)) >= 1.0f);
    }

    // Unlock levels: existing entries unchanged, new ones later.
    const ProgressValues& pv = values->progress;
    CHECK(pv.fieldUnlockLevel[0] == 1);
    CHECK(pv.fieldUnlockLevel[1] == 17);
    for (int i = 2; i < FIELD_COUNT; ++i) CHECK(pv.fieldUnlockLevel[static_cast<std::size_t>(i)] > 1);
    for (int i = 0; i < 3; ++i) CHECK(pv.killstreakUnlockLevel[static_cast<std::size_t>(i)] == 1);
    for (int i = 3; i < KILLSTREAK_COUNT; ++i) CHECK(pv.killstreakUnlockLevel[static_cast<std::size_t>(i)] > 1);

    // A fresh save (level 1) cannot use the new items yet: effectiveLoadout replaces them.
    Progress fresh;
    CHECK_FALSE(isKillstreakUnlocked(*values, fresh, KillstreakKind::JuggernautSuit));
    CHECK(isKillstreakUnlocked(*values, fresh, KillstreakKind::Uav));
    Loadout l;
    l.field = FieldUpgradeKind::EmergencyAdrenaline;
    l.killstreaks = {KillstreakKind::JuggernautSuit, KillstreakKind::Napalm, KillstreakKind::Uav};
    const Loadout eff = effectiveLoadout(l, *values, &fresh);
    CHECK(eff.field == FieldUpgradeKind::AmmoBox);
    for (KillstreakKind k : eff.killstreaks) CHECK(isKillstreakUnlocked(*values, fresh, k));
    CHECK(eff.killstreaks[2] == KillstreakKind::Uav);
    // With enough XP everything stays.
    Progress pro;
    pro.playerXp = 100000000;
    const Loadout eff2 = effectiveLoadout(l, *values, &pro);
    CHECK(eff2.field == FieldUpgradeKind::EmergencyAdrenaline);
    CHECK(eff2.killstreaks == l.killstreaks);
}

TEST_CASE("Base scaffold Field & Killstreaks: value validation reports tie in kill counts") {
    std::string playerToml = readConfigFile("player.toml");
    const std::size_t secPos = playerToml.find("[ks_sentry]");
    REQUIRE(secPos != std::string::npos);
    const std::size_t pos = playerToml.find("10", secPos);
    REQUIRE(pos != std::string::npos);
    playerToml.replace(pos, 2, "8"); // same as Jammer Pulse
    std::string error;
    const std::string waves = readConfigFile("waves.toml");
    const std::string perks = readConfigFile("perks.toml");
    const std::string progress = readConfigFile("progress.toml");
    const auto v = loadValuesFromText(playerToml, readConfigFile("weapons.toml"), readConfigFile("enemies.toml"),
                                      readConfigFile("attachments.toml"), &error, &waves, &perks, &progress);
    CHECK_FALSE(v.has_value());
    CHECK(error.find("same number of kills") != std::string::npos);
}

TEST_CASE("Base scaffold Field & Killstreaks: protocol v14 local player, teammate bits, counter > 255") {
    PacketSnapshot snap;
    snap.serverTick = 77;
    snap.waves.phase = WavePhase::Combat;
    snap.player.fieldKind = static_cast<std::uint8_t>(FieldUpgradeKind::EmergencyAdrenaline);
    snap.player.killstreak = 300;
    snap.player.streakReadyMask = 0x05;
    snap.player.fieldExtra.specialMagRounds = 30;
    snap.player.fieldExtra.adrenalineShieldRem = 1.5f;
    snap.player.fieldExtra.inHealRing = true;
    snap.player.ksAirstrike.napalmAiming = true;
    snap.player.ksAirstrike.napalmTargetValid = true;
    snap.player.ksAirstrike.napalmTargetPos = {12.5f, 0.0f, -8.25f};
    snap.player.ksAirstrike.napalmDir = 1.2f;
    snap.player.ksTurret.sentryPreview = true;
    snap.player.ksTurret.previewClear = true; // Wave 2 turret: all fields in 1 byte
    snap.player.ksTurret.hint = KS_TURRET_HINT_AIRSPACE_FULL;
    snap.player.ksJuggernaut.suitActive = true;
    snap.player.ksJuggernaut.ammo = 250;
    snap.player.ksJuggernaut.armor = 600.0f;
    snap.player.ksJuggernaut.armorMax = 600.0f;
    snap.player.ksJuggernaut.spinUp = 1.0f;
    snap.player.ksJuggernaut.firing = true; // Wave 2 juggernaut: bit 1 in existing flags byte (0 B extra)
    snap.hasFieldKs = true;
    TeammateState tm;
    tm.slot = 3;
    tm.name = "Bravo";
    tm.fieldNewBits = 3;
    tm.ksAirstrikeBits = 1;
    tm.ksTurretBits = 2;
    tm.ksJuggernautBits = 3;
    snap.teammates.push_back(tm);

    const auto raw = packSnapshot(snap);
    PacketSnapshot r;
    REQUIRE(unpackSnapshot(raw.data(), raw.size(), r));
    CHECK(r.player.fieldKind == static_cast<std::uint8_t>(FieldUpgradeKind::EmergencyAdrenaline));
    CHECK(r.player.killstreak == 300);
    CHECK(r.player.streakReadyMask == 0x05);
    CHECK(r.player.fieldExtra.specialMagRounds == 30);
    CHECK(r.player.fieldExtra.adrenalineShieldRem == doctest::Approx(1.5f));
    CHECK(r.player.fieldExtra.inHealRing);
    CHECK(r.player.ksAirstrike.napalmAiming);
    CHECK(r.player.ksAirstrike.napalmTargetValid);
    CHECK(r.player.ksAirstrike.napalmTargetPos.x == doctest::Approx(12.5f));
    CHECK(r.player.ksAirstrike.napalmDir == doctest::Approx(1.2f).epsilon(0.001));
    CHECK(r.player.ksTurret.sentryPreview);
    CHECK(r.player.ksTurret.previewClear);
    CHECK(r.player.ksTurret.hint == KS_TURRET_HINT_AIRSPACE_FULL);
    CHECK(r.player.ksJuggernaut.suitActive);
    CHECK(r.player.ksJuggernaut.ammo == 250);
    CHECK(r.player.ksJuggernaut.armor == doctest::Approx(600.0f));
    CHECK(r.player.ksJuggernaut.firing); // Wave 2 juggernaut
    CHECK(r.hasFieldKs);
    REQUIRE(r.teammates.size() == 1);
    CHECK(r.teammates[0].fieldNewBits == 3);
    CHECK(r.teammates[0].ksAirstrikeBits == 1);
    CHECK(r.teammates[0].ksTurretBits == 2);
    CHECK(r.teammates[0].ksJuggernautBits == 3);

    // Without effect, the group blocks cost nothing except the single flags3 byte.
    PacketSnapshot emptySnap;
    emptySnap.player.fieldKind = 4;
    PacketSnapshot emptyR;
    const auto rawEmpty = packSnapshot(emptySnap);
    REQUIRE(unpackSnapshot(rawEmpty.data(), rawEmpty.size(), emptyR));
    CHECK(emptyR.player.fieldKind == 4);
    CHECK(emptyR.player.fieldExtra == FieldExtraPlayer{});
    CHECK(emptyR.player.ksJuggernaut == KsJuggernautPlayer{});
    CHECK_FALSE(emptyR.hasFieldKs);
}

TEST_CASE("Base scaffold Field & Killstreaks: worst-case 10-player boss snapshot with all new fields < 1350 B") {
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
        TeammateState tm;
        tm.slot = p;
        tm.name = "Team" + std::to_string(p);
        tm.pos = {static_cast<float>(p) * 2.0f, 0.0f, -3.0f};
        tm.vel = {1.5f, 0.0f, -0.5f};
        tm.health = 150.0f;
        tm.healthMax = 150.0f;
        tm.armor = 180.0f;
        tm.armorMax = 180.0f;
        tm.sparePlates = 3;
        tm.kills = p * 7;
        tm.pingMs = 20 + p;
        tm.active = true;
        tm.fieldNewBits = 3;
        tm.ksAirstrikeBits = 1;
        tm.ksTurretBits = 1;
        tm.ksJuggernautBits = 3;
        snap.teammates.push_back(tm);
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
    // All new fields of the local player simultaneously (in reality never all at once).
    snap.player.fieldKind = 2;
    snap.player.killstreak = 999;
    snap.player.fieldExtra.specialMagRounds = 200;
    snap.player.fieldExtra.adrenalineShieldRem = 1.5f;
    snap.player.fieldExtra.reviveFraction = 0.5f;
    snap.player.fieldExtra.inHealRing = true;
    snap.player.ksAirstrike.napalmAiming = true;
    snap.player.ksTurret.sentryPreview = true;
    snap.player.ksTurret.previewClear = true; // Wave 2 turret: still exactly 1 byte
    snap.player.ksTurret.hint = KS_TURRET_HINT_AIRSPACE_FULL;
    snap.player.ksJuggernaut.suitActive = true;
    snap.player.ksJuggernaut.ammo = 250;
    snap.player.ksJuggernaut.armor = 600.0f;
    snap.player.ksJuggernaut.armorMax = 600.0f;
    snap.player.ksJuggernaut.spinUp = 1.0f;
    snap.player.ksJuggernaut.remaining = 30.0f;
    snap.player.ksJuggernaut.firing = true; // Wave 2 juggernaut: no extra byte (bit in flags byte)
    snap.hasFieldKs = true;

    const auto raw = packSnapshot(snap);
    MESSAGE("Protocol v14 10-player boss snapshot (9 teammates + 25 enemies + VEX + all new fields): " << raw.size()
                                                                                                      << " bytes");
    CHECK(raw.size() < 1350);
    PacketSnapshot r;
    REQUIRE(unpackSnapshot(raw.data(), raw.size(), r));
    CHECK(r.teammates.size() == 9);
    CHECK(r.player.killstreak == 999);
    CHECK(r.player.ksJuggernaut.remaining == doctest::Approx(30.0f));
    CHECK(r.player.ksJuggernaut.firing); // Wave 2 juggernaut
}

TEST_CASE("Base scaffold Field & Killstreaks: PacketFieldKsWorld worst case (all lists full) < 1350 B") {
    PacketFieldKsWorld p;
    p.serverTick = 1234;
    FieldKsWorld& w = p.world;
    CHECK(w.empty());
    for (std::size_t i = 0; i < MAX_MEDIC_STATIONS; ++i) {
        MedicStation st;
        st.owner = static_cast<std::int8_t>(i);
        st.pos = {static_cast<float>(i), 0.0f, 2.0f};
        st.yaw = 0.5f;
        st.age = 3.0f;
        st.duration = 19.0f;
        st.health = 250.0f;
        w.field.stations.push_back(st);
    }
    w.airstrike.jammerIncoming = 1.2f;
    w.airstrike.jammerRemaining = 15.0f;
    w.airstrike.jammerOwner = 4;
    w.airstrike.jammerMask.assign(MAX_JAMMER_MASK_BYTES, 0xFFu); // Wave 2 airstrike: full enemy mask (256 slots)
    for (std::size_t i = 0; i < MAX_NAPALM_ZONES; ++i) {
        NapalmZone f;
        f.owner = static_cast<std::int8_t>(i);
        f.center = {10.0f, 0.0f, static_cast<float>(i) * 5.0f};
        f.dir = -0.75f;
        f.length = 22.0f;
        f.width = 6.0f;
        f.warning = 0.8f;
        f.age = 4.0f;
        f.duration = 12.0f;
        w.airstrike.napalm.push_back(f);
    }
    for (std::size_t i = 0; i < MAX_PLAYER_SENTRIES; ++i) {
        PlayerSentry s;
        s.id = static_cast<std::uint16_t>(100 + i);
        s.owner = static_cast<std::int8_t>(i);
        s.pos = {-5.0f, 0.0f, static_cast<float>(i)};
        s.yaw = 2.0f;
        s.pitch = -0.1f;
        s.health = 300.0f;
        s.healthMax = 400.0f;
        s.ammo = 120;
        s.remaining = 40.0f;
        s.deployFraction = 1.0f;
        s.targetEnemy = 55;
        s.muzzleFlash = 0.5f;
        w.turret.sentries.push_back(s);
    }
    for (std::size_t i = 0; i < MAX_HUNTER_DRONES; ++i) {
        HunterDrone d;
        d.id = static_cast<std::uint16_t>(500 + i);
        d.owner = static_cast<std::int8_t>(i % 10);
        d.pos = {1.0f, 6.0f, static_cast<float>(i)};
        d.vel = {0.0f, -2.0f, 14.0f};
        d.targetEnemy = static_cast<std::int16_t>(i);
        d.phase = 2;
        d.age = 3.3f;
        w.turret.drones.push_back(d);
    }
    CHECK_FALSE(w.empty());

    const auto raw = packFieldKsWorld(p);
    MESSAGE("Protocol v14 FieldKsWorld packet worst case (10 stations, Jammer Pulse, 6 Napalm, 10 Sentries, 15 Drones): "
            << raw.size() << " bytes");
    CHECK(raw.size() < 1350);

    PacketFieldKsWorld r;
    REQUIRE(unpackFieldKsWorld(raw.data(), raw.size(), r));
    CHECK(r.serverTick == 1234);
    REQUIRE(r.world.field.stations.size() == MAX_MEDIC_STATIONS);
    CHECK(r.world.field.stations[3].pos.x == doctest::Approx(3.0f));
    CHECK(r.world.field.stations[3].duration == doctest::Approx(19.0f));
    CHECK(r.world.airstrike.jammerRemaining == doctest::Approx(15.0f));
    CHECK(r.world.airstrike.jammerOwner == 4);
    CHECK(r.world.airstrike.jammerMask.size() == MAX_JAMMER_MASK_BYTES); // Wave 2 airstrike
    REQUIRE(r.world.airstrike.napalm.size() == MAX_NAPALM_ZONES);
    CHECK(r.world.airstrike.napalm[2].length == doctest::Approx(22.0f));
    REQUIRE(r.world.turret.sentries.size() == MAX_PLAYER_SENTRIES);
    CHECK(r.world.turret.sentries[7].ammo == 120);
    CHECK(r.world.turret.sentries[7].targetEnemy == 55);
    REQUIRE(r.world.turret.drones.size() == MAX_HUNTER_DRONES);
    CHECK(r.world.turret.drones[9].vel.z == doctest::Approx(14.0f));

    // Empty world: header only (tick + mask).
    PacketFieldKsWorld emptyPkt;
    const auto rawEmpty = packFieldKsWorld(emptyPkt);
    CHECK(rawEmpty.size() == 6u);
}

TEST_CASE("Integration Field & Killstreaks: kill feed carries killstreak kind without protocol change or extra byte") {
    // Kill feed icon (Board #35): for KillSource::Killstreak, KillstreakKind is stored in existing `weapon` field
    // (i8 in Event packet). Same packet size as before (-1), exact roundtrip, protocol stays v16.
    CHECK(NET_PROTOCOL_VERSION == 20); // v20: Napalm Tactical Map Tablet strike order in PacketClientInput
    PacketEvents oldPkt;
    oldPkt.serverTick = 77;
    KillFeedEntry km;
    km.source = KillSource::Killstreak;
    km.weapon = -1;
    km.enemy = EnemyType::Sniper;
    oldPkt.killFeed.push_back(km);
    const std::size_t sizeOld = packEvent(oldPkt).size();
    for (const KillstreakKind kind : {KillstreakKind::MortarStrike, KillstreakKind::PlayerSentry, KillstreakKind::HunterDrones,
                                      KillstreakKind::Napalm, KillstreakKind::JuggernautSuit}) {
        PacketEvents p = oldPkt;
        p.killFeed[0].weapon = static_cast<int>(kind);
        const auto raw = packEvent(p);
        CHECK(raw.size() == sizeOld);
        PacketEvents r;
        REQUIRE(unpackEvent(raw.data(), raw.size(), r));
        REQUIRE(r.killFeed.size() == 1u);
        CHECK(r.killFeed[0].source == KillSource::Killstreak);
        CHECK(r.killFeed[0].weapon == static_cast<int>(kind));
    }
}

TEST_CASE("Integration Field & Killstreaks: CoopServer test option (--test-killserien-bereit / --test-gegner) for 2nd client") {
    auto values = loadTestValues();
    CoopServer server(values, true);
    CHECK_FALSE(server.testOptions().killstreaksReady);
    CHECK_FALSE(server.testOptions().testEnemies);
    server.setTestOptions({true, true});

    std::string error;
    constexpr std::uint16_t TEST_PORT = 27976;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &error), error);

    NetClient host, guest;
    REQUIRE_MESSAGE(host.connect("127.0.0.1", TEST_PORT, &error), error);
    REQUIRE_MESSAGE(guest.connect("127.0.0.1", TEST_PORT, &error), error);

    bool hostRound = false, guestRound = false;
    bool hostSnapReady = false, guestSnapReady = false;
    int hostSlot = -1, guestSlot = -1;
    PacketSnapshot hostSnap, guestSnap;
    PacketFieldKsWorld hostFieldKs;
    bool hostHasFieldKs = false;
    std::uint32_t hostSeq = 1, guestSeq = 1;
    std::vector<NetClient::Message> msgs;

    auto pump = [&](NetClient& c, const char* name, const char* build, bool& round, int& slot, PacketSnapshot& snap,
                    bool& snapReady, PacketFieldKsWorld* fkOut, bool* fkReady) {
        c.poll(msgs);
        for (const auto& m : msgs) {
            if (m.kind == NetClient::Message::Kind::Connected) {
                PacketHello h;
                h.name = name;
                h.loadoutText = build;
                c.send(packHello(h), true);
            } else if (m.kind == NetClient::Message::Kind::Packet) {
                if (m.packetKind == PacketKind::Welcome) {
                    PacketWelcome wk;
                    REQUIRE(unpackWelcome(m.data.data(), m.data.size(), wk));
                    REQUIRE(wk.accepted);
                    slot = wk.ownSlot;
                    PacketLobbyAction a;
                    a.ready = true;
                    c.send(packLobbyAction(a), true);
                } else if (m.packetKind == PacketKind::RoundStart) {
                    round = true;
                } else if (m.packetKind == PacketKind::Snapshot) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(m.data.data(), m.data.size(), sn)) {
                        snap = std::move(sn);
                        snapReady = true;
                    }
                } else if (m.packetKind == PacketKind::FieldKsWorld && fkOut && fkReady) {
                    PacketFieldKsWorld fk;
                    if (unpackFieldKsWorld(m.data.data(), m.data.size(), fk)) {
                        *fkOut = std::move(fk);
                        *fkReady = true;
                    }
                }
            }
        }
    };

    auto tick = [&](std::uint32_t guestKeys) {
        if (hostRound) {
            PacketClientInput ce;
            ce.seq = hostSeq++;
            ce.input.yaw = PI;
            host.send(packClientInput(ce), false);
        }
        if (guestRound) {
            PacketClientInput ce;
            ce.seq = guestSeq++;
            ce.input.buttons = guestKeys;
            ce.input.yaw = PI;
            guest.send(packClientInput(ce), false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.step();
        pump(host, "Host", "primary=assault_rifle", hostRound, hostSlot, hostSnap, hostSnapReady, &hostFieldKs, &hostHasFieldKs);
        pump(guest, "Guest", "primary=assault_rifle;field=medic;killstreaks=sentry,napalm,juggernaut",
             guestRound, guestSlot, guestSnap, guestSnapReady, nullptr, nullptr);
    };

    for (int i = 0; i < 400 && !(hostRound && guestRound && hostSnapReady && guestSnapReady); ++i) tick(0);
    REQUIRE(hostRound);
    REQUIRE(guestRound);
    REQUIRE(guestSlot != hostSlot);

    // Guest (non-host) immediately gets full field charge, all 3 killstreaks ready, and 5 stationary test enemies.
    CHECK(guestSnap.player.streakReadyMask == 0x7u);
    CHECK(guestSnap.player.fieldCharge == doctest::Approx(1.0f));
    CHECK(guestSnap.enemies.size() == 5u);

    // Guest deploys Medic Station & selects Sentry (placement mode), then confirms via [LMB] -> Host sees both.
    for (int i = 0; i < 6; ++i) tick(BTN_STREAK_1 | BTN_FIELD_UPGRADE);
    for (int i = 0; i < 6; ++i) tick(0);
    for (int i = 0; i < 6; ++i) tick(BTN_FIRE);
    for (int i = 0; i < 30; ++i) tick(0);

    REQUIRE(hostHasFieldKs);
    CHECK(hostFieldKs.world.field.stations.size() == 1u);
    CHECK(hostFieldKs.world.turret.sentries.size() == 1u);
    CHECK((guestSnap.player.streakReadyMask & 1u) == 0u);
    CHECK(guestSnap.player.fieldCharge < 0.5f);

    guest.disconnect();
    host.disconnect();
    server.stop();
}
