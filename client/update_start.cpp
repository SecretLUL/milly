#include "client/update_start.h"

// Core first: raylib defines its own names afterwards (e.g. PI) that would otherwise collide with core/math.h.
#include "core/update.h"

#include "client/loading_screen.h"
#include "client/text.h"
#include "client/update_key.h"

#include <raylib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <thread>

namespace milly {

namespace {

PublicKey gamePublicKey() {
    PublicKey s{};
    std::copy(std::begin(UPDATE_PUBLIC_KEY), std::end(UPDATE_PUBLIC_KEY), s.begin());
    return s;
}

bool isKeyEmpty(const PublicKey& s) {
    return std::all_of(s.begin(), s.end(), [](std::uint8_t b) { return b == 0; });
}

std::string megabytes(std::uint64_t bytes) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", static_cast<double>(bytes) / (1024.0 * 1024.0));
    for (char& c : text) {
        if (c == '.') c = ',';
    }
    return text;
}

} // namespace

std::string packageVersionText() {
    const PackageInfo info = readPackageInfo(".");
    if (!info.isPackage) return "";
    return Tw("Version ") + (info.version.empty() ? std::to_string(info.revision) : info.version);
}

void cleanupAfterUpdate() {
    cleanupUpdateFiles(".");
}

UpdateStartResult checkUpdateAtStartup(int fontCandidate, int accent, bool visible, double errorSeconds) {
    UpdateStartResult result;
    auto note = [&](const std::string& line) { result.log.push_back(line); };
    const PackageInfo pkg = readPackageInfo(".");
    if (!pkg.isPackage) {
        note("Update: off (this directory is not a release package)");
        return result;
    }
    const PublicKey key = gamePublicKey();
    if (isKeyEmpty(key)) {
        note("Update: off (no verification key embedded in this build)");
        return result;
    }
    cleanupUpdateFiles("."); // Leftovers from the previous update
    LoadingScreen screen(fontCandidate, accent);
    auto show = [&](const char* text, float ratio = -1.0f, const char* subtext = nullptr) {
        if (visible) screen.draw(text, ratio, subtext);
    };
    // Keep error message visible briefly (key or click skips), then launch the previous version.
    auto showError = [&](const std::string& reason) {
        note("Update FAILED: " + reason);
        if (!visible) return;
        const double until = GetTime() + errorSeconds;
        while (GetTime() < until && !WindowShouldClose()) {
            screen.draw(T("startup.update_failed_the_game_will", "Update failed – the game will start with the previous version."), -1.0f, Tw(reason).c_str());
            if (GetKeyPressed() != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) break;
            WaitTime(0.02);
        }
    };
    auto apply = [&]() {
        show(T("startup.setting_up_update", "Setting up update …"));
        std::string error;
        std::vector<std::string> changed;
        if (!applyPendingUpdate(".", key, &error, &changed)) {
            showError(error);
            return false;
        }
        const PackageInfo after = readPackageInfo(".");
        note("Update applied: revision " + std::to_string(pkg.revision) + " -> " + std::to_string(after.revision) + " (" +
             after.version + "), " + std::to_string(changed.size()) + " files replaced");
        result.restart = true;
        return true;
    };

    // If a downloaded update is still staged from last time (e.g. PC shut down mid-setup), apply it first.
    if (hasPendingUpdate(".")) {
        note("Update: a downloaded update is staged from the previous launch");
        if (apply()) return result;
    }

    UpdateJob job;
    job.server = pkg.server;
    job.port = pkg.port;
    job.root = ".";
    job.publicKey = key;
    UpdateProgress progress;
    UpdateReport report;
    const auto start = std::chrono::steady_clock::now();
    std::thread worker([&]() { report = downloadUpdate(job, progress); });
    while (progress.phase.load() != UpdateProgress::Done) {
        if (!visible) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        const int phase = progress.phase.load();
        if (phase == UpdateProgress::Downloading) {
            const std::uint64_t total = progress.total.load(), downloaded = progress.downloaded.load();
            const float ratio = total > 0 ? static_cast<float>(static_cast<double>(downloaded) / static_cast<double>(total)) : 1.0f;
            const std::string text = Tf("startup.downloading_update", "Downloading update … {0} %", {std::to_string(static_cast<int>(ratio * 100.0f))});
            const std::string sub =
                Tf("startup.of_mb_esc_skips_the", "{0} of {1} MB  ·  Esc skips the update", {megabytes(downloaded), megabytes(total)});
            screen.draw(text.c_str(), ratio, sub.c_str());
        } else if (phase == UpdateProgress::Checking) {
            screen.draw(T("startup.update_found_checking_files", "Update found – checking files …"));
        } else {
            screen.draw(T("startup.checking_for_updates", "Checking for updates …"));
        }
        if (IsKeyPressed(KEY_ESCAPE) || WindowShouldClose()) progress.cancel.store(true);
        WaitTime(0.016);
    }
    worker.join();
    const double duration = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    char line[512];
    using Result = UpdateReport::Result;
    switch (report.result) {
    case Result::UpToDate:
        std::snprintf(line, sizeof line, "Update: up to date (revision %llu, server %s:%d has %llu; %.2f s)",
                      static_cast<unsigned long long>(report.oldRevision), pkg.server.c_str(), static_cast<int>(pkg.port),
                      static_cast<unsigned long long>(report.newRevision), duration);
        note(line);
        break;
    case Result::NoService:
        std::snprintf(line, sizeof line, "Update: not checked (%s; server %s:%d; %.2f s)", report.message.c_str(),
                      pkg.server.c_str(), static_cast<int>(pkg.port), duration);
        note(line);
        break;
    case Result::Cancelled:
        note("Update: skipped (Esc). The game will start with the previous version.");
        break;
    case Result::Failed:
        showError(report.message);
        break;
    case Result::Ready:
        std::snprintf(line, sizeof line, "Update downloaded: revision %llu -> %llu (%s), %d files (%s MB) in %.2f s, %d unchanged",
                      static_cast<unsigned long long>(report.oldRevision), static_cast<unsigned long long>(report.newRevision),
                      report.newVersion.c_str(), report.filesDownloaded, megabytes(report.bytesDownloaded).c_str(), duration,
                      report.filesUnchanged);
        note(line);
        apply();
        break;
    }
    return result;
}

// --- Background update check & in-menu download while running ----------------------------------------
namespace {

struct BackgroundUpdateState {
    std::mutex lock;
    BackgroundUpdateStatus status;
    bool restartRequested = false;
    bool packageChecked = false;
    bool isPackage = false;
    PackageInfo pkg;
    bool started = false;
    bool checkRequested = false;
    std::chrono::steady_clock::time_point lastCheck{};
    std::atomic<bool> running{false};
    std::atomic<bool> stop{false};
    std::thread worker;

    std::atomic<bool> downloadRunning{false};
    UpdateProgress downloadProgress;
    std::thread downloadWorker;
};

BackgroundUpdateState& bgState() {
    static BackgroundUpdateState s;
    return s;
}

void initPackageLocked(BackgroundUpdateState& s) {
    if (s.packageChecked) return;
    s.packageChecked = true;
    s.pkg = readPackageInfo(".");
    s.isPackage = s.pkg.isPackage && !s.pkg.server.empty();
    s.status.isPackage = s.isPackage;
    s.status.localRevision = s.pkg.revision;
    s.lastCheck = std::chrono::steady_clock::now();
    s.started = true;
    if (s.isPackage && hasPendingUpdate(".")) {
        s.status.available = true;
        s.status.readyToRestart = true;
    }
}

} // namespace

void updateBackgroundUpdater(bool checkAllowed) {
    BackgroundUpdateState& s = bgState();
    if (s.stop.load()) return;

    // Join finished worker threads without blocking the main thread.
    if (!s.running.load() && s.worker.joinable()) {
        s.worker.join();
    }
    if (!s.downloadRunning.load() && s.downloadWorker.joinable()) {
        s.downloadWorker.join();
    }
    if (!checkAllowed || s.running.load() || s.downloadRunning.load()) return;

    PackageInfo local;
    {
        std::lock_guard<std::mutex> lock(s.lock);
        initPackageLocked(s);
        if (!s.isPackage) return;
        const bool forced = s.checkRequested;
        // If an update revision is already known (and no manual/protocol request is pending), stop polling.
        if (!forced && s.status.available && s.status.newRevision > 0 && !s.status.protocolError) return;
        const auto now = std::chrono::steady_clock::now();
        // Normal menu interval: 30 s; retry sooner (10 s) after a failed attempt.
        const auto interval = (s.status.hasChecked && !s.status.lastCheckOk) ? std::chrono::seconds(10)
                                                                            : std::chrono::seconds(30);
        if (!forced && s.started && (now - s.lastCheck) < interval) return;
        s.checkRequested = false;
        s.lastCheck = now;
        s.status.checking = true;
        local = s.pkg;
    }

    s.running.store(true);
    s.worker = std::thread([local]() {
        BackgroundUpdateState& bs = bgState();
        using Clock = std::chrono::steady_clock;
        using Ms = std::chrono::milliseconds;
        bool reachable = false;
        bool hasInfo = false;
        PacketUpdateInfo info;

        NetClient net;
        if (net.connect(local.server, local.port, nullptr)) {
            std::vector<NetClient::Message> inbox;
            bool connected = false, disconnected = false;
            auto until = Clock::now() + Ms(3500);
            while (!connected && !disconnected && !bs.stop.load() && Clock::now() < until) {
                net.pollWait(inbox, 20);
                for (const NetClient::Message& m : inbox) {
                    if (m.kind == NetClient::Message::Kind::Connected) connected = true;
                    if (m.kind == NetClient::Message::Kind::Disconnected) disconnected = true;
                }
            }
            if (connected && !bs.stop.load()) {
                reachable = true;
                net.send(packUpdateInfoRequest(), true);
                until = Clock::now() + Ms(3000);
                while (!hasInfo && !disconnected && !bs.stop.load() && Clock::now() < until) {
                    net.pollWait(inbox, 20);
                    for (const NetClient::Message& m : inbox) {
                        if (m.kind == NetClient::Message::Kind::Disconnected) disconnected = true;
                        if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::UpdateInfo) {
                            hasInfo = unpackUpdateInfo(m.data.data(), m.data.size(), info);
                        }
                    }
                }
            }
            net.disconnect();
        }

        if (!bs.stop.load()) {
            std::lock_guard<std::mutex> lock(bs.lock);
            bs.status.checking = false;
            bs.status.hasChecked = true;
            bs.status.lastCheckOk = reachable && hasInfo;
            if (hasInfo && info.available && info.revision > local.revision) {
                bs.status.available = true;
                bs.status.newRevision = info.revision;
                bs.status.newVersion = info.version;
            } else if (hasInfo && info.available && info.revision <= local.revision && !bs.status.protocolError) {
                if (hasPendingUpdate(".")) {
                    bs.status.available = true;
                    bs.status.readyToRestart = true;
                } else {
                    bs.status.available = false;
                    bs.status.readyToRestart = false;
                }
            }
        }
        bs.running.store(false);
    });
}

void requestUpdateCheck(bool immediate) {
    BackgroundUpdateState& s = bgState();
    if (s.stop.load()) return;
    std::lock_guard<std::mutex> lock(s.lock);
    initPackageLocked(s);
    if (!s.isPackage) return;
    if (s.running.load() || s.downloadRunning.load()) return;
    const auto now = std::chrono::steady_clock::now();
    if (!immediate && s.started && (now - s.lastCheck) < std::chrono::seconds(5)) return;
    s.checkRequested = true;
    if (immediate) s.status.error.clear();
}

void notifyUpdateRequired(bool protocolError) {
    BackgroundUpdateState& s = bgState();
    std::lock_guard<std::mutex> lock(s.lock);
    initPackageLocked(s);
    s.status.available = true;
    if (protocolError) s.status.protocolError = true;
    if (s.isPackage && s.status.newRevision == 0 && !s.running.load() && !s.downloadRunning.load()) {
        s.checkRequested = true;
    }
}

void notifyServerUpdateState(unsigned serverProtocol, std::uint64_t serverRevision, const std::string& serverVersion) {
    BackgroundUpdateState& s = bgState();
    if (s.stop.load()) return;
    std::lock_guard<std::mutex> lock(s.lock);
    initPackageLocked(s);
    const bool protoDiff = (serverProtocol != 0u && serverProtocol != NET_PROTOCOL_VERSION);
    const bool revNewer = (s.isPackage && serverRevision > s.pkg.revision);
    if (protoDiff || revNewer) {
        s.status.available = true;
        if (protoDiff) s.status.protocolError = true;
        if (serverRevision > s.status.newRevision) {
            s.status.newRevision = serverRevision;
            if (!serverVersion.empty()) s.status.newVersion = serverVersion;
        } else if (s.status.newVersion.empty() && !serverVersion.empty()) {
            s.status.newVersion = serverVersion;
        }
        if (s.isPackage && s.status.newRevision == 0 && !s.running.load() && !s.downloadRunning.load()) {
            s.checkRequested = true;
        }
    }
}

void startInMenuUpdateDownload() {
    BackgroundUpdateState& s = bgState();
    if (s.stop.load() || s.downloadRunning.load()) return;
    if (s.downloadWorker.joinable()) s.downloadWorker.join();

    PackageInfo local;
    const PublicKey key = gamePublicKey();
    {
        std::lock_guard<std::mutex> lock(s.lock);
        initPackageLocked(s);
        if (s.status.readyToRestart && hasPendingUpdate(".")) {
            s.restartRequested = true;
            return;
        }
        if (!s.isPackage || isKeyEmpty(key)) {
            s.restartRequested = true;
            return;
        }
        local = s.pkg;
        s.status.downloading = true;
        s.status.downloadedBytes = 0;
        s.status.totalBytes = 0;
        s.status.error.clear();
    }

    s.downloadProgress.phase.store(UpdateProgress::Connecting);
    s.downloadProgress.downloaded.store(0);
    s.downloadProgress.total.store(0);
    s.downloadProgress.cancel.store(false);
    s.downloadRunning.store(true);

    s.downloadWorker = std::thread([local, key]() {
        BackgroundUpdateState& bs = bgState();
        UpdateJob job;
        job.server = local.server;
        job.port = local.port;
        job.root = ".";
        job.publicKey = key;
        job.connectMs = 4000;
        job.idleMs = 15000;

        const UpdateReport report = downloadUpdate(job, bs.downloadProgress);
        if (!bs.stop.load()) {
            std::lock_guard<std::mutex> lock(bs.lock);
            bs.status.downloading = false;
            bs.status.downloadedBytes = bs.downloadProgress.downloaded.load();
            bs.status.totalBytes = bs.downloadProgress.total.load();
            using Result = UpdateReport::Result;
            switch (report.result) {
            case Result::Ready:
                bs.status.available = true;
                bs.status.readyToRestart = true;
                if (report.newRevision > 0) bs.status.newRevision = report.newRevision;
                if (!report.newVersion.empty()) bs.status.newVersion = report.newVersion;
                bs.status.error.clear();
                bs.restartRequested = true;
                break;
            case Result::UpToDate:
                bs.status.hasChecked = true;
                bs.status.lastCheckOk = true;
                if (!bs.status.protocolError) bs.status.available = false;
                bs.status.readyToRestart = false;
                bs.status.error.clear();
                break;
            case Result::Cancelled:
                bs.status.error.clear();
                break;
            case Result::NoService:
            case Result::Failed:
                bs.status.error = report.message;
                break;
            }
        }
        bs.downloadRunning.store(false);
    });
}

void cancelInMenuUpdateDownload() {
    BackgroundUpdateState& s = bgState();
    s.downloadProgress.cancel.store(true);
}

BackgroundUpdateStatus backgroundUpdateStatus() {
    BackgroundUpdateState& s = bgState();
    std::lock_guard<std::mutex> lock(s.lock);
    initPackageLocked(s);
    BackgroundUpdateStatus copy = s.status;
    if (s.downloadRunning.load()) {
        copy.downloading = true;
        copy.downloadedBytes = s.downloadProgress.downloaded.load();
        copy.totalBytes = s.downloadProgress.total.load();
    }
    return copy;
}

void requestUpdateRestart() {
    BackgroundUpdateState& s = bgState();
    std::lock_guard<std::mutex> lock(s.lock);
    s.restartRequested = true;
}

bool consumeUpdateRestartRequest() {
    BackgroundUpdateState& s = bgState();
    std::lock_guard<std::mutex> lock(s.lock);
    const bool w = s.restartRequested;
    s.restartRequested = false;
    return w;
}

void shutdownBackgroundUpdate() {
    BackgroundUpdateState& s = bgState();
    s.stop.store(true);
    s.downloadProgress.cancel.store(true);
    if (s.worker.joinable()) s.worker.join();
    if (s.downloadWorker.joinable()) s.downloadWorker.join();
}

// --- Publishing tools --------------------------------------------------------------------------------
int toolGenerateUpdateKey(const std::string& secretFile, const std::string& headerFile) {
    std::error_code ec;
    if (std::filesystem::exists(secretFile, ec)) {
        std::printf("ERROR: %s already exists. An existing key is never overwritten\n"
                    "       (otherwise existing player builds could no longer accept updates).\n",
                    secretFile.c_str());
        return 2;
    }
    SecretKey secret{};
    if (!generateKeypair(secret)) {
        std::printf("ERROR: Windows could not generate a keypair.\n");
        return 1;
    }
    // Sanity check: sign and verify before writing anything.
    const char sample[] = "milly";
    Signature sig{};
    if (!signMessage(reinterpret_cast<const std::uint8_t*>(sample), sizeof sample, secret, sig) ||
        !verifySignature(reinterpret_cast<const std::uint8_t*>(sample), sizeof sample, sig.data(), sig.size(), publicKeyFromSecret(secret))) {
        std::printf("ERROR: Test signature verification failed.\n");
        return 1;
    }
    if (!writeFileBytes(secretFile, secret.data(), secret.size())) {
        std::printf("ERROR: Could not write %s.\n", secretFile.c_str());
        return 1;
    }
    const PublicKey pub = publicKeyFromSecret(secret);
    std::string header =
        "// Public key of the self-updater. Generated by `milly.exe --update-generate-key`\n"
        "// (see tools\\publish.ps1); do not edit manually.\n"
        "// Used by the game to verify that an update originates from the publisher. Not secret;\n"
        "// the secret key is stored only on the release PC, outside the project directory.\n"
        "#pragma once\n\nnamespace milly {\n\ninline constexpr unsigned char UPDATE_PUBLIC_KEY[64] = {";
    for (std::size_t i = 0; i < pub.size(); ++i) {
        char num[16];
        std::snprintf(num, sizeof num, "%s0x%02x,", i % 12 == 0 ? "\n    " : " ", static_cast<unsigned>(pub[i]));
        header += num;
    }
    header += "\n};\n\n} // namespace milly\n";
    if (!writeFileBytes(headerFile, header.data(), header.size())) {
        std::printf("ERROR: Could not write %s.\n", headerFile.c_str());
        return 1;
    }
    std::printf("Secret key: %s (96 bytes; keep only on this PC, back it up)\n", secretFile.c_str());
    std::printf("Public key: %s\n", toHex(pub.data(), pub.size()).c_str());
    std::printf("Header file for the game: %s (rebuild afterwards)\n", headerFile.c_str());
    return 0;
}

int toolSignPackage(const std::string& dir, const std::string& secretFile, unsigned long long revision,
                    const std::string& version) {
    std::vector<std::uint8_t> raw;
    if (!readFileBytes(secretFile, raw, 4096) || raw.size() != SECRET_KEY_BYTES) {
        std::printf("ERROR: Secret key is missing or incomplete: %s\n", secretFile.c_str());
        return 2;
    }
    SecretKey secret{};
    std::copy(raw.begin(), raw.end(), secret.begin());
    if (publicKeyFromSecret(secret) != gamePublicKey()) {
        std::printf("ERROR: This key does not match the public key embedded in the game (client\\update_key.h).\n"
                    "       Player builds would reject this update. Nothing was written.\n");
        return 2;
    }
    if (revision == 0) {
        std::printf("ERROR: --update-build is missing (a number that increments with each release).\n");
        return 2;
    }
    UpdateManifest m;
    std::string error;
    if (!buildManifest(dir, revision, version, m, &error)) {
        std::printf("ERROR: %s\n", error.c_str());
        return 1;
    }
    const std::string text = writeManifest(m);
    Signature sig{};
    if (!signMessage(reinterpret_cast<const std::uint8_t*>(text.data()), text.size(), secret, sig) ||
        !verifySignature(reinterpret_cast<const std::uint8_t*>(text.data()), text.size(), sig.data(), sig.size(), gamePublicKey())) {
        std::printf("ERROR: Signing failed.\n");
        return 1;
    }
    const std::string listFile = dir + "/package/manifest.txt", sigFile = dir + "/package/manifest.sig";
    if (!writeFileBytes(listFile, text.data(), text.size()) || !writeFileBytes(sigFile, sig.data(), sig.size())) {
        std::printf("ERROR: Could not write package\\manifest.txt.\n");
        return 1;
    }
    // Cross-check: read it back the same way server and client do.
    UpdateSource src;
    if (!src.load(dir, &error)) {
        std::printf("ERROR: Could not read back the signed package: %s\n", error.c_str());
        return 1;
    }
    std::uint64_t bytes = 0;
    for (const UpdateFile& d : m.files) bytes += d.size;
    std::printf("Package signed: revision %llu (%s), %zu files, %.1f MB\n", revision, version.c_str(), m.files.size(),
                static_cast<double>(bytes) / (1024.0 * 1024.0));
    std::printf("Manifest: %s\n", listFile.c_str());
    return 0;
}

} // namespace milly
