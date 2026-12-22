// Unit tests for workbench practical stats and random build generation (core/build.cpp & core/progress.cpp).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/random.h"

#include <cmath>
#include <set>
#include <string>

using namespace milly;
using namespace test_helpers;

TEST_CASE("Workbench practical stats: computed dynamically for all weapons and react to attachments") {
    const auto valuesPtr = loadTestValues();
    REQUIRE(valuesPtr != nullptr);
    const Values& values = *valuesPtr;

    // All weapons must yield valid, positive, finite practical stats (generic for 9+ weapons).
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass k = static_cast<WeaponClass>(i);
        const WeaponValues w = computeWeapon(values, Build{}, k);
        const PracticalStats p = computePracticalStats(values, w);
        CAPTURE(weaponId(k));
        CHECK(p.soldierHealth == doctest::Approx(values.soldier.health));
        CHECK(p.bodyHitsClose >= 1);
        CHECK(p.bodyHitsDistant >= p.bodyHitsClose);
        CHECK(p.headHitsClose >= 1);
        CHECK(p.headHitsDistant >= p.headHitsClose);
        CHECK(p.dps > 0.0f);
        CHECK(std::isfinite(p.dps));
        CHECK(p.ttkBody25m >= 0.0f);
        CHECK(p.ttkHead25m >= 0.0f);
        CHECK(p.reloadTactical > 0.0f);
        CHECK(p.reloadEmpty >= p.reloadTactical);
        CHECK(p.magazine == w.magazine);
        CHECK(p.weightKg == doctest::Approx(w.totalWeight));
        CHECK(p.hearRangeMeters >= 0.0f);
    }

    // Concrete check for M4A1 (naked vs silencer + hollow point):
    const WeaponValues m4Naked = computeWeapon(values, Build{}, WeaponClass::AssaultRifle);
    const PracticalStats pNaked = computePracticalStats(values, m4Naked);
    // M4A1: 28 damage vs configured soldier HP (120 HP -> 5 body hits close, 2 headshots close).
    const int expectedBody = std::max(1, static_cast<int>(std::ceil(values.soldier.health / m4Naked.damage - 1.0e-4f)));
    const int expectedHead =
        std::max(1, static_cast<int>(std::ceil(values.soldier.health / (m4Naked.damage * m4Naked.headFactor) - 1.0e-4f)));
    CHECK(pNaked.bodyHitsClose == expectedBody);
    CHECK(pNaked.headHitsClose == expectedHead);
    CHECK(pNaked.ttkHead25m == doctest::Approx(static_cast<float>(expectedHead - 1) * (60.0f / m4Naked.fireRate)));
    CHECK(pNaked.ttkBody25m == doctest::Approx(static_cast<float>(expectedBody - 1) * (60.0f / m4Naked.fireRate)));
    CHECK(pNaked.dps == doctest::Approx(m4Naked.damage * m4Naked.fireRate / 60.0f));
    CHECK(pNaked.hearRangeMeters == doctest::Approx(values.perception.hearRangeShot * m4Naked.loudness));
    CHECK(pNaked.reloadEmpty == doctest::Approx(m4Naked.reloadTime + m4Naked.reloadEmpty));

    // With silencer, shot hearing range drops noticeably.
    Build withSilencer;
    withSilencer.in(Slot::Muzzle) = "silencer";
    const PracticalStats pSil = computePracticalStats(values, computeWeapon(values, withSilencer, WeaponClass::AssaultRifle));
    CHECK(pSil.hearRangeMeters < pNaked.hearRangeMeters);

    // If soldier.health changes (e.g. from enemies.toml), required hits increase automatically.
    Values moreHp = values;
    moreHp.soldier.health = 200.0f;
    const PracticalStats p200 = computePracticalStats(moreHp, m4Naked);
    CHECK(p200.bodyHitsClose > pNaked.bodyHitsClose);
    CHECK(p200.ttkBody25m > pNaked.ttkBody25m);

    // Single-shell reload (Remington 870): full reload from empty > 1 shell.
    const WeaponValues shotgun = computeWeapon(values, Build{}, WeaponClass::Shotgun);
    const PracticalStats pShotgun = computePracticalStats(values, shotgun);
    CHECK(pShotgun.singleReload);
    CHECK(pShotgun.reloadEmpty > pShotgun.reloadTactical);
    CHECK(pShotgun.bodyHitsClose == 1);

    // Single-shot projectile weapon (Tactical Crossbow, mag = 1, silent): DPS uses reload cycle, TTK includes flight time.
    CHECK(WEAPON_COUNT == 25);
    const WeaponValues crossbow = computeWeapon(values, Build{}, WeaponClass::Crossbow);
    const PracticalStats pCrossbow = computePracticalStats(values, crossbow, 25.0f);
    CHECK(pCrossbow.bodyHitsClose == 1);
    CHECK(pCrossbow.headHitsClose == 1);
    CHECK(pCrossbow.hearRangeMeters == doctest::Approx(0.0f));
    CHECK(pCrossbow.ttkBody25m == doctest::Approx(25.0f / crossbow.projectileSpeed));
    CHECK(pCrossbow.dps == doctest::Approx(crossbow.damage / std::max(60.0f / crossbow.fireRate, crossbow.reloadTime)));

    // Other new weapons (AA-12, Revolver, Deagle, P90, Vector): realistic practical stats.
    const PracticalStats pAa12 = computePracticalStats(values, computeWeapon(values, Build{}, WeaponClass::Aa12));
    CHECK_FALSE(pAa12.singleReload);
    CHECK(pAa12.bodyHitsClose == 1);
    const PracticalStats pRev = computePracticalStats(values, computeWeapon(values, Build{}, WeaponClass::Revolver));
    CHECK(pRev.singleReload);
    CHECK(pRev.headHitsClose == 1);
    CHECK(pRev.reloadEmpty > pRev.reloadTactical);
    const PracticalStats pDeagle = computePracticalStats(values, computeWeapon(values, Build{}, WeaponClass::Deagle));
    CHECK(pDeagle.headHitsClose == 1);
    CHECK(pDeagle.bodyHitsClose == 2);
    const PracticalStats pVector = computePracticalStats(values, computeWeapon(values, Build{}, WeaponClass::Vector));
    const PracticalStats pP90 = computePracticalStats(values, computeWeapon(values, Build{}, WeaponClass::P90));
    CHECK(pVector.dps > pP90.dps); // 1200/min vs 950/min at similar damage
}

TEST_CASE("Workbench random build: deterministic, respects unlocks, sandbox, and variety") {
    const auto valuesPtr = loadTestValues();
    REQUIRE(valuesPtr != nullptr);
    const Values& values = *valuesPtr;

    // 1. Determinism: same seed yields exact same build.
    Random r1(1337), r2(1337);
    const Build a = generateRandomBuild(values, WeaponClass::AssaultRifle, nullptr, r1);
    const Build b = generateRandomBuild(values, WeaponClass::AssaultRifle, nullptr, r2);
    CHECK(a == b);
    CHECK_FALSE(a.empty());

    // 2. Different seeds produce variety (and occasionally empty slots).
    std::set<std::string> variants;
    bool hadEmptySlot = false;
    for (std::uint64_t seed = 1; seed <= 24; ++seed) {
        Random gen(seed * 97 + 3);
        const Build build = generateRandomBuild(values, WeaponClass::AssaultRifle, nullptr, gen, true, 0.25f);
        Build copy = build;
        CHECK(sanitize(copy, values, WeaponClass::AssaultRifle) == 0); // 100% valid
        CHECK(copy == build);
        variants.insert(toText(build));
        for (int s = 0; s < SLOT_COUNT; ++s) {
            const Slot sl = static_cast<Slot>(s);
            if (!isCosmeticSlot(sl) && hasSlot(values, WeaponClass::AssaultRifle, sl) && build.in(sl).empty()) {
                hadEmptySlot = true;
            }
        }
    }
    CHECK(variants.size() >= 10);
    CHECK(hadEmptySlot);

    // 3. Respects unlocks (fresh save: level 1 -> only level 1 unlocked parts, locked weapon empty).
    Progress fresh;
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass k = static_cast<WeaponClass>(i);
        Random gen(100 + static_cast<std::uint64_t>(i));
        const Build build = generateRandomBuild(values, k, &fresh, gen, true, 0.0f);
        if (!isWeaponUnlocked(values, fresh, k)) {
            CHECK(build.empty());
            continue;
        }
        for (int s = 0; s < SLOT_COUNT; ++s) {
            const std::string& id = build.part[static_cast<std::size_t>(s)];
            if (id.empty()) continue;
            CAPTURE(weaponId(k));
            CAPTURE(id);
            CHECK(isPartUnlocked(values, fresh, k, id));
            const AttachmentValues* att = findAttachment(values, id, k);
            REQUIRE(att != nullptr);
            CHECK(att->slot == static_cast<Slot>(s));
        }
        // effectiveLoadout must not strip anything.
        Loadout lo;
        lo.buildOf(k) = build;
        const Loadout eff = effectiveLoadout(lo, values, &fresh);
        CHECK(eff.buildOf(k) == build);
    }

    // 4. Sandbox (p == nullptr): all weapons (even normally locked ones) can be randomly built.
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass k = static_cast<WeaponClass>(i);
        Random gen(500 + static_cast<std::uint64_t>(i));
        const Build build = generateRandomBuild(values, k, nullptr, gen, false, 0.0f);
        CHECK_FALSE(build.empty());
        for (int s = 0; s < SLOT_COUNT; ++s) {
            const Slot sl = static_cast<Slot>(s);
            if (isCosmeticSlot(sl)) CHECK(build.in(sl).empty());
        }
    }
}

TEST_CASE("Workbench category short names: all 8 categories and all 16 weapons return exact short strings") {
    CHECK(CATEGORY_COUNT == 8);
    CHECK(std::string(categoryShortName(WeaponCategory::AssaultRifles)) == "AR");
    CHECK(std::string(categoryShortName(WeaponCategory::Smgs)) == "SMG");
    CHECK(std::string(categoryShortName(WeaponCategory::Shotguns)) == "SHOTGUN");
    CHECK(std::string(categoryShortName(WeaponCategory::Dmr)) == "DMR");
    CHECK(std::string(categoryShortName(WeaponCategory::SniperRifles)) == "SNIPER");
    CHECK(std::string(categoryShortName(WeaponCategory::Lmgs)) == "LMG");
    CHECK(std::string(categoryShortName(WeaponCategory::Pistols)) == "PISTOL");
    CHECK(std::string(categoryShortName(WeaponCategory::SpecialWeapons)) == "SPECIAL");

    // All 16 weapons must return a valid, non-empty short name.
    CHECK(std::string(weaponCategoryShortName(WeaponClass::AssaultRifle)) == "AR");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::AssaultRifleSilenced)) == "AR");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Smg)) == "SMG");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::P90)) == "SMG");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Vector)) == "SMG");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Shotgun)) == "SHOTGUN");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Aa12)) == "SHOTGUN");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Dmr)) == "DMR");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Sniper)) == "SNIPER");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Lmg)) == "LMG");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Pistol)) == "PISTOL");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Deagle)) == "PISTOL");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Revolver)) == "PISTOL");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::GrenadeLauncher)) == "SPECIAL");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Crossbow)) == "SPECIAL");
    CHECK(std::string(weaponCategoryShortName(WeaponClass::Rpg)) == "SPECIAL");

    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass k = static_cast<WeaponClass>(i);
        const std::string shortStr = weaponCategoryShortName(k);
        CHECK_FALSE(shortStr.empty());
        CHECK(shortStr == categoryShortName(weaponCategory(k)));
    }
}

TEST_CASE("KillstreakKind: metadata, default loadout, serialization, builds.toml, and backward compatibility") {
    const auto valuesPtr = loadTestValues();
    REQUIRE(valuesPtr != nullptr);
    const Values& values = *valuesPtr;

    // 1. Metadata, default kills (5 / 9 / 13), and slot keys ([4] / [5] / [6])
    CHECK(KILLSTREAK_COUNT == 10); // 10 killstreaks incl. K9 Unit & A-10 Strafe
    CHECK(KILLSTREAK_SLOTS == 3);
    CHECK(std::string(killstreakSlotKey(0)) == "[4]");
    CHECK(std::string(killstreakSlotKey(1)) == "[5]");
    CHECK(std::string(killstreakSlotKey(2)) == "[6]");
    CHECK(std::string(killstreakSlotKey(3)) == "");

    const KillstreakInfo uav = killstreakInfo(KillstreakKind::Uav);
    const KillstreakInfo mortar = killstreakInfo(KillstreakKind::MortarStrike);
    const KillstreakInfo overdrive = killstreakInfo(KillstreakKind::Overdrive);
    CHECK(uav.defaultKills == 7);
    CHECK(mortar.defaultKills == 14);
    CHECK(overdrive.defaultKills == 18);
    CHECK(killstreakKills(values.killstreaks, KillstreakKind::Uav) == 7);
    CHECK(killstreakKills(values.killstreaks, KillstreakKind::MortarStrike) == 14);
    CHECK(killstreakKills(values.killstreaks, KillstreakKind::Overdrive) == 18);
    CHECK(std::string(uav.id) == "uav");
    CHECK(std::string(mortar.id) == "mortar");
    CHECK(std::string(overdrive.id) == "overdrive");
    CHECK(std::string(uav.icon) == "streak_uav");
    CHECK(std::string(mortar.icon) == "streak_mortar");
    CHECK(std::string(overdrive.icon) == "streak_overdrive");
    CHECK(killstreakFromId("uav") == KillstreakKind::Uav);
    CHECK(killstreakFromId("mortar") == KillstreakKind::MortarStrike);
    CHECK(killstreakFromId("mortar") == KillstreakKind::MortarStrike);
    CHECK(killstreakFromId("overdrive") == KillstreakKind::Overdrive);
    CHECK_FALSE(killstreakFromId("unknown").has_value());

    // 2. Default loadout has {Uav, MortarStrike, Overdrive} and writes NO ;killstreaks= in the default case (100% backward compatible!)
    Loadout defLoadout;
    CHECK(defLoadout.killstreaks == DEFAULT_KILLSTREAKS);
    CHECK(toText(defLoadout) == "primary=assault_rifle");
    CHECK(toTextEquipped(defLoadout) == "primary=assault_rifle");

    // 3. Legacy --build texts & legacy builds.toml without killstreaks field cleanly read the default
    const Loadout oldLoadout = loadoutFromText("primary=smg;tactical=smoke;smg:optic=red_dot");
    CHECK(oldLoadout.killstreaks == DEFAULT_KILLSTREAKS);
    CHECK(toText(oldLoadout) == "primary=smg;tactical=smoke;smg:optic=red_dot");

    const Loadout preM4 = loadoutFromText("optic=red_dot,tactical=smoke");
    CHECK(preM4.killstreaks == DEFAULT_KILLSTREAKS);

    const std::string oldBuildsToml =
        "current = \"primary=smg;smg:optic=holo\"\n"
        "slot_1 = \"primary=lmg;perks=tough\"\n";
    const BuildStore oldStore = buildStoreFromText(oldBuildsToml, values);
    CHECK(oldStore.current.killstreaks == DEFAULT_KILLSTREAKS);
    CHECK(oldStore.occupied[0]);
    CHECK(oldStore.slots[0].killstreaks == DEFAULT_KILLSTREAKS);

    // 4. Custom killstreak order: roundtrip via --build text, toTextEquipped & BuildStore (builds.toml)
    Loadout custom;
    custom.primary = WeaponClass::Vector;
    setKillstreakSlot(custom, 0, KillstreakKind::Overdrive);
    CHECK(custom.killstreaks[0] == KillstreakKind::Overdrive);
    CHECK(custom.killstreaks[1] == KillstreakKind::MortarStrike);
    CHECK(custom.killstreaks[2] == KillstreakKind::Uav);

    const std::string customText = toText(custom);
    CHECK(customText.find(";killstreaks=overdrive,mortar,uav") != std::string::npos);
    CHECK(loadoutFromText(customText) == custom);
    CHECK(loadoutFromText(toTextEquipped(custom)) == custom);

    // Standalone killstreaks=... CLI string without semicolon
    const Loadout onlyKs = loadoutFromText("killstreaks=mortar,overdrive,uav");
    CHECK(onlyKs.killstreaks[0] == KillstreakKind::MortarStrike);
    CHECK(onlyKs.killstreaks[1] == KillstreakKind::Overdrive);
    CHECK(onlyKs.killstreaks[2] == KillstreakKind::Uav);

    // Roundtrip via BuildStore (builds.toml)
    BuildStore store;
    store.current = custom;
    store.slots[2] = onlyKs;
    store.occupied[2] = true;
    const BuildStore loaded = buildStoreFromText(toText(store), values);
    CHECK(loaded.current == custom);
    CHECK(loaded.occupied[2]);
    CHECK(loaded.slots[2] == onlyKs);

    // 5. Duplicates / invalid entries are deterministically repaired in sanitize()
    Loadout dup = loadoutFromText("primary=assault_rifle;killstreaks=uav,uav,doesnotexist");
    const int fixed = sanitize(dup, values);
    CHECK(fixed >= 1);
    std::set<KillstreakKind> unique(dup.killstreaks.begin(), dup.killstreaks.end());
    CHECK(unique.size() == 3);
}

TEST_CASE("KillstreakKind in game core: configured slots from loadout are respected on keys 4/5/6") {
    Values w = *loadTestValues();
    w.killstreaks.uavKills = 1;
    w.killstreaks.mortarKills = 2;
    w.killstreaks.overdriveKills = 3;
    const auto values = std::make_shared<const Values>(w);

    Map k = buildEmptyMap();
    k.waves = true;
    k.entrances = {{0.0f, 0.0f, 35.0f}};

    // Slot 0 ([4]) = Overdrive (3 kills), Slot 1 ([5]) = UAV (1 kill), Slot 2 ([6]) = MortarStrike (2 kills).
    Loadout lo;
    lo.killstreaks = {KillstreakKind::Overdrive, KillstreakKind::Uav, KillstreakKind::MortarStrike};

    Game game(k, values, 77, lo);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();

    // 1 kill -> Slot 1 (bit 1, UAV) must become ready, Slot 0 (bit 0, Overdrive) NOT yet!
    const Vec3 pos{0.0f, 0.0f, 8.0f};
    REQUIRE(game.spawnEnemy(EnemyType::Soldier, pos, 0.0f) >= 0);
    game.teleportPlayer(pos + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
    runTicks(game, 0, 2);
    game.step({BTN_KNIFE, 0.0f, 0.0f});
    runTicks(game, 0, seconds(values->knife.duration) + 3);

    CHECK(game.state().player.killstreak == 1);
    CHECK((game.state().player.streakReadyMask & (1u << 0)) == 0);
    CHECK((game.state().player.streakReadyMask & (1u << 1)) != 0);

    // Key 5 (BTN_STREAK_2, Slot 1) now triggers the configured UAV!
    game.step({BTN_STREAK_2, 0.0f, 0.0f});
    CHECK(game.state().waves.uavRemaining > 1.0f);
    CHECK((game.state().player.streakReadyMask & (1u << 1)) == 0);
}
