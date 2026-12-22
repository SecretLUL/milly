// Automated tests for the self-updater (M5d, step 17): checksum, manifest, signature, and
// full end-to-end transfer over a real connection (server and game over localhost):
// update from A to B, modified file, modified manifest, wrong key, cancelled download,
// older revision, silent server.
#include "core/net.h"
#include "core/sha256.h"
#include "core/signature.h"
#include "core/update.h"

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

namespace fs = std::filesystem;
using namespace milly;

std::string hex(const Sha256Digest& w) {
    return toHex(w.data(), w.size());
}

#ifdef _WIN32
void writeTextFile(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

std::string readTextFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// A fresh, empty directory for a test.
fs::path testDir(const std::string& name) {
    const fs::path p = fs::temp_directory_path() / "milly_test_update" / name;
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p);
    return p;
}

// Creates a small game directory: executable, config, a large file (multiple chunks), and player files.
void buildGameDir(const fs::path& o, const std::string& version) {
    writeTextFile(o / "Milly.exe", "PROGRAM " + version);
    writeTextFile(o / "werte" / "weapons.toml", "damage = " + version + "\n");
    writeTextFile(o / "werte" / "player.toml", "speed = 5\n"); // stays identical across versions
    std::string big;
    for (int i = 0; i < 9000; ++i) big += "Line " + std::to_string(i) + " of version " + version + "\n";
    writeTextFile(o / "assets" / "sounds" / "big.dat", big); // ~250 KB = multiple chunks
    writeTextFile(o / "msvcp140.dll", "RUNTIME"); // does not belong in the manifest
}

void writePlayerFiles(const fs::path& o) {
    writeTextFile(o / "settings.toml", "player_name = \"Test\"\n");
    writeTextFile(o / "save.toml", "xp = 4711\n");
    writeTextFile(o / "save.backup.toml", "xp = 4700\n");
    writeTextFile(o / "builds.toml", "build = 1\n");
    writeTextFile(o / "output" / "spiel" / "log.txt", "old\n");
}

// Turns a game directory into a package: write and sign manifest.
void makePackage(const fs::path& o, std::uint64_t revision, const SecretKey& secret, std::uint16_t port) {
    UpdateManifest m;
    std::string err;
    REQUIRE_MESSAGE(buildManifest(o.string(), revision, "Version " + std::to_string(revision), m, &err), err);
    const std::string text = writeManifest(m);
    Signature sig{};
    REQUIRE(signMessage(reinterpret_cast<const std::uint8_t*>(text.data()), text.size(), secret, sig));
    writeTextFile(o / "paket" / "manifest.txt", text);
    writeTextFile(o / "paket" / "manifest.sig", std::string(sig.begin(), sig.end()));
    writeTextFile(o / "paket" / "quelle.toml", "server = \"127.0.0.1\"\nport = " + std::to_string(port) + "\n");
}

// A background server that only answers update requests (just like CoopServer does).
struct TestServer {
    NetServer net;
    UpdateSource source;
    std::atomic<bool> keepRunning{true};
    std::atomic<bool> silent{false}; // answers nothing (like an older server)
    std::atomic<int> chunksSent{0};
    // One-shot: cancels this download at the first request past a file's first chunk, then goes silent.
    // The rest of that file is never delivered, so the download cannot finish before noticing the cancel.
    std::atomic<UpdateProgress*> cancelMidFile{nullptr};
    std::thread worker;

    void start(std::uint16_t port) {
        std::string err;
        REQUIRE_MESSAGE(net.start(port, &err), err);
        worker = std::thread([this]() {
            std::vector<NetServer::Message> inbox;
            while (keepRunning.load()) {
                net.pollWait(inbox, 5);
                for (const NetServer::Message& n : inbox) {
                    PacketUpdateChunkRequest req;
                    if (cancelMidFile.load() && n.kind == NetServer::Message::Kind::Packet &&
                        n.packetKind == PacketKind::UpdateChunkRequest &&
                        unpackUpdateChunkRequest(n.data.data(), n.data.size(), req) && req.index != UPDATE_INDEX_MANIFEST &&
                        req.offset > 0) {
                        silent.store(true);
                        cancelMidFile.exchange(nullptr)->cancel.store(true);
                    }
                    if (silent.load()) continue;
                    if (n.kind == NetServer::Message::Kind::Packet && n.packetKind == PacketKind::UpdateChunkRequest) ++chunksSent;
                    handleUpdateRequest(net, n, &source);
                }
                net.flush();
            }
        });
    }
    ~TestServer() {
        keepRunning.store(false);
        if (worker.joinable()) worker.join();
        net.stop();
    }
};

UpdateJob jobFor(const fs::path& game, std::uint16_t port, const SecretKey& secret) {
    UpdateJob a;
    a.server = "127.0.0.1";
    a.port = port;
    a.root = game.string();
    a.publicKey = publicKeyFromSecret(secret);
    a.connectMs = 1500;
    a.idleMs = 4000;
    return a;
}
#endif

} // namespace

TEST_CASE("Updater: SHA-256 matches standard test vectors") {
    CHECK(hex(sha256("", 0)) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hex(sha256("abc", 3)) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string str = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    CHECK(hex(sha256(str.data(), str.size())) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // One million 'a's fed in uneven chunks (tests block boundaries).
    Sha256 s;
    const std::string a(1000000, 'a');
    std::size_t pos = 0, step = 1;
    while (pos < a.size()) {
        const std::size_t n = std::min(step, a.size() - pos);
        s.update(a.data() + pos, n);
        pos += n;
        step = step * 3 % 257 + 1;
    }
    CHECK(hex(s.finish()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // Hex roundtrip.
    Sha256Digest w = sha256("abc", 3), w2{};
    CHECK(fromHex(hex(w), w2.data(), w2.size()));
    CHECK(w == w2);
    CHECK(!fromHex("zz", w2.data(), 1));
    CHECK(!fromHex("abc", w2.data(), 1));
}

TEST_CASE("Updater: allowed and forbidden paths") {
    CHECK(isUpdatePathAllowed("Milly.exe"));
    CHECK(isUpdatePathAllowed("assets/sounds/shot 1.ogg"));
    CHECK(isUpdatePathAllowed("config/weapons.toml"));
    // Escaping the game directory:
    CHECK(!isUpdatePathAllowed("../evil.exe"));
    CHECK(!isUpdatePathAllowed("assets/../../evil.exe"));
    CHECK(!isUpdatePathAllowed("/windows/system32/x.dll"));
    CHECK(!isUpdatePathAllowed("C:/windows/x.dll"));
    CHECK(!isUpdatePathAllowed("assets\\x.ogg"));
    CHECK(!isUpdatePathAllowed("assets//x.ogg"));
    CHECK(!isUpdatePathAllowed("assets/./x.ogg"));
    CHECK(!isUpdatePathAllowed("assets/x.ogg."));
    CHECK(!isUpdatePathAllowed(""));
    CHECK(!isUpdatePathAllowed("assets/"));
    CHECK(!isUpdatePathAllowed("assets/kl\xC3\xA4nge.ogg")); // no non-ASCII / umlauts
    // Player files and the updater's own directory:
    CHECK(!isUpdatePathAllowed("settings.toml"));
    CHECK(!isUpdatePathAllowed("Einstellungen.TOML"));
    CHECK(!isUpdatePathAllowed("builds.toml"));
    CHECK(!isUpdatePathAllowed("save.toml"));
    CHECK(!isUpdatePathAllowed("save.backup.toml"));
    CHECK(!isUpdatePathAllowed("output/spiel/log.txt"));
    CHECK(!isUpdatePathAllowed("paket/manifest.txt"));
}

TEST_CASE("Updater: manifest write and read, corrupt manifests are rejected") {
    UpdateManifest m;
    m.revision = 202611241530ull;
    m.version = "24.11.2026 15:30";
    UpdateFile a;
    a.path = "Milly.exe";
    a.hash = sha256("one", 3);
    a.size = 5650944;
    UpdateFile b;
    b.path = "assets/sounds/shot 1.ogg";
    b.hash = sha256("two", 3);
    b.size = 0;
    m.files = {a, b};
    const std::string text = writeManifest(m);
    UpdateManifest g;
    std::string err;
    REQUIRE_MESSAGE(readManifest(text, g, &err), err);
    CHECK(g.revision == m.revision);
    CHECK(g.version == m.version);
    REQUIRE(g.files.size() == 2);
    CHECK(g.files[0].path == "Milly.exe");
    CHECK(g.files[0].size == 5650944);
    CHECK(g.files[0].hash == a.hash);
    CHECK(g.files[1].path == "assets/sounds/shot 1.ogg");
    CHECK(writeManifest(g) == text);

    // Truncated (missing "ende" line), foreign first line, forbidden path, duplicate path, wrong count.
    CHECK(!readManifest(text.substr(0, text.rfind("ende")), g));
    CHECK(!readManifest("something else\n" + text, g));
    std::string evil = text;
    evil.replace(evil.find("Milly.exe"), 9, "../Mi.exe");
    CHECK(!readManifest(evil, g));
    std::string dup = text;
    dup.replace(dup.find("assets/sounds/shot 1.ogg"), 24, "milly.EXE");
    CHECK(!readManifest(dup, g));
    std::string count = text;
    count.replace(count.find("ende 2"), 6, "ende 3");
    CHECK(!readManifest(count, g));
    CHECK(!readManifest("", g));
}

TEST_CASE("Updater: packet packing and unpacking") {
    CHECK(unpackUpdateInfoRequest(packUpdateInfoRequest().data(), packUpdateInfoRequest().size()));
    PacketUpdateInfo i;
    i.available = true;
    i.revision = 202611241530ull;
    i.version = "24.11.2026 15:30";
    i.manifestSize = 12345;
    i.signatureSize = 64;
    i.fileCount = 321;
    const auto bi = packUpdateInfo(i);
    PacketUpdateInfo i2;
    REQUIRE(unpackUpdateInfo(bi.data(), bi.size(), i2));
    CHECK(i2.available);
    CHECK(i2.revision == i.revision);
    CHECK(i2.version == i.version);
    CHECK(i2.manifestSize == 12345);
    CHECK(i2.fileCount == 321);
    CHECK(!unpackUpdateInfo(bi.data(), bi.size() - 3, i2));

    PacketUpdateChunkRequest a;
    a.revision = 7;
    a.index = UPDATE_INDEX_MANIFEST;
    a.offset = 1ull << 33;
    a.length = 4096;
    const auto ba = packUpdateChunkRequest(a);
    PacketUpdateChunkRequest a2;
    REQUIRE(unpackUpdateChunkRequest(ba.data(), ba.size(), a2));
    CHECK(a2.index == UPDATE_INDEX_MANIFEST);
    CHECK(a2.offset == (1ull << 33));
    CHECK(a2.length == 4096);

    PacketUpdateChunk s;
    s.revision = 7;
    s.index = 3;
    s.offset = 96;
    s.ok = true;
    s.data = {1, 2, 3, 4, 5};
    const auto bs = packUpdateChunk(s);
    PacketUpdateChunk s2;
    REQUIRE(unpackUpdateChunk(bs.data(), bs.size(), s2));
    CHECK(s2.ok);
    CHECK(s2.data == s.data);
    CHECK(!unpackUpdateChunk(bs.data(), bs.size() - 1, s2)); // length does not match payload
    // A foreign packet (different kind) is rejected.
    CHECK(!unpackUpdateChunk(bi.data(), bi.size(), s2));
}

#ifdef _WIN32

TEST_CASE("Updater: signature is only valid for this exact data and key") {
    REQUIRE(signatureAvailable());
    SecretKey secret{}, foreign{};
    REQUIRE(generateKeypair(secret));
    REQUIRE(generateKeypair(foreign));
    CHECK(secret != foreign);
    const std::string text = "milly-update 1\nstand 5\n";
    const auto* data = reinterpret_cast<const std::uint8_t*>(text.data());
    Signature sig{};
    REQUIRE(signMessage(data, text.size(), secret, sig));
    CHECK(verifySignature(data, text.size(), sig.data(), sig.size(), publicKeyFromSecret(secret)));
    // One character changed:
    std::string different = text;
    different[different.size() - 2] = '6';
    CHECK(!verifySignature(reinterpret_cast<const std::uint8_t*>(different.data()), different.size(), sig.data(), sig.size(),
                           publicKeyFromSecret(secret)));
    // Foreign key, modified signature, wrong length:
    CHECK(!verifySignature(data, text.size(), sig.data(), sig.size(), publicKeyFromSecret(foreign)));
    Signature corrupt = sig;
    corrupt[10] ^= 1;
    CHECK(!verifySignature(data, text.size(), corrupt.data(), corrupt.size(), publicKeyFromSecret(secret)));
    CHECK(!verifySignature(data, text.size(), sig.data(), sig.size() - 1, publicKeyFromSecret(secret)));
    const Signature empty{};
    CHECK(!verifySignature(data, text.size(), empty.data(), empty.size(), publicKeyFromSecret(secret)));
}

TEST_CASE("Updater: from version A to version B over a real connection") {
    const std::uint16_t port = 27961;
    SecretKey secret{};
    REQUIRE(generateKeypair(secret));
    const fs::path game = testDir("ab_game"), source = testDir("ab_source");
    buildGameDir(game, "A");
    writeTextFile(game / "assets" / "old.txt", "no longer exists in B");
    makePackage(game, 100, secret, port);
    writePlayerFiles(game);
    buildGameDir(source, "B");
    writeTextFile(source / "assets" / "icons" / "new.svg", "<svg/>"); // new in B, in a new folder
    makePackage(source, 200, secret, port);

    const PackageInfo before = readPackageInfo(game.string());
    REQUIRE(before.isPackage);
    CHECK(before.revision == 100);
    CHECK(before.server == "127.0.0.1");
    CHECK(before.port == port);

    TestServer server;
    std::string err;
    REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
    server.start(port);

    UpdateProgress f;
    const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
    REQUIRE_MESSAGE(b.result == UpdateReport::Result::Ready, b.message);
    CHECK(b.oldRevision == 100);
    CHECK(b.newRevision == 200);
    CHECK(b.filesDownloaded == 4);  // Milly.exe, weapons.toml, big.dat, new.svg
    CHECK(b.filesUnchanged == 1);   // player.toml
    CHECK(f.downloaded.load() == f.total.load());
    CHECK(server.chunksSent.load() > 6); // large file arrived in multiple chunks

    // Up to here, nothing in the game is modified: everything is in the staging area.
    CHECK(readTextFile(game / "Milly.exe") == "PROGRAM A");
    CHECK(readPackageInfo(game.string()).revision == 100);
    REQUIRE(hasPendingUpdate(game.string()));

    std::vector<std::string> changed;
    REQUIRE_MESSAGE(applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err, &changed), err);
    CHECK(changed.size() == 4);
    CHECK(readTextFile(game / "Milly.exe") == "PROGRAM B");
    CHECK(readTextFile(game / "werte" / "weapons.toml") == "damage = B\n");
    CHECK(readTextFile(game / "assets" / "sounds" / "big.dat") == readTextFile(source / "assets" / "sounds" / "big.dat"));
    CHECK(readTextFile(game / "assets" / "icons" / "new.svg") == "<svg/>");
    CHECK(!fs::exists(game / "assets" / "old.txt")); // no longer exists in B
    CHECK(readPackageInfo(game.string()).revision == 200);
    CHECK(!hasPendingUpdate(game.string()));
    // Player files and runtime DLL are untouched.
    CHECK(readTextFile(game / "settings.toml") == "player_name = \"Test\"\n");
    CHECK(readTextFile(game / "save.toml") == "xp = 4711\n");
    CHECK(readTextFile(game / "save.backup.toml") == "xp = 4700\n");
    CHECK(readTextFile(game / "builds.toml") == "build = 1\n");
    CHECK(readTextFile(game / "output" / "spiel" / "log.txt") == "old\n");
    CHECK(readTextFile(game / "msvcp140.dll") == "RUNTIME");
    // Old files are kept aside until cleaned up.
    CHECK(readTextFile(game / "paket" / "alt" / "200" / "Milly.exe") == "PROGRAM A");
    cleanupUpdateFiles(game.string());
    CHECK(!fs::exists(game / "paket" / "alt"));

    // Ask again: now up to date, nothing is downloaded.
    UpdateProgress f2;
    const UpdateReport b2 = downloadUpdate(jobFor(game, port, secret), f2);
    CHECK(b2.result == UpdateReport::Result::UpToDate);
    CHECK(b2.filesDownloaded == 0);
}

TEST_CASE("Updater: modified file, modified manifest, foreign key, and older revision are rejected") {
    const std::uint16_t port = 27962;
    SecretKey secret{}, foreign{};
    REQUIRE(generateKeypair(secret));
    REQUIRE(generateKeypair(foreign));
    const fs::path game = testDir("evil_game"), source = testDir("evil_source");
    buildGameDir(game, "A");
    makePackage(game, 100, secret, port);
    writePlayerFiles(game);
    buildGameDir(source, "B");
    makePackage(source, 200, secret, port);

    auto unchanged = [&]() {
        return readTextFile(game / "Milly.exe") == "PROGRAM A" && readTextFile(game / "werte" / "weapons.toml") == "damage = A\n" &&
               readPackageInfo(game.string()).revision == 100 && !hasPendingUpdate(game.string()) &&
               readTextFile(game / "save.toml") == "xp = 4711\n";
    };
    std::string err;

    SUBCASE("a file was modified on the server afterward (same size)") {
        TestServer server;
        REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
        writeTextFile(source / "Milly.exe", "PROGRAM X"); // after loading source: server does not notice
        server.start(port);
        UpdateProgress f;
        const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
        CHECK(b.result == UpdateReport::Result::Failed);
        CHECK_FALSE(b.message.empty());
        CHECK(unchanged());
        CHECK(!applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err));
        CHECK(unchanged());
    }
    SUBCASE("the manifest was modified (signature no longer matches)") {
        // An attacker swaps the executable and writes its checksum into the manifest; cannot sign it.
        writeTextFile(source / "Milly.exe", "PROGRAM X");
        UpdateManifest m;
        REQUIRE(buildManifest(source.string(), 200, "Version 200", m, &err));
        writeTextFile(source / "paket" / "manifest.txt", writeManifest(m)); // old signature remains
        TestServer server;
        REQUIRE_MESSAGE(server.source.load(source.string(), &err), err); // server itself does not verify signature
        server.start(port);
        UpdateProgress f;
        const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
        CHECK(b.result == UpdateReport::Result::Failed);
        CHECK_FALSE(b.message.empty());
        CHECK(b.filesDownloaded == 0);
        CHECK(server.chunksSent.load() <= 3); // only manifest and signature, not a single file
        CHECK(unchanged());
    }
    SUBCASE("the update is signed with a foreign key") {
        makePackage(source, 200, foreign, port);
        TestServer server;
        REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
        server.start(port);
        UpdateProgress f;
        const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
        CHECK(b.result == UpdateReport::Result::Failed);
        CHECK_FALSE(b.message.empty());
        CHECK(unchanged());
    }
    SUBCASE("the server offers an older valid revision (no downgrade)") {
        makePackage(source, 50, secret, port);
        TestServer server;
        REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
        server.start(port);
        UpdateProgress f;
        const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
        CHECK(b.result == UpdateReport::Result::UpToDate);
        CHECK(server.chunksSent.load() == 0);
        CHECK(unchanged());
    }
    SUBCASE("a file in staging was swapped after download") {
        TestServer server;
        REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
        server.start(port);
        UpdateProgress f;
        const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
        REQUIRE_MESSAGE(b.result == UpdateReport::Result::Ready, b.message);
        writeTextFile(game / "paket" / "neu" / "dateien" / "Milly.exe", "PROGRAM X");
        CHECK(!applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err));
        CHECK_FALSE(err.empty());
        CHECK(unchanged());
    }
    SUBCASE("a file in staging was deleted after download (e.g. antivirus): no silent skip") {
        TestServer server;
        REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
        server.start(port);
        UpdateProgress f;
        const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
        REQUIRE_MESSAGE(b.result == UpdateReport::Result::Ready, b.message);
        REQUIRE(fs::exists(game / "paket" / "neu" / "dateien" / "Milly.exe"));

        // Simulate antivirus: deletes Milly.exe from staging before applying.
        fs::remove(game / "paket" / "neu" / "dateien" / "Milly.exe");

        std::vector<std::string> changed;
        CHECK(!applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err, &changed));
        CHECK(err.find("Milly.exe") != std::string::npos);
        CHECK(changed.empty());
        // Nothing may be modified and revision must NOT jump to 200 ("up to date")!
        CHECK(unchanged());

        // Retrying cleanly re-downloads the missing file and applies the full update.
        UpdateProgress f2;
        const UpdateReport b2 = downloadUpdate(jobFor(game, port, secret), f2);
        REQUIRE_MESSAGE(b2.result == UpdateReport::Result::Ready, b2.message);
        CHECK(b2.filesDownloaded == 1); // only the missing Milly.exe re-downloaded
        REQUIRE_MESSAGE(applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err, &changed), err);
        CHECK(readTextFile(game / "Milly.exe") == "PROGRAM B");
        CHECK(readTextFile(game / "werte" / "weapons.toml") == "damage = B\n");
        CHECK(readPackageInfo(game.string()).revision == 200);
    }
    SUBCASE("same revision, but a local file is corrupt or missing: updater repairs instead of 'up to date'") {
        TestServer server;
        REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
        server.start(port);
        // First update cleanly to revision 200.
        UpdateProgress f1;
        const UpdateReport b1 = downloadUpdate(jobFor(game, port, secret), f1);
        REQUIRE_MESSAGE(b1.result == UpdateReport::Result::Ready, b1.message);
        REQUIRE_MESSAGE(applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err), err);
        REQUIRE(readPackageInfo(game.string()).revision == 200);

        // Now corrupt a local config file (e.g. old partial update or file corruption).
        writeTextFile(game / "werte" / "weapons.toml", "CORRUPT = ???\n");
        UpdateProgress f2;
        const UpdateReport b2 = downloadUpdate(jobFor(game, port, secret), f2);
        REQUIRE_MESSAGE(b2.result == UpdateReport::Result::Ready, b2.message);
        CHECK(b2.filesDownloaded == 1); // only the corrupted weapons.toml
        REQUIRE_MESSAGE(applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err), err);
        CHECK(readTextFile(game / "werte" / "weapons.toml") == "damage = B\n");
        CHECK(readPackageInfo(game.string()).revision == 200);

        // Afterward, cleanly up to date again with no network download.
        UpdateProgress f3;
        const UpdateReport b3 = downloadUpdate(jobFor(game, port, secret), f3);
        CHECK(b3.result == UpdateReport::Result::UpToDate);
        CHECK(b3.filesDownloaded == 0);
    }
    SUBCASE("an incompletely uploaded package is not offered by the server at all") {
        fs::remove(source / "werte" / "weapons.toml");
        UpdateSource q;
        CHECK(!q.load(source.string(), &err));
        CHECK(err.find("weapons.toml") != std::string::npos);
        CHECK(!q.ready());
    }
}

TEST_CASE("Updater: cancelled download changes nothing, next attempt resumes") {
    const std::uint16_t port = 27963;
    SecretKey secret{};
    REQUIRE(generateKeypair(secret));
    const fs::path game = testDir("cancel_game"), source = testDir("cancel_source");
    buildGameDir(game, "A");
    makePackage(game, 100, secret, port);
    buildGameDir(source, "B");
    makePackage(source, 200, secret, port);
    TestServer server;
    std::string err;
    REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
    server.start(port);

    // Cancel in the middle of big.dat (the only file with multiple chunks).
    UpdateProgress f;
    server.cancelMidFile.store(&f);
    const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
    CHECK(server.cancelMidFile.load() == nullptr); // the cancel really came from mid-file
    server.cancelMidFile.store(nullptr);
    server.silent.store(false);
    CHECK(b.result == UpdateReport::Result::Cancelled);
    CHECK(!hasPendingUpdate(game.string()));
    CHECK(!applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err));
    CHECK(readTextFile(game / "Milly.exe") == "PROGRAM A");
    CHECK(readTextFile(game / "assets" / "sounds" / "big.dat").find("version A") != std::string::npos);
    CHECK(readPackageInfo(game.string()).revision == 100);

    // Second attempt: what is already complete in staging is not downloaded again.
    UpdateProgress f2;
    const UpdateReport b2 = downloadUpdate(jobFor(game, port, secret), f2);
    REQUIRE_MESSAGE(b2.result == UpdateReport::Result::Ready, b2.message);
    CHECK(b2.filesDownloaded + b.filesDownloaded == 3); // Milly.exe, weapons.toml, big.dat: each exactly once
    REQUIRE_MESSAGE(applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err), err);
    CHECK(readTextFile(game / "Milly.exe") == "PROGRAM B");
    CHECK(readPackageInfo(game.string()).revision == 200);
}

TEST_CASE("Updater: silent or missing server does not stall the game") {
    const std::uint16_t port = 27964;
    SecretKey secret{};
    REQUIRE(generateKeypair(secret));
    const fs::path game = testDir("silent_game");
    buildGameDir(game, "A");
    makePackage(game, 100, secret, port);

    using Clock = std::chrono::steady_clock;
    {
        // Nobody is listening on the port.
        UpdateProgress f;
        UpdateJob a = jobFor(game, port, secret);
        a.connectMs = 700;
        const auto start = Clock::now();
        const UpdateReport b = downloadUpdate(a, f);
        CHECK(b.result == UpdateReport::Result::NoService);
        CHECK(std::chrono::duration<double>(Clock::now() - start).count() < 2.0);
    }
    {
        // An older server: accepts the connection but does not know the request.
        TestServer server;
        server.silent.store(true);
        server.start(port);
        UpdateProgress f;
        UpdateJob a = jobFor(game, port, secret);
        a.connectMs = 700;
        const auto start = Clock::now();
        const UpdateReport b = downloadUpdate(a, f);
        CHECK(b.result == UpdateReport::Result::NoService);
        CHECK(std::chrono::duration<double>(Clock::now() - start).count() < 3.0);
    }
    {
        // A server without a loaded update package.
        TestServer server;
        server.start(port);
        UpdateProgress f;
        const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
        CHECK(b.result == UpdateReport::Result::NoService);
    }
    CHECK(readTextFile(game / "Milly.exe") == "PROGRAM A");
    // A folder without package metadata is not a package: nothing is ever downloaded there.
    const fs::path noPackage = testDir("no_package");
    buildGameDir(noPackage, "A");
    CHECK(!readPackageInfo(noPackage.string()).isPackage);
    UpdateProgress f;
    CHECK(downloadUpdate(jobFor(noPackage, port, secret), f).result == UpdateReport::Result::Failed);
}

TEST_CASE("Updater: brief file lock during apply is overcome by retry, permanent lock rolls back cleanly") {
    SecretKey secret{};
    REQUIRE(generateKeypair(secret));

    SUBCASE("brief lock (~300 ms, e.g. previous process / antivirus) + offline apply from staging") {
        const std::uint16_t port = 27965;
        const fs::path game = testDir("lock_short_game"), source = testDir("lock_short_source");
        buildGameDir(game, "A");
        makePackage(game, 100, secret, port);
        buildGameDir(source, "B");
        makePackage(source, 200, secret, port);

        {
            TestServer server;
            std::string err;
            REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
            server.start(port);
            UpdateProgress f;
            const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
            REQUIRE_MESSAGE(b.result == UpdateReport::Result::Ready, b.message);
        }
        // Server is stopped: applying from staging (in-menu download + restart) needs no network anymore.
        REQUIRE(hasPendingUpdate(game.string()));
        CHECK(readTextFile(game / "Milly.exe") == "PROGRAM A");

        const std::wstring exePath = (game / "Milly.exe").wstring();
        HANDLE lock = CreateFileW(exePath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        REQUIRE(lock != INVALID_HANDLE_VALUE);
        std::thread releaser([lock]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            CloseHandle(lock);
        });

        std::string err;
        std::vector<std::string> changed;
        const bool ok = applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err, &changed);
        releaser.join();
        REQUIRE_MESSAGE(ok, err);
        CHECK(readTextFile(game / "Milly.exe") == "PROGRAM B");
        CHECK(readTextFile(game / "werte" / "weapons.toml") == "damage = B\n");
        CHECK(readPackageInfo(game.string()).revision == 200);
        CHECK(!hasPendingUpdate(game.string()));
    }

    SUBCASE("permanent file lock fails cleanly and atomically rolls back all previously swapped files") {
        const std::uint16_t port = 27966;
        const fs::path game = testDir("lock_long_game"), source = testDir("lock_long_source");
        buildGameDir(game, "A");
        makePackage(game, 100, secret, port);
        buildGameDir(source, "B");
        makePackage(source, 200, secret, port);

        {
            TestServer server;
            std::string err;
            REQUIRE_MESSAGE(server.source.load(source.string(), &err), err);
            server.start(port);
            UpdateProgress f;
            const UpdateReport b = downloadUpdate(jobFor(game, port, secret), f);
            REQUIRE_MESSAGE(b.result == UpdateReport::Result::Ready, b.message);
        }

        // Permanently lock config/weapons.toml (comes alphabetically after Milly.exe) -> rollback must rescue Milly.exe!
        const std::wstring tomlPath = (game / "werte" / "weapons.toml").wstring();
        HANDLE lock = CreateFileW(tomlPath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        REQUIRE(lock != INVALID_HANDLE_VALUE);

        std::string err;
        std::vector<std::string> changed;
        const bool ok = applyPendingUpdate(game.string(), publicKeyFromSecret(secret), &err, &changed);
        CloseHandle(lock);

        CHECK_FALSE(ok);
        CHECK(err.find("weapons.toml") != std::string::npos);
        CHECK(readTextFile(game / "Milly.exe") == "PROGRAM A");
        CHECK(readTextFile(game / "werte" / "weapons.toml") == "damage = A\n");
        CHECK(readPackageInfo(game.string()).revision == 100);
    }
}

#endif // _WIN32
