// Crash & freeze watchdog as well as anonymous diagnostics upload for Linux/POSIX.
#include "client/account_client.h"
#include "client/diagnostics.h"
#include "client/message.h"
#include "core/diagnostics_memory.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>

namespace milly {

namespace {

std::mutex g_configLock;
DiagnosticsConfig g_config;
std::string g_version;
std::string g_appName = "milly";
unsigned g_protocol = 0;
std::string g_gpu;
std::string g_opengl;
std::string g_graphicsShort;

std::atomic<bool> g_uploadAllowed{false};
std::atomic<const char*> g_phase{"start"};
std::atomic<const char*> g_scene{""};
std::atomic<const char*> g_mode{""};
std::atomic<int> g_wave{0};
std::atomic<std::uint64_t> g_tick{0};
std::atomic<int> g_enemies{0};
std::atomic<int> g_frameMsTenths{0};
std::atomic<bool> g_focused{true};
std::atomic<bool> g_minimized{false};
std::atomic<bool> g_loadingMode{false};
std::atomic<int> g_pauseDepth{0};
std::atomic<std::int64_t> g_lastHeartbeatMs{0};

std::atomic<bool> g_watchdogStop{false};
std::thread g_watchdogThread;

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::string timestampFilename() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[80] = {};
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d_%02d%02d%02d",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

void writeHangReport(std::int64_t stallMs) {
    std::string reportDir;
    {
        std::lock_guard<std::mutex> lock(g_configLock);
        reportDir = g_config.reportDir.empty() ? "output" : g_config.reportDir;
    }
    std::error_code ec;
    std::filesystem::create_directories(reportDir, ec);
    const std::string path = reportDir + "/hang_" + timestampFilename() + ".txt";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "Milly - Hang Report (Linux)\n";
    out << "Stall duration: " << stallMs << " ms\n";
    char context[1400] = {};
    appendDiagnosticsContext(context, sizeof context);
    if (context[0]) out << context;
    char notes[8192] = {};
    if (copyCrashNotes(notes, sizeof notes) > 0) {
        out << "\nRecent log lines:\n" << notes;
    }
}

void watchdogLoop() {
    bool reported = false;
    while (!g_watchdogStop.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        if (g_watchdogStop.load(std::memory_order_acquire)) break;
        if (isCrashReportActive()) break;
        if (g_loadingMode.load(std::memory_order_acquire) || g_pauseDepth.load(std::memory_order_acquire) > 0) {
            reported = false;
            continue;
        }
        const std::int64_t last = g_lastHeartbeatMs.load(std::memory_order_acquire);
        if (last <= 0) continue;
        int thresholdMs = 8000;
        {
            std::lock_guard<std::mutex> lock(g_configLock);
            if (g_config.freezeThresholdMs > 0) thresholdMs = g_config.freezeThresholdMs;
        }
        const std::int64_t diff = nowMs() - last;
        if (diff >= thresholdMs) {
            if (!reported) {
                reported = true;
                writeHangReport(diff);
            }
        } else {
            reported = false;
        }
    }
}

} // namespace

void initDiagnostics(const DiagnosticsConfig& config) {
    std::lock_guard<std::mutex> lock(g_configLock);
    g_config = config;
    g_uploadAllowed.store(config.uploadAllowed, std::memory_order_release);
}

void setDiagnosticsUploadAllowed(bool allowed) {
    std::lock_guard<std::mutex> lock(g_configLock);
    g_config.uploadAllowed = allowed;
    g_uploadAllowed.store(allowed, std::memory_order_release);
}

void setDiagnosticsVersion(const std::string& version, const std::string& appName, unsigned protocol) {
    std::lock_guard<std::mutex> lock(g_configLock);
    g_version = version;
    g_appName = appName;
    g_protocol = protocol;
}

void updateDiagnosticsSystem(const std::string& gpu, const std::string& opengl, const std::string& graphicsShort) {
    std::lock_guard<std::mutex> lock(g_configLock);
    g_gpu = gpu;
    g_opengl = opengl;
    g_graphicsShort = graphicsShort;
}

void watchdogPhase(const char* phase) {
    g_phase.store(phase ? phase : "", std::memory_order_release);
    g_lastHeartbeatMs.store(nowMs(), std::memory_order_release);
}

void watchdogHeartbeat(const char* phase, const char* scene, const char* mode, int wave, std::uint64_t tick,
                       int enemies, float frameMs, bool focused, bool minimized) {
    g_phase.store(phase ? phase : "", std::memory_order_release);
    g_scene.store(scene ? scene : "", std::memory_order_release);
    g_mode.store(mode ? mode : "", std::memory_order_release);
    g_wave.store(wave, std::memory_order_relaxed);
    g_tick.store(tick, std::memory_order_relaxed);
    g_enemies.store(enemies, std::memory_order_relaxed);
    g_frameMsTenths.store(static_cast<int>(frameMs * 10.0f), std::memory_order_relaxed);
    g_focused.store(focused, std::memory_order_relaxed);
    g_minimized.store(minimized, std::memory_order_relaxed);
    g_lastHeartbeatMs.store(nowMs(), std::memory_order_release);
}

void setWatchdogLoadingMode(bool active) {
    g_loadingMode.store(active, std::memory_order_release);
    if (!active) g_lastHeartbeatMs.store(nowMs(), std::memory_order_release);
}

WatchdogPauseGuard::WatchdogPauseGuard() {
    g_pauseDepth.fetch_add(1, std::memory_order_acq_rel);
}

WatchdogPauseGuard::~WatchdogPauseGuard() {
    g_pauseDepth.fetch_sub(1, std::memory_order_acq_rel);
    g_lastHeartbeatMs.store(nowMs(), std::memory_order_release);
}

void startFreezeWatchdog() {
    if (g_watchdogThread.joinable()) return;
    g_watchdogStop.store(false, std::memory_order_release);
    g_lastHeartbeatMs.store(nowMs(), std::memory_order_release);
    g_watchdogThread = std::thread(watchdogLoop);
}

void stopFreezeWatchdog() {
    g_watchdogStop.store(true, std::memory_order_release);
    if (g_watchdogThread.joinable()) g_watchdogThread.join();
}

void checkPreviousSessionAndMarkStart() {
    std::string reportDir;
    {
        std::lock_guard<std::mutex> lock(g_configLock);
        reportDir = g_config.reportDir;
    }
    if (reportDir.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(reportDir, ec);
    const std::string marker = reportDir + "/session_active.txt";
    std::ofstream out(marker, std::ios::binary | std::ios::trunc);
    if (out) {
        out << "pid=" << static_cast<unsigned long>(getpid()) << "\n";
        out << "start=" << timestampFilename() << "\n";
    }
}

void finishDiagnosticsSessionClean() {
    std::string reportDir;
    {
        std::lock_guard<std::mutex> lock(g_configLock);
        reportDir = g_config.reportDir;
    }
    if (reportDir.empty()) return;
    std::error_code ec;
    std::filesystem::remove(reportDir + "/session_active.txt", ec);
}

bool sendPendingDiagnosticsSync(const std::string& outboxDir, const std::string& apiUrl) {
    if (outboxDir.empty() || apiUrl.empty()) return false;
    std::error_code ec;
    if (!std::filesystem::is_directory(outboxDir, ec)) return true;

    std::string sentDir;
    {
        std::lock_guard<std::mutex> lock(g_configLock);
        sentDir = g_config.sentDir;
    }

    bool allOk = true;
    for (const auto& entry : std::filesystem::directory_iterator(outboxDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() != ".json") continue;
        std::ifstream in(entry.path(), std::ios::binary);
        if (!in) continue;
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        if (content.empty()) continue;

        const HttpResponse resp = httpRequest(apiUrl, "POST", "/api/diagnostics", content, {});
        if (resp.connected && resp.statusCode >= 200 && resp.statusCode < 300) {
            if (!sentDir.empty()) {
                std::filesystem::create_directories(sentDir, ec);
                std::filesystem::rename(entry.path(),
                                        std::filesystem::path(sentDir) / entry.path().filename(), ec);
                if (ec) std::filesystem::remove(entry.path(), ec);
            } else {
                std::filesystem::remove(entry.path(), ec);
            }
        } else {
            allOk = false;
        }
    }
    return allOk;
}

void sendPendingDiagnosticsAsync() {
    if (!diagnosticsUploadAllowed()) return;
    std::string outboxDir;
    std::string apiUrl;
    {
        std::lock_guard<std::mutex> lock(g_configLock);
        outboxDir = g_config.outboxDir;
        apiUrl = g_config.apiUrl;
    }
    if (outboxDir.empty() || apiUrl.empty()) return;
    std::thread([outboxDir, apiUrl]() { sendPendingDiagnosticsSync(outboxDir, apiUrl); }).detach();
}

void reportException(const char* source, const char* message) {
    std::string reportDir;
    {
        std::lock_guard<std::mutex> lock(g_configLock);
        reportDir = g_config.reportDir.empty() ? "output" : g_config.reportDir;
    }
    std::error_code ec;
    std::filesystem::create_directories(reportDir, ec);
    const std::string path = reportDir + "/exception_" + timestampFilename() + ".txt";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "Milly - Exception Report (Linux)\n";
    out << "Source: " << (source ? source : "") << "\n";
    out << "Message: " << (message ? message : "") << "\n";
    char context[1400] = {};
    appendDiagnosticsContext(context, sizeof context);
    if (context[0]) out << context;
}

void appendDiagnosticsContext(char* dest, std::size_t size) {
    if (!dest || size == 0) return;
    const char* phase = g_phase.load(std::memory_order_acquire);
    const char* scene = g_scene.load(std::memory_order_acquire);
    const char* mode = g_mode.load(std::memory_order_acquire);
    std::snprintf(dest, size,
                  "Platform: Linux\nPhase: %s\nScene: %s\nMode: %s\nWave: %d | Tick: %llu | Enemies: %d\n"
                  "Frame: %.1f ms | Focused: %d | Minimized: %d\n",
                  phase ? phase : "", scene ? scene : "", mode ? mode : "",
                  g_wave.load(std::memory_order_relaxed),
                  static_cast<unsigned long long>(g_tick.load(std::memory_order_relaxed)),
                  g_enemies.load(std::memory_order_relaxed),
                  static_cast<double>(g_frameMsTenths.load(std::memory_order_relaxed)) / 10.0,
                  g_focused.load(std::memory_order_relaxed) ? 1 : 0,
                  g_minimized.load(std::memory_order_relaxed) ? 1 : 0);
}

bool diagnosticsUploadAllowed() {
    return g_uploadAllowed.load(std::memory_order_acquire);
}

void queueCrashReportAndSend(const char* localTextFile) {
    (void)localTextFile;
}

bool initSymbolsOnce() {
    return true;
}

void formatAddressWithSymbol(std::uint64_t address, char* dest, std::size_t size) {
    if (!dest || size == 0) return;
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)), &info) != 0 && info.dli_sname) {
        std::snprintf(dest, size, "0x%llx [%s]", static_cast<unsigned long long>(address), info.dli_sname);
    } else {
        std::snprintf(dest, size, "0x%llx", static_cast<unsigned long long>(address));
    }
}

} // namespace milly
