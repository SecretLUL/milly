// Startup self-updater: queries the package server, downloads if needed, renders progress
// in the window, and applies the update. Rules (signature, checksums, staging) live in core/update.h.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace milly {

struct UpdateStartResult {
    bool restart = false;           // an update was applied: the application must restart now
    std::vector<std::string> log;   // lines for the log
};

// Only active in a package (package/manifest.txt); never in a developer's project directory.
// visible: draw progress into the window (false when hidden). errorSeconds: how long an error
// message stays visible before launching the previous version.
UpdateStartResult checkUpdateAtStartup(int fontCandidate, int accent, bool visible, double errorSeconds = 5.0);

// After an applied update: clean up moving-aside old files (package/old).
void cleanupAfterUpdate();

// Text for the version line in the main menu, empty outside a package.
std::string packageVersionText();

// Restarts this application with the same launch options plus `extraArg` (e.g. "--after-update").
// When `extraArg` is empty, any old "--after-update" is stripped so the self-updater runs on restart.
bool restartApplication(const char* extraArg);

// --- Single-instance protection (Windows mutex on normalized application directory) -------------------
// On self-restart, waits for the previous PID to exit completely before touching mutex and files.
void waitForParentProcess(std::uint32_t pid, int maxWaitMs = 10000);
// Prevents two simultaneous Milly instances from the same directory (e.g. during self-update) without
// blocking tests in other directories. With `waitForPrevious`, waits up to ~6 s for the old instance.
bool lockGameInstance(bool waitForPrevious);
void releaseGameInstance();
// Shows a clear warning dialog to the player (Windows MessageBox in Milly.exe, otherwise console).
void showNoticeDialog(const std::string& title, const std::string& text);

// --- Background update check & in-menu download while running ----------------------------------------
struct BackgroundUpdateStatus {
    bool isPackage = false;
    bool available = false;
    bool checking = false;
    bool downloading = false;
    bool readyToRestart = false; // update staged in package/new/done.txt -> restart applies immediately
    bool hasChecked = false;
    bool lastCheckOk = false;
    std::uint64_t localRevision = 0;
    std::uint64_t newRevision = 0;
    std::string newVersion;
    std::uint64_t downloadedBytes = 0;
    std::uint64_t totalBytes = 0;
    std::string error;
    bool protocolError = false;
};

// Non-blocking check every ~30 s (10 s on error) via lightweight UDP UpdateInfoRequest
// (only in a package with package/manifest.txt, and only when `checkAllowed` is true — e.g. main menu,
// lobby, after a round).
void updateBackgroundUpdater(bool checkAllowed);
// Triggers an immediate background check (e.g. manual button, returning to main menu, focus, opening co-op).
// `immediate = false` respects a short anti-spam cooldown (~5 s).
void requestUpdateCheck(bool immediate = true);
// Immediately marks an update as required (e.g. if the server rejects due to protocol version)
// and queries the latest revision immediately.
void notifyUpdateRequired(bool protocolError = true);
// Evaluates extra metadata from the HTTPS account API (/api/profil, /api/raeume, /api/ticket).
void notifyServerUpdateState(unsigned serverProtocol, std::uint64_t serverRevision, const std::string& serverVersion);
// Downloads and verifies the update directly from the running menu into package/new/ (with progress)
// and then restarts cleanly.
void startInMenuUpdateDownload();
void cancelInMenuUpdateDownload();
BackgroundUpdateStatus backgroundUpdateStatus();
void requestUpdateRestart();
bool consumeUpdateRestartRequest();
void shutdownBackgroundUpdate();

// --- Publishing tools (owner PC only) ----------------------------------------------------------------
// Generates a keypair: secret key in secretFile (never overwritten), public key as a C++ header.
// Returns exit code (0 = success).
int toolGenerateUpdateKey(const std::string& secretFile, const std::string& headerFile);
// Turns a game directory into a package: writes manifest (package/manifest.txt) and signs it (manifest.sig).
int toolSignPackage(const std::string& dir, const std::string& secretFile, unsigned long long revision,
                    const std::string& version);

} // namespace milly
