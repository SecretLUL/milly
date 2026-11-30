// Tests für das Verhalten vieler Gegner an Engstellen (Ammar, 24.11.2026):
// Im Bürogebäude sollen sie beide Treppen benutzen, und viele Gegner auf einem
// Fleck dürfen sich nicht gegenseitig festsetzen.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/navigation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

struct Kasten {
    float x0, x1, z0, z1, y0, y1;
    bool drin(Vec3 p) const { return p.x >= x0 && p.x <= x1 && p.z >= z0 && p.z <= z1 && p.y >= y0 && p.y <= y1; }
};

// Die vier Treppen im Bürogebäude (core\map_industrial.cpp, buero()).
const Kasten EG_OST{-32.15f, -30.15f, -16.7f, -12.5f, 0.6f, 3.2f};
const Kasten EG_WEST{-53.85f, -51.85f, -22.6f, -18.4f, 0.6f, 3.2f};
const Kasten OG_WEST{-53.85f, -51.85f, -16.7f, -12.5f, 4.1f, 6.7f};
const Kasten OG_OST{-32.15f, -30.15f, -22.6f, -18.4f, 4.1f, 6.7f};

struct Ergebnis {
    int gegner = 0;
    int egOst = 0, egWest = 0, ogOst = 0, ogWest = 0;
    int angekommen = 0;         // auf der Höhe des Spielers angekommen
    float letzteAnkunft = 0.0f; // Sekunden, bis der letzte oben war (nur die Angekommenen)
    float mittlereAnkunft = 0.0f;
    float stauSekunden = 0.0f;  // Summe: so lange wollte ein Gegner laufen und kam nicht voran
    float laengsterStau = 0.0f; // der Gegner, der am längsten festhing
    int festgesetzt = 0;        // Gegner, die zusammen länger als 10 s festhingen
};

// Der Spieler steht unverwundbar an `spielerOrt`; `anzahl` Gegner stehen an den Start-Orten und erfahren durch einen
// Schuss, wo er ist. Gemessen wird, welche Treppen sie nehmen, wie lange sie brauchen und wie lange sie im Stau stehen
// (Stau: Der Gegner hat ein Laufziel, bewegt sich aber langsamer als 0,3 m/s).
Ergebnis laufSzene(Vec3 spielerOrt, const std::vector<Vec3>& startOrte, int anzahl, float dauer, bool ausgabe) {
    Spiel spiel(baueIndustriegelaende(), ladeTestWerte(), 11);
    spiel.stoppeWellen();
    spiel.setzeUnverwundbar(true);
    spiel.versetzeSpieler(spielerOrt, 0.0f);
    laufe(spiel, 0, 30);
    std::vector<int> gegner;
    for (int i = 0; i < anzahl; ++i) {
        const Vec3 basis = startOrte[static_cast<std::size_t>(i) % startOrte.size()];
        const int reihe = i / static_cast<int>(startOrte.size());
        const Vec3 ort = basis + Vec3{1.5f * static_cast<float>(reihe % 4), 0.0f, 1.5f * static_cast<float>(reihe / 4)};
        const GegnerTyp typ = i % 6 == 5 ? GegnerTyp::Gepanzerter : (i % 2 == 0 ? GegnerTyp::Stuermer : GegnerTyp::Soldat);
        const int g = spiel.setzeGegner(typ, ort, 0.0f);
        REQUIRE(g >= 0);
        gegner.push_back(g);
    }
    laufe(spiel, 0, 2);
    spiel.schritt({TASTE_FEUERN, 0.0f, -0.6f}); // ein Schuss in die Luft verrät den Spieler
    Ergebnis e;
    e.gegner = anzahl;
    struct Lauf {
        bool egOst = false, egWest = false, ogOst = false, ogWest = false;
        float ankunft = -1.0f;
        float stau = 0.0f;
        Vec3 vorher;
    };
    std::vector<Lauf> lauf(gegner.size());
    for (std::size_t i = 0; i < gegner.size(); ++i) lauf[i].vorher = spiel.zustand().soldaten[static_cast<std::size_t>(gegner[i])].figur.pos;
    const int takte = sekunden(dauer);
    for (int t = 0; t < takte; ++t) {
        spiel.schritt({});
        const float hoehe = spiel.zustand().spieler.ort.y;
        for (std::size_t i = 0; i < gegner.size(); ++i) {
            const Vec3 p = spiel.zustand().soldaten[static_cast<std::size_t>(gegner[i])].figur.pos;
            Lauf& l = lauf[i];
            l.egOst = l.egOst || EG_OST.drin(p);
            l.egWest = l.egWest || EG_WEST.drin(p);
            l.ogOst = l.ogOst || OG_OST.drin(p);
            l.ogWest = l.ogWest || OG_WEST.drin(p);
            if (l.ankunft < 0.0f && std::fabs(p.y - hoehe) < 0.4f) l.ankunft = static_cast<float>(t) / 60.0f;
            const bool langsam = std::hypot(p.x - l.vorher.x, p.z - l.vorher.z) * 60.0f < 0.3f;
            // Rund um den (hier unverwundbaren) Spieler stehen die Gegner dicht: Das ist Gefecht, kein Stau.
            const bool amSpieler = laenge(p - spiel.zustand().spieler.ort) < 9.0f;
            if (langsam && !amSpieler && spiel.gegnerUnterwegs(gegner[i])) l.stau += 1.0f / 60.0f;
            l.vorher = p;
        }
        if (ausgabe && t % 600 == 599) {
            int oben = 0;
            for (const Lauf& l : lauf) oben += l.ankunft >= 0.0f ? 1 : 0;
            std::printf("    nach %3d s: %d von %d oben\n", (t + 1) / 60, oben, anzahl);
        }
    }
    float summe = 0.0f;
    for (std::size_t i = 0; i < gegner.size(); ++i) {
        const Lauf& l = lauf[i];
        e.egOst += l.egOst;
        e.egWest += l.egWest;
        e.ogOst += l.ogOst;
        e.ogWest += l.ogWest;
        e.stauSekunden += l.stau;
        e.laengsterStau = std::max(e.laengsterStau, l.stau);
        e.festgesetzt += l.stau > 10.0f ? 1 : 0;
        if (l.ankunft >= 0.0f) {
            ++e.angekommen;
            summe += l.ankunft;
            e.letzteAnkunft = std::max(e.letzteAnkunft, l.ankunft);
        }
        if (ausgabe) {
            const SoldatZustand& g = spiel.zustand().soldaten[static_cast<std::size_t>(gegner[i])];
            std::printf("    Gegner %2d (%s): EG %s, OG %s, oben nach %5.1f s, Stau %5.1f s, Ort %6.1f %4.1f %6.1f%s%s\n",
                        static_cast<int>(i),
                        g.typ == GegnerTyp::Stuermer ? "Stuermer  " : (g.typ == GegnerTyp::Soldat ? "Soldat    " : "Gepanzert "),
                        l.egOst ? (l.egWest ? "beide" : "Ost  ") : (l.egWest ? "West " : "-    "),
                        l.ogOst ? (l.ogWest ? "beide" : "Ost  ") : (l.ogWest ? "West " : "-    "), l.ankunft, l.stau,
                        g.figur.pos.x, g.figur.pos.y, g.figur.pos.z, spiel.gegnerImKampf(gegner[i]) ? "" : "  NICHT im Kampf",
                        spiel.gegnerUnterwegs(gegner[i]) ? "  unterwegs" : "");
        }
    }
    e.mittlereAnkunft = e.angekommen > 0 ? summe / static_cast<float>(e.angekommen) : 0.0f;
    if (ausgabe) {
        std::printf("  => EG Ost %d / West %d, OG Ost %d / West %d, oben %d von %d (im Mittel nach %.1f s, letzter nach %.1f s), "
                    "Stau zusammen %.1f s, laengster %.1f s, festgesetzt %d\n",
                    e.egOst, e.egWest, e.ogOst, e.ogWest, e.angekommen, e.gegner, e.mittlereAnkunft, e.letzteAnkunft,
                    e.stauSekunden, e.laengsterStau, e.festgesetzt);
    }
    return e;
}

const std::vector<Vec3> HOF_OST{{-18.0f, 0.0f, -22.0f}, {-18.0f, 0.0f, -14.0f}};
const std::vector<Vec3> HOF_NORD{{-44.0f, 0.0f, -2.0f}, {-36.0f, 0.0f, -2.0f}};
const std::vector<Vec3> HOF_SUED{{-48.0f, 0.0f, -32.0f}, {-40.0f, 0.0f, -32.0f}};

} // namespace

// Ammar, 24.11.2026: „Die Gegner benutzen die zwei Treppen nicht im Bürogebäude, sondern immer nur eine. Wenn viele
// auf einem Fleck sind, klumpen die auch und kommen nicht voran.“ Vor der Korrektur nahmen in diesen beiden Fällen
// fast alle Gegner dieselbe Treppe, und mehrere hingen länger als 10 s fest.
TEST_CASE("Gedraenge: Im Buerogebaeude nehmen die Gegner beide Treppen, und niemand haengt fest") {
    SUBCASE("Spieler im 1. Stock (Ostseite), 16 Gegner kommen von Sueden") {
        const Ergebnis e = laufSzene({-36.0f, 3.5f, -20.0f}, HOF_SUED, 16, 45.0f, false);
        MESSAGE("EG Ost " << e.egOst << " / West " << e.egWest << ", oben " << e.angekommen << " von 16, laengster Stau "
                          << e.laengsterStau << " s");
        CHECK(e.egOst >= 4);
        CHECK(e.egWest >= 4);
        CHECK(e.angekommen >= 12);
        CHECK(e.festgesetzt == 0);
    }
    SUBCASE("Spieler auf dem Dach (Westseite), 16 Gegner kommen von Norden") {
        const Ergebnis e = laufSzene({-45.0f, 7.0f, -14.0f}, HOF_NORD, 16, 60.0f, false);
        MESSAGE("EG Ost " << e.egOst << " / West " << e.egWest << ", zum Dach Ost " << e.ogOst << " / West " << e.ogWest
                          << ", oben " << e.angekommen << " von 16, laengster Stau " << e.laengsterStau << " s");
        CHECK(e.egOst >= 4);
        CHECK(e.egWest >= 4);
        CHECK(e.ogOst >= 4);
        CHECK(e.ogWest >= 4);
        CHECK(e.angekommen >= 12);
        CHECK(e.festgesetzt == 0);
    }
}

TEST_CASE("Gedraenge: Die Laeufer werden gleichmaessig auf beide Treppen-Seiten verteilt") {
    const Karte karte = baueIndustriegelaende();
    REQUIRE(karte.aufgaenge.size() == 4); // die vier Treppen im Bürogebäude
    Navigation nav;
    REQUIRE(nav.baue(karte.bloecke, {}, nullptr, karte.aufgaenge));
    nav.entferneInseln(karte.spielerStart);
    // Auch mit markierten Treppen bleiben Dach und 1. Stock erreichbar.
    CHECK_FALSE(nav.weg(karte.spielerStart, industrie::AUF_DEM_DACH).empty());
    std::vector<int> laeufer;
    int seite[3] = {0, 0, 0};
    for (int i = 0; i < 10; ++i) {
        laeufer.push_back(nav.neuerLaeufer({-10.0f + static_cast<float>(i), 0.0f, 6.0f}, 3.0f));
        REQUIRE(laeufer.back() >= 0);
        ++seite[nav.gemiedeneSeite(laeufer.back())];
    }
    CHECK(seite[1] == 5);
    CHECK(seite[2] == 5);
    // Fallen drei von einer Seite aus, gleichen die nächsten drei das wieder aus.
    int entfernt = 0;
    for (int l : laeufer) {
        if (entfernt < 3 && nav.gemiedeneSeite(l) == 1) {
            nav.entferneLaeufer(l);
            ++entfernt;
        }
    }
    for (int i = 0; i < 3; ++i) {
        CHECK(nav.gemiedeneSeite(nav.neuerLaeufer({static_cast<float>(i), 0.0f, 8.0f}, 3.0f)) == 1);
    }
}

TEST_CASE("Gedraenge: Enge Stellen (Treppe, Tuer) werden erkannt, freie Flaechen und einzelne Waende nicht") {
    const Karte karte = baueIndustriegelaende();
    Navigation nav;
    REQUIRE(nav.baue(karte.bloecke, {}, nullptr, karte.aufgaenge));
    nav.entferneInseln(karte.spielerStart);
    auto engBei = [&nav](Vec3 ort) {
        const int l = nav.neuerLaeufer(ort, 3.0f);
        REQUIRE(l >= 0);
        // Der Läufer steht wirklich dort, wo er hingestellt wurde.
        const Vec3 da = nav.ort(l);
        REQUIRE(std::hypot(da.x - ort.x, da.z - ort.z) < 0.5f);
        REQUIRE(std::fabs(da.y - ort.y) < 0.5f);
        const bool eng = nav.istEng(l);
        nav.entferneLaeufer(l);
        return eng;
    };
    CHECK(engBei({-31.15f, 1.75f, -14.6f}));     // mitten auf der Ost-Treppe im Erdgeschoss
    CHECK(engBei({-52.85f, 5.25f, -14.6f}));     // mitten auf der West-Treppe zum Dach
    CHECK(engBei({-39.3f, 0.0f, -8.0f}));        // in der Nordtür des Bürogebäudes
    CHECK_FALSE(engBei({0.0f, 0.0f, 4.0f}));     // mitten im Hof
    CHECK_FALSE(engBei({-45.0f, 0.0f, -7.0f}));  // im Freien direkt an der Nordwand des Bürogebäudes
    CHECK_FALSE(engBei({-42.0f, 7.0f, -12.0f})); // auf dem offenen Dach
}

TEST_CASE("Gedraenge: Zwei langsame Laeufer, die von zwei Seiten zur selben Tuer wollen, kommen beide durch") {
    // Vor der Korrektur drängten sich Läufer mit bis zu 2 m/s gegenseitig weg. Zwei Gepanzerte (1,8 m/s) blieben
    // deshalb 1,5 m voreinander für immer stehen: Laufen und Wegdrängen hoben sich genau auf.
    std::vector<Block> bloecke = baueLeereKarte().bloecke;
    bloecke.push_back(wand({-10.35f, 1.5f, 20.0f}, {19.3f, 3.0f, 0.2f})); // Wand bei z = 20 mit einer 1,4 m breiten Tür
    bloecke.push_back(wand({10.35f, 1.5f, 20.0f}, {19.3f, 3.0f, 0.2f}));
    Navigation nav;
    REQUIRE(nav.baue(bloecke));
    const int a = nav.neuerLaeufer({-0.9f, 0.0f, 19.0f}, 1.8f);
    const int b = nav.neuerLaeufer({0.9f, 0.0f, 19.0f}, 1.8f);
    REQUIRE(a >= 0);
    REQUIRE(b >= 0);
    REQUIRE(nav.setzeZiel(a, {-2.0f, 0.0f, 26.0f}));
    REQUIRE(nav.setzeZiel(b, {2.0f, 0.0f, 26.0f}));
    for (int t = 0; t < 60 * 20; ++t) nav.schritt(1.0f / 60.0f);
    CHECK(nav.ort(a).z > 24.0f);
    CHECK(nav.ort(b).z > 24.0f);
}

TEST_CASE("Gedraenge: Mehrere Laeufer mit demselben Ziel gelten als angekommen, wenn es nicht weitergeht") {
    // Vor der Korrektur stellten sie sich im Kreis um den Punkt auf, keiner „kam an“, und die Gegner-KI wartete ewig.
    Navigation nav;
    REQUIRE(nav.baue(baueLeereKarte().bloecke));
    std::vector<int> laeufer;
    for (int i = 0; i < 8; ++i) {
        const float winkel = 2.0f * PI * static_cast<float>(i) / 8.0f;
        laeufer.push_back(nav.neuerLaeufer({8.0f * std::cos(winkel), 0.0f, -15.0f + 8.0f * std::sin(winkel)}, 3.0f));
        REQUIRE(laeufer.back() >= 0);
        REQUIRE(nav.setzeZiel(laeufer.back(), {0.0f, 0.0f, -15.0f}));
    }
    // Die Gegner-KI fragt alle ein bis zwei Sekunden nach: Jeder muss in dieser Zeit einmal „angekommen“ melden.
    std::vector<bool> angekommen(laeufer.size(), false);
    for (int t = 0; t < 60 * 12; ++t) {
        nav.schritt(1.0f / 60.0f);
        for (std::size_t k = 0; k < laeufer.size(); ++k) {
            if (t >= 60 * 6 && !nav.unterwegs(laeufer[k])) angekommen[k] = true;
        }
    }
    for (std::size_t k = 0; k < laeufer.size(); ++k) {
        CAPTURE(k);
        const Vec3 o = nav.ort(laeufer[k]);
        CHECK(std::hypot(o.x, o.z + 15.0f) < 3.0f); // alle stehen dicht am Ziel
        CHECK(angekommen[k]);
    }
}

TEST_CASE("Gedraenge: Ein Soldat im schmalen Gang schiesst weiter; allein bleibt er stehen, mit Hintermann rueckt er auf") {
    // Gang von 1,7 m Breite (Lauffläche 0,9 m): eine enge Stelle. Der Spieler steht davor im Nullpunkt.
    for (const bool mitHintermann : {false, true}) {
        CAPTURE(mitHintermann);
        Karte karte = baueLeereKarte();
        karte.wellen = true;
        karte.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
        karte.bloecke.push_back(wand({-1.0f, 1.5f, 9.0f}, {0.3f, 3.0f, 12.0f}));
        karte.bloecke.push_back(wand({1.0f, 1.5f, 9.0f}, {0.3f, 3.0f, 12.0f}));
        Spiel spiel(karte, ladeTestWerte(), 7);
        spiel.stoppeWellen();
        spiel.setzeUnverwundbar(true);
        const int soldat = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 7.5f}, PI);
        REQUIRE(soldat >= 0);
        if (mitHintermann) REQUIRE(spiel.setzeGegner(GegnerTyp::Stuermer, {0.0f, 0.0f, 10.5f}, PI) >= 0);
        int schuesse = 0;
        float naechster = 100.0f;
        for (int t = 0; t < sekunden(10.0f); ++t) {
            spiel.schritt({});
            schuesse += zaehle(spiel, EreignisArt::GegnerSchuss);
            naechster = std::min(naechster, spiel.zustand().soldaten[static_cast<std::size_t>(soldat)].figur.pos.z);
        }
        MESSAGE("Schuesse des Soldaten: " << schuesse << ", naechster Abstand: " << naechster << " m");
        CHECK(schuesse >= 6);
        if (mitHintermann) CHECK(naechster < 4.0f); // macht dem Stürmer hinter ihm Platz
        else CHECK(naechster > 4.5f);               // niemand will vorbei: Er bleibt stehen und schießt
    }
}

// Ausführliche Messung für die Fehlersuche und für Nachweise (neun Fälle, jeder 90 bis 120 s Spielzeit).
// Läuft nur auf Wunsch:
//   milly_tests.exe -tc="Gedraenge: Messung*" --no-skip            (alle Fälle)
//   milly_tests.exe -tc="Gedraenge: Messung*" --no-skip -sc="3:*"  (nur Fall 3)
TEST_CASE("Gedraenge: Messung im Buerogebaeude (nur Ausgabe)" * doctest::skip()) {
    const Vec3 dachWest{-45.0f, 7.0f, -14.0f};
    const Vec3 dachMitte{-42.0f, 7.0f, -15.0f};
    const Vec3 stockWest{-47.0f, 3.5f, -13.0f};
    const Vec3 stockOst{-36.0f, 3.5f, -20.0f};
    const Karte karte = baueIndustriegelaende();
    struct Fall {
        const char* name;
        Vec3 spieler;
        const std::vector<Vec3>* start;
        int anzahl;
        float dauer;
    };
    const Fall faelle[] = {
        {"0: Dach West, 24 Gegner von Osten", dachWest, &HOF_OST, 24, 90.0f},
        {"1: Dach West, 24 Gegner von Norden", dachWest, &HOF_NORD, 24, 90.0f},
        {"2: Dach West, 24 Gegner von Sueden", dachWest, &HOF_SUED, 24, 90.0f},
        {"3: 1. Stock West, 24 von Osten", stockWest, &HOF_OST, 24, 90.0f},
        {"4: 1. Stock West, 24 von Norden", stockWest, &HOF_NORD, 24, 90.0f},
        {"5: 1. Stock Ost, 24 von Sueden", stockOst, &HOF_SUED, 24, 90.0f},
        {"6: Dach Mitte, 24 von den vier Toren", dachMitte, &karte.eingaenge, 24, 120.0f},
        {"7: Dach Mitte, 12 von den vier Toren", dachMitte, &karte.eingaenge, 12, 120.0f},
        {"8: 1. Stock Ost, 24 von den vier Toren", stockOst, &karte.eingaenge, 24, 120.0f},
    };
    for (const Fall& f : faelle) {
        SUBCASE(f.name) {
            std::printf("%s\n", f.name);
            laufSzene(f.spieler, *f.start, f.anzahl, f.dauer, true);
        }
    }
}
