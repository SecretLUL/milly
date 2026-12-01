// Tests für Track B (Mega-Update v9): Spezial-Wellen, Mid-Wave Mini-Aufträge (HVT & Nachschub-Kiste),
// seltene Beute-Drops & Leih-Waffen, Buffs und Killstreak-Belohnungen (UAV, Mörserschlag, Kampf-Overdrive).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"

#include <cmath>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

Karte offeneWellenKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return k;
}

template <typename Aenderung>
std::shared_ptr<const Werte> werteMit(Aenderung aenderung) {
    Werte w = *ladeTestWerte();
    aenderung(w);
    return std::make_shared<const Werte>(w);
}

// Tötet einen Gegner zuverlässig per Messerstich von hinten.
void toeteGegnerPerMesser(Spiel& spiel, const Werte& werte, std::size_t idx) {
    const SoldatZustand& g = spiel.zustand().soldaten[idx];
    const float r = g.figur.richtung;
    const Vec3 hinter = g.figur.pos - Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
    spiel.versetzeSpieler(hinter, r);
    spiel.schritt({0, r, 0.0f});
    spiel.schritt({TASTE_MESSER, r, 0.0f});
    laufe(spiel, 0, sekunden(werte.messer.dauer) + 3, r, 0.0f);
}

bool hatEreignis(const Spiel& spiel, EreignisArt art) {
    for (const Ereignis& e : spiel.ereignisse()) {
        if (e.art == art) return true;
    }
    return false;
}

} // namespace

TEST_CASE("Events: Spezial-Wellen Vorschau in der Pause ab Welle 3, deterministisch ohne direkte Wiederholung") {
    const auto werte = werteMit([](Werte& w) {
        w.wellen.gegnerStart = 1;
        w.wellen.gegnerProWelle = 0;
        w.wellen.pause = 2.0f;
        w.wellen.erscheinenAbstand = 0.0f;
    });

    auto simuliereBisWelle = [&](std::uint64_t saat, int zielWelle, std::vector<SpezialWelle>& vorschauen) {
        Spiel spiel(offeneWellenKarte(), werte, saat);
        spiel.setzeUnverwundbar(true);
        spiel.setzeGegnerStehen(true);
        spiel.starteWelle(2);
        for (int w = 2; w < zielWelle; ++w) {
            // Warten bis Gegner gespawnt ist, dann alle Gegner töten -> Pause -> nächste Welle
            for (int t = 0; t < sekunden(5.0f) && spiel.lebendeSoldaten() == 0; ++t) spiel.schritt({});
            REQUIRE(spiel.lebendeSoldaten() >= 1);
            for (std::size_t i = 0; i < spiel.zustand().soldaten.size(); ++i) {
                if (spiel.zustand().soldaten[i].lebt) {
                    toeteGegnerPerMesser(spiel, *werte, i);
                }
            }
            for (int t = 0; t < 15 && spiel.zustand().wellen.phase != WellenPhase::Pause; ++t) spiel.schritt({});
            REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Pause);
            vorschauen.push_back(spiel.zustand().wellen.spezialVorschau);
            // Pause ablaufen lassen -> nächste Welle startet
            laufe(spiel, 0, sekunden(werte->wellen.pause) + 5);
            REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Kampf);
            REQUIRE(spiel.zustand().wellen.welle == w + 1);
        }
    };

    std::vector<SpezialWelle> laufA, laufB;
    simuliereBisWelle(42, 7, laufA);
    simuliereBisWelle(42, 7, laufB);
    REQUIRE(laufA.size() == 5); // Vorschauen für Wellen 3, 4, 5, 6, 7
    CHECK(laufA == laufB);      // 100 % deterministisch bei gleicher Saat
    CHECK(laufA[0] != SpezialWelle::Keine); // Welle 3 = Spezial-Welle
    CHECK(laufA[1] == SpezialWelle::Keine); // Welle 4 = normal
    CHECK(laufA[2] == SpezialWelle::Keine); // Welle 5 = normal
    CHECK(laufA[3] != SpezialWelle::Keine); // Welle 6 = Spezial-Welle
    CHECK(laufA[3] != laufA[0]);            // keine zwei gleichen Spezial-Wellen hintereinander
    CHECK(laufA[4] == SpezialWelle::Keine); // Welle 7 = normal
}

TEST_CASE("Events: Stromausfall verkürzt Gegner-Sichtweite, gibt +25 % XP-Bonus und meldet StromAn nach Wellenende") {
    const auto werte = ladeTestWerte();
    // Soldat-Sichtweite normal = 42 m, Stromausfall = 42 * 0.72 = 30.24 m.
    auto pruefeEntdeckung = [&](SpezialWelle aktiv, float abstand) {
        Spiel spiel(offeneWellenKarte(), werte, 11);
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();
        spiel.testSetzeSpezialWelle(SpezialWelle::Keine, aktiv);
        const int g = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, abstand}, PI);
        REQUIRE(g >= 0);
        for (int t = 0; t < sekunden(4.5f); ++t) {
            spiel.schritt({});
            if (spiel.gegnerImKampf(g)) return true;
        }
        return false;
    };

    CHECK(pruefeEntdeckung(SpezialWelle::Keine, 35.0f));
    CHECK_FALSE(pruefeEntdeckung(SpezialWelle::Stromausfall, 35.0f));
    CHECK(pruefeEntdeckung(SpezialWelle::Stromausfall, 20.0f));

    // XP-Bonus (+25 %) & StromAn-Ereignis beim Wellenende
    const auto miniWerte = werteMit([](Werte& w) {
        w.wellen.gegnerStart = 1;
        w.wellen.gegnerProWelle = 0;
        w.wellen.erscheinenAbstand = 0.0f;
        w.serien = SerienWerte{};
        w.medaillen = MedaillenWerte{};
    });
    auto killXpBei = [&](SpezialWelle vorschau, bool* stromAnGemeldet) {
        Spiel spiel(offeneWellenKarte(), miniWerte, 15);
        spiel.setzeUnverwundbar(true);
        spiel.setzeGegnerStehen(true);
        spiel.testSetzeSpezialWelle(vorschau, SpezialWelle::Keine);
        spiel.starteWelle(3);
        for (int t = 0; t < sekunden(3.0f) && spiel.lebendeSoldaten() == 0; ++t) spiel.schritt({});
        REQUIRE(spiel.lebendeSoldaten() == 1);
        const SoldatZustand& g = spiel.zustand().soldaten[0];
        const float r = g.figur.richtung;
        spiel.versetzeSpieler(g.figur.pos - Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f, r);
        spiel.schritt({0, r, 0.0f});
        bool sahStromAn = false;
        spiel.schritt({TASTE_MESSER, r, 0.0f});
        for (int t = 0; t < sekunden(miniWerte->messer.dauer) + 5; ++t) {
            spiel.schritt({0, r, 0.0f});
            for (const Ereignis& e : spiel.ereignisse()) {
                if (e.art == EreignisArt::SpezialWelleAnkuendigung &&
                    e.wert == static_cast<int>(SpezialWelle::Stromausfall) && e.staerke < 0.0f) {
                    sahStromAn = true;
                }
            }
        }
        if (stromAnGemeldet) *stromAnGemeldet = sahStromAn;
        return spiel.zustand().anzeige.xpGesamt;
    };

    const int xpNormal = killXpBei(SpezialWelle::Keine, nullptr);
    bool stromAn = false;
    const int xpStrom = killXpBei(SpezialWelle::Stromausfall, &stromAn);
    CHECK(xpStrom > xpNormal);
    CHECK(stromAn);
}

TEST_CASE("Events: Spezial-Wellen Überfall (Stürmer/Infiltratoren + schnellerer Spawn) und Juggernaut-Einsatz") {
    const auto werte = werteMit([](Werte& w) {
        w.wellen.gleichzeitig = w.wellen.gleichzeitigSpaet = 64;
        w.wellen.erscheinenAbstand = 1.0f;
    });

    // 1) Überfall: 65 % Stürmer, Rest Infiltratoren, schnelleres Erscheinen
    {
        Spiel normal(baueIndustriegelaende(), werte, 7);
        normal.setzeUnverwundbar(true);
        normal.starteWelle(3);
        laufe(normal, 0, sekunden(6.0f));
        const int lebendNormal = normal.lebendeSoldaten();

        Spiel ueberfall(baueIndustriegelaende(), werte, 7);
        ueberfall.setzeUnverwundbar(true);
        ueberfall.testSetzeSpezialWelle(SpezialWelle::Ueberfall, SpezialWelle::Keine);
        ueberfall.starteWelle(3);
        CHECK(ueberfall.zustand().wellen.spezialAktiv == SpezialWelle::Ueberfall);
        laufe(ueberfall, 0, sekunden(6.0f));
        CHECK(ueberfall.lebendeSoldaten() > lebendNormal); // schnellerer Spawn!

        laufe(ueberfall, 0, sekunden(25.0f));
        int stuermer = 0, infiltratoren = 0, andere = 0;
        for (const SoldatZustand& g : ueberfall.zustand().soldaten) {
            if (g.typ == GegnerTyp::Stuermer) ++stuermer;
            else if (g.typ == GegnerTyp::Infiltrator) ++infiltratoren;
            else ++andere;
        }
        CHECK(andere == 0);
        CHECK(stuermer == static_cast<int>(std::lround(ueberfall.zustand().wellen.gesamt *
                                                       werte->spezialWellen.ueberfallStuermerAnteil)));
        CHECK(infiltratoren == ueberfall.zustand().wellen.gesamt - stuermer);
    }

    // 2) Juggernaut-Einsatz: garantierter Juggernaut + Eskorte schon in Welle 3
    {
        Spiel jugg(baueIndustriegelaende(), werte, 9);
        jugg.setzeUnverwundbar(true);
        jugg.testSetzeSpezialWelle(SpezialWelle::JuggernautEinsatz, SpezialWelle::Keine);
        jugg.starteWelle(3);
        CHECK(jugg.zustand().wellen.spezialAktiv == SpezialWelle::JuggernautEinsatz);
        laufe(jugg, 0, sekunden(30.0f));
        int juggs = 0, grenadiere = 0, gepanzerte = 0;
        for (const SoldatZustand& g : jugg.zustand().soldaten) {
            if (g.typ == GegnerTyp::Juggernaut) ++juggs;
            else if (g.typ == GegnerTyp::Grenadier) ++grenadiere;
            else if (g.typ == GegnerTyp::Gepanzerter) ++gepanzerte;
        }
        CHECK(juggs >= 1);
        CHECK(grenadiere >= 1);
        CHECK(gepanzerte >= 1);
    }
}

TEST_CASE("Events: Mini-Auftrag HVT (HP-Boost, Helm, Belohnung bei Kill) und Nachschub-Kiste (Sichern + Garantierte Beute + Timeout)") {
    const auto werte = ladeTestWerte();

    // 1) HVT-Auftrag: automatisch ab Welle „abWelle“ nach startNachSek -> HP-Boost + Helm -> Kill bringt Team-XP & AuftragErledigt
    {
        const auto wFast = werteMit([](Werte& w) {
            // Im Spiel kommen Mini-Aufträge erst ab Welle 4 (config\waves.toml). Der Test legt die Welle selbst fest,
            // damit in Welle 2 nur einfache Söldner da sind und er nicht an der Balance-Zahl hängt.
            w.miniAuftrag.abWelle = 2;
            w.miniAuftrag.startNachSek = 1.0f;
            w.miniAuftrag.dauer = 20.0f;
            w.wellen.erscheinenAbstand = 0.0f;
        });
        Spiel spiel(offeneWellenKarte(), wFast, 23);
        spiel.setzeUnverwundbar(true);
        spiel.setzeGegnerStehen(true);
        spiel.starteWelle(2);
        laufe(spiel, 0, sekunden(1.5f));
        REQUIRE(spiel.zustand().wellen.auftragAktiv);
        REQUIRE(spiel.zustand().wellen.auftragArt == MiniAuftragArt::Hvt);
        const int idx = spiel.zustand().wellen.auftragZielIndex;
        REQUIRE(idx >= 0);
        REQUIRE(static_cast<std::size_t>(idx) < spiel.zustand().soldaten.size());
        const SoldatZustand& hvt = spiel.zustand().soldaten[static_cast<std::size_t>(idx)];
        CHECK(hvt.helm);
        CHECK(hvt.gesundheit > wFast->soldat.gesundheit * 1.1f);

        spiel.setzePanzerung(10.0f);
        const int xpVorher = spiel.zustand().anzeige.xpGesamt;
        // HVT per Messer von hinten töten (stehend, damit er sich nicht wegdreht)
        const float r = hvt.figur.richtung;
        const Vec3 hinter = hvt.figur.pos - Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
        spiel.versetzeSpieler(hinter, r);
        spiel.schritt({0, r, 0.0f});
        bool erledigt = false;
        spiel.schritt({TASTE_MESSER, r, 0.0f});
        for (int t = 0; t < sekunden(wFast->messer.dauer) + 5; ++t) {
            spiel.schritt({0, r, 0.0f});
            if (hatEreignis(spiel, EreignisArt::AuftragErledigt)) erledigt = true;
        }
        CHECK(erledigt);
        CHECK_FALSE(spiel.zustand().wellen.auftragAktiv);
        CHECK(spiel.zustand().wellen.auftragErledigt);
        CHECK(spiel.zustand().anzeige.xpGesamt >= xpVorher + wFast->miniAuftrag.hvtXp);
        CHECK(spiel.zustand().spieler.panzerung == doctest::Approx(spiel.zustand().spieler.panzerungMax));
    }

    // 2) Nachschub-Kiste: [E] halten sichert sie -> Team-XP, volle Panzerung & garantierte Episch/Legendär-Beute
    {
        Spiel spiel(offeneWellenKarte(), werte, 29);
        spiel.setzeUnverwundbar(true);
        spiel.setzeGegnerStehen(true);
        spiel.starteWelle(4);
        const Vec3 kisteOrt{4.0f, 0.0f, 0.0f};
        spiel.testSetzeMiniAuftrag(MiniAuftragArt::Nachschub, kisteOrt, -1, 30.0f);
        spiel.setzePanzerung(0.0f);
        spiel.versetzeSpieler(kisteOrt + Vec3{-1.0f, 0.0f, 0.0f}, 0.0f);

        const int xpVorher = spiel.zustand().anzeige.xpGesamt;
        bool erledigt = false;
        for (int t = 0; t < sekunden(werte->miniAuftrag.nachschubHalteDauer) + 12; ++t) {
            spiel.schritt({TASTE_PLATTE, 0.0f, 0.0f});
            if (hatEreignis(spiel, EreignisArt::AuftragErledigt)) {
                erledigt = true;
                break;
            }
        }
        CHECK(erledigt);
        CHECK_FALSE(spiel.zustand().wellen.auftragAktiv);
        CHECK(spiel.zustand().wellen.auftragErledigt);
        CHECK(spiel.zustand().anzeige.xpGesamt >= xpVorher + werte->miniAuftrag.nachschubXp);
        CHECK(spiel.zustand().spieler.panzerung == doctest::Approx(spiel.zustand().spieler.panzerungMax));
        bool selteneBeuteDa = false;
        for (const Beute& b : spiel.zustand().beute) {
            if (b.seltenheit == BeuteSeltenheit::Episch || b.seltenheit == BeuteSeltenheit::Legendaer) {
                selteneBeuteDa = true;
            }
        }
        CHECK(selteneBeuteDa);
    }

    // 3) Timeout: Ablauf meldet AuftragGescheitert und räumt die Nachschub-Kiste auf
    {
        Spiel spiel(offeneWellenKarte(), werte, 31);
        spiel.setzeUnverwundbar(true);
        spiel.setzeGegnerStehen(true);
        spiel.starteWelle(4);
        spiel.testSetzeMiniAuftrag(MiniAuftragArt::Nachschub, {12.0f, 0.0f, 0.0f}, -1, 0.5f);
        bool gescheitert = false;
        for (int t = 0; t < sekunden(1.0f); ++t) {
            spiel.schritt({});
            if (hatEreignis(spiel, EreignisArt::AuftragGescheitert)) gescheitert = true;
        }
        CHECK(gescheitert);
        CHECK_FALSE(spiel.zustand().wellen.auftragAktiv);
        CHECK_FALSE(spiel.zustand().wellen.auftragErledigt);
        for (const WeltObjekt& o : spiel.zustand().weltObjekte) {
            CHECK(o.art != WeltObjektArt::NachschubKiste);
        }
    }
}

TEST_CASE("Events: Seltene Beute-Drops (Titan-Platten, Adrenalin, Überladung) & deterministische Leih-Waffe") {
    const auto werte = ladeTestWerte();

    // 1) Selten: Titan-Platten (volle Panzerung + +2 Ersatzplatten)
    {
        Spiel spiel(offeneWellenKarte(), werte, 5);
        spiel.stoppeWellen();
        spiel.setzePanzerung(20.0f);
        const int plattenVorher = spiel.zustand().spieler.ersatzPlatten;
        Beute titan;
        titan.art = BEUTE_BUFF_PANZER;
        titan.seltenheit = BeuteSeltenheit::Selten;
        titan.ort = spiel.zustand().spieler.ort + Vec3{0.5f, 0.0f, 0.0f};
        spiel.zustandVeraenderbar().beute.push_back(titan);

        spiel.schritt({});
        CHECK(spiel.zustand().spieler.panzerung == doctest::Approx(spiel.zustand().spieler.panzerungMax));
        CHECK(spiel.zustand().spieler.ersatzPlatten == plattenVorher + 2);
        CHECK(spiel.zustand().beute.empty());
    }

    // 2) Episch: Überladung (+25 % Schaden) & Adrenalin (+20 % Tempo)
    {
        Spiel spiel(offeneWellenKarte(), werte, 5);
        spiel.stoppeWellen();
        const float basisSchaden = spiel.waffe().schaden;
        const float basisTempo = spiel.waffe().laufTempoFaktor;

        Beute schadenDrop;
        schadenDrop.art = BEUTE_BUFF_SCHADEN;
        schadenDrop.seltenheit = BeuteSeltenheit::Episch;
        schadenDrop.ort = spiel.zustand().spieler.ort + Vec3{0.4f, 0.0f, 0.0f};
        spiel.zustandVeraenderbar().beute.push_back(schadenDrop);
        spiel.schritt({});
        CHECK(spiel.zustand().spieler.buffSchadenRest > 40.0f);
        CHECK((spiel.zustand().spieler.buffMaske & 1u) != 0);
        CHECK(spiel.waffe().schaden == doctest::Approx(basisSchaden * werte->beute.schadenBuffFaktor));

        Beute tempoDrop;
        tempoDrop.art = BEUTE_BUFF_TEMPO;
        tempoDrop.seltenheit = BeuteSeltenheit::Episch;
        tempoDrop.ort = spiel.zustand().spieler.ort + Vec3{-0.4f, 0.0f, 0.0f};
        spiel.zustandVeraenderbar().beute.push_back(tempoDrop);
        spiel.schritt({});
        CHECK(spiel.zustand().spieler.buffTempoRest > 40.0f);
        CHECK((spiel.zustand().spieler.buffMaske & 2u) != 0);
        CHECK(spiel.waffe().laufTempoFaktor == doctest::Approx(basisTempo * werte->beute.tempoBuffFaktor));
    }

    // 3) Legendär: Leih-Waffe — per [E] aufnehmen, voll gemoddet & 100 % deterministisch aus (waffe, saat)
    {
        auto nimmLeih = [&](std::uint32_t saat) {
            Spiel spiel(offeneWellenKarte(), werte, 13);
            spiel.stoppeWellen();
            Beute leih;
            leih.art = BEUTE_LEIHWAFFE;
            leih.seltenheit = BeuteSeltenheit::Legendaer;
            leih.waffe = static_cast<int>(WaffenKlasse::Mp);
            leih.saat = saat;
            leih.ort = spiel.zustand().spieler.ort + Vec3{0.8f, 0.0f, 0.0f};
            spiel.zustandVeraenderbar().beute.push_back(leih);

            // Ohne [E] bleibt die Leih-Waffe liegen (kein versehentliches Überschreiben beim Drüberlaufen!)
            spiel.schritt({});
            CHECK(spiel.zustand().beute.size() == 1);
            CHECK(spiel.zustand().spieler.kannInteragieren);
            CHECK(spiel.zustand().spieler.interaktionArt == 4);

            // Mit [E] aufnehmen
            spiel.schritt({TASTE_PLATTE, 0.0f, 0.0f});
            CHECK(spiel.zustand().beute.empty());
            CHECK(spiel.zustand().spieler.hatLeihwaffe);
            CHECK(spiel.waffe().klasse == WaffenKlasse::Mp);
            CHECK(spiel.bau().anzahl() >= 4);
            CHECK_FALSE(spiel.bau().in(Slot::Kosmetik).empty());
            return spiel.bau();
        };

        const Bau bauA = nimmLeih(98765u);
        const Bau bauB = nimmLeih(98765u);
        CHECK(bauA == bauB);
    }
}

TEST_CASE("Events: Killstreaks (UAV, Mörserschlag mit Kills, Kampf-Overdrive) und Reset bei Tod") {
    const auto werte = werteMit([](Werte& w) {
        w.killstreaks.uavKills = 2;
        w.killstreaks.moerserKills = 3;
        w.killstreaks.overdriveKills = 4;
        w.killstreaks.moerserVorwarnung = 0.4f;
        w.killstreaks.moerserDauer = 0.6f;
        w.killstreaks.moerserStreuung = 1.0f;
    });

    Spiel spiel(offeneWellenKarte(), werte, 19);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();
    const float basisSchaden = spiel.waffe().schaden;
    const float basisTempo = spiel.waffe().laufTempoFaktor;

    // 4 Gegner nacheinander töten -> alle 3 Killstreaks werden freigeschaltet!
    int bereitGesehen = 0;
    for (int k = 0; k < 4; ++k) {
        const Vec3 ort{static_cast<float>(k * 3), 0.0f, 8.0f};
        const int g = spiel.setzeGegner(GegnerTyp::Soldat, ort, 0.0f);
        REQUIRE(g >= 0);
        spiel.versetzeSpieler(ort + Vec3{0.0f, 0.0f, -1.2f}, 0.0f);
        laufe(spiel, 0, 2);
        spiel.schritt({TASTE_MESSER, 0.0f, 0.0f});
        for (int t = 0; t < sekunden(werte->messer.dauer) + 3; ++t) {
            spiel.schritt({});
            if (hatEreignis(spiel, EreignisArt::KillstreakBereit)) ++bereitGesehen;
        }
    }
    CHECK(spiel.zustand().spieler.killstreak == 4);
    CHECK(bereitGesehen == 3);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 0x7u) == 0x7u);

    // 1) UAV auslösen (Taste 4 / TASTE_STREAK_1)
    spiel.schritt({TASTE_STREAK_1, 0.0f, 0.0f});
    CHECK(hatEreignis(spiel, EreignisArt::UavAktiv));
    CHECK(spiel.zustand().wellen.uavRest == doctest::Approx(werte->killstreaks.uavDauer).epsilon(0.05));
    CHECK(spiel.zustand().wellen.uavBesitzer == 0);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 1u) == 0);
    laufe(spiel, 0, sekunden(2.0f));
    CHECK(spiel.zustand().wellen.uavRest < werte->killstreaks.uavDauer - 1.5f);

    // 2) Mörserschlag auslösen (Variante A: [5] zieht Zielgerät, Linksklick bestätigt)
    const int ziel1 = spiel.setzeGegner(GegnerTyp::Soldat, {0.0f, 0.0f, 18.0f}, PI);
    const int ziel2 = spiel.setzeGegner(GegnerTyp::Soldat, {0.8f, 0.0f, 18.5f}, PI);
    REQUIRE(ziel1 >= 0);
    REQUIRE(ziel2 >= 0);
    spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
    spiel.schritt({0, 0.0f, -0.09f});
    spiel.schritt({TASTE_STREAK_2, 0.0f, -0.09f});
    CHECK(spiel.zustand().spieler.moerserZielt);
    CHECK(spiel.zustand().spieler.moerserZielGueltig);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0);
    spiel.schritt({TASTE_FEUERN, 0.0f, -0.09f});
    CHECK_FALSE(spiel.zustand().spieler.moerserZielt);
    CHECK(hatEreignis(spiel, EreignisArt::MoerserAnflug));
    CHECK(spiel.zustand().moerserZiele.size() == static_cast<std::size_t>(werte->killstreaks.moerserSalven));
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) == 0);

    bool moerserExplosion = false;
    bool moerserEinschlag = false;
    bool killstreakQuelle = false;
    for (int t = 0; t < sekunden(2.5f); ++t) {
        spiel.schritt({});
        for (const Ereignis& e : spiel.ereignisse()) {
            if (e.art == EreignisArt::Explosion && e.wert == EXPLOSION_MOERSER) moerserExplosion = true;
            if (e.art == EreignisArt::MoerserEinschlag) moerserEinschlag = true;
        }
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
            if (fe.art == FortschrittsEreignis::Art::Kill && fe.quelle == KillQuelle::Killstreak) {
                killstreakQuelle = true;
            }
        }
    }
    CHECK(moerserExplosion);
    CHECK(moerserEinschlag);
    CHECK(killstreakQuelle);
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(ziel1)].lebt);
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(ziel2)].lebt);
    CHECK(spiel.zustand().moerserZiele.empty());

    // 3) Kampf-Overdrive auslösen (Taste 6 / TASTE_STREAK_3)
    spiel.schritt({TASTE_STREAK_3, 0.0f, 0.0f});
    CHECK(hatEreignis(spiel, EreignisArt::OverdriveAktiv));
    CHECK((spiel.zustand().spieler.buffMaske & 4u) != 0);
    CHECK(spiel.waffe().schaden == doctest::Approx(basisSchaden * werte->killstreaks.overdriveSchadenFaktor));
    CHECK(spiel.waffe().laufTempoFaktor == doctest::Approx(basisTempo * werte->killstreaks.overdriveTempoFaktor));

    // 4) Tod setzt Killstreak auf 0 zurück
    spiel.setzeUnverwundbar(false);
    spiel.schadeSpieler(999.0f, {0.0f, 0.0f, 10.0f});
    spiel.schritt({});
    CHECK(spiel.zustand().spieler.tot);
    CHECK(spiel.zustand().spieler.killstreak == 0);
}

TEST_CASE("Events: Leihwaffe kompletter Lebenszyklus (Original-Bau, 2. Leihwaffe, Wellenende und Leermunition)") {
    // 1) Original + Bau sichern, 2. Leihwaffe ueberschreibt nicht Original, Wellenende stellt Original + Bau wieder her.
    {
        const auto werte = werteMit([](Werte& w) {
            w.wellen.gegnerStart = 1;
            w.wellen.gegnerProWelle = 0;
            w.wellen.erscheinenAbstand = 0.0f;
            w.wellen.pause = 2.0f;
        });
        Loadout lo;
        lo.primaer = WaffenKlasse::Sturmgewehr;
        lo.bauVon(WaffenKlasse::Sturmgewehr).in(Slot::Optik) = "holo";
        lo.bauVon(WaffenKlasse::Sturmgewehr).in(Slot::Kosmetik) = "camo_gold";
        lo.bauVon(WaffenKlasse::Mp).in(Slot::Optik) = "red_dot";
        lo.bauVon(WaffenKlasse::Lmg).in(Slot::Optik) = "scope_4x";

        Spiel spiel(offeneWellenKarte(), werte, 71, lo);
        spiel.setzeUnverwundbar(true);
        spiel.setzeGegnerStehen(true);
        spiel.starteWelle(2);
        for (int t = 0; t < sekunden(3.0f) && spiel.lebendeSoldaten() == 0; ++t) spiel.schritt({});
        REQUIRE(spiel.lebendeSoldaten() == 1);

        // 1. Leihwaffe (MP) per [E] aufnehmen.
        Beute leih1;
        leih1.art = BEUTE_LEIHWAFFE;
        leih1.seltenheit = BeuteSeltenheit::Legendaer;
        leih1.waffe = static_cast<int>(WaffenKlasse::Mp);
        leih1.saat = 11111u;
        leih1.ort = spiel.zustand().spieler.ort + Vec3{0.7f, 0.0f, 0.0f};
        spiel.zustandVeraenderbar().beute.push_back(leih1);
        spiel.schritt({TASTE_PLATTE, 0.0f, 0.0f});
        REQUIRE(spiel.zustand().spieler.hatLeihwaffe);
        CHECK(spiel.zustand().spieler.leihwaffePlatz == 0);
        CHECK(spiel.zustand().spieler.leihwaffeSaat == 11111u);
        CHECK(spiel.waffe().klasse == WaffenKlasse::Mp);
        spiel.schritt({});

        // 2. Leihwaffe (LMG) aufnehmen -> stellt MP-Bau wieder her und behält Original-Sturmgewehr gesichert!
        Beute leih2;
        leih2.art = BEUTE_LEIHWAFFE;
        leih2.seltenheit = BeuteSeltenheit::Legendaer;
        leih2.waffe = static_cast<int>(WaffenKlasse::Lmg);
        leih2.saat = 22222u;
        leih2.ort = spiel.zustand().spieler.ort + Vec3{0.7f, 0.0f, 0.0f};
        spiel.zustandVeraenderbar().beute.push_back(leih2);
        spiel.schritt({TASTE_PLATTE, 0.0f, 0.0f});
        REQUIRE(spiel.zustand().spieler.hatLeihwaffe);
        CHECK(spiel.zustand().spieler.leihwaffePlatz == 0);
        CHECK(spiel.zustand().spieler.leihwaffeSaat == 22222u);
        CHECK(spiel.waffe().klasse == WaffenKlasse::Lmg);
        CHECK(spiel.loadout().bauVon(WaffenKlasse::Mp).in(Slot::Optik) == "red_dot");
        spiel.schritt({});

        // Welle beenden (Gegner töten) -> automatische Rückgabe stellt Original-Sturmgewehr + alle Bauten wieder her!
        for (std::size_t i = 0; i < spiel.zustand().soldaten.size(); ++i) {
            if (spiel.zustand().soldaten[i].lebt) toeteGegnerPerMesser(spiel, *werte, i);
        }
        for (int t = 0; t < 20 && spiel.zustand().wellen.phase != WellenPhase::Pause; ++t) spiel.schritt({});
        REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Pause);
        CHECK_FALSE(spiel.zustand().spieler.hatLeihwaffe);
        CHECK(spiel.zustand().spieler.leihwaffePlatz == 255);
        CHECK(spiel.zustand().spieler.leihwaffeSaat == 0u);
        CHECK(spiel.waffe().klasse == WaffenKlasse::Sturmgewehr);
        CHECK(spiel.bau().in(Slot::Optik) == "holo");
        CHECK(spiel.bau().in(Slot::Kosmetik) == "camo_gold");
        CHECK(spiel.loadout().bauVon(WaffenKlasse::Lmg).in(Slot::Optik) == "scope_4x");
    }

    // 2) Komplett leere Munition (0/0) gibt die Leihwaffe automatisch zurück und stellt Original + Bau wieder her.
    {
        const auto werte = werteMit([](Werte& w) {
            w.pistole.magazin = 3;
            w.pistole.reserveMagazine = 0;
        });
        Loadout lo;
        lo.primaer = WaffenKlasse::Sturmgewehr;
        lo.bauVon(WaffenKlasse::Sturmgewehr).in(Slot::Optik) = "red_dot";
        lo.bauVon(WaffenKlasse::Sturmgewehr).in(Slot::Kosmetik) = "camo_magma";

        Spiel spiel(offeneWellenKarte(), werte, 72, lo);
        spiel.setzeUnverwundbar(true);
        spiel.stoppeWellen();

        Beute leih;
        leih.art = BEUTE_LEIHWAFFE;
        leih.seltenheit = BeuteSeltenheit::Legendaer;
        leih.waffe = static_cast<int>(WaffenKlasse::Deagle);
        leih.saat = 33333u;
        leih.ort = spiel.zustand().spieler.ort + Vec3{0.6f, 0.0f, 0.0f};
        spiel.zustandVeraenderbar().beute.push_back(leih);
        spiel.schritt({TASTE_PLATTE, 0.0f, 0.0f});
        REQUIRE(spiel.zustand().spieler.hatLeihwaffe);
        REQUIRE(spiel.waffe().klasse == WaffenKlasse::Deagle);

        // Munition und Reserve direkt auf 0/0 setzen (simuliert leergeschossene Leihwaffe) -> nach 0,40 s Rückgabe!
        spiel.zustandVeraenderbar().waffe.munition = 0;
        spiel.zustandVeraenderbar().waffe.reserve = 0;
        spiel.zustandVeraenderbar().waffenPlaetze[0].munition = 0;
        spiel.zustandVeraenderbar().waffenPlaetze[0].reserve = 0;

        laufe(spiel, 0, sekunden(0.6f));
        CHECK_FALSE(spiel.zustand().spieler.hatLeihwaffe);
        CHECK(spiel.waffe().klasse == WaffenKlasse::Sturmgewehr);
        CHECK(spiel.bau().in(Slot::Optik) == "red_dot");
        CHECK(spiel.bau().in(Slot::Kosmetik) == "camo_magma");
    }
}

TEST_CASE("Events: Mörser-Zielgerät (Variante A Abbruch, Himmel-Check, Dach-Warnung & schnelle Salve)") {
    const auto werte = ladeTestWerte();
    Karte k = offeneWellenKarte();
    // Dachplatte im Norden (+Z) zwischen z = 12..24, x = -6..6 auf Höhe 6 m; Süden (-Z) bleibt freier Himmel.
    k.bloecke.push_back({{0.0f, 6.0f, 18.0f}, {12.0f, 0.4f, 12.0f}, 0x555555, 0.0f, 0.0f, BlockArt::Wand});

    Spiel spiel(k, werte, 101);
    spiel.setzeUnverwundbar(true);
    spiel.stoppeWellen();
    spiel.zustandVeraenderbar().spieler.streakBereitMaske = (1u << 1); // Mörser-Platz bereit

    // 1) [5] aktiviert Zielgerät ohne Verbrauch; Rechtsklick, erneut [5] und Waffenwechsel brechen ohne Verbrauch ab.
    spiel.schritt({TASTE_STREAK_2, 0.0f, -0.10f});
    CHECK(spiel.zustand().spieler.moerserZielt);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0);
    CHECK(spiel.zustand().waffe.schussNummer == 0);
    spiel.schritt({0, 0.0f, -0.10f});

    spiel.schritt({TASTE_ZIELEN, 0.0f, -0.10f});
    CHECK_FALSE(spiel.zustand().spieler.moerserZielt);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0);
    spiel.schritt({0, 0.0f, -0.10f});

    spiel.schritt({TASTE_STREAK_2, 0.0f, -0.10f});
    REQUIRE(spiel.zustand().spieler.moerserZielt);
    spiel.schritt({0, 0.0f, -0.10f});
    spiel.schritt({TASTE_STREAK_2, 0.0f, -0.10f});
    CHECK_FALSE(spiel.zustand().spieler.moerserZielt);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0);
    spiel.schritt({0, 0.0f, -0.10f});

    spiel.schritt({TASTE_STREAK_2, 0.0f, -0.10f});
    REQUIRE(spiel.zustand().spieler.moerserZielt);
    spiel.schritt({0, 0.0f, -0.10f});
    spiel.schritt({TASTE_WAFFE_2, 0.0f, -0.10f});
    CHECK_FALSE(spiel.zustand().spieler.moerserZielt);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0);
    laufe(spiel, 0, sekunden(0.4f));

    // 2) Blick in den Himmel: ungültiges Ziel -> Linksklick löst nichts aus und schießt keine Waffe ab.
    spiel.schritt({TASTE_STREAK_2, 0.0f, 0.80f});
    REQUIRE(spiel.zustand().spieler.moerserZielt);
    CHECK_FALSE(spiel.zustand().spieler.moerserZielGueltig);
    spiel.schritt({0, 0.0f, 0.80f});
    spiel.schritt({TASTE_FEUERN, 0.0f, 0.80f});
    CHECK(spiel.zustand().spieler.moerserZielt);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) != 0);
    CHECK(spiel.zustand().waffe.schussNummer == 0);
    spiel.schritt({0, 0.0f, 0.80f});

    // 3) Dach-Warnung unter dem Dach (+Z, Boden bei z ~ 16 m) vs. freier Himmel (-Z).
    spiel.schritt({0, 0.0f, -0.10f});
    CHECK(spiel.zustand().spieler.moerserZielGueltig);
    CHECK(spiel.zustand().spieler.moerserDachBlockiert);

    spiel.schritt({0, PI, -0.10f});
    CHECK(spiel.zustand().spieler.moerserZielGueltig);
    CHECK_FALSE(spiel.zustand().spieler.moerserDachBlockiert);
    const Vec3 zielOrt = spiel.zustand().spieler.moerserZielOrt;

    // 4) Linksklick fordert Salve an (ohne Waffenschuss), engere Streuung & schnellere Einschlagzeiten.
    spiel.schritt({TASTE_FEUERN, PI, -0.10f});
    CHECK_FALSE(spiel.zustand().spieler.moerserZielt);
    CHECK((spiel.zustand().spieler.streakBereitMaske & 2u) == 0);
    CHECK(spiel.zustand().waffe.schussNummer == 0);
    REQUIRE(spiel.zustand().moerserZiele.size() == static_cast<std::size_t>(werte->killstreaks.moerserSalven));

    const float minRest = werte->killstreaks.moerserVorwarnung;
    const float maxRest = werte->killstreaks.moerserVorwarnung + werte->killstreaks.moerserDauer;
    for (std::size_t i = 0; i < spiel.zustand().moerserZiele.size(); ++i) {
        const MoerserZiel& mz = spiel.zustand().moerserZiele[i];
        CHECK(mz.rest >= minRest - 0.05f);
        CHECK(mz.rest <= maxRest + 0.05f);
        const float dist = std::hypot(mz.ort.x - zielOrt.x, mz.ort.z - zielOrt.z);
        if (i == 0) CHECK(dist <= 0.05f);
        else CHECK(dist <= werte->killstreaks.moerserStreuung + 0.05f);
    }
}
