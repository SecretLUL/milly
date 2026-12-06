// Group "juggernaut": Tests for the Juggernaut Suit (Minigun + bonus armor).
// This file belongs to group "juggernaut". Tested offline (game core alone), in the server's
// co-op core with two players, in client prediction (0 ms), and live over the network
// (local CoopServer on 127.0.0.1:27974 + NetClient).
#include <doctest/doctest.h>

#include "client/weapons_checker.h"
#include "client/weapon_model.h"
#include "helpers.h"
#include "core/build.h"
#include "core/coop_server.h"
#include "core/net.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map openWaveMapJugg() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

Loadout loadoutWithSuit() {
    Loadout lo;
    lo.killstreaks = {KillstreakKind::JuggernautSuit, KillstreakKind::Uav, KillstreakKind::MortarStrike};
    return lo;
}

int countKind(const std::vector<Event>& list, EventKind kind, int value = -1) {
    int n = 0;
    for (const Event& e : list) n += (e.kind == kind && (value < 0 || e.value == value)) ? 1 : 0;
    return n;
}

// Offline: ready killstreak slot 1 (Juggernaut) and trigger with the killstreak key.
void equipSuit(Game& game) {
    game.mutableState().player.streakReadyMask |= 1u;
    game.step({});
    game.step({BTN_STREAK_1, 0.0f, 0.0f});
}

struct Offline {
    std::shared_ptr<const Values> values;
    Game game;
    explicit Offline(std::shared_ptr<const Values> w, std::uint64_t seed = 15)
        : values(std::move(w)), game(openWaveMapJugg(), values, seed, loadoutWithSuit()) {
        game.stopWaves();
        game.step({});
    }
    const JuggernautSuitValues& j() const { return values->killstreaks.juggernaut; }
    const KsJuggernautPlayer& suit() const { return game.state().player.ksJuggernaut; }
};

} // namespace

TEST_CASE("KS Juggernaut: ID, values, net block (firing bit), and Minigun special weapon") {
    CHECK(killstreakFromId(killstreakId(KillstreakKind::JuggernautSuit)) == KillstreakKind::JuggernautSuit);
    const auto values = loadTestValues();
    const JuggernautSuitValues& j = values->killstreaks.juggernaut;
    CHECK(j.ammo == 450);
    CHECK(j.fireRate == doctest::Approx(1400.0f));
    CHECK(j.spread == doctest::Approx(1.8f));
    CHECK(j.bonusArmor == doctest::Approx(750.0f));
    CHECK(j.kills == 20);
    CHECK(killstreakInfo(KillstreakKind::JuggernautSuit).defaultKills == 20);
    CHECK(j.spinupTime > 0.0f);
    CHECK(j.spindownTime > 0.0f);
    CHECK(j.rangeMin >= j.rangeFull);

    PacketSnapshot snap;
    snap.player.ksJuggernaut.suitActive = true;
    snap.player.ksJuggernaut.firing = true;
    snap.player.ksJuggernaut.ammo = 123;
    snap.player.ksJuggernaut.armor = 412.0f;
    snap.player.ksJuggernaut.armorMax = 600.0f;
    snap.player.ksJuggernaut.spinUp = 1.0f;
    const auto raw = packSnapshot(snap);
    PacketSnapshot r;
    REQUIRE(unpackSnapshot(raw.data(), raw.size(), r));
    CHECK(r.player.ksJuggernaut.suitActive);
    CHECK(r.player.ksJuggernaut.firing);
    CHECK(r.player.ksJuggernaut.ammo == 123);
    CHECK(r.player.ksJuggernaut.armor == doctest::Approx(412.0f));
    CHECK(r.player.ksJuggernaut.spinUp == doctest::Approx(1.0f));

    KsJuggernautPlayer s;
    CHECK(ksJuggernautTeammateBits(s) == 0u);
    s.suitActive = true;
    CHECK(ksJuggernautTeammateBits(s) == 1u);
    s.firing = true;
    CHECK(ksJuggernautTeammateBits(s) == 3u);

    // The Minigun is a special weapon with its own ID (not selectable in workbench), clean geometry.
    CHECK(specialWeaponModelFromId("minigun") == SpecialWeaponModel::Minigun);
    CHECK_FALSE(weaponFromId("minigun").has_value());
    WeaponPose h;
    h.hands = false;
    WeaponModel model;
    buildSpecialWeaponModel(SpecialWeaponModel::Minigun, h, model);
    CHECK(model.parts.size() > 80u);
    CHECK(model.muzzle.z > 0.5f);
    const WeaponFullReport report = checkSpecialWeaponFull(SpecialWeaponModel::Minigun);
    CHECK(report.isClean());
    CHECK(report.base.islands.empty());
    CHECK(report.totalCriticalZFights == 0);
    // With hands (1st-person) also without floating parts.
    WeaponPose withHands;
    WeaponModel modelHands;
    buildMinigun(withHands, modelHands, 0.4f);
    CHECK(checkWeaponModel(modelHands).islands.empty());
    // Enemy variant: same solid parts plus laser module.
    std::vector<WeaponPart> enemyBoxes;
    buildEnemyMinigunBody(enemyBoxes);
    CHECK(enemyBoxes.size() > 60u);
}

TEST_CASE("KS Juggernaut: suit grants bonus armor, damage factor, and speed factor") {
    Offline o(loadTestValues());
    const float hp = o.game.state().player.health;
    const float plates = o.game.state().player.armor;
    REQUIRE(o.game.state().player.streakReadyMask == 0u);

    equipSuit(o.game);
    CHECK(countKind(o.game.events(), EventKind::SuitOn) == 1);
    REQUIRE(o.suit().suitActive);
    CHECK((o.game.state().player.streakReadyMask & 1u) == 0u); // slot consumed
    CHECK(o.suit().ammo == o.j().ammo);
    CHECK(o.suit().armor == doctest::Approx(o.j().bonusArmor));
    CHECK(o.suit().armorMax == doctest::Approx(o.j().bonusArmor));

    // Incoming damage * damageFactor, absorbed by bonus armor first (health & plates remain).
    o.game.damagePlayer(100.0f, o.game.state().player.pos + Vec3{0.0f, 0.0f, 10.0f});
    CHECK(o.suit().armor == doctest::Approx(o.j().bonusArmor - 100.0f * o.j().damageFactor));
    CHECK(o.game.state().player.health == doctest::Approx(hp));
    CHECK(o.game.state().player.armor == doctest::Approx(plates));
    CHECK(countKind(o.game.events(), EventKind::SuitHit, 0) == 1);

    // Speed: run straight in suit vs without suit.
    runTicks(o.game, BTN_FORWARD, seconds(1.5f));
    const float withSuit = flatSpeed(o.game);
    Offline without(loadTestValues());
    runTicks(without.game, BTN_FORWARD, seconds(1.5f));
    const float withoutSuit = flatSpeed(without.game);
    REQUIRE(withoutSuit > 1.0f);
    CHECK(withSuit / withoutSuit == doctest::Approx(o.j().speedFactor).epsilon(0.03));
}

TEST_CASE("KS Juggernaut: heavy footsteps (SuitHit value 1 on every own step)") {
    Offline o(loadTestValues());
    equipSuit(o.game);
    int steps = 0, heavy = 0;
    for (int t = 0; t < seconds(3.0f); ++t) {
        o.game.step({BTN_FORWARD, 0.0f, 0.0f});
        steps += countKind(o.game.events(), EventKind::Footstep) +
                 countKind(o.game.events(), EventKind::FootstepMetal);
        heavy += countKind(o.game.events(), EventKind::SuitHit, 1);
    }
    CHECK(steps > 2);
    CHECK(heavy == steps);
}

TEST_CASE("KS Juggernaut: Minigun fires only after equip gesture and spinup") {
    Offline o(loadTestValues());
    equipSuit(o.game);
    // During equip gesture: trigger held, but no spinup and no shot.
    const int equipTicks = static_cast<int>(std::floor(o.j().equipTime * 60.0f)) - 2;
    int early = 0;
    for (int t = 0; t < equipTicks; ++t) {
        o.game.step({BTN_FIRE, 0.0f, 0.0f});
        early += countKind(o.game.events(), EventKind::MinigunShot);
        CHECK(o.suit().spinUp == doctest::Approx(0.0f));
    }
    CHECK(early == 0);
    runTicks(o.game, 0, seconds(o.j().equipTime));

    // Trigger: barrels spin up, first shot fires only once fully spun up.
    int firstShotTick = -1, spinupEv = 0;
    for (int t = 1; t <= 120 && firstShotTick < 0; ++t) {
        o.game.step({BTN_FIRE, 0.0f, 0.0f});
        spinupEv += countKind(o.game.events(), EventKind::MinigunSpinup);
        if (countKind(o.game.events(), EventKind::MinigunShot) > 0) firstShotTick = t;
    }
    const int expected = static_cast<int>(std::ceil(o.j().spinupTime * 60.0f - 1.0e-3f));
    CHECK(spinupEv == 1);
    CHECK(firstShotTick >= expected);
    CHECK(firstShotTick <= expected + 1);
    CHECK(o.suit().firing);
    CHECK(o.suit().spinUp == doctest::Approx(1.0f));

    // Release: no more shots, spindown event, barrels spin down.
    o.game.step({});
    CHECK(countKind(o.game.events(), EventKind::MinigunSpindown) == 1);
    CHECK(countKind(o.game.events(), EventKind::MinigunShot) == 0);
    CHECK_FALSE(o.suit().firing);
    CHECK(o.suit().spinUp < 1.0f);
    runTicks(o.game, 0, seconds(o.j().spindownTime) + 1);
    CHECK(o.suit().spinUp == doctest::Approx(0.0f));
}

TEST_CASE("KS Juggernaut: Minigun consumes exact ammo rounds, then suit ends and loadout weapon returns") {
    Offline o(loadTestValues());
    const int weaponBefore = o.game.state().activeWeapon;
    const int magBefore = o.game.state().weapon.ammo;
    equipSuit(o.game);
    runTicks(o.game, 0, seconds(o.j().equipTime) + 1);
    int shots = 0, empty = 0, off = 0, tickEmpty = -1, tickOff = -1;
    for (int t = 0; t < seconds(30.0f) && off == 0; ++t) {
        o.game.step({BTN_FIRE, 0.0f, 0.0f});
        shots += countKind(o.game.events(), EventKind::MinigunShot);
        const int l = countKind(o.game.events(), EventKind::MinigunEmpty);
        const int a = countKind(o.game.events(), EventKind::SuitOff);
        if (l > 0 && tickEmpty < 0) tickEmpty = t;
        if (a > 0 && tickOff < 0) tickOff = t;
        empty += l;
        off += a;
        // The normal weapon is never fired during this.
        CHECK(countKind(o.game.events(), EventKind::Shot) == 0);
    }
    CHECK(shots == o.j().ammo);
    CHECK(shots == 450);
    CHECK(empty == 1);
    CHECK(off == 1);
    // After "empty" the barrels still spin down (spindownTime), then the suit drops off.
    CHECK(tickOff - tickEmpty == doctest::Approx(o.j().spindownTime * 60.0f).epsilon(0.05));
    CHECK_FALSE(o.suit().suitActive);
    CHECK(o.suit() == KsJuggernautPlayer{});

    // Afterwards: same loadout weapon with unchanged magazine, it is drawn and fires again.
    CHECK(o.game.state().activeWeapon == weaponBefore);
    CHECK(o.game.state().weapon.ammo == magBefore);
    CHECK(o.game.state().player.swapRatio > 0.0f);
    runTicks(o.game, 0, seconds(1.5f));
    CHECK(o.game.state().player.swapRatio == doctest::Approx(0.0f));
    int normalShots = 0;
    for (int t = 0; t < 10; ++t) {
        o.game.step({BTN_FIRE, 0.0f, 0.0f});
        normalShots += countKind(o.game.events(), EventKind::Shot);
    }
    CHECK(normalShots > 0);
}

TEST_CASE("KS Juggernaut: weapon swap, reload, and knife are locked in suit; RMB zooms slightly after equip") {
    Offline o(loadTestValues());
    REQUIRE(o.game.state().activeWeapon == 0);
    equipSuit(o.game);
    REQUIRE(o.suit().suitActive);
    // During equip gesture: RMB does not zoom yet.
    o.game.step({BTN_AIM, 0.0f, 0.0f});
    CHECK(o.game.state().player.adsRatio == doctest::Approx(0.0f));

    for (std::uint32_t key : {BTN_WEAPON_2, BTN_WEAPON_SWAP, BTN_EQUIP_KNIFE, BTN_RELOAD}) {
        o.game.step({key, 0.0f, 0.0f});
        runTicks(o.game, 0, 30);
        CHECK(o.game.state().activeWeapon == 0);
        CHECK(o.game.state().player.swapRatio == doctest::Approx(0.0f));
        CHECK_FALSE(o.game.state().player.knifeEquipped);
        CHECK_FALSE(o.game.state().weapon.reloading);
    }
    // After equip completes: holding RMB smoothly ramps slight zoom (adsRatio -> 1) and releasing returns to 0.
    runTicks(o.game, BTN_AIM, 20);
    CHECK(o.game.state().player.adsRatio == doctest::Approx(1.0f));
    CHECK(o.suit().suitActive);
    runTicks(o.game, 0, 20);
    CHECK(o.game.state().player.adsRatio == doctest::Approx(0.0f));

    // After the suit (bonus armor empty), swapping works again.
    o.game.damagePlayer(o.j().bonusArmor / std::max(o.j().damageFactor, 0.01f) + 1.0f,
                        o.game.state().player.pos + Vec3{0.0f, 0.0f, 10.0f});
    REQUIRE_FALSE(o.suit().suitActive);
    runTicks(o.game, 0, seconds(1.5f));
    o.game.step({BTN_WEAPON_2, 0.0f, 0.0f});
    runTicks(o.game, 0, seconds(1.5f));
    CHECK(o.game.state().activeWeapon == 1);
}

TEST_CASE("KS Juggernaut: suit ends properly (bonus armor empty, time up, dead; already active = slot stays)") {
    SUBCASE("Bonus armor depleted: remainder goes to normal armor") {
        Offline o(loadTestValues());
        const float plates = o.game.state().player.armor;
        REQUIRE(plates > 50.0f);
        equipSuit(o.game);
        const float needed = o.j().bonusArmor / o.j().damageFactor;
        o.game.damagePlayer(needed + 50.0f, o.game.state().player.pos + Vec3{0.0f, 0.0f, 10.0f});
        CHECK_FALSE(o.suit().suitActive);
        CHECK(countKind(o.game.events(), EventKind::SuitOff) == 1);
        CHECK(o.game.state().player.armor == doctest::Approx(plates - 50.0f * o.j().damageFactor));
        // Without suit, damage applies in full again (no factor anymore).
        const float before = o.game.state().player.armor;
        o.game.damagePlayer(20.0f, o.game.state().player.pos + Vec3{0.0f, 0.0f, 10.0f});
        CHECK(o.game.state().player.armor == doctest::Approx(before - 20.0f));
    }
    SUBCASE("Time up (duration > 0)") {
        Values w = *loadTestValues();
        w.killstreaks.juggernaut.duration = 2.0f;
        Offline o(std::make_shared<const Values>(w));
        equipSuit(o.game);
        REQUIRE(o.suit().suitActive);
        CHECK(o.suit().remaining > 1.9f);
        runTicks(o.game, 0, seconds(1.8f));
        CHECK(o.suit().suitActive);
        runTicks(o.game, 0, seconds(0.4f));
        CHECK_FALSE(o.suit().suitActive);
    }
    SUBCASE("duration 0 = no time limit") {
        Offline o(loadTestValues());
        equipSuit(o.game);
        runTicks(o.game, 0, seconds(40.0f));
        CHECK(o.suit().suitActive);
        CHECK(o.suit().ammo == o.j().ammo);
    }
    SUBCASE("dead: suit drops off immediately") {
        Offline o(loadTestValues());
        equipSuit(o.game);
        o.game.mutableState().player.dead = true;
        o.game.step({});
        CHECK_FALSE(o.suit().suitActive);
    }
    SUBCASE("already in suit: earned again keeps slot ready (no second suit)") {
        Offline o(loadTestValues());
        equipSuit(o.game);
        REQUIRE(o.suit().suitActive);
        o.game.damagePlayer(50.0f, o.game.state().player.pos + Vec3{0.0f, 0.0f, 10.0f});
        const float arm = o.suit().armor;
        equipSuit(o.game);
        CHECK(countKind(o.game.events(), EventKind::SuitOn) == 0);
        CHECK((o.game.state().player.streakReadyMask & 1u) != 0u);
        CHECK(o.suit().armor == doctest::Approx(arm)); // not refilled
    }
}

TEST_CASE("KS Juggernaut: Minigun kills count as KillSource::Killstreak (score yes, own streak no)") {
    Offline o(loadTestValues());
    o.game.setInvulnerable(true);
    o.game.setEnemiesStandStill(true);
    equipSuit(o.game);
    runTicks(o.game, 0, seconds(o.j().equipTime) + 1);
    const int g = o.game.spawnEnemy(EnemyType::Soldier, o.game.state().player.pos + Vec3{0.0f, 0.0f, 9.0f}, PI);
    REQUIRE(g >= 0);
    runTicks(o.game, 0, 2);
    const AimAngles look = aimAt(o.game, o.game.state().soldiers[static_cast<std::size_t>(g)].figure.pos +
                                        Vec3{0.0f, 1.25f, 0.0f});
    int killsKillstreak = 0, killsOther = 0;
    for (int t = 0; t < seconds(4.0f) && o.game.state().soldiers[static_cast<std::size_t>(g)].alive; ++t) {
        o.game.step({BTN_FIRE, look.yaw, look.pitch});
        for (const ProgressEvent& fe : o.game.progressEvents()) {
            if (fe.kind != ProgressEvent::Kind::Kill) continue;
            if (fe.source == KillSource::Killstreak) ++killsKillstreak;
            else ++killsOther;
        }
    }
    // Kill feed (Integration, Board #35): Minigun kill carries KillstreakKind (icon "waffe_minigun").
    REQUIRE_FALSE(o.game.state().hud.killFeed.empty());
    CHECK(o.game.state().hud.killFeed.back().source == KillSource::Killstreak);
    CHECK(o.game.state().hud.killFeed.back().weapon == static_cast<int>(KillstreakKind::JuggernautSuit));
    CHECK_FALSE(o.game.state().soldiers[static_cast<std::size_t>(g)].alive);
    CHECK(killsKillstreak == 1);
    CHECK(killsOther == 0);
    CHECK(o.game.state().hud.kills == 1);
    CHECK(o.game.state().player.killstreak == 0); // Killstreak kills do not recharge own streak
}

TEST_CASE("KS Juggernaut: client prediction shows spinup, fire, and sound with 0 ms, without hitting enemies") {
    const auto values = loadTestValues();
    const JuggernautSuitValues& w = values->killstreaks.juggernaut;
    Game client(openWaveMapJugg(), values, 7, loadoutWithSuit());
    client.stopWaves();
    const int g = client.spawnEnemy(EnemyType::Soldier, client.state().player.pos + Vec3{0.0f, 0.0f, 9.0f}, PI);
    REQUIRE(g >= 0);
    // Like a snapshot from server: suit on, full ammo.
    KsJuggernautPlayer fromServer;
    fromServer.suitActive = true;
    fromServer.ammo = w.ammo;
    fromServer.armor = fromServer.armorMax = w.bonusArmor;
    client.mutableState().player.ksJuggernaut = fromServer;
    const AimAngles look = aimAt(client, client.state().soldiers[static_cast<std::size_t>(g)].figure.pos +
                                        Vec3{0.0f, 1.25f, 0.0f});
    Input e{BTN_FIRE, look.yaw, look.pitch};
    const int untilFire = seconds(w.equipTime) + seconds(w.spinupTime) + 2;
    int spinup = 0, shots = 0;
    for (int t = 0; t < untilFire + 30; ++t) {
        // Every snapshot overwrites the block (spinup = 0 from server); prediction keeps its own state.
        client.mutableState().player.ksJuggernaut = fromServer;
        client.stepClientPrediction(e);
        spinup += countKind(client.events(), EventKind::MinigunSpinup);
        shots += countKind(client.events(), EventKind::MinigunShot);
        CHECK(countKind(client.events(), EventKind::Shot) == 0); // Loadout weapon stays silent
    }
    CHECK(spinup == 1);
    CHECK(shots >= static_cast<int>(30.0f / 60.0f * w.fireRate / 60.0f) - 1);
    CHECK(client.state().player.ksJuggernaut.firing);
    CHECK(client.state().player.ksJuggernaut.spinUp == doctest::Approx(1.0f));
    CHECK(client.state().soldiers[static_cast<std::size_t>(g)].alive); // Hits are only computed by server
    // Weapon swap is also locked locally.
    client.stepClientPrediction({BTN_WEAPON_2, look.yaw, look.pitch});
    for (int t = 0; t < 40; ++t) client.stepClientPrediction({0, look.yaw, look.pitch});
    CHECK(client.state().activeWeapon == 0);
    // Without suit (snapshot), normal weapon takes over again.
    client.mutableState().player.ksJuggernaut = KsJuggernautPlayer{};
    client.stepClientPrediction({0, look.yaw, look.pitch});
    CHECK(client.state().player.ksJuggernaut == KsJuggernautPlayer{});
}

TEST_CASE("KS Juggernaut: co-op core with 2 players - only B wears the suit, A sees Minigun and hears shots") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.juggernaut.kills = 1;
    const Loadout lo = loadoutWithSuit();
    Game game(buildIndustrialMap(), w, 4712, lo);
    game.enableCoop(true);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    REQUIRE(game.addCoopPlayer(0, "A", lo));
    REQUIRE(game.addCoopPlayer(1, "B", lo));
    game.stopWaves();
    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = active[1] = true;
    std::array<Input, MAX_COOP_PLAYERS> e{};
    e[0].yaw = e[1].yaw = PI;
    game.stepCoop(e, active);
    const Vec3 oB = game.stateForPlayer(1).player.pos;

    // B gets a knife kill -> Juggernaut (1 kill) ready -> key [5].
    const int g = game.spawnEnemy(EnemyType::Soldier, oB + Vec3{0.0f, 0.0f, -1.15f}, PI);
    REQUIRE(g >= 0);
    e[1].buttons = BTN_KNIFE;
    game.stepCoop(e, active);
    e[1].buttons = 0;
    for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 6; ++t) game.stepCoop(e, active);
    REQUIRE((game.stateForPlayer(1).player.streakReadyMask & 1u) != 0u);
    e[1].buttons = BTN_STREAK_1;
    game.stepCoop(e, active);
    int suitOnForA = 0;
    for (const Event& ev : game.events()) {
        if (ev.kind == EventKind::SuitOn && ev.player == 1) ++suitOnForA;
    }
    CHECK(suitOnForA == 1);
    e[1].buttons = 0;
    game.stepCoop(e, active);

    auto teammateB = [&](const GameState& viewA) -> const TeammateState* {
        for (const TeammateState& m : viewA.teammates) {
            if (m.slot == 1) return &m;
        }
        return nullptr;
    };
    {
        const GameState viewA = game.stateForPlayer(0);
        const TeammateState* m = teammateB(viewA);
        REQUIRE(m != nullptr);
        CHECK(m->ksJuggernautBits == 1u);
        CHECK_FALSE(viewA.player.ksJuggernaut.suitActive); // A himself is not wearing a suit
        CHECK(game.stateForPlayer(1).player.ksJuggernaut.suitActive);
    }
    for (int t = 0; t < seconds(w->killstreaks.juggernaut.equipTime) + 1; ++t) game.stepCoop(e, active);

    // B fires: A sees bit 1 (firing) and receives B's Minigun shots as world events.
    e[1].buttons = BTN_FIRE;
    int shotsByB = 0, shotsByA = 0;
    bool bitsFiring = false;
    for (int t = 0; t < seconds(1.5f); ++t) {
        game.stepCoop(e, active);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::MinigunShot) (ev.player == 1 ? shotsByB : shotsByA) += 1;
        }
        const GameState viewA = game.stateForPlayer(0);
        const TeammateState* m = teammateB(viewA);
        if (m && m->ksJuggernautBits == 3u) bitsFiring = true;
    }
    CHECK(bitsFiring);
    CHECK(shotsByB > 10);
    CHECK(shotsByA == 0);
    CHECK(game.stateForPlayer(1).player.ksJuggernaut.ammo == w->killstreaks.juggernaut.ammo - shotsByB);
    CHECK_FALSE(game.stateForPlayer(0).player.ksJuggernaut.suitActive);
}

TEST_CASE("KS Juggernaut: real NetClient against local CoopServer (port 27974) - suit, ammo, fire in snapshot") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->killstreaks.juggernaut.kills = 1;

    CoopServer server(w, true);
    std::string error;
    constexpr std::uint16_t TEST_PORT = 27974;
    REQUIRE_MESSAGE(server.start(TEST_PORT, &error), error);
    NetClient client;
    REQUIRE_MESSAGE(client.connect("127.0.0.1", TEST_PORT, &error), error);

    bool round = false;
    int slot = -1;
    PacketSnapshot latest;
    bool hasSnapshot = false;
    std::uint32_t seq = 1;
    int minigunShotsReceived = 0, suitOnReceived = 0;
    std::vector<NetClient::Message> msgs;

    auto process = [&]() {
        client.poll(msgs);
        for (const auto& msg : msgs) {
            if (msg.kind == NetClient::Message::Kind::Connected) {
                PacketHello h;
                h.name = "Ammar";
                h.loadoutText = "primary=assault_rifle;killstreaks=juggernaut,uav,mortar";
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
                } else if (msg.packetKind == PacketKind::EventPacket) {
                    PacketEvents ep;
                    if (unpackEvent(msg.data.data(), msg.data.size(), ep)) {
                        minigunShotsReceived += countKind(ep.events, EventKind::MinigunShot);
                        suitOnReceived += countKind(ep.events, EventKind::SuitOn);
                    }
                }
            }
        }
    };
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
    Game* sp = const_cast<Game*>(server.game());
    REQUIRE(sp != nullptr);
    sp->setInvulnerable(true);
    sp->setEnemiesStandStill(true);
    sp->stopWaves();
    for (int i = 0; i < 10; ++i) tick(0);
    const Vec3 o0 = sp->stateForPlayer(slot).player.pos;

    const int g = sp->spawnEnemy(EnemyType::Soldier, o0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
    REQUIRE(g >= 0);
    tick(BTN_KNIFE);
    for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 12; ++t) tick(0);
    for (int t = 0; t < 12; ++t) tick(0);
    REQUIRE((latest.player.streakReadyMask & 1u) != 0u);

    tick(BTN_STREAK_1);
    for (int t = 0; t < 12; ++t) tick(0);
    CHECK(suitOnReceived == 1);
    REQUIRE(latest.player.ksJuggernaut.suitActive);
    CHECK(latest.player.ksJuggernaut.ammo == w->killstreaks.juggernaut.ammo);
    CHECK(latest.player.ksJuggernaut.armor == doctest::Approx(w->killstreaks.juggernaut.bonusArmor));
    for (int t = 0; t < seconds(w->killstreaks.juggernaut.equipTime) + 2; ++t) tick(0);

    bool fireSeen = false;
    for (int t = 0; t < seconds(1.2f); ++t) {
        tick(BTN_FIRE);
        fireSeen = fireSeen || latest.player.ksJuggernaut.firing;
    }
    for (int t = 0; t < 12; ++t) tick(0);
    CHECK(fireSeen);
    CHECK(latest.player.ksJuggernaut.ammo < w->killstreaks.juggernaut.ammo);
    CHECK(latest.player.ksJuggernaut.ammo > w->killstreaks.juggernaut.ammo - 50);
    // Server also sends the shots to the shooter (client discards them there because it predicts them locally).
    CHECK(minigunShotsReceived == w->killstreaks.juggernaut.ammo - latest.player.ksJuggernaut.ammo);

    client.disconnect();
    server.stop();
}

TEST_CASE("KS Juggernaut: client prediction - suit arrives mid-swap, Minigun still spins up") {
    const auto values = loadTestValues();
    const JuggernautSuitValues& w = values->killstreaks.juggernaut;
    Game client(openWaveMapJugg(), values, 8, loadoutWithSuit());
    client.stopWaves();
    // Locally a weapon swap is in progress when the snapshot reports the suit.
    client.stepClientPrediction({BTN_WEAPON_2, 0.0f, 0.0f});
    client.stepClientPrediction({0, 0.0f, 0.0f});
    REQUIRE(client.state().player.swapRatio > 0.0f);
    KsJuggernautPlayer fromServer;
    fromServer.suitActive = true;
    fromServer.ammo = w.ammo;
    fromServer.armor = fromServer.armorMax = w.bonusArmor;
    int shots = 0;
    for (int t = 0; t < seconds(w.equipTime) + seconds(w.spinupTime) + 30; ++t) {
        client.mutableState().player.ksJuggernaut = fromServer;
        client.stepClientPrediction({BTN_FIRE, 0.0f, 0.0f});
        shots += countKind(client.events(), EventKind::MinigunShot);
    }
    CHECK(shots > 0);
    CHECK(client.state().player.swapRatio == doctest::Approx(0.0f));
    CHECK(client.state().player.ksJuggernaut.firing);
}

TEST_CASE("KS Juggernaut: Napalm tactical tablet open - Minigun does not spin up or zoom, RMB cancels, order deploys") {
    // Cross-feature integration: with Juggernaut Suit active and a ready Napalm slot, opening the Napalm tactical
    // map tablet gives the tablet priority (no Minigun spin-up/firing or RMB zoom while open), RMB cancels cleanly,
    // and confirming with a tactical map order deploys Napalm without spinning up the Minigun.
    const auto values = loadTestValues();
    const JuggernautSuitValues& j = values->killstreaks.juggernaut;
    Loadout lo;
    lo.killstreaks = {KillstreakKind::JuggernautSuit, KillstreakKind::Napalm, KillstreakKind::Uav};
    Game game(openWaveMapJugg(), values, 15, lo);
    game.setInvulnerable(true);
    game.stopWaves();
    game.step({});
    equipSuit(game);
    runTicks(game, 0, seconds(j.equipTime) + 1);
    REQUIRE(game.state().player.ksJuggernaut.suitActive);

    const AimAngles b = aimAt(game, Vec3{0.0f, 0.0f, 14.0f});
    auto tick = [&](std::uint32_t keys) { game.step({keys, b.yaw, b.pitch}); };
    game.mutableState().player.streakReadyMask |= 2u;
    tick(0);
    tick(BTN_STREAK_2);
    tick(0);
    REQUIRE(game.state().player.ksAirstrike.napalmAiming);

    int shots = 0, spinup = 0, request = 0;
    auto count = [&]() {
        shots += countKind(game.events(), EventKind::MinigunShot);
        spinup += countKind(game.events(), EventKind::MinigunSpinup);
        request += countKind(game.events(), EventKind::NapalmCall);
    };
    // While tablet is open, even holding BTN_FIRE does not spin up or fire the Minigun.
    for (int t = 0; t < 30; ++t) {
        tick(BTN_FIRE);
        count();
    }
    CHECK(game.state().player.ksAirstrike.napalmAiming);
    CHECK(game.state().player.ksJuggernaut.spinUp == doctest::Approx(0.0f));
    CHECK(shots == 0);
    CHECK(spinup == 0);

    // RMB cancels the Napalm tablet cleanly without engaging Minigun zoom.
    tick(BTN_AIM);
    count();
    CHECK_FALSE(game.state().player.ksAirstrike.napalmAiming);
    CHECK(game.state().player.adsRatio == doctest::Approx(0.0f));
    CHECK(request == 0);
    // Let cancel cooldown expire, then re-open Napalm tablet and deploy via tactical map order.
    for (int t = 0; t < 15; ++t) tick(0);
    tick(BTN_STREAK_2);
    tick(0);
    REQUIRE(game.state().player.ksAirstrike.napalmAiming);

    Input order{0, b.yaw, b.pitch};
    order.hasNapalmOrder = true;
    order.napalmX = 4.0f;
    order.napalmZ = 14.0f;
    order.napalmDir = b.yaw;
    game.step(order);
    count();
    for (int t = 0; t < 10; ++t) {
        tick(0);
        count();
    }
    CHECK(request == 1);
    CHECK_FALSE(game.state().player.ksAirstrike.napalmAiming);
    CHECK(shots == 0);
    CHECK(spinup == 0);
    CHECK(game.state().player.ksJuggernaut.ammo == j.ammo);
    // Counter-check: afterwards it spins up and fires with held left-click.
    int afterwards = 0;
    for (int t = 0; t < seconds(j.spinupTime) + 30; ++t) {
        tick(BTN_FIRE);
        afterwards += countKind(game.events(), EventKind::MinigunShot);
    }
    CHECK(afterwards > 0);
}

TEST_CASE("KS Juggernaut: no sprinting in suit (server/solo), afterwards sprinting works again and no buffered shot fires") {
    Offline o(loadTestValues());
    const PlayerValues& pv = o.values->player;
    REQUIRE(pv.sprintSpeed > pv.walkSpeed * 1.1f);
    // Before: measure walking and sprinting (with loadout weapon in hand).
    runTicks(o.game, BTN_FORWARD, seconds(1.5f));
    const float walk = flatSpeed(o.game);
    runTicks(o.game, BTN_FORWARD | BTN_SPRINT, seconds(1.5f), PI); // back (empty map is only 40 m)
    const float sprint = flatSpeed(o.game);
    REQUIRE(sprint > walk * 1.1f);
    runTicks(o.game, 0, seconds(1.0f));

    equipSuit(o.game);
    REQUIRE(o.suit().suitActive);
    // In suit: sprint key has no effect - walkSpeed * speedFactor, weapon stays raised (sprintRatio 0).
    for (int t = 0; t < seconds(1.5f); ++t) {
        o.game.step({BTN_FORWARD | BTN_SPRINT, 0.0f, 0.0f});
        CHECK(o.game.state().player.sprintRatio == doctest::Approx(0.0f));
    }
    CHECK(flatSpeed(o.game) == doctest::Approx(pv.walkSpeed * o.j().speedFactor).epsilon(0.05));
    CHECK(flatSpeed(o.game) < walk);
    // Even while firing and holding sprint key, the Minigun fires (no sprint lowering it).
    int shots = 0;
    for (int t = 0; t < seconds(o.j().spinupTime) + 20; ++t) {
        o.game.step({BTN_FORWARD | BTN_SPRINT | BTN_FIRE, PI, 0.0f});
        shots += countKind(o.game.events(), EventKind::MinigunShot);
    }
    CHECK(shots > 0);

    // Suit over (bonus armor gone): no loadout weapon shot from sprint buffer, sprinting works again.
    o.game.damagePlayer(o.j().bonusArmor / std::max(o.j().damageFactor, 0.01f) + 1.0f,
                        o.game.state().player.pos + Vec3{0.0f, 0.0f, 10.0f});
    REQUIRE_FALSE(o.suit().suitActive);
    int bufferShots = 0;
    for (int t = 0; t < seconds(1.0f); ++t) {
        o.game.step({});
        bufferShots += countKind(o.game.events(), EventKind::Shot);
    }
    CHECK(bufferShots == 0);
    runTicks(o.game, BTN_FORWARD | BTN_SPRINT, seconds(1.5f));
    CHECK(flatSpeed(o.game) == doctest::Approx(sprint).epsilon(0.03));
    CHECK(o.game.state().player.sprintRatio > 0.5f);
}

TEST_CASE("KS Juggernaut: no sprinting in suit in client prediction either, unlocked afterwards") {
    const auto values = loadTestValues();
    const JuggernautSuitValues& w = values->killstreaks.juggernaut;
    const PlayerValues& pv = values->player;
    Game client(openWaveMapJugg(), values, 9, loadoutWithSuit());
    client.stopWaves();
    for (int t = 0; t < seconds(1.5f); ++t) client.stepClientPrediction({BTN_FORWARD | BTN_SPRINT, 0.0f, 0.0f});
    const float sprint = flatSpeed(client);
    for (int t = 0; t < seconds(1.0f); ++t) client.stepClientPrediction({});
    KsJuggernautPlayer fromServer;
    fromServer.suitActive = true;
    fromServer.ammo = w.ammo;
    fromServer.armor = fromServer.armorMax = w.bonusArmor;
    for (int t = 0; t < seconds(1.5f); ++t) {
        client.mutableState().player.ksJuggernaut = fromServer; // every snapshot
        client.stepClientPrediction({BTN_FORWARD | BTN_SPRINT, 0.0f, 0.0f});
    }
    CHECK(flatSpeed(client) == doctest::Approx(pv.walkSpeed * w.speedFactor).epsilon(0.05));
    CHECK(client.state().player.sprintRatio == doctest::Approx(0.0f));
    // Snapshot: suit over -> sprinting works locally again immediately, no buffered loadout shot.
    int shot = 0;
    for (int t = 0; t < seconds(1.5f); ++t) {
        client.mutableState().player.ksJuggernaut = KsJuggernautPlayer{};
        client.stepClientPrediction({BTN_FORWARD | BTN_SPRINT, PI, 0.0f}); // back: map only 40 m
        shot += countKind(client.events(), EventKind::Shot);
    }
    CHECK(shot == 0);
    CHECK(flatSpeed(client) == doctest::Approx(sprint).epsilon(0.03));
    CHECK(sprint > pv.walkSpeed * 1.1f);
}

TEST_CASE("KS Juggernaut: ammo 300 fits in the same varint as 250 (snapshot same size)") {
    PacketSnapshot a, b;
    a.player.ksJuggernaut.suitActive = b.player.ksJuggernaut.suitActive = true;
    a.player.ksJuggernaut.ammo = 250;
    b.player.ksJuggernaut.ammo = 300;
    const auto rawA = packSnapshot(a);
    const auto rawB = packSnapshot(b);
    CHECK(rawA.size() == rawB.size());
    PacketSnapshot r;
    REQUIRE(unpackSnapshot(rawB.data(), rawB.size(), r));
    CHECK(r.player.ksJuggernaut.ammo == 300);
}

TEST_CASE("KS Juggernaut: client prediction at ammo 0 reports only MinigunEmpty, no duplicate MinigunSpindown") {
    auto values = loadTestValues();
    Game client(buildTestMap(), values, 71, Loadout{});
    auto& j = client.mutableState().player.ksJuggernaut;
    j.suitActive = true;
    j.ammo = 5;
    j.armor = 750.0f;
    j.armorMax = 750.0f;
    // Run through equip time + spinup, Minigun spinning with held trigger.
    for (int t = 0; t < seconds(1.6f); ++t) client.stepClientPrediction({BTN_FIRE, 0.0f, 0.0f});
    // Server reports ammo 0, player keeps holding trigger: only MinigunEmpty, no MinigunSpindown in the same tick.
    client.mutableState().player.ksJuggernaut.ammo = 0;
    client.stepClientPrediction({BTN_FIRE, 0.0f, 0.0f});
    int empty = 0, spindown = 0;
    for (const Event& ev : client.events()) {
        if (ev.kind == EventKind::MinigunEmpty) ++empty;
        if (ev.kind == EventKind::MinigunSpindown) ++spindown;
    }
    CHECK(empty == 1);
    CHECK(spindown == 0);
}

TEST_CASE("KS Juggernaut: requires 20 kills to unlock and Minigun dispersion matches configured spread") {
    const auto values = loadTestValues();
    const JuggernautSuitValues& j = values->killstreaks.juggernaut;
    REQUIRE(j.kills == 20);
    REQUIRE(j.spread == doctest::Approx(1.8f));

    // 1. Killstreak readiness: 19 kills is NOT enough; 20th kill unlocks Juggernaut Suit.
    {
        Offline o(values, 99);
        o.game.setInvulnerable(true);
        o.game.setEnemiesStandStill(true);
        const Vec3 base = o.game.state().player.pos;
        auto knifeOne = [&]() {
            const int g = o.game.spawnEnemy(EnemyType::Soldier, base + Vec3{0.0f, 0.0f, 1.15f}, PI);
            REQUIRE(g >= 0);
            o.game.step({BTN_KNIFE, 0.0f, 0.0f});
            for (int t = 0; t < static_cast<int>(values->knife.duration * 60.0f) + 6; ++t) {
                o.game.step({0, 0.0f, 0.0f});
            }
            REQUIRE_FALSE(o.game.state().soldiers[static_cast<std::size_t>(g)].alive);
        };
        for (int k = 1; k <= 19; ++k) {
            knifeOne();
            CHECK(o.game.state().player.killstreak == k);
            CHECK((o.game.state().player.streakReadyMask & 1u) == 0u);
        }
        knifeOne();
        CHECK(o.game.state().player.killstreak == 20);
        CHECK((o.game.state().player.streakReadyMask & 1u) != 0u);
    }

    // 2. Minigun spread: fired shot directions respect configured 1.8 deg cone (and exceed old 1.3 deg).
    {
        Offline o(values, 123);
        o.game.setInvulnerable(true);
        equipSuit(o.game);
        runTicks(o.game, 0, seconds(j.equipTime) + 1);
        const Vec3 aimDir = lookDirection(0.0f, 0.0f);
        int shotCount = 0;
        float maxAngleDeg = 0.0f;
        for (int t = 0; t < seconds(3.0f); ++t) {
            o.game.step({BTN_FIRE, 0.0f, 0.0f});
            for (const Event& ev : o.game.events()) {
                if (ev.kind != EventKind::MinigunShot) continue;
                ++shotCount;
                const float cosA = std::clamp(dot(normalized(ev.direction), aimDir), -1.0f, 1.0f);
                const float deg = std::acos(cosA) * 180.0f / PI;
                maxAngleDeg = std::max(maxAngleDeg, deg);
            }
        }
        CHECK(shotCount >= 40);
        CHECK(maxAngleDeg > 1.35f);
        CHECK(maxAngleDeg <= j.spread + 0.05f);
    }
}

TEST_CASE("KS Juggernaut: armor plates cannot be inserted while in suit") {
    const auto values = loadTestValues();

    // 1. Offline (Game::step): holding BTN_PLATE in suit does not start or complete a plate;
    //    once the suit breaks, plating works again.
    {
        Offline o(values, 211);
        o.game.mutableState().player.armor = 50.0f;
        o.game.mutableState().player.sparePlates = 2;
        equipSuit(o.game);
        REQUIRE(o.suit().suitActive);

        int starts = 0, dones = 0;
        for (int t = 0; t < seconds(2.0f); ++t) {
            o.game.step({BTN_PLATE, 0.0f, 0.0f});
            starts += countKind(o.game.events(), EventKind::PlateStart);
            dones += countKind(o.game.events(), EventKind::PlateDone);
            CHECK(o.game.state().player.plateRatio == doctest::Approx(0.0f));
        }
        CHECK(starts == 0);
        CHECK(dones == 0);
        CHECK(o.game.state().player.sparePlates == 2);
        CHECK(o.game.state().player.armor == doctest::Approx(50.0f));

        // Break the suit: normal armor plating works again.
        o.game.step({0, 0.0f, 0.0f});
        o.game.damagePlayer(o.j().bonusArmor / std::max(o.j().damageFactor, 0.01f) + 1.0f,
                            o.game.state().player.pos + Vec3{0.0f, 0.0f, 10.0f});
        REQUIRE_FALSE(o.suit().suitActive);
        const float armorAfterBreak = o.game.state().player.armor;
        CHECK(armorAfterBreak > 0.0f);
        CHECK(armorAfterBreak <= 50.0f);

        for (int t = 0; t < seconds(2.5f); ++t) {
            o.game.step({BTN_PLATE, 0.0f, 0.0f});
            starts += countKind(o.game.events(), EventKind::PlateStart);
            dones += countKind(o.game.events(), EventKind::PlateDone);
        }
        CHECK(starts >= 1);
        CHECK(dones >= 1);
        CHECK(o.game.state().player.sparePlates < 2);
        CHECK(o.game.state().player.armor > armorAfterBreak + 10.0f);
    }

    // 2. Co-op (Game::stepCoop): holding BTN_PLATE in suit does not insert a plate.
    {
        auto w = std::make_shared<Values>(*values);
        w->killstreaks.juggernaut.kills = 1;
        const Loadout lo = loadoutWithSuit();
        Game game(buildIndustrialMap(), w, 4719, lo);
        game.enableCoop(true);
        game.setEnemiesStandStill(true);
        REQUIRE(game.addCoopPlayer(0, "A", lo));
        REQUIRE(game.addCoopPlayer(1, "B", lo));
        game.stopWaves();
        std::array<bool, MAX_COOP_PLAYERS> active{};
        active[0] = active[1] = true;
        std::array<Input, MAX_COOP_PLAYERS> e{};
        e[0].yaw = e[1].yaw = PI;
        game.stepCoop(e, active);

        // Let an enemy damage player 0's vest armor below armorMax.
        const Vec3 p0 = game.stateForPlayer(0).player.pos;
        const float maxArmor = game.stateForPlayer(0).player.armorMax;
        const int shooter = game.spawnEnemy(EnemyType::Soldier, p0 + Vec3{0.0f, 0.0f, -6.0f}, 0.0f);
        REQUIRE(shooter >= 0);
        for (int t = 0; t < seconds(4.0f) && game.stateForPlayer(0).player.armor >= maxArmor - 1.0f; ++t) {
            game.stepCoop(e, active);
        }
        REQUIRE(game.stateForPlayer(0).player.armor < maxArmor - 1.0f);

        // Knife kill unlocks Juggernaut Suit for player 0, then equip it.
        game.setInvulnerable(true);
        const int target = game.spawnEnemy(EnemyType::Soldier, p0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
        REQUIRE(target >= 0);
        e[0].buttons = BTN_KNIFE;
        game.stepCoop(e, active);
        e[0].buttons = 0;
        for (int t = 0; t < static_cast<int>(w->knife.duration * 60.0f) + 6; ++t) game.stepCoop(e, active);
        REQUIRE((game.stateForPlayer(0).player.streakReadyMask & 1u) != 0u);
        e[0].buttons = BTN_STREAK_1;
        game.stepCoop(e, active);
        e[0].buttons = 0;
        game.stepCoop(e, active);
        REQUIRE(game.stateForPlayer(0).player.ksJuggernaut.suitActive);

        const float armorBefore = game.stateForPlayer(0).player.armor;
        const int sparesBefore = game.stateForPlayer(0).player.sparePlates;
        REQUIRE(sparesBefore > 0);
        int starts = 0, dones = 0;
        e[0].buttons = BTN_PLATE;
        for (int t = 0; t < seconds(2.0f); ++t) {
            game.stepCoop(e, active);
            for (const Event& ev : game.events()) {
                if (ev.player == 0 && ev.kind == EventKind::PlateStart) ++starts;
                if (ev.player == 0 && ev.kind == EventKind::PlateDone) ++dones;
            }
            CHECK(game.stateForPlayer(0).player.plateRatio == doctest::Approx(0.0f));
        }
        CHECK(starts == 0);
        CHECK(dones == 0);
        CHECK(game.stateForPlayer(0).player.sparePlates == sparesBefore);
        CHECK(game.stateForPlayer(0).player.armor == doctest::Approx(armorBefore));
    }
}

TEST_CASE("KS Juggernaut: weighty spinup time and rapid-click spinup/spindown audio anti-spam") {
    Offline o(loadTestValues());
    CHECK(o.j().spinupTime == doctest::Approx(0.80f));
    CHECK(o.j().spindownTime == doctest::Approx(0.75f));

    equipSuit(o.game);
    runTicks(o.game, 0, seconds(o.j().equipTime) + 2);

    // Rapid LMB tapping (2 ticks on, 2 ticks off x 15 = 1.0 s) must NOT spam MinigunSpinup or MinigunSpindown.
    int spinupEvents = 0, spindownEvents = 0, shots = 0;
    for (int cycle = 0; cycle < 15; ++cycle) {
        for (int t = 0; t < 2; ++t) {
            o.game.step({BTN_FIRE, 0.0f, 0.0f});
            spinupEvents += countKind(o.game.events(), EventKind::MinigunSpinup);
            spindownEvents += countKind(o.game.events(), EventKind::MinigunSpindown);
            shots += countKind(o.game.events(), EventKind::MinigunShot);
        }
        for (int t = 0; t < 2; ++t) {
            o.game.step({});
            spinupEvents += countKind(o.game.events(), EventKind::MinigunSpinup);
            spindownEvents += countKind(o.game.events(), EventKind::MinigunSpindown);
            shots += countKind(o.game.events(), EventKind::MinigunShot);
        }
    }
    CHECK(spinupEvents >= 1);
    CHECK(spinupEvents <= 3); // 0.35 s cooldown limits to at most 3 over 1.0 s (vs 15 before!)
    CHECK(spindownEvents == 0); // short taps never cross 0.25 spinUp threshold
    CHECK(shots == 0);

    // Co-op client prediction mirrors the same anti-spam behavior.
    Game client(buildTestMap(), o.values, 77, Loadout{});
    client.mutableState().player.ksJuggernaut.suitActive = true;
    client.mutableState().player.ksJuggernaut.ammo = 450;
    client.mutableState().player.ksJuggernaut.armor = 750.0f;
    client.mutableState().player.ksJuggernaut.armorMax = 750.0f;
    for (int t = 0; t < seconds(o.j().equipTime) + 2; ++t) client.stepClientPrediction({});
    int predSpinup = 0, predSpindown = 0;
    for (int cycle = 0; cycle < 15; ++cycle) {
        for (int t = 0; t < 2; ++t) {
            client.stepClientPrediction({BTN_FIRE, 0.0f, 0.0f});
            predSpinup += countKind(client.events(), EventKind::MinigunSpinup);
            predSpindown += countKind(client.events(), EventKind::MinigunSpindown);
        }
        for (int t = 0; t < 2; ++t) {
            client.stepClientPrediction({});
            predSpinup += countKind(client.events(), EventKind::MinigunSpinup);
            predSpindown += countKind(client.events(), EventKind::MinigunSpindown);
        }
    }
    CHECK(predSpinup >= 1);
    CHECK(predSpinup <= 3);
    CHECK(predSpindown == 0);
}

TEST_CASE("Overdrive ForbiddenMinigun: RMB slight zoom and rapid-click audio anti-spam") {
    Offline o(loadTestValues());
    o.game.sandboxEquipTempWeapon(OverdriveTempWeapon::ForbiddenMinigun);
    REQUIRE(o.game.state().player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun);

    // RMB slight zoom ramps smoothly to 1.0 and back to 0.0.
    runTicks(o.game, BTN_AIM, 20);
    CHECK(o.game.state().player.adsRatio == doctest::Approx(1.0f));
    runTicks(o.game, 0, 20);
    CHECK(o.game.state().player.adsRatio == doctest::Approx(0.0f));

    // Rapid clicking does not spam spinup/spindown sounds.
    int spinupEvents = 0, spindownEvents = 0;
    for (int cycle = 0; cycle < 15; ++cycle) {
        for (int t = 0; t < 2; ++t) {
            o.game.step({BTN_FIRE, 0.0f, 0.0f});
            spinupEvents += countKind(o.game.events(), EventKind::MinigunSpinup);
            spindownEvents += countKind(o.game.events(), EventKind::MinigunSpindown);
        }
        for (int t = 0; t < 2; ++t) {
            o.game.step({});
            spinupEvents += countKind(o.game.events(), EventKind::MinigunSpinup);
            spindownEvents += countKind(o.game.events(), EventKind::MinigunSpindown);
        }
    }
    CHECK(spinupEvents >= 1);
    CHECK(spinupEvents <= 3);
    CHECK(spindownEvents <= 2); // gated by 0.35 s cooldown & 0.25 spin threshold (vs 15 before!)
}

TEST_CASE("KS Juggernaut: blocks all tacticals, lethals, stim, C4 detonate, quick knife, and field upgrades in suit") {
    const auto values = loadTestValues();

    SUBCASE("Frag, Molotov, Claymore, Flash, Smoke, Quick Knife, and Field Upgrades blocked") {
        auto testLoadout = [&](LethalKind lethal, TacticalKind tactical, FieldUpgradeKind field) {
            Loadout lo = loadoutWithSuit();
            lo.lethal = lethal;
            lo.tactical = tactical;
            lo.smoke = (tactical == TacticalKind::Smoke);
            lo.field = field;
            Game game(openWaveMapJugg(), values, 41, lo);
            game.stopWaves();
            game.step({});
            game.mutableState().player.fragGrenades = 2;
            game.mutableState().player.tacticalGrenades = 2;
            game.mutableState().player.fieldCharge = 1.0f;
            game.mutableState().player.health = 50.0f;

            equipSuit(game);
            REQUIRE(game.state().player.ksJuggernaut.suitActive);
            const std::size_t worldObjsBefore = game.state().worldObjects.size();
            const std::size_t stationsBefore = game.state().fieldKs.field.stations.size();

            // Lethal [G]
            game.step({BTN_GRENADE, 0.0f, 0.0f});
            CHECK(countKind(game.events(), EventKind::GrenadePin) == 0);
            CHECK(countKind(game.events(), EventKind::GrenadeThrow) == 0);
            CHECK(countKind(game.events(), EventKind::ClaymorePlace) == 0);
            CHECK(game.state().player.grenadeInHand == 0);
            CHECK(game.state().player.fragGrenades == 2);
            CHECK(game.state().grenades.empty());
            CHECK(game.state().worldObjects.size() == worldObjsBefore);
            game.step({});

            // Tactical [Q] (Flash, Smoke, or Stim)
            game.step({BTN_TACTICAL, 0.0f, 0.0f});
            CHECK(countKind(game.events(), EventKind::GrenadePin) == 0);
            CHECK(countKind(game.events(), EventKind::StimUse) == 0);
            CHECK(game.state().player.grenadeInHand == 0);
            CHECK(game.state().player.stimRatio == doctest::Approx(0.0f));
            CHECK(game.state().player.tacticalGrenades == 2);
            CHECK(game.state().player.health == doctest::Approx(50.0f));
            game.step({});

            // Quick Knife [F]
            game.step({BTN_KNIFE, 0.0f, 0.0f});
            CHECK(countKind(game.events(), EventKind::KnifeSwing) == 0);
            CHECK(game.state().player.knifeRatio == doctest::Approx(0.0f));
            game.step({});

            // Field Upgrade [C]
            game.step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
            CHECK(countKind(game.events(), EventKind::FieldCratePlace) == 0);
            CHECK(countKind(game.events(), EventKind::MedicStationPlaced) == 0);
            CHECK(countKind(game.events(), EventKind::ReloadStart) == 0);
            CHECK(game.state().player.fieldCharge == doctest::Approx(1.0f));
            CHECK(game.state().worldObjects.size() == worldObjsBefore);
            CHECK(game.state().fieldKs.field.stations.size() == stationsBefore);
        };

        testLoadout(LethalKind::Frag, TacticalKind::Flash, FieldUpgradeKind::AmmoBox);
        testLoadout(LethalKind::Molotov, TacticalKind::Smoke, FieldUpgradeKind::PlateBox);
        testLoadout(LethalKind::Claymore, TacticalKind::Stim, FieldUpgradeKind::MedicStation);
        testLoadout(LethalKind::C4, TacticalKind::Stim, FieldUpgradeKind::SpecialMagazine);
    }

    SUBCASE("Placed C4 remote detonate blocked in suit; passive stim decay & field recharge continue; other killstreaks still work") {
        Loadout lo = loadoutWithSuit();
        lo.lethal = LethalKind::C4;
        lo.tactical = TacticalKind::Stim;
        lo.field = FieldUpgradeKind::AmmoBox;
        Game game(openWaveMapJugg(), values, 42, lo);
        game.stopWaves();
        game.step({});
        game.mutableState().player.fragGrenades = 2;

        // Place C4 before equipping suit.
        game.step({BTN_GRENADE, 0.0f, -0.35f});
        runTicks(game, 0, seconds(1.5f));
        REQUIRE(game.state().player.hasC4Active);

        // Pre-existing active stim buff and partial field charge during combat wave.
        game.mutableState().player.stimRemaining = 3.0f;
        game.mutableState().player.fieldCharge = 0.25f;
        game.mutableState().waves.phase = WavePhase::Combat;

        equipSuit(game);
        REQUIRE(game.state().player.ksJuggernaut.suitActive);

        // C4 remote detonate [J] and double-G must be blocked in suit.
        game.step({BTN_DETONATE_C4, 0.0f, 0.0f});
        CHECK(countKind(game.events(), EventKind::C4Detonate) == 0);
        CHECK(game.state().player.hasC4Active);
        game.step({BTN_GRENADE, 0.0f, 0.0f});
        CHECK(countKind(game.events(), EventKind::C4Detonate) == 0);
        CHECK(game.state().player.hasC4Active);

        // Passive stim decay and passive field recharge keep running.
        runTicks(game, 0, seconds(0.5f));
        CHECK(game.state().player.stimRemaining < 2.6f);
        CHECK(game.state().player.fieldCharge > 0.25f);

        // Other killstreaks (UAV in slot 2, Mortar in slot 3) remain usable during suit.
        game.mutableState().player.streakReadyMask |= (1u << 1) | (1u << 2);
        game.step({BTN_STREAK_2, 0.0f, 0.0f});
        CHECK(game.state().waves.uavRemaining > 0.0f);
        game.step({BTN_STREAK_3, 0.0f, -0.15f});
        CHECK(game.state().player.mortarAiming);
        // Mortar slight RMB zoom works even while wearing Juggernaut Suit.
        runTicks(game, BTN_AIM, 15, 0.0f, -0.15f);
        CHECK(game.state().player.mortarAiming);
        CHECK(game.state().player.adsRatio == doctest::Approx(1.0f));
    }
}
