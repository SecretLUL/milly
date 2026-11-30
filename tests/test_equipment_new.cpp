// Automatische Tests für Track A (Mega-Update v9): Molotov, C4, Claymore, Stim-Spritze,
// Feld-Ausrüstung (Munitionskiste / Plattenkiste inkl. Koop-benutztMaske) und RPG-7.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"

#include <cmath>
#include <memory>

using namespace milly;
using namespace testhilfe;

namespace {

Karte wellenFreiKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return k;
}

std::unique_ptr<Spiel> spielMitLoadout(const Loadout& l, std::shared_ptr<const Werte> werte, bool unverwundbar = true) {
    auto s = std::make_unique<Spiel>(wellenFreiKarte(), std::move(werte), 42, l);
    s->stoppeWellen();
    s->setzeUnverwundbar(unverwundbar);
    s->setzeGegnerStehen(true);
    return s;
}

bool hatEreignis(const Spiel& spiel, EreignisArt art, int* wertAus = nullptr) {
    for (const Ereignis& e : spiel.ereignisse()) {
        if (e.art == art) {
            if (wertAus) *wertAus = e.wert;
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("Molotov: zerschellt beim Aufprall, erzeugt Feuerfeld und verursacht anhaltenden Brandschaden") {
    const auto werte = ladeTestWerte();
    Loadout l;
    l.toedlich = ToedlichArt::Molotov;
    auto spiel = spielMitLoadout(l, werte, false);
    const int gegner = spiel->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 9.5f}, PI);
    REQUIRE(gegner >= 0);

    // Molotov nach vorn werfen (leicht nach unten, damit er nah am Gegner landet).
    const int vorWurf = spiel->zustand().spieler.splitterGranaten;
    REQUIRE(vorWurf >= 1);
    spiel->schritt({TASTE_GRANATE, 0.0f, -0.20f});
    CHECK(spiel->zustand().spieler.splitterGranaten == vorWurf - 1);
    REQUIRE_FALSE(spiel->zustand().granaten.empty());
    CHECK(spiel->zustand().granaten.back().art == GRANATE_MOLOTOV);

    bool gebrochen = false;
    for (int t = 0; t < sekunden(3.0f); ++t) {
        spiel->schritt({0, 0.0f, -0.20f});
        if (hatEreignis(*spiel, EreignisArt::MolotovBruch)) {
            gebrochen = true;
            break;
        }
    }
    REQUIRE(gebrochen);
    REQUIRE(spiel->zustand().feuerfelder.size() == 1);

    // Gegner genau ins Feuerfeld setzen und DoT prüfen.
    const Vec3 ffOrt = spiel->zustand().feuerfelder[0].ort;
    const int opfer = spiel->setzeGegner(GegnerTyp::Soldat, ffOrt + Vec3{0.4f, 0.0f, 0.0f}, 0.0f);
    REQUIRE(opfer >= 0);
    const float hpStart = spiel->zustand().soldaten[static_cast<std::size_t>(opfer)].gesundheit;

    laufe(*spiel, 0, sekunden(1.5f));
    const SoldatZustand& sOpfer = spiel->zustand().soldaten[static_cast<std::size_t>(opfer)];
    CHECK(sOpfer.gesundheit < hpStart - 30.0f);

    // Eigenschaden prüfen: Spieler ins eigene Feuer stellen (Panzerung + Gesundheit sinken).
    spiel->versetzeSpieler(ffOrt + Vec3{0.2f, 0.0f, 0.0f}, 0.0f);
    const float spPanzerVor = spiel->zustand().spieler.panzerung;
    const float spHpVor = spiel->zustand().spieler.gesundheit;
    laufe(*spiel, 0, sekunden(0.8f));
    CHECK((spiel->zustand().spieler.panzerung < spPanzerVor || spiel->zustand().spieler.gesundheit < spHpVor));

    // Nach Ablauf der Brenndauer verschwindet das Feuerfeld wieder.
    laufe(*spiel, 0, sekunden(werte->molotov.dauer + 0.5f));
    CHECK(spiel->zustand().feuerfelder.empty());
}

TEST_CASE("C4: klebt an Oberflaeche, meldet C4Klebt und zuendet per H oder G mit hohem Anti-Panzer-Schaden") {
    const auto werte = ladeTestWerte();
    Loadout l;
    l.toedlich = ToedlichArt::C4;
    auto spiel = spielMitLoadout(l, werte, true);

    // C4 werfen -> fliegt als GRANATE_C4 -> klebt als WeltObjektArt::C4.
    spiel->schritt({TASTE_GRANATE, 0.0f, -0.35f});
    REQUIRE_FALSE(spiel->zustand().granaten.empty());
    CHECK(spiel->zustand().granaten.back().art == GRANATE_C4);

    bool geklebt = false;
    for (int t = 0; t < sekunden(3.0f); ++t) {
        spiel->schritt({0, 0.0f, -0.35f});
        if (hatEreignis(*spiel, EreignisArt::C4Klebt)) {
            geklebt = true;
            break;
        }
    }
    REQUIRE(geklebt);
    REQUIRE(spiel->zustand().spieler.hatC4Aktiv);
    REQUIRE(spiel->zustand().weltObjekte.size() == 1);
    CHECK(spiel->zustand().weltObjekte[0].art == WeltObjektArt::C4);

    // Gepanzerten Gegner direkt neben dem C4 platzieren.
    const Vec3 c4Ort = spiel->zustand().weltObjekte[0].ort;
    const int gep = spiel->setzeGegner(GegnerTyp::Gepanzerter, c4Ort + Vec3{0.8f, 0.0f, 0.0f}, 0.0f);
    REQUIRE(gep >= 0);

    // Per Taste H (TASTE_C4_ZUENDEN) fernzünden!
    spiel->schritt({TASTE_C4_ZUENDEN, 0.0f, 0.0f});
    CHECK(hatEreignis(*spiel, EreignisArt::C4Zuenden));
    int explWert = -1;
    CHECK(hatEreignis(*spiel, EreignisArt::Explosion, &explWert));
    CHECK(explWert == EXPLOSION_C4);
    CHECK_FALSE(spiel->zustand().spieler.hatC4Aktiv);
    CHECK(spiel->zustand().weltObjekte.empty());
    // C4 (280 Schaden * 1.5 Panzerfaktor) tötet oder verletzt den Gepanzerten massiv!
    CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(gep)].lebt);

    // Zweites C4 werfen (jetzt 0 übrig) -> erneutes Drücken von G zündet es direkt!
    REQUIRE(spiel->zustand().spieler.splitterGranaten == 1);
    spiel->schritt({TASTE_GRANATE, 0.0f, -0.35f});
    CHECK(spiel->zustand().spieler.splitterGranaten == 0);
    for (int t = 0; t < sekunden(3.0f) && !spiel->zustand().spieler.hatC4Aktiv; ++t) {
        spiel->schritt({0, 0.0f, -0.35f});
    }
    REQUIRE(spiel->zustand().spieler.hatC4Aktiv);
    spiel->schritt({TASTE_GRANATE, 0.0f, 0.0f});
    CHECK(hatEreignis(*spiel, EreignisArt::C4Zuenden));
    CHECK_FALSE(spiel->zustand().spieler.hatC4Aktiv);
}

TEST_CASE("Claymore: schaltet nach armZeit scharf und loest nur im vorderen Kegel aus") {
    const auto werte = ladeTestWerte();
    Loadout l;
    l.toedlich = ToedlichArt::Claymore;
    auto spiel = spielMitLoadout(l, werte, true);

    // Spieler schaut nach +Z (gier = 0) und platziert eine Claymore vor sich.
    spiel->schritt({TASTE_GRANATE, 0.0f, 0.0f});
    CHECK(hatEreignis(*spiel, EreignisArt::ClaymorePlatz));
    REQUIRE(spiel->zustand().weltObjekte.size() == 1);
    const WeltObjekt cm = spiel->zustand().weltObjekte[0];
    CHECK(cm.art == WeltObjektArt::Claymore);
    CHECK(cm.armRest > 0.0f);

    // Gegner HINTER der Claymore darf sie auch nach armZeit nicht auslösen.
    const int hinten = spiel->setzeGegner(GegnerTyp::Soldat, cm.ort + Vec3{0.0f, 0.0f, -1.8f}, 0.0f);
    REQUIRE(hinten >= 0);
    laufe(*spiel, 0, sekunden(werte->claymore.armZeit + 0.4f));
    REQUIRE(spiel->zustand().weltObjekte.size() == 1);
    CHECK(spiel->zustand().weltObjekte[0].ausloeseRest < 0.0f);
    CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(hinten)].lebt);

    // Gegner VOR der Claymore im Auslösekegel -> löst Klick aus und explodiert gerichtet!
    const int vorn = spiel->setzeGegner(GegnerTyp::Soldat, cm.ort + Vec3{0.0f, 0.0f, 2.0f}, PI);
    REQUIRE(vorn >= 0);

    bool geklickt = false;
    bool explodiert = false;
    int explWert = -1;
    for (int t = 0; t < sekunden(1.0f); ++t) {
        spiel->schritt({0, 0.0f, 0.0f});
        if (hatEreignis(*spiel, EreignisArt::ClaymoreAusloesen)) geklickt = true;
        if (hatEreignis(*spiel, EreignisArt::Explosion, &explWert)) {
            explodiert = true;
            break;
        }
    }
    CHECK(geklickt);
    REQUIRE(explodiert);
    CHECK(explWert == EXPLOSION_CLAYMORE);
    CHECK(spiel->zustand().weltObjekte.empty());
    CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(vorn)].lebt);
    CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(hinten)].lebt);
}

TEST_CASE("Stim-Spritze: heilt sofort bis Maximum und erhoeht das Lauftempo fuer speedDauer") {
    const auto werte = ladeTestWerte();
    Loadout l;
    l.taktik = TaktikArt::Stim;
    auto spiel = spielMitLoadout(l, werte, false);

    // Ohne Stim: Strecke beim 1-Sekunden-Lauf messen.
    auto spielNormal = spielMitLoadout(l, werte, true);
    laufe(*spielNormal, TASTE_VOR, sekunden(1.0f));
    const float wegNormal = std::hypot(spielNormal->zustand().spieler.ort.x, spielNormal->zustand().spieler.ort.z);

    // Spieler verletzen (Panzerung auf 0, HP reduzieren), dann Stim per Taste Q auslösen.
    spiel->setzePanzerung(0.0f);
    spiel->schadeSpieler(90.0f, {0.0f, 0.0f, 10.0f});
    const float hpVerletzt = spiel->zustand().spieler.gesundheit;
    REQUIRE(hpVerletzt < spiel->zustand().spieler.gesundheitMax - 50.0f);

    const int vorStim = spiel->zustand().spieler.taktischeGranaten;
    REQUIRE(vorStim >= 1);
    spiel->schritt({TASTE_TAKTISCH, 0.0f, 0.0f});
    CHECK(hatEreignis(*spiel, EreignisArt::StimNutzen));
    CHECK(spiel->zustand().spieler.taktischeGranaten == vorStim - 1);
    CHECK(spiel->zustand().spieler.gesundheit ==
          doctest::Approx(std::min(hpVerletzt + werte->stim.heilung, spiel->zustand().spieler.gesundheitMax)));
    CHECK(spiel->zustand().spieler.stimRest > werte->stim.speedDauer - 0.1f);
    CHECK(spiel->zustand().spieler.stimAnteil > 0.5f);

    // 1 Sekunde mit aktivem Stim laufen -> deutlich weiter als ohne Stim!
    const Vec3 startOrt = spiel->zustand().spieler.ort;
    laufe(*spiel, TASTE_VOR, sekunden(1.0f));
    const float wegStim = std::hypot(spiel->zustand().spieler.ort.x - startOrt.x,
                                     spiel->zustand().spieler.ort.z - startOrt.z);
    CHECK(wegStim > wegNormal * 1.12f);
}

TEST_CASE("Feld-Ausruestung: Zeit-Cooldown, Aktiv-Bonus, Max-1-Kiste, Plattenkiste und Koop-benutztMaske") {
    const auto werte = ladeTestWerte();

    SUBCASE("Solo: Start-Ladung 100 %, Zeit-Cooldown nur im Kampf, Kill-Bonus, Max 1 Kiste und [E]-Nutzung") {
        Loadout l;
        l.feld = FeldAusruestungArt::Munitionskiste;
        auto spiel = spielMitLoadout(l, werte, true);

        CHECK(werte->feld.startLadung == doctest::Approx(1.0f));
        CHECK(werte->feld.dauer < werte->feld.cooldownMunition);
        CHECK(werte->feld.cooldownMunition < werte->feld.cooldownPlatten);

        // Startladung ist sofort 100 % ab Rundenbeginn / Welle 1.
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(1.0f));

        // Munition und Granaten vorher verbrauchen.
        laufe(*spiel, TASTE_FEUERN, 6);
        spiel->schritt({TASTE_GRANATE, 0.0f, 0.0f});
        laufe(*spiel, 0, 10);
        const int magVorKiste = spiel->zustand().waffe.munition;
        const int granVorKiste = spiel->zustand().spieler.splitterGranaten;
        REQUIRE(magVorKiste < spiel->zustand().waffe.magazin);

        // Mit Taste C Munitionskiste aufstellen -> Cooldown startet bei 0.0.
        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        int platzWert = -1;
        CHECK(hatEreignis(*spiel, EreignisArt::FeldKistePlatz, &platzWert));
        CHECK(platzWert == static_cast<int>(FeldAusruestungArt::Munitionskiste));
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(0.0f));
        REQUIRE(spiel->zustand().weltObjekte.size() == 1);
        CHECK(spiel->zustand().weltObjekte[0].art == WeltObjektArt::Munitionskiste);

        // Hinweis prüfen, dann mit [E] nutzen -> Munition & Granaten wieder voll!
        spiel->schritt({0, 0.0f, 0.0f});
        CHECK(spiel->zustand().spieler.kannInteragieren);
        CHECK(spiel->zustand().spieler.interaktionArt == 1);

        spiel->schritt({TASTE_PLATTE, 0.0f, 0.0f});
        CHECK(hatEreignis(*spiel, EreignisArt::FeldKisteNutzen));
        CHECK(spiel->zustand().waffe.munition == spiel->zustand().waffe.magazin);
        CHECK(spiel->zustand().spieler.splitterGranaten >= granVorKiste);
        CHECK(spiel->zustand().weltObjekte[0].ladungen == werte->feld.ladungen - 1);

        // Außerhalb aktiver Kampfwellen (z. B. Phase Aus/Vorbereitung) tickt der Cooldown NICHT.
        const float vorAus = spiel->zustand().spieler.feldLadung;
        laufe(*spiel, 0, sekunden(5.0f));
        CHECK(spiel->zustand().spieler.feldLadung == doctest::Approx(vorAus));

        // Während einer aktiven Kampfwelle tickt der Zeit-Cooldown proportional zu DT / cooldownMunition.
        auto spielKampf = std::make_unique<Spiel>(wellenFreiKarte(), werte, 43, l);
        spielKampf->setzeUnverwundbar(true);
        spielKampf->setzeGegnerStehen(true);
        spielKampf->starteWelle(1);
        spielKampf->zustandVeraenderbar().spieler.feldLadung = 0.0f;
        laufe(*spielKampf, 0, sekunden(6.0f));
        CHECK(spielKampf->zustand().spieler.feldLadung ==
              doctest::Approx(6.0f / werte->feld.cooldownMunition).epsilon(0.02));

        // Kill-Bonus (-1,5 s) gibt zusätzlichen Fortschritt pro eigenem Kill.
        const float vorKill = spielKampf->zustand().spieler.feldLadung;
        const int g = spielKampf->setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(g >= 0);
        const Blick b = zieleAuf(*spielKampf, {0.0f, 1.25f, 8.0f});
        laufe(*spielKampf, TASTE_ZIELEN, sekunden(spielKampf->waffe().zielzeit) + 8, b.gier, b.neigung);
        const float vorSchuss = spielKampf->zustand().spieler.feldLadung;
        int schussTakte = 0;
        for (; schussTakte < sekunden(1.5f) && spielKampf->zustand().soldaten[static_cast<std::size_t>(g)].lebt; ++schussTakte) {
            spielKampf->schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
        }
        REQUIRE_FALSE(spielKampf->zustand().soldaten[static_cast<std::size_t>(g)].lebt);
        const float erwarteterZeitZuwachs = static_cast<float>(schussTakte) * (1.0f / 60.0f) / werte->feld.cooldownMunition;
        const float erwarteterKillBonus = werte->feld.killBonus / werte->feld.cooldownMunition;
        CHECK(spielKampf->zustand().spieler.feldLadung >= vorSchuss + erwarteterZeitZuwachs + erwarteterKillBonus * 0.9f);
        CHECK(vorSchuss >= vorKill);

        // Maximal 1 aktives Exemplar pro Spieler: zweite Kiste ersetzt die erste.
        spielKampf->zustandVeraenderbar().spieler.feldLadung = 1.0f;
        spielKampf->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(spielKampf->zustand().weltObjekte.size() == 1);
        spielKampf->zustandVeraenderbar().spieler.feldLadung = 1.0f;
        spielKampf->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        CHECK(spielKampf->zustand().weltObjekte.size() == 1);
    }

    SUBCASE("Solo: Plattenkiste laedt langsamer (75 s vs 60 s), fuellt Weste und gibt Ersatzplatten-Bonus") {
        Loadout l;
        l.feld = FeldAusruestungArt::Plattenkiste;
        auto spiel = std::make_unique<Spiel>(wellenFreiKarte(), werte, 44, l);
        spiel->setzeUnverwundbar(true);
        spiel->setzeGegnerStehen(true);
        spiel->starteWelle(1);
        spiel->zustandVeraenderbar().spieler.feldLadung = 0.0f;
        laufe(*spiel, 0, sekunden(6.0f));
        CHECK(spiel->zustand().spieler.feldLadung ==
              doctest::Approx(6.0f / werte->feld.cooldownPlatten).epsilon(0.02));
        CHECK(spiel->zustand().spieler.feldLadung < 6.0f / werte->feld.cooldownMunition);

        spiel->zustandVeraenderbar().spieler.feldLadung = 1.0f;
        spiel->setzePanzerung(20.0f);
        spiel->zustandVeraenderbar().spieler.ersatzPlatten = 1;

        spiel->schritt({TASTE_FELD_AUSRUESTUNG, 0.0f, 0.0f});
        REQUIRE(spiel->zustand().weltObjekte.size() == 1);
        CHECK(spiel->zustand().weltObjekte[0].art == WeltObjektArt::Plattenkiste);

        spiel->schritt({0, 0.0f, 0.0f});
        CHECK(spiel->zustand().spieler.kannInteragieren);
        CHECK(spiel->zustand().spieler.interaktionArt == 2);

        spiel->schritt({TASTE_PLATTE, 0.0f, 0.0f});
        CHECK(hatEreignis(*spiel, EreignisArt::FeldKisteNutzen));
        CHECK(spiel->zustand().spieler.panzerung == doctest::Approx(spiel->zustand().spieler.panzerungMax));
        CHECK(spiel->zustand().spieler.ersatzPlatten ==
              std::min(1 + werte->feld.plattenBonus, werte->panzer.ersatzMax));
    }

    SUBCASE("Koop: jeder Mitspieler darf dieselbe Kiste genau einmal nutzen und Aufheben gibt Cooldown-Bonus") {
        Werte wKoop = *werte;
        wKoop.splitter.eigenschadenFaktor = 2.5f;
        const auto wKoopPtr = std::make_shared<const Werte>(wKoop);
        Loadout l;
        l.feld = FeldAusruestungArt::Plattenkiste;
        auto spiel = std::make_unique<Spiel>(wellenFreiKarte(), wKoopPtr, 77, l);
        spiel->aktiviereKoop(true);
        spiel->stoppeWellen();
        REQUIRE(spiel->fuegeKoopSpielerHinzu(0, "Alpha", l, false));
        REQUIRE(spiel->fuegeKoopSpielerHinzu(1, "Bravo", l, false));

        // Kiste genau mittig zwischen beiden Spielern platzieren (für beide in [E]-Reichweite).
        const Vec3 p0 = spiel->zustandFuerSpieler(0).spieler.ort;
        const Vec3 p1 = spiel->zustandFuerSpieler(1).spieler.ort;
        WeltObjekt kiste;
        kiste.art = WeltObjektArt::Plattenkiste;
        kiste.besitzer = 0;
        kiste.ort = (p0 + p1) * 0.5f;
        kiste.dauer = 40.0f;
        kiste.ladungen = 4;
        kiste.benutztMaske = 0;
        spiel->zustandVeraenderbar().weltObjekte.push_back(kiste);

        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
        // Beide Spieler stehen nah an der Kiste; Spieler 0 drückt [E].
        std::array<Eingabe, MAX_KOOP_SPIELER> e{};
        e[0].tasten = TASTE_PLATTE;
        spiel->schrittKoop(e, aktiv);
        REQUIRE(spiel->zustand().weltObjekte.size() == 1);
        CHECK(spiel->zustand().weltObjekte[0].ladungen == 3);
        CHECK((spiel->zustand().weltObjekte[0].benutztMaske & 1u) != 0);

        // Spieler 0 drückt erneut [E] -> darf sie NICHT ein zweites Mal benutzen!
        spiel->schrittKoop({}, aktiv);
        spiel->schrittKoop(e, aktiv);
        CHECK(spiel->zustand().weltObjekte[0].ladungen == 3);

        // Spieler 1 drückt [E] -> darf dieselbe Kiste nutzen!
        std::array<Eingabe, MAX_KOOP_SPIELER> e1{};
        e1[1].tasten = TASTE_PLATTE;
        spiel->schrittKoop(e1, aktiv);
        CHECK(spiel->zustand().weltObjekte[0].ladungen == 2);
        CHECK(spiel->zustand().weltObjekte[0].benutztMaske == 0b11u);

        // Aufheben-Bonus (-5 s) im Koop prüfen: Spieler 1 am Boden -> Spieler 0 hebt auf.
        spiel->schrittKoop({}, aktiv);
        // Spieler 0 stellt eine Kiste ab (Cooldown = 0), Spieler 1 wird niedergelegt.
        std::array<Eingabe, MAX_KOOP_SPIELER> ePlatz{};
        ePlatz[0].tasten = TASTE_FELD_AUSRUESTUNG;
        spiel->schrittKoop(ePlatz, aktiv);
        CHECK(spiel->zustandFuerSpieler(0).spieler.feldLadung == doctest::Approx(0.0f));
        // Spieler 1 per direktem Schaden zu Boden schicken:
        // Da p0 und p1 nahe beieinander stehen (< KOOP_AUFHEBE_WEITE), kann Alpha direkt [E] halten.
        // Prüfe den Abstand: koopStartPunkt(0) = (-1.4,0,0), (1) = (+1.4,0,0) -> Abstand 2.8 > 2.6, daher Alpha näher bewegen.
        std::array<Eingabe, MAX_KOOP_SPIELER> eHin{};
        eHin[0].gier = PI * 0.5f;
        eHin[0].tasten = TASTE_VOR;
        for (int t = 0; t < 20; ++t) spiel->schrittKoop(eHin, aktiv);

        // Spieler 1 kocht eigene Granaten in der Hand, bis er am Boden liegt.
        for (int gWurf = 0; gWurf < 3 && !spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++gWurf) {
            std::array<Eingabe, MAX_KOOP_SPIELER> eGran{};
            eGran[1].tasten = TASTE_GRANATE;
            for (int t = 0; t < 200 && !spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++t) {
                spiel->schrittKoop(eGran, aktiv);
            }
            std::array<Eingabe, MAX_KOOP_SPIELER> eLeer{};
            spiel->schrittKoop(eLeer, aktiv);
        }
        REQUIRE(spiel->zustandFuerSpieler(1).spieler.amBodenLiegt);
        const float vorHebung = spiel->zustandFuerSpieler(0).spieler.feldLadung;
        std::array<Eingabe, MAX_KOOP_SPIELER> eHeb{};
        eHeb[0].tasten = TASTE_PLATTE;
        for (int t = 0; t < sekunden(KOOP_AUFHEBE_DAUER) + 10 && spiel->zustandFuerSpieler(1).spieler.amBodenLiegt; ++t) {
            spiel->schrittKoop(eHeb, aktiv);
        }
        REQUIRE_FALSE(spiel->zustandFuerSpieler(1).spieler.amBodenLiegt);
        CHECK(spiel->zustandFuerSpieler(0).spieler.feldLadung >=
              vorHebung + werte->feld.aufhebenBonus / werte->feld.cooldownPlatten - 0.01f);
    }
}

TEST_CASE("RPG-7: Rakete fliegt schnell und flach, explodiert mit EXPLOSION_RAKETE und Anti-Panzer-Bonus") {
    const auto werte = ladeTestWerte();
    Loadout l;
    l.sekundaer = WaffenKlasse::Rpg;
    auto spiel = spielMitLoadout(l, werte, true);

    // Auf Sekundärwaffe (RPG-7) wechseln.
    spiel->schritt({TASTE_WAFFE_2, 0.0f, 0.0f});
    laufe(*spiel, 0, sekunden(1.2f));
    REQUIRE(spiel->waffe().klasse == WaffenKlasse::Rpg);
    REQUIRE(spiel->waffe().projektilWirkung == ProjektilWirkung::Rakete);

    // Gepanzerter + Schildträger nebeneinander in 18 m Entfernung.
    const int gep = spiel->setzeGegner(GegnerTyp::Gepanzerter, {0.0f, 0.0f, 18.0f}, PI);
    const int jug = spiel->setzeGegner(GegnerTyp::Juggernaut, {2.0f, 0.0f, 18.0f}, PI);
    REQUIRE(gep >= 0);
    REQUIRE(jug >= 0);
    const float jugHpVor = spiel->zustand().soldaten[static_cast<std::size_t>(jug)].gesundheit;

    const Blick b = zieleAuf(*spiel, {0.0f, 1.25f, 18.0f});
    laufe(*spiel, TASTE_ZIELEN, sekunden(spiel->waffe().zielzeit) + 12, b.gier, b.neigung);
    spiel->schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
    CHECK(hatEreignis(*spiel, EreignisArt::RaketeAbschuss));
    REQUIRE_FALSE(spiel->zustand().granaten.empty());
    CHECK(spiel->zustand().granaten.back().art == GRANATE_RAKETE);

    bool explodiert = false;
    int explWert = -1;
    for (int t = 0; t < sekunden(2.0f); ++t) {
        spiel->schritt({0, b.gier, b.neigung});
        if (hatEreignis(*spiel, EreignisArt::Explosion, &explWert)) {
            explodiert = true;
            break;
        }
    }
    REQUIRE(explodiert);
    CHECK(explWert == EXPLOSION_RAKETE);
    // Gepanzerter fällt sofort; Juggernaut verliert dank 1.8x Anti-Panzer-Faktor massiven Schaden!
    CHECK_FALSE(spiel->zustand().soldaten[static_cast<std::size_t>(gep)].lebt);
    CHECK(spiel->zustand().soldaten[static_cast<std::size_t>(jug)].gesundheit < jugHpVor - 150.0f);

    // Attachment-Check: Tandem-Hohlladung erhöht Panzerungsschaden, Thermobar fügt Brand hinzu, Schnell erhöht Flugtempo.
    Bau bTandem, bThermo, bSchnell;
    bTandem.in(Slot::Munition) = "rakete_tandem";
    bThermo.in(Slot::Munition) = "rakete_thermobar";
    bSchnell.in(Slot::Munition) = "rakete_schnell";
    const WaffenWerte wBasis = berechneWaffe(*werte, Bau{}, WaffenKlasse::Rpg);
    const WaffenWerte wTandem = berechneWaffe(*werte, bTandem, WaffenKlasse::Rpg);
    const WaffenWerte wThermo = berechneWaffe(*werte, bThermo, WaffenKlasse::Rpg);
    const WaffenWerte wSchnell = berechneWaffe(*werte, bSchnell, WaffenKlasse::Rpg);
    CHECK(wTandem.schadenGepanzertFaktor > wBasis.schadenGepanzertFaktor);
    CHECK(wThermo.explosionsRadius > wBasis.explosionsRadius);
    CHECK(wThermo.brandDauer > 0.0f);
    CHECK(wSchnell.projektilTempo > wBasis.projektilTempo);
}

TEST_CASE("Integration: [E]-Prioritaet (Nachschub > Feld-Kiste > Leihwaffe > Platte) und Hardcore-Plattenwert") {
    const auto werte = ladeTestWerte();
    Loadout l;
    l.feld = FeldAusruestungArt::Munitionskiste;
    auto spiel = spielMitLoadout(l, werte, true);
    spiel->starteWelle(4);
    spiel->setzePanzerung(20.0f);
    spiel->zustandVeraenderbar().spieler.ersatzPlatten = 2;

    const Vec3 p = spiel->zustand().spieler.ort;
    // Alle 3 [E]-Ziele gleichzeitig in Reichweite: Nachschub-Kiste + Feld-Kiste + Leih-Waffe!
    spiel->testSetzeMiniAuftrag(MiniAuftragArt::Nachschub, p + Vec3{1.0f, 0.0f, 0.0f}, -1, 30.0f);
    WeltObjekt feldKiste;
    feldKiste.art = WeltObjektArt::Munitionskiste;
    feldKiste.besitzer = 0;
    feldKiste.ort = p + Vec3{-0.8f, 0.0f, 0.0f};
    feldKiste.dauer = 60.0f;
    feldKiste.ladungen = 2;
    spiel->zustandVeraenderbar().weltObjekte.push_back(feldKiste);

    Beute leih;
    leih.art = BEUTE_LEIHWAFFE;
    leih.seltenheit = BeuteSeltenheit::Legendaer;
    leih.waffe = static_cast<int>(WaffenKlasse::Mp);
    leih.saat = 12345u;
    leih.ort = p + Vec3{0.0f, 0.0f, 0.8f};
    spiel->zustandVeraenderbar().beute.push_back(leih);

    // 1. Nachschub-Kiste hat Vorrang (interaktionArt == 3); [E] halten startet KEINE Panzerplatte und verbraucht weder Kiste noch Leihwaffe!
    spiel->schritt({});
    CHECK(spiel->zustand().spieler.kannInteragieren);
    CHECK(spiel->zustand().spieler.interaktionArt == 3);
    spiel->schritt({TASTE_PLATTE, 0.0f, 0.0f});
    CHECK_FALSE(hatEreignis(*spiel, EreignisArt::PlatteStart));
    CHECK_FALSE(hatEreignis(*spiel, EreignisArt::FeldKisteNutzen));
    CHECK(spiel->zustand().spieler.plattenAnteil == doctest::Approx(0.0f));
    CHECK(spiel->zustand().wellen.auftragFortschritt > 0.0f);
    CHECK_FALSE(spiel->zustand().spieler.hatLeihwaffe);

    // 2. Nachschub-Auftrag beenden -> Feld-Kiste hat Vorrang vor Leih-Waffe (interaktionArt == 1)!
    spiel->testSetzeMiniAuftrag(MiniAuftragArt::Keiner, {}, -1, 0.0f);
    spiel->schritt({});
    CHECK(spiel->zustand().spieler.kannInteragieren);
    CHECK(spiel->zustand().spieler.interaktionArt == 1);
    spiel->schritt({TASTE_PLATTE, 0.0f, 0.0f});
    CHECK(hatEreignis(*spiel, EreignisArt::FeldKisteNutzen));
    CHECK_FALSE(hatEreignis(*spiel, EreignisArt::PlatteStart));
    CHECK_FALSE(spiel->zustand().spieler.hatLeihwaffe); // Leihwaffe blieb auf demselben [E]-Druck unberührt!

    // 3. Feld-Kiste bereits benutzt -> jetzt ist Leih-Waffe dran (interaktionArt == 4), ebenfalls ohne Platten-Start!
    spiel->schritt({});
    CHECK(spiel->zustand().spieler.kannInteragieren);
    CHECK(spiel->zustand().spieler.interaktionArt == 4);
    spiel->schritt({TASTE_PLATTE, 0.0f, 0.0f});
    CHECK(spiel->zustand().spieler.hatLeihwaffe);
    CHECK_FALSE(hatEreignis(*spiel, EreignisArt::PlatteStart));

    // 4. Keine Interaktion mehr in Reichweite -> Hinweis sauber auf 0 zurückgesetzt!
    spiel->schritt({});
    CHECK_FALSE(spiel->zustand().spieler.kannInteragieren);
    CHECK(spiel->zustand().spieler.interaktionArt == 0);

    // 5. Hardcore-Plattenwert: 1 eingesetzte Platte gibt exakt punkteProPlatte * spielerPanzerFaktor (25 statt 50).
    auto hcSpiel = spielMitLoadout(l, werte, true);
    hcSpiel->setzeHardcore(true);
    hcSpiel->setzePanzerung(0.0f);
    hcSpiel->zustandVeraenderbar().spieler.ersatzPlatten = 2;
    const float erwartetPlatte = werte->panzer.punkteProPlatte * werte->hardcore.spielerPanzerFaktor;
    hcSpiel->schritt({TASTE_PLATTE, 0.0f, 0.0f});
    CHECK(hatEreignis(*hcSpiel, EreignisArt::PlatteStart));
    for (int t = 0; t < sekunden(werte->panzer.einsetzenDauer + 0.3f); ++t) {
        hcSpiel->schritt({0, 0.0f, 0.0f});
        if (hatEreignis(*hcSpiel, EreignisArt::PlatteFertig)) break;
    }
    CHECK(hcSpiel->zustand().spieler.panzerung == doctest::Approx(erwartetPlatte));
}
