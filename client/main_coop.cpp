// Hauptprogramm der Darstellung: Online-Konto und Koop-Netzwerk pro Bild (Refactoring Phase 6d, aus spiele()
// verschoben) – Antworten des Konto-Threads abholen, Koop-Nachrichten verarbeiten, Rundenstart und -ende.
#include "client/main_internal.h"

#include "client/diagnose.h"
#include "client/effects.h"
#include "client/settings.h"
#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/options.h"
#include "client/keys.h"
#include "client/text.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cstdio>

namespace milly::haupt_intern {

// Online-Konto-Antworten aus dem Hintergrund-Thread abholen (M6): Anmeldung, Bauten, Name, Sitzung, Ticket.
void KontoAntworten::hole() {
    Fortschritt& onlineF = *netzFortschrittPtr;
    BauSpeicher& onlineB = *netzBautenPtr;
    onlineF = Fortschritt{};
    onlineB = BauSpeicher{};
    std::string onlineName;
    if (kontoClient.nehmeProfilAktualisiert(&onlineF, &onlineB, &onlineName)) {
        wechselZuOnline(std::move(onlineF), std::move(onlineB), onlineName);
        menue.leereKontoPasswoerter();
        // Im Anmelde-Fenster eingegebene Server-Adresse erst jetzt (nach Erfolg) dauerhaft übernehmen.
        const std::string aktiveApi = kontoClient.apiUrl();
        if (!aktiveApi.empty() && aktiveApi != einstellungen.kontoApi) {
            einstellungen.kontoApi = aktiveApi;
            sichereEinstellungen();
        }
        meldung = Tw("Angemeldet als ") + onlineName;
        meldungFarbe = Color{150, 255, 150, 255};
        meldungBis = laufzeit + 3.0;
    }
    if (autoLoginAktiv && !kontoClient.arbeitet() && !kontoClient.istAngemeldet()) {
        autoLoginAktiv = false;
        // Gespeichertes Token abgelaufen oder NAS nicht erreichbar: Login-Fenster mit Grund zeigen.
        kontoOffen = true;
        kontoBeimStart = true;
    }
    onlineB = BauSpeicher{};
    if (onlineModus && kontoClient.nehmeBautenBereinigt(&onlineB) && !werkbankOffen && !onlineBautenSchmutzig) {
        bauSpeicher = std::move(onlineB);
        spielerLoadout = wirksamesLoadout(bauSpeicher.aktuell, *werte, sperre);
    }
    if (onlineModus && onlineBautenSchmutzig && (laufzeit - onlineBautenSeit >= 0.45)) {
        kontoClient.speichereBautenAsync(bauSpeicher);
        onlineBautenSchmutzig = false;
    }
    std::string geaenderterName;
    if (kontoClient.nehmeNameGeaendert(&geaenderterName)) {
        einstellungen.spielerName = geaenderterName;
        sichereEinstellungen();
        meldung = Tw("Benutzername geändert zu ") + geaenderterName;
        meldungFarbe = Color{150, 255, 150, 255};
        meldungBis = laufzeit + 3.5;
    }
    onlineF = Fortschritt{};
    std::string verlorenGrund;
    if (kontoClient.nehmeSitzungVerloren(&verlorenGrund)) {
        wechselZuOffline();
        meldung = Tw(verlorenGrund);
        meldungFarbe = Color{255, 190, 110, 255};
        meldungBis = laufzeit + 6.0;
    }
    const KontoClient::TicketErgebnis ticketRes = kontoClient.nehmeTicketErgebnis();
    if (ticketRes.bereit) {
        if (ticketRes.erfolg) {
            const Loadout lo = wirksamesLoadout(spielerLoadout, *werte, sperre);
            const std::uint16_t zielPort =
                ticketRes.udpPort > 0 ? ticketRes.udpPort : static_cast<std::uint16_t>(einstellungen.koopPort);
            koop.verbinde(einstellungen.koopServer, zielPort, kontoClient.benutzerName(), lo, ticketRes.ticket);
        } else {
            onlineSoloStartet = false;
            meldung = Tw(ticketRes.fehler);
            meldungFarbe = Color{255, 140, 130, 255};
            meldungBis = laufzeit + 6.0;
        }
    }
}

// Koop-Netzwerk eines Bildes (M6-Einschub): Fortschritt vom Server, Rundenstart, Mitspieler, Lobby, Trennung.
void KoopNetzBild::aktualisiere() {
    koop.aktualisiereNetz(koop.imSpiel() ? welt.get() : nullptr, laufzeit);
    PaketFortschrittSync fs;
    while (koop.nehmeFortschrittSync(fs)) {
        Fortschritt& serverStand = *netzFortschrittPtr;
        serverStand = Fortschritt{};
        if (fortschrittAusText(fs.fortschrittText, &serverStand, nullptr)) {
            fortschritt = std::move(serverStand);
            if (onlineModus && !koop.imSpiel()) rundenStart = fortschritt;
        }
        for (const std::string& txt : fs.meldungen) {
            rundenMeldungen.push_back(txt);
            const bool istTrophaee = txt.find("Trophäe") != std::string::npos || txt.find("Trophaee") != std::string::npos;
            const bool istLevel = txt.find("Level ") != std::string::npos;
            const bool istTarn = txt.find("Tarnmuster") != std::string::npos;
            // Spieler-Profil: „Skin/Accessoire/Profilbild/Banner „…“ freigeschaltet“ (core/progress_profile.cpp).
            const bool istProfil = txt.rfind("Skin „", 0) == 0 || txt.rfind("Accessoire „", 0) == 0 ||
                                   txt.rfind("Profilbild „", 0) == 0 || txt.rfind("Banner „", 0) == 0;
            const FortschrittsMeldung::Art art =
                istProfil ? FortschrittsMeldung::Art::Profil
                : istTrophaee ? FortschrittsMeldung::Art::Trophaee
                            : (istLevel ? FortschrittsMeldung::Art::SpielerLevel
                                        : (istTarn ? FortschrittsMeldung::Art::Tarnmuster
                                                   : FortschrittsMeldung::Art::Aufgabe));
            einblendungen.push_back({Tw(txt), farbeFuer(art), laufzeit});
            if (tonAn) {
                const Klang k = istLevel ? Klang::LevelAufstieg : Klang::Medaille;
                ton.spiele(k, nullptr, istLevel ? 0.90f : 0.85f);
            }
        }
        if (fs.rundeBeendet) rundeGebucht = true;
    }
    if (koop.nehmeRundeGestartet()) {
        onlineSoloStartet = false;
        soloPauseGesendet = false;
        szene = Szene::Wellen;
        szenenName = nameVon(*szene);
        const Fortschritt* koopSperre = koop.allesFrei() ? nullptr : sperre;
        const Loadout rundenLoadout = wirksamesLoadout(spielerLoadout, *werte, koopSperre);
        waechterPhase("koop_welt_laden");
        setzeWaechterLadeModus(true);
        welt = std::make_unique<Welt>(Szene::Wellen, koop.rundenSaat(), werte, rundenLoadout);
        setzeWaechterLadeModus(false);
        if (welt->spiel()) {
            welt->spiel()->setzeSchadenszahlen(einstellungen.schadenszahlen);
            welt->spiel()->setzeHardcore(koop.hardcore());
        }
        const bool hatErstenSnap = koop.wendeErstenSnapshotSofortAn(*welt);
        umschalt.leere();
        werkbankLoadout = rundenLoadout;
        vorher = welt->zustand();
        effekte.zuruecksetzen(koop.rundenSaat());
        tonTakt.letzterCountdownSek = 0;
        tonTakt.letzterCountdownWelle = -1;
        tonTakt.vexStimmeSperre = VexStimmeTaktSperre{};
        tonTakt.vexUntertitelLinie = 0;
        tonTakt.vexUntertitelStart = -100.0;
        tonTakt.vexUntertitelDauer = 0.0f;
        tonTakt.vexUntertitelLetzterTakt = -1.0;
        if (fortschrittAn && !koop.allesFrei() && !koop.mitKonto()) aktualisiereAufgaben(fortschritt, *werte, heute());
        rundenStart = fortschritt;
        rundenMeldungen.clear();
        rundeGebucht = false;
        fortschrittPhase = welt->zustand().spiel.wellen.phase;
        liveGier = welt->zustand().spiel.spieler.gier;
        liveNeigung = welt->zustand().spiel.spieler.neigung;
        koopVerbindenOffen = false;
        auswertungOffen = false;
        werkbankOffen = false;
        menueOffen = false;
        fortschrittOffen = false;
        klangprobeOffen = false;
        kontoOffen = false;
        imHauptmenue = false;
        pauseOffen = false;
        sandkastenMenueOffen = false;
        mausSperrBilder = 3;
        taktGeber.zuruecksetzen();
        tastenGemerkt = 0;
        clickWinkelGemerkt = false;
        const int startWelle = welt->zustand().spiel.wellen.welle;
        meldung = koop.istSolo()
                      ? Tw("Online-Solo gestartet (Fortschritt wird auf dem Server gespeichert)")
                      : ((hatErstenSnap && startWelle >= 1)
                             ? Tf("koop.nachgejoint_welle", "Laufender Runde beigetreten (Welle {0})",
                                  {std::to_string(startWelle)})
                             : std::string(koop.allesFrei() ? Tw("Koop-Runde gestartet (Alles frei)")
                                                            : Tw("Koop-Runde gestartet")));
        meldungFarbe = Color{130, 225, 255, 255};
        meldungBis = laufzeit + 3.0;
        protokoll.zeile("%s-Runde gestartet (Platz %d, Saat %llu)", koop.istSolo() ? "Online-Solo" : "Koop",
                        koop.eigenerPlatz(), static_cast<unsigned long long>(koop.rundenSaat()));
    }
    if (koop.imSpiel() && !koop.istSolo()) {
        KoopClient::MitspielerWechsel mw;
        while (koop.nehmeMitspielerWechsel(mw)) {
            meldung = mw.beigetreten
                          ? Tf("koop.spieler_beigetreten", "{0} ist der Runde beigetreten", {mw.name})
                          : Tf("koop.spieler_verlassen", "{0} hat die Runde verlassen", {mw.name});
            meldungFarbe = mw.beigetreten ? Color{130, 235, 175, 255} : Color{255, 200, 120, 255};
            meldungBis = laufzeit + 3.5;
        }
    }
    if (koop.nehmeZurueckInLobby()) {
        if (!koop.allesFrei() && !koop.mitKonto()) beendeRunde("Koop-Rundenende");
        if (onlineModus) kontoClient.ladeProfilNeu();
        auswertungOffen = false;
        werkbankOffen = false;
        protokoll.zeile("Zurück in der Koop-Lobby");
    }
    if (koop.nehmeVerbindungVerloren()) {
        const bool warSolo = koop.istSolo() || onlineSoloStartet;
        onlineSoloStartet = false;
        soloPauseGesendet = false;
        if (!koop.allesFrei() && !koop.mitKonto()) beendeRunde("Koop getrennt");
        if (onlineModus) kontoClient.ladeProfilNeu();
        koopVerbindenOffen = !warSolo;
        auswertungOffen = false;
        werkbankOffen = false;
        pauseOffen = false;
        sandkastenMenueOffen = false;
        if (warSolo && !koop.fehler().empty()) {
            meldung = Tw(koop.fehler());
            meldungFarbe = Color{255, 140, 130, 255};
            meldungBis = laufzeit + 6.0;
        }
        if (o.hauptmenue && !imHauptmenue) szenenWechsel = 4; // zurück ins Hauptmenü
        protokoll.zeile("Server-Verbindung beendet: %s", koop.fehler().c_str());
    }
}

} // namespace milly::haupt_intern
