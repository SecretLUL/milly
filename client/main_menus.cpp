// Hauptprogramm der Darstellung: alle Menüs über dem fertigen Bild –
// erster Start, Hauptmenü, Pause, Sandkasten, Koop, Lobby, Auswertung, Debug, Einstellungen,
// Fortschritt, Profil, Klangprobe, Konto und Werkbank.
#include "client/main_internal.h"

#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/hud.h"
#include "client/keys.h"
#include "client/options.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/settings.h"
#include "client/text.h"
#include "client/update_start.h"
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

void oeffneFortschrittMenue(AppZustand& a) {
    if (a.fortschrittAn) aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
    a.ui.fortschrittOffen = true;
    a.protokoll.zeile("Fortschritt-Menü geöffnet");
}

void oeffneEinstellungenMenue(AppZustand& a) {
    a.ui.menueOffen = true;
    if (a.tonGeraete.empty()) a.tonGeraete = Ton::ausgabeGeraete();
}

void oeffneKontoOderReiter(AppZustand& a) {
    if (a.online.aktiv) {
        a.menue->setzeEinstellungenReiter(4);
        oeffneEinstellungenMenue(a);
    } else {
        a.online.kontoOffen = true;
        a.online.kontoBeimStart = false;
        a.kontoClient->loescheFehler();
    }
}

void zeichneStartUndHauptmenue(AppZustand& a, FrameKontext& f) {
    if (a.ui.imHauptmenue && a.ui.ersterStartOffen) {
        // M5d, Schritt 17.5: erst Maus, Sichtfeld und Name, dann das Hauptmenü.
        const ErsterStartErgebnis es = a.menue->zeichneErsterStart(a.einstellungen);
        if (es.geaendert) a.einstellungen.begrenze();
        if (es.fertig) {
            a.ui.ersterStartOffen = false;
            a.einstellungen.begrenze();
            a.sichereEinstellungen();
            if (a.tonAn) a.ton->spiele(Klang::MenueKlick);
            a.protokoll.zeile("Erster Start abgeschlossen: Empfindlichkeit %.2f, Sichtfeld %.0f Grad, Name \"%s\"",
                              a.einstellungen.mausEmpfindlichkeit, a.einstellungen.sichtfeld, a.einstellungen.spielerName.c_str());
        }
        return;
    }

    if (a.ui.imHauptmenue && a.online.kontoOffen) {
        // M6: Anmelden, Konto erstellen, Offline spielen oder Abmelden.
        KontoMenueDaten kd;
        kd.angemeldet = a.online.aktiv;
        kd.arbeitet = a.kontoClient->arbeitet();
        kd.beimStart = a.online.kontoBeimStart;
        kd.kontoName = a.kontoClient->benutzerName();
        kd.statusText = Tw(a.kontoClient->statusText());
        kd.fehler = Tw(a.kontoClient->fehler());
        kd.apiUrl = a.einstellungen.kontoApi;
        const KontoMenueErgebnis ke = a.menue->zeichneKonto(kd);
        // Die Adresse aus dem Fenster gilt; gespeichert wird sie erst nach erfolgreicher Anmeldung (holeKontoAntworten).
        if (ke.anmelden) a.kontoClient->anmelden(ke.apiUrl, ke.name, ke.passwort);
        if (ke.registrieren) a.kontoClient->registriere(ke.apiUrl, ke.name, ke.passwort);
        if (ke.abmelden) {
            a.kontoClient->abmelden();
            a.wechselZuOffline();
            a.online.kontoOffen = false;
            a.online.kontoBeimStart = false;
            a.ui.meldung = Tw("Abgemeldet – lokaler Offline-Spielstand aktiv");
            a.ui.meldungFarbe = Color{255, 222, 110, 255};
            a.ui.meldungBis = f.laufzeit + 3.5;
        }
        if (ke.offlineSpielen || ke.schliessen) {
            a.online.kontoOffen = false;
            a.online.kontoBeimStart = false;
            a.kontoClient->loescheFehler();
        }
        return;
    }

    if (!(a.ui.imHauptmenue && !a.wb.offen && !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.ui.fortschrittOffen &&
          !a.ui.profilOffen && !f.koopOverlay && !a.wb.blendetAus &&
          (a.ui.werkbankNachFahrt < 0 || (a.ui.hauptmenueBlendetAus && a.ui.hauptmenueUiAlpha > 0.005f)))) {
        return;
    }

    const bool blendetGeradeAus = a.ui.werkbankNachFahrt >= 0 && a.ui.hauptmenueBlendetAus;
    bool zeichneJetzt = true;
    if (!blendetGeradeAus && a.ui.hauptmenueEigeneBlende && a.ui.hauptmenueUiAlpha < 1.0f) {
        // Beim Rückweg von der Werkbank kurz warten, bis die Kamera über die Mitte geschwenkt ist,
        // dann das Hauptmenü weich in ~0,15 s einblenden.
        if (a.ui.menueKamera.anteil() >= 0.52f || a.ui.menueKamera.angekommen()) {
            a.ui.hauptmenueUiAlpha = std::min(1.0f, a.ui.hauptmenueUiAlpha + f.uiDt / UI_BLEND_DAUER);
        } else {
            zeichneJetzt = false;
        }
    }
    if (!zeichneJetzt) return;

    HauptmenueDaten hd;
    hd.werte = a.werte.get();
    hd.fortschritt = a.fortschrittAn ? &a.fortschritt : nullptr;
    hd.waffe = Tw(a.werte->grundwaffe(a.spielerLoadout.primaer).name);
    if (a.fortschrittAn) hd.waffenLevel = waffenLevel(a.werte->fortschritt, a.fortschritt.waffe(a.spielerLoadout.primaer).xp).level;
    hd.online = a.online.aktiv;
    hd.kontoName = a.kontoClient->benutzerName();
    if (a.o.testBild == "main_menu_online") {
        // Testbild: so sieht die Profilkarte angemeldet aus (ohne Konto und ohne Netz).
        hd.online = true;
        hd.kontoName = "Testspieler";
    }
    hd.aussehen = &a.bauSpeicher.aussehen;
    hd.profilTexturen = &a.zeichner->skinVorschauTexturen();
    hd.hardcore = &a.hardcoreModus;
    hd.gesperrt = blendetGeradeAus;
    hd.ohneEigenesEinblenden = a.ui.hauptmenueEigeneBlende || blendetGeradeAus;
    // In einem Paket für Freunde steht auch der Stand (Datum der Veröffentlichung) dabei.
    hd.stand = a.paketVersion.empty()
                   ? std::string(TextFormat(Tw("Milly  ·  M6  ·  Netz v%u"), static_cast<unsigned>(NETZ_PROTOKOLL_VERSION)))
                   : std::string(TextFormat(Tw("Milly  ·  M6  ·  %s  ·  Netz v%u"), a.paketVersion.c_str(),
                                            static_cast<unsigned>(NETZ_PROTOKOLL_VERSION)));
    // Erst schwenkt die Kamera steiler auf den Taktik-Tisch (~0,35 s), Hauptmenü blendet weich aus (~0,15 s).
    auto oeffneWerkbank = [&](int reiter) {
        if (a.fortschrittAn && !a.online.aktiv) aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
        a.wb.loadout = wirksamesLoadout(a.spielerLoadout, *a.werte, a.sperre);
        a.wb.waffe = a.wb.loadout.primaer;
        a.wb.rueckWaffe = a.wb.waffe;
        a.wb.ansicht = WerkbankAnsicht{};
        setzeWerkbankBuehnenModus(a.wb.ansicht, WerkbankBuehnenModus::Loadout, true);
        a.ui.werkbankNachFahrt = reiter;
        a.ui.hauptmenueBlendetAus = true;
        a.ui.hauptmenueEigeneBlende = true;
        a.wb.blendetAus = false;
        if (a.tonAn && a.live) a.ton->spiele(Klang::WerkbankOeffnen);
    };
    if (a.ui.hauptmenueUiAlpha < 0.999f || blendetGeradeAus) {
        a.menue->setzeUiDeckkraft(sanft(a.ui.hauptmenueUiAlpha), !blendetGeradeAus);
    }
    MenueAktion hauptAktion = a.menue->zeichneHauptmenue(hd);
    if (!blendetGeradeAus && a.test.testHauptAktion != MenueAktion::Keine) {
        hauptAktion = a.test.testHauptAktion; // ein Testschalter „klickt“ diesen Eintrag
        a.test.testHauptAktion = MenueAktion::Keine;
    }
    if (blendetGeradeAus) return;

    switch (hauptAktion) {
    case MenueAktion::Spielen:
        a.setzeSandkasten(false);
        if (a.online.aktiv) {
            // Online-Solo: cheat-sicherer privater Raum auf dem NAS (startet direkt ohne Lobby).
            a.online.soloStartet = true;
            a.kontoClient->holeSpielTicket(SpielModusWunsch::Solo, false, {}, a.hardcoreModus);
            a.ui.meldung = Tw("Starte Online-Solo auf dem Server …");
            a.ui.meldungFarbe = Color{130, 225, 255, 255};
            a.ui.meldungBis = f.laufzeit + 6.0;
        } else {
            a.szenenWechsel = 3;
        }
        break;
    case MenueAktion::Schiessstand:
        a.setzeSandkasten(false);
        a.wb.schiessstandTest = SchiessstandTest{};
        a.wb.schiessstandTest.herkunft = SchiessstandHerkunft::Hauptmenue;
        a.wb.schiessstandTest.beginnt = true;
        a.wb.schiessstandTest.hauptSeite = a.menue->hauptmenueSeite();
        a.szenenWechsel = 1;
        break;
    case MenueAktion::Sandkasten:
        a.setzeSandkasten(true);
        a.szenenWechsel = 3; // Normale Wellen-Runde auf dem Industriegelände mit allem frei
        break;
    case MenueAktion::Koop:
        a.ui.koopVerbindenOffen = true;
        if (a.online.aktiv) a.kontoClient->frageRaeumeAb();
        if (a.echtesSpielen && !a.o.keinUpdate && !a.paketVersion.empty()) fordereUpdatePruefungAn(false);
        break;
    case MenueAktion::Konto: oeffneKontoOderReiter(a); break;
    case MenueAktion::Profil:
        a.ui.profilOffen = true;
        a.menue->oeffneProfil(a.menue->profilReiter());
        break;
    case MenueAktion::Werkbank: oeffneWerkbank(0); break;
    case MenueAktion::Fortschritt: oeffneFortschrittMenue(a); break;
    case MenueAktion::Einstellungen: oeffneEinstellungenMenue(a); break;
    case MenueAktion::Beenden: f.beendenGewuenscht = true; break;
    default: break;
    }
}

void zeichnePauseMenue(AppZustand& a, FrameKontext& f) {
    if (!(a.ui.pauseOffen && !a.wb.offen && !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.ui.fortschrittOffen)) return;

    PauseDaten pd;
    pd.koop = f.echtesKoopImSpiel;
    const WellenZustand& pw = a.welt->zustand().spiel.wellen;
    pd.rundeLaeuft = *a.szene == Szene::Wellen && pw.phase != WellenPhase::Ende && pw.phase != WellenPhase::Aus;
    pd.sandkasten = a.sandkasten && *a.szene == Szene::Wellen && !f.koopImSpiel;
    if (*a.szene == Szene::Wellen) {
        pd.ort = f.koopImSpiel ? (a.koop->istSolo() ? "Online-Solo" : "Koop")
                               : (a.sandkasten ? Tw("Sandkasten") : Tw("Wellen-Modus (Offline)"));
        if (f.echtesKoopImSpiel && !a.koop->raumCode().empty() && a.koop->raumCode() != "LOKAL" && a.koop->raumCode() != "SOLO") {
            pd.ort += Tw("  ·  Raum ") + a.koop->raumCode();
        }
        if (pw.welle >= 1) pd.ort += Tw("  ·  Welle ") + std::to_string(pw.welle);
        if (pw.pausiert) pd.ort += Tw("  ·  Wellen gestoppt");
    } else {
        pd.ort = *a.szene == Szene::Schiessstand ? (a.sandkasten ? Tw("Sandkasten (Schießstand)") : Tw("Schießstand")) : Tw("Testmap");
    }
    MenueAktion pauseAktion = a.menue->zeichnePause(pd);
    if (a.test.testPauseAktion != MenueAktion::Keine) {
        pauseAktion = a.test.testPauseAktion; // ein Testschalter „klickt“ diesen Eintrag
        a.test.testPauseAktion = MenueAktion::Keine;
    }
    switch (pauseAktion) {
    case MenueAktion::Weiter: a.ui.pauseOffen = false; break;
    case MenueAktion::SandkastenMenue:
        a.ui.pauseOffen = false;
        a.ui.sandkastenMenueOffen = true;
        break;
    case MenueAktion::Fortschritt: oeffneFortschrittMenue(a); break;
    case MenueAktion::Einstellungen: oeffneEinstellungenMenue(a); break;
    case MenueAktion::RundeBeenden:
        a.ui.pauseOffen = false;
        a.ui.sandkastenMenueOffen = false;
        if (f.echtesKoopImSpiel) {
            if (!a.koop->allesFrei() && !a.koop->mitKonto()) a.beendeRunde("Koop verlassen");
            a.koop->trenne();
            a.online.soloPauseGesendet = false;
            if (a.online.aktiv) a.kontoClient->ladeProfilNeu();
            a.szenenWechsel = 4;
        } else if (f.koopImSpiel && a.koop->istSolo()) {
            a.online.soloPauseGesendet = false;
            a.koop->beendeRundeAufServer();
            if (a.tonAn) a.ton->spiele(Klang::AkzentEnde);
            a.protokoll.zeile("Online-Solo: Runde beendet (Pause-Menü)");
        } else if (a.welt->spiel() && *a.szene == Szene::Wellen &&
                   a.welt->zustand().spiel.wellen.phase != WellenPhase::Aus &&
                   a.welt->zustand().spiel.wellen.phase != WellenPhase::Ende) {
            a.welt->spiel()->beendeRundeJetzt();
            a.welt->aktualisiereZustand();
            a.vorher = a.welt->zustand();
            // Sofort buchen (nicht erst im nächsten Takt): Hinter der Auswertung steht die Welt dann still,
            // damit die Gegner nicht weiter auf den lebenden Spieler schießen.
            a.beendeRunde("Runde beendet (Pause-Menü)");
            a.fortschrittPhase = a.welt->zustand().spiel.wellen.phase;
            a.ui.rundeVonHandBeendet = true;
            if (a.tonAn) a.ton->spiele(Klang::AkzentEnde);
            a.protokoll.zeile("Runde beendet (Pause-Menü, Takt %llu)", static_cast<unsigned long long>(a.welt->zustand().takt));
        } else {
            // Schießstand, Testmap oder Wellen ohne aktive Phase: direkt ins Hauptmenü.
            a.szenenWechsel = 4;
        }
        break;
    case MenueAktion::Hauptmenue:
        if (a.koop->aktiv()) {
            if (!a.koop->allesFrei() && !a.koop->mitKonto()) a.beendeRunde("Koop verlassen");
            a.koop->trenne();
            a.online.soloPauseGesendet = false;
            if (a.online.aktiv) a.kontoClient->ladeProfilNeu();
        }
        a.szenenWechsel = 4;
        break;
    case MenueAktion::Beenden: f.beendenGewuenscht = true; break;
    default: break;
    }
}

void zeichneSandkastenMenue(AppZustand& a, const FrameKontext& f) {
    if (!(a.ui.sandkastenMenueOffen && a.sandkasten && a.istSpiel && *a.szene == Szene::Wellen && a.welt->spiel() &&
          !a.wb.offen && !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.ui.fortschrittOffen && !a.ui.pauseOffen &&
          !a.ui.auswertungOffen)) {
        return;
    }
    Spiel& sp = *a.welt->spiel();
    const SpielZustand& sz = sp.zustand();
    SandkastenDaten sd;
    sd.aktuelleWelle = sz.wellen.welle;
    sd.phase = sz.wellen.phase;
    sd.gegnerLebend = sp.lebendeSoldaten();
    sd.gegnerUebrig = sz.wellen.uebrig;
    sd.wellenPausiert = sp.wellenPausiert();
    sd.unverwundbar = sp.istUnverwundbar();
    const SandkastenErgebnis sk = a.menue->zeichneSandkasten(sd);
    bool weltAktualisiert = false;
    if (sk.welleStarten > 0) {
        sp.springeZuWelle(sk.welleStarten);
        weltAktualisiert = true;
        a.ui.meldung = Tw("Sandkasten: Welle ") + std::to_string(sk.welleStarten) + Tw(" gestartet");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = f.laufzeit + 2.5;
    }
    if (sk.naechsteWelle) {
        sp.ueberspringeWelle();
        weltAktualisiert = true;
        a.ui.meldung = Tw("Sandkasten: Welle ") + std::to_string(sp.zustand().wellen.welle) + Tw(" gestartet");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = f.laufzeit + 2.5;
    }
    if (sk.wellenPauseUmschalten) {
        const bool neu = !sp.wellenPausiert();
        sp.setzeWellenPausiert(neu);
        weltAktualisiert = true;
        a.ui.meldung = neu ? Tw("Sandkasten: Wellen gestoppt") : Tw("Sandkasten: Wellen fortgesetzt");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = f.laufzeit + 2.5;
    }
    if (sk.gegnerSpawnen >= 0 && sk.gegnerSpawnen < GEGNER_TYPEN) {
        const auto typ = static_cast<GegnerTyp>(sk.gegnerSpawnen);
        const int nr = (typ == GegnerTyp::KommandantVex)
                           ? sp.spawneVexImSandkasten(1, false)
                           : sp.spawneGegnerImSandkasten(typ);
        weltAktualisiert = true;
        if (nr < 0) {
            a.ui.meldung = (typ == GegnerTyp::KommandantVex)
                               ? Tw("Kommandant VEX ist bereits aktiv")
                               : Tw("Kein freier Platz für weiteren Gegner");
            a.ui.meldungFarbe = Color{255, 140, 130, 255};
            a.ui.meldungBis = f.laufzeit + 2.5;
        }
    }
    if (sk.alleGegnerEntfernen) {
        sp.entferneAlleGegner();
        weltAktualisiert = true;
        a.ui.meldung = Tw("Sandkasten: Alle Gegner entfernt");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = f.laufzeit + 2.5;
    }
    if (sk.unverwundbarUmschalten) {
        const bool neu = !sp.istUnverwundbar();
        sp.setzeUnverwundbar(neu);
        a.ui.meldung = neu ? Tw("Sandkasten: Unverwundbarkeit AN") : Tw("Sandkasten: Unverwundbarkeit AUS");
        a.ui.meldungFarbe = neu ? Color{110, 215, 255, 255} : Color{255, 222, 110, 255};
        a.ui.meldungBis = f.laufzeit + 2.5;
    }
    if (sk.heilenUndPlatten) {
        sp.heileUndPlattenVoll();
        weltAktualisiert = true;
        a.ui.meldung = Tw("Sandkasten: Gesundheit & Platten voll");
        a.ui.meldungFarbe = Color{150, 255, 150, 255};
        a.ui.meldungBis = f.laufzeit + 2.0;
    }
    if (sk.munitionUndGranaten) {
        sp.fuelleMunitionUndGranaten();
        weltAktualisiert = true;
        a.ui.meldung = Tw("Sandkasten: Munition & Granaten voll");
        a.ui.meldungFarbe = Color{150, 255, 150, 255};
        a.ui.meldungBis = f.laufzeit + 2.0;
    }
    if (weltAktualisiert) {
        a.welt->aktualisiereZustand();
        a.vorher = a.welt->zustand();
    }
    if (sk.werkbankOeffnen) {
        a.ui.sandkastenMenueOffen = false;
        a.ui.auswertungOffen = false;
        a.wb.offen = true;
        a.menue->oeffneWerkbankFrisch();
        a.wb.seiteVorher = WerkbankSeite::Loadout;
        a.wb.ansicht = WerkbankAnsicht{};
        setzeWerkbankBuehnenModus(a.wb.ansicht, WerkbankBuehnenModus::Loadout, true);
        a.wb.blendetAus = false;
        a.wb.uiAlpha = 0.0f;
        if (a.tonAn && a.live) a.ton->spiele(Klang::WerkbankOeffnen);
        a.wb.loadout = wirksamesLoadout(a.spielerLoadout, *a.werte, f.aktiveSperre);
        a.wb.waffe = a.welt->waffe()->klasse;
        a.wb.rueckWaffe = a.wb.waffe;
        a.protokoll.zeile("Werkbank geöffnet aus Sandkasten-Menü (Takt %llu)",
                          static_cast<unsigned long long>(a.welt->zustand().takt));
    }
    if (sk.schliessen) a.ui.sandkastenMenueOffen = false;
}

void zeichneKoopVerbindenMenue(AppZustand& a, FrameKontext& f) {
    if (!(((a.ui.koopVerbindenOffen && a.koop->phase() == KoopClient::Phase::Aus) ||
           (a.koop->phase() == KoopClient::Phase::Verbinden && !a.online.soloStartet)) &&
          !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.wb.offen && !a.ui.fortschrittOffen)) {
        return;
    }
    KoopOnlineDaten onlineDaten;
    onlineDaten.angemeldet = a.online.aktiv;
    onlineDaten.benutzerName = a.kontoClient->benutzerName();
    onlineDaten.raeumeLaden = a.kontoClient->raeumeLaden();
    onlineDaten.raeume = a.kontoClient->offeneRaeume();
    if (a.o.testBild == "coop_online") {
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
    const bool verbindeJetzt = a.koop->phase() == KoopClient::Phase::Verbinden || a.kontoClient->ticketLaeuft();
    const std::string statusAnzeige = a.kontoClient->ticketLaeuft() ? Tw("Hole Spiel-Ticket …") : Tw(a.koop->statusText());
    const KoopVerbindenErgebnis kv = a.menue->zeichneKoopVerbinden(
        a.einstellungen, verbindeJetzt, statusAnzeige, Tw(a.koop->fehler()), a.ui.imHauptmenue, &onlineDaten);
    if (kv.geaendert) a.sichereEinstellungen();
    if (kv.raeumeAktualisieren && a.online.aktiv) a.kontoClient->frageRaeumeAb();
    if (kv.raumErstellen && a.online.aktiv) {
        a.einstellungen.begrenze();
        a.sichereEinstellungen();
        a.kontoClient->holeSpielTicket(SpielModusWunsch::KoopErstellen, kv.raumPrivat, {}, kv.hardcore);
    }
    if (kv.raumBeitreten && a.online.aktiv) {
        a.einstellungen.begrenze();
        a.sichereEinstellungen();
        a.kontoClient->holeSpielTicket(SpielModusWunsch::KoopBeitreten, false, kv.raumCode);
    }
    if (kv.verbinden) {
        a.einstellungen.begrenze();
        a.sichereEinstellungen();
        if (a.online.aktiv && passtServerZuKontoApi(a.einstellungen.koopServer, a.einstellungen.kontoApi)) {
            a.kontoClient->holeSpielTicket(SpielModusWunsch::KoopBeitreten);
        } else {
            const Loadout lo = wirksamesLoadout(a.spielerLoadout, *a.werte, a.sperre);
            a.koop->verbinde(a.einstellungen.koopServer, static_cast<std::uint16_t>(a.einstellungen.koopPort),
                             a.einstellungen.spielerName, lo);
        }
    }
    if (kv.abbrechen) {
        a.kontoClient->brecheTicketAb();
        a.koop->trenne();
    }
    if (kv.einzelspieler) {
        a.kontoClient->brecheTicketAb();
        a.koop->trenne();
        a.ui.koopVerbindenOffen = false;
        a.mausSperrBilder = 3;
        a.taktGeber.zuruecksetzen();
    }
    if (kv.beenden) f.beendenGewuenscht = true;
}

void zeichneKoopLobbyMenue(AppZustand& a, FrameKontext& f) {
    if (!(a.koop->phase() == KoopClient::Phase::Lobby && !a.koop->istSolo() &&
          !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.wb.offen && !a.wb.blendetAus && !a.ui.fortschrittOffen)) {
        return;
    }
    KoopLobbyDaten ld;
    ld.lobby = &a.koop->lobby();
    ld.eigenerPlatz = a.koop->eigenerPlatz();
    ld.bereit = a.koop->bereit();
    ld.werte = a.werte.get();
    ld.profilTexturen = &a.zeichner->skinVorschauTexturen();
    // Wo die Figuren im Bild stehen (für die Namensschilder darunter).
    const float lobbyBreite = static_cast<float>(GetScreenWidth()), lobbyHoehe = static_cast<float>(GetScreenHeight());
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        float px = 0.0f, py = 0.0f;
        ld.figurImBild[p] = f.menueSzene && projiziere(a.bild.kamera, a.seitenverhaeltnis, lobbyFigurOrt(p), &px, &py);
        ld.figurX[p] = px * lobbyBreite;
        ld.figurY[p] = py * lobbyHoehe;
    }
    ld.figurAbstand = std::fabs(ld.figurX[1] - ld.figurX[0]);
    const KoopLobbyErgebnis kl = a.menue->zeichneKoopLobby(ld);
    if (kl.bereitWechseln) a.koop->setzeBereit(!a.koop->bereit());
    if (kl.hardcoreWechseln) a.koop->sendeHardcore(!a.koop->lobby().hardcore);
    if (kl.starten) a.koop->starteRunde();
    if (a.test.testKoopRunde && !a.test.testKoopGestartet) {
        // Testbild „koop_runde“: Sobald ein zweiter Spieler in der Lobby ist, startet dieses Spiel die Runde.
        int belegt = 0;
        for (const LobbySpielerInfo& info : a.koop->lobby().spieler) belegt += info.belegt ? 1 : 0;
        if (belegt >= 2) {
            a.test.testKoopGestartet = true;
            a.koop->starteRunde();
            a.protokoll.zeile("Koop-Runde: Start gesendet (%d Spieler in der Lobby, nach %.1f s)", belegt, f.laufzeit);
        }
    }
    if (kl.werkbank) {
        a.wb.offen = true;
        a.menue->oeffneWerkbankFrisch();
        a.wb.seiteVorher = WerkbankSeite::Loadout;
        a.wb.ansicht = WerkbankAnsicht{};
        setzeWerkbankBuehnenModus(a.wb.ansicht, WerkbankBuehnenModus::Loadout, true);
        a.wb.blendetAus = false;
        a.wb.uiAlpha = 0.0f;
        if (a.tonAn && a.live) a.ton->spiele(Klang::WerkbankOeffnen);
        if (a.fortschrittAn) aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
        a.wb.loadout = wirksamesLoadout(a.spielerLoadout, *a.werte, f.aktiveSperre);
        a.wb.waffe = a.wb.loadout.primaer;
        a.wb.rueckWaffe = a.wb.waffe;
    }
    if (kl.fortschritt) oeffneFortschrittMenue(a);
    if (kl.einstellungen) oeffneEinstellungenMenue(a);
    if (kl.trennen) {
        a.koop->trenne();
        a.ui.koopVerbindenOffen = true;
        if (a.o.hauptmenue && !a.ui.imHauptmenue) a.szenenWechsel = 4;
    }
    if (kl.beenden) f.beendenGewuenscht = true;
}

void zeichneAuswertungMenue(AppZustand& a, FrameKontext& f) {
    if (!(a.ui.auswertungOffen && !a.wb.offen && !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.ui.fortschrittOffen &&
          !f.koopOverlay)) {
        return;
    }
    const SpielZustand& sz = a.welt->zustand().spiel;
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
    daten.werte = a.werte.get();
    daten.koop = f.echtesKoopImSpiel;
    daten.zumHauptmenue = a.o.hauptmenue;
    daten.eigenerName = a.einstellungen.spielerName;
    daten.team = sz.mitspieler;
    // Spieler-Profil (v15): Profilbilder der Team-Tabelle (im Koop so, wie der Server sie geprüft hat).
    daten.eigenesProfil = a.bauSpeicher.aussehen;
    if (f.echtesKoopImSpiel) {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            const LobbySpielerInfo& info = a.koop->lobby().spieler[static_cast<std::size_t>(p)];
            if (!info.belegt) continue;
            daten.teamProfil[static_cast<std::size_t>(p)] = aussehenAusNetz(*a.werte, info.aussehen);
            if (p == a.koop->eigenerPlatz()) daten.eigenesProfil = daten.teamProfil[static_cast<std::size_t>(p)];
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
    if (a.o.testAuswertung) {
        // Ausgedachte Runde fürs Testbild (passt zu den ausgedachten XP darunter).
        daten.welle = 7;
        daten.zeit = 512.0f;
        daten.kills = 119;
        daten.kopfschuesse = 34;
        daten.schuesse = 742;
        daten.treffer = 389;
        daten.xp = a.test.testAuswertungNachher.spielerXp - a.fortschritt.spielerXp;
        daten.laengsterTreffer = 118.0f;
        daten.schaden = 13480;
        daten.eigeneExplosionsKills = 11;
        daten.eigeneSpezialistenKills = 8;
        daten.eigenerErlittenerSchaden = 420;
        // Ausgedachte Runde (wie die XP darunter): Serie und Medaillen fürs Testbild (M5a, Schritt 6).
        daten.besteSerie = 4;
        daten.medaillen[static_cast<std::size_t>(Medaille::Weitschuss)] = 2;
        daten.medaillen[static_cast<std::size_t>(Medaille::Kopfjaeger)] = 1;
        if (a.o.testAuswertungKoop) {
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
        daten.vorher = &a.fortschritt;
        daten.nachher = &a.test.testAuswertungNachher;
        daten.meldungen = a.test.testAuswertungMeldungen;
    } else if (a.fortschrittAn && !(f.koopImSpiel && a.koop->allesFrei())) {
        daten.vorher = &a.rundenStart;
        daten.nachher = &a.fortschritt;
        daten.meldungen = a.rundenMeldungen;
    }
    // „Fast geschafft!“: die zwei Ziele, denen der Spieler jetzt am nächsten ist.
    if (daten.nachher) daten.ziele = naechsteZiele(*daten.nachher, *a.werte, 2);
    const AuswertungErgebnis ergebnis = a.menue->zeichneAuswertung(daten);
    if (ergebnis.levelTon && a.tonAn && a.live) a.ton->spiele(Klang::LevelAufstieg);
    if (ergebnis.zurueckZurLobby && f.echtesKoopImSpiel) {
        a.koop->zurueckZurLobby();
    }
    if (ergebnis.nochmal) {
        if (f.koopImSpiel && a.koop->istSolo()) {
            a.koop->starteNochmalImSolo();
        } else {
            a.szenenWechsel = 3;
        }
        a.ui.auswertungOffen = false;
    }
    if (ergebnis.werkbank) {
        a.ui.auswertungOffen = false;
        a.wb.offen = true;
        a.menue->oeffneWerkbankFrisch();
        a.wb.seiteVorher = WerkbankSeite::Loadout;
        a.wb.ansicht = WerkbankAnsicht{};
        setzeWerkbankBuehnenModus(a.wb.ansicht, WerkbankBuehnenModus::Loadout, true);
        a.wb.blendetAus = false;
        a.wb.uiAlpha = 0.0f;
        if (a.tonAn && a.live) a.ton->spiele(Klang::WerkbankOeffnen);
        if (a.fortschrittAn && !a.online.aktiv) aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
        a.wb.loadout = wirksamesLoadout(a.spielerLoadout, *a.werte, f.aktiveSperre);
        a.wb.waffe = a.wb.loadout.primaer;
        a.wb.rueckWaffe = a.wb.waffe;
    }
    if (ergebnis.beenden) {
        // Über das Hauptmenü gestartet: zurück dorthin (im Koop vorher trennen); sonst endet das Spiel.
        if (a.o.hauptmenue) {
            if (a.koop->aktiv()) {
                if (!a.koop->allesFrei() && !a.koop->mitKonto()) a.beendeRunde("Koop verlassen");
                a.koop->trenne();
                a.online.soloPauseGesendet = false;
                if (a.online.aktiv) a.kontoClient->ladeProfilNeu();
            }
            a.szenenWechsel = 4;
        } else {
            f.beendenGewuenscht = true;
        }
    }
}

void zeichneDebugOverlay(AppZustand& a) {
    if (!a.ui.debugAn) return;
    std::vector<std::string> zeilen;
    zeilen.push_back(TextFormat("%.0f FPS  (%.2f ms pro Bild)", a.stats.fpsAnzeige, a.stats.bildMs));
    zeilen.push_back(TextFormat("Takt %llu, %d Quader",
                                static_cast<unsigned long long>(a.welt->zustand().takt),
                                a.zeichner->letzteInstanzen()));
    if (a.istSpiel) {
        const SpielZustand& sz = a.welt->zustand().spiel;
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
            TextFormat("Werte-Prüfsumme %016llx", static_cast<unsigned long long>(a.werte->pruefsumme)));
        zeilen.push_back(TextFormat("Loadout: %s", alsText(*a.welt->loadout()).c_str()));
        if (a.fortschrittAn) {
            zeilen.push_back(TextFormat("Spielerlevel %d (%d XP), Spielstand %s",
                                        spielerLevel(a.werte->fortschritt, a.fortschritt.spielerXp).level,
                                        a.fortschritt.spielerXp, a.o.fortschrittDatei.c_str()));
        } else {
            zeilen.push_back(a.sandkasten ? "Sandkasten: alles frei" : "Ohne Spielstand (alles frei)");
        }
        zeilen.push_back(TextFormat("Gewicht %.2f kg, Zielzeit %.3f s, Lauftempo %.0f %%",
                                    a.welt->waffe()->gewichtGesamt, a.welt->waffe()->zielzeit,
                                    100.0f * a.welt->waffe()->laufTempoFaktor));
    }
    zeilen.push_back(a.rohMaus.aktiv() ? "Rohe Mausdaten: aktiv" : "Rohe Mausdaten: NICHT aktiv");
    a.menue->zeichneDebug(zeilen);
}

void zeichneEinstellungenMenue(AppZustand& a, FrameKontext& f) {
    if (!a.ui.menueOffen) return;
    EinstellungenDaten ed;
    ed.werte = a.werte.get();
    ed.imKoop = f.echtesKoopImSpiel;
    ed.imLobbyOderSpiel = a.koop->aktiv() || !a.ui.imHauptmenue;
    ed.monitorBreite = a.monitorBreite;
    ed.monitorHoehe = a.monitorHoehe;
    ed.bildBreite = a.zeichner->breite();
    ed.bildHoehe = a.zeichner->hoehe();
    ed.aktivesTonGeraet = a.tonAn ? a.ton->status().geraet : std::string();
    ed.tonGeraete = a.tonGeraete;
    ed.deltaSek = a.erstesBild ? 0.0 : std::min(f.bildzeit, 0.1);
    ed.online = a.online.aktiv;
    ed.kontoName = a.kontoClient->benutzerName();
    ed.nameAendert = a.kontoClient->nameAendert();
    ed.nameFehler = Tw(a.kontoClient->nameFehler());
    ed.nameErfolg = Tw(a.kontoClient->nameErfolg());
    const MenueErgebnis ergebnis = a.menue->zeichneEinstellungen(a.einstellungen, ed);
    if (ergebnis.nameAendern && a.online.aktiv) {
        a.kontoClient->aendereName(ergebnis.neuerName);
    }
    if (ergebnis.abmelden && a.online.aktiv && !a.koop->aktiv() && a.ui.imHauptmenue) {
        a.kontoClient->abmelden();
        a.wechselZuOffline();
        f.menueSchliessen = true;
        a.ui.meldung = Tw("Abgemeldet – lokaler Offline-Spielstand aktiv");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = f.laufzeit + 3.5;
    }
    if (ergebnis.tonGeraeteNeu) a.tonGeraete = Ton::ausgabeGeraete();
    if (ergebnis.anzeigeGeaendert || ergebnis.anzeigeZurueck) a.wendeFensterAn();
    if (ergebnis.tonGeraetGeaendert && a.tonAn) {
        std::string tonFehler;
        if (a.ton->wechsleGeraet(a.einstellungen.tonGeraet, &tonFehler)) {
            a.protokoll.zeile("Ton-Ausgabegerät gewechselt: \"%s\"", a.ton->status().geraet.c_str());
        } else {
            a.protokoll.zeile("FEHLER beim Wechsel des Ausgabegeräts: %s", tonFehler.c_str());
        }
    }
    if (ergebnis.geaendert) {
        SetTargetFPS(a.einstellungen.fpsLimit);
        if (a.einstellungen.vsync) SetWindowState(FLAG_VSYNC_HINT);
        else ClearWindowState(FLAG_VSYNC_HINT);
        if (a.tonAn) {
            a.ton->setzeLautstaerke(a.einstellungen.lautstaerke);
            a.ton->setzeGruppenLautstaerken(a.einstellungen.lautstaerkeEffekte, a.einstellungen.lautstaerkeTreffer,
                                            a.einstellungen.lautstaerkeMusik, a.einstellungen.lautstaerkeMenue);
        }
        if (a.welt->spiel()) a.welt->spiel()->setzeSchadenszahlen(a.einstellungen.schadenszahlen);
        setzeDiagnoseUploadErlaubt(!a.o.keinDiagnoseUpload &&
                                   (!a.o.diagnoseUrl.empty() || (a.echtesSpielen && a.einstellungen.diagnoseBerichte)));
        a.menue->setzeAkzent(a.einstellungen.akzent);
        // Sprachwechsel wirkt sofort (außer die Sprachdatei wurde per --sprache fest vorgegeben).
        if (a.o.spracheDatei.empty() && geladeneSprachDatei() != sprachDateiFuer(a.einstellungen.sprache)) {
            std::string sprachFehler;
            if (!ladeTexte(sprachDateiFuer(a.einstellungen.sprache), &sprachFehler)) {
                a.protokoll.zeile("FEHLER beim Sprachwechsel: %s", sprachFehler.c_str());
            } else {
                a.protokoll.zeile("Sprache gewechselt: %s", geladeneSprachDatei().c_str());
            }
        }
        std::string grafikFehler;
        if (!a.zeichner->aktualisiere(a.baueZeichnerEinstellung(a.einstellungen), &grafikFehler)) {
            a.protokoll.zeile("FEHLER beim Ändern der Grafik-Einstellungen: %s", grafikFehler.c_str());
        }
    }
    if (ergebnis.klangprobe) {
        a.ui.menueOffen = false;
        a.ui.klangprobeOffen = true;
        a.ui.klangprobeHall = a.hallJetzt;
        a.ui.klangprobeUmgebung = 0;
        a.ui.klangprobeMusik = false;
    }
    if (ergebnis.schliessen) f.menueSchliessen = true;
}

void zeichneFortschrittMenue(AppZustand& a, FrameKontext& f) {
    if (!a.ui.fortschrittOffen) return;
    // Im Sandkasten und im Koop mit „alles frei“ wird nichts gezählt: Dann steht dort nur ein Satz.
    const bool allesFrei = a.sandkasten || (a.koop->aktiv() && a.koop->allesFrei());
    FortschrittMenueDaten fd;
    fd.werte = a.werte.get();
    fd.fortschritt = a.fortschrittAn && !allesFrei ? &a.fortschritt : nullptr;
    fd.sandkasten = allesFrei;
    fd.heute = a.heute();
    fd.imKoop = f.koopImSpiel;
    const FortschrittMenueErgebnis fe = a.menue->zeichneFortschritt(fd);
    if (fe.schliessen) f.fortschrittSchliessen = true;
}

void zeichneProfilMenue(AppZustand& a, FrameKontext& f) {
    // Spieler-Profil: Profilbild, Banner, Skin und Accessoires wählen. Jede Auswahl wird sofort gespeichert.
    if (!(a.ui.profilOffen && !a.ui.menueOffen && !a.online.kontoOffen && !a.ui.klangprobeOffen)) return;
    ProfilMenueDaten pd;
    pd.werte = a.werte.get();
    pd.fortschritt = a.fortschrittAn ? &a.fortschritt : nullptr;
    pd.aussehen = &a.bauSpeicher.aussehen;
    pd.online = a.online.aktiv || a.o.testBild == "main_menu_online";
    pd.name = a.online.aktiv ? a.kontoClient->benutzerName() : std::string(T("profil.name_offline", "Spieler"));
    pd.texturen = &a.zeichner->skinVorschauTexturen();
    pd.drehung = &a.ui.profilDrehung;
    const ProfilMenueErgebnis pe = a.menue->zeichneProfil(pd);
    if (pe.geaendert && !a.test.testlauf && !a.sandkasten) {
        if (a.online.aktiv) {
            a.online.bautenSchmutzig = true; // der Server prüft die Auswahl und schickt sie bereinigt zurück
            a.online.bautenSeit = f.laufzeit;
        } else {
            speichereBauSpeicher(a.bauSpeicher, a.o.bautenDatei);
        }
    }
    if (a.fortschrittAn) {
        for (const std::string& schluessel : pe.gesehen) {
            if (nimmNeu(a.fortschritt, schluessel)) {
                a.wb.neuGeaendert = true;
                if (a.online.aktiv) a.online.gesehenNeuListe.push_back(schluessel);
            }
        }
    }
    if (pe.konto) oeffneKontoOderReiter(a);
    if (pe.schliessen) f.profilSchliessen = true;
}

void zeichneKlangprobeMenue(AppZustand& a) {
    if (!a.ui.klangprobeOffen) return;
    const KlangprobeErgebnis kp =
        a.menue->zeichneKlangprobe(*a.ton, a.einstellungen, a.hallJetzt, a.ui.klangprobeUmgebung, a.ui.klangprobeMusik);
    if (kp.geaendert && a.tonAn) {
        a.ton->setzeLautstaerke(a.einstellungen.lautstaerke);
        a.ton->setzeGruppenLautstaerken(a.einstellungen.lautstaerkeEffekte, a.einstellungen.lautstaerkeTreffer,
                                        a.einstellungen.lautstaerkeMusik, a.einstellungen.lautstaerkeMenue);
    }
    if (kp.hallOverride >= 0.0f) a.ui.klangprobeHall = kp.hallOverride;
    if (kp.umgebungOverride >= 0) a.ui.klangprobeUmgebung = kp.umgebungOverride;
    if (kp.musikVorschau >= 0) a.ui.klangprobeMusik = kp.musikVorschau == 1;
    if (kp.schliessen) {
        a.ui.klangprobeOffen = false;
        a.ui.klangprobeMusik = false;
        a.ui.klangprobeUmgebung = 0;
        a.ui.menueOffen = true;
    }
}

void zeichneWerkbankMenue(AppZustand& a, FrameKontext& f) {
    if (a.ui.menueOffen || a.ui.klangprobeOffen || a.ui.fortschrittOffen || a.ui.profilOffen ||
        a.ui.koopVerbindenOffen || a.online.kontoOffen) {
        a.wb.blendetAus = false;
        a.ui.hauptmenueBlendetAus = false;
        a.ui.hauptmenueUiAlpha = 1.0f;
    }
    const bool werkbankZeichnen =
        a.wb.offen ||
        (a.wb.blendetAus && a.wb.uiAlpha > 0.005f && (a.ui.imHauptmenue || f.lobbyPhase) &&
         !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.ui.fortschrittOffen && !a.ui.koopVerbindenOffen &&
         !a.online.kontoOffen);
    if (!werkbankZeichnen) return;

    const bool nurAusblenden = !a.wb.offen;
    WerkbankDaten daten;
    daten.werte = a.werte.get();
    daten.loadout = &a.wb.loadout;
    daten.waffe = &a.wb.waffe;
    daten.speicher = &a.bauSpeicher;
    daten.ansicht = &a.wb.ansicht;
    daten.imSchiessstand = *a.szene == Szene::Schiessstand;
    daten.imWellenModus = *a.szene == Szene::Wellen;
    daten.fortschritt = f.aktiveSperre;
    daten.sandkasten = a.sandkasten || (a.koop->aktiv() && a.koop->allesFrei());
    daten.nurAnzeige = nurAusblenden;
    daten.skinVorschauen = &a.zeichner->skinVorschauTexturen();
    daten.tasten = &a.einstellungen.tasten;
    // Wo liegen die Slots der Waffe gerade auf dem Bildschirm?
    const float schirmBreite = static_cast<float>(GetScreenWidth()), schirmHoehe = static_cast<float>(GetScreenHeight());
    {
        const WerkbankProjektion proj = projiziereWerkbankSlots(
            *a.werte, a.wb.loadout.bauVon(a.wb.waffe), a.wb.ansicht, a.wb.waffe, schirmBreite, schirmHoehe);
        for (int i = 0; i < SLOT_ANZAHL; ++i) {
            daten.slotSichtbar[i] = proj.slots[static_cast<std::size_t>(i)].sichtbar;
            daten.slotX[i] = proj.slots[static_cast<std::size_t>(i)].bildX;
            daten.slotY[i] = proj.slots[static_cast<std::size_t>(i)].bildY;
        }
        daten.waffeMitteY = proj.hatWaffenRahmen ? proj.waffeMitteY : daten.slotY[static_cast<int>(Slot::Kosmetik)];
    }
    daten.merkeOrte = !nurAusblenden && a.o.testWerkbankOrte;
    daten.vomHauptmenue = a.ui.imHauptmenue;
    daten.platzhalterWaffen = a.o.testVieleWaffen ? 8 : 0;
    daten.testVorschauTeil = a.o.testWerkbankVorschau;
    if (!nurAusblenden && a.o.testVieleWaffen && a.test.menueTest) a.menue->machLoeschenScharf(1); // Testbild: so sieht der scharfe Mülleimer aus
    daten.testKnopf = a.ui.imHauptmenue && !a.koop->aktiv();
    if (!nurAusblenden) {
        // Die Einbau-Bewegung klingt in einer Drittelsekunde ab.
        a.wb.ansicht.einbau = std::max(0.0f, a.wb.ansicht.einbau - std::min(GetFrameTime(), 0.05f) / 0.32f);
    }
    if (a.wb.uiAlpha < 0.999f || nurAusblenden) {
        a.menue->setzeUiDeckkraft(sanft(a.wb.uiAlpha), !nurAusblenden);
    }
    const WerkbankErgebnis ergebnis = a.menue->zeichneWerkbank(daten);
    if (nurAusblenden) return;

    a.wb.vorschauAktiv = ergebnis.vorschauAktiv;
    a.wb.vorschauSlot = ergebnis.vorschauSlot;
    a.wb.vorschauTeil = ergebnis.vorschauTeil;
    a.wb.vorschauWaffeAktiv = ergebnis.vorschauWaffeAktiv;
    a.wb.vorschauWaffe = ergebnis.vorschauWaffe;
    if (ergebnis.eingebaut) {
        // Kurze Einbau-Bewegung mit Klick (M5d, Schritt 16.3).
        a.wb.ansicht.einbau = 1.0f;
        a.wb.ansicht.einbauSlot = ergebnis.eingebautSlot;
        if (a.tonAn && a.live) a.ton->spiele(Klang::DurchladenVor, nullptr, 0.55f, 1.15f);
    }
    if (a.fortschrittAn && f.aktiveSperre == &a.fortschritt) {
        for (const std::string& schluessel : ergebnis.gesehen) {
            if (nimmNeu(a.fortschritt, schluessel)) {
                a.wb.neuGeaendert = true;
                if (a.online.aktiv) a.online.gesehenNeuListe.push_back(schluessel);
            }
        }
    }
    if ((ergebnis.schiessstandTest || a.test.testSchiessstandKlick) && a.ui.imHauptmenue && !a.koop->aktiv()) {
        a.test.testSchiessstandKlick = false;
        a.wb.schiessstandTest = SchiessstandTest{};
        a.wb.schiessstandTest.herkunft = SchiessstandHerkunft::Werkbank;
        a.wb.schiessstandTest.aktiv = true;
        a.wb.schiessstandTest.beginnt = true;
        a.wb.schiessstandTest.waffe = a.wb.waffe;
        a.wb.schiessstandTest.slot = a.menue->werkbankSlot();
        a.wb.schiessstandTest.reiter = a.menue->werkbankReiter();
        a.wb.schiessstandTest.seite = a.menue->werkbankSeite();
        a.wb.schiessstandTest.wechslerPlatz = a.menue->werkbankWechslerPlatz();
        a.wb.schiessstandTest.anhaengerModus = a.menue->werkbankAnhaengerModus();
        a.wb.schiessstandTest.ansicht = a.wb.ansicht;
        a.wb.schiessstandTest.ansicht.einbau = 0.0f;
        a.szenenWechsel = 1;
        a.protokoll.zeile("Im Schießstand testen: Waffe %s, Slot %s, Reiter %d, Drehung %.3f, Kippen %.3f, Zoom %.3f",
                          waffenKennung(a.wb.waffe), slotKennung(static_cast<Slot>(a.wb.schiessstandTest.slot)),
                          a.wb.schiessstandTest.reiter, static_cast<double>(a.wb.ansicht.drehung),
                          static_cast<double>(a.wb.ansicht.kippen), static_cast<double>(a.wb.ansicht.zoom));
    }
    if (a.o.testWerkbankOrte) {
        // Für Tests mit echten Eingaben: aufschreiben, wo man klicken kann (nur bei Änderungen).
        std::string orte;
        for (const WerkbankDaten::Ort& ort : daten.orte) {
            orte += TextFormat("%s %d %d\n", ort.name.c_str(), static_cast<int>(ort.x), static_cast<int>(ort.y));
        }
        if (orte != a.wb.orteText) {
            a.wb.orteText = orte;
            std::ofstream(a.ausgabe + "/workbench_regions.txt", std::ios::binary) << orte;
        }
    }
    if (ergebnis.speicherGeaendert && !a.test.testlauf && !a.sandkasten && !(a.koop->aktiv() && a.koop->allesFrei())) {
        if (a.online.aktiv) {
            if (ergebnis.speicherGeloescht || ergebnis.speicherHinzugefuegt) {
                a.kontoClient->speichereBautenAsync(a.bauSpeicher);
                a.online.bautenSchmutzig = false;
            } else {
                a.online.bautenSchmutzig = true;
                a.online.bautenSeit = f.laufzeit;
            }
        } else {
            speichereBauSpeicher(a.bauSpeicher, a.o.bautenDatei);
        }
        if (ergebnis.speicherGeloescht || ergebnis.speicherHinzugefuegt) {
            a.ui.meldung = ergebnis.speicherGeloescht ? Tw("Loadout gelöscht") : Tw("Neues Loadout erstellt");
            a.ui.meldungFarbe = ergebnis.speicherGeloescht ? Color{255, 170, 150, 255} : Color{150, 255, 150, 255};
            a.ui.meldungBis = f.laufzeit + 2.0;
        }
    }
    if (ergebnis.schliessen) f.werkbankSchliessen = true;
    if (ergebnis.schiessstand) a.szenenWechsel = 1;
    if (ergebnis.testmap) a.szenenWechsel = 2;
    if (ergebnis.wellen) a.szenenWechsel = 3;
    if (ergebnis.beenden) f.beendenGewuenscht = true;
}

} // namespace

// Menü und Debug-Anzeige über dem fertigen Bild (nicht auf Screenshots).
void zeichneMenueSchicht(AppZustand& a, FrameKontext& f) {
    a.menue->beginne();
    zeichneStartUndHauptmenue(a, f);
    zeichnePauseMenue(a, f);
    zeichneSandkastenMenue(a, f);
    zeichneKoopVerbindenMenue(a, f);
    zeichneKoopLobbyMenue(a, f);
    zeichneAuswertungMenue(a, f);
    zeichneDebugOverlay(a);
    zeichneEinstellungenMenue(a, f);
    zeichneFortschrittMenue(a, f);
    zeichneProfilMenue(a, f);
    zeichneKlangprobeMenue(a);
    zeichneWerkbankMenue(a, f);
    a.menue->ende();

    // Überfahr- und Klick-Ton für alle Menüs (in der Klangprobe nicht: Dort hört man die Klänge selbst an).
    const MenueKlaenge mk = a.menue->nehmeKlaenge();
    if (a.tonAn && a.live && !a.ui.klangprobeOffen) {
        if (mk.klick) a.ton->spiele(Klang::MenueKlick);
        else if (mk.ueberfahren) a.ton->spiele(Klang::MenueHover);
    }
}

} // namespace milly::haupt_intern
