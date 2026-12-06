// Deterministic core tests for v3.0 Overdrive Milestone M5:
// Mystery Crate ("Trick or Treat") cadence, [E] claim, 2s rising roulette, 60/40 roll + Solo filter,
// all 8 Jackpots/Trolls, temporary weapon & rental restoration, and PacketOverdriveWorld round-trip.
#include <doctest/doctest.h>

#include "core/net.h"
#include "helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

using namespace milly;
using namespace test_helpers;

namespace {

std::shared_ptr<const Values> m5Values() {
    Values v = *loadTestValues();
    v.waves.startEnemies = 2;
    v.waves.enemiesPerWave = 0;
    v.waves.spawnInterval = 60.0f;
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
    v.waves.k9FromWave = 1000;
    v.specialWaves.fromWave = 1000;
    v.bossWave.startDelay = 0.0f;
    v.soldier.health = 100.0f;
    return std::make_shared<const Values>(v);
}

void setupOverdriveWave(Game& g, int waveNum) {
    g.startWave(waveNum);
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::None);
    g.sandboxSetMutator(1, ChaosMutator::None);
    g.setEnemiesStandStill(true);
}

void triggerImmediateCrateOutcome(Game& g, MysteryOutcome forced, int forcedGroup = 0) {
    g.sandboxSpawnMysteryCrate(forcedGroup, forced);
    REQUIRE(g.state().overdrive.crateActive);
    const Vec3 cPos = g.state().overdrive.cratePos;
    g.teleportPlayer(cPos, 0.0f);
    Input in{};
    g.step(in);
    CHECK(g.state().player.canInteract);
    CHECK(g.state().player.interactKind == 5);
    in.buttons = BTN_PLATE;
    g.step(in);
    CHECK(g.state().overdrive.crateOpening);
    for (int t = 0; t < 130 && g.state().overdrive.crateActive; ++t) {
        g.step(Input{});
    }
    CHECK_FALSE(g.state().overdrive.crateActive);
}

} // namespace

TEST_CASE("Overdrive M5: Mystery Crate natural cadence, [E] claim & 8 rising roulette ticks") {
    const auto v = m5Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 101);
    g.setInvulnerable(true);

    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    bool spawnedDuringCadence = false;
    for (int w = 11; w <= 15 && !spawnedDuringCadence; ++w) {
        g.startWave(w);
        g.sandboxSetOverdriveActive(true);
        for (int t = 0; t < 780; ++t) {
            g.step(Input{});
            if (g.state().overdrive.crateActive) {
                spawnedDuringCadence = true;
                break;
            }
        }
    }
    CHECK(spawnedDuringCadence);

    // Move next to crate, verify [E] hint, claim, and count 8 roulette ticks over ~2.0 s
    const Vec3 cp = g.state().overdrive.cratePos;
    g.teleportPlayer(cp, 0.0f);
    g.step(Input{});
    CHECK(g.state().player.canInteract);
    CHECK(g.state().player.interactKind == 5);

    Input claim{};
    claim.buttons = BTN_PLATE;
    g.step(claim);
    REQUIRE(g.state().overdrive.crateOpening);

    int tickCount = 0;
    int lastTickVal = -1;
    bool gotResult = false;
    for (const Event& e : g.events()) {
        if (e.kind == EventKind::MysteryCrateTick) {
            ++tickCount;
            CHECK(e.value > lastTickVal);
            lastTickVal = e.value;
        }
    }
    for (int i = 0; i < 130; ++i) {
        g.step(Input{});
        for (const Event& e : g.events()) {
            if (e.kind == EventKind::MysteryCrateTick) {
                ++tickCount;
                CHECK(e.value > lastTickVal);
                lastTickVal = e.value;
            } else if (e.kind == EventKind::MysteryCrateResult) {
                gotResult = true;
            }
        }
        if (gotResult) break;
    }
    CHECK(gotResult);
    CHECK(tickCount == 8);
    CHECK_FALSE(g.state().overdrive.crateActive);
}

TEST_CASE("Overdrive M5: Roll distribution (~60% Treat / ~40% Trick) & Solo Co-op-only filtering") {
    const auto v = m5Values();
    const Map map = buildIndustrialMap();
    int treatsSolo = 0;
    int coopOnlyInSolo = 0;
    constexpr int RUNS = 120;
    {
        Game g(map, v, 5001ull);
        setupOverdriveWave(g, 12);
        g.setInvulnerable(true);
        for (int s = 0; s < RUNS; ++s) {
            g.mutableState().waves.left = 50;
            g.mutableState().mortarTargets.clear();
            g.sandboxSpawnMysteryCrate(0, MysteryOutcome::None);
            g.teleportPlayer(g.state().overdrive.cratePos, 0.0f);
            g.step(Input{});
            Input in{};
            in.buttons = BTN_PLATE;
            g.step(in);
            MysteryOutcome got = MysteryOutcome::None;
            for (int t = 0; t < 130 && got == MysteryOutcome::None; ++t) {
                g.mutableState().waves.left = 50;
                g.step(Input{});
                for (const Event& e : g.events()) {
                    if (e.kind == EventKind::MysteryCrateResult) {
                        got = static_cast<MysteryOutcome>(e.value);
                    }
                }
            }
            REQUIRE(got != MysteryOutcome::None);
            if (isCoopOnlyMystery(got)) ++coopOnlyInSolo;
            if (static_cast<int>(got) >= 1 && static_cast<int>(got) <= 5) ++treatsSolo;
            // Clean transient state between iterations so enemies/weapons/prompts don't accumulate
            if (g.state().player.overdrive.promptKind == OverdrivePromptKind::UpgradeCards) {
                g.step({BTN_CHOICE_1, 0.0f, 0.0f});
                g.step(Input{});
            }
            if (got == MysteryOutcome::ClownTrap) g.removeAllEnemies();
        }
    }
    CHECK(coopOnlyInSolo == 0);
    // Expected ~60% (72 / 120); accept wide stochastic envelope 40%..80%
    CHECK(treatsSolo >= 48);
    CHECK(treatsSolo <= 96);

    // Verify Co-op pool CAN roll AggroMagnet & SelfishDeal when Trick is forced
    int coopTricksSeen = 0;
    {
        Game gc(map, v, 9001ull);
        gc.enableCoop(true);
        Loadout l;
        l.primary = WeaponClass::AssaultRifle;
        l.secondary = WeaponClass::Pistol;
        REQUIRE(gc.addCoopPlayer(0, "Alpha", l));
        REQUIRE(gc.addCoopPlayer(1, "Bravo", l));
        gc.startWave(12);
        gc.sandboxSetOverdriveActive(true);
        gc.sandboxSetMutator(0, ChaosMutator::None);
        for (int s = 0; s < 32; ++s) {
            gc.mutableState().waves.left = 50;
            gc.mutableState().mortarTargets.clear();
            gc.sandboxSpawnMysteryCrate(2, MysteryOutcome::None);
            const Vec3 cPos = gc.state().overdrive.cratePos;
            gc.teleportCoopPlayer(0, cPos, 0.0f);
            std::array<Input, MAX_COOP_PLAYERS> ins{};
            std::array<bool, MAX_COOP_PLAYERS> act{};
            act[0] = act[1] = true;
            gc.stepCoop(ins, act);
            ins[0].buttons = BTN_PLATE;
            gc.stepCoop(ins, act);
            MysteryOutcome got = MysteryOutcome::None;
            for (int t = 0; t < 130 && got == MysteryOutcome::None; ++t) {
                gc.mutableState().waves.left = 50;
                ins[0].buttons = 0;
                gc.stepCoop(ins, act);
                for (const Event& e : gc.events()) {
                    if (e.kind == EventKind::MysteryCrateResult) {
                        got = static_cast<MysteryOutcome>(e.value);
                    }
                }
            }
            if (got == MysteryOutcome::AggroMagnet || got == MysteryOutcome::SelfishDeal) ++coopTricksSeen;
            if (got == MysteryOutcome::ClownTrap) gc.removeAllEnemies();
        }
    }
    CHECK(coopTricksSeen > 0);
}

TEST_CASE("Overdrive M5: Forbidden Minigun (Explosive M134) & Forbidden RPG (4x Salvo) + Loadout Restore") {
    const auto v = m5Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 202);
    Loadout custom;
    custom.primary = WeaponClass::Dmr;
    custom.secondary = WeaponClass::Shotgun;
    g.setLoadout(custom);
    setupOverdriveWave(g, 13);
    g.setInvulnerable(true);

    // 1. Forbidden Minigun: explosive AoE rounds, infinite ammo, restores DMR at wave end
    triggerImmediateCrateOutcome(g, MysteryOutcome::ForbiddenMinigun);
    CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun);

    const Vec3 center = g.state().player.pos;
    const int e0 = g.spawnEnemy(EnemyType::Soldier, center + Vec3{0.0f, 0.0f, 9.0f}, PI);
    const int e1 = g.spawnEnemy(EnemyType::Soldier, center + Vec3{1.1f, 0.0f, 9.0f}, PI);
    REQUIRE(e0 >= 0);
    REQUIRE(e1 >= 0);
    // Aim midway between e0 & e1 so only the 2.4 m explosive splash damages both
    Input fireIn{};
    fireIn.yaw = std::atan2(0.55f, 9.0f);
    fireIn.pitch = -0.02f;
    fireIn.buttons = BTN_FIRE;
    bool sawForbiddenExplosion = false;
    for (int t = 0; t < 35; ++t) {
        g.step(fireIn);
        for (const Event& e : g.events()) {
            if (e.kind == EventKind::Explosion && e.value == EXPLOSION_FORBIDDEN_MINIGUN) {
                sawForbiddenExplosion = true;
            }
        }
    }
    CHECK(sawForbiddenExplosion);
    CHECK(g.state().soldiers[static_cast<std::size_t>(e0)].health < 100.0f);
    CHECK(g.state().soldiers[static_cast<std::size_t>(e1)].health < 100.0f);

    // Wave ends -> temp weapon restored cleanly to custom DMR (clear mutators in case wave rolled WeaponRoulette)
    g.startWave(14);
    g.sandboxSetMutator(0, ChaosMutator::None);
    g.sandboxSetMutator(1, ChaosMutator::None);
    CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::None);
    CHECK(g.state().weapon.weaponClass == static_cast<int>(WeaponClass::Dmr));

    // 2. Forbidden RPG: 4 rockets per single shot + infinite ammo + weapon switch locked + restore
    setupOverdriveWave(g, 14);
    triggerImmediateCrateOutcome(g, MysteryOutcome::ForbiddenRpg);
    CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg);
    CHECK(g.state().weapon.weaponClass == static_cast<int>(WeaponClass::Rpg));

    Input rpgFire{};
    rpgFire.buttons = BTN_FIRE;
    g.step(rpgFire);
    CHECK(g.state().grenades.size() >= 4);
    CHECK(g.state().weapon.ammo == 4);

    Input swapTry{};
    swapTry.buttons = BTN_WEAPON_2;
    for (int t = 0; t < 20; ++t) g.step(swapTry);
    CHECK(g.state().weapon.weaponClass == static_cast<int>(WeaponClass::Rpg));

    g.startWave(15);
    g.sandboxSetMutator(0, ChaosMutator::None);
    g.sandboxSetMutator(1, ChaosMutator::None);
    CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::None);
    CHECK(g.state().weapon.weaponClass == static_cast<int>(WeaponClass::Dmr));
}

TEST_CASE("Overdrive M5: God-Mode Stim, Honor Drop & Clown Trap") {
    const auto v = m5Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 303);
    setupOverdriveWave(g, 12);

    // 1. God-Mode Stim: invulnerable for 20 s, ~2x walk speed, no reload, clean expiry
    const float baseSpeed = g.weapon().moveSpeedFactor;
    triggerImmediateCrateOutcome(g, MysteryOutcome::GodModeStim);
    CHECK(g.state().player.overdrive.godModeRemaining == doctest::Approx(20.0f).epsilon(0.1));
    CHECK(g.weapon().moveSpeedFactor >= baseSpeed * 1.9f);

    g.sandboxSetMutator(0, ChaosMutator::Bloodlust);
    const float hpBefore = g.state().player.health;
    const int magBefore = g.state().weapon.ammo;
    for (int t = 0; t < 30; ++t) {
        Input fi{};
        fi.buttons = BTN_FIRE;
        g.step(fi);
    }
    CHECK(g.state().player.health == doctest::Approx(hpBefore));
    CHECK(g.state().weapon.ammo == magBefore);

    for (int t = 0; t < 1210; ++t) g.step(Input{});
    CHECK(g.state().player.overdrive.godModeRemaining <= 0.001f);

    // 2. Honor Drop (Co-op): full armor for ALL teammates + free airstrike mortars
    Game gc(map, v, 404);
    gc.enableCoop(true);
    Loadout l;
    l.primary = WeaponClass::AssaultRifle;
    l.killstreaks = {KillstreakKind::Uav, KillstreakKind::MortarStrike, KillstreakKind::Overdrive};
    REQUIRE(gc.addCoopPlayer(0, "Alpha", l));
    REQUIRE(gc.addCoopPlayer(1, "Bravo", l));
    gc.startWave(12);
    gc.sandboxSetOverdriveActive(true);
    gc.sandboxSetMutator(0, ChaosMutator::None);
    gc.mutableState().player.armor = 10.0f;
    gc.sandboxSpawnMysteryCrate(1, MysteryOutcome::HonorDrop);
    gc.teleportCoopPlayer(0, gc.state().overdrive.cratePos, 0.0f);
    std::array<Input, MAX_COOP_PLAYERS> ins{};
    std::array<bool, MAX_COOP_PLAYERS> act{};
    act[0] = act[1] = true;
    ins[0].buttons = BTN_PLATE;
    gc.stepCoop(ins, act);
    ins[0].buttons = 0;
    for (int t = 0; t < 130 && gc.state().overdrive.crateActive; ++t) {
        gc.stepCoop(ins, act);
    }
    CHECK(gc.playerForSlot(0).armor == doctest::Approx(gc.playerForSlot(0).armorMax));
    CHECK(gc.playerForSlot(1).armor == doctest::Approx(gc.playerForSlot(1).armorMax));
    CHECK(!gc.state().mortarTargets.empty());
    CHECK((gc.playerForSlot(0).streakReadyMask & (1u << 1)) != 0u);
    CHECK((gc.playerForSlot(1).streakReadyMask & (1u << 1)) != 0u);

    // 3. Clown Trap: smoke cloud + Bombers or Mini-Rushers + accurate wave counter
    Game gt(map, v, 505);
    setupOverdriveWave(gt, 12);
    const int leftBefore = gt.state().waves.left;
    triggerImmediateCrateOutcome(gt, MysteryOutcome::ClownTrap);
    CHECK(!gt.state().smoke.empty());
    CHECK(gt.state().waves.left > leftBefore);
}

TEST_CASE("Overdrive M5: Co-op Instant Upgrade, Aggro Magnet, Selfish Deal & Pea Shooter") {
    const auto v = m5Values();
    const Map map = buildIndustrialMap();
    Game gc(map, v, 606);
    gc.enableCoop(true);
    Loadout l;
    l.primary = WeaponClass::AssaultRifle;
    l.secondary = WeaponClass::Rpg;
    REQUIRE(gc.addCoopPlayer(0, "Alpha", l));
    REQUIRE(gc.addCoopPlayer(1, "Bravo", l));
    gc.startWave(12);
    gc.sandboxSetOverdriveActive(true);
    gc.sandboxSetMutator(0, ChaosMutator::None);
    gc.setEnemiesStandStill(true);

    auto runCoopCrate = [&](int opener, MysteryOutcome forced) {
        gc.sandboxSpawnMysteryCrate(0, forced);
        const Vec3 cp = gc.state().overdrive.cratePos;
        gc.teleportCoopPlayer(opener, cp, 0.0f);
        std::array<Input, MAX_COOP_PLAYERS> ins{};
        std::array<bool, MAX_COOP_PLAYERS> act{};
        act[0] = act[1] = true;
        ins[static_cast<std::size_t>(opener)].buttons = BTN_PLATE;
        gc.stepCoop(ins, act);
        ins[static_cast<std::size_t>(opener)].buttons = 0;
        for (int t = 0; t < 130 && gc.state().overdrive.crateActive; ++t) {
            gc.stepCoop(ins, act);
        }
    };

    // 1. Instant Upgrade -> opener ONLY gets 1-of-3 UpgradeCards prompt
    runCoopCrate(1, MysteryOutcome::InstantUpgrade);
    CHECK(gc.overdrivePlayerForSlot(1).promptKind == OverdrivePromptKind::UpgradeCards);
    CHECK(gc.overdrivePlayerForSlot(0).promptKind == OverdrivePromptKind::None);
    {
        std::array<Input, MAX_COOP_PLAYERS> ins{};
        std::array<bool, MAX_COOP_PLAYERS> act{};
        act[0] = act[1] = true;
        ins[1].buttons = BTN_CHOICE_1;
        gc.stepCoop(ins, act);
    }

    // 2. Aggro Magnet -> teammates visual flag + all living enemies target opener P0
    const int eIdx = gc.spawnEnemy(EnemyType::Soldier, gc.playerForSlot(1).pos + Vec3{0.0f, 0.0f, 4.0f}, 0.0f);
    REQUIRE(eIdx >= 0);
    runCoopCrate(0, MysteryOutcome::AggroMagnet);
    CHECK(gc.overdrivePlayerForSlot(0).aggroMagnetRemaining > 14.0f);
    CHECK(gc.overdrivePlayerForSlot(1).aggroMagnetRemaining <= 0.01f);
    CHECK(gc.stateForPlayer(1).player.overdrive.aggroMagnetRemaining <= 0.01f);
    bool foundAggroVis = false;
    for (const OverdriveTeammateVisual& tv : gc.state().overdrive.teammateVisuals) {
        if (tv.slot == 0 && tv.aggroMagnet) foundAggroVis = true;
    }
    CHECK(foundAggroVis);

    // 3. Selfish Deal -> P0 gets Forbidden Weapon; P1 gets flashblind (>= 1s) + HUD disruption (>= 15s)
    runCoopCrate(0, MysteryOutcome::SelfishDeal);
    const OverdriveTempWeapon p0Wep = gc.overdrivePlayerForSlot(0).tempWeapon;
    CHECK((p0Wep == OverdriveTempWeapon::ForbiddenMinigun || p0Wep == OverdriveTempWeapon::ForbiddenRpg));
    CHECK(gc.stateForPlayer(0).hud.flashblind < 0.05f);
    CHECK(gc.overdrivePlayerForSlot(0).hudDisruptRemaining <= 0.01f);
    CHECK(gc.stateForPlayer(1).hud.flashblind >= 0.90f);
    CHECK(gc.overdrivePlayerForSlot(1).hudDisruptRemaining >= 14.5f);

    // 4. Solo Pea Shooter -> 1-shot pistol, PeaShooterShot event, knife toggle works, weapon swap blocked, restores exact ammo
    Game gp(map, v, 707);
    setupOverdriveWave(gp, 12);
    gp.setInvulnerable(true);
    for (int t = 0; t < 18; ++t) {
        Input fi{};
        fi.buttons = BTN_FIRE;
        gp.step(fi);
    }
    const int savedAmmo = gp.state().weapon.ammo;
    CHECK(savedAmmo < gp.state().weapon.magazine);
    gp.step(Input{}); // release BTN_FIRE before semi-auto Pea Shooter trigger pull
    gp.sandboxEquipTempWeapon(OverdriveTempWeapon::PeaShooter);
    CHECK(gp.state().player.overdrive.tempWeapon == OverdriveTempWeapon::PeaShooter);
    CHECK(gp.state().weapon.magazine == 1);

    Input shotIn{};
    shotIn.buttons = BTN_FIRE;
    gp.step(shotIn);
    bool sawPlop = false;
    for (const Event& e : gp.events()) {
        if (e.kind == EventKind::PeaShooterShot) sawPlop = true;
    }
    CHECK(sawPlop);
    CHECK(gp.state().weapon.ammo == 0);

    Input trySlot2{};
    trySlot2.buttons = BTN_WEAPON_2;
    for (int t = 0; t < 15; ++t) gp.step(trySlot2);
    CHECK_FALSE(gp.state().player.knifeEquipped);
    Input tryKnife{};
    tryKnife.buttons = BTN_EQUIP_KNIFE;
    gp.step(tryKnife);
    for (int t = 0; t < 20; ++t) gp.step(Input{});
    CHECK(gp.state().player.knifeEquipped);

    for (int t = 0; t < 1220; ++t) gp.step(Input{});
    CHECK(gp.state().player.overdrive.tempWeapon == OverdriveTempWeapon::None);
    CHECK(gp.state().weapon.weaponClass == static_cast<int>(WeaponClass::AssaultRifle));
    CHECK(gp.state().weapon.ammo == savedAmmo);
}

TEST_CASE("Overdrive M5: PacketOverdriveWorld serialization round-trip") {
    PacketOverdriveWorld tx;
    tx.serverTick = 98765u;
    tx.world.active = true;
    tx.world.crateActive = true;
    tx.world.crateOpening = true;
    tx.world.crateOpener = 2;
    tx.world.crateRouletteRemaining = 1.4f;
    tx.world.crateOutcome = MysteryOutcome::SelfishDeal;
    tx.world.cratePos = {4.5f, 0.25f, -7.25f};
    tx.player.tempWeapon = OverdriveTempWeapon::ForbiddenMinigun;
    tx.player.godModeRemaining = 18.2f;
    tx.player.hudDisruptRemaining = 14.3f;
    tx.player.aggroMagnetRemaining = 9.7f;

    const auto bytes = packOverdriveWorld(tx);
    CHECK(bytes.size() < 1350);
    PacketOverdriveWorld rx;
    REQUIRE(unpackOverdriveWorld(bytes.data(), bytes.size(), rx));
    CHECK(rx.world.crateActive == true);
    CHECK(rx.world.crateOpening == true);
    CHECK(rx.world.crateOpener == 2);
    CHECK(rx.world.crateRouletteRemaining == doctest::Approx(1.4f).epsilon(0.11f));
    CHECK(rx.world.crateOutcome == MysteryOutcome::SelfishDeal);
    CHECK(rx.player.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun);
    CHECK(rx.player.godModeRemaining == doctest::Approx(18.2f).epsilon(0.11f));
    CHECK(rx.player.hudDisruptRemaining == doctest::Approx(14.3f).epsilon(0.11f));
    CHECK(rx.player.aggroMagnetRemaining == doctest::Approx(9.7f).epsilon(0.11f));
}
