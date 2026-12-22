// Main client loop: closing the workbench and switching scenes.
#include "client/main_internal.h"

#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/effects.h"
#include "client/options.h"
#include "client/settings.h"
#include "client/text.h"
#include "client/update_start.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cstdio>

namespace milly::main_internal {

// Close workbench: the new build takes effect now; weapon is fully loaded.
void closeWorkbench(AppState& a, const FrameContext& f) {
    const bool wasUiVisible = !a.menu->workbenchUiHidden();
    const bool backToMenuScene =
        (a.ui.inMainMenu || a.coop->phase() == CoopClient::Phase::Lobby) &&
        a.sceneSwitch == 0 && !f.quitRequested && !a.done;
    a.wb.returnWeapon = a.wb.previewWeaponActive ? a.wb.previewWeapon : a.wb.weapon;
    a.wb.open = false;
    a.wb.previewActive = false;
    a.wb.previewWeaponActive = false;
    a.wb.view.install = 0.0f;
    a.menu->setWorkbenchUiHidden(false);
    if (a.wb.newChanged) {
        // Viewed "NEW" badges stay cleared.
        a.wb.newChanged = false;
        if (a.online.active) {
            a.accountClient->markNewSeenAsync(a.online.seenNewList);
            a.online.seenNewList.clear();
        } else {
            a.saveProgressNow("Workbench: viewed new items");
        }
    }
    // Back in main menu or lobby: camera tilts smoothly back, UI fades out in ~0.15 s.
    if (a.ui.inMainMenu || a.coop->phase() == CoopClient::Phase::Lobby) a.ui.menuCamera.snapTo(MenuView::Workbench);
    if (backToMenuScene) {
        if (a.audioOn && a.live) a.audio->play(SoundId::WorkbenchClose);
        const bool immediate = (a.test.menuTest && a.o.testImage != "flyby") || a.test.flowTest || a.o.testWorkbench;
        a.wb.fadingOut = !immediate && wasUiVisible;
        if (!a.wb.fadingOut) a.wb.uiAlpha = 0.0f;
        a.ui.mainMenuFadingOut = false;
        a.ui.mainMenuOwnFade = !immediate;
        a.ui.mainMenuUiAlpha = immediate ? 1.0f : 0.0f;
    } else {
        if (f.closeWorkbench && a.sceneSwitch == 0 && !f.quitRequested && !a.done && a.audioOn && a.live) {
            a.audio->play(SoundId::WorkbenchClose);
        }
        a.wb.fadingOut = false;
        a.wb.uiAlpha = 1.0f;
    }
    a.wb.loadout.smoke = (a.wb.loadout.effectiveTactical() == TacticalKind::Smoke);
    sanitize(a.wb.loadout, *a.values);
    a.playerLoadout = effectiveLoadout(a.wb.loadout, *a.values, f.activeLock);
    const Loadout effective = a.playerLoadout;
    if (a.coop->isActive()) {
        // In co-op we stay on the server (no local scene switch); send loadout to server!
        a.sceneSwitch = 0;
        a.coop->sendLoadout(effective);
        if (f.coopInGame) {
            const WavePhase ph = a.world->state().game.waves.phase;
            const bool serverAcceptsLoadout =
                !a.coop->isPvp1v1() && !a.world->state().game.pvp.active &&
                (ph == WavePhase::Prep || ph == WavePhase::End);
            if (serverAcceptsLoadout) {
                a.world->setLoadout(effective);
                a.prev = a.world->state();
            }
            if (a.coop->isSolo() && ph == WavePhase::End) {
                a.coop->restartSolo();
            }
        }
    } else {
        // After a wave-mode or Fortress round ends, "Back" starts a new round in the same mode.
        if (a.sceneSwitch == 0 && !a.ui.inMainMenu && isWaveScene(*a.scene) &&
            a.world->state().game.waves.phase == WavePhase::End) {
            a.sceneSwitch = (*a.scene == Scene::Fortress) ? 5 : 3;
        }
        if (a.sceneSwitch == 0) {
            // Even without modifications: leaving the workbench gives a full magazine.
            const bool modified = !(effective == *a.world->loadout());
            a.world->setLoadout(effective);
            if (a.sandbox && isWaveScene(*a.scene) && a.world->game()) {
                a.world->game()->refillAmmoAndGrenades();
                a.world->refreshState();
            }
            a.prev = a.world->state();
            // Record in replay so playback matches identically.
            a.recording.buildChanges.push_back({a.world->state().tick, toText(effective)});
            a.log.line("%s from tick %llu: %s", modified ? "New loadout" : "Left workbench without changes, mags full",
                       static_cast<unsigned long long>(a.world->state().tick), toText(effective).c_str());
        }
    }
    normalizeLoadoutSlots(a.buildStore, a.playerLoadout);
    a.buildStore.slots[static_cast<std::size_t>(a.buildStore.activeSlot)] = a.playerLoadout;
    a.buildStore.current = a.playerLoadout;
    // Test runs, sandbox, and all-unlocked co-op do not modify the player's saved builds.
    if (!a.test.testRun && !a.sandbox && !(a.coop->isActive() && a.coop->allUnlocked())) {
        if (a.online.active) {
            a.accountClient->saveBuildsAsync(a.buildStore);
            a.online.buildsDirty = false;
        } else {
            saveBuildStore(a.buildStore, a.o.buildsFile);
        }
    }
    a.tickClock.reset();
    a.keysRemembered = 0;
    a.clickAnglesRemembered = false;
}

// Switch scene (Range, Testmap, Wave Mode, Operation Fortress, back to Main Menu): a fresh world with the same build.
void switchScene(AppState& a, double runtime) {
    // 1 = Range, 2 = Testmap, 3 = Wave Mode, 4 = back to Main Menu (Wave Mode world in background), 5 = Operation Fortress
    const bool toMainMenu = a.sceneSwitch == 4;
    // Range return: entering sets `starting`, returning sets `back` (Esc or B); any other switch clears it.
    const bool toWorkbench =
        toMainMenu && a.wb.rangeTest.origin == RangeOrigin::Workbench && a.wb.rangeTest.back;
    const bool toOriginMainMenu =
        toMainMenu && a.wb.rangeTest.origin == RangeOrigin::MainMenu && a.wb.rangeTest.back;
    const int targetMainPage = toOriginMainMenu ? a.wb.rangeTest.mainPage : 0;
    if (a.wb.rangeTest.starting && a.sceneSwitch == 1) a.wb.rangeTest.starting = false;
    else if (!toWorkbench) a.wb.rangeTest = RangeTestState{};
    a.scene = a.sceneSwitch == 1
                  ? Scene::Range
                  : (a.sceneSwitch == 5 ? Scene::Fortress
                                        : (a.sceneSwitch >= 3 ? Scene::Waves : Scene::Game));
    a.sceneSwitch = 0;
    if (!a.o.seedSet) ++a.seed; // new round, different sequence
    a.ui.resultsOpen = false;
    a.ui.pauseOpen = false;
    a.ui.sandboxMenuOpen = false;
    a.ui.roundManuallyEnded = false;
    a.sceneName = nameOf(*a.scene);
    a.finishRound("Left round");
    // Returning to main menu exits sandbox: progress and real builds apply again.
    if (toMainMenu) a.setSandbox(false);
    a.ui.inMainMenu = toMainMenu && a.menuOn;
    if (a.ui.inMainMenu) {
        a.menu->showMainMenuPage(targetMainPage);
        a.ui.menuCamera.snapTo(targetMainPage >= 1 ? MenuView::Gate : MenuView::Table);
        a.ui.workbenchAfterGlide = -1;
        a.wb.fadingOut = false;
        a.ui.mainMenuFadingOut = false;
        a.ui.mainMenuUiAlpha = 1.0f;
        a.wb.uiAlpha = 1.0f;
        if (a.realPlay && !a.o.noUpdate && !a.packageVersion.empty()) requestUpdateCheck(false);
    }
    const Loadout roundLoadout = effectiveLoadout(a.playerLoadout, *a.values, a.lock);
    watchdogPhase("scene_load");
    setWatchdogLoadingMode(true);
    a.world = std::make_unique<World>(*a.scene, a.seed, a.values, roundLoadout);
    setWatchdogLoadingMode(false);
    if (a.world->game()) {
        a.world->game()->setDamageNumbers(a.settings.damageNumbers);
        if (isWaveScene(*a.scene) && !a.sandbox && !a.ui.inMainMenu) {
            a.world->game()->setHardcore(a.hardcoreMode);
        }
    }
    a.toggle.clear();
    a.wb.loadout = roundLoadout;
    a.prev = a.world->state();
    a.effects->reset(a.seed);
    a.audioTick.lastCountdownSec = 0;
    a.audioTick.lastCountdownWave = -1;
    a.audioTick.lastPvpCountdownSec = 0;
    a.audioTick.lastPvpCountdownRound = -1;
    a.audioTick.vexVoiceCooldown = VexVoiceTickCooldown{};
    a.audioTick.vexSubtitleLine = 0;
    a.audioTick.vexSubtitleStart = -100.0;
    a.audioTick.vexSubtitleDuration = 0.0f;
    a.audioTick.vexSubtitleLastTick = -1.0;
    a.banner.lastOverdriveEngagedTime = -100.0;
    a.banner.lastOverdriveEngagedKind = 0;
    a.banner.lastEvacStartTime = -100.0;
    a.banner.lastMutatorAnnounceTime = -100.0;
    a.banner.lastMutatorAnnounceCode = 0;
    a.banner.lastMidWaveStartTime = -100.0;
    a.banner.lastMidWaveStartKind = 0;
    a.banner.lastRouletteSwapTime = -100.0;
    a.banner.lastRouletteSwapWeapon = -1;
    a.banner.lastUpgradeToastTime = -100.0;
    a.banner.lastUpgradeToastCode = 0;
    a.banner.lastUpgradeToastLost = false;
    a.banner.lastMysterySpawnTime = -100.0;
    a.banner.lastMysteryOutcomeTime = -100.0;
    a.banner.lastMysteryOutcomeKind = 0;
    a.banner.lastMysteryOutcomePlayer = -1;
    a.banner.lastDuelStartTime = -100.0;
    a.banner.lastDuelStartKind = 0;
    a.banner.lastDuelStartReward = 0;
    a.banner.lastDuelEndTime = -100.0;
    a.banner.lastDuelEndReward = 0;
    a.banner.lastDuelEndWon = false;
    a.banner.lastDuelEndSolo = false;
    a.banner.lastDuelEndWinner.clear();
    a.banner.lastDictatorChosenTime = -100.0;
    a.banner.lastDictatorChosenMutator = 0;
    a.banner.lastNukeDetonateTime = -100.0;
    a.banner.lastNukeDetonateKills = 0;
    if (a.progressOn) refreshChallenges(a.progress, *a.values, a.today());
    a.roundStart = a.progress;
    a.roundMessages.clear();
    a.roundCommitted = false;
    a.progressPhase = a.world->state().game.waves.phase;
    a.liveYaw = a.world->state().game.player.yaw;
    a.livePitch = a.world->state().game.player.pitch;
    a.lastLoggedDeathSeq = 0;
    if (a.o.record && !a.recording.ticks.empty()) {
        const std::string recFile = a.output + "/recording.txt";
        if (saveRecording(a.recording, recFile)) {
            a.recordingSavedThisSession = true;
            a.log.line("Recording preserved before scene switch: %s (%zu ticks)", recFile.c_str(),
                       a.recording.ticks.size());
        }
    }
    // Recording starts fresh in the new scene.
    a.recording.scene = a.sceneName;
    a.recording.seed = a.seed;
    a.recording.build = toText(roundLoadout);
    a.recording.buildChanges.clear();
    a.recording.ticks.clear();
    if (a.ui.inMainMenu) {
        a.ui.message.clear();
    } else if (a.sandbox) {
        a.ui.message = Tw("Sandbox: everything unlocked, Workbench (B) always open, menu with F4. Nothing is saved.");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = runtime + 7.0;
    } else {
        a.ui.message = *a.scene == Scene::Range
                           ? Tw("Shooting Range")
                           : (*a.scene == Scene::Fortress
                                  ? Tw("Operation Fortress")
                                  : (*a.scene == Scene::Waves ? Tw("Wave Mode") : Tw("Test Map")));
        a.ui.messageColor = RAYWHITE;
        a.ui.messageUntil = runtime + 2.5;
    }
    if (a.wb.rangeTest.active && !toWorkbench && *a.scene == Scene::Range) {
        a.ui.message = Tw("Shooting Range Test  ·  Esc or ") +
                       keyShortName(a.settings.keys[static_cast<std::size_t>(KeyAction::Workbench)]) +
                       Tw(": back to Workbench");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = runtime + 6.0;
    }
    if (toWorkbench && a.ui.inMainMenu) {
        // Return to the exact same workbench state: same weapon, slot, page, and camera angles.
        a.wb.open = true;
        a.wb.loadout = effectiveLoadout(a.playerLoadout, *a.values, a.lock);
        a.wb.weapon = a.wb.rangeTest.weapon;
        a.wb.returnWeapon = a.wb.rangeTest.weapon;
        a.wb.view = a.wb.rangeTest.view;
        a.menu->setWorkbenchPage(a.wb.rangeTest.page);
        a.menu->setWorkbenchSwitcherSlot(a.wb.rangeTest.switcherSlot);
        a.menu->setWorkbenchSlot(a.wb.rangeTest.slot);
        a.menu->setWorkbenchCharms(a.wb.rangeTest.charmMode);
        a.wb.prevPage = a.wb.rangeTest.page;
        a.wb.uiAlpha = 1.0f;
        a.wb.fadingOut = false;
        a.ui.menuCamera.snapTo(MenuView::Workbench);
        a.log.line("Returned from Range Test: weapon %s, slot %s, tab %d, yaw %.3f, tilt %.3f, zoom %.3f",
                   weaponId(a.wb.weapon), slotId(static_cast<Slot>(a.wb.rangeTest.slot)),
                   a.wb.rangeTest.tab, static_cast<double>(a.wb.view.yaw),
                   static_cast<double>(a.wb.view.tilt), static_cast<double>(a.wb.view.zoom));
        a.wb.rangeTest = RangeTestState{};
    }
    a.tickClock.reset();
    a.keysRemembered = 0;
    a.clickAnglesRemembered = false;
    a.log.line("Scene switch: %s (Loadout: %s)", a.sceneName.c_str(), toText(roundLoadout).c_str());
}

} // namespace milly::main_internal
