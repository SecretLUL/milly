// Group "feld" (Wave 2, 29.11.2026): tests of gameplay effects for Medic Station, Special Magazine, and
// Emergency Adrenaline — offline (solo), in the server's co-op game core, and live over the network (local CoopServer
// on 127.0.0.1:27971 with two NetClients; the second is NOT the host).
// This file belongs to group "feld".
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/figures.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/net_bytes.h"

#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map fieldMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}};
    return m;
}

Loadout fieldLoadout(FieldUpgradeKind kind) {
    Loadout l;
    l.field = kind;
    return l;
}

std::unique_ptr<Game> fieldGame(FieldUpgradeKind kind, std::shared_ptr<const Values> values, std::uint64_t seed = 11,
                                Loadout l = {}) {
    l.field = kind;
    auto g = std::make_unique<Game>(fieldMap(), std::move(values), seed, l);
    g->stopWaves();
    g->setEnemiesStandStill(true);
    g->mutableState().player.fieldCharge = 1.0f;
    return g;
}

int countKind(const std::vector<Event>& list, EventKind kind, int value = -9999) {
    int n = 0;
    for (const Event& e : list) n += (e.kind == kind && (value == -9999 || e.value == value)) ? 1 : 0;
    return n;
}

const SoldierState& enemy(const Game& game, int index) {
    return game.state().soldiers[static_cast<std::size_t>(index)];
}

Vec3 partCenter(const SoldierState& g, BodyPartKind part, Vec3 offset = {0.0f, 0.0f, 0.0f}) {
    const FigurePose pose = computePose(g.figure);
    return transformPoint(pose[static_cast<std::size_t>(part)].world, offset);
}

// One ADS shot at a point; returns the damage dealt to the enemy.
float shootAt(Game& game, int g, Vec3 point) {
    const AimAngles look = aimAt(game, point);
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 30, look.yaw, look.pitch);
    const float before = enemy(game, g).health;
    game.step({BTN_AIM | BTN_FIRE, look.yaw, look.pitch});
    runTicks(game, BTN_AIM, 2, look.yaw, look.pitch);
    return before - enemy(game, g).health;
}

} // namespace

TEST_CASE("Field new: IDs, values, and net block of the three new field upgrades") {
    for (FieldUpgradeKind kind : {FieldUpgradeKind::MedicStation, FieldUpgradeKind::SpecialMagazine,
                                  FieldUpgradeKind::EmergencyAdrenaline}) {
        CHECK(fieldUpgradeFromId(fieldUpgradeId(kind)) == kind);
        CHECK_FALSE(isFieldCrate(kind));
    }
    const auto values = loadTestValues();
    CHECK(values->medicStation.radius == doctest::Approx(4.5f));
    CHECK(values->medicStation.duration == doctest::Approx(19.0f));
    CHECK(values->medicStation.explosionDamage > 0.0f);
    CHECK(values->specialMagazine.damageFactor == doctest::Approx(1.37f));
    CHECK(values->field.cooldownAdrenaline == doctest::Approx(150.0f));
    CHECK(values->adrenaline.hpRatio > 0.0f);

    PacketSnapshot snap;
    snap.player.fieldExtra.specialMagRounds = 12;
    snap.player.fieldExtra.inHealRing = true;
    const auto raw = packSnapshot(snap);
    PacketSnapshot r;
    REQUIRE(unpackSnapshot(raw.data(), raw.size(), r));
    CHECK(r.player.fieldExtra == snap.player.fieldExtra);
    // Net bytes of the local block in the worst case: flags + varint(rounds <= 16383) + shield + standUp = 5 B.
    net_bytes::Writer w(0);
    FieldExtraPlayer full;
    full.specialMagRounds = 16383;
    full.adrenalineShieldRem = 25.0f;
    full.reviveFraction = 1.0f;
    full.inHealRing = true;
    writeFieldExtraPlayer(w, full);
    CHECK(w.buf.size() == 1 + 5); // 1 B = packet kind of test writer
}

TEST_CASE("Medic Station: heals in ring during regen delay, even in Hardcore, and stops after 19 s") {
    const auto values = loadTestValues();
    const MedicStationValues& mv = values->medicStation;
    REQUIRE(values->player.regenDelay > 2.5f);

    for (const bool hardcore : {false, true}) {
        CAPTURE(hardcore);
        auto game = fieldGame(FieldUpgradeKind::MedicStation, values);
        if (hardcore) game->setHardcore(true);
        game->step({});
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(game->state().fieldKs.field.stations.size() == 1);
        CHECK(countKind(game->events(), EventKind::MedicStationPlaced) == 1);
        CHECK(game->state().player.fieldCharge == doctest::Approx(0.0f));
        const MedicStation st = game->state().fieldKs.field.stations[0];
        CHECK(st.duration == doctest::Approx(mv.duration));
        CHECK(st.health == doctest::Approx(mv.stationHp));
        CHECK(length(st.pos - game->state().player.pos) < 1.5f);

        // Hit: normal regeneration now pauses for 4 s; inside the ring the station still heals.
        game->setArmor(0.0f);
        game->damagePlayer(60.0f, {0.0f, 0.0f, 10.0f});
        const float hpAfterHit = game->state().player.health;
        REQUIRE(hpAfterHit < game->state().player.healthMax - 30.0f);
        runTicks(*game, 0, seconds(2.0f));
        CHECK(game->state().player.fieldExtra.inHealRing);
        CHECK(game->state().player.health == doctest::Approx(hpAfterHit + 2.0f * mv.healPerSec).epsilon(0.03));

        // Station expires after 19 s ("expired" event), ring prompt disappears.
        bool expiredSeen = false;
        for (int t = 0; t < seconds(mv.duration) && !game->state().fieldKs.field.stations.empty(); ++t) {
            game->step({});
            expiredSeen = expiredSeen || countKind(game->events(), EventKind::MedicStationEnded, 0) > 0;
        }
        CHECK(game->state().fieldKs.field.stations.empty());
        CHECK(expiredSeen);
        game->step({});
        CHECK_FALSE(game->state().player.fieldExtra.inHealRing);

        // Another hit: without station, no healing during regen delay.
        game->setArmor(0.0f);
        game->damagePlayer(40.0f, {0.0f, 0.0f, 10.0f});
        const float hp2 = game->state().player.health;
        runTicks(*game, 0, seconds(2.0f));
        CHECK(game->state().player.health == doctest::Approx(hp2));
    }

    // Counter-check without station: nothing heals in the first 2 s after a hit.
    auto without = fieldGame(FieldUpgradeKind::MedicStation, values);
    without->step({});
    without->setArmor(0.0f);
    without->damagePlayer(60.0f, {0.0f, 0.0f, 10.0f});
    const float hp = without->state().player.health;
    runTicks(*without, 0, seconds(2.0f));
    CHECK(without->state().player.health == doctest::Approx(hp));
    CHECK_FALSE(without->state().player.fieldExtra.inHealRing);
}

TEST_CASE("Medic Station: at most one own station, heal ring only within radius, explosions destroy it") {
    const auto values = loadTestValues();
    auto game = fieldGame(FieldUpgradeKind::MedicStation, values);
    game->setInvulnerable(true);
    game->step({});
    game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
    REQUIRE(game->state().fieldKs.field.stations.size() == 1);
    // Second station replaces the first.
    game->mutableState().player.fieldCharge = 1.0f;
    runTicks(*game, 0, 20);
    game->step({BTN_FIELD_UPGRADE, PI, 0.0f});
    CHECK(game->state().fieldKs.field.stations.size() == 1);
    CHECK(countKind(game->events(), EventKind::MedicStationEnded) == 1);
    CHECK(game->state().fieldKs.field.stations[0].age < 0.05f);

    // Outside radius, no ring.
    const Vec3 pos = game->state().fieldKs.field.stations[0].pos;
    game->teleportPlayer(pos + Vec3{values->medicStation.radius + 1.0f, 0.0f, 0.0f}, 0.0f);
    game->step({});
    CHECK_FALSE(game->state().player.fieldExtra.inHealRing);
    game->teleportPlayer(pos + Vec3{values->medicStation.radius - 0.5f, 0.0f, 0.0f}, 0.0f);
    game->step({});
    CHECK(game->state().player.fieldExtra.inHealRing);

    // Cook own frag grenades in hand right next to the station: explosions damage it until "destroyed".
    game->teleportPlayer(pos + Vec3{0.8f, 0.0f, 0.0f}, 0.0f);
    bool destroyed = false;
    for (int g = 0; g < 4 && !destroyed; ++g) {
        game->mutableState().player.fragGrenades = 2;
        for (int t = 0; t < 300 && !destroyed; ++t) {
            game->step({BTN_GRENADE, 0.0f, 0.0f});
            destroyed = countKind(game->events(), EventKind::MedicStationEnded, 1) > 0;
            if (!game->state().fieldKs.field.stations.empty()) {
                CHECK(game->state().fieldKs.field.stations[0].health <= values->medicStation.stationHp);
            }
        }
        game->step({});
        destroyed = destroyed || countKind(game->events(), EventKind::MedicStationEnded, 1) > 0;
    }
    CHECK(destroyed);
    CHECK(game->state().fieldKs.field.stations.empty());
}

TEST_CASE("Medic Station (co-op core): reviving in ring is faster, injured teammate is healed") {
    Values wk = *loadTestValues();
    wk.frag.selfDamageFactor = 2.5f; // one cooked grenade downs the player (like test_equipment_new)
    const auto values = std::make_shared<const Values>(wk);
    const Loadout l = fieldLoadout(FieldUpgradeKind::MedicStation);

    // Returns revive progress after `ticks` ticks of [E]; withStation: station between both players.
    auto reviveProgressAfter = [&](bool withStation, int ticks) {
        auto game = std::make_unique<Game>(fieldMap(), values, 77, l);
        game->enableCoop(true);
        game->stopWaves();
        REQUIRE(game->addCoopPlayer(0, "Alpha", l, false));
        REQUIRE(game->addCoopPlayer(1, "Bravo", l, false));
        const std::array<bool, MAX_COOP_PLAYERS> active{true, true};
        std::array<Input, MAX_COOP_PLAYERS> eMove{};
        eMove[0].yaw = PI * 0.5f;
        eMove[0].buttons = BTN_FORWARD;
        for (int t = 0; t < 20; ++t) game->stepCoop(eMove, active);
        for (int g = 0; g < 3 && !game->stateForPlayer(1).player.downed; ++g) {
            std::array<Input, MAX_COOP_PLAYERS> eFrag{};
            eFrag[1].buttons = BTN_GRENADE;
            for (int t = 0; t < 200 && !game->stateForPlayer(1).player.downed; ++t) game->stepCoop(eFrag, active);
            game->stepCoop({}, active);
        }
        REQUIRE(game->stateForPlayer(1).player.downed);
        if (withStation) {
            MedicStation st;
            st.owner = 0;
            st.pos = game->stateForPlayer(1).player.pos;
            st.duration = values->medicStation.duration;
            st.health = values->medicStation.stationHp;
            game->mutableState().fieldKs.field.stations.push_back(st);
            game->stepCoop({}, active);
            CHECK(game->stateForPlayer(1).player.fieldExtra.inHealRing); // even while downed: ring prompt
            CHECK(game->stateForPlayer(1).player.health == doctest::Approx(0.0f)); // does not heal downed players up
        }
        std::array<Input, MAX_COOP_PLAYERS> eRevive{};
        eRevive[0].buttons = BTN_PLATE;
        for (int t = 0; t < ticks; ++t) game->stepCoop(eRevive, active);
        return game->stateForPlayer(1).player.reviveProgress;
    };
    const int ticks = 30;
    const float without = reviveProgressAfter(false, ticks);
    const float with = reviveProgressAfter(true, ticks);
    REQUIRE(without > 0.0f);
    MESSAGE("Revive progress after 0.5 s: without station " << without << ", in ring " << with);
    CHECK(with == doctest::Approx(without / values->medicStation.reviveFactor).epsilon(0.03));

    // An injured (standing) teammate in the ring is healed, even during their regen delay.
    Values vl = *loadTestValues();
    vl.frag.selfDamageFactor = 2.0f; // one grenade (~210-300) eats armor (180) and injures, but does not down
    const auto valuesLight = std::make_shared<const Values>(vl);
    auto game = std::make_unique<Game>(fieldMap(), valuesLight, 78, l);
    game->enableCoop(true);
    game->stopWaves();
    REQUIRE(game->addCoopPlayer(0, "Alpha", l, false));
    REQUIRE(game->addCoopPlayer(1, "Bravo", l, false));
    const std::array<bool, MAX_COOP_PLAYERS> active{true, true};
    std::array<Input, MAX_COOP_PLAYERS> eFrag{};
    eFrag[1].buttons = BTN_GRENADE;
    float hp1 = game->stateForPlayer(1).player.health + game->stateForPlayer(1).player.armor;
    for (int t = 0; t < 240; ++t) {
        game->stepCoop(eFrag, active);
        const PlayerState& s1 = game->stateForPlayer(1).player;
        if (s1.health < s1.healthMax - 10.0f) break;
    }
    game->stepCoop({}, active);
    const PlayerState s1 = game->stateForPlayer(1).player;
    REQUIRE_FALSE(s1.downed);
    REQUIRE(s1.health < s1.healthMax - 10.0f);
    hp1 = s1.health;
    // Player 0 deploys the station with [C] (facing player 1).
    std::array<Input, MAX_COOP_PLAYERS> eC{};
    eC[0].buttons = BTN_FIELD_UPGRADE;
    eC[0].yaw = PI * 0.5f;
    game->stepCoop(eC, active);
    REQUIRE(game->state().fieldKs.field.stations.size() == 1);
    CHECK(game->state().fieldKs.field.stations[0].owner == 0);
    for (int t = 0; t < seconds(1.0f); ++t) game->stepCoop({}, active);
    const GameState z1 = game->stateForPlayer(1);
    CHECK(z1.player.fieldExtra.inHealRing);
    CHECK(z1.player.health == doctest::Approx(hp1 + values->medicStation.healPerSec).epsilon(0.05));
    // Teammate bits: player 0 sees player 1 "in heal ring" (bit 1).
    const GameState z0 = game->stateForPlayer(0);
    REQUIRE(z0.teammates.size() == 1);
    CHECK((z0.teammates[0].fieldNewBits & 2u) != 0u);
}

TEST_CASE("Special Magazine: +37% damage, full armor and helmet penetration, gone after reload") {
    const auto values = loadTestValues();
    const SpecialMagazineValues& sm = values->specialMagazine;
    const auto& rifle = values->assaultRifle;
    const JuggernautValues& j = values->juggernaut;
    REQUIRE(sm.damageFactor == doctest::Approx(1.37f));

    // Helper: [C] now triggers the real reload animation (Ammar, 29.11.2026) and inserts the
    // Special Magazine upon completion.
    auto loadSpecialComplete = [&](Game& g) {
        g.step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(g.state().weapon.reloading);
        int loadedEv = 0;
        for (int t = 0; t < seconds(6.0f) && g.state().weapon.reloading; ++t) {
            g.step({});
            loadedEv += countKind(g.events(), EventKind::SpecialMagLoaded);
        }
        REQUIRE_FALSE(g.state().weapon.reloading);
        return loadedEv;
    };

    // Unarmored Soldier, chest: exactly +37%.
    auto chestDamage = [&](EnemyType type, bool special) {
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 21);
        game->setInvulnerable(true);
        const int g = game->spawnEnemy(type, {0.0f, 0.0f, 8.0f}, 0.0f);
        REQUIRE(g >= 0);
        game->step({});
        if (special) {
            const int ev = loadSpecialComplete(*game);
            REQUIRE(game->state().player.fieldExtra.specialMagRounds == game->state().weapon.ammo);
            CHECK(ev == 1);
            CHECK(game->state().player.fieldCharge == doctest::Approx(0.0f));
        } else {
            game->step({});
        }
        const int before = game->state().player.fieldExtra.specialMagRounds;
        const float dmg = shootAt(*game, g, partCenter(enemy(*game, g), BodyPartKind::Chest, {0.0f, 0.1f, 0.0f}));
        if (special) CHECK(game->state().player.fieldExtra.specialMagRounds == before - 1);
        return dmg;
    };
    const float soldierNormal = chestDamage(EnemyType::Soldier, false);
    const float soldierSpecial = chestDamage(EnemyType::Soldier, true);
    MESSAGE("Soldier chest: normal " << soldierNormal << ", Special " << soldierSpecial);
    CHECK(soldierNormal == doctest::Approx(rifle.damage * rifle.bodyFactor));
    CHECK(soldierSpecial == doctest::Approx(soldierNormal * sm.damageFactor));

    // Juggernaut, chest: body armor protects normally (armorFactor), special ammo penetrates fully.
    const float juggNormal = chestDamage(EnemyType::Juggernaut, false);
    const float juggSpecial = chestDamage(EnemyType::Juggernaut, true);
    MESSAGE("Juggernaut chest: normal " << juggNormal << ", Special " << juggSpecial);
    CHECK(juggNormal == doctest::Approx(rifle.damage * rifle.bodyFactor * j.armorFactor));
    CHECK(juggSpecial == doctest::Approx(rifle.damage * rifle.bodyFactor * sm.damageFactor));

    // Helmet: a normal headshot bounces off the helmet; a Special headshot rips it off and hits fully.
    for (const bool special : {false, true}) {
        CAPTURE(special);
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 22);
        game->setInvulnerable(true);
        const int g = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 12.0f}, 0.0f);
        REQUIRE(enemy(*game, g).helmet);
        game->step({});
        if (special) (void)loadSpecialComplete(*game);
        else game->step({});
        const float dmg = shootAt(*game, g, partCenter(enemy(*game, g), BodyPartKind::Head));
        if (special) {
            CHECK_FALSE(enemy(*game, g).helmet);
            CHECK(dmg == doctest::Approx(rifle.damage * rifle.headFactor * sm.damageFactor).epsilon(0.02));
        } else {
            CHECK(enemy(*game, g).helmet);
            CHECK(dmg == doctest::Approx(0.0f));
        }
    }

    // After reloading, the effect is gone.
    auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 23);
    game->setInvulnerable(true);
    const int g = game->spawnEnemy(EnemyType::Juggernaut, {0.0f, 0.0f, 8.0f}, 0.0f);
    game->step({});
    (void)loadSpecialComplete(*game);
    const Vec3 chest = partCenter(enemy(*game, g), BodyPartKind::Chest, {0.0f, 0.1f, 0.0f});
    CHECK(shootAt(*game, g, chest) == doctest::Approx(rifle.damage * rifle.bodyFactor * sm.damageFactor));
    REQUIRE(game->state().player.fieldExtra.specialMagRounds > 0);
    game->step({BTN_RELOAD, 0.0f, 0.0f});
    REQUIRE(game->state().weapon.reloading);
    for (int t = 0; t < seconds(6.0f) && game->state().weapon.reloading; ++t) game->step({});
    REQUIRE_FALSE(game->state().weapon.reloading);
    CHECK(game->state().player.fieldExtra.specialMagRounds == 0);
    CHECK(shootAt(*game, g, chest) == doctest::Approx(rifle.damage * rifle.bodyFactor * j.armorFactor));
}

TEST_CASE("Special Magazine: weapon swap stashes special rounds, empty ends it, projectile weapons cannot trigger") {
    const auto values = loadTestValues();
    const auto& rifle = values->assaultRifle;
    // Switch to pistol and back: the special rounds remain in the rifle magazine.
    {
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 31);
        game->setInvulnerable(true);
        const int g = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, 0.0f);
        game->step({});
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        for (int t = 0; t < seconds(6.0f) && game->state().weapon.reloading; ++t) game->step({});
        const int loaded = game->state().player.fieldExtra.specialMagRounds;
        REQUIRE(loaded > 0);
        REQUIRE(equipWeapon(*game, static_cast<WeaponClass>(game->state().weaponSlots[1].weaponClass)));
        CHECK(game->state().player.fieldExtra.specialMagRounds == 0); // Pistol: normal ammo
        game->step({BTN_WEAPON_1, 0.0f, 0.0f});
        for (int t = 0; t < 120 && game->state().player.swapRatio > 0.0f; ++t) game->step({});
        REQUIRE(game->weapon().weaponClass == WeaponClass::AssaultRifle);
        CHECK(game->state().player.fieldExtra.specialMagRounds == loaded);
        const float dmg = shootAt(*game, g, partCenter(enemy(*game, g), BodyPartKind::Chest, {0.0f, 0.1f, 0.0f}));
        CHECK(dmg == doctest::Approx(rifle.damage * rifle.bodyFactor * values->specialMagazine.damageFactor));
    }
    // Shoot magazine empty: ends with "empty" event.
    {
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 32);
        game->setInvulnerable(true);
        game->step({});
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        for (int t = 0; t < seconds(6.0f) && game->state().weapon.reloading; ++t) game->step({});
        runTicks(*game, 0, 10);
        int emptyEv = 0, specialShots = 0;
        for (int t = 0; t < seconds(6.0f) && game->state().weapon.ammo > 0; ++t) {
            game->step({BTN_FIRE, 0.0f, 0.3f});
            emptyEv += countKind(game->events(), EventKind::SpecialMagEmpty, 0);
            specialShots += countKind(game->events(), EventKind::SpecialMagShot);
        }
        game->step({});
        emptyEv += countKind(game->events(), EventKind::SpecialMagEmpty, 0);
        CHECK(specialShots >= rifle.magazine);
        CHECK(emptyEv == 1);
        CHECK(game->state().player.fieldExtra.specialMagRounds == 0);
    }
    // Crossbow (projectile) and RPG-7: cannot trigger, charge stays full, short click as feedback.
    for (const WeaponClass wc : {WeaponClass::Crossbow, WeaponClass::Rpg}) {
        CAPTURE(static_cast<int>(wc));
        Loadout l;
        l.secondary = wc;
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 33, l);
        game->setInvulnerable(true);
        REQUIRE(equipWeapon(*game, wc));
        game->mutableState().player.fieldCharge = 1.0f;
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        CHECK(game->state().player.fieldCharge == doctest::Approx(1.0f));
        CHECK(game->state().player.fieldExtra.specialMagRounds == 0);
        CHECK(countKind(game->events(), EventKind::SpecialMagEmpty, 1) == 1);
    }
}

TEST_CASE("Emergency Adrenaline (Solo): absorbs a lethal hit, not a second time, ready again after cooldown") {
    Values wk = *loadTestValues();
    const float realCooldown = wk.field.cooldownAdrenaline;
    wk.field.cooldownAdrenaline = 10.0f; // Test run: short cooldown so the test stays fast
    const auto values = std::make_shared<const Values>(wk);
    const AdrenalineValues& av = values->adrenaline;
    CHECK(realCooldown == doctest::Approx(150.0f));

    auto game = fieldGame(FieldUpgradeKind::EmergencyAdrenaline, values, 41);
    game->startWave(1); // Combat: field charge only recharges during combat waves
    game->setInvulnerable(true);
    runTicks(*game, 0, 5);
    game->mutableState().player.fieldCharge = 1.0f;
    game->mutableState().player.stunRemaining = 1.0f; // Phantom stun currently active
    game->setArmor(0.0f);
    game->setInvulnerable(false);

    // 1. Lethal hit: absorbed, stands with 50% HP, charge empty, briefly invulnerable.
    game->damagePlayer(9999.0f, {0.0f, 0.0f, 10.0f});
    const PlayerState& s = game->state().player;
    REQUIRE_FALSE(s.dead);
    CHECK_FALSE(s.downed);
    CHECK(s.health == doctest::Approx(s.healthMax * av.hpRatio));
    CHECK(s.fieldCharge == doctest::Approx(0.0f));
    CHECK(s.fieldExtra.adrenalineShieldRem == doctest::Approx(av.invulnerableDuration));
    CHECK(s.fieldExtra.reviveFraction == doctest::Approx(1.0f));
    CHECK(s.stunRemaining == doctest::Approx(0.0f));
    CHECK(countKind(game->events(), EventKind::AdrenalineStandUp) == 1);
    // During invulnerability: no damage.
    const float hpProtected = s.health;
    game->damagePlayer(9999.0f, {0.0f, 0.0f, 10.0f});
    CHECK_FALSE(s.dead);
    CHECK(s.health == doctest::Approx(hpProtected));

    // 2. After protection, charge not full yet: a lethal hit kills (not a second time).
    {
        auto second = fieldGame(FieldUpgradeKind::EmergencyAdrenaline, values, 42);
        second->startWave(1);
        second->mutableState().player.fieldCharge = 1.0f;
        second->setArmor(0.0f);
        second->damagePlayer(9999.0f, {0.0f, 0.0f, 10.0f});
        REQUIRE_FALSE(second->state().player.dead);
        second->setInvulnerable(true);
        runTicks(*second, 0, seconds(av.invulnerableDuration + 0.3f));
        CHECK(second->state().player.fieldExtra.adrenalineShieldRem == doctest::Approx(0.0f));
        REQUIRE(second->state().player.fieldCharge < 0.999f);
        second->setInvulnerable(false);
        second->setArmor(0.0f);
        second->damagePlayer(9999.0f, {0.0f, 0.0f, 10.0f});
        CHECK(second->state().player.dead);
        CHECK(countKind(second->events(), EventKind::AdrenalineStandUp) == 0);
    }

    // 3. After cooldown (combat wave) ready again ("ready" event) and absorbs again.
    game->setInvulnerable(true);
    int readyEvents = 0;
    for (int t = 0; t < seconds(values->field.cooldownAdrenaline + 0.5f); ++t) {
        game->step({});
        readyEvents += countKind(game->events(), EventKind::AdrenalineReady);
    }
    REQUIRE(game->state().waves.phase == WavePhase::Combat);
    CHECK(game->state().player.fieldCharge >= 0.999f);
    CHECK(readyEvents == 1);
    game->setInvulnerable(false);
    game->setArmor(0.0f);
    game->damagePlayer(9999.0f, {0.0f, 0.0f, 10.0f});
    CHECK_FALSE(game->state().player.dead);
    CHECK(countKind(game->events(), EventKind::AdrenalineStandUp) == 1);
    game->setInvulnerable(true);
}

TEST_CASE("Emergency Adrenaline: jammed under Technician EMP, in co-op stands up immediately instead of downed") {
    const auto values = loadTestValues();
    // EMP: absorbs nothing (charge stays full, player dies).
    {
        auto game = fieldGame(FieldUpgradeKind::EmergencyAdrenaline, values, 51);
        game->step({});
        game->testSetBossEffects(3.0f, 0.0f);
        game->mutableState().player.fieldCharge = 1.0f;
        game->setArmor(0.0f);
        game->damagePlayer(9999.0f, {0.0f, 0.0f, 10.0f});
        CHECK(game->state().player.dead);
        CHECK(game->state().player.fieldCharge == doctest::Approx(1.0f));
    }
    // Co-op: player 1 cooks a grenade in hand. With full Adrenaline charge, they do not go down.
    Values wk = *loadTestValues();
    wk.frag.selfDamageFactor = 2.5f;
    const auto valuesCoop = std::make_shared<const Values>(wk);
    const Loadout l = fieldLoadout(FieldUpgradeKind::EmergencyAdrenaline);
    auto game = std::make_unique<Game>(fieldMap(), valuesCoop, 52, l);
    game->enableCoop(true);
    game->stopWaves();
    REQUIRE(game->addCoopPlayer(0, "Alpha", l, false));
    REQUIRE(game->addCoopPlayer(1, "Bravo", l, false));
    const std::array<bool, MAX_COOP_PLAYERS> active{true, true};
    REQUIRE(game->stateForPlayer(1).player.fieldCharge >= 0.999f);
    std::array<Input, MAX_COOP_PLAYERS> eFrag{};
    eFrag[1].buttons = BTN_GRENADE;
    bool stoodUp = false;
    for (int t = 0; t < 240 && !stoodUp; ++t) {
        game->stepCoop(eFrag, active);
        for (const Event& e : game->events()) {
            if (e.kind == EventKind::AdrenalineStandUp && e.player == 1) stoodUp = true;
        }
        REQUIRE_FALSE(game->stateForPlayer(1).player.downed);
    }
    CHECK(stoodUp);
    const GameState z1 = game->stateForPlayer(1);
    CHECK_FALSE(z1.player.downed);
    CHECK(z1.player.fieldCharge == doctest::Approx(0.0f));
    CHECK(z1.player.fieldExtra.adrenalineShieldRem > 0.0f);
    CHECK(game->stateForPlayer(0).player.fieldCharge >= 0.999f); // Player 0 untouched
}


TEST_CASE("Special Magazine (co-op core): when downed, special ammo is gone even after revive") {
    Values wk = *loadTestValues();
    wk.frag.selfDamageFactor = 2.5f; // one cooked grenade downs the player
    const auto values = std::make_shared<const Values>(wk);
    const Loadout l = fieldLoadout(FieldUpgradeKind::SpecialMagazine);
    auto game = std::make_unique<Game>(fieldMap(), values, 61, l);
    game->enableCoop(true);
    game->stopWaves();
    REQUIRE(game->addCoopPlayer(0, "Alpha", l, false));
    REQUIRE(game->addCoopPlayer(1, "Bravo", l, false));
    const std::array<bool, MAX_COOP_PLAYERS> active{true, true};
    std::array<Input, MAX_COOP_PLAYERS> eC{};
    eC[1].buttons = BTN_FIELD_UPGRADE;
    game->stepCoop(eC, active);
    for (int t = 0; t < seconds(6.0f) && game->stateForPlayer(1).weapon.reloading; ++t) game->stepCoop({}, active);
    REQUIRE(game->stateForPlayer(1).player.fieldExtra.specialMagRounds > 0);
    std::array<Input, MAX_COOP_PLAYERS> eMove{};
    eMove[0].yaw = PI * 0.5f;
    eMove[0].buttons = BTN_FORWARD;
    for (int t = 0; t < 20; ++t) game->stepCoop(eMove, active);
    for (int g = 0; g < 3 && !game->stateForPlayer(1).player.downed; ++g) {
        std::array<Input, MAX_COOP_PLAYERS> eFrag{};
        eFrag[1].buttons = BTN_GRENADE;
        for (int t = 0; t < 200 && !game->stateForPlayer(1).player.downed; ++t) game->stepCoop(eFrag, active);
        game->stepCoop({}, active);
    }
    REQUIRE(game->stateForPlayer(1).player.downed);
    CHECK(game->stateForPlayer(1).player.fieldExtra.specialMagRounds == 0);
    // Teammate bit "Special Magazine" is off (no bright tracer on downed pistol).
    const GameState z0 = game->stateForPlayer(0);
    REQUIRE(z0.teammates.size() == 1);
    CHECK((z0.teammates[0].fieldNewBits & 1u) == 0u);
    // Revive: afterwards normal ammo is in the magazine.
    std::array<Input, MAX_COOP_PLAYERS> eRevive{};
    eRevive[0].buttons = BTN_PLATE;
    for (int t = 0; t < seconds(COOP_REVIVE_DURATION) + 10 && game->stateForPlayer(1).player.downed; ++t) {
        game->stepCoop(eRevive, active);
    }
    REQUIRE_FALSE(game->stateForPlayer(1).player.downed);
    for (int t = 0; t < 40; ++t) game->stepCoop({}, active);
    CHECK(game->stateForPlayer(1).player.fieldExtra.specialMagRounds == 0);
}

namespace {

// Two real NetClients (ENet) against a local CoopServer on 127.0.0.1:27971 (port for group "feld").
// Client 0 joins first (Host), Client 1 second (Guest, NOT the host).
struct NetTestClient {
    NetClient net;
    std::string name, loadout;
    int slot = -1;
    bool round = false, hasSnapshot = false, hasFieldKs = false;
    PacketSnapshot snap;
    PacketFieldKsWorld fieldKs;
    std::vector<Event> events;
    std::uint32_t seq = 1, keys = 0;
    float yaw = 0.0f;
};

struct NetTestRound {
    static constexpr std::uint16_t PORT = 27971;
    CoopServer server;
    std::array<NetTestClient, 2> c;
    std::vector<NetClient::Message> msgs;

    explicit NetTestRound(std::shared_ptr<const Values> w) : server(std::move(w), true) {}

    void process(NetTestClient& k) {
        k.net.poll(msgs);
        for (const auto& msg : msgs) {
            if (msg.kind == NetClient::Message::Kind::Connected) {
                PacketHello h;
                h.name = k.name;
                h.loadoutText = k.loadout;
                k.net.send(packHello(h), true);
            } else if (msg.kind == NetClient::Message::Kind::Packet) {
                if (msg.packetKind == PacketKind::Welcome) {
                    PacketWelcome wk;
                    if (unpackWelcome(msg.data.data(), msg.data.size(), wk) && wk.accepted) {
                        k.slot = wk.ownSlot;
                        PacketLobbyAction a;
                        a.ready = true;
                        k.net.send(packLobbyAction(a), true);
                    }
                } else if (msg.packetKind == PacketKind::RoundStart) {
                    k.round = true;
                } else if (msg.packetKind == PacketKind::Snapshot) {
                    PacketSnapshot sn;
                    if (unpackSnapshot(msg.data.data(), msg.data.size(), sn)) {
                        k.snap = std::move(sn);
                        k.hasSnapshot = true;
                    }
                } else if (msg.packetKind == PacketKind::FieldKsWorld) {
                    PacketFieldKsWorld fk;
                    if (unpackFieldKsWorld(msg.data.data(), msg.data.size(), fk)) {
                        k.fieldKs = std::move(fk);
                        k.hasFieldKs = true;
                    }
                } else if (msg.packetKind == PacketKind::EventPacket) {
                    PacketEvents pe;
                    if (unpackEvent(msg.data.data(), msg.data.size(), pe)) {
                        for (const Event& e : pe.events) k.events.push_back(e);
                    }
                }
            }
        }
    }

    void tick() {
        for (NetTestClient& k : c) {
            if (!k.round) continue;
            PacketClientInput ce;
            ce.seq = k.seq++;
            ce.input.buttons = k.keys;
            ce.input.yaw = k.yaw;
            k.net.send(packClientInput(ce), false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.step();
        for (NetTestClient& k : c) process(k);
    }

    // Starts server and both clients until both are in the round. Returns the server's game core.
    Game* start(const std::string& loadoutHost, const std::string& loadoutGuest) {
        std::string error;
        REQUIRE_MESSAGE(server.start(PORT, &error), error);
        c[0].name = "Host";
        c[0].loadout = loadoutHost;
        c[1].name = "Guest";
        c[1].loadout = loadoutGuest;
        REQUIRE_MESSAGE(c[0].net.connect("127.0.0.1", PORT, &error), error);
        for (int i = 0; i < 100 && c[0].slot < 0; ++i) tick();
        REQUIRE(c[0].slot >= 0);
        REQUIRE_MESSAGE(c[1].net.connect("127.0.0.1", PORT, &error), error);
        for (int i = 0; i < 600 && !(c[0].round && c[1].round && c[0].hasSnapshot && c[1].hasSnapshot); ++i) tick();
        REQUIRE(c[1].round);
        REQUIRE(c[1].hasSnapshot);
        REQUIRE(c[1].slot >= 0);
        CHECK(c[1].slot != c[0].slot);
        Game* sp = const_cast<Game*>(server.game());
        REQUIRE(sp != nullptr);
        sp->setEnemiesStandStill(true);
        sp->stopWaves();
        for (int i = 0; i < 10; ++i) tick();
        return sp;
    }

    void stop() {
        for (NetTestClient& k : c) k.net.disconnect();
        server.stop();
    }
};

} // namespace

TEST_CASE("Field new (Net): second client (non-host) sees station, heal ring, Special Magazine, and bright tracer") {
    NetTestRound r(std::make_shared<Values>(*loadTestValues()));
    Game* sp = r.start("primary=assault_rifle;field=medic", "primary=assault_rifle;field=special_mag");
    sp->setInvulnerable(true);
    NetTestClient& host = r.c[0];
    NetTestClient& guest = r.c[1];
    const Vec3 o0 = sp->stateForPlayer(host.slot).player.pos;
    const Vec3 o1 = sp->stateForPlayer(guest.slot).player.pos;
    REQUIRE(sp->stateForPlayer(host.slot).player.fieldCharge >= 0.999f);
    REQUIRE(sp->stateForPlayer(guest.slot).player.fieldCharge >= 0.999f);

    // Host deploys station with [C] (facing guest); guest starts Special Magazine reload animation with [C].
    host.yaw = std::atan2(o1.x - o0.x, o1.z - o0.z);
    host.keys = BTN_FIELD_UPGRADE;
    guest.keys = BTN_FIELD_UPGRADE;
    r.tick();
    host.keys = guest.keys = 0;
    // Wait until guest's reload animation (~2.2 s = ~132 ticks) completes.
    for (int i = 0; i < 190; ++i) r.tick();

    REQUIRE(guest.hasFieldKs);
    REQUIRE(guest.fieldKs.world.field.stations.size() == 1);
    CHECK(guest.fieldKs.world.field.stations[0].owner == host.slot);
    CHECK(guest.fieldKs.world.field.stations[0].age > 0.0f);
    CHECK(guest.snap.hasFieldKs);
    CHECK(guest.snap.player.fieldExtra.inHealRing);               // HUD: "in heal ring"
    CHECK(guest.snap.player.fieldExtra.specialMagRounds > 0);     // HUD: colored counter
    CHECK(guest.snap.player.fieldExtra.specialMagRounds == guest.snap.weapon.ammo);
    CHECK(guest.snap.player.fieldCharge < 0.01f);
    bool deployed = false, hum = false, loaded = false;
    for (const Event& e : guest.events) {
        deployed = deployed || e.kind == EventKind::MedicStationPlaced;
        hum = hum || e.kind == EventKind::MedicStationHeal;
        loaded = loaded || (e.kind == EventKind::SpecialMagLoaded && e.player == guest.slot);
    }
    CHECK(deployed);
    CHECK(loaded);
    // Hum pulse every 1.2 s: after another 1.5 s one has arrived at the guest.
    for (int i = 0; i < 90 && !hum; ++i) {
        r.tick();
        for (const Event& e : guest.events) hum = hum || e.kind == EventKind::MedicStationHeal;
    }
    CHECK(hum);
    // Guest sees host as teammate with the "in heal ring" bit (host stands next to their station).
    bool hostInRing = false;
    for (const TeammateState& m : guest.snap.teammates) {
        if (m.slot == host.slot) hostInRing = (m.fieldNewBits & 2u) != 0u;
    }
    CHECK(hostInRing);

    // Guest fires: both clients receive SpecialMagShot with direction (used to draw bright tracer),
    // and host sees the "Special Magazine" teammate bit on the guest.
    guest.events.clear();
    host.events.clear();
    guest.keys = BTN_FIRE;
    for (int i = 0; i < 20; ++i) r.tick();
    guest.keys = 0;
    for (int i = 0; i < 6; ++i) r.tick();
    int tracersGuest = 0, tracersHost = 0;
    for (const Event& e : guest.events) {
        if (e.kind != EventKind::SpecialMagShot || e.player != guest.slot) continue;
        ++tracersGuest;
        CHECK(length(e.direction) == doctest::Approx(1.0f).epsilon(0.01));
    }
    for (const Event& e : host.events) {
        if (e.kind == EventKind::SpecialMagShot && e.player == guest.slot) ++tracersHost;
    }
    MESSAGE("Guest special shots: on guest " << tracersGuest << ", on host " << tracersHost);
    CHECK(tracersGuest >= 3);
    CHECK(tracersHost == tracersGuest);
    bool guestSpecialBit = false;
    for (const TeammateState& m : host.snap.teammates) {
        if (m.slot == guest.slot) guestSpecialBit = (m.fieldNewBits & 1u) != 0u;
    }
    CHECK(guestSpecialBit);
    CHECK(guest.snap.player.fieldExtra.specialMagRounds == guest.snap.weapon.ammo);
    r.stop();
}

TEST_CASE("Field new (Net): guest's Emergency Adrenaline prevents going downed (local CoopServer)") {
    auto w = std::make_shared<Values>(*loadTestValues());
    w->frag.selfDamageFactor = 5.0f; // cooked grenade is guaranteed lethal (would down), regardless of where it blows
    NetTestRound r(w);
    Game* sp = r.start("primary=assault_rifle", "primary=assault_rifle;field=adrenaline");
    NetTestClient& guest = r.c[1];
    REQUIRE(guest.snap.player.fieldCharge >= 0.999f);
    REQUIRE(sp->stateForPlayer(guest.slot).player.fieldKind ==
            static_cast<std::uint8_t>(FieldUpgradeKind::EmergencyAdrenaline));
    guest.keys = BTN_GRENADE; // cook grenade in hand until it detonates
    bool stoodUp = false;
    for (int i = 0; i < 260 && !stoodUp; ++i) {
        r.tick();
        for (const Event& e : guest.events) {
            stoodUp = stoodUp || (e.kind == EventKind::AdrenalineStandUp && e.player == guest.slot);
        }
        REQUIRE_FALSE(sp->stateForPlayer(guest.slot).player.downed);
    }
    guest.keys = 0;
    REQUIRE(stoodUp);
    for (int i = 0; i < 4; ++i) r.tick();
    // Guest sees in own snapshot: standing, charge empty, shield active (HUD: heartbeat pulse + "Invulnerable").
    CHECK_FALSE(guest.snap.player.downed);
    CHECK_FALSE(guest.snap.player.dead);
    CHECK(guest.snap.player.fieldCharge < 0.01f);
    CHECK(guest.snap.player.fieldExtra.adrenalineShieldRem > 0.0f);
    CHECK(guest.snap.player.health == doctest::Approx(guest.snap.player.healthMax * w->adrenaline.hpRatio).epsilon(0.02));
    r.stop();
}

TEST_CASE("Special Magazine: reloading underbarrel weapon keeps special ammo in main magazine (Reviewer-1, Bug 4)") {
    const auto values = loadTestValues();
    const Loadout l = loadoutFromText("primary=assault_rifle;assault_rifle:underbarrel=underbarrel_shotgun;field=special_mag");
    auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 71, l);
    game->setInvulnerable(true);
    REQUIRE(game->weapon().underbarrel == UnderbarrelKind::Shotgun);
    game->step({});
    game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
    for (int t = 0; t < seconds(6.0f) && game->state().weapon.reloading; ++t) game->step({});
    const int loaded = game->state().player.fieldExtra.specialMagRounds;
    REQUIRE(loaded > 0);
    runTicks(*game, 0, 30);

    // Switch to underbarrel shotgun, fire once, reload it.
    game->step({BTN_UNDERBARREL, 0.0f, 0.0f});
    runTicks(*game, 0, 30);
    REQUIRE(game->state().weapon.underbarrelActive);
    const int ubFull = game->state().weapon.underbarrelAmmo;
    game->step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(*game, 0, 30);
    REQUIRE(game->state().weapon.underbarrelAmmo < ubFull);
    game->step({BTN_RELOAD, 0.0f, 0.0f});
    REQUIRE(game->state().weapon.reloading);
    for (int t = 0; t < seconds(8.0f) && game->state().weapon.reloading; ++t) {
        game->step({});
        REQUIRE(game->state().player.fieldExtra.specialMagRounds == loaded); // main magazine stays intact
    }
    REQUIRE_FALSE(game->state().weapon.reloading);
    CHECK(game->state().weapon.underbarrelAmmo == ubFull);
    CHECK(game->state().weapon.ammo == loaded);

    // Back to rifle: special ammo still works (hit +37%).
    game->step({BTN_UNDERBARREL, 0.0f, 0.0f});
    runTicks(*game, 0, 30);
    REQUIRE_FALSE(game->state().weapon.underbarrelActive);
    CHECK(game->state().player.fieldExtra.specialMagRounds == loaded);
    const int g = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, 0.0f);
    REQUIRE(g >= 0);
    const float dmg = shootAt(*game, g, partCenter(enemy(*game, g), BodyPartKind::Chest, {0.0f, 0.1f, 0.0f}));
    const auto& rifle = values->assaultRifle;
    CHECK(dmg == doctest::Approx(rifle.damage * rifle.bodyFactor * values->specialMagazine.damageFactor));

    // Real reload of the main weapon still ends the effect.
    game->step({BTN_RELOAD, 0.0f, 0.0f});
    REQUIRE(game->state().weapon.reloading);
    for (int t = 0; t < seconds(6.0f) && game->state().weapon.reloading; ++t) game->step({});
    CHECK(game->state().player.fieldExtra.specialMagRounds == 0);
}

TEST_CASE("Medic Station: each explosion counts exactly once, even two at the same spot in quick succession (Reviewer-1, Bug 2)") {
    const auto values = loadTestValues();
    const float full = values->medicStation.explosionDamage;
    REQUIRE(full > 0.0f);
    auto newStation = [&](std::uint64_t seed) {
        auto game = fieldGame(FieldUpgradeKind::MedicStation, values, seed);
        game->setInvulnerable(true);
        game->step({});
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(game->state().fieldKs.field.stations.size() == 1);
        return game;
    };
    // Explosion 1 m next to center of box, radius 8 m: damage = full * (1 - 1/8).
    constexpr float RADIUS = 8.0f;
    const float oneHit = full * (1.0f - 1.0f / RADIUS);
    REQUIRE(2.0f * oneHit > values->medicStation.stationHp); // two hits destroy the station
    REQUIRE(oneHit < values->medicStation.stationHp);

    // One explosion counts exactly once, even if it stays in the list for many ticks.
    {
        auto game = newStation(81);
        const MedicStation st = game->state().fieldKs.field.stations[0];
        const Vec3 pos = st.pos + Vec3{1.0f, 0.25f, 0.0f};
        game->mutableState().explosions.push_back({pos, RADIUS, 0.0f});
        game->step({});
        REQUIRE(game->state().fieldKs.field.stations.size() == 1);
        const float afterOne = game->state().fieldKs.field.stations[0].health;
        CHECK(afterOne == doctest::Approx(st.health - oneHit));
        runTicks(*game, 0, 40); // explosion ages and disappears (0.6 s)
        REQUIRE(game->state().fieldKs.field.stations.size() == 1);
        CHECK(game->state().fieldKs.field.stations[0].health == doctest::Approx(afterOne));
    }
    // Two explosions bit-identical at the same spot with same radius, one tick apart: both count.
    {
        auto game = newStation(82);
        const MedicStation st = game->state().fieldKs.field.stations[0];
        const Vec3 pos = st.pos + Vec3{1.0f, 0.25f, 0.0f};
        game->mutableState().explosions.push_back({pos, RADIUS, 0.0f});
        game->step({});
        REQUIRE(game->state().fieldKs.field.stations.size() == 1);
        CHECK(game->state().fieldKs.field.stations[0].health == doctest::Approx(st.health - oneHit));
        game->mutableState().explosions.push_back({pos, RADIUS, 0.0f});
        game->step({});
        CHECK(game->state().fieldKs.field.stations.empty());
        CHECK(countKind(game->events(), EventKind::MedicStationEnded, 1) == 1);
    }
}
TEST_CASE("Medic Station: ring heals only with line of sight, a wall blocks healing and HUD prompt (Ammar, Board #45)") {
    const auto values = loadTestValues();
    const MedicStationValues& mv = values->medicStation;
    Map m = fieldMap();
    // Wall across between player (z = 2) and box (z = 5): 6 m wide, 3 m tall, 0.3 m thick.
    m.blocks.push_back(wall({0.0f, 1.5f, 3.5f}, {6.0f, 3.0f, 0.3f}));
    Loadout l;
    l.field = FieldUpgradeKind::MedicStation;
    auto game = std::make_unique<Game>(m, values, 91, l);
    game->stopWaves();
    game->setEnemiesStandStill(true);
    MedicStation st;
    st.owner = 0;
    st.pos = {0.0f, 0.0f, 5.0f};
    st.duration = mv.duration;
    st.health = mv.stationHp;
    game->mutableState().fieldKs.field.stations.push_back(st);

    // Behind the wall, but within radius (3 m): no ring, no healing during regen delay.
    game->teleportPlayer({0.0f, 0.0f, 2.0f}, 0.0f);
    game->step({});
    REQUIRE(game->state().fieldKs.field.stations.size() == 1);
    REQUIRE(length(game->state().player.pos - st.pos) < mv.radius);
    game->setArmor(0.0f);
    game->damagePlayer(60.0f, {0.0f, 0.0f, 10.0f});
    const float hpBehindWall = game->state().player.health;
    runTicks(*game, 0, seconds(2.0f));
    CHECK_FALSE(game->state().player.fieldExtra.inHealRing);
    CHECK(game->state().player.health == doctest::Approx(hpBehindWall));

    // Beside the box, same distance, clear line of sight: ring and healing.
    game->teleportPlayer({3.0f, 0.0f, 5.0f}, 0.0f);
    game->step({});
    game->setArmor(0.0f);
    game->damagePlayer(20.0f, {0.0f, 0.0f, 10.0f}); // restart regen delay
    const float hpClear = game->state().player.health;
    runTicks(*game, 0, seconds(2.0f));
    CHECK(game->state().player.fieldExtra.inHealRing);
    CHECK(game->state().player.health == doctest::Approx(hpClear + 2.0f * mv.healPerSec).epsilon(0.03));

    // Back behind the wall: immediately no ring again.
    game->teleportPlayer({0.0f, 0.0f, 2.0f}, 0.0f);
    game->step({});
    CHECK_FALSE(game->state().player.fieldExtra.inHealRing);
}

TEST_CASE("Special Magazine (Ammar #9): reload animation at 100% full mag & R870, cancel without loss, client prediction") {
    const auto values = loadTestValues();

    SUBCASE("100% full magazine (0 reserve): real reload animation, then Special Magazine without reserve deduction") {
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 95);
        game->setInvulnerable(true);
        game->mutableState().weapon.reserve = 0; // no reserve!
        REQUIRE(game->state().weapon.ammo == game->state().weapon.magazine); // 100% full!
        game->step({});

        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        CHECK(game->state().weapon.reloading);
        CHECK(countKind(game->events(), EventKind::ReloadStart) == 1);
        CHECK(game->state().player.fieldCharge == doctest::Approx(1.0f)); // only consumed upon insertion!
        CHECK(game->state().player.fieldExtra.specialMagRounds == 0);

        // After a few ticks the reload animation visibly progresses (0 < reloadRatio < 1).
        for (int t = 0; t < 20; ++t) game->step({});
        CHECK(game->state().weapon.reloading);
        CHECK(game->state().weapon.reloadRatio > 0.05f);
        CHECK(game->state().weapon.reloadRatio < 0.95f);

        int loaded = 0, finished = 0;
        for (int t = 0; t < seconds(6.0f) && game->state().weapon.reloading; ++t) {
            game->step({});
            loaded += countKind(game->events(), EventKind::SpecialMagLoaded);
            finished += countKind(game->events(), EventKind::ReloadEnd);
        }
        CHECK_FALSE(game->state().weapon.reloading);
        CHECK(loaded == 1);
        CHECK(finished == 1);
        CHECK(game->state().player.fieldCharge == doctest::Approx(0.0f));
        CHECK(game->state().weapon.reserve == 0);
        CHECK(game->state().weapon.ammo == game->state().weapon.magazine + 1); // keep +1 in chamber
        CHECK(game->state().player.fieldExtra.specialMagRounds == game->state().weapon.ammo);
    }

    SUBCASE("Cancel during special reload (weapon swap) does not consume field charge") {
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 96);
        game->setInvulnerable(true);
        game->step({});
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(game->state().weapon.reloading);
        for (int t = 0; t < 15; ++t) game->step({});
        // Cancel via weapon swap to secondary:
        game->step({BTN_WEAPON_2, 0.0f, 0.0f});
        for (int t = 0; t < 60 && game->state().player.swapRatio > 0.0f; ++t) game->step({});
        CHECK_FALSE(game->state().weapon.reloading);
        CHECK(game->state().player.fieldCharge == doctest::Approx(1.0f)); // NO loss!
        CHECK(game->state().player.fieldExtra.specialMagRounds == 0);

        // Second attempt on secondary weapon (Glock 17) succeeds completely:
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(game->state().weapon.reloading);
        for (int t = 0; t < seconds(6.0f) && game->state().weapon.reloading; ++t) game->step({});
        CHECK(game->state().player.fieldCharge == doctest::Approx(0.0f));
        CHECK(game->state().player.fieldExtra.specialMagRounds == game->state().weapon.ammo);
        CHECK(game->state().player.fieldExtra.specialMagRounds > 0);
    }

    SUBCASE("Shotgun R870 (singleReload) at 100% full mag: clean animation + full Special Magazine") {
        Loadout l;
        l.primary = WeaponClass::Shotgun;
        auto game = fieldGame(FieldUpgradeKind::SpecialMagazine, values, 97, l);
        game->setInvulnerable(true);
        REQUIRE(game->weapon().singleReload);
        const int resBefore = game->state().weapon.reserve;
        game->step({});
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(game->state().weapon.reloading);
        int loaded = 0;
        for (int t = 0; t < seconds(5.0f) && game->state().weapon.reloading; ++t) {
            game->step({});
            loaded += countKind(game->events(), EventKind::SpecialMagLoaded);
        }
        CHECK_FALSE(game->state().weapon.reloading);
        CHECK(loaded == 1);
        CHECK(game->state().weapon.reserve == resBefore); // 0 reserve consumed
        CHECK(game->state().player.fieldCharge == doctest::Approx(0.0f));
        CHECK(game->state().player.fieldExtra.specialMagRounds == game->state().weapon.ammo);
    }

    SUBCASE("Co-op client prediction starts reload animation with 0 ms on [C]") {
        Loadout l;
        l.field = FieldUpgradeKind::SpecialMagazine;
        Game client(fieldMap(), values, 98, l);
        client.mutableState().player.fieldKind = static_cast<std::uint8_t>(FieldUpgradeKind::SpecialMagazine);
        client.mutableState().player.fieldCharge = 1.0f;
        client.stepClientPrediction({});
        REQUIRE_FALSE(client.state().weapon.reloading);
        client.stepClientPrediction({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        CHECK(client.state().weapon.reloading);
        CHECK(countKind(client.events(), EventKind::ReloadStart) == 1);
    }
}