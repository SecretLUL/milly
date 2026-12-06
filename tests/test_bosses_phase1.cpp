// Automated core tests for Boss Offensive Phase 1:
// Pyromaniac (flamethrower, fire fields, incendiary grenades, back-tank explosion),
// The Phantom (zigzag 3-shuriken burst, teleport katana counter, smoke, 0.5 s stun, cooldown),
// The Technician / Pioneer (shield drone + regen, 3 sentry guns with red laser, EMP grenades,
// drone explosion & sentry aggro twist incl. co-op multiplayer case),
// wave integration, determinism, and co-op snapshot MTU (< 1350 B).
#include "core/build.h"
#include "core/figures.h"
#include "core/map.h"
#include "core/net.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <string>

namespace {

std::shared_ptr<const milly::Values> loadBossValues() {
    static std::shared_ptr<const milly::Values> cache;
    if (!cache) {
        std::string error;
        auto w = milly::loadValues(std::string(MILLY_SOURCE_DIR) + "/config", &error);
        REQUIRE_MESSAGE(w.has_value(), error);
        cache = std::make_shared<const milly::Values>(*w);
    }
    return cache;
}

float distXZ(milly::Vec3 a, milly::Vec3 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

// Aims the player exactly at a world point (yaw + pitch, incl. recoil compensation).
milly::Input aimAtPoint(const milly::Game& game, milly::Vec3 target, std::uint32_t keys = 0) {
    const milly::PlayerState& s = game.state().player;
    const milly::Vec3 eye = s.pos + milly::Vec3{0.0f, s.eyeHeight, 0.0f};
    const milly::Vec3 d = target - eye;
    const float flat = std::max(std::hypot(d.x, d.z), 1.0e-4f);
    milly::Input e;
    e.buttons = keys;
    e.yaw = std::atan2(d.x, d.z) - s.recoilYaw;
    e.pitch = std::clamp(std::atan2(d.y, flat) - s.recoilPitch, -1.4f, 1.4f);
    return e;
}

} // namespace

TEST_CASE("Phase 1 Bosses: value bounds, wave spawns, and sandbox API") {
    using namespace milly;
    const auto w = loadBossValues();

    CHECK(w->pyro.health >= 900.0f);
    CHECK(w->pyro.health <= 1500.0f);
    CHECK(w->phantom.health >= 300.0f);
    CHECK(w->phantom.health <= 750.0f);
    CHECK(w->phantom.shurikenCount == 3);
    CHECK(w->phantom.shurikenBurstInterval > 0.0f);
    CHECK(w->phantom.shurikenDamage > 0.0f);
    CHECK(w->phantom.shurikenSpeed > 10.0f);
    CHECK(w->phantom.shurikenPause > 0.1f);
    CHECK(w->phantom.shurikenRange > 10.0f);
    CHECK(w->phantom.stunDuration == doctest::Approx(0.75f));
    CHECK(w->technician.health == doctest::Approx(850.0f));
    CHECK(w->technician.sentryMax == 3);

    CHECK(isBossEnemy(EnemyType::Pyro));
    CHECK(isBossEnemy(EnemyType::Phantom));
    CHECK(isBossEnemy(EnemyType::Technician));
    CHECK(isSpecialistEnemy(EnemyType::Pyro));
    CHECK(isSpecialistEnemy(EnemyType::Phantom));
    CHECK(isSpecialistEnemy(EnemyType::Technician));

    // Sandbox spawn works for all 3 new bosses.
    Game game(buildIndustrialMap(), w, 42);
    game.stopWaves();
    const int iPyro = game.spawnEnemyInSandbox(EnemyType::Pyro);
    const int iPhan = game.spawnEnemyInSandbox(EnemyType::Phantom);
    const int iTech = game.spawnEnemyInSandbox(EnemyType::Technician);
    REQUIRE(iPyro >= 0);
    REQUIRE(iPhan >= 0);
    REQUIRE(iTech >= 0);
    CHECK(game.state().soldiers[static_cast<std::size_t>(iPyro)].tankIntact);
    CHECK(game.state().soldiers[static_cast<std::size_t>(iTech)].droneActive);
    CHECK(game.state().soldiers[static_cast<std::size_t>(iTech)].shieldFieldActive);

    // Wave mode from wave 6/7/9: all 3 bosses are enabled in waves.toml and spawn.
    CHECK(w->waves.pyroFromWave <= 8);
    CHECK(w->waves.phantomFromWave <= 8);
    CHECK(w->waves.technicianFromWave <= 10);
    CHECK(w->waves.pyroMax >= 1);
    CHECK(w->waves.phantomMax >= 1);
    CHECK(w->waves.technicianMax >= 1);
}

TEST_CASE("Phase 1 Boss Pyromaniac: flamethrower, fire fields, and destructible back tank") {
    using namespace milly;
    const auto w = loadBossValues();
    Game game(buildIndustrialMap(), w, 101);
    game.stopWaves();
    game.setInvulnerable(false);

    // Open area on the Industrial Site.
    const Vec3 playerPos{0.0f, 0.0f, -6.0f};
    const Vec3 pyroPos{0.0f, 0.0f, 1.5f};
    game.teleportPlayer(playerPos, 0.0f);
    const int idx = game.spawnEnemy(EnemyType::Pyro, pyroPos, PI); // faces player (-Z)
    REQUIRE(idx >= 0);
    game.setEnemiesStandStill(true);

    // 1. Check flamethrower + fire field: Pyromaniac sees player at 7.5 m and sprays fire.
    const float hpStart = game.state().player.health + game.state().player.armor;
    bool sawFlame = false;
    bool sawFlameEvent = false;
    bool sawFireField = false;
    Input steady = aimAtPoint(game, pyroPos + Vec3{0.0f, 1.2f, 0.0f}, 0);
    for (int t = 0; t < 210; ++t) {
        game.step(steady);
        if (game.state().soldiers[static_cast<std::size_t>(idx)].flameActive) sawFlame = true;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::PyroFlame) sawFlameEvent = true;
        }
        for (const FireField& ff : game.state().fireZones) {
            if (ff.owner < 0) sawFireField = true;
        }
        if (sawFlame && sawFlameEvent && sawFireField) break;
    }
    CHECK(sawFlame);
    CHECK(sawFlameEvent);
    CHECK(sawFireField);
    CHECK(game.state().player.health + game.state().player.armor < hpStart);

    // 2. Back-tank weakspot: player flanks directly behind Pyromaniac and shoots the tank.
    // Nearby normal soldier as area-damage test target for tank explosion.
    game.healAndArmorFull();
    game.setInvulnerable(true);
    // Copy values BEFORE spawnEnemy (push_back on soldiers can reallocate vector!).
    const Vec3 pyroPosNow = game.state().soldiers[static_cast<std::size_t>(idx)].figure.pos;
    const float pyroDir = game.state().soldiers[static_cast<std::size_t>(idx)].figure.yaw;
    const Vec3 pyroFwd{std::sin(pyroDir), 0.0f, std::cos(pyroDir)};
    const Vec3 pyroRight{-std::cos(pyroDir), 0.0f, std::sin(pyroDir)};
    const int sideIdx = game.spawnEnemy(EnemyType::Soldier, pyroPosNow + pyroRight * 2.5f, pyroDir);
    REQUIRE(sideIdx >= 0);
    const float sideHpBefore = game.state().soldiers[static_cast<std::size_t>(sideIdx)].health;

    // Player flanks 4.5 m directly behind Pyromaniac's back and aims straight at tank center.
    const Vec3 flankPos = pyroPosNow - pyroFwd * 4.5f;
    game.teleportPlayer(flankPos, pyroDir);
    const float pyroHpBefore = game.state().soldiers[static_cast<std::size_t>(idx)].health;
    bool tankExploded = false;
    for (int t = 0; t < 180 && !tankExploded; ++t) {
        const SoldierState& p = game.state().soldiers[static_cast<std::size_t>(idx)];
        const Vec3 tankCenter = computePyroTank(p.figure).center;
        const Input shot = aimAtPoint(game, tankCenter, BTN_FIRE | BTN_AIM);
        game.step(shot);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::PyroTankExplosion) tankExploded = true;
        }
    }
    REQUIRE(tankExploded);
    const SoldierState& pyroAfter = game.state().soldiers[static_cast<std::size_t>(idx)];
    CHECK_FALSE(pyroAfter.tankIntact);
    CHECK_FALSE(pyroAfter.flameActive);
    CHECK(pyroAfter.staggered);
    CHECK(pyroAfter.health <= pyroHpBefore - w->pyro.tankExplosionDamage + 1.0f);
    // Area damage hit the nearby soldier!
    CHECK(game.state().soldiers[static_cast<std::size_t>(sideIdx)].health < sideHpBefore);

    // 3. After stagger, flamethrower stays permanently off -> switches to backup pistol.
    bool flameBackOn = false;
    bool backupShot = false;
    game.teleportPlayer(playerPos, 0.0f);
    for (int t = 0; t < 360; ++t) {
        game.step(aimAtPoint(game, pyroPos + Vec3{0.0f, 1.2f, 0.0f}, 0));
        if (game.state().soldiers[static_cast<std::size_t>(idx)].flameActive) flameBackOn = true;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::EnemyPistol) backupShot = true;
        }
        if (backupShot) break;
    }
    CHECK_FALSE(flameBackOn);
    CHECK(backupShot);
}

TEST_CASE("Phase 1 Boss Phantom: teleport katana counter, smoke, stun & cooldown") {
    using namespace milly;
    const auto w = loadBossValues();
    Game game(buildIndustrialMap(), w, 202);
    game.stopWaves();

    // Player faces +Z (yaw = 0), Phantom stands 12 m ahead. Behind the player is open space.
    const Vec3 playerPos{0.0f, 0.0f, -2.0f};
    const Vec3 phantomPos{0.0f, 0.0f, 10.0f};
    game.teleportPlayer(playerPos, 0.0f);
    const int idx = game.spawnEnemy(EnemyType::Phantom, phantomPos, PI);
    REQUIRE(idx >= 0);

    const std::size_t smokeBefore = game.state().smoke.size();
    bool sawTeleport = false;
    bool sawKatanaDraw = false;

    // Player shoots Phantom -> immediate teleport behind the shooter!
    for (int t = 0; t < 30 && !sawTeleport; ++t) {
        const Vec3 chest = game.state().soldiers[static_cast<std::size_t>(idx)].figure.pos + Vec3{0.0f, 1.2f, 0.0f};
        game.step(aimAtPoint(game, chest, BTN_FIRE | BTN_AIM));
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::PhantomTeleport) sawTeleport = true;
            if (ev.kind == EventKind::PhantomKatanaDraw) sawKatanaDraw = true;
        }
    }
    REQUIRE(sawTeleport);
    CHECK(sawKatanaDraw);

    const SoldierState& ph = game.state().soldiers[static_cast<std::size_t>(idx)];
    // Directly behind the shooter (player faces +Z -> Phantom lands at z < playerPos.z) and valid physics position!
    CHECK(ph.figure.pos.z < playerPos.z);
    CHECK(distXZ(ph.figure.pos, playerPos) < 3.5f);
    CHECK(game.physics().characterFits(ph.figure.pos, false));
    CHECK(ph.teleportEffect > 0.5f);
    CHECK(ph.katanaFraction > 0.0f);
    // Smoke cloud placed next to player!
    CHECK(game.state().smoke.size() > smokeBefore);
    // Player stunned for configured stunDuration (0.75 s)!
    CHECK(game.state().player.stunRemaining == doctest::Approx(w->phantom.stunDuration).epsilon(0.05));

    // During the 0.5 s stun player cannot fire, and Phantom strikes with massive katana damage!
    const float hpBeforeSlash = game.state().player.health + game.state().player.armor;
    const int ammoBeforeStun = game.state().weapon.ammo;
    bool sawKatanaSlash = false;
    bool firedInStun = false;
    for (int t = 0; t < 45; ++t) {
        Input e;
        e.yaw = 0.0f;
        e.buttons = (t < 15) ? static_cast<std::uint32_t>(BTN_FIRE) : 0u; // tries to fire during stun
        game.step(e);
        if (t < 15 && game.state().weapon.ammo < ammoBeforeStun) firedInStun = true;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::PhantomKatanaSlash && ev.value == 1) sawKatanaSlash = true;
        }
    }
    CHECK_FALSE(firedInStun);
    CHECK(sawKatanaSlash);
    CHECK(game.state().player.stunRemaining == doctest::Approx(0.0f));
    const float dmgTaken = hpBeforeSlash - (game.state().player.health + game.state().player.armor);
    CHECK(dmgTaken >= 100.0f); // massive katana damage (~135)

    // Cooldown check: immediately after the ambush, another hit does NOT trigger a second teleport!
    game.healAndArmorFull();
    bool secondTeleport = false;
    for (int t = 0; t < 45; ++t) {
        const Vec3 chest = game.state().soldiers[static_cast<std::size_t>(idx)].figure.pos + Vec3{0.0f, 1.2f, 0.0f};
        game.step(aimAtPoint(game, chest, BTN_FIRE | BTN_AIM));
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::PhantomTeleport) secondTeleport = true;
        }
    }
    CHECK_FALSE(secondTeleport);
}

TEST_CASE("Phase 1 Boss Phantom: 3-shuriken burst instead of firearm, cooldown, spin & hit") {
    using namespace milly;
    const auto w = loadBossValues();
    Game game(buildIndustrialMap(), w, 209);
    game.stopWaves();
    game.setInvulnerable(false);

    const Vec3 playerPos{0.0f, 0.0f, -6.0f};
    const Vec3 phantomPos{0.0f, 0.0f, 6.0f};
    game.teleportPlayer(playerPos, 0.0f);
    const int idx = game.spawnEnemy(EnemyType::Phantom, phantomPos, PI);
    REQUIRE(idx >= 0);
    game.setEnemiesStandStill(true);

    const float hpStart = game.state().player.health + game.state().player.armor;
    std::vector<int> throwTicks;
    std::vector<int> throwValues;
    bool sawDmrEvent = false;
    bool sawEnemyTracer = false;
    bool spinSeen = false;
    float lastSpin = -1.0f;

    Input steady = aimAtPoint(game, phantomPos + Vec3{0.0f, 1.2f, 0.0f}, 0);
    for (int t = 0; t < 180; ++t) {
        game.step(steady);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::PhantomShurikenThrow) {
                throwTicks.push_back(t);
                throwValues.push_back(ev.value);
            }
            if (ev.kind == EventKind::EnemyDmr) sawDmrEvent = true;
        }
        for (const Tracer& sp : game.state().tracers) {
            if (!sp.fromPlayer) sawEnemyTracer = true;
        }
        for (const Grenade& g : game.state().grenades) {
            if (g.kind == GRENADE_SHURIKEN) {
                if (lastSpin >= 0.0f && g.spin > lastSpin + 0.1f) spinSeen = true;
                lastSpin = g.spin;
            }
        }
        if (throwTicks.size() >= 3 && (t - throwTicks.back()) >= 30) break;
    }

    CHECK_FALSE(sawDmrEvent);
    CHECK_FALSE(sawEnemyTracer);
    REQUIRE(throwTicks.size() == 3);
    CHECK(throwValues[0] == 1);
    CHECK(throwValues[1] == 2);
    CHECK(throwValues[2] == 3);

    // The 3 shurikens arrive in quick succession (~shurikenBurstInterval), not all on the same tick.
    const int expTicks = static_cast<int>(std::lround(w->phantom.shurikenBurstInterval * 60.0f));
    CHECK(throwTicks[1] - throwTicks[0] >= std::max(expTicks - 2, 2));
    CHECK(throwTicks[1] - throwTicks[0] <= expTicks + 2);
    CHECK(throwTicks[2] - throwTicks[1] >= std::max(expTicks - 2, 2));
    CHECK(throwTicks[2] - throwTicks[1] <= expTicks + 2);

    // Shurikens spin in flight and hit the player.
    CHECK(spinSeen);
    CHECK(game.state().player.health + game.state().player.armor < hpStart);

    // After removing the Phantom, existing shurikens fly out cleanly and do not get stuck.
    game.removeAllEnemies();
    for (int t = 0; t < 240; ++t) game.step(steady);
    int remShurikens = 0;
    for (const Grenade& g : game.state().grenades) {
        if (g.kind == GRENADE_SHURIKEN) ++remShurikens;
    }
    CHECK(remShurikens == 0);
}

TEST_CASE("Phase 1 Boss Technician: shield drone (shield + regen), 3 sentry guns, EMP & co-op aggro twist") {
    using namespace milly;
    const auto w = loadBossValues();

    // --- Part A: shield field, regeneration, sentry destruction & EMP in solo ---
    {
        Game game(buildIndustrialMap(), w, 303);
        game.stopWaves();
        game.setInvulnerable(true);

        const Vec3 playerPos{0.0f, 0.0f, -10.0f};
        const Vec3 techPos{0.0f, 0.0f, 2.0f};
        game.teleportPlayer(playerPos, 0.0f);
        const int tIdx = game.spawnEnemy(EnemyType::Technician, techPos, PI);
        REQUIRE(tIdx >= 0);
        game.setEnemiesStandStill(true);

        // Chest hit with active drone: damage is reduced by droneShieldFactor (0.55).
        const float hpFull = game.state().soldiers[static_cast<std::size_t>(tIdx)].health;
        const Vec3 chest = techPos + Vec3{0.0f, 1.25f, 0.0f};
        for (int t = 0; t < 5; ++t) {
            game.step(aimAtPoint(game, chest, t == 0 ? (BTN_FIRE | BTN_AIM) : BTN_AIM));
        }
        const float hpAfterHit = game.state().soldiers[static_cast<std::size_t>(tIdx)].health;
        REQUIRE(hpAfterHit < hpFull);

        // Wait 2 seconds: shield drone regenerates Technician's HP!
        for (int t = 0; t < 120; ++t) game.step(aimAtPoint(game, chest, 0));
        CHECK(game.state().soldiers[static_cast<std::size_t>(tIdx)].health > hpAfterHit + 5.0f);

        // Place Sentry Gun, check red target laser & shots, then destroy it!
        const int sIdx = game.spawnSentryForTest(tIdx, Vec3{2.5f, 0.0f, -2.0f}, PI);
        REQUIRE(sIdx >= 0);
        bool sawLaser = false;
        bool sawSentryShot = false;
        for (int t = 0; t < 120; ++t) {
            game.step(aimAtPoint(game, chest, 0));
            if (!game.state().sentries.empty() && game.state().sentries[0].laserOn) sawLaser = true;
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::SentryShot) sawSentryShot = true;
            }
            if (sawLaser && sawSentryShot) break;
        }
        CHECK(sawLaser);
        CHECK(sawSentryShot);

        // Player shoots the Sentry Gun -> disappears cleanly from sentries.
        for (int t = 0; t < 120 && !game.state().sentries.empty(); ++t) {
            const Vec3 sCenter = game.state().sentries[0].pos + Vec3{0.0f, 0.55f, 0.0f};
            game.step(aimAtPoint(game, sCenter, BTN_FIRE | BTN_AIM));
        }
        CHECK(game.state().sentries.empty());

        // EMP grenade from Technician hits player -> empRemaining > 0 & EmpExplosion event!
        game.setEnemiesStandStill(false);
        bool sawEmp = false;
        for (int t = 0; t < 500 && !sawEmp; ++t) {
            game.step(aimAtPoint(game, chest, 0));
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::EmpExplosion) sawEmp = true;
            }
        }
        CHECK(sawEmp);
        CHECK(game.state().player.empRemaining > 0.5f);
    }

    // --- Part B: Co-op aggro twist (2 players): Player 1 destroys drone -> ALL Sentry Guns target Player 1! ---
    {
        Game game(buildIndustrialMap(), w, 404);
        game.enableCoop(true);
        game.stopWaves();
        Loadout lo;
        REQUIRE(game.addCoopPlayer(0, "Player0", lo));
        REQUIRE(game.addCoopPlayer(1, "Player1", lo));

        // Place Technician & 2 Sentry Guns directly in clear line of sight in front of co-op spawn.
        const Vec3 start0 = game.stateForPlayer(0).player.pos;
        const Vec3 start1 = game.stateForPlayer(1).player.pos;
        const Vec3 center = (start0 + start1) * 0.5f;
        const Vec3 techPos = center + Vec3{0.0f, 0.0f, 10.0f};
        const Vec3 s0Pos = center + Vec3{-2.2f, 0.0f, 6.0f};
        const Vec3 s1Pos = center + Vec3{2.2f, 0.0f, 6.0f};
        const int tIdx = game.spawnEnemy(EnemyType::Technician, techPos, PI);
        REQUIRE(tIdx >= 0);
        game.setEnemiesStandStill(true);
        REQUIRE(game.spawnSentryForTest(tIdx, s0Pos, PI) >= 0);
        REQUIRE(game.spawnSentryForTest(tIdx, s1Pos, PI) >= 0);
        REQUIRE(game.state().sentries.size() == 2);

        // Player 1 shoots down the drone -> both Sentries must immediately target Player 1!
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};

        // Tick briefly so Sentries start running.
        for (int t = 0; t < 5; ++t) game.stepCoop(inp, active);

        // Player 1 aims straight at the hovering shield drone above Technician's shoulder and destroys it!
        bool droneExploded = false;
        int destroyerValue = -1;
        const float techHpBeforeDrone = game.state().soldiers[static_cast<std::size_t>(tIdx)].health;
        for (int t = 0; t < 180 && !droneExploded; ++t) {
            const SoldierState& tk = game.state().soldiers[static_cast<std::size_t>(tIdx)];
            const Vec3 droneCenter = computeTechnicianDrone(tk.figure).center;
            const GameState z1 = game.stateForPlayer(1);
            const Vec3 eye1 = z1.player.pos + Vec3{0.0f, z1.player.eyeHeight, 0.0f};
            const Vec3 d1 = droneCenter - eye1;
            const float f1 = std::max(std::hypot(d1.x, d1.z), 1.0e-4f);
            inp[0] = Input{};
            inp[1] = Input{};
            inp[1].yaw = std::atan2(d1.x, d1.z) - z1.player.recoilYaw;
            inp[1].pitch = std::clamp(std::atan2(d1.y, f1) - z1.player.recoilPitch, -1.4f, 1.4f);
            inp[1].buttons = BTN_FIRE | BTN_AIM;
            game.stepCoop(inp, active);
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::DroneExplosion && ev.value >= 0) {
                    droneExploded = true;
                    destroyerValue = ev.value;
                }
            }
        }
        REQUIRE(droneExploded);
        CHECK(destroyerValue == 1);

        const SoldierState& tkAfter = game.state().soldiers[static_cast<std::size_t>(tIdx)];
        CHECK_FALSE(tkAfter.droneActive);
        CHECK_FALSE(tkAfter.shieldFieldActive);
        CHECK(tkAfter.staggered);
        CHECK(tkAfter.health <= techHpBeforeDrone - w->technician.droneExplosionDamage + 1.0f);

        // Both Sentries must immediately target Player 1 as priority target!
        REQUIRE(game.state().sentries.size() == 2);
        for (const SentryState& s : game.state().sentries) {
            CHECK(s.prioActive);
            CHECK(s.prioPlayerId == 1);
            CHECK(s.targetPlayer == 1);
        }
        CHECK_FALSE(game.stateForPlayer(0).player.sentryLockActive);
        CHECK(game.stateForPlayer(1).player.sentryLockActive);
    }
}

TEST_CASE("Phase 1 Bosses: determinism and co-op snapshot sync under 1350 B MTU") {
    using namespace milly;
    const auto w = loadBossValues();

    // 1. Determinism: two identical runs with all 3 bosses + Sentry Gun produce bit-identical checksum.
    auto simulate = [&]() {
        Game s(buildIndustrialMap(), w, 7777);
        s.stopWaves();
        s.teleportPlayer({0.0f, 0.0f, -8.0f}, 0.0f);
        s.spawnEnemy(EnemyType::Pyro, {-4.0f, 0.0f, 4.0f}, PI);
        s.spawnEnemy(EnemyType::Phantom, {0.0f, 0.0f, 6.0f}, PI);
        const int tIdx = s.spawnEnemy(EnemyType::Technician, {4.0f, 0.0f, 5.0f}, PI);
        s.spawnSentryForTest(tIdx, {3.0f, 0.0f, 2.0f}, PI);
        Input e{};
        for (int t = 0; t < 90; ++t) {
            e.buttons = (t == 15) ? static_cast<std::uint32_t>(BTN_FIRE) : 0u;
            s.step(e);
        }
        return s.checksum();
    };
    CHECK(simulate() == simulate());

    // 2. Co-op snapshot roundtrip & MTU check (< 1350 B) with all 4 mini-bosses, 3 sentries, 9 teammates + 20 enemies!
    CHECK(NET_PROTOCOL_VERSION == 20); // v20: Napalm Tactical Map Tablet strike order in PacketClientInput
    PacketSnapshot snap;
    snap.serverTick = 555;
    snap.player.stunRemaining = 0.48f;
    snap.player.empRemaining = 3.50f;
    snap.player.sentryLockActive = true;
    for (int p = 1; p < MAX_COOP_PLAYERS; ++p) {
        TeammateState m;
        m.slot = p;
        m.name = "Mate" + std::to_string(p);
        m.active = true;
        snap.teammates.push_back(m);
    }
    // All 4 mini-bosses (Pyromaniac, Phantom, Technician, Juggernaut incl. HVT/high-HP) + 20 regular enemies
    {
        PacketSnapshot::EnemyEntry py;
        py.index = 0;
        py.state.type = EnemyType::Pyro;
        py.state.tankIntact = true;
        py.state.flameActive = true;
        py.state.staggered = false;
        py.state.health = 950.0f;
        py.state.maxHealth = 1600.0f; // e.g. HVT-scaled Pyromaniac
        snap.enemies.push_back(py);

        PacketSnapshot::EnemyEntry ph;
        ph.index = 1;
        ph.state.type = EnemyType::Phantom;
        ph.state.katanaFraction = 0.6f;
        ph.state.teleportEffect = 0.85f;
        ph.state.health = 340.0f;
        ph.state.maxHealth = 680.0f;
        snap.enemies.push_back(ph);

        PacketSnapshot::EnemyEntry tk;
        tk.index = 2;
        tk.state.type = EnemyType::Technician;
        tk.state.droneActive = true;
        tk.state.shieldFieldActive = true;
        tk.state.droneHpFraction = 0.75f;
        tk.state.health = 610.0f;
        tk.state.maxHealth = 850.0f;
        snap.enemies.push_back(tk);

        PacketSnapshot::EnemyEntry jg;
        jg.index = 3;
        jg.state.type = EnemyType::Juggernaut;
        jg.state.helmet = true;
        jg.state.helmetHpFraction = 0.65f;
        jg.state.health = 7200.0f;
        jg.state.maxHealth = 15000.0f; // > 6500 HP without 6500 clamp
        snap.enemies.push_back(jg);
    }
    for (int i = 4; i < 24; ++i) {
        PacketSnapshot::EnemyEntry ge;
        ge.index = static_cast<std::uint16_t>(i);
        ge.state.type = EnemyType::Soldier;
        ge.state.health = 100.0f;
        snap.enemies.push_back(ge);
    }
    // 3 active Sentry Guns with red target laser & aggro priority
    for (int i = 0; i < 3; ++i) {
        SentryState s;
        s.id = static_cast<std::uint16_t>(10 + i);
        s.ownerEngineer = 2;
        s.pos = {static_cast<float>(i) * 3.0f, 0.0f, 4.0f};
        s.yaw = 1.2f;
        s.pitch = -0.1f;
        s.health = 115.0f;
        s.healthMax = 130.0f;
        s.laserOn = true;
        s.laserEnd = {0.0f, 1.2f, -6.0f};
        s.targetPlayer = 1;
        s.prioPlayerId = 1;
        s.prioActive = true;
        s.deployFraction = 1.0f;
        snap.sentries.push_back(s);
    }

    const auto raw = packSnapshot(snap);
    MESSAGE("Boss co-op snapshot (4 mini-bosses + 20 enemies + 3 sentries + " << snap.teammates.size() << " teammates): " << raw.size()
                                                                         << " bytes");
    CHECK(raw.size() < 1350);

    PacketSnapshot out;
    REQUIRE(unpackSnapshot(raw.data(), raw.size(), out));
    CHECK(out.player.stunRemaining == doctest::Approx(0.48f).epsilon(0.03));
    CHECK(out.player.empRemaining == doctest::Approx(3.50f).epsilon(0.06));
    CHECK(out.player.sentryLockActive);
    REQUIRE(out.enemies.size() == 24);
    CHECK(out.enemies[0].state.type == EnemyType::Pyro);
    CHECK(out.enemies[0].state.tankIntact);
    CHECK(out.enemies[0].state.flameActive);
    CHECK(out.enemies[0].state.health == doctest::Approx(950.0f));
    CHECK(out.enemies[0].state.maxHealth == doctest::Approx(1600.0f));
    CHECK(out.enemies[1].state.type == EnemyType::Phantom);
    CHECK(out.enemies[1].state.katanaFraction == doctest::Approx(0.6f).epsilon(0.08));
    CHECK(out.enemies[1].state.teleportEffect > 0.7f);
    CHECK(out.enemies[1].state.health == doctest::Approx(340.0f));
    CHECK(out.enemies[1].state.maxHealth == doctest::Approx(680.0f));
    CHECK(out.enemies[2].state.type == EnemyType::Technician);
    CHECK(out.enemies[2].state.droneActive);
    CHECK(out.enemies[2].state.shieldFieldActive);
    CHECK(out.enemies[2].state.droneHpFraction == doctest::Approx(0.75f).epsilon(0.05));
    CHECK(out.enemies[2].state.health == doctest::Approx(610.0f));
    CHECK(out.enemies[2].state.maxHealth == doctest::Approx(850.0f));
    CHECK(out.enemies[3].state.type == EnemyType::Juggernaut);
    CHECK(out.enemies[3].state.helmet);
    CHECK(out.enemies[3].state.helmetHpFraction == doctest::Approx(0.65f).epsilon(0.01));
    CHECK(out.enemies[3].state.health == doctest::Approx(7200.0f));
    CHECK(out.enemies[3].state.maxHealth == doctest::Approx(15000.0f));
    REQUIRE(out.sentries.size() == 3);
    CHECK(out.sentries[0].id == 10);
    CHECK(out.sentries[0].laserOn);
    CHECK(out.sentries[0].prioActive);
    CHECK(out.sentries[0].prioPlayerId == 1);
    CHECK(out.sentries[0].targetPlayer == 1);
    CHECK(out.sentries[0].laserEnd.z == doctest::Approx(-6.0f).epsilon(0.02));

    // 3. v13: VEX 10-player co-op shield (> 6500 HP) is preserved untruncated in snapshot.
    {
        PacketSnapshot vexSnap;
        vexSnap.vex.active = true;
        vexSnap.vex.soldierIndex = 0;
        vexSnap.vex.phase = 2;
        vexSnap.vex.shieldActive = true;
        vexSnap.vex.health = 24000.0f;
        vexSnap.vex.healthMax = 39000.0f;
        vexSnap.vex.shield = 9850.0f;
        vexSnap.vex.shieldMax = 11700.0f;
        const auto vexRaw = packSnapshot(vexSnap);
        PacketSnapshot vexOut;
        REQUIRE(unpackSnapshot(vexRaw.data(), vexRaw.size(), vexOut));
        CHECK(vexOut.vex.shield == doctest::Approx(9850.0f));
        CHECK(vexOut.vex.shieldMax == doctest::Approx(11700.0f));
    }

    // 3b. Co-op snapshot with 3 flying shurikens stays under 1350 B MTU and transfers spin & kind cleanly.
    {
        PacketSnapshot shSnap = snap;
        if (shSnap.enemies.size() > 18) shSnap.enemies.resize(18);
        for (int k = 0; k < 3; ++k) {
            Grenade sh;
            sh.kind = GRENADE_SHURIKEN;
            sh.pos = {static_cast<float>(k - 1) * 0.6f, 1.35f, 3.0f};
            sh.vel = {static_cast<float>(k - 1) * 4.0f, -0.2f, -33.0f};
            sh.fromEnemy = true;
            sh.spin = 1.2f + static_cast<float>(k) * 0.9f;
            shSnap.grenades.push_back(sh);
        }
        const auto shRaw = packSnapshot(shSnap);
        MESSAGE("Boss co-op snapshot + 3 shurikens: " << shRaw.size() << " bytes");
        CHECK(shRaw.size() < 1350);
        PacketSnapshot shOut;
        REQUIRE(unpackSnapshot(shRaw.data(), shRaw.size(), shOut));
        REQUIRE(shOut.grenades.size() == 3);
        for (int k = 0; k < 3; ++k) {
            CHECK(shOut.grenades[static_cast<std::size_t>(k)].kind == GRENADE_SHURIKEN);
            CHECK(shOut.grenades[static_cast<std::size_t>(k)].fromEnemy);
            CHECK(shOut.grenades[static_cast<std::size_t>(k)].spin ==
                  doctest::Approx(1.2f + static_cast<float>(k) * 0.9f).epsilon(0.01));
        }
    }

    // 4. Bug #9: HVT mini-contract on mini-boss also updates SoldierState::maxHealth (solo & co-op).
    {
        Game s(buildIndustrialMap(), w, 909u);
        s.stopWaves();
        const int pyIdx = s.spawnEnemy(EnemyType::Pyro, {0.0f, 0.0f, 6.0f}, PI);
        REQUIRE(pyIdx >= 0);
        const float baseHp = s.state().soldiers[static_cast<std::size_t>(pyIdx)].health;
        const float hvtFactor = std::max(w->miniContract.hvtHpFactor, 1.0f);
        s.testSetMiniObjective(MiniContractKind::Hvt, s.state().soldiers[static_cast<std::size_t>(pyIdx)].figure.pos, pyIdx, 45.0f);
        const SoldierState& hvt = s.state().soldiers[static_cast<std::size_t>(pyIdx)];
        CHECK(hvt.health == doctest::Approx(baseHp * hvtFactor));
        CHECK(hvt.maxHealth == doctest::Approx(baseHp * hvtFactor));
        CHECK(hvt.maxHealth >= hvt.health);
    }
}

TEST_CASE("M2 Flamethrower (Special Weapon): core contract, flame stream, afterburn & fire field") {
    using namespace milly;
    const auto w = loadBossValues();

    CHECK(WEAPON_COUNT == 17);
    CHECK(std::string(weaponId(WeaponClass::Flamethrower)) == "flamethrower");
    CHECK(weaponFromId("flamethrower") == WeaponClass::Flamethrower);
    CHECK(isSpecialWeapon(WeaponClass::Flamethrower));
    CHECK(weaponCategory(WeaponClass::Flamethrower) == WeaponCategory::SpecialWeapons);
    CHECK(w->progress.weaponUnlockLevel[static_cast<int>(WeaponClass::Flamethrower)] >= 1);

    Loadout lo;
    lo.secondary = WeaponClass::Flamethrower;
    Game game(buildIndustrialMap(), w, 505, lo);
    game.stopWaves();
    game.setInvulnerable(true);
    const Vec3 playerPos{0.0f, 0.0f, -6.0f};
    const Vec3 enemyPos{0.0f, 0.0f, 0.5f};
    game.teleportPlayer(playerPos, 0.0f);
    const int gIdx = game.spawnEnemy(EnemyType::Armored, enemyPos, PI);
    REQUIRE(gIdx >= 0);
    game.setEnemiesStandStill(true);

    // Switch to secondary/special weapon (slot 2 -> key 2 = BTN_WEAPON_2).
    game.step({BTN_WEAPON_2, 0.0f, 0.0f});
    for (int t = 0; t < 60 && game.state().weapon.weaponClass != static_cast<int>(WeaponClass::Flamethrower); ++t) {
        game.step({});
    }
    REQUIRE(game.state().weapon.weaponClass == static_cast<int>(WeaponClass::Flamethrower));
    // Wait until draw is complete.
    for (int t = 0; t < 50; ++t) game.step({});

    const float hpBefore = game.state().soldiers[static_cast<std::size_t>(gIdx)].health;
    bool sawShot = false;
    bool sawFlameEvent = false;
    for (int t = 0; t < 30; ++t) {
        const Vec3 chest = game.state().soldiers[static_cast<std::size_t>(gIdx)].figure.pos + Vec3{0.0f, 1.0f, 0.0f};
        game.step(aimAtPoint(game, chest, BTN_FIRE));
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::Shot) sawShot = true;
            if (ev.kind == EventKind::PyroFlame && ev.value == static_cast<int>(WeaponClass::Flamethrower)) {
                sawFlameEvent = true;
            }
        }
    }
    CHECK(sawShot);
    CHECK(sawFlameEvent);
    CHECK(game.state().soldiers[static_cast<std::size_t>(gIdx)].health < hpBefore);
    CHECK(game.state().soldiers[static_cast<std::size_t>(gIdx)].burning > 0.0f);
    CHECK_FALSE(game.state().fireZones.empty());
    CHECK(game.state().fireZones[0].owner == 0);
}

TEST_CASE("Phase 1 Boss Technician EMP Overhaul: armor shock, sprint lock, laser/gadgets/C4/Claymore & sentry synergy") {
    using namespace milly;
    const auto w = loadBossValues();
    REQUIRE(w->technician.empRadius >= 7.9f);
    REQUIRE(w->technician.empDuration >= 5.9f);
    REQUIRE(w->technician.empArmorDamage == 55);
    REQUIRE(w->technician.empDamage == 25);
    REQUIRE(w->technician.empShockDuration >= 1.7f);
    REQUIRE(w->technician.empShockSpeedFactor < 0.8f);
    REQUIRE(w->technician.empSentryFactor <= 0.55f);

    // 1. EMP destroys placed C4 & Claymores in radius without explosion, turns off laser,
    //    cancels plate insertion, strips armor, and blocks sprint/slide/electronics.
    {
        Loadout lo;
        lo.primary = WeaponClass::AssaultRifle;
        lo.buildOf(WeaponClass::AssaultRifle) = buildFromText("side_rail=laser");
        lo.lethal = LethalKind::C4;
        lo.field = FieldUpgradeKind::AmmoBox;

        Game game(buildIndustrialMap(), w, 777, lo);
        game.stopWaves();
        game.setInvulnerable(false);
        game.healAndArmorFull();
        const float hpStart = game.state().player.health;
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.step({});
        REQUIRE(game.state().weapon.laserOn);

        // Throw C4 in front of player and let it stick.
        game.step({BTN_GRENADE, 0.0f, -0.25f});
        for (int t = 0; t < 120 && !game.state().player.hasC4Active; ++t) {
            game.step({0, 0.0f, -0.25f});
        }
        REQUIRE(game.state().player.hasC4Active);

        // Also place one Claymore inside EMP radius and one outside.
        WorldObject cmNear;
        cmNear.kind = WorldObjectKind::Claymore;
        cmNear.pos = {0.5f, 0.0f, 2.2f};
        cmNear.yaw = 0.0f;
        cmNear.owner = 0;
        cmNear.armRem = 0.0f;
        game.mutableState().worldObjects.push_back(cmNear);

        WorldObject cmFar = cmNear;
        cmFar.pos = {0.0f, 0.0f, w->technician.empRadius + 4.0f};
        game.mutableState().worldObjects.push_back(cmFar);
        REQUIRE(game.state().worldObjects.size() == 3);

        // Slightly reduce armor & start plate insertion.
        game.mutableState().player.armor = 100.0f;
        for (int t = 0; t < 6; ++t) {
            game.step({BTN_PLATE, 0.0f, 0.0f});
        }
        REQUIRE(game.state().player.plateRatio > 0.01f);

        // Detonate enemy EMP grenade right in front of player.
        Grenade emp;
        emp.kind = GRENADE_EMP;
        emp.fromEnemy = true;
        emp.pos = {0.0f, 0.35f, 1.4f};
        emp.resting = true;
        emp.fuse = 0.04f;
        game.mutableState().grenades.push_back(emp);

        bool sawEmpEvent = false;
        bool sawExplosion = false;
        for (int t = 0; t < 8 && !sawEmpEvent; ++t) {
            game.step({BTN_PLATE, 0.0f, 0.0f});
            for (const Event& ev : game.events()) {
                if (ev.kind == EventKind::EmpExplosion) sawEmpEvent = true;
                if (ev.kind == EventKind::Explosion) sawExplosion = true;
            }
        }
        CHECK(sawEmpEvent);
        CHECK_FALSE(sawExplosion); // C4/Claymore must NOT explode on EMP short-circuit!
        CHECK(game.state().player.empRemaining > 5.0f);
        CHECK(game.state().player.armor == doctest::Approx(45.0f).epsilon(0.5)); // 100 - 55
        CHECK(game.state().player.health == doctest::Approx(hpStart));
        CHECK(game.state().player.plateRatio == doctest::Approx(0.0f));
        CHECK_FALSE(game.state().weapon.laserOn);
        CHECK_FALSE(game.state().player.hasC4Active);
        REQUIRE(game.state().worldObjects.size() == 1);
        CHECK(game.state().worldObjects[0].pos.z > w->technician.empRadius + 2.0f);

        // Killstreaks, field equipment, ping, and C4 remote detonation are blocked under EMP.
        game.mutableState().player.streakReadyMask = 0x7u;
        game.step({BTN_STREAK_1, 0.0f, 0.0f});
        CHECK(game.state().waves.uavRemaining == doctest::Approx(0.0f));
        CHECK((game.state().player.streakReadyMask & 1u) == 1u);

        game.mutableState().player.fieldCharge = 1.0f;
        game.step({BTN_FIELD_UPGRADE, 0.0f, 0.0f});
        CHECK(game.state().worldObjects.size() == 1); // no Ammo Box placed

        game.step({BTN_PING, 0.0f, 0.0f});
        CHECK(game.state().pings.empty());

        game.mutableState().worldObjects.push_back(cmFar);
        game.mutableState().worldObjects.back().kind = WorldObjectKind::C4;
        game.mutableState().player.hasC4Active = true;
        game.step({BTN_DETONATE_C4, 0.0f, 0.0f});
        bool sawC4Detonate = false;
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::C4Detonate) sawC4Detonate = true;
        }
        CHECK_FALSE(sawC4Detonate);
        CHECK(game.state().player.hasC4Active);

        // During the 1.8 s EMP shock, sprint & slide are locked and walking is slowed.
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        for (int t = 0; t < 15; ++t) {
            game.step({BTN_FORWARD | BTN_SPRINT, 0.0f, 0.0f});
        }
        CHECK(game.state().player.sprintRatio == doctest::Approx(0.0f));
        game.step({BTN_FORWARD | BTN_SPRINT | BTN_CROUCH, 0.0f, 0.0f});
        CHECK_FALSE(game.state().player.sliding);

        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const Vec3 startShock = game.state().player.pos;
        for (int t = 0; t < 40; ++t) {
            game.step({BTN_FORWARD, 0.0f, 0.0f});
        }
        const float distShock = length(Vec3{game.state().player.pos.x - startShock.x, 0.0f,
                                            game.state().player.pos.z - startShock.z});

        // After shock expires (~1.9 s), full walk speed and sprint work again,
        // even though empRemaining (> 2 s) continues.
        for (int t = 0; t < 80; ++t) {
            game.step({});
        }
        CHECK(game.state().player.empRemaining > 2.0f);

        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const Vec3 startNormal = game.state().player.pos;
        for (int t = 0; t < 40; ++t) {
            game.step({BTN_FORWARD, 0.0f, 0.0f});
        }
        const float distNormal = length(Vec3{game.state().player.pos.x - startNormal.x, 0.0f,
                                             game.state().player.pos.z - startNormal.z});
        CHECK(distShock < distNormal * 0.80f);

        for (int t = 0; t < 25; ++t) {
            game.step({BTN_FORWARD | BTN_SPRINT, 0.0f, 0.0f});
        }
        CHECK(game.state().player.sprintRatio > 0.05f);
    }

    // 2. Without armor, EMP grenade deals 25 HP damage.
    {
        Game game(buildIndustrialMap(), w, 778);
        game.stopWaves();
        game.setInvulnerable(false);
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        game.mutableState().player.armor = 0.0f;
        game.mutableState().player.health = 100.0f;

        Grenade emp;
        emp.kind = GRENADE_EMP;
        emp.fromEnemy = true;
        emp.pos = {0.0f, 0.35f, 1.2f};
        emp.resting = true;
        emp.fuse = 0.03f;
        game.mutableState().grenades.push_back(emp);
        for (int t = 0; t < 5; ++t) game.step({});
        CHECK(game.state().player.empRemaining > 5.0f);
        CHECK(game.state().player.health == doctest::Approx(75.0f).epsilon(0.5));
    }

    // 3. Sentry synergy: EMP-jammed target is locked on & fired at significantly faster.
    {
        auto measureSentryTick = [&](bool withEmp) -> int {
            Game s(buildIndustrialMap(), w, 779);
            s.stopWaves();
            s.setInvulnerable(true);
            s.teleportPlayer({0.0f, 0.0f, -10.0f}, 0.0f);
            const int tIdx = s.spawnEnemy(EnemyType::Technician, {18.0f, 0.0f, 18.0f}, PI);
            REQUIRE(tIdx >= 0);
            const int seIdx = s.spawnSentryForTest(tIdx, {2.5f, 0.0f, -2.0f}, PI * 0.5f);
            REQUIRE(seIdx >= 0);
            s.setEnemiesStandStill(true);
            if (withEmp) s.testSetBossEffects(5.0f, 0.0f, false);
            for (int t = 0; t < 240; ++t) {
                s.step({});
                for (const Event& ev : s.events()) {
                    if (ev.kind == EventKind::SentryShot) return t;
                }
            }
            return 999;
        };
        const int noEmpTick = measureSentryTick(false);
        const int withEmpTick = measureSentryTick(true);
        REQUIRE(noEmpTick < 240);
        REQUIRE(withEmpTick < 240);
        CHECK(withEmpTick < noEmpTick - 10);
    }
}

TEST_CASE("Technician Sentry priority lock clears when out of LOS or deploying") {
    using namespace milly;
    const auto w = loadBossValues();

    Game game(buildIndustrialMap(), w, 881);
    game.stopWaves();
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);

    // Place player & Technician with a deployed Sentry in clear LOS in front of player spawn.
    const Vec3 origin = game.state().player.pos;
    game.teleportPlayer(origin, 0.0f);
    const int tIdx = game.spawnEnemy(EnemyType::Technician, origin + Vec3{0.0f, 0.0f, 10.0f}, PI);
    REQUIRE(tIdx >= 0);
    const int sIdx = game.spawnSentryForTest(tIdx, origin + Vec3{2.0f, 0.0f, 6.0f}, PI);
    REQUIRE(sIdx >= 0);

    // Shoot down the Technician's shield drone so the Sentry marks player 0 as priority target.
    bool exploded = false;
    for (int t = 0; t < 180 && !exploded; ++t) {
        const SoldierState& tk = game.state().soldiers[static_cast<std::size_t>(tIdx)];
        const Vec3 dc = computeTechnicianDrone(tk.figure).center;
        const Vec3 eye = game.state().player.pos + Vec3{0.0f, game.state().player.eyeHeight, 0.0f};
        const Vec3 d = dc - eye;
        const float f = std::max(std::hypot(d.x, d.z), 1.0e-4f);
        Input in{};
        in.yaw = std::atan2(d.x, d.z) - game.state().player.recoilYaw;
        in.pitch = std::clamp(std::atan2(d.y, f) - game.state().player.recoilPitch, -1.4f, 1.4f);
        in.buttons = BTN_FIRE | BTN_AIM;
        game.step(in);
        for (const Event& ev : game.events()) {
            if (ev.kind == EventKind::DroneExplosion && ev.value >= 0) exploded = true;
        }
    }
    REQUIRE(exploded);
    REQUIRE(game.state().sentries.size() == 1);
    CHECK(game.state().sentries[0].prioActive);
    CHECK(game.state().player.sentryLockActive);

    // Move player far out of range (> sentryRange) -> prioActive remains true, but sentryLockActive clears!
    game.teleportPlayer(origin + Vec3{0.0f, 0.0f, -60.0f}, 0.0f);
    game.step({});
    CHECK(game.state().sentries[0].prioActive);
    CHECK(game.state().sentries[0].targetPlayer == -1);
    CHECK_FALSE(game.state().player.sentryLockActive);

    // Move player back in range with clear LOS -> priority lock immediately re-engages.
    game.teleportPlayer(origin, 0.0f);
    game.step({});
    CHECK(game.state().sentries[0].targetPlayer == 0);
    CHECK(game.state().player.sentryLockActive);

    // While a Sentry is still deploying (deployFraction < 1), sentryLockActive must stay OFF.
    game.mutableState().sentries[0].deployFraction = 0.2f;
    game.step({});
    CHECK_FALSE(game.state().player.sentryLockActive);
}
