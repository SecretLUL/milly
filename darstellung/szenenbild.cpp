// Szenenbild, Kern: baueSzenenbild/baueSpiel (alles, was ein Bild der Szene braucht), Kamera, Laser, Projektion
// und die Punkt-Abfragen an der Waffe in der Hand (auswurfPunkt, magazinPunkt, muendungsPunkt).
// Weitere Teile: szenenbild_figuren.cpp (Gegner, Mitspieler, ihre Waffen, Lobby-Figur), szenenbild_waffe.cpp
// (Waffe in der Hand), szenenbild_werkbank.cpp (Werkbank, Tisch-Loadout, Prüfbild); gemeinsam: szenenbild_intern.h.
#include "darstellung/szenenbild.h"
#include "darstellung/farbe.h"

#include "darstellung/industrie_welt.h"
#include "darstellung/szene_extras.h"
#include "darstellung/szenenbild_intern.h"
#include "darstellung/waffenmodell.h"
#include "kern/figuren.h"
#include "kern/fortschritt.h"
#include "kern/netz.h"
#include "kern/spiel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace milly {

using namespace szene_intern;

namespace {

constexpr unsigned int FARBE_WUERFEL = 0xE67E22;

// Figuren des Belastungstests (M0.5).
unsigned int farbeBelastung(TeilArt art) {
    switch (art) {
    case TeilArt::Kopf: return 0xD2A27C;
    case TeilArt::Helm: return 0x2F3A2B;
    case TeilArt::Brust: return 0x55683F;
    case TeilArt::Huefte: return 0x3A4630;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts: return 0x4C5E3A;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts: return 0x5E7046;
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0x424E36;
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0x394430;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x1D1D1B;
    case TeilArt::Waffe: return 0x141414;
    }
    return 0xFF00FF;
}

constexpr TeilArt TEIL_REIHENFOLGE[TEILE_PRO_FIGUR] = {
    TeilArt::Kopf,           TeilArt::Helm,           TeilArt::Brust,         TeilArt::Huefte,
    TeilArt::OberarmLinks,   TeilArt::UnterarmLinks,  TeilArt::OberarmRechts, TeilArt::UnterarmRechts,
    TeilArt::OberschenkelLinks, TeilArt::UnterschenkelLinks, TeilArt::FussLinks, TeilArt::OberschenkelRechts,
    TeilArt::UnterschenkelRechts, TeilArt::FussRechts, TeilArt::Waffe};

// Das Loadout (als Text aus der Lobby) des Mitspielers auf diesem Platz, oder nullptr (unbekannt).
const std::string* mitspielerLoadout(const BlickLive& live, int platz) {
    if (!live.koopLobby || platz < 0 || platz >= MAX_KOOP_SPIELER) return nullptr;
    const LobbySpielerInfo& info = live.koopLobby->spieler[static_cast<std::size_t>(platz)];
    return info.belegt ? &info.loadoutText : nullptr;
}

// Spieler-Profil: Skin und Accessoires des Mitspielers auf diesem Platz (aus der Lobby; unbekannt = Standard).
Aussehen mitspielerAussehen(const Werte& werte, const BlickLive& live, int platz) {
    if (!live.koopLobby || platz < 0 || platz >= MAX_KOOP_SPIELER) return {};
    const LobbySpielerInfo& info = live.koopLobby->spieler[static_cast<std::size_t>(platz)];
    return info.belegt ? aussehenAusNetz(werte, info.aussehen) : Aussehen{};
}

Bau berechneMitspielerBau(const Werte& werte, int platz, int aktiveKlasse, bool istLeih, std::uint32_t leihSaat,
                          const PaketLobbyZustand* lobby) {
    const WaffenKlasse klasse = static_cast<WaffenKlasse>(std::clamp(aktiveKlasse, 0, WAFFEN_ANZAHL - 1));
    if (istLeih && leihSaat != 0u) {
        return generiereLeihWaffeBau(werte, klasse, leihSaat);
    }
    if (lobby && platz >= 0 && platz < MAX_KOOP_SPIELER) {
        const LobbySpielerInfo& info = lobby->spieler[static_cast<std::size_t>(platz)];
        if (info.belegt && !info.loadoutText.empty()) {
            const Loadout loadout = loadoutAusText(info.loadoutText);
            return loadout.bauVon(klasse);
        }
    }
    return Bau{};
}

// Ein dünner, leuchtender Quader von a nach b.
void strich(std::vector<Instanz>& instanzen, Vec3 a, Vec3 b, float dicke, unsigned int farbe) {
    const Vec3 d = b - a;
    const float l = laenge(d);
    if (l < 0.05f) return;
    const Vec3 z = d * (1.0f / l);
    Vec3 x = kreuz(Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) < 0.01f ? Vec3{1.0f, 0.0f, 0.0f} : normiert(x);
    const Vec3 y = kreuz(z, x);
    const Vec3 mitte = (a + b) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * dicke, m.m[1] = x.y * dicke, m.m[2] = x.z * dicke;
    m.m[4] = y.x * dicke, m.m[5] = y.y * dicke, m.m[6] = y.z * dicke;
    m.m[8] = z.x * l, m.m[9] = z.y * l, m.m[10] = z.z * l;
    m.m[12] = mitte.x, m.m[13] = mitte.y, m.m[14] = mitte.z;
    instanzen.push_back(macheInstanz(m, farbe, InstanzArt::Leuchtend));
}

// Scope Glint (24.11.2026): Zielt ein Sniper auf die Kamera, blitzt sein Zielfernrohr. Das ist die Vorwarnung vor
// dem Schuss. Der Spielkern hebt das Gewehr nur zum Zielen ganz in den Anschlag (beim Repetieren und Laufen nimmt
// er es herunter); daran erkennt es die Darstellung, auch im Koop, denn der Anschlag steht im Snapshot.
// Der Blitz wächst mit der Entfernung, damit man ihn auch auf 80 m noch sieht.
void zeichneZielfernrohrBlitz(std::vector<Instanz>& instanzen, const SoldatZustand& soldat, const Mat4& waffe,
                              const KameraDaten& kamera, float zeit) {
    if (soldat.figur.anschlag < 0.8f || soldat.geblendet > 0.3f) return;
    const Vec3 vorn = normiert(Vec3{waffe.m[8], waffe.m[9], waffe.m[10]});
    const Vec3 linse = transformierePunkt(waffe, {0.0f, 0.95f, 0.12f});
    const Vec3 zurKamera = kamera.auge - linse;
    const float entfernung = laenge(zurKamera);
    if (entfernung < 1.5f) return;
    const Vec3 hinRichtung = zurKamera * (1.0f / entfernung);
    const float hin = skalar(vorn, hinRichtung);
    if (hin < 0.93f) return; // nur, wenn das Gewehr etwa auf die Kamera zeigt (rund 20 Grad)
    const float staerke = sanft((soldat.figur.anschlag - 0.8f) / 0.15f) * sanft((hin - 0.93f) / 0.04f);
    const float flackern = 0.82f + 0.18f * std::sin(zeit * 23.0f + 2.1f * linse.x);
    // Halbe Breite des Sterns: wächst mit der Entfernung, damit er im Bild immer etwa gleich groß ist
    // (rund 3 % der Entfernung, also auch auf 80 m nicht zu übersehen).
    const float groesse = std::clamp(0.03f * entfernung, 0.10f, 2.6f) * staerke * flackern;
    if (groesse < 0.03f) return;
    Vec3 rechts = kreuz(Vec3{0.0f, 1.0f, 0.0f}, hinRichtung);
    rechts = laenge(rechts) > 1.0e-3f ? normiert(rechts) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 oben = normiert(kreuz(hinRichtung, rechts));
    const Vec3 mitte = linse + hinRichtung * 0.06f; // knapp vor der Linse
    // Ein Stern aus vier Strahlen: waagerecht lang, senkrecht kürzer, dazu zwei kurze schräge und ein heller Kern.
    const float dicke = 0.10f * groesse;
    strich(instanzen, mitte - rechts * groesse, mitte + rechts * groesse, dicke, 0xFFF6D8);
    strich(instanzen, mitte - oben * (0.7f * groesse), mitte + oben * (0.7f * groesse), dicke, 0xFFF6D8);
    const Vec3 schraegA = (rechts + oben) * (0.32f * groesse), schraegB = (rechts - oben) * (0.32f * groesse);
    strich(instanzen, mitte - schraegA, mitte + schraegA, 0.7f * dicke, 0xFFF6D8);
    strich(instanzen, mitte - schraegB, mitte + schraegB, 0.7f * dicke, 0xFFF6D8);
    instanzen.push_back(macheInstanz(verschiebung(mitte) * skalierung({0.3f * groesse, 0.3f * groesse, 0.3f * groesse}),
                                     0xFFFFFF, InstanzArt::Leuchtend));
}

// Wie weit reicht der Laser? Strahl vom Auge genau in Blickrichtung (Bildmitte, also beim
// Fadenkreuz) gegen das, was im Bild zu sehen ist: Quader der Map, stehende Fässer und lebende
// Figuren. Weil das in jedem Bild neu gerechnet wird, sitzt der Punkt immer am Fadenkreuz,
// auch wenn die Maus schneller ist als der Spieltakt.
float laserReichweite(const Welt& welt, const SpielZustand& z, Vec3 start, Vec3 richtung, float weiteste) {
    float naechste = weiteste;
    auto pruefe = [&](const Mat4& lage) {
        const float d = strahlTrifftQuader(start, richtung, lage);
        if (d >= 0.0f && d < naechste) naechste = d;
    };
    for (const Block& block : welt.bloecke()) pruefe(block.lage());
    for (const Fass& fass : z.faesser) {
        if (!fass.steht) continue;
        const Mat4 mitte = verschiebung(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f});
        const float b = 2.0f * FASS_RADIUS * 0.84f; // wie in baueSpiel gezeichnet
        pruefe(mitte * skalierung({b, FASS_HOEHE, b}));
        pruefe(mitte * drehungY(0.7854f) * skalierung({b, FASS_HOEHE, b}));
    }
    for (const SoldatZustand& soldat : z.soldaten) {
        if (!soldat.lebt) continue;
        const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
        const float vSkala = istVex ? std::clamp(std::max(1.0f, soldat.figur.fuelle), 1.0f, VEX_SKALA_MAX) : 1.0f;
        const Vec3 mitte = soldat.figur.pos + Vec3{0.0f, istVex ? (1.05f * vSkala) : 0.9f, 0.0f};
        const float breitRadius = istVex ? (2.6f * vSkala) : 2.0f;
        const float entlang = skalar(mitte - start, richtung);
        if (entlang < -breitRadius || entlang > naechste + breitRadius ||
            laenge(mitte - (start + richtung * entlang)) > breitRadius) {
            continue;
        }
        const bool ohneHelm = istSchwerGepanzert(soldat.typ) && !soldat.helm;
        for (const FigurTeil& teil : berechnePose(soldat.figur)) {
            if (teil.art == TeilArt::Waffe || (ohneHelm && teil.art == TeilArt::Helm)) continue;
            pruefe(teil.welt);
        }
        if (soldat.typ == GegnerTyp::Schildtraeger) {
            const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
            pruefe(sg.platteUnten);
            pruefe(sg.platteOben);
            pruefe(sg.platteLinks);
            pruefe(sg.platteRechts);
            if (soldat.schildFenster) pruefe(sg.fenster);
        } else if (soldat.typ == GegnerTyp::Pyromane && soldat.tankIntakt) {
            pruefe(berechnePyroTank(soldat.figur).quader);
        } else if (soldat.typ == GegnerTyp::Techniker && soldat.drohneAktiv) {
            pruefe(berechneTechnikerDrohne(soldat.figur).quader);
        } else if (istVex) {
            const std::uint8_t maske = z.vex.aktiv ? z.vex.modulMaske : 0x0Fu;
            if (maske & 0x01u) pruefe(berechneVexRaketenwerfer(soldat.figur).quader);
            if (maske & 0x02u) pruefe(berechneVexEnergieModul(soldat.figur, true).quader);
            if (maske & 0x04u) pruefe(berechneVexEnergieModul(soldat.figur, false).quader);
            if (maske & 0x08u) pruefe(berechneVexPanzerung(soldat.figur).quader);
        }
    }
    for (const SentryZustand& sg : z.sentries) {
        const float b = 2.0f * SENTRY_RADIUS;
        pruefe(verschiebung(sg.ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f}) * skalierung({b, SENTRY_HOEHE, b}));
    }
    return naechste;
}

// Feiner, scharfer taktischer Laserpunkt: deutlich dünner und sauberer als ein dicker Würfel —
// flache abgefasten Scheibe zur Kamera/Strahlrichtung mit winzigem hellem Kern.
void fuegeLaserPunktHinzu(std::vector<Instanz>& ziel, Vec3 trefferPunkt, Vec3 strahlRichtung, float abstandKamera,
                          unsigned int farbeAussen = 0xFF281C, unsigned int farbeKern = 0xFFD8CC) {
    const float g = std::clamp(0.0020f * abstandKamera, 0.0065f, 0.12f);
    const Vec3 z = normiert(strahlRichtung * -1.0f);
    Vec3 x = kreuz(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) > 1.0e-4f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = kreuz(z, x);
    auto scheibe = [&](Vec3 ort, float durchmesser, float dicke) {
        Mat4 m;
        m.m[0] = x.x * durchmesser, m.m[1] = x.y * durchmesser, m.m[2] = x.z * durchmesser;
        m.m[4] = y.x * durchmesser, m.m[5] = y.y * durchmesser, m.m[6] = y.z * durchmesser;
        m.m[8] = z.x * dicke, m.m[9] = z.y * dicke, m.m[10] = z.z * dicke;
        m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
        return m;
    };
    const float dicke = std::max(0.32f * g, 0.0025f);
    const Vec3 punkt = trefferPunkt + z * std::max(0.30f * g, 0.004f);
    ziel.push_back(macheInstanz(scheibe(punkt, g, dicke), farbeAussen, InstanzArt::Leuchtend, Form::Fase));
    ziel.push_back(macheInstanz(scheibe(punkt + z * (0.55f * dicke), 0.48f * g, 0.55f * dicke), farbeKern,
                                InstanzArt::Leuchtend, Form::Fase));
}

// Laser eines Koop-Mitspielers (25.11.2026): der Punkt dort, wo sein Blick trifft (wie beim eigenen Laser), und,
// wenn bekannt, der Strahl von seiner Seitenschiene dorthin. Kommt ohne Schatten ans Ende der Welt-Liste.
void fuegeMitspielerLaserHinzu(std::vector<Instanz>& ziel, const Welt& welt, const SpielZustand& z, const KameraDaten& k,
                               const MitspielerZustand& m, const Vec3* quelle) {
    const Werte* werte = welt.werte();
    const float stehend = werte ? werte->spieler.augenhoeheStehend : 1.65f;
    const float geduckt = werte ? werte->spieler.augenhoeheGeduckt : 0.95f;
    const Vec3 auge = m.ort + Vec3{0.0f, mische(stehend, geduckt, sanft(m.duckAnteil)), 0.0f};
    const Vec3 richtung = blickrichtung(m.gier, m.neigung);
    const float entfernung = laserReichweite(welt, z, auge, richtung, 150.0f);
    if (entfernung < 0.3f) return;
    const Vec3 treffer = auge + richtung * entfernung;
    const float abstandKamera = laenge(treffer - k.auge);
    fuegeLaserPunktHinzu(ziel, treffer, richtung, abstandKamera);
    if (quelle && laenge(treffer - *quelle) > 0.1f) strich(ziel, *quelle, treffer, 0.0016f, 0xFF2A1E);
}

// Übungspuppen: orange wie Schießstand-Ziele; die gepanzerte trägt dunkelblaue Platten.
unsigned int farbePuppe(TeilArt art, bool gepanzert) {
    switch (art) {
    case TeilArt::Kopf: return gepanzert ? 0x8E9AA8 : 0xE0B38A;
    case TeilArt::Helm: return gepanzert ? 0x1F3048 : 0xD8742A;
    case TeilArt::Brust: return gepanzert ? 0x2B466B : 0xE08A2E;
    case TeilArt::Huefte: return gepanzert ? 0x243B5A : 0xC9762A;
    case TeilArt::OberarmLinks:
    case TeilArt::OberarmRechts:
    case TeilArt::OberschenkelLinks:
    case TeilArt::OberschenkelRechts: return 0xD9A066;
    case TeilArt::UnterarmLinks:
    case TeilArt::UnterarmRechts:
    case TeilArt::UnterschenkelLinks:
    case TeilArt::UnterschenkelRechts: return 0xCE9457;
    case TeilArt::FussLinks:
    case TeilArt::FussRechts: return 0x5A4634;
    case TeilArt::Waffe: return 0x101011;
    }
    return 0xFF00FF;
}

// Flacher Quader auf einer Fläche (für Einschussmarken): liegt in der Ebene mit der gegebenen Normale.
Mat4 aufFlaeche(Vec3 ort, Vec3 normale, float groesse, float dicke) {
    const Vec3 z = normiert(normale);
    Vec3 x = kreuz(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = normiert(x);
    const Vec3 y = kreuz(z, x);
    Mat4 m;
    m.m[0] = x.x * groesse, m.m[1] = x.y * groesse, m.m[2] = x.z * groesse;
    m.m[4] = y.x * groesse, m.m[5] = y.y * groesse, m.m[6] = y.z * groesse;
    m.m[8] = z.x * dicke, m.m[9] = z.y * dicke, m.m[10] = z.z * dicke;
    m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
    return m;
}

// Schnelles Kegel-Clipping gegen nahe Blöcke der Welt für volumetrische Taschenlampen-Kegel.
float kegelLaengeGegenWelt(const Welt& welt, Vec3 start, Vec3 dir, float maxLen) {
    float best = maxLen;
    for (const Block& b : welt.bloecke()) {
        const Vec3 diff = b.mitte - start;
        const float r = 0.5f * laenge(b.groesse) + best;
        if (skalar(diff, diff) > r * r) continue;
        const float d = strahlTrifftQuader(start, dir, b.lage());
        if (d >= 0.15f && d < best) best = d;
    }
    return best;
}

// --- Kamera: Blick plus Rückstoß plus kleiner Ruck ----------------------
const MitspielerZustand* findeZuschauerZiel(const SpielZustand& z, int index) {
    std::vector<const MitspielerZustand*> lebende;
    for (const MitspielerZustand& m : z.mitspieler) {
        if (m.aktiv && !m.ausgeblutet && !m.tot) lebende.push_back(&m);
    }
    if (lebende.empty()) return nullptr;
    const int n = static_cast<int>(lebende.size());
    const int i = ((index % n) + n) % n;
    return lebende[static_cast<std::size_t>(i)];
}

} // namespace

namespace szene_intern {

KameraDaten spielKameraIntern(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen,
                              float seitenverhaeltnis, const BlickLive& live) {
    const SpielerZustand& s = z.spieler;
    const AnsichtZustand& a = z.ansicht;
    const Werte* werte = welt.werte();
    const WaffenWerte* waffe = welt.waffe();
    const float zielSichtfeld = waffe ? waffe->zielSichtfeld : 0.8f;
    const float neustartNachTod = werte ? werte->spieler.neustartNachTod : 3.0f;

    KameraDaten k;
    k.gier = (live.aktiv ? live.gier : s.gier) + s.rueckstossGier;
    // Bildmitte / Fadenkreuz bleibt 100 % an s.neigung + s.rueckstossNeigung gekoppelt (kein Pitch-Versatz durch kameraRuck!).
    k.neigung = std::clamp((live.aktiv ? live.neigung : s.neigung) + s.rueckstossNeigung, -1.55f, 1.55f);
    const float ruckClamped = std::clamp(a.kameraRuck, 0.0f, 3.0f);
    const float rollVorzeichen = a.kameraRolle < 0.0f ? -1.0f : 1.0f;
    k.rolle = 0.0035f * a.kameraRolle + 0.0014f * ruckClamped * rollVorzeichen;
    // Sniper-Einschub: Taktile asymmetrische 2-Stufen-Kamera-Bewegung beim Repetieren (Anheben -> Zurückziehen -> Verriegeln).
    if (waffe && waffe->klasse == WaffenKlasse::Scharfschuetze && z.waffe.pumpAnteil > 0.0f && !s.messerAusgeruestet) {
        const float p = std::clamp(z.waffe.pumpAnteil, 0.0f, 1.0f);
        const float ads = sanft(s.zielAnteil);
        const float heb = std::pow(p, 0.72f);
        const float stufe = std::sin(p * PI);
        const float nachRuck = std::clamp(a.waffenRuck * 0.5f, 0.0f, 1.0f);
        k.neigung -= (0.0052f * heb + 0.0020f * stufe * (0.4f + 0.6f * nachRuck)) * ads;
        k.gier += (0.0032f * heb - 0.0014f * stufe * (1.0f - nachRuck)) * ads;
        k.rolle += (0.017f * heb + 0.006f * stufe) * ads;
    }
    k.auge = s.ort + Vec3{0.0f, s.augenhoehe - 0.10f * a.landung, 0.0f};
    float zuschauerZoom = 1.0f;
    float aktivSprintAnteil = s.sprintAnteil;
    float aktivZielAnteil = s.zielAnteil;
    float aktivRuck = ruckClamped;
    // Koop-Zuschauer (ausgeblutet): echte 1:1 First-Person-POV, umschaltbar auf 3rd-Person (Schulter).
    if (s.ausgeblutet) {
        if (const MitspielerZustand* m = findeZuschauerZiel(z, live.zuschauerIndex)) {
            const bool hatVoll = z.zuschauer.aktiv && z.zuschauer.platz == m->platz;
            if (live.zuschauerFirstPerson) {
                if (hatVoll) {
                    const SpielerZustand& zs = z.zuschauer.spieler;
                    const AnsichtZustand& za = z.zuschauer.ansicht;
                    const WaffenZustand& zw = z.zuschauer.waffe;
                    k.gier = zs.gier + zs.rueckstossGier;
                    k.neigung = std::clamp(zs.neigung + zs.rueckstossNeigung, -1.55f, 1.55f);
                    const float zRuck = std::clamp(za.kameraRuck, 0.0f, 3.0f);
                    const float zRollV = za.kameraRolle < 0.0f ? -1.0f : 1.0f;
                    k.rolle = 0.0035f * za.kameraRolle + 0.0014f * zRuck * zRollV;
                    const WaffenKlasse zKl = static_cast<WaffenKlasse>(std::clamp(zw.klasse, 0, WAFFEN_ANZAHL - 1));
                    if (zKl == WaffenKlasse::Scharfschuetze && zw.pumpAnteil > 0.0f && !zs.messerAusgeruestet) {
                        const float p = std::clamp(zw.pumpAnteil, 0.0f, 1.0f);
                        const float ads = sanft(zs.zielAnteil);
                        const float heb = std::pow(p, 0.72f);
                        const float stufe = std::sin(p * PI);
                        const float nachRuck = std::clamp(za.waffenRuck * 0.5f, 0.0f, 1.0f);
                        k.neigung -= (0.0052f * heb + 0.0020f * stufe * (0.4f + 0.6f * nachRuck)) * ads;
                        k.gier += (0.0032f * heb - 0.0014f * stufe * (1.0f - nachRuck)) * ads;
                        k.rolle += (0.017f * heb + 0.006f * stufe) * ads;
                    }
                    if (zs.amBodenLiegt) {
                        k.auge = zs.ort + Vec3{0.0f, 0.65f, 0.0f};
                        k.rolle += 0.18f;
                    } else {
                        k.auge = zs.ort + Vec3{0.0f, zs.augenhoehe - 0.10f * za.landung, 0.0f};
                    }
                    float zuschauerZielSichtfeld = 0.78f;
                    if (werte && !zs.messerAusgeruestet && !zs.moerserZielt) {
                        const WaffenWerte zwW = berechneZuschauerWaffe(*werte, z.zuschauer, live.koopLobby);
                        zuschauerZielSichtfeld = zwW.zielSichtfeld;
                    }
                    zuschauerZoom = (zs.messerAusgeruestet || zs.moerserZielt)
                                        ? 1.0f
                                        : std::pow(std::clamp(zuschauerZielSichtfeld, 0.05f, 1.0f), sanft(zs.zielAnteil));
                    aktivSprintAnteil = zs.sprintAnteil;
                    aktivZielAnteil = zs.zielAnteil;
                    aktivRuck = zRuck;
                } else {
                    const float augeY = m->amBodenLiegt ? 0.65f : mische(1.65f, 1.10f, sanft(m->duckAnteil));
                    k.auge = m->ort + Vec3{0.0f, augeY, 0.0f};
                    k.gier = m->gier;
                    k.neigung = std::clamp(m->neigung, -1.52f, 1.52f);
                    k.rolle = m->amBodenLiegt ? 0.18f : 0.0f;
                    float zuschauerZielSichtfeld = 0.78f;
                    if (werte && !m->messerAusgeruestet && !m->amBodenLiegt) {
                        const WaffenWerte zw = berechneMitspielerWaffe(*werte, *m, live.koopLobby);
                        zuschauerZielSichtfeld = zw.zielSichtfeld;
                    }
                    zuschauerZoom = std::pow(std::clamp(zuschauerZielSichtfeld, 0.05f, 1.0f), sanft(m->zielAnteil));
                    aktivSprintAnteil = m->sprintAnteil;
                    aktivZielAnteil = m->zielAnteil;
                    aktivRuck = 0.0f;
                }
            } else {
                const float gier3 = hatVoll ? (z.zuschauer.spieler.gier + z.zuschauer.spieler.rueckstossGier) : m->gier;
                const float neig3 = hatVoll ? (z.zuschauer.spieler.neigung + z.zuschauer.spieler.rueckstossNeigung) : m->neigung;
                const Vec3 vorn{std::sin(gier3), 0.0f, std::cos(gier3)};
                k.auge = m->ort + Vec3{0.0f, 2.05f, 0.0f} - vorn * 2.5f;
                k.gier = gier3;
                k.neigung = std::clamp(neig3 - 0.12f, -1.2f, 1.2f);
                k.rolle = 0.0f;
                aktivSprintAnteil = 0.0f;
                aktivZielAnteil = 0.0f;
                aktivRuck = 0.0f;
            }
        }
    } else if (s.amBodenLiegt) {
        k.auge = s.ort + Vec3{0.0f, 0.65f, 0.0f};
        k.rolle += 0.18f;
    } else if (s.tot) {
        // Der Spieler sackt zusammen.
        const float gefallen = sanft((neustartNachTod - s.neustartRest) / 0.7f);
        k.auge.y = s.ort.y + mische(s.augenhoehe, 0.30f, gefallen);
        k.rolle += 0.45f * gefallen;
    }
    // Weicher exponentieller optischer Zoom: gleichmäßiges Vergrößerungsgefühl auch bei 4x/8x Zielfernrohren!
    const float eigenerZoom = s.messerAusgeruestet
                                  ? 1.0f
                                  : std::pow(std::clamp(zielSichtfeld, 0.05f, 1.0f), sanft(s.zielAnteil));
    const float zoom = s.ausgeblutet ? zuschauerZoom : eigenerZoom;
    // Subtiler FOV-Mikropuls durch kameraRuck (spürbarer Schuss-Kick ohne das Fadenkreuz vertikal zu verschieben).
    const float ruckFov = (s.ausgeblutet && !live.zuschauerFirstPerson)
                              ? 1.0f
                              : (1.0f + 0.0045f * aktivRuck * (1.0f - 0.65f * sanft(aktivZielAnteil)));
    const float waagerecht = einstellungen.sichtfeld * (1.0f + 0.035f * sanft(aktivSprintAnteil)) * ruckFov;
    const float halb = std::tan(gradZuBogen(senkrechtesSichtfeld(waagerecht, seitenverhaeltnis)) * 0.5f);
    k.sichtfeldGrad = 2.0f * std::atan(halb * zoom) * 180.0f / PI;
    return k;
}

} // namespace szene_intern

namespace {

// kern/physik.h hat ein eigenes milly::FigurBewegung (Physik); baueSpiel meint das aus szenenbild_intern.h.
using szene_intern::FigurBewegung;

void baueSpiel(const Welt& welt, const WeltZustand& zustand, const Einstellungen& einstellungen,
               float seitenverhaeltnis, const BlickLive& live, Szenenbild& bild) {
    const SpielZustand& z = zustand.spiel;
    const SpielerZustand& s = z.spieler;
    const Werte* werte = welt.werte();
    const WaffenWerte* waffe = welt.waffe();

    bild.kamera = spielKameraIntern(welt, z, einstellungen, seitenverhaeltnis, live);
    KameraDaten& k = bild.kamera;

    const MitspielerZustand* zuschauerZiel = s.ausgeblutet ? findeZuschauerZiel(z, live.zuschauerIndex) : nullptr;
    const bool hatVollZuschauer =
        s.ausgeblutet && live.zuschauerFirstPerson && zuschauerZiel && z.zuschauer.aktiv &&
        z.zuschauer.platz == zuschauerZiel->platz;
    bild.schattenMitte = zuschauerZiel ? (hatVollZuschauer ? z.zuschauer.spieler.ort : zuschauerZiel->ort) : s.ort;
    bild.schattenRadius = 36.0f;

    // Spieler-Profil: Ärmel und Handschuhe der Ich-Ansicht tragen den Skin dessen, aus dessen Augen man schaut
    // (der eigene; als Zuschauer in der 1. Person der des Mitspielers). In jedem Bild neu, auch zurück auf Standard.
    {
        ArmFarben arme; // Standard
        if (werte) {
            if (s.ausgeblutet && live.zuschauerFirstPerson && zuschauerZiel) {
                arme = armFarbenVon(*werte, mitspielerAussehen(*werte, live, zuschauerZiel->platz));
            } else if (live.eigenesAussehen) {
                arme = armFarbenVon(*werte, *live.eigenesAussehen);
            }
        }
        setzeArmFarben(arme);
    }

    // --- Optik und Lampe (inkl. 1.-Person-Zuschauer im Koop) -------------------
    const float optikBild = (waffe && !s.messerAusgeruestet && !s.moerserZielt) ? optikBildAnteil(*waffe, s.zielAnteil) : 0.0f;
    WaffenWerte zuschauerWaffe{};
    bool hatZuschauerWaffe = false;
    float zuschauerOptikBild = 0.0f;
    if (s.ausgeblutet && live.zuschauerFirstPerson && zuschauerZiel && werte) {
        if (hatVollZuschauer) {
            const SpielerZustand& zs = z.zuschauer.spieler;
            if (!zs.messerAusgeruestet && !zs.moerserZielt) {
                zuschauerWaffe = berechneZuschauerWaffe(*werte, z.zuschauer, live.koopLobby);
                hatZuschauerWaffe = true;
                if (!zs.amBodenLiegt) {
                    zuschauerOptikBild = optikBildAnteil(zuschauerWaffe, zs.zielAnteil);
                }
            }
        } else if (!zuschauerZiel->messerAusgeruestet) {
            zuschauerWaffe = berechneMitspielerWaffe(*werte, *zuschauerZiel, live.koopLobby);
            hatZuschauerWaffe = true;
            if (!zuschauerZiel->amBodenLiegt) {
                zuschauerOptikBild = optikBildAnteil(zuschauerWaffe, zuschauerZiel->zielAnteil);
            }
        }
    }
    const bool empAus = !s.tot && s.empRest > 0.01f;
    bild.effekte.waermebild =
        (waffe && !s.messerAusgeruestet && waffe->optik == OptikArt::Waermebild && optikBild > 0.5f && !s.tot && !empAus) ||
        (hatZuschauerWaffe && zuschauerWaffe.optik == OptikArt::Waermebild && zuschauerOptikBild > 0.5f);
    if (waffe && !s.messerAusgeruestet && waffe->lampe && !s.tot && !empAus) {
        bild.effekte.lampe = true;
        bild.effekte.lampeRichtung = blickrichtung(k.gier, k.neigung);
        bild.effekte.lampeOrt = k.auge + bild.effekte.lampeRichtung * 0.3f;
    } else if (s.ausgeblutet && live.zuschauerFirstPerson && zuschauerZiel &&
               ((hatZuschauerWaffe && zuschauerWaffe.lampe) || istStromausfallAktiv(z))) {
        bild.effekte.lampe = true;
        bild.effekte.lampeRichtung = blickrichtung(k.gier, k.neigung);
        bild.effekte.lampeOrt = k.auge + bild.effekte.lampeRichtung * 0.3f;
        bild.effekte.lampeStaerke = (hatZuschauerWaffe && zuschauerWaffe.lampe)
                                        ? (istStromausfallAktiv(z) ? 4.2f : 2.6f)
                                        : 1.55f;
    }

    // --- Map ----------------------------------------------------------------
    std::vector<Instanz> kulisseOhneSchatten;
    if (welt.szene() == Szene::Wellen) {
        fuegeIndustrieWeltHinzu(welt.bloecke(), bild.welt, kulisseOhneSchatten);
        fuegeHallenStaubHinzu(bild.weich, bild.effekte.waermebild);
    } else {
        for (const Block& block : welt.bloecke()) {
            const bool glatt = block.art == BlockArt::Markierung || block.art == BlockArt::Zielscheibe;
            bild.welt.push_back(macheInstanz(block.lage(), block.farbe, glatt ? InstanzArt::Normal : InstanzArt::Raster));
        }
    }

    // --- Einschussmarken auf Zielscheiben und Zielwand ---------------------------
    for (const Einschussmarke& marke : z.marken) {
        bild.welt.push_back(macheInstanz(aufFlaeche(marke.ort, marke.normale, 0.075f, 0.004f), 0xF2C94C));
        bild.welt.push_back(macheInstanz(aufFlaeche(marke.ort, marke.normale, 0.040f, 0.008f), 0x0C0C0C));
    }

    // M5e: Wen die Gegner ansehen und anzielen können (nur fürs Aussehen): den Spieler und, im Koop, die Mitspieler.
    Vec3 blickZiele[1 + MAX_KOOP_SPIELER];
    int blickZielAnzahl = 0;
    if (!s.tot && !s.ausgeblutet) blickZiele[blickZielAnzahl++] = s.ort + Vec3{0.0f, 0.8f * s.augenhoehe, 0.0f};
    for (const MitspielerZustand& m : z.mitspieler) {
        if (!m.aktiv || m.tot || m.ausgeblutet || blickZielAnzahl >= 1 + MAX_KOOP_SPIELER) continue;
        blickZiele[blickZielAnzahl++] = m.ort + Vec3{0.0f, m.amBodenLiegt ? 0.4f : 1.3f, 0.0f};
    }
    // Ein Gegner im Anschlag schaut zu dem, der am ehesten vor ihm steht: Der Kopf dreht hin, und Oberkörper,
    // Kopf und Waffe neigen sich hoch oder runter, wenn das Ziel höher oder tiefer steht.
    auto gegnerBewegung = [&](const SoldatZustand& soldat, std::size_t nummer) {
        FigurBewegung bew;
        bew.lauf = soldat.lauf;
        bew.uhr = z.wellen.zeit;
        bew.saat = 1.7f * static_cast<float>(nummer);
        const float kampf = sanft(std::clamp(soldat.figur.anschlag, 0.0f, 1.0f));
        if (kampf <= 0.01f) return bew;
        const float figSkala = soldat.figur.fuelle > 1.0f ? std::clamp(soldat.figur.fuelle, 1.0f, VEX_SKALA_MAX) : 1.0f;
        const Vec3 brust =
            soldat.figur.pos + Vec3{0.0f, (1.35f - 0.5f * std::clamp(soldat.figur.ducken, 0.0f, 1.0f)) * figSkala, 0.0f};
        float naechster = 1.0e9f, gier = 0.0f, neigung = 0.0f;
        for (int i = 0; i < blickZielAnzahl; ++i) {
            const Vec3 d = blickZiele[i] - brust;
            const float flach = std::hypot(d.x, d.z);
            if (flach < 0.4f || flach > 90.0f) continue;
            const float g = winkelUnterschied(soldat.figur.richtung, std::atan2(d.x, d.z));
            if (std::fabs(g) >= naechster) continue;
            naechster = std::fabs(g);
            gier = g;
            neigung = std::atan2(d.y, flach);
        }
        if (naechster > 1.0e8f) return bew;
        // Steht das Ziel hinter ihm, schaut er nicht hin; neigen tut er sich nur, wenn er etwa hinsieht.
        bew.blickGier = gier * kampf * (1.0f - sanft((naechster - 1.75f) / 0.7f));
        bew.neigung = neigung * kampf * (1.0f - sanft((naechster - 0.5f) / 0.6f));
        bew.zielen = 1.0f;
        return bew;
    };

    // --- Soldaten und Puppen: lebend aus der Pose, tot aus der Physik ----------
    std::vector<Instanz> juggernautLaser; // bedrohlicher roter Ziel-Laser des Juggernauts (ohne Schattenwurf)
    std::vector<Instanz> vfxOhneSchatten; // leuchtende VFX, Taschenlampen-Linsen & v9-Strahlen ohne Schattenwurf

    // Stromausfall (Spezial-Welle & VEX-Stromausfall-Hack): 3-Schichten-Taschenlampen (Gehäuse + HDR-Linse, Kegel, Spotlights).
    const bool stromausfallLampen = istStromausfallAktiv(z) && !bild.effekte.waermebild;
    const float stromT =
        stromausfallLampen
            ? (z.wellen.bossStromausfallRest > 0.0f
                   ? sanft(std::clamp(z.wellen.bossStromausfallRest / 0.8f, 0.0f, 1.0f))
                   : sanft(std::clamp(z.wellen.seitWellenStart / 1.2f, 0.0f, 1.0f)))
            : 0.0f;
    const Vec3 kamVorn = blickrichtung(k.gier, k.neigung);
    struct LampenKandidat {
        GegnerLampe lampe;
        float score = 0.0f;
        bool mitspieler = false;
    };
    std::vector<LampenKandidat> lampenKandidaten;
    if (stromausfallLampen) lampenKandidaten.reserve(28);

    auto registriereTaschenlampe = [&](Vec3 ort, Vec3 dir, const float farbe[3], float weite, float spotStaerke,
                                       float randCos, float maxKegelLen, float maxKegelRadius, float kegelStaerke,
                                       bool mitspieler) {
        if (!stromausfallLampen || stromT <= 0.02f) return;
        const Vec3 zuLampe = ort - k.auge;
        const float dist = laenge(zuLampe);
        // Schicht 2: volumetrischer Lichtkegel (1 instanzierter Draw-Call im Zeichner)
        if (dist <= 48.0f && bild.effekte.lichtKegelAnzahl < MAX_LICHT_KEGEL) {
            const float clipLen = kegelLaengeGegenWelt(welt, ort, dir, maxKegelLen);
            if (clipLen > 0.35f) {
                const float rad = maxKegelRadius * (clipLen / maxKegelLen);
                bild.effekte.lichtKegel[bild.effekte.lichtKegelAnzahl++] =
                    macheLichtKegel(ort, dir, clipLen, rad, farbe, kegelStaerke * stromT);
            }
        }
        // Schicht 3: dynamischer Spotlight-Kandidat (die 6 nächsten/sichtbarsten <= 38 m beleuchten die Welt!)
        if (dist <= 38.0f) {
            const float imBlick = dist > 0.1f ? skalar(zuLampe * (1.0f / dist), kamVorn) : 1.0f;
            const float blickBonus = imBlick > 0.15f ? (imBlick * 8.0f) : -6.0f;
            LampenKandidat kand;
            kand.lampe.ort = ort;
            kand.lampe.richtung = dir;
            kand.lampe.weite = weite;
            kand.lampe.staerke = spotStaerke * stromT;
            kand.lampe.farbe[0] = farbe[0];
            kand.lampe.farbe[1] = farbe[1];
            kand.lampe.farbe[2] = farbe[2];
            kand.lampe.randCos = randCos;
            kand.score = dist - blickBonus - (mitspieler ? 6.0f : 0.0f);
            kand.mitspieler = mitspieler;
            lampenKandidaten.push_back(kand);
        }
    };

    const double spielzeitSzene =
        live.zeitBild >= 0.0 ? live.zeitBild : static_cast<double>(zustand.takt) / 60.0;
    const float spielzeitF = static_cast<float>(spielzeitSzene);

    for (const SoldatZustand& soldat : z.soldaten) {
        auto farbe = [&](TeilArt art) {
            if (soldat.puppe) return farbePuppe(art, soldat.gepanzert);
            return farbeGegner(soldat.typ, art);
        };
        // Der Gepanzerte ohne Helm: Der Helm wurde weggeschossen.
        const bool ohneHelm = istSchwerGepanzert(soldat.typ) && !soldat.helm;
        if (soldat.lebt) {
            FigurPose pose = berechnePose(soldat.figur);
            // M5b: Laufen mit Gewicht, Anschlag, Blenden, Granatwurf; M5e: Laufrichtung, Blick, Neigung, Atmen.
            if (!soldat.puppe) {
                verfeinereGegnerPose(pose, soldat, gegnerBewegung(soldat, static_cast<std::size_t>(&soldat - z.soldaten.data())));
            }
            reagiereAufTreffer(pose, soldat);                      // M5a: nur fürs Auge, die Trefferzonen bleiben
            const bool phantomKatanaAktiv = soldat.typ == GegnerTyp::Phantom && soldat.katanaAnteil > 0.05f;
            for (const FigurTeil& teil : pose) {
                if (teil.art == TeilArt::Waffe) {
                    // Puppen tragen keine Waffe; Gegner ein echtes Waffenmodell (M5a/M5b).
                    // Beim Phantom während des Katana-Überfalls wird das Katana in fuegePhantomExtrasHinzu gezeichnet.
                    if (!soldat.puppe && !phantomKatanaAktiv) {
                        const Vec3 sx{teil.welt.m[0], teil.welt.m[1], teil.welt.m[2]};
                        const Vec3 sy{teil.welt.m[4], teil.welt.m[5], teil.welt.m[6]};
                        const Vec3 sz{teil.welt.m[8], teil.welt.m[9], teil.welt.m[10]};
                        const Mat4 rahmen = teil.welt * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f),
                                                                    1.0f / std::max(laenge(sy), 1.0e-4f),
                                                                    1.0f / std::max(laenge(sz), 1.0e-4f)});
                        float spin = 0.0f, hitze = 0.0f;
                        if (soldat.typ == GegnerTyp::Juggernaut) {
                            const float a = std::clamp(soldat.figur.anschlag, 0.0f, 1.0f);
                            const float drehFaktor = a >= 0.92f ? 28.0f : (a >= 0.58f ? 14.0f * (a - 0.50f) / 0.42f : 0.0f);
                            spin = z.wellen.zeit * drehFaktor + 1.3f * static_cast<float>(&soldat - z.soldaten.data());
                            hitze = a >= 0.92f ? 1.0f : (a >= 0.58f ? 0.25f + 0.50f * (a - 0.58f) / 0.34f : 0.0f);
                            // Bedrohlicher roter Ziel-Laser aus dem Unterlauf-Modul der Minigun!
                            if (soldat.geblendet <= 0.3f && a > 0.42f) {
                                const Vec3 lStart = transformierePunkt(rahmen, {0.0f, -0.095f, 0.14f});
                                const Vec3 lDir = normiert(transformiereRichtung(rahmen, {0.0f, 0.0f, 1.0f}));
                                float lWeit = 42.0f;
                                for (const Block& block : welt.bloecke()) {
                                    const float d = strahlTrifftQuader(lStart, lDir, block.lage());
                                    if (d >= 0.05f && d < lWeit) lWeit = d;
                                }
                                if (lWeit > 0.2f) {
                                    const Vec3 lEnde = lStart + lDir * lWeit;
                                    strich(juggernautLaser, lStart, lEnde, a >= 0.58f ? 0.0042f : 0.0026f, 0xFF1A10);
                                    fuegeLaserPunktHinzu(juggernautLaser, lEnde, lDir, laenge(lEnde - k.auge), 0xFF1A10, 0xFF9870);
                                }
                            }
                        }
                        const bool vexHeiss = z.vex.aktiv && (z.vex.ueberhitzt || z.vex.phase >= 3);
                        const bool vexLaser = z.vex.aktiv && z.vex.warnLaserAktiv;
                        zeichneGegnerWaffe(bild.welt, welt.werte(), soldat.typ, teil.welt, 0.0f, spin, hitze,
                                           soldat.tankIntakt, soldat.flammeAktiv, spielzeitSzene, &vfxOhneSchatten,
                                           vexHeiss, vexLaser);

                        // Stromausfall-Taschenlampe an der Gegnerwaffe (Schicht 1 + 2 + 3; Bomber nutzt Stirnlampe, Phantom NVG).
                        if (stromausfallLampen && soldat.typ != GegnerTyp::Bomber && soldat.typ != GegnerTyp::Phantom) {
                            Vec3 lokalLampe{0.038f, -0.020f, 0.24f};
                            float lampeLen = 0.11f;
                            float lampeDia = 0.032f;
                            if (soldat.typ == GegnerTyp::Juggernaut) {
                                lokalLampe = {0.095f, 0.020f, 0.12f};
                                lampeLen = 0.16f;
                                lampeDia = 0.052f;
                            } else if (soldat.typ == GegnerTyp::KommandantVex) {
                                const float vSk = std::clamp(std::max(1.0f, soldat.figur.fuelle), 1.0f, VEX_SKALA_MAX);
                                lokalLampe = {0.068f * vSk, 0.030f * vSk, 0.24f * vSk};
                                lampeLen = 0.15f * vSk;
                                lampeDia = 0.044f * vSk;
                            } else if (soldat.typ == GegnerTyp::Schildtraeger ||
                                       (soldat.typ == GegnerTyp::Pyromane && !soldat.tankIntakt)) {
                                lokalLampe = {0.0f, -0.045f, 0.11f};
                                lampeLen = 0.08f;
                                lampeDia = 0.026f;
                            } else if (soldat.typ == GegnerTyp::Pyromane) {
                                lokalLampe = {0.042f, 0.022f, 0.22f};
                                lampeLen = 0.12f;
                                lampeDia = 0.036f;
                            }
                            const Mat4 lampenBasis = rahmen * verschiebung(lokalLampe);
                            bild.welt.push_back(macheInstanz(lampenBasis * drehungX(0.5f * PI) *
                                                                 skalierung({lampeDia, lampeLen, lampeDia}),
                                                             0x181B20, InstanzArt::WaffenStahl, Form::Zylinder));
                            const unsigned int linsenHex =
                                soldat.typ == GegnerTyp::KommandantVex
                                    ? 0xFF8860u
                                    : ((soldat.typ == GegnerTyp::Sniper || soldat.typ == GegnerTyp::Infiltrator ||
                                        soldat.typ == GegnerTyp::Phantom || soldat.typ == GegnerTyp::Techniker)
                                           ? 0xDFF0FFu
                                           : 0xFFF4D6u);
                            vfxOhneSchatten.push_back(
                                macheInstanz(lampenBasis * verschiebung({0.0f, 0.0f, 0.5f * lampeLen + 0.008f}) *
                                                 drehungX(0.5f * PI) * skalierung({lampeDia * 0.92f, 0.016f, lampeDia * 0.92f}),
                                             linsenHex, InstanzArt::Leuchtend, Form::Zylinder));
                            const Vec3 lOrt = transformierePunkt(lampenBasis, {0.0f, 0.0f, 0.5f * lampeLen + 0.02f});
                            const Vec3 lDir = normiert(transformiereRichtung(rahmen, {0.0f, 0.0f, 1.0f}));
                            if (soldat.typ == GegnerTyp::Juggernaut || soldat.typ == GegnerTyp::KommandantVex) {
                                constexpr float fJug[3] = {1.0f, 0.86f, 0.68f};
                                constexpr float fVex[3] = {1.0f, 0.42f, 0.24f};
                                registriereTaschenlampe(lOrt, lDir, soldat.typ == GegnerTyp::KommandantVex ? fVex : fJug,
                                                        32.0f, 3.8f, 0.78f, 14.0f, 2.8f, 0.15f, false);
                            } else if (soldat.typ == GegnerTyp::Sniper || soldat.typ == GegnerTyp::Infiltrator ||
                                       soldat.typ == GegnerTyp::Phantom || soldat.typ == GegnerTyp::Techniker) {
                                constexpr float fLed[3] = {0.80f, 0.92f, 1.0f};
                                registriereTaschenlampe(lOrt, lDir, fLed, 28.0f, 2.7f, 0.90f, 12.5f, 1.55f, 0.115f, false);
                            } else {
                                constexpr float fHalo[3] = {1.0f, 0.92f, 0.76f};
                                registriereTaschenlampe(lOrt, lDir, fHalo, 24.0f, 2.5f, 0.86f, 11.0f, 1.85f, 0.115f, false);
                            }
                        }
                    }
                    if (!soldat.puppe && soldat.typ == GegnerTyp::Sniper) {
                        zeichneZielfernrohrBlitz(vfxOhneSchatten, soldat, teil.welt, k, z.wellen.zeit);
                    }
                    continue;
                }
                if (ohneHelm && teil.art == TeilArt::Helm) continue;
                unsigned int f = farbe(teil.art);
                if (soldat.brennt > 0.0f) f = mischeFarbe(f, 0xFF6A14, 0.45f);
                // Geblendet: kurz heller (Blendgranate) – man sieht, wer gerade nichts sieht.
                if (soldat.geblendet > 0.5f) f = mischeFarbe(f, 0xE8E8C8, 0.25f);
                fuegeGegnerTeilHinzu(bild.welt, teil.welt, teil.art, soldat.typ, soldat.puppe, soldat.gepanzert, soldat.helm, f,
                                     soldat.trefferBlitz, true, 0.0f, spielzeitF);
                // Bomber hat keine Schusswaffe -> im Stromausfall helle taktische Stirnlampe am Kopf!
                if (stromausfallLampen && !soldat.puppe && soldat.typ == GegnerTyp::Bomber && teil.art == TeilArt::Kopf) {
                    const Vec3 kx{teil.welt.m[0], teil.welt.m[1], teil.welt.m[2]};
                    const Vec3 ky{teil.welt.m[4], teil.welt.m[5], teil.welt.m[6]};
                    const Vec3 kz{teil.welt.m[8], teil.welt.m[9], teil.welt.m[10]};
                    const Mat4 kopfRahmen = teil.welt * skalierung({1.0f / std::max(laenge(kx), 1.0e-4f),
                                                                    1.0f / std::max(laenge(ky), 1.0e-4f),
                                                                    1.0f / std::max(laenge(kz), 1.0e-4f)});
                    const Mat4 stirn = kopfRahmen * verschiebung({0.0f, 0.085f, 0.115f});
                    bild.welt.push_back(macheInstanz(stirn * skalierung({0.056f, 0.032f, 0.034f}), 0x181B20,
                                                     InstanzArt::WaffenStahl, Form::Fase));
                    vfxOhneSchatten.push_back(macheInstanz(stirn * verschiebung({0.0f, 0.0f, 0.020f}) * drehungX(0.5f * PI) *
                                                               skalierung({0.026f, 0.012f, 0.026f}),
                                                           0xFFF4D6, InstanzArt::Leuchtend, Form::Zylinder));
                    const Vec3 lOrt = transformierePunkt(stirn, {0.0f, 0.0f, 0.03f});
                    const Vec3 lDir = normiert(transformiereRichtung(kopfRahmen, {0.0f, -0.10f, 1.0f}));
                    constexpr float fBomber[3] = {1.0f, 0.90f, 0.72f};
                    registriereTaschenlampe(lOrt, lDir, fBomber, 22.0f, 2.3f, 0.85f, 10.5f, 1.80f, 0.115f, false);
                } else if (stromausfallLampen && !soldat.puppe && soldat.typ == GegnerTyp::Phantom && teil.art == TeilArt::Kopf) {
                    const Vec3 kx{teil.welt.m[0], teil.welt.m[1], teil.welt.m[2]};
                    const Vec3 ky{teil.welt.m[4], teil.welt.m[5], teil.welt.m[6]};
                    const Vec3 kz{teil.welt.m[8], teil.welt.m[9], teil.welt.m[10]};
                    const Mat4 kopfRahmen = teil.welt * skalierung({1.0f / std::max(laenge(kx), 1.0e-4f),
                                                                    1.0f / std::max(laenge(ky), 1.0e-4f),
                                                                    1.0f / std::max(laenge(kz), 1.0e-4f)});
                    const Vec3 lOrt = transformierePunkt(kopfRahmen, {0.0f, 0.04f, 0.18f});
                    const Vec3 lDir = normiert(transformiereRichtung(kopfRahmen, {0.0f, -0.08f, 1.0f}));
                    constexpr float fNvg[3] = {0.42f, 1.0f, 0.85f};
                    registriereTaschenlampe(lOrt, lDir, fNvg, 18.0f, 1.6f, 0.88f, 8.5f, 1.40f, 0.115f, false);
                }
            }
            if (soldat.typ == GegnerTyp::Schildtraeger) fuegeSchildHinzu(bild.welt, soldat);
            else if (soldat.typ == GegnerTyp::Pyromane) fuegePyroTankHinzu(bild.welt, vfxOhneSchatten, soldat, pose, spielzeitSzene);
            else if (soldat.typ == GegnerTyp::Phantom) {
                fuegePhantomExtrasHinzu(bild.welt, vfxOhneSchatten, bild.weich, soldat, pose, spielzeitSzene,
                                        bild.effekte.waermebild);
            } else if (soldat.typ == GegnerTyp::Techniker) {
                fuegeTechnikerDrohneHinzu(bild.welt, vfxOhneSchatten, soldat, spielzeitSzene);
            } else if (soldat.typ == GegnerTyp::KommandantVex) {
                fuegeVexExoExtrasHinzu(bild.welt, vfxOhneSchatten, bild.weich, soldat, z.vex, pose, spielzeitSzene,
                                       bild.effekte.waermebild);
            }
            // Brandmunition: Flammen und Rauch am Körper kommen seit M5a Schritt 5 aus den Effekten.
        } else if (soldat.leiche) {
            const float aus = leichenAusblendung(soldat.leichenAlter);
            if (aus >= 1.0f) continue;
            for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
                const TeilArt art = TEIL_REIHENFOLGE[t];
                if (art == TeilArt::Waffe) {
                    if (!soldat.puppe) {
                        zeichneGegnerWaffe(bild.welt, welt.werte(), soldat.typ, soldat.teile[static_cast<std::size_t>(t)], aus,
                                           0.0f, 0.0f, soldat.tankIntakt, false, spielzeitSzene, nullptr);
                    }
                    continue;
                }
                if (ohneHelm && art == TeilArt::Helm) continue;
                fuegeGegnerTeilHinzu(bild.welt, soldat.teile[static_cast<std::size_t>(t)], art, soldat.typ, soldat.puppe,
                                     soldat.gepanzert, soldat.helm, farbe(art), 0.0f, false, aus, spielzeitF);
            }
        }
    }
    // Körper, deren Gegner schon wieder frei ist (M5a): liegen bis 30 s nach dem Tod und blenden dann weich aus.
    for (const LiegenderKoerper& k : z.koerper) {
        const float aus = leichenAusblendung(k.alter);
        if (aus >= 1.0f) continue;
        for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
            const TeilArt art = TEIL_REIHENFOLGE[t];
            if (art == TeilArt::Waffe) {
                zeichneGegnerWaffe(bild.welt, welt.werte(), k.typ, k.teile[static_cast<std::size_t>(t)], aus);
                continue;
            }
            if (art == TeilArt::Helm && istSchwerGepanzert(k.typ) && !k.helm) continue;
            const unsigned int f = farbeGegner(k.typ, art);
            fuegeGegnerTeilHinzu(bild.welt, k.teile[static_cast<std::size_t>(t)], art, k.typ, false, false, k.helm, f, 0.0f, false,
                                 aus);
        }
    }

    // --- Koop-Mitspieler (M6-Einschub): moderne Spezialeinheit in Blau/Schiefergrau ---
    std::vector<Instanz> mitspielerLaser; // Strahl und Punkt der Mitspieler-Laser (kommen ohne Schatten ans Ende)
    for (const MitspielerZustand& m : z.mitspieler) {
        if (!m.aktiv || m.ausgeblutet || m.tot) continue;
        // Im 1.-Person-Zuschauermodus den eigenen Körper des beobachteten Mitspielers ausblenden (sein Laserpunkt bleibt beim Fallback)!
        if (zuschauerZiel && live.zuschauerFirstPerson && m.platz == zuschauerZiel->platz) {
            if (!hatVollZuschauer && m.laserAn && !m.amBodenLiegt) {
                fuegeMitspielerLaserHinzu(mitspielerLaser, welt, z, k, m, nullptr);
            }
            continue;
        }
        SoldatZustand pseudo;
        pseudo.lebt = true;
        pseudo.typ = GegnerTyp::Soldat;
        pseudo.helm = true;
        pseudo.figur.pos = m.ort;
        pseudo.figur.richtung = m.gier;
        pseudo.figur.laufPhase = m.schrittPhase;
        const float tempo = std::hypot(m.tempo.x, m.tempo.z);
        // Am Boden liegend: Beinbewegung skaliert mit tatsächlichem Kriechtempo (im Stand ruhig).
        pseudo.figur.schrittWeite = m.amBodenLiegt ? std::clamp(tempo / 1.5f, 0.0f, 0.45f) : std::clamp(tempo / 5.0f, 0.0f, 1.2f);
        pseudo.figur.anschlag = m.amBodenLiegt ? 0.0f : std::max(0.45f, m.zielAnteil);
        pseudo.figur.ducken = m.amBodenLiegt ? 1.0f : m.duckAnteil;
        if (m.amBodenLiegt) pseudo.figur.pos.y -= 0.25f;

        // M5e: Mitspieler gehen sichtbar seitwärts und rückwärts und schauen hoch und runter. Tempo, Blickrichtung
        // und Neigung stehen schon im Snapshot.
        FigurBewegung bew;
        if (!m.amBodenLiegt) {
            bew.lauf = m.tempo;
            bew.neigung = m.neigung;
            bew.zielen = 1.0f;
            bew.uhr = z.wellen.zeit;
            bew.saat = 3.1f * static_cast<float>(m.platz + 1);
            bew.rennen = m.sprintAnteil;
        }

        FigurPose pose = berechnePose(pseudo.figur);
        verfeinereGegnerPose(pose, pseudo, bew);
        SpielerOptik optik; // ohne Werte: Standard-Aussehen
        if (const Werte* w = welt.werte()) optik = spielerOptikVon(*w, mitspielerAussehen(*w, live, m.platz));
        Vec3 laserQuelle;
        bool laserAnSchiene = false;
        for (const FigurTeil& teil : pose) {
            if (teil.art == TeilArt::Waffe) {
                if (!m.amBodenLiegt) {
                    const Vec3 sx{teil.welt.m[0], teil.welt.m[1], teil.welt.m[2]};
                    const Vec3 sy{teil.welt.m[4], teil.welt.m[5], teil.welt.m[6]};
                    const Vec3 sz{teil.welt.m[8], teil.welt.m[9], teil.welt.m[10]};
                    const Mat4 rahmen = teil.welt * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f),
                                                                1.0f / std::max(laenge(sy), 1.0e-4f),
                                                                1.0f / std::max(laenge(sz), 1.0e-4f)});
                    if (m.messerAusgeruestet) {
                        // 3.-Person-Kampfmesser in der rechten Hand des Mitspielers!
                        const Mat4 messerRahmen = rahmen * verschiebung({0.0f, -0.02f, -0.05f}) * drehungY(0.18f) *
                                                  drehungX(-0.15f) * skalierung({1.20f, 1.20f, 1.20f});
                        fuegeKampfmesserHinzu(bild.welt, messerRahmen);
                    } else {
                        laserAnSchiene = zeichneMitspielerWaffe(bild.welt, welt.werte(), m, mitspielerLoadout(live, m.platz),
                                                                teil.welt, &laserQuelle);
                    }
                    // Stromausfall: Mitspieler-Taschenlampe (Kegel + dynamisches Spotlight mit Priorität!)
                    if (stromausfallLampen) {
                        const Vec3 lOrt = m.messerAusgeruestet
                                              ? (m.ort + Vec3{0.0f, mische(1.62f, 1.08f, sanft(m.duckAnteil)), 0.0f} +
                                                 blickrichtung(m.gier, m.neigung) * 0.20f)
                                              : transformierePunkt(rahmen, {0.038f, -0.020f, 0.24f});
                        const Vec3 lDir = blickrichtung(m.gier, m.neigung);
                        if (!m.messerAusgeruestet) {
                            vfxOhneSchatten.push_back(macheInstanz(rahmen * verschiebung({0.038f, -0.020f, 0.28f}) *
                                                                       drehungX(0.5f * PI) * skalierung({0.028f, 0.016f, 0.028f}),
                                                                   0xEBF6FF, InstanzArt::Leuchtend, Form::Zylinder));
                        }
                        constexpr float fTeam[3] = {0.90f, 0.96f, 1.0f};
                        registriereTaschenlampe(lOrt, lDir, fTeam, 26.0f, 2.8f, 0.87f, 11.5f, 1.85f, 0.11f, true);
                    }
                }
                continue;
            }
            // Spieler-Profil: Skin und Accessoires dieses Mitspielers (am Boden rot getönt; das helle Freund-Band
            // bleibt bei jedem Skin und Hut).
            fuegeSpielerTeilHinzu(bild.welt, vfxOhneSchatten, teil.welt, teil.art, optik, m.amBodenLiegt, z.wellen.zeit);
        }
        if (m.laserAn && !m.amBodenLiegt && !m.messerAusgeruestet) {
            fuegeMitspielerLaserHinzu(mitspielerLaser, welt, z, k, m, laserAnSchiene ? &laserQuelle : nullptr);
        }
    }

    // Stromausfall Schicht 3: die 6 nächsten / sichtbarsten Gegner- & Mitspieler-Spotlights in den Shader laden.
    if (!lampenKandidaten.empty()) {
        std::sort(lampenKandidaten.begin(), lampenKandidaten.end(), [](const LampenKandidat& a, const LampenKandidat& b) {
            return a.score < b.score;
        });
        const int n = std::min(static_cast<int>(lampenKandidaten.size()), MAX_GEGNER_LAMPEN);
        bild.effekte.gegnerLampenAnzahl = n;
        for (int i = 0; i < n; ++i) {
            bild.effekte.gegnerLampen[i] = lampenKandidaten[static_cast<std::size_t>(i)].lampe;
        }
    }

    // --- Leuchtspuren: ein kurzes, helles Stück, das die Schussbahn entlangfliegt ---
    for (const Leuchtspur& spur : z.spuren) {
        const Vec3 d = spur.nach - spur.von;
        const float l = laenge(d);
        if (l < 1.0f) continue;
        const Vec3 richtung = d * (1.0f / l);
        const float anfang = std::clamp(spur.alter * 520.0f + (spur.vomSpieler ? 2.5f : 0.0f), 0.0f, l);
        const float ende = std::clamp(anfang + 34.0f, 0.0f, l);
        if (ende - anfang < 0.4f) continue;
        strich(bild.welt, spur.von + richtung * anfang, spur.von + richtung * ende, spur.vomSpieler ? 0.018f : 0.035f,
               spur.vomSpieler ? 0xFFE7A8 : 0xFF8A4A);
    }

    // --- Granaten und Armbrust-Bolzen im Flug -------------------------------------
    for (const Granate& granate : z.granaten) {
        if (granate.art == GRANATE_BOLZEN) {
            if (granate.alter < 0.02f && !granate.liegt) continue;
            const Vec3 richtung = laenge(granate.tempo) > 0.1f ? normiert(granate.tempo) : Vec3{0.0f, 0.0f, 1.0f};
            const float gierB = std::atan2(richtung.x, richtung.z);
            const float neigB = -std::asin(std::clamp(richtung.y, -1.0f, 1.0f));
            const Mat4 bm = verschiebung(granate.ort) * drehungY(gierB) * drehungX(neigB);
            // Dunkler Carbon-Schaft + grüne Befiederung + farbige Bolzenspitze
            bild.welt.push_back(macheInstanz(bm * drehungX(0.5f * PI) * skalierung({0.014f, 0.44f, 0.014f}), 0x1E2024,
                                             InstanzArt::Normal, Form::Zylinder));
            bild.welt.push_back(macheInstanz(bm * verschiebung({0.0f, 0.0f, -0.17f}) * skalierung({0.044f, 0.005f, 0.08f}),
                                             0x4CD45A, InstanzArt::Normal, Form::Fase));
            bild.welt.push_back(macheInstanz(bm * verschiebung({0.0f, 0.0f, -0.17f}) * skalierung({0.005f, 0.044f, 0.08f}),
                                             0x4CD45A, InstanzArt::Normal, Form::Fase));
            const ProjektilWirkung wirkung = static_cast<ProjektilWirkung>(granate.bolzenWirkung);
            const bool spreng = wirkung == ProjektilWirkung::Sprengbolzen;
            const bool blend = wirkung == ProjektilWirkung::Blendbolzen;
            const bool rauch = wirkung == ProjektilWirkung::Rauchbolzen;
            const unsigned int kopfFarbe = spreng ? 0xFF5820 : (blend ? 0xF0F4FA : (rauch ? 0x9AA4B0 : 0xB8C0C8));
            const InstanzArt kopfArt = spreng ? InstanzArt::Leuchtend : InstanzArt::Normal;
            bild.welt.push_back(macheInstanz(bm * verschiebung({0.0f, 0.0f, 0.22f}) * skalierung({0.028f, 0.028f, 0.065f}),
                                             kopfFarbe, kopfArt, Form::Fase));
            if (!granate.liegt) {
                strich(bild.welt, granate.ort - richtung * 0.20f, granate.ort - richtung * 1.1f, 0.012f,
                       spreng ? 0xFF8C42 : 0xD8E2EC);
            }
            continue;
        }
        if (granate.art == GRANATE_RAKETE || granate.art == GRANATE_MOLOTOV || granate.art == GRANATE_C4 ||
            granate.art == GRANATE_EMP || granate.art == GRANATE_SHURIKEN) {
            continue;
        }
        if (granate.art != GRANATE_WERFER) {
            // Handgranate (M5b): Rauch/Blend als runde Dosen, Splittergranate abgefast mit Zünderkopf und Bügel.
            const float hoch = granate.art == GRANATE_RAUCH ? 0.13f : (granate.art == GRANATE_BLEND ? 0.11f : 0.09f);
            const Form form = (granate.art == GRANATE_RAUCH || granate.art == GRANATE_BLEND) ? Form::Zylinder : Form::Fase;
            const Mat4 gm = verschiebung(granate.ort + Vec3{0.0f, 0.5f * hoch - 0.04f, 0.0f}) * drehungY(granate.drehung) *
                            drehungX(granate.liegt ? 1.5708f : granate.drehung * 1.3f);
            bild.welt.push_back(macheInstanz(gm * skalierung({0.065f, hoch, 0.065f}), farbeGranate(granate.art),
                                             InstanzArt::Normal, form));
            bild.welt.push_back(macheInstanz(gm * verschiebung({0.0f, 0.5f * hoch + 0.014f, 0.0f}) *
                                                 skalierung({0.026f, 0.026f, 0.026f}),
                                             0x8C9298, InstanzArt::Normal, Form::Zylinder));
            continue;
        }
        // Noch im Rohr (nur die eigene Granate: Bei der eines Grenadiers gibt es kein Rohr vor der Kamera, und im
        // Koop steht das Alter nicht im Snapshot – sie wäre dort sonst nie zu sehen).
        if (granate.alter < 0.03f && !granate.vomGegner) continue;
        bild.welt.push_back(macheInstanz(verschiebung(granate.ort) * drehungX(granate.alter * 9.0f) *
                                             skalierung({0.068f, 0.12f, 0.068f}),
                                         0x3A422E, InstanzArt::Normal, Form::Zylinder));
        const Vec3 zurueck = normiert(granate.tempo) * -1.0f;
        if (granate.vomGegner) {
            // Granate eines Grenadiers (24.11.2026): längere, dickere Rauchspur und ein roter Leuchtpunkt,
            // damit man sie kommen sieht.
            strich(bild.welt, granate.ort + zurueck * 0.1f, granate.ort + zurueck * 3.4f, 0.055f, 0xD8D4C8);
            bild.welt.push_back(macheInstanz(verschiebung(granate.ort) * skalierung({0.11f, 0.11f, 0.11f}), 0xFF5030,
                                             InstanzArt::Leuchtend));
        } else {
            strich(bild.welt, granate.ort + zurueck * 0.1f, granate.ort + zurueck * 1.6f, 0.03f, 0xC9C9C0); // Rauchfahne
        }
    }
    // Explosionen: Feuerball, Rauch und Trümmer kommen seit M5a Schritt 5 aus den Effekten (Ereignis Explosion).

    // --- Rote Fässer (M3, in M5b als echte runde Zylinder mit Warnband) ---------------
    for (const Fass& fass : z.faesser) {
        if (!fass.steht) continue;
        const Mat4 mitte = verschiebung(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f});
        const float d = 2.0f * FASS_RADIUS;
        bild.welt.push_back(macheInstanz(mitte * skalierung({d, FASS_HOEHE, d}), 0xB8322A, InstanzArt::Rost, Form::Zylinder));
        // Verstärkungsringe oben, Mitte und unten
        for (float ring : {-0.46f * FASS_HOEHE, -0.18f, 0.18f, 0.46f * FASS_HOEHE}) {
            bild.welt.push_back(macheInstanz(mitte * verschiebung({0.0f, ring, 0.0f}) *
                                                 skalierung({d + 0.032f, 0.042f, d + 0.032f}),
                                             0x681B16, InstanzArt::Rost, Form::Zylinder));
        }
        // Gelbes Gefahrgut-Warnband in der Mitte
        bild.welt.push_back(macheInstanz(mitte * skalierung({d + 0.014f, 0.14f, d + 0.014f}), 0xE2AE28, InstanzArt::Normal,
                                         Form::Zylinder));
        // Deckel-Spund
        bild.welt.push_back(macheInstanz(mitte * verschiebung({0.10f, 0.5f * FASS_HOEHE + 0.015f, 0.05f}) *
                                             skalierung({0.07f, 0.03f, 0.07f}),
                                         0x3A3D40, InstanzArt::Gitterrost, Form::Zylinder));
    }

    // --- Beute: schönere Platten und Magazine am Boden, weiter gut erkennbar (M3/M5b) ---
    // Seltene Buff- & Leihwaffen-Drops zeichnet szene_events.cpp (verhindert schwebendes Magazin im Gold-Koffer!).
    for (const Beute& beute : z.beute) {
        if (beute.art != BEUTE_PLATTE && beute.art != BEUTE_MAGAZIN) continue;
        const float wippen = 0.04f * std::sin(beute.alter * 3.0f);
        const Mat4 ort = verschiebung(beute.ort + Vec3{0.0f, 0.14f + wippen, 0.0f}) * drehungY(beute.alter * 1.6f);
        if (beute.art == BEUTE_PLATTE) {
            // Ballistische Schutzplatte mit abgefasten Kanten, Keramik-Kern und blauem Trageband.
            const Mat4 p = ort * drehungX(0.32f);
            bild.welt.push_back(macheInstanz(p * skalierung({0.30f, 0.36f, 0.048f}), 0x262E38, InstanzArt::Normal, Form::Fase));
            bild.welt.push_back(macheInstanz(p * verschiebung({0.0f, 0.0f, 0.018f}) * skalierung({0.22f, 0.26f, 0.024f}),
                                             0x3A4758, InstanzArt::Gitterrost, Form::Fase));
            bild.welt.push_back(macheInstanz(p * verschiebung({0.0f, 0.13f, 0.0f}) * skalierung({0.20f, 0.035f, 0.056f}),
                                             0x4B9CD3, InstanzArt::Normal, Form::Fase));
        } else if (beute.art == BEUTE_MAGAZIN) {
            // Gebogenes Magazin mit Stahlboden und zwei sichtbaren Messingpatronen oben.
            const Mat4 m = ort * drehungX(0.18f);
            bild.welt.push_back(macheInstanz(m * skalierung({0.075f, 0.21f, 0.115f}), 0x24272C, InstanzArt::Normal, Form::Fase));
            bild.welt.push_back(macheInstanz(m * verschiebung({0.0f, -0.105f, 0.0f}) * skalierung({0.088f, 0.022f, 0.128f}),
                                             0x444950, InstanzArt::Gitterrost, Form::Fase));
            for (float zOff : {-0.022f, 0.022f}) {
                bild.welt.push_back(macheInstanz(m * verschiebung({0.0f, 0.112f, zOff}) * drehungX(0.5f * PI) *
                                                     skalierung({0.026f, 0.095f, 0.026f}),
                                                 0xD8B048, InstanzArt::Gold, Form::Zylinder));
            }
        }
        vfxOhneSchatten.push_back(
            macheInstanz(verschiebung(beute.ort + Vec3{0.0f, 0.46f + wippen, 0.0f}) * drehungY(beute.alter * 3.0f) *
                             drehungZ(0.7854f) * skalierung({0.068f, 0.068f, 0.068f}),
                         beute.art == BEUTE_PLATTE ? 0x6FD0FF : 0xF2C94C, InstanzArt::Leuchtend, Form::Fase));
    }

    // --- Weggeschossene Helme (M3/M5b: abgefaster Helm mit Visierrand) ------------------
    for (const FliegenderHelm& helm : z.helme) {
        const Mat4 hm = verschiebung(helm.ort) * drehungX(helm.drehung) * drehungY(0.7f * helm.drehung);
        bild.welt.push_back(macheInstanz(hm * skalierung({0.26f, 0.14f, 0.27f}), 0x1A1D22, InstanzArt::Normal, Form::Fase));
        bild.welt.push_back(macheInstanz(hm * verschiebung({0.0f, -0.05f, 0.11f}) * skalierung({0.22f, 0.05f, 0.06f}), 0x10151B,
                                         InstanzArt::Glas, Form::Fase));
    }

    // --- Rauchwolken (M5a, Schritt 5): eine weiche, dichte Wolke statt grauer Ballen ------
    // Der Kern ist genau die Kugel, mit der der Spielkern prüft, ob Gegner hindurchsehen (Rauchwolke::sichtMitte,
    // sichtRadius): Ein Sehstrahl, der sie auch nur streift, ist fast ganz verdeckt. Außen herum liegen weiche
    // Bäusche, die den Rand wolkig machen. Das Wärmebild sieht weiter hindurch (M3).
    if (!bild.effekte.waermebild && werte) {
        for (const Rauchwolke& wolke : z.rauch) {
            const float aufbau = werte->rauch.aufbau;
            const float rs = wolke.sichtRadius(aufbau);
            if (rs < 0.05f) continue;
            std::uint32_t saat = 0;
            std::memcpy(&saat, &wolke.ort.x, sizeof saat);
            std::uint32_t saat2 = 0;
            std::memcpy(&saat2, &wolke.ort.z, sizeof saat2);
            saat = saat * 31u + saat2;
            const Vec3 mitte = wolke.sichtMitte(aufbau);
            // In der letzten halben Sekunde wird die Wolke dünner, statt auf einen Schlag zu verschwinden.
            const float bleibt = std::clamp((wolke.dauer - wolke.alter) / 0.5f, 0.0f, 1.0f);
            const float versatz = 0.013f * static_cast<float>(saat & 1023u) + 0.07f * wolke.alter;

            // Kern: Kugel mit dem Radius RAND mal dem Sichtradius. Bis zum Sichtradius (der Kugel des Spielkerns)
            // ist sie voll dicht, im Rand dahinter läuft sie weich aus. Dichte so, dass schon der kürzeste Weg
            // durch den Rand (genau von außen zur Mitte hin) zu etwa 96 % verdeckt: Wer für die Gegner im Rauch
            // steht, ist auch für dich kaum zu sehen. (Strecke durch den Rand, gewichtet wie im Shader:
            // R ((1 - k) - (1 - k³)/3) / (1 - k²) mit k = 1/RAND; 0,87 = schwächste Stelle des Rauschens.)
            constexpr float RAND = 1.15f;
            constexpr float KERN_RAUSCHEN = 0.45f;
            constexpr float K = 1.0f / RAND;
            const float rk = RAND * rs;
            const float randStrecke = rk * ((1.0f - K) - (1.0f - K * K * K) / 3.0f) / (1.0f - K * K);
            const float dichte = 3.3f / (randStrecke * (1.0f - 0.88f * KERN_RAUSCHEN)) * bleibt;
            float grau[3];
            linearAus(0xB9BDBF, grau);
            bild.weich.push_back(macheWeich(verschiebung(mitte) * skalierung({2.0f * rk, 2.0f * rk, 2.0f * rk}), grau, dichte,
                                            0.0f, 0.0f, KERN_RAUSCHEN, versatz, K));

            // Bäusche am Rand: drehen sich langsam, liegen eher oben (unten schneidet sie der Boden ab).
            for (int k = 0; k < 22; ++k) {
                const std::uint32_t h = saat + static_cast<std::uint32_t>(k) * 2654435761u;
                const float winkel = 6.2832f * haschZahl(h) + 0.04f * wolke.alter;
                const float steil = -0.30f + 1.20f * haschZahl(h + 1u);
                const float flach = std::sqrt(std::max(1.0f - std::min(steil * steil, 1.0f), 0.0f));
                const float weit = rs * (0.82f + 0.26f * haschZahl(h + 2u));
                const Vec3 ort = mitte + Vec3{std::cos(winkel) * flach, steil, std::sin(winkel) * flach} * weit;
                const float rb = rs * (0.30f + 0.20f * haschZahl(h + 3u)) * (1.0f + 0.05f * std::sin(wolke.alter * 0.5f + k));
                float farbe[3];
                linearAus((k & 1) ? 0xB1B5B8 : 0xC4C8CA, farbe);
                bild.weich.push_back(macheWeich(verschiebung(ort) * drehungY(1.7f * static_cast<float>(k)) *
                                                    skalierung({2.0f * rb, 1.7f * rb, 2.0f * rb}),
                                                farbe, 1.7f / ((4.0f / 3.0f) * 0.85f * rb) * bleibt, 0.0f, 0.0f, 0.9f,
                                                versatz + 3.7f * static_cast<float>(k)));
            }
        }
    }

    // --- Mega-Update (v9) + Boss-Offensive Phase 1 & 2 (Kommandant VEX): modulare Szenen-Erweiterungen ---
    {
        const int verdeckterMitspieler =
            (s.ausgeblutet && live.zuschauerFirstPerson && zuschauerZiel) ? zuschauerZiel->platz : -1;
        ergaenzeSzeneAusruestung(welt, z, k, spielzeitSzene, bild, vfxOhneSchatten, live.zuschauerFirstPerson);
        ergaenzeSzeneBosse(welt, z, k, spielzeitSzene, bild, vfxOhneSchatten);
        ergaenzeSzeneVex(welt, z, k, spielzeitSzene, bild, vfxOhneSchatten);
        ergaenzeSzeneEvents(welt, z, k, spielzeitSzene, bild, vfxOhneSchatten);
        ergaenzeSzeneKoop(welt, z, k, spielzeitSzene, bild, vfxOhneSchatten, verdeckterMitspieler);
        // Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien (Verteiler in szene_feld_ks.cpp)
        ergaenzeSzeneFeldKs(welt, z, k, spielzeitSzene, bild, vfxOhneSchatten);
    }

    // --- Kulisse am Horizont (M5b, Schritt 8): am Ende der Welt-Liste, ohne Schattenwurf ---
    if (!kulisseOhneSchatten.empty()) {
        bild.welt.insert(bild.welt.end(), kulisseOhneSchatten.begin(), kulisseOhneSchatten.end());
        bild.effekte.ohneSchatten += static_cast<int>(kulisseOhneSchatten.size());
    }
    // --- Leuchtende VFX-Strahlen, Lampen-Linsen, Pings & Mörserringe: ohne Schattenwurf ---
    if (!vfxOhneSchatten.empty()) {
        bild.welt.insert(bild.welt.end(), vfxOhneSchatten.begin(), vfxOhneSchatten.end());
        bild.effekte.ohneSchatten += static_cast<int>(vfxOhneSchatten.size());
    }
    // --- Laser der Koop-Mitspieler & des Juggernauts: ebenfalls ohne Schattenwurf ans Ende ---
    if (!mitspielerLaser.empty()) {
        bild.welt.insert(bild.welt.end(), mitspielerLaser.begin(), mitspielerLaser.end());
        bild.effekte.ohneSchatten += static_cast<int>(mitspielerLaser.size());
    }
    if (!juggernautLaser.empty()) {
        bild.welt.insert(bild.welt.end(), juggernautLaser.begin(), juggernautLaser.end());
        bild.effekte.ohneSchatten += static_cast<int>(juggernautLaser.size());
    }

    // --- Waffe / Mörser-Zielgerät / Kampfmesser in der Hand + Laserstrahl ---
    // Laserpunkt und Strahl kommen ganz ans Ende der Welt-Quader: Sie werfen keinen Schatten.
    const double zielZeit = live.zeitBild >= 0.0 ? live.zeitBild : static_cast<double>(zustand.takt) / 60.0;
    auto zeichneErstePersonAnsicht = [&](const SpielZustand& zSicht, const SpielZustand& zWelt, const WaffenWerte* wWerte,
                                         const Bau* wBau, float sichtOptikBild) {
        const SpielerZustand& zs = zSicht.spieler;
        const WaffenZustand& zw = zSicht.waffe;
        const WaffenKlasse wKl = wWerte ? wWerte->klasse : static_cast<WaffenKlasse>(std::clamp(zw.klasse, 0, WAFFEN_ANZAHL - 1));
        const bool bodenWaffe = zs.amBodenLiegt && istPistole(wKl);
        const bool laserSichtbar = zw.laserAn && !zs.messerAusgeruestet && !zs.moerserZielt && !zs.tot &&
                                   (!zs.amBodenLiegt || bodenWaffe);
        if (!zs.tot && !zs.amBodenLiegt && zeichneErstePersonFeldKs(welt, zSicht, zWelt, k, zielZeit, bild)) {
            // Grundgerüst 29.11.2026: Napalm-Zielgerät bzw. Minigun im Juggernaut-Anzug (Gruppen-Dateien)
        } else if (!zs.tot && !zs.amBodenLiegt && zs.moerserZielt) {
            const MoerserVorschau mv = berechneMoerserVorschau(welt, zWelt, k);
            Vec3 quelle;
            Vec3 richtungLokal{0.0f, 0.0f, 1.0f};
            baueMoerserZielgeraet(zSicht, k, zielZeit, mv.dachBlockiert, mv.gueltig, bild.nah, &quelle, &richtungLokal);

            const float strecken =
                std::tan(gradZuBogen(k.sichtfeldGrad) * 0.5f) / std::tan(gradZuBogen(WAFFEN_SICHTFELD) * 0.5f);
            const Mat4 kam = kameraLage(k);
            const Vec3 lokal{quelle.x * strecken, quelle.y * strecken, quelle.z};
            const Vec3 dirLokal = normiert({richtungLokal.x * strecken, richtungLokal.y * strecken, richtungLokal.z});
            const Vec3 start = transformierePunkt(kam, lokal);
            const Vec3 geraetDir = normiert(transformiereRichtung(kam, dirLokal));
            const unsigned int strahlFarbe = mv.dachBlockiert ? 0xFFA622 : 0x2AFF68;
            const std::size_t vorher = bild.welt.size();
            if (mv.gueltig) {
                const Vec3 strahlDir = normiert(mv.laserTreffer - start);
                const unsigned int punktAussen = mv.dachBlockiert ? 0xFF9418 : 0x22FF60;
                const unsigned int punktKern = mv.dachBlockiert ? 0xFFF0C8 : 0xDCFFE6;
                fuegeLaserPunktHinzu(bild.welt, mv.laserTreffer, strahlDir, mv.entfernung, punktAussen, punktKern);
                if (laenge(mv.laserTreffer - start) > 0.08f && skalar(mv.laserTreffer - start, strahlDir) > 0.04f) {
                    strich(bild.welt, start, mv.laserTreffer, 0.0022f * strecken, strahlFarbe);
                }
            } else {
                const Vec3 ziel = k.auge + blickrichtung(k.gier, k.neigung) * 45.0f;
                strich(bild.welt, start, ziel, 0.0016f * strecken, 0x24CC58);
                (void)geraetDir;
            }
            bild.effekte.ohneSchatten += static_cast<int>(bild.welt.size() - vorher);
        } else if (!zs.tot && !zs.amBodenLiegt && zs.messerAusgeruestet) {
            baueMesserAnsicht(zSicht, k, bild.nah);
        } else if (!zs.tot && (!zs.amBodenLiegt || bodenWaffe) && sichtOptikBild < 0.92f) {
            Vec3 quelle;
            Vec3 richtungLokal{0.0f, 0.0f, 1.0f};
            const bool mitLaser = baueWaffe(werte, wWerte, wBau, zSicht, k, bild.nah, &quelle, &richtungLokal, bild.effekte);
            if (bodenWaffe) passeWaffeAmBodenAn(zSicht, k, bild);
            if (mitLaser && laserSichtbar) {
                // Die Waffe hat ein eigenes, festes Sichtfeld, die Welt ein anderes. Damit der Strahl im
                // Bild genau an der Seitenschiene beginnt und ohne Knick parallel zum Lauf weiterläuft,
                // werden Startpunkt und Richtung gleichermaßen ins Sichtfeld der Welt umgerechnet.
                const float strecken =
                    std::tan(gradZuBogen(k.sichtfeldGrad) * 0.5f) / std::tan(gradZuBogen(WAFFEN_SICHTFELD) * 0.5f);
                const Mat4 kam = kameraLage(k);
                const Vec3 lokal{quelle.x * strecken, quelle.y * strecken, quelle.z};
                const Vec3 dirLokal = normiert({richtungLokal.x * strecken, richtungLokal.y * strecken, richtungLokal.z});
                const Vec3 start = transformierePunkt(kam, lokal);
                const Vec3 laserDir = normiert(transformiereRichtung(kam, dirLokal));
                // Falls der Spieler ganz dicht an einer Wand steht, verhindert der kurze Prüfstahl vom Auge,
                // dass der Laser durch die Wand dahinter springt.
                const Vec3 zumStart = start - k.auge;
                const float startAbstand = laenge(zumStart);
                const Vec3 strahlStart =
                    (startAbstand > 0.02f &&
                     laserReichweite(welt, zWelt, k.auge, zumStart * (1.0f / startAbstand), startAbstand) < startAbstand - 0.01f)
                        ? k.auge
                        : start;
                const float entfernung = laserReichweite(welt, zWelt, strahlStart, laserDir, 150.0f);
                if (entfernung > 0.08f) {
                    const Vec3 treffer = strahlStart + laserDir * entfernung;
                    const std::size_t vorher = bild.welt.size();
                    fuegeLaserPunktHinzu(bild.welt, treffer, laserDir, laenge(treffer - k.auge));
                    if (laenge(treffer - start) > 0.06f && skalar(treffer - start, laserDir) > 0.04f) {
                        strich(bild.welt, start, treffer, 0.0014f * strecken, 0xFF2A1E);
                    }
                    bild.effekte.ohneSchatten += static_cast<int>(bild.welt.size() - vorher);
                }
            }
        } else if (laserSichtbar && !zs.tot && !zs.amBodenLiegt) {
            // Durchs Zielfernrohr (Waffe ausgeblendet): feiner Laserpunkt geradeaus auf dem Ziel.
            const Vec3 vorn = blickrichtung(k.gier, k.neigung);
            const float entfernung = laserReichweite(welt, zWelt, k.auge, vorn, 150.0f);
            const Vec3 treffer = k.auge + vorn * entfernung;
            const std::size_t vorher = bild.welt.size();
            fuegeLaserPunktHinzu(bild.welt, treffer, vorn, entfernung);
            bild.effekte.ohneSchatten += static_cast<int>(bild.welt.size() - vorher);
        }
    };

    if (!s.ausgeblutet) {
        zeichneErstePersonAnsicht(z, z, waffe, welt.bau(), optikBild);
    } else if (hatVollZuschauer && werte) {
        SpielZustand zSicht;
        zSicht.spieler = z.zuschauer.spieler;
        zSicht.spieler.ausgeblutet = false;
        zSicht.waffe = z.zuschauer.waffe;
        zSicht.ansicht = z.zuschauer.ansicht;
        const SpielerZustand& zs = z.zuschauer.spieler;
        const bool aktiveIstLeih =
            zs.hatLeihwaffe && zs.leihwaffeSaat != 0u && static_cast<int>(zs.leihwaffePlatz) == z.zuschauer.aktiveWaffe;
        const Bau zuschauerBau =
            berechneMitspielerBau(*werte, z.zuschauer.platz, z.zuschauer.waffe.klasse, aktiveIstLeih, zs.leihwaffeSaat,
                                  live.koopLobby);
        const WaffenWerte zuschauerW = berechneZuschauerWaffe(*werte, z.zuschauer, live.koopLobby);
        zeichneErstePersonAnsicht(zSicht, z, &zuschauerW, &zuschauerBau, zuschauerOptikBild);
    } else if (zuschauerZiel && live.zuschauerFirstPerson) {
        if (zuschauerZiel->amBodenLiegt) {
            // Am Boden liegender Mitspieler: Last-Stand-Pistole gekippt in der 1.-Person-Ansicht anzeigen!
            const WaffenKlasse klasse = static_cast<WaffenKlasse>(
                std::clamp(zuschauerZiel->aktiveWaffeKlasse, 0, WAFFEN_ANZAHL - 1));
            if (istPistole(klasse)) {
                const float ads = sanft(zuschauerZiel->zielAnteil);
                const float rueck = zuschauerZiel->muendungsfeuer * 0.025f;
                const Vec3 ort{mische(0.14f, 0.0f, ads), mische(-0.17f, -0.11f, ads), mische(0.36f, 0.30f, ads) - rueck};
                const Mat4 waffenLage = kameraLage(k) * verschiebung(ort) * drehungZ(mische(0.24f, 0.05f, ads)) *
                                        drehungX(mische(0.05f, 0.0f, ads) - 0.06f * zuschauerZiel->muendungsfeuer);
                if (kehreUm(waffenLage, &bild.effekte.waffenInversNah)) bild.effekte.waffenMusterNah = true;
                zeichneMitspielerWaffe(bild.nah, welt.werte(), *zuschauerZiel,
                                       mitspielerLoadout(live, zuschauerZiel->platz), waffenLage);
            }
        } else if (zuschauerZiel->messerAusgeruestet) {
            baueMesserAnsicht(z, k, bild.nah, true, zuschauerZiel->schrittPhase, zuschauerZiel->sprintAnteil);
        } else if (zuschauerOptikBild < 0.92f) {
            // Fallback solange noch kein vollständiger Zuschauer-Snapshot vorliegt.
            const float ads = sanft(zuschauerZiel->zielAnteil);
            const float spr = sanft(zuschauerZiel->sprintAnteil);
            const float bobX = std::sin(zuschauerZiel->schrittPhase) * 0.008f * (1.0f - 0.75f * ads);
            const float bobY = std::fabs(std::cos(zuschauerZiel->schrittPhase)) * 0.006f * (1.0f - 0.75f * ads);
            const float rueck = zuschauerZiel->muendungsfeuer * 0.025f;
            const Vec3 ort = {mische(0.18f, 0.0f, ads) + bobX,
                              mische(-0.18f, -0.125f, ads) - bobY - 0.06f * spr,
                              mische(0.36f, 0.28f, ads) - rueck};
            const Mat4 waffenLage = kameraLage(k) * verschiebung(ort) * drehungY(-0.35f * spr) *
                                    drehungX(0.18f * spr - 0.05f * zuschauerZiel->muendungsfeuer);
            if (kehreUm(waffenLage, &bild.effekte.waffenInversNah)) bild.effekte.waffenMusterNah = true;
            zeichneMitspielerWaffe(bild.nah, welt.werte(), *zuschauerZiel,
                                   mitspielerLoadout(live, zuschauerZiel->platz), waffenLage);
        }
    }
}

} // namespace

void baueSzenenbild(const Welt& welt, const WeltZustand& zustand, const Einstellungen& einstellungen,
                    float seitenverhaeltnis, const BlickLive& live, Szenenbild& bild) {
    bild.welt.clear();
    bild.nah.clear();
    bild.weich.clear();
    bild.kamera = KameraDaten{};
    bild.effekte = BildEffekte{};

    if (hatSpielregeln(welt.szene())) {
        baueSpiel(welt, zustand, einstellungen, seitenverhaeltnis, live, bild);
        return;
    }

    // --- Probe und Belastungstest (M0.5) ------------------------------------
    KameraDaten& k = bild.kamera;
    k.auge = zustand.spieler.pos + Vec3{0.0f, AUGENHOEHE, 0.0f};
    k.gier = live.aktiv ? live.gier : zustand.spieler.gier;
    k.neigung = live.aktiv ? live.neigung : zustand.spieler.neigung;
    k.sichtfeldGrad = 59.0f; // feste Vorgabe der Testszenen: 90 Grad waagerecht bei 16:9

    const bool belastung = welt.szene() == Szene::Belastung;
    bild.schattenMitte = belastung ? Vec3{0.0f, 0.0f, 0.0f} : zustand.spieler.pos;
    bild.schattenRadius = belastung ? 18.0f : 28.0f;

    for (const Block& block : welt.bloecke()) {
        const InstanzArt art = block.art == BlockArt::Boden ? InstanzArt::Raster : InstanzArt::Normal;
        bild.welt.push_back(macheInstanz(block.lage(), block.farbe, art));
    }
    if (welt.szene() == Szene::Probe) {
        const float kante = Welt::wuerfelKante();
        bild.welt.push_back(macheInstanz(verschiebung(Welt::wuerfelMitte()) * drehungY(zustand.wuerfelWinkel) *
                                             skalierung({kante, kante, kante}),
                                         FARBE_WUERFEL));
    }
    for (const Figur& figur : zustand.figuren) {
        for (const FigurTeil& teil : berechnePose(figur)) {
            bild.welt.push_back(macheInstanz(teil.welt, farbeBelastung(teil.art)));
        }
    }
}

bool auswurfPunkt(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                  Auswurf* auswurf) {
    return punktAnDerWaffe(welt, z, einstellungen, seitenverhaeltnis, WaffenStelle::Auswurf, auswurf);
}

bool magazinPunkt(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                  Auswurf* auswurf) {
    return punktAnDerWaffe(welt, z, einstellungen, seitenverhaeltnis, WaffenStelle::Magazin, auswurf);
}

bool muendungsPunkt(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                    Auswurf* auswurf) {
    return punktAnDerWaffe(welt, z, einstellungen, seitenverhaeltnis, WaffenStelle::Muendung, auswurf);
}

float optikBildAnteil(const WaffenWerte& waffe, float zielAnteil) {
    if (waffe.optik != OptikArt::Zielfernrohr && waffe.optik != OptikArt::Waermebild) return 0.0f;
    // Feiner Übergang in [0,68 .. 0,88] (3D-Waffe blendet erst ab >= 0,92 aus -> kein hartes Ploppen mehr!).
    return sanft((zielAnteil - 0.68f) / 0.20f);
}

WaffenWerte berechneMitspielerWaffe(const Werte& werte, const MitspielerZustand& m, const PaketLobbyZustand* lobby) {
    const WaffenKlasse klasse = static_cast<WaffenKlasse>(std::clamp(m.aktiveWaffeKlasse, 0, WAFFEN_ANZAHL - 1));
    const Bau bau = berechneMitspielerBau(werte, m.platz, m.aktiveWaffeKlasse, m.hatLeihwaffe, m.leihwaffeSaat, lobby);
    return berechneWaffe(werte, bau, klasse);
}

WaffenWerte berechneZuschauerWaffe(const Werte& werte, const ZuschauerZustand& zz, const PaketLobbyZustand* lobby) {
    const WaffenKlasse klasse = static_cast<WaffenKlasse>(std::clamp(zz.waffe.klasse, 0, WAFFEN_ANZAHL - 1));
    const SpielerZustand& zs = zz.spieler;
    const bool istLeih = zs.hatLeihwaffe && zs.leihwaffeSaat != 0u && static_cast<int>(zs.leihwaffePlatz) == zz.aktiveWaffe;
    const Bau bau = berechneMitspielerBau(werte, zz.platz, zz.waffe.klasse, istLeih, zs.leihwaffeSaat, lobby);
    return berechneWaffe(werte, bau, klasse);
}

bool projiziere(const KameraDaten& kamera, float seitenverhaeltnis, Vec3 punkt, float* x, float* y) {
    const Mat4 lage = kameraLage(kamera);
    const Vec3 rechts{lage.m[0], lage.m[1], lage.m[2]}, oben{lage.m[4], lage.m[5], lage.m[6]}, vorn{lage.m[8], lage.m[9], lage.m[10]};
    const Vec3 d = punkt - kamera.auge;
    const float tiefe = skalar(d, vorn);
    if (tiefe < 0.05f) return false;
    const float halb = std::tan(gradZuBogen(kamera.sichtfeldGrad) * 0.5f);
    *x = 0.5f + 0.5f * skalar(d, rechts) / (tiefe * halb * std::max(seitenverhaeltnis, 0.1f));
    *y = 0.5f - 0.5f * skalar(d, oben) / (tiefe * halb);
    return true;
}

} // namespace milly
