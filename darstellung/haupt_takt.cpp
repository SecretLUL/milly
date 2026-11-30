// Hauptprogramm der Darstellung: die fälligen Takte eines Bildes rechnen (Refactoring Phase 6d, aus spiele()
// verschoben) – Eingabe je Takt, Spielkern-Schritt (solo, Koop, VEX-Test), Ereignis-Klänge, Countdown,
// Herzschlag, Effekte, HUD-Merker und Fortschritt.
#include "darstellung/haupt_intern.h"

#include "darstellung/effekte.h"
#include "darstellung/einstellungen.h"
#include "darstellung/koop_client.h"
#include "darstellung/optionen.h"
#include "darstellung/tasten.h"
#include "darstellung/text.h"
#include "kern/bot.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/werte.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace milly::haupt_intern {

// Spielkern: die fälligen Takte dieses Bildes rechnen (bricht nach dem Screenshot-Takt ab).
void TaktSchleife::rechne() {
    for (int i = 0; i < faellig && !ende; ++i) {
        const std::uint64_t takt = welt->zustand().takt;
        Eingabe eingabe;
        if (abspiel) {
            eingabe = abspiel->fuerTakt(static_cast<std::size_t>(takt));
            // Wurde beim Aufnehmen in der Werkbank umgebaut, gilt der neue Bau ab demselben Takt.
            for (const BauWechsel& wechsel : abspiel->bauWechsel) {
                if (wechsel.takt == takt) welt->setzeLoadout(loadoutAusText(wechsel.bau));
            }
        } else {
            const bool steuerbar = live && !overlayOffen();
            bool nutzeClickWinkel = false;
            if (steuerbar) {
                eingabe.tasten = gehalteneTasten(einstellungen, *szene == Szene::Probe, umschalt) | tastenGemerkt;
                if (clickWinkelGemerkt && (tastenGemerkt & TASTE_FEUERN)) {
                    nutzeClickWinkel = true;
                    clickWinkelGemerkt = false;
                }
                tastenGemerkt = 0;
            } else if (!live) {
                eingabe.tasten = o.testTasten | spielBitsFuerCode(einstellungen.tasten, o.testGedruecktCode);
                if (testKoopRunde && o.testTastenDanach != 0 && testKoopImSpielSeit >= 0.0 &&
                    laufzeit > testKoopImSpielSeit + 0.8) {
                    eingabe.tasten |= o.testTastenDanach;
                }
            }
            eingabe.gier = nutzeClickWinkel ? clickGier : liveGier;
            eingabe.neigung = nutzeClickWinkel ? clickNeigung : liveNeigung;
        }
        if (o.aufnehmen && !koopImSpiel) mitschnitt.takte.push_back(eingabe);

        vorher = welt->zustand();
        if (koopImSpiel) {
            int zuschauerZielPlatz = -1;
            if (welt->zustand().spiel.spieler.ausgeblutet) {
                std::vector<const MitspielerZustand*> lebende;
                for (const MitspielerZustand& ms : welt->zustand().spiel.mitspieler) {
                    if (ms.aktiv && !ms.tot && !ms.ausgeblutet) lebende.push_back(&ms);
                }
                if (!lebende.empty()) {
                    const int n = static_cast<int>(lebende.size());
                    const int idx = ((zuschauerIndex % n) + n) % n;
                    zuschauerZielPlatz = lebende[static_cast<std::size_t>(idx)]->platz;
                }
            }
            koop.setzeZuschauerPlatz(zuschauerZielPlatz);
            koop.schrittImSpiel(*welt, eingabe);
        } else if (testVexLauf.aktiv && welt->spiel() && !testVexLauf.effekt.empty()) {
            Spiel& spVex = *welt->spiel();
            spVex.schritt(eingabe);
            SpielZustand& szVex = spVex.zustandVeraenderbar();
            const std::uint64_t tVex = welt->zustand().takt + 1;
            const Vec3 vOrt = testVexLauf.vexOrt;
            const Vec3 sOrt = testVexLauf.spielerOrt;
            const Vec3 vVorn = testVexLauf.vorn;
            const Vec3 vRechts = testVexLauf.rechts;
            const std::string& eff = testVexLauf.effekt;
            std::vector<Ereignis> evListe = spVex.ereignisse();
            auto fuegeVexEv = [&](EreignisArt art, Vec3 ort, int wert = 0, Vec3 richtung = {}) {
                Ereignis ev;
                ev.art = art;
                ev.ort = ort;
                ev.staerke = 1.0f;
                ev.wert = wert;
                ev.richtung = richtung;
                ev.spieler = -1;
                evListe.push_back(ev);
            };
            SoldatZustand* vxSoldat =
                (testVexLauf.vexIdx >= 0 && static_cast<std::size_t>(testVexLauf.vexIdx) < szVex.soldaten.size())
                    ? &szVex.soldaten[static_cast<std::size_t>(testVexLauf.vexIdx)]
                    : nullptr;
            const float skala =
                vxSoldat ? std::max(1.0f, vxSoldat->figur.fuelle) : gegnerFuelle(GegnerTyp::KommandantVex);
            const float schildBasisMax = std::max(szVex.vex.schildMax, spVex.werte().kommandantVex.schildMax);
            szVex.anzeige.blendung = 0.0f;

            if (eff == "landung") {
                szVex.vex.landungAktiv = true;
                if (vxSoldat) {
                    const float hoehe = std::max(0.5f, 2.2f - 0.30f * static_cast<float>(tVex));
                    vxSoldat->figur.pos = vOrt + Vec3{0.0f, hoehe, 0.0f};
                }
                if (tVex == 1) fuegeVexEv(EreignisArt::VexAnkuendigung, vOrt);
                if (tVex == 2) fuegeVexEv(EreignisArt::VexLandung, vOrt);
            } else if (eff == "laser") {
                szVex.vex.warnLaserAktiv = true;
                szVex.vex.warnLaserVon = vOrt + Vec3{0.0f, 1.50f * skala, 0.0f};
                szVex.vex.warnLaserNach = sOrt + Vec3{0.0f, 1.32f, 0.0f} + vRechts * 0.55f;
                if (tVex == 2) {
                    fuegeVexEv(EreignisArt::VexLaserWarnung, szVex.vex.warnLaserVon, 0,
                               normiert(szVex.vex.warnLaserNach - szVex.vex.warnLaserVon));
                }
            } else if (eff == "moerser") {
                if (szVex.moerserZiele.size() < 3) {
                    szVex.moerserZiele.clear();
                    const Vec3 ziele[3] = {
                        sOrt + vVorn * 7.8f,
                        sOrt + vVorn * 10.6f - vRechts * 4.0f,
                        sOrt + vVorn * 10.6f + vRechts * 4.0f,
                    };
                    for (int k = 0; k < 3; ++k) {
                        MoerserZiel mz;
                        mz.ort = {ziele[k].x, 0.0f, ziele[k].z};
                        mz.rest = 1.4f + 0.15f * static_cast<float>(k);
                        mz.dauer = 1.8f;
                        mz.radius = 3.2f;
                        mz.besitzer = -1;
                        szVex.moerserZiele.push_back(mz);
                    }
                }
                if (tVex == 2) fuegeVexEv(EreignisArt::MoerserAnflug, sOrt + vVorn * 7.8f);
            } else if (eff == "raketen") {
                szVex.vex.modulMaske |= 0x01u;
                szVex.vex.raketenLaserAktiv = true;
                szVex.vex.raketenZiele[0] = sOrt + vVorn * 7.5f + Vec3{0.0f, 0.25f, 0.0f};
                szVex.vex.raketenZiele[1] = sOrt + vVorn * 8.6f - vRechts * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                szVex.vex.raketenZiele[2] = sOrt + vVorn * 8.6f + vRechts * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                const Vec3 raketenStart = vOrt + Vec3{0.0f, 1.98f * skala, 0.0f};
                if (tVex == 2) fuegeVexEv(EreignisArt::VexRaketenFaecher, raketenStart);
                if (tVex == 5) {
                    for (int r = 0; r < 3; ++r) {
                        const Vec3 dir = normiert(szVex.vex.raketenZiele[static_cast<std::size_t>(r)] - raketenStart);
                        Granate gr;
                        gr.art = GRANATE_RAKETE;
                        gr.ort = raketenStart + dir * (1.2f + 0.45f * static_cast<float>(r));
                        gr.tempo = dir * 24.0f;
                        gr.vomGegner = true;
                        gr.besitzer = -1;
                        gr.schaden = 40.0f;
                        gr.radius = 4.5f;
                        gr.schwerkraft = 0.01f;
                        szVex.granaten.push_back(gr);
                    }
                }
            } else if (eff == "stromausfall") {
                szVex.wellen.bossStromausfallRest = 14.5f;
                if (tVex == 2) fuegeVexEv(EreignisArt::VexStromausfallHack, vOrt);
            } else if (eff == "schild") {
                szVex.vex.modulMaske |= 0x06u;
                szVex.vex.schildAktiv = true;
                szVex.vex.schildMax = schildBasisMax;
                szVex.vex.schild = schildBasisMax;
                if (tVex == 2) fuegeVexEv(EreignisArt::VexSchildUeberladung, vOrt);
            } else if (eff == "napalm") {
                szVex.vex.napalmAktiv = true;
                szVex.vex.napalmStart = vOrt - vVorn * 2.2f;
                szVex.vex.napalmEnde = sOrt + vVorn * 4.0f;
                szVex.vex.napalmRest = 5.5f;
            } else if (eff == "sprung") {
                szVex.vex.sprungAktiv = true;
                if (vxSoldat) vxSoldat->figur.pos = vOrt + Vec3{0.0f, 1.6f, 0.0f};
                if (tVex == 2) fuegeVexEv(EreignisArt::VexExoSprung, vOrt);
            } else if (eff == "leibwaechter") {
                szVex.vex.fackelAktiv = true;
                szVex.vex.fackelOrt = vOrt - vRechts * (1.7f * skala);
                if (tVex == 2) {
                    fuegeVexEv(EreignisArt::VexFackel, szVex.vex.fackelOrt);
                    fuegeVexEv(EreignisArt::VexLeibwaechterRuf, vOrt + vRechts * 4.2f,
                               static_cast<int>(GegnerTyp::Pyromane));
                }
            } else if (eff == "buff") {
                szVex.spieler.vexBuffArt = VexBuffArt::Schaden;
                szVex.spieler.vexBuffWellen = 2;
                if (tVex == 2) fuegeVexEv(EreignisArt::VexBesiegt, vOrt, static_cast<int>(VexBuffArt::Schaden));
            } else if (eff == "alle") {
                szVex.vex.modulMaske = 0x07u;
                szVex.vex.ueberhitzt = true;
                szVex.vex.schildAktiv = true;
                szVex.vex.schildMax = schildBasisMax;
                szVex.vex.schild = schildBasisMax * 0.85f;
                szVex.vex.warnLaserAktiv = true;
                szVex.vex.warnLaserVon = vOrt + Vec3{0.0f, 1.50f * skala, 0.0f};
                szVex.vex.warnLaserNach = sOrt + Vec3{0.0f, 1.32f, 0.0f} + vRechts * 0.55f;
                szVex.vex.raketenLaserAktiv = true;
                szVex.vex.raketenZiele[0] = sOrt + vVorn * 7.8f + Vec3{0.0f, 0.25f, 0.0f};
                szVex.vex.raketenZiele[1] = sOrt + vVorn * 8.8f - vRechts * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                szVex.vex.raketenZiele[2] = sOrt + vVorn * 8.8f + vRechts * 3.8f + Vec3{0.0f, 0.25f, 0.0f};
                szVex.vex.fackelAktiv = true;
                szVex.vex.fackelOrt = vOrt - vRechts * (1.7f * skala);
                szVex.vex.napalmAktiv = true;
                szVex.vex.napalmStart = vOrt - vVorn * 2.2f;
                szVex.vex.napalmEnde = sOrt + vVorn * 4.0f;
                szVex.vex.napalmRest = 5.5f;
                szVex.spieler.vexBuffArt = VexBuffArt::Schaden;
                szVex.spieler.vexBuffWellen = 2;
                if (szVex.moerserZiele.empty()) {
                    MoerserZiel mz;
                    mz.ort = {sOrt.x + vVorn.x * 9.5f - vRechts.x * 4.2f, 0.0f,
                              sOrt.z + vVorn.z * 9.5f - vRechts.z * 4.2f};
                    mz.rest = 1.4f;
                    mz.dauer = 1.8f;
                    mz.radius = 3.2f;
                    mz.besitzer = -1;
                    szVex.moerserZiele.push_back(mz);
                }
                switch (tVex) {
                case 1: fuegeVexEv(EreignisArt::VexAnkuendigung, vOrt); break;
                case 2: fuegeVexEv(EreignisArt::VexLandung, vOrt); break;
                case 3: fuegeVexEv(EreignisArt::VexPhaseWechsel, vOrt, 2); break;
                case 4: fuegeVexEv(EreignisArt::VexPhaseWechsel, vOrt, 3); break;
                case 5:
                    fuegeVexEv(EreignisArt::VexLaserWarnung, szVex.vex.warnLaserVon, 0,
                               normiert(szVex.vex.warnLaserNach - szVex.vex.warnLaserVon));
                    break;
                case 6:
                    fuegeVexEv(EreignisArt::VexFackel, szVex.vex.fackelOrt);
                    fuegeVexEv(EreignisArt::VexLeibwaechterRuf, vOrt + vRechts * 4.2f,
                               static_cast<int>(GegnerTyp::Pyromane));
                    break;
                case 7: fuegeVexEv(EreignisArt::VexRaketenFaecher, vOrt + Vec3{0.0f, 1.98f * skala, 0.0f}); break;
                case 8:
                    szVex.wellen.bossStromausfallRest = 14.5f;
                    fuegeVexEv(EreignisArt::VexStromausfallHack, vOrt);
                    break;
                case 9: fuegeVexEv(EreignisArt::VexSchildUeberladung, vOrt); break;
                case 10: fuegeVexEv(EreignisArt::VexSchildBruch, vOrt); break;
                case 11: fuegeVexEv(EreignisArt::VexModulZerstoert, vOrt, TEIL_VEX_PANZERUNG); break;
                case 12: fuegeVexEv(EreignisArt::VexExoSprung, vOrt); break;
                case 13: fuegeVexEv(EreignisArt::VexBesiegt, vOrt, static_cast<int>(VexBuffArt::Schaden)); break;
                default: break;
                }
            }
            welt->schrittKoopClientAbschluss(std::move(evListe));
        } else {
            welt->schritt(eingabe);
        }
        const SpielZustand& szJetzt = welt->zustand().spiel;
        const bool hatZuschauerTon = istSpiel && szJetzt.spieler.ausgeblutet && szJetzt.zuschauer.aktiv;
        const Vec3 hoererTakt =
            istSpiel ? (hatZuschauerTon
                            ? (szJetzt.zuschauer.spieler.ort + Vec3{0.0f, szJetzt.zuschauer.spieler.augenhoehe, 0.0f})
                            : (szJetzt.spieler.ort + Vec3{0.0f, szJetzt.spieler.augenhoehe, 0.0f}))
                     : welt->zustand().spieler.pos;
        bool allePlattenGebrochen = false;
        if (istSpiel) {
            const SpielerZustand& spVorher = vorher.spiel.spieler;
            const SpielerZustand& spJetzt = welt->zustand().spiel.spieler;
            // Alle Platten zerbrochen: Panzerung fällt während aktivem Spiel von > 0 auf <= 0
            // (funktioniert identisch in Solo, Sandkasten und Koop ohne Netz-Protokolländerung;
            // kein Fehltrigger bei Spawn, Menü, Tod mit 0 Panzerung oder Koop-Zuschauer-Einstieg).
            allePlattenGebrochen = spVorher.panzerungMax > 0.01f && spJetzt.panzerungMax > 0.01f &&
                                   std::fabs(spJetzt.panzerungMax - spVorher.panzerungMax) < 0.01f &&
                                   !spVorher.tot && !spVorher.amBodenLiegt && !spVorher.ausgeblutet &&
                                   !spJetzt.ausgeblutet &&
                                   spVorher.panzerung > 0.01f && spJetzt.panzerung <= 0.01f;
        }
        const int audioPlatz =
            koopImSpiel ? ((hatZuschauerTon && zuschauerFirstPerson) ? szJetzt.zuschauer.platz : koop.eigenerPlatz()) : -1;
        if (tonAn) spieleEreignisse(ton, *welt, hoererTakt, abwechslung, tonTakt, audioPlatz, allePlattenGebrochen);
        // Taktischer Wellen-Countdown-Ton für die letzten 5 Sekunden (5, 4 ruhig; 3, 2, 1 schärfer & steigend).
        // Funktioniert identisch in Solo, Sandkasten und Koop; schweigt bei Pause, Menü, Sandkasten-Stopp und Wellensprung.
        if (istSpiel) {
            const WellenZustand& wzVorher = vorher.spiel.wellen;
            const WellenZustand& wzJetzt = welt->zustand().spiel.wellen;
            const bool inCountdownPhase =
                wzJetzt.phase == WellenPhase::Vorbereitung || wzJetzt.phase == WellenPhase::Pause;
            if (!inCountdownPhase || wzJetzt.rest <= 0.0f || wzJetzt.rest > 5.0f ||
                wzJetzt.welle != tonTakt.letzterCountdownWelle) {
                tonTakt.letzterCountdownSek = 0;
                tonTakt.letzterCountdownWelle = wzJetzt.welle;
            }
            if (inCountdownPhase && !wzJetzt.pausiert && !welt->zustand().spiel.spieler.tot &&
                wzJetzt.rest > 0.0f && wzJetzt.rest <= 5.0f) {
                const float diff = wzVorher.rest - wzJetzt.rest;
                const bool zaehltRunter = wzVorher.phase == wzJetzt.phase && wzVorher.welle == wzJetzt.welle &&
                                          !wzVorher.pausiert && diff > 1.0e-5f && diff < 0.75f;
                const int sekJetzt = static_cast<int>(std::ceil(wzJetzt.rest));
                if (zaehltRunter && sekJetzt >= 1 && sekJetzt <= 5 &&
                    (tonTakt.letzterCountdownSek == 0 || sekJetzt < tonTakt.letzterCountdownSek)) {
                    tonTakt.letzterCountdownSek = sekJetzt;
                    if (tonAn) {
                        if (sekJetzt <= 3) {
                            const float pitch = sekJetzt == 3 ? 1.00f : (sekJetzt == 2 ? 1.0595f : 1.1225f);
                            const float laut = sekJetzt == 3 ? 0.86f : (sekJetzt == 2 ? 0.93f : 1.00f);
                            ton.spiele(Klang::WellenCountdownDringend, nullptr, laut, pitch);
                        } else {
                            const float pitch = sekJetzt == 5 ? 1.00f : 1.03f;
                            const float laut = sekJetzt == 5 ? 0.74f : 0.82f;
                            ton.spiele(Klang::WellenCountdown, nullptr, laut, pitch);
                        }
                    }
                }
            }
        }
        // M5a, Schritt 6: Herzschlag bei wenig Gesundheit (der Takt bestimmt, wann er schlägt).
        if (istSpiel && welt->spiel()) {
            SpielerZustand gesunderDummy;
            gesunderDummy.gesundheit = 100.0f;
            gesunderDummy.gesundheitMax = 100.0f;
            const SpielZustand& szHerz = welt->zustand().spiel;
            const SpielerZustand& herzSp =
                szHerz.spieler.ausgeblutet ? (szHerz.zuschauer.aktiv ? szHerz.zuschauer.spieler : gesunderDummy)
                                           : szHerz.spieler;
            const WenigGesundheit wg = wenigGesundheit(herzSp);
            if (wg.schlaegeProMinute > 0.0f) {
                herzRest -= static_cast<float>(TAKT_DAUER);
                if (herzRest <= 0.0f) {
                    if (tonAn) {
                        ton.spiele(Klang::Herzschlag, nullptr, 0.55f + 0.45f * wg.daempfung);
                        ++herzSchlaege;
                    }
                    herzRest += 60.0f / wg.schlaegeProMinute;
                }
            } else {
                herzRest = 0.0f; // beim nächsten Mal schlägt es sofort
            }
            if (istSpiel && !werkbankOffen && !szHerz.spieler.tot && !szHerz.spieler.ausgeblutet &&
                szHerz.spieler.empRest > 0.12f) {
                empKnisternRest -= static_cast<float>(TAKT_DAUER);
                if (empKnisternRest <= 0.0f) {
                    if (tonAn) ton.spiele(Klang::EmpKnistern, nullptr, 0.42f, abwechslung.tonhoehe(0.08f));
                    empKnisternRest = 0.52f;
                }
            } else {
                empKnisternRest = 0.0f;
            }
        }
        // Effekte entstehen nach jedem Takt aus dessen Ereignissen, auch ohne Ton und ohne Bild:
        // So sieht ein Bild zum selben Takt immer gleich aus (Echtzeit wie Schnelldurchlauf).
        effekte.verarbeite(*welt, einstellungen, seitenverhaeltnis, koopImSpiel ? koop.eigenerPlatz() : -1);
        if (istSpiel) {
            const double taktZeit = static_cast<double>(welt->zustand().takt) * TAKT_DAUER;
            if (taktZeit < tonTakt.vexUntertitelLetzterTakt) {
                tonTakt.vexStimmeSperre = VexStimmeTaktSperre{};
                tonTakt.vexUntertitelLinie = 0;
                tonTakt.vexUntertitelStart = -100.0;
                tonTakt.vexUntertitelDauer = 0.0f;
            }
            tonTakt.vexUntertitelLetzterTakt = taktZeit;
            const int eigenerHudPlatz = koopImSpiel ? koop.eigenerPlatz() : 0;
            for (const Ereignis& ev : welt->ereignisse()) {
                VexStimmeTreffer vexStimme;
                if (pruefeVexStimme(ev, *welt, tonTakt.vexStimmeSperre, vexStimme)) {
                    tonTakt.vexUntertitelLinie = vexStimme.linie;
                    tonTakt.vexUntertitelStart = taktZeit + static_cast<double>(vexStimme.verzoegerung);
                    tonTakt.vexUntertitelDauer = vexStimme.dauer;
                    if (tonAn) ton.spiele(vexStimme.klang, nullptr, 1.0f, 1.0f, vexStimme.verzoegerung);
                }
                if (ev.art == EreignisArt::PyroTankExplosion) {
                    letzteTankExplosionZeit = taktZeit;
                } else if (ev.art == EreignisArt::DrohneExplosion) {
                    letzteDrohneExplosionZeit = taktZeit;
                    letzteDrohneSelbst = (ev.wert == eigenerHudPlatz || ev.wert < 0);
                } else if (ev.art == EreignisArt::VexAnkuendigung) {
                    letzteVexAnkuendigungZeit = taktZeit;
                } else if (ev.art == EreignisArt::VexPhaseWechsel) {
                    letzteVexPhaseWechselZeit = taktZeit;
                    letzteVexPhaseWechselNr = ev.wert;
                } else if (ev.art == EreignisArt::VexSchildBruch) {
                    letzteVexSchildBruchZeit = taktZeit;
                } else if (ev.art == EreignisArt::VexModulZerstoert) {
                    letzteVexModulZerstoertZeit = taktZeit;
                    letzteVexModulZerstoertTeil = ev.wert;
                } else if (ev.art == EreignisArt::VexLeibwaechterRuf) {
                    letzteVexLeibwaechterZeit = taktZeit;
                    letzteVexLeibwaechterTyp = ev.wert;
                } else if (ev.art == EreignisArt::VexBesiegt) {
                    letzteVexBesiegtZeit = taktZeit;
                    letzteVexBesiegtBuff = ev.wert;
                } else if (koopImSpiel && ev.spieler >= 0 && ev.spieler != eigenerHudPlatz &&
                           (ev.art == EreignisArt::UavAktiv || ev.art == EreignisArt::OverdriveAktiv ||
                            (ev.art == EreignisArt::MoerserAnflug && ev.staerke >= 0.99f))) {
                    letzteTeamStreakZeit = taktZeit;
                    letzteTeamStreakArt = ev.art == EreignisArt::UavAktiv ? 0 : (ev.art == EreignisArt::MoerserAnflug ? 1 : 2);
                } else if (koopImSpiel && ev.spieler >= 0 && ev.spieler != eigenerHudPlatz &&
                           (ev.art == EreignisArt::StoerImpulsAnflug || ev.art == EreignisArt::NapalmAnforderung ||
                            ev.art == EreignisArt::SpielerSentryAufbau || ev.art == EreignisArt::JaegerDrohneStart ||
                            ev.art == EreignisArt::AnzugAn)) {
                    // Grundgerüst 29.11.2026: Team-Hinweis „X aktiviert …“ auch für die 5 neuen Killserien.
                    letzteTeamStreakZeit = taktZeit;
                    letzteTeamStreakArt = static_cast<int>(
                        ev.art == EreignisArt::StoerImpulsAnflug     ? KillstreakArt::StoerImpuls
                        : ev.art == EreignisArt::NapalmAnforderung   ? KillstreakArt::Napalm
                        : ev.art == EreignisArt::SpielerSentryAufbau ? KillstreakArt::SpielerSentry
                        : ev.art == EreignisArt::JaegerDrohneStart   ? KillstreakArt::JaegerDrohnen
                                                                     : KillstreakArt::JuggernautAnzug);
                    std::string caller;
                    if (ev.spieler < MAX_KOOP_SPIELER) {
                        caller = koop.lobby().spieler[static_cast<std::size_t>(ev.spieler)].name;
                    }
                    if (caller.empty()) {
                        for (const MitspielerZustand& ms : welt->zustand().spiel.mitspieler) {
                            if (ms.platz == ev.spieler && !ms.name.empty()) {
                                caller = ms.name;
                                break;
                            }
                        }
                    }
                    letzteTeamStreakName = caller.empty() ? (Tw("Spieler ") + std::to_string(ev.spieler + 1)) : caller;
                } else if (koopImSpiel && ev.art == EreignisArt::FriendlyFireTreffer && ev.spieler == eigenerHudPlatz) {
                    letzteFfZeit = taktZeit;
                    letzteFfOpfer = (ev.wert & 32) != 0;
                    letzteFfBoden = (ev.wert & 16) != 0;
                    const int andererPlatz = ev.wert & 0x0F;
                    std::string andererName;
                    if (andererPlatz >= 0 && andererPlatz < MAX_KOOP_SPIELER) {
                        andererName = koop.lobby().spieler[static_cast<std::size_t>(andererPlatz)].name;
                    }
                    if (andererName.empty()) {
                        for (const MitspielerZustand& ms : welt->zustand().spiel.mitspieler) {
                            if (ms.platz == andererPlatz && !ms.name.empty()) {
                                andererName = ms.name;
                                break;
                            }
                        }
                    }
                    letzteFfName = andererName.empty() ? (Tw("Spieler ") + std::to_string(andererPlatz + 1)) : andererName;
                }
            }
        }
        if (tonAn) {
            for (const EffektKlang& k : effekte.klaenge()) {
                const bool verdeckt = k.klang == Klang::KugelZisch ? false : schallVerdeckt(welt->bloecke(), hoererTakt, k.ort);
                ton.spiele(k.klang, &k.ort, k.lautstaerke, k.tonhoehe, k.verzoegerung, verdeckt);
            }
        }
        // M4b: XP, Level, Tarnmuster und Aufgaben buchen (nur im Offline-Modus oder lokalen Server ohne Konto;
        // im Online-Konto-Modus bucht ausschließlich der Server und synchronisiert per FortschrittSync).
        if (fortschrittAn && !(koopImSpiel && (koop.allesFrei() || koop.mitKonto())) && welt->szene() == Szene::Wellen && welt->spiel()) {
            for (const FortschrittsEreignis& fe : welt->spiel()->fortschrittsEreignisse()) {
                for (const FortschrittsMeldung& m : bucheEreignis(fortschritt, *werte, fe)) {
                    rundenMeldungen.push_back(m.text);
                    einblendungen.push_back({Tw(m.text), farbeFuer(m.art), laufzeit});
                    protokoll.zeile("Fortschritt (Takt %llu): %s", static_cast<unsigned long long>(welt->zustand().takt),
                                    m.text.c_str());
                    if (tonAn) {
                        const bool levelUp = m.art == FortschrittsMeldung::Art::SpielerLevel ||
                                             m.art == FortschrittsMeldung::Art::WaffenLevel;
                        const Klang k = levelUp ? Klang::LevelAufstieg : Klang::Medaille;
                        ton.spiele(k, nullptr, levelUp ? 0.90f : 0.85f);
                    }
                }
            }
            const WellenPhase jetztPhase = welt->zustand().spiel.wellen.phase;
            if (jetztPhase != fortschrittPhase) {
                if (jetztPhase == WellenPhase::Pause) speichereSpielstand("nach der Welle");
                if (jetztPhase == WellenPhase::Ende) beendeRunde("Rundenende");
                fortschrittPhase = jetztPhase;
            }
        }
        for (const Ereignis& ereignis : welt->ereignisse()) {
            if (ereignis.art == EreignisArt::Explosion && explosionsTakte.size() < 12) {
                explosionsTakte.push_back(welt->zustand().takt);
            }
            if (ereignis.art == EreignisArt::RauchStart && rauchTakte.size() < 12) rauchTakte.push_back(welt->zustand().takt);
            if (ereignis.art == EreignisArt::Kill && killTakte.size() < 12) {
                killTakte.push_back(welt->zustand().takt);
                killOrte.push_back(ereignis.ort);
            }
            if (ereignis.art == EreignisArt::SpielerTod) ++tode;
        }

        const long long neuerTakt = static_cast<long long>(welt->zustand().takt);
        if (neuerTakt == o.screenshotTakt) {
            screenshotJetzt = true;
            break; // genau diesen Takt zeichnen, ohne Zwischenbild
        }
        if (o.endeTakt >= 0 && neuerTakt >= o.endeTakt) ende = true;
        if (abspiel && o.endeTakt < 0 && welt->zustand().takt >= abspiel->takte.size()) ende = true;
    }
}

} // namespace milly::haupt_intern
