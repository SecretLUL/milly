#include "client/options.h"

#include "core/progress.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace milly {

namespace {

bool parseSize(const std::string& text, int* width, int* height) {
    int b = 0, h = 0;
    if (std::sscanf(text.c_str(), "%dx%d", &b, &h) != 2 || b <= 0 || h <= 0) return false;
    *width = b;
    *height = h;
    return true;
}

} // namespace

const char* helpText() {
    return "Milly - Command-line options\n"
           "  --scene trial|stress|game|range|waves               which scene to run (default: trial)\n"
           "  --build TEXT                  loadout for this run, e.g.\n"
           "                                primary=smg;tactical=smoke;smg:optic=holo;pistol:muzzle=silencer\n"
           "                                (\"-\" = bare weapons; without --build, the last used loadout applies)\n"
           "  --builds FILE                 saved loadouts (default: builds.toml)\n"
           "  --save FILE                   player save file (default in normal play: save.toml;\n"
           "                                test runs only read and write it with this flag)\n"
           "  --sandbox                     unlock all weapons, attachments, and perks; nothing is saved\n"
           "  --today YYYY-MM-DD            override date for daily challenges (for tests)\n"
           "  --config DIR                  directory with config TOML files (default: config)\n"
           "  --lang de|en|FILE             override UI language (default: from settings.toml)\n"
           "  --settings FILE               player settings (default: settings.toml;\n"
           "                                when explicitly given, also applies in test runs)\n"
           "  --seed N                      random seed (default: 1 in test runs, otherwise from clock)\n"
           "  --output DIR                  output directory for screenshots, metrics, and logs\n"
           "  --fullscreen                  fullscreen mode\n"
           "  --window WxH                  window size (default: 1600x900)\n"
           "  --hidden                      do not show window (for automated tests)\n"
           "  --resolution WxH              render resolution (default: window size)\n"
           "  --msaa N                      MSAA level (1 = off, 2, 4; default: 4)\n"
           "  --shadow N                    shadow map resolution (1024, 2048, 4096; default: 2048)\n"
           "  --graphics LEVEL              graphics preset: low, medium, high, ultra\n"
           "  --mood NAME                   lighting mood: default, afternoon, overcast, dusk\n"
           "  --vsync                       enable VSync\n"
           "  --fps-limit N                 limit frame rate (0 = unlimited)\n"
           "  --mute                        no audio output\n"
           "  --volume X                    master volume 0 to 1 (0 = audio runs silently)\n"
           "  --fast                        one tick per frame without waiting for the clock\n"
           "  --record                      record inputs (recording.txt in output dir)\n"
           "  --replay FILE                 replay recorded inputs\n"
           "  --screenshot-tick N           save a screenshot at tick N\n"
           "  --end-tick N                  exit at tick N\n"
           "  --duration SECONDS            exit after N seconds\n"
           "  --benchmark                   record and summarize frame times\n"
           "  --test-menu                   open settings menu and debug overlay and save screenshot\n"
           "  --test-camera x,y,z,y,p       free camera for screenshots (pos in m, yaw/pitch in deg)\n"
           "  --test-workbench [SLOT]       open workbench and save screenshot (e.g. --test-workbench muzzle);\n"
           "                                with --hidden, renders only the workbench weapon without UI\n"
           "  --test-workbench-regions      write clickable workbench regions to workbench_regions.txt\n"
           "  --test-workbench-weapon W     weapon shown in workbench (assault_rifle, smg, shotgun, pistol, ...)\n"
           "  --test-workbench-slot SLOT    select slot in workbench (e.g. optic, muzzle, cosmetic, charm)\n"
           "  --test-workbench-slot-pos P   weapon switcher slot (primary, secondary, special)\n"
           "  --test-workbench-loadout      open workbench in loadout overview\n"
           "  --test-workbench-details      open details column in modify view (key 1)\n"
           "  --test-workbench-ui-off       start workbench with UI hidden (key H)\n"
           "  --test-killstreak-select P    expand killstreak picker for slot P (1..3) in loadout\n"
           "  --test-gear-select P          open loadout picker for slot P (equipment 1-3, perks 4-6, killstreaks 7-9)\n"
           "  --test-workbench-preview T    simulate hover preview for attachment T in selected slot\n"
           "  --test-workbench-random [S]   apply random build (seed S) when opening workbench\n"
           "  --test-weapon-bench           render 8 inspection views (incl. hands) + bench_meta.json (for tools/weapon_check.py)\n"
           "  --test-popup                  show sample popups (level up, challenge...) at start\n"
           "  --test-streak N               inject synthetic multi-kill streak popup (N >= 2) for HUD screenshots\n"
           "  --test-streak-age T           age in seconds for --test-streak popup (default: 0.08)\n"
           "  --test-streak-record          with --test-streak: show golden NEW RECORD badge\n"
           "  --test-streak-clutch          with --test-streak: show CLUTCH SAVE bar flash and badge\n"
           "  --test-streak-hitmarker       with --test-streak: show tier-tinted kill hitmarker\n"
           "  --test-results                show match results screen immediately and save screenshot\n"
           "  --test-buttons N              held button bitmask (256 = aim, 32 = crouch, 128 = fire)\n"
           "  --test-buttons-after N        for --test-image coop_match, also held 0.8s after start\n"
           "  --test-look y,p               fixed look angle in degrees (yaw, pitch)\n"
           "  --test-pos x,y,z              place player at coordinates\n"
           "  --test-no-hud                 hide HUD overlays (world and weapon only)\n"
           "  --test-no-effects             disable bullet holes, dust, sparks, and brass\n"
           "  --test-shapes                 show all six primitive shapes\n"
           "  --test-scoreboard             keep scoreboard (Tab) open on every frame\n"
           "  --test-sound-preview          open Sound Preview dev page immediately\n"
           "  --test-reverb X               fixed reverb mix 0 to 1 for measurements\n"
           "  --test-enemies                wave mode without waves: soldier, rusher, and heavy in front of player\n"
           "  --test-enemies-new            same as --test-enemies with juggernaut, infiltrator, grenadier, sniper\n"
           "  --test-bosses                 same as --test-enemies with pyro, phantom, technician (+ drone) & sentries\n"
        "  --test-k9                     showcase Enemy K9 dogs + Friendly K9 Unit killstreak dogs in front of player\n"
           "  --test-boss-effect TYPE       boss HUD effect for screenshots: emp, stunned, sentry, or all\n"
           "  --test-vex                    wave mode with Commander VEX directly in view (invulnerable)\n"
           "  --test-vex-phase N            starting phase for --test-vex: 1, 2, or 3 (default: 1)\n"
           "  --test-vex-effect NAME        VEX effect for screenshots: landing, laser, mortar, rockets, blackout,\n"
           "                                shield, napalm, jump, bodyguards, buff, or all\n"
           "  --test-last-enemies           wave mode with 3 enemies (1 in view, 2 off-screen) for arrow tests\n"
           "  --test-sniper-distance X      sniper distance in meters (default: 7)\n"
           "  --test-enemy-center N         place enemy N centered in crosshair (0 = juggernaut .. 3 = sniper)\n"
           "  --test-smoke x,y,z            spawn smoke cloud at position (wave mode)\n"
           "  --test-armor X                starting player armor (wave mode, for test images)\n"
           "  --test-killstreaks-ready      sandbox/test wave mode: all 3 killstreak slots ready at start\n"
           "  --warmup SECONDS              warmup duration excluded from frame-time stats (default: 5)\n"
           "Tools:\n"
           "  --create-recording FILE [--ticks N]   generate synthetic bot recording\n"
           "  --compare A.png B.png                 compare two screenshots\n"
           "  --export-sounds DIR                   export synthesized HUD tones as WAV files\n"
           "  --render-icons DIR                    render app icon (assets/milly.svg) in 7 PNG sizes\n"
           "  --check-weapons [ID|all]              verify 3D weapon models (connectivity, Z-fighting, attachments, poses, skins)\n"
           "Overlays & Frame:\n"
           "  --test-image first_run                first-launch onboarding screen\n"
           "  --test-image alt_tab                  window loses focus mid-match: pause menu opens\n"
           "  --test-focus-lost S                   window treated as unfocused after S seconds\n"
           "  --test-image update                   loading screen during self-update\n"
           "Self-updater:\n"
           "  --check-update                        run updater even in test runs\n"
           "  --no-update                           never check for updates\n"
           "  --update-keygen FILE                  generate signing keypair (private: FILE; public: --update-header FILE)\n"
           "  --update-package DIR --update-key FILE --update-build N [--update-version TEXT]\n"
           "                                        create and sign an update package from a game directory\n"
           "  --test-crash                          intentionally crash shortly after startup (crash report test)\n"
           "  --test-freeze                         intentionally freeze shortly after startup (watchdog test)\n"
           "  --diagnostics-url URL                 API URL for anonymous diagnostic reports (default: account API)\n"
           "  --no-diagnostics-upload               do not upload diagnostic reports over the network\n"
           "  --send-diagnostics DIR                send saved reports from DIR and exit\n"
           "Main Menu & Pause:\n"
           "  --main-menu                           start in main menu\n"
           "  --esc-quits                           Esc quits immediately (for legacy input tests)\n"
           "  --test-image NAME                     open menu and save window screenshot:\n"
           "                                        main_menu, play, play_fortress, play_pvp, play_range, pause, quit_prompt, workbench, loadout,\n"
           "                                        progress, progress_weapons, stats, pause_progress,\n"
           "                                        settings, results, coop, lobby, coop_match, coop_online,\n"
           "                                        flyby, loading, icons\n"
           "  --test-flow NAME                      scripted menu flow: sandbox, range, sandbox_quit, workbench_test\n"
           "  --test-image-after S                  seconds after start before saving test image (default: 1.6)\n"
           "  --test-profile-yaw DEG                rotate profile character preview in test image (180 = rear)\n"
           "  --test-font N, --test-accent N        font candidate or accent color (0..2) for this run\n"
           "Co-op Multiplayer:\n"
           "  --coop                                open co-op connection menu\n"
           "  --server HOST [--port N] [--name X]   connect directly to co-op server\n";
}

std::optional<Options> parseOptions(int argc, char** argv, std::string* error) {
    Options o;
    auto fail = [&](const std::string& text) -> std::optional<Options> {
        if (error) *error = text;
        return std::nullopt;
    };

    for (int i = 1; i < argc; ++i) {
        const std::string name = argv[i];
        auto nextValue = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : nullptr; };
        auto needsValue = [&](const char*& dst) {
            dst = nextValue();
            return dst != nullptr;
        };
        const char* v = nullptr;

        if (name == "--help" || name == "-h") {
            o.task = Options::Task::Help;
        } else if (name == "--scene") {
            if (!needsValue(v)) return fail("--scene requires a name.");
            o.scene = v;
        } else if (name == "--seed") {
            if (!needsValue(v)) return fail("--seed requires a number.");
            o.seed = std::strtoull(v, nullptr, 10);
            o.seedSet = true;
        } else if (name == "--config") {
            if (!needsValue(v)) return fail("--config requires a directory.");
            o.valuesDir = v;
        } else if (name == "--settings") {
            if (!needsValue(v)) return fail("--settings requires a file.");
            o.settingsFile = v;
            o.settingsSet = true;
        } else if (name == "--output") {
            if (!needsValue(v)) return fail("--output requires a directory.");
            o.output = v;
        } else if (name == "--fullscreen") {
            o.fullscreen = true;
        } else if (name == "--hidden") {
            o.hidden = true;
        } else if (name == "--window") {
            if (!needsValue(v) || !parseSize(v, &o.windowWidth, &o.windowHeight))
                return fail("--window requires a size like 1600x900.");
            o.windowSet = true;
        } else if (name == "--resolution") {
            if (!needsValue(v) || !parseSize(v, &o.renderWidth, &o.renderHeight))
                return fail("--resolution requires a size like 2560x1440.");
        } else if (name == "--msaa") {
            if (!needsValue(v)) return fail("--msaa requires a number.");
            o.msaa = std::atoi(v);
            o.msaaSet = true;
        } else if (name == "--shadow") {
            if (!needsValue(v)) return fail("--shadow requires a number.");
            o.shadowResolution = std::atoi(v);
            o.shadowSet = true;
        } else if (name == "--graphics") {
            if (!needsValue(v)) return fail("--graphics requires a level (low, medium, high, ultra).");
            const std::string level = v;
            if (level == "low") o.graphicsQuality = 0;
            else if (level == "medium") o.graphicsQuality = 1;
            else if (level == "high") o.graphicsQuality = 2;
            else if (level == "ultra") o.graphicsQuality = 3;
            else return fail("Unknown graphics level: " + level + " (allowed: low, medium, high, ultra).");
        } else if (name == "--mood") {
            if (!needsValue(v)) return fail("--mood requires a name (default, afternoon, overcast, dusk).");
            o.mood = v;
        } else if (name == "--vsync") {
            o.vsync = true;
        } else if (name == "--fps-limit") {
            if (!needsValue(v)) return fail("--fps-limit requires a number.");
            o.fpsLimit = std::atoi(v);
            o.fpsLimitSet = true;
        } else if (name == "--mute") {
            o.mute = true;
        } else if (name == "--volume") {
            if (!needsValue(v)) return fail("--volume requires a number from 0 to 1.");
            o.volume = static_cast<float>(std::atof(v));
        } else if (name == "--main-menu") {
            o.mainMenu = true;
            o.scene = "waves";
        } else if (name == "--esc-quits") {
            o.escQuits = true;
        } else if (name == "--test-image") {
            if (!needsValue(v)) return fail("--test-image requires a name (main_menu, pause, quit_prompt).");
            o.testImage = v;
            static const char* const ERLAUBT[] = {
                "main_menu", "play", "play_fortress", "play_pvp", "play_range", "pause", "quit_prompt", "workbench", "loadout",
                "workbench_switcher", "workbench_modify", "workbench_skins", "progress",
                "settings", "settings_controls", "settings_display", "settings_audio",
                "settings_hud", "settings_conflict", "settings_defaults", "return_menu",
                "results", "results_coop", "coop", "coop_online", "pvp", "pvp_online",
                "pvp_lobby", "pvp_lobby_wait", "pvp_workbench", "pvp_workbench_switcher", "pvp_workbench_modify",
                "lobby", "coop_match", "flyby", "loading", "icons", "stats", "progress_weapons",
                "pause_progress", "first_run", "alt_tab", "update", "account", "account_create", "sandbox",
                "sandbox_waves", "sandbox_enemies", "sandbox_player", "sandbox_overdrive", "sandbox_fortress",
                "main_menu_online", "profile", "profile_banner", "profile_skin", "profile_accessories",
                "profile_accessories_face", "profile_accessories_back"};
            bool bekannt = false;
            for (const char* e : ERLAUBT) bekannt = bekannt || o.testImage == e;
            if (!bekannt) {
                return fail("Unknown test image: " + o.testImage +
                                 " (allowed: main_menu, play, play_fortress, play_pvp, play_range, pause, pause_progress, quit_prompt, workbench, loadout, "
                                 "workbench_switcher, workbench_modify, workbench_skins, progress, progress_weapons, "
                                 "settings[_controls|_display|_audio|_hud|_conflict|_defaults], return_menu, "
                                 "results, results_coop, coop, coop_online, lobby, coop_match, flyby, loading, icons, stats, first_run, alt_tab, "
                                 "update, sandbox, main_menu_online, profile[_banner|_skin|_accessories]).");
            }
            if (o.testImage == "results") o.testResults = true;
            else if (o.testImage == "results_coop") {
                o.testResults = true;
                o.testResultsCoop = true;
            }
            else if (o.testImage == "alt_tab") o.testUnfocusAfter = 0.8;
            else if (o.testImage == "sandbox" || o.testImage == "sandbox_waves" ||
                     o.testImage == "sandbox_enemies" || o.testImage == "sandbox_player" ||
                     o.testImage == "sandbox_overdrive" || o.testImage == "sandbox_fortress") {
                o.sandbox = true;
            }
            else if (o.testImage != "pause" && o.testImage != "pause_progress") o.mainMenu = true;
            o.scene = o.testImage == "sandbox_fortress" ? "fortress" : "waves";
        } else if (name == "--test-flow") {
            if (!needsValue(v)) return fail("--test-flow requires a name (sandbox, range).");
            o.testFlow = v;
            if (o.testFlow != "sandbox" && o.testFlow != "range" && o.testFlow != "sandbox_quit" &&
                o.testFlow != "workbench_test") {
                return fail("Unknown flow: " + o.testFlow + " (allowed: sandbox, range, sandbox_quit, workbench_test).");
            }
            o.mainMenu = true;
            o.scene = "waves";
        } else if (name == "--test-image-after") {
            if (!needsValue(v)) return fail("--test-image-after requires seconds.");
            o.testImageAfter = std::max(0.2, std::atof(v));
        } else if (name == "--test-profile-yaw") {
            if (!needsValue(v)) return fail("--test-profile-yaw requires degrees.");
            o.testProfileYaw = static_cast<float>(std::atof(v));
        } else if (name == "--test-font") {
            if (!needsValue(v)) return fail("--test-font requires a number from 0 to 2.");
            o.testFont = std::atoi(v);
        } else if (name == "--test-accent") {
            if (!needsValue(v)) return fail("--test-accent requires a number from 0 to 2.");
            o.testAccent = std::atoi(v);
        } else if (name == "--coop") {
            o.coop = true;
            o.scene = "waves";
        } else if (name == "--server") {
            if (!needsValue(v)) return fail("--server requires an IP or host.");
            o.coop = true;
            o.scene = "waves";
            o.coopServer = v;
        } else if (name == "--port") {
            if (!needsValue(v)) return fail("--port requires a number.");
            o.coopPort = std::atoi(v);
        } else if (name == "--name") {
            if (!needsValue(v)) return fail("--name requires a player name.");
            o.coopName = v;
        } else if (name == "--fast") {
            o.fast = true;
        } else if (name == "--record") {
            o.record = true;
        } else if (name == "--replay") {
            if (!needsValue(v)) return fail("--replay requires a file.");
            o.playback = v;
        } else if (name == "--screenshot-tick") {
            if (!needsValue(v)) return fail("--screenshot-tick requires a number.");
            o.screenshotTick = std::atoll(v);
        } else if (name == "--end-tick") {
            if (!needsValue(v)) return fail("--end-tick requires a number.");
            o.endTick = std::atoll(v);
        } else if (name == "--duration") {
            if (!needsValue(v)) return fail("--duration requires a number.");
            o.duration = std::atof(v);
        } else if (name == "--benchmark") {
            o.benchmark = true;
        } else if (name == "--test-menu") {
            o.testMenu = true;
        } else if (name == "--test-workbench") {
            o.testWorkbench = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testSlot = argv[++i];
        } else if (name == "--test-workbench-slot") {
            if (!needsValue(v)) return fail("--test-workbench-slot requires a slot name (e.g. optic, muzzle, cosmetic, charm).");
            o.testSlot = v;
        } else if (name == "--test-workbench-slot-pos") {
            if (!needsValue(v)) return fail("--test-workbench-slot-pos requires 0/primary, 1/secondary, or 2/special.");
            const std::string p = v;
            if (p == "0" || p == "primary") o.testWorkbenchSlot = 0;
            else if (p == "1" || p == "secondary" || p == "pistol") o.testWorkbenchSlot = 1;
            else if (p == "2" || p == "special") o.testWorkbenchSlot = 2;
            else return fail("Unknown workbench slot pos: " + p + " (allowed: primary, secondary, special).");
        } else if (name == "--test-workbench-regions") {
            o.testWorkbenchCoords = true;
        } else if (name == "--test-workbench-loadout") {
            o.testWorkbenchLoadout = true;
        } else if (name == "--test-workbench-details") {
            o.testWorkbenchDetails = true;
        } else if (name == "--test-workbench-ui-off") {
            o.testWorkbenchUiOff = true;
        } else if (name == "--test-killstreak-select") {
            if (!needsValue(v)) return fail("--test-killstreak-select requires slot 1, 2, or 3.");
            const int p = std::atoi(v);
            if (p < 1 || p > 3) return fail("--test-killstreak-select: slot 1, 2, or 3.");
            o.testGearSelect = 6 + p - 1; // GEAR_KILLSTREAK in client/menu.h
        } else if (name == "--test-gear-select") {
            if (!needsValue(v)) return fail("--test-gear-select requires slot 1 to 9 (equipment 1-3, perks 4-6, killstreaks 7-9).");
            const int p = std::atoi(v);
            if (p < 1 || p > 9) return fail("--test-gear-select: slot 1 to 9.");
            o.testGearSelect = p - 1;
        } else if (name == "--test-workbench-preview") {
            if (!needsValue(v)) return fail("--test-workbench-preview requires an attachment ID (or - for empty).");
            o.testWorkbenchPreview = v;
        } else if (name == "--test-workbench-random") {
            o.testWorkbenchRandom = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testWorkbenchRandomSeed = std::strtoull(argv[++i], nullptr, 10);
        } else if (name == "--test-results") {
            o.testResults = true;
        } else if (name == "--test-results-coop") {
            o.testResults = true;
            o.testResultsCoop = true;
        } else if (name == "--test-wave-risk") {
            o.testWaveRisk = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testWaveRisk = std::max(1, std::atoi(argv[++i]));
        } else if (name == "--test-overdrive") {
            if (!needsValue(v)) return fail("--test-overdrive requires vote, banner, or evac.");
            o.testOverdrive = v;
        } else if (name == "--test-blackout") {
            o.testBlackout = true;
        } else if (name == "--test-mortar-target") {
            o.testMortarTarget = true;
        } else if (name == "--test-killstreaks-ready") {
            o.testKillstreaksReady = true;
        } else if (name == "--test-popup") {
            o.testToast = true;
        } else if (name == "--test-hud-busy") {
            o.testHudBusy = true;
        } else if (name == "--test-streak") {
            if (!needsValue(v)) return fail("--test-streak requires an integer >= 2.");
            errno = 0;
            char* endPtr = nullptr;
            const long n = std::strtol(v, &endPtr, 10);
            if (errno != 0 || !endPtr || endPtr == v || *endPtr != '\0' || n < 2 ||
                n > std::numeric_limits<int>::max()) {
                return fail("Invalid --test-streak value: " + std::string(v) + " (expected integer >= 2).");
            }
            o.testStreak = static_cast<int>(n);
        } else if (name == "--test-streak-age") {
            if (!needsValue(v)) return fail("--test-streak-age requires seconds >= 0.");
            errno = 0;
            char* endPtr = nullptr;
            const float t = std::strtof(v, &endPtr);
            if (errno != 0 || !endPtr || endPtr == v || *endPtr != '\0' || !std::isfinite(t) || t < 0.0f) {
                return fail("Invalid --test-streak-age value: " + std::string(v) + " (expected seconds >= 0).");
            }
            o.testStreakAge = t;
        } else if (name == "--test-streak-record") {
            o.testStreakRecord = true;
        } else if (name == "--test-streak-clutch") {
            o.testStreakClutch = true;
        } else if (name == "--test-streak-hitmarker") {
            o.testStreakHitmarker = true;
        } else if (name == "--save") {
            if (!needsValue(v)) return fail("--save requires a file.");
            o.progressFile = v;
            o.progressSet = true;
        } else if (name == "--sandbox") {
            o.sandbox = true;
        } else if (name == "--today") {
            int jahr = 0, monat = 0, tag = 0;
            if (!needsValue(v) || std::sscanf(v, "%d-%d-%d", &jahr, &monat, &tag) != 3 || monat < 1 || monat > 12 ||
                tag < 1 || tag > 31) {
                return fail("--today requires a date like 2026-11-21.");
            }
            o.todayDay = dayNumber(jahr, monat, tag);
        } else if (name == "--test-workbench-weapon") {
            if (!needsValue(v)) return fail("--test-workbench-weapon requires a weapon ID.");
            o.testWorkbenchWeapon = v;
        } else if (name == "--test-no-hud") {
            o.testNoHud = true;
        } else if (name == "--test-no-effects") {
            o.testNoEffects = true;
        } else if (name == "--test-shapes") {
            o.testShapes = true;
        } else if (name == "--test-weapon-shape") {
            if (!needsValue(v)) return fail("--test-weapon-shape requires 1 (with weapon) or 2 (without weapon).");
            o.testWeaponShape = std::atoi(v);
        } else if (name == "--test-weapon-bench") {
            o.testWeaponBench = true;
        } else if (name == "--check-weapons") {
            o.task = Options::Task::CheckWeapons;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                o.checkWeaponsFilter = argv[++i];
            }
        } else if (name == "--test-many-weapons") {
            o.testManyWeapons = true;
        } else if (name == "--test-scoreboard") {
            o.testScoreboard = true;
        } else if (name == "--test-sound-preview") {
            o.testSoundTest = true;
        } else if (name == "--test-reverb") {
            if (!needsValue(v)) return fail("--test-reverb requires a number from 0 to 1.");
            o.testReverb = static_cast<float>(std::atof(v));
        } else if (name == "--test-enemies") {
            o.testEnemies = true;
        } else if (name == "--test-enemies-new") {
            o.testEnemiesNew = true;
        } else if (name == "--test-bosses") {
            o.testBosses = true;
        } else if (name == "--test-k9") {
            o.testK9 = true;
        } else if (name == "--test-boss-effect") {
            if (!needsValue(v)) return fail("--test-boss-effect requires emp, stunned, sentry, or all.");
            o.testBossEffect = v;
            if (o.testBossEffect != "emp" && o.testBossEffect != "stunned" && o.testBossEffect != "sentry" &&
                o.testBossEffect != "all") {
                return fail("Unknown boss effect: " + o.testBossEffect + " (allowed: emp, stunned, sentry, all).");
            }
        } else if (name == "--test-vex") {
            o.testVex = true;
        } else if (name == "--test-vex-phase") {
            if (!needsValue(v)) return fail("--test-vex-phase requires 1, 2, or 3.");
            char* endePtr = nullptr;
            const long p = std::strtol(v, &endePtr, 10);
            if (!endePtr || *endePtr != '\0' || p < 1 || p > 3) {
                return fail("Invalid VEX phase: " + std::string(v) + " (allowed: 1, 2, 3).");
            }
            o.testVexPhase = static_cast<int>(p);
        } else if (name == "--test-vex-effect") {
            if (!needsValue(v)) {
                return fail("--test-vex-effect requires landing, laser, mortar, rockets, blackout, shield, "
                                 "napalm, jump, bodyguards, buff, or all.");
            }
            o.testVexEffect = v;
            static const char* const ERLAUBT_VEX[] = {
                "landing", "laser", "mortar", "rockets", "blackout",
                "shield", "napalm", "jump", "bodyguards", "buff", "all"};
            bool erlaubt = false;
            for (const char* e : ERLAUBT_VEX) erlaubt = erlaubt || o.testVexEffect == e;
            if (!erlaubt) {
                return fail("Unknown VEX effect: " + o.testVexEffect +
                                 " (allowed: landing, laser, mortar, rockets, blackout, shield, napalm, jump, "
                                 "bodyguards, buff, all).");
            }
        } else if (name == "--test-last-enemies") {
            o.testLastEnemies = true;
        } else if (name == "--test-sniper-distance") {
            if (!needsValue(v)) return fail("--test-sniper-distance requires a distance in meters.");
            o.testSniperDist = static_cast<float>(std::atof(v));
        } else if (name == "--test-enemy-center") {
            if (!needsValue(v)) return fail("--test-enemy-center requires a number from 0 to 3.");
            o.testEnemyCenter = std::atoi(v);
        } else if (name == "--test-armor") {
            if (!needsValue(v)) return fail("--test-armor requires a number.");
            o.testArmor = static_cast<float>(std::atof(v));
        } else if (name == "--test-smoke") {
            if (!needsValue(v) || std::sscanf(v, "%f,%f,%f", &o.testSmoke[0], &o.testSmoke[1], &o.testSmoke[2]) != 3) {
                return fail("--test-smoke requires x,y,z.");
            }
            o.testSmokeSet = true;
        } else if (name == "--test-buttons") {
            if (!needsValue(v)) return fail("--test-buttons requires a number.");
            o.testKeys = static_cast<std::uint32_t>(std::strtoul(v, nullptr, 10));
        } else if (name == "--test-buttons-after") {
            if (!needsValue(v)) return fail("--test-buttons-after requires a number.");
            o.testKeysAfter = static_cast<std::uint32_t>(std::strtoul(v, nullptr, 10));
        } else if (name == "--test-key-code") {
            if (!needsValue(v)) return fail("--test-key-code requires a number.");
            o.testPressedCode = std::atoi(v);
        } else if (name == "--test-look") {
            if (!needsValue(v) || std::sscanf(v, "%f,%f", &o.testLookYaw, &o.testLookPitch) != 2)
                return fail("--test-look requires two numbers: yaw,pitch (degrees).");
            o.testLook = true;
        } else if (name == "--test-pos") {
            if (!needsValue(v) || std::sscanf(v, "%f,%f,%f", &o.testPos[0], &o.testPos[1], &o.testPos[2]) != 3)
                return fail("--test-pos requires three numbers: x,y,z.");
            o.testPosSet = true;
        } else if (name == "--build") {
            if (!needsValue(v)) return fail("--build requires a loadout string or -.");
            o.build = v;
            o.buildSet = true;
        } else if (name == "--builds") {
            if (!needsValue(v)) return fail("--builds requires a file.");
            o.buildsFile = v;
            o.buildsSet = true;
        } else if (name == "--test-camera") {
            if (!needsValue(v) || std::sscanf(v, "%f,%f,%f,%f,%f", &o.testCameraPos[0], &o.testCameraPos[1],
                                               &o.testCameraPos[2], &o.testCameraYaw, &o.testCameraPitch) != 5)
                return fail("--test-camera requires five numbers: x,y,z,yaw,pitch (degrees).");
            o.testCamera = true;
        } else if (name == "--warmup") {
            if (!needsValue(v)) return fail("--warmup requires a number.");
            o.warmup = std::atof(v);
        } else if (name == "--create-recording") {
            if (!needsValue(v)) return fail("--create-recording requires a file.");
            o.task = Options::Task::GenerateRecording;
            o.recordingFile = v;
        } else if (name == "--ticks") {
            if (!needsValue(v)) return fail("--ticks requires a number.");
            o.recordingTicks = std::atoi(v);
        } else if (name == "--compare") {
            const char* a = nextValue();
            const char* b = nextValue();
            if (!a || !b) return fail("--compare requires two image files.");
            o.task = Options::Task::CompareImages;
            o.imageA = a;
            o.imageB = b;
        } else if (name == "--export-sounds") {
            if (!needsValue(v)) return fail("--export-sounds requires a directory.");
            o.task = Options::Task::WriteSounds;
            o.soundDir = v;
        } else if (name == "--render-icons") {
            if (!needsValue(v)) return fail("--render-icons requires a directory.");
            o.task = Options::Task::IconImages;
            o.soundDir = v;
        } else if (name == "--test-focus-lost") {
            if (!needsValue(v)) return fail("--test-focus-lost requires seconds.");
            o.testUnfocusAfter = std::atof(v);
        } else if (name == "--check-update") {
            o.checkUpdate = true;
        } else if (name == "--no-update") {
            o.noUpdate = true;
        } else if (name == "--after-update") {
            o.afterUpdate = true;
        } else if (name == "--wait-pid") {
            if (!needsValue(v)) return fail("--wait-pid requires a process ID.");
            o.waitPid = static_cast<std::uint32_t>(std::strtoul(v, nullptr, 10));
        } else if (name == "--update-keygen") {
            if (!needsValue(v)) return fail("--update-keygen requires a file.");
            o.task = Options::Task::UpdateKey;
            o.updateKey = v;
        } else if (name == "--update-header") {
            if (!needsValue(v)) return fail("--update-header requires a file.");
            o.updateHeader = v;
        } else if (name == "--update-package") {
            if (!needsValue(v)) return fail("--update-package requires a directory.");
            o.task = Options::Task::UpdatePackage;
            o.updateDir = v;
        } else if (name == "--update-key") {
            if (!needsValue(v)) return fail("--update-key requires a file.");
            o.updateKey = v;
        } else if (name == "--update-build") {
            if (!needsValue(v)) return fail("--update-build requires a number.");
            o.updateRevision = std::strtoull(v, nullptr, 10);
        } else if (name == "--update-version") {
            if (!needsValue(v)) return fail("--update-version requires a string.");
            o.updateVersion = v;
        } else if (name == "--lang") {
            if (!needsValue(v)) return fail("--lang requires a language code or file.");
            o.languageFile = (std::string(v) == "de" || std::string(v) == "en") ? "assets/lang/" + std::string(v) + ".toml" : std::string(v);
        } else if (name == "--test-crash") {
            o.testCrash = true;
        } else if (name == "--test-freeze") {
            o.testFreeze = true;
        } else if (name == "--send-diagnostics") {
            if (!needsValue(v)) return fail("--send-diagnostics requires a directory.");
            o.task = Options::Task::SendDiagnostics;
            o.diagnosticsDir = v;
        } else if (name == "--diagnostics-url") {
            if (!needsValue(v)) return fail("--diagnostics-url requires a URL.");
            o.diagnosticsUrl = v;
        } else if (name == "--no-diagnostics-upload") {
            o.noDiagnosticsUpload = true;
        } else {
            return fail("Unknown option: " + name);
        }
    }

    if (o.msaa < 1) o.msaa = 1;
    if (o.shadowResolution < 256) o.shadowResolution = 256;
    return o;
}

} // namespace milly
