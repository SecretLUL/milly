// Automatische Tests für den Selbst-Updater (M5d, Schritt 17): Prüfsumme, Liste, Signatur und der ganze Weg
// über eine echte Verbindung (Server und Spiel über Localhost): Update von A auf B, veränderte Datei,
// veränderte Liste, falscher Schlüssel, abgebrochenes Laden, alter Stand, stummer Server.
#include "kern/netz.h"
#include "kern/sha256.h"
#include "kern/signatur.h"
#include "kern/update.h"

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

std::string hex(const Sha256Wert& w) {
    return alsHex(w.data(), w.size());
}

void schreibe(const fs::path& pfad, const std::string& inhalt) {
    fs::create_directories(pfad.parent_path());
    std::ofstream aus(pfad, std::ios::binary | std::ios::trunc);
    aus << inhalt;
}

std::string lies(const fs::path& pfad) {
    std::ifstream ein(pfad, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(ein)), std::istreambuf_iterator<char>());
}

// Ein frischer, leerer Ordner für einen Test.
fs::path testOrdner(const std::string& name) {
    const fs::path p = fs::temp_directory_path() / "milly_test_update" / name;
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p);
    return p;
}

// Legt einen kleinen Spielordner an: Programm, Werte, eine große Datei (mehrere Stücke) und Spieler-Dateien.
void baueSpielordner(const fs::path& o, const std::string& fassung) {
    schreibe(o / "Milly.exe", "PROGRAMM " + fassung);
    schreibe(o / "werte" / "waffen.toml", "schaden = " + fassung + "\n");
    schreibe(o / "werte" / "spieler.toml", "tempo = 5\n"); // bleibt in allen Fassungen gleich
    std::string gross;
    for (int i = 0; i < 9000; ++i) gross += "Zeile " + std::to_string(i) + " der Fassung " + fassung + "\n";
    schreibe(o / "assets" / "sounds" / "gross.dat", gross); // rund 250 KB = mehrere Stücke
    schreibe(o / "msvcp140.dll", "LAUFZEIT"); // gehört nicht in die Liste
}

void schreibeSpielerDateien(const fs::path& o) {
    schreibe(o / "einstellungen.toml", "spieler_name = \"Test\"\n");
    schreibe(o / "spielstand.toml", "xp = 4711\n");
    schreibe(o / "spielstand.sicherung.toml", "xp = 4700\n");
    schreibe(o / "bauten.toml", "bau = 1\n");
    schreibe(o / "ergebnisse" / "spiel" / "protokoll.txt", "alt\n");
}

#ifdef _WIN32
// Macht aus einem Spielordner ein Paket: Liste schreiben und unterschreiben.
void macheZumPaket(const fs::path& o, std::uint64_t stand, const GeheimerSchluessel& geheim, std::uint16_t port) {
    UpdateManifest m;
    std::string fehler;
    REQUIRE_MESSAGE(erzeugeManifest(o.string(), stand, "Fassung " + std::to_string(stand), m, &fehler), fehler);
    const std::string text = schreibeManifest(m);
    Signatur sig{};
    REQUIRE(signiere(reinterpret_cast<const std::uint8_t*>(text.data()), text.size(), geheim, sig));
    schreibe(o / "paket" / "manifest.txt", text);
    schreibe(o / "paket" / "manifest.sig", std::string(sig.begin(), sig.end()));
    schreibe(o / "paket" / "quelle.toml", "server = \"127.0.0.1\"\nport = " + std::to_string(port) + "\n");
}

// Ein Server im Hintergrund, der nur Update-Fragen beantwortet (wie der Koop-Server es tut).
struct TestServer {
    NetzServer netz;
    UpdateQuelle quelle;
    std::atomic<bool> weiter{true};
    std::atomic<bool> stumm{false}; // beantwortet nichts (wie ein älterer Server)
    std::atomic<int> stueckeGesendet{0};
    std::thread faden;

    void starte(std::uint16_t port) {
        std::string fehler;
        REQUIRE_MESSAGE(netz.starte(port, &fehler), fehler);
        faden = std::thread([this]() {
            std::vector<NetzServer::Nachricht> post;
            while (weiter.load()) {
                netz.aktualisiereMitWartezeit(post, 5);
                for (const NetzServer::Nachricht& n : post) {
                    if (stumm.load()) continue;
                    if (n.art == NetzServer::Nachricht::Art::Paket && n.paketArt == PaketArt::UpdateStueckAnfrage) ++stueckeGesendet;
                    beantworteUpdateAnfrage(netz, n, &quelle);
                }
                netz.flushe();
            }
        });
    }
    ~TestServer() {
        weiter.store(false);
        if (faden.joinable()) faden.join();
        netz.stoppe();
    }
};

UpdateAuftrag auftragFuer(const fs::path& spiel, std::uint16_t port, const GeheimerSchluessel& geheim) {
    UpdateAuftrag a;
    a.server = "127.0.0.1";
    a.port = port;
    a.wurzel = spiel.string();
    a.schluessel = oeffentlicherTeil(geheim);
    a.verbindenMs = 1500;
    a.stilleMs = 4000;
    return a;
}
#endif

} // namespace

TEST_CASE("Updater: SHA-256 stimmt mit den Beispielwerten des Standards überein") {
    CHECK(hex(sha256("", 0)) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hex(sha256("abc", 3)) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string lang = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    CHECK(hex(sha256(lang.data(), lang.size())) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // Eine Million „a“, in ungleichen Häppchen gefüttert (prüft die Block-Grenzen).
    Sha256 s;
    const std::string a(1000000, 'a');
    std::size_t pos = 0, schritt = 1;
    while (pos < a.size()) {
        const std::size_t n = std::min(schritt, a.size() - pos);
        s.fuege(a.data() + pos, n);
        pos += n;
        schritt = schritt * 3 % 257 + 1;
    }
    CHECK(hex(s.ende()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // Hex hin und zurück.
    Sha256Wert w = sha256("abc", 3), w2{};
    CHECK(ausHex(hex(w), w2.data(), w2.size()));
    CHECK(w == w2);
    CHECK(!ausHex("zz", w2.data(), 1));
    CHECK(!ausHex("abc", w2.data(), 1));
}

TEST_CASE("Updater: erlaubte und verbotene Pfade") {
    CHECK(updatePfadErlaubt("Milly.exe"));
    CHECK(updatePfadErlaubt("assets/sounds/schuss 1.ogg"));
    CHECK(updatePfadErlaubt("werte/waffen.toml"));
    // Aus dem Spielordner heraus:
    CHECK(!updatePfadErlaubt("../boese.exe"));
    CHECK(!updatePfadErlaubt("assets/../../boese.exe"));
    CHECK(!updatePfadErlaubt("/windows/system32/x.dll"));
    CHECK(!updatePfadErlaubt("C:/windows/x.dll"));
    CHECK(!updatePfadErlaubt("assets\\x.ogg"));
    CHECK(!updatePfadErlaubt("assets//x.ogg"));
    CHECK(!updatePfadErlaubt("assets/./x.ogg"));
    CHECK(!updatePfadErlaubt("assets/x.ogg."));
    CHECK(!updatePfadErlaubt(""));
    CHECK(!updatePfadErlaubt("assets/"));
    CHECK(!updatePfadErlaubt("assets/kl\xC3\xA4nge.ogg")); // keine Umlaute
    // Die Dateien des Spielers und der Bereich des Updaters selbst:
    CHECK(!updatePfadErlaubt("einstellungen.toml"));
    CHECK(!updatePfadErlaubt("Einstellungen.TOML"));
    CHECK(!updatePfadErlaubt("bauten.toml"));
    CHECK(!updatePfadErlaubt("spielstand.toml"));
    CHECK(!updatePfadErlaubt("spielstand.sicherung.toml"));
    CHECK(!updatePfadErlaubt("ergebnisse/spiel/protokoll.txt"));
    CHECK(!updatePfadErlaubt("paket/manifest.txt"));
}

TEST_CASE("Updater: Liste schreiben und lesen, kaputte Listen werden abgelehnt") {
    UpdateManifest m;
    m.stand = 202611241530ull;
    m.version = "24.11.2026 15:30";
    UpdateDatei a;
    a.pfad = "Milly.exe";
    a.summe = sha256("eins", 4);
    a.groesse = 5650944;
    UpdateDatei b;
    b.pfad = "assets/sounds/schuss 1.ogg";
    b.summe = sha256("zwei", 4);
    b.groesse = 0;
    m.dateien = {a, b};
    const std::string text = schreibeManifest(m);
    UpdateManifest g;
    std::string fehler;
    REQUIRE_MESSAGE(leseManifest(text, g, &fehler), fehler);
    CHECK(g.stand == m.stand);
    CHECK(g.version == m.version);
    REQUIRE(g.dateien.size() == 2);
    CHECK(g.dateien[0].pfad == "Milly.exe");
    CHECK(g.dateien[0].groesse == 5650944);
    CHECK(g.dateien[0].summe == a.summe);
    CHECK(g.dateien[1].pfad == "assets/sounds/schuss 1.ogg");
    CHECK(schreibeManifest(g) == text);

    // Abgeschnitten (die Zeile „ende“ fehlt), fremde erste Zeile, verbotener Pfad, doppelter Pfad, falsche Anzahl.
    CHECK(!leseManifest(text.substr(0, text.rfind("ende")), g));
    CHECK(!leseManifest("etwas anderes\n" + text, g));
    std::string boese = text;
    boese.replace(boese.find("Milly.exe"), 9, "../Mi.exe");
    CHECK(!leseManifest(boese, g));
    std::string doppelt = text;
    doppelt.replace(doppelt.find("assets/sounds/schuss 1.ogg"), 26, "milly.EXE");
    CHECK(!leseManifest(doppelt, g));
    std::string anzahl = text;
    anzahl.replace(anzahl.find("ende 2"), 6, "ende 3");
    CHECK(!leseManifest(anzahl, g));
    CHECK(!leseManifest("", g));
}

TEST_CASE("Updater: Pakete packen und entpacken") {
    CHECK(entpackeUpdateInfoAnfrage(packeUpdateInfoAnfrage().data(), packeUpdateInfoAnfrage().size()));
    PaketUpdateInfo i;
    i.vorhanden = true;
    i.stand = 202611241530ull;
    i.version = "24.11.2026 15:30";
    i.manifestGroesse = 12345;
    i.signaturGroesse = 64;
    i.dateiAnzahl = 321;
    const auto bi = packeUpdateInfo(i);
    PaketUpdateInfo i2;
    REQUIRE(entpackeUpdateInfo(bi.data(), bi.size(), i2));
    CHECK(i2.vorhanden);
    CHECK(i2.stand == i.stand);
    CHECK(i2.version == i.version);
    CHECK(i2.manifestGroesse == 12345);
    CHECK(i2.dateiAnzahl == 321);
    CHECK(!entpackeUpdateInfo(bi.data(), bi.size() - 3, i2));

    PaketUpdateStueckAnfrage a;
    a.stand = 7;
    a.index = UPDATE_INDEX_MANIFEST;
    a.versatz = 1ull << 33;
    a.laenge = 4096;
    const auto ba = packeUpdateStueckAnfrage(a);
    PaketUpdateStueckAnfrage a2;
    REQUIRE(entpackeUpdateStueckAnfrage(ba.data(), ba.size(), a2));
    CHECK(a2.index == UPDATE_INDEX_MANIFEST);
    CHECK(a2.versatz == (1ull << 33));
    CHECK(a2.laenge == 4096);

    PaketUpdateStueck s;
    s.stand = 7;
    s.index = 3;
    s.versatz = 96;
    s.ok = true;
    s.daten = {1, 2, 3, 4, 5};
    const auto bs = packeUpdateStueck(s);
    PaketUpdateStueck s2;
    REQUIRE(entpackeUpdateStueck(bs.data(), bs.size(), s2));
    CHECK(s2.ok);
    CHECK(s2.daten == s.daten);
    CHECK(!entpackeUpdateStueck(bs.data(), bs.size() - 1, s2)); // Länge passt nicht zum Inhalt
    // Ein fremdes Paket (andere Art) wird nicht angenommen.
    CHECK(!entpackeUpdateStueck(bi.data(), bi.size(), s2));
}

#ifdef _WIN32

TEST_CASE("Updater: Signatur gilt nur für genau diese Daten und diesen Schlüssel") {
    REQUIRE(signaturVerfuegbar());
    GeheimerSchluessel geheim{}, fremd{};
    REQUIRE(erzeugeSchluesselpaar(geheim));
    REQUIRE(erzeugeSchluesselpaar(fremd));
    CHECK(geheim != fremd);
    const std::string text = "milly-update 1\nstand 5\n";
    const auto* daten = reinterpret_cast<const std::uint8_t*>(text.data());
    Signatur sig{};
    REQUIRE(signiere(daten, text.size(), geheim, sig));
    CHECK(pruefeSignatur(daten, text.size(), sig.data(), sig.size(), oeffentlicherTeil(geheim)));
    // Ein Zeichen anders:
    std::string anders = text;
    anders[anders.size() - 2] = '6';
    CHECK(!pruefeSignatur(reinterpret_cast<const std::uint8_t*>(anders.data()), anders.size(), sig.data(), sig.size(),
                          oeffentlicherTeil(geheim)));
    // Fremder Schlüssel, veränderte Signatur, falsche Länge:
    CHECK(!pruefeSignatur(daten, text.size(), sig.data(), sig.size(), oeffentlicherTeil(fremd)));
    Signatur kaputt = sig;
    kaputt[10] ^= 1;
    CHECK(!pruefeSignatur(daten, text.size(), kaputt.data(), kaputt.size(), oeffentlicherTeil(geheim)));
    CHECK(!pruefeSignatur(daten, text.size(), sig.data(), sig.size() - 1, oeffentlicherTeil(geheim)));
    const Signatur leer{};
    CHECK(!pruefeSignatur(daten, text.size(), leer.data(), leer.size(), oeffentlicherTeil(geheim)));
}

TEST_CASE("Updater: von Fassung A auf Fassung B über eine echte Verbindung") {
    const std::uint16_t port = 27961;
    GeheimerSchluessel geheim{};
    REQUIRE(erzeugeSchluesselpaar(geheim));
    const fs::path spiel = testOrdner("ab_spiel"), quelle = testOrdner("ab_quelle");
    baueSpielordner(spiel, "A");
    schreibe(spiel / "assets" / "alt.txt", "gibt es in B nicht mehr");
    macheZumPaket(spiel, 100, geheim, port);
    schreibeSpielerDateien(spiel);
    baueSpielordner(quelle, "B");
    schreibe(quelle / "assets" / "symbole" / "neu.svg", "<svg/>"); // neu in B, in einem neuen Ordner
    macheZumPaket(quelle, 200, geheim, port);

    const PaketInfo vorher = lesePaketInfo(spiel.string());
    REQUIRE(vorher.istPaket);
    CHECK(vorher.stand == 100);
    CHECK(vorher.server == "127.0.0.1");
    CHECK(vorher.port == port);

    TestServer server;
    std::string fehler;
    REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
    server.starte(port);

    UpdateFortschritt f;
    const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
    REQUIRE_MESSAGE(b.ergebnis == UpdateBericht::Ergebnis::Bereit, b.meldung);
    CHECK(b.standAlt == 100);
    CHECK(b.standNeu == 200);
    CHECK(b.dateienGeladen == 4);  // Milly.exe, waffen.toml, gross.dat, neu.svg
    CHECK(b.dateienGleich == 1);   // spieler.toml
    CHECK(f.geladen.load() == f.gesamt.load());
    CHECK(server.stueckeGesendet.load() > 6); // die große Datei kam in mehreren Stücken

    // Bis hierher ist am Spiel nichts geändert: Alles liegt im Wartebereich.
    CHECK(lies(spiel / "Milly.exe") == "PROGRAMM A");
    CHECK(lesePaketInfo(spiel.string()).stand == 100);
    REQUIRE(updateWartet(spiel.string()));

    std::vector<std::string> geaendert;
    REQUIRE_MESSAGE(wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler, &geaendert), fehler);
    CHECK(geaendert.size() == 4);
    CHECK(lies(spiel / "Milly.exe") == "PROGRAMM B");
    CHECK(lies(spiel / "werte" / "waffen.toml") == "schaden = B\n");
    CHECK(lies(spiel / "assets" / "sounds" / "gross.dat") == lies(quelle / "assets" / "sounds" / "gross.dat"));
    CHECK(lies(spiel / "assets" / "symbole" / "neu.svg") == "<svg/>");
    CHECK(!fs::exists(spiel / "assets" / "alt.txt")); // gibt es in B nicht mehr
    CHECK(lesePaketInfo(spiel.string()).stand == 200);
    CHECK(!updateWartet(spiel.string()));
    // Die Dateien des Spielers und die Laufzeit-DLL sind unberührt.
    CHECK(lies(spiel / "einstellungen.toml") == "spieler_name = \"Test\"\n");
    CHECK(lies(spiel / "spielstand.toml") == "xp = 4711\n");
    CHECK(lies(spiel / "spielstand.sicherung.toml") == "xp = 4700\n");
    CHECK(lies(spiel / "bauten.toml") == "bau = 1\n");
    CHECK(lies(spiel / "ergebnisse" / "spiel" / "protokoll.txt") == "alt\n");
    CHECK(lies(spiel / "msvcp140.dll") == "LAUFZEIT");
    // Die alten Dateien liegen beiseite, bis aufgeräumt wird.
    CHECK(lies(spiel / "paket" / "alt" / "200" / "Milly.exe") == "PROGRAMM A");
    raeumeUpdateAuf(spiel.string());
    CHECK(!fs::exists(spiel / "paket" / "alt"));

    // Noch einmal fragen: jetzt aktuell, nichts wird geladen.
    UpdateFortschritt f2;
    const UpdateBericht b2 = ladeUpdate(auftragFuer(spiel, port, geheim), f2);
    CHECK(b2.ergebnis == UpdateBericht::Ergebnis::Aktuell);
    CHECK(b2.dateienGeladen == 0);
}

TEST_CASE("Updater: veränderte Datei, veränderte Liste, fremder Schlüssel und alter Stand werden abgelehnt") {
    const std::uint16_t port = 27962;
    GeheimerSchluessel geheim{}, fremd{};
    REQUIRE(erzeugeSchluesselpaar(geheim));
    REQUIRE(erzeugeSchluesselpaar(fremd));
    const fs::path spiel = testOrdner("boese_spiel"), quelle = testOrdner("boese_quelle");
    baueSpielordner(spiel, "A");
    macheZumPaket(spiel, 100, geheim, port);
    schreibeSpielerDateien(spiel);
    baueSpielordner(quelle, "B");
    macheZumPaket(quelle, 200, geheim, port);

    auto unveraendert = [&]() {
        return lies(spiel / "Milly.exe") == "PROGRAMM A" && lies(spiel / "werte" / "waffen.toml") == "schaden = A\n" &&
               lesePaketInfo(spiel.string()).stand == 100 && !updateWartet(spiel.string()) &&
               lies(spiel / "spielstand.toml") == "xp = 4711\n";
    };
    std::string fehler;

    SUBCASE("eine Datei wurde auf dem Server nachträglich verändert (gleiche Größe)") {
        TestServer server;
        REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
        schreibe(quelle / "Milly.exe", "PROGRAMM X"); // nach dem Laden der Quelle: Der Server merkt es nicht
        server.starte(port);
        UpdateFortschritt f;
        const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
        CHECK(b.ergebnis == UpdateBericht::Ergebnis::Fehler);
        CHECK(b.meldung.find("beschädigt oder verändert") != std::string::npos);
        CHECK(unveraendert());
        CHECK(!wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler));
        CHECK(unveraendert());
    }
    SUBCASE("die Liste wurde verändert (Signatur passt nicht mehr)") {
        // Ein Angreifer tauscht das Programm und schreibt dessen Prüfsumme in die Liste; unterschreiben kann er nicht.
        schreibe(quelle / "Milly.exe", "PROGRAMM X");
        UpdateManifest m;
        REQUIRE(erzeugeManifest(quelle.string(), 200, "Fassung 200", m, &fehler));
        schreibe(quelle / "paket" / "manifest.txt", schreibeManifest(m)); // die alte Signatur bleibt liegen
        TestServer server;
        REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler); // der Server selbst prüft keine Signatur
        server.starte(port);
        UpdateFortschritt f;
        const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
        CHECK(b.ergebnis == UpdateBericht::Ergebnis::Fehler);
        CHECK(b.meldung.find("Signatur") != std::string::npos);
        CHECK(b.dateienGeladen == 0);
        CHECK(server.stueckeGesendet.load() <= 3); // nur Liste und Signatur, keine einzige Datei
        CHECK(unveraendert());
    }
    SUBCASE("das Update ist mit einem fremden Schlüssel unterschrieben") {
        macheZumPaket(quelle, 200, fremd, port);
        TestServer server;
        REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
        server.starte(port);
        UpdateFortschritt f;
        const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
        CHECK(b.ergebnis == UpdateBericht::Ergebnis::Fehler);
        CHECK(b.meldung.find("Signatur") != std::string::npos);
        CHECK(unveraendert());
    }
    SUBCASE("der Server bietet einen älteren, echten Stand an (kein Zurückdrehen)") {
        macheZumPaket(quelle, 50, geheim, port);
        TestServer server;
        REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
        server.starte(port);
        UpdateFortschritt f;
        const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
        CHECK(b.ergebnis == UpdateBericht::Ergebnis::Aktuell);
        CHECK(server.stueckeGesendet.load() == 0);
        CHECK(unveraendert());
    }
    SUBCASE("im Wartebereich wurde nach dem Laden eine Datei ausgetauscht") {
        TestServer server;
        REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
        server.starte(port);
        UpdateFortschritt f;
        const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
        REQUIRE_MESSAGE(b.ergebnis == UpdateBericht::Ergebnis::Bereit, b.meldung);
        schreibe(spiel / "paket" / "neu" / "dateien" / "Milly.exe", "PROGRAMM X");
        CHECK(!wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler));
        CHECK(fehler.find("beschädigt oder verändert") != std::string::npos);
        CHECK(unveraendert());
    }
    SUBCASE("im Wartebereich wurde nach dem Laden eine Datei geloescht (z. B. Virenscanner): kein stilles Ueberspringen") {
        TestServer server;
        REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
        server.starte(port);
        UpdateFortschritt f;
        const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
        REQUIRE_MESSAGE(b.ergebnis == UpdateBericht::Ergebnis::Bereit, b.meldung);
        REQUIRE(fs::exists(spiel / "paket" / "neu" / "dateien" / "Milly.exe"));

        // Simuliere Virenscanner: loescht Milly.exe aus dem Wartebereich vor dem Einspielen.
        fs::remove(spiel / "paket" / "neu" / "dateien" / "Milly.exe");

        std::vector<std::string> geaendert;
        CHECK(!wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler, &geaendert));
        CHECK(fehler.find("Milly.exe") != std::string::npos);
        CHECK(fehler.find("fehlt") != std::string::npos);
        CHECK(geaendert.empty());
        // Nichts darf veraendert sein und der Stand darf NICHT auf 200 ("aktuell") springen!
        CHECK(unveraendert());

        // Erneuter Start holt die fehlende Datei sauber nach und spielt das Update vollstaendig ein.
        UpdateFortschritt f2;
        const UpdateBericht b2 = ladeUpdate(auftragFuer(spiel, port, geheim), f2);
        REQUIRE_MESSAGE(b2.ergebnis == UpdateBericht::Ergebnis::Bereit, b2.meldung);
        CHECK(b2.dateienGeladen == 1); // nur die fehlende Milly.exe neu geladen
        REQUIRE_MESSAGE(wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler, &geaendert), fehler);
        CHECK(lies(spiel / "Milly.exe") == "PROGRAMM B");
        CHECK(lies(spiel / "werte" / "waffen.toml") == "schaden = B\n");
        CHECK(lesePaketInfo(spiel.string()).stand == 200);
    }
    SUBCASE("gleicher Stand, aber eine lokale Datei ist beschaedigt oder fehlt: Updater repariert statt 'aktuell'") {
        TestServer server;
        REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
        server.starte(port);
        // Erst sauber auf Stand 200 updaten.
        UpdateFortschritt f1;
        const UpdateBericht b1 = ladeUpdate(auftragFuer(spiel, port, geheim), f1);
        REQUIRE_MESSAGE(b1.ergebnis == UpdateBericht::Ergebnis::Bereit, b1.meldung);
        REQUIRE_MESSAGE(wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler), fehler);
        REQUIRE(lesePaketInfo(spiel.string()).stand == 200);

        // Jetzt eine lokale Werte-Datei kaputt machen (z. B. altes Teil-Update oder Dateischaden).
        schreibe(spiel / "werte" / "waffen.toml", "KAPUTT = ???\n");
        UpdateFortschritt f2;
        const UpdateBericht b2 = ladeUpdate(auftragFuer(spiel, port, geheim), f2);
        REQUIRE_MESSAGE(b2.ergebnis == UpdateBericht::Ergebnis::Bereit, b2.meldung);
        CHECK(b2.dateienGeladen == 1); // nur die kaputte waffen.toml
        REQUIRE_MESSAGE(wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler), fehler);
        CHECK(lies(spiel / "werte" / "waffen.toml") == "schaden = B\n");
        CHECK(lesePaketInfo(spiel.string()).stand == 200);

        // Danach wieder sauber aktuell ohne Netzwerk-Download.
        UpdateFortschritt f3;
        const UpdateBericht b3 = ladeUpdate(auftragFuer(spiel, port, geheim), f3);
        CHECK(b3.ergebnis == UpdateBericht::Ergebnis::Aktuell);
        CHECK(b3.dateienGeladen == 0);
    }
    SUBCASE("ein unvollständig hochgeladenes Paket bietet der Server gar nicht erst an") {
        fs::remove(quelle / "werte" / "waffen.toml");
        UpdateQuelle q;
        CHECK(!q.lade(quelle.string(), &fehler));
        CHECK(fehler.find("waffen.toml") != std::string::npos);
        CHECK(!q.bereit());
    }
}

TEST_CASE("Updater: abgebrochenes Laden ändert nichts, der nächste Versuch macht weiter") {
    const std::uint16_t port = 27963;
    GeheimerSchluessel geheim{};
    REQUIRE(erzeugeSchluesselpaar(geheim));
    const fs::path spiel = testOrdner("abbruch_spiel"), quelle = testOrdner("abbruch_quelle");
    baueSpielordner(spiel, "A");
    macheZumPaket(spiel, 100, geheim, port);
    baueSpielordner(quelle, "B");
    macheZumPaket(quelle, 200, geheim, port);
    TestServer server;
    std::string fehler;
    REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
    server.starte(port);

    // Abbrechen, sobald die ersten Bytes da sind.
    UpdateFortschritt f;
    std::thread stopper([&]() {
        while (f.phase.load() != UpdateFortschritt::Fertig && f.geladen.load() == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        f.abbruch.store(true);
    });
    const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
    stopper.join();
    CHECK(b.ergebnis == UpdateBericht::Ergebnis::Abgebrochen);
    CHECK(!updateWartet(spiel.string()));
    CHECK(!wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler));
    CHECK(lies(spiel / "Milly.exe") == "PROGRAMM A");
    CHECK(lies(spiel / "assets" / "sounds" / "gross.dat").find("Fassung A") != std::string::npos);
    CHECK(lesePaketInfo(spiel.string()).stand == 100);

    // Zweiter Versuch: Was schon fertig im Wartebereich liegt, wird nicht noch einmal geladen.
    UpdateFortschritt f2;
    const UpdateBericht b2 = ladeUpdate(auftragFuer(spiel, port, geheim), f2);
    REQUIRE_MESSAGE(b2.ergebnis == UpdateBericht::Ergebnis::Bereit, b2.meldung);
    CHECK(b2.dateienGeladen + b.dateienGeladen == 3); // Milly.exe, waffen.toml, gross.dat: jede genau einmal
    REQUIRE_MESSAGE(wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler), fehler);
    CHECK(lies(spiel / "Milly.exe") == "PROGRAMM B");
    CHECK(lesePaketInfo(spiel.string()).stand == 200);
}

TEST_CASE("Updater: stummer oder fehlender Server hält das Spiel nicht auf") {
    const std::uint16_t port = 27964;
    GeheimerSchluessel geheim{};
    REQUIRE(erzeugeSchluesselpaar(geheim));
    const fs::path spiel = testOrdner("stumm_spiel");
    baueSpielordner(spiel, "A");
    macheZumPaket(spiel, 100, geheim, port);

    using Uhr = std::chrono::steady_clock;
    {
        // Niemand lauscht auf dem Port.
        UpdateFortschritt f;
        UpdateAuftrag a = auftragFuer(spiel, port, geheim);
        a.verbindenMs = 700;
        const auto start = Uhr::now();
        const UpdateBericht b = ladeUpdate(a, f);
        CHECK(b.ergebnis == UpdateBericht::Ergebnis::KeinDienst);
        CHECK(std::chrono::duration<double>(Uhr::now() - start).count() < 2.0);
    }
    {
        // Ein älterer Server: nimmt die Verbindung an, kennt die Frage aber nicht.
        TestServer server;
        server.stumm.store(true);
        server.starte(port);
        UpdateFortschritt f;
        UpdateAuftrag a = auftragFuer(spiel, port, geheim);
        a.verbindenMs = 700;
        const auto start = Uhr::now();
        const UpdateBericht b = ladeUpdate(a, f);
        CHECK(b.ergebnis == UpdateBericht::Ergebnis::KeinDienst);
        CHECK(std::chrono::duration<double>(Uhr::now() - start).count() < 3.0);
    }
    {
        // Ein Server ohne hinterlegtes Update.
        TestServer server;
        server.starte(port);
        UpdateFortschritt f;
        const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
        CHECK(b.ergebnis == UpdateBericht::Ergebnis::KeinDienst);
    }
    CHECK(lies(spiel / "Milly.exe") == "PROGRAMM A");
    // Ein Ordner ohne Paket-Angaben ist kein Paket: Dort wird nie etwas geladen.
    const fs::path keinPaket = testOrdner("kein_paket");
    baueSpielordner(keinPaket, "A");
    CHECK(!lesePaketInfo(keinPaket.string()).istPaket);
    UpdateFortschritt f;
    CHECK(ladeUpdate(auftragFuer(keinPaket, port, geheim), f).ergebnis == UpdateBericht::Ergebnis::Fehler);
}

TEST_CASE("Updater: kurzzeitige Dateisperre beim Einspielen wird per Wiederholung überwunden, dauerhafte Sperre rollt sauber zurück") {
    GeheimerSchluessel geheim{};
    REQUIRE(erzeugeSchluesselpaar(geheim));

    SUBCASE("kurzzeitige Sperre (~300 ms, z. B. Vorgänger-Prozess / Virenscanner) + Offline-Anwendung aus Wartebereich") {
        const std::uint16_t port = 27965;
        const fs::path spiel = testOrdner("sperre_kurz_spiel"), quelle = testOrdner("sperre_kurz_quelle");
        baueSpielordner(spiel, "A");
        macheZumPaket(spiel, 100, geheim, port);
        baueSpielordner(quelle, "B");
        macheZumPaket(quelle, 200, geheim, port);

        {
            TestServer server;
            std::string fehler;
            REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
            server.starte(port);
            UpdateFortschritt f;
            const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
            REQUIRE_MESSAGE(b.ergebnis == UpdateBericht::Ergebnis::Bereit, b.meldung);
        }
        // Server ist beendet: Einspielen aus dem Wartebereich (In-Menü-Download + Neustart) braucht kein Netz mehr.
        REQUIRE(updateWartet(spiel.string()));
        CHECK(lies(spiel / "Milly.exe") == "PROGRAMM A");

        const std::wstring exePfad = (spiel / "Milly.exe").wstring();
        HANDLE sperre = CreateFileW(exePfad.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
        REQUIRE(sperre != INVALID_HANDLE_VALUE);
        std::thread freigabe([sperre]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            CloseHandle(sperre);
        });

        std::string fehler;
        std::vector<std::string> geaendert;
        const bool ok = wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler, &geaendert);
        freigabe.join();
        REQUIRE_MESSAGE(ok, fehler);
        CHECK(lies(spiel / "Milly.exe") == "PROGRAMM B");
        CHECK(lies(spiel / "werte" / "waffen.toml") == "schaden = B\n");
        CHECK(lesePaketInfo(spiel.string()).stand == 200);
        CHECK(!updateWartet(spiel.string()));
    }

    SUBCASE("dauerhafte Dateisperre scheitert sauber und rollt alle vorher getauschten Dateien atomar zurück") {
        const std::uint16_t port = 27966;
        const fs::path spiel = testOrdner("sperre_lang_spiel"), quelle = testOrdner("sperre_lang_quelle");
        baueSpielordner(spiel, "A");
        macheZumPaket(spiel, 100, geheim, port);
        baueSpielordner(quelle, "B");
        macheZumPaket(quelle, 200, geheim, port);

        {
            TestServer server;
            std::string fehler;
            REQUIRE_MESSAGE(server.quelle.lade(quelle.string(), &fehler), fehler);
            server.starte(port);
            UpdateFortschritt f;
            const UpdateBericht b = ladeUpdate(auftragFuer(spiel, port, geheim), f);
            REQUIRE_MESSAGE(b.ergebnis == UpdateBericht::Ergebnis::Bereit, b.meldung);
        }

        // werte/waffen.toml (kommt alphabetisch nach Milly.exe) dauerhaft exklusiv sperren -> Rollback muss Milly.exe retten!
        const std::wstring tomlPfad = (spiel / "werte" / "waffen.toml").wstring();
        HANDLE sperre = CreateFileW(tomlPfad.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
        REQUIRE(sperre != INVALID_HANDLE_VALUE);

        std::string fehler;
        std::vector<std::string> geaendert;
        const bool ok = wendeUpdateAn(spiel.string(), oeffentlicherTeil(geheim), &fehler, &geaendert);
        CloseHandle(sperre);

        CHECK_FALSE(ok);
        CHECK(fehler.find("waffen.toml") != std::string::npos);
        CHECK(lies(spiel / "Milly.exe") == "PROGRAMM A");
        CHECK(lies(spiel / "werte" / "waffen.toml") == "schaden = A\n");
        CHECK(lesePaketInfo(spiel.string()).stand == 100);
    }
}

#endif // _WIN32
