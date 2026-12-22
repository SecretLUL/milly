// Tests for streaks, medals, and kill feed (M5a, PLAN.md):
// For each streak and each medal, when it counts and when it does not, with XP from
// config/player.toml. Whether something is a medal is decided by the game core.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/net.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

const Vec3 CHEST{0.0f, 1.25f, 0.0f};
const Vec3 HEAD{0.0f, 1.66f, 0.0f};

// Real values, but dummies drop on the first hit and do not respawn.
template <typename Mutator>
std::shared_ptr<const Values> valuesWith(Mutator mutator) {
    Values v = *loadTestValues();
    v.soldier.count = 0;
    v.dummy.health = 1.0f;
    v.dummy.respawnDelay = 1000.0f;
    mutator(v);
    return std::make_shared<const Values>(v);
}
std::shared_ptr<const Values> fragile() {
    return valuesWith([](Values&) {});
}

// Dummies on an empty area; player stands at origin facing +Z.
Map dummyMap(const std::vector<Vec3>& positions) {
    Map map = buildEmptyMap();
    for (const Vec3& pos : positions) map.dummies.push_back({pos, PI, false});
    return map;
}

// Empty area in waves mode (for real enemies and barrels), without waves, player invulnerable.
std::unique_ptr<Game> wavesGame(std::shared_ptr<const Values> values, std::vector<Vec3> barrels = {}, Build build = {}) {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    m.barrels = std::move(barrels);
    auto game = std::make_unique<Game>(std::move(m), values, 7, build);
    game->stopWaves();
    game->setInvulnerable(true);
    return game;
}

// Enters ADS, aims at a point, and fires exactly one shot.
void shootAt(Game& game, Vec3 point, std::uint32_t extra = 0) {
    const AimAngles aim = aimAt(game, point);
    runTicks(game, BTN_AIM | extra, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE | extra, aim.yaw, aim.pitch});
}

// Events of one kind in the last tick, with their value (streak: kills, medal: which).
std::vector<int> valuesOf(const Game& game, EventKind kind) {
    std::vector<int> vals;
    for (const Event& e : game.events()) {
        if (e.kind == kind) vals.push_back(e.value);
    }
    return vals;
}

int medals(const Game& game, Medal m) {
    return game.state().hud.medals[static_cast<std::size_t>(m)];
}

// Exactly these medals (with these counts) were awarded, and no others.
void onlyThese(const Game& game, std::initializer_list<std::pair<Medal, int>> expected = {}) {
    for (int m = 0; m < MEDAL_COUNT; ++m) {
        int want = 0;
        for (const auto& [medal, count] : expected) {
            if (static_cast<int>(medal) == m) want = count;
        }
        CAPTURE(medalName(static_cast<Medal>(m)));
        CHECK(game.state().hud.medals[static_cast<std::size_t>(m)] == want);
    }
}

int bonusXp(const Game& game) {
    int xp = 0;
    for (const ProgressEvent& e : game.progressEvents()) {
        if (e.kind == ProgressEvent::Kind::Streak || e.kind == ProgressEvent::Kind::Medal) xp += e.xp;
    }
    return xp;
}

} // namespace

TEST_CASE("Streaks: Double, Triple, Quad Kill, Rampage, Unstoppable and Dominating with bonus XP") {
    const auto values = fragile();
    std::vector<Vec3> positions;
    for (int i = 0; i < 7; ++i) positions.push_back({-3.0f + static_cast<float>(i), 0.0f, 10.0f});
    Game game(dummyMap(positions), values, 1);
    const StreakValues& s = values->streaks;
    const int expectedXp[8] = {0, 0, s.xpDouble, s.xpTriple, s.xpQuad, s.xpRampage, s.xpUnstoppable, s.xpDominating};
    int sumBonus = 0;
    for (int i = 0; i < 7; ++i) {
        shootAt(game, positions[static_cast<std::size_t>(i)] + CHEST);
        const int kills = i + 1;
        CAPTURE(kills);
        REQUIRE(game.state().hud.kills == kills);
        CHECK(game.state().hud.streak == kills);
        const std::vector<int> streaks = valuesOf(game, EventKind::Streak);
        if (kills == 1) {
            CHECK(streaks.empty());
        } else {
            REQUIRE(streaks.size() == 1);
            CHECK(streaks[0] == kills);
            CHECK(bonusXp(game) == expectedXp[kills]);
            CHECK(s.xpFor(kills) == expectedXp[kills]);
            sumBonus += expectedXp[kills];
        }
    }
    CHECK(std::string(streakName(2)) == "Double Kill");
    CHECK(std::string(streakName(5)) == "Rampage");
    CHECK(std::string(streakName(6)) == "Unstoppable");
    CHECK(std::string(streakName(7)) == "Dominating");
    CHECK(game.state().hud.bestStreak == 7);
    // Total XP: seven kills plus streak bonus XP (no medal involved).
    CHECK(game.state().hud.xpTotal == 7 * values->soldier.xpKill + sumBonus);
    onlyThese(game);
}

TEST_CASE("Streaks: all 15 tier names, streakTier boundaries and configured XP curve") {
    const StreakValues& s = loadTestValues()->streaks;
    CHECK(s.window == doctest::Approx(2.5f));
    CHECK(StreakValues{}.window == doctest::Approx(2.5f));
    for (int k : {-5, 0, 1}) {
        CAPTURE(k);
        CHECK(streakTier(k) == 0);
        CHECK(std::string(streakName(k)).empty());
        CHECK(s.xpFor(k) == 0);
    }

    struct ExpectedTier {
        int kills;
        int tier;
        const char* name;
        int xp;
    };
    const ExpectedTier cases[] = {
        {2, 1, "Double Kill", 25},
        {3, 2, "Triple Kill", 50},
        {4, 3, "Quad Kill", 75},
        {5, 4, "Rampage", 100},
        {6, 5, "Unstoppable", 125},
        {7, 6, "Dominating", 150},
        {8, 7, "Mega Kill", 175},
        {9, 8, "Ultra Kill", 200},
        {10, 9, "Monster Kill", 250},
        {11, 10, "Ludicrous", 275},
        {12, 11, "Godlike", 300},
        {13, 12, "Beyond Godlike", 325},
        {14, 12, "Beyond Godlike", 325},
        {15, 13, "Extinction", 375},
        {16, 13, "Extinction", 375},
        {17, 13, "Extinction", 375},
        {18, 13, "Extinction", 375},
        {19, 13, "Extinction", 375},
        {20, 14, "Apocalypse", 450},
        {21, 14, "Apocalypse", 450},
        {22, 14, "Apocalypse", 450},
        {23, 14, "Apocalypse", 450},
        {24, 14, "Apocalypse", 450},
        {25, 15, "Ascended", 500},
        {26, 15, "Ascended", 500},
        {27, 15, "Ascended", 500},
        {28, 15, "Ascended", 500},
        {29, 15, "Ascended", 500},
        {30, 15, "Ascended", 500},
        {50, 15, "Ascended", 500},
    };
    for (const ExpectedTier& c : cases) {
        CAPTURE(c.kills);
        CHECK(streakTier(c.kills) == c.tier);
        CHECK(std::string(streakName(c.kills)) == c.name);
        CHECK(s.xpFor(c.kills) == c.xp);
    }
}

TEST_CASE("Streaks: full XP escalation across 2..26 kills in simulation") {
    const auto values = valuesWith([](Values& v) {
        WeaponValues& ar = v.baseWeapon(WeaponClass::AssaultRifle);
        ar.magazine = 64;
        ar.fireRate = 2400.0f;
        ar.adsTime = 0.05f;
        ar.adsSpread = 0.0f;
        ar.recoilUp = 0.0f;
        ar.recoilSide = 0.0f;
        ar.cameraKick = 0.0f;
        ar.recoilPattern = {{0.0f, 0.0f}};
    });
    constexpr int TOTAL_KILLS = 26;
    std::vector<Vec3> positions;
    positions.reserve(TOTAL_KILLS);
    for (int i = 0; i < TOTAL_KILLS; ++i) {
        const float angle = (2.0f * PI * static_cast<float>(i)) / static_cast<float>(TOTAL_KILLS);
        positions.push_back({std::sin(angle) * 10.0f, 0.0f, std::cos(angle) * 10.0f});
    }
    Game game(dummyMap(positions), values, 1);
    const AimAngles firstAim = aimAt(game, positions[0] + CHEST);
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, firstAim.yaw, firstAim.pitch);

    int sumBonus = 0;
    for (int i = 0; i < TOTAL_KILLS; ++i) {
        const AimAngles aim = aimAt(game, positions[static_cast<std::size_t>(i)] + CHEST);
        game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        const int kills = i + 1;
        CAPTURE(kills);
        REQUIRE(game.state().hud.kills == kills);
        CHECK(game.state().hud.streak == kills);
        const std::vector<int> streaks = valuesOf(game, EventKind::Streak);
        if (kills == 1) {
            CHECK(streaks.empty());
        } else {
            REQUIRE(streaks.size() == 1);
            CHECK(streaks[0] == kills);
            const int expected = values->streaks.xpFor(kills);
            CHECK(bonusXp(game) == expected);
            sumBonus += expected;
        }
        runTicks(game, BTN_AIM, 2, aim.yaw, aim.pitch);
    }
    CHECK(game.state().hud.bestStreak == TOTAL_KILLS);
    CHECK(game.state().hud.xpTotal == TOTAL_KILLS * values->soldier.xpKill + sumBonus);
    onlyThese(game);
}

TEST_CASE("Streaks: backward-compatible TOML loading when optional keys are omitted") {
    const std::string basePlayer = readConfigFile("player.toml");
    const std::string weapons = readConfigFile("weapons.toml");
    const std::string enemies = readConfigFile("enemies.toml");
    const std::string attachments = readConfigFile("attachments.toml");
    const std::string waves = readConfigFile("waves.toml");

    const std::size_t sectionPos = basePlayer.find("[streaks]");
    REQUIRE(sectionPos != std::string::npos);
    const std::size_t nextSectionPos = basePlayer.find("\n[", sectionPos + 1);
    REQUIRE(nextSectionPos != std::string::npos);

    auto replaceStreaksSection = [&](const std::string& replacement) {
        return basePlayer.substr(0, sectionPos) + replacement + basePlayer.substr(nextSectionPos);
    };

    // Legacy config with only window + xp_double..xp_unstoppable (old value 25).
    {
        const std::string legacyPlayer = replaceStreaksSection(
            "[streaks]\n"
            "window = 3.0\n"
            "xp_double = 25\n"
            "xp_triple = 50\n"
            "xp_quad = 75\n"
            "xp_rampage = 100\n"
            "xp_unstoppable = 25\n");
        std::string err;
        const auto loaded = loadValuesFromText(legacyPlayer, weapons, enemies, attachments, &err, &waves);
        CAPTURE(err);
        REQUIRE(loaded.has_value());
        CHECK(err.empty());
        const StreakValues& s = loaded->streaks;
        CHECK(s.window == doctest::Approx(3.0f));
        CHECK(s.xpDouble == 25);
        CHECK(s.xpTriple == 50);
        CHECK(s.xpQuad == 75);
        CHECK(s.xpRampage == 100);
        CHECK(s.xpUnstoppable == 25);
        CHECK(s.xpDominating == 150);
        CHECK(s.xpMegaKill == 175);
        CHECK(s.xpUltraKill == 200);
        CHECK(s.xpMonsterKill == 250);
        CHECK(s.xpLudicrous == 275);
        CHECK(s.xpGodlike == 300);
        CHECK(s.xpBeyondGodlike == 325);
        CHECK(s.xpExtinction == 375);
        CHECK(s.xpApocalypse == 450);
        CHECK(s.xpAscended == 500);
        CHECK(s.xpFor(6) == 25);
        CHECK(s.xpFor(7) == 150);
        CHECK(s.xpFor(25) == 500);
    }

    // Minimal config omitting xp_unstoppable as well uses default 125.
    {
        const std::string minimalPlayer = replaceStreaksSection(
            "[streaks]\n"
            "window = 3.0\n"
            "xp_double = 25\n"
            "xp_triple = 50\n"
            "xp_quad = 75\n"
            "xp_rampage = 100\n");
        std::string err;
        const auto loaded = loadValuesFromText(minimalPlayer, weapons, enemies, attachments, &err, &waves);
        CAPTURE(err);
        REQUIRE(loaded.has_value());
        CHECK(loaded->streaks.xpUnstoppable == 125);
        CHECK(loaded->streaks.xpAscended == 500);
    }
}

TEST_CASE("Streaks: hud.awards stays capped at 24 during 30+ rapid kills without evicting active medals") {
    const auto values = valuesWith([](Values& v) {
        WeaponValues& ar = v.baseWeapon(WeaponClass::AssaultRifle);
        ar.magazine = 64;
        ar.fireRate = 2400.0f;
        ar.adsTime = 0.05f;
        ar.adsSpread = 0.0f;
        ar.recoilUp = 0.0f;
        ar.recoilSide = 0.0f;
        ar.cameraKick = 0.0f;
        ar.recoilPattern = {{0.0f, 0.0f}};
        v.medals.longshotMinDist = 15.0f;
    });

    constexpr int MEDAL_KILLS = 3;
    constexpr int RAPID_KILLS = 30;
    constexpr int TOTAL_KILLS = MEDAL_KILLS + RAPID_KILLS;
    std::vector<Vec3> positions;
    positions.reserve(TOTAL_KILLS);
    // First 3 dummies at 20 m (>= longshotMinDist = 15 m) award 3 Longshot medals.
    for (int i = 0; i < MEDAL_KILLS; ++i) {
        const float angle = 0.15f * static_cast<float>(i);
        positions.push_back({std::sin(angle) * 20.0f, 0.0f, std::cos(angle) * 20.0f});
    }
    // Next 30 dummies at 10 m (< 15 m) generate 30 additional streak popups without extra medals.
    for (int i = 0; i < RAPID_KILLS; ++i) {
        const float angle = 0.50f + (5.5f * static_cast<float>(i)) / static_cast<float>(RAPID_KILLS);
        positions.push_back({std::sin(angle) * 10.0f, 0.0f, std::cos(angle) * 10.0f});
    }

    Game game(dummyMap(positions), values, 1);
    const AimAngles firstAim = aimAt(game, positions[0] + CHEST);
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, firstAim.yaw, firstAim.pitch);

    for (int i = 0; i < TOTAL_KILLS; ++i) {
        const AimAngles aim = aimAt(game, positions[static_cast<std::size_t>(i)] + CHEST);
        game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        CAPTURE(i);
        REQUIRE(game.state().hud.kills == i + 1);
        CHECK(game.state().hud.awards.size() <= 24);
        runTicks(game, BTN_AIM, 2, aim.yaw, aim.pitch);
    }

    const HudState& hud = game.state().hud;
    REQUIRE(hud.kills == TOTAL_KILLS);
    CHECK(hud.streak == TOTAL_KILLS);
    CHECK(hud.awards.size() == 24);

    int medalPopups = 0;
    int streakPopups = 0;
    int minStreakKills = 999;
    int maxStreakKills = 0;
    for (const AwardPopup& aw : hud.awards) {
        if (aw.streak) {
            ++streakPopups;
            minStreakKills = std::min(minStreakKills, aw.kills);
            maxStreakKills = std::max(maxStreakKills, aw.kills);
        } else {
            ++medalPopups;
            CHECK(aw.medal == Medal::Longshot);
        }
    }
    CHECK(medalPopups == MEDAL_KILLS);
    CHECK(streakPopups == 24 - MEDAL_KILLS);
    CHECK(minStreakKills == 13);
    CHECK(maxStreakKills == TOTAL_KILLS);
    REQUIRE_FALSE(hud.awards.empty());
    CHECK(hud.awards.back().streak);
    CHECK(hud.awards.back().kills == TOTAL_KILLS);
    CHECK(hud.awards.back().xp == values->streaks.xpFor(TOTAL_KILLS));
    onlyThese(game, {{Medal::Longshot, MEDAL_KILLS}});
}

TEST_CASE("Streaks: more than 2.5 s between two kills ends the streak, just under does not") {
    const auto values = fragile();
    CHECK(values->streaks.window == doctest::Approx(2.5f));
    const std::vector<Vec3> positions = {{-1.0f, 0.0f, 10.0f}, {0.0f, 0.0f, 10.0f}, {1.0f, 0.0f, 10.0f}};
    Game game(dummyMap(positions), values, 1);
    shootAt(game, positions[0] + CHEST);
    REQUIRE(game.state().hud.kills == 1);
    // Wait 2.65 s (> 2.5 s window): streak is over.
    runTicks(game, 0, seconds(2.65f));
    CHECK(game.state().hud.streak == 0);
    shootAt(game, positions[1] + CHEST);
    REQUIRE(game.state().hud.kills == 2);
    CHECK(valuesOf(game, EventKind::Streak).empty());
    CHECK(game.state().hud.streak == 1);
    // Wait 1.8 s plus aiming (~0.3 s) stays under 2.5 s: Double Kill.
    runTicks(game, 0, seconds(1.8f));
    shootAt(game, positions[2] + CHEST);
    REQUIRE(game.state().hud.kills == 3);
    CHECK(valuesOf(game, EventKind::Streak) == std::vector<int>{2});
}

TEST_CASE("Kill feed: weapon, enemy and headshot included, max five lines, 5 s each") {
    const auto values = fragile();
    std::vector<Vec3> positions;
    for (int i = 0; i < 6; ++i) positions.push_back({-2.5f + static_cast<float>(i), 0.0f, 10.0f});
    Game game(dummyMap(positions), values, 1);
    shootAt(game, positions[0] + HEAD);
    REQUIRE(game.state().hud.killFeed.size() == 1);
    const KillFeedEntry& k = game.state().hud.killFeed[0];
    CHECK(k.source == KillSource::Weapon);
    CHECK(k.weapon == static_cast<int>(WeaponClass::AssaultRifle));
    CHECK(k.enemy == EnemyType::Soldier);
    CHECK(k.dummy);
    CHECK(k.headshot);
    CHECK_FALSE(k.wallbang);
    for (int i = 1; i < 6; ++i) shootAt(game, positions[static_cast<std::size_t>(i)] + CHEST);
    REQUIRE(game.state().hud.kills == 6);
    CHECK(game.state().hud.killFeed.size() == 5);
    CHECK_FALSE(game.state().hud.killFeed.back().headshot);
    runTicks(game, 0, seconds(5.1f));
    CHECK(game.state().hud.killFeed.empty());
    onlyThese(game); // one headshot alone is not Headhunter yet
}

TEST_CASE("Kill event: reports whether it was a headshot (M5a, step 6: kick and own sound)") {
    const auto values = fragile();
    const std::vector<Vec3> positions = {{-1.0f, 0.0f, 10.0f}, {1.0f, 0.0f, 10.0f}};
    Game game(dummyMap(positions), values, 1);
    shootAt(game, positions[0] + HEAD);
    CHECK(valuesOf(game, EventKind::Kill) == std::vector<int>{1});
    shootAt(game, positions[1] + CHEST);
    CHECK(valuesOf(game, EventKind::Kill) == std::vector<int>{0});
    CHECK(game.state().hud.kills == 2);
}

TEST_CASE("Medal Headhunter: three headshot kills in a row, a body kill in between resets") {
    const auto values = fragile();
    std::vector<Vec3> positions;
    for (int i = 0; i < 7; ++i) positions.push_back({-3.0f + static_cast<float>(i), 0.0f, 10.0f});
    Game game(dummyMap(positions), values, 1);
    const Vec3 spot[7] = {HEAD, HEAD, HEAD, CHEST, HEAD, HEAD, HEAD};
    const int expected[7] = {0, 0, 1, 1, 1, 1, 2};
    for (int i = 0; i < 7; ++i) {
        shootAt(game, positions[static_cast<std::size_t>(i)] + spot[i]);
        CAPTURE(i);
        REQUIRE(game.state().hud.kills == i + 1);
        CHECK(medals(game, Medal::Headhunter) == expected[i]);
    }
    CHECK(game.state().hud.headshots == 6);
    onlyThese(game, {{Medal::Headhunter, 2}});
}

TEST_CASE("Medal Longshot: kill from at least 50 m, from 30 m does not count") {
    // In the shooting range, dummies stand at 30 and 60 m (empty area is too small).
    const auto values = fragile();
    const Map stand = buildShootingRange();
    const Vec3 dummy30 = stand.dummies[range::DUMMY_30M].pos;
    const Vec3 dummy60 = stand.dummies[range::DUMMY_60M].pos;

    Game close(stand, values, 1);
    REQUIRE(length(dummy30 - close.state().player.pos) < values->medals.longshotMinDist);
    shootAt(close, dummy30 + CHEST);
    REQUIRE(close.state().hud.kills == 1);
    onlyThese(close);

    Game farGame(stand, values, 1);
    REQUIRE(length(dummy60 - farGame.state().player.pos) >= values->medals.longshotMinDist);
    shootAt(farGame, dummy60 + CHEST);
    REQUIRE(farGame.state().hud.kills == 1);
    CHECK(medals(farGame, Medal::Longshot) == 1);
    CHECK(valuesOf(farGame, EventKind::Medal) == std::vector<int>{static_cast<int>(Medal::Longshot)});
    CHECK(bonusXp(farGame) == values->medals.xpFor(Medal::Longshot));
    onlyThese(farGame, {{Medal::Longshot, 1}});
}

TEST_CASE("Medal Wallbang: kill through a penetrated wall, without wall does not count") {
    const auto values = fragile();
    Build ap;
    const AttachmentValues* part = findAttachment(*values, "armor_piercing", WeaponClass::AssaultRifle);
    REQUIRE(part != nullptr);
    ap.in(part->slot) = "armor_piercing";
    const Vec3 dummy{0.0f, 0.0f, 12.0f};

    Map withWall = dummyMap({dummy});
    withWall.blocks.push_back(wall({0.0f, 1.5f, 10.0f}, {4.0f, 3.0f, range::THIN_WALL}));
    Game through(withWall, values, 1, ap);
    shootAt(through, dummy + CHEST);
    REQUIRE(through.state().hud.kills == 1);
    CHECK(through.state().hud.killFeed.back().wallbang);
    onlyThese(through, {{Medal::Wallbang, 1}});

    Game clear(dummyMap({dummy}), values, 1, ap);
    shootAt(clear, dummy + CHEST);
    REQUIRE(clear.state().hud.kills == 1);
    onlyThese(clear);
}

TEST_CASE("Medal Collateral: one shotgun blast, two kills; one kill alone does not count") {
    const auto values = valuesWith([](Values& v) { v.baseWeapon(WeaponClass::Shotgun).pelletSpread = 6.0f; });
    Loadout shotgun;
    shotgun.primary = WeaponClass::Shotgun;
    // Two dummies shoulder to shoulder, aimed right between them.
    const std::vector<Vec3> two = {{-0.3f, 0.0f, 4.0f}, {0.3f, 0.0f, 4.0f}};
    Game game(dummyMap(two), values, 3, shotgun);
    shootAt(game, Vec3{0.0f, 0.0f, 4.0f} + CHEST);
    REQUIRE(game.state().weapon.shotNumber == 1);
    MESSAGE("Kills with one shot: " << game.state().hud.kills);
    CHECK(game.state().hud.kills == 2);
    // The two kills in the same shot are also a Double Kill.
    CHECK(valuesOf(game, EventKind::Streak) == std::vector<int>{2});
    onlyThese(game, {{Medal::Collateral, 1}});

    Game alone(dummyMap({{0.0f, 0.0f, 4.0f}}), values, 3, shotgun);
    shootAt(alone, Vec3{0.0f, 0.0f, 4.0f} + CHEST);
    REQUIRE(alone.state().hud.kills == 1);
    onlyThese(alone);
}

TEST_CASE("Medal Silent: knife from behind, undetected; from front does not count") {
    const auto values = loadTestValues();
    {
        auto game = wavesGame(values);
        const int e = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.5f}, 0.0f); // facing away
        runTicks(*game, 0, 2);
        REQUIRE_FALSE(game->enemyInCombat(e));
        runTicks(*game, BTN_KNIFE, 1);
        runTicks(*game, 0, seconds(values->knife.duration) + 2);
        REQUIRE_FALSE(game->state().soldiers[static_cast<std::size_t>(e)].alive);
        CHECK(game->state().hud.killFeed.back().source == KillSource::Knife);
        onlyThese(*game, {{Medal::Silent, 1}});
    }
    {
        auto game = wavesGame(values);
        const int e = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 1.5f}, PI); // facing player
        runTicks(*game, 0, 2);
        runTicks(*game, BTN_KNIFE, 1);
        runTicks(*game, 0, seconds(values->knife.duration) + 2);
        REQUIRE_FALSE(game->state().soldiers[static_cast<std::size_t>(e)].alive); // 150 damage > 100
        onlyThese(*game);
    }
    {
        // Enemy already spotted the player (in combat); then player goes behind them.
        auto game = wavesGame(values);
        const int e = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 5.0f}, PI); // facing player
        for (int t = 0; t < seconds(6.0f) && !game->enemyInCombat(e); ++t) game->step({0, 0.0f, 0.0f});
        REQUIRE(game->enemyInCombat(e));
        const Vec3 enemy = game->state().soldiers[static_cast<std::size_t>(e)].figure.pos;
        game->teleportPlayer(enemy + Vec3{0.0f, 0.0f, 1.4f}, PI);
        runTicks(*game, BTN_KNIFE, 1, PI);
        runTicks(*game, 0, seconds(values->knife.duration) + 2, PI);
        REQUIRE_FALSE(game->state().soldiers[static_cast<std::size_t>(e)].alive);
        onlyThese(*game); // in combat there is no "Silent", even from behind
    }
}

TEST_CASE("Medal Fireworks: one barrel, two kills; a barrel with only one kill does not count") {
    const auto values = valuesWith([](Values& v) { v.barrel.health = 1.0f; });
    {
        auto game = wavesGame(values, {{0.0f, 0.0f, 12.0f}});
        const int a = game->spawnEnemy(EnemyType::Soldier, {-1.2f, 0.0f, 12.5f}, 0.0f);
        const int b = game->spawnEnemy(EnemyType::Soldier, {1.2f, 0.0f, 12.5f}, 0.0f);
        shootAt(*game, {0.0f, 0.45f, 12.0f});
        runTicks(*game, 0, 3);
        REQUIRE_FALSE(game->state().barrels[0].standing);
        CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(a)].alive);
        CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(b)].alive);
        CHECK(game->state().hud.killFeed.back().source == KillSource::Barrel);
        onlyThese(*game, {{Medal::Fireworks, 1}});
    }
    {
        auto game = wavesGame(values, {{0.0f, 0.0f, 12.0f}});
        const int a = game->spawnEnemy(EnemyType::Soldier, {-1.2f, 0.0f, 12.5f}, 0.0f);
        shootAt(*game, {0.0f, 0.45f, 12.0f});
        runTicks(*game, 0, 3);
        REQUIRE_FALSE(game->state().barrels[0].standing);
        REQUIRE_FALSE(game->state().soldiers[static_cast<std::size_t>(a)].alive);
        onlyThese(*game);
    }
}

TEST_CASE("Medal DirectHit: one frag grenade, multiple kills; with only one kill does not count") {
    const auto values = loadTestValues();
    // Throws a grenade (held 1 s) and waits for explosion.
    auto throwGrenade = [&](Game& game) {
        const float pitch = -0.05f;
        runTicks(game, BTN_GRENADE, seconds(1.0f), 0.0f, pitch);
        int explosions = 0;
        for (int t = 0; t < seconds(values->handGrenade.fuse) && explosions == 0; ++t) {
            game.step({0, 0.0f, pitch});
            explosions += countEvents(game, EventKind::Explosion);
        }
        return explosions;
    };
    {
        auto game = wavesGame(values);
        game->spawnEnemy(EnemyType::Soldier, {0.4f, 0.0f, 12.4f}, 0.0f);
        game->spawnEnemy(EnemyType::Soldier, {-0.4f, 0.0f, 12.9f}, 0.0f);
        game->spawnEnemy(EnemyType::Soldier, {0.6f, 0.0f, 12.7f}, 0.0f);
        REQUIRE(throwGrenade(*game) == 1);
        REQUIRE(game->state().hud.kills >= 2);
        CHECK(game->state().hud.killFeed.back().source == KillSource::Grenade);
        onlyThese(*game, {{Medal::DirectHit, 1}});
    }
    {
        // Only one enemy near where the grenade lands (about 12.8 m in front of the player).
        auto game = wavesGame(values);
        game->spawnEnemy(EnemyType::Soldier, {0.6f, 0.0f, 12.0f}, 0.0f);
        REQUIRE(throwGrenade(*game) == 1);
        REQUIRE(game->state().hud.kills == 1);
        onlyThese(*game);
    }
}

TEST_CASE("Medal Close Call: kill with less than 20 health") {
    const auto values = fragile();
    const Vec3 dummy{0.0f, 0.0f, 10.0f};
    Game healthy(dummyMap({dummy}), values, 1);
    shootAt(healthy, dummy + CHEST);
    REQUIRE(healthy.state().hud.kills == 1);
    onlyThese(healthy);

    Game closeCall(dummyMap({dummy}), values, 1);
    // Down to 15 health (health is configured in config/player.toml).
    closeCall.damagePlayer(closeCall.state().player.armor + closeCall.state().player.healthMax - 15.0f,
                           {0.0f, 0.0f, -5.0f});
    REQUIRE(closeCall.state().player.health < values->medals.closeCallMaxHp);
    REQUIRE_FALSE(closeCall.state().player.dead);
    shootAt(closeCall, dummy + CHEST);
    REQUIRE(closeCall.state().hud.kills == 1);
    onlyThese(closeCall, {{Medal::CloseCall, 1}});
}

TEST_CASE("Medal On the Move: kill while jumping and while sliding; standing does not count") {
    const auto values = fragile();
    {
        const Vec3 dummy{0.0f, 0.0f, 6.0f};
        Game game(dummyMap({dummy}), values, 1);
        const AimAngles aim = aimAt(game, dummy + CHEST);
        runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
        runTicks(game, BTN_AIM | BTN_JUMP, 1, aim.yaw, aim.pitch);
        runTicks(game, BTN_AIM, 8, aim.yaw, aim.pitch);
        REQUIRE_FALSE(game.state().player.onGround);
        const AimAngles inAir = aimAt(game, dummy + CHEST);
        game.step({BTN_AIM | BTN_FIRE, inAir.yaw, inAir.pitch});
        REQUIRE(game.state().hud.kills == 1);
        onlyThese(game, {{Medal::OnTheMove, 1}});
    }
    {
        // Sprint run-up, then crouch: player slides and fires from the hip.
        const Vec3 dummy{0.0f, 0.0f, 16.0f};
        Game game(dummyMap({dummy}), values, 1);
        runTicks(game, BTN_FORWARD | BTN_SPRINT, seconds(1.0f));
        runTicks(game, BTN_FORWARD | BTN_SPRINT | BTN_CROUCH, 2);
        REQUIRE(game.state().player.sliding);
        int shots = 0;
        while (game.state().player.sliding && game.state().hud.kills == 0 && shots < 30) {
            const AimAngles aim = aimAt(game, dummy + CHEST);
            game.step({BTN_CROUCH | BTN_FIRE, aim.yaw, aim.pitch});
            ++shots;
        }
        REQUIRE(game.state().hud.kills == 1);
        onlyThese(game, {{Medal::OnTheMove, 1}});
    }
}

TEST_CASE("Medal Can Opener: Armored enemy via headshot once helmet is gone") {
    const auto values = valuesWith([](Values& v) { v.armored.health = 1.0f; });
    auto game = wavesGame(values);
    const int e = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 12.0f}, 0.0f);
    const SoldierState& es = game->state().soldiers[static_cast<std::size_t>(e)];
    int shots = 0;
    while (es.alive && shots < 15) {
        const FigurePose pose = computePose(es.figure);
        const Vec3 head = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
        shootAt(*game, head);
        ++shots;
    }
    REQUIRE_FALSE(es.alive);
    CHECK(game->state().hud.headshots == 1);
    onlyThese(*game, {{Medal::CanOpener, 1}});
}

TEST_CASE("Medal Can Opener does not count: Armored via body shot, Soldier via headshot") {
    const auto values = valuesWith([](Values& v) {
        v.armored.health = 1.0f;
        v.soldier.health = 1.0f;
    });
    {
        auto game = wavesGame(values);
        const int e = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 12.0f}, 0.0f);
        shootAt(*game, game->state().soldiers[static_cast<std::size_t>(e)].figure.pos + CHEST);
        REQUIRE_FALSE(game->state().soldiers[static_cast<std::size_t>(e)].alive);
        onlyThese(*game);
    }
    {
        auto game = wavesGame(values);
        const int e = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 12.0f}, 0.0f);
        const SoldierState& es = game->state().soldiers[static_cast<std::size_t>(e)];
        const FigurePose pose = computePose(es.figure);
        shootAt(*game, transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f}));
        REQUIRE_FALSE(es.alive);
        CHECK(game->state().hud.headshots == 1);
        onlyThese(*game);
    }
}

TEST_CASE("Progress: streaks and medals grant player XP (not weapon XP) and are counted") {
    const auto values = fragile();
    Progress p;
    ProgressEvent streak;
    streak.kind = ProgressEvent::Kind::Streak;
    streak.streak = 3;
    streak.xp = 100;
    ProgressEvent medal;
    medal.kind = ProgressEvent::Kind::Medal;
    medal.medal = Medal::Wallbang;
    medal.xp = 75;
    recordProgressEvent(p, *values, streak);
    recordProgressEvent(p, *values, medal);
    recordProgressEvent(p, *values, medal);
    CHECK(p.playerXp == 250);
    for (int k = 0; k < WEAPON_COUNT; ++k) CHECK(p.weapons[static_cast<std::size_t>(k)].xp == 0);
    CHECK(p.stats.bestStreak == 3);
    CHECK(p.stats.medals[static_cast<std::size_t>(Medal::Wallbang)] == 2);

    // Both are in the save text and restored after loading.
    Progress loaded;
    std::string error;
    REQUIRE(progressFromText(toText(p), &loaded, &error));
    CHECK(loaded.stats.bestStreak == 3);
    CHECK(loaded.stats.medals[static_cast<std::size_t>(Medal::Wallbang)] == 2);
    CHECK(loaded.stats.medals[static_cast<std::size_t>(Medal::Collateral)] == 0);
    for (int m = 0; m < MEDAL_COUNT; ++m) CHECK(std::string(medalName(static_cast<Medal>(m))) != "?");
}

TEST_CASE("Round counters (M5d, step 16): shots, hits, longest hit and damage tracked in game core") {
    const auto values = valuesWith([](Values& v) { v.soldier.health = 1000.0f; });
    auto game = wavesGame(values);
    const HudState& h = game->state().hud;
    const std::size_t rifle = static_cast<std::size_t>(WeaponClass::AssaultRifle);
    CHECK(h.weapons[rifle].shots == 0);
    CHECK(h.longestHit == doctest::Approx(0.0f));
    CHECK(h.damageSum == doctest::Approx(0.0f));

    // A missed shot: counts as a shot, not a hit.
    shootAt(*game, Vec3{8.0f, 6.0f, 20.0f});
    CHECK(h.weapons[rifle].shots == 1);
    CHECK(h.weapons[rifle].hits == 0);
    CHECK(h.longestHit == doctest::Approx(0.0f));

    // An enemy at 20 m: hit counts, distance and damage are recorded.
    const int nearIdx = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 20.0f}, PI);
    REQUIRE(nearIdx >= 0);
    const float before = game->state().soldiers[static_cast<std::size_t>(nearIdx)].health;
    shootAt(*game, Vec3{0.0f, 0.0f, 20.0f} + CHEST);
    CHECK(h.weapons[rifle].shots == 2);
    CHECK(h.weapons[rifle].hits == 1);
    CHECK(h.longestHit == doctest::Approx(20.0f).epsilon(0.08));
    const float loss = before - game->state().soldiers[static_cast<std::size_t>(nearIdx)].health;
    CHECK(loss > 0.0f);
    CHECK(h.damageSum == doctest::Approx(loss));
    // Other weapons stay at 0, and the round total (accuracy) matches the weapon.
    CHECK(h.weapons[static_cast<std::size_t>(WeaponClass::Pistol)].shots == 0);
    CHECK(game->state().waves.shots == 2);
    CHECK(game->state().waves.hits == 1);

    // A closer hit does not lower the longest hit.
    const int veryNear = game->spawnEnemy(EnemyType::Soldier, {3.0f, 0.0f, 8.0f}, PI);
    REQUIRE(veryNear >= 0);
    shootAt(*game, Vec3{3.0f, 0.0f, 8.0f} + CHEST);
    CHECK(h.weapons[rifle].hits == 2);
    CHECK(h.longestHit == doctest::Approx(20.0f).epsilon(0.08));
    CHECK(h.damageSum > loss);

    // Training dummies count toward neither longest hit nor damage.
    const std::vector<Vec3> positions = {{0.0f, 0.0f, 30.0f}};
    Game stand(dummyMap(positions), fragile(), 1);
    shootAt(stand, positions[0] + CHEST);
    CHECK(stand.state().hud.kills == 1);
    CHECK(stand.state().hud.longestHit == doctest::Approx(0.0f));
    CHECK(stand.state().hud.damageSum == doctest::Approx(0.0f));
}

TEST_CASE("Gate announcement (M5d, step 16.2): direction of a gate and its name") {
    // North is -Z, East +X (like the gates of the industrial map).
    CHECK(cardinalDirection({23.0f, 0.0f, -50.0f}) == 0);
    CHECK(cardinalDirection({65.0f, 0.0f, 19.0f}) == 1);
    CHECK(cardinalDirection({-5.0f, 0.0f, 50.0f}) == 2);
    CHECK(cardinalDirection({-65.0f, 0.0f, 6.0f}) == 3);
    CHECK(std::string(gateName(0)) == "North Gate");
    CHECK(std::string(gateName(1)) == "East Gate");
    CHECK(std::string(gateName(2)) == "South Gate");
    CHECK(std::string(gateName(3)) == "West Gate");
    CHECK(std::string(gateName(-1)).empty());
    // The four entrances of the industrial map lie in four different directions.
    const Map industrial = buildIndustrialMap();
    REQUIRE(industrial.entrances.size() == 4);
    int mask = 0;
    for (const Vec3& gate : industrial.entrances) mask |= 1 << cardinalDirection(gate);
    CHECK(mask == 15);
}

TEST_CASE("Co-op round awards at round end: 2-4 deterministic title cards from real stats") {
    // 3 co-op players with clear strengths -> 4 different awards, fairly distributed across the team.
    std::vector<RoundAwardPlayer> team = {
        {"Ammar (Du)", 119, 34, 3, 6, 2, 11, 8, 13480, 420, 7},
        {"Lukas", 96, 41, 1, 14, 4, 5, 6, 11920, 610, 7},
        {"Mila", 88, 22, 2, 9, 1, 16, 12, 10840, 290, 7},
    };
    const auto cardsA = computeRoundAwards(team, true, 4);
    const auto cardsB = computeRoundAwards(team, true, 4);
    REQUIRE(cardsA.size() == 4);
    REQUIRE(cardsA.size() == cardsB.size());
    for (std::size_t i = 0; i < cardsA.size(); ++i) {
        CHECK(cardsA[i].kind == cardsB[i].kind);
        CHECK(cardsA[i].playerName == cardsB[i].playerName);
        CHECK(cardsA[i].value == cardsB[i].value);
        CHECK(cardsA[i].secondaryValue == cardsB[i].secondaryValue);
    }

    // Medic = Ammar (3 revives), TeamPlayer = Lukas (14 assists, 4 savior kills),
    // Demolitionist = Mila (16 explosion kills), Headhunter = Lukas (41 headshots) or Specialist/Unbreakable.
    auto findKind = [&](RoundAwardKind kind) -> const RoundAward* {
        for (const auto& a : cardsA) {
            if (a.kind == kind) return &a;
        }
        return nullptr;
    };
    const auto* medic = findKind(RoundAwardKind::Medic);
    REQUIRE(medic != nullptr);
    CHECK(medic->playerName == "Ammar (Du)");
    CHECK(medic->value == 3);

    const auto* teamplayer = findKind(RoundAwardKind::TeamPlayer);
    REQUIRE(teamplayer != nullptr);
    CHECK(teamplayer->playerName == "Lukas");
    CHECK(teamplayer->value == 14);
    CHECK(teamplayer->secondaryValue == 4);

    // All 3 players are represented in the 4 cards (fair distribution).
    bool hasAmmar = false, hasLukas = false, hasMila = false;
    for (const auto& a : cardsA) {
        hasAmmar = hasAmmar || a.playerName == "Ammar (Du)";
        hasLukas = hasLukas || a.playerName == "Lukas";
        hasMila = hasMila || a.playerName == "Mila";
    }
    CHECK(hasAmmar);
    CHECK(hasLukas);
    CHECK(hasMila);

    // AFK player (0 kills) must not win "Unbreakable".
    std::vector<RoundAwardPlayer> withAfk = {
        {"Aktiv", 45, 5, 0, 0, 0, 0, 0, 4200, 180, 4},
        {"Afk", 0, 0, 0, 0, 0, 0, 0, 0, 0, 4},
    };
    const auto cardsAfk = computeRoundAwards(withAfk, true, 4);
    REQUIRE(cardsAfk.size() >= 2);
    for (const auto& a : cardsAfk) {
        if (a.kind == RoundAwardKind::Unbreakable) {
            CHECK(a.playerName == "Aktiv");
            CHECK(a.value == 180);
        }
    }

    // In solo, no co-op titles (Medic/TeamPlayer) are awarded, but 2-4 meaningful solo cards.
    std::vector<RoundAwardPlayer> solo = {
        {"Ammar", 80, 28, 0, 0, 0, 9, 6, 9500, 240, 6},
    };
    const auto cardsSolo = computeRoundAwards(solo, false, 4);
    CHECK(cardsSolo.size() >= 2);
    CHECK(cardsSolo.size() <= 4);
    for (const auto& a : cardsSolo) {
        CHECK(a.kind != RoundAwardKind::Medic);
        CHECK(a.kind != RoundAwardKind::TeamPlayer);
    }
}

TEST_CASE("Medals: all 45 medals have name, id, tier and XP in player.toml") {
    const Values& v = *loadTestValues();
    std::set<std::string> ids;
    for (int i = 0; i < MEDAL_COUNT; ++i) {
        const Medal m = static_cast<Medal>(i);
        CAPTURE(i);
        CHECK(std::string(medalName(m)) != "?");
        const std::string id = medalId(m);
        CHECK(id != "?");
        CHECK(ids.insert(id).second);
        CHECK(v.medals.xpFor(m) > 0);
        const MedalTier tier = medalTier(m);
        CHECK((tier == MedalTier::Bronze || tier == MedalTier::Silver || tier == MedalTier::Gold));
    }
}

TEST_CASE("Medals (2026-11-30 expansion): Last Bullet, One-Shot Wonder and Death from Above") {
    const auto values = valuesWith([](Values& v) {
        v.assaultRifle.damage = 120.0f;
        v.assaultRifle.magazine = 3;
        v.soldier.health = 100.0f;
    });
    // Elevated platform for the player (+4 m above the enemy at y = 0)
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    m.playerSpawn = {0.0f, 4.0f, 0.0f};
    m.blocks.push_back(wall({0.0f, 3.8f, 0.0f}, {4.0f, 0.4f, 4.0f}));
    Game game(std::move(m), values, 7);
    game.stopWaves();
    game.setInvulnerable(true);
    game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 10.0f}, 0.0f);
    // Two shots into the air, then last shot (3rd bullet) kills full-health soldier from > 3 m height
    game.step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(game, 0, 10);
    game.step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(game, 0, 10);
    CHECK(game.state().weapon.ammo == 1);
    shootAt(game, Vec3{0.0f, 0.0f, 10.0f} + CHEST);
    CHECK(medals(game, Medal::LastRound) == 1);
    CHECK(medals(game, Medal::OneShot) == 1);
    CHECK(medals(game, Medal::DeathFromAbove) == 1);
}

TEST_CASE("Medals (2026-11-30 expansion): Defused (Bomber close) and network roundtrip") {
    const auto values = valuesWith([](Values& v) { v.assaultRifle.damage = 120.0f; });
    auto game = wavesGame(values);
    // Bomber at 3.5 m (< 5 m)
    game->spawnEnemy(EnemyType::Bomber, {0.0f, 0.0f, 3.5f}, 0.0f);
    shootAt(*game, Vec3{0.0f, 0.0f, 3.5f} + CHEST);
    CHECK(medals(*game, Medal::Defused) == 1);

    // Network roundtrip of the compactly encoded 45 medals in the snapshot
    PacketSnapshot snap;
    snap.player.pos = {1.0f, 0.0f, 2.0f};
    snap.medals[static_cast<std::size_t>(Medal::Untouchable)] = 2;
    snap.medals[static_cast<std::size_t>(Medal::LastBreath)] = 1;
    snap.medals[static_cast<std::size_t>(Medal::Dismantled)] = 3;
    snap.medals[static_cast<std::size_t>(Medal::IronBastion)] = 2;
    snap.medals[static_cast<std::size_t>(Medal::PackAlpha)] = 4;
    const auto packet = packSnapshot(snap);
    PacketSnapshot unpacked;
    REQUIRE(unpackSnapshot(packet.data(), packet.size(), unpacked));
    CHECK(unpacked.medals[static_cast<std::size_t>(Medal::Untouchable)] == 2);
    CHECK(unpacked.medals[static_cast<std::size_t>(Medal::LastBreath)] == 1);
    CHECK(unpacked.medals[static_cast<std::size_t>(Medal::Dismantled)] == 3);
    CHECK(unpacked.medals[static_cast<std::size_t>(Medal::IronBastion)] == 2);
    CHECK(unpacked.medals[static_cast<std::size_t>(Medal::PackAlpha)] == 4);
    CHECK(unpacked.medals[static_cast<std::size_t>(Medal::Collateral)] == 0);
}
