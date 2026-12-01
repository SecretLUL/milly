// Tests für M5a, Schritt 5 (Explosionen, Feuer, Rauch). Fast alles davon ist Darstellung; der Spielkern
// meldet nur, wie groß eine Explosion ist und woher sie kommt (für Feuerball und Stichflamme), und er
// bestimmt die Kugel, durch die niemand im Rauch hindurchsieht (die Darstellung zeichnet genau sie dicht).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"

#include <cmath>

using namespace milly;
using namespace testhilfe;

namespace {

// Leere Fläche im Wellen-Modus ohne Wellen; der Spieler steht im Nullpunkt und schaut nach +Z.
Karte freieKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return k;
}

std::unique_ptr<Spiel> neuesSpiel(Karte karte, std::shared_ptr<const Werte> werte, Bau bau = {}) {
    auto spiel = std::make_unique<Spiel>(std::move(karte), werte, 7, bau);
    spiel->stoppeWellen();
    spiel->setzeUnverwundbar(true);
    return spiel;
}

// Die Explosion dieses Takts (nullptr: keine).
const Ereignis* explosion(const Spiel& spiel) {
    for (const Ereignis& e : spiel.ereignisse()) {
        if (e.art == EreignisArt::Explosion) return &e;
    }
    return nullptr;
}

// Lässt das Spiel laufen, bis etwas explodiert (höchstens takte), und gibt eine Kopie des Ereignisses zurück.
bool warteAufExplosion(Spiel& spiel, int takte, Ereignis* aus, std::uint32_t tasten = 0, float gier = 0.0f,
                       float neigung = 0.0f) {
    for (int t = 0; t < takte; ++t) {
        spiel.schritt({tasten, gier, neigung});
        if (const Ereignis* e = explosion(spiel)) {
            *aus = *e;
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("Explosion: Splittergranate meldet ihren Radius und die Quelle Granate") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(freieKarte(), werte);
    laufe(*spiel, TASTE_GRANATE, sekunden(0.5f), 0.0f, -0.05f);
    Ereignis e;
    REQUIRE(warteAufExplosion(*spiel, sekunden(6.0f), &e, 0, 0.0f, -0.05f));
    CHECK(e.staerke == doctest::Approx(werte->splitter.radius));
    CHECK(e.wert == EXPLOSION_GRANATE);
    CHECK(spiel->zustand().explosionen.back().radius == doctest::Approx(e.staerke));
}

TEST_CASE("Explosion: ein Fass meldet seinen Radius und die Quelle Fass (für die Stichflamme)") {
    const auto werte = ladeTestWerte();
    Karte karte = freieKarte();
    karte.faesser = {{0.0f, 0.0f, 10.0f}};
    auto spiel = neuesSpiel(karte, werte);
    const Blick blick = zieleAuf(*spiel, {0.0f, 0.45f, 10.0f});
    laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 25, blick.gier, blick.neigung);
    Ereignis e;
    REQUIRE(warteAufExplosion(*spiel, sekunden(4.0f), &e, TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung));
    CHECK(e.staerke == doctest::Approx(werte->fass.radius));
    CHECK(e.wert == EXPLOSION_FASS);
    CHECK_FALSE(spiel->zustand().faesser[0].steht);
}

TEST_CASE("Explosion: der Granatwerfer meldet seinen Radius und die Quelle Granatwerfer") {
    const auto werte = ladeTestWerte();
    const AttachmentWerte* teil = findeAttachment(*werte, "grenade_launcher", WaffenKlasse::Sturmgewehr);
    REQUIRE(teil != nullptr);
    Bau bau;
    bau.in(teil->slot) = "grenade_launcher";
    auto spiel = neuesSpiel(freieKarte(), werte, bau);
    spiel->schritt({TASTE_UNTERLAUF, 0.0f, 0.0f});
    REQUIRE(spiel->zustand().waffe.unterlaufAktiv);
    laufe(*spiel, 0, 30);
    // Auf den Boden 10 m voraus.
    const float neigung = -std::atan2(spiel->zustand().spieler.augenhoehe, 10.0f);
    spiel->schritt({TASTE_FEUERN, 0.0f, neigung});
    Ereignis e;
    REQUIRE(warteAufExplosion(*spiel, 300, &e, 0, 0.0f, neigung));
    CHECK(e.staerke == doctest::Approx(werte->granatwerfer.radius));
    CHECK(e.wert == EXPLOSION_GRANATWERFER);
}

TEST_CASE("Rauchwolke: Wer im Rauch steht oder dahinter, ist genau innerhalb der Sicht-Kugel verdeckt") {
    // Die Darstellung zeichnet die Wolke bis zu dieser Kugel voll dicht (M5a, Schritt 5). Hier wird geprüft,
    // dass der Spielkern genau dieselbe Kugel benutzt: knapp innerhalb verdeckt, knapp außerhalb frei.
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(freieKarte(), werte);
    const Vec3 wolke{0.0f, 0.0f, 20.0f};
    spiel->setzeRauch(wolke);
    REQUIRE(spiel->zustand().rauch.size() == 1);
    const Rauchwolke& r = spiel->zustand().rauch[0];
    const float radius = r.sichtRadius(werte->rauch.aufbau);
    const Vec3 mitte = r.sichtMitte(werte->rauch.aufbau);
    CHECK(radius == doctest::Approx(0.85f * werte->rauch.radius));
    CHECK(mitte.y == doctest::Approx(0.4f * radius));

    // Punkte auf Augenhöhe der Mitte, seitlich versetzt (vom Spieler aus gesehen liegt die Mitte bei z = 20).
    auto punkt = [&](float seitlich, float tiefe) { return Vec3{seitlich, mitte.y, mitte.z + tiefe}; };
    // In der Kugel: verdeckt, auch knapp am Rand.
    CHECK_FALSE(spiel->sichtbarVomSpieler(mitte));
    CHECK_FALSE(spiel->sichtbarVomSpieler(punkt(0.98f * radius, 0.0f)));
    CHECK_FALSE(spiel->sichtbarVomSpieler(punkt(-0.98f * radius, 0.0f)));
    // Hinter der Wolke, die Sichtlinie geht durch die Kugel: verdeckt.
    CHECK_FALSE(spiel->sichtbarVomSpieler(punkt(0.0f, 2.0f * radius)));
    // Knapp außerhalb, seitlich daneben: frei (die Sichtlinie streift die Kugel nicht).
    CHECK(spiel->sichtbarVomSpieler(punkt(1.05f * radius, -radius)));
    CHECK(spiel->sichtbarVomSpieler(punkt(-1.05f * radius, -radius)));
}
