// Main client application internals: shared application state (AppState),
// per-frame context (FrameContext), and declarations of main_*.cpp modules.
// Dedicated namespace milly::main_internal so names never collide with milly::.
#pragma once

#include "client/audio.h"
#include "client/audio_extras.h"
#include "client/menu.h"
#include "client/menu_scene.h"
#include "client/profile_graphics.h"
#include "client/raw_mouse.h"
#include "client/scene_frame.h"
#include "client/settings.h"
#include "client/shop_overlay.h"
#include "client/weapons_checker.h"
#include "core/build.h"
#include "core/game_state.h"
#include "core/input.h"
#include "core/math.h"
#include "core/progress.h"
#include "core/tick.h"
#include "core/values_types.h"
#include "core/world.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace milly {

class AccountClient;
class CoopClient;
class Effects;
class Hud;
class Renderer;
struct HudExtras;
struct Options;
struct RendererSettings;
struct Values;

} // namespace milly

namespace milly::main_internal {

// --- Constants ---------------------------------------------------------------
constexpr float MOUSE_BASE_SENS = 0.0009f; // radians per mouse count at sensitivity 1.0
constexpr float MAX_PITCH = 1.5f;
constexpr float UI_FADE_DURATION = 0.15f;  // smooth UI fade between main menu and workbench

// Collects log lines: prints to console and writes to a file at shutdown.
class Log {
public:
    void line(const char* format, ...);
    void save(const std::string& file) const;

private:
    std::string content_;
};

// --- main_tools.cpp: timestamps, toasts, screenshots, tools, friendly errors -------------------------
std::string nowAsText();
int todayFromClock();

struct Toast {
    std::string text;
    Color color = RAYWHITE;
    double start = 0.0;
    ProgressNotice::Kind kind = ProgressNotice::Kind::PlayerLevel;
    std::string itemId; // unlocked cosmetic id (camo, charm/trophy, profile item) for visual preview
    int weapon = -1;    // WeaponClass as int when relevant
};
Color colorFor(ProgressNotice::Kind kind);
Toast makeToast(const ProgressNotice& notice, double start);
Toast makeToastFromCoopText(const Values* values, const std::string& rawText, double start);

bool saveScreenshot(const Renderer& renderer, const std::string& file);

int compareImageFiles(const Options& o);
int generateRecordingFile(const Options& o);
int writeIconImages(const std::string& dir);
int checkWeaponsCommand(const Options& o);

std::string fileHint();
std::string valuesErrorText(const std::string& dir, const std::string& error);
std::string missingGameFiles();

void setWindowIcon();

void simulateTestFreeze();

// --- main_input.cpp: keys and toggle actions ---------------------------------------------------------
struct ToggleState {
    bool aim = false;
    bool crouch = false;
    bool sprint = false;
    void clear() { aim = crouch = sprint = false; }
};

std::uint32_t heldKeys(const Settings& s, bool isProbe, const ToggleState& ts);
std::uint32_t newlyPressedKeys(const Settings& s, bool isProbe, ToggleState& ts);

// --- main_audio.cpp: event sounds, occlusion, reverb, ambient, low health ----------------------------
class PitchJitter {
public:
    float pitch(float spread) {
        state_ = state_ * 1664525u + 1013904223u;
        const float unit = static_cast<float>((state_ >> 8) & 0xFFFFu) / 65535.0f;
        return 1.0f + spread * (2.0f * unit - 1.0f);
    }

private:
    unsigned int state_ = 2463534242u;
};

SoundId shotSound(std::uint8_t weapon, bool suppressed);
bool isSoundOccluded(const std::vector<Block>& blocks, Vec3 listener, Vec3 pos);
float roomReverbAmount(Scene scene, const std::vector<Block>& blocks, Vec3 eye);
void ambientZones(Scene scene, Vec3 eye, float* wind, float* industrial, float* hall);

struct BossVoiceTracker {
    EnemyType type = EnemyType::Soldier;
    bool alive = false;
    bool spawnSpoken = false;
    float lastStop = 0.0f;
    int lastCallTick = -600;
};

struct AudioTickState {
    int sprintStepCounter = 0;
    int enemyStepCounter = 0;
    int tick = 0;
    int lastContactTick = -600;
    int lastCombatRadioTick = -600;
    int lastPainTick = -600;
    int lastCountdownSec = 0;
    int lastCountdownWave = -1;
    int lastPvpCountdownSec = 0;
    int lastPvpCountdownRound = -1;
    std::uint64_t lastWorldTick = 0;
    std::vector<BossVoiceTracker> bossTrackers;
    int lastBossCallTick = -600;
    VexVoiceTickCooldown vexVoiceCooldown;
    int vexSubtitleLine = 0;
    double vexSubtitleStart = -100.0;
    float vexSubtitleDuration = 0.0f;
    double vexSubtitleLastTick = -1.0;
};

void playEvents(Audio& audio, const World& world, Vec3 listenerPos, PitchJitter& jitter, AudioTickState& ts,
                int coopOwnSlot = -1, bool allPlatesBroken = false);

struct LowHealthAudio {
    float muffle = 0.0f;      // 0 = clear, 1 = most muffled
    float beatsPerMin = 0.0f; // 0 = no heartbeat
};
LowHealthAudio lowHealthAudio(const PlayerState& s);

// --- Shared sub-states of AppState -------------------------------------------------------------------
struct TestVexRun {
    bool active = false;
    int vexIdx = -1;
    int phase = 1;
    Vec3 vexPos{};
    Vec3 playerPos{};
    Vec3 forward{0.0f, 0.0f, 1.0f};
    Vec3 right{-1.0f, 0.0f, 0.0f};
    std::string effect;
};

enum class RangeOrigin {
    None,
    MainMenu,
    Workbench,
};

struct RangeTestState {
    RangeOrigin origin = RangeOrigin::None;
    bool active = false;
    bool starting = false;
    bool back = false;
    int mainPage = 0;
    WeaponClass weapon = WeaponClass::AssaultRifle;
    int slot = 0, tab = 0, switcherSlot = 0;
    bool charmMode = false;
    WorkbenchPage page = WorkbenchPage::Loadout;
    WorkbenchView view;
};

struct UiState {
    bool inMainMenu = false;
    bool pauseOpen = false;
    bool firstRunOpen = false;
    bool settingsOpen = false;
    bool debugOn = false;
    bool soundTestOpen = false;
    bool progressOpen = false;
    bool profileOpen = false;
    float profileYaw = 0.0f;
    bool sandboxMenuOpen = false;
    bool shopOpen = false;
    bool loadoutDropPickerOpen = false;
    bool loadoutDropPickerDismissed = false;
    bool prevLoadoutDropPending = false;
    ShopOverlayState shopState;
    bool resultsOpen = false;
    bool coopConnectOpen = false;
    bool coopConnectIsPvp = false;
    bool coopConnectIsFortress = false;
    bool roundManuallyEnded = false;

    std::string message;
    double messageUntil = 0.0;
    Color messageColor = RAYWHITE;
    std::string toastText;
    double toastStart = 0.0;
    std::vector<Toast> toasts;

    float soundTestReverb = -1.0f;
    int soundTestAmbient = 0;
    bool soundTestMusic = false;

    MenuCamera menuCamera;
    Mood menuLight = moodAfternoon();
    int workbenchAfterGlide = -1;
    float mainMenuUiAlpha = 1.0f;
    bool mainMenuFadingOut = false;
    bool mainMenuOwnFade = false;
    std::array<std::string, MAX_COOP_PLAYERS> lobbyLoadoutText;
    std::array<Loadout, MAX_COOP_PLAYERS> lobbyLoadout;
};

struct WorkbenchStatus {
    bool open = false;
    bool imageOnly = false;
    Loadout loadout;
    WeaponClass weapon = WeaponClass::AssaultRifle;
    SpecialWeaponModel specialWeapon = SpecialWeaponModel::None;
    WorkbenchView view;
    std::string coordsText;
    bool previewActive = false;
    int previewSlot = -1;
    std::string previewPart;
    bool previewWeaponActive = false;
    WeaponClass previewWeapon = WeaponClass::AssaultRifle;
    bool newChanged = false;
    float uiAlpha = 1.0f;
    bool fadingOut = false;
    WeaponClass returnWeapon = WeaponClass::AssaultRifle;
    WorkbenchPage prevPage = WorkbenchPage::Loadout;
    RangeTestState rangeTest;
};

struct OnlineStatus {
    bool active = false;
    bool accountOpen = false;
    bool accountAtStartup = false;
    bool autoLoginActive = false;
    bool soloStarting = false;
    bool soloPauseSent = false;
    bool buildsDirty = false;
    double buildsDirtySince = 0.0;
    bool spectatorFirstPerson = true;
    int spectatorIndex = 0;
    Progress offlineProgress;
    BuildStore offlineBuilds;
    Loadout offlineLoadout;
    Progress netProgress;
    BuildStore netBuilds;
    std::vector<std::string> seenNewList;
};

struct EventBannerTimers {
    int skinLastShotNum = 0;
    int skinLastWeapon = -1;
    double skinLastHeatTime = -1.0;
    float skinCurrentHeat = 0.0f;
    double lastTankExplosionTime = -100.0;
    double lastDroneExplosionTime = -100.0;
    bool lastDroneSelf = false;
    double lastVexAnnounceTime = -100.0;
    double lastVexPhaseChangeTime = -100.0;
    int lastVexPhaseChangeNum = 0;
    double lastVexShieldBreakTime = -100.0;
    double lastVexModuleDestroyedTime = -100.0;
    int lastVexModuleDestroyedPart = -1;
    double lastVexBodyguardTime = -100.0;
    int lastVexBodyguardType = -1;
    double lastVexDefeatedTime = -100.0;
    int lastVexDefeatedBuff = 0;
    double lastTeamStreakTime = -100.0;
    int lastTeamStreakKind = -1;
    std::string lastTeamStreakName;
    double lastFfTime = -100.0;
    bool lastFfVictim = false;
    bool lastFfDowned = false;
    std::string lastFfName;
    // v3.0 Overdrive & Evacuation banners (M2/M3)
    double lastOverdriveEngagedTime = -100.0;
    int lastOverdriveEngagedKind = 0;
    double lastEvacStartTime = -100.0;
    double lastMutatorAnnounceTime = -100.0;
    int lastMutatorAnnounceCode = 0;
    double lastMidWaveStartTime = -100.0;
    int lastMidWaveStartKind = 0;
    double lastRouletteSwapTime = -100.0;
    int lastRouletteSwapWeapon = -1;
    double lastUpgradeToastTime = -100.0;
    int lastUpgradeToastCode = 0;
    bool lastUpgradeToastLost = false;
    double lastMysterySpawnTime = -100.0;
    double lastMysteryOutcomeTime = -100.0;
    int lastMysteryOutcomeKind = 0;
    int lastMysteryOutcomePlayer = -1;
    // v3.0 M6 30s Duels / Solo Challenges banners
    double lastDuelStartTime = -100.0;
    int lastDuelStartKind = 0;
    int lastDuelStartReward = 0;
    double lastDuelEndTime = -100.0;
    int lastDuelEndReward = 0;
    bool lastDuelEndWon = false;
    bool lastDuelEndSolo = false;
    std::string lastDuelEndWinner;
    double lastDictatorChosenTime = -100.0;
    int lastDictatorChosenMutator = 0;
    double lastNukeDetonateTime = -100.0;
    int lastNukeDetonateKills = 0;
    // Multi-kill streak chain tracking (v2)
    int streakChainXp = 0;
    int streakLastKills = 0;
    float streakLastAge = 0.0f;
    double streakClutchSaveTime = -100.0;
    int streakPreMatchBest = 0;
    bool streakPreMatchBestInit = false;
    double streakNewRecordTime = -100.0;
    int streakNewRecordKills = 0;
    bool streakRecordChimePending = false;
    double streakLastTickTime = -1.0;
    // v4.0 Operation Fortress HUD popups & banners
    struct CashPopupEntry {
        int amount = 0;
        double time = -100.0;
    };
    std::vector<CashPopupEntry> cashPopups;
    double lastFortressOnlineTime = -100.0;
    double lastFortressSectorUnlockTime = -100.0;
    int lastFortressSectorUnlockId = -1;
};

struct RoundStats {
    long long frames = 0;
    int manualScreenshots = 0;
    double pauseTime = 0.0;
    int effectBoxesInFrame = 0;
    int effectSoftInFrame = 0;
    float lastShake[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::vector<double> frameTimes;
    std::vector<std::uint64_t> killTicks;
    std::vector<std::uint64_t> explosionTicks;
    std::vector<std::uint64_t> smokeTicks;
    std::vector<Vec3> killPositions;
    int deaths = 0;
    int gateAnnouncements = 0;
    int gatePrev = -1;
    double fpsWindowTime = 0.0;
    int fpsWindowFrames = 0;
    double fpsDisplay = 0.0;
    double frameMs = 0.0;
};

struct TestStatus {
    bool flowTest = false;
    bool testRun = false;
    bool menuTest = false;
    bool testCoopRound = false;
    bool testCoopStarted = false;
    double testCoopInGameSince = -1.0;
    TestVexRun vexRun;
    int benchStep = 0;
    WeaponCheckMeta benchMetaLeft{};
    bool soundTestImageSaved = false;
    bool menuImageSaved = false;
    bool workbenchImageSaved = false;
    bool resultsImageSaved = false;
    bool testImageSaved = false;
    bool testRangeClick = false;
    std::string flowImage;
    int flowStep = 0;
    MenuAction testMainAction = MenuAction::None;
    MenuAction testPauseAction = MenuAction::None;
    int glideFrame = 0;
    long long glideOpenSince = -1;
    int returnStep = 0;
    double returnStartTime = -1.0;
    Progress testResultsAfter;
    std::vector<std::string> testResultsMessages;
    bool testFreezeExecuted = false;
};

// Central state of a run (allocated on the heap).
struct AppState {
    explicit AppState(const Options& opt);
    ~AppState();

    const Options& o;
    Log log;
    std::optional<Recording> playback;
    std::string sceneName;
    std::uint64_t seed = 0;
    std::optional<Scene> scene;
    bool isGame = false;
    bool stressTest = false;
    std::string output;
    bool live = false;
    bool realPlay = false;
    bool menuOn = false;
    bool netOn = false;
    std::string packageVersion;

    // Window & Graphics info
    Settings settings;
    int monitorWidth = 0;
    int monitorHeight = 0;
    int windowWidth = 0;
    int windowHeight = 0;
    bool fullscreenActive = false;
    int appliedTargetFps = -1;
    float aspectRatio = 16.0f / 9.0f;
    std::string gpu;
    std::string opengl;

    // Subsystems (declaration order = reverse destruction order)
    std::shared_ptr<const Values> values;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<Hud> hud;
    std::unique_ptr<Menu> menu;
    std::unique_ptr<Audio> audio;
    std::unique_ptr<World> world;
    std::unique_ptr<Effects> effects;
    std::unique_ptr<AccountClient> accountClient;
    std::unique_ptr<CoopClient> coop;

    // Audio status
    bool audioOn = false;
    std::vector<std::string> audioDevices;
    PitchJitter jitter;
    AudioTickState audioTick;
    float currentReverb = 0.05f;
    float heartbeatRem = 0.0f;
    float empCrackleRem = 0.0f;
    int heartbeats = 0;
    float muffleMax = 0.0f;
    float muffleNow = 0.0f;

    // Progress, Sandbox & Loadout
    bool sandbox = false;
    bool sandboxRemembered = false;
    bool progressLoaded = false;
    bool progressOn = false;
    Progress progress;
    bool progressCorrupt = false;
    std::string progressHint;
    std::string progressSaved;
    const Progress* lock = nullptr;
    Progress roundStart;
    std::vector<std::string> roundMessages;
    bool roundCommitted = false;
    WavePhase progressPhase = WavePhase::Off;
    bool hardcoreMode = false;
    BuildStore buildStore;
    Loadout playerLoadout;
    BuildStore realBuildStore;
    Loadout realLoadout;

    // World snapshots, recording, tick & input
    WorldState prev;
    WorldState frameState;
    SceneFrame frame;
    Recording recording;
    bool valuesChangedDuringRecording = false;
    bool recordingSavedThisSession = false;
    std::uint32_t lastLoggedDeathSeq = 0;
    TickClock tickClock;
    float liveYaw = 0.0f;
    float livePitch = 0.0f;
    RawMouseStatus rawMouse;
    bool rawMouseReported = false;
    bool rawMouseWasActive = false;
    double nextRawMouseQuery = 0.0;
    double nextValuesCheck = 0.5;
    int mouseLockFrames = 3;
    std::uint32_t keysRemembered = 0;
    bool clickAnglesRemembered = false;
    float clickYaw = 0.0f;
    float clickPitch = 0.0f;
    ToggleState toggle;
    // Napalm Tactical Map Tablet (live interactive overlay, does not pause simulation)
    bool napalmTabletWasOpen = false;
    float napalmCursorX = 0.0f;
    float napalmCursorY = 0.0f;
    float napalmTabletDir = 0.0f;
    bool napalmOrderPending = false;
    float napalmOrderX = 0.0f;
    float napalmOrderZ = 0.0f;
    float napalmOrderDir = 0.0f;
    bool napalmCancelPending = false;
    // Operation Fortress queued discrete commands (Shop, ReadyBreak, LoadoutDrop, Pads, Sectors)
    std::deque<QueuedFortressCmd> fortressCmdQueue;

    // Lifecycle & Focus
    bool firstFrame = true;
    bool done = false;
    bool aborted = false;
    bool updateRestartRequested = false;
    int sceneSwitch = 0; // 1 = Range, 2 = Testmap, 3 = Waves, 4 = MainMenu
    bool altTabPause = false;
    bool hadFocus = false;
    bool focusPrev = true;
    bool cursorFree = false;

    // Organized sub-states
    UiState ui;
    WorkbenchStatus wb;
    OnlineStatus online;
    EventBannerTimers banner;
    RoundStats stats;
    TestStatus test;

    // Central actions & predicates (implemented in client/main.cpp)
    RendererSettings buildRendererSettings(const Settings& s) const;
    void saveSettingsNow() const;
    void applyWindow();
    void applyTargetFps();
    int today() const;
    void switchToOnline(Progress&& onlineP, BuildStore&& onlineB, const std::string& accountName);
    void switchToOffline();
    void saveProgressNow(const char* reason);
    void finishRound(const char* reason);
    void setSandbox(bool on);
    bool isMenuOverlayOpen() const;
    bool isOverlayOpen() const;
    bool isNapalmTabletOpen() const;
    bool isPaused() const;
};

// Short-lived state of a single frame pass in run().
struct FrameContext {
    double frameTime = 0.0;
    double runtime = 0.0;
    double visualTime = 0.0;
    float uiDt = 0.0f;
    bool coopOverlay = false;
    bool lobbyPhase = false;
    bool coopInGame = false;
    bool realCoopInGame = false;
    bool menuScene = false;
    bool staticOnly = false;
    const Progress* activeLock = nullptr;
    LiveLook look;
    Mood workbenchLight = moodDefault();
    bool hasWorkbenchLight = false;
    const TeammateState* spectatorTargetPtr = nullptr;
    bool closeMenu = false;
    bool closeWorkbench = false;
    bool closeProgress = false;
    bool closeProfile = false;
    bool quitRequested = false;
    bool screenshotNow = false;
};

// --- Module functions of client/main_*.cpp -----------------------------------------------------------

// main_test_images.cpp
void setupTestEnemies(AppState& a);
void setupMenuTest(AppState& a);
void runTestFlowStep(AppState& a, FrameContext& f);
void saveMenuTestImages(AppState& a, const FrameContext& f);
void writeScreenshotReport(AppState& a);
void saveWeaponCheckBenchView(AppState& a);

// main_coop.cpp
void pollAccountResponses(AppState& a, double runtime);
void updateCoopNetwork(AppState& a, double runtime);

// main_input.cpp
void updateLook(AppState& a, double runtime);

// main_tick.cpp
void runTickLoop(AppState& a, FrameContext& f, int due);

// main_frame.cpp
void buildFrameScene(AppState& a, FrameContext& f);
void appendFrameExtras(AppState& a, const FrameContext& f, const HudExtras& hudExtras);
void drawHudOverlay(AppState& a, const FrameContext& f, const HudExtras& hudExtras);
void drawFortressShopOverlay(AppState& a, FrameContext& f);

// main_audio.cpp
void updateAudioFrame(AppState& a, double frameTime);

// main_menus.cpp
void drawMenuLayer(AppState& a, FrameContext& f);

// main_switch.cpp
void closeWorkbench(AppState& a, const FrameContext& f);
void switchScene(AppState& a, double runtime);

// main_shutdown.cpp
void writeShutdownReport(AppState& a, double totalTime);
void writeShutdownEvaluation(AppState& a, int& exitCode);

} // namespace milly::main_internal
