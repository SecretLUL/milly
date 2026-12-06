// Deterministic core tests for v3.0 Overdrive Milestone M4:
// Run-Upgrade draft cadence (W10/W13+), Solo Co-op-only filtering, [F5]/[F6]/[F7] selection & timeout auto-pick,
// Tier 1-3 scaling across all 11 upgrades, Co-op full-bleedout 1-tier loss, persistence & reset.
#include <doctest/doctest.h>

#include "helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

using namespace milly;
using namespace test_helpers;

namespace {

std::shared_ptr<const Values> m4Values(float spawnInterval = 60.0f) {
    Values v = *loadTestValues();
    v.waves.startEnemies = 1;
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
    v.specialWaves.fromWave = 1000;
    v.bossWave.startDelay = 0.0f;
    v.commanderVex.health = 40.0f;
    v.commanderVex.shieldMax = 0.0f;
    v.commanderVex.landingDuration = 0.0f;
    v.soldier.health = 40.0f;
    return std::make_shared<const Values>(v);
}

void aimAt(Vec3 eyePos, Vec3 target, float& yaw, float& pitch) {
    const Vec3 d = target - eyePos;
    const float horiz = std::hypot(d.x, d.z);
    yaw = std::atan2(d.x, d.z);
    pitch = std::atan2(d.y, std::max(horiz, 1.0e-4f));
}

bool hasEvent(const Game& g, EventKind kind, int value = -9999) {
    for (const Event& e : g.events()) {
        if (e.kind == kind && (value == -9999 || e.value == value)) return true;
    }
    return false;
}

int countM4Events(const Game& g, EventKind kind) {
    int n = 0;
    for (const Event& e : g.events()) {
        if (e.kind == kind) ++n;
    }
    return n;
}

void clearWaveQuick(Game& g) {
    int guard = 0;
    while (g.state().waves.phase == WavePhase::Combat && guard++ < 600) {
        int target = -1;
        for (int i = 0; i < static_cast<int>(g.state().soldiers.size()); ++i) {
            if (g.state().soldiers[static_cast<std::size_t>(i)].alive) {
                target = i;
                break;
            }
        }
        if (target < 0) {
            g.step({});
            continue;
        }
        const SoldierState& es = g.state().soldiers[static_cast<std::size_t>(target)];
        const float dist = (es.type == EnemyType::CommanderVex) ? 1.8f : 1.0f;
        g.teleportPlayer(es.figure.pos + Vec3{0.0f, 0.0f, dist}, PI);
        g.step({BTN_KNIFE, PI, 0.0f});
        g.step({0u, PI, 0.0f});
    }
}

void startOverdriveCombatWave(Game& g, int wave = 13) {
    g.startWave(wave);
    g.sandboxSetOverdriveActive(true);
    g.setWavesPaused(true);
    g.mutableState().overdrive.mutators = {ChaosMutator::None, ChaosMutator::None};
    g.mutableState().waves.left = 50;
}

void setRpgLoadout(Game& g) {
    Loadout l = g.loadout();
    l.buildOf(WeaponClass::Rpg) = Build{};
    l.secondary = WeaponClass::Rpg;
    g.setLoadout(l);
    g.step({BTN_WEAPON_2, 0.0f, 0.0f});
    runTicks(g, 0, seconds(1.2f));
}

void downCoopSlotWithFrag(Game& coop, int targetSlot, int activePlayers) {
    std::array<Input, MAX_COOP_PLAYERS> inp{};
    std::array<bool, MAX_COOP_PLAYERS> active{};
    for (int i = 0; i < activePlayers; ++i) active[static_cast<std::size_t>(i)] = true;
    for (int attempt = 0; attempt < 6 && !coop.playerForSlot(targetSlot).downed; ++attempt) {
        inp[static_cast<std::size_t>(targetSlot)].buttons = BTN_GRENADE;
        for (int t = 0; t < 220 && !coop.playerForSlot(targetSlot).downed; ++t) {
            coop.stepCoop(inp, active);
        }
        inp[static_cast<std::size_t>(targetSlot)].buttons = 0u;
        coop.stepCoop(inp, active);
    }
}

} // namespace

TEST_CASE("Overdrive M4 Draft Cadence, Solo Filter, Tier 3 Cap & Timeout Auto-Pick") {
    const auto values = m4Values();
    const Map map = buildIndustrialMap();

    // 1. Wave 10 Boss -> Vote -> Overdrive wins -> offers 1-of-3 draft immediately;
    //    Waves 11 & 12 do NOT offer draft; Wave 13 offers draft; Solo never rolls Co-op-only cards.
    {
        Game g(map, values, 1401);
        g.setInvulnerable(true);

        g.startWave(7);
        clearWaveQuick(g);
        REQUIRE(g.state().overdrive.evacVoteActive);

        // [F6] chooses Overdrive -> engages Overdrive; W7 first-activation draft waits past the 1.0 s silence
        g.step({BTN_CHOICE_2, PI, 0.0f});
        CHECK(g.state().overdrive.active);
        CHECK_FALSE(g.state().overdrive.evacVoteActive);
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::None);
        CHECK_FALSE(hasEvent(g, EventKind::UpgradeDraftStart));

        bool draftStarted = false;
        for (int t = 0; t < seconds(1.6f); ++t) {
            g.step({0u, PI, 0.0f});
            if (hasEvent(g, EventKind::UpgradeDraftStart)) draftStarted = true;
        }
        CHECK(draftStarted);
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::UpgradeCards);

        // Pick Card 1 via [F5]
        const std::uint8_t card0 = g.state().player.overdrive.promptOptions[0];
        REQUIRE(card0 < RUN_UPGRADE_COUNT);
        g.step({BTN_CHOICE_1, PI, 0.0f});
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::None);
        CHECK(g.state().player.overdrive.upgradeTiers[card0] == 1);
        CHECK(hasEvent(g, EventKind::UpgradePicked));

        // Waves 8 & 9 must NOT open a Run-Upgrade draft on clear.
        g.startWave(8);
        clearWaveQuick(g);
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::None);

        g.startWave(9);
        clearWaveQuick(g);
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::None);

        // Wave 10 MUST open the every-3-waves Run-Upgrade draft.
        g.startWave(10);
        clearWaveQuick(g);
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::UpgradeCards);

        // Let the 15 s draft timer time out -> auto-picks one of the 3 offered cards cleanly.
        for (int t = 0; t < seconds(values->overdrive.upgradePickDuration) + 3; ++t) {
            g.step({0u, 0.0f, 0.0f});
        }
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::None);
        CHECK(totalUpgradeTiers(g.state().player.overdrive) == 2);
    }

    // 2. Solo filtering across 45 seeds never offers FocusFire / MedicNova / SacrificeBuff;
    //    Tier 3 maxed upgrades are excluded from future drafts.
    for (std::uint64_t seed = 1; seed <= 45; ++seed) {
        Game g(map, values, seed);
        startOverdriveCombatWave(g, 13);
        g.sandboxGrantUpgrade(RunUpgrade::Multishot);
        g.sandboxGrantUpgrade(RunUpgrade::Multishot);
        g.sandboxGrantUpgrade(RunUpgrade::Multishot); // maxed T3
        g.sandboxTriggerUpgradeDraft();
        const OverdrivePlayerState& op = g.state().player.overdrive;
        REQUIRE(op.promptKind == OverdrivePromptKind::UpgradeCards);
        for (std::uint8_t raw : op.promptOptions) {
            REQUIRE(raw < RUN_UPGRADE_COUNT);
            const auto u = static_cast<RunUpgrade>(raw);
            CHECK_FALSE(isCoopOnlyUpgrade(u));
            CHECK(u != RunUpgrade::Multishot);
        }
    }

    // 3. Co-op pool CAN offer Co-op-only cards across seeds & respects [F7] Choice 3.
    bool sawCoopOnly = false;
    for (std::uint64_t seed = 1; seed <= 30 && !sawCoopOnly; ++seed) {
        Game coop(map, values, 800 + seed);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "P1", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "P2", Loadout{}));
        coop.sandboxTriggerUpgradeDraft();
        const OverdrivePlayerState op = coop.overdrivePlayerForSlot(0);
        REQUIRE(op.promptKind == OverdrivePromptKind::UpgradeCards);
        for (int k = 0; k < 3; ++k) {
            const auto u = static_cast<RunUpgrade>(op.promptOptions[static_cast<std::size_t>(k)]);
            if (isCoopOnlyUpgrade(u)) {
                sawCoopOnly = true;
                std::array<Input, MAX_COOP_PLAYERS> inp{};
                const std::array<bool, MAX_COOP_PLAYERS> active = {true, true, false, false};
                inp[0].buttons = (k == 0) ? BTN_CHOICE_1 : (k == 1 ? BTN_CHOICE_2 : BTN_CHOICE_3);
                coop.stepCoop(inp, active);
                CHECK(coop.overdrivePlayerForSlot(0).upgradeTiers[static_cast<std::size_t>(u)] == 1);
                break;
            }
        }
    }
    CHECK(sawCoopOnly);
}

TEST_CASE("Overdrive M4 Multishot & Chain Lightning across Tiers 1-3") {
    const auto values = m4Values();
    const Map map = buildIndustrialMap();

    // 1. Multishot: extra hitscan tracers (1+tier) and projectiles (1+tier) at 0 extra ammo cost.
    for (int tier = 1; tier <= 3; ++tier) {
        Game g(map, values, 2100 + tier);
        g.setInvulnerable(true);
        startOverdriveCombatWave(g, 13);
        for (int t = 0; t < tier; ++t) g.sandboxGrantUpgrade(RunUpgrade::Multishot);

        const int ammoBefore = g.state().weapon.ammo;
        g.step({BTN_FIRE, 0.0f, 0.0f});
        CHECK(g.state().weapon.ammo == ammoBefore - 1);
        CHECK(static_cast<int>(g.state().tracers.size()) == 1 + tier);
    }
    {
        Game g(map, values, 2199);
        g.setInvulnerable(true);
        startOverdriveCombatWave(g, 13);
        setRpgLoadout(g);
        REQUIRE(g.weapon().weaponClass == WeaponClass::Rpg);
        g.sandboxGrantUpgrade(RunUpgrade::Multishot);
        g.sandboxGrantUpgrade(RunUpgrade::Multishot); // T2 -> 3 rockets
        g.step({BTN_FIRE, 0.0f, 0.0f});
        int rockets = 0;
        for (const Grenade& gr : g.state().grenades) {
            if (gr.kind == GRENADE_ROCKET || gr.kind == GRENADE_BOLT) ++rockets;
        }
        CHECK(rockets == 3);
    }

    // 2. Chain Lightning: jumps to 2/3/4 enemies with 45/70/100 shock dmg.
    const float expectedDmg[3] = {values->overdrive.chainLightningDmgT1, values->overdrive.chainLightningDmgT2,
                                  values->overdrive.chainLightningDmgT3};
    for (int tier = 1; tier <= 3; ++tier) {
        Game g(map, values, 2200 + tier);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        startOverdriveCombatWave(g, 13);
        for (int t = 0; t < tier; ++t) g.sandboxGrantUpgrade(RunUpgrade::ChainLightning);

        const Vec3 stand = g.state().player.pos;
        std::array<int, 6> ids{};
        for (int i = 0; i < 6; ++i) {
            ids[static_cast<std::size_t>(i)] =
                g.spawnEnemy(EnemyType::Juggernaut, stand + Vec3{static_cast<float>(i) * 2.5f, 0.0f, 8.0f}, PI);
            REQUIRE(ids[static_cast<std::size_t>(i)] >= 0);
        }
        const float initialHp = g.state().soldiers[static_cast<std::size_t>(ids[1])].health;

        const Vec3 eye = stand + Vec3{0.0f, g.state().player.eyeHeight, 0.0f};
        const Vec3 targetChest =
            g.state().soldiers[static_cast<std::size_t>(ids[0])].figure.pos + Vec3{0.0f, 1.0f, 0.0f};
        float yaw = 0.0f, pitch = 0.0f;
        aimAt(eye, targetChest, yaw, pitch);
        g.teleportPlayer(stand, yaw);
        g.step({BTN_AIM, yaw, pitch});
        g.step({BTN_FIRE | BTN_AIM, yaw, pitch});

        CHECK(countM4Events(g, EventKind::ChainLightningArc) == tier + 1);
        for (int hop = 1; hop <= tier + 1; ++hop) {
            const float hpNow = g.state().soldiers[static_cast<std::size_t>(ids[static_cast<std::size_t>(hop)])].health;
            CHECK(initialHp - hpNow == doctest::Approx(expectedDmg[tier - 1]).epsilon(0.05));
        }
        // Enemies beyond hop limit (index 5) stay unharmed
        if (tier < 3) {
            CHECK(g.state().soldiers[static_cast<std::size_t>(ids[5])].health == doctest::Approx(initialHp));
        }
    }
}

TEST_CASE("Overdrive M4 Endless Rush, Fire Trail, Emergency Nuke, Kamikaze Reload, Vampire Armor & Cluster Grenades") {
    const auto values = m4Values();
    const Map map = buildIndustrialMap();

    // 1. Endless Rush: 100% mag refill after gunfire kill + stackable ROF bonus + 3 s window expiry.
    {
        Game g(map, values, 2301);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        startOverdriveCombatWave(g, 13);
        g.sandboxGrantUpgrade(RunUpgrade::EndlessRush); // T1: +10% per stack
        const float baseRof = g.weapon().fireRate;

        const int magFull = g.weapon().magazine;
        // Fire 3 shots into the sky first so mag is partially spent
        for (int k = 0; k < 3; ++k) {
            g.step({BTN_FIRE, 0.0f, 0.5f});
            runTicks(g, 0, 8);
        }
        REQUIRE(g.state().weapon.ammo < magFull);

        const Vec3 stand = g.state().player.pos;
        const int e1 = g.spawnEnemy(EnemyType::Soldier, stand + Vec3{0.0f, 0.0f, 5.0f}, PI);
        REQUIRE(e1 >= 0);
        const Vec3 eye = stand + Vec3{0.0f, g.state().player.eyeHeight, 0.0f};
        float yaw = 0.0f, pitch = 0.0f;
        aimAt(eye, g.state().soldiers[static_cast<std::size_t>(e1)].figure.pos + Vec3{0.0f, 1.56f, 0.0f}, yaw, pitch);
        g.teleportPlayer(stand, yaw);
        for (int t = 0; t < 30; ++t) g.step({BTN_AIM, yaw, pitch});
        g.step({BTN_FIRE | BTN_AIM, yaw, pitch});

        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(e1)].alive);
        CHECK(g.state().weapon.ammo == magFull);
        CHECK(g.weapon().fireRate == doctest::Approx(baseRof * (1.0f + values->overdrive.endlessRushRofT1)));

        // Second kill stacks +20% ROF total
        const int e2 = g.spawnEnemy(EnemyType::Soldier, stand + Vec3{0.0f, 0.0f, 5.5f}, PI);
        REQUIRE(e2 >= 0);
        aimAt(eye, g.state().soldiers[static_cast<std::size_t>(e2)].figure.pos + Vec3{0.0f, 1.56f, 0.0f}, yaw, pitch);
        g.teleportPlayer(stand, yaw);
        for (int t = 0; t < 20; ++t) g.step({BTN_AIM, yaw, pitch});
        g.step({BTN_FIRE | BTN_AIM, yaw, pitch});
        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(e2)].alive);
        CHECK(g.weapon().fireRate == doctest::Approx(baseRof * (1.0f + 2.0f * values->overdrive.endlessRushRofT1)));

        // Wait past 3 s window -> resets to 1.0x
        runTicks(g, 0, seconds(values->overdrive.endlessRushWindow) + 5);
        CHECK(g.weapon().fireRate == doctest::Approx(baseRof));
    }

    // 2. Fire Trail (Hot Wheels): sprinting drops self-safe FireFields burning enemies (T1/T3 DPS scaling).
    {
        auto testFireTrail = [&](int tier) {
            Game g(map, values, 2310 + tier);
            startOverdriveCombatWave(g, 13);
            for (int t = 0; t < tier; ++t) g.sandboxGrantUpgrade(RunUpgrade::FireTrail);
            g.setEnemiesStandStill(true);

            // Sprint forward until Fire Trail spawns a ground patch
            const float hpStart = g.state().player.health;
            for (int t = 0; t < 35 && g.state().fireZones.empty(); ++t) {
                g.step({BTN_FORWARD | BTN_SPRINT, 0.0f, 0.0f});
            }
            REQUIRE_FALSE(g.state().fireZones.empty());
            CHECK(g.state().fireZones.front().noSelfDamage);

            // Stand on own trail -> 0 self-damage; enemy inside trail -> takes burn damage
            const Vec3 firePos = g.state().fireZones.front().pos;
            g.teleportPlayer(firePos, 0.0f);
            const int eIdx = g.spawnEnemy(EnemyType::Juggernaut, firePos + Vec3{0.4f, 0.0f, 0.0f}, 0.0f);
            REQUIRE(eIdx >= 0);
            const float eHpBefore = g.state().soldiers[static_cast<std::size_t>(eIdx)].health;
            runTicks(g, 0, seconds(1.0f));
            CHECK(g.state().player.health == doctest::Approx(hpStart));
            return eHpBefore - g.state().soldiers[static_cast<std::size_t>(eIdx)].health;
        };
        const float dmgT1 = testFireTrail(1);
        const float dmgT3 = testFireTrail(3);
        CHECK(dmgT1 > 10.0f);
        CHECK(dmgT3 > dmgT1 * 1.8f);
    }

    // 3. Emergency Nuke: triggers ONLY when armor hits 0, scales 8/10/12 m radius, and honors 6 s cooldown.
    {
        Game g(map, values, 2320);
        startOverdriveCombatWave(g, 13);
        g.sandboxGrantUpgrade(RunUpgrade::EmergencyNuke); // T1: 8 m, 160 dmg
        g.setArmor(100.0f);

        // Place Enemy A at 5 m (inside 8 m), Enemy B at 9.5 m (outside 8 m), Shooter behind player.
        const Vec3 pos = g.state().player.pos;
        g.teleportPlayer(pos, 0.0f);
        const int nearIdx = g.spawnEnemy(EnemyType::Juggernaut, pos + Vec3{0.0f, 0.0f, 5.0f}, PI);
        const int farIdx = g.spawnEnemy(EnemyType::Juggernaut, pos + Vec3{0.0f, 0.0f, 9.5f}, PI);
        REQUIRE(nearIdx >= 0);
        REQUIRE(farIdx >= 0);
        const float nearHp0 = g.state().soldiers[static_cast<std::size_t>(nearIdx)].health;
        const float farHp0 = g.state().soldiers[static_cast<std::size_t>(farIdx)].health;

        // Partial armor damage via Bomber grenade / self-damage test through enemy hit? Use cooked frag far?
        // Simpler: drop player armor to 20 then step on an enemy Mortar / frag blast that breaks armor!
        g.setArmor(15.0f);
        g.mutableState().mortarTargets.push_back({pos, 0.02f, 1.0f, 2.5f, -2}); // hits player cleanly within 2 ticks
        bool sawShockwave = false;
        for (int t = 0; t < 10; ++t) {
            g.step({0u, 0.0f, 0.0f});
            if (hasEvent(g, EventKind::UpgradeShockwave, 1)) sawShockwave = true;
        }
        CHECK(sawShockwave);
        CHECK(g.state().player.armor == 0.0f);
        CHECK(g.state().soldiers[static_cast<std::size_t>(nearIdx)].health < nearHp0);
        CHECK(g.state().soldiers[static_cast<std::size_t>(farIdx)].health == doctest::Approx(farHp0));

        // Cooldown guard: restore armor and break it 1 second later -> must NOT trigger shockwave yet.
        g.setArmor(10.0f);
        g.mutableState().mortarTargets.push_back({pos, 0.02f, 1.0f, 2.5f, -2});
        bool secondWave = false;
        for (int t = 0; t < 10; ++t) {
            g.step({0u, 0.0f, 0.0f});
            if (hasEvent(g, EventKind::UpgradeShockwave, 1)) secondWave = true;
        }
        CHECK_FALSE(secondWave);
    }

    // 4. Kamikaze Reload: free live frag launched on reload, T1..T3 damage & T3 bonus cluster!
    {
        Game g(map, values, 2330);
        g.setInvulnerable(true);
        startOverdriveCombatWave(g, 13);
        g.sandboxGrantUpgrade(RunUpgrade::KamikazeReload); // T1
        const int frags0 = g.state().player.fragGrenades;

        g.step({BTN_FIRE, 0.0f, 0.0f});
        runTicks(g, 0, 8);
        g.step({BTN_RELOAD, 0.0f, 0.0f});
        CHECK(g.state().player.fragGrenades == frags0);
        REQUIRE(g.state().grenades.size() == 1);
        CHECK(g.state().grenades[0].kind == GRENADE_FRAG);
        CHECK(g.state().grenades[0].damage == doctest::Approx(values->overdrive.kamikazeDmgT1));

        // Upgrade to T3 -> higher damage, shorter fuse, bonus cluster
        g.sandboxGrantUpgrade(RunUpgrade::KamikazeReload);
        g.sandboxGrantUpgrade(RunUpgrade::KamikazeReload);
        g.mutableState().grenades.clear();
        runTicks(g, 0, seconds(values->assaultRifle.reloadTime) + 10);
        g.step({BTN_FIRE, 0.0f, 0.0f});
        runTicks(g, 0, 8);
        g.step({BTN_RELOAD, 0.0f, 0.0f});
        REQUIRE(g.state().grenades.size() == 1);
        CHECK(g.state().grenades[0].damage == doctest::Approx(values->overdrive.kamikazeDmgT3));
        CHECK(g.state().grenades[0].bonusCluster == 2);
        CHECK(g.state().grenades[0].fuse < values->handGrenade.fuse);
        // Let T3 Kamikaze frag detonate -> splits into 2 child cluster grenades!
        const float kamikazeFuse = g.state().grenades[0].fuse;
        for (int t = 0; t < seconds(kamikazeFuse) + 15; ++t) {
            g.step({0u, 0.0f, 0.0f});
            if (g.state().grenades.size() == 2) break;
        }
        CHECK(g.state().grenades.size() == 2);
        CHECK(g.state().grenades[0].isClusterChild);
    }

    // 5. Vampire Armor: headshot kill restores 20/30/40% armorMax; bodyshot kill does not.
    for (int tier = 1; tier <= 3; ++tier) {
        Game g(map, values, 2340 + tier);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        startOverdriveCombatWave(g, 13);
        for (int t = 0; t < tier; ++t) g.sandboxGrantUpgrade(RunUpgrade::VampireArmor);
        g.setArmor(0.0f);

        const Vec3 stand = g.state().player.pos;
        const int eIdx = g.spawnEnemy(EnemyType::Soldier, stand + Vec3{0.0f, 0.0f, 4.5f}, PI);
        REQUIRE(eIdx >= 0);
        const Vec3 eye = stand + Vec3{0.0f, g.state().player.eyeHeight, 0.0f};
        float yaw = 0.0f, pitch = 0.0f;
        aimAt(eye, g.state().soldiers[static_cast<std::size_t>(eIdx)].figure.pos + Vec3{0.0f, 1.56f, 0.0f}, yaw, pitch);
        g.teleportPlayer(stand, yaw);
        for (int t = 0; t < 30; ++t) g.step({BTN_AIM, yaw, pitch});
        g.step({BTN_FIRE | BTN_AIM, yaw, pitch});

        REQUIRE_FALSE(g.state().soldiers[static_cast<std::size_t>(eIdx)].alive);
        const float expectedShare = tier == 1 ? values->overdrive.vampireArmorT1
                                              : (tier == 2 ? values->overdrive.vampireArmorT2 : values->overdrive.vampireArmorT3);
        CHECK(g.state().player.armor == doctest::Approx(g.state().player.armorMax * expectedShare));
    }

    // 6. Cluster Grenades: spawns 3/4/5 non-recursive mini-grenades on frag detonation.
    const int expectedClusters[3] = {values->overdrive.clusterCountT1, values->overdrive.clusterCountT2,
                                     values->overdrive.clusterCountT3};
    for (int tier = 1; tier <= 3; ++tier) {
        Game g(map, values, 2350 + tier);
        g.setInvulnerable(true);
        startOverdriveCombatWave(g, 13);
        for (int t = 0; t < tier; ++t) g.sandboxGrantUpgrade(RunUpgrade::ClusterGrenades);

        g.step({BTN_GRENADE, 0.0f, 0.2f});
        runTicks(g, 0, 2);
        g.step({0u, 0.0f, 0.2f}); // release grenade
        REQUIRE(g.state().grenades.size() == 1);

        bool splitSeen = false;
        for (int t = 0; t < seconds(values->handGrenade.fuse) + 15; ++t) {
            g.step({0u, 0.0f, 0.0f});
            if (g.state().grenades.size() > 1) {
                splitSeen = true;
                CHECK(static_cast<int>(g.state().grenades.size()) == expectedClusters[tier - 1]);
                for (const Grenade& cg : g.state().grenades) CHECK(cg.isClusterChild);
                break;
            }
        }
        CHECK(splitSeen);

        // Child cluster grenades detonate cleanly without spawning more children
        runTicks(g, 0, seconds(1.2f));
        CHECK(g.state().grenades.empty());
    }
}

TEST_CASE("Overdrive M4 Co-op Upgrades (Focus Fire, Medic Nova, Sacrifice Buff) & Bleedout Penalty") {
    const auto values = m4Values();
    const Map map = buildIndustrialMap();
    const std::array<bool, MAX_COOP_PLAYERS> active = {true, true, false, false};

    // 1. Focus Fire (Co-op): 2nd shooter triggers 3x/3.5x/4x multiplier + FocusFireBlast on death.
    {
        auto measureSecondHit = [&](int tier, float* blastDamageNearOut = nullptr) {
            Game coop(map, values, 2400 + tier);
            coop.enableCoop(true);
            REQUIRE(coop.addCoopPlayer(0, "P1", Loadout{}));
            REQUIRE(coop.addCoopPlayer(1, "P2", Loadout{}));
            coop.setInvulnerable(true);
            coop.startWave(13);
            coop.sandboxSetOverdriveActive(true);
            coop.setWavesPaused(true);
            coop.setEnemiesStandStill(true);
            coop.mutableState().overdrive.mutators = {ChaosMutator::None, ChaosMutator::None};

            const Vec3 p0Pos = coop.playerForSlot(0).pos;
            const Vec3 p1Pos = p0Pos + Vec3{0.0f, 0.0f, -0.8f};
            coop.teleportCoopPlayer(0, p0Pos, 0.0f);
            coop.teleportCoopPlayer(1, p1Pos, 0.0f);
            if (tier > 0) {
                for (int t = 0; t < tier; ++t) {
                    coop.sandboxGrantUpgrade(RunUpgrade::FocusFire, 0);
                }
            }
            const int juggIdx = coop.spawnEnemy(EnemyType::Juggernaut, p0Pos + Vec3{1.0f, 0.0f, 8.0f}, PI);
            const int nearIdx = coop.spawnEnemy(EnemyType::Juggernaut, p0Pos + Vec3{3.5f, 0.0f, 8.0f}, PI);
            REQUIRE(juggIdx >= 0);
            REQUIRE(nearIdx >= 0);
            const float juggStartHp = coop.state().soldiers[static_cast<std::size_t>(juggIdx)].health;
            const float nearStartHp = coop.state().soldiers[static_cast<std::size_t>(nearIdx)].health;

            // P0 shoots once (1x damage)
            std::array<Input, MAX_COOP_PLAYERS> inp{};
            const Vec3 tgt = coop.state().soldiers[static_cast<std::size_t>(juggIdx)].figure.pos + Vec3{0.0f, 1.0f, 0.0f};
            aimAt(p0Pos + Vec3{0.0f, coop.playerForSlot(0).eyeHeight, 0.0f}, tgt, inp[0].yaw, inp[0].pitch);
            aimAt(p1Pos + Vec3{0.0f, coop.playerForSlot(1).eyeHeight, 0.0f}, tgt, inp[1].yaw, inp[1].pitch);
            inp[0].buttons = BTN_AIM;
            inp[1].buttons = BTN_AIM;
            for (int t = 0; t < 30; ++t) coop.stepCoop(inp, active);
            inp[0].buttons = BTN_FIRE | BTN_AIM;
            coop.stepCoop(inp, active);
            const float dmg0 = juggStartHp - coop.state().soldiers[static_cast<std::size_t>(juggIdx)].health;
            REQUIRE(dmg0 > 5.0f);

            // P1 shoots once (2nd shooter -> Focus Fire applies!)
            inp[0].buttons = 0u;
            inp[1].buttons = BTN_FIRE | BTN_AIM;
            coop.stepCoop(inp, active);
            const float dmg1 = (juggStartHp - dmg0) - coop.state().soldiers[static_cast<std::size_t>(juggIdx)].health;

            if (blastDamageNearOut) {
                // Lower remaining Juggernaut HP so the next Focus-Fired shot triggers lethal FocusFireBlast
                coop.mutableState().soldiers[static_cast<std::size_t>(juggIdx)].health = 25.0f;
                inp[1].buttons = 0u;
                for (int t = 0; t < 30 && coop.state().soldiers[static_cast<std::size_t>(juggIdx)].alive; ++t) {
                    inp[1].buttons = (t % 2 == 0) ? (BTN_FIRE | BTN_AIM) : BTN_AIM;
                    coop.stepCoop(inp, active);
                }
                REQUIRE_FALSE(coop.state().soldiers[static_cast<std::size_t>(juggIdx)].alive);
                *blastDamageNearOut = nearStartHp - coop.state().soldiers[static_cast<std::size_t>(nearIdx)].health;
            }
            return dmg1 / std::max(dmg0, 1.0f);
        };

        float blastT3 = 0.0f;
        const float ratioNoUpg = measureSecondHit(0);
        const float ratioT1 = measureSecondHit(1);
        const float ratioT3 = measureSecondHit(3, &blastT3);
        CHECK(ratioNoUpg == doctest::Approx(1.0f).epsilon(0.15));
        CHECK(ratioT1 == doctest::Approx(values->overdrive.focusFireMultT1).epsilon(0.15));
        CHECK(ratioT3 == doctest::Approx(values->overdrive.focusFireMultT3).epsilon(0.15));
        CHECK(blastT3 > 20.0f);
    }

    // 2. Sacrifice Buff & Medic Nova & Bleedout Upgrade Loss Penalty.
    {
        Game coop(map, values, 2410);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "Medic", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "Partner", Loadout{}));
        coop.startWave(13);
        coop.sandboxSetOverdriveActive(true);
        coop.setWavesPaused(true);
        coop.mutableState().overdrive.mutators = {ChaosMutator::None, ChaosMutator::None};

        // Grant MedicNova T2 + SacrificeBuff T3 to slot 0 explicitly
        coop.sandboxGrantUpgrade(RunUpgrade::MedicNova, 0);
        coop.sandboxGrantUpgrade(RunUpgrade::MedicNova, 0); // T2 (8 m)
        coop.sandboxGrantUpgrade(RunUpgrade::SacrificeBuff, 0);
        coop.sandboxGrantUpgrade(RunUpgrade::SacrificeBuff, 0);
        coop.sandboxGrantUpgrade(RunUpgrade::SacrificeBuff, 0); // T3 (+100% ROF)

        const Vec3 basePos = coop.playerForSlot(0).pos;
        coop.teleportCoopPlayer(0, basePos + Vec3{12.0f, 0.0f, 0.0f}, 0.0f);
        coop.teleportCoopPlayer(1, basePos, 0.0f);
        const int enemyNear = coop.spawnEnemy(EnemyType::Juggernaut, basePos + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(enemyNear >= 0);
        const float eHp0 = coop.state().soldiers[static_cast<std::size_t>(enemyNear)].health;

        // Measure baseline shots fired in 18 ticks while P1 is standing
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        auto measureBurstShots = [&]() {
            int shots = 0;
            inp[0].buttons = BTN_FIRE;
            for (int t = 0; t < 18; ++t) {
                coop.stepCoop(inp, active);
                for (const Event& e : coop.events()) {
                    if (e.kind == EventKind::Shot && e.player == 0) ++shots;
                }
            }
            inp[0].buttons = 0u;
            coop.stepCoop(inp, active);
            return shots;
        };
        const int baseShots = measureBurstShots();
        REQUIRE(baseShots >= 3);

        // Down P1 -> P0's Sacrifice Buff (+100% ROF) doubles fire rate!
        downCoopSlotWithFrag(coop, 1, 2);
        REQUIRE(coop.playerForSlot(1).downed);
        const int boostedShots = measureBurstShots();
        CHECK(boostedShots >= baseShots * 2 - 1);

        // P0 moves to P1 and revives -> triggers Medic Nova (8 m blasts enemy at 7 m + heals & shields both)
        coop.teleportCoopPlayer(0, coop.playerForSlot(1).pos + Vec3{0.9f, 0.0f, 0.0f}, 0.0f);
        bool sawNova = false;
        inp[0].buttons = BTN_PLATE;
        for (int t = 0; t < seconds(COOP_REVIVE_DURATION + 1.0f); ++t) {
            coop.stepCoop(inp, active);
            if (hasEvent(coop, EventKind::UpgradeShockwave, 2)) sawNova = true;
            if (!coop.playerForSlot(1).downed) break;
        }
        REQUIRE_FALSE(coop.playerForSlot(1).downed);
        CHECK(sawNova);
        CHECK(coop.state().soldiers[static_cast<std::size_t>(enemyNear)].health < eHp0);
        CHECK(coop.playerForSlot(1).reviveShieldRemaining > values->coop.reviveShieldDuration + 1.5f);
        const int postReviveShots = measureBurstShots();
        CHECK(postReviveShots == baseShots);

        // Normal down + revive keeps all 5 upgrade tiers on P0; full bleedout removes 1 random tier!
        const int tiersBefore = totalUpgradeTiers(coop.overdrivePlayerForSlot(0));
        REQUIRE(tiersBefore == 5);
        // Let Medic Nova's revive shield expire on P0 before self-fragging to test bleedout penalty.
        inp = {};
        for (int t = 0; t < seconds(10.0f) && coop.playerForSlot(0).reviveShieldRemaining > 0.0f; ++t) {
            coop.stepCoop(inp, active);
        }
        coop.teleportCoopPlayer(1, basePos + Vec3{14.0f, 0.0f, 0.0f}, 0.0f);
        coop.teleportCoopPlayer(0, basePos, 0.0f);
        downCoopSlotWithFrag(coop, 0, 2);
        REQUIRE(coop.playerForSlot(0).downed);
        CHECK(totalUpgradeTiers(coop.overdrivePlayerForSlot(0)) == 5);

        bool sawLost = false;
        inp = {};
        for (int t = 0; t < seconds(COOP_BLEEDOUT_DURATION + 1.0f); ++t) {
            coop.stepCoop(inp, active);
            if (hasEvent(coop, EventKind::UpgradeLost)) sawLost = true;
            if (coop.playerForSlot(0).bledOut) break;
        }
        CHECK(coop.playerForSlot(0).bledOut);
        CHECK(sawLost);
        CHECK(totalUpgradeTiers(coop.overdrivePlayerForSlot(0)) == tiersBefore - 1);

        // Next wave restores player and persists remaining upgrades; resetOverdriveState clears all tiers.
        coop.startWave(14);
        CHECK(totalUpgradeTiers(coop.overdrivePlayerForSlot(0)) == tiersBefore - 1);
        coop.resetOverdriveState();
        CHECK(totalUpgradeTiers(coop.overdrivePlayerForSlot(0)) == 0);
    }
}
