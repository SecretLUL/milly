#include "client/options.h"

#include "core/progress.h"

#include <cstdio>
#include <cstdlib>

namespace milly {

namespace {

bool leseGroesse(const std::string& text, int* breite, int* hoehe) {
    int b = 0, h = 0;
    if (std::sscanf(text.c_str(), "%dx%d", &b, &h) != 2 || b <= 0 || h <= 0) return false;
    *breite = b;
    *hoehe = h;
    return true;
}

} // namespace

const char* hilfeText() {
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
           "  --test-workbench-preview T    simulate hover preview for attachment T in selected slot\n"
           "  --test-workbench-random [S]   apply random build (seed S) when opening workbench\n"
           "  --test-weapon-bench           render 7 inspection views + bench_meta.json (for tools/weapon_check.py)\n"
           "  --test-popup                  show sample popups (level up, challenge...) at start\n"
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
           "                                        main_menu, play, pause, quit_prompt, workbench, loadout,\n"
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

std::optional<Optionen> leseOptionen(int argc, char** argv, std::string* fehler) {
    Optionen o;
    auto scheitere = [&](const std::string& text) -> std::optional<Optionen> {
        if (fehler) *fehler = text;
        return std::nullopt;
    };

    for (int i = 1; i < argc; ++i) {
        const std::string name = argv[i];
        auto wert = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : nullptr; };
        auto brauchtWert = [&](const char*& ziel) {
            ziel = wert();
            return ziel != nullptr;
        };
        const char* w = nullptr;

        if (name == "--help" || name == "-h") {
            o.aufgabe = Optionen::Aufgabe::Hilfe;
        } else if (name == "--scene") {
            if (!brauchtWert(w)) return scheitere("--scene requires a name.");
            o.szene = w;
        } else if (name == "--seed") {
            if (!brauchtWert(w)) return scheitere("--seed requires a number.");
            o.saat = std::strtoull(w, nullptr, 10);
            o.saatGesetzt = true;
        } else if (name == "--config") {
            if (!brauchtWert(w)) return scheitere("--config requires a directory.");
            o.werteOrdner = w;
        } else if (name == "--settings") {
            if (!brauchtWert(w)) return scheitere("--settings requires a file.");
            o.einstellungsDatei = w;
            o.einstellungenGesetzt = true;
        } else if (name == "--output") {
            if (!brauchtWert(w)) return scheitere("--output requires a directory.");
            o.ausgabe = w;
        } else if (name == "--fullscreen") {
            o.vollbild = true;
        } else if (name == "--hidden") {
            o.versteckt = true;
        } else if (name == "--window") {
            if (!brauchtWert(w) || !leseGroesse(w, &o.fensterBreite, &o.fensterHoehe))
                return scheitere("--window requires a size like 1600x900.");
            o.fensterGesetzt = true;
        } else if (name == "--resolution") {
            if (!brauchtWert(w) || !leseGroesse(w, &o.bildBreite, &o.bildHoehe))
                return scheitere("--resolution requires a size like 2560x1440.");
        } else if (name == "--msaa") {
            if (!brauchtWert(w)) return scheitere("--msaa requires a number.");
            o.kantenglaettung = std::atoi(w);
            o.kantenglaettungGesetzt = true;
        } else if (name == "--shadow") {
            if (!brauchtWert(w)) return scheitere("--shadow requires a number.");
            o.schattenAufloesung = std::atoi(w);
            o.schattenGesetzt = true;
        } else if (name == "--graphics") {
            if (!brauchtWert(w)) return scheitere("--graphics requires a level (low, medium, high, ultra).");
            const std::string stufe = w;
            if (stufe == "low") o.grafikStufe = 0;
            else if (stufe == "medium") o.grafikStufe = 1;
            else if (stufe == "high") o.grafikStufe = 2;
            else if (stufe == "ultra") o.grafikStufe = 3;
            else return scheitere("Unknown graphics level: " + stufe + " (allowed: low, medium, high, ultra).");
        } else if (name == "--mood") {
            if (!brauchtWert(w)) return scheitere("--mood requires a name (default, afternoon, overcast, dusk).");
            o.stimmung = w;
        } else if (name == "--vsync") {
            o.vsync = true;
        } else if (name == "--fps-limit") {
            if (!brauchtWert(w)) return scheitere("--fps-limit requires a number.");
            o.fpsLimit = std::atoi(w);
            o.fpsLimitGesetzt = true;
        } else if (name == "--mute") {
            o.stumm = true;
        } else if (name == "--volume") {
            if (!brauchtWert(w)) return scheitere("--volume requires a number from 0 to 1.");
            o.lautstaerke = static_cast<float>(std::atof(w));
        } else if (name == "--main-menu") {
            o.hauptmenue = true;
            o.szene = "waves";
        } else if (name == "--esc-quits") {
            o.escBeendet = true;
        } else if (name == "--test-image") {
            if (!brauchtWert(w)) return scheitere("--test-image requires a name (main_menu, pause, quit_prompt).");
            o.testBild = w;
            static const char* const ERLAUBT[] = {
                "main_menu", "play", "pause", "quit_prompt", "workbench", "loadout",
                "workbench_switcher", "workbench_modify", "workbench_skins", "progress",
                "settings", "settings_controls", "settings_display", "settings_audio",
                "settings_hud", "settings_conflict", "settings_defaults", "return_menu",
                "results", "results_coop", "coop", "coop_online", "lobby", "coop_match", "flyby", "loading", "icons", "stats", "progress_weapons",
                "pause_progress", "first_run", "alt_tab", "update", "account", "account_create", "sandbox",
                "main_menu_online", "profile", "profile_banner", "profile_skin", "profile_accessories"};
            bool bekannt = false;
            for (const char* e : ERLAUBT) bekannt = bekannt || o.testBild == e;
            if (!bekannt) {
                return scheitere("Unknown test image: " + o.testBild +
                                 " (allowed: main_menu, play, pause, pause_progress, quit_prompt, workbench, loadout, "
                                 "workbench_switcher, workbench_modify, workbench_skins, progress, progress_weapons, "
                                 "settings[_controls|_display|_audio|_hud|_conflict|_defaults], return_menu, "
                                 "results, results_coop, coop, coop_online, lobby, coop_match, flyby, loading, icons, stats, first_run, alt_tab, "
                                 "update, sandbox, main_menu_online, profile[_banner|_skin|_accessories]).");
            }
            if (o.testBild == "results") o.testAuswertung = true;
            else if (o.testBild == "results_coop") {
                o.testAuswertung = true;
                o.testAuswertungKoop = true;
            }
            else if (o.testBild == "alt_tab") o.testFokusWeg = 0.8;
            else if (o.testBild == "sandbox") o.sandkasten = true;
            else if (o.testBild != "pause" && o.testBild != "pause_progress") o.hauptmenue = true;
            o.szene = "waves";
        } else if (name == "--test-flow") {
            if (!brauchtWert(w)) return scheitere("--test-flow requires a name (sandbox, range).");
            o.testAblauf = w;
            if (o.testAblauf != "sandbox" && o.testAblauf != "range" && o.testAblauf != "sandbox_quit" &&
                o.testAblauf != "workbench_test") {
                return scheitere("Unknown flow: " + o.testAblauf + " (allowed: sandbox, range, sandbox_quit, workbench_test).");
            }
            o.hauptmenue = true;
            o.szene = "waves";
        } else if (name == "--test-image-after") {
            if (!brauchtWert(w)) return scheitere("--test-image-after requires seconds.");
            o.testBildNach = std::max(0.2, std::atof(w));
        } else if (name == "--test-profile-yaw") {
            if (!brauchtWert(w)) return scheitere("--test-profile-yaw requires degrees.");
            o.testProfilDrehung = static_cast<float>(std::atof(w));
        } else if (name == "--test-font") {
            if (!brauchtWert(w)) return scheitere("--test-font requires a number from 0 to 2.");
            o.testSchrift = std::atoi(w);
        } else if (name == "--test-accent") {
            if (!brauchtWert(w)) return scheitere("--test-accent requires a number from 0 to 2.");
            o.testAkzent = std::atoi(w);
        } else if (name == "--coop") {
            o.koop = true;
            o.szene = "waves";
        } else if (name == "--server") {
            if (!brauchtWert(w)) return scheitere("--server requires an IP or host.");
            o.koop = true;
            o.szene = "waves";
            o.koopServer = w;
        } else if (name == "--port") {
            if (!brauchtWert(w)) return scheitere("--port requires a number.");
            o.koopPort = std::atoi(w);
        } else if (name == "--name") {
            if (!brauchtWert(w)) return scheitere("--name requires a player name.");
            o.koopName = w;
        } else if (name == "--fast") {
            o.schnell = true;
        } else if (name == "--record") {
            o.aufnehmen = true;
        } else if (name == "--replay") {
            if (!brauchtWert(w)) return scheitere("--replay requires a file.");
            o.abspielen = w;
        } else if (name == "--screenshot-tick") {
            if (!brauchtWert(w)) return scheitere("--screenshot-tick requires a number.");
            o.screenshotTakt = std::atoll(w);
        } else if (name == "--end-tick") {
            if (!brauchtWert(w)) return scheitere("--end-tick requires a number.");
            o.endeTakt = std::atoll(w);
        } else if (name == "--duration") {
            if (!brauchtWert(w)) return scheitere("--duration requires a number.");
            o.dauer = std::atof(w);
        } else if (name == "--benchmark") {
            o.messen = true;
        } else if (name == "--test-menu") {
            o.testMenue = true;
        } else if (name == "--test-workbench") {
            o.testWerkbank = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testSlot = argv[++i];
        } else if (name == "--test-workbench-slot") {
            if (!brauchtWert(w)) return scheitere("--test-workbench-slot requires a slot name (e.g. optic, muzzle, cosmetic, charm).");
            o.testSlot = w;
        } else if (name == "--test-workbench-slot-pos") {
            if (!brauchtWert(w)) return scheitere("--test-workbench-slot-pos requires 0/primary, 1/secondary, or 2/special.");
            const std::string p = w;
            if (p == "0" || p == "primary") o.testWerkbankPlatz = 0;
            else if (p == "1" || p == "secondary" || p == "pistol") o.testWerkbankPlatz = 1;
            else if (p == "2" || p == "special") o.testWerkbankPlatz = 2;
            else return scheitere("Unknown workbench slot pos: " + p + " (allowed: primary, secondary, special).");
        } else if (name == "--test-workbench-regions") {
            o.testWerkbankOrte = true;
        } else if (name == "--test-workbench-loadout") {
            o.testWerkbankLoadout = true;
        } else if (name == "--test-workbench-details") {
            o.testWerkbankPraxis = true;
        } else if (name == "--test-workbench-ui-off") {
            o.testWerkbankUiAus = true;
        } else if (name == "--test-killstreak-select") {
            if (!brauchtWert(w)) return scheitere("--test-killstreak-select requires slot 1, 2, or 3.");
            const int p = std::atoi(w);
            if (p < 1 || p > 3) return scheitere("--test-killstreak-select: slot 1, 2, or 3.");
            o.testKillserienAuswahl = p - 1;
        } else if (name == "--test-workbench-preview") {
            if (!brauchtWert(w)) return scheitere("--test-workbench-preview requires an attachment ID (or - for empty).");
            o.testWerkbankVorschau = w;
        } else if (name == "--test-workbench-random") {
            o.testWerkbankZufall = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testWerkbankZufallSaat = std::strtoull(argv[++i], nullptr, 10);
        } else if (name == "--test-results") {
            o.testAuswertung = true;
        } else if (name == "--test-results-coop") {
            o.testAuswertung = true;
            o.testAuswertungKoop = true;
        } else if (name == "--test-wave-risk") {
            o.testWellenRisiko = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testWellenRisiko = std::max(1, std::atoi(argv[++i]));
        } else if (name == "--test-blackout") {
            o.testStromausfall = true;
        } else if (name == "--test-mortar-target") {
            o.testMoerserZiel = true;
        } else if (name == "--test-popup") {
            o.testEinblendung = true;
        } else if (name == "--save") {
            if (!brauchtWert(w)) return scheitere("--save requires a file.");
            o.fortschrittDatei = w;
            o.fortschrittGesetzt = true;
        } else if (name == "--sandbox") {
            o.sandkasten = true;
        } else if (name == "--today") {
            int jahr = 0, monat = 0, tag = 0;
            if (!brauchtWert(w) || std::sscanf(w, "%d-%d-%d", &jahr, &monat, &tag) != 3 || monat < 1 || monat > 12 ||
                tag < 1 || tag > 31) {
                return scheitere("--today requires a date like 2026-11-21.");
            }
            o.heuteTag = tagNummer(jahr, monat, tag);
        } else if (name == "--test-workbench-weapon") {
            if (!brauchtWert(w)) return scheitere("--test-workbench-weapon requires a weapon ID.");
            o.testWerkbankWaffe = w;
        } else if (name == "--test-no-hud") {
            o.testOhneAnzeige = true;
        } else if (name == "--test-no-effects") {
            o.testOhneEffekte = true;
        } else if (name == "--test-shapes") {
            o.testFormen = true;
        } else if (name == "--test-weapon-shape") {
            if (!brauchtWert(w)) return scheitere("--test-weapon-shape requires 1 (with weapon) or 2 (without weapon).");
            o.testWaffenform = std::atoi(w);
        } else if (name == "--test-weapon-bench") {
            o.testWaffePruefbank = true;
        } else if (name == "--check-weapons") {
            o.aufgabe = Optionen::Aufgabe::PruefeWaffen;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                o.pruefeWaffenFilter = argv[++i];
            }
        } else if (name == "--test-many-weapons") {
            o.testVieleWaffen = true;
        } else if (name == "--test-scoreboard") {
            o.testScoreboard = true;
        } else if (name == "--test-sound-preview") {
            o.testKlangprobe = true;
        } else if (name == "--test-reverb") {
            if (!brauchtWert(w)) return scheitere("--test-reverb requires a number from 0 to 1.");
            o.testHall = static_cast<float>(std::atof(w));
        } else if (name == "--test-enemies") {
            o.testGegner = true;
        } else if (name == "--test-enemies-new") {
            o.testGegnerNeu = true;
        } else if (name == "--test-bosses") {
            o.testBosse = true;
        } else if (name == "--test-boss-effect") {
            if (!brauchtWert(w)) return scheitere("--test-boss-effect requires emp, stunned, sentry, or all.");
            o.testBossEffekt = w;
            if (o.testBossEffekt != "emp" && o.testBossEffekt != "stunned" && o.testBossEffekt != "sentry" &&
                o.testBossEffekt != "all") {
                return scheitere("Unknown boss effect: " + o.testBossEffekt + " (allowed: emp, stunned, sentry, all).");
            }
        } else if (name == "--test-vex") {
            o.testVex = true;
        } else if (name == "--test-vex-phase") {
            if (!brauchtWert(w)) return scheitere("--test-vex-phase requires 1, 2, or 3.");
            char* endePtr = nullptr;
            const long p = std::strtol(w, &endePtr, 10);
            if (!endePtr || *endePtr != '\0' || p < 1 || p > 3) {
                return scheitere("Invalid VEX phase: " + std::string(w) + " (allowed: 1, 2, 3).");
            }
            o.testVexPhase = static_cast<int>(p);
        } else if (name == "--test-vex-effect") {
            if (!brauchtWert(w)) {
                return scheitere("--test-vex-effect requires landing, laser, mortar, rockets, blackout, shield, "
                                 "napalm, jump, bodyguards, buff, or all.");
            }
            o.testVexEffekt = w;
            static const char* const ERLAUBT_VEX[] = {
                "landing", "laser", "mortar", "rockets", "blackout",
                "shield", "napalm", "jump", "bodyguards", "buff", "all"};
            bool erlaubt = false;
            for (const char* e : ERLAUBT_VEX) erlaubt = erlaubt || o.testVexEffekt == e;
            if (!erlaubt) {
                return scheitere("Unknown VEX effect: " + o.testVexEffekt +
                                 " (allowed: landing, laser, mortar, rockets, blackout, shield, napalm, jump, "
                                 "bodyguards, buff, all).");
            }
        } else if (name == "--test-last-enemies") {
            o.testLetzteGegner = true;
        } else if (name == "--test-sniper-distance") {
            if (!brauchtWert(w)) return scheitere("--test-sniper-distance requires a distance in meters.");
            o.testSniperAbstand = static_cast<float>(std::atof(w));
        } else if (name == "--test-enemy-center") {
            if (!brauchtWert(w)) return scheitere("--test-enemy-center requires a number from 0 to 3.");
            o.testGegnerMitte = std::atoi(w);
        } else if (name == "--test-armor") {
            if (!brauchtWert(w)) return scheitere("--test-armor requires a number.");
            o.testPanzerung = static_cast<float>(std::atof(w));
        } else if (name == "--test-smoke") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f,%f", &o.testRauch[0], &o.testRauch[1], &o.testRauch[2]) != 3) {
                return scheitere("--test-smoke requires x,y,z.");
            }
            o.testRauchGesetzt = true;
        } else if (name == "--test-buttons") {
            if (!brauchtWert(w)) return scheitere("--test-buttons requires a number.");
            o.testTasten = static_cast<std::uint32_t>(std::strtoul(w, nullptr, 10));
        } else if (name == "--test-buttons-after") {
            if (!brauchtWert(w)) return scheitere("--test-buttons-after requires a number.");
            o.testTastenDanach = static_cast<std::uint32_t>(std::strtoul(w, nullptr, 10));
        } else if (name == "--test-key-code") {
            if (!brauchtWert(w)) return scheitere("--test-key-code requires a number.");
            o.testGedruecktCode = std::atoi(w);
        } else if (name == "--test-look") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f", &o.testBlickGier, &o.testBlickNeigung) != 2)
                return scheitere("--test-look requires two numbers: yaw,pitch (degrees).");
            o.testBlick = true;
        } else if (name == "--test-pos") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f,%f", &o.testOrt[0], &o.testOrt[1], &o.testOrt[2]) != 3)
                return scheitere("--test-pos requires three numbers: x,y,z.");
            o.testOrtGesetzt = true;
        } else if (name == "--build") {
            if (!brauchtWert(w)) return scheitere("--build requires a loadout string or -.");
            o.bau = w;
            o.bauGesetzt = true;
        } else if (name == "--builds") {
            if (!brauchtWert(w)) return scheitere("--builds requires a file.");
            o.bautenDatei = w;
            o.bautenGesetzt = true;
        } else if (name == "--test-camera") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f,%f,%f,%f", &o.testKameraOrt[0], &o.testKameraOrt[1],
                                               &o.testKameraOrt[2], &o.testKameraGier, &o.testKameraNeigung) != 5)
                return scheitere("--test-camera requires five numbers: x,y,z,yaw,pitch (degrees).");
            o.testKamera = true;
        } else if (name == "--warmup") {
            if (!brauchtWert(w)) return scheitere("--warmup requires a number.");
            o.aufwaermen = std::atof(w);
        } else if (name == "--create-recording") {
            if (!brauchtWert(w)) return scheitere("--create-recording requires a file.");
            o.aufgabe = Optionen::Aufgabe::ErzeugeAufnahme;
            o.aufnahmeDatei = w;
        } else if (name == "--ticks") {
            if (!brauchtWert(w)) return scheitere("--ticks requires a number.");
            o.aufnahmeTakte = std::atoi(w);
        } else if (name == "--compare") {
            const char* a = wert();
            const char* b = wert();
            if (!a || !b) return scheitere("--compare requires two image files.");
            o.aufgabe = Optionen::Aufgabe::VergleicheBilder;
            o.bildA = a;
            o.bildB = b;
        } else if (name == "--export-sounds") {
            if (!brauchtWert(w)) return scheitere("--export-sounds requires a directory.");
            o.aufgabe = Optionen::Aufgabe::KlaengeSchreiben;
            o.klangOrdner = w;
        } else if (name == "--render-icons") {
            if (!brauchtWert(w)) return scheitere("--render-icons requires a directory.");
            o.aufgabe = Optionen::Aufgabe::SymbolBilder;
            o.klangOrdner = w;
        } else if (name == "--test-focus-lost") {
            if (!brauchtWert(w)) return scheitere("--test-focus-lost requires seconds.");
            o.testFokusWeg = std::atof(w);
        } else if (name == "--check-update") {
            o.updatePruefen = true;
        } else if (name == "--no-update") {
            o.keinUpdate = true;
        } else if (name == "--after-update") {
            o.nachUpdate = true;
        } else if (name == "--wait-pid") {
            if (!brauchtWert(w)) return scheitere("--wait-pid requires a process ID.");
            o.wartePid = static_cast<std::uint32_t>(std::strtoul(w, nullptr, 10));
        } else if (name == "--update-keygen") {
            if (!brauchtWert(w)) return scheitere("--update-keygen requires a file.");
            o.aufgabe = Optionen::Aufgabe::UpdateSchluessel;
            o.updateSchluessel = w;
        } else if (name == "--update-header") {
            if (!brauchtWert(w)) return scheitere("--update-header requires a file.");
            o.updateKopf = w;
        } else if (name == "--update-package") {
            if (!brauchtWert(w)) return scheitere("--update-package requires a directory.");
            o.aufgabe = Optionen::Aufgabe::UpdatePaket;
            o.updateOrdner = w;
        } else if (name == "--update-key") {
            if (!brauchtWert(w)) return scheitere("--update-key requires a file.");
            o.updateSchluessel = w;
        } else if (name == "--update-build") {
            if (!brauchtWert(w)) return scheitere("--update-build requires a number.");
            o.updateStand = std::strtoull(w, nullptr, 10);
        } else if (name == "--update-version") {
            if (!brauchtWert(w)) return scheitere("--update-version requires a string.");
            o.updateVersion = w;
        } else if (name == "--lang") {
            if (!brauchtWert(w)) return scheitere("--lang requires a language code or file.");
            o.spracheDatei = (std::string(w) == "de" || std::string(w) == "en") ? "assets/lang/" + std::string(w) + ".toml" : std::string(w);
        } else if (name == "--test-crash") {
            o.testAbsturz = true;
        } else if (name == "--test-freeze") {
            o.testFreeze = true;
        } else if (name == "--send-diagnostics") {
            if (!brauchtWert(w)) return scheitere("--send-diagnostics requires a directory.");
            o.aufgabe = Optionen::Aufgabe::SendeDiagnose;
            o.diagnoseOrdner = w;
        } else if (name == "--diagnostics-url") {
            if (!brauchtWert(w)) return scheitere("--diagnostics-url requires a URL.");
            o.diagnoseUrl = w;
        } else if (name == "--no-diagnostics-upload") {
            o.keinDiagnoseUpload = true;
        } else {
            return scheitere("Unknown option: " + name);
        }
    }

    if (o.kantenglaettung < 1) o.kantenglaettung = 1;
    if (o.schattenAufloesung < 256) o.schattenAufloesung = 256;
    return o;
}

} // namespace milly
