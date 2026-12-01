// Hauptprogramm der Darstellung: Online-Konto und Koop-Netzwerk pro Bild –
// Antworten des Konto-Threads abholen, Koop-Nachrichten verarbeiten, Rundenstart und -ende.
#include "client/main_internal.h"

#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/effects.h"
#include "client/keys.h"
#include "client/options.h"
#include "client/settings.h"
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
void holeKontoAntworten(AppZustand& a, double laufzeit) {
    KontoClient& kontoClient = *a.kontoClient;
    Fortschritt& onlineF = a.online.netzFortschritt;
    BauSpeicher& onlineB = a.online.netzBauten;
    onlineF = Fortschritt{};
    onlineB = BauSpeicher{};
    std::string onlineName;
    if (kontoClient.nehmeProfilAktualisiert(&onlineF, &onlineB, &onlineName)) {
        a.wechselZuOnline(std::move(onlineF), std::move(onlineB), onlineName);
        a.menue->leereKontoPasswoerter();
        // Im Anmelde-Fenster eingegebene Server-Adresse erst jetzt (nach Erfolg) dauerhaft übernehmen.
        const std::string aktiveApi = kontoClient.apiUrl();
        if (!aktiveApi.empty() && aktiveApi != a.einstellungen.kontoApi) {
            a.einstellungen.kontoApi = aktiveApi;
            a.sichereEinstellungen();
        }
        a.ui.meldung = Tw("Angemeldet als ") + onlineName;
        a.ui.meldungFarbe = Color{150, 255, 150, 255};
        a.ui.meldungBis = laufzeit + 3.0;
    }
    if (a.online.autoLoginAktiv && !kontoClient.arbeitet() && !kontoClient.istAngemeldet()) {
        a.online.autoLoginAktiv = false;
        // Gespeichertes Token abgelaufen oder NAS nicht erreichbar: Login-Fenster mit Grund zeigen.
        a.online.kontoOffen = true;
        a.online.kontoBeimStart = true;
    }
    onlineB = BauSpeicher{};
    if (a.online.aktiv && kontoClient.nehmeBautenBereinigt(&onlineB) && !a.wb.offen && !a.online.bautenSchmutzig) {
        a.bauSpeicher = std::move(onlineB);
        a.spielerLoadout = wirksamesLoadout(a.bauSpeicher.aktuell, *a.werte, a.sperre);
    }
    if (a.online.aktiv && a.online.bautenSchmutzig && (laufzeit - a.online.bautenSeit >= 0.45)) {
        kontoClient.speichereBautenAsync(a.bauSpeicher);
        a.online.bautenSchmutzig = false;
    }
    std::string geaenderterName;
    if (kontoClient.nehmeNameGeaendert(&geaenderterName)) {
        a.einstellungen.spielerName = geaenderterName;
        a.sichereEinstellungen();
        a.ui.meldung = Tw("Benutzername geändert zu ") + geaenderterName;
        a.ui.meldungFarbe = Color{150, 255, 150, 255};
        a.ui.meldungBis = laufzeit + 3.5;
    }
    onlineF = Fortschritt{};
    std::string verlorenGrund;
    if (kontoClient.nehmeSitzungVerloren(&verlorenGrund)) {
        a.wechselZuOffline();
        a.ui.meldung = Tw(verlorenGrund);
        a.ui.meldungFarbe = Color{255, 190, 110, 255};
        a.ui.meldungBis = laufzeit + 6.0;
    }
    const KontoClient::TicketErgebnis ticketRes = kontoClient.nehmeTicketErgebnis();
    if (ticketRes.bereit) {
        if (ticketRes.erfolg) {
            const Loadout lo = wirksamesLoadout(a.spielerLoadout, *a.werte, a.sperre);
            const std::uint16_t zielPort =
                ticketRes.udpPort > 0 ? ticketRes.udpPort : static_cast<std::uint16_t>(a.einstellungen.koopPort);
            a.koop->verbinde(a.einstellungen.koopServer, zielPort, kontoClient.benutzerName(), lo, ticketRes.ticket);
        } else {
            a.online.soloStartet = false;
            a.ui.meldung = Tw(ticketRes.fehler);
            a.ui.meldungFarbe = Color{255, 140, 130, 255};
            a.ui.meldungBis = laufzeit + 6.0;
        }
    }
}

// Koop-Netzwerk eines Bildes (M6-Einschub): Fortschritt vom Server, Rundenstart, Mitspieler, Lobby, Trennung.
void aktualisiereKoopNetz(AppZustand& a, double laufzeit) {
    KoopClient& koop = *a.koop;
    koop.aktualisiereNetz(koop.imSpiel() ? a.welt.get() : nullptr, laufzeit);
    PaketFortschrittSync fs;
    while (koop.nehmeFortschrittSync(fs)) {
        Fortschritt& serverStand = a.online.netzFortschritt;
        serverStand = Fortschritt{};
        if (fortschrittAusText(fs.fortschrittText, &serverStand, nullptr)) {
            a.fortschritt = std::move(serverStand);
            if (a.online.aktiv && !koop.imSpiel()) a.rundenStart = a.fortschritt;
        }
        for (const std::string& txt : fs.meldungen) {
            a.rundenMeldungen.push_back(txt);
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
            a.ui.einblendungen.push_back({Tw(txt), farbeFuer(art), laufzeit});
            if (a.tonAn) {
                const Klang k = istLevel ? Klang::LevelAufstieg : Klang::Medaille;
                a.ton->spiele(k, nullptr, istLevel ? 0.90f : 0.85f);
            }
        }
        if (fs.rundeBeendet) a.rundeGebucht = true;
    }
    if (koop.nehmeRundeGestartet()) {
        a.online.soloStartet = false;
        a.online.soloPauseGesendet = false;
        a.szene = Szene::Wellen;
        a.szenenName = nameVon(*a.szene);
        const Fortschritt* koopSperre = koop.allesFrei() ? nullptr : a.sperre;
        const Loadout rundenLoadout = wirksamesLoadout(a.spielerLoadout, *a.werte, koopSperre);
        waechterPhase("koop_welt_laden");
        setzeWaechterLadeModus(true);
        a.welt = std::make_unique<Welt>(Szene::Wellen, koop.rundenSaat(), a.werte, rundenLoadout);
        setzeWaechterLadeModus(false);
        if (a.welt->spiel()) {
            a.welt->spiel()->setzeSchadenszahlen(a.einstellungen.schadenszahlen);
            a.welt->spiel()->setzeHardcore(koop.hardcore());
        }
        const bool hatErstenSnap = koop.wendeErstenSnapshotSofortAn(*a.welt);
        a.umschalt.leere();
        a.wb.loadout = rundenLoadout;
        a.vorher = a.welt->zustand();
        a.effekte->zuruecksetzen(koop.rundenSaat());
        a.tonTakt.letzterCountdownSek = 0;
        a.tonTakt.letzterCountdownWelle = -1;
        a.tonTakt.vexStimmeSperre = VexStimmeTaktSperre{};
        a.tonTakt.vexUntertitelLinie = 0;
        a.tonTakt.vexUntertitelStart = -100.0;
        a.tonTakt.vexUntertitelDauer = 0.0f;
        a.tonTakt.vexUntertitelLetzterTakt = -1.0;
        if (a.fortschrittAn && !koop.allesFrei() && !koop.mitKonto()) aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
        a.rundenStart = a.fortschritt;
        a.rundenMeldungen.clear();
        a.rundeGebucht = false;
        a.fortschrittPhase = a.welt->zustand().spiel.wellen.phase;
        a.liveGier = a.welt->zustand().spiel.spieler.gier;
        a.liveNeigung = a.welt->zustand().spiel.spieler.neigung;
        a.ui.koopVerbindenOffen = false;
        a.ui.auswertungOffen = false;
        a.wb.offen = false;
        a.ui.menueOffen = false;
        a.ui.fortschrittOffen = false;
        a.ui.klangprobeOffen = false;
        a.online.kontoOffen = false;
        a.ui.imHauptmenue = false;
        a.ui.pauseOffen = false;
        a.ui.sandkastenMenueOffen = false;
        a.mausSperrBilder = 3;
        a.taktGeber.zuruecksetzen();
        a.tastenGemerkt = 0;
        a.clickWinkelGemerkt = false;
        const int startWelle = a.welt->zustand().spiel.wellen.welle;
        a.ui.meldung = koop.istSolo()
                           ? Tw("Online-Solo gestartet (Fortschritt wird auf dem Server gespeichert)")
                           : ((hatErstenSnap && startWelle >= 1)
                                  ? Tf("koop.nachgejoint_welle", "Laufender Runde beigetreten (Welle {0})",
                                       {std::to_string(startWelle)})
                                  : std::string(koop.allesFrei() ? Tw("Koop-Runde gestartet (Alles frei)")
                                                                 : Tw("Koop-Runde gestartet")));
        a.ui.meldungFarbe = Color{130, 225, 255, 255};
        a.ui.meldungBis = laufzeit + 3.0;
        a.protokoll.zeile("%s-Runde gestartet (Platz %d, Saat %llu)", koop.istSolo() ? "Online-Solo" : "Koop",
                          koop.eigenerPlatz(), static_cast<unsigned long long>(koop.rundenSaat()));
    }
    if (koop.imSpiel() && !koop.istSolo()) {
        KoopClient::MitspielerWechsel mw;
        while (koop.nehmeMitspielerWechsel(mw)) {
            a.ui.meldung = mw.beigetreten
                               ? Tf("koop.spieler_beigetreten", "{0} ist der Runde beigetreten", {mw.name})
                               : Tf("koop.spieler_verlassen", "{0} hat die Runde verlassen", {mw.name});
            a.ui.meldungFarbe = mw.beigetreten ? Color{130, 235, 175, 255} : Color{255, 200, 120, 255};
            a.ui.meldungBis = laufzeit + 3.5;
        }
    }
    if (koop.nehmeZurueckInLobby()) {
        if (!koop.allesFrei() && !koop.mitKonto()) a.beendeRunde("Koop-Rundenende");
        if (a.online.aktiv) a.kontoClient->ladeProfilNeu();
        a.ui.auswertungOffen = false;
        a.wb.offen = false;
        a.protokoll.zeile("Zurück in der Koop-Lobby");
    }
    if (koop.nehmeVerbindungVerloren()) {
        const bool warSolo = koop.istSolo() || a.online.soloStartet;
        a.online.soloStartet = false;
        a.online.soloPauseGesendet = false;
        if (!koop.allesFrei() && !koop.mitKonto()) a.beendeRunde("Koop getrennt");
        if (a.online.aktiv) a.kontoClient->ladeProfilNeu();
        a.ui.koopVerbindenOffen = !warSolo;
        a.ui.auswertungOffen = false;
        a.wb.offen = false;
        a.ui.pauseOffen = false;
        a.ui.sandkastenMenueOffen = false;
        if (warSolo && !koop.fehler().empty()) {
            a.ui.meldung = Tw(koop.fehler());
            a.ui.meldungFarbe = Color{255, 140, 130, 255};
            a.ui.meldungBis = laufzeit + 6.0;
        }
        if (a.o.hauptmenue && !a.ui.imHauptmenue) a.szenenWechsel = 4; // zurück ins Hauptmenü
        a.protokoll.zeile("Server-Verbindung beendet: %s", koop.fehler().c_str());
    }
}

} // namespace milly::haupt_intern
