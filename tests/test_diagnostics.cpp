// Tests for diagnostics anonymization, DiagnosticsStore (rate limit, rotation, validation),
// and the anonymous HTTP endpoint POST /api/diagnostics without a Bearer token.
#include "core/diagnostics_memory.h"
#include "core/account.h"
#include "core/account_api.h"
#include "core/net.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace milly;

namespace {

struct TempDiagDir {
    std::filesystem::path path;
    explicit TempDiagDir(const char* name) {
        const auto t = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() / (std::string("milly_diag_") + name + "_" + std::to_string(t));
        std::filesystem::create_directories(path);
    }
    ~TempDiagDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

struct TestHttpReply {
    int status = 0;
    std::string body;
};

TestHttpReply sendTestHttp(std::uint16_t port, const std::string& method, const std::string& path,
                           const std::string& body = {}) {
    TestHttpReply res;
    REQUIRE(netInit());
#ifdef _WIN32
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s != INVALID_SOCKET);
#else
    int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s >= 0);
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    REQUIRE(::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0);

    std::string req = method + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n";
    req += "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;

    std::size_t sent = 0;
    while (sent < req.size()) {
        const int n = static_cast<int>(::send(s, req.data() + sent, static_cast<int>(req.size() - sent), 0));
        REQUIRE(n > 0);
        sent += static_cast<std::size_t>(n);
    }

    std::string raw;
    char buf[2048];
    for (;;) {
        const int n = static_cast<int>(::recv(s, buf, sizeof buf, 0));
        if (n <= 0) break;
        raw.append(buf, static_cast<std::size_t>(n));
    }
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
    netShutdown();

    const std::size_t sp = raw.find(' ');
    if (sp != std::string::npos) res.status = std::atoi(raw.c_str() + sp + 1);
    const std::size_t sep = raw.find("\r\n\r\n");
    if (sep != std::string::npos) res.body = raw.substr(sep + 4);
    return res;
}

} // namespace

TEST_CASE("Diagnostics: anonymization masks user paths, account names, and tokens cleanly") {
    const std::string raw =
        "Pfad1: C:\\Users\\Ammar\\Desktop\\milly\\Milly.exe\n"
        "Pfad2: d:/users/KumpelName/AppData/Local\n"
        "Online-Konto aktiv: KumpelName (Spielerlevel 12, 4800 XP)\n"
        "Angemeldet als AmmarNashar\n"
        "Benutzername geändert zu NeuerName99\n"
        "Authorization: Bearer sehr_geheimes_token_12345\n"
        "token = \"noch_ein_geheimnis\"\n"
        "GPU: NVIDIA GeForce RTX 4080 | Phase=frame_zeichnen_3d | Milly.exe + 0x1234\n";

    const std::string clean = anonymizeDiagnosticsText(raw);
    CHECK(clean.find("Ammar") == std::string::npos);
    CHECK(clean.find("KumpelName") == std::string::npos);
    CHECK(clean.find("NeuerName99") == std::string::npos);
    CHECK(clean.find("sehr_geheimes_token_12345") == std::string::npos);
    CHECK(clean.find("noch_ein_geheimnis") == std::string::npos);

    CHECK(clean.find("<USER>\\Desktop\\milly\\Milly.exe") != std::string::npos);
    CHECK(clean.find("<USER>/AppData/Local") != std::string::npos);
    CHECK(clean.find("Online-Konto aktiv: <ANONYMOUS> (Spielerlevel 12, 4800 XP)") != std::string::npos);
    CHECK(clean.find("Angemeldet als <ANONYMOUS>") != std::string::npos);
    CHECK(clean.find("Benutzername geändert zu <ANONYMOUS>") != std::string::npos);
    CHECK(clean.find("Bearer <REDACTED>") != std::string::npos);
    CHECK(clean.find("token = \"<REDACTED>\"") != std::string::npos);
    CHECK(clean.find("GPU: NVIDIA GeForce RTX 4080 | Phase=frame_zeichnen_3d | Milly.exe + 0x1234") != std::string::npos);
}

TEST_CASE("Diagnostics: DiagnosticsStore validates, anonymizes without IP, rate-limits, and rotates") {
    TempDiagDir tmp("store");
    DiagnosticsStore store(tmp.path.string(), true);

    DiagnosticsEntry entry;
    entry.type = "invalid";
    entry.report = "Test";
    int code = 0;
    std::string err;
    CHECK_FALSE(store.saveReport(entry, "1.2.3.4", nullptr, &err, &code));
    CHECK(code == 400);

    entry.type = "crash";
    entry.report.clear();
    CHECK_FALSE(store.saveReport(entry, "1.2.3.4", nullptr, &err, &code));
    CHECK(code == 400);

    entry.report.assign(65 * 1024, 'A');
    CHECK_FALSE(store.saveReport(entry, "1.2.3.4", nullptr, &err, &code));
    CHECK(code == 413);

    // Valid types + anonymization + no IP on disk.
    entry.type = "freeze";
    entry.version = "Build 20261127";
    entry.session = "ab12cd34";
    entry.report = "C:\\Users\\SecretFriend\\Milly.exe\nOnline-Konto aktiv: SecretFriend (Lv 3)";
    std::string file;
    REQUIRE(store.saveReport(entry, "203.0.113.77", &file, &err, &code));
    CHECK(code == 200);
    CHECK_FALSE(file.empty());

    const std::filesystem::path fullPath = tmp.path / "diagnostics" / file;
    REQUIRE(std::filesystem::exists(fullPath));
    std::ifstream in(fullPath, std::ios::binary);
    const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(content.find("203.0.113.77") == std::string::npos);
    CHECK(content.find("SecretFriend") == std::string::npos);
    CHECK(content.find("<USER>\\Milly.exe") != std::string::npos);
    CHECK(content.find("Online-Konto aktiv: <ANONYMOUS> (Lv 3)") != std::string::npos);

    // Rate limit per IP (20/h): 19 more succeed, the 21st returns 429.
    for (int i = 0; i < 19; ++i) {
        REQUIRE(store.saveReport(entry, "203.0.113.77", nullptr, &err, &code));
    }
    CHECK_FALSE(store.saveReport(entry, "203.0.113.77", nullptr, &err, &code));
    CHECK(code == 429);

    // Rotation > 200 files.
    TempDiagDir tmpRot("rot");
    DiagnosticsStore rotStore(tmpRot.path.string(), false);
    for (int i = 0; i < 205; ++i) {
        entry.type = (i % 2 == 0) ? "exception" : "unexpected_exit";
        REQUIRE(rotStore.saveReport(entry, "127.0.0.1", nullptr, &err, &code));
    }
    int count = 0;
    for (const auto& dirEntry : std::filesystem::directory_iterator(tmpRot.path / "diagnostics")) {
        if (dirEntry.path().extension() == ".txt") ++count;
    }
    CHECK(count <= 200);
}

TEST_CASE("Diagnostics: HTTP endpoint POST /api/diagnostics stores anonymously without Bearer token") {
    TempDiagDir tmp("http");
    std::string err;
    auto w = loadValues(std::string(MILLY_SOURCE_DIR "/config"), &err);
    REQUIRE_MESSAGE(w.has_value(), err);
    auto values = std::make_shared<const Values>(*w);

    auto accounts = std::make_shared<AccountStore>(tmp.path.string(), values, 2000);
    REQUIRE(accounts->init(&err));

    AccountApiServer api(accounts, nullptr, values, 27015);
    api.setDiagnosticsRateLimit(false);
    REQUIRE(api.start("127.0.0.1", 0, &err));

    const std::string json =
        "{\"type\":\"crash\",\"version\":\"Build 42\",\"session\":\"deadbeef\","
        "\"report\":\"Crash in C:\\\\Users\\\\Buddy\\\\Milly.exe\\nPhase=frame_zeichnen_3d\"}";
    const TestHttpReply reply = sendTestHttp(api.port(), "POST", "/api/diagnostics", json);
    CHECK(reply.status == 200);
    CHECK(reply.body.find("\"ok\":true") != std::string::npos);
    CHECK(reply.body.find("\"id\":\"") != std::string::npos);

    const TestHttpReply bad = sendTestHttp(api.port(), "POST", "/api/diagnostics", "not-json");
    CHECK(bad.status == 400);

    int fileCount = 0;
    for (const auto& dirEntry : std::filesystem::directory_iterator(tmp.path / "diagnostics")) {
        if (dirEntry.path().extension() == ".txt") {
            ++fileCount;
            std::ifstream in(dirEntry.path(), std::ios::binary);
            const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(content.find("Buddy") == std::string::npos);
            CHECK(content.find("127.0.0.1") == std::string::npos);
            CHECK(content.find("<USER>\\Milly.exe") != std::string::npos);
        }
    }
    CHECK(fileCount == 1);

    api.stop();
}
