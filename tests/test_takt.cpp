#include <doctest/doctest.h>

#include "kern/takt.h"
#include "kern/zufall.h"

using namespace milly;

TEST_CASE("Takt: 60 Takte pro Sekunde") {
    CHECK(TAKTE_PRO_SEKUNDE == 60);
    CHECK(TAKT_DAUER == doctest::Approx(1.0 / 60.0));
}

TEST_CASE("Takt: die Zahl der Takte haengt nicht von der Bildrate ab") {
    // 10 Sekunden Spielzeit, einmal mit 144 und einmal mit 1000 Bildern pro Sekunde.
    for (int bildrate : {30, 144, 165, 1000}) {
        TaktGeber geber;
        long takte = 0;
        for (int bild = 0; bild < bildrate * 10; ++bild) takte += geber.vergangen(1.0 / bildrate);
        CAPTURE(bildrate);
        CHECK(takte >= 599);
        CHECK(takte <= 600);
    }
}

TEST_CASE("Takt: kurze Bilder sammeln sich an, bis ein Takt faellig ist") {
    TaktGeber geber;
    CHECK(geber.vergangen(0.010) == 0);
    CHECK(geber.anteil() == doctest::Approx(0.6));
    CHECK(geber.vergangen(0.010) == 1); // 20 ms > 16,67 ms
    CHECK(geber.anteil() == doctest::Approx(0.2));
}

TEST_CASE("Takt: nach einem langen Haenger wird nicht endlos nachgerechnet") {
    TaktGeber geber;
    CHECK(geber.vergangen(5.0) == TaktGeber::MAX_TAKTE_PRO_BILD);
    CHECK(geber.anteil() == doctest::Approx(0.0));
    CHECK(geber.vergangen(-1.0) == 0); // negative Zeit wird ignoriert
}

TEST_CASE("Zufall: gleiche Saat, gleiche Folge") {
    Zufall a(99), b(99), c(100);
    bool unterschied = false;
    for (int i = 0; i < 1000; ++i) {
        const auto x = a.naechste();
        CHECK(x == b.naechste());
        if (x != c.naechste()) unterschied = true;
    }
    CHECK(unterschied);
}

TEST_CASE("Zufall: Bereiche werden eingehalten") {
    Zufall z(5);
    for (int i = 0; i < 10000; ++i) {
        const float e = z.einheit();
        CHECK(e >= 0.0f);
        CHECK(e < 1.0f);
        const float b = z.bereich(-2.0f, 3.0f);
        CHECK(b >= -2.0f);
        CHECK(b <= 3.0f);
        CHECK(z.ganzzahl(6) < 6u);
    }
}
