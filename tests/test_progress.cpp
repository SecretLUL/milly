// Tests for M4b "Grind" (PLAN.md, section 11): player and
// weapon levels, unlocks, perks, camos, daily and weekly challenges,
// save file with backup, and what counts for a kill.
// Tests intentionally avoid hardcoded starting values so tuning in config/ does not break them.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

using namespace milly;
using namespace test_helpers;

namespace {

constexpr WeaponClass ASSAULT = WeaponClass::AssaultRifle, SMG = WeaponClass::Smg, SHOTGUN = WeaponClass::Shotgun,
                      PISTOL = WeaponClass::Pistol, SNIPER = WeaponClass::Sniper;

std::shared_ptr<const Values> baseValues() {
    static const std::shared_ptr<const Values> values = [] {
        Values v = *loadTestValues();
        v.soldier.count = 0;
        return std::make_shared<const Values>(v);
    }();
    return values;
}

// Total XP needed for this level.
int xpForPlayerLevel(const Values& v, int level) {
    return level <= 1 ? 0 : v.progress.playerXp[static_cast<std::size_t>(level - 2)];
}
int xpForWeaponLevel(const Values& v, int level) {
    return level <= 1 ? 0 : v.progress.weaponXp[static_cast<std::size_t>(level - 2)];
}

ProgressEvent kill(int weapon, bool headshot = false, EnemyType type = EnemyType::Soldier,
                   KillSource source = KillSource::Weapon, int xp = 100) {
    ProgressEvent e;
    e.kind = ProgressEvent::Kind::Kill;
    e.enemy = type;
    e.source = source;
    e.weapon = source == KillSource::Weapon ? weapon : -1;
    e.headshot = headshot;
    e.xp = xp;
    return e;
}

std::string tmpDir(const std::string& name) {
    const std::filesystem::path p = std::filesystem::temp_directory_path() / ("milly_test_" + name);
    std::filesystem::remove_all(p);
    std::filesystem::create_directories(p);
    return p.string();
}

std::string readText(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

void writeText(const std::string& file, const std::string& text) {
    std::ofstream(file, std::ios::binary) << text;
}

} // namespace

// ---------------------------------------------------------------------------
// Config files
// ---------------------------------------------------------------------------

// (v4.0 Operation Fortress: +10 new perks -> 21 perks total.)
TEST_CASE("Progress: perks.toml has the 21 perks; two unlocked from start, others up to level 50") {
    const Values& v = *baseValues();
    REQUIRE(v.perks.size() == 21);
    int fromStart = 0, latest = 0;
    for (const PerkValues& p : v.perks) {
        CAPTURE(p.id);
        CHECK_FALSE(p.name.empty());
        CHECK_FALSE(p.description.empty());
        fromStart += p.unlockLevel == 1 ? 1 : 0;
        latest = std::max(latest, p.unlockLevel);
    }
    CHECK(fromStart == 2);
    CHECK(latest <= 50);
    for (const char* id : {"quick_hands", "grenade_belt", "sprint_reflex", "heavy_vest", "plate_pro",
                           "quiet_step", "ammo_belt", "tough", "medic", "looter", "gunsmith"}) {
        CAPTURE(id);
        CHECK(findPerk(v, id) != nullptr);
    }
    const PerkValues* medic = findPerk(v, "medic");
    REQUIRE(medic != nullptr);
    CHECK(medic->slot == 3);
    CHECK(medic->unlockLevel == 32);
    CHECK(medic->reviveDuration == doctest::Approx(-0.50f));
    // Only "Gunsmith" opens the third weapon slot; it brings bonus ammo for every special weapon.
    for (const PerkValues& p : v.perks) {
        CAPTURE(p.id);
        CHECK(p.thirdWeaponSlot == (p.id == "gunsmith"));
    }
    const PerkValues* gs = findPerk(v, "gunsmith");
    REQUIRE(gs != nullptr);
    int specialSum = 0;
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass cl = static_cast<WeaponClass>(k);
        if (!isSpecialWeapon(cl)) continue;
        CAPTURE(weaponId(cl));
        const int bonus = gs->reserveSpecialFor(cl);
        CHECK(bonus >= 0);
        specialSum += bonus;
    }
    CHECK(specialSum > 0);
}

TEST_CASE("Progress: every attachment of every weapon is unlocked exactly once, every weapon level grants something") {
    const Values& v = *baseValues();
    const ProgressValues& pv = v.progress;
    REQUIRE(pv.loaded);
    CHECK(maxWeaponLevel(pv) == 20);
    CHECK(maxPlayerLevel(pv) == 100);
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass weaponClass = static_cast<WeaponClass>(k);
        CAPTURE(weaponId(weaponClass));
        std::map<std::string, int> level;
        for (const auto& [part, l] : pv.partUnlockLevel[static_cast<std::size_t>(k)]) level[part] = l;
        int fromStart = 0;
        for (const AttachmentValues* a : partsFor(v, weaponClass)) {
            CAPTURE(a->id);
            if (a->slot == Slot::Charm) {
                bool found = false;
                for (const auto& [part, l] : pv.charmUnlockLevel) found = found || part == a->id;
                for (const TrophyChallenge& tr : pv.trophyChallenges) found = found || tr.partId == a->id;
                CHECK(found);
                continue;
            }
            bool playerSkin = false;
            for (const auto& [part, l] : pv.skinUnlockLevel) playerSkin = playerSkin || part == a->id;
            if (playerSkin) {
                CHECK(a->slot == Slot::Cosmetic);
                CHECK(level.count(a->id) == 0);
                bool alsoChallenge = false;
                for (const CamoChallenge& t : pv.camoChallenges) alsoChallenge = alsoChallenge || t.partId == a->id;
                CHECK_FALSE(alsoChallenge);
                continue;
            }
            bool challenge = false;
            for (const CamoChallenge& t : pv.camoChallenges) challenge = challenge || t.partId == a->id;
            if (challenge) {
                CHECK(level.count(a->id) == 0);
                continue;
            }
            REQUIRE(level.count(a->id) == 1); // listed in [unlock.<weapon>]
            fromStart += level[a->id] == 1 ? 1 : 0;
        }
        CHECK(fromStart >= 1);
        CHECK(fromStart <= 2); // "a few parts" from the start
        // Every level 2 to 20 grants one to three parts (counting the three camo colors).
        for (int l = 2; l <= maxWeaponLevel(pv); ++l) {
            int added = 0;
            for (const auto& [part, at] : pv.partUnlockLevel[static_cast<std::size_t>(k)]) added += at == l ? 1 : 0;
            CAPTURE(l);
            CHECK(added >= 1);
            CHECK(added <= 3);
        }
        // The three camo colors from M2 are unlocked via weapon level.
        for (const char* camo : {"camo_olive", "camo_sand", "camo_urban"}) CHECK(level.count(camo) == 1);
    }
}

TEST_CASE("Progress: player level unlocks weapons, smoke grenade, perk slots and charms") {
    const Values& v = *baseValues();
    Progress prog;
    CHECK(isWeaponUnlocked(v, prog, ASSAULT));
    CHECK(isWeaponUnlocked(v, prog, PISTOL));
    CHECK_FALSE(isWeaponUnlocked(v, prog, SMG));
    CHECK_FALSE(isWeaponUnlocked(v, prog, SHOTGUN));
    CHECK_FALSE(isSmokeUnlocked(v, prog));
    CHECK(unlockedPerkSlots(v, prog) == 1);
    CHECK_FALSE(isPartUnlocked(v, prog, ASSAULT, "charm_crosshair"));
    // Player level 100: everything unlocked.
    prog.playerXp = xpForPlayerLevel(v, 100);
    CHECK(playerLevel(v.progress, prog.playerXp).level == 100);
    CHECK(playerLevel(v.progress, prog.playerXp).maxed);
    CHECK(isWeaponUnlocked(v, prog, SMG));
    CHECK(isWeaponUnlocked(v, prog, SHOTGUN));
    CHECK(isSmokeUnlocked(v, prog));
    CHECK(unlockedPerkSlots(v, prog) == PERK_SLOTS);
    for (const PerkValues& p : v.perks) CHECK(isPerkUnlocked(v, prog, p.id));
    for (const char* a : {"charm_crosshair", "charm_dogtag", "charm_cube", "charm_star"}) CHECK(isPartUnlocked(v, prog, SMG, a));
    // Right at the boundary: SMG from its level, one below not yet.
    const int smgAt = v.progress.weaponUnlockLevel[static_cast<std::size_t>(SMG)];
    prog.playerXp = xpForPlayerLevel(v, smgAt) - 1;
    CHECK_FALSE(isWeaponUnlocked(v, prog, SMG));
    prog.playerXp += 1;
    CHECK(isWeaponUnlocked(v, prog, SMG));
}

TEST_CASE("Progress: level from XP, with XP in level and XP needed for next") {
    ProgressValues pv;
    pv.weaponXp = {100, 300, 600};
    CHECK(weaponLevel(pv, 0).level == 1);
    CHECK(weaponLevel(pv, 0).xpForLevel == 100);
    CHECK(weaponLevel(pv, 99).level == 1);
    CHECK(weaponLevel(pv, 100).level == 2);
    CHECK(weaponLevel(pv, 250).xpInLevel == 150);
    CHECK(weaponLevel(pv, 250).xpForLevel == 200);
    CHECK(weaponLevel(pv, 600).level == 4);
    CHECK(weaponLevel(pv, 600).maxed);
    CHECK(weaponLevel(pv, 99999).level == 4);
}

// ---------------------------------------------------------------------------
// Locked and effective
// ---------------------------------------------------------------------------

TEST_CASE("Progress: fresh start - locked parts, weapon, smoke grenade and perks are omitted") {
    const Values& v = *baseValues();
    // Ammar's build before M4b: shotgun as primary, smoke grenade, many parts.
    const std::string old =
        "primary=shotgun;tactical=smoke;assault_rifle:optic=thermal,muzzle=compensator,barrel=barrel_long,underbarrel="
        "grenade_launcher,magazine=mag_drum,stock=stock_heavy,grip=grip_ergonomic,side_rail=laser,trigger="
        "match_trigger,conversion=caliber_conversion,cosmetic=camo_sand;shotgun:optic=red_dot,muzzle=choke_tight;pistol:"
        "optic=red_dot,muzzle=silencer,magazine=mag_drum,grip=grip_tape";
    Loadout wish = loadoutFromText(old);
    CHECK(sanitize(wish, v) == 0);
    Progress prog; // Player level 1, all weapons at level 1
    const Loadout l = effectiveLoadout(wish, v, &prog);
    CHECK(l.primary == ASSAULT); // shotgun is still locked
    CHECK_FALSE(l.smoke);        // smoke grenade too
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        for (const std::string& part : l.builds[static_cast<std::size_t>(k)].part) {
            CAPTURE(part);
            if (!part.empty()) CHECK(isPartUnlocked(v, prog, static_cast<WeaponClass>(k), part));
        }
    }
    CHECK(l.buildOf(PISTOL).in(Slot::Grip) == "grip_tape"); // level 1 part stays on
    CHECK(l.buildOf(PISTOL).in(Slot::Muzzle).empty());
    // With everything unlocked, everything stays on.
    prog.playerXp = xpForPlayerLevel(v, 100);
    for (WeaponProgress& wp : prog.weapons) wp.xp = xpForWeaponLevel(v, 20);
    CHECK(effectiveLoadout(wish, v, &prog) == wish);
    // Without progress (sandbox): everything as-is.
    Progress fresh;
    CHECK(effectiveLoadout(wish, v, nullptr) == wish);
    (void)fresh;
}

TEST_CASE("Progress: perks in loadout (text, sanitize, slots and locks)") {
    const Values& v = *baseValues();
    // Since M5d (step 16.4) every perk belongs to a fixed slot: Tough and Quiet Step are both "Survival"
    // (slot 3). An old loadout with both keeps the first one.
    Loadout l = loadoutFromText("primary=smg;perks=tough,quiet_step,tough,doesnotexist;smg:optic=holo");
    CHECK(l.perks[0] == "tough"); // right after reading: order from text
    CHECK(sanitize(l, v) == 2); // Quiet Step (same slot) and duplicate Tough (4th doesn't even fit)
    CHECK(l.perks[0].empty());
    CHECK(l.perks[1].empty());
    CHECK(l.perks[2] == "tough");
    CHECK(toText(l) == "primary=smg;perks=tough;smg:optic=holo");
    Loadout again = loadoutFromText(toText(l));
    sanitize(again, v);
    CHECK(again == l);
    // Without perks, nothing about them is in the text (old recordings and builds stay identical).
    CHECK(toText(loadoutFromText("primary=smg;smg:optic=holo")) == "primary=smg;smg:optic=holo");
    // Level 1: one slot, only the two starting perks.
    Progress prog;
    Loadout three = loadoutFromText("perks=tough,quick_hands,sprint_reflex");
    sanitize(three, v);
    const Loadout eff = effectiveLoadout(three, v, &prog);
    int count = 0;
    for (const std::string& p : eff.perks) count += p.empty() ? 0 : 1;
    CHECK(count == 1);
    CHECK(isPerkUnlocked(v, prog, eff.perks[0]));
}

TEST_CASE("Perk slots (M5d, step 16.4): each perk has its slot, at most one per slot") {
    const Values& v = *baseValues();
    // The split from PLAN.md (clarification 4).
    const char* const TEMPO[] = {"quick_hands", "sprint_reflex", "plate_pro",
                                 "marathon",    "stalker",       "quickswap", "field_engineer"};
    const char* const EQUIPMENT[] = {"grenade_belt", "ammo_belt", "looter",           "gunsmith",
                                     "war_profiteer", "hardline", "pack_master",      "demolition_expert"};
    const char* const SURVIVAL[] = {"tough", "medic", "heavy_vest", "quiet_step", "vampire", "flak_jacket"};
    REQUIRE(v.perks.size() == 21);
    // Every perk belongs to exactly one of the three slots.
    for (const PerkValues& p : v.perks) {
        CAPTURE(p.id);
        CHECK(p.slot >= 1);
        CHECK(p.slot <= 3);
    }
    for (const char* id : TEMPO) {
        REQUIRE(findPerk(v, id));
        CHECK(findPerk(v, id)->slot == 1);
    }
    for (const char* id : EQUIPMENT) {
        REQUIRE(findPerk(v, id));
        CHECK(findPerk(v, id)->slot == 2);
    }
    for (const char* id : SURVIVAL) CHECK(findPerk(v, id)->slot == 3);
    CHECK(std::string(perkSlotName(0)) == "Tempo");
    CHECK(std::string(perkSlotName(1)) == "Equipment");
    CHECK(std::string(perkSlotName(2)) == "Survival");

    // A perk only fits into its own slot.
    CHECK(perkFitsSlot(v, "sprint_reflex", 0));
    CHECK_FALSE(perkFitsSlot(v, "sprint_reflex", 1));
    CHECK_FALSE(perkFitsSlot(v, "sprint_reflex", 2));
    CHECK(perkFitsSlot(v, "looter", 1));
    CHECK_FALSE(perkFitsSlot(v, "looter", 0));
    CHECK(perkFitsSlot(v, "heavy_vest", 2));
    CHECK_FALSE(perkFitsSlot(v, "doesnotexist", 0));

    // Wrong slot is rejected: if someone manually puts a perk in a foreign slot, they don't get it there.
    Loadout wrong;
    wrong.perks = {"tough", "sprint_reflex", "looter"}; // all three in wrong slot
    CHECK(sanitize(wrong, v) == 0);                      // none dropped, each moves to its own slot
    CHECK(wrong.perks[0] == "sprint_reflex");
    CHECK(wrong.perks[1] == "looter");
    CHECK(wrong.perks[2] == "tough");

    // Old loadout with two perks from the same group: first one stays (PLAN.md, 16.4).
    Loadout old = loadoutFromText("perks=quick_hands,plate_pro");
    CHECK(sanitize(old, v) == 1);
    CHECK(old.perks[0] == "quick_hands");
    CHECK(old.perks[1].empty());
    CHECK(old.perks[2].empty());
    Loadout old3 = loadoutFromText("perks=looter,ammo_belt,grenade_belt");
    CHECK(sanitize(old3, v) == 2);
    CHECK(old3.perks[0].empty());
    CHECK(old3.perks[1] == "looter");
    CHECK(old3.perks[2].empty());

    // Effect counts at most one perk per slot, even if loadout arrives unsanitized.
    Loadout raw = loadoutFromText("perks=quick_hands,plate_pro,sprint_reflex");
    const PerkEffect effect = computePerkEffect(v, raw);
    CHECK(effect.reloadFactor == doctest::Approx(0.75f)); // Quick Hands applies
    CHECK(effect.plateFactor == doctest::Approx(1.0f));   // Plate Pro does not (same slot)
    CHECK(effect.sprintToFireFactor == doctest::Approx(1.0f));
    Loadout good = loadoutFromText("perks=quick_hands,grenade_belt,heavy_vest");
    sanitize(good, v);
    const PerkEffect all = computePerkEffect(v, good);
    CHECK(all.reloadFactor == doctest::Approx(0.75f));
    CHECK(all.fragGrenades == 1);
    CHECK(all.vestPlates == 1);
    CHECK(all.reviveFactor == doctest::Approx(1.0f));

    // Perk "Medic" (slot 3 "Survival") halves revive time in co-op.
    CHECK(perkFitsSlot(v, "medic", 2));
    CHECK_FALSE(perkFitsSlot(v, "medic", 0));
    Loadout withMedic = loadoutFromText("perks=medic");
    sanitize(withMedic, v);
    CHECK(withMedic.perks[2] == "medic");
    CHECK(computePerkEffect(v, withMedic).reviveFactor == doctest::Approx(0.50f));

    // Slots 2 and 3 unlock via player level (progress.toml: 5 and 10, since 2026-11-24).
    Progress prog;
    CHECK(isPerkSlotUnlocked(v, prog, 0));
    CHECK_FALSE(isPerkSlotUnlocked(v, prog, 1));
    CHECK_FALSE(isPerkSlotUnlocked(v, prog, 2));
    CHECK_FALSE(isPerkSlotUnlocked(v, prog, 3));
    // Level 1: a perk from slot 3 does not count, even if it's the only one (its slot is still locked).
    Loadout onlyThree = loadoutFromText("perks=quiet_step");
    sanitize(onlyThree, v);
    const Loadout w1 = effectiveLoadout(onlyThree, v, &prog);
    CHECK(w1.perks[0].empty());
    CHECK(w1.perks[1].empty());
    CHECK(w1.perks[2].empty());
    // Without save (sandbox) everything stays.
    CHECK(effectiveLoadout(good, v, nullptr) == good);

    // Perks without `slot` (old perks.toml) still fit in any slot.
    Values without = v;
    for (PerkValues& p : without.perks) p.slot = 0;
    Loadout free = loadoutFromText("perks=tough,quiet_step,tough");
    CHECK(sanitize(free, without) == 1);
    CHECK(free.perks[0] == "tough");
    CHECK(free.perks[1] == "quiet_step");
    CHECK(free.perks[2].empty());
    CHECK(perkFitsSlot(without, "tough", 0));
}

TEST_CASE("Counters for summary and stats (M5d, step 16): recording, saving, old saves") {
    const Values& v = *baseValues();
    Progress prog;
    // Headshot kills per weapon.
    ProgressEvent killEvt;
    killEvt.kind = ProgressEvent::Kind::Kill;
    killEvt.source = KillSource::Weapon;
    killEvt.weapon = static_cast<int>(WeaponClass::Smg);
    killEvt.xp = 10;
    killEvt.headshot = true;
    recordProgressEvent(prog, v, killEvt);
    killEvt.headshot = false;
    recordProgressEvent(prog, v, killEvt);
    CHECK(prog.weapon(WeaponClass::Smg).kills == 2);
    CHECK(prog.weapon(WeaponClass::Smg).headKills == 1);
    CHECK(prog.weapon(WeaponClass::AssaultRifle).headKills == 0);

    // Round end: shots and hits per weapon, best values.
    HudState round;
    round.kills = 17;
    round.longestHit = 118.4f;
    round.damageSum = 2345.0f;
    round.weapons[static_cast<std::size_t>(WeaponClass::Smg)] = {200, 96};
    round.weapons[static_cast<std::size_t>(WeaponClass::Pistol)] = {12, 5};
    recordRoundEnd(prog, 6, 300.0f, round);
    CHECK(prog.stats.rounds == 1);
    CHECK(prog.stats.bestWave == 6);
    CHECK(prog.stats.bestKills == 17);
    CHECK(prog.stats.longestHit == doctest::Approx(118.4f));
    CHECK(prog.weapon(WeaponClass::Smg).shots == 200);
    CHECK(prog.weapon(WeaponClass::Smg).hits == 96);
    CHECK(prog.weapon(WeaponClass::Pistol).shots == 12);
    // A weaker round does not lower best values, shots keep accumulating.
    HudState second;
    second.kills = 3;
    second.longestHit = 20.0f;
    second.weapons[static_cast<std::size_t>(WeaponClass::Smg)] = {50, 10};
    recordRoundEnd(prog, 2, 60.0f, second);
    CHECK(prog.stats.bestKills == 17);
    CHECK(prog.stats.longestHit == doctest::Approx(118.4f));
    CHECK(prog.weapon(WeaponClass::Smg).shots == 250);
    CHECK(prog.weapon(WeaponClass::Smg).hits == 106);

    // Save and load.
    prog.unseen = {"smg:holo", "perk:tough"};
    Progress read;
    std::string error;
    REQUIRE(progressFromText(toText(prog), &read, &error));
    CHECK(read.weapon(WeaponClass::Smg).headKills == 1);
    CHECK(read.weapon(WeaponClass::Smg).shots == 250);
    CHECK(read.weapon(WeaponClass::Smg).hits == 106);
    CHECK(read.stats.bestKills == 17);
    CHECK(read.stats.longestHit == doctest::Approx(118.4f));
    CHECK(read.unseen == prog.unseen);

    // An old save (without the new fields) is still readable; new counters start at 0.
    const std::string old =
        "version = 1\nplayer_xp = 9250\nseed = 5\n"
        "[weapons.smg]\nxp = 700\nkills = 31\ncamos = [\"camo_woodland\"]\n"
        "[stats]\nmatches = 4\nkills = 80\nheadshots = 12\nbest_wave = 7\nplaytime_seconds = 1234.5\nbest_streak = 4\n"
        "[stats.medals]\nlong_shot = 2\n";
    Progress oldRead;
    REQUIRE(progressFromText(old, &oldRead, &error));
    CHECK(oldRead.playerXp == 9250);
    CHECK(oldRead.weapon(WeaponClass::Smg).kills == 31);
    CHECK(oldRead.weapon(WeaponClass::Smg).headKills == 0);
    CHECK(oldRead.weapon(WeaponClass::Smg).killsBeforeHeadTracking == 31); // old kills do not count toward ratio
    CHECK(read.weapon(WeaponClass::Smg).killsBeforeHeadTracking == 0);
    CHECK(oldRead.weapon(WeaponClass::Smg).shots == 0);
    CHECK(oldRead.weapon(WeaponClass::Smg).hits == 0);
    CHECK(oldRead.stats.bestWave == 7);
    CHECK(oldRead.stats.bestKills == 0);
    CHECK(oldRead.stats.longestHit == doctest::Approx(0.0f));
    CHECK(oldRead.stats.medals[static_cast<std::size_t>(Medal::Longshot)] == 2);
    CHECK(oldRead.unseen.empty()); // nothing already unlocked is retroactively marked "new"
}

TEST_CASE("NEW badge (M5d, step 16.3): only newly unlocked items, disappears after viewing") {
    const Values& v = *baseValues();
    Progress prog;
    CHECK(prog.unseen.empty());
    // Enough XP with the SMG for multiple weapon levels: the parts of those levels are then "new".
    ProgressEvent killEvt;
    killEvt.kind = ProgressEvent::Kind::Kill;
    killEvt.source = KillSource::Weapon;
    killEvt.weapon = static_cast<int>(WeaponClass::AssaultRifle);
    killEvt.xp = 100;
    for (int i = 0; i < 60; ++i) recordProgressEvent(prog, v, killEvt);
    const int level = weaponLevel(v.progress, prog.weapon(WeaponClass::AssaultRifle).xp).level;
    REQUIRE(level >= 2);
    int expected = 0;
    for (const auto& [part, at] : v.progress.partUnlockLevel[static_cast<std::size_t>(WeaponClass::AssaultRifle)]) {
        if (at >= 2 && at <= level) {
            ++expected;
            CHECK(isUnseen(prog, unseenKeyPart(WeaponClass::AssaultRifle, part)));
        } else {
            CHECK_FALSE(isUnseen(prog, unseenKeyPart(WeaponClass::AssaultRifle, part))); // unlocked from start or still locked
        }
    }
    CHECK(expected > 0);
    // Viewing removes the badge, exactly once.
    const std::string first = prog.unseen.front();
    CHECK(clearUnseen(prog, first));
    CHECK_FALSE(isUnseen(prog, first));
    CHECK_FALSE(clearUnseen(prog, first));
}

TEST_CASE("Almost there (M5d, step 16.5): the closest goal is first") {
    const Values& v = *baseValues();
    Progress prog;
    // Fresh save: there is always the next player level.
    std::vector<NextGoal> goals = nextGoals(prog, v, 3);
    REQUIRE_FALSE(goals.empty());
    bool hasPlayer = false;
    for (const NextGoal& g : goals) hasPlayer = hasPlayer || g.kind == NextGoal::Kind::PlayerLevel;
    CHECK(hasPlayer);
    for (std::size_t i = 1; i < goals.size(); ++i) CHECK(goals[i - 1].ratio >= goals[i].ratio);

    // Just before the next player level: this goal is first, with missing XP in text.
    const LevelInfo one = playerLevel(v.progress, 0);
    REQUIRE(one.xpForLevel > 10);
    prog.playerXp = one.xpForLevel - 7;
    goals = nextGoals(prog, v, 3);
    REQUIRE_FALSE(goals.empty());
    CHECK(goals.front().kind == NextGoal::Kind::PlayerLevel);
    CHECK(goals.front().remaining == 7);
    CHECK(goals.front().text == "7 XP to Player Level 2");

    // A camo with only one kill remaining beats everything else.
    const CamoChallenge* firstCamo = nullptr;
    for (const CamoChallenge& t : v.progress.camoChallenges) {
        if (!t.allGold && t.prerequisite.empty() && t.kind == ChallengeKind::Kills && !firstCamo) firstCamo = &t;
    }
    REQUIRE(firstCamo);
    Progress g;
    g.weapon(WeaponClass::AssaultRifle).kills = firstCamo->target - 1;
    g.weapon(WeaponClass::AssaultRifle).camoProgress.push_back({firstCamo->partId, firstCamo->target - 1});
    goals = nextGoals(g, v, 3);
    REQUIRE_FALSE(goals.empty());
    CHECK(goals.front().kind == NextGoal::Kind::Camo);
    CHECK(goals.front().remaining == 1);
    CHECK(goals.front().weapon == static_cast<int>(WeaponClass::AssaultRifle));
    CHECK(goals.front().text.rfind("Only 1 Kill to ", 0) == 0);
    // At most as many as requested.
    CHECK(nextGoals(g, v, 2).size() <= 2);
}

// ---------------------------------------------------------------------------
// Recording: XP, level, notices
// ---------------------------------------------------------------------------

TEST_CASE("Progress: weapon kill gives player and weapon XP, grenade and knife only player XP") {
    const Values& v = *baseValues();
    Progress prog;
    recordProgressEvent(prog, v, kill(static_cast<int>(SMG), true, EnemyType::Soldier, KillSource::Weapon, 150));
    CHECK(prog.playerXp == 150);
    CHECK(prog.weapon(SMG).xp == 150);
    CHECK(prog.weapon(ASSAULT).xp == 0);
    recordProgressEvent(prog, v, kill(-1, false, EnemyType::Soldier, KillSource::Grenade, 100));
    recordProgressEvent(prog, v, kill(-1, false, EnemyType::Soldier, KillSource::Knife, 100));
    recordProgressEvent(prog, v, kill(-1, false, EnemyType::Soldier, KillSource::Barrel, 100));
    CHECK(prog.playerXp == 450);
    CHECK(prog.weapon(SMG).xp == 150);
    CHECK(prog.stats.kills == 4);
    CHECK(prog.stats.headshots == 1);
    ProgressEvent bonus;
    bonus.kind = ProgressEvent::Kind::Checkpoint;
    bonus.xp = 500;
    recordProgressEvent(prog, v, bonus);
    CHECK(prog.playerXp == 950);
}

TEST_CASE("Progress: level up reports the new parts, e.g. 'Weapon Level 2 - new: ...'") {
    const Values& v = *baseValues();
    Progress prog;
    const int toLevel2 = xpForWeaponLevel(v, 2);
    const std::vector<ProgressNotice> m = recordProgressEvent(prog, v, kill(static_cast<int>(ASSAULT), false, EnemyType::Soldier, KillSource::Weapon, toLevel2));
    bool weaponNotice = false;
    for (const ProgressNotice& notice : m) {
        if (notice.kind != ProgressNotice::Kind::WeaponLevel) continue;
        weaponNotice = true;
        CHECK(notice.level == 2);
        CHECK(notice.text.find(v.assaultRifle.name + " Level 2") == 0);
        // All parts of level 2 are in the text.
        for (const auto& [part, at] : v.progress.partUnlockLevel[static_cast<std::size_t>(ASSAULT)]) {
            if (at == 2) CHECK(notice.text.find(findAttachment(v, part, ASSAULT)->name) != std::string::npos);
        }
    }
    CHECK(weaponNotice);
    // Player level up to SMG: notice names the SMG.
    const int smgAt = v.progress.weaponUnlockLevel[static_cast<std::size_t>(SMG)];
    Progress g;
    g.playerXp = xpForPlayerLevel(v, smgAt) - 1;
    const std::vector<ProgressNotice> m2 = recordProgressEvent(g, v, kill(-1, false, EnemyType::Soldier, KillSource::Knife, 1));
    REQUIRE(m2.size() >= 1);
    CHECK(m2[0].kind == ProgressNotice::Kind::PlayerLevel);
    CHECK(m2[0].text.find(v.smg.name) != std::string::npos);
    // Lots of XP at once: each level gets its own notice.
    Progress h;
    const std::vector<ProgressNotice> m3 = recordProgressEvent(h, v, kill(-1, false, EnemyType::Soldier, KillSource::Knife, xpForPlayerLevel(v, 4)));
    int levels = 0;
    for (const ProgressNotice& notice : m3) levels += notice.kind == ProgressNotice::Kind::PlayerLevel ? 1 : 0;
    CHECK(levels == 3);
}

// ---------------------------------------------------------------------------
// Camos
// ---------------------------------------------------------------------------

TEST_CASE("Camos: Woodland, Tiger, Digital, then Gold, and Diamond for Gold on all weapons") {
    const Values& v = *baseValues();
    const ProgressValues& pv = v.progress;
    auto challenge = [&](const char* id) {
        for (const CamoChallenge& t : pv.camoChallenges) {
            if (t.partId == id) return t;
        }
        FAIL("Camo missing: " << id);
        return CamoChallenge{};
    };
    const int kills = challenge("camo_woodland").target, head = challenge("camo_tiger").target;
    const int armored = challenge("camo_digital").target, gold = challenge("camo_gold").target;
    Progress prog;
    const int m = static_cast<int>(SMG);
    CHECK_FALSE(isPartUnlocked(v, prog, SMG, "camo_woodland"));
    CHECK(lockReason(v, prog, SMG, "camo_woodland").find("(0/" + std::to_string(kills) + ")") != std::string::npos);
    // Headshots before gold do not count toward gold.
    for (int i = 0; i < kills - 1; ++i) recordProgressEvent(prog, v, kill(m, i < head));
    CHECK_FALSE(isPartUnlocked(v, prog, SMG, "camo_woodland"));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_tiger") == (kills - 1 >= head));
    const std::vector<ProgressNotice> notices = recordProgressEvent(prog, v, kill(m));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_woodland"));
    bool noticed = false;
    for (const ProgressNotice& notice : notices) noticed = noticed || notice.kind == ProgressNotice::Kind::Camo;
    CHECK(noticed);
    CHECK_FALSE(isPartUnlocked(v, prog, ASSAULT, "camo_woodland")); // only applies to this weapon
    for (int i = 0; i < head; ++i) recordProgressEvent(prog, v, kill(m, true));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_tiger"));
    CHECK(lockReason(v, prog, SMG, "camo_gold").find("First") == 0); // Digital still missing
    for (int i = 0; i < armored; ++i) recordProgressEvent(prog, v, kill(m, false, EnemyType::Armored));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_digital"));
    CHECK_FALSE(isPartUnlocked(v, prog, SMG, "camo_gold"));
    for (int i = 0; i < gold - 1; ++i) recordProgressEvent(prog, v, kill(m, true));
    CHECK_FALSE(isPartUnlocked(v, prog, SMG, "camo_gold"));
    recordProgressEvent(prog, v, kill(m, true));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_gold"));
    // Diamond: only when all weapons have Gold (all 20 weapons).
    CHECK_FALSE(isPartUnlocked(v, prog, SMG, "camo_diamond"));
    REQUIRE(WEAPON_COUNT == 25);
    const WeaponClass GL = WeaponClass::GrenadeLauncher;
    const std::string ofTotal = "/" + std::to_string(WEAPON_COUNT) + ")";
    CHECK(lockReason(v, prog, SMG, "camo_diamond").find("(1" + ofTotal) != std::string::npos);
    // Gold on the remaining weapons except Pistol and Grenade Launcher is not enough yet.
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass k = static_cast<WeaponClass>(i);
        if (k == SMG || k == PISTOL || k == GL) continue;
        prog.weapon(k).unlockedCamos = {"camo_woodland", "camo_tiger", "camo_digital", "camo_gold"};
    }
    prog.weapon(PISTOL).unlockedCamos = {"camo_woodland", "camo_tiger", "camo_digital"};
    prog.weapon(PISTOL).camoProgress = {{"camo_gold", gold - 1}};
    CHECK(lockReason(v, prog, SMG, "camo_diamond").find("(" + std::to_string(WEAPON_COUNT - 2) + ofTotal) != std::string::npos);
    recordProgressEvent(prog, v, kill(static_cast<int>(PISTOL), true));
    CHECK(isPartUnlocked(v, prog, PISTOL, "camo_gold"));
    CHECK(lockReason(v, prog, SMG, "camo_diamond").find("(" + std::to_string(WEAPON_COUNT - 1) + ofTotal) != std::string::npos);
    for (int k = 0; k < WEAPON_COUNT; ++k) CHECK_FALSE(isPartUnlocked(v, prog, static_cast<WeaponClass>(k), "camo_diamond"));
    // Last weapon is Grenade Launcher: its Gold is still missing one hit.
    prog.weapon(GL).unlockedCamos = {"camo_woodland", "camo_tiger", "camo_digital"};
    prog.weapon(GL).camoProgress = {{"camo_gold", gold - 1}};
    recordProgressEvent(prog, v, kill(static_cast<int>(GL), true));
    CHECK(isPartUnlocked(v, prog, GL, "camo_gold"));
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        CAPTURE(k);
        CHECK(isPartUnlocked(v, prog, static_cast<WeaponClass>(k), "camo_diamond"));
    }
}

TEST_CASE("Skins: 39 skins in 5 categories, player-level skins, new challenges and Dark Matter") {
    const Values& v = *baseValues();
    const ProgressValues& pv = v.progress;
    REQUIRE(pv.loaded);

    // 1. All 5 skin categories have id and name.
    CHECK(std::string(skinCategoryId(SkinCategory::Tactical)) == "tactical");
    CHECK(std::string(skinCategoryId(SkinCategory::Design)) == "design");
    CHECK(std::string(skinCategoryId(SkinCategory::Metallic)) == "metal");
    CHECK(std::string(skinCategoryId(SkinCategory::Animated)) == "animated");
    CHECK(std::string(skinCategoryId(SkinCategory::Reactive)) == "reactive");
    CHECK(std::string(skinCategoryName(SkinCategory::Metallic)) == "Metal & Crystal");

    // 2. All 39 skins exist for all 7 weapons with expected categories.
    std::array<int, SKIN_CATEGORY_COUNT> perCat{};
    int skinsOnAssault = 0;
    for (const AttachmentValues* a : partsFor(v, ASSAULT)) {
        if (a->slot != Slot::Cosmetic) continue;
        ++skinsOnAssault;
        ++perCat[static_cast<std::size_t>(a->skinCategory)];
        CHECK_FALSE(a->name.empty());
        CHECK_FALSE(a->description.empty());
        for (int k = 0; k < WEAPON_COUNT; ++k) {
            CHECK(findAttachment(v, a->id, static_cast<WeaponClass>(k)) != nullptr);
        }
    }
    CHECK(skinsOnAssault == 53);
    CHECK(perCat[static_cast<std::size_t>(SkinCategory::Tactical)] == 14);
    CHECK(perCat[static_cast<std::size_t>(SkinCategory::Design)] == 11);
    CHECK(perCat[static_cast<std::size_t>(SkinCategory::Metallic)] == 12);
    CHECK(perCat[static_cast<std::size_t>(SkinCategory::Animated)] == 12);
    CHECK(perCat[static_cast<std::size_t>(SkinCategory::Reactive)] == 4);
    const AttachmentValues* leo = findAttachment(v, "camo_leopard", ASSAULT);
    const AttachmentValues* leoPink = findAttachment(v, "camo_leopard_pink", ASSAULT);
    REQUIRE(leo != nullptr);
    REQUIRE(leoPink != nullptr);
    CHECK(leo->pattern == CamoPattern::Leopard);
    CHECK(leo->skinCategory == SkinCategory::Design);
    CHECK(leoPink->pattern == CamoPattern::LeopardPink);
    CHECK(leoPink->skinCategory == SkinCategory::Design);

    struct NewSkinSpec {
        const char* id;
        CamoPattern pattern;
        SkinCategory category;
    };
    const NewSkinSpec newSkins[] = {
        {"camo_multicam_arid", CamoPattern::MulticamArid, SkinCategory::Tactical},
        {"camo_night_ops", CamoPattern::NightOps, SkinCategory::Tactical},
        {"camo_sakura", CamoPattern::Sakura, SkinCategory::Design},
        {"camo_synthwave", CamoPattern::Synthwave, SkinCategory::Design},
        {"camo_crimson_carbon", CamoPattern::CrimsonCarbon, SkinCategory::Design},
        {"camo_sapphire", CamoPattern::Sapphire, SkinCategory::Metallic},
        {"camo_platinum", CamoPattern::Platinum, SkinCategory::Metallic},
        {"camo_cobalt", CamoPattern::Cobalt, SkinCategory::Metallic},
        {"camo_aurora", CamoPattern::Aurora, SkinCategory::Animated},
        {"camo_void_rift", CamoPattern::VoidRift, SkinCategory::Animated},
        {"camo_frostbite", CamoPattern::Frostbite, SkinCategory::Reactive},
        {"camo_bloodlust", CamoPattern::Bloodlust, SkinCategory::Reactive},
    };
    for (const NewSkinSpec& spec : newSkins) {
        CAPTURE(spec.id);
        const AttachmentValues* att = findAttachment(v, spec.id, ASSAULT);
        REQUIRE(att != nullptr);
        CHECK(att->pattern == spec.pattern);
        CHECK(att->skinCategory == spec.category);
    }

    // 3. [skins_player_level]: 11 skins, partUnlockPlayerLevel, partUnlockWeaponLevel, lockReason, notice & NEW.
    CHECK(pv.skinUnlockLevel.size() == 11);
    CHECK(partUnlockPlayerLevel(v, "camo_arctic") == 2);
    CHECK(partUnlockPlayerLevel(v, "camo_multicam_arid") == 19);
    CHECK(partUnlockPlayerLevel(v, "camo_night_ops") == 45);
    CHECK(partUnlockPlayerLevel(v, "camo_platinum") == 88);
    CHECK(partUnlockPlayerLevel(v, "camo_mercury") == 95);
    CHECK(partUnlockPlayerLevel(v, "charm_crosshair") == 10);
    CHECK(partUnlockPlayerLevel(v, "camo_woodland") == 0);
    CHECK(partUnlockWeaponLevel(v, ASSAULT, "camo_arctic") == 0);

    Progress sl;
    CHECK_FALSE(isPartUnlocked(v, sl, ASSAULT, "camo_arctic"));
    CHECK(lockReason(v, sl, ASSAULT, "camo_arctic") == "Player Level 2");
    const std::vector<ProgressNotice> lvl2 =
        recordProgressEvent(sl, v, kill(-1, false, EnemyType::Soldier, KillSource::Knife, xpForPlayerLevel(v, 2)));
    CHECK(isPartUnlocked(v, sl, ASSAULT, "camo_arctic"));
    CHECK(isPartUnlocked(v, sl, PISTOL, "camo_arctic"));
    CHECK(isUnseen(sl, unseenKeyPart(ASSAULT, "camo_arctic")));
    bool noticedArctic = false;
    for (const ProgressNotice& m : lvl2) {
        if (m.kind == ProgressNotice::Kind::PlayerLevel && m.text.find("Arctic") != std::string::npos) noticedArctic = true;
    }
    CHECK(noticedArctic);

    // 4. New challenges: Rusher, Specialists, Infiltrator, Grenadier, Sniper, Juggernaut, Streak, OnTheMove.
    auto challenge = [&](const char* id) {
        for (const CamoChallenge& t : pv.camoChallenges) {
            if (t.partId == id) return t;
        }
        FAIL("Camo missing: " << id);
        return CamoChallenge{};
    };
    Progress prog;
    const int m = static_cast<int>(SMG);
    // Rusher -> camo_hazard
    const int hazardN = challenge("camo_hazard").target;
    for (int i = 0; i < hazardN; ++i) recordProgressEvent(prog, v, kill(m, false, EnemyType::Rusher));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_hazard"));
    // Specialists count for camo_damascus, Soldier & Rusher do not.
    CHECK(lockReason(v, prog, SMG, "camo_damascus").find("(0/") != std::string::npos);
    recordProgressEvent(prog, v, kill(m, false, EnemyType::Soldier));
    CHECK(lockReason(v, prog, SMG, "camo_damascus").find("(0/") != std::string::npos);
    // Infiltrator, Grenadier, Sniper, Juggernaut -> own skins + specialists.
    for (int i = 0; i < challenge("camo_viper").target; ++i) recordProgressEvent(prog, v, kill(m, false, EnemyType::Infiltrator));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_viper"));
    for (int i = 0; i < challenge("camo_wasteland").target; ++i) recordProgressEvent(prog, v, kill(m, false, EnemyType::Grenadier));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_wasteland"));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_damascus")); // 10 Infiltrator + 10 Grenadier = 20 Specialists!
    for (int i = 0; i < challenge("camo_titanium").target; ++i) recordProgressEvent(prog, v, kill(m, false, EnemyType::Sniper));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_titanium"));
    for (int i = 0; i < challenge("camo_obsidian").target; ++i) recordProgressEvent(prog, v, kill(m, false, EnemyType::Juggernaut));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_obsidian"));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_emerald")); // 35 Specialists reached!

    // Streak -> camo_marble (only with weapon and streak >= 2)
    ProgressEvent streakKnife;
    streakKnife.kind = ProgressEvent::Kind::Streak;
    streakKnife.source = KillSource::Knife;
    streakKnife.weapon = -1;
    streakKnife.streak = 2;
    recordProgressEvent(prog, v, streakKnife);
    CHECK(lockReason(v, prog, SMG, "camo_marble").find("(0/") != std::string::npos);
    ProgressEvent streakWeapon;
    streakWeapon.kind = ProgressEvent::Kind::Streak;
    streakWeapon.source = KillSource::Weapon;
    streakWeapon.weapon = m;
    streakWeapon.streak = 2;
    for (int i = 0; i < challenge("camo_marble").target; ++i) recordProgressEvent(prog, v, streakWeapon);
    CHECK(isPartUnlocked(v, prog, SMG, "camo_marble"));
    CHECK_FALSE(isPartUnlocked(v, prog, ASSAULT, "camo_marble"));

    // OnTheMove -> camo_splatter (only Medal::OnTheMove with weapon)
    ProgressEvent otherMedal;
    otherMedal.kind = ProgressEvent::Kind::Medal;
    otherMedal.source = KillSource::Weapon;
    otherMedal.weapon = m;
    otherMedal.medal = Medal::Longshot;
    recordProgressEvent(prog, v, otherMedal);
    CHECK(lockReason(v, prog, SMG, "camo_splatter").find("(0/") != std::string::npos);
    ProgressEvent moveMedal;
    moveMedal.kind = ProgressEvent::Kind::Medal;
    moveMedal.source = KillSource::Weapon;
    moveMedal.weapon = m;
    moveMedal.medal = Medal::OnTheMove;
    for (int i = 0; i < challenge("camo_splatter").target; ++i) recordProgressEvent(prog, v, moveMedal);
    CHECK(isPartUnlocked(v, prog, SMG, "camo_splatter"));

    // K9 Dogs -> camo_bloodlust (counts only EnemyType::K9, not Soldiers/Rushers)
    const CamoChallenge bloodlust = challenge("camo_bloodlust");
    CHECK(bloodlust.kind == ChallengeKind::K9);
    CHECK(bloodlust.target == 25);
    CHECK_FALSE(isPartUnlocked(v, prog, SMG, "camo_bloodlust"));
    CHECK(lockReason(v, prog, SMG, "camo_bloodlust").find("(0/25)") != std::string::npos);
    recordProgressEvent(prog, v, kill(m, false, EnemyType::Rusher));
    CHECK(lockReason(v, prog, SMG, "camo_bloodlust").find("(0/25)") != std::string::npos);
    for (int i = 0; i < bloodlust.target; ++i) recordProgressEvent(prog, v, kill(m, false, EnemyType::K9));
    CHECK(isPartUnlocked(v, prog, SMG, "camo_bloodlust"));
    CHECK_FALSE(isPartUnlocked(v, prog, ASSAULT, "camo_bloodlust"));

    // 5. Dark Matter: goldAll with multiple prerequisites ["camo_gold", "camo_galaxy"].
    Progress dm;
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        dm.weapons[static_cast<std::size_t>(k)].unlockedCamos = {"camo_gold"};
    }
    CHECK_FALSE(isPartUnlocked(v, dm, ASSAULT, "camo_dark_matter"));
    const std::string dmReason = lockReason(v, dm, ASSAULT, "camo_dark_matter");
    CHECK(dmReason.find("Gold") != std::string::npos);
    CHECK(dmReason.find("Galaxy") != std::string::npos);
    CHECK(dmReason.find("(0/" + std::to_string(WEAPON_COUNT) + ")") != std::string::npos);
    for (int k = 0; k < WEAPON_COUNT - 1; ++k) {
        dm.weapons[static_cast<std::size_t>(k)].unlockedCamos.push_back("camo_galaxy");
    }
    CHECK(lockReason(v, dm, ASSAULT, "camo_dark_matter")
              .find("(" + std::to_string(WEAPON_COUNT - 1) + "/" + std::to_string(WEAPON_COUNT) + ")") !=
          std::string::npos);
    const int galaxyN = challenge("camo_galaxy").target;
    const WeaponClass lastWeapon = static_cast<WeaponClass>(WEAPON_COUNT - 1);
    dm.weapon(lastWeapon).camoProgress = {{"camo_galaxy", galaxyN - 1}};
    recordProgressEvent(dm, v, kill(static_cast<int>(lastWeapon)));
    CHECK(isPartUnlocked(v, dm, lastWeapon, "camo_galaxy"));
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        CHECK(isPartUnlocked(v, dm, static_cast<WeaponClass>(k), "camo_dark_matter"));
    }
}

// ---------------------------------------------------------------------------
// Daily and weekly challenges
// ---------------------------------------------------------------------------

TEST_CASE("Challenges: calendar - day, Monday of the week, date") {
    const int day = dayNumber(2026, 11, 21); // a Saturday
    CHECK(dateText(day) == "21.11.2026");
    CHECK(dateText(mondayOfWeek(day)) == "16.11.2026");
    CHECK(mondayOfWeek(dayNumber(2026, 11, 16)) == dayNumber(2026, 11, 16));
    CHECK(mondayOfWeek(dayNumber(2026, 11, 22)) == dayNumber(2026, 11, 16)); // Sunday
    CHECK(mondayOfWeek(dayNumber(2026, 11, 23)) == dayNumber(2026, 11, 23));
    CHECK(dayNumber(1970, 1, 1) == 0);
    CHECK(dateText(dayNumber(2028, 2, 29)) == "29.02.2028");
}

TEST_CASE("Challenges: three each, no duplicates, only unlocked weapons; new day, new challenges") {
    const Values& v = *baseValues();
    Progress prog;
    prog.seed = 12345;
    const int today = dayNumber(2026, 11, 21);
    CHECK(refreshChallenges(prog, v, today));
    CHECK(prog.daily.size() == static_cast<std::size_t>(v.progress.dailyCount));
    CHECK(prog.weekly.size() == static_cast<std::size_t>(v.progress.weeklyCount));
    std::set<std::string> texts;
    for (const ChallengeState& a : prog.daily) {
        texts.insert(challengeText(a, v));
        CHECK(a.templateData.xp > 0);
        if (a.templateData.kind == ChallengeKind::WeaponKills) CHECK(isWeaponUnlocked(v, prog, static_cast<WeaponClass>(a.templateData.weapon)));
    }
    CHECK(texts.size() == prog.daily.size());
    // Same day: nothing new. New day: new daily, same weekly.
    const std::vector<ChallengeState> week = prog.weekly;
    CHECK_FALSE(refreshChallenges(prog, v, today));
    CHECK(refreshChallenges(prog, v, today + 1)); // Sunday
    CHECK(prog.weekly.size() == week.size());
    for (std::size_t i = 0; i < week.size(); ++i) CHECK(challengeText(prog.weekly[i], v) == challengeText(week[i], v));
    // Monday: new weekly.
    prog.weekly[0].progress = 3;
    CHECK(refreshChallenges(prog, v, today + 2));
    for (const ChallengeState& a : prog.weekly) CHECK(a.progress == 0);
    // At player level 1, challenges for SMG or Shotgun are never drawn (try many days).
    for (int t = 0; t < 200; ++t) {
        refreshChallenges(prog, v, today + 10 + t);
        for (const ChallengeState& a : prog.daily) {
            if (a.templateData.kind == ChallengeKind::WeaponKills) CHECK(isWeaponUnlocked(v, prog, static_cast<WeaponClass>(a.templateData.weapon)));
        }
    }
}

TEST_CASE("Challenges: track progress, complete once and grant player XP") {
    const Values& v = *baseValues();
    Progress prog;
    ChallengeState smg;
    smg.templateData = {ChallengeKind::WeaponKills, static_cast<int>(SMG), 3, 1500};
    ChallengeState wave;
    wave.templateData = {ChallengeKind::Wave, -1, 6, 1500};
    ChallengeState knife;
    knife.templateData = {ChallengeKind::Knife, -1, 1, 6000};
    prog.daily = {smg, wave};
    prog.weekly = {knife};
    recordProgressEvent(prog, v, kill(static_cast<int>(ASSAULT)));
    CHECK(prog.daily[0].progress == 0);
    recordProgressEvent(prog, v, kill(static_cast<int>(SMG)));
    recordProgressEvent(prog, v, kill(static_cast<int>(SMG)));
    CHECK(prog.daily[0].progress == 2);
    const int before = prog.playerXp;
    const std::vector<ProgressNotice> m = recordProgressEvent(prog, v, kill(static_cast<int>(SMG)));
    CHECK(prog.daily[0].completed);
    CHECK(prog.playerXp == before + 100 + 1500);
    bool completed = false;
    for (const ProgressNotice& notice : m) completed = completed || notice.kind == ProgressNotice::Kind::Challenge;
    CHECK(completed);
    recordProgressEvent(prog, v, kill(static_cast<int>(SMG)));
    CHECK(prog.daily[0].progress == 3); // stays completed, does not increment further
    CHECK(prog.playerXp == before + 100 + 1500 + 100);
    // Wave: tracks the highest reached wave.
    ProgressEvent e;
    e.kind = ProgressEvent::Kind::Wave;
    e.wave = 5;
    recordProgressEvent(prog, v, e);
    CHECK(prog.daily[1].progress == 5);
    CHECK_FALSE(prog.daily[1].completed);
    e.wave = 6;
    recordProgressEvent(prog, v, e);
    CHECK(prog.daily[1].completed);
    CHECK(prog.stats.bestWave == 6);
    // Knife kill completes the weekly.
    recordProgressEvent(prog, v, kill(-1, false, EnemyType::Soldier, KillSource::Knife));
    CHECK(prog.weekly[0].completed);
}

// ---------------------------------------------------------------------------
// Save file
// ---------------------------------------------------------------------------

TEST_CASE("Save file: restart preserves everything (text roundtrip, file roundtrip)") {
    const Values& v = *baseValues();
    Progress prog;
    prog.seed = 987654321;
    prog.playerXp = 12345;
    prog.weapon(SMG).xp = 777;
    prog.weapon(SMG).kills = 12;
    prog.weapon(SMG).unlockedCamos = {"camo_woodland"};
    prog.weapon(SMG).camoProgress = {{"camo_tiger", 7}, {"camo_digital", 2}};
    refreshChallenges(prog, v, dayNumber(2026, 11, 21));
    prog.daily[0].progress = 1;
    prog.weekly[1].completed = true;
    prog.stats = {3, 99, 20, 8, 1234.5};

    Progress back;
    std::string error;
    REQUIRE_MESSAGE(progressFromText(toText(prog), &back, &error), error);
    CHECK(toText(back) == toText(prog));
    CHECK(back.weapon(SMG).unlockedCamos == prog.weapon(SMG).unlockedCamos);
    CHECK(back.daily.size() == prog.daily.size());
    CHECK(back.stats.playtime == doctest::Approx(1234.5));

    const std::string dir = tmpDir("speichern");
    const std::string file = dir + "/save.toml";
    bool broken = false;
    REQUIRE(saveProgress(prog, file, &broken, &error));
    const ProgressLoadResult res = loadProgress(file);
    CHECK_FALSE(res.isNew);
    CHECK_FALSE(res.fromBackup);
    CHECK(toText(res.progress) == toText(prog));
    // On second save, the first version becomes the backup.
    Progress g = prog;
    g.playerXp = 20000;
    REQUIRE(saveProgress(g, file, &broken, &error));
    CHECK(readText(backupPathOf(file)) == toText(prog));
    CHECK(readText(file) == toText(g));
    CHECK_FALSE(std::filesystem::exists(dir + "/save.new.toml"));
}

TEST_CASE("Save file: corrupt file - backup is loaded and preserved on next save") {
    const std::string dir = tmpDir("kaputt");
    const std::string file = dir + "/save.toml";
    Progress good;
    good.playerXp = 5000;
    Progress newer;
    newer.playerXp = 6000;
    bool broken = false;
    std::string error;
    REQUIRE(saveProgress(good, file, &broken, &error));
    REQUIRE(saveProgress(newer, file, &broken, &error)); // backup = good
    // Save file gets corrupted (e.g. crash mid-write).
    writeText(file, "version = 1\nplayer_xp = 60[[[ kaputt");
    ProgressLoadResult res = loadProgress(file);
    CHECK(res.fromBackup);
    CHECK(res.mainCorrupt);
    CHECK_FALSE(res.message.empty());
    CHECK(res.progress.playerXp == 5000);
    // Saving: the corrupt file is moving aside, the good backup remains.
    Progress next = res.progress;
    next.playerXp = 5100;
    REQUIRE(saveProgress(next, file, &res.mainCorrupt, &error));
    CHECK_FALSE(res.mainCorrupt);
    CHECK(readText(backupPathOf(file)) == toText(good));
    CHECK(readText(corruptPathOf(file)).find("kaputt") != std::string::npos);
    CHECK(loadProgress(file).progress.playerXp == 5100);
    // From now on normal again: next version pushes the previous one into backup.
    Progress after = next;
    after.playerXp = 5200;
    REQUIRE(saveProgress(after, file, &res.mainCorrupt, &error));
    CHECK(readText(backupPathOf(file)) == toText(next));
}

TEST_CASE("Save file: everything corrupt or missing - new save, files are kept") {
    const std::string dir = tmpDir("leer");
    const std::string file = dir + "/save.toml";
    ProgressLoadResult res = loadProgress(file);
    CHECK(res.isNew);
    CHECK(res.message.empty());
    writeText(file, "this is not toml ][");
    writeText(backupPathOf(file), "version = 99\nplayer_xp = 1\n");
    res = loadProgress(file);
    CHECK(res.isNew);
    CHECK(res.mainCorrupt);
    CHECK(res.progress.playerXp == 0);
    CHECK(std::filesystem::exists(file)); // nothing deleted
    // Only the backup exists (crash between save steps).
    std::filesystem::remove(file);
    Progress prog;
    prog.playerXp = 42;
    writeText(backupPathOf(file), toText(prog));
    res = loadProgress(file);
    CHECK(res.fromBackup);
    CHECK(res.progress.playerXp == 42);
}

// ---------------------------------------------------------------------------
// In-game: what does a kill count for? (game core)
// ---------------------------------------------------------------------------

namespace {

Map emptyWavesMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return m;
}

std::unique_ptr<Game> wavesGame(const Loadout& l, Map map = emptyWavesMap()) {
    auto game = std::make_unique<Game>(std::move(map), baseValues(), 7, l);
    game->stopWaves();
    game->setInvulnerable(true);
    return game;
}

// Runs until a Kill event arrives (at most `ticks` ticks).
std::vector<ProgressEvent> runUntilKill(Game& game, std::uint32_t buttons, int ticks, float yaw = 0.0f,
                                        float pitch = 0.0f) {
    for (int t = 0; t < ticks; ++t) {
        game.step({buttons, yaw, pitch});
        // Only kills (since M5a streaks and medals are also emitted as separate entries).
        std::vector<ProgressEvent> kills;
        for (const ProgressEvent& e : game.progressEvents()) {
            if (e.kind == ProgressEvent::Kind::Kill) kills.push_back(e);
        }
        if (!kills.empty()) return kills;
    }
    return {};
}

} // namespace

TEST_CASE("Kill source: weapon in hand, knife, hand grenade, barrel, grenade launcher and fire after weapon swap") {
    const Values& v = *baseValues();
    // Weapon: headshot with SMG at close range.
    {
        Loadout l;
        l.primary = SMG;
        auto game = wavesGame(l);
        game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 6.0f}, 0.0f);
        runTicks(*game, 0, 2);
        const AimAngles aim = aimAt(*game, {0.0f, 1.62f, 6.0f});
        runTicks(*game, BTN_AIM, seconds(game->weapon().adsTime) + 2, aim.yaw, aim.pitch);
        const auto e = runUntilKill(*game, BTN_AIM | BTN_FIRE, seconds(3.0f), aim.yaw, aim.pitch);
        REQUIRE(e.size() == 1);
        CHECK(e[0].source == KillSource::Weapon);
        CHECK(e[0].weapon == static_cast<int>(SMG));
        CHECK(e[0].enemy == EnemyType::Soldier);
        CHECK(e[0].xp == v.soldier.xpKill + (e[0].headshot ? v.soldier.xpHeadshot : 0));
    }
    // Knife from behind.
    {
        auto game = wavesGame(Loadout{});
        game->spawnEnemy(EnemyType::Rusher, {0.0f, 0.0f, 1.5f}, 0.0f);
        runTicks(*game, 0, 2);
        const auto e = runUntilKill(*game, BTN_KNIFE, seconds(1.5f));
        REQUIRE(e.size() == 1);
        CHECK(e[0].source == KillSource::Knife);
        CHECK(e[0].weapon == -1);
        CHECK(e[0].enemy == EnemyType::Rusher);
    }
    // Hand grenade: held too long, explodes on player; enemy right next to them.
    {
        auto game = wavesGame(Loadout{});
        game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.2f}, 0.0f);
        runTicks(*game, 0, 2);
        const auto e = runUntilKill(*game, BTN_GRENADE, seconds(v.handGrenade.fuse + 1.0f));
        REQUIRE(e.size() >= 1);
        CHECK(e[0].source == KillSource::Grenade);
        CHECK(e[0].weapon == -1);
    }
    // Barrel: three hits, enemy next to it dies in the explosion.
    {
        Map map = emptyWavesMap();
        map.barrels = {{0.0f, 0.0f, 12.0f}};
        auto game = wavesGame(Loadout{}, map);
        const int eIdx = game->spawnEnemy(EnemyType::Soldier, {1.2f, 0.0f, 12.5f}, PI);
        const AimAngles aim = aimAt(*game, {0.0f, 0.45f, 12.0f});
        std::vector<ProgressEvent> e;
        for (int i = 0; i < 6 && e.empty(); ++i) {
            runTicks(*game, BTN_AIM, seconds(0.6f), aim.yaw, aim.pitch);
            // The barrel can explode in the same tick as the shot.
            e = runUntilKill(*game, BTN_AIM | BTN_FIRE, 1, aim.yaw, aim.pitch);
            if (e.empty()) e = runUntilKill(*game, BTN_AIM, seconds(0.6f), aim.yaw, aim.pitch);
        }
        REQUIRE_FALSE(game->state().soldiers[static_cast<std::size_t>(eIdx)].alive);
        REQUIRE(e.size() == 1);
        CHECK(e[0].source == KillSource::Barrel);
    }
    // Grenade launcher under assault rifle: counts for assault rifle, even after swapping to pistol.
    {
        Loadout l;
        l.buildOf(ASSAULT).in(Slot::Underbarrel) = "grenade_launcher";
        auto game = wavesGame(l);
        for (float x : {-1.0f, 0.0f, 1.0f}) game->spawnEnemy(EnemyType::Soldier, {x, 0.0f, 14.0f}, 0.0f);
        runTicks(*game, BTN_UNDERBARREL, 1);
        runTicks(*game, 0, seconds(0.5f));
        const AimAngles aim = aimAt(*game, {0.0f, 0.3f, 14.0f});
        game->step({BTN_FIRE, aim.yaw, aim.pitch});
        REQUIRE(game->state().grenades.size() == 1);
        runTicks(*game, BTN_WEAPON_2, 1, aim.yaw, aim.pitch); // immediately to pistol
        const auto e = runUntilKill(*game, 0, seconds(3.0f), aim.yaw, aim.pitch);
        CHECK(game->state().activeWeapon == 1);
        REQUIRE(e.size() >= 1);
        for (const ProgressEvent& k : e) {
            CHECK(k.source == KillSource::Weapon);
            CHECK(k.weapon == static_cast<int>(ASSAULT));
        }
    }
    // Incendiary ammo: enemy burns to death after pistol is already in hand.
    {
        Loadout l;
        l.buildOf(ASSAULT).in(Slot::Ammo) = "incendiary";
        auto game = wavesGame(l);
        const int g = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 20.0f}, 0.0f);
        runTicks(*game, 0, 2);
        const AimAngles aim = aimAt(*game, {0.0f, 1.0f, 20.0f}); // leg/hip: low damage, keeps burning
        // Single hits until enemy is almost dead, then swap weapon.
        std::vector<ProgressEvent> e;
        for (int i = 0; i < 40 && e.empty(); ++i) {
            if (game->state().soldiers[static_cast<std::size_t>(g)].health < 35.0f) break;
            game->step({BTN_FIRE, aim.yaw, aim.pitch});
            for (const ProgressEvent& pe : game->progressEvents()) e.push_back(pe);
            runTicks(*game, 0, 8, aim.yaw, aim.pitch);
        }
        if (e.empty()) {
            runTicks(*game, BTN_WEAPON_2, 1, PI, 0.0f); // away from target, pistol
            e = runUntilKill(*game, 0, seconds(5.0f), PI, 0.0f);
            REQUIRE(e.size() == 1);
            CHECK(game->state().activeWeapon == 1);
        }
        REQUIRE_FALSE(e.empty());
        CHECK(e[0].source == KillSource::Weapon);
        CHECK(e[0].weapon == static_cast<int>(ASSAULT));
    }
}

TEST_CASE("Kill source: waves report start and bonus XP for progress") {
    auto game = std::make_unique<Game>(emptyWavesMap(), baseValues(), 7, Loadout{});
    game->startWave(5);
    // startWave runs outside a tick: the event stays until the next tick.
    bool wave = false;
    for (const ProgressEvent& e : game->progressEvents()) wave = wave || (e.kind == ProgressEvent::Kind::Wave && e.wave == 5);
    CHECK(wave);
}

TEST_CASE("Kill source: streak events report source and weapon for skin challenges") {
    Loadout l;
    l.primary = SMG;
    auto game = wavesGame(l);
    game->spawnEnemy(EnemyType::Soldier, {-0.4f, 0.0f, 5.0f}, 0.0f);
    game->spawnEnemy(EnemyType::Soldier, {0.4f, 0.0f, 5.0f}, 0.0f);
    runTicks(*game, 0, 2);
    bool hasStreakWeapon = false;
    for (const Vec3 target : {Vec3{-0.4f, 1.50f, 5.0f}, Vec3{0.4f, 1.50f, 5.0f}}) {
        for (int t = 0; t < seconds(2.0f); ++t) {
            const PlayerState& sp = game->state().player;
            const AimAngles aim = aimAt(*game, target);
            game->step({BTN_FIRE, aim.yaw - sp.recoilYaw,
                        std::clamp(aim.pitch - sp.recoilPitch, -1.4f, 1.4f)});
            bool killFound = false;
            for (const ProgressEvent& e : game->progressEvents()) {
                if (e.kind == ProgressEvent::Kind::Kill) killFound = true;
                if (e.kind == ProgressEvent::Kind::Streak) {
                    CHECK(e.source == KillSource::Weapon);
                    CHECK(e.weapon == static_cast<int>(SMG));
                    hasStreakWeapon = true;
                }
            }
            if (killFound) break;
        }
    }
    CHECK(hasStreakWeapon);
}

// ---------------------------------------------------------------------------
// Perks in game
// ---------------------------------------------------------------------------

namespace {

Loadout withPerk(const char* perk, WeaponClass primary = ASSAULT) {
    Loadout l;
    l.primary = primary;
    l.perks[0] = perk;
    return l;
}

} // namespace

TEST_CASE("Perks: Quick Hands, Sprint Reflex, Grenade Belt, Heavy Vest, Ammo Belt") {
    const Values& v = *baseValues();
    auto without = wavesGame(Loadout{});
    {
        auto game = wavesGame(withPerk("quick_hands"));
        CHECK(game->weapon().reloadTime == doctest::Approx(without->weapon().reloadTime * (1.0f + findPerk(v, "quick_hands")->reloadTime)));
        CHECK(game->weaponAtSlot(1).reloadTime < without->weaponAtSlot(1).reloadTime); // also the pistol
        // Actually reloads faster: one shot, then R.
        auto time = [](Game& g) {
            runTicks(g, BTN_FIRE, 1);
            runTicks(g, 0, 10);
            runTicks(g, BTN_RELOAD, 1);
            int t = 0;
            while (g.state().weapon.reloading && t < 600) {
                g.step({});
                ++t;
            }
            return t;
        };
        CHECK(time(*game) < time(*without));
    }
    {
        auto game = wavesGame(withPerk("sprint_reflex"));
        CHECK(game->weapon().sprintToFire < without->weapon().sprintToFire);
    }
    {
        auto game = wavesGame(withPerk("grenade_belt"));
        // Waves mode only starts when not stopped: check equipment at start.
        Game real(emptyWavesMap(), baseValues(), 7, withPerk("grenade_belt"));
        Game normal(emptyWavesMap(), baseValues(), 7, Loadout{});
        CHECK(real.state().player.fragGrenades == normal.state().player.fragGrenades + 1);
        CHECK(real.state().player.tacticalGrenades == normal.state().player.tacticalGrenades + 1);
    }
    {
        Game real(emptyWavesMap(), baseValues(), 7, withPerk("heavy_vest"));
        Game normal(emptyWavesMap(), baseValues(), 7, Loadout{});
        CHECK(real.state().player.armorMax == doctest::Approx(normal.state().player.armorMax + v.armor.pointsPerPlate));
        CHECK(real.state().player.armor == doctest::Approx(real.state().player.armorMax));
    }
    {
        Game real(emptyWavesMap(), baseValues(), 7, withPerk("ammo_belt"));
        Game normal(emptyWavesMap(), baseValues(), 7, Loadout{});
        CHECK(real.state().weapon.reserveMax == normal.state().weapon.reserveMax + 2 * normal.state().weapon.magazine);
        Game shotgun(emptyWavesMap(), baseValues(), 7, withPerk("ammo_belt", SHOTGUN));
        Loadout noPerk;
        noPerk.primary = SHOTGUN;
        Game shotgunNormal(emptyWavesMap(), baseValues(), 7, noPerk);
        CHECK(shotgun.state().weapon.reserveMax == shotgunNormal.state().weapon.reserveMax + findPerk(v, "ammo_belt")->reserveShotgunShells);
    }
}

TEST_CASE("Perks: Tough heals earlier, Plate Pro applies faster, Quiet Step, Looter") {
    const Values& v = *baseValues();
    auto healsAfter = [&](const Loadout& l) {
        auto game = wavesGame(l);
        game->setInvulnerable(false);
        game->damagePlayer(200.0f, {0.0f, 0.0f, 10.0f}); // armor gone, health half
        const float h = game->state().player.health;
        REQUIRE(h < v.player.maxHealth);
        int t = 0;
        while (game->state().player.health <= h && t < 600) {
            game->step({});
            ++t;
        }
        return t;
    };
    const int normal = healsAfter(Loadout{}), tough = healsAfter(withPerk("tough"));
    CHECK(normal == doctest::Approx(seconds(v.player.regenDelay)).epsilon(0.03));
    CHECK(tough == doctest::Approx(seconds(v.player.regenDelay * (1.0f + findPerk(v, "tough")->regenDelay))).epsilon(0.05));

    auto plateTakes = [&](const Loadout& l) {
        auto game = wavesGame(l);
        game->setInvulnerable(false);
        game->damagePlayer(60.0f, {0.0f, 0.0f, 10.0f});
        const float before = game->state().player.armor;
        int t = 0;
        while (game->state().player.armor <= before && t < 600) {
            game->step({BTN_PLATE, 0.0f, 0.0f});
            ++t;
        }
        return t;
    };
    CHECK(plateTakes(withPerk("plate_pro")) < plateTakes(Loadout{}));

    CHECK(wavesGame(withPerk("quiet_step"))->perks().stepHearFactor == doctest::Approx(0.5f));
    CHECK(wavesGame(withPerk("looter"))->perks().lootFactor == doctest::Approx(2.0f));
    // Without perks: everything neutral (does not change old recordings).
    const PerkEffect neutral = wavesGame(Loadout{})->perks();
    CHECK(neutral.reloadFactor == 1.0f);
    CHECK(neutral.lootFactor == 1.0f);
    CHECK(neutral.reserveMags == 0);
}

TEST_CASE("Perks: Looter - on average twice as much loot, without disrupting the flow") {
    // Kill many enemies by knife from behind and count the loot (same seed).
    auto loot = [](const Loadout& l) {
        int items = 0;
        for (int round = 0; round < 30; ++round) {
            auto game = std::make_unique<Game>(emptyWavesMap(), baseValues(), 100 + static_cast<std::uint64_t>(round), l);
            game->stopWaves();
            game->setInvulnerable(true);
            game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.5f}, 0.0f);
            runTicks(*game, 0, 2);
            runUntilKill(*game, BTN_KNIFE, seconds(1.5f));
            items += static_cast<int>(game->state().loot.size());
        }
        return items;
    };
    const int normal = loot(Loadout{}), looter = loot(withPerk("looter"));
    MESSAGE("LootDrop from 30 kills: without perk " << normal << ", with Looter " << looter);
    CHECK(looter > normal);
}

TEST_CASE("Perks: Gunsmith grants bonus ammo per special weapon from perks.toml") {
    const Values& v = *baseValues();
    const PerkValues* gs = findPerk(v, "gunsmith");
    REQUIRE(gs != nullptr);

    // 1. Real config/perks.toml: each special weapon in slot 3 gets its configured bonus.
    for (WeaponClass cl : {WeaponClass::GrenadeLauncher, WeaponClass::Crossbow, WeaponClass::Rpg}) {
        CAPTURE(weaponId(cl));
        Loadout without;
        without.secondary = cl;
        Loadout with = withPerk("gunsmith");
        with.special = cl;

        Game gameWithout(emptyWavesMap(), baseValues(), 11, without);
        Game gameWith(emptyWavesMap(), baseValues(), 11, with);
        const WeaponValues& bw = v.baseWeapon(cl);
        const int base = bw.magazine * bw.reserveMags;
        CHECK(gameWithout.state().weaponSlots[1].reserveMax == base);
        CHECK(gameWith.state().weaponSlots[2].reserveMax == base + gs->reserveSpecialFor(cl));
        CHECK(gameWith.state().weaponSlots[2].reserve == gameWith.state().weaponSlots[2].reserveMax);
    }

    // Helper: loads the real files from config/ and swaps only perks.toml for a test text.
    auto readFile = [](const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        REQUIRE(in.good());
        std::ostringstream out;
        out << in.rdbuf();
        return out.str();
    };
    const std::string dir = std::string(MILLY_SOURCE_DIR) + "/config";
    const std::string playerTxt = readFile(dir + "/player.toml");
    const std::string weaponsTxt = readFile(dir + "/weapons.toml");
    const std::string enemiesTxt = readFile(dir + "/enemies.toml");
    const std::string attTxt = readFile(dir + "/attachments.toml");
    const std::string wavesTxt = readFile(dir + "/waves.toml");

    // 2. Individual values + standard + explicit 0 overrides standard + live reload via setValues().
    {
        const std::string perksTxt = R"(
[gunsmith]
name = "Gunsmith"
description = "Test"
slot = 2
min_player_level = 1
third_weapon_slot = true

[gunsmith.reserve_special]
standard = 3
grenade_launcher = 9
rpg = 0
)";
        std::string error;
        const auto loaded = loadValuesFromText(playerTxt, weaponsTxt, enemiesTxt, attTxt, &error, &wavesTxt, &perksTxt);
        INFO(error);
        REQUIRE(loaded.has_value());
        const PerkValues* p = findPerk(*loaded, "gunsmith");
        REQUIRE(p != nullptr);
        CHECK(p->reserveSpecialFor(WeaponClass::GrenadeLauncher) == 9);
        CHECK(p->reserveSpecialFor(WeaponClass::Crossbow) == 3); // not listed -> standard
        CHECK(p->reserveSpecialFor(WeaponClass::Rpg) == 0);      // explicit 0 overrides standard

        auto ptr1 = std::make_shared<const Values>(*loaded);
        Loadout l;
        l.perks[1] = "gunsmith";
        l.special = WeaponClass::Rpg;
        Game sp(emptyWavesMap(), ptr1, 13, l);
        const int rpgBase = ptr1->rpg.magazine * ptr1->rpg.reserveMags;
        CHECK(sp.state().weaponSlots[2].reserveMax == rpgBase);

        // Live reload with higher RPG bonus (rpg = 4) updates reserveMax & reserve immediately.
        const std::string perksTxt2 = R"(
[gunsmith]
name = "Gunsmith"
description = "Test"
slot = 2
min_player_level = 1
third_weapon_slot = true

[gunsmith.reserve_special]
grenade_launcher = 9
crossbow = 5
rpg = 4
)";
        const auto loaded2 = loadValuesFromText(playerTxt, weaponsTxt, enemiesTxt, attTxt, &error, &wavesTxt, &perksTxt2);
        INFO(error);
        REQUIRE(loaded2.has_value());
        sp.setValues(std::make_shared<const Values>(*loaded2));
        CHECK(sp.state().weaponSlots[2].reserveMax == rpgBase + 4);
        CHECK(sp.state().weaponSlots[2].reserve == rpgBase + 4);
    }

    // 3. Backwards compatibility: single number reserve_special = 5 applies to all special weapons.
    {
        const std::string perksTxt = R"(
[gunsmith]
name = "Gunsmith"
description = "Test"
slot = 2
min_player_level = 1
third_weapon_slot = true
reserve_special = 5
)";
        std::string error;
        const auto loaded = loadValuesFromText(playerTxt, weaponsTxt, enemiesTxt, attTxt, &error, &wavesTxt, &perksTxt);
        INFO(error);
        REQUIRE(loaded.has_value());
        const PerkValues* p = findPerk(*loaded, "gunsmith");
        REQUIRE(p != nullptr);
        CHECK(p->reserveSpecialFor(WeaponClass::GrenadeLauncher) == 5);
        CHECK(p->reserveSpecialFor(WeaponClass::Crossbow) == 5);
        CHECK(p->reserveSpecialFor(WeaponClass::Rpg) == 5);
    }

    // 4. Validation cleanly rejects non-special weapons and invalid values.
    {
        const std::string perksWrongWeapon = R"(
[gunsmith]
name = "Gunsmith"
description = "Test"
slot = 2
min_player_level = 1
third_weapon_slot = true

[gunsmith.reserve_special]
assault_rifle = 4
)";
        std::string error;
        CHECK_FALSE(loadValuesFromText(playerTxt, weaponsTxt, enemiesTxt, attTxt, &error, &wavesTxt, &perksWrongWeapon).has_value());
        CHECK(error.find("assault_rifle") != std::string::npos);

        const std::string perksNegative = R"(
[gunsmith]
name = "Gunsmith"
description = "Test"
slot = 2
min_player_level = 1
third_weapon_slot = true

[gunsmith.reserve_special]
rpg = -1
)";
        error.clear();
        CHECK_FALSE(loadValuesFromText(playerTxt, weaponsTxt, enemiesTxt, attTxt, &error, &wavesTxt, &perksNegative).has_value());
        CHECK(error.find("rpg") != std::string::npos);
    }
}

TEST_CASE("ProgressNotice carries itemId for weapon skins, trophy charms, level charms, and profile items") {
    const Values& v = *baseValues();

    // 1. Camo challenge unlock carries camo itemId + weapon class.
    {
        Progress p;
        int woodlandTarget = 100;
        for (const CamoChallenge& c : v.progress.camoChallenges) {
            if (c.partId == "camo_woodland") woodlandTarget = c.target;
        }
        p.weapon(ASSAULT).camoProgress.push_back({"camo_woodland", woodlandTarget - 1});
        const std::vector<ProgressNotice> notices =
            recordProgressEvent(p, v, kill(static_cast<int>(ASSAULT), false, EnemyType::Soldier, KillSource::Weapon, 10));
        bool found = false;
        for (const ProgressNotice& n : notices) {
            if (n.kind == ProgressNotice::Kind::Camo && n.itemId == "camo_woodland") {
                found = true;
                CHECK(n.weapon == static_cast<int>(ASSAULT));
            }
        }
        CHECK(found);
    }

    // 2. Trophy charm unlock carries trophy itemId.
    {
        Progress p;
        int juggTarget = 10;
        for (const TrophyChallenge& tc : v.progress.trophyChallenges) {
            if (tc.partId == "trophy_juggernaut_helmet") juggTarget = tc.target;
        }
        p.trophyProgress.push_back({"trophy_juggernaut_helmet", juggTarget - 1});
        const std::vector<ProgressNotice> notices =
            recordProgressEvent(p, v, kill(static_cast<int>(ASSAULT), false, EnemyType::Juggernaut, KillSource::Weapon, 10));
        bool found = false;
        for (const ProgressNotice& n : notices) {
            if (n.kind == ProgressNotice::Kind::Trophy && n.itemId == "trophy_juggernaut_helmet") found = true;
        }
        CHECK(found);
    }

    // 3. Weapon-level camo unlock (level 6 = camo_olive) carries camo itemId.
    {
        Progress p;
        p.weapon(ASSAULT).xp = xpForWeaponLevel(v, 6) - 1;
        const std::vector<ProgressNotice> notices =
            recordProgressEvent(p, v, kill(static_cast<int>(ASSAULT), false, EnemyType::Soldier, KillSource::Weapon, 1));
        bool found = false;
        for (const ProgressNotice& n : notices) {
            if (n.kind == ProgressNotice::Kind::WeaponLevel && n.level == 6 && n.itemId == "camo_olive") found = true;
        }
        CHECK(found);
    }

    // 4. Player-level skin (level 2 = camo_arctic) and player-level charm (level 10 = charm_crosshair) carry itemId.
    {
        Progress p;
        p.playerXp = xpForPlayerLevel(v, 2) - 1;
        const std::vector<ProgressNotice> nSkin =
            recordProgressEvent(p, v, kill(-1, false, EnemyType::Soldier, KillSource::Knife, 1));
        bool foundSkin = false;
        for (const ProgressNotice& n : nSkin) {
            if (n.kind == ProgressNotice::Kind::PlayerLevel && n.level == 2 && n.itemId == "camo_arctic") foundSkin = true;
        }
        CHECK(foundSkin);

        p.playerXp = xpForPlayerLevel(v, 10) - 1;
        const std::vector<ProgressNotice> nCharm =
            recordProgressEvent(p, v, kill(-1, false, EnemyType::Soldier, KillSource::Knife, 1));
        bool foundCharm = false;
        for (const ProgressNotice& n : nCharm) {
            if (n.kind == ProgressNotice::Kind::PlayerLevel && n.level == 10 && n.itemId == "charm_crosshair") {
                foundCharm = true;
            }
        }
        CHECK(foundCharm);
    }

    // 5. Profile unlock notice carries profile itemId.
    {
        Progress p;
        const std::vector<std::uint8_t> before = unlockedProfileItems(v, p);
        p.playerXp = xpForPlayerLevel(v, 40);
        std::vector<ProgressNotice> notices;
        markNewProfileUnlocks(p, v, before, &notices);
        REQUIRE_FALSE(notices.empty());
        for (const ProgressNotice& n : notices) {
            CHECK(n.kind == ProgressNotice::Kind::Profile);
            CHECK_FALSE(n.itemId.empty());
            CHECK(findProfileItem(v, n.itemId) != nullptr);
        }
    }
}

TEST_CASE("Progress: Kar98k unlock level and 10 new attachments unlock cleanly across weapon levels") {
    const Values& v = *baseValues();
    CHECK(v.progress.weaponUnlockLevel[static_cast<std::size_t>(WeaponClass::Kar98k)] == 9);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::Sniper, "stock_precision") == 19);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::AssaultRifle, "silencer_heavy") == 19);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::Browning725, "silencer_heavy") == 17);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::Kar98k, "silencer_heavy") == 17);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::Kar98k, "conv_kar98k_obrez") == 19);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::Kar98k, "conv_kar98k_trench") == 20);
    CHECK(v.progress.weaponUnlockLevel[static_cast<std::size_t>(WeaponClass::FnFal)] == 14);
    CHECK(v.progress.weaponUnlockLevel[static_cast<std::size_t>(WeaponClass::Mg4)] == 18);
    CHECK(v.progress.weaponUnlockLevel[static_cast<std::size_t>(WeaponClass::Mk14Ebr)] == 22);
    CHECK(v.progress.weaponUnlockLevel[static_cast<std::size_t>(WeaponClass::PkpPecheneg)] == 30);
    CHECK(v.progress.weaponUnlockLevel[static_cast<std::size_t>(WeaponClass::BarrettM82)] == 35);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::Mk14Ebr, "conv_mk14_emr") == 20);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::FnFal, "conv_fal_slr") == 20);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::BarrettM82, "conv_m82_ap") == 20);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::PkpPecheneg, "conv_pkp_heavy") == 20);
    CHECK(partUnlockWeaponLevel(v, WeaponClass::Mg4, "conv_mg4_mg5") == 20);
}

TEST_CASE("Operation Fortress v4.0: 6 medals, round awards, FORTRESS banner & Mini-Cannon trophy charm") {
    const Values& v = *baseValues();

    // 1. All 6 new v4.0 Fortress medals have valid names, unique IDs, XP > 0, and persist in save files.
    constexpr Medal V4_MEDALS[6] = {
        Medal::FortressArchitect,
        Medal::SectorBreacher,
        Medal::HeavyOrdnance,
        Medal::IronBastion,
        Medal::BrrrtOperator,
        Medal::PackAlpha,
    };
    CHECK(MEDAL_COUNT == 45);
    Progress prog;
    for (Medal m : V4_MEDALS) {
        CAPTURE(medalId(m));
        CHECK(std::string(medalName(m)) != "?");
        CHECK(std::string(medalId(m)) != "?");
        CHECK(v.medals.xpFor(m) > 0);
        ProgressEvent ev;
        ev.kind = ProgressEvent::Kind::Medal;
        ev.medal = m;
        ev.xp = v.medals.xpFor(m);
        recordProgressEvent(prog, v, ev);
        CHECK(prog.stats.medals[static_cast<std::size_t>(m)] == 1);
    }

    // 2. FORTRESS Profile Banner exists, starts locked, unlocks upon earning Iron Bastion, and roundtrips on wire.
    const ProfileItemValues* fortBanner = findProfileItem(v, "banner_fortress");
    REQUIRE(fortBanner != nullptr);
    CHECK(fortBanner->kind == ProfileKind::Banner);
    CHECK(fortBanner->name == "FORTRESS");
    CHECK(fortBanner->num == 13);
    CHECK(fortBanner->condition == ProfileCondition::Medal);
    CHECK(fortBanner->medal == static_cast<int>(Medal::IronBastion));
    {
        Progress fresh;
        CHECK_FALSE(isProfileItemUnlocked(v, fresh, "banner_fortress"));
        CHECK(profileLockReason(v, fresh, "banner_fortress").find("Iron Bastion") != std::string::npos);

        ProgressEvent ev;
        ev.kind = ProgressEvent::Kind::Medal;
        ev.medal = Medal::IronBastion;
        ev.xp = v.medals.xpFor(Medal::IronBastion);
        const auto notices = recordProgressEvent(fresh, v, ev);
        CHECK(isProfileItemUnlocked(v, fresh, "banner_fortress"));
        CHECK(profileLockReason(v, fresh, "banner_fortress").empty());
        bool sawBannerNotice = false;
        for (const ProgressNotice& n : notices) {
            if (n.kind == ProgressNotice::Kind::Profile && n.itemId == "banner_fortress") sawBannerNotice = true;
        }
        CHECK(sawBannerNotice);

        Appearance app;
        app.banner = "banner_fortress";
        CHECK(effectiveAppearance(app, v, &fresh).banner == "banner_fortress");
        const NetAppearance net = appearanceToNet(v, app, 10);
        CHECK(appearanceFromNet(v, net).banner == "banner_fortress");
    }

    // 3. Mini-Cannon Trophy Charm unlocks via Fortress turret kills (KillSource::Fortress), not regular weapon kills.
    REQUIRE(findAttachment(v, "trophy_mini_cannon", WeaponClass::AssaultRifle) != nullptr);
    int cannonTarget = 0;
    for (const TrophyChallenge& tc : v.progress.trophyChallenges) {
        if (tc.partId == "trophy_mini_cannon") {
            CHECK(tc.kind == ChallengeKind::FortressKills);
            cannonTarget = tc.target;
        }
    }
    REQUIRE(cannonTarget >= 1);
    {
        Progress tp;
        CHECK_FALSE(isTrophyUnlocked(v, tp, "trophy_mini_cannon"));
        CHECK_FALSE(isPartUnlocked(v, tp, WeaponClass::AssaultRifle, "trophy_mini_cannon"));
        CHECK(trophyLockReason(v, tp, "trophy_mini_cannon").find("Fortress") != std::string::npos);

        // Regular weapon kills must NOT progress the Fortress turret trophy.
        for (int i = 0; i < 5; ++i) {
            recordProgressEvent(tp, v, kill(static_cast<int>(ASSAULT), false, EnemyType::Soldier, KillSource::Weapon, 25));
        }
        CHECK(tp.stats.fortressKills == 0);
        CHECK_FALSE(isTrophyUnlocked(v, tp, "trophy_mini_cannon"));

        // Fortress kills progress and unlock at target.
        for (int i = 0; i < cannonTarget - 1; ++i) {
            recordProgressEvent(tp, v, kill(-1, false, EnemyType::Soldier, KillSource::Fortress, 25));
        }
        CHECK_FALSE(isTrophyUnlocked(v, tp, "trophy_mini_cannon"));
        CHECK(tp.stats.fortressKills == cannonTarget - 1);

        const auto notices = recordProgressEvent(tp, v, kill(-1, false, EnemyType::Soldier, KillSource::Fortress, 25));
        CHECK(tp.stats.fortressKills == cannonTarget);
        CHECK(isTrophyUnlocked(v, tp, "trophy_mini_cannon"));
        CHECK(isPartUnlocked(v, tp, WeaponClass::AssaultRifle, "trophy_mini_cannon"));
        CHECK(trophyLockReason(v, tp, "trophy_mini_cannon").empty());
        bool sawTrophyNotice = false;
        for (const ProgressNotice& n : notices) {
            if (n.kind == ProgressNotice::Kind::Trophy && n.itemId == "trophy_mini_cannon") sawTrophyNotice = true;
        }
        CHECK(sawTrophyNotice);

        // Save/load roundtrip preserves fortressKills, medals, banner unlock & trophy unlock.
        for (Medal m : V4_MEDALS) tp.stats.medals[static_cast<std::size_t>(m)] = 2;
        Progress loaded;
        std::string err;
        REQUIRE_MESSAGE(progressFromText(toText(tp), &loaded, &err), err);
        CHECK(loaded.stats.fortressKills == cannonTarget);
        CHECK(isTrophyUnlocked(v, loaded, "trophy_mini_cannon"));
        CHECK(isProfileItemUnlocked(v, loaded, "banner_fortress"));
        for (Medal m : V4_MEDALS) {
            CHECK(loaded.stats.medals[static_cast<std::size_t>(m)] == 2);
        }
    }

    // 4. v4.0 Round Awards: Master Engineer, Fortress Defender, and Heavy Gunner.
    {
        std::vector<RoundAwardPlayer> players;
        RoundAwardPlayer eng;
        eng.name = "Engineer";
        eng.kills = 40;
        eng.damage = 4000;
        eng.wave = 6;
        eng.fortressStructuresBuilt = 5;
        eng.fortressKills = 18;
        eng.heavyCannonKills = 2;
        RoundAwardPlayer gunner;
        gunner.name = "Gunner";
        gunner.kills = 55;
        gunner.damage = 6000;
        gunner.wave = 6;
        gunner.fortressStructuresBuilt = 2;
        gunner.fortressKills = 34;
        gunner.heavyCannonKills = 14;
        players.push_back(eng);
        players.push_back(gunner);

        const auto awards = computeRoundAwards(players, true, 4);
        bool hasEng = false, hasDef = false, hasHeavy = false;
        for (const RoundAward& a : awards) {
            if (a.kind == RoundAwardKind::MasterEngineer && a.playerName == "Engineer" && a.value == 5) hasEng = true;
            if (a.kind == RoundAwardKind::FortressDefender && a.playerName == "Gunner" && a.value == 34) hasDef = true;
            if (a.kind == RoundAwardKind::HeavyGunner && a.playerName == "Gunner" && a.value == 14) hasHeavy = true;
        }
        CHECK(hasEng);
        CHECK(hasDef);
        CHECK(hasHeavy);
    }
}
