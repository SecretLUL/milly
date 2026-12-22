// Game launch options (test mode, tools, co-op, self-updater).
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace milly {

struct Options {
    // What should the application do?
    enum class Task {
        Play,
        GenerateRecording,
        CompareImages,
        Help,
        WriteSounds,
        IconImages,
        UpdateKey,       // Generate keypair for the self-updater
        UpdatePackage,   // Turn a game directory into a package (write manifest and sign)
        CheckWeapons,    // Weapon pipeline: run 3D geometry checker headlessly
        SendDiagnostics, // Send anonymous crash/freeze reports from an outbox directory
    };
    Task task = Task::Play;

    std::string scene = "trial";
    std::uint64_t seed = 1;
    bool seedSet = false; // specified with --seed (otherwise derived from clock in normal play)
    std::string output;   // directory for screenshots, metrics, log (empty = output/<scene>)
    std::string valuesDir = "config";             // directory with tuning value files
    std::string languageFile; // empty = language from settings; otherwise forced (--language de|en|file)
    std::string settingsFile = "settings.toml";   // player settings
    bool settingsSet = false; // --settings explicitly specified: also applies in test runs
    std::string buildsFile = "builds.toml";       // saved weapon builds (loadouts)
    bool buildsSet = false;   // --builds explicitly specified
    std::string build;                            // build for this run, e.g. "optic=red_dot" ("-" = bare weapon)
    bool buildSet = false;
    // Save file (level, unlocks, challenges). In normal play "save.toml";
    // test runs only use it if --progress is specified.
    std::string progressFile = "save.toml";
    bool progressSet = false;
    bool sandbox = false;     // everything unlocked, nothing saved (neither progress nor builds)
    int todayDay = -1;        // for tests: override system clock day number (-1 = clock)

    // Window and display
    bool fullscreen = false;
    bool hidden = false;      // do not show window (for automated tests)
    int windowWidth = 1600;
    int windowHeight = 900;
    bool windowSet = false;   // --window was explicitly specified
    int renderWidth = 0;      // 0 = match window
    int renderHeight = 0;
    int msaa = 4;
    bool msaaSet = false;
    int shadowResolution = 2048;
    bool shadowSet = false;
    int graphicsQuality = -1; // -1 = from settings, otherwise 0..3 (Low..Ultra)
    std::string mood;         // empty = default, otherwise afternoon|overcast|dusk
    bool vsync = false;
    int fpsLimit = 0;         // 0 = unlimited
    bool fpsLimitSet = false; // --fps-limit was specified (overrides settings)
    bool mute = false;
    float volume = -1.0f;     // 0 to 1; overrides settings (-1 = not specified)

    // Test mode
    bool fast = false;        // one tick per frame without waiting for wall clock
    bool record = false;      // record inputs (output/recording.txt)
    std::string playback;     // play back recording file
    long long screenshotTick = -1; // save screenshot at this tick
    long long endTick = -1;        // exit at this tick
    double duration = 0.0;         // exit after this many seconds (0 = never)
    bool benchmark = false;        // record and evaluate frame times
    bool testMenu = false;         // open menu and debug overlay immediately and save screenshot
    bool testWorkbench = false;    // open workbench immediately and save screenshot
    std::string testSlot;          // which slot is selected (e.g. "muzzle")
    bool testWorkbenchCoords = false; // continuously log clickable workbench coordinates
    std::string testWorkbenchWeapon;  // which weapon the workbench displays, e.g. "pistol"
    bool testWorkbenchLoadout = false; // open workbench in loadout main menu
    bool testWorkbenchDetails = false; // open details column in modify view
    bool testWorkbenchUiOff = false;   // start workbench with UI hidden (key H)
    int testGearSelect = -1;       // Loadout: open the picker of this slot (GEAR_* + index)
    int testWorkbenchSlot = -1;        // weapon switcher slot (0 = Primary, 1 = Secondary, 2 = Special)
    std::string testWorkbenchPreview;  // simulate hovering over this part in the open slot
    bool testWorkbenchRandom = false;  // apply a random build when opening workbench
    std::uint64_t testWorkbenchRandomSeed = 42;
    bool testResults = false;          // show results screen immediately with sample data and save image
    bool testResultsCoop = false;      // sample results screen with co-op team & awards
    int testWaveRisk = 0;              // 1 = wave intermission with wave-risk banner, 2 = active risk + revive-shield HUD
    std::string testOverdrive;         // "vote" | "banner" | "evac"
    bool testBlackout = false;         // wave mode: blackout special wave active immediately
    bool testMortarTarget = false;     // wave mode: mortar targeter (green laser) active immediately
    bool testKillstreaksReady = false; // wave mode (sandbox/test): all 3 killstreak slots ready at start
    bool testToast = false;            // show sample toasts (level up, etc.) right at start
    bool testHudBusy = false;          // populate busy in-game HUD widgets for overlap verification screenshots
    int testStreak = 0;                // inject synthetic multi-kill streak popup (>= 2) for HUD verification
    float testStreakAge = 0.08f;       // age in seconds for --test-streak popup (default: impact peak)
    bool testStreakRecord = false;     // with --test-streak: show golden NEW RECORD badge
    bool testStreakClutch = false;     // with --test-streak: show CLUTCH SAVE flash & badge
    bool testStreakHitmarker = false;  // with --test-streak: show tier-tinted kill hitmarker
    // For test screenshots without recording: these keys are held every tick (bitmask as in core/input.h,
    // e.g. 256 = aim), and view direction is fixed (in degrees).
    std::uint32_t testKeys = 0;
    std::uint32_t testKeysAfter = 0;   // only for coop_round tests: also pressed 0.8 s after round start
    int testPressedCode = 0;           // physical key code (as in keys.h), translated via bindings
    bool testLook = false;
    float testLookYaw = 0.0f, testLookPitch = 0.0f;
    float testPos[3] = {0.0f, 0.0f, 0.0f}; // place player at this position
    bool testPosSet = false;
    bool testNoHud = false;            // no HUD overlays (for weapon-only image comparisons)
    bool testNoEffects = false;        // do not draw bullet holes, particles, and casings
    bool testShapes = false;           // show primitive shapes side by side
    int testWeaponShape = 0;           // with --test-workbench: bare weapon side view (1) or without it (2)
    bool testWeaponBench = false;      // weapon pipeline: render 6 standard views + empty mask + hands view + bench_meta.json
    std::string checkWeaponsFilter;    // for --check-weapons (empty/"all" = all weapons, otherwise id)
    bool testManyWeapons = false;      // workbench weapon selector shows 8 extra placeholders per category
    bool testScoreboard = false;       // scoreboard (Tab) open in every frame
    bool testSoundTest = false;        // open sound test page immediately
    float testReverb = -1.0f;          // fixed reverb amount 0..1 for measurements (-1 = automatic by location)
    // Wave mode: no waves; instead a Soldier, Rusher, and Armored stand 7 m in front of the player, plus a barrel.
    bool testEnemies = false;
    // Like testEnemies, but with Juggernaut, Infiltrator, Grenadier, Sniper (stationary, fighting; player invulnerable).
    bool testEnemiesNew = false;
    // Phase-1 bosses (Pyro, Phantom, Technician incl. shield drone & 2 active sentry guns) in front of player.
    bool testBosses = false;
    // Showcase both Enemy K9 dogs (red harness) and Friendly K9 Unit killstreak dogs (cyan harness) in front of player.
    bool testK9 = false;
    // Optional boss HUD effect for hidden test screenshots: "emp", "stunned", "sentry", or "all".
    std::string testBossEffect;
    // Phase-2 BIG BOSS Commander VEX: test mode, start phase (1..3), and optional effect showcase.
    bool testVex = false;
    int testVexPhase = 1;
    std::string testVexEffect;
    // Wave mode with exactly 3 remaining enemies (1 in view, 2 off-screen) to test arrow indicators.
    bool testLastEnemies = false;
    float testSniperDist = 7.0f;       // distance in front of player for Sniper
    int testEnemyCenter = -1;          // which of the four (0 = Juggernaut ... 3 = Sniper) stands directly at crosshair
    float testSmoke[3] = {0.0f, 0.0f, 0.0f}; // place a smoke cloud at this position
    bool testSmokeSet = false;
    float testArmor = -1.0f;           // player starting armor (wave mode), -1 = default
    // Free camera for test screenshots: view the scene from any point.
    bool testCamera = false;
    float testCameraPos[3] = {0.0f, 0.0f, 0.0f};
    float testCameraYaw = 0.0f, testCameraPitch = 0.0f; // in degrees
    double warmup = 5.0;               // seconds excluded from benchmark

    // Tools
    std::string recordingFile;         // for --generate-recording
    int recordingTicks = 600;
    std::string imageA, imageB;        // for --compare
    std::string soundDir;              // for --write-sounds and --icon-images
    // Seconds after which the window is treated as unfocused (like Alt-Tab), for testing pause hidden (-1 = off).
    double testUnfocusAfter = -1.0;
    bool testCrash = false;            // intentionally crash shortly after start (for crash report test)
    bool testFreeze = false;           // freeze watchdog test (blocks main thread briefly)
    std::string diagnosticsDir;        // for --send-diagnostics
    std::string diagnosticsUrl;        // optional API target for diagnostics tests (e.g. http://127.0.0.1:18770)
    bool noDiagnosticsUpload = false;  // disable diagnostics upload for this run

    // Main menu and pause
    bool mainMenu = false;             // start in main menu (wave mode scene in background)
    bool escQuits = false;             // Esc quits immediately (for legacy tests with real inputs)
    std::string testImage;             // open a menu and save window as image (names: see --help)
    // Plays a fixed menu flow without input (hidden window) and saves to explicitly specified files
    // (--progress, --builds, --settings are required):
    // sandbox = main menu, sandbox, modify in workbench, back to main menu (nothing may change);
    // range = same via firing range (counter-check: modification must be in builds file);
    // sandbox_quit = modify in sandbox and quit there (still nothing may change).
    std::string testFlow;
    double testImageAfter = 1.6;       // seconds after start to save test image
    float testProfileYaw = 0.0f;       // degrees: rotation of profile figure in test image (180 = from behind)
    int testFont = -1;                 // font candidate 0..2 for this run (-1 = from settings)
    int testAccent = -1;               // accent color 0..2 for this run (-1 = from settings)

    // Self-updater
    bool checkUpdate = false;          // run updater even in a test run (otherwise only on real Milly.exe launch)
    bool noUpdate = false;             // never check for updates
    bool afterUpdate = false;          // appended by app itself: just updated and restarted
    std::uint32_t waitPid = 0;         // internal: on self-restart, wait for previous process to exit
    std::string updateDir;             // for --update-package: game directory
    std::string updateKey;             // file with secret key (--update-key or --update-generate-key)
    std::string updateHeader = "client/update_key.h"; // output path for public key header
    unsigned long long updateRevision = 0;
    std::string updateVersion;

    // Co-op multiplayer
    bool coop = false;                 // start directly in co-op connection window
    std::string coopServer;            // --server IP: connect directly
    int coopPort = 0;                  // --port N (0 = from settings / 27015)
    std::string coopName;              // --name TEXT
};

// Parses launch options. On error: returns std::nullopt and writes reason to *error.
std::optional<Options> parseOptions(int argc, char** argv, std::string* error);

const char* helpText();

} // namespace milly
