// Deterministische Kern-Tests für Meilenstein M1 von Phase 2 („Kommandant VEX“):
// Konfiguration, ~2,30 m Geometrie, 4 virtuelle Modul-OBBs, Ballistik-Treffer,
// Endboss-Wellen-Takt (10/20/30), Stromausfall-Helfer, garantierte Beute & Sieger-Buff (Dauer aus werte/gegner.toml).
#include <doctest/doctest.h>

#include "hilfe.h"
#include "kern/figuren.h"
#include "kern/netz.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

void laufeKoop(Spiel& spiel, const std::array<Eingabe, MAX_KOOP_SPIELER>& eing,
               const std::array<bool, MAX_KOOP_SPIELER>& aktiv, int takte) {
    for (int i = 0; i < takte; ++i) spiel.schrittKoop(eing, aktiv);
}

Karte offeneVexKarte() {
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

std::string entferneAbschnitt(const std::string& toml, const std::string& header) {
    const std::size_t pos = toml.find(header);
    if (pos == std::string::npos) return toml;
    const std::size_t next = toml.find("\n[", pos + header.size());
    if (next == std::string::npos) return toml.substr(0, pos);
    return toml.substr(0, pos) + toml.substr(next + 1);
}

bool hatEreignis(const Spiel& spiel, EreignisArt art) {
    for (const Ereignis& e : spiel.ereignisse()) {
        if (e.art == art) return true;
    }
    return false;
}

void messePoseHoehe(const FigurPose& pose, float* minY, float* maxY) {
    *minY = 1.0e9f;
    *maxY = -1.0e9f;
    for (const FigurTeil& teil : pose) {
        for (int ecke = 0; ecke < 8; ++ecke) {
            const Vec3 lokal{(ecke & 1) ? 0.5f : -0.5f, (ecke & 2) ? 0.5f : -0.5f, (ecke & 4) ? 0.5f : -0.5f};
            const Vec3 p = transformierePunkt(teil.welt, lokal);
            *minY = std::min(*minY, p.y);
            *maxY = std::max(*maxY, p.y);
        }
    }
}

struct ObbDaten {
    Vec3 mitte;
    Vec3 achsen[3];
    float halb[3];
};

ObbDaten obbAusMatrix(const Mat4& m) {
    ObbDaten o{};
    o.mitte = ortVon(m);
    for (int i = 0; i < 3; ++i) {
        const Vec3 v{m.m[i * 4 + 0], m.m[i * 4 + 1], m.m[i * 4 + 2]};
        const float l = laenge(v);
        o.achsen[i] = l > 1.0e-6f ? v * (1.0f / l) : Vec3{i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f};
        o.halb[i] = 0.5f * l;
    }
    return o;
}

bool quaderUeberlappen(const Mat4& aMat, const Mat4& bMat) {
    const ObbDaten a = obbAusMatrix(aMat);
    const ObbDaten b = obbAusMatrix(bMat);
    const Vec3 t = b.mitte - a.mitte;
    auto trennAchse = [&](Vec3 achse) {
        const float l = laenge(achse);
        if (l < 1.0e-6f) return false;
        const Vec3 n = achse * (1.0f / l);
        float ra = 0.0f, rb = 0.0f;
        for (int i = 0; i < 3; ++i) {
            ra += a.halb[i] * std::fabs(skalar(a.achsen[i], n));
            rb += b.halb[i] * std::fabs(skalar(b.achsen[i], n));
        }
        return std::fabs(skalar(t, n)) > ra + rb + 1.0e-4f;
    };
    for (int i = 0; i < 3; ++i) {
        if (trennAchse(a.achsen[i]) || trennAchse(b.achsen[i])) return false;
    }
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (trennAchse(kreuz(a.achsen[i], b.achsen[j]))) return false;
        }
    }
    return true;
}

Mat4 poseTeil(const FigurPose& pose, TeilArt art) {
    for (const FigurTeil& t : pose) {
        if (t.art == art) return t.welt;
    }
    return {};
}

void raeumeWelleAufPerMesser(Spiel& spiel, const Werte& werte, bool* sahBossXp = nullptr,
                            bool* sahVexAnkuendigung = nullptr) {
    for (int w = 0; w < 60 && spiel.lebendeSoldaten() == 0 && spiel.zustand().wellen.uebrig > 0; ++w) {
        spiel.schritt({});
        if (sahVexAnkuendigung && hatEreignis(spiel, EreignisArt::VexAnkuendigung)) *sahVexAnkuendigung = true;
    }
    auto pruefeEreignisse = [&]() {
        if (sahBossXp) {
            for (const XpMeldung& x : spiel.zustand().anzeige.xp) {
                if (x.art == XpArt::BossKill) *sahBossXp = true;
            }
        }
        if (sahVexAnkuendigung && hatEreignis(spiel, EreignisArt::VexAnkuendigung)) {
            *sahVexAnkuendigung = true;
        }
    };
    while (spiel.lebendeSoldaten() > 0) {
        std::size_t ziel = spiel.zustand().soldaten.size();
        for (std::size_t i = 0; i < spiel.zustand().soldaten.size(); ++i) {
            if (spiel.zustand().soldaten[i].lebt) {
                ziel = i;
                break;
            }
        }
        if (ziel >= spiel.zustand().soldaten.size()) break;
        const float r = spiel.zustand().soldaten[ziel].figur.richtung;
        const Vec3 hinter = spiel.zustand().soldaten[ziel].figur.pos - Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
        spiel.versetzeSpieler(hinter, r);
        while (spiel.zustand().soldaten[ziel].lebt) {
            spiel.schritt({0, r, 0.0f});
            pruefeEreignisse();
            spiel.schritt({TASTE_MESSER, r, 0.0f});
            pruefeEreignisse();
            for (int t = 0; t < sekunden(werte.messer.dauer) + 3; ++t) {
                spiel.schritt({0, r, 0.0f});
                pruefeEreignisse();
            }
        }
    }
}

// Variante A: Räumt reguläre Gegner einer Boss-Welle ab und läuft die reale Boss-Ankündigung + startVerzoegerung durch.
bool spawneBossFinaleSolo(Spiel& spiel, const Werte& werte, bool* sahAnkuendigung = nullptr) {
    spiel.testLeereRegulaereWelle();
    bool ankuend = false;
    const int maxTakte = sekunden(werte.bossWelle.startVerzoegerung + 0.6f);
    for (int t = 0; t < maxTakte; ++t) {
        spiel.schritt({});
        if (hatEreignis(spiel, EreignisArt::VexAnkuendigung)) ankuend = true;
        if (spiel.zustand().vex.aktiv) {
            if (sahAnkuendigung) *sahAnkuendigung = ankuend;
            return true;
        }
    }
    if (sahAnkuendigung) *sahAnkuendigung = ankuend;
    return spiel.zustand().vex.aktiv;
}

bool spawneBossFinaleKoop(Spiel& spiel, const Werte& werte, const std::array<bool, MAX_KOOP_SPIELER>& aktiv,
                          bool* sahAnkuendigung = nullptr) {
    spiel.testLeereRegulaereWelle();
    const std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    bool ankuend = false;
    const int maxTakte = sekunden(werte.bossWelle.startVerzoegerung + 0.6f);
    for (int t = 0; t < maxTakte; ++t) {
        spiel.schrittKoop(eing, aktiv);
        if (hatEreignis(spiel, EreignisArt::VexAnkuendigung)) ankuend = true;
        if (spiel.zustand().vex.aktiv) {
            if (sahAnkuendigung) *sahAnkuendigung = ankuend;
            return true;
        }
    }
    if (sahAnkuendigung) *sahAnkuendigung = ankuend;
    return spiel.zustand().vex.aktiv;
}

} // namespace

TEST_CASE("VEX M1 Config: Werte laden, Pruefsumme, Abwaertskompatibilitaet & unbekannte Schluessel") {
    const auto werte = ladeTestWerte();
    CHECK(werte->kommandantVex.gesundheit >= 10000.0f);
    CHECK(werte->kommandantVex.schildMax >= 3000.0f);
    CHECK(werte->kommandantVex.schildRegenSek == doctest::Approx(0.0f));
    CHECK(werte->kommandantVex.phase2Schwelle == doctest::Approx(0.66f));
    CHECK(werte->kommandantVex.phase3Schwelle == doctest::Approx(0.33f));
    CHECK(werte->kommandantVex.leibwaechterHpFaktor >= 0.50f);
    CHECK(werte->kommandantVex.leibwaechterHpFaktor <= 0.60f);
    CHECK(werte->kommandantVex.buffWellen == 3);
    CHECK(werte->bossWelle.abWelle == 10);
    CHECK(werte->bossWelle.alleWellen == 10);
    CHECK(NETZ_PROTOKOLL_VERSION == 15); // v15: Spieler-Profil (Aussehen im Hallo und LobbyZustand) // v13: Mini-Boss-maxHP, 1-HP-VEX-Schild (10p), Killstreak-Besitzer & Late-Join; v14: Feld/Killserien-Grundgerüst

    const std::string sp = liesDatei("spieler.toml");
    const std::string wa = liesDatei("waffen.toml");
    const std::string ge = liesDatei("gegner.toml");
    const std::string at = liesDatei("attachments.toml");
    const std::string we = liesDatei("wellen.toml");
    const std::string pe = liesDatei("perks.toml");

    // Minimale TOML-Dateien ohne [kommandant_vex] und [boss_welle] bleiben ladbar.
    const std::string geOhneVex = entferneAbschnitt(ge, "[kommandant_vex]");
    const std::string weOhneBoss = entferneAbschnitt(we, "[boss_welle]");
    std::string fehler;
    const auto ohne = ladeWerteAusText(sp, wa, geOhneVex, at, &fehler, &weOhneBoss, &pe, nullptr);
    REQUIRE_MESSAGE(ohne.has_value(), fehler);
    CHECK(ohne->pruefsumme != werte->pruefsumme);

    // Unbekannte Schlüssel in [kommandant_vex] und [boss_welle] werden abgewiesen.
    fehler.clear();
    const auto badVex = ladeWerteAusText(sp, wa, ge + "\nunsinn_vex = 1\n", at, &fehler, &we, &pe, nullptr);
    CHECK_FALSE(badVex.has_value());
    CHECK_FALSE(fehler.empty());

    fehler.clear();
    const std::string weBad = we + "\nunsinn_boss = 1\n";
    const auto badBoss = ladeWerteAusText(sp, wa, ge, at, &fehler, &weBad, &pe, nullptr);
    CHECK_FALSE(badBoss.has_value());
    CHECK_FALSE(fehler.empty());
}

TEST_CASE("VEX M1 Typ & Geometrie: ~6,52 m Gigant-Koerperhoehe ohne Auswirkung auf bestehende Gegner & 4 Modul-OBBs") {
    CHECK(static_cast<int>(GegnerTyp::KommandantVex) == 12);
    CHECK(GEGNER_TYPEN == 13);
    CHECK(istBossGegner(GegnerTyp::KommandantVex));
    CHECK(istEndboss(GegnerTyp::KommandantVex));
    CHECK(istSpezialistGegner(GegnerTyp::KommandantVex));
    CHECK_FALSE(istSchwerGepanzert(GegnerTyp::KommandantVex));
    CHECK(gegnerFuelle(GegnerTyp::KommandantVex) == doctest::Approx(3.15f));

    Figur soldat{}, jug{}, vex{};
    soldat.fuelle = gegnerFuelle(GegnerTyp::Soldat);
    jug.fuelle = gegnerFuelle(GegnerTyp::Juggernaut);
    vex.fuelle = gegnerFuelle(GegnerTyp::KommandantVex);

    float minS = 0, maxS = 0, minJ = 0, maxJ = 0, minV = 0, maxV = 0;
    const FigurPose poseVex = berechnePose(vex);
    messePoseHoehe(berechnePose(soldat), &minS, &maxS);
    messePoseHoehe(berechnePose(jug), &minJ, &maxJ);
    messePoseHoehe(poseVex, &minV, &maxV);

    CHECK(maxS > 1.65f);
    CHECK(maxS < 1.95f);
    CHECK(maxJ > 2.00f);
    CHECK(maxJ < 2.12f);
    CHECK(maxV >= 6.20f);
    CHECK(maxV <= 6.90f);
    CHECK(minV > -0.10f);
    CHECK(minV < 0.15f);

    const Mat4 brustVex = poseTeil(poseVex, TeilArt::Brust);
    const float brustBreite = laenge({brustVex.m[0], brustVex.m[1], brustVex.m[2]});
    CHECK(brustBreite > 2.1f);

    const VexModulGeometrie rw = berechneVexRaketenwerfer(vex);
    const VexModulGeometrie ml = berechneVexEnergieModul(vex, true);
    const VexModulGeometrie mr = berechneVexEnergieModul(vex, false);
    const VexModulGeometrie pz = berechneVexPanzerung(vex);

    // Alle 4 Modul-Mitten sind sauber voneinander getrennt und rahmen-Achsen haben Einheitslänge.
    CHECK(laenge(rw.mitte - ml.mitte) > 0.5f);
    CHECK(laenge(rw.mitte - mr.mitte) > 0.25f);
    CHECK(laenge(ml.mitte - mr.mitte) > 4.2f);
    CHECK(laenge(pz.mitte - ml.mitte) > 0.4f);
    CHECK(laenge({rw.rahmen.m[0], rw.rahmen.m[1], rw.rahmen.m[2]}) == doctest::Approx(1.0f).epsilon(0.01f));
    CHECK(laenge({pz.rahmen.m[4], pz.rahmen.m[5], pz.rahmen.m[6]}) == doctest::Approx(1.0f).epsilon(0.01f));

    // Keine OBB-Überlappung zwischen den 4 Modulen untereinander sowie mit Helm, Brust (inkl. Treffer-Toleranz)
    // und den Schulter-/Arm-Zonen über anschlag = 0.0 / 0.5 / 1.0 und Laufphasen hinweg.
    for (float anschlag : {0.0f, 0.5f, 1.0f}) {
        for (float phase : {0.0f, 1.5f, 3.0f}) {
            Figur f = vex;
            f.anschlag = anschlag;
            f.laufPhase = phase;
            f.schrittWeite = phase > 0.0f ? 1.0f : 0.0f;
            const FigurPose p = berechnePose(f);
            const Mat4 helm = poseTeil(p, TeilArt::Helm);
            const Mat4 brust = poseTeil(p, TeilArt::Brust) * skalierung({1.12f, 1.08f, 1.12f});
            const Mat4 arme[4] = {
                poseTeil(p, TeilArt::OberarmLinks) * skalierung({1.14f, 1.06f, 1.14f}),
                poseTeil(p, TeilArt::UnterarmLinks) * skalierung({1.14f, 1.06f, 1.14f}),
                poseTeil(p, TeilArt::OberarmRechts) * skalierung({1.14f, 1.06f, 1.14f}),
                poseTeil(p, TeilArt::UnterarmRechts) * skalierung({1.14f, 1.06f, 1.14f}),
            };
            const Mat4 mods[4] = {
                berechneVexRaketenwerfer(f).quader,
                berechneVexEnergieModul(f, true).quader,
                berechneVexEnergieModul(f, false).quader,
                berechneVexPanzerung(f).quader,
            };
            for (int i = 0; i < 4; ++i) {
                CHECK_FALSE(quaderUeberlappen(mods[i], helm));
                CHECK_FALSE(quaderUeberlappen(mods[i], brust));
                for (int j = i + 1; j < 4; ++j) {
                    CHECK_FALSE(quaderUeberlappen(mods[i], mods[j]));
                }
                if (i < 3) {
                    for (int a = 0; a < 4; ++a) {
                        CHECK_FALSE(quaderUeberlappen(mods[i], arme[a]));
                    }
                }
            }
        }
    }
}

TEST_CASE("VEX M1 Ballistik: Broadphase >= 2,8 m, alle 4 Modul-OBBs ueber anschlag 0/0.5/1, Kopf-Faktor & GRANATE_WERFER") {
    const auto werte = werteMit([](Werte& w) {
        w.sturmgewehr.streuungZiel = 0.0f;
        w.sturmgewehr.reichweiteVoll = 60.0f;
    });
    Spiel spiel(offeneVexKarte(), werte, 7);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();

    const Vec3 vexOrt{0.0f, 0.0f, 10.0f};
    const int idx = spiel.setzeGegner(GegnerTyp::KommandantVex, vexOrt, PI);
    REQUIRE(idx >= 0);

    const float erwarteterModulSchaden = werte->sturmgewehr.schaden * werte->sturmgewehr.schadenGepanzertFaktor;
    const float erwarteterArmSchaden = werte->sturmgewehr.schaden * werte->sturmgewehr.gliederFaktor *
                                       werte->kommandantVex.gliederFaktor * werte->sturmgewehr.schadenGepanzertFaktor;
    REQUIRE(std::fabs(erwarteterModulSchaden - erwarteterArmSchaden) > 2.0f);

    // Frontale Schüsse direkt auf alle 4 Modul-Mitten treffen exakt treffeVexModul (NICHT Ober-/Unterarme)
    // über anschlag = 0.0, 0.5 und 1.0 hinweg.
    for (float anschlag : {0.0f, 0.5f, 1.0f}) {
        INFO("anschlag = " << anschlag);
        Figur f = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].figur;
        f.pos = vexOrt;
        f.richtung = PI;
        f.anschlag = anschlag;

        const VexModulGeometrie mod[4] = {
            berechneVexRaketenwerfer(f),
            berechneVexEnergieModul(f, true),
            berechneVexEnergieModul(f, false),
            berechneVexPanzerung(f),
        };
        for (int m = 0; m < 4; ++m) {
            INFO("modul = " << m);
            spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
            const Blick b = zieleAuf(spiel, mod[m].mitte);
            laufe(spiel, TASTE_ZIELEN, 90, b.gier, b.neigung);
            SoldatZustand& vexMut = spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)];
            vexMut.figur.pos = vexOrt;
            vexMut.figur.richtung = PI;
            vexMut.figur.anschlag = anschlag;
            const float hpVorher = vexMut.gesundheit;
            spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
            const float delta = hpVorher - spiel.zustand().soldaten[static_cast<std::size_t>(idx)].gesundheit;
            CHECK(delta == doctest::Approx(erwarteterModulSchaden).epsilon(0.01f));
            laufe(spiel, TASTE_ZIELEN, 12, b.gier, b.neigung); // Feuerpause abwarten
        }
    }

    // Ist das Brustpanzer-Bit (0x08) gelöscht, gehen Schüsse auf die Panzerungsmitte direkt durch auf die Brust.
    spiel.zustandVeraenderbar().vex.modulMaske = 0x07u;
    {
        SoldatZustand& vexMut = spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)];
        vexMut.figur.pos = vexOrt;
        vexMut.figur.richtung = PI;
        vexMut.figur.anschlag = 1.0f;
        const VexModulGeometrie pz = berechneVexPanzerung(vexMut.figur);
        const Blick bBrust = zieleAuf(spiel, pz.mitte);
        laufe(spiel, TASTE_ZIELEN, 90, bBrust.gier, bBrust.neigung);
        spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)].figur.anschlag = 1.0f;
        const float hpVorher = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].gesundheit;
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, bBrust.gier, bBrust.neigung});
        const float delta = hpVorher - spiel.zustand().soldaten[static_cast<std::size_t>(idx)].gesundheit;
        const float erwarteterBrustSchaden = werte->sturmgewehr.schaden * werte->sturmgewehr.koerperFaktor *
                                             werte->kommandantVex.panzerFaktor *
                                             werte->sturmgewehr.schadenGepanzertFaktor;
        CHECK(delta == doctest::Approx(erwarteterBrustSchaden).epsilon(0.01f));
        laufe(spiel, TASTE_ZIELEN, 12, bBrust.gier, bBrust.neigung);
    }

    // Visier-Kopftreffer nutzt kommandantVex.kopfFaktor (aus realistischer Gefechtsdistanz 14 m).
    {
        spiel.versetzeSpieler({0.0f, 0.0f, -4.0f}, 0.0f);
        laufe(spiel, 0, 180, 0.0f, 0.0f); // Rückstoß komplett abklingen lassen
        SoldatZustand& vexMut = spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)];
        vexMut.figur.richtung = PI;
        vexMut.figur.anschlag = 1.0f;
        const Vec3 helmMitte = ortVon(poseTeil(berechnePose(vexMut.figur), TeilArt::Helm)) + Vec3{0.0f, 0.12f, 0.0f};
        const Blick bKopf = zieleAuf(spiel, helmMitte);
        laufe(spiel, TASTE_ZIELEN, 90, bKopf.gier, bKopf.neigung);
        const float hpVorher = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].gesundheit;
        spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, bKopf.gier, bKopf.neigung});
        const float delta = hpVorher - spiel.zustand().soldaten[static_cast<std::size_t>(idx)].gesundheit;
        const float erwarteterKopfSchaden = werte->sturmgewehr.schaden * werte->sturmgewehr.kopfFaktor *
                                            werte->kommandantVex.kopfFaktor *
                                            werte->sturmgewehr.schadenUngepanzertFaktor;
        CHECK(delta == doctest::Approx(erwarteterKopfSchaden).epsilon(0.01f));
    }

    // GRANATE_WERFER trifft VEX-Modul-OBBs direkt im Flug und ignoriert deaktivierte Module (modulMaske).
    {
        Spiel gwSpiel(offeneVexKarte(), werte, 11, loadoutMitWaffe(WaffenKlasse::Granatwerfer));
        gwSpiel.setzeUnverwundbar(true);
        gwSpiel.setzeGegnerStehen(true);
        gwSpiel.stoppeWellen();
        const int gwVex = gwSpiel.setzeGegner(GegnerTyp::KommandantVex, vexOrt, PI);
        REQUIRE(gwVex >= 0);
        REQUIRE(nimmInDieHand(gwSpiel, WaffenKlasse::Granatwerfer));
        gwSpiel.versetzeSpieler({0.0f, 0.0f, 6.0f}, 0.0f);
        laufe(gwSpiel, TASTE_ZIELEN, 30, 0.0f, 0.0f);
        const Figur vf = gwSpiel.zustand().soldaten[static_cast<std::size_t>(gwVex)].figur;
        const VexModulGeometrie ml = berechneVexEnergieModul(vf, true);
        const Blick bGw = zieleAuf(gwSpiel, ml.mitte);
        laufe(gwSpiel, TASTE_ZIELEN, 10, bGw.gier, bGw.neigung);
        const float hpVorher = gwSpiel.zustand().soldaten[static_cast<std::size_t>(gwVex)].gesundheit;
        gwSpiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, bGw.gier, bGw.neigung});
        REQUIRE(gwSpiel.zustand().granaten.size() == 1);
        CHECK(gwSpiel.zustand().granaten[0].art == GRANATE_WERFER);
        laufe(gwSpiel, 0, 16, bGw.gier, bGw.neigung);
        CHECK(gwSpiel.zustand().granaten.empty());
        CHECK(gwSpiel.zustand().soldaten[static_cast<std::size_t>(gwVex)].gesundheit < hpVorher);

        // Ist Bit 0x02 (linkes Energiemodul) gelöscht, fliegt die Granate am Modul-Ort vorbei, ohne sofort zu zünden.
        gwSpiel.zustandVeraenderbar().vex.modulMaske = 0x0Du;
        laufe(gwSpiel, TASTE_ZIELEN, 60, bGw.gier, bGw.neigung);
        gwSpiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, bGw.gier, bGw.neigung});
        REQUIRE(gwSpiel.zustand().granaten.size() == 1);
        laufe(gwSpiel, 0, 8, bGw.gier, bGw.neigung);
        CHECK(gwSpiel.zustand().granaten.size() == 1);
    }

    // Armbrust-Bolzen (GRANATE_BOLZEN) Helm-Kopftreffer nutzt ebenfalls kommandantVex.kopfFaktor (145 * 2.4 * 1.45 * 1.0 = 504.6).
    {
        const auto armWerte = werteMit([](Werte& w) {
            w.armbrust.streuungZiel = 0.0f;
            w.armbrust.reichweiteVoll = 60.0f;
        });
        Spiel bolzenSpiel(offeneVexKarte(), armWerte, 13, loadoutMitWaffe(WaffenKlasse::Armbrust));
        bolzenSpiel.setzeUnverwundbar(true);
        bolzenSpiel.setzeGegnerStehen(true);
        bolzenSpiel.stoppeWellen();
        const int bVex = bolzenSpiel.setzeGegner(GegnerTyp::KommandantVex, vexOrt, PI);
        REQUIRE(bVex >= 0);
        REQUIRE(nimmInDieHand(bolzenSpiel, WaffenKlasse::Armbrust));
        // Aus realistischer Gefechtsdistanz (14 m) schießen, damit die vorstehende Brustpanzerung des 5,5-m-Giganten
        // nicht steil von unten die Sichtlinie zum Helm verdeckt.
        bolzenSpiel.versetzeSpieler({0.0f, 0.0f, -4.0f}, 0.0f);
        laufe(bolzenSpiel, TASTE_ZIELEN, 90, 0.0f, 0.0f);
        SoldatZustand& vexMut = bolzenSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(bVex)];
        vexMut.figur.richtung = PI;
        vexMut.figur.anschlag = 1.0f;
        const Vec3 helmMitte = ortVon(poseTeil(berechnePose(vexMut.figur), TeilArt::Helm)) + Vec3{0.0f, 0.12f, 0.0f};
        const Blick bArm = zieleAuf(bolzenSpiel, helmMitte);
        laufe(bolzenSpiel, TASTE_ZIELEN, 20, bArm.gier, bArm.neigung);
        const float hpVorher = bolzenSpiel.zustand().soldaten[static_cast<std::size_t>(bVex)].gesundheit;
        bolzenSpiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, bArm.gier, bArm.neigung});
        REQUIRE(bolzenSpiel.zustand().granaten.size() == 1);
        CHECK(bolzenSpiel.zustand().granaten[0].art == GRANATE_BOLZEN);
        laufe(bolzenSpiel, 0, 20, bArm.gier, bArm.neigung);
        CHECK(bolzenSpiel.zustand().granaten.empty());
        const float delta = hpVorher - bolzenSpiel.zustand().soldaten[static_cast<std::size_t>(bVex)].gesundheit;
        const float erwarteterBolzenSchaden = armWerte->armbrust.schaden * armWerte->armbrust.kopfFaktor *
                                              armWerte->kommandantVex.kopfFaktor *
                                              armWerte->armbrust.schadenUngepanzertFaktor;
        CHECK(erwarteterBolzenSchaden == doctest::Approx(504.6f).epsilon(0.01f));
        CHECK(delta == doctest::Approx(erwarteterBolzenSchaden).epsilon(0.01f));
    }
}

TEST_CASE("VEX M1 Wellen-Takt: Variante A (regulaere Welle -> 4,5s Ankuendigung -> VEX), Skalierung & Spezial-Unterdrueckung") {
    const auto werte = ladeTestWerte();
    Spiel spiel(baueIndustriegelaende(), werte, 19);
    spiel.setzeUnverwundbar(true);

    CHECK_FALSE(spiel.istBossWelle(9));
    CHECK(spiel.istBossWelle(10));
    CHECK(spiel.istBossWelle(20));
    CHECK(spiel.istBossWelle(30));
    CHECK(werte->bossWelle.startVerzoegerung == doctest::Approx(4.5f));

    // (a) Variante A: Welle 10 startet zuerst als reguläre Welle mit normalen Gegnern (!z.vex.aktiv, kein Mini-Auftrag).
    spiel.starteWelle(10);
    CHECK(spiel.zustand().wellen.gesamt > 1);
    CHECK_FALSE(spiel.zustand().vex.aktiv);
    CHECK_FALSE(hatEreignis(spiel, EreignisArt::VexAnkuendigung));

    // Auch nach 15 Sekunden kein Mini-Auftrag während Boss-Welle.
    laufe(spiel, 0, sekunden(15.0f));
    CHECK_FALSE(spiel.zustand().wellen.auftragAktiv);
    CHECK_FALSE(spiel.zustand().vex.aktiv);

    // (b) Echter ungekürzter Variante-A-Durchlauf (2 reguläre Gegner per Messer erledigen -> VexAnkuendigung -> 4,5 s -> VEX):
    {
        const auto kleinWerte = werteMit([](Werte& w) {
            w.wellen.gegnerStart = 2;
            w.wellen.gegnerProWelle = 0;
            w.wellen.erscheinenAbstand = 0.0f;
            w.wellen.stuermerAbWelle = 1000;
            w.wellen.gepanzerteAbWelle = 1000;
            w.wellen.pyromaneAbWelle = 1000;
            w.wellen.phantomAbWelle = 1000;
            w.wellen.technikerAbWelle = 1000;
            w.wellen.juggernautAbWelle = 1000;
            w.wellen.infiltratorAbWelle = 1000;
            w.wellen.grenadierAbWelle = 1000;
            w.wellen.sniperAbWelle = 1000;
            w.wellen.bomberAbWelle = 1000;
            w.wellen.schildtraegerAbWelle = 1000;
        });
        Spiel varA(offeneVexKarte(), kleinWerte, 21);
        varA.setzeUnverwundbar(true);
        varA.starteWelle(10);
        CHECK(varA.zustand().wellen.gesamt == 2);
        CHECK_FALSE(varA.zustand().vex.aktiv);
        laufe(varA, 0, 5);
        CHECK(varA.lebendeSoldaten() == 2);
        bool sahAnkuend = false;
        raeumeWelleAufPerMesser(varA, *kleinWerte, nullptr, &sahAnkuend);

        // Nach dem letzten regulären Gegner endet die Welle NICHT; VexAnkuendigung feuert und läuft ~4,5 s Vorlauf!
        if (hatEreignis(varA, EreignisArt::VexAnkuendigung)) sahAnkuend = true;
        for (int t = 0; t < sekunden(kleinWerte->bossWelle.startVerzoegerung * 0.45f); ++t) {
            varA.schritt({});
            if (hatEreignis(varA, EreignisArt::VexAnkuendigung)) sahAnkuend = true;
        }
        CHECK(sahAnkuend);
        CHECK(varA.zustand().wellen.phase == WellenPhase::Kampf);
        CHECK(varA.zustand().wellen.uebrig == 1);
        CHECK_FALSE(varA.zustand().vex.aktiv); // Während der 4,5-s-Ankündigung noch nicht gespawnt!

        // Nach Ablauf der 4,5 s startet VEX' Raketendüsen-Abstieg mit voller Basis-HP.
        laufe(varA, 0, sekunden(kleinWerte->bossWelle.startVerzoegerung * 0.65f + 0.2f));
        CHECK(varA.zustand().vex.aktiv);
        CHECK(varA.zustand().vex.phase == 1);
        CHECK(varA.zustand().vex.landungAktiv);
        CHECK(varA.zustand().vex.gesundheitMax == doctest::Approx(kleinWerte->kommandantVex.gesundheit));
    }

    // Welle 30 kollidiert theoretisch mit spezial_wellen (alle 3) & mini_auftrag (alle 2): beides unterdrückt!
    spiel.testSetzeSpezialWelle(SpezialWelle::Stromausfall, SpezialWelle::Keine);
    spiel.starteWelle(30);
    CHECK(spiel.zustand().wellen.spezialAktiv == SpezialWelle::Keine);
    CHECK(spiel.zustand().wellen.spezialVorschau == SpezialWelle::Keine);
    CHECK_FALSE(spiel.zustand().vex.aktiv);
    bool sahW30Ank = false;
    REQUIRE(spawneBossFinaleSolo(spiel, *werte, &sahW30Ank));
    CHECK(sahW30Ank);
    const float hpW30 = spiel.zustand().vex.gesundheitMax;
    CHECK(hpW30 == doctest::Approx(werte->kommandantVex.gesundheit * (1.0f + 2.0f * werte->bossWelle.bossHpZuwachsProBoss)));

    // Koop mit 2 Spielern skaliert Boss-HP gemäß koop_hp_faktor_pro_spieler.
    Loadout lo;
    Spiel koop(baueIndustriegelaende(), werte, 19, lo);
    koop.aktiviereKoop(true);
    REQUIRE(koop.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(koop.fuegeKoopSpielerHinzu(1, "Kumpel", lo));
    koop.setzeUnverwundbar(true);
    koop.starteWelle(10);
    CHECK_FALSE(koop.zustand().vex.aktiv);
    bool sahKoopAnk = false;
    REQUIRE(spawneBossFinaleKoop(koop, *werte, {true, true, false, false}, &sahKoopAnk));
    CHECK(sahKoopAnk);
    CHECK(koop.zustand().vex.gesundheitMax ==
          doctest::Approx(werte->kommandantVex.gesundheit * (1.0f + werte->bossWelle.koopHpFaktorProSpieler)));
}

TEST_CASE("VEX M1 Belohnungen & Status: Stromausfall-Helfer, garantierte Beute, BossKill-XP, Sieger-Buff & Sandkasten") {
    const auto werte = werteMit([](Werte& w) {
        w.wellen.gegnerStart = 1;
        w.wellen.gegnerProWelle = 0;
        w.wellen.pause = 4.0f;
        w.wellen.erscheinenAbstand = 0.0f;
    });
    Spiel spiel(offeneVexKarte(), werte, 33);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);

    // 1. Sandkasten-Spawn-Hook in Phase 2 + istStromausfallAktiv
    const int sbIdx = spiel.spawneVexImSandkasten(2, false);
    REQUIRE(sbIdx >= 0);
    CHECK(spiel.zustand().vex.aktiv);
    CHECK(spiel.zustand().vex.phase == 2);
    CHECK(spiel.zustand().vex.landungAktiv);
    CHECK((spiel.zustand().vex.modulMaske & 0x08u) == 0);
    CHECK(hatEreignis(spiel, EreignisArt::VexAnkuendigung));

    spiel.zustandVeraenderbar().wellen.bossStromausfallRest = 3.0f;
    CHECK(istStromausfallAktiv(spiel.zustand()));
    spiel.stoppeWellen();
    CHECK_FALSE(istStromausfallAktiv(spiel.zustand()));
    CHECK_FALSE(spiel.zustand().vex.aktiv);

    // 1b. Multi-VEX-Schutz: Stirbt ein zweiter nicht-verfolgter KommandantVex, bleibt z_.vex.aktiv für den lebenden Boss aktiv.
    spiel.entferneAlleGegner();
    const int trackedVex = spiel.spawneVexImSandkasten(1, true);
    const int untrackedVex = spiel.setzeGegner(GegnerTyp::KommandantVex, {6.0f, 0.0f, 8.0f}, PI);
    REQUIRE(trackedVex >= 0);
    REQUIRE(untrackedVex >= 0);
    REQUIRE(untrackedVex != trackedVex);
    REQUIRE(spiel.zustand().vex.aktiv);
    REQUIRE(spiel.zustand().vex.soldatIndex == trackedVex);
    spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(untrackedVex)].gesundheit = 1.0f;
    {
        const float r = spiel.zustand().soldaten[static_cast<std::size_t>(untrackedVex)].figur.richtung;
        const Vec3 hinter = spiel.zustand().soldaten[static_cast<std::size_t>(untrackedVex)].figur.pos -
                            Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
        spiel.versetzeSpieler(hinter, r);
        spiel.schritt({0, r, 0.0f});
        spiel.schritt({TASTE_MESSER, r, 0.0f});
        laufe(spiel, 0, sekunden(werte->messer.dauer) + 3, r, 0.0f);
    }
    CHECK_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(untrackedVex)].lebt);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(trackedVex)].lebt);
    CHECK(spiel.zustand().vex.aktiv);
    CHECK(spiel.zustand().vex.soldatIndex == trackedVex);
    CHECK(spiel.zustand().spieler.vexBuffArt == VexBuffArt::Keiner);
    spiel.entferneAlleGegner();

    // 1c. Multi-VEX-Tod-Reihenfolge & Doppel-Spawn-Schutz:
    //     Doppeltes spawneVexImSandkasten / spawneGegnerImSandkasten(KommandantVex) erzeugt keine verwaisten VEX-Instanzen;
    //     stirbt v1 ZUERST, darf ein nachträglicher Kill an v2 keinen zweiten Jackpot/Buff/VexBesiegt auslösen.
    {
        auto toeteMitMesserZaehleBesiegt = [&](int idx) {
            int besiegt = 0;
            spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)].gesundheit = 1.0f;
            const float r = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].figur.richtung;
            const Vec3 hinter = spiel.zustand().soldaten[static_cast<std::size_t>(idx)].figur.pos -
                                Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
            spiel.versetzeSpieler(hinter, r);
            spiel.schritt({0, r, 0.0f});
            besiegt += zaehle(spiel, EreignisArt::VexBesiegt);
            spiel.schritt({TASTE_MESSER, r, 0.0f});
            besiegt += zaehle(spiel, EreignisArt::VexBesiegt);
            const int takte = sekunden(werte->messer.dauer) + 3;
            for (int t = 0; t < takte; ++t) {
                spiel.schritt({0, r, 0.0f});
                besiegt += zaehle(spiel, EreignisArt::VexBesiegt);
            }
            return besiegt;
        };

        const int v1 = spiel.spawneVexImSandkasten(1, true);
        REQUIRE(v1 >= 0);
        const int uebrigVor = spiel.zustand().wellen.uebrig;
        CHECK(spiel.spawneVexImSandkasten(2, false) == -1);
        CHECK(spiel.spawneGegnerImSandkasten(GegnerTyp::KommandantVex) == -1);
        CHECK(spiel.lebendeSoldaten() == 1);
        CHECK(spiel.zustand().wellen.uebrig == uebrigVor);
        CHECK(spiel.zustand().vex.aktiv);
        CHECK(spiel.zustand().vex.soldatIndex == v1);
        CHECK(spiel.zustand().vex.phase == 1);

        const int v2 = spiel.setzeGegner(GegnerTyp::KommandantVex, {6.0f, 0.0f, 8.0f}, PI);
        REQUIRE(v2 >= 0);
        REQUIRE(v2 != v1);
        CHECK(spiel.zustand().vex.soldatIndex == v1);

        spiel.zustandVeraenderbar().anzeige.xpGesamt = 0;
        spiel.zustandVeraenderbar().anzeige.xp.clear();
        const int besiegtV1 = toeteMitMesserZaehleBesiegt(v1);
        CHECK(besiegtV1 == 1);
        CHECK_FALSE(spiel.zustand().vex.aktiv);
        CHECK(spiel.zustand().vex.soldatIndex == -1);
        CHECK(spiel.zustand().spieler.vexBuffArt != VexBuffArt::Keiner);
        CHECK(spiel.zustand().spieler.vexBuffWellen == werte->kommandantVex.buffWellen);
        const int xpNachV1 = spiel.zustand().anzeige.xpGesamt;
        CHECK(xpNachV1 >= werte->kommandantVex.teamBonusXp);
        bool sahBossXpV1 = false;
        for (const XpMeldung& x : spiel.zustand().anzeige.xp) {
            if (x.art == XpArt::BossKill) sahBossXpV1 = true;
        }
        CHECK(sahBossXpV1);

        // Markierung setzen, um sicher zu prüfen, dass v2-Kill keinen Buff-Reroll/TeamBonus/VexBesiegt auslöst.
        spiel.zustandVeraenderbar().spieler.vexBuffArt = VexBuffArt::Schaden;
        spiel.zustandVeraenderbar().spieler.vexBuffWellen = 1;
        spiel.zustandVeraenderbar().anzeige.xp.clear();
        const int besiegtV2 = toeteMitMesserZaehleBesiegt(v2);
        CHECK(besiegtV2 == 0);
        CHECK_FALSE(spiel.zustand().vex.aktiv);
        CHECK(spiel.zustand().spieler.vexBuffArt == VexBuffArt::Schaden);
        CHECK(spiel.zustand().spieler.vexBuffWellen == 1);
        CHECK(spiel.zustand().anzeige.xpGesamt < xpNachV1 + werte->kommandantVex.xpKill + werte->kommandantVex.teamBonusXp);
        int anzahlBossXpV2 = 0;
        bool sahTeamBonusXpV2 = false;
        for (const XpMeldung& x : spiel.zustand().anzeige.xp) {
            if (x.art == XpArt::BossKill) {
                ++anzahlBossXpV2;
                if (x.punkte == werte->kommandantVex.teamBonusXp) sahTeamBonusXpV2 = true;
            }
        }
        CHECK(anzahlBossXpV2 == 1);
        CHECK_FALSE(sahTeamBonusXpV2);
        spiel.entferneAlleGegner();

        // Einzelnes setzeGegner(KommandantVex) aktiviert Tracking über belegePlatz.
        const int einzelVex = spiel.setzeGegner(GegnerTyp::KommandantVex, {6.0f, 0.0f, 8.0f}, PI);
        REQUIRE(einzelVex >= 0);
        CHECK(spiel.zustand().vex.aktiv);
        CHECK(spiel.zustand().vex.soldatIndex == einzelVex);
        spiel.zustandVeraenderbar().spieler.vexBuffArt = VexBuffArt::Keiner;
        spiel.zustandVeraenderbar().spieler.vexBuffWellen = 0;
        spiel.entferneAlleGegner();
    }

    // 2. Welle 10 Boss töten -> Platte + Magazin garantiert, BossKill XP + TeamBonus, Sieger-Buff überlebt Welle 10-Ende,
    //    wirkt in den nächsten buffWellen vollen Wellen (11, 12, …) und läuft erst am Ende der letzten davon ab!
    spiel.entferneAlleGegner();
    spiel.heileUndPlattenVoll();
    spiel.fuelleMunitionUndGranaten();
    spiel.starteWelle(10);
    REQUIRE(spawneBossFinaleSolo(spiel, *werte));
    REQUIRE(spiel.lebendeSoldaten() == 1);
    laufe(spiel, 0, sekunden(werte->kommandantVex.landungDauer + 0.2f));
    const int w10VexIdx = spiel.zustand().vex.soldatIndex;
    REQUIRE(w10VexIdx >= 0);
    spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(w10VexIdx)].gesundheit = 1.0f;
    spiel.zustandVeraenderbar().beute.clear();
    bool sahBossXp = false;
    raeumeWelleAufPerMesser(spiel, *werte, &sahBossXp);

    // Garantierter Doppel-Drop (Platte + Magazin) & BossKill / TeamBonus XP
    bool hatPlatte = false, hatMagazin = false;
    for (const Beute& b : spiel.zustand().beute) {
        if (b.art == BEUTE_PLATTE) hatPlatte = true;
        if (b.art == BEUTE_MAGAZIN) hatMagazin = true;
    }
    CHECK(hatPlatte);
    CHECK(hatMagazin);

    for (const XpMeldung& x : spiel.zustand().anzeige.xp) {
        if (x.art == XpArt::BossKill) sahBossXp = true;
    }
    CHECK(sahBossXp);

    CHECK(spiel.zustand().spieler.vexBuffArt != VexBuffArt::Keiner);
    const int buffWellen = werte->kommandantVex.buffWellen;
    REQUIRE(buffWellen >= 1);
    CHECK(spiel.zustand().spieler.vexBuffWellen == buffWellen);

    // Pause nach Welle 10: Boss-Welle selbst darf den Sieger-Buff NICHT herunterzählen!
    laufe(spiel, 0, 5);
    CHECK(spiel.zustand().wellen.phase == WellenPhase::Pause);
    CHECK(spiel.zustand().spieler.vexBuffWellen == buffWellen);

    // Jede volle Buff-Welle (11, 12, …) zählt erst in der Pause danach eine Welle herunter;
    // nach der letzten Buff-Welle ist der Buff abgelaufen.
    for (int i = 1; i <= buffWellen; ++i) {
        CAPTURE(i);
        laufe(spiel, 0, sekunden(werte->wellen.pause) + 5);
        REQUIRE(spiel.zustand().wellen.welle == 10 + i);
        REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Kampf);
        CHECK(spiel.zustand().spieler.vexBuffWellen == buffWellen - i + 1);
        raeumeWelleAufPerMesser(spiel, *werte);
        laufe(spiel, 0, 5);
        REQUIRE(spiel.zustand().wellen.phase == WellenPhase::Pause);
        CHECK(spiel.zustand().spieler.vexBuffWellen == buffWellen - i);
        if (i < buffWellen) {
            CHECK(spiel.zustand().spieler.vexBuffArt != VexBuffArt::Keiner);
        } else {
            CHECK(spiel.zustand().spieler.vexBuffArt == VexBuffArt::Keiner);
        }
    }
}

TEST_CASE("VEX M2 Landung & Startverzoegerung: Map-Mitte-Abstieg, kein Tor-Spawn & Kamera-Ruck fuer alle Koop-Spieler") {
    const auto werte = ladeTestWerte();
    Loadout lo;
    Spiel koop(baueIndustriegelaende(), werte, 101, lo);
    koop.aktiviereKoop(true);
    REQUIRE(koop.fuegeKoopSpielerHinzu(0, "Alpha", lo));
    REQUIRE(koop.fuegeKoopSpielerHinzu(1, "Bravo", lo));

    koop.starteWelle(10);
    const std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
    const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
    bool sahAnkuend = false;
    REQUIRE(spawneBossFinaleKoop(koop, *werte, aktiv, &sahAnkuend));
    CHECK(sahAnkuend);
    REQUIRE(koop.zustand().vex.aktiv);
    REQUIRE(koop.zustand().vex.landungAktiv);
    const int vexIdx = koop.zustand().vex.soldatIndex;
    REQUIRE(vexIdx >= 0);

    // Spawnt mittig in der Map (weit weg von den Toren) auf landungHoehe (~24 m).
    const Vec3 startPos = koop.zustand().soldaten[static_cast<std::size_t>(vexIdx)].figur.pos;
    CHECK(abstandWaagerecht(startPos, {0.0f, 0.0f, 0.0f}) < 6.0f);
    CHECK(startPos.y >= werte->kommandantVex.landungHoehe - 0.5f);
    for (const Vec3& tor : koop.karte().eingaenge) {
        CHECK(abstandWaagerecht(startPos, tor) > 10.0f);
    }

    // Spieler 0 steht im Landungsradius (2,5 m), Spieler 1 steht 25 m entfernt.
    koop.zustandVeraenderbar();
    // Über direkte Schritte im Koop: Spieler 1 per Eingabe nicht bewegen, nur schrittKoop laufen lassen;
    // Spieler 0 startet nahe Mitte oder erhält Landungsschaden, wenn nah genug.
    float vorherY = startPos.y;
    bool landungGesehen = false;
    float ruckP0 = 0.0f, ruckP1 = 0.0f;
    for (int t = 0; t < sekunden(werte->kommandantVex.landungDauer + 0.5f); ++t) {
        koop.schrittKoop(eing, aktiv);
        const float yJetzt = koop.zustand().soldaten[static_cast<std::size_t>(vexIdx)].figur.pos.y;
        if (koop.zustand().vex.landungAktiv) {
            CHECK(yJetzt <= vorherY + 0.001f); // bewegeGegnerFigur setzt Y nicht zurück!
        }
        vorherY = yJetzt;
        if (hatEreignis(koop, EreignisArt::VexLandung)) {
            landungGesehen = true;
            ruckP0 = std::max(ruckP0, koop.zustandFuerSpieler(0).ansicht.kameraRuck);
            ruckP1 = std::max(ruckP1, koop.zustandFuerSpieler(1).ansicht.kameraRuck);
            break;
        }
    }
    CHECK(landungGesehen);
    CHECK_FALSE(koop.zustand().vex.landungAktiv);
    CHECK(koop.zustand().soldaten[static_cast<std::size_t>(vexIdx)].figur.pos.y < 1.0f);
    CHECK(ruckP0 > 0.5f);
    CHECK(ruckP1 > 0.5f); // Alle Koop-Spieler erhalten starkes Landungs-Rütteln!

    // Während startVerzoegerung (1,5 s) startet keine Spezial-Fähigkeit (kein Warnlaser / Mörser / Fackel).
    bool zuFruehSpezial = false;
    for (int t = 0; t < sekunden(werte->bossWelle.startVerzoegerung * 0.75f); ++t) {
        koop.schrittKoop(eing, aktiv);
        if (koop.zustand().vex.warnLaserAktiv || !koop.zustand().moerserZiele.empty() || koop.zustand().vex.fackelAktiv) {
            zuFruehSpezial = true;
        }
    }
    CHECK_FALSE(zuFruehSpezial);
}

TEST_CASE("VEX M2 Phase 1 Faehigkeiten: Salvengewehr, Warnlaser-Durchschuss, Moerser & Verstaerkungs-Fackel") {
    const auto werte = ladeTestWerte();
    Spiel spiel(offeneVexKarte(), werte, 202);
    spiel.setzeWellenPausiert(true);
    spiel.heileUndPlattenVoll();
    spiel.versetzeSpieler({0.0f, 0.0f, 16.0f}, PI);
    const int vexIdx = spiel.spawneVexImSandkasten(1, true);
    REQUIRE(vexIdx >= 0);

    bool sahLaserWarnung = false, sahLaserSchuss = false, sahMoerser = false, sahFackel = false, sahMg = false;
    bool spielerNahmSchaden = false;
    int anzahlMoerserKreise = 0;
    int letztesSpezialTakt = -10000;
    int minSpezialAbstandTakte = 100000;
    int spezialStarts = 0;
    float hpVorher = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
    for (int t = 0; t < sekunden(30.0f); ++t) {
        const bool warMoerserLeer = spiel.zustand().moerserZiele.empty();
        spiel.schritt({0, PI, 0.0f});
        const float hpJetzt = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
        if (hpJetzt < hpVorher) {
            spielerNahmSchaden = true;
            hpVorher = hpJetzt;
        }
        if (spiel.zustand().spieler.gesundheit < 40.0f) {
            spiel.heileUndPlattenVoll();
            hpVorher = spiel.zustand().spieler.gesundheit + spiel.zustand().spieler.panzerung;
        }
        const bool startLaser = hatEreignis(spiel, EreignisArt::VexLaserWarnung);
        // Nur den Start einer neuen Mörser-Salve zählen (nicht die 3 einzelnen Anflug-Pfeif-Ereignisse derselben Salve).
        const bool startMoerser = warMoerserLeer && !spiel.zustand().moerserZiele.empty();
        const bool startFackel = hatEreignis(spiel, EreignisArt::VexFackel);
        const int startsImTakt = (startLaser ? 1 : 0) + (startMoerser ? 1 : 0) + (startFackel ? 1 : 0);
        CHECK(startsImTakt <= 1); // Slow-Paced: niemals mehrere Spezial-Events im selben Takt!
        if (startsImTakt > 0) {
            if (letztesSpezialTakt >= 0) {
                minSpezialAbstandTakte = std::min(minSpezialAbstandTakte, t - letztesSpezialTakt);
            }
            letztesSpezialTakt = t;
            ++spezialStarts;
        }
        if (spiel.zustand().vex.warnLaserAktiv || startLaser) sahLaserWarnung = true;
        if (hatEreignis(spiel, EreignisArt::GegnerSniper)) sahLaserSchuss = true;
        if (hatEreignis(spiel, EreignisArt::GegnerMg)) sahMg = true;
        if (!spiel.zustand().moerserZiele.empty()) {
            sahMoerser = true;
            anzahlMoerserKreise = std::max(anzahlMoerserKreise, static_cast<int>(spiel.zustand().moerserZiele.size()));
            for (const MoerserZiel& mz : spiel.zustand().moerserZiele) {
                CHECK(mz.besitzer < 0);
            }
        }
        if (spiel.zustand().vex.fackelAktiv || startFackel) sahFackel = true;
    }
    CHECK(sahMg);
    CHECK(sahLaserWarnung);
    CHECK(sahLaserSchuss);
    CHECK(sahMoerser);
    CHECK(anzahlMoerserKreise >= 3);
    CHECK(sahFackel);
    CHECK(spezialStarts >= 3);
    CHECK(minSpezialAbstandTakte >= sekunden(5.5f)); // Slow-Paced Verschnaufpause zwischen Boss-Events!
    CHECK(spiel.lebendeSoldaten() > 1); // Fackel hat Söldner/Stürmer gerufen
    CHECK(spielerNahmSchaden);          // Spieler hat im Gefecht Schaden bekommen

    // Verstärkungs-Gegner droppt garantiert Munition + Platte.
    spiel.zustandVeraenderbar().beute.clear();
    int verstaerkerIdx = -1;
    for (std::size_t i = 0; i < spiel.zustand().soldaten.size(); ++i) {
        if (static_cast<int>(i) != vexIdx && spiel.zustand().soldaten[i].lebt) {
            verstaerkerIdx = static_cast<int>(i);
            break;
        }
    }
    REQUIRE(verstaerkerIdx >= 0);
    spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(verstaerkerIdx)].gesundheit = 1.0f;
    const float r = spiel.zustand().soldaten[static_cast<std::size_t>(verstaerkerIdx)].figur.richtung;
    spiel.versetzeSpieler(spiel.zustand().soldaten[static_cast<std::size_t>(verstaerkerIdx)].figur.pos -
                              Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f,
                          r);
    spiel.schritt({0, r, 0.0f});
    spiel.schritt({TASTE_MESSER, r, 0.0f});
    laufe(spiel, 0, sekunden(werte->messer.dauer) + 3, r, 0.0f);
    bool dropPlatte = false, dropMag = false;
    for (const Beute& b : spiel.zustand().beute) {
        if (b.art == BEUTE_PLATTE) dropPlatte = true;
        if (b.art == BEUTE_MAGAZIN) dropMag = true;
    }
    CHECK(dropPlatte);
    CHECK(dropMag);
}

TEST_CASE("VEX M2 Phase 2 & 3: Uebergaenge, Rauch/Blend, Schild, Raketenfaecher, Stromausfall, Napalm & Exo-Sprung") {
    const auto werte = ladeTestWerte();
    Spiel spiel(offeneVexKarte(), werte, 303);
    spiel.setzeUnverwundbar(true);
    spiel.setzeWellenPausiert(true);
    spiel.versetzeSpieler({0.0f, 0.0f, 16.0f}, PI);
    const int vexIdx = spiel.spawneVexImSandkasten(1, true);
    REQUIRE(vexIdx >= 0);

    // Phase 1 -> Phase 2 (< 66 % HP): Rauch + Blend + Panzerung ab + Schild aktiv + höheres Tempo.
    SoldatZustand& vx = spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vexIdx)];
    vx.gesundheit = vx.maxGesundheit * 0.64f;
    bool sahP2Wechsel = false, sahRauch = false, sahBlend = false;
    for (int t = 0; t < 10; ++t) {
        spiel.schritt({0, PI, 0.0f});
        if (hatEreignis(spiel, EreignisArt::VexPhaseWechsel)) sahP2Wechsel = true;
        if (hatEreignis(spiel, EreignisArt::RauchStart) || !spiel.zustand().rauch.empty()) sahRauch = true;
        if (hatEreignis(spiel, EreignisArt::BlendKnall)) sahBlend = true;
    }
    CHECK(sahP2Wechsel);
    CHECK(sahRauch);
    CHECK(sahBlend);
    CHECK(spiel.zustand().vex.phase == 2);
    CHECK((spiel.zustand().vex.modulMaske & 0x08u) == 0u); // Außenpanzerung abgeworfen
    CHECK(spiel.zustand().vex.schildAktiv);
    CHECK(spiel.zustand().vex.schild > 0.0f);

    // Schild absorbiert Beschuss & regeneriert NICHT, solange er aktiv ist (Bug #10).
    spiel.setzeGegnerStehen(true);
    const float schildVorher = spiel.zustand().vex.schild;
    const float hpVorher = spiel.zustand().soldaten[static_cast<std::size_t>(vexIdx)].gesundheit;
    const Vec3 vexBrust = ortVon(poseTeil(berechnePose(spiel.zustand().soldaten[static_cast<std::size_t>(vexIdx)].figur),
                                          TeilArt::Brust));
    const Blick bBrust = zieleAuf(spiel, vexBrust);
    laufe(spiel, TASTE_ZIELEN, 30, bBrust.gier, bBrust.neigung);
    spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, bBrust.gier, bBrust.neigung});
    CHECK(spiel.zustand().vex.schild < schildVorher);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(vexIdx)].gesundheit == doctest::Approx(hpVorher));
    const float schildNachTreffer = spiel.zustand().vex.schild;
    laufe(spiel, 0, sekunden(2.0f), bBrust.gier, bBrust.neigung);
    CHECK(spiel.zustand().vex.schildAktiv);
    CHECK(spiel.zustand().vex.schild == doctest::Approx(schildNachTreffer)); // Kein Schild-Regen während aktiv!
    spiel.setzeGegnerStehen(false);

    // Weiter laufen lassen: 3-Raketenfächer & Stromausfall-Hack (~15 s) + Infiltrator/Bomber (Slow-Paced-Fenster).
    bool sahRaketenLaser = false, sahRaketenFlug = false, sahStromausfall = false;
    bool sahInfiltrator = false, sahBomber = false;
    for (int t = 0; t < sekunden(28.0f); ++t) {
        spiel.schritt({0, PI, 0.0f});
        if (spiel.zustand().vex.raketenLaserAktiv || hatEreignis(spiel, EreignisArt::VexRaketenFaecher)) sahRaketenLaser = true;
        int raketen = 0;
        for (const Granate& gr : spiel.zustand().granaten) {
            if (gr.art == GRANATE_RAKETE && gr.vomGegner) ++raketen;
        }
        if (raketen >= 3) sahRaketenFlug = true;
        if (istStromausfallAktiv(spiel.zustand()) && hatEreignis(spiel, EreignisArt::VexStromausfallHack)) sahStromausfall = true;
        for (const SoldatZustand& s : spiel.zustand().soldaten) {
            if (!s.lebt) continue;
            if (s.typ == GegnerTyp::Infiltrator) sahInfiltrator = true;
            if (s.typ == GegnerTyp::Bomber) sahBomber = true;
        }
    }
    CHECK(sahRaketenLaser);
    CHECK(sahRaketenFlug);
    CHECK(sahStromausfall);
    CHECK(spiel.zustand().wellen.bossStromausfallRest > 1.0f);
    CHECK(sahInfiltrator);
    CHECK(sahBomber);

    // Direkter Raketen-Treffer auf Spieler (GRANATE_RAKETE vomGegner).
    {
        Spiel rakSpiel(offeneVexKarte(), werte, 304);
        rakSpiel.versetzeSpieler({0.0f, 0.0f, 10.0f}, PI);
        const int rIdx = rakSpiel.spawneVexImSandkasten(2, true);
        REQUIRE(rIdx >= 0);
        rakSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(rIdx)].figur.pos = {0.0f, 0.0f, 0.0f};
        // Direkt eine gegnerische Rakete auf Spieler abfeuern:
        Granate r;
        r.art = GRANATE_RAKETE;
        r.ort = {0.0f, 1.0f, 6.0f};
        r.tempo = {0.0f, 0.0f, 28.0f};
        r.vomGegner = true;
        r.besitzer = -1;
        r.schaden = 48.0f;
        r.radius = 4.5f;
        r.schwerkraft = 0.01f;
        rakSpiel.zustandVeraenderbar().granaten.push_back(r);
        const float pHp0 = rakSpiel.zustand().spieler.gesundheit + rakSpiel.zustand().spieler.panzerung;
        laufe(rakSpiel, 0, 20, PI, 0.0f);
        CHECK(rakSpiel.zustand().granaten.empty());
        CHECK(rakSpiel.zustand().spieler.gesundheit + rakSpiel.zustand().spieler.panzerung < pHp0);
    }

    // Phase 2 -> Phase 3 (< 33 % HP): Overdrive, Napalm-Teppich, Exo-Sprung & Elite-Verstärkung.
    spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vexIdx)].gesundheit =
        spiel.zustand().vex.gesundheitMax * 0.30f;
    bool sahP3Wechsel = false, sahNapalm = false, sahSprungLuft = false, sahSprungSchlag = false, sahSchildtraeger = false;
    float maxSprungY = 0.0f;
    spiel.versetzeSpieler({0.0f, 0.0f, 20.0f}, PI);
    for (int t = 0; t < sekunden(26.0f); ++t) {
        spiel.schritt({0, PI, 0.0f});
        if (hatEreignis(spiel, EreignisArt::VexPhaseWechsel)) sahP3Wechsel = true;
        if (spiel.zustand().vex.napalmAktiv && spiel.zustand().vex.napalmRest > 0.0f) sahNapalm = true;
        if (spiel.zustand().vex.sprungAktiv) {
            sahSprungLuft = true;
            maxSprungY = std::max(maxSprungY, spiel.zustand().soldaten[static_cast<std::size_t>(vexIdx)].figur.pos.y);
        }
        if (hatEreignis(spiel, EreignisArt::VexExoSprung)) sahSprungSchlag = true;
        for (const SoldatZustand& s : spiel.zustand().soldaten) {
            if (s.lebt && s.typ == GegnerTyp::Schildtraeger) sahSchildtraeger = true;
        }
    }
    CHECK(sahP3Wechsel);
    CHECK(spiel.zustand().vex.phase == 3);
    CHECK(spiel.zustand().vex.ueberhitzt);
    CHECK(sahNapalm);
    CHECK(sahSprungLuft);
    CHECK(maxSprungY > 2.0f); // bewegeGegnerFigur setzt Exo-Sprung nicht zurück!
    CHECK(sahSprungSchlag);
    CHECK(sahSchildtraeger);

    // Napalm-Teppich fügt stehendem Spieler Schaden zu.
    {
        Spiel napSpiel(offeneVexKarte(), werte, 305);
        napSpiel.spawneVexImSandkasten(3, true);
        napSpiel.zustandVeraenderbar().vex.napalmAktiv = true;
        napSpiel.zustandVeraenderbar().vex.napalmStart = {0.0f, 0.0f, 0.0f};
        napSpiel.zustandVeraenderbar().vex.napalmEnde = {0.0f, 0.0f, 12.0f};
        napSpiel.zustandVeraenderbar().vex.napalmRest = 4.0f;
        napSpiel.versetzeSpieler({0.0f, 0.0f, 6.0f}, PI);
        const float startHp = napSpiel.zustand().spieler.gesundheit + napSpiel.zustand().spieler.panzerung;
        laufe(napSpiel, 0, 30, PI, 0.0f);
        CHECK(napSpiel.zustand().spieler.gesundheit + napSpiel.zustand().spieler.panzerung < startHp);
    }
}

TEST_CASE("VEX M2 Zerstoerbare Module, Molotov-Broadphase & Pyromane-Tank-Explosion") {
    const auto werte = werteMit([](Werte& w) {
        w.sturmgewehr.streuungZiel = 0.0f;
        w.sturmgewehr.reichweiteVoll = 60.0f;
        w.sturmgewehr.schaden = 400.0f; // Schneller Modulbruch im Test (Module 1100..1800 HP)
        w.kommandantVex.gesundheit = 24000.0f;
    });
    Spiel spiel(offeneVexKarte(), werte, 404);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.setzeWellenPausiert(true);
    const int idx = spiel.spawneVexImSandkasten(2, true);
    REQUIRE(idx >= 0);

    // 1. Raketenwerfer zerstören -> bit 0x01u aus, VexModulZerstoert, Taumeln & Raketenfächer dauerhaft aus.
    auto schiesseAufModul = [&](int modulIdx, EreignisArt* bruchEv) {
        SoldatZustand& vx = spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)];
        vx.figur.pos = {0.0f, 0.0f, 10.0f};
        vx.figur.richtung = PI;
        vx.figur.anschlag = 1.0f;
        Vec3 ziel{};
        if (modulIdx == 0) ziel = berechneVexRaketenwerfer(vx.figur).mitte;
        else if (modulIdx == 1) ziel = berechneVexEnergieModul(vx.figur, true).mitte;
        else if (modulIdx == 2) ziel = berechneVexEnergieModul(vx.figur, false).mitte;
        else ziel = berechneVexPanzerung(vx.figur).mitte;
        spiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const Blick b = zieleAuf(spiel, ziel);
        laufe(spiel, TASTE_ZIELEN, 90, b.gier, b.neigung);
        for (int s = 0; s < 8; ++s) {
            spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)].figur.pos = {0.0f, 0.0f, 10.0f};
            spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)].figur.richtung = PI;
            spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(idx)].figur.anschlag = 1.0f;
            spiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
            if (hatEreignis(spiel, EreignisArt::VexModulZerstoert)) {
                if (bruchEv) *bruchEv = EreignisArt::VexModulZerstoert;
                return true;
            }
            laufe(spiel, TASTE_ZIELEN, 90, b.gier, b.neigung);
        }
        return false;
    };

    CHECK(schiesseAufModul(0, nullptr));
    CHECK((spiel.zustand().vex.modulMaske & 0x01u) == 0u);
    CHECK(spiel.zustand().soldaten[static_cast<std::size_t>(idx)].taumelt);

    // Beide Energie-Module zerstören -> Schild bricht permanent und kann nicht mehr neu starten!
    spiel.zustandVeraenderbar().vex.schildAktiv = true;
    spiel.zustandVeraenderbar().vex.schild = 500.0f;
    CHECK(schiesseAufModul(1, nullptr));
    CHECK((spiel.zustand().vex.modulMaske & 0x02u) == 0u);
    CHECK(schiesseAufModul(2, nullptr));
    CHECK((spiel.zustand().vex.modulMaske & 0x04u) == 0u);
    CHECK_FALSE(spiel.zustand().vex.schildAktiv);
    CHECK(spiel.zustand().vex.schild == 0.0f);

    // Außenpanzerung separat in Phase 1 zerstören -> bit 0x08u aus + Bonus-Schaden + Taumeln.
    {
        Spiel pzSpiel(offeneVexKarte(), werte, 405);
        pzSpiel.setzeUnverwundbar(true);
        pzSpiel.setzeGegnerStehen(true);
        pzSpiel.setzeWellenPausiert(true);
        const int pIdx = pzSpiel.spawneVexImSandkasten(1, true);
        REQUIRE(pIdx >= 0);
        pzSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(pIdx)].figur.pos = {0.0f, 0.0f, 10.0f};
        pzSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(pIdx)].figur.richtung = PI;
        const Vec3 pzMitte = berechneVexPanzerung(pzSpiel.zustand().soldaten[static_cast<std::size_t>(pIdx)].figur).mitte;
        pzSpiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const Blick b = zieleAuf(pzSpiel, pzMitte);
        laufe(pzSpiel, TASTE_ZIELEN, 90, b.gier, b.neigung);
        bool bruch = false;
        for (int s = 0; s < 10; ++s) {
            pzSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(pIdx)].figur.pos = {0.0f, 0.0f, 10.0f};
            pzSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(pIdx)].figur.richtung = PI;
            pzSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(pIdx)].figur.anschlag = 1.0f;
            pzSpiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
            if (hatEreignis(pzSpiel, EreignisArt::VexModulZerstoert)) {
                bruch = true;
                break;
            }
            laufe(pzSpiel, TASTE_ZIELEN, 90, b.gier, b.neigung);
        }
        CHECK(bruch);
        CHECK((pzSpiel.zustand().vex.modulMaske & 0x08u) == 0u);
        CHECK(pzSpiel.zustand().soldaten[static_cast<std::size_t>(pIdx)].taumelt);
    }

    // Molotov trifft VEX auch am oberen Rumpf (Broadphase 2,8 m).
    {
        Loadout molLo;
        molLo.toedlich = ToedlichArt::Molotov;
        Spiel molSpiel(offeneVexKarte(), werte, 406, molLo);
        molSpiel.setzeUnverwundbar(true);
        molSpiel.setzeGegnerStehen(true);
        const int mIdx = molSpiel.spawneVexImSandkasten(1, true);
        REQUIRE(mIdx >= 0);
        molSpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(mIdx)].figur.pos = {0.0f, 0.0f, 8.0f};
        molSpiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const float hp0 = molSpiel.zustand().soldaten[static_cast<std::size_t>(mIdx)].gesundheit;
        const Blick b = zieleAuf(molSpiel, {0.0f, 1.85f, 8.0f});
        laufe(molSpiel, 0, 5, b.gier, b.neigung);
        molSpiel.schritt({TASTE_GRANATE, b.gier, b.neigung});
        laufe(molSpiel, 0, 45, b.gier, b.neigung);
        const bool molotovGetroffen = hatEreignis(molSpiel, EreignisArt::MolotovBruch) ||
                                      molSpiel.zustand().soldaten[static_cast<std::size_t>(mIdx)].gesundheit < hp0;
        CHECK(molotovGetroffen);
        CHECK(molSpiel.zustand().soldaten[static_cast<std::size_t>(mIdx)].gesundheit < hp0);
    }

    // Pyromane Rückentank-Explosion trifft und beschädigt VEX!
    {
        Spiel pySpiel(offeneVexKarte(), werte, 407);
        pySpiel.setzeUnverwundbar(true);
        pySpiel.setzeGegnerStehen(true);
        const int vIdx = pySpiel.spawneVexImSandkasten(1, true);
        const int pIdx = pySpiel.setzeGegner(GegnerTyp::Pyromane, {0.0f, 0.0f, 7.2f}, 0.0f);
        REQUIRE(vIdx >= 0);
        REQUIRE(pIdx >= 0);
        pySpiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].figur.pos = {0.0f, 0.0f, 10.0f};
        const PyroTankGeometrie tg = berechnePyroTank(pySpiel.zustand().soldaten[static_cast<std::size_t>(pIdx)].figur);
        pySpiel.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
        const Blick b = zieleAuf(pySpiel, tg.mitte);
        laufe(pySpiel, TASTE_ZIELEN, 40, b.gier, b.neigung);
        const float vexHp0 = pySpiel.zustand().soldaten[static_cast<std::size_t>(vIdx)].gesundheit;
        bool tankExplodiert = false;
        for (int s = 0; s < 5; ++s) {
            pySpiel.schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
            if (hatEreignis(pySpiel, EreignisArt::PyroTankExplosion)) {
                tankExplodiert = true;
                break;
            }
            laufe(pySpiel, TASTE_ZIELEN, 12, b.gier, b.neigung);
        }
        CHECK(tankExplodiert);
        CHECK(pySpiel.zustand().soldaten[static_cast<std::size_t>(vIdx)].gesundheit < vexHp0);
    }
}

TEST_CASE("VEX M2 Leibwaechter-Skalierung (W10/W20 Solo vs Koop), Phantom-Stromausfall-Schutz & Determinismus") {
    const auto werte = ladeTestWerte();

    // 1. Welle 10 Solo: kein Mini-Boss-Leibwächter (nur normale Elite-Verstärkung).
    {
        Spiel w10Solo(baueIndustriegelaende(), werte, 501);
        w10Solo.setzeUnverwundbar(true);
        w10Solo.starteWelle(10);
        REQUIRE(spawneBossFinaleSolo(w10Solo, *werte));
        const int vIdx = w10Solo.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        w10Solo.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            w10Solo.zustand().vex.gesundheitMax * 0.30f;
        bool riefLeibwaechter = false;
        for (int t = 0; t < sekunden(werte->kommandantVex.landungDauer + 1.0f); ++t) {
            w10Solo.schritt({});
            if (hatEreignis(w10Solo, EreignisArt::VexLeibwaechterRuf)) riefLeibwaechter = true;
        }
        CHECK_FALSE(riefLeibwaechter);
    }

    // 2. Welle 10 Koop (2 Spieler): 1 Leibwächter bei Phase 3 (~55 % Boss-HP).
    {
        Loadout lo;
        Spiel w10Koop(baueIndustriegelaende(), werte, 502, lo);
        w10Koop.aktiviereKoop(true);
        REQUIRE(w10Koop.fuegeKoopSpielerHinzu(0, "Alpha", lo));
        REQUIRE(w10Koop.fuegeKoopSpielerHinzu(1, "Bravo", lo));
        w10Koop.setzeUnverwundbar(true);
        w10Koop.starteWelle(10);
        const std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
        REQUIRE(spawneBossFinaleKoop(w10Koop, *werte, aktiv));
        const int vIdx = w10Koop.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        laufeKoop(w10Koop, eing, aktiv, sekunden(werte->kommandantVex.landungDauer + 0.3f));
        w10Koop.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            w10Koop.zustand().vex.gesundheitMax * 0.30f;
        int rufe = 0;
        for (int t = 0; t < 20; ++t) {
            w10Koop.schrittKoop(eing, aktiv);
            rufe += zaehle(w10Koop, EreignisArt::VexLeibwaechterRuf);
        }
        CHECK(rufe == 1);
    }

    // 3. Welle 20 Solo (1 Leibwächter bei P3) vs Welle 20 Koop (1 bei P2 UND 1 bei P3).
    {
        Spiel w20Solo(baueIndustriegelaende(), werte, 503);
        w20Solo.setzeUnverwundbar(true);
        w20Solo.starteWelle(20);
        REQUIRE(spawneBossFinaleSolo(w20Solo, *werte));
        const int vIdx = w20Solo.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        laufe(w20Solo, 0, sekunden(werte->kommandantVex.landungDauer + 0.3f));
        w20Solo.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            w20Solo.zustand().vex.gesundheitMax * 0.60f;
        int rufeP2 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Solo.schritt({});
            rufeP2 += zaehle(w20Solo, EreignisArt::VexLeibwaechterRuf);
        }
        CHECK(rufeP2 == 0);
        w20Solo.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            w20Solo.zustand().vex.gesundheitMax * 0.30f;
        int rufeP3 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Solo.schritt({});
            rufeP3 += zaehle(w20Solo, EreignisArt::VexLeibwaechterRuf);
        }
        CHECK(rufeP3 == 1);
    }

    {
        Loadout lo;
        Spiel w20Koop(baueIndustriegelaende(), werte, 504, lo);
        w20Koop.aktiviereKoop(true);
        REQUIRE(w20Koop.fuegeKoopSpielerHinzu(0, "Alpha", lo));
        REQUIRE(w20Koop.fuegeKoopSpielerHinzu(1, "Bravo", lo));
        w20Koop.setzeUnverwundbar(true);
        w20Koop.starteWelle(20);
        const std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
        REQUIRE(spawneBossFinaleKoop(w20Koop, *werte, aktiv));
        const int vIdx = w20Koop.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        laufeKoop(w20Koop, eing, aktiv, sekunden(werte->kommandantVex.landungDauer + 0.3f));
        w20Koop.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            w20Koop.zustand().vex.gesundheitMax * 0.60f;
        int rufeP2 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Koop.schrittKoop(eing, aktiv);
            rufeP2 += zaehle(w20Koop, EreignisArt::VexLeibwaechterRuf);
        }
        CHECK(rufeP2 == 1);
        w20Koop.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            w20Koop.zustand().vex.gesundheitMax * 0.30f;
        int rufeP3 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Koop.schrittKoop(eing, aktiv);
            rufeP3 += zaehle(w20Koop, EreignisArt::VexLeibwaechterRuf);
        }
        CHECK(rufeP3 == 1);
        // Leibwächter hat ~55 % der regulären Mini-Boss-HP × Koop-Faktor (NICHT 55 % von VEX' 20.000+ HP, Bug #7!).
        const float koopModul2 = 1.0f + werte->bossWelle.koopSchildModulFaktorProSpieler;
        int leibIdx = -1;
        for (std::size_t i = 0; i < w20Koop.zustand().soldaten.size(); ++i) {
            const SoldatZustand& s = w20Koop.zustand().soldaten[i];
            if (s.lebt && istBossGegner(s.typ) && s.typ != GegnerTyp::KommandantVex) {
                leibIdx = static_cast<int>(i);
                break;
            }
        }
        REQUIRE(leibIdx >= 0);
        const SoldatZustand& leib = w20Koop.zustand().soldaten[static_cast<std::size_t>(leibIdx)];
        float basisMiniBossHp = werte->soldat.gesundheit;
        if (leib.typ == GegnerTyp::Pyromane) basisMiniBossHp = werte->pyromane.gesundheit;
        else if (leib.typ == GegnerTyp::Phantom) basisMiniBossHp = werte->phantom.gesundheit;
        else if (leib.typ == GegnerTyp::Techniker) basisMiniBossHp = werte->techniker.gesundheit;
        else if (leib.typ == GegnerTyp::Juggernaut) basisMiniBossHp = werte->juggernaut.gesundheit;
        CHECK(leib.maxGesundheit ==
              doctest::Approx(basisMiniBossHp * werte->kommandantVex.leibwaechterHpFaktor * koopModul2).epsilon(0.01f));
        CHECK(leib.maxGesundheit <= 1500.0f * koopModul2);
    }

    // 4. Phantom-Stromausfall-Schutz & längerer Teleport-Cooldown als Leibwächter:
    //    Bei aktivem Stromausfall wird über viele Saaten NIEMALS Phantom gerufen.
    bool phantomAlsLeibwaechterGesehen = false;
    for (std::uint64_t saat = 1; saat <= 12; ++saat) {
        Spiel s(baueIndustriegelaende(), werte, saat);
        s.setzeUnverwundbar(true);
        s.starteWelle(20);
        REQUIRE(spawneBossFinaleSolo(s, *werte));
        s.zustandVeraenderbar().wellen.bossStromausfallRest = 12.0f;
        const int vIdx = s.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        laufe(s, 0, sekunden(werte->kommandantVex.landungDauer + 0.3f));
        s.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit = s.zustand().vex.gesundheitMax * 0.30f;
        for (int t = 0; t < 15; ++t) {
            s.schritt({});
            for (const Ereignis& ev : s.ereignisse()) {
                if (ev.art == EreignisArt::VexLeibwaechterRuf) {
                    CHECK(ev.wert != static_cast<int>(GegnerTyp::Phantom));
                }
            }
        }
    }
    // Ohne Stromausfall wird Phantom ggf. als Leibwächter gewählt und hat dann einen längeren Teleport-Cooldown (1,5x).
    for (std::uint64_t saat = 1; saat <= 30 && !phantomAlsLeibwaechterGesehen; ++saat) {
        Spiel s(baueIndustriegelaende(), werte, saat);
        s.setzeUnverwundbar(true);
        s.starteWelle(20);
        REQUIRE(spawneBossFinaleSolo(s, *werte));
        const int vIdx = s.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        laufe(s, 0, sekunden(werte->kommandantVex.landungDauer + 0.3f));
        s.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit = s.zustand().vex.gesundheitMax * 0.30f;
        int phIdx = -1;
        for (int t = 0; t < 15; ++t) {
            s.schritt({});
            for (const Ereignis& ev : s.ereignisse()) {
                if (ev.art == EreignisArt::VexLeibwaechterRuf && ev.wert == static_cast<int>(GegnerTyp::Phantom)) {
                    phantomAlsLeibwaechterGesehen = true;
                }
            }
        }
        if (phantomAlsLeibwaechterGesehen) {
            for (std::size_t i = 0; i < s.zustand().soldaten.size(); ++i) {
                if (s.zustand().soldaten[i].lebt && s.zustand().soldaten[i].typ == GegnerTyp::Phantom) {
                    phIdx = static_cast<int>(i);
                    break;
                }
            }
            REQUIRE(phIdx >= 0);
            s.zustandVeraenderbar().soldaten[static_cast<std::size_t>(phIdx)].figur.pos = {0.0f, 0.0f, 10.0f};
            s.versetzeSpieler({0.0f, 0.0f, 0.0f}, 0.0f);
            const Blick bPh = zieleAuf(s, s.zustand().soldaten[static_cast<std::size_t>(phIdx)].figur.pos + Vec3{0.0f, 1.3f, 0.0f});
            laufe(s, TASTE_ZIELEN, 30, bPh.gier, bPh.neigung);
            bool teleported = false;
            for (int k = 0; k < 5; ++k) {
                s.schritt({TASTE_ZIELEN | TASTE_FEUERN, bPh.gier, bPh.neigung});
                if (hatEreignis(s, EreignisArt::PhantomTeleport)) {
                    teleported = true;
                    break;
                }
                laufe(s, TASTE_ZIELEN, 8, bPh.gier, bPh.neigung);
            }
            if (teleported) {
                // Nach normalem Teleport-Cooldown (1,0x) darf er als Leibwächter noch NICHT wieder teleportieren!
                laufe(s, 0, sekunden(werte->phantom.teleportAbklingzeit + 0.1f), bPh.gier, bPh.neigung);
                const Vec3 pOrt = s.zustand().soldaten[static_cast<std::size_t>(phIdx)].figur.pos;
                s.versetzeSpieler(pOrt + Vec3{0.0f, 0.0f, -6.0f}, 0.0f);
                const Blick bPh2 = zieleAuf(s, pOrt + Vec3{0.0f, 1.3f, 0.0f});
                laufe(s, TASTE_ZIELEN, 25, bPh2.gier, bPh2.neigung);
                s.schritt({TASTE_ZIELEN | TASTE_FEUERN, bPh2.gier, bPh2.neigung});
                CHECK_FALSE(hatEreignis(s, EreignisArt::PhantomTeleport));
            }
        }
    }
    CHECK(phantomAlsLeibwaechterGesehen);

    // 5. Determinismus-Prüfsumme: Zwei Läufe mit gleicher Saat & Eingaben erzeugen exakt dieselbe Prüfsumme.
    auto simuliereLauf = [&]() -> std::uint64_t {
        Spiel s(baueIndustriegelaende(), werte, 777);
        s.setzeUnverwundbar(true);
        s.starteWelle(10);
        (void)spawneBossFinaleSolo(s, *werte);
        for (int t = 0; t < 180; ++t) {
            s.schritt({TASTE_VOR | TASTE_ZIELEN, 0.2f * std::sin(static_cast<float>(t) * 0.05f), 0.0f});
        }
        const int vIdx = s.zustand().vex.soldatIndex;
        if (vIdx >= 0) {
            s.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit *= 0.5f;
        }
        for (int t = 0; t < 120; ++t) {
            s.schritt({TASTE_RECHTS, 0.0f, 0.0f});
        }
        return s.pruefsumme();
    };
    CHECK(simuliereLauf() == simuliereLauf());
}

TEST_CASE("VEX M2 Koop-Skalierung (1-4 Spieler), dynamischer Zielwechsel & Snapshot v11 Sync") {
    const auto werte = ladeTestWerte();

    // 1. 1-4 Spieler HP-Skalierung in Welle 10 (Variante A)
    for (int spieler = 1; spieler <= 4; ++spieler) {
        Loadout lo;
        Spiel k(baueIndustriegelaende(), werte, 600 + static_cast<std::uint64_t>(spieler), lo);
        k.aktiviereKoop(true);
        std::array<bool, MAX_KOOP_SPIELER> aktivN{};
        for (int p = 0; p < spieler; ++p) {
            REQUIRE(k.fuegeKoopSpielerHinzu(p, "P" + std::to_string(p), lo));
            aktivN[static_cast<std::size_t>(p)] = true;
        }
        k.setzeUnverwundbar(true);
        k.starteWelle(10);
        REQUIRE(spawneBossFinaleKoop(k, *werte, aktivN));
        const float erwartet = werte->kommandantVex.gesundheit *
                               (1.0f + static_cast<float>(spieler - 1) * werte->bossWelle.koopHpFaktorProSpieler);
        CHECK(k.zustand().vex.gesundheitMax == doctest::Approx(erwartet));
    }

    // 2. Snapshot v11 Roundtrip über Spiel -> PaketSnapshot (> 40000 HP, Telegraphen, Stromausfall, 2-Wellen-Buff).
    Loadout lo;
    Spiel w30(baueIndustriegelaende(), werte, 610, lo);
    w30.aktiviereKoop(true);
    for (int p = 0; p < 4; ++p) REQUIRE(w30.fuegeKoopSpielerHinzu(p, "S" + std::to_string(p), lo));
    w30.setzeUnverwundbar(true);
    w30.starteWelle(30);
    REQUIRE(spawneBossFinaleKoop(w30, *werte, {true, true, true, true}));
    const float w30Hp = w30.zustand().vex.gesundheitMax;
    CHECK(w30Hp > 40000.0f); // 4p Welle 30 = Basis × 1,5 × Koop-Faktor (> SoldatKompakt 6500-Clamp, voller float im VexZustand!)

    w30.zustandVeraenderbar().vex.phase = 3;
    w30.zustandVeraenderbar().vex.ueberhitzt = true;
    w30.zustandVeraenderbar().vex.schildAktiv = true;
    w30.zustandVeraenderbar().vex.schild = 4150.0f;
    w30.zustandVeraenderbar().vex.modulMaske = 0x05u;
    w30.zustandVeraenderbar().vex.warnLaserAktiv = true;
    w30.zustandVeraenderbar().vex.warnLaserVon = {1.0f, 2.0f, 3.0f};
    w30.zustandVeraenderbar().vex.warnLaserNach = {-4.0f, 1.5f, 12.0f};
    w30.zustandVeraenderbar().vex.raketenLaserAktiv = true;
    w30.zustandVeraenderbar().vex.raketenZiele = {Vec3{1, 0, 5}, Vec3{0, 0, 5}, Vec3{-1, 0, 5}};
    w30.zustandVeraenderbar().vex.fackelAktiv = true;
    w30.zustandVeraenderbar().vex.fackelOrt = {6.0f, 0.0f, -4.0f};
    w30.zustandVeraenderbar().vex.napalmAktiv = true;
    w30.zustandVeraenderbar().vex.napalmStart = {0.0f, 0.0f, 0.0f};
    w30.zustandVeraenderbar().vex.napalmEnde = {0.0f, 0.0f, 12.0f};
    w30.zustandVeraenderbar().vex.napalmRest = 5.4f;
    w30.zustandVeraenderbar().wellen.bossStromausfallRest = 14.3f;

    const SpielZustand zp = w30.zustandFuerSpieler(0);
    PaketSnapshot snap;
    snap.wellen = zp.wellen;
    snap.spieler = zp.spieler;
    snap.spieler.vexBuffArt = VexBuffArt::Feuerrate;
    snap.spieler.vexBuffWellen = 2;
    snap.vex = zp.vex;
    const auto roh = packeSnapshot(snap);
    PaketSnapshot ent;
    REQUIRE(entpackeSnapshot(roh.data(), roh.size(), ent));
    CHECK(ent.vex.aktiv);
    CHECK(ent.vex.gesundheitMax == doctest::Approx(w30Hp));
    CHECK(ent.vex.gesundheit == doctest::Approx(w30Hp));
    CHECK(ent.vex.phase == 3);
    CHECK(ent.vex.ueberhitzt);
    CHECK(ent.vex.schildAktiv);
    CHECK(ent.vex.schild == doctest::Approx(4150.0f).epsilon(0.01f));
    const float modulFaktor = werte->bossWelle.koopSchildModulFaktorProSpieler;
    CHECK(ent.vex.schildMax == doctest::Approx(werte->kommandantVex.schildMax * (1.0f + 3.0f * modulFaktor)).epsilon(0.01f));
    CHECK(ent.vex.modulMaske == 0x05u);
    // 10-Spieler-Koop VEX-Schild (Basis × (1 + 9 × Koop-Faktor), z. B. 5000 × 5,5 = 27.500 HP) bleibt dank v13
    // 1-HP-uint16 ohne 6500-Clamp erhalten!
    {
        const float schild10 = werte->kommandantVex.schildMax * (1.0f + 9.0f * modulFaktor);
        CHECK(schild10 < 65535.0f);
        PaketSnapshot snap10 = snap;
        snap10.vex.schildMax = schild10;
        snap10.vex.schild = 9850.0f;
        const auto roh10 = packeSnapshot(snap10);
        PaketSnapshot ent10;
        REQUIRE(entpackeSnapshot(roh10.data(), roh10.size(), ent10));
        CHECK(ent10.vex.schildMax == doctest::Approx(schild10).epsilon(0.01f));
        CHECK(ent10.vex.schild == doctest::Approx(9850.0f).epsilon(0.01f));
    }
    CHECK(ent.vex.warnLaserAktiv);
    CHECK(ent.vex.warnLaserNach.z == doctest::Approx(12.0f).epsilon(0.05f));
    CHECK(ent.vex.raketenLaserAktiv);
    CHECK(ent.vex.raketenZiele[0].x == doctest::Approx(1.0f).epsilon(0.05f));
    CHECK(ent.vex.fackelAktiv);
    CHECK(ent.vex.napalmAktiv);
    CHECK(ent.vex.napalmRest == doctest::Approx(5.4f).epsilon(0.15f));
    CHECK(ent.wellen.bossStromausfallRest == doctest::Approx(14.3f).epsilon(0.15f));
    CHECK(ent.spieler.vexBuffArt == VexBuffArt::Feuerrate);
    CHECK(ent.spieler.vexBuffWellen == 2);

    // 3. Dynamischer Zielwechsel im Koop: Wenn Spieler 0 zu Boden geht, schwenkt VEX auf Spieler 1 um und beschießt ihn.
    {
        const auto werteSwitch = werteMit([](Werte& w) {
            w.splitter.schaden = 800.0f;
            w.splitter.eigenschadenFaktor = 1.0f;
            w.kommandantVex.schaden = 3.0f;
            w.kommandantVex.laserSchaden = 6.0f;
            w.kommandantVex.landungSchaden = 0.0f;
            w.kommandantVex.moerserAbklingzeit = 99.0f;
            w.kommandantVex.fackelAbklingzeit = 99.0f;
        });
        Loadout lo2;
        Spiel kSwitch(offeneVexKarte(), werteSwitch, 620, lo2);
        kSwitch.aktiviereKoop(true);
        REQUIRE(kSwitch.fuegeKoopSpielerHinzu(0, "Alpha", lo2));
        REQUIRE(kSwitch.fuegeKoopSpielerHinzu(1, "Bravo", lo2));
        kSwitch.starteWelle(10);
        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
        REQUIRE(spawneBossFinaleKoop(kSwitch, *werteSwitch, aktiv));

        // Während VEX landet, laufen beide Spieler klar auseinander (Spieler 0 nach -X, Spieler 1 weit nach +X).
        std::array<Eingabe, MAX_KOOP_SPIELER> split{};
        split[0].tasten = TASTE_LINKS;
        split[1].tasten = TASTE_RECHTS | TASTE_SPRINTEN;
        laufeKoop(kSwitch, split, aktiv, sekunden(werteSwitch->kommandantVex.landungDauer + 0.3f));
        const int vIdx = kSwitch.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);

        // Spieler 0 kocht eine Splittergranate in der Hand bis er wirklich zu Boden geht (kein Friendly Fire auf Spieler 1).
        std::array<Eingabe, MAX_KOOP_SPIELER> koch{};
        koch[0].tasten = TASTE_GRANATE;
        for (int t = 0; t < sekunden(6.0f); ++t) {
            kSwitch.schrittKoop(koch, aktiv);
            if (kSwitch.zustandFuerSpieler(0).spieler.amBodenLiegt) break;
        }
        REQUIRE(kSwitch.zustandFuerSpieler(0).spieler.amBodenLiegt);
        REQUIRE_FALSE(kSwitch.zustandFuerSpieler(1).spieler.amBodenLiegt);

        // Spieler 1 bleibt stehen: VEX muss nach dem Ausfall von Spieler 0 hart auf Spieler 1 umschwenken und ihn beschießen.
        const SpielZustand z1Vor = kSwitch.zustandFuerSpieler(1);
        const float hp1Vor = z1Vor.spieler.gesundheit + z1Vor.spieler.panzerung;
        const std::array<Eingabe, MAX_KOOP_SPIELER> ruhig{};
        bool vexFeuerte = false;
        float maxAusrichtungZuP1 = -1.0f;
        float ausrichtungZuP0AmPeak = 1.0f;

        for (int t = 0; t < sekunden(6.5f); ++t) {
            kSwitch.schrittKoop(ruhig, aktiv);
            for (const Ereignis& ev : kSwitch.ereignisse()) {
                if (ev.art == EreignisArt::GegnerLmg || ev.art == EreignisArt::GegnerSchuss ||
                    ev.art == EreignisArt::GegnerSniper || ev.art == EreignisArt::VexLaserWarnung) {
                    vexFeuerte = true;
                }
            }
            const SoldatZustand& vex = kSwitch.zustand().soldaten[static_cast<std::size_t>(vIdx)];
            const Vec3 blick{std::sin(vex.figur.richtung), 0.0f, std::cos(vex.figur.richtung)};
            const Vec3 p0 = kSwitch.zustandFuerSpieler(0).spieler.ort;
            const Vec3 p1 = kSwitch.zustandFuerSpieler(1).spieler.ort;
            const Vec3 d0{p0.x - vex.figur.pos.x, 0.0f, p0.z - vex.figur.pos.z};
            const Vec3 d1{p1.x - vex.figur.pos.x, 0.0f, p1.z - vex.figur.pos.z};
            const float l0 = laenge(d0);
            const float l1 = laenge(d1);
            if (l0 > 0.5f && l1 > 0.5f) {
                const float dot1 = skalar(blick, d1 * (1.0f / l1));
                const float dot0 = skalar(blick, d0 * (1.0f / l0));
                if (dot1 > maxAusrichtungZuP1) {
                    maxAusrichtungZuP1 = dot1;
                    ausrichtungZuP0AmPeak = dot0;
                }
            }
        }

        const SpielZustand z1Nach = kSwitch.zustandFuerSpieler(1);
        const float hp1Nach = z1Nach.spieler.gesundheit + z1Nach.spieler.panzerung;
        CHECK(kSwitch.zustand().vex.aktiv);
        CHECK(kSwitch.zustandFuerSpieler(0).spieler.amBodenLiegt);
        CHECK(vexFeuerte);
        CHECK(maxAusrichtungZuP1 > 0.90f);
        CHECK(maxAusrichtungZuP1 > ausrichtungZuP0AmPeak + 0.15f);
        CHECK(hp1Nach < hp1Vor);
    }
}

TEST_CASE("VEX Regression #7 & #10: Leibwaechter-HP nach/waehrend VEX & kein aktiver Schild-Regen / Ueberladung-Refill") {
    const auto werte = ladeTestWerte();

    auto basisMiniBossHp = [&](GegnerTyp typ) -> float {
        switch (typ) {
        case GegnerTyp::Pyromane: return werte->pyromane.gesundheit;
        case GegnerTyp::Phantom: return werte->phantom.gesundheit;
        case GegnerTyp::Techniker: return werte->techniker.gesundheit;
        case GegnerTyp::Juggernaut: return werte->juggernaut.gesundheit;
        default: return werte->soldat.gesundheit;
        }
    };

    // 1. Bug #7 (Koop W10): Leibwächter hat 55 % seiner eigenen Mini-Boss-HP (374..1100), NICHT 55 % von VEX (9570+).
    {
        Loadout lo;
        Spiel koop(baueIndustriegelaende(), werte, 701, lo);
        koop.aktiviereKoop(true);
        REQUIRE(koop.fuegeKoopSpielerHinzu(0, "Alpha", lo));
        REQUIRE(koop.fuegeKoopSpielerHinzu(1, "Bravo", lo));
        koop.setzeUnverwundbar(true);
        koop.starteWelle(10);
        const std::array<Eingabe, MAX_KOOP_SPIELER> eing{};
        const std::array<bool, MAX_KOOP_SPIELER> aktiv{true, true, false, false};
        REQUIRE(spawneBossFinaleKoop(koop, *werte, aktiv));
        const int vIdx = koop.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        laufeKoop(koop, eing, aktiv, sekunden(werte->kommandantVex.landungDauer + 0.3f));
        koop.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            koop.zustand().vex.gesundheitMax * 0.30f;
        laufeKoop(koop, eing, aktiv, 20);

        int leibIdx = -1;
        for (std::size_t i = 0; i < koop.zustand().soldaten.size(); ++i) {
            const SoldatZustand& s = koop.zustand().soldaten[i];
            if (s.lebt && istBossGegner(s.typ) && s.typ != GegnerTyp::KommandantVex) {
                leibIdx = static_cast<int>(i);
                break;
            }
        }
        REQUIRE(leibIdx >= 0);
        const SoldatZustand& leib = koop.zustand().soldaten[static_cast<std::size_t>(leibIdx)];
        // Koop mit 2 Spielern: zusätzlich × (1 + koop_schild_modul_faktor_pro_spieler).
        const float koopModul2 = 1.0f + werte->bossWelle.koopSchildModulFaktorProSpieler;
        const float erwartet = basisMiniBossHp(leib.typ) * werte->kommandantVex.leibwaechterHpFaktor * koopModul2;
        CHECK(leib.maxGesundheit == doctest::Approx(erwartet).epsilon(0.01f));
        CHECK(leib.gesundheit == doctest::Approx(erwartet).epsilon(0.01f));
        CHECK(leib.maxGesundheit <= 1500.0f * koopModul2);
    }

    // 2. Bug #7 (Solo W20): Leibwächter bleibt auch NACH VEX' Tod normal verwundbar und tödlich besiegbar.
    {
        const auto wStark = werteMit([](Werte& w) {
            w.sturmgewehr.streuungZiel = 0.0f;
            w.sturmgewehr.reichweiteVoll = 60.0f;
            w.sturmgewehr.schaden = 200.0f;
        });
        Spiel solo(offeneVexKarte(), wStark, 702);
        solo.setzeUnverwundbar(true);
        solo.starteWelle(20);
        REQUIRE(spawneBossFinaleSolo(solo, *wStark));
        const int vIdx = solo.zustand().vex.soldatIndex;
        REQUIRE(vIdx >= 0);
        laufe(solo, 0, sekunden(wStark->kommandantVex.landungDauer + 0.3f));
        solo.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            solo.zustand().vex.gesundheitMax * 0.30f;
        laufe(solo, 0, 20);

        int leibIdx = -1;
        for (std::size_t i = 0; i < solo.zustand().soldaten.size(); ++i) {
            const SoldatZustand& s = solo.zustand().soldaten[i];
            if (s.lebt && istBossGegner(s.typ) && s.typ != GegnerTyp::KommandantVex) {
                leibIdx = static_cast<int>(i);
                break;
            }
        }
        REQUIRE(leibIdx >= 0);
        CHECK(solo.zustand().soldaten[static_cast<std::size_t>(leibIdx)].maxGesundheit <= 1500.0f);

        // VEX zuerst töten, während der Leibwächter noch lebt.
        solo.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit = 1.0f;
        solo.zustandVeraenderbar().vex.schildAktiv = false;
        solo.zustandVeraenderbar().vex.schild = 0.0f;
        {
            const float r = solo.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur.richtung;
            const Vec3 hinter = solo.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur.pos -
                                Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
            solo.versetzeSpieler(hinter, r);
            solo.schritt({0, r, 0.0f});
            solo.schritt({TASTE_MESSER, r, 0.0f});
            laufe(solo, 0, sekunden(wStark->messer.dauer) + 3, r, 0.0f);
        }
        REQUIRE_FALSE(solo.zustand().vex.aktiv);
        REQUIRE_FALSE(solo.zustand().soldaten[static_cast<std::size_t>(vIdx)].lebt);
        REQUIRE(solo.zustand().soldaten[static_cast<std::size_t>(leibIdx)].lebt);

        // Jetzt den überlebenden Leibwächter mit normalem Gewehrfeuer sicher töten (max. 25 Schüsse).
        solo.setzeGegnerStehen(true);
        laufe(solo, 0, 20); // NavMesh-Läufer sauber anhalten
        const float leibHpVor = solo.zustand().soldaten[static_cast<std::size_t>(leibIdx)].gesundheit;
        {
            const SoldatZustand& g0 = solo.zustand().soldaten[static_cast<std::size_t>(leibIdx)];
            const Vec3 richtungMitte = laenge(Vec3{-g0.figur.pos.x, 0.0f, -g0.figur.pos.z}) > 0.5f
                                           ? normiert(Vec3{-g0.figur.pos.x, 0.0f, -g0.figur.pos.z})
                                           : Vec3{0.0f, 0.0f, -1.0f};
            const Vec3 stand = g0.figur.pos + richtungMitte * 5.0f;
            solo.versetzeSpieler(stand, 0.0f);
            const Vec3 brust0 = ortVon(poseTeil(berechnePose(g0.figur), TeilArt::Brust));
            const Blick b0 = zieleAuf(solo, brust0);
            laufe(solo, TASTE_ZIELEN, 30, b0.gier, b0.neigung);
            for (int s = 0; s < 25 && solo.zustand().soldaten[static_cast<std::size_t>(leibIdx)].lebt; ++s) {
                const SoldatZustand& g = solo.zustand().soldaten[static_cast<std::size_t>(leibIdx)];
                const Vec3 brust = ortVon(poseTeil(berechnePose(g.figur), TeilArt::Brust));
                const Blick b = zieleAuf(solo, brust);
                solo.schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
                laufe(solo, TASTE_ZIELEN, 20, b.gier, b.neigung);
            }
        }
        CHECK(leibHpVor <= 1500.0f);
        CHECK_FALSE(solo.zustand().soldaten[static_cast<std::size_t>(leibIdx)].lebt);
    }

    // 3. Bug #10: Aktiver VEX-Schild regeneriert NICHT (auch nicht bei gesetztem schildRegenSek oder ablaufender
    //    ueberladungAbklingzeit); erst NACH Schildbruch + Cooldown darf Schild-Überladung erneut auslösen.
    {
        const auto wSchild = werteMit([](Werte& w) {
            w.sturmgewehr.streuungZiel = 0.0f;
            w.sturmgewehr.reichweiteVoll = 60.0f;
            w.kommandantVex.schildRegenSek = 200.0f; // Code muss aktiven Schild trotzdem nicht regenerieren!
            w.kommandantVex.ueberladungAbklingzeit = 4.0f;
            w.kommandantVex.laserAbklingzeit = 99.0f;
            w.kommandantVex.moerserAbklingzeit = 99.0f;
            w.kommandantVex.fackelAbklingzeit = 99.0f;
            w.kommandantVex.raketeAbklingzeit = 99.0f;
            w.kommandantVex.stromausfallAbklingzeit = 99.0f;
        });
        Spiel s(offeneVexKarte(), wSchild, 703);
        s.setzeUnverwundbar(true);
        s.setzeGegnerStehen(true);
        s.setzeWellenPausiert(true);
        s.versetzeSpieler({0.0f, 0.0f, 16.0f}, PI);
        const int vIdx = s.spawneVexImSandkasten(1, true);
        REQUIRE(vIdx >= 0);

        // Phase-2-Übergang aktiviert den Schild mit 3600 HP.
        s.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            s.zustand().vex.gesundheitMax * 0.64f;
        laufe(s, 0, 5, PI, 0.0f);
        REQUIRE(s.zustand().vex.phase == 2);
        REQUIRE(s.zustand().vex.schildAktiv);
        CHECK(s.zustand().vex.schildMax == doctest::Approx(wSchild->kommandantVex.schildMax));
        CHECK(s.zustand().vex.schild == doctest::Approx(wSchild->kommandantVex.schildMax));

        // Schild auf 1000 HP senken und deutlich länger als ueberladungAbklingzeit (4 s) warten -> KEIN Regen, KEIN Refill!
        s.zustandVeraenderbar().vex.schild = 1000.0f;
        bool sahRefillAktiv = false;
        for (int t = 0; t < sekunden(14.0f); ++t) {
            s.schritt({0, PI, 0.0f});
            if (hatEreignis(s, EreignisArt::VexSchildUeberladung)) sahRefillAktiv = true;
            CHECK(s.zustand().vex.schild == doctest::Approx(1000.0f));
        }
        CHECK_FALSE(sahRefillAktiv);
        CHECK(s.zustand().vex.schildAktiv);

        // Schild brechen -> danach zählt ueberladungCd herunter und Schild-Überladung reaktiviert sauber.
        s.zustandVeraenderbar().vex.schild = 1.0f;
        const Vec3 vexBrust = ortVon(poseTeil(berechnePose(s.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur),
                                              TeilArt::Brust));
        const Blick b = zieleAuf(s, vexBrust);
        laufe(s, TASTE_ZIELEN, 20, b.gier, b.neigung);
        s.schritt({TASTE_ZIELEN | TASTE_FEUERN, b.gier, b.neigung});
        REQUIRE_FALSE(s.zustand().vex.schildAktiv);
        REQUIRE(s.zustand().vex.schild == 0.0f);

        bool sahNeuAktiv = false;
        for (int t = 0; t < sekunden(26.0f); ++t) {
            s.schritt({0, b.gier, b.neigung});
            if (hatEreignis(s, EreignisArt::VexSchildUeberladung)) {
                sahNeuAktiv = true;
                break;
            }
        }
        CHECK(sahNeuAktiv);
        CHECK(s.zustand().vex.schildAktiv);
        CHECK(s.zustand().vex.schild == doctest::Approx(s.zustand().vex.schildMax));
    }
}

TEST_CASE("VEX Wand- & Gebaeudeschutz: kein Durchglitchen beim Laufen & kein Springen durch Waende") {
    const auto werte = ladeTestWerte();

    // A) Industriegelände: Spieler im Bürogebäude (EG & Dach) sowie in der Großen Halle.
    //    VEX darf in keiner Phase in den Grundriss (inkl. 1,5 m Wandabstand) glitchen oder springen.
    {
        Spiel spiel(baueIndustriegelaende(), werte, 801);
        spiel.setzeUnverwundbar(true);
        spiel.setzeWellenPausiert(true);
        spiel.versetzeSpieler({0.0f, 0.0f, 10.0f}, PI);
        const int vIdx = spiel.spawneVexImSandkasten(1, true);
        REQUIRE(vIdx >= 0);

        auto imGebaeudeMitRand = [&](Vec3 p, float rand) {
            for (const Gebaeude& geb : spiel.karte().gebaeude) {
                if (p.x >= geb.x0 - rand && p.x <= geb.x1 + rand && p.z >= geb.z0 - rand && p.z <= geb.z1 + rand) {
                    return true;
                }
            }
            return false;
        };

        // 1. Spieler ins Bürogebäude EG (-42, 0, -16) in Phase 1 -> VEX rückt außen heran, bleibt aber draußen.
        spiel.versetzeSpieler({-42.0f, 0.0f, -16.0f}, 0.0f);
        const Vec3 startPos = spiel.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur.pos;
        const float startAbst = abstandWaagerecht(startPos, {-42.0f, 0.0f, -16.0f});
        for (int t = 0; t < sekunden(7.0f); ++t) {
            spiel.schritt({});
            const Vec3 vp = spiel.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur.pos;
            CHECK_FALSE(imGebaeudeMitRand(vp, 1.5f));
        }
        const float nachEgAbst = abstandWaagerecht(
            spiel.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur.pos, {-42.0f, 0.0f, -16.0f});
        CHECK(nachEgAbst < startAbst - 2.0f);

        // 2. Phase 3: Spieler aufs Bürodach (-42, 7.0, -16) und danach in die Große Halle (-6, 0, -27).
        spiel.zustandVeraenderbar().soldaten[static_cast<std::size_t>(vIdx)].gesundheit =
            spiel.zustand().vex.gesundheitMax * 0.25f;
        spiel.versetzeSpieler({-42.0f, 7.0f, -16.0f}, 0.0f);
        for (int t = 0; t < sekunden(6.0f); ++t) {
            spiel.schritt({});
            const Vec3 vp = spiel.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur.pos;
            CHECK_FALSE(imGebaeudeMitRand(vp, 1.5f));
        }

        spiel.versetzeSpieler({-6.0f, 0.0f, -27.0f}, 0.0f);
        for (int t = 0; t < sekunden(8.0f); ++t) {
            spiel.schritt({});
            const Vec3 vp = spiel.zustand().soldaten[static_cast<std::size_t>(vIdx)].figur.pos;
            CHECK_FALSE(imGebaeudeMitRand(vp, 1.5f));
        }
    }

    // B) Phase-3 Exo-Sprung wird von einer durchgehenden Wand zwischen VEX und Spieler zuverlässig blockiert,
    //    während derselbe Aufbau ohne Wand sauber springt.
    {
        const auto sprungWerte = werteMit([](Werte& w) {
            w.kommandantVex.laufTempo = 0.1f;
            w.kommandantVex.phase2Tempo = 0.1f;
            w.kommandantVex.phase3Tempo = 0.1f;
            w.kommandantVex.sprungAbklingzeit = 2.0f;
            w.kommandantVex.laserAbklingzeit = 99.0f;
            w.kommandantVex.moerserAbklingzeit = 99.0f;
            w.kommandantVex.fackelAbklingzeit = 99.0f;
            w.kommandantVex.raketeAbklingzeit = 99.0f;
            w.kommandantVex.stromausfallAbklingzeit = 99.0f;
            w.kommandantVex.ueberladungAbklingzeit = 99.0f;
            w.kommandantVex.napalmAbklingzeit = 99.0f;
        });

        Karte wandKarte = offeneVexKarte();
        wandKarte.spielerStart = {0.0f, 0.0f, 8.0f};
        Block wand;
        wand.mitte = {0.0f, 3.0f, 0.0f};
        wand.groesse = {50.0f, 6.0f, 0.6f};
        wand.art = BlockArt::Wand;
        wandKarte.bloecke.push_back(wand);

        Spiel mitWand(wandKarte, sprungWerte, 802);
        mitWand.setzeUnverwundbar(true);
        mitWand.setzeWellenPausiert(true);
        // Über spawneVexImSandkasten auf Nordseite spawnen, dann Spieler hinter die Wand stellen.
        mitWand.versetzeSpieler({0.0f, 0.0f, -20.0f}, 0.0f);
        const int vAktiv = mitWand.spawneVexImSandkasten(3, true);
        REQUIRE(vAktiv >= 0);
        mitWand.versetzeSpieler({0.0f, 0.0f, 8.0f}, PI);

        bool sprangDurchWand = false;
        for (int t = 0; t < sekunden(18.0f); ++t) {
            mitWand.schritt({});
            if (mitWand.zustand().vex.sprungAktiv || hatEreignis(mitWand, EreignisArt::VexExoSprung)) {
                sprangDurchWand = true;
            }
            CHECK(mitWand.zustand().soldaten[static_cast<std::size_t>(vAktiv)].figur.pos.z < -0.5f);
        }
        CHECK_FALSE(sprangDurchWand);

        // Gegenprobe ohne Wand: unter identischen Werten & Abständen löst der Exo-Sprung sauber aus!
        Spiel ohneWand(offeneVexKarte(), sprungWerte, 803);
        ohneWand.setzeUnverwundbar(true);
        ohneWand.setzeWellenPausiert(true);
        ohneWand.versetzeSpieler({0.0f, 0.0f, -20.0f}, 0.0f);
        const int vFrei = ohneWand.spawneVexImSandkasten(3, true);
        REQUIRE(vFrei >= 0);
        ohneWand.versetzeSpieler({0.0f, 0.0f, 8.0f}, PI);
        bool sahSprung = false;
        for (int t = 0; t < sekunden(18.0f); ++t) {
            ohneWand.schritt({});
            if (ohneWand.zustand().vex.sprungAktiv || hatEreignis(ohneWand, EreignisArt::VexExoSprung)) {
                sahSprung = true;
                break;
            }
        }
        CHECK(sahSprung);
    }
}

TEST_CASE("VEX Koop-Balance (30.11.2026): ein Koop-Faktor, Beitritt/Verlassen, verteilte Moerser & Raketen") {
    const auto werte = ladeTestWerte();
    const BossWelleWerte& bw = werte->bossWelle;
    const KommandantVexWerte& kv = werte->kommandantVex;
    CHECK(bw.koopHpFaktorProSpieler == doctest::Approx(0.50f));
    CHECK(bw.koopSchildModulFaktorProSpieler == doctest::Approx(0.50f));
    CHECK(bw.koopVerstaerkungProSpieler == 1);
    auto hpSkala = [&](int n) { return 1.0f + static_cast<float>(n - 1) * bw.koopHpFaktorProSpieler; };
    auto modulSkala = [&](int n) { return 1.0f + static_cast<float>(n - 1) * bw.koopSchildModulFaktorProSpieler; };

    // 1. Welle 10 mit 4 Spielern: Leben & Schild mit dem Koop-Faktor; Verlassen/Beitritt rechnet anteilig um.
    {
        Loadout lo;
        Spiel k(baueIndustriegelaende(), werte, 900, lo);
        k.aktiviereKoop(true);
        std::array<bool, MAX_KOOP_SPIELER> aktiv{};
        for (int p = 0; p < 4; ++p) {
            REQUIRE(k.fuegeKoopSpielerHinzu(p, "P" + std::to_string(p), lo));
            aktiv[static_cast<std::size_t>(p)] = true;
        }
        k.setzeUnverwundbar(true);
        k.starteWelle(10);
        REQUIRE(spawneBossFinaleKoop(k, *werte, aktiv));
        const std::size_t vIdx = static_cast<std::size_t>(k.zustand().vex.soldatIndex);
        REQUIRE(vIdx < k.zustand().soldaten.size());
        CHECK(k.zustand().vex.gesundheitMax == doctest::Approx(kv.gesundheit * hpSkala(4)));
        CHECK(k.zustand().vex.schildMax == doctest::Approx(kv.schildMax * modulSkala(4)));

        // Landung abwarten, dann VEX knapp über die Phase-2-Schwelle (66 %) setzen.
        laufeKoop(k, std::array<Eingabe, MAX_KOOP_SPIELER>{}, aktiv, sekunden(kv.landungDauer + 0.3f));
        REQUIRE_FALSE(k.zustand().vex.landungAktiv);
        const float anteil = kv.phase2Schwelle + 0.01f;
        {
            SoldatZustand& vx = k.zustandVeraenderbar().soldaten[vIdx];
            vx.gesundheit = vx.maxGesundheit * anteil;
        }
        // Spieler 3 verlässt das Spiel mitten im Kampf -> 3-Spieler-Werte, Prozentstand bleibt gleich.
        k.entferneKoopSpieler(3);
        aktiv[3] = false;
        {
            const SoldatZustand& vx = k.zustand().soldaten[vIdx];
            CHECK(k.zustand().vex.gesundheitMax == doctest::Approx(kv.gesundheit * hpSkala(3)));
            CHECK(vx.maxGesundheit == doctest::Approx(kv.gesundheit * hpSkala(3)));
            CHECK(vx.gesundheit / vx.maxGesundheit == doctest::Approx(anteil));
            CHECK(k.zustand().vex.schildMax == doctest::Approx(kv.schildMax * modulSkala(3)));
        }
        laufeKoop(k, std::array<Eingabe, MAX_KOOP_SPIELER>{}, aktiv, 5);
        CHECK(k.zustand().vex.phase == 1); // kein ungewollter Phasenwechsel durch die Umrechnung

        // Spieler 3 kommt zurück -> wieder 4-Spieler-Werte, Prozentstand unverändert.
        REQUIRE(k.fuegeKoopSpielerHinzu(3, "P3", lo));
        aktiv[3] = true;
        {
            const SoldatZustand& vx = k.zustand().soldaten[vIdx];
            CHECK(k.zustand().vex.gesundheitMax == doctest::Approx(kv.gesundheit * hpSkala(4)));
            CHECK(vx.gesundheit / vx.maxGesundheit == doctest::Approx(anteil));
            CHECK(k.zustand().vex.schildMax == doctest::Approx(kv.schildMax * modulSkala(4)));
        }
        laufeKoop(k, std::array<Eingabe, MAX_KOOP_SPIELER>{}, aktiv, 5);
        CHECK(k.zustand().vex.phase == 1);

        // Bis auf einen Spieler verlassen alle -> Solo-Werte.
        k.entferneKoopSpieler(3);
        k.entferneKoopSpieler(2);
        k.entferneKoopSpieler(1);
        CHECK(k.zustand().vex.gesundheitMax == doctest::Approx(kv.gesundheit));
        CHECK(k.zustand().vex.schildMax == doctest::Approx(kv.schildMax));
        const SoldatZustand& vx = k.zustand().soldaten[vIdx];
        CHECK(vx.gesundheit / vx.maxGesundheit == doctest::Approx(anteil));
    }

    // Hilfen für 2./3.: n Koop-Spieler laufen sternförmig auseinander, danach erscheint VEX im Sandkasten.
    auto baueVerteiltenKoop = [](const std::shared_ptr<const Werte>& w, int n, std::uint64_t saat,
                                 std::array<bool, MAX_KOOP_SPIELER>& aktiv, int phase) {
        Loadout lo;
        auto k = std::make_unique<Spiel>(offeneVexKarte(), w, saat, lo);
        k->aktiviereKoop(true);
        for (int p = 0; p < n; ++p) {
            REQUIRE(k->fuegeKoopSpielerHinzu(p, "P" + std::to_string(p), lo));
            aktiv[static_cast<std::size_t>(p)] = true;
        }
        k->setzeUnverwundbar(true);
        k->setzeWellenPausiert(true);
        std::array<Eingabe, MAX_KOOP_SPIELER> lauf{};
        for (int p = 0; p < n; ++p) {
            lauf[static_cast<std::size_t>(p)].tasten = TASTE_VOR | TASTE_SPRINTEN;
            lauf[static_cast<std::size_t>(p)].gier = 2.0f * PI * static_cast<float>(p) / static_cast<float>(n);
        }
        laufeKoop(*k, lauf, aktiv, sekunden(2.5f));
        laufeKoop(*k, std::array<Eingabe, MAX_KOOP_SPIELER>{}, aktiv, sekunden(0.5f));
        float minAbstand = 1.0e9f;
        for (int a = 0; a < n; ++a) {
            for (int b = a + 1; b < n; ++b) {
                minAbstand = std::min(minAbstand, abstandWaagerecht(k->spielerFuerPlatz(a).ort, k->spielerFuerPlatz(b).ort));
            }
        }
        REQUIRE(minAbstand > 6.0f);
        REQUIRE(k->spawneVexImSandkasten(phase, true) >= 0);
        return k;
    };
    auto naechsteMoerserSalve = [](Spiel& k, const std::array<bool, MAX_KOOP_SPIELER>& aktiv, int maxTakte,
                                   std::vector<MoerserZiel>& salve) {
        const std::array<Eingabe, MAX_KOOP_SPIELER> still{};
        for (int t = 0; t < maxTakte; ++t) {
            const bool warLeer = k.zustand().moerserZiele.empty();
            k.schrittKoop(still, aktiv);
            if (warLeer && !k.zustand().moerserZiele.empty()) {
                salve = k.zustand().moerserZiele;
                return true;
            }
        }
        return false;
    };
    auto direktGetroffen = [](const Spiel& k, int platz, const std::vector<MoerserZiel>& salve) {
        for (const MoerserZiel& mz : salve) {
            if (mz.besitzer < 0 && abstandWaagerecht(mz.ort, k.spielerFuerPlatz(platz).ort) <= 1.25f) return true;
        }
        return false;
    };
    // Kein Warnlaser/keine Raketen (Reichweite 0,5 m) -> die erste Spezialfähigkeit ist der Mörser.
    const auto werteMoerser = werteMit([](Werte& w) {
        w.kommandantVex.laserReichweite = 0.5f;
        w.kommandantVex.moerserAbklingzeit = 1.0f;
    });

    // 2a. 4 Spieler: eine Salve mit 4 Kreisen, jeder Spieler bekommt einen direkten Einschlag.
    {
        std::array<bool, MAX_KOOP_SPIELER> aktiv{};
        auto k = baueVerteiltenKoop(werteMoerser, 4, 910, aktiv, 1);
        std::vector<MoerserZiel> salve;
        REQUIRE(naechsteMoerserSalve(*k, aktiv, sekunden(20.0f), salve));
        CHECK(salve.size() == 4);
        for (int p = 0; p < 4; ++p) {
            CAPTURE(p);
            CHECK(direktGetroffen(*k, p, salve));
        }
    }

    // 2b. 6 Spieler: höchstens 4 Kreise pro Salve (Snapshot-Budget), aber nach 2 Salven war jeder einmal dran.
    {
        std::array<bool, MAX_KOOP_SPIELER> aktiv{};
        auto k = baueVerteiltenKoop(werteMoerser, 6, 911, aktiv, 1);
        std::array<bool, 6> getroffen{};
        for (int s = 0; s < 2; ++s) {
            std::vector<MoerserZiel> salve;
            REQUIRE(naechsteMoerserSalve(*k, aktiv, sekunden(25.0f), salve));
            CHECK(salve.size() == 4);
            for (int p = 0; p < 6; ++p) {
                if (direktGetroffen(*k, p, salve)) getroffen[static_cast<std::size_t>(p)] = true;
            }
        }
        for (int p = 0; p < 6; ++p) {
            CAPTURE(p);
            CHECK(getroffen[static_cast<std::size_t>(p)]);
        }
    }

    // 3. Raketenfächer (Phase 2) mit 3 verteilten Spielern: jeder Spieler bekommt eine eigene Rakete.
    {
        std::array<bool, MAX_KOOP_SPIELER> aktiv{};
        auto k = baueVerteiltenKoop(werte, 3, 920, aktiv, 2);
        const std::array<Eingabe, MAX_KOOP_SPIELER> still{};
        bool gesehen = false;
        for (int t = 0; t < sekunden(45.0f) && !gesehen; ++t) {
            const bool warAus = !k->zustand().vex.raketenLaserAktiv;
            k->schrittKoop(still, aktiv);
            if (!warAus || !k->zustand().vex.raketenLaserAktiv) continue;
            gesehen = true;
            const auto ziele = k->zustand().vex.raketenZiele;
            for (int p = 0; p < 3; ++p) {
                bool hatRakete = false;
                for (const Vec3& z : ziele) {
                    if (abstandWaagerecht(z, k->spielerFuerPlatz(p).ort) <= 0.5f) hatRakete = true;
                }
                CAPTURE(p);
                CHECK(hatRakete);
            }
        }
        CHECK(gesehen);
    }
}
