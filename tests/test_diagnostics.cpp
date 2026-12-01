// Tests für Diagnose-Anonymisierung, DiagnoseSpeicher (Rate-Limit, Rotation, Validierung)
// und den anonymen HTTP-Endpunkt POST /api/diagnostics ohne Bearer-Token.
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

struct TempOrdnerDiag {
    std::filesystem::path pfad;
    explicit TempOrdnerDiag(const char* name) {
        const auto t = std::chrono::steady_clock::now().time_since_epoch().count();
        pfad = std::filesystem::temp_directory_path() / (std::string("milly_diag_") + name + "_" + std::to_string(t));
        std::filesystem::create_directories(pfad);
    }
    ~TempOrdnerDiag() {
        std::error_code ec;
        std::filesystem::remove_all(pfad, ec);
    }
};

struct TestHttpAnt {
    int status = 0;
    std::string body;
};

TestHttpAnt sendeTestHttp(std::uint16_t port, const std::string& methode, const std::string& pfad,
                          const std::string& body = {}) {
    TestHttpAnt res;
    REQUIRE(netzInitialisiere());
#ifdef _WIN32
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s != INVALID_SOCKET);
#else
    int s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s >= 0);
#endif
    sockaddr_in adr{};
    adr.sin_family = AF_INET;
    adr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &adr.sin_addr);
    REQUIRE(::connect(s, reinterpret_cast<const sockaddr*>(&adr), sizeof adr) == 0);

    std::string req = methode + " " + pfad + " HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n";
    req += "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;

    std::size_t gesendet = 0;
    while (gesendet < req.size()) {
        const int n = static_cast<int>(::send(s, req.data() + gesendet, static_cast<int>(req.size() - gesendet), 0));
        REQUIRE(n > 0);
        gesendet += static_cast<std::size_t>(n);
    }

    std::string roh;
    char buf[2048];
    for (;;) {
        const int n = static_cast<int>(::recv(s, buf, sizeof buf, 0));
        if (n <= 0) break;
        roh.append(buf, static_cast<std::size_t>(n));
    }
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
    netzBeende();

    const std::size_t sp = roh.find(' ');
    if (sp != std::string::npos) res.status = std::atoi(roh.c_str() + sp + 1);
    const std::size_t trenner = roh.find("\r\n\r\n");
    if (trenner != std::string::npos) res.body = roh.substr(trenner + 4);
    return res;
}

} // namespace

TEST_CASE("Diagnose: Anonymisierung maskiert Benutzerpfade, Kontonamen und Tokens sauber") {
    const std::string roh =
        "Pfad1: C:\\Users\\Ammar\\Desktop\\milly\\Milly.exe\n"
        "Pfad2: d:/users/KumpelName/AppData/Local\n"
        "Online-Konto aktiv: KumpelName (Spielerlevel 12, 4800 XP)\n"
        "Angemeldet als AmmarNashar\n"
        "Benutzername geändert zu NeuerName99\n"
        "Authorization: Bearer sehr_geheimes_token_12345\n"
        "token = \"noch_ein_geheimnis\"\n"
        "GPU: NVIDIA GeForce RTX 4080 | Phase=frame_zeichnen_3d | Milly.exe + 0x1234\n";

    const std::string sauber = anonymisiereDiagnoseText(roh);
    CHECK(sauber.find("Ammar") == std::string::npos);
    CHECK(sauber.find("KumpelName") == std::string::npos);
    CHECK(sauber.find("NeuerName99") == std::string::npos);
    CHECK(sauber.find("sehr_geheimes_token_12345") == std::string::npos);
    CHECK(sauber.find("noch_ein_geheimnis") == std::string::npos);

    CHECK(sauber.find("<USER>\\Desktop\\milly\\Milly.exe") != std::string::npos);
    CHECK(sauber.find("<USER>/AppData/Local") != std::string::npos);
    CHECK(sauber.find("Online-Konto aktiv: <ANONYMOUS> (Spielerlevel 12, 4800 XP)") != std::string::npos);
    CHECK(sauber.find("Angemeldet als <ANONYMOUS>") != std::string::npos);
    CHECK(sauber.find("Benutzername geändert zu <ANONYMOUS>") != std::string::npos);
    CHECK(sauber.find("Bearer <REDACTED>") != std::string::npos);
    CHECK(sauber.find("token = \"<REDACTED>\"") != std::string::npos);
    CHECK(sauber.find("GPU: NVIDIA GeForce RTX 4080 | Phase=frame_zeichnen_3d | Milly.exe + 0x1234") != std::string::npos);
}

TEST_CASE("Diagnose: DiagnoseSpeicher validiert, anonymisiert ohne IP, limitiert und rotiert") {
    TempOrdnerDiag tmp("speicher");
    DiagnoseSpeicher speicher(tmp.pfad.string(), true);

    DiagnoseEingang ein;
    ein.typ = "ungueltig";
    ein.bericht = "Test";
    int code = 0;
    std::string fehler;
    CHECK_FALSE(speicher.speichereBericht(ein, "1.2.3.4", nullptr, &fehler, &code));
    CHECK(code == 400);

    ein.typ = "crash";
    ein.bericht.clear();
    CHECK_FALSE(speicher.speichereBericht(ein, "1.2.3.4", nullptr, &fehler, &code));
    CHECK(code == 400);

    ein.bericht.assign(65 * 1024, 'A');
    CHECK_FALSE(speicher.speichereBericht(ein, "1.2.3.4", nullptr, &fehler, &code));
    CHECK(code == 413);

    // Gültige Typen + Anonymisierung + keine IP auf Platte.
    ein.typ = "freeze";
    ein.version = "Stand 20261127";
    ein.sitzung = "ab12cd34";
    ein.bericht = "C:\\Users\\GeheimerFreund\\Milly.exe\nOnline-Konto aktiv: GeheimerFreund (Lv 3)";
    std::string datei;
    REQUIRE(speicher.speichereBericht(ein, "203.0.113.77", &datei, &fehler, &code));
    CHECK(code == 200);
    CHECK_FALSE(datei.empty());

    const std::filesystem::path voll = tmp.pfad / "diagnostics" / datei;
    REQUIRE(std::filesystem::exists(voll));
    std::ifstream in(voll, std::ios::binary);
    const std::string inhalt((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(inhalt.find("203.0.113.77") == std::string::npos);
    CHECK(inhalt.find("GeheimerFreund") == std::string::npos);
    CHECK(inhalt.find("<USER>\\Milly.exe") != std::string::npos);
    CHECK(inhalt.find("Online-Konto aktiv: <ANONYMOUS> (Lv 3)") != std::string::npos);

    // Rate-Limit pro IP (20/h): 19 weitere klappen, der 21. gibt 429.
    for (int i = 0; i < 19; ++i) {
        REQUIRE(speicher.speichereBericht(ein, "203.0.113.77", nullptr, &fehler, &code));
    }
    CHECK_FALSE(speicher.speichereBericht(ein, "203.0.113.77", nullptr, &fehler, &code));
    CHECK(code == 429);

    // Rotation > 200 Dateien.
    TempOrdnerDiag tmpRot("rot");
    DiagnoseSpeicher rotSpeicher(tmpRot.pfad.string(), false);
    for (int i = 0; i < 205; ++i) {
        ein.typ = (i % 2 == 0) ? "exception" : "unexpected_exit";
        REQUIRE(rotSpeicher.speichereBericht(ein, "127.0.0.1", nullptr, &fehler, &code));
    }
    int anzahl = 0;
    for (const auto& eintrag : std::filesystem::directory_iterator(tmpRot.pfad / "diagnostics")) {
        if (eintrag.path().extension() == ".txt") ++anzahl;
    }
    CHECK(anzahl <= 200);
}

TEST_CASE("Diagnose: HTTP-Endpunkt POST /api/diagnostics speichert anonym ohne Bearer-Token") {
    TempOrdnerDiag tmp("http");
    std::string fehler;
    auto w = ladeWerte(std::string(MILLY_SOURCE_DIR "/config"), &fehler);
    REQUIRE_MESSAGE(w.has_value(), fehler);
    auto werte = std::make_shared<const Werte>(*w);

    auto konten = std::make_shared<KontoSpeicher>(tmp.pfad.string(), werte, 2000);
    REQUIRE(konten->initialisiere(&fehler));

    KontoApiServer api(konten, nullptr, werte, 27015);
    api.setzeDiagnoseRateLimit(false);
    REQUIRE(api.starte("127.0.0.1", 0, &fehler));

    const std::string json =
        "{\"type\":\"crash\",\"version\":\"Stand 42\",\"session\":\"deadbeef\","
        "\"report\":\"Crash in C:\\\\Users\\\\Kumpel\\\\Milly.exe\\nPhase=frame_zeichnen_3d\"}";
    const TestHttpAnt ant = sendeTestHttp(api.port(), "POST", "/api/diagnostics", json);
    CHECK(ant.status == 200);
    CHECK(ant.body.find("\"ok\":true") != std::string::npos);
    CHECK(ant.body.find("\"id\":\"") != std::string::npos);

    const TestHttpAnt kaputt = sendeTestHttp(api.port(), "POST", "/api/diagnostics", "kein-json");
    CHECK(kaputt.status == 400);

    int dateiAnzahl = 0;
    for (const auto& eintrag : std::filesystem::directory_iterator(tmp.pfad / "diagnostics")) {
        if (eintrag.path().extension() == ".txt") {
            ++dateiAnzahl;
            std::ifstream in(eintrag.path(), std::ios::binary);
            const std::string inhalt((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(inhalt.find("Kumpel") == std::string::npos);
            CHECK(inhalt.find("127.0.0.1") == std::string::npos);
            CHECK(inhalt.find("<USER>\\Milly.exe") != std::string::npos);
        }
    }
    CHECK(dateiAnzahl == 1);

    api.stoppe();
}
