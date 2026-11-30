// Hauptprogramm der Darstellung: Testschalter (Refactoring Phase 6d, aus spiele() verschoben) – Gegner, Bosse
// und VEX für die Test-Bilder setzen, Menüs für --test-bild öffnen, der feste Ablauf --test-ablauf, das
// Speichern der Menü-Testbilder, der Screenshot-Bericht und die Waffen-Prüfbank.
#include "darstellung/haupt_intern.h"

#include "darstellung/effekte.h"
#include "darstellung/einstellungen.h"
#include "darstellung/koop_client.h"
#include "darstellung/optionen.h"
#include "darstellung/tasten.h"
#include "darstellung/zeichner.h"
#include "kern/bau.h"
#include "kern/spiel.h"
#include "kern/werte.h"

#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace milly::haupt_intern {

// Testschalter im Wellen-Modus (--test-gegner, --test-bosse, --test-vex, Rauch …): Gegner, Bosse und VEX
// fest hinstellen, bevor die erste Bildschleife läuft.
void TestGegnerVorbereitung::richteEin() {
    if (welt->spiel() && *szene == Szene::Wellen &&
        (o.testGegner || o.testGegnerNeu || o.testBosse || !o.testBossEffekt.empty() || o.testVex || o.testLetzteGegner || o.testRauchGesetzt)) {
        // Test-Bilder im Wellen-Modus: Gegnertypen ansehen, Rauch setzen.
        Spiel& sp = *welt->spiel();
        if (o.testGegner) {
            sp.stoppeWellen();
            sp.setzeGegnerStehen(true); // fest gezielte Test-Aufnahmen brauchen Gegner, die stehen bleiben
            const SpielerZustand& s = sp.zustand().spieler;
            const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
            const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
            const float zumSpieler = s.gier + PI;
            sp.setzeGegner(GegnerTyp::Soldat, s.ort + vorn * 7.0f - rechts * 1.6f, zumSpieler);
            sp.setzeGegner(GegnerTyp::Stuermer, s.ort + vorn * 7.0f, zumSpieler);
            sp.setzeGegner(GegnerTyp::Gepanzerter, s.ort + vorn * 7.0f + rechts * 1.6f, zumSpieler);
            sp.setzeUnverwundbar(true);
            protokoll.zeile("Gegnerwaffen (M5a): Söldner %d, Stürmer %d, Gepanzerter %d Quader",
                            gegnerWaffenQuader(welt->werte(), GegnerTyp::Soldat),
                            gegnerWaffenQuader(welt->werte(), GegnerTyp::Stuermer),
                            gegnerWaffenQuader(welt->werte(), GegnerTyp::Gepanzerter));
        }
        if (o.testGegnerNeu) {
            // Die vier neuen Gegner (24.11.2026) nebeneinander vor dem Spieler: Juggernaut, Infiltrator, Grenadier,
            // Sniper (von links nach rechts). Alle 7 m entfernt, nur der Grenadier 13 m (näher als 9 m schießt er nicht).
            sp.stoppeWellen();
            sp.setzeGegnerStehen(true);
            const SpielerZustand& s = sp.zustand().spieler;
            const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
            const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
            const float zumSpieler = s.gier + PI;
            // --test-gegner-mitte N rückt die Reihe so, dass Gegner N (0 bis 5) genau vor dem Fadenkreuz steht
            // (der Blick dreht die ganze Reihe mit; so kann ein Testlauf einen bestimmten Gegner treffen).
            const float plaetze[6] = {-3.5f, -2.0f, -0.5f, 1.0f, 2.5f, 4.0f};
            const float schub = o.testGegnerMitte >= 0 && o.testGegnerMitte < 6 ? plaetze[o.testGegnerMitte] : 0.0f;
            sp.setzeGegner(GegnerTyp::Juggernaut, s.ort + vorn * 7.0f + rechts * (plaetze[0] - schub), zumSpieler);
            sp.setzeGegner(GegnerTyp::Infiltrator, s.ort + vorn * 7.0f + rechts * (plaetze[1] - schub), zumSpieler);
            sp.setzeGegner(GegnerTyp::Grenadier, s.ort + vorn * 13.0f + rechts * (plaetze[2] - schub), zumSpieler);
            sp.setzeGegner(GegnerTyp::Sniper, s.ort + vorn * o.testSniperAbstand + rechts * (plaetze[3] - schub), zumSpieler);
            sp.setzeGegner(GegnerTyp::Bomber, s.ort + vorn * 6.0f + rechts * (plaetze[4] - schub), zumSpieler);
            sp.setzeGegner(GegnerTyp::Schildtraeger, s.ort + vorn * 5.2f + rechts * (plaetze[5] - schub), zumSpieler);
            sp.setzeUnverwundbar(true);
            protokoll.zeile(
                "Gegnerwaffen (neue Gegner): Juggernaut %d, Infiltrator %d, Grenadier %d, Sniper %d, Bomber %d, Schildträger %d Quader",
                gegnerWaffenQuader(welt->werte(), GegnerTyp::Juggernaut),
                gegnerWaffenQuader(welt->werte(), GegnerTyp::Infiltrator),
                gegnerWaffenQuader(welt->werte(), GegnerTyp::Grenadier),
                gegnerWaffenQuader(welt->werte(), GegnerTyp::Sniper),
                gegnerWaffenQuader(welt->werte(), GegnerTyp::Bomber),
                gegnerWaffenQuader(welt->werte(), GegnerTyp::Schildtraeger));
        }
        if (o.testBosse) {
            // Deterministische Aufstellung aller 3 Phase-1-Bosse (Pyromane, Phantom, Techniker mit Schutz-Drohne)
            // plus 2 aktive Sentry Guns mit rotem Ziel-Laser direkt im Sichtfeld vor dem Spieler.
            sp.stoppeWellen();
            sp.setzeGegnerStehen(true);
            sp.setzeUnverwundbar(true);
            const SpielerZustand& s = sp.zustand().spieler;
            const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
            const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
            const float zumSpieler = s.gier + PI;
            // Pyromane leicht seitlich gedreht, damit sowohl Flammenwerfer als auch der leuchtende Rückentank sichtbar sind.
            const int pyroIdx = sp.setzeGegner(GegnerTyp::Pyromane, s.ort + vorn * 6.8f - rechts * 2.4f, zumSpieler - 0.55f);
            const int phantomIdx = sp.setzeGegner(GegnerTyp::Phantom, s.ort + vorn * 6.4f, zumSpieler);
            const int techIdx = sp.setzeGegner(GegnerTyp::Techniker, s.ort + vorn * 6.8f + rechts * 2.4f, zumSpieler);
            int sentries = 0;
            if (sp.spawneSentryFuerTest(techIdx, s.ort + vorn * 5.0f + rechts * 1.15f, zumSpieler) >= 0) ++sentries;
            if (sp.spawneSentryFuerTest(techIdx, s.ort + vorn * 5.2f + rechts * 3.45f, zumSpieler) >= 0) ++sentries;
            protokoll.zeile("Test Phase-1-Bosse: Pyromane #%d, Phantom #%d, Techniker #%d + %d Sentry Guns",
                            pyroIdx, phantomIdx, techIdx, sentries);
        }
        if (!o.testBossEffekt.empty()) {
            const bool emp = (o.testBossEffekt == "emp" || o.testBossEffekt == "alle");
            const bool betaebt = (o.testBossEffekt == "betaebt" || o.testBossEffekt == "alle");
            const bool sentryZiel = (o.testBossEffekt == "sentry" || o.testBossEffekt == "alle");
            sp.testSetzeBossEffekte(emp ? 3.2f : 0.0f, betaebt ? 0.50f : 0.0f, sentryZiel);
            if (sentryZiel) {
                for (SentryZustand& sg : sp.zustandVeraenderbar().sentries) {
                    sg.prioAktiv = true;
                    sg.prioSpielerId = 0;
                    sg.laserAn = true;
                }
            }
            protokoll.zeile("Test Boss-HUD-Effekt: %s (emp=%d, betaebt=%d, sentry=%d)",
                            o.testBossEffekt.c_str(), emp ? 1 : 0, betaebt ? 1 : 0, sentryZiel ? 1 : 0);
        }
        if (o.testVex) {
            sp.springeZuWelle(10);
            sp.setzeWellenPausiert(true);
            sp.entferneAlleGegner();
            sp.setzeUnverwundbar(true);
            if (!o.testOrtGesetzt) {
                sp.versetzeSpieler({0.0f, 0.0f, 18.5f}, o.testBlick ? gradZuBogen(o.testBlickGier) : PI);
            }
            const SpielerZustand& s = sp.zustand().spieler;
            const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
            const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
            const float zumSpieler = s.gier + PI;
            const bool weiterAbstand = (o.testVexEffekt == "napalm" || o.testVexEffekt == "raketen" ||
                                        o.testVexEffekt == "moerser" || o.testVexEffekt == "sprung" ||
                                        o.testVexEffekt == "alle");
            // 5,5-m-Gigant (skala 2,65) + 6,3-m-Schildkuppel: ~16,5–17,2 m Abstand für volles 16:9-Framing von Fuß bis Kopf;
            // bei explizitem --test-ort (z. B. t4_landung bei z=-12) bleibt der Ort respektiert.
            const float abstand = (o.testVexEffekt == "landung") ? 14.5f : (weiterAbstand ? 17.2f : 16.5f);
            const Vec3 vexOrt{s.ort.x + vorn.x * abstand, 0.0f, s.ort.z + vorn.z * abstand};
            const int vexIdx = sp.setzeGegner(GegnerTyp::KommandantVex, vexOrt, zumSpieler);
            if (!o.testVexEffekt.empty()) sp.setzeGegnerStehen(true);

            SpielZustand& sz = sp.zustandVeraenderbar();
            sz.wellen.welle = 10;
            sz.wellen.phase = WellenPhase::Kampf;
            sz.wellen.seitWellenStart = 10.0f;
            sz.wellen.gesamt = 1;
            sz.wellen.uebrig = 1;
            sz.anzeige.blendung = 0.0f;
            const int ph = std::clamp(o.testVexPhase, 1, 3);
            if (vexIdx >= 0 && static_cast<std::size_t>(vexIdx) < sz.soldaten.size()) {
                SoldatZustand& vx = sz.soldaten[static_cast<std::size_t>(vexIdx)];
                sz.vex.aktiv = true;
                sz.vex.soldatIndex = static_cast<std::int16_t>(vexIdx);
                sz.vex.phase = static_cast<std::uint8_t>(ph);
                if (ph == 1) {
                    sz.vex.modulMaske = 0x0Fu;
                    sz.vex.ueberhitzt = false;
                    sz.vex.schildAktiv = false;
                    sz.vex.schild = 0.0f;
                    vx.gesundheit = sz.vex.gesundheitMax;
                } else if (ph == 2) {
                    sz.vex.modulMaske = 0x07u;
                    sz.vex.ueberhitzt = false;
                    sz.vex.schildAktiv = true;
                    sz.vex.schild = sz.vex.schildMax * 0.85f;
                    vx.gesundheit = sz.vex.gesundheitMax * 0.56f;
                } else {
                    sz.vex.modulMaske = 0x05u;
                    sz.vex.ueberhitzt = true;
                    sz.vex.schildAktiv = false;
                    sz.vex.schild = 0.0f;
                    vx.gesundheit = sz.vex.gesundheitMax * 0.24f;
                }
                sz.vex.gesundheit = vx.gesundheit;
                if (o.testVexEffekt == "landung") {
                    sz.vex.landungAktiv = true;
                    vx.figur.pos = vexOrt + Vec3{0.0f, 2.2f, 0.0f};
                }
            }
            if (o.testVexEffekt == "leibwaechter" || o.testVexEffekt == "alle") {
                const Vec3 guardOrt = vexOrt + rechts * 4.2f - vorn * 0.4f;
                if (sp.setzeGegner(GegnerTyp::Pyromane, guardOrt, zumSpieler - 0.30f) >= 0) {
                    sz.wellen.gesamt = 2;
                    sz.wellen.uebrig = 2;
                }
            }
            if (o.testVexEffekt == "stromausfall") {
                sz.wellen.bossStromausfallRest = 14.5f;
            }
            if (o.testVexEffekt == "buff" || o.testVexEffekt == "alle") {
                sz.spieler.vexBuffArt = VexBuffArt::Schaden;
                sz.spieler.vexBuffWellen = 2;
            }
            testVexLauf.aktiv = true;
            testVexLauf.vexIdx = vexIdx;
            testVexLauf.phase = ph;
            testVexLauf.vexOrt = vexOrt;
            testVexLauf.spielerOrt = {s.ort.x, 0.0f, s.ort.z};
            testVexLauf.vorn = vorn;
            testVexLauf.rechts = rechts;
            testVexLauf.effekt = o.testVexEffekt;
            protokoll.zeile("Test Kommandant VEX: #%d, Phase %d, Effekt=%s", vexIdx, ph,
                            o.testVexEffekt.empty() ? "standard" : o.testVexEffekt.c_str());
        }
        if (o.testLetzteGegner) {
            // Testbild für die Pfeil-Indikation der letzten 3 Gegner (1 im Bild, 2 außerhalb).
            sp.springeZuWelle(3);
            sp.setzeWellenPausiert(true);
            sp.entferneAlleGegner();
            sp.setzeGegnerStehen(true);
            sp.setzeUnverwundbar(true);
            const SpielerZustand& s = sp.zustand().spieler;
            const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
            const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
            const float zumSpieler = s.gier + PI;
            int gesetzt = 0;
            if (sp.setzeGegner(GegnerTyp::Soldat, s.ort + vorn * 16.0f + rechts * 2.0f, zumSpieler) >= 0) ++gesetzt;
            if (sp.setzeGegner(GegnerTyp::Stuermer, s.ort + vorn * 4.0f - rechts * 18.0f, zumSpieler) >= 0) ++gesetzt;
            if (sp.setzeGegner(GegnerTyp::Gepanzerter, s.ort - vorn * 14.0f + rechts * 12.0f, zumSpieler) >= 0) ++gesetzt;
            while (gesetzt < 3 && sp.spawneGegnerImSandkasten(GegnerTyp::Soldat) >= 0) ++gesetzt;
            sp.zustandVeraenderbar().wellen.uebrig = gesetzt;
            sp.zustandVeraenderbar().wellen.gesamt = gesetzt;
            sp.zustandVeraenderbar().wellen.seitWellenStart = 10.0f;
            protokoll.zeile("Test letzte 3 Gegner: %d Gegner gesetzt (Welle 3, pausiert)", gesetzt);
        }
        if (o.testRauchGesetzt) sp.setzeRauch({o.testRauch[0], o.testRauch[1], o.testRauch[2]});
        welt->aktualisiereZustand();
    }
}

// Testbilder der übrigen Menüs (M5d): das Menü öffnen, das fotografiert werden soll (nur mit --test-bild).
void MenueTestVorbereitung::richteEin() {
    if (o.testBild == "spielen") menue.zeigeHauptmenueSeite(1);
    if (o.testBild == "einstellungen" || o.testBild == "einstellungen_steuerung") {
        menueOffen = true;
        menue.setzeEinstellungenReiter(0);
    } else if (o.testBild == "einstellungen_bild" || o.testBild == "rueckkehr") {
        menueOffen = true;
        menue.setzeEinstellungenReiter(1);
    } else if (o.testBild == "einstellungen_ton") {
        menueOffen = true;
        menue.setzeEinstellungenReiter(2);
        tonGeraete = Ton::ausgabeGeraete();
    } else if (o.testBild == "einstellungen_anzeige") {
        menueOffen = true;
        menue.setzeEinstellungenReiter(3);
    } else if (o.testBild == "einstellungen_konflikt") {
        menueOffen = true;
        menue.oeffneTestTastenKonflikt();
    } else if (o.testBild == "einstellungen_standard") {
        menueOffen = true;
        menue.oeffneTestStandardFrage();
    }
    if (o.testBild == "koop" || o.testBild == "koop_online" || o.testBild == "lobby" || o.testBild == "koop_runde") {
        koopVerbindenOffen = true;
    }
    if (o.testBild == "werkbank" || o.testBild == "loadout" ||
        o.testBild == "werkbank_wechsler" || o.testBild == "werkbank_umbau" || o.testBild == "werkbank_skins") {
        werkbankOffen = true;
        menue.oeffneWerkbankFrisch();
        if (o.testWerkbankPlatz >= 0) menue.setzeWerkbankWechslerPlatz(o.testWerkbankPlatz);
        const std::optional<Slot> testSlotOpt = slotAusKennung(o.testSlot);
        if (testSlotOpt) menue.setzeWerkbankSlot(static_cast<int>(*testSlotOpt));

        if (o.testBild == "loadout" || o.testWerkbankLoadout) {
            menue.setzeWerkbankSeite(WerkbankSeite::Loadout);
        } else if (o.testBild == "werkbank_wechsler") {
            menue.setzeWerkbankSeite(WerkbankSeite::WaffenWechsler);
        } else if (o.testBild == "werkbank_skins") {
            menue.setzeWerkbankSeite(WerkbankSeite::Skins);
            if (testSlotOpt && *testSlotOpt == Slot::Anhaenger) menue.setzeWerkbankAnhaenger(true);
        } else if (o.testBild == "werkbank_umbau") {
            menue.setzeWerkbankSeite(WerkbankSeite::Umbau);
            if (testSlotOpt && !istKosmetik(*testSlotOpt)) menue.setzeWerkbankPopoverOffen(true);
        } else {
            // --test-bild werkbank: startet standardmäßig im Loadout-Hauptmenü; mit Slot-/Umbau-Flags direkt dort.
            if (testSlotOpt && istKosmetik(*testSlotOpt)) {
                menue.setzeWerkbankSeite(WerkbankSeite::Skins);
                menue.setzeWerkbankAnhaenger(*testSlotOpt == Slot::Anhaenger);
            } else if (testSlotOpt || o.testWerkbankPraxis || !o.testWerkbankVorschau.empty() || o.testWerkbankUiAus) {
                menue.setzeWerkbankSeite(WerkbankSeite::Umbau);
                if (testSlotOpt) menue.setzeWerkbankPopoverOffen(true);
            } else {
                menue.setzeWerkbankSeite(WerkbankSeite::Loadout);
            }
        }
        if (o.testWerkbankPraxis) {
            menue.setzeWerkbankPraxis(true);
            menue.setzeWerkbankAlleWerte(true);
        }
        if (o.testWerkbankUiAus) menue.setzeWerkbankUiAusgeblendet(true);
        if (o.testKillserienAuswahl >= 0) menue.setzeWerkbankKillserienAuswahl(o.testKillserienAuswahl);
        if (o.testWerkbankZufall) {
            Zufall zufall(o.testWerkbankZufallSaat);
            werkbankLoadout.bauVon(werkbankWaffe) = erzeugeZufallsBau(*werte, werkbankWaffe, sperre, zufall, true, 0.22f);
        }
    }
    // Das Fortschritt-Menü: Übersicht, Waffen (mit --test-werkbank-waffe eine bestimmte Waffe), Statistik.
    if (o.testBild == "fortschritt" || o.testBild == "fortschritt_waffen" || o.testBild == "statistik") {
        fortschrittOffen = true;
        menue.setzeFortschrittReiter(o.testBild == "fortschritt" ? 0 : (o.testBild == "fortschritt_waffen" ? 1 : 2));
        if (const std::optional<WaffenKlasse> k = waffeAusKennung(o.testWerkbankWaffe)) menue.setzeFortschrittWaffe(static_cast<int>(*k));
    }
    // Spieler-Profil: die Profil-Seite mit dem gewünschten Reiter.
    if (o.testBild == "profil" || o.testBild == "profil_banner" || o.testBild == "profil_skin" ||
        o.testBild == "profil_accessoires") {
        profilOffen = true;
        menue.oeffneProfil(o.testBild == "profil" ? 0 : (o.testBild == "profil_banner" ? 1 : (o.testBild == "profil_skin" ? 2 : 3)));
    }
    if (o.testBild == "sandkasten") {
        sandkastenMenueOffen = true;
        if (welt->spiel()) {
            welt->spiel()->springeZuWelle(3);
            welt->spiel()->setzeWellenPausiert(true);
            welt->spiel()->entferneAlleGegner();
            welt->spiel()->spawneGegnerImSandkasten(GegnerTyp::Soldat);
            welt->spiel()->spawneGegnerImSandkasten(GegnerTyp::Juggernaut);
            welt->spiel()->zustandVeraenderbar().wellen.seitWellenStart = 10.0f;
            welt->aktualisiereZustand();
            vorher = welt->zustand();
        }
    }
}

// --test-ablauf: fester Ablauf durch die Menüs ohne Eingaben (werkbank_test mit Bildern; sandkasten,
// schiessstand, sandkasten_beenden über Hauptmenü, Werkbank und Pause).
void TestAblauf::schritt() {
    if (ablaufTest && o.testAblauf == "werkbank_test") {
        // M5d, Schritt 16.3: Werkbank im Hauptmenü -> „Im Schießstand testen“ -> Werkbank-Taste -> wieder dieselbe
        // Stelle der Werkbank. Drei Bilder: vorher, im Schießstand, nachher (Bild 1 und 3 müssen gleich sein).
        static const double ZEITEN[] = {0.9, 1.8, 2.0, 3.3, 3.5, 4.8, 5.0};
        if (ablaufSchritt < 7 && laufzeit > ZEITEN[ablaufSchritt]) {
            switch (ablaufSchritt) {
            case 0: {
                werkbankLoadout = wirksamesLoadout(spielerLoadout, *werte, sperre);
                werkbankWaffe = werkbankLoadout.primaer;
                werkbankAnsicht = WerkbankAnsicht{};
                werkbankAnsicht.drehung = 0.55f;
                werkbankAnsicht.kippen = 0.12f;
                werkbankAnsicht.zoom = 1.25f;
                werkbankOffen = true;
                menue.setzeWerkbankSlot(static_cast<int>(Slot::Muendung));
                menue.setzeWerkbankReiter(0);
                menueKamera.springeZu(MenueAnsicht::Werkbank);
                protokoll.zeile("Ablauf: Werkbank im Hauptmenü geöffnet (Waffe %s, Slot muendung, gedreht)", waffenKennung(werkbankWaffe));
                break;
            }
            case 1: ablaufBild = "werkbank_test_1_vorher"; break;
            case 2: testSchiessstandKlick = true; break; // wie ein Klick auf „Im Schießstand testen“
            case 3:
                protokoll.zeile("Ablauf: im Schießstand (Szene %s, Test aktiv: %s, Loadout: %s)", szenenName.c_str(),
                                schiessstandTest.aktiv ? "ja" : "nein", alsText(spielerLoadout).c_str());
                ablaufBild = "werkbank_test_2_schiessstand";
                break;
            case 4: // wie die Werkbank-Taste (B) im Schießstand
                if (schiessstandTest.aktiv && *szene == Szene::Schiessstand && !imHauptmenue) {
                    schiessstandTest.zurueck = true;
                    szenenWechsel = 4;
                }
                break;
            case 5:
                protokoll.zeile("Ablauf: zurück (Werkbank offen: %s, im Hauptmenü: %s, Waffe %s, Slot %s, Reiter %d, Drehung %.3f, Kippen %.3f, Zoom %.3f)",
                                werkbankOffen ? "ja" : "nein", imHauptmenue ? "ja" : "nein", waffenKennung(werkbankWaffe),
                                slotKennung(static_cast<Slot>(menue.werkbankSlot())), menue.werkbankReiter(),
                                static_cast<double>(werkbankAnsicht.drehung), static_cast<double>(werkbankAnsicht.kippen),
                                static_cast<double>(werkbankAnsicht.zoom));
                ablaufBild = "werkbank_test_3_nachher";
                break;
            default: ende = true; break;
            }
            ++ablaufSchritt;
        }
    } else if (ablaufTest) {
        static const double ZEITEN[] = {0.6, 1.3, 1.8, 2.4, 3.0};
        if (ablaufSchritt < 5 && laufzeit > ZEITEN[ablaufSchritt]) {
            switch (ablaufSchritt) {
            case 0: // Hauptmenü -> Spielen -> Sandkasten bzw. Schießstand (wie ein Klick auf den Eintrag)
                protokoll.zeile("Ablauf: %s gewählt (Loadout vorher: %s)", o.testAblauf.c_str(), alsText(spielerLoadout).c_str());
                testHauptAktion = o.testAblauf == "schiessstand" ? MenueAktion::Schiessstand : MenueAktion::Sandkasten;
                break;
            case 1: // Werkbank öffnen und umbauen: andere Primärwaffe, Rauchgranate, ein Teil
                werkbankOffen = true;
                werkbankLoadout = loadoutAusText("primaer=scharfschuetze;taktisch=rauch;scharfschuetze:muendung=schalldaempfer");
                bereinige(werkbankLoadout, *werte);
                werkbankWaffe = werkbankLoadout.primaer;
                protokoll.zeile("Ablauf: Werkbank offen, umgebaut auf %s", alsText(werkbankLoadout).c_str());
                break;
            case 2: // Werkbank schließen: Der Umbau gilt
                werkbankSchliessen = true;
                break;
            case 3: // Pause -> Hauptmenü (wie Esc und ein Klick auf „Hauptmenü“); oder: mitten im Sandkasten beenden
                protokoll.zeile("Ablauf: %s (Loadout im Spiel: %s)",
                                o.testAblauf == "sandkasten_beenden" ? "Spiel im Sandkasten beenden" : "zurück ins Hauptmenü",
                                alsText(spielerLoadout).c_str());
                pauseOffen = true;
                testPauseAktion = o.testAblauf == "sandkasten_beenden" ? MenueAktion::Beenden : MenueAktion::Hauptmenue;
                break;
            default:
                protokoll.zeile("Ablauf: im Hauptmenü (Loadout jetzt: %s)", alsText(spielerLoadout).c_str());
                ende = true;
                break;
            }
            ++ablaufSchritt;
        }
    }
}

// Testschalter (M5d): Menü-Testbilder speichern (Hauptmenü, Pause, Kamerafahrt, Rückkehr, Werkbank …).
void MenueTestBilder::sichereBilder() {
    // Testschalter (M5d): Hauptmenü, Pause oder Rückfrage als Bild speichern, dann Ende.
    // Testschalter (M5d): acht Bilder der Kamerafahrt vom Hauptmenü zur Werkbank (sieben unterwegs, eins danach).
    // Testschalter (M5d, Schritt 15.3): 15-Sekunden-Rückkehr nach Auflösungs-/Fensterwechsel als Bildfolge.
    if (menueTest && o.testBild == "rueckkehr") {
        auto speichere = [&](int nr, const char* beschreibung) {
            rlDrawRenderBatchActive();
            if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
                Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                const std::string datei = ausgabe + TextFormat("/rueckkehr_%d.png", nr);
                protokoll.zeile("Bild der 15-s-Rückkehr %d (%s, Modus=%s, %dx%d, Rest=%.1fs): %s%s", nr, beschreibung,
                                fensterModusName(einstellungen.fensterModus), einstellungen.aufloesungBreite,
                                einstellungen.aufloesungHoehe, menue.bildBestaetigungRest(), datei.c_str(),
                                ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
                std::free(pixel);
            }
        };
        if (rueckkehrSchritt == 0 && laufzeit > 0.6) {
            const int altModus = einstellungen.fensterModus;
            const int altB = einstellungen.aufloesungBreite;
            const int altH = einstellungen.aufloesungHoehe;
            einstellungen.fensterModus = FENSTER_FENSTER;
            einstellungen.aufloesungBreite = 1920;
            einstellungen.aufloesungHoehe = 1080;
            wendeFensterAn();
            menue.starteBildBestaetigung(altModus, altB, altH);
            rueckkehrStartZeit = laufzeit;
            rueckkehrSchritt = 1;
        } else if (rueckkehrSchritt == 1 && laufzeit - rueckkehrStartZeit > 0.25) {
            speichere(0, "direkt nach Umstellen");
            rueckkehrSchritt = 2;
        } else if (rueckkehrSchritt == 2 && menue.bildBestaetigungAktiv() && menue.bildBestaetigungRest() <= 10.0) {
            speichere(1, "nach 5 s");
            rueckkehrSchritt = 3;
        } else if (rueckkehrSchritt == 3 && menue.bildBestaetigungAktiv() && menue.bildBestaetigungRest() <= 5.0) {
            speichere(2, "nach 10 s");
            rueckkehrSchritt = 4;
        } else if (rueckkehrSchritt == 4 && menue.bildBestaetigungAktiv() && menue.bildBestaetigungRest() <= 1.2) {
            speichere(3, "kurz vor Ablauf");
            rueckkehrSchritt = 5;
        } else if (rueckkehrSchritt == 5 && !menue.bildBestaetigungAktiv()) {
            speichere(4, "automatisch zurückgesetzt");
            ende = true;
        }
    } else if (menueTest && o.testBild == "fahrt") {
        auto speichere = [&]() {
            rlDrawRenderBatchActive();
            if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
                Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                const std::string datei = ausgabe + TextFormat("/fahrt_%d.png", fahrtBild);
                protokoll.zeile("Bild der Kamerafahrt %d (Anteil %.2f%s): %s%s", fahrtBild, menueKamera.anteil(),
                                werkbankOffen ? ", Werkbank offen" : "", datei.c_str(),
                                ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
                std::free(pixel);
            }
            ++fahrtBild;
        };
        if (fahrtBild == 0 && laufzeit > 1.0) {
            speichere(); // Hauptmenü, bevor die Fahrt beginnt
            testHauptAktion = MenueAktion::Werkbank; // im nächsten Bild: wie ein Klick auf „Werkbank“
        } else if (fahrtBild >= 1 && fahrtBild <= 6 && werkbankNachFahrt >= 0 &&
                   menueKamera.ziel() == MenueAnsicht::Werkbank &&
                   menueKamera.anteil() >= 0.16f * static_cast<float>(fahrtBild)) {
            speichere();
        } else if (fahrtBild >= 1 && fahrtBild <= 6 && werkbankOffen) {
            fahrtBild = 6; // die Fahrt war schneller als die Bilder: Rest überspringen
            speichere();
        } else if (fahrtBild == 7 && werkbankOffen) {
            if (fahrtOffenSeit < 0) fahrtOffenSeit = bilder;
            if (bilder - fahrtOffenSeit > 40 && werkbankUiAlpha >= 0.99f) { // die Werkbank mit ihren Tafeln
                speichere();
                ende = true;
            }
        }
    } else if (menueTest && !testBildGespeichert && laufzeit > o.testBildNach && !testKoopRunde) {
        testBildGespeichert = true;
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
            Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string datei = ausgabe + "/" + o.testBild + ".png";
            protokoll.zeile("Bild vom Menü (%s): %s%s", o.testBild.c_str(), datei.c_str(),
                            ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
            std::free(pixel);
        }
        if (o.testBild == "alt_tab") {
            protokoll.zeile("Alt-Tab-Probe: Pause %s, Takt beim Bild %llu", pauseOffen ? "offen" : "NICHT offen",
                            static_cast<unsigned long long>(welt->zustand().takt));
        }
        if (menueSzene) {
            const MenueSzeneZahlen mz = letzteMenueSzeneZahlen();
            protokoll.zeile("Menü-Szene: Primärwaffe %d Teile, Pistole %d, Granaten %d, Platten %d, Lobby-Figuren %d, "
                            "Gelände vor dem Tor %d (Loadout: %s)",
                            mz.primaer, mz.pistole, mz.granaten, mz.platten, mz.figuren, mz.gelaende,
                            alsText(spielerLoadout).c_str());
        }
        if (o.testBild == "koop" || o.testBild == "lobby") {
            const ServerStatus ks = menue.koopServerStatus();
            protokoll.zeile("Koop-Reiter: Server %s:%d %s, Ping %d ms, %d/%d Spieler, Angaben vom Server: %s",
                            einstellungen.koopServer.c_str(), einstellungen.koopPort,
                            ks.lage == ServerStatus::Lage::Erreichbar
                                ? "erreichbar"
                                : (ks.lage == ServerStatus::Lage::NichtErreichbar ? "nicht erreichbar" : "wird abgefragt"),
                            ks.pingMs, ks.spieler, ks.maxSpieler, ks.angaben ? "ja" : "nein");
            for (std::size_t f = 0; f < einstellungen.koopFavoriten.size(); ++f) {
                const KoopFavorit& fav = einstellungen.koopFavoriten[f];
                protokoll.zeile("Koop-Favorit %d: [%s] [%s] [%d]", static_cast<int>(f) + 1, fav.name.c_str(), fav.adresse.c_str(), fav.port);
            }
            sichereEinstellungen(); // nur mit --einstellungen: prüft, dass Favoriten Speichern und Laden überstehen
            if (lobbyPhase) {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    const LobbySpielerInfo& info = koop.lobby().spieler[static_cast<std::size_t>(p)];
                    if (info.belegt) protokoll.zeile("Lobby Platz %d: %s, %s", p + 1, info.name.c_str(), info.loadoutText.c_str());
                }
            }
        }
        ende = true;
    }

    // Testschalter: das Fenster mit der Werkbank als Bild speichern (so sieht es der Spieler).
    if (o.testWerkbank && werkbankOffen && !werkbankBildGespeichert && laufzeit > 1.0) {
        werkbankBildGespeichert = true;
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
            Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string datei = ausgabe + "/werkbank.png";
            protokoll.zeile("Bild von der Werkbank: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
            std::free(pixel);
        }
    }

    // Testschalter: das Fenster mit der Auswertung als Bild speichern (M4b).
    if (o.testAuswertung && auswertungOffen && !auswertungBildGespeichert && laufzeit > 1.0) {
        auswertungBildGespeichert = true;
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
            Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string datei = ausgabe + "/auswertung.png";
            protokoll.zeile("Bild von der Auswertung: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
            std::free(pixel);
        }
    }

    // Testschalter: das Fenster mit Menü als Bild speichern (so sieht es der Spieler).
    if (o.testMenue && !menueBildGespeichert && laufzeit > 1.0) {
        menueBildGespeichert = true;
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
            Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string datei = ausgabe + "/menue.png";
            protokoll.zeile("Bild vom Menü: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
            std::free(pixel);
        }
    }
    if (o.testKlangprobe && !klangprobeBildGespeichert && laufzeit > 0.6) {
        klangprobeBildGespeichert = true;
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
            Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string datei = ausgabe + "/klangprobe.png";
            protokoll.zeile("Bild der Klangprobe: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
            std::free(pixel);
        }
        ende = true;
    }
}

// Screenshot bei --screenshot-takt: was im Bild ist (Effekte, Licht, Gegner, Ton) ins Protokoll.
void ScreenshotBericht::schreibe() {
    protokoll.zeile("Effekte im Bild: %d Quader (%d Einschusslöcher, %d Teilchen, %d Hülsen, %d Magazine vorhanden)",
                    effektQuaderImBild, effekte.loecher(), effekte.teilchen(), effekte.huelsen(), effekte.magazine());
    // M5a, Schritt 5: weiche Teilchen (Feuer, Rauch, Brandflecken, Rauchwolken) im Bild.
    protokoll.zeile("Weiche Teilchen im Bild: %d (davon %d aus Effekten; %d Schwaden, %d Brandflecken vorhanden; Tiefe kopiert: %s)",
                    zeichner.letzteWeiche(), effektWeicheImBild, effekte.schwaden(), effekte.brandflecken(),
                    zeichner.weichOk() ? "ja" : "NEIN");
    protokoll.zeile("Lichtblitze im Bild: %d", zeichner.letzteLichter());
    protokoll.zeile("Kamera-Wackeln im Bild: Gier %.2f Grad, Neigung %.2f Grad, Rolle %.2f Grad",
                    letztesWackeln[0] * 180.0f / PI, letztesWackeln[1] * 180.0f / PI, letztesWackeln[2] * 180.0f / PI);
    protokoll.zeile("Ruck im Bild: Rolle %.2f Grad, Sichtfeld %+.1f %%", letztesWackeln[3] * 180.0f / PI,
                    100.0f * letztesWackeln[4]);
    // M5a: liegende Körper (für die Prüfung von Liegezeit und Ausblenden).
    int liegend = 0, ausblendend = 0;
    for (const SoldatZustand& s : welt->zustand().spiel.soldaten) {
        if (!s.leiche) continue;
        ++liegend;
        ausblendend += leichenAusblendung(s.leichenAlter) > 0.0f ? 1 : 0;
    }
    for (const LiegenderKoerper& k : welt->zustand().spiel.koerper) {
        ++liegend;
        ausblendend += leichenAusblendung(k.alter) > 0.0f ? 1 : 0;
    }
    protokoll.zeile("Liegende Körper: %d (davon %d am Ausblenden)", liegend, ausblendend);
    // M5a, Schritt 6: Herzschlag und gedämpfter Ton bei wenig Gesundheit (wie der Takt es entscheidet).
    {
        const SpielerZustand& sp = welt->zustand().spiel.spieler;
        const WenigGesundheit wg = wenigGesundheit(sp);
        const std::string herz = wg.schlaegeProMinute > 0.0f
                                     ? std::to_string(static_cast<int>(std::lround(wg.schlaegeProMinute))) + " Schläge pro Minute"
                                     : std::string("aus");
        protokoll.zeile("Wenig Gesundheit: Gesundheit %.0f, Dämpfung %.2f, Herzschlag %s", sp.gesundheit, wg.daempfung,
                        herz.c_str());
    }
    // M5a, Schritt 6: was die Anzeige gerade zeigt.
    {
        const AnzeigeZustand& az = welt->zustand().spiel.anzeige;
        int serien = 0, medaillen = 0;
        for (const Auszeichnung& m : az.auszeichnungen) (m.serie ? serien : medaillen) += 1;
        protokoll.zeile("Anzeige: Kill-Feed %d Zeilen, %d Serien und %d Medaillen eingeblendet, XP-Kette %d",
                        static_cast<int>(az.killFeed.size()), serien, medaillen, effekte.xpKette());
    }
    // M5a, Schritt 5: Welche Gegner verdeckt der Rauch laut Spielkern? (Zum Vergleich mit dem Bild.)
    if (!welt->zustand().spiel.rauch.empty()) {
        std::string sicht;
        const auto& soldaten = welt->zustand().spiel.soldaten;
        for (std::size_t i = 0; i < soldaten.size(); ++i) {
            if (!soldaten[i].lebt) continue;
            const Vec3 brust = soldaten[i].figur.pos + Vec3{0.0f, 1.3f, 0.0f};
            sicht += TextFormat("%s%d: %s", sicht.empty() ? "" : ", ", static_cast<int>(i),
                                welt->spiel()->sichtbarVomSpieler(brust) ? "frei" : "verdeckt");
        }
        protokoll.zeile("Sicht auf Gegner (Spielkern): %s", sicht.empty() ? "keine Gegner" : sicht.c_str());
    }
}

// Waffen-Prüfbank (--test-waffe-pruefbank): sieben Ansichten der Waffe nacheinander speichern.
void WaffenPruefbank::sichereAnsicht() {
    static constexpr const char* PRUEFBANK_NAMEN[7] = {
        "ansicht_links.png", "ansicht_leer.png",  "ansicht_rechts.png", "ansicht_oben.png",
        "ansicht_unten.png", "ansicht_vorne.png", "ansicht_schraeg.png",
    };
    if (pruefbankSchritt >= 0 && pruefbankSchritt < 7) {
        const std::string datei = ausgabe + "/" + PRUEFBANK_NAMEN[pruefbankSchritt];
        protokoll.zeile("Pruefbank-Ansicht %d/7: %s%s", pruefbankSchritt + 1, datei.c_str(),
                        speichereBild(zeichner, datei) ? "" : "  (FEHLER)");
        ++pruefbankSchritt;
    }
    if (pruefbankSchritt >= 7) {
        // Geometrie-Prüfung (aktueller Bau + Komplettprüfung) & Kalibrierdaten für das 1-cm-Raster als JSON schreiben.
        WaffenHaltung haltung;
        haltung.haende = false;
        WaffenModell aktModell;
        if (werkbankSonderwaffe != Sonderwaffe::Keine) {
            baueSonderwaffe(werkbankSonderwaffe, haltung, aktModell);
        } else {
            baueWaffenModell(teileVon(*werte, werkbankLoadout.bauVon(werkbankWaffe), werkbankWaffe), haltung,
                             aktModell, werkbankWaffe);
        }
        const GeometrieBefund aktGeo = pruefeWaffenModell(aktModell);
        const WaffenKomplettBefund komplett = werkbankSonderwaffe != Sonderwaffe::Keine
                                                  ? pruefeSonderwaffeKomplett(werkbankSonderwaffe)
                                                  : pruefeWaffeKomplett(*werte, werkbankWaffe);

        const int bPx = zeichner.breite();
        const int hPx = zeichner.hoehe();
        const float bildHoeheCm = pruefbankMetaLinks.bildHoeheMeter * 100.0f;
        const float pxProCm = bildHoeheCm > 1.0e-5f ? static_cast<float>(hPx) / bildHoeheCm : 1.0f;
        const float ursprungX = 0.5f * static_cast<float>(bPx) - (pruefbankMetaLinks.mitte.z * 100.0f) * pxProCm;
        const float ursprungY = 0.5f * static_cast<float>(hPx) + (pruefbankMetaLinks.mitte.y * 100.0f) * pxProCm;
        const Vec3 dim = pruefbankMetaLinks.aabbMax - pruefbankMetaLinks.aabbMin;

        const std::string metaDatei = ausgabe + "/pruefbank_meta.json";
        if (std::FILE* f = std::fopen(metaDatei.c_str(), "wb")) {
            std::fprintf(
                f,
                "{\n"
                "  \"kennung\": \"%s\",\n"
                "  \"breite\": %d,\n"
                "  \"hoehe\": %d,\n"
                "  \"teile_anzahl\": %d,\n"
                "  \"aabb_min_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"aabb_max_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"groesse_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"mitte_cm\": [%.3f, %.3f, %.3f],\n"
                "  \"bild_hoehe_cm\": %.4f,\n"
                "  \"pixel_pro_cm\": %.4f,\n"
                "  \"ursprung_px\": [%.3f, %.3f],\n"
                "  \"geometrie_aktuell\": {\n"
                "    \"sauber\": %s,\n"
                "    \"inseln\": %zu,\n"
                "    \"z_fights_kritisch\": %zu,\n"
                "    \"z_fights_gleich\": %zu,\n"
                "    \"ungueltige_matrizen\": %d\n"
                "  },\n"
                "  \"geometrie_komplett\": {\n"
                "    \"sauber\": %s,\n"
                "    \"gepruefte_attachments\": %d,\n"
                "    \"attachment_fehler\": %zu,\n"
                "    \"gepruefte_haltungen\": %d,\n"
                "    \"haltungs_fehler\": %zu,\n"
                "    \"z_fights_kritisch\": %d,\n"
                "    \"z_fights_gleich\": %d\n"
                "  }\n"
                "}\n",
                werkbankSonderwaffe != Sonderwaffe::Keine ? sonderwaffeKennung(werkbankSonderwaffe)
                                                          : waffenKennung(werkbankWaffe),
                bPx, hPx, pruefbankMetaLinks.teileAnzahl,
                pruefbankMetaLinks.aabbMin.x * 100.0f, pruefbankMetaLinks.aabbMin.y * 100.0f,
                pruefbankMetaLinks.aabbMin.z * 100.0f, pruefbankMetaLinks.aabbMax.x * 100.0f,
                pruefbankMetaLinks.aabbMax.y * 100.0f, pruefbankMetaLinks.aabbMax.z * 100.0f,
                dim.x * 100.0f, dim.y * 100.0f, dim.z * 100.0f,
                pruefbankMetaLinks.mitte.x * 100.0f, pruefbankMetaLinks.mitte.y * 100.0f,
                pruefbankMetaLinks.mitte.z * 100.0f, bildHoeheCm, pxProCm, ursprungX, ursprungY,
                aktGeo.sauber() ? "true" : "false", aktGeo.inseln.size(), aktGeo.zFightsKritisch.size(),
                aktGeo.zFightsGleich.size(), aktGeo.ungueltigeMatrizen,
                komplett.sauber() ? "true" : "false", komplett.gepruefteAttachments, komplett.attachmentFehler.size(),
                komplett.gepruefteHaltungen, komplett.haltungsFehler.size(), komplett.gesamtZFightsKritisch,
                komplett.gesamtZFightsGleich);
            std::fclose(f);
            protokoll.zeile("Pruefbank-Metadaten geschrieben: %s", metaDatei.c_str());
        }
        ende = true;
    }
}

} // namespace milly::haupt_intern
