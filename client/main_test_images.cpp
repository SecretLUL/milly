// Test switches for main client: spawn enemies, bosses, and VEX for test screenshots,
// open menus for --test-image, run fixed --test-flow, save menu test images,
// write screenshot report, and run weapon check bench.
#include "client/main_internal.h"

#include "client/coop_client.h"
#include "client/effects.h"
#include "client/keys.h"
#include "client/options.h"
#include "client/renderer.h"
#include "client/settings.h"
#include "core/build.h"
#include "core/game.h"
#include "core/values.h"

#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace milly::main_internal {

// Wave mode test switches (--test-enemies, --test-bosses, --test-vex, smoke...):
// place enemies, bosses, and VEX deterministically before the first frame loop runs.
void setupTestEnemies(AppState& a) {
    const Options& o = a.o;
    if (a.world->game() && isWaveScene(*a.scene) &&
        (o.testEnemies || o.testEnemiesNew || o.testBosses || o.testK9 || !o.testBossEffect.empty() || o.testVex || o.testLastEnemies || o.testSmokeSet)) {
        // Test screenshots in wave mode: inspect enemy types, place smoke.
        Game& game = *a.world->game();
        if (o.testEnemies) {
            game.stopWaves();
            game.setEnemiesStandStill(true); // aimed test shots need stationary enemies
            const PlayerState& s = game.state().player;
            const Vec3 forward{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
            const float towardPlayer = s.yaw + PI;
            game.spawnEnemy(EnemyType::Soldier, s.pos + forward * 7.0f - right * 1.6f, towardPlayer);
            game.spawnEnemy(EnemyType::Rusher, s.pos + forward * 7.0f, towardPlayer);
            game.spawnEnemy(EnemyType::Armored, s.pos + forward * 7.0f + right * 1.6f, towardPlayer);
            game.setInvulnerable(true);
            a.log.line("Enemy weapons: Soldier %d, Rusher %d, Armored %d boxes",
                       enemyWeaponParts(a.world->values(), EnemyType::Soldier),
                       enemyWeaponParts(a.world->values(), EnemyType::Rusher),
                       enemyWeaponParts(a.world->values(), EnemyType::Armored));
        }
        if (o.testEnemiesNew) {
            // Place Juggernaut, Infiltrator, Grenadier, Sniper, Bomber, Shieldbearer side by side in front of player.
            game.stopWaves();
            game.setEnemiesStandStill(true);
            const PlayerState& s = game.state().player;
            const Vec3 forward{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
            const float towardPlayer = s.yaw + PI;
            // --test-enemy-center N shifts the row so enemy N (0..5) stands directly at the crosshair.
            const float slots[6] = {-3.5f, -2.0f, -0.5f, 1.0f, 2.5f, 4.0f};
            const float shift = o.testEnemyCenter >= 0 && o.testEnemyCenter < 6 ? slots[o.testEnemyCenter] : 0.0f;
            game.spawnEnemy(EnemyType::Juggernaut, s.pos + forward * 7.0f + right * (slots[0] - shift), towardPlayer);
            game.spawnEnemy(EnemyType::Infiltrator, s.pos + forward * 7.0f + right * (slots[1] - shift), towardPlayer);
            game.spawnEnemy(EnemyType::Grenadier, s.pos + forward * 13.0f + right * (slots[2] - shift), towardPlayer);
            game.spawnEnemy(EnemyType::Sniper, s.pos + forward * o.testSniperDist + right * (slots[3] - shift), towardPlayer);
            game.spawnEnemy(EnemyType::Bomber, s.pos + forward * 6.0f + right * (slots[4] - shift), towardPlayer);
            game.spawnEnemy(EnemyType::Shieldbearer, s.pos + forward * 5.2f + right * (slots[5] - shift), towardPlayer);
            game.setInvulnerable(true);
            a.log.line(
                "Enemy weapons (new): Juggernaut %d, Infiltrator %d, Grenadier %d, Sniper %d, Bomber %d, Shieldbearer %d boxes",
                enemyWeaponParts(a.world->values(), EnemyType::Juggernaut),
                enemyWeaponParts(a.world->values(), EnemyType::Infiltrator),
                enemyWeaponParts(a.world->values(), EnemyType::Grenadier),
                enemyWeaponParts(a.world->values(), EnemyType::Sniper),
                enemyWeaponParts(a.world->values(), EnemyType::Bomber),
                enemyWeaponParts(a.world->values(), EnemyType::Shieldbearer));
        }
        if (o.testBosses) {
            // Deterministic lineup of all 3 Phase-1 bosses (Pyro, Phantom, Technician with shield drone)
            // plus 2 active sentry guns with red target lasers directly in front of the player.
            game.stopWaves();
            game.setEnemiesStandStill(true);
            game.setInvulnerable(true);
            const PlayerState& s = game.state().player;
            const Vec3 forward{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
            const float towardPlayer = s.yaw + PI;
            // Turn Pyro slightly sideways so both the flamethrower and glowing back tank are visible.
            const int pyroIdx = game.spawnEnemy(EnemyType::Pyro, s.pos + forward * 6.8f - right * 2.4f, towardPlayer - 0.55f);
            const int phantomIdx = game.spawnEnemy(EnemyType::Phantom, s.pos + forward * 6.4f, towardPlayer);
            const int techIdx = game.spawnEnemy(EnemyType::Technician, s.pos + forward * 6.8f + right * 2.4f, towardPlayer);
            int sentries = 0;
            if (game.spawnSentryForTest(techIdx, s.pos + forward * 5.0f + right * 1.15f, towardPlayer) >= 0) ++sentries;
            if (game.spawnSentryForTest(techIdx, s.pos + forward * 5.2f + right * 3.45f, towardPlayer) >= 0) ++sentries;
            a.log.line("Test Phase-1 bosses: Pyro #%d, Phantom #%d, Technician #%d + %d Sentry Guns",
                       pyroIdx, phantomIdx, techIdx, sentries);
        }
        if (o.testK9) {
            // Deterministic showcase of both Enemy K9 dogs (dark coat, red harness, glowing red eyes)
            // and Friendly K9 Unit killstreak dogs (shepherd coat, cyan harness, tactical goggles, cyan diamond).
            game.stopWaves();
            game.removeAllEnemies();
            game.setEnemiesStandStill(true);
            game.setInvulnerable(true);
            Loadout lo = game.loadout();
            lo.killstreaks = {KillstreakKind::Uav, KillstreakKind::K9Unit, KillstreakKind::Overdrive};
            game.setLoadout(lo);
            const PlayerState& s = game.state().player;
            const Vec3 forward{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
            const float towardPlayer = s.yaw + PI;

            // Left side: 2 Enemy K9 dogs on open asphalt (angled 3/4 to show quadruped silhouette, snout, ears, red harness & eyes)
            const int ek0 = game.spawnEnemy(EnemyType::K9, s.pos + forward * 3.10f - right * 2.15f, towardPlayer + 0.72f);
            const int ek1 = game.spawnEnemy(EnemyType::K9, s.pos + forward * 3.45f - right * 1.15f, towardPlayer - 0.58f);
            if (ek0 >= 0) {
                SoldierState& es = game.mutableState().soldiers[static_cast<std::size_t>(ek0)];
                es.figure.stride = 0.85f;
                es.figure.walkPhase = 0.8f;
                es.figure.aim = 0.75f; // lunging with open jaws & fangs visible
                es.throwRatio = 0.6f;
            }
            if (ek1 >= 0) {
                SoldierState& es = game.mutableState().soldiers[static_cast<std::size_t>(ek1)];
                es.figure.stride = 0.65f;
                es.figure.walkPhase = 2.4f;
            }

            // Right side: 3 Friendly K9 Unit killstreak dogs (> 2.4 m from Enemy K9s so all 5 pose alive at tick 1)
            KsK9World& k9w = game.mutableState().fieldKs.k9;
            k9w.dogs.clear();
            const Vec3 fPos[3] = {
                s.pos + forward * 3.10f + right * 1.30f,
                s.pos + forward * 3.45f + right * 2.25f,
                s.pos + forward * 3.75f + right * 1.65f,
            };
            const float fYaw[3] = {towardPlayer - 0.72f, towardPlayer + 0.55f, towardPlayer - 0.12f};
            for (int i = 0; i < 3; ++i) {
                FriendlyK9 dog;
                dog.id = static_cast<std::uint16_t>(100 + i);
                dog.owner = 0;
                dog.pos = fPos[i];
                dog.yaw = fYaw[i];
                dog.walkPhase = 0.7f + 1.4f * static_cast<float>(i);
                dog.stride = i == 0 ? 0.80f : 0.45f;
                dog.biteRatio = i == 0 ? 0.55f : 0.0f;
                dog.health = i == 1 ? 105.0f : 140.0f; // dog 1 shows world HP bar
                dog.healthMax = 140.0f;
                dog.remaining = 26.0f;
                dog.targetEnemy = -1;
                k9w.dogs.push_back(dog);
            }
            a.log.line("Test K9 showcase: 2 Enemy K9 (#%d, #%d) + 3 Friendly K9 Unit dogs", ek0, ek1);
        }
        if (!o.testBossEffect.empty()) {
            const bool emp = (o.testBossEffect == "emp" || o.testBossEffect == "all");
            const bool stunned = (o.testBossEffect == "stunned" || o.testBossEffect == "all");
            const bool sentryTarget = (o.testBossEffect == "sentry" || o.testBossEffect == "all");
            game.testSetBossEffects(emp ? 3.2f : 0.0f, stunned ? 0.50f : 0.0f, sentryTarget);
            if (sentryTarget) {
                for (SentryState& sg : game.mutableState().sentries) {
                    sg.prioActive = true;
                    sg.prioPlayerId = 0;
                    sg.laserOn = true;
                }
            }
            a.log.line("Test boss HUD effect: %s (emp=%d, stunned=%d, sentry=%d)",
                       o.testBossEffect.c_str(), emp ? 1 : 0, stunned ? 1 : 0, sentryTarget ? 1 : 0);
        }
        if (o.testVex) {
            game.jumpToWave(10);
            game.setWavesPaused(true);
            game.removeAllEnemies();
            game.setInvulnerable(true);
            if (!o.testPosSet) {
                game.teleportPlayer({0.0f, 0.0f, 18.5f}, o.testLook ? degToRad(o.testLookYaw) : PI);
            }
            const PlayerState& s = game.state().player;
            const Vec3 forward{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
            const float towardPlayer = s.yaw + PI;
            const bool wideDist = (o.testVexEffect == "napalm" || o.testVexEffect == "rockets" ||
                                   o.testVexEffect == "mortar" || o.testVexEffect == "jump" ||
                                   o.testVexEffect == "all");
            // 5.5 m giant + 6.3 m shield dome: ~16.5-17.2 m distance for full 16:9 framing.
            const float dist = (o.testVexEffect == "landing") ? 14.5f : (wideDist ? 17.2f : 16.5f);
            const Vec3 vexPos{s.pos.x + forward.x * dist, 0.0f, s.pos.z + forward.z * dist};
            const int vexIdx = game.spawnEnemy(EnemyType::CommanderVex, vexPos, towardPlayer);
            if (!o.testVexEffect.empty()) game.setEnemiesStandStill(true);

            GameState& gs = game.mutableState();
            gs.waves.wave = 10;
            gs.waves.phase = WavePhase::Combat;
            gs.waves.sinceWaveStart = 10.0f;
            gs.waves.total = 1;
            gs.waves.left = 1;
            gs.hud.flashblind = 0.0f;
            const int ph = std::clamp(o.testVexPhase, 1, 3);
            if (vexIdx >= 0 && static_cast<std::size_t>(vexIdx) < gs.soldiers.size()) {
                SoldierState& vx = gs.soldiers[static_cast<std::size_t>(vexIdx)];
                gs.vex.active = true;
                gs.vex.soldierIndex = static_cast<std::int16_t>(vexIdx);
                gs.vex.phase = static_cast<std::uint8_t>(ph);
                if (ph == 1) {
                    gs.vex.moduleMask = 0x0Fu;
                    gs.vex.overheated = false;
                    gs.vex.shieldActive = false;
                    gs.vex.shield = 0.0f;
                    vx.health = gs.vex.healthMax;
                } else if (ph == 2) {
                    gs.vex.moduleMask = 0x07u;
                    gs.vex.overheated = false;
                    gs.vex.shieldActive = true;
                    gs.vex.shield = gs.vex.shieldMax * 0.85f;
                    vx.health = gs.vex.healthMax * 0.56f;
                } else {
                    gs.vex.moduleMask = 0x05u;
                    gs.vex.overheated = true;
                    gs.vex.shieldActive = false;
                    gs.vex.shield = 0.0f;
                    vx.health = gs.vex.healthMax * 0.24f;
                }
                gs.vex.health = vx.health;
                if (o.testVexEffect == "landing") {
                    gs.vex.landingActive = true;
                    vx.figure.pos = vexPos + Vec3{0.0f, 2.2f, 0.0f};
                }
            }
            if (o.testVexEffect == "bodyguards" || o.testVexEffect == "all") {
                const Vec3 guardPos = vexPos + right * 4.2f - forward * 0.4f;
                if (game.spawnEnemy(EnemyType::Pyro, guardPos, towardPlayer - 0.30f) >= 0) {
                    gs.waves.total = 2;
                    gs.waves.left = 2;
                }
            }
            if (o.testVexEffect == "blackout") {
                gs.waves.bossBlackoutRemaining = 14.5f;
            }
            if (o.testVexEffect == "buff" || o.testVexEffect == "all") {
                gs.player.vexBuffKind = VexBuffKind::Damage;
                gs.player.vexBuffWaves = 2;
            }
            a.test.vexRun.active = true;
            a.test.vexRun.vexIdx = vexIdx;
            a.test.vexRun.phase = ph;
            a.test.vexRun.vexPos = vexPos;
            a.test.vexRun.playerPos = {s.pos.x, 0.0f, s.pos.z};
            a.test.vexRun.forward = forward;
            a.test.vexRun.right = right;
            a.test.vexRun.effect = o.testVexEffect;
            a.log.line("Test Commander VEX: #%d, Phase %d, Effect=%s", vexIdx, ph,
                       o.testVexEffect.empty() ? "default" : o.testVexEffect.c_str());
        }
        if (o.testLastEnemies) {
            // Test image for arrow indicators of the last 3 enemies (1 in view, 2 off-screen).
            game.jumpToWave(3);
            game.setWavesPaused(true);
            game.removeAllEnemies();
            game.setEnemiesStandStill(true);
            game.setInvulnerable(true);
            const PlayerState& s = game.state().player;
            const Vec3 forward{std::sin(s.yaw), 0.0f, std::cos(s.yaw)};
            const Vec3 right{-std::cos(s.yaw), 0.0f, std::sin(s.yaw)};
            const float towardPlayer = s.yaw + PI;
            int placed = 0;
            if (game.spawnEnemy(EnemyType::Soldier, s.pos + forward * 16.0f + right * 2.0f, towardPlayer) >= 0) ++placed;
            if (game.spawnEnemy(EnemyType::Rusher, s.pos + forward * 4.0f - right * 18.0f, towardPlayer) >= 0) ++placed;
            if (game.spawnEnemy(EnemyType::Armored, s.pos - forward * 14.0f + right * 12.0f, towardPlayer) >= 0) ++placed;
            while (placed < 3 && game.spawnEnemyInSandbox(EnemyType::Soldier) >= 0) ++placed;
            game.mutableState().waves.left = placed;
            game.mutableState().waves.total = placed;
            game.mutableState().waves.sinceWaveStart = 10.0f;
            a.log.line("Test last 3 enemies: %d enemies placed (Wave 3, paused)", placed);
        }
        if (o.testSmokeSet) game.setSmoke({o.testSmoke[0], o.testSmoke[1], o.testSmoke[2]});
        a.world->refreshState();
    }
}

// Open the target menu for --test-image screenshots.
void setupMenuTest(AppState& a) {
    const Options& o = a.o;
    Menu& menu = *a.menu;
    if (o.testImage == "play" || o.testImage == "play_fortress" || o.testImage == "play_pvp" || o.testImage == "play_range") {
        menu.showMainMenuPage(1);
        a.settings.playMode = o.testImage == "play_fortress" ? PLAY_MODE_FORTRESS
                              : o.testImage == "play_pvp"    ? PLAY_MODE_PVP
                              : o.testImage == "play_range"  ? PLAY_MODE_RANGE
                                                             : PLAY_MODE_WAVES;
        a.settings.playParty = o.testImage == "play_fortress" ? PLAY_PARTY_COOP : PLAY_PARTY_SOLO;
    }
    if (o.testImage == "settings" || o.testImage == "settings_controls") {
        a.ui.settingsOpen = true;
        menu.setSettingsTab(0);
    } else if (o.testImage == "settings_display" || o.testImage == "return_menu") {
        a.ui.settingsOpen = true;
        menu.setSettingsTab(1);
    } else if (o.testImage == "settings_audio") {
        a.ui.settingsOpen = true;
        menu.setSettingsTab(2);
        a.audioDevices = Audio::outputDevices();
    } else if (o.testImage == "settings_hud") {
        a.ui.settingsOpen = true;
        menu.setSettingsTab(3);
    } else if (o.testImage == "settings_conflict") {
        a.ui.settingsOpen = true;
        menu.openTestKeyConflict();
    } else if (o.testImage == "settings_defaults") {
        a.ui.settingsOpen = true;
        menu.openTestResetPrompt();
    }
    if (o.testImage == "coop" || o.testImage == "coop_online" || o.testImage == "lobby" || o.testImage == "coop_match") {
        a.ui.coopConnectOpen = true;
        a.ui.coopConnectIsPvp = false;
    }
    if (o.testImage == "pvp" || o.testImage == "pvp_online") {
        a.ui.coopConnectOpen = true;
        a.ui.coopConnectIsPvp = true;
    }
    if (o.testImage == "pvp_lobby" || o.testImage == "pvp_lobby_wait") {
        a.ui.menuCamera.snapTo(MenuView::Lobby);
    }
    if (o.testImage == "workbench" || o.testImage == "loadout" ||
        o.testImage == "workbench_switcher" || o.testImage == "workbench_modify" || o.testImage == "workbench_skins" ||
        o.testImage == "pvp_workbench" || o.testImage == "pvp_workbench_switcher" ||
        o.testImage == "pvp_workbench_modify") {
        a.wb.open = true;
        menu.openWorkbenchFresh();
        if (o.testWorkbenchSlot >= 0) menu.setWorkbenchSwitcherSlot(o.testWorkbenchSlot);
        const std::optional<Slot> testSlotOpt = slotFromId(o.testSlot);
        if (testSlotOpt) menu.setWorkbenchSlot(static_cast<int>(*testSlotOpt));

        if (o.testImage == "loadout" || o.testImage == "pvp_workbench" || o.testWorkbenchLoadout) {
            menu.setWorkbenchPage(WorkbenchPage::Loadout);
        } else if (o.testImage == "workbench_switcher" || o.testImage == "pvp_workbench_switcher") {
            menu.setWorkbenchPage(WorkbenchPage::WeaponSwitcher);
        } else if (o.testImage == "workbench_skins") {
            menu.setWorkbenchPage(WorkbenchPage::Skins);
            if (testSlotOpt && *testSlotOpt == Slot::Charm) menu.setWorkbenchCharms(true);
        } else if (o.testImage == "workbench_modify" || o.testImage == "pvp_workbench_modify") {
            menu.setWorkbenchPage(WorkbenchPage::Modify);
            if (testSlotOpt && !isCosmeticSlot(*testSlotOpt)) menu.setWorkbenchPopoverOpen(true);
        } else {
            // --test-image workbench: starts on Loadout by default; with slot/modify flags opens there directly.
            if (testSlotOpt && isCosmeticSlot(*testSlotOpt)) {
                menu.setWorkbenchPage(WorkbenchPage::Skins);
                menu.setWorkbenchCharms(*testSlotOpt == Slot::Charm);
            } else if (testSlotOpt || o.testWorkbenchDetails || !o.testWorkbenchPreview.empty() || o.testWorkbenchUiOff) {
                menu.setWorkbenchPage(WorkbenchPage::Modify);
                if (testSlotOpt) menu.setWorkbenchPopoverOpen(true);
            } else {
                menu.setWorkbenchPage(WorkbenchPage::Loadout);
            }
        }
        if (o.testWorkbenchDetails) menu.setWorkbenchAllStats(true);
        if (o.testWorkbenchUiOff) menu.setWorkbenchUiHidden(true);
        if (o.testGearSelect >= 0) menu.setWorkbenchGearSelect(o.testGearSelect);
        if (o.testWorkbenchRandom) {
            Random rng(o.testWorkbenchRandomSeed);
            a.wb.loadout.buildOf(a.wb.weapon) = generateRandomBuild(*a.values, a.wb.weapon, a.lock, rng, true, 0.22f);
        }
    }
    // Progress menu: overview, weapons (specific weapon with --test-workbench-weapon), stats.
    if (o.testImage == "progress" || o.testImage == "progress_weapons" || o.testImage == "stats") {
        a.ui.progressOpen = true;
        menu.setProgressTab(o.testImage == "progress" ? 0 : (o.testImage == "progress_weapons" ? 1 : 2));
        if (const std::optional<WeaponClass> k = weaponFromId(o.testWorkbenchWeapon)) menu.setProgressWeapon(static_cast<int>(*k));
    }
    // Player profile: profile page with the requested tab (and optional accessory slot).
    if (o.testImage == "profile" || o.testImage == "profile_banner" || o.testImage == "profile_skin" ||
        o.testImage == "profile_accessories" || o.testImage == "profile_accessories_face" ||
        o.testImage == "profile_accessories_back") {
        a.ui.profileOpen = true;
        const int tab = o.testImage == "profile" ? 0
                        : (o.testImage == "profile_banner" ? 1 : (o.testImage == "profile_skin" ? 2 : 3));
        const int slot = o.testImage == "profile_accessories_face" ? 1
                         : (o.testImage == "profile_accessories_back" ? 2 : 0);
        menu.openProfile(tab, slot);
    }
    if (o.testImage == "sandbox" || o.testImage == "sandbox_waves" || o.testImage == "sandbox_enemies" ||
        o.testImage == "sandbox_player" || o.testImage == "sandbox_overdrive" || o.testImage == "sandbox_fortress") {
        a.ui.sandboxMenuOpen = true;
        const int tab = o.testImage == "sandbox_enemies" ? 1
                        : (o.testImage == "sandbox_player" ? 2
                           : (o.testImage == "sandbox_overdrive" || o.testImage == "sandbox_fortress" ? 3 : 0));
        menu.setSandboxTab(tab);
        if (a.world->game()) {
            a.world->game()->jumpToWave(3);
            a.world->game()->setWavesPaused(true);
            a.world->game()->setBaseInvulnerable(o.testImage == "sandbox_fortress");
            a.world->game()->removeAllEnemies();
            a.world->game()->spawnEnemyInSandbox(EnemyType::Soldier);
            a.world->game()->spawnEnemyInSandbox(EnemyType::Juggernaut);
            a.world->game()->mutableState().waves.sinceWaveStart = 10.0f;
            a.world->refreshState();
            a.prev = a.world->state();
        }
    }
}

// --test-flow: fixed menu flow without input (workbench_test with screenshots; sandbox,
// range, sandbox_quit through main menu, workbench, and pause).
void runTestFlowStep(AppState& a, FrameContext& f) {
    if (a.test.flowTest && a.o.testFlow == "workbench_test") {
        // Workbench in main menu -> "Test in Range" -> Workbench key -> back to same workbench spot.
        // Three images: before, in range, after (image 1 and 3 must match).
        static const double TIMES[] = {0.9, 1.8, 2.0, 3.3, 3.5, 4.8, 5.0};
        if (a.test.flowStep < 7 && f.runtime > TIMES[a.test.flowStep]) {
            switch (a.test.flowStep) {
            case 0: {
                a.wb.loadout = effectiveLoadout(a.playerLoadout, *a.values, a.lock);
                a.wb.weapon = a.wb.loadout.primary;
                a.wb.view = WorkbenchView{};
                a.wb.view.yaw = 0.55f;
                a.wb.view.tilt = 0.12f;
                a.wb.view.zoom = 1.25f;
                a.wb.open = true;
                a.menu->setWorkbenchSlot(static_cast<int>(Slot::Muzzle));
                a.menu->setWorkbenchTab(0);
                a.ui.menuCamera.snapTo(MenuView::Workbench);
                a.log.line("Flow: workbench opened in main menu (weapon %s, slot muzzle, rotated)", weaponId(a.wb.weapon));
                break;
            }
            case 1: a.test.flowImage = "workbench_test_1_vorher"; break;
            case 2: a.test.testRangeClick = true; break; // simulate clicking "Test in Range"
            case 3:
                a.log.line("Flow: in range (scene %s, test active: %s, loadout: %s)", a.sceneName.c_str(),
                           a.wb.rangeTest.active ? "yes" : "no", toText(a.playerLoadout).c_str());
                a.test.flowImage = "workbench_test_2_range";
                break;
            case 4: // simulate pressing workbench key (B) in range
                if (a.wb.rangeTest.active && *a.scene == Scene::Range && !a.ui.inMainMenu) {
                    a.wb.rangeTest.back = true;
                    a.sceneSwitch = 4;
                }
                break;
            case 5:
                a.log.line("Flow: back (workbench open: %s, in main menu: %s, weapon %s, slot %s, tab %d, yaw %.3f, pitch %.3f, zoom %.3f)",
                           a.wb.open ? "yes" : "no", a.ui.inMainMenu ? "yes" : "no", weaponId(a.wb.weapon),
                           slotId(static_cast<Slot>(a.menu->workbenchSlot())), a.menu->workbenchTab(),
                           static_cast<double>(a.wb.view.yaw), static_cast<double>(a.wb.view.tilt),
                           static_cast<double>(a.wb.view.zoom));
                a.test.flowImage = "workbench_test_3_nachher";
                break;
            default: a.done = true; break;
            }
            ++a.test.flowStep;
        }
    } else if (a.test.flowTest) {
        static const double TIMES[] = {0.6, 1.3, 1.8, 2.4, 3.0};
        if (a.test.flowStep < 5 && f.runtime > TIMES[a.test.flowStep]) {
            switch (a.test.flowStep) {
            case 0: // Main menu -> Play -> Sandbox or Range
                a.log.line("Flow: %s selected (loadout before: %s)", a.o.testFlow.c_str(), toText(a.playerLoadout).c_str());
                a.test.testMainAction = a.o.testFlow == "range" ? MenuAction::Range : MenuAction::Sandbox;
                break;
            case 1: // Open workbench and modify: different primary weapon, smoke grenade, one attachment
                a.wb.open = true;
                a.wb.loadout = loadoutFromText("primary=sniper_rifle;tactical=smoke;sniper_rifle:muzzle=silencer");
                sanitize(a.wb.loadout, *a.values);
                a.wb.weapon = a.wb.loadout.primary;
                a.log.line("Flow: workbench open, modified to %s", toText(a.wb.loadout).c_str());
                break;
            case 2: // Close workbench: modification applies
                f.closeWorkbench = true;
                break;
            case 3: // Pause -> Main menu (or quit mid-sandbox)
                a.log.line("Flow: %s (loadout in game: %s)",
                           a.o.testFlow == "sandbox_quit" ? "quit game in sandbox" : "back to main menu",
                           toText(a.playerLoadout).c_str());
                a.ui.pauseOpen = true;
                a.test.testPauseAction = a.o.testFlow == "sandbox_quit" ? MenuAction::Quit : MenuAction::MainMenu;
                break;
            default:
                a.log.line("Flow: in main menu (loadout now: %s)", toText(a.playerLoadout).c_str());
                a.done = true;
                break;
            }
            ++a.test.flowStep;
        }
    }
}

// Save menu test images (main menu, pause, flyby, return_menu, workbench, etc.).
void saveMenuTestImages(AppState& a, const FrameContext& f) {
    const Options& o = a.o;
    Menu& menu = *a.menu;
    if (a.test.menuTest && o.testImage == "return_menu") {
        auto save = [&](int nr, const char* desc) {
            rlDrawRenderBatchActive();
            Image win = LoadImageFromScreen();
            if (win.data) {
                const std::string file = a.output + TextFormat("/rueckkehr_%d.png", nr);
                a.log.line("15s return image %d (%s, mode=%s, %dx%d, rem=%.1fs): %s%s", nr, desc,
                           windowModeName(a.settings.windowMode), a.settings.resolutionWidth,
                           a.settings.resolutionHeight, menu.displayConfirmRemaining(), file.c_str(),
                           ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
                UnloadImage(win);
            }
        };
        if (a.test.returnStep == 0 && f.runtime > 0.6) {
            const int oldMode = a.settings.windowMode;
            const int oldW = a.settings.resolutionWidth;
            const int oldH = a.settings.resolutionHeight;
            a.settings.windowMode = WINDOW_WINDOWED;
            a.settings.resolutionWidth = 1920;
            a.settings.resolutionHeight = 1080;
            a.applyWindow();
            menu.startDisplayConfirm(oldMode, oldW, oldH);
            a.test.returnStartTime = f.runtime;
            a.test.returnStep = 1;
        } else if (a.test.returnStep == 1 && f.runtime - a.test.returnStartTime > 0.25) {
            save(0, "right after switch");
            a.test.returnStep = 2;
        } else if (a.test.returnStep == 2 && menu.isDisplayConfirmActive() && menu.displayConfirmRemaining() <= 10.0) {
            save(1, "after 5 s");
            a.test.returnStep = 3;
        } else if (a.test.returnStep == 3 && menu.isDisplayConfirmActive() && menu.displayConfirmRemaining() <= 5.0) {
            save(2, "after 10 s");
            a.test.returnStep = 4;
        } else if (a.test.returnStep == 4 && menu.isDisplayConfirmActive() && menu.displayConfirmRemaining() <= 1.2) {
            save(3, "just before expiry");
            a.test.returnStep = 5;
        } else if (a.test.returnStep == 5 && !menu.isDisplayConfirmActive()) {
            save(4, "auto reverted");
            a.done = true;
        }
    } else if (a.test.menuTest && o.testImage == "flyby") {
        auto save = [&]() {
            rlDrawRenderBatchActive();
            Image win = LoadImageFromScreen();
            if (win.data) {
                const std::string file = a.output + TextFormat("/fahrt_%d.png", a.test.glideFrame);
                a.log.line("Camera flyby image %d (ratio %.2f%s): %s%s", a.test.glideFrame, a.ui.menuCamera.ratio(),
                           a.wb.open ? ", workbench open" : "", file.c_str(),
                           ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
                UnloadImage(win);
            }
            ++a.test.glideFrame;
        };
        if (a.test.glideFrame == 0 && f.runtime > 1.0) {
            save(); // Main menu before glide starts
            a.test.testMainAction = MenuAction::Workbench; // next frame: simulate clicking "Workbench"
        } else if (a.test.glideFrame >= 1 && a.test.glideFrame <= 6 && a.ui.workbenchAfterGlide >= 0 &&
                   a.ui.menuCamera.target() == MenuView::Workbench &&
                   a.ui.menuCamera.ratio() >= 0.16f * static_cast<float>(a.test.glideFrame)) {
            save();
        } else if (a.test.glideFrame >= 1 && a.test.glideFrame <= 6 && a.wb.open) {
            a.test.glideFrame = 6; // glide was faster than frames: skip remaining
            save();
        } else if (a.test.glideFrame == 7 && a.wb.open) {
            if (a.test.glideOpenSince < 0) a.test.glideOpenSince = a.stats.frames;
            if (a.stats.frames - a.test.glideOpenSince > 40 && a.wb.uiAlpha >= 0.99f) { // workbench with its panels
                save();
                a.done = true;
            }
        }
    } else if (a.test.menuTest && !a.test.testImageSaved && f.runtime > o.testImageAfter && !a.test.testCoopRound) {
        a.test.testImageSaved = true;
        rlDrawRenderBatchActive();
        Image win = LoadImageFromScreen();
        if (win.data) {
            const std::string file = a.output + "/" + o.testImage + ".png";
            a.log.line("Menu image (%s): %s%s", o.testImage.c_str(), file.c_str(),
                       ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
            UnloadImage(win);
        }
        if (o.testImage == "alt_tab") {
            a.log.line("Alt-Tab probe: pause %s, tick at image %llu", a.ui.pauseOpen ? "open" : "NOT open",
                       static_cast<unsigned long long>(a.world->state().tick));
        }
        if (f.menuScene) {
            const MenuSceneCounts mc = lastMenuSceneCounts();
            a.log.line("Menu scene: primary %d parts, pistol %d, grenades %d, plates %d, lobby figures %d, "
                       "terrain outside gate %d (loadout: %s)",
                       mc.primary, mc.pistol, mc.grenades, mc.plates, mc.figures, mc.terrain,
                       toText(a.playerLoadout).c_str());
        }
        if (o.testImage == "coop" || o.testImage == "lobby") {
            const ServerStatus ss = menu.coopServerStatus();
            a.log.line("Co-op tab: server %s:%d %s, ping %d ms, %d/%d players, server info: %s",
                       a.settings.activeCoopServer().c_str(), a.settings.activeCoopPort(),
                       ss.state == ServerStatus::State::Reachable
                           ? "reachable"
                           : (ss.state == ServerStatus::State::Unreachable ? "unreachable" : "querying"),
                       ss.pingMs, ss.players, ss.maxPlayers, ss.hasInfo ? "yes" : "no");
            for (std::size_t idx = 0; idx < a.settings.coopFavorites.size(); ++idx) {
                const CoopFavorite& fav = a.settings.coopFavorites[idx];
                a.log.line("Co-op favorite %d: [%s] [%s] [%d]", static_cast<int>(idx) + 1, fav.name.c_str(), fav.address.c_str(),
                           fav.port);
            }
            a.saveSettingsNow(); // only with --settings: verifies favorites survive save & load
            if (f.lobbyPhase) {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    const LobbyPlayerInfo& info = a.coop->lobby().players[static_cast<std::size_t>(p)];
                    if (info.occupied) a.log.line("Lobby slot %d: %s, %s", p + 1, info.name.c_str(), info.loadoutText.c_str());
                }
            }
        }
        a.done = true;
    }

    // Test switch: save the window with workbench as an image (as the player sees it).
    if (o.testWorkbench && a.wb.open && !a.test.workbenchImageSaved && f.runtime > 1.0) {
        a.test.workbenchImageSaved = true;
        rlDrawRenderBatchActive();
        Image win = LoadImageFromScreen();
        if (win.data) {
            const std::string file = a.output + "/workbench.png";
            a.log.line("Workbench image: %s%s", file.c_str(), ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
            UnloadImage(win);
        }
    }

    // Test switch: save the window with results screen as an image.
    if (o.testResults && a.ui.resultsOpen && !a.test.resultsImageSaved && f.runtime > 1.0) {
        a.test.resultsImageSaved = true;
        rlDrawRenderBatchActive();
        Image win = LoadImageFromScreen();
        if (win.data) {
            const std::string file = a.output + "/results.png";
            a.log.line("Results image: %s%s", file.c_str(), ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
            UnloadImage(win);
        }
    }

    // Test switch: save the window with menu as an image (as the player sees it).
    if (o.testMenu && !a.test.menuImageSaved && f.runtime > 1.0) {
        a.test.menuImageSaved = true;
        rlDrawRenderBatchActive();
        Image win = LoadImageFromScreen();
        if (win.data) {
            const std::string file = a.output + "/menu.png";
            a.log.line("Menu image: %s%s", file.c_str(), ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
            UnloadImage(win);
        }
    }
    if (o.testSoundTest && !a.test.soundTestImageSaved && f.runtime > 0.6) {
        a.test.soundTestImageSaved = true;
        rlDrawRenderBatchActive();
        Image win = LoadImageFromScreen();
        if (win.data) {
            const std::string file = a.output + "/sound_preview.png";
            a.log.line("Sound test image: %s%s", file.c_str(), ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
            UnloadImage(win);
        }
        a.done = true;
    }
}

// Screenshot at --screenshot-tick: log what is in the frame (effects, lights, enemies, audio).
void writeScreenshotReport(AppState& a) {
    const Renderer& renderer = *a.renderer;
    const Effects& effects = *a.effects;
    a.log.line("Effects in frame: %d boxes (%d bullet holes, %d particles, %d casings, %d magazines active)",
               a.stats.effectBoxesInFrame, effects.holes(), effects.particles(), effects.casings(), effects.magazines());
    a.log.line("Soft particles in frame: %d (%d from effects; %d clouds, %d scorch marks active; depth copied: %s)",
               renderer.lastSoft(), a.stats.effectSoftInFrame, effects.plumes(), effects.scorches(),
               renderer.softOk() ? "yes" : "NO");
    a.log.line("Light flashes in frame: %d", renderer.lastLights());
    a.log.line("Camera shake in frame: yaw %.2f deg, pitch %.2f deg, roll %.2f deg",
               a.stats.lastShake[0] * 180.0f / PI, a.stats.lastShake[1] * 180.0f / PI,
               a.stats.lastShake[2] * 180.0f / PI);
    a.log.line("Camera kick in frame: roll %.2f deg, FOV %+.1f %%", a.stats.lastShake[3] * 180.0f / PI,
               100.0f * a.stats.lastShake[4]);
    int lying = 0, fading = 0;
    for (const SoldierState& s : a.world->state().game.soldiers) {
        if (!s.corpse) continue;
        ++lying;
        fading += corpseFade(s.corpseAge) > 0.0f ? 1 : 0;
    }
    for (const Corpse& b : a.world->state().game.corpses) {
        ++lying;
        fading += corpseFade(b.age) > 0.0f ? 1 : 0;
    }
    a.log.line("Lying bodies: %d (%d fading out)", lying, fading);
    {
        const PlayerState& sp = a.world->state().game.player;
        const LowHealthAudio lh = lowHealthAudio(sp);
        const std::string bpm = lh.beatsPerMin > 0.0f
                                    ? std::to_string(static_cast<int>(std::lround(lh.beatsPerMin))) + " bpm"
                                    : std::string("off");
        a.log.line("Low health: health %.0f, muffle %.2f, heartbeat %s", sp.health, lh.muffle, bpm.c_str());
    }
    {
        const HudState& hs = a.world->state().game.hud;
        int streaks = 0, medals = 0;
        for (const AwardPopup& m : hs.awards) (m.streak ? streaks : medals) += 1;
        a.log.line("HUD: kill feed %d lines, %d streaks and %d medals shown, XP chain %d",
                   static_cast<int>(hs.killFeed.size()), streaks, medals, effects.xpChain());
    }
    if (!a.world->state().game.smoke.empty()) {
        std::string vis;
        const auto& soldiers = a.world->state().game.soldiers;
        for (std::size_t i = 0; i < soldiers.size(); ++i) {
            if (!soldiers[i].alive) continue;
            const Vec3 chest = soldiers[i].figure.pos + Vec3{0.0f, 1.3f, 0.0f};
            vis += TextFormat("%s%d: %s", vis.empty() ? "" : ", ", static_cast<int>(i),
                              a.world->game()->visibleFromPlayer(chest) ? "free" : "occluded");
        }
        a.log.line("Visibility to enemies (core): %s", vis.empty() ? "no enemies" : vis.c_str());
    }
}

// Weapon check bench (--test-weapon-bench): save eight views of the weapon sequentially (incl. studio hands view).
void saveWeaponCheckBenchView(AppState& a) {
    static constexpr const char* BENCH_NAMES[8] = {
        "view_left.png",   "view_empty.png", "view_right.png", "view_top.png",
        "view_bottom.png", "view_front.png", "view_angle.png", "view_hands.png",
    };
    if (a.test.benchStep >= 0 && a.test.benchStep < 8) {
        const std::string file = a.output + "/" + BENCH_NAMES[a.test.benchStep];
        a.log.line("Check bench view %d/8: %s%s", a.test.benchStep + 1, file.c_str(),
                   saveScreenshot(*a.renderer, file) ? "" : "  (ERROR)");
        ++a.test.benchStep;
    }
    if (a.test.benchStep >= 8) {
        // Geometry check (current build + full check) & calibration data for 1 cm grid as JSON.
        WeaponPose pose;
        pose.hands = false;
        WeaponModel curModel;
        if (a.wb.specialWeapon != SpecialWeaponModel::None) {
            buildSpecialWeaponModel(a.wb.specialWeapon, pose, curModel);
        } else {
            buildWeaponModel(partsOf(*a.values, a.wb.loadout.buildOf(a.wb.weapon), a.wb.weapon), pose,
                             curModel, a.wb.weapon);
        }
        const GeometryReport curGeo = checkWeaponModel(curModel);
        const WeaponFullReport full = a.wb.specialWeapon != SpecialWeaponModel::None
                                          ? checkSpecialWeaponFull(a.wb.specialWeapon)
                                          : checkWeaponFull(*a.values, a.wb.weapon);

        const int wPx = a.renderer->width();
        const int hPx = a.renderer->height();
        const WeaponCheckMeta& meta = a.test.benchMetaLeft;
        const float imgHeightCm = meta.frameHeightMeters * 100.0f;
        const float pxPerCm = imgHeightCm > 1.0e-5f ? static_cast<float>(hPx) / imgHeightCm : 1.0f;
        const float originX = 0.5f * static_cast<float>(wPx) - (meta.center.z * 100.0f) * pxPerCm;
        const float originY = 0.5f * static_cast<float>(hPx) + (meta.center.y * 100.0f) * pxPerCm;
        const Vec3 dim = meta.aabbMax - meta.aabbMin;

        const std::string metaFile = a.output + "/bench_meta.json";
        if (std::FILE* f = std::fopen(metaFile.c_str(), "wb")) {
            std::fprintf(
                f,
                "{\n"
                "  \"kennung\": \"%s\",\n"
                "  \"breite\": %d,\n"
                "  \"hoehe\": %d,\n"
                "  \"teile_anzahl\": %d,\n"
                "  \"aabb_min_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"aabb_max_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"groesse_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"mitte_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"bild_hoehe_cm\": %.4f,\n"
                "  \"pixel_pro_cm\": %.4f,\n"
                "  \"ursprung_px\": [%.3f, %.3f],\n"
                "  \"geometrie_aktuell\": {\n"
                "    \"sauber\": %s,\n"
                "    \"inseln\": %zu,\n"
                "    \"z_fights_kritisch\": %zu,\n"
                "    \"z_fights_gleich\": %zu,\n"
                "    \"ungueltige_matrizen\": %d\n"
                "  },\n"
                "  \"geometrie_komplett\": {\n"
                "    \"sauber\": %s,\n"
                "    \"gepruefte_attachments\": %d,\n"
                "    \"attachment_fehler\": %zu,\n"
                "    \"gepruefte_haltungen\": %d,\n"
                "    \"haltungs_fehler\": %zu,\n"
                "    \"z_fights_kritisch\": %d,\n"
                "    \"z_fights_gleich\": %d\n"
                "  }\n"
                "}\n",
                a.wb.specialWeapon != SpecialWeaponModel::None ? specialWeaponModelId(a.wb.specialWeapon)
                                                               : weaponId(a.wb.weapon),
                wPx, hPx, meta.partCount,
                meta.aabbMin.x * 100.0f, meta.aabbMin.y * 100.0f,
                meta.aabbMin.z * 100.0f, meta.aabbMax.x * 100.0f,
                meta.aabbMax.y * 100.0f, meta.aabbMax.z * 100.0f,
                dim.x * 100.0f, dim.y * 100.0f, dim.z * 100.0f,
                meta.center.x * 100.0f, meta.center.y * 100.0f,
                meta.center.z * 100.0f, imgHeightCm, pxPerCm, originX, originY,
                curGeo.isClean() ? "true" : "false", curGeo.islands.size(), curGeo.criticalZFights.size(),
                curGeo.sameMaterialZFights.size(), curGeo.invalidMatrices,
                full.isClean() ? "true" : "false", full.checkedAttachments, full.attachmentErrors.size(),
                full.checkedPoses, full.poseErrors.size(), full.totalCriticalZFights,
                full.totalSameMaterialZFights);
            std::fclose(f);
            a.log.line("Check bench metadata written: %s", metaFile.c_str());
        }
        a.done = true;
    }
}

} // namespace milly::main_internal
