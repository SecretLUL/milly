// Hauptprogramm der Darstellung: Werkbank schließen und Szene wechseln (Refactoring Phase 6d, aus spiele()
// verschoben).
#include "darstellung/haupt_intern.h"

#include "darstellung/diagnose.h"
#include "darstellung/effekte.h"
#include "darstellung/einstellungen.h"
#include "darstellung/konto_client.h"
#include "darstellung/koop_client.h"
#include "darstellung/optionen.h"
#include "darstellung/text.h"
#include "darstellung/update_start.h"
#include "kern/bau.h"
#include "kern/bildraten.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/werte.h"

#include <algorithm>
#include <cstdio>

namespace milly::haupt_intern {

// Werkbank schließen: Der neue Bau gilt ab jetzt; die Waffe ist voll geladen.
void WerkbankSchliessen::schliesse() {
    const bool warUiSichtbar = !menue.werkbankUiAusgeblendet();
    const bool zurueckInMenueSzene =
        (imHauptmenue || koop.phase() == KoopClient::Phase::Lobby) &&
        szenenWechsel == 0 && !beendenGewuenscht && !ende;
    werkbankRueckWaffe = werkbankVorschauWaffeAktiv ? werkbankVorschauWaffe : werkbankWaffe;
    werkbankOffen = false;
    werkbankVorschauAktiv = false;
    werkbankVorschauWaffeAktiv = false;
    werkbankAnsicht.einbau = 0.0f;
    menue.setzeWerkbankUiAusgeblendet(false);
    if (neuGeaendert) {
        // Angesehene „NEU“-Marken bleiben weg (M5d, Schritt 16.3).
        neuGeaendert = false;
        if (onlineModus) {
            kontoClient.markiereNeuGesehenAsync(gesehenNeuListe);
            gesehenNeuListe.clear();
        } else {
            speichereSpielstand("Werkbank: Neues angesehen");
        }
    }
    // Zurück im Hauptmenü oder in der Lobby: Kamera kippt geschmeidig zurück, UI blendet in ~0,15 s aus.
    if (imHauptmenue || koop.phase() == KoopClient::Phase::Lobby) menueKamera.springeZu(MenueAnsicht::Werkbank);
    if (zurueckInMenueSzene) {
        if (tonAn && live) ton.spiele(Klang::WerkbankSchliessen);
        const bool sofort = (menueTest && o.testBild != "fahrt") || ablaufTest || o.testWerkbank;
        werkbankBlendetAus = !sofort && warUiSichtbar;
        if (!werkbankBlendetAus) werkbankUiAlpha = 0.0f;
        hauptmenueBlendetAus = false;
        hauptmenueEigeneBlende = !sofort;
        hauptmenueUiAlpha = sofort ? 1.0f : 0.0f;
    } else {
        if (werkbankSchliessen && szenenWechsel == 0 && !beendenGewuenscht && !ende && tonAn && live) {
            ton.spiele(Klang::WerkbankSchliessen);
        }
        werkbankBlendetAus = false;
        werkbankUiAlpha = 1.0f;
    }
    werkbankLoadout.rauch = (werkbankLoadout.effektiveTaktik() == TaktikArt::Rauch);
    bereinige(werkbankLoadout, *werte);
    spielerLoadout = wirksamesLoadout(werkbankLoadout, *werte, aktiveSperre);
    const Loadout wirksam = spielerLoadout;
    if (koop.aktiv()) {
        // Im Koop bleiben wir auf dem Server (kein lokaler Szenenwechsel); Loadout an Server schicken!
        szenenWechsel = 0;
        koop.sendeLoadout(wirksam);
        if (koopImSpiel) {
            welt->setzeLoadout(wirksam);
            vorher = welt->zustand();
            if (koop.istSolo() && welt->zustand().spiel.wellen.phase == WellenPhase::Ende) {
                koop.starteNochmalImSolo();
            }
        }
    } else {
        // Nach der Runde im Wellen-Modus führt „Zurück“ in eine neue Runde.
        if (szenenWechsel == 0 && !imHauptmenue && *szene == Szene::Wellen &&
            welt->zustand().spiel.wellen.phase == WellenPhase::Ende) {
            szenenWechsel = 3;
        }
        if (szenenWechsel == 0) {
            // Auch ohne Umbau: Wer die Werkbank verlässt, hat ein volles Magazin (PLAN.md, Abschnitt 5).
            const bool umgebaut = !(wirksam == *welt->loadout());
            welt->setzeLoadout(wirksam);
            if (sandkasten && *szene == Szene::Wellen && welt->spiel()) {
                welt->spiel()->ruesteNeuAus();
                welt->aktualisiereZustand();
            }
            vorher = welt->zustand();
            // In der Aufnahme vermerken, damit sie beim Abspielen gleich abläuft.
            mitschnitt.bauWechsel.push_back({welt->zustand().takt, alsText(wirksam)});
            protokoll.zeile("%s ab Takt %llu: %s", umgebaut ? "Neues Loadout" : "Werkbank ohne Umbau verlassen, Magazine voll",
                            static_cast<unsigned long long>(welt->zustand().takt), alsText(wirksam).c_str());
        }
    }
    normalisiereLoadoutPlaetze(bauSpeicher, spielerLoadout);
    bauSpeicher.platz[static_cast<std::size_t>(bauSpeicher.aktiverPlatz)] = spielerLoadout;
    bauSpeicher.aktuell = spielerLoadout;
    // Testläufe, Sandkasten und Alles-frei-Koop ändern die Bauten des Spielers nicht.
    if (!testlauf && !sandkasten && !(koop.aktiv() && koop.allesFrei())) {
        if (onlineModus) {
            kontoClient.speichereBautenAsync(bauSpeicher);
            onlineBautenSchmutzig = false;
        } else {
            speichereBauSpeicher(bauSpeicher, o.bautenDatei);
        }
    }
    taktGeber.zuruecksetzen();
    tastenGemerkt = 0;
    clickWinkelGemerkt = false;
}

// Szene wechseln (Schießstand, Testmap, Wellen-Modus, zurück ins Hauptmenü): eine neue Welt mit demselben Bau.
void SzenenWechsel::wechsle() {
    // 1 = Schießstand, 2 = Testmap, 3 = Wellen-Modus, 4 = zurück ins Hauptmenü (M5d; Welt des Wellen-Modus als Bild dahinter)
    const bool insHauptmenue = szenenWechsel == 4;
    // Schießstand-Rückkehr: Hin geht es mit `beginnt`, zurück mit `zurueck` (Esc oder B); jeder andere Wechsel löscht den Merker.
    const bool zurWerkbank =
        insHauptmenue && schiessstandTest.herkunft == SchiessstandHerkunft::Werkbank && schiessstandTest.zurueck;
    const bool zumHerkunftsHauptmenue =
        insHauptmenue && schiessstandTest.herkunft == SchiessstandHerkunft::Hauptmenue && schiessstandTest.zurueck;
    const int zielHauptSeite = zumHerkunftsHauptmenue ? schiessstandTest.hauptSeite : 0;
    if (schiessstandTest.beginnt && szenenWechsel == 1) schiessstandTest.beginnt = false;
    else if (!zurWerkbank) schiessstandTest = SchiessstandTest{};
    szene = szenenWechsel == 1 ? Szene::Schiessstand : (szenenWechsel >= 3 ? Szene::Wellen : Szene::Spiel);
    szenenWechsel = 0;
    if (!o.saatGesetzt) ++saat; // neue Runde, anderer Ablauf
    auswertungOffen = false;
    pauseOffen = false;
    sandkastenMenueOffen = false;
    rundeVonHandBeendet = false;
    szenenName = nameVon(*szene);
    beendeRunde("Runde verlassen");
    // Wer ins Hauptmenü zurückkommt, verlässt den Sandkasten: Spielstand und echte Bauten gelten wieder.
    if (insHauptmenue) setzeSandkasten(false);
    imHauptmenue = insHauptmenue && menueAn;
    if (imHauptmenue) {
        menue.zeigeHauptmenueSeite(zielHauptSeite);
        menueKamera.springeZu(zielHauptSeite == 1 ? MenueAnsicht::Tor : MenueAnsicht::Tisch);
        werkbankNachFahrt = -1;
        werkbankBlendetAus = false;
        hauptmenueBlendetAus = false;
        hauptmenueUiAlpha = 1.0f;
        werkbankUiAlpha = 1.0f;
        if (echtesSpielen && !o.keinUpdate && !paketVersion.empty()) fordereUpdatePruefungAn(false);
    }
    const Loadout rundenLoadout = wirksamesLoadout(spielerLoadout, *werte, sperre);
    waechterPhase("szene_laden");
    setzeWaechterLadeModus(true);
    welt = std::make_unique<Welt>(*szene, saat, werte, rundenLoadout);
    setzeWaechterLadeModus(false);
    if (welt->spiel()) {
        welt->spiel()->setzeSchadenszahlen(einstellungen.schadenszahlen);
        if (*szene == Szene::Wellen && !sandkasten && !imHauptmenue) {
            welt->spiel()->setzeHardcore(hardcoreModus);
        }
    }
    umschalt.leere();
    werkbankLoadout = rundenLoadout;
    vorher = welt->zustand();
    effekte.zuruecksetzen(saat);
    tonTakt.letzterCountdownSek = 0;
    tonTakt.letzterCountdownWelle = -1;
    tonTakt.vexStimmeSperre = VexStimmeTaktSperre{};
    tonTakt.vexUntertitelLinie = 0;
    tonTakt.vexUntertitelStart = -100.0;
    tonTakt.vexUntertitelDauer = 0.0f;
    tonTakt.vexUntertitelLetzterTakt = -1.0;
    if (fortschrittAn) aktualisiereAufgaben(fortschritt, *werte, heute());
    rundenStart = fortschritt;
    rundenMeldungen.clear();
    rundeGebucht = false;
    fortschrittPhase = welt->zustand().spiel.wellen.phase;
    liveGier = welt->zustand().spiel.spieler.gier;
    liveNeigung = welt->zustand().spiel.spieler.neigung;
    // Die Aufnahme beginnt in der neuen Szene von vorn.
    mitschnitt.szene = szenenName;
    mitschnitt.saat = saat;
    mitschnitt.bau = alsText(rundenLoadout);
    mitschnitt.bauWechsel.clear();
    mitschnitt.takte.clear();
    if (imHauptmenue) {
        meldung.clear();
    } else if (sandkasten) {
        meldung = Tw("Sandkasten: alles frei, Werkbank (B) immer offen, Menü mit F4. Es wird nichts gespeichert.");
        meldungFarbe = Color{255, 222, 110, 255};
        meldungBis = laufzeit + 7.0;
    } else {
        meldung = *szene == Szene::Schiessstand ? Tw("Schießstand") : (*szene == Szene::Wellen ? Tw("Wellen-Modus") : Tw("Testmap"));
        meldungFarbe = RAYWHITE;
        meldungBis = laufzeit + 2.5;
    }
    if (schiessstandTest.aktiv && !zurWerkbank && *szene == Szene::Schiessstand) {
        meldung = Tw("Schießstand-Test  ·  Esc oder ") +
                  tasteKurzName(einstellungen.tasten[static_cast<std::size_t>(Aktion::Werkbank)]) +
                  Tw(": zurück zur Werkbank");
        meldungFarbe = Color{255, 222, 110, 255};
        meldungBis = laufzeit + 6.0;
    }
    if (zurWerkbank && imHauptmenue) {
        // Zurück an genau dieselbe Stelle der Werkbank: gleiche Waffe, gleicher Slot, gleiche Ansicht, gleiche Drehung.
        werkbankOffen = true;
        werkbankLoadout = wirksamesLoadout(spielerLoadout, *werte, sperre);
        werkbankWaffe = schiessstandTest.waffe;
        werkbankRueckWaffe = schiessstandTest.waffe;
        werkbankAnsicht = schiessstandTest.ansicht;
        menue.setzeWerkbankSeite(schiessstandTest.seite);
        menue.setzeWerkbankWechslerPlatz(schiessstandTest.wechslerPlatz);
        menue.setzeWerkbankSlot(schiessstandTest.slot);
        menue.setzeWerkbankAnhaenger(schiessstandTest.anhaengerModus);
        werkbankSeiteVorher = schiessstandTest.seite;
        werkbankUiAlpha = 1.0f;
        werkbankBlendetAus = false;
        menueKamera.springeZu(MenueAnsicht::Werkbank);
        protokoll.zeile("Zurück vom Schießstand-Test: Waffe %s, Slot %s, Reiter %d, Drehung %.3f, Kippen %.3f, Zoom %.3f",
                        waffenKennung(werkbankWaffe), slotKennung(static_cast<Slot>(schiessstandTest.slot)), schiessstandTest.reiter,
                        static_cast<double>(werkbankAnsicht.drehung), static_cast<double>(werkbankAnsicht.kippen),
                        static_cast<double>(werkbankAnsicht.zoom));
        schiessstandTest = SchiessstandTest{};
    }
    taktGeber.zuruecksetzen();
    tastenGemerkt = 0;
    clickWinkelGemerkt = false;
    protokoll.zeile("Szenenwechsel: %s (Loadout: %s)", szenenName.c_str(), alsText(rundenLoadout).c_str());
}

} // namespace milly::haupt_intern
