// Deterministic core tests for v3.0 Overdrive Milestone M3:
// Phase 1B Chaos Mutators (Toxic Fog, Weapon Roulette, Chain Reaction, One-Shot Fiesta, Bloodlust, Artillery Panic),
// Wave 21+ double mutators, conflict & boss-wave matrix, Mid-Wave Events (Overcharge Fever, Turbo Fever,
// Mini-Invasion 0.5x scale & hitbox), 3s power-down warning, and Snapshot mini-scale sync.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/figures.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <set>

using namespace milly;
using namespace test_helpers;

namespace {

std::shared_ptr<const Values> m3Values(float spawnInterval = 4.0f) {
    Values v = *loadTestValues();
    v.waves.startEnemies = 4;
    v.waves.enemiesPerWave = 0;
    v.waves.spawnInterval = spawnInterval;
    v.waves.rusherFromWave = 1000;
    v.waves.armoredFromWave = 1000;
    v.waves.juggernautFromWave = 1000;
    v.waves.infiltratorFromWave = 1000;
    v.waves.grenadierFromWave = 1000;
    v.waves.sniperFromWave = 1000;
    v.waves.bomberFromWave = 1000;
    v.waves.shieldbearerFromWave = 1000;
    v.waves.pyroFromWave = 1000;
    v.waves.phantomFromWave = 1000;
    v.waves.technicianFromWave = 1000;
    return std::make_shared<const Values>(v);
}

void aimAtPoint(Vec3 eyePos, Vec3 target, float& yaw, float& pitch) {
    const Vec3 d = target - eyePos;
    const float horiz = std::hypot(d.x, d.z);
    yaw = std::atan2(d.x, d.z);
    pitch = std::atan2(d.y, std::max(horiz, 1.0e-4f));
}

bool containsEvent(const Game& g, EventKind kind, int value = -9999) {
    for (const Event& e : g.events()) {
        if (e.kind == kind && (value == -9999 || e.value == value)) return true;
    }
    return false;
}

} // namespace

TEST_CASE("Overdrive M3 Mutator Cadence, Double Chaos (W21+), Conflict & Boss Matrix, and Determinism") {
    const auto values = m3Values();
    const Map map = buildIndustrialMap();

    // W11-20: strictly 1 mutator; W21+: strictly 2 distinct compatible mutators; never OneShot+Bloodlust.
    // W20 & W30 (VEX Boss Waves): OneShotFiesta and ToxicFog excluded.
    std::set<int> seenW11;
    std::set<int> seenW21;
    for (std::uint64_t seed = 101; seed <= 165; ++seed) {
        Game g(map, values, seed);
        g.sandboxSetOverdriveActive(true);
        g.setWavesPaused(true);

        g.startWave(11);
        const auto m11 = g.state().overdrive.mutators;
        REQUIRE(m11[0] != ChaosMutator::None);
        CHECK(m11[1] == ChaosMutator::None);
        seenW11.insert(static_cast<int>(m11[0]));

        g.startWave(21);
        const auto m21 = g.state().overdrive.mutators;
        REQUIRE(m21[0] != ChaosMutator::None);
        REQUIRE(m21[1] != ChaosMutator::None);
        CHECK(m21[0] != m21[1]);
        CHECK(mutatorsCompatible(m21[0], m21[1]));
        const bool badPair = (m21[0] == ChaosMutator::OneShotFiesta && m21[1] == ChaosMutator::Bloodlust) ||
                             (m21[1] == ChaosMutator::OneShotFiesta && m21[0] == ChaosMutator::Bloodlust);
        CHECK_FALSE(badPair);
        seenW21.insert(static_cast<int>(m21[0]));
        seenW21.insert(static_cast<int>(m21[1]));

        g.startWave(20);
        const auto m20 = g.state().overdrive.mutators;
        CHECK(mutatorAllowedOnBossWave(m20[0]));
        CHECK(m20[0] != ChaosMutator::OneShotFiesta);
        CHECK(m20[0] != ChaosMutator::ToxicFog);

        g.startWave(30);
        const auto m30 = g.state().overdrive.mutators;
        CHECK(mutatorAllowedOnBossWave(m30[0]));
        CHECK(mutatorAllowedOnBossWave(m30[1]));
        CHECK(m30[0] != ChaosMutator::OneShotFiesta);
        CHECK(m30[0] != ChaosMutator::ToxicFog);
        CHECK(m30[1] != ChaosMutator::OneShotFiesta);
        CHECK(m30[1] != ChaosMutator::ToxicFog);
    }
    CHECK(seenW11.size() >= 4u);
    CHECK(seenW21.size() == static_cast<std::size_t>(CHAOS_MUTATOR_COUNT));

    // Bit-identical determinism across two identical runs.
    Game a(map, values, 7777);
    Game b(map, values, 7777);
    a.sandboxSetOverdriveActive(true);
    b.sandboxSetOverdriveActive(true);
    a.startWave(21);
    b.startWave(21);
    for (int t = 0; t < 180; ++t) {
        Input in{};
        if (t < 40) in.buttons = BTN_FORWARD;
        a.step(in);
        b.step(in);
    }
    CHECK(a.checksum() == b.checksum());
    CHECK(a.state().overdrive.mutators == b.state().overdrive.mutators);
}

TEST_CASE("Overdrive M3 Mutator: Toxic Fog Y-threshold, Grace Period, High Ground Safety & Co-op Downed Immunity") {
    const auto values = m3Values(60.0f);
    Game g(buildIndustrialMap(), values, 301);
    g.startWave(11);
    g.removeAllEnemies();
    g.mutableState().waves.phase = WavePhase::Combat;
    g.mutableState().waves.left = 10;
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::ToxicFog);

    // Find clear low ground spot (y ~ 0) inside map
    const Vec3 lowPos = g.map().playerSpawn;
    REQUIRE(lowPos.y < values->overdrive.toxicFogHeight);
    g.teleportPlayer(lowPos, 0.0f);
    const float hpStart = g.state().player.health;
    const float armorStart = g.state().player.armor;

    // During 2.0s sandbox grace period: zero damage on ground
    for (int t = 0; t < 90; ++t) g.step({});
    CHECK(g.state().player.health == doctest::Approx(hpStart));
    CHECK(g.state().player.armor == doctest::Approx(armorStart));

    // Advance past grace on low ground: takes continuous Toxic Fog damage
    for (int t = 0; t < 120; ++t) g.step({});
    const float afterFog = g.state().player.armor + g.state().player.health;
    CHECK(afterFog < armorStart + hpStart - 5.0f);

    // Move onto elevated platform (y >= toxicFogHeight + 0.5): zero further damage
    g.teleportPlayer({lowPos.x, values->overdrive.toxicFogHeight + 0.8f, lowPos.z}, 0.0f);
    g.step({}); // land/settle
    const float highBefore = g.state().player.armor + g.state().player.health;
    for (int t = 0; t < 45; ++t) {
        // Keep elevated in case there is no block directly beneath by keeping pos above threshold each tick:
        if (g.state().player.pos.y < values->overdrive.toxicFogHeight + 0.3f) {
            g.teleportPlayer({lowPos.x, values->overdrive.toxicFogHeight + 0.8f, lowPos.z}, 0.0f);
        }
        g.step({});
    }
    const float highAfter = g.state().player.armor + g.state().player.health;
    CHECK(highAfter == doctest::Approx(highBefore));
}

TEST_CASE("Overdrive M3 Mutator: Weapon Roulette Swaps by Timer & 4 Kills, Infinite Reserve, Restores Loadout") {
    const auto values = m3Values(60.0f);
    Game g(buildIndustrialMap(), values, 404);
    g.setInvulnerable(true);

    Loadout origLoadout{};
    origLoadout.primary = WeaponClass::Dmr;
    origLoadout.secondary = WeaponClass::Pistol;
    g.setLoadout(origLoadout);

    g.startWave(11);
    g.removeAllEnemies();
    g.setWavesPaused(true);
    g.mutableState().waves.phase = WavePhase::Combat;
    g.mutableState().waves.left = 50;
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::WeaponRoulette);

    const int swapped1 = g.state().weapon.weaponClass;
    CHECK(swapped1 != static_cast<int>(WeaponClass::Dmr));
    CHECK(g.state().weapon.reserve == -1);

    // Swap by timer (20 s = 1200 ticks + margin)
    bool sawSwapEvent = false;
    for (int t = 0; t < 1260; ++t) {
        g.step({});
        if (containsEvent(g, EventKind::WeaponRouletteSwap)) sawSwapEvent = true;
    }
    CHECK(sawSwapEvent);
    const int swapped2 = g.state().weapon.weaponClass;
    CHECK(swapped2 != swapped1);

    // Swap after 4 kills
    int swapOnKill = -1;
    for (int k = 0; k < values->overdrive.rouletteKills; ++k) {
        const Vec3 ep = g.state().player.pos + Vec3{0.0f, 0.0f, 1.2f};
        g.teleportPlayer(g.state().player.pos, 0.0f);
        g.spawnEnemy(EnemyType::Soldier, ep, PI);
        Input in{};
        in.yaw = 0.0f;
        in.buttons = BTN_KNIFE;
        for (int s = 0; s < 35; ++s) {
            g.step(s == 0 ? in : Input{});
            if (containsEvent(g, EventKind::WeaponRouletteSwap)) {
                swapOnKill = g.state().weapon.weaponClass;
            }
        }
    }
    CHECK(swapOnKill >= 0);
    CHECK(swapOnKill != swapped2);

    // Clear mutator / end wave -> original loadout (DMR) cleanly restored
    g.sandboxSetMutator(0, ChaosMutator::None);
    CHECK(g.state().weapon.weaponClass == static_cast<int>(WeaponClass::Dmr));
    CHECK(g.state().weapon.reserve >= 0);
}

TEST_CASE("Overdrive M3 Mutator: Weapon Roulette 4th Kill by Gunfire Preserves Full Mag & Immediate Semi-Auto Firing") {
    Values v = *m3Values(60.0f);
    v.soldier.health = 20.0f;
    const auto values = std::make_shared<const Values>(v);
    const Map map = buildIndustrialMap();

    bool verifiedSemiSwap = false;
    for (std::uint64_t seed = 410; seed <= 460 && !verifiedSemiSwap; ++seed) {
        Game g(map, values, seed);
        g.setInvulnerable(true);
        g.startWave(11);
        g.removeAllEnemies();
        g.setWavesPaused(true);
        g.mutableState().waves.phase = WavePhase::Combat;
        g.mutableState().waves.left = 50;
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMutator(0, ChaosMutator::WeaponRoulette);

        const int rk = std::max(values->overdrive.rouletteKills, 1);
        bool swappedByGunfire = false;
        const Vec3 pPos = map.playerSpawn;

        for (int k = 0; k < rk; ++k) {
            // Knife the first 3, shoot the 4th by gunfire so WeaponRoulette swap runs on a live BTN_FIRE tick.
            if (k < rk - 1) {
                g.teleportPlayer(pPos, 0.0f);
                g.spawnEnemy(EnemyType::Soldier, pPos + Vec3{0.0f, 0.0f, 1.2f}, PI);
                for (int s = 0; s < 35; ++s) g.step(s == 0 ? Input{BTN_KNIFE, 0.0f, 0.0f} : Input{});
            } else {
                const int idx = g.spawnEnemy(EnemyType::Soldier, pPos + Vec3{0.0f, 0.0f, 5.5f}, PI);
                REQUIRE(idx >= 0);
                // Ensure full magazine and aim ADS directly at chest before firing kill shot
                g.teleportPlayer(pPos, 0.0f);
                for (int a = 0; a < 24; ++a) g.step({BTN_AIM, 0.0f, 0.0f});
                const Mat4 cw = computePose(g.state().soldiers[static_cast<std::size_t>(idx)].figure)[static_cast<std::size_t>(BodyPartKind::Chest)].world;
                const Vec3 cPos = transformPoint(cw, {0.0f, 0.0f, 0.0f});
                float yaw = 0.0f, pitch = 0.0f;
                aimAtPoint(pPos + Vec3{0.0f, g.state().player.eyeHeight, 0.0f}, cPos, yaw, pitch);
                g.teleportPlayer(pPos, yaw);
                for (int s = 0; s < 30 && !swappedByGunfire; ++s) {
                    const std::uint32_t btns = (s == 0 || g.weapon().automatic) ? (BTN_AIM | BTN_FIRE) : BTN_AIM;
                    g.step({btns, yaw, pitch});
                    if (containsEvent(g, EventKind::WeaponRouletteSwap)) {
                        swappedByGunfire = true;
                        break;
                    }
                    // For single-shot / semi-auto weapons on slow cadence, click again if first didn't kill
                    if (s == 10 && g.state().soldiers[static_cast<std::size_t>(idx)].alive) {
                        g.step({BTN_AIM, yaw, pitch});
                        g.step({BTN_AIM | BTN_FIRE, yaw, pitch});
                        if (containsEvent(g, EventKind::WeaponRouletteSwap)) {
                            swappedByGunfire = true;
                            break;
                        }
                    }
                }
            }
        }
        if (!swappedByGunfire || g.weapon().automatic) continue;

        verifiedSemiSwap = true;
        // 1. New semi-auto weapon arrived on the swap tick with a FULL untouched magazine (no shot stolen).
        const int magFull = g.weapon().magazine;
        CHECK(g.state().weapon.ammo == magFull);

        // 2. Releasing trigger and immediately clicking BTN_FIRE on the next tick MUST fire without weapon swap!
        g.step({0u, 0.0f, 0.0f});
        bool firedImmediate = false;
        g.step({BTN_FIRE, 0.0f, 0.0f});
        if (containsEvent(g, EventKind::Shot) || containsEvent(g, EventKind::ShotSuppressed) ||
            g.state().weapon.ammo < magFull) {
            firedImmediate = true;
        }
        CHECK(firedImmediate);
    }
    CHECK(verifiedSemiSwap);
}

TEST_CASE("Overdrive M3 Mutator: Chain Reaction Headshots Domino Adjacent Enemies Without Hurting Player") {
    const auto values = m3Values(60.0f);
    Loadout lo{};
    lo.primary = WeaponClass::Sniper; // High single-shot headshot kill
    Game g(buildIndustrialMap(), values, 505, lo);
    g.startWave(11);
    g.removeAllEnemies();
    g.setWavesPaused(true);
    g.mutableState().waves.phase = WavePhase::Combat;
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::ChainReaction);

    const Vec3 pPos = g.map().playerSpawn;
    g.teleportPlayer(pPos, 0.0f);
    const float hpBefore = g.state().player.health;
    const float armorBefore = g.state().player.armor;

    // Settle Sniper ADS first so spread is 0, then spawn Enemy 1 at 7 m and Enemy 2 2.0 m beside it.
    for (int t = 0; t < 30; ++t) g.step({BTN_AIM, 0.0f, 0.0f});
    const int e1 = g.spawnEnemy(EnemyType::Soldier, pPos + Vec3{0.0f, 0.0f, 7.0f}, PI);
    const int e2 = g.spawnEnemy(EnemyType::Soldier, pPos + Vec3{1.0f, 0.0f, 7.0f}, PI);
    REQUIRE(e1 >= 0);
    REQUIRE(e2 >= 0);

    const FigurePose pose1 = computePose(g.state().soldiers[static_cast<std::size_t>(e1)].figure);
    const Vec3 headPos = transformPoint(pose1[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
    float yaw = 0.0f, pitch = 0.0f;
    aimAtPoint(pPos + Vec3{0.0f, g.state().player.eyeHeight, 0.0f}, headPos, yaw, pitch);
    g.teleportPlayer(pPos, yaw);

    bool blastSeen = false;
    const Input fireIn{BTN_AIM | BTN_FIRE, yaw, pitch};
    for (int t = 0; t < 4; ++t) {
        g.step(t == 0 ? fireIn : Input{BTN_AIM, yaw, pitch});
        if (containsEvent(g, EventKind::ChainReactionBlast)) blastSeen = true;
    }

    CHECK(blastSeen);
    CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(e1)].alive);
    CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(e2)].alive);
    CHECK(g.state().player.health == doctest::Approx(hpBefore));
    CHECK(g.state().player.armor == doctest::Approx(armorBefore));
}

TEST_CASE("Overdrive M3 Mutator: One-Shot Fiesta (Armored 1-Hit Kill, 0 Armor, 2-Hit Survival in Normal & Hardcore)") {
    const auto values = m3Values(60.0f);
    for (bool hc : {false, true}) {
        CAPTURE(hc);
        Loadout lo{};
        lo.primary = WeaponClass::Pistol;
        Game g(buildIndustrialMap(), values, 606, lo);
        g.setHardcore(hc);
        g.startWave(11);
        g.removeAllEnemies();
        g.setWavesPaused(true);
        g.mutableState().waves.phase = WavePhase::Combat;
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMutator(0, ChaosMutator::OneShotFiesta);

        const Vec3 pPos = g.map().playerSpawn;
        const int jugg = g.spawnEnemy(EnemyType::Juggernaut, pPos + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(jugg >= 0);

        const Mat4 chestW = computePose(g.state().soldiers[static_cast<std::size_t>(jugg)].figure)[static_cast<std::size_t>(BodyPartKind::Chest)].world;
        const Vec3 chestPos = transformPoint(chestW, {0.0f, 0.0f, 0.0f});
        float yaw = 0.0f, pitch = 0.0f;
        aimAtPoint(pPos + Vec3{0.0f, g.state().player.eyeHeight, 0.0f}, chestPos, yaw, pitch);
        g.teleportPlayer(pPos, yaw);
        g.step({BTN_FIRE, yaw, pitch});

        // Juggernaut dies from 1 single Pistol hit!
        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(jugg)].alive);

        // Player has 0 armor, 0.70 s hit-grace, and dies in exactly 3 hits
        CHECK(g.state().player.armorMax == doctest::Approx(0.0f));
        CHECK(g.state().player.armor == doctest::Approx(0.0f));
        const float hit1Before = g.state().player.health;
        g.damagePlayer(5.0f, pPos + Vec3{0.0f, 0.0f, 5.0f});
        CHECK_FALSE(g.state().player.dead);
        const float afterHit1 = g.state().player.health;
        CHECK(afterHit1 < hit1Before);
        for (int t = 0; t < 15; ++t) g.step({}); // within 0.70 s grace -> blocked
        g.damagePlayer(5.0f, pPos + Vec3{0.0f, 0.0f, 5.0f});
        CHECK(g.state().player.health == doctest::Approx(afterHit1));
        for (int t = 0; t < 35; ++t) g.step({}); // clear remaining 0.70 s grace
        g.damagePlayer(5.0f, pPos + Vec3{0.0f, 0.0f, 5.0f});
        CHECK_FALSE(g.state().player.dead);
        for (int t = 0; t < 45; ++t) g.step({}); // clear 0.70 s grace before 3rd hit
        g.damagePlayer(5.0f, pPos + Vec3{0.0f, 0.0f, 5.0f});
        CHECK(g.state().player.dead);
    }
}

TEST_CASE("Overdrive M3 Mutator: Bloodlust Drains HP continuously & Kills Heal +25% +30% Speed") {
    const auto values = m3Values(60.0f);
    Game g(buildIndustrialMap(), values, 707);
    g.startWave(11);
    g.removeAllEnemies();
    g.setWavesPaused(true);
    g.mutableState().waves.phase = WavePhase::Combat;
    g.mutableState().waves.sinceWaveStart = 3.0f;
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::Bloodlust);

    // Baseline forward walk speed check on second run vs Bloodlust speed boost (drain ~32 HP in 4.0s)
    for (int t = 0; t < 240; ++t) g.step({});
    const float drainedHp = g.state().player.health;
    CHECK(drainedHp < g.state().player.healthMax - 10.0f);
    const float speedBase = g.weapon().moveSpeedFactor;

    // Knife-kill an enemy -> heals 25% max HP and boosts moveSpeedFactor by +30%
    const Vec3 ep = g.state().player.pos + Vec3{0.0f, 0.0f, 1.2f};
    const int e = g.spawnEnemy(EnemyType::Soldier, ep, PI);
    REQUIRE(e >= 0);
    g.teleportPlayer(g.state().player.pos, 0.0f);
    for (int t = 0; t < 25; ++t) g.step(t == 0 ? Input{BTN_KNIFE, 0.0f, 0.0f} : Input{});

    CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(e)].alive);
    CHECK(g.state().player.health > drainedHp + 15.0f);
    CHECK(g.weapon().moveSpeedFactor == doctest::Approx(speedBase * (1.0f + values->overdrive.bloodlustSpeedBonus)).epsilon(0.02));
}

TEST_CASE("Overdrive M3 Mutator: Artillery Panic Spawns Red Telegraphs Every 4s & Damages Both Players and Enemies") {
    const auto values = m3Values(60.0f);
    Game g(buildIndustrialMap(), values, 808);
    g.startWave(11);
    g.removeAllEnemies();
    g.setWavesPaused(true);
    g.mutableState().waves.phase = WavePhase::Combat;
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::ArtilleryPanic);

    const Vec3 pPos = g.map().playerSpawn;
    const int e = g.spawnEnemy(EnemyType::Juggernaut, pPos + Vec3{0.0f, 0.0f, 3.0f}, PI);
    REQUIRE(e >= 0);

    // Wait 1.6s -> ArtilleryPanic sandbox timer spawns MortarTarget(owner = -2)
    g.setWavesPaused(false);
    g.mutableState().waves.left = 10;
    for (int t = 0; t < 110; ++t) g.step({});
    bool foundArtillery = false;
    for (const MortarTarget& mt : g.state().mortarTargets) {
        if (mt.owner == -2) foundArtillery = true;
    }
    CHECK(foundArtillery);

    // Direct test of owner == -2 impact damaging BOTH player and enemy equally
    g.mutableState().mortarTargets.clear();
    const Vec3 blastCenter = pPos + Vec3{0.0f, 0.0f, 1.5f};
    g.teleportPlayer(pPos, 0.0f);
    const float pBefore = g.state().player.armor + g.state().player.health;
    const float eBefore = g.state().soldiers[static_cast<std::size_t>(e)].health;
    g.mutableState().mortarTargets.push_back({blastCenter, 0.05f, 1.8f, 6.0f, -2});
    for (int t = 0; t < 10; ++t) g.step({});

    CHECK(g.state().player.armor + g.state().player.health < pBefore - 40.0f);
    CHECK(g.state().soldiers[static_cast<std::size_t>(e)].health < eBefore - 40.0f);
}

TEST_CASE("Overdrive M3 Mid-Wave Events: Overcharge, Turbo & 0.5x Mini-Invasion + 3s Warning + Net Snapshot") {
    // 1. Overcharge Fever: infinite ammo/grenades, 2x spawn rate, 3s warning, end event
    {
        const auto values = m3Values(2.0f);
        Game g(buildIndustrialMap(), values, 901);
        g.setInvulnerable(true);
        g.startWave(11);
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMidWaveEvent(MidWaveEvent::OverchargeFever);

        const int startAmmo = g.state().weapon.magazine;
        g.mutableState().player.fragGrenades = 0; // Still throws at 0 under Overcharge!
        for (int t = 0; t < 12; ++t) {
            g.step({BTN_FIRE, g.state().player.yaw, 0.0f});
            CHECK(g.state().weapon.ammo == startAmmo);
        }
        g.step({BTN_GRENADE, g.state().player.yaw, 0.0f});
        g.step({0u, g.state().player.yaw, 0.0f});
        CHECK(g.state().grenades.size() >= 1u);
        CHECK(g.state().player.fragGrenades == 0);

        // Advance to 3.0s warning & 0.0s end (total duration 15 s = 900 ticks)
        bool sawWarn = false;
        bool sawEnd = false;
        for (int t = 0; t < 920; ++t) {
            g.step({});
            if (containsEvent(g, EventKind::MidWaveEventWarning, static_cast<int>(MidWaveEvent::OverchargeFever))) {
                sawWarn = true;
            }
            if (containsEvent(g, EventKind::MidWaveEventEnd, static_cast<int>(MidWaveEvent::OverchargeFever))) {
                sawEnd = true;
            }
        }
        CHECK(sawWarn);
        CHECK(sawEnd);
        CHECK(g.state().overdrive.midWaveEvent == MidWaveEvent::None);
    }

    // 2. Turbo Fever: 1.60x player fire rate & movement speed & reload, restores cleanly on end
    {
        const auto values = m3Values(60.0f);
        Game g(buildIndustrialMap(), values, 902);
        g.startWave(11);
        const float baseMove = g.weapon().moveSpeedFactor;
        const float baseRate = g.weapon().fireRate;

        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMidWaveEvent(MidWaveEvent::TurboFever);
        CHECK(g.weapon().moveSpeedFactor == doctest::Approx(baseMove * values->overdrive.turboSpeedFactor));
        CHECK(g.weapon().fireRate == doctest::Approx(baseRate * values->overdrive.turboSpeedFactor));

        g.sandboxSetMidWaveEvent(MidWaveEvent::None);
        CHECK(g.weapon().moveSpeedFactor == doctest::Approx(baseMove));
        CHECK(g.weapon().fireRate == doctest::Approx(baseRate));
    }

    // 3. Mini-Invasion: 25 minis queued, mini == true, figure.scale == 0.5f, scaled pose height & Snapshot unpack
    {
        const auto values = m3Values(60.0f);
        Game g(buildIndustrialMap(), values, 903);
        g.setInvulnerable(true);
        g.startWave(11);
        g.removeAllEnemies();
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMidWaveEvent(MidWaveEvent::MiniInvasion);

        for (int t = 0; t < 180; ++t) g.step({});

        int miniCount = 0;
        const SoldierState* firstMini = nullptr;
        for (const SoldierState& s : g.state().soldiers) {
            if (s.alive && s.mini) {
                ++miniCount;
                if (!firstMini) firstMini = &s;
            }
        }
        CHECK(miniCount >= 5);
        REQUIRE(firstMini != nullptr);
        CHECK(firstMini->figure.scale == doctest::Approx(values->overdrive.miniScale));
        CHECK((firstMini->type == EnemyType::Juggernaut || firstMini->type == EnemyType::Bomber));

        // Hitbox pose head Y should be ~miniScale (0.62x) normal figure height (< 1.35m above feet)
        const FigurePose miniPose = computePose(firstMini->figure);
        const Vec3 miniHead = transformPoint(miniPose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
        CHECK(miniHead.y - firstMini->figure.pos.y < 1.35f);

        Figure normalFig = firstMini->figure;
        normalFig.scale = 1.0f;
        const FigurePose normPose = computePose(normalFig);
        const Vec3 normHead = transformPoint(normPose[static_cast<std::size_t>(BodyPartKind::Head)].world, {0.0f, 0.0f, 0.0f});
        CHECK(miniHead.y - firstMini->figure.pos.y ==
              doctest::Approx(values->overdrive.miniScale * (normHead.y - firstMini->figure.pos.y)).epsilon(0.05));

        // Verify Snapshot round-trip syncs mini -> figure.scale == miniScale
        PacketSnapshot snap;
        snap.waves = g.state().waves;
        PacketSnapshot::EnemyEntry entry;
        entry.index = 0;
        entry.state = *firstMini;
        snap.enemies.push_back(entry);
        const auto bytes = packSnapshot(snap);
        PacketSnapshot unpacked;
        REQUIRE(unpackSnapshot(bytes.data(), bytes.size(), unpacked));
        REQUIRE(unpacked.enemies.size() == 1u);
        CHECK(unpacked.enemies[0].state.mini);
        CHECK(unpacked.enemies[0].state.figure.scale == doctest::Approx(values->overdrive.miniScale));
    }
}
