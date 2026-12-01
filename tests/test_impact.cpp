// Tests fuer die Einschlag-Ereignisse (M5a): Der Spielkern meldet, wo und wie eine Kugel
// eine Flaeche trifft und wo sie hinter einer durchschlagenen Wand wieder austritt.
// Daraus macht die Darstellung Einschussloecher, Staub und Funken.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"

#include <cmath>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

std::shared_ptr<const Werte> ohneSoldaten() {
    Werte werte = *ladeTestWerte();
    werte.soldat.anzahl = 0;
    return std::make_shared<const Werte>(werte);
}

Bau bauMitTeil(const Werte& werte, const char* id) {
    Bau bau;
    const AttachmentWerte* a = findeAttachment(werte, id, WaffenKlasse::Sturmgewehr);
    REQUIRE(a != nullptr);
    bau.in(a->slot) = id;
    return bau;
}

// Zielt aus dem Visier auf den Punkt, schiesst einmal und liefert die Ereignisse dieses Takts.
std::vector<Ereignis> schuss(Spiel& spiel, Vec3 punkt) {
    const Blick blick = zieleAuf(spiel, punkt);
    laufe(spiel, TASTE_ZIELEN, sekunden(spiel.waffe().zielzeit) + 3, blick.gier, blick.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
    return spiel.ereignisse();
}

std::vector<Ereignis> nur(const std::vector<Ereignis>& alle, EreignisArt art) {
    std::vector<Ereignis> treffer;
    for (const Ereignis& e : alle) {
        if (e.art == art) treffer.push_back(e);
    }
    return treffer;
}

} // namespace

TEST_CASE("Einschlag: meldet die getroffene Flaeche und die Flugrichtung der Kugel") {
    const auto werte = ohneSoldaten();
    Karte karte = baueLeereKarte();
    // Wand 10 m vor dem Spieler (er schaut nach +Z), Vorderseite bei z = 9,75.
    karte.bloecke.push_back(wand({0.0f, 2.0f, 10.0f}, {6.0f, 4.0f, 0.5f}));
    Spiel spiel(karte, werte, 1);

    const std::vector<Ereignis> einschlaege = nur(schuss(spiel, {0.0f, 1.6f, 10.0f}), EreignisArt::Einschlag);
    REQUIRE(einschlaege.size() == 1);
    const Ereignis& e = einschlaege[0];
    CHECK(e.ort.z == doctest::Approx(9.75f).epsilon(0.002));
    // Die Normale zeigt aus der Wand heraus, zum Schuetzen hin.
    CHECK(e.normale.z == doctest::Approx(-1.0f).epsilon(0.01));
    CHECK(std::fabs(e.normale.x) < 0.01f);
    CHECK(std::fabs(e.normale.y) < 0.01f);
    // Die Kugel fliegt nach +Z.
    CHECK(e.richtung.z > 0.99f);
    CHECK(laenge(e.richtung) == doctest::Approx(1.0f).epsilon(0.001));
    // Die Wand haelt die Kugel auf: kein Austrittsloch.
    CHECK(nur(spiel.ereignisse(), EreignisArt::Austritt).empty());
}

TEST_CASE("Einschlag: eine durchschlagene Wand meldet auch das Austrittsloch auf der Rueckseite") {
    const auto werte = ohneSoldaten();
    const float dicke = schiessstand::DUENNE_WAND;
    Karte karte = baueLeereKarte();
    karte.bloecke.push_back(wand({0.0f, 1.5f, 10.0f}, {4.0f, 3.0f, dicke}));

    // Panzerbrechende Munition schlaegt die duenne Wand durch.
    Spiel spiel(karte, werte, 1, bauMitTeil(*werte, "armor_piercing"));
    REQUIRE(spiel.waffe().durchschlag >= dicke);
    const std::vector<Ereignis> alle = schuss(spiel, {0.0f, 1.6f, 10.0f});
    const std::vector<Ereignis> ein = nur(alle, EreignisArt::Einschlag);
    const std::vector<Ereignis> aus = nur(alle, EreignisArt::Austritt);
    // Hinter der Wand fliegt die Kugel weiter (bis in den Boden): Der erste Einschlag ist die Wand.
    REQUIRE(!ein.empty());
    REQUIRE(aus.size() == 1);
    CHECK(ein[0].ort.z == doctest::Approx(10.0f - 0.5f * dicke).epsilon(0.002));
    CHECK(aus[0].ort.z == doctest::Approx(10.0f + 0.5f * dicke).epsilon(0.002));
    CHECK(aus[0].richtung.z > 0.99f);
    // Gleiche Stelle der Wand, nur auf der anderen Seite.
    CHECK(aus[0].ort.x == doctest::Approx(ein[0].ort.x).epsilon(0.01));
    CHECK(aus[0].ort.y == doctest::Approx(ein[0].ort.y).epsilon(0.01));

    // Normale Munition: Die duenne Wand haelt, also kein Austrittsloch.
    Spiel normal(karte, werte, 1);
    const std::vector<Ereignis> alleNormal = schuss(normal, {0.0f, 1.6f, 10.0f});
    CHECK(nur(alleNormal, EreignisArt::Einschlag).size() == 1);
    CHECK(nur(alleNormal, EreignisArt::Austritt).empty());
}

TEST_CASE("Gelaender: Kugeln und Laser fliegen durch, aber der Spieler bleibt gestoppt und kann klettern") {
    const auto werte = ohneSoldaten();
    Karte karte = baueLeereKarte();
    // Offenes Gelaender bei z = 3 m (1 m hoch, 8 cm dick) und dahinter eine feste Wand bei z = 10 m.
    Block gelaender;
    gelaender.mitte = {0.0f, 0.5f, 3.0f};
    gelaender.groesse = {6.0f, 1.0f, 0.08f};
    gelaender.art = BlockArt::Gelaender;
    karte.bloecke.push_back(gelaender);
    karte.bloecke.push_back(wand({0.0f, 2.0f, 10.0f}, {6.0f, 4.0f, 0.5f}));

    // 1. Schuss mit Laser schraeg durch das Gelaender (auf y = 0,5 m am Gelaender) trifft erst die Wand dahinter.
    Spiel spiel(karte, werte, 1, bauMitTeil(*werte, "laser"));
    const std::vector<Ereignis> einschlaege = nur(schuss(spiel, {0.0f, 0.5f, 3.0f}), EreignisArt::Einschlag);
    REQUIRE(einschlaege.size() == 1);
    CHECK(einschlaege[0].ort.z > 4.0f);
    CHECK(spiel.zustand().waffe.laserAn);
    CHECK(spiel.zustand().waffe.laserEnde.z > 4.0f);

    // 2. Laufender Spieler stoesst weiter am Gelaender an und faellt nicht hindurch.
    Spiel laeufer(karte, werte, 1);
    laufe(laeufer, TASTE_VOR, sekunden(2.0f), 0.0f, 0.0f);
    CHECK(laeufer.zustand().spieler.ort.z < 2.96f);

    // 3. Klettern auf das Gelaender (aus kurzem Anlauf-Abstand davor) funktioniert weiter.
    Karte kletterKarte = karte;
    kletterKarte.spielerStart = {0.0f, 0.0f, 2.45f};
    Spiel kletterer(kletterKarte, werte, 1);
    laufe(kletterer, 0, 2);
    kletterer.schritt({TASTE_VOR | TASTE_SPRINGEN, 0.0f, 0.0f});
    CHECK(kletterer.zustand().spieler.klettert);

    // 4. Echte Rohrbruecke auf dem Industriegelaende: Schuss und Laser durch das Sued-Gelaender
    //    (z = -26,25 m, y = 5,2..6,2 m) bleiben nicht am Gelaender haengen, sondern fliegen frei in den Hof.
    Karte brueckenKarte = baueIndustriegelaende();
    brueckenKarte.spielerStart = {22.0f, 5.2f, -27.0f};
    brueckenKarte.spielerStartGier = 0.0f;
    Spiel industrie(brueckenKarte, werte, 1, bauMitTeil(*werte, "laser"));
    const std::vector<Ereignis> brueckeEin = nur(schuss(industrie, {22.0f, 6.0f, -26.25f}), EreignisArt::Einschlag);
    REQUIRE(brueckeEin.size() == 1);
    CHECK(brueckeEin[0].ort.z > -25.0f);
    CHECK(industrie.zustand().waffe.laserAn);
    CHECK(industrie.zustand().waffe.laserEnde.z > -25.0f);
}
