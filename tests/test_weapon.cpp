#include <doctest/doctest.h>

#include "helpers.h"

#include <algorithm>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

// Werte des Projekts mit einzelnen Aenderungen fuer einen Test.
template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(Aenderung aenderung) {
    Werte werte = *ladeTestWerte();
    werte.soldat.anzahl = 0;
    aenderung(werte);
    return std::make_shared<const Werte>(werte);
}

// Laesst das Spiel laufen und sammelt die Zeitpunkte aller Schuesse (in Sekunden).
std::vector<double> schussZeiten(Spiel& spiel, std::uint32_t tasten, int takte, int ersterTakt = 0) {
    std::vector<double> zeiten;
    for (int t = 0; t < takte; ++t) {
        spiel.schritt({tasten, 0.0f, 0.0f});
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::Schuss) zeiten.push_back((ersterTakt + t) * TAKT_DAUER + e.verzoegerung);
        }
    }
    return zeiten;
}

} // namespace

TEST_CASE("Waffe: Feuerrate aus der Werte-Datei, gleichmaessig trotz festem Takt") {
    const auto werte = werteMit([](Werte& w) { w.sturmgewehr.magazin = 1000; });
    const double abstand = 60.0 / werte->sturmgewehr.feuerrate;
    Spiel spiel(baueLeereKarte(), werte, 1);

    const std::vector<double> zeiten = schussZeiten(spiel, TASTE_FEUERN, 180); // 3 Sekunden Dauerfeuer
    const double erwartet = 3.0 / abstand;
    CHECK(static_cast<double>(zeiten.size()) >= erwartet - 1.0);
    CHECK(static_cast<double>(zeiten.size()) <= erwartet + 1.0);
    CHECK(spiel.zustand().waffe.munition == 1000 - static_cast<int>(zeiten.size()));

    // Der Abstand zwischen zwei Schuessen stimmt auf Bruchteile eines Takts genau.
    REQUIRE(zeiten.size() > 5);
    CHECK(zeiten.front() == doctest::Approx(0.0)); // der erste Schuss faellt sofort
    for (std::size_t i = 1; i < zeiten.size(); ++i) {
        CHECK(zeiten[i] - zeiten[i - 1] == doctest::Approx(abstand).epsilon(0.001));
    }
}

TEST_CASE("Waffe: ein kurzer Klick ergibt genau einen Schuss") {
    Spiel spiel(baueLeereKarte(), werteMit([](Werte&) {}), 1);
    const int vorher = spiel.zustand().waffe.munition;
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(spiel, 0, 30);
    CHECK(spiel.zustand().waffe.munition == vorher - 1);
    CHECK(spiel.zustand().waffe.schussNummer == 1);
}

TEST_CASE("Waffe: Magazin leer schiessen, dann wird von selbst nachgeladen") {
    const auto werte = werteMit([](Werte&) {});
    const WaffenWerte& w = werte->sturmgewehr;
    Spiel spiel(baueLeereKarte(), werte, 1);

    const float leerNach = static_cast<float>(w.magazin) * 60.0f / w.feuerrate;
    const std::vector<double> zeiten = schussZeiten(spiel, TASTE_FEUERN, sekunden(leerNach + 0.2f));
    CHECK(static_cast<int>(zeiten.size()) == w.magazin); // genau ein Magazin, kein Schuss mehr
    CHECK(spiel.zustand().waffe.munition == 0);

    // Feuertaste weiter gehalten: es wird nachgeladen (aus leer mit Chambern, M5a), waehrenddessen faellt kein Schuss.
    const float dauer = w.nachladezeit + w.nachladenLeer;
    const std::vector<double> waehrend = schussZeiten(spiel, TASTE_FEUERN, sekunden(dauer - 0.1f));
    CHECK(waehrend.empty());
    CHECK(spiel.zustand().waffe.laedtNach);
    CHECK(spiel.zustand().waffe.nachladeAnteil > 0.5f);

    laufe(spiel, 0, sekunden(0.6f));
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);
    CHECK(spiel.zustand().waffe.munition == w.magazin); // aus leer: genau ein Magazin, keine Patrone extra
}

TEST_CASE("Waffe: Nachladen per Taste dauert so lange wie in der Werte-Datei") {
    const auto werte = werteMit([](Werte&) {});
    const WaffenWerte& w = werte->sturmgewehr;
    Spiel spiel(baueLeereKarte(), werte, 1);

    // Ein Schuss, dann nachladen. Im Lauf steckt noch eine Patrone: Sie zaehlt mit (M5a: 30 + 1).
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(spiel, 0, 20);
    REQUIRE(spiel.zustand().waffe.munition == w.magazin - 1);
    spiel.schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
    CHECK(spiel.zustand().waffe.laedtNach);
    CHECK(zaehle(spiel, EreignisArt::NachladenStart) == 1);

    int takte = 1, fertigEreignisse = 0;
    while (spiel.zustand().waffe.laedtNach && takte < 2000) {
        spiel.schritt({0u, 0.0f, 0.0f});
        fertigEreignisse += zaehle(spiel, EreignisArt::NachladenEnde);
        ++takte;
    }
    CHECK(takte == doctest::Approx(w.nachladezeit * TAKTE_PRO_SEKUNDE).epsilon(0.03));
    CHECK(fertigEreignisse == 1);
    CHECK(spiel.zustand().waffe.munition == w.magazin + 1);

    // Mit Magazin und Patrone im Lauf ist die Waffe voll: Nachladen tut nichts.
    laufe(spiel, 0, 5);
    spiel.schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
    CHECK_FALSE(spiel.zustand().waffe.laedtNach);
}

TEST_CASE("Chambern (M5a): aus leer dauert das Nachladen laenger, mit Patrone im Lauf nicht") {
    const auto werte = werteMit([](Werte& w) {
        w.sturmgewehr.magazin = 4;
        w.sturmgewehr.nachladenLeer = 0.5f;
    });
    const WaffenWerte& w = werte->sturmgewehr;
    auto dauer = [&](int schuesse) {
        Spiel spiel(baueLeereKarte(), werte, 1);
        for (int i = 0; i < schuesse; ++i) {
            spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
            laufe(spiel, 0, 12);
        }
        if (!spiel.zustand().waffe.laedtNach) spiel.schritt({TASTE_NACHLADEN, 0.0f, 0.0f});
        REQUIRE(spiel.zustand().waffe.laedtNach);
        const bool leer = spiel.zustand().waffe.munition == 0;
        CHECK((spiel.zustand().waffe.chambernAnteil > 0.0f) == leer);
        int takte = 0;
        while (spiel.zustand().waffe.laedtNach && takte < 2000) {
            spiel.schritt({0u, 0.0f, 0.0f});
            ++takte;
        }
        return std::pair<int, int>{takte, spiel.zustand().waffe.munition};
    };
    const auto [mitPatrone, munitionMit] = dauer(1);
    const auto [ausLeer, munitionLeer] = dauer(4); // leer geschossen: laedt von selbst nach
    CHECK(mitPatrone == doctest::Approx(w.nachladezeit * TAKTE_PRO_SEKUNDE).epsilon(0.03));
    CHECK(ausLeer + 15 >= sekunden(w.nachladezeit + w.nachladenLeer) - 2); // das Spiel wartet 0,25 s vor dem Nachladen
    CHECK(ausLeer <= sekunden(w.nachladezeit + w.nachladenLeer) + 2);
    CHECK(munitionMit == w.magazin + 1);
    CHECK(munitionLeer == w.magazin);
}

TEST_CASE("Waffe: Rueckstoss folgt dem Muster, ist bei jedem Lauf gleich und erholt sich") {
    const auto werte = werteMit([](Werte& w) { w.sturmgewehr.magazin = 100; });
    const WaffenWerte& w = werte->sturmgewehr;
    const float abstand = 60.0f / w.feuerrate;
    const int schuesse = 8;

    auto feuere = [&](std::uint32_t zusatz) {
        Spiel spiel(baueLeereKarte(), werte, 1);
        laufe(spiel, zusatz, sekunden(w.zielzeit) + 3); // ggf. erst ins Visier gehen
        while (spiel.zustand().waffe.schussNummer < schuesse) spiel.schritt({TASTE_FEUERN | zusatz, 0.0f, 0.0f});
        spiel.schritt({zusatz, 0.0f, 0.0f});
        return spiel.zustand().spieler;
    };

    // Erwartet: Summe der Musterwerte der ersten 8 Schuesse.
    float hoch = 0.0f, seite = 0.0f;
    for (int i = 0; i < schuesse; ++i) {
        const RueckstossSchritt& m = w.rueckstossMuster[static_cast<std::size_t>(i) % w.rueckstossMuster.size()];
        hoch += gradZuBogen(w.rueckstossHoch * m.hoch);
        seite += gradZuBogen(w.rueckstossSeite * m.seite);
    }
    REQUIRE(static_cast<int>(w.rueckstossMuster.size()) >= schuesse);
    (void)abstand;

    const SpielerZustand huefte = feuere(0);
    CHECK(huefte.rueckstossNeigung > 0.6f * hoch); // die Waffe steigt
    CHECK(huefte.rueckstossNeigung <= hoch + 0.0001f);
    if (std::fabs(seite) > 0.002f) {
        // "seite" plus = nach rechts = Gier wird kleiner.
        CHECK((huefte.rueckstossGier < 0.0f) == (seite > 0.0f));
    }

    // Gleicher Ablauf, gleicher Rueckstoss (festes, lernbares Muster).
    const SpielerZustand nochmal = feuere(0);
    CHECK(nochmal.rueckstossNeigung == huefte.rueckstossNeigung);
    CHECK(nochmal.rueckstossGier == huefte.rueckstossGier);

    // Im Visier wirkt der Faktor aus der Werte-Datei.
    const SpielerZustand visier = feuere(TASTE_ZIELEN);
    CHECK(visier.rueckstossNeigung == doctest::Approx(huefte.rueckstossNeigung * w.rueckstossZielFaktor).epsilon(0.03));

    // Nach dem Feuern kehrt die Waffe zur Mitte zurueck.
    Spiel spiel(baueLeereKarte(), werte, 1);
    while (spiel.zustand().waffe.schussNummer < schuesse) spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
    laufe(spiel, 0, sekunden(8.0f / w.rueckstossErholung + 0.5f));
    CHECK(std::fabs(spiel.zustand().spieler.rueckstossNeigung) < 0.02f * hoch + 0.0005f);
    CHECK(std::fabs(spiel.zustand().spieler.rueckstossGier) < 0.001f);
}

TEST_CASE("Waffe: die Kugel fliegt dorthin, wohin der Rueckstoss die Waffe gehoben hat") {
    // Ohne Streuung auf eine Wand in 20 m feuern: Jeder Einschlag liegt hoeher als der davor.
    const auto werte = werteMit([](Werte& w) {
        w.sturmgewehr.streuungHuefte = 0.0f;
        w.sturmgewehr.streuungBewegung = 0.0f;
        w.sturmgewehr.rueckstossSeite = 0.0f;
        w.sturmgewehr.rueckstossHoch = 0.5f;
        w.sturmgewehr.rueckstossMuster = {{0.0f, 1.0f}};
    });
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, 10.0f, 20.5f}, {40.0f, 20.0f, 1.0f})); // Vorderseite z = 20
    Spiel spiel(karte, werte, 1);

    std::vector<float> hoehen;
    int einschlaege = 0;
    while (spiel.zustand().waffe.schussNummer < 6) {
        const int vorher = spiel.zustand().waffe.schussNummer;
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        einschlaege += zaehle(spiel, EreignisArt::Einschlag);
        if (spiel.zustand().waffe.schussNummer > vorher) {
            REQUIRE_FALSE(spiel.zustand().spuren.empty());
            const Leuchtspur& spur = spiel.zustand().spuren.back();
            CHECK(spur.vomSpieler);
            CHECK(spur.nach.z == doctest::Approx(20.0f).epsilon(0.001));
            hoehen.push_back(spur.nach.y);
        }
    }
    CHECK(einschlaege == 6);
    REQUIRE(hoehen.size() == 6);
    CHECK(hoehen[0] == doctest::Approx(werte->spieler.augenhoeheStehend).epsilon(0.001)); // erster Schuss: geradeaus
    for (std::size_t i = 1; i < hoehen.size(); ++i) CHECK(hoehen[i] > hoehen[i - 1]);
}

TEST_CASE("Waffe: Streuung aus der Huefte, im Visier, in Bewegung und in der Luft") {
    const auto werte = werteMit([](Werte&) {});
    const WaffenWerte& w = werte->sturmgewehr;

    Spiel spiel(baueLeereKarte(), werte, 1);
    laufe(spiel, 0, 5);
    CHECK(spiel.zustand().waffe.streuungGrad == doctest::Approx(w.streuungHuefte));

    laufe(spiel, TASTE_ZIELEN, sekunden(w.zielzeit) + 2);
    CHECK(spiel.zustand().spieler.zielAnteil == doctest::Approx(1.0f));
    CHECK(spiel.zustand().waffe.streuungGrad == doctest::Approx(w.streuungZiel));

    laufe(spiel, 0, sekunden(w.zielzeit) + 2);
    CHECK(spiel.zustand().spieler.zielAnteil == doctest::Approx(0.0f));

    laufe(spiel, TASTE_VOR, 60);
    CHECK(spiel.zustand().waffe.streuungGrad == doctest::Approx(w.streuungHuefte + w.streuungBewegung * w.laufTempoFaktor).epsilon(0.03));

    laufe(spiel, 0, 60);
    spiel.schritt({TASTE_SPRINGEN, 0.0f, 0.0f});
    laufe(spiel, 0, 5);
    REQUIRE_FALSE(spiel.zustand().spieler.amBoden);
    CHECK(spiel.zustand().waffe.streuungGrad == doctest::Approx(w.streuungHuefte + w.streuungLuft).epsilon(0.03));
}

TEST_CASE("Waffe: alle Schuesse bleiben innerhalb des Streukegels") {
    const auto werte = werteMit([](Werte& w) {
        w.sturmgewehr.rueckstossHoch = 0.0f; // nur die Streuung messen
        w.sturmgewehr.rueckstossSeite = 0.0f;
        w.sturmgewehr.streuungHuefte = 2.0f;
    });
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, 10.0f, 20.5f}, {40.0f, 20.0f, 1.0f}));
    Spiel spiel(karte, werte, 7);

    const float auge = werte->spieler.augenhoeheStehend;
    const float erlaubt = 20.0f * std::tan(gradZuBogen(2.0f)) * 1.02f;
    float groesste = 0.0f;
    int schuesse = 0;
    while (schuesse < 25) {
        const int vorher = spiel.zustand().waffe.schussNummer;
        spiel.schritt({TASTE_FEUERN, 0.0f, 0.0f});
        if (spiel.zustand().waffe.schussNummer == vorher) continue;
        ++schuesse;
        const Vec3 p = spiel.zustand().spuren.back().nach;
        const float abweichung = std::sqrt(p.x * p.x + (p.y - auge) * (p.y - auge));
        CHECK(abweichung <= erlaubt);
        groesste = std::max(groesste, abweichung);
    }
    CHECK(groesste > 0.3f * erlaubt); // es streut wirklich
}

TEST_CASE("Waffe: Zielen dauert die Zielzeit und bremst das Laufen") {
    const auto werte = werteMit([](Werte&) {});
    const WaffenWerte& w = werte->sturmgewehr;
    Spiel spiel(baueLeereKarte(), werte, 1);

    int takte = 0;
    while (spiel.zustand().spieler.zielAnteil < 1.0f && takte < 600) {
        spiel.schritt({TASTE_ZIELEN, 0.0f, 0.0f});
        ++takte;
    }
    CHECK(takte >= sekunden(w.zielzeit) - 1);
    CHECK(takte <= sekunden(w.zielzeit) + 1);

    laufe(spiel, TASTE_ZIELEN | TASTE_VOR | TASTE_SPRINTEN, 90); // Sprinten geht beim Zielen nicht
    CHECK(spiel.zustand().spieler.zielAnteil == doctest::Approx(1.0f));
    CHECK(tempoFlach(spiel) ==
          doctest::Approx(werte->spieler.laufTempo * w.laufTempoFaktor * werte->spieler.zielTempoFaktor).epsilon(0.02));
}

TEST_CASE("Waffe: aus dem Sprint faellt der erste Schuss erst nach der Wartezeit") {
    const auto werte = werteMit([](Werte& w) { w.sturmgewehr.sprintZuSchuss = 0.25f; });
    Spiel spiel(baueLeereKarte(), werte, 1);
    laufe(spiel, TASTE_VOR | TASTE_SPRINTEN, 90);
    REQUIRE(spiel.zustand().spieler.sprintAnteil == doctest::Approx(1.0f));
    REQUIRE(spiel.zustand().waffe.schussNummer == 0);

    int takte = 0;
    while (spiel.zustand().waffe.schussNummer == 0 && takte < 600) {
        spiel.schritt({TASTE_VOR | TASTE_SPRINTEN | TASTE_FEUERN, 0.0f, 0.0f});
        ++takte;
    }
    CHECK(takte >= sekunden(0.25f));
    CHECK(takte <= sekunden(0.25f) + 2);
}

TEST_CASE("Waffe: beim Klettern und als Toter kann man nicht schiessen") {
    const auto werte = werteMit([](Werte&) {});
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, 0.75f, 6.0f}, {8.0f, 1.5f, 7.0f}));
    Spiel spiel(karte, werte, 1);
    bool geklettert = false;
    for (int t = 0; t < 110; ++t) {
        const int vorher = spiel.zustand().waffe.schussNummer;
        const bool kletterteVorher = spiel.zustand().spieler.klettert;
        spiel.schritt({TASTE_VOR | TASTE_SPRINGEN | TASTE_FEUERN, 0.0f, 0.0f});
        if (kletterteVorher && spiel.zustand().spieler.klettert) {
            geklettert = true;
            CHECK(spiel.zustand().waffe.schussNummer == vorher);
        }
    }
    CHECK(geklettert);

    spiel.schadeSpieler(100000.0f, {0.0f, 0.0f, 0.0f});
    REQUIRE(spiel.zustand().spieler.tot);
    const int vorher = spiel.zustand().waffe.schussNummer;
    const Vec3 ort = spiel.zustand().spieler.ort;
    laufe(spiel, TASTE_VOR | TASTE_FEUERN, 30);
    CHECK(spiel.zustand().waffe.schussNummer == vorher);
    CHECK(laenge(spiel.zustand().spieler.ort - ort) < 0.001f);
}
