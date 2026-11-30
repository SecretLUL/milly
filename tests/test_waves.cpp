// Tests für M3: Wellen-Modus, Gegner-KI, Panzerung, Messer, Granaten, Fässer.
// Sie rechnen mit den echten Werte-Dateien (config\*.toml) und prüfen die dort
// eingetragenen Zahlen im laufenden Spielkern nach.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"

#include <cmath>

using namespace milly;
using namespace testhilfe;

namespace {

// Leere Fläche (80 x 80 m) im Wellen-Modus, ohne automatische Wellen.
// Der Spieler steht im Nullpunkt und schaut nach +Z.
Karte wellenKarte(std::vector<Block> zusatz = {}) {
    Karte k = baueLeereKarte();
    k.wellen = true;
    for (const Block& b : zusatz) k.bloecke.push_back(b);
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return k;
}

std::unique_ptr<Spiel> neuesSpiel(Karte karte, std::shared_ptr<const Werte> werte = nullptr, Bau bau = {}) {
    auto spiel = std::make_unique<Spiel>(std::move(karte), werte ? werte : ladeTestWerte(), 7, bau);
    spiel->stoppeWellen();
    return spiel;
}

template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(Aenderung aenderung) {
    Werte w = *ladeTestWerte();
    aenderung(w);
    return std::make_shared<const Werte>(w);
}

// Takte, bis der Gegner den Spieler entdeckt hat (-1 = gar nicht).
int takteBisEntdeckt(Spiel& spiel, int gegner, int maxTakte, std::uint32_t tasten = 0) {
    for (int t = 0; t < maxTakte; ++t) {
        spiel.schritt({tasten, 0.0f, 0.0f});
        if (spiel.gegnerImKampf(gegner)) return t + 1;
    }
    return -1;
}

Bau bauMit(const Werte& werte, const std::string& text) {
    Bau bau = bauAusText(text);
    bereinige(bau, werte);
    REQUIRE_FALSE(bau.leer());
    return bau;
}

} // namespace

TEST_CASE("Wellen: Ausrüstung zu Beginn der Runde laut Werte-Dateien") {
    const auto werte = ladeTestWerte();
    Spiel spiel(baueIndustriegelaende(), werte, 1);
    const SpielerZustand& s = spiel.zustand().spieler;
    CHECK(s.panzerung == doctest::Approx(werte->panzer.platten * werte->panzer.punkteProPlatte));
    CHECK(s.gesundheit == doctest::Approx(werte->spieler.gesundheitMax));
    CHECK(s.ersatzPlatten == werte->panzer.ersatzStart);
    CHECK(s.splitterGranaten == 2);
    CHECK(s.taktischeGranaten == 2);
    CHECK(spiel.zustand().waffe.reserve == spiel.waffe().magazin * spiel.waffe().reserveMagazine);
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Vorbereitung);
    CHECK(spiel.zustand().wellen.rest == doctest::Approx(20.0f));
    CHECK(spiel.zustand().faesser.size() == 14);
    MESSAGE("Deckungspunkte auf dem Industriegelände: " << spiel.deckungspunkte());
    CHECK(spiel.deckungspunkte() > 150);
    // Außerhalb des Wellen-Modus bleibt alles wie in M1 und M2.
    Spiel testmap(baueTestkarte(), werte, 1);
    CHECK(testmap.zustand().spieler.panzerung == 0.0f);
    CHECK(testmap.zustand().waffe.reserve == -1);
}

TEST_CASE("Wellen: Nach der Vorbereitung kommt Welle 1 mit 8 Gegnern, außer Sicht und weit weg") {
    const auto werte = ladeTestWerte();
    Spiel spiel(baueIndustriegelaende(), werte, 3);
    laufe(spiel, 0, sekunden(werte->wellen.vorbereitung) + 2);
    const WellenZustand& w = spiel.zustand().wellen;
    REQUIRE(w.phase == WellenPhase::Kampf);
    CHECK(w.welle == 1);
    CHECK(w.gesamt == 8);
    // Nach 15 s sind alle 8 erschienen (höchstens 12 gleichzeitig), alle weit weg vom Spieler.
    int hoechstens = 0;
    for (int t = 0; t < sekunden(15.0f); ++t) {
        spiel.schritt({});
        hoechstens = std::max(hoechstens, spiel.lebendeSoldaten());
    }
    CHECK(hoechstens == 8);
    CHECK(spiel.lebendeSoldaten() == 8);
    for (const SoldatZustand& g : spiel.zustand().soldaten) CHECK(g.typ == GegnerTyp::Soldat);
}

TEST_CASE("Wellen: Zusammensetzung (Stürmer ab Welle 2, Gepanzerte ab Welle 4, Welle 10 hat 35)") {
    // Alle Gegner einer Welle gleichzeitig zulassen, damit man sie zählen kann (ohne Boss-Welle für die Formelprüfung).
    const auto werte = werteMit([](Werte& w) {
        w.wellen.gleichzeitig = w.wellen.gleichzeitigSpaet = 64;
        w.bossWelle.abWelle = 1000;
    });
    auto zaehle = [&](int welle, int* stuermer, int* gepanzerte) {
        Spiel spiel(baueIndustriegelaende(), werte, 5);
        spiel.setzeUnverwundbar(true); // nur Gegner-Zusammensetzung zählen, auch wenn die KI aggressiv angreift
        spiel.starteWelle(welle);
        *stuermer = *gepanzerte = 0;
        laufe(spiel, 0, sekunden(60.0f));
        for (const SoldatZustand& g : spiel.zustand().soldaten) {
            *stuermer += g.typ == GegnerTyp::Stuermer ? 1 : 0;
            *gepanzerte += g.typ == GegnerTyp::Gepanzerter ? 1 : 0;
        }
        return spiel.zustand().wellen.gesamt;
    };
    int st = 0, gp = 0;
    CHECK(zaehle(1, &st, &gp) == 8);
    CHECK(st == 0);
    CHECK(gp == 0);
    CHECK(zaehle(2, &st, &gp) == 11);
    CHECK(st == static_cast<int>(std::lround(11.0f * werte->wellen.stuermerAnteil)));
    CHECK(gp == 0);
    CHECK(zaehle(4, &st, &gp) == 17);
    CHECK(gp == 1);
    CHECK(zaehle(7, &st, &gp) == 26);
    CHECK(gp == 2);
    CHECK(zaehle(10, &st, &gp) == 35);
    CHECK(gp == 3);
}

TEST_CASE("Gegner-KI: Entdecken dauert je nach Entfernung, Ducken und Laser unterschiedlich lange") {
    const auto werte = ladeTestWerte();
    // Gegner auf 10 m, schaut den Spieler an: ca. 0,25 s.
    auto messe = [&](float entfernung, std::uint32_t tasten, const Bau& bau = {}) {
        auto spiel = neuesSpiel(wellenKarte(), werte, bau);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, entfernung}, PI);
        REQUIRE(g >= 0);
        return takteBisEntdeckt(*spiel, g, sekunden(10.0f), tasten);
    };
    const int nah = messe(10.0f, 0);
    const int fern = messe(35.0f, 0);
    const int nahGeduckt = messe(10.0f, TASTE_DUCKEN);
    CAPTURE(nah);
    CAPTURE(fern);
    CAPTURE(nahGeduckt);
    // 0,25 s mal 1,3 (der Spieler steht still) = 0,33 s = 20 Takte
    CHECK(nah == doctest::Approx(sekunden(0.25f * 1.3f)).epsilon(0.15));
    CHECK(fern > 2 * nah);
    CHECK(nahGeduckt > nah);
    // Mit Laser geht es schneller.
    const Bau laser = bauMit(*werte, "seitenschiene=laser");
    const int mitLaser = messe(30.0f, TASTE_ZIELEN, laser);
    const int ohneLaser = messe(30.0f, TASTE_ZIELEN);
    CAPTURE(mitLaser);
    CAPTURE(ohneLaser);
    CHECK(mitLaser < ohneLaser);
    CHECK(mitLaser == doctest::Approx(ohneLaser / werte->wahrnehmung.laserFaktor).epsilon(0.15));
}

TEST_CASE("Gegner-KI: Ein Gegner, der wegschaut oder hinter einer Wand steht, entdeckt nichts") {
    // Hinter dem Rücken (Gegner schaut weg) und weiter als der Nahbereich.
    auto spiel = neuesSpiel(wellenKarte());
    const int weg = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 15.0f}, 0.0f);
    CHECK(takteBisEntdeckt(*spiel, weg, sekunden(3.0f)) == -1);
    // Hinter einer Wand.
    auto mitWand = neuesSpiel(wellenKarte({wand({0.0f, 1.5f, 6.0f}, {6.0f, 3.0f, 0.4f})}));
    const int dahinter = mitWand->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 12.0f}, PI);
    CHECK(takteBisEntdeckt(*mitWand, dahinter, sekunden(3.0f)) == -1);
}

TEST_CASE("Gegner-KI: Schüsse ohne Schalldämpfer hört man weit, mit Schalldämpfer nur aus der Nähe") {
    const auto werte = ladeTestWerte();
    auto hoertSchuss = [&](float entfernung, const Bau& bau) {
        // Gegner hinter dem Spieler (schaut weg), damit er nur hören kann.
        auto spiel = neuesSpiel(wellenKarte(), werte, bau);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, -entfernung}, PI);
        laufe(*spiel, 0, 5);
        spiel->schritt({TASTE_FEUERN, 0.0f, 0.0f});
        spiel->schritt({0, 0.0f, 0.0f});
        return spiel->gegnerImKampf(g);
    };
    const Bau nackt;
    const Bau gedaempft = bauMit(*werte, "muendung=schalldaempfer");
    const float laut = werte->wahrnehmung.hoerweiteSchuss;
    CHECK(hoertSchuss(35.0f, nackt));
    CHECK(hoertSchuss(laut * 0.9f, nackt));
    CHECK_FALSE(hoertSchuss(35.0f, gedaempft));
    CHECK(hoertSchuss(8.0f, gedaempft));
    // Mit Schalldämpfer hört man den Schuss auf ca. 15 m (siehe Festlegungen für M3).
    Spiel probe(wellenKarte(), werte, 1, gedaempft);
    const float hoerweite = laut * probe.waffe().lautstaerke;
    MESSAGE("Hörweite mit Schalldämpfer: " << hoerweite << " m");
    CHECK(hoerweite == doctest::Approx(15.0f).epsilon(0.05));
}

TEST_CASE("Gegner-KI: Rauch verdeckt die Sicht") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(wellenKarte(), werte);
    spiel->setzeTaktischeGranate(GRANATE_RAUCH);
    // Rauchgranate 6 m vor den Spieler werfen (kurz halten, nach unten werfen).
    for (int t = 0; t < 3; ++t) spiel->schritt({TASTE_TAKTISCH, 0.0f, -0.6f});
    laufe(*spiel, 0, sekunden(werte->handgranate.zuender + werte->rauch.aufbau + 0.5f), 0.0f, -0.6f);
    REQUIRE(spiel->zustand().rauch.size() == 1);
    const Vec3 wolke = spiel->zustand().rauch[0].ort;
    MESSAGE("Rauchwolke bei z = " << wolke.z);
    // Gegner auf der anderen Seite der Wolke, schaut den Spieler an.
    const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, wolke.z + 8.0f}, PI);
    CHECK(takteBisEntdeckt(*spiel, g, sekunden(5.0f)) == -1);
    // Nach dem Rauch sieht er wieder.
    CHECK(takteBisEntdeckt(*spiel, g, sekunden(werte->rauch.dauer)) > 0);
}

TEST_CASE("Panzerung: fängt Schaden zuerst ab, Platten lassen sich einsetzen") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(wellenKarte(), werte);
    const SpielerZustand& s = spiel->zustand().spieler;
    // Die Zahlen kommen aus config\player.toml (seit dem 25.11.2026: 150 Gesundheit, 3 Platten zu je 60).
    const float proPlatte = werte->panzer.punkteProPlatte;
    const float voll = static_cast<float>(werte->panzer.platten) * proPlatte;
    const float gesund = werte->spieler.gesundheitMax;
    REQUIRE(proPlatte > 10.0f);
    spiel->schadeSpieler(proPlatte + 10.0f, {0.0f, 0.0f, 10.0f});
    CHECK(s.panzerung == doctest::Approx(voll - proPlatte - 10.0f));
    CHECK(s.gesundheit == doctest::Approx(gesund));
    CHECK(zaehle(*spiel, EreignisArt::PlatteBruch) == 1); // etwas mehr als eine Platte: eine ist kaputt
    spiel->schadeSpieler(s.panzerung + 30.0f, {0.0f, 0.0f, 10.0f});
    CHECK(s.panzerung == doctest::Approx(0.0f));
    CHECK(s.gesundheit == doctest::Approx(gesund - 30.0f));
    // Platte 1: beim Einsetzen kann man nicht schießen, aber Sprinten bricht es nicht mehr ab (Ammar, 23.11.2026).
    const int ersatz = s.ersatzPlatten;
    const int munition = spiel->zustand().waffe.munition;
    laufe(*spiel, TASTE_PLATTE | TASTE_FEUERN, 20);
    CHECK(spiel->zustand().waffe.munition == munition);
    CHECK(s.plattenAnteil > 0.0f);
    laufe(*spiel, TASTE_VOR | TASTE_SPRINTEN, sekunden(werte->panzer.einsetzenDauer));
    CHECK(s.panzerung == doctest::Approx(proPlatte));
    CHECK(s.ersatzPlatten == ersatz - 1);
    CHECK(s.plattenAnteil == 0.0f);
    // Platte 2: auch mitten aus dem Sprint heraus lässt sich eine neue Platte starten und fertig einsetzen.
    laufe(*spiel, TASTE_VOR | TASTE_SPRINTEN, 15);
    laufe(*spiel, TASTE_VOR | TASTE_SPRINTEN | TASTE_PLATTE, sekunden(werte->panzer.einsetzenDauer) + 2);
    CHECK(s.panzerung == doctest::Approx(2.0f * proPlatte));
    CHECK(s.ersatzPlatten == ersatz - 2);
}

TEST_CASE("Messer: von hinten sofort tödlich, von vorn 150 Schaden, Ausfallschritt bis 3 m") {
    const auto werte = ladeTestWerte();
    // Von hinten: Gegner schaut vom Spieler weg (nach +Z), steht 1,5 m vor ihm.
    {
        auto spiel = neuesSpiel(wellenKarte(), werte);
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 1.5f}, 0.0f);
        laufe(*spiel, 0, 2);
        laufe(*spiel, TASTE_MESSER, 1);
        laufe(*spiel, 0, sekunden(werte->messer.dauer) + 2);
        CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
    }
    // Von vorn: Gepanzerter bekommt 150 x Panzerfaktor.
    {
        auto spiel = neuesSpiel(wellenKarte(), werte);
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 1.5f}, PI);
        laufe(*spiel, 0, 2);
        laufe(*spiel, TASTE_MESSER, 1);
        laufe(*spiel, 0, sekunden(werte->messer.dauer) + 2);
        const SoldatZustand& gz = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
        CHECK(gz.lebt);
        CHECK(gz.gesundheit ==
              doctest::Approx(werte->gepanzerter.gesundheit - werte->messer.schaden * werte->gepanzerter.panzerFaktor));
    }
    // Ausfallschritt: Gegner 2,8 m entfernt (außerhalb der 2 m), wird trotzdem getroffen.
    {
        auto spiel = neuesSpiel(wellenKarte(), werte);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 2.8f}, PI);
        laufe(*spiel, 0, 2);
        const float vorher = spiel->zustand().spieler.ort.z;
        laufe(*spiel, TASTE_MESSER, 1);
        laufe(*spiel, 0, sekunden(werte->messer.dauer) + 2);
        CHECK(spiel->zustand().spieler.ort.z > vorher + 0.5f);
        CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt); // 150 > 100
    }
}

TEST_CASE("Granaten: Zünder läuft ab dem Drücken, Splitter tötet in der Nähe, zu lange halten ist gefährlich") {
    const auto werte = ladeTestWerte();
    {
        auto spiel = neuesSpiel(wellenKarte(), werte);
        // Gegner in einer Reihe vor dem Spieler (schauen weg); Granate kurz halten und werfen.
        std::vector<int> gegner;
        for (float z = 6.0f; z <= 18.0f; z += 2.0f) gegner.push_back(spiel->setzeGegner(GegnerTyp::Soldat, {0.6f, 0.0f, z}, 0.0f));
        const float neigung = -0.05f;
        laufe(*spiel, TASTE_GRANATE, sekunden(1.0f), 0.0f, neigung);
        CHECK(spiel->zustand().spieler.splitterGranaten == 1);
        CHECK(spiel->zustand().granaten.empty());
        spiel->schritt({0, 0.0f, neigung});
        REQUIRE(spiel->zustand().granaten.size() == 1);
        // Explodiert nach dem Rest des Zünders (3 s - 1 s gehalten).
        int explodiertNach = -1;
        for (int t = 0; t < sekunden(5.0f); ++t) {
            spiel->schritt({0, 0.0f, neigung});
            if (zaehle(*spiel, EreignisArt::Explosion) > 0) {
                explodiertNach = t + 1;
                break;
            }
        }
        CHECK(explodiertNach == doctest::Approx(sekunden(werte->handgranate.zuender - 1.0f)).epsilon(0.05));
        const Explosion& e = spiel->zustand().explosionen.back();
        MESSAGE("Explosion bei z = " << e.ort.z);
        CHECK(e.radius == doctest::Approx(werte->splitter.radius));
        // Wer nah dran stand (unter 2 m), ist tot; wer weit weg stand (über 7 m), lebt.
        for (int g : gegner) {
            const SoldatZustand& gz = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
            const float d = laenge(gz.figur.pos + Vec3{0.0f, 0.9f, 0.0f} - e.ort);
            CAPTURE(d);
            if (d < 2.0f) CHECK_FALSE(gz.lebt);
            if (d > werte->splitter.radius) CHECK(gz.lebt);
        }
    }
    {
        // Zu lange gehalten: geht in der Hand los, der Spieler bekommt seinen Anteil.
        auto spiel = neuesSpiel(wellenKarte(), werte);
        laufe(*spiel, TASTE_GRANATE, sekunden(werte->handgranate.zuender) + 2);
        CHECK(spiel->zustand().explosionen.size() == 1);
        const SpielerZustand& s = spiel->zustand().spieler;
        const float vorher = static_cast<float>(werte->panzer.platten) * werte->panzer.punkteProPlatte +
                             werte->spieler.gesundheitMax;
        CHECK(s.panzerung + s.gesundheit < vorher - 50.0f);
    }
}

TEST_CASE("Granaten: Blendgranate macht Gegner blind, sie schießen nicht") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(wellenKarte(), werte);
    spiel->setzeTaktischeGranate(GRANATE_BLEND);
    const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 9.0f}, PI);
    laufe(*spiel, TASTE_TAKTISCH, 3, 0.0f, -0.25f);
    laufe(*spiel, 0, 1, 0.0f, -0.25f);                                     // loslassen: werfen
    laufe(*spiel, 0, sekunden(werte->handgranate.zuender) + 2, PI, 0.0f); // Spieler schaut weg
    REQUIRE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].geblendet > 0.0f);
    CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(g)].geblendet > werte->blend.blindDauer - 0.5f);
    // Der Spieler hat weggeschaut: kaum geblendet.
    CHECK(spiel->zustand().anzeige.blendung < 0.5f * werte->blend.spielerDauer);
    // Während er blind ist, schießt er nicht, obwohl der Spieler vor ihm steht.
    const float gesundheit = spiel->zustand().spieler.gesundheit + spiel->zustand().spieler.panzerung;
    laufe(*spiel, 0, sekunden(werte->blend.blindDauer - 1.0f), PI, 0.0f);
    CHECK(spiel->zustand().spieler.gesundheit + spiel->zustand().spieler.panzerung == doctest::Approx(gesundheit));
}

TEST_CASE("Fässer: explodieren nach 3 Treffern, Kettenreaktion, Schaden an Gegnern") {
    const auto werte = ladeTestWerte();
    Karte karte = wellenKarte();
    karte.faesser = {{0.0f, 0.0f, 12.0f}, {2.5f, 0.0f, 12.0f}};
    auto spiel = neuesSpiel(karte, werte);
    const int g = spiel->setzeGegner(GegnerTyp::Soldat, {4.0f, 0.0f, 13.0f}, PI);
    const Vec3 fass{0.0f, 0.45f, 12.0f};
    int schuesse = 0;
    while (spiel->zustand().faesser[0].steht && schuesse < 6) {
        const Blick blick = zieleAuf(*spiel, fass);
        laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 25, blick.gier, blick.neigung);
        spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        ++schuesse;
        laufe(*spiel, TASTE_ZIELEN, 2, blick.gier, blick.neigung);
    }
    CHECK(schuesse == 3);
    CHECK_FALSE(spiel->zustand().faesser[0].steht);
    laufe(*spiel, 0, sekunden(werte->fass.kettenVerzoegerung) + 3);
    CHECK_FALSE(spiel->zustand().faesser[1].steht);
    CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
}

TEST_CASE("Gepanzerter: Helm hält Kopftreffer ab und fliegt dann weg") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(wellenKarte(), werte);
    const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 12.0f}, 0.0f);
    const SoldatZustand& gz = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
    REQUIRE(gz.helm);
    int kopfschuesse = 0;
    while (gz.helm && kopfschuesse < 10) {
        const FigurPose pose = berechnePose(gz.figur);
        const Vec3 kopf = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Kopf)].welt, {0.0f, 0.0f, 0.0f});
        const Blick blick = zieleAuf(*spiel, kopf);
        laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 30, blick.gier, blick.neigung);
        spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        ++kopfschuesse;
        laufe(*spiel, TASTE_ZIELEN, 2, blick.gier, blick.neigung);
    }
    MESSAGE("Kopfschüsse, bis der Helm wegfliegt: " << kopfschuesse);
    CHECK_FALSE(gz.helm);
    CHECK(gz.gesundheit == doctest::Approx(werte->gepanzerter.gesundheit)); // der Helm hat alles abgefangen
    CHECK(spiel->zustand().helme.size() == 1);
}

TEST_CASE("Munition: begrenzte Reserve im Wellen-Modus, die Pause füllt auf") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(wellenKarte(), werte);
    const int magazin = spiel->waffe().magazin;
    const WaffenZustand& wz = spiel->zustand().waffe;
    REQUIRE(wz.reserve == magazin * 5);
    // Ein paar Schuss abgeben, nachladen: Die Reserve sinkt um genau so viele.
    laufe(*spiel, TASTE_FEUERN, 10, 0.0f, 0.5f);
    const int verschossen = magazin - wz.munition;
    laufe(*spiel, TASTE_NACHLADEN, 1, 0.0f, 0.5f);
    laufe(*spiel, 0, sekunden(spiel->waffe().nachladezeit) + 2, 0.0f, 0.5f);
    // Im Lauf steckte noch eine Patrone: Sie zählt mit (M5a), dafür kommt eine mehr aus der Reserve.
    CHECK(wz.munition == magazin + 1);
    CHECK(wz.reserve == magazin * 5 - verschossen - 1);
    // Alles leerschießen: Am Ende ist nichts mehr da, Nachladen geht nicht mehr.
    for (int i = 0; i < 20 && (wz.reserve > 0 || wz.munition > 0); ++i) {
        laufe(*spiel, TASTE_FEUERN, sekunden(4.0f), 0.0f, 0.5f);
        laufe(*spiel, 0, sekunden(spiel->waffe().nachladezeit) + 2, 0.0f, 0.5f);
    }
    CHECK(wz.reserve == 0);
    CHECK(wz.munition == 0);
    CHECK_FALSE(wz.laedtNach);
}

TEST_CASE("Wellen: Pause füllt auf, nach Welle 5 gibt es Bonus-XP, Tod beendet die Runde") {
    Werte w = *ladeTestWerte();
    // Hier zählt nur die Bonus-XP des Zwischenziels: Serien und Medaillen (M5a) bringen nichts.
    w.serien = SerienWerte{};       // alle Bonus-XP 0
    w.medaillen = MedaillenWerte{}; // alle Bonus-XP 0
    w.wellen.gegnerStart = 1;
    w.wellen.gegnerProWelle = 0;
    w.wellen.stuermerAbWelle = 1000;
    w.wellen.gepanzerteAbWelle = 1000;
    const auto werte = std::make_shared<const Werte>(w);
    Spiel spiel(baueIndustriegelaende(), werte, 11);
    spiel.setzeUnverwundbar(true);
    spiel.starteWelle(5);
    laufe(spiel, 0, sekunden(3.0f));
    REQUIRE(spiel.lebendeSoldaten() == 1);
    spiel.schadeSpieler(40.0f, {0.0f, 0.0f, 0.0f}); // unverwundbar: nichts passiert
    CHECK(spiel.zustand().spieler.panzerung ==
          doctest::Approx(static_cast<float>(werte->panzer.platten) * werte->panzer.punkteProPlatte));
    // Den einzigen Gegner besiegen (Granatwerfer wäre zu umständlich: direkt über die Testschnittstelle).
    const int xpVorher = spiel.zustand().anzeige.xpGesamt;
    for (std::size_t i = 0; i < spiel.zustand().soldaten.size(); ++i) {
        if (!spiel.zustand().soldaten[i].lebt) continue;
        const Vec3 ort = spiel.zustand().soldaten[i].figur.pos;
        spiel.versetzeSpieler(ort + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
    }
    laufe(spiel, 0, 2);
    laufe(spiel, TASTE_MESSER, 1);
    laufe(spiel, 0, sekunden(1.0f));
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Pause);
    CHECK(spiel.zustand().anzeige.xpGesamt == xpVorher + w.soldat.xpKill + w.wellen.bonusXp);
    // Pause vorbei: Welle 6.
    laufe(spiel, 0, sekunden(w.wellen.pause) + 2);
    CHECK(spiel.zustand().wellen.welle == 6);
    // Tod: Die Runde ist vorbei, kein Neustart.
    spiel.setzeUnverwundbar(false);
    spiel.schadeSpieler(1000.0f, {0.0f, 0.0f, 0.0f});
    laufe(spiel, 0, sekunden(5.0f));
    CHECK(spiel.zustand().spieler.tot);
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Ende);
}

TEST_CASE("Gegner-KI: Soldaten im Kampf suchen Deckung, Stürmer rennen heran") {
    const auto werte = ladeTestWerte();
    // Ein paar Kisten als Deckung.
    std::vector<Block> kisten;
    for (int i = -2; i <= 2; ++i) kisten.push_back(wand({6.0f * static_cast<float>(i), 0.6f, 18.0f}, {2.0f, 1.2f, 1.0f}));
    auto spiel = neuesSpiel(wellenKarte(kisten), werte);
    spiel->setzeUnverwundbar(true);
    const int soldat = spiel->setzeGegner(GegnerTyp::Soldat, {1.0f, 0.0f, 25.0f}, PI);
    const int stuermer = spiel->setzeGegner(GegnerTyp::Stuermer, {-8.0f, 0.0f, 30.0f}, PI);
    bool warInDeckung = false;
    float stuermerNaechster = 100.0f;
    for (int t = 0; t < sekunden(12.0f); ++t) {
        spiel->schritt({});
        warInDeckung = warInDeckung || spiel->gegnerInDeckung(soldat);
        const Vec3 p = spiel->zustand().soldaten[static_cast<std::size_t>(stuermer)].figur.pos;
        stuermerNaechster = std::min(stuermerNaechster, std::hypot(p.x, p.z));
    }
    CHECK(spiel->gegnerImKampf(soldat));
    CHECK(warInDeckung);
    CHECK(stuermerNaechster < 5.0f);
}

TEST_CASE("Gegner-KI: Wer sich lange versteckt, bekommt eine Granate") {
    const auto werte = ladeTestWerte();
    // Der Spieler steht hinter einer hohen Mauer; der Gegner hat Kisten als Deckung
    // und weiß nach einem Schuss, wo der Spieler ist.
    auto spiel = neuesSpiel(wellenKarte({wand({0.0f, 1.5f, 3.0f}, {8.0f, 3.0f, 0.4f}),
                                         wand({0.0f, 0.6f, 17.0f}, {4.0f, 1.2f, 1.0f})}),
                           werte);
    spiel->setzeUnverwundbar(true);
    const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 20.0f}, PI);
    laufe(*spiel, 0, 2);
    // Ein Schuss verrät den Spieler.
    spiel->schritt({TASTE_FEUERN, 0.0f, 0.3f});
    REQUIRE(spiel->gegnerImKampf(g));
    int wurf = -1;
    for (int t = 0; t < sekunden(20.0f); ++t) {
        spiel->schritt({});
        if (zaehle(*spiel, EreignisArt::GranateWurf) > 0) {
            wurf = t;
            break;
        }
    }
    MESSAGE("Granate nach " << wurf / 60.0 << " s");
    // Er wirft erst, wenn er den Spieler eine Weile nicht gesehen hat (versteckt = 5 s).
    CHECK(wurf >= sekunden(werte->gegnerGranate.versteckt) - 10);
    CHECK(wurf < sekunden(werte->gegnerGranate.versteckt + 6.0f));
    REQUIRE(spiel->zustand().granaten.size() == 1);
    CHECK(spiel->zustand().granaten[0].vomGegner);
}

TEST_CASE("Gegner-KI: Nach 60 s ohne Kontakt erfahren alle, wo der Spieler ist") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(wellenKarte({wand({0.0f, 1.5f, 4.0f}, {8.0f, 3.0f, 0.4f})}), werte);
    const int g = spiel->setzeGegner(GegnerTyp::Soldat, {20.0f, 0.0f, 30.0f}, 0.0f);
    laufe(*spiel, 0, sekunden(werte->wahrnehmung.kontaktNach - 1.0f));
    CHECK_FALSE(spiel->gegnerImKampf(g));
    const Vec3 vorher = spiel->zustand().soldaten[static_cast<std::size_t>(g)].figur.pos;
    laufe(*spiel, 0, sekunden(6.0f));
    const Vec3 nachher = spiel->zustand().soldaten[static_cast<std::size_t>(g)].figur.pos;
    // Er läuft jetzt auf den Spieler zu.
    CHECK(std::hypot(nachher.x, nachher.z) < std::hypot(vorher.x, vorher.z) - 5.0f);
}

TEST_CASE("Wellen: Der Bot kämpft, und seine Aufnahme läuft beim Abspielen exakt gleich ab") {
    const auto werte = ladeTestWerte();
    const int takte = 60 * 50; // 20 s Vorbereitung, dann 30 s Kampf
    const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 3, takte, "wellen");
    CHECK(aufnahme.szene == "wellen");
    CHECK(aufnahme == erzeugeKampfAufnahme(werte, 3, takte, "wellen")); // gleiche Saat, gleiche Aufnahme
    auto spiele = [&](int* kills) {
        Spiel spiel(baueIndustriegelaende(), werte, aufnahme.saat, loadoutAusText(aufnahme.bau));
        for (int t = 0; t < takte; ++t) spiel.schritt(aufnahme.fuerTakt(static_cast<std::size_t>(t)));
        *kills = spiel.zustand().anzeige.kills;
        return spiel.pruefsumme();
    };
    int killsA = 0, killsB = 0;
    const std::uint64_t a = spiele(&killsA);
    const std::uint64_t b = spiele(&killsB);
    MESSAGE("Kills des Bots in 30 s Kampf: " << killsA);
    CHECK(a == b);
    CHECK(killsA == killsB);
    CHECK(killsA > 0);
}

TEST_CASE("Wellen: Neue Gegner erscheinen weit weg und außer Sicht des Spielers") {
    const auto werte = ladeTestWerte();
    Spiel spiel(baueIndustriegelaende(), werte, 21);
    spiel.setzeUnverwundbar(true);
    spiel.starteWelle(3);
    std::size_t bekannt = 0;
    int geprueft = 0;
    for (int t = 0; t < sekunden(30.0f); ++t) {
        spiel.schritt({});
        const auto& soldaten = spiel.zustand().soldaten;
        for (std::size_t i = bekannt; i < soldaten.size(); ++i) {
            // Gerade erschienen: Abstand und Sicht zum Spieler prüfen.
            const Vec3 ort = soldaten[i].figur.pos;
            const Vec3 spieler = spiel.zustand().spieler.ort;
            CAPTURE(ort.x);
            CAPTURE(ort.z);
            CHECK(std::hypot(ort.x - spieler.x, ort.z - spieler.z) >= werte->wellen.mindestabstand);
            CHECK_FALSE(spiel.sichtbarVomSpieler(ort + Vec3{0.0f, 1.6f, 0.0f}));
            ++geprueft;
        }
        bekannt = soldaten.size();
    }
    CHECK(geprueft == std::min(14, werte->wellen.gleichzeitig)); // Welle 3: 14 Gegner, höchstens 12 gleichzeitig
}

TEST_CASE("Gepanzerter: Körperpanzer halbiert den Schaden, panzerbrechende Munition wirkt voll") {
    const auto werte = ladeTestWerte();
    auto koerperTreffer = [&](const Bau& bau) {
        auto spiel = neuesSpiel(wellenKarte(), werte, bau);
        spiel->setzeUnverwundbar(true);
        // Er schaut weg: So trifft der Schuss die Brust von hinten, ohne Arme davor.
        const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 8.0f}, 0.0f);
        const SoldatZustand& gz = spiel->zustand().soldaten[static_cast<std::size_t>(g)];
        const FigurPose pose = berechnePose(gz.figur);
        const Vec3 brust = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Brust)].welt, {0.0f, 0.1f, 0.0f});
        const Blick blick = zieleAuf(*spiel, brust);
        laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 30, blick.gier, blick.neigung);
        const float vorher = gz.gesundheit;
        spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        return vorher - gz.gesundheit;
    };
    const float w = werte->sturmgewehr.schaden * werte->sturmgewehr.koerperFaktor;
    CHECK(koerperTreffer({}) == doctest::Approx(w * werte->gepanzerter.panzerFaktor));
    const Bau ap = bauMit(*werte, "munition=panzerbrechend");
    Spiel probe(wellenKarte(), werte, 1, ap);
    CHECK(koerperTreffer(ap) == doctest::Approx(probe.waffe().schaden * werte->sturmgewehr.koerperFaktor *
                                                werte->gepanzerter.panzerFaktor * probe.waffe().schadenGepanzertFaktor));
    CHECK(koerperTreffer(ap) == doctest::Approx(probe.waffe().schaden * werte->sturmgewehr.koerperFaktor)); // voller Schaden
}

TEST_CASE("Lampe: blendet Gegner im Lichtkegel bis 10 m, höchstens 2 s am Stück") {
    const auto werte = ladeTestWerte();
    const Bau lampe = bauMit(*werte, "seitenschiene=taschenlampe");
    auto spiel = neuesSpiel(wellenKarte(), werte, lampe);
    spiel->setzeUnverwundbar(true);
    const int nah = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 6.0f}, PI);
    const int fern = spiel->setzeGegner(GegnerTyp::Soldat, {0.6f, 0.0f, 16.0f}, PI);
    const Blick blick = zieleAuf(*spiel, {0.0f, 1.6f, 6.0f});
    laufe(*spiel, 0, 10, blick.gier, blick.neigung);
    CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(nah)].geblendet > 0.0f);
    CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(fern)].geblendet == 0.0f);
    laufe(*spiel, 0, sekunden(werte->wahrnehmung.lampeMax + 0.5f), blick.gier, blick.neigung);
    CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(nah)].geblendet == 0.0f);
}

TEST_CASE("Beute: Der Gepanzerte lässt eine Platte fallen, Drüberlaufen hebt sie auf") {
    const auto werte = ladeTestWerte();
    // Ein Gepanzerter 6 m vor dem Spieler, schaut weg; ein Stich von hinten tötet ihn.
    auto spiel = neuesSpiel(wellenKarte(), werte);
    const int g = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 6.0f}, 0.0f);
    spiel->versetzeSpieler({0.0f, 0.0f, 4.6f}, 0.0f);
    const int ersatz = spiel->zustand().spieler.ersatzPlatten;
    laufe(*spiel, 0, 2);
    laufe(*spiel, TASTE_MESSER, 1);
    laufe(*spiel, 0, sekunden(werte->messer.trefferNach) + 2);
    REQUIRE_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
    // Gleich nach dem Kill zurücktreten: Die Platte liegt neben dem Körper.
    spiel->versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    laufe(*spiel, 0, 2);
    const int aufgehobenSchon = spiel->zustand().spieler.ersatzPlatten - ersatz;
    std::vector<Beute> beute = spiel->zustand().beute;
    if (aufgehobenSchon == 0) {
        REQUIRE_FALSE(beute.empty());
        CHECK(beute.front().art == BEUTE_PLATTE);
        // Drüberlaufen
        spiel->versetzeSpieler(beute.front().ort, 0.0f);
        spiel->schritt({});
        CHECK(zaehle(*spiel, EreignisArt::Aufheben) == 1);
    }
    CHECK(spiel->zustand().spieler.ersatzPlatten == ersatz + 1);
}

TEST_CASE("Munition: Auch die Unterlauf-Waffe hat im Wellen-Modus eine begrenzte Reserve") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(wellenKarte(), werte, bauMit(*werte, "unterlauf=granatwerfer"));
    spiel->setzeUnverwundbar(true);
    const WaffenZustand& wz = spiel->zustand().waffe;
    REQUIRE(wz.unterlaufReserve == werte->munition.granatwerferReserve);
    laufe(*spiel, TASTE_UNTERLAUF, 1, 0.0f, -0.3f);
    laufe(*spiel, 0, 30, 0.0f, -0.3f);
    // Alle Granaten verschießen: jeweils klicken, dann nachladen lassen.
    for (int i = 0; i < 10; ++i) {
        laufe(*spiel, TASTE_FEUERN, 1, 0.0f, -0.3f);
        laufe(*spiel, 0, sekunden(werte->granatwerfer.nachladezeit + 1.0f), 0.0f, -0.3f);
    }
    CHECK(wz.unterlaufReserve == 0);
    CHECK(wz.unterlaufMunition == 0);
    CHECK_FALSE(wz.laedtNach);
}

TEST_CASE("Wellen: „Runde beenden“ aus dem Pause-Menü beendet die Runde sofort, ohne dass der Spieler stirbt") {
    Werte w = *ladeTestWerte();
    w.wellen.gegnerStart = 2;
    const auto werte = std::make_shared<const Werte>(w);
    Spiel spiel(baueIndustriegelaende(), werte, 11);
    spiel.setzeUnverwundbar(true);
    // Vor der Runde (Vorbereitung) geht es auch: Phase „Ende“, Welle bleibt 0.
    {
        Spiel frueh(baueIndustriegelaende(), werte, 11);
        REQUIRE(frueh.zustand().wellen.phase == WellenPhase::Vorbereitung);
        frueh.beendeRundeJetzt();
        CHECK(frueh.zustand().wellen.phase == WellenPhase::Ende);
        CHECK(frueh.zustand().wellen.welle == 0);
    }
    spiel.starteWelle(3);
    laufe(spiel, 0, sekunden(3.0f));
    REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Kampf);
    REQUIRE(spiel.lebendeSoldaten() >= 1);
    const float zeitVorher = spiel.zustand().wellen.zeit;
    const int xpVorher = spiel.zustand().anzeige.xpGesamt;

    spiel.beendeRundeJetzt();
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Ende);
    CHECK(spiel.zustand().wellen.welle == 3);
    CHECK_FALSE(spiel.zustand().spieler.tot);
    bool gemeldet = false;
    for (const Ereignis& e : spiel.ereignisse()) gemeldet = gemeldet || e.art == EreignisArt::RundeVorbei;
    CHECK(gemeldet);

    // Danach kommt nichts mehr nach: keine neue Welle, die Rundenzeit steht, XP bleiben.
    const int lebend = spiel.lebendeSoldaten();
    laufe(spiel, 0, sekunden(w.wellen.pause + w.wellen.vorbereitung + 5.0f));
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Ende);
    CHECK(spiel.zustand().wellen.welle == 3);
    CHECK(spiel.zustand().wellen.zeit == doctest::Approx(zeitVorher));
    CHECK(spiel.zustand().anzeige.xpGesamt == xpVorher);
    CHECK(spiel.lebendeSoldaten() <= lebend);

    // Ein zweiter Aufruf ändert nichts mehr (kein zweites Ereignis).
    laufe(spiel, 0, 1);
    spiel.beendeRundeJetzt();
    bool nochmal = false;
    for (const Ereignis& e : spiel.ereignisse()) nochmal = nochmal || e.art == EreignisArt::RundeVorbei;
    CHECK_FALSE(nochmal);
}

TEST_CASE("Gegner-KI: Steht der Spieler unerreichbar (Dach der Lagerhalle, Container), verteilen sich alle auf der Map") {
    // Ammar, 25.11.2026: In Welle 4 und Welle 6 blieben Gegner am Spawn stehen, wenn der Spieler auf dem Dach
    // der Lagerhalle stand (keine Lauffläche in 2 m Höhenabstand -> Zielsuche scheiterte).
    const Karte karte = baueIndustriegelaende();
    const auto werte = ladeTestWerte();
    auto imSpawn = [&](Vec3 p) {
        for (const Vec3& tor : karte.eingaenge) {
            if (std::hypot(p.x - tor.x, p.z - tor.z) < 6.0f) return true;
        }
        return false;
    };
    struct Fall {
        const char* name;
        int welle;
        Vec3 ort;
        bool schiessen;
    };
    const Fall faelle[] = {
        {"Welle 4, Dach der Lagerhalle, still", 4, {-4.0f, 9.0f, -27.0f}, false},
        {"Welle 4, Dach der Lagerhalle, Schuss", 4, {-4.0f, 9.0f, -27.0f}, true},
        {"Welle 6 (mit Sniper/Grenadier), Dach der Lagerhalle, still", 6, {-4.0f, 9.0f, -27.0f}, false},
        {"Welle 4, einzelner Container ohne Treppe, still", 4, {39.2f, 2.6f, -17.0f}, false},
    };
    for (const Fall& fall : faelle) {
        CAPTURE(fall.name);
        Spiel spiel(karte, werte, 17);
        spiel.setzeUnverwundbar(true);
        spiel.versetzeSpieler(fall.ort, 0.0f);
        spiel.starteWelle(fall.welle);
        // 35 s laufen lassen: Alle 12 gleichzeitigen Gegner erscheinen und verlassen die Spawn-Schleusen.
        for (int t = 0; t < sekunden(35.0f); ++t) {
            const std::uint32_t taste = (fall.schiessen && t == sekunden(12.0f)) ? TASTE_FEUERN : 0u;
            spiel.schritt({taste, 0.0f, -0.5f});
        }
        int lebend = 0, nochImSpawn = 0;
        float minX = 1.0e9f, maxX = -1.0e9f, minZ = 1.0e9f, maxZ = -1.0e9f;
        for (const SoldatZustand& g : spiel.zustand().soldaten) {
            if (!g.lebt) continue;
            ++lebend;
            if (imSpawn(g.figur.pos)) ++nochImSpawn;
            minX = std::min(minX, g.figur.pos.x);
            maxX = std::max(maxX, g.figur.pos.x);
            minZ = std::min(minZ, g.figur.pos.z);
            maxZ = std::max(maxZ, g.figur.pos.z);
        }
        MESSAGE(std::string(fall.name) << ": " << lebend << " Gegner, im Spawn " << nochImSpawn << ", Spannweite X "
                                       << (maxX - minX) << " m / Z " << (maxZ - minZ) << " m");
        CHECK(lebend == werte->wellen.gleichzeitig);
        CHECK(nochImSpawn == 0);
        // Auf dem niedrigen Container (2,6 m) entdecken sie den Spieler und umringen ihn im Gefecht (~15+ m);
        // oben auf dem Hallendach (9 m) verteilen sie sich breit über die ganze Map (> 25 m).
        CHECK(std::max(maxX - minX, maxZ - minZ) > (fall.ort.y > 5.0f ? 25.0f : 12.0f));
    }
}

TEST_CASE("Wellen: Schildtraeger erscheint ab schildtraeger_ab_welle und skaliert sauber bis schildtraeger_max") {
    const auto werte = werteMit([](Werte& w) { w.wellen.gleichzeitig = w.wellen.gleichzeitigSpaet = 64; });
    const WellenWerte& ww = werte->wellen;
    REQUIRE(ww.schildtraegerAbWelle >= 2);
    REQUIRE(ww.schildtraegerMax >= 1);

    auto zaehleSchildtraeger = [&](int welle) {
        Spiel spiel(baueIndustriegelaende(), werte, 19);
        spiel.setzeUnverwundbar(true);
        spiel.starteWelle(welle);
        laufe(spiel, 0, sekunden(60.0f));
        int anzahl = 0;
        for (const SoldatZustand& g : spiel.zustand().soldaten) {
            if (g.typ == GegnerTyp::Schildtraeger) ++anzahl;
        }
        return anzahl;
    };

    // Vor seiner Startwelle erscheint kein Schildträger.
    CHECK(zaehleSchildtraeger(ww.schildtraegerAbWelle - 1) == 0);
    // Ab schildtraeger_ab_welle erscheint mindestens einer.
    CHECK(zaehleSchildtraeger(ww.schildtraegerAbWelle) == 1);
    // In späteren Wellen steigt die Zahl bis höchstens schildtraeger_max.
    const int spaet = zaehleSchildtraeger(ww.schildtraegerAbWelle + ww.schildtraegerAlle * 3);
    CHECK(spaet >= 2);
    CHECK(spaet <= ww.schildtraegerMax);
}

TEST_CASE("Wellenrisiko: deterministisches Angebot in der Pause, Annehmen per Taste, Bonus-XP, Wirkung und Reset") {
    Werte w = *ladeTestWerte();
    w.serien = SerienWerte{};
    w.medaillen = MedaillenWerte{};
    w.wellen.gleichzeitig = w.wellen.gleichzeitigSpaet = 64;
    w.wellen.gegnerStart = 2;
    w.wellen.gegnerProWelle = 0;
    w.wellen.stuermerAbWelle = 1000;
    w.wellen.gepanzerteAbWelle = 1000;
    w.wellen.pause = 2.0f;
    w.wellenRisiko.abWelle = 2;
    w.wellenRisiko.alleWellen = 1;
    w.wellenRisiko.spezialistenExtra = 2;
    w.wellenRisiko.spezialistenXpBonus = 0.50f;
    w.wellenRisiko.aggressivXpBonus = 0.35f;
    w.wellenRisiko.ohneRegenXpBonus = 0.60f;
    w.wellenRisiko.ohneRegenSchadenFaktor = 1.50f;
    const auto werte = std::make_shared<const Werte>(w);

    // 1. Determinismus: gleiche Saat liefert nach Welle 1 dasselbe Risiko-Angebot.
    auto angebotNachWelle1 = [&](std::uint64_t saat) {
        Spiel sp(baueIndustriegelaende(), werte, saat);
        sp.setzeUnverwundbar(true);
        sp.starteWelle(1);
        laufe(sp, 0, sekunden(4.0f));
        // Beide Gegner mit dem Messer ausschalten.
        for (int versuch = 0; versuch < 10 && sp.zustand().wellen.phase == WellenPhase::Kampf; ++versuch) {
            for (const SoldatZustand& g : sp.zustand().soldaten) {
                if (!g.lebt) continue;
                sp.versetzeSpieler(g.figur.pos + Vec3{0.0f, 0.0f, -1.1f}, 0.0f);
                laufe(sp, TASTE_MESSER, 1);
                laufe(sp, 0, sekunden(0.7f));
                break;
            }
        }
        REQUIRE(sp.zustand().wellen.phase == WellenPhase::Pause);
        return sp.zustand().wellen.risikoAngebot;
    };
    const WellenRisiko rA = angebotNachWelle1(42);
    const WellenRisiko rB = angebotNachWelle1(42);
    CHECK(rA != WellenRisiko::Keins);
    CHECK(rA == rB);

    // 2. MehrSpezialisten: Annehmen in der Pause aktiviert Risiko in Welle 2, spawnt Extra-Spezialisten,
    //    vergibt +50 % Waffen- & Spieler-XP und setzt sich nach der Welle sauber zurück.
    {
        Spiel sp(baueIndustriegelaende(), werte, 19);
        sp.setzeUnverwundbar(true);
        sp.testSetzeWellenPauseMitRisiko(1, WellenRisiko::MehrSpezialisten, false, 0.0f);
        REQUIRE(sp.zustand().wellen.phase == WellenPhase::Pause);
        REQUIRE(sp.zustand().wellen.risikoAngebot == WellenRisiko::MehrSpezialisten);
        CHECK_FALSE(sp.zustand().wellen.risikoAngenommen);

        // Taste H (TASTE_WELLEN_RISIKO) nimmt das Risiko an.
        sp.schritt({TASTE_WELLEN_RISIKO, 0.0f, 0.0f});
        CHECK(sp.zustand().wellen.risikoAngenommen);
        CHECK(zaehle(sp, EreignisArt::WellenRisikoAktiv) == 1);

        // Nach Ablauf der Pause (8 s) startet Welle 2 mit aktivem Risiko und Extra-Spezialisten.
        laufe(sp, 0, sekunden(12.5f));
        REQUIRE(sp.zustand().wellen.phase == WellenPhase::Kampf);
        CHECK(sp.zustand().wellen.welle == 2);
        CHECK(sp.zustand().wellen.risikoAktiv == WellenRisiko::MehrSpezialisten);
        CHECK(sp.zustand().wellen.gesamt == w.wellen.gegnerStart + w.wellenRisiko.spezialistenExtra);
        int spezialisten = 0;
        for (const SoldatZustand& g : sp.zustand().soldaten) {
            if (g.lebt && istSpezialistGegner(g.typ)) ++spezialisten;
        }
        CHECK(spezialisten >= w.wellenRisiko.spezialistenExtra);

        // Kill während MehrSpezialisten bringt +50 % XP (sowohl Anzeige als auch FortschrittsEreignis).
        const int gSoldat = sp.setzeGegner(GegnerTyp::Soldat, sp.zustand().spieler.ort + Vec3{0.0f, 0.0f, 1.3f}, 0.0f);
        REQUIRE(gSoldat >= 0);
        const int xpVorher = sp.zustand().anzeige.xpGesamt;
        int fortschrittKillXp = 0;
        laufe(sp, TASTE_MESSER, 1);
        for (int t = 0; t < sekunden(0.7f); ++t) {
            sp.schritt({});
            for (const FortschrittsEreignis& fe : sp.fortschrittsEreignisse()) {
                if (fe.art == FortschrittsEreignis::Art::Kill) fortschrittKillXp += fe.xp;
            }
        }
        REQUIRE_FALSE(sp.zustand().soldaten[static_cast<std::size_t>(gSoldat)].lebt);
        const int erwartetXp = static_cast<int>(std::lround(static_cast<float>(w.soldat.xpKill) * 1.50f));
        CHECK(sp.zustand().anzeige.xpGesamt - xpVorher == erwartetXp);
        CHECK(fortschrittKillXp == erwartetXp);

        // Welle 2 komplett leeren -> in der Pause danach ist risikoAktiv wieder Keins.
        for (int versuch = 0; versuch < 25 && sp.zustand().wellen.phase == WellenPhase::Kampf; ++versuch) {
            for (const SoldatZustand& g : sp.zustand().soldaten) {
                if (!g.lebt) continue;
                sp.versetzeSpieler(g.figur.pos + Vec3{0.0f, 0.0f, -1.1f}, 0.0f);
                laufe(sp, TASTE_MESSER, 1);
                laufe(sp, 0, sekunden(0.7f));
                break;
            }
        }
        REQUIRE(sp.zustand().wellen.phase == WellenPhase::Pause);
        CHECK(sp.zustand().wellen.risikoAktiv == WellenRisiko::Keins);
    }

    // 3. Aggressiv: Spezialisten-Kill garantiert eine Panzerplatte (auch beim Sniper ohne reguläre Platten-Chance).
    {
        Spiel sp(wellenKarte(), werte, 7);
        sp.testSetzeWellenPauseMitRisiko(3, WellenRisiko::Aggressiv, true, 0.0f);
        REQUIRE(sp.zustand().wellen.risikoAktiv == WellenRisiko::Aggressiv);
        const int sn = sp.setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 6.0f}, 0.0f);
        REQUIRE(sn >= 0);
        sp.versetzeSpieler({0.0f, 0.0f, 4.7f}, 0.0f);
        const int ersatzVorher = sp.zustand().spieler.ersatzPlatten;
        laufe(sp, 0, 2);
        laufe(sp, TASTE_MESSER, 1);
        laufe(sp, 0, sekunden(werte->messer.trefferNach) + 3);
        REQUIRE_FALSE(sp.zustand().soldaten[static_cast<std::size_t>(sn)].lebt);
        bool platteDa = sp.zustand().spieler.ersatzPlatten > ersatzVorher;
        for (const Beute& b : sp.zustand().beute) platteDa = platteDa || b.art == BEUTE_PLATTE;
        CHECK(platteDa);
    }

    // 4. OhneRegeneration: blockiert automatische Gesundheits-Regeneration.
    {
        Spiel sp(wellenKarte(), werte, 9);
        sp.testSetzeWellenPauseMitRisiko(4, WellenRisiko::OhneRegeneration, true, 0.0f);
        REQUIRE(sp.zustand().wellen.risikoAktiv == WellenRisiko::OhneRegeneration);
        const float panzer = sp.zustand().spieler.panzerung;
        sp.schadeSpieler(panzer + 40.0f, {0.0f, 0.0f, 10.0f});
        const float hpNachTreffer = sp.zustand().spieler.gesundheit;
        REQUIRE(hpNachTreffer < sp.zustand().spieler.gesundheitMax - 30.0f);
        laufe(sp, 0, sekunden(werte->spieler.regenerationVerzoegerung + 3.0f));
        CHECK(sp.zustand().spieler.gesundheit == doctest::Approx(hpNachTreffer));
    }
}

TEST_CASE("Sandkasten: Wellen pausieren/fortsetzen, Welle wechseln, Gegner spawnen und entfernen") {
    const auto werte = ladeTestWerte();
    Spiel spiel(baueIndustriegelaende(), werte, 42);
    REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Vorbereitung);
    CHECK_FALSE(spiel.wellenPausiert());

    // Wellen stoppen: Vorbereitungs-Countdown friert ein und startet nicht automatisch Welle 1.
    const float restVorher = spiel.zustand().wellen.rest;
    spiel.setzeWellenPausiert(true);
    CHECK(spiel.wellenPausiert());
    CHECK(spiel.zustand().wellen.pausiert);
    laufe(spiel, 0, sekunden(5.0f));
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Vorbereitung);
    CHECK(spiel.zustand().wellen.rest == doctest::Approx(restVorher));

    // Gezielt Welle 4 starten: hebt Pause auf, startet Kampf in Welle 4.
    spiel.setzeUnverwundbar(true);
    CHECK(spiel.istUnverwundbar());
    spiel.springeZuWelle(4);
    CHECK_FALSE(spiel.wellenPausiert());
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Kampf);
    CHECK(spiel.zustand().wellen.welle == 4);
    laufe(spiel, 0, sekunden(4.0f));
    CHECK(spiel.lebendeSoldaten() > 0);

    // Wellen pausieren im laufenden Kampf + alle Gegner entfernen: es spawnt nichts nach und die Welle wechselt nicht.
    spiel.setzeWellenPausiert(true);
    spiel.entferneAlleGegner();
    CHECK(spiel.lebendeSoldaten() == 0);
    CHECK(spiel.zustand().wellen.uebrig == 0);
    laufe(spiel, 0, sekunden(4.0f));
    CHECK(spiel.lebendeSoldaten() == 0);
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Kampf);
    CHECK(spiel.zustand().wellen.welle == 4);

    // Alle 13 Gegnertypen gezielt im Sandkasten spawnen: jeder landet auf einem sicheren Punkt mit Mindestabstand.
    const Vec3 spielerOrt = spiel.zustand().spieler.ort;
    const GegnerTyp typen[GEGNER_TYPEN] = {
        GegnerTyp::Soldat,       GegnerTyp::Stuermer,    GegnerTyp::Gepanzerter, GegnerTyp::Juggernaut,
        GegnerTyp::Infiltrator,  GegnerTyp::Grenadier,   GegnerTyp::Sniper,      GegnerTyp::Bomber,
        GegnerTyp::Schildtraeger, GegnerTyp::Pyromane,   GegnerTyp::Phantom,     GegnerTyp::Techniker,
        GegnerTyp::KommandantVex,
    };
    for (GegnerTyp typ : typen) {
        const int idx = spiel.spawneGegnerImSandkasten(typ);
        REQUIRE(idx >= 0);
        const SoldatZustand& g = spiel.zustand().soldaten[static_cast<std::size_t>(idx)];
        CHECK(g.lebt);
        CHECK(g.typ == typ);
        CHECK(std::hypot(g.figur.pos.x - spielerOrt.x, g.figur.pos.z - spielerOrt.z) >= 4.0f);
    }
    CHECK(spiel.lebendeSoldaten() == GEGNER_TYPEN);
    CHECK(spiel.zustand().wellen.uebrig == GEGNER_TYPEN);

    // Nächste Welle überspringen räumt alte Gegner auf und startet Welle 5.
    spiel.ueberspringeWelle();
    CHECK(spiel.zustand().wellen.welle == 5);
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Kampf);
    CHECK_FALSE(spiel.wellenPausiert());
    CHECK(spiel.lebendeSoldaten() == 0);
    laufe(spiel, 0, sekunden(2.0f));
    CHECK(spiel.lebendeSoldaten() > 0);

    // Auf 3 verbleibende Gegner reduzieren (prüft Bedingung für die Letzte-3-Gegner-Pfeilindikation).
    spiel.setzeWellenPausiert(true);
    spiel.entferneAlleGegner();
    REQUIRE(spiel.spawneGegnerImSandkasten(GegnerTyp::Soldat) >= 0);
    REQUIRE(spiel.spawneGegnerImSandkasten(GegnerTyp::Stuermer) >= 0);
    REQUIRE(spiel.spawneGegnerImSandkasten(GegnerTyp::Juggernaut) >= 0);
    CHECK(spiel.lebendeSoldaten() == 3);
    CHECK(spiel.zustand().wellen.uebrig == 3);
}

TEST_CASE("Sandkasten: Heilen/Platten und Munition/Granaten komplett auffüllen") {
    const auto werte = ladeTestWerte();
    Spiel spiel(baueIndustriegelaende(), werte, 19);
    spiel.stoppeWellen();
    // Spieler verletzen, Munition verschießen, Granate werfen.
    spiel.schadeSpieler(spiel.zustand().spieler.panzerungMax + 40.0f, {0.0f, 0.0f, 10.0f});
    laufe(spiel, TASTE_FEUERN, 15, 0.0f, 0.2f);
    laufe(spiel, TASTE_GRANATE, 3, 0.0f, 0.0f);
    laufe(spiel, 0, 2, 0.0f, 0.0f);
    REQUIRE(spiel.zustand().spieler.gesundheit < spiel.zustand().spieler.gesundheitMax);
    REQUIRE(spiel.zustand().spieler.panzerung == doctest::Approx(0.0f));
    REQUIRE(spiel.zustand().waffe.munition < spiel.zustand().waffe.magazin);
    REQUIRE(spiel.zustand().spieler.splitterGranaten < werte->handgranate.splitterAnzahl);

    spiel.heileUndPlattenVoll();
    CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(spiel.zustand().spieler.gesundheitMax));
    CHECK(spiel.zustand().spieler.panzerung == doctest::Approx(spiel.zustand().spieler.panzerungMax));
    CHECK(spiel.zustand().spieler.ersatzPlatten == werte->panzer.ersatzMax);

    spiel.fuelleMunitionUndGranaten();
    CHECK(spiel.zustand().waffe.munition == spiel.zustand().waffe.magazin);
    CHECK(spiel.zustand().waffe.reserve == spiel.zustand().waffe.reserveMax);
    CHECK(spiel.zustand().spieler.splitterGranaten == werte->handgranate.splitterAnzahl);
    CHECK(spiel.zustand().spieler.taktischeGranaten == werte->handgranate.taktischAnzahl);
}

TEST_CASE("Gegner-Klettern: Stuermer erklimmt einzelnen Container, greift oben an, bleibt beim Klettern toetbar und deterministisch") {
    const auto werte = ladeTestWerte();
    const Vec3 aufContainer{-18.8f, 2.6f, 21.0f}; // einzelner Hof-Container (2,6 m hoch, keine Treppe)
    const Vec3 startBoden{-24.0f, 0.0f, 21.0f};

    auto lauf = [&](bool mitSchussImKlettern) {
        struct Ergebnis {
            bool geklettert = false;
            bool zwischenHoehe = false;
            bool obenAngekommen = false;
            bool obenGeschossen = false;
            bool imKletternGetoetet = false;
            float leichenMaxY = 99.0f;
            float juggernautMaxY = 0.0f;
            float schildMaxY = 0.0f;
            std::uint64_t pruefsumme = 0;
        } e;
        Spiel spiel(baueIndustriegelaende(), werte, 42);
        spiel.stoppeWellen();
        spiel.setzeUnverwundbar(true);
        // Beim Abschuss-Test steht der Spieler direkt an der Westkante des Containers, damit er den Stuermer
        // schon in der unteren Wandhaelfte voll sieht und ihn im Klettern herunterholen kann.
        const Vec3 spielerOrt = mitSchussImKlettern ? Vec3{-19.70f, 2.6f, 21.0f} : aufContainer;
        spiel.versetzeSpieler(spielerOrt, -0.5f * PI); // schaut nach Westen zum Stuermer
        const int st = spiel.setzeGegner(GegnerTyp::Stuermer, startBoden, 0.5f * PI);
        const int jg = spiel.setzeGegner(GegnerTyp::Juggernaut, {-25.5f, 0.0f, 19.0f}, 0.5f * PI);
        const int sc = spiel.setzeGegner(GegnerTyp::Schildtraeger, {-25.5f, 0.0f, 23.0f}, 0.5f * PI);
        REQUIRE(st >= 0);
        REQUIRE(jg >= 0);
        REQUIRE(sc >= 0);

        // Ein Schuss alarmiert die Gegner auf den Spieler auf dem Container.
        laufe(spiel, 0, 2, -0.5f * PI, 0.0f);
        spiel.schritt({TASTE_FEUERN, -0.5f * PI, -0.25f});

        bool toetungsSchussAbgegeben = false;
        for (int t = 0; t < sekunden(12.0f); ++t) {
            const SoldatZustand& g = spiel.zustand().soldaten[static_cast<std::size_t>(st)];
            if (mitSchussImKlettern && !toetungsSchussAbgegeben && g.lebt && g.figur.klettern > 0.5f &&
                g.figur.pos.y > 0.30f && g.figur.pos.y < 1.35f) {
                // Mitten beim Klettern auf den Kopf/Oberkoerper zielen und toeten.
                const FigurPose pose = berechnePose(g.figur);
                const Vec3 kopf = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Kopf)].welt, {0.0f, 0.0f, 0.0f});
                const Blick blick = zieleAuf(spiel, kopf);
                spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
                if (!spiel.zustand().soldaten[static_cast<std::size_t>(st)].lebt) {
                    e.imKletternGetoetet = true;
                    toetungsSchussAbgegeben = true;
                }
                continue;
            }
            spiel.schritt({0u, -0.5f * PI, -0.15f});
            const SoldatZustand& gs = spiel.zustand().soldaten[static_cast<std::size_t>(st)];
            if (gs.lebt) {
                if (gs.figur.klettern > 0.5f) e.geklettert = true;
                if (gs.figur.pos.y > 0.6f && gs.figur.pos.y < 2.1f) e.zwischenHoehe = true;
                if (gs.figur.pos.y > 2.35f &&
                    std::hypot(gs.figur.pos.x - aufContainer.x, gs.figur.pos.z - aufContainer.z) < 4.5f) {
                    e.obenAngekommen = true;
                    if (zaehle(spiel, EreignisArt::GegnerSchrot) > 0) e.obenGeschossen = true;
                }
            } else if (gs.leiche && toetungsSchussAbgegeben && t > sekunden(10.0f)) {
                float maxY = -100.0f;
                for (const Mat4& m : gs.teile) maxY = std::max(maxY, ortVon(m).y);
                e.leichenMaxY = std::min(e.leichenMaxY, maxY);
            }
            e.juggernautMaxY = std::max(e.juggernautMaxY, spiel.zustand().soldaten[static_cast<std::size_t>(jg)].figur.pos.y);
            e.schildMaxY = std::max(e.schildMaxY, spiel.zustand().soldaten[static_cast<std::size_t>(sc)].figur.pos.y);
        }
        e.pruefsumme = spiel.pruefsumme();
        return e;
    };

    const auto erster = lauf(false);
    const auto zweiter = lauf(false);
    CHECK(erster.geklettert);
    CHECK(erster.zwischenHoehe);
    CHECK(erster.obenAngekommen);
    CHECK(erster.obenGeschossen);
    CHECK(erster.juggernautMaxY < 0.5f); // schwerer Juggernaut klettert nicht auf Container
    CHECK(erster.schildMaxY < 0.5f);     // Schildtraeger klettert nicht auf Container
    CHECK(erster.pruefsumme == zweiter.pruefsumme);

    // Beim Klettern normal treff- und toetbar; Koerper faellt sauber herunter.
    const auto getoetet = lauf(true);
    CHECK(getoetet.imKletternGetoetet);
    CHECK(getoetet.leichenMaxY < 0.9f);
}
