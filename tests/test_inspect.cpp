// Tests fuer „Waffe ansehen“ (M5a, Schritt 4; PLAN.md Entscheidung 6, Taste I): Die Darstellung dreht die
// Waffe, der Spielkern zaehlt nur die Zeit. Es haelt nichts auf, jede andere Handlung bricht es ab, und es
// aendert den Spielablauf nicht.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/bot.h"
#include "core/world.h"

#include <memory>

using namespace milly;
using namespace testhilfe;

namespace {

std::unique_ptr<Spiel> schiessstandSpiel() {
    return std::make_unique<Spiel>(baueSchiessstand(), ladeTestWerte(), 5, Bau{});
}

void druecke(Spiel& spiel, std::uint32_t taste) {
    spiel.schritt({taste, spiel.zustand().spieler.gier, spiel.zustand().spieler.neigung});
    spiel.schritt({0, spiel.zustand().spieler.gier, spiel.zustand().spieler.neigung});
}

} // namespace

TEST_CASE("Waffe ansehen: Taste I startet es, nach 3,2 s ist es vorbei") {
    auto spiel = schiessstandSpiel();
    laufe(*spiel, 0, 10);
    CHECK(spiel->zustand().spieler.inspektion == 0.0f);
    druecke(*spiel, TASTE_INSPIZIEREN);
    CHECK(spiel->zustand().spieler.inspektion > 0.0f);
    laufe(*spiel, 0, sekunden(1.5f));
    CHECK(spiel->zustand().spieler.inspektion > 1.4f);
    laufe(*spiel, 0, sekunden(INSPEKTION_DAUER - 1.5f) + 2);
    CHECK(spiel->zustand().spieler.inspektion == 0.0f);
    // Gedrückt halten startet es nicht von selbst neu: einmal drücken und 4 s halten ergibt genau ein Ansehen.
    laufe(*spiel, 0, 5);
    laufe(*spiel, TASTE_INSPIZIEREN, 1);
    CHECK(spiel->zustand().spieler.inspektion > 0.0f);
    laufe(*spiel, TASTE_INSPIZIEREN, sekunden(4.0f));
    CHECK(spiel->zustand().spieler.inspektion == 0.0f);
}

TEST_CASE("Waffe ansehen: nach einem Abbruch geht die Waffe kurz zurueck, statt zu springen") {
    auto spiel = schiessstandSpiel();
    laufe(*spiel, 0, 10);
    druecke(*spiel, TASTE_INSPIZIEREN);
    laufe(*spiel, 0, 40);
    const float war = spiel->zustand().spieler.inspektion;
    spiel->schritt({TASTE_FEUERN, spiel->zustand().spieler.gier, spiel->zustand().spieler.neigung});
    CHECK(spiel->zustand().spieler.inspektion == 0.0f);
    CHECK(spiel->zustand().spieler.inspektionZurueck > 0.0f);
    CHECK(spiel->zustand().spieler.inspektionAbbruch == doctest::Approx(war));
    laufe(*spiel, 0, sekunden(INSPEKTION_ZURUECK) + 1);
    CHECK(spiel->zustand().spieler.inspektionZurueck == 0.0f);
}

TEST_CASE("Waffe ansehen: Schiessen, Zielen und Nachladen brechen es sofort ab und gehen sofort") {
    SUBCASE("Schiessen") {
        auto spiel = schiessstandSpiel();
        laufe(*spiel, 0, 10);
        druecke(*spiel, TASTE_INSPIZIEREN);
        laufe(*spiel, 0, 30);
        const int schuesse = spiel->zustand().waffe.schussNummer;
        spiel->schritt({TASTE_FEUERN, spiel->zustand().spieler.gier, spiel->zustand().spieler.neigung});
        CHECK(spiel->zustand().spieler.inspektion == 0.0f);
        CHECK(spiel->zustand().waffe.schussNummer == schuesse + 1); // der Schuss geht im selben Takt
    }
    SUBCASE("Zielen") {
        auto spiel = schiessstandSpiel();
        laufe(*spiel, 0, 10);
        druecke(*spiel, TASTE_INSPIZIEREN);
        spiel->schritt({TASTE_ZIELEN, spiel->zustand().spieler.gier, spiel->zustand().spieler.neigung});
        CHECK(spiel->zustand().spieler.inspektion == 0.0f);
    }
    SUBCASE("Nachladen") {
        auto spiel = schiessstandSpiel();
        laufe(*spiel, 0, 10);
        laufe(*spiel, TASTE_FEUERN, 3); // ein paar Schuss weg, damit Nachladen geht
        laufe(*spiel, 0, 30);
        druecke(*spiel, TASTE_INSPIZIEREN);
        REQUIRE(spiel->zustand().spieler.inspektion > 0.0f);
        spiel->schritt({TASTE_NACHLADEN, spiel->zustand().spieler.gier, spiel->zustand().spieler.neigung});
        CHECK(spiel->zustand().spieler.inspektion == 0.0f);
        CHECK(spiel->zustand().waffe.laedtNach);
    }
    SUBCASE("Während des Nachladens startet es nicht") {
        auto spiel = schiessstandSpiel();
        laufe(*spiel, 0, 10);
        laufe(*spiel, TASTE_FEUERN, 3);
        laufe(*spiel, 0, 30);
        druecke(*spiel, TASTE_NACHLADEN);
        REQUIRE(spiel->zustand().waffe.laedtNach);
        druecke(*spiel, TASTE_INSPIZIEREN);
        CHECK(spiel->zustand().spieler.inspektion == 0.0f);
    }
}

TEST_CASE("Waffe ansehen aendert den Spielablauf nicht (gleiche Pruefsumme mit und ohne Taste I)") {
    // Testmap mit Soldaten, die schiessen: laufen, stehen, schiessen, umsehen. In den ruhigen Momenten wird
    // die Waffe angesehen (einmal bis zum Ende, einmal durch Schuesse abgebrochen). Alles andere ist gleich.
    const auto werte = werteMitSoldaten(4);
    auto eingabe = [](int t, bool mitI) {
        Eingabe e;
        const int phase = t % 300;
        if (phase < 120) e.tasten |= TASTE_VOR;
        if (phase == 150 || (phase >= 160 && phase < 175)) e.tasten |= TASTE_FEUERN;
        if (mitI && (phase == 130 || phase == 200)) e.tasten |= TASTE_INSPIZIEREN;
        e.gier = 0.0025f * static_cast<float>(t);
        e.neigung = 0.0f;
        return e;
    };
    auto spiele = [&](bool mitI, int* angesehen, int* schuesse) {
        Welt welt(Szene::Spiel, 11, werte);
        *angesehen = 0;
        for (int t = 0; t < 1800; ++t) {
            welt.schritt(eingabe(t, mitI));
            *angesehen += welt.zustand().spiel.spieler.inspektion > 0.0f ? 1 : 0;
        }
        *schuesse = welt.zustand().spiel.waffe.schussNummer;
        return welt.pruefsumme();
    };
    int ohne = 0, mit = 0, schuesseOhne = 0, schuesseMit = 0;
    const std::uint64_t a = spiele(false, &ohne, &schuesseOhne);
    const std::uint64_t b = spiele(true, &mit, &schuesseMit);
    MESSAGE("Waffe in " << mit << " von 1800 Takten angesehen; Schuesse " << schuesseOhne << " / " << schuesseMit);
    CHECK(ohne == 0);
    CHECK(mit > 300);
    CHECK(schuesseOhne == schuesseMit);
    CHECK(a == b);
}

TEST_CASE("Chambern (M5a): die Zeiten stehen in config/weapons.toml und kommen im Spiel an") {
    const auto werte = ladeTestWerte();
    CHECK(werte->sturmgewehr.nachladenLeer == doctest::Approx(0.5f));
    CHECK(werte->mp.nachladenLeer == doctest::Approx(0.5f));
    CHECK(werte->schrotflinte.nachladenLeer == doctest::Approx(0.4f));
    CHECK(werte->pistole.nachladenLeer == doctest::Approx(0.3f));
    Spiel spiel(baueSchiessstand(), werte, 5, Bau{});
    CHECK(spiel.waffe().nachladenLeer == doctest::Approx(0.5f));
}
