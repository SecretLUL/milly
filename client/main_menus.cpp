// Hauptprogramm der Darstellung: alle Menüs über dem fertigen Bild (Refactoring Phase 6d, aus spiele()
// verschoben) – erster Start, Hauptmenü, Pause, Sandkasten, Koop, Lobby, Auswertung, Debug, Einstellungen,
// Fortschritt, Klangprobe, Konto und Werkbank.
#include "client/main_internal.h"

#include "client/hud.h"
#include "client/diagnose.h"
#include "client/settings.h"
#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/options.h"
#include "client/raw_mouse.h"
#include "client/keys.h"
#include "client/text.h"
#include "client/update_start.h"
#include "client/renderer.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace milly::haupt_intern {

namespace {

std::string extrahiereHostKlein(std::string s) {
    const std::size_t schema = s.find("://");
    if (schema != std::string::npos) s.erase(0, schema + 3);
    const std::size_t pfad = s.find('/');
    if (pfad != std::string::npos) s.resize(pfad);
    if (!s.empty() && s.front() == '[') {
        const std::size_t zu = s.find(']');
        if (zu != std::string::npos) s = s.substr(1, zu - 1);
    } else {
        const std::size_t doppel = s.find(':');
        if (doppel != std::string::npos) s.resize(doppel);
    }
    while (!s.empty() && s.back() == '.') s.pop_back();
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

bool istIpOderLocalhost(const std::string& host) {
    if (host.empty() || host == "localhost" || host.find(':') != std::string::npos) return true;
    for (char c : host) {
        if ((c < '0' || c > '9') && c != '.') return false;
    }
    return true;
}

std::string uebergeordneteDomain(const std::string& host) {
    const std::size_t punkt = host.find('.');
    if (punkt == std::string::npos) return {};
    const std::string rest = host.substr(punkt + 1);
    return rest.find('.') != std::string::npos ? rest : std::string{};
}

bool passtServerZuKontoApi(const std::string& koopServer, const std::string& kontoApi) {
    const std::string sHost = extrahiereHostKlein(koopServer);
    const std::string aHost = extrahiereHostKlein(kontoApi);
    if (sHost.empty() || aHost.empty()) return false;
    if (sHost == aHost) return true;
    if (istIpOderLocalhost(sHost) || istIpOderLocalhost(aHost)) return false;
    const std::string sParent = uebergeordneteDomain(sHost);
    const std::string aParent = uebergeordneteDomain(aHost);
    if (!sParent.empty() && sParent == aHost) return true;
    if (!aParent.empty() && aParent == sHost) return true;
    return !sParent.empty() && sParent == aParent;
}

} // namespace

// Menü und Debug-Anzeige über dem fertigen Bild (nicht auf Screenshots).
void MenueSchicht::zeichne() {
    menue.beginne();
    // --- Hauptmenü (M5d, Schritt 14) ---
    // Das Fortschritt-Menü öffnet aus Hauptmenü, Pause und Koop-Lobby; es liegt dann allein über dem Bild.
    auto oeffneFortschritt = [&]() {
        if (fortschrittAn) aktualisiereAufgaben(fortschritt, *werte, heute());
        fortschrittOffen = true;
        protokoll.zeile("Fortschritt-Menü geöffnet");
    };
    if (imHauptmenue && ersterStartOffen) {
        // M5d, Schritt 17.5: erst Maus, Sichtfeld und Name, dann das Hauptmenü.
        const ErsterStartErgebnis es = menue.zeichneErsterStart(einstellungen);
        if (es.geaendert) einstellungen.begrenze();
        if (es.fertig) {
            ersterStartOffen = false;
            einstellungen.begrenze();
            sichereEinstellungen();
            if (tonAn) ton.spiele(Klang::MenueKlick);
            protokoll.zeile("Erster Start abgeschlossen: Empfindlichkeit %.2f, Sichtfeld %.0f Grad, Name \"%s\"",
                            einstellungen.mausEmpfindlichkeit, einstellungen.sichtfeld, einstellungen.spielerName.c_str());
        }
    } else if (imHauptmenue && kontoOffen) {
        // M6: Anmelden, Konto erstellen, Offline spielen oder Abmelden.
        KontoMenueDaten kd;
        kd.angemeldet = onlineModus;
        kd.arbeitet = kontoClient.arbeitet();
        kd.beimStart = kontoBeimStart;
        kd.kontoName = kontoClient.benutzerName();
        kd.statusText = Tw(kontoClient.statusText());
        kd.fehler = Tw(kontoClient.fehler());
        kd.apiUrl = einstellungen.kontoApi;
        const KontoMenueErgebnis ke = menue.zeichneKonto(kd);
        // Die Adresse aus dem Fenster gilt; gespeichert wird sie erst nach erfolgreicher Anmeldung (KontoAntworten).
        if (ke.anmelden) kontoClient.anmelden(ke.apiUrl, ke.name, ke.passwort);
        if (ke.registrieren) kontoClient.registriere(ke.apiUrl, ke.name, ke.passwort);
        if (ke.abmelden) {
            kontoClient.abmelden();
            wechselZuOffline();
            kontoOffen = false;
            kontoBeimStart = false;
            meldung = Tw("Abgemeldet – lokaler Offline-Spielstand aktiv");
            meldungFarbe = Color{255, 222, 110, 255};
            meldungBis = laufzeit + 3.5;
        }
        if (ke.offlineSpielen || ke.schliessen) {
            kontoOffen = false;
            kontoBeimStart = false;
            kontoClient.loescheFehler();
        }
    } else if (imHauptmenue && !werkbankOffen && !menueOffen && !klangprobeOffen && !fortschrittOffen && !profilOffen &&
               !koopOverlay && !werkbankBlendetAus &&
               (werkbankNachFahrt < 0 || (hauptmenueBlendetAus && hauptmenueUiAlpha > 0.005f))) {
        const bool blendetGeradeAus = werkbankNachFahrt >= 0 && hauptmenueBlendetAus;
        bool zeichneJetzt = true;
        if (!blendetGeradeAus && hauptmenueEigeneBlende && hauptmenueUiAlpha < 1.0f) {
            // Beim Rückweg von der Werkbank kurz warten, bis die Kamera über die Mitte geschwenkt ist,
            // dann das Hauptmenü weich in ~0,15 s einblenden.
            if (menueKamera.anteil() >= 0.52f || menueKamera.angekommen()) {
                hauptmenueUiAlpha = std::min(1.0f, hauptmenueUiAlpha + uiDt / UI_BLEND_DAUER);
            } else {
                zeichneJetzt = false;
            }
        }
        if (zeichneJetzt) {
            HauptmenueDaten hd;
            hd.werte = werte.get();
            hd.fortschritt = fortschrittAn ? &fortschritt : nullptr;
            hd.waffe = Tw(werte->grundwaffe(spielerLoadout.primaer).name);
            if (fortschrittAn) hd.waffenLevel = waffenLevel(werte->fortschritt, fortschritt.waffe(spielerLoadout.primaer).xp).level;
            hd.online = onlineModus;
            hd.kontoName = kontoClient.benutzerName();
            if (o.testBild == "hauptmenue_online") {
                // Testbild: so sieht die Profilkarte angemeldet aus (ohne Konto und ohne Netz).
                hd.online = true;
                hd.kontoName = "Testspieler";
            }
            hd.aussehen = &bauSpeicher.aussehen;
            hd.profilTexturen = &zeichner.skinVorschauTexturen();
            hd.hardcore = &hardcoreModus;
            hd.gesperrt = blendetGeradeAus;
            hd.ohneEigenesEinblenden = hauptmenueEigeneBlende || blendetGeradeAus;
            // In einem Paket für Freunde steht auch der Stand (Datum der Veröffentlichung) dabei.
            hd.stand = paketVersion.empty()
                           ? std::string(TextFormat("Milly  ·  M6  ·  Netz v%u", static_cast<unsigned>(NETZ_PROTOKOLL_VERSION)))
                           : std::string(TextFormat("Milly  ·  M6  ·  %s  ·  Netz v%u", paketVersion.c_str(),
                                                    static_cast<unsigned>(NETZ_PROTOKOLL_VERSION)));
            // Erst schwenkt die Kamera steiler auf den Taktik-Tisch (~0,35 s), Hauptmenü blendet weich aus (~0,15 s).
            auto oeffneWerkbank = [&](int reiter) {
                if (fortschrittAn && !onlineModus) aktualisiereAufgaben(fortschritt, *werte, heute());
                werkbankLoadout = wirksamesLoadout(spielerLoadout, *werte, sperre);
                werkbankWaffe = werkbankLoadout.primaer;
                werkbankRueckWaffe = werkbankWaffe;
                werkbankAnsicht = WerkbankAnsicht{};
                setzeWerkbankBuehnenModus(werkbankAnsicht, WerkbankBuehnenModus::Loadout, true);
                werkbankNachFahrt = reiter;
                hauptmenueBlendetAus = true;
                hauptmenueEigeneBlende = true;
                werkbankBlendetAus = false;
                if (tonAn && live) ton.spiele(Klang::WerkbankOeffnen);
            };
            if (hauptmenueUiAlpha < 0.999f || blendetGeradeAus) {
                menue.setzeUiDeckkraft(sanft(hauptmenueUiAlpha), !blendetGeradeAus);
            }
            MenueAktion hauptAktion = menue.zeichneHauptmenue(hd);
            if (!blendetGeradeAus && testHauptAktion != MenueAktion::Keine) {
                hauptAktion = testHauptAktion; // ein Testschalter „klickt“ diesen Eintrag
                testHauptAktion = MenueAktion::Keine;
            }
            if (!blendetGeradeAus) {
                switch (hauptAktion) {
                case MenueAktion::Spielen:
                    setzeSandkasten(false);
                    if (onlineModus) {
                        // Online-Solo: cheat-sicherer privater Raum auf dem NAS (startet direkt ohne Lobby).
                        onlineSoloStartet = true;
                        kontoClient.holeSpielTicket(SpielModusWunsch::Solo, false, {}, hardcoreModus);
                        meldung = Tw("Starte Online-Solo auf dem Server …");
                        meldungFarbe = Color{130, 225, 255, 255};
                        meldungBis = laufzeit + 6.0;
                    } else {
                        szenenWechsel = 3;
                    }
                    break;
                case MenueAktion::Schiessstand:
                    setzeSandkasten(false);
                    schiessstandTest = SchiessstandTest{};
                    schiessstandTest.herkunft = SchiessstandHerkunft::Hauptmenue;
                    schiessstandTest.beginnt = true;
                    schiessstandTest.hauptSeite = menue.hauptmenueSeite();
                    szenenWechsel = 1;
                    break;
                case MenueAktion::Sandkasten:
                    setzeSandkasten(true);
                    szenenWechsel = 3; // Normale Wellen-Runde auf dem Industriegelände mit allem frei
                    break;
                case MenueAktion::Koop:
                    koopVerbindenOffen = true;
                    if (onlineModus) kontoClient.frageRaeumeAb();
                    if (echtesSpielen && !o.keinUpdate && !paketVersion.empty()) fordereUpdatePruefungAn(false);
                    break;
                case MenueAktion::Konto:
                    if (onlineModus) {
                        menue.setzeEinstellungenReiter(4);
                        menueOffen = true;
                        if (tonGeraete.empty()) tonGeraete = Ton::ausgabeGeraete();
                    } else {
                        kontoOffen = true;
                        kontoBeimStart = false;
                        kontoClient.loescheFehler();
                    }
                    break;
                case MenueAktion::Profil:
                    profilOffen = true;
                    menue.oeffneProfil(menue.profilReiter());
                    break;
                case MenueAktion::Werkbank: oeffneWerkbank(0); break;
                case MenueAktion::Fortschritt: oeffneFortschritt(); break;
                case MenueAktion::Einstellungen:
                    menueOffen = true;
                    if (tonGeraete.empty()) tonGeraete = Ton::ausgabeGeraete();
                    break;
                case MenueAktion::Beenden: beendenGewuenscht = true; break;
                default: break;
                }
            }
        }
    }
    // --- Pause (Esc im Spiel) ---
    if (pauseOffen && !werkbankOffen && !menueOffen && !klangprobeOffen && !fortschrittOffen) {
        PauseDaten pd;
        pd.koop = echtesKoopImSpiel;
        const WellenZustand& pw = welt->zustand().spiel.wellen;
        pd.rundeLaeuft = *szene == Szene::Wellen && pw.phase != WellenPhase::Ende && pw.phase != WellenPhase::Aus;
        pd.sandkasten = sandkasten && *szene == Szene::Wellen && !koopImSpiel;
        if (*szene == Szene::Wellen) {
            pd.ort = koopImSpiel ? (koop.istSolo() ? "Online-Solo" : "Koop")
                                 : (sandkasten ? Tw("Sandkasten") : Tw("Wellen-Modus (Offline)"));
            if (echtesKoopImSpiel && !koop.raumCode().empty() && koop.raumCode() != "LOKAL" && koop.raumCode() != "SOLO") {
                pd.ort += Tw("  ·  Raum ") + koop.raumCode();
            }
            if (pw.welle >= 1) pd.ort += Tw("  ·  Welle ") + std::to_string(pw.welle);
            if (pw.pausiert) pd.ort += Tw("  ·  Wellen gestoppt");
        } else {
            pd.ort = *szene == Szene::Schiessstand ? (sandkasten ? Tw("Sandkasten (Schießstand)") : Tw("Schießstand")) : Tw("Testmap");
        }
        MenueAktion pauseAktion = menue.zeichnePause(pd);
        if (testPauseAktion != MenueAktion::Keine) {
            pauseAktion = testPauseAktion; // ein Testschalter „klickt“ diesen Eintrag
            testPauseAktion = MenueAktion::Keine;
        }
        switch (pauseAktion) {
        case MenueAktion::Weiter: pauseOffen = false; break;
        case MenueAktion::SandkastenMenue:
            pauseOffen = false;
            sandkastenMenueOffen = true;
            break;
        case MenueAktion::Fortschritt: oeffneFortschritt(); break;
        case MenueAktion::Einstellungen:
            menueOffen = true;
            if (tonGeraete.empty()) tonGeraete = Ton::ausgabeGeraete();
            break;
        case MenueAktion::RundeBeenden:
            pauseOffen = false;
            sandkastenMenueOffen = false;
            if (echtesKoopImSpiel) {
                if (!koop.allesFrei() && !koop.mitKonto()) beendeRunde("Koop verlassen");
                koop.trenne();
                soloPauseGesendet = false;
                if (onlineModus) kontoClient.ladeProfilNeu();
                szenenWechsel = 4;
            } else if (koopImSpiel && koop.istSolo()) {
                soloPauseGesendet = false;
                koop.beendeRundeAufServer();
                if (tonAn) ton.spiele(Klang::AkzentEnde);
                protokoll.zeile("Online-Solo: Runde beendet (Pause-Menü)");
            } else if (welt->spiel() && *szene == Szene::Wellen &&
                       welt->zustand().spiel.wellen.phase != WellenPhase::Aus &&
                       welt->zustand().spiel.wellen.phase != WellenPhase::Ende) {
                welt->spiel()->beendeRundeJetzt();
                welt->aktualisiereZustand();
                vorher = welt->zustand();
                // Sofort buchen (nicht erst im nächsten Takt): Hinter der Auswertung steht die Welt dann still,
                // damit die Gegner nicht weiter auf den lebenden Spieler schießen.
                beendeRunde("Runde beendet (Pause-Menü)");
                fortschrittPhase = welt->zustand().spiel.wellen.phase;
                rundeVonHandBeendet = true;
                if (tonAn) ton.spiele(Klang::AkzentEnde);
                protokoll.zeile("Runde beendet (Pause-Menü, Takt %llu)", static_cast<unsigned long long>(welt->zustand().takt));
            } else {
                // Schießstand, Testmap oder Wellen ohne aktive Phase: direkt ins Hauptmenü.
                szenenWechsel = 4;
            }
            break;
        case MenueAktion::Hauptmenue:
            if (koop.aktiv()) {
                if (!koop.allesFrei() && !koop.mitKonto()) beendeRunde("Koop verlassen");
                koop.trenne();
                soloPauseGesendet = false;
                if (onlineModus) kontoClient.ladeProfilNeu();
            }
            szenenWechsel = 4;
            break;
        case MenueAktion::Beenden: beendenGewuenscht = true; break;
        default: break;
        }
    }
    // --- Sandkasten-Experimentier-Menü (F4 oder aus dem Pause-Menü) ---
    if (sandkastenMenueOffen && sandkasten && istSpiel && *szene == Szene::Wellen && welt->spiel() &&
        !werkbankOffen && !menueOffen && !klangprobeOffen && !fortschrittOffen && !pauseOffen && !auswertungOffen) {
        Spiel& sp = *welt->spiel();
        const SpielZustand& sz = sp.zustand();
        SandkastenDaten sd;
        sd.aktuelleWelle = sz.wellen.welle;
        sd.phase = sz.wellen.phase;
        sd.gegnerLebend = sp.lebendeSoldaten();
        sd.gegnerUebrig = sz.wellen.uebrig;
        sd.wellenPausiert = sp.wellenPausiert();
        sd.unverwundbar = sp.istUnverwundbar();
        const SandkastenErgebnis sk = menue.zeichneSandkasten(sd);
        bool weltAktualisiert = false;
        if (sk.welleStarten > 0) {
            sp.springeZuWelle(sk.welleStarten);
            weltAktualisiert = true;
            meldung = Tw("Sandkasten: Welle ") + std::to_string(sk.welleStarten) + Tw(" gestartet");
            meldungFarbe = Color{255, 222, 110, 255};
            meldungBis = laufzeit + 2.5;
        }
        if (sk.naechsteWelle) {
            sp.ueberspringeWelle();
            weltAktualisiert = true;
            meldung = Tw("Sandkasten: Welle ") + std::to_string(sp.zustand().wellen.welle) + Tw(" gestartet");
            meldungFarbe = Color{255, 222, 110, 255};
            meldungBis = laufzeit + 2.5;
        }
        if (sk.wellenPauseUmschalten) {
            const bool neu = !sp.wellenPausiert();
            sp.setzeWellenPausiert(neu);
            weltAktualisiert = true;
            meldung = neu ? Tw("Sandkasten: Wellen gestoppt") : Tw("Sandkasten: Wellen fortgesetzt");
            meldungFarbe = Color{255, 222, 110, 255};
            meldungBis = laufzeit + 2.5;
        }
        if (sk.gegnerSpawnen >= 0 && sk.gegnerSpawnen < GEGNER_TYPEN) {
            const auto typ = static_cast<GegnerTyp>(sk.gegnerSpawnen);
            const int nr = (typ == GegnerTyp::KommandantVex)
                               ? sp.spawneVexImSandkasten(1, false)
                               : sp.spawneGegnerImSandkasten(typ);
            weltAktualisiert = true;
            if (nr < 0) {
                meldung = (typ == GegnerTyp::KommandantVex)
                              ? Tw("Kommandant VEX ist bereits aktiv")
                              : Tw("Kein freier Platz für weiteren Gegner");
                meldungFarbe = Color{255, 140, 130, 255};
                meldungBis = laufzeit + 2.5;
            }
        }
        if (sk.alleGegnerEntfernen) {
            sp.entferneAlleGegner();
            weltAktualisiert = true;
            meldung = Tw("Sandkasten: Alle Gegner entfernt");
            meldungFarbe = Color{255, 222, 110, 255};
            meldungBis = laufzeit + 2.5;
        }
        if (sk.unverwundbarUmschalten) {
            const bool neu = !sp.istUnverwundbar();
            sp.setzeUnverwundbar(neu);
            meldung = neu ? Tw("Sandkasten: Unverwundbarkeit AN") : Tw("Sandkasten: Unverwundbarkeit AUS");
            meldungFarbe = neu ? Color{110, 215, 255, 255} : Color{255, 222, 110, 255};
            meldungBis = laufzeit + 2.5;
        }
        if (sk.heilenUndPlatten) {
            sp.heileUndPlattenVoll();
            weltAktualisiert = true;
            meldung = Tw("Sandkasten: Gesundheit & Platten voll");
            meldungFarbe = Color{150, 255, 150, 255};
            meldungBis = laufzeit + 2.0;
        }
        if (sk.munitionUndGranaten) {
            sp.fuelleMunitionUndGranaten();
            weltAktualisiert = true;
            meldung = Tw("Sandkasten: Munition & Granaten voll");
            meldungFarbe = Color{150, 255, 150, 255};
            meldungBis = laufzeit + 2.0;
        }
        if (weltAktualisiert) {
            welt->aktualisiereZustand();
            vorher = welt->zustand();
        }
        if (sk.werkbankOeffnen) {
            sandkastenMenueOffen = false;
            auswertungOffen = false;
            werkbankOffen = true;
            menue.oeffneWerkbankFrisch();
            werkbankSeiteVorher = WerkbankSeite::Loadout;
            werkbankAnsicht = WerkbankAnsicht{};
            setzeWerkbankBuehnenModus(werkbankAnsicht, WerkbankBuehnenModus::Loadout, true);
            werkbankBlendetAus = false;
            werkbankUiAlpha = 0.0f;
            if (tonAn && live) ton.spiele(Klang::WerkbankOeffnen);
            werkbankLoadout = wirksamesLoadout(spielerLoadout, *werte, aktiveSperre);
            werkbankWaffe = welt->waffe()->klasse;
            werkbankRueckWaffe = werkbankWaffe;
            protokoll.zeile("Werkbank geöffnet aus Sandkasten-Menü (Takt %llu)",
                            static_cast<unsigned long long>(welt->zustand().takt));
        }
        if (sk.schliessen) sandkastenMenueOffen = false;
    }
    // Der Koop-Reiter steht nur, solange man noch nicht in der Lobby oder im Spiel ist.
    if (((koopVerbindenOffen && koop.phase() == KoopClient::Phase::Aus) ||
         (koop.phase() == KoopClient::Phase::Verbinden && !onlineSoloStartet)) &&
        !menueOffen && !klangprobeOffen && !werkbankOffen && !fortschrittOffen) {
        KoopOnlineDaten onlineDaten;
        onlineDaten.angemeldet = onlineModus;
        onlineDaten.benutzerName = kontoClient.benutzerName();
        onlineDaten.raeumeLaden = kontoClient.raeumeLaden();
        onlineDaten.raeume = kontoClient.offeneRaeume();
        if (o.testBild == "koop_online") {
            // Testbild: die rechte Tafel wie angemeldet, mit zwei ausgedachten Räumen (onlineModus bleibt aus,
            // es geht also nichts ins Netz).
            onlineDaten.angemeldet = true;
            onlineDaten.benutzerName = "Testspieler";
            OffenerRaumInfo frei;
            frei.code = "J9BP";
            frei.hostName = "cs1";
            frei.spieler = 1;
            OffenerRaumInfo laeuft = frei;
            laeuft.code = "R4X9";
            laeuft.hostName = "Ammar";
            laeuft.spieler = 3;
            laeuft.imSpiel = true;
            laeuft.welle = 4;
            laeuft.hardcore = true;
            OffenerRaumInfo voll = frei;
            voll.code = "K7M2";
            voll.hostName = "Freund";
            voll.spieler = MAX_KOOP_SPIELER;
            voll.imSpiel = true;
            voll.welle = 7;
            onlineDaten.raeume = {frei, laeuft, voll};
        }
        const bool verbindeJetzt = koop.phase() == KoopClient::Phase::Verbinden || kontoClient.ticketLaeuft();
        const std::string statusAnzeige = kontoClient.ticketLaeuft() ? Tw("Hole Spiel-Ticket …") : Tw(koop.statusText());
        const KoopVerbindenErgebnis kv = menue.zeichneKoopVerbinden(
            einstellungen, verbindeJetzt, statusAnzeige, Tw(koop.fehler()), imHauptmenue, &onlineDaten);
        if (kv.geaendert) sichereEinstellungen();
        if (kv.raeumeAktualisieren && onlineModus) kontoClient.frageRaeumeAb();
        if (kv.raumErstellen && onlineModus) {
            einstellungen.begrenze();
            sichereEinstellungen();
            kontoClient.holeSpielTicket(SpielModusWunsch::KoopErstellen, kv.raumPrivat, {}, kv.hardcore);
        }
        if (kv.raumBeitreten && onlineModus) {
            einstellungen.begrenze();
            sichereEinstellungen();
            kontoClient.holeSpielTicket(SpielModusWunsch::KoopBeitreten, false, kv.raumCode);
        }
        if (kv.verbinden) {
            einstellungen.begrenze();
            sichereEinstellungen();
            if (onlineModus && passtServerZuKontoApi(einstellungen.koopServer, einstellungen.kontoApi)) {
                kontoClient.holeSpielTicket(SpielModusWunsch::KoopBeitreten);
            } else {
                const Loadout lo = wirksamesLoadout(spielerLoadout, *werte, sperre);
                koop.verbinde(einstellungen.koopServer, static_cast<std::uint16_t>(einstellungen.koopPort),
                              einstellungen.spielerName, lo);
            }
        }
        if (kv.abbrechen) {
            kontoClient.brecheTicketAb();
            koop.trenne();
        }
        if (kv.einzelspieler) {
            kontoClient.brecheTicketAb();
            koop.trenne();
            koopVerbindenOffen = false;
            mausSperrBilder = 3;
            taktGeber.zuruecksetzen();
        }
        if (kv.beenden) beendenGewuenscht = true;
    }
    if (koop.phase() == KoopClient::Phase::Lobby && !koop.istSolo() &&
        !menueOffen && !klangprobeOffen && !werkbankOffen && !werkbankBlendetAus && !fortschrittOffen) {
        KoopLobbyDaten ld;
        ld.lobby = &koop.lobby();
        ld.eigenerPlatz = koop.eigenerPlatz();
        ld.bereit = koop.bereit();
        ld.werte = werte.get();
        ld.profilTexturen = &zeichner.skinVorschauTexturen();
        // Wo die Figuren im Bild stehen (für die Namensschilder darunter).
        const float lobbyBreite = static_cast<float>(GetScreenWidth()), lobbyHoehe = static_cast<float>(GetScreenHeight());
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            float px = 0.0f, py = 0.0f;
            ld.figurImBild[p] = menueSzene && projiziere(bild.kamera, seitenverhaeltnis, lobbyFigurOrt(p), &px, &py);
            ld.figurX[p] = px * lobbyBreite;
            ld.figurY[p] = py * lobbyHoehe;
        }
        ld.figurAbstand = std::fabs(ld.figurX[1] - ld.figurX[0]);
        const KoopLobbyErgebnis kl = menue.zeichneKoopLobby(ld);
        if (kl.bereitWechseln) koop.setzeBereit(!koop.bereit());
        if (kl.hardcoreWechseln) koop.sendeHardcore(!koop.lobby().hardcore);
        if (kl.starten) koop.starteRunde();
        if (testKoopRunde && !testKoopGestartet) {
            // Testbild „koop_runde“: Sobald ein zweiter Spieler in der Lobby ist, startet dieses Spiel die Runde.
            int belegt = 0;
            for (const LobbySpielerInfo& info : koop.lobby().spieler) belegt += info.belegt ? 1 : 0;
            if (belegt >= 2) {
                testKoopGestartet = true;
                koop.starteRunde();
                protokoll.zeile("Koop-Runde: Start gesendet (%d Spieler in der Lobby, nach %.1f s)", belegt, laufzeit);
            }
        }
        if (kl.werkbank) {
            werkbankOffen = true;
            menue.oeffneWerkbankFrisch();
            werkbankSeiteVorher = WerkbankSeite::Loadout;
            werkbankAnsicht = WerkbankAnsicht{};
            setzeWerkbankBuehnenModus(werkbankAnsicht, WerkbankBuehnenModus::Loadout, true);
            werkbankBlendetAus = false;
            werkbankUiAlpha = 0.0f;
            if (tonAn && live) ton.spiele(Klang::WerkbankOeffnen);
            if (fortschrittAn) aktualisiereAufgaben(fortschritt, *werte, heute());
            werkbankLoadout = wirksamesLoadout(spielerLoadout, *werte, aktiveSperre);
            werkbankWaffe = werkbankLoadout.primaer;
            werkbankRueckWaffe = werkbankWaffe;
        }
        if (kl.fortschritt) oeffneFortschritt();
        if (kl.einstellungen) {
            menueOffen = true;
            if (tonGeraete.empty()) tonGeraete = Ton::ausgabeGeraete();
        }
        if (kl.trennen) {
            koop.trenne();
            koopVerbindenOffen = true;
            if (o.hauptmenue && !imHauptmenue) szenenWechsel = 4;
        }
        if (kl.beenden) beendenGewuenscht = true;
    }
    if (auswertungOffen && !werkbankOffen && !menueOffen && !klangprobeOffen && !fortschrittOffen && !koopOverlay) {
        const SpielZustand& sz = welt->zustand().spiel;
        AuswertungDaten daten;
        daten.welle = sz.wellen.welle;
        daten.zeit = sz.wellen.zeit;
        daten.kills = sz.anzeige.kills;
        daten.kopfschuesse = sz.anzeige.kopfschuesse;
        daten.schuesse = sz.wellen.schuesse;
        daten.treffer = sz.wellen.treffer;
        daten.xp = sz.anzeige.xpGesamt;
        daten.besteSerie = sz.anzeige.besteSerie;
        daten.medaillen = sz.anzeige.medaillen;
        daten.werte = werte.get();
        daten.koop = echtesKoopImSpiel;
        daten.zumHauptmenue = o.hauptmenue;
        daten.eigenerName = einstellungen.spielerName;
        daten.team = sz.mitspieler;
        // Spieler-Profil (v15): Profilbilder der Team-Tabelle (im Koop so, wie der Server sie geprüft hat).
        daten.eigenesProfil = bauSpeicher.aussehen;
        if (echtesKoopImSpiel) {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                const LobbySpielerInfo& info = koop.lobby().spieler[static_cast<std::size_t>(p)];
                if (!info.belegt) continue;
                daten.teamProfil[static_cast<std::size_t>(p)] = aussehenAusNetz(*werte, info.aussehen);
                if (p == koop.eigenerPlatz()) daten.eigenesProfil = daten.teamProfil[static_cast<std::size_t>(p)];
            }
        }
        // M5d, Schritt 16.5: Highlights & Auszeichnungen
        daten.laengsterTreffer = sz.anzeige.laengsterTreffer;
        daten.schaden = static_cast<int>(sz.anzeige.schadenSumme + 0.5f);
        daten.eigeneWiederbelebungen = sz.anzeige.wiederbelebungen;
        daten.eigeneVorlagen = sz.anzeige.vorlagen;
        daten.eigeneRetterKills = sz.anzeige.retterKills;
        daten.eigeneExplosionsKills = sz.anzeige.explosionsKills;
        daten.eigeneSpezialistenKills = sz.anzeige.spezialistenKills;
        daten.eigenerErlittenerSchaden = static_cast<int>(sz.anzeige.erlittenerSchaden + 0.5f);
        daten.hardcore = sz.wellen.hardcore;
        if (o.testAuswertung) {
            // Ausgedachte Runde fürs Testbild (passt zu den ausgedachten XP darunter).
            daten.welle = 7;
            daten.zeit = 512.0f;
            daten.kills = 119;
            daten.kopfschuesse = 34;
            daten.schuesse = 742;
            daten.treffer = 389;
            daten.xp = testAuswertungNachher.spielerXp - fortschritt.spielerXp;
            daten.laengsterTreffer = 118.0f;
            daten.schaden = 13480;
            daten.eigeneExplosionsKills = 11;
            daten.eigeneSpezialistenKills = 8;
            daten.eigenerErlittenerSchaden = 420;
            // Ausgedachte Runde (wie die XP darunter): Serie und Medaillen fürs Testbild (M5a, Schritt 6).
            daten.besteSerie = 4;
            daten.medaillen[static_cast<std::size_t>(Medaille::Weitschuss)] = 2;
            daten.medaillen[static_cast<std::size_t>(Medaille::Kopfjaeger)] = 1;
            if (o.testAuswertungKoop) {
                daten.koop = true;
                daten.eigenerName = "Ammar";
                daten.eigeneWiederbelebungen = 3;
                daten.eigeneVorlagen = 6;
                daten.eigeneRetterKills = 2;
                daten.team.clear();
                MitspielerZustand lukas;
                lukas.aktiv = true;
                lukas.platz = 1;
                lukas.name = "Lukas";
                lukas.kills = 96;
                lukas.kopfschuesse = 41;
                lukas.wiederbelebungen = 1;
                lukas.vorlagen = 14;
                lukas.retterKills = 4;
                lukas.explosionsKills = 5;
                lukas.spezialistenKills = 6;
                lukas.schaden = 11920;
                lukas.erlittenerSchaden = 610;
                daten.team.push_back(lukas);
                MitspielerZustand mila;
                mila.aktiv = true;
                mila.platz = 2;
                mila.name = "Mila";
                mila.kills = 88;
                mila.kopfschuesse = 22;
                mila.wiederbelebungen = 2;
                mila.vorlagen = 9;
                mila.retterKills = 1;
                mila.explosionsKills = 16;
                mila.spezialistenKills = 12;
                mila.schaden = 10840;
                mila.erlittenerSchaden = 290;
                daten.team.push_back(mila);
            }
            daten.vorher = &fortschritt;
            daten.nachher = &testAuswertungNachher;
            daten.meldungen = testAuswertungMeldungen;
        } else if (fortschrittAn && !(koopImSpiel && koop.allesFrei())) {
            daten.vorher = &rundenStart;
            daten.nachher = &fortschritt;
            daten.meldungen = rundenMeldungen;
        }
        // „Fast geschafft!“: die zwei Ziele, denen der Spieler jetzt am nächsten ist.
        if (daten.nachher) daten.ziele = naechsteZiele(*daten.nachher, *werte, 2);
        const AuswertungErgebnis ergebnis = menue.zeichneAuswertung(daten);
        if (ergebnis.levelTon && tonAn && live) ton.spiele(Klang::LevelAufstieg);
        if (ergebnis.zurueckZurLobby && echtesKoopImSpiel) {
            koop.zurueckZurLobby();
        }
        if (ergebnis.nochmal) {
            if (koopImSpiel && koop.istSolo()) {
                koop.starteNochmalImSolo();
            } else {
                szenenWechsel = 3;
            }
            auswertungOffen = false;
        }
        if (ergebnis.werkbank) {
            auswertungOffen = false;
            werkbankOffen = true;
            menue.oeffneWerkbankFrisch();
            werkbankSeiteVorher = WerkbankSeite::Loadout;
            werkbankAnsicht = WerkbankAnsicht{};
            setzeWerkbankBuehnenModus(werkbankAnsicht, WerkbankBuehnenModus::Loadout, true);
            werkbankBlendetAus = false;
            werkbankUiAlpha = 0.0f;
            if (tonAn && live) ton.spiele(Klang::WerkbankOeffnen);
            if (fortschrittAn && !onlineModus) aktualisiereAufgaben(fortschritt, *werte, heute());
            werkbankLoadout = wirksamesLoadout(spielerLoadout, *werte, aktiveSperre);
            werkbankWaffe = werkbankLoadout.primaer;
            werkbankRueckWaffe = werkbankWaffe;
        }
        if (ergebnis.beenden) {
            // Über das Hauptmenü gestartet: zurück dorthin (im Koop vorher trennen); sonst endet das Spiel.
            if (o.hauptmenue) {
                if (koop.aktiv()) {
                    if (!koop.allesFrei() && !koop.mitKonto()) beendeRunde("Koop verlassen");
                    koop.trenne();
                    soloPauseGesendet = false;
                    if (onlineModus) kontoClient.ladeProfilNeu();
                }
                szenenWechsel = 4;
            } else {
                beendenGewuenscht = true;
            }
        }
    }
    if (debugAn) {
        std::vector<std::string> zeilen;
        zeilen.push_back(TextFormat("%.0f FPS  (%.2f ms pro Bild)", fpsAnzeige, bildMs));
        zeilen.push_back(TextFormat("Takt %llu, %d Quader",
                                    static_cast<unsigned long long>(welt->zustand().takt),
                                    zeichner.letzteInstanzen()));
        if (istSpiel) {
            const SpielZustand& sz = welt->zustand().spiel;
            const SpielerZustand& sp = sz.spieler;
            zeilen.push_back(TextFormat("Ort %.2f / %.2f / %.2f", sp.ort.x, sp.ort.y, sp.ort.z));
            zeilen.push_back(TextFormat("Tempo %.2f m/s%s%s%s%s",
                                        std::sqrt(sp.bewegt.x * sp.bewegt.x + sp.bewegt.z * sp.bewegt.z),
                                        sp.amBoden ? ", am Boden" : ", in der Luft",
                                        sp.rutscht ? ", rutscht" : "", sp.klettert ? ", klettert" : "",
                                        sp.duckAnteil > 0.5f ? ", geduckt" : ""));
            zeilen.push_back(
                TextFormat("Streuung %.2f Grad, Visier %.0f %%", sz.waffe.streuungGrad, 100.0f * sp.zielAnteil));
            zeilen.push_back(TextFormat("Rückstoß hoch %.2f, seitlich %.2f Grad",
                                        sp.rueckstossNeigung * 180.0f / PI, -sp.rueckstossGier * 180.0f / PI));
            int lebend = 0;
            for (const SoldatZustand& soldat : sz.soldaten) lebend += soldat.lebt ? 1 : 0;
            zeilen.push_back(
                TextFormat("Soldaten: %d von %d leben", lebend, static_cast<int>(sz.soldaten.size())));
            zeilen.push_back(
                TextFormat("Werte-Prüfsumme %016llx", static_cast<unsigned long long>(werte->pruefsumme)));
            zeilen.push_back(TextFormat("Loadout: %s", alsText(*welt->loadout()).c_str()));
            if (fortschrittAn) {
                zeilen.push_back(TextFormat("Spielerlevel %d (%d XP), Spielstand %s",
                                            spielerLevel(werte->fortschritt, fortschritt.spielerXp).level,
                                            fortschritt.spielerXp, o.fortschrittDatei.c_str()));
            } else {
                zeilen.push_back(sandkasten ? "Sandkasten: alles frei" : "Ohne Spielstand (alles frei)");
            }
            zeilen.push_back(TextFormat("Gewicht %.2f kg, Zielzeit %.3f s, Lauftempo %.0f %%",
                                        welt->waffe()->gewichtGesamt, welt->waffe()->zielzeit,
                                        100.0f * welt->waffe()->laufTempoFaktor));
        }
        zeilen.push_back(rohMaus.aktiv() ? "Rohe Mausdaten: aktiv" : "Rohe Mausdaten: NICHT aktiv");
        menue.zeichneDebug(zeilen);
    }
    if (menueOffen) {
        EinstellungenDaten ed;
        ed.werte = werte.get();
        ed.imKoop = echtesKoopImSpiel;
        ed.imLobbyOderSpiel = koop.aktiv() || !imHauptmenue;
        ed.monitorBreite = monitorBreite;
        ed.monitorHoehe = monitorHoehe;
        ed.bildBreite = zeichner.breite();
        ed.bildHoehe = zeichner.hoehe();
        ed.aktivesTonGeraet = tonAn ? ton.status().geraet : std::string();
        ed.tonGeraete = tonGeraete;
        ed.deltaSek = erstesBild ? 0.0 : std::min(bildzeit, 0.1);
        ed.online = onlineModus;
        ed.kontoName = kontoClient.benutzerName();
        ed.nameAendert = kontoClient.nameAendert();
        ed.nameFehler = Tw(kontoClient.nameFehler());
        ed.nameErfolg = Tw(kontoClient.nameErfolg());
        const MenueErgebnis ergebnis = menue.zeichneEinstellungen(einstellungen, ed);
        if (ergebnis.nameAendern && onlineModus) {
            kontoClient.aendereName(ergebnis.neuerName);
        }
        if (ergebnis.abmelden && onlineModus && !koop.aktiv() && imHauptmenue) {
            kontoClient.abmelden();
            wechselZuOffline();
            menueSchliessen = true;
            meldung = Tw("Abgemeldet – lokaler Offline-Spielstand aktiv");
            meldungFarbe = Color{255, 222, 110, 255};
            meldungBis = laufzeit + 3.5;
        }
        if (ergebnis.tonGeraeteNeu) tonGeraete = Ton::ausgabeGeraete();
        if (ergebnis.anzeigeGeaendert || ergebnis.anzeigeZurueck) wendeFensterAn();
        if (ergebnis.tonGeraetGeaendert && tonAn) {
            std::string tonFehler;
            if (ton.wechsleGeraet(einstellungen.tonGeraet, &tonFehler)) {
                protokoll.zeile("Ton-Ausgabegerät gewechselt: \"%s\"", ton.status().geraet.c_str());
            } else {
                protokoll.zeile("FEHLER beim Wechsel des Ausgabegeräts: %s", tonFehler.c_str());
            }
        }
        if (ergebnis.geaendert) {
            SetTargetFPS(einstellungen.fpsLimit);
            if (einstellungen.vsync) SetWindowState(FLAG_VSYNC_HINT);
            else ClearWindowState(FLAG_VSYNC_HINT);
            if (tonAn) {
                ton.setzeLautstaerke(einstellungen.lautstaerke);
                ton.setzeGruppenLautstaerken(einstellungen.lautstaerkeEffekte, einstellungen.lautstaerkeTreffer,
                                             einstellungen.lautstaerkeMusik, einstellungen.lautstaerkeMenue);
            }
            if (welt->spiel()) welt->spiel()->setzeSchadenszahlen(einstellungen.schadenszahlen);
            setzeDiagnoseUploadErlaubt(!o.keinDiagnoseUpload &&
                                       (!o.diagnoseUrl.empty() || (echtesSpielen && einstellungen.diagnoseBerichte)));
            menue.setzeAkzent(einstellungen.akzent);
            // Sprachwechsel wirkt sofort (außer die Sprachdatei wurde per --sprache fest vorgegeben).
            if (o.spracheDatei.empty() && geladeneSprachDatei() != sprachDateiFuer(einstellungen.sprache)) {
                std::string sprachFehler;
                if (!ladeTexte(sprachDateiFuer(einstellungen.sprache), &sprachFehler)) {
                    protokoll.zeile("FEHLER beim Sprachwechsel: %s", sprachFehler.c_str());
                } else {
                    protokoll.zeile("Sprache gewechselt: %s", geladeneSprachDatei().c_str());
                }
            }
            std::string grafikFehler;
            if (!zeichner.aktualisiere(baueZeichnerEinstellung(einstellungen), &grafikFehler)) {
                protokoll.zeile("FEHLER beim Ändern der Grafik-Einstellungen: %s", grafikFehler.c_str());
            }
        }
        if (ergebnis.klangprobe) {
            menueOffen = false;
            klangprobeOffen = true;
            klangprobeHall = hallJetzt;
            klangprobeUmgebung = 0;
            klangprobeMusik = false;
        }
        if (ergebnis.schliessen) menueSchliessen = true;
    }
    if (fortschrittOffen) {
        // Im Sandkasten und im Koop mit „alles frei“ wird nichts gezählt: Dann steht dort nur ein Satz.
        const bool allesFrei = sandkasten || (koop.aktiv() && koop.allesFrei());
        FortschrittMenueDaten fd;
        fd.werte = werte.get();
        fd.fortschritt = fortschrittAn && !allesFrei ? &fortschritt : nullptr;
        fd.sandkasten = allesFrei;
        fd.heute = heute();
        fd.imKoop = koopImSpiel;
        const FortschrittMenueErgebnis fe = menue.zeichneFortschritt(fd);
        if (fe.schliessen) fortschrittSchliessen = true;
    }
    // Spieler-Profil: Profilbild, Banner, Skin und Accessoires wählen. Jede Auswahl wird sofort gespeichert.
    if (profilOffen && !menueOffen && !kontoOffen && !klangprobeOffen) {
        ProfilMenueDaten pd;
        pd.werte = werte.get();
        pd.fortschritt = fortschrittAn ? &fortschritt : nullptr;
        pd.aussehen = &bauSpeicher.aussehen;
        pd.online = onlineModus || o.testBild == "hauptmenue_online";
        pd.name = onlineModus ? kontoClient.benutzerName() : std::string(T("profil.name_offline", "Spieler"));
        pd.texturen = &zeichner.skinVorschauTexturen();
        pd.drehung = &profilDrehung;
        const ProfilMenueErgebnis pe = menue.zeichneProfil(pd);
        if (pe.geaendert && !testlauf && !sandkasten) {
            if (onlineModus) {
                onlineBautenSchmutzig = true; // der Server prüft die Auswahl und schickt sie bereinigt zurück
                onlineBautenSeit = laufzeit;
            } else {
                speichereBauSpeicher(bauSpeicher, o.bautenDatei);
            }
        }
        if (fortschrittAn) {
            for (const std::string& schluessel : pe.gesehen) {
                if (nimmNeu(fortschritt, schluessel)) {
                    neuGeaendert = true;
                    if (onlineModus) gesehenNeuListe.push_back(schluessel);
                }
            }
        }
        if (pe.konto) {
            // Derselbe Weg wie früher der Knopf auf der Konto-Leiste.
            if (onlineModus) {
                menue.setzeEinstellungenReiter(4);
                menueOffen = true;
                if (tonGeraete.empty()) tonGeraete = Ton::ausgabeGeraete();
            } else {
                kontoOffen = true;
                kontoBeimStart = false;
                kontoClient.loescheFehler();
            }
        }
        if (pe.schliessen) profilSchliessen = true;
    }
    if (klangprobeOffen) {
        const KlangprobeErgebnis kp = menue.zeichneKlangprobe(ton, einstellungen, hallJetzt, klangprobeUmgebung, klangprobeMusik);
        if (kp.geaendert && tonAn) {
            ton.setzeLautstaerke(einstellungen.lautstaerke);
            ton.setzeGruppenLautstaerken(einstellungen.lautstaerkeEffekte, einstellungen.lautstaerkeTreffer,
                                         einstellungen.lautstaerkeMusik, einstellungen.lautstaerkeMenue);
        }
        if (kp.hallOverride >= 0.0f) klangprobeHall = kp.hallOverride;
        if (kp.umgebungOverride >= 0) klangprobeUmgebung = kp.umgebungOverride;
        if (kp.musikVorschau >= 0) klangprobeMusik = kp.musikVorschau == 1;
        if (kp.schliessen) {
            klangprobeOffen = false;
            klangprobeMusik = false;
            klangprobeUmgebung = 0;
            menueOffen = true;
        }
    }
    if (menueOffen || klangprobeOffen || fortschrittOffen || profilOffen || koopVerbindenOffen || kontoOffen) {
        werkbankBlendetAus = false;
        hauptmenueBlendetAus = false;
        hauptmenueUiAlpha = 1.0f;
    }
    const bool werkbankZeichnen =
        werkbankOffen ||
        (werkbankBlendetAus && werkbankUiAlpha > 0.005f && (imHauptmenue || lobbyPhase) &&
         !menueOffen && !klangprobeOffen && !fortschrittOffen && !koopVerbindenOffen && !kontoOffen);
    if (werkbankZeichnen) {
        const bool nurAusblenden = !werkbankOffen;
        WerkbankDaten daten;
        daten.werte = werte.get();
        daten.loadout = &werkbankLoadout;
        daten.waffe = &werkbankWaffe;
        daten.speicher = &bauSpeicher;
        daten.ansicht = &werkbankAnsicht;
        daten.imSchiessstand = *szene == Szene::Schiessstand;
        daten.imWellenModus = *szene == Szene::Wellen;
        daten.fortschritt = aktiveSperre;
        daten.sandkasten = sandkasten || (koop.aktiv() && koop.allesFrei());
        daten.nurAnzeige = nurAusblenden;
        daten.skinVorschauen = &zeichner.skinVorschauTexturen();
        daten.tasten = &einstellungen.tasten;
        // Wo liegen die Slots der Waffe gerade auf dem Bildschirm?
        const float schirmBreite = static_cast<float>(GetScreenWidth()), schirmHoehe = static_cast<float>(GetScreenHeight());
        {
            const WerkbankProjektion proj = projiziereWerkbankSlots(
                *werte, werkbankLoadout.bauVon(werkbankWaffe), werkbankAnsicht, werkbankWaffe, schirmBreite, schirmHoehe);
            for (int i = 0; i < SLOT_ANZAHL; ++i) {
                daten.slotSichtbar[i] = proj.slots[static_cast<std::size_t>(i)].sichtbar;
                daten.slotX[i] = proj.slots[static_cast<std::size_t>(i)].bildX;
                daten.slotY[i] = proj.slots[static_cast<std::size_t>(i)].bildY;
            }
            daten.waffeMitteY = proj.hatWaffenRahmen ? proj.waffeMitteY : daten.slotY[static_cast<int>(Slot::Kosmetik)];
        }
        daten.merkeOrte = !nurAusblenden && o.testWerkbankOrte;
        daten.vomHauptmenue = imHauptmenue;
        daten.platzhalterWaffen = o.testVieleWaffen ? 8 : 0;
        daten.testVorschauTeil = o.testWerkbankVorschau;
        if (!nurAusblenden && o.testVieleWaffen && menueTest) menue.machLoeschenScharf(1); // Testbild: so sieht der scharfe Mülleimer aus
        daten.testKnopf = imHauptmenue && !koop.aktiv();
        if (!nurAusblenden) {
            // Die Einbau-Bewegung klingt in einer Drittelsekunde ab.
            werkbankAnsicht.einbau = std::max(0.0f, werkbankAnsicht.einbau - std::min(GetFrameTime(), 0.05f) / 0.32f);
        }
        if (werkbankUiAlpha < 0.999f || nurAusblenden) {
            menue.setzeUiDeckkraft(sanft(werkbankUiAlpha), !nurAusblenden);
        }
        const WerkbankErgebnis ergebnis = menue.zeichneWerkbank(daten);
        if (!nurAusblenden) {
            werkbankVorschauAktiv = ergebnis.vorschauAktiv;
            werkbankVorschauSlot = ergebnis.vorschauSlot;
            werkbankVorschauTeil = ergebnis.vorschauTeil;
            werkbankVorschauWaffeAktiv = ergebnis.vorschauWaffeAktiv;
            werkbankVorschauWaffe = ergebnis.vorschauWaffe;
            if (ergebnis.eingebaut) {
                // Kurze Einbau-Bewegung mit Klick (M5d, Schritt 16.3).
                werkbankAnsicht.einbau = 1.0f;
                werkbankAnsicht.einbauSlot = ergebnis.eingebautSlot;
                if (tonAn && live) ton.spiele(Klang::DurchladenVor, nullptr, 0.55f, 1.15f);
            }
            if (fortschrittAn && aktiveSperre == &fortschritt) {
                for (const std::string& schluessel : ergebnis.gesehen) {
                    if (nimmNeu(fortschritt, schluessel)) {
                        neuGeaendert = true;
                        if (onlineModus) gesehenNeuListe.push_back(schluessel);
                    }
                }
            }
            if ((ergebnis.schiessstandTest || testSchiessstandKlick) && imHauptmenue && !koop.aktiv()) {
                testSchiessstandKlick = false;
                schiessstandTest = SchiessstandTest{};
                schiessstandTest.herkunft = SchiessstandHerkunft::Werkbank;
                schiessstandTest.aktiv = true;
                schiessstandTest.beginnt = true;
                schiessstandTest.waffe = werkbankWaffe;
                schiessstandTest.slot = menue.werkbankSlot();
                schiessstandTest.reiter = menue.werkbankReiter();
                schiessstandTest.seite = menue.werkbankSeite();
                schiessstandTest.wechslerPlatz = menue.werkbankWechslerPlatz();
                schiessstandTest.anhaengerModus = menue.werkbankAnhaengerModus();
                schiessstandTest.ansicht = werkbankAnsicht;
                schiessstandTest.ansicht.einbau = 0.0f;
                szenenWechsel = 1;
                protokoll.zeile("Im Schießstand testen: Waffe %s, Slot %s, Reiter %d, Drehung %.3f, Kippen %.3f, Zoom %.3f",
                                waffenKennung(werkbankWaffe), slotKennung(static_cast<Slot>(schiessstandTest.slot)), schiessstandTest.reiter,
                                static_cast<double>(werkbankAnsicht.drehung), static_cast<double>(werkbankAnsicht.kippen),
                                static_cast<double>(werkbankAnsicht.zoom));
            }
            if (o.testWerkbankOrte) {
                // Für Tests mit echten Eingaben: aufschreiben, wo man klicken kann (nur bei Änderungen).
                std::string orte;
                for (const WerkbankDaten::Ort& ort : daten.orte) {
                    orte += TextFormat("%s %d %d\n", ort.name.c_str(), static_cast<int>(ort.x), static_cast<int>(ort.y));
                }
                if (orte != werkbankOrteText) {
                    werkbankOrteText = orte;
                    std::ofstream(ausgabe + "/werkbank_orte.txt", std::ios::binary) << orte;
                }
            }
            if (ergebnis.speicherGeaendert && !testlauf && !sandkasten && !(koop.aktiv() && koop.allesFrei())) {
                if (onlineModus) {
                    if (ergebnis.speicherGeloescht || ergebnis.speicherHinzugefuegt) {
                        kontoClient.speichereBautenAsync(bauSpeicher);
                        onlineBautenSchmutzig = false;
                    } else {
                        onlineBautenSchmutzig = true;
                        onlineBautenSeit = laufzeit;
                    }
                } else {
                    speichereBauSpeicher(bauSpeicher, o.bautenDatei);
                }
                if (ergebnis.speicherGeloescht || ergebnis.speicherHinzugefuegt) {
                    meldung = ergebnis.speicherGeloescht ? Tw("Loadout gelöscht") : Tw("Neues Loadout erstellt");
                    meldungFarbe = ergebnis.speicherGeloescht ? Color{255, 170, 150, 255} : Color{150, 255, 150, 255};
                    meldungBis = laufzeit + 2.0;
                }
            }
            if (ergebnis.schliessen) werkbankSchliessen = true;
            if (ergebnis.schiessstand) szenenWechsel = 1;
            if (ergebnis.testmap) szenenWechsel = 2;
            if (ergebnis.wellen) szenenWechsel = 3;
            if (ergebnis.beenden) beendenGewuenscht = true;
        }
    }
    menue.ende();
    // Überfahr- und Klick-Ton für alle Menüs (in der Klangprobe nicht: Dort hört man die Klänge selbst an).
    {
        const MenueKlaenge mk = menue.nehmeKlaenge();
        if (tonAn && live && !klangprobeOffen) {
            if (mk.klick) ton.spiele(Klang::MenueKlick);
            else if (mk.ueberfahren) ton.spiele(Klang::MenueHover);
        }
    }
}

} // namespace milly::haupt_intern
