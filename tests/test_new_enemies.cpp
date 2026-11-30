// Tests für die vier neuen Gegner vom 24.11.2026 (PLAN.md, Abschnitt 6): Juggernaut, Infiltrator, Grenadier, Sniper.
// Sie rechnen mit den echten Werte-Dateien (config\enemies.toml, config\waves.toml) und prüfen die dort
// eingetragenen Zahlen im laufenden Spielkern nach.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/bot.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

// Leere Fläche (80 x 80 m) im Wellen-Modus, ohne automatische Wellen. Der Spieler steht im Nullpunkt, Blick nach +Z.
Karte freieFlaeche(std::vector<Block> zusatz = {}) {
    Karte k = baueLeereKarte();
    k.wellen = true;
    for (const Block& b : zusatz) k.bloecke.push_back(b);
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return k;
}

std::unique_ptr<Spiel> neuesSpiel(Karte karte, std::shared_ptr<const Werte> werte, Bau bau = {}) {
    auto spiel = std::make_unique<Spiel>(std::move(karte), std::move(werte), 7, bau);
    spiel->stoppeWellen();
    return spiel;
}

template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(Aenderung aenderung) {
    Werte w = *ladeTestWerte();
    aenderung(w);
    return std::make_shared<const Werte>(w);
}

const SoldatZustand& gegner(const Spiel& spiel, int nummer) {
    return spiel.zustand().soldaten[static_cast<std::size_t>(nummer)];
}

float abstandFlach(Vec3 a, Vec3 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

// Wurde der Spieler in diesem Takt getroffen? (Die Schadensrichtung wird auch für Unverwundbare eingetragen.)
bool spielerGetroffen(const Spiel& spiel) {
    for (const SchadenRichtung& r : spiel.zustand().anzeige.schaden) {
        if (r.alter < 0.02f) return true;
    }
    return false;
}

// Sieht der Spieler den Kopf des Gegners (und der Gegner damit ihn)?
bool sichtbarVomGegner(const Spiel& spiel, int nummer) {
    return spiel.sichtbarVomSpieler(gegner(spiel, nummer).figur.pos + Vec3{0.0f, 1.6f, 0.0f});
}

int erwarteteSpezialisten(int welle, int ab, int alle, int hoechstens) {
    return welle >= ab ? std::min(1 + (welle - ab) / std::max(alle, 1), hoechstens) : 0;
}

} // namespace

TEST_CASE("Neue Gegner: Sie kommen ab ihrer Welle, und Stürmer und Gepanzerte bleiben, wie sie waren") {
    // Alle Gegner einer Welle gleichzeitig zulassen, damit man sie zählen kann.
    const auto werte = werteMit([](Werte& w) { w.wellen.gleichzeitig = w.wellen.gleichzeitigSpaet = 64; });
    const WellenWerte& ww = werte->wellen;
    struct Zahl {
        int gesamt = 0;
        int je[GEGNER_TYPEN] = {};
    };
    auto zaehle = [&](int welle) {
        Spiel spiel(baueIndustriegelaende(), werte, 5);
        spiel.setzeUnverwundbar(true);
        spiel.starteWelle(welle);
        laufe(spiel, 0, sekunden(45.0f));
        Zahl z;
        z.gesamt = spiel.zustand().wellen.gesamt;
        for (const SoldatZustand& g : spiel.zustand().soldaten) ++z.je[static_cast<int>(g.typ)];
        return z;
    };
    auto typ = [](GegnerTyp t) { return static_cast<int>(t); };
    for (int welle : {2, 3, 6, 8}) {
        CAPTURE(welle);
        const Zahl z = zaehle(welle);
        CHECK(z.gesamt == ww.gegnerStart + ww.gegnerProWelle * (welle - 1));
        int summe = 0;
        for (int n : z.je) summe += n;
        CHECK(summe == z.gesamt); // alle sind erschienen
        CHECK(z.je[typ(GegnerTyp::Infiltrator)] ==
              erwarteteSpezialisten(welle, ww.infiltratorAbWelle, ww.infiltratorAlle, ww.infiltratorMax));
        CHECK(z.je[typ(GegnerTyp::Grenadier)] ==
              erwarteteSpezialisten(welle, ww.grenadierAbWelle, ww.grenadierAlle, ww.grenadierMax));
        CHECK(z.je[typ(GegnerTyp::Sniper)] == erwarteteSpezialisten(welle, ww.sniperAbWelle, ww.sniperAlle, ww.sniperMax));
        CHECK(z.je[typ(GegnerTyp::Juggernaut)] ==
              erwarteteSpezialisten(welle, ww.juggernautAbWelle, ww.juggernautAlle, ww.juggernautMax));
        // Wie vor den neuen Gegnern: etwa ein Drittel Stürmer ab Welle 2, Gepanzerte ab Welle 4.
        const int stuermer = welle >= ww.stuermerAbWelle
                                 ? static_cast<int>(std::lround(static_cast<float>(z.gesamt) * ww.stuermerAnteil))
                                 : 0;
        const int gepanzerte = welle >= ww.gepanzerteAbWelle ? 1 + (welle - ww.gepanzerteAbWelle) / ww.gepanzerteAlle : 0;
        CHECK(z.je[typ(GegnerTyp::Stuermer)] == stuermer);
        CHECK(z.je[typ(GegnerTyp::Gepanzerter)] == gepanzerte);
        MESSAGE("Welle " << welle << ": " << z.gesamt << " Gegner, davon Söldner " << z.je[0] << ", Stürmer " << z.je[1]
                         << ", Gepanzerte " << z.je[2] << ", Juggernauts " << z.je[3] << ", Infiltratoren " << z.je[4]
                         << ", Grenadiere " << z.je[5] << ", Sniper " << z.je[6]);
    }
    // Spezialisten ersetzen höchstens die Hälfte der Söldner: In einer Welle mit nur einem Gegner kommt keiner.
    const auto winzig = werteMit([](Werte& w) {
        w.wellen.gegnerStart = 1;
        w.wellen.gegnerProWelle = 0;
        w.wellen.stuermerAbWelle = w.wellen.gepanzerteAbWelle = 1000;
        w.wellen.juggernautAbWelle = w.wellen.infiltratorAbWelle = w.wellen.grenadierAbWelle = w.wellen.sniperAbWelle = 1;
    });
    Spiel spiel(baueIndustriegelaende(), winzig, 5);
    spiel.setzeUnverwundbar(true);
    spiel.starteWelle(9);
    laufe(spiel, 0, sekunden(5.0f));
    REQUIRE(spiel.zustand().soldaten.size() == 1);
    CHECK(spiel.zustand().soldaten[0].typ == GegnerTyp::Soldat);
}

TEST_CASE("Juggernaut: Helm und Rüstung laut Werte-Datei, ein Stich von hinten tötet ihn nicht") {
    const auto werte = ladeTestWerte();
    const JuggernautWerte& j = werte->juggernaut;
    // Ein Schuss auf ein Körperteil; der Juggernaut schaut weg (so sind keine Arme vor der Brust).
    auto treffer = [&](TeilArt teil, const Bau& bau) {
        auto spiel = neuesSpiel(freieFlaeche(), werte, bau);
        spiel->setzeUnverwundbar(true);
        const int g = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 8.0f}, 0.0f);
        const SoldatZustand& gz = gegner(*spiel, g);
        const FigurPose pose = berechnePose(gz.figur);
        const Vec3 punkt = transformierePunkt(pose[static_cast<std::size_t>(teil)].welt, {0.0f, 0.1f, 0.0f});
        const Blick blick = zieleAuf(*spiel, punkt);
        laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 30, blick.gier, blick.neigung);
        const float vorher = gz.gesundheit;
        spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        return vorher - gz.gesundheit;
    };
    const auto& gewehr = werte->sturmgewehr;
    CHECK(treffer(TeilArt::Brust, {}) == doctest::Approx(gewehr.schaden * gewehr.koerperFaktor * j.panzerFaktor));
    CHECK(treffer(TeilArt::UnterschenkelLinks, {}) == doctest::Approx(gewehr.schaden * gewehr.gliederFaktor * j.gliederFaktor));
    // Der Helm fängt Kopftreffer ab, bis er wegfliegt; so lange verliert der Juggernaut nichts.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        const int g = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 12.0f}, 0.0f);
        const SoldatZustand& gz = gegner(*spiel, g);
        REQUIRE(gz.helm);
        CHECK(gz.gesundheit == doctest::Approx(j.gesundheit));
        int kopfschuesse = 0;
        while (gz.helm && kopfschuesse < 40) {
            const FigurPose pose = berechnePose(gz.figur);
            const Vec3 kopf = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Kopf)].welt, {0.0f, 0.0f, 0.0f});
            const Blick blick = zieleAuf(*spiel, kopf);
            laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 30, blick.gier, blick.neigung);
            spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
            ++kopfschuesse;
            laufe(*spiel, TASTE_ZIELEN, 2, blick.gier, blick.neigung);
        }
        MESSAGE("Kopfschüsse mit dem Sturmgewehr, bis der Helm des Juggernauts wegfliegt: " << kopfschuesse);
        CHECK_FALSE(gz.helm);
        CHECK(gz.gesundheit == doctest::Approx(j.gesundheit));
        CHECK(spiel->zustand().helme.size() == 1);
    }
    // Messer von hinten: voller Messerschaden, aber kein Sofort-Kill.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        const int g = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 1.5f}, 0.0f);
        laufe(*spiel, 0, 2);
        laufe(*spiel, TASTE_MESSER, 1);
        laufe(*spiel, 0, sekunden(werte->messer.dauer) + 2);
        CHECK(gegner(*spiel, g).lebt);
        CHECK(gegner(*spiel, g).gesundheit == doctest::Approx(j.gesundheit - werte->messer.schaden));
    }
}

TEST_CASE("Juggernaut: Die Trefferzonen sind so dick wie sein Schutzanzug, der Helm so groß, wie er aussieht") {
    const auto werte = ladeTestWerte();
    // Ein Schuss von hinten auf einen Punkt neben der Körpermitte (seite Meter daneben, hoch Meter über dem Boden).
    // Liefert, ob er den Gegner getroffen hat.
    auto trifft = [&](GegnerTyp typ, float seite, float hoch, bool helmAb) {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        const int g = spiel->setzeGegner(typ, {0.0f, 0.0f, 8.0f}, 0.0f); // schaut weg, bemerkt den Spieler nicht
        if (helmAb) spiel->zustandVeraenderbar().soldaten[static_cast<std::size_t>(g)].helm = false;
        const Blick blick = zieleAuf(*spiel, {seite, hoch, 8.0f});
        laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 30, blick.gier, blick.neigung);
        const int vorher = spiel->zustand().wellen.treffer;
        spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        return spiel->zustand().wellen.treffer > vorher;
    };
    // Die Figur des Juggernauts ist dicker (Figur::fuelle), die aller anderen wie bisher.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        const int j = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 8.0f}, 0.0f);
        const int s = spiel->setzeGegner(GegnerTyp::Soldat, {3.0f, 0.0f, 8.0f}, 0.0f);
        CHECK(gegner(*spiel, j).figur.fuelle == 1.0f);
        CHECK(gegner(*spiel, s).figur.fuelle == 0.0f);
    }
    // Unterschenkel, 19 cm neben der Mitte: beim Söldner Luft, beim Juggernaut der Beinschutz.
    CHECK_FALSE(trifft(GegnerTyp::Soldat, 0.19f, 0.25f, false));
    CHECK(trifft(GegnerTyp::Juggernaut, 0.19f, 0.25f, false));
    CHECK(trifft(GegnerTyp::Juggernaut, -0.19f, 0.25f, false));
    // Hüfte, 20,5 cm neben der Mitte: beim Söldner vorbei, beim Juggernaut der Schurz.
    CHECK_FALSE(trifft(GegnerTyp::Soldat, 0.205f, 0.99f, false));
    CHECK(trifft(GegnerTyp::Juggernaut, 0.205f, 0.99f, false));
    // Weit daneben trifft auch den Juggernaut nicht.
    CHECK_FALSE(trifft(GegnerTyp::Juggernaut, 0.40f, 0.99f, false));
    // Kopf, 15 cm neben der Mitte auf 1,95 m Höhe: Der überragende große Helm des Juggernauts wird getroffen;
    // ist er weggeschossen, ist dort Luft. Beim normalen Söldner ist 1,95 m komplett über dem Kopf!
    CHECK(trifft(GegnerTyp::Juggernaut, 0.15f, 1.95f, false));
    CHECK_FALSE(trifft(GegnerTyp::Juggernaut, 0.15f, 1.95f, true));
    CHECK(trifft(GegnerTyp::Juggernaut, 0.0f, 1.95f, true)); // der Kopf selbst bleibt treffbar
    CHECK_FALSE(trifft(GegnerTyp::Soldat, 0.0f, 1.95f, false));
    CHECK_FALSE(trifft(GegnerTyp::Soldat, 0.15f, 1.78f, false));
}

TEST_CASE("Juggernaut: Boss-HP, Minigun-Anlauf, Dauerfeuer, Abkuehlen und Nachladen") {
    const auto werte = ladeTestWerte();
    const JuggernautWerte& j = werte->juggernaut;
    CHECK(j.gesundheit >= 1500.0f);
    CHECK(j.helm >= 400.0f);
    CHECK(j.anlauf > 0.2f);
    auto spiel = neuesSpiel(freieFlaeche(), werte);
    spiel->setzeUnverwundbar(true);
    spiel->setzeGegnerStehen(true);
    const int g = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 8.0f}, PI);
    std::vector<int> schuesse; // Takt jedes Schusses
    int schwereSchritte = 0;
    int anlaufTakte = 0;
    for (int t = 0; t < sekunden(35.0f) && static_cast<int>(schuesse.size()) < j.gurt + 5; ++t) {
        spiel->schritt({});
        const float anschlag = gegner(*spiel, g).figur.anschlag;
        if (schuesse.empty() && anschlag >= 0.58f && anschlag < 0.95f) ++anlaufTakte;
        for (int k = zaehle(*spiel, EreignisArt::GegnerLmg); k > 0; --k) schuesse.push_back(t);
        schwereSchritte += zaehle(*spiel, EreignisArt::GegnerSchrittSchwer);
    }
    REQUIRE(static_cast<int>(schuesse.size()) >= j.gurt + 5);
    CHECK(gegner(*spiel, g).lebt);
    CHECK(schwereSchritte == 0); // er steht (Test-Gegner)
    CHECK(anlaufTakte >= sekunden(j.anlauf) - 3); // sicht-/hörbare Anlauf-Phase vor dem ersten Schuss
    auto luecke = [&](int nach) {
        return static_cast<float>(schuesse[static_cast<std::size_t>(nach)] - schuesse[static_cast<std::size_t>(nach - 1)]) /
               static_cast<float>(TAKTE_PRO_SEKUNDE);
    };
    // Der erste Feuerstoß kommt am Stück mit der Feuerrate.
    const float stoss = static_cast<float>(schuesse[static_cast<std::size_t>(j.feuerstoss - 1)] - schuesse[0]) /
                        static_cast<float>(TAKTE_PRO_SEKUNDE);
    CHECK(stoss == doctest::Approx(static_cast<float>(j.feuerstoss - 1) * 60.0f / j.feuerrate).epsilon(0.05));
    // Dann die Abkühl-Pause + erneuter Minigun-Anlauf.
    CHECK(luecke(j.feuerstoss) >= 0.85f * j.abkuehlen + j.anlauf - 0.08f);
    CHECK(luecke(j.feuerstoss) <= 1.2f * j.abkuehlen + j.anlauf + 0.15f);
    // Nach dem ganzen Gurt die lange Nachlade-Pause + erneuter Anlauf.
    CHECK(luecke(j.gurt) >= j.nachladen + j.anlauf - 0.08f);
    CHECK(luecke(j.gurt) <= j.nachladen + j.anlauf + 0.55f);
    MESSAGE("Juggernaut: Anlauf " << static_cast<float>(anlaufTakte) / 60.0f << " s, Feuerstoß " << stoss << " s, Abkühlen+Anlauf "
                                  << luecke(j.feuerstoss) << " s, Nachladen+Anlauf " << luecke(j.gurt) << " s");
}

TEST_CASE("Juggernaut: Er geht langsam, und seine schweren Schritte werden gemeldet") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(freieFlaeche(), werte);
    spiel->setzeUnverwundbar(true);
    const int g = spiel->setzeGegner(GegnerTyp::Juggernaut, {0.0f, 0.0f, 30.0f}, PI);
    const Vec3 start = gegner(*spiel, g).figur.pos;
    int schwer = 0, normal = 0;
    laufe(*spiel, 0, sekunden(2.0f)); // entdecken und loslaufen
    const Vec3 a = gegner(*spiel, g).figur.pos;
    for (int t = 0; t < sekunden(8.0f); ++t) {
        spiel->schritt({});
        schwer += zaehle(*spiel, EreignisArt::GegnerSchrittSchwer);
        normal += zaehle(*spiel, EreignisArt::GegnerSchritt);
    }
    const Vec3 b = gegner(*spiel, g).figur.pos;
    const float tempo = abstandFlach(a, b) / 8.0f;
    MESSAGE("Juggernaut: Tempo " << tempo << " m/s, schwere Schritte in 8 s: " << schwer);
    CHECK(abstandFlach(b, {}) < abstandFlach(start, {})); // er kommt näher
    CHECK(tempo == doctest::Approx(werte->juggernaut.laufTempo).epsilon(0.15));
    CHECK(schwer >= 8);
    CHECK(normal == 0);
}

TEST_CASE("Infiltrator: Er umlaeuft lautlos ohne Warnung in den Ruecken und sticht mit dem Messer zu") {
    const auto werte = ladeTestWerte();
    const InfiltratorWerte& in = werte->infiltrator;
    auto spiel = neuesSpiel(freieFlaeche(), werte);
    spiel->setzePanzerung(0.0f);
    const int g = spiel->setzeGegner(GegnerTyp::Infiltrator, {0.0f, 0.0f, 30.0f}, PI);
    int warnung = -1, stich = -1, treffer = -1, ersterSchuss = -1;
    float seitlich = 0.0f, naechster = 100.0f, schnellstes = 0.0f;
    float gesundheitVorStich = 0.0f, gesundheitNachStich = 0.0f;
    Vec3 vorher = gegner(*spiel, g).figur.pos;
    for (int t = 0; t < sekunden(20.0f) && treffer < 0; ++t) {
        const float gesundheit = spiel->zustand().spieler.gesundheit;
        spiel->schritt({});
        const Vec3 p = gegner(*spiel, g).figur.pos;
        seitlich = std::max(seitlich, std::fabs(p.x));
        naechster = std::min(naechster, abstandFlach(p, {}));
        schnellstes = std::max(schnellstes, abstandFlach(p, vorher) * static_cast<float>(TAKTE_PRO_SEKUNDE));
        vorher = p;
        if (warnung < 0 && zaehle(*spiel, EreignisArt::GegnerNah) > 0) warnung = t;
        if (ersterSchuss < 0 && zaehle(*spiel, EreignisArt::GegnerMp) > 0) ersterSchuss = t;
        for (const Ereignis& e : spiel->ereignisse()) {
            if (e.art != EreignisArt::GegnerMesser) continue;
            if (stich < 0) stich = t;
            if (e.wert == 1) {
                treffer = t;
                gesundheitVorStich = gesundheit;
                gesundheitNachStich = spiel->zustand().spieler.gesundheit;
            }
        }
    }
    MESSAGE("Infiltrator: Warnung " << warnung << " (Soll -1 = entfernt), erster MP-Schuss nach "
                                    << static_cast<float>(ersterSchuss) / 60.0f << " s, Stich trifft nach "
                                    << static_cast<float>(treffer) / 60.0f << " s; größter seitlicher Abstand " << seitlich
                                    << " m, schnellstes Tempo " << schnellstes << " m/s");
    CHECK(seitlich > 3.0f); // nicht auf der geraden Linie
    CHECK(schnellstes > 0.85f * in.rennTempo);
    CHECK(warnung < 0); // Warnsignal wurde vollständig entfernt
    REQUIRE(treffer >= 0);
    CHECK(ersterSchuss >= 0);
    CHECK(naechster < in.messerReichweite + 0.6f);
    // Der Stich zieht mindestens den normalen Messerschaden ab (von hinten sogar den Rückenstich-Schaden).
    CHECK(gesundheitVorStich - gesundheitNachStich >= std::min(in.messerSchaden, gesundheitVorStich) - 0.01f);
    // Er schleicht: Seine Schritte werden nur ganz nah und leise gemeldet.
    auto leise = neuesSpiel(freieFlaeche(), werte);
    leise->setzeUnverwundbar(true);
    leise->setzeGegner(GegnerTyp::Infiltrator, {0.0f, 0.0f, 38.0f}, PI);
    int schritteFern = 0;
    for (int t = 0; t < sekunden(2.5f); ++t) {
        leise->schritt({});
        schritteFern += zaehle(*leise, EreignisArt::GegnerSchritt);
    }
    CHECK(schritteFern == 0);
}

TEST_CASE("Grenadier: Granate im Bogen auf den Spieler, nicht aus der Nähe, und sie verletzt keine Gegner") {
    const auto werte = ladeTestWerte();
    const GrenadierWerte& gr = werte->grenadier;
    // Auf 25 m: Abschuss, Granate vom Gegner im Flug, Explosion beim Spieler, Schaden.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeGegnerStehen(true);
        spiel->setzePanzerung(0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Grenadier, {0.0f, 0.0f, 25.0f}, PI);
        int abschuss = -1, explosion = -1, kampf = -1;
        Vec3 ort;
        bool imFlug = false;
        float hoechste = 0.0f;
        for (int t = 0; t < sekunden(12.0f) && explosion < 0; ++t) {
            spiel->schritt({});
            if (kampf < 0 && spiel->gegnerImKampf(g)) kampf = t;
            if (abschuss < 0 && zaehle(*spiel, EreignisArt::GegnerGranatwerfer) > 0) abschuss = t;
            for (const Granate& granate : spiel->zustand().granaten) {
                imFlug = imFlug || (granate.vomGegner && granate.art == GRANATE_WERFER);
                hoechste = std::max(hoechste, granate.ort.y);
            }
            for (const Ereignis& e : spiel->ereignisse()) {
                if (e.art != EreignisArt::Explosion) continue;
                explosion = t;
                ort = e.ort;
            }
        }
        REQUIRE(abschuss >= 0);
        REQUIRE(explosion >= 0);
        const float flug = static_cast<float>(explosion - abschuss) / 60.0f;
        MESSAGE("Grenadier auf 25 m: Abschuss " << static_cast<float>(abschuss - kampf) / 60.0f << " s nach dem Entdecken, Flug "
                                                << flug << " s, höchster Punkt " << hoechste << " m, Einschlag "
                                                << abstandFlach(ort, {}) << " m neben dem Spieler, Gesundheit danach "
                                                << spiel->zustand().spieler.gesundheit);
        CHECK(imFlug);
        CHECK(abschuss - kampf >= sekunden(gr.anlegen) - 2); // er legt erst sichtbar an
        CHECK(flug > 0.6f);                                  // Zeit zum Ausweichen
        CHECK(flug < 3.0f);                                  // der flache Bogen
        CHECK(abstandFlach(ort, {}) <= gr.streuung * 1.5f + 1.0f);
        CHECK(spiel->zustand().spieler.gesundheit < werte->spieler.gesundheitMax);
        CHECK(gegner(*spiel, g).gesundheit == doctest::Approx(gr.gesundheit));
    }
    // Näher als reichweite_min schießt er nicht.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeGegnerStehen(true);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegner(GegnerTyp::Grenadier, {0.0f, 0.0f, gr.reichweiteMin - 3.0f}, PI);
        int abschuesse = 0;
        for (int t = 0; t < sekunden(10.0f); ++t) {
            spiel->schritt({});
            abschuesse += zaehle(*spiel, EreignisArt::GegnerGranatwerfer);
        }
        CHECK(abschuesse == 0);
    }
    // Frei beweglich weicht er zurück, wenn der Spieler zu nah ist.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        const int g = spiel->setzeGegner(GegnerTyp::Grenadier, {0.0f, 0.0f, 5.0f}, PI);
        laufe(*spiel, 0, sekunden(6.0f));
        CHECK(abstandFlach(gegner(*spiel, g).figur.pos, {}) > gr.reichweiteMin);
    }
    // Ein Söldner direkt neben dem Spieler bleibt unverletzt (Gegner-Granaten verletzen keine Gegner).
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeGegnerStehen(true);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegner(GegnerTyp::Grenadier, {0.0f, 0.0f, 25.0f}, PI);
        const int nachbar = spiel->setzeGegner(GegnerTyp::Soldat, {1.2f, 0.0f, 0.5f}, 0.0f);
        int explosionen = 0;
        float naechste = 100.0f;
        for (int t = 0; t < sekunden(14.0f); ++t) {
            spiel->schritt({});
            for (const Ereignis& e : spiel->ereignisse()) {
                if (e.art != EreignisArt::Explosion) continue;
                ++explosionen;
                naechste = std::min(naechste, laenge(e.ort - (gegner(*spiel, nachbar).figur.pos + Vec3{0.0f, 0.9f, 0.0f})));
            }
        }
        MESSAGE("Grenadier: " << explosionen << " Explosionen in 14 s, die nächste " << naechste << " m vom Söldner entfernt");
        REQUIRE(explosionen >= 2);
        CHECK(naechste < gr.radius); // er stand im Explosionsradius
        CHECK(gegner(*spiel, nachbar).gesundheit == doctest::Approx(werte->soldat.gesundheit));
    }
}

TEST_CASE("Grenadier: Wer knapp neben der zuletzt gesehenen Stelle hinter eine Mauer tritt, wird trotzdem getroffen") {
    const auto werte = ladeTestWerte();
    const GrenadierWerte& gr = werte->grenadier;
    // Der Spieler steht neben dem Ende einer 3 m hohen Mauer, der Grenadier entdeckt ihn. Dann tritt der Spieler
    // zwei Schritte zur Seite hinter die Mauer (wie beim Spielen: knapp neben der Stelle, an der er gesehen wurde).
    auto spiel = neuesSpiel(freieFlaeche({wand({2.6f, 1.5f, 2.0f}, {4.0f, 3.0f, 0.4f})}), werte);
    spiel->setzeGegnerStehen(true);
    spiel->setzeUnverwundbar(true);
    const int g = spiel->setzeGegner(GegnerTyp::Grenadier, {0.0f, 0.0f, 26.0f}, PI);
    int t = 0;
    for (; t < sekunden(3.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({});
    REQUIRE(spiel->gegnerImKampf(g));
    spiel->versetzeSpieler({1.8f, 0.0f, 0.8f}, 0.0f); // 1,2 m hinter der Mauer, 2 m neben der alten Stelle
    int explosionen = 0, treffer = 0, abschuesse = 0;
    for (t = 0; t < sekunden(gr.ohneSichtBis + 6.0f); ++t) {
        spiel->schritt({});
        abschuesse += zaehle(*spiel, EreignisArt::GegnerGranatwerfer);
        explosionen += zaehle(*spiel, EreignisArt::Explosion);
        treffer += spielerGetroffen(*spiel) ? 1 : 0;
    }
    CHECK_FALSE(sichtbarVomGegner(*spiel, g)); // er hat den Spieler die ganze Zeit nicht mehr gesehen
    CHECK(abschuesse == explosionen);
    MESSAGE("Grenadier gegen einen Spieler hinter der Mauer: " << explosionen << " Explosionen, davon haben " << treffer
                                                              << " den Spieler erreicht");
    CHECK(explosionen >= 1);
    // Die Granate geht auf die Stelle, an der er den Spieler zuletzt gesehen hat (hier im Freien neben der Mauer);
    // die Explosion reicht um die Ecke. Deckung hilft also erst, wenn man weiter als der Explosionsradius von
    // dieser Stelle weg ist.
    CHECK(treffer >= 1);
}

TEST_CASE("Grenadier: Steht der Spieler hinter einer niedrigen Mauer, kommt die Granate im hohen Bogen darüber") {
    const auto werte = ladeTestWerte();
    const GrenadierWerte& gr = werte->grenadier;
    // 1,2 m hohe Mauer einen Meter vor dem Spieler: Der Grenadier sieht nur den Kopf. Der flache Bogen schlüge
    // vorn in die Mauer ein (die den Spieler dann schützt), also muss er den hohen nehmen.
    auto spiel = neuesSpiel(freieFlaeche({wand({0.0f, 0.6f, 1.0f}, {8.0f, 1.2f, 0.3f})}), werte);
    spiel->setzeGegnerStehen(true);
    spiel->setzeUnverwundbar(true);
    const int g = spiel->setzeGegner(GegnerTyp::Grenadier, {0.0f, 0.0f, 25.0f}, PI);
    int abschuss = -1, explosion = -1, treffer = 0;
    float hoechste = 0.0f;
    Vec3 ort;
    for (int t = 0; t < sekunden(14.0f) && explosion < 0; ++t) {
        spiel->schritt({});
        if (abschuss < 0 && zaehle(*spiel, EreignisArt::GegnerGranatwerfer) > 0) abschuss = t;
        for (const Granate& granate : spiel->zustand().granaten) hoechste = std::max(hoechste, granate.ort.y);
        for (const Ereignis& e : spiel->ereignisse()) {
            if (e.art != EreignisArt::Explosion) continue;
            explosion = t;
            ort = e.ort;
        }
        treffer += spielerGetroffen(*spiel) ? 1 : 0;
    }
    REQUIRE(spiel->gegnerImKampf(g));
    REQUIRE(abschuss >= 0);
    REQUIRE(explosion >= 0);
    const float flug = static_cast<float>(explosion - abschuss) / 60.0f;
    MESSAGE("Grenadier über die niedrige Mauer: Flug " << flug << " s, höchster Punkt " << hoechste << " m, Einschlag bei z = "
                                                       << ort.z << " (die Mauer steht bei z = 1), " << treffer
                                                       << "-mal Schaden beim Spieler");
    CHECK(hoechste > 8.0f);          // der hohe Bogen
    CHECK(flug > 2.5f);              // er ist lange unterwegs: Zeit zum Weglaufen
    CHECK(ort.z < 0.85f);            // auf der Seite des Spielers eingeschlagen
    CHECK(abstandFlach(ort, {}) <= gr.streuung * 1.5f + 1.0f);
    CHECK(treffer >= 1);
}

TEST_CASE("Sniper: sieht weiter als ein Söldner, zielt erst (Anschlag = Blitzen), schießt, repetiert") {
    const auto werte = ladeTestWerte();
    const SniperWerte& sn = werte->sniper;
    const float weite = 65.0f;
    REQUIRE(weite > werte->soldat.sichtweite);
    REQUIRE(weite < sn.sichtweite);
    // Gegenprobe: Ein Söldner bemerkt den Spieler auf diese Entfernung nicht.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({0.0f, 0.0f, -35.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 30.0f}, PI);
        laufe(*spiel, 0, sekunden(6.0f));
        CHECK_FALSE(spiel->gegnerImKampf(g));
    }
    auto spiel = neuesSpiel(freieFlaeche(), werte);
    spiel->setzeUnverwundbar(true);
    spiel->setzeGegnerStehen(true);
    spiel->versetzeSpieler({0.0f, 0.0f, -35.0f}, 0.0f);
    const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 30.0f}, PI);
    const SoldatZustand& gz = gegner(*spiel, g);
    std::vector<int> schuesse;
    int kampf = -1, blitzVorErstemSchuss = 0, blitzKurzNachSchuss = 0, treffer = 0;
    for (int t = 0; t < sekunden(40.0f) && schuesse.size() < 6; ++t) {
        spiel->schritt({});
        if (kampf < 0 && spiel->gegnerImKampf(g)) kampf = t;
        const bool blitzt = gz.figur.anschlag >= 0.8f; // ab hier zeichnet die Darstellung das Blitzen
        if (schuesse.empty() && blitzt) ++blitzVorErstemSchuss;
        if (!schuesse.empty() && t - schuesse.back() == sekunden(1.0f) && blitzt) ++blitzKurzNachSchuss;
        if (zaehle(*spiel, EreignisArt::GegnerSniper) > 0) {
            schuesse.push_back(t);
            treffer += spielerGetroffen(*spiel) ? 1 : 0;
        }
    }
    REQUIRE(kampf >= 0);
    REQUIRE(schuesse.size() == 6);
    const float vorwarnung = static_cast<float>(blitzVorErstemSchuss) / 60.0f;
    const float abstand = static_cast<float>(schuesse[1] - schuesse[0]) / 60.0f;
    MESSAGE("Sniper auf " << weite << " m: entdeckt nach " << static_cast<float>(kampf) / 60.0f << " s, erster Schuss nach "
                          << static_cast<float>(schuesse[0]) / 60.0f << " s, davor " << vorwarnung
                          << " s Blitzen; zwischen zwei Schüssen " << abstand << " s; " << treffer
                          << " von 6 Schüssen auf den stehenden Spieler treffen");
    // Die Vorwarnung: Das Zielfernrohr blitzt mindestens die Zielzeit lang, bevor der Schuss fällt.
    CHECK(vorwarnung >= sn.zielzeit - 0.05f);
    CHECK(vorwarnung <= sn.zielzeit + 0.6f);
    // Beim Repetieren nimmt er das Gewehr herunter: eine Sekunde nach dem Schuss blitzt nichts.
    CHECK(blitzKurzNachSchuss == 0);
    // Zwischen zwei Schüssen: Repetieren plus neu zielen.
    CHECK(abstand >= 0.9f * sn.repetieren + sn.zielzeit - 0.05f);
    CHECK(abstand <= 1.2f * sn.repetieren + sn.zielzeit + 0.8f);
    CHECK(gz.figur.pos.z == doctest::Approx(30.0f).epsilon(0.05)); // er bleibt auf seinem Posten
}

TEST_CASE("Sniper: Wer rennt, wird viel seltener getroffen als wer stillsteht") {
    const auto werte = ladeTestWerte();
    const SniperWerte& sn = werte->sniper;
    // tasten: was der Spieler tut; alle 3 s dreht er um (damit er auf der Fläche bleibt).
    auto quote = [&](std::uint32_t tasten, int* schuesseAus) {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({0.0f, 0.0f, -30.0f}, 0.0f);
        spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 30.0f}, PI);
        int schuesse = 0, treffer = 0;
        for (int t = 0; t < sekunden(240.0f) && schuesse < 40; ++t) {
            const float gier = (t / sekunden(3.0f)) % 2 == 0 ? 0.5f * PI : -0.5f * PI; // quer zum Sniper hin und her
            spiel->schritt({tasten, tasten != 0 ? gier : 0.0f, 0.0f});
            if (zaehle(*spiel, EreignisArt::GegnerSniper) > 0) {
                ++schuesse;
                treffer += spielerGetroffen(*spiel) ? 1 : 0;
            }
        }
        *schuesseAus = schuesse;
        return schuesse > 0 ? static_cast<float>(treffer) / static_cast<float>(schuesse) : -1.0f;
    };
    int nStill = 0, nGehen = 0, nRennen = 0;
    const float still = quote(0, &nStill);
    const float gehen = quote(TASTE_VOR, &nGehen);
    const float rennen = quote(TASTE_VOR | TASTE_SPRINTEN, &nRennen);
    MESSAGE("Sniper-Trefferquote bei je " << nStill << " Schüssen: stehend " << still << " (Soll " << sn.trefferStill
                                          << "), laufend " << gehen << " (Soll " << sn.trefferBewegung << "), rennend "
                                          << rennen << " (Soll " << sn.trefferSprint << ")");
    REQUIRE(nStill == 40);
    REQUIRE(nGehen == 40);
    REQUIRE(nRennen == 40);
    CHECK(still == doctest::Approx(sn.trefferStill).epsilon(0.2));
    CHECK(gehen < still - 0.2f);
    CHECK(rennen < gehen);
    CHECK(rennen <= sn.trefferSprint + 0.15f);
}

TEST_CASE("Sniper: Kommt der Spieler zu nah, weicht er zurück") {
    const auto werte = ladeTestWerte();
    auto spiel = neuesSpiel(freieFlaeche(), werte);
    spiel->setzeUnverwundbar(true);
    const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 7.0f}, PI);
    laufe(*spiel, 0, sekunden(6.0f));
    const float abstand = abstandFlach(gegner(*spiel, g).figur.pos, {});
    MESSAGE("Sniper, der 7 m vor dem Spieler stand, ist nach 6 s " << abstand << " m entfernt");
    CHECK(abstand > werte->sniper.fluchtAbstand);
}

// Ammar, 25.11.2026: „Der Sniper soll, wenn ich in einem Gebäude bin, nicht rein rushen. Er soll auf Distanz
// bleiben und versuchen, mich von weitem zu snipen.“
namespace {

struct SniperMessung {
    int sniper = 0;           // so viele Sniper waren im Spiel
    int takteImGebaeude = 0;  // so viele Takte stand irgendein Sniper in einem Gebäude
    float naechster = 1.0e9f; // so nah kam ein Sniper dem Spieler
    float zuNah = 0.0f;       // so viele Meter näher als erlaubt (0 = nie)
    float amEnde = 1.0e9f;    // so nah steht der nächste Sniper am Ende
    int schuesse = 0, treffer = 0;
    float schussWeiteMin = 1.0e9f, schussWeiteMax = 0.0f;
    int spielerSchuesse = 0;  // so oft hat der Spieler selbst geschossen
};

// Eine echte Welle 3 mit Snipern und Söldnern auf dem Industriegelände. Der Spieler steht unverwundbar und still.
// davor: erst so viele Sekunden am Start im Hof stehen (die Sniper sehen ihn dort), dann nach `ort` versetzen.
// Gemessen wird ab dem Versetzen. tasten: was der Spieler dabei tut (z. B. TASTE_FEUERN: Er schießt im Gebäude).
SniperMessung messeSniper(std::uint32_t saat, Vec3 ort, float davor, float dauer, std::uint32_t tasten = 0) {
    const auto werte = werteMit([](Werte& w) {
        w.wellen.sniperAbWelle = 1;
        w.wellen.sniperAlle = 1;
        w.wellen.sniperMax = 3;
        // Alle Gegner der Welle gleichzeitig zulassen: Der Spieler tötet niemanden, sonst käme der Rest nie.
        w.wellen.gleichzeitig = w.wellen.gleichzeitigSpaet = 64;
        w.wellen.juggernautAbWelle = w.wellen.infiltratorAbWelle = w.wellen.grenadierAbWelle = 99;
    });
    const Karte karte = baueIndustriegelaende();
    Spiel spiel(karte, werte, saat);
    spiel.setzeUnverwundbar(true);
    if (davor <= 0.0f) spiel.versetzeSpieler(ort, 0.0f);
    spiel.starteWelle(3);
    if (davor > 0.0f) {
        laufe(spiel, 0, sekunden(davor));
        spiel.versetzeSpieler(ort, 0.0f);
    }
    // Erlaubt: nie näher als der Halte-Abstand; wer beim Start der Messung schon näher steht, nicht noch näher.
    // (Geprüft wird mit 3 m Spielraum: 2 m braucht er, um sich wegzudrehen, dazu weicht er anderen Gegnern aus.)
    const float halten = werte->sniper.halteAbstand;
    std::vector<float> grenze;
    SniperMessung m;
    for (int t = 0; t < sekunden(dauer); ++t) {
        // Schießen: Feuerstöße von 2 s, dann nachladen und 1 s Pause.
        std::uint32_t jetzt = tasten;
        if ((tasten & TASTE_FEUERN) != 0) {
            if (t % sekunden(3.0f) >= sekunden(2.0f)) jetzt &= ~static_cast<std::uint32_t>(TASTE_FEUERN);
            if (t % sekunden(3.0f) == sekunden(2.0f)) jetzt = TASTE_NACHLADEN;
        }
        spiel.schritt({jetzt, 0.0f, 0.0f});
        m.spielerSchuesse += zaehle(spiel, EreignisArt::Schuss);
        const Vec3 spieler = spiel.zustand().spieler.ort;
        const auto& soldaten = spiel.zustand().soldaten;
        grenze.resize(soldaten.size(), -1.0f);
        for (std::size_t i = 0; i < soldaten.size(); ++i) {
            const SoldatZustand& g = soldaten[i];
            if (g.typ != GegnerTyp::Sniper || !g.lebt) continue;
            const float d = abstandFlach(g.figur.pos, spieler);
            if (grenze[i] < 0.0f) {
                grenze[i] = std::min(d, halten);
                ++m.sniper;
            }
            m.naechster = std::min(m.naechster, d);
            if (t == sekunden(dauer) - 1) m.amEnde = std::min(m.amEnde, d);
            m.zuNah = std::max(m.zuNah, grenze[i] - d);
            bool drin = false;
            for (const Gebaeude& geb : karte.gebaeude) drin = drin || geb.enthaelt(g.figur.pos);
            m.takteImGebaeude += drin ? 1 : 0;
        }
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art != EreignisArt::GegnerSniper) continue;
            ++m.schuesse;
            m.treffer += spielerGetroffen(spiel) ? 1 : 0;
            const float weite = abstandFlach(e.ort, spieler);
            m.schussWeiteMin = std::min(m.schussWeiteMin, weite);
            m.schussWeiteMax = std::max(m.schussWeiteMax, weite);
        }
    }
    return m;
}

struct SniperOrt {
    const char* name;
    Vec3 ort;
};
// Orte in den zwei Gebäuden: versteckt hinter den Regalen der Halle, im Büro (Erdgeschoss und 1. Stock),
// und in der Halle 5 m hinter dem großen Tor (dort ist man vom Hof aus zu sehen).
const SniperOrt SNIPER_ORTE[] = {{"Halle, hinter den Regalen", {-4.0f, 0.0f, -34.0f}},
                                 {"Büro, Erdgeschoss", {-47.0f, 0.0f, -16.0f}},
                                 {"Büro, 1. Stock", {-47.0f, 3.5f, -16.0f}},
                                 {"Halle, hinter dem großen Tor", {-6.0f, 0.0f, -20.0f}}};

void zeigeSniperMessung(const char* was, const char* name, std::uint32_t saat, const SniperMessung& m) {
    MESSAGE(std::string(was) << ", " << std::string(name) << ", Saat " << saat << ": " << m.sniper << " Sniper, " << m.takteImGebaeude
                << " Takte in einem Gebäude, nächster Abstand zum Spieler " << m.naechster << " m (näher als erlaubt: "
                << m.zuNah << " m), am Ende " << m.amEnde << " m, " << m.schuesse
                << " Schüsse (" << m.treffer << " Treffer) aus " << (m.schuesse > 0 ? m.schussWeiteMin : 0.0f) << " bis "
                << m.schussWeiteMax << " m");
}

} // namespace

TEST_CASE("Sniper: Ist der Spieler von Anfang an in einem Gebäude, bleibt der Sniper draußen und auf Abstand") {
    int schuesseAmTor = 0;
    for (const SniperOrt& o : SNIPER_ORTE) {
        for (std::uint32_t saat : {3u, 11u}) {
            CAPTURE(o.name);
            CAPTURE(saat);
            // 150 s: lang genug, dass alle Gegner den Ort des Spielers erfahren (kontakt_nach) und dass der
            // Sniper nach 30 s ohne Sicht nachsehen ginge.
            const SniperMessung m = messeSniper(saat, o.ort, 0.0f, 150.0f);
            zeigeSniperMessung("Von Anfang an drin", o.name, saat, m);
            CHECK(m.sniper >= 2);
            CHECK(m.takteImGebaeude == 0);
            CHECK(m.zuNah < 3.0f);
            if (o.ort.z == -20.0f) schuesseAmTor += m.schuesse;
        }
    }
    // Er versucht es von weitem: Wer hinter dem offenen Tor steht, wird von draußen beschossen.
    CHECK(schuesseAmTor > 0);
}

TEST_CASE("Sniper: Auch wenn der Spieler im Gebäude schießt (und sich so verrät), bleibt der Sniper draußen") {
    // Jeder Schuss ohne Schalldämpfer verrät den Gegnern den Ort des Spielers.
    int schuesseAmTor = 0;
    for (const SniperOrt& o : SNIPER_ORTE) {
        for (std::uint32_t saat : {3u, 11u}) {
            CAPTURE(o.name);
            CAPTURE(saat);
            const SniperMessung m = messeSniper(saat, o.ort, 0.0f, 150.0f, TASTE_FEUERN);
            zeigeSniperMessung("Drin und schießt", o.name, saat, m);
            MESSAGE("  der Spieler hat dabei " << m.spielerSchuesse << "-mal geschossen");
            CHECK(m.spielerSchuesse > 50);
            CHECK(m.sniper >= 2);
            CHECK(m.takteImGebaeude == 0);
            CHECK(m.zuNah < 3.0f);
            if (o.ort.z == -20.0f) schuesseAmTor += m.schuesse;
        }
    }
    CHECK(schuesseAmTor > 0);
}

TEST_CASE("Sniper: Geht der Spieler vor seinen Augen in ein Gebäude, läuft der Sniper nicht hinterher") {
    for (const SniperOrt& o : SNIPER_ORTE) {
        for (std::uint32_t saat : {3u, 11u}) {
            CAPTURE(o.name);
            CAPTURE(saat);
            // 60 s im Hof (die Sniper sehen ihn und schießen), dann im Gebäude: 120 s messen.
            const SniperMessung m = messeSniper(saat, o.ort, 60.0f, 120.0f);
            zeigeSniperMessung("Erst im Hof, dann drin", o.name, saat, m);
            CHECK(m.sniper >= 2);
            CHECK(m.takteImGebaeude == 0);
            CHECK(m.zuNah < 3.0f);
        }
    }
}

TEST_CASE("Neue Gegner: XP je Typ, und der Juggernaut lässt immer eine Platte fallen") {
    const auto werte = ladeTestWerte();
    struct Fall {
        GegnerTyp typ;
        int xp;
    };
    const Fall faelle[] = {{GegnerTyp::Juggernaut, werte->juggernaut.xpKill},
                           {GegnerTyp::Infiltrator, werte->infiltrator.xpKill},
                           {GegnerTyp::Grenadier, werte->grenadier.xpKill},
                           {GegnerTyp::Sniper, werte->sniper.xpKill}};
    for (const Fall& fall : faelle) {
        CAPTURE(static_cast<int>(fall.typ));
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        // Der Gegner schaut weg; Messer von hinten (beim Juggernaut mehrere Stiche).
        const int g = spiel->setzeGegner(fall.typ, {0.0f, 0.0f, 1.5f}, 0.0f);
        int xp = 0;
        bool killGemeldet = false;
        bool platte = false; // lag irgendwann eine Platte da? (Der Spieler steht daneben und hebt sie gleich auf.)
        for (int stich = 0; stich < 120 && gegner(*spiel, g).lebt; ++stich) {
            const Blick blick = zieleAuf(*spiel, gegner(*spiel, g).figur.pos + Vec3{0.0f, 1.2f, 0.0f});
            for (int t = 0; t < sekunden(werte->messer.dauer) + 30; ++t) {
                spiel->schritt({t == 0 ? TASTE_MESSER : 0u, blick.gier, 0.0f});
                for (const Beute& b : spiel->zustand().beute) platte = platte || b.art == BEUTE_PLATTE;
                platte = platte || zaehle(*spiel, EreignisArt::Aufheben) > 0;
                for (const FortschrittsEreignis& e : spiel->fortschrittsEreignisse()) {
                    if (e.art != FortschrittsEreignis::Art::Kill) continue;
                    killGemeldet = true;
                    xp = e.xp;
                    CHECK(e.gegner == fall.typ);
                }
            }
        }
        CHECK_FALSE(gegner(*spiel, g).lebt);
        CHECK(killGemeldet);
        CHECK(xp == fall.xp);
        if (fall.typ == GegnerTyp::Juggernaut) CHECK(platte);
    }
}

TEST_CASE("Neue Gegner: Eine Bot-Runde mit allen vier Typen läuft durch und beim Abspielen exakt gleich ab") {
    // Alle vier kommen schon in Welle 1 (so, wie Ammar sie zum Ausprobieren einstellen kann).
    const auto werte = werteMit([](Werte& w) {
        w.wellen.juggernautAbWelle = w.wellen.infiltratorAbWelle = w.wellen.grenadierAbWelle = w.wellen.sniperAbWelle = 1;
    });
    const int takte = 60 * 140; // 20 s Vorbereitung, dann 120 s Kampf
    const Aufnahme aufnahme = erzeugeKampfAufnahme(werte, 3, takte, "wellen");
    struct Ergebnis {
        std::uint64_t summe = 0;
        int kills = 0, lmg = 0, mp = 0, sniper = 0, granaten = 0, stiche = 0, warnungen = 0, schwereSchritte = 0;
        int je[GEGNER_TYPEN] = {};
        int imKampf[GEGNER_TYPEN] = {};                 // so viele haben den Spieler bemerkt
        float weitesterWeg[GEGNER_TYPEN] = {};          // vom Tor aus
        float naechsterZumSpieler[GEGNER_TYPEN] = {};   // kleinster Abstand zum Spieler
        float amEnde = 0.0f;                            // Gesundheit des Spielers am Ende
        int welle = 0;
    };
    auto spiele = [&]() {
        Ergebnis e;
        Spiel spiel(baueIndustriegelaende(), werte, aufnahme.saat, loadoutAusText(aufnahme.bau));
        std::vector<Vec3> start;
        std::vector<char> lebte, kaempfte;
        for (float& n : e.naechsterZumSpieler) n = 1000.0f;
        for (int t = 0; t < takte; ++t) {
            spiel.schritt(aufnahme.fuerTakt(static_cast<std::size_t>(t)));
            e.lmg += zaehle(spiel, EreignisArt::GegnerLmg);
            e.mp += zaehle(spiel, EreignisArt::GegnerMp);
            e.sniper += zaehle(spiel, EreignisArt::GegnerSniper);
            e.granaten += zaehle(spiel, EreignisArt::GegnerGranatwerfer);
            e.stiche += zaehle(spiel, EreignisArt::GegnerMesser);
            e.warnungen += zaehle(spiel, EreignisArt::GegnerNah);
            e.schwereSchritte += zaehle(spiel, EreignisArt::GegnerSchrittSchwer);
            const auto& soldaten = spiel.zustand().soldaten;
            start.resize(soldaten.size());
            lebte.resize(soldaten.size(), 0);
            kaempfte.resize(soldaten.size(), 0);
            const Vec3 spieler = spiel.zustand().spieler.ort;
            for (std::size_t i = 0; i < soldaten.size(); ++i) {
                const int typ = static_cast<int>(soldaten[i].typ);
                if (soldaten[i].lebt && !lebte[i]) { // neu erschienen (auch auf dem Platz eines toten Gegners)
                    start[i] = soldaten[i].figur.pos;
                    kaempfte[i] = 0;
                    ++e.je[typ];
                }
                lebte[i] = soldaten[i].lebt ? 1 : 0;
                if (!soldaten[i].lebt) continue;
                e.weitesterWeg[typ] = std::max(e.weitesterWeg[typ], abstandFlach(soldaten[i].figur.pos, start[i]));
                e.naechsterZumSpieler[typ] = std::min(e.naechsterZumSpieler[typ], abstandFlach(soldaten[i].figur.pos, spieler));
                if (!kaempfte[i] && spiel.gegnerImKampf(static_cast<int>(i))) {
                    kaempfte[i] = 1;
                    ++e.imKampf[typ];
                }
            }
        }
        e.amEnde = spiel.zustand().spieler.gesundheit;
        e.welle = spiel.zustand().wellen.welle;
        e.kills = spiel.zustand().anzeige.kills;
        e.summe = spiel.pruefsumme();
        return e;
    };
    const Ergebnis a = spiele();
    const Ergebnis b = spiele();
    MESSAGE("Bot-Runde, 120 s Kampf: " << a.kills << " Kills, Welle " << a.welle << ", Gesundheit am Ende " << a.amEnde
                                       << "; erschienen: Juggernauts " << a.je[3] << ", Infiltratoren "
                                      << a.je[4] << ", Grenadiere " << a.je[5] << ", Sniper " << a.je[6] << "; LMG-Schüsse "
                                      << a.lmg << ", MP-Schüsse " << a.mp << ", Sniper-Schüsse " << a.sniper << ", Granaten "
                                      << a.granaten << ", Messerstiche " << a.stiche << ", Warnungen " << a.warnungen
                                      << ", schwere Schritte " << a.schwereSchritte);
    MESSAGE("Weitester Weg vom Tor (Meter): Juggernaut " << a.weitesterWeg[3] << ", Infiltrator " << a.weitesterWeg[4]
                                                         << ", Grenadier " << a.weitesterWeg[5] << ", Sniper "
                                                         << a.weitesterWeg[6]);
    MESSAGE("Kleinster Abstand zum Spieler (Meter): Juggernaut " << a.naechsterZumSpieler[3] << ", Infiltrator "
                                                                 << a.naechsterZumSpieler[4] << ", Grenadier "
                                                                 << a.naechsterZumSpieler[5] << ", Sniper "
                                                                 << a.naechsterZumSpieler[6]);
    MESSAGE("Haben den Spieler bemerkt: Juggernaut " << a.imKampf[3] << " von " << a.je[3] << ", Infiltrator " << a.imKampf[4]
                                                     << " von " << a.je[4] << ", Grenadier " << a.imKampf[5] << " von "
                                                     << a.je[5] << ", Sniper " << a.imKampf[6] << " von " << a.je[6]);
    CHECK(a.summe == b.summe);
    CHECK(a.kills == b.kills);
    // Jeder Typ ist erschienen und hat sich vom Tor wegbewegt (niemand hängt am Eingang fest).
    for (GegnerTyp typ : {GegnerTyp::Juggernaut, GegnerTyp::Infiltrator, GegnerTyp::Grenadier, GegnerTyp::Sniper}) {
        CAPTURE(static_cast<int>(typ));
        CHECK(a.je[static_cast<int>(typ)] >= 1);
        CHECK(a.weitesterWeg[static_cast<int>(typ)] > 5.0f);
    }
    CHECK(a.schwereSchritte > 0);
}

TEST_CASE("Neue Gegner: Auf dem Industriegelände finden alle vier den Spieler und greifen ihn auf ihre Art an") {
    // Welle 1 mit je einem der vier neuen Gegner. Der Spieler steht unverwundbar am Start und tut nichts;
    // gezählt wird, was die Gegner in drei Minuten tun.
    const auto werte = werteMit([](Werte& w) {
        w.wellen.juggernautAbWelle = w.wellen.infiltratorAbWelle = w.wellen.grenadierAbWelle = w.wellen.sniperAbWelle = 1;
    });
    Spiel spiel(baueIndustriegelaende(), werte, 9);
    spiel.setzeUnverwundbar(true);
    spiel.starteWelle(1);
    int lmg = 0, mp = 0, sniper = 0, granaten = 0, stiche = 0, sticheTreffer = 0, warnungen = 0, schwer = 0;
    int ersterLmg = -1, ersterMp = -1, ersterSniper = -1, ersteGranate = -1, ersterStich = -1, ersteWarnung = -1;
    int explosionenNah = 0, sniperTreffer = 0;
    float sniperWeite = 0.0f, grenadierWeite = 0.0f;
    const Vec3 spieler = spiel.zustand().spieler.ort;
    for (int t = 0; t < sekunden(180.0f); ++t) {
        spiel.schritt({});
        for (const Ereignis& e : spiel.ereignisse()) {
            const float weite = abstandFlach(e.ort, spieler);
            switch (e.art) {
            case EreignisArt::GegnerLmg:
                ++lmg;
                if (ersterLmg < 0) ersterLmg = t;
                break;
            case EreignisArt::GegnerMp:
                ++mp;
                if (ersterMp < 0) ersterMp = t;
                break;
            case EreignisArt::GegnerSniper:
                ++sniper;
                sniperTreffer += spielerGetroffen(spiel) ? 1 : 0;
                sniperWeite = std::max(sniperWeite, weite);
                if (ersterSniper < 0) ersterSniper = t;
                break;
            case EreignisArt::GegnerGranatwerfer:
                ++granaten;
                grenadierWeite = std::max(grenadierWeite, weite);
                if (ersteGranate < 0) ersteGranate = t;
                break;
            case EreignisArt::GegnerMesser:
                ++stiche;
                sticheTreffer += e.wert == 1 ? 1 : 0;
                if (ersterStich < 0) ersterStich = t;
                break;
            case EreignisArt::GegnerNah:
                ++warnungen;
                if (ersteWarnung < 0) ersteWarnung = t;
                break;
            case EreignisArt::GegnerSchrittSchwer: ++schwer; break;
            case EreignisArt::Explosion: explosionenNah += weite < werte->grenadier.radius ? 1 : 0; break;
            default: break;
            }
        }
    }
    auto sek = [](int takt) { return takt < 0 ? -1.0f : static_cast<float>(takt) / 60.0f; };
    MESSAGE("Industriegelände, 3 Minuten, Spieler steht am Start:");
    MESSAGE("  Juggernaut: " << lmg << " LMG-Schüsse (erster nach " << sek(ersterLmg) << " s), " << schwer << " schwere Schritte");
    MESSAGE("  Infiltrator: Warnung " << warnungen << "-mal (erste nach " << sek(ersteWarnung) << " s), " << mp
                                      << " MP-Schüsse (erster nach " << sek(ersterMp) << " s), " << stiche << " Stiche, davon "
                                      << sticheTreffer << " Treffer (erster nach " << sek(ersterStich) << " s)");
    MESSAGE("  Grenadier: " << granaten << " Granaten (erste nach " << sek(ersteGranate) << " s, aus bis zu " << grenadierWeite
                            << " m), " << explosionenNah << " Explosionen näher als " << werte->grenadier.radius << " m");
    MESSAGE("  Sniper: " << sniper << " Schüsse (erster nach " << sek(ersterSniper) << " s, aus bis zu " << sniperWeite
                         << " m), davon " << sniperTreffer << " Treffer");
    CHECK(lmg > 0);
    CHECK(schwer > 0);
    CHECK(warnungen == 0); // Infiltrator-Warnsignal wurde entfernt
    CHECK(stiche > 0);
    CHECK(granaten > 0);
    CHECK(explosionenNah > 0);
    CHECK(sniper > 0);
    // Der Sniper bleibt auf Abstand, der Grenadier außerhalb seiner Mindestweite.
    CHECK(sniperWeite > werte->sniper.fluchtAbstand);
    CHECK(grenadierWeite >= werte->grenadier.reichweiteMin);
}

// ---------------------------------------------------------------------------
// Koop (so läuft auch Ammars Online-Solo): derselbe Spielkern, aber über Spieler-Plätze, Snapshots und Ereignis-Pakete.
// ---------------------------------------------------------------------------

TEST_CASE("Neue Gegner im Koop: Zwei Spieler, alle vier greifen an, und es bleibt bei jedem Lauf gleich") {
    const auto werte = werteMit([](Werte& w) {
        w.wellen.juggernautAbWelle = w.wellen.infiltratorAbWelle = w.wellen.grenadierAbWelle = w.wellen.sniperAbWelle = 1;
    });
    struct Ergebnis {
        std::uint64_t summe = 0;
        int lmg = 0, mp = 0, sniper = 0, granaten = 0, stiche = 0, warnungen = 0, schwer = 0, explosionenNah = 0;
        int je[GEGNER_TYPEN] = {};
        int juggernautDick = 0, andereDick = 0;
    };
    auto spiele = [&]() {
        Ergebnis e;
        Loadout lo;
        Spiel spiel(baueIndustriegelaende(), werte, 42, lo);
        spiel.aktiviereKoop(true);
        REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
        REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
        spiel.setzeUnverwundbar(true);
        spiel.starteWelle(1);
        std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
        std::vector<char> lebte;
        for (int t = 0; t < sekunden(150.0f); ++t) {
            spiel.schrittKoop(eing, aktiv);
            const Vec3 a = spiel.zustandFuerSpieler(0).spieler.ort, b = spiel.zustandFuerSpieler(1).spieler.ort;
            for (const Ereignis& ev : spiel.ereignisse()) {
                e.lmg += ev.art == EreignisArt::GegnerLmg ? 1 : 0;
                e.mp += ev.art == EreignisArt::GegnerMp ? 1 : 0;
                e.sniper += ev.art == EreignisArt::GegnerSniper ? 1 : 0;
                e.granaten += ev.art == EreignisArt::GegnerGranatwerfer ? 1 : 0;
                e.stiche += ev.art == EreignisArt::GegnerMesser ? 1 : 0;
                e.warnungen += ev.art == EreignisArt::GegnerNah ? 1 : 0;
                e.schwer += ev.art == EreignisArt::GegnerSchrittSchwer ? 1 : 0;
                if (ev.art == EreignisArt::Explosion &&
                    std::min(abstandFlach(ev.ort, a), abstandFlach(ev.ort, b)) < werte->grenadier.radius) {
                    ++e.explosionenNah;
                }
                // Das Warnsignal des Infiltrators gilt nur dem Spieler, den er jagt; alles andere hören alle.
                if (ev.art == EreignisArt::GegnerNah) CHECK(ev.spieler >= 0);
            }
            const auto& soldaten = spiel.zustand().soldaten;
            lebte.resize(soldaten.size(), 0);
            for (std::size_t i = 0; i < soldaten.size(); ++i) {
                if (soldaten[i].lebt && !lebte[i]) {
                    ++e.je[static_cast<int>(soldaten[i].typ)];
                    if (soldaten[i].figur.fuelle > 0.0f) ++(soldaten[i].typ == GegnerTyp::Juggernaut ? e.juggernautDick : e.andereDick);
                }
                lebte[i] = soldaten[i].lebt ? 1 : 0;
            }
        }
        e.summe = spiel.pruefsumme();
        return e;
    };
    const Ergebnis a = spiele();
    const Ergebnis b = spiele();
    MESSAGE("Koop, 2 Spieler, 150 s: erschienen Juggernauts " << a.je[3] << ", Infiltratoren " << a.je[4] << ", Grenadiere "
                                                               << a.je[5] << ", Sniper " << a.je[6] << "; LMG-Schüsse " << a.lmg
                                                               << ", MP-Schüsse " << a.mp << ", Sniper-Schüsse " << a.sniper
                                                               << ", Granaten " << a.granaten << " (davon " << a.explosionenNah
                                                               << " nah bei einem Spieler), Messerstiche " << a.stiche
                                                               << ", Warnungen " << a.warnungen << ", schwere Schritte "
                                                               << a.schwer);
    CHECK(a.summe == b.summe);
    for (GegnerTyp typ : {GegnerTyp::Juggernaut, GegnerTyp::Infiltrator, GegnerTyp::Grenadier, GegnerTyp::Sniper}) {
        CAPTURE(static_cast<int>(typ));
        CHECK(a.je[static_cast<int>(typ)] >= 1);
    }
    CHECK(a.juggernautDick == a.je[static_cast<int>(GegnerTyp::Juggernaut)]);
    CHECK(a.andereDick == 0);
    CHECK(a.lmg > 0);
    CHECK(a.schwer > 0);
    CHECK(a.sniper > 0);
    CHECK(a.granaten > 0);
    CHECK(a.explosionenNah > 0);
    CHECK(a.stiche > 0);
    CHECK(a.warnungen == 0); // Infiltrator-Warnsignal wurde entfernt
}

TEST_CASE("Neue Gegner im Koop: Die Granate des Grenadiers verletzt den Spieler, auf den er schießt") {
    const auto werte = ladeTestWerte();
    Loadout lo;
    Spiel spiel(baueIndustriegelaende(), werte, 99, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel.stoppeWellen();
    spiel.setzeGegnerStehen(true);
    const SpielerZustand vorher = spiel.zustandFuerSpieler(0).spieler;
    // Ein Platz 15 bis 30 m vom Spieler mit freier Sicht (auf dem Gelände stehen Hindernisse; ein paar Richtungen probieren).
    int g = -1;
    for (float winkel = 0.0f; winkel < 6.2f && g < 0; winkel += 0.39f) {
        const Vec3 ort = vorher.ort + Vec3{std::sin(winkel) * 20.0f, 0.0f, std::cos(winkel) * 20.0f};
        if (!spiel.sichtbarVomSpieler(ort + Vec3{0.0f, 1.6f, 0.0f})) continue;
        g = spiel.setzeGegner(GegnerTyp::Grenadier, ort, winkel + PI);
        if (g >= 0 && abstandFlach(gegner(spiel, g).figur.pos, vorher.ort) < 12.0f) g = -2; // an einen zu nahen Platz gerutscht
    }
    REQUIRE(g >= 0);
    std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    int abschuesse = 0, explosionen = 0;
    bool granateImSnapshot = false;
    for (int t = 0; t < sekunden(20.0f) && explosionen == 0; ++t) {
        spiel.schrittKoop(eing, aktiv);
        abschuesse += zaehle(spiel, EreignisArt::GegnerGranatwerfer);
        explosionen += zaehle(spiel, EreignisArt::Explosion);
        for (const Granate& granate : spiel.zustandFuerSpieler(1).granaten) {
            granateImSnapshot = granateImSnapshot || (granate.vomGegner && granate.art == GRANATE_WERFER);
        }
    }
    REQUIRE(abschuesse >= 1);
    REQUIRE(explosionen >= 1);
    CHECK(granateImSnapshot); // auch der andere Spieler sieht die Granate fliegen
    const SpielerZustand nachher = spiel.zustandFuerSpieler(0).spieler;
    MESSAGE("Koop: Panzerung des getroffenen Spielers " << vorher.panzerung << " -> " << nachher.panzerung << ", Gesundheit "
                                                        << vorher.gesundheit << " -> " << nachher.gesundheit);
    CHECK(nachher.panzerung + nachher.gesundheit < vorher.panzerung + vorher.gesundheit);
    CHECK(gegner(spiel, g).gesundheit == doctest::Approx(werte->grenadier.gesundheit)); // er selbst bleibt heil
}

TEST_CASE("Neue Gegner im Netz: Typ, dicke Figur, Anschlag (Blitzen) und Gegner-Granate kommen beim Client an") {
    PaketSnapshot snap;
    const GegnerTyp typen[] = {GegnerTyp::Juggernaut, GegnerTyp::Infiltrator, GegnerTyp::Grenadier, GegnerTyp::Sniper};
    for (std::uint16_t i = 0; i < 4; ++i) {
        PaketSnapshot::GegnerEintrag e;
        e.index = i;
        e.zustand.typ = typen[i];
        e.zustand.helm = typen[i] == GegnerTyp::Juggernaut;
        e.zustand.gesundheit = 700.0f;
        e.zustand.figur.pos = {static_cast<float>(i), 0.0f, 5.0f};
        e.zustand.figur.anschlag = typen[i] == GegnerTyp::Sniper ? 1.0f : 0.3f;
        e.zustand.figur.fuelle = gegnerFuelle(typen[i]);
        snap.gegner.push_back(e);
    }
    Granate granate;
    granate.art = GRANATE_WERFER;
    granate.vomGegner = true;
    granate.ort = {1.0f, 2.0f, 3.0f};
    snap.granaten.push_back(granate);
    const auto bytes = packeSnapshot(snap);
    PaketSnapshot gelesen;
    REQUIRE(entpackeSnapshot(bytes.data(), bytes.size(), gelesen));
    REQUIRE(gelesen.gegner.size() == 4);
    for (std::size_t i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(gelesen.gegner[i].zustand.typ == typen[i]);
        CHECK(gelesen.gegner[i].zustand.figur.fuelle == gegnerFuelle(typen[i])); // steht nicht im Paket, folgt aus dem Typ
    }
    CHECK(gelesen.gegner[0].zustand.helm);
    CHECK(gelesen.gegner[0].zustand.gesundheit == doctest::Approx(700.0f));
    // Das Blitzen des Zielfernrohrs zeichnet der Client ab Anschlag 0,8: Der Wert muss die Übertragung überstehen.
    CHECK(gelesen.gegner[3].zustand.figur.anschlag >= 0.8f);
    CHECK(gelesen.gegner[1].zustand.figur.anschlag < 0.8f);
    REQUIRE(gelesen.granaten.size() == 1);
    CHECK(gelesen.granaten[0].vomGegner);
    CHECK(gelesen.granaten[0].art == GRANATE_WERFER);
    // Die neuen Ereignisse überstehen das Ereignis-Paket.
    PaketEreignis ep;
    const EreignisArt arten[] = {EreignisArt::GegnerLmg,          EreignisArt::GegnerMp,     EreignisArt::GegnerSniper,
                                 EreignisArt::GegnerGranatwerfer, EreignisArt::GegnerMesser, EreignisArt::GegnerSchrittSchwer,
                                 EreignisArt::GegnerNah};
    for (EreignisArt art : arten) {
        Ereignis ev;
        ev.art = art;
        ev.wert = art == EreignisArt::GegnerMesser ? 1 : 0;
        ep.ereignisse.push_back(ev);
    }
    KillMeldung km;
    km.gegner = GegnerTyp::Sniper;
    ep.killFeed.push_back(km);
    const auto eb = packeEreignis(ep);
    PaketEreignis ep2;
    REQUIRE(entpackeEreignis(eb.data(), eb.size(), ep2));
    REQUIRE(ep2.ereignisse.size() == 7);
    for (std::size_t i = 0; i < 7; ++i) CHECK(ep2.ereignisse[i].art == arten[i]);
    CHECK(ep2.ereignisse[4].wert == 1);
    REQUIRE(ep2.killFeed.size() == 1);
    CHECK(ep2.killFeed[0].gegner == GegnerTyp::Sniper);
}

TEST_CASE("Neue Gegner im Koop: Der Client lässt den toten Juggernaut mit seiner dicken Figur umfallen") {
    const auto werte = ladeTestWerte();
    Spiel client(baueIndustriegelaende(), werte, 5);
    const Vec3 ort = client.zustand().spieler.ort + Vec3{0.0f, 0.0f, 3.0f};
    client.erzeugeClientLeiche(GegnerTyp::Juggernaut, true, ort, 0.0f, 0.0f, static_cast<int>(TeilArt::Brust), {0.0f, 0.0f, 160.0f});
    client.erzeugeClientLeiche(GegnerTyp::Soldat, true, ort + Vec3{3.0f, 0.0f, 0.0f}, 0.0f, 0.0f,
                               static_cast<int>(TeilArt::Brust), {0.0f, 0.0f, 160.0f});
    REQUIRE(client.zustand().koerper.size() == 2);
    auto breite = [](const LiegenderKoerper& k, TeilArt teil) {
        const Mat4& m = k.teile[static_cast<std::size_t>(teil)];
        return laenge(Vec3{m.m[0], m.m[1], m.m[2]});
    };
    for (int t = 0; t < sekunden(4.0f); ++t) client.pflegeClientLeichen();
    const LiegenderKoerper& juggernaut = client.zustand().koerper[0];
    const LiegenderKoerper& soldat = client.zustand().koerper[1];
    CHECK(juggernaut.typ == GegnerTyp::Juggernaut);
    CHECK(breite(juggernaut, TeilArt::Brust) == doctest::Approx(0.62f).epsilon(0.02));
    CHECK(breite(soldat, TeilArt::Brust) == doctest::Approx(0.40f).epsilon(0.02));
    CHECK(breite(juggernaut, TeilArt::Helm) == doctest::Approx(0.35f).epsilon(0.02));
    for (const LiegenderKoerper& k : client.zustand().koerper) {
        for (const Mat4& m : k.teile) {
            for (float f : m.m) CHECK(std::isfinite(f));
        }
        // Umgefallen: Die Brust liegt deutlich tiefer als im Stehen (dort etwa 1,3 m).
        CHECK(k.teile[static_cast<std::size_t>(TeilArt::Brust)].m[13] < ort.y + 0.8f);
    }
}

TEST_CASE("Bomber (Sprenglaeufer): stuermt schreiend an, explodiert mit schwerem Schaden ohne vollen Spieler zu toeten") {
    const auto werte = ladeTestWerte();
    const BomberWerte& b = werte->bomber;
    CHECK(b.gesundheit > 0.0f);
    CHECK(b.rennTempo > werte->soldat.rennTempo);
    // Voller Spieler (150 HP + 180 Panzerung = 330) überlebt selbst einen direkten Treffer in der Mitte.
    const float spielerGesamt = werte->spieler.gesundheitMax +
                                static_cast<float>(werte->panzer.platten) * werte->panzer.punkteProPlatte;
    CHECK(b.schaden < spielerGesamt);
    CHECK(b.schaden > werte->spieler.gesundheitMax); // ohne Panzerung bzw. starker Treffer spürbar heftig!

    // 1. Ansturm, Kampfschrei und Explosion beim Spieler (mit voller Panzerung: überlebt schwer verletzt).
    {
        Spiel spiel(freieFlaeche(), werte, 11);
        spiel.stoppeWellen();
        const Vec3 ort = spiel.zustand().spieler.ort;
        const int nr = spiel.setzeGegner(GegnerTyp::Bomber, ort + Vec3{0.0f, 0.0f, 10.0f}, PI);
        REQUIRE(nr >= 0);

        bool schrei = false, piep = false, explosion = false;
        for (int t = 0; t < sekunden(6.0f); ++t) {
            spiel.schritt(Eingabe{});
            for (const Ereignis& e : spiel.ereignisse()) {
                if (e.art == EreignisArt::GegnerSchrei && (e.wert == 0 || e.wert == 1)) schrei = true;
                if (e.art == EreignisArt::GegnerSchrei && e.wert == 2) piep = true;
                if (e.art == EreignisArt::Explosion) explosion = true;
            }
            if (explosion) break;
        }
        CHECK(schrei);
        CHECK(piep);
        CHECK(explosion);
        CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(nr)].lebt);
        // Spieler mit voller Panzerung überlebt, hat aber spürbar Schaden genommen!
        CHECK_FALSE(spiel.zustand().spieler.tot);
        const float rest = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
        CHECK(rest < spielerGesamt - 80.0f);
        CHECK(spiel.zustand().spieler.gesundheit > 0.0f);
    }

    // 2. Wird er erschossen, explodiert er beim Tod mit größerem Radius und reißt umliegende Gegner (und Bomber) mit.
    {
        CHECK(b.todRadius > b.radius);
        Spiel spiel(freieFlaeche(), werte, 12);
        spiel.stoppeWellen();
        const Vec3 ort = spiel.zustand().spieler.ort;
        const int nr = spiel.setzeGegner(GegnerTyp::Bomber, ort + Vec3{0.0f, 0.0f, 12.0f}, PI);
        // Daneben stehen ein normaler Soldat (3,8 m seitlich) und ein zweiter Bomber (4,2 m seitlich):
        // beide müssen durch die Todes-Explosion sterben (inkl. sauberer Kettenreaktion ohne Endlosschleife).
        const int nachbar = spiel.setzeGegner(GegnerTyp::Soldat, ort + Vec3{3.8f, 0.0f, 12.0f}, PI);
        const int bomber2 = spiel.setzeGegner(GegnerTyp::Bomber, ort + Vec3{-4.2f, 0.0f, 12.0f}, PI);
        REQUIRE(nr >= 0);
        REQUIRE(nachbar >= 0);
        REQUIRE(bomber2 >= 0);
        // Direkt auf den ersten Bomber zielen und feuern, bis er fällt.
        int explosionen = 0;
        for (int t = 0; t < sekunden(2.5f); ++t) {
            const SoldatZustand& g = spiel.zustand().soldaten[static_cast<std::size_t>(nr)];
            const Blick blick = zieleAuf(spiel, g.figur.pos + Vec3{0.0f, 1.35f, 0.0f});
            spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
            for (const Ereignis& ev : spiel.ereignisse()) {
                if (ev.art == EreignisArt::Explosion) ++explosionen;
            }
            if (!g.lebt) break;
        }
        CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(nr)].lebt);
        CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(nachbar)].lebt);
        CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(bomber2)].lebt);
        CHECK(explosionen >= 2); // Bomber 1 explodiert beim Tod und löst Bomber 2 mit aus
        CHECK(spiel.zustand().anzeige.kills >= 3);
        // Spieler in sicherer Entfernung bleibt unverletzt.
        CHECK(spiel.zustand().spieler.gesundheit == doctest::Approx(werte->spieler.gesundheitMax));
    }

    // 3. Netzwerk-Übertragung: GegnerTyp::Bomber (Index 7) und EreignisArt::GegnerSchrei überstehen Packen/Entpacken.
    {
        PaketSnapshot snap;
        PaketSnapshot::GegnerEintrag ge;
        ge.index = 0;
        ge.zustand.typ = GegnerTyp::Bomber;
        ge.zustand.gesundheit = b.gesundheit;
        ge.zustand.figur.anschlag = 1.0f;
        snap.gegner.push_back(ge);
        const auto bytes = packeSnapshot(snap);
        PaketSnapshot gelesen;
        REQUIRE(entpackeSnapshot(bytes.data(), bytes.size(), gelesen));
        REQUIRE(gelesen.gegner.size() == 1);
        CHECK(gelesen.gegner[0].zustand.typ == GegnerTyp::Bomber);

        PaketEreignis ep;
        Ereignis ev;
        ev.art = EreignisArt::GegnerSchrei;
        ev.wert = 1;
        ep.ereignisse.push_back(ev);
        const auto eb = packeEreignis(ep);
        PaketEreignis ep2;
        REQUIRE(entpackeEreignis(eb.data(), eb.size(), ep2));
        REQUIRE(ep2.ereignisse.size() == 1);
        CHECK(ep2.ereignisse[0].art == EreignisArt::GegnerSchrei);
        CHECK(ep2.ereignisse[0].wert == 1);
    }
}

TEST_CASE("Schildtraeger (Breacher): Schild-Block, Sichtfenster -> Kopfschuss, Beine/Ruecken, Blend/Explosion & Netz") {
    const auto werte = ladeTestWerte();
    const SchildtraegerWerte& st = werte->schildtraeger;
    CHECK(st.gesundheit > werte->soldat.gesundheit);
    CHECK(st.fenster > 0.0f);
    CHECK(st.laufTempo < werte->soldat.laufTempo);
    CHECK(st.drehTempo < werte->soldat.drehTempo);

    // 1. Schildplatte blockt normale Kugeln (0 Schaden, Metall-Abprall + Funken); starke AP-Munition richtet reduzierten Schaden an.
    {
        Spiel spiel(freieFlaeche(), werte, 31);
        spiel.stoppeWellen();
        spiel.setzeGegnerStehen(true);
        const Vec3 ort = spiel.zustand().spieler.ort;
        const int nr = spiel.setzeGegner(GegnerTyp::Schildtraeger, ort + Vec3{0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(nr >= 0);
        const float hpStart = gegner(spiel, nr).gesundheit;
        CHECK(gegner(spiel, nr).schildFenster);

        // Brustmitte (y = 1,10 m) durch den Schild anvisieren und abfeuern.
        const Blick brust = zieleAuf(spiel, gegner(spiel, nr).figur.pos + Vec3{0.0f, 1.10f, 0.0f});
        laufe(spiel, TASTE_ZIELEN, sekunden(0.4f), brust.gier, brust.neigung);
        bool schildTreffer = false, funken = false;
        for (int t = 0; t < 15; ++t) {
            spiel.schritt({TASTE_ZIELEN | (t == 0 ? TASTE_FEUERN : 0u), brust.gier, brust.neigung});
            for (const Ereignis& e : spiel.ereignisse()) {
                if (e.art == EreignisArt::SchildTreffer) schildTreffer = true;
                if (e.art == EreignisArt::GegnerTreffer && (e.wert & 1) != 0) funken = true;
            }
        }
        CHECK(schildTreffer);
        CHECK(funken);
        CHECK(gegner(spiel, nr).gesundheit == doctest::Approx(hpStart)); // normale Kugel komplett geblockt!

        // Mit panzerbrechender Munition (AP): reduzierter Schaden kommt durch die Schildplatte.
        Bau apBau = bauAusText("munition=panzerbrechend");
        bereinige(apBau, *werte);
        REQUIRE_FALSE(apBau.leer());
        Spiel apSpiel(freieFlaeche(), werte, 32, apBau);
        apSpiel.stoppeWellen();
        apSpiel.setzeGegnerStehen(true);
        const int apNr = apSpiel.setzeGegner(GegnerTyp::Schildtraeger, apSpiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(apNr >= 0);
        const Blick apBrust = zieleAuf(apSpiel, gegner(apSpiel, apNr).figur.pos + Vec3{0.0f, 1.10f, 0.0f});
        laufe(apSpiel, TASTE_ZIELEN, sekunden(0.4f), apBrust.gier, apBrust.neigung);
        apSpiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, apBrust.gier, apBrust.neigung});
        CHECK(gegner(apSpiel, apNr).gesundheit < hpStart);
        CHECK(gegner(apSpiel, apNr).gesundheit > hpStart - apSpiel.waffe().schaden); // deutlich reduziert
    }

    // 2. Sichtfenster im Schild zerschießen -> danach Kopfschuss direkt durch den Ausschnitt möglich!
    {
        Spiel spiel(freieFlaeche(), werte, 33);
        spiel.stoppeWellen();
        spiel.setzeGegnerStehen(true);
        spiel.setzeUnverwundbar(true);
        const Vec3 ort = spiel.zustand().spieler.ort;
        const int nr = spiel.setzeGegner(GegnerTyp::Schildtraeger, ort + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(nr >= 0);
        const float hpStart = gegner(spiel, nr).gesundheit;
        const Blick fensterBlick = zieleAuf(spiel, gegner(spiel, nr).figur.pos + Vec3{0.0f, 1.61f, 0.0f});
        laufe(spiel, TASTE_ZIELEN, sekunden(0.45f), fensterBlick.gier, fensterBlick.neigung);

        // Erster Schuss trifft das Glas-Sichtfenster (noch intakt -> kein HP-Schaden).
        bool fensterGetroffen = false, fensterBruch = false;
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, fensterBlick.gier, fensterBlick.neigung});
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::SchildFensterTreffer) fensterGetroffen = true;
        }
        CHECK(fensterGetroffen);
        CHECK(gegner(spiel, nr).schildFenster);
        CHECK(gegner(spiel, nr).gesundheit == doctest::Approx(hpStart));

        // Weiter kontrolliert auf das Sichtfenster schießen, bis es zerspringt.
        for (int schuss = 0; schuss < 12 && gegner(spiel, nr).schildFenster; ++schuss) {
            laufe(spiel, TASTE_ZIELEN, sekunden(0.35f), fensterBlick.gier, fensterBlick.neigung);
            spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, fensterBlick.gier, fensterBlick.neigung});
            for (const Ereignis& e : spiel.ereignisse()) {
                if (e.art == EreignisArt::SchildFensterTreffer && e.wert == 1) fensterBruch = true;
            }
        }
        CHECK(fensterBruch);
        CHECK_FALSE(gegner(spiel, nr).schildFenster);
        CHECK(gegner(spiel, nr).gesundheit == doctest::Approx(hpStart));

        // Jetzt durch das zerbrochene Fenster zielen: direkter Kopfschuss!
        laufe(spiel, TASTE_ZIELEN, sekunden(0.35f), fensterBlick.gier, fensterBlick.neigung);
        bool kopfTreffer = false;
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, fensterBlick.gier, fensterBlick.neigung});
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::TrefferKopf) kopfTreffer = true;
        }
        CHECK(kopfTreffer);
        CHECK(gegner(spiel, nr).gesundheit < hpStart - 30.0f);
    }

    // 3. Füße/Unterschenkel unter dem Schild und Rücken/Flanken bleiben normal verwundbar.
    {
        Spiel spiel(freieFlaeche(), werte, 34);
        spiel.stoppeWellen();
        spiel.setzeGegnerStehen(true);
        const Vec3 ort = spiel.zustand().spieler.ort;
        const int nr = spiel.setzeGegner(GegnerTyp::Schildtraeger, ort + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(nr >= 0);
        const float hpStart = gegner(spiel, nr).gesundheit;
        // Ziel auf das linke Schienbein (y = 0,25 m, x = +0,095 m) unterhalb der Schildkante (0,46 m).
        const Blick bein = zieleAuf(spiel, gegner(spiel, nr).figur.pos + Vec3{0.095f, 0.25f, 0.0f});
        laufe(spiel, TASTE_ZIELEN, sekunden(0.45f), bein.gier, bein.neigung);
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, bein.gier, bein.neigung});
        CHECK(gegner(spiel, nr).gesundheit < hpStart);

        // Rücken-Treffer: Schildträger schaut weg (+Z), Spieler schießt von hinten auf die Brust/Rücken.
        Spiel rueckSpiel(freieFlaeche(), werte, 35);
        rueckSpiel.stoppeWellen();
        rueckSpiel.setzeGegnerStehen(true);
        const int rNr = rueckSpiel.setzeGegner(GegnerTyp::Schildtraeger, rueckSpiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 8.0f}, 0.0f);
        REQUIRE(rNr >= 0);
        const Blick ruecken = zieleAuf(rueckSpiel, gegner(rueckSpiel, rNr).figur.pos + Vec3{0.0f, 1.30f, 0.0f});
        laufe(rueckSpiel, TASTE_ZIELEN, sekunden(0.45f), ruecken.gier, ruecken.neigung);
        rueckSpiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, ruecken.gier, ruecken.neigung});
        CHECK(gegner(rueckSpiel, rNr).gesundheit < hpStart - 15.0f);
    }

    // 4. Blendgranate und Explosion bringen ihn ins Taumeln und öffnen seine Deckung (frontaler Körpertreffer möglich!).
    {
        // 4a: Blendgranate öffnet die Deckung.
        Spiel spiel(freieFlaeche(), werte, 36);
        spiel.stoppeWellen();
        spiel.setzeGegnerStehen(true);
        spiel.setzeUnverwundbar(true);
        spiel.setzeTaktischeGranate(GRANATE_BLEND);
        const Vec3 ort = spiel.zustand().spieler.ort;
        const int nr = spiel.setzeGegner(GegnerTyp::Schildtraeger, ort + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(nr >= 0);
        const Blick blick = zieleAuf(spiel, gegner(spiel, nr).figur.pos + Vec3{0.0f, 1.15f, 0.0f});
        // Blendgranate kurz kochen und vor den Schildträger werfen.
        spiel.schritt({TASTE_TAKTISCH, blick.gier, blick.neigung + 0.05f});
        spiel.schritt({0u, blick.gier, blick.neigung + 0.05f});
        bool geblendet = false;
        for (int t = 0; t < sekunden(3.5f); ++t) {
            spiel.schritt({0u, blick.gier, blick.neigung});
            if (gegner(spiel, nr).schildOffen > 0.75f) {
                geblendet = true;
                break;
            }
        }
        CHECK(geblendet);
        CHECK(gegner(spiel, nr).schildOffen > 0.75f);
        // Jetzt frontal auf die Brust schießen: Deckung ist offen -> voller Körpertreffer!
        const float hpVorher = gegner(spiel, nr).gesundheit;
        laufe(spiel, TASTE_ZIELEN, sekunden(0.30f), blick.gier, blick.neigung);
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        CHECK(gegner(spiel, nr).gesundheit < hpVorher - 15.0f);

        // 4b: Splittergranate/Explosion macht Schaden und öffnet die Deckung.
        Spiel explSpiel(freieFlaeche(), werte, 37);
        explSpiel.stoppeWellen();
        explSpiel.setzeGegnerStehen(true);
        explSpiel.setzeUnverwundbar(true);
        const int eNr = explSpiel.setzeGegner(GegnerTyp::Schildtraeger, explSpiel.zustand().spieler.ort + Vec3{0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(eNr >= 0);
        const float hpExplStart = gegner(explSpiel, eNr).gesundheit;
        const Blick eBlick = zieleAuf(explSpiel, gegner(explSpiel, eNr).figur.pos + Vec3{0.0f, 0.6f, 0.0f});
        explSpiel.schritt({TASTE_GRANATE, eBlick.gier, eBlick.neigung + 0.08f});
        explSpiel.schritt({0u, eBlick.gier, eBlick.neigung + 0.08f});
        bool explOffen = false;
        for (int t = 0; t < sekunden(4.0f); ++t) {
            explSpiel.schritt({0u, eBlick.gier, eBlick.neigung});
            if (gegner(explSpiel, eNr).schildOffen > 0.7f) {
                explOffen = true;
                break;
            }
        }
        CHECK(explOffen);
        CHECK(gegner(explSpiel, eNr).gesundheit < hpExplStart);
    }

    // 5. Vorrücken, Pistolen-Schüsse & Determinismus (identische Saat -> identische Prüfsumme).
    {
        auto lauf = [&]() {
            Spiel spiel(freieFlaeche(), werte, 38);
            spiel.stoppeWellen();
            spiel.setzeUnverwundbar(true);
            const Vec3 ort = spiel.zustand().spieler.ort;
            const int nr = spiel.setzeGegner(GegnerTyp::Schildtraeger, ort + Vec3{0.0f, 0.0f, 14.0f}, PI);
            REQUIRE(nr >= 0);
            bool pistole = false;
            for (int t = 0; t < sekunden(4.0f); ++t) {
                spiel.schritt({});
                for (const Ereignis& e : spiel.ereignisse()) {
                    if (e.art == EreignisArt::GegnerPistole) pistole = true;
                }
            }
            CHECK(pistole);
            // Rückt gezielt auf den Spieler vor (Abstand deutlich kleiner als 14 m).
            CHECK(gegner(spiel, nr).figur.pos.z < ort.z + 12.0f);
            return spiel.pruefsumme();
        };
        CHECK(lauf() == lauf());
    }

    // 6. Netzwerk-Übertragung (Protokoll v8): GegnerTyp::Schildtraeger (Index 8), schildFenster & schildOffen.
    {
        PaketSnapshot snap;
        PaketSnapshot::GegnerEintrag ge;
        ge.index = 7;
        ge.zustand.typ = GegnerTyp::Schildtraeger;
        ge.zustand.gesundheit = st.gesundheit;
        ge.zustand.schildFenster = true;
        ge.zustand.schildOffen = 1.0f;
        snap.gegner.push_back(ge);
        PaketSnapshot::GegnerEintrag ge2 = ge;
        ge2.index = 8;
        ge2.zustand.schildFenster = false;
        ge2.zustand.schildOffen = 0.0f;
        snap.gegner.push_back(ge2);
        const auto bytes = packeSnapshot(snap);
        PaketSnapshot gelesen;
        REQUIRE(entpackeSnapshot(bytes.data(), bytes.size(), gelesen));
        REQUIRE(gelesen.gegner.size() == 2);
        CHECK(gelesen.gegner[0].index == 7);
        CHECK(gelesen.gegner[0].zustand.typ == GegnerTyp::Schildtraeger);
        CHECK(gelesen.gegner[0].zustand.schildFenster);
        CHECK(gelesen.gegner[0].zustand.schildOffen == doctest::Approx(1.0f));
        CHECK(gelesen.gegner[1].index == 8);
        CHECK(gelesen.gegner[1].zustand.typ == GegnerTyp::Schildtraeger);
        CHECK_FALSE(gelesen.gegner[1].zustand.schildFenster);
        CHECK(gelesen.gegner[1].zustand.schildOffen == doctest::Approx(0.0f));

        PaketEreignis ep;
        Ereignis e1, e2, e3;
        e1.art = EreignisArt::GegnerPistole;
        e2.art = EreignisArt::SchildTreffer;
        e3.art = EreignisArt::SchildFensterTreffer;
        e3.wert = 1;
        ep.ereignisse = {e1, e2, e3};
        const auto eb = packeEreignis(ep);
        PaketEreignis ep2;
        REQUIRE(entpackeEreignis(eb.data(), eb.size(), ep2));
        REQUIRE(ep2.ereignisse.size() == 3);
        CHECK(ep2.ereignisse[0].art == EreignisArt::GegnerPistole);
        CHECK(ep2.ereignisse[1].art == EreignisArt::SchildTreffer);
        CHECK(ep2.ereignisse[2].art == EreignisArt::SchildFensterTreffer);
        CHECK(ep2.ereignisse[2].wert == 1);
    }
}

TEST_CASE("Integration: Armbrust-Bolzen gegen Schildtraeger (Block, AP-Fenster-Durchschlag, Sprengbolzen)") {
    const auto werte = ladeTestWerte();

    auto schiesseArmbrustAuf = [&](const std::string& munition, float zielY, bool& schildTreffer, bool& fensterBruch,
                                   float& hpNachher, float& schildOffenNachher, bool& fensterNachher) {
        Loadout lo = loadoutAusText("sekundaer=armbrust" + (munition.empty() ? "" : (";armbrust:munition=" + munition)));
        REQUIRE(bereinige(lo, *werte) == 0);
        Spiel spiel(freieFlaeche(), werte, 77, lo);
        spiel.stoppeWellen();
        spiel.setzeGegnerStehen(true);
        spiel.setzeUnverwundbar(true);
        // Auf Platz 1 (Armbrust) wechseln.
        spiel.schritt({TASTE_WAFFE_2, 0.0f, 0.0f});
        laufe(spiel, 0, sekunden(1.0f));
        REQUIRE(spiel.zustand().waffe.klasse == static_cast<int>(WaffenKlasse::Armbrust));

        const Vec3 ort = spiel.zustand().spieler.ort;
        const int nr = spiel.setzeGegner(GegnerTyp::Schildtraeger, ort + Vec3{0.0f, 0.0f, 7.0f}, PI);
        REQUIRE(nr >= 0);
        const Blick blick = zieleAuf(spiel, gegner(spiel, nr).figur.pos + Vec3{0.0f, zielY, 0.0f});
        laufe(spiel, TASTE_ZIELEN, sekunden(0.4f), blick.gier, blick.neigung);
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        schildTreffer = false;
        fensterBruch = false;
        for (int t = 0; t < sekunden(1.2f); ++t) {
            spiel.schritt({TASTE_ZIELEN, blick.gier, blick.neigung});
            for (const Ereignis& e : spiel.ereignisse()) {
                if (e.art == EreignisArt::SchildTreffer) schildTreffer = true;
                if (e.art == EreignisArt::SchildFensterTreffer && e.wert == 1) fensterBruch = true;
            }
        }
        hpNachher = gegner(spiel, nr).gesundheit;
        schildOffenNachher = gegner(spiel, nr).schildOffen;
        fensterNachher = gegner(spiel, nr).schildFenster;
    };

    const float hpStart = werte->schildtraeger.gesundheit;
    bool schildTreffer = false, fensterBruch = false, fensterNachher = true;
    float hpNachher = 0.0f, schildOffenNachher = 0.0f;

    // 1. Standard-Bolzen auf Schildplatte (Brusthöhe): wird geblockt (0 Schaden, SchildTreffer).
    schiesseArmbrustAuf("", 1.10f, schildTreffer, fensterBruch, hpNachher, schildOffenNachher, fensterNachher);
    CHECK(schildTreffer);
    CHECK(hpNachher == doctest::Approx(hpStart));

    // 2. Panzerbrechender Bolzen auf Schildplatte: reduzierter AP-Durchschlag.
    schiesseArmbrustAuf("bolzen_panzer", 1.10f, schildTreffer, fensterBruch, hpNachher, schildOffenNachher, fensterNachher);
    CHECK(schildTreffer);
    CHECK(hpNachher < hpStart);
    CHECK(hpNachher > hpStart - 120.0f);

    // 3. Panzerbrechender Bolzen auf Glas-Sichtfenster: durchschlägt Glas sofort -> Kopfschuss!
    schiesseArmbrustAuf("bolzen_panzer", 1.61f, schildTreffer, fensterBruch, hpNachher, schildOffenNachher, fensterNachher);
    CHECK(fensterBruch);
    CHECK_FALSE(fensterNachher);
    CHECK(hpNachher < hpStart - 100.0f);

    // 4. Sprengspitzen-Bolzen auf Schildplatte: klebt am Schild, explodiert und öffnet die Deckung!
    schiesseArmbrustAuf("bolzen_spreng", 1.10f, schildTreffer, fensterBruch, hpNachher, schildOffenNachher, fensterNachher);
    CHECK(schildTreffer);
    CHECK(hpNachher < hpStart);
    CHECK(schildOffenNachher > 0.4f);
}

// ---------------------------------------------------------------------------
// Sniper-Upgrade: Schaden 75, Hochpunkte, Eck-Halt, schneller Stellungswechsel,
// Durchschlag durch leichte Holzdeckung (Kisten).
// ---------------------------------------------------------------------------

TEST_CASE("Sniper-Upgrade: Schaden 75 und neue TOML-Werte werden sauber geladen und geprueft") {
    const auto werte = ladeTestWerte();
    const SniperWerte& sn = werte->sniper;
    CHECK(sn.schaden == doctest::Approx(75.0f));
    CHECK(sn.zielzeit == doctest::Approx(1.5f));
    CHECK(sn.eckHalt == doctest::Approx(2.5f));
    CHECK(sn.stellungswechsel == doctest::Approx(2.2f));
    CHECK(sn.rennTempo == doctest::Approx(4.8f));
    CHECK(sn.halteAbstand == doctest::Approx(24.0f));
    CHECK(sn.durchschlagFaktor == doctest::Approx(0.55f));
    CHECK(sn.durchschlagDicke == doctest::Approx(1.65f));

    // TOML-Validierung: Ungültige Werte werden abgelehnt; weggelassene optionale Felder behalten sinnvolle Standards.
    const std::string spieler = liesDatei("player.toml");
    const std::string waffen = liesDatei("weapons.toml");
    const std::string gegnerText = liesDatei("enemies.toml");
    const std::string attachments = liesDatei("attachments.toml");
    {
        std::string schlecht = gegnerText;
        const auto pos = schlecht.find("durchschlag_faktor");
        REQUIRE(pos != std::string::npos);
        const auto ende = schlecht.find('\n', pos);
        schlecht.replace(pos, ende - pos, "durchschlag_faktor = 1.5");
        std::string fehler;
        CHECK_FALSE(ladeWerteAusText(spieler, waffen, schlecht, attachments, &fehler).has_value());
        CHECK(fehler.find("durchschlag_faktor") != std::string::npos);
    }
    {
        std::string ohneNeu = gegnerText;
        for (const char* schluessel : {"eck_halt", "durchschlag_faktor", "durchschlag_dicke"}) {
            const auto pos = ohneNeu.find(schluessel);
            if (pos != std::string::npos) {
                const auto ende = ohneNeu.find('\n', pos);
                ohneNeu.erase(pos, ende == std::string::npos ? ohneNeu.size() - pos : ende - pos + 1);
            }
        }
        std::string fehler;
        const auto geladen = ladeWerteAusText(spieler, waffen, ohneNeu, attachments, &fehler);
        REQUIRE_MESSAGE(geladen.has_value(), fehler);
        CHECK(geladen->sniper.eckHalt == doctest::Approx(2.5f));
        CHECK(geladen->sniper.durchschlagFaktor == doctest::Approx(0.55f));
        CHECK(geladen->sniper.durchschlagDicke == doctest::Approx(1.65f));
    }

    // Direkter Treffer richtet exakt 75 Schaden an (bei 0 Panzerung und 100 % Trefferchance im Stillstand).
    {
        const auto sicher = werteMit([](Werte& w) { w.sniper.trefferStill = 1.0f; });
        auto spiel = neuesSpiel(freieFlaeche(), sicher);
        spiel->setzePanzerung(0.0f);
        spiel->setzeGegnerStehen(true);
        spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 28.0f}, PI);
        const float vorher = spiel->zustand().spieler.gesundheit;
        int schuss = -1;
        for (int t = 0; t < sekunden(6.0f) && schuss < 0; ++t) {
            spiel->schritt({});
            if (zaehle(*spiel, EreignisArt::GegnerSniper) > 0) schuss = t;
        }
        REQUIRE(schuss >= 0);
        CHECK(vorher - spiel->zustand().spieler.gesundheit == doctest::Approx(75.0f));
    }
}

TEST_CASE("Sniper-Upgrade: Bevorzugt erreichbare Hochpunkte und weicht ohne Sicht auf Boden-Flanken aus") {
    const auto werte = ladeTestWerte();
    // 1. Industriegelände: erhöhte Stellungen draußen (Rohrbrücke, Container-Deck, Verladerampe) werden automatisch erkannt.
    {
        Spiel ind(baueIndustriegelaende(), werte, 7);
        CHECK(ind.sniperHoehenPunkte() >= 6);
    }

    // Hilfs-Map: 3 m hohe begehbare Plattform mit Treppe an der Rückseite und 2 m hoher Boden-Deckung davor.
    auto baueHochpunktKarte = [&](bool hochpunktBlockiert) {
        std::vector<Block> zusatz;
        // 2 m hohe Deckung quer vor dem Spieler: am Boden keine Sicht, vom 3-m-Hochpunkt freie Sicht darüber hinweg.
        Block sperre;
        sperre.mitte = {0.0f, 1.0f, 10.0f};
        sperre.groesse = {28.0f, 2.0f, 0.6f};
        sperre.art = BlockArt::Wand;
        zusatz.push_back(sperre);
        // Erhöhte Plattform (Oberkante y = 3,0 m, x -3..3, z 22..28).
        Block plattform;
        plattform.mitte = {0.0f, 1.5f, 25.0f};
        plattform.groesse = {6.0f, 3.0f, 6.0f};
        plattform.art = BlockArt::Metall;
        zusatz.push_back(plattform);
        // Begehbare Treppe von hinten (z = 35 -> 28, y = 0 -> 3,0 m, 12 Stufen à 25 cm).
        for (int i = 1; i <= 12; ++i) {
            const float h = 3.0f * static_cast<float>(i) / 12.0f;
            const float z0 = 35.0f - 7.0f * static_cast<float>(i) / 12.0f;
            const float z1 = 35.0f - 7.0f * static_cast<float>(i - 1) / 12.0f;
            Block stufe;
            stufe.mitte = {0.0f, 0.5f * h, 0.5f * (z0 + z1)};
            stufe.groesse = {2.4f, h, z1 - z0};
            stufe.art = BlockArt::Metall;
            zusatz.push_back(stufe);
        }
        if (hochpunktBlockiert) {
            // 6 m hohe Wand direkt vor der Plattform: der Hochpunkt ist blind, aber die Boden-Flanke bei x > 14 hat Sicht.
            Block wandHoch;
            wandHoch.mitte = {0.0f, 3.0f, 18.0f};
            wandHoch.groesse = {10.0f, 6.0f, 0.6f};
            wandHoch.art = BlockArt::Wand;
            zusatz.push_back(wandHoch);
        }
        Karte k = freieFlaeche(zusatz);
        k.eingaenge = {{-35.0f, 0.0f, -35.0f}};
        return k;
    };

    // 2. Hochpunkt hat freie Sicht über die Boden-Deckung hinweg -> Sniper steigt hinauf und schießt von oben.
    {
        auto spiel = neuesSpiel(baueHochpunktKarte(false), werte);
        spiel->setzeUnverwundbar(true);
        spiel->versetzeSpieler({0.0f, 0.0f, -6.0f}, 0.0f);
        REQUIRE(spiel->sniperHoehenPunkte() >= 1);
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {10.0f, 0.0f, 33.0f}, PI);
        REQUIRE(g >= 0);
        // Ein Schuss des Spielers verrät seine Position -> Sniper geht in den Kampf und sucht sich den Hochpunkt.
        spiel->schritt({TASTE_FEUERN, 0.0f, 0.0f});
        REQUIRE(spiel->gegnerImKampf(g));
        float maxHoehe = 0.0f;
        int schuesseOben = 0;
        for (int t = 0; t < sekunden(14.0f); ++t) {
            spiel->schritt({});
            const float y = gegner(*spiel, g).figur.pos.y;
            maxHoehe = std::max(maxHoehe, y);
            if (y >= 2.2f && zaehle(*spiel, EreignisArt::GegnerSniper) > 0) ++schuesseOben;
        }
        MESSAGE("Sniper-Hochpunkt: erreichte Höhe " << maxHoehe << " m, Schüsse von oben: " << schuesseOben);
        CHECK(maxHoehe >= 2.5f);
        CHECK(schuesseOben >= 1);
    }

    // 3. Fallback: Ist der Hochpunkt ohne Sichtlinie blockiert, wählt der Sniper stattdessen eine freie Boden-Flanke.
    {
        auto spiel = neuesSpiel(baueHochpunktKarte(true), werte);
        spiel->setzeUnverwundbar(true);
        spiel->versetzeSpieler({0.0f, 0.0f, -6.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {10.0f, 0.0f, 33.0f}, PI);
        REQUIRE(g >= 0);
        spiel->schritt({TASTE_FEUERN, 0.0f, 0.0f});
        REQUIRE(spiel->gegnerImKampf(g));
        float maxHoehe = 0.0f;
        int schuesse = 0;
        for (int t = 0; t < sekunden(14.0f); ++t) {
            spiel->schritt({});
            maxHoehe = std::max(maxHoehe, gegner(*spiel, g).figur.pos.y);
            schuesse += zaehle(*spiel, EreignisArt::GegnerSniper);
        }
        MESSAGE("Sniper-Fallback bei blindem Hochpunkt: max Höhe " << maxHoehe << " m, Schüsse von Boden-Flanke: " << schuesse);
        CHECK(maxHoehe < 1.5f);
        CHECK(schuesse >= 1);
    }
}

TEST_CASE("Sniper-Upgrade: Eck-Halt behaelt Zielfortschritt bei kurzem Deckungswechsel und verfaellt bei Ablauf oder Treffer") {
    const auto werte = ladeTestWerte();
    const SniperWerte& sn = werte->sniper;
    // 3 m hohe dicke Betonmauer direkt neben dem Spieler (kein Durchschlag).
    const Block mauer = wand({2.5f, 1.5f, 0.0f}, {3.0f, 3.0f, 0.6f});

    // 1. Kurzes Abtauchen (1,0 s < eck_halt): Anschlag und Zielfortschritt bleiben erhalten -> schneller Schuss beim Wieder-Lugen.
    {
        auto spiel = neuesSpiel(freieFlaeche({mauer}), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({0.0f, 0.0f, -1.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 28.0f}, PI);
        const SoldatZustand& gz = gegner(*spiel, g);
        for (int t = 0; t < sekunden(3.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({});
        REQUIRE(spiel->gegnerImKampf(g));
        // 1,45 s im Kampf zielen (Reaktion ~0,5 s + ~0,95 s Zielen von 1,5 s -> noch kein Schuss).
        int vorabSchuesse = 0;
        for (int t = 0; t < sekunden(1.45f); ++t) {
            spiel->schritt({});
            vorabSchuesse += zaehle(*spiel, EreignisArt::GegnerSniper);
        }
        REQUIRE(vorabSchuesse == 0);
        REQUIRE(gz.figur.anschlag >= 0.85f);

        // Für 1,0 s hinter die dicke Betonmauer abtauchen (< eck_halt = 2,5 s).
        spiel->versetzeSpieler({2.5f, 0.0f, -1.5f}, 0.0f);
        REQUIRE_FALSE(sichtbarVomGegner(*spiel, g));
        int schuesseHinterMauer = 0;
        float minAnschlag = 1.0f;
        for (int t = 0; t < sekunden(1.0f); ++t) {
            spiel->schritt({});
            schuesseHinterMauer += zaehle(*spiel, EreignisArt::GegnerSniper);
            minAnschlag = std::min(minAnschlag, gz.figur.anschlag);
        }
        CHECK(schuesseHinterMauer == 0);
        CHECK(minAnschlag >= 0.80f); // hält sichtbar den Anschlag auf die Kante

        // Wieder hervorlugen: Schuss muss deutlich schneller kommen als eine volle Zielzeit!
        spiel->versetzeSpieler({0.0f, 0.0f, -1.0f}, 0.0f);
        int bisSchuss = -1;
        for (int t = 0; t < sekunden(3.0f) && bisSchuss < 0; ++t) {
            spiel->schritt({});
            if (zaehle(*spiel, EreignisArt::GegnerSniper) > 0) bisSchuss = t;
        }
        REQUIRE(bisSchuss >= 0);
        const float sekBisSchuss = static_cast<float>(bisSchuss) / 60.0f;
        MESSAGE("Eck-Halt nach 1,0 s Deckung: Schuss nach " << sekBisSchuss << " s (volle Zielzeit: " << sn.zielzeit << " s)");
        CHECK(sekBisSchuss < sn.zielzeit - 0.45f);
    }

    // 2. Gegenprobe: Bleibt der Spieler länger als eck_halt weg, verfällt der Anschlag -> volle Zielzeit nötig.
    {
        auto spiel = neuesSpiel(freieFlaeche({mauer}), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({0.0f, 0.0f, -1.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 28.0f}, PI);
        const SoldatZustand& gz = gegner(*spiel, g);
        for (int t = 0; t < sekunden(3.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({});
        REQUIRE(spiel->gegnerImKampf(g));
        laufe(*spiel, 0, sekunden(1.45f));

        spiel->versetzeSpieler({2.5f, 0.0f, -1.5f}, 0.0f);
        laufe(*spiel, 0, sekunden(sn.eckHalt + 1.0f));
        CHECK(gz.figur.anschlag < 0.6f); // Gewehr wieder gesenkt

        spiel->versetzeSpieler({0.0f, 0.0f, -1.0f}, 0.0f);
        int bisSchuss = -1;
        for (int t = 0; t < sekunden(4.0f) && bisSchuss < 0; ++t) {
            spiel->schritt({});
            if (zaehle(*spiel, EreignisArt::GegnerSniper) > 0) bisSchuss = t;
        }
        REQUIRE(bisSchuss >= 0);
        const float sekBisSchuss = static_cast<float>(bisSchuss) / 60.0f;
        MESSAGE("Nach Ablauf von eck_halt: Schuss nach " << sekBisSchuss << " s");
        CHECK(sekBisSchuss >= sn.zielzeit - 0.10f);
    }

    // 3. Gegenprobe: Ein Treffer auf den Sniper (Zucken) wirft ihn aus dem Anschlag und setzt den Zielfortschritt zurück.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({0.0f, 0.0f, -1.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        const SoldatZustand& gz = gegner(*spiel, g);
        for (int t = 0; t < sekunden(3.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({});
        REQUIRE(spiel->gegnerImKampf(g));
        const Blick blick = zieleAuf(*spiel, gz.figur.pos + Vec3{0.0f, 1.15f, 0.0f});
        laufe(*spiel, TASTE_ZIELEN, sekunden(1.45f), blick.gier, blick.neigung);
        const float hpVorher = gz.gesundheit;
        spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, blick.gier, blick.neigung});
        REQUIRE(gz.lebt);
        REQUIRE(gz.gesundheit < hpVorher); // Treffer gelandet -> Zucken
        int bisSchuss = -1;
        for (int t = 0; t < sekunden(4.0f) && bisSchuss < 0; ++t) {
            spiel->schritt({});
            if (zaehle(*spiel, EreignisArt::GegnerSniper) > 0) bisSchuss = t;
        }
        REQUIRE(bisSchuss >= 0);
        const float sekBisSchuss = static_cast<float>(bisSchuss) / 60.0f;
        MESSAGE("Nach Treffer/Zucken am Sniper: Schuss nach " << sekBisSchuss << " s");
        CHECK(sekBisSchuss >= sn.zielzeit - 0.15f);
    }
}

TEST_CASE("Sniper-Upgrade: Schneller Stellungswechsel (~2,2 s) und Flanken-Sprint ohne Sicht") {
    const auto werte = ladeTestWerte();
    const SniperWerte& sn = werte->sniper;
    // 12 m breite, 4 m hohe Betonwand zwischen Spieler und Sniper.
    const Block mauer = wand({0.0f, 2.0f, 12.0f}, {12.0f, 4.0f, 0.6f});
    auto spiel = neuesSpiel(freieFlaeche({mauer}), werte);
    spiel->setzeUnverwundbar(true);
    // Spieler steht kurz deutlich neben der Wand (Sichtlinie kreuzt z = 12 bei x = 7 > 6), damit der Sniper ihn sieht.
    spiel->versetzeSpieler({14.0f, 0.0f, -4.0f}, 0.0f);
    const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 28.0f}, PI);
    const SoldatZustand& gz = gegner(*spiel, g);
    for (int t = 0; t < sekunden(3.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({});
    REQUIRE(spiel->gegnerImKampf(g));

    // Jetzt hinter die breite Mauer gehen: Sichtlinie ist komplett unterbrochen.
    spiel->versetzeSpieler({0.0f, 0.0f, -4.0f}, 0.0f);
    REQUIRE_FALSE(sichtbarVomGegner(*spiel, g));
    const Vec3 startOrt = gz.figur.pos;
    Vec3 vorher = startOrt;
    int bewegtBei = -1, schussBei = -1;
    float maxTempo = 0.0f;
    for (int t = 0; t < sekunden(12.0f); ++t) {
        spiel->schritt({});
        const Vec3 p = gz.figur.pos;
        if (bewegtBei < 0 && abstandFlach(p, startOrt) > 0.5f) bewegtBei = t;
        maxTempo = std::max(maxTempo, abstandFlach(p, vorher) * static_cast<float>(TAKTE_PRO_SEKUNDE));
        vorher = p;
        if (schussBei < 0 && zaehle(*spiel, EreignisArt::GegnerSniper) > 0) schussBei = t;
    }
    REQUIRE(bewegtBei >= 0);
    const float wechselSek = static_cast<float>(bewegtBei) / 60.0f;
    MESSAGE("Sniper Stellungswechsel nach " << wechselSek << " s (Soll ~" << sn.stellungswechsel
                                            << " s), Spitzentempo " << maxTempo << " m/s (Soll " << sn.rennTempo
                                            << "), Schuss nach " << static_cast<float>(schussBei) / 60.0f << " s");
    CHECK(wechselSek >= sn.stellungswechsel - 0.15f);
    CHECK(wechselSek <= sn.stellungswechsel + 1.0f);
    CHECK(maxTempo >= 0.80f * sn.rennTempo);
    CHECK(schussBei >= 0); // hat die Mauer seitlich umgangen und wieder Sicht gewonnen
}

TEST_CASE("Sniper-Upgrade: Durchschlag durch leichte Holzdeckung (Kiste), Beton/Container blocken 100%, kein blindes Wallhacking") {
    const auto werte = werteMit([](Werte& w) { w.sniper.trefferStill = 1.0f; });
    const SniperWerte& sn = werte->sniper;

    auto baueDeckung = [](BlockArt art, Vec3 mitte, Vec3 groesse) {
        Block b;
        b.mitte = mitte;
        b.groesse = groesse;
        b.art = art;
        return b;
    };

    // 1. Leichte Holzdeckung (Kiste, 1,2 m tief): Nach direktem Sichtkontakt durchschlägt der Sniper die Kiste mit reduziertem Schaden.
    {
        const Block kiste = baueDeckung(BlockArt::Kiste, {2.2f, 0.9f, 1.5f}, {2.4f, 1.8f, 1.2f});
        auto spiel = neuesSpiel(freieFlaeche({kiste}), werte);
        spiel->setzePanzerung(0.0f);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({-0.2f, 0.0f, 0.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        for (int t = 0; t < sekunden(3.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({});
        REQUIRE(spiel->gegnerImKampf(g));
        // Kurz anzielen lassen, dann direkt hinter die Holzkiste ducken.
        laufe(*spiel, 0, sekunden(0.7f));
        spiel->versetzeSpieler({2.2f, 0.0f, 0.0f}, 0.0f);
        REQUIRE_FALSE(sichtbarVomGegner(*spiel, g));

        const float hpVorher = spiel->zustand().spieler.gesundheit;
        int schuesse = 0, einschlaege = 0, austritte = 0;
        for (int t = 0; t < sekunden(3.0f) && schuesse == 0; ++t) {
            spiel->schritt({});
            schuesse += zaehle(*spiel, EreignisArt::GegnerSniper);
            einschlaege += zaehle(*spiel, EreignisArt::Einschlag);
            austritte += zaehle(*spiel, EreignisArt::Austritt);
        }
        const float schaden = hpVorher - spiel->zustand().spieler.gesundheit;
        MESSAGE("Sniper-Durchschlag durch Holzkiste: Schüsse " << schuesse << ", Einschläge " << einschlaege
                                                               << ", Austritte " << austritte << ", Schaden " << schaden
                                                               << " (Soll " << sn.schaden * sn.durchschlagFaktor << ")");
        CHECK(schuesse == 1);
        CHECK(einschlaege >= 1);
        CHECK(austritte >= 1);
        CHECK(schaden == doctest::Approx(sn.schaden * sn.durchschlagFaktor));
    }

    // 2. Harte Deckung (Betonwand 0,5 m und Metall-Container 2,44 m): blockt 100 %.
    const Block harteDeckungen[2] = {
        baueDeckung(BlockArt::Wand, {2.2f, 1.5f, 1.5f}, {3.0f, 3.0f, 0.5f}),
        baueDeckung(BlockArt::Metall, {2.2f, 1.3f, 2.2f}, {2.44f, 2.6f, 2.44f}),
    };
    for (int idx = 0; idx < 2; ++idx) {
        CAPTURE(idx);
        auto spiel = neuesSpiel(freieFlaeche({harteDeckungen[idx]}), werte);
        spiel->setzePanzerung(0.0f);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({-0.2f, 0.0f, 0.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        for (int t = 0; t < sekunden(3.0f) && !spiel->gegnerImKampf(g); ++t) spiel->schritt({});
        REQUIRE(spiel->gegnerImKampf(g));
        laufe(*spiel, 0, sekunden(0.7f));
        spiel->versetzeSpieler({2.2f, 0.0f, 0.0f}, 0.0f);
        REQUIRE_FALSE(sichtbarVomGegner(*spiel, g));

        const float hpVorher = spiel->zustand().spieler.gesundheit;
        int schuesse = 0;
        for (int t = 0; t < sekunden(3.5f); ++t) {
            spiel->schritt({});
            schuesse += zaehle(*spiel, EreignisArt::GegnerSniper);
        }
        CHECK(schuesse == 0);
        CHECK(spiel->zustand().spieler.gesundheit == doctest::Approx(hpVorher));
    }

    // 3. Fairness: Kein blindes Wallhacking, wenn der Sniper den Spieler zuvor nie direkt gesehen hat.
    {
        const Block kiste = baueDeckung(BlockArt::Kiste, {2.2f, 0.9f, 1.5f}, {2.4f, 1.8f, 1.2f});
        auto spiel = neuesSpiel(freieFlaeche({kiste}), werte);
        spiel->setzePanzerung(0.0f);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({2.2f, 0.0f, 0.0f}, 0.0f); // von Anfang an hinter der Kiste versteckt
        const int g = spiel->setzeGegner(GegnerTyp::Sniper, {0.0f, 0.0f, 26.0f}, PI);
        REQUIRE_FALSE(sichtbarVomGegner(*spiel, g));
        // Spieler schießt einmal: Sniper hört den Schuss und geht in den Kampf, darf aber nicht blind durchschießen.
        spiel->schritt({TASTE_FEUERN, 0.0f, 0.0f});
        REQUIRE(spiel->gegnerImKampf(g));
        const float hpVorher = spiel->zustand().spieler.gesundheit;
        int schuesse = 0;
        for (int t = 0; t < sekunden(3.5f); ++t) {
            spiel->schritt({});
            schuesse += zaehle(*spiel, EreignisArt::GegnerSniper);
        }
        CHECK(schuesse == 0);
        CHECK(spiel->zustand().spieler.gesundheit == doctest::Approx(hpVorher));
    }
}

// ---------------------------------------------------------------------------
// Infiltrator-Upgrade: Keine Warnung, Backstab 115 vs Frontal 60, echtes Rücken-
// Flankieren, einmaliger taktischer Rauch, deterministische Ausweich-Haken.
// ---------------------------------------------------------------------------

TEST_CASE("Infiltrator-Upgrade: Keine Warnung, Backstab 115 vs Frontalstich 60 und neue TOML-Werte") {
    const auto werte = ladeTestWerte();
    const InfiltratorWerte& in = werte->infiltrator;
    CHECK(in.gesundheit == doctest::Approx(70.0f));
    CHECK(in.schaden == doctest::Approx(6.0f));
    CHECK(in.warnAbstand == doctest::Approx(0.0f));
    CHECK(in.flankeBis == doctest::Approx(4.5f));
    CHECK(in.messerSchaden == doctest::Approx(60.0f));
    CHECK(in.messerRueckenSchaden == doctest::Approx(115.0f));
    CHECK(in.messerRueckenWinkel == doctest::Approx(75.0f));
    CHECK(in.rauchDauer == doctest::Approx(7.0f));
    CHECK(in.rauchRadius == doctest::Approx(4.2f));
    CHECK(in.hakenWeite == doctest::Approx(2.6f));
    CHECK(in.hakenTakt == doctest::Approx(0.75f));

    // Reine Messerschaden-Messung ohne MP-Streutreffer.
    const auto nurMesser = werteMit([](Werte& w) {
        w.infiltrator.trefferNah = 0.0f;
        w.infiltrator.trefferFern = 0.0f;
    });

    auto messeStich = [&](Vec3 gegnerOrt, float gegnerRichtung) {
        auto spiel = neuesSpiel(freieFlaeche(), nurMesser);
        spiel->setzePanzerung(0.0f);
        spiel->setzeGegnerStehen(true);
        spiel->versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f); // Spieler blickt nach +Z
        spiel->setzeGegner(GegnerTyp::Infiltrator, gegnerOrt, gegnerRichtung);
        const float hpVorher = spiel->zustand().spieler.gesundheit;
        int warnungen = 0;
        bool getroffen = false;
        for (int t = 0; t < sekunden(5.0f) && !getroffen; ++t) {
            spiel->schritt({});
            warnungen += zaehle(*spiel, EreignisArt::GegnerNah);
            for (const Ereignis& e : spiel->ereignisse()) {
                if (e.art == EreignisArt::GegnerMesser && e.wert == 1) getroffen = true;
            }
        }
        REQUIRE(getroffen);
        CHECK(warnungen == 0);
        return hpVorher - spiel->zustand().spieler.gesundheit;
    };

    // Frontal (+Z) und seitlich (90°): normaler Stich = 60 Schaden.
    CHECK(messeStich({0.0f, 0.0f, 1.4f}, PI) == doctest::Approx(60.0f));
    CHECK(messeStich({1.4f, 0.0f, 0.0f}, -0.5f * PI) == doctest::Approx(60.0f));
    // Direkt von hinten (-Z) und schräg von hinten (45° hinter dem Rücken, innerhalb ±75°): Rückenstich = 115 Schaden!
    CHECK(messeStich({0.0f, 0.0f, -1.4f}, 0.0f) == doctest::Approx(115.0f));
    CHECK(messeStich({1.0f, 0.0f, -1.0f}, -0.25f * PI) == doctest::Approx(115.0f));
}

TEST_CASE("Infiltrator-Upgrade: Echtes Ruecken-Flankieren anhand der Spieler-Blickrichtung") {
    // Rauch kurz abschalten, um die reine Flanken-Route um das Sichtfeld herum in den Rücken zu messen.
    const auto ohneRauch = werteMit([](Werte& w) { w.infiltrator.rauchDauer = 0.0f; });

    // Fall 1: Spieler blickt nach +Z (gier = 0), Infiltrator startet frontal bei z = +22 -> umläuft in den Rücken (z < -0,5).
    {
        auto spiel = neuesSpiel(freieFlaeche(), ohneRauch);
        spiel->setzeUnverwundbar(true);
        spiel->versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const int g = spiel->setzeGegner(GegnerTyp::Infiltrator, {0.0f, 0.0f, 22.0f}, PI);
        float maxSeite = 0.0f, minZ = 100.0f;
        int stichTakt = -1;
        Vec3 stichOrt;
        for (int t = 0; t < sekunden(16.0f) && stichTakt < 0; ++t) {
            spiel->schritt({});
            const Vec3 p = gegner(*spiel, g).figur.pos;
            maxSeite = std::max(maxSeite, std::fabs(p.x));
            minZ = std::min(minZ, p.z);
            if (zaehle(*spiel, EreignisArt::GegnerMesser) > 0) {
                stichTakt = t;
                stichOrt = p;
            }
        }
        MESSAGE("Infiltrator-Flanke (+Z Blick): max |x| = " << maxSeite << " m, min z = " << minZ << " m, Stich bei ("
                                                            << stichOrt.x << ", " << stichOrt.z << ")");
        REQUIRE(stichTakt >= 0);
        CHECK(maxSeite > 5.0f);
        CHECK(minZ < -0.5f); // wirklich hinter den Rücken des Spielers gelaufen
    }

    // Fall 2: Spieler blickt nach -Z (gier = PI), Infiltrator startet frontal bei z = -22 -> umläuft in den Rücken (z > +0,5).
    {
        auto spiel = neuesSpiel(freieFlaeche(), ohneRauch);
        spiel->setzeUnverwundbar(true);
        spiel->versetzeSpieler({0.0f, 0.0f, 0.0f}, PI);
        const int g = spiel->setzeGegner(GegnerTyp::Infiltrator, {0.0f, 0.0f, -22.0f}, 0.0f);
        float maxSeite = 0.0f, maxZ = -100.0f;
        int stichTakt = -1;
        for (int t = 0; t < sekunden(16.0f) && stichTakt < 0; ++t) {
            spiel->schritt({0, PI, 0.0f});
            const Vec3 p = gegner(*spiel, g).figur.pos;
            maxSeite = std::max(maxSeite, std::fabs(p.x));
            maxZ = std::max(maxZ, p.z);
            if (zaehle(*spiel, EreignisArt::GegnerMesser) > 0) stichTakt = t;
        }
        MESSAGE("Infiltrator-Flanke (-Z Blick): max |x| = " << maxSeite << " m, max z = " << maxZ << " m");
        REQUIRE(stichTakt >= 0);
        CHECK(maxSeite > 5.0f);
        CHECK(maxZ > 0.5f); // spiegelt sauber mit der Blickrichtung des Spielers
    }
}

TEST_CASE("Infiltrator-Upgrade: Einmalige taktische Rauchwolke blockiert Sicht und loest Gegenflanke aus") {
    const auto werte = ladeTestWerte();

    // 1. Frontal auf Distanz entdeckt -> genau eine echte Rauchwolke, die Sichtlinien tatsächlich blockiert.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f); // Blick direkt nach +Z auf den Infiltrator
        const int g = spiel->setzeGegner(GegnerTyp::Infiltrator, {0.0f, 0.0f, 18.0f}, PI);
        int rauchStarts = 0;
        bool sichtBlockiert = false;
        for (int t = 0; t < sekunden(4.0f); ++t) {
            spiel->schritt({});
            rauchStarts += zaehle(*spiel, EreignisArt::RauchStart);
            if (!spiel->zustand().rauch.empty() && !sichtbarVomGegner(*spiel, g)) sichtBlockiert = true;
        }
        MESSAGE("Infiltrator frontal entdeckt: Rauch-Starts " << rauchStarts << ", aktive Wolken "
                                                            << spiel->zustand().rauch.size() << ", Sicht blockiert "
                                                            << sichtBlockiert);
        CHECK(rauchStarts == 1);
        CHECK(spiel->zustand().rauch.size() == 1);
        CHECK(sichtBlockiert);
    }

    // 2. Angeschossen (schaut vorher weg, bemerkt Spieler also erst durch den Treffer) -> zündet sofort seinen einmaligen Rauch.
    {
        auto spiel = neuesSpiel(freieFlaeche(), werte);
        spiel->setzeUnverwundbar(true);
        spiel->versetzeSpieler({0.0f, 0.0f, 0.0f}, PI);
        const int g = spiel->setzeGegner(GegnerTyp::Infiltrator, {12.0f, 0.0f, 12.0f}, 0.25f * PI); // schaut weg
        const SoldatZustand& gz = gegner(*spiel, g);
        const Blick blick = zieleAuf(*spiel, gz.figur.pos + Vec3{0.0f, 1.15f, 0.0f});
        laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 10, blick.gier, blick.neigung);
        REQUIRE(spiel->zustand().rauch.empty()); // vorher kein Rauch gezündet
        int rauchStarts = 0;
        for (int t = 0; t < sekunden(1.0f) && rauchStarts == 0; ++t) {
            const Blick b = zieleAuf(*spiel, gz.figur.pos + Vec3{0.0f, 1.15f, 0.0f});
            spiel->schritt({TASTE_ZIELEN | (t == 0 ? TASTE_FEUERN : 0u), b.gier, b.neigung});
            rauchStarts += zaehle(*spiel, EreignisArt::RauchStart);
        }
        CHECK(rauchStarts == 1);
        // Noch einmal länger laufen lassen: niemals ein zweiter Rauch!
        for (int t = 0; t < sekunden(4.0f); ++t) {
            spiel->schritt({});
            rauchStarts += zaehle(*spiel, EreignisArt::RauchStart);
        }
        CHECK(rauchStarts == 1);
    }
}

TEST_CASE("Infiltrator-Upgrade: Deterministische Ausweich-Haken (Zickzack) im Sprint") {
    const auto ohneRauch = werteMit([](Werte& w) { w.infiltrator.rauchDauer = 0.0f; });
    auto laufeHaken = [&]() {
        auto spiel = neuesSpiel(freieFlaeche(), ohneRauch);
        spiel->setzeUnverwundbar(true);
        // Spieler schaut nach -Z: Infiltrator bei +Z ist bereits hinter ihm und sprintet im Zickzack heran.
        spiel->versetzeSpieler({0.0f, 0.0f, 0.0f}, PI);
        const int g = spiel->setzeGegner(GegnerTyp::Infiltrator, {0.0f, 0.0f, 26.0f}, PI);
        int richtung = 0, wechsel = 0;
        Vec3 vorher = gegner(*spiel, g).figur.pos;
        for (int t = 0; t < sekunden(6.0f); ++t) {
            spiel->schritt({0, PI, 0.0f});
            const Vec3 p = gegner(*spiel, g).figur.pos;
            const float vx = (p.x - vorher.x) * static_cast<float>(TAKTE_PRO_SEKUNDE);
            vorher = p;
            if (abstandFlach(p, {}) < 4.0f) break;
            if (vx > 0.8f && richtung != 1) {
                if (richtung != 0) ++wechsel;
                richtung = 1;
            } else if (vx < -0.8f && richtung != -1) {
                if (richtung != 0) ++wechsel;
                richtung = -1;
            }
        }
        return std::pair<int, std::uint64_t>{wechsel, spiel->pruefsumme()};
    };
    const auto a = laufeHaken();
    const auto b = laufeHaken();
    MESSAGE("Infiltrator Zickzack-Haken: " << a.first << " Richtungswechsel im Sprint");
    CHECK(a.first >= 2);
    CHECK(a.second == b.second); // 100 % deterministisch
}
