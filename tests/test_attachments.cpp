// Tests for the attachment system (M2, PLAN.md section 5):
// Every effect of every part is measured in the running game core.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"
#include "core/progress.h"
#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

const float DT = static_cast<float>(TICK_DURATION);
const Vec3 CHEST{0.0f, 1.25f, 0.0f};
const Vec3 HEAD{0.0f, 1.66f, 0.0f};

template <typename Change>
std::shared_ptr<const Values> valuesWith(Change change) {
    Values values = *loadTestValues();
    values.soldier.count = 0;
    change(values);
    return std::make_shared<const Values>(values);
}

std::shared_ptr<const Values> baseValues() {
    static const std::shared_ptr<const Values> values = valuesWith([](Values&) {});
    return values;
}

// A build from the given part IDs (each goes into its own slot).
Build buildWith(const Values& values, std::initializer_list<const char*> ids,
                      WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    Build build;
    for (const char* id : ids) {
        const AttachmentValues* a = findAttachment(values, id, weaponClass);
        REQUIRE_MESSAGE(a != nullptr, "Missing attachment in attachments.toml: " << id << " on " << weaponId(weaponClass));
        build.in(a->slot) = id;
    }
    return build;
}

const AttachmentValues& part(const Values& values, const char* id,
                             WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    const AttachmentValues* a = findAttachment(values, id, weaponClass);
    REQUIRE_MESSAGE(a != nullptr, "Missing attachment in attachments.toml: " << id << " on " << weaponId(weaponClass));
    return *a;
}

// A loadout containing this weapon (with this build) in its proper slot.
Loadout loadoutWith(WeaponClass weaponClass, const Build& build) {
    return loadoutWithWeapon(weaponClass, build);
}

// All weapons: large magazine so measurements are not interrupted by reloading,
// and shotguns with near-zero spread so all pellets hit the same part.
void forMeasurements(Values& w) {
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        WeaponValues& g = w.baseWeapon(static_cast<WeaponClass>(i));
        g.magazine = 300;
        if (g.pellets > 1) g.pelletSpread = 0.005f;
    }
}

// Empty area with dummies. Player starts at origin facing +Z.
Map mapWithDummies(std::initializer_list<DummySpot> dummies) {
    Map map = buildEmptyMap();
    for (const DummySpot& p : dummies) map.dummies.push_back(p);
    return map;
}

// Aims down sights at a point and fires exactly one shot.
void shootAt(Game& game, Vec3 point) {
    const AimAngles aim = aimAt(game, point);
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
}

// Fires: full-auto for automatic weapons, otherwise clicked as fast as possible (every other tick).
std::uint32_t fireButton(const Game& game, int tick) {
    if (game.weapon().automatic || game.state().weapon.fireMode == FIRE_MODE_AUTO) return BTN_FIRE;
    return (tick % 2 == 0) ? BTN_FIRE : 0u;
}

// Recoil after six hipfire shots (up and side, radians).
// Recovery is almost disabled for measurement so only total climb counts.
struct RecoilMeasure {
    float up = 0.0f, side = 0.0f;
};
RecoilMeasure measureRecoil(const Build& build, std::uint32_t extraButtons = 0, int preTicks = 0,
                            WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    const auto values = valuesWith([](Values& w) {
        forMeasurements(w);
        for (int i = 0; i < WEAPON_COUNT; ++i) w.baseWeapon(static_cast<WeaponClass>(i)).recoilRecovery = 0.0001f;
    });
    Game game(buildEmptyMap(), values, 1, loadoutWith(weaponClass, build));
    REQUIRE(equipWeapon(game, weaponClass));
    runTicks(game, extraButtons, preTicks);
    for (int tick = 0; (game.state().weapon.shotNumber + game.state().weapon.shotNumberLeft) < 6 && tick < 3000; ++tick) {
        game.step({fireButton(game, tick) | extraButtons, 0.0f, 0.0f});
    }
    runTicks(game, extraButtons, 18); // last impulse arrives
    const float side = game.weapon().akimbo ? game.state().player.recoilYaw : -game.state().player.recoilYaw;
    return {game.state().player.recoilPitch, side};
}

// Shots in three seconds of sustained fire (or fast clicking).
int measureShots(const Build& build, WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    const auto values = valuesWith([](Values& w) { forMeasurements(w); });
    Game game(buildEmptyMap(), values, 1, loadoutWith(weaponClass, build));
    REQUIRE(equipWeapon(game, weaponClass));
    for (int tick = 0; tick < 180; ++tick) game.step({fireButton(game, tick), 0.0f, 0.0f});
    return game.state().weapon.shotNumber;
}

// Ticks between the first and second shot when clicking every other tick
// (for weapons that fire one shot per click).
int measureShotInterval(const Build& build, WeaponClass weaponClass) {
    const auto values = valuesWith([](Values& w) { forMeasurements(w); });
    Game game(buildEmptyMap(), values, 1, loadoutWith(weaponClass, build));
    REQUIRE(equipWeapon(game, weaponClass));
    int first = -1;
    for (int tick = 0; tick < 600; ++tick) {
        // Alternating press and release yields a click every other tick;
        // in between, a click is buffered until the weapon can fire again.
        game.step({(tick % 2 == 0) ? BTN_FIRE : 0u, 0.0f, 0.0f});
        const int n = game.state().weapon.shotNumber;
        if (n == 1 && first < 0) first = tick;
        if (n == 2) return tick - first;
    }
    return -1;
}

// Ticks from pressing R until the magazine is full again.
int measureReload(Game& game) {
    game.step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(game, 0, 60); // shotgun pumps first
    int ticks = 0;
    game.step({BTN_RELOAD, 0.0f, 0.0f}); // reload starts on this tick
    while (game.state().weapon.reloading && ticks < 2000) {
        game.step({0, 0.0f, 0.0f});
        ++ticks;
    }
    return ticks;
}

int measureAds(const Build& build, WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
    REQUIRE(equipWeapon(game, weaponClass));
    int ticks = 0;
    while (game.state().player.adsRatio < 1.0f && ticks < 2000) {
        game.step({BTN_AIM, 0.0f, 0.0f});
        ++ticks;
    }
    return ticks;
}

int measureSprintToFire(const Build& build, WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
    REQUIRE(equipWeapon(game, weaponClass));
    runTicks(game, BTN_FORWARD | BTN_SPRINT, 90);
    int ticks = 0;
    while ((game.state().weapon.shotNumber + game.state().weapon.shotNumberLeft) == 0 && ticks < 2000) {
        game.step({BTN_FORWARD | BTN_SPRINT | BTN_FIRE, 0.0f, 0.0f});
        ++ticks;
    }
    return ticks;
}

float measureWalkSpeed(const Build& build, WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
    REQUIRE(equipWeapon(game, weaponClass));
    runTicks(game, BTN_FORWARD, 120);
    return flatSpeed(game);
}

// Damage of a chest hit on a dummy (shotgun: all pellets combined).
float measureDamage(const Build& build, float distance, bool armored,
                    WeaponClass weaponClass = WeaponClass::AssaultRifle) {
    const auto values = valuesWith([](Values& w) {
        w.dummy.health = 10000.0f;
        forMeasurements(w);
    });
    const Vec3 pos{0.0f, 0.0f, distance};
    Game game(mapWithDummies({{pos, PI, armored}}), values, 1, loadoutWith(weaponClass, build));
    REQUIRE(equipWeapon(game, weaponClass));
    shootAt(game, pos + CHEST);
    return 10000.0f - game.state().soldiers[0].health;
}

// How a part's weight slows the weapon.
float weightFactor(float perKg, float weight) {
    return 1.0f + perKg * weight;
}

} // namespace

// ---------------------------------------------------------------------------
// The config file
// ---------------------------------------------------------------------------

TEST_CASE("Attachments: file contains 53 parts plus cosmetics across all 13 slots for assault rifle") {
    const Values& values = *baseValues();
    // 53 parts (incl. 7 lightweight & mobility parts, 3 triggers, 2 conversion kits, 9 new attachments), 53 camos, 11 charms.
    CHECK(partsFor(values, WeaponClass::AssaultRifle).size() == 117);
    std::map<Slot, int> perSlot;
    for (const AttachmentValues* a : partsFor(values, WeaponClass::AssaultRifle)) ++perSlot[a->slot];
    CHECK(perSlot.size() == SLOT_COUNT);
    CHECK(perSlot[Slot::Optic] == 7);
    CHECK(perSlot[Slot::Muzzle] == 6);
    CHECK(perSlot[Slot::Barrel] == 4);
    CHECK(perSlot[Slot::Underbarrel] == 8);
    CHECK(perSlot[Slot::Magazine] == 5);
    CHECK(perSlot[Slot::Ammo] == 6);
    CHECK(perSlot[Slot::Stock] == 4);
    CHECK(perSlot[Slot::Grip] == 4);
    CHECK(perSlot[Slot::SideRail] == 4);
    CHECK(perSlot[Slot::Trigger] == 3);
    CHECK(perSlot[Slot::ConversionKit] == 2);
    CHECK(perSlot[Slot::Cosmetic] == 53);
    CHECK(perSlot[Slot::Charm] == 11);
    for (const AttachmentValues& a : values.attachments) {
        CAPTURE(a.id);
        CAPTURE(weaponId(a.weaponClass));
        CHECK_FALSE(a.name.empty());
        CHECK_FALSE(a.description.empty());
        CHECK_FALSE(a.model.empty()); // every part is visible on the weapon
    }
}

TEST_CASE("Attachments: SMG 50, Shotgun 42, Pistol 33, and Kar98k 43 parts (plus cosmetics)") {
    const Values& values = *baseValues();
    auto withoutCosmetics = [&](WeaponClass k) {
        int n = 0;
        for (const AttachmentValues* a : partsFor(values, k)) n += isCosmeticSlot(a->slot) ? 0 : 1;
        return n;
    };
    CHECK(withoutCosmetics(WeaponClass::AssaultRifle) == 53);
    CHECK(withoutCosmetics(WeaponClass::Smg) == 50);
    CHECK(withoutCosmetics(WeaponClass::Shotgun) == 42);
    CHECK(withoutCosmetics(WeaponClass::Pistol) == 33);
    CHECK(withoutCosmetics(WeaponClass::Browning725) == 41);
    CHECK(withoutCosmetics(WeaponClass::Kar98k) == 43);
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        CHECK(partsFor(values, static_cast<WeaponClass>(i)).size() - withoutCosmetics(static_cast<WeaponClass>(i)) == 64);
    }
    // Pistol has no underbarrel slot; Kar98k has no magazine slot; fire_mode_conversion has been removed completely.
    CHECK_FALSE(hasSlot(values, WeaponClass::Pistol, Slot::Underbarrel));
    CHECK_FALSE(hasSlot(values, WeaponClass::Kar98k, Slot::Magazine));
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        CHECK(findAttachment(values, "fire_mode_conversion", static_cast<WeaponClass>(i)) == nullptr);
    }
    CHECK(findAttachment(values, "scope_8x", WeaponClass::Smg) == nullptr);
    CHECK(findAttachment(values, "bipod", WeaponClass::Smg) == nullptr);
    CHECK(findAttachment(values, "grenade_launcher", WeaponClass::Smg) == nullptr);
    // Parts exclusive to one weapon.
    for (const char* id : {"choke_tight", "choke_wide", "tube_extension", "shell_holder", "slug",
                           "dragons_breath", "flechette", "semi_auto_conversion"}) {
        CAPTURE(id);
        CHECK(findAttachment(values, id, WeaponClass::Shotgun) != nullptr);
        CHECK(findAttachment(values, id, WeaponClass::AssaultRifle) == nullptr);
    }
    for (const char* id : {"shoulder_stock", "carbine_kit"}) {
        CAPTURE(id);
        CHECK(findAttachment(values, id, WeaponClass::Pistol) != nullptr);
        CHECK(findAttachment(values, id, WeaponClass::AssaultRifle) == nullptr);
    }
    CHECK(findAttachment(values, "full_auto_conversion", WeaponClass::Pistol) == nullptr);
    CHECK(findAttachment(values, "full_auto_conversion", WeaponClass::Dmr) != nullptr);
    // Per-weapon overrides (subsections like [mag_extended.smg]) take effect.
    CHECK(part(values, "mag_extended", WeaponClass::Smg).magazine != part(values, "mag_extended").magazine);
    CHECK(part(values, "mag_extended", WeaponClass::Pistol).magazine != part(values, "mag_extended").magazine);
    CHECK(part(values, "caliber_conversion", WeaponClass::Smg).name != part(values, "caliber_conversion").name);
    CHECK(part(values, "red_dot", WeaponClass::Pistol).model == "red_dot_mini");
    CHECK(part(values, "red_dot").model == "red_dot");
}

TEST_CASE("Attachments: every part has at least one advantage (except cosmetics)") {
    for (const AttachmentValues& a : baseValues()->attachments) {
        CAPTURE(a.id);
        CAPTURE(weaponId(a.weaponClass));
        if (isCosmeticSlot(a.slot)) {
            CHECK(a.weightKg == 0.0f); // cosmetics change nothing
            CHECK(computeWeapon(*baseValues(), buildWith(*baseValues(), {a.id.c_str()}, a.weaponClass), a.weaponClass).adsTime ==
                  baseValues()->baseWeapon(a.weaponClass).adsTime);
        } else {
            CHECK(hasAdvantage(a));
        }
    }
}

TEST_CASE("Attachments: typos in the file are rejected with a clear message") {
    const std::string player = readConfigFile("player.toml"), weapons = readConfigFile("weapons.toml");
    const std::string enemies = readConfigFile("enemies.toml"), good = readConfigFile("attachments.toml");
    std::string err;
    REQUIRE(loadValuesFromText(player, weapons, enemies, good, &err).has_value());

    auto loadWith = [&](const std::string& extra) {
        err.clear();
        return loadValuesFromText(player, weapons, enemies, good + extra, &err).has_value();
    };
    const std::string w = "weapons = [\"assault_rifle\"]\n";
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzle\"\n" + w + "recoil_up_typo = -0.1\n")); // key typo
    CHECK(err.find("recoil_up_typo") != std::string::npos);
    CHECK(err.find("[broken]") != std::string::npos);
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzl\"\n" + w)); // unknown slot
    CHECK(err.find("muzzl") != std::string::npos);
    CHECK_FALSE(loadWith("\n[broken]\nslot = \"muzzle\"\n" + w)); // missing name
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzle\"\n" + w + "damage = 99\n")); // out of range
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzle\"\n" + w + "optic = \"holo\"\n")); // optic in wrong slot
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"cosmetic\"\n" + w + "color = \"green\"\n"));
    // M4: weapon list missing, names an unknown weapon, or an override does not match.
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzle\"\nrecoil_up = -0.1\n"));
    CHECK(err.find("weapons") != std::string::npos);
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzle\"\nweapons = [\"bazooka\"]\nrecoil_up = -0.1\n"));
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzle\"\n" + w + "recoil_up = -0.1\n[broken.pistol]\nrecoil_up = -0.2\n"));
    CHECK_FALSE(loadWith("\n[broken]\nname = \"X\"\nslot = \"muzzle\"\n" + w + "recoil_up = -0.1\n[broken.assault_rifle]\nrecoil_up_typo = -0.2\n"));
    CHECK(err.find("broken.assault_rifle") != std::string::npos);
}

TEST_CASE("Attachments: a new section in the file is a new part without changing code") {
    const std::string extra = "\n[testbrake]\nname = \"Testbrake\"\nslot = \"muzzle\"\nweapons = [\"assault_rifle\", \"pistol\"]\n"
                              "recoil_up = -0.40\nweight_kg = 0.5\n[testbrake.pistol]\nrecoil_up = -0.20\n";
    std::string err;
    auto loaded = loadValuesFromText(readConfigFile("player.toml"), readConfigFile("weapons.toml"), readConfigFile("enemies.toml"),
                                     readConfigFile("attachments.toml") + extra, &err);
    REQUIRE_MESSAGE(loaded.has_value(), err);
    loaded->soldier.count = 0;
    const auto values = std::make_shared<const Values>(*loaded);
    CHECK(partsFor(*values, WeaponClass::AssaultRifle).size() == 118);
    CHECK(partsFor(*values, WeaponClass::AssaultRifle).back()->id == "testbrake"); // order as in file

    const WeaponValues naked = computeWeapon(*values, Build{});
    const WeaponValues with = computeWeapon(*values, buildWith(*values, {"testbrake"}));
    CHECK(with.recoilUp == doctest::Approx(naked.recoilUp * 0.6f));
    CHECK(with.totalWeight == doctest::Approx(naked.totalWeight + 0.5f));
    // On pistol, the override from [testbrake.pistol] applies, weight from the main section.
    const WeaponClass P = WeaponClass::Pistol;
    const WeaponValues pistol = computeWeapon(*values, buildWith(*values, {"testbrake"}, P), P);
    CHECK(pistol.recoilUp == doctest::Approx(values->pistol.recoilUp * 0.8f));
    CHECK(pistol.totalWeight == doctest::Approx(values->pistol.weightKg + 0.5f));
}

// ---------------------------------------------------------------------------
// Every number of every part, measured in the running game
// ---------------------------------------------------------------------------

// Measures every effect of every part of a weapon in the running game. Returns
// how many effects were measured.
int checkAllParts(WeaponClass weaponClass) {
    const Values& values = *baseValues();
    const WeaponValues& base = values.baseWeapon(weaponClass);
    const WeightValues& gw = values.weight;
    const float pellets = static_cast<float>(base.pellets);

    // Measurements of the naked weapon.
    const Build naked;
    const RecoilMeasure recNaked = measureRecoil(naked, 0, 0, weaponClass);
    const int shotsNaked = measureShots(naked, weaponClass);
    const float speedNaked = measureWalkSpeed(naked, weaponClass);
    const float dmgClose = measureDamage(naked, 3.0f, false, weaponClass);
    const float dmgArmored = measureDamage(naked, 3.0f, true, weaponClass);
    REQUIRE(recNaked.up > 0.0f);
    CHECK(dmgClose == doctest::Approx(base.damage * pellets * base.bodyFactor));
    CHECK(dmgArmored == doctest::Approx(dmgClose * values.dummy.armorFactor));
    CHECK(std::abs(measureAds(naked, weaponClass) - seconds(base.adsTime)) <= 1);
    // Distance in the damage falloff of the naked weapon (for range).
    // (The empty test map only reaches 40 m.)
    const float falloffPos = std::min(base.rangeFull + 0.6f * (base.rangeMin - base.rangeFull), 36.0f);
    // The bullet hits the chest slightly in front of the dummy's center. How far exactly
    // is shown by the naked weapon's damage falloff; expectations use that.
    const float ratioNaked = (1.0f - measureDamage(naked, falloffPos, false, weaponClass) / dmgClose) /
                             (1.0f - base.minDamageFactor);
    const float hitDistance = base.rangeFull + ratioNaked * (base.rangeMin - base.rangeFull);
    REQUIRE(ratioNaked > 0.05f);
    REQUIRE(ratioNaked < 0.95f);

    int checked = 0;
    for (const AttachmentValues* p : partsFor(values, weaponClass)) {
        const AttachmentValues& a = *p;
        CAPTURE(a.id);
        const Build build = buildWith(values, {a.id.c_str()}, weaponClass);
        const WeaponValues w = computeWeapon(values, build, weaponClass);
        // Parts that combine pellets (slug) redistribute damage.
        const float pelletFactor = a.pellets > 0 ? pellets / static_cast<float>(a.pellets) : 1.0f;
        CHECK(w.totalWeight == doctest::Approx(base.weightKg + a.weightKg));

        if (a.recoilUp != 0.0f || a.recoilSide != 0.0f) {
            const RecoilMeasure r = measureRecoil(build, 0, 0, weaponClass);
            CHECK(r.up == doctest::Approx(recNaked.up * (1.0f + a.recoilUp)).epsilon(0.01));
            // For semi-auto weapons the lateral pattern depends on shot cadence;
            // if the part changes fire rate, only the computed value is checked.
            if (base.automatic || a.fireRate == 0.0f) {
                CHECK(r.side == doctest::Approx(recNaked.side * (1.0f + a.recoilSide)).epsilon(0.01).scale(0.01));
            } else {
                CHECK(w.recoilSide == doctest::Approx(base.recoilSide * (1.0f + a.recoilSide)));
            }
            ++checked;
        }
        // A pistol's fire rate depends on clicking; its full-auto conversion is tested separately.
        if (a.fireRate != 0.0f && base.automatic) {
            const float expected = static_cast<float>(shotsNaked) * (1.0f + a.fireRate);
            CHECK(std::fabs(static_cast<float>(measureShots(build, weaponClass)) - expected) <= 1.01f);
            ++checked;
        } else if (a.fireRate != 0.0f) {
            // Semi-auto: interval between two shots is at least 60 / fireRate.
            const float interval = 60.0f / (base.fireRate * (1.0f + a.fireRate));
            const int ticks = measureShotInterval(build, weaponClass);
            CHECK(ticks >= seconds(interval) - 1);
            CHECK(ticks <= seconds(interval) + 2);
            CHECK(w.fireRate == doctest::Approx(base.fireRate * (1.0f + a.fireRate)));
            ++checked;
        }
        if (a.magazine != 0.0f) {
            Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
            REQUIRE(equipWeapon(game, weaponClass));
            CHECK(game.state().weapon.ammo ==
                  static_cast<int>(std::lround(static_cast<float>(base.magazine) * (1.0f + a.magazine))));
            CHECK(game.state().weapon.magazine == game.state().weapon.ammo);
            ++checked;
        }
        if (a.reloadTime != 0.0f) {
            Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
            REQUIRE(equipWeapon(game, weaponClass));
            // Shotgun: reload one shell (one shot was fired).
            const int expected = seconds(base.reloadTime * (1.0f + a.reloadTime));
            CHECK(std::abs(measureReload(game) - expected) <= 1);
            ++checked;
        }
        if (a.adsTime != 0.0f || a.weightKg != 0.0f) {
            const float time = base.adsTime * (1.0f + a.adsTime) * weightFactor(gw.adsTimePerKg, a.weightKg);
            CHECK(w.adsTime == doctest::Approx(time));
            if (a.akimbo) {
                Game g(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
                REQUIRE(equipWeapon(g, weaponClass));
                runTicks(g, BTN_AIM, 20);
                CHECK(g.state().player.adsRatio == doctest::Approx(0.0f));
            } else {
                CHECK(std::abs(measureAds(build, weaponClass) - seconds(time)) <= 1);
            }
            ++checked;
        }
        if (a.sprintToFire != 0.0f || a.weightKg != 0.0f) {
            const float time =
                base.sprintToFire * (1.0f + a.sprintToFire) * weightFactor(gw.sprintToFirePerKg, a.weightKg);
            CHECK(w.sprintToFire == doctest::Approx(time));
            const int ticks = measureSprintToFire(build, weaponClass);
            CHECK(ticks >= seconds(time));
            CHECK(ticks <= seconds(time) + 2);
            ++checked;
        }
        if (a.moveSpeed != 0.0f || a.weightKg != 0.0f) {
            const float expected = speedNaked * (1.0f + a.moveSpeed) * (1.0f - gw.moveSpeedPerKg * a.weightKg);
            CHECK(measureWalkSpeed(build, weaponClass) == doctest::Approx(expected).epsilon(0.005));
            ++checked;
        }
        if (a.hipSpread != 0.0f || a.adsSpread != 0.0f) {
            Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
            REQUIRE(equipWeapon(game, weaponClass));
            runTicks(game, 0, 5);
            CHECK(game.state().weapon.spreadDeg == doctest::Approx(base.hipSpread * (1.0f + a.hipSpread)));
            if (!a.akimbo) {
                runTicks(game, BTN_AIM, seconds(w.adsTime) + 3);
                CHECK(game.state().weapon.spreadDeg == doctest::Approx(base.adsSpread * (1.0f + a.adsSpread)));
            }
            ++checked;
        }
        if (a.damage != 0.0f || a.damageUnarmored != 0.0f || a.damageArmored != 0.0f) {
            // Incendiary ammo: on the hit tick the target already burns for one tick.
            const float burn = a.burnDuration > 0.0f ? a.burnDamagePerSec * DT : 0.0f;
            const float factor = (1.0f + a.damage) * pelletFactor;
            CHECK(measureDamage(build, 3.0f, false, weaponClass) ==
                  doctest::Approx(dmgClose * factor / pelletFactor * (1.0f + a.damageUnarmored) + burn).epsilon(0.001));
            CHECK(measureDamage(build, 3.0f, true, weaponClass) ==
                  doctest::Approx(dmgArmored * factor / pelletFactor * (1.0f + a.damageArmored) + burn).epsilon(0.001));
            ++checked;
        }
        if (a.range != 0.0f) {
            const float full = base.rangeFull * (1.0f + a.range), min = base.rangeMin * (1.0f + a.range);
            const float ratio = std::clamp((hitDistance - full) / (min - full), 0.0f, 1.0f);
            const float expected = dmgClose * (1.0f + a.damage) * lerp(1.0f, base.minDamageFactor, ratio);
            const float burn = a.burnDuration > 0.0f ? a.burnDamagePerSec * DT : 0.0f;
            CHECK(measureDamage(build, falloffPos, false, weaponClass) == doctest::Approx(expected + burn).epsilon(0.002));
            CHECK((measureDamage(build, falloffPos, false, weaponClass) > measureDamage(naked, falloffPos, false, weaponClass)) ==
                  (a.range > 0.0f));
            ++checked;
        }
        if (a.loudness != 0.0f) {
            CHECK(w.loudness == doctest::Approx(base.loudness * (1.0f + a.loudness)));
            ++checked;
        }
        if (a.penetration > 0.0f) {
            CHECK(w.penetration == doctest::Approx(base.penetration + a.penetration));
            ++checked;
        }
        if (a.zoom > 0.0f) {
            CHECK(w.zoom == a.zoom);
            CHECK(w.adsFov == doctest::Approx(1.0f / a.zoom)); // view narrows when aiming
            CHECK(w.adsSensitivity < base.adsSensitivity);     // and mouse becomes slower
            ++checked;
        }
        if (a.drawTime != 0.0f) {
            CHECK(w.drawTime == doctest::Approx(base.drawTime * (1.0f + a.drawTime)));
            ++checked;
        }
        if (a.pelletSpread != 0.0f) {
            CHECK(w.pelletSpread == doctest::Approx(base.pelletSpread * (1.0f + a.pelletSpread)));
            ++checked;
        }
    }
    return checked;
}

TEST_CASE("Attachments: every effect of every part arrives in-game as configured (Assault Rifle)") {
    CHECK(checkAllParts(WeaponClass::AssaultRifle) >= 60); // actually measured
}

TEST_CASE("Attachments: every effect of every part arrives in-game (SMG)") {
    CHECK(checkAllParts(WeaponClass::Smg) >= 45);
}

TEST_CASE("Attachments: every effect of every part arrives in-game (Shotgun)") {
    CHECK(checkAllParts(WeaponClass::Shotgun) >= 35);
}

TEST_CASE("Attachments: every effect of every part arrives in-game (Pistol)") {
    CHECK(checkAllParts(WeaponClass::Pistol) >= 25);
}

TEST_CASE("Attachments: muzzle brake reduces vertical recoil by the configured value (15%)") {
    const Values& values = *baseValues();
    const AttachmentValues& brake = part(values, "muzzle_brake");
    REQUIRE(brake.recoilUp < 0.0f);
    const RecoilMeasure without = measureRecoil(Build{});
    const RecoilMeasure with = measureRecoil(buildWith(values, {"muzzle_brake"}));
    CHECK(with.up == doctest::Approx(without.up * (1.0f + brake.recoilUp)).epsilon(0.01));
    CHECK(with.up < without.up);
    CHECK(with.side == doctest::Approx(without.side).epsilon(0.01)); // changes nothing laterally

    // The compensator works the other way around: less lateral, same vertical.
    const RecoilMeasure comp = measureRecoil(buildWith(values, {"compensator"}));
    CHECK(std::fabs(comp.side) < std::fabs(without.side));
    CHECK(comp.up == doctest::Approx(without.up).epsilon(0.01));
}

// ---------------------------------------------------------------------------
// Weight and full build
// ---------------------------------------------------------------------------

TEST_CASE("Weight: all slots equipped simultaneously, weapon becomes heavy and slower") {
    const Values& values = *baseValues();
    const Build full = buildWith(values, {"scope_4x", "silencer", "barrel_heavy", "grenade_launcher", "mag_drum",
                                                "armor_piercing", "stock_heavy", "grip_ergonomic", "laser",
                                                "precision_trigger", "caliber_conversion", "camo_olive", "charm_crosshair"});
    CHECK(full.count() == SLOT_COUNT);
    const WeaponValues naked = computeWeapon(values, Build{});
    const WeaponValues w = computeWeapon(values, full);

    float weight = values.assaultRifle.weightKg;
    for (const AttachmentValues* a : partsOf(values, full)) weight += a->weightKg;
    CHECK(w.totalWeight == doctest::Approx(weight));
    CHECK(w.totalWeight > naked.totalWeight + 3.0f);

    // The price for loading up: slower ADS, slower sprint-to-fire, slower movement.
    CHECK(measureAds(full) > measureAds(Build{}));
    CHECK(measureSprintToFire(full) > measureSprintToFire(Build{}));
    CHECK(measureWalkSpeed(full) < measureWalkSpeed(Build{}) - 0.1f);

    // Weight alone (two parts without their own ADS time modifier):
    const Build heavy = buildWith(values, {"barrel_heavy", "mag_drum"});
    const float extra = part(values, "barrel_heavy").weightKg + part(values, "mag_drum").weightKg;
    CHECK(computeWeapon(values, heavy).adsTime ==
          doctest::Approx(naked.adsTime * (1.0f + values.weight.adsTimePerKg * extra)));

    // A lighter part makes it correspondingly faster.
    CHECK(part(values, "no_stock").weightKg < 0.0f);
    CHECK(measureWalkSpeed(buildWith(values, {"no_stock"})) > measureWalkSpeed(Build{}));
}

TEST_CASE("Lightweight & mobility parts: ADS strafe speed, slide boost, and distinct slot roles") {
    const Values& values = *baseValues();

    // 1. ADS strafe speed: assault stock + skeleton handstop make aiming movement noticeably faster.
    auto measureAdsStrafe = [&](const Build& build, WeaponClass weaponClass) {
        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(weaponClass, build));
        REQUIRE(equipWeapon(game, weaponClass));
        runTicks(game, BTN_AIM | BTN_RIGHT, 120);
        return flatSpeed(game);
    };
    const Build strafeBuild = buildWith(values, {"stock_assault", "handstop"});
    const float adsNaked = measureAdsStrafe(Build{}, WeaponClass::AssaultRifle);
    const float adsBuild = measureAdsStrafe(strafeBuild, WeaponClass::AssaultRifle);
    CHECK(adsBuild > adsNaked * 1.30f);

    // 2. Slide speed: assault stock + handstop start sliding faster and glide farther.
    auto measureSlide = [&](const Build& build, float* maxSpeed) {
        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(WeaponClass::AssaultRifle, build));
        runTicks(game, BTN_FORWARD | BTN_SPRINT, 90);
        const Vec3 start = game.state().player.pos;
        *maxSpeed = 0.0f;
        for (int t = 0; t < 120; ++t) {
            game.step({BTN_FORWARD | BTN_CROUCH, 0.0f, 0.0f});
            *maxSpeed = std::max(*maxSpeed, flatSpeed(game));
            if (t > 5 && !game.state().player.sliding) break;
        }
        return std::hypot(game.state().player.pos.x - start.x, game.state().player.pos.z - start.z);
    };
    float maxNaked = 0.0f, maxMove = 0.0f;
    const float distNaked = measureSlide(Build{}, &maxNaked);
    const float distMove = measureSlide(strafeBuild, &maxMove);
    CHECK(maxMove > maxNaked * 1.20f);
    CHECK(distMove > distNaked * 1.30f);

    // 3. Agile sniper build: full lightweight/mobility build on L115A3 drastically reduces ADS and sprint-to-fire.
    const Build agileBuild = buildWith(values,
                                       {"quickscope_optic", "barrel_carbon", "handstop", "mag_compact", "stock_assault",
                                        "grip_quick_ads", "tactical_laser"},
                                       WeaponClass::Sniper);
    const WeaponValues snNaked = computeWeapon(values, Build{}, WeaponClass::Sniper);
    const WeaponValues snAgile = computeWeapon(values, agileBuild, WeaponClass::Sniper);
    CHECK(snAgile.zoom == doctest::Approx(5.0f));
    CHECK(snAgile.laser);
    CHECK(snAgile.adsTime < 0.16f);
    CHECK(snAgile.adsTime < 0.45f * snNaked.adsTime);
    CHECK(snAgile.sprintToFire < 0.15f);
    CHECK(measureAds(agileBuild, WeaponClass::Sniper) < measureAds(Build{}, WeaponClass::Sniper) / 2);
    CHECK(measureSprintToFire(agileBuild, WeaponClass::Sniper) <
          measureSprintToFire(Build{}, WeaponClass::Sniper) / 2);

    // 4. Tactical laser: reduces ADS time, sprint-to-fire, and sway on L115A3.
    const WeaponValues snLaser = computeWeapon(values, buildWith(values, {"tactical_laser"}, WeaponClass::Sniper),
                                               WeaponClass::Sniper);
    CHECK(snLaser.laser);
    CHECK(snLaser.adsTime < snNaked.adsTime);
    CHECK(snLaser.sprintToFire < snNaked.sprintToFire);
    CHECK(snLaser.sway < snNaked.sway);

    // 5. No player-facing "quickscope" hint anywhere, and micro optic fits all 17 weapons.
    auto containsQuickscope = [](std::string s) {
        for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return s.find("quickscope") != std::string::npos;
    };
    for (const AttachmentValues& a : values.attachments) {
        CAPTURE(a.id);
        CAPTURE(weaponId(a.weaponClass));
        CHECK_FALSE(containsQuickscope(a.name));
        CHECK_FALSE(containsQuickscope(a.description));
    }
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        CAPTURE(weaponId(wc));
        CHECK(findAttachment(values, "quickscope_optic", wc) != nullptr);
    }

    // 6. Distinct slot roles & trade-offs on Assault Rifle (no strict upgrades).
    const WeaponValues arNaked = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
    const WeaponValues arRedDot = computeWeapon(values, buildWith(values, {"red_dot"}), WeaponClass::AssaultRifle);
    const WeaponValues arMicro = computeWeapon(values, buildWith(values, {"quickscope_optic"}), WeaponClass::AssaultRifle);
    CHECK(arMicro.adsTime < arRedDot.adsTime);
    CHECK(arMicro.adsSpread > arRedDot.adsSpread);

    const WeaponValues arShort = computeWeapon(values, buildWith(values, {"barrel_short"}), WeaponClass::AssaultRifle);
    const WeaponValues arCarbon = computeWeapon(values, buildWith(values, {"barrel_carbon"}), WeaponClass::AssaultRifle);
    CHECK(arCarbon.rangeFull > arShort.rangeFull);
    CHECK(arCarbon.moveSpeedFactor > arShort.moveSpeedFactor);
    CHECK(arCarbon.drawTime < arShort.drawTime);
    CHECK(arCarbon.recoilUp > arShort.recoilUp);

    const WeaponValues arAngled = computeWeapon(values, buildWith(values, {"angled_grip"}), WeaponClass::AssaultRifle);
    const WeaponValues arHandstop = computeWeapon(values, buildWith(values, {"handstop"}), WeaponClass::AssaultRifle);
    CHECK(arHandstop.moveSpeedFactor > arAngled.moveSpeedFactor);
    CHECK(arHandstop.adsMoveSpeedFactor > arAngled.adsMoveSpeedFactor);
    CHECK(arHandstop.slideSpeedFactor > arAngled.slideSpeedFactor);
    CHECK(arHandstop.sprintToFire < arAngled.sprintToFire);
    CHECK(arAngled.adsTime < arHandstop.adsTime);
    CHECK(arAngled.recoilUp == doctest::Approx(arNaked.recoilUp));

    const WeaponValues arErgo = computeWeapon(values, buildWith(values, {"grip_ergonomic"}), WeaponClass::AssaultRifle);
    const WeaponValues arTape = computeWeapon(values, buildWith(values, {"grip_tape"}), WeaponClass::AssaultRifle);
    const WeaponValues arCompGrip = computeWeapon(values, buildWith(values, {"grip_quick_ads"}), WeaponClass::AssaultRifle);
    CHECK(arErgo.adsTime < arNaked.adsTime);
    CHECK(arErgo.recoilUp == doctest::Approx(arNaked.recoilUp));
    CHECK(arCompGrip.drawTime < arErgo.drawTime);
    CHECK(arCompGrip.drawTime < arTape.drawTime);
    CHECK(arCompGrip.recoilUp > arNaked.recoilUp);
    CHECK(arTape.sprintToFire < arCompGrip.sprintToFire);

    const WeaponValues arLaser = computeWeapon(values, buildWith(values, {"laser"}), WeaponClass::AssaultRifle);
    const WeaponValues arTacLaser = computeWeapon(values, buildWith(values, {"tactical_laser"}), WeaponClass::AssaultRifle);
    CHECK(arLaser.hipSpread < arNaked.hipSpread);
    CHECK(arTacLaser.hipSpread == doctest::Approx(arNaked.hipSpread));
    CHECK(arTacLaser.adsSpread < arNaked.adsSpread);
    CHECK(arTacLaser.adsTime < arLaser.adsTime);
    CHECK(arTacLaser.sprintToFire < arLaser.sprintToFire);
}

TEST_CASE("Workbench: stat bars change with every part that has an effect") {
    const Values& values = *baseValues();
    for (int w = 0; w < WEAPON_COUNT; ++w) {
    const WeaponClass weaponClass = static_cast<WeaponClass>(w);
    const std::string weaponName = weaponId(weaponClass);
    CAPTURE(weaponName);
    const std::vector<WeaponStat> naked = weaponStats(computeWeapon(values, Build{}, weaponClass));
    REQUIRE(naked.size() >= 14);
    bool hasWeight = false;
    for (const WeaponStat& k : naked) {
        const std::string bar = k.name;
        CAPTURE(bar);
        CHECK(k.min < k.max);
        CHECK(k.value >= k.min);
        CHECK(k.value <= k.max);
        hasWeight = hasWeight || std::string(k.name) == "Weight" || std::string(k.name) == "Gewicht";
    }
    CHECK(hasWeight);

    for (const AttachmentValues* p : partsFor(values, weaponClass)) {
        const AttachmentValues& a = *p;
        CAPTURE(a.id);
        const std::vector<WeaponStat> with = weaponStats(computeWeapon(values, buildWith(values, {a.id.c_str()}, weaponClass), weaponClass));
        REQUIRE(with.size() == naked.size());
        int changed = 0;
        for (std::size_t i = 0; i < with.size(); ++i) changed += with[i].value != naked[i].value ? 1 : 0;
        // No single part pushes a stat past the end of its bar.
        for (const WeaponStat& kz : with) {
            const std::string bar = kz.name;
            CAPTURE(bar);
            CAPTURE(kz.min);
            CAPTURE(kz.max);
            CHECK(kz.value >= kz.min);
            CHECK(kz.value <= kz.max);
        }
        // Parts that only change behavior (e.g. shell holder) or cosmetics
        // do not move any bar; all others must move at least one.
        const bool behaviorOnly = isCosmeticSlot(a.slot) || a.id == "shell_holder";
        if (!behaviorOnly) CHECK(changed >= 1);
    }

    // The bar ranges also cover the heaviest and lightest builds.
    Build heaviest, lightest;
    for (const AttachmentValues* p : partsFor(values, weaponClass)) {
        const AttachmentValues& a = *p;
        const AttachmentValues* prev = findAttachment(values, heaviest.in(a.slot), weaponClass);
        if (!prev || a.weightKg > prev->weightKg) heaviest.in(a.slot) = a.id;
        const AttachmentValues* light = findAttachment(values, lightest.in(a.slot), weaponClass);
        if (a.weightKg < 0.0f && (!light || a.weightKg < light->weightKg)) lightest.in(a.slot) = a.id;
    }
    for (const Build& build : {heaviest, lightest}) {
        for (const WeaponStat& kz : weaponStats(computeWeapon(values, build, weaponClass))) {
            const std::string bar = kz.name;
            CAPTURE(bar);
            CAPTURE(kz.value);
            CAPTURE(kz.max);
            CHECK(kz.value >= kz.min);
            CHECK(kz.value <= kz.max);
        }
    }
    }
}

TEST_CASE("Workbench: every part moves an overview bar or appears under Extra changes") {
    const Values& values = *baseValues();
    for (int w = 0; w < WEAPON_COUNT; ++w) {
        const WeaponClass weaponClass = static_cast<WeaponClass>(w);
        const std::string weaponName = weaponId(weaponClass);
        CAPTURE(weaponName);
        const WeaponValues naked = computeWeapon(values, Build{}, weaponClass);
        const auto nakedBars = coreBars(naked);
        // No bar is pegged at the limit: room remains for changes up and down.
        for (const CoreBar& b : nakedBars) {
            CAPTURE(static_cast<int>(b.kind));
            CHECK(b.ratio > 0.03f);
            CHECK(b.ratio < 0.97f);
        }
        CHECK(extraStatChanges(naked, naked).empty());

        for (const AttachmentValues* p : partsFor(values, weaponClass)) {
            const AttachmentValues& a = *p;
            if (isCosmeticSlot(a.slot)) continue;
            CAPTURE(a.id);
            const WeaponValues with = computeWeapon(values, buildWith(values, {a.id.c_str()}, weaponClass), weaponClass);
            const auto withBars = coreBars(with);
            int moving = 0;
            for (int i = 0; i < CORE_BAR_COUNT; ++i) {
                const std::size_t k = static_cast<std::size_t>(i);
                CHECK(withBars[k].ratio > 0.0f);
                CHECK(withBars[k].ratio < 1.0f);
                // Same threshold as the UI: only what the workbench highlights in color counts as moving.
                if (std::fabs(withBars[k].value - nakedBars[k].value) >= CORE_BAR_THRESHOLD) {
                    ++moving;
                    // Bar and number always move in the same direction.
                    CHECK((withBars[k].ratio > nakedBars[k].ratio) == (withBars[k].value > nakedBars[k].value));
                }
            }
            CHECK(moving + static_cast<int>(extraStatChanges(naked, with).size()) >= 1);
        }
    }

    // Silencer on M4A1: less range in bar, quieter weapon shown green under Extra changes.
    const WeaponValues m4 = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
    const WeaponValues quiet = computeWeapon(values, buildWith(values, {"silencer"}), WeaponClass::AssaultRifle);
    const std::size_t rangeIdx = static_cast<std::size_t>(CoreBarKind::Range);
    CHECK(coreBars(quiet)[rangeIdx].value < coreBars(m4)[rangeIdx].value);
    bool quieter = false;
    for (const ExtraStatChange& ae : extraStatChanges(m4, quiet)) {
        if (std::string(ae.id) == "loudness" || std::string(ae.id) == "lautstaerke") {
            quieter = ae.rating > 0 && ae.after < ae.before;
        }
    }
    CHECK(quieter);
    // Conversely (removing the part) the rating flips.
    for (const ExtraStatChange& ae : extraStatChanges(quiet, m4)) {
        if (std::string(ae.id) == "loudness" || std::string(ae.id) == "lautstaerke") CHECK(ae.rating < 0);
    }

    // 2.5x Scope (-25% Scope Camera Kick): produces a clear positive (+) gain on the Control coreBar.
    const WeaponValues m4Scope25 = computeWeapon(values, buildWith(values, {"scope_2_5x"}), WeaponClass::AssaultRifle);
    const std::size_t controlIdx = static_cast<std::size_t>(CoreBarKind::Control);
    const auto m4BaseBars = coreBars(m4);
    const auto m4ScopeBars = coreBars(m4Scope25);
    CHECK(m4Scope25.adsCameraKickFactor == doctest::Approx(0.75f));
    CHECK(m4ScopeBars[controlIdx].value - m4BaseBars[controlIdx].value >= 1.0f);
    CHECK(m4ScopeBars[controlIdx].ratio > m4BaseBars[controlIdx].ratio);
}

// ---------------------------------------------------------------------------
// Parts that change behavior
// ---------------------------------------------------------------------------

TEST_CASE("Silencer: suppressed shot, no muzzle flash; Subsonic: no tracer") {
    const Values& values = *baseValues();
    {
        Game game(buildEmptyMap(), baseValues(), 1);
        game.step({BTN_FIRE, 0.0f, 0.0f});
        CHECK(countEvents(game, EventKind::Shot) == 1);
        CHECK(countEvents(game, EventKind::ShotSuppressed) == 0);
        CHECK(game.state().weapon.muzzleFlashStrength == doctest::Approx(1.0f));
        CHECK(game.state().tracers.size() == 1);
    }
    {
        Game game(buildEmptyMap(), baseValues(), 1, buildWith(values, {"silencer"}));
        game.step({BTN_FIRE, 0.0f, 0.0f});
        CHECK(countEvents(game, EventKind::Shot) == 0);
        CHECK(countEvents(game, EventKind::ShotSuppressed) == 1); // distinct suppressed sound
        CHECK(game.state().weapon.muzzleFlashStrength == doctest::Approx(0.0f));
        CHECK(game.weapon().loudness < 0.5f * values.assaultRifle.loudness);
    }
    {
        Game game(buildEmptyMap(), baseValues(), 1, buildWith(values, {"flash_hider"}));
        game.step({BTN_FIRE, 0.0f, 0.0f});
        CHECK(game.state().weapon.muzzleFlashStrength < 0.2f);
        CHECK(countEvents(game, EventKind::Shot) == 1);
    }
    {
        Game game(buildEmptyMap(), baseValues(), 1, buildWith(values, {"subsonic"}));
        game.step({BTN_FIRE, 0.0f, 0.0f});
        CHECK(game.state().tracers.empty());
        CHECK(game.state().weapon.shotNumber == 1);
    }
}

TEST_CASE("Bipod: crouched in ADS almost no recoil, standing without rest no benefit") {
    const Values& values = *baseValues();
    const AttachmentValues& bipod = part(values, "bipod");
    REQUIRE(bipod.bipodRecoil < -0.5f);
    const Build build = buildWith(values, {"bipod"});
    const int preTicks = seconds(computeWeapon(values, build).adsTime) + 20;

    const RecoilMeasure standing = measureRecoil(build, BTN_AIM, preTicks);
    const RecoilMeasure standingWithout = measureRecoil(Build{}, BTN_AIM, preTicks);
    CHECK(standing.up == doctest::Approx(standingWithout.up).epsilon(0.01)); // not resting

    const RecoilMeasure crouched = measureRecoil(build, BTN_AIM | BTN_CROUCH, preTicks);
    const RecoilMeasure crouchedWithout = measureRecoil(Build{}, BTN_AIM | BTN_CROUCH, preTicks);
    CHECK(crouched.up == doctest::Approx(crouchedWithout.up * (1.0f + bipod.bipodRecoil)).epsilon(0.01));
    CHECK(crouched.up < 0.25f * standing.up);

    // State reflects it (renderer deploys the legs), and an event is emitted.
    Game game(buildEmptyMap(), baseValues(), 1, build);
    int deployed = 0;
    for (int t = 0; t < preTicks; ++t) {
        game.step({BTN_AIM | BTN_CROUCH, 0.0f, 0.0f});
        deployed += countEvents(game, EventKind::BipodDeploy);
    }
    CHECK(game.state().weapon.bipodDeployed);
    CHECK(game.state().weapon.bipodRatio == doctest::Approx(1.0f));
    CHECK(deployed == 1);
    runTicks(game, 0, 30); // stand up and leave ADS
    CHECK_FALSE(game.state().weapon.bipodDeployed);
    CHECK(game.state().weapon.bipodRatio == doctest::Approx(0.0f));

    // Without bipod, never.
    Game without(buildEmptyMap(), baseValues(), 1);
    runTicks(without, BTN_AIM | BTN_CROUCH, preTicks);
    CHECK_FALSE(without.state().weapon.bipodDeployed);
}

TEST_CASE("Bipod: deployed while standing when aiming in front of a ledge (shooting range rest)") {
    const Values& values = *baseValues();
    const Build build = buildWith(values, {"bipod"});
    Game game(buildShootingRange(), baseValues(), 1, build);

    const float yaw = range::FIRE_DIRECTION_YAW; // looking down the lanes (toward -Z)

    // At spawn you stand in the open: not deployed.
    runTicks(game, BTN_AIM, 60, yaw);
    CHECK_FALSE(game.state().weapon.bipodDeployed);

    // Move in front of the rest and walk up to it, then aim.
    game.teleportPlayer({range::BIPOD_LEDGE.x, 0.0f, range::BIPOD_LEDGE.z + 2.0f}, yaw);
    runTicks(game, BTN_FORWARD, 90, yaw);
    CHECK(game.state().player.pos.z < range::BIPOD_LEDGE.z + 1.0f); // walked up to it ...
    CHECK(game.state().player.pos.z > range::BIPOD_LEDGE.z);        // ... and standing in front of it
    runTicks(game, BTN_AIM, 60, yaw);
    CHECK(game.state().player.crouchRatio == doctest::Approx(0.0f)); // standing
    CHECK(game.state().weapon.bipodDeployed);

    // Walking away undeploys the bipod.
    runTicks(game, BTN_AIM | BTN_BACK, 40, yaw);
    CHECK_FALSE(game.state().weapon.bipodDeployed);
}

TEST_CASE("Fire modes: M4A1 natively cycles full-auto, 3-round burst, and semi-auto with balancing") {
    const Values& values = *baseValues();

    // Fixed-mode weapons ignore V (e.g. Remington 870).
    {
        Loadout l;
        l.primary = WeaponClass::Shotgun;
        Game game(buildEmptyMap(), baseValues(), 1, l);
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        CHECK(countEvents(game, EventKind::FireModeSwitch) == 0);
    }

    // Stock M4A1 starts in Full-Auto and cycles Auto -> 3-Round Burst -> Semi-Auto -> Auto.
    Game game(buildEmptyMap(), baseValues(), 1);
    CHECK(game.weapon().canSwitchFireMode());
    CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);

    // --- 3-round burst: a short click fires exactly three shots at normal weapon RPM, followed by a burst pause ---
    game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
    CHECK(countEvents(game, EventKind::FireModeSwitch) == 1);
    CHECK(game.state().weapon.fireMode == FIRE_MODE_BURST);
    bool switchHasBurstValue = false;
    for (const Event& e : game.events()) {
        if (e.kind == EventKind::FireModeSwitch && e.value == FIRE_MODE_BURST) switchHasBurstValue = true;
    }
    CHECK(switchHasBurstValue);
    game.step({0, 0.0f, 0.0f});
    std::vector<double> times;
    for (int t = 0; t < 60; ++t) {
        game.step({t == 0 ? static_cast<std::uint32_t>(BTN_FIRE) : 0u, 0.0f, 0.0f});
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::Shot) times.push_back(t * TICK_DURATION + e.delay);
        }
    }
    REQUIRE(times.size() == 3);
    // Normal 3-round burst uses the weapon's normal fire rate (no free DPS boost).
    const double interval = 60.0 / values.assaultRifle.fireRate;
    CHECK(times[1] - times[0] == doctest::Approx(interval).epsilon(0.002));
    CHECK(times[2] - times[1] == doctest::Approx(interval).epsilon(0.002));
    // Verify a pause between two consecutive bursts (> normal shot interval).
    {
        Game gPause(buildEmptyMap(), baseValues(), 1);
        gPause.step({BTN_FIRE_MODE, 0.0f, 0.0f}); // -> Burst
        gPause.step({0, 0.0f, 0.0f});
        std::vector<double> burstTimes;
        for (int t = 0; t < 60; ++t) {
            // Tap on tick 0, then tap rapidly every other tick to trigger burst 2 as soon as allowed.
            const std::uint32_t btn = (t == 0 || (t >= 10 && (t % 2) == 0)) ? static_cast<std::uint32_t>(BTN_FIRE) : 0u;
            gPause.step({btn, 0.0f, 0.0f});
            for (const Event& e : gPause.events()) {
                if (e.kind == EventKind::Shot) burstTimes.push_back(t * TICK_DURATION + e.delay);
            }
            if (burstTimes.size() >= 4) break;
        }
        REQUIRE(burstTimes.size() >= 4);
        const double gapBetweenBursts = burstTimes[3] - burstTimes[2];
        CHECK(gapBetweenBursts >= interval * values.fireModes.burstPauseFactor - 0.02);
        CHECK(gapBetweenBursts > interval * 1.5);
    }
    // Holding the button still fires only one burst.
    int before = game.state().weapon.shotNumber;
    runTicks(game, BTN_FIRE, 60);
    CHECK(game.state().weapon.shotNumber == before + 3);
    runTicks(game, 0, 5);

    // --- Semi-auto: one shot per click, even if held ---
    game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
    CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
    game.step({0, 0.0f, 0.0f});
    before = game.state().weapon.shotNumber;
    runTicks(game, BTN_FIRE, 60);
    CHECK(game.state().weapon.shotNumber == before + 1);
    runTicks(game, 0, 5);
    runTicks(game, BTN_FIRE, 2);
    runTicks(game, 0, 20);
    CHECK(game.state().weapon.shotNumber == before + 2);

    // --- back to full-auto ---
    game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
    CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
    game.step({0, 0.0f, 0.0f});
    before = game.state().weapon.shotNumber;
    runTicks(game, BTN_FIRE, 60);
    CHECK(game.state().weapon.shotNumber > before + 8);
}

TEST_CASE("Magazines: extended 45, drum 75, caliber conversion 20 rounds; dual mag reloads fast every other time") {
    const Values& values = *baseValues();
    REQUIRE(values.assaultRifle.magazine == 30);
    auto magSize = [&](std::initializer_list<const char*> ids) {
        Game game(buildEmptyMap(), baseValues(), 1, buildWith(values, ids));
        return game.state().weapon.ammo;
    };
    CHECK(magSize({"mag_extended"}) == 45);
    CHECK(magSize({"mag_drum"}) == 75);
    CHECK(magSize({"caliber_conversion"}) == 20);
    CHECK(magSize({"caliber_conversion", "mag_extended"}) == 30);

    // Dual mag: 1st reload fast (second mag is taped alongside), 2nd normal, 3rd fast again.
    const AttachmentValues& dual = part(values, "dual_mag");
    REQUIRE(dual.fastReload < -0.3f);
    Game game(buildEmptyMap(), baseValues(), 1, buildWith(values, {"dual_mag"}));
    const float normal = game.weapon().reloadTime;
    const int fast = seconds(normal * (1.0f + dual.fastReload));
    CHECK(std::abs(measureReload(game) - fast) <= 1);
    CHECK(std::abs(measureReload(game) - seconds(normal)) <= 1);
    CHECK(std::abs(measureReload(game) - fast) <= 1);
    CHECK(fast < seconds(normal) / 2 + 3);

    // Without dual mag, every reload takes the same time.
    Game without(buildEmptyMap(), baseValues(), 1);
    const int first = measureReload(without);
    CHECK(measureReload(without) == first);
}

TEST_CASE("Ammo: hollow point against unarmored, armor-piercing against armor") {
    const Values& values = *baseValues();
    const float normalUnarmored = measureDamage(Build{}, 10.0f, false);
    const float normalArmored = measureDamage(Build{}, 10.0f, true);
    CHECK(normalArmored < normalUnarmored); // armor protects

    const Build hp = buildWith(values, {"hollow_point"});
    CHECK(measureDamage(hp, 10.0f, false) > normalUnarmored);
    CHECK(measureDamage(hp, 10.0f, true) < normalArmored);

    const Build ap = buildWith(values, {"armor_piercing"});
    CHECK(measureDamage(ap, 10.0f, true) == doctest::Approx(normalUnarmored)); // full damage despite armor
    CHECK(measureDamage(ap, 10.0f, true) > 1.5f * normalArmored);
    CHECK(measureDamage(ap, 10.0f, false) < normalUnarmored);

    // Armor protects head and torso, not arms and legs.
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    const Vec3 pos{0.0f, 0.0f, 10.0f};
    auto hitAt = [&](Vec3 offset, bool armored) {
        Game game(mapWithDummies({{pos, PI, armored}}), tough, 1);
        shootAt(game, pos + offset);
        return 10000.0f - game.state().soldiers[0].health;
    };
    CHECK(hitAt(HEAD, true) == doctest::Approx(hitAt(HEAD, false) * values.dummy.armorFactor));
    CHECK(hitAt({0.095f, 0.65f, 0.0f}, true) == doctest::Approx(hitAt({0.095f, 0.65f, 0.0f}, false)));
}

TEST_CASE("Incendiary ammo: target burns afterward and loses exactly damagePerSec * duration") {
    const Values& values = *baseValues();
    const AttachmentValues& inc = part(values, "incendiary");
    REQUIRE(inc.burnDuration > 0.0f);
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    const Vec3 pos{0.0f, 0.0f, 10.0f};
    Game game(mapWithDummies({{pos, PI, false}}), tough, 1, buildWith(values, {"incendiary"}));
    shootAt(game, pos + CHEST);
    CHECK(game.state().soldiers[0].burning > 0.0f);
    const float direct = values.assaultRifle.damage * (1.0f + inc.damage) * values.assaultRifle.bodyFactor;

    runTicks(game, 0, seconds(0.5f * inc.burnDuration));
    const float half = 10000.0f - game.state().soldiers[0].health;
    CHECK(half > direct + 0.4f * inc.burnDamagePerSec * inc.burnDuration);
    CHECK(game.state().soldiers[0].burning > 0.0f);

    runTicks(game, 0, seconds(inc.burnDuration));
    const float total = 10000.0f - game.state().soldiers[0].health;
    CHECK(total == doctest::Approx(direct + inc.burnDamagePerSec * inc.burnDuration).epsilon(0.005));
    CHECK(game.state().soldiers[0].burning == doctest::Approx(0.0f));

    // Burning a dummy to death counts as a kill.
    Game close(mapWithDummies({{pos, PI, false}}), valuesWith([&](Values& w) { w.dummy.health = direct + 5.0f; }), 1,
               buildWith(values, {"incendiary"}));
    shootAt(close, pos + CHEST);
    CHECK(close.state().soldiers[0].alive);
    int kills = 0;
    for (int t = 0; t < seconds(inc.burnDuration) && close.state().soldiers[0].alive; ++t) {
        close.step({0, 0.0f, 0.0f});
        kills += countEvents(close, EventKind::Kill);
    }
    CHECK_FALSE(close.state().soldiers[0].alive);
    CHECK(kills == 1);
    CHECK(close.state().hud.kills == 1);
}

TEST_CASE("Penetration: armor-piercing and caliber conversion penetrate thin wall, thick wall stops") {
    const Values& values = *baseValues();
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    const Vec3 dummy{0.0f, 0.0f, 12.0f};

    // Damage to a dummy standing 2 m behind a wall of the given thickness.
    auto damageBehindWall = [&](const Build& build, float thickness) {
        Map map = mapWithDummies({{dummy, PI, false}});
        if (thickness > 0.0f) map.blocks.push_back(wall({0.0f, 1.5f, 10.0f}, {4.0f, 3.0f, thickness}));
        Game game(map, tough, 1, build);
        shootAt(game, dummy + CHEST);
        return 10000.0f - game.state().soldiers[0].health;
    };

    const float thin = range::THIN_WALL, thick = range::THICK_WALL;
    const Build ap = buildWith(values, {"armor_piercing"}), cal = buildWith(values, {"caliber_conversion"});
    REQUIRE(computeWeapon(values, ap).penetration >= thin);
    REQUIRE(computeWeapon(values, cal).penetration >= thin);
    REQUIRE(computeWeapon(values, ap).penetration < thick);

    // Normal ammo: wall protects.
    CHECK(damageBehindWall(Build{}, thin) == 0.0f);
    // Armor-piercing: penetrates with the damage factor from config.
    const float freeDmg = damageBehindWall(ap, 0.0f);
    REQUIRE(freeDmg > 0.0f);
    CHECK(damageBehindWall(ap, thin) == doctest::Approx(freeDmg * values.assaultRifle.penetrationDamageFactor));
    CHECK(damageBehindWall(cal, thin) > 0.0f);
    // Thick wall stops everything.
    CHECK(damageBehindWall(ap, thick) == 0.0f);
    CHECK(damageBehindWall(cal, thick) == 0.0f);
    // Hollow point removes penetration, even from caliber conversion.
    CHECK(computeWeapon(values, buildWith(values, {"caliber_conversion", "hollow_point"})).penetration == 0.0f);
    CHECK(damageBehindWall(buildWith(values, {"caliber_conversion", "hollow_point"}), thin) == 0.0f);
}

TEST_CASE("Laser: tighter hip spread, and dot lands where the weapon points") {
    const Values& values = *baseValues();
    Map map = buildEmptyMap();
    map.blocks.push_back(wall({0.0f, 2.0f, 20.0f}, {10.0f, 4.0f, 1.0f}));
    Game game(map, baseValues(), 1, buildWith(values, {"laser"}));
    runTicks(game, 0, 5);
    CHECK(game.state().weapon.laserOn);
    CHECK(game.state().weapon.laserEnd.z == doctest::Approx(19.5f).epsilon(0.001));
    CHECK(game.state().weapon.laserEnd.x == doctest::Approx(0.0f));
    CHECK(game.state().weapon.spreadDeg < values.assaultRifle.hipSpread);

    Game without(map, baseValues(), 1);
    runTicks(without, 0, 5);
    CHECK_FALSE(without.state().weapon.laserOn);
    // Flashlight is attachable; its effect (blinding) comes with enemy AI in M3.
    CHECK(computeWeapon(values, buildWith(values, {"flashlight"})).flashlight);
    CHECK(computeWeapon(values, buildWith(values, {"thermal"})).optic == OpticKind::Thermal);
}

// ---------------------------------------------------------------------------
// Underbarrel weapons
// ---------------------------------------------------------------------------

TEST_CASE("Grenade launcher: key X toggles, grenade arcs and hits the whole group") {
    const Values& values = *baseValues();
    const GrenadeLauncherValues& g = values.grenadeLauncher;
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    // Three dummies: at impact, 3 m aside, and outside radius.
    const Vec3 center{0.0f, 0.0f, 30.0f};
    Map map = mapWithDummies({{center, PI, false},
                              {center + Vec3{3.0f, 0.0f, 0.0f}, PI, false},
                              {center + Vec3{g.radius + 2.0f, 0.0f, 0.0f}, PI, false}});
    Game game(map, tough, 1, buildWith(values, {"grenade_launcher"}));
    CHECK(game.state().weapon.underbarrelKind == 1);
    CHECK(game.state().weapon.underbarrelAmmo == g.magazine);
    CHECK_FALSE(game.state().weapon.underbarrelActive);

    game.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    CHECK(game.state().weapon.underbarrelActive);
    CHECK(countEvents(game, EventKind::UnderbarrelSwitch) == 1);
    runTicks(game, 0, 30);

    // Aim slightly upward: grenade drops in flight.
    const AimAngles aim = aimAt(game, center + Vec3{0.0f, 3.0f, 0.0f});
    const int ammoBefore = game.state().weapon.ammo;
    game.step({BTN_FIRE, aim.yaw, aim.pitch});
    CHECK(countEvents(game, EventKind::GrenadeLaunch) == 1);
    CHECK(game.state().weapon.ammo == ammoBefore); // primary weapon stays full
    CHECK(game.state().weapon.underbarrelAmmo == g.magazine - 1);
    REQUIRE(game.state().grenades.size() == 1);

    float highest = 0.0f;
    Vec3 impact;
    int explosions = 0, flightTicks = 0;
    for (int t = 0; t < 300 && explosions == 0; ++t) {
        game.step({0, aim.yaw, aim.pitch});
        for (const Grenade& grenade : game.state().grenades) highest = std::max(highest, grenade.pos.y);
        for (const Event& e : game.events()) {
            if (e.kind == EventKind::Explosion) {
                ++explosions;
                impact = e.pos;
            }
        }
        ++flightTicks;
    }
    REQUIRE(explosions == 1);
    CHECK(game.state().grenades.empty());
    CHECK(highest > 1.7f);          // rises first ...
    CHECK(flightTicks > 15);        // ... and takes time (not hitscan)
    CHECK(length(impact - center) < 6.0f);

    // Damage: most at impact, less farther away, none outside radius.
    const auto& dummies = game.state().soldiers;
    auto expected = [&](const Vec3& pos) {
        const float d = length(pos + Vec3{0.0f, 0.9f, 0.0f} - impact);
        return d < g.radius ? g.damage * (1.0f - d / g.radius) : 0.0f;
    };
    for (std::size_t i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(10000.0f - dummies[i].health == doctest::Approx(expected(dummies[i].figure.pos)).epsilon(0.001));
    }
    CHECK(10000.0f - dummies[0].health > 0.0f);
    CHECK(10000.0f - dummies[1].health > 0.0f);
    CHECK(10000.0f - dummies[2].health == 0.0f);
    CHECK(game.state().player.health == doctest::Approx(values.player.maxHealth)); // far enough away

    // Empty: underbarrel weapon reloads automatically with its own reload time.
    CHECK(game.state().weapon.reloading);
    runTicks(game, 0, seconds(g.reloadTime) + 2);
    CHECK(game.state().weapon.underbarrelAmmo == g.magazine);

    // X switches back to the rifle.
    game.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    CHECK_FALSE(game.state().weapon.underbarrelActive);

    // Without the part, X does nothing.
    Game without(buildEmptyMap(), baseValues(), 1);
    without.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    CHECK_FALSE(without.state().weapon.underbarrelActive);
}

TEST_CASE("Grenade launcher: own grenade also damages player, a wall protects") {
    const Values& values = *baseValues();
    const GrenadeLauncherValues& g = values.grenadeLauncher;
    const Build build = buildWith(values, {"grenade_launcher"});

    // At the ground 3 m in front of own feet.
    Game game(buildEmptyMap(), baseValues(), 1, build);
    game.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    runTicks(game, 0, 30);
    const AimAngles aim = aimAt(game, {0.0f, 0.0f, 3.0f});
    game.step({BTN_FIRE, aim.yaw, aim.pitch});
    runTicks(game, 0, 30, aim.yaw, aim.pitch);
    const float loss = values.player.maxHealth - game.state().player.health;
    CHECK(loss > 0.0f);
    CHECK(loss <= g.damage * g.selfDamageFactor);
    CHECK_FALSE(game.state().hud.damage.empty()); // damage direction is shown

    // A dummy behind a thick wall takes no damage even though inside radius.
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    Map map = mapWithDummies({{{0.0f, 0.0f, 22.5f}, PI, false}});
    map.blocks.push_back(wall({0.0f, 1.5f, 21.0f}, {8.0f, 3.0f, 1.0f}));
    Game behind(map, tough, 1, build);
    behind.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    runTicks(behind, 0, 30);
    const AimAngles atWall = aimAt(behind, {0.0f, 1.5f, 20.5f});
    behind.step({BTN_FIRE, atWall.yaw, atWall.pitch});
    int explosions = 0;
    for (int t = 0; t < 120; ++t) {
        behind.step({0, atWall.yaw, atWall.pitch});
        explosions += countEvents(behind, EventKind::Explosion);
    }
    CHECK(explosions == 1);
    CHECK(behind.state().soldiers[0].health == 10000.0f);
}

TEST_CASE("Underbarrel shotgun: many pellets per shot, strong up close, weak at range") {
    const Values& values = *baseValues();
    const UnderbarrelShotgunValues& sh = values.underbarrelShotgun;
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    const Build build = buildWith(values, {"underbarrel_shotgun"});

    auto shot = [&](float distance, int* tracers) {
        const Vec3 pos{0.0f, 0.0f, distance};
        Game game(mapWithDummies({{pos, PI, false}}), tough, 1, build);
        game.step({BTN_UNDERBARREL, 0.0f, 0.0f});
        runTicks(game, 0, 30);
        const AimAngles aim = aimAt(game, pos + CHEST);
        game.step({BTN_FIRE, aim.yaw, aim.pitch});
        if (tracers) *tracers = static_cast<int>(game.state().tracers.size());

        CHECK(countEvents(game, EventKind::ShotgunShot) == 1);
        CHECK(countEvents(game, EventKind::HitBody) + countEvents(game, EventKind::HitHead) <= 3); // not 8 sounds at once
        CHECK(game.state().weapon.underbarrelAmmo == sh.magazine - 1);
        return 10000.0f - game.state().soldiers[0].health;
    };

    int tracers = 0;
    const float closeDmg = shot(3.0f, &tracers);
    CHECK(tracers == sh.pellets);
    // At 3 m all pellets hit for full damage.
    CHECK(closeDmg == doctest::Approx(static_cast<float>(sh.pellets) * sh.damage));
    const float farDmg = shot(30.0f, nullptr);
    CHECK(farDmg < 0.3f * closeDmg);

    // One shot per click, with interval between; after four shots it is empty and reloads.
    Game game(buildEmptyMap(), baseValues(), 1, build);
    game.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    runTicks(game, 0, 30);
    runTicks(game, BTN_FIRE, 60); // holding: only one shot
    CHECK(game.state().weapon.underbarrelAmmo == sh.magazine - 1);
    runTicks(game, 0, 5);
    int clicks = 0;
    while (game.state().weapon.underbarrelAmmo > 0 && clicks < 20) {
        game.step({BTN_FIRE, 0.0f, 0.0f});
        runTicks(game, 0, seconds(sh.fireInterval));
        ++clicks;
    }
    CHECK(clicks == sh.magazine - 1);
    runTicks(game, 0, 40);
    CHECK(game.state().weapon.reloading);
    runTicks(game, 0, seconds(sh.reloadTime));
    CHECK(game.state().weapon.underbarrelAmmo == sh.magazine);
}

// ---------------------------------------------------------------------------
// Shooting range
// ---------------------------------------------------------------------------

TEST_CASE("Shooting range: every target can be hit from the stand, distances match") {
    using namespace range;
    for (int i = 0; i < TARGET_COUNT; ++i) {
        CAPTURE(i);
        Game game(buildShootingRange(), baseValues(), 1);
        game.teleportPlayer(range::BAY_TARGETS, 0.0f);
        runTicks(game, 0, 10);
        const Vec3 center{TARGET_X[i], TARGET_HEIGHT, -TARGET_DISTANCES[i]};
        CHECK(length(Vec3{center.x, 0.0f, center.z} - range::BAY_TARGETS) == doctest::Approx(TARGET_DISTANCES[i]).epsilon(0.015));
        shootAt(game, center);
        REQUIRE(game.state().marks.size() == 1); // impact remains visible as a mark
        const Vec3 mark = game.state().marks[0].pos;
        CHECK(std::fabs(mark.x - center.x) < 0.25f);
        CHECK(std::fabs(mark.y - center.y) < 0.25f);
        CHECK(std::fabs(mark.z - center.z) < 0.1f);
        CHECK(game.state().marks[0].normal.z > 0.9f); // mark is on the shooter-facing side
    }

    // Every target is also clearly visible from spawn.
    for (int i = 0; i < TARGET_COUNT; ++i) {
        CAPTURE(i);
        Game game(buildShootingRange(), baseValues(), 1);
        shootAt(game, {TARGET_X[i], TARGET_HEIGHT, -TARGET_DISTANCES[i]});
        REQUIRE(game.state().marks.size() == 1);
        CHECK(std::fabs(game.state().marks[0].pos.z + TARGET_DISTANCES[i]) < 0.1f);
    }
}

TEST_CASE("Shooting range: wall shows recoil pattern, lower with muzzle brake") {
    using namespace range;
    const Values& values = *baseValues();
    auto pattern = [&](const Build& build) {
        const auto steady = valuesWith([](Values& w) {
            w.assaultRifle.adsSpread = 0.0f; // recoil only, no spread
        });
        Game game(buildShootingRange(), steady, 1, build);
        game.teleportPlayer(range::BAY_RECOIL, 0.0f);
        runTicks(game, 0, 10);
        const AimAngles aim = aimAt(game, {RECOIL_WALL.x, 1.5f, RECOIL_WALL_FRONT});
        runTicks(game, BTN_AIM, 40, aim.yaw, aim.pitch);
        while (game.state().weapon.shotNumber < 10) game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        std::vector<Vec3> positions;
        for (const BulletHole& mark : game.state().marks) positions.push_back(mark.pos);
        return positions;
    };
    const std::vector<Vec3> without = pattern(Build{});
    REQUIRE(without.size() == 10); // every shot leaves a mark
    CHECK(without[0].y == doctest::Approx(1.5f).epsilon(0.01)); // first shot lands on crosshair
    for (std::size_t i = 1; i < without.size(); ++i) CHECK(without[i].y > without[i - 1].y); // pattern climbs
    for (const Vec3& pos : without) CHECK(pos.z == doctest::Approx(RECOIL_WALL_FRONT).epsilon(0.001));

    const std::vector<Vec3> with = pattern(buildWith(values, {"muzzle_brake"}));
    REQUIRE(with.size() == 10);
    CHECK(with.back().y < without.back().y - 0.02f); // visibly lower
    CHECK(with.back().y - 1.5f ==
          doctest::Approx((without.back().y - 1.5f) * (1.0f + part(values, "muzzle_brake").recoilUp)).epsilon(0.05));

    // Marks do not grow unbounded.
    const auto lots = valuesWith([](Values& w) { w.assaultRifle.magazine = 1000; });
    Game game(buildShootingRange(), lots, 1);
    game.teleportPlayer(range::BAY_RECOIL, range::FIRE_DIRECTION_YAW);
    for (int i = 0; i < 130; ++i) { // short bursts so the pattern stays on the wall
        runTicks(game, BTN_FIRE, 20, range::FIRE_DIRECTION_YAW);
        runTicks(game, 0, 70, range::FIRE_DIRECTION_YAW);
    }
    CHECK(game.state().weapon.shotNumber > static_cast<int>(MAX_BULLET_HOLES));
    CHECK(game.state().marks.size() == MAX_BULLET_HOLES);
}

TEST_CASE("Shooting range: dummies stand still, do not shoot, show damage numbers, and respawn") {
    using namespace range;
    const Values& values = *baseValues();
    const Map map = buildShootingRange();
    REQUIRE(map.dummies.size() == 12); // since sniper update with dummy at 150 m
    CHECK(map.damageNumbers);
    CHECK(map.patrols.empty());
    CHECK(map.dummies[DUMMY_ARMORED].armored);
    CHECK_FALSE(map.dummies[DUMMY_UNARMORED].armored);

    Game game(map, loadTestValues(), 1); // with normal soldier count: shooting range still only has dummies
    REQUIRE(game.state().soldiers.size() == 12);
    for (const SoldierState& dummy : game.state().soldiers) CHECK(dummy.dummy);
    CHECK(game.state().soldiers[DUMMY_ARMORED].armored);

    // Stand in front for one minute: no shot, no damage, no movement.
    const Vec3 before = game.state().soldiers[DUMMY_UNARMORED].figure.pos;
    int enemyShots = 0;
    for (int t = 0; t < 3600; ++t) {
        game.step({0, 0.0f, 0.0f});
        enemyShots += countEvents(game, EventKind::EnemyShot);
    }
    CHECK(enemyShots == 0);
    CHECK(game.state().player.health == doctest::Approx(values.player.maxHealth));
    CHECK(length(game.state().soldiers[DUMMY_UNARMORED].figure.pos - before) == 0.0f);

    // Hit: damage number appears (exact damage dealt) and disappears again.
    const Vec3 pos = map.dummies[DUMMY_UNARMORED].pos;
    shootAt(game, pos + CHEST);
    REQUIRE(game.state().hud.numbers.size() == 1);
    CHECK(game.state().hud.numbers[0].damage ==
          doctest::Approx(values.dummy.health - game.state().soldiers[DUMMY_UNARMORED].health));
    CHECK_FALSE(game.state().hud.numbers[0].head);
    runTicks(game, 0, 90);
    CHECK(game.state().hud.numbers.empty());

    // Headshot kills; dummy falls over and respawns after the configured delay.
    shootAt(game, pos + HEAD);
    CHECK_FALSE(game.state().soldiers[DUMMY_UNARMORED].alive);
    CHECK(game.state().soldiers[DUMMY_UNARMORED].corpse);
    REQUIRE_FALSE(game.state().hud.numbers.empty());
    CHECK(game.state().hud.numbers.back().head);
    CHECK(game.state().hud.numbers.back().kill);
    runTicks(game, 0, seconds(values.dummy.respawnDelay) - 5);
    CHECK_FALSE(game.state().soldiers[DUMMY_UNARMORED].alive);
    runTicks(game, 0, 10);
    CHECK(game.state().soldiers[DUMMY_UNARMORED].alive);
    CHECK(game.state().soldiers[DUMMY_UNARMORED].health == doctest::Approx(values.dummy.health));
    CHECK(length(game.state().soldiers[DUMMY_UNARMORED].figure.pos - before) == 0.0f); // at the same spot

    // Shotgun: all pellets of one shot produce ONE number with the sum, not eight stacked numbers.
    {
        const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
        Game shotgun(map, tough, 1, buildWith(values, {"underbarrel_shotgun"}));
        shotgun.teleportPlayer(pos + Vec3{0.0f, 0.0f, 3.0f}, range::FIRE_DIRECTION_YAW);
        shotgun.step({BTN_UNDERBARREL, range::FIRE_DIRECTION_YAW, 0.0f});
        runTicks(shotgun, 0, 30, range::FIRE_DIRECTION_YAW);
        const AimAngles aim = aimAt(shotgun, pos + CHEST);
        shotgun.step({BTN_FIRE, aim.yaw, aim.pitch});
        REQUIRE(shotgun.state().hud.numbers.size() == 1);
        CHECK(shotgun.state().hud.numbers[0].damage ==
              doctest::Approx(static_cast<float>(values.underbarrelShotgun.pellets) * values.underbarrelShotgun.damage));
        CHECK(shotgun.state().hud.numbers[0].target == DUMMY_UNARMORED);
    }

    // On the test map there are no damage numbers by default (off in wave mode, toggleable).
    Map test = buildEmptyMap();
    test.patrols = {{{0.0f, 0.0f, 10.0f}}};
    Game combat(test, valuesWithSoldiers(1), 1);
    shootAt(combat, Vec3{0.0f, 0.0f, 10.0f} + CHEST);
    CHECK(combat.state().soldiers[0].health < values.soldier.health);
    CHECK(combat.state().hud.numbers.empty());

    // Enabled (M5d, step 15.5): damage numbers also appear outside the shooting range
    // without changing the core checksum, and consecutive hits on the same target accumulate into one number.
    Game combatWithNumbers(test, valuesWithSoldiers(1), 1);
    combatWithNumbers.setDamageNumbers(true);
    shootAt(combatWithNumbers, Vec3{0.0f, 0.0f, 10.0f} + CHEST);
    REQUIRE(combatWithNumbers.state().hud.numbers.size() == 1);
    const float firstHitDmg = combatWithNumbers.state().hud.numbers[0].damage;
    CHECK(combatWithNumbers.checksum() == combat.checksum());

    // Wait 12 ticks (0.2 s) and land a second body shot: still ONE number, summed damage, age reset!
    runTicks(combatWithNumbers, 0, 12);
    CHECK(combatWithNumbers.state().hud.numbers[0].age > 0.15f);
    shootAt(combatWithNumbers, Vec3{0.0f, 0.0f, 10.0f} + CHEST);
    REQUIRE(combatWithNumbers.state().hud.numbers.size() == 1);
    CHECK(combatWithNumbers.state().hud.numbers[0].damage == doctest::Approx(firstHitDmg * 2.0f).epsilon(0.5f));
    CHECK(combatWithNumbers.state().hud.numbers[0].age < 0.05f);
}

TEST_CASE("Shooting range: armored dummy, penetration walls, and dummy group are where expected") {
    using namespace range;
    const Values& values = *baseValues();
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    const Map map = buildShootingRange();

    auto damage = [&](const Build& build, Vec3 stand, int dummy) {
        Game game(map, tough, 1, build);
        game.teleportPlayer(stand, 0.0f);
        runTicks(game, 0, 10);
        shootAt(game, map.dummies[static_cast<std::size_t>(dummy)].pos + CHEST);
        return 10000.0f - game.state().soldiers[static_cast<std::size_t>(dummy)].health;
    };
    const Build ap = buildWith(values, {"armor_piercing"});

    // Lane with the two dummies: armored takes half as much with normal ammo.
    const float freeDmg = damage(Build{}, range::BAY_DUMMIES, DUMMY_UNARMORED);
    CHECK(freeDmg > 0.0f);
    CHECK(damage(Build{}, range::BAY_DUMMIES, DUMMY_ARMORED) == doctest::Approx(freeDmg * values.dummy.armorFactor));
    CHECK(damage(ap, range::BAY_DUMMIES, DUMMY_ARMORED) == doctest::Approx(freeDmg));

    // Lane with the two walls: only the thin one can be penetrated, and only with matching ammo.
    CHECK(damage(Build{}, range::BAY_WALLS, DUMMY_BEHIND_THIN) == 0.0f);
    CHECK(damage(ap, range::BAY_WALLS, DUMMY_BEHIND_THIN) > 0.0f);
    CHECK(damage(ap, range::BAY_WALLS, DUMMY_BEHIND_THICK) == 0.0f);

    // Range: dummy at 60 m takes less damage than dummy at 30 m (from spawn).
    const float at30 = damage(Build{}, map.playerSpawn, DUMMY_30M);
    const float at60 = damage(Build{}, map.playerSpawn, DUMMY_60M);
    CHECK(at30 > 0.0f);
    CHECK(at60 > 0.0f);
    CHECK(at60 < at30);
    CHECK(damage(buildWith(values, {"barrel_long"}), map.playerSpawn, DUMMY_60M) > at60);

    // Grenade into the group: at least four of the five dummies take damage.
    Game game(map, tough, 1, buildWith(values, {"grenade_launcher"}));
    game.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    runTicks(game, 0, 30);
    const Vec3 group = map.dummies[DUMMY_GROUP].pos;
    // Find the launch angle where the grenade lands at the group (like a player walking shots in).
    int hitCount = 0;
    for (float height = 1.0f; height < 12.0f && hitCount < 4; height += 0.5f) {
        Game attempt(map, tough, 1, buildWith(values, {"grenade_launcher"}));
        attempt.step({BTN_UNDERBARREL, 0.0f, 0.0f});
        runTicks(attempt, 0, 30);
        const AimAngles aim = aimAt(attempt, group + Vec3{0.0f, height, 0.0f});
        attempt.step({BTN_FIRE, aim.yaw, aim.pitch});
        runTicks(attempt, 0, 240, aim.yaw, aim.pitch);
        hitCount = 0;
        for (int i = DUMMY_GROUP; i < DUMMY_GROUP + 5; ++i) {
            hitCount += attempt.state().soldiers[static_cast<std::size_t>(i)].health < 10000.0f ? 1 : 0;
        }
    }
    CHECK(hitCount >= 4);
}

// ---------------------------------------------------------------------------
// Build: text, saving, recording
// ---------------------------------------------------------------------------

TEST_CASE("Build: to text and back; unknown parts are removed") {
    const Values& values = *baseValues();
    CHECK(toText(Build{}) == "-");
    CHECK(buildFromText("-").empty());
    CHECK(buildFromText("").empty());

    const Build build = buildWith(values, {"red_dot", "silencer", "mag_extended", "camo_sand"});
    const std::string text = toText(build);
    CHECK(text == "optic=red_dot,muzzle=silencer,magazine=mag_extended,cosmetic=camo_sand");
    CHECK(text.find(' ') == std::string::npos);
    CHECK(buildFromText(text) == build);

    // A non-existent part and one in the wrong slot: if its own slot is free,
    // it is moving there (M4b), otherwise removed.
    Build broken = buildFromText("optic=doesnotexist,muzzle=red_dot,barrel=barrel_short,nonsense=x");
    CHECK(sanitize(broken, values) == 1);
    CHECK(toText(broken) == "optic=red_dot,barrel=barrel_short");
    Build occupied = buildFromText("optic=holo,muzzle=red_dot,barrel=barrel_short");
    CHECK(sanitize(occupied, values) == 1);
    CHECK(toText(occupied) == "optic=holo,barrel=barrel_short");
    // An old build (pre-M4b) with the charm in the cosmetic slot: moves to its own slot.
    Build oldBuild = buildFromText("cosmetic=charm_crosshair");
    CHECK(sanitize(oldBuild, values) == 0);
    CHECK(toText(oldBuild) == "charm=charm_crosshair");

    // Only one part per slot: a second one replaces the first.
    Build swap = buildWith(values, {"red_dot"});
    swap.in(Slot::Optic) = "holo";
    CHECK(swap.count() == 1);
    CHECK(computeWeapon(values, swap).optic == OpticKind::Holo);
}

TEST_CASE("Build: five save slots and last used build survive save and load") {
    namespace fs = std::filesystem;
    const Values& values = *baseValues();
    const fs::path file = fs::temp_directory_path() / "milly_test_builds.toml";
    fs::remove(file);

    // Missing file: naked weapons, all slots empty.
    const BuildStore empty = loadBuildStore(file.string(), values);
    CHECK(empty.current == Loadout{});
    for (bool occ : empty.occupied) CHECK_FALSE(occ);
    CHECK(LOADOUT_PRESET_SLOTS == 5);

    BuildStore store;
    store.current = loadoutWith(buildWith(values, {"scope_4x", "bipod", "barrel_long"}));
    store.slots[0] = loadoutWith(buildWith(values, {"red_dot", "silencer"}));
    store.occupied[0] = true;
    store.slots[4] = Loadout{}; // naked weapons can also be saved
    store.occupied[4] = true;
    REQUIRE(saveBuildStore(store, file.string()));

    const BuildStore loaded = loadBuildStore(file.string(), values);
    CHECK(loaded.current == store.current);
    CHECK(loaded.occupied[0]);
    CHECK(loaded.slots[0] == store.slots[0]);
    CHECK_FALSE(loaded.occupied[1]);
    CHECK_FALSE(loaded.occupied[2]);
    CHECK_FALSE(loaded.occupied[3]);
    CHECK(loaded.occupied[4]);
    CHECK(loaded.slots[4] == Loadout{});
    fs::remove(file);
}

TEST_CASE("Build: dynamic loadout slots start at 1, grow via plus up to 5, and stay contiguous") {
    const Values& values = *baseValues();

    // Empty store is normalized to 1 active slot.
    BuildStore s;
    Loadout start = loadoutWith(buildWith(values, {"red_dot"}));
    normalizeLoadoutSlots(s, start);
    CHECK(loadoutSlotCount(s) == 1);
    CHECK(s.activeSlot == 0);
    CHECK(s.occupied[0]);
    CHECK_FALSE(s.occupied[1]);
    CHECK(s.slots[0] == start);

    // Add up to LOADOUT_PRESET_SLOTS (5); the 6th attempt fails with -1.
    for (int i = 1; i < LOADOUT_PRESET_SLOTS; ++i) {
        Loadout l;
        l.primary = (i % 2 == 0) ? WeaponClass::AssaultRifle : WeaponClass::Smg;
        const int idx = addLoadoutSlot(s, l);
        CHECK(idx == i);
        CHECK(loadoutSlotCount(s) == i + 1);
        CHECK(s.activeSlot == i);
        CHECK(s.current == l);
    }
    CHECK(addLoadoutSlot(s, Loadout{}) == -1);
    CHECK(loadoutSlotCount(s) == 5);

    // Deleting in the middle compacts and updates activeSlot.
    s.activeSlot = 3;
    CHECK(deleteLoadoutSlot(s, 1));
    CHECK(loadoutSlotCount(s) == 4);
    CHECK(s.activeSlot == 2);

    // Delete down to 1 slot; the last slot cannot be deleted.
    CHECK(deleteLoadoutSlot(s, 0));
    CHECK(deleteLoadoutSlot(s, 0));
    CHECK(deleteLoadoutSlot(s, 0));
    CHECK(loadoutSlotCount(s) == 1);
    CHECK_FALSE(deleteLoadoutSlot(s, 0));

    // Sparse legacy files (e.g. slot 2 and slot 4) are cleanly compacted + activeSlot preserved.
    const std::string altText =
        "current = \"primary=sniper_rifle\"\n"
        "active = 4\n"
        "slot_2 = \"primary=smg\"\n"
        "slot_4 = \"primary=sniper_rifle\"\n";
    BuildStore alt = buildStoreFromText(altText, values);
    CHECK(alt.activeSlot == 3);
    normalizeLoadoutSlots(alt, Loadout{});
    CHECK(loadoutSlotCount(alt) == 2);
    CHECK(alt.activeSlot == 1);
    CHECK(alt.slots[0].primary == WeaponClass::Smg);
    CHECK(alt.slots[1].primary == WeaponClass::Sniper);

    // Roundtrip via toText/buildStoreFromText preserves activeSlot.
    const BuildStore round = buildStoreFromText(toText(alt), values);
    CHECK(loadoutSlotCount(round) == 2);
    CHECK(round.activeSlot == 1);
    CHECK(round.slots[1].primary == WeaponClass::Sniper);

    // Legacy file without `active` field detects the matching slot from `current`.
    const std::string noActiveText =
        "current = \"primary=lmg\"\n"
        "slot_1 = \"primary=assault_rifle\"\n"
        "slot_2 = \"primary=lmg\"\n";
    const BuildStore noActive = buildStoreFromText(noActiveText, values);
    CHECK(noActive.activeSlot == 1);
}

TEST_CASE("Build: a new build from the workbench applies immediately, with full magazine") {
    const Values& values = *baseValues();
    Game game(buildEmptyMap(), baseValues(), 1);
    runTicks(game, BTN_FIRE, 20);
    CHECK(game.state().weapon.ammo < 30);

    game.setBuild(buildWith(values, {"mag_drum", "grenade_launcher"}));
    CHECK(game.state().weapon.ammo == 75);
    CHECK(game.state().weapon.magazine == 75);
    CHECK(game.state().weapon.underbarrelAmmo == values.grenadeLauncher.magazine);
    CHECK(toText(game.build()) == "underbarrel=grenade_launcher,magazine=mag_drum");

    // Re-applying the same build (workbench opened and closed without changes) also refills the mag.
    runTicks(game, BTN_FIRE, 20);
    REQUIRE(game.state().weapon.ammo < 75);
    game.setBuild(game.build());
    CHECK(game.state().weapon.ammo == 75);
    CHECK_FALSE(game.state().weapon.reloading);

    // Back to naked weapon: underbarrel weapon is gone again.
    game.step({BTN_UNDERBARREL, 0.0f, 0.0f});
    CHECK(game.state().weapon.underbarrelActive);
    game.setBuild(Build{});
    CHECK_FALSE(game.state().weapon.underbarrelActive);
    CHECK(game.state().weapon.underbarrelKind == 0);
    CHECK(game.state().weapon.ammo == 30);
}

TEST_CASE("Values live: a changed attachment number takes effect immediately on the equipped weapon") {
    const Values& values = *baseValues();
    Game game(buildEmptyMap(), baseValues(), 1, buildWith(values, {"muzzle_brake", "mag_extended"}));
    const float before = game.weapon().recoilUp;
    runTicks(game, BTN_FIRE, 20);
    const int ammo = game.state().weapon.ammo;

    game.setValues(valuesWith([](Values& w) {
        for (AttachmentValues& a : w.attachments) {
            if (a.id == "muzzle_brake") a.recoilUp = -0.50f;
        }
    }));
    CHECK(game.weapon().recoilUp == doctest::Approx(values.assaultRifle.recoilUp * 0.5f));
    CHECK(game.weapon().recoilUp < before);
    CHECK(game.state().weapon.ammo == ammo); // magazine is not refilled in the process
    CHECK(toText(game.build()) == "muzzle=muzzle_brake,magazine=mag_extended");

    // If an equipped part is deleted from the file, it falls off the weapon.
    game.setValues(valuesWith([](Values& w) {
        std::erase_if(w.attachments, [](const AttachmentValues& a) { return a.id == "mag_extended"; });
    }));
    CHECK(toText(game.build()) == "muzzle=muzzle_brake");
    CHECK(game.state().weapon.magazine == 30);
    CHECK(game.state().weapon.ammo <= 30);
}

TEST_CASE("Recording: weapon build and workbench changes are recorded") {
    Recording rec = generateTestRecording(7, 50, "range");
    CHECK(rec.scene == "range");
    rec.build = "optic=red_dot,muzzle=silencer";
    rec.buildChanges.push_back({20, "-"});
    rec.buildChanges.push_back({35, "underbarrel=grenade_launcher"});

    std::string err;
    const std::optional<Recording> back = recordingFromText(toText(rec), &err);
    REQUIRE_MESSAGE(back.has_value(), err);
    CHECK(*back == rec);
    CHECK(back->build == "optic=red_dot,muzzle=silencer");
    REQUIRE(back->buildChanges.size() == 2);
    CHECK(back->buildChanges[1].tick == 35);

    // Old recordings (version 1, without build) remain readable: naked weapon.
    const std::string old = "MILLY-RECORDING 1\nscene game\nseed 3\nticks_per_second 60\nconfig 0\nticks 1\n128 0 0\n";
    const std::optional<Recording> legacy = recordingFromText(old, &err);
    REQUIRE_MESSAGE(legacy.has_value(), err);
    CHECK(legacy->build == "-");
    CHECK(legacy->buildChanges.empty());
    CHECK(legacy->ticks.size() == 1);
}

TEST_CASE("Bot: fights on shooting range with full build, uses underbarrel and fire modes, bit-identical") {
    const auto values = loadTestValues();
    const Build build = buildWith(*values, {"scope_2_5x", "muzzle_brake", "barrel_long", "grenade_launcher", "mag_extended",
                                                  "incendiary", "stock_heavy", "grip_tape", "laser", "match_trigger",
                                                  "caliber_conversion", "camo_urban"});
    const Recording rec = generateCombatRecording(values, 2026, 3000, "range", build);
    CHECK(rec.scene == "range");
    CHECK(rec.build == toText(loadoutWith(build)));
    CHECK(rec.ticks.size() == 3000);
    CHECK(rec == generateCombatRecording(values, 2026, 3000, "range", build)); // same seed, same recording

    auto play = [&](const Loadout& with, int* kills, int* explosions, int* modeSwitches) {
        World world(Scene::Range, rec.seed, values, with);
        for (std::size_t t = 0; t < rec.ticks.size(); ++t) {
            world.step(rec.forTick(t));
            for (const Event& e : world.events()) {
                if (explosions && e.kind == EventKind::Explosion) ++*explosions;
                if (modeSwitches && e.kind == EventKind::FireModeSwitch) ++*modeSwitches;
            }
        }
        if (kills) *kills = world.state().game.hud.kills;
        return world.checksum();
    };
    int kills = 0, explosions = 0, modeSwitches = 0;
    const std::uint64_t a = play(loadoutFromText(rec.build), &kills, &explosions, &modeSwitches);
    const std::uint64_t b = play(loadoutFromText(rec.build), nullptr, nullptr, nullptr);
    CHECK(a == b); // two runs, exact same state
    CHECK(kills > 0);
    CHECK(explosions > 0);
    CHECK(modeSwitches > 0);
    // With a different weapon the same recording plays out differently: the build belongs to the recording.
    CHECK(play(Loadout{}, nullptr, nullptr, nullptr) != a);
}

TEST_CASE("Conversion Kits: all 15 single-kit weapons now have 2 distinct kits with core gameplay mechanics") {
    const Values& values = *baseValues();

    struct KitSpec {
        WeaponClass wc;
        const char* id;
    };
    const KitSpec expectedKits[] = {
        {WeaponClass::AssaultRifle, "conv_m4_9mm"},
        {WeaponClass::ScarH, "conv_scar_556"},
        {WeaponClass::AssaultRifleSilenced, "conv_val_sr3m"},
        {WeaponClass::Smg, "conv_mp5_sd"},
        {WeaponClass::P90, "conv_p90_carbine"},
        {WeaponClass::Vector, "conv_vector_burst"},
        {WeaponClass::Shotgun, "conv_r870_slug"},
        {WeaponClass::Dmr, "conv_sks_paratrooper"},
        {WeaponClass::Lmg, "conv_m249_stanag"},
        {WeaponClass::Pistol, "conv_g17_race"},
        {WeaponClass::Deagle, "conv_deagle_357"},
        {WeaponClass::GrenadeLauncher, "conv_m32_airburst"},
        {WeaponClass::Crossbow, "conv_crossbow_compound"},
        {WeaponClass::Rpg, "conv_rpg_thermobaric"},
        {WeaponClass::Flamethrower, "conv_flame_gel"},
    };

    auto conversionCount = [&](WeaponClass wc) {
        int n = 0;
        for (const AttachmentValues* a : partsFor(values, wc)) {
            if (a->slot == Slot::ConversionKit) ++n;
        }
        return n;
    };

    for (const KitSpec& spec : expectedKits) {
        CAPTURE(weaponId(spec.wc));
        CAPTURE(spec.id);
        // DMR has full_auto_conversion (3); Akimbo weapons (Smg, P90, Vector, Pistol, Deagle) also have 3; others have 2.
        const bool hasThirdKit = spec.wc == WeaponClass::Dmr || spec.wc == WeaponClass::Smg ||
                                 spec.wc == WeaponClass::P90 || spec.wc == WeaponClass::Vector ||
                                 spec.wc == WeaponClass::Pistol || spec.wc == WeaponClass::Deagle;
        const int expectedCount = hasThirdKit ? 3 : 2;
        CHECK(conversionCount(spec.wc) == expectedCount);
        const AttachmentValues* kit = findAttachment(values, spec.id, spec.wc);
        REQUIRE(kit != nullptr);
        CHECK(kit->slot == Slot::ConversionKit);
        CHECK(hasAdvantage(*kit));
        CHECK_FALSE(kit->model.empty());
    }
    // Untouched weapons retain their exact conversion counts (Revolver gained Akimbo -> 3).
    CHECK(conversionCount(WeaponClass::Aa12) == 0);
    CHECK(conversionCount(WeaponClass::Sniper) == 2);
    CHECK(conversionCount(WeaponClass::Revolver) == 3);

    // 1. M4A1 9mm SMG: 32-rd mag, faster RPM, less recoil, lighter.
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
        const WeaponValues kit = computeWeapon(values, buildWith(values, {"conv_m4_9mm"}, WeaponClass::AssaultRifle),
                                               WeaponClass::AssaultRifle);
        CHECK(kit.magazine == 32);
        CHECK(kit.fireRate > base.fireRate * 1.15f);
        CHECK(kit.recoilUp < base.recoilUp * 0.75f);
        CHECK(kit.rangeFull < base.rangeFull);
    }

    // 2. SCAR-L 5.56mm: 30-rd mag, faster RPM, lighter, lower per-shot damage.
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::ScarH);
        const WeaponValues kit =
            computeWeapon(values, buildWith(values, {"conv_scar_556"}, WeaponClass::ScarH), WeaponClass::ScarH);
        CHECK(kit.magazine == 30);
        CHECK(kit.fireRate > base.fireRate * 1.20f);
        CHECK(kit.recoilUp < base.recoilUp * 0.75f);
        CHECK(kit.damage < base.damage);
        CHECK(kit.totalWeight < base.totalWeight);
    }

    // 3. AS VAL SR-3M: removes integral suppressor, loud Shot event, faster fire rate & ADS.
    {
        const Build b = buildWith(values, {"conv_val_sr3m"}, WeaponClass::AssaultRifleSilenced);
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::AssaultRifleSilenced);
        const WeaponValues kit = computeWeapon(values, b, WeaponClass::AssaultRifleSilenced);
        CHECK(base.suppressor);
        CHECK_FALSE(kit.suppressor);
        CHECK(kit.muzzleFlashFactor >= 0.99f);
        CHECK(kit.loudness > base.loudness * 3.0f);
        CHECK(kit.fireRate > base.fireRate * 1.30f);

        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(WeaponClass::AssaultRifleSilenced, b));
        REQUIRE(equipWeapon(game, WeaponClass::AssaultRifleSilenced));
        game.step({BTN_FIRE, 0.0f, 0.0f});
        bool loudShot = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Shot) loudShot = true;
            CHECK(ev.kind != EventKind::ShotSuppressed);
        }
        CHECK(loudShot);
    }

    // 4. MP5SD: permanently suppressed with zero muzzle flash and tight recoil.
    {
        const Build b = buildWith(values, {"conv_mp5_sd"}, WeaponClass::Smg);
        const WeaponValues kit = computeWeapon(values, b, WeaponClass::Smg);
        CHECK(kit.suppressor);
        CHECK(kit.muzzleFlashFactor == doctest::Approx(0.0f));
        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(WeaponClass::Smg, b));
        REQUIRE(equipWeapon(game, WeaponClass::Smg));
        game.step({BTN_FIRE, 0.0f, 0.0f});
        bool suppressedShot = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::ShotSuppressed) suppressedShot = true;
        }
        CHECK(suppressedShot);
    }

    // 5. KRISS Vector SDP 2-Round Hyper-Burst: starts in 2-round burst, toggles Burst <-> Semi only (no Auto),
    // keeps +65% burst fire rate and burst pause.
    {
        const Build b = buildWith(values, {"conv_vector_burst"}, WeaponClass::Vector);
        const WeaponValues kit = computeWeapon(values, b, WeaponClass::Vector);
        CHECK(kit.forceBurst);
        CHECK(kit.burstCount == 2);
        CHECK(kit.burstFireRateFactor == doctest::Approx(1.65f));
        CHECK(kit.canSwitchFireMode());
        CHECK(kit.fireModeCount == 2);
        CHECK(kit.defaultFireMode() == FIRE_MODE_BURST);
        CHECK_FALSE(kit.hasFireMode(FIRE_MODE_AUTO));
        CHECK(kit.hasFireMode(FIRE_MODE_BURST));
        CHECK(kit.hasFireMode(FIRE_MODE_SEMI));
        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(WeaponClass::Vector, b));
        REQUIRE(equipWeapon(game, WeaponClass::Vector));
        CHECK(game.state().weapon.fireMode == FIRE_MODE_BURST);
        std::vector<double> shotTimes;
        for (int t = 0; t < 20; ++t) {
            game.step({t == 0 ? static_cast<std::uint32_t>(BTN_FIRE) : 0u, 0.0f, 0.0f});
            for (const Event& e : game.events()) {
                if (e.kind == EventKind::Shot) shotTimes.push_back(t * TICK_DURATION + e.delay);
            }
        }
        REQUIRE(shotTimes.size() == 2);
        const double expectedInterval = 60.0 / (kit.fireRate * kit.burstFireRateFactor);
        CHECK(shotTimes[1] - shotTimes[0] == doctest::Approx(expectedInterval).epsilon(0.002));
        // V cycles Burst -> Semi -> Burst (never Auto).
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        game.step({0, 0.0f, 0.0f});
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_BURST);
    }

    // 6. Remington 870 Rifled Slug Master: 1 slug, helmet penetration, higher head factor, long range.
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::Shotgun);
        const WeaponValues kit =
            computeWeapon(values, buildWith(values, {"conv_r870_slug"}, WeaponClass::Shotgun), WeaponClass::Shotgun);
        CHECK(kit.pellets == 1);
        CHECK(kit.helmetPenetration);
        CHECK(kit.headFactor > base.headFactor * 1.35f);
        CHECK(kit.rangeFull > base.rangeFull * 2.5f);
        CHECK(kit.adsSpread < base.adsSpread * 0.30f);
    }

    // 7. M249 STANAG Assault Magwell: 45-rd mag, half reload time, much lighter.
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::Lmg);
        const WeaponValues kit =
            computeWeapon(values, buildWith(values, {"conv_m249_stanag"}, WeaponClass::Lmg), WeaponClass::Lmg);
        CHECK(kit.magazine == 45);
        CHECK(kit.reloadTime < base.reloadTime * 0.55f);
        CHECK(kit.totalWeight < base.totalWeight - 1.5f);
    }

    // 8. M32 Micro-Airburst & Crossbow Compound: faster speed, flatter gravity, 4-rd drum / helmet pen.
    {
        const WeaponValues baseM32 = computeWeapon(values, Build{}, WeaponClass::GrenadeLauncher);
        const WeaponValues air = computeWeapon(values, buildWith(values, {"conv_m32_airburst"}, WeaponClass::GrenadeLauncher),
                                               WeaponClass::GrenadeLauncher);
        CHECK(air.magazine == 4);
        CHECK(air.projectileSpeed > baseM32.projectileSpeed * 1.5f);
        CHECK(air.projectileGravity < baseM32.projectileGravity * 0.65f);
        CHECK(air.explosionRadius > baseM32.explosionRadius * 1.25f);

        const WeaponValues baseCb = computeWeapon(values, Build{}, WeaponClass::Crossbow);
        const WeaponValues cmp = computeWeapon(values, buildWith(values, {"conv_crossbow_compound"}, WeaponClass::Crossbow),
                                               WeaponClass::Crossbow);
        CHECK(cmp.projectileSpeed > baseCb.projectileSpeed * 1.5f);
        CHECK(cmp.projectileGravity < baseCb.projectileGravity * 0.5f);
        CHECK(cmp.helmetPenetration);
        CHECK(cmp.armoredDamageFactor > baseCb.armoredDamageFactor * 1.4f);
    }

    // 9. RPG-7 Thermobaric Warhead Kit: spawns lingering ground fire zone on rocket impact!
    {
        const Build b = buildWith(values, {"conv_rpg_thermobaric"}, WeaponClass::Rpg);
        const WeaponValues kit = computeWeapon(values, b, WeaponClass::Rpg);
        CHECK(kit.fireZone);
        CHECK(kit.explosionRadius > values.rpg.explosionRadius * 1.35f);
        CHECK(kit.armoredDamageFactor < values.rpg.armoredDamageFactor);

        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(WeaponClass::Rpg, b));
        REQUIRE(equipWeapon(game, WeaponClass::Rpg));
        // Aim downward at floor ~6m ahead so rocket detonates immediately on the ground.
        game.step({BTN_FIRE, 0.0f, -0.35f});
        runTicks(game, 0, 40, 0.0f, -0.35f);
        CHECK_FALSE(game.state().fireZones.empty());
    }

    // 10. M2 Flamethrower Napalm Gel-Stream Kit: longer reach, heavier burn & sticky fire zones.
    {
        const Build b = buildWith(values, {"conv_flame_gel"}, WeaponClass::Flamethrower);
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::Flamethrower);
        const WeaponValues kit = computeWeapon(values, b, WeaponClass::Flamethrower);
        CHECK(kit.fireZone);
        CHECK(kit.rangeFull > base.rangeFull * 1.35f);
        CHECK(kit.burnDamagePerSec >= 30.0f);
        CHECK(kit.burnDuration >= 6.0f);
        CHECK(kit.explosionRadius > base.explosionRadius * 1.25f);
    }
}

TEST_CASE("Per-weapon fire modes: all 18 weapons match exact mode lists, start modes, and V cycling") {
    const Values& values = *baseValues();

    const WeaponClass autoBurstSemi[] = {
        WeaponClass::AssaultRifle, WeaponClass::ScarH, WeaponClass::Smg, WeaponClass::P90, WeaponClass::Vector,
    };
    for (WeaponClass wc : autoBurstSemi) {
        CAPTURE(weaponId(wc));
        const WeaponValues w = computeWeapon(values, Build{}, wc);
        CHECK(w.fireModeCount == 3);
        CHECK(w.canSwitchFireMode());
        CHECK(w.fireModes);
        CHECK(w.defaultFireMode() == FIRE_MODE_AUTO);
        CHECK(w.nextFireMode(FIRE_MODE_AUTO) == FIRE_MODE_BURST);
        CHECK(w.nextFireMode(FIRE_MODE_BURST) == FIRE_MODE_SEMI);
        CHECK(w.nextFireMode(FIRE_MODE_SEMI) == FIRE_MODE_AUTO);

        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(wc, Build{}));
        REQUIRE(equipWeapon(game, wc));
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_BURST);
        CHECK(countEvents(game, EventKind::FireModeSwitch) == 1);
        game.step({0, 0.0f, 0.0f});
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        game.step({0, 0.0f, 0.0f});
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
    }

    const WeaponClass autoSemi[] = {
        WeaponClass::AssaultRifleSilenced, WeaponClass::Aa12, WeaponClass::Lmg,
    };
    for (WeaponClass wc : autoSemi) {
        CAPTURE(weaponId(wc));
        const WeaponValues w = computeWeapon(values, Build{}, wc);
        CHECK(w.fireModeCount == 2);
        CHECK(w.canSwitchFireMode());
        CHECK(w.fireModes);
        CHECK(w.defaultFireMode() == FIRE_MODE_AUTO);
        CHECK_FALSE(w.hasFireMode(FIRE_MODE_BURST));
        CHECK(w.nextFireMode(FIRE_MODE_AUTO) == FIRE_MODE_SEMI);
        CHECK(w.nextFireMode(FIRE_MODE_SEMI) == FIRE_MODE_AUTO);

        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(wc, Build{}));
        REQUIRE(equipWeapon(game, wc));
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        game.step({0, 0.0f, 0.0f});
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
    }

    const WeaponClass fixedSemi[] = {
        WeaponClass::Pistol,   WeaponClass::Dmr,      WeaponClass::Deagle,
        WeaponClass::Revolver, WeaponClass::Shotgun,  WeaponClass::Sniper,
        WeaponClass::GrenadeLauncher, WeaponClass::Crossbow, WeaponClass::Rpg,
        WeaponClass::Browning725, WeaponClass::Kar98k, WeaponClass::BarrettM82,
    };
    for (WeaponClass wc : fixedSemi) {
        CAPTURE(weaponId(wc));
        const WeaponValues w = computeWeapon(values, Build{}, wc);
        CHECK(w.fireModeCount == 1);
        CHECK_FALSE(w.canSwitchFireMode());
        CHECK_FALSE(w.fireModes);
        CHECK(w.defaultFireMode() == FIRE_MODE_SEMI);

        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(wc, Build{}));
        REQUIRE(equipWeapon(game, wc));
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        CHECK(countEvents(game, EventKind::FireModeSwitch) == 0);
    }

    // Fixed Full-Auto (no V toggle): Flamethrower, PKP Pecheneg, MG4.
    for (WeaponClass wc : {WeaponClass::Flamethrower, WeaponClass::PkpPecheneg, WeaponClass::Mg4}) {
        CAPTURE(weaponId(wc));
        const WeaponValues w = computeWeapon(values, Build{}, wc);
        CHECK(w.fireModeCount == 1);
        CHECK_FALSE(w.canSwitchFireMode());
        CHECK_FALSE(w.fireModes);
        CHECK(w.defaultFireMode() == FIRE_MODE_AUTO);
        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(wc, Build{}));
        REQUIRE(equipWeapon(game, wc));
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
        CHECK(countEvents(game, EventKind::FireModeSwitch) == 0);
    }

    // Semi -> Auto select-fire DMRs: Mk 14 EBR & FN FAL (default Semi, V toggles Auto).
    for (WeaponClass wc : {WeaponClass::Mk14Ebr, WeaponClass::FnFal}) {
        CAPTURE(weaponId(wc));
        const WeaponValues w = computeWeapon(values, Build{}, wc);
        CHECK(w.fireModeCount == 2);
        CHECK(w.canSwitchFireMode());
        CHECK(w.fireModes);
        CHECK(w.defaultFireMode() == FIRE_MODE_SEMI);
        CHECK(w.nextFireMode(FIRE_MODE_SEMI) == FIRE_MODE_AUTO);
        CHECK(w.nextFireMode(FIRE_MODE_AUTO) == FIRE_MODE_SEMI);
        Game game(buildEmptyMap(), baseValues(), 1, loadoutWith(wc, Build{}));
        REQUIRE(equipWeapon(game, wc));
        CHECK(game.state().weapon.fireMode == FIRE_MODE_SEMI);
        game.step({BTN_FIRE_MODE, 0.0f, 0.0f});
        CHECK(game.state().weapon.fireMode == FIRE_MODE_AUTO);
        CHECK(countEvents(game, EventKind::FireModeSwitch) == 1);
    }
}

TEST_CASE("Fire mode balancing: burst -15% recoil, switchable semi -15% recoil & -20% ADS spread, fixed semi unchanged") {
    const Values& values = *baseValues();
    CHECK(values.fireModes.burstRecoilFactor == doctest::Approx(0.85f));
    CHECK(values.fireModes.semiRecoilFactor == doctest::Approx(0.85f));
    CHECK(values.fireModes.semiAdsSpreadFactor == doctest::Approx(0.80f));
    CHECK(values.fireModes.burstPauseFactor > 1.0f);

    // Measure first-shot recoil pitch on M4A1 in Auto vs Burst vs Semi.
    auto measureSingleShotPitch = [&](WeaponClass wc, const Build& b, int targetMode) {
        Game g(buildEmptyMap(), baseValues(), 1, loadoutWith(wc, b));
        REQUIRE(equipWeapon(g, wc));
        for (int tries = 0; tries < 4 && g.state().weapon.fireMode != targetMode; ++tries) {
            g.step({BTN_FIRE_MODE, 0.0f, 0.0f});
            g.step({0, 0.0f, 0.0f});
        }
        REQUIRE(g.state().weapon.fireMode == targetMode);
        g.step({BTN_FIRE, 0.0f, 0.0f});
        return g.state().player.recoilPitch;
    };

    const float autoPitch = measureSingleShotPitch(WeaponClass::AssaultRifle, Build{}, FIRE_MODE_AUTO);
    const float burstPitch = measureSingleShotPitch(WeaponClass::AssaultRifle, Build{}, FIRE_MODE_BURST);
    const float semiPitch = measureSingleShotPitch(WeaponClass::AssaultRifle, Build{}, FIRE_MODE_SEMI);
    CHECK(autoPitch > 0.0f);
    CHECK(burstPitch == doctest::Approx(autoPitch * values.fireModes.burstRecoilFactor).epsilon(0.01));
    CHECK(semiPitch == doctest::Approx(autoPitch * values.fireModes.semiRecoilFactor).epsilon(0.01));

    // Measure full-ADS spread on M4A1 (switchable) in Auto vs Burst vs Semi.
    auto measureFullAdsSpread = [&](const std::shared_ptr<const Values>& vals, WeaponClass wc, const Build& b,
                                    int targetMode) {
        Game g(buildEmptyMap(), vals, 1, loadoutWith(wc, b));
        REQUIRE(equipWeapon(g, wc));
        for (int tries = 0; tries < 4 && g.state().weapon.fireMode != targetMode; ++tries) {
            g.step({BTN_FIRE_MODE, 0.0f, 0.0f});
            g.step({0, 0.0f, 0.0f});
        }
        REQUIRE(g.state().weapon.fireMode == targetMode);
        runTicks(g, BTN_AIM, 30);
        REQUIRE(g.state().player.adsRatio == doctest::Approx(1.0f));
        return g.state().weapon.spreadDeg;
    };

    const float m4AdsAuto = measureFullAdsSpread(baseValues(), WeaponClass::AssaultRifle, Build{}, FIRE_MODE_AUTO);
    const float m4AdsBurst = measureFullAdsSpread(baseValues(), WeaponClass::AssaultRifle, Build{}, FIRE_MODE_BURST);
    const float m4AdsSemi = measureFullAdsSpread(baseValues(), WeaponClass::AssaultRifle, Build{}, FIRE_MODE_SEMI);
    CHECK(m4AdsAuto == doctest::Approx(values.assaultRifle.adsSpread).epsilon(0.001));
    CHECK(m4AdsBurst == doctest::Approx(values.assaultRifle.adsSpread).epsilon(0.001));
    CHECK(m4AdsSemi == doctest::Approx(values.assaultRifle.adsSpread * values.fireModes.semiAdsSpreadFactor).epsilon(0.001));

    // Permanently fixed semi-auto weapons (base Glock 17, SCAR-H + SSR) do NOT get the switchable semi ADS bonus.
    const float glockAds = measureFullAdsSpread(baseValues(), WeaponClass::Pistol, Build{}, FIRE_MODE_SEMI);
    CHECK(glockAds == doctest::Approx(values.pistol.adsSpread).epsilon(0.001));

    const Build ssrBuild = buildWith(values, {"ssr_conversion"}, WeaponClass::ScarH);
    const WeaponValues ssrW = computeWeapon(values, ssrBuild, WeaponClass::ScarH);
    const float ssrAds = measureFullAdsSpread(baseValues(), WeaponClass::ScarH, ssrBuild, FIRE_MODE_SEMI);
    CHECK(ssrAds == doctest::Approx(ssrW.adsSpread).epsilon(0.001));

    // Glock 17 with Full-Auto Carbine Kit IS switchable -> gets semi ADS spread reduction when switched to Semi.
    const Build g17FullAuto = buildWith(values, {"carbine_kit"}, WeaponClass::Pistol);
    const WeaponValues g17FaW = computeWeapon(values, g17FullAuto, WeaponClass::Pistol);
    const float g17FaAutoAds = measureFullAdsSpread(baseValues(), WeaponClass::Pistol, g17FullAuto, FIRE_MODE_AUTO);
    const float g17FaSemiAds = measureFullAdsSpread(baseValues(), WeaponClass::Pistol, g17FullAuto, FIRE_MODE_SEMI);
    CHECK(g17FaAutoAds == doctest::Approx(g17FaW.adsSpread).epsilon(0.001));
    CHECK(g17FaSemiAds == doctest::Approx(g17FaW.adsSpread * values.fireModes.semiAdsSpreadFactor).epsilon(0.001));

    // Live reload of [fire_modes] updates spread immediately via Game::setValues.
    {
        auto custom = valuesWith([](Values& v) { v.fireModes.semiAdsSpreadFactor = 0.50f; });
        Game g(buildEmptyMap(), baseValues(), 1);
        g.step({BTN_FIRE_MODE, 0.0f, 0.0f}); // Burst
        g.step({0, 0.0f, 0.0f});
        g.step({BTN_FIRE_MODE, 0.0f, 0.0f}); // Semi
        runTicks(g, BTN_AIM, 30);
        CHECK(g.state().weapon.spreadDeg == doctest::Approx(values.assaultRifle.adsSpread * 0.80f).epsilon(0.001));
        g.setValues(custom);
        g.step({BTN_AIM, 0.0f, 0.0f});
        CHECK(g.state().weapon.spreadDeg == doctest::Approx(values.assaultRifle.adsSpread * 0.50f).epsilon(0.001));
    }
}

TEST_CASE("Save migration: old trigger=full_auto_conversion migrates to conversion slot, fire_mode_conversion dropped") {
    const Values& values = *baseValues();

    // 1. Free conversion slot -> migrates full_auto_conversion from trigger to carbine_kit on Glock 17 & conversion on SKS.
    {
        const std::string text =
            "current = \"primary=dmr;secondary=pistol;dmr:trigger=full_auto_conversion;"
            "pistol:trigger=full_auto_conversion;assault_rifle:trigger=fire_mode_conversion\"\n"
            "slot_1 = \"primary=assault_rifle;assault_rifle:trigger=fire_mode_conversion;"
            "pistol:trigger=full_auto_conversion,conversion=carbine_kit\"\n";
        const BuildStore store = buildStoreFromText(text, values);

        CHECK(store.current.buildOf(WeaponClass::Pistol).in(Slot::Trigger).empty());
        CHECK(store.current.buildOf(WeaponClass::Pistol).in(Slot::ConversionKit) == "carbine_kit");

        CHECK(store.current.buildOf(WeaponClass::Dmr).in(Slot::Trigger).empty());
        CHECK(store.current.buildOf(WeaponClass::Dmr).in(Slot::ConversionKit) == "full_auto_conversion");

        CHECK(store.current.buildOf(WeaponClass::AssaultRifle).in(Slot::Trigger).empty());

        // 2. Occupied conversion slot (carbine_kit) -> keeps carbine_kit, safely clears trigger.
        CHECK(store.slots[0].buildOf(WeaponClass::AssaultRifle).in(Slot::Trigger).empty());
        CHECK(store.slots[0].buildOf(WeaponClass::Pistol).in(Slot::Trigger).empty());
        CHECK(store.slots[0].buildOf(WeaponClass::Pistol).in(Slot::ConversionKit) == "carbine_kit");
    }

    // 3. Invalid/obsolete conversion kit + old trigger=full_auto_conversion -> Pass 1 clears invalid kit,
    //    Pass 2 migrates full_auto_conversion (aliased to carbine_kit on Pistol) into the freed conversion slot.
    {
        Build b;
        b.in(Slot::Trigger) = "full_auto_conversion";
        b.in(Slot::ConversionKit) = "obsolete_nonexistent_kit";
        CHECK(sanitize(b, values, WeaponClass::Pistol) == 1);
        CHECK(b.in(Slot::Trigger).empty());
        CHECK(b.in(Slot::ConversionKit) == "carbine_kit");
    }

    // 4. Progress save drops obsolete unseen badges for fire_mode_conversion.
    {
        Progress p;
        p.unseen = {"assault_rifle:fire_mode_conversion", "assault_rifle:match_trigger", "smg:fire_mode_conversion"};
        const std::string saved = toText(p);
        Progress loaded;
        std::string err;
        REQUIRE_MESSAGE(progressFromText(saved, &loaded, &err), err);
        CHECK(loaded.unseen.size() == 1);
        CHECK(loaded.unseen[0] == "assault_rifle:match_trigger");
    }
}

TEST_CASE("Triggers: precision_trigger and hair_trigger exist on all 14 firearms with tuned effects, excluded on 4 specials") {
    const Values& values = *baseValues();

    const WeaponClass firearms[] = {
        WeaponClass::AssaultRifle, WeaponClass::ScarH,  WeaponClass::AssaultRifleSilenced,
        WeaponClass::Dmr,          WeaponClass::Smg,    WeaponClass::P90,
        WeaponClass::Vector,       WeaponClass::Lmg,    WeaponClass::Shotgun,
        WeaponClass::Aa12,         WeaponClass::Sniper, WeaponClass::Pistol,
        WeaponClass::Deagle,       WeaponClass::Revolver, WeaponClass::Browning725,
        WeaponClass::Kar98k,       WeaponClass::Mk14Ebr, WeaponClass::FnFal,
        WeaponClass::BarrettM82,   WeaponClass::PkpPecheneg, WeaponClass::Mg4,
    };
    const WeaponClass excluded[] = {
        WeaponClass::Rpg, WeaponClass::Flamethrower, WeaponClass::GrenadeLauncher, WeaponClass::Crossbow,
    };

    for (WeaponClass wc : firearms) {
        CAPTURE(weaponId(wc));
        const AttachmentValues* prec = findAttachment(values, "precision_trigger", wc);
        const AttachmentValues* hair = findAttachment(values, "hair_trigger", wc);
        const AttachmentValues* match = findAttachment(values, "match_trigger", wc);
        REQUIRE(prec != nullptr);
        REQUIRE(hair != nullptr);
        REQUIRE(match != nullptr);
        CHECK(prec->slot == Slot::Trigger);
        CHECK(hair->slot == Slot::Trigger);
        CHECK(hasAdvantage(*prec));
        CHECK(hasAdvantage(*hair));

        // Precision Trigger: less recoil, tighter ADS spread (or less sway on Sniper), slightly slower fire rate.
        CHECK(prec->recoilUp < 0.0f);
        CHECK(prec->recoilSide < 0.0f);
        CHECK(prec->fireRate < 0.0f);
        if (wc == WeaponClass::Sniper || wc == WeaponClass::Kar98k || wc == WeaponClass::BarrettM82) {
            CHECK(prec->sway < 0.0f);
        } else {
            CHECK(prec->adsSpread < 0.0f);
        }

        // Hair Trigger: faster fire rate (> Match Trigger), faster sprint-to-fire, noticeably more recoil.
        CHECK(hair->fireRate > match->fireRate);
        CHECK(hair->sprintToFire < 0.0f);
        CHECK(hair->recoilUp > 0.0f);
        CHECK(hair->recoilSide > 0.0f);

        // Verify computed weapon stats reflect both triggers cleanly.
        const WeaponValues base = computeWeapon(values, Build{}, wc);
        const WeaponValues wPrec = computeWeapon(values, buildWith(values, {"precision_trigger"}, wc), wc);
        const WeaponValues wHair = computeWeapon(values, buildWith(values, {"hair_trigger"}, wc), wc);
        CHECK(wPrec.recoilUp < base.recoilUp);
        CHECK(wPrec.fireRate < base.fireRate);
        if (wc == WeaponClass::Sniper || wc == WeaponClass::Kar98k || wc == WeaponClass::BarrettM82) CHECK(wPrec.sway < base.sway);
        else CHECK(wPrec.adsSpread < base.adsSpread);
        CHECK(wHair.fireRate > base.fireRate);
        CHECK(wHair.sprintToFire < base.sprintToFire);
        CHECK(wHair.recoilUp > base.recoilUp);
    }

    for (WeaponClass wc : excluded) {
        CAPTURE(weaponId(wc));
        CHECK(findAttachment(values, "precision_trigger", wc) == nullptr);
        CHECK(findAttachment(values, "hair_trigger", wc) == nullptr);
    }
}

TEST_CASE("Akimbo: 6 supported weapons, slot blocking, sanitize, 2x reserve, Revolver speedloader & rental builds") {
    const Values& values = *baseValues();

    const WeaponClass akimboWeapons[] = {
        WeaponClass::Pistol, WeaponClass::Deagle, WeaponClass::Revolver,
        WeaponClass::Smg,    WeaponClass::P90,    WeaponClass::Vector,
    };
    auto isSupported = [&](WeaponClass wc) {
        for (WeaponClass k : akimboWeapons) {
            if (k == wc) return true;
        }
        return false;
    };

    // Exactly the 6 pistols/SMGs have the Akimbo conversion kit; all other 12 weapons exclude it.
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        CAPTURE(weaponId(wc));
        const AttachmentValues* ak = findAttachment(values, "akimbo", wc);
        if (isSupported(wc)) {
            REQUIRE(ak != nullptr);
            CHECK(ak->slot == Slot::ConversionKit);
            CHECK(ak->akimbo);
            CHECK(hasAdvantage(*ak));
            CHECK(ak->weightKg > 0.0f);
            CHECK(ak->hipSpread > 0.0f);
            CHECK(ak->recoilUp > 0.0f);
            CHECK(ak->recoilSide > 0.0f);
            CHECK(ak->drawTime > 0.0f);
            CHECK(ak->sprintToFire > 0.0f);
        } else if (i < 25) { // later pistols/SMGs may support it
            CHECK(ak == nullptr);
        }
    }

    // Slot blocking, sanitize stripping, stat propagation, 2x reserve, and workbench metrics for all 6 weapons.
    for (WeaponClass wc : akimboWeapons) {
        CAPTURE(weaponId(wc));
        const WeaponValues base = computeWeapon(values, Build{}, wc);
        Build b;
        b.in(Slot::ConversionKit) = "akimbo";
        CHECK(isAkimboBuild(values, b, wc));
        CHECK_FALSE(isAkimboBuild(values, Build{}, wc));

        // Optic, Underbarrel, and Stock are blocked; all other slots remain usable.
        for (int s = 0; s < SLOT_COUNT; ++s) {
            const Slot sl = static_cast<Slot>(s);
            const bool expectBlocked = (sl == Slot::Optic || sl == Slot::Underbarrel || sl == Slot::Stock);
            CHECK(isSlotBlockedByAkimbo(sl) == expectBlocked);
            CHECK(isSlotBlockedByBuild(values, b, wc, sl) == expectBlocked);
            CHECK_FALSE(isSlotBlockedByBuild(values, Build{}, wc, sl));
        }

        // Attach blocked parts (Optic, Stock, and Underbarrel where available) + compatible parts (Laser, Grip).
        Build dirty = b;
        int expectedRemoved = 0;
        if (findAttachment(values, "red_dot", wc)) {
            dirty.in(Slot::Optic) = "red_dot";
            ++expectedRemoved;
        }
        if (findAttachment(values, "vertical_grip", wc)) {
            dirty.in(Slot::Underbarrel) = "vertical_grip";
            ++expectedRemoved;
        }
        if (findAttachment(values, "shoulder_stock", wc)) {
            dirty.in(Slot::Stock) = "shoulder_stock";
            ++expectedRemoved;
        } else if (findAttachment(values, "stock_light", wc)) {
            dirty.in(Slot::Stock) = "stock_light";
            ++expectedRemoved;
        }
        dirty.in(Slot::SideRail) = "laser";
        dirty.in(Slot::Grip) = "grip_tape";

        // Even before sanitize, computeWeapon ignores blocked slots cleanly.
        const WeaponValues wDirty = computeWeapon(values, dirty, wc);
        CHECK(wDirty.akimbo);
        CHECK(wDirty.optic == OpticKind::None);
        CHECK(wDirty.zoom == doctest::Approx(0.0f));
        CHECK(wDirty.underbarrel == UnderbarrelKind::None);
        CHECK_FALSE(wDirty.bipod);
        CHECK(wDirty.laser);

        // sanitize strips Optic, Underbarrel, and Stock while keeping Akimbo and compatible slots.
        CHECK(sanitize(dirty, values, wc) == expectedRemoved);
        CHECK(dirty.in(Slot::Optic).empty());
        CHECK(dirty.in(Slot::Underbarrel).empty());
        CHECK(dirty.in(Slot::Stock).empty());
        CHECK(dirty.in(Slot::ConversionKit) == "akimbo");
        CHECK(dirty.in(Slot::SideRail) == "laser");
        CHECK(dirty.in(Slot::Grip) == "grip_tape");

        // Stat propagation: akimbo flag, 2x reserveMags, added weight, workbench bars & practical stats.
        const WeaponValues w = computeWeapon(values, b, wc);
        CHECK(w.akimbo);
        CHECK(w.reserveMags == base.reserveMags * 2);
        CHECK(w.magazine == base.magazine); // per-hand magazine unchanged
        CHECK(w.totalWeight > base.totalWeight + 0.5f);

        const auto baseBars = coreBars(base);
        const auto akBars = coreBars(w);
        CHECK(akBars[static_cast<std::size_t>(CoreBarKind::FireRate)].value ==
              doctest::Approx(2.0f * baseBars[static_cast<std::size_t>(CoreBarKind::FireRate)].value));
        CHECK(akBars[static_cast<std::size_t>(CoreBarKind::Control)].value <
              baseBars[static_cast<std::size_t>(CoreBarKind::Control)].value);

        const PracticalStats psBase = computePracticalStats(values, base);
        const PracticalStats psAk = computePracticalStats(values, w);
        CHECK(psAk.magazine == base.magazine * 2);
        CHECK(psAk.dps == doctest::Approx(psBase.dps * 2.0f).epsilon(0.01));

        bool hasAkimboToggle = false;
        for (const ExtraStatChange& ch : extraStatChanges(base, w)) {
            if (std::string(ch.id) == "akimbo" && ch.isToggle && ch.after > 0.5f) hasAkimboToggle = true;
        }
        CHECK(hasAkimboToggle);
    }

    // Revolver Akimbo uses single-pass speedloader (~2.4 s total instead of 12 single rounds).
    {
        const WeaponValues revBase = computeWeapon(values, Build{}, WeaponClass::Revolver);
        const WeaponValues revAk =
            computeWeapon(values, buildWith(values, {"akimbo"}, WeaponClass::Revolver), WeaponClass::Revolver);
        CHECK(revBase.singleReload);
        CHECK_FALSE(revAk.singleReload);
        CHECK(revAk.reloadTime == doctest::Approx(2.40f).epsilon(0.05));
    }

    // Rental weapon build generator may roll Akimbo and always respects blocked slots.
    for (WeaponClass wc : akimboWeapons) {
        CAPTURE(weaponId(wc));
        int akimboRolled = 0;
        for (std::uint32_t seed = 1; seed <= 80; ++seed) {
            const Build rental = generateRentalWeaponBuild(values, wc, seed);
            if (isAkimboBuild(values, rental, wc)) {
                ++akimboRolled;
                CHECK(rental.in(Slot::Optic).empty());
                CHECK(rental.in(Slot::Underbarrel).empty());
                CHECK(rental.in(Slot::Stock).empty());
            }
        }
        CHECK(akimboRolled >= 1);
    }

    // PvP config loads akimbo_damage_factor.
    CHECK(values.pvp.akimboDamageFactor == doctest::Approx(0.75f));
}

TEST_CASE("10 new attachments: exact stats, overrides, trade-offs, combat headshot, and extraStatChanges") {
    const Values& values = *baseValues();
    // Exact counts pin the 25 weapons these parts were balanced for; later weapons choose their parts freely.
    auto countWeaponsWith = [&](const char* id, int weapons = 25) {
        int n = 0;
        for (int i = 0; i < weapons; ++i) {
            if (findAttachment(values, id, static_cast<WeaponClass>(i)) != nullptr) ++n;
        }
        return n;
    };

    // 1. Heavy Suppressor (silencer_heavy): 19 weapons, shotgun Salvo-12 override,
    //    sniper/Kar98k/Barrett sway bonus, clear trade-off vs. standard Suppressor.
    CHECK(countWeaponsWith("silencer_heavy") == 19);
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
        const WeaponValues stdSil = computeWeapon(values, buildWith(values, {"silencer"}), WeaponClass::AssaultRifle);
        const WeaponValues hvySil = computeWeapon(values, buildWith(values, {"silencer_heavy"}), WeaponClass::AssaultRifle);
        CHECK(hvySil.suppressor);
        CHECK(hvySil.loudness == doctest::Approx(base.loudness * 0.15f));
        CHECK(hvySil.muzzleFlashFactor == doctest::Approx(0.0f));
        CHECK(hvySil.rangeFull == doctest::Approx(base.rangeFull * 1.15f));
        CHECK(hvySil.rangeFull > stdSil.rangeFull);
        CHECK(hvySil.recoilUp == doctest::Approx(base.recoilUp * 0.88f));
        CHECK(hvySil.recoilSide == doctest::Approx(base.recoilSide * 0.90f));
        CHECK(hvySil.totalWeight == doctest::Approx(base.weightKg + 0.80f));
        CHECK(hvySil.totalWeight > stdSil.totalWeight);
        CHECK(hvySil.adsTime > stdSil.adsTime);

        for (WeaponClass sg : {WeaponClass::Shotgun, WeaponClass::Aa12, WeaponClass::Browning725}) {
            CAPTURE(weaponId(sg));
            const AttachmentValues& a = part(values, "silencer_heavy", sg);
            CHECK(a.name == "Heavy 12ga Suppressor");
            CHECK(a.model == "silencer_shotgun_heavy");
            CHECK(a.recoilUp == doctest::Approx(-0.15f));
            CHECK(a.recoilSide == doctest::Approx(-0.12f));
            CHECK(a.pelletSpread == doctest::Approx(-0.15f));
            CHECK(a.adsTime == doctest::Approx(0.16f));
            CHECK(a.weightKg == doctest::Approx(0.98f));
        }
        CHECK(part(values, "silencer_heavy", WeaponClass::Pistol).weightKg == doctest::Approx(0.42f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Deagle).weightKg == doctest::Approx(0.55f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Smg).weightKg == doctest::Approx(0.65f));
        CHECK(part(values, "silencer_heavy", WeaponClass::P90).weightKg == doctest::Approx(0.65f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Vector).weightKg == doctest::Approx(0.65f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Lmg).weightKg == doctest::Approx(1.05f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Sniper).weightKg == doctest::Approx(1.10f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Sniper).sway == doctest::Approx(-0.12f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Kar98k).weightKg == doctest::Approx(0.90f));
        CHECK(part(values, "silencer_heavy", WeaponClass::Kar98k).sway == doctest::Approx(-0.10f));
    }

    // 2. Dual-Port Heavy Brake (heavy_brake): beats brake/compensator combined recoil, louder & brighter.
    CHECK(countWeaponsWith("heavy_brake") == 19);
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
        const WeaponValues brake = computeWeapon(values, buildWith(values, {"muzzle_brake"}), WeaponClass::AssaultRifle);
        const WeaponValues comp = computeWeapon(values, buildWith(values, {"compensator"}), WeaponClass::AssaultRifle);
        const WeaponValues heavy = computeWeapon(values, buildWith(values, {"heavy_brake"}), WeaponClass::AssaultRifle);
        CHECK(heavy.recoilUp < brake.recoilUp);
        CHECK(heavy.recoilSide < brake.recoilSide);
        CHECK(heavy.recoilUp < comp.recoilUp);
        CHECK(heavy.adsCameraKickFactor == doctest::Approx(0.85f));
        CHECK(heavy.loudness == doctest::Approx(base.loudness * 1.30f));
        CHECK(heavy.muzzleFlashFactor == doctest::Approx(base.muzzleFlashFactor * 1.40f));
        CHECK(heavy.adsTime > brake.adsTime);
        CHECK(part(values, "heavy_brake", WeaponClass::Deagle).weightKg == doctest::Approx(0.20f));
        CHECK(part(values, "heavy_brake", WeaponClass::Revolver).weightKg == doctest::Approx(0.20f));
        CHECK(part(values, "heavy_brake", WeaponClass::Sniper).weightKg == doctest::Approx(0.42f));
        CHECK(part(values, "heavy_brake", WeaponClass::Lmg).weightKg == doctest::Approx(0.42f));
    }

    // 3. Rubberized Control Grip (grip_control): all 20 weapons, recoil + kick + sniper/Kar98k sway vs. ADS/STF.
    CHECK(countWeaponsWith("grip_control", WEAPON_COUNT) == WEAPON_COUNT);
    {
        const AttachmentValues& gc = part(values, "grip_control", WeaponClass::AssaultRifle);
        CHECK(gc.recoilUp == doctest::Approx(-0.12f));
        CHECK(gc.recoilSide == doctest::Approx(-0.12f));
        CHECK(gc.cameraKick == doctest::Approx(-0.15f));
        CHECK(gc.adsTime == doctest::Approx(0.06f));
        CHECK(gc.sprintToFire == doctest::Approx(0.06f));
        CHECK(gc.weightKg == doctest::Approx(0.18f));
        CHECK(part(values, "grip_control", WeaponClass::Pistol).weightKg == doctest::Approx(0.10f));
        CHECK(part(values, "grip_control", WeaponClass::Sniper).sway == doctest::Approx(-0.15f));
        CHECK(part(values, "grip_control", WeaponClass::Kar98k).sway == doctest::Approx(-0.15f));
    }

    // 4. CQB Foregrip (hipfire_grip): 17 weapons like vertical_grip, -25% hip spread, -10% recoil up, +8% ADS.
    CHECK(countWeaponsWith("hipfire_grip") == 17);
    {
        const AttachmentValues& hg = part(values, "hipfire_grip", WeaponClass::AssaultRifle);
        CHECK(hg.hipSpread == doctest::Approx(-0.25f));
        CHECK(hg.recoilUp == doctest::Approx(-0.10f));
        CHECK(hg.adsTime == doctest::Approx(0.08f));
        CHECK(hg.weightKg == doctest::Approx(0.25f));
        CHECK(findAttachment(values, "hipfire_grip", WeaponClass::Sniper) == nullptr);
        CHECK(findAttachment(values, "hipfire_grip", WeaponClass::Kar98k) == nullptr);
    }

    // 5. Stubby Stabilizer Grip (stubby_grip): 20 weapons, sniper/Kar98k/Barrett sway override.
    CHECK(countWeaponsWith("stubby_grip") == 20);
    {
        const AttachmentValues& sg = part(values, "stubby_grip", WeaponClass::AssaultRifle);
        CHECK(sg.recoilSide == doctest::Approx(-0.20f));
        CHECK(sg.adsSpread == doctest::Approx(-0.15f));
        CHECK(sg.cameraKick == doctest::Approx(-0.10f));
        CHECK(sg.adsMoveSpeed == doctest::Approx(-0.08f));
        CHECK(sg.weightKg == doctest::Approx(0.22f));
        CHECK(part(values, "stubby_grip", WeaponClass::Sniper).adsSpread == doctest::Approx(0.0f));
        CHECK(part(values, "stubby_grip", WeaponClass::Sniper).sway == doctest::Approx(-0.15f));
        CHECK(part(values, "stubby_grip", WeaponClass::Kar98k).sway == doctest::Approx(-0.15f));
    }

    // 6. Fast Magazine (mag_fast): 14 mag weapons, keeps mag capacity, accelerates EVERY reload by 25%.
    CHECK(countWeaponsWith("mag_fast") == 14);
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
        const Build fastBuild = buildWith(values, {"mag_fast"}, WeaponClass::AssaultRifle);
        const WeaponValues fast = computeWeapon(values, fastBuild, WeaponClass::AssaultRifle);
        CHECK(fast.magazine == base.magazine);
        CHECK(fast.reloadTime == doctest::Approx(base.reloadTime * 0.75f));
        CHECK(fast.drawTime == doctest::Approx(base.drawTime * 0.90f));
        CHECK(fast.sprintToFire > base.sprintToFire);
        CHECK(part(values, "mag_fast", WeaponClass::Pistol).weightKg == doctest::Approx(0.12f));
        CHECK(part(values, "mag_fast", WeaponClass::Deagle).weightKg == doctest::Approx(0.12f));

        // Verify consecutive reloads are BOTH faster (unlike Dual Magazine).
        Game gBase(buildEmptyMap(), baseValues(), 1, Build{});
        Game gFast(buildEmptyMap(), baseValues(), 1, fastBuild);
        const int baseTicks = measureReload(gBase);
        const int fastFirst = measureReload(gFast);
        const int fastSecond = measureReload(gFast);
        CHECK(fastFirst < baseTicks - 10);
        CHECK(std::abs(fastSecond - fastFirst) <= 1);
    }

    // 7. +P Overpressure Ammo (overpressure): 18 bullet weapons, +20% range, +10% dmg, +10 cm pen, heavy recoil/noise.
    CHECK(countWeaponsWith("overpressure") == 18);
    {
        const AttachmentValues& op = part(values, "overpressure", WeaponClass::AssaultRifle);
        CHECK(op.range == doctest::Approx(0.20f));
        CHECK(op.damage == doctest::Approx(0.10f));
        CHECK(op.penetration == doctest::Approx(0.10f));
        CHECK(op.recoilUp == doctest::Approx(0.22f));
        CHECK(op.recoilSide == doctest::Approx(0.15f));
        CHECK(op.loudness == doctest::Approx(0.20f));
        CHECK(op.muzzleFlash == doctest::Approx(0.25f));
        CHECK(op.weightKg == doctest::Approx(0.0f));
    }

    // 8. Match Precision Ammo (match_ammo): 18 bullet weapons, +20% headshot mult measured in combat + extraStatChanges!
    CHECK(countWeaponsWith("match_ammo") == 18);
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
        const Build matchBuild = buildWith(values, {"match_ammo"}, WeaponClass::AssaultRifle);
        const WeaponValues match = computeWeapon(values, matchBuild, WeaponClass::AssaultRifle);
        CHECK(match.headFactor == doctest::Approx(base.headFactor * 1.20f));
        CHECK(match.adsSpread == doctest::Approx(base.adsSpread * 0.65f));
        CHECK(match.rangeFull == doctest::Approx(base.rangeFull * 1.15f));
        CHECK(match.fireRate == doctest::Approx(base.fireRate * 0.90f));
        CHECK(match.armoredDamageFactor == doctest::Approx(base.armoredDamageFactor * 0.90f));
        CHECK(part(values, "match_ammo", WeaponClass::Sniper).sway == doctest::Approx(-0.12f));
        CHECK(part(values, "match_ammo", WeaponClass::Kar98k).sway == doctest::Approx(-0.12f));

        // Workbench delta panel exposes "headshot_mult" as a positive change.
        bool foundHeadshotDelta = false;
        for (const ExtraStatChange& sc : extraStatChanges(base, match)) {
            if (std::string(sc.id) == "headshot_mult") {
                foundHeadshotDelta = true;
                CHECK_FALSE(sc.isToggle);
                CHECK(sc.before == doctest::Approx(base.headFactor));
                CHECK(sc.after == doctest::Approx(match.headFactor));
                CHECK(sc.rating > 0);
            }
        }
        CHECK(foundHeadshotDelta);

        // Actual in-game headshot damage is 20% higher against an unarmored dummy.
        const auto tough = valuesWith([](Values& w) {
            w.dummy.health = 10000.0f;
            forMeasurements(w);
        });
        const Vec3 pos{0.0f, 0.0f, 10.0f};
        auto headDmg = [&](const Build& b) {
            Game game(mapWithDummies({{pos, PI, false}}), tough, 1, b);
            shootAt(game, pos + HEAD);
            return 10000.0f - game.state().soldiers[0].health;
        };
        const float nakedHead = headDmg(Build{});
        const float matchHead = headDmg(matchBuild);
        CHECK(matchHead == doctest::Approx(nakedHead * 1.20f).epsilon(0.002));
    }

    // 9. Marksman Cheek-Rest Stock (stock_precision): sniper_rifle ONLY, big sway & kick reduction.
    CHECK(countWeaponsWith("stock_precision") == 1);
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        CAPTURE(weaponId(wc));
        CHECK((findAttachment(values, "stock_precision", wc) != nullptr) == (wc == WeaponClass::Sniper));
    }
    {
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::Sniper);
        const WeaponValues heavy =
            computeWeapon(values, buildWith(values, {"stock_heavy"}, WeaponClass::Sniper), WeaponClass::Sniper);
        const WeaponValues prec =
            computeWeapon(values, buildWith(values, {"stock_precision"}, WeaponClass::Sniper), WeaponClass::Sniper);
        CHECK(prec.sway == doctest::Approx(base.sway * 0.65f));
        CHECK(prec.sway < heavy.sway);
        CHECK(prec.adsCameraKickFactor < heavy.adsCameraKickFactor);
        CHECK(prec.recoilUp < heavy.recoilUp);
        CHECK(prec.adsMoveSpeedFactor == doctest::Approx(base.adsMoveSpeedFactor * 0.85f));
        CHECK(prec.totalWeight == doctest::Approx(base.weightKg + 0.65f));
    }

    // 10. Barrel Counterweight (counterweight): all 20 weapons, NO laser beam, recoil + kick + sniper sway.
    CHECK(countWeaponsWith("counterweight", WEAPON_COUNT) == WEAPON_COUNT);
    {
        const Build cwBuild = buildWith(values, {"counterweight"}, WeaponClass::AssaultRifle);
        const WeaponValues base = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
        const WeaponValues cw = computeWeapon(values, cwBuild, WeaponClass::AssaultRifle);
        CHECK_FALSE(cw.laser);
        CHECK(cw.recoilUp == doctest::Approx(base.recoilUp * 0.90f));
        CHECK(cw.recoilSide == doctest::Approx(base.recoilSide * 0.90f));
        CHECK(cw.adsCameraKickFactor == doctest::Approx(0.85f));
        CHECK(cw.totalWeight == doctest::Approx(base.weightKg + 0.35f));
        CHECK(part(values, "counterweight", WeaponClass::Pistol).weightKg == doctest::Approx(0.18f));
        CHECK(part(values, "counterweight", WeaponClass::Deagle).weightKg == doctest::Approx(0.22f));
        CHECK(part(values, "counterweight", WeaponClass::Revolver).weightKg == doctest::Approx(0.20f));
        CHECK(part(values, "counterweight", WeaponClass::Sniper).sway == doctest::Approx(-0.18f));
        CHECK(part(values, "counterweight", WeaponClass::Kar98k).sway == doctest::Approx(-0.18f));

        Game game(buildEmptyMap(), baseValues(), 1, cwBuild);
        runTicks(game, 0, 5);
        CHECK_FALSE(game.state().weapon.laserOn);
    }
}

TEST_CASE("Kar98k: attachment slots, overrides, and both conversion kits (Obrez & Grabenmagazin)") {
    const Values& values = *baseValues();
    const WeaponClass K = WeaponClass::Kar98k;

    CHECK_FALSE(hasSlot(values, K, Slot::Magazine));
    CHECK(hasSlot(values, K, Slot::Optic));
    CHECK(hasSlot(values, K, Slot::Muzzle));
    CHECK(hasSlot(values, K, Slot::Underbarrel));
    CHECK(hasSlot(values, K, Slot::ConversionKit));

    int convCount = 0;
    for (const AttachmentValues* a : partsFor(values, K)) {
        if (a->slot == Slot::ConversionKit) ++convCount;
    }
    CHECK(convCount == 2);

    const WeaponValues base = computeWeapon(values, Build{}, K);
    const WeaponValues obrez = computeWeapon(values, buildWith(values, {"conv_kar98k_obrez"}, K), K);
    const WeaponValues trench = computeWeapon(values, buildWith(values, {"conv_kar98k_trench"}, K), K);

    // Obrez Scout Carbine Kit: agile, lighter, faster bolt & ADS, shorter range & lower damage.
    CHECK(obrez.totalWeight == doctest::Approx(base.weightKg - 1.25f));
    CHECK(obrez.adsTime < base.adsTime * 0.75f);
    CHECK(obrez.fireRate > base.fireRate * 1.25f);
    CHECK(obrez.hipSpread < base.hipSpread * 0.70f);
    CHECK(obrez.damage < base.damage);
    CHECK(obrez.rangeFull < base.rangeFull);
    CHECK(obrez.sway > base.sway);

    // Grabenmagazin 10-Round Trench Kit: 10 rounds, helmet penetration, armor bonus, extended range, steadier sway.
    CHECK(trench.magazine == 10);
    CHECK(trench.helmetPenetration);
    CHECK(trench.armoredDamageFactor > base.armoredDamageFactor * 1.20f);
    CHECK(trench.penetration == doctest::Approx(base.penetration + 0.12f));
    CHECK(trench.rangeFull > base.rangeFull * 1.20f);
    CHECK(trench.sway < base.sway);
    CHECK(trench.reloadTime > base.reloadTime);
    CHECK(trench.totalWeight == doctest::Approx(base.weightKg + 0.75f));

    // Kar98k-specific overrides take effect cleanly.
    const WeaponValues scout = computeWeapon(values, buildWith(values, {"quickscope_optic"}, K), K);
    CHECK(scout.zoom == doctest::Approx(3.5f));
    const WeaponValues ap = computeWeapon(values, buildWith(values, {"armor_piercing"}, K), K);
    CHECK(ap.helmetPenetration);
}

TEST_CASE("Weapon groups in attachments.toml: @all, @<category> and ! select weapons in table order") {
    const std::string attachments = readConfigFile("attachments.toml");
    std::string err;
    auto weaponsOf = [&](const std::string& list) {
        err.clear();
        const std::string part = "\n[test_part]\nname = \"Test\"\nslot = \"cosmetic\"\nweapons = " + list + "\n";
        const auto loaded = loadValuesFromText(readConfigFile("player.toml"), readConfigFile("weapons.toml"),
                                               readConfigFile("enemies.toml"), attachments + part, &err);
        std::vector<WeaponClass> found;
        if (!loaded) return found;
        for (const AttachmentValues& a : loaded->attachments) {
            if (a.id == "test_part") found.push_back(a.weaponClass);
        }
        return found;
    };
    using W = WeaponClass;
    using List = std::vector<WeaponClass>;
    CHECK(weaponsOf("[\"@all\"]").size() == static_cast<std::size_t>(WEAPON_COUNT));
    INFO(err);
    List expected;
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const W wc = static_cast<W>(i);
        if ((isPistol(wc) && wc != W::Deagle) || wc == W::Mg4) expected.push_back(wc);
    }
    CHECK(weaponsOf("[\"mg4\", \"@pistols\", \"!deagle\"]") == expected);
    CHECK(weaponsOf("[\"@all\", \"!@all\", \"rpg\", \"rpg\"]") == List{W::Rpg});
    for (const char* bad : {"[\"@nothing\"]", "[\"!nothing\"]", "[\"\"]", "[\"!\"]", "[\"@\"]", "[3]", "[\"rpg\", \"!rpg\"]"}) {
        CAPTURE(bad);
        CHECK(weaponsOf(bad).empty());
        CHECK(err.find("test_part") != std::string::npos);
    }
}

TEST_CASE("Central weapon table: ids, members and archetypes are consistent") {
    const Values& values = *baseValues();
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        CAPTURE(weaponId(wc));
        CHECK(weaponFromId(weaponId(wc)) == wc);
        CHECK(values.baseWeapon(wc).weaponClass == wc);
        // Borrowed behavior must come from a weapon that has its own.
        CHECK(weaponArchetype(weaponArchetype(wc)) == weaponArchetype(wc));
        CHECK(weaponInfo(wc).figureLength > 0.0f);
    }
    // Corrupt values from the network must stay harmless.
    CHECK_FALSE(actsLike(static_cast<WeaponClass>(255), WeaponClass::AssaultRifle));
    CHECK(std::string(weaponId(static_cast<WeaponClass>(255))) == "assault_rifle");
}
