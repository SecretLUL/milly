#include "client/diagnostics.h"

#include "client/account_client.h"
#include "client/message.h"
#include "core/account_api.h"
#include "core/diagnostics_memory.h"
#include "core/text_helpers.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define PSAPI_VERSION 2
#include <windows.h>
#include <bcrypt.h>
#include <dbghelp.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <vector>

namespace milly {

namespace {

inline constexpr int MAX_STACK_FRAMES = 48;
inline constexpr int MAX_FREEZE_PER_SESSION = 3;
inline constexpr ULONGLONG FREEZE_COOLDOWN_MS = 60000ULL;
inline constexpr ULONGLONG FREEZE_PROBE_INTERVAL_MS = 500ULL;
inline constexpr std::size_t MAX_UPLOAD_REPORT_BYTES = 48 * 1024;
inline constexpr int MAX_SENT_KEEP = 20;

// Configuration & base data in fixed buffers so the crash filter can access them without heap allocation.
char g_reportDir[MAX_PATH] = "output";
char g_outboxDir[MAX_PATH] = "output\\diagnostics_outbox";
char g_sentDir[MAX_PATH] = "";
char g_apiUrl[256] = "";
char g_versionStr[128] = "dev";
char g_appStr[64] = "milly.exe";
char g_sessionId[16] = "00000000";
char g_gpuStr[192] = "unknown";
char g_openglStr[128] = "unknown";
char g_graphicsStr[192] = "";
char g_osStr[128] = "Windows";
char g_peInfoStr[96] = "";
unsigned g_protocolVersion = 0;

std::atomic<bool> g_uploadAllowed{false};
std::atomic<int> g_freezeThresholdMs{8000};
std::atomic<bool> g_loadingMode{false};
std::atomic<int> g_pauseDepth{0};

// Lock-free heartbeat & phase state (updated by main thread, read by watchdog / crash handler).
std::atomic<const char*> g_phase{"start"};
std::atomic<const char*> g_scene{"unknown"};
std::atomic<const char*> g_mode{"offline"};
std::atomic<int> g_wave{0};
std::atomic<std::uint64_t> g_tick{0};
std::atomic<int> g_enemies{0};
std::atomic<int> g_frameMsX100{0};
std::atomic<bool> g_focused{true};
std::atomic<bool> g_minimized{false};
std::atomic<ULONGLONG> g_heartbeatMs{0};

// Watchdog & symbol state.
std::atomic<int> g_symStatus{0}; // 0 = not init, 1 = running, 2 = ready
CRITICAL_SECTION g_dbgHelpLock;
bool g_dbgHelpLockReady = false;

HANDLE g_mainThread = nullptr;
DWORD g_mainThreadId = 0;
HANDLE g_watchdogThread = nullptr;
HANDLE g_stopEvent = nullptr;
std::atomic<bool> g_watchdogStop{false};
std::atomic<bool> g_sessionStarted{false};

// Async upload thread (cleanly joinable on shutdown).
std::mutex g_uploadMutex;
std::thread g_uploadThread;
std::atomic<bool> g_uploadRunning{false};

// Buffer reserved exclusively for the one-shot crash report path (g_reportActive == 1).
char g_crashReadBuf[60 * 1024];

void safeCopy(char* dest, std::size_t size, const char* src) {
    if (!dest || size == 0) return;
    if (!src) {
        dest[0] = '\0';
        return;
    }
    std::snprintf(dest, size, "%s", src);
}

void createDirRecursiveA(const char* path) {
    if (!path || !*path) return;
    char buf[MAX_PATH];
    std::snprintf(buf, sizeof buf, "%s", path);
    for (std::size_t i = 0; buf[i] != '\0'; ++i) {
        if ((buf[i] == '\\' || buf[i] == '/') && i > 0 && buf[i - 1] != ':') {
            const char prev = buf[i];
            buf[i] = '\0';
            CreateDirectoryA(buf, nullptr);
            buf[i] = prev;
        }
    }
    CreateDirectoryA(buf, nullptr);
}

void pickRandomSessionId() {
    std::uint8_t bytes[4] = {};
    if (BCryptGenRandom(nullptr, bytes, sizeof bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        const ULONGLONG t = GetTickCount64() ^ (static_cast<ULONGLONG>(GetCurrentProcessId()) * 2654435761ULL);
        bytes[0] = static_cast<std::uint8_t>(t);
        bytes[1] = static_cast<std::uint8_t>(t >> 8);
        bytes[2] = static_cast<std::uint8_t>(t >> 16);
        bytes[3] = static_cast<std::uint8_t>(t >> 24);
    }
    std::snprintf(g_sessionId, sizeof g_sessionId, "%02x%02x%02x%02x",
                  static_cast<unsigned>(bytes[0]), static_cast<unsigned>(bytes[1]),
                  static_cast<unsigned>(bytes[2]), static_cast<unsigned>(bytes[3]));
}

void detectSystemBaseOnce() {
    static std::atomic<bool> done{false};
    if (done.exchange(true)) return;

    pickRandomSessionId();

    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW osv{};
    osv.dwOSVersionInfoSize = sizeof osv;
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
        if (fn && fn(&osv) == 0) {
            const bool win11 = osv.dwMajorVersion == 10 && osv.dwBuildNumber >= 22000;
            std::snprintf(g_osStr, sizeof g_osStr, "Windows %lu.%lu Build %lu%s",
                          static_cast<unsigned long>(win11 ? 11 : osv.dwMajorVersion),
                          static_cast<unsigned long>(osv.dwMinorVersion),
                          static_cast<unsigned long>(osv.dwBuildNumber),
                          win11 ? " (Win11)" : "");
        }
    }

    DWORD peTimestamp = 0;
    DWORD peImageSize = 0;
    if (HMODULE mod = GetModuleHandleA(nullptr)) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(mod);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const auto* nt =
                reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(mod) + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                peTimestamp = nt->FileHeader.TimeDateStamp;
                peImageSize = nt->OptionalHeader.SizeOfImage;
            }
        }
    }
    std::snprintf(g_peInfoStr, sizeof g_peInfoStr, "ts=0x%08lx size=0x%lx",
                  static_cast<unsigned long>(peTimestamp), static_cast<unsigned long>(peImageSize));
}

void formatAddressNoLock(DWORD64 address, char* dest, std::size_t size, bool withSymbols) {
    char moduleBuf[160] = {};
    HMODULE mod = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(address), &mod) &&
        mod) {
        GetModuleFileNameA(mod, path, sizeof path);
        const char* name = std::strrchr(path, '\\');
        name = name ? name + 1 : path;
        std::snprintf(moduleBuf, sizeof moduleBuf, "%s + 0x%llx", name,
                      static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(mod)));
    } else {
        std::snprintf(moduleBuf, sizeof moduleBuf, "0x%016llx", static_cast<unsigned long long>(address));
    }

    if (withSymbols && g_symStatus.load() == 2) {
        alignas(SYMBOL_INFO) char symMem[sizeof(SYMBOL_INFO) + 256] = {};
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(symMem);
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 symDisp = 0;
        if (SymFromAddr(GetCurrentProcess(), address, &symDisp, sym)) {
            IMAGEHLP_LINE64 line{};
            line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
            DWORD lineDisp = 0;
            if (SymGetLineFromAddr64(GetCurrentProcess(), address, &lineDisp, &line) && line.FileName) {
                const char* fn = std::strrchr(line.FileName, '\\');
                fn = fn ? fn + 1 : line.FileName;
                std::snprintf(dest, size, "%s [%s (%s:%lu)]", moduleBuf, sym->Name, fn,
                              static_cast<unsigned long>(line.LineNumber));
                return;
            }
            std::snprintf(dest, size, "%s [%s+0x%llx]", moduleBuf, sym->Name,
                          static_cast<unsigned long long>(symDisp));
            return;
        }
    }
    std::snprintf(dest, size, "%s", moduleBuf);
}

void removeSessionMarkerInternal() {
    if (g_reportDir[0] == '\0') return;
    char path[MAX_PATH + 32];
    std::snprintf(path, sizeof path, "%s\\session_active.txt", g_reportDir);
    DeleteFileA(path);
}

bool isPidLiveMilly(DWORD pid) {
    if (pid == 0 || pid == GetCurrentProcessId()) return false;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    DWORD exitCode = 0;
    const bool stillActive = GetExitCodeProcess(h, &exitCode) && exitCode == STILL_ACTIVE;
    if (!stillActive) {
        CloseHandle(h);
        return false;
    }
    wchar_t image[MAX_PATH] = {};
    DWORD len = MAX_PATH;
    bool isMilly = true;
    if (QueryFullProcessImageNameW(h, 0, image, &len) && len > 0) {
        std::wstring s(image, len);
        for (wchar_t& c : s) {
            if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        }
        isMilly = (s.find(L"milly") != std::wstring::npos);
    }
    CloseHandle(h);
    return isMilly;
}

bool captureForeignThreadStack(HANDLE thread, DWORD64* frames, int maxFrames, int* countOut, double* cpuMsOut) {
    *countOut = 0;
    *cpuMsOut = 0.0;
    FILETIME ct{}, et{}, kt{}, ut{};
    if (GetThreadTimes(thread, &ct, &et, &kt, &ut)) {
        const ULONGLONG k = (static_cast<ULONGLONG>(kt.dwHighDateTime) << 32) | kt.dwLowDateTime;
        const ULONGLONG u = (static_cast<ULONGLONG>(ut.dwHighDateTime) << 32) | ut.dwLowDateTime;
        *cpuMsOut = static_cast<double>(k + u) * 1.0e-4;
    }
    if (SuspendThread(thread) == static_cast<DWORD>(-1)) return false;

    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    int n = 0;
    if (GetThreadContext(thread, &ctx)) {
        STACKFRAME64 frame{};
        frame.AddrPC.Offset = ctx.Rip;
        frame.AddrPC.Mode = AddrModeFlat;
        frame.AddrFrame.Offset = ctx.Rbp;
        frame.AddrFrame.Mode = AddrModeFlat;
        frame.AddrStack.Offset = ctx.Rsp;
        frame.AddrStack.Mode = AddrModeFlat;
        const HANDLE process = GetCurrentProcess();
        for (int i = 0; i < maxFrames; ++i) {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &ctx, nullptr,
                             SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
                frame.AddrPC.Offset == 0) {
                break;
            }
            frames[n++] = frame.AddrPC.Offset;
        }
    }
    ResumeThread(thread);
    *countOut = n;
    return n > 0;
}

std::string buildVersionText() {
    std::string v = g_versionStr[0] ? std::string(g_versionStr) : std::string("dev");
    v += " | ";
    v += g_appStr;
    v += " | v";
    v += std::to_string(g_protocolVersion);
    if (g_peInfoStr[0]) {
        v += " | ";
        v += g_peInfoStr;
    }
    return v;
}

void writeFreezeReport(ULONGLONG freezeDurationMs, double cpuDeltaMs,
                       const DWORD64* frames1, int n1,
                       const DWORD64* frames2, int n2) {
    const char* kind = cpuDeltaMs >= 250.0
                           ? "CPU-active (infinite loop / high CPU load)"
                           : (cpuDeltaMs <= 30.0
                                  ? "Blocked (deadlock / waiting on GPU, driver, audio, or network)"
                                  : "Severely stalled / partially active");

    char context[1400] = {};
    appendDiagnosticsContext(context, sizeof context);

    char noteBuf[24 * 1024] = {};
    const std::size_t noteLen = copyCrashNotes(noteBuf, sizeof noteBuf);

    std::ostringstream out;
    SYSTEMTIME now{};
    GetLocalTime(&now);

    out << "Milly - Freeze Report\r\n"
        << "Time: ";
    {
        char tb[48];
        std::snprintf(tb, sizeof tb, "%04u-%02u-%02u %02u:%02u:%02u",
                      now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
        out << tb << "\r\n";
    }
    out << context << "\r\n"
        << "Freeze duration until detection: " << static_cast<unsigned long long>(freezeDurationMs) << " ms\r\n"
        << "Freeze type: " << kind << " (CPU time in 500 ms: " << static_cast<int>(cpuDeltaMs + 0.5) << " ms)\r\n\r\n";

    auto writeSample = [&](const char* title, const DWORD64* frames, int count) {
        out << title << " (" << count << " frames, innermost first):\r\n";
        if (count <= 0) {
            out << "  (no stack trace available)\r\n";
            return;
        }
        for (int i = 0; i < count; ++i) {
            char addrBuf[320] = {};
            formatAddressWithSymbol(static_cast<std::uint64_t>(frames[i]), addrBuf, sizeof addrBuf);
            char nr[16];
            std::snprintf(nr, sizeof nr, "  %2d  ", i);
            out << nr << addrBuf << "\r\n";
        }
    };

    writeSample("Sample 1", frames1, n1);
    out << "\r\n";
    writeSample("Sample 2 (+500 ms)", frames2, n2);
    out << "\r\nRecent log lines:\r\n";
    if (noteLen > 0) out.write(noteBuf, static_cast<std::streamsize>(noteLen));
    out << "\r\n";

    const std::string rawText = out.str();
    const std::string clean = anonymizeDiagnosticsText(rawText);

    char timeStem[32];
    std::snprintf(timeStem, sizeof timeStem, "%04u-%02u-%02u_%02u%02u%02u",
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);

    // 1. Write local readable file in report directory.
    createDirRecursiveA(g_reportDir);
    {
        char localPath[MAX_PATH + 64];
        std::snprintf(localPath, sizeof localPath, "%s\\freeze_%s.txt", g_reportDir, timeStem);
        std::ofstream f(localPath, std::ios::binary | std::ios::trunc);
        if (f) {
            f << "\xEF\xBB\xBF" << clean;
        }
    }

    // 2. Create outbox file for anonymous upload (only when diagnostics upload is allowed).
    if (diagnosticsUploadAllowed() && g_outboxDir[0]) {
        createDirRecursiveA(g_outboxDir);
        char outPath[MAX_PATH + 64];
        std::snprintf(outPath, sizeof outPath, "%s\\freeze_%s_%s.txt", g_outboxDir, timeStem, g_sessionId);
        std::ofstream f(outPath, std::ios::binary | std::ios::trunc);
        if (f) {
            f << "type=freeze\n"
              << "version=" << buildVersionText() << "\n"
              << "session=" << g_sessionId << "\n"
              << "---\n"
              << clean;
        }
        sendPendingDiagnosticsAsync();
    }

    // Remove session marker so a subsequent Task Manager kill does not generate a second report.
    removeSessionMarkerInternal();
}

DWORD WINAPI watchdogThreadProc(LPVOID) {
    int reportsInSession = 0;
    ULONGLONG cooldownUntilMs = 0;
    ULONGLONG lastSeenHeartbeatMs = g_heartbeatMs.load();
    ULONGLONG stalledSinceMs = GetTickCount64();

    while (!g_watchdogStop.load()) {
        const DWORD waitRes = WaitForSingleObject(g_stopEvent, 250);
        if (waitRes == WAIT_OBJECT_0 || g_watchdogStop.load()) break;

        const ULONGLONG nowMs = GetTickCount64();
        const ULONGLONG currentHeartbeat = g_heartbeatMs.load();
        if (currentHeartbeat != lastSeenHeartbeatMs) {
            lastSeenHeartbeatMs = currentHeartbeat;
            stalledSinceMs = currentHeartbeat;
            continue;
        }

        // Pause during debugger, active crash report, modal dialogs, or window drag / system menu.
        if (IsDebuggerPresent() || isCrashReportActive() || g_pauseDepth.load() > 0) {
            stalledSinceMs = nowMs;
            continue;
        }
        GUITHREADINFO gti{};
        gti.cbSize = sizeof gti;
        if (g_mainThreadId != 0 && GetGUIThreadInfo(g_mainThreadId, &gti) &&
            (gti.flags & (GUI_INMOVESIZE | GUI_INMENUMODE)) != 0) {
            stalledSinceMs = nowMs;
            continue;
        }

        if (reportsInSession >= MAX_FREEZE_PER_SESSION || nowMs < cooldownUntilMs) {
            continue;
        }

        const int baseThreshold = std::max(g_freezeThresholdMs.load(), 200);
        const int threshold = (baseThreshold >= 4000 && g_loadingMode.load())
                                  ? std::max(baseThreshold * 3, 25000)
                                  : baseThreshold;
        const ULONGLONG diffMs = (nowMs >= stalledSinceMs) ? (nowMs - stalledSinceMs) : 0ULL;
        if (diffMs < static_cast<ULONGLONG>(threshold)) continue;

        if (!g_mainThread) continue;

        DWORD64 frames1[MAX_STACK_FRAMES] = {};
        DWORD64 frames2[MAX_STACK_FRAMES] = {};
        int n1 = 0, n2 = 0;
        double cpu1 = 0.0, cpu2 = 0.0;

        if (!captureForeignThreadStack(g_mainThread, frames1, MAX_STACK_FRAMES, &n1, &cpu1)) {
            stalledSinceMs = GetTickCount64();
            continue;
        }

        const DWORD waitProbe = WaitForSingleObject(g_stopEvent, static_cast<DWORD>(FREEZE_PROBE_INTERVAL_MS));
        if (waitProbe == WAIT_OBJECT_0 || g_watchdogStop.load() || isCrashReportActive()) break;

        // Did the main thread resume during the 500 ms probe? Then it was only a brief hitch -> no freeze.
        if (g_heartbeatMs.load() != currentHeartbeat) {
            lastSeenHeartbeatMs = g_heartbeatMs.load();
            stalledSinceMs = GetTickCount64();
            continue;
        }

        captureForeignThreadStack(g_mainThread, frames2, MAX_STACK_FRAMES, &n2, &cpu2);
        const double cpuDeltaMs = std::max(0.0, cpu2 - cpu1);
        const ULONGLONG totalStalledMs = GetTickCount64() - stalledSinceMs;

        writeFreezeReport(totalStalledMs, cpuDeltaMs, frames1, n1, frames2, n2);
        ++reportsInSession;
        cooldownUntilMs = GetTickCount64() + FREEZE_COOLDOWN_MS;
        stalledSinceMs = GetTickCount64();
    }
    return 0;
}

std::string truncateForUpload(const std::string& text) {
    if (text.size() <= MAX_UPLOAD_REPORT_BYTES) return text;
    // Keep header/stacktrace at the start (~20 KB) and the newest tail of the log (~26 KB).
    const std::size_t headBytes = std::min<std::size_t>(20 * 1024, MAX_UPLOAD_REPORT_BYTES / 2);
    const std::size_t tailBytes = MAX_UPLOAD_REPORT_BYTES - headBytes - 64;
    std::string truncated = text.substr(0, headBytes);
    truncated += "\n... [older lines truncated] ...\n";
    truncated += text.substr(text.size() - tailBytes);
    return truncated;
}

bool isFileOlderThan14Days(const std::filesystem::path& p) {
    std::error_code ec;
    const auto ftime = std::filesystem::last_write_time(p, ec);
    if (ec) return false;
    const auto now = std::filesystem::file_time_type::clock::now();
    const auto age = now - ftime;
    return age > std::chrono::hours(24 * 14);
}

void rotateSentDir(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(dir, ec)) return;
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (entry.is_regular_file(ec) && entry.path().extension() == ".txt") {
            files.push_back(entry.path());
        }
    }
    if (static_cast<int>(files.size()) <= MAX_SENT_KEEP) return;
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });
    const std::size_t toDelete = files.size() - static_cast<std::size_t>(MAX_SENT_KEEP);
    for (std::size_t i = 0; i < toDelete; ++i) fs::remove(files[i], ec);
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void initDiagnostics(const DiagnosticsConfig& config) {
    detectSystemBaseOnce();
    if (!g_dbgHelpLockReady) {
        InitializeCriticalSection(&g_dbgHelpLock);
        g_dbgHelpLockReady = true;
    }
    safeCopy(g_reportDir, sizeof g_reportDir,
             config.reportDir.empty() ? "output" : config.reportDir.c_str());
    safeCopy(g_outboxDir, sizeof g_outboxDir,
             config.outboxDir.empty() ? "output\\diagnostics_outbox" : config.outboxDir.c_str());
    safeCopy(g_sentDir, sizeof g_sentDir,
             config.sentDir.empty() ? "output\\diagnostics_sent" : config.sentDir.c_str());
    safeCopy(g_apiUrl, sizeof g_apiUrl, config.apiUrl.c_str());
    g_uploadAllowed.store(config.uploadAllowed);
    g_freezeThresholdMs.store(std::max(config.freezeThresholdMs, 200));
    g_heartbeatMs.store(GetTickCount64());
}

void setDiagnosticsUploadAllowed(bool allowed) {
    g_uploadAllowed.store(allowed);
}

void setDiagnosticsVersion(const std::string& version, const std::string& appName, unsigned protocol) {
    detectSystemBaseOnce();
    safeCopy(g_versionStr, sizeof g_versionStr, version.empty() ? "dev" : version.c_str());
    safeCopy(g_appStr, sizeof g_appStr, appName.empty() ? "milly.exe" : appName.c_str());
    g_protocolVersion = protocol;
}

void updateDiagnosticsSystem(const std::string& gpu, const std::string& opengl, const std::string& graphicsShort) {
    safeCopy(g_gpuStr, sizeof g_gpuStr, gpu.empty() ? "unknown" : gpu.c_str());
    safeCopy(g_openglStr, sizeof g_openglStr, opengl.empty() ? "unknown" : opengl.c_str());
    safeCopy(g_graphicsStr, sizeof g_graphicsStr, graphicsShort.c_str());
}

void watchdogPhase(const char* phase) {
    if (phase) g_phase.store(phase, std::memory_order_relaxed);
}

void watchdogHeartbeat(const char* phase, const char* scene, const char* mode, int wave, std::uint64_t tick,
                       int enemies, float frameMs, bool focused, bool minimized) {
    if (phase) g_phase.store(phase, std::memory_order_relaxed);
    if (scene) g_scene.store(scene, std::memory_order_relaxed);
    if (mode) g_mode.store(mode, std::memory_order_relaxed);
    g_wave.store(wave, std::memory_order_relaxed);
    g_tick.store(tick, std::memory_order_relaxed);
    g_enemies.store(enemies, std::memory_order_relaxed);
    g_frameMsX100.store(static_cast<int>(frameMs * 100.0f), std::memory_order_relaxed);
    g_focused.store(focused, std::memory_order_relaxed);
    g_minimized.store(minimized, std::memory_order_relaxed);
    g_heartbeatMs.store(GetTickCount64(), std::memory_order_release);
}

void setWatchdogLoadingMode(bool active) {
    g_loadingMode.store(active);
    g_heartbeatMs.store(GetTickCount64(), std::memory_order_release);
}

WatchdogPauseGuard::WatchdogPauseGuard() {
    g_pauseDepth.fetch_add(1);
    g_heartbeatMs.store(GetTickCount64(), std::memory_order_release);
}

WatchdogPauseGuard::~WatchdogPauseGuard() {
    g_heartbeatMs.store(GetTickCount64(), std::memory_order_release);
    g_pauseDepth.fetch_sub(1);
}

void startFreezeWatchdog() {
    detectSystemBaseOnce();
    if (g_watchdogThread != nullptr) return;
    initSymbolsOnce();

    g_mainThreadId = GetCurrentThreadId();
    HANDLE dup = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &dup,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0)) {
        return;
    }
    g_mainThread = dup;
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_stopEvent) {
        CloseHandle(g_mainThread);
        g_mainThread = nullptr;
        return;
    }
    g_watchdogStop.store(false);
    g_heartbeatMs.store(GetTickCount64());
    g_watchdogThread = CreateThread(nullptr, 0, watchdogThreadProc, nullptr, 0, nullptr);
    if (!g_watchdogThread) {
        CloseHandle(g_stopEvent);
        CloseHandle(g_mainThread);
        g_stopEvent = nullptr;
        g_mainThread = nullptr;
    }
}

void stopFreezeWatchdog() {
    if (g_watchdogThread) {
        g_watchdogStop.store(true);
        if (g_stopEvent) SetEvent(g_stopEvent);
        WaitForSingleObject(g_watchdogThread, 3000);
        CloseHandle(g_watchdogThread);
        g_watchdogThread = nullptr;
    }
    if (g_stopEvent) {
        CloseHandle(g_stopEvent);
        g_stopEvent = nullptr;
    }
    if (g_mainThread) {
        CloseHandle(g_mainThread);
        g_mainThread = nullptr;
    }

    // Cleanly join any background upload still running.
    std::thread joinThread;
    {
        std::lock_guard<std::mutex> lock(g_uploadMutex);
        if (g_uploadThread.joinable()) joinThread = std::move(g_uploadThread);
    }
    if (joinThread.joinable()) joinThread.join();
}

void checkPreviousSessionAndMarkStart() {
    detectSystemBaseOnce();
    namespace fs = std::filesystem;
    createDirRecursiveA(g_reportDir);
    const fs::path markerPath = fs::path(g_reportDir) / "session_active.txt";

    std::error_code ec;
    if (fs::exists(markerPath, ec)) {
        std::ifstream in(markerPath, std::ios::binary);
        DWORD oldPid = 0;
        std::string oldStart, oldSession = "00000000", oldVersion = "unknown";
        std::string line;
        while (std::getline(in, line)) {
            const std::size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = trim(line.substr(0, eq));
            const std::string v = trim(line.substr(eq + 1));
            if (k == "pid") oldPid = static_cast<DWORD>(std::strtoul(v.c_str(), nullptr, 10));
            else if (k == "start_utc") oldStart = v;
            else if (k == "session") oldSession = v;
            else if (k == "version") oldVersion = v;
        }
        in.close();

        if (!isPidLiveMilly(oldPid)) {
            const auto markerTime = fs::last_write_time(markerPath, ec);
            bool hasMatchingReport = false;
            if (!ec) {
                for (const auto& entry : fs::directory_iterator(g_reportDir, ec)) {
                    if (ec) break;
                    if (!entry.is_regular_file(ec)) continue;
                    const std::string name = entry.path().filename().string();
                    const bool isReport = name.rfind("crash_", 0) == 0 || name.rfind("freeze_", 0) == 0 ||
                                          name.rfind("exception_", 0) == 0;
                    if (!isReport || entry.path().extension() != ".txt") continue;
                    const auto bTime = fs::last_write_time(entry.path(), ec);
                    if (!ec && bTime + std::chrono::seconds(2) >= markerTime) {
                        hasMatchingReport = true;
                        break;
                    }
                }
            }

            if (!hasMatchingReport) {
                createDirRecursiveA(g_outboxDir);
                SYSTEMTIME st{};
                GetLocalTime(&st);
                char outPath[MAX_PATH + 64];
                std::snprintf(outPath, sizeof outPath, "%s\\unexpected_exit_%04u-%02u-%02u_%02u%02u%02u_%s.txt",
                              g_outboxDir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                              oldSession.c_str());

                char context[1400] = {};
                appendDiagnosticsContext(context, sizeof context);

                std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
                if (out) {
                    out << "type=unexpected_exit\n"
                        << "version=" << oldVersion << "\n"
                        << "session=" << oldSession << "\n"
                        << "---\n"
                        << "Milly - Unexpected Session Exit (without crash report)\r\n"
                        << "Previous session ID: " << oldSession << "\r\n"
                        << "Previous session start (UTC): " << (oldStart.empty() ? "unknown" : oldStart) << "\r\n"
                        << "Possible causes: GPU driver reset (TDR), __fastfail, stack corruption, or Task Manager.\r\n\r\n"
                        << "Current system:\r\n"
                        << context << "\r\n";
                }
            }
        }
    }

    SYSTEMTIME utc{};
    GetSystemTime(&utc);
    char utcStr[32];
    std::snprintf(utcStr, sizeof utcStr, "%04u-%02u-%02uT%02u:%02u:%02uZ",
                  utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond);
    std::ofstream marker(markerPath, std::ios::binary | std::ios::trunc);
    if (marker) {
        marker << "pid=" << static_cast<unsigned long>(GetCurrentProcessId()) << "\n"
               << "start_utc=" << utcStr << "\n"
               << "session=" << g_sessionId << "\n"
               << "version=" << buildVersionText() << "\n";
        g_sessionStarted.store(true);
    }
}

void finishDiagnosticsSessionClean() {
    if (g_sessionStarted.exchange(false)) {
        removeSessionMarkerInternal();
    }
}

void sendPendingDiagnosticsAsync() {
    if (!g_uploadAllowed.load() || g_apiUrl[0] == '\0') return;
    if (g_uploadRunning.exchange(true)) return;

    const std::string outbox = g_outboxDir;
    const std::string api = g_apiUrl;

    std::lock_guard<std::mutex> lock(g_uploadMutex);
    if (g_uploadThread.joinable()) g_uploadThread.join();
    g_uploadThread = std::thread([outbox, api]() {
        (void)sendPendingDiagnosticsSync(outbox, api);
        g_uploadRunning.store(false);
    });
}

bool sendPendingDiagnosticsSync(const std::string& outboxDir, const std::string& apiUrl) {
    namespace fs = std::filesystem;
    if (outboxDir.empty() || apiUrl.empty()) return false;
    std::error_code ec;
    if (!fs::exists(outboxDir, ec)) return true;

    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(outboxDir, ec)) {
        if (ec) break;
        if (entry.is_regular_file(ec) && entry.path().extension() == ".txt") {
            files.push_back(entry.path());
        }
    }
    if (files.empty()) return true;

    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });

    const fs::path sentPath =
        g_sentDir[0] ? fs::path(g_sentDir)
                     : (fs::path(outboxDir).parent_path() / "diagnostics_sent");
    bool allOk = true;
    int sentCount = 0;

    for (const fs::path& path : files) {
        if (sentCount >= 10) break;
        if (isFileOlderThan14Days(path)) {
            fs::remove(path, ec);
            continue;
        }

        std::ifstream in(path, std::ios::binary);
        if (!in) continue;
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();

        std::string type = "crash";
        std::string version = "unknown";
        std::string session = "00000000";
        std::string report = content;

        const std::size_t sep = content.find("\n---\n");
        const std::size_t sepCr = (sep == std::string::npos) ? content.find("\r\n---\r\n") : sep;
        if (sepCr != std::string::npos) {
            const std::size_t offset = (sep != std::string::npos) ? 5 : 7;
            std::istringstream header(content.substr(0, sepCr));
            std::string line;
            while (std::getline(header, line)) {
                const std::size_t eq = line.find('=');
                if (eq == std::string::npos) continue;
                const std::string k = trim(line.substr(0, eq));
                const std::string v = trim(line.substr(eq + 1));
                if (k == "type" && !v.empty()) type = v;
                else if (k == "version" && !v.empty()) version = v;
                else if (k == "session" && !v.empty()) session = v;
            }
            report = content.substr(sepCr + offset);
        }

        std::string clean = anonymizeDiagnosticsText(report);
        clean = truncateForUpload(clean);
        if (clean.empty()) {
            fs::remove(path, ec);
            continue;
        }

        const std::string body = "{\"type\":\"" + jsonEscape(type) + "\",\"version\":\"" + jsonEscape(version) +
                                 "\",\"session\":\"" + jsonEscape(session) + "\",\"report\":\"" + jsonEscape(clean) +
                                 "\"}";
        // Strictly anonymous: never send a Bearer token!
        const HttpResponse resp = httpRequest(apiUrl, "POST", "/api/diagnostics", body, "");
        if (resp.connected && resp.statusCode == 200) {
            std::unordered_map<std::string, std::string> fields;
            if (jsonParseFlat(resp.body, fields) && fields["ok"] == "true") {
                fs::create_directories(sentPath, ec);
                const fs::path dest = sentPath / path.filename();
                std::ofstream copy(dest, std::ios::binary | std::ios::trunc);
                if (copy) copy.write(content.data(), static_cast<std::streamsize>(content.size()));
                copy.close();
                fs::remove(path, ec);
                rotateSentDir(sentPath);
                ++sentCount;
                continue;
            }
        }
        if (resp.connected && (resp.statusCode == 400 || resp.statusCode == 413)) {
            fs::remove(path, ec);
            continue;
        }
        allOk = false;
        break; // Offline, timeout, 429, or 5xx -> retry on next launch.
    }
    return allOk;
}

void reportException(const char* source, const char* message) {
    detectSystemBaseOnce();
    char context[1400] = {};
    appendDiagnosticsContext(context, sizeof context);

    char noteBuf[24 * 1024] = {};
    const std::size_t noteLen = copyCrashNotes(noteBuf, sizeof noteBuf);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    std::ostringstream out;
    out << "Milly - Exception Report\r\n";
    char tb[48];
    std::snprintf(tb, sizeof tb, "Time: %04u-%02u-%02u %02u:%02u:%02u\r\n",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    out << tb << context << "\r\n"
        << "Source: " << (source ? source : "unknown") << "\r\n"
        << "Message: " << (message ? message : "(none)") << "\r\n\r\n"
        << "Recent log lines:\r\n";
    if (noteLen > 0) out.write(noteBuf, static_cast<std::streamsize>(noteLen));
    out << "\r\n";

    const std::string clean = anonymizeDiagnosticsText(out.str());
    char stem[32];
    std::snprintf(stem, sizeof stem, "%04u-%02u-%02u_%02u%02u%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    createDirRecursiveA(g_reportDir);
    {
        char localPath[MAX_PATH + 64];
        std::snprintf(localPath, sizeof localPath, "%s\\exception_%s.txt", g_reportDir, stem);
        std::ofstream f(localPath, std::ios::binary | std::ios::trunc);
        if (f) f << "\xEF\xBB\xBF" << clean;
    }

    removeSessionMarkerInternal();

    if (diagnosticsUploadAllowed() && g_outboxDir[0]) {
        createDirRecursiveA(g_outboxDir);
        char outPath[MAX_PATH + 64];
        std::snprintf(outPath, sizeof outPath, "%s\\exception_%s_%s.txt", g_outboxDir, stem, g_sessionId);
        std::ofstream f(outPath, std::ios::binary | std::ios::trunc);
        if (f) {
            f << "type=exception\n"
              << "version=" << buildVersionText() << "\n"
              << "session=" << g_sessionId << "\n"
              << "---\n"
              << clean;
        }
        (void)sendPendingDiagnosticsSync(g_outboxDir, g_apiUrl);
    }
}

void appendDiagnosticsContext(char* dest, std::size_t size) {
    if (!dest || size == 0) return;
    detectSystemBaseOnce();

    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);

    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    const BOOL hasRam = GlobalMemoryStatusEx(&ms);
    const unsigned long long ramTotalMb =
        hasRam ? static_cast<unsigned long long>(ms.ullTotalPhys / (1024ULL * 1024ULL)) : 0ULL;
    const unsigned long long ramFreeMb =
        hasRam ? static_cast<unsigned long long>(ms.ullAvailPhys / (1024ULL * 1024ULL)) : 0ULL;

    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof pmc;
    const BOOL hasProc = GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc);
    const unsigned long long procMb =
        hasProc ? static_cast<unsigned long long>(pmc.WorkingSetSize / (1024ULL * 1024ULL)) : 0ULL;

    const char* phase = g_phase.load(std::memory_order_relaxed);
    const char* scene = g_scene.load(std::memory_order_relaxed);
    const char* mode = g_mode.load(std::memory_order_relaxed);
    const int wave = g_wave.load(std::memory_order_relaxed);
    const std::uint64_t tick = g_tick.load(std::memory_order_relaxed);
    const int enemies = g_enemies.load(std::memory_order_relaxed);
    const int frameMsX100 = g_frameMsX100.load(std::memory_order_relaxed);
    const bool focused = g_focused.load(std::memory_order_relaxed);
    const bool minimized = g_minimized.load(std::memory_order_relaxed);

    std::snprintf(dest, size,
                  "Session: %s | Version: %s | PE: %s\r\n"
                  "System: %s | CPU cores: %lu | RAM: %llu MB free / %llu MB total | Process RAM: %llu MB\r\n"
                  "GPU: %s | OpenGL: %s%s%s\r\n"
                  "Context: Phase=%s | Scene=%s | Mode=%s | Wave=%d | Tick=%llu | Enemies=%d | Frame=%.2f ms | Focused=%s%s\r\n",
                  g_sessionId, g_versionStr, g_peInfoStr[0] ? g_peInfoStr : "?",
                  g_osStr, static_cast<unsigned long>(si.dwNumberOfProcessors),
                  ramFreeMb, ramTotalMb, procMb,
                  g_gpuStr, g_openglStr,
                  g_graphicsStr[0] ? " | Graphics: " : "", g_graphicsStr[0] ? g_graphicsStr : "",
                  phase ? phase : "?", scene ? scene : "?", mode ? mode : "?",
                  wave, static_cast<unsigned long long>(tick), enemies,
                  static_cast<double>(frameMsX100) / 100.0,
                  focused ? "yes" : "no", minimized ? " (minimized)" : "");
}

bool diagnosticsUploadAllowed() {
    return g_uploadAllowed.load() && g_apiUrl[0] != '\0';
}

void queueCrashReportAndSend(const char* localTextFile) {
    detectSystemBaseOnce();
    removeSessionMarkerInternal();

    if (!diagnosticsUploadAllowed() || !localTextFile || !localTextFile[0] || !g_outboxDir[0]) return;
    createDirRecursiveA(g_outboxDir);

    HANDLE in = CreateFileA(localTextFile, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (in == INVALID_HANDLE_VALUE) return;

    DWORD total = 0;
    while (total < sizeof(g_crashReadBuf) - 1) {
        DWORD n = 0;
        if (!ReadFile(in, g_crashReadBuf + total,
                      static_cast<DWORD>(sizeof(g_crashReadBuf) - 1 - total), &n, nullptr) ||
            n == 0) {
            break;
        }
        total += n;
    }
    CloseHandle(in);
    g_crashReadBuf[total] = '\0';

    // Strip UTF-8 BOM for the plain text body when uploading.
    const char* body = g_crashReadBuf;
    DWORD bodyLen = total;
    if (bodyLen >= 3 && static_cast<unsigned char>(body[0]) == 0xEF &&
        static_cast<unsigned char>(body[1]) == 0xBB && static_cast<unsigned char>(body[2]) == 0xBF) {
        body += 3;
        bodyLen -= 3;
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char outPath[MAX_PATH + 64];
    std::snprintf(outPath, sizeof outPath, "%s\\crash_%04u-%02u-%02u_%02u%02u%02u_%s.txt",
                  g_outboxDir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, g_sessionId);

    HANDLE out = CreateFileA(outPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out != INVALID_HANDLE_VALUE) {
        char header[512];
        const int headerLen = std::snprintf(header, sizeof header,
                                            "type=crash\nversion=%s | %s | v%u | %s\nsession=%s\n---\n",
                                            g_versionStr, g_appStr, g_protocolVersion,
                                            g_peInfoStr[0] ? g_peInfoStr : "?", g_sessionId);
        DWORD written = 0;
        if (headerLen > 0) WriteFile(out, header, static_cast<DWORD>(headerLen), &written, nullptr);
        if (bodyLen > 0) WriteFile(out, body, bodyLen, &written, nullptr);
        CloseHandle(out);
    }

    if (!diagnosticsUploadAllowed()) return;

    wchar_t exePath[MAX_PATH] = {};
    const DWORD exeLen = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (exeLen == 0 || exeLen >= MAX_PATH) return;

    wchar_t wOutbox[MAX_PATH] = {};
    wchar_t wUrl[256] = {};
    MultiByteToWideChar(CP_ACP, 0, g_outboxDir, -1, wOutbox, MAX_PATH);
    MultiByteToWideChar(CP_UTF8, 0, g_apiUrl, -1, wUrl, 256);

    wchar_t cmd[MAX_PATH * 2 + 512];
    std::swprintf(cmd, sizeof cmd / sizeof cmd[0],
                  L"\"%ls\" --send-diagnostics \"%ls\" --diagnostics-url \"%ls\"",
                  exePath, wOutbox, wUrl);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exePath, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr,
                       &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

bool initSymbolsOnce() {
    const int status = g_symStatus.load();
    if (status == 2) return true;
    int expected = 0;
    if (!g_symStatus.compare_exchange_strong(expected, 1)) {
        return g_symStatus.load() == 2;
    }
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    const BOOL ok = SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    g_symStatus.store(ok ? 2 : 0);
    return ok != FALSE;
}

void formatAddressWithSymbol(std::uint64_t address, char* dest, std::size_t size) {
    if (!dest || size == 0) return;
    if (isCrashReportActive()) {
        // Never wait on a potentially held lock during a crash; if free, resolve with PDB symbols.
        const bool lockTaken = g_dbgHelpLockReady && TryEnterCriticalSection(&g_dbgHelpLock);
        formatAddressNoLock(static_cast<DWORD64>(address), dest, size, lockTaken || !g_dbgHelpLockReady);
        if (lockTaken) LeaveCriticalSection(&g_dbgHelpLock);
        return;
    }
    if (g_dbgHelpLockReady) EnterCriticalSection(&g_dbgHelpLock);
    formatAddressNoLock(static_cast<DWORD64>(address), dest, size, true);
    if (g_dbgHelpLockReady) LeaveCriticalSection(&g_dbgHelpLock);
}

} // namespace milly
