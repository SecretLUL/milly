// Milly - Main client application.
//
// Per-frame flow:
//   1. Measure time, read mouse and keyboard input.
//   2. Step the core simulation for as many fixed ticks as are due.
//   3. Render the state smoothly interpolated between two ticks.
// In test mode, inputs come from a recording instead of mouse and keyboard.

#include "client/account_client.h"
#include "client/audio.h"
#include "client/audio_extras.h"
#include "client/console.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/effects.h"
#include "client/font.h"
#include "client/hud.h"
#include "client/icons.h"
#include "client/keys.h"
#include "client/menu_nav.h"
#include "client/loading_screen.h"
#include "client/main_internal.h"
#include "client/menu.h"
#include "client/menu_scene.h"
#include "client/message.h"
#include "client/options.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/scene_extras.h"
#include "client/scene_frame.h"
#include "client/settings.h"
#include "client/start.h"
#include "client/style.h"
#include "client/text.h"
#include "client/update_start.h"
#include "client/weapons_checker.h"
#include "core/bot.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/image_compare.h"
#include "core/input.h"
#include "core/progress.h"
#include "core/tick.h"
#include "core/values.h"
#include "core/world.h"

#include <raylib.h>
#include <rlgl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace milly::main_internal {

AppState::AppState(const Options& opt) : o(opt) {}
AppState::~AppState() = default;

RendererSettings AppState::buildRendererSettings(const Settings& s) const {
    RendererSettings rs;
    if (o.renderWidth > 0 && o.renderHeight > 0) {
        rs.width = o.renderWidth;
        rs.height = o.renderHeight;
    } else if (!o.hidden && !test.testRun && s.resolutionWidth > 0 && s.resolutionHeight > 0) {
        rs.width = s.resolutionWidth;
        rs.height = s.resolutionHeight;
    } else {
        rs.width = GetRenderWidth();
        rs.height = GetRenderHeight();
    }
    rs.msaa = s.msaa;
    rs.shadowResolution = s.shadowResolution;
    rs.distantShadows = s.distantShadows;
    rs.postEffects = s.postEffects;
    rs.ssao = s.ssao;
    rs.renderScalePercent = s.renderScalePercent;
    rs.brightness = s.brightness;
    return rs;
}

void AppState::saveSettingsNow() const {
    if (!test.testRun || o.settingsSet) saveSettings(settings, o.settingsFile);
}

void AppState::applyWindow() {
    if (!o.hidden) {
        if (IsWindowState(FLAG_FULLSCREEN_MODE) && settings.windowMode != WINDOW_FULLSCREEN) ToggleFullscreen();
        if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) && settings.windowMode != WINDOW_BORDERLESS) {
            ToggleBorderlessWindowed();
        }
        if (settings.windowMode == WINDOW_FULLSCREEN) {
            if (!IsWindowState(FLAG_FULLSCREEN_MODE)) ToggleFullscreen();
        } else if (settings.windowMode == WINDOW_BORDERLESS) {
            if (!IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) ToggleBorderlessWindowed();
            clearAlwaysOnTop(GetWindowHandle());
        } else {
            if (IsWindowState(FLAG_WINDOW_UNDECORATED)) ClearWindowState(FLAG_WINDOW_UNDECORATED);
            clearAlwaysOnTop(GetWindowHandle());
            const int w = std::min(settings.resolutionWidth > 0 ? settings.resolutionWidth : 1600, monitorWidth);
            const int h = std::min(settings.resolutionHeight > 0 ? settings.resolutionHeight : 900, monitorHeight);
            SetWindowSize(w, h);
            const int mon = GetCurrentMonitor();
            const Vector2 mp = GetMonitorPosition(mon);
            const int mw = GetMonitorWidth(mon) > 0 ? GetMonitorWidth(mon) : monitorWidth;
            const int mh = GetMonitorHeight(mon) > 0 ? GetMonitorHeight(mon) : monitorHeight;
            SetWindowPosition(static_cast<int>(mp.x) + std::max(0, (mw - w) / 2),
                              static_cast<int>(mp.y) + std::max(0, (mh - h) / 2));
        }
        if (settings.vsync) SetWindowState(FLAG_VSYNC_HINT);
        else ClearWindowState(FLAG_VSYNC_HINT);
        windowWidth = GetRenderWidth();
        windowHeight = GetRenderHeight();
    }
    std::string gfxErr;
    if (!renderer->update(buildRendererSettings(settings), &gfxErr)) {
        log.line("ERROR changing display: %s", gfxErr.c_str());
    }
    aspectRatio = static_cast<float>(renderer->width()) / static_cast<float>(std::max(renderer->height(), 1));
    hud->updateSize(renderer->height(), settings.font);
    if (menuOn) menu->updateScale(windowHeight, settings.accent);
    log.line("Display switched: %s, %d x %d (render %d x %d)", windowModeName(settings.windowMode),
             settings.resolutionWidth > 0 ? settings.resolutionWidth : monitorWidth,
             settings.resolutionHeight > 0 ? settings.resolutionHeight : monitorHeight,
             renderer->width(), renderer->height());
}

void AppState::applyTargetFps() {
    // Throttle frame pacing when unfocused (e.g. Alt-Tab in borderless co-op) to reduce
    // SwapBuffers/DWM contention on GPU drivers while keeping the 60 Hz sim & network alive.
    constexpr int BACKGROUND_FPS_LIMIT = 30;
    const bool throttleBackground =
        live && !o.hidden && !test.testRun && !o.benchmark && !o.fast && !playback && !IsWindowFocused();
    const int target = throttleBackground
                           ? (settings.fpsLimit > 0 ? std::min(settings.fpsLimit, BACKGROUND_FPS_LIMIT)
                                                    : BACKGROUND_FPS_LIMIT)
                           : settings.fpsLimit;
    if (appliedTargetFps < 0) {
        // Disable raylib's internal post-swap Sleep() pacer; PrecisionFramePacer handles exact
        // pre-swap monotonic deadlines directly before EndDrawing().
        SetTargetFPS(0);
    }
    appliedTargetFps = target;
}

int AppState::today() const {
    return o.todayDay >= 0 ? o.todayDay : todayFromClock();
}

void AppState::switchToOnline(Progress&& onlineP, BuildStore&& onlineB, const std::string& accountName) {
    if (!online.active) {
        online.offlineProgress = progress;
        online.offlineBuilds = buildStore;
        online.offlineLoadout = playerLoadout;
    }
    online.active = true;
    online.buildsDirty = false;
    progress = std::move(onlineP);
    buildStore = std::move(onlineB);
    playerLoadout = effectiveLoadout(buildStore.current, *values, progressOn ? &progress : nullptr);
    if (!accountName.empty()) settings.playerName = accountName;
    if (world && isGame && (!coop || !coop->isInGame())) world->setLoadout(playerLoadout);
    online.accountOpen = false;
    online.accountAtStartup = false;
    online.autoLoginActive = false;
    banner.streakPreMatchBestInit = false;
    log.line("Online account active: %s (player level %d, %d XP)", accountName.c_str(),
             playerLevel(values->progress, progress.playerXp).level, progress.playerXp);
}

void AppState::switchToOffline() {
    if (!online.active) return;
    progress = online.offlineProgress;
    buildStore = online.offlineBuilds;
    playerLoadout = online.offlineLoadout;
    settings.playerName = "Player";
    if (world && isGame && (!coop || !coop->isInGame())) world->setLoadout(playerLoadout);
    online.active = false;
    online.buildsDirty = false;
    banner.streakPreMatchBestInit = false;
    log.line("Switched to local offline save data");
}

void AppState::saveProgressNow(const char* reason) {
    if (!progressOn || online.active) return;
    const std::string text = toText(progress);
    if (text == progressSaved) return; // nothing new
    std::string error;
    if (saveProgress(progress, o.progressFile, &progressCorrupt, &error)) {
        progressSaved = text;
        log.line("Progress saved (%s): player level %d, %d XP", reason,
                 playerLevel(values->progress, progress.playerXp).level, progress.playerXp);
    } else {
        log.line("ERROR: progress not saved (%s): %s", reason, error.c_str());
        ui.message = Tw("Save data could not be saved:\n") + error;
        ui.messageColor = Color{255, 140, 130, 255};
        ui.messageUntil = 0.0; // set to runtime when drawn
    }
}

void AppState::finishRound(const char* reason) {
    if (!progressOn || online.active || roundCommitted || !world->game() || !isWaveScene(world->scene())) return;
    const WaveState& ws = world->state().game.waves;
    if (ws.wave < 1) return; // nothing earned before wave 1
    recordRoundEnd(progress, *values, ws.wave, ws.time, world->state().game.hud);
    roundCommitted = true;
    saveProgressNow(reason);
}

void AppState::setSandbox(bool on) {
    if (on == sandbox || o.sandbox) return; // started with --sandbox: stays sandbox
    if (on) {
        saveProgressNow("before sandbox");
        realBuildStore = buildStore;
        realLoadout = playerLoadout;
        sandboxRemembered = true;
        sandbox = true;
        progressOn = false;
        lock = nullptr;
        log.line("Sandbox on: everything unlocked, nothing is saved");
    } else {
        sandbox = false;
        progressOn = progressLoaded;
        lock = progressOn ? &progress : nullptr;
        if (sandboxRemembered) {
            buildStore = realBuildStore;
            playerLoadout = realLoadout;
        }
        sandboxRemembered = false;
        log.line("Sandbox off: progress and builds restored");
    }
}

bool AppState::isMenuOverlayOpen() const {
    return ui.settingsOpen || ui.soundTestOpen || ui.progressOpen || wb.open || ui.resultsOpen ||
           ui.inMainMenu || ui.pauseOpen || ui.coopConnectOpen || online.accountOpen || online.soloStarting ||
           coop->phase() == CoopClient::Phase::Connecting || coop->phase() == CoopClient::Phase::Lobby;
}

bool AppState::isOverlayOpen() const {
    const bool victoryModal = isGame && world && world->state().game.fortress.victoryChoiceActive;
    return isMenuOverlayOpen() || ui.sandboxMenuOpen || ui.shopOpen || ui.loadoutDropPickerOpen || victoryModal;
}

bool AppState::isNapalmTabletOpen() const {
    if (!isGame || isOverlayOpen() || !world) return false;
    const PlayerState& ps = world->state().game.player;
    return !ps.dead && !ps.downed && !ps.bledOut && (ps.ksAirstrike.napalmAiming || ps.ksAirstrike.a10Aiming);
}

bool AppState::isPaused() const {
    const bool coopOverlay =
        ui.coopConnectOpen || coop->phase() == CoopClient::Phase::Connecting || coop->phase() == CoopClient::Phase::Lobby;
    const bool coopInGame = coop->isInGame();
    const bool roundEnded = world && world->state().game.waves.phase == WavePhase::End;
    return coopOverlay || (coopInGame && coop->isSolo() && online.soloPauseSent) ||
           (!coopInGame && (ui.settingsOpen || ui.soundTestOpen || ui.progressOpen || wb.open ||
                            ui.inMainMenu || ui.pauseOpen || ui.sandboxMenuOpen || online.accountOpen ||
                            (ui.resultsOpen && (ui.roundManuallyEnded || roundEnded))));
}

} // namespace milly::main_internal

using namespace milly;
using namespace milly::main_internal;

namespace {

using Clock = std::chrono::steady_clock;

struct InstanceLockGuard {
    bool active = false;
    ~InstanceLockGuard() {
        if (active) releaseGameInstance();
    }
    void release() {
        if (active) {
            releaseGameInstance();
            active = false;
        }
    }
};

// Check single instance, recording, scene, settings, and diagnostics setup. Returns -1 to continue, else exit code.
int loadRunConfig(AppState& a, InstanceLockGuard& instanceLock, bool& noSettingsFile, bool& testSwitches) {
    const Options& o = a.o;
    // Single-instance lock for the same program folder (prevents accidental double launch and
    // failed updates while the game is open/minimized; automated/hidden tests remain unrestricted).
    const bool checkSingleInstance =
        !o.hidden && !o.fast && o.playback.empty() && o.testImage.empty() && o.testFlow.empty() &&
        !o.testMenu && !o.testWorkbench && !o.testWeaponBench && !o.testResults && !o.testSoundTest && !o.testEnemies &&
        !o.testEnemiesNew && !o.testBosses && !o.testK9 && o.testBossEffect.empty() && !o.testVex && o.testVexEffect.empty() &&
        !o.testLastEnemies && !o.testBlackout && !o.testScoreboard && !o.testShapes && !o.testCamera &&
        o.testStreak < 2 &&
        !o.testCrash && !o.testFreeze && !o.benchmark && o.screenshotTick < 0 && o.endTick < 0 && o.duration <= 0.0 && !o.escQuits;
    if (o.waitPid != 0) {
        // Self-restart for/after update: wait until previous process releases all file handles & mutex.
        waitForParentProcess(o.waitPid, 10000);
    }
    if (checkSingleInstance) {
        if (!lockGameInstance(o.afterUpdate || o.waitPid != 0)) {
            reportError(T("startup.milly_is_already_running_please", "Milly is already running!\n\nPlease close the open game first (including minimized/in the taskbar) before restarting Milly or installing an update."));
            return 0;
        }
        instanceLock.active = true;
    }

    // Load recording to play back. It determines scene and seed.
    a.sceneName = o.scene;
    a.seed = o.seed;
    if (!o.playback.empty()) {
        std::string error;
        a.playback = loadRecording(o.playback, &error);
        if (!a.playback) {
            reportError(error);
            return 2;
        }
        a.sceneName = a.playback->scene;
        a.seed = a.playback->seed;
    }
    a.scene = sceneFromName(a.sceneName);
    if (!a.scene) {
        reportErrorF("Unknown scene \"%s\". Available: trial, stress, game, range, waves", a.sceneName.c_str());
        return 2;
    }
    // "isGame": scene with game rules (test map, firing range, or wave mode).
    a.isGame = hasGameRules(*a.scene);
    a.stressTest = *a.scene == Scene::Stress;

    a.output = o.output.empty() ? "output/" + a.sceneName : o.output;
    std::filesystem::create_directories(a.output);
    // Test crash writes its report into the run's output directory (real crashes write to output\).
    if (o.testCrash) initCrashReport(a.output);

    // Live input only without playback, with visible window, and not in stress test.
    a.live = !a.playback && !o.hidden && !a.stressTest;
    a.test.flowTest = !o.testFlow.empty() && !a.playback && a.isGame;
    if (a.test.flowTest && !(o.progressSet && o.buildsSet && o.settingsSet)) {
        reportError("--test-flow requires --progress, --builds, and --settings (saves there).");
        return 2;
    }
    a.test.testRun = (static_cast<bool>(a.playback) || o.hidden || o.fast || a.stressTest) && !a.test.flowTest;
    if (a.live && !o.seedSet) {
        a.seed = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count() % 1000000007LL) + 1;
    }

    // If no settings file exists yet, this is first run.
    std::error_code settingsEc;
    noSettingsFile = !std::filesystem::exists(o.settingsFile, settingsEc);
    a.settings = a.test.testRun && !o.settingsSet ? Settings{} : loadSettings(o.settingsFile);
    if (a.test.testRun && !o.settingsSet) a.settings.coopFavorites.clear();
    if (a.test.testRun || o.fpsLimitSet) a.settings.fpsLimit = o.fpsLimit;
    if (a.test.testRun || o.vsync) a.settings.vsync = o.vsync;
    if (o.volume >= 0.0f) a.settings.masterVolume = std::min(o.volume, 1.0f);
    if (o.graphicsQuality >= 0) applyGraphicsQuality(a.settings, o.graphicsQuality);
    if (o.msaaSet) a.settings.msaa = o.msaa;
    if (o.shadowSet) a.settings.shadowResolution = o.shadowResolution;
    if (o.testFont >= 0) a.settings.font = o.testFont;
    if (o.testAccent >= 0) a.settings.accent = o.testAccent;
    a.settings.clamp();
    if (o.languageFile.empty() && loadedLanguageFile() != languageFileFor(a.settings.language)) {
        loadTexts(languageFileFor(a.settings.language));
    }

    testSwitches = o.testWorkbench || o.testWeaponBench || o.testMenu || o.testResults || o.testResultsCoop ||
                   o.testWaveRisk > 0 || !o.testOverdrive.empty() || o.testBlackout || o.testKillstreaksReady ||
                   o.testStreak >= 2 ||
                   o.testWorkbenchCoords || o.testCamera ||
                   o.testEnemies || o.testEnemiesNew || o.testBosses || o.testK9 || !o.testBossEffect.empty() || o.testVex ||
                   !o.testVexEffect.empty() || o.testLastEnemies || o.testShapes || !o.testImage.empty() || o.testPosSet ||
                   o.testLook || o.testKeys != 0 || o.testKeysAfter != 0 || o.testCrash || o.testFreeze ||
                   o.duration > 0.0 || o.endTick >= 0 || o.screenshotTick >= 0 || o.benchmark;
    a.realPlay = a.live && !a.test.testRun && !testSwitches && !o.escQuits && o.testFlow.empty();

    // Anonymous crash & freeze diagnostics (test runs never upload unless --diagnostics-url is explicitly set).
    const bool diagUploadActive = !o.noDiagnosticsUpload && (!o.diagnosticsUrl.empty() || (a.realPlay && a.settings.diagnosticsReports));
    const std::string diagApiUrl = !o.diagnosticsUrl.empty() ? o.diagnosticsUrl : std::string(OFFICIAL_ACCOUNT_API);
    {
        DiagnosticsConfig dc;
        dc.reportDir = (o.testCrash || o.testFreeze) ? a.output : "output";
        dc.outboxDir = (o.testCrash || o.testFreeze) ? (a.output + "/diagnostics_outbox") : "output/diagnostics_outbox";
        dc.sentDir = (o.testCrash || o.testFreeze) ? (a.output + "/diagnostics_sent") : "output/diagnostics_sent";
        dc.apiUrl = diagApiUrl;
        dc.uploadAllowed = diagUploadActive;
        dc.freezeThresholdMs = o.testFreeze ? 600 : 8000;
        initDiagnostics(dc);
        if (a.realPlay) checkPreviousSessionAndMarkStart();
        if (diagUploadActive && !o.testCrash && !o.testFreeze) sendPendingDiagnosticsAsync();
    }
    return -1;
}

bool openGameWindow(AppState& a) {
    const Options& o = a.o;
    watchdogPhase("window_init");
    SetTraceLogLevel(LOG_WARNING);
    const bool useSavedWindow = !a.test.testRun && !o.hidden && !o.windowSet && !o.fullscreen;
    unsigned int flags = FLAG_WINDOW_ALWAYS_RUN;
    if (a.settings.vsync) flags |= FLAG_VSYNC_HINT;
    if (o.hidden) flags |= FLAG_WINDOW_HIDDEN;
    int initW = o.windowWidth;
    int initH = o.windowHeight;
    if (useSavedWindow) {
        if (a.settings.windowMode == WINDOW_FULLSCREEN) {
            flags |= FLAG_FULLSCREEN_MODE;
            initW = 0;
            initH = 0;
        } else if (a.settings.windowMode == WINDOW_BORDERLESS) {
            // Start undecorated and switch to borderless immediately after (avoids exclusive fullscreen).
            flags |= FLAG_WINDOW_UNDECORATED;
            initW = 1280;
            initH = 720;
        } else {
            initW = a.settings.resolutionWidth > 0 ? a.settings.resolutionWidth : 1600;
            initH = a.settings.resolutionHeight > 0 ? a.settings.resolutionHeight : 900;
        }
    } else if (o.fullscreen) {
        flags |= FLAG_FULLSCREEN_MODE;
        initW = 0;
        initH = 0;
    }
    SetConfigFlags(flags);
    InitWindow(initW, initH, "Milly");
    if (!IsWindowReady()) {
        reportError("Could not open the game window.\n\n"
                  "Milly requires a graphics card with OpenGL 4.3. Updating your GPU driver often helps.");
        return false;
    }
    setMessageWindow(GetWindowHandle());
    setWindowIcon();
    if (useSavedWindow && a.settings.windowMode == WINDOW_BORDERLESS) {
        ToggleBorderlessWindowed();
        clearAlwaysOnTop(GetWindowHandle());
    }
    const int monitorIdx = GetCurrentMonitor();
    a.monitorWidth = GetMonitorWidth(monitorIdx) > 0 ? GetMonitorWidth(monitorIdx) : GetRenderWidth();
    a.monitorHeight = GetMonitorHeight(monitorIdx) > 0 ? GetMonitorHeight(monitorIdx) : GetRenderHeight();
    if (useSavedWindow && a.settings.windowMode == WINDOW_WINDOWED) {
        const Vector2 mp = GetMonitorPosition(monitorIdx);
        const int w = std::min(initW, a.monitorWidth);
        const int h = std::min(initH, a.monitorHeight);
        if (w != initW || h != initH) SetWindowSize(w, h);
        SetWindowPosition(static_cast<int>(mp.x) + std::max(0, (a.monitorWidth - w) / 2),
                          static_cast<int>(mp.y) + std::max(0, (a.monitorHeight - h) / 2));
    }
    SetExitKey(KEY_NULL); // handle Esc ourselves
    return true;
}

// Self-updater + values/icons/immediate test images. Returns -1 to continue, else exit code.
int checkUpdateAndLoadAssets(AppState& a, InstanceLockGuard& instanceLock, int& iconCount) {
    const Options& o = a.o;
    const bool fromSelf = isWindowedApp() && a.live && !a.test.testRun && o.testImage.empty() && o.testFlow.empty() &&
                          o.playback.empty() && !o.escQuits;
    if (o.afterUpdate) {
        cleanupAfterUpdate();
        a.log.line("Update: just applied and restarted (%s)", packageVersionText().c_str());
    } else if (!o.noUpdate && (fromSelf || o.checkUpdate)) {
        const UpdateStartResult update = checkUpdateAtStartup(a.settings.font, a.settings.accent, !o.hidden);
        for (const std::string& line : update.log) a.log.line("%s", line.c_str());
        if (update.restart) {
            a.log.save(a.output + "/log_update.txt");
            setMessageWindow(nullptr);
            CloseWindow();
            instanceLock.release();
            if (!restartApplication("--after-update")) {
                reportError("The update was installed, but Milly could not restart automatically.\n\n"
                          "Please launch Milly.exe again.");
                return 2;
            }
            return 0;
        }
    }
    // Load value files AFTER the self-updater.
    if (a.isGame) {
        std::string valuesErr;
        const auto loaded = loadValues(o.valuesDir, &valuesErr);
        if (!loaded) {
            setMessageWindow(nullptr);
            CloseWindow();
            reportError(valuesErrorText(o.valuesDir, valuesErr));
            return 2;
        }
        a.values = std::make_shared<const Values>(*loaded);
    }
    if (a.live && !a.test.testRun) showLoadingScreen(a.settings.font, a.settings.accent);
    if (o.testImage == "update") {
        std::error_code dirEc;
        std::filesystem::create_directories(a.output, dirEc);
        const std::string file = a.output + "/update.png";
        LoadingScreen screen(a.settings.font, a.settings.accent);
        screen.draw("Downloading update … 45 %", 0.45f, "3.1 of 6.8 MB  ·  Esc skips update");
        const bool ok = screen.draw("Downloading update … 45 %", 0.45f, "3.1 of 6.8 MB  ·  Esc skips update", file.c_str());
        std::printf("Update loading screen image: %s%s\n", file.c_str(), ok ? "" : "  (ERROR)");
        CloseWindow();
        return ok ? 0 : 1;
    }
    if (o.testImage == "loading") {
        std::error_code dirEc;
        std::filesystem::create_directories(a.output, dirEc);
        const std::string file = a.output + "/loading.png";
        const bool ok = showLoadingScreen(a.settings.font, a.settings.accent, file.c_str());
        std::printf("Loading screen image: %s%s\n", file.c_str(), ok ? "" : "  (ERROR)");
        CloseWindow();
        return ok ? 0 : 1;
    }
    iconCount = icons().load("assets/icons");
    if (o.testImage == "icons") {
        std::error_code dirEc;
        std::filesystem::create_directories(a.output, dirEc);
        const std::string file = a.output + "/icons.png";
        const bool ok = iconCount > 0 && saveIconOverview(a.settings.font, a.settings.accent, file.c_str());
        std::printf("Icons: %d files read from assets/icons\n", iconCount);
        std::printf("Icons overview image: %s%s\n", file.c_str(), ok ? "" : "  (ERROR)");
        icons().shutdown();
        CloseWindow();
        return ok ? 0 : 1;
    }
    a.applyTargetFps();
    return -1;
}

bool startGraphicsAndAudio(AppState& a, int iconCount) {
    const Options& o = a.o;
    a.renderer = std::make_unique<Renderer>();
    std::string error;
    if (!a.renderer->start(a.buildRendererSettings(a.settings), &error)) {
        a.renderer->shutdown();
        setMessageWindow(nullptr);
        CloseWindow();
        reportError("Could not start graphics:\n" + error + fileHint());
        return false;
    }
    a.aspectRatio = static_cast<float>(a.renderer->width()) / static_cast<float>(a.renderer->height());

    a.hud = std::make_unique<Hud>();
    a.hud->start(a.renderer->height(), a.settings.font);
    a.menu = std::make_unique<Menu>();
    a.test.menuTest = !o.testImage.empty() && !a.playback && a.isGame;
    a.menuOn = a.live || a.test.menuTest || a.test.flowTest;
    a.test.testCoopRound = a.test.menuTest && o.testImage == "coop_match";
    a.netOn = a.live || (a.test.menuTest && o.testImage == "lobby") || a.test.testCoopRound;
    if (a.menuOn) a.menu->start(GetRenderHeight(), a.settings.font, a.settings.accent);

    a.audio = std::make_unique<Audio>();
    if (!o.mute) {
        a.audioOn = a.audio->start("assets/sounds", &error, a.settings.audioDevice);
        if (!a.audioOn) {
            a.log.line("Audio: OFF (%s)", error.c_str());
        } else {
            a.audio->setVolume(a.settings.masterVolume);
            a.audio->setGroupVolumes(a.settings.sfxVolume, a.settings.hitVolume,
                                     a.settings.musicVolume, a.settings.menuVolume);
            if (o.testReverb >= 0.0f) a.audio->setReverb(o.testReverb);
            const AudioStatus ts = a.audio->status();
            a.log.line("Muffle: %s, %d world voices via splitter, %d direct voices (UI sounds)",
                       ts.muffleReady ? "ready" : "NOT ready", ts.voicesClear, ts.voicesDirect);
            a.log.line("Spatial audio: reverb %s, limiter %s, %d muffled voices (behind walls / distant)",
                       ts.reverbReady ? "ready" : "off", ts.limiterReady ? "ready" : "off", ts.voicesMuffled);
        }
    }

    a.gpu = gpuName();
    a.opengl = openglVersion();
    a.windowWidth = GetRenderWidth();
    a.windowHeight = GetRenderHeight();
    a.fullscreenActive = IsWindowFullscreen();
    updateDiagnosticsSystem(
        a.gpu, a.opengl,
        TextFormat("%s %dx%d | Quality %s | MSAA %dx | Vsync %s | FPS %s",
                   windowModeName(a.settings.windowMode), a.renderer->width(), a.renderer->height(),
                   graphicsQualityName(a.settings.graphicsQuality), a.renderer->msaa(),
                   a.settings.vsync ? "on" : "off",
                   a.settings.fpsLimit > 0 ? std::to_string(a.settings.fpsLimit).c_str() : "off"));

    const Settings& e = a.settings;
    a.log.line("Milly - %s", nowAsText().c_str());
    a.log.line("Scene: %s, Seed: %llu", a.sceneName.c_str(), static_cast<unsigned long long>(a.seed));
    a.log.line("GPU: %s", a.gpu.c_str());
    a.log.line("OpenGL: %s", a.opengl.c_str());
    a.log.line("Window: %d x %d%s%s", a.windowWidth, a.windowHeight, a.fullscreenActive ? " (Fullscreen)" : "",
               o.hidden ? " (hidden)" : "");
    a.log.line("Render: %d x %d (3D: %d x %d, %d %%)", a.renderer->width(), a.renderer->height(), a.renderer->width3d(),
               a.renderer->height3d(), a.renderer->renderScalePercent());
    a.log.line("Graphics: Quality %s, MSAA %dx, Shadows %d x %d (Distant: %s), PostFX: %s, SSAO: %s",
               graphicsQualityName(e.graphicsQuality), a.renderer->msaa(), a.renderer->shadowResolution(),
               a.renderer->shadowResolution(), a.renderer->distantShadows() ? "on" : "off",
               a.renderer->postEffects() ? "on" : "off", a.renderer->ssao() ? "on" : "off");
    a.log.line("Vsync: %s, FPS limit: %s", e.vsync ? "on" : "off",
               e.fpsLimit > 0 ? std::to_string(e.fpsLimit).c_str() : "off");
    a.log.line("Settings: Window=%s (%dx%d), Brightness=%.0f%%, InvertMouse=%s, Toggle=(%s/%s/%s), "
               "Reload=%s, Crosshair=%s/%s/%.0f%%/D%s/Out%s(%.1f), Hit=%s, Dmg=%s, Feed=%s, Ring=%s, "
               "Shake=%.0f%%, HUD=%.0f%%, Perf=%s, MuteBG=%s",
               windowModeName(e.windowMode), e.resolutionWidth, e.resolutionHeight,
               e.brightness * 100.0f, e.invertMouse ? "on" : "off",
               e.toggleAds ? "on" : "off", e.toggleCrouch ? "on" : "off",
               e.toggleSprint ? "on" : "off",
               keyCodeToText(e.keys[static_cast<std::size_t>(KeyAction::Reload)]).c_str(),
               crosshairShapeName(e.crosshairShape), crosshairColorName(e.crosshairColor),
               e.crosshairSize * 100.0f,
               e.crosshairDot ? "1" : "0",
               e.crosshairOutline ? "1" : "0", e.crosshairOutlineThickness,
               e.hitmarkerEnabled ? "on" : "off", e.damageNumbers ? "on" : "off",
               e.killFeedEnabled ? "on" : "off", e.progressRing ? "on" : "off",
               e.cameraShake * 100.0f, e.hudScale * 100.0f,
               perfOverlayName(e.perfOverlay), e.muteInBackground ? "on" : "off");
    if (!e.zoomSensitivity.empty()) {
        std::string zoomText;
        for (const auto& [key, factor] : e.zoomSensitivity) {
            if (!zoomText.empty()) zoomText += ", ";
            zoomText += zoomKeyToText(key) + "=" + TextFormat("%.2f", factor);
        }
        a.log.line("Zoom sensitivity: %s", zoomText.c_str());
    }
    if (a.audioOn) {
        const AudioStatus t = a.audio->status();
        a.log.line("Audio: on, device \"%s\", %d Hz, buffer %.1f ms, %d sound files loaded", t.device.c_str(),
                   t.sampleRate, t.bufferMs, t.filesLoaded);
        if (t.filesMissing > 0) {
            a.log.line("WARNING: %d sound files missing, e.g. %s", t.filesMissing, t.missingFile.c_str());
        }
    }
    if (a.values) {
        a.log.line("Values: dir \"%s\", weapons \"%s\", \"%s\", \"%s\", \"%s\", \"%s\", checksum %016llx",
                   o.valuesDir.c_str(), a.values->assaultRifle.name.c_str(), a.values->smg.name.c_str(),
                   a.values->shotgun.name.c_str(), a.values->pistol.name.c_str(), a.values->sniper.name.c_str(),
                   static_cast<unsigned long long>(a.values->checksum));
    }
    if (a.playback) {
        a.log.line("Playback: %s (%zu ticks)", o.playback.c_str(), a.playback->ticks.size());
        if (a.values && a.playback->valuesChecksum != 0 && a.playback->valuesChecksum != a.values->checksum) {
            a.log.line("NOTE: Value files changed since recording. Playback may differ from when it was recorded.");
        }
    }
    a.log.line("Font: %s (%s)", fontFamily(e.font).name,
               isBundledFont(e.font, false) && isBundledFont(e.font, true)
                   ? "bundled from assets/fonts"
                   : "FALLBACK: bundled file missing");
    a.log.line("Icons: %d files from assets/icons%s", iconCount, iconCount > 0 ? "" : "  (MISSING: folder not found)");
    a.log.line("Texts: %d entries from %s", textCount(), loadedLanguageFile().c_str());
    if (!a.hud->isCustomFont()) {
        a.log.line("Note: no custom font found (assets\\fonts, Segoe UI), using built-in font.");
    }
    return true;
}

void loadProgressAndLoadout(AppState& a, bool testSwitches) {
    const Options& o = a.o;
    a.sandbox = o.sandbox;
    a.progressLoaded =
        a.isGame && !o.sandbox && (o.progressSet || (!a.playback && !a.test.testRun && !testSwitches));
    a.progressOn = a.progressLoaded;
    if (a.progressOn) {
        const ProgressLoadResult loaded = loadProgress(o.progressFile);
        a.progress = loaded.progress;
        a.progressCorrupt = loaded.mainCorrupt;
        a.progressHint = loaded.message;
        if (loaded.isNew) {
            a.progress.seed = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()) | 1u;
        } else if (!loaded.fromBackup) {
            a.progressSaved = toText(a.progress);
        }
        refreshChallenges(a.progress, *a.values, a.today());
        const LevelInfo sl = playerLevel(a.values->progress, a.progress.playerXp);
        a.log.line("Progress: %s%s, player level %d (%d XP)", o.progressFile.c_str(),
                   loaded.isNew ? " (new)" : (loaded.fromBackup ? " (from backup)" : ""), sl.level,
                   a.progress.playerXp);
        if (!loaded.message.empty()) a.log.line("NOTE: %s", loaded.message.c_str());
    } else if (a.isGame) {
        a.log.line("Progress: off (%s)", a.sandbox ? "Sandbox: everything unlocked" : "Test run: everything unlocked, nothing saved");
    }
    a.lock = a.progressOn ? &a.progress : nullptr;
    a.roundStart = a.progress;

    Loadout startLoadout;
    if (a.isGame) {
        if (!a.test.testRun || (o.buildsSet && !o.testImage.empty())) a.buildStore = loadBuildStore(o.buildsFile, *a.values);
        else if (o.buildsSet) a.buildStore.appearance = loadBuildStore(o.buildsFile, *a.values).appearance;
        if (a.playback) startLoadout = loadoutFromText(a.playback->build);
        else if (o.buildSet) startLoadout = loadoutFromText(o.build);
        else startLoadout = a.buildStore.current;
        const int removed = sanitize(startLoadout, *a.values);
        if (removed > 0) a.log.line("NOTE: %d build parts no longer exist and were removed.", removed);
        if (!a.playback && a.lock) {
            const Loadout unlocked = effectiveLoadout(startLoadout, *a.values, a.lock);
            if (!(unlocked == startLoadout)) a.log.line("Locked items removed (before: %s)", toText(startLoadout).c_str());
            startLoadout = unlocked;
            bool changed = false;
            auto clean = [&](Loadout& l) {
                const Loadout next = effectiveLoadout(l, *a.values, a.lock);
                changed = changed || !(next == l);
                l = next;
            };
            clean(a.buildStore.current);
            for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
                if (a.buildStore.occupied[static_cast<std::size_t>(i)]) clean(a.buildStore.slots[static_cast<std::size_t>(i)]);
            }
            if (changed && !a.test.testRun && !a.sandbox) {
                saveBuildStore(a.buildStore, o.buildsFile);
                a.log.line("Saved loadouts: locked items removed");
            }
        }
        if (!a.playback) a.buildStore.appearance = effectiveAppearance(a.buildStore.appearance, *a.values, a.lock);
        a.log.line("Loadout: %s", toText(startLoadout).c_str());
    }
    a.playerLoadout = startLoadout;
}

bool startWorldAndState(AppState& a, bool noSettingsFile) {
    const Options& o = a.o;
    watchdogPhase("world_load");
    setWatchdogLoadingMode(true);
    a.world = std::make_unique<World>(*a.scene, a.seed, a.values, a.playerLoadout);
    setWatchdogLoadingMode(false);
    if (a.world->game()) a.world->game()->setDamageNumbers(a.settings.damageNumbers);
    if (a.isGame && o.testPosSet) {
        a.world->game()->teleportPlayer({o.testPos[0], o.testPos[1], o.testPos[2]},
                                    o.testLook ? degToRad(o.testLookYaw) : a.world->state().game.player.yaw);
    }
    if (a.world->game() && isWaveScene(*a.scene) && o.testArmor >= 0.0f) {
        a.world->game()->setArmor(o.testArmor);
        a.world->refreshState();
    }
    if (a.world->game() && isWaveScene(*a.scene) && o.testWaveRisk > 0) {
        a.world->game()->testSetWaveBreakWithRisk(2, WaveRisk::MoreSpecialists, o.testWaveRisk >= 2,
                                                         o.testWaveRisk >= 2 ? 2.4f : 0.0f);
        a.world->refreshState();
    }
    if (a.world->game() && *a.scene == Scene::Waves && !o.testOverdrive.empty()) {
        a.world->game()->setInvulnerable(true);
        a.world->game()->testSetOverdriveShowcase(o.testOverdrive);
        a.world->refreshState();
        if (o.testOverdrive == "banner") {
            a.banner.lastOverdriveEngagedTime = 0.0;
            a.banner.lastOverdriveEngagedKind = 1;
        } else if (o.testOverdrive == "toxic") {
            a.banner.lastMutatorAnnounceTime = 0.0;
            a.banner.lastMutatorAnnounceCode = static_cast<int>(ChaosMutator::ToxicFog);
        } else if (o.testOverdrive == "mini") {
            a.banner.lastMidWaveStartTime = 0.0;
            a.banner.lastMidWaveStartKind = static_cast<int>(MidWaveEvent::MiniInvasion);
        } else if (o.testOverdrive == "overcharge") {
            a.banner.lastMidWaveStartTime = 0.0;
            a.banner.lastMidWaveStartKind = static_cast<int>(MidWaveEvent::OverchargeFever);
        } else if (o.testOverdrive == "turbo") {
            a.banner.lastMidWaveStartTime = 0.0;
            a.banner.lastMidWaveStartKind = static_cast<int>(MidWaveEvent::TurboFever);
        } else if (o.testOverdrive == "forbidden_minigun") {
            a.banner.lastMysteryOutcomeTime = 0.0;
            a.banner.lastMysteryOutcomeKind = static_cast<int>(MysteryOutcome::ForbiddenMinigun);
        } else if (o.testOverdrive == "forbidden_rpg") {
            a.banner.lastMysteryOutcomeTime = 0.0;
            a.banner.lastMysteryOutcomeKind = static_cast<int>(MysteryOutcome::ForbiddenRpg);
        } else if (o.testOverdrive == "pea_shooter") {
            a.banner.lastMysteryOutcomeTime = 0.0;
            a.banner.lastMysteryOutcomeKind = static_cast<int>(MysteryOutcome::PeaShooter);
        } else if (o.testOverdrive == "aggro_selfish") {
            a.banner.lastMysteryOutcomeTime = 0.0;
            a.banner.lastMysteryOutcomeKind = static_cast<int>(MysteryOutcome::SelfishDeal);
        } else if (o.testOverdrive == "duel") {
            a.banner.lastDuelStartTime = 0.0;
            a.banner.lastDuelStartKind = static_cast<int>(DuelKind::Headhunter);
            a.banner.lastDuelStartReward = static_cast<int>(DuelReward::TacticalNuke);
        } else if (o.testOverdrive == "duel_solo") {
            a.banner.lastDuelStartTime = 0.0;
            a.banner.lastDuelStartKind = static_cast<int>(DuelKind::ParkourKiller);
            a.banner.lastDuelStartReward = static_cast<int>(DuelReward::Crown);
        } else if (o.testOverdrive == "vex_mode") {
            a.banner.lastDuelEndTime = 0.0;
            a.banner.lastDuelEndReward = static_cast<int>(DuelReward::CommanderVexMode);
            a.banner.lastDuelEndWon = true;
            a.banner.lastDuelEndSolo = true;
            a.banner.lastDuelEndWinner = "You";
        }
    }
    setupTestEnemies(a);
    if (a.world->game() && isWaveScene(*a.scene) && o.testBlackout) {
        a.world->game()->testSetSpecialWave(SpecialWave::None, SpecialWave::Blackout);
        a.world->game()->mutableState().waves.sinceWaveStart = 10.0f;
        a.world->refreshState();
    }
    if (a.world->game() && *a.scene == Scene::Waves && o.testMortarTarget) {
        a.world->game()->testActivateMortarTarget(0.42f);
        a.world->refreshState();
    }
    if (a.world->game() && *a.scene == Scene::Waves && o.testKillstreaksReady && (a.sandbox || a.test.testRun)) {
        a.world->game()->mutableState().player.streakReadyMask = 0x7u;
        a.world->refreshState();
    }
    a.prev = a.world->state();
    a.effects = std::make_unique<Effects>();
    a.effects->reset(a.seed);
    if (o.testOverdrive == "upgrade_vfx") {
        a.effects->process(*a.world, a.settings, a.aspectRatio);
    }

    if (a.live) {
        DisableCursor(); // locks cursor; enables raw mouse input
    } else if (!o.hidden) {
        HideCursor();
    }
    a.liveYaw = a.isGame ? a.world->state().game.player.yaw : a.world->state().player.yaw;
    a.livePitch = a.isGame ? a.world->state().game.player.pitch : a.world->state().player.pitch;
    if (o.testLook) {
        a.liveYaw = degToRad(o.testLookYaw);
        a.livePitch = degToRad(o.testLookPitch);
    } else if (a.test.vexRun.active) {
        // Look slightly upward (+6 deg) so the 5.5 m giant + 6.3 m shield dome fits cleanly in 16:9.
        a.livePitch = degToRad(6.0f);
    }

    a.recording.scene = a.sceneName;
    a.recording.seed = a.seed;
    a.recording.ticksPerSecond = TICKS_PER_SECOND;
    a.recording.valuesChecksum = a.values ? a.values->checksum : 0;
    a.recording.build = toText(a.playerLoadout);

    a.frame.world.reserve(2048);
    a.frame.nearView.reserve(64);
    if (o.benchmark) a.stats.frameTimes.reserve(1 << 20);
    a.ui.profileYaw = o.testProfileYaw * (PI / 180.0f);
    a.currentReverb = o.testReverb >= 0.0f ? o.testReverb : 0.05f;
    if (o.testMenu && a.live) {
        a.ui.settingsOpen = a.ui.debugOn = true;
        EnableCursor();
    }
    if (o.testSoundTest && a.live) {
        a.ui.soundTestOpen = true;
        EnableCursor();
    }

    // Workbench initial state
    a.wb.loadout = a.playerLoadout;
    a.wb.weapon = a.isGame && a.world->weapon() ? a.world->weapon()->weaponClass : WeaponClass::AssaultRifle;
    if (!o.testWorkbenchWeapon.empty()) {
        if (const std::optional<WeaponClass> k = weaponFromId(o.testWorkbenchWeapon)) {
            a.wb.weapon = *k;
        } else if (const std::optional<SpecialWeaponModel> sw = specialWeaponModelFromId(o.testWorkbenchWeapon)) {
            a.wb.specialWeapon = *sw;
            setCheckBenchSpecialWeapon(*sw);
        } else if (o.testWeaponBench) {
            std::fprintf(stderr, "Unknown weapon for --test-workbench-weapon: '%s'\n", o.testWorkbenchWeapon.c_str());
            return false;
        }
    }
    a.wb.returnWeapon = a.wb.weapon;
    if (o.testWorkbench && a.live && a.isGame) {
        a.wb.open = true;
        EnableCursor();
        a.menu->openWorkbenchFresh();
        if (o.testWorkbenchSlot >= 0) a.menu->setWorkbenchSwitcherSlot(o.testWorkbenchSlot);
        if (const std::optional<Slot> slot = slotFromId(o.testSlot)) {
            a.menu->setWorkbenchSlot(static_cast<int>(*slot));
            if (*slot == Slot::Cosmetic || *slot == Slot::Charm) {
                a.menu->setWorkbenchPage(WorkbenchPage::Skins);
                a.menu->setWorkbenchCharms(*slot == Slot::Charm);
            } else {
                a.menu->setWorkbenchPage(WorkbenchPage::Modify);
                a.menu->setWorkbenchPopoverOpen(true);
            }
        } else if (o.testWorkbenchLoadout) {
            a.menu->setWorkbenchPage(WorkbenchPage::Loadout);
        } else if (o.testWorkbenchDetails || !o.testWorkbenchPreview.empty() || o.testWorkbenchUiOff) {
            a.menu->setWorkbenchPage(WorkbenchPage::Modify);
        }
        if (o.testWorkbenchDetails) a.menu->setWorkbenchAllStats(true);
        if (o.testWorkbenchUiOff) a.menu->setWorkbenchUiHidden(true);
        if (o.testGearSelect >= 0) a.menu->setWorkbenchGearSelect(o.testGearSelect);
        if (o.testWorkbenchRandom) {
            Random rng(o.testWorkbenchRandomSeed);
            a.wb.loadout.buildOf(a.wb.weapon) = generateRandomBuild(*a.values, a.wb.weapon, a.lock, rng, true, 0.22f);
        }
    }
    a.wb.imageOnly = (o.testWorkbench || o.testWeaponBench) && !a.live && !a.test.menuTest && a.isGame;
    if (a.wb.imageOnly) a.wb.open = true;

    if (o.testToast && a.values) {
        const WeaponClass pw = a.playerLoadout.primary;
        const std::string w = a.values->baseWeapon(pw).name;
        const auto addSample = [&](ProgressNotice::Kind kind, const std::string& text, const std::string& itemId,
                                   int weaponIdx) {
            Toast t;
            t.text = Tw(text);
            t.color = colorFor(kind);
            t.start = -0.5; // already faded in cleanly for fast screenshot captures
            t.kind = kind;
            t.itemId = itemId;
            t.weapon = weaponIdx;
            a.ui.toasts.push_back(std::move(t));
        };
        addSample(ProgressNotice::Kind::Camo, w + ": Camo \"Magma\" unlocked", "camo_magma", static_cast<int>(pw));
        addSample(ProgressNotice::Kind::Trophy, "Trophy \"Juggernaut Helmet\" unlocked", "trophy_juggernaut_helmet", -1);
        addSample(ProgressNotice::Kind::Profile, "Accessory \"Sunglasses\" unlocked", "face_shades", -1);
        addSample(ProgressNotice::Kind::PlayerLevel, "Player Level 60 - new: Lucky Dice", "charm_cube", -1);
    }
    if (!a.progressHint.empty()) {
        a.ui.message = Tw(a.progressHint);
        a.ui.messageColor = Color{255, 190, 110, 255};
        a.ui.messageUntil = 12.0;
    } else if (a.sandbox && a.isGame) {
        a.ui.message = Tw("Sandbox: everything unlocked, Workbench (B) always open, menu with F4. Nothing is saved.");
        a.ui.messageColor = Color{255, 222, 110, 255};
        a.ui.messageUntil = 8.0;
    }

    // Online account & main menu
    a.accountClient = std::make_unique<AccountClient>(a.values, "session.toml");
    a.online.offlineProgress = a.progress;
    a.online.offlineBuilds = a.buildStore;
    a.online.offlineLoadout = a.playerLoadout;
    a.progressPhase = a.isGame ? a.world->state().game.waves.phase : WavePhase::Off;

    a.ui.inMainMenu = o.mainMenu && a.menuOn && a.isGame;
    a.ui.pauseOpen = a.menuOn && a.isGame && (o.testImage == "pause" || o.testImage == "pause_progress");
    if (o.testImage == "quit_prompt" && a.ui.inMainMenu) a.menu->openQuitPrompt();
    a.ui.firstRunOpen = a.ui.inMainMenu && ((a.realPlay && noSettingsFile) || o.testImage == "first_run");
    if (a.ui.firstRunOpen) {
        a.log.line("First run: no %s yet; showing setup before main menu", o.settingsFile.c_str());
    }
    if ((o.testImage == "account" || o.testImage == "account_create") && a.ui.inMainMenu) {
        if (o.testImage == "account_create") a.menu->setAccountTab(1);
        a.online.accountOpen = true;
        a.online.accountAtStartup = true;
    } else if (a.ui.inMainMenu && a.realPlay) {
        if (a.accountClient->startAutoLogin(OFFICIAL_ACCOUNT_API)) {
            a.online.autoLoginActive = true;
        } else {
            a.online.accountOpen = true;
            a.online.accountAtStartup = true;
        }
    }
    a.altTabPause = (a.realPlay || o.testUnfocusAfter >= 0.0) && a.menuOn && a.isGame;
    a.packageVersion = packageVersionText();
    a.test.testPauseAction = a.ui.pauseOpen && o.testImage == "pause_progress" ? MenuAction::Progress : MenuAction::None;

    // Test switch: show results screen immediately with sample round.
    a.test.testResultsAfter = a.progress;
    if (o.testResults && a.isGame) {
        const int primary = static_cast<int>(a.playerLoadout.primary);
        auto commit = [&](const ProgressEvent& e) {
            for (const ProgressNotice& m : recordProgressEvent(a.test.testResultsAfter, *a.values, e)) {
                a.test.testResultsMessages.push_back(m.text);
            }
        };
        for (int wave = 1; wave <= 7; ++wave) {
            ProgressEvent w;
            w.kind = ProgressEvent::Kind::Wave;
            w.wave = wave;
            commit(w);
            for (int i = 0; i < 8 + 3 * (wave - 1); ++i) {
                ProgressEvent k;
                k.enemy = wave >= 4 && i == 0 ? EnemyType::Armored : EnemyType::Soldier;
                k.source = i % 9 == 8 ? KillSource::Knife : KillSource::Weapon;
                k.weapon = k.source == KillSource::Weapon ? (i % 6 == 5 ? static_cast<int>(WeaponClass::Pistol) : primary) : -1;
                k.headshot = i % 4 == 0;
                k.xp = (k.enemy == EnemyType::Armored ? a.values->armored.xpKill : a.values->soldier.xpKill) +
                       (k.headshot ? a.values->soldier.xpHeadshot : 0);
                commit(k);
            }
        }
    }

    // Co-op multiplayer
    a.coop = std::make_unique<CoopClient>();
    a.ui.coopConnectOpen = o.coop && a.live;
    if (!o.coopName.empty()) a.settings.playerName = o.coopName;
    if (!o.coopServer.empty() || o.coopPort > 0) a.settings.coopServerMode = COOP_MODE_SELF_HOSTED;
    if (!o.coopServer.empty()) a.settings.coopServer = o.coopServer;
    if (o.coopPort > 0) a.settings.coopPort = o.coopPort;
    a.settings.clamp();
    if (a.test.menuTest) setupMenuTest(a);
    if (a.ui.coopConnectOpen && a.netOn) {
        if (a.live) EnableCursor();
        if (!o.coopServer.empty()) {
            const Loadout lo = effectiveLoadout(a.playerLoadout, *a.values, a.lock);
            a.coop->connect(a.settings.coopServer, static_cast<std::uint16_t>(a.settings.coopPort),
                            a.settings.playerName, lo);
        }
    }
    return true;
}

void processWindowAndHotkeys(AppState& a, FrameContext& f, bool lobbyNow) {
    const Options& o = a.o;
    if (WindowShouldClose()) {
        a.done = true;
        a.aborted = true;
    }
    runTestFlowStep(a, f);

    // Alt-Tab in exclusive fullscreen: minimize on focus loss.
    if (a.live && !o.hidden && o.testUnfocusAfter < 0.0) {
        static bool windowHadFocus = false;
        static bool windowFocusPrev = true;
        const bool focusNow = IsWindowFocused();
        if (focusNow) windowHadFocus = true;
        if (windowHadFocus && windowFocusPrev && !focusNow && IsWindowFullscreen() && !IsWindowMinimized()) {
            MinimizeWindow();
        }
        windowFocusPrev = focusNow;
    }
    // Alt-Tab opens pause automatically (in co-op the round keeps running).
    if (a.altTabPause) {
        const bool focus = o.testUnfocusAfter >= 0.0 ? f.runtime < o.testUnfocusAfter : IsWindowFocused();
        if (focus) a.hadFocus = true;
        if (a.hadFocus && a.focusPrev && !focus) {
            const bool coopRunning = a.coop->phase() != CoopClient::Phase::Off && !a.coop->isSolo();
            const bool otherOpen = a.ui.settingsOpen || a.ui.soundTestOpen || a.ui.progressOpen || a.wb.open ||
                                   a.ui.resultsOpen || a.ui.inMainMenu || a.ui.pauseOpen || a.ui.sandboxMenuOpen ||
                                   a.ui.coopConnectOpen || a.online.accountOpen || coopRunning;
            if (!otherOpen) {
                a.ui.pauseOpen = true;
                a.log.line("Pause: window lost focus (tick %llu)",
                           static_cast<unsigned long long>(a.world->state().tick));
            } else {
                a.log.line("Window lost focus: no pause (%s)",
                           coopRunning ? "co-op running" : "a menu is open");
            }
        }
        a.focusPrev = focus;
    }
    if (menuBackPressed()) {
        const bool escMenus = a.live && a.isGame && !o.escQuits;
        if (a.ui.soundTestOpen) {
            a.ui.soundTestOpen = false;
            a.ui.settingsOpen = true;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else if (!escMenus) {
            a.done = true;
            a.aborted = !a.live;
        } else if (a.menu->isPromptOpen()) {
            // Prompt closes itself (Esc = Cancel).
        } else if (a.ui.settingsOpen) {
            if (!a.menu->settingsCapturesEsc()) f.closeMenu = true;
        } else if (a.ui.progressOpen) {
            f.closeProgress = true;
        } else if (a.wb.open) {
            if (a.menu->workbenchHandleEsc()) {
                if (a.audioOn) a.audio->play(SoundId::MenuClick);
            } else {
                f.closeWorkbench = true;
            }
        } else if (a.ui.sandboxMenuOpen) {
            a.ui.sandboxMenuOpen = false;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else if (a.ui.loadoutDropPickerOpen) {
            a.ui.loadoutDropPickerOpen = false;
            a.ui.loadoutDropPickerDismissed = true;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else if (a.ui.shopOpen) {
            a.ui.shopOpen = false;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else if (f.coopOverlay || a.ui.inMainMenu || a.ui.resultsOpen) {
            // Co-op windows and results have their own buttons; main menu prompts itself.
        } else if (!a.ui.pauseOpen && *a.scene == Scene::Range &&
                   a.wb.rangeTest.origin != RangeOrigin::None) {
            a.wb.rangeTest.back = true;
            a.sceneSwitch = 4;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else if (a.isNapalmTabletOpen()) {
            a.napalmCancelPending = true;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else {
            a.ui.pauseOpen = !a.ui.pauseOpen;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
            if (a.ui.pauseOpen) a.log.line("Pause (tick %llu)", static_cast<unsigned long long>(a.world->state().tick));
        }
    }
    if (o.duration > 0.0 && f.runtime >= o.duration) a.done = true;
    if (IsKeyPressed(KEY_F3)) a.ui.debugOn = !a.ui.debugOn;
    // Sandbox menu (key F4)
    if (a.live && a.sandbox && a.isGame && isWaveScene(*a.scene) && !f.coopInGame &&
        !a.ui.inMainMenu && !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.pauseOpen && !a.ui.progressOpen &&
        !a.wb.open && !a.ui.resultsOpen && !f.coopOverlay && !a.online.accountOpen &&
        IsKeyPressed(KEY_F4)) {
        a.ui.sandboxMenuOpen = !a.ui.sandboxMenuOpen;
        if (a.audioOn) a.audio->play(SoundId::MenuClick);
    }
    const WavePhase phase = a.isGame ? a.world->state().game.waves.phase : WavePhase::Off;
    const bool pvpInGame = f.coopInGame && (a.coop->isPvp1v1() || (a.isGame && a.world->state().game.pvp.active));
    const PlayerState* curPs = a.isGame ? &a.world->state().game.player : nullptr;
    const bool playerAliveForFortress = curPs && !curPs->dead && !curPs->downed && !curPs->bledOut;
    const bool inWavesFortress =
        a.isGame && *a.scene == Scene::Fortress && !pvpInGame && !a.ui.inMainMenu && !f.coopOverlay;

    // Auto-close Pause-Only Shop when combat resumes or round ends (Prep, Break, Quick-Pad & Sandbox stay allowed).
    if (a.ui.shopOpen) {
        const bool victoryModal = a.isGame && a.world && a.world->state().game.fortress.victoryChoiceActive;
        const bool allowedNow = inWavesFortress && playerAliveForFortress && phase != WavePhase::End && !victoryModal &&
                                (a.sandbox || phase == WavePhase::Break || phase == WavePhase::Prep ||
                                 a.ui.shopState.quickPadId >= 0) &&
                                !a.wb.open && !a.ui.pauseOpen && !a.ui.settingsOpen && !a.ui.resultsOpen;
        if (!allowedNow) {
            a.ui.shopOpen = false;
            a.ui.shopState.quickPadId = -1;
        }
    }

    // Auto-open/close Warzone Loadout Drop Preset Picker synced with player.fortress.loadoutDropPending.
    {
        const bool pendingNow = inWavesFortress && playerAliveForFortress && curPs->fortress.loadoutDropPending &&
                                phase != WavePhase::Off && phase != WavePhase::End;
        if (pendingNow && !a.ui.prevLoadoutDropPending && a.live && !a.wb.open && !a.ui.pauseOpen &&
            !a.ui.settingsOpen && !a.ui.resultsOpen) {
            a.ui.shopOpen = false;
            a.ui.loadoutDropPickerOpen = true;
            a.ui.loadoutDropPickerDismissed = false;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else if (!pendingNow) {
            a.ui.loadoutDropPickerOpen = false;
            a.ui.loadoutDropPickerDismissed = false;
        }
        a.ui.prevLoadoutDropPending = pendingNow;
    }

    // Sandbox Tactical Shop toggle ([N] in Sandbox Waves; [B] stays Workbench in Sandbox).
    if (a.live && a.sandbox && inWavesFortress && playerAliveForFortress && phase != WavePhase::End &&
        !a.wb.open && !a.ui.settingsOpen &&
        !a.ui.soundTestOpen && !a.ui.pauseOpen && !a.ui.progressOpen && !a.ui.sandboxMenuOpen && !a.ui.resultsOpen &&
        !a.ui.loadoutDropPickerOpen && IsKeyPressed(KEY_N)) {
        a.ui.shopOpen = !a.ui.shopOpen;
        if (a.audioOn) a.audio->play(SoundId::MenuClick);
    }

    // Tactical Wave Prep/Break Ready toggle ([F8] in-world or while Shop is open -> triggers 3s skip when ready).
    if (a.live && inWavesFortress && (phase == WavePhase::Break || phase == WavePhase::Prep) && curPs && !curPs->bledOut &&
        !(a.isGame && a.world && a.world->state().game.fortress.victoryChoiceActive) && !a.wb.open &&
        !a.ui.pauseOpen && !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.progressOpen && !a.ui.resultsOpen &&
        IsKeyPressed(KEY_F8)) {
        a.fortressCmdQueue.push_back({FortressCmd::ReadyBreak, 0, 0});
        if (a.audioOn) a.audio->play(SoundId::MenuClick);
    }

    const bool workbenchAllowed =
        a.sandbox || a.coop->phase() == CoopClient::Phase::Lobby ||
        (!pvpInGame && (phase == WavePhase::Off || phase == WavePhase::Prep || phase == WavePhase::End));
    // Workbench key (default B) — in non-Sandbox Fortress Prep/Break toggles Tactical Shop; otherwise opens Workbench.
    if (a.live && a.isGame && !a.wb.open && !a.ui.settingsOpen && !a.ui.soundTestOpen && !a.ui.pauseOpen &&
        !a.ui.progressOpen && !a.ui.loadoutDropPickerOpen && a.ui.workbenchAfterGlide < 0 &&
        !(a.world && a.world->state().game.fortress.victoryChoiceActive) &&
        (lobbyNow || (!a.ui.coopConnectOpen && !a.ui.inMainMenu)) &&
        a.coop->phase() != CoopClient::Phase::Connecting &&
        isKeyCodePressed(a.settings.keys[static_cast<std::size_t>(KeyAction::Workbench)])) {
        if (!a.sandbox && inWavesFortress && (phase == WavePhase::Break || phase == WavePhase::Prep) &&
            playerAliveForFortress) {
            a.ui.shopOpen = !a.ui.shopOpen;
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
        } else if (a.wb.rangeTest.active && *a.scene == Scene::Range && !a.ui.inMainMenu) {
            a.wb.rangeTest.back = true;
            a.sceneSwitch = 4;
        } else if (!workbenchAllowed) {
            a.ui.message = pvpInGame
                               ? std::string(T("pvp.workbench_locked", "The Workbench is not available during a 1v1 match."))
                               : Tw("The Workbench is only available before Wave 1 and after the match.");
            a.ui.messageColor = Color{255, 222, 110, 255};
            a.ui.messageUntil = f.runtime + 2.5;
        } else {
            a.ui.sandboxMenuOpen = false;
            a.ui.resultsOpen = false;
            a.wb.open = true;
            a.menu->openWorkbenchFresh();
            a.wb.prevPage = WorkbenchPage::Loadout;
            a.wb.view = WorkbenchView{};
            setWorkbenchStageMode(a.wb.view, WorkbenchStageMode::Loadout, true);
            a.wb.fadingOut = false;
            a.wb.uiAlpha = (a.test.menuTest || a.test.flowTest || o.hidden) ? 1.0f : 0.0f;
            if (a.audioOn && a.live) a.audio->play(SoundId::WorkbenchOpen);
            if (a.progressOn) refreshChallenges(a.progress, *a.values, a.today());
            a.wb.loadout = effectiveLoadout(a.playerLoadout, *a.values, f.activeLock);
            a.wb.weapon = a.world->weapon()->weaponClass;
            a.wb.returnWeapon = a.wb.weapon;
            a.log.line("Workbench opened (tick %llu)", static_cast<unsigned long long>(a.world->state().tick));
        }
    }
    // Settings key (default F1)
    if (a.live && !a.wb.open && a.ui.workbenchAfterGlide < 0 &&
        (!a.ui.inMainMenu || lobbyNow || a.ui.settingsOpen || a.ui.soundTestOpen) &&
        !a.ui.pauseOpen && !a.ui.progressOpen && !a.menu->settingsCapturesEsc() &&
        isKeyCodePressed(a.settings.keys[static_cast<std::size_t>(KeyAction::Settings)])) {
        if (a.ui.soundTestOpen) {
            a.ui.soundTestOpen = false;
            f.closeMenu = true;
            a.ui.settingsOpen = true;
        } else if (a.ui.settingsOpen) {
            f.closeMenu = true;
        } else {
            a.ui.settingsOpen = true;
            if (a.audioDevices.empty()) a.audioDevices = Audio::outputDevices();
            if (a.audioOn) a.audio->play(SoundId::MenuClick);
            a.log.line("Settings menu opened (tick %llu)", static_cast<unsigned long long>(a.world->state().tick));
        }
    }

    // Results screen after death in wave mode
    if (o.testResults && a.menuOn && a.isGame && !a.ui.resultsOpen && !a.test.resultsImageSaved &&
        !a.wb.open && !a.ui.settingsOpen) {
        a.ui.resultsOpen = true;
    }
    const bool pvpMatchEnded = a.world->state().game.pvp.active &&
                               a.world->state().game.pvp.phase == PvpPhase::MatchEnd;
    if (a.live && a.isGame && !f.coopOverlay && !a.ui.inMainMenu && !a.ui.pauseOpen &&
        (phase == WavePhase::End || pvpMatchEnded) &&
        !a.ui.resultsOpen && !a.wb.open && !a.ui.settingsOpen &&
        (f.coopInGame || pvpMatchEnded || a.world->state().game.player.restartRemaining <= 0.0f)) {
        a.ui.resultsOpen = true;
        a.ui.shopOpen = false;
        a.ui.shopState.quickPadId = -1;
        a.ui.loadoutDropPickerOpen = false;
        a.ui.sandboxMenuOpen = false;
        a.fortressCmdQueue.clear();
        if (pvpMatchEnded) {
            a.log.line("1v1 PvP match over: %d-%d, %d Kills (tick %llu)",
                       static_cast<int>(a.world->state().game.pvp.score[0]),
                       static_cast<int>(a.world->state().game.pvp.score[1]),
                       a.world->state().game.hud.kills, static_cast<unsigned long long>(a.world->state().tick));
        } else {
            a.log.line("Round over: Wave %d, %d Kills (tick %llu)", a.world->state().game.waves.wave,
                       a.world->state().game.hud.kills, static_cast<unsigned long long>(a.world->state().tick));
        }
        a.log.save(a.output + "/protokoll.txt");
    }

    if (o.testCrash && f.runtime > 0.5) {
        a.log.line("Test: intentional crash (--test-crash)");
        triggerIntentionalCrash();
    }
    if (o.testFreeze && !a.test.testFreezeExecuted && f.runtime > 0.4) {
        a.test.testFreezeExecuted = true;
        a.log.line("Test: intentional freeze (--test-freeze)");
        simulateTestFreeze();
        a.done = true;
    }
    // Online Solo: real pause on the server while pause/settings/progress/workbench is open.
    if (f.coopInGame && a.coop->isSolo()) {
        const bool wantPause = a.ui.pauseOpen || a.ui.settingsOpen || a.ui.soundTestOpen || a.ui.progressOpen || a.wb.open;
        if (wantPause != a.online.soloPauseSent) {
            a.online.soloPauseSent = wantPause;
            a.coop->setSoloPause(wantPause);
        }
    }
}

void checkValuesLiveReload(AppState& a, double runtime, ValuesWatcher& watcher) {
    if (!a.live || !a.isGame || runtime < a.nextValuesCheck) return;
    a.nextValuesCheck = runtime + 0.5;
    if (!watcher.changed()) return;
    std::string valuesErr;
    if (const auto next = loadValues(a.o.valuesDir, &valuesErr)) {
        a.values = std::make_shared<const Values>(*next);
        a.world->setValues(a.values);
        sanitize(a.wb.loadout, *a.values);
        sanitize(a.playerLoadout, *a.values);
        a.ui.message = Tw("Values reloaded");
        a.ui.messageColor = Color{150, 255, 150, 255};
        a.ui.messageUntil = runtime + 2.5;
        a.valuesChangedDuringRecording = true;
        a.log.line("Values reloaded (checksum %016llx)", static_cast<unsigned long long>(next->checksum));
    } else {
        a.ui.message = Tw("Error in the value files (the old values remain):\n") + valuesErr;
        a.ui.messageColor = Color{255, 140, 130, 255};
        a.ui.messageUntil = runtime + 12.0;
        a.log.line("Error in value files: %s", valuesErr.c_str());
    }
}

void buildHudExtras(AppState& a, FrameContext& f, bool controlsActive, HudExtras& hudExtras) {
    const WorldState& state = a.frameState;
    hudExtras.world = a.world.get();
    hudExtras.values = a.world->values();
    hudExtras.settings = &a.settings;
    hudExtras.xpSum = a.effects->xpChain();
    hudExtras.xpSince = static_cast<float>(f.visualTime - a.effects->xpChainLast());
    hudExtras.plateBreakSince = static_cast<float>(f.visualTime - a.effects->plateBreakTime());
    auto sinceEvent = [&](double timestamp) -> float {
        return (timestamp >= 0.0 && f.visualTime >= timestamp) ? static_cast<float>(f.visualTime - timestamp) : 100.0f;
    };
    hudExtras.tankDestroyedSince = sinceEvent(a.banner.lastTankExplosionTime);
    hudExtras.droneDestroyedSince = sinceEvent(a.banner.lastDroneExplosionTime);
    hudExtras.droneSelfDestroyed = a.banner.lastDroneSelf;
    hudExtras.vexAnnounceSince = sinceEvent(a.banner.lastVexAnnounceTime);
    hudExtras.vexPhaseChangeSince = sinceEvent(a.banner.lastVexPhaseChangeTime);
    hudExtras.vexPhaseChangeNum = a.banner.lastVexPhaseChangeNum;
    hudExtras.vexShieldBreakSince = sinceEvent(a.banner.lastVexShieldBreakTime);
    hudExtras.vexModuleDestroyedSince = sinceEvent(a.banner.lastVexModuleDestroyedTime);
    hudExtras.vexModuleDestroyedPart = a.banner.lastVexModuleDestroyedPart;
    hudExtras.vexBodyguardSince = sinceEvent(a.banner.lastVexBodyguardTime);
    hudExtras.vexBodyguardType = a.banner.lastVexBodyguardType;
    hudExtras.vexDefeatedSince = sinceEvent(a.banner.lastVexDefeatedTime);
    hudExtras.vexDefeatedBuff = a.banner.lastVexDefeatedBuff;
    hudExtras.vexSubtitleLine = a.audioTick.vexSubtitleLine;
    hudExtras.vexSubtitleSince =
        (a.audioTick.vexSubtitleLine > 0 && a.audioTick.vexSubtitleStart >= 0.0)
            ? static_cast<float>(f.visualTime - a.audioTick.vexSubtitleStart)
            : -1.0f;
    hudExtras.vexSubtitleDuration = a.audioTick.vexSubtitleDuration;
    hudExtras.overdriveEngagedSince = sinceEvent(a.banner.lastOverdriveEngagedTime);
    hudExtras.overdriveEngagedKind = a.banner.lastOverdriveEngagedKind;
    hudExtras.evacStartSince = sinceEvent(a.banner.lastEvacStartTime);
    hudExtras.mutatorAnnounceSince = sinceEvent(a.banner.lastMutatorAnnounceTime);
    hudExtras.mutatorAnnounceCode = a.banner.lastMutatorAnnounceCode;
    hudExtras.midWaveStartSince = sinceEvent(a.banner.lastMidWaveStartTime);
    hudExtras.midWaveStartKind = a.banner.lastMidWaveStartKind;
    hudExtras.rouletteSwapSince = sinceEvent(a.banner.lastRouletteSwapTime);
    hudExtras.rouletteSwapWeapon = a.banner.lastRouletteSwapWeapon;
    hudExtras.upgradeToastSince = sinceEvent(a.banner.lastUpgradeToastTime);
    hudExtras.upgradeToastCode = a.banner.lastUpgradeToastCode;
    hudExtras.upgradeToastLost = a.banner.lastUpgradeToastLost;
    hudExtras.mysterySpawnSince = sinceEvent(a.banner.lastMysterySpawnTime);
    hudExtras.mysteryOutcomeSince = sinceEvent(a.banner.lastMysteryOutcomeTime);
    hudExtras.mysteryOutcomeKind = a.banner.lastMysteryOutcomeKind;
    hudExtras.mysteryOutcomePlayer = a.banner.lastMysteryOutcomePlayer;
    hudExtras.duelStartSince = sinceEvent(a.banner.lastDuelStartTime);
    hudExtras.duelStartKind = a.banner.lastDuelStartKind;
    hudExtras.duelStartReward = a.banner.lastDuelStartReward;
    hudExtras.duelEndSince = sinceEvent(a.banner.lastDuelEndTime);
    hudExtras.duelEndReward = a.banner.lastDuelEndReward;
    hudExtras.duelEndWon = a.banner.lastDuelEndWon;
    hudExtras.duelEndSolo = a.banner.lastDuelEndSolo;
    hudExtras.duelEndWinner = a.banner.lastDuelEndWinner;
    hudExtras.dictatorChosenSince = sinceEvent(a.banner.lastDictatorChosenTime);
    hudExtras.dictatorChosenMutator = a.banner.lastDictatorChosenMutator;
    hudExtras.nukeDetonateSince = sinceEvent(a.banner.lastNukeDetonateTime);
    hudExtras.nukeDetonateKills = a.banner.lastNukeDetonateKills;
    hudExtras.streakChainXp = a.banner.streakChainXp;
    hudExtras.streakClutchSince = sinceEvent(a.banner.streakClutchSaveTime);
    hudExtras.streakNewRecordSince = sinceEvent(a.banner.streakNewRecordTime);
    hudExtras.streakNewRecordKills = a.banner.streakNewRecordKills;
    hudExtras.fortressOnlineSince = sinceEvent(a.banner.lastFortressOnlineTime);
    hudExtras.fortressSectorUnlockSince = sinceEvent(a.banner.lastFortressSectorUnlockTime);
    hudExtras.fortressSectorUnlockId = a.banner.lastFortressSectorUnlockId;
    hudExtras.cashPopups.clear();
    for (const auto& cp : a.banner.cashPopups) {
        const float age = sinceEvent(cp.time);
        if (age >= 0.0f && age < 1.70f && cp.amount != 0) {
            hudExtras.cashPopups.push_back(HudCashPopup{cp.amount, age});
        }
    }
    hudExtras.teamStreakSince = sinceEvent(a.banner.lastTeamStreakTime);
    hudExtras.teamStreakKind = a.banner.lastTeamStreakKind;
    hudExtras.teamStreakName = a.banner.lastTeamStreakName;
    hudExtras.friendlyFireSince = sinceEvent(a.banner.lastFfTime);
    hudExtras.friendlyFireAsVictim = a.banner.lastFfVictim;
    hudExtras.friendlyFireDowned = a.banner.lastFfDowned;
    hudExtras.friendlyFireName = a.banner.lastFfName;
    hudExtras.coopActive = f.coopInGame;
    hudExtras.onlineSolo = f.coopInGame && a.coop->isSolo();
    hudExtras.pingMs = a.coop->pingMs();
    hudExtras.allUnlocked = a.coop->allUnlocked();
    hudExtras.ownSlot = f.coopInGame ? static_cast<std::int8_t>(a.coop->ownSlot()) : 0;
    hudExtras.roomCode = f.realCoopInGame ? a.coop->roomCode() : std::string{};
    hudExtras.spectatorFirstPerson = a.online.spectatorFirstPerson;
    hudExtras.spectatorIndex = a.online.spectatorIndex;
    f.spectatorTargetPtr = nullptr;
    if (a.isGame && a.values && state.game.player.bledOut) {
        std::vector<const TeammateState*> living;
        for (const TeammateState& ts : state.game.teammates) {
            if (ts.active && !ts.dead && !ts.bledOut) living.push_back(&ts);
        }
        if (!living.empty()) {
            const int n = static_cast<int>(living.size());
            const int idx = ((a.online.spectatorIndex % n) + n) % n;
            f.spectatorTargetPtr = living[static_cast<std::size_t>(idx)];
            if (state.game.spectator.active && state.game.spectator.slot == f.spectatorTargetPtr->slot) {
                hudExtras.spectatorWeapon =
                    computeSpectatorWeapon(*a.values, state.game.spectator, f.coopInGame ? &a.coop->lobby() : nullptr);
            } else {
                hudExtras.spectatorWeapon =
                    computeTeammateWeapon(*a.values, *f.spectatorTargetPtr, f.coopInGame ? &a.coop->lobby() : nullptr);
            }
            hudExtras.hasSpectatorWeapon = true;
            if (f.coopInGame && f.spectatorTargetPtr->slot >= 0 && f.spectatorTargetPtr->slot < MAX_COOP_PLAYERS) {
                const LobbyPlayerInfo& sInfo = a.coop->lobby().players[static_cast<std::size_t>(f.spectatorTargetPtr->slot)];
                if (sInfo.occupied && !sInfo.loadoutText.empty()) {
                    Loadout sLo = loadoutFromText(sInfo.loadoutText);
                    sanitize(sLo, *a.values);
                    hudExtras.spectatorKillstreaks = sLo.killstreaks;
                }
            }
        }
    }
    hudExtras.scoreboardOpen =
        a.o.testScoreboard ||
        (controlsActive && isKeyCodeDown(a.settings.keys[static_cast<std::size_t>(KeyAction::Scoreboard)]));
    hudExtras.ownName = a.settings.playerName;
    hudExtras.hints = !a.progressOn || a.progress.stats.rounds < 3;
    hudExtras.sandbox = a.sandbox && isWaveScene(*a.scene) && !a.ui.sandboxMenuOpen && !a.ui.pauseOpen;
    hudExtras.wavesPaused = a.isGame && a.world->game() && a.world->game()->wavesPaused();
    hudExtras.invulnerable = a.isGame && a.world->game() && a.world->game()->isInvulnerable();
    hudExtras.baseInvulnerable = a.isGame && a.world->game() && a.world->game()->isBaseInvulnerable();
    hudExtras.rangeBack =
        (*a.scene == Scene::Range) && (a.wb.rangeTest.origin != RangeOrigin::None);
    if (a.world->game()) {
        hudExtras.perks = a.world->game()->loadout().perks;
        hudExtras.killstreaks = a.world->game()->loadout().killstreaks;
    }
    hudExtras.napalmTabletCursorValid = a.live && a.isNapalmTabletOpen();
    hudExtras.napalmCursorX = a.napalmCursorX;
    hudExtras.napalmCursorY = a.napalmCursorY;
    hudExtras.napalmTabletDir = a.isNapalmTabletOpen() ? a.napalmTabletDir : a.liveYaw;
    if (f.coopInGame && hudExtras.scoreboardOpen) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            const LobbyPlayerInfo& info = a.coop->lobby().players[static_cast<std::size_t>(p)];
            if (!info.occupied) continue;
            Loadout mateLoadout = loadoutFromText(info.loadoutText);
            sanitize(mateLoadout, *a.values);
            hudExtras.teammatePerks[static_cast<std::size_t>(p)] = mateLoadout.perks;
        }
    }
    hudExtras.profileValues = a.values.get();
    hudExtras.profileTextures = &a.renderer->skinPreviewTextures();
    hudExtras.ownProfile = a.buildStore.appearance;
    if (f.coopInGame) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            const LobbyPlayerInfo& info = a.coop->lobby().players[static_cast<std::size_t>(p)];
            hudExtras.teammateProfiles[static_cast<std::size_t>(p)] =
                info.occupied ? appearanceFromNet(*a.values, info.appearance) : Appearance{};
            if (info.occupied && p == a.coop->ownSlot()) {
                hudExtras.ownProfile = hudExtras.teammateProfiles[static_cast<std::size_t>(p)];
            }
        }
    }
    if (a.o.testHudBusy && a.isGame) {
        GameState& gs = a.frameState.game;
        gs.waves.phase = WavePhase::Combat;
        gs.waves.wave = 10;
        gs.waves.left = 14;
        gs.waves.sinceWaveStart = 12.0f;
        gs.waves.riskActive = WaveRisk::MoreSpecialists;
        gs.waves.specialActive = SpecialWave::Ambush;
        gs.waves.uavRemaining = 18.0f;
        gs.waves.uavOwner = 0;
        gs.waves.contractActive = true;
        gs.waves.contractKind = MiniContractKind::Supply;
        gs.waves.contractRemaining = 24.0f;
        gs.waves.contractDuration = 40.0f;
        gs.waves.contractPos = gs.player.pos + Vec3{-4.0f, 0.0f, -18.0f};

        // Commander VEX boss health bar + active subtitle + victory buff
        gs.vex.active = true;
        gs.vex.phase = 2;
        gs.vex.health = 4200.0f;
        gs.vex.healthMax = 6500.0f;
        gs.vex.shieldActive = true;
        gs.vex.shield = 1450.0f;
        gs.vex.shieldMax = 2400.0f;
        gs.vex.moduleMask = 0x0Du;
        hudExtras.vexSubtitleLine = 2;
        hudExtras.vexSubtitleSince = 1.2f;
        hudExtras.vexSubtitleDuration = 6.0f;

        // Co-op squad cards (2 teammates)
        hudExtras.coopActive = true;
        hudExtras.pingMs = 24;
        hudExtras.ownSlot = 0;
        gs.teammates.clear();
        {
            TeammateState tm1;
            tm1.active = true;
            tm1.slot = 1;
            tm1.name = "Valkyrie";
            tm1.kills = 27;
            tm1.health = 88.0f;
            tm1.healthMax = 100.0f;
            tm1.armor = 100.0f;
            tm1.armorMax = 150.0f;
            tm1.sparePlates = 2;
            tm1.pos = gs.player.pos + Vec3{-4.0f, 0.0f, 14.0f};
            gs.teammates.push_back(tm1);
            TeammateState tm2;
            tm2.active = true;
            tm2.slot = 2;
            tm2.name = "Ghost";
            tm2.kills = 19;
            tm2.health = 46.0f;
            tm2.healthMax = 100.0f;
            tm2.armor = 50.0f;
            tm2.armorMax = 150.0f;
            tm2.sparePlates = 1;
            tm2.pos = gs.player.pos + Vec3{6.0f, 0.0f, 14.0f};
            gs.teammates.push_back(tm2);
        }

        // Active left-edge streak durations & buffs
        gs.player.overdriveRemaining = 11.4f;
        gs.player.buffDamageRemaining = 26.0f;
        gs.player.stimRemaining = 3.8f;
        gs.player.fieldExtra.inHealRing = true;
        gs.player.vexBuffKind = VexBuffKind::Damage;
        gs.player.vexBuffWaves = 2;
        gs.player.streakReadyMask = 0x05u;
        gs.player.killstreak = 8;
        gs.player.fieldCharge = 1.0f;
        gs.player.hasC4Active = true;
        gs.player.canInteract = true;
        gs.player.interactKind = 3;
        gs.fieldKs.turret.sentries.clear();
        {
            PlayerSentry sg;
            sg.id = 1;
            sg.owner = 0;
            sg.pos = gs.player.pos + Vec3{7.0f, 0.0f, -14.0f};
            sg.remaining = 31.0f;
            sg.ammo = 94;
            sg.health = 360.0f;
            sg.healthMax = 450.0f;
            sg.deployFraction = 1.0f;
            gs.fieldKs.turret.sentries.push_back(sg);
        }
        gs.fieldKs.turret.drones.clear();
        {
            HunterDrone d1;
            d1.owner = 0;
            d1.targetEnemy = 0;
            gs.fieldKs.turret.drones.push_back(d1);
            HunterDrone d2;
            d2.owner = 0;
            d2.targetEnemy = -1;
            gs.fieldKs.turret.drones.push_back(d2);
        }

        // Active kill feed, XP chain & medals
        gs.hud.kills = 42;
        gs.hud.headshots = 18;
        gs.hud.xpTotal = 5840;
        gs.hud.killFeed.clear();
        for (int i = 0; i < 4; ++i) {
            KillFeedEntry kf;
            kf.age = 0.6f + 0.5f * static_cast<float>(i);
            kf.playerName = (i % 2 == 0) ? "You" : "Valkyrie";
            kf.source = KillSource::Weapon;
            kf.weapon = static_cast<int>(a.playerLoadout.primary);
            kf.headshot = (i % 2 == 0);
            kf.enemy = (i == 0) ? EnemyType::Juggernaut : ((i == 1) ? EnemyType::Sniper : EnemyType::Soldier);
            gs.hud.killFeed.push_back(kf);
        }
        hudExtras.xpSum = 225;
        hudExtras.xpSince = 0.4f;
        gs.hud.xp.clear();
        {
            XpPopup x1;
            x1.points = 100;
            x1.age = 0.35f;
            x1.kind = XpKind::Headshot;
            gs.hud.xp.push_back(x1);
            XpPopup x2;
            x2.points = 75;
            x2.age = 0.45f;
            x2.kind = XpKind::Medal;
            gs.hud.xp.push_back(x2);
            XpPopup x3;
            x3.points = 50;
            x3.age = 0.55f;
            x3.kind = XpKind::Streak;
            gs.hud.xp.push_back(x3);
        }
        gs.hud.awards.clear();
        {
            AwardPopup aw;
            aw.streak = false;
            aw.medal = Medal::Headhunter;
            aw.xp = 75;
            aw.age = 0.5f;
            gs.hud.awards.push_back(aw);
        }
        // Keep sandbox banner hidden in --test-hud-busy since co-op squad is active
        hudExtras.sandbox = false;
        hudExtras.hints = true;
    }
    if (a.o.testStreak >= 2 && a.isGame) {
        GameState& gs = a.frameState.game;
        // Replace any existing streak popup (e.g. from live kills or --test-hud-busy)
        // while preserving medals so busy-HUD overlap tests remain accurate.
        gs.hud.awards.erase(
            std::remove_if(gs.hud.awards.begin(), gs.hud.awards.end(),
                           [](const AwardPopup& aw) { return aw.streak; }),
            gs.hud.awards.end());
        AwardPopup aw;
        aw.streak = true;
        aw.kills = a.o.testStreak;
        aw.xp = a.values ? a.values->streaks.xpFor(a.o.testStreak) : 0;
        aw.age = a.o.testStreakAge;
        gs.hud.awards.push_back(aw);
        gs.hud.streak = a.o.testStreak;
        gs.hud.bestStreak = std::max(gs.hud.bestStreak, a.o.testStreak);
        int chainXp = 0;
        if (a.values) {
            for (int k = 2; k <= a.o.testStreak; ++k) {
                chainXp += a.values->streaks.xpFor(k);
            }
        }
        hudExtras.streakChainXp = chainXp;
        if (a.o.testStreakRecord) {
            hudExtras.streakNewRecordSince = a.o.testStreakAge;
            hudExtras.streakNewRecordKills = a.o.testStreak;
        }
        if (a.o.testStreakClutch) {
            hudExtras.streakClutchSince = a.o.testStreakAge;
        }
        if (a.o.testStreakHitmarker) {
            // Normalized 0..1 kill hitmarker (decays over 0.40 s in core/game.cpp).
            gs.hud.hitmarker = std::clamp(1.0f - a.o.testStreakAge / 0.40f, 0.75f, 1.0f);
            gs.hud.hitmarkerKill = true;
            gs.hud.hitmarkerHead = false;
            gs.hud.hitmarkerArmor = false;
        }
    }
}

void updateMoodAndSkinEffects(AppState& a, const FrameContext& f, Mood& activeMood) {
    const WorldState& state = a.frameState;
    activeMood = (isWaveScene(*a.scene) && !a.wb.open) ? moodAfternoon() : moodDefault();
    if (a.o.mood == "default") activeMood = moodDefault();
    else if (a.o.mood == "afternoon") activeMood = moodAfternoon();
    else if (a.o.mood == "overcast") activeMood = moodOvercast();
    else if (a.o.mood == "dusk") activeMood = moodDusk();
    if (a.o.mood == "dusk" && isWaveScene(*a.scene) && !a.wb.open) {
        const Vec3 lampPositions[] = {
            {-6.0f, 5.6f, -14.2f},  // Hall gate outside
            {8.7f, 3.0f, -14.2f},   // Side door hall
            {-8.0f, 7.8f, -27.0f},  // Hall inside west
            {6.0f, 7.8f, -27.0f},   // Hall inside east
            {22.0f, 5.6f, -25.0f},  // Pipe bridge / containers
            {32.0f, 4.5f, -5.0f},   // Container yard
            {-34.0f, 4.5f, -7.2f},  // Office entrance
            {0.0f, 4.5f, 4.0f},     // Yard floodlight
        };
        const std::size_t insertPos =
            a.frame.world.size() - static_cast<std::size_t>(std::clamp(a.frame.effects.shadowlessCount, 0, static_cast<int>(a.frame.world.size())));
        std::vector<Instance> lampBodies;
        for (const Vec3& p : lampPositions) {
            lampBodies.push_back(makeInstance(translation(p) * scaling({0.55f, 0.22f, 0.35f}), 0xFFDF9E,
                                              InstanceKind::Emissive, Shape::Box));
        }
        a.frame.world.insert(a.frame.world.begin() + static_cast<std::ptrdiff_t>(insertPos), lampBodies.begin(), lampBodies.end());
        struct LampDist {
            float d2;
            Vec3 pos;
        };
        std::vector<LampDist> sorted;
        for (const Vec3& p : lampPositions) sorted.push_back({dot(p - a.frame.camera.eye, p - a.frame.camera.eye), p});
        std::sort(sorted.begin(), sorted.end(), [](const LampDist& x, const LampDist& y) { return x.d2 < y.d2; });
        for (const LampDist& ld : sorted) {
            if (a.frame.effects.lightCount >= MAX_LIGHTS) break;
            PointLight l;
            l.pos = ld.pos + Vec3{0.0f, -0.35f, 0.0f};
            l.color[0] = 4.2f;
            l.color[1] = 2.4f;
            l.color[2] = 0.85f;
            l.radius = 19.0f;
            a.frame.effects.lights[a.frame.effects.lightCount++] = l;
        }
    }
    if (a.isGame && !a.wb.open && !f.menuScene) {
        if (!state.game.fireZones.empty()) a.frame.effects.forceLights = true;
        if (isWaveScene(*a.scene) && isBlackoutActive(state.game)) {
            const bool bossHack = state.game.waves.bossBlackoutRemaining > 0.0f;
            const float u = bossHack ? 1.0f : std::clamp(state.game.waves.sinceWaveStart / 1.2f, 0.0f, 1.0f);
            const float powerT = u * u * (3.0f - 2.0f * u);
            activeMood = lerpMood(activeMood, moodBlackout(), powerT);
            a.frame.effects.forceLights = true;
            if (!state.game.player.dead && !state.game.player.bledOut &&
                state.game.player.empRemaining <= 0.01f) {
                if (a.frame.effects.flashlight) {
                    a.frame.effects.flashlightStrength = 4.2f;
                } else {
                    a.frame.effects.flashlight = true;
                    a.frame.effects.flashlightPos = a.frame.camera.eye;
                    a.frame.effects.flashlightDir = lookDirection(a.frame.camera.yaw, a.frame.camera.pitch);
                    a.frame.effects.flashlightStrength = 1.55f;
                }
            }
        }
        appendEquipmentLights(state.game, a.frame, f.visualTime);
        appendFieldKsLights(state.game, a.frame, f.visualTime);
        appendEventLights(state.game, a.frame, f.visualTime);
    }

    // Animated & reactive weapon skins: set time, heat, kill tier, and ADS ratio
    if (a.wb.open || f.menuScene) {
        const bool fixedSkinFrame = !a.o.testImage.empty() || a.o.testWorkbench || a.o.testWeaponBench || a.o.testMenu ||
                                    a.o.testResults || !a.o.testFlow.empty() || f.screenshotNow;
        if (fixedSkinFrame) {
            a.frame.effects.skinTime = 4.2f;
            a.frame.effects.skinHeat = 0.72f;
            a.frame.effects.skinTier = 0.78f;
            a.frame.effects.skinAim = 0.0f;
        } else {
            const float t = static_cast<float>(GetTime());
            a.frame.effects.skinTime = t;
            a.frame.effects.skinHeat = 0.15f + 0.85f * (0.5f - 0.5f * std::cos(t * 0.85f));
            a.frame.effects.skinTier = 0.5f - 0.5f * std::cos(t * 0.55f);
            a.frame.effects.skinAim = 0.0f;
        }
    } else if (a.isGame) {
        const bool spectatorSkin =
            state.game.player.bledOut && state.game.spectator.active && a.online.spectatorFirstPerson;
        a.frame.effects.skinTime = static_cast<float>(f.visualTime);
        a.frame.effects.skinAim =
            std::clamp(spectatorSkin ? state.game.spectator.player.adsRatio : state.game.player.adsRatio,
                       0.0f, 1.0f);
        const int shotNum = spectatorSkin ? state.game.spectator.weapon.shotNumber : state.game.weapon.shotNumber;
        const int activeWeapon = spectatorSkin ? state.game.spectator.activeWeapon : state.game.activeWeapon;
        if (a.banner.skinLastHeatTime < 0.0 || f.visualTime < a.banner.skinLastHeatTime) {
            a.banner.skinCurrentHeat = 0.0f;
            a.banner.skinLastShotNum = shotNum;
            a.banner.skinLastWeapon = activeWeapon;
            a.banner.skinLastHeatTime = f.visualTime;
        } else {
            const double dt = std::max(0.0, f.visualTime - a.banner.skinLastHeatTime);
            if (dt > 0.0) a.banner.skinCurrentHeat *= std::exp(static_cast<float>(-dt * 0.30));
            if (activeWeapon != a.banner.skinLastWeapon) {
                a.banner.skinLastWeapon = activeWeapon;
                a.banner.skinLastShotNum = shotNum;
            } else if (shotNum < a.banner.skinLastShotNum) {
                a.banner.skinCurrentHeat = 0.0f;
                a.banner.skinLastShotNum = shotNum;
            } else if (shotNum > a.banner.skinLastShotNum) {
                a.banner.skinCurrentHeat =
                    std::min(1.0f, a.banner.skinCurrentHeat + 0.13f * static_cast<float>(shotNum - a.banner.skinLastShotNum));
                a.banner.skinLastShotNum = shotNum;
            }
            a.banner.skinLastHeatTime = f.visualTime;
        }
        a.frame.effects.skinHeat = std::clamp(a.banner.skinCurrentHeat, 0.0f, 1.0f);
        const int skinKills = (spectatorSkin && f.spectatorTargetPtr) ? f.spectatorTargetPtr->kills : state.game.hud.kills;
        a.frame.effects.skinTier = std::clamp(static_cast<float>(skinKills) / 35.0f, 0.0f, 1.0f);
    }
}

// Drift-free pre-swap monotonic frame pacer.
// Replaces raylib's SetTargetFPS(), which sleeps *after* SwapScreenBuffer() using a coarse
// 95%-sleep WaitTime() that overshoots on Windows and produces 60 Hz swap-interval jitter.
struct PrecisionFramePacer {
    Clock::time_point nextPresent{};
    int lastFps = 0;

    void waitBeforeSwap(int targetFps, bool bypass) {
        if (bypass || targetFps <= 0) {
            lastFps = 0;
            return;
        }
        const auto period = std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(1.0 / static_cast<double>(targetFps)));
        const Clock::time_point now = Clock::now();
        if (lastFps != targetFps || nextPresent.time_since_epoch().count() == 0 || now > nextPresent + period) {
            nextPresent = now + period;
            lastFps = targetFps;
            return;
        }
        for (;;) {
            const Clock::time_point t = Clock::now();
            if (t >= nextPresent) break;
            const auto remUs = std::chrono::duration_cast<std::chrono::microseconds>(nextPresent - t).count();
            if (remUs > 2000) {
                sleepPreciseMicroseconds(remUs - 1600);
            } else {
                std::this_thread::yield();
            }
        }
        const Clock::time_point done = Clock::now();
        // If this frame ran late by more than half a frame period, re-anchor from `done`
        // so the next frame never fires a 0.4 ms catch-up burst.
        if (done > nextPresent + period / 2) {
            nextPresent = done + period;
        } else {
            nextPresent += period;
        }
    }
};

void renderFrameAndMenus(AppState& a, FrameContext& f, const HudExtras& hudExtras, Mood activeMood,
                         GpuFrameFence& gpuPacer, PrecisionFramePacer& framePacer) {
    f.staticOnly = (f.screenshotNow && (a.playback || a.o.fast)) || a.o.testWeaponBench;
    if (f.menuScene) activeMood = a.ui.menuLight;
    else if (f.hasWorkbenchLight) activeMood = f.workbenchLight;

    watchdogPhase("frame_draw_3d");
    BeginDrawing();
    if (a.values && a.renderer->needsAccessoryPreviews(a.values->checksum)) {
        std::vector<AccessoryPreviewRequest> accessoryRequests;
        collectAccessoryRequests(*a.values, accessoryRequests);
        a.renderer->updateAccessoryPreviews(accessoryRequests, a.values->checksum);
    }
    if (a.values && a.menuOn && (a.ui.inMainMenu || a.ui.profileOpen || a.coop->isActive())) {
        std::vector<SkinPreviewRequest> bannerRequests;
        collectBannerRequest(*a.values, a.buildStore.appearance.banner, bannerRequests);
        if (a.ui.profileOpen) {
            for (const ProfileItemValues& p : a.values->progress.profileItems) {
                if (p.kind == ProfileKind::Banner) collectBannerRequest(*a.values, p.id, bannerRequests);
            }
        }
        if (a.coop->isActive()) {
            for (const LobbyPlayerInfo& info : a.coop->lobby().players) {
                if (info.occupied) collectBannerRequest(*a.values, appearanceFromNet(*a.values, info.appearance).banner, bannerRequests);
            }
        }
        if (!bannerRequests.empty()) {
            a.renderer->updateSkinPreviews(bannerRequests, a.frame.effects.skinTime, 0.0f, 0.0f);
        }
    }
    if (a.values && !a.ui.toasts.empty() && !a.wb.open) {
        std::vector<SkinPreviewRequest> toastSkinRequests;
        for (const Toast& toast : a.ui.toasts) {
            if (toast.itemId.empty()) continue;
            const WeaponClass wc = (toast.weapon >= 0 && toast.weapon < WEAPON_COUNT)
                                       ? static_cast<WeaponClass>(toast.weapon)
                                       : WeaponClass::AssaultRifle;
            const AttachmentValues* att = findAttachment(*a.values, toast.itemId, wc);
            if (!att) att = findAttachment(*a.values, toast.itemId, WeaponClass::AssaultRifle);
            if (att && att->slot == Slot::Cosmetic) {
                const bool dup = std::any_of(toastSkinRequests.begin(), toastSkinRequests.end(),
                                             [&](const SkinPreviewRequest& r) { return r.id == att->id; });
                if (!dup) {
                    const InstanceKind kind = att->pattern == CamoPattern::None
                                                  ? InstanceKind::WeaponSteel
                                                  : camoPatternToInstanceKind(att->pattern);
                    const unsigned int color = att->hasColor ? att->color : 0x5E6670u;
                    const bool anim = att->skinCategory == SkinCategory::Animated ||
                                      att->skinCategory == SkinCategory::Reactive;
                    toastSkinRequests.push_back(SkinPreviewRequest{att->id, color, kind, anim});
                }
            } else {
                collectBannerRequest(*a.values, toast.itemId, toastSkinRequests);
            }
        }
        if (!toastSkinRequests.empty()) {
            a.renderer->updateSkinPreviews(toastSkinRequests, a.frame.effects.skinTime, a.frame.effects.skinHeat,
                                           a.frame.effects.skinTier);
        }
    }
    if (a.wb.open && a.values) {
        const bool skinsActive = a.menu->workbenchPage() == WorkbenchPage::Skins;
        std::vector<SkinPreviewRequest> skinRequests;
        skinRequests.reserve(64);
        skinRequests.push_back(SkinPreviewRequest{"", 0x2B2F36u, InstanceKind::WeaponSteel, false});
        for (const AttachmentValues* att : partsFor(*a.values, a.wb.weapon)) {
            if (!att || att->slot != Slot::Cosmetic) continue;
            const InstanceKind kind = att->pattern == CamoPattern::None ? InstanceKind::WeaponSteel
                                                                        : camoPatternToInstanceKind(att->pattern);
            const unsigned int color = att->hasColor ? att->color : 0x5E6670u;
            const bool anim = skinsActive && (att->skinCategory == SkinCategory::Animated ||
                                              att->skinCategory == SkinCategory::Reactive);
            skinRequests.push_back(SkinPreviewRequest{att->id, color, kind, anim});
        }
        a.renderer->updateSkinPreviews(skinRequests, a.frame.effects.skinTime, a.frame.effects.skinHeat,
                                       a.frame.effects.skinTier);
    }
    a.renderer->beginFrame(a.frame.camera, a.frame.world, a.frame.shadowCenter, a.frame.shadowRadius, &a.frame.nearView,
                           WEAPON_FOV, &a.frame.effects, &a.frame.soft, &activeMood);
    watchdogPhase("frame_draw_ui");
    drawHudOverlay(a, f, hudExtras);
    a.renderer->endFrame();
    a.renderer->present();

    // Menu and debug overlay sit above the finished frame (excluded from screenshots).
    const bool menuDrawn = a.menuOn && (a.ui.debugOn || a.isOverlayOpen());
    if (menuDrawn) drawMenuLayer(a, f);

    if (!f.staticOnly && !a.ui.debugOn && a.settings.perfOverlay > PERF_OFF &&
        (!a.test.menuTest || a.o.settingsSet) &&
        !(a.wb.open && !a.ui.settingsOpen && !a.ui.progressOpen && !a.ui.soundTestOpen && a.menu->workbenchUiHidden())) {
        a.hud->drawPerf(a.settings.perfOverlay, a.stats.fpsDisplay, a.stats.frameMs, f.coopInGame,
                        a.coop->pingMs(), accentRgb(a.settings.accent), GetScreenHeight(), 0.0f);
    }
    if (menuDrawn) saveMenuTestImages(a, f);

    // Test image "coop_match"
    const double coopWaitTime = std::max(2.5, a.o.testImageAfter);
    if (a.test.testCoopRound && !a.test.testImageSaved &&
        ((a.test.testCoopInGameSince >= 0.0 && f.runtime > a.test.testCoopInGameSince + coopWaitTime) ||
         f.runtime > a.o.testImageAfter + 25.0)) {
        a.test.testImageSaved = true;
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = readWindowPixels(a.windowWidth, a.windowHeight)) {
            Image win{pixel, a.windowWidth, a.windowHeight, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string file = a.output + "/koop_runde.png";
            a.log.line("Co-op round image: %s%s", file.c_str(), ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
            std::free(pixel);
        }
        a.log.line("Co-op round: %s, %d teammates in frame state", a.coop->isInGame() ? "running" : "NOT started",
                   static_cast<int>(a.frameState.game.teammates.size()));
        for (const TeammateState& m : a.frameState.game.teammates) {
            const LobbyPlayerInfo* info = (m.slot >= 0 && m.slot < MAX_COOP_PLAYERS)
                                              ? &a.coop->lobby().players[static_cast<std::size_t>(m.slot)]
                                              : nullptr;
            a.log.line("Co-op teammate slot %d (%s): held weapon %s, laser %s, distance %.1f m, lobby loadout: %s",
                       m.slot + 1, m.name.c_str(),
                       weaponId(static_cast<WeaponClass>(std::clamp(m.activeWeaponKind, 0, WEAPON_COUNT - 1))),
                       m.laserOn ? "on" : "off", length(m.pos - a.frameState.game.player.pos),
                       info && info->occupied ? info->loadoutText.c_str() : "(unknown)");
        }
        a.done = true;
    }
    if (!a.test.flowImage.empty()) {
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = readWindowPixels(a.windowWidth, a.windowHeight)) {
            Image win{pixel, a.windowWidth, a.windowHeight, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string file = a.output + "/" + a.test.flowImage + ".png";
            a.log.line("Flow image: %s%s", file.c_str(), ExportImage(win, file.c_str()) ? "" : "  (ERROR)");
            std::free(pixel);
        }
        a.test.flowImage.clear();
    }
    rlDrawRenderBatchActive();
    watchdogPhase("frame_gpu_sync");
    markAndLimitGpuFrame(gpuPacer);
    flushGpuCommands();
    framePacer.waitBeforeSwap(a.appliedTargetFps, a.settings.vsync || a.o.fast || f.screenshotNow);
    watchdogPhase("frame_swap_end");
    EndDrawing();
    if (a.settings.vsync && a.settings.windowMode != WINDOW_FULLSCREEN && !a.o.hidden && !a.o.fast && !f.screenshotNow) {
        waitForDwmVblank();
    }
    ++a.stats.frames;
}

void closeOverlaysAndSwitchScene(AppState& a, const FrameContext& f) {
    if (a.ui.settingsOpen && (f.closeMenu || f.quitRequested || a.done)) {
        a.ui.settingsOpen = false;
        a.menu->clearSettingsState();
        a.saveSettingsNow();
        a.log.line("Settings menu closed, settings saved: %s", a.o.settingsFile.c_str());
        a.tickClock.reset();
        a.keysRemembered = 0;
        a.clickAnglesRemembered = false;
    }
    if (a.ui.progressOpen && (f.closeProgress || a.sceneSwitch != 0 || f.quitRequested || a.done)) {
        a.ui.progressOpen = false;
    }
    if (a.ui.profileOpen && (f.closeProfile || a.sceneSwitch != 0 || f.quitRequested || a.done)) {
        a.ui.profileOpen = false;
        if (a.wb.newChanged) {
            a.wb.newChanged = false;
            if (a.online.active) {
                a.accountClient->markNewSeenAsync(a.online.seenNewList);
                a.online.seenNewList.clear();
            } else {
                a.saveProgressNow("Profile: new items seen");
            }
        }
    }
    if (a.wb.open && (f.closeWorkbench || a.sceneSwitch != 0 || f.quitRequested || a.done)) {
        closeWorkbench(a, f);
    }
    if (a.sceneSwitch != 0) switchScene(a, f.runtime);
    if (f.quitRequested) a.done = true;

    // Cursor: free while a menu or the Napalm tactical tablet is open, or the window is unfocused.
    if (a.live) {
        const bool focusOk = a.o.testUnfocusAfter >= 0.0 || IsWindowFocused();
        const bool free = a.isOverlayOpen() || a.isNapalmTabletOpen() || !focusOk;
        if (free != a.cursorFree || a.stats.frames == 0) {
            a.cursorFree = free;
            if (free) {
                EnableCursor();
            } else {
                DisableCursor();
                a.mouseLockFrames = 3;
                a.tickClock.reset();
                a.keysRemembered = 0;
                a.clickAnglesRemembered = false;
            }
        }
    }
}

// --- The Game ----------------------------------------------------------------
int play(const Options& o) {
    auto appPtr = std::make_unique<AppState>(o);
    AppState& a = *appPtr;
    InstanceLockGuard instanceLock;

    bool noSettingsFile = false;
    bool testSwitches = false;
    if (const int rc = loadRunConfig(a, instanceLock, noSettingsFile, testSwitches); rc >= 0) return rc;
    if (!openGameWindow(a)) return 2;

    int iconCount = 0;
    if (const int rc = checkUpdateAndLoadAssets(a, instanceLock, iconCount); rc >= 0) return rc;
    if (!startGraphicsAndAudio(a, iconCount)) return 2;

    loadProgressAndLoadout(a, testSwitches);
    if (!startWorldAndState(a, noSettingsFile)) return 2;

    ValuesWatcher watcher(o.valuesDir);
    const Clock::time_point start = Clock::now();
    Clock::time_point lastFrame = start;

    watchdogPhase("main_loop_start");
    if (a.realPlay || o.testFreeze) startFreezeWatchdog();
    GpuFrameFence gpuPacer;
    PrecisionFramePacer framePacer;

    while (!a.done) {
        FrameContext f;
        const Clock::time_point now = Clock::now();
        f.frameTime = std::chrono::duration<double>(now - lastFrame).count();
        f.runtime = std::chrono::duration<double>(now - start).count() - a.stats.pauseTime;
        lastFrame = now;

        {
            const char* modeName = a.coop->isInGame() ? (a.coop->isSolo() ? "online_solo" : "coop")
                                                   : (a.sandbox ? "sandbox" : "offline");
            const int waveNum = (a.isGame && a.world) ? a.world->state().game.waves.wave : 0;
            const std::uint64_t tickNum = a.world ? a.world->state().tick : 0;
            const int enemyCount = (a.isGame && a.world && a.world->game()) ? a.world->game()->livingSoldiers() : 0;
            watchdogHeartbeat("frame_begin", a.sceneName.c_str(), modeName, waveNum, tickNum, enemyCount,
                              static_cast<float>(f.frameTime * 1000.0), IsWindowFocused(), IsWindowMinimized());
        }
        if (!a.firstFrame) {
            if (o.benchmark) a.stats.frameTimes.push_back(f.frameTime);
            a.stats.fpsWindowTime += f.frameTime;
            ++a.stats.fpsWindowFrames;
            if (a.stats.fpsWindowTime >= 0.5) {
                a.stats.fpsDisplay = a.stats.fpsWindowFrames / a.stats.fpsWindowTime;
                a.stats.frameMs = 1000.0 * a.stats.fpsWindowTime / a.stats.fpsWindowFrames;
                a.stats.fpsWindowTime = 0.0;
                a.stats.fpsWindowFrames = 0;
            }
        }

        // --- Online Account & Co-op Network ---
        watchdogPhase("frame_net");
        if (a.netOn) pollAccountResponses(a, f.runtime);
        if (a.netOn && a.values) {
            const int level = a.progressOn ? playerLevel(a.values->progress, a.progress.playerXp).level : 0;
            a.coop->setAppearance(appearanceToNet(*a.values, a.buildStore.appearance, level));
        }
        if (a.netOn && a.coop->isActive()) updateCoopNetwork(a, f.runtime);

        const bool testPvpLobby =
            a.test.menuTest && (o.testImage == "pvp_lobby" || o.testImage == "pvp_lobby_wait");
        f.coopOverlay = a.ui.coopConnectOpen || a.coop->phase() == CoopClient::Phase::Connecting ||
                        a.coop->phase() == CoopClient::Phase::Lobby || testPvpLobby;
        const bool lobbyNow = (a.coop->phase() == CoopClient::Phase::Lobby && !a.coop->isSolo()) || testPvpLobby;
        f.coopInGame = a.coop->isInGame();
        f.realCoopInGame = f.coopInGame && !a.coop->isSolo();
        if (a.test.testCoopRound && f.coopInGame && a.test.testCoopInGameSince < 0.0) a.test.testCoopInGameSince = f.runtime;
        f.activeLock = (a.coop->isActive() && a.coop->allUnlocked()) ? nullptr : a.lock;

        // Non-blocking background update check
        if (a.realPlay && !o.noUpdate && !a.packageVersion.empty()) {
            const bool inMenuOrPostRound =
                a.ui.inMainMenu || f.coopOverlay || a.ui.resultsOpen ||
                (a.isGame && a.world->state().game.waves.phase == WavePhase::End);
            static bool updateFocusPrev = true;
            const bool updateFocusNow = IsWindowFocused();
            if (inMenuOrPostRound && !updateFocusPrev && updateFocusNow) requestUpdateCheck(false);
            updateFocusPrev = updateFocusNow;
            updateBackgroundUpdater(inMenuOrPostRound);
        }
        if (consumeUpdateRestartRequest()) {
            a.updateRestartRequested = true;
            a.done = true;
        }

        // --- Window, Hotkeys, Look, Live Reload & Core Ticks ---
        processWindowAndHotkeys(a, f, lobbyNow);
        updateLook(a, f.runtime);
        checkValuesLiveReload(a, f.runtime, watcher);

        watchdogPhase("frame_core_tick");
        const int due = (a.firstFrame || a.isPaused()) ? 0 : (o.fast ? 1 : a.tickClock.elapsed(f.frameTime));
        if (f.coopInGame && due > 0) a.coop->updateRenderTick(f.runtime);
        runTickLoop(a, f, due);

        const bool controlsActive = a.live && !a.isOverlayOpen();
        if (controlsActive && f.coopInGame && a.world->state().game.player.bledOut) {
            if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_V)) a.online.spectatorFirstPerson = !a.online.spectatorFirstPerson;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ++a.online.spectatorIndex;
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) --a.online.spectatorIndex;
        }
        if (a.isGame) {
            const int gateNow = a.world->state().game.waves.gate;
            if (gateNow != a.stats.gatePrev && gateNow >= 0) ++a.stats.gateAnnouncements;
            a.stats.gatePrev = gateNow;
        }

        // --- Build Frame ---
        const bool exact = o.fast || f.screenshotNow;
        const float alpha = exact ? 1.0f : static_cast<float>(a.tickClock.alpha());
        f.visualTime =
            (static_cast<double>(a.prev.tick) +
             (static_cast<double>(a.world->state().tick) - static_cast<double>(a.prev.tick)) * static_cast<double>(alpha)) *
            TICK_DURATION;
        a.frameState = mix(a.prev, a.world->state(), alpha);
        if (f.coopInGame) a.coop->interpolateForFrame(a.frameState, f.runtime);
        if (a.test.testCoopRound && f.coopInGame && o.testLook) {
            a.liveYaw = degToRad(o.testLookYaw);
            a.livePitch = degToRad(o.testLookPitch);
        } else if (a.test.testCoopRound && f.coopInGame) {
            for (const TeammateState& m : a.frameState.game.teammates) {
                if (!m.active) continue;
                const PlayerState& me = a.frameState.game.player;
                const Vec3 eye = me.pos + Vec3{0.0f, me.eyeHeight, 0.0f};
                const Vec3 target = m.pos + Vec3{0.0f, 1.15f, 0.0f};
                a.liveYaw = yawTo(eye, target);
                a.livePitch = std::atan2(target.y - eye.y, std::hypot(target.x - eye.x, target.z - eye.z));
                break;
            }
        }
        f.look.active = a.live;
        f.look.yaw = a.liveYaw;
        f.look.pitch = a.livePitch;
        f.look.spectatorFirstPerson = a.online.spectatorFirstPerson;
        f.look.spectatorIndex = a.online.spectatorIndex;
        f.look.coopLobby = f.coopInGame ? &a.coop->lobby() : nullptr;
        f.look.ownAppearance = &a.buildStore.appearance;
        const bool deterministicFrame =
            static_cast<bool>(a.playback) || o.hidden || o.fast || f.screenshotNow || a.test.menuTest || a.test.flowTest;
        f.look.visualTime = deterministicFrame ? -1.0 : f.visualTime;
        const double fmSwitchTime = a.effects->fireModeSwitchTime();
        const double fmNow =
            deterministicFrame ? (static_cast<double>(a.frameState.tick) * TICK_DURATION) : f.visualTime;
        f.look.fireModeToggleAge = (fmSwitchTime >= 0.0 && fmNow >= fmSwitchTime && (fmNow - fmSwitchTime) < 0.35)
                                       ? static_cast<float>(fmNow - fmSwitchTime)
                                       : -1.0f;
        f.lobbyPhase = a.coop->phase() == CoopClient::Phase::Lobby ||
                       (a.test.menuTest && (o.testImage == "pvp_lobby" || o.testImage == "pvp_lobby_wait"));
        f.menuScene = a.menuOn && a.isGame && (a.ui.inMainMenu || f.lobbyPhase) && !a.wb.open;
        f.uiDt = a.firstFrame ? 0.0f : std::min(static_cast<float>(f.frameTime), 0.05f);

        buildFrameScene(a, f);
        if (o.testCamera) {
            a.frame.camera.eye = {o.testCameraPos[0], o.testCameraPos[1], o.testCameraPos[2]};
            a.frame.camera.yaw = degToRad(o.testCameraYaw);
            a.frame.camera.pitch = degToRad(o.testCameraPitch);
            a.frame.camera.roll = 0.0f;
            a.frame.camera.fovDeg = 59.0f;
            a.frame.nearView.clear();
            a.frame.effects = FrameEffects{};
        }

        HudExtras hudExtras;
        buildHudExtras(a, f, controlsActive, hudExtras);
        appendFrameExtras(a, f, hudExtras);

        if (a.audioOn && !a.ui.soundTestOpen) {
            a.audio->setListener(a.frame.camera.eye, lookDirection(a.frame.camera.yaw, a.frame.camera.pitch));
        }
        watchdogPhase("frame_audio");
        if (a.audioOn) updateAudioFrame(a, f.frameTime);

        Mood activeMood = moodDefault();
        updateMoodAndSkinEffects(a, f, activeMood);

        // --- Render ---
        const bool windowMinimized =
            !o.hidden && !a.test.testRun && (IsWindowMinimized() || GetRenderWidth() <= 0 || GetRenderHeight() <= 0);
        if (windowMinimized) {
            watchdogPhase("frame_minimized");
            PollInputEvents();
            WaitTime(0.015);
        } else {
            a.applyTargetFps();
            renderFrameAndMenus(a, f, hudExtras, activeMood, gpuPacer, framePacer);
        }

        closeOverlaysAndSwitchScene(a, f);

        const Clock::time_point beforeSave = Clock::now();
        if (f.screenshotNow) {
            const std::string file = a.output + "/screenshot.png";
            const bool saved = saveScreenshot(*a.renderer, file);
            a.log.line("Screenshot at tick %lld: %s%s", o.screenshotTick, file.c_str(),
                       saved ? "" : "  (ERROR saving)");
            if (a.isGame) writeScreenshotReport(a);
            if (o.endTick >= 0 && o.screenshotTick >= o.endTick) a.done = true;
            if (a.playback && o.endTick < 0 && a.world->state().tick >= a.playback->ticks.size()) a.done = true;
            lastFrame = Clock::now();
            a.stats.pauseTime += std::chrono::duration<double>(lastFrame - beforeSave).count();
            a.firstFrame = true;
            continue;
        }
        if (!a.menu->settingsCapturesEsc() &&
            isKeyCodePressed(a.settings.keys[static_cast<std::size_t>(KeyAction::Screenshot)])) {
            const std::string file =
                a.output + "/screenshot_manuell_" + std::to_string(++a.stats.manualScreenshots) + ".png";
            if (saveScreenshot(*a.renderer, file)) {
                a.log.line("Screenshot saved: %s", file.c_str());
                a.ui.toastText = Tw("Screenshot saved");
                a.ui.toastStart = f.runtime;
            }
            lastFrame = Clock::now();
            a.stats.pauseTime += std::chrono::duration<double>(lastFrame - beforeSave).count();
            a.firstFrame = true;
            continue;
        }
        a.firstFrame = false;
        if (a.wb.imageOnly && o.testWeaponBench && a.stats.frames >= 3) {
            saveWeaponCheckBenchView(a);
        } else if (a.wb.imageOnly && a.stats.frames >= 3) {
            const std::string file = a.output + "/werkbank_waffe.png";
            a.log.line("Workbench weapon image: %s%s", file.c_str(),
                       saveScreenshot(*a.renderer, file) ? "" : "  (ERROR)");
            a.done = true;
        }
    }

    const double totalTime = std::chrono::duration<double>(Clock::now() - start).count();

    // Even an aborted round counts; save on exit.
    a.finishRound("on exit");
    a.setSandbox(false);
    a.saveProgressNow("on exit");

    // --- Shutdown ---
    writeShutdownReport(a, totalTime);
    int exitCode = 0;
    writeShutdownEvaluation(a, exitCode);
    a.log.save(a.output + "/protokoll.txt");

    watchdogPhase("shutdown");
    stopFreezeWatchdog();
    finishDiagnosticsSessionClean();

    shutdownBackgroundUpdate();
    if (a.audioOn) a.audio->shutdown();
    if (a.menuOn) a.menu->shutdown();
    a.hud->shutdown();
    shutdownProfileGraphics();
    icons().shutdown();
    destroyGpuFrameFence(gpuPacer);
    a.renderer->shutdown();
    setMessageWindow(nullptr);
    CloseWindow();
    instanceLock.release();
    if (a.updateRestartRequested) {
        if (!restartApplication("")) {
            reportError("Milly could not restart automatically.\n\nPlease launch Milly.exe again to apply the update.");
        }
        return 0;
    }
    return exitCode;
}

int run(int argc, char** argv) {
    std::string error;
    const std::optional<Options> options = parseOptions(argc, argv, &error);
    if (!options) {
        reportError(error + "\n\nFor all launch options run: build\\release\\bin\\milly.exe --help");
        if (!isWindowedApp()) std::printf("\n%s", helpText());
        return 2;
    }
    if (options->task == Options::Task::SendDiagnostics) {
        const std::string api = options->diagnosticsUrl.empty() ? std::string(OFFICIAL_ACCOUNT_API) : options->diagnosticsUrl;
        return sendPendingDiagnosticsSync(options->diagnosticsDir, api) ? 0 : 1;
    }
    // Crash report: written to output\.
    initCrashReport("output");
    crashHeader(TextFormat("Program: %s, Network v%u", isWindowedApp() ? "Milly.exe" : "milly.exe",
                           static_cast<unsigned>(NET_PROTOCOL_VERSION)));
    setDiagnosticsVersion(packageVersionText(), isWindowedApp() ? "Milly.exe" : "milly.exe",
                          static_cast<unsigned>(NET_PROTOCOL_VERSION));
    watchdogPhase("start");
    switch (options->task) {
    case Options::Task::Help:
        std::printf("%s", helpText());
        return 0;
    case Options::Task::GenerateRecording:
        return generateRecordingFile(*options);
    case Options::Task::CompareImages:
        SetTraceLogLevel(LOG_WARNING);
        return compareImageFiles(*options);
    case Options::Task::WriteSounds: {
        std::filesystem::create_directories(options->soundDir);
        const int count = Audio::writeGeneratedSounds(options->soundDir);
        std::printf("%d sounds written to %s\n", count, options->soundDir.c_str());
        return count > 0 ? 0 : 1;
    }
    case Options::Task::UpdateKey:
        return toolGenerateUpdateKey(options->updateKey, options->updateHeader);
    case Options::Task::UpdatePackage:
        return toolSignPackage(options->updateDir, options->updateKey, options->updateRevision,
                               options->updateVersion);
    case Options::Task::IconImages:
        SetTraceLogLevel(LOG_WARNING);
        return writeIconImages(options->soundDir);
    case Options::Task::CheckWeapons:
        return checkWeaponsCommand(*options);
    case Options::Task::SendDiagnostics:
        return 0;
    case Options::Task::Play:
        break;
    }
    if (const std::string missing = missingGameFiles(); !missing.empty()) {
        reportError(missing);
        return 2;
    }
    {
        std::string textErr;
        // Without --language, English is loaded first; play() then loads the language from settings.
        // If English is missing (incomplete package), fall back to German rather than failing to start.
        if (!loadTexts(options->languageFile.empty() ? languageFileFor("en") : options->languageFile, &textErr) &&
            !(options->languageFile.empty() && loadTexts(languageFileFor("de"), &textErr))) {
            reportError("Could not read the language file:\n\n" + textErr + fileHint());
            return 2;
        }
    }
    return play(*options);
}

} // namespace

int millyMain(int argc, char** argv) {
    setConsoleUtf8();
    // Catch any unhandled C++ exception and show a friendly error instead of a silent abort.
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        stopFreezeWatchdog();
        reportException("std::exception", e.what());
        setMessageWindow(nullptr);
        reportError(std::string("Milly had to close due to an unexpected error:\n\n") + e.what());
        return 2;
    } catch (...) {
        stopFreezeWatchdog();
        reportException("unknown_exception", "Unknown C++ exception");
        setMessageWindow(nullptr);
        reportError("Milly had to close due to an unexpected error.");
        return 2;
    }
}
