// Szenenbild: die Waffe in der Hand (1. Person) mit Nachlade- und Handbewegung, Mörser-Zielgerät und
// Messer-Ansicht, dazu punktAnDerWaffe (Auswurf, Magazin, Mündung) für die Punkt-Abfragen in szenenbild.cpp.
#include "darstellung/szenenbild.h"
#include "darstellung/arm_farben.h"
#include "darstellung/farbe.h"

#include "darstellung/industrie_welt.h"
#include "darstellung/szene_extras.h"
#include "darstellung/szenenbild_intern.h"
#include "darstellung/waffenmodell.h"
#include "kern/figuren.h"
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

// Ein Quader von a nach b (Länge entlang a-b, quadratischer Querschnitt), z. B. ein Unterarm (M5a).
Mat4 quaderZwischen(Vec3 a, Vec3 b, float dicke) {
    const Vec3 d = b - a;
    const float l = laenge(d);
    const Vec3 z = l > 1.0e-5f ? d * (1.0f / l) : Vec3{0.0f, 0.0f, 1.0f};
    Vec3 x = kreuz(Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) > 1.0e-3f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = kreuz(z, x);
    const Vec3 m = (a + b) * 0.5f;
    Mat4 r;
    r.m[0] = x.x * dicke, r.m[1] = x.y * dicke, r.m[2] = x.z * dicke;
    r.m[4] = y.x * dicke, r.m[5] = y.y * dicke, r.m[6] = y.z * dicke;
    r.m[8] = z.x * l, r.m[9] = z.y * l, r.m[10] = z.z * l;
    r.m[12] = m.x, r.m[13] = m.y, r.m[14] = m.z;
    return r;
}

// --- Die Waffe in der Hand ---------------------------------------------------

// Nachladen: Waffe kippt weg, das Magazin wird gewechselt (nur bei der Hauptwaffe).
// Schrotflinte (M4): Die Waffe kippt nur wenig, die Hand schiebt Patrone für Patrone ein.
// M5a: Das alte Magazin fällt heraus (`magazinWeg`, die Effekte lassen es dann zu Boden fallen), die Pistole
// hat einen eigenen Ablauf, und bei der Schrotflinte sieht man die Patrone in der Hand.
struct NachladeBild {
    float kippen = 0.0f;
    float magazinTief = 0.0f;
    bool magazinWeg = false;
    float handTief = -1.0f;   // Pistole: linke Hand (-1 = wie das Magazin)
    float schlitten = -1.0f;  // Pistole: Schlitten (-1 = nicht vom Nachladen bestimmt)
    float patrone = -1.0f;    // Schrotflinte: Fortschritt der Patrone (-1 = lädt keine)
    float schrotLaden = 0.0f; // Schrotflinte: wie weit sie zum Laden gedreht ist (0..1)
    float spannhebel = 0.0f;  // Chambern: Spannhebel bzw. Schlitten von der Hand zurückgezogen
    float handSpannen = 0.0f; // Chambern: linke Hand am Spannhebel bzw. auf dem Schlitten
    float pumpe = -1.0f;      // Schrotflinte, Chambern: Pumpe (-1 = wie im Spielkern)
};
// Chambern (M5a): Am Ende des Nachladens aus leer zieht die linke Hand den Spannhebel bzw. den Schlitten zurück
// und lässt ihn vorschnellen. c läuft dabei von 0 bis 1. Liefert, wie weit Hebel und Hand sind.
void chambernBewegung(float c, NachladeBild& n) {
    n.handSpannen = sanft(c / 0.22f) * (1.0f - sanft((c - 0.62f) / 0.30f));
    n.spannhebel = c < 0.55f ? sanft((c - 0.22f) / 0.28f) : 1.0f - sanft((c - 0.55f) / 0.06f);
    n.schlitten = c < 0.55f ? 1.0f : 1.0f - sanft((c - 0.55f) / 0.06f);
}

NachladeBild nachladeBewegung(const WaffenZustand& w, bool patronen, bool pistole, bool ohneKammer = false,
                              bool rpg = false) {
    NachladeBild n;
    if (!w.laedtNach) return n;
    const float t = std::clamp(w.nachladeAnteil, 0.0f, 1.0f);
    // Chambern (M5a): Der Anteil am Ende gehört dem Durchladen; davor läuft der gewohnte Ablauf (tb von 0 bis 1).
    const float a = w.unterlaufAktiv ? 0.0f : std::clamp(w.chambernAnteil, 0.0f, 0.9f);
    const float tb = a > 0.0f ? std::min(t / (1.0f - a), 1.0f) : t;
    const float c = a > 0.0f ? std::clamp((t - (1.0f - a)) / a, 0.0f, 1.0f) : 0.0f;
    // Die Waffe geht erst nach dem Durchladen zurück in die Grundhaltung.
    const float ausAb = a > 0.0f ? 1.0f - 0.30f * a : 0.85f, ausLaenge = 1.0f - ausAb;
    const float aus = 1.0f - sanft((t - ausAb) / ausLaenge);
    if (rpg && !w.unterlaufAktiv) {
        // RPG-7: Rohr ist nach dem Schuss leer; linke Hand holt eine frische PG-7V-Rakete von links unten,
        // richtet sie vor der Mündung aus, schiebt den Treibsatz gerade ins Rohr und rastet den Gefechtskopf ein.
        n.kippen = sanft(t / 0.14f) * (1.0f - sanft((t - 0.84f) / 0.16f));
        if (t < 0.22f) {
            n.magazinWeg = true;
            n.magazinTief = 1.0f;
            n.patrone = 1.0f;
            n.handTief = sanft(t / 0.20f);
        } else if (t < 0.40f) {
            n.magazinWeg = false;
            n.magazinTief = 1.0f;
            n.patrone = 1.0f - sanft((t - 0.22f) / 0.18f);
            n.handTief = 1.0f;
        } else if (t < 0.74f) {
            n.magazinWeg = false;
            n.patrone = 0.0f;
            const float schub = sanft((t - 0.40f) / 0.26f);
            const float rast = sanft((t - 0.67f) / 0.07f);
            n.magazinTief = (1.0f - schub) * 0.92f + (1.0f - rast) * 0.08f;
            n.handTief = 1.0f;
        } else {
            n.magazinWeg = false;
            n.patrone = 0.0f;
            n.magazinTief = 0.0f;
            n.handTief = 1.0f - sanft((t - 0.78f) / 0.18f);
        }
    } else if (patronen && !w.unterlaufAktiv) {
        // Schrotflinte / Granatwerfer: wird gedreht, bis Ladeöffnung/Trommel zu dir zeigt; weich hinein zu Beginn
        // und nach der letzten Patrone wieder heraus (ein Klick bricht ab, dann geht sie sofort zurück).
        // Aus leer (Chambern): Nach der ersten Patrone wird einmal gepumpt (nicht bei ohneKammer).
        const bool letzte = w.munition + 1 >= w.magazin + (ohneKammer ? 0 : 1) || w.reserve == 1;
        n.schrotLaden = sanft(w.nachladeZeit / 0.25f) * (letzte ? 1.0f - sanft((t - 0.70f) / 0.30f) : 1.0f);
        n.patrone = tb;
        if (a > 0.0f) n.pumpe = std::sin(PI * c);
    } else if (pistole && !w.unterlaufAktiv) {
        // Pistole: kippen, Magazin fällt heraus, die linke Hand holt das neue und schiebt es in den Griff;
        // war sie leer, schnellt danach der Schlitten vor.
        n.kippen = 0.75f * sanft(tb / 0.12f) * (a > 0.0f ? aus : 1.0f - sanft((t - 0.80f) / 0.15f));
        if (tb < MAGAZIN_FAELLT_PISTOLE) {
            n.magazinTief = sanft((tb - 0.06f) / 0.12f);
            n.handTief = 1.3f * sanft((tb - 0.08f) / 0.14f);
        } else if (tb < 0.42f) {
            n.magazinWeg = true;
            n.handTief = 1.3f * sanft((tb - 0.08f) / 0.14f);
        } else {
            n.magazinTief = 1.2f * (1.0f - sanft((tb - 0.42f) / 0.18f));
            n.handTief = n.magazinTief;
        }
        if (a > 0.0f) chambernBewegung(c, n);
        else if (w.munition == 0) n.schlitten = t < 0.72f ? 1.0f : 1.0f - sanft((t - 0.72f) / 0.05f);
    } else {
        n.kippen = sanft(tb / 0.15f) * aus;
        // Magazin: zwischen 20 % und 35 % nach unten heraus, zwischen 50 % und 68 % wieder hinein.
        if (!w.unterlaufAktiv) {
            n.magazinTief = sanft((tb - 0.20f) / 0.15f) * (1.0f - sanft((tb - 0.50f) / 0.18f));
            n.magazinWeg = tb >= MAGAZIN_FAELLT_LANGWAFFE && tb < 0.50f;
            // War das Magazin leer, steht der Verschluss offen; nach dem neuen Magazin wird durchgeladen (Chambern).
            if (a > 0.0f) chambernBewegung(c, n);
            else if (w.munition == 0) n.schlitten = t < 0.74f ? 1.0f : 1.0f - sanft((t - 0.74f) / 0.05f);
        }
    }
    return n;
}

// Wo die Waffe in der Hand liegt, im Raum der Kamera (x rechts, y oben, z vorn).
struct HandLage {
    Vec3 ort;
    float nicken = 0.0f; // plus = Mündung nach unten
    float gieren = 0.0f; // plus = Mündung nach rechts
    float rollen = 0.0f;
    Mat4 lage() const { return verschiebung(ort) * drehungY(gieren) * drehungX(nicken) * drehungZ(rollen); }
};

HandLage waffenHandLage(const SpielZustand& z, bool pistole, float kippen, float visierHoehe, float schrotLaden = 0.0f,
                        bool sniper = false, bool rpg = false) {
    const SpielerZustand& s = z.spieler;
    const AnsichtZustand& a = z.ansicht;
    const WaffenZustand& w = z.waffe;
    const float ziel = sanft(s.zielAnteil);
    const float sprint = sanft(s.sprintAnteil);

    // Grundhaltung: aus der Hüfte rechts unten, im Visier genau vor dem Auge.
    // Im Visier liegt die Visierlinie (Kimme und Korn oder die Mitte der Optik) in der Bildmitte.
    // Die Pistole hält man mit gestreckten Armen weiter vorn (M4): So ist sie ganz zu sehen,
    // auch Magazin, Anschlagschaft und Anhänger unten am Griff. Im Visier kommt sie näher ans
    // Auge, damit man durch Kimme und Korn oder das kleine Rotpunkt-Fenster genug sieht.
    // Sniper-Einschub: Die lange L115A3 liegt aus der Hüfte etwas weiter vorn und tiefer (sonst steckte die
    // Schaftkappe in der Kamera).
    const Vec3 huefte = pistole ? Vec3{0.120f, -0.100f, 0.55f}
                        : sniper ? Vec3{0.135f, -0.140f, 0.58f}
                                 : Vec3{0.130f, -0.125f, 0.50f};
    HandLage h;
    Vec3& ort = h.ort;
    float& nicken = h.nicken;
    float& gieren = h.gieren;
    float& rollen = h.rollen;
    ort = mische(huefte, Vec3{0.0f, -visierHoehe, pistole ? 0.32f : 0.40f}, ziel);

    // Wippen beim Laufen (im Visier viel schwächer).
    const float wippen = a.wippStaerke * (1.0f - 0.85f * ziel);
    ort.x += 0.010f * std::sin(a.wippPhase) * wippen;
    ort.y += (0.006f * std::cos(2.0f * a.wippPhase) - 0.004f) * wippen;

    // Sprint: Waffe gesenkt und schräg vor dem Körper.
    ort = ort + Vec3{-0.020f, -0.105f, -0.06f} * sprint;
    nicken -= 0.10f * sprint;
    gieren -= 0.50f * sprint;
    rollen += 0.22f * sprint;

    // Die Waffe zieht beim Umsehen etwas nach (im vollen Visier stark gedämpft, damit kein Optik-Rand einschneidet).
    gieren += 1.2f * a.schwankGier * (1.0f - 0.85f * ziel);
    nicken += 1.2f * a.schwankNeigung * (1.0f - 0.85f * ziel);
    ort.x += 0.25f * a.schwankGier * (1.0f - ziel);

    // Rückstoß: Waffe schlägt zurück; im vollen Visier (ziel > 0,8) bleibt die Visierlinie exakt auf dem Zielpunkt.
    ort.z -= 0.030f * a.waffenRuck * (1.0f - 0.45f * ziel);
    const float zielNickDaempf = 1.0f - sanft(std::clamp(ziel / 0.80f, 0.0f, 1.0f));
    nicken -= 0.030f * a.waffenRuck * zielNickDaempf;

    if (schrotLaden > 0.0f) {
        // Schrotflinte beim Laden (M5a): gehoben und nach links gerollt, so zeigt die Ladeöffnung zu dir.
        ort = ort + Vec3{-0.035f, 0.040f, -0.010f} * schrotLaden;
        gieren -= 0.10f * schrotLaden;
        nicken -= 0.10f * schrotLaden;
        rollen -= 0.62f * schrotLaden;
    }
    if (pistole) {
        // Pistole (M5a): zum Nachladen in die Bildmitte gehoben und geneigt, damit man Griff und Magazin sieht.
        ort = ort + Vec3{-0.070f, 0.050f, -0.030f} * kippen;
        gieren -= 0.60f * kippen; // die linke Seite (Griff, Magazinschacht) zeigt zu dir
        nicken -= 0.22f * kippen;
        rollen += 0.35f * kippen;
    } else if (w.unterlaufAktiv) {
        ort = ort + Vec3{-0.015f, -0.07f, 0.0f} * kippen;
        nicken -= 0.38f * kippen;
        rollen += 0.50f * kippen;
    } else if (rpg) {
        // RPG-7: Rohr nach links-oben anwinkeln und etwas heranziehen, damit die offene Mündung
        // und das Einschieben der neuen Rakete von vorn deutlich im Sichtfeld liegen.
        ort = ort + Vec3{-0.030f, -0.025f, -0.140f} * kippen;
        gieren -= 0.46f * kippen;
        nicken -= 0.16f * kippen;
        rollen -= 0.16f * kippen;
    } else {
        // Langwaffe (M5a, Ammar am 22.11.2026: „wie die Pistole“): zum Nachladen in die Bildmitte gehoben und so
        // gedreht, dass die rechte Seite (Auswurffenster mit Verschluss) und der Magazinschacht zu dir zeigen.
        ort = ort + Vec3{-0.060f, 0.050f, 0.045f} * kippen;
        gieren += 0.34f * kippen;
        nicken -= 0.18f * kippen;
        rollen += 0.30f * kippen;
    }

    // Unterlauf-Waffe gewählt: Die Waffe wird etwas angehoben und leicht gekippt.
    if (w.unterlaufAktiv) {
        ort.y += 0.018f * (1.0f - ziel);
        rollen -= 0.10f * (1.0f - ziel);
    }

    // Waffe ansehen (M5a, Taste I): erst die rechte Seite (Auswurffenster), dann die linke (Anhänger), dann zurück.
    if (s.inspektion > 0.0f || s.inspektionZurueck > 0.0f) {
        // Nach einem Abbruch (Schuss, Zielen ...) geht die Waffe in 0,08 s zurück, statt in einem Bild zu springen.
        const bool zurueck = s.inspektion <= 0.0f;
        const float u = zurueck ? s.inspektionAbbruch : s.inspektion;
        float rein = sanft(u / 0.40f) * (1.0f - sanft((u - (INSPEKTION_DAUER - 0.55f)) / 0.55f));
        if (zurueck) {
            const float rest = std::clamp(s.inspektionZurueck / INSPEKTION_ZURUECK, 0.0f, 1.0f);
            rein *= rest * rest; // gleich zu Beginn schnell weg, damit nicht seitwärts geschossen wird
        }
        const float zweite = sanft((u - 1.40f) / 0.45f);
        Vec3 zeigOrt = pistole ? mische(Vec3{0.02f, -0.055f, 0.38f}, Vec3{0.05f, -0.060f, 0.36f}, zweite)
                               : mische(Vec3{0.02f, -0.070f, 0.47f}, Vec3{0.07f, -0.080f, 0.45f}, zweite);
        if (sniper) zeigOrt = zeigOrt + Vec3{-0.02f, -0.010f, 0.16f}; // Sniper-Einschub: lang, deshalb weiter weg
        ort = mische(ort, zeigOrt, rein);
        gieren = mische(gieren, mische(1.00f, -0.95f, zweite), rein);
        nicken = mische(nicken, mische(-0.18f, 0.10f, zweite), rein);
        rollen = mische(rollen, mische(0.30f, -0.42f, zweite), rein);
    }

    ort.y -= 0.035f * a.landung;
    if (s.klettert) {
        // Beim Klettern geht die Waffe weg, damit beide Hände an der Kante zu sehen sind (M5b).
        const float k = sanft(s.kletterAnteil / 0.18f) * (1.0f - sanft((s.kletterAnteil - 0.82f) / 0.18f));
        ort.y -= 0.52f * k;
        nicken += 0.9f * k;
    }
    // Messer, Stim-Spritze, Granate oder Platte: Die Waffe geht nach unten aus dem Bild (M3/v9).
    const float messer = s.messerAnteil > 0.0f ? sanft(s.messerAnteil / 0.12f) * (1.0f - sanft((s.messerAnteil - 0.8f) / 0.2f)) : 0.0f;
    const float stim = s.stimAnteil > 0.01f ? std::sin(std::clamp(1.0f - s.stimAnteil, 0.0f, 1.0f) * PI) : 0.0f;
    // Waffenwechsel (M4): die alte Waffe geht nach unten weg, die neue kommt von unten.
    const float wechsel = sanft(s.wechselAnteil);
    const float beschaeftigt = std::max(
        {messer, stim, s.granateInHand != 0 ? 1.0f : 0.0f, s.plattenAnteil > 0.0f ? 1.0f : 0.0f, s.wurfAnteil, wechsel});
    ort.y -= 0.55f * beschaeftigt;
    ort.z -= 0.15f * beschaeftigt;
    ort.x += 0.06f * beschaeftigt;
    nicken += 1.1f * beschaeftigt;
    if (s.rutscht) {
        rollen += 0.20f;
        ort.x -= 0.02f;
    }
    return h;
}

} // namespace

namespace szene_intern {

// Das Modell kommt aus waffenmodell.cpp; hier wird es gehalten und bewegt.
// Liefert true, wenn ein Laser an der Waffe leuchtet. laserQuelle und laserRichtung sind dann Ort und
// Laufachse im Raum der Kamera (x rechts, y oben, z vorn), so wie das feste Sichtfeld der Waffe sie zeigt.
bool baueWaffe(const Werte* werte, const WaffenWerte* waffeWerte, const Bau* waffeBau, const SpielZustand& z,
               const KameraDaten& kamera, std::vector<Instanz>& nah, Vec3* laserQuelle, Vec3* laserRichtung,
               BildEffekte& effekte) {
    const SpielerZustand& s = z.spieler;
    const AnsichtZustand& a = z.ansicht;
    const WaffenZustand& w = z.waffe;
    const float ziel = sanft(s.zielAnteil);

    const WaffenKlasse klasse = waffeWerte ? waffeWerte->klasse : WaffenKlasse::Sturmgewehr;
    const bool pistole = istPistole(klasse);
    const bool sniper = klasse == WaffenKlasse::Scharfschuetze;
    const bool rpg = klasse == WaffenKlasse::Rpg;
    const bool patronen = waffeWerte && waffeWerte->einzelnNachladen;
    const bool ohneKammer = waffeWerte && waffeWerte->ohneKammer;

    const NachladeBild nachladen = nachladeBewegung(w, patronen, pistole, ohneKammer, rpg);
    const float kippen = nachladen.kippen;

    WaffenHaltung haltung;
    haltung.magazinTief = nachladen.magazinTief;
    haltung.magazinWeg = nachladen.magazinWeg || (rpg && !w.laedtNach && w.munition <= 0);
    haltung.handTief = nachladen.handTief;
    haltung.patrone = nachladen.patrone;
    haltung.spannhebel = nachladen.spannhebel;
    haltung.handSpannen = nachladen.handSpannen;
    // Verschluss bzw. Schlitten (M5a): fährt bei jedem Schuss kurz zurück (aus dem Mündungsfeuer, das nach dem
    // Schuss in 0,05 s abklingt). Mit leerem Magazin bleibt er offen, bis nachgeladen ist.
    const bool repetierer = sniper && waffeWerte && waffeWerte->pumpe;
    if (klasse != WaffenKlasse::Schrotflinte && klasse != WaffenKlasse::Granatwerfer &&
        klasse != WaffenKlasse::Revolver && klasse != WaffenKlasse::Armbrust &&
        klasse != WaffenKlasse::Rpg && klasse != WaffenKlasse::Flammenwerfer && !repetierer && !w.unterlaufAktiv) {
        haltung.verschluss = std::sqrt(std::clamp(w.muendungsfeuer, 0.0f, 1.0f));
        if (nachladen.schlitten >= 0.0f) haltung.verschluss = nachladen.schlitten;
        else if (w.munition == 0 && !w.laedtNach) haltung.verschluss = 1.0f; // leer: bleibt offen
    }
    haltung.zweibeinAnteil = w.zweibeinAnteil;
    // Der Schaft bleibt auch beim Zielen sichtbar (Ammar, 24.11.2026: soll beim Zielen nicht verschwinden).
    haltung.schaftSichtbar = true;
    haltung.unterlaufAktiv = w.unterlaufAktiv;
    haltung.pumpAnteil = nachladen.pumpe >= 0.0f ? nachladen.pumpe : w.pumpAnteil;
    // Anhänger pendelt beim Laufen, Umsehen und Rückstoß — entkoppelt vom Waffenmodell-Cache,
    // damit Kamerabewegungen kein teures baueWaffenModell() pro Frame auslösen!
    const float anhaengerPendel =
        std::clamp(0.42f * std::sin(a.wippPhase - 0.55f) * a.wippStaerke - 3.8f * a.schwankGier, -0.58f, 0.58f);
    const float anhaengerKipp =
        std::clamp(0.24f * std::cos(2.0f * a.wippPhase) * a.wippStaerke + 2.6f * a.schwankNeigung - 0.35f * a.waffenRuck,
                   -0.45f, 0.45f);
    haltung.anhaengerPendel = 0.0f;
    haltung.anhaengerKipp = 0.0f;

    // Das Modell wird nur neu gebaut, wenn sich Waffe, Bau, Werte-Dateien oder echte Waffen-Haltung geändert haben.
    static WaffenModell modell;
    static Bau gemerkterBau;
    static WaffenKlasse gemerkteKlasse = WaffenKlasse::Sturmgewehr;
    static std::uint64_t gemerkteWerte = 0;
    static WaffenHaltung gemerkteHaltung;
    static bool gemerkt = false;
    static std::vector<std::size_t> anhaengerQuader;
    static Vec3 anhaengerOese;
    static float anhaengerBasisZ = 0.15f;

    const std::uint64_t werteSumme = werte ? werte->pruefsumme : 0;
    if (!gemerkt || !(haltung == gemerkteHaltung) || werteSumme != gemerkteWerte || klasse != gemerkteKlasse ||
        !waffeBau || !(*waffeBau == gemerkterBau)) {
        std::vector<const AttachmentWerte*> teile;
        if (werte && waffeBau) teile = teileVon(*werte, *waffeBau, klasse);
        baueWaffenModell(teile, haltung, modell, klasse);
        anhaengerQuader.clear();
        if (waffeBau && !waffeBau->in(Slot::Anhaenger).empty() && !modell.quader.empty()) {
            WaffenHaltung probeHaltung = haltung;
            probeHaltung.anhaengerPendel = 0.45f;
            WaffenModell probeModell;
            baueWaffenModell(teile, probeHaltung, probeModell, klasse);
            if (probeModell.quader.size() == modell.quader.size()) {
                for (std::size_t qi = 0; qi < modell.quader.size(); ++qi) {
                    bool anders = false;
                    for (int mi = 0; mi < 16; ++mi) {
                        if (std::fabs(modell.quader[qi].lage.m[mi] - probeModell.quader[qi].lage.m[mi]) > 1.0e-5f) {
                            anders = true;
                            break;
                        }
                    }
                    if (anders) anhaengerQuader.push_back(qi);
                }
                if (!anhaengerQuader.empty()) {
                    if (klasse == WaffenKlasse::Rpg) {
                        anhaengerOese = {-0.036f, -0.006f, -0.02f};
                        anhaengerBasisZ = 0.0f;
                    } else if (anhaengerQuader.front() > 0) {
                        // Direkt vor dem ersten pendelnden Teil sitzt die unbewegte Öse (waffenmodell.cpp:678).
                        anhaengerOese = ortVon(modell.quader[anhaengerQuader.front() - 1].lage);
                        anhaengerBasisZ = 0.15f;
                    } else {
                        anhaengerOese = slotAnker(Slot::Anhaenger, klasse);
                        anhaengerBasisZ = 0.15f;
                    }
                }
            }
        }
        gemerkt = waffeBau != nullptr;
        if (waffeBau) gemerkterBau = *waffeBau;
        gemerkteKlasse = klasse;
        gemerkteWerte = werteSumme;
        gemerkteHaltung = haltung;
    }

    const HandLage hand = waffenHandLage(z, pistole, kippen, modell.visierHoehe, nachladen.schrotLaden, sniper, rpg);
    const Mat4 waffe = kameraLage(kamera) * verschiebung(hand.ort) * drehungY(hand.gieren) * drehungX(hand.nicken) *
                       drehungZ(hand.rollen);
    if (kehreUm(waffe, &effekte.waffenInversNah)) effekte.waffenMusterNah = true;
    const bool pendelt = !anhaengerQuader.empty() &&
                         (std::fabs(anhaengerPendel) > 1.0e-4f || std::fabs(anhaengerKipp) > 1.0e-4f);
    const Mat4 anhaengerDelta = pendelt ? (verschiebung(anhaengerOese) * drehungZ(anhaengerBasisZ + anhaengerPendel) *
                                           drehungX(anhaengerKipp) * drehungZ(-anhaengerBasisZ) *
                                           verschiebung(anhaengerOese * -1.0f))
                                        : Mat4{};
    std::size_t anhPos = 0;
    for (std::size_t qi = 0; qi < modell.quader.size(); ++qi) {
        const WaffenQuader& q = modell.quader[qi];
        if (pendelt && anhPos < anhaengerQuader.size() && anhaengerQuader[anhPos] == qi) {
            ++anhPos;
            nah.push_back(macheInstanz(waffe * anhaengerDelta * q.lage, armFarbe(q.farbe), q.art, q.form));
        } else {
            nah.push_back(macheInstanz(waffe * q.lage, armFarbe(q.farbe), q.art, q.form));
        }
    }

    // --- Messer, Granate, Platte und Klettern in der Hand (M3/M5a/M5b) ---
    // Der Arm: abgefaster Ärmel mit Manschette, taktische Uhr links, Handschuh mit Knöchelschutz.
    const Mat4 kamera0 = kameraLage(kamera);
    // Arm-Farben aus dem Charakter-Skin (darstellung/arm_farben.h; Standard-Skin = wie immer).
    const unsigned int AERMEL = armFarben().aermel, MANSCHETTE = armFarben().manschette,
                       HANDSCHUH = armFarben().handschuh, KNOECHEL = armFarben().knoechel;
    const Vec3 schulterRechts{0.20f, -0.32f, -0.08f}, schulterLinks{-0.20f, -0.32f, -0.08f};
    auto arm = [&](Vec3 schulter, Vec3 handOrt, const Mat4& handDrehung, bool links) {
        const Vec3 ellbogen = (schulter + handOrt) * 0.5f + Vec3{schulter.x > 0.0f ? 0.06f : -0.06f, -0.10f, 0.02f};
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(schulter, ellbogen, 0.066f), AERMEL, InstanzArt::Normal, Form::Fase));
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(ellbogen, handOrt, 0.060f), AERMEL, InstanzArt::Normal, Form::Fase));
        const Vec3 richt = normiert(handOrt - ellbogen);
        const Vec3 mansch = handOrt - richt * 0.030f;
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(mansch - richt * 0.020f, mansch + richt * 0.020f, 0.064f),
                                   MANSCHETTE, InstanzArt::Normal, Form::Fase));
        if (links) {
            const Vec3 uhr = handOrt - richt * 0.046f;
            nah.push_back(macheInstanz(kamera0 * quaderZwischen(uhr - richt * 0.009f, uhr + richt * 0.009f, 0.067f),
                                       0x1A1B1D, InstanzArt::Normal, Form::Fase));
        }
        const Mat4 handM = kamera0 * verschiebung(handOrt) * handDrehung;
        nah.push_back(macheInstanz(handM * skalierung({0.052f, 0.064f, 0.062f}), HANDSCHUH, InstanzArt::Normal, Form::Fase));
        nah.push_back(macheInstanz(handM * verschiebung({0.0f, 0.024f, 0.012f}) * skalierung({0.044f, 0.018f, 0.032f}),
                                   KNOECHEL, InstanzArt::Normal, Form::Fase));
    };
    if (s.klettert && s.messerAnteil <= 0.0f && s.granateInHand == 0 && s.plattenAnteil <= 0.0f && s.wurfAnteil <= 0.0f) {
        // Klettern (M5b, Schritt 9): Beide Hände greifen sichtbar vor dir an die Kante und ziehen dich hoch.
        const float u = std::clamp(s.kletterAnteil, 0.0f, 1.0f);
        auto kletterHand = [&](float seite, float verzug) {
            const float t = std::clamp((u - verzug) / (1.0f - verzug), 0.0f, 1.0f);
            const Vec3 unten{seite * 0.22f, -0.34f, 0.24f};
            const Vec3 griff{seite * 0.18f, 0.06f, 0.50f};
            const Vec3 zug{seite * 0.19f, -0.22f, 0.34f};
            const Vec3 weg{seite * 0.22f, -0.44f, 0.22f};
            Vec3 p;
            if (t < 0.28f) p = mische(unten, griff, sanft(t / 0.28f));
            else if (t < 0.80f) p = mische(griff, zug, sanft((t - 0.28f) / 0.52f));
            else p = mische(zug, weg, sanft((t - 0.80f) / 0.20f));
            const Mat4 dreh = drehungX(0.35f - 0.65f * sanft((t - 0.28f) / 0.52f)) * drehungZ(seite * -0.18f);
            arm(seite > 0.0f ? schulterRechts : schulterLinks, p, dreh, seite < 0.0f);
        };
        kletterHand(-1.0f, 0.0f);  // linke Hand greift zuerst an die Kante
        kletterHand(+1.0f, 0.08f); // rechte Hand folgt kurz darauf
    }
    if (s.messerAnteil > 0.0f) {
        // Schnell-Messer (Taste F): kraftvoller Stich von rechts unten zur Mitte mit dem detaillierten Kampfmesser.
        const float t = s.messerAnteil;
        const float hin = sanft((t - 0.05f) / 0.25f) * (1.0f - sanft((t - 0.6f) / 0.4f));
        const float ausholen = sanft(t / 0.06f) * (1.0f - sanft((t - 0.06f) / 0.10f));
        Vec3 p = mische(Vec3{0.22f, -0.20f, 0.30f}, Vec3{0.03f, -0.06f, 0.58f}, hin) + Vec3{0.02f, -0.02f, -0.06f} * ausholen;
        p.y -= 0.30f * (1.0f - sanft(t / 0.06f)) + 0.30f * sanft((t - 0.82f) / 0.18f); // kommt von unten, geht nach unten
        const Mat4 drehung = drehungY(-0.9f + 0.8f * hin) * drehungX(-0.25f);
        const Mat4 hand = kamera0 * verschiebung(p) * drehung;
        fuegeKampfmesserHinzu(nah, hand);
        arm(schulterRechts, p + Vec3{0.0f, -0.01f, -0.03f}, drehung, false);
    }
    if (s.granateInHand != 0) {
        // Ausholen: Die Hand mit der Granate geht nach hinten oben; die linke Hand zieht den Splint.
        const float k = s.granateKochen;
        const float zittern = 0.004f * std::sin(40.0f * k);
        const float hoch = sanft(k / 0.25f);
        const Vec3 p = mische(Vec3{0.17f, -0.30f, 0.36f}, Vec3{0.165f + zittern, -0.085f, 0.31f}, hoch);
        const Mat4 drehung = drehungX(-0.3f - 0.5f * hoch);
        const Mat4 gm = kamera0 * verschiebung(p + Vec3{0.0f, 0.045f, 0.012f}) * drehung;
        const Form gForm = (s.granateInHand == GRANATE_RAUCH || s.granateInHand == GRANATE_BLEND) ? Form::Zylinder : Form::Fase;
        const float gHoehe = s.granateInHand == GRANATE_RAUCH ? 0.115f : (s.granateInHand == GRANATE_BLEND ? 0.100f : 0.082f);
        nah.push_back(macheInstanz(gm * skalierung({0.062f, gHoehe, 0.062f}), farbeGranate(s.granateInHand), InstanzArt::Normal, gForm));
        nah.push_back(macheInstanz(gm * verschiebung({0.0f, 0.5f * gHoehe + 0.012f, 0.0f}) * skalierung({0.026f, 0.024f, 0.026f}),
                                   0x8C9298, InstanzArt::Normal, Form::Zylinder)); // Zünderkopf
        nah.push_back(macheInstanz(gm * verschiebung({0.034f, 0.010f, 0.0f}) * drehungZ(-0.12f) * skalierung({0.008f, 0.068f, 0.018f}),
                                   0x5A6066, InstanzArt::Normal, Form::Fase)); // Bügel
        arm(schulterRechts, p, drehung, false);
        if (k < 0.40f) {
            const Vec3 links = mische(p + Vec3{-0.06f, 0.03f, 0.03f}, Vec3{-0.18f, -0.24f, 0.30f}, sanft((k - 0.10f) / 0.25f));
            nah.push_back(macheInstanz(kamera0 * verschiebung(links + Vec3{0.025f, 0.035f, 0.0f}) * drehungX(0.5f * PI) *
                                           skalierung({0.026f, 0.005f, 0.026f}),
                                       0xC0C4C8, InstanzArt::Normal, Form::Zylinder)); // Splint-Ring
            arm(schulterLinks, links, Mat4{}, true);
        }
    }
    if (s.plattenAnteil > 0.0f) {
        // Beide Hände holen die abgefasten ballistische Platte von unten und schieben sie in die Weste.
        const float u = s.plattenAnteil;
        Vec3 p;
        const Vec3 oben{0.0f, -0.17f, 0.40f}, drin{0.0f, -0.31f, 0.18f};
        if (u < 0.30f) p = mische(Vec3{0.06f, -0.42f, 0.34f}, oben, sanft(u / 0.30f));
        else if (u < 0.85f) p = mische(oben, drin, sanft((u - 0.30f) / 0.55f));
        else p = mische(drin, Vec3{0.0f, -0.50f, 0.12f}, sanft((u - 0.85f) / 0.15f));
        const Mat4 neigung = drehungX(0.5f + 0.4f * sanft((u - 0.30f) / 0.55f));
        const Mat4 platte = verschiebung(p) * neigung;
        nah.push_back(macheInstanz(kamera0 * platte * skalierung({0.25f, 0.30f, 0.026f}), 0x2B333E, InstanzArt::Normal, Form::Fase));
        nah.push_back(macheInstanz(kamera0 * platte * verschiebung({0.0f, 0.0f, 0.015f}) * skalierung({0.19f, 0.22f, 0.008f}),
                                   0x3A4554, InstanzArt::Normal, Form::Fase)); // Keramik-Front
        nah.push_back(macheInstanz(kamera0 * platte * verschiebung({0.0f, 0.12f, 0.014f}) * skalierung({0.14f, 0.024f, 0.010f}),
                                   0x4B8BB8, InstanzArt::Normal, Form::Fase)); // blauer Griffstreifen
        if (u < 0.90f) {
            arm(schulterRechts, transformierePunkt(platte, {0.14f, 0.05f, -0.015f}), neigung * drehungZ(0.3f), false);
            arm(schulterLinks, transformierePunkt(platte, {-0.14f, 0.05f, -0.015f}), neigung * drehungZ(-0.3f), true);
        }
    }
    if (s.wurfAnteil > 0.0f) {
        // Wurf: Der Arm schwingt von hinten oben nach vorn und geht dann nach unten aus dem Bild.
        const float t = 1.0f - s.wurfAnteil; // 0 direkt nach dem Loslassen
        const Vec3 hinten{0.165f, -0.085f, 0.31f}, vorn{0.10f, 0.06f, 0.62f}, unten{0.22f, -0.45f, 0.36f};
        const Vec3 p = t < 0.22f ? mische(hinten, vorn, sanft(t / 0.22f)) : mische(vorn, unten, sanft((t - 0.22f) / 0.78f));
        arm(schulterRechts, p, drehungX(0.4f * sanft(t / 0.22f)), false);
    }

    // Laser: sitzt an der Seitenschiene und folgt natürlich der echten Waffen-Ausrichtung (Laufachse) —
    // beim Laufen, Sprinten, Nachladen, Hüftfeuer und Rückstoß bewegt sich der Punkt mit der Waffe mit!
    bool mitLaser = false;
    if (w.laserAn && modell.hatSeitenschiene) {
        const Mat4 handMat = hand.lage();
        *laserQuelle = transformierePunkt(handMat, modell.seitenschiene);
        if (laserRichtung) *laserRichtung = normiert(transformiereRichtung(handMat, {0.0f, 0.0f, 1.0f}));
        mitLaser = true;
    }

    // Mündungsfeuer: leuchtende Zacken, bei jedem Schuss anders (M5a: drei bis fünf Zacken verschiedener
    // Länge, mal eine Flammenzunge nach vorn). Die Form hängt nur von der Schussnummer ab, deshalb sieht sie
    // beim Abspielen gleich aus. Mit Schalldämpfer gibt es keines, mit Mündungsfeuerdämpfer nur ein kleines.
    const float feuer = w.muendungsfeuer * std::clamp(w.muendungsfeuerStaerke, 0.0f, 1.5f);
    if (feuer > 0.01f && klasse == WaffenKlasse::Flammenwerfer) {
        // M2 Flammenwerfer: lodernder konischer Flammenstrahl direkt aus der Zünddüse (ohne störenden Gewehr-Stern).
        const float f = std::clamp(feuer * (1.0f - 0.35f * ziel), 0.15f, 1.0f);
        const float flack = 0.85f + 0.25f * haschZahl(static_cast<std::uint32_t>(w.schussNummer) * 19u + 3u);
        const Vec3 muendung = modell.muendung + Vec3{0.0f, 0.0f, 0.02f};
        nah.push_back(macheInstanz(waffe * verschiebung(muendung + Vec3{0.0f, 0.0f, 0.22f * f}) * drehungX(0.5f * PI) *
                                       skalierung({0.13f * f * flack, 0.44f * f * flack, 0.13f * f * flack}),
                                   0xFF6E14, InstanzArt::Leuchtend, Form::Kegel));
        nah.push_back(macheInstanz(waffe * verschiebung(muendung + Vec3{0.0f, 0.0f, 0.12f * f}) * drehungX(0.5f * PI) *
                                       skalierung({0.072f * f * flack, 0.24f * f * flack, 0.072f * f * flack}),
                                   0xFFDE70, InstanzArt::Leuchtend, Form::Kegel));
        nah.push_back(macheInstanz(waffe * verschiebung(muendung + Vec3{0.0f, 0.0f, 0.04f}) *
                                       skalierung({0.050f * f, 0.050f * f, 0.09f * f}),
                                   0xFFF6C8, InstanzArt::Leuchtend, Form::Fase));
    } else if (feuer > 0.01f) {
        const float f = feuer * (1.0f - 0.45f * ziel);
        const std::uint32_t schuss = static_cast<std::uint32_t>(w.schussNummer);
        const float dreh = 1.3f * static_cast<float>(w.schussNummer);
        const Vec3 muendung = modell.muendung + Vec3{0.0f, 0.0f, 0.02f};
        const int zacken = 3 + static_cast<int>(haschZahl(schuss * 7u + 1u) * 2.999f);
        for (int k = 0; k < zacken; ++k) {
            const float laenge = 0.70f + 0.65f * haschZahl(schuss * 13u + static_cast<std::uint32_t>(k));
            const Mat4 lage = waffe * verschiebung(muendung + Vec3{0.0f, 0.0f, 0.03f * f}) *
                              drehungZ(dreh + static_cast<float>(k) * PI / static_cast<float>(zacken)) *
                              skalierung({0.19f * f * laenge, 0.022f * f, 0.15f * f});
            nah.push_back(macheInstanz(lage, k % 2 ? 0xFFC060 : 0xFFD27A, InstanzArt::Leuchtend));
        }
        const float zunge = haschZahl(schuss * 31u + 5u);
        if (zunge > 0.35f) {
            const float l = 0.10f + 0.16f * zunge;
            nah.push_back(macheInstanz(waffe * verschiebung(muendung + Vec3{0.0f, 0.0f, 0.5f * l * f}) *
                                           drehungZ(dreh) * skalierung({0.040f * f, 0.040f * f, l * f}),
                                       0xFFE6A8, InstanzArt::Leuchtend));
        }
        nah.push_back(macheInstanz(waffe * verschiebung(muendung) * skalierung({0.055f * f, 0.055f * f, 0.11f * f}),
                                   0xFFFFFF, InstanzArt::Leuchtend));
    }
    return mitLaser;
}

// Kompaktes Hand-Zielgerät (SOFLAM) für den Mörserschlag mit grünem Laser-Emitter & Status-LED.
void baueMoerserZielgeraet(const SpielZustand& z, const KameraDaten& kamera, double spielzeit, bool dachBlockiert,
                           bool zielGueltig, std::vector<Instanz>& nah, Vec3* laserQuelle, Vec3* laserRichtung) {
    const AnsichtZustand& a = z.ansicht;
    const Mat4 kamera0 = kameraLage(kamera);

    // Arm-Farben aus dem Charakter-Skin (darstellung/arm_farben.h; Standard-Skin = wie immer).
    const unsigned int AERMEL = armFarben().aermel, MANSCHETTE = armFarben().manschette,
                       HANDSCHUH = armFarben().handschuh, KNOECHEL = armFarben().knoechel;
    const Vec3 schulterRechts{0.20f, -0.32f, -0.08f};
    auto arm = [&](Vec3 schulter, Vec3 handOrt, const Mat4& handDrehung) {
        const Vec3 ellbogen = (schulter + handOrt) * 0.5f + Vec3{0.06f, -0.10f, 0.02f};
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(schulter, ellbogen, 0.066f), AERMEL, InstanzArt::Normal, Form::Fase));
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(ellbogen, handOrt, 0.060f), AERMEL, InstanzArt::Normal, Form::Fase));
        const Vec3 richt = normiert(handOrt - ellbogen);
        const Vec3 mansch = handOrt - richt * 0.030f;
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(mansch - richt * 0.020f, mansch + richt * 0.020f, 0.064f),
                                   MANSCHETTE, InstanzArt::Normal, Form::Fase));
        const Mat4 handM = kamera0 * verschiebung(handOrt) * handDrehung;
        nah.push_back(macheInstanz(handM * skalierung({0.052f, 0.064f, 0.062f}), HANDSCHUH, InstanzArt::Normal, Form::Fase));
        nah.push_back(macheInstanz(handM * verschiebung({0.0f, 0.024f, 0.012f}) * skalierung({0.044f, 0.018f, 0.032f}),
                                   KNOECHEL, InstanzArt::Normal, Form::Fase));
    };

    Vec3 p{0.155f, -0.140f, 0.345f};
    p.x += 0.010f * std::sin(a.wippPhase) * a.wippStaerke + 0.18f * a.schwankGier;
    p.y += (0.008f * std::cos(2.0f * a.wippPhase) - 0.003f) * a.wippStaerke - 0.028f * a.landung;
    const float gier = -0.09f + 1.15f * a.schwankGier;
    const float nick = 0.02f + 1.05f * a.schwankNeigung;
    const float roll = 0.05f;
    const Mat4 devLokal = verschiebung(p) * drehungY(gier) * drehungX(nick) * drehungZ(roll);
    const Mat4 devWelt = kamera0 * devLokal;

    // 1) Hauptgehäuse + gummierte Seitenschalen + Handgriff (bündig überlappend)
    nah.push_back(macheInstanz(devWelt * skalierung({0.068f, 0.056f, 0.135f}), 0x252B31, InstanzArt::Normal, Form::Fase));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, -0.002f, -0.006f}) * skalierung({0.074f, 0.036f, 0.088f}),
                               0x181B1F, InstanzArt::Normal, Form::Fase));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, -0.050f, -0.015f}) * drehungX(0.22f) *
                                   skalierung({0.034f, 0.072f, 0.042f}),
                               0x1B1F23, InstanzArt::Normal, Form::Fase));

    // 2) Vorderer Optik- & Laser-Tubus + Schutzblende + leuchtende Front-Linse
    const Mat4 rohrAchse = drehungX(0.5f * PI);
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, 0.078f}) * rohrAchse *
                                   skalierung({0.042f, 0.048f, 0.042f}),
                               0x1C2024, InstanzArt::Normal, Form::Zylinder));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, 0.098f}) * rohrAchse *
                                   skalierung({0.048f, 0.014f, 0.048f}),
                               0x2E353D, InstanzArt::Normal, Form::Zylinder));
    const unsigned int linseFarbe = dachBlockiert ? 0xFFA820 : (zielGueltig ? 0x36FF74 : 0x24A84E);
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, 0.104f}) * rohrAchse *
                                   skalierung({0.028f, 0.006f, 0.028f}),
                               linseFarbe, InstanzArt::Leuchtend, Form::Zylinder));

    // 3) Oberer Sucher + Rück-Display + Status-LED-Leiste
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.034f, -0.005f}) * skalierung({0.042f, 0.020f, 0.086f}),
                               0x2C333B, InstanzArt::Normal, Form::Fase));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, -0.066f}) * skalierung({0.052f, 0.036f, 0.010f}),
                               0x14171A, InstanzArt::Normal, Form::Fase));
    const float ledPuls = dachBlockiert ? (0.55f + 0.45f * std::sin(static_cast<float>(spielzeit) * 10.0f)) : 1.0f;
    const unsigned int ledBasis = dachBlockiert ? 0xFFA01E : (zielGueltig ? 0x28FF6E : 0xFF3E30);
    const unsigned int ledFarbe =
        (static_cast<unsigned int>(std::lround(((ledBasis >> 16) & 0xFFu) * ledPuls)) << 16) |
        (static_cast<unsigned int>(std::lround(((ledBasis >> 8) & 0xFFu) * ledPuls)) << 8) |
        static_cast<unsigned int>(std::lround((ledBasis & 0xFFu) * ledPuls));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.006f, -0.071f}) * skalierung({0.036f, 0.012f, 0.004f}),
                               ledFarbe, InstanzArt::Leuchtend, Form::Quader));

    // 4) Rechter Arm am Griff
    const Vec3 griffHand = transformierePunkt(devLokal, {0.010f, -0.052f, -0.018f});
    arm(schulterRechts, griffHand, drehungY(gier) * drehungX(nick));

    if (laserQuelle) *laserQuelle = transformierePunkt(devLokal, {0.0f, 0.004f, 0.107f});
    if (laserRichtung) *laserRichtung = normiert(transformiereRichtung(devLokal, {0.0f, 0.0f, 1.0f}));
}

// Ausgerüstetes taktisches Kampfmesser in der 1.-Person-Ansicht (Taste 4):
// Idle-Haltung, Laufwippen, Sprint-Haltung, Ziehen, Slash-L (1), Slash-R (2), schwerer Stich (3),
// Schnell-Messer (0) und taktische Flip-/Spin-Inspektion (Taste I).
void baueMesserAnsicht(const SpielZustand& z, const KameraDaten& kamera, std::vector<Instanz>& nah,
                       bool istZuschauer, float zuschauerPhase, float zuschauerSprint) {
    const SpielerZustand& s = z.spieler;
    const AnsichtZustand& a = z.ansicht;
    const Mat4 kamera0 = kameraLage(kamera);

    // Arm-Farben aus dem Charakter-Skin (darstellung/arm_farben.h; Standard-Skin = wie immer).
    const unsigned int AERMEL = armFarben().aermel, MANSCHETTE = armFarben().manschette,
                       HANDSCHUH = armFarben().handschuh, KNOECHEL = armFarben().knoechel;
    const Vec3 schulterRechts{0.20f, -0.32f, -0.08f}, schulterLinks{-0.20f, -0.32f, -0.08f};
    auto arm = [&](Vec3 schulter, Vec3 handOrt, const Mat4& handDrehung, bool links) {
        const Vec3 ellbogen = (schulter + handOrt) * 0.5f + Vec3{schulter.x > 0.0f ? 0.06f : -0.06f, -0.10f, 0.02f};
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(schulter, ellbogen, 0.066f), AERMEL, InstanzArt::Normal, Form::Fase));
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(ellbogen, handOrt, 0.060f), AERMEL, InstanzArt::Normal, Form::Fase));
        const Vec3 richt = normiert(handOrt - ellbogen);
        const Vec3 mansch = handOrt - richt * 0.030f;
        nah.push_back(macheInstanz(kamera0 * quaderZwischen(mansch - richt * 0.020f, mansch + richt * 0.020f, 0.064f),
                                   MANSCHETTE, InstanzArt::Normal, Form::Fase));
        if (links) {
            const Vec3 uhr = handOrt - richt * 0.046f;
            nah.push_back(macheInstanz(kamera0 * quaderZwischen(uhr - richt * 0.009f, uhr + richt * 0.009f, 0.067f),
                                       0x1A1B1D, InstanzArt::Normal, Form::Fase));
        }
        const Mat4 handM = kamera0 * verschiebung(handOrt) * handDrehung;
        nah.push_back(macheInstanz(handM * skalierung({0.052f, 0.064f, 0.062f}), HANDSCHUH, InstanzArt::Normal, Form::Fase));
        nah.push_back(macheInstanz(handM * verschiebung({0.0f, 0.024f, 0.012f}) * skalierung({0.044f, 0.018f, 0.032f}),
                                   KNOECHEL, InstanzArt::Normal, Form::Fase));
    };

    const float sprint = sanft(istZuschauer ? zuschauerSprint : s.sprintAnteil);
    const float wippPhase = istZuschauer ? zuschauerPhase : a.wippPhase;
    const float wippStaerke = istZuschauer ? (zuschauerSprint > 0.1f ? 1.0f : 0.45f) : a.wippStaerke;

    // Taktische Grundhaltung rechts unten, Klinge leicht einwärts und aufwärts einsatzbereit.
    Vec3 p{0.175f, -0.155f, 0.355f};
    float gier = -0.42f;
    float nick = -0.30f;
    float roll = 0.28f;

    // Rhythmisches Lauf-Wippen (Achter-Bewegung) & leichtes Nachziehen beim Umsehen.
    p.x += 0.014f * std::sin(wippPhase) * wippStaerke;
    p.y += (0.010f * std::cos(2.0f * wippPhase) - 0.004f) * wippStaerke;
    if (!istZuschauer) {
        gier += 1.35f * a.schwankGier;
        nick += 1.25f * a.schwankNeigung;
        p.x += 0.22f * a.schwankGier;
        p.y -= 0.032f * a.landung;
    }

    // Sprint-Haltung: Messer sportlich nach unten/innen gekippt mit dynamischem Armschwung.
    if (sprint > 0.001f) {
        const float schwung = std::sin(wippPhase) * sprint;
        p = p + Vec3{-0.040f + 0.024f * schwung, -0.055f + 0.014f * std::cos(2.0f * wippPhase), -0.035f} * sprint;
        gier += (-0.52f + 0.16f * schwung) * sprint;
        nick += 0.38f * sprint;
        roll += 0.46f * sprint;
    }

    // Ziehen (Wechsel-Animation mit kurzem taktischem Hochklappen).
    const float wechsel = istZuschauer ? 0.0f : sanft(s.wechselAnteil);
    if (wechsel > 0.001f) {
        p.y -= 0.36f * wechsel;
        p.z -= 0.10f * wechsel;
        nick += 0.95f * wechsel;
        roll -= 1.35f * wechsel;
    }

    // Taktische Flip-/Spin-Inspektion (Taste I): hochziehen, 360°-Drehung um den Griff, Klinge im Licht kippen.
    if (!istZuschauer && (s.inspektion > 0.0f || s.inspektionZurueck > 0.0f)) {
        const bool zurueck = s.inspektion <= 0.0f;
        const float u = zurueck ? s.inspektionAbbruch : s.inspektion;
        float rein = sanft(u / 0.32f) * (1.0f - sanft((u - (INSPEKTION_DAUER - 0.48f)) / 0.48f));
        if (zurueck) {
            const float rest = std::clamp(s.inspektionZurueck / INSPEKTION_ZURUECK, 0.0f, 1.0f);
            rein *= rest * rest;
        }
        const float spinPhase = sanft((u - 0.45f) / 0.85f);
        const float zeigSeite = sanft((u - 1.35f) / 0.45f) * (1.0f - sanft((u - 2.30f) / 0.40f));
        const Vec3 zeigOrt{0.035f, -0.055f + 0.035f * std::sin(spinPhase * PI), 0.34f};
        p = mische(p, zeigOrt, rein);
        gier = mische(gier, -0.78f + 0.45f * zeigSeite, rein);
        nick = mische(nick, -0.18f + 2.0f * PI * spinPhase + 0.25f * zeigSeite, rein);
        roll = mische(roll, 0.35f - 1.15f * zeigSeite, rein);
    }

    // Angriffs-Animationen (0 = Schnellstich, 1 = Slash-L, 2 = Slash-R, 3 = Schwerer Vorwärts-Stich).
    float linksAbwehr = 1.0f;
    if (!istZuschauer && s.messerAnteil > 0.0f) {
        const float t = std::clamp(s.messerAnteil, 0.0f, 1.0f);
        const std::uint8_t art = s.messerStichArt;
        if (art == 1) {
            // Slash-L: knackiger Diagonalschnitt von rechts oben nach links unten.
            const float auf = sanft(t / 0.16f);
            const float zug = sanft((t - 0.14f) / 0.26f);
            const float zurueck = sanft((t - 0.52f) / 0.48f);
            const float aktiv = auf * (1.0f - zurueck);
            const Vec3 startP{0.28f, -0.03f, 0.32f};
            const Vec3 endeP{-0.22f, -0.22f, 0.46f};
            p = mische(p, mische(startP, endeP, zug), aktiv);
            gier = mische(gier, mische(0.45f, -1.45f, zug), aktiv);
            nick = mische(nick, mische(-0.55f, 0.38f, zug), aktiv);
            roll = mische(roll, mische(0.95f, -0.85f, zug), aktiv);
            linksAbwehr = 1.0f - 0.7f * aktiv;
        } else if (art == 2) {
            // Slash-R: schneller Rückhand-Schnitt von links unten nach rechts oben.
            const float auf = sanft(t / 0.16f);
            const float zug = sanft((t - 0.14f) / 0.26f);
            const float zurueck = sanft((t - 0.52f) / 0.48f);
            const float aktiv = auf * (1.0f - zurueck);
            const Vec3 startP{-0.18f, -0.22f, 0.32f};
            const Vec3 endeP{0.30f, -0.02f, 0.46f};
            p = mische(p, mische(startP, endeP, zug), aktiv);
            gier = mische(gier, mische(-1.35f, 0.65f, zug), aktiv);
            nick = mische(nick, mische(0.30f, -0.52f, zug), aktiv);
            roll = mische(roll, mische(-1.05f, 0.85f, zug), aktiv);
            linksAbwehr = 1.0f - 0.7f * aktiv;
        } else if (art == 3) {
            // Schwerer Stich (RMB): tiefes Ausholen + wuchtiger Vorwärts-Stoß in die Mitte mit leichtem Dreh.
            const float ausholen = sanft(t / 0.18f) * (1.0f - sanft((t - 0.18f) / 0.14f));
            const float stoss = sanft((t - 0.16f) / 0.20f) * (1.0f - sanft((t - 0.52f) / 0.48f));
            p = mische(p, Vec3{0.02f, -0.07f, 0.64f}, stoss) + Vec3{0.06f, -0.04f, -0.14f} * ausholen;
            gier = mische(gier, -0.05f, stoss) + 0.18f * ausholen;
            nick = mische(nick, -0.05f, stoss) + 0.22f * ausholen;
            roll = mische(roll, -1.15f, stoss);
            linksAbwehr = 1.0f - 0.5f * stoss;
        } else {
            // Schnell-Messer (art == 0)
            const float hin = sanft((t - 0.05f) / 0.25f) * (1.0f - sanft((t - 0.6f) / 0.4f));
            const float ausholen = sanft(t / 0.06f) * (1.0f - sanft((t - 0.06f) / 0.10f));
            p = mische(p, Vec3{0.03f, -0.06f, 0.58f}, hin) + Vec3{0.02f, -0.02f, -0.06f} * ausholen;
            gier = mische(gier, -0.10f, hin);
            nick = mische(nick, -0.22f, hin);
        }
    }

    // Wegtauchen, wenn Granate, Platte, Stim oder Klettern gerade aktiv sind.
    if (!istZuschauer) {
        const float stim = s.stimAnteil > 0.01f ? std::sin(std::clamp(1.0f - s.stimAnteil, 0.0f, 1.0f) * PI) : 0.0f;
        const float klettern = s.klettert
                                   ? sanft(s.kletterAnteil / 0.18f) * (1.0f - sanft((s.kletterAnteil - 0.82f) / 0.18f))
                                   : 0.0f;
        const float weg = std::max(
            {stim, klettern, s.granateInHand != 0 ? 1.0f : 0.0f, s.plattenAnteil > 0.0f ? 1.0f : 0.0f, s.wurfAnteil});
        if (weg > 0.001f) {
            p.y -= 0.48f * weg;
            p.z -= 0.14f * weg;
            nick += 0.95f * weg;
            linksAbwehr *= (1.0f - weg);
        }
        if (s.rutscht) {
            roll += 0.24f;
            p.x -= 0.025f;
        }
    }

    const Mat4 handDreh = drehungY(gier) * drehungX(nick) * drehungZ(roll);
    const Mat4 messerBasis = kamera0 * verschiebung(p) * handDreh;
    fuegeKampfmesserHinzu(nah, messerBasis);
    arm(schulterRechts, p + Vec3{0.0f, -0.012f, -0.028f}, handDreh, false);

    // Linke Führungs-/Deckungshand leicht im unteren linken Blickfeld (beim Sprint etwas höher).
    if (linksAbwehr > 0.05f) {
        const Vec3 linksP = mische(Vec3{-0.22f, -0.26f, 0.28f}, Vec3{-0.16f, -0.20f, 0.34f}, sprint) +
                            Vec3{-0.010f * std::sin(wippPhase) * wippStaerke,
                                 0.008f * std::cos(2.0f * wippPhase) * wippStaerke - 0.30f * (1.0f - linksAbwehr), 0.0f};
        arm(schulterLinks, linksP, drehungY(0.32f) * drehungX(-0.20f) * drehungZ(-0.25f), true);
    }

    // Klettern, Granate, Platte und Wurf funktionieren auch mit ausgerüstetem Messer nahtlos!
    if (!istZuschauer) {
        if (s.klettert && s.granateInHand == 0 && s.plattenAnteil <= 0.0f && s.wurfAnteil <= 0.0f) {
            const float u = std::clamp(s.kletterAnteil, 0.0f, 1.0f);
            auto kletterHand = [&](float seite, float verzug) {
                const float tk = std::clamp((u - verzug) / (1.0f - verzug), 0.0f, 1.0f);
                const Vec3 unten{seite * 0.22f, -0.34f, 0.24f};
                const Vec3 griff{seite * 0.18f, 0.06f, 0.50f};
                const Vec3 zug{seite * 0.19f, -0.22f, 0.34f};
                const Vec3 wegP{seite * 0.22f, -0.44f, 0.22f};
                Vec3 kp;
                if (tk < 0.28f) kp = mische(unten, griff, sanft(tk / 0.28f));
                else if (tk < 0.80f) kp = mische(griff, zug, sanft((tk - 0.28f) / 0.52f));
                else kp = mische(zug, wegP, sanft((tk - 0.80f) / 0.20f));
                const Mat4 dreh = drehungX(0.35f - 0.65f * sanft((tk - 0.28f) / 0.52f)) * drehungZ(seite * -0.18f);
                arm(seite > 0.0f ? schulterRechts : schulterLinks, kp, dreh, seite < 0.0f);
            };
            kletterHand(-1.0f, 0.0f);
            kletterHand(+1.0f, 0.08f);
        }
        if (s.granateInHand != 0) {
            const float k = s.granateKochen;
            const float zittern = 0.004f * std::sin(40.0f * k);
            const float hoch = sanft(k / 0.25f);
            const Vec3 gp = mische(Vec3{0.17f, -0.30f, 0.36f}, Vec3{0.165f + zittern, -0.085f, 0.31f}, hoch);
            const Mat4 drehung = drehungX(-0.3f - 0.5f * hoch);
            const Mat4 gm = kamera0 * verschiebung(gp + Vec3{0.0f, 0.045f, 0.012f}) * drehung;
            const Form gForm = (s.granateInHand == GRANATE_RAUCH || s.granateInHand == GRANATE_BLEND) ? Form::Zylinder : Form::Fase;
            const float gHoehe = s.granateInHand == GRANATE_RAUCH ? 0.115f : (s.granateInHand == GRANATE_BLEND ? 0.100f : 0.082f);
            nah.push_back(macheInstanz(gm * skalierung({0.062f, gHoehe, 0.062f}), farbeGranate(s.granateInHand), InstanzArt::Normal, gForm));
            nah.push_back(macheInstanz(gm * verschiebung({0.0f, 0.5f * gHoehe + 0.012f, 0.0f}) * skalierung({0.026f, 0.024f, 0.026f}),
                                       0x8C9298, InstanzArt::Normal, Form::Zylinder));
            arm(schulterRechts, gp, drehung, false);
        }
        if (s.plattenAnteil > 0.0f) {
            const float u = s.plattenAnteil;
            Vec3 pp;
            const Vec3 oben{0.0f, -0.17f, 0.40f}, drin{0.0f, -0.31f, 0.18f};
            if (u < 0.30f) pp = mische(Vec3{0.06f, -0.42f, 0.34f}, oben, sanft(u / 0.30f));
            else if (u < 0.85f) pp = mische(oben, drin, sanft((u - 0.30f) / 0.55f));
            else pp = mische(drin, Vec3{0.0f, -0.50f, 0.12f}, sanft((u - 0.85f) / 0.15f));
            const Mat4 neigung = drehungX(0.5f + 0.4f * sanft((u - 0.30f) / 0.55f));
            const Mat4 platte = verschiebung(pp) * neigung;
            nah.push_back(macheInstanz(kamera0 * platte * skalierung({0.25f, 0.30f, 0.026f}), 0x2B333E, InstanzArt::Normal, Form::Fase));
            nah.push_back(macheInstanz(kamera0 * platte * verschiebung({0.0f, 0.0f, 0.015f}) * skalierung({0.19f, 0.22f, 0.008f}),
                                       0x3A4554, InstanzArt::Normal, Form::Fase));
            nah.push_back(macheInstanz(kamera0 * platte * verschiebung({0.0f, 0.12f, 0.014f}) * skalierung({0.14f, 0.024f, 0.010f}),
                                       0x4B8BB8, InstanzArt::Normal, Form::Fase));
            if (u < 0.90f) {
                arm(schulterRechts, transformierePunkt(platte, {0.14f, 0.05f, -0.015f}), neigung * drehungZ(0.3f), false);
                arm(schulterLinks, transformierePunkt(platte, {-0.14f, 0.05f, -0.015f}), neigung * drehungZ(-0.3f), true);
            }
        }
        if (s.wurfAnteil > 0.0f) {
            const float tw = 1.0f - s.wurfAnteil;
            const Vec3 hinten{0.165f, -0.085f, 0.31f}, vorn{0.10f, 0.06f, 0.62f}, unten{0.22f, -0.45f, 0.36f};
            const Vec3 wp = tw < 0.22f ? mische(hinten, vorn, sanft(tw / 0.22f)) : mische(vorn, unten, sanft((tw - 0.22f) / 0.78f));
            arm(schulterRechts, wp, drehungX(0.4f * sanft(tw / 0.22f)), false);
        }
    }
}

bool punktAnDerWaffe(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                     WaffenStelle stelle, Auswurf* auswurf) {
    const bool magazin = stelle == WaffenStelle::Magazin;
    if (!welt.waffe() || !welt.werte() || !welt.bau() || z.spieler.tot || z.spieler.messerAusgeruestet) return false;
    const WaffenKlasse klasse = welt.waffe()->klasse;
    const bool patronen = welt.waffe()->einzelnNachladen;

    // Eigenes Modell (ohne Hände und Bewegung): Das Auswurffenster liegt immer an derselben Stelle,
    // und das Modell der Waffe in der Hand wird so nicht ständig neu gebaut.
    static WaffenModell modell;
    static Bau gemerkterBau;
    static WaffenKlasse gemerkteKlasse = WaffenKlasse::Sturmgewehr;
    static std::uint64_t gemerkteWerte = 0;
    static bool gemerkt = false;
    const std::uint64_t werteSumme = welt.werte()->pruefsumme;
    if (!gemerkt || klasse != gemerkteKlasse || werteSumme != gemerkteWerte || !(*welt.bau() == gemerkterBau)) {
        WaffenHaltung haltung;
        haltung.haende = false;
        baueWaffenModell(teileVon(*welt.werte(), *welt.bau(), klasse), haltung, modell, klasse);
        gemerkt = true;
        gemerkterBau = *welt.bau();
        gemerkteKlasse = klasse;
        gemerkteWerte = werteSumme;
    }

    const KameraDaten k = spielKameraIntern(welt, z, einstellungen, seitenverhaeltnis, BlickLive{});
    const bool pistole = istPistole(klasse);
    const bool rpg = klasse == WaffenKlasse::Rpg;
    const NachladeBild nachladen = nachladeBewegung(z.waffe, patronen, pistole, welt.waffe()->ohneKammer, rpg);
    const HandLage hand = waffenHandLage(z, pistole, nachladen.kippen, modell.visierHoehe,
                                         nachladen.schrotLaden, klasse == WaffenKlasse::Scharfschuetze, rpg);
    // Das herausgefallene Magazin (M5a): Mitte des Magazins, wenn es ganz heraus ist (wie im Modell).
    Vec3 imModell = stelle == WaffenStelle::Muendung ? modell.muendung : modell.auswurf;
    if (magazin) {
        imModell = pistole                                    ? Vec3{0.0f, -0.235f, -0.051f}
                   : klasse == WaffenKlasse::Mp               ? Vec3{0.0f, -0.315f, 0.120f}
                   : klasse == WaffenKlasse::Scharfschuetze   ? Vec3{0.0f, -0.293f, 0.095f}
                   : klasse == WaffenKlasse::Lmg              ? Vec3{0.0f, -0.320f, 0.050f}
                   : klasse == WaffenKlasse::Dmr              ? Vec3{0.0f, -0.300f, 0.060f}
                   : klasse == WaffenKlasse::SturmgewehrLeise ? Vec3{0.0f, -0.305f, 0.055f}
                   : klasse == WaffenKlasse::Aa12             ? Vec3{0.0f, -0.315f, 0.075f}
                   : klasse == WaffenKlasse::P90              ? Vec3{0.0f, -0.060f, 0.060f}
                   : klasse == WaffenKlasse::Vector           ? Vec3{0.0f, -0.315f, 0.115f}
                                                              : Vec3{0.0f, -0.308f, 0.065f};
    }
    const Vec3 lokal = transformierePunkt(hand.lage(), imModell);
    // Die Waffe hat ein eigenes, festes Sichtfeld, die Welt ein anderes (wie beim Laser): Der Punkt
    // wird so umgerechnet, dass er im Bild genau am Auswurffenster liegt.
    const float strecken = std::tan(gradZuBogen(k.sichtfeldGrad) * 0.5f) / std::tan(gradZuBogen(WAFFEN_SICHTFELD) * 0.5f);
    const Mat4 kamera = kameraLage(k);
    auswurf->ort = transformierePunkt(kamera, {lokal.x * strecken, lokal.y * strecken, lokal.z});
    auswurf->rechts = {kamera.m[0], kamera.m[1], kamera.m[2]};
    auswurf->oben = {kamera.m[4], kamera.m[5], kamera.m[6]};
    auswurf->vorn = {kamera.m[8], kamera.m[9], kamera.m[10]};
    return true;
}

} // namespace szene_intern

} // namespace milly
