// Hauptprogramm der Darstellung: Werkbank schließen und Szene wechseln.
#include "client/main_internal.h"

#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/effects.h"
#include "client/options.h"
#include "client/settings.h"
#include "client/text.h"
#include "client/update_start.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cstdio>

namespace milly::haupt_intern {

// Werkbank schließen: Der neue Bau gilt ab jetzt; die Waffe ist voll geladen.
void schliesseWerkbank(AppZustand& a, const FrameKontext& f) {
    const bool warUiSichtbar = !a.menue->werkbankUiAusgeblendet();
    const bool zurueckInMenueSzene =
        (a.ui.imHauptmenue || a.koop->phase() == KoopClient::Phase::Lobby) &&
        a.szenenWechsel == 0 && !f.beendenGewuenscht && !a.ende;
    a.wb.rueckWaffe = a.wb.vorschauWaffeAktiv ? a.wb.vorschauWaffe : a.wb.waffe;
    a.wb.offen = false;
    a.wb.vorschauAktiv = false;
    a.wb.vorschauWaffeAktiv = false;
    a.wb.ansicht.einbau = 0.0f;
    a.menue->setzeWerkbankUiAusgeblendet(false);
    if (a.wb.neuGeaendert) {
        // Angesehene „NEU“-Marken bleiben weg (M5d, Schritt 16.3).
        a.wb.neuGeaendert = false;
        if (a.online.aktiv) {
            a.kontoClient->markiereNeuGesehenAsync(a.online.gesehenNeuListe);
            a.online.gesehenNeuListe.clear();
        } else {
            a.speichereSpielstand("Werkbank: Neues angesehen");
        }
    }
    // Zurück im Hauptmenü oder in der Lobby: Kamera kippt geschmeidig zurück, UI blendet in ~0,15 s aus.
    if (a.ui.imHauptmenue || a.koop->phase() == KoopClient::Phase::Lobby) a.ui.menueKamera.springeZu(MenueAnsicht::Werkbank);
    if (zurueckInMenueSzene) {
        if (a.tonAn && a.live) a.ton->spiele(Klang::WerkbankSchliessen);
        const bool sofort = (a.test.menueTest && a.o.testBild != "fahrt") || a.test.ablaufTest || a.o.testWerkbank;
        a.wb.blendetAus = !sofort && warUiSichtbar;
        if (!a.wb.blendetAus) a.wb.uiAlpha = 0.0f;
        a.ui.hauptmenueBlendetAus = false;
        a.ui.hauptmenueEigeneBlende = !sofort;
        a.ui.hauptmenueUiAlpha = sofort ? 1.0f : 0.0f;
    } else {
        if (f.werkbankSchliessen && a.szenenWechsel == 0 && !f.beendenGewuenscht && !a.ende && a.tonAn && a.live) {
            a.ton->spiele(Klang::WerkbankSchliessen);
        }
        a.wb.blendetAus = false;
        a.wb.uiAlpha = 1.0f;
    }
    a.wb.loadout.rauch = (a.wb.loadout.effektiveTaktik() == TaktikArt::Rauch);
    bereinige(a.wb.loadout, *a.werte);
    a.spielerLoadout = wirksamesLoadout(a.wb.loadout, *a.werte, f.aktiveSperre);
    const Loadout wirksam = a.spielerLoadout;
    if (a.koop->aktiv()) {
        // Im Koop bleiben wir auf dem Server (kein lokaler Szenenwechsel); Loadout an Server schicken!
        a.szenenWechsel = 0;
        a.koop->sendeLoadout(wirksam);
        if (f.koopImSpiel) {
            a.welt->setzeLoadout(wirksam);
            a.vorher = a.welt->zustand();
            if (a.koop->istSolo() && a.welt->zustand().spiel.wellen.phase == WellenPhase::Ende) {
                a.koop->starteNochmalImSolo();
            }
        }
    } else {
        // Nach der Runde im Wellen-Modus führt „Zurück“ in eine neue Runde.
        if (a.szenenWechsel == 0 && !a.ui.imHauptmenue && *a.szene == Szene::Wellen &&
            a.welt->zustand().spiel.wellen.phase == WellenPhase::Ende) {
            a.szenenWechsel = 3;
        }
        if (a.szenenWechsel == 0) {
            // Auch ohne Umbau: Wer die Werkbank verlässt, hat ein volles Magazin (PLAN.md, Abschnitt 5).
            const bool umgebaut = !(wirksam == *a.welt->loadout());
            a.welt->setzeLoadout(wirksam);
            if (a.sandkasten && *a.szene == Szene::Wellen && a.welt->spiel()) {
                a.welt->spiel()->ruesteNeuAus();
                a.welt->aktualisiereZustand();
            }
            a.vorher = a.welt->zustand();
            // In der Aufnahme vermerken, damit sie beim Abspielen gleich abläuft.
            a.mitschnitt.bauWechsel.push_back({a.welt->zustand().takt, alsText(wirksam)});
            a.protokoll.zeile("%s ab Takt %llu: %s", umgebaut ? "Neues Loadout" : "Werkbank ohne Umbau verlassen, Magazine voll",
                              static_cast<unsigned long long>(a.welt->zustand().takt), alsText(wirksam).c_str());
        }
    }
    normalisiereLoadoutPlaetze(a.bauSpeicher, a.spielerLoadout);
    a.bauSpeicher.platz[static_cast<std::size_t>(a.bauSpeicher.aktiverPlatz)] = a.spielerLoadout;
    a.bauSpeicher.aktuell = a.spielerLoadout;
    // Testläufe, Sandkasten und Alles-frei-Koop ändern die Bauten des Spielers nicht.
    if (!a.test.testlauf && !a.sandkasten && !(a.koop->aktiv() && a.koop->allesFrei())) {
        if (a.online.aktiv) {
            a.kontoClient->speichereBautenAsync(a.bauSpeicher);
            a.online.bautenSchmutzig = false;
        } else {
            speichereBauSpeicher(a.bauSpeicher, a.o.bautenDatei);
        }
    }
    a.taktGeber.zuruecksetzen();
    a.tastenGemerkt = 0;
    a.clickWinkelGemerkt = false;
}

// Szene wechseln (Schießstand, Testmap, Wellen-Modus, zurück ins Hauptmenü): eine neue Welt mit demselben Bau.
void wechsleSzene(AppZustand& a, double laufzeit) {
    // 1 = Schießstand, 2 = Testmap, 3 = Wellen-Modus, 4 = zurück ins Hauptmenü (M5d; Welt des Wellen-Modus als Bild dahinter)
    const bool insHauptmenue = a.szenenWechsel == 4;
    // Schießstand-Rückkehr: Hin geht es mit `beginnt`, zurück mit `zurueck` (Esc oder B); jeder andere Wechsel löscht den Merker.
    const bool zurWerkbank =
        insHauptmenue && a.wb.schiessstandTest.herkunft == SchiessstandHerkunft::Werkbank && a.wb.schiessstandTest.zurueck;
    const bool zumHerkunftsHauptmenue =
        insHauptmenue && a.wb.schiessstandTest.herkunft == SchiessstandHerkunft::Hauptmenue && a.wb.schiessstandTest.zurueck;
    const int zielHauptSeite = zumHerkunftsHauptmenue ? a.wb.schiessstandTest.hauptSeite : 0;
    if (a.wb.schiessstandTest.beginnt && a.szenenWechsel == 1) a.wb.schiessstandTest.beginnt = false;
    else if (!zurWerkbank) a.wb.schiessstandTest = SchiessstandTest{};
    a.szene = a.szenenWechsel == 1 ? Szene::Schiessstand : (a.szenenWechsel >= 3 ? Szene::Wellen : Szene::Spiel);
    a.szenenWechsel = 0;
    if (!a.o.saatGesetzt) ++a.saat; // neue Runde, anderer Ablauf
    a.ui.auswertungOffen = false;
    a.ui.pauseOffen = false;
    a.ui.sandkastenMenueOffen = false;
    a.ui.rundeVonHandBeendet = false;
    a.szenenName = nameVon(*a.szene);
    a.beendeRunde("Runde verlassen");
    // Wer ins Hauptmenü zurückkommt, verlässt den Sandkasten: Spielstand und echte Bauten gelten wieder.
    if (insHauptmenue) a.setzeSandkasten(false);
    a.ui.imHauptmenue = insHauptmenue && a.menueAn;
    if (a.ui.imHauptmenue) {
        a.menue->zeigeHauptmenueSeite(zielHauptSeite);
        a.ui.menueKamera.springeZu(zielHauptSeite == 1 ? MenueAnsicht::Tor : MenueAnsicht::Tisch);
        a.ui.werkbankNachFahrt = -1;
        a.wb.blendetAus = false;
        a.ui.hauptmenueBlendetAus = false;
        a.ui.hauptmenueUiAlpha = 1.0f;
        a.wb.uiAlpha = 1.0f;
        if (a.echtesSpielen && !a.o.keinUpdate && !a.paketVersion.empty()) fordereUpdatePruefungAn(false);
    }
    const Loadout rundenLoadout = wirksamesLoadout(a.spielerLoadout, *a.werte, a.sperre);
    waechterPhase("szene_laden");
    setzeWaechterLadeModus(true);
    a.welt = std::make_unique<Welt>(*a.szene, a.saat, a.werte, rundenLoadout);
    setzeWaechterLadeModus(false);
    if (a.welt->spiel()) {
        a.welt->spiel()->setzeSchadenszahlen(a.einstellungen.schadenszahlen);
        if (*a.szene == Szene::Wellen && !a.sandkasten && !a.ui.imHauptmenue) {
            a.welt->spiel()->setzeHardcore(a.hardcoreModus);
        }
    }
    a.umschalt.leere();
    a.wb.loadout = rundenLoadout;
    a.vorher = a.welt->zustand();
    a.effekte->zuruecksetzen(a.saat);
    a.tonTakt.letzterCountdownSek = 0;
    a.tonTakt.letzterCountdownWelle = -1;
    a.tonTakt.vexStimmeSperre = VexStimmeTaktSperre{};
    a.tonTakt.vexUntertitelLinie = 0;
    a.tonTakt.vexUntertitelStart = -100.0;
    a.tonTakt.vexUntertitelDauer = 0.0f;
    a.tonTakt.vexUntertitelLetzterTakt = -1.0;
    if (a.fortschrittAn) aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
    a.rundenStart = a.fortschritt;
    a.rundenMeldungen.clear();
    a.rundeGebucht = false;
    a.fortschrittPhase = a.welt->zustand().spiel.wellen.phase;
    a.liveGier = a.welt->zustand().spiel.spieler.gier;
    a.liveNeigung = a.welt->zustand().spiel.spieler.neigung;
    // Die Aufnahme beginnt in der neuen Szene von vorn.
    a.mitschnitt.szene = a.szenenName;
    a.mitschnitt.saat = a.saat;
    a.mitschnitt.bau = alsText(rundenLoadout);
    a.mitschnitt.bauWechsel.clear();
    a.mitschnitt.takte.clear();
    if (a.ui.imHauptmenue) {
        a.ui.meldung.clear();
    } else if (a.sandkasten) {
        a.ui.meldung = Tw("Sandkasten: alles frei, Werkbank (B) immer offen, Menü mit F4. Es wird nichts gespeichert.");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = laufzeit + 7.0;
    } else {
        a.ui.meldung = *a.szene == Szene::Schiessstand ? Tw("Schießstand") : (*a.szene == Szene::Wellen ? Tw("Wellen-Modus") : Tw("Testmap"));
        a.ui.meldungFarbe = RAYWHITE;
        a.ui.meldungBis = laufzeit + 2.5;
    }
    if (a.wb.schiessstandTest.aktiv && !zurWerkbank && *a.szene == Szene::Schiessstand) {
        a.ui.meldung = Tw("Schießstand-Test  ·  Esc oder ") +
                       tasteKurzName(a.einstellungen.tasten[static_cast<std::size_t>(Aktion::Werkbank)]) +
                       Tw(": zurück zur Werkbank");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = laufzeit + 6.0;
    }
    if (zurWerkbank && a.ui.imHauptmenue) {
        // Zurück an genau dieselbe Stelle der Werkbank: gleiche Waffe, gleicher Slot, gleiche Ansicht, gleiche Drehung.
        a.wb.offen = true;
        a.wb.loadout = wirksamesLoadout(a.spielerLoadout, *a.werte, a.sperre);
        a.wb.waffe = a.wb.schiessstandTest.waffe;
        a.wb.rueckWaffe = a.wb.schiessstandTest.waffe;
        a.wb.ansicht = a.wb.schiessstandTest.ansicht;
        a.menue->setzeWerkbankSeite(a.wb.schiessstandTest.seite);
        a.menue->setzeWerkbankWechslerPlatz(a.wb.schiessstandTest.wechslerPlatz);
        a.menue->setzeWerkbankSlot(a.wb.schiessstandTest.slot);
        a.menue->setzeWerkbankAnhaenger(a.wb.schiessstandTest.anhaengerModus);
        a.wb.seiteVorher = a.wb.schiessstandTest.seite;
        a.wb.uiAlpha = 1.0f;
        a.wb.blendetAus = false;
        a.ui.menueKamera.springeZu(MenueAnsicht::Werkbank);
        a.protokoll.zeile("Zurück vom Schießstand-Test: Waffe %s, Slot %s, Reiter %d, Drehung %.3f, Kippen %.3f, Zoom %.3f",
                          waffenKennung(a.wb.waffe), slotKennung(static_cast<Slot>(a.wb.schiessstandTest.slot)),
                          a.wb.schiessstandTest.reiter, static_cast<double>(a.wb.ansicht.drehung),
                          static_cast<double>(a.wb.ansicht.kippen), static_cast<double>(a.wb.ansicht.zoom));
        a.wb.schiessstandTest = SchiessstandTest{};
    }
    a.taktGeber.zuruecksetzen();
    a.tastenGemerkt = 0;
    a.clickWinkelGemerkt = false;
    a.protokoll.zeile("Szenenwechsel: %s (Loadout: %s)", a.szenenName.c_str(), alsText(rundenLoadout).c_str());
}

} // namespace milly::haupt_intern
