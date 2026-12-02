// milly_server: headless game core without graphics, sound, or window (PLAN.md, sections 9
// and 11). In M3 it serves as the stress test on the NAS: a bot plays wave mode
// against up to 50 simultaneous enemies, the server ticks at a fixed rate (60 Hz)
// and measures how long each tick takes, whether ticks finish late, and how much
// CPU time it uses.
//
//   milly_server                       stress test: 50 enemies, 10 minutes, bot invulnerable
//   milly_server --duration 60         only 60 seconds
//   milly_server --enemies 30          30 simultaneous enemies
//   milly_server --fast --mortal --duration 1800
//                                      simulation: as fast as possible, bot can die
//                                      (shows which wave it reaches)
#include "core/bot.h"
#include "core/progress.h"
#include "core/map.h"
#include "core/account.h"
#include "core/account_api.h"
#include "core/coop_server.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#include <time.h>
#endif

namespace {

using Clock = std::chrono::steady_clock;

struct Options {
    std::string configDir = "config";
    std::string outputPath;
    std::uint64_t seed = 1;
    double duration = 600.0;
    int enemies = 50;
    bool fast = false;
    bool mortal = false;
    bool waves = false; // normal waves (like in-game) instead of endless stress
    bool diagnostics = false; // shows where enemies are when waves stall
    std::string build = "-";  // bot loadout (M4), e.g. "primary=smg"
    bool coop = false;      // co-op server (M6) instead of stress test
    std::uint16_t port = milly::NET_DEFAULT_PORT;
    bool unlockAll = false; // sandbox co-op: all weapons, parts & perks unlocked
    bool testKillstreaksReady = false; // local co-op tests only: all 3 killstreaks & field upgrade ready
    bool testEnemies = false;          // local co-op tests only: stationary test enemies near spawn
    std::string updateDir; // package directory from which co-op server serves updates to clients (M5d)
    double coopDuration = 0.0; // co-op server exits after this many seconds (0 = runs until stopped; for tests)
    int coopTestBots = 0;   // local tests only: number of simple bot clients connecting locally to lobby (0..9)
    std::string dataDir; // M6: directory for accounts & authoritative saves (enables login & multi-room)
    std::uint16_t apiPort = 0; // M6: HTTP API port (behind NPM with HTTPS, e.g. 8770)
    std::string apiHost = "0.0.0.0";
    std::string importAccount;
    std::string importSave;
    std::string importBuilds;
};

std::atomic<bool> gCoopKeepRunning{true};
void signalStop(int) {
    gCoopKeepRunning.store(false);
}

// CPU time of this process (user + system) in seconds.
double processCpuTimeSec() {
#ifdef _WIN32
    FILETIME a, b, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel, &user)) return 0.0;
    auto seconds = [](const FILETIME& f) {
        const unsigned long long w = (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
        return static_cast<double>(w) * 1.0e-7;
    };
    return seconds(kernel) + seconds(user);
#else
    rusage r{};
    getrusage(RUSAGE_SELF, &r);
    return static_cast<double>(r.ru_utime.tv_sec + r.ru_stime.tv_sec) +
           static_cast<double>(r.ru_utime.tv_usec + r.ru_stime.tv_usec) * 1.0e-6;
#endif
}

// CPU time this thread actually spent on a core (milliseconds).
// Distinguishes whether the game core took long or the OS paused the process (other programs on NAS).
double threadCpuTimeMs() {
#ifdef _WIN32
    FILETIME a, b, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &a, &b, &kernel, &user)) return 0.0;
    auto ms = [](const FILETIME& f) {
        const unsigned long long w = (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
        return static_cast<double>(w) * 1.0e-4;
    };
    return ms(kernel) + ms(user);
#else
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) * 1.0e-6;
#endif
}

// Total load of all cores (Linux only, from /proc/stat): busy and total time.
bool systemCpuTimes(unsigned long long* busy, unsigned long long* total, int* cores) {
#ifdef _WIN32
    (void)busy;
    (void)total;
    (void)cores;
    return false;
#else
    std::ifstream file("/proc/stat");
    if (!file) return false;
    std::string line;
    std::getline(file, line);
    unsigned long long user = 0, nice = 0, sys = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (std::sscanf(line.c_str(), "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &user, &nice, &sys, &idle, &iowait,
                    &irq, &softirq, &steal) < 4) {
        return false;
    }
    *busy = user + nice + sys + irq + softirq + steal;
    *total = *busy + idle + iowait;
    int count = 0;
    while (std::getline(file, line)) {
        if (line.rfind("cpu", 0) == 0) ++count;
    }
    *cores = count;
    return true;
#endif
}

void printHelp() {
    std::printf(
        "milly_server - headless game core server (co-op & stress tests)\n"
        "  --duration SECONDS   how long to run stress test (default: 600)\n"
        "  --enemies N          simultaneous enemies in stress test (default: 50)\n"
        "  --seed N             random seed (default: 1)\n"
        "  --config DIR         config TOML directory (default: config)\n"
        "  --fast               do not wait for wall clock (simulation)\n"
        "  --mortal             bot can die (normal waves instead of endless stress)\n"
        "  --waves              normal waves like in-game, bot invulnerable\n"
        "  --build TEXT         bot loadout, e.g. primary=shotgun\n"
        "  --output FILE        also write report to this file\n"
        "  --coop               start co-op multiplayer server (up to 10 players)\n"
        "  --port N             UDP port for --coop (default: 27015)\n"
        "  --coop-duration S    co-op server exits after S seconds (for tests)\n"
        "  --update DIR         package directory for serving auto-updates to clients\n"
        "  --unlock-all         unlock all weapons, attachments, and perks in co-op\n"
        "  --test-killstreaks-ready\n"
        "                       (local --coop tests without --data only) all 3 killstreaks & field equip ready\n"
        "  --test-enemies       (local --coop tests without --data only) stationary test enemies near spawn\n"
        "  --data DIR           accounts & save data directory (enables login & multi-room)\n"
        "  --api-port PORT      HTTP API port for accounts & saves (e.g. 8770)\n"
        "  --api-host IP        HTTP API bind address (default: 0.0.0.0)\n"
        "  --import-account NAME --import-save FILE [--import-builds FILE]\n"
        "                       import a local save into an existing account\n");
}

void appendFormatted(std::string& dst, const char* fmt, ...) {
    std::va_list ap;
    va_start(ap, fmt);
    std::va_list apCopy;
    va_copy(apCopy, ap);
    const int needed = std::vsnprintf(nullptr, 0, fmt, ap);
    va_end(ap);
    if (needed > 0) {
        const std::size_t oldSize = dst.size();
        dst.resize(oldSize + static_cast<std::size_t>(needed));
        std::vsnprintf(dst.data() + oldSize, static_cast<std::size_t>(needed) + 1, fmt, apCopy);
    }
    va_end(apCopy);
}

int parseOptions(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto nextVal = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--duration") o.duration = std::atof(nextVal().c_str());
        else if (a == "--enemies") o.enemies = std::atoi(nextVal().c_str());
        else if (a == "--seed") o.seed = std::strtoull(nextVal().c_str(), nullptr, 10);
        else if (a == "--config") o.configDir = nextVal();
        else if (a == "--output") o.outputPath = nextVal();
        else if (a == "--fast") o.fast = true;
        else if (a == "--mortal") o.mortal = true;
        else if (a == "--waves") o.waves = true;
        else if (a == "--diagnostics") o.diagnostics = true;
        else if (a == "--build") o.build = nextVal();
        else if (a == "--coop") o.coop = true;
        else if (a == "--port") o.port = static_cast<std::uint16_t>(std::atoi(nextVal().c_str()));
        else if (a == "--unlock-all") o.unlockAll = true;
        else if (a == "--test-killstreaks-ready") o.testKillstreaksReady = true;
        else if (a == "--test-enemies") o.testEnemies = true;
        else if (a == "--coop-duration") o.coopDuration = std::atof(nextVal().c_str());
        else if (a == "--coop-test-bots") o.coopTestBots = std::clamp(std::atoi(nextVal().c_str()), 0, milly::MAX_COOP_PLAYERS - 1);
        else if (a == "--update") o.updateDir = nextVal();
        else if (a == "--data") o.dataDir = nextVal();
        else if (a == "--api-port") o.apiPort = static_cast<std::uint16_t>(std::atoi(nextVal().c_str()));
        else if (a == "--api-host") o.apiHost = nextVal();
        else if (a == "--import-account") o.importAccount = nextVal();
        else if (a == "--import-save") o.importSave = nextVal();
        else if (a == "--import-builds") o.importBuilds = nextVal();
        else {
            printHelp();
            return (a == "--help" || a == "-h") ? 0 : 2;
        }
    }
    return -1;
}

int runAccountImport(const Options& o, const std::shared_ptr<const milly::Values>& valuesPtr) {
    using namespace milly;
    if (o.dataDir.empty() || o.importSave.empty()) {
        std::printf("ERROR: --import-account requires --data DIR and --import-save FILE.\n");
        return 2;
    }
    AccountStore accounts(o.dataDir, valuesPtr);
    std::string initError;
    if (!accounts.init(&initError)) {
        std::printf("ERROR: %s\n", initError.c_str());
        return 1;
    }
    std::ifstream inSave(o.importSave, std::ios::binary);
    if (!inSave) {
        std::printf("ERROR: Save file not readable: %s\n", o.importSave.c_str());
        return 1;
    }
    std::string saveText((std::istreambuf_iterator<char>(inSave)), std::istreambuf_iterator<char>());
    std::string buildsText;
    if (!o.importBuilds.empty()) {
        std::ifstream inBuilds(o.importBuilds, std::ios::binary);
        if (!inBuilds) {
            std::printf("ERROR: Builds file not readable: %s\n", o.importBuilds.c_str());
            return 1;
        }
        buildsText.assign((std::istreambuf_iterator<char>(inBuilds)), std::istreambuf_iterator<char>());
    }
    std::string importError;
    if (!accounts.importState(o.importAccount, saveText, buildsText, &importError)) {
        std::printf("ERROR importing save: %s\n", importError.c_str());
        return 1;
    }
    std::printf("Save successfully imported into account '%s'.\n", o.importAccount.c_str());
    return 0;
}

int runCoopServer(const Options& o, const std::shared_ptr<const milly::Values>& valuesPtr) {
    using namespace milly;
    std::signal(SIGINT, signalStop);
    std::signal(SIGTERM, signalStop);
    std::shared_ptr<AccountStore> accounts;
    if (!o.dataDir.empty()) {
        accounts = std::make_shared<AccountStore>(o.dataDir, valuesPtr);
        std::string initError;
        if (!accounts->init(&initError)) {
            std::printf("ERROR: Account storage failed to initialize: %s\n", initError.c_str());
            return 1;
        }
    }
    if ((o.testKillstreaksReady || o.testEnemies) && !o.dataDir.empty()) {
        std::printf("ERROR: --test-killstreaks-ready / --test-enemies are only allowed for local tests without --data.\n");
        return 2;
    }
    CoopServer server(valuesPtr, o.unlockAll, accounts);
    if (o.testKillstreaksReady || o.testEnemies) {
        server.setTestOptions({o.testKillstreaksReady, o.testEnemies});
        std::printf("[Server] TEST MODE active:%s%s\n",
                    o.testKillstreaksReady ? " --test-killstreaks-ready" : "",
                    o.testEnemies ? " --test-enemies" : "");
    }
    std::string startError;
    if (!server.start(o.port, &startError)) {
        std::printf("ERROR: Co-op server failed to start: %s\n", startError.c_str());
        return 1;
    }
    std::unique_ptr<AccountApiServer> apiServer;
    if (accounts && o.apiPort > 0) {
        apiServer = std::make_unique<AccountApiServer>(accounts, &server, valuesPtr, server.port());
        std::string apiError;
        if (!apiServer->start(o.apiHost, o.apiPort, &apiError)) {
            std::printf("ERROR: HTTP API failed to start: %s\n", apiError.c_str());
            server.stop();
            return 1;
        }
        std::printf("Account API listening on %s:%u (data: %s).\n",
                    o.apiHost.c_str(), static_cast<unsigned>(apiServer->port()), o.dataDir.c_str());
    }
    std::printf("Milly Server listening on UDP port %u (protocol v%u, mode: %s%s).\n",
                static_cast<unsigned>(server.port()), static_cast<unsigned>(NET_PROTOCOL_VERSION),
                o.unlockAll ? "Unlock all" : "Player save",
                accounts ? ", accounts & multi-room active" : "");
    if (!o.updateDir.empty()) {
        // Self-updater (M5d): an incomplete package is never offered.
        std::string updateError;
        if (server.loadUpdateSource(o.updateDir, &updateError)) {
            const UpdateManifest& m = server.updateSource().manifest();
            std::uint64_t bytes = 0;
            for (const UpdateFile& f : m.files) bytes += f.size;
            std::printf("Updates: revision %llu (%s), %zu files, %.1f MB from \"%s\"\n",
                        static_cast<unsigned long long>(m.revision), m.version.c_str(), m.files.size(),
                        static_cast<double>(bytes) / (1024.0 * 1024.0), o.updateDir.c_str());
        } else {
            std::printf("WARNING: NO updates will be offered: %s\n", updateError.c_str());
        }
    } else {
        std::printf("Updates: none (without --update DIR)\n");
    }
    std::printf("Waiting for players (%s)... (Ctrl+C to stop)\n",
                accounts ? "up to 12 parallel rooms" : "up to 10 players");
    std::fflush(stdout);

    struct TestBotClient {
        std::unique_ptr<NetClient> net;
        std::string name;
        std::string loadout;
        bool ready = false;
        bool helloSent = false;
        bool readySent = false;
    };
    std::vector<TestBotClient> testBots;
    if (o.coopTestBots > 0 && !accounts) {
        static const char* const NAMES[9] = {"Cobra", "Falcon", "Viper", "Lynx", "Titan", "Nova", "Sarge", "Ghost", "Blitz"};
        static const char* const LOADOUTS[9] = {
            "primary=assault_rifle;assault_rifle:optic=holo,cosmetic=camo_magma",
            "primary=sniper_rifle;sniper_rifle:optic=scope_4x,muzzle=silencer,cosmetic=camo_tiger",
            "primary=lmg;lmg:optic=red_dot,cosmetic=camo_gold",
            "primary=vector;vector:optic=holo,cosmetic=camo_leopard",
            "primary=shotgun;shotgun:cosmetic=camo_carbon",
            "primary=dmr;dmr:optic=scope_4x,cosmetic=camo_streak_energy",
            "primary=assault_rifle_silenced;assault_rifle_silenced:optic=red_dot,cosmetic=camo_arctic",
            "primary=rpg;rpg:cosmetic=camo_sand",
            "primary=flamethrower;flamethrower:cosmetic=camo_emerald",
        };
        testBots.reserve(static_cast<std::size_t>(o.coopTestBots));
        for (int b = 0; b < o.coopTestBots; ++b) {
            TestBotClient tb;
            tb.net = std::make_unique<NetClient>();
            tb.name = NAMES[b % 9];
            tb.loadout = LOADOUTS[b % 9];
            tb.ready = (b % 2 == 0);
            tb.net->connect("127.0.0.1", server.port());
            testBots.push_back(std::move(tb));
        }
    }
    std::vector<NetClient::Message> botMsgs;

    const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(TICK_DURATION));
    auto nextTick = Clock::now();
    const auto coopStart = nextTick;
    while (gCoopKeepRunning.load()) {
        if (o.coopDuration > 0.0 && std::chrono::duration<double>(Clock::now() - coopStart).count() > o.coopDuration) break;
        for (TestBotClient& tb : testBots) {
            tb.net->poll(botMsgs);
            for (const auto& m : botMsgs) {
                if (m.kind == NetClient::Message::Kind::Connected && !tb.helloSent) {
                    PacketHello h;
                    h.name = tb.name;
                    h.loadoutText = tb.loadout;
                    tb.net->send(packHello(h), true);
                    tb.helloSent = true;
                } else if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::Welcome &&
                           tb.ready && !tb.readySent) {
                    PacketLobbyAction la;
                    la.ready = true;
                    tb.net->send(packLobbyAction(la), true);
                    tb.readySent = true;
                }
            }
        }
        server.step();
        nextTick += period;
        auto now = Clock::now();
        if (now - nextTick > std::chrono::milliseconds(200)) {
            nextTick = now; // do not catch up after a long pause
        }
        // Poll the kernel between 60 Hz ticks instead of sleeping straight through:
        // answers ENet pings immediately (< 2 ms LAN ping) and accepts client inputs without delay.
        while (gCoopKeepRunning.load() && (now = Clock::now()) < nextTick) {
            const auto remUs = std::chrono::duration_cast<std::chrono::microseconds>(nextTick - now).count();
            if (remUs >= 1500) {
                const int waitMs = static_cast<int>(std::min<long long>(remUs / 1000 - 1, 2));
                server.listen(std::max(waitMs, 1));
            } else {
                std::this_thread::sleep_until(nextTick);
                break;
            }
        }
    }
    if (apiServer) apiServer->stop();
    server.stop();
    std::printf("[Server] exited cleanly.\n");
    return 0;
}

int runStressTest(const Options& o, milly::Values values) {
    using namespace milly;
    if (!o.mortal && !o.waves) {
        // Endless stress: start immediately, wave never ends, always o.enemies simultaneous enemies.
        values.waves.prepTime = 0.0f;
        values.waves.startEnemies = 100000;
        values.waves.maxActive = values.waves.maxActiveLate = std::clamp(o.enemies, 1, 64);
        values.waves.spawnInterval = 0.1f;
    }
    auto valuesPtr = std::make_shared<const Values>(std::move(values));
    Loadout loadout = loadoutFromText(o.build);
    sanitize(loadout, *valuesPtr);
    Game game(buildIndustrialMap(), valuesPtr, o.seed, loadout);
    game.setInvulnerable(!o.mortal);
    WaveBot bot(o.seed);
    Progress progress; // M4b: simulation XP (for tuning the level curve)

    const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(TICK_DURATION));
    const long long ticks = static_cast<long long>(o.duration * TICKS_PER_SECOND);
    std::vector<float> durations;
    durations.reserve(static_cast<std::size_t>(ticks));
    long long lateTicks = 0;
    long long lateInterrupted = 0; // of which: interrupted by OS (hardly any own CPU time)
    struct SlowTick {
        long long tick;
        float wallMs, cpuMs; // milliseconds: elapsed wall time and own CPU time
    };
    std::vector<SlowTick> slowTicks;
    // How long did the longest wave (combat, excluding intermission) last? If a wave stalls, it shows up here.
    int currentWave = 0;
    long long waveSinceTick = 0, longestWaveTicks = 0;
    int longestWaveNumber = 0;
    long long enemySum = 0;
    int enemyMin = 1 << 30, enemyMax = 0;
    const double cpuStart = processCpuTimeSec();
    unsigned long long busyStart = 0, totalStart = 0;
    int cores = 0;
    const bool hasSystem = systemCpuTimes(&busyStart, &totalStart, &cores);
    const auto start = Clock::now();
    long long t = 0;
    for (; t < ticks; ++t) {
        const auto before = Clock::now();
        const double cpuBefore = threadCpuTimeMs();
        game.step(bot.next(game));
        // M4b: record XP as in-game (in memory only, no save file is ever written).
        for (const ProgressEvent& e : game.progressEvents()) recordProgressEvent(progress, *valuesPtr, e);
        const double cpu = threadCpuTimeMs() - cpuBefore;
        const auto after = Clock::now();
        const float durationMs = std::chrono::duration<float, std::milli>(after - before).count();
        durations.push_back(durationMs);
        // Remember the slowest ticks: wall time and pure CPU time.
        if (slowTicks.size() < 5 || durationMs > slowTicks.back().wallMs) {
            slowTicks.push_back({t, durationMs, static_cast<float>(cpu)});
            std::sort(slowTicks.begin(), slowTicks.end(), [](const SlowTick& a, const SlowTick& b) { return a.wallMs > b.wallMs; });
            if (slowTicks.size() > 5) slowTicks.pop_back();
        }
        // A tick is late if it finishes after its deadline on the fixed grid.
        const auto deadline = start + period * (t + 1);
        if (!o.fast && after > deadline) {
            ++lateTicks;
            // If the core itself barely computed during that time, the OS paused it.
            if (cpu < 0.5 * durationMs) ++lateInterrupted;
        }
        const int alive = game.livingSoldiers();
        enemySum += alive;
        const WaveState& ws = game.state().waves;
        if (ws.wave != currentWave) {
            currentWave = ws.wave;
            waveSinceTick = t;
        }
        if (ws.phase == WavePhase::Combat && t - waveSinceTick > longestWaveTicks) {
            longestWaveTicks = t - waveSinceTick;
            longestWaveNumber = ws.wave;
        }
        if (t > static_cast<long long>(10 * TICKS_PER_SECOND)) {
            enemyMin = std::min(enemyMin, alive);
            enemyMax = std::max(enemyMax, alive);
        }
        if (!o.fast) std::this_thread::sleep_until(deadline);
        if (o.mortal && game.state().waves.phase == WavePhase::End) {
            ++t;
            break;
        }
        // Diagnostics: if a wave stalls (> 3 minutes), show every 60 s where the remaining enemies are.
        if (o.diagnostics && ws.phase == WavePhase::Combat && t - waveSinceTick > 180 * TICKS_PER_SECOND &&
            (t - waveSinceTick) % (60 * TICKS_PER_SECOND) == 0) {
            const Vec3 sp = game.state().player.pos;
            std::printf("  Wave %d for %lld s, player at %.1f/%.1f/%.1f, ammo %d + %d, %d left:\n", ws.wave,
                        (t - waveSinceTick) / TICKS_PER_SECOND, sp.x, sp.y, sp.z, game.state().weapon.ammo,
                        game.state().weapon.reserve, ws.left);
            for (std::size_t i = 0; i < game.state().soldiers.size(); ++i) {
                const SoldierState& g = game.state().soldiers[i];
                if (!g.alive) continue;
                const float pathLen = game.navigation() ? game.navigation()->pathLength(g.figure.pos, sp) : -1.0f;
                std::printf("    Enemy %zu kind %d at %.1f/%.1f/%.1f, combat %d, path to player %.1f m\n", i,
                            static_cast<int>(g.type), g.figure.pos.x, g.figure.pos.y, g.figure.pos.z,
                            game.enemyInCombat(static_cast<int>(i)) ? 1 : 0, pathLen);
            }
        }
        if (!o.fast && t % (60 * TICKS_PER_SECOND) == 0 && t > 0) {
            std::printf("  ... %lld s, %d enemies, wave %d\n", t / TICKS_PER_SECOND, alive, game.state().waves.wave);
            std::fflush(stdout);
        }
    }
    const double wallSec = std::chrono::duration<double>(Clock::now() - start).count();
    const double cpuSec = processCpuTimeSec() - cpuStart;
    unsigned long long busyEnd = 0, totalEnd = 0;
    int coresEnd = 0;
    const bool hasSystemEnd = hasSystem && systemCpuTimes(&busyEnd, &totalEnd, &coresEnd);

    std::vector<float> sorted = durations;
    std::sort(sorted.begin(), sorted.end());
    auto percentile = [&](double p) {
        if (sorted.empty()) return 0.0f;
        return sorted[std::min(sorted.size() - 1, static_cast<std::size_t>(p * static_cast<double>(sorted.size())))];
    };
    const double meanMs = durations.empty() ? 0.0 : std::accumulate(durations.begin(), durations.end(), 0.0) / durations.size();
    const double tickMs = 1000.0 * TICK_DURATION;

    std::string text;
    text.reserve(2048);
    appendFormatted(text,
                    "Milly Server, Stress Test (M3)\n"
                    "  Mode:                 %s, bot %s\n"
                    "  Elapsed:              %.1f s, %lld ticks (%d per second)\n"
                    "  Simultaneous enemies: avg %.1f (after first 10 s: %d to %d)\n"
                    "  Wave reached:         %d, bot kills: %d\n"
                    "  CPU time per tick:    avg %.3f ms, 99 %% under %.3f ms, max %.3f ms (tick: %.2f ms)\n"
                    "  Longest wave:         wave %d, %.0f s\n"
                    "  Late ticks:           %lld\n"
                    "  Process CPU load:     %.1f %% of one core\n",
                    o.fast ? "as fast as possible" : "real-time",
                    o.mortal ? "mortal" : (o.waves ? "invulnerable, normal waves" : "invulnerable"),
                    wallSec, t, TICKS_PER_SECOND, t > 0 ? static_cast<double>(enemySum) / static_cast<double>(t) : 0.0,
                    enemyMin == (1 << 30) ? 0 : enemyMin, enemyMax, game.state().waves.wave,
                    game.state().hud.kills, meanMs, percentile(0.99), sorted.empty() ? 0.0f : sorted.back(), tickMs,
                    longestWaveNumber, static_cast<double>(longestWaveTicks) / TICKS_PER_SECOND, lateTicks,
                    wallSec > 0.0 ? 100.0 * cpuSec / wallSec : 0.0);
    if (hasSystemEnd && totalEnd > totalStart) {
        appendFormatted(text,
                        "  Whole system load:    %.1f %% (all %d cores combined)\n",
                        100.0 * static_cast<double>(busyEnd - busyStart) / static_cast<double>(totalEnd - totalStart),
                        coresEnd);
    }
    appendFormatted(text,
                    "  Interrupted by OS:    %lld (process barely computed, OS paused it)\n"
                    "  Slowest ticks (wall / CPU):",
                    lateInterrupted);
    for (const SlowTick& l : slowTicks) {
        appendFormatted(text, " %.1f/%.1f ms", l.wallMs, l.cpuMs);
    }
    text.push_back('\n');
    {
        // M4b: how much XP was earned (player and weapons), and how much per hour of playtime?
        const double hours = static_cast<double>(game.state().waves.time) / 3600.0;
        appendFormatted(text,
                        "  XP (M4b):             player %d (%.0f per hour), weapons:", progress.playerXp,
                        hours > 0.0 ? progress.playerXp / hours : 0.0);
        for (int k = 0; k < WEAPON_COUNT; ++k) {
            appendFormatted(text, " %s %d", weaponId(static_cast<WeaponClass>(k)),
                            progress.weapons[static_cast<std::size_t>(k)].xp);
        }
        appendFormatted(text, ", playtime %.0f s\n", static_cast<double>(game.state().waves.time));
    }
    if (!o.fast) {
        const bool passed = lateTicks == 0 && wallSec > 0.0 && 100.0 * cpuSec / wallSec < 50.0;
        appendFormatted(text,
                        "  Result: %s (limit: 0 late ticks, under 50 %% of one core)\n",
                        passed ? "PASSED" : "FAILED");
    }
    std::fputs(text.c_str(), stdout);
    if (!o.outputPath.empty()) {
        std::ofstream file(o.outputPath, std::ios::binary);
        file << text;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    using namespace milly;
    Options o;
    if (const int code = parseOptions(argc, argv, o); code >= 0) return code;

    std::string err;
    auto loaded = loadValues(o.configDir, &err);
    if (!loaded) {
        std::printf("ERROR: Values not readable: %s\n", err.c_str());
        return 1;
    }
    if (!o.importAccount.empty()) return runAccountImport(o, std::make_shared<const Values>(std::move(*loaded)));
    if (o.coop) return runCoopServer(o, std::make_shared<const Values>(std::move(*loaded)));
    return runStressTest(o, std::move(*loaded));
}
