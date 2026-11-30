// Gruppe „juggernaut“: Tests für den Juggernaut-Anzug (Minigun + Bonus-Panzerung).
// Diese Datei gehört der Gruppe „juggernaut“. Geprüft wird die Spielwirkung offline (Spielkern allein), im
// Koop-Spielkern des Servers mit zwei Spielern, in der Client-Vorhersage (0 ms) und echt über das Netz
// (lokaler KoopServer auf 127.0.0.1:27974 + Netz-Client).
#include <doctest/doctest.h>

#include "darstellung/waffen_pruefer.h"
#include "darstellung/waffenmodell.h"
#include "hilfe.h"
#include "kern/bau.h"
#include "kern/koop_server.h"
#include "kern/netz.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

Karte offeneWellenKarteJugg() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return k;
}

Loadout loadoutMitAnzug() {
    Loadout lo;
    lo.killstreaks = {KillstreakArt::JuggernautAnzug, KillstreakArt::Uav, KillstreakArt::Moerserschlag};
    return lo;
}

int zaehleArt(const std::vector<Ereignis>& liste, EreignisArt art, int wert = -1) {
    int n = 0;
    for (const Ereignis& e : liste) n += (e.art == art && (wert < 0 || e.wert == wert)) ? 1 : 0;
    return n;
}

// Offline: Killserien-Platz 1 (Juggernaut) bereitstellen und mit der Killserien-Taste auslösen.
void legeAnzugAn(Spiel& spiel) {
    spiel.zustandVeraenderbar().spieler.streakBereitMaske |= 1u;
    spiel.schritt({});
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
}

struct Offline {
    std::shared_ptr<const Werte> werte;
    Spiel spiel;
    explicit Offline(std::shared_ptr<const Werte> w, std::uint64_t saat = 15)
        : werte(std::move(w)), spiel(offeneWellenKarteJugg(), werte, saat, loadoutMitAnzug()) {
        spiel.stoppeWellen();
        spiel.schritt({});
    }
    const JuggernautAnzugWerte& j() const { return werte->killstreaks.juggernaut; }
    const KsJuggernautSpieler& anzug() const { return spiel.zustand().spieler.ksJuggernaut; }
};

} // namespace

TEST_CASE("KS Juggernaut: Kennung, Werte, Netz-Block (feuert-Bit) und Minigun-Sonderwaffe") {
    CHECK(killstreakAusKennung(killstreakKennung(KillstreakArt::JuggernautAnzug)) == KillstreakArt::JuggernautAnzug);
    const auto werte = ladeTestWerte();
    const JuggernautAnzugWerte& j = werte->killstreaks.juggernaut;
    CHECK(j.munition == 300);        // Ammar #37: „ein wenig mehr Muni und Panzerung“
    CHECK(j.bonusPanzerung == doctest::Approx(750.0f));
    CHECK(j.kills == 15);
    CHECK(j.anlaufZeit > 0.0f);
    CHECK(j.auslaufZeit > 0.0f);
    CHECK(j.reichweiteMin >= j.reichweiteVoll);

    PaketSnapshot snap;
    snap.spieler.ksJuggernaut.anzugAktiv = true;
    snap.spieler.ksJuggernaut.feuert = true;
    snap.spieler.ksJuggernaut.munition = 123;
    snap.spieler.ksJuggernaut.panzerung = 412.0f;
    snap.spieler.ksJuggernaut.panzerungMax = 600.0f;
    snap.spieler.ksJuggernaut.anlauf = 1.0f;
    const auto roh = packeSnapshot(snap);
    PaketSnapshot r;
    REQUIRE(entpackeSnapshot(roh.data(), roh.size(), r));
    CHECK(r.spieler.ksJuggernaut.anzugAktiv);
    CHECK(r.spieler.ksJuggernaut.feuert);
    CHECK(r.spieler.ksJuggernaut.munition == 123);
    CHECK(r.spieler.ksJuggernaut.panzerung == doctest::Approx(412.0f));
    CHECK(r.spieler.ksJuggernaut.anlauf == doctest::Approx(1.0f));

    KsJuggernautSpieler s;
    CHECK(ksJuggernautMitspielerBits(s) == 0u);
    s.anzugAktiv = true;
    CHECK(ksJuggernautMitspielerBits(s) == 1u);
    s.feuert = true;
    CHECK(ksJuggernautMitspielerBits(s) == 3u);

    // Die Minigun ist eine Sonderwaffe mit eigener Kennung (nicht in der Werkbank wählbar), Geometrie sauber.
    CHECK(sonderwaffeAusKennung("minigun") == Sonderwaffe::Minigun);
    CHECK_FALSE(waffeAusKennung("minigun").has_value());
    WaffenHaltung h;
    h.haende = false;
    WaffenModell modell;
    baueSonderwaffe(Sonderwaffe::Minigun, h, modell);
    CHECK(modell.quader.size() > 80u);
    CHECK(modell.muendung.z > 0.5f);
    const WaffenKomplettBefund befund = pruefeSonderwaffeKomplett(Sonderwaffe::Minigun);
    CHECK(befund.sauber());
    CHECK(befund.basis.inseln.empty());
    CHECK(befund.gesamtZFightsKritisch == 0);
    // Mit Händen (1.-Person) ebenfalls ohne schwebende Teile.
    WaffenHaltung mitHaenden;
    WaffenModell modellHaende;
    baueMinigun(mitHaenden, modellHaende, 0.4f);
    CHECK(pruefeWaffenModell(modellHaende).inseln.empty());
    // Gegner-Variante: dieselben festen Teile plus Laser-Modul.
    std::vector<WaffenQuader> gegner;
    baueGegnerMinigunGehaeuse(gegner);
    CHECK(gegner.size() > 60u);
}

TEST_CASE("KS Juggernaut: Anzug gibt Bonus-Panzerung, Schaden-Faktor und Tempo-Faktor") {
    Offline o(ladeTestWerte());
    const float hp = o.spiel.zustand().spieler.gesundheit;
    const float platten = o.spiel.zustand().spieler.panzerung;
    REQUIRE(o.spiel.zustand().spieler.streakBereitMaske == 0u);

    legeAnzugAn(o.spiel);
    CHECK(zaehleArt(o.spiel.ereignisse(), EreignisArt::AnzugAn) == 1);
    REQUIRE(o.anzug().anzugAktiv);
    CHECK((o.spiel.zustand().spieler.streakBereitMaske & 1u) == 0u); // Platz verbraucht
    CHECK(o.anzug().munition == o.j().munition);
    CHECK(o.anzug().panzerung == doctest::Approx(o.j().bonusPanzerung));
    CHECK(o.anzug().panzerungMax == doctest::Approx(o.j().bonusPanzerung));

    // Eingehender Schaden mal schaden_faktor, zuerst von der Bonus-Panzerung abgefangen (Gesundheit & Platten bleiben).
    o.spiel.schadeSpieler(100.0f, o.spiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 10.0f});
    CHECK(o.anzug().panzerung == doctest::Approx(o.j().bonusPanzerung - 100.0f * o.j().schadenFaktor));
    CHECK(o.spiel.zustand().spieler.gesundheit == doctest::Approx(hp));
    CHECK(o.spiel.zustand().spieler.panzerung == doctest::Approx(platten));
    CHECK(zaehleArt(o.spiel.ereignisse(), EreignisArt::AnzugTreffer, 0) == 1);

    // Tempo: geradeaus laufen im Anzug gegen ohne Anzug.
    laufe(o.spiel, TASTE_VOR, sekunden(1.5f));
    const float mitAnzug = tempoFlach(o.spiel);
    Offline ohne(ladeTestWerte());
    laufe(ohne.spiel, TASTE_VOR, sekunden(1.5f));
    const float ohneAnzug = tempoFlach(ohne.spiel);
    REQUIRE(ohneAnzug > 1.0f);
    CHECK(mitAnzug / ohneAnzug == doctest::Approx(o.j().tempoFaktor).epsilon(0.03));
}

TEST_CASE("KS Juggernaut: schwere Schritte (AnzugTreffer wert 1 zu jedem eigenen Schritt)") {
    Offline o(ladeTestWerte());
    legeAnzugAn(o.spiel);
    int schritte = 0, schwer = 0;
    for (int t = 0; t < sekunden(3.0f); ++t) {
        o.spiel.schritt({TASTE_VOR, 0.0f, 0.0f});
        schritte += zaehleArt(o.spiel.ereignisse(), EreignisArt::Schritt) +
                    zaehleArt(o.spiel.ereignisse(), EreignisArt::SchrittMetall);
        schwer += zaehleArt(o.spiel.ereignisse(), EreignisArt::AnzugTreffer, 1);
    }
    CHECK(schritte > 2);
    CHECK(schwer == schritte);
}

TEST_CASE("KS Juggernaut: Minigun feuert erst nach Anlege-Geste und Anlauf") {
    Offline o(ladeTestWerte());
    legeAnzugAn(o.spiel);
    // Während der Anlege-Geste: Abzug gedrückt, aber kein Anlauf und kein Schuss.
    const int anlegeTakte = static_cast<int>(std::floor(o.j().anlegeZeit * 60.0f)) - 2;
    int frueh = 0;
    for (int t = 0; t < anlegeTakte; ++t) {
        o.spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        frueh += zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunSchuss);
        CHECK(o.anzug().anlauf == doctest::Approx(0.0f));
    }
    CHECK(frueh == 0);
    laufe(o.spiel, 0, sekunden(o.j().anlegeZeit));

    // Abzug: Läufe drehen hoch, der erste Schuss fällt erst, wenn sie voll angelaufen sind.
    int ersterSchussTakt = -1, anlaufEv = 0;
    for (int t = 1; t <= 120 && ersterSchussTakt < 0; ++t) {
        o.spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        anlaufEv += zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunAnlauf);
        if (zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunSchuss) > 0) ersterSchussTakt = t;
    }
    const int erwartet = static_cast<int>(std::ceil(o.j().anlaufZeit * 60.0f - 1.0e-3f));
    CHECK(anlaufEv == 1);
    CHECK(ersterSchussTakt >= erwartet);
    CHECK(ersterSchussTakt <= erwartet + 1);
    CHECK(o.anzug().feuert);
    CHECK(o.anzug().anlauf == doctest::Approx(1.0f));

    // Loslassen: kein Schuss mehr, Auslauf-Ereignis, Läufe drehen aus.
    o.spiel.schritt({});
    CHECK(zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunAuslauf) == 1);
    CHECK(zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunSchuss) == 0);
    CHECK_FALSE(o.anzug().feuert);
    CHECK(o.anzug().anlauf < 1.0f);
    laufe(o.spiel, 0, sekunden(o.j().auslaufZeit) + 1);
    CHECK(o.anzug().anlauf == doctest::Approx(0.0f));
}

TEST_CASE("KS Juggernaut: Minigun verbraucht genau munition Schuss, dann endet der Anzug und die Loadout-Waffe kommt zurueck") {
    Offline o(ladeTestWerte());
    const int waffeVorher = o.spiel.zustand().aktiveWaffe;
    const int magazinVorher = o.spiel.zustand().waffe.munition;
    legeAnzugAn(o.spiel);
    laufe(o.spiel, 0, sekunden(o.j().anlegeZeit) + 1);
    int schuesse = 0, leer = 0, aus = 0, taktLeer = -1, taktAus = -1;
    for (int t = 0; t < sekunden(30.0f) && aus == 0; ++t) {
        o.spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        schuesse += zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunSchuss);
        const int l = zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunLeer);
        const int a = zaehleArt(o.spiel.ereignisse(), EreignisArt::AnzugAus);
        if (l > 0 && taktLeer < 0) taktLeer = t;
        if (a > 0 && taktAus < 0) taktAus = t;
        leer += l;
        aus += a;
        // Die normale Waffe wird dabei nie abgefeuert.
        CHECK(zaehleArt(o.spiel.ereignisse(), EreignisArt::Schuss) == 0);
    }
    CHECK(schuesse == o.j().munition);
    CHECK(schuesse == 300);
    CHECK(leer == 1);
    CHECK(aus == 1);
    // Nach „leer“ drehen die Läufe noch aus (auslauf_zeit), dann fällt der Anzug ab.
    CHECK(taktAus - taktLeer == doctest::Approx(o.j().auslaufZeit * 60.0f).epsilon(0.05));
    CHECK_FALSE(o.anzug().anzugAktiv);
    CHECK(o.anzug() == KsJuggernautSpieler{});

    // Danach: dieselbe Loadout-Waffe mit unverändertem Magazin, sie wird gezogen und schießt wieder.
    CHECK(o.spiel.zustand().aktiveWaffe == waffeVorher);
    CHECK(o.spiel.zustand().waffe.munition == magazinVorher);
    CHECK(o.spiel.zustand().spieler.wechselAnteil > 0.0f);
    laufe(o.spiel, 0, sekunden(1.5f));
    CHECK(o.spiel.zustand().spieler.wechselAnteil == doctest::Approx(0.0f));
    int normaleSchuesse = 0;
    for (int t = 0; t < 10; ++t) {
        o.spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        normaleSchuesse += zaehleArt(o.spiel.ereignisse(), EreignisArt::Schuss);
    }
    CHECK(normaleSchuesse > 0);
}

TEST_CASE("KS Juggernaut: Waffenwechsel, Nachladen, Zielen und Messer sind im Anzug gesperrt") {
    Offline o(ladeTestWerte());
    REQUIRE(o.spiel.zustand().aktiveWaffe == 0);
    legeAnzugAn(o.spiel);
    REQUIRE(o.anzug().anzugAktiv);
    for (std::uint32_t taste : {TASTE_WAFFE_2, TASTE_WAFFE_WECHSEL, TASTE_WAFFE_MESSER, TASTE_NACHLADEN}) {
        o.spiel.schritt({taste, 0.0f, 0.0f});
        laufe(o.spiel, 0, 30);
        CHECK(o.spiel.zustand().aktiveWaffe == 0);
        CHECK(o.spiel.zustand().spieler.wechselAnteil == doctest::Approx(0.0f));
        CHECK_FALSE(o.spiel.zustand().spieler.messerAusgeruestet);
        CHECK_FALSE(o.spiel.zustand().waffe.laedtNach);
    }
    laufe(o.spiel, TASTE_ZIELEN, 40);
    CHECK(o.spiel.zustand().spieler.zielAnteil == doctest::Approx(0.0f));
    CHECK(o.anzug().anzugAktiv);

    // Nach dem Anzug (Bonus-Panzerung leer) geht der Wechsel wieder.
    o.spiel.schadeSpieler(o.j().bonusPanzerung / std::max(o.j().schadenFaktor, 0.01f) + 1.0f,
                          o.spiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 10.0f});
    REQUIRE_FALSE(o.anzug().anzugAktiv);
    laufe(o.spiel, 0, sekunden(1.5f));
    o.spiel.schritt({TASTE_WAFFE_2, 0.0f, 0.0f});
    laufe(o.spiel, 0, sekunden(1.5f));
    CHECK(o.spiel.zustand().aktiveWaffe == 1);
}

TEST_CASE("KS Juggernaut: Anzug endet richtig (Bonus-Panzerung leer, Zeit um, tot; schon aktiv = Platz bleibt)") {
    SUBCASE("Bonus-Panzerung aufgebraucht: Rest geht auf die normale Panzerung") {
        Offline o(ladeTestWerte());
        const float platten = o.spiel.zustand().spieler.panzerung;
        REQUIRE(platten > 50.0f);
        legeAnzugAn(o.spiel);
        const float noetig = o.j().bonusPanzerung / o.j().schadenFaktor;
        o.spiel.schadeSpieler(noetig + 50.0f, o.spiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 10.0f});
        CHECK_FALSE(o.anzug().anzugAktiv);
        CHECK(zaehleArt(o.spiel.ereignisse(), EreignisArt::AnzugAus) == 1);
        CHECK(o.spiel.zustand().spieler.panzerung == doctest::Approx(platten - 50.0f * o.j().schadenFaktor));
        // Ohne Anzug wirkt der Schaden wieder voll (kein Faktor mehr).
        const float vorher = o.spiel.zustand().spieler.panzerung;
        o.spiel.schadeSpieler(20.0f, o.spiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 10.0f});
        CHECK(o.spiel.zustand().spieler.panzerung == doctest::Approx(vorher - 20.0f));
    }
    SUBCASE("Zeit um (dauer > 0)") {
        Werte w = *ladeTestWerte();
        w.killstreaks.juggernaut.dauer = 2.0f;
        Offline o(std::make_shared<const Werte>(w));
        legeAnzugAn(o.spiel);
        REQUIRE(o.anzug().anzugAktiv);
        CHECK(o.anzug().rest > 1.9f);
        laufe(o.spiel, 0, sekunden(1.8f));
        CHECK(o.anzug().anzugAktiv);
        laufe(o.spiel, 0, sekunden(0.4f));
        CHECK_FALSE(o.anzug().anzugAktiv);
    }
    SUBCASE("dauer 0 = kein Zeitlimit") {
        Offline o(ladeTestWerte());
        legeAnzugAn(o.spiel);
        laufe(o.spiel, 0, sekunden(40.0f));
        CHECK(o.anzug().anzugAktiv);
        CHECK(o.anzug().munition == o.j().munition);
    }
    SUBCASE("tot: Anzug fällt sofort ab") {
        Offline o(ladeTestWerte());
        legeAnzugAn(o.spiel);
        o.spiel.zustandVeraenderbar().spieler.tot = true;
        o.spiel.schritt({});
        CHECK_FALSE(o.anzug().anzugAktiv);
    }
    SUBCASE("schon im Anzug: erneut verdient bleibt der Platz bereit (kein zweiter Anzug)") {
        Offline o(ladeTestWerte());
        legeAnzugAn(o.spiel);
        REQUIRE(o.anzug().anzugAktiv);
        o.spiel.schadeSpieler(50.0f, o.spiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 10.0f});
        const float pz = o.anzug().panzerung;
        legeAnzugAn(o.spiel);
        CHECK(zaehleArt(o.spiel.ereignisse(), EreignisArt::AnzugAn) == 0);
        CHECK((o.spiel.zustand().spieler.streakBereitMaske & 1u) != 0u);
        CHECK(o.anzug().panzerung == doctest::Approx(pz)); // nicht neu aufgefüllt
    }
}

TEST_CASE("KS Juggernaut: Minigun-Kills zaehlen als KillQuelle::Killstreak (Punkte ja, eigene Serie nein)") {
    Offline o(ladeTestWerte());
    o.spiel.setzeUnverwundbar(true);
    o.spiel.setzeGegnerStehen(true);
    legeAnzugAn(o.spiel);
    laufe(o.spiel, 0, sekunden(o.j().anlegeZeit) + 1);
    const int g = o.spiel.setzeGegner(GegnerTyp::Soldat, o.spiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 9.0f}, PI);
    REQUIRE(g >= 0);
    laufe(o.spiel, 0, 2);
    const Blick blick = zieleAuf(o.spiel, o.spiel.zustand().soldaten[static_cast<std::size_t>(g)].figur.pos +
                                              Vec3{0.0f, 1.25f, 0.0f});
    int killsKillstreak = 0, killsAnders = 0;
    for (int t = 0; t < sekunden(4.0f) && o.spiel.zustand().soldaten[static_cast<std::size_t>(g)].lebt; ++t) {
        o.spiel.schritt({TASTE_FEUERN, blick.gier, blick.neigung});
        for (const FortschrittsEreignis& fe : o.spiel.fortschrittsEreignisse()) {
            if (fe.art != FortschrittsEreignis::Art::Kill) continue;
            if (fe.quelle == KillQuelle::Killstreak) ++killsKillstreak;
            else ++killsAnders;
        }
    }
    // Kill-Feed (Integration, Board #35): Minigun-Kill trägt die Killserien-Art (Symbol „waffe_minigun“).
    REQUIRE_FALSE(o.spiel.zustand().anzeige.killFeed.empty());
    CHECK(o.spiel.zustand().anzeige.killFeed.back().quelle == KillQuelle::Killstreak);
    CHECK(o.spiel.zustand().anzeige.killFeed.back().waffe == static_cast<int>(KillstreakArt::JuggernautAnzug));
    CHECK_FALSE(o.spiel.zustand().soldaten[static_cast<std::size_t>(g)].lebt);
    CHECK(killsKillstreak == 1);
    CHECK(killsAnders == 0);
    CHECK(o.spiel.zustand().anzeige.kills == 1);
    CHECK(o.spiel.zustand().spieler.killstreak == 0); // Killserien-Kills laden die eigene Serie nicht auf
}

TEST_CASE("KS Juggernaut: Client-Vorhersage zeigt Anlauf, Feuer und Klang mit 0 ms, ohne Gegner zu treffen") {
    const auto werte = ladeTestWerte();
    const JuggernautAnzugWerte& w = werte->killstreaks.juggernaut;
    Spiel client(offeneWellenKarteJugg(), werte, 7, loadoutMitAnzug());
    client.stoppeWellen();
    const int g = client.setzeGegner(GegnerTyp::Soldat, client.zustand().spieler.ort + Vec3{0.0f, 0.0f, 9.0f}, PI);
    REQUIRE(g >= 0);
    // Wie ein Snapshot vom Server: Anzug an, volle Munition.
    KsJuggernautSpieler vomServer;
    vomServer.anzugAktiv = true;
    vomServer.munition = w.munition;
    vomServer.panzerung = vomServer.panzerungMax = w.bonusPanzerung;
    client.zustandVeraenderbar().spieler.ksJuggernaut = vomServer;
    const Blick blick = zieleAuf(client, client.zustand().soldaten[static_cast<std::size_t>(g)].figur.pos +
                                             Vec3{0.0f, 1.25f, 0.0f});
    Eingabe e{TASTE_FEUERN, blick.gier, blick.neigung};
    const int bisFeuer = sekunden(w.anlegeZeit) + sekunden(w.anlaufZeit) + 2;
    int anlauf = 0, schuesse = 0;
    for (int t = 0; t < bisFeuer + 30; ++t) {
        // Jeder Snapshot überschreibt den Block (anlauf = 0 vom Server); die Vorhersage hält ihren eigenen Stand.
        client.zustandVeraenderbar().spieler.ksJuggernaut = vomServer;
        client.schrittClientVorhersage(e);
        anlauf += zaehleArt(client.ereignisse(), EreignisArt::MinigunAnlauf);
        schuesse += zaehleArt(client.ereignisse(), EreignisArt::MinigunSchuss);
        CHECK(zaehleArt(client.ereignisse(), EreignisArt::Schuss) == 0); // Loadout-Waffe bleibt still
    }
    CHECK(anlauf == 1);
    CHECK(schuesse >= static_cast<int>(30.0f / 60.0f * w.feuerrate / 60.0f) - 1);
    CHECK(client.zustand().spieler.ksJuggernaut.feuert);
    CHECK(client.zustand().spieler.ksJuggernaut.anlauf == doctest::Approx(1.0f));
    CHECK(client.zustand().soldaten[static_cast<std::size_t>(g)].lebt); // Treffer rechnet nur der Server
    // Waffenwechsel ist auch lokal gesperrt.
    client.schrittClientVorhersage({TASTE_WAFFE_2, blick.gier, blick.neigung});
    for (int t = 0; t < 40; ++t) client.schrittClientVorhersage({0, blick.gier, blick.neigung});
    CHECK(client.zustand().aktiveWaffe == 0);
    // Ohne Anzug (Snapshot) übernimmt wieder die normale Waffe.
    client.zustandVeraenderbar().spieler.ksJuggernaut = KsJuggernautSpieler{};
    client.schrittClientVorhersage({0, blick.gier, blick.neigung});
    CHECK(client.zustand().spieler.ksJuggernaut == KsJuggernautSpieler{});
}

TEST_CASE("KS Juggernaut: Koop-Spielkern mit 2 Spielern – nur B traegt den Anzug, A sieht Minigun und hoert die Schuesse") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.juggernaut.kills = 1;
    const Loadout lo = loadoutMitAnzug();
    Spiel spiel(baueIndustriegelaende(), w, 4712, lo);
    spiel.aktiviereKoop(true);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "A", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "B", lo));
    spiel.stoppeWellen();
    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = aktiv[1] = true;
    std::array<Eingabe, MAX_KOOP_SPIELER> e{};
    e[0].gier = e[1].gier = PI;
    spiel.schrittKoop(e, aktiv);
    const Vec3 oB = spiel.zustandFuerSpieler(1).spieler.ort;

    // B holt einen Kill mit dem Messer -> Juggernaut (1 Kill) bereit -> Taste [5].
    const int g = spiel.setzeGegner(GegnerTyp::Soldat, oB + Vec3{0.0f, 0.0f, -1.15f}, PI);
    REQUIRE(g >= 0);
    e[1].tasten = TASTE_MESSER;
    spiel.schrittKoop(e, aktiv);
    e[1].tasten = 0;
    for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 6; ++t) spiel.schrittKoop(e, aktiv);
    REQUIRE((spiel.zustandFuerSpieler(1).spieler.streakBereitMaske & 1u) != 0u);
    e[1].tasten = TASTE_STREAK_1;
    spiel.schrittKoop(e, aktiv);
    int anzugAnFuerA = 0;
    for (const Ereignis& ev : spiel.ereignisse()) {
        if (ev.art == EreignisArt::AnzugAn && ev.spieler == 1) ++anzugAnFuerA;
    }
    CHECK(anzugAnFuerA == 1);
    e[1].tasten = 0;
    spiel.schrittKoop(e, aktiv);

    auto mitspielerB = [&](const SpielZustand& sichtA) -> const MitspielerZustand* {
        for (const MitspielerZustand& m : sichtA.mitspieler) {
            if (m.platz == 1) return &m;
        }
        return nullptr;
    };
    {
        const SpielZustand sichtA = spiel.zustandFuerSpieler(0);
        const MitspielerZustand* m = mitspielerB(sichtA);
        REQUIRE(m != nullptr);
        CHECK(m->ksJuggernautBits == 1u);
        CHECK_FALSE(sichtA.spieler.ksJuggernaut.anzugAktiv); // A selbst trägt keinen Anzug
        CHECK(spiel.zustandFuerSpieler(1).spieler.ksJuggernaut.anzugAktiv);
    }
    for (int t = 0; t < sekunden(w->killstreaks.juggernaut.anlegeZeit) + 1; ++t) spiel.schrittKoop(e, aktiv);

    // B feuert: A sieht Bit 1 (feuert) und bekommt die Minigun-Schüsse von B als Welt-Ereignisse.
    e[1].tasten = TASTE_FEUERN;
    int schuesseVonB = 0, schuesseVonA = 0;
    bool bitsFeuer = false;
    for (int t = 0; t < sekunden(1.5f); ++t) {
        spiel.schrittKoop(e, aktiv);
        for (const Ereignis& ev : spiel.ereignisse()) {
            if (ev.art == EreignisArt::MinigunSchuss) (ev.spieler == 1 ? schuesseVonB : schuesseVonA) += 1;
        }
        const SpielZustand sichtA = spiel.zustandFuerSpieler(0);
        const MitspielerZustand* m = mitspielerB(sichtA);
        if (m && m->ksJuggernautBits == 3u) bitsFeuer = true;
    }
    CHECK(bitsFeuer);
    CHECK(schuesseVonB > 10);
    CHECK(schuesseVonA == 0);
    CHECK(spiel.zustandFuerSpieler(1).spieler.ksJuggernaut.munition == w->killstreaks.juggernaut.munition - schuesseVonB);
    CHECK_FALSE(spiel.zustandFuerSpieler(0).spieler.ksJuggernaut.anzugAktiv);
}

TEST_CASE("KS Juggernaut: echter Netz-Client gegen lokalen KoopServer (Port 27974) – Anzug, Munition, Feuer im Snapshot") {
    auto w = std::make_shared<Werte>(*ladeTestWerte());
    w->killstreaks.juggernaut.kills = 1;

    KoopServer server(w, true);
    std::string fehler;
    constexpr std::uint16_t TEST_PORT = 27974;
    REQUIRE_MESSAGE(server.starte(TEST_PORT, &fehler), fehler);
    NetzClient client;
    REQUIRE_MESSAGE(client.verbinde("127.0.0.1", TEST_PORT, &fehler), fehler);

    bool runde = false;
    int platz = -1;
    PaketSnapshot letzter;
    bool hatSnapshot = false;
    std::uint32_t seq = 1;
    int minigunSchuesseEmpfangen = 0, anzugAnEmpfangen = 0;
    std::vector<NetzClient::Nachricht> msgs;

    auto verarbeite = [&]() {
        client.aktualisiere(msgs);
        for (const auto& msg : msgs) {
            if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
                PaketHallo h;
                h.name = "Ammar";
                h.loadoutText = "primaer=sturmgewehr;killstreaks=juggernaut_anzug,uav,moerserschlag";
                client.sende(packeHallo(h), true);
            } else if (msg.art == NetzClient::Nachricht::Art::Paket) {
                if (msg.paketArt == PaketArt::Willkommen) {
                    PaketWillkommen wk;
                    REQUIRE(entpackeWillkommen(msg.daten.data(), msg.daten.size(), wk));
                    REQUIRE(wk.angenommen);
                    platz = wk.eigenerPlatz;
                    PaketLobbyAktion a;
                    a.bereit = true;
                    client.sende(packeLobbyAktion(a), true);
                } else if (msg.paketArt == PaketArt::RundeStart) {
                    runde = true;
                } else if (msg.paketArt == PaketArt::Snapshot) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(msg.daten.data(), msg.daten.size(), sn)) {
                        letzter = std::move(sn);
                        hatSnapshot = true;
                    }
                } else if (msg.paketArt == PaketArt::EreignisPaket) {
                    PaketEreignis ep;
                    if (entpackeEreignis(msg.daten.data(), msg.daten.size(), ep)) {
                        minigunSchuesseEmpfangen += zaehleArt(ep.ereignisse, EreignisArt::MinigunSchuss);
                        anzugAnEmpfangen += zaehleArt(ep.ereignisse, EreignisArt::AnzugAn);
                    }
                }
            }
        }
    };
    auto takt = [&](std::uint32_t tasten) {
        if (runde) {
            PaketClientEingabe ce;
            ce.seq = seq++;
            ce.eingabe.tasten = tasten;
            ce.eingabe.gier = PI;
            client.sende(packeClientEingabe(ce), false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        server.schritt();
        verarbeite();
    };

    for (int i = 0; i < 400 && !(runde && hatSnapshot); ++i) takt(0);
    REQUIRE(runde);
    REQUIRE(hatSnapshot);
    REQUIRE(platz >= 0);
    Spiel* sp = const_cast<Spiel*>(server.spiel());
    REQUIRE(sp != nullptr);
    sp->setzeUnverwundbar(true);
    sp->setzeGegnerStehen(true);
    sp->stoppeWellen();
    for (int i = 0; i < 10; ++i) takt(0);
    const Vec3 o0 = sp->zustandFuerSpieler(platz).spieler.ort;

    const int g = sp->setzeGegner(GegnerTyp::Soldat, o0 + Vec3{0.0f, 0.0f, -1.15f}, PI);
    REQUIRE(g >= 0);
    takt(TASTE_MESSER);
    for (int t = 0; t < static_cast<int>(w->messer.dauer * 60.0f) + 12; ++t) takt(0);
    for (int t = 0; t < 12; ++t) takt(0);
    REQUIRE((letzter.spieler.streakBereitMaske & 1u) != 0u);

    takt(TASTE_STREAK_1);
    for (int t = 0; t < 12; ++t) takt(0);
    CHECK(anzugAnEmpfangen == 1);
    REQUIRE(letzter.spieler.ksJuggernaut.anzugAktiv);
    CHECK(letzter.spieler.ksJuggernaut.munition == w->killstreaks.juggernaut.munition);
    CHECK(letzter.spieler.ksJuggernaut.panzerung == doctest::Approx(w->killstreaks.juggernaut.bonusPanzerung));
    for (int t = 0; t < sekunden(w->killstreaks.juggernaut.anlegeZeit) + 2; ++t) takt(0);

    bool feuerGesehen = false;
    for (int t = 0; t < sekunden(1.2f); ++t) {
        takt(TASTE_FEUERN);
        feuerGesehen = feuerGesehen || letzter.spieler.ksJuggernaut.feuert;
    }
    for (int t = 0; t < 12; ++t) takt(0);
    CHECK(feuerGesehen);
    CHECK(letzter.spieler.ksJuggernaut.munition < w->killstreaks.juggernaut.munition);
    CHECK(letzter.spieler.ksJuggernaut.munition > w->killstreaks.juggernaut.munition - 50);
    // Der Server schickt die Schüsse auch an den Schützen (der Client verwirft sie dort, weil er sie selbst vorhersagt).
    CHECK(minigunSchuesseEmpfangen == w->killstreaks.juggernaut.munition - letzter.spieler.ksJuggernaut.munition);

    client.trenne();
    server.stoppe();
}

TEST_CASE("KS Juggernaut: Client-Vorhersage – Anzug kommt mitten im Waffenwechsel, Minigun dreht trotzdem an") {
    const auto werte = ladeTestWerte();
    const JuggernautAnzugWerte& w = werte->killstreaks.juggernaut;
    Spiel client(offeneWellenKarteJugg(), werte, 8, loadoutMitAnzug());
    client.stoppeWellen();
    // Lokal läuft gerade ein Waffenwechsel, als der Snapshot den Anzug meldet.
    client.schrittClientVorhersage({TASTE_WAFFE_2, 0.0f, 0.0f});
    client.schrittClientVorhersage({0, 0.0f, 0.0f});
    REQUIRE(client.zustand().spieler.wechselAnteil > 0.0f);
    KsJuggernautSpieler vomServer;
    vomServer.anzugAktiv = true;
    vomServer.munition = w.munition;
    vomServer.panzerung = vomServer.panzerungMax = w.bonusPanzerung;
    int schuesse = 0;
    for (int t = 0; t < sekunden(w.anlegeZeit) + sekunden(w.anlaufZeit) + 30; ++t) {
        client.zustandVeraenderbar().spieler.ksJuggernaut = vomServer;
        client.schrittClientVorhersage({TASTE_FEUERN, 0.0f, 0.0f});
        schuesse += zaehleArt(client.ereignisse(), EreignisArt::MinigunSchuss);
    }
    CHECK(schuesse > 0);
    CHECK(client.zustand().spieler.wechselAnteil == doctest::Approx(0.0f));
    CHECK(client.zustand().spieler.ksJuggernaut.feuert);
}

TEST_CASE("KS Juggernaut: Napalm-Zielgeraet in der Hand – die Minigun dreht nicht an") {
    // Integration (nach dem Zusammenführen mit der Gruppe luftschlag): mit einem echten Napalm-Platz statt eines von
    // Hand gesetzten Bits (das räumt der Napalm-Code ohne Platz sofort wieder ab). Im Anzug wird das Zielgerät
    // gezogen; solange es in der Hand ist und beim Bestätigen per Linksklick dreht die Minigun nicht an.
    const auto werte = ladeTestWerte();
    const JuggernautAnzugWerte& j = werte->killstreaks.juggernaut;
    Loadout lo;
    lo.killstreaks = {KillstreakArt::JuggernautAnzug, KillstreakArt::Napalm, KillstreakArt::Uav};
    Spiel spiel(offeneWellenKarteJugg(), werte, 15, lo);
    spiel.setzeUnverwundbar(true);
    spiel.stoppeWellen();
    spiel.schritt({});
    legeAnzugAn(spiel);
    laufe(spiel, 0, sekunden(j.anlegeZeit) + 1);
    REQUIRE(spiel.zustand().spieler.ksJuggernaut.anzugAktiv);

    const Blick b = zieleAuf(spiel, Vec3{0.0f, 0.0f, 14.0f});
    auto takt = [&](std::uint32_t tasten) { spiel.schritt({tasten, b.gier, b.neigung}); };
    spiel.zustandVeraenderbar().spieler.streakBereitMaske |= 2u;
    takt(0);
    takt(TASTE_STREAK_2);
    takt(0);
    REQUIRE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);

    int schuesse = 0, anlauf = 0, anforderung = 0;
    auto zaehle = [&]() {
        schuesse += zaehleArt(spiel.ereignisse(), EreignisArt::MinigunSchuss);
        anlauf += zaehleArt(spiel.ereignisse(), EreignisArt::MinigunAnlauf);
        anforderung += zaehleArt(spiel.ereignisse(), EreignisArt::NapalmAnforderung);
    };
    // Zielen ohne Klick: Das Gerät bleibt in der Hand, die Minigun schweigt.
    for (int t = 0; t < 30; ++t) {
        takt(0);
        zaehle();
    }
    CHECK(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
    // Ein Linksklick bestätigt das Napalm; die Minigun dreht dabei nicht an (auch nicht kurz danach).
    takt(TASTE_FEUERN);
    zaehle();
    for (int t = 0; t < 10; ++t) {
        takt(0);
        zaehle();
    }
    CHECK(anforderung == 1);
    CHECK_FALSE(spiel.zustand().spieler.ksLuftschlag.napalmZielt);
    CHECK(schuesse == 0);
    CHECK(anlauf == 0);
    CHECK(spiel.zustand().spieler.ksJuggernaut.munition == j.munition);
    // Gegenprobe: Danach dreht sie mit gehaltenem Linksklick wieder an und schießt.
    int danach = 0;
    for (int t = 0; t < sekunden(j.anlaufZeit) + 30; ++t) {
        takt(TASTE_FEUERN);
        danach += zaehleArt(spiel.ereignisse(), EreignisArt::MinigunSchuss);
    }
    CHECK(danach > 0);
}

TEST_CASE("KS Juggernaut: im Anzug kein Sprinten (Server/Solo), danach geht Sprinten wieder und es faellt kein Puffer-Schuss") {
    Offline o(ladeTestWerte());
    const SpielerWerte& sw = o.werte->spieler;
    REQUIRE(sw.sprintTempo > sw.laufTempo * 1.1f);
    // Vorher: Gehen und Sprinten messen (mit der Loadout-Waffe in der Hand).
    laufe(o.spiel, TASTE_VOR, sekunden(1.5f));
    const float gehen = tempoFlach(o.spiel);
    laufe(o.spiel, TASTE_VOR | TASTE_SPRINTEN, sekunden(1.5f), PI); // zurück (die leere Karte ist nur 40 m groß)
    const float sprinten = tempoFlach(o.spiel);
    REQUIRE(sprinten > gehen * 1.1f);
    laufe(o.spiel, 0, sekunden(1.0f));

    legeAnzugAn(o.spiel);
    REQUIRE(o.anzug().anzugAktiv);
    // Im Anzug: Sprint-Taste wirkt nicht – Gehtempo × tempo_faktor, Waffe bleibt oben (sprintAnteil 0).
    for (int t = 0; t < sekunden(1.5f); ++t) {
        o.spiel.schritt({TASTE_VOR | TASTE_SPRINTEN, 0.0f, 0.0f});
        CHECK(o.spiel.zustand().spieler.sprintAnteil == doctest::Approx(0.0f));
    }
    CHECK(tempoFlach(o.spiel) == doctest::Approx(sw.laufTempo * o.j().tempoFaktor).epsilon(0.05));
    CHECK(tempoFlach(o.spiel) < gehen);
    // Auch während des Feuerns und mit gehaltener Sprint-Taste schießt die Minigun (kein Sprint, der sie senkt).
    int schuesse = 0;
    for (int t = 0; t < sekunden(o.j().anlaufZeit) + 20; ++t) {
        o.spiel.schritt({TASTE_VOR | TASTE_SPRINTEN | TASTE_FEUERN, PI, 0.0f});
        schuesse += zaehleArt(o.spiel.ereignisse(), EreignisArt::MinigunSchuss);
    }
    CHECK(schuesse > 0);

    // Anzug vorbei (Bonus-Panzerung weg): kein Schuss der Loadout-Waffe aus dem Sprint-Puffer, Sprinten geht wieder.
    o.spiel.schadeSpieler(o.j().bonusPanzerung / std::max(o.j().schadenFaktor, 0.01f) + 1.0f,
                          o.spiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 10.0f});
    REQUIRE_FALSE(o.anzug().anzugAktiv);
    int puffer = 0;
    for (int t = 0; t < sekunden(1.0f); ++t) {
        o.spiel.schritt({});
        puffer += zaehleArt(o.spiel.ereignisse(), EreignisArt::Schuss);
    }
    CHECK(puffer == 0);
    laufe(o.spiel, TASTE_VOR | TASTE_SPRINTEN, sekunden(1.5f));
    CHECK(tempoFlach(o.spiel) == doctest::Approx(sprinten).epsilon(0.03));
    CHECK(o.spiel.zustand().spieler.sprintAnteil > 0.5f);
}

TEST_CASE("KS Juggernaut: im Anzug kein Sprinten auch in der Client-Vorhersage, danach wieder frei") {
    const auto werte = ladeTestWerte();
    const JuggernautAnzugWerte& w = werte->killstreaks.juggernaut;
    const SpielerWerte& sw = werte->spieler;
    Spiel client(offeneWellenKarteJugg(), werte, 9, loadoutMitAnzug());
    client.stoppeWellen();
    for (int t = 0; t < sekunden(1.5f); ++t) client.schrittClientVorhersage({TASTE_VOR | TASTE_SPRINTEN, 0.0f, 0.0f});
    const float sprinten = tempoFlach(client);
    for (int t = 0; t < sekunden(1.0f); ++t) client.schrittClientVorhersage({});
    KsJuggernautSpieler vomServer;
    vomServer.anzugAktiv = true;
    vomServer.munition = w.munition;
    vomServer.panzerung = vomServer.panzerungMax = w.bonusPanzerung;
    for (int t = 0; t < sekunden(1.5f); ++t) {
        client.zustandVeraenderbar().spieler.ksJuggernaut = vomServer; // jeder Snapshot
        client.schrittClientVorhersage({TASTE_VOR | TASTE_SPRINTEN, 0.0f, 0.0f});
    }
    CHECK(tempoFlach(client) == doctest::Approx(sw.laufTempo * w.tempoFaktor).epsilon(0.05));
    CHECK(client.zustand().spieler.sprintAnteil == doctest::Approx(0.0f));
    // Snapshot: Anzug vorbei -> Sprinten geht lokal sofort wieder, kein Puffer-Schuss der Loadout-Waffe.
    int schuss = 0;
    for (int t = 0; t < sekunden(1.5f); ++t) {
        client.zustandVeraenderbar().spieler.ksJuggernaut = KsJuggernautSpieler{};
        client.schrittClientVorhersage({TASTE_VOR | TASTE_SPRINTEN, PI, 0.0f}); // zurück: Karte nur 40 m
        schuss += zaehleArt(client.ereignisse(), EreignisArt::Schuss);
    }
    CHECK(schuss == 0);
    CHECK(tempoFlach(client) == doctest::Approx(sprinten).epsilon(0.03));
    CHECK(sprinten > sw.laufTempo * 1.1f);
}

TEST_CASE("KS Juggernaut: Munition 300 passt in dasselbe Varint wie 250 (Snapshot gleich gross)") {
    PaketSnapshot a, b;
    a.spieler.ksJuggernaut.anzugAktiv = b.spieler.ksJuggernaut.anzugAktiv = true;
    a.spieler.ksJuggernaut.munition = 250;
    b.spieler.ksJuggernaut.munition = 300;
    const auto rohA = packeSnapshot(a);
    const auto rohB = packeSnapshot(b);
    CHECK(rohA.size() == rohB.size());
    PaketSnapshot r;
    REQUIRE(entpackeSnapshot(rohB.data(), rohB.size(), r));
    CHECK(r.spieler.ksJuggernaut.munition == 300);
}

TEST_CASE("KS Juggernaut: Client-Vorhersage meldet bei Munition 0 nur MinigunLeer, kein doppeltes MinigunAuslauf") {
    auto werte = ladeTestWerte();
    Spiel client(baueTestkarte(), werte, 71, Loadout{});
    auto& j = client.zustandVeraenderbar().spieler.ksJuggernaut;
    j.anzugAktiv = true;
    j.munition = 5;
    j.panzerung = 750.0f;
    j.panzerungMax = 750.0f;
    // Anlege-Zeit + Anlauf durchlaufen, Minigun dreht mit gehaltenem Abzug.
    for (int t = 0; t < sekunden(1.6f); ++t) client.schrittClientVorhersage({TASTE_FEUERN, 0.0f, 0.0f});
    // Server meldet Munition 0, Spieler hält Abzug weiter: nur MinigunLeer, kein MinigunAuslauf im selben Takt.
    client.zustandVeraenderbar().spieler.ksJuggernaut.munition = 0;
    client.schrittClientVorhersage({TASTE_FEUERN, 0.0f, 0.0f});
    int leer = 0, auslauf = 0;
    for (const Ereignis& ev : client.ereignisse()) {
        if (ev.art == EreignisArt::MinigunLeer) ++leer;
        if (ev.art == EreignisArt::MinigunAuslauf) ++auslauf;
    }
    CHECK(leer == 1);
    CHECK(auslauf == 0);
}
