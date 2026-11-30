#include <doctest/doctest.h>

#include "kern/eingabe.h"
#include "kern/takt.h"
#include "kern/welt.h"

#include <cmath>

using namespace milly;

namespace {

std::uint64_t spieleAb(const Aufnahme& aufnahme, std::size_t takte) {
    Welt welt(*szeneAusName(aufnahme.szene), aufnahme.saat);
    for (std::size_t t = 0; t < takte; ++t) welt.schritt(aufnahme.fuerTakt(t));
    return welt.pruefsumme();
}

} // namespace

TEST_CASE("Welt: dieselbe Aufnahme zweimal abgespielt ergibt exakt denselben Zustand") {
    const Aufnahme aufnahme = erzeugeTestAufnahme(2026, 1200);
    const std::uint64_t erster = spieleAb(aufnahme, 1200);
    const std::uint64_t zweiter = spieleAb(aufnahme, 1200);
    CHECK(erster == zweiter);

    // Gegenprobe: Eine andere Aufnahme ergibt einen anderen Zustand.
    CHECK(spieleAb(erzeugeTestAufnahme(2027, 1200), 1200) != erster);
    // Und ein Takt mehr oder weniger auch.
    CHECK(spieleAb(aufnahme, 1199) != erster);
}

TEST_CASE("Welt: Aufnahme ueber eine Datei abgespielt ergibt denselben Zustand") {
    const Aufnahme aufnahme = erzeugeTestAufnahme(11, 900);
    const auto geladen = ausText(alsText(aufnahme));
    REQUIRE(geladen.has_value());
    CHECK(spieleAb(*geladen, 900) == spieleAb(aufnahme, 900));
}

TEST_CASE("Probe: Blick folgt der Eingabe, Neigung ist begrenzt") {
    Welt welt(Szene::Probe, 1);
    welt.schritt({0u, 1.25f, 0.5f});
    CHECK(welt.zustand().spieler.gier == 1.25f);
    CHECK(welt.zustand().spieler.neigung == 0.5f);
    welt.schritt({0u, 0.0f, 9.0f});
    CHECK(welt.zustand().spieler.neigung < PI / 2.0f); // nie ueber senkrecht hinaus
    welt.schritt({0u, 0.0f, -9.0f});
    CHECK(welt.zustand().spieler.neigung > -PI / 2.0f);
}

TEST_CASE("Probe: Laufen folgt der Blickrichtung") {
    // 60 Takte = 1 Sekunde vorwaerts, Blick nach +Z.
    Welt vor(Szene::Probe, 1);
    for (int i = 0; i < 60; ++i) vor.schritt({TASTE_VOR, 0.0f, 0.0f});
    CHECK(vor.zustand().spieler.pos.z == doctest::Approx(4.5f).epsilon(0.001));
    CHECK(vor.zustand().spieler.pos.x == doctest::Approx(0.0f));
    CHECK(vor.zustand().takt == 60);

    // Sprinten ist schneller.
    Welt sprint(Szene::Probe, 1);
    for (int i = 0; i < 60; ++i) sprint.schritt({TASTE_VOR | TASTE_SPRINTEN, 0.0f, 0.0f});
    CHECK(sprint.zustand().spieler.pos.z > vor.zustand().spieler.pos.z + 1.0f);

    // Nach rechts laufen bei Blick nach +Z geht nach -X.
    Welt rechts(Szene::Probe, 1);
    for (int i = 0; i < 60; ++i) rechts.schritt({TASTE_RECHTS, 0.0f, 0.0f});
    CHECK(rechts.zustand().spieler.pos.x == doctest::Approx(-4.5f).epsilon(0.001));

    // Schraeg laufen ist nicht schneller als geradeaus.
    Welt schraeg(Szene::Probe, 1);
    for (int i = 0; i < 60; ++i) schraeg.schritt({TASTE_VOR | TASTE_RECHTS, 0.0f, 0.0f});
    const Vec3 p = schraeg.zustand().spieler.pos;
    CHECK(laenge(p) == doctest::Approx(4.5f).epsilon(0.001));

    // Um 90 Grad nach links gedreht fuehrt "vor" nach +X.
    Welt gedreht(Szene::Probe, 1);
    for (int i = 0; i < 60; ++i) gedreht.schritt({TASTE_VOR, PI / 2.0f, 0.0f});
    CHECK(gedreht.zustand().spieler.pos.x == doctest::Approx(4.5f).epsilon(0.001));
}

TEST_CASE("Probe: der Spieler bleibt auf der Bodenflaeche") {
    Welt welt(Szene::Probe, 1);
    for (int i = 0; i < 60 * 60; ++i) welt.schritt({TASTE_VOR | TASTE_SPRINTEN, 0.3f, 0.0f});
    CHECK(std::fabs(welt.zustand().spieler.pos.x) <= BODEN_GROESSE / 2.0f);
    CHECK(std::fabs(welt.zustand().spieler.pos.z) <= BODEN_GROESSE / 2.0f);
}

TEST_CASE("Probe: Testton einmal automatisch und einmal pro Tastendruck") {
    Welt welt(Szene::Probe, 1);
    int toene = 0;
    for (int t = 0; t < 120; ++t) {
        Eingabe e;
        if (t >= 60 && t < 80) e.tasten = TASTE_TESTTON; // 20 Takte lang gehalten
        welt.schritt(e);
        for (const Ereignis& ereignis : welt.ereignisse()) {
            if (ereignis.art == EreignisArt::Testton) ++toene;
        }
    }
    CHECK(toene == 2); // automatisch bei Takt 30 + ein Mal fuer den gehaltenen Druck
}

TEST_CASE("Belastung: 50 Figuren mit je 15 Teilen auf 100 x 100 m Boden") {
    Welt welt(Szene::Belastung, 1);
    CHECK(welt.zustand().figuren.size() == 50);
    CHECK(BELASTUNG_FIGUREN * TEILE_PRO_FIGUR == 750);
    REQUIRE_FALSE(welt.bloecke().empty());
    CHECK(welt.bloecke()[0].groesse.x == 100.0f);
    CHECK(welt.bloecke()[0].groesse.z == 100.0f);
    // Oberkante des Bodens liegt auf Hoehe 0.
    CHECK(welt.bloecke()[0].mitte.y + welt.bloecke()[0].groesse.y / 2.0f == doctest::Approx(0.0f));
}

TEST_CASE("Belastung: die Figuren laufen im Kreis und bleiben auf dem Kreis") {
    Welt welt(Szene::Belastung, 1);
    const Vec3 start = welt.zustand().figuren[0].pos;
    for (int t = 0; t < 600; ++t) {
        welt.schritt({});
        for (const Figur& f : welt.zustand().figuren) {
            CHECK(std::sqrt(f.pos.x * f.pos.x + f.pos.z * f.pos.z) ==
                  doctest::Approx(BELASTUNG_KREIS_RADIUS).epsilon(0.0001));
            CHECK(f.pos.y == 0.0f);
        }
    }
    // Nach 10 Sekunden ist die Figur ein gutes Stueck weitergelaufen.
    CHECK(laenge(welt.zustand().figuren[0].pos - start) > 5.0f);
}

TEST_CASE("Belastung: Figuren schauen in Laufrichtung") {
    Welt welt(Szene::Belastung, 1);
    welt.schritt({});
    const Figur vorher = welt.zustand().figuren[7];
    welt.schritt({});
    const Figur nachher = welt.zustand().figuren[7];
    const Vec3 bewegung = nachher.pos - vorher.pos;
    const Vec3 blick = blickrichtung(nachher.richtung, 0.0f);
    const float skalar = (bewegung.x * blick.x + bewegung.z * blick.z) / laenge(bewegung);
    CHECK(skalar > 0.99f);
}

TEST_CASE("Belastung: alle Figuren liegen im Sichtfeld der Kamera") {
    Welt welt(Szene::Belastung, 1);
    const Spieler& s = welt.zustand().spieler;
    CHECK(s.pos.y + AUGENHOEHE == doctest::Approx(1.7f)); // Augenhoehe
    const Vec3 blick = blickrichtung(s.gier, 0.0f);
    for (int t = 0; t < 300; ++t) {
        welt.schritt({});
        for (const Figur& f : welt.zustand().figuren) {
            const Vec3 zu = f.pos - s.pos;
            const float vorn = zu.x * blick.x + zu.z * blick.z;
            const float seitlich = std::fabs(zu.x * blick.z - zu.z * blick.x);
            CHECK(vorn > 5.0f);
            // Halber waagerechter Sichtwinkel bleibt unter 35 Grad.
            CHECK(std::atan2(seitlich, vorn) < 35.0f * PI / 180.0f);
        }
    }
}

TEST_CASE("Belastung: gleiche Saat, gleicher Ablauf; andere Saat, andere Laufphasen") {
    Welt a(Szene::Belastung, 5), b(Szene::Belastung, 5), c(Szene::Belastung, 6);
    for (int t = 0; t < 300; ++t) {
        a.schritt({});
        b.schritt({});
        c.schritt({});
    }
    CHECK(a.pruefsumme() == b.pruefsumme());
    CHECK(a.pruefsumme() != c.pruefsumme());
}

TEST_CASE("Welt: Zwischenstand liegt zwischen zwei Takten") {
    Welt welt(Szene::Probe, 1);
    welt.schritt({TASTE_VOR, 0.0f, 0.0f});
    const WeltZustand a = welt.zustand();
    welt.schritt({TASTE_VOR, 0.2f, 0.1f});
    const WeltZustand b = welt.zustand();
    const WeltZustand m = mische(a, b, 0.5f);
    CHECK(m.spieler.gier == doctest::Approx(0.1f));
    CHECK(m.spieler.neigung == doctest::Approx(0.05f));
    CHECK(m.spieler.pos.z == doctest::Approx((a.spieler.pos.z + b.spieler.pos.z) / 2.0f));
    // t = 1 ergibt genau den neuen Takt (wichtig fuer Screenshots ohne Zwischenbild).
    const WeltZustand ende = mische(a, b, 1.0f);
    CHECK(ende.spieler.pos.z == b.spieler.pos.z);
    CHECK(ende.spieler.gier == b.spieler.gier);
}
