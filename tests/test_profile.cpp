// Tests for the player profile (2026-11-30): catalog in progress.toml ([profile.<id>]), unlocking from
// level, stats and the new counters (boss wins, hardcore wave, revives), saved
// selection ("Appearance") and the "NEW" badge.
// Tests intentionally avoid hardcoded thresholds so tuning in config/ does not break them.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map openMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

// First item in the catalog with this condition (nullptr if none left after tuning).
const ProfileItemValues* firstWith(const Values& v, ProfileCondition condition) {
    for (const ProfileItemValues& p : v.progress.profileItems) {
        if (p.condition == condition) return &p;
    }
    return nullptr;
}

int xpForPlayerLevel(const Values& v, int level) {
    return level <= 1 ? 0 : v.progress.playerXp[static_cast<std::size_t>(level - 2)];
}

// Brings the save state exactly to the target of this condition (or just below with minus > 0).
void fulfill(Progress& prog, const Values& v, const ProfileItemValues& p, int minus = 0) {
    const int target = std::max(p.target - minus, 0);
    switch (p.condition) {
    case ProfileCondition::Free: break;
    case ProfileCondition::PlayerLevel: prog.playerXp = xpForPlayerLevel(v, target); break;
    case ProfileCondition::Kills: prog.stats.kills = target; break;
    case ProfileCondition::Headshots: prog.stats.headshots = target; break;
    case ProfileCondition::BestWave: prog.stats.bestWave = target; break;
    case ProfileCondition::Rounds: prog.stats.rounds = target; break;
    case ProfileCondition::PlaytimeHours: prog.stats.playtime = 3600.0 * target; break;
    case ProfileCondition::Medal: prog.stats.medals[static_cast<std::size_t>(p.medal)] = target; break;
    case ProfileCondition::BossWin: prog.stats.bossWins[static_cast<std::size_t>(p.enemy)] = target; break;
    case ProfileCondition::WaveBossWins:
        prog.stats.bossWins[static_cast<std::size_t>(EnemyType::Pyro)] = target;
        break;
    case ProfileCondition::HardcoreWave: prog.stats.bestHardcoreWave = target; break;
    case ProfileCondition::Revives: prog.stats.revives = target; break;
    case ProfileCondition::Evacuations: prog.stats.evacuations = target; break;
    case ProfileCondition::OverdriveWave: prog.stats.bestOverdriveWave = target; break;
    }
}

// Kills this enemy with the knife from behind (solo) and collects all progress events.
std::vector<ProgressEvent> killWithKnife(Game& game, const Values& values, int idx) {
    std::vector<ProgressEvent> all;
    auto collect = [&] {
        for (const ProgressEvent& pe : game.progressEvents()) all.push_back(pe);
    };
    const std::size_t i = static_cast<std::size_t>(idx);
    for (int attempt = 0; attempt < 6 && game.state().soldiers[i].alive; ++attempt) {
        game.mutableState().soldiers[i].health = 1.0f;
        const float dir = game.state().soldiers[i].figure.yaw;
        const Vec3 behind = game.state().soldiers[i].figure.pos - Vec3{std::sin(dir), 0.0f, std::cos(dir)} * 1.1f;
        game.teleportPlayer(behind, dir);
        game.step({0, dir, 0.0f});
        collect();
        game.step({BTN_KNIFE, dir, 0.0f});
        collect();
        for (int t = 0; t < seconds(values.knife.duration) + 3; ++t) {
            game.step({0, dir, 0.0f});
            collect();
        }
    }
    return all;
}

int countKind(const std::vector<ProgressEvent>& list, ProgressEvent::Kind kind) {
    return static_cast<int>(std::count_if(list.begin(), list.end(), [&](const ProgressEvent& e) { return e.kind == kind; }));
}

} // namespace

// ---------------------------------------------------------------------------
// Catalog
// ---------------------------------------------------------------------------

TEST_CASE("Profile catalog: progress.toml has skins, accessories, avatars and banners with unique numbers") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    const std::vector<ProfileItemValues>& items = v.progress.profileItems;
    REQUIRE_FALSE(items.empty());

    std::array<int, PROFILE_KIND_COUNT> perKind{};
    std::array<int, PROFILE_SLOT_COUNT> perSlot{};
    std::set<std::string> ids;
    std::set<std::pair<int, int>> numbers;
    for (const ProfileItemValues& p : items) {
        CAPTURE(p.id);
        ++perKind[static_cast<std::size_t>(p.kind)];
        if (p.kind == ProfileKind::Accessory) ++perSlot[static_cast<std::size_t>(p.slot)];
        CHECK(ids.insert(p.id).second);
        CHECK(numbers.insert({static_cast<int>(p.kind), p.num}).second);
        CHECK(p.num >= 1);
        CHECK(p.num <= 255);
        CHECK_FALSE(p.name.empty());
        // Roundtrip by id and number.
        CHECK(findProfileItem(v, p.id) == &p);
        CHECK(findProfileItemByNum(v, p.kind, p.num) == &p);
        if (p.condition != ProfileCondition::Free) CHECK(p.target >= 1);
        if (p.kind == ProfileKind::Picture) CHECK(p.icon.empty() != p.file.empty());
        if (p.kind == ProfileKind::Skin) CHECK(p.palette.size() == 11);
        if (p.replacesHelmet) CHECK((p.kind == ProfileKind::Accessory && p.slot == ProfileSlot::Head));
    }
    // There is something of every kind, and at least one item in every accessory slot.
    for (int a = 0; a < PROFILE_KIND_COUNT; ++a) {
        CAPTURE(a);
        CHECK(perKind[static_cast<std::size_t>(a)] >= 3);
    }
    for (int s = 0; s < PROFILE_SLOT_COUNT; ++s) {
        CAPTURE(s);
        CHECK(perSlot[static_cast<std::size_t>(s)] >= 1);
    }
    // The empty id is the default item: no catalog entry, but always unlocked.
    CHECK(findProfileItem(v, "") == nullptr);
    CHECK(findProfileItemByNum(v, ProfileKind::Skin, 0) == nullptr);
    CHECK(isProfileItemUnlocked(v, Progress{}, ""));

    // Face glasses compatibility & new Sunglasses accessory.
    const ProfileItemValues* glasses = findProfileItem(v, "face_sunglasses");
    REQUIRE(glasses != nullptr);
    CHECK(glasses->kind == ProfileKind::Accessory);
    CHECK(glasses->slot == ProfileSlot::Face);
    CHECK(glasses->name == "Glasses");
    CHECK(glasses->num == 8);

    const ProfileItemValues* shades = findProfileItem(v, "face_shades");
    REQUIRE(shades != nullptr);
    CHECK(shades->kind == ProfileKind::Accessory);
    CHECK(shades->slot == ProfileSlot::Face);
    CHECK(shades->name == "Sunglasses");
    CHECK(shades->num == 13);
    CHECK(perSlot[static_cast<std::size_t>(ProfileSlot::Face)] >= 4);

    // Both face eyewear items roundtrip cleanly via NetAppearance (Protocol v17, 7 bytes) and builds text.
    for (const char* faceId : {"face_sunglasses", "face_shades"}) {
        Appearance a;
        a.face = faceId;
        CHECK(appearanceFromText(toText(a)) == a);
        const NetAppearance net = appearanceToNet(v, a, 10);
        CHECK(appearanceFromNet(v, net) == a);
        // Misplaced into head slot is rejected.
        Appearance bad;
        bad.head = faceId;
        CHECK(effectiveAppearance(bad, v, nullptr).head.empty());
    }
    // Enum ids roundtrip.
    for (int a = 0; a < PROFILE_KIND_COUNT; ++a) {
        CHECK(profileKindFromId(profileKindId(static_cast<ProfileKind>(a))) == static_cast<ProfileKind>(a));
    }
    for (int b = 0; b < PROFILE_CONDITION_COUNT; ++b) {
        const ProfileCondition cond = static_cast<ProfileCondition>(b);
        CHECK(profileConditionFromId(profileConditionId(cond)) == cond);
    }
    int bosses = 0;
    for (int g = 0; g < ENEMY_TYPE_COUNT; ++g) {
        const char* k = bossId(g);
        CHECK((k != nullptr) == isBossEnemy(static_cast<EnemyType>(g)));
        if (k) {
            CHECK(bossFromId(k) == g);
            ++bosses;
        }
    }
    CHECK(bosses == 5);
    CHECK(bossFromId("soldier") == -1);
}

TEST_CASE("Profile catalog: errors in [profile] are rejected on load, without [profile] only default appearance exists") {
    const std::string sp = readConfigFile("player.toml"), wa = readConfigFile("weapons.toml"), ge = readConfigFile("enemies.toml");
    const std::string at = readConfigFile("attachments.toml"), we = readConfigFile("waves.toml"), pe = readConfigFile("perks.toml");
    const std::string fo = readConfigFile("progress.toml");
    auto load = [&](const std::string& progress, std::string* error) {
        return loadValuesFromText(sp, wa, ge, at, error, &we, &pe, &progress);
    };
    std::string error;
    REQUIRE_MESSAGE(load(fo, &error).has_value(), error);

    const char* const BAD[] = {
        "[profile.test_a]\ntype = \"hut\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                        // unknown kind
        "[profile.test_a]\ntype = \"banner\"\nname = \"X\"\ncondition = \"free\"\n",                               // order missing
        "[profile.test_a]\ntype = \"banner\"\norder = 1\nname = \"X\"\ncondition = \"free\"\n",                       // duplicate order
        "[profile.test_a]\ntype = \"banner\"\norder = 200\ncondition = \"free\"\n",                                   // name missing
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"kills\"\n",                    // count missing
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"zauberei\"\n",                 // unknown condition
        "[profile.test_a]\ntype = \"accessory\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                 // slot missing
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nslot = \"head\"\n",    // slot only for accessories
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\npattern = \"nix\"\n",   // unknown pattern
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"boss_kill\"\ncount = 1\nenemy = \"soldier\"\n", // not a boss
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"medal\"\ncount = 1\n",     // medal missing
        "[profile.test_a]\ntype = \"picture\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                       // neither icon nor file
        "[profile.test_a]\ntype = \"picture\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nicon = \"xp\"\ncolor = \"red\"\n", // unreadable color
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nunsinn = 1\n",         // unknown key
        "[profile.Test-A]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                     // id with invalid chars
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nreplaces_helmet = true\n", // head accessories only
    };
    for (const char* extra : BAD) {
        CAPTURE(extra);
        error.clear();
        CHECK_FALSE(load(fo + "\n" + extra, &error).has_value());
        CHECK(error.find("profile") != std::string::npos);
    }
    // A valid additional item is accepted.
    error.clear();
    const auto more = load(fo + "\n[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"Test\"\ncondition = \"kills\"\ncount = 7\n", &error);
    REQUIRE_MESSAGE(more.has_value(), error);
    const ProfileItemValues* added = findProfileItem(*more, "test_a");
    REQUIRE(added != nullptr);
    CHECK(added->target == 7);
    CHECK(findProfileItemByNum(*more, ProfileKind::Banner, 200) == added);

    // Without progress.toml: no catalog, default appearance stays unlocked, any selection is stripped.
    error.clear();
    const auto without = loadValuesFromText(sp, wa, ge, at, &error, &we, &pe, nullptr);
    REQUIRE_MESSAGE(without.has_value(), error);
    CHECK(without->progress.profileItems.empty());
    CHECK(isProfileItemUnlocked(*without, Progress{}, ""));
    Appearance wish;
    wish.skin = "skin_desert";
    CHECK(effectiveAppearance(wish, *without, nullptr).empty());
}

TEST_CASE("Profile catalog: equal number of female and male skins, at least one in pink; figure and hair are checked") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    // Pink: strong red, clear blue, little green (e.g. #FF6FB5) - intentionally a color property, not a name.
    auto isPink = [](std::uint32_t rgb) {
        const int r = static_cast<int>((rgb >> 16) & 0xFF), g = static_cast<int>((rgb >> 8) & 0xFF), b = static_cast<int>(rgb & 0xFF);
        return r >= 200 && b >= 120 && r > b && b > g && r - g >= 60 && 4 * g <= 3 * r;
    };
    int male = 1; // the default skin "Special Unit" is not in the catalog and counts here
    int female = 0, pink = 0;
    for (const ProfileItemValues& p : v.progress.profileItems) {
        CAPTURE(p.id);
        if (p.kind != ProfileKind::Skin) {
            CHECK_FALSE(p.female); // figure belongs to skin
            continue;
        }
        if (!p.female) {
            ++male;
            continue;
        }
        ++female;
        // A skin counts as pink if its accent and more than half of its palette colors are pink.
        const auto pinkParts = std::count_if(p.palette.begin(), p.palette.end(), isPink);
        if (isPink(p.color) && 2 * static_cast<std::size_t>(pinkParts) > p.palette.size()) ++pink;
    }
    CHECK(female >= 1);
    CHECK(female == male);
    CHECK(pink >= 1);

    // The body attribute in the catalog: only on skins, only known values; hair only on female skins.
    const std::string sp = readConfigFile("player.toml"), wa = readConfigFile("weapons.toml"), ge = readConfigFile("enemies.toml");
    const std::string at = readConfigFile("attachments.toml"), we = readConfigFile("waves.toml"), pe = readConfigFile("perks.toml");
    const std::string fo = readConfigFile("progress.toml");
    auto load = [&](const std::string& progress, std::string* error) {
        return loadValuesFromText(sp, wa, ge, at, error, &we, &pe, &progress);
    };
    const char* const BAD[] = {
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nbody = \"female\"\n",       // only on skins
        "[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nbody = \"giant\"\n",            // unknown body
        "[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nhair = \"#FF00FF\"\n",           // hair without female
        "[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nbody = \"female\"\nhair = \"purple\"\n", // unreadable color
    };
    std::string error;
    for (const char* extra : BAD) {
        CAPTURE(extra);
        error.clear();
        CHECK_FALSE(load(fo + "\n" + extra, &error).has_value());
        CHECK(error.find("profile") != std::string::npos);
    }
    error.clear();
    const auto more = load(fo + "\n[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"Test\"\ncondition = \"free\"\nbody = \"female\"\n"
                                "hair = \"#12AB34\"\n[profile.test_b]\ntype = \"skin\"\norder = 201\nname = \"Test2\"\ncondition = \"free\"\n"
                                "body = \"male\"\n",
                           &error);
    REQUIRE_MESSAGE(more.has_value(), error);
    const ProfileItemValues* woman = findProfileItem(*more, "test_a");
    const ProfileItemValues* man = findProfileItem(*more, "test_b");
    REQUIRE(woman != nullptr);
    REQUIRE(man != nullptr);
    CHECK(woman->female);
    CHECK(woman->hair == 0x12AB34u);
    CHECK_FALSE(man->female);
}

// ---------------------------------------------------------------------------
// Unlocking
// ---------------------------------------------------------------------------

TEST_CASE("Profile unlocking: every condition locks just below and unlocks at target (retroactively from save)") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    int checked = 0;
    for (const ProfileItemValues& p : v.progress.profileItems) {
        CAPTURE(p.id);
        if (p.condition == ProfileCondition::Free) {
            CHECK(isProfileItemUnlocked(v, Progress{}, p.id));
            CHECK(profileLockReason(v, Progress{}, p.id).empty());
            continue;
        }
        if (p.condition == ProfileCondition::PlayerLevel && p.target > maxPlayerLevel(v.progress)) continue;
        // Fresh save: locked, with readable reason and progress 0 of target.
        const Progress fresh;
        const ProfileLock s0 = profileItemLock(v, fresh, p.id);
        if (!(p.condition == ProfileCondition::PlayerLevel && p.target <= 1)) {
            CHECK_FALSE(s0.unlocked);
            CHECK(s0.target == p.target);
            CHECK_FALSE(profileLockReason(v, fresh, p.id).empty());
            CHECK(profileLockReason(v, fresh, p.id).find(" / " + std::to_string(p.target)) != std::string::npos);
        }
        // Just below: still locked.
        Progress almost;
        fulfill(almost, v, p, 1);
        if (p.condition == ProfileCondition::PlayerLevel) almost.playerXp = std::max(xpForPlayerLevel(v, p.target) - 1, 0);
        CHECK_FALSE(isProfileItemUnlocked(v, almost, p.id));
        // Exactly at target: unlocked - solely from the (old) save, without anything being recorded.
        Progress there;
        fulfill(there, v, p);
        const ProfileLock s1 = profileItemLock(v, there, p.id);
        CHECK(s1.unlocked);
        CHECK(s1.current == s1.target);
        CHECK(profileLockReason(v, there, p.id).empty());
        // The state survives saving and loading (including the new counters).
        Progress back;
        std::string error;
        REQUIRE_MESSAGE(progressFromText(toText(there), &back, &error), error);
        CHECK(isProfileItemUnlocked(v, back, p.id));
        ++checked;
    }
    CHECK(checked >= 20);
    // Unknown items are never unlocked.
    CHECK_FALSE(isProfileItemUnlocked(v, Progress{}, "does_not_exist"));
    CHECK_FALSE(profileLockReason(v, Progress{}, "does_not_exist").empty());
    // Wave boss sum counts the four wave bosses, but not VEX.
    if (const ProfileItemValues* wb = firstWith(v, ProfileCondition::WaveBossWins)) {
        Progress prog;
        prog.stats.bossWins[static_cast<std::size_t>(EnemyType::CommanderVex)] = wb->target + 5;
        CHECK_FALSE(isProfileItemUnlocked(v, prog, wb->id));
        prog.stats.bossWins[static_cast<std::size_t>(EnemyType::Juggernaut)] = wb->target - 1;
        CHECK_FALSE(isProfileItemUnlocked(v, prog, wb->id));
        prog.stats.bossWins[static_cast<std::size_t>(EnemyType::Technician)] = 1;
        CHECK(isProfileItemUnlocked(v, prog, wb->id));
    }
}

TEST_CASE("Profile counters: boss win, hardcore wave and revive are recorded, saved, and old saves remain readable") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    Progress prog;
    const std::string emptyText = toText(prog);
    // A save without the new counters looks the same as before (no new keys).
    CHECK(emptyText.find("boss_siege") == std::string::npos);
    CHECK(emptyText.find("beste_hardcore_welle") == std::string::npos);
    CHECK(emptyText.find("revives") == std::string::npos);

    ProgressEvent boss;
    boss.kind = ProgressEvent::Kind::BossWin;
    boss.enemy = EnemyType::CommanderVex;
    boss.player = -1;
    const int xpBefore = prog.playerXp;
    recordProgressEvent(prog, v, boss);
    recordProgressEvent(prog, v, boss);
    boss.enemy = EnemyType::Phantom;
    recordProgressEvent(prog, v, boss);
    boss.enemy = EnemyType::Soldier; // not a boss: does not count
    recordProgressEvent(prog, v, boss);
    CHECK(prog.stats.bossWins[static_cast<std::size_t>(EnemyType::CommanderVex)] == 2);
    CHECK(prog.stats.bossWins[static_cast<std::size_t>(EnemyType::Phantom)] == 1);
    CHECK(prog.stats.bossWins[static_cast<std::size_t>(EnemyType::Soldier)] == 0);
    CHECK(prog.playerXp == xpBefore); // without XP
    CHECK(prog.stats.kills == 0);  // and no kill

    ProgressEvent wave;
    wave.kind = ProgressEvent::Kind::Wave;
    wave.wave = 7;
    recordProgressEvent(prog, v, wave);
    CHECK(prog.stats.bestWave == 7);
    CHECK(prog.stats.bestHardcoreWave == 0); // normal wave does not count as hardcore
    wave.hardcore = true;
    wave.wave = 4;
    recordProgressEvent(prog, v, wave);
    CHECK(prog.stats.bestHardcoreWave == 4);
    CHECK(prog.stats.bestWave == 7);

    ProgressEvent rev;
    rev.kind = ProgressEvent::Kind::Revive;
    for (int i = 0; i < 3; ++i) recordProgressEvent(prog, v, rev);
    CHECK(prog.stats.revives == 3);

    Progress back;
    std::string error;
    REQUIRE_MESSAGE(progressFromText(toText(prog), &back, &error), error);
    CHECK(toText(back) == toText(prog));
    CHECK(back.stats.bossWins == prog.stats.bossWins);
    CHECK(back.stats.bestHardcoreWave == 4);
    CHECK(back.stats.revives == 3);

    // Old save (without the counters): loads, counters start at 0.
    Progress old;
    REQUIRE_MESSAGE(progressFromText(emptyText, &old, &error), error);
    for (const int n : old.stats.bossWins) CHECK(n == 0);
    CHECK(old.stats.bestHardcoreWave == 0);
    CHECK(old.stats.revives == 0);
}

TEST_CASE("Profile NEW: newly unlocked item gets the badge and a notification, already achieved does not") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    const ProfileItemValues* p = firstWith(v, ProfileCondition::Kills);
    REQUIRE(p != nullptr);
    ProgressEvent kill;
    kill.kind = ProgressEvent::Kind::Kill;
    kill.source = KillSource::Knife;
    kill.xp = 0;

    Progress prog;
    prog.stats.kills = p->target - 2;
    auto m1 = recordProgressEvent(prog, v, kill); // one short
    CHECK_FALSE(isUnseen(prog, unseenKeyProfile(p->id)));
    CHECK(std::none_of(m1.begin(), m1.end(), [](const ProgressNotice& m) { return m.kind == ProgressNotice::Kind::Profile; }));
    auto m2 = recordProgressEvent(prog, v, kill); // now at target
    CHECK(isProfileItemUnlocked(v, prog, p->id));
    CHECK(isUnseen(prog, unseenKeyProfile(p->id)));
    const auto notice = std::find_if(m2.begin(), m2.end(), [](const ProgressNotice& m) { return m.kind == ProgressNotice::Kind::Profile; });
    REQUIRE(notice != m2.end());
    CHECK(notice->text.find(p->name) != std::string::npos);
    auto m3 = recordProgressEvent(prog, v, kill); // not a second time
    CHECK(std::none_of(m3.begin(), m3.end(), [](const ProgressNotice& m) { return m.kind == ProgressNotice::Kind::Profile; }));
    CHECK(std::count(prog.unseen.begin(), prog.unseen.end(), unseenKeyProfile(p->id)) == 1);
    CHECK(clearUnseen(prog, unseenKeyProfile(p->id)));
    CHECK_FALSE(isUnseen(prog, unseenKeyProfile(p->id)));

    // What was already achieved on load does not count as new.
    Progress old;
    old.stats.kills = p->target + 100;
    recordProgressEvent(old, v, kill);
    CHECK_FALSE(isUnseen(old, unseenKeyProfile(p->id)));

    // Round end: round conditions also set the badge (without notification).
    if (const ProfileItemValues* r = firstWith(v, ProfileCondition::Rounds)) {
        Progress g;
        g.stats.rounds = r->target - 1;
        recordRoundEnd(g, v, 1, 10.0f, HudState{});
        CHECK(g.stats.rounds == r->target);
        CHECK(isUnseen(g, unseenKeyProfile(r->id)));
    }
}

// ---------------------------------------------------------------------------
// Selection ("Appearance")
// ---------------------------------------------------------------------------

TEST_CASE("Profile appearance: text roundtrip, saved in builds.toml, old files remain readable") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    Appearance a;
    CHECK(a.empty());
    CHECK(toText(a) == "-");
    CHECK(appearanceFromText("-").empty());
    CHECK(appearanceFromText("").empty());
    a.skin = "skin_desert";
    a.head = "head_bear_ears";
    a.face = "face_sunglasses";
    a.back = "back_teddy";
    a.picture = "picture_vex";
    a.banner = "banner_gold";
    CHECK_FALSE(a.empty());
    CHECK(appearanceFromText(toText(a)) == a);
    CHECK(toText(a).find(' ') == std::string::npos);
    // Unreadable, unknown names and ids with invalid characters are dropped.
    const Appearance messy = appearanceFromText("skin=skin_forest,quatsch=1,head=Böse\"Zeichen,picture,banner=banner_gold#x,back=back_teddy");
    CHECK(messy.skin == "skin_forest");
    CHECK(messy.head.empty());
    CHECK(messy.picture.empty());
    CHECK(messy.banner.empty());
    CHECK(messy.back == "back_teddy");

    // In builds.toml: its own line, loadouts remain untouched.
    BuildStore store;
    store.current.primary = WeaponClass::Smg;
    const std::string withoutApp = toText(store);
    CHECK(withoutApp.find("appearance") == std::string::npos); // default appearance: file as before introduction
    store.appearance = a;
    const std::string withApp = toText(store);
    CHECK(withApp.find("appearance = \"") != std::string::npos);
    const BuildStore read = buildStoreFromText(withApp, v);
    CHECK(read.appearance == a);
    CHECK(read.current == store.current);
    // Old file without the line: default appearance.
    CHECK(buildStoreFromText(withoutApp, v).appearance.empty());
    CHECK(buildStoreFromText(withoutApp, v).current == store.current);
}

TEST_CASE("Profile appearance: effectiveAppearance strips locked, unknown, and misplaced items") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    const ProfileItemValues* freePic = nullptr;
    const ProfileItemValues* lockedSkin = nullptr;
    const ProfileItemValues* face = nullptr;
    for (const ProfileItemValues& p : v.progress.profileItems) {
        if (!freePic && p.kind == ProfileKind::Picture && p.condition == ProfileCondition::Free) freePic = &p;
        if (!lockedSkin && p.kind == ProfileKind::Skin && p.condition != ProfileCondition::Free) lockedSkin = &p;
        if (!face && p.kind == ProfileKind::Accessory && p.slot == ProfileSlot::Face) face = &p;
    }
    REQUIRE(freePic != nullptr);
    REQUIRE(lockedSkin != nullptr);
    REQUIRE(face != nullptr);

    Appearance wish;
    wish.skin = lockedSkin->id;
    wish.head = face->id;        // wrong slot
    wish.face = face->id;        // right slot, but (fresh save) possibly locked
    wish.back = "does_not_exist"; // unknown
    wish.picture = freePic->id;
    wish.banner = freePic->id;   // a picture is not a banner

    // Sandbox / "all unlocked" (no save): only unknown and misplaced items are stripped.
    const Appearance open = effectiveAppearance(wish, v, nullptr);
    CHECK(open.skin == lockedSkin->id);
    CHECK(open.head.empty());
    CHECK(open.face == face->id);
    CHECK(open.back.empty());
    CHECK(open.picture == freePic->id);
    CHECK(open.banner.empty());

    // With fresh save: locked items are also stripped, free items stay.
    const Progress fresh;
    const Appearance strict = effectiveAppearance(wish, v, &fresh);
    CHECK(strict.skin.empty());
    CHECK(strict.picture == freePic->id);
    CHECK(strict.face == (isProfileItemUnlocked(v, fresh, face->id) ? face->id : std::string()));

    // After unlocking, the skin stays.
    Progress farProg;
    fulfill(farProg, v, *lockedSkin);
    CHECK(effectiveAppearance(wish, v, &farProg).skin == lockedSkin->id);
    // Applying twice changes nothing further.
    CHECK(effectiveAppearance(strict, v, &fresh) == strict);
}

// ---------------------------------------------------------------------------
// Net (Protocol v15)
// ---------------------------------------------------------------------------

TEST_CASE("Profile net v15: appearance in Hello, LobbyState and AppearanceUpdate; truncated packets rejected") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;

    // Ids <-> numbers: every catalog item roundtrips identically; unknown numbers become default.
    for (const ProfileItemValues& p : v.progress.profileItems) {
        CAPTURE(p.id);
        Appearance a;
        if (p.kind == ProfileKind::Skin) a.skin = p.id;
        else if (p.kind == ProfileKind::Picture) a.picture = p.id;
        else if (p.kind == ProfileKind::Banner) a.banner = p.id;
        else if (p.slot == ProfileSlot::Head) a.head = p.id;
        else if (p.slot == ProfileSlot::Face) a.face = p.id;
        else a.back = p.id;
        const NetAppearance n = appearanceToNet(v, a, 17);
        CHECK(n.level == 17);
        CHECK(appearanceFromNet(v, n) == a);
    }
    NetAppearance junk;
    junk.skin = junk.head = junk.face = junk.back = junk.picture = junk.banner = 250;
    CHECK(appearanceFromNet(v, junk).empty());
    CHECK(appearanceToNet(v, Appearance{}, 300).level == 255);
    // A head accessory in the face slot does not pass.
    const ProfileItemValues* headItem = nullptr;
    for (const ProfileItemValues& p : v.progress.profileItems) {
        if (!headItem && p.kind == ProfileKind::Accessory && p.slot == ProfileSlot::Head) headItem = &p;
    }
    REQUIRE(headItem != nullptr);
    NetAppearance wrong;
    wrong.face = static_cast<std::uint8_t>(headItem->num);
    CHECK(appearanceFromNet(v, wrong).face.empty());

    const NetAppearance sample{12, 3, 4, 9, 11, 15, 7};

    // Hello with appearance block.
    PacketHello h;
    h.name = "Ammar";
    h.loadoutText = "primary=assault_rifle";
    h.ticket = std::string(64, 'a');
    h.hasAppearance = true;
    h.appearance = sample;
    const auto bh = packHello(h);
    PacketHello h2;
    REQUIRE(unpackHello(bh.data(), bh.size(), h2));
    CHECK(h2.hasAppearance);
    CHECK(h2.appearance == sample);
    CHECK(h2.ticket == h.ticket);
    // Truncated block (3 of 7 bytes): rejected.
    CHECK_FALSE(unpackHello(bh.data(), bh.size() - 4, h2));
    // Hello without block (as sent by an older client): readable so it gets the "Wrong game version" message.
    h.hasAppearance = false;
    const auto bhOld = packHello(h);
    CHECK(bhOld.size() + 7 == bh.size());
    REQUIRE(unpackHello(bhOld.data(), bhOld.size(), h2));
    CHECK_FALSE(h2.hasAppearance);
    CHECK(h2.appearance == NetAppearance{});

    // LobbyState with 10 players and all distinct values.
    PacketLobbyState lz;
    lz.roomCode = "ABCD";
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        LobbyPlayerInfo& s = lz.players[static_cast<std::size_t>(p)];
        s.occupied = true;
        s.name = "Player" + std::to_string(p);
        s.loadoutText = "primary=mp";
        const std::uint8_t b = static_cast<std::uint8_t>(10 * p);
        s.appearance = NetAppearance{static_cast<std::uint8_t>(b + 1), static_cast<std::uint8_t>(b + 2), static_cast<std::uint8_t>(b + 3),
                                     static_cast<std::uint8_t>(b + 4), static_cast<std::uint8_t>(b + 5), static_cast<std::uint8_t>(b + 6),
                                     static_cast<std::uint8_t>(b + 7)};
    }
    const auto bl = packLobbyState(lz);
    PacketLobbyState lz2;
    REQUIRE(unpackLobbyState(bl.data(), bl.size(), lz2));
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        CAPTURE(p);
        CHECK(lz2.players[static_cast<std::size_t>(p)].appearance == lz.players[static_cast<std::size_t>(p)].appearance);
        CHECK(lz2.players[static_cast<std::size_t>(p)].name == lz.players[static_cast<std::size_t>(p)].name);
    }
    CHECK(lz2.roomCode == "ABCD");
    // Every truncated length is rejected or read cleanly, never past the end.
    for (std::size_t n = 0; n + 1 < bl.size(); n += 7) {
        PacketLobbyState broken;
        (void)unpackLobbyState(bl.data(), n, broken);
    }
    CHECK_FALSE(unpackLobbyState(bl.data(), bl.size() / 2, lz2));

    // AppearanceUpdate.
    const auto bu = packAppearanceUpdate(sample);
    CHECK(bu.size() == 8); // packet kind + 7 bytes
    NetAppearance back;
    REQUIRE(unpackAppearanceUpdate(bu.data(), bu.size(), back));
    CHECK(back == sample);
    CHECK_FALSE(unpackAppearanceUpdate(bu.data(), bu.size() - 1, back));
}

// ---------------------------------------------------------------------------
// In real game tick
// ---------------------------------------------------------------------------

TEST_CASE("Profile in-game (Solo): each of the five bosses reports exactly one BossWin - VEX even without team bonus XP") {
    Values modified = *loadTestValues();
    modified.commanderVex.teamBonusXp = 0; // previously the only team event of VEX win depended on this XP
    const auto values = std::make_shared<const Values>(modified);
    Game game(openMap(), values, 33);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();

    Progress prog;
    const EnemyType bosses[] = {EnemyType::Juggernaut, EnemyType::Pyro, EnemyType::Phantom, EnemyType::Technician,
                                EnemyType::CommanderVex};
    for (const EnemyType type : bosses) {
        CAPTURE(static_cast<int>(type));
        game.testClearRegularWave();
        const int idx = game.spawnEnemy(type, {6.0f, 0.0f, 8.0f}, PI);
        REQUIRE(idx >= 0);
        const std::vector<ProgressEvent> events = killWithKnife(game, *values, idx);
        REQUIRE_FALSE(game.state().soldiers[static_cast<std::size_t>(idx)].alive);
        int wins = 0;
        for (const ProgressEvent& fe : events) {
            if (fe.kind != ProgressEvent::Kind::BossWin) continue;
            ++wins;
            CHECK(fe.enemy == type);
            CHECK(fe.xp == 0);
            CHECK(fe.player == 0); // solo: the one player
        }
        CHECK(wins == 1);
        for (const ProgressEvent& fe : events) recordProgressEvent(prog, *values, fe);
        CHECK(prog.stats.bossWins[static_cast<std::size_t>(type)] == 1);
    }
    // A normal enemy does not report a BossWin.
    game.testClearRegularWave();
    const int soldier = game.spawnEnemy(EnemyType::Soldier, {6.0f, 0.0f, 8.0f}, PI);
    REQUIRE(soldier >= 0);
    const std::vector<ProgressEvent> normal = killWithKnife(game, *values, soldier);
    REQUIRE_FALSE(game.state().soldiers[static_cast<std::size_t>(soldier)].alive);
    CHECK(countKind(normal, ProgressEvent::Kind::BossWin) == 0);
    CHECK(countKind(normal, ProgressEvent::Kind::Kill) == 1);
}

TEST_CASE("Profile in-game (Co-op): BossWin counts for everyone on the team, Kill only for the shooter") {
    const auto values = loadTestValues();
    Loadout lo;
    Game game(openMap(), values, 57, lo);
    game.enableCoop(true);
    REQUIRE(game.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(game.addCoopPlayer(1, "Freund", lo));
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();

    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = true;
    active[1] = true;
    std::array<Input, MAX_COOP_PLAYERS> inp{};
    // Boss stands directly in front of player 0 facing away.
    const Vec3 pos0 = game.stateForPlayer(0).player.pos;
    const int idx = game.spawnEnemy(EnemyType::Pyro, pos0 + Vec3{0.0f, 0.0f, 1.1f}, 0.0f);
    REQUIRE(idx >= 0);
    const std::size_t i = static_cast<std::size_t>(idx);

    // How the server records: each event for whoever it concerns (player < 0 = all).
    std::array<Progress, 2> prog;
    int wins = 0;
    auto step = [&] {
        game.stepCoop(inp, active);
        for (const ProgressEvent& fe : game.progressEvents()) {
            if (fe.kind == ProgressEvent::Kind::BossWin) {
                ++wins;
                CHECK(fe.player == -1);
                CHECK(fe.enemy == EnemyType::Pyro);
            }
            for (int p = 0; p < 2; ++p) {
                if (fe.player < 0 || fe.player == p) recordProgressEvent(prog[static_cast<std::size_t>(p)], *values, fe);
            }
        }
    };
    for (int attempt = 0; attempt < 6 && game.state().soldiers[i].alive; ++attempt) {
        game.mutableState().soldiers[i].health = 1.0f;
        const Vec3 a = game.stateForPlayer(0).player.pos;
        const Vec3 b = game.state().soldiers[i].figure.pos;
        inp[0] = {};
        inp[0].yaw = std::atan2(b.x - a.x, b.z - a.z);
        step();
        inp[0].buttons = BTN_KNIFE;
        step();
        inp[0].buttons = 0;
        for (int t = 0; t < seconds(values->knife.duration) + 3; ++t) step();
    }
    REQUIRE_FALSE(game.state().soldiers[i].alive);
    CHECK(wins == 1);
    const std::size_t pyro = static_cast<std::size_t>(EnemyType::Pyro);
    CHECK(prog[0].stats.bossWins[pyro] == 1);
    CHECK(prog[1].stats.bossWins[pyro] == 1); // also the teammate who did not shoot
    CHECK(prog[0].stats.kills == 1);
    CHECK(prog[1].stats.kills == 0);
}
