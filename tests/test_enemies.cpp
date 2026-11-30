#include <doctest/doctest.h>

#include "helpers.h"
#include "core/bot.h"
#include "core/world.h"

#include <algorithm>

using namespace milly;
using namespace testhilfe;

namespace {

template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(int soldaten, Aenderung aenderung) {
    Werte werte = *ladeTestWerte();
    werte.soldat.anzahl = soldaten;
    aenderung(werte);
    return std::make_shared<const Werte>(werte);
}

// Leere Flaeche mit einem Soldaten, der an einem Ort steht.
// Der Spieler startet im Nullpunkt und schaut nach +Z; der Soldat schaut zum Spieler.
Karte karteMitSoldat(Vec3 ort) {
    Karte karte = baueLeereKarte();
    karte.patrouillen = {{ort}};
    return karte;
}

// Geht ins Visier, zielt auf einen Punkt und gibt genau einen Schuss ab.
void schiesseAuf(Spiel& spiel, Vec3 punkt) {
    const Blick blick = zieleAuf(spiel, punkt);
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.werte().sturmgewehr.zielzeit) + 2, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
}

const Vec3 BRUST{0.0f, 1.25f, 0.0f};
const Vec3 KOPF{0.0f, 1.66f, 0.0f};
const Vec3 OBERSCHENKEL{0.095f, 0.65f, 0.0f};

} // namespace

TEST_CASE("Gegner: Koerpertreffer zieht den Schaden aus der Werte-Datei ab") {
    const auto werte = werteMit(1, [](Werte& w) {
        w.sturmgewehr.schaden = 20.0f; // ein Treffer toetet nicht
        w.sturmgewehr.koerperFaktor = 1.0f;
        w.sturmgewehr.reichweiteVoll = 50.0f;
        w.soldat.gesundheit = 100.0f;
    });
    Spiel spiel(karteMitSoldat({0.0f, 0.0f, 10.0f}), werte, 1);
    schiesseAuf(spiel, Vec3{0.0f, 0.0f, 10.0f} + BRUST);

    CHECK(spiel.zustand().soldaten[0].gesundheit == doctest::Approx(80.0f));
    CHECK(spiel.zustand().soldaten[0].lebt);
    CHECK(zaehle(spiel, EreignisArt::TrefferKoerper) == 1);
    CHECK(zaehle(spiel, EreignisArt::Kill) == 0);
    CHECK(spiel.zustand().anzeige.trefferMarke > 0.5f);      // Hitmarker erscheint
    CHECK_FALSE(spiel.zustand().anzeige.trefferMarkeKill);
    CHECK(spiel.zustand().soldaten[0].figur.zucken > 0.5f);  // der Gegner zuckt sichtbar
}

TEST_CASE("Gegner: Trefferzonen Kopf, Koerper und Arme/Beine zaehlen unterschiedlich") {
    const auto werte = werteMit(1, [](Werte& w) {
        w.sturmgewehr.schaden = 10.0f;
        w.sturmgewehr.kopfFaktor = 3.0f;
        w.sturmgewehr.koerperFaktor = 1.0f;
        w.sturmgewehr.gliederFaktor = 0.5f;
        w.sturmgewehr.reichweiteVoll = 50.0f;
        w.soldat.gesundheit = 100.0f;
    });
    const Vec3 ort{0.0f, 0.0f, 10.0f};

    Spiel kopf(karteMitSoldat(ort), werte, 1);
    schiesseAuf(kopf, ort + KOPF);
    CHECK(kopf.zustand().soldaten[0].gesundheit == doctest::Approx(70.0f));
    CHECK(zaehle(kopf, EreignisArt::TrefferKopf) == 1);
    CHECK(kopf.zustand().anzeige.trefferMarkeKopf);

    Spiel brust(karteMitSoldat(ort), werte, 1);
    schiesseAuf(brust, ort + BRUST);
    CHECK(brust.zustand().soldaten[0].gesundheit == doctest::Approx(90.0f));

    Spiel bein(karteMitSoldat(ort), werte, 1);
    schiesseAuf(bein, ort + OBERSCHENKEL);
    CHECK(bein.zustand().soldaten[0].gesundheit == doctest::Approx(95.0f));
    CHECK(zaehle(bein, EreignisArt::TrefferKoerper) == 1);
}

TEST_CASE("Gegner: auf grosse Entfernung faellt der Schaden ab") {
    const auto werte = werteMit(1, [](Werte& w) {
        w.sturmgewehr.schaden = 20.0f;
        w.sturmgewehr.koerperFaktor = 1.0f;
        w.sturmgewehr.reichweiteVoll = 10.0f;
        w.sturmgewehr.reichweiteMin = 20.0f;
        w.sturmgewehr.schadenMinFaktor = 0.5f;
        w.soldat.gesundheit = 100.0f;
        w.soldat.sichtweite = 1.0f; // der Soldat soll hier nicht zurueckschiessen
    });

    Spiel nah(karteMitSoldat({0.0f, 0.0f, 8.0f}), werte, 1);
    schiesseAuf(nah, Vec3{0.0f, 0.0f, 8.0f} + BRUST);
    CHECK(nah.zustand().soldaten[0].gesundheit == doctest::Approx(80.0f)); // voller Schaden

    Spiel mitte(karteMitSoldat({0.0f, 0.0f, 15.0f}), werte, 1);
    schiesseAuf(mitte, Vec3{0.0f, 0.0f, 15.0f} + BRUST);
    CHECK(mitte.zustand().soldaten[0].gesundheit == doctest::Approx(85.0f).epsilon(0.01)); // 75 %

    Spiel fern(karteMitSoldat({0.0f, 0.0f, 35.0f}), werte, 1);
    schiesseAuf(fern, Vec3{0.0f, 0.0f, 35.0f} + BRUST);
    CHECK(fern.zustand().soldaten[0].gesundheit == doctest::Approx(90.0f)); // Mindestschaden 50 %
}

TEST_CASE("Gegner: Kopfschuss-Kill gibt XP, Kill-Meldung und der Koerper faellt um") {
    const auto werte = werteMit(1, [](Werte& w) {
        w.sturmgewehr.schaden = 40.0f;
        w.sturmgewehr.kopfFaktor = 3.0f; // 120 Schaden: ein Kopfschuss toetet
        w.sturmgewehr.reichweiteVoll = 50.0f;
        w.soldat.gesundheit = 100.0f;
        w.soldat.wiederkehrNach = 6.0f;
        // Ein voller Gegner, ein Treffer: Das gibt seit dem 30.11.2026 zusätzlich die Medaille „Ein-Schuss-Wunder“.
        // Hier geht es nur um Kill- und Kopfschuss-XP, deshalb sind alle Medaillen-XP 0 (kein drittes Popup).
        w.medaillen = MedaillenWerte{};
    });
    const SoldatWerte& g = werte->soldat;
    const Vec3 ort{0.0f, 0.0f, 10.0f};
    Spiel spiel(karteMitSoldat(ort), werte, 1);
    schiesseAuf(spiel, ort + KOPF);
    CHECK(spiel.zustand().anzeige.medaillen[static_cast<std::size_t>(Medaille::EinSchussWunder)] == 1);

    const SoldatZustand& soldat = spiel.zustand().soldaten[0];
    const AnzeigeZustand& anzeige = spiel.zustand().anzeige;
    CHECK_FALSE(soldat.lebt);
    CHECK(soldat.leiche);
    CHECK(spiel.lebendeSoldaten() == 0);
    CHECK(zaehle(spiel, EreignisArt::TrefferKopf) == 1); // eigener Ton fuer Headshots
    CHECK(zaehle(spiel, EreignisArt::Kill) == 1);        // eigener Ton fuer den Kill
    CHECK(anzeige.kills == 1);
    CHECK(anzeige.kopfschuesse == 1);
    CHECK(anzeige.xpGesamt == g.xpKill + g.xpKopfschuss);
    REQUIRE(anzeige.xp.size() == 2); // zwei Popups: Kill und Kopfschuss
    CHECK(anzeige.xp[0].art == XpArt::Kill);
    CHECK(anzeige.xp[0].punkte == g.xpKill);
    CHECK(anzeige.xp[1].art == XpArt::Kopfschuss);
    CHECK(anzeige.xp[1].punkte == g.xpKopfschuss);
    CHECK(anzeige.trefferMarkeKill); // der grosse rote Hitmarker

    // Zwei Sekunden spaeter liegt der Koerper am Boden: flach, ueber dem Boden, nicht weggeflogen.
    laufe(spiel, 0, sekunden(2.0f));
    float hoechstes = -1.0e9f, tiefstes = 1.0e9f, weitestes = 0.0f;
    for (const Mat4& teil : spiel.zustand().soldaten[0].teile) {
        const Vec3 p = ortVon(teil);
        CHECK(std::isfinite(p.x + p.y + p.z));
        hoechstes = std::max(hoechstes, p.y);
        tiefstes = std::min(tiefstes, p.y);
        weitestes = std::max(weitestes, laenge(Vec3{p.x - ort.x, 0.0f, p.z - ort.z}));
    }
    CHECK(hoechstes < 0.8f);  // nichts steht mehr aufrecht (Kopf war bei 1,65 m)
    CHECK(tiefstes > -0.15f); // nichts ist durch den Boden gefallen
    CHECK(weitestes < 4.0f);  // nichts ist weggeflogen

    // Die XP-Popups verschwinden wieder, die Summe bleibt.
    CHECK(spiel.zustand().anzeige.xp.empty());
    CHECK(spiel.zustand().anzeige.xpGesamt == g.xpKill + g.xpKopfschuss);

    // Nach der Wartezeit erscheint der Soldat neu, mit voller Gesundheit.
    laufe(spiel, 0, sekunden(g.wiederkehrNach - 2.0f) + 5);
    CHECK(spiel.zustand().soldaten[0].lebt);
    CHECK_FALSE(spiel.zustand().soldaten[0].leiche);
    CHECK(spiel.zustand().soldaten[0].gesundheit == doctest::Approx(g.gesundheit));
    CHECK(spiel.lebendeSoldaten() == 1);
}

TEST_CASE("Gegner: eine Wand schuetzt den Gegner und den Spieler") {
    const auto werte = werteMit(1, [](Werte&) {});
    Karte karte = karteMitSoldat({0.0f, 0.0f, 10.0f});
    karte.bloecke.push_back(wand({0.0f, 2.0f, 5.0f}, {8.0f, 4.0f, 0.5f}));
    Spiel spiel(karte, werte, 1);

    schiesseAuf(spiel, Vec3{0.0f, 0.0f, 10.0f} + BRUST);
    CHECK(spiel.zustand().soldaten[0].gesundheit == doctest::Approx(werte->soldat.gesundheit));
    CHECK(zaehle(spiel, EreignisArt::Einschlag) == 1);
    CHECK(zaehle(spiel, EreignisArt::TrefferKoerper) == 0);
    CHECK(spiel.zustand().anzeige.trefferMarke == 0.0f);

    // Der Soldat sieht den Spieler nicht und schiesst nicht.
    int schuesse = 0;
    for (int t = 0; t < sekunden(6.0f); ++t) {
        spiel.schritt({0u, 0.0f, 0.0f});
        schuesse += zaehle(spiel, EreignisArt::GegnerSchuss);
    }
    CHECK(schuesse == 0);
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(werte->spieler.gesundheitMax));
}

TEST_CASE("Gegner: er sieht den Spieler, wartet die Reaktionszeit ab und schiesst in Feuerstoessen") {
    const auto werte = werteMit(1, [](Werte& w) {
        w.soldat.schaden = 0.01f; // der Spieler soll den Test ueberleben
        w.soldat.reaktionszeit = 0.5f;
        w.soldat.feuerstoss = 3;
        w.soldat.feuerstossPause = 1.0f;
    });
    Spiel spiel(karteMitSoldat({0.0f, 0.0f, 12.0f}), werte, 3);

    int ersterSchuss = -1, schuesse = 0, treffer = 0;
    const int dauer = sekunden(20.0f);
    for (int t = 0; t < dauer; ++t) {
        spiel.schritt({0u, 0.0f, 0.0f});
        const int neu = zaehle(spiel, EreignisArt::GegnerSchuss);
        if (neu > 0 && ersterSchuss < 0) ersterSchuss = t;
        schuesse += neu;
        treffer += zaehle(spiel, EreignisArt::SpielerSchaden);
    }
    REQUIRE(ersterSchuss >= 0);
    CHECK(ersterSchuss >= sekunden(0.5f) - 1); // nicht schneller als die Reaktionszeit
    CHECK(ersterSchuss <= sekunden(0.5f) + 20);

    // Feuerstoesse mit Pausen: deutlich weniger Schuesse als bei Dauerfeuer.
    const float dauerfeuer = 20.0f * werte->soldat.feuerrate / 60.0f;
    CHECK(schuesse >= 20);
    CHECK(static_cast<float>(schuesse) < 0.5f * dauerfeuer);

    // Fairness: Er trifft, aber laengst nicht jeder Schuss sitzt.
    const float quote = static_cast<float>(treffer) / static_cast<float>(schuesse);
    CHECK(treffer > 0);
    CHECK(quote == doctest::Approx(werte->soldat.trefferNah).epsilon(0.5)); // grob die Chance fuer nahe Ziele
    CHECK(quote < 0.95f);

    // Die Anzeige zeigt, woher der Schaden kommt (Soldat steht bei +Z, also Gier 0).
    Spiel nochmal(karteMitSoldat({0.0f, 0.0f, 12.0f}), werte, 3);
    for (int t = 0; t < dauer && nochmal.zustand().anzeige.schaden.empty(); ++t) nochmal.schritt({0u, 0.0f, 0.0f});
    REQUIRE_FALSE(nochmal.zustand().anzeige.schaden.empty());
    CHECK(std::fabs(nochmal.zustand().anzeige.schaden[0].gier) < 0.05f);
    CHECK(nochmal.zustand().anzeige.schadenBlitz > 0.5f);
}

TEST_CASE("Gegner: auf grosse Entfernung trifft er seltener") {
    const auto werte = werteMit(1, [](Werte& w) {
        w.soldat.schaden = 0.01f;
        w.soldat.trefferNah = 0.6f;
        w.soldat.trefferFern = 0.1f;
        w.soldat.sichtweite = 100.0f;
    });
    auto quote = [&](float entfernung) {
        Karte karte = karteMitSoldat({0.0f, 0.0f, -35.0f + entfernung});
        karte.spielerStart = {0.0f, 0.0f, -35.0f};
        Spiel spiel(karte, werte, 5);
        int schuesse = 0, treffer = 0;
        for (int t = 0; t < sekunden(60.0f); ++t) {
            spiel.schritt({0u, 0.0f, 0.0f});
            schuesse += zaehle(spiel, EreignisArt::GegnerSchuss);
            treffer += zaehle(spiel, EreignisArt::SpielerSchaden);
        }
        REQUIRE(schuesse > 60);
        return static_cast<float>(treffer) / static_cast<float>(schuesse);
    };
    const float nah = quote(10.0f), fern = quote(55.0f);
    CHECK(nah == doctest::Approx(0.6f).epsilon(0.3));
    CHECK(fern == doctest::Approx(0.1f).epsilon(0.9));
    CHECK(fern < 0.5f * nah);
}

TEST_CASE("Gegner: von hinten bemerkt er den Spieler erst nach einem Treffer") {
    const auto werte = werteMit(1, [](Werte& w) {
        w.sturmgewehr.schaden = 5.0f; // der Treffer toetet nicht
        w.soldat.schaden = 0.01f;
    });
    // Der Soldat steht im Nullpunkt und schaut zum Startpunkt (nach -Z).
    Karte karte = karteMitSoldat({0.0f, 0.0f, 0.0f});
    karte.spielerStart = {0.0f, 0.0f, -20.0f};
    Spiel spiel(karte, werte, 1);
    spiel.versetzeSpieler({0.0f, 0.0f, 20.0f}, PI); // jetzt steht der Spieler 20 m hinter ihm

    int schuesse = 0;
    for (int t = 0; t < sekunden(5.0f); ++t) {
        spiel.schritt({0u, PI, 0.0f});
        schuesse += zaehle(spiel, EreignisArt::GegnerSchuss);
    }
    CHECK(schuesse == 0); // er hat nichts bemerkt
    const float blickVorher = spiel.zustand().soldaten[0].figur.richtung;

    // Ein Treffer in den Ruecken alarmiert ihn: Er dreht sich um und schiesst zurueck.
    const Blick blick = zieleAuf(spiel, BRUST);
    laufe(spiel, TASTE_ZIELEN, sekunden(werte->sturmgewehr.zielzeit) + 2, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    REQUIRE(zaehle(spiel, EreignisArt::TrefferKoerper) == 1);
    for (int t = 0; t < sekunden(5.0f); ++t) {
        spiel.schritt({0u, PI, 0.0f});
        schuesse += zaehle(spiel, EreignisArt::GegnerSchuss);
    }
    CHECK(schuesse > 0);
    CHECK(std::fabs(winkelUnterschied(blickVorher, spiel.zustand().soldaten[0].figur.richtung)) > 2.5f);
}

TEST_CASE("Gegner: laeuft seinen festen Weg hin und zurueck") {
    const auto werte = werteMit(1, [](Werte& w) { w.soldat.laufTempo = 2.0f; });
    Karte karte = baueLeereKarte();
    karte.spielerStart = {0.0f, 0.0f, -38.0f};
    karte.bloecke.push_back(wand({0.0f, 2.0f, -20.0f}, {80.0f, 4.0f, 1.0f})); // Sichtschutz zum Spieler
    karte.patrouillen = {{{-5.0f, 0.0f, 10.0f}, {5.0f, 0.0f, 10.0f}}};
    Spiel spiel(karte, werte, 1);

    // 10 m bei 2 m/s = 5 s. Kurz danach steht er am zweiten Punkt und wartet.
    laufe(spiel, 0, sekunden(5.6f));
    CHECK(spiel.zustand().soldaten[0].figur.pos.x == doctest::Approx(5.0f).epsilon(0.02));
    CHECK(spiel.zustand().soldaten[0].figur.laufPhase > 5.0f); // die Beine haben sich bewegt
    CHECK(spiel.zustand().soldaten[0].figur.schrittWeite < 0.5f); // jetzt steht er

    // Spaetestens nach 3 s Pause und weiteren 5 s Weg ist er wieder am Anfang.
    laufe(spiel, 0, sekunden(3.0f + 5.2f));
    CHECK(spiel.zustand().soldaten[0].figur.pos.x == doctest::Approx(-5.0f).epsilon(0.02));
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(werte->spieler.gesundheitMax));
}

TEST_CASE("Spieler: Gesundheit regeneriert sich erst nach der Wartezeit") {
    const auto werte = werteMit(0, [](Werte& w) {
        w.spieler.gesundheitMax = 100.0f;
        w.spieler.regenerationVerzoegerung = 4.0f;
        w.spieler.regenerationProSekunde = 25.0f;
    });
    Spiel spiel(baueLeereKarte(), werte, 1);
    spiel.schadeSpieler(60.0f, {0.0f, 0.0f, 5.0f});
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(40.0f));
    CHECK(zaehle(spiel, EreignisArt::SpielerSchaden) == 1);

    laufe(spiel, 0, sekunden(3.8f));
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(40.0f)); // noch keine Heilung

    laufe(spiel, 0, sekunden(1.2f)); // 1 s nach Beginn der Heilung: etwa +25
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(65.0f).epsilon(0.05));

    // Ein neuer Treffer setzt die Wartezeit zurueck.
    spiel.schadeSpieler(10.0f, {0.0f, 0.0f, 5.0f});
    const float danach = spiel.zustand().spieler.gesundheit;
    laufe(spiel, 0, sekunden(2.0f));
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(danach));

    laufe(spiel, 0, sekunden(10.0f));
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(100.0f)); // nie ueber das Maximum
}

TEST_CASE("Spieler: Tod, kurze Pause, Neustart am Startpunkt") {
    const auto werte = werteMit(0, [](Werte& w) { w.spieler.neustartNachTod = 3.0f; });
    const Karte karte = baueLeereKarte();
    Spiel spiel(karte, werte, 1);
    laufe(spiel, TASTE_VOR | TASTE_FEUERN, 60); // weglaufen und Munition verbrauchen
    REQUIRE(spiel.zustand().waffe.munition < werte->sturmgewehr.magazin);

    spiel.schadeSpieler(500.0f, {0.0f, 0.0f, 50.0f});
    CHECK(spiel.zustand().spieler.tot);
    CHECK(spiel.zustand().spieler.gesundheit == 0.0f);
    CHECK(zaehle(spiel, EreignisArt::SpielerTod) == 1);
    CHECK(spiel.zustand().spieler.neustartRest == doctest::Approx(3.0f));

    laufe(spiel, 0, sekunden(2.8f));
    CHECK(spiel.zustand().spieler.tot); // noch in der Pause

    int neustarts = 0;
    for (int t = 0; t < sekunden(0.4f); ++t) {
        spiel.schritt({0u, 0.0f, 0.0f});
        neustarts += zaehle(spiel, EreignisArt::Neustart);
    }
    CHECK(neustarts == 1);
    CHECK_FALSE(spiel.zustand().spieler.tot);
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(werte->spieler.gesundheitMax));
    CHECK(laenge(spiel.zustand().spieler.ort - karte.spielerStart) < 0.05f);
    CHECK(spiel.zustand().waffe.munition == werte->sturmgewehr.magazin);
}

TEST_CASE("Spiel: dieselbe Aufnahme zweimal abgespielt ergibt exakt denselben Zustand") {
    const auto werte = ladeTestWerte();
    const Aufnahme aufnahme = erzeugeTestAufnahme(2026, 2400, "spiel"); // 40 Sekunden Bot

    auto spieleAb = [&](const Aufnahme& a, std::uint64_t saat, WeltZustand* ende = nullptr) {
        Welt welt(Szene::Spiel, saat, werte);
        for (std::size_t t = 0; t < a.takte.size(); ++t) welt.schritt(a.fuerTakt(t));
        if (ende) *ende = welt.zustand();
        return welt.pruefsumme();
    };

    WeltZustand ende;
    const std::uint64_t erster = spieleAb(aufnahme, 1, &ende);
    CHECK(spieleAb(aufnahme, 1) == erster);

    // Der Bot hat wirklich gespielt: gelaufen und geschossen.
    CHECK(ende.spiel.waffe.schussNummer > 30);
    CHECK(laenge(ende.spiel.spieler.ort - baueTestkarte().spielerStart) > 3.0f);

    // Gegenproben: andere Eingaben oder andere Saat ergeben einen anderen Zustand.
    CHECK(spieleAb(erzeugeTestAufnahme(2027, 2400, "spiel"), 1) != erster);
    CHECK(spieleAb(aufnahme, 2) != erster);
}

TEST_CASE("Spiel: der Kampf-Bot erzielt Kills, und sein Lauf ist exakt wiederholbar") {
    // Feste Kampfwerte, damit der Test nicht vom Feintunen der Werte-Dateien abhaengt.
    Werte w = *ladeTestWerte();
    w.sturmgewehr.schaden = 34.0f;
    w.soldat.gesundheit = 100.0f;
    w.soldat.schaden = 6.0f;
    w.soldat.wiederkehrNach = 4.0f;
    const auto werte = std::make_shared<const Werte>(w);

    const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 7, 3600); // 60 Sekunden
    CHECK(aufnahme == erzeugeKampfAufnahme(werte, 7, 3600));        // gleiche Saat, gleiche Aufnahme
    CHECK_FALSE(aufnahme == erzeugeKampfAufnahme(werte, 8, 3600));

    struct Ergebnis {
        std::uint64_t pruefsumme = 0;
        int kills = 0, schuesse = 0, treffer = 0, schadenErlitten = 0, groessteZahlLeichen = 0;
    };
    auto spieleAb = [&]() {
        Welt welt(Szene::Spiel, aufnahme.saat, werte);
        Ergebnis e;
        for (std::size_t t = 0; t < aufnahme.takte.size(); ++t) {
            welt.schritt(aufnahme.fuerTakt(t));
            int leichen = 0;
            for (const SoldatZustand& soldat : welt.zustand().spiel.soldaten) leichen += soldat.leiche ? 1 : 0;
            e.groessteZahlLeichen = std::max(e.groessteZahlLeichen, leichen);
            for (const Ereignis& ereignis : welt.ereignisse()) {
                if (ereignis.art == EreignisArt::TrefferKoerper || ereignis.art == EreignisArt::TrefferKopf) ++e.treffer;
                if (ereignis.art == EreignisArt::SpielerSchaden) ++e.schadenErlitten;
            }
        }
        e.pruefsumme = welt.pruefsumme();
        e.kills = welt.zustand().spiel.anzeige.kills;
        e.schuesse = welt.zustand().spiel.waffe.schussNummer;
        return e;
    };

    const Ergebnis erster = spieleAb();
    CHECK(erster.schuesse > 50);
    CHECK(erster.treffer > 10);
    CHECK(erster.kills >= 2);                // es gab Kills ...
    CHECK(erster.groessteZahlLeichen >= 1);  // ... und umgefallene Koerper
    CHECK(erster.schadenErlitten > 0);       // die Gegner haben zurueckgeschossen

    // Zweiter Lauf: bis auf die letzte Zahl gleich, auch die Physik der umgefallenen Koerper.
    const Ergebnis zweiter = spieleAb();
    CHECK(zweiter.pruefsumme == erster.pruefsumme);
    CHECK(zweiter.kills == erster.kills);
    CHECK(zweiter.treffer == erster.treffer);
}

TEST_CASE("Spiel: Soldaten stehen nie aufeinander, auch nicht nach dem Neuerscheinen") {
    Werte w = *ladeTestWerte();
    w.sturmgewehr.schaden = 60.0f; // viele Kills, damit oft jemand neu erscheint
    w.soldat.anzahl = 6;           // so viele Wege hat die Testmap
    w.soldat.wiederkehrNach = 2.0f;
    w.soldat.schaden = 1.0f;
    const auto werte = std::make_shared<const Werte>(w);
    const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 3, 5400); // 90 Sekunden

    Welt welt(Szene::Spiel, aufnahme.saat, werte);
    float kleinsterAbstand = 1.0e9f;
    for (std::size_t t = 0; t < aufnahme.takte.size(); ++t) {
        welt.schritt(aufnahme.fuerTakt(t));
        const std::vector<SoldatZustand>& soldaten = welt.zustand().spiel.soldaten;
        for (std::size_t a = 0; a < soldaten.size(); ++a) {
            for (std::size_t b = a + 1; b < soldaten.size(); ++b) {
                if (!soldaten[a].lebt || !soldaten[b].lebt) continue;
                kleinsterAbstand = std::min(kleinsterAbstand, laenge(soldaten[a].figur.pos - soldaten[b].figur.pos));
            }
        }
    }
    CHECK(welt.zustand().spiel.anzeige.kills >= 5); // es sind wirklich viele neu erschienen
    CHECK(kleinsterAbstand > 0.8f);
}

TEST_CASE("Spiel: Zwischenstand bei t = 1 ist exakt der neue Takt") {
    const auto werte = ladeTestWerte();
    Welt welt(Szene::Spiel, 1, werte);
    const Aufnahme aufnahme = erzeugeTestAufnahme(4, 300, "spiel");
    WeltZustand vorher;
    for (std::size_t t = 0; t < aufnahme.takte.size(); ++t) {
        vorher = welt.zustand();
        welt.schritt(aufnahme.fuerTakt(t));
    }
    const WeltZustand jetzt = welt.zustand();
    const WeltZustand ende = mische(vorher, jetzt, 1.0f);
    CHECK(ende.spiel.spieler.ort.x == jetzt.spiel.spieler.ort.x);
    CHECK(ende.spiel.spieler.ort.z == jetzt.spiel.spieler.ort.z);
    CHECK(ende.spiel.spieler.rueckstossNeigung == jetzt.spiel.spieler.rueckstossNeigung);
    CHECK(ende.spiel.ansicht.wippPhase == jetzt.spiel.ansicht.wippPhase);

    const WeltZustand halb = mische(vorher, jetzt, 0.5f);
    CHECK(halb.spiel.spieler.ort.z ==
          doctest::Approx(0.5f * (vorher.spiel.spieler.ort.z + jetzt.spiel.spieler.ort.z)));
}
