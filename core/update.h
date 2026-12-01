// Self-updater: the client fetches new files from the co-op server
// (same UDP port as the game) and applies them. Every update carries a digital signature (core/signature.h).
//
// Structure:
//   - A "package" is the game folder as distributed to players. `paket\manifest.txt` lists all files
//     with checksum and size, plus the "revision" (a number that grows with every release).
//     `paket\manifest.sig` is the signature of this list; `paket\quelle.toml` names the server.
//   - The server receives such a folder (`milly_server --coop --update DIR`) and serves chunks from it.
//   - On startup, the game queries the revision. If the server's is newer, it downloads manifest and signature,
//     verifies the signature, compares local files with the list, and downloads only changed files into a
//     staging area (`paket\neu`). Each downloaded file is verified against its checksum.
//   - Only when everything is present and verified is it applied: old files move to `paket\alt`, new ones
//     move into place. If anything fails, it rolls back. An aborted download leaves the game untouched.
//   - Never touched: settings.toml, builds.toml, save*.toml, output\, and paket\ itself.
//
// The server exchange uses its own fixed format (UPDATE_FORMAT) and is independent of
// NET_PROTOCOL_VERSION, because it must work when client and server are at different versions.
#pragma once

#include "core/net.h"
#include "core/sha256.h"
#include "core/signature.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

inline constexpr std::uint32_t UPDATE_FORMAT = 1;
inline constexpr std::uint32_t UPDATE_INDEX_MANIFEST = 0xFFFFFFFFu;
inline constexpr std::uint32_t UPDATE_INDEX_SIGNATURE = 0xFFFFFFFEu;
inline constexpr std::uint32_t UPDATE_CHUNK_MAX = 48 * 1024;       // bytes per chunk
inline constexpr std::size_t UPDATE_MANIFEST_MAX = 2 * 1024 * 1024; // maximum manifest size
inline constexpr std::size_t UPDATE_FILES_MAX = 8000;

struct UpdateFile {
    std::string path; // relative to game root, with '/'
    Sha256Digest hash{};
    std::uint64_t size = 0;
};

struct UpdateManifest {
    std::uint64_t revision = 0; // grows with every release (YYYYMMDDhhmm)
    std::string version;        // display text, e.g. "24.11.2026 15:30"
    std::vector<UpdateFile> files;
};

// Is this file allowed to be written by an update? False for anything escaping the game root
// (.., drive letter, \), invalid characters, or player save/config files.
bool isUpdatePathAllowed(const std::string& path);

std::string writeManifest(const UpdateManifest& m);
bool readManifest(const std::string& text, UpdateManifest& m, std::string* error = nullptr);

// Collects all files of a package folder (excluding paket\, output\, player files, and runtime DLLs
// in the root folder) into a manifest.
bool buildManifest(const std::string& root, std::uint64_t revision, const std::string& version, UpdateManifest& m,
                   std::string* error = nullptr);

// Read or write an entire file (helpers, also used by tools and tests).
bool readFileBytes(const std::string& path, std::vector<std::uint8_t>& data, std::size_t maxBytes = 64 * 1024 * 1024);
bool writeFileBytes(const std::string& path, const void* data, std::size_t length);

// What the package says about itself (0 / empty if the folder is not a package).
struct PackageInfo {
    bool isPackage = false;
    std::uint64_t revision = 0;
    std::string version;
    std::string server; // from paket\quelle.toml
    std::uint16_t port = NET_DEFAULT_PORT;
};
PackageInfo readPackageInfo(const std::string& root);

// --- Server -------------------------------------------------------------------------------------
class UpdateSource {
public:
    // Reads paket\manifest.txt and paket\manifest.sig and verifies that every file in the list exists
    // and its checksum matches (so an incompletely uploaded update is never offered).
    bool load(const std::string& dir, std::string* error = nullptr);
    bool ready() const { return ready_; }
    const UpdateManifest& manifest() const { return manifest_; }
    const std::vector<std::uint8_t>& manifestBytes() const { return manifestBytes_; }
    const std::vector<std::uint8_t>& signatureBytes() const { return signatureBytes_; }
    // Reads a chunk (index as in manifest, or UPDATE_INDEX_MANIFEST / UPDATE_INDEX_SIGNATURE).
    bool readChunk(std::uint32_t index, std::uint64_t offset, std::uint32_t length, std::vector<std::uint8_t>& out) const;

private:
    bool ready_ = false;
    std::string dir_;
    UpdateManifest manifest_;
    std::vector<std::uint8_t> manifestBytes_, signatureBytes_;
};

// Answers an update message. Returns true if msg was an update request (even without a source:
// in that case the reply states "no updates available").
bool handleUpdateRequest(NetServer& net, const NetServer::Message& msg, const UpdateSource* source);

// --- Packets (fixed format) ---------------------------------------------------------------------
struct PacketUpdateInfo {
    bool available = false;
    std::uint64_t revision = 0;
    std::string version;
    std::uint32_t manifestSize = 0, signatureSize = 0, fileCount = 0;
};
struct PacketUpdateChunkRequest {
    std::uint64_t revision = 0;
    std::uint32_t index = 0;
    std::uint64_t offset = 0;
    std::uint32_t length = 0;
};
struct PacketUpdateChunk {
    std::uint64_t revision = 0;
    std::uint32_t index = 0;
    std::uint64_t offset = 0;
    bool ok = false;
    std::vector<std::uint8_t> data;
};
std::vector<std::uint8_t> packUpdateInfoRequest();
bool unpackUpdateInfoRequest(const std::uint8_t* data, std::size_t size);
std::vector<std::uint8_t> packUpdateInfo(const PacketUpdateInfo& p);
bool unpackUpdateInfo(const std::uint8_t* data, std::size_t size, PacketUpdateInfo& p);
std::vector<std::uint8_t> packUpdateChunkRequest(const PacketUpdateChunkRequest& p);
bool unpackUpdateChunkRequest(const std::uint8_t* data, std::size_t size, PacketUpdateChunkRequest& p);
std::vector<std::uint8_t> packUpdateChunk(const PacketUpdateChunk& p);
bool unpackUpdateChunk(const std::uint8_t* data, std::size_t size, PacketUpdateChunk& p);

// --- Client -------------------------------------------------------------------------------------
// Current progress; the window reads it every frame, downloading runs on its own thread.
struct UpdateProgress {
    enum Phase : int { Connecting = 0, Checking = 1, Downloading = 2, Done = 3 };
    std::atomic<int> phase{Connecting};
    std::atomic<std::uint64_t> downloaded{0}, total{0};
    std::atomic<bool> cancel{false}; // set externally: stop as soon as possible
};

struct UpdateJob {
    std::string server;
    std::uint16_t port = NET_DEFAULT_PORT;
    std::string root = "."; // the game root folder
    PublicKey publicKey{};
    int connectMs = 2500;   // how long to wait for the server
    int idleMs = 15000;     // how long download may stall without data
};

struct UpdateReport {
    enum class Result {
        UpToDate,  // nothing to do
        NoService, // server unreachable or does not serve updates: start normally
        Ready,     // everything downloaded & verified in staging: call applyPendingUpdate()
        Cancelled, // cancelled externally
        Failed,    // something failed (signature, checksum, connection): start normally, show message
    };
    Result result = Result::NoService;
    std::string message;
    std::uint64_t oldRevision = 0, newRevision = 0;
    std::string newVersion;
    int filesDownloaded = 0, filesUnchanged = 0;
    std::uint64_t bytesDownloaded = 0;
};

// Queries the server, downloads if needed, and verifies. Blocks until done (call on worker thread).
UpdateReport downloadUpdate(const UpdateJob& job, UpdateProgress& progress);

// Is a fully downloaded update waiting in the staging area?
bool hasPendingUpdate(const std::string& root);
// Applies the staging area (re-verifies signature and checksums first). On error, everything
// is rolled back. *changed lists the applied files.
bool applyPendingUpdate(const std::string& root, const PublicKey& publicKey, std::string* error = nullptr,
                        std::vector<std::string>* changed = nullptr);
// Removes backed-up old files (paket\alt). Any still-locked files remain until next time.
void cleanupUpdateFiles(const std::string& root);

} // namespace milly
