#include <doctest/doctest.h>

#include "core/frame_rates.h"

#include <vector>

using namespace milly;

TEST_CASE("Bildraten: Durchschnitt ist Bilder geteilt durch Zeit") {
    // 100 Bilder zu je 4 ms = 0,4 s -> 250 FPS.
    std::vector<double> zeiten(100, 0.004);
    const BildratenAuswertung a = werteBildratenAus(zeiten, 0.0);
    CHECK(a.bilderGezaehlt == 100);
    CHECK(a.messdauerSekunden == doctest::Approx(0.4));
    CHECK(a.durchschnittFps == doctest::Approx(250.0));
    CHECK(a.einProzentLowsFps == doctest::Approx(250.0));
}

TEST_CASE("Bildraten: Durchschnitt ist nicht der Mittelwert der Einzel-Bildraten") {
    // 1 Bild mit 0,5 s (2 FPS) und 500 Bilder mit 1 ms (1000 FPS).
    // Richtig: 501 Bilder in 1,0 s = 501 FPS. Der falsche Mittelwert waere ~998.
    std::vector<double> zeiten(500, 0.001);
    zeiten.push_back(0.5);
    const BildratenAuswertung a = werteBildratenAus(zeiten, 0.0);
    CHECK(a.durchschnittFps == doctest::Approx(501.0));
}

TEST_CASE("Bildraten: 1%-Lows sind die langsamsten 1 % der Bilder") {
    // 990 schnelle Bilder (2 ms) und 10 langsame (10 ms).
    std::vector<double> zeiten(990, 0.002);
    for (int i = 0; i < 10; ++i) zeiten.insert(zeiten.begin() + i * 50, 0.010);
    const BildratenAuswertung a = werteBildratenAus(zeiten, 0.0);
    CHECK(a.bilderGezaehlt == 1000);
    CHECK(a.bilderInDenLows == 10);
    CHECK(a.einProzentLowsFps == doctest::Approx(100.0)); // 10 Bilder in 0,1 s
    CHECK(a.langsamstesBildMs == doctest::Approx(10.0));
    CHECK(a.mittleresBildMs == doctest::Approx(2.0));
}

TEST_CASE("Bildraten: ein einzelner Ausreisser zieht die Lows nur anteilig herunter") {
    // 10000 Bilder mit 2 ms, eines davon mit 50 ms. Lows = 100 langsamste Bilder.
    std::vector<double> zeiten(10000, 0.002);
    zeiten[1234] = 0.050;
    const BildratenAuswertung a = werteBildratenAus(zeiten, 0.0);
    CHECK(a.bilderInDenLows == 100);
    // 99 * 2 ms + 50 ms = 248 ms fuer 100 Bilder
    CHECK(a.einProzentLowsFps == doctest::Approx(100.0 / 0.248));
}

TEST_CASE("Bildraten: die Aufwaermzeit zaehlt nicht mit") {
    // 5 s langsam (40 Bilder zu 125 ms), danach 1000 schnelle Bilder zu 2 ms.
    std::vector<double> zeiten(40, 0.125);
    zeiten.insert(zeiten.end(), 1000, 0.002);
    const BildratenAuswertung a = werteBildratenAus(zeiten, 5.0);
    CHECK(a.bilderGesamt == 1040);
    CHECK(a.bilderAufwaermen == 40);
    CHECK(a.bilderGezaehlt == 1000);
    CHECK(a.durchschnittFps == doctest::Approx(500.0));
    CHECK(a.einProzentLowsFps == doctest::Approx(500.0));
}

TEST_CASE("Bildraten: leere oder zu kurze Messung stuerzt nicht ab und besteht nicht") {
    const BildratenGrenze grenze;
    const BildratenAuswertung leer = werteBildratenAus({}, 5.0);
    CHECK(leer.bilderGezaehlt == 0);
    CHECK_FALSE(bestanden(leer, grenze));

    std::vector<double> kurz(10, 0.001); // endet noch in der Aufwaermzeit
    const BildratenAuswertung a = werteBildratenAus(kurz, 5.0);
    CHECK(a.bilderGezaehlt == 0);
    CHECK_FALSE(bestanden(a, grenze));
}

TEST_CASE("Bildraten: Bestanden-Grenze 240 FPS Durchschnitt und 165 FPS Lows") {
    const BildratenGrenze grenze; // Standard = Vorgabe aus dem Plan
    CHECK(grenze.durchschnittFps == 240.0);
    CHECK(grenze.einProzentLowsFps == 165.0);

    // 250 FPS gleichmaessig -> bestanden.
    CHECK(bestanden(werteBildratenAus(std::vector<double>(5000, 1.0 / 250.0), 0.0), grenze));
    // 200 FPS gleichmaessig -> Durchschnitt zu niedrig.
    CHECK_FALSE(bestanden(werteBildratenAus(std::vector<double>(5000, 1.0 / 200.0), 0.0), grenze));
    // Durchschnitt hoch, aber 2 % der Bilder mit nur 100 FPS -> Lows zu niedrig.
    std::vector<double> ruckelig(4900, 1.0 / 400.0);
    ruckelig.insert(ruckelig.end(), 100, 1.0 / 100.0);
    const BildratenAuswertung r = werteBildratenAus(ruckelig, 0.0);
    CHECK(r.durchschnittFps > 240.0);
    CHECK(r.einProzentLowsFps == doctest::Approx(100.0));
    CHECK_FALSE(bestanden(r, grenze));
}

TEST_CASE("Bildraten: der Bericht nennt Ergebnis und beide Werte") {
    const BildratenGrenze grenze;
    const std::string bericht = alsBericht(werteBildratenAus(std::vector<double>(5000, 0.002), 0.0), grenze);
    CHECK(bericht.find("BESTANDEN") != std::string::npos);
    CHECK(bericht.find("500.0 FPS") != std::string::npos);
    CHECK(bericht.find("1%-Lows") != std::string::npos);
}
