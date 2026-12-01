// Crash & freeze watchdog as well as anonymous diagnostics upload (M6).
// Header stays free of <windows.h> so it can be included alongside raylib.h without conflicts.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace milly {

struct DiagnosticsConfig {
    std::string reportDir;  // e.g. "output" (or test output directory)
    std::string outboxDir;  // e.g. "output/diagnose_ausgang"
    std::string sentDir;    // e.g. "output/diagnose_gesendet"
    std::string apiUrl;     // e.g. "https://milly-api.example.com"
    bool uploadAllowed = false;
    int freezeThresholdMs = 8000;
};

void initDiagnostics(const DiagnosticsConfig& config);
void setDiagnosticsUploadAllowed(bool allowed);
void setDiagnosticsVersion(const std::string& version, const std::string& appName, unsigned protocol);
void updateDiagnosticsSystem(const std::string& gpu, const std::string& opengl, const std::string& graphicsShort);

// Lock-free phase and heartbeat tracking for crash & freeze reports.
// Passed const char* pointers must be static string literals.
void watchdogPhase(const char* phase);
void watchdogHeartbeat(const char* phase, const char* scene, const char* mode, int wave, std::uint64_t tick,
                       int enemies, float frameMs, bool focused, bool minimized);
void setWatchdogLoadingMode(bool active);

// Pauses freeze detection during blocking system dialogs (e.g. MessageBox).
struct WatchdogPauseGuard {
    WatchdogPauseGuard();
    ~WatchdogPauseGuard();
    WatchdogPauseGuard(const WatchdogPauseGuard&) = delete;
    WatchdogPauseGuard& operator=(const WatchdogPauseGuard&) = delete;
};

void startFreezeWatchdog();
void stopFreezeWatchdog();

// Detects hard previous-session aborts without SEH via sitzung_aktiv.txt and marks the current start.
void checkPreviousSessionAndMarkStart();
void finishDiagnosticsSessionClean();

// Sends anonymous reports from the outbox directory to POST /api/diagnose (without Bearer token).
void sendPendingDiagnosticsAsync();
bool sendPendingDiagnosticsSync(const std::string& outboxDir, const std::string& apiUrl);

// Generates an anonymous report on uncaught C++ exception in millyMain.
void reportException(const char* source, const char* message);

// --- Internal helpers for client/message_win.cpp ---
void appendDiagnosticsContext(char* dest, std::size_t size);
bool diagnosticsUploadAllowed();
void queueCrashReportAndSend(const char* localTextFile);
bool initSymbolsOnce();
void formatAddressWithSymbol(std::uint64_t address, char* dest, std::size_t size);

} // namespace milly
