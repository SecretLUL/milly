// Gruppe „juggernaut“: Killserie Juggernaut-Anzug (15 Kills): eigene 6-läufige Minigun (300 Schuss) und dicke
// Bonus-Panzerung, langsameres Tempo. Ablauf und Ende stehen in core/ks_juggernaut.h, Zahlen in [ks_juggernaut].
//
// Diese Datei gehört der Gruppe „juggernaut“. Die Andockpunkte werden schon aufgerufen:
//   ksJuggernautAktiviere    core/game_events.cpp, aktiviereNeueKillserie (true = Platz verbraucht)
//   ksJuggernautSpielerTakt  core/game.cpp schritt() / core/game_coop.cpp schrittKoop() je Spieler (nach den Buffs)
//   ksJuggernautWaffe        statt wechsleWaffe + bedieneWaffe: true = der Anzug führt die Waffe (die Minigun);
//                            im Koop mit Ping-Ausgleich (Lag-Compensation) – deshalb wird nur hier geschossen
//   ksJuggernautSchaden      core/game.cpp schadeSpieler ganz am Anfang (Bonus-Panzerung, Schadensfaktor)
//   ksJuggernautTempoFaktor  core/game.cpp bewegeSpieler (Lauftempo × Faktor)
//   ksJuggernautClientVorhersage core/game_coop.cpp schrittClientVorhersage (Minigun lokal mit 0 ms)
// Ohne Anzug sind alle Andockpunkte neutral (kein Zufall, keine Änderung): Aufnahmen und Prüfsummen bleiben gleich.
// Minigun-Kills zählen als KillQuelle::Killstreak (Punkte & XP ja, eigene Serie nein).
#include "core/game.h"

#include "core/net_bytes.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace netzbytes;
using namespace spielhilfe;

// Eigene Hilfsfunktionen der Gruppe (voller Zugriff auf Spiel, siehe friend in core/game.h).
struct KsJuggernautLogik {
    static const JuggernautAnzugWerte& werte(const Spiel& sp) { return sp.werte_->killstreaks.juggernaut; }

    // Ungefähre Lage der Minigun-Mündung in der Welt (die Waffe hängt rechts unten an der Hüfte).
    static Vec3 muendung(const Spiel& sp, Vec3 richtung) {
        const SpielerZustand& s = sp.z_.spieler;
        const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
        return sp.auge() + richtung * 0.95f + rechts * 0.14f + Vec3{0.0f, -0.32f, 0.0f};
    }

    // Was bedieneWaffe sonst nebenbei erledigt (wie im Messer-Zweig): kein Zielen, kein Nachladen, kein Laser;
    // Rückstoß und Wackeln klingen ab. Die Waffe aus dem Loadout bleibt sonst unberührt.
    // Im Anzug gibt es kein Sprinten (Ammar, Board #30/#37): Ein Rest im Sprint-Schuss-Puffer lässt bewegeSpieler im
    // nächsten Takt nicht sprinten (willSprinten verlangt Puffer <= 0). Server und Client-Vorhersage laufen beide hier
    // durch; legeAb bzw. das Ende in der Vorhersage setzt den Puffer wieder auf 0, dann geht Sprinten sofort wieder.
    static void haushalt(Spiel& sp) {
        SpielerZustand& s = sp.z_.spieler;
        WaffenZustand& wz = sp.z_.waffe;
        const WaffenWerte& w = sp.waffe_;
        sp.p_.sprintet = false;
        sp.p_.sprintSchussPuffer = DT; // Sprint-Sperre für den nächsten Takt
        sp.p_.atemWunsch = false;
        s.atemHaelt = false;
        s.zielAnteil = naehere(s.zielAnteil, 0.0f, DT / 0.12f);
        s.sprintAnteil = std::max(s.sprintAnteil - DT / 0.20f, 0.0f);
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        wz.pumpAnteil = 0.0f;
        wz.zweibeinAufgelegt = false;
        wz.zweibeinAnteil = naehere(wz.zweibeinAnteil, 0.0f, DT / 0.18f);
        wz.laserAn = false;
        wz.muendungsfeuer = std::max(wz.muendungsfeuer - DT / 0.05f, 0.0f);
        sp.p_.schussWunsch = 0;
        sp.p_.pumpUhr = -1.0f;
        const float faktor = std::exp(-std::max(w.rueckstossErholung, 4.0f) * DT);
        sp.p_.rueckZielGier *= faktor;
        sp.p_.rueckZielNeigung *= faktor;
        if (s.wackelGier != 0.0f || s.wackelNeigung != 0.0f) {
            s.rueckstossGier -= s.wackelGier;
            s.rueckstossNeigung -= s.wackelNeigung;
            s.wackelGier = s.wackelNeigung = 0.0f;
            sp.p_.wackelStaerke = 0.0f;
        }
        const float folge = 1.0f - std::exp(-std::max(w.rueckstossTempo, 8.0f) * DT);
        s.rueckstossGier += (sp.p_.rueckZielGier - s.rueckstossGier) * folge;
        s.rueckstossNeigung += (sp.p_.rueckZielNeigung - s.rueckstossNeigung) * folge;
        if (s.atemNot > 0.0f) s.atemNot = std::max(s.atemNot - DT, 0.0f);
        else s.atem = std::min(s.atem + DT / ATEM_ERHOLUNG, 1.0f);
    }

    // Kann die Minigun gerade schießen (Anlegen vorbei, nicht leer, Waffe oben, nicht beschäftigt)?
    static bool kannFeuern(const Spiel& sp, float anlegeRest, bool leer) {
        const SpielerZustand& s = sp.z_.spieler;
        return sp.handlungsfaehig() && anlegeRest <= 0.0f && !leer && s.ksJuggernaut.munition > 0 &&
               s.sprintAnteil <= 0.001f && !s.ksLuftschlag.napalmZielt; // Napalm-Zielgerät in der Hand: kein Feuer
    }

    // Leichter Ruck im Bild bei jedem Schuss (nur fürs Auge).
    static void ruck(Spiel& sp, int schuss) {
        AnsichtZustand& a = sp.z_.ansicht;
        a.waffenRuck = std::min(a.waffenRuck + 0.30f, 0.9f);
        a.kameraRuck = std::min(a.kameraRuck + 0.06f, 0.30f);
        a.kameraRolle += ((schuss & 1) ? 0.10f : -0.10f);
    }

    // Ein Minigun-Schuss (Server bzw. Solo): Kugel mit eigenen Werten (nicht die der Loadout-Waffe), Kill-Quelle
    // Killstreak, Leuchtspur jeder n-te Schuss, Geräusch für die Gegner.
    static void schiesse(Spiel& sp, float versatz) {
        SpielerZustand& s = sp.z_.spieler;
        KsJuggernautSpielerIntern& in = sp.p_.ksJuggernaut;
        const JuggernautAnzugWerte& w = werte(sp);
        const Spiel::QuellenWahl quelle(sp.quelle_, {KillQuelle::Killstreak, static_cast<int>(KillstreakArt::JuggernautAnzug)});
        sp.p_.trefferImSchuss = false;

        const float streuung = gradZuBogen(w.streuung) * std::sqrt(sp.zufall_.einheit());
        const float um = 2.0f * PI * sp.zufall_.einheit();
        const float gier = s.gier + s.rueckstossGier + streuung * std::cos(um);
        const float neigung =
            std::clamp(s.neigung + s.rueckstossNeigung + streuung * std::sin(um), -MAX_NEIGUNG, MAX_NEIGUNG);
        const Vec3 richtung = blickrichtung(gier, neigung);

        Spiel::KugelWerte k;
        k.schaden = w.schaden;
        k.kopfFaktor = w.kopfFaktor;
        k.koerperFaktor = 1.0f;
        k.gliederFaktor = w.gliederFaktor;
        k.reichweiteVoll = w.reichweiteVoll;
        k.reichweiteMin = std::max(w.reichweiteMin, w.reichweiteVoll + 0.01f);
        k.schadenMinFaktor = w.schadenMinFaktor;
        k.durchschlag = 0.0f;
        k.munitionGilt = false; // Munitionsart, Brand & Panzer-Faktoren der Loadout-Waffe gelten nicht
        const Vec3 ende = sp.verfolgeKugel(sp.auge(), richtung, k, versatz);

        ++in.schussZaehler;
        const Vec3 mund = muendung(sp, richtung);
        if (w.leuchtspurJede > 0 && in.schussZaehler % w.leuchtspurJede == 0) {
            sp.z_.spuren.push_back({mund, ende, 0.0f, true});
        }
        ruck(sp, in.schussZaehler);
        sp.melde(EreignisArt::MinigunSchuss, mund, 1.0f, versatz);
        sp.ereignisse_.back().richtung = richtung;
        sp.geraeusch(s.ort, sp.werte_->wahrnehmung.hoerweiteSchuss, true);
        // Keine Schuss-Statistik (wellen.schuesse): Treffer zählt verfolgeKugel nur mit munitionGilt, sonst sänke
        // die Trefferquote der Runde durch jeden Minigun-Schuss.
    }

    // Anzug ab: Minigun weg, die Waffe aus dem Loadout wird wieder gezogen.
    static void legeAb(Spiel& sp) {
        SpielerZustand& s = sp.z_.spieler;
        s.ksJuggernaut = KsJuggernautSpieler{};
        sp.p_.ksJuggernaut = KsJuggernautSpielerIntern{};
        sp.p_.sprintSchussPuffer = 0.0f; // Sprint-Sperre aufheben; sonst gäbe die Loadout-Waffe einen Puffer-Schuss ab
        sp.melde(EreignisArt::AnzugAus, s.ort);
        if (s.tot || s.amBodenLiegt || s.ausgeblutet) return;
        const int anzahl = std::clamp(sp.z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
        const int aktiv = std::clamp(sp.z_.aktiveWaffe, 0, anzahl - 1);
        sp.p_.wechselZiel = aktiv; // nur die zweite Hälfte eines Waffenwechsels: die Waffe kommt wieder hoch
        sp.p_.wechselDauer = std::max(2.0f * sp.waffen_[static_cast<std::size_t>(aktiv)].ziehen, 2.0f * DT);
        sp.p_.wechselZeit = 0.5f * sp.p_.wechselDauer;
        sp.p_.wechselGetauscht = true;
        s.wechselAnteil = 1.0f;
        sp.melde(EreignisArt::WaffeZiehen, sp.auge());
    }
};

bool Spiel::ksJuggernautAktiviere(KillstreakArt art, int platz) {
    (void)platz;
    if (art != KillstreakArt::JuggernautAnzug) return false;
    SpielerZustand& s = z_.spieler;
    KsJuggernautSpieler& j = s.ksJuggernaut;
    if (j.anzugAktiv) return false; // schon im Anzug: der Platz bleibt bereit
    const bool frei = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert && p_.messerZeit < 0.0f &&
                      s.granateInHand == 0 && s.plattenAnteil <= 0.0f && s.stimAnteil <= 0.0f &&
                      s.hebeAufAnteil <= 0.0f && !s.moerserZielt;
    if (!frei) return false;
    const JuggernautAnzugWerte& w = KsJuggernautLogik::werte(*this);
    j = KsJuggernautSpieler{};
    j.anzugAktiv = true;
    j.munition = std::max(w.munition, 1);
    j.panzerung = j.panzerungMax = std::max(w.bonusPanzerung, 1.0f);
    j.rest = w.dauer;
    p_.ksJuggernaut = KsJuggernautSpielerIntern{};
    p_.ksJuggernaut.anlegeRest = w.anlegeZeit;
    // Was die Waffe in der Hand gerade tat, bricht ab: Wechsel, Nachladen, Zielen, Messer in der Hand.
    p_.wechselZiel = -1;
    s.wechselAnteil = 0.0f;
    s.messerAusgeruestet = false;
    p_.sprintet = false;
    p_.sprintSchussPuffer = DT; // ab dem nächsten Takt kein Sprinten mehr
    s.zielAnteil = 0.0f;
    s.atemHaelt = false;
    z_.waffe.laedtNach = false;
    z_.waffe.nachladeAnteil = 0.0f;
    z_.waffe.laserAn = false;
    p_.schussWunsch = 0;
    p_.pumpUhr = -1.0f;
    melde(EreignisArt::AnzugAn, s.ort);
    return true;
}

void Spiel::ksJuggernautSpielerTakt() {
    SpielerZustand& s = z_.spieler;
    KsJuggernautSpieler& j = s.ksJuggernaut;
    KsJuggernautSpielerIntern& in = p_.ksJuggernaut;
    if (!j.anzugAktiv) return;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
        KsJuggernautLogik::legeAb(*this);
        return;
    }
    const JuggernautAnzugWerte& w = KsJuggernautLogik::werte(*this);
    in.anlegeRest = std::max(in.anlegeRest - DT, 0.0f);
    if (w.dauer > 0.0f) {
        j.rest = std::max(j.rest - DT, 0.0f);
        if (j.rest <= 0.0f) {
            KsJuggernautLogik::legeAb(*this);
            return;
        }
    }
    if (in.leerRest >= 0.0f) {
        in.leerRest -= DT;
        if (in.leerRest < 0.0f) {
            KsJuggernautLogik::legeAb(*this);
            return;
        }
    }
    // Schwere Schritte: jeder Schritt dieses Spielers in diesem Takt bekommt einen dumpfen Anzug-Schritt dazu.
    std::size_t n = ereignisse_.size();
    for (std::size_t i = 0; i < n; ++i) {
        const Ereignis ev = ereignisse_[i];
        if ((ev.art == EreignisArt::Schritt || ev.art == EreignisArt::SchrittMetall) &&
            ev.spieler == static_cast<std::int8_t>(aktiverSpieler_)) {
            melde(EreignisArt::AnzugTreffer, ev.ort, ev.staerke);
            ereignisse_.back().wert = 1;
        }
    }
}

bool Spiel::ksJuggernautWaffe(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    KsJuggernautSpieler& j = s.ksJuggernaut;
    if (!j.anzugAktiv) return false; // ohne Anzug führt die normale Waffe
    KsJuggernautSpielerIntern& in = p_.ksJuggernaut;
    const JuggernautAnzugWerte& w = KsJuggernautLogik::werte(*this);
    KsJuggernautLogik::haushalt(*this);

    const bool abzug = (e.tasten & TASTE_FEUERN) != 0;
    const bool will = abzug && KsJuggernautLogik::kannFeuern(*this, in.anlegeRest, in.leerRest >= 0.0f);
    const float vorher = j.anlauf;
    if (will) j.anlauf = std::min(j.anlauf + DT / std::max(w.anlaufZeit, DT), 1.0f);
    else j.anlauf = std::max(j.anlauf - DT / std::max(w.auslaufZeit, DT), 0.0f);
    if (will && !in.dreht) {
        in.dreht = true;
        melde(EreignisArt::MinigunAnlauf, KsJuggernautLogik::muendung(*this, blickrichtung(s.gier, s.neigung)));
    } else if (!will && in.dreht) {
        in.dreht = false;
        melde(EreignisArt::MinigunAuslauf, KsJuggernautLogik::muendung(*this, blickrichtung(s.gier, s.neigung)),
              std::max(vorher, 0.05f));
    }

    j.feuert = false;
    if (will && j.anlauf >= 1.0f) {
        const float abstand = 60.0f / std::max(w.feuerrate, 1.0f);
        in.schussUhr -= DT;
        while (in.schussUhr <= 0.0f && j.munition > 0) {
            // Der Schuss fällt irgendwo in diesem Takt; der Ton wird entsprechend verzögert.
            KsJuggernautLogik::schiesse(*this, std::clamp(in.schussUhr + DT, 0.0f, DT));
            in.schussUhr += abstand;
            --j.munition;
        }
        j.feuert = true;
        if (j.munition <= 0) {
            j.munition = 0;
            in.leerRest = std::max(w.auslaufZeit, 0.1f); // Läufe drehen sichtbar aus, dann fällt der Anzug ab
            in.dreht = false;
            melde(EreignisArt::MinigunLeer, KsJuggernautLogik::muendung(*this, blickrichtung(s.gier, s.neigung)));
        }
    } else {
        in.schussUhr = 0.0f; // voll angelaufen fällt der erste Schuss sofort
    }
    return true;
}

float Spiel::ksJuggernautSchaden(float schaden) {
    SpielerZustand& s = z_.spieler;
    KsJuggernautSpieler& j = s.ksJuggernaut;
    if (!j.anzugAktiv) return schaden;
    const JuggernautAnzugWerte& w = KsJuggernautLogik::werte(*this);
    schaden *= std::clamp(w.schadenFaktor, 0.0f, 1.0f);
    const float abgefangen = std::min(j.panzerung, schaden);
    j.panzerung -= abgefangen;
    schaden -= abgefangen;
    z_.anzeige.erlittenerSchaden += abgefangen;
    if (abgefangen > 0.0f) {
        // Ein voll abgefangener Treffer beendet schadeSpieler danach sofort: Rückmeldung (Blitz, Klang) kommt von hier.
        // Die Regeneration der Gesundheit läuft weiter (p_.ohneTreffer bleibt), weil die Gesundheit nicht sinkt.
        z_.anzeige.schadenBlitz = std::max(z_.anzeige.schadenBlitz, 0.30f);
        melde(EreignisArt::AnzugTreffer, s.ort, j.panzerungMax > 0.0f ? j.panzerung / j.panzerungMax : 0.0f);
    }
    if (j.panzerung <= 0.5f) KsJuggernautLogik::legeAb(*this); // Bonus-Panzerung aufgebraucht: Anzug fällt ab
    return schaden;
}

float Spiel::ksJuggernautTempoFaktor() const {
    const KsJuggernautSpieler& j = z_.spieler.ksJuggernaut;
    return j.anzugAktiv ? std::clamp(KsJuggernautLogik::werte(*this).tempoFaktor, 0.1f, 2.0f) : 1.0f;
}

// Koop-Client: Der Server rechnet Schüsse, Treffer und Munition. Hier läuft nur, was man sofort sehen und hören soll
// (0 ms): Anlaufen der Läufe, Mündungsfeuer, Ruck und die Minigun-Klänge (MinigunAnlauf/Schuss/Auslauf/Leer gelten
// auf dem Client als lokal vorhergesagt; der Server schickt sie dem Schützen zwar auch, sie werden dort verworfen).
bool Spiel::ksJuggernautClientVorhersage(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    KsJuggernautSpieler& j = s.ksJuggernaut; // vom letzten Snapshot (anzugAktiv, Munition, Panzerung)
    KsJuggernautSpielerIntern& in = p_.ksJuggernaut;
    if (!j.anzugAktiv) {
        if (in.clientAktiv) p_.sprintSchussPuffer = 0.0f; // Anzug eben vorbei: Sprint-Sperre aufheben, kein Puffer-Schuss
        in = KsJuggernautSpielerIntern{};
        return false;
    }
    const JuggernautAnzugWerte& w = KsJuggernautLogik::werte(*this);
    if (!in.clientAktiv) {
        in.clientAktiv = true;
        in.clientAnlegeRest = w.anlegeZeit;
        in.clientAnlauf = 0.0f;
        in.clientSchussUhr = 0.0f;
        // Wie beim Anlegen auf dem Server: ein lokal laufender Waffenwechsel/Nachladen endet hier, sonst bliebe
        // handlungsfaehig() für den ganzen Anzug falsch (wechsleWaffe läuft im Anzug nicht mehr).
        p_.wechselZiel = -1;
        s.wechselAnteil = 0.0f;
        s.zielAnteil = 0.0f;
        z_.waffe.laedtNach = false;
        z_.waffe.nachladeAnteil = 0.0f;
        p_.nachladeRest = 0.0f;
        p_.schussWunsch = 0;
        p_.pumpUhr = -1.0f;
    }
    in.clientAnlegeRest = std::max(in.clientAnlegeRest - DT, 0.0f);
    KsJuggernautLogik::haushalt(*this);

    const bool abzug = (e.tasten & TASTE_FEUERN) != 0;
    const bool will = abzug && KsJuggernautLogik::kannFeuern(*this, in.clientAnlegeRest, false);
    const Vec3 blick = blickrichtung(s.gier, s.neigung);
    const float vorher = in.clientAnlauf;
    if (will) in.clientAnlauf = std::min(in.clientAnlauf + DT / std::max(w.anlaufZeit, DT), 1.0f);
    else in.clientAnlauf = std::max(in.clientAnlauf - DT / std::max(w.auslaufZeit, DT), 0.0f);
    if (j.munition <= 0 && !in.clientLeerGemeldet) {
        in.clientLeerGemeldet = true;
        in.clientDreht = false; // wie Server (Z. 261): bei leerer Munition nur MinigunLeer, kein doppeltes Auslauf-Ereignis
        melde(EreignisArt::MinigunLeer, KsJuggernautLogik::muendung(*this, blick));
    }
    if (will && !in.clientDreht) {
        in.clientDreht = true;
        melde(EreignisArt::MinigunAnlauf, KsJuggernautLogik::muendung(*this, blick));
    } else if (!will && in.clientDreht) {
        in.clientDreht = false;
        melde(EreignisArt::MinigunAuslauf, KsJuggernautLogik::muendung(*this, blick), std::max(vorher, 0.05f));
    }
    bool feuert = false;
    if (will && in.clientAnlauf >= 1.0f) {
        const float abstand = 60.0f / std::max(w.feuerrate, 1.0f);
        in.clientSchussUhr -= DT;
        while (in.clientSchussUhr <= 0.0f) {
            ++in.schussZaehler;
            KsJuggernautLogik::ruck(*this, in.schussZaehler);
            melde(EreignisArt::MinigunSchuss, KsJuggernautLogik::muendung(*this, blick), 1.0f,
                  std::clamp(in.clientSchussUhr + DT, 0.0f, DT));
            ereignisse_.back().richtung = blick;
            in.clientSchussUhr += abstand;
        }
        feuert = true;
    } else {
        in.clientSchussUhr = 0.0f;
    }
    // Lokalen Stand in den sichtbaren Zustand schreiben (HUD, 1.-Person), bis der nächste Snapshot kommt.
    j.anlauf = in.clientAnlauf;
    j.feuert = feuert;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Netz (Protokoll v14). Format gehört der Gruppe; schreibe/lese immer zusammen ändern.
// Flag-Byte: Bit 0 = Anzug an, Bit 1 = Minigun feuert (kein Byte mehr als im Grundgerüst).
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t ksJuggernautMitspielerBits(const KsJuggernautSpieler& s) {
    return static_cast<std::uint8_t>((s.anzugAktiv ? 1u : 0u) | (s.anzugAktiv && s.feuert ? 2u : 0u));
}

bool hatKsJuggernautSpieler(const KsJuggernautSpieler& s) {
    return s.anzugAktiv || s.anlauf > 0.005f;
}

void schreibeKsJuggernautSpieler(Schreiber& w, const KsJuggernautSpieler& s) {
    w.u8(static_cast<std::uint8_t>((s.anzugAktiv ? 1u : 0u) | (s.feuert ? 2u : 0u)));
    w.uvar(static_cast<std::uint32_t>(std::max(s.munition, 0)));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.panzerung, 0.0f, 65535.0f)), 0l, 65535l)));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.panzerungMax, 0.0f, 65535.0f)), 0l, 65535l)));
    w.u8(packeNorm8(s.anlauf));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.rest, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
}

bool leseKsJuggernautSpieler(Leser& r, KsJuggernautSpieler& s) {
    s = KsJuggernautSpieler{};
    std::uint8_t f = 0, anlauf = 0;
    std::uint32_t mun = 0;
    std::uint16_t pz = 0, pzMax = 0, rest = 0;
    if (!r.u8(f) || !r.uvar(mun) || !r.u16(pz) || !r.u16(pzMax) || !r.u8(anlauf) || !r.u16(rest)) return false;
    s.anzugAktiv = (f & 1u) != 0u;
    s.feuert = (f & 2u) != 0u;
    s.munition = static_cast<int>(std::min<std::uint32_t>(mun, 100000u));
    s.panzerung = static_cast<float>(pz);
    s.panzerungMax = static_cast<float>(pzMax);
    s.anlauf = entpackeNorm8(anlauf);
    s.rest = static_cast<float>(rest) * 0.1f;
    return true;
}

bool hatKsJuggernautWelt(const KsJuggernautWelt& w) {
    return w.reserviert != 0;
}

void schreibeKsJuggernautWelt(Schreiber& w, const KsJuggernautWelt& welt) {
    w.u8(welt.reserviert);
}

bool leseKsJuggernautWelt(Leser& r, KsJuggernautWelt& welt) {
    welt = KsJuggernautWelt{};
    return r.u8(welt.reserviert);
}

} // namespace milly
