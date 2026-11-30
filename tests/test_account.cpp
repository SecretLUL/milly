// Tests für das Konten-System, PBKDF2-HMAC-SHA256, HTTP-API, Anti-Cheat-Loadouts
// und parallele Online-Solo- & Koop-Räume (M6). Läuft unter Windows und Linux.
#include "core/build.h"
#include "core/account.h"
#include "core/account_api.h"
#include "core/coop_server.h"
#include "core/net.h"
#include "core/update.h"
#include "core/values.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <unordered_map>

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

std::shared_ptr<const Werte> ladeTestWerte() {
    std::string fehler;
    const std::string pfad = std::string(MILLY_QUELLORDNER) + "/config";
    auto w = ladeWerte(pfad, &fehler);
    REQUIRE_MESSAGE(w.has_value(), fehler);
    return std::make_shared<const Werte>(*w);
}

struct TempOrdner {
    std::filesystem::path pfad;
    explicit TempOrdner(const char* name) {
        const auto t = std::chrono::steady_clock::now().time_since_epoch().count();
        pfad = std::filesystem::temp_directory_path() / (std::string("milly_") + name + "_" + std::to_string(t));
        std::filesystem::create_directories(pfad);
    }
    ~TempOrdner() {
        std::error_code ec;
        std::filesystem::remove_all(pfad, ec);
    }
};

// Einfacher HTTP/1.1-Client für Localhost-Tests (funktioniert unter Windows und Linux).
struct TestHttpAntwort {
    int status = 0;
    std::string body;
};

TestHttpAntwort testHttp(std::uint16_t port, const std::string& methode, const std::string& pfad,
                         const std::string& body = {}, const std::string& token = {}) {
    TestHttpAntwort res;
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
    if (!token.empty()) req += "Authorization: Bearer " + token + "\r\n";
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

TEST_CASE("Konto: HMAC-SHA256 und PBKDF2-HMAC-SHA256 stimmen mit Standard-Testvektoren überein") {
    // RFC 4231 Test Case 2: key = "Jefe", data = "what do ya want for nothing?"
    const std::string key = "Jefe";
    const std::string data = "what do ya want for nothing?";
    const Sha256Wert mac = hmacSha256(key.data(), key.size(), data.data(), data.size());
    CHECK(alsHex(mac.data(), mac.size()) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");

    // PBKDF2-HMAC-SHA256 Standard-Vektor: password="password", salt="salt", c=1, dkLen=32
    const std::string salt = "salt";
    const Sha256Wert dk1 = pbkdf2HmacSha256("password", reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), 1);
    CHECK(alsHex(dk1.data(), dk1.size()) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");

    // c=2
    const Sha256Wert dk2 = pbkdf2HmacSha256("password", reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), 2);
    CHECK(alsHex(dk2.data(), dk2.size()) == "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");

    // c=4096
    const Sha256Wert dk4096 = pbkdf2HmacSha256("password", reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), 4096);
    CHECK(alsHex(dk4096.data(), dk4096.size()) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
}

TEST_CASE("Konto: Validierung, Registrierung, Login, Token, Rate-Limit und Anti-Cheat-Loadout") {
    TempOrdner tmp("konto_unit");
    auto werte = ladeTestWerte();
    // 2000 Runden im Unit-Test für schnelle Laufzeit (in Produktion: 210.000).
    KontoSpeicher speicher(tmp.pfad.string(), werte, 2000);
    std::string fehler;
    REQUIRE(speicher.initialisiere(&fehler));

    CHECK_FALSE(benutzernameGueltig("ab"));
    CHECK_FALSE(benutzernameGueltig("../hack"));
    CHECK_FALSE(benutzernameGueltig("ammar nashar"));
    CHECK(benutzernameGueltig("Ammar_99"));
    CHECK(normalisiereBenutzername("Ammar_99") == "ammar_99");
    CHECK_FALSE(passwortGueltig("kurz"));
    CHECK(passwortGueltig("GeheimesPasswort123"));

    // Registrieren + doppelter Name (anderer Groß-/Kleinschreibung) abgelehnt.
    std::string token1, name1;
    REQUIRE(speicher.registriere("Ammar", "StarkesPasswort1!", "1.2.3.4", &token1, &name1, &fehler));
    CHECK(name1 == "Ammar");
    CHECK_FALSE(token1.empty());
    CHECK_FALSE(speicher.registriere("ammar", "AnderesPasswort2!", "1.2.3.5", nullptr, nullptr, &fehler));

    // Token-Prüfung & Abmelden.
    std::string kid, anzeige;
    REQUIRE(speicher.pruefeToken(token1, &kid, &anzeige));
    CHECK(kid == "ammar");
    CHECK(anzeige == "Ammar");
    REQUIRE(speicher.abmelden(token1));
    CHECK_FALSE(speicher.pruefeToken(token1, &kid, &anzeige));

    // Falsch anmelden scheitert, richtig anmelden liefert neues Token.
    CHECK_FALSE(speicher.anmelden("Ammar", "FalschesPasswort", "1.2.3.4", nullptr, nullptr, &fehler));
    std::string token2;
    REQUIRE(speicher.anmelden("ammar", "StarkesPasswort1!", "1.2.3.4", &token2, &anzeige, &fehler));
    CHECK(anzeige == "Ammar");
    CHECK(speicher.pruefeToken(token2, &kid, &anzeige));

    // Anti-Cheat: Level-1-Konto versucht gesperrte Schrotflinte (ab Lv 10) + gesperrte Rauchgranate + gesperrten Perk „Zäh“ zu speichern.
    BauSpeicher cheatBau;
    cheatBau.aktuell.primaer = WaffenKlasse::Schrotflinte;
    cheatBau.aktuell.rauch = true;
    cheatBau.aktuell.perks[2] = "zaeh";
    BauSpeicher sauber;
    REQUIRE(speicher.speichereBauten("ammar", cheatBau, &sauber, &fehler));
    CHECK(sauber.aktuell.primaer == WaffenKlasse::Sturmgewehr); // zurückgesetzt auf freigeschaltetes M4A1
    CHECK_FALSE(sauber.aktuell.rauch);
    CHECK(sauber.aktuell.perks[2].empty());

    // Spieler-Profil (30.11.2026): Der Server entfernt gesperrte, falsch einsortierte und unbekannte Teile und
    // behält freie – beim Speichern und beim nächsten Laden des Profils.
    BauSpeicher cheatAussehen;
    cheatAussehen.aussehen.skin = "skin_vex";                // gesperrt (3 VEX-Siege)
    cheatAussehen.aussehen.kopf = "gesicht_sonnenbrille";    // gehört in den Platz „gesicht“
    cheatAussehen.aussehen.ruecken = "gibts_nicht";          // unbekannt
    cheatAussehen.aussehen.bild = "bild_fadenkreuz";         // frei
    cheatAussehen.aussehen.banner = "banner_flecken";        // frei
    REQUIRE(speicher.speichereBauten("ammar", cheatAussehen, &sauber, &fehler));
    CHECK(sauber.aussehen.skin.empty());
    CHECK(sauber.aussehen.kopf.empty());
    CHECK(sauber.aussehen.ruecken.empty());
    CHECK(sauber.aussehen.bild == "bild_fadenkreuz");
    CHECK(sauber.aussehen.banner == "banner_flecken");
    KontoProfil profilNachher;
    REQUIRE(speicher.ladeProfil("ammar", &profilNachher, &fehler));
    CHECK(profilNachher.bauten.aussehen == sauber.aussehen);

    // Einmal-Ticket: exakt einmal einlösbar.
    std::string ticket;
    REQUIRE(speicher.erzeugeSpielTicket("ammar", SpielModusWunsch::Solo, true, {}, &ticket, &fehler));
    SpielTicketDaten td;
    REQUIRE(speicher.loeseSpielTicketEin(ticket, &td));
    CHECK(td.kontoId == "ammar");
    CHECK(td.modus == SpielModusWunsch::Solo);
    CHECK_FALSE(speicher.loeseSpielTicketEin(ticket, &td));

    // Rate-Limit blockt nach 10 Fehlversuchen.
    for (int i = 0; i < 10; ++i) {
        (void)speicher.anmelden("Ammar", "Falsch12345", "9.9.9.9", nullptr, nullptr, &fehler);
    }
    CHECK_FALSE(speicher.anmelden("Ammar", "StarkesPasswort1!", "9.9.9.9", nullptr, nullptr, &fehler));
    CHECK(fehler.find("Zu viele") != std::string::npos);
}

TEST_CASE("Konto-API & Multi-Raum-Server: Paralleles Online-Solo + Koop, Ticket-Pflicht & Server-Fortschritt") {
    TempOrdner tmp("konto_e2e");
    auto werte = ladeTestWerte();
    auto konten = std::make_shared<KontoSpeicher>(tmp.pfad.string(), werte, 2000);
    std::string fehler;
    REQUIRE(konten->initialisiere(&fehler));

    KoopServer server(werte, false, konten);
    REQUIRE(server.starte(0, &fehler));
    const std::uint16_t udpPort = server.port();

    KontoApiServer api(konten, &server, werte, udpPort);
    REQUIRE(api.starte("127.0.0.1", 0, &fehler));
    const std::uint16_t apiPort = api.port();

    // 1. Healthcheck & Registrierung zweier Spieler über HTTP-API.
    const auto gesund = testHttp(apiPort, "GET", "/api/gesund");
    CHECK(gesund.status == 200);
    CHECK(gesund.body.find("\"ok\":true") != std::string::npos);

    const auto reg1 = testHttp(apiPort, "POST", "/api/registrieren",
                               "{\"name\":\"Ammar\",\"passwort\":\"Geheim1234!\"}");
    REQUIRE(reg1.status == 200);
    std::unordered_map<std::string, std::string> f1;
    REQUIRE(jsonParseFlach(reg1.body, f1));
    const std::string tok1 = f1["token"];
    REQUIRE_FALSE(tok1.empty());

    const auto reg2 = testHttp(apiPort, "POST", "/api/registrieren",
                               "{\"name\":\"Freund\",\"passwort\":\"Geheim5678!\"}");
    REQUIRE(reg2.status == 200);
    std::unordered_map<std::string, std::string> f2;
    REQUIRE(jsonParseFlach(reg2.body, f2));
    const std::string tok2 = f2["token"];
    REQUIRE_FALSE(tok2.empty());

    // 2. Unangemeldeter UDP-Client ohne Ticket wird abgelehnt!
    {
        NetzClient unauth;
        REQUIRE(unauth.verbinde("127.0.0.1", udpPort, &fehler));
        bool abgelehnt = false;
        bool halloGesendet = false;
        for (int i = 0; i < 80 && !abgelehnt; ++i) {
            server.schritt();
            std::vector<NetzClient::Nachricht> msgs;
            unauth.aktualisiere(msgs);
            for (const auto& m : msgs) {
                if (m.art == NetzClient::Nachricht::Art::Verbunden && !halloGesendet) {
                    PaketHallo h;
                    h.name = "Hacker";
                    unauth.sende(packeHallo(h), true);
                    halloGesendet = true;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen w;
                    REQUIRE(entpackeWillkommen(m.daten.data(), m.daten.size(), w));
                    CHECK_FALSE(w.angenommen);
                    abgelehnt = true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(abgelehnt);
        unauth.trenne();
    }

    // 3. Spieler 1 holt Solo-Ticket, Spieler 2 holt Koop-Erstellen-Ticket -> BEIDE spielen gleichzeitig!
    const auto t1Res = testHttp(apiPort, "POST", "/api/ticket", "{\"modus\":\"solo\"}", tok1);
    REQUIRE(t1Res.status == 200);
    std::unordered_map<std::string, std::string> tf1;
    REQUIRE(jsonParseFlach(t1Res.body, tf1));

    const auto t2Res = testHttp(apiPort, "POST", "/api/ticket", "{\"modus\":\"koop_erstellen\",\"privat\":\"0\"}", tok2);
    REQUIRE(t2Res.status == 200);
    std::unordered_map<std::string, std::string> tf2;
    REQUIRE(jsonParseFlach(t2Res.body, tf2));

    NetzClient cSolo, cKoop;
    REQUIRE(cSolo.verbinde("127.0.0.1", udpPort, &fehler));
    REQUIRE(cKoop.verbinde("127.0.0.1", udpPort, &fehler));

    bool soloGestartet = false, soloSyncErhalten = false, koopInLobby = false;
    bool soloHallo = false, koopHallo = false;
    std::string koopCode;
    for (int i = 0; i < 120 && !(soloGestartet && soloSyncErhalten && koopInLobby); ++i) {
        server.schritt();
        std::vector<NetzClient::Nachricht> m1, m2;
        cSolo.aktualisiere(m1);
        for (const auto& m : m1) {
            if (m.art == NetzClient::Nachricht::Art::Verbunden && !soloHallo) {
                PaketHallo h;
                h.ticket = tf1["ticket"];
                cSolo.sende(packeHallo(h), true);
                soloHallo = true;
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::RundeStart) {
                PaketRundeStart rs;
                REQUIRE(entpackeRundeStart(m.daten.data(), m.daten.size(), rs));
                CHECK(rs.istSolo);
                soloGestartet = true;
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::FortschrittSync) {
                soloSyncErhalten = true;
            }
        }
        cKoop.aktualisiere(m2);
        for (const auto& m : m2) {
            if (m.art == NetzClient::Nachricht::Art::Verbunden && !koopHallo) {
                PaketHallo h;
                h.ticket = tf2["ticket"];
                cKoop.sende(packeHallo(h), true);
                koopHallo = true;
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen) {
                PaketWillkommen w;
                REQUIRE(entpackeWillkommen(m.daten.data(), m.daten.size(), w));
                CHECK(w.angenommen);
                CHECK_FALSE(w.istSolo);
                CHECK(w.mitKonto);
                koopCode = w.raumCode;
                koopInLobby = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(soloGestartet);
    CHECK(soloSyncErhalten);
    CHECK(koopInLobby);
    CHECK(server.raumAnzahl() == 2); // 2 parallele Räume aktiv (Solo + Koop)!

    // 4. GET /api/raeume zeigt den öffentlichen Koop-Raum (aber NICHT den privaten Solo-Raum!).
    const auto raeumeRes = testHttp(apiPort, "GET", "/api/raeume", {}, tok1);
    REQUIRE(raeumeRes.status == 200);
    CHECK(raeumeRes.body.find(koopCode) != std::string::npos);
    CHECK(raeumeRes.body.find("SOLO") == std::string::npos);

    // Während einer laufenden Runde lehnt der Server das Umbenennen sauber ab (409).
    CHECK(testHttp(apiPort, "POST", "/api/name", "{\"name\":\"SecretLUL\"}", tok1).status == 409);

    // 5. Online-Solo pausieren und Runde sauber auf dem Server beenden.
    PaketLobbyAktion pauseAn;
    pauseAn.pauseSetzen = true;
    pauseAn.pausiert = true;
    cSolo.sende(packeLobbyAktion(pauseAn), true);
    for (int i = 0; i < 15; ++i) {
        server.schritt();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    PaketLobbyAktion rundeAus;
    rundeAus.rundeBeenden = true;
    cSolo.sende(packeLobbyAktion(rundeAus), true);
    bool endeSync = false;
    for (int i = 0; i < 60 && !endeSync; ++i) {
        server.schritt();
        std::vector<NetzClient::Nachricht> m1;
        cSolo.aktualisiere(m1);
        for (const auto& m : m1) {
            if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::FortschrittSync) {
                PaketFortschrittSync fs;
                if (entpackeFortschrittSync(m.daten.data(), m.daten.size(), fs) && fs.rundeBeendet) {
                    endeSync = true;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(endeSync);

    cSolo.trenne();
    for (int i = 0; i < 15; ++i) {
        server.schritt();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }

    // 6. Außerhalb einer Runde: Kontonamen über POST /api/name ändern (Duplikat abgelehnt, neuer Name klappt & neues Token).
    const auto dupName = testHttp(apiPort, "POST", "/api/name", "{\"name\":\"Freund\"}", tok1);
    CHECK(dupName.status == 409);
    const auto neuName = testHttp(apiPort, "POST", "/api/name", "{\"name\":\"SecretLUL\"}", tok1);
    REQUIRE(neuName.status == 200);
    std::unordered_map<std::string, std::string> nf;
    REQUIRE(jsonParseFlach(neuName.body, nf));
    CHECK(nf["name"] == "SecretLUL");
    REQUIRE_FALSE(nf["token"].empty());
    CHECK(testHttp(apiPort, "GET", "/api/profil", {}, tok1).status == 401);
    const auto neuProfil = testHttp(apiPort, "GET", "/api/profil", {}, nf["token"]);
    REQUIRE(neuProfil.status == 200);
    CHECK(neuProfil.body.find("\"name\":\"SecretLUL\"") != std::string::npos);

    cKoop.trenne();
    api.stoppe();
    server.stoppe();
}

// Online-Solo, „Nochmal“ aus der Auswertung (24.11.2026, Ammar: „Ich bin gestorben, hab auf nochmal spielen gedrückt
// und nun hänge ich im Spawn fest. Ich kann mich nicht bewegen und kann unendlich lang nachladen“).
// Das Spiel zählt seine Eingaben und beginnt bei jeder neuen Runde wieder bei 1. Zwischen dem Klick auf „Nochmal“ und
// der Nachricht „Runde gestartet“ schickt es aber noch ein paar Eingaben mit den hohen Nummern der alten Runde. Kamen
// die beim Server nach dem Neustart an, hielt er sie für den neuesten Stand und verwarf danach alle Eingaben der neuen
// Runde als „veraltet“: Die Figur stand still, bis die neue Zählung die alte eingeholt hatte (nach so vielen Minuten,
// wie die alte Runde gedauert hatte).
TEST_CASE("Online-Solo: Nach Nochmal nimmt der Server die Eingaben der neuen Runde an, auch wenn die Zaehlung neu beginnt") {
    TempOrdner tmp("konto_nochmal");
    // Für den Test: Die Vorbereitung dauert lange (keine Gegner stören), und die eigene Splittergranate ist tödlich.
    // So lässt sich die Runde sicher beenden: Granate in der Hand behalten, bis sie zündet.
    Werte geaendert = *ladeTestWerte();
    geaendert.wellen.vorbereitung = 3600.0f;
    geaendert.splitter.schaden = 100000.0f;
    const auto werte = std::make_shared<const Werte>(geaendert);
    auto konten = std::make_shared<KontoSpeicher>(tmp.pfad.string(), werte, 2000);
    std::string fehler;
    REQUIRE(konten->initialisiere(&fehler));
    KoopServer server(werte, false, konten);
    REQUIRE(server.starte(0, &fehler));
    KontoApiServer api(konten, &server, werte, server.port());
    REQUIRE(api.starte("127.0.0.1", 0, &fehler));

    const auto reg = testHttp(api.port(), "POST", "/api/registrieren", "{\"name\":\"Ammar\",\"passwort\":\"Geheim1234!\"}");
    REQUIRE(reg.status == 200);
    std::unordered_map<std::string, std::string> rf, tf;
    REQUIRE(jsonParseFlach(reg.body, rf));
    const auto ticket = testHttp(api.port(), "POST", "/api/ticket", "{\"modus\":\"solo\"}", rf["token"]);
    REQUIRE(ticket.status == 200);
    REQUIRE(jsonParseFlach(ticket.body, tf));

    NetzClient client;
    REQUIRE(client.verbinde("127.0.0.1", server.port(), &fehler));

    int rundenStarts = 0;
    bool halloGesendet = false;
    std::uint32_t bestaetigt = 0; // aus dem letzten Snapshot: bis zu welcher Eingabe der Server gerechnet hat
    WellenPhase snapPhase = WellenPhase::Aus; // aus dem letzten Snapshot: die Phase, die das Spiel sieht
    int rundeBeendetSync = 0;                 // so oft hat der Server „Runde gebucht“ gemeldet
    bool rundeVorbeiGemeldet = false;         // das Ereignis „Runde vorbei“ kam beim Spiel an
    auto lies = [&]() {
        std::vector<NetzClient::Nachricht> msgs;
        client.aktualisiere(msgs);
        for (const auto& m : msgs) {
            if (m.art == NetzClient::Nachricht::Art::Verbunden && !halloGesendet) {
                PaketHallo h;
                h.ticket = tf["ticket"];
                client.sende(packeHallo(h), true);
                halloGesendet = true;
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::RundeStart) {
                ++rundenStarts;
                bestaetigt = 0;
                snapPhase = WellenPhase::Aus;
                rundeVorbeiGemeldet = false;
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Snapshot) {
                PaketSnapshot sn;
                if (entpackeSnapshot(m.daten.data(), m.daten.size(), sn)) {
                    bestaetigt = sn.bestaetigteSeq;
                    snapPhase = sn.wellen.phase;
                }
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::FortschrittSync) {
                PaketFortschrittSync fs;
                if (entpackeFortschrittSync(m.daten.data(), m.daten.size(), fs) && fs.rundeBeendet) ++rundeBeendetSync;
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::EreignisPaket) {
                PaketEreignis ep;
                if (entpackeEreignis(m.daten.data(), m.daten.size(), ep)) {
                    for (const Ereignis& e : ep.ereignisse) rundeVorbeiGemeldet = rundeVorbeiGemeldet || e.art == EreignisArt::RundeVorbei;
                }
            }
        }
    };
    // Ein Takt: das Spiel schickt (höchstens) eine Eingabe, der Server rechnet einen Takt, das Spiel liest die Antwort.
    auto takt = [&](std::uint32_t seq, std::uint32_t tasten) {
        if (seq > 0) {
            PaketClientEingabe ce;
            ce.seq = seq;
            ce.eingabe.tasten = tasten;
            client.sende(packeClientEingabe(ce), false);
        }
        lies(); // schickt das Paket auch wirklich los
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.schritt();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        lies();
    };
    auto ort = [&]() {
        REQUIRE(server.spiel() != nullptr);
        return server.spiel()->zustandFuerSpieler(0).spieler.ort;
    };
    auto phase = [&]() { return server.spiel() ? server.spiel()->zustand().wellen.phase : WellenPhase::Ende; };
    auto warteAufRunde = [&](int nummer) {
        for (int i = 0; i < 400 && rundenStarts < nummer; ++i) takt(0, 0);
        REQUIRE(rundenStarts == nummer);
    };
    // Läuft 240 Takte (4 s) vorwärts, Zählung ab `ersteSeq`. Liefert, wie weit die Figur auf dem Server gekommen ist.
    auto laufe = [&](std::uint32_t ersteSeq) {
        const Vec3 start = ort();
        for (std::uint32_t i = 0; i < 240; ++i) takt(ersteSeq + i, TASTE_VOR);
        return laenge(ort() - start);
    };
    // Die Figur stirbt (eigene Granate), die Auswertung erscheint, und der Spieler drückt „Nochmal“. Danach kommen
    // noch `nachzuegler` Eingaben mit den Nummern der alten Runde an (so viele schickt das Spiel, bis es von der
    // neuen Runde erfährt).
    auto nochmal = [&](std::uint32_t naechsteAlteSeq, int nachzuegler) {
        for (int i = 0; i < 2400 && phase() != WellenPhase::Ende; ++i) takt(naechsteAlteSeq++, TASTE_GRANATE);
        REQUIRE(phase() == WellenPhase::Ende);
        for (int i = 0; i < 20; ++i) takt(naechsteAlteSeq++, 0); // die Auswertung steht offen, das Spiel schickt weiter
        PaketLobbyAktion neu;
        neu.starten = true;
        client.sende(packeLobbyAktion(neu), true);
        takt(0, 0); // der Server startet die neue Runde
        for (int i = 0; i < nachzuegler; ++i) takt(naechsteAlteSeq++, 0);
        return naechsteAlteSeq;
    };

    // Runde 1: ganz normal. Die Figur läuft, und der Server bestätigt die Eingaben.
    warteAufRunde(1);
    const float weg1 = laufe(1);
    CHECK(weg1 > 2.0f);
    CHECK(bestaetigt > 200);
    CHECK(bestaetigt <= 240);

    // „Nochmal“, drei Nachzügler, und das Spiel beginnt wieder bei 1 zu zählen (so macht es das Spiel wirklich).
    nochmal(241, 3);
    warteAufRunde(2);
    REQUIRE(phase() != WellenPhase::Ende);
    const float weg2 = laufe(1);
    MESSAGE("Online-Solo nach Nochmal: Runde 1 " << weg1 << " m in 4 s, Runde 2 " << weg2
                                               << " m, bestaetigt bis Eingabe " << bestaetigt);
    CHECK(weg2 > 2.0f);        // vor der Korrektur: 0 m
    CHECK(bestaetigt > 200);   // der Server rechnet mit den Eingaben der neuen Runde ...
    CHECK(bestaetigt <= 240);  // ... und nicht mehr mit einer Nummer aus der alten

    // Noch einmal „Nochmal“, diesmal ohne Nachzügler: Auch das muss gehen.
    nochmal(241, 0);
    warteAufRunde(3);
    const float weg3 = laufe(1);
    CHECK(weg3 > 2.0f);
    CHECK(bestaetigt <= 240);

    // Ein Nachzügler der alten Runde, der erst mitten in der neuen ankommt, wirft den Server nicht aus der Bahn.
    takt(900, 0);
    const float weg3b = laufe(241);
    CHECK(weg3b > 2.0f);
    CHECK(bestaetigt > 440);
    CHECK(bestaetigt <= 480);

    // Ein Spiel, das über die Runden hinweg weiterzählt, statt neu zu beginnen, kommt genauso durch.
    const std::uint32_t weiter = nochmal(481, 3);
    warteAufRunde(4);
    const float weg4 = laufe(weiter);
    CHECK(weg4 > 2.0f);
    CHECK(bestaetigt >= weiter);

    // „Runde beenden“ aus dem Pause-Menü (24.11.2026): Bis dahin buchte der Server die Runde, ließ sie aber
    // weiterlaufen; beim Spieler erschien keine Auswertung, und „Nochmal“ nahm der Server nicht an.
    std::uint32_t seq = weiter + 240;
    REQUIRE(phase() != WellenPhase::Ende);
    const int gebuchtVorher = rundeBeendetSync;
    PaketLobbyAktion pause;
    pause.pauseSetzen = true;
    pause.pausiert = true;
    client.sende(packeLobbyAktion(pause), true);
    for (int i = 0; i < 10; ++i) takt(seq++, 0);
    PaketLobbyAktion aus;
    aus.rundeBeenden = true;
    client.sende(packeLobbyAktion(aus), true);
    for (int i = 0; i < 10; ++i) takt(seq++, 0);
    CHECK(phase() == WellenPhase::Ende);       // auf dem Server ist die Runde vorbei
    CHECK(snapPhase == WellenPhase::Ende);     // das Spiel sieht es (daran öffnet es die Auswertung)
    CHECK(rundeVorbeiGemeldet);
    CHECK(rundeBeendetSync == gebuchtVorher + 1); // genau einmal gebucht
    CHECK_FALSE(server.spiel()->zustandFuerSpieler(0).spieler.tot); // der Spieler lebt, wie beim Beenden ohne Server
    // Nach einer halben Sekunde steht die Welt still: Hinter der Auswertung passiert nichts mehr.
    for (int i = 0; i < 60; ++i) takt(seq++, TASTE_VOR);
    const std::uint32_t taktStill = server.spiel()->koopTakt();
    const Vec3 ortStill = ort();
    for (int i = 0; i < 60; ++i) takt(seq++, TASTE_VOR);
    CHECK(server.spiel()->koopTakt() == taktStill);
    CHECK(laenge(ort() - ortStill) < 0.001f);
    CHECK(rundeBeendetSync == gebuchtVorher + 1);
    // Und „Nochmal“ aus dieser Auswertung startet eine neue Runde, in der die Figur wieder läuft.
    PaketLobbyAktion neu;
    neu.starten = true;
    client.sende(packeLobbyAktion(neu), true);
    takt(0, 0);
    for (int i = 0; i < 3; ++i) takt(seq++, 0);
    warteAufRunde(5);
    CHECK(phase() != WellenPhase::Ende);
    const float weg5 = laufe(1);
    CHECK(weg5 > 2.0f);
    CHECK(server.spiel()->koopTakt() > 200);

    client.trenne();
    for (int i = 0; i < 10; ++i) {
        server.schritt();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    api.stoppe();
    server.stoppe();
}

TEST_CASE("Koop Late-Join (Online-Konto-API): Nachjoinen im Kampf, Hardcore-Feld, Anti-Exploit, Spielzeit & Ende-Sperre") {
    TempOrdner tmp("konto_latejoin");
    Werte geaendert = *ladeTestWerte();
    geaendert.wellen.vorbereitung = 0.05f; // Welle 1 (Kampf) beginnt sofort nach 3 Takten
    geaendert.splitter.schaden = 100000.0f;
    geaendert.splitter.radius = 1.0f; // Enger Radius, damit Hardcore-Friendly-Fire den Host nicht mit zu Boden wirft
    const auto werte = std::make_shared<const Werte>(geaendert);
    auto konten = std::make_shared<KontoSpeicher>(tmp.pfad.string(), werte, 2000);
    std::string fehler;
    REQUIRE(konten->initialisiere(&fehler));

    KoopServer server(werte, false, konten);
    REQUIRE(server.starte(0, &fehler));
    const std::uint16_t udpPort = server.port();
    KontoApiServer api(konten, &server, werte, udpPort);
    REQUIRE(api.starte("127.0.0.1", 0, &fehler));
    const std::uint16_t apiPort = api.port();

    auto registriere = [&](const std::string& name) {
        const auto res = testHttp(apiPort, "POST", "/api/registrieren",
                                  "{\"name\":\"" + name + "\",\"passwort\":\"Geheim1234!\"}");
        REQUIRE(res.status == 200);
        std::unordered_map<std::string, std::string> f;
        REQUIRE(jsonParseFlach(res.body, f));
        REQUIRE_FALSE(f["token"].empty());
        return f["token"];
    };
    auto holeTicket = [&](const std::string& tok, const std::string& body) {
        const auto res = testHttp(apiPort, "POST", "/api/ticket", body, tok);
        REQUIRE(res.status == 200);
        std::unordered_map<std::string, std::string> f;
        REQUIRE(jsonParseFlach(res.body, f));
        REQUIRE_FALSE(f["ticket"].empty());
        return f["ticket"];
    };

    const std::string tokHost = registriere("HostAlpha");
    const std::string tokLate = registriere("Nachjoiner");
    const std::string tokLate2 = registriere("SpaeterDritter");

    // 1. Host erstellt öffentlichen Hardcore-Koop-Raum und startet die Runde.
    const std::string ticketHost =
        holeTicket(tokHost, "{\"modus\":\"koop_erstellen\",\"privat\":\"0\",\"hardcore\":\"1\"}");
    NetzClient cHost;
    REQUIRE(cHost.verbinde("127.0.0.1", udpPort, &fehler));

    bool hostHallo = false, hostWillk = false, hostStartGesendet = false, hostRunde = false;
    std::string raumCode;
    std::uint64_t hostSaat = 0;
    WellenPhase hostPhase = WellenPhase::Aus;
    int hostSiehtMitspieler = 0;
    bool hostLobbyHatNachjoiner = false;

    auto pumpeHost = [&]() {
        std::vector<NetzClient::Nachricht> msgs;
        cHost.aktualisiere(msgs);
        for (const auto& m : msgs) {
            if (m.art == NetzClient::Nachricht::Art::Verbunden && !hostHallo) {
                PaketHallo h;
                h.ticket = ticketHost;
                cHost.sende(packeHallo(h), true);
                hostHallo = true;
            } else if (m.art == NetzClient::Nachricht::Art::Paket) {
                if (m.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen w;
                    REQUIRE(entpackeWillkommen(m.daten.data(), m.daten.size(), w));
                    REQUIRE(w.angenommen);
                    raumCode = w.raumCode;
                    hostWillk = true;
                } else if (m.paketArt == PaketArt::LobbyZustand) {
                    PaketLobbyZustand lz;
                    if (entpackeLobbyZustand(m.daten.data(), m.daten.size(), lz)) {
                        for (const auto& sp : lz.spieler) {
                            if (sp.belegt && sp.name == "Nachjoiner") hostLobbyHatNachjoiner = true;
                        }
                    }
                } else if (m.paketArt == PaketArt::RundeStart) {
                    PaketRundeStart rs;
                    REQUIRE(entpackeRundeStart(m.daten.data(), m.daten.size(), rs));
                    hostSaat = rs.saat;
                    CHECK(rs.hardcore);
                    hostRunde = true;
                } else if (m.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(m.daten.data(), m.daten.size(), sn)) {
                        hostPhase = sn.wellen.phase;
                        hostSiehtMitspieler = static_cast<int>(sn.mitspieler.size());
                    }
                }
            }
        }
        if (hostWillk && !hostStartGesendet) {
            PaketLobbyAktion a;
            a.starten = true;
            cHost.sende(packeLobbyAktion(a), true);
            hostStartGesendet = true;
        }
    };

    // Host laufen lassen, bis Welle 1 (Kampf) aktiv ist und ~2 s Spielzeit vergangen sind.
    for (int i = 0; i < 200 && !(hostRunde && hostPhase == WellenPhase::Kampf); ++i) {
        server.schritt();
        pumpeHost();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(hostRunde);
    REQUIRE(hostPhase == WellenPhase::Kampf);
    REQUIRE(hostSaat != 0);
    for (int i = 0; i < 120; ++i) {
        server.schritt();
        pumpeHost();
    }

    // 2. GET /api/raeume zeigt laufenden Raum inkl. 7. Feld hardcore=1 (code|host|1|10|1|1|1).
    {
        const auto raeumeRes = testHttp(apiPort, "GET", "/api/raeume", {}, tokLate);
        REQUIRE(raeumeRes.status == 200);
        std::unordered_map<std::string, std::string> rf;
        REQUIRE(jsonParseFlach(raeumeRes.body, rf));
        CHECK(rf["raeume"].find(raumCode + "|HostAlpha|1|10|1|1|1") != std::string::npos);
    }

    // 3. Nachjoiner tritt mitten in Welle 1 (Kampf) per Raumcode bei -> sofort LEBEND + echte Saat + Hardcore + sofortiger Snapshot!
    const std::string ticketLate =
        holeTicket(tokLate, "{\"modus\":\"koop_beitreten\",\"code\":\"" + raumCode + "\"}");
    NetzClient cLate;
    REQUIRE(cLate.verbinde("127.0.0.1", udpPort, &fehler));

    bool lateHallo = false, lateWillk = false, lateLobbyVorStart = false, lateRunde = false, lateSnapDa = false;
    bool lateLobbyHatHost = false;
    PaketRundeStart lateRs;
    PaketSnapshot lateErsterSnap;
    std::vector<PaketArt> lateReihenfolge;

    for (int i = 0; i < 200 && !(lateRunde && lateSnapDa && hostSiehtMitspieler >= 1 && hostLobbyHatNachjoiner); ++i) {
        server.schritt();
        pumpeHost();
        std::vector<NetzClient::Nachricht> msgs;
        cLate.aktualisiere(msgs);
        for (const auto& m : msgs) {
            if (m.art == NetzClient::Nachricht::Art::Verbunden && !lateHallo) {
                PaketHallo h;
                h.ticket = ticketLate;
                cLate.sende(packeHallo(h), true);
                lateHallo = true;
            } else if (m.art == NetzClient::Nachricht::Art::Paket) {
                lateReihenfolge.push_back(m.paketArt);
                if (m.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen w;
                    REQUIRE(entpackeWillkommen(m.daten.data(), m.daten.size(), w));
                    REQUIRE(w.angenommen);
                    lateWillk = true;
                } else if (m.paketArt == PaketArt::LobbyZustand) {
                    PaketLobbyZustand lz;
                    if (entpackeLobbyZustand(m.daten.data(), m.daten.size(), lz)) {
                        if (!lateRunde) lateLobbyVorStart = true;
                        for (const auto& sp : lz.spieler) {
                            if (sp.belegt && sp.name == "HostAlpha") lateLobbyHatHost = true;
                        }
                    }
                } else if (m.paketArt == PaketArt::RundeStart) {
                    REQUIRE(entpackeRundeStart(m.daten.data(), m.daten.size(), lateRs));
                    lateRunde = true;
                } else if (m.paketArt == PaketArt::Snapshot && !lateSnapDa) {
                    REQUIRE(entpackeSnapshot(m.daten.data(), m.daten.size(), lateErsterSnap));
                    lateSnapDa = true;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(lateWillk);
    REQUIRE(lateRunde);
    REQUIRE(lateSnapDa);
    CHECK(lateLobbyVorStart); // LobbyZustand kommt VOR RundeStart an
    CHECK(lateLobbyHatHost);
    CHECK(hostLobbyHatNachjoiner);
    CHECK(hostSiehtMitspieler == 1);
    CHECK(lateRs.saat == hostSaat);
    CHECK(lateRs.hardcore);
    CHECK(lateErsterSnap.wellen.phase == WellenPhase::Kampf);
    CHECK(lateErsterSnap.wellen.welle == 1);
    CHECK_FALSE(lateErsterSnap.spieler.ausgeblutet);
    CHECK_FALSE(lateErsterSnap.spieler.tot);
    CHECK(lateErsterSnap.spieler.gesundheit > 0.0f);
    REQUIRE(lateErsterSnap.mitspieler.size() == 1);
    CHECK(lateErsterSnap.mitspieler[0].name == "HostAlpha");

    // 4. Anti-Exploit: Nachjoiner kocht Granate bis er am Boden liegt, trennt und joint dieselbe Welle erneut -> Zuschauer!
    std::uint32_t lateSeq = 1;
    bool lateAmBoden = false;
    for (int i = 0; i < 300 && !lateAmBoden; ++i) {
        PaketClientEingabe ce;
        ce.seq = lateSeq++;
        ce.eingabe.tasten = TASTE_GRANATE;
        cLate.sende(packeClientEingabe(ce), false);
        server.schritt();
        pumpeHost();
        std::vector<NetzClient::Nachricht> msgs;
        cLate.aktualisiere(msgs);
        for (const auto& m : msgs) {
            if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Snapshot) {
                PaketSnapshot sn;
                if (entpackeSnapshot(m.daten.data(), m.daten.size(), sn) &&
                    (sn.spieler.amBodenLiegt || sn.spieler.ausgeblutet)) {
                    lateAmBoden = true;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(lateAmBoden);
    cLate.trenne();
    for (int i = 0; i < 20; ++i) {
        server.schritt();
        pumpeHost();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(hostPhase == WellenPhase::Kampf);

    // Spielzeit-Delta prüfen: Nachjoiner hat deutlich weniger Spielzeit gebucht als die bisherige Rundenzeit.
    {
        KontoProfil pLate;
        REQUIRE(konten->ladeProfil("nachjoiner", &pLate));
        CHECK(pLate.fortschritt.statistik.spielzeit < server.spiel()->zustand().wellen.zeit - 1.0f);
    }

    // Erneuter Beitritt von Nachjoiner in derselben Welle -> muss als Zuschauer einsteigen!
    const std::string ticketLateRejoin =
        holeTicket(tokLate, "{\"modus\":\"koop_beitreten\",\"code\":\"" + raumCode + "\"}");
    NetzClient cLateRejoin;
    REQUIRE(cLateRejoin.verbinde("127.0.0.1", udpPort, &fehler));
    bool rejoinHallo = false, rejoinSnapDa = false;
    PaketSnapshot rejoinSnap;
    for (int i = 0; i < 200 && !rejoinSnapDa; ++i) {
        server.schritt();
        pumpeHost();
        std::vector<NetzClient::Nachricht> msgs;
        cLateRejoin.aktualisiere(msgs);
        for (const auto& m : msgs) {
            if (m.art == NetzClient::Nachricht::Art::Verbunden && !rejoinHallo) {
                PaketHallo h;
                h.ticket = ticketLateRejoin;
                cLateRejoin.sende(packeHallo(h), true);
                rejoinHallo = true;
            } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Snapshot) {
                if (entpackeSnapshot(m.daten.data(), m.daten.size(), rejoinSnap)) rejoinSnapDa = true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(rejoinSnapDa);
    CHECK(rejoinSnap.spieler.ausgeblutet); // Anti-Exploit greift!

    // 5. Runde beenden (Host geht mit Granate zu Boden -> alle besiegt -> WellenPhase::Ende):
    //    Raum verschwindet aus /api/raeume und Beitritt per Code wird sauber abgelehnt!
    std::uint32_t hostSeq = 1;
    for (int i = 0; i < 360 && hostPhase != WellenPhase::Ende; ++i) {
        PaketClientEingabe ce;
        ce.seq = hostSeq++;
        ce.eingabe.tasten = TASTE_GRANATE;
        cHost.sende(packeClientEingabe(ce), false);
        server.schritt();
        pumpeHost();
        std::vector<NetzClient::Nachricht> dummy;
        cLateRejoin.aktualisiere(dummy);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(hostPhase == WellenPhase::Ende);
    // Noch 2 Takte, damit aktualisiereRaumListe() sicher durch ist.
    server.schritt();
    server.schritt();

    {
        const auto raeumeEnde = testHttp(apiPort, "GET", "/api/raeume", {}, tokLate2);
        REQUIRE(raeumeEnde.status == 200);
        CHECK(raeumeEnde.body.find(raumCode) == std::string::npos);
    }
    {
        const std::string ticketEnde =
            holeTicket(tokLate2, "{\"modus\":\"koop_beitreten\",\"code\":\"" + raumCode + "\"}");
        NetzClient cEnde;
        REQUIRE(cEnde.verbinde("127.0.0.1", udpPort, &fehler));
        bool endeHallo = false, endeAbgelehnt = false;
        std::string grund;
        for (int i = 0; i < 200 && !endeAbgelehnt; ++i) {
            server.schritt();
            pumpeHost();
            std::vector<NetzClient::Nachricht> msgs;
            cEnde.aktualisiere(msgs);
            for (const auto& m : msgs) {
                if (m.art == NetzClient::Nachricht::Art::Verbunden && !endeHallo) {
                    PaketHallo h;
                    h.ticket = ticketEnde;
                    cEnde.sende(packeHallo(h), true);
                    endeHallo = true;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen w;
                    if (entpackeWillkommen(m.daten.data(), m.daten.size(), w) && !w.angenommen) {
                        endeAbgelehnt = true;
                        grund = w.grund;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        CHECK(endeAbgelehnt);
        CHECK(grund.find("beendet") != std::string::npos);
        cEnde.trenne();
    }

    cLateRejoin.trenne();
    cHost.trenne();
    for (int i = 0; i < 10; ++i) {
        server.schritt();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    api.stoppe();
    server.stoppe();
}

TEST_CASE("Konto-API: liefert Protokoll- und Update-Stand in /api/gesund, /api/profil, /api/raeume und /api/ticket") {
    TempOrdner tmp("konto_update_meta");
    auto werte = ladeTestWerte();
    auto konten = std::make_shared<KontoSpeicher>((tmp.pfad / "daten").string(), werte, 2000);
    std::string fehler;
    REQUIRE(konten->initialisiere(&fehler));

    // Kleines lokales Update-Paket anlegen (ohne echte Kryptosignatur – UpdateQuelle prüft nur 64 Bytes + Dateiprüfsummen).
    const std::filesystem::path updOrdner = tmp.pfad / "update_paket";
    std::filesystem::create_directories(updOrdner / "paket");
    {
        std::ofstream aus(updOrdner / "Milly.exe", std::ios::binary | std::ios::trunc);
        aus << "TEST_BINARY";
    }
    UpdateManifest manifest;
    REQUIRE_MESSAGE(erzeugeManifest(updOrdner.string(), 202611291234ULL, "29.11.2026 12:34", manifest, &fehler), fehler);
    const std::string manifestText = schreibeManifest(manifest);
    REQUIRE(schreibeDatei((updOrdner / "paket" / "manifest.txt").string(), manifestText.data(), manifestText.size()));
    const std::vector<std::uint8_t> dummySig(SIGNATUR_BYTES, 0xABu);
    REQUIRE(schreibeDatei((updOrdner / "paket" / "manifest.sig").string(), dummySig.data(), dummySig.size()));

    KoopServer server(werte, false, konten);
    REQUIRE(server.starte(0, &fehler));
    REQUIRE_MESSAGE(server.ladeUpdateQuelle(updOrdner.string(), &fehler), fehler);

    KontoApiServer api(konten, &server, werte, server.port());
    REQUIRE(api.starte("127.0.0.1", 0, &fehler));
    const std::uint16_t apiPort = api.port();

    auto pruefeMeta = [](const std::string& body) {
        std::unordered_map<std::string, std::string> felder;
        REQUIRE(jsonParseFlach(body, felder));
        CHECK(felder["ok"] == "true");
        CHECK(felder["protokoll"] == std::to_string(NETZ_PROTOKOLL_VERSION));
        CHECK(felder["update_stand"] == "202611291234");
        CHECK(felder["update_version"] == "29.11.2026 12:34");
    };

    const auto gesund = testHttp(apiPort, "GET", "/api/gesund");
    REQUIRE(gesund.status == 200);
    pruefeMeta(gesund.body);

    const auto reg = testHttp(apiPort, "POST", "/api/registrieren", "{\"name\":\"UpdTester\",\"passwort\":\"Geheim1234!\"}");
    REQUIRE(reg.status == 200);
    std::unordered_map<std::string, std::string> regFelder;
    REQUIRE(jsonParseFlach(reg.body, regFelder));
    const std::string tok = regFelder["token"];
    REQUIRE_FALSE(tok.empty());

    const auto profil = testHttp(apiPort, "GET", "/api/profil", {}, tok);
    REQUIRE(profil.status == 200);
    pruefeMeta(profil.body);

    const auto raeume = testHttp(apiPort, "GET", "/api/raeume", {}, tok);
    REQUIRE(raeume.status == 200);
    pruefeMeta(raeume.body);

    const auto ticket = testHttp(apiPort, "POST", "/api/ticket", "{\"modus\":\"solo\"}", tok);
    REQUIRE(ticket.status == 200);
    pruefeMeta(ticket.body);

    api.stoppe();
    server.stoppe();
}
