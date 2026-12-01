#include "client/coop_client.h"

#include "client/update_start.h"
#include "core/game.h"
#include "core/tick.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

inline constexpr double INTERP_VERZOEGERUNG = 0.055; // 55 ms (~1,65 Snapshots bei 30 Hz)

float mischeWinkelKurz(float a, float b, float t) {
    float diff = std::fmod(b - a + PI, 2.0f * PI);
    if (diff < 0.0f) diff += 2.0f * PI;
    diff -= PI;
    return a + diff * t;
}

float mischeAnteilVorwaerts(float a, float b, float t) {
    if (a <= 0.0f && b <= 0.0f) return 0.0f;
    if (b >= a) return a + (b - a) * t;
    if (a > 0.5f && b <= 0.001f) {
        const float v = a + (1.0f - a) * t;
        return v >= 0.995f ? 0.0f : v;
    }
    return b;
}

// Ereignisse, die der Client bei der eigenen Vorhersage schon direkt bei 0 ms lokal auslöst
// (deshalb bei eigenem Spieler-Platz vom Server nicht nochmal doppelt abspielen).
bool istLokalVorhergesagtesEreignis(EreignisArt art) {
    switch (art) {
    case EreignisArt::Schuss:
    case EreignisArt::SchussGedaempft:
    case EreignisArt::SchrotSchuss:
    case EreignisArt::GranatAbschuss:
    case EreignisArt::LeerKlick:
    case EreignisArt::NachladenStart:
    case EreignisArt::NachladenEnde:
    case EreignisArt::Durchladen:
    case EreignisArt::Pumpen:
    case EreignisArt::PatroneRein:
    case EreignisArt::WaffeZiehen:
    case EreignisArt::FeuermodusWechsel:
    case EreignisArt::UnterlaufWechsel:
    case EreignisArt::ZweibeinAuf:
    case EreignisArt::Schritt:
    case EreignisArt::SchrittMetall:
    case EreignisArt::Sprung:
    case EreignisArt::Landung:
    case EreignisArt::RutschenStart:
    case EreignisArt::Klettern:
    case EreignisArt::AtemAnhalten:
    case EreignisArt::AtemAus:
    // Welle 2 juggernaut: Minigun lokal vorhergesagt (0 ms)
    case EreignisArt::MinigunAnlauf:
    case EreignisArt::MinigunSchuss:
    case EreignisArt::MinigunAuslauf:
    case EreignisArt::MinigunLeer:
    // Spezial-Magazin Abschluss lokal vorhergesagt (verhindert doppelten Klang beim Koop-Client)
    case EreignisArt::SpezialMagazinGeladen:
        return true;
    default:
        return false;
    }
}

} // namespace

bool KoopClient::verbinde(const std::string& adresse, std::uint16_t port, const std::string& name, const Loadout& loadout,
                          const std::string& ticket) {
    trenne();
    adresse_ = adresse;
    port_ = port;
    name_ = name.empty() ? "Spieler" : name;
    loadoutText_ = alsTextMitgenommen(loadout); // nur die mitgenommenen Waffen: bleibt kurz genug für die Pakete
    ticket_ = ticket;
    fehler_.clear();
    statusText_ = "Verbinde mit " + adresse + ":" + std::to_string(port) + " ...";
    std::string f;
    if (!netz_.verbinde(adresse, port, &f)) {
        fehler_ = f;
        statusText_.clear();
        phase_ = Phase::Aus;
        return false;
    }
    phase_ = Phase::Verbinden;
    return true;
}

void KoopClient::trenne() {
    netz_.trenne();
    phase_ = Phase::Aus;
    eigenerPlatz_ = -1;
    allesFrei_ = false;
    istSolo_ = false;
    mitKonto_ = false;
    raumPrivat_ = false;
    raumCode_.clear();
    ticket_.clear();
    bereit_ = false;
    hardcore_ = false;
    hatSnapshot_ = false;
    neuerSnapshotDa_ = false;
    renderServerTakt_ = 0;
    renderServerTaktFrac_ = 0;
    hatServerUhr_ = false;
    serverUhrVersatz_ = 0.0;
    letzteWaffenAktionSeq_ = 0;
    letzteSchussSeq_ = 0;
    warAmNachladen_ = false;
    zuschauerPlatz_ = -1;
    snapPuffer_.clear();
    eingabeVerlauf_.clear();
    for (auto& vp : vorhersage_) vp = VorhersagePunkt{};
    offeneNetzEreignisse_.clear();
    offenerNetzFortschritt_.clear();
    fortschrittSyncQueue_.clear();
    mitspielerWechselQueue_.clear();
    lobby_ = PaketLobbyZustand{};
    statusText_.clear();
}

void KoopClient::sendeLoadout(const Loadout& loadout) {
    loadoutText_ = alsTextMitgenommen(loadout); // nur die mitgenommenen Waffen: bleibt kurz genug für die Pakete
    if (phase_ == Phase::Lobby || phase_ == Phase::ImSpiel) {
        netz_.sende(packeLoadoutUpdate(loadoutText_), true);
    }
}

void KoopClient::setzeAussehen(const AussehenNetz& aussehen) {
    if (aussehen == aussehen_) return;
    aussehen_ = aussehen;
    if (phase_ == Phase::Lobby || phase_ == Phase::ImSpiel) {
        netz_.sende(packeAussehenUpdate(aussehen_), true);
    }
}

void KoopClient::setzeBereit(bool bereit) {
    bereit_ = bereit;
    if (phase_ == Phase::Lobby) {
        PaketLobbyAktion a;
        a.bereit = bereit_;
        netz_.sende(packeLobbyAktion(a), true);
    }
}

void KoopClient::sendeHardcore(bool hardcore) {
    if (phase_ == Phase::Lobby) {
        PaketLobbyAktion a;
        a.bereit = bereit_;
        a.hardcoreSetzen = true;
        a.hardcore = hardcore;
        netz_.sende(packeLobbyAktion(a), true);
    }
}

void KoopClient::starteRunde() {
    if (phase_ == Phase::Lobby) {
        PaketLobbyAktion a;
        a.bereit = true;
        a.starten = true;
        netz_.sende(packeLobbyAktion(a), true);
    }
}

void KoopClient::zurueckZurLobby() {
    if (phase_ == Phase::ImSpiel) {
        PaketLobbyAktion a;
        a.zurueckZurLobby = true;
        netz_.sende(packeLobbyAktion(a), true);
    }
}

void KoopClient::setzeSoloPause(bool pausiert) {
    if (phase_ == Phase::ImSpiel && istSolo_) {
        PaketLobbyAktion a;
        a.pauseSetzen = true;
        a.pausiert = pausiert;
        netz_.sende(packeLobbyAktion(a), true);
    }
}

void KoopClient::beendeRundeAufServer() {
    if (phase_ == Phase::ImSpiel && istSolo_) {
        PaketLobbyAktion a;
        a.rundeBeenden = true;
        netz_.sende(packeLobbyAktion(a), true);
    }
}

void KoopClient::starteNochmalImSolo() {
    if (phase_ == Phase::ImSpiel && istSolo_) {
        PaketLobbyAktion a;
        a.starten = true;
        netz_.sende(packeLobbyAktion(a), true);
    }
}

bool KoopClient::nehmeRundeGestartet() {
    const bool r = sigRundeGestartet_;
    sigRundeGestartet_ = false;
    return r;
}

bool KoopClient::nehmeZurueckInLobby() {
    const bool r = sigZurueckInLobby_;
    sigZurueckInLobby_ = false;
    return r;
}

bool KoopClient::nehmeVerbindungVerloren() {
    const bool r = sigGetrennt_;
    sigGetrennt_ = false;
    return r;
}

bool KoopClient::nehmeFortschrittSync(PaketFortschrittSync& out) {
    if (fortschrittSyncQueue_.empty()) return false;
    out = std::move(fortschrittSyncQueue_.front());
    fortschrittSyncQueue_.pop_front();
    return true;
}

bool KoopClient::nehmeMitspielerWechsel(MitspielerWechsel& out) {
    if (mitspielerWechselQueue_.empty()) return false;
    out = std::move(mitspielerWechselQueue_.front());
    mitspielerWechselQueue_.pop_front();
    return true;
}

bool KoopClient::wendeErstenSnapshotSofortAn(Welt& welt) {
    if (phase_ != Phase::ImSpiel || !welt.spiel() || !neuerSnapshotDa_) return false;
    wendeSnapshotAn(welt, letzterSnap_);
    neuerSnapshotDa_ = false;
    welt.aktualisiereZustand();
    return true;
}

void KoopClient::wendeSnapshotAn(Welt& welt, const PaketSnapshot& snap) {
    Spiel* spiel = welt.spiel();
    if (!spiel) return;
    SpielZustand& z = spiel->zustandVeraenderbar();

    const bool leihWechsel = (z.spieler.hatLeihwaffe != snap.spieler.hatLeihwaffe) ||
                             (z.spieler.leihwaffePlatz != snap.spieler.leihwaffePlatz) ||
                             (z.spieler.leihwaffeSaat != snap.spieler.leihwaffeSaat);
    const bool bodenWechsel = (z.spieler.amBodenLiegt != snap.spieler.amBodenLiegt) || leihWechsel;
    const bool neuEingestiegen =
        !hatSnapshot_ || (z.spieler.ausgeblutet && !snap.spieler.ausgeblutet) ||
        (z.spieler.amBodenLiegt && !snap.spieler.amBodenLiegt) || (z.spieler.tot && !snap.spieler.tot);
    hatSnapshot_ = true;

    // 1. Eigene Position: Client-Side-Prediction gegen Server-Position prüfen.
    Vec3 gemerktOrt = z.spieler.ort;
    bool seqGefunden = false;
    if (snap.bestaetigteSeq > 0) {
        const VorhersagePunkt& vp = vorhersage_[snap.bestaetigteSeq % vorhersage_.size()];
        if (vp.seq == snap.bestaetigteSeq) {
            gemerktOrt = vp.ort;
            seqGefunden = true;
        }
    }
    const Vec3 fehlerOrt = snap.spieler.ort - (seqGefunden ? gemerktOrt : z.spieler.ort);
    const float abstand = laenge(fehlerOrt);
    if (neuEingestiegen || snap.spieler.ausgeblutet || abstand > 1.8f) {
        // Großer Sprung / Wiedereinstieg / erster Snapshot: direkt setzen und Verlauf leeren.
        z.spieler.ort = snap.spieler.ort;
        z.spieler.tempo = snap.spieler.tempo;
        z.spieler.bewegt = snap.spieler.bewegt;
        spiel->physik().versetzeFigur(snap.spieler.ort);
        for (auto& vp : vorhersage_) vp = VorhersagePunkt{};
    } else if (abstand > 0.08f) {
        // Weiche Korrektur Richtung Server + gesamten gespeicherten Vorhersage-Verlauf mitverschieben,
        // damit derselbe Fehler niemals doppelt korrigiert wird (kein Rubberbanding!).
        const Vec3 korr = fehlerOrt * 0.25f;
        z.spieler.ort = z.spieler.ort + korr;
        spiel->physik().versetzeFigur(z.spieler.ort);
        for (auto& vp : vorhersage_) {
            if (vp.seq >= snap.bestaetigteSeq && vp.seq > 0) vp.ort = vp.ort + korr;
        }
    }

    // 2. Autoritative Spieler-Werte (Gesundheit, Panzerung, Granaten, Koop-Status).
    z.spieler.gesundheit = snap.spieler.gesundheit;
    z.spieler.gesundheitMax = snap.spieler.gesundheitMax;
    z.spieler.panzerung = snap.spieler.panzerung;
    z.spieler.panzerungMax = snap.spieler.panzerungMax;
    z.spieler.ersatzPlatten = snap.spieler.ersatzPlatten;
    z.spieler.plattenAnteil = snap.spieler.plattenAnteil;
    z.spieler.splitterGranaten = snap.spieler.splitterGranaten;
    z.spieler.taktischeGranaten = snap.spieler.taktischeGranaten;
    z.spieler.taktischArt = snap.spieler.taktischArt;
    z.spieler.granateInHand = snap.spieler.granateInHand;
    z.spieler.granateKochen = snap.spieler.granateKochen;
    z.spieler.wurfAnteil = snap.spieler.wurfAnteil;
    z.spieler.messerAnteil = snap.spieler.messerAnteil;
    z.spieler.tot = snap.spieler.tot;
    z.spieler.amBodenLiegt = snap.spieler.amBodenLiegt;
    z.spieler.ausblutRest = snap.spieler.ausblutRest;
    z.spieler.ausgeblutet = snap.spieler.ausgeblutet;
    z.spieler.aufhebeFortschritt = snap.spieler.aufhebeFortschritt;
    z.spieler.hebeAufAnteil = snap.spieler.hebeAufAnteil;
    z.spieler.hebeAufZiel = snap.spieler.hebeAufZiel;
    z.spieler.kannAufheben = snap.spieler.kannAufheben;
    z.spieler.aufhebSchutzRest = snap.spieler.aufhebSchutzRest;
    // v9: Ausrüstung, Feld, Buffs & Killstreaks
    z.spieler.toedlichArt = snap.spieler.toedlichArt;
    z.spieler.feldArt = snap.spieler.feldArt;
    z.spieler.feldLadung = snap.spieler.feldLadung;
    z.spieler.stimRest = snap.spieler.stimRest;
    z.spieler.stimAnteil = snap.spieler.stimAnteil;
    z.spieler.hatC4Aktiv = snap.spieler.hatC4Aktiv;
    z.spieler.kannInteragieren = snap.spieler.kannInteragieren;
    z.spieler.interaktionArt = snap.spieler.interaktionArt;
    z.spieler.killstreak = snap.spieler.killstreak;
    z.spieler.streakBereitMaske = snap.spieler.streakBereitMaske;
    z.spieler.buffMaske = snap.spieler.buffMaske;
    z.spieler.buffSchadenRest = snap.spieler.buffSchadenRest;
    z.spieler.buffTempoRest = snap.spieler.buffTempoRest;
    z.spieler.overdriveRest = snap.spieler.overdriveRest;
    z.spieler.hatLeihwaffe = snap.spieler.hatLeihwaffe;
    z.spieler.leihwaffePlatz = snap.spieler.leihwaffePlatz;
    z.spieler.leihwaffeSaat = snap.spieler.leihwaffeSaat;
    z.spieler.messerStichArt = snap.spieler.messerStichArt;
    // Boss-Offensive Phase 1: Phantom-Betäubung, EMP-Störung & Sentry-Aggro-Prioritätsziel
    z.spieler.betaebtRest = snap.spieler.betaebtRest;
    z.spieler.empRest = snap.spieler.empRest;
    z.spieler.sentryZielAktiv = snap.spieler.sentryZielAktiv;
    // Phase 2 BIG BOSS: VEX 2-Wellen-Buff
    z.spieler.vexBuffArt = snap.spieler.vexBuffArt;
    z.spieler.vexBuffWellen = snap.spieler.vexBuffWellen;
    // v14 (Grundgerüst 29.11.2026): eigene Blöcke der Feature-Gruppen (Napalm-Zielen ist lokal vorhergesagt, s. u.)
    z.spieler.feldNeu = snap.spieler.feldNeu;
    z.spieler.ksGeschuetz = snap.spieler.ksGeschuetz;
    z.spieler.ksJuggernaut = snap.spieler.ksJuggernaut;

    // 3. Munition, Reserve & aktive Waffe sanft abgleichen (z. B. nach Aufheben von Beute, Wellenpause,
    //    Am-Boden-Pistole oder falls Client & Server beim Waffenwechsel/Nachladen auseinandergelaufen sind).
    // Wichtig: Waffen-Aktionen (Nachladen, Wechsel, Messer) und normales Schießen getrennt verfolgen, damit
    // Geisterschüsse nach einem abgebrochenen Nachladen die Server-Korrektur niemals endlos verzögern!
    const bool waffenAktionBestaetigt =
        letzteWaffenAktionSeq_ == 0 ||
        static_cast<std::int32_t>(snap.bestaetigteSeq - letzteWaffenAktionSeq_) >= 0;
    const bool schussBestaetigt =
        letzteSchussSeq_ == 0 ||
        static_cast<std::int32_t>(snap.bestaetigteSeq - letzteSchussSeq_) >= 0;
    const bool phasenWechsel = (z.wellen.phase != snap.wellen.phase) || neuEingestiegen || bodenWechsel;
    if (phasenWechsel || waffenAktionBestaetigt) {
        z.spieler.messerAusgeruestet = snap.spieler.messerAusgeruestet;
        z.spieler.moerserZielt = snap.spieler.moerserZielt;
        z.spieler.moerserDachBlockiert = snap.spieler.moerserDachBlockiert;
        z.spieler.ksLuftschlag = snap.spieler.ksLuftschlag; // v14: Napalm-Zielgerät (wie der Mörser)
    }
    if (phasenWechsel || (waffenAktionBestaetigt && schussBestaetigt)) {
        if (phasenWechsel) {
            z.spieler.rueckstossGier = snap.spieler.rueckstossGier;
            z.spieler.rueckstossNeigung = snap.spieler.rueckstossNeigung;
        } else {
            const float dg = snap.spieler.rueckstossGier - z.spieler.rueckstossGier;
            const float dn = snap.spieler.rueckstossNeigung - z.spieler.rueckstossNeigung;
            if (std::fabs(dg) > 0.04f || std::fabs(dn) > 0.04f) {
                z.spieler.rueckstossGier = snap.spieler.rueckstossGier;
                z.spieler.rueckstossNeigung = snap.spieler.rueckstossNeigung;
            } else {
                z.spieler.rueckstossGier += dg * 0.35f;
                z.spieler.rueckstossNeigung += dn * 0.35f;
            }
        }
    }
    const int zielPlaetze = std::clamp(snap.waffenAnzahl, 2, ZUSTAND_WAFFEN_PLAETZE);
    bool waffenUnterschied = (z.aktiveWaffe != snap.aktiveWaffe) ||
                             (z.waffe.klasse != snap.waffe.klasse) ||
                             (z.waffenAnzahl != zielPlaetze) ||
                             leihWechsel ||
                             (z.waffe.magazin != snap.waffe.magazin) ||
                             (z.waffe.unterlaufArt != snap.waffe.unterlaufArt) ||
                             (z.waffe.feuermodus != snap.waffe.feuermodus);
    if (!waffenUnterschied) {
        for (int i = 0; i < zielPlaetze; ++i) {
            if (i == z.aktiveWaffe) continue;
            const WaffenZustand& lokal = z.waffenPlaetze[static_cast<std::size_t>(i)];
            const WaffenZustand& srv = snap.waffenPlaetze[static_cast<std::size_t>(i)];
            if (lokal.klasse != srv.klasse || lokal.magazin != srv.magazin) {
                waffenUnterschied = true;
                break;
            }
        }
    }
    if (waffenUnterschied && (phasenWechsel || waffenAktionBestaetigt)) {
        spiel->synchronisiereClientWaffe(snap.aktiveWaffe, snap.waffe, snap.waffenPlaetze, snap.waffenAnzahl,
                                         snap.spieler.leihwaffePlatz, snap.spieler.leihwaffeSaat);
    }
    if (z.aktiveWaffe == snap.aktiveWaffe && z.waffe.klasse == snap.waffe.klasse) {
        z.waffe.reserve = snap.waffe.reserve;
        z.waffe.reserveMax = snap.waffe.reserveMax;
        z.waffe.unterlaufReserve = snap.waffe.unterlaufReserve;
        z.waffe.unterlaufReserveMax = snap.waffe.unterlaufReserveMax;
        z.waffe.unterlaufMunition = snap.waffe.unterlaufMunition;
        // Nachlade-Desync (z. B. Platte/Ausrüstung bricht Nachladen serverseitig ab) sofort heilen.
        if (phasenWechsel || (waffenAktionBestaetigt && z.waffe.laedtNach != snap.waffe.laedtNach)) {
            spiel->synchronisiereClientNachladen(snap.waffe.laedtNach, snap.waffe.nachladeAnteil, snap.waffe.munition);
            if (snap.waffe.laedtNach) {
                z.spieler.rueckstossGier = snap.spieler.rueckstossGier;
                z.spieler.rueckstossNeigung = snap.spieler.rueckstossNeigung;
            }
        }
        // Munition abgleichen; hat der Client mehr Munition als der Server (Geister-Magazin), auch bei Dauerfeuer korrigieren.
        if (phasenWechsel ||
            (waffenAktionBestaetigt && !z.waffe.laedtNach && !snap.waffe.laedtNach &&
             (schussBestaetigt || z.waffe.munition > snap.waffe.munition))) {
            z.waffe.munition = snap.waffe.munition;
        }
    }
    if (z.ruhendeWaffe.klasse == snap.ruhendeWaffe.klasse) {
        z.ruhendeWaffe.munition = snap.ruhendeWaffe.munition;
        z.ruhendeWaffe.reserve = snap.ruhendeWaffe.reserve;
        z.ruhendeWaffe.reserveMax = snap.ruhendeWaffe.reserveMax;
    }
    z.waffenAnzahl = zielPlaetze;
    for (int i = 0; i < z.waffenAnzahl; ++i) {
        WaffenZustand& lokal = z.waffenPlaetze[static_cast<std::size_t>(i)];
        const WaffenZustand& srv = snap.waffenPlaetze[static_cast<std::size_t>(i)];
        if (i == z.aktiveWaffe) {
            lokal = z.waffe;
        } else if (lokal.klasse == srv.klasse) {
            lokal.munition = srv.munition;
            lokal.reserve = srv.reserve;
            lokal.reserveMax = srv.reserveMax;
        } else if (phasenWechsel || waffenAktionBestaetigt) {
            lokal = srv;
        }
    }

    // 4. Wellen & Statistik.
    z.wellen = snap.wellen;
    z.anzeige.kills = snap.kills;
    z.anzeige.kopfschuesse = snap.kopfschuesse;
    z.anzeige.xpGesamt = snap.xpGesamt;
    z.anzeige.serie = snap.serie;
    z.anzeige.besteSerie = snap.besteSerie;
    z.anzeige.medaillen = snap.medaillen;
    z.anzeige.laengsterTreffer = snap.laengsterTreffer;
    z.anzeige.schadenSumme = snap.schaden;
    z.anzeige.wiederbelebungen = snap.wiederbelebungen;
    z.anzeige.vorlagen = snap.vorlagen;
    z.anzeige.retterKills = snap.retterKills;
    z.anzeige.explosionsKills = snap.explosionsKills;
    z.anzeige.spezialistenKills = snap.spezialistenKills;
    z.anzeige.erlittenerSchaden = static_cast<float>(snap.erlittenerSchaden);
    z.anzeige.waffen = snap.waffenZaehler;
    z.anzeige.blendung = std::max(z.anzeige.blendung, snap.blendung);
    z.anzeige.pfeifen = std::max(z.anzeige.pfeifen, snap.pfeifen);

    // 5. Mitspieler.
    z.mitspieler = snap.mitspieler;

    // 6. Lebende Gegner (feste Indizes, damit Interpolation in mische() sauber greift).
    std::size_t maxIdx = z.soldaten.size();
    for (const auto& ge : snap.gegner) maxIdx = std::max<std::size_t>(maxIdx, static_cast<std::size_t>(ge.index) + 1);
    if (z.soldaten.size() < maxIdx) z.soldaten.resize(maxIdx);
    for (SoldatZustand& g : z.soldaten) {
        g.lebt = false;
        g.leiche = false;
    }
    for (const auto& ge : snap.gegner) {
        z.soldaten[ge.index] = ge.zustand;
        z.soldaten[ge.index].lebt = true;
    }

    // 7. Welt-Objekte (Granaten, Rauch, Fässer, Beute, Helme).
    z.granaten = snap.granaten;
    z.rauch = snap.rauch;
    for (std::size_t i = 0; i < z.faesser.size() && i < 32; ++i) {
        z.faesser[i].steht = (snap.faesserStehenMaske & (1u << i)) != 0;
    }
    z.beute = snap.beute;
    z.helme = snap.helme;
    z.feuerfelder = snap.feuerfelder;
    z.weltObjekte = snap.weltObjekte;
    z.pings = snap.pings;
    z.moerserZiele = snap.moerserZiele;
    z.sentries = snap.sentries;
    z.vex = snap.vex;
    z.zuschauer = snap.zuschauer;
    // v14 (Grundgerüst 29.11.2026): Welt-Block kommt im eigenen Paket; der Snapshot sagt, ob es ihn gerade gibt.
    if (snap.hatFeldKs) {
        z.feldKs = letzteFeldKs_.welt;
    } else {
        z.feldKs = FeldKsWelt{};
        letzteFeldKs_ = PaketFeldKsWelt{}; // auch den Takt: nach „Nochmal“ beginnt die Zählung neu
    }
}

void KoopClient::wendeEreignisseAn(Welt& welt, const PaketEreignis& ep) {
    Spiel* spiel = welt.spiel();
    if (!spiel) return;
    SpielZustand& z = spiel->zustandVeraenderbar();

    for (const Ereignis& ev : ep.ereignisse) {
        if (ev.art == EreignisArt::GegnerGestorben) {
            // Lokale Ragdoll auf dem Client erzeugen!
            const GegnerTyp typ = static_cast<GegnerTyp>(ev.wert & 0xF);
            const int teil = (ev.wert >> 4) & 0xFF;
            const bool helm = (ev.wert & (1 << 12)) != 0;
            spiel->erzeugeClientLeiche(typ, helm, ev.ort, ev.staerke, ev.verzoegerung, teil, ev.richtung);
            continue;
        }
        // Eigene lokal vorhergesagte Geräusche nicht doppelt abspielen.
        if (ev.spieler == eigenerPlatz_ && istLokalVorhergesagtesEreignis(ev.art)) continue;
        offeneNetzEreignisse_.push_back(ev);
    }

    for (const Leuchtspur& sp : ep.spuren) z.spuren.push_back(sp);
    for (const KillMeldung& km : ep.killFeed) {
        z.anzeige.killFeed.push_back(km);
        if (z.anzeige.killFeed.size() > 5) z.anzeige.killFeed.erase(z.anzeige.killFeed.begin());
    }
    for (const XpMeldung& xm : ep.xp) z.anzeige.xp.push_back(xm);
    for (const Auszeichnung& a : ep.auszeichnungen) {
        z.anzeige.auszeichnungen.push_back(a);
        if (z.anzeige.auszeichnungen.size() > 24) z.anzeige.auszeichnungen.erase(z.anzeige.auszeichnungen.begin());
    }
    for (const SchadenRichtung& sr : ep.schaden) z.anzeige.schaden.push_back(sr);
    for (const SchadenRichtung& en : ep.entdeckt) z.anzeige.entdeckt.push_back(en);
    if (ep.trefferMarke) {
        z.anzeige.trefferMarke = 1.0f;
        z.anzeige.trefferMarkeKill = ep.trefferKill;
        z.anzeige.trefferMarkeKopf = ep.trefferKopf;
        z.anzeige.trefferMarkePanzer = ep.trefferPanzer;
    }
    if (ep.schadenBlitz > 0.0f) {
        z.anzeige.schadenBlitz = std::max(z.anzeige.schadenBlitz, ep.schadenBlitz);
    }
    for (const FortschrittsEreignis& fe : ep.fortschritt) offenerNetzFortschritt_.push_back(fe);
}

void KoopClient::aktualisiereNetz(Welt* welt, double zeitSek) {
    if (phase_ == Phase::Aus) return;
    std::vector<NetzClient::Nachricht> msgs;
    netz_.aktualisiere(msgs);

    for (const auto& msg : msgs) {
        if (msg.art == NetzClient::Nachricht::Art::Verbunden) {
            statusText_ = "Verbunden, melde an ...";
            PaketHallo h;
            h.version = NETZ_PROTOKOLL_VERSION;
            h.name = name_;
            h.loadoutText = loadoutText_;
            h.ticket = ticket_;
            h.hatAussehen = true;
            h.aussehen = aussehen_;
            netz_.sende(packeHallo(h), true);
        } else if (msg.art == NetzClient::Nachricht::Art::Getrennt) {
            const bool warVerbunden = phase_ == Phase::Lobby || phase_ == Phase::ImSpiel;
            fehler_ = warVerbunden ? "Verbindung zum Server verloren."
                                   : ("Server nicht erreichbar (" + adresse_ + ":" + std::to_string(port_) + ").");
            phase_ = Phase::Aus;
            sigGetrennt_ = true;
            return;
        } else if (msg.art == NetzClient::Nachricht::Art::Paket) {
            if (msg.paketArt == PaketArt::Willkommen) {
                PaketWillkommen w;
                if (!entpackeWillkommen(msg.daten.data(), msg.daten.size(), w)) continue;
                if (!w.angenommen) {
                    fehler_ = w.grund.empty() ? "Verbindung vom Server abgelehnt." : w.grund;
                    if (fehler_.find("Spielversion") != std::string::npos ||
                        fehler_.find("Protokoll") != std::string::npos) {
                        meldeUpdateErforderlich(true);
                        if (fehler_.find("Milly.exe") == std::string::npos && fehler_.find("new") == std::string::npos) {
                            fehler_ += " Bitte schließe Milly und starte Milly.exe neu, um das Update automatisch zu laden.";
                        }
                    }
                    trenne();
                    sigGetrennt_ = true;
                    return;
                }
                eigenerPlatz_ = w.eigenerPlatz;
                allesFrei_ = w.allesFrei;
                istSolo_ = w.istSolo;
                mitKonto_ = w.mitKonto;
                raumPrivat_ = w.raumPrivat;
                raumCode_ = w.raumCode;
                bereit_ = false;
                phase_ = Phase::Lobby;
                statusText_ = istSolo_ ? "Starte Solo-Runde …" : "In der Lobby";
            } else if (msg.paketArt == PaketArt::LobbyZustand) {
                PaketLobbyZustand lz;
                if (!entpackeLobbyZustand(msg.daten.data(), msg.daten.size(), lz)) continue;
                if (phase_ == Phase::ImSpiel && lz.imSpiel && !istSolo_ && lobby_.imSpiel) {
                    for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
                        if (i == eigenerPlatz_) continue;
                        const LobbySpielerInfo& alt = lobby_.spieler[static_cast<std::size_t>(i)];
                        const LobbySpielerInfo& neu = lz.spieler[static_cast<std::size_t>(i)];
                        if (!alt.belegt && neu.belegt && !neu.name.empty()) {
                            mitspielerWechselQueue_.push_back({neu.name, true});
                        } else if (alt.belegt && !neu.belegt && !alt.name.empty()) {
                            mitspielerWechselQueue_.push_back({alt.name, false});
                        }
                    }
                }
                lobby_ = lz;
                allesFrei_ = lz.allesFrei;
                raumPrivat_ = lz.raumPrivat;
                hardcore_ = lz.hardcore;
                if (!lz.raumCode.empty()) raumCode_ = lz.raumCode;
                if (eigenerPlatz_ >= 0 && eigenerPlatz_ < MAX_KOOP_SPIELER) {
                    bereit_ = lz.spieler[static_cast<std::size_t>(eigenerPlatz_)].bereit;
                }
                if (phase_ == Phase::ImSpiel && !lz.imSpiel) {
                    phase_ = Phase::Lobby;
                    hatSnapshot_ = false;
                    neuerSnapshotDa_ = false;
                    renderServerTakt_ = 0;
                    renderServerTaktFrac_ = 0;
                    hatServerUhr_ = false;
                    serverUhrVersatz_ = 0.0;
                    snapPuffer_.clear();
                    eingabeVerlauf_.clear();
                    mitspielerWechselQueue_.clear();
                    sigZurueckInLobby_ = true;
                }
            } else if (msg.paketArt == PaketArt::RundeStart) {
                PaketRundeStart rs;
                if (!entpackeRundeStart(msg.daten.data(), msg.daten.size(), rs)) continue;
                rundenSaat_ = rs.saat;
                allesFrei_ = rs.allesFrei;
                eigenerPlatz_ = rs.eigenerPlatz;
                istSolo_ = rs.istSolo;
                hardcore_ = rs.hardcore;
                phase_ = Phase::ImSpiel;
                hatSnapshot_ = false;
                neuerSnapshotDa_ = false;
                naechsteSeq_ = 1;
                letzterServerTakt_ = 0;
                letzteFeldKs_ = PaketFeldKsWelt{}; // v14: neue Runde, neue Takt-Zählung
                renderServerTakt_ = 0;
                renderServerTaktFrac_ = 0;
                hatServerUhr_ = false;
                serverUhrVersatz_ = 0.0;
                letzteWaffenAktionSeq_ = 0;
                letzteSchussSeq_ = 0;
                warAmNachladen_ = false;
                zuschauerPlatz_ = -1;
                snapPuffer_.clear();
                eingabeVerlauf_.clear();
                for (auto& vp : vorhersage_) vp = VorhersagePunkt{};
                offeneNetzEreignisse_.clear();
                offenerNetzFortschritt_.clear();
                mitspielerWechselQueue_.clear();
                sigRundeGestartet_ = true;
            } else if (msg.paketArt == PaketArt::FortschrittSync) {
                PaketFortschrittSync fs;
                if (entpackeFortschrittSync(msg.daten.data(), msg.daten.size(), fs)) {
                    fortschrittSyncQueue_.push_back(std::move(fs));
                }
            } else if (msg.paketArt == PaketArt::Snapshot) {
                if (phase_ == Phase::ImSpiel) {
                    PaketSnapshot sn;
                    if (entpackeSnapshot(msg.daten.data(), msg.daten.size(), sn)) {
                        // Ältere Snapshots ignorieren (UDP kann überholen).
                        if (letzterServerTakt_ == 0 ||
                            static_cast<std::int32_t>(sn.serverTakt - letzterServerTakt_) > 0) {
                            letzterServerTakt_ = sn.serverTakt;
                            letzterSnap_ = sn;
                            neuerSnapshotDa_ = true;
                            // Serverzeit-verankerter Zeitstempel (dämpft UDP-Ankunfts-Jitter über 4%-EMA).
                            const double srvZeit = static_cast<double>(sn.serverTakt) * TAKT_DAUER;
                            const double versatzJetzt = zeitSek - srvZeit;
                            if (!hatServerUhr_ || std::fabs(versatzJetzt - serverUhrVersatz_) > 0.25) {
                                serverUhrVersatz_ = versatzJetzt;
                                hatServerUhr_ = true;
                            } else {
                                serverUhrVersatz_ += (versatzJetzt - serverUhrVersatz_) * 0.04;
                            }
                            double t = srvZeit + serverUhrVersatz_;
                            if (!snapPuffer_.empty() && t <= snapPuffer_.back().zeit) {
                                t = snapPuffer_.back().zeit + 0.001;
                            }
                            snapPuffer_.push_back({t, std::move(sn)});
                            while (snapPuffer_.size() > 16) snapPuffer_.pop_front();
                        }
                    }
                }
            } else if (msg.paketArt == PaketArt::FeldKsWelt) {
                // v14 (Grundgerüst 29.11.2026): Stationen, Napalm, Spieler-Sentries, Drohnen … (neuester gilt).
                if (phase_ == Phase::ImSpiel) {
                    PaketFeldKsWelt fk;
                    if (entpackeFeldKsWelt(msg.daten.data(), msg.daten.size(), fk) &&
                        static_cast<std::int32_t>(fk.serverTakt - letzteFeldKs_.serverTakt) >= 0) {
                        letzteFeldKs_ = std::move(fk);
                    }
                }
            } else if (msg.paketArt == PaketArt::EreignisPaket) {
                if (phase_ == Phase::ImSpiel && welt) {
                    PaketEreignis ep;
                    if (entpackeEreignis(msg.daten.data(), msg.daten.size(), ep)) {
                        wendeEreignisseAn(*welt, ep);
                    }
                }
            }
        }
    }
}

void KoopClient::schrittImSpiel(Welt& welt, const Eingabe& eingabe) {
    if (phase_ != Phase::ImSpiel || !welt.spiel()) return;
    Spiel* spiel = welt.spiel();

    // 0. Neuesten Snapshot sauber an der 60-Hz-Taktgrenze anwenden (niemals mitten im Frame!).
    if (neuerSnapshotDa_) {
        wendeSnapshotAn(welt, letzterSnap_);
        neuerSnapshotDa_ = false;
    }

    // 1. Eingabe mit Sequenznummer, gerendertem Server-Takt (+ Sub-Tick) & 3 Vorgängern (Redundanz) senden.
    const std::uint32_t seq = naechsteSeq_++;
    const std::uint32_t zielTakt = renderServerTakt_ > 0 ? renderServerTakt_ : letzterServerTakt_;
    const std::uint8_t zielTaktFrac = renderServerTakt_ > 0 ? renderServerTaktFrac_ : 0u;
    PaketClientEingabe ce;
    ce.seq = seq;
    ce.zielTakt = zielTakt;
    ce.zielTaktFrac = zielTaktFrac;
    ce.eingabe = eingabe;
    ce.verlauf.assign(eingabeVerlauf_.begin(), eingabeVerlauf_.end());
    ce.zuschauerPlatz = static_cast<std::int8_t>(zuschauerPlatz_);
    netz_.sende(packeClientEingabe(ce), false);

    eingabeVerlauf_.push_back({seq, zielTakt, eingabe, zielTaktFrac});
    while (eingabeVerlauf_.size() > 3) eingabeVerlauf_.pop_front();

    // 2. Eigene Bewegung & Waffe lokal vorhersagen (0 ms Eingabeverzögerung).
    const int munVorher = spiel->zustand().waffe.munition;
    const bool ludVorher = spiel->zustand().waffe.laedtNach;
    const int aktivVorher = spiel->zustand().aktiveWaffe;
    const float wechselVorher = spiel->zustand().spieler.wechselAnteil;
    const bool messerVorher = spiel->zustand().spieler.messerAusgeruestet;
    const bool moerserVorher = spiel->zustand().spieler.moerserZielt;
    const bool napalmVorher = spiel->zustand().spieler.ksLuftschlag.napalmZielt;
    const bool sentryVorher = spiel->zustand().spieler.ksGeschuetz.sentryVorschau;
    spiel->schrittClientVorhersage(eingabe);
    const int munJetzt = spiel->zustand().waffe.munition;
    const bool laedtJetzt = spiel->zustand().waffe.laedtNach;
    if (ludVorher != laedtJetzt || (warAmNachladen_ && !laedtJetzt) ||
        spiel->zustand().aktiveWaffe != aktivVorher || spiel->zustand().spieler.wechselAnteil > 0.0f ||
        wechselVorher > 0.0f || spiel->zustand().spieler.messerAusgeruestet != messerVorher ||
        spiel->zustand().spieler.moerserZielt != moerserVorher ||
        spiel->zustand().spieler.ksLuftschlag.napalmZielt != napalmVorher ||
        spiel->zustand().spieler.ksGeschuetz.sentryVorschau != sentryVorher || munJetzt > munVorher) {
        letzteWaffenAktionSeq_ = seq;
    } else if (munJetzt < munVorher) {
        letzteSchussSeq_ = seq;
    }
    warAmNachladen_ = laedtJetzt;
    vorhersage_[seq % vorhersage_.size()] = {seq, spiel->zustand().spieler.ort};

    // 3. Lokale Ereignisse (eigene Schritte, Schuss-Sound, Nachladen) + Netz-Ereignisse vereinen.
    std::vector<Ereignis> zusammen;
    for (const Ereignis& e : spiel->ereignisse()) {
        if (istLokalVorhergesagtesEreignis(e.art)) zusammen.push_back(e);
    }
    for (const Ereignis& e : offeneNetzEreignisse_) zusammen.push_back(e);
    offeneNetzEreignisse_.clear();

    std::vector<FortschrittsEreignis> fortschritt;
    fortschritt.swap(offenerNetzFortschritt_);
    spiel->uebernimmClientEreignisse(zusammen, std::move(fortschritt));
    welt.schrittKoopClientAbschluss(std::move(zusammen));
}

bool KoopClient::berechneInterpFenster(double zeitSek, const SnapshotPunkt*& a, const SnapshotPunkt*& b, float& t) {
    if (phase_ != Phase::ImSpiel || snapPuffer_.empty()) return false;

    const double zielZeit = zeitSek - INTERP_VERZOEGERUNG;
    a = &snapPuffer_.front();
    b = &snapPuffer_.front();
    t = 0.0f;

    if (snapPuffer_.size() == 1 || zielZeit <= snapPuffer_.front().zeit) {
        a = b = &snapPuffer_.front();
        t = 0.0f;
    } else if (zielZeit >= snapPuffer_.back().zeit) {
        a = b = &snapPuffer_.back();
        t = 1.0f;
    } else {
        for (std::size_t i = 0; i + 1 < snapPuffer_.size(); ++i) {
            if (snapPuffer_[i].zeit <= zielZeit && zielZeit <= snapPuffer_[i + 1].zeit) {
                a = &snapPuffer_[i];
                b = &snapPuffer_[i + 1];
                const double spanne = b->zeit - a->zeit;
                t = spanne > 1.0e-5 ? static_cast<float>(std::clamp((zielZeit - a->zeit) / spanne, 0.0, 1.0)) : 1.0f;
                break;
            }
        }
    }

    // Exakt den gerenderten Server-Takt + Sub-Tick merken — beim Schießen wird genau dieser Takt
    // für die Server-Lag-Compensation gemeldet!
    const double taktF = static_cast<double>(a->snap.serverTakt) +
                         (static_cast<double>(b->snap.serverTakt) - static_cast<double>(a->snap.serverTakt)) *
                             static_cast<double>(t);
    const double taktKlammer = std::max(0.0, taktF);
    const double taktGanz = std::floor(taktKlammer);
    const double bruch = std::clamp(taktKlammer - taktGanz, 0.0, 1.0);
    renderServerTakt_ = static_cast<std::uint32_t>(taktGanz);
    renderServerTaktFrac_ = static_cast<std::uint8_t>(std::clamp(std::lround(bruch * 255.0), 0L, 255L));
    return true;
}

void KoopClient::aktualisiereRenderTakt(double zeitSek) {
    const SnapshotPunkt* a = nullptr;
    const SnapshotPunkt* b = nullptr;
    float t = 0.0f;
    (void)berechneInterpFenster(zeitSek, a, b, t);
}

void KoopClient::interpoliereFuerBild(WeltZustand& zustand, double zeitSek) {
    const SnapshotPunkt* a = nullptr;
    const SnapshotPunkt* b = nullptr;
    float t = 0.0f;
    if (!berechneInterpFenster(zeitSek, a, b, t)) return;
    const double zielZeit = zeitSek - INTERP_VERZOEGERUNG;

    SpielZustand& sz = zustand.spiel;

    // 0. Server-gesteuerte eigene Animationen (Panzerplatte, Messer, Granatenwurf, Stim, Aufheben)
    //    mit voller Monitor-Bildrate (165-330 FPS) statt in 30-Hz-Stufen interpolieren!
    sz.spieler.plattenAnteil = mischeAnteilVorwaerts(a->snap.spieler.plattenAnteil, b->snap.spieler.plattenAnteil, t);
    sz.spieler.messerAnteil = mischeAnteilVorwaerts(a->snap.spieler.messerAnteil, b->snap.spieler.messerAnteil, t);
    sz.spieler.wurfAnteil = mischeAnteilVorwaerts(a->snap.spieler.wurfAnteil, b->snap.spieler.wurfAnteil, t);
    sz.spieler.granateKochen = mischeAnteilVorwaerts(a->snap.spieler.granateKochen, b->snap.spieler.granateKochen, t);
    sz.spieler.stimAnteil = mischeAnteilVorwaerts(a->snap.spieler.stimAnteil, b->snap.spieler.stimAnteil, t);
    sz.spieler.hebeAufAnteil = mischeAnteilVorwaerts(a->snap.spieler.hebeAufAnteil, b->snap.spieler.hebeAufAnteil, t);
    sz.spieler.aufhebeFortschritt =
        mischeAnteilVorwaerts(a->snap.spieler.aufhebeFortschritt, b->snap.spieler.aufhebeFortschritt, t);
    sz.spieler.betaebtRest = (b->snap.spieler.betaebtRest > a->snap.spieler.betaebtRest)
                                 ? b->snap.spieler.betaebtRest
                                 : mische(a->snap.spieler.betaebtRest, b->snap.spieler.betaebtRest, t);
    sz.spieler.empRest = (b->snap.spieler.empRest > a->snap.spieler.empRest)
                             ? b->snap.spieler.empRest
                             : mische(a->snap.spieler.empRest, b->snap.spieler.empRest, t);
    sz.spieler.sentryZielAktiv = b->snap.spieler.sentryZielAktiv;

    // 0b. Wellen-Timer (Wellen-Ansage, Countdown 5..1, Tor-Ansage, Zwischenziel) mit voller Bildrate
    //     interpolieren, damit die großen Einblendungen im Koop nicht mit 30 Hz ruckeln.
    {
        const WellenZustand& wa = a->snap.wellen;
        const WellenZustand& wb = b->snap.wellen;
        if (a != b && wa.phase == wb.phase && wa.welle == wb.welle) {
            sz.wellen = wb;
            sz.wellen.rest = mische(wa.rest, wb.rest, t);
            sz.wellen.zeit = mische(wa.zeit, wb.zeit, t);
            if (wb.seitWellenStart >= wa.seitWellenStart) {
                sz.wellen.seitWellenStart = mische(wa.seitWellenStart, wb.seitWellenStart, t);
            }
            if (wa.tor == wb.tor && wb.seitTor >= wa.seitTor) {
                sz.wellen.seitTor = mische(wa.seitTor, wb.seitTor, t);
            }
            if (wb.seitZwischenziel >= wa.seitZwischenziel) {
                sz.wellen.seitZwischenziel = mische(wa.seitZwischenziel, wb.seitZwischenziel, t);
            }
            if (wa.uavRest > 0.0f && wb.uavRest > 0.0f && wb.uavRest <= wa.uavRest) {
                sz.wellen.uavRest = mische(wa.uavRest, wb.uavRest, t);
            }
            for (std::size_t i = 0; i < sz.wellen.torSeit.size(); ++i) {
                if (wb.torSeit[i] >= wa.torSeit[i]) {
                    sz.wellen.torSeit[i] = mische(wa.torSeit[i], wb.torSeit[i], t);
                }
            }
        } else if (zielZeit > b->zeit && wb.phase != WellenPhase::Aus && wb.phase != WellenPhase::Ende) {
            // Minimaler Zeitversatz bei Paket-Jitter (höchstens 60 ms) sanft weiterzählen, damit kein Stillstand entsteht.
            const float extra = static_cast<float>(std::clamp(zielZeit - b->zeit, 0.0, 0.06));
            sz.wellen = wb;
            if (wb.phase == WellenPhase::Vorbereitung || wb.phase == WellenPhase::Pause) {
                sz.wellen.rest = std::max(0.0f, wb.rest - extra);
            }
            sz.wellen.zeit = wb.zeit + extra;
            sz.wellen.seitWellenStart = wb.seitWellenStart + extra;
            sz.wellen.seitTor = wb.seitTor + extra;
            sz.wellen.seitZwischenziel = wb.seitZwischenziel + extra;
            for (float& ts : sz.wellen.torSeit) ts += extra;
        }
    }

    // 1. Mitspieler butterweich interpolieren.
    sz.mitspieler = b->snap.mitspieler;
    if (a != b) {
        for (MitspielerZustand& mb : sz.mitspieler) {
            for (const MitspielerZustand& ma : a->snap.mitspieler) {
                if (ma.platz != mb.platz) continue;
                if (laenge(mb.ort - ma.ort) < 4.5f) {
                    mb.ort = mische(ma.ort, mb.ort, t);
                    mb.gier = mischeWinkelKurz(ma.gier, mb.gier, t);
                    mb.neigung = mische(ma.neigung, mb.neigung, t);
                    mb.duckAnteil = mische(ma.duckAnteil, mb.duckAnteil, t);
                    mb.sprintAnteil = mische(ma.sprintAnteil, mb.sprintAnteil, t);
                    mb.zielAnteil = mische(ma.zielAnteil, mb.zielAnteil, t);
                    mb.schrittPhase = mische(ma.schrittPhase, mb.schrittPhase, t);
                }
                break;
            }
        }
    }

    // 1b. Beobachteten Spieler (1.-Person-Zuschauermodus) mit voller Bildrate interpolieren.
    sz.zuschauer = b->snap.zuschauer;
    if (a != b && a->snap.zuschauer.aktiv && b->snap.zuschauer.aktiv &&
        a->snap.zuschauer.platz == b->snap.zuschauer.platz) {
        const ZuschauerZustand& za = a->snap.zuschauer;
        const ZuschauerZustand& zb = b->snap.zuschauer;
        ZuschauerZustand& zd = sz.zuschauer;
        const SpielerZustand& sa = za.spieler;
        const SpielerZustand& sb = zb.spieler;
        SpielerZustand& sd = zd.spieler;

        if (laenge(sb.ort - sa.ort) < 4.5f) sd.ort = mische(sa.ort, sb.ort, t);
        sd.augenhoehe = mische(sa.augenhoehe, sb.augenhoehe, t);
        sd.gier = mischeWinkelKurz(sa.gier, sb.gier, t);
        sd.neigung = mische(sa.neigung, sb.neigung, t);
        sd.rueckstossGier = mische(sa.rueckstossGier, sb.rueckstossGier, t);
        sd.rueckstossNeigung = mische(sa.rueckstossNeigung, sb.rueckstossNeigung, t);
        sd.duckAnteil = mische(sa.duckAnteil, sb.duckAnteil, t);
        sd.sprintAnteil = mische(sa.sprintAnteil, sb.sprintAnteil, t);
        sd.zielAnteil = mische(sa.zielAnteil, sb.zielAnteil, t);
        sd.atem = mische(sa.atem, sb.atem, t);
        if (sa.inspektion > 0.0f && sb.inspektion >= sa.inspektion) sd.inspektion = mische(sa.inspektion, sb.inspektion, t);
        sd.plattenAnteil = mischeAnteilVorwaerts(sa.plattenAnteil, sb.plattenAnteil, t);
        sd.messerAnteil = mischeAnteilVorwaerts(sa.messerAnteil, sb.messerAnteil, t);
        sd.wurfAnteil = mischeAnteilVorwaerts(sa.wurfAnteil, sb.wurfAnteil, t);
        sd.granateKochen = mischeAnteilVorwaerts(sa.granateKochen, sb.granateKochen, t);
        sd.stimAnteil = mischeAnteilVorwaerts(sa.stimAnteil, sb.stimAnteil, t);
        sd.kletterAnteil = (sa.klettert && sb.klettert) ? mischeAnteilVorwaerts(sa.kletterAnteil, sb.kletterAnteil, t)
                                                         : sb.kletterAnteil;
        sd.wechselAnteil = mischeAnteilVorwaerts(sa.wechselAnteil, sb.wechselAnteil, t);
        sd.hebeAufAnteil = mischeAnteilVorwaerts(sa.hebeAufAnteil, sb.hebeAufAnteil, t);
        sd.aufhebeFortschritt = mischeAnteilVorwaerts(sa.aufhebeFortschritt, sb.aufhebeFortschritt, t);
        sd.betaebtRest = (sb.betaebtRest > sa.betaebtRest) ? sb.betaebtRest : mische(sa.betaebtRest, sb.betaebtRest, t);
        sd.empRest = (sb.empRest > sa.empRest) ? sb.empRest : mische(sa.empRest, sb.empRest, t);
        sd.sentryZielAktiv = sb.sentryZielAktiv;
        if (sa.moerserZielt && sb.moerserZielt && sa.moerserZielGueltig && sb.moerserZielGueltig) {
            sd.moerserZielOrt = mische(sa.moerserZielOrt, sb.moerserZielOrt, t);
        }

        const WaffenZustand& wa = za.waffe;
        const WaffenZustand& wb = zb.waffe;
        WaffenZustand& wd = zd.waffe;
        wd.nachladeAnteil = (wa.laedtNach && wb.laedtNach) ? mischeAnteilVorwaerts(wa.nachladeAnteil, wb.nachladeAnteil, t)
                                                           : wb.nachladeAnteil;
        if (wa.laedtNach && wb.laedtNach && wb.nachladeZeit >= wa.nachladeZeit) {
            wd.nachladeZeit = mische(wa.nachladeZeit, wb.nachladeZeit, t);
        }
        if (wa.klasse == wb.klasse) {
            wd.pumpAnteil = mischeAnteilVorwaerts(wa.pumpAnteil, wb.pumpAnteil, t);
        }
        wd.zweibeinAnteil = mische(wa.zweibeinAnteil, wb.zweibeinAnteil, t);
        wd.streuungGrad = mische(wa.streuungGrad, wb.streuungGrad, t);
        wd.muendungsfeuer = wb.muendungsfeuer > wa.muendungsfeuer
                                ? wb.muendungsfeuer
                                : mische(wa.muendungsfeuer, wb.muendungsfeuer, t);
        if (zd.aktiveWaffe >= 0 && zd.aktiveWaffe < ZUSTAND_WAFFEN_PLAETZE) {
            zd.waffenPlaetze[static_cast<std::size_t>(zd.aktiveWaffe)] = wd;
        }

        const AnsichtZustand& aa = za.ansicht;
        const AnsichtZustand& ab = zb.ansicht;
        AnsichtZustand& ad = zd.ansicht;
        ad.wippPhase = mischeWinkelKurz(aa.wippPhase, ab.wippPhase, t);
        ad.wippStaerke = mische(aa.wippStaerke, ab.wippStaerke, t);
        ad.schwankGier = mische(aa.schwankGier, ab.schwankGier, t);
        ad.schwankNeigung = mische(aa.schwankNeigung, ab.schwankNeigung, t);
        ad.waffenRuck = ab.waffenRuck > aa.waffenRuck ? ab.waffenRuck : mische(aa.waffenRuck, ab.waffenRuck, t);
        ad.kameraRuck = ab.kameraRuck > aa.kameraRuck ? ab.kameraRuck : mische(aa.kameraRuck, ab.kameraRuck, t);
        ad.kameraRolle = mische(aa.kameraRolle, ab.kameraRolle, t);
        ad.landung = ab.landung > aa.landung ? ab.landung : mische(aa.landung, ab.landung, t);
    }

    // 2. Lebende Gegner butterweich zwischen Snapshot A und B interpolieren.
    std::size_t maxIdx = sz.soldaten.size();
    for (const auto& ge : b->snap.gegner) maxIdx = std::max<std::size_t>(maxIdx, static_cast<std::size_t>(ge.index) + 1);
    if (sz.soldaten.size() < maxIdx) sz.soldaten.resize(maxIdx);
    if (gegnerLauf_.size() < maxIdx) gegnerLauf_.resize(maxIdx);
    for (SoldatZustand& g : sz.soldaten) {
        g.lebt = false;
        g.leiche = false;
    }
    for (const auto& geb : b->snap.gegner) {
        SoldatZustand dst = geb.zustand;
        dst.lebt = true;
        // M5e: bis ein neuer Wert da ist, gilt die zuletzt gerechnete Laufrichtung (z. B. wenn ein Snapshot zu
        // spät kommt und es gerade kein Paar zum Ausrechnen gibt). Sonst sprängen die Beine kurz auf „geradeaus“.
        dst.lauf = gegnerLauf_[geb.index];
        if (a != b) {
            for (const auto& gea : a->snap.gegner) {
                if (gea.index != geb.index) continue;
                if (laenge(geb.zustand.figur.pos - gea.zustand.figur.pos) < 4.0f) {
                    dst.figur.pos = mische(gea.zustand.figur.pos, geb.zustand.figur.pos, t);
                    dst.figur.richtung = mischeWinkelKurz(gea.zustand.figur.richtung, geb.zustand.figur.richtung, t);
                    dst.figur.laufPhase = mischeWinkelKurz(gea.zustand.figur.laufPhase, geb.zustand.figur.laufPhase, t);
                    dst.figur.schrittWeite = mische(gea.zustand.figur.schrittWeite, geb.zustand.figur.schrittWeite, t);
                    dst.figur.anschlag = mische(gea.zustand.figur.anschlag, geb.zustand.figur.anschlag, t);
                    dst.figur.ducken = mische(gea.zustand.figur.ducken, geb.zustand.figur.ducken, t);
                    dst.figur.zucken = mische(gea.zustand.figur.zucken, geb.zustand.figur.zucken, t);
                    dst.teleportEffekt = (geb.zustand.teleportEffekt > gea.zustand.teleportEffekt)
                                             ? geb.zustand.teleportEffekt
                                             : mische(gea.zustand.teleportEffekt, geb.zustand.teleportEffekt, t);
                    dst.katanaAnteil = mischeAnteilVorwaerts(gea.zustand.katanaAnteil, geb.zustand.katanaAnteil, t);
                    dst.drohneHpAnteil = mische(gea.zustand.drohneHpAnteil, geb.zustand.drohneHpAnteil, t);
                    if (gea.zustand.typ == geb.zustand.typ &&
                        std::fabs(geb.zustand.maxGesundheit - gea.zustand.maxGesundheit) < 1.0f) {
                        dst.gesundheit = mische(gea.zustand.gesundheit, geb.zustand.gesundheit, t);
                    }
                    // M5e: Laufrichtung fürs Aussehen (Seitwärts- und Rückwärtsschritte). Sie steht nicht im Paket,
                    // also aus dem Weg zwischen den beiden Snapshots (nach der Zeit des Servers, nicht der Ankunft).
                    if (b->snap.serverTakt > a->snap.serverTakt) {
                        const float spanne =
                            static_cast<float>(b->snap.serverTakt - a->snap.serverTakt) * static_cast<float>(TAKT_DAUER);
                        const Vec3 weg = geb.zustand.figur.pos - gea.zustand.figur.pos;
                        dst.lauf = Vec3{weg.x, 0.0f, weg.z} * (1.0f / spanne);
                        gegnerLauf_[geb.index] = dst.lauf;
                    }
                }
                break;
            }
        }
        sz.soldaten[geb.index] = dst;
    }

    // 3. Fliegende Granaten weich interpolieren (Zuordnung nach gleicher Art & nächster Position,
    //    damit neu geworfene oder gerade explodierte Granaten die Interpolation der übrigen nicht abbrechen).
    sz.granaten = b->snap.granaten;
    if (a != b && !a->snap.granaten.empty() && !sz.granaten.empty()) {
        std::vector<bool> genutzt(a->snap.granaten.size(), false);
        for (auto& gb : sz.granaten) {
            std::size_t besterIdx = a->snap.granaten.size();
            float besterAbst = 4.5f;
            for (std::size_t j = 0; j < a->snap.granaten.size(); ++j) {
                if (genutzt[j]) continue;
                const auto& ga = a->snap.granaten[j];
                if (ga.art != gb.art) continue;
                const float d = laenge(gb.ort - ga.ort);
                if (d < besterAbst) {
                    besterAbst = d;
                    besterIdx = j;
                }
            }
            if (besterIdx < a->snap.granaten.size()) {
                genutzt[besterIdx] = true;
                gb.ort = mische(a->snap.granaten[besterIdx].ort, gb.ort, t);
                if (gb.art == GRANATE_SHURIKEN && gb.drehung >= a->snap.granaten[besterIdx].drehung) {
                    gb.drehung = mische(a->snap.granaten[besterIdx].drehung, gb.drehung, t);
                }
            }
        }
    }

    // 4. Aktive Sentry Guns weich zwischen Snapshot A und B interpolieren (Kopf-Drehung, Laser & Aufbau).
    sz.sentries = b->snap.sentries;
    if (a != b && !a->snap.sentries.empty() && !sz.sentries.empty()) {
        for (SentryZustand& sb : sz.sentries) {
            for (const SentryZustand& sa : a->snap.sentries) {
                if (sa.id != sb.id) continue;
                sb.gier = mischeWinkelKurz(sa.gier, sb.gier, t);
                sb.neigung = mische(sa.neigung, sb.neigung, t);
                sb.aufbauAnteil = mischeAnteilVorwaerts(sa.aufbauAnteil, sb.aufbauAnteil, t);
                sb.trefferBlitz = (sb.trefferBlitz > sa.trefferBlitz) ? sb.trefferBlitz : mische(sa.trefferBlitz, sb.trefferBlitz, t);
                sb.muendungsfeuer =
                    (sb.muendungsfeuer > sa.muendungsfeuer) ? sb.muendungsfeuer : mische(sa.muendungsfeuer, sb.muendungsfeuer, t);
                if (sa.laserAn && sb.laserAn) {
                    sb.laserEnde = mische(sa.laserEnde, sb.laserEnde, t);
                }
                break;
            }
        }
    }

    // 5. Kommandant VEX weich interpolieren (HP, Schild & Napalm-Restzeit).
    sz.vex = b->snap.vex;
    if (a != b && a->snap.vex.aktiv && b->snap.vex.aktiv) {
        sz.vex.gesundheit = mische(a->snap.vex.gesundheit, b->snap.vex.gesundheit, t);
        sz.vex.schild = mische(a->snap.vex.schild, b->snap.vex.schild, t);
        if (b->snap.vex.napalmRest <= a->snap.vex.napalmRest) {
            sz.vex.napalmRest = mische(a->snap.vex.napalmRest, b->snap.vex.napalmRest, t);
        }
    }
}

} // namespace milly
