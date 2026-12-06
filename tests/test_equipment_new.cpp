// Automated tests for Track A (Mega-Update v9): Molotov, C4, Claymore, Stim Syringe,
// Field Equipment (Ammo Box / Plate Box incl. co-op usedMask) and RPG-7.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"

#include <cmath>
#include <memory>

using namespace milly;
using namespace test_helpers;

namespace {

Map openWaveMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return m;
}

std::unique_ptr<Game> gameWithLoadout(const Loadout& l, std::shared_ptr<const Values> values, bool invulnerable = true) {
    auto g = std::make_unique<Game>(openWaveMap(), std::move(values), 42, l);
    g->stopWaves();
    g->setInvulnerable(invulnerable);
    g->setEnemiesStandStill(true);
    return g;
}

bool hasEvent(const Game& game, EventKind kind, int* valueOut = nullptr) {
    for (const Event& e : game.events()) {
        if (e.kind == kind) {
            if (valueOut) *valueOut = e.value;
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("Molotov: shatters on impact, creates fire field, and deals sustained burn damage") {
    const auto values = loadTestValues();
    Loadout l;
    l.lethal = LethalKind::Molotov;
    auto game = gameWithLoadout(l, values, false);
    const int enemy = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 9.5f}, PI);
    REQUIRE(enemy >= 0);

    // Throw Molotov forward (slightly downward so it lands near the enemy).
    const int beforeThrow = game->state().player.fragGrenades;
    REQUIRE(beforeThrow >= 1);
    game->step({BTN_GRENADE, 0.0f, -0.20f});
    CHECK(game->state().player.fragGrenades == beforeThrow - 1);
    REQUIRE_FALSE(game->state().grenades.empty());
    CHECK(game->state().grenades.back().kind == GRENADE_MOLOTOV);

    bool shattered = false;
    for (int t = 0; t < seconds(3.0f); ++t) {
        game->step({0, 0.0f, -0.20f});
        if (hasEvent(*game, EventKind::MolotovBreak)) {
            shattered = true;
            break;
        }
    }
    REQUIRE(shattered);
    REQUIRE(game->state().fireZones.size() == 1);

    // Place enemy directly inside the fire field and check DoT.
    const Vec3 ffPos = game->state().fireZones[0].pos;
    const int victim = game->spawnEnemy(EnemyType::Soldier, ffPos + Vec3{0.4f, 0.0f, 0.0f}, 0.0f);
    REQUIRE(victim >= 0);
    const float hpStart = game->state().soldiers[static_cast<std::size_t>(victim)].health;

    runTicks(*game, 0, seconds(1.5f));
    const SoldierState& sVictim = game->state().soldiers[static_cast<std::size_t>(victim)];
    CHECK(sVictim.health < hpStart - 30.0f);

    // Check self-damage: place player inside own fire (armor + health decrease).
    game->teleportPlayer(ffPos + Vec3{0.2f, 0.0f, 0.0f}, 0.0f);
    const float spArmorBefore = game->state().player.armor;
    const float spHpBefore = game->state().player.health;
    runTicks(*game, 0, seconds(0.8f));
    CHECK((game->state().player.armor < spArmorBefore || game->state().player.health < spHpBefore));

    // After burn duration expires, the fire field disappears again.
    runTicks(*game, 0, seconds(values->molotov.duration + 0.5f));
    CHECK(game->state().fireZones.empty());
}

TEST_CASE("C4: sticks to surface, reports C4Stick, and detonates via H or G with high anti-armor damage") {
    const auto values = loadTestValues();
    Loadout l;
    l.lethal = LethalKind::C4;
    auto game = gameWithLoadout(l, values, true);

    // Throw C4 -> flies as GRENADE_C4 -> sticks as WorldObjectKind::C4.
    game->step({BTN_GRENADE, 0.0f, -0.35f});
    REQUIRE_FALSE(game->state().grenades.empty());
    CHECK(game->state().grenades.back().kind == GRENADE_C4);

    bool stuck = false;
    for (int t = 0; t < seconds(3.0f); ++t) {
        game->step({0, 0.0f, -0.35f});
        if (hasEvent(*game, EventKind::C4Stick)) {
            stuck = true;
            break;
        }
    }
    REQUIRE(stuck);
    REQUIRE(game->state().player.hasC4Active);
    REQUIRE(game->state().worldObjects.size() == 1);
    CHECK(game->state().worldObjects[0].kind == WorldObjectKind::C4);

    // Place armored enemy right next to the C4.
    const Vec3 c4Pos = game->state().worldObjects[0].pos;
    const int armored = game->spawnEnemy(EnemyType::Armored, c4Pos + Vec3{0.8f, 0.0f, 0.0f}, 0.0f);
    REQUIRE(armored >= 0);

    // Remote detonate via key H (BTN_DETONATE_C4)!
    game->step({BTN_DETONATE_C4, 0.0f, 0.0f});
    CHECK(hasEvent(*game, EventKind::C4Detonate));
    int explValue = -1;
    CHECK(hasEvent(*game, EventKind::Explosion, &explValue));
    CHECK(explValue == EXPLOSION_C4);
    CHECK_FALSE(game->state().player.hasC4Active);
    CHECK(game->state().worldObjects.empty());
    // C4 (280 damage * 1.5 armor factor) kills or heavily damages the Armored enemy!
    CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(armored)].alive);

    // Throw second C4 (now 0 left) -> pressing G again detonates it directly!
    REQUIRE(game->state().player.fragGrenades == 1);
    game->step({BTN_GRENADE, 0.0f, -0.35f});
    CHECK(game->state().player.fragGrenades == 0);
    for (int t = 0; t < seconds(3.0f) && !game->state().player.hasC4Active; ++t) {
        game->step({0, 0.0f, -0.35f});
    }
    REQUIRE(game->state().player.hasC4Active);
    game->step({BTN_GRENADE, 0.0f, 0.0f});
    CHECK(hasEvent(*game, EventKind::C4Detonate));
    CHECK_FALSE(game->state().player.hasC4Active);
}

TEST_CASE("Claymore: arms after armTime and triggers only in the front cone") {
    const auto values = loadTestValues();
    Loadout l;
    l.lethal = LethalKind::Claymore;
    auto game = gameWithLoadout(l, values, true);

    // Player faces +Z (yaw = 0) and places a Claymore in front.
    game->step({BTN_GRENADE, 0.0f, 0.0f});
    CHECK(hasEvent(*game, EventKind::ClaymorePlace));
    REQUIRE(game->state().worldObjects.size() == 1);
    const WorldObject cm = game->state().worldObjects[0];
    CHECK(cm.kind == WorldObjectKind::Claymore);
    CHECK(cm.armRem > 0.0f);

    // Enemy BEHIND the Claymore must not trigger it even after armTime.
    const int behind = game->spawnEnemy(EnemyType::Soldier, cm.pos + Vec3{0.0f, 0.0f, -1.8f}, 0.0f);
    REQUIRE(behind >= 0);
    runTicks(*game, 0, seconds(values->claymore.armTime + 0.4f));
    REQUIRE(game->state().worldObjects.size() == 1);
    CHECK(game->state().worldObjects[0].triggerRem < 0.0f);
    CHECK(game->state().soldiers[static_cast<std::size_t>(behind)].alive);

    // Enemy IN FRONT of the Claymore in the trigger cone -> triggers click and explodes directionally!
    const int front = game->spawnEnemy(EnemyType::Soldier, cm.pos + Vec3{0.0f, 0.0f, 2.0f}, PI);
    REQUIRE(front >= 0);

    bool clicked = false;
    bool exploded = false;
    int explValue = -1;
    for (int t = 0; t < seconds(1.0f); ++t) {
        game->step({0, 0.0f, 0.0f});
        if (hasEvent(*game, EventKind::ClaymoreTrigger)) clicked = true;
        if (hasEvent(*game, EventKind::Explosion, &explValue)) {
            exploded = true;
            break;
        }
    }
    CHECK(clicked);
    REQUIRE(exploded);
    CHECK(explValue == EXPLOSION_CLAYMORE);
    CHECK(game->state().worldObjects.empty());
    CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(front)].alive);
    CHECK(game->state().soldiers[static_cast<std::size_t>(behind)].alive);
}

TEST_CASE("Stim Syringe: heals immediately up to maximum and increases sprint speed for speedDuration") {
    const auto values = loadTestValues();
    Loadout l;
    l.tactical = TacticalKind::Stim;
    auto game = gameWithLoadout(l, values, false);

    // Without Stim: measure distance in a 1-second run.
    auto gameNormal = gameWithLoadout(l, values, true);
    runTicks(*gameNormal, BTN_FORWARD, seconds(1.0f));
    const float distNormal = std::hypot(gameNormal->state().player.pos.x, gameNormal->state().player.pos.z);

    // Injure player (armor to 0, reduce HP), then trigger Stim via key Q.
    game->setArmor(0.0f);
    game->damagePlayer(90.0f, {0.0f, 0.0f, 10.0f});
    const float hpInjured = game->state().player.health;
    REQUIRE(hpInjured < game->state().player.healthMax - 50.0f);

    const int beforeStim = game->state().player.tacticalGrenades;
    REQUIRE(beforeStim >= 1);
    game->step({BTN_TACTICAL, 0.0f, 0.0f});
    CHECK(hasEvent(*game, EventKind::StimUse));
    CHECK(game->state().player.tacticalGrenades == beforeStim - 1);
    CHECK(game->state().player.health ==
          doctest::Approx(std::min(hpInjured + values->stim.heal, game->state().player.healthMax)));
    CHECK(game->state().player.stimRemaining > values->stim.speedDuration - 0.1f);
    CHECK(game->state().player.stimRatio > 0.5f);

    // Run 1 second with active Stim -> significantly farther than without Stim!
    const Vec3 startPos = game->state().player.pos;
    runTicks(*game, BTN_FORWARD, seconds(1.0f));
    const float distStim = std::hypot(game->state().player.pos.x - startPos.x,
                                      game->state().player.pos.z - startPos.z);
    CHECK(distStim > distNormal * 1.12f);
}

TEST_CASE("Field Equipment: time cooldown, active bonus, max-1 box, plate box, and co-op usedMask") {
    const auto values = loadTestValues();

    SUBCASE("Solo: start charge 100%, time cooldown only in combat, kill bonus, max 1 box, and [E] usage") {
        Loadout l;
        l.field = FieldUpgradeKind::AmmoBox;
        auto game = gameWithLoadout(l, values, true);

        CHECK(values->field.startCharge == doctest::Approx(1.0f));
        CHECK(values->field.duration < values->field.cooldownAmmo);
        CHECK(values->field.cooldownAmmo < values->field.cooldownPlates);

        // Start charge is immediately 100% from round start / wave 1.
        CHECK(game->state().player.fieldCharge == doctest::Approx(1.0f));

        // Spend ammo and grenades first.
        runTicks(*game, BTN_FIRE, 6);
        game->step({BTN_GRENADE, 0.0f, 0.0f});
        runTicks(*game, 0, 10);
        const int magBeforeBox = game->state().weapon.ammo;
        const int fragBeforeBox = game->state().player.fragGrenades;
        REQUIRE(magBeforeBox < game->state().weapon.magazine);

        // Place Ammo Box with key C -> cooldown starts at 0.0.
        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        int placeValue = -1;
        CHECK(hasEvent(*game, EventKind::FieldCratePlace, &placeValue));
        CHECK(placeValue == static_cast<int>(FieldUpgradeKind::AmmoBox));
        CHECK(game->state().player.fieldCharge == doctest::Approx(0.0f));
        REQUIRE(game->state().worldObjects.size() == 1);
        CHECK(game->state().worldObjects[0].kind == WorldObjectKind::AmmoCrate);

        // Check prompt, then use with [E] -> ammo & grenades full again!
        game->step({0, 0.0f, 0.0f});
        CHECK(game->state().player.canInteract);
        CHECK(game->state().player.interactKind == 1);

        game->step({BTN_PLATE, 0.0f, 0.0f});
        CHECK(hasEvent(*game, EventKind::FieldCrateUse));
        CHECK(game->state().weapon.ammo == game->state().weapon.magazine);
        CHECK(game->state().player.fragGrenades >= fragBeforeBox);
        CHECK(game->state().worldObjects[0].charges == values->field.charges - 1);

        // Outside active combat waves (e.g. Off/Prep phase), cooldown does NOT tick.
        const float beforeOff = game->state().player.fieldCharge;
        runTicks(*game, 0, seconds(5.0f));
        CHECK(game->state().player.fieldCharge == doctest::Approx(beforeOff));

        // During an active combat wave, time cooldown ticks proportional to DT / cooldownAmmo.
        auto gameCombat = std::make_unique<Game>(openWaveMap(), values, 43, l);
        gameCombat->setInvulnerable(true);
        gameCombat->setEnemiesStandStill(true);
        gameCombat->startWave(1);
        gameCombat->mutableState().player.fieldCharge = 0.0f;
        runTicks(*gameCombat, 0, seconds(6.0f));
        CHECK(gameCombat->state().player.fieldCharge ==
              doctest::Approx(6.0f / values->field.cooldownAmmo).epsilon(0.02));

        // Kill bonus (-1.5 s) gives additional progress per own kill.
        const float beforeKill = gameCombat->state().player.fieldCharge;
        const int g = gameCombat->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(g >= 0);
        const AimAngles b = aimAt(*gameCombat, {0.0f, 1.25f, 8.0f});
        runTicks(*gameCombat, BTN_AIM, seconds(gameCombat->weapon().adsTime) + 8, b.yaw, b.pitch);
        const float beforeShot = gameCombat->state().player.fieldCharge;
        int shotTicks = 0;
        for (; shotTicks < seconds(1.5f) && gameCombat->state().soldiers[static_cast<std::size_t>(g)].alive; ++shotTicks) {
            gameCombat->step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
        }
        REQUIRE_FALSE(gameCombat->state().soldiers[static_cast<std::size_t>(g)].alive);
        const float expectedTimeGain = static_cast<float>(shotTicks) * (1.0f / 60.0f) / values->field.cooldownAmmo;
        const float expectedKillBonus = values->field.killBonus / values->field.cooldownAmmo;
        CHECK(gameCombat->state().player.fieldCharge >= beforeShot + expectedTimeGain + expectedKillBonus * 0.9f);
        CHECK(beforeShot >= beforeKill);

        // Max 1 active instance per player: second box replaces the first.
        gameCombat->mutableState().player.fieldCharge = 1.0f;
        gameCombat->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(gameCombat->state().worldObjects.size() == 1);
        gameCombat->mutableState().player.fieldCharge = 1.0f;
        gameCombat->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        CHECK(gameCombat->state().worldObjects.size() == 1);
    }

    SUBCASE("Solo: Plate Box charges slower (75 s vs 60 s), refills vest, and grants spare plate bonus") {
        Loadout l;
        l.field = FieldUpgradeKind::PlateBox;
        auto game = std::make_unique<Game>(openWaveMap(), values, 44, l);
        game->setInvulnerable(true);
        game->setEnemiesStandStill(true);
        game->startWave(1);
        game->mutableState().player.fieldCharge = 0.0f;
        runTicks(*game, 0, seconds(6.0f));
        CHECK(game->state().player.fieldCharge ==
              doctest::Approx(6.0f / values->field.cooldownPlates).epsilon(0.02));
        CHECK(game->state().player.fieldCharge < 6.0f / values->field.cooldownAmmo);

        game->mutableState().player.fieldCharge = 1.0f;
        game->setArmor(20.0f);
        game->mutableState().player.sparePlates = 1;

        game->step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        REQUIRE(game->state().worldObjects.size() == 1);
        CHECK(game->state().worldObjects[0].kind == WorldObjectKind::PlateCrate);

        game->step({0, 0.0f, 0.0f});
        CHECK(game->state().player.canInteract);
        CHECK(game->state().player.interactKind == 2);

        game->step({BTN_PLATE, 0.0f, 0.0f});
        CHECK(hasEvent(*game, EventKind::FieldCrateUse));
        CHECK(game->state().player.armor == doctest::Approx(game->state().player.armorMax));
        CHECK(game->state().player.sparePlates ==
              std::min(1 + values->field.platesBonus, values->armor.maxSparePlates));
    }

    SUBCASE("Co-op: each teammate may use the same box once and reviving grants cooldown bonus") {
        Values vCoop = *values;
        vCoop.frag.selfDamageFactor = 2.5f;
        const auto vCoopPtr = std::make_shared<const Values>(vCoop);
        Loadout l;
        l.field = FieldUpgradeKind::PlateBox;
        auto game = std::make_unique<Game>(openWaveMap(), vCoopPtr, 77, l);
        game->enableCoop(true);
        game->stopWaves();
        REQUIRE(game->addCoopPlayer(0, "Alpha", l, false));
        REQUIRE(game->addCoopPlayer(1, "Bravo", l, false));

        // Place box centered between both players (within [E] range for both).
        const Vec3 p0 = game->stateForPlayer(0).player.pos;
        const Vec3 p1 = game->stateForPlayer(1).player.pos;
        WorldObject box;
        box.kind = WorldObjectKind::PlateCrate;
        box.owner = 0;
        box.pos = (p0 + p1) * 0.5f;
        box.duration = 40.0f;
        box.charges = 4;
        box.usedMask = 0;
        game->mutableState().worldObjects.push_back(box);

        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        // Both players are close to the box; player 0 presses [E].
        std::array<Input, MAX_COOP_PLAYERS> e{};
        e[0].buttons = BTN_PLATE;
        game->stepCoop(e, active);
        REQUIRE(game->state().worldObjects.size() == 1);
        CHECK(game->state().worldObjects[0].charges == 3);
        CHECK((game->state().worldObjects[0].usedMask & 1u) != 0);

        // Player 0 presses [E] again -> must NOT be allowed to use it a second time!
        game->stepCoop({}, active);
        game->stepCoop(e, active);
        CHECK(game->state().worldObjects[0].charges == 3);

        // Player 1 presses [E] -> may use the same box!
        std::array<Input, MAX_COOP_PLAYERS> e1{};
        e1[1].buttons = BTN_PLATE;
        game->stepCoop(e1, active);
        CHECK(game->state().worldObjects[0].charges == 2);
        CHECK(game->state().worldObjects[0].usedMask == 0b11u);

        // Check revive bonus (-5 s) in co-op: player 1 downed -> player 0 revives.
        game->stepCoop({}, active);
        // Player 0 places a box (cooldown = 0), player 1 is downed.
        std::array<Input, MAX_COOP_PLAYERS> ePlace{};
        ePlace[0].buttons = BTN_FIELD_UPGRADE;
        game->stepCoop(ePlace, active);
        CHECK(game->stateForPlayer(0).player.fieldCharge == doctest::Approx(0.0f));
        // Down player 1 via direct self-damage:
        // Check distance: coopStartPoint(0) = (-1.4,0,0), (1) = (+1.4,0,0) -> distance 2.8 > 2.6, so move Alpha closer.
        std::array<Input, MAX_COOP_PLAYERS> eMove{};
        eMove[0].yaw = PI * 0.5f;
        eMove[0].buttons = BTN_FORWARD;
        for (int t = 0; t < 20; ++t) game->stepCoop(eMove, active);

        // Player 1 cooks own grenades in hand until downed.
        for (int gThrow = 0; gThrow < 3 && !game->stateForPlayer(1).player.downed; ++gThrow) {
            std::array<Input, MAX_COOP_PLAYERS> eFrag{};
            eFrag[1].buttons = BTN_GRENADE;
            for (int t = 0; t < 200 && !game->stateForPlayer(1).player.downed; ++t) {
                game->stepCoop(eFrag, active);
            }
            std::array<Input, MAX_COOP_PLAYERS> eEmpty{};
            game->stepCoop(eEmpty, active);
        }
        REQUIRE(game->stateForPlayer(1).player.downed);
        const float beforeRevive = game->stateForPlayer(0).player.fieldCharge;
        std::array<Input, MAX_COOP_PLAYERS> eRevive{};
        eRevive[0].buttons = BTN_PLATE;
        for (int t = 0; t < seconds(COOP_REVIVE_DURATION) + 10 && game->stateForPlayer(1).player.downed; ++t) {
            game->stepCoop(eRevive, active);
        }
        REQUIRE_FALSE(game->stateForPlayer(1).player.downed);
        CHECK(game->stateForPlayer(0).player.fieldCharge >=
              beforeRevive + values->field.reviveBonus / values->field.cooldownPlates - 0.01f);
    }
}

TEST_CASE("RPG-7: rocket flies fast and flat, explodes with EXPLOSION_ROCKET and anti-armor bonus") {
    const auto values = loadTestValues();
    Loadout l;
    l.secondary = WeaponClass::Rpg;
    auto game = gameWithLoadout(l, values, true);

    // Switch to secondary weapon (RPG-7).
    game->step({BTN_WEAPON_2, 0.0f, 0.0f});
    runTicks(*game, 0, seconds(1.2f));
    REQUIRE(game->weapon().weaponClass == WeaponClass::Rpg);
    REQUIRE(game->weapon().projectileEffect == ProjectileEffect::Rocket);

    // Armored + Juggernaut side by side at 18 m distance.
    const int armored = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 18.0f}, PI);
    const int jug = game->spawnEnemy(EnemyType::Juggernaut, {2.0f, 0.0f, 18.0f}, PI);
    REQUIRE(armored >= 0);
    REQUIRE(jug >= 0);
    const float jugHpBefore = game->state().soldiers[static_cast<std::size_t>(jug)].health;

    const AimAngles b = aimAt(*game, {0.0f, 1.25f, 18.0f});
    runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 12, b.yaw, b.pitch);
    game->step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
    CHECK(hasEvent(*game, EventKind::RocketLaunch));
    REQUIRE_FALSE(game->state().grenades.empty());
    CHECK(game->state().grenades.back().kind == GRENADE_ROCKET);

    bool exploded = false;
    int explValue = -1;
    for (int t = 0; t < seconds(2.0f); ++t) {
        game->step({0, b.yaw, b.pitch});
        if (hasEvent(*game, EventKind::Explosion, &explValue)) {
            exploded = true;
            break;
        }
    }
    REQUIRE(exploded);
    CHECK(explValue == EXPLOSION_ROCKET);
    // Armored drops immediately; Juggernaut takes massive damage thanks to 1.8x anti-armor factor!
    CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(armored)].alive);
    CHECK(game->state().soldiers[static_cast<std::size_t>(jug)].health < jugHpBefore - 150.0f);

    // Attachment check: Tandem warhead increases armor damage, Thermobaric adds burn, Fast increases flight speed.
    Build bTandem, bThermo, bFast;
    bTandem.part[static_cast<std::size_t>(Slot::Ammo)] = "rocket_tandem";
    bThermo.part[static_cast<std::size_t>(Slot::Ammo)] = "rocket_thermobaric";
    bFast.part[static_cast<std::size_t>(Slot::Ammo)] = "rocket_fast";
    const WeaponValues wBase = computeWeapon(*values, Build{}, WeaponClass::Rpg);
    const WeaponValues wTandem = computeWeapon(*values, bTandem, WeaponClass::Rpg);
    const WeaponValues wThermo = computeWeapon(*values, bThermo, WeaponClass::Rpg);
    const WeaponValues wFast = computeWeapon(*values, bFast, WeaponClass::Rpg);
    CHECK(wTandem.armoredDamageFactor > wBase.armoredDamageFactor);
    CHECK(wThermo.explosionRadius > wBase.explosionRadius);
    CHECK(wThermo.burnDuration > 0.0f);
    CHECK(wFast.projectileSpeed > wBase.projectileSpeed);
}

TEST_CASE("Integration: [E] priority (Supply > Field Box > Rental Weapon > Plate) and Hardcore plate value") {
    const auto values = loadTestValues();
    Loadout l;
    l.field = FieldUpgradeKind::AmmoBox;
    auto game = gameWithLoadout(l, values, true);
    game->startWave(4);
    game->setArmor(20.0f);
    game->mutableState().player.sparePlates = 2;

    const Vec3 p = game->state().player.pos;
    // All 3 [E] targets simultaneously in range: Supply Crate + Field Box + Rental Weapon!
    game->testSetMiniObjective(MiniContractKind::Supply, p + Vec3{1.0f, 0.0f, 0.0f}, -1, 30.0f);
    WorldObject fieldBox;
    fieldBox.kind = WorldObjectKind::AmmoCrate;
    fieldBox.owner = 0;
    fieldBox.pos = p + Vec3{-0.8f, 0.0f, 0.0f};
    fieldBox.duration = 60.0f;
    fieldBox.charges = 2;
    game->mutableState().worldObjects.push_back(fieldBox);

    LootDrop rental;
    rental.kind = LOOT_RENTAL_WEAPON;
    rental.rarity = LootRarity::Legendary;
    rental.weapon = static_cast<int>(WeaponClass::Smg);
    rental.seed = 12345u;
    rental.pos = p + Vec3{0.0f, 0.0f, 0.8f};
    game->mutableState().loot.push_back(rental);

    // 1. Supply Crate has priority (interactKind == 3); holding [E] does NOT start armor plate and consumes neither box nor rental weapon!
    game->step({});
    CHECK(game->state().player.canInteract);
    CHECK(game->state().player.interactKind == 3);
    game->step({BTN_PLATE, 0.0f, 0.0f});
    CHECK_FALSE(hasEvent(*game, EventKind::PlateStart));
    CHECK_FALSE(hasEvent(*game, EventKind::FieldCrateUse));
    CHECK(game->state().player.plateRatio == doctest::Approx(0.0f));
    CHECK(game->state().waves.contractProgress > 0.0f);
    CHECK_FALSE(game->state().player.hasRentalWeapon);

    // 2. End Supply contract -> Field Box has priority over Rental Weapon (interactKind == 1)!
    game->testSetMiniObjective(MiniContractKind::None, {}, -1, 0.0f);
    game->step({});
    CHECK(game->state().player.canInteract);
    CHECK(game->state().player.interactKind == 1);
    game->step({BTN_PLATE, 0.0f, 0.0f});
    CHECK(hasEvent(*game, EventKind::FieldCrateUse));
    CHECK_FALSE(hasEvent(*game, EventKind::PlateStart));
    CHECK_FALSE(game->state().player.hasRentalWeapon); // Rental weapon remained untouched on the same [E] press!

    // 3. Field Box already used -> now Rental Weapon is next (interactKind == 4), also without starting plate!
    game->step({});
    CHECK(game->state().player.canInteract);
    CHECK(game->state().player.interactKind == 4);
    game->step({BTN_PLATE, 0.0f, 0.0f});
    CHECK(game->state().player.hasRentalWeapon);
    CHECK_FALSE(hasEvent(*game, EventKind::PlateStart));

    // 4. No interaction in range anymore -> prompt cleanly reset to 0!
    game->step({});
    CHECK_FALSE(game->state().player.canInteract);
    CHECK(game->state().player.interactKind == 0);

    // 5. Hardcore plate value: 1 inserted plate grants exact pointsPerPlate * playerArmorFactor (25 instead of 50).
    auto hcGame = gameWithLoadout(l, values, true);
    hcGame->setHardcore(true);
    hcGame->setArmor(0.0f);
    hcGame->mutableState().player.sparePlates = 2;
    const float expectedPlate = values->armor.pointsPerPlate * values->hardcore.playerArmorFactor;
    hcGame->step({BTN_PLATE, 0.0f, 0.0f});
    CHECK(hasEvent(*hcGame, EventKind::PlateStart));
    for (int t = 0; t < seconds(values->armor.insertDuration + 0.3f); ++t) {
        hcGame->step({0, 0.0f, 0.0f});
        if (hasEvent(*hcGame, EventKind::PlateDone)) break;
    }
    CHECK(hcGame->state().player.armor == doctest::Approx(expectedPlate));
}

TEST_CASE("EMP Grenade: stuns enemies, reveals Infiltrator, opens Shieldbearer shield, disables Technician drone") {
    const auto values = loadTestValues();
    Loadout l;
    l.tactical = TacticalKind::Emp;
    auto game = gameWithLoadout(l, values, true);
    REQUIRE(game->state().player.tacticalKind == GRENADE_EMP);

    const int shield = game->spawnEnemy(EnemyType::Shieldbearer, {0.0f, 0.0f, 5.5f}, PI);
    const int inf = game->spawnEnemy(EnemyType::Infiltrator, {1.5f, 0.0f, 5.5f}, PI);
    const int tech = game->spawnEnemy(EnemyType::Technician, {-1.5f, 0.0f, 5.5f}, PI);
    REQUIRE(shield >= 0);
    REQUIRE(inf >= 0);
    REQUIRE(tech >= 0);
    REQUIRE(game->state().soldiers[static_cast<std::size_t>(tech)].droneActive);

    // Hold and release [Q] to throw EMP grenade downward so it lands among the enemies.
    const int tactBefore = game->state().player.tacticalGrenades;
    game->step({BTN_TACTICAL, 0.0f, -0.45f});
    CHECK(game->state().player.tacticalGrenades == tactBefore - 1);
    game->step({0, 0.0f, -0.45f});
    REQUIRE_FALSE(game->state().grenades.empty());
    CHECK(game->state().grenades.back().kind == GRENADE_EMP);
    CHECK_FALSE(game->state().grenades.back().fromEnemy);

    bool detonated = false;
    for (int t = 0; t < seconds(3.0f); ++t) {
        game->step({0, 0.0f, -0.45f});
        if (hasEvent(*game, EventKind::EmpExplosion)) {
            detonated = true;
            break;
        }
    }
    REQUIRE(detonated);

    const SoldierState& sShield = game->state().soldiers[static_cast<std::size_t>(shield)];
    const SoldierState& sInf = game->state().soldiers[static_cast<std::size_t>(inf)];
    const SoldierState& sTech = game->state().soldiers[static_cast<std::size_t>(tech)];
    CHECK(sShield.staggered);
    CHECK(sShield.shieldOpen >= 0.9f);
    CHECK(sInf.staggered);
    CHECK(sInf.empDisrupted > 2.0f);
    CHECK(sTech.staggered);
    CHECK((!sTech.droneActive || sTech.droneHpFraction < 0.9f));
}

TEST_CASE("Cryo Grenade: emits CryoBurst, chills enemies, and heavily slows Rusher movement") {
    const auto values = loadTestValues();
    Loadout l;
    l.tactical = TacticalKind::Cryo;
    auto game = gameWithLoadout(l, values, true);
    REQUIRE(game->state().player.tacticalKind == GRENADE_CRYO);

    const int rusher = game->spawnEnemy(EnemyType::Rusher, {0.0f, 0.0f, 5.5f}, PI);
    REQUIRE(rusher >= 0);
    const float hpBefore = game->state().soldiers[static_cast<std::size_t>(rusher)].health;

    // Throw Cryo grenade into the Rusher.
    game->step({BTN_TACTICAL, 0.0f, -0.45f});
    game->step({0, 0.0f, -0.45f});
    REQUIRE_FALSE(game->state().grenades.empty());
    CHECK(game->state().grenades.back().kind == GRENADE_CRYO);

    bool burst = false;
    for (int t = 0; t < seconds(3.0f); ++t) {
        game->step({0, 0.0f, -0.45f});
        if (hasEvent(*game, EventKind::CryoBurst)) {
            burst = true;
            break;
        }
    }
    REQUIRE(burst);
    const SoldierState& sRusher = game->state().soldiers[static_cast<std::size_t>(rusher)];
    CHECK(sRusher.cryoSlow > 2.5f);
    CHECK(sRusher.health < hpBefore);

    // After cryo duration expires, cryoSlow returns to 0.
    runTicks(*game, 0, seconds(values->cryoGrenade.slowDuration + 0.5f));
    CHECK(game->state().soldiers[static_cast<std::size_t>(rusher)].cryoSlow == doctest::Approx(0.0f));
}

TEST_CASE("Throwing Knife: silent 1-hit kill on Soldier, sticks on miss, and retrievable on walk-over") {
    const auto values = loadTestValues();
    Loadout l;
    l.lethal = LethalKind::ThrowingKnife;
    auto game = gameWithLoadout(l, values, true);
    REQUIRE(game->state().player.lethalKind == static_cast<std::uint8_t>(LethalKind::ThrowingKnife));

    // 1. Direct body hit kills a regular Soldier in 1 hit and drops a retrievable knife.
    const int soldier = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 10.0f}, PI);
    REQUIRE(soldier >= 0);
    const AimAngles aim = aimAt(*game, Vec3{0.0f, 1.20f, 10.0f});
    const int ammoStart = game->state().player.fragGrenades;
    REQUIRE(ammoStart >= 2);
    game->step({BTN_GRENADE, aim.yaw, aim.pitch});
    CHECK(hasEvent(*game, EventKind::ThrowingKnifeThrow));
    CHECK(game->state().player.fragGrenades == ammoStart - 1);
    REQUIRE_FALSE(game->state().grenades.empty());
    CHECK(game->state().grenades.back().kind == GRENADE_THROWING_KNIFE);

    bool stuck = false;
    for (int t = 0; t < seconds(2.0f); ++t) {
        game->step({0, aim.yaw, aim.pitch});
        if (hasEvent(*game, EventKind::ThrowingKnifeStick)) {
            stuck = true;
            break;
        }
    }
    REQUIRE(stuck);
    CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(soldier)].alive);
    REQUIRE_FALSE(game->state().worldObjects.empty());
    CHECK(game->state().worldObjects.back().kind == WorldObjectKind::ThrowingKnife);

    // 2. Walk over the dropped knife -> retrieve +1 lethal ammo and remove WorldObject!
    const Vec3 dropPos = game->state().worldObjects.back().pos;
    runTicks(*game, 0, seconds(0.3f));
    game->teleportPlayer({dropPos.x, 0.0f, dropPos.z}, 0.0f);
    bool picked = false;
    for (int t = 0; t < 15; ++t) {
        game->step({});
        if (hasEvent(*game, EventKind::Pickup)) {
            picked = true;
            break;
        }
    }
    CHECK(picked);
    CHECK(game->state().player.fragGrenades == ammoStart);
    CHECK(game->state().worldObjects.empty());

    // 3. Throw into the ground (miss) -> sticks as WorldObjectKind::ThrowingKnife.
    game->step({BTN_GRENADE, 0.0f, -0.55f});
    CHECK(game->state().player.fragGrenades == ammoStart - 1);
    for (int t = 0; t < seconds(1.5f); ++t) {
        game->step({0, 0.0f, -0.55f});
        if (!game->state().worldObjects.empty()) break;
    }
    REQUIRE(game->state().worldObjects.size() == 1);
    CHECK(game->state().worldObjects[0].kind == WorldObjectKind::ThrowingKnife);
}

TEST_CASE("New equipment: loadout text & unlock progression round-trip") {
    const auto values = loadTestValues();
    Loadout l;
    l.lethal = LethalKind::ThrowingKnife;
    l.tactical = TacticalKind::Cryo;
    const std::string text = toText(l);
    const Loadout parsed = loadoutFromText(text);
    CHECK(parsed.lethal == LethalKind::ThrowingKnife);
    CHECK(parsed.tactical == TacticalKind::Cryo);

    Loadout l2;
    l2.tactical = TacticalKind::Emp;
    CHECK(loadoutFromText(toText(l2)).tactical == TacticalKind::Emp);

    Progress p;
    p.playerXp = 0;
    CHECK_FALSE(isLethalUnlocked(*values, p, LethalKind::ThrowingKnife));
    CHECK_FALSE(isTacticalUnlocked(*values, p, TacticalKind::Emp));
    CHECK_FALSE(isTacticalUnlocked(*values, p, TacticalKind::Cryo));
    p.playerXp = 2000000; // high level -> all unlocked
    CHECK(isLethalUnlocked(*values, p, LethalKind::ThrowingKnife));
    CHECK(isTacticalUnlocked(*values, p, TacticalKind::Emp));
    CHECK(isTacticalUnlocked(*values, p, TacticalKind::Cryo));
}
