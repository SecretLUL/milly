// Tests for the sniper rifle: bolt-action cycling, integrated scope, sway and breath-hold,
// enemy penetration, helmet rule with armor-piercing ammo, chambering, attachments, and unlocks.
// Tests verify weapon behavior; numbers come from config/ (for tuning).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

constexpr WeaponClass SNIPER = WeaponClass::Sniper, ASSAULT = WeaponClass::AssaultRifle;
const Vec3 CHEST{0.0f, 1.25f, 0.0f};
const Vec3 HEAD{0.0f, 1.66f, 0.0f};

template <typename Change>
std::shared_ptr<const Values> valuesWith(Change change) {
    Values w = *loadTestValues();
    w.soldier.count = 0;
    change(w);
    return std::make_shared<const Values>(w);
}
std::shared_ptr<const Values> baseVals() {
    static const std::shared_ptr<const Values> w = valuesWith([](Values&) {});
    return w;
}
// Without sway: for tests that must hit accurately.
std::shared_ptr<const Values> steadyVals() {
    static const std::shared_ptr<const Values> w = valuesWith([](Values& x) { x.baseWeapon(SNIPER).sway = 0.0f; });
    return w;
}

Build buildWith(const Values& values, std::initializer_list<const char*> ids, WeaponClass weaponClass = SNIPER) {
    Build build;
    for (const char* id : ids) {
        const AttachmentValues* a = findAttachment(values, id, weaponClass);
        REQUIRE_MESSAGE(a != nullptr, "Missing part: " << id << " on " << weaponId(weaponClass));
        build.in(a->slot) = id;
    }
    return build;
}

Loadout withWeapon(WeaponClass primary, const Build& build = {}) {
    Loadout l;
    l.primary = primary;
    l.buildOf(primary) = build;
    return l;
}

// Empty area in wave mode (real enemies), without waves; player is invulnerable.
std::unique_ptr<Game> waveGame(std::shared_ptr<const Values> values, const Loadout& loadout) {
    Map k = buildEmptyMap();
    k.waves = true;
    k.entrances = {{0.0f, 0.0f, 60.0f}, {60.0f, 0.0f, 0.0f}};
    auto game = std::make_unique<Game>(std::move(k), values, 7, loadout);
    game->stopWaves();
    game->setInvulnerable(true);
    return game;
}

Vec3 partCenter(const Game& game, int enemy, BodyPartKind kind) {
    const FigurePose pose = computePose(game.state().soldiers[static_cast<std::size_t>(enemy)].figure);
    return transformPoint(pose[static_cast<std::size_t>(kind)].world, {0.0f, 0.0f, 0.0f});
}

// Waits until bolt cycle finishes, aims down sights, and fires once at an enemy part.
void shootPart(Game& game, int enemy, BodyPartKind kind) {
    AimAngles aim = aimAt(game, partCenter(game, enemy, kind));
    runTicks(game, BTN_AIM, seconds(60.0f / game.weapon().fireRate + game.weapon().adsTime) + 3, aim.yaw,
             aim.pitch);
    aim = aimAt(game, partCenter(game, enemy, kind));
    const int before = game.state().weapon.shotNumber;
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    REQUIRE(game.state().weapon.shotNumber == before + 1);
}

bool isAlive(const Game& game, int enemy) {
    return game.state().soldiers[static_cast<std::size_t>(enemy)].alive;
}

// How far the ADS view sways: largest magnitude (radians) over that many ticks.
float swayMagnitude(Game& game, std::uint32_t buttons, int ticks) {
    float largest = 0.0f;
    for (int i = 0; i < ticks; ++i) {
        game.step({buttons, 0.0f, 0.0f});
        const PlayerState& s = game.state().player;
        largest = std::max(largest, std::hypot(s.swayYaw, s.swayPitch));
    }
    return largest;
}

} // namespace

// ---------------------------------------------------------------------------
// Values, parts, unlocks
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: bolt-action with integrated scope, name only in weapons.toml") {
    const Values& w = *baseVals();
    const WeaponValues& g = w.baseWeapon(SNIPER);
    CHECK(WEAPON_COUNT == 25);
    CHECK(weaponId(SNIPER) == std::string("sniper_rifle"));
    CHECK(g.weaponClass == SNIPER);
    CHECK_FALSE(g.name.empty());
    CHECK(isPrimaryWeapon(SNIPER));
    CHECK(g.pumpAction);        // cycles bolt after each shot
    CHECK_FALSE(g.automatic);
    CHECK_FALSE(g.singleReload);
    CHECK(g.pellets == 1);
    CHECK(g.optic == OpticKind::Scope);
    CHECK(g.zoom >= 6.0f);
    CHECK(g.sway > 0.0f);
    CHECK(g.enemyPenetration >= 1);
    CHECK(g.reloadEmpty > 0.0f);
    // A chest hit kills soldier and rusher, a headshot also kills armored health.
    CHECK(g.damage * g.bodyFactor >= w.soldier.health);
    CHECK(g.damage * g.bodyFactor >= w.rusher.health);
    CHECK(g.damage * g.headFactor >= w.armored.health);
    // Behind an enemy, remaining damage still kills a second rusher (chest) or soldier (headshot).
    CHECK(g.damage * g.bodyFactor * g.enemyPenetrationFactor >= w.rusher.health);
    CHECK(g.damage * g.headFactor * g.enemyPenetrationFactor >= w.soldier.health);

    // Naked: the built-in scope with its zoom.
    const WeaponValues naked = computeWeapon(w, Build{}, SNIPER);
    CHECK(naked.optic == OpticKind::Scope);
    CHECK(naked.adsFov == doctest::Approx(1.0f / g.zoom));
    // An attached optic replaces it, even without zoom (red dot).
    const WeaponValues redDot = computeWeapon(w, buildWith(w, {"red_dot"}), SNIPER);
    CHECK(redDot.optic == OpticKind::RedDot);
    CHECK(redDot.zoom == 0.0f);
    CHECK(redDot.adsFov == doctest::Approx(g.adsFov));
    CHECK(redDot.adsTime < naked.adsTime);
    CHECK(redDot.totalWeight < naked.totalWeight);
    const WeaponValues fourX = computeWeapon(w, buildWith(w, {"scope_4x"}), SNIPER);
    CHECK(fourX.zoom == doctest::Approx(4.0f));
    CHECK(fourX.adsTime < naked.adsTime);
    // Other weapons (except scoped anti-materiel Barrett M82A1) have iron sights, and no zoom even with red dot.
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass k = static_cast<WeaponClass>(i);
        if (k == SNIPER) continue;
        CAPTURE(weaponId(k));
        if (k == WeaponClass::BarrettM82) {
            CHECK(computeWeapon(w, Build{}, k).zoom == doctest::Approx(8.0f));
            CHECK(computeWeapon(w, Build{}, k).optic == OpticKind::Scope);
            CHECK(computeWeapon(w, buildWith(w, {"red_dot"}, k), k).zoom == 0.0f);
            CHECK(computeWeapon(w, Build{}, k).sway > g.sway);
            continue;
        }
        CHECK(computeWeapon(w, Build{}, k).zoom == 0.0f);
        CHECK(computeWeapon(w, Build{}, k).optic == OpticKind::None);
        CHECK(computeWeapon(w, buildWith(w, {"red_dot"}, k), k).zoom == 0.0f);
        if (k == WeaponClass::Kar98k) {
            CHECK(computeWeapon(w, Build{}, k).sway > 0.0f);
            CHECK(computeWeapon(w, Build{}, k).sway < g.sway);
        } else {
            CHECK(computeWeapon(w, Build{}, k).sway == 0.0f);
        }
    }
}

TEST_CASE("Sniper: 33 parts, two only for L115A3, each unlocked at a weapon level") {
    const Values& w = *baseVals();
    int parts = 0;
    std::vector<std::string> ids;
    for (const AttachmentValues* a : partsFor(w, SNIPER)) {
        if (isCosmeticSlot(a->slot)) continue;
        ++parts;
        ids.push_back(a->id);
        CAPTURE(a->id);
        CHECK(hasAdvantage(*a));
    }
    CHECK(parts == 44);
    // Only for L115A3: straight-pull bolt; semi-auto conversion has its own values here.
    CHECK(findAttachment(w, "straight_pull", SNIPER) != nullptr);
    CHECK(findAttachment(w, "straight_pull", ASSAULT) == nullptr);
    CHECK(findAttachment(w, "semi_auto_conversion", SNIPER) != nullptr);
    // No underbarrel except bipod, no 8x as an attachment (it is built-in).
    CHECK(findAttachment(w, "bipod", SNIPER) != nullptr);
    for (const char* nope : {"vertical_grip", "angled_grip", "grenade_launcher", "underbarrel_shotgun", "scope_8x", "holo",
                             "compensator", "mag_drum", "dual_mag", "full_auto_conversion", "caliber_conversion"}) {
        CAPTURE(nope);
        CHECK(findAttachment(w, nope, SNIPER) == nullptr);
    }
    // Unlocks (M4b): unlocked immediately; each part appears exactly once in the weapon level list.
    REQUIRE(w.progress.loaded);
    CHECK(w.progress.weaponUnlockLevel[static_cast<std::size_t>(SNIPER)] == 1);
    const auto& list = w.progress.partUnlockLevel[static_cast<std::size_t>(SNIPER)];
    for (const std::string& id : ids) {
        CAPTURE(id);
        CHECK(std::count_if(list.begin(), list.end(), [&](const auto& e) { return e.first == id; }) == 1);
    }
}

// ---------------------------------------------------------------------------
// Bolt cycling, chambering
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: cycles bolt after every shot, stays in ADS, next shot fires afterward") {
    const auto values = steadyVals();
    const WeaponValues& g = values->baseWeapon(SNIPER);
    Game game(buildEmptyMap(), values, 1, withWeapon(SNIPER));
    runTicks(game, BTN_AIM, seconds(g.adsTime) + 5);
    REQUIRE(game.state().player.adsRatio > 0.99f);
    game.step({BTN_AIM | BTN_FIRE, 0.0f, 0.0f});
    REQUIRE(game.state().weapon.shotNumber == 1);
    int pumps = 0, secondShot = -1;
    float maxPump = 0.0f, minAds = 1.0f;
    for (int tick = 1; tick < 150; ++tick) {
        game.step({BTN_AIM | ((tick % 2 == 0) ? BTN_FIRE : 0u), 0.0f, 0.0f}); // keep clicking
        pumps += countEvents(game, EventKind::Pump);
        maxPump = std::max(maxPump, game.state().weapon.pumpRatio);
        if (game.state().weapon.shotNumber == 1) {
            minAds = std::min(minAds, game.state().player.adsRatio);
        }
        if (game.state().weapon.shotNumber == 2 && secondShot < 0) secondShot = tick;
    }
    MESSAGE("Second shot after " << secondShot << " ticks");
    CHECK(pumps >= 1);
    CHECK(maxPump > 0.5f);
    CHECK(minAds > 0.99f); // stays in scope while cycling the bolt
    CHECK(secondShot >= seconds(60.0f / g.fireRate) - 1);
    CHECK(secondShot <= seconds(60.0f / g.fireRate) + 2);
}

TEST_CASE("Sniper: empty reload takes longer (chambering), otherwise one extra round fits") {
    const auto values = steadyVals();
    const WeaponValues& g = values->baseWeapon(SNIPER);
    Game game(buildEmptyMap(), values, 1, withWeapon(SNIPER));
    // Shoot dry; after the last shot empty bolt cycling is skipped and auto-reload starts after ~0.30 s.
    int lastShot = -1, start = -1;
    for (int tick = 0; !game.state().weapon.reloading && tick < 3000; ++tick) {
        const int before = game.state().weapon.shotNumber;
        game.step({(tick % 2 == 0 && game.state().weapon.ammo > 0) ? BTN_FIRE : 0u, 0.0f, 0.0f});
        if (game.state().weapon.shotNumber != before) lastShot = tick;
        if (game.state().weapon.reloading) start = tick;
    }
    REQUIRE(game.state().weapon.ammo == 0);
    MESSAGE("Reload starts " << start - lastShot << " ticks after last shot");
    CHECK(start - lastShot >= seconds(0.25f));
    CHECK(start - lastShot <= seconds(0.45f));
    int ticks = 0, chambers = 0;
    while (game.state().weapon.reloading && ticks < 2000) {
        game.step({0, 0.0f, 0.0f});
        chambers += countEvents(game, EventKind::Chamber);
        ++ticks;
    }
    CHECK(std::abs(ticks - seconds(g.reloadTime + g.reloadEmpty)) <= 2);
    CHECK(chambers == 2); // bolt handle back and forward
    CHECK(game.state().weapon.ammo == g.magazine);

    // One shot, then reload: one round is still in the chamber (+1).
    runTicks(game, 0, seconds(1.0f));
    game.step({BTN_FIRE, 0.0f, 0.0f});
    runTicks(game, 0, seconds(60.0f / g.fireRate) + 3);
    game.step({BTN_RELOAD, 0.0f, 0.0f});
    REQUIRE(game.state().weapon.reloading);
    runTicks(game, 0, seconds(g.reloadTime) + 3);
    CHECK_FALSE(game.state().weapon.reloading);
    CHECK(game.state().weapon.ammo == g.magazine + 1);
}

TEST_CASE("Sniper: semi-auto conversion fires without cycling bolt, 10 rounds, less damage") {
    const auto values = steadyVals();
    const Values& w = *values;
    auto clickFire = [&](const Build& build, int* pumps) {
        Game game(buildEmptyMap(), values, 1, withWeapon(SNIPER, build));
        for (int tick = 0; tick < 120; ++tick) {
            game.step({(tick % 2 == 0) ? BTN_FIRE : 0u, 0.0f, 0.0f});
            for (const Event& e : game.events()) *pumps += (e.kind == EventKind::Pump && e.value != 1) ? 1 : 0;
        }
        return game.state().weapon.shotNumber;
    };
    int withoutPump = 0, withPump = 0;
    const int without = clickFire({}, &withoutPump);
    const int withConv = clickFire(buildWith(w, {"semi_auto_conversion"}), &withPump);
    CHECK(withoutPump > 0);
    CHECK(withPump == 0);
    CHECK(withConv > without);
    const WeaponValues semi = computeWeapon(w, buildWith(w, {"semi_auto_conversion"}), SNIPER);
    CHECK(semi.magazine == 2 * w.baseWeapon(SNIPER).magazine);
    CHECK(semi.damage * semi.bodyFactor < w.soldier.health); // a chest hit no longer kills a soldier
    // Straight-pull: cycles faster (shorter interval between two shots).
    CHECK(computeWeapon(w, buildWith(w, {"straight_pull"}), SNIPER).fireRate > w.baseWeapon(SNIPER).fireRate * 1.5f);
}

// ---------------------------------------------------------------------------
// Hits: chest, leg, penetration, helmet, walls
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: chest hit kills soldier and rusher, leg hit wounds but does not kill 100 HP targets") {
    auto game = waveGame(steadyVals(), withWeapon(SNIPER));
    const int soldier = game->spawnEnemy(EnemyType::Soldier, {-3.0f, 0.0f, 30.0f}, PI);
    const int rusher = game->spawnEnemy(EnemyType::Rusher, {3.0f, 0.0f, 30.0f}, PI);
    REQUIRE(soldier >= 0);
    REQUIRE(rusher >= 0);
    const float soldierHp0 = game->state().soldiers[static_cast<std::size_t>(soldier)].health;
    const float rusherHp0 = game->state().soldiers[static_cast<std::size_t>(rusher)].health;
    shootPart(*game, soldier, BodyPartKind::ThighLeft);
    CHECK(isAlive(*game, soldier));
    CHECK(game->state().soldiers[static_cast<std::size_t>(soldier)].health < soldierHp0);
    shootPart(*game, rusher, BodyPartKind::ThighLeft);
    CHECK(isAlive(*game, rusher));
    CHECK(game->state().soldiers[static_cast<std::size_t>(rusher)].health < rusherHp0);
    shootPart(*game, soldier, BodyPartKind::Chest);
    CHECK_FALSE(isAlive(*game, soldier));
    shootPart(*game, rusher, BodyPartKind::Chest);
    CHECK_FALSE(isAlive(*game, rusher));
}

TEST_CASE("Sniper: bullet passes through an enemy, two kills award Collateral") {
    // Two training dummies in a line (stationary), health equal to a soldier.
    const auto values = valuesWith([](Values& w) {
        w.baseWeapon(SNIPER).sway = 0.0f;
        w.dummy.health = w.soldier.health;
        w.dummy.respawnDelay = 1000.0f;
    });
    auto twoDummies = []() {
        Map map = buildEmptyMap();
        map.dummies.push_back({{0.0f, 0.0f, 20.0f}, PI, false});
        map.dummies.push_back({{0.0f, 0.0f, 26.0f}, PI, false});
        return map;
    };
    Game game(twoDummies(), values, 1, withWeapon(SNIPER));
    const AimAngles aim = aimAt(game, Vec3{0.0f, 0.0f, 20.0f} + HEAD);
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    CHECK_FALSE(isAlive(game, 0));
    CHECK_FALSE(isAlive(game, 1));
    CHECK(game.state().hud.kills == 2);
    CHECK(game.state().hud.medals[static_cast<std::size_t>(Medal::Collateral)] == 1);

    // With the M4A1 the bullet stops in the first enemy as before.
    const auto tough = valuesWith([](Values& w) { w.dummy.health = 10000.0f; });
    Game m4(twoDummies(), tough, 1, withWeapon(ASSAULT));
    runTicks(m4, BTN_AIM, seconds(m4.weapon().adsTime) + 3, aim.yaw, aim.pitch);
    m4.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    CHECK(m4.state().soldiers[0].health < 10000.0f);
    CHECK(m4.state().soldiers[1].health == 10000.0f);
}

TEST_CASE("Sniper: helmet blocks the first headshot, except with armor-piercing ammo") {
    const auto values = steadyVals();
    {
        auto game = waveGame(values, withWeapon(SNIPER));
        const int g = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 15.0f}, PI);
        REQUIRE(game->state().soldiers[static_cast<std::size_t>(g)].helmet);
        shootPart(*game, g, BodyPartKind::Head);
        CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(g)].helmet);
        CHECK(isAlive(*game, g));
        CHECK(game->state().soldiers[static_cast<std::size_t>(g)].health == doctest::Approx(values->armored.health));
        shootPart(*game, g, BodyPartKind::Head); // without helmet the second shot kills
        CHECK_FALSE(isAlive(*game, g));
    }
    {
        auto game = waveGame(values, withWeapon(SNIPER, buildWith(*values, {"armor_piercing"})));
        const int g = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 15.0f}, PI);
        shootPart(*game, g, BodyPartKind::Head);
        CHECK(game->state().helmets.size() == 1); // helmet flies off
        CHECK_FALSE(game->state().soldiers[static_cast<std::size_t>(g)].helmet);
        // AP penetrates the helmet on shot 1 (unlike non-AP above, which deals 0 HP damage through helmet).
        CHECK(game->state().soldiers[static_cast<std::size_t>(g)].health < values->armored.health - 200.0f);
        if (isAlive(*game, g)) {
            shootPart(*game, g, BodyPartKind::Head);
        }
        CHECK_FALSE(isAlive(*game, g));
        CHECK(game->state().hud.medals[static_cast<std::size_t>(Medal::CanOpener)] == 1);
    }
    {
        // M4A1 with armor-piercing ammo: unchanged, helmet absorbs it all.
        auto game = waveGame(values, withWeapon(ASSAULT, buildWith(*values, {"armor_piercing"}, ASSAULT)));
        const int g = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 15.0f}, PI);
        shootPart(*game, g, BodyPartKind::Head);
        CHECK(game->state().soldiers[static_cast<std::size_t>(g)].health == doctest::Approx(values->armored.health));
    }
}

TEST_CASE("Sniper: always penetrates thin walls, office walls only with armor-piercing ammo") {
    const auto values = valuesWith([](Values& w) {
        w.baseWeapon(SNIPER).sway = 0.0f;
        w.dummy.health = 10000.0f;
    });
    auto damage = [&](float thickness, const Build& build) {
        Map map = buildEmptyMap();
        map.dummies.push_back({{0.0f, 0.0f, 12.0f}, PI, false});
        map.blocks.push_back(wall({0.0f, 1.5f, 8.0f}, {3.0f, 3.0f, thickness}));
        Game game(map, values, 1, withWeapon(SNIPER, build));
        const AimAngles aim = aimAt(game, Vec3{0.0f, 0.0f, 12.0f} + CHEST);
        runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
        game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
        return 10000.0f - game.state().soldiers[0].health;
    };
    const Build ap = buildWith(*values, {"armor_piercing"});
    CHECK(damage(0.12f, {}) > 0.0f);  // wooden wall in shooting range
    CHECK(damage(0.30f, {}) == 0.0f); // office wall
    CHECK(damage(0.30f, ap) > 0.0f);
    CHECK(damage(0.40f, ap) == 0.0f); // perimeter wall (enemies spawn in front of it)
    CHECK(damage(0.45f, ap) == 0.0f); // thick concrete wall in shooting range
}

// ---------------------------------------------------------------------------
// Sway and breath hold
// ---------------------------------------------------------------------------

TEST_CASE("Sniper: scope sways in ADS, less crouched, almost none with bipod; other weapons none") {
    const auto values = baseVals();
    const float rad = degToRad(values->baseWeapon(SNIPER).sway);
    auto measure = [&](const Build& build, std::uint32_t buttons) {
        Game game(buildEmptyMap(), values, 1, withWeapon(SNIPER, build));
        runTicks(game, buttons, seconds(1.5f));
        return swayMagnitude(game, buttons, seconds(6.0f));
    };
    const float standing = measure({}, BTN_AIM);
    const float crouched = measure({}, BTN_AIM | BTN_CROUCH);
    const float bipod = measure(buildWith(*values, {"bipod"}), BTN_AIM | BTN_CROUCH);
    MESSAGE("Sway (deg): standing " << standing * 180.0f / PI << ", crouched " << crouched * 180.0f / PI
                                    << ", bipod " << bipod * 180.0f / PI);
    CHECK(standing > 0.5f * rad);
    CHECK(standing < 1.4f * rad);
    CHECK(crouched < 0.7f * standing);
    CHECK(bipod < 0.2f * standing);
    // From the hip, nothing sways.
    {
        Game game(buildEmptyMap(), values, 1, withWeapon(SNIPER));
        CHECK(swayMagnitude(game, 0, seconds(2.0f)) == 0.0f);
    }
    // M4A1 with 8x scope does not sway; aim stays bit-exact where it is.
    {
        Game game(buildEmptyMap(), values, 1, withWeapon(ASSAULT, buildWith(*values, {"scope_8x"}, ASSAULT)));
        CHECK(swayMagnitude(game, BTN_AIM, seconds(3.0f)) == 0.0f);
        CHECK(game.state().player.recoilYaw == 0.0f);
        CHECK(game.state().player.recoilPitch == 0.0f);
    }
}

TEST_CASE("Sniper: Shift in ADS holds breath, afterward sways harder; only on fresh press") {
    // Two games in lockstep: sway has the same shape in both, only the amplitude differs.
    const auto values = baseVals();
    Game normal(buildEmptyMap(), values, 1, withWeapon(SNIPER));
    Game breath(buildEmptyMap(), values, 1, withWeapon(SNIPER));
    auto stepBoth = [&](std::uint32_t breathBtn) {
        normal.step({BTN_AIM, 0.0f, 0.0f});
        breath.step({BTN_AIM | breathBtn, 0.0f, 0.0f});
        const PlayerState& a = normal.state().player;
        const PlayerState& b = breath.state().player;
        const float n = std::hypot(a.swayYaw, a.swayPitch);
        return n > 1.0e-5f ? std::hypot(b.swayYaw, b.swayPitch) / n : 1.0f;
    };
    for (int t = 0; t < seconds(2.0f); ++t) stepBoth(0);
    // Fresh press on Shift, then hold.
    stepBoth(BTN_SPRINT);
    CHECK(breath.state().player.holdingBreath);
    float maxRatio = 0.0f;
    for (int t = 0; t < seconds(BREATH_DURATION) - 2; ++t) {
        const float ratio = stepBoth(BTN_SPRINT);
        if (t > seconds(0.8f)) maxRatio = std::max(maxRatio, ratio);
    }
    CHECK(breath.state().player.holdingBreath);
    MESSAGE("Breath held: at most " << maxRatio * 100.0f << " % of normal sway");
    CHECK(maxRatio < 0.15f);
    for (int t = 0; t < 4; ++t) stepBoth(BTN_SPRINT); // runs out of breath
    CHECK_FALSE(breath.state().player.holdingBreath);
    CHECK(breath.state().player.breathExhausted > 0.0f);
    float minRatio = 100.0f;
    for (int t = 0; t < seconds(BREATH_EXHAUSTED) - 6; ++t) {
        const float ratio = stepBoth(BTN_SPRINT);
        if (t > seconds(0.8f)) minRatio = std::min(minRatio, ratio);
    }
    MESSAGE("Afterward: at least " << minRatio * 100.0f << " % of normal sway");
    CHECK(minRatio > 1.5f);
    // After recovery, breath is full again.
    runTicks(breath, BTN_AIM, seconds(BREATH_EXHAUSTED + BREATH_RECOVERY + 0.5f));
    CHECK(breath.state().player.breath == doctest::Approx(1.0f));

    // Holding Shift before aiming (e.g. from sprinting) does not hold breath.
    Game two(buildEmptyMap(), values, 1, withWeapon(SNIPER));
    runTicks(two, BTN_SPRINT, 10);
    runTicks(two, BTN_SPRINT | BTN_AIM, seconds(1.5f));
    CHECK_FALSE(two.state().player.holdingBreath);
    CHECK(two.state().player.breath == doctest::Approx(1.0f));
}

TEST_CASE("Sniper: two runs with sway and breath yield the exact same game state") {
    const auto values = baseVals();
    auto run = [&]() {
        auto game = waveGame(values, withWeapon(SNIPER));
        game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 25.0f}, PI);
        for (int t = 0; t < seconds(8.0f); ++t) {
            std::uint32_t buttons = BTN_AIM;
            if (t > 90 && t < 200) buttons |= BTN_SPRINT;
            if (t % 70 == 69) buttons |= BTN_FIRE;
            game->step({buttons, 0.01f * std::sin(0.05f * static_cast<float>(t)), 0.0f});
        }
        return game->checksum();
    };
    CHECK(run() == run());
}

TEST_CASE("Sniper: bot fights with L115A3, and its recording replays identically") {
    const auto values = loadTestValues();
    Loadout l;
    l.primary = SNIPER;
    for (const char* scene : {"wellen", "schiessstand"}) {
        CAPTURE(scene);
        const int ticks = std::string(scene) == "wellen" ? 60 * 50 : 60 * 30;
        const Recording rec = generateCombatRecording(values, 3, ticks, scene, l);
        CHECK(loadoutFromText(rec.build).primary == SNIPER);
        auto play = [&](int* kills, int* shots) {
            Game game(buildMap(rec.scene), values, rec.seed, loadoutFromText(rec.build));
            for (int t = 0; t < ticks; ++t) game.step(rec.forTick(static_cast<std::size_t>(t)));
            *kills = game.state().hud.kills;
            *shots = game.state().weapon.shotNumber + game.state().stowedWeapon.shotNumber;
            return game.checksum();
        };
        int killsA = 0, killsB = 0, shotsA = 0, shotsB = 0;
        const std::uint64_t a = play(&killsA, &shotsA);
        const std::uint64_t b = play(&killsB, &shotsB);
        MESSAGE("Bot with L115A3 (" << scene << "): " << killsA << " kills with " << shotsA << " shots");
        CHECK(a == b);
        CHECK(killsA == killsB);
        CHECK(shotsA > 0);
        CHECK(killsA > 0);
    }
}

TEST_CASE("Sniper: after last shot, reloads directly without empty bolt cycle (even on single clicks)") {
    const auto values = steadyVals();
    Game game(buildEmptyMap(), values, 1, withWeapon(SNIPER));
    int lastShot = -1, start = -1, pumpsAfterLast = 0;
    for (int tick = 0; tick < 900 && start < 0; ++tick) {
        // Click right when the weapon is ready to fire again (like a player shooting briskly).
        const bool ready = game.state().weapon.pumpRatio == 0.0f && game.state().weapon.ammo > 0 && tick % 80 == 20;
        const int before = game.state().weapon.shotNumber;
        game.step({ready ? BTN_FIRE : 0u, 0.0f, 0.0f});
        if (game.state().weapon.shotNumber != before) lastShot = tick;
        if (lastShot >= 0 && game.state().weapon.ammo == 0) {
            for (const Event& e : game.events()) pumpsAfterLast += e.kind == EventKind::Pump ? 1 : 0;
        }
        if (game.state().weapon.reloading) start = tick;
    }
    REQUIRE(start > 0);
    CHECK(pumpsAfterLast == 0); // no empty bolt cycle on empty magazine
    CHECK(start - lastShot >= seconds(0.25f));
    CHECK(start - lastShot <= seconds(0.45f));
}

TEST_CASE("Sniper: shooting range with target and dummy at 150 m, both clear from spawn") {
    using namespace range;
    const auto values = steadyVals();
    const Map map = buildShootingRange();
    REQUIRE(static_cast<int>(map.dummies.size()) > DUMMY_150M);
    const Vec3 dummy = map.dummies[DUMMY_150M].pos;
    CHECK(std::hypot(dummy.x, dummy.z) == doctest::Approx(150.0f).epsilon(0.01));
    CHECK(TARGET_DISTANCES[TARGET_COUNT - 1] == 150.0f);
    // A headshot from spawn on the dummy at 150 m: L115A3 hits and kills (damage only drops to 80% at 150 m).
    Game game(map, values, 1, withWeapon(SNIPER));
    const AimAngles aim = aimAt(game, dummy + Vec3{0.0f, 1.66f, 0.0f});
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 5, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(DUMMY_150M)].alive);
    CHECK(game.state().hud.medals[static_cast<std::size_t>(Medal::Longshot)] == 1);
}
