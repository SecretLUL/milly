// Gruppe „luftschlag“ (Welle 2, 29.11.2026): Killserien Stör-Impuls (EMP-Überflug, 6 Kills) und
// Napalm-Schlag (10 Kills, per Laser gesetzt wie der Mörser).
//
// Diese Datei gehört der Gruppe „luftschlag“. Die Andockpunkte (Aufrufe stehen in den gemeinsamen Dateien):
//   ksLuftschlagAktiviere     core/game_events.cpp, aktiviereNeueKillserie: Taste des Platzes, Platz bereit.
//                             Stör-Impuls: Überflug startet, Platz verbraucht (true). Napalm: Zielgerät ziehen (false);
//                             das Bereit-Bit löscht erst das Bestätigen.
//   ksLuftschlagZielen        core/game_events.cpp, bedieneKillstreaks: jeden Takt (außer Mörser-Zielen oder EMP);
//                             true = Zielgerät aktiv, alle anderen Killserien-Tasten ruhen.
//   ksLuftschlagWeltTakt      einmal pro Takt im Wellen-Modus (vor bewegeMoerser): Abbruch bei Tod/Am-Boden/EMP,
//                             Überflug + kartenweiter Impuls, Debuff-Zeiten, Napalm-Anflug, Brand & Schaden.
//   ksStoerImpulsTrefferFaktor core/game_enemies.cpp gegnerSchiesst (Trefferchance × Faktor)
//   ksStoerImpulsTempoFaktor  core/game_enemies.cpp setzeLaufziel (Lauftempo × Faktor)
//   ksLuftschlagClientVorhersage core/game_coop.cpp schrittClientVorhersage (Koop-Client, 0 ms Zielgerät)
//
// Waffe sperren ohne fremde Dateien: Solange das Napalm-Zielgerät gezogen ist, hält diese Datei
// p_.ausruestungSperre jeden Takt kurz über 0. Dann ist der Spieler nicht „handlungsfähig“ (core/game.cpp): kein Schuss,
// kein Zielen (Rechtsklick = Abbrechen), kein Nachladen. Bestätigen sperrt 0,25 s, Abbrechen 0,18 s (wie der Mörser).
// Kills durch Napalm zählen als KillQuelle::Killstreak (nicht für die eigene Serie, Bugfix 29.11.2026).
#include "core/game.h"

#include "core/net_bytes.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace netzbytes;
using namespace spielhilfe;

namespace {

constexpr float NAPALM_NACHBRENNEN = 0.6f;   // so lange brennt ein Gegner nach, der den Teppich verlässt
constexpr float NAPALM_KNISTER_TAKT = 2.5f;  // alle so viele Sekunden ein Knister-Ereignis je Teppich (Klang)
constexpr float NAPALM_HOEHE_UNTEN = 0.6f;   // Gegner-Füße dürfen so weit unter der Aufschlag-Höhe stehen
constexpr float NAPALM_HOEHE_OBEN = 1.8f;    // … und so weit darüber (Stufe, Kiste), sonst brennt er nicht
constexpr int NAPALM_MELDUNGEN_PRO_TAKT = 2; // „Gegner fängt Feuer“ sparsam melden

constexpr std::array<Taste, KILLSTREAK_PLAETZE> STREAK_TASTEN = {TASTE_STREAK_1, TASTE_STREAK_2, TASTE_STREAK_3};

bool maskeBit(const std::vector<std::uint8_t>& m, std::size_t i) {
    const std::size_t b = i / 8;
    return b < m.size() && ((m[b] >> (i % 8)) & 1u) != 0u;
}

std::uint16_t packeHundertstel16(float sekunden) {
    return static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(sekunden, 0.0f, 655.0f) * 100.0f), 0l, 65500l));
}

float entpackeHundertstel16(std::uint16_t v) {
    return static_cast<float>(v) * 0.01f;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Teppich-Geometrie (Kern und Darstellung rechnen gleich)
// ---------------------------------------------------------------------------------------------------------------------

NapalmLage napalmLage(const NapalmFlaeche& f, Vec3 punkt) {
    const float dx = std::sin(f.richtung), dz = std::cos(f.richtung); // Flugrichtung (Gier 0 = +Z)
    const float px = punkt.x - f.mitte.x, pz = punkt.z - f.mitte.z;
    // quer = nach rechts (wie main.cpp: rechts = {-cos(gier), 0, sin(gier)})
    return {px * dx + pz * dz, -px * dz + pz * dx};
}

bool imNapalmTeppich(const NapalmFlaeche& f, Vec3 punkt, float rand) {
    const NapalmLage l = napalmLage(f, punkt);
    return std::fabs(l.laengs) <= 0.5f * f.laenge + rand && std::fabs(l.quer) <= 0.5f * f.breite + rand;
}

float napalmZuendAnteil(const NapalmFlaeche& f) {
    if (f.vorwarnung > 0.0f) return 0.0f;
    return std::clamp(f.alter / NAPALM_ZUENDDAUER, 0.0f, 1.0f);
}

bool napalmBrenntBei(const NapalmFlaeche& f, Vec3 punkt) {
    if (f.vorwarnung > 0.0f || f.alter >= f.dauer || !imNapalmTeppich(f, punkt)) return false;
    const NapalmLage l = napalmLage(f, punkt);
    return l.laengs + 0.5f * f.laenge <= napalmZuendAnteil(f) * f.laenge;
}

int napalmZellenLaengs(const NapalmFlaeche& f) {
    return std::clamp(static_cast<int>(std::ceil(f.laenge / NAPALM_ZELLE - 0.01f)), 1, 64);
}

int napalmZellenQuer(const NapalmFlaeche& f) {
    return std::clamp(static_cast<int>(std::ceil(f.breite / NAPALM_ZELLE - 0.01f)), 1, 32);
}

Vec3 napalmZellenMitte(const NapalmFlaeche& f, int i, int j) {
    const int nl = napalmZellenLaengs(f), nq = napalmZellenQuer(f);
    const float laengs = -0.5f * f.laenge + (static_cast<float>(i) + 0.5f) * f.laenge / static_cast<float>(nl);
    const float quer = -0.5f * f.breite + (static_cast<float>(j) + 0.5f) * f.breite / static_cast<float>(nq);
    const float dx = std::sin(f.richtung), dz = std::cos(f.richtung);
    // zurück aus (laengs, quer): x = laengs * dx - quer * dz, z = laengs * dz + quer * dx
    return {f.mitte.x + laengs * dx - quer * dz, f.mitte.y, f.mitte.z + laengs * dz + quer * dx};
}

bool stoerImpulsBetroffen(const KsLuftschlagWelt& w, std::size_t gegner) {
    return maskeBit(w.stoerMaske, gegner);
}

// ---------------------------------------------------------------------------------------------------------------------
// Helfer mit vollem Zugriff auf Spiel (friend)
// ---------------------------------------------------------------------------------------------------------------------

float KsLuftschlagLogik::debuffRest(const Spiel& spiel, std::size_t gegner) {
    const std::vector<float>& d = spiel.ksLuftschlagWelt_.gegnerDebuff;
    return gegner < d.size() ? d[gegner] : 0.0f;
}

float KsLuftschlagLogik::trefferFaktor(const Spiel& spiel, std::size_t gegner) {
    return spiel.ksStoerImpulsTrefferFaktor(gegner);
}

float KsLuftschlagLogik::tempoFaktor(const Spiel& spiel, std::size_t gegner) {
    return spiel.ksStoerImpulsTempoFaktor(gegner);
}

int KsLuftschlagLogik::napalmPlatz(const Spiel& spiel) {
    for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
        if (spiel.loadout_.killstreaks[static_cast<std::size_t>(platz)] == KillstreakArt::Napalm &&
            (spiel.z_.spieler.streakBereitMaske & static_cast<std::uint8_t>(1u << platz)) != 0u) {
            return platz;
        }
    }
    return -1;
}

std::vector<float> KsLuftschlagLogik::napalmHoehen(const Spiel& spiel, std::size_t flaeche) {
    const auto& h = spiel.ksLuftschlagWelt_.napalmHoehen;
    return flaeche < h.size() ? h[flaeche] : std::vector<float>{};
}

bool KsLuftschlagLogik::beschaeftigt(const Spiel& spiel, bool client) {
    const SpielerZustand& s = spiel.z_.spieler;
    const bool messer = client ? s.messerAnteil > 0.0f : spiel.p_.messerZeit >= 0.0f;
    return s.klettert || messer || s.granateInHand != 0 || s.plattenAnteil > 0.0f || s.stimAnteil > 0.0f ||
           s.hebeAufAnteil > 0.0f || s.moerserZielt;
}

void KsLuftschlagLogik::aktualisiereZiel(Spiel& spiel) {
    SpielerZustand& s = spiel.z_.spieler;
    KsLuftschlagSpieler& k = s.ksLuftschlag;
    if (!k.napalmZielt) {
        k.napalmZielGueltig = false;
        k.napalmDachBlockiert = false;
        return;
    }
    const NapalmWerte& nw = spiel.werte_->killstreaks.napalm;
    k.napalmRichtung = s.gier; // der Teppich liegt in Blickrichtung
    const Vec3 blick = blickrichtung(s.gier, s.neigung);
    const StrahlTreffer treffer = spiel.physik_.strahl(spiel.auge(), blick, std::max(nw.zielReichweite, 5.0f));
    if (!treffer.getroffen || treffer.entfernung < 2.0f) {
        k.napalmZielGueltig = false;
        k.napalmDachBlockiert = false;
        return;
    }
    Vec3 ziel = treffer.ort;
    // Bei steiler Wand/Container-Seite auf den Boden direkt davor projizieren (wie der Mörser).
    if (treffer.normale.y < 0.45f) {
        const Vec3 vorWand = treffer.ort + treffer.normale * 0.25f + Vec3{0.0f, 0.45f, 0.0f};
        const StrahlTreffer boden = spiel.physik_.strahl(vorWand, Vec3{0.0f, -1.0f, 0.0f}, 24.0f);
        if (boden.getroffen) ziel = boden.ort;
    }
    k.napalmZielOrt = ziel;
    k.napalmZielGueltig = true;
    // Freier Himmel? Strahl gerade nach oben (50 m) prüft Hallen-/Bürodach & Überhänge (wie der Mörser).
    const StrahlTreffer himmel = spiel.physik_.strahl(ziel + Vec3{0.0f, 0.35f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}, 50.0f);
    k.napalmDachBlockiert = himmel.getroffen;
}

void KsLuftschlagLogik::beendeZielen(Spiel& spiel, float sperre) {
    KsLuftschlagSpieler& k = spiel.z_.spieler.ksLuftschlag;
    k.napalmZielt = false;
    k.napalmZielGueltig = false;
    k.napalmDachBlockiert = false;
    spiel.p_.ksLuftschlag.napalmPlatz = -1;
    if (sperre > 0.0f) spiel.p_.ausruestungSperre = std::max(spiel.p_.ausruestungSperre, sperre);
}

void KsLuftschlagLogik::zieheZielgeraet(Spiel& spiel, int platz) {
    SpielerZustand& s = spiel.z_.spieler;
    s.ksLuftschlag.napalmZielt = true;
    spiel.p_.ksLuftschlag.napalmPlatz = platz;
    s.zielAnteil = 0.0f;
    s.messerAusgeruestet = false; // sonst würde der Linksklick (Bestätigen) zugleich zustechen
    s.inspektion = 0.0f;
    spiel.z_.waffe.laedtNach = false;
    spiel.z_.waffe.nachladeAnteil = 0.0f;
    spiel.p_.nachladeRest = 0.0f;
    spiel.p_.wechselZiel = -1;
    s.wechselAnteil = 0.0f;
    spiel.p_.ausruestungSperre = std::max(spiel.p_.ausruestungSperre, 2.0f * DT);
    spiel.p_.ksLuftschlag.feldLadungVorher = s.feldLadung;
    aktualisiereZiel(spiel);
}

void KsLuftschlagLogik::bestaetige(Spiel& spiel, int platz) {
    SpielerZustand& s = spiel.z_.spieler;
    const KsLuftschlagSpieler& k = s.ksLuftschlag;
    const NapalmWerte& nw = spiel.werte_->killstreaks.napalm;
    KsLuftschlagWelt& w = spiel.z_.feldKs.luftschlag;
    auto& hoehen = spiel.ksLuftschlagWelt_.napalmHoehen;
    hoehen.resize(w.napalm.size());
    // Voll (6 gleichzeitig, nur im großen Koop denkbar): die älteste Fläche macht Platz.
    while (w.napalm.size() >= MAX_NAPALM_FLAECHEN) {
        w.napalm.erase(w.napalm.begin());
        hoehen.erase(hoehen.begin());
    }

    NapalmFlaeche f;
    f.besitzer = static_cast<std::int8_t>(spiel.aktiverSpieler_);
    f.mitte = k.napalmZielOrt;
    f.richtung = k.napalmRichtung;
    f.laenge = std::max(nw.laenge, 1.0f);
    f.breite = std::max(nw.breite, 1.0f);
    f.vorwarnung = std::max(nw.vorwarnung, 0.2f);
    f.alter = 0.0f;
    f.dauer = std::max(nw.dauer, 0.5f);

    // Wo landet das Napalm je Raster-Zelle? Von oben nach unten: auf dem, was zuerst im Weg ist (Boden, Container,
    // Dach). Unter einem Dach brennt es also nicht, auf einem Container schon.
    const int nl = napalmZellenLaengs(f), nq = napalmZellenQuer(f);
    std::vector<float> h(static_cast<std::size_t>(nl * nq), f.mitte.y);
    for (int i = 0; i < nl; ++i) {
        for (int j = 0; j < nq; ++j) {
            const Vec3 c = napalmZellenMitte(f, i, j);
            const StrahlTreffer t =
                spiel.physik_.strahl(Vec3{c.x, f.mitte.y + 30.0f, c.z}, Vec3{0.0f, -1.0f, 0.0f}, 60.0f);
            if (t.getroffen) h[static_cast<std::size_t>(i * nq + j)] = t.ort.y;
        }
    }
    w.napalm.push_back(f);
    hoehen.push_back(std::move(h));

    s.streakBereitMaske = static_cast<std::uint8_t>(s.streakBereitMaske & ~(1u << platz));

    // Kein XP fürs Bestätigen (Ammar, 29.11.2026); Kills im Teppich geben Punkte und XP wie bisher.
    // spieler = aktiverSpieler_ (koop_server verteilt NapalmAnforderung an alle; Team-Hinweis „X aktiviert …“).
    spiel.melde(EreignisArt::NapalmAnforderung, f.mitte, f.laenge);
    spiel.ereignisse_.back().richtung = blickrichtung(f.richtung, 0.0f);
    beendeZielen(spiel, 0.25f);
}

// Napalm-Zielgerät, je Takt (Server/Solo). true = Eingabe verbraucht.
bool KsLuftschlagLogik::bedieneZielen(Spiel& spiel, const Eingabe& e) {
    SpielerZustand& s = spiel.z_.spieler;
    if (!s.ksLuftschlag.napalmZielt) return false;
    const int platz = napalmPlatz(spiel);
    if (platz < 0 || beschaeftigt(spiel, false)) {
        beendeZielen(spiel, 0.0f);
        return true;
    }
    const std::uint32_t vorher = spiel.p_.tastenVorher;
    // [C] wie beim Mörser-Zielen (core/game_field.cpp): War die Feld-Ausrüstung voll, wird sie in diesem Takt schon
    // benutzt (bedieneFeldAusruestung läuft vorher) und das Zielgerät wird ohne Verbrauch weggesteckt. Voll heißt:
    // noch voll (Art ohne Wirkung) oder gerade benutzt (Ladung seit dem letzten Takt gefallen).
    if (neuGedrueckt(e.tasten, vorher, TASTE_FELD_AUSRUESTUNG) &&
        (s.feldLadung >= 0.999f || spiel.p_.ksLuftschlag.feldLadungVorher - s.feldLadung > 0.5f)) {
        beendeZielen(spiel, 0.0f);
        return false;
    }
    // Mörser-Taste (bereiter Platz): Napalm wegstecken und den Mörser ziehen lassen (wie die Client-Vorhersage, die
    // den Mörser zuerst bedient). false = bedieneKillstreaks wertet die Tasten in diesem Takt normal aus.
    if (moerserTasteGedrueckt(spiel, e)) {
        beendeZielen(spiel, 0.0f);
        return false;
    }
    aktualisiereZiel(spiel);
    spiel.p_.ausruestungSperre = std::max(spiel.p_.ausruestungSperre, 2.0f * DT); // Waffe ruht (kein Schuss, kein Zielen)
    spiel.p_.ksLuftschlag.feldLadungVorher = s.feldLadung;

    const bool abbrechen = neuGedrueckt(e.tasten, vorher, TASTE_ZIELEN) ||
                           neuGedrueckt(e.tasten, vorher, STREAK_TASTEN[static_cast<std::size_t>(platz)]) ||
                           neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_1) ||
                           neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_2) ||
                           neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_3) ||
                           neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_WECHSEL) ||
                           neuGedrueckt(e.tasten, vorher, TASTE_WAFFE_MESSER);
    if (abbrechen) {
        beendeZielen(spiel, 0.18f);
        spiel.melde(EreignisArt::WaffeZiehen, spiel.auge());
        return true;
    }
    if (neuGedrueckt(e.tasten, vorher, TASTE_FEUERN)) {
        const KsLuftschlagSpieler& k = s.ksLuftschlag;
        if (k.napalmZielGueltig && !k.napalmDachBlockiert) {
            bestaetige(spiel, platz);
        } else {
            spiel.melde(EreignisArt::LeerKlick, spiel.auge()); // kein Ziel / Dach im Weg: Anforderung abgelehnt
        }
    }
    return true;
}

bool KsLuftschlagLogik::moerserTasteGedrueckt(const Spiel& spiel, const Eingabe& e) {
    for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
        if (spiel.loadout_.killstreaks[static_cast<std::size_t>(platz)] == KillstreakArt::Moerserschlag &&
            (spiel.z_.spieler.streakBereitMaske & static_cast<std::uint8_t>(1u << platz)) != 0u &&
            neuGedrueckt(e.tasten, spiel.p_.tastenVorher, STREAK_TASTEN[static_cast<std::size_t>(platz)])) {
            return true;
        }
    }
    return false;
}

bool KsLuftschlagLogik::starteStoerImpuls(Spiel& spiel) {
    KsLuftschlagWelt& w = spiel.z_.feldKs.luftschlag;
    if (w.stoerImpulsAnflug > 0.0f) return false; // ein Überflug läuft schon: Platz bleibt bereit
    const StoerImpulsWerte& sw = spiel.werte_->killstreaks.stoerImpuls;
    w.stoerImpulsAnflug = std::max(sw.vorwarnung, 0.1f);
    w.stoerImpulsBesitzer = static_cast<std::int8_t>(spiel.aktiverSpieler_);
    // Kein XP fürs Auslösen (Ammar, 29.11.2026).
    // spieler = aktiverSpieler_ (Welt-Ereignis: alle hören den Überflug; Team-Hinweis „X aktiviert Stör-Impuls“).
    spiel.melde(EreignisArt::StoerImpulsAnflug, spiel.z_.spieler.ort, w.stoerImpulsAnflug);
    return true;
}

void KsLuftschlagLogik::loeseImpulsAus(Spiel& spiel) {
    const StoerImpulsWerte& sw = spiel.werte_->killstreaks.stoerImpuls;
    KsLuftschlagWelt& w = spiel.z_.feldKs.luftschlag;
    std::vector<float>& debuff = spiel.ksLuftschlagWelt_.gegnerDebuff;
    debuff.resize(std::max(debuff.size(), spiel.z_.soldaten.size()), 0.0f);
    int betroffen = 0;
    for (std::size_t i = 0; i < spiel.z_.soldaten.size(); ++i) {
        SoldatZustand& g = spiel.z_.soldaten[i];
        Spiel::SoldatIntern& in = spiel.soldaten_[i];
        if (!g.lebt || g.puppe || in.frei) continue;
        // Bosse (Juggernaut, Pyromane, Phantom, Techniker, Kommandant VEX) spüren nur eine abgeschwächte Wirkung.
        const float f = istBossGegner(g.typ) ? std::clamp(sw.bossFaktor, 0.0f, 1.0f) : 1.0f;
        const float stun = std::max(sw.stunDauer, 0.0f) * f;
        const float deb = std::max(sw.debuffDauer, 0.0f) * f;
        if (stun > 0.0f) {
            // Kurz-Stun über „geblendet“: Der Gegner sieht, läuft, denkt und schießt nicht (alle Gegner-Arten).
            g.geblendet = std::max(g.geblendet, stun);
            in.lampenZeit = 0.0f;
            if (spiel.karte_.wellen) spiel.navFuerSoldat(i).halteAn(in.laeufer);
        }
        debuff[i] = std::max(debuff[i], deb);
        g.figur.zucken = 1.0f; // sichtbares Zusammenzucken (auch auf Koop-Clients)
        // Spezialisten gezielt stören.
        switch (g.typ) {
        case GegnerTyp::Schildtraeger:
            // Der Schild klappt zur Seite (wie nach einer Blendgranate).
            in.taumelUhr = std::max(in.taumelUhr, std::max(stun, spiel.werte_->schildtraeger.taumelBlend));
            g.schildOffen = std::max(g.schildOffen, 0.85f);
            break;
        case GegnerTyp::Juggernaut:
            // Minigun unterbrochen: Anlauf verloren, die Läufe müssen erst abkühlen.
            in.zielUhr = 0.0f;
            in.imFeuerstoss = 0;
            in.schussUhr = 0.0f;
            in.pause = std::max(in.pause, std::max(spiel.werte_->juggernaut.abkuehlen, stun));
            break;
        case GegnerTyp::Sniper:
        case GegnerTyp::Grenadier:
            in.zielUhr = 0.0f; // Anschlag/Zielen verloren, muss neu anlegen
            break;
        default:
            break;
        }
        ++betroffen;
    }
    w.stoerImpulsRest = std::max(sw.debuffDauer, 0.0f);
    spiel.melde(EreignisArt::StoerImpulsTreffer, STOER_IMPULS_MITTE, std::max(sw.stunDauer, 0.0f));
    spiel.ereignisse_.back().spieler = w.stoerImpulsBesitzer;
    spiel.ereignisse_.back().wert = betroffen;
}

void KsLuftschlagLogik::taktStoerImpuls(Spiel& spiel) {
    KsLuftschlagWelt& w = spiel.z_.feldKs.luftschlag;
    std::vector<float>& debuff = spiel.ksLuftschlagWelt_.gegnerDebuff;
    debuff.resize(std::max(debuff.size(), spiel.z_.soldaten.size()), 0.0f);
    for (std::size_t i = 0; i < debuff.size(); ++i) {
        // Tote und frei gewordene Plätze verlieren die Wirkung sofort: Wer danach neu erscheint, ist nicht betroffen.
        if (i >= spiel.z_.soldaten.size() || !spiel.z_.soldaten[i].lebt || spiel.soldaten_[i].frei) {
            debuff[i] = 0.0f;
            continue;
        }
        debuff[i] = std::max(debuff[i] - DT, 0.0f);
    }
    w.stoerImpulsRest = std::max(w.stoerImpulsRest - DT, 0.0f);
    if (w.stoerImpulsAnflug > 0.0f) {
        w.stoerImpulsAnflug -= DT;
        if (w.stoerImpulsAnflug <= 0.0f) {
            w.stoerImpulsAnflug = 0.0f;
            loeseImpulsAus(spiel);
        }
    }
    // Maske für Netz & Darstellung (nur bis MAX_STOER_MASKE_BYTES * 8 Gegner-Plätze).
    w.stoerMaske.clear();
    const std::size_t n = std::min(debuff.size(), MAX_STOER_MASKE_BYTES * 8);
    for (std::size_t i = 0; i < n; ++i) {
        if (debuff[i] <= 0.0f) continue;
        if (w.stoerMaske.size() <= i / 8) w.stoerMaske.resize(i / 8 + 1, 0u);
        w.stoerMaske[i / 8] = static_cast<std::uint8_t>(w.stoerMaske[i / 8] | (1u << (i % 8)));
    }
    if (w.stoerImpulsAnflug <= 0.0f && w.stoerImpulsRest <= 0.0f && w.stoerMaske.empty()) w.stoerImpulsBesitzer = -1;
}

bool KsLuftschlagLogik::stehtImTeppich(const NapalmFlaeche& f, const std::vector<float>& hoehen, Vec3 fuesse) {
    const NapalmLage l = napalmLage(f, fuesse);
    if (std::fabs(l.laengs) > 0.5f * f.laenge || std::fabs(l.quer) > 0.5f * f.breite) return false;
    const int nl = napalmZellenLaengs(f), nq = napalmZellenQuer(f);
    const int i = std::clamp(static_cast<int>((l.laengs + 0.5f * f.laenge) / f.laenge * static_cast<float>(nl)), 0, nl - 1);
    const int j = std::clamp(static_cast<int>((l.quer + 0.5f * f.breite) / f.breite * static_cast<float>(nq)), 0, nq - 1);
    const std::size_t idx = static_cast<std::size_t>(i * nq + j);
    const float h = idx < hoehen.size() ? hoehen[idx] : f.mitte.y;
    return fuesse.y >= h - NAPALM_HOEHE_UNTEN && fuesse.y <= h + NAPALM_HOEHE_OBEN;
}

void KsLuftschlagLogik::taktNapalm(Spiel& spiel) {
    KsLuftschlagWelt& w = spiel.z_.feldKs.luftschlag;
    const NapalmWerte& nw = spiel.werte_->killstreaks.napalm;
    auto& hoehen = spiel.ksLuftschlagWelt_.napalmHoehen;
    hoehen.resize(w.napalm.size());
    std::vector<float>& brand = spiel.ksLuftschlagWelt_.gegnerBrand;
    brand.resize(std::max(brand.size(), spiel.z_.soldaten.size()), 0.0f);

    // Nachbrennen: SoldatZustand::brennt selbst pflegen (der Spielkern lässt es nur über brandRest abklingen).
    for (std::size_t i = 0; i < brand.size(); ++i) {
        if (brand[i] <= 0.0f) continue;
        if (i >= spiel.z_.soldaten.size() || !spiel.z_.soldaten[i].lebt) {
            brand[i] = 0.0f;
            continue;
        }
        brand[i] = std::max(brand[i] - DT, 0.0f);
        SoldatZustand& g = spiel.z_.soldaten[i];
        if (brand[i] > 0.0f) {
            g.brennt = std::max(g.brennt, brand[i]);
        } else if (spiel.soldaten_[i].brandRest <= 0.0f) {
            g.brennt = 0.0f;
        }
    }

    int meldungen = 0;
    for (std::size_t k = 0; k < w.napalm.size();) {
        NapalmFlaeche& f = w.napalm[k];
        if (f.vorwarnung > 0.0f) {
            f.vorwarnung -= DT;
            if (f.vorwarnung > 0.0f) {
                ++k;
                continue;
            }
            f.vorwarnung = 0.0f;
            f.alter = 0.0f;
            spiel.melde(EreignisArt::NapalmEinschlag, f.mitte, f.laenge);
            spiel.ereignisse_.back().spieler = f.besitzer;
            spiel.ereignisse_.back().richtung = blickrichtung(f.richtung, 0.0f);
        } else {
            const float vorher = f.alter;
            f.alter += DT;
            // Knistern (Klang) in regelmäßigen Abständen, solange es brennt.
            if (std::floor(vorher / NAPALM_KNISTER_TAKT) != std::floor(f.alter / NAPALM_KNISTER_TAKT) &&
                f.alter < f.dauer - 0.5f) {
                spiel.melde(EreignisArt::NapalmBrennt, f.mitte, 1.0f);
                spiel.ereignisse_.back().spieler = f.besitzer;
                spiel.ereignisse_.back().wert = 1;
            }
        }
        if (f.alter >= f.dauer) {
            w.napalm.erase(w.napalm.begin() + static_cast<std::ptrdiff_t>(k));
            hoehen.erase(hoehen.begin() + static_cast<std::ptrdiff_t>(k));
            continue;
        }
        const NapalmFlaeche fl = f; // Kopie: Kills können Ereignisse/Listen verändern
        const std::vector<float> fh = hoehen[k];

        // Gegner im brennenden Teppich: Brandschaden, dem Auslöser gutgeschrieben (zählt nicht für die Serie).
        {
            const Spiel::SpielerKontextWechsel kontext(spiel, fl.besitzer);
            const Spiel::QuellenWahl quelle(spiel.quelle_, {KillQuelle::Killstreak, static_cast<int>(KillstreakArt::Napalm)});
            const float schaden = std::max(nw.schadenProSek, 0.0f) * DT;
            for (std::size_t i = 0; i < spiel.z_.soldaten.size(); ++i) {
                SoldatZustand& g = spiel.z_.soldaten[i];
                if (!g.lebt || g.puppe || spiel.soldaten_[i].frei) continue;
                if (!napalmBrenntBei(fl, g.figur.pos) || !stehtImTeppich(fl, fh, g.figur.pos)) continue;
                const bool neu = i < brand.size() && brand[i] <= 0.0f;
                if (i < brand.size()) brand[i] = NAPALM_NACHBRENNEN;
                g.brennt = std::max(g.brennt, NAPALM_NACHBRENNEN);
                const Vec3 ort = g.figur.pos + Vec3{0.0f, 0.85f, 0.0f};
                if (schaden > 0.0f) {
                    spiel.schadeSoldat(i, schaden, static_cast<int>(TeilArt::Brust), ort, {}, Spiel::TrefferArt::Brand,
                                       false);
                }
                if (neu && meldungen < NAPALM_MELDUNGEN_PRO_TAKT) {
                    ++meldungen;
                    spiel.melde(EreignisArt::NapalmBrennt, ort, 0.6f);
                    spiel.ereignisse_.back().spieler = fl.besitzer;
                    spiel.ereignisse_.back().wert = 0;
                }
            }
        }

        // Spieler: standardmäßig kein Schaden (spieler_schaden_faktor = 0).
        const float spielerSchaden = std::max(nw.schadenProSek, 0.0f) * std::max(nw.spielerSchadenFaktor, 0.0f) * DT;
        if (spielerSchaden > 0.0f) {
            auto pruefeSpieler = [&]() {
                const SpielerZustand& s = spiel.z_.spieler;
                if (s.tot || s.ausgeblutet || spiel.unverwundbar_) return;
                if (napalmBrenntBei(fl, s.ort) && stehtImTeppich(fl, fh, s.ort)) spiel.schadeSpieler(spielerSchaden, fl.mitte);
            };
            if (!spiel.koopAktiv_) {
                pruefeSpieler();
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (!spiel.istSpielerZielbar(p)) continue;
                    const Spiel::SpielerKontextWechsel kontext(spiel, p);
                    pruefeSpieler();
                }
            }
        }
        ++k;
    }
}

void KsLuftschlagLogik::pflegeZielgeraete(Spiel& spiel) {
    // ksLuftschlagZielen läuft nicht bei Tod, Am-Boden oder EMP: Das Zielgerät hier sauber wegstecken.
    auto pruefe = [](SpielerZustand& s) {
        if (!s.ksLuftschlag.napalmZielt) return;
        if (s.tot || s.amBodenLiegt || s.ausgeblutet || s.empRest > 0.0f) s.ksLuftschlag = KsLuftschlagSpieler{};
    };
    if (!spiel.koopAktiv_) {
        pruefe(spiel.z_.spieler);
        return;
    }
    for (Spiel::SpielerSlot& sl : spiel.slots_) {
        if (sl.belegt) pruefe(sl.spieler);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Andockpunkte
// ---------------------------------------------------------------------------------------------------------------------

bool Spiel::ksLuftschlagAktiviere(KillstreakArt art, int platz) {
    if (art == KillstreakArt::StoerImpuls) return KsLuftschlagLogik::starteStoerImpuls(*this);
    if (art == KillstreakArt::Napalm) {
        if (KsLuftschlagLogik::beschaeftigt(*this, false)) return false;
        KsLuftschlagLogik::zieheZielgeraet(*this, platz);
        melde(EreignisArt::NapalmZielen, auge());
        melde(EreignisArt::WaffeZiehen, auge());
        return false; // der Platz bleibt bereit, bis der Schlag bestätigt ist
    }
    return false;
}

bool Spiel::ksLuftschlagZielen(const Eingabe& e) {
    return KsLuftschlagLogik::bedieneZielen(*this, e);
}

void Spiel::ksLuftschlagWeltTakt() {
    KsLuftschlagLogik::pflegeZielgeraete(*this);
    KsLuftschlagLogik::taktStoerImpuls(*this);
    KsLuftschlagLogik::taktNapalm(*this);
}

float Spiel::ksStoerImpulsTrefferFaktor(std::size_t gegner) const {
    if (KsLuftschlagLogik::debuffRest(*this, gegner) <= 0.0f) return 1.0f;
    return std::clamp(werte_->killstreaks.stoerImpuls.genauigkeitFaktor, 0.0f, 1.0f);
}

float Spiel::ksStoerImpulsTempoFaktor(std::size_t gegner) const {
    if (KsLuftschlagLogik::debuffRest(*this, gegner) <= 0.0f) return 1.0f;
    return std::clamp(werte_->killstreaks.stoerImpuls.tempoFaktor, 0.1f, 1.0f);
}

void Spiel::ksLuftschlagClientVorhersage(const Eingabe& e) {
    if (!karte_.wellen) return;
    SpielerZustand& s = z_.spieler;
    KsLuftschlagSpieler& k = s.ksLuftschlag;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet || s.empRest > 0.0f) {
        if (k.napalmZielt) KsLuftschlagLogik::beendeZielen(*this, 0.0f);
        return;
    }
    if (k.napalmZielt) {
        const int platz = KsLuftschlagLogik::napalmPlatz(*this);
        if (platz < 0 || KsLuftschlagLogik::beschaeftigt(*this, true)) {
            KsLuftschlagLogik::beendeZielen(*this, 0.0f);
            return;
        }
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FELD_AUSRUESTUNG) && s.feldLadung >= 0.999f) {
            KsLuftschlagLogik::beendeZielen(*this, 0.0f); // wie beim Mörser: [C] mit voller Ladung bricht ab
            return;
        }
        KsLuftschlagLogik::aktualisiereZiel(*this);
        p_.ausruestungSperre = std::max(p_.ausruestungSperre, 2.0f * DT);
        const bool abbrechen = neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_ZIELEN) ||
                               neuGedrueckt(e.tasten, p_.tastenVorher, STREAK_TASTEN[static_cast<std::size_t>(platz)]) ||
                               neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_1) ||
                               neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_2) ||
                               neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_3) ||
                               neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_WECHSEL) ||
                               neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_MESSER);
        if (abbrechen) {
            KsLuftschlagLogik::beendeZielen(*this, 0.18f);
            melde(EreignisArt::WaffeZiehen, auge()); // lokal vorhergesagt (der Server-Klang wird gefiltert)
            return;
        }
        // Bestätigen: nur das Zielgerät lokal wegstecken. Fläche und Bereit-Bit kommen vom Server.
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FEUERN)) {
            if (k.napalmZielGueltig && !k.napalmDachBlockiert) {
                KsLuftschlagLogik::beendeZielen(*this, 0.25f);
            } else {
                melde(EreignisArt::LeerKlick, auge()); // lokal vorhergesagt (der Server-Klick wird gefiltert)
            }
        }
        return;
    }
    if (s.moerserZielt || KsLuftschlagLogik::beschaeftigt(*this, true)) return;
    const int platz = KsLuftschlagLogik::napalmPlatz(*this);
    if (platz >= 0 && neuGedrueckt(e.tasten, p_.tastenVorher, STREAK_TASTEN[static_cast<std::size_t>(platz)])) {
        KsLuftschlagLogik::zieheZielgeraet(*this, platz);
        melde(EreignisArt::WaffeZiehen, auge());
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Netz (Protokoll v14). Format gehört der Gruppe; schreibe/lese immer zusammen ändern.
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t ksLuftschlagMitspielerBits(const KsLuftschlagSpieler& s) {
    return static_cast<std::uint8_t>(s.napalmZielt ? 1u : 0u);
}

bool hatKsLuftschlagSpieler(const KsLuftschlagSpieler& s) {
    return s.napalmZielt;
}

void schreibeKsLuftschlagSpieler(Schreiber& w, const KsLuftschlagSpieler& s) {
    w.u8(static_cast<std::uint8_t>((s.napalmZielt ? 1u : 0u) | (s.napalmZielGueltig ? 2u : 0u) |
                                   (s.napalmDachBlockiert ? 4u : 0u)));
    w.ort16(s.napalmZielOrt);
    w.i16(packeWinkel16(s.napalmRichtung));
}

bool leseKsLuftschlagSpieler(Leser& r, KsLuftschlagSpieler& s) {
    s = KsLuftschlagSpieler{};
    std::uint8_t f = 0;
    std::int16_t g = 0;
    if (!r.u8(f) || !r.ort16(s.napalmZielOrt) || !r.i16(g)) return false;
    s.napalmZielt = (f & 1u) != 0u;
    s.napalmZielGueltig = (f & 2u) != 0u;
    s.napalmDachBlockiert = (f & 4u) != 0u;
    s.napalmRichtung = entpackeWinkel16(g);
    return true;
}

bool hatKsLuftschlagWelt(const KsLuftschlagWelt& w) {
    return w.stoerImpulsAnflug > 0.0f || w.stoerImpulsRest > 0.0f || !w.stoerMaske.empty() || !w.napalm.empty();
}

// Format (Welle 2): u8 Flags (1 = Stör-Impuls, 2 = Maske) · [u16 Anflug/100 s · u16 Rest/100 s · i8 Besitzer] ·
// [u8 n · n Bytes Maske] · u8 Napalm-Anzahl · je Fläche 17 B (Zeiten auf 1/100 s, damit die Jets auf dem Client
// nicht ruckeln).
void schreibeKsLuftschlagWelt(Schreiber& w, const KsLuftschlagWelt& welt) {
    const bool stoer = welt.stoerImpulsAnflug > 0.0f || welt.stoerImpulsRest > 0.0f;
    const std::size_t maskeN = std::min(welt.stoerMaske.size(), MAX_STOER_MASKE_BYTES);
    w.u8(static_cast<std::uint8_t>((stoer ? 1u : 0u) | (maskeN > 0 ? 2u : 0u)));
    if (stoer) {
        w.u16(packeHundertstel16(welt.stoerImpulsAnflug));
        w.u16(packeHundertstel16(welt.stoerImpulsRest));
        w.i8(welt.stoerImpulsBesitzer);
    }
    if (maskeN > 0) {
        w.u8(static_cast<std::uint8_t>(maskeN));
        for (std::size_t i = 0; i < maskeN; ++i) w.u8(welt.stoerMaske[i]);
    }
    const std::size_t n = std::min(welt.napalm.size(), MAX_NAPALM_FLAECHEN);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const NapalmFlaeche& f = welt.napalm[i];
        w.i8(f.besitzer);
        w.ort16(f.mitte);
        w.i16(packeWinkel16(f.richtung));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(f.laenge, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(f.breite, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
        w.u16(packeHundertstel16(f.vorwarnung));
        w.u16(packeHundertstel16(f.alter));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(f.dauer, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
    }
}

bool leseKsLuftschlagWelt(Leser& r, KsLuftschlagWelt& welt) {
    welt = KsLuftschlagWelt{};
    std::uint8_t f = 0;
    if (!r.u8(f)) return false;
    if ((f & 1u) != 0u) {
        std::uint16_t anflug = 0, rest = 0;
        if (!r.u16(anflug) || !r.u16(rest) || !r.i8(welt.stoerImpulsBesitzer)) return false;
        welt.stoerImpulsAnflug = entpackeHundertstel16(anflug);
        welt.stoerImpulsRest = entpackeHundertstel16(rest);
    }
    if ((f & 2u) != 0u) {
        std::uint8_t m = 0;
        if (!r.u8(m) || m > MAX_STOER_MASKE_BYTES) return false;
        welt.stoerMaske.resize(m);
        for (std::uint8_t& b : welt.stoerMaske) {
            if (!r.u8(b)) return false;
        }
    }
    std::uint8_t n = 0;
    if (!r.u8(n) || n > MAX_NAPALM_FLAECHEN) return false;
    welt.napalm.resize(n);
    for (NapalmFlaeche& fl : welt.napalm) {
        std::int16_t g = 0;
        std::uint8_t l4 = 0, b4 = 0;
        std::uint16_t vw = 0, alter = 0, dauer = 0;
        if (!r.i8(fl.besitzer) || !r.ort16(fl.mitte) || !r.i16(g) || !r.u8(l4) || !r.u8(b4) || !r.u16(vw) ||
            !r.u16(alter) || !r.u16(dauer)) {
            return false;
        }
        fl.richtung = entpackeWinkel16(g);
        fl.laenge = static_cast<float>(l4) * 0.25f;
        fl.breite = static_cast<float>(b4) * 0.25f;
        fl.vorwarnung = entpackeHundertstel16(vw);
        fl.alter = entpackeHundertstel16(alter);
        fl.dauer = static_cast<float>(dauer) * 0.1f;
    }
    return true;
}

} // namespace milly
