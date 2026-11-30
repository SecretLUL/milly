#include <doctest/doctest.h>

#include "helpers.h"

#include <algorithm>

using namespace milly;
using namespace testhilfe;

// Alle Tests rechnen mit den echten Werten aus dem Ordner `werte`. Sie pruefen
// deshalb Zusammenhaenge ("Sprint ist so schnell wie sprint_tempo") und keine
// festen Zahlen, damit sie nach dem Feintunen der Werte weiter gelten.

TEST_CASE("Bewegung: der Spieler steht ruhig auf dem Boden") {
    Spiel spiel(baueLeereKarte(), werteMitSoldaten(0), 1);
    laufe(spiel, 0, 120);
    const SpielerZustand& s = spiel.zustand().spieler;
    CHECK(s.amBoden);
    CHECK(s.ort.y == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));
    CHECK(std::fabs(s.ort.x) < 0.01f);
    CHECK(std::fabs(s.ort.z) < 0.01f);
    CHECK(s.augenhoehe == doctest::Approx(spiel.werte().spieler.augenhoeheStehend));
}

TEST_CASE("Bewegung: Laufen, Sprinten und Ducken erreichen das Tempo aus der Werte-Datei") {
    const auto werte = werteMitSoldaten(0);
    const SpielerWerte& w = werte->spieler;
    const float waffe = werte->sturmgewehr.laufTempoFaktor;

    Spiel laufen(baueLeereKarte(), werte, 1);
    laufe(laufen, TASTE_VOR, 120);
    CHECK(tempoFlach(laufen) == doctest::Approx(w.laufTempo * waffe).epsilon(0.02));
    CHECK(laufen.zustand().spieler.ort.z > 0.85f * 2.0f * w.laufTempo * waffe); // 2 Sekunden vorwaerts
    CHECK(laufen.zustand().spieler.ort.z <= 2.0f * w.laufTempo * waffe + 0.01f);
    CHECK(std::fabs(laufen.zustand().spieler.ort.x) < 0.02f);

    Spiel sprint(baueLeereKarte(), werte, 1);
    laufe(sprint, TASTE_VOR | TASTE_SPRINTEN, 120);
    CHECK(tempoFlach(sprint) == doctest::Approx(w.sprintTempo * waffe).epsilon(0.02));

    Spiel geduckt(baueLeereKarte(), werte, 1);
    laufe(geduckt, TASTE_VOR | TASTE_DUCKEN, 120);
    CHECK(tempoFlach(geduckt) == doctest::Approx(w.duckTempo * waffe).epsilon(0.02));
    CHECK(geduckt.zustand().spieler.augenhoehe == doctest::Approx(w.augenhoeheGeduckt));
    CHECK(geduckt.zustand().spieler.duckAnteil == doctest::Approx(1.0f));
}

TEST_CASE("Bewegung: Laufrichtung folgt dem Blick, schraeg ist nicht schneller") {
    const auto werte = werteMitSoldaten(0);
    const float tempo = werte->spieler.laufTempo * werte->sturmgewehr.laufTempoFaktor;

    Spiel links(baueLeereKarte(), werte, 1);
    laufe(links, TASTE_VOR, 120, PI / 2.0f); // um 90 Grad nach links gedreht: vorwaerts = +X
    CHECK(links.zustand().spieler.ort.x > 0.8f * 2.0f * tempo);
    CHECK(std::fabs(links.zustand().spieler.ort.z) < 0.05f);

    Spiel rechts(baueLeereKarte(), werte, 1);
    laufe(rechts, TASTE_RECHTS, 120); // Blick nach +Z: rechts = -X
    CHECK(rechts.zustand().spieler.ort.x < -0.8f * 2.0f * tempo);

    Spiel schraeg(baueLeereKarte(), werte, 1);
    laufe(schraeg, TASTE_VOR | TASTE_RECHTS, 120);
    CHECK(tempoFlach(schraeg) == doctest::Approx(tempo).epsilon(0.02));

    // Sprinten geht nur vorwaerts.
    Spiel rueckwaerts(baueLeereKarte(), werte, 1);
    laufe(rueckwaerts, TASTE_ZURUECK | TASTE_SPRINTEN, 120);
    CHECK(tempoFlach(rueckwaerts) == doctest::Approx(tempo).epsilon(0.02));
}

TEST_CASE("Bewegung: loslassen bremst bis zum Stillstand") {
    Spiel spiel(baueLeereKarte(), werteMitSoldaten(0), 1);
    laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, 90);
    laufe(spiel, 0, 60);
    CHECK(tempoFlach(spiel) < 0.01f);
}

TEST_CASE("Bewegung: Sprung erreicht die Hoehe aus der Werte-Datei, kein Doppelsprung") {
    const auto werte = werteMitSoldaten(0);
    const float ziel = werte->spieler.sprungHoehe;

    auto springe = [&](bool nochmalInDerLuft) {
        Spiel spiel(baueLeereKarte(), werte, 1);
        laufe(spiel, 0, 10);
        spiel.schritt({TASTE_SPRINGEN, 0.0f, 0.0f});
        CHECK(zaehle(spiel, EreignisArt::Sprung) == 1);
        float hoechste = 0.0f;
        int landungen = 0;
        for (int t = 0; t < 120; ++t) {
            std::uint32_t tasten = 0;
            if (nochmalInDerLuft && t >= 8 && t < 12) tasten = TASTE_SPRINGEN; // in der Luft erneut druecken
            spiel.schritt({tasten, 0.0f, 0.0f});
            hoechste = std::max(hoechste, spiel.zustand().spieler.ort.y);
            landungen += zaehle(spiel, EreignisArt::Landung);
        }
        CHECK(landungen == 1);
        CHECK(spiel.zustand().spieler.amBoden);
        CHECK(spiel.zustand().spieler.ort.y == doctest::Approx(0.0f).scale(1.0).epsilon(0.02));
        return hoechste;
    };

    const float einfach = springe(false);
    CHECK(einfach > 0.88f * ziel);
    CHECK(einfach < 1.03f * ziel);
    CHECK(springe(true) == doctest::Approx(einfach)); // zweiter Druck in der Luft bringt nichts
}

TEST_CASE("Bewegung: Rutschen startet aus dem Sprint, wird langsamer und endet") {
    const auto werte = werteMitSoldaten(0);
    const SpielerWerte& w = werte->spieler;
    Spiel spiel(baueLeereKarte(), werte, 1);

    laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, 60);
    REQUIRE(tempoFlach(spiel) >= w.rutschMindestTempo); // sonst passen die Werte nicht zusammen
    const float zStart = spiel.zustand().spieler.ort.z;

    spiel.schritt({TASTE_VOR | TASTE_SPRINTEN | TASTE_DUCKEN, 0.0f, 0.0f});
    CHECK(spiel.zustand().spieler.rutscht);
    CHECK(zaehle(spiel, EreignisArt::RutschenStart) == 1);
    CHECK(tempoFlach(spiel) >= 0.9f * w.rutschStartTempo);

    int takte = 0;
    float vorher = tempoFlach(spiel);
    while (spiel.zustand().spieler.rutscht && takte < 600) {
        spiel.schritt({TASTE_VOR | TASTE_DUCKEN, 0.0f, 0.0f});
        if (spiel.zustand().spieler.rutscht) {
            CHECK(tempoFlach(spiel) <= vorher + 0.001f); // wird nie schneller
            vorher = tempoFlach(spiel);
        }
        CHECK(zaehle(spiel, EreignisArt::RutschenStart) == 0);
        ++takte;
    }
    const float erwartet = (w.rutschStartTempo - w.rutschEndeTempo) / w.rutschReibung; // Sekunden
    CHECK(takte > sekunden(0.6f * erwartet));
    CHECK(takte < sekunden(1.4f * erwartet) + 3);
    CHECK(spiel.zustand().spieler.ort.z - zStart > 2.0f); // ein gutes Stueck gerutscht

    // Danach ist man geduckt (Taste noch gehalten) und kann nicht sofort wieder rutschen.
    laufe(spiel, TASTE_VOR | TASTE_DUCKEN, 30);
    CHECK_FALSE(spiel.zustand().spieler.rutscht);
    CHECK(spiel.zustand().spieler.duckAnteil == doctest::Approx(1.0f));
}

TEST_CASE("Bewegung: aus normalem Laufen wird nur geduckt, nicht gerutscht") {
    Spiel spiel(baueLeereKarte(), werteMitSoldaten(0), 1);
    laufe(spiel, TASTE_VOR, 60);
    laufe(spiel, TASTE_VOR | TASTE_DUCKEN, 30);
    CHECK_FALSE(spiel.zustand().spieler.rutscht);
    CHECK(spiel.zustand().spieler.duckAnteil == doctest::Approx(1.0f));
}

TEST_CASE("Bewegung: Sprung beendet das Rutschen und nimmt den Schwung mit") {
    const auto werte = werteMitSoldaten(0);
    Spiel spiel(baueLeereKarte(), werte, 1);
    laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, 60);
    laufe(spiel, TASTE_VOR | TASTE_SPRINTEN | TASTE_DUCKEN, 6);
    REQUIRE(spiel.zustand().spieler.rutscht);
    spiel.schritt({TASTE_VOR | TASTE_DUCKEN | TASTE_SPRINGEN, 0.0f, 0.0f});
    CHECK_FALSE(spiel.zustand().spieler.rutscht);
    CHECK_FALSE(spiel.zustand().spieler.amBoden);
    CHECK(tempoFlach(spiel) > werte->spieler.laufTempo); // schneller als normales Laufen
}

TEST_CASE("Bewegung: Waende halten auf") {
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, 2.0f, 5.0f}, {10.0f, 4.0f, 1.0f})); // Vorderseite bei z = 4,5
    const auto werte = werteMitSoldaten(0);
    Spiel spiel(karte, werte, 1);
    laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, 240);
    const float z = spiel.zustand().spieler.ort.z;
    CHECK(z < 4.5f - werte->spieler.radius + 0.03f);
    CHECK(z > 4.5f - werte->spieler.radius - 0.15f);
    CHECK(tempoFlach(spiel) < 0.3f);
}

TEST_CASE("Bewegung: Klettern ueber Kanten bis zur Hoechsthoehe") {
    const auto werte = werteMitSoldaten(0);
    const SpielerWerte& w = werte->spieler;

    // Fuehrt auf eine Mauer der angegebenen Hoehe zu, Sprungtaste gehalten.
    struct Ergebnis {
        bool geklettert = false;
        bool obenGestanden = false;
        int kletterEreignisse = 0;
    };
    auto versuche = [&](float hoehe) {
        Karte karte = baueLeereKarte();
        karte.bloecke.push_back(wand({0.0f, hoehe / 2.0f, 6.0f}, {8.0f, hoehe, 7.0f})); // Vorderseite z = 2,5
        Spiel spiel(karte, werte, 1);
        Ergebnis e;
        for (int t = 0; t < 110; ++t) {
            spiel.schritt({TASTE_VOR | TASTE_SPRINGEN, 0.0f, 0.0f});
            const SpielerZustand& s = spiel.zustand().spieler;
            e.geklettert = e.geklettert || s.klettert;
            e.kletterEreignisse += zaehle(spiel, EreignisArt::Klettern);
            if (s.amBoden && std::fabs(s.ort.y - hoehe) < 0.05f && s.ort.z > 2.5f) e.obenGestanden = true;
        }
        return e;
    };

    const float niedrig = 0.5f * (w.kletterMinHoehe + w.kletterMaxHoehe);
    const Ergebnis mitte = versuche(niedrig);
    CHECK(mitte.geklettert);
    CHECK(mitte.obenGestanden);
    CHECK(mitte.kletterEreignisse == 1);

    const Ergebnis fastMax = versuche(w.kletterMaxHoehe - 0.05f);
    CHECK(fastMax.geklettert);
    CHECK(fastMax.obenGestanden);

    const Ergebnis zuHoch = versuche(w.kletterMaxHoehe + w.sprungHoehe + 0.5f);
    CHECK_FALSE(zuHoch.geklettert);
    CHECK_FALSE(zuHoch.obenGestanden);
}

TEST_CASE("Bewegung: ohne Sprungtaste wird nicht geklettert") {
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, 0.75f, 6.0f}, {8.0f, 1.5f, 7.0f}));
    Spiel spiel(karte, werteMitSoldaten(0), 1);
    for (int t = 0; t < 120; ++t) {
        spiel.schritt({TASTE_VOR, 0.0f, 0.0f});
        CHECK_FALSE(spiel.zustand().spieler.klettert);
    }
    CHECK(spiel.zustand().spieler.ort.y < 0.05f);
}

TEST_CASE("Bewegung: niedriger Durchgang nur geduckt, darunter kein Aufstehen") {
    const auto werte = werteMitSoldaten(0);
    const SpielerWerte& w = werte->spieler;
    const float lichteHoehe = 0.5f * (w.hoeheGeduckt + w.hoeheStehend); // zwischen geduckt und stehend
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, lichteHoehe + 0.5f, 6.0f}, {8.0f, 1.0f, 4.0f})); // z 4..8

    Spiel stehend(karte, werte, 1);
    laufe(stehend, TASTE_VOR, 240);
    CHECK(stehend.zustand().spieler.ort.z < 4.0f); // kommt nicht durch

    Spiel geduckt(karte, werte, 1);
    // Bis unter den Balken ducken und laufen.
    int takte = 0;
    while (geduckt.zustand().spieler.ort.z < 6.0f && takte++ < 600) geduckt.schritt({TASTE_VOR | TASTE_DUCKEN, 0.0f, 0.0f});
    REQUIRE(geduckt.zustand().spieler.ort.z >= 6.0f);
    // Unter dem Balken alle Tasten loslassen: Aufstehen geht nicht.
    laufe(geduckt, 0, 45);
    CHECK(geduckt.zustand().spieler.duckAnteil == doctest::Approx(1.0f));
    CHECK(geduckt.zustand().spieler.augenhoehe == doctest::Approx(w.augenhoeheGeduckt));
    // Geduckt weiter hinaus, dann steht man von selbst wieder auf.
    takte = 0;
    while (geduckt.zustand().spieler.ort.z < 9.0f && takte++ < 600) geduckt.schritt({TASTE_VOR | TASTE_DUCKEN, 0.0f, 0.0f});
    laufe(geduckt, 0, 45);
    CHECK(geduckt.zustand().spieler.ort.z >= 9.0f);
    CHECK(geduckt.zustand().spieler.duckAnteil == doctest::Approx(0.0f));
    CHECK(geduckt.zustand().spieler.augenhoehe == doctest::Approx(w.augenhoeheStehend));
}

TEST_CASE("Bewegung: Treppen und Rampen der Testmap fuehren auf die Plattform") {
    const auto werte = werteMitSoldaten(0);

    Spiel rampe(baueTestkarte(), werte, 1);
    rampe.versetzeSpieler({11.0f, 0.0f, 0.0f}, 0.0f); // vor der Rampe, Blick nach +Z
    laufe(rampe, TASTE_VOR, 200);
    CHECK(rampe.zustand().spieler.ort.y == doctest::Approx(2.5f).epsilon(0.02));
    CHECK(rampe.zustand().spieler.ort.z > 10.0f);
    CHECK(rampe.zustand().spieler.amBoden);

    Spiel treppe(baueTestkarte(), werte, 1);
    treppe.versetzeSpieler({3.5f, 0.0f, 16.5f}, PI / 2.0f); // vor der Treppe, Blick nach +X
    laufe(treppe, TASTE_VOR, 200, PI / 2.0f);
    CHECK(treppe.zustand().spieler.ort.y == doctest::Approx(2.5f).epsilon(0.02));
    CHECK(treppe.zustand().spieler.ort.x > 9.0f);
    CHECK(treppe.zustand().spieler.amBoden);
}

TEST_CASE("Testmap: wer am Start stehen bleibt, wird nicht beschossen") {
    // Eine Minute ohne jede Eingabe, mit allen Soldaten und den echten Werten.
    Spiel spiel(baueTestkarte(), ladeTestWerte(), 1);
    int treffer = 0;
    for (int t = 0; t < 3600; ++t) {
        spiel.schritt({0u, 0.0f, 0.0f});
        treffer += zaehle(spiel, EreignisArt::SpielerSchaden);
    }
    CHECK(treffer == 0);
    CHECK_FALSE(spiel.zustand().spieler.tot);
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(spiel.werte().spieler.gesundheitMax));
}

TEST_CASE("Testmap: die gruenen Mauern lassen sich ueberklettern, die rote nicht") {
    const auto werte = werteMitSoldaten(0);
    // Mauern der Kletter-Strecke bei x = 13, dazu die Deckung am Start.
    struct Mauer {
        float x, z, hoehe;
        bool kletterbar;
    };
    const Mauer mauern[] = {{13.0f, -20.0f, 1.0f, true}, {13.0f, -15.5f, 1.5f, true}, {13.0f, -11.0f, 2.1f, true},
                            {0.0f, -22.0f, 2.0f, true},  {13.0f, -6.5f, 3.2f, false}};
    for (const Mauer& mauer : mauern) {
        CAPTURE(mauer.z);
        CAPTURE(mauer.hoehe);
        REQUIRE(mauer.hoehe <= werte->spieler.kletterMaxHoehe + (mauer.kletterbar ? 0.0f : 10.0f));
        Spiel spiel(baueTestkarte(), werte, 1);
        spiel.versetzeSpieler({mauer.x, 0.0f, mauer.z - 2.2f}, 0.0f); // 2 m davor, Blick nach +Z
        bool geklettert = false;
        for (int t = 0; t < 150; ++t) {
            spiel.schritt({TASTE_VOR | TASTE_SPRINGEN, 0.0f, 0.0f});
            geklettert = geklettert || spiel.zustand().spieler.klettert;
        }
        const float z = spiel.zustand().spieler.ort.z;
        if (mauer.kletterbar) {
            CHECK(geklettert);
            CHECK(z > mauer.z + 0.5f); // auf der anderen Seite angekommen
        } else {
            CHECK_FALSE(geklettert);
            CHECK(z < mauer.z - 0.25f); // steht noch davor
        }
    }
}

TEST_CASE("Testmap: der niedrige Durchgang geht nur geduckt oder rutschend") {
    const auto werte = werteMitSoldaten(0);
    const float mitteX = -12.0f, durchgangZ = -2.0f;

    Spiel stehend(baueTestkarte(), werte, 1);
    stehend.versetzeSpieler({mitteX, 0.0f, durchgangZ - 4.0f}, 0.0f);
    laufe(stehend, TASTE_VOR, 240);
    CHECK(stehend.zustand().spieler.ort.z < durchgangZ - 1.0f); // bleibt davor haengen

    Spiel geduckt(baueTestkarte(), werte, 1);
    geduckt.versetzeSpieler({mitteX, 0.0f, durchgangZ - 4.0f}, 0.0f);
    laufe(geduckt, TASTE_VOR | TASTE_DUCKEN, 300);
    CHECK(geduckt.zustand().spieler.ort.z > durchgangZ + 1.5f); // ist durch

    Spiel rutschend(baueTestkarte(), werte, 1);
    rutschend.versetzeSpieler({mitteX, 0.0f, durchgangZ - 9.0f}, 0.0f);
    laufe(rutschend, TASTE_VOR | TASTE_SPRINTEN, 45); // Anlauf
    bool gerutscht = false;
    for (int t = 0; t < 120; ++t) {
        rutschend.schritt({TASTE_VOR | TASTE_SPRINTEN | TASTE_DUCKEN, 0.0f, 0.0f});
        gerutscht = gerutscht || rutschend.zustand().spieler.rutscht;
    }
    CHECK(gerutscht);
    CHECK(rutschend.zustand().spieler.ort.z > durchgangZ + 1.5f);
}

TEST_CASE("Testmap: durch das Fenster kommt man ins Haus") {
    const auto werte = werteMitSoldaten(0);
    Spiel spiel(baueTestkarte(), werte, 1);
    // Das Fenster liegt in der Wand bei x = -12 (Bruestung 1 m hoch, Oeffnung 1,2 m).
    const float nachMinusX = -PI / 2.0f;
    spiel.versetzeSpieler({-9.5f, 0.0f, 15.0f}, nachMinusX);
    bool geklettert = false;
    for (int t = 0; t < 180; ++t) {
        spiel.schritt({TASTE_VOR | TASTE_SPRINGEN, nachMinusX, 0.0f});
        geklettert = geklettert || spiel.zustand().spieler.klettert;
    }
    CHECK(geklettert);
    CHECK(spiel.zustand().spieler.ort.x < -12.5f); // drinnen
    CHECK(spiel.zustand().spieler.ort.x > -22.0f); // und nicht durch die Rueckwand
    CHECK(spiel.zustand().spieler.ort.y == doctest::Approx(0.0f).scale(1.0).epsilon(0.05));
    // Drinnen ist Platz zum Stehen: Der Spieler richtet sich von selbst wieder auf.
    laufe(spiel, 0, 30, nachMinusX);
    CHECK(spiel.zustand().spieler.duckAnteil == doctest::Approx(0.0f));
}

TEST_CASE("Testmap: Startpunkt und Wege der Gegner sind frei von Hindernissen") {
    const Karte karte = baueTestkarte();
    CHECK(karte.patrouillen.size() >= 4);

    // Liegt ein Punkt (mit etwas Abstand) in einem ungedrehten Quader?
    auto blockiert = [&](Vec3 p) {
        for (const Block& b : karte.bloecke) {
            if (b.art == BlockArt::Boden || b.kippen != 0.0f || b.drehen != 0.0f) continue;
            const float rand = 0.3f;
            if (std::fabs(p.x - b.mitte.x) < 0.5f * b.groesse.x + rand &&
                std::fabs(p.z - b.mitte.z) < 0.5f * b.groesse.z + rand && p.y > b.mitte.y - 0.5f * b.groesse.y &&
                p.y < b.mitte.y + 0.5f * b.groesse.y) {
                return true;
            }
        }
        return false;
    };

    CHECK_FALSE(blockiert(karte.spielerStart + Vec3{0.0f, 0.9f, 0.0f}));
    for (const std::vector<Vec3>& weg : karte.patrouillen) {
        REQUIRE_FALSE(weg.empty());
        for (std::size_t i = 0; i < weg.size(); ++i) {
            const Vec3 von = weg[i];
            const Vec3 nach = weg[(i + 1) % weg.size()];
            const int schritte = std::max(1, static_cast<int>(laenge(nach - von) / 0.25f));
            for (int k = 0; k <= schritte; ++k) {
                const Vec3 p = mische(von, nach, static_cast<float>(k) / static_cast<float>(schritte));
                CAPTURE(p.x);
                CAPTURE(p.z);
                CHECK_FALSE(blockiert(p + Vec3{0.0f, 0.9f, 0.0f}));
            }
        }
    }

    // Auf der echten Map steht der Spieler am Start ruhig auf dem Boden.
    Spiel spiel(karte, werteMitSoldaten(0), 1);
    laufe(spiel, 0, 60);
    CHECK(spiel.zustand().spieler.amBoden);
    CHECK(laenge(spiel.zustand().spieler.ort - karte.spielerStart) < 0.02f);
}

TEST_CASE("Treppen-Fix: Alle 7 Industrie-Treppen fluessig hoch & runter (Gehen, Sprinten, Diagonal, Ducken) und Strahltreffer intakt") {
    const auto werte = werteMitSoldaten(0);
    const Karte industrie = baueIndustriegelaende();

    struct TreppeFall {
        const char* name;
        Vec3 start;
        float gier;
        float zielY;
    };
    const TreppeFall treppen[] = {
        {"Buero EG Ost", {-31.15f, 0.0f, -11.6f}, PI, 3.5f},
        {"Buero EG West", {-52.85f, 0.0f, -23.5f}, 0.0f, 3.5f},
        {"Buero OG Ost", {-31.15f, 3.5f, -23.5f}, 0.0f, 7.0f},
        {"Buero OG West", {-52.85f, 3.5f, -11.6f}, PI, 7.0f},
        {"Halle West", {-22.75f, 0.0f, -29.5f}, PI, 5.2f},
        {"Containerhof", {32.2f, 0.0f, -16.7f}, PI, 5.2f},
        {"Verladerampe", {-27.0f, 0.0f, 25.5f}, 0.0f, 1.2f},
    };

    for (const TreppeFall& f : treppen) {
        CAPTURE(f.name);
        // 1) Sprint hoch: erreicht Zielhöhe ohne Luft-Aussetzer (!amBoden) und ohne Rückfall.
        {
            Spiel s(industrie, werte, 1);
            s.stoppeWellen();
            s.versetzeSpieler(f.start, f.gier);
            laufe(s, 0, 5, f.gier);
            int luftTakte = 0;
            float maxY = f.start.y;
            float maxAbfall = 0.0f;
            for (int t = 0; t < 240; ++t) {
                s.schritt({TASTE_VOR | TASTE_SPRINTEN, f.gier, 0.0f});
                const float y = s.zustand().spieler.ort.y;
                if (y > f.start.y + 0.15f && y < f.zielY - 0.05f && !s.zustand().spieler.amBoden) ++luftTakte;
                if (y < maxY - 0.02f) maxAbfall = std::max(maxAbfall, maxY - y);
                maxY = std::max(maxY, y);
                if (y >= f.zielY - 0.03f && t > 20) break;
            }
            CHECK(s.zustand().spieler.ort.y == doctest::Approx(f.zielY).epsilon(0.06));
            CHECK(luftTakte == 0);
            CHECK(maxAbfall < 0.08f);
            CHECK(s.zustand().spieler.amBoden);

            // Und direkt sprintend wieder hinunter -> Bodenkontakt bleibt stabil!
            const float runterGier = f.gier + PI;
            int luftRunter = 0;
            for (int t = 0; t < 240; ++t) {
                s.schritt({TASTE_VOR | TASTE_SPRINTEN, runterGier, 0.0f});
                const float y = s.zustand().spieler.ort.y;
                if (y > f.start.y + 0.15f && y < f.zielY - 0.15f && !s.zustand().spieler.amBoden) ++luftRunter;
                if (y <= f.start.y + 0.05f && t > 20) break;
            }
            CHECK(s.zustand().spieler.ort.y == doctest::Approx(f.start.y).epsilon(0.06));
            CHECK(luftRunter == 0);
        }

        // 2) Gehen & Ducken hoch: ebenfalls flüssig bis zur Zielhöhe.
        for (std::uint32_t modus : {static_cast<std::uint32_t>(TASTE_VOR), static_cast<std::uint32_t>(TASTE_VOR | TASTE_DUCKEN)}) {
            Spiel s(industrie, werte, 1);
            s.stoppeWellen();
            s.versetzeSpieler(f.start, f.gier);
            laufe(s, 0, 5, f.gier);
            for (int t = 0; t < 360; ++t) {
                s.schritt({modus, f.gier, 0.0f});
                if (s.zustand().spieler.ort.y >= f.zielY - 0.03f) break;
            }
            CHECK(s.zustand().spieler.ort.y == doctest::Approx(f.zielY).epsilon(0.06));
            CHECK(s.zustand().spieler.amBoden);
        }
    }

    // 3) Diagonaler Aufstieg an einer Seitenwand entlang (Büro EG Ost, leicht schräg Richtung Wand): klemmt nicht!
    {
        Spiel s(industrie, werte, 1);
        s.stoppeWellen();
        s.versetzeSpieler({-31.15f, 0.0f, -11.6f}, PI + 0.25f);
        laufe(s, 0, 5, PI + 0.25f);
        for (int t = 0; t < 280; ++t) {
            s.schritt({TASTE_VOR | TASTE_SPRINTEN, PI + 0.25f, 0.0f});
            if (s.zustand().spieler.ort.y >= 3.45f) break;
        }
        CHECK(s.zustand().spieler.ort.y == doctest::Approx(3.5f).epsilon(0.06));
    }

    // 4) Kugeln / Sicht-Strahlen treffen weiterhin exakt die echten Treppenstufen (TREPPE_STUFE)!
    {
        Spiel s(industrie, werte, 1);
        const StrahlTreffer treffer = s.physik().strahl({-31.15f, 4.0f, -14.6f}, {0.0f, -1.0f, 0.0f}, 6.0f);
        CHECK(treffer.getroffen);
        CHECK(treffer.ort.y > 0.5f);
        CHECK(treffer.ort.y < 3.4f);
    }
}
