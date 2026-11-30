// Tests für die Laufwege der Gegner (Recast/Detour, ab M3).
#include <doctest/doctest.h>

#include "kern/karte.h"
#include "kern/navigation.h"
#include "kern/zufall.h"

#include <cmath>

using namespace milly;

namespace {

Block quader(Vec3 mitte, Vec3 groesse, float drehen = 0.0f, float kippen = 0.0f) {
    Block b;
    b.mitte = mitte;
    b.groesse = groesse;
    b.drehen = drehen;
    b.kippen = kippen;
    return b;
}

float hoeheBei(const Navigation& nav, Vec3 ort) {
    const auto p = nav.naechsterPunkt(ort, 0.5f);
    REQUIRE(p.has_value());
    return p->y;
}

// Lässt alle Läufer laufen, bis der erste sein Ziel erreicht hat oder die Zeit um ist.
int laufeBisAngekommen(Navigation& nav, int laeufer, Vec3 ziel, float maxSekunden) {
    const int takte = static_cast<int>(maxSekunden * 60.0f);
    for (int t = 0; t < takte; ++t) {
        nav.schritt(1.0f / 60.0f);
        const Vec3 o = nav.ort(laeufer);
        if (std::hypot(o.x - ziel.x, o.z - ziel.z) < 0.6f && std::fabs(o.y - ziel.y) < 0.6f) return t;
    }
    return -1;
}

} // namespace

TEST_CASE("Lauffläche: aus der Testmap entsteht eine Lauffläche") {
    Navigation nav;
    std::string fehler;
    REQUIRE(nav.baue(baueTestkarte().bloecke, {}, &fehler));
    CHECK(nav.bereit());
    CHECK(nav.flaechen() > 20);
    // Der Boden ist begehbar, die Plattform oben auch (Oberkante 2,5 m).
    CHECK(hoeheBei(nav, {0.0f, 0.0f, -20.0f}) == doctest::Approx(0.0f).epsilon(0.2));
    CHECK(hoeheBei(nav, {15.0f, 2.5f, 15.0f}) == doctest::Approx(2.5f).epsilon(0.1));
    // In einer Kiste gibt es keine Lauffläche.
    CHECK_FALSE(nav.naechsterPunkt({-20.0f, 1.0f, -12.0f}, 0.2f).has_value());
}

TEST_CASE("Lauffläche: Wege führen um Hindernisse und über Rampe oder Treppe nach oben") {
    Navigation nav;
    REQUIRE(nav.baue(baueTestkarte().bloecke));
    const Vec3 start{0.0f, 0.0f, -25.0f}; // Startpunkt des Spielers, hinter der Mauer
    const Vec3 oben{16.0f, 2.5f, 14.0f};  // auf der Plattform
    const std::vector<Vec3> weg = nav.weg(start, oben);
    REQUIRE(weg.size() >= 3);
    CHECK(weg.back().y == doctest::Approx(2.5f).epsilon(0.1));
    const float laenge = nav.wegLaenge(start, oben);
    // Luftlinie ca. 42 m; der Weg muss um die Mauer und hinauf, ist also länger, aber nicht absurd.
    CHECK(laenge > 42.0f);
    CHECK(laenge < 90.0f);
    // Ins geschlossene Haus führt ein Weg nur durch die Tür.
    const float insHaus = nav.wegLaenge({-17.0f, 0.0f, 5.0f}, {-17.0f, 0.0f, 15.0f});
    CHECK(insHaus > 9.5f);
    CHECK(insHaus < 14.0f);
}

TEST_CASE("Lauffläche: gedrehte und gekippte Quader werden richtig berücksichtigt") {
    std::vector<Block> bloecke;
    bloecke.push_back(quader({0.0f, -0.5f, 0.0f}, {40.0f, 1.0f, 40.0f}));                     // Boden
    bloecke.push_back(quader({0.0f, 1.0f, 0.0f}, {12.0f, 2.0f, 1.0f}, 0.7853982f));           // um 45° gedrehte Mauer
    const float winkel = std::atan2(2.0f, 8.0f);
    bloecke.push_back(quader({10.0f, 1.0f, 0.0f}, {3.0f, 0.3f, 8.25f}, 0.0f, -winkel));       // Rampe nach +Z
    bloecke.push_back(quader({10.0f, 1.0f, 7.0f}, {6.0f, 2.0f, 6.0f}));                       // Podest am oberen Ende
    Navigation nav;
    std::string fehler;
    REQUIRE(nav.baue(bloecke, {}, &fehler));
    // Auf der Mauerkrone gibt es eine Lauffläche, aber keinen Weg dorthin. Nach dem
    // Entfernen solcher Inseln bleibt nur, was zu Fuß erreichbar ist.
    const int vorher = nav.flaechen();
    CHECK(nav.entferneInseln({-3.0f, 0.0f, -3.0f}) < vorher);
    // In der gedrehten Mauer und auf ihr ist keine Lauffläche, direkt daneben schon.
    const auto inDerMauer = nav.naechsterPunkt({0.0f, 0.0f, 0.0f}, 0.2f);
    CHECK_FALSE(inDerMauer.has_value());
    CHECK(nav.naechsterPunkt({-3.0f, 0.0f, -3.0f}, 0.3f).has_value());
    // Der Weg quer durch die Mauer muss außen herum.
    CHECK(nav.wegLaenge({-3.0f, 0.0f, -3.0f}, {3.0f, 0.0f, 3.0f}) > 10.0f);
    // Über die Rampe aufs Podest (Oberkante 2 m).
    const std::vector<Vec3> weg = nav.weg({10.0f, 0.0f, -10.0f}, {10.0f, 2.0f, 8.0f});
    REQUIRE_FALSE(weg.empty());
    CHECK(weg.back().y == doctest::Approx(2.0f).epsilon(0.1));
}

TEST_CASE("Läufer: erreichen ihr Ziel und weichen einander aus") {
    Navigation nav;
    REQUIRE(nav.baue(baueTestkarte().bloecke));
    // Zwei Läufer laufen aufeinander zu.
    const int a = nav.neuerLaeufer({-8.0f, 0.0f, 8.0f}, 3.0f);
    const int b = nav.neuerLaeufer({8.0f, 0.0f, 8.0f}, 3.0f);
    REQUIRE(a >= 0);
    REQUIRE(b >= 0);
    REQUIRE(nav.setzeZiel(a, {8.0f, 0.0f, 8.0f}));
    REQUIRE(nav.setzeZiel(b, {-8.0f, 0.0f, 8.0f}));
    float naechster = 100.0f;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.schritt(1.0f / 60.0f);
        const Vec3 pa = nav.ort(a), pb = nav.ort(b);
        naechster = std::min(naechster, std::hypot(pa.x - pb.x, pa.z - pb.z));
    }
    // Sie sind aneinander vorbeigekommen, ohne durcheinander hindurchzulaufen.
    CHECK(nav.ort(a).x > 6.0f);
    CHECK(nav.ort(b).x < -6.0f);
    CHECK(naechster > 0.6f);
    CHECK_FALSE(nav.unterwegs(a));

    // Ein Läufer findet über die Rampe auf die Plattform.
    const int c = nav.neuerLaeufer({0.0f, 0.0f, -20.0f}, 4.0f);
    const Vec3 oben{16.0f, 2.5f, 14.0f};
    REQUIRE(nav.setzeZiel(c, oben));
    CHECK(nav.unterwegs(c));
    CHECK(laufeBisAngekommen(nav, c, oben, 30.0f) > 0);
}

TEST_CASE("Läufer: zwei Läufe mit derselben Saat sind exakt gleich") {
    auto lauf = []() {
        Navigation nav;
        REQUIRE(nav.baue(baueTestkarte().bloecke));
        Zufall zufall(42);
        std::vector<int> laeufer;
        for (int i = 0; i < 20; ++i) {
            const auto ort = nav.zufallsPunkt({0.0f, 0.0f, 0.0f}, 25.0f, zufall);
            REQUIRE(ort.has_value());
            laeufer.push_back(nav.neuerLaeufer(*ort, 3.5f));
        }
        for (int t = 0; t < 60 * 20; ++t) {
            if (t % 120 == 0) {
                for (int l : laeufer) {
                    const auto ziel = nav.zufallsPunkt(nav.ort(l), 15.0f, zufall);
                    if (ziel) nav.setzeZiel(l, *ziel);
                }
            }
            nav.setzeHindernis({0.0f, 0.0f, 0.0f}, {}, true);
            nav.schritt(1.0f / 60.0f);
        }
        return nav.pruefsumme();
    };
    const std::uint64_t erster = lauf();
    const std::uint64_t zweiter = lauf();
    CHECK(erster == zweiter);
}

TEST_CASE("Läufer: der Spieler ist ein Hindernis, durch das niemand hindurchläuft") {
    Navigation nav;
    REQUIRE(nav.baue(baueLeereKarte().bloecke));
    const int a = nav.neuerLaeufer({0.0f, 0.0f, -10.0f}, 3.0f);
    REQUIRE(nav.setzeZiel(a, {0.0f, 0.0f, 10.0f}));
    float naechster = 100.0f;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.setzeHindernis({0.0f, 0.0f, 0.0f}, {}, true);
        nav.schritt(1.0f / 60.0f);
        const Vec3 p = nav.ort(a);
        naechster = std::min(naechster, std::hypot(p.x, p.z));
    }
    CHECK(nav.ort(a).z > 8.0f);
    CHECK(naechster > 0.5f);
}

TEST_CASE("Industriegelände: alle Bereiche sind zu Fuß erreichbar, auch von jedem Tor aus") {
    const Karte karte = baueIndustriegelaende();
    CHECK(karte.wellen);
    CHECK(karte.eingaenge.size() == 4);
    CHECK(karte.faesser.size() == 14);
    Navigation nav;
    std::string fehler;
    REQUIRE(nav.baue(karte.bloecke, {}, &fehler));
    const int alle = nav.flaechen();
    const int erreichbar = nav.entferneInseln(karte.spielerStart);
    MESSAGE("Flächenstücke: " << alle << ", davon erreichbar: " << erreichbar);
    CHECK(erreichbar > 100);
    const Vec3 ziele[] = {industrie::AUF_DEM_LAUFSTEG, industrie::AUF_DEM_DACH, industrie::AUF_DEN_CONTAINERN,
                          industrie::AUF_DER_RAMPE};
    for (const Vec3& ziel : ziele) {
        CAPTURE(ziel.x);
        CAPTURE(ziel.z);
        const auto punkt = nav.naechsterPunkt(ziel, 0.8f);
        REQUIRE(punkt.has_value());
        CHECK(punkt->y == doctest::Approx(ziel.y).epsilon(0.05));
        const std::vector<Vec3> weg = nav.weg(karte.spielerStart, ziel);
        CHECK_FALSE(weg.empty());
    }
    for (const Vec3& tor : karte.eingaenge) {
        CAPTURE(tor.x);
        CAPTURE(tor.z);
        const float laenge = nav.wegLaenge(tor, karte.spielerStart);
        CHECK(laenge > 30.0f);
        CHECK(laenge < 120.0f);
    }
    // Auch alle neuen Außenbereiche rund um die neuen Deckungen bleiben flüssig begehbar.
    const Vec3 zonen[] = {{-42.0f, 0.0f, 10.0f}, {-40.0f, 0.0f, -34.0f}, {42.0f, 0.0f, -34.0f},
                          {40.0f, 0.0f, 18.0f},  {4.0f, 0.0f, 32.0f},    {23.0f, 0.0f, -22.0f}};
    for (const Vec3& ort : zonen) {
        CAPTURE(ort.x);
        CAPTURE(ort.z);
        CHECK_FALSE(nav.weg(karte.spielerStart, ort).empty());
    }
}

TEST_CASE("Industriegelände: Deckungen brechen kartenweite Sichtlinien zwischen Toren und Randzonen") {
    const Karte karte = baueIndustriegelaende();
    auto sichtBlockiert = [&](Vec3 von, Vec3 bis) {
        const Vec3 d = bis - von;
        const float dist = laenge(d);
        const Vec3 dir = d * (1.0f / dist);
        for (const Block& b : karte.bloecke) {
            if (b.art == BlockArt::Boden || b.art == BlockArt::Gelaender || b.art == BlockArt::Markierung) continue;
            const float treffer = strahlTrifftQuader(von, dir, b.lage());
            if (treffer > 0.0f && treffer < dist) return true;
        }
        return false;
    };
    // West-Tor -> Ost-Tor, West-Tor -> Ost-Hof, Nord-Tor -> Südost-Allee, Süd-Tor -> Hallentor, SW -> Ost-Tor.
    CHECK(sichtBlockiert({-56.0f, 1.7f, 6.0f}, {56.0f, 1.7f, 19.0f}));
    CHECK(sichtBlockiert({-56.0f, 1.7f, 6.0f}, {25.0f, 1.7f, 6.0f}));
    CHECK(sichtBlockiert({23.0f, 1.7f, -41.0f}, {23.0f, 1.7f, 22.0f}));
    CHECK(sichtBlockiert({-5.0f, 1.7f, 41.0f}, {-6.0f, 1.7f, -18.0f}));
    CHECK(sichtBlockiert({-52.0f, 1.7f, 15.0f}, {56.0f, 1.7f, 19.0f}));
}

TEST_CASE("Klettern: Off-Mesh-Links verbinden einzelne Container & Sperren fuer Kletterer, aber nicht fuer Nicht-Kletterer") {
    const Karte karte = baueIndustriegelaende();
    Navigation nav;
    std::string fehler;
    REQUIRE(nav.baue(karte.bloecke, {}, &fehler, karte.aufgaenge, karte.gebaeude));
    nav.entferneInseln(karte.spielerStart);
    MESSAGE("Erzeugte Kletter-/Uebersteig-Links auf Industriegelaende: " << nav.kletterLinks());
    CHECK(nav.kletterLinks() >= 40);

    // Einzelne Container (ohne Treppe): Hof-Container (-20.. -17.56, 18..24.1) und Containerhof Reihe B (38..40.44, -20..-13.9).
    const Vec3 hofContainer{-18.8f, 2.6f, 21.0f};
    const Vec3 reiheBContainer{39.2f, 2.6f, -17.0f};
    for (const Vec3& dach : {hofContainer, reiheBContainer}) {
        CAPTURE(dach.x);
        CAPTURE(dach.z);
        // Fuer Nicht-Kletterer bleibt das Containerdach unbetretbar (kein Punkt oben, kein Weg nach oben).
        CHECK_FALSE(nav.naechsterPunkt(dach, 0.8f, false).has_value());
        const std::vector<Vec3> wegOhne = nav.weg(karte.spielerStart, dach, false, false);
        CHECK((wegOhne.empty() || wegOhne.back().y < 0.5f));
        // Fuer Kletterer gibt es sowohl eine Flaeche als auch einen vollstaendigen Weg nach oben!
        const auto p = nav.naechsterPunkt(dach, 0.8f, true);
        REQUIRE(p.has_value());
        CHECK(p->y == doctest::Approx(2.6f).epsilon(0.15));
        const std::vector<Vec3> weg = nav.weg(karte.spielerStart, dach, false, true);
        REQUIRE_FALSE(weg.empty());
        CHECK(weg.back().y == doctest::Approx(2.6f).epsilon(0.15));
    }

    // 9-m-Hallendach und 3-m-Zaun bleiben fuer ALLE (auch Kletterer) unerreichbar.
    CHECK_FALSE(nav.naechsterPunkt({-4.0f, 9.0f, -27.0f}, 0.8f, true).has_value());
    CHECK_FALSE(nav.naechsterPunkt({0.0f, 3.0f, -45.0f}, 0.5f, true).has_value());

    // Ein kletterfaehiger Laeufer klettert fluessig auf den Hof-Container hoch und danach wieder herunter.
    const int kletterer = nav.neuerLaeufer({-23.5f, 0.0f, 21.0f}, 5.5f, false, true);
    REQUIRE(kletterer >= 0);
    REQUIRE(nav.setzeZiel(kletterer, hofContainer));
    int kletterTakte = 0;
    bool zwischenHoeheGesehen = false;
    int angekommenOben = -1;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.schritt(1.0f / 60.0f);
        const Vec3 p = nav.ort(kletterer);
        if (nav.klettert(kletterer)) ++kletterTakte;
        if (p.y > 0.6f && p.y < 2.1f) zwischenHoeheGesehen = true;
        if (angekommenOben < 0 && std::hypot(p.x - hofContainer.x, p.z - hofContainer.z) < 0.8f &&
            std::fabs(p.y - 2.6f) < 0.35f) {
            angekommenOben = t;
            break;
        }
    }
    MESSAGE("Hof-Container erklommen nach " << angekommenOben << " Takten, davon " << kletterTakte << " Kletter-Takte");
    CHECK(angekommenOben > 0);
    CHECK(kletterTakte >= 30); // kein sofortiges Teleportieren (mind. 0,5 s Kletterdauer)
    CHECK(zwischenHoeheGesehen);

    // Auch wieder herunterklettern funktioniert fluessig.
    const Vec3 bodenZiel{-23.5f, 0.0f, 21.0f};
    REQUIRE(nav.setzeZiel(kletterer, bodenZiel));
    int angekommenUnten = -1;
    for (int t = 0; t < 60 * 10; ++t) {
        nav.schritt(1.0f / 60.0f);
        const Vec3 p = nav.ort(kletterer);
        if (std::hypot(p.x - bodenZiel.x, p.z - bodenZiel.z) < 0.8f && std::fabs(p.y) < 0.35f) {
            angekommenUnten = t;
            break;
        }
    }
    CHECK(angekommenUnten > 0);
}

TEST_CASE("Klettern: Laeufer uebersteigt huefthohe Betonsperre fluessig ohne Steckenbleiben") {
    std::vector<Block> bloecke;
    bloecke.push_back(quader({0.0f, -0.5f, 0.0f}, {30.0f, 1.0f, 30.0f}));       // Boden
    bloecke.push_back(quader({0.0f, 0.5f, 0.0f}, {16.0f, 1.0f, 0.6f}));         // 1 m hohe, 16 m breite Betonsperre
    Navigation nav;
    REQUIRE(nav.baue(bloecke));
    CHECK(nav.kletterLinks() >= 1);

    const int laeufer = nav.neuerLaeufer({0.0f, 0.0f, -4.0f}, 5.0f, false, true);
    REQUIRE(laeufer >= 0);
    REQUIRE(nav.setzeZiel(laeufer, {0.0f, 0.0f, 4.0f}));
    float maxY = 0.0f;
    int kletterTakte = 0;
    for (int t = 0; t < 60 * 6; ++t) {
        nav.schritt(1.0f / 60.0f);
        const Vec3 p = nav.ort(laeufer);
        maxY = std::max(maxY, p.y);
        if (nav.klettert(laeufer)) ++kletterTakte;
    }
    CHECK(nav.ort(laeufer).z > 3.2f);
    CHECK(std::fabs(nav.ort(laeufer).x) < 2.0f); // geradeaus drueber geklettert statt 8 m aussen herum
    CHECK(maxY > 0.85f);
    CHECK(kletterTakte >= 20);
}
