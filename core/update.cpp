#include "core/update.h"

#include "core/net_bytes.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <thread>

namespace milly {

namespace fs = std::filesystem;

namespace {

// --- small helpers ---------------------------------------------------------------------------------
std::string toLowerAscii(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

fs::path subPath(const std::string& root, const std::string& path) {
    return fs::path(root.empty() ? "." : root) / fs::path(path);
}

std::string packagePath(const std::string& root, const char* name) {
    return subPath(root, std::string("paket/") + name).string();
}

// Writer and reader for update packets: shared helpers from core/net_bytes.h (little-endian like
// the rest of the network), with PacketKind as the first byte.
struct PacketWriter : net_bytes::Writer {
    explicit PacketWriter(PacketKind kind) : net_bytes::Writer(static_cast<std::uint8_t>(kind)) {}
};

struct PacketReader : net_bytes::Reader {
    PacketReader(const std::uint8_t* data, std::size_t size, PacketKind expected)
        : net_bytes::Reader(data, size, static_cast<std::uint8_t>(expected)) {}
};

bool isPlayerFile(const std::string& lowerPath) {
    const std::string first = lowerPath.substr(0, lowerPath.find('/'));
    if (first == "output" || first == "ergebnisse" || first == "paket") return true;
    if (first == "settings.toml" || first == "builds.toml" || first == "session.toml") return true;
    if (first == "save.toml" || first.rfind("save.", 0) == 0) return true;
    // Legacy German names (up to v1.1.0): remain untouched on existing installations.
    if (first == "einstellungen.toml" || first == "bauten.toml" || first == "sitzung.toml") return true;
    if (first.rfind("spielstand", 0) == 0) return true;
    return false;
}

bool arePackageFilesComplete(const std::string& root) {
    std::vector<std::uint8_t> data;
    if (!readFileBytes(packagePath(root, "manifest.txt"), data, UPDATE_MANIFEST_MAX)) return false;
    UpdateManifest m;
    if (!readManifest(std::string(data.begin(), data.end()), m)) return false;
    for (const UpdateFile& f : m.files) {
        Sha256Digest hash{};
        std::uint64_t size = 0;
        if (!sha256File(subPath(root, f.path).string(), hash, &size) || size != f.size || hash != f.hash) {
            return false;
        }
    }
    return true;
}

} // namespace

// --- Files -----------------------------------------------------------------------------------------
bool readFileBytes(const std::string& path, std::vector<std::uint8_t>& data, std::size_t maxBytes) {
    data.clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0 || static_cast<std::uint64_t>(size) > maxBytes) return false;
    in.seekg(0, std::ios::beg);
    data.resize(static_cast<std::size_t>(size));
    if (size > 0) in.read(reinterpret_cast<char*>(data.data()), size);
    return static_cast<bool>(in) || in.eof();
}

bool writeFileBytes(const std::string& path, const void* data, std::size_t length) {
    std::error_code ec;
    const fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    if (length > 0) out.write(static_cast<const char*>(data), static_cast<std::streamsize>(length));
    out.flush();
    return static_cast<bool>(out);
}

// --- Manifest --------------------------------------------------------------------------------------
bool isUpdatePathAllowed(const std::string& path) {
    if (path.empty() || path.size() > 200) return false;
    if (path.front() == '/' || path.back() == '/' || path.front() == ' ' || path.back() == ' ') return false;
    for (const char c : path) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u > 0x7E) return false;
        if (c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
    }
    // No segment may be empty, ".", "..", or end with a dot or space (Windows would normalize that).
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::string part = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part.empty() || part == "." || part == "..") return false;
        if (part.back() == '.' || part.back() == ' ') return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return !isPlayerFile(toLowerAscii(path));
}

std::string writeManifest(const UpdateManifest& m) {
    std::string text = "milly-update 1\n";
    text += "stand " + std::to_string(m.revision) + "\n";
    text += "version " + m.version + "\n";
    for (const UpdateFile& f : m.files) {
        text += "datei " + toHex(f.hash.data(), f.hash.size()) + " " + std::to_string(f.size) + " " + f.path + "\n";
    }
    text += "ende " + std::to_string(m.files.size()) + "\n";
    return text;
}

bool readManifest(const std::string& text, UpdateManifest& m, std::string* error) {
    m = UpdateManifest{};
    auto fail = [&](const std::string& reason) {
        if (error) *error = reason;
        m = UpdateManifest{};
        return false;
    };
    std::istringstream in(text);
    std::string line;
    int lineNum = 0;
    bool header = false, end = false, hasRevision = false;
    while (std::getline(in, line)) {
        ++lineNum;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (end) return fail("Text after end of manifest (line " + std::to_string(lineNum) + ").");
        if (lineNum == 1) {
            if (line != "milly-update 1") return fail("Not an update manifest (first line).");
            header = true;
            continue;
        }
        const std::size_t space = line.find(' ');
        const std::string word = line.substr(0, space);
        const std::string rest = space == std::string::npos ? std::string() : line.substr(space + 1);
        if (word == "stand") {
            if (rest.empty() || rest.size() > 18 || rest.find_first_not_of("0123456789") != std::string::npos) {
                return fail("Revision is not a valid number.");
            }
            m.revision = std::stoull(rest);
            hasRevision = true;
        } else if (word == "version") {
            if (rest.size() > 64) return fail("Version string is too long.");
            m.version = rest;
        } else if (word == "datei") {
            // datei <64 hex digits> <size> <path to end of line>
            const std::size_t a = rest.find(' ');
            const std::size_t b = a == std::string::npos ? a : rest.find(' ', a + 1);
            if (a != 64 || b == std::string::npos) return fail("Line " + std::to_string(lineNum) + " is incomplete.");
            UpdateFile f;
            if (!fromHex(rest.substr(0, 64), f.hash.data(), f.hash.size())) {
                return fail("Line " + std::to_string(lineNum) + ": checksum is unreadable.");
            }
            const std::string num = rest.substr(a + 1, b - a - 1);
            if (num.empty() || num.size() > 12 || num.find_first_not_of("0123456789") != std::string::npos) {
                return fail("Line " + std::to_string(lineNum) + ": size is not a number.");
            }
            f.size = std::stoull(num);
            f.path = rest.substr(b + 1);
            if (!isUpdatePathAllowed(f.path)) return fail("Line " + std::to_string(lineNum) + ": path is not allowed: " + f.path);
            if (m.files.size() >= UPDATE_FILES_MAX) return fail("Manifest contains too many files.");
            m.files.push_back(std::move(f));
        } else if (word == "ende") {
            if (rest != std::to_string(m.files.size())) return fail("Manifest is incomplete (file count mismatch at end).");
            end = true;
        } else {
            return fail("Line " + std::to_string(lineNum) + " is unknown.");
        }
    }
    if (!header || !end || !hasRevision) return fail("Manifest is incomplete.");
    // No duplicate paths (case-insensitive, matching Windows filesystem semantics).
    std::vector<std::string> paths;
    for (const UpdateFile& f : m.files) paths.push_back(toLowerAscii(f.path));
    std::sort(paths.begin(), paths.end());
    if (std::adjacent_find(paths.begin(), paths.end()) != paths.end()) return fail("Duplicate path in manifest.");
    return true;
}

bool buildManifest(const std::string& root, std::uint64_t revision, const std::string& version, UpdateManifest& m,
                   std::string* error) {
    m = UpdateManifest{};
    m.revision = revision;
    m.version = version;
    std::error_code ec;
    const fs::path base(root.empty() ? "." : root);
    if (!fs::is_directory(base, ec)) {
        if (error) *error = "Directory not found: " + root;
        return false;
    }
    std::vector<std::string> paths;
    for (fs::recursive_directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::string path = fs::relative(it->path(), base, ec).generic_string();
        if (ec) break;
        const std::string k = toLowerAscii(path);
        if (isPlayerFile(k)) continue;
        // Runtime DLLs in the root folder are loaded during play and are excluded from updates.
        if (k.find('/') == std::string::npos && k.size() > 4 && k.compare(k.size() - 4, 4, ".dll") == 0) continue;
        if (!isUpdatePathAllowed(path)) {
            if (error) *error = "Filename not allowed in update (only simple ASCII characters allowed): " + path;
            return false;
        }
        paths.push_back(std::move(path));
    }
    if (ec) {
        if (error) *error = "Could not read directory: " + ec.message();
        return false;
    }
    std::sort(paths.begin(), paths.end());
    for (const std::string& path : paths) {
        UpdateFile f;
        f.path = path;
        if (!sha256File(subPath(root, path).string(), f.hash, &f.size)) {
            if (error) *error = "File unreadable: " + path;
            return false;
        }
        m.files.push_back(std::move(f));
    }
    if (m.files.empty() || m.files.size() > UPDATE_FILES_MAX) {
        if (error) *error = m.files.empty() ? "No files in directory." : "Too many files.";
        return false;
    }
    return true;
}

PackageInfo readPackageInfo(const std::string& root) {
    PackageInfo info;
    std::vector<std::uint8_t> data;
    if (!readFileBytes(packagePath(root, "manifest.txt"), data, UPDATE_MANIFEST_MAX)) return info;
    UpdateManifest m;
    if (!readManifest(std::string(data.begin(), data.end()), m)) return info;
    info.isPackage = true;
    info.revision = m.revision;
    info.version = m.version;
    // paket\quelle.toml: two lines: `server = "..."` and `port = N`.
    std::ifstream source(packagePath(root, "quelle.toml"));
    std::string line;
    while (std::getline(source, line)) {
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos || line.find('#') < eq) continue;
        auto clean = [](std::string t) {
            const char* trimChars = " \t\r\n\"";
            const std::size_t a = t.find_first_not_of(trimChars);
            const std::size_t b = t.find_last_not_of(trimChars);
            return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
        };
        const std::string name = clean(line.substr(0, eq));
        const std::string val = clean(line.substr(eq + 1));
        if (name == "server") info.server = val;
        else if (name == "port") {
            const int port = std::atoi(val.c_str());
            if (port > 0 && port < 65536) info.port = static_cast<std::uint16_t>(port);
        }
    }
    return info;
}

// --- Server ----------------------------------------------------------------------------------------
bool UpdateSource::load(const std::string& dir, std::string* error) {
    ready_ = false;
    dir_ = dir;
    manifest_ = UpdateManifest{};
    auto fail = [&](const std::string& reason) {
        if (error) *error = reason;
        return false;
    };
    if (!readFileBytes(packagePath(dir, "manifest.txt"), manifestBytes_, UPDATE_MANIFEST_MAX) || manifestBytes_.empty()) {
        return fail("paket/manifest.txt missing in update directory \"" + dir + "\".");
    }
    if (!readFileBytes(packagePath(dir, "manifest.sig"), signatureBytes_, 4096) || signatureBytes_.size() != SIGNATURE_BYTES) {
        return fail("paket/manifest.sig missing or has wrong size.");
    }
    std::string reason;
    if (!readManifest(std::string(manifestBytes_.begin(), manifestBytes_.end()), manifest_, &reason)) {
        return fail("paket/manifest.txt is unreadable: " + reason);
    }
    for (const UpdateFile& f : manifest_.files) {
        Sha256Digest hash{};
        std::uint64_t size = 0;
        if (!sha256File(subPath(dir, f.path).string(), hash, &size)) return fail("File from manifest missing: " + f.path);
        if (size != f.size || hash != f.hash) return fail("File does not match manifest (incomplete upload?): " + f.path);
    }
    ready_ = true;
    return true;
}

bool UpdateSource::readChunk(std::uint32_t index, std::uint64_t offset, std::uint32_t length, std::vector<std::uint8_t>& out) const {
    out.clear();
    if (!ready_ || length == 0 || length > UPDATE_CHUNK_MAX) return false;
    const std::vector<std::uint8_t>* inMemory = nullptr;
    if (index == UPDATE_INDEX_MANIFEST) inMemory = &manifestBytes_;
    else if (index == UPDATE_INDEX_SIGNATURE) inMemory = &signatureBytes_;
    if (inMemory) {
        if (offset > inMemory->size() || length > inMemory->size() - offset) return false;
        out.assign(inMemory->begin() + static_cast<std::ptrdiff_t>(offset),
                   inMemory->begin() + static_cast<std::ptrdiff_t>(offset + length));
        return true;
    }
    if (index >= manifest_.files.size()) return false;
    const UpdateFile& f = manifest_.files[index];
    if (offset > f.size || length > f.size - offset) return false;
    std::ifstream in(subPath(dir_, f.path), std::ios::binary);
    if (!in) return false;
    in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    out.resize(length);
    in.read(reinterpret_cast<char*>(out.data()), length);
    if (in.gcount() != static_cast<std::streamsize>(length)) {
        out.clear();
        return false;
    }
    return true;
}

bool handleUpdateRequest(NetServer& net, const NetServer::Message& msg, const UpdateSource* source) {
    if (msg.kind != NetServer::Message::Kind::Packet) return false;
    if (msg.packetKind == PacketKind::UpdateInfoRequest) {
        if (!unpackUpdateInfoRequest(msg.data.data(), msg.data.size())) return true;
        PacketUpdateInfo info;
        if (source && source->ready()) {
            info.available = true;
            info.revision = source->manifest().revision;
            info.version = source->manifest().version;
            info.manifestSize = static_cast<std::uint32_t>(source->manifestBytes().size());
            info.signatureSize = static_cast<std::uint32_t>(source->signatureBytes().size());
            info.fileCount = static_cast<std::uint32_t>(source->manifest().files.size());
        }
        net.sendTo(msg.clientId, packUpdateInfo(info), true);
        net.flush();
        return true;
    }
    if (msg.packetKind == PacketKind::UpdateChunkRequest) {
        PacketUpdateChunkRequest req;
        if (!unpackUpdateChunkRequest(msg.data.data(), msg.data.size(), req)) return true;
        PacketUpdateChunk chunk;
        chunk.revision = req.revision;
        chunk.index = req.index;
        chunk.offset = req.offset;
        // Revision must match: if a new update was deployed in between, the client restarts.
        chunk.ok = source && source->ready() && source->manifest().revision == req.revision &&
                   source->readChunk(req.index, req.offset, req.length, chunk.data);
        net.sendTo(msg.clientId, packUpdateChunk(chunk), true);
        net.flush();
        return true;
    }
    return false;
}

// --- Packets ---------------------------------------------------------------------------------------
std::vector<std::uint8_t> packUpdateInfoRequest() {
    PacketWriter w(PacketKind::UpdateInfoRequest);
    w.u32(UPDATE_FORMAT);
    return w.buf;
}

bool unpackUpdateInfoRequest(const std::uint8_t* data, std::size_t size) {
    PacketReader r(data, size, PacketKind::UpdateInfoRequest);
    std::uint32_t format = 0;
    return r.u32(format) && format == UPDATE_FORMAT;
}

std::vector<std::uint8_t> packUpdateInfo(const PacketUpdateInfo& p) {
    PacketWriter w(PacketKind::UpdateInfo);
    w.u32(UPDATE_FORMAT);
    w.u8(p.available ? 1 : 0);
    w.u64(p.revision);
    w.text(p.version, 64);
    w.u32(p.manifestSize);
    w.u32(p.signatureSize);
    w.u32(p.fileCount);
    return w.buf;
}

bool unpackUpdateInfo(const std::uint8_t* data, std::size_t size, PacketUpdateInfo& p) {
    PacketReader r(data, size, PacketKind::UpdateInfo);
    std::uint32_t format = 0;
    std::uint8_t available = 0;
    const bool ok = r.u32(format) && format == UPDATE_FORMAT && r.u8(available) && r.u64(p.revision) && r.text(p.version, 64) &&
                    r.u32(p.manifestSize) && r.u32(p.signatureSize) && r.u32(p.fileCount);
    p.available = available != 0;
    return ok;
}

std::vector<std::uint8_t> packUpdateChunkRequest(const PacketUpdateChunkRequest& p) {
    PacketWriter w(PacketKind::UpdateChunkRequest);
    w.u64(p.revision);
    w.u32(p.index);
    w.u64(p.offset);
    w.u32(p.length);
    return w.buf;
}

bool unpackUpdateChunkRequest(const std::uint8_t* data, std::size_t size, PacketUpdateChunkRequest& p) {
    PacketReader r(data, size, PacketKind::UpdateChunkRequest);
    return r.u64(p.revision) && r.u32(p.index) && r.u64(p.offset) && r.u32(p.length);
}

std::vector<std::uint8_t> packUpdateChunk(const PacketUpdateChunk& p) {
    PacketWriter w(PacketKind::UpdateChunk);
    w.buf.reserve(p.data.size() + 32);
    w.u64(p.revision);
    w.u32(p.index);
    w.u64(p.offset);
    w.u8(p.ok ? 1 : 0);
    w.u32(static_cast<std::uint32_t>(p.data.size()));
    w.buf.insert(w.buf.end(), p.data.begin(), p.data.end());
    return w.buf;
}

bool unpackUpdateChunk(const std::uint8_t* data, std::size_t size, PacketUpdateChunk& p) {
    PacketReader r(data, size, PacketKind::UpdateChunk);
    std::uint8_t ok = 0;
    std::uint32_t n = 0;
    if (!(r.u64(p.revision) && r.u32(p.index) && r.u64(p.offset) && r.u8(ok) && r.u32(n))) return false;
    if (n > UPDATE_CHUNK_MAX || !r.has(n) || r.pos + n != r.end) return false;
    p.ok = ok != 0;
    p.data.assign(r.p + r.pos, r.p + r.pos + n);
    return true;
}

// --- Client ----------------------------------------------------------------------------------------
UpdateReport downloadUpdate(const UpdateJob& job, UpdateProgress& progress) {
    using Clock = std::chrono::steady_clock;
    using Ms = std::chrono::milliseconds;
    using Result = UpdateReport::Result;
    UpdateReport report;
    auto finish = [&](Result res, const std::string& msg) {
        report.result = res;
        report.message = msg;
        progress.phase.store(UpdateProgress::Done);
        return report;
    };
    progress.phase.store(UpdateProgress::Connecting);
    const PackageInfo local = readPackageInfo(job.root);
    report.oldRevision = local.revision;
    if (!local.isPackage) return finish(Result::Failed, "This folder is not a Milly package (paket/manifest.txt missing or unreadable).");
    if (job.server.empty()) return finish(Result::NoService, "No update server configured in package (paket/quelle.toml).");

    NetClient net;
    std::string netError;
    if (!net.connect(job.server, job.port, &netError)) return finish(Result::NoService, netError);
    std::vector<NetClient::Message> inbox;

    // 1. Connect.
    bool connected = false, disconnected = false;
    Clock::time_point deadline = Clock::now() + Ms(job.connectMs);
    while (!connected && !disconnected && Clock::now() < deadline) {
        if (progress.cancel.load()) return finish(Result::Cancelled, "Cancelled.");
        net.pollWait(inbox, 20);
        for (const NetClient::Message& m : inbox) {
            if (m.kind == NetClient::Message::Kind::Connected) connected = true;
            if (m.kind == NetClient::Message::Kind::Disconnected) disconnected = true;
        }
    }
    if (!connected) return finish(Result::NoService, "Update server is unreachable.");

    // 2. Query revision. An older server does not know this packet and stays silent.
    net.send(packUpdateInfoRequest(), true);
    PacketUpdateInfo info;
    bool hasInfo = false;
    deadline = Clock::now() + Ms(std::max(job.connectMs, 1000));
    while (!hasInfo && !disconnected && Clock::now() < deadline) {
        if (progress.cancel.load()) return finish(Result::Cancelled, "Cancelled.");
        net.pollWait(inbox, 20);
        for (const NetClient::Message& m : inbox) {
            if (m.kind == NetClient::Message::Kind::Disconnected) disconnected = true;
            if (m.kind == NetClient::Message::Kind::Packet && m.packetKind == PacketKind::UpdateInfo) {
                hasInfo = unpackUpdateInfo(m.data.data(), m.data.size(), info);
            }
        }
    }
    if (!hasInfo) return finish(Result::NoService, "Server does not offer updates (older server).");
    if (!info.available) return finish(Result::NoService, "No update available on server.");
    report.newRevision = info.revision;
    report.newVersion = info.version;
    if (info.revision < local.revision) return finish(Result::UpToDate, "Game is up to date.");
    const bool repairNeeded = (info.revision == local.revision) && !arePackageFilesComplete(job.root);
    if (info.revision == local.revision && !repairNeeded) return finish(Result::UpToDate, "Game is up to date.");
    if (info.manifestSize == 0 || info.manifestSize > UPDATE_MANIFEST_MAX || info.signatureSize != SIGNATURE_BYTES) {
        return finish(Result::Failed, "Server sent invalid update metadata.");
    }

    // Fetches a range chunk by chunk; multiple requests are in flight concurrently.
    // Responses arrive on the reliable channel in the same order as requests.
    enum class Fetch { Ok, Cancelled, Failed };
    std::string fetchError;
    auto fetch = [&](std::uint32_t index, std::uint64_t size, const std::function<bool(const std::uint8_t*, std::size_t)>& sink) {
        std::deque<std::pair<std::uint64_t, std::uint32_t>> pending;
        std::uint64_t nextOffset = 0, received = 0;
        Clock::time_point lastProgress = Clock::now();
        while (received < size) {
            if (progress.cancel.load()) return Fetch::Cancelled;
            while (pending.size() < 4 && nextOffset < size) {
                PacketUpdateChunkRequest req;
                req.revision = info.revision;
                req.index = index;
                req.offset = nextOffset;
                req.length = static_cast<std::uint32_t>(std::min<std::uint64_t>(UPDATE_CHUNK_MAX, size - nextOffset));
                if (!net.send(packUpdateChunkRequest(req), true)) {
                    fetchError = "Connection to server lost.";
                    return Fetch::Failed;
                }
                pending.emplace_back(req.offset, req.length);
                nextOffset += req.length;
            }
            net.pollWait(inbox, 20);
            for (const NetClient::Message& m : inbox) {
                if (m.kind == NetClient::Message::Kind::Disconnected) {
                    fetchError = "Connection to server lost.";
                    return Fetch::Failed;
                }
                if (m.kind != NetClient::Message::Kind::Packet || m.packetKind != PacketKind::UpdateChunk) continue;
                PacketUpdateChunk chunk;
                if (!unpackUpdateChunk(m.data.data(), m.data.size(), chunk) || !chunk.ok) {
                    fetchError = "Server could not deliver an update chunk.";
                    return Fetch::Failed;
                }
                if (pending.empty() || chunk.revision != info.revision || chunk.index != index || chunk.offset != pending.front().first ||
                    chunk.data.size() != pending.front().second) {
                    fetchError = "Server sent unexpected data.";
                    return Fetch::Failed;
                }
                if (!sink(chunk.data.data(), chunk.data.size())) {
                    fetchError = "Could not write file (is the game folder read-only or disk full?).";
                    return Fetch::Failed;
                }
                received += chunk.data.size();
                pending.pop_front();
                lastProgress = Clock::now();
            }
            if (Clock::now() - lastProgress > Ms(job.idleMs)) {
                fetchError = "Server is no longer responding.";
                return Fetch::Failed;
            }
        }
        return Fetch::Ok;
    };
    auto finishAfterFetch = [&](Fetch f) {
        return f == Fetch::Cancelled ? finish(Result::Cancelled, "Cancelled.") : finish(Result::Failed, fetchError);
    };

    // 3. Fetch manifest and signature and verify. Nothing is written to disk before this.
    progress.phase.store(UpdateProgress::Checking);
    std::vector<std::uint8_t> manifestBytes, signature;
    Fetch f = fetch(UPDATE_INDEX_MANIFEST, info.manifestSize, [&](const std::uint8_t* d, std::size_t n) {
        manifestBytes.insert(manifestBytes.end(), d, d + n);
        return true;
    });
    if (f != Fetch::Ok) return finishAfterFetch(f);
    f = fetch(UPDATE_INDEX_SIGNATURE, info.signatureSize, [&](const std::uint8_t* d, std::size_t n) {
        signature.insert(signature.end(), d, d + n);
        return true;
    });
    if (f != Fetch::Ok) return finishAfterFetch(f);
    if (!verifySignature(manifestBytes.data(), manifestBytes.size(), signature.data(), signature.size(), job.publicKey)) {
        return finish(Result::Failed, "Update signature is invalid: it is not from the author or was tampered with. "
                                      "Nothing was changed.");
    }
    UpdateManifest next;
    std::string reason;
    if (!readManifest(std::string(manifestBytes.begin(), manifestBytes.end()), next, &reason)) {
        return finish(Result::Failed, "Update manifest is unreadable: " + reason);
    }
    if (next.revision != info.revision || next.revision < local.revision || (next.revision == local.revision && !repairNeeded)) {
        return finish(Result::Failed, "Manifest revision does not match server info.");
    }

    // 4. Compare local files against manifest: only download what is missing or changed.
    const std::string stagingDir = packagePath(job.root, "neu");
    std::error_code ec;
    fs::remove(fs::path(stagingDir) / "fertig.txt", ec); // an older completed staging area is no longer valid
    std::vector<std::size_t> toDownload;
    std::uint64_t totalBytes = 0;
    for (std::size_t i = 0; i < next.files.size(); ++i) {
        if (progress.cancel.load()) return finish(Result::Cancelled, "Cancelled.");
        const UpdateFile& uf = next.files[i];
        Sha256Digest hash{};
        std::uint64_t size = 0;
        if (sha256File(subPath(job.root, uf.path).string(), hash, &size) && size == uf.size && hash == uf.hash) {
            ++report.filesUnchanged;
            fs::remove(fs::path(stagingDir) / "dateien" / uf.path, ec); // clean up any leftover from earlier
            continue;
        }
        // Already downloaded in a previous aborted attempt?
        const std::string staged = (fs::path(stagingDir) / "dateien" / uf.path).string();
        if (sha256File(staged, hash, &size) && size == uf.size && hash == uf.hash) continue;
        toDownload.push_back(i);
        totalBytes += uf.size;
    }
    progress.total.store(totalBytes);
    progress.downloaded.store(0);
    progress.phase.store(UpdateProgress::Downloading);

    // 5. Download into staging area; each file is verified against its checksum.
    for (const std::size_t i : toDownload) {
        const UpdateFile& uf = next.files[i];
        const fs::path target = fs::path(stagingDir) / "dateien" / uf.path;
        const fs::path part = fs::path(target.string() + ".teil");
        fs::create_directories(target.parent_path(), ec);
        std::ofstream file(part, std::ios::binary | std::ios::trunc);
        if (!file) return finish(Result::Failed, "Cannot write in game folder (" + part.string() + ").");
        Sha256 hasher;
        f = fetch(static_cast<std::uint32_t>(i), uf.size, [&](const std::uint8_t* data, std::size_t n) {
            file.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(n));
            if (!file) return false;
            hasher.update(data, n);
            progress.downloaded.fetch_add(n);
            report.bytesDownloaded += n;
            return true;
        });
        file.close();
        const bool closed = !file.fail();
        if (f != Fetch::Ok || !closed) {
            fs::remove(part, ec);
            if (f == Fetch::Ok) fetchError = "Could not finish writing file.";
            return finishAfterFetch(f == Fetch::Ok ? Fetch::Failed : f);
        }
        if (hasher.finish() != uf.hash) {
            fs::remove(part, ec);
            return finish(Result::Failed, "A downloaded file is corrupted or modified (" + uf.path + "). Nothing was changed.");
        }
        fs::remove(target, ec);
        fs::rename(part, target, ec);
        if (ec) return finish(Result::Failed, "Could not place downloaded file (" + uf.path + ").");
        ++report.filesDownloaded;
    }

    // 5b. Completeness check before finalizing: every file in the manifest must now either
    // already exist unchanged and matching in the game folder or be verified in staging.
    for (const UpdateFile& uf : next.files) {
        Sha256Digest hash{};
        std::uint64_t size = 0;
        const fs::path staged = fs::path(stagingDir) / "dateien" / uf.path;
        if (fs::exists(staged, ec)) {
            if (!sha256File(staged.string(), hash, &size) || size != uf.size || hash != uf.hash) {
                return finish(Result::Failed, "A downloaded file is missing or modified (" + uf.path + "). Nothing was changed.");
            }
            continue;
        }
        if (!sha256File(subPath(job.root, uf.path).string(), hash, &size) || size != uf.size || hash != uf.hash) {
            return finish(Result::Failed,
                          "A required update file is missing after download (" + uf.path +
                              " - possibly removed by antivirus?). Nothing was changed.");
        }
    }

    // 6. Write manifest and signature; `fertig.txt` last: only then is staging considered complete.
    if (!writeFileBytes((fs::path(stagingDir) / "manifest.txt").string(), manifestBytes.data(), manifestBytes.size()) ||
        !writeFileBytes((fs::path(stagingDir) / "manifest.sig").string(), signature.data(), signature.size())) {
        return finish(Result::Failed, "Cannot write in game folder.");
    }
    const std::string marker = std::to_string(next.revision) + "\n";
    if (!writeFileBytes((fs::path(stagingDir) / "fertig.txt").string(), marker.data(), marker.size())) {
        return finish(Result::Failed, "Cannot write in game folder.");
    }
    return finish(Result::Ready, "Update downloaded.");
}

bool hasPendingUpdate(const std::string& root) {
    std::error_code ec;
    return fs::exists(fs::path(packagePath(root, "neu")) / "fertig.txt", ec);
}

bool applyPendingUpdate(const std::string& root, const PublicKey& publicKey, std::string* error,
                        std::vector<std::string>* changed) {
    auto fail = [&](const std::string& reason) {
        if (error) *error = reason;
        return false;
    };
    std::error_code ec;
    const fs::path stagingDir(packagePath(root, "neu"));
    if (!fs::exists(stagingDir / "fertig.txt", ec)) return fail("No completed update is waiting.");

    // Re-verify what is about to be applied: files may have been altered between download and apply.
    std::vector<std::uint8_t> manifestBytes, signature;
    if (!readFileBytes((stagingDir / "manifest.txt").string(), manifestBytes, UPDATE_MANIFEST_MAX) ||
        !readFileBytes((stagingDir / "manifest.sig").string(), signature, 4096)) {
        return fail("Staging area is incomplete.");
    }
    if (!verifySignature(manifestBytes.data(), manifestBytes.size(), signature.data(), signature.size(), publicKey)) {
        fs::remove(stagingDir / "fertig.txt", ec);
        return fail("Pending update signature is invalid. Nothing was changed.");
    }
    UpdateManifest next;
    std::string reason;
    if (!readManifest(std::string(manifestBytes.begin(), manifestBytes.end()), next, &reason)) return fail("Manifest is unreadable: " + reason);
    const PackageInfo local = readPackageInfo(root);
    if (local.isPackage && next.revision < local.revision) {
        fs::remove(stagingDir / "fertig.txt", ec);
        return fail("Pending update is older than the installed game.");
    }
    std::vector<const UpdateFile*> stagedFiles;
    for (const UpdateFile& uf : next.files) {
        const fs::path src = stagingDir / "dateien" / uf.path;
        Sha256Digest hash{};
        std::uint64_t size = 0;
        if (!fs::exists(src, ec)) {
            // Only allowed if the file in the game folder already matches the new manifest exactly.
            const fs::path dst = subPath(root, uf.path);
            if (sha256File(dst.string(), hash, &size) && size == uf.size && hash == uf.hash) {
                continue;
            }
            fs::remove(stagingDir / "fertig.txt", ec);
            return fail("A required update file is missing in staging (" + uf.path +
                        " - possibly removed by antivirus?). Nothing was changed.");
        }
        if (!sha256File(src.string(), hash, &size) || size != uf.size || hash != uf.hash) {
            fs::remove(stagingDir / "fertig.txt", ec);
            return fail("A staged file is corrupted or modified (" + uf.path + "). Nothing was changed.");
        }
        stagedFiles.push_back(&uf);
    }

    // Apply: move old files aside (paket\alt), move new files into place. Roll back on any error.
    // Retry rename: right after a restart, the old Milly process or Windows Defender may still
    // hold a file lock for a few hundred milliseconds (ERROR_SHARING_VIOLATION).
    auto renameWithRetry = [](const fs::path& from, const fs::path& to, std::error_code& errCode,
                              int maxAttempts = 16, int waitMs = 100) {
        for (int attempt = 0; attempt < maxAttempts; ++attempt) {
            errCode.clear();
            fs::rename(from, to, errCode);
            if (!errCode) return true;
            if (attempt + 1 < maxAttempts) {
                std::this_thread::sleep_for(std::chrono::milliseconds(waitMs));
            }
        }
        return false;
    };
    const fs::path backupDir = fs::path(packagePath(root, "alt")) / std::to_string(next.revision);
    struct Move {
        fs::path dst, src, backup;
        bool hadOld = false;
    };
    std::vector<Move> moves;
    auto rollback = [&]() {
        for (auto it = moves.rbegin(); it != moves.rend(); ++it) {
            std::error_code e2;
            renameWithRetry(it->dst, it->src, e2, 6, 50);
            if (it->hadOld) renameWithRetry(it->backup, it->dst, e2, 6, 50);
        }
    };
    for (const UpdateFile* uf : stagedFiles) {
        Move m;
        m.dst = subPath(root, uf->path);
        m.src = stagingDir / "dateien" / uf->path;
        m.backup = backupDir / uf->path;
        fs::create_directories(m.dst.parent_path(), ec);
        m.hadOld = fs::exists(m.dst, ec);
        if (m.hadOld) {
            fs::create_directories(m.backup.parent_path(), ec);
            fs::remove(m.backup, ec);
            if (!renameWithRetry(m.dst, m.backup, ec)) {
                rollback();
                return fail("File " + uf->path + " could not be replaced (" + ec.message() + "). Nothing was changed.");
            }
        }
        if (!renameWithRetry(m.src, m.dst, ec)) {
            const std::string msg = ec.message();
            std::error_code e2;
            if (m.hadOld) renameWithRetry(m.backup, m.dst, e2, 6, 50);
            rollback();
            return fail("File " + uf->path + " could not be applied (" + msg + "). Nothing was changed.");
        }
        moves.push_back(std::move(m));
        if (changed) changed->push_back(uf->path);
    }

    // Files no longer in the new revision are moving aside (not deleted). Errors here are non-fatal.
    std::vector<std::uint8_t> oldManifestBytes;
    UpdateManifest oldManifest;
    if (readFileBytes(packagePath(root, "manifest.txt"), oldManifestBytes, UPDATE_MANIFEST_MAX) &&
        readManifest(std::string(oldManifestBytes.begin(), oldManifestBytes.end()), oldManifest)) {
        for (const UpdateFile& uf : oldManifest.files) {
            const std::string k = toLowerAscii(uf.path);
            const bool keep = std::any_of(next.files.begin(), next.files.end(),
                                          [&](const UpdateFile& n) { return toLowerAscii(n.path) == k; });
            if (keep) continue;
            const fs::path dst = subPath(root, uf.path);
            if (!fs::exists(dst, ec)) continue;
            const fs::path backup = backupDir / uf.path;
            fs::create_directories(backup.parent_path(), ec);
            fs::remove(backup, ec);
            fs::rename(dst, backup, ec);
        }
    }

    // Finally the manifest itself: only now does the game have the new revision.
    if (!writeFileBytes(packagePath(root, "manifest.sig"), signature.data(), signature.size()) ||
        !writeFileBytes(packagePath(root, "manifest.txt"), manifestBytes.data(), manifestBytes.size())) {
        rollback();
        return fail("Could not save the new manifest.");
    }
    fs::remove_all(stagingDir, ec);
    return true;
}

void cleanupUpdateFiles(const std::string& root) {
    std::error_code ec;
    const fs::path oldDir(packagePath(root, "alt"));
    if (!fs::exists(oldDir, ec)) return;
    // Delete individually: a still-locked file (the old binary shortly after restart) won't block the rest.
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(oldDir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_regular_file(ec)) files.push_back(it->path());
    }
    for (const fs::path& f : files) fs::remove(f, ec);
    // Empty directories from deepest to shallowest.
    std::vector<fs::path> dirs;
    for (fs::recursive_directory_iterator it(oldDir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_directory(ec)) dirs.push_back(it->path());
    }
    std::sort(dirs.begin(), dirs.end(), [](const fs::path& a, const fs::path& b) { return a.string().size() > b.string().size(); });
    for (const fs::path& d : dirs) fs::remove(d, ec);
    fs::remove(oldDir, ec);
}

} // namespace milly
