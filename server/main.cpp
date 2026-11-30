// milly_server: der Spielkern ohne Grafik, Sound und Fenster (PLAN.md, Abschnitt 9
// und 11). In M3 dient er dem Lasttest auf dem NAS: Ein Bot spielt den
// Wellen-Modus gegen bis zu 50 Gegner gleichzeitig, der Server rechnet im festen
// Takt (60 pro Sekunde) und misst, wie lange jeder Takt dauert, ob Takte zu spät
// fertig werden und wie viel Rechenzeit er braucht.
//
//   milly_server                       Lasttest: 50 Gegner, 10 Minuten, Bot unverwundbar
//   milly_server --dauer 60            nur 60 Sekunden
//   milly_server --gegner 30           30 Gegner gleichzeitig
//   milly_server --schnell --sterblich --dauer 1800
//                                      Simulation: so schnell wie möglich, der Bot kann
//                                      sterben (zeigt, welche Welle er erreicht)
#include "core/bot.h"
#include "core/progress.h"
#include "core/map.h"
#include "core/account.h"
#include "core/account_api.h"
#include "core/coop_server.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#include <time.h>
#endif

namespace {

using Uhr = std::chrono::steady_clock;

struct Optionen {
    std::string werteOrdner = "config";
    std::string ausgabe;
    std::uint64_t saat = 1;
    double dauer = 600.0;
    int gegner = 50;
    bool schnell = false;
    bool sterblich = false;
    bool wellen = false; // normale Wellen (wie im Spiel) statt Dauerlast
    bool diagnose = false; // zeigt bei hängenden Wellen, wo die Gegner sind
    std::string bau = "-";  // Loadout des Bots (M4), z. B. "primaer=mp"
    bool koop = false;      // Koop-Server (M6-Einschub) statt Lasttest
    std::uint16_t port = milly::NETZ_STANDARD_PORT;
    bool allesFrei = false; // Sandkasten-Koop: alle Waffen, Teile & Perks frei
    bool testKillserienBereit = false; // Nur lokale Koop-Tests: alle 3 Killserien & Feld-Ausrüstung sofort bereit
    bool testGegner = false;           // Nur lokale Koop-Tests: stehende Test-Gegner vor dem Startbereich
    std::string updateOrdner; // Paket-Ordner, aus dem der Koop-Server Updates an die Spiele herausgibt (M5d, Schritt 17)
    double koopDauer = 0.0; // Koop-Server beendet sich nach so vielen Sekunden selbst (0 = läuft, bis man ihn beendet; für Tests)
    int koopTestBots = 0;   // Nur für lokale Tests: so viele einfache Bot-Clients verbinden sich lokal in die Lobby (0..9)
    std::string datenOrdner; // M6: Ordner für Konten & autoritäre Spielstände (aktiviert Konto-Pflicht & Multi-Raum)
    std::uint16_t apiPort = 0; // M6: HTTP-API-Port (hinter NPM mit HTTPS, z. B. 8770)
    std::string apiHost = "0.0.0.0";
    std::string importKonto;
    std::string importSpielstand;
    std::string importBauten;
};

std::atomic<bool> koopWeiter{true};
void signalStopp(int) {
    koopWeiter.store(false);
}

// Rechenzeit dieses Programms (Benutzer + System) in Sekunden.
double eigeneRechenzeit() {
#ifdef _WIN32
    FILETIME a, b, kern, benutzer;
    if (!GetProcessTimes(GetCurrentProcess(), &a, &b, &kern, &benutzer)) return 0.0;
    auto sekunden = [](const FILETIME& f) {
        const unsigned long long w = (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
        return static_cast<double>(w) * 1.0e-7;
    };
    return sekunden(kern) + sekunden(benutzer);
#else
    rusage r{};
    getrusage(RUSAGE_SELF, &r);
    return static_cast<double>(r.ru_utime.tv_sec + r.ru_stime.tv_sec) +
           static_cast<double>(r.ru_utime.tv_usec + r.ru_stime.tv_usec) * 1.0e-6;
#endif
}

// Rechenzeit, die dieser Faden bisher wirklich auf einem Kern verbracht hat (Millisekunden).
// Damit lässt sich unterscheiden: Hat der Spielkern lange gerechnet, oder hat das
// Betriebssystem das Programm nur kurz angehalten (andere Programme auf dem NAS)?
double fadenRechenzeitMs() {
#ifdef _WIN32
    FILETIME a, b, kern, benutzer;
    if (!GetThreadTimes(GetCurrentThread(), &a, &b, &kern, &benutzer)) return 0.0;
    auto ms = [](const FILETIME& f) {
        const unsigned long long w = (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
        return static_cast<double>(w) * 1.0e-4;
    };
    return ms(kern) + ms(benutzer);
#else
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) * 1.0e-6;
#endif
}

// Gesamtlast aller Kerne (nur Linux, aus /proc/stat): belegte und gesamte Zeit.
bool systemZeiten(unsigned long long* belegt, unsigned long long* gesamt, int* kerne) {
#ifdef _WIN32
    (void)belegt;
    (void)gesamt;
    (void)kerne;
    return false;
#else
    std::ifstream datei("/proc/stat");
    if (!datei) return false;
    std::string zeile;
    std::getline(datei, zeile);
    unsigned long long user = 0, nice = 0, sys = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (std::sscanf(zeile.c_str(), "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &user, &nice, &sys, &idle, &iowait,
                    &irq, &softirq, &steal) < 4) {
        return false;
    }
    *belegt = user + nice + sys + irq + softirq + steal;
    *gesamt = *belegt + idle + iowait;
    int anzahl = 0;
    while (std::getline(datei, zeile)) {
        if (zeile.rfind("cpu", 0) == 0) ++anzahl;
    }
    *kerne = anzahl;
    return true;
#endif
}

void hilfe() {
    std::printf(
        "milly_server - Spielkern ohne Grafik (Lasttest fuer das NAS, M3)\n"
        "  --dauer SEKUNDEN   so lange laufen (Standard: 600)\n"
        "  --gegner N         so viele Gegner gleichzeitig (Standard: 50)\n"
        "  --saat N           Zufalls-Saat (Standard: 1)\n"
        "  --werte ORDNER     Ordner mit den Werte-Dateien (Standard: werte)\n"
        "  --schnell          nicht auf die Uhr warten (Simulation)\n"
        "  --sterblich        der Bot kann sterben (normale Wellen statt Dauerlast)\n"
        "  --wellen           normale Wellen wie im Spiel, Bot unverwundbar (prueft, ob jede Welle endet)\n"
        "  --bau TEXT         Loadout des Bots (M4), z. B. primaer=schrotflinte\n"
        "  --ausgabe DATEI    Bericht zusaetzlich in diese Datei schreiben\n"
        "  --koop             Koop-Multiplayer-Server starten (bis zu 10 Spieler)\n"
        "  --port N           UDP-Port fuer --koop (Standard: 27015)\n"
        "  --koop-dauer S     der Koop-Server beendet sich nach S Sekunden selbst (fuer Tests)\n"
        "  --update ORDNER    Paket-Ordner, aus dem der Koop-Server Updates an die Spiele herausgibt\n"
        "  --alles-frei       im Koop alle Waffen, Teile und Perks freigeben\n"
        "  --test-killserien-bereit\n"
        "                     (nur lokale --koop-Tests ohne --daten) alle 3 Killserien & Feldausruestung sofort bereit\n"
        "  --test-gegner      (nur lokale --koop-Tests ohne --daten) stehende Test-Gegner vor dem Startbereich\n"
        "  --daten ORDNER     Konten- & Spielstand-Ordner (aktiviert Login & mehrere parallele Raeume)\n"
        "  --api-port PORT    HTTP-API-Port fuer Konten & Spielstaende (z. B. 8770)\n"
        "  --api-host IP      Bind-Adresse der HTTP-API (Standard: 0.0.0.0)\n"
        "  --importiere-konto NAME --import-spielstand DATEI [--import-bauten DATEI]\n"
        "                     importiert einen lokalen Spielstand in ein bestehendes Konto\n");
}

void haengeFormatAn(std::string& ziel, const char* fmt, ...) {
    std::va_list ap;
    va_start(ap, fmt);
    std::va_list apKopie;
    va_copy(apKopie, ap);
    const int benoetigt = std::vsnprintf(nullptr, 0, fmt, ap);
    va_end(ap);
    if (benoetigt > 0) {
        const std::size_t alt = ziel.size();
        ziel.resize(alt + static_cast<std::size_t>(benoetigt));
        std::vsnprintf(ziel.data() + alt, static_cast<std::size_t>(benoetigt) + 1, fmt, apKopie);
    }
    va_end(apKopie);
}

int parseOptionen(int argc, char** argv, Optionen& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto wert = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--dauer") o.dauer = std::atof(wert().c_str());
        else if (a == "--gegner") o.gegner = std::atoi(wert().c_str());
        else if (a == "--saat") o.saat = std::strtoull(wert().c_str(), nullptr, 10);
        else if (a == "--werte") o.werteOrdner = wert();
        else if (a == "--ausgabe") o.ausgabe = wert();
        else if (a == "--schnell") o.schnell = true;
        else if (a == "--sterblich") o.sterblich = true;
        else if (a == "--wellen") o.wellen = true;
        else if (a == "--diagnose") o.diagnose = true;
        else if (a == "--bau") o.bau = wert();
        else if (a == "--koop") o.koop = true;
        else if (a == "--port") o.port = static_cast<std::uint16_t>(std::atoi(wert().c_str()));
        else if (a == "--alles-frei") o.allesFrei = true;
        else if (a == "--test-killserien-bereit") o.testKillserienBereit = true;
        else if (a == "--test-gegner") o.testGegner = true;
        else if (a == "--koop-dauer") o.koopDauer = std::atof(wert().c_str());
        else if (a == "--koop-test-bots") o.koopTestBots = std::clamp(std::atoi(wert().c_str()), 0, milly::MAX_KOOP_SPIELER - 1);
        else if (a == "--update") o.updateOrdner = wert();
        else if (a == "--daten") o.datenOrdner = wert();
        else if (a == "--api-port") o.apiPort = static_cast<std::uint16_t>(std::atoi(wert().c_str()));
        else if (a == "--api-host") o.apiHost = wert();
        else if (a == "--importiere-konto") o.importKonto = wert();
        else if (a == "--import-spielstand") o.importSpielstand = wert();
        else if (a == "--import-bauten") o.importBauten = wert();
        else {
            hilfe();
            return a == "--hilfe" ? 0 : 2;
        }
    }
    return -1;
}

int fuehreKontoImportAus(const Optionen& o, const std::shared_ptr<const milly::Werte>& werteZeiger) {
    using namespace milly;
    if (o.datenOrdner.empty() || o.importSpielstand.empty()) {
        std::printf("FEHLER: --importiere-konto braucht --daten ORDNER und --import-spielstand DATEI.\n");
        return 2;
    }
    KontoSpeicher konten(o.datenOrdner, werteZeiger);
    std::string initFehler;
    if (!konten.initialisiere(&initFehler)) {
        std::printf("FEHLER: %s\n", initFehler.c_str());
        return 1;
    }
    std::ifstream einStand(o.importSpielstand, std::ios::binary);
    if (!einStand) {
        std::printf("FEHLER: Spielstand-Datei nicht lesbar: %s\n", o.importSpielstand.c_str());
        return 1;
    }
    std::string standText((std::istreambuf_iterator<char>(einStand)), std::istreambuf_iterator<char>());
    std::string bautenText;
    if (!o.importBauten.empty()) {
        std::ifstream einBau(o.importBauten, std::ios::binary);
        if (!einBau) {
            std::printf("FEHLER: Bauten-Datei nicht lesbar: %s\n", o.importBauten.c_str());
            return 1;
        }
        bautenText.assign((std::istreambuf_iterator<char>(einBau)), std::istreambuf_iterator<char>());
    }
    std::string importFehler;
    if (!konten.importiereStand(o.importKonto, standText, bautenText, &importFehler)) {
        std::printf("FEHLER beim Import: %s\n", importFehler.c_str());
        return 1;
    }
    std::printf("Spielstand erfolgreich in Konto '%s' importiert.\n", o.importKonto.c_str());
    return 0;
}

int starteKoopServer(const Optionen& o, const std::shared_ptr<const milly::Werte>& werteZeiger) {
    using namespace milly;
    std::signal(SIGINT, signalStopp);
    std::signal(SIGTERM, signalStopp);
    std::shared_ptr<KontoSpeicher> konten;
    if (!o.datenOrdner.empty()) {
        konten = std::make_shared<KontoSpeicher>(o.datenOrdner, werteZeiger);
        std::string initFehler;
        if (!konten->initialisiere(&initFehler)) {
            std::printf("FEHLER: Konten-Speicher konnte nicht starten: %s\n", initFehler.c_str());
            return 1;
        }
    }
    if ((o.testKillserienBereit || o.testGegner) && !o.datenOrdner.empty()) {
        std::printf("FEHLER: --test-killserien-bereit / --test-gegner sind nur fuer lokale Tests ohne --daten erlaubt.\n");
        return 2;
    }
    KoopServer server(werteZeiger, o.allesFrei, konten);
    if (o.testKillserienBereit || o.testGegner) {
        server.setzeTestOptionen({o.testKillserienBereit, o.testGegner});
        std::printf("[Server] TEST-MODUS aktiv:%s%s\n",
                    o.testKillserienBereit ? " --test-killserien-bereit" : "",
                    o.testGegner ? " --test-gegner" : "");
    }
    std::string startFehler;
    if (!server.starte(o.port, &startFehler)) {
        std::printf("FEHLER: Koop-Server konnte nicht starten: %s\n", startFehler.c_str());
        return 1;
    }
    std::unique_ptr<KontoApiServer> apiServer;
    if (konten && o.apiPort > 0) {
        apiServer = std::make_unique<KontoApiServer>(konten, &server, werteZeiger, server.port());
        std::string apiFehler;
        if (!apiServer->starte(o.apiHost, o.apiPort, &apiFehler)) {
            std::printf("FEHLER: HTTP-API konnte nicht starten: %s\n", apiFehler.c_str());
            server.stoppe();
            return 1;
        }
        std::printf("Konto-API laeuft auf %s:%u (Daten: %s).\n",
                    o.apiHost.c_str(), static_cast<unsigned>(apiServer->port()), o.datenOrdner.c_str());
    }
    std::printf("Milly Server laeuft auf UDP-Port %u (Protokoll v%u, Modus: %s%s).\n",
                static_cast<unsigned>(server.port()), static_cast<unsigned>(NETZ_PROTOKOLL_VERSION),
                o.allesFrei ? "Alles frei" : "Eigener Spielstand",
                konten ? ", Konten & Multi-Raum aktiv" : "");
    if (!o.updateOrdner.empty()) {
        // Selbst-Updater (M5d, Schritt 17): Ein unvollständiges Paket wird gar nicht erst angeboten.
        std::string updateFehler;
        if (server.ladeUpdateQuelle(o.updateOrdner, &updateFehler)) {
            const UpdateManifest& m = server.updateQuelle().manifest();
            std::uint64_t bytes = 0;
            for (const UpdateDatei& d : m.dateien) bytes += d.groesse;
            std::printf("Updates: Stand %llu (%s), %zu Dateien, %.1f MB aus \"%s\"\n",
                        static_cast<unsigned long long>(m.stand), m.version.c_str(), m.dateien.size(),
                        static_cast<double>(bytes) / (1024.0 * 1024.0), o.updateOrdner.c_str());
        } else {
            std::printf("WARNUNG: Es werden KEINE Updates angeboten: %s\n", updateFehler.c_str());
        }
    } else {
        std::printf("Updates: keine (ohne --update ORDNER)\n");
    }
    std::printf("Warte auf Spieler (%s)... (Strg+C zum Beenden)\n",
                konten ? "bis zu 12 parallele Raeume" : "bis zu 10 Spieler");
    std::fflush(stdout);

    struct TestBotClient {
        std::unique_ptr<NetzClient> netz;
        std::string name;
        std::string loadout;
        bool bereit = false;
        bool halloGesendet = false;
        bool bereitGesendet = false;
    };
    std::vector<TestBotClient> testBots;
    if (o.koopTestBots > 0 && !konten) {
        static const char* const NAMEN[9] = {"Kobra", "Falke", "Viper", "Luchs", "Titan", "Nova", "Sarge", "Ghost", "Blitz"};
        static const char* const LOADOUTS[9] = {
            "primaer=sturmgewehr;sturmgewehr:optik=holo,kosmetik=tarn_magma",
            "primaer=scharfschuetze;scharfschuetze:optik=zf_4x,muendung=schalldaempfer,kosmetik=tarn_tiger",
            "primaer=lmg;lmg:optik=rotpunkt,kosmetik=tarn_gold",
            "primaer=vector;vector:optik=holo,kosmetik=tarn_leopard",
            "primaer=schrotflinte;schrotflinte:kosmetik=tarn_kohle",
            "primaer=dmr;dmr:optik=zf_4x,kosmetik=tarn_serien_energie",
            "primaer=asval;asval:optik=rotpunkt,kosmetik=tarn_eis",
            "primaer=rpg;rpg:kosmetik=tarn_wueste",
            "primaer=flammenwerfer;flammenwerfer:kosmetik=tarn_smaragd",
        };
        testBots.reserve(static_cast<std::size_t>(o.koopTestBots));
        for (int b = 0; b < o.koopTestBots; ++b) {
            TestBotClient tb;
            tb.netz = std::make_unique<NetzClient>();
            tb.name = NAMEN[b % 9];
            tb.loadout = LOADOUTS[b % 9];
            tb.bereit = (b % 2 == 0);
            tb.netz->verbinde("127.0.0.1", server.port());
            testBots.push_back(std::move(tb));
        }
    }
    std::vector<NetzClient::Nachricht> botMsgs;

    const auto periode = std::chrono::duration_cast<Uhr::duration>(std::chrono::duration<double>(TAKT_DAUER));
    auto naechster = Uhr::now();
    const auto koopStart = naechster;
    while (koopWeiter.load()) {
        if (o.koopDauer > 0.0 && std::chrono::duration<double>(Uhr::now() - koopStart).count() > o.koopDauer) break;
        for (TestBotClient& tb : testBots) {
            tb.netz->aktualisiere(botMsgs);
            for (const auto& m : botMsgs) {
                if (m.art == NetzClient::Nachricht::Art::Verbunden && !tb.halloGesendet) {
                    PaketHallo h;
                    h.name = tb.name;
                    h.loadoutText = tb.loadout;
                    tb.netz->sende(packeHallo(h), true);
                    tb.halloGesendet = true;
                } else if (m.art == NetzClient::Nachricht::Art::Paket && m.paketArt == PaketArt::Willkommen &&
                           tb.bereit && !tb.bereitGesendet) {
                    PaketLobbyAktion la;
                    la.bereit = true;
                    tb.netz->sende(packeLobbyAktion(la), true);
                    tb.bereitGesendet = true;
                }
            }
        }
        server.schritt();
        naechster += periode;
        auto jetzt = Uhr::now();
        if (jetzt - naechster > std::chrono::milliseconds(200)) {
            naechster = jetzt; // nach langer Pause nicht aufholen
        }
        // Zwischen zwei 60-Hz-Takten im Kernel-poll auf Pakete lauschen statt durchzuschlafen:
        // beantwortet ENet-Pings sofort (< 2 ms LAN-Ping) und nimmt Client-Eingaben ohne Wartezeit an.
        while (koopWeiter.load() && (jetzt = Uhr::now()) < naechster) {
            const auto restUs = std::chrono::duration_cast<std::chrono::microseconds>(naechster - jetzt).count();
            if (restUs >= 1500) {
                const int warteMs = static_cast<int>(std::min<long long>(restUs / 1000 - 1, 2));
                server.lausche(std::max(warteMs, 1));
            } else {
                std::this_thread::sleep_until(naechster);
                break;
            }
        }
    }
    if (apiServer) apiServer->stoppe();
    server.stoppe();
    std::printf("[Server] sauber beendet.\n");
    return 0;
}

int fuehreLasttestAus(const Optionen& o, milly::Werte werte) {
    using namespace milly;
    if (!o.sterblich && !o.wellen) {
        // Dauerlast: sofort los, die Welle endet nie, immer o.gegner Gegner gleichzeitig.
        werte.wellen.vorbereitung = 0.0f;
        werte.wellen.gegnerStart = 100000;
        werte.wellen.gleichzeitig = werte.wellen.gleichzeitigSpaet = std::clamp(o.gegner, 1, 64);
        werte.wellen.erscheinenAbstand = 0.1f;
    }
    auto werteZeiger = std::make_shared<const Werte>(std::move(werte));
    Loadout loadout = loadoutAusText(o.bau);
    bereinige(loadout, *werteZeiger);
    Spiel spiel(baueIndustriegelaende(), werteZeiger, o.saat, loadout);
    spiel.setzeUnverwundbar(!o.sterblich);
    WellenBot bot(o.saat);
    Fortschritt fortschritt; // M4b: XP der Simulation (zum Einstellen der Level-Kurve)

    const auto periode = std::chrono::duration_cast<Uhr::duration>(std::chrono::duration<double>(TAKT_DAUER));
    const long long takte = static_cast<long long>(o.dauer * TAKTE_PRO_SEKUNDE);
    std::vector<float> dauern;
    dauern.reserve(static_cast<std::size_t>(takte));
    long long zuSpaet = 0;
    long long zuSpaetUnterbrochen = 0; // davon: vom Betriebssystem unterbrochen (kaum eigene Rechenzeit)
    struct Langsam {
        long long takt;
        float uhr, cpu; // Millisekunden: verstrichene Zeit und eigene Rechenzeit
    };
    std::vector<Langsam> langsame;
    // Wie lange dauerte die längste Welle (Kampf, ohne Pause)? Hängt eine Welle, fällt es hier auf.
    int laufendeWelle = 0;
    long long welleSeit = 0, laengsteWelle = 0;
    int laengsteWelleNummer = 0;
    long long gegnerSumme = 0;
    int gegnerMin = 1 << 30, gegnerMax = 0;
    const double rechenzeitStart = eigeneRechenzeit();
    unsigned long long belegtStart = 0, gesamtStart = 0;
    int kerne = 0;
    const bool hatSystem = systemZeiten(&belegtStart, &gesamtStart, &kerne);
    const auto start = Uhr::now();
    long long t = 0;
    for (; t < takte; ++t) {
        const auto vorher = Uhr::now();
        const double cpuVorher = fadenRechenzeitMs();
        spiel.schritt(bot.naechste(spiel));
        // M4b: XP wie im Spiel buchen (nur im Speicher, ein Spielstand wird nie geschrieben).
        for (const FortschrittsEreignis& e : spiel.fortschrittsEreignisse()) bucheEreignis(fortschritt, *werteZeiger, e);
        const double cpu = fadenRechenzeitMs() - cpuVorher;
        const auto nachher = Uhr::now();
        const float dauer = std::chrono::duration<float, std::milli>(nachher - vorher).count();
        dauern.push_back(dauer);
        // Die langsamsten Takte merken: Uhrzeit und reine Rechenzeit.
        if (langsame.size() < 5 || dauer > langsame.back().uhr) {
            langsame.push_back({t, dauer, static_cast<float>(cpu)});
            std::sort(langsame.begin(), langsame.end(), [](const Langsam& a, const Langsam& b) { return a.uhr > b.uhr; });
            if (langsame.size() > 5) langsame.pop_back();
        }
        // Ein Takt ist zu spät, wenn er nach seinem Zeitpunkt im festen Raster fertig wird.
        const auto frist = start + periode * (t + 1);
        if (!o.schnell && nachher > frist) {
            ++zuSpaet;
            // Hat der Kern dabei selbst nur kurz gerechnet, hat das Betriebssystem ihn angehalten.
            if (cpu < 0.5 * dauer) ++zuSpaetUnterbrochen;
        }
        const int lebend = spiel.lebendeSoldaten();
        gegnerSumme += lebend;
        const WellenZustand& wz = spiel.zustand().wellen;
        if (wz.welle != laufendeWelle) {
            laufendeWelle = wz.welle;
            welleSeit = t;
        }
        if (wz.phase == WellenPhase::Kampf && t - welleSeit > laengsteWelle) {
            laengsteWelle = t - welleSeit;
            laengsteWelleNummer = wz.welle;
        }
        if (t > static_cast<long long>(10 * TAKTE_PRO_SEKUNDE)) {
            gegnerMin = std::min(gegnerMin, lebend);
            gegnerMax = std::max(gegnerMax, lebend);
        }
        if (!o.schnell) std::this_thread::sleep_until(frist);
        if (o.sterblich && spiel.zustand().wellen.phase == WellenPhase::Ende) {
            ++t;
            break;
        }
        // Fehlersuche: Hängt eine Welle (über 3 Minuten), alle 60 s zeigen, wo die übrigen Gegner sind.
        if (o.diagnose && wz.phase == WellenPhase::Kampf && t - welleSeit > 180 * TAKTE_PRO_SEKUNDE &&
            (t - welleSeit) % (60 * TAKTE_PRO_SEKUNDE) == 0) {
            const Vec3 sp = spiel.zustand().spieler.ort;
            std::printf("  Welle %d seit %lld s, Spieler bei %.1f/%.1f/%.1f, Munition %d + %d, noch %d:\n", wz.welle,
                        (t - welleSeit) / TAKTE_PRO_SEKUNDE, sp.x, sp.y, sp.z, spiel.zustand().waffe.munition,
                        spiel.zustand().waffe.reserve, wz.uebrig);
            for (std::size_t i = 0; i < spiel.zustand().soldaten.size(); ++i) {
                const SoldatZustand& g = spiel.zustand().soldaten[i];
                if (!g.lebt) continue;
                const float weg = spiel.navigation() ? spiel.navigation()->wegLaenge(g.figur.pos, sp) : -1.0f;
                std::printf("    Gegner %zu Typ %d bei %.1f/%.1f/%.1f, Kampf %d, Weg zum Spieler %.1f m\n", i,
                            static_cast<int>(g.typ), g.figur.pos.x, g.figur.pos.y, g.figur.pos.z,
                            spiel.gegnerImKampf(static_cast<int>(i)) ? 1 : 0, weg);
            }
        }
        if (!o.schnell && t % (60 * TAKTE_PRO_SEKUNDE) == 0 && t > 0) {
            std::printf("  ... %lld s, %d Gegner, Welle %d\n", t / TAKTE_PRO_SEKUNDE, lebend, spiel.zustand().wellen.welle);
            std::fflush(stdout);
        }
    }
    const double wand = std::chrono::duration<double>(Uhr::now() - start).count();
    const double rechenzeit = eigeneRechenzeit() - rechenzeitStart;
    unsigned long long belegtEnde = 0, gesamtEnde = 0;
    int kerneEnde = 0;
    const bool hatSystemEnde = hatSystem && systemZeiten(&belegtEnde, &gesamtEnde, &kerneEnde);

    std::vector<float> sortiert = dauern;
    std::sort(sortiert.begin(), sortiert.end());
    auto anteil = [&](double p) {
        if (sortiert.empty()) return 0.0f;
        return sortiert[std::min(sortiert.size() - 1, static_cast<std::size_t>(p * static_cast<double>(sortiert.size())))];
    };
    const double mittel = dauern.empty() ? 0.0 : std::accumulate(dauern.begin(), dauern.end(), 0.0) / dauern.size();
    const double taktMs = 1000.0 * TAKT_DAUER;

    std::string text;
    text.reserve(2048);
    haengeFormatAn(text,
                  "Milly-Server, Lasttest (M3)\n"
                  "  Modus:                %s, Bot %s\n"
                  "  Gelaufen:             %.1f s, %lld Takte (%d pro Sekunde)\n"
                  "  Gegner gleichzeitig:  im Schnitt %.1f (nach den ersten 10 s: %d bis %d)\n"
                  "  Welle erreicht:       %d, Kills des Bots: %d\n"
                  "  Rechenzeit pro Takt:  Schnitt %.3f ms, 99 %% unter %.3f ms, hoechstens %.3f ms (Takt: %.2f ms)\n"
                  "  Laengste Welle:       Welle %d, %.0f s\n"
                  "  Zu spaet fertige Takte: %lld\n"
                  "  Last dieses Programms: %.1f %% eines Kerns\n",
                  o.schnell ? "so schnell wie moeglich" : "Echtzeit",
                  o.sterblich ? "sterblich" : (o.wellen ? "unverwundbar, normale Wellen" : "unverwundbar"),
                  wand, t, TAKTE_PRO_SEKUNDE, t > 0 ? static_cast<double>(gegnerSumme) / static_cast<double>(t) : 0.0,
                  gegnerMin == (1 << 30) ? 0 : gegnerMin, gegnerMax, spiel.zustand().wellen.welle,
                  spiel.zustand().anzeige.kills, mittel, anteil(0.99), sortiert.empty() ? 0.0f : sortiert.back(), taktMs,
                  laengsteWelleNummer, static_cast<double>(laengsteWelle) / TAKTE_PRO_SEKUNDE, zuSpaet,
                  wand > 0.0 ? 100.0 * rechenzeit / wand : 0.0);
    if (hatSystemEnde && gesamtEnde > gesamtStart) {
        haengeFormatAn(text,
                       "  Last des ganzen Systems: %.1f %% (alle %d Kerne zusammen)\n",
                       100.0 * static_cast<double>(belegtEnde - belegtStart) / static_cast<double>(gesamtEnde - gesamtStart),
                       kerneEnde);
    }
    haengeFormatAn(text,
                   "  Davon unterbrochen:   %lld (das Programm rechnete dabei kaum, das System hielt es an)\n"
                   "  Langsamste Takte (verstrichen / davon gerechnet):",
                   zuSpaetUnterbrochen);
    for (const Langsam& l : langsame) {
        haengeFormatAn(text, " %.1f/%.1f ms", l.uhr, l.cpu);
    }
    text.push_back('\n');
    {
        // M4b: Wie viele XP gab es (Spieler und Waffen), und wie viele pro Stunde Spielzeit?
        const double stunden = static_cast<double>(spiel.zustand().wellen.zeit) / 3600.0;
        haengeFormatAn(text,
                       "  XP (M4b):             Spieler %d (%.0f pro Stunde), Waffen:", fortschritt.spielerXp,
                       stunden > 0.0 ? fortschritt.spielerXp / stunden : 0.0);
        for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
            haengeFormatAn(text, " %s %d", waffenKennung(static_cast<WaffenKlasse>(k)),
                           fortschritt.waffen[static_cast<std::size_t>(k)].xp);
        }
        haengeFormatAn(text, ", Spielzeit %.0f s\n", static_cast<double>(spiel.zustand().wellen.zeit));
    }
    if (!o.schnell) {
        const bool bestanden = zuSpaet == 0 && wand > 0.0 && 100.0 * rechenzeit / wand < 50.0;
        haengeFormatAn(text,
                       "  Ergebnis: %s (Grenze: kein Takt zu spaet, unter 50 %% eines Kerns)\n",
                       bestanden ? "BESTANDEN" : "NICHT BESTANDEN");
    }
    std::fputs(text.c_str(), stdout);
    if (!o.ausgabe.empty()) {
        std::ofstream datei(o.ausgabe, std::ios::binary);
        datei << text;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    using namespace milly;
    Optionen o;
    if (const int code = parseOptionen(argc, argv, o); code >= 0) return code;

    std::string fehler;
    auto geladen = ladeWerte(o.werteOrdner, &fehler);
    if (!geladen) {
        std::printf("FEHLER: Werte nicht lesbar: %s\n", fehler.c_str());
        return 1;
    }
    if (!o.importKonto.empty()) return fuehreKontoImportAus(o, std::make_shared<const Werte>(std::move(*geladen)));
    if (o.koop) return starteKoopServer(o, std::make_shared<const Werte>(std::move(*geladen)));
    return fuehreLasttestAus(o, std::move(*geladen));
}
