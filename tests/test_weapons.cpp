// Tests for the M4 weapons (PLAN.md, section 11):
// Loadout with primary weapon and pistol, weapon swap, pistol, pump shotgun
// with shell-by-shell reload, and attachments unique to a single weapon.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

using namespace milly;
using namespace test_helpers;

namespace {

const Vec3 CHEST{0.0f, 1.25f, 0.0f};
constexpr WeaponClass ASSAULT = WeaponClass::AssaultRifle, SMG = WeaponClass::Smg, SHOTGUN = WeaponClass::Shotgun,
                      PISTOL = WeaponClass::Pistol;

template <typename Mutator>
std::shared_ptr<const Values> valuesWith(Mutator mutator) {
    Values values = *loadTestValues();
    values.soldier.count = 0;
    mutator(values);
    return std::make_shared<const Values>(values);
}

std::shared_ptr<const Values> baseValues() {
    static const std::shared_ptr<const Values> values = valuesWith([](Values&) {});
    return values;
}

Build buildWith(const Values& values, std::initializer_list<const char*> ids, WeaponClass weaponClass) {
    Build build;
    for (const char* id : ids) {
        const AttachmentValues* a = findAttachment(values, id, weaponClass);
        REQUIRE_MESSAGE(a != nullptr, "Missing attachment: " << id << " on " << weaponId(weaponClass));
        build.in(a->slot) = id;
    }
    return build;
}

// Loadout with this primary weapon (and its build); pistol is stock unless specified.
// Pistol itself cannot be primary (the game turns it into the assault rifle); to test it,
// equip it from the secondary slot with equipWeapon.
Loadout loadout(WeaponClass primary, const Build& build = {}, const Build& pistol = {}) {
    REQUIRE(isPrimaryWeapon(primary));
    Loadout l;
    l.primary = primary;
    l.buildOf(PISTOL) = pistol;
    l.buildOf(primary) = build;
    return l;
}

// Presses a button for exactly one tick (then releases it).
void tap(Game& game, std::uint32_t button) {
    game.step({button, 0.0f, 0.0f});
    game.step({0, 0.0f, 0.0f});
}

// Ticks from pressing the swap button until the new weapon is ready to fire.
int measureSwap(Game& game, std::uint32_t button) {
    game.step({button, 0.0f, 0.0f});
    int ticks = 1;
    while (game.state().player.swapRatio > 0.0f && ticks < 600) {
        game.step({0, 0.0f, 0.0f});
        ++ticks;
    }
    return ticks;
}

Map mapWithDummy(float distance) {
    Map map = buildEmptyMap();
    map.dummies.push_back({{0.0f, 0.0f, distance}, PI, false});
    return map;
}

} // namespace

// ---------------------------------------------------------------------------
// Values and Loadout
// ---------------------------------------------------------------------------

// Intentionally without fixed numbers: values are for tuning (changed in
// config/weapons.toml), tests only check what fundamentally defines each weapon.
TEST_CASE("Weapons: four weapons with names from weapons.toml and their characteristics") {
    const Values& v = *baseValues();
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponValues& w = v.baseWeapon(static_cast<WeaponClass>(i));
        CHECK(w.weaponClass == static_cast<WeaponClass>(i));
        CHECK_FALSE(w.name.empty());
        CHECK(w.reserveMags > 0);
        CHECK(w.drawTime > 0.0f);
    }
    CHECK(v.smg.name != v.assaultRifle.name);
    CHECK(v.assaultRifle.automatic);
    CHECK(v.smg.automatic);
    // Shotgun: multiple pellets in a cone, pump, shell-by-shell reload, one shot per click.
    CHECK(v.shotgun.pellets > 1);
    CHECK(v.shotgun.pelletSpread > 0.0f);
    CHECK(v.shotgun.pumpAction);
    CHECK(v.shotgun.singleReload);
    CHECK_FALSE(v.shotgun.automatic);
    // Pistol: one shot per click, drawn faster than primary weapons (PLAN.md: 0.35 s vs 0.5 s).
    CHECK_FALSE(v.pistol.automatic);
    CHECK(v.pistol.drawTime < v.assaultRifle.drawTime);
    CHECK(v.pistol.drawTime < v.smg.drawTime);
    CHECK(v.pistol.drawTime < v.shotgun.drawTime);
}

TEST_CASE("Builds: an old builds.toml (pre-M4) is read as a loadout with the assault rifle build") {
    namespace fs = std::filesystem;
    const Values& values = *baseValues();
    const fs::path file = fs::temp_directory_path() / "milly_test_alte_bauten.toml";
    {
        std::ofstream out(file, std::ios::binary);
        out << "# Builds (Loadouts) of Milly. Written by the workbench (key B in game).\n";
        out << "current = \"optic=thermal,muzzle=compensator,underbarrel=grenade_launcher,tactical=smoke\"\n";
        out << "slot_1 = \"optic=red_dot,muzzle=silencer\"\n";
    }
    const BuildStore store = loadBuildStore(file.string(), values);
    CHECK(store.current.primary == ASSAULT);
    CHECK(store.current.smoke);
    CHECK(store.current.buildOf(ASSAULT).in(Slot::Optic) == "thermal");
    CHECK(store.current.buildOf(ASSAULT).in(Slot::Underbarrel) == "grenade_launcher");
    CHECK(store.current.buildOf(PISTOL).empty());
    CHECK(store.occupied[0]);
    CHECK_FALSE(store.slots[0].smoke);
    CHECK(store.slots[0].buildOf(ASSAULT).in(Slot::Muzzle) == "silencer");
    CHECK_FALSE(store.occupied[1]);
    // Saved again, it is in the new format and stays identical.
    REQUIRE(saveBuildStore(store, file.string()));
    const BuildStore again = loadBuildStore(file.string(), values);
    CHECK(again.current == store.current);
    CHECK(again.slots[0] == store.slots[0]);
    fs::remove(file);
}

TEST_CASE("Loadout: to text and back, including old builds from before M4") {
    const Values& values = *baseValues();
    Loadout l = loadout(SHOTGUN, buildWith(values, {"choke_tight", "shell_holder"}, SHOTGUN),
                        buildWith(values, {"silencer", "carbine_kit"}, PISTOL));
    l.buildOf(SMG) = buildWith(values, {"red_dot"}, SMG); // each weapon remembers its build
    l.smoke = true;
    const std::string text = toText(l);
    CHECK(text.find(' ') == std::string::npos); // without spaces (for recording)
    CHECK(loadoutFromText(text) == l);

    // An old build text (pre-M4) is the assault rifle build with a stock pistol.
    const Loadout old = loadoutFromText("optic=red_dot,muzzle=silencer,tactical=smoke");
    CHECK(old.primary == ASSAULT);
    CHECK(old.smoke);
    CHECK(old.buildOf(ASSAULT).in(Slot::Optic) == "red_dot");
    CHECK(old.buildOf(PISTOL).empty());
    CHECK(loadoutFromText("-") == Loadout{});

    // Parts that do not fit a weapon are stripped during sanitize.
    Loadout invalid;
    invalid.buildOf(PISTOL).in(Slot::Underbarrel) = "grenade_launcher";
    invalid.buildOf(PISTOL).in(Slot::Optic) = "scope_8x";
    invalid.buildOf(SHOTGUN).in(Slot::Trigger) = "fire_mode_conversion";
    CHECK(sanitize(invalid, values) == 3);
    CHECK(invalid == Loadout{});
}

// ---------------------------------------------------------------------------
// Weapon swap
// ---------------------------------------------------------------------------

TEST_CASE("Weapon swap: key 2 equips pistol, key 1 equips primary, mouse wheel cycles") {
    const Values& values = *baseValues();
    Game game(buildEmptyMap(), baseValues(), 1, loadout(SMG));
    CHECK(game.state().activeWeapon == 0);
    CHECK(game.weapon().weaponClass == SMG);

    // To pistol: takes as long as the pistol takes to draw.
    const int toPistol = measureSwap(game, BTN_WEAPON_2);
    CHECK(game.state().activeWeapon == 1);
    CHECK(game.weapon().weaponClass == PISTOL);
    CHECK(game.state().weapon.weaponClass == static_cast<int>(PISTOL));
    CHECK(std::abs(toPistol - seconds(values.pistol.drawTime)) <= 1);

    // Pressing key 2 again: nothing happens.
    tap(game, BTN_WEAPON_2);
    CHECK(game.state().player.swapRatio == 0.0f);
    CHECK(game.weapon().weaponClass == PISTOL);

    // Back with key 1: takes as long as drawing the SMG.
    const int back = measureSwap(game, BTN_WEAPON_1);
    CHECK(game.weapon().weaponClass == SMG);
    CHECK(std::abs(back - seconds(values.smg.drawTime)) <= 1);
    CHECK(back > toPistol);

    // Mouse wheel: cycles through all firearms and the equipped combat knife, then back to slot 0.
    measureSwap(game, BTN_WEAPON_SWAP);
    CHECK(game.weapon().weaponClass == PISTOL);
    CHECK_FALSE(game.state().player.knifeEquipped);
    measureSwap(game, BTN_WEAPON_SWAP);
    CHECK(game.state().player.knifeEquipped);
    measureSwap(game, BTN_WEAPON_SWAP);
    CHECK_FALSE(game.state().player.knifeEquipped);
    CHECK(game.weapon().weaponClass == SMG);
}

TEST_CASE("Weapon swap: each weapon keeps its ammo, reload cancels, no shot during swap") {
    Game game(buildEmptyMap(), baseValues(), 1, loadout(ASSAULT));
    runTicks(game, BTN_FIRE, 30); // a few shots from the assault rifle
    const int remAssault = game.state().weapon.ammo;
    REQUIRE(remAssault < 30);
    // Start reloading and swap mid-reload: reload is cancelled.
    tap(game, BTN_RELOAD);
    REQUIRE(game.state().weapon.reloading);
    game.step({BTN_WEAPON_2, 0.0f, 0.0f});
    CHECK_FALSE(game.state().weapon.reloading);

    // During swap no shot is fired, even if fire button is held.
    const int shots = game.state().weapon.shotNumber;
    for (int i = 0; i < seconds(0.3f); ++i) game.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(game.state().weapon.shotNumber == 0); // pistol has not fired yet
    (void)shots;
    runTicks(game, 0, 30);
    REQUIRE(game.weapon().weaponClass == PISTOL);
    CHECK(game.state().weapon.ammo == 17);
    CHECK(game.state().stowedWeapon.ammo == remAssault); // assault rifle kept its ammo

    tap(game, BTN_FIRE);
    CHECK(game.state().weapon.ammo == 16);
    measureSwap(game, BTN_WEAPON_1);
    CHECK(game.state().weapon.ammo == remAssault);
    CHECK(game.state().stowedWeapon.ammo == 16);
}

TEST_CASE("Weapon swap: shoulder stock and carbine kit make drawing the pistol slower") {
    const Values& values = *baseValues();
    for (const char* id : {"shoulder_stock", "carbine_kit"}) {
        CAPTURE(id);
        const Build build = buildWith(values, {id}, PISTOL);
        const WeaponValues w = computeWeapon(values, build, PISTOL);
        CHECK(w.drawTime > values.pistol.drawTime);
        Game game(buildEmptyMap(), baseValues(), 1, loadout(ASSAULT, {}, build));
        CHECK(std::abs(measureSwap(game, BTN_WEAPON_2) - seconds(w.drawTime)) <= 1);
    }
}

// ---------------------------------------------------------------------------
// Pistol
// ---------------------------------------------------------------------------

TEST_CASE("Pistol: one shot per click, Full-Auto Carbine Kit on key V also allows full auto") {
    const Values& values = *baseValues();
    {
        Game game(buildEmptyMap(), baseValues(), 1, loadout(ASSAULT));
        REQUIRE(equipWeapon(game, PISTOL));
        CHECK_FALSE(game.weapon().automatic);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        runTicks(game, BTN_FIRE, 60); // hold down
        CHECK(game.state().weapon.shotNumber == 1);
        runTicks(game, 0, 2);
        runTicks(game, BTN_FIRE, 2);
        CHECK(game.state().weapon.shotNumber == 2);
        // Without conversion, V changes nothing.
        tap(game, BTN_FIRE_MODE);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
    }
    {
        const Build build = buildWith(values, {"carbine_kit"}, PISTOL);
        CHECK(build.in(Slot::ConversionKit) == "carbine_kit");
        const WeaponValues w = computeWeapon(values, build, PISTOL);
        CHECK(w.fireRate > values.pistol.fireRate * 1.9f);
        CHECK(w.recoilUp < values.pistol.recoilUp);
        CHECK(w.rangeFull > values.pistol.rangeFull);
        Game game(buildEmptyMap(), baseValues(), 1, loadout(ASSAULT, {}, build));
        REQUIRE(equipWeapon(game, PISTOL));
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO); // starts in full-auto
        runTicks(game, BTN_FIRE, 30); // hold for half a second
        const float expected = 0.5f * w.fireRate / 60.0f;
        CHECK(std::fabs(static_cast<float>(game.state().weapon.shotNumber) - expected) <= 1.5f);
        CHECK(game.state().weapon.shotNumber > 2);
        tap(game, BTN_FIRE_MODE);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        tap(game, BTN_FIRE_MODE);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO); // only two modes
    }
}

// ---------------------------------------------------------------------------
// Shotgun
// ---------------------------------------------------------------------------

TEST_CASE("Shotgun: multiple pellets per shot, then pumps, only then next shot") {
    const Values& values = *baseValues();
    Game game(buildEmptyMap(), baseValues(), 1, loadout(SHOTGUN));
    game.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(game.state().weapon.shotNumber == 1);
    // One tracer per pellet.
    CHECK(game.state().tracers.size() == static_cast<std::size_t>(values.shotgun.pellets));
    int pumps = 0, tick = 0, secondShot = -1;
    for (tick = 1; tick < 120; ++tick) {
        game.step({(tick % 2 == 0) ? BTN_FIRE : 0u, 0.0f, 0.0f}); // keep clicking
        pumps += countEvents(game, EventKind::Pump);
        if (game.state().weapon.shotNumber == 2 && secondShot < 0) secondShot = tick;
    }
    CHECK(pumps >= 1);
    // Next shot arrives no earlier than 60 / fireRate seconds (0.6 s).
    CHECK(secondShot >= seconds(60.0f / values.shotgun.fireRate) - 1);
    CHECK(secondShot <= seconds(60.0f / values.shotgun.fireRate) + 2);
}

TEST_CASE("Shotgun: shell-by-shell reload, clicking cancels and fires immediately") {
    const Values& values = *baseValues();
    Game game(buildEmptyMap(), baseValues(), 1, loadout(SHOTGUN));
    // Three shots.
    for (int tick = 0; game.state().weapon.shotNumber < 3 && tick < 600; ++tick) {
        game.step({(tick % 2 == 0) ? BTN_FIRE : 0u, 0.0f, 0.0f});
    }
    runTicks(game, 0, 60); // finish pumping
    const int magazine = values.shotgun.magazine;
    REQUIRE(magazine >= 4);
    REQUIRE(game.state().weapon.ammo == magazine - 3);

    // Reload: each shell takes reloadTime.
    game.step({BTN_RELOAD, 0.0f, 0.0f});
    REQUIRE(game.state().weapon.reloading);
    int ticks = 0, shells = 0;
    while (game.state().weapon.ammo < magazine - 1 && ticks < 600) {
        game.step({0, 0.0f, 0.0f});
        shells += countEvents(game, EventKind::ShellInsert);
        ++ticks;
    }
    CHECK(shells == 2);
    CHECK(std::abs(ticks - 2 * seconds(values.shotgun.reloadTime)) <= 2);
    CHECK(game.state().weapon.reloading); // still loading the last one

    // Click: reload cancels, shot fires immediately.
    game.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK_FALSE(game.state().weapon.reloading);
    CHECK(game.state().weapon.shotNumber == 4);
    CHECK(game.state().weapon.ammo == magazine - 2);
}

TEST_CASE("Shotgun: shell holder makes the first shells of each reload faster") {
    const Values& values = *baseValues();
    const int magazine = values.shotgun.magazine;
    auto loadFull = [&](const Build& build) {
        Game game(buildEmptyMap(), baseValues(), 1, loadout(SHOTGUN, build));
        // Shoot empty; then the shotgun reloads automatically (after pumping).
        for (int tick = 0; !game.state().weapon.reloading && tick < 2000; ++tick) {
            game.step({(tick % 2 == 0 && game.state().weapon.ammo > 0) ? BTN_FIRE : 0u, 0.0f, 0.0f});
        }
        REQUIRE(game.state().weapon.ammo == 0);
        int ticks = 0;
        // From empty (M5a): first one shell, then one pump (chambering), then the rest.
        while (game.state().weapon.ammo < magazine && ticks < 2000) {
            game.step({0, 0.0f, 0.0f});
            ++ticks;
        }
        return ticks;
    };
    const int without = loadFull({});
    const AttachmentValues* holder = findAttachment(values, "shell_holder", SHOTGUN);
    REQUIRE(holder != nullptr);
    const int with = loadFull(buildWith(values, {"shell_holder"}, SHOTGUN));
    const float t = values.shotgun.reloadTime;
    const float empty = values.shotgun.reloadEmpty;
    const int fast = std::min(holder->fastShells, magazine);
    CHECK(std::abs(without - seconds(static_cast<float>(magazine) * t + empty)) <= magazine);
    CHECK(std::abs(with - seconds(static_cast<float>(fast) * (1.0f + holder->fastReload) * t +
                                  static_cast<float>(magazine - fast) * t + empty)) <= magazine);
    CHECK(with < without);
}

TEST_CASE("Shotgun: semi-auto conversion fires without pumping, slug is a single projectile") {
    const Values& values = *baseValues();
    {
        // In two seconds of constant clicking: without pumping, no pump sound and more shots.
        auto click = [&](const Build& build, int* pumps) {
            Game game(buildEmptyMap(), baseValues(), 1, loadout(SHOTGUN, build));
            for (int tick = 0; tick < 120; ++tick) {
                game.step({(tick % 2 == 0) ? BTN_FIRE : 0u, 0.0f, 0.0f});
                // Count post-shot pumps; exclude chambering pump from empty (value 1, M5a).
                for (const Event& e : game.events()) *pumps += (e.kind == EventKind::Pump && e.value != 1) ? 1 : 0;
            }
            return game.state().weapon.shotNumber;
        };
        int pumpsWithout = 0, pumpsWith = 0;
        const int without = click({}, &pumpsWithout);
        const int with = click(buildWith(values, {"semi_auto_conversion"}, SHOTGUN), &pumpsWith);
        CHECK(pumpsWithout > 0);
        CHECK(pumpsWith == 0);
        CHECK(with > without);
    }
    {
        Game game(buildEmptyMap(), baseValues(), 1, loadout(SHOTGUN, buildWith(values, {"slug"}, SHOTGUN)));
        game.step({BTN_FIRE, 0.0f, 0.0f});
        CHECK(game.state().tracers.size() == 1);
        // At 18 m, slug hits much harder than buckshot.
        auto damageAt18m = [&](const Build& build) {
            const auto v = valuesWith([](Values& x) { x.dummy.health = 10000.0f; });
            Game g(mapWithDummy(18.0f), v, 1, loadout(SHOTGUN, build));
            const AimAngles aim = aimAt(g, Vec3{0.0f, 0.0f, 18.0f} + CHEST);
            runTicks(g, BTN_AIM, 30, aim.yaw, aim.pitch);
            g.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
            return 10000.0f - g.state().soldiers[0].health;
        };
        CHECK(damageAt18m(buildWith(values, {"slug"}, SHOTGUN)) > 2.0f * damageAt18m({}));
    }
}

TEST_CASE("Shotgun: a buckshot blast counts only once in accuracy") {
    const auto values = valuesWith([](Values& v) {
        v.dummy.health = 10000.0f;
        v.shotgun.pelletSpread = 0.01f;
    });
    Map map = mapWithDummy(4.0f);
    map.waves = false;
    Game game(map, values, 1, loadout(SHOTGUN));
    const AimAngles aim = aimAt(game, Vec3{0.0f, 0.0f, 4.0f} + CHEST);
    game.step({BTN_FIRE, aim.yaw, aim.pitch});
    CHECK(game.state().waves.shots == 1);
    CHECK(game.state().waves.hits == 1);
    const WeaponValues& s = values->shotgun;
    CHECK(10000.0f - game.state().soldiers[0].health ==
          doctest::Approx(static_cast<float>(s.pellets) * s.damage * s.bodyFactor));
}

// ---------------------------------------------------------------------------
// Ammo in Waves mode
// ---------------------------------------------------------------------------

TEST_CASE("Ammo: each weapon has its own reserve, wave break refills both") {
    const auto values = loadTestValues();
    Game game(buildMap("waves"), values, 1, loadout(SHOTGUN));
    const GameState& s = game.state();
    CHECK(s.weapon.reserve == values->shotgun.magazine * values->shotgun.reserveMags);
    CHECK(s.stowedWeapon.reserve == values->pistol.magazine * values->pistol.reserveMags);
    CHECK(s.stowedWeapon.weaponClass == static_cast<int>(PISTOL));
}

TEST_CASE("Weapons: bot plays waves mode with SMG, shotgun, and pistol, and recording replays identically") {
    const auto values = loadTestValues();
    for (WeaponClass primary : {SMG, SHOTGUN}) {
        CAPTURE(weaponId(primary));
        const int ticks = 60 * 50; // 50 seconds: prep and part of wave 1
        const Recording rec = generateCombatRecording(values, 11, ticks, "waves", loadout(primary));
        CHECK(loadoutFromText(rec.build).primary == primary);
        // Replay: same checksum as during recording.
        Game a(buildMap("waves"), values, rec.seed, loadoutFromText(rec.build));
        Game b(buildMap("waves"), values, rec.seed, loadoutFromText(rec.build));
        for (const Input& inp : rec.ticks) {
            a.step(inp);
            b.step(inp);
        }
        CHECK(a.checksum() == b.checksum());
        CHECK(a.state().weapon.shotNumber + a.state().stowedWeapon.shotNumber > 0);
    }
}

TEST_CASE("Weapons: testmap bot also swaps weapon with loadout, and recording replays identically") {
    const auto values = valuesWithSoldiers(6);
    const Recording rec = generateCombatRecording(values, 5, 2000, "spiel", loadout(SMG));
    CHECK(rec == generateCombatRecording(values, 5, 2000, "spiel", loadout(SMG)));
    Game game(buildMap("spiel"), values, rec.seed, loadoutFromText(rec.build));
    int swaps = 0;
    for (const Input& inp : rec.ticks) {
        game.step(inp);
        swaps += countEvents(game, EventKind::WeaponDraw);
    }
    CHECK(swaps >= 2);
}

// Ammar, 2026-11-22 (after Sniper): the click that fires the last shot is not a dry-fire click.
// Previously it played an empty click together with the shot and immediately started reloading; the Remington then
// did not pump after the last shot (no shell).
TEST_CASE("Last shot: Remington pumps first, Glock does not dry-fire click, then auto-reloads") {
    for (WeaponClass weaponClass : {SHOTGUN, PISTOL}) {
        CAPTURE(weaponId(weaponClass));
        const Values& values = *baseValues();
        Game game(buildEmptyMap(), baseValues(), 1, loadout(weaponClass == PISTOL ? ASSAULT : weaponClass));
        if (weaponClass == PISTOL) measureSwap(game, BTN_WEAPON_2);
        REQUIRE(game.weapon().weaponClass == weaponClass);
        int lastShot = -1, start = -1, dryClicks = 0, pumpsAfter = 0;
        for (int tick = 0; tick < 2000 && start < 0; ++tick) {
            // One click right when the weapon is ready again (like a player firing briskly).
            const bool click = game.state().weapon.ammo > 0 && game.state().weapon.pumpRatio == 0.0f && tick % 40 == 0;
            const int prev = game.state().weapon.shotNumber;
            game.step({click ? BTN_FIRE : 0u, 0.0f, 0.0f});
            if (game.state().weapon.shotNumber != prev) lastShot = tick;
            dryClicks += countEvents(game, EventKind::DryFire);
            if (lastShot >= 0 && game.state().weapon.ammo == 0) {
                for (const Event& e : game.events()) pumpsAfter += (e.kind == EventKind::Pump && e.value != 1) ? 1 : 0;
            }
            if (game.state().weapon.reloading) start = tick;
        }
        REQUIRE(start > 0);
        CHECK(dryClicks == 0);
        CHECK(start - lastShot >= seconds(0.25f));
        if (weaponClass == SHOTGUN) {
            CHECK(pumpsAfter == 1); // after the last shot it pumps, ejecting the shell
            CHECK(start - lastShot >= seconds(60.0f / values.shotgun.fireRate) - 1);
        }
    }
}

TEST_CASE("Weapon categories (M5d): each weapon has a category, primaries and pistols match") {
    int perCategory[CATEGORY_COUNT] = {};
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass weaponClass = static_cast<WeaponClass>(k);
        const WeaponCategory category = weaponCategory(weaponClass);
        REQUIRE(static_cast<int>(category) < CATEGORY_COUNT);
        ++perCategory[static_cast<int>(category)];
        // Loadout slot (primary or pistol) follows from the category.
        CHECK(isPrimaryCategory(category) == isPrimaryWeapon(weaponClass));
    }
    // No category is empty (otherwise a menu tab would have no weapon).
    for (int i = 0; i < CATEGORY_COUNT; ++i) {
        CHECK(perCategory[i] >= 1);
        CHECK(std::string(categoryId(static_cast<WeaponCategory>(i))).size() > 3);
        CHECK(std::string(categoryName(static_cast<WeaponCategory>(i))).size() > 3);
    }
    CHECK(weaponCategory(WeaponClass::AssaultRifle) == WeaponCategory::AssaultRifles);
    CHECK(weaponCategory(WeaponClass::AssaultRifleSilenced) == WeaponCategory::AssaultRifles);
    CHECK(weaponCategory(WeaponClass::Dmr) == WeaponCategory::Dmr);
    CHECK(weaponCategory(WeaponClass::Pistol) == WeaponCategory::Pistols);
    CHECK(std::string(categoryName(WeaponCategory::Dmr)) == "DMRs");
    CHECK(std::string(categoryId(WeaponCategory::Dmr)) == "dmrs");
    CHECK(std::string(categoryName(WeaponCategory::SniperRifles)) == "Sniper Rifles");
    CHECK(std::string(categoryId(WeaponCategory::Smgs)) == "smgs");
    CHECK(perCategory[static_cast<int>(WeaponCategory::AssaultRifles)] >= 2);
}

TEST_CASE("SKS (DMR) and AS VAL (suppressed assault rifle): stats, integral suppressor and conversions") {
    const Values& values = *baseValues();
    const WeaponClass DMR = WeaponClass::Dmr;
    const WeaponClass VAL = WeaponClass::AssaultRifleSilenced;

    // 1. SKS: own DMRs category, semi-auto, high damage & range, from player level 3.
    const WeaponValues& sks = values.baseWeapon(DMR);
    CHECK(weaponId(DMR) == std::string("dmr"));
    CHECK(sks.name == "SKS");
    CHECK(isPrimaryWeapon(DMR));
    CHECK_FALSE(sks.automatic);
    CHECK(sks.magazine == 20);
    CHECK(sks.damage > values.assaultRifle.damage * 1.8f);
    CHECK(sks.rangeFull > values.assaultRifle.rangeFull);
    CHECK(values.progress.weaponUnlockLevel[static_cast<std::size_t>(DMR)] == 3);
    CHECK(hasSlot(values, DMR, Slot::Muzzle));
    CHECK(hasSlot(values, DMR, Slot::Optic));
    CHECK(findAttachment(values, "scope_8x", DMR) != nullptr);
    CHECK(findAttachment(values, "bipod", DMR) != nullptr);

    // SKS conversions: Extended Mag (30), Drum Mag (50), 7.62x54 precision conversion (10 rounds, more damage), full-auto conversion.
    {
        Build b;
        b.in(Slot::Magazine) = "mag_extended";
        CHECK(computeWeapon(values, b, DMR).magazine == 30);

        Build drum;
        drum.in(Slot::Magazine) = "mag_drum";
        CHECK(computeWeapon(values, drum, DMR).magazine == 50);

        Build cal;
        cal.in(Slot::ConversionKit) = "caliber_conversion";
        const WeaponValues wCal = computeWeapon(values, cal, DMR);
        CHECK(wCal.magazine == 10);
        CHECK(wCal.damage > sks.damage * 1.30f);
        CHECK(wCal.penetration >= 0.29f);

        Build fullAuto;
        fullAuto.in(Slot::ConversionKit) = "full_auto_conversion";
        Loadout l;
        l.primary = DMR;
        l.buildOf(DMR) = fullAuto;
        Game game(buildEmptyMap(), baseValues(), 1, l);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
        Input inp{};
        inp.buttons = BTN_FIRE_MODE;
        game.step(inp);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        game.step(Input{});
        game.step(inp);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
    }

    // 2. AS VAL: Assault Rifles category, full-auto, 20 rounds, from player level 16, integral suppressor.
    // Since 2026-11-25 (Ammar): slower than M4A1, but more damage per shot (3 body hits per soldier).
    const WeaponValues& val = values.baseWeapon(VAL);
    CHECK(weaponId(VAL) == std::string("assault_rifle_silenced"));
    CHECK(val.name == "AS VAL");
    CHECK(isPrimaryWeapon(VAL));
    CHECK(val.automatic);
    CHECK(val.magazine == 20);
    CHECK(val.fireRate < values.assaultRifle.fireRate);
    CHECK(val.damage > values.assaultRifle.damage * 1.3f);
    CHECK(3.0f * val.damage >= values.soldier.health);
    CHECK(val.suppressor);
    CHECK(val.muzzleFlashFactor == doctest::Approx(0.0f));
    CHECK(val.loudness <= 0.20f);
    CHECK(values.progress.weaponUnlockLevel[static_cast<std::size_t>(VAL)] == 16);
    CHECK_FALSE(hasSlot(values, VAL, Slot::Muzzle)); // integral suppressor
    CHECK(hasSlot(values, VAL, Slot::Barrel));

    // AS VAL fires suppressed even completely stock (EventKind::ShotSuppressed).
    {
        Loadout l;
        l.primary = VAL;
        Game game(buildEmptyMap(), baseValues(), 1, l);
        Input inp{};
        inp.buttons = BTN_FIRE;
        game.step(inp);
        bool suppressed = false, loud = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::ShotSuppressed) suppressed = true;
            if (ev.kind == EventKind::Shot) loud = true;
        }
        CHECK(suppressed);
        CHECK_FALSE(loud);
    }

    // AS VAL conversions: 30-round magazine, VSS wooden stock, VSS precision conversion (10 rounds, much more damage & range).
    {
        Build b;
        b.in(Slot::Magazine) = "mag_extended";
        b.in(Slot::Stock) = "stock_heavy";
        const WeaponValues wMag = computeWeapon(values, b, VAL);
        CHECK(wMag.magazine == 30);
        CHECK(wMag.recoilUp < val.recoilUp);

        Build vss;
        vss.in(Slot::ConversionKit) = "caliber_conversion";
        const WeaponValues wVss = computeWeapon(values, vss, VAL);
        CHECK(wVss.magazine == 10);
        CHECK(wVss.damage > val.damage * 1.40f);
        CHECK(2.0f * wVss.damage >= values.soldier.health);
        CHECK(wVss.rangeFull > val.rangeFull * 1.40f);
        CHECK(wVss.suppressor);
    }
}

// ---------------------------------------------------------------------------
// Weapon slots (step "New Weapons & Perk", 2026-11-24)
// ---------------------------------------------------------------------------

TEST_CASE("Weapon slots: pistol and grenade launcher never go in slot 1, Gunsmith grants slot 3") {
    const Values& values = *baseValues();
    const WeaponClass GL = WeaponClass::GrenadeLauncher;

    // A loadout with pistol or grenade launcher as primary is sanitized to the assault rifle.
    for (WeaponClass k : {PISTOL, GL}) {
        Loadout invalid;
        invalid.primary = k;
        sanitize(invalid, values);
        CHECK(invalid.primary == ASSAULT);
        Loadout raw;
        raw.primary = k;
        Game game(buildEmptyMap(), baseValues(), 1, raw);
        CHECK(game.weapon().weaponClass == ASSAULT);
    }
    CHECK(loadoutFromText("primary=pistol").primary == ASSAULT);
    CHECK(loadoutFromText("primary=granatwerfer").primary == ASSAULT);
    CHECK(loadoutFromText("primary=lmg").primary == WeaponClass::Lmg);

    // Without the perk: two slots. Slot 2 holds the pistol or instead the grenade launcher; key 3 does nothing.
    Loadout two;
    two.secondary = GL;
    sanitize(two, values);
    CHECK(two.secondary == GL);
    CHECK(weaponSlotCount(two, values) == 2);
    CHECK(isInLoadout(two, values, GL));
    CHECK_FALSE(isInLoadout(two, values, PISTOL));
    {
        Game game(buildEmptyMap(), baseValues(), 1, two);
        CHECK(game.state().weaponCount == 2);
        measureSwap(game, BTN_WEAPON_3);
        CHECK(game.weapon().weaponClass == ASSAULT);
        measureSwap(game, BTN_WEAPON_2);
        CHECK(game.weapon().weaponClass == GL);
    }

    // With "Gunsmith": three slots. Pistol goes back to slot 2, grenade launcher to slot 3.
    Loadout three = two;
    three.perks[1] = "gunsmith";
    sanitize(three, values);
    CHECK(weaponSlotCount(three, values) == 3);
    CHECK(three.primary == ASSAULT);
    CHECK(three.secondary == PISTOL);
    CHECK(three.special == GL);
    CHECK(isInLoadout(three, values, PISTOL));
    CHECK(isInLoadout(three, values, GL));
    {
        Game game(buildEmptyMap(), baseValues(), 1, three);
        const GameState& s = game.state();
        CHECK(s.weaponCount == 3);
        measureSwap(game, BTN_WEAPON_3);
        CHECK(game.weapon().weaponClass == GL);
        CHECK(s.activeWeapon == 2);
        CHECK(s.weapon.weaponClass == static_cast<int>(GL));
        measureSwap(game, BTN_WEAPON_2);
        CHECK(game.weapon().weaponClass == PISTOL);
        measureSwap(game, BTN_WEAPON_1);
        CHECK(game.weapon().weaponClass == ASSAULT);
        // Mouse wheel cycles through all three weapon slots and the combat knife.
        measureSwap(game, BTN_WEAPON_SWAP);
        CHECK(game.weapon().weaponClass == PISTOL);
        CHECK_FALSE(s.player.knifeEquipped);
        measureSwap(game, BTN_WEAPON_SWAP);
        CHECK(game.weapon().weaponClass == GL);
        CHECK_FALSE(s.player.knifeEquipped);
        measureSwap(game, BTN_WEAPON_SWAP);
        CHECK(s.player.knifeEquipped);
        measureSwap(game, BTN_WEAPON_SWAP);
        CHECK_FALSE(s.player.knifeEquipped);
        CHECK(game.weapon().weaponClass == ASSAULT);
        // HUD knows all three slots every tick, and the active slot matches the equipped weapon.
        for (int slot = 0; slot < 3; ++slot) {
            CHECK(s.weaponSlots[static_cast<std::size_t>(slot)].weaponClass == static_cast<int>(three.weaponInSlot(slot)));
        }
        CHECK(s.weaponSlots[static_cast<std::size_t>(s.activeWeapon)].ammo == s.weapon.ammo);
    }
}

// ---------------------------------------------------------------------------
// 6 new weapons: Desert Eagle, .357 Revolver, AA-12, P90, KRISS Vector, Crossbow
// ---------------------------------------------------------------------------

TEST_CASE("Six new weapons: categories, slots, base stats and conversions") {
    const Values& values = *baseValues();
    REQUIRE(WEAPON_COUNT == 25);

    const WeaponClass DEAGLE = WeaponClass::Deagle;
    const WeaponClass REV = WeaponClass::Revolver;
    const WeaponClass AA12 = WeaponClass::Aa12;
    const WeaponClass P90 = WeaponClass::P90;
    const WeaponClass VEC = WeaponClass::Vector;
    const WeaponClass ARM = WeaponClass::Crossbow;

    // Categories & weapon slots
    CHECK(weaponCategory(DEAGLE) == WeaponCategory::Pistols);
    CHECK(weaponCategory(REV) == WeaponCategory::Pistols);
    CHECK(weaponCategory(AA12) == WeaponCategory::Shotguns);
    CHECK(weaponCategory(P90) == WeaponCategory::Smgs);
    CHECK(weaponCategory(VEC) == WeaponCategory::Smgs);
    CHECK(weaponCategory(ARM) == WeaponCategory::SpecialWeapons);
    CHECK(isPistol(DEAGLE));
    CHECK(isPistol(REV));
    CHECK(isSpecialWeapon(ARM));
    CHECK(isPrimaryWeapon(AA12));
    CHECK(isPrimaryWeapon(P90));
    CHECK(isPrimaryWeapon(VEC));
    CHECK_FALSE(isPrimaryWeapon(DEAGLE));
    CHECK_FALSE(isPrimaryWeapon(REV));
    CHECK_FALSE(isPrimaryWeapon(ARM));

    // Desert Eagle: 1-shot headshot, good penetration, optional hunting scope & hunting kit
    const WeaponValues& deagle = values.baseWeapon(DEAGLE);
    CHECK_FALSE(deagle.automatic);
    CHECK(deagle.damage * deagle.headFactor >= values.soldier.health);
    CHECK(deagle.penetration >= 0.10f);
    CHECK(deagle.recoilUp > values.pistol.recoilUp * 2.0f);
    {
        Build b;
        b.in(Slot::Optic) = "scope_2_5x";
        b.in(Slot::ConversionKit) = "hunting_kit";
        const WeaponValues j = computeWeapon(values, b, DEAGLE);
        CHECK(j.zoom == doctest::Approx(2.5f));
        CHECK(j.damage > deagle.damage);
        CHECK(j.rangeFull > deagle.rangeFull);
    }

    // .357 Revolver: 6-round cylinder without chamber, single reload + speedloader
    const WeaponValues& rev = values.baseWeapon(REV);
    CHECK(rev.magazine == 6);
    CHECK(rev.openBolt);
    CHECK(rev.singleReload);
    CHECK(rev.damage * rev.headFactor >= values.soldier.health);
    CHECK(rev.penetration >= 0.12f);
    {
        Build b;
        b.in(Slot::ConversionKit) = "speedloader_cylinder";
        const WeaponValues sl = computeWeapon(values, b, REV);
        CHECK_FALSE(sl.singleReload);
        CHECK(sl.reloadTime < 6.0f * rev.reloadTime);
    }

    // AA-12: full-auto magazine shotgun (8 / 12 / 20 rounds)
    const WeaponValues& aa12 = values.baseWeapon(AA12);
    CHECK(aa12.automatic);
    CHECK_FALSE(aa12.pumpAction);
    CHECK_FALSE(aa12.singleReload);
    CHECK(aa12.pellets >= 6);
    CHECK(aa12.weightKg > values.shotgun.weightKg);
    {
        Build b;
        b.in(Slot::Magazine) = "mag_drum";
        CHECK(computeWeapon(values, b, AA12).magazine == 20);
        Game game(buildEmptyMap(), baseValues(), 1, loadout(AA12));
        runTicks(game, BTN_FIRE, 40);
        CHECK(game.state().weapon.shotNumber >= 3); // continues firing automatically while held!
    }

    // P90: 50-round top magazine, high fire rate, standard armor penetration
    const WeaponValues& p90 = values.baseWeapon(P90);
    CHECK(p90.magazine == 50);
    CHECK(p90.fireRate >= 900.0f);
    CHECK(p90.penetration >= 0.10f);
    CHECK(p90.armoredDamageFactor > 1.2f);

    // KRISS Vector: 1100+ RPM, very flat recoil, compact magazine
    const WeaponValues& vec = values.baseWeapon(VEC);
    CHECK(vec.fireRate >= 1100.0f);
    CHECK(vec.recoilUp < values.smg.recoilUp * 0.7f);
    CHECK(vec.magazine <= 25);

    // Loadout placement with Gunsmith: Deagle in slot 2, Crossbow in slot 3
    Loadout l;
    l.primary = P90;
    l.secondary = DEAGLE;
    l.special = ARM;
    l.perks[1] = "gunsmith";
    sanitize(l, values);
    CHECK(l.primary == P90);
    CHECK(l.secondary == DEAGLE);
    CHECK(l.special == ARM);
    CHECK(weaponSlotCount(l, values) == 3);
}

TEST_CASE("Tactical Crossbow: silent, fast projectile bolt and bolt conversions") {
    const Values& values = *baseValues();
    const WeaponClass ARM = WeaponClass::Crossbow;
    const WeaponValues& arm = values.baseWeapon(ARM);
    CHECK(arm.isProjectile);
    CHECK(arm.openBolt);
    CHECK(arm.suppressor);
    CHECK(arm.loudness == doctest::Approx(0.0f));
    CHECK(arm.projectileEffect == ProjectileEffect::Bolt);
    const WeaponValues& gl = values.baseWeapon(WeaponClass::GrenadeLauncher);
    CHECK(arm.projectileSpeed > gl.projectileSpeed * 1.5f);
    CHECK(arm.projectileGravity < gl.projectileGravity);

    // 1. Standard bolt: silent shot (ShotSuppressed), flies as GRENADE_BOLT and kills dummy at 12 m.
    {
        Loadout l;
        l.secondary = ARM;
        Game game(mapWithDummy(12.0f), baseValues(), 1, l);
        measureSwap(game, BTN_WEAPON_2);
        REQUIRE(game.weapon().weaponClass == ARM);
        const AimAngles aim = aimAt(game, Vec3{0.0f, 0.0f, 12.0f} + CHEST);
        runTicks(game, BTN_AIM, 25, aim.yaw, aim.pitch);
        game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        CHECK(countEvents(game, EventKind::ShotSuppressed) == 1);
        CHECK(countEvents(game, EventKind::Shot) == 0);
        REQUIRE(game.state().grenades.size() == 1);
        CHECK(game.state().grenades[0].kind == GRENADE_BOLT);
        // After ~0.25 s the fast bolt hits the dummy and kills it.
        runTicks(game, 0, 20, aim.yaw, aim.pitch);
        CHECK_FALSE(game.state().soldiers[0].alive);
    }

    // 2. Explosive-tip bolt: sticks on impact for a short fuse and explodes.
    {
        Loadout l;
        l.secondary = ARM;
        l.buildOf(ARM).in(Slot::Ammo) = "bolt_explosive";
        const WeaponValues sp = computeWeapon(values, l.buildOf(ARM), ARM);
        CHECK(sp.projectileEffect == ProjectileEffect::ExplosiveBolt);
        CHECK(sp.explosionRadius >= 4.0f);
        CHECK(sp.projectileFuse > 0.2f);
        Game game(mapWithDummy(12.0f), valuesWith([](Values& v) { v.dummy.health = 1000.0f; }), 1, l);
        measureSwap(game, BTN_WEAPON_2);
        const AimAngles aim = aimAt(game, Vec3{0.0f, 0.0f, 12.0f} + CHEST);
        runTicks(game, BTN_AIM, 25, aim.yaw, aim.pitch);
        game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        int explosions = 0;
        for (int t = 0; t < 60; ++t) {
            game.step({0, aim.yaw, aim.pitch});
            explosions += countEvents(game, EventKind::Explosion);
        }
        CHECK(explosions == 1);
    }

    // 3. Smoke bolt: spawns a visible, expanding smoke cloud at impact and emits SmokeStart
    //    on BOTH non-wave maps (Shooting Range) and wave maps.
    for (bool waveMode : {false, true}) {
        CAPTURE(waveMode);
        Loadout l;
        l.secondary = ARM;
        l.buildOf(ARM).in(Slot::Ammo) = "bolt_smoke";
        Map m = buildEmptyMap();
        m.waves = waveMode;
        Game game(m, baseValues(), 1, l);
        if (waveMode) game.stopWaves();
        measureSwap(game, BTN_WEAPON_2);
        REQUIRE(game.weapon().projectileEffect == ProjectileEffect::SmokeBolt);
        game.step({BTN_FIRE, 0.0f, -0.35f}); // angled toward the ground
        int smokeStarts = 0;
        for (int t = 0; t < 40; ++t) {
            game.step({0, 0.0f, -0.35f});
            smokeStarts += countEvents(game, EventKind::SmokeStart);
        }
        CHECK(smokeStarts == 1);
        REQUIRE(game.state().smoke.size() == 1);
        const SmokeCloud& cloud = game.state().smoke[0];
        CHECK(cloud.pos.z > 1.0f);
        CHECK(cloud.age > 0.3f); // must advance even on non-wave maps (Shooting Range)
        CHECK(cloud.sightRadius(values.smoke.buildup) > 0.5f);
        // After full smoke duration elapses, the cloud dissipates cleanly.
        runTicks(game, 0, seconds(values.smoke.duration + 0.5f), 0.0f, -0.35f);
        CHECK(game.state().smoke.empty());
    }

    // 4. Flash bolt: triggers FlashBang.
    {
        Loadout l;
        l.secondary = ARM;
        l.buildOf(ARM).in(Slot::Ammo) = "bolt_flash";
        Game game(buildEmptyMap(), baseValues(), 1, l);
        measureSwap(game, BTN_WEAPON_2);
        game.step({BTN_FIRE, 0.0f, -0.35f});
        int flashes = 0;
        for (int t = 0; t < 40; ++t) {
            game.step({0, 0.0f, -0.35f});
            flashes += countEvents(game, EventKind::FlashBang);
        }
        CHECK(flashes == 1);
    }

    // 5. Repeating magazine: 5 bolts in the magazine.
    {
        Build b;
        b.in(Slot::ConversionKit) = "bolt_action_mag";
        CHECK(computeWeapon(values, b, ARM).magazine == 5);
    }
}

TEST_CASE("M249 (LMG): noticeably stronger recoil compared to M4A1") {
    const Values& values = *baseValues();
    const WeaponValues& lmg = values.baseWeapon(WeaponClass::Lmg);
    const WeaponValues& m4 = values.baseWeapon(WeaponClass::AssaultRifle);
    CHECK(lmg.name == "M249");
    CHECK(lmg.recoilUp >= 1.0f);
    CHECK(lmg.recoilUp > m4.recoilUp * 1.10f);
    CHECK(lmg.recoilSide >= 0.55f);
    CHECK(lmg.recoilSide > m4.recoilSide * 1.05f);
    CHECK(lmg.cameraKick >= m4.cameraKick);
}

TEST_CASE("Combat knife slot: key 4 equips/holsters knife, +15% speed, LMB slash, RMB heavy stab, 1/2/3 switch back") {
    const auto values = valuesWith([](Values& v) { v.dummy.health = 10000.0f; });

    // 1. Toggling remembers the previous firearm (pistol in slot 1) and key 1 switches back cleanly.
    {
        Game game(buildEmptyMap(), values, 1, loadout(ASSAULT));
        measureSwap(game, BTN_WEAPON_2);
        REQUIRE(game.state().activeWeapon == 1);
        REQUIRE_FALSE(game.state().player.knifeEquipped);

        measureSwap(game, BTN_EQUIP_KNIFE);
        CHECK(game.state().player.knifeEquipped);
        CHECK(game.state().activeWeapon == 1);

        // Key 4 again -> back to the remembered pistol!
        measureSwap(game, BTN_EQUIP_KNIFE);
        CHECK_FALSE(game.state().player.knifeEquipped);
        CHECK(game.state().activeWeapon == 1);
        CHECK(game.weapon().weaponClass == PISTOL);

        // Equip knife again and switch directly to primary with key 1.
        measureSwap(game, BTN_EQUIP_KNIFE);
        REQUIRE(game.state().player.knifeEquipped);
        measureSwap(game, BTN_WEAPON_1);
        CHECK_FALSE(game.state().player.knifeEquipped);
        CHECK(game.state().activeWeapon == 0);
        CHECK(game.weapon().weaponClass == ASSAULT);
    }

    // 2. +15% speed bonus with combat knife equipped compared to a normal weapon.
    {
        auto measureDist = [&](bool withKnife) {
            Game g(buildEmptyMap(), values, 2, loadout(ASSAULT));
            if (withKnife) measureSwap(g, BTN_EQUIP_KNIFE);
            const Vec3 start = g.state().player.pos;
            runTicks(g, BTN_FORWARD, 90);
            return length(g.state().player.pos - start);
        };
        const float distWeapon = measureDist(false);
        const float distKnife = measureDist(true);
        CHECK(distKnife > distWeapon * 1.10f);
    }

    // 3. LMB quick slash (alternating 1/2, 110 damage) and RMB heavy stab (3, 180 damage at 2.8 m).
    {
        Game game(mapWithDummy(2.0f), values, 3, loadout(ASSAULT));
        measureSwap(game, BTN_EQUIP_KNIFE);
        REQUIRE(game.state().player.knifeEquipped);
        const float hpStart = game.state().soldiers[0].health;

        // First LMB slash -> stabKind 1, 110 damage
        game.step({BTN_FIRE, 0.0f, 0.0f});
        const std::uint8_t kind1 = game.state().player.knifeStabKind;
        CHECK((kind1 == 1 || kind1 == 2));
        runTicks(game, 0, seconds(values->knife.quickDuration) + 12);
        const float hpAfter1 = game.state().soldiers[0].health;
        CHECK(hpStart - hpAfter1 == doctest::Approx(values->knife.quickDamage));

        // Second LMB slash -> other hand (alternating)
        game.step({BTN_FIRE, 0.0f, 0.0f});
        const std::uint8_t kind2 = game.state().player.knifeStabKind;
        CHECK((kind2 == 1 || kind2 == 2));
        CHECK(kind2 != kind1);
        runTicks(game, 0, seconds(values->knife.quickDuration) + 12);
        const float hpAfter2 = game.state().soldiers[0].health;
        CHECK(hpAfter1 - hpAfter2 == doctest::Approx(values->knife.quickDamage));

        // RMB heavy stab at 2.8 m -> stabKind 3, 180 damage
        game.teleportPlayer({0.0f, 0.0f, -0.8f}, 0.0f);
        game.step({0, 0.0f, 0.0f});
        game.step({BTN_AIM, 0.0f, 0.0f});
        CHECK(game.state().player.knifeStabKind == 3);
        runTicks(game, 0, seconds(values->knife.heavyDuration) + 16);
        const float hpAfter3 = game.state().soldiers[0].health;
        CHECK(hpAfter2 - hpAfter3 == doctest::Approx(values->knife.heavyDamage));
        CHECK(values->knife.heavyDamage == doctest::Approx(180.0f));
    }
}

TEST_CASE("SCAR-H: battle rifle stats, unlock level, and 7.62mm SSR Marksman conversion") {
    const Values& values = *baseValues();
    const WeaponClass SCAR = WeaponClass::ScarH;

    CHECK(weaponId(SCAR) == std::string("scar_h"));
    CHECK(weaponFromId("scar_h") == SCAR);
    CHECK(weaponCategory(SCAR) == WeaponCategory::AssaultRifles);
    CHECK(isPrimaryWeapon(SCAR));
    CHECK_FALSE(isPistol(SCAR));
    CHECK_FALSE(isSpecialWeapon(SCAR));
    CHECK(values.progress.weaponUnlockLevel[static_cast<int>(SCAR)] == 12);

    const WeaponValues& base = values.baseWeapon(SCAR);
    CHECK(base.name == "SCAR-H");
    CHECK(base.automatic);
    CHECK(base.magazine == 20);
    CHECK(base.damage > values.assaultRifle.damage);
    CHECK(base.fireRate < values.assaultRifle.fireRate);
    CHECK(base.rangeFull > values.assaultRifle.rangeFull);
    CHECK(base.penetration > 0.0f);

    // 7.62mm SSR Marksman Conversion locks SCAR-H to semi-auto only (no V toggle),
    // boosts damage/range/penetration, reduces mag to 10.
    Build ssrBuild;
    ssrBuild.in(Slot::ConversionKit) = "ssr_conversion";
    const WeaponValues ssr = computeWeapon(values, ssrBuild, SCAR);
    CHECK_FALSE(ssr.automatic);
    CHECK_FALSE(ssr.canSwitchFireMode());
    CHECK(ssr.fireModeCount == 1);
    CHECK(ssr.defaultFireMode() == FIRE_MODE_SEMI);
    CHECK(ssr.damage > base.damage * 1.4f);
    CHECK(ssr.rangeFull > base.rangeFull * 1.4f);
    CHECK(ssr.penetration > base.penetration + 0.15f);
    CHECK(ssr.magazine == 10);

    // Verify firing in-game: base SCAR-H fires full-auto while holding trigger, SSR fires single shot per press
    // and ignores V fire-mode toggle.
    Loadout loBase;
    loBase.primary = SCAR;
    Game gBase(buildEmptyMap(), baseValues(), 42u, loBase);
    CHECK(gBase.weapon().canSwitchFireMode());
    runTicks(gBase, BTN_FIRE, 18);
    CHECK(gBase.state().weapon.ammo <= 17);

    Loadout loSsr;
    loSsr.primary = SCAR;
    loSsr.buildOf(SCAR).in(Slot::ConversionKit) = "ssr_conversion";
    Game gSsr(buildEmptyMap(), baseValues(), 42u, loSsr);
    CHECK(gSsr.state().weapon.fireMode == FIRE_MODE_SEMI);
    gSsr.step({BTN_FIRE_MODE, 0.0f, 0.0f});
    CHECK(gSsr.state().weapon.fireMode == FIRE_MODE_SEMI);
    CHECK(countEvents(gSsr, EventKind::FireModeSwitch) == 0);
    runTicks(gSsr, BTN_FIRE, 18);
    CHECK(gSsr.state().weapon.ammo == 9);
}

TEST_CASE("Browning 725: over-under double-barrel stats, unlock level, Sawed-Off and Double-Trigger Salvo") {
    const Values& values = *baseValues();
    const WeaponClass B725 = WeaponClass::Browning725;

    CHECK(weaponId(B725) == std::string("browning_725"));
    CHECK(weaponFromId("browning_725") == B725);
    CHECK(weaponCategory(B725) == WeaponCategory::Shotguns);
    CHECK(isPrimaryWeapon(B725));
    CHECK_FALSE(isPistol(B725));
    CHECK_FALSE(isSpecialWeapon(B725));
    CHECK(values.progress.weaponUnlockLevel[static_cast<int>(B725)] == 16);

    const WeaponValues& base = values.baseWeapon(B725);
    CHECK(base.name == "Browning 725");
    CHECK_FALSE(base.automatic);
    CHECK_FALSE(base.pumpAction);
    CHECK_FALSE(base.singleReload);
    CHECK(base.openBolt); // no_chamber: strictly 2/2 barrels, never 2+1
    CHECK(base.magazine == 2);
    CHECK(base.pellets == 8);
    CHECK(base.damage > values.shotgun.damage);
    CHECK(base.rangeFull > values.shotgun.rangeFull);
    CHECK(base.pelletSpread < values.shotgun.pelletSpread);

    // Sawed-Off Breacher Kit: lighter, much faster handling & reload, wider spread, shorter range.
    Build sawedBuild;
    sawedBuild.in(Slot::ConversionKit) = "conv_725_sawed_off";
    const WeaponValues sawed = computeWeapon(values, sawedBuild, B725);
    CHECK(sawed.adsTime < base.adsTime * 0.72f);
    CHECK(sawed.reloadTime < base.reloadTime * 0.82f);
    CHECK(sawed.moveSpeedFactor > base.moveSpeedFactor);
    CHECK(sawed.pelletSpread > base.pelletSpread * 1.35f);
    CHECK(sawed.rangeFull < base.rangeFull * 0.72f);
    CHECK(sawed.magazine == 2);

    // Double-Trigger Salvo Kit: fires both barrels simultaneously (16 pellets buckshot, 1 blast per reload, ~1.85x dmg).
    Build salvoBuild;
    salvoBuild.in(Slot::ConversionKit) = "conv_725_salvo";
    const WeaponValues salvo = computeWeapon(values, salvoBuild, B725);
    CHECK(salvo.doubleSalvo);
    CHECK(salvo.magazine == 1);
    CHECK(salvo.pellets == 16);
    CHECK(salvo.damage * static_cast<float>(salvo.pellets) ==
          doctest::Approx(base.damage * static_cast<float>(base.pellets) * 1.85f).epsilon(0.02f));

    // Double-Trigger Salvo + Slug: fires 2 simultaneous slugs!
    Build salvoSlugBuild = salvoBuild;
    salvoSlugBuild.in(Slot::Ammo) = "slug";
    const WeaponValues salvoSlug = computeWeapon(values, salvoSlugBuild, B725);
    CHECK(salvoSlug.doubleSalvo);
    CHECK(salvoSlug.pellets == 2);
    CHECK(salvoSlug.magazine == 1);

    // Verify in-game 2-round capacity & break-action reload (no +1 chambered round).
    Loadout loBase;
    loBase.primary = B725;
    Game gBase(buildEmptyMap(), baseValues(), 725u, loBase);
    CHECK(gBase.state().weapon.ammo == 2);
    CHECK(gBase.state().weapon.magazine == 2);
    gBase.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(gBase.state().weapon.ammo == 1);
    runTicks(gBase, 0, 15);
    gBase.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(gBase.state().weapon.ammo == 0);
    // Wait for automatic empty break-action reload to complete back to strictly 2/2.
    runTicks(gBase, 0, 130);
    CHECK(gBase.state().weapon.ammo == 2);
    CHECK_FALSE(gBase.state().weapon.reloading);

    // Verify Salvo in-game: 1 shot empties both barrels and triggers reload.
    Loadout loSalvo;
    loSalvo.primary = B725;
    loSalvo.buildOf(B725).in(Slot::ConversionKit) = "conv_725_salvo";
    Game gSalvo(buildEmptyMap(), baseValues(), 726u, loSalvo);
    CHECK(gSalvo.state().weapon.ammo == 1);
    gSalvo.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(gSalvo.state().weapon.ammo == 0);
}

TEST_CASE("Kar98k: bolt-action iron-sight rifle stats, unlock level, Obrez and Trench conversions") {
    const Values& values = *baseValues();
    const WeaponClass KAR = WeaponClass::Kar98k;

    CHECK(weaponId(KAR) == std::string("kar98k"));
    CHECK(weaponFromId("kar98k") == KAR);
    CHECK(weaponCategory(KAR) == WeaponCategory::SniperRifles);
    CHECK(isPrimaryWeapon(KAR));
    CHECK_FALSE(isPistol(KAR));
    CHECK_FALSE(isSpecialWeapon(KAR));
    CHECK(values.progress.weaponUnlockLevel[static_cast<int>(KAR)] == 9);

    const WeaponValues& base = values.baseWeapon(KAR);
    CHECK(base.name == "Kar98k");
    CHECK_FALSE(base.automatic);
    CHECK(base.pumpAction);
    CHECK_FALSE(base.singleReload);
    CHECK(base.openBolt); // no_chamber: strictly 5/5 internal Mauser magazine
    CHECK(base.optic == OpticKind::None);
    CHECK(base.magazine == 5);
    CHECK(base.damage > values.dmr.damage);
    CHECK(base.damage < values.sniper.damage);
    CHECK(base.adsTime < values.sniper.adsTime);
    CHECK(base.weightKg < values.sniper.weightKg);
    CHECK(base.fireRate > values.sniper.fireRate);
    CHECK(base.sway > 0.0f);
    CHECK(base.sway < values.sniper.sway);
    CHECK(base.enemyPenetration == 1);

    // Obrez Scout Carbine Kit: much faster ADS/mobility/bolt cycle, lighter, shorter range & slightly lower damage.
    Build obrezBuild;
    obrezBuild.in(Slot::ConversionKit) = "conv_kar98k_obrez";
    const WeaponValues obrez = computeWeapon(values, obrezBuild, KAR);
    CHECK(obrez.adsTime < base.adsTime * 0.72f);
    CHECK(obrez.fireRate > base.fireRate * 1.20f);
    CHECK(obrez.reloadTime < base.reloadTime * 0.85f);
    CHECK(obrez.moveSpeedFactor > base.moveSpeedFactor);
    CHECK(obrez.damage < base.damage);
    CHECK(obrez.rangeFull < base.rangeFull * 0.70f);
    CHECK(obrez.magazine == 5);
    CHECK(obrez.pumpAction);

    // Grabenmagazin 10-Round Trench Kit: doubles capacity to 10 rounds, adds armor/helmet penetration & range.
    Build trenchBuild;
    trenchBuild.in(Slot::ConversionKit) = "conv_kar98k_trench";
    const WeaponValues trench = computeWeapon(values, trenchBuild, KAR);
    CHECK(trench.magazine == 10);
    CHECK(trench.helmetPenetration);
    CHECK(trench.penetration > base.penetration);
    CHECK(trench.rangeFull > base.rangeFull * 1.15f);
    CHECK(trench.sway < base.sway);
    CHECK(trench.reloadTime > base.reloadTime);
    CHECK(trench.pumpAction);

    // Verify in-game 5-round capacity, bolt cycling after shot, skip bolt on 5th round, and reload back to 5/5.
    Loadout loBase;
    loBase.primary = KAR;
    Game gBase(buildEmptyMap(), baseValues(), 9898u, loBase);
    CHECK(gBase.state().weapon.ammo == 5);
    CHECK(gBase.state().weapon.magazine == 5);
    gBase.step({BTN_FIRE, 0.0f, 0.0f});
    CHECK(gBase.state().weapon.ammo == 4);
    bool sawPump = false;
    for (int i = 0; i < 65; ++i) {
        gBase.step({0, 0.0f, 0.0f});
        if (gBase.state().weapon.pumpRatio > 0.05f) sawPump = true;
    }
    CHECK(sawPump);

    // Fire remaining 4 rounds, then let empty reload finish cleanly back to strictly 5/5.
    for (int shot = 0; shot < 4; ++shot) {
        gBase.step({BTN_FIRE, 0.0f, 0.0f});
        runTicks(gBase, 0, 62);
    }
    CHECK(gBase.state().weapon.ammo == 0);
    runTicks(gBase, 0, 185);
    CHECK(gBase.state().weapon.ammo == 5);
    CHECK_FALSE(gBase.state().weapon.reloading);

    // Verify Trench Kit in-game 10-round capacity.
    Loadout loTrench;
    loTrench.primary = KAR;
    loTrench.buildOf(KAR).in(Slot::ConversionKit) = "conv_kar98k_trench";
    Game gTrench(buildEmptyMap(), baseValues(), 9899u, loTrench);
    CHECK(gTrench.state().weapon.ammo == 10);
    CHECK(gTrench.state().weapon.magazine == 10);
}

// ---------------------------------------------------------------------------
// Akimbo (Dual-Wield) Core Simulation, Co-op Last-Stand, Downed FF & 1v1 PvP
// ---------------------------------------------------------------------------

TEST_CASE("Akimbo: independent left/right fire, no ADS, dry-fire, shared reload & Revolver speedloader") {
    const Values& values = *baseValues();

    // 1. Semi-auto Akimbo Glock 17: LMB fires left, RMB fires right, no ADS, dry-fire & shared reload (+1 chamber).
    {
        Map map = buildEmptyMap();
        map.waves = true;
        Loadout lo;
        lo.primary = WeaponClass::AssaultRifle;
        lo.secondary = WeaponClass::Pistol;
        lo.buildOf(WeaponClass::Pistol).in(Slot::ConversionKit) = "akimbo";
        Game game(map, baseValues(), 77, lo);
        game.stopWaves();
        measureSwap(game, BTN_WEAPON_2);

        const WeaponValues akGlock = computeWeapon(values, lo.buildOf(WeaponClass::Pistol), WeaponClass::Pistol);
        const int mag = akGlock.magazine;
        REQUIRE(game.state().weapon.akimbo);
        CHECK(game.state().weapon.ammo == mag);
        CHECK(game.state().weapon.ammoLeft == mag);
        CHECK(game.state().weapon.reserve == mag * akGlock.reserveMags);
        CHECK(game.state().weapon.reserve == mag * values.pistol.reserveMags * 2);

        // LMB (BTN_FIRE) fires LEFT hand only; emits Shot with EVENT_HAND_AKIMBO | EVENT_HAND_LEFT.
        game.step({BTN_FIRE, 0.0f, 0.0f});
        CHECK(game.state().weapon.ammoLeft == mag - 1);
        CHECK(game.state().weapon.ammo == mag);
        CHECK(game.state().weapon.shotNumberLeft == 1);
        CHECK(game.state().weapon.shotNumber == 0);
        CHECK(game.state().weapon.muzzleFlashLeft > 0.0f);
        CHECK(game.state().weapon.muzzleFlash == doctest::Approx(0.0f));
        bool sawLeftShot = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Shot && ev.value == (EVENT_HAND_AKIMBO | EVENT_HAND_LEFT)) sawLeftShot = true;
        }
        CHECK(sawLeftShot);
        game.step({0, 0.0f, 0.0f});

        // RMB (BTN_AIM) fires RIGHT hand only and NEVER enters ADS (adsRatio stays 0).
        game.step({BTN_AIM, 0.0f, 0.0f});
        CHECK(game.state().weapon.ammo == mag - 1);
        CHECK(game.state().weapon.ammoLeft == mag - 1);
        CHECK(game.state().weapon.shotNumber == 1);
        CHECK(game.state().weapon.shotNumberLeft == 1);
        CHECK(game.state().player.adsRatio == doctest::Approx(0.0f));
        bool sawRightShot = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Shot && ev.value == EVENT_HAND_AKIMBO) sawRightShot = true;
        }
        CHECK(sawRightShot);
        runTicks(game, BTN_AIM, 20); // holding RMB stays hipfire (no ADS)
        CHECK(game.state().player.adsRatio == doctest::Approx(0.0f));

        // Simultaneous LMB + RMB fires both hands in one tick.
        runTicks(game, 0, 12);
        const int prevL = game.state().weapon.ammoLeft;
        const int prevR = game.state().weapon.ammo;
        game.step({BTN_FIRE | BTN_AIM, 0.0f, 0.0f});
        CHECK(game.state().weapon.ammoLeft == prevL - 1);
        CHECK(game.state().weapon.ammo == prevR - 1);
        game.step({0, 0.0f, 0.0f});

        // Drain left hand completely while right hand still has ammo -> NO auto-reload; clicking left emits DryFire
        // while right hand still fires freely.
        for (int t = 0; game.state().weapon.ammoLeft > 0 && t < 600; ++t) {
            game.step({(t % 2 == 0) ? BTN_FIRE : 0u, 0.0f, 0.0f});
        }
        REQUIRE(game.state().weapon.ammoLeft == 0);
        REQUIRE(game.state().weapon.ammo > 2);
        runTicks(game, 0, 30); // > 0.25 s idle
        CHECK_FALSE(game.state().weapon.reloading);

        game.step({BTN_FIRE, 0.0f, 0.0f});
        bool sawLeftDry = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::DryFire && ev.value == (EVENT_HAND_AKIMBO | EVENT_HAND_LEFT)) sawLeftDry = true;
        }
        CHECK(sawLeftDry);
        CHECK_FALSE(game.state().weapon.reloading);
        game.step({0, 0.0f, 0.0f});

        const int rightBefore = game.state().weapon.ammo;
        game.step({BTN_AIM, 0.0f, 0.0f});
        CHECK(game.state().weapon.ammo == rightBefore - 1);
        game.step({0, 0.0f, 0.0f});

        // Manual [R] reload with left empty and right partial: reloads both (right gets +1 chamber, left gets mag).
        const int resBeforePartial = game.state().weapon.reserve;
        const int needR = (mag + 1) - game.state().weapon.ammo;
        const int needL = mag - game.state().weapon.ammoLeft;
        game.step({BTN_RELOAD, 0.0f, 0.0f});
        REQUIRE(game.state().weapon.reloading);
        bool sawAkimboReloadStart = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::ReloadStart &&
                ev.value == (EVENT_RELOAD_AKIMBO | EVENT_RELOAD_LEFT | EVENT_RELOAD_RIGHT)) {
                sawAkimboReloadStart = true;
            }
        }
        CHECK(sawAkimboReloadStart);
        for (int t = 0; game.state().weapon.reloading && t < 400; ++t) game.step({0, 0.0f, 0.0f});
        CHECK_FALSE(game.state().weapon.reloading);
        CHECK(game.state().weapon.ammo == mag + 1);
        CHECK(game.state().weapon.ammoLeft == mag);
        CHECK(game.state().weapon.reserve == resBeforePartial - (needR + needL));

        // Drain BOTH magazines to 0 -> auto-reload triggers and refills both to mag (no +1 from empty).
        for (int t = 0; (game.state().weapon.ammo > 0 || game.state().weapon.ammoLeft > 0) && t < 1200; ++t) {
            std::uint32_t btn = 0;
            if (t % 2 == 0) {
                if (game.state().weapon.ammoLeft > 0) btn |= BTN_FIRE;
                if (game.state().weapon.ammo > 0) btn |= BTN_AIM;
            }
            game.step({btn, 0.0f, 0.0f});
        }
        REQUIRE(game.state().weapon.ammo == 0);
        REQUIRE(game.state().weapon.ammoLeft == 0);
        const int resBeforeAuto = game.state().weapon.reserve;
        bool autoStarted = false;
        for (int t = 0; t < 40; ++t) {
            game.step({0, 0.0f, 0.0f});
            if (game.state().weapon.reloading) {
                autoStarted = true;
                break;
            }
        }
        REQUIRE(autoStarted);
        for (int t = 0; game.state().weapon.reloading && t < 400; ++t) game.step({0, 0.0f, 0.0f});
        CHECK(game.state().weapon.ammo == mag);
        CHECK(game.state().weapon.ammoLeft == mag);
        CHECK(game.state().weapon.reserve == resBeforeAuto - 2 * mag);
    }

    // 2. Revolver Akimbo: single-pass speedloader reloads both cylinders (~2.4 s, zero ShellInsert, open-bolt 6+6).
    {
        Map map = buildEmptyMap();
        map.waves = true;
        Loadout lo;
        lo.primary = WeaponClass::AssaultRifle;
        lo.secondary = WeaponClass::Revolver;
        lo.buildOf(WeaponClass::Revolver).in(Slot::ConversionKit) = "akimbo";
        Game game(map, baseValues(), 78, lo);
        game.stopWaves();
        measureSwap(game, BTN_WEAPON_2);
        REQUIRE(game.state().weapon.akimbo);
        REQUIRE_FALSE(game.weapon().singleReload);

        // Fire 2 shots left and 1 shot right.
        for (int i = 0; i < 2; ++i) {
            tap(game, BTN_FIRE);
            runTicks(game, 0, 25);
        }
        tap(game, BTN_AIM);
        runTicks(game, 0, 25);
        REQUIRE(game.state().weapon.ammoLeft == 4);
        REQUIRE(game.state().weapon.ammo == 5);

        const int resBefore = game.state().weapon.reserve;
        game.step({BTN_RELOAD, 0.0f, 0.0f});
        REQUIRE(game.state().weapon.reloading);
        int ticks = 0;
        int shellInserts = 0;
        while (game.state().weapon.reloading && ticks < 400) {
            game.step({0, 0.0f, 0.0f});
            shellInserts += countEvents(game, EventKind::ShellInsert);
            ++ticks;
        }
        CHECK_FALSE(game.state().weapon.reloading);
        CHECK(shellInserts == 0);
        CHECK(std::abs(ticks - seconds(game.weapon().reloadTime)) <= 2);
        CHECK(game.state().weapon.ammo == 6);
        CHECK(game.state().weapon.ammoLeft == 6);
        CHECK(game.state().weapon.reserve == resBefore - 3);
    }
}

TEST_CASE("Akimbo: Co-op Last-Stand uses single pistol and Hardcore downed firing causes no friendly fire") {
    auto values = valuesWith([](Values& v) {
        v.handGrenade.fragCount = 5;
        v.frag.damage = 1200.0f;
        v.frag.radius = 0.8f;
        v.frag.selfDamageFactor = 1.0f;
        v.pistol.hipSpread = 0.001f;
        v.pistol.adsSpread = 0.001f;
    });

    Loadout loAkimbo;
    loAkimbo.primary = WeaponClass::AssaultRifle;
    loAkimbo.secondary = WeaponClass::Pistol;
    loAkimbo.buildOf(WeaponClass::Pistol).in(Slot::ConversionKit) = "akimbo";

    Loadout loMate;
    loMate.primary = WeaponClass::AssaultRifle;
    loMate.secondary = WeaponClass::Pistol;

    Map map = buildEmptyMap();
    map.waves = true;
    Game game(map, values, 141, loAkimbo);
    game.enableCoop(true);
    game.setHardcore(true);
    REQUIRE(game.addCoopPlayer(0, "AkimboDown", loAkimbo));
    REQUIRE(game.addCoopPlayer(1, "Teammate", loMate));
    game.stopWaves();

    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    std::array<Input, MAX_COOP_PLAYERS> inputs{};

    // Keep players separated while player 0 cooks a tight frag grenade to go downed.
    game.teleportCoopPlayer(0, {0.0f, 0.0f, 0.0f}, 0.0f);
    game.teleportCoopPlayer(1, {0.0f, 0.0f, 12.0f}, PI);
    for (int round = 0; round < 3 && !game.stateForPlayer(0).player.downed; ++round) {
        inputs[0].buttons = BTN_GRENADE;
        for (int t = 0; t < 210 && !game.stateForPlayer(0).player.downed; ++t) {
            game.stepCoop(inputs, active);
        }
        inputs[0].buttons = 0;
        game.stepCoop(inputs, active);
    }

    const GameState sDown = game.stateForPlayer(0);
    REQUIRE(sDown.player.downed);
    REQUIRE_FALSE(game.stateForPlayer(1).player.downed);
    // Co-op Last-Stand disables Akimbo and equips a single-handed pistol.
    CHECK(sDown.activeWeapon == 1);
    CHECK(sDown.weapon.weaponClass == static_cast<int>(WeaponClass::Pistol));
    CHECK_FALSE(sDown.weapon.akimbo);
    CHECK(sDown.weapon.ammoLeft == 0);

    // Move teammate directly in front of downed player 0 in Hardcore Co-op and shoot directly at them:
    // downed firing MUST NOT deal friendly fire!
    const Vec3 p0 = sDown.player.pos;
    game.teleportCoopPlayer(1, p0 + Vec3{0.0f, 0.0f, 3.0f}, PI);
    inputs[0].yaw = 0.0f;
    inputs[0].pitch = 0.10f; // aimed straight at standing teammate's chest at 3 m
    inputs[1].yaw = PI;
    inputs[1].pitch = 0.0f;
    game.stepCoop(inputs, active);

    const float mateHpBefore = game.stateForPlayer(1).player.health;
    const float mateArmorBefore = game.stateForPlayer(1).player.armor;
    const int shotsBefore = game.stateForPlayer(0).weapon.shotNumber;
    for (int i = 0; i < 4; ++i) {
        inputs[0].buttons = BTN_FIRE;
        game.stepCoop(inputs, active);
        inputs[0].buttons = 0;
        for (int k = 0; k < 10; ++k) game.stepCoop(inputs, active);
    }
    CHECK(game.stateForPlayer(0).weapon.shotNumber > shotsBefore);
    CHECK(game.stateForPlayer(1).player.health == doctest::Approx(mateHpBefore));
    CHECK(game.stateForPlayer(1).player.armor == doctest::Approx(mateArmorBefore));
    CHECK_FALSE(game.stateForPlayer(1).player.downed);

    // Revive player 0 -> Akimbo is cleanly restored on the secondary pistol.
    game.teleportCoopPlayer(1, p0 + Vec3{0.0f, 0.0f, 1.2f}, PI);
    inputs[1].buttons = BTN_PLATE;
    for (int t = 0; t < 240 && game.stateForPlayer(0).player.downed; ++t) {
        game.stepCoop(inputs, active);
    }
    inputs[1].buttons = 0;
    REQUIRE_FALSE(game.stateForPlayer(0).player.downed);
    inputs[0].buttons = BTN_WEAPON_2;
    game.stepCoop(inputs, active);
    inputs[0].buttons = 0;
    for (int t = 0; t < 60; ++t) game.stepCoop(inputs, active);
    CHECK(game.stateForPlayer(0).weapon.weaponClass == static_cast<int>(WeaponClass::Pistol));
    CHECK(game.stateForPlayer(0).weapon.akimbo);
}

TEST_CASE("Akimbo: 1v1 PvP applies akimbo_damage_factor to Akimbo bullet hits") {
    auto values = valuesWith([](Values& v) {
        v.smg.hipSpread = 0.001f;
        v.smg.adsSpread = 0.001f;
    });

    auto measurePvpBodyDamage = [&](bool akimbo) {
        Loadout alpha;
        alpha.primary = WeaponClass::Smg;
        alpha.secondary = WeaponClass::Pistol;
        if (akimbo) alpha.buildOf(WeaponClass::Smg).in(Slot::ConversionKit) = "akimbo";
        Loadout bravo;
        bravo.primary = WeaponClass::AssaultRifle;
        bravo.secondary = WeaponClass::Pistol;

        Game g(buildKillhouseMap(), values, 202, alpha);
        g.enableCoop(true);
        g.enablePvp1v1(false);
        REQUIRE(g.addCoopPlayer(0, "Alpha", alpha));
        REQUIRE(g.addCoopPlayer(1, "Bravo", bravo));
        g.startPvpMatch();

        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        for (int i = 0; i < 220 && g.stateForPlayer(0).pvp.phase == PvpPhase::Freeze; ++i) {
            g.stepCoop(inp, active);
        }
        REQUIRE(g.stateForPlayer(0).pvp.phase == PvpPhase::Combat);
        REQUIRE(g.stateForPlayer(0).weapon.akimbo == akimbo);

        g.teleportCoopPlayer(0, {0.0f, 0.0f, -8.5f}, 0.0f);
        g.teleportCoopPlayer(1, {0.0f, 0.0f, -4.0f}, PI);
        inp[0].yaw = 0.0f;
        inp[0].pitch = -0.06f; // chest level at 4.5 m
        inp[1].yaw = PI;
        inp[1].pitch = 0.0f;
        g.stepCoop(inp, active);

        inp[0].buttons = BTN_FIRE;
        g.stepCoop(inp, active);
        inp[0].buttons = 0;
        g.stepCoop(inp, active);
        return values->pvp.maxHealth - g.stateForPlayer(1).player.health;
    };

    const float dmgSingle = measurePvpBodyDamage(false);
    const float dmgAkimbo = measurePvpBodyDamage(true);
    REQUIRE(dmgSingle > 10.0f);
    REQUIRE(dmgAkimbo > 5.0f);
    CHECK(dmgAkimbo == doctest::Approx(dmgSingle * values->pvp.akimboDamageFactor).epsilon(0.02));
}

TEST_CASE("Akimbo: deterministic simulation produces identical state and checksum across runs") {
    Loadout lo;
    lo.primary = WeaponClass::Smg;
    lo.secondary = WeaponClass::Pistol;
    lo.buildOf(WeaponClass::Smg).in(Slot::ConversionKit) = "akimbo";

    Map map = buildEmptyMap();
    map.waves = true;
    Game a(map, baseValues(), 9001, lo);
    Game b(map, baseValues(), 9001, lo);
    a.stopWaves();
    b.stopWaves();

    for (int t = 0; t < 240; ++t) {
        Input in{};
        if (t < 30) in.buttons = BTN_FIRE;
        else if (t < 60) in.buttons = BTN_AIM;
        else if (t < 95) in.buttons = BTN_FIRE | BTN_AIM | BTN_RIGHT;
        else if (t == 110) in.buttons = BTN_RELOAD;
        else if (t >= 200 && t < 220) in.buttons = BTN_FIRE | BTN_AIM;
        a.step(in);
        b.step(in);
    }
    CHECK(a.checksum() == b.checksum());
    CHECK(a.state().weapon.akimbo);
    CHECK(a.state().weapon.ammo == b.state().weapon.ammo);
    CHECK(a.state().weapon.ammoLeft == b.state().weapon.ammoLeft);
    CHECK(a.state().weapon.shotNumber == b.state().weapon.shotNumber);
    CHECK(a.state().weapon.shotNumberLeft == b.state().weapon.shotNumberLeft);
    CHECK(a.state().weapon.reserve == b.state().weapon.reserve);
    CHECK(a.state().weapon.shotNumber > 0);
    CHECK(a.state().weapon.shotNumberLeft > 0);
}

TEST_CASE("5 new weapons (Mk 14 EBR, FN FAL, Barrett M82A1, PKP Pecheneg, MG4): categories, stats & fire modes") {
    const Values& values = *baseValues();

    // 1. Mk 14 EBR (7.62x51mm DMR, semi/auto, 20-rd mag)
    {
        const WeaponClass wc = WeaponClass::Mk14Ebr;
        CHECK(weaponId(wc) == std::string("mk14_ebr"));
        CHECK(weaponFromId("mk14_ebr") == wc);
        CHECK(weaponCategory(wc) == WeaponCategory::Dmr);
        CHECK(isPrimaryWeapon(wc));
        const WeaponValues& w = values.baseWeapon(wc);
        CHECK(w.name == "Mk 14 EBR");
        CHECK(w.magazine == 20);
        CHECK(w.defaultFireMode() == FIRE_MODE_SEMI);
        CHECK(w.hasFireMode(FIRE_MODE_AUTO));
        CHECK(w.rangeFull > values.dmr.rangeFull);
    }

    // 2. FN FAL (7.62x51mm classic DMR/battle rifle, semi/auto, 20-rd mag)
    {
        const WeaponClass wc = WeaponClass::FnFal;
        CHECK(weaponId(wc) == std::string("fn_fal"));
        CHECK(weaponFromId("fn_fal") == wc);
        CHECK(weaponCategory(wc) == WeaponCategory::Dmr);
        CHECK(isPrimaryWeapon(wc));
        const WeaponValues& w = values.baseWeapon(wc);
        CHECK(w.name == "FN FAL");
        CHECK(w.magazine == 20);
        CHECK(w.defaultFireMode() == FIRE_MODE_SEMI);
        CHECK(w.hasFireMode(FIRE_MODE_AUTO));
        CHECK(w.fireRate > values.mk14Ebr.fireRate);
        CHECK(w.weightKg < values.mk14Ebr.weightKg);
    }

    // 3. Barrett M82A1 (.50 BMG semi-auto anti-materiel sniper, 10-rd mag, built-in 8x scope)
    {
        const WeaponClass wc = WeaponClass::BarrettM82;
        CHECK(weaponId(wc) == std::string("barrett_m82"));
        CHECK(weaponFromId("barrett_m82") == wc);
        CHECK(weaponCategory(wc) == WeaponCategory::SniperRifles);
        CHECK(isPrimaryWeapon(wc));
        const WeaponValues& w = values.baseWeapon(wc);
        CHECK(w.name == "Barrett M82A1");
        CHECK(w.magazine == 10);
        CHECK_FALSE(w.automatic);
        CHECK_FALSE(w.pumpAction);
        CHECK(w.optic == OpticKind::Scope);
        CHECK(w.zoom == doctest::Approx(8.0f));
        CHECK(w.damage > values.sniper.damage);
        CHECK(w.penetration > values.sniper.penetration);
        CHECK(w.enemyPenetration == 2);
        CHECK(w.weightKg > values.sniper.weightKg);
        CHECK(w.recoilUp > values.sniper.recoilUp);
    }

    // 4. PKP Pecheneg (7.62x54mmR heavy belt-fed LMG, auto, 100-rd box, harder-hitting & slower RoF than M249)
    {
        const WeaponClass wc = WeaponClass::PkpPecheneg;
        CHECK(weaponId(wc) == std::string("pkp_pecheneg"));
        CHECK(weaponFromId("pkp_pecheneg") == wc);
        CHECK(weaponCategory(wc) == WeaponCategory::Lmgs);
        CHECK(isPrimaryWeapon(wc));
        const WeaponValues& w = values.baseWeapon(wc);
        CHECK(w.name == "PKP Pecheneg");
        CHECK(w.magazine == 100);
        CHECK(w.automatic);
        CHECK(w.fireModeCount == 1);
        CHECK(w.damage > values.lmg.damage);
        CHECK(w.fireRate < values.lmg.fireRate);
        CHECK(w.weightKg > values.lmg.weightKg);
    }

    // 5. MG4 (5.56mm NATO agile belt-fed LMG, auto, 100-rd pouch, faster RoF & lighter than M249)
    {
        const WeaponClass wc = WeaponClass::Mg4;
        CHECK(weaponId(wc) == std::string("mg4"));
        CHECK(weaponFromId("mg4") == wc);
        CHECK(weaponCategory(wc) == WeaponCategory::Lmgs);
        CHECK(isPrimaryWeapon(wc));
        const WeaponValues& w = values.baseWeapon(wc);
        CHECK(w.name == "MG4");
        CHECK(w.magazine == 100);
        CHECK(w.automatic);
        CHECK(w.fireModeCount == 1);
        CHECK(w.fireRate > values.lmg.fireRate);
        CHECK(w.weightKg < values.lmg.weightKg);
        CHECK(w.adsTime < values.lmg.adsTime);
        CHECK(w.moveSpeedFactor > values.lmg.moveSpeedFactor);
    }
}
