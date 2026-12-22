// Main client menu layer: draw all menus over the rendered frame —
// first run, main menu, pause, sandbox, co-op, lobby, results, debug, settings,
// progress, profile, sound test, account, and workbench.
#include "client/main_internal.h"

#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/hud.h"
#include "client/keys.h"
#include "client/options.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/settings.h"
#include "client/text.h"
#include "client/update_start.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace milly::main_internal {

namespace {

void openProgressMenu(AppState& a) {
    if (a.progressOn) refreshChallenges(a.progress, *a.values, a.today());
    a.ui.progressOpen = true;
    a.log.line("Progress menu opened");
}

void openSettingsMenu(AppState& a) {
    a.ui.settingsOpen = true;
    if (a.audioDevices.empty()) a.audioDevices = Audio::outputDevices();
}

void openAccountOrTab(AppState& a) {
    if (a.online.active) {
        a.menu->setSettingsTab(4);
        openSettingsMenu(a);
    } else {
        a.online.accountOpen = true;
        a.online.accountAtStartup = false;
        a.accountClient->clearError();
    }
}

void drawStartAndMainMenu(AppState& a, FrameContext& f) {
    if (a.ui.inMainMenu && a.ui.firstRunOpen) {
        // First run: mouse sensitivity, FOV, and player name before main menu.
        const FirstRunResult fr = a.menu->drawFirstRun(a.settings);
        if (fr.changed) a.settings.clamp();
        if (fr.done) {
            a.ui.firstRunOpen = false;
            a.settings.clamp();
            a.saveSettingsNow();
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
            a.log.line("First run completed: sensitivity %.2f, FOV %.0f deg, name \"%s\"",
                       a.settings.mouseSensitivity, a.settings.fov, a.settings.playerName.c_str());
        }
        return;
    }

    if (a.ui.inMainMenu && a.online.accountOpen) {
        // Account menu: sign in, register, play offline, or sign out.
        AccountMenuData ad;
        ad.loggedIn = a.online.active;
        ad.working = a.accountClient->isWorking();
        ad.atStartup = a.online.accountAtStartup;
        ad.accountName = a.accountClient->username();
        ad.statusText = Tw(a.accountClient->statusText());
        ad.error = Tw(a.accountClient->error());
        ad.apiUrl = OFFICIAL_ACCOUNT_API;
        const AccountMenuResult ar = a.menu->drawAccount(ad);
        if (ar.login) a.accountClient->login(OFFICIAL_ACCOUNT_API, ar.name, ar.password);
        if (ar.registerAccount) a.accountClient->registerAccount(OFFICIAL_ACCOUNT_API, ar.name, ar.password);
        if (ar.logout) {
            a.accountClient->logout();
            a.switchToOffline();
            a.online.accountOpen = false;
            a.online.accountAtStartup = false;
            a.ui.message = Tw("Signed out – local offline save data active");
            a.ui.messageColor = Color{255, 222, 110, 255};
            a.ui.messageUntil = f.runtime + 3.5;
        }
        if (ar.playOffline || ar.close) {
            a.online.accountOpen = false;
            a.online.accountAtStartup = false;
            a.accountClient->clearError();
        }
        return;
    }

    if (!(a.ui.inMainMenu && !a.wb.open && !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.progressOpen &&
          !a.ui.profileOpen && !f.coopOverlay && !a.wb.fadingOut &&
          (a.ui.workbenchAfterGlide < 0 || (a.ui.mainMenuFadingOut && a.ui.mainMenuUiAlpha > 0.005f)))) {
        return;
    }

    const bool currentlyFadingOut = a.ui.workbenchAfterGlide >= 0 && a.ui.mainMenuFadingOut;
    bool drawNow = true;
    if (!currentlyFadingOut && a.ui.mainMenuOwnFade && a.ui.mainMenuUiAlpha < 1.0f) {
        // When returning from the workbench, wait until the camera passes the midpoint,
        // then fade the main menu in smoothly over ~0.15 s.
        if (a.ui.menuCamera.ratio() >= 0.52f || a.ui.menuCamera.arrived()) {
            a.ui.mainMenuUiAlpha = std::min(1.0f, a.ui.mainMenuUiAlpha + f.uiDt / UI_FADE_DURATION);
        } else {
            drawNow = false;
        }
    }
    if (!drawNow) return;

    MainMenuData md;
    md.values = a.values.get();
    md.progress = a.progressOn ? &a.progress : nullptr;
    md.weapon = Tw(a.values->baseWeapon(a.playerLoadout.primary).name);
    if (a.progressOn) md.weaponLevel = weaponLevel(a.values->progress, a.progress.weapon(a.playerLoadout.primary).xp).level;
    md.online = a.online.active;
    md.accountName = a.accountClient->username();
    if (a.o.testImage == "main_menu_online") {
        // Test image: how the profile card looks when signed in (without account or network).
        md.online = true;
        md.accountName = "Testspieler";
    }
    md.appearance = &a.buildStore.appearance;
    md.profileTextures = &a.renderer->skinPreviewTextures();
    md.hardcore = &a.hardcoreMode;
    md.playMode = &a.settings.playMode;
    md.playParty = &a.settings.playParty;
    const int previousPlayMode = a.settings.playMode, previousPlayParty = a.settings.playParty;
    md.locked = currentlyFadingOut;
    md.skipFadeIn = a.ui.mainMenuOwnFade || currentlyFadingOut;
    md.versionText = a.packageVersion.empty()
                     ? std::string(TextFormat(Tw("Milly  ·  M6  ·  Network v%u"), static_cast<unsigned>(NET_PROTOCOL_VERSION)))
                     : std::string(TextFormat(Tw("Milly  ·  M6  ·  %s  ·  Network v%u"), a.packageVersion.c_str(),
                                              static_cast<unsigned>(NET_PROTOCOL_VERSION)));
    // Camera glides onto tactical table (~0.35 s), main menu fades out smoothly (~0.15 s).
    auto openWorkbench = [&](int tab) {
        if (a.progressOn && !a.online.active) refreshChallenges(a.progress, *a.values, a.today());
        a.wb.loadout = effectiveLoadout(a.playerLoadout, *a.values, a.lock);
        a.wb.weapon = a.wb.loadout.primary;
        a.wb.returnWeapon = a.wb.weapon;
        a.wb.view = WorkbenchView{};
        setWorkbenchStageMode(a.wb.view, WorkbenchStageMode::Loadout, true);
        a.ui.workbenchAfterGlide = tab;
        a.ui.mainMenuFadingOut = true;
        a.ui.mainMenuOwnFade = true;
        a.wb.fadingOut = false;
        if (a.audioOn && a.live) a.audio->play(SoundId::WorkbenchOpen);
    };
    if (a.ui.mainMenuUiAlpha < 0.999f || currentlyFadingOut) {
        a.menu->setUiAlpha(smoothstep(a.ui.mainMenuUiAlpha), !currentlyFadingOut);
    }
    MenuAction mainAction = a.menu->drawMainMenu(md);
    if (a.settings.playMode != previousPlayMode || a.settings.playParty != previousPlayParty) a.saveSettingsNow();
    if (!currentlyFadingOut && a.test.testMainAction != MenuAction::None) {
        mainAction = a.test.testMainAction; // test switch simulates clicking this item
        a.test.testMainAction = MenuAction::None;
    }
    if (currentlyFadingOut) return;

    switch (mainAction) {
    case MenuAction::Play:
        a.setSandbox(false);
        if (a.online.active) {
            // Online Solo (Classic Waves): cheat-safe private room on the server (starts directly without lobby).
            a.online.soloStarting = true;
            a.accountClient->requestGameTicket(GameModeRequest::Solo, false, {}, a.hardcoreMode, false, false);
            a.ui.message = Tw("Starting Online Solo on the server …");
            a.ui.messageColor = Color{130, 225, 255, 255};
            a.ui.messageUntil = f.runtime + 6.0;
        } else {
            a.sceneSwitch = 3;
        }
        break;
    case MenuAction::FortressPlay:
        a.setSandbox(false);
        if (a.online.active) {
            // Online Solo (Operation Fortress): cheat-safe private Fortress room on the server.
            a.online.soloStarting = true;
            a.accountClient->requestGameTicket(GameModeRequest::Solo, false, {}, a.hardcoreMode, false, true);
            a.ui.message = Tw("Starting Operation Fortress Solo on the server …");
            a.ui.messageColor = Color{130, 225, 255, 255};
            a.ui.messageUntil = f.runtime + 6.0;
        } else {
            a.sceneSwitch = 5;
        }
        break;
    case MenuAction::Range:
        a.setSandbox(false);
        a.wb.rangeTest = RangeTestState{};
        a.wb.rangeTest.origin = RangeOrigin::MainMenu;
        a.wb.rangeTest.starting = true;
        a.wb.rangeTest.mainPage = a.menu->mainMenuPage();
        a.sceneSwitch = 1;
        break;
    case MenuAction::Sandbox:
        a.setSandbox(true);
        a.sceneSwitch = 3; // Classic Wave Sandbox on industrial map with everything unlocked
        break;
    case MenuAction::FortressSandbox:
        a.setSandbox(true);
        a.sceneSwitch = 5; // Operation Fortress Sandbox with everything unlocked
        break;
    case MenuAction::Coop:
        a.ui.coopConnectOpen = true;
        a.ui.coopConnectIsPvp = false;
        a.ui.coopConnectIsFortress = false;
        if (a.online.active) a.accountClient->fetchRooms();
        if (a.realPlay && !a.o.noUpdate && !a.packageVersion.empty()) requestUpdateCheck(false);
        break;
    case MenuAction::FortressCoop:
        a.ui.coopConnectOpen = true;
        a.ui.coopConnectIsPvp = false;
        a.ui.coopConnectIsFortress = true;
        if (a.online.active) a.accountClient->fetchRooms();
        if (a.realPlay && !a.o.noUpdate && !a.packageVersion.empty()) requestUpdateCheck(false);
        break;
    case MenuAction::Pvp:
        a.ui.coopConnectOpen = true;
        a.ui.coopConnectIsPvp = true;
        a.ui.coopConnectIsFortress = false;
        if (a.online.active) a.accountClient->fetchRooms();
        if (a.realPlay && !a.o.noUpdate && !a.packageVersion.empty()) requestUpdateCheck(false);
        break;
    case MenuAction::Account: openAccountOrTab(a); break;
    case MenuAction::Profile:
        a.ui.profileOpen = true;
        a.menu->openProfile(a.menu->profileTab());
        break;
    case MenuAction::Workbench: openWorkbench(0); break;
    case MenuAction::Progress: openProgressMenu(a); break;
    case MenuAction::Settings: openSettingsMenu(a); break;
    case MenuAction::Quit: f.quitRequested = true; break;
    default: break;
    }
}

void drawPauseMenu(AppState& a, FrameContext& f) {
    if (!(a.ui.pauseOpen && !a.wb.open && !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.progressOpen)) return;

    PauseData pd;
    pd.coop = f.realCoopInGame;
    const WaveState& pw = a.world->state().game.waves;
    pd.roundRunning = isWaveScene(*a.scene) && pw.phase != WavePhase::End && pw.phase != WavePhase::Off;
    pd.sandbox = a.sandbox && isWaveScene(*a.scene) && !f.coopInGame;
    if (*a.scene == Scene::Pvp1v1) {
        pd.location = T("pvp.pause_location", "1v1 Duel · Killhouse");
        if (f.realCoopInGame && !a.coop->roomCode().empty() && a.coop->roomCode() != "LOKAL" && a.coop->roomCode() != "PVP1") {
            pd.location += Tw("  ·  Room ") + a.coop->roomCode();
        }
        const PvpState& pp = a.world->state().game.pvp;
        if (pp.active) {
            const int os = std::clamp<int>(a.coop->ownSlot(), 0, 1);
            pd.location += "  ·  " + std::to_string(pp.score[static_cast<std::size_t>(os)]) + " - " +
                           std::to_string(pp.score[static_cast<std::size_t>(1 - os)]);
        }
    } else if (isWaveScene(*a.scene)) {
        const bool isFort = *a.scene == Scene::Fortress;
        pd.location = f.coopInGame
                          ? (a.coop->isSolo() ? (isFort ? "Operation Fortress (Online-Solo)" : "Online-Solo")
                                              : (isFort ? "Operation Fortress (Co-op)" : "Co-op"))
                          : (a.sandbox ? (isFort ? Tw("Sandbox · Operation Fortress") : Tw("Sandbox"))
                                       : (isFort ? Tw("Operation Fortress (Offline)") : Tw("Wave Mode (Offline)")));
        if (f.realCoopInGame && !a.coop->roomCode().empty() && a.coop->roomCode() != "LOKAL" &&
            a.coop->roomCode() != "SOLO" && a.coop->roomCode() != "FORT") {
            pd.location += Tw("  ·  Room ") + a.coop->roomCode();
        }
        if (pw.wave >= 1) pd.location += Tw("  ·  Wave ") + std::to_string(pw.wave);
        if (pw.paused) pd.location += Tw("  ·  Waves stopped");
    } else {
        pd.location = *a.scene == Scene::Range ? (a.sandbox ? Tw("Sandbox (Shooting Range)") : Tw("Shooting Range")) : Tw("Test Map");
    }
    MenuAction pauseAction = a.menu->drawPause(pd);
    if (a.test.testPauseAction != MenuAction::None) {
        pauseAction = a.test.testPauseAction; // test switch simulates clicking this item
        a.test.testPauseAction = MenuAction::None;
    }
    switch (pauseAction) {
    case MenuAction::Resume: a.ui.pauseOpen = false; break;
    case MenuAction::SandboxMenu:
        a.ui.pauseOpen = false;
        a.ui.sandboxMenuOpen = true;
        break;
    case MenuAction::Progress: openProgressMenu(a); break;
    case MenuAction::Settings: openSettingsMenu(a); break;
    case MenuAction::EndRound:
        a.ui.pauseOpen = false;
        a.ui.sandboxMenuOpen = false;
        if (f.realCoopInGame) {
            if (!a.coop->allUnlocked() && !a.coop->withAccount()) a.finishRound("Left co-op");
            a.coop->disconnect();
            a.online.soloPauseSent = false;
            if (a.online.active) a.accountClient->reloadProfile();
            a.sceneSwitch = 4;
        } else if (f.coopInGame && a.coop->isSolo()) {
            a.online.soloPauseSent = false;
            a.coop->endRoundOnServer();
            if (a.audioOn) a.audio->play(SoundId::StingerEnd);
            a.log.line("Online Solo: round ended (pause menu)");
        } else if (a.world->game() && isWaveScene(*a.scene) &&
                   a.world->state().game.waves.phase != WavePhase::Off &&
                   a.world->state().game.waves.phase != WavePhase::End) {
            a.world->game()->endRoundNow();
            a.world->refreshState();
            a.prev = a.world->state();
            // Commit immediately so enemies don't keep shooting the living player behind the results screen.
            a.finishRound("Round ended (pause menu)");
            a.progressPhase = a.world->state().game.waves.phase;
            a.ui.roundManuallyEnded = true;
            if (a.audioOn) a.audio->play(SoundId::StingerEnd);
            a.log.line("Round ended (pause menu, tick %llu)", static_cast<unsigned long long>(a.world->state().tick));
        } else {
            // Range, test map, or waves without active phase: go directly to main menu.
            a.sceneSwitch = 4;
        }
        break;
    case MenuAction::MainMenu:
        if (a.coop->isActive()) {
            if (!a.coop->allUnlocked() && !a.coop->withAccount()) a.finishRound("Left co-op");
            a.coop->disconnect();
            a.online.soloPauseSent = false;
            if (a.online.active) a.accountClient->reloadProfile();
        }
        a.sceneSwitch = 4;
        break;
    case MenuAction::Quit: f.quitRequested = true; break;
    default: break;
    }
}

void drawSandboxMenu(AppState& a, const FrameContext& f) {
    if (!(a.ui.sandboxMenuOpen && a.sandbox && a.isGame && isWaveScene(*a.scene) && a.world->game() &&
          !a.wb.open && !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.progressOpen && !a.ui.pauseOpen &&
          !a.ui.resultsOpen)) {
        return;
    }
    Game& game = *a.world->game();
    const GameState& gs = game.state();
    SandboxData sd;
    sd.fortressMode = *a.scene == Scene::Fortress;
    sd.currentWave = gs.waves.wave;
    sd.phase = gs.waves.phase;
    sd.enemiesAlive = game.livingSoldiers();
    sd.enemiesRemaining = gs.waves.left;
    sd.wavesPaused = game.wavesPaused();
    sd.invulnerable = game.isInvulnerable();
    sd.overdriveActive = gs.overdrive.active;
    sd.overdriveMutator1 = gs.overdrive.mutators[0];
    sd.overdriveMutator2 = gs.overdrive.mutators[1];
    sd.overdriveMidEvent = gs.overdrive.midWaveEvent;
    sd.overdriveUpgradeTiers = totalUpgradeTiers(gs.player.overdrive);
    sd.fortressCash = gs.player.fortress.cash;
    sd.fortressSectorsUnlocked = 0;
    for (int sid = 0; sid < FORTRESS_SECTOR_COUNT; ++sid) {
        if ((gs.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sid)) != 0u) {
            ++sd.fortressSectorsUnlocked;
        }
    }
    sd.fortressBaseInvulnerable = game.isBaseInvulnerable();
    sd.fortressDamagedPads = 0;
    for (const FortressPadState& pad : gs.fortress.pads) {
        if (pad.active() && pad.hpMax > 0.1f && pad.hp < pad.hpMax - 0.5f) {
            ++sd.fortressDamagedPads;
        }
    }
    const SandboxResult sr = a.menu->drawSandbox(sd);
    bool worldUpdated = false;
    if (sr.startWave > 0) {
        game.jumpToWave(sr.startWave);
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: Wave ") + std::to_string(sr.startWave) + Tw(" started");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.nextWave) {
        game.skipWave();
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: Wave ") + std::to_string(game.state().waves.wave) + Tw(" started");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.toggleWavesPause) {
        const bool next = !game.wavesPaused();
        game.setWavesPaused(next);
        worldUpdated = true;
        a.ui.message = next ? Tw("Sandbox: Waves stopped") : Tw("Sandbox: Waves resumed");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.spawnEnemy >= 0 && sr.spawnEnemy < ENEMY_TYPE_COUNT) {
        const auto type = static_cast<EnemyType>(sr.spawnEnemy);
        worldUpdated = true;
        if (type == EnemyType::CommanderVex) {
            if (game.spawnVexInSandbox(1, false) < 0) {
                a.ui.message = Tw("Commander VEX is already active");
                a.ui.messageColor = Color{255, 140, 130, 255};
                a.ui.messageUntil = f.runtime + 2.5;
            }
        } else {
            const int targetCount = std::clamp(sr.spawnCount, 1, 5);
            int spawned = 0;
            for (int n = 0; n < targetCount; ++n) {
                if (game.spawnEnemyInSandbox(type) < 0) break;
                ++spawned;
            }
            if (spawned == 0) {
                a.ui.message = Tw("No free space for another enemy");
                a.ui.messageColor = Color{255, 140, 130, 255};
                a.ui.messageUntil = f.runtime + 2.5;
            } else if (spawned < targetCount) {
                a.ui.message = Tf("sandbox.spawned_partial", "Sandbox: {0}/{1} enemies spawned (limit reached)",
                                  {std::to_string(spawned), std::to_string(targetCount)});
                a.ui.messageColor = Color{255, 222, 110, 255};
                a.ui.messageUntil = f.runtime + 2.5;
            } else if (spawned > 1) {
                a.ui.message = Tf("sandbox.spawned_multi", "Sandbox: {0}x enemies spawned", {std::to_string(spawned)});
                a.ui.messageColor = Color{150, 255, 150, 255};
                a.ui.messageUntil = f.runtime + 2.0;
            }
        }
    }
    if (sr.clearAllEnemies) {
        game.removeAllEnemies();
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: All enemies removed");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.toggleInvulnerable) {
        const bool next = !game.isInvulnerable();
        game.setInvulnerable(next);
        a.ui.message = next ? Tw("Sandbox: Invulnerability ON") : Tw("Sandbox: Invulnerability OFF");
        a.ui.messageColor = next ? Color{110, 215, 255, 255} : Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.healAndPlates) {
        game.healAndArmorFull();
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: Health & Plates full");
        a.ui.messageColor = Color{150, 255, 150, 255};
        a.ui.messageUntil = f.runtime + 2.0;
    }
    if (sr.ammoAndGrenades) {
        game.refillAmmoAndGrenades();
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: Ammo & Grenades full");
        a.ui.messageColor = Color{150, 255, 150, 255};
        a.ui.messageUntil = f.runtime + 2.0;
    }
    if (sr.allKillstreaks) {
        game.grantAllKillstreaks();
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: All killstreaks ready");
        a.ui.messageColor = Color{150, 255, 150, 255};
        a.ui.messageUntil = f.runtime + 2.0;
    }
    if (sr.toggleOverdrive) {
        const bool next = !gs.overdrive.active;
        game.sandboxSetOverdriveActive(next);
        worldUpdated = true;
        a.ui.message = next ? Tw("Sandbox: Overdrive ON") : Tw("Sandbox: Overdrive OFF");
        a.ui.messageColor = Color{255, 210, 60, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.cycleMutator1 || sr.cycleMutator2) {
        const int slot = sr.cycleMutator1 ? 0 : 1;
        const int nextVal = (static_cast<int>(gs.overdrive.mutators[static_cast<std::size_t>(slot)]) + 1) %
                            (CHAOS_MUTATOR_COUNT + 1);
        const ChaosMutator nextMut = static_cast<ChaosMutator>(nextVal);
        game.sandboxSetMutator(slot, nextMut);
        worldUpdated = true;
        a.ui.message = std::string(Tw("Sandbox: Mutator ")) + std::to_string(slot + 1) + " -> " + chaosMutatorName(nextMut);
        a.ui.messageColor = Color{255, 210, 60, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.cycleMidEvent) {
        const int nextVal = (static_cast<int>(gs.overdrive.midWaveEvent) + 1) % (MID_WAVE_EVENT_COUNT + 1);
        const MidWaveEvent nextEv = static_cast<MidWaveEvent>(nextVal);
        game.sandboxSetMidWaveEvent(nextEv);
        worldUpdated = true;
        a.ui.message = std::string(Tw("Sandbox: Event -> ")) + midWaveEventName(nextEv);
        a.ui.messageColor = Color{255, 210, 60, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.grantNextUpgrade) {
        RunUpgrade target = RunUpgrade::Multishot;
        for (int i = 0; i < RUN_UPGRADE_COUNT; ++i) {
            if (gs.player.overdrive.upgradeTiers[static_cast<std::size_t>(i)] < RUN_UPGRADE_MAX_TIER) {
                target = static_cast<RunUpgrade>(i);
                break;
            }
        }
        game.sandboxGrantUpgrade(target);
        worldUpdated = true;
        a.ui.message = std::string(Tw("Sandbox: Granted ")) + runUpgradeName(target);
        a.ui.messageColor = Color{150, 255, 150, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.triggerUpgradeDraft) {
        game.sandboxTriggerUpgradeDraft();
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = Tw("Sandbox: Upgrade Draft opened");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.spawnMysteryCrate) {
        game.sandboxSpawnMysteryCrate(sr.spawnMysteryForce);
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = sr.spawnMysteryForce == 1 ? Tw("Sandbox: Mystery Crate (Treat)")
                                                 : (sr.spawnMysteryForce == 2 ? Tw("Sandbox: Mystery Crate (Trick)")
                                                                              : Tw("Sandbox: Mystery Crate spawned"));
        a.ui.messageColor = Color{255, 212, 48, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.resetOverdrive) {
        game.sandboxClearOverdrive();
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: Overdrive reset");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.0;
    }
    if (sr.triggerEvacVote) {
        game.sandboxTriggerEvacVote();
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = Tw("Sandbox: Extraction Vote opened");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.startEvac) {
        game.sandboxStartEvac();
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = Tw("Sandbox: Evacuation active");
        a.ui.messageColor = Color{110, 245, 165, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.startDuel) {
        game.sandboxStartDuel();
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = Tw("Sandbox: 30s Duel started");
        a.ui.messageColor = Color{255, 212, 52, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.grantCrown) {
        game.sandboxGrantDuelReward(DuelReward::Crown);
        worldUpdated = true;
        a.ui.message = Tw("Sandbox: +1 Crown granted");
        a.ui.messageColor = Color{255, 212, 52, 255};
        a.ui.messageUntil = f.runtime + 2.2;
    }
    if (sr.armNuke) {
        game.sandboxGrantDuelReward(DuelReward::TacticalNuke);
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = Tw("Sandbox: Tactical Nuke armed (F5)");
        a.ui.messageColor = Color{255, 118, 64, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.triggerVexMode) {
        game.sandboxGrantDuelReward(DuelReward::CommanderVexMode);
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = Tw("Sandbox: Commander VEX Mode active");
        a.ui.messageColor = Color{255, 148, 52, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.triggerDictator) {
        game.sandboxGrantDuelReward(DuelReward::DictatorChoice);
        worldUpdated = true;
        a.ui.sandboxMenuOpen = false;
        a.ui.message = Tw("Sandbox: Dictator Choice opened");
        a.ui.messageColor = Color{255, 212, 52, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.fortressAddCash) {
        game.sandboxFortressGrant(FortressSandboxAction::AddCash5000);
        worldUpdated = true;
        a.ui.message = T("sandbox.msg_fortress_cash", "Sandbox: +$5,000 Cash granted");
        a.ui.messageColor = Color{92, 240, 144, 255};
        a.ui.messageUntil = f.runtime + 2.2;
    }
    if (sr.fortressUnlockAllSectors) {
        game.sandboxFortressGrant(FortressSandboxAction::UnlockAllSectors);
        worldUpdated = true;
        a.ui.message = T("sandbox.msg_fortress_sectors", "Sandbox: All 4 outer sectors & gates opened");
        a.ui.messageColor = Color{255, 208, 72, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.fortressToggleBaseInvulnerable) {
        const bool next = !game.isBaseInvulnerable();
        game.setBaseInvulnerable(next);
        a.ui.message = next ? T("sandbox.msg_fortress_base_invulnerable_on", "Sandbox: Invulnerable Base ON")
                            : T("sandbox.msg_fortress_base_invulnerable_off", "Sandbox: Invulnerable Base OFF");
        a.ui.messageColor = next ? Color{110, 215, 255, 255} : Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 2.5;
    }
    if (sr.fortressRepairAllPads) {
        game.sandboxFortressGrant(FortressSandboxAction::RepairAllPads);
        worldUpdated = true;
        a.ui.message = T("sandbox.msg_fortress_repaired", "Sandbox: All fortifications repaired to 100% HP");
        a.ui.messageColor = Color{92, 232, 255, 255};
        a.ui.messageUntil = f.runtime + 2.2;
    }
    if (worldUpdated) {
        a.world->refreshState();
        a.prev = a.world->state();
    }
    if (sr.openWorkbench) {
        a.ui.sandboxMenuOpen = false;
        a.ui.resultsOpen = false;
        a.wb.open = true;
        a.menu->openWorkbenchFresh();
        a.wb.prevPage = WorkbenchPage::Loadout;
        a.wb.view = WorkbenchView{};
        setWorkbenchStageMode(a.wb.view, WorkbenchStageMode::Loadout, true);
        a.wb.fadingOut = false;
        a.wb.uiAlpha = 0.0f;
        if (a.audioOn && a.live) a.audio->play(SoundId::WorkbenchOpen);
        a.wb.loadout = effectiveLoadout(a.playerLoadout, *a.values, f.activeLock);
        a.wb.weapon = a.world->weapon()->weaponClass;
        a.wb.returnWeapon = a.wb.weapon;
        a.log.line("Workbench opened from sandbox menu (tick %llu)",
                   static_cast<unsigned long long>(a.world->state().tick));
    }
    if (sr.close) a.ui.sandboxMenuOpen = false;
}

void drawCoopConnectMenu(AppState& a, FrameContext& f) {
    if (!(((a.ui.coopConnectOpen && a.coop->phase() == CoopClient::Phase::Off) ||
           (a.coop->phase() == CoopClient::Phase::Connecting && !a.online.soloStarting)) &&
          !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.wb.open && !a.ui.progressOpen)) {
        return;
    }
    CoopOnlineData onlineData;
    onlineData.loggedIn = a.online.active;
    onlineData.username = a.accountClient->username();
    onlineData.loadingRooms = a.accountClient->isLoadingRooms();
    onlineData.rooms = a.accountClient->openRooms();
    if (a.o.testImage == "coop_online") {
        // Test image: right panel as if signed in, with sample rooms (nothing sent over network).
        onlineData.loggedIn = true;
        onlineData.username = "Testspieler";
        OpenRoomInfo openRoom;
        openRoom.code = "J9BP";
        openRoom.hostName = "cs1";
        openRoom.players = 1;
        OpenRoomInfo running = openRoom;
        running.code = "R4X9";
        running.hostName = "Ammar";
        running.players = 3;
        running.inGame = true;
        running.wave = 4;
        running.hardcore = true;
        OpenRoomInfo full = openRoom;
        full.code = "K7M2";
        full.hostName = "Friend";
        full.players = MAX_COOP_PLAYERS;
        full.inGame = true;
        full.wave = 7;
        onlineData.rooms = {openRoom, running, full};
    } else if (a.o.testImage == "pvp_online") {
        onlineData.loggedIn = true;
        onlineData.username = "Ammar";
        OpenRoomInfo r1;
        r1.code = "D7Q4";
        r1.hostName = "Lukas";
        r1.players = 1;
        r1.maxPlayers = 2;
        r1.isPvp1v1 = true;
        OpenRoomInfo r2;
        r2.code = "M2K9";
        r2.hostName = "Mila";
        r2.players = 1;
        r2.maxPlayers = 2;
        r2.isPvp1v1 = true;
        r2.mirrorRandom = true;
        OpenRoomInfo r3;
        r3.code = "X8V1";
        r3.hostName = "Sven";
        r3.players = 2;
        r3.maxPlayers = 2;
        r3.inGame = true;
        r3.isPvp1v1 = true;
        onlineData.rooms = {r1, r2, r3};
    }
    const bool pvpMode = a.ui.coopConnectIsPvp;
    const bool fortressMode = !pvpMode && a.ui.coopConnectIsFortress;
    const bool connectingNow = a.coop->phase() == CoopClient::Phase::Connecting || a.accountClient->isTicketPending();
    const std::string statusDisplay = a.accountClient->isTicketPending() ? Tw("Get Game Ticket …") : Tw(a.coop->statusText());
    const CoopConnectResult cr = a.menu->drawCoopConnect(
        a.settings, connectingNow, statusDisplay, Tw(a.coop->error()), a.ui.inMainMenu, &onlineData, pvpMode,
        fortressMode);
    if (cr.changed) a.saveSettingsNow();
    if (cr.openAccount) {
        a.ui.coopConnectOpen = false;
        a.online.accountOpen = true;
        a.online.accountAtStartup = false;
        a.accountClient->clearError();
        return;
    }
    if (cr.refreshRooms && a.online.active) a.accountClient->fetchRooms();
    if (cr.createRoom && a.online.active) {
        a.settings.clamp();
        a.saveSettingsNow();
        if (pvpMode) {
            a.accountClient->requestGameTicket(GameModeRequest::Pvp1v1Create, cr.privateRoom, {}, false, cr.mirrorRandom);
        } else {
            a.accountClient->requestGameTicket(GameModeRequest::CoopCreate, cr.privateRoom, {}, cr.hardcore, false,
                                               cr.fortress);
        }
    }
    if (cr.joinRoom && a.online.active) {
        a.settings.clamp();
        a.saveSettingsNow();
        a.accountClient->requestGameTicket(pvpMode ? GameModeRequest::Pvp1v1Join : GameModeRequest::CoopJoin,
                                           false, cr.roomCode, false, false, fortressMode);
    }
    if (cr.connect) {
        a.settings.clamp();
        a.saveSettingsNow();
        if (a.settings.coopServerMode == COOP_MODE_OFFICIAL) {
            if (a.online.active) {
                a.accountClient->requestGameTicket(pvpMode ? GameModeRequest::Pvp1v1Join : GameModeRequest::CoopJoin,
                                                   false, {}, false, false, fortressMode);
            } else {
                a.ui.coopConnectOpen = false;
                a.online.accountOpen = true;
                a.online.accountAtStartup = false;
                a.accountClient->clearError();
            }
        } else {
            const Loadout lo = effectiveLoadout(a.playerLoadout, *a.values, a.lock);
            a.coop->connect(a.settings.coopServer, static_cast<std::uint16_t>(a.settings.coopPort),
                            a.settings.playerName, lo, {}, pvpMode, fortressMode);
        }
    }
    if (cr.cancel) {
        a.accountClient->cancelTicket();
        a.coop->disconnect();
    }
    if (cr.singleplayer) {
        a.accountClient->cancelTicket();
        a.coop->disconnect();
        a.ui.coopConnectOpen = false;
        a.mouseLockFrames = 3;
        a.tickClock.reset();
    }
    if (cr.quit) f.quitRequested = true;
}

void drawCoopLobbyMenu(AppState& a, FrameContext& f) {
    const bool testPvpLobby =
        a.test.menuTest && (a.o.testImage == "pvp_lobby" || a.o.testImage == "pvp_lobby_wait");
    if (!(((a.coop->phase() == CoopClient::Phase::Lobby && !a.coop->isSolo()) || testPvpLobby) &&
          !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.wb.open && !a.wb.fadingOut && !a.ui.progressOpen)) {
        return;
    }
    PacketLobbyState mockLobby;
    Progress mockProgress;
    CoopLobbyData ld;
    if (testPvpLobby) {
        mockLobby.isPvp1v1 = true;
        mockLobby.roomCode = "K7M2";
        mockLobby.roomPrivate = false;
        mockLobby.mirrorRandom = false;
        mockLobby.players[0].occupied = true;
        mockLobby.players[0].name = "Ammar";
        mockLobby.players[0].primaryWeapon = static_cast<std::uint8_t>(WeaponClass::AssaultRifle);
        mockLobby.players[0].ready = true;
        mockLobby.players[0].pingMs = 18;
        mockLobby.players[0].appearance.level = 24;
        mockLobby.players[0].appearance.banner = 1;
        mockLobby.players[0].appearance.picture = 1;
        if (a.o.testImage == "pvp_lobby") {
            mockLobby.players[1].occupied = true;
            mockLobby.players[1].name = "Mila";
            mockLobby.players[1].primaryWeapon = static_cast<std::uint8_t>(WeaponClass::Vector);
            mockLobby.players[1].ready = false;
            mockLobby.players[1].pingMs = 26;
            mockLobby.players[1].appearance.level = 19;
            mockLobby.players[1].appearance.banner = 2;
            mockLobby.players[1].appearance.picture = 2;
        }
        mockProgress.stats.pvpMatches = 17;
        mockProgress.stats.pvpWins = 12;
        mockProgress.stats.pvpLosses = 5;
        mockProgress.stats.pvpKills = 98;
        mockProgress.stats.pvpDeaths = 53;
        ld.lobby = &mockLobby;
        ld.ownSlot = 0;
        ld.ready = true;
        ld.progress = &mockProgress;
    } else {
        ld.lobby = &a.coop->lobby();
        ld.ownSlot = a.coop->ownSlot();
        ld.ready = a.coop->isReady();
        ld.progress = a.progressOn ? &a.progress : nullptr;
    }
    ld.values = a.values.get();
    ld.profileTextures = &a.renderer->skinPreviewTextures();
    const bool isPvpLobby = ld.lobby->isPvp1v1;
    // Screen positions of lobby figures (for nameplates underneath).
    const float lobbyW = static_cast<float>(GetScreenWidth()), lobbyH = static_cast<float>(GetScreenHeight());
    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
        float px = 0.0f, py = 0.0f;
        ld.figureOnScreen[p] = f.menuScene && projectPoint(a.frame.camera, a.aspectRatio, lobbyFigurePos(p, isPvpLobby), &px, &py);
        ld.figureX[p] = px * lobbyW;
        ld.figureY[p] = py * lobbyH;
    }
    ld.figureSpacing = std::fabs(ld.figureX[1] - ld.figureX[0]);
    const CoopLobbyResult lr = a.menu->drawCoopLobby(ld);
    if (testPvpLobby) return;
    if (lr.toggleReady) a.coop->setReady(!a.coop->isReady());
    if (lr.toggleHardcore) a.coop->sendHardcore(!a.coop->lobby().hardcore);
    if (lr.toggleFortress) a.coop->sendFortress(!a.coop->lobby().fortress);
    if (lr.toggleMirrorRandom) a.coop->sendMirrorRandom(!a.coop->isMirrorRandom());
    if (lr.start) a.coop->startRound();
    if (a.test.testCoopRound && !a.test.testCoopStarted) {
        // Test "coop_round": as soon as a second player is in the lobby, start the round.
        int occupied = 0;
        for (const LobbyPlayerInfo& info : a.coop->lobby().players) occupied += info.occupied ? 1 : 0;
        if (occupied >= 2) {
            a.test.testCoopStarted = true;
            a.coop->startRound();
            a.log.line("Co-op round: start sent (%d players in lobby, after %.1f s)", occupied, f.runtime);
        }
    }
    if (lr.workbench) {
        a.wb.open = true;
        a.menu->openWorkbenchFresh();
        a.wb.prevPage = WorkbenchPage::Loadout;
        a.wb.view = WorkbenchView{};
        setWorkbenchStageMode(a.wb.view, WorkbenchStageMode::Loadout, true);
        a.wb.fadingOut = false;
        a.wb.uiAlpha = 0.0f;
        if (a.audioOn && a.live) a.audio->play(SoundId::WorkbenchOpen);
        if (a.progressOn) refreshChallenges(a.progress, *a.values, a.today());
        a.wb.loadout = effectiveLoadout(a.playerLoadout, *a.values, f.activeLock);
        a.wb.weapon = (a.coop->isPvp1v1() && !Game::isPvpAllowedWeapon(a.wb.loadout.primary))
                          ? WeaponClass::AssaultRifle
                          : a.wb.loadout.primary;
        a.wb.returnWeapon = a.wb.weapon;
    }
    if (lr.progress) openProgressMenu(a);
    if (lr.settings) openSettingsMenu(a);
    if (lr.disconnect) {
        a.ui.coopConnectIsPvp = a.coop->isPvp1v1();
        a.coop->disconnect();
        a.ui.coopConnectOpen = true;
        if (a.o.mainMenu && !a.ui.inMainMenu) a.sceneSwitch = 4;
    }
    if (lr.quit) f.quitRequested = true;
}

void drawResultsMenu(AppState& a, FrameContext& f) {
    if (!(a.ui.resultsOpen && !a.wb.open && !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.progressOpen &&
          !f.coopOverlay)) {
        return;
    }
    const GameState& gs = a.world->state().game;
    ResultsData data;
    data.wave = gs.waves.wave;
    data.time = gs.waves.time;
    data.kills = gs.hud.kills;
    data.headshots = gs.hud.headshots;
    data.shots = gs.waves.shots;
    data.hits = gs.waves.hits;
    data.xp = gs.hud.xpTotal;
    data.bestStreak = gs.hud.bestStreak;
    data.medals = gs.hud.medals;
    data.values = a.values.get();
    data.coop = f.realCoopInGame;
    data.toMainMenu = a.o.mainMenu;
    data.ownName = a.settings.playerName;
    data.team = gs.teammates;
    // Profile pictures for the team table (in co-op as verified by the server).
    data.ownProfile = a.buildStore.appearance;
    if (f.realCoopInGame) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            const LobbyPlayerInfo& info = a.coop->lobby().players[static_cast<std::size_t>(p)];
            if (!info.occupied) continue;
            data.teamProfile[static_cast<std::size_t>(p)] = appearanceFromNet(*a.values, info.appearance);
            if (p == a.coop->ownSlot()) data.ownProfile = data.teamProfile[static_cast<std::size_t>(p)];
        }
    }
    // Highlights & awards
    data.longestShot = gs.hud.longestHit;
    data.damage = static_cast<int>(gs.hud.damageSum + 0.5f);
    data.ownRevives = gs.hud.revives;
    data.ownAssists = gs.hud.assists;
    data.ownSaviorKills = gs.hud.saviorKills;
    data.ownExplosionKills = gs.hud.explosionKills;
    data.ownSpecialistKills = gs.hud.specialistKills;
    data.ownDamageTaken = static_cast<int>(gs.hud.damageTaken + 0.5f);
    data.hardcore = gs.waves.hardcore;
    data.evacVictory = gs.overdrive.evacSucceeded;
    data.evacBonusXp = (data.evacVictory && a.world->game()) ? a.world->game()->computeEvacBonusXp(gs.waves.wave) : 0;
    data.ownDuelWins = gs.hud.duelWins;
    data.ownMysteryCrates = gs.hud.mysteryCrates;
    data.ownMaxCrownStacks = gs.hud.maxCrownStacks;
    data.ownFortressStructures = gs.hud.fortressStructuresBuilt;
    data.ownFortressKills = gs.hud.fortressKills;
    data.ownHeavyCannonKills = gs.hud.heavyCannonKills;
    data.fortressBaseDestroyed = gs.fortress.baseDestroyed;
    data.fortressDestroyedSector = static_cast<int>(gs.fortress.destroyedBaseSector);
    data.fortressVictory = gs.fortress.victoryReached;
    data.fortressEndless = gs.fortress.endlessMode;
    {
        const int ownSlot = f.realCoopInGame ? std::clamp<int>(a.coop->ownSlot(), 0, MAX_COOP_PLAYERS - 1) : 0;
        int ownActivePads = 0;
        int ownPadKills = 0;
        int ownPadHeavyKills = 0;
        for (const FortressPadState& pad : gs.fortress.pads) {
            if (!pad.active()) continue;
            const bool isHeavy = structurePadType(pad.kind) == PadType::Heavy;
            const int owner = pad.owner >= 0 && pad.owner < MAX_COOP_PLAYERS ? pad.owner : 0;
            if (!f.realCoopInGame || owner == ownSlot) {
                ++ownActivePads;
                ownPadKills += static_cast<int>(pad.kills);
                if (isHeavy) ownPadHeavyKills += static_cast<int>(pad.kills);
            } else {
                const std::size_t idx = static_cast<std::size_t>(owner);
                ++data.teamFortressStructures[idx];
                data.teamFortressKills[idx] += static_cast<int>(pad.kills);
                if (isHeavy) data.teamHeavyCannonKills[idx] += static_cast<int>(pad.kills);
            }
        }
        data.ownFortressStructures = std::max(data.ownFortressStructures, ownActivePads);
        data.ownFortressKills = std::max(data.ownFortressKills, ownPadKills);
        data.ownHeavyCannonKills = std::max(data.ownHeavyCannonKills, ownPadHeavyKills);
    }
    if (gs.pvp.active) {
        data.isPvp1v1 = true;
        const int ownSlot = std::clamp<int>(a.coop->ownSlot(), 0, 1);
        const int enemySlot = 1 - ownSlot;
        data.pvpOwnScore = gs.pvp.score[static_cast<std::size_t>(ownSlot)];
        data.pvpEnemyScore = gs.pvp.score[static_cast<std::size_t>(enemySlot)];
        data.pvpDeaths = gs.pvp.deaths[static_cast<std::size_t>(ownSlot)];
        data.pvpWon = gs.pvp.matchWinner == ownSlot;
        data.pvpCancelled = gs.pvp.roundReason == PvpRoundReason::Cancelled;
        data.pvpMirrorRandom = gs.pvp.mirrorRandom;
        const std::uint16_t voteMask = a.coop->rematchVotesMask();
        data.pvpOwnRematchVoted = (voteMask & static_cast<std::uint16_t>(1u << ownSlot)) != 0;
        data.pvpEnemyRematchVoted = (voteMask & static_cast<std::uint16_t>(1u << enemySlot)) != 0;
        for (const TeammateState& tm : gs.teammates) {
            if (tm.active) {
                data.pvpOpponentPresent = true;
                data.pvpOpponentName = tm.name;
                break;
            }
        }
    }
    if (a.o.testResults) {
        // Sample round for test screenshot (matches sample XP below).
        data.wave = 7;
        data.time = 512.0f;
        data.kills = 119;
        data.headshots = 34;
        data.shots = 742;
        data.hits = 389;
        data.xp = a.test.testResultsAfter.playerXp - a.progress.playerXp;
        data.longestShot = 118.0f;
        data.damage = 13480;
        data.ownExplosionKills = 11;
        data.ownSpecialistKills = 8;
        data.ownDamageTaken = 420;
        data.bestStreak = 4;
        data.medals[static_cast<std::size_t>(Medal::Longshot)] = 2;
        data.medals[static_cast<std::size_t>(Medal::Headhunter)] = 1;
        if (a.o.testOverdrive == "evac") {
            data.wave = 15;
            data.evacVictory = true;
            data.evacBonusXp = 3000;
            data.ownDuelWins = 2;
            data.ownMysteryCrates = 3;
            data.ownMaxCrownStacks = 2;
            data.medals[static_cast<std::size_t>(Medal::Extracted)] = 1;
            data.medals[static_cast<std::size_t>(Medal::OverdriveVeteran)] = 1;
            data.medals[static_cast<std::size_t>(Medal::DoubleChaos)] = 1;
        }
        if (a.o.testResultsCoop) {
            data.coop = true;
            data.ownName = "Ammar";
            data.ownRevives = 3;
            data.ownAssists = 6;
            data.ownSaviorKills = 2;
            data.team.clear();
            TeammateState lukas;
            lukas.active = true;
            lukas.slot = 1;
            lukas.name = "Lukas";
            lukas.kills = 96;
            lukas.headshots = 41;
            lukas.revives = 1;
            lukas.assists = 14;
            lukas.saviorKills = 4;
            lukas.explosionKills = 5;
            lukas.specialistKills = 6;
            lukas.damage = 11920;
            lukas.damageTaken = 610;
            data.team.push_back(lukas);
            TeammateState mila;
            mila.active = true;
            mila.slot = 2;
            mila.name = "Mila";
            mila.kills = 88;
            mila.headshots = 22;
            mila.revives = 2;
            mila.assists = 9;
            mila.saviorKills = 1;
            mila.explosionKills = 16;
            mila.specialistKills = 12;
            mila.damage = 10840;
            mila.damageTaken = 290;
            data.team.push_back(mila);
        }
        data.before = &a.progress;
        data.after = &a.test.testResultsAfter;
        data.messages = a.test.testResultsMessages;
    } else if (a.progressOn && !(f.coopInGame && a.coop->allUnlocked())) {
        data.before = &a.roundStart;
        data.after = &a.progress;
        data.messages = a.roundMessages;
    }
    // "Almost there!": the two goals closest to completion.
    if (data.after) data.goals = nextGoals(*data.after, *a.values, 2);
    const ResultsResult result = a.menu->drawResults(data);
    if (result.levelSound && a.audioOn && a.live) a.audio->play(SoundId::LevelUp);
    if (result.rematch && f.realCoopInGame && gs.pvp.active) {
        a.coop->voteRematch();
    }
    if (result.returnToLobby && f.realCoopInGame) {
        a.coop->returnToLobby();
    }
    if (result.again) {
        if (f.coopInGame && a.coop->isSolo()) {
            a.coop->restartSolo();
        } else {
            a.sceneSwitch = (*a.scene == Scene::Fortress) ? 5 : 3;
        }
        a.ui.resultsOpen = false;
    }
    if (result.workbench) {
        a.ui.resultsOpen = false;
        a.wb.open = true;
        a.menu->openWorkbenchFresh();
        a.wb.prevPage = WorkbenchPage::Loadout;
        a.wb.view = WorkbenchView{};
        setWorkbenchStageMode(a.wb.view, WorkbenchStageMode::Loadout, true);
        a.wb.fadingOut = false;
        a.wb.uiAlpha = 0.0f;
        if (a.audioOn && a.live) a.audio->play(SoundId::WorkbenchOpen);
        if (a.progressOn && !a.online.active) refreshChallenges(a.progress, *a.values, a.today());
        a.wb.loadout = effectiveLoadout(a.playerLoadout, *a.values, f.activeLock);
        a.wb.weapon = a.wb.loadout.primary;
        a.wb.returnWeapon = a.wb.weapon;
    }
    if (result.quit) {
        // Started from main menu: return there (disconnect co-op first); otherwise exit game.
        if (a.o.mainMenu) {
            if (a.coop->isActive()) {
                if (!a.coop->allUnlocked() && !a.coop->withAccount()) a.finishRound("Left co-op");
                a.coop->disconnect();
                a.online.soloPauseSent = false;
                if (a.online.active) a.accountClient->reloadProfile();
            }
            a.sceneSwitch = 4;
        } else {
            f.quitRequested = true;
        }
    }
}

void drawDebugOverlay(AppState& a) {
    if (!a.ui.debugOn) return;
    std::vector<std::string> lines;
    lines.push_back(TextFormat("%.0f FPS  (%.2f ms per frame)", a.stats.fpsDisplay, a.stats.frameMs));
    lines.push_back(TextFormat("Tick %llu, %d boxes",
                               static_cast<unsigned long long>(a.world->state().tick),
                               a.renderer->lastInstances()));
    if (a.isGame) {
        const GameState& gs = a.world->state().game;
        const PlayerState& sp = gs.player;
        lines.push_back(TextFormat("Pos %.2f / %.2f / %.2f", sp.pos.x, sp.pos.y, sp.pos.z));
        lines.push_back(TextFormat("Speed %.2f m/s%s%s%s%s",
                                   std::sqrt(sp.vel.x * sp.vel.x + sp.vel.z * sp.vel.z),
                                   sp.onGround ? ", on ground" : ", airborne",
                                   sp.sliding ? ", sliding" : "", sp.mantling ? ", mantling" : "",
                                   sp.crouchRatio > 0.5f ? ", crouched" : ""));
        lines.push_back(
            TextFormat("Spread %.2f deg, ADS %.0f %%", gs.weapon.spreadDeg, 100.0f * sp.adsRatio));
        lines.push_back(TextFormat("Recoil up %.2f, side %.2f deg",
                                   sp.recoilPitch * 180.0f / PI, -sp.recoilYaw * 180.0f / PI));
        int alive = 0;
        for (const SoldierState& soldier : gs.soldiers) alive += soldier.alive ? 1 : 0;
        lines.push_back(
            TextFormat("Soldiers: %d of %d alive", alive, static_cast<int>(gs.soldiers.size())));
        lines.push_back(
            TextFormat("Values checksum %016llx", static_cast<unsigned long long>(a.values->checksum)));
        lines.push_back(TextFormat("Loadout: %s", toText(*a.world->loadout()).c_str()));
        if (a.progressOn) {
            lines.push_back(TextFormat("Player level %d (%d XP), save %s",
                                       playerLevel(a.values->progress, a.progress.playerXp).level,
                                       a.progress.playerXp, a.o.progressFile.c_str()));
        } else {
            lines.push_back(a.sandbox ? "Sandbox: everything unlocked" : "No save file (everything unlocked)");
        }
        lines.push_back(TextFormat("Weight %.2f kg, ADS %.3f s, move %.0f %%",
                                   a.world->weapon()->totalWeight, a.world->weapon()->adsTime,
                                   100.0f * a.world->weapon()->moveSpeedFactor));
    }
    lines.push_back(a.rawMouse.active() ? "Raw mouse: active" : "Raw mouse: NOT active");
    a.menu->drawDebug(lines);
}

void drawSettingsMenu(AppState& a, FrameContext& f) {
    if (!a.ui.settingsOpen) return;
    SettingsData sd;
    sd.values = a.values.get();
    sd.inCoop = f.realCoopInGame;
    sd.inLobbyOrGame = a.coop->isActive() || !a.ui.inMainMenu;
    sd.monitorWidth = a.monitorWidth;
    sd.monitorHeight = a.monitorHeight;
    sd.frameWidth = a.renderer->width();
    sd.frameHeight = a.renderer->height();
    sd.activeAudioDevice = a.audioOn ? a.audio->status().device : std::string();
    sd.audioDevices = a.audioDevices;
    sd.deltaSec = a.firstFrame ? 0.0 : std::min(f.frameTime, 0.1);
    sd.online = a.online.active;
    sd.accountName = a.accountClient->username();
    sd.changingName = a.accountClient->isChangingName();
    sd.nameError = Tw(a.accountClient->nameError());
    sd.nameSuccess = Tw(a.accountClient->nameSuccess());
    const MenuResult result = a.menu->drawSettings(a.settings, sd);
    if (result.changeName && a.online.active) {
        a.accountClient->changeName(result.newName);
    }
    if (result.logout && a.online.active && !a.coop->isActive() && a.ui.inMainMenu) {
        a.accountClient->logout();
        a.switchToOffline();
        f.closeMenu = true;
        a.ui.message = Tw("Signed out – local offline save data active");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = f.runtime + 3.5;
    }
    if (result.refreshAudioDevices) a.audioDevices = Audio::outputDevices();
    if (result.displayChanged || result.displayReverted) a.applyWindow();
    if (result.audioDeviceChanged && a.audioOn) {
        std::string audioErr;
        if (a.audio->switchDevice(a.settings.audioDevice, &audioErr)) {
            a.log.line("Audio output device switched: \"%s\"", a.audio->status().device.c_str());
        } else {
            a.log.line("ERROR switching audio output device: %s", audioErr.c_str());
        }
    }
    if (result.changed) {
        a.applyTargetFps();
        if (a.settings.vsync) SetWindowState(FLAG_VSYNC_HINT);
        else ClearWindowState(FLAG_VSYNC_HINT);
        if (a.audioOn) {
            a.audio->setVolume(a.settings.masterVolume);
            a.audio->setGroupVolumes(a.settings.sfxVolume, a.settings.hitVolume,
                                     a.settings.musicVolume, a.settings.menuVolume);
        }
        if (a.world->game()) a.world->game()->setDamageNumbers(a.settings.damageNumbers);
        setDiagnosticsUploadAllowed(!a.o.noDiagnosticsUpload &&
                                    (!a.o.diagnosticsUrl.empty() || (a.realPlay && a.settings.diagnosticsReports)));
        a.menu->setAccent(a.settings.accent);
        // Language change takes effect immediately (unless overridden via --language).
        if (a.o.languageFile.empty() && loadedLanguageFile() != languageFileFor(a.settings.language)) {
            std::string langErr;
            if (!loadTexts(languageFileFor(a.settings.language), &langErr)) {
                a.log.line("ERROR switching language: %s", langErr.c_str());
            } else {
                a.log.line("Language switched: %s", loadedLanguageFile().c_str());
            }
        }
        std::string gfxErr;
        if (!a.renderer->update(a.buildRendererSettings(a.settings), &gfxErr)) {
            a.log.line("ERROR updating graphics settings: %s", gfxErr.c_str());
        }
    }
    if (result.soundTest) {
        a.ui.settingsOpen = false;
        a.ui.soundTestOpen = true;
        a.ui.soundTestReverb = a.currentReverb;
        a.ui.soundTestAmbient = 0;
        a.ui.soundTestMusic = false;
    }
    if (result.close) f.closeMenu = true;
}

void drawProgressMenu(AppState& a, FrameContext& f) {
    if (!a.ui.progressOpen) return;
    // In sandbox and co-op with everything unlocked, nothing is tracked.
    const bool allUnlocked = a.sandbox || (a.coop->isActive() && a.coop->allUnlocked());
    ProgressMenuData pd;
    pd.values = a.values.get();
    pd.progress = a.progressOn && !allUnlocked ? &a.progress : nullptr;
    pd.sandbox = allUnlocked;
    pd.today = a.today();
    pd.inCoop = f.coopInGame;
    const ProgressMenuResult pr = a.menu->drawProgress(pd);
    if (pr.close) f.closeProgress = true;
}

void drawProfileMenu(AppState& a, FrameContext& f) {
    // Player profile: picture, banner, skin, and accessories. Every choice is saved immediately.
    if (!(a.ui.profileOpen && !a.ui.settingsOpen && !a.online.accountOpen && !a.ui.soundTestOpen)) return;
    ProfileMenuData pd;
    pd.values = a.values.get();
    pd.progress = a.progressOn ? &a.progress : nullptr;
    pd.appearance = &a.buildStore.appearance;
    pd.online = a.online.active || a.o.testImage == "main_menu_online";
    pd.name = a.online.active ? a.accountClient->username() : std::string(T("profile.player", "Player"));
    pd.textures = &a.renderer->skinPreviewTextures();
    pd.yaw = &a.ui.profileYaw;
    const ProfileMenuResult pr = a.menu->drawProfile(pd);
    if (pr.changed && !a.test.testRun && !a.sandbox) {
        if (a.online.active) {
            a.online.buildsDirty = true; // server validates selection and returns sanitized
            a.online.buildsDirtySince = f.runtime;
        } else {
            saveBuildStore(a.buildStore, a.o.buildsFile);
        }
    }
    if (a.progressOn) {
        for (const std::string& key : pr.seen) {
            if (clearUnseen(a.progress, key)) {
                a.wb.newChanged = true;
                if (a.online.active) a.online.seenNewList.push_back(key);
            }
        }
    }
    if (pr.account) openAccountOrTab(a);
    if (pr.close) f.closeProfile = true;
}

void drawSoundTestMenu(AppState& a) {
    if (!a.ui.soundTestOpen) return;
    const SoundTestResult st =
        a.menu->drawSoundTest(*a.audio, a.settings, a.currentReverb, a.ui.soundTestAmbient, a.ui.soundTestMusic);
    if (st.changed && a.audioOn) {
        a.audio->setVolume(a.settings.masterVolume);
        a.audio->setGroupVolumes(a.settings.sfxVolume, a.settings.hitVolume,
                                 a.settings.musicVolume, a.settings.menuVolume);
    }
    if (st.reverbOverride >= 0.0f) a.ui.soundTestReverb = st.reverbOverride;
    if (st.ambientOverride >= 0) a.ui.soundTestAmbient = st.ambientOverride;
    if (st.musicPreview >= 0) a.ui.soundTestMusic = st.musicPreview == 1;
    if (st.close) {
        a.ui.soundTestOpen = false;
        a.ui.soundTestMusic = false;
        a.ui.soundTestAmbient = 0;
        a.ui.settingsOpen = true;
    }
}

void drawWorkbenchMenu(AppState& a, FrameContext& f) {
    if (a.ui.settingsOpen || a.ui.soundTestOpen || a.ui.progressOpen || a.ui.profileOpen ||
        a.ui.coopConnectOpen || a.online.accountOpen) {
        a.wb.fadingOut = false;
        a.ui.mainMenuFadingOut = false;
        a.ui.mainMenuUiAlpha = 1.0f;
    }
    const bool drawWorkbench =
        a.wb.open ||
        (a.wb.fadingOut && a.wb.uiAlpha > 0.005f && (a.ui.inMainMenu || f.lobbyPhase) &&
         !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.progressOpen && !a.ui.coopConnectOpen &&
         !a.online.accountOpen);
    if (!drawWorkbench) return;

    const bool fadeOnly = !a.wb.open;
    WorkbenchData data;
    data.values = a.values.get();
    data.loadout = &a.wb.loadout;
    data.weapon = &a.wb.weapon;
    data.store = &a.buildStore;
    data.view = &a.wb.view;
    data.inRange = *a.scene == Scene::Range;
    data.inWaveMode = isWaveScene(*a.scene);
    data.progress = f.activeLock;
    data.sandbox = a.sandbox || (a.coop->isActive() && a.coop->allUnlocked());
    data.pvpMode = (a.coop->isActive() && a.coop->isPvp1v1()) ||
                   (a.test.menuTest && (a.o.testImage == "pvp_workbench" ||
                                        a.o.testImage == "pvp_workbench_switcher" ||
                                        a.o.testImage == "pvp_workbench_modify"));
    data.displayOnly = fadeOnly;
    data.skinPreviews = &a.renderer->skinPreviewTextures();
    data.keys = &a.settings.keys;
    // Screen positions of weapon slots.
    const float screenW = static_cast<float>(GetScreenWidth()), screenH = static_cast<float>(GetScreenHeight());
    {
        const WorkbenchProjection proj = projectWorkbenchSlots(
            *a.values, a.wb.loadout.buildOf(a.wb.weapon), a.wb.view, a.wb.weapon, screenW, screenH);
        for (int i = 0; i < SLOT_COUNT; ++i) {
            data.slotVisible[i] = proj.slots[static_cast<std::size_t>(i)].visible;
            data.slotX[i] = proj.slots[static_cast<std::size_t>(i)].screenX;
            data.slotY[i] = proj.slots[static_cast<std::size_t>(i)].screenY;
        }
        data.weaponCenterY = proj.hasWeaponBounds ? proj.weaponCenterY : data.slotY[static_cast<int>(Slot::Cosmetic)];
    }
    data.recordCoords = !fadeOnly && a.o.testWorkbenchCoords;
    data.fromMainMenu = a.ui.inMainMenu;
    data.placeholderWeapons = a.o.testManyWeapons ? 8 : 0;
    data.testPreviewPart = a.o.testWorkbenchPreview;
    if (!fadeOnly && a.o.testManyWeapons && a.test.menuTest) a.menu->armDelete(1); // test image: armed trash icon
    data.testButton = a.ui.inMainMenu && !a.coop->isActive();
    if (!fadeOnly) {
        // Install motion decays over a third of a second.
        a.wb.view.install = std::max(0.0f, a.wb.view.install - std::min(GetFrameTime(), 0.05f) / 0.32f);
    }
    if (a.wb.uiAlpha < 0.999f || fadeOnly) {
        a.menu->setUiAlpha(smoothstep(a.wb.uiAlpha), !fadeOnly);
    }
    const WorkbenchResult result = a.menu->drawWorkbench(data);
    if (fadeOnly) return;

    a.wb.previewActive = result.previewActive;
    a.wb.previewSlot = result.previewSlot;
    a.wb.previewPart = result.previewPart;
    a.wb.previewWeaponActive = result.previewWeaponActive;
    a.wb.previewWeapon = result.previewWeapon;
    if (result.installed) {
        a.wb.view.install = 1.0f;
        a.wb.view.installSlot = result.installedSlot;
        if (a.audioOn && a.live) a.audio->play(SoundId::RackForward, nullptr, 0.55f, 1.15f);
    }
    if (a.progressOn && f.activeLock == &a.progress) {
        for (const std::string& key : result.seen) {
            if (clearUnseen(a.progress, key)) {
                a.wb.newChanged = true;
                if (a.online.active) a.online.seenNewList.push_back(key);
            }
        }
    }
    if ((result.rangeTest || a.test.testRangeClick) && a.ui.inMainMenu && !a.coop->isActive()) {
        a.test.testRangeClick = false;
        a.wb.rangeTest = RangeTestState{};
        a.wb.rangeTest.origin = RangeOrigin::Workbench;
        a.wb.rangeTest.active = true;
        a.wb.rangeTest.starting = true;
        a.wb.rangeTest.weapon = a.wb.weapon;
        a.wb.rangeTest.slot = a.menu->workbenchSlot();
        a.wb.rangeTest.tab = a.menu->workbenchTab();
        a.wb.rangeTest.page = a.menu->workbenchPage();
        a.wb.rangeTest.switcherSlot = a.menu->workbenchSwitcherSlot();
        a.wb.rangeTest.charmMode = a.menu->workbenchCharmMode();
        a.wb.rangeTest.view = a.wb.view;
        a.wb.rangeTest.view.install = 0.0f;
        a.sceneSwitch = 1;
        a.log.line("Test in range: weapon %s, slot %s, tab %d, yaw %.3f, pitch %.3f, zoom %.3f",
                   weaponId(a.wb.weapon), slotId(static_cast<Slot>(a.wb.rangeTest.slot)),
                   a.wb.rangeTest.tab, static_cast<double>(a.wb.view.yaw),
                   static_cast<double>(a.wb.view.tilt), static_cast<double>(a.wb.view.zoom));
    }
    if (a.o.testWorkbenchCoords) {
        // For tests with real input: record clickable regions (only when changed).
        std::string coords;
        for (const WorkbenchData::Coord& reg : data.coords) {
            coords += TextFormat("%s %d %d\n", reg.name.c_str(), static_cast<int>(reg.x), static_cast<int>(reg.y));
        }
        if (coords != a.wb.coordsText) {
            a.wb.coordsText = coords;
            std::ofstream(a.output + "/workbench_regions.txt", std::ios::binary) << coords;
        }
    }
    if (result.storeChanged && !a.test.testRun && !a.sandbox && !(a.coop->isActive() && a.coop->allUnlocked())) {
        if (a.online.active) {
            if (result.storeDeleted || result.storeAdded) {
                a.accountClient->saveBuildsAsync(a.buildStore);
                a.online.buildsDirty = false;
            } else {
                a.online.buildsDirty = true;
                a.online.buildsDirtySince = f.runtime;
            }
        } else {
            saveBuildStore(a.buildStore, a.o.buildsFile);
        }
        if (result.storeDeleted || result.storeAdded) {
            a.ui.message = result.storeDeleted ? Tw("Loadout deleted") : Tw("New loadout created");
            a.ui.messageColor = result.storeDeleted ? Color{255, 170, 150, 255} : Color{150, 255, 150, 255};
            a.ui.messageUntil = f.runtime + 2.0;
        }
    }
    if (result.close) f.closeWorkbench = true;
    if (result.range) a.sceneSwitch = 1;
    if (result.testmap) a.sceneSwitch = 2;
    if (result.waves) a.sceneSwitch = 3;
    if (result.quit) f.quitRequested = true;
}

} // namespace

// Draw menus and debug overlay over the rendered frame (excluded from screenshots).
void drawMenuLayer(AppState& a, FrameContext& f) {
    a.menu->begin();
    drawStartAndMainMenu(a, f);
    drawPauseMenu(a, f);
    drawSandboxMenu(a, f);
    drawFortressShopOverlay(a, f);
    drawCoopConnectMenu(a, f);
    drawCoopLobbyMenu(a, f);
    drawResultsMenu(a, f);
    drawDebugOverlay(a);
    drawSettingsMenu(a, f);
    drawProgressMenu(a, f);
    drawProfileMenu(a, f);
    drawSoundTestMenu(a);
    drawWorkbenchMenu(a, f);
    a.menu->end();

    // Hover and click sounds for all menus (disabled in sound test so sounds can be auditioned cleanly).
    const MenuSounds ms = a.menu->consumeSounds();
    if (a.audioOn && a.live && !a.ui.soundTestOpen) {
        if (ms.click) a.audio->play(SoundId::MenuClick);
        else if (ms.hover) a.audio->play(SoundId::MenuHover);
    }
}

} // namespace milly::main_internal
