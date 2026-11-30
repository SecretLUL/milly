// Effekte, Kern: Zurücksetzen, eigene Zufallsfolgen, Rauch aus dem Lauf und das Zeichnen aller Effekte.
// Die übrigen Teile: effekte_ereignisse.cpp (verarbeite), effekte_treffer.cpp, effekte_explosion.cpp,
// effekte_bosse.cpp und effekte_vex.cpp; gemeinsame Hilfen in effekte_intern.h.
#include "darstellung/effekte.h"

#include "darstellung/effekte_intern.h"
#include "darstellung/einstellungen.h"
#include "darstellung/farbe.h"
#include "darstellung/szenenbild.h"
#include "kern/ereignis.h"
#include "kern/figuren.h"
#include "kern/takt.h"
#include "kern/welt.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

using namespace effekte_intern;

namespace {

Instanz instanz(const Mat4& lage, const float farbe[3], InstanzArt art) {
    Instanz i;
    std::memcpy(i.lage, lage.m, sizeof i.lage);
    i.farbe[0] = farbe[0];
    i.farbe[1] = farbe[1];
    i.farbe[2] = farbe[2];
    i.farbe[3] = static_cast<float>(static_cast<int>(art));
    return i;
}

// Lage eines Strichs entlang einer Richtung (z = Richtung).
Mat4 entlang(Vec3 ort, Vec3 richtung, float dicke, float laenge) {
    const Vec3 z = richtung;
    Vec3 x = kreuz(Vec3{0.0f, 1.0f, 0.0f}, z);
    x = skalar(x, x) < 1.0e-4f ? Vec3{1.0f, 0.0f, 0.0f} : normiert(x);
    const Vec3 y = kreuz(z, x);
    Mat4 m;
    m.m[0] = x.x * dicke, m.m[1] = x.y * dicke, m.m[2] = x.z * dicke;
    m.m[4] = y.x * dicke, m.m[5] = y.y * dicke, m.m[6] = y.z * dicke;
    m.m[8] = z.x * laenge, m.m[9] = z.y * laenge, m.m[10] = z.z * laenge;
    m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
    return m;
}

// Ort eines weichen Teilchens nach der Zeit a (M5a, Schritt 5; wie teilchenOrt, Auftrieb statt Schwere).
Vec3 schwadenOrt(const Effekte::Schwaden& s, float a) {
    const Vec3 g{0.0f, s.auftrieb, 0.0f};
    Vec3 p;
    if (s.bremse > 1.0e-4f) {
        const float k = s.bremse;
        const float e = std::exp(-k * a);
        const Vec3 grenz = g * (1.0f / k);
        p = s.ort + grenz * a + (s.tempo - grenz) * ((1.0f - e) / k);
    } else {
        p = s.ort + s.tempo * a + g * (0.5f * a * a);
    }
    if (p.y < s.bodenY) p.y = s.bodenY;
    return p;
}

// Hülsen: Maße (x, y, Länge) und Farben der Teile.
struct HuelsenTeil {
    Vec3 groesse;
    float versatz; // entlang der Hülse
    unsigned int farbe;
};
constexpr HuelsenTeil HUELSE_GEWEHR[2] = {{{0.0095f, 0.0095f, 0.040f}, -0.004f, 0xC9A13E},
                                          {{0.0068f, 0.0068f, 0.010f}, 0.021f, 0xB8902F}};
constexpr HuelsenTeil HUELSE_PISTOLE[1] = {{{0.0098f, 0.0098f, 0.019f}, 0.0f, 0xCFA548}};
constexpr HuelsenTeil HUELSE_SCHROT[2] = {{{0.0205f, 0.0205f, 0.052f}, 0.006f, 0xA3241E},
                                          {{0.0212f, 0.0212f, 0.014f}, -0.026f, 0xC79A3A}};
// Sniper-Einschub: lange, dicke Messinghülse (.338) mit schmalem Hals.
constexpr HuelsenTeil HUELSE_SNIPER[2] = {{{0.0130f, 0.0130f, 0.056f}, -0.006f, 0xC9A13E},
                                          {{0.0088f, 0.0088f, 0.016f}, 0.029f, 0xB8902F}};

} // namespace

void Effekte::zuruecksetzen(std::uint64_t saat) {
    zustand_ = saat * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    if (zustand_ == 0) zustand_ = 1;
    klangZufall_ = (saat ^ 0xA0761D6478BD642Full) | 1ull;
    leicheAufprall_.clear();
    loecher_.clear();
    teilchen_.clear();
    huelsen_.clear();
    magazine_.clear();
    klaenge_.clear();
    letzterNachladeAnteil_ = -1.0f;
    letzteNachladeKlasse_ = -1;
    feuer_.clear();
    rauch_.clear();
    flecken_.clear();
    blutflecken_.clear();
    stoesse_.clear();
    brannte_.clear();
    nachbrennen_.clear();
    juggernauts_.clear();
    hitze_ = 0.0f;
    hitzeKlasse_ = -1;
    letzterSchuss_ = -10.0;
    laufRauchRest_ = 0.0f;
    rucke_.clear();
    lichter_.clear();
    sniperSpuren_.clear();
    xpKette_ = 0;
    xpKetteZuletzt_ = -100.0;
    plattenBruch_ = -100.0;
}

float Effekte::klangZufall01() {
    klangZufall_ ^= klangZufall_ >> 12;
    klangZufall_ ^= klangZufall_ << 25;
    klangZufall_ ^= klangZufall_ >> 27;
    return static_cast<float>((klangZufall_ * 0x2545F4914F6CDD1Dull) >> 40) / 16777216.0f;
}

float Effekte::zufall() {
    // xorshift64*: schnell, und bei gleicher Saat immer dieselbe Folge.
    zustand_ ^= zustand_ >> 12;
    zustand_ ^= zustand_ << 25;
    zustand_ ^= zustand_ >> 27;
    const std::uint64_t r = zustand_ * 0x2545F4914F6CDD1Dull;
    return static_cast<float>(r >> 40) / 16777216.0f;
}

Vec3 Effekte::zufallsRichtung() {
    const float hoch = bereich(-1.0f, 1.0f);
    const float winkel = bereich(0.0f, 2.0f * PI);
    const float flach = std::sqrt(std::max(1.0f - hoch * hoch, 0.0f));
    return {flach * std::cos(winkel), hoch, flach * std::sin(winkel)};
}

void Effekte::laufRauch(const Welt& welt, const Einstellungen& einstellungen, float seitenverhaeltnis, double beginn,
                        double ende) {
    const WaffenWerte* waffe = welt.waffe();
    const SpielZustand& sp = welt.zustand().spiel;
    if (!waffe || !hatSpielregeln(welt.szene()) || sp.spieler.tot || sp.spieler.amBodenLiegt || sp.spieler.ausgeblutet) {
        hitze_ = 0.0f;
        laufRauchRest_ = 0.0f;
        return;
    }
    const int klasse = static_cast<int>(waffe->klasse);
    if (klasse != hitzeKlasse_) {
        hitze_ = 0.0f; // andere Waffe in der Hand: deren Lauf ist kalt
        hitzeKlasse_ = klasse;
    }
    hitze_ = std::max(hitze_ - 1.8f * static_cast<float>(TAKT_DAUER), 0.0f);
    // Kein Laufrauch beim Zielen, Sprinten, Nachladen oder Ausrüstungs-Animationen (sonst schwebt Rauch im Visier).
    const bool waffeRuhig = sp.spieler.zielAnteil < 0.20f && sp.spieler.sprintAnteil < 0.25f && !sp.waffe.laedtNach &&
                            sp.spieler.wechselAnteil < 0.05f && sp.spieler.plattenAnteil < 0.05f &&
                            sp.spieler.messerAnteil < 0.05f && sp.spieler.wurfAnteil < 0.05f &&
                            sp.spieler.granateInHand == 0;
    // Erst nach etwa einem halben Magazin Dauerfeuer, und erst, wenn nicht mehr geschossen wird.
    const float ueber = hitze_ - 16.0f;
    if (!waffeRuhig || ueber <= 0.0f || ende - letzterSchuss_ < 0.22) {
        laufRauchRest_ = 0.0f;
        return;
    }
    const float menge = std::min(ueber / 16.0f, 1.0f);
    laufRauchRest_ += 0.22f * menge + 0.06f;
    while (laufRauchRest_ >= 1.0f) {
        laufRauchRest_ -= 1.0f;
        Auswurf a;
        if (!muendungsPunkt(welt, sp, einstellungen, seitenverhaeltnis, &a)) break;
        Schwaden& w = neuesFeuer(beginn + static_cast<double>(bereich(0.0f, static_cast<float>(TAKT_DAUER))));
        w.ausDemLauf = true;
        w.dauer = bereich(0.50f, 0.80f);
        w.ort = a.ort + a.vorn * 0.02f;
        w.tempo = a.oben * bereich(0.18f, 0.32f) + a.rechts * bereich(-0.04f, 0.04f) +
                  Vec3{0.0f, bereich(0.22f, 0.42f), 0.0f} + sp.spieler.bewegt * 0.45f;
        w.bremse = 1.5f;
        w.auftrieb = 0.28f;
        w.r0 = 0.005f;
        w.r1 = bereich(0.026f, 0.042f);
        w.wachsen = 1.3f;
        w.form = {1.0f, 1.5f, 1.0f};
        linearAus(0xD6D8DA, w.farbe0);
        linearAus(0xE2E4E6, w.farbe1);
        w.deckung = 0.22f * (0.4f + 0.6f * menge);
        w.rauschen = 0.85f;
        w.einblenden = 0.14f;
        w.ausblenden = 0.6f;
        w.dreh = bereich(0.0f, 6.28f);
        w.drehTempo = bereich(-0.8f, 0.8f);
    }
}

void Effekte::zeichneWeich(double zeit, std::vector<WeichesTeilchen>& weich, bool durchOptik, bool waermebild) const {
    auto zeichneListe = [&](const std::vector<Schwaden>& liste) {
        for (const Schwaden& w : liste) {
            const float a = static_cast<float>(zeit - w.start);
            if (a < 0.0f || a > w.dauer) continue;
            if (w.ausDemLauf && durchOptik) continue;
            if (waermebild && w.leuchten0 < 0.5f) continue; // durchs Wärmebild sieht man nur, was leuchtet (heiß ist)
            const float u = a / w.dauer;
            const float r = w.r0 + (w.r1 - w.r0) * (1.0f - std::pow(1.0f - u, w.wachsen));
            if (r <= 0.002f) continue;
            const float ein = sanft(u / std::max(w.einblenden, 1.0e-3f));
            const float aus = sanft((1.0f - u) / std::max(w.ausblenden, 1.0e-3f));
            const float deck = w.deckung * ein * aus;
            if (deck < 0.01f) continue;
            const float tf = std::pow(u, w.farbWechsel);
            float farbe[3];
            for (int k = 0; k < 3; ++k) farbe[k] = w.farbe0[k] + (w.farbe1[k] - w.farbe0[k]) * tf;
            const float leuchten = w.leuchten0 + (w.leuchten1 - w.leuchten0) * tf;
            // Dichte so, dass die Deckung auf dem kürzesten Weg durch die Mitte gilt.
            const float rKurz = r * std::min(std::min(w.form.x, w.form.y), w.form.z);
            const float dichte = deck / ((4.0f / 3.0f) * rKurz);
            const Vec3 p = schwadenOrt(w, a);
            const Mat4 lage = verschiebung(p) * drehungY(w.dreh + w.drehTempo * a) * skalierung(w.form * (2.0f * r));
            weich.push_back(macheWeich(lage, farbe, dichte, leuchten, w.aufhellen, w.rauschen, w.saat + 0.25f * a));
        }
    };
    if (!waermebild) zeichneListe(flecken_);
    zeichneListe(rauch_);
    zeichneListe(feuer_);
}

void Effekte::ruck(double zeit, float* rolle, float* sichtfeldFaktor) const {
    float r = 0.0f, s = 0.0f;
    for (const Ruck& ruck : rucke_) {
        const float a = static_cast<float>(zeit - ruck.start);
        if (a < 0.0f || a > ruck.dauer) continue;
        // Schnell hin (0,03 s), dann weich zurück.
        const float h = a < 0.03f ? a / 0.03f : 1.0f - sanft((a - 0.03f) / std::max(ruck.dauer - 0.03f, 0.01f));
        r += ruck.rolle * h;
        s += ruck.sichtfeld * h;
    }
    // Viele Treffer kurz nacheinander (MG) addieren sich nicht ins Unendliche.
    *rolle = std::clamp(r, -gradZuBogen(2.0f), gradZuBogen(2.0f));
    *sichtfeldFaktor = 1.0f + std::clamp(s, -0.095f, 0.04f);
}

void Effekte::lichter(double zeit, BildEffekte& ziel, Vec3 kameraOrt) const {
    struct Kandidat {
        float gewicht;
        int index;
        PunktLicht licht;
    };
    std::vector<Kandidat> aktiv;
    aktiv.reserve(lichter_.size());
    for (int i = 0; i < static_cast<int>(lichter_.size()); ++i) {
        const BlitzLicht& bl = lichter_[static_cast<std::size_t>(i)];
        const float a = static_cast<float>(zeit - bl.start);
        if (a < 0.0f || a > bl.dauer) continue;
        const float u = a / std::max(bl.dauer, 0.001f);
        // Schnell hell (0,015 s), dann weich abklingend.
        const float huell = std::min(a / 0.015f, 1.0f) * (1.0f - u) * (1.0f - u);
        if (huell < 0.02f) continue;
        PunktLicht l;
        l.ort = bl.ort;
        l.radius = bl.radius * (0.65f + 0.35f * (1.0f - u));
        for (int k = 0; k < 3; ++k) l.farbe[k] = bl.farbe[k] * bl.staerke * huell;
        const float d2 = skalar(bl.ort - kameraOrt, bl.ort - kameraOrt);
        const float gewicht = (bl.staerke * huell * bl.radius) / (1.0f + 0.015f * d2);
        aktiv.push_back({gewicht, i, l});
    }
    if (aktiv.empty()) return;
    std::sort(aktiv.begin(), aktiv.end(), [](const Kandidat& a, const Kandidat& b) {
        if (a.gewicht != b.gewicht) return a.gewicht > b.gewicht;
        return a.index < b.index;
    });
    for (const Kandidat& k : aktiv) {
        if (ziel.lichterAnzahl >= MAX_LICHTER) break;
        ziel.lichter[ziel.lichterAnzahl++] = k.licht;
    }
}

void Effekte::wackeln(double zeit, float* gier, float* neigung, float* rolle) const {
    float g = 0.0f, n = 0.0f, r = 0.0f;
    constexpr float ZWEI_PI = 6.2832f;
    for (const Stoss& st : stoesse_) {
        const float a = static_cast<float>(zeit - st.start);
        if (a < 0.0f || a > 1.2f) continue;
        // Kurzer, kräftiger Stoß, der in gut einer halben Sekunde abklingt.
        const float h = st.staerke * std::exp(-5.0f * a) * std::min(a / 0.015f, 1.0f);
        g += h * 0.022f * (0.65f * std::sin(ZWEI_PI * 11.3f * a + st.phase[0]) + 0.35f * std::sin(ZWEI_PI * 23.7f * a + st.phase[1]));
        n += h * 0.030f * (0.60f * std::sin(ZWEI_PI * 9.1f * a + st.phase[1]) + 0.40f * std::sin(ZWEI_PI * 19.3f * a + st.phase[2]));
        r += h * 0.018f * std::sin(ZWEI_PI * 7.7f * a + st.phase[2]);
    }
    *gier = g;
    *neigung = n;
    *rolle = r;
}

void Effekte::zeichne(double zeit, std::vector<Instanz>& instanzen, bool fliegendeHuelsen) const {
    // --- Einschusslöcher ---------------------------------------------------------------
    for (const Loch& l : loecher_) {
        if (zeit < l.start) continue;
        float f = 1.0f;
        if (l.weg >= 0.0) {
            f = 1.0f - static_cast<float>(zeit - l.weg) / LOCH_VERBLASSEN;
            if (f <= 0.0f) continue;
        }
        const float g = l.groesse * f;
        // Ausgebrochener Rand aus zwei verdrehten Quadraten (wirkt wie ein Stern), darauf das dunkle Loch.
        instanzen.push_back(instanz(l.basis * drehungZ(l.drehung) * verschiebung({0.0f, 0.0f, 0.0025f}) *
                                        skalierung({g, g, 0.003f}),
                                    l.ring, InstanzArt::Normal));
        instanzen.push_back(instanz(l.basis * drehungZ(l.drehung + 0.785f) * verschiebung({0.0f, 0.0f, 0.0025f}) *
                                        skalierung({0.78f * g, 0.78f * g, 0.003f}),
                                    l.ring, InstanzArt::Normal));
        instanzen.push_back(instanz(l.basis * drehungZ(l.drehung + 0.4f) * verschiebung({0.0f, 0.0f, 0.003f}) *
                                        skalierung({l.kern * g, l.kern * g, 0.004f}),
                                    l.mitte, InstanzArt::Normal));
    }

    // --- Blutflecken (M5e) ----------------------------------------------------------------
    static float blutFrisch[3], blutTrocken[3];
    static bool blutFarben = false;
    if (!blutFarben) {
        linearAus(0x8F1212, blutFrisch);
        linearAus(0x450C0C, blutTrocken);
        blutFarben = true;
    }
    for (const Blutfleck& f : blutflecken_) {
        const float a = static_cast<float>(zeit - f.start);
        if (a < 0.0f || a > BLUT_LIEGT) continue;
        // Wächst kurz an, trocknet in ein paar Sekunden dunkel und schrumpft am Ende weg.
        const float g = (0.3f + 0.7f * sanft(a / std::max(f.wachsen, 0.01f))) * (1.0f - sanft((a - (BLUT_LIEGT - 2.0f)) / 2.0f));
        if (g <= 0.01f) continue;
        const float alt = sanft(a / 9.0f);
        float farbe[3];
        for (int k = 0; k < 3; ++k) farbe[k] = blutFrisch[k] + (blutTrocken[k] - blutFrisch[k]) * alt;
        instanzen.push_back(instanz(f.basis * drehungZ(f.drehung) * verschiebung({0.0f, 0.0f, f.hoehe}) *
                                        skalierung({f.breite * g, f.laenge * g, 0.003f}),
                                    farbe, InstanzArt::Normal));
        if (f.stern) {
            instanzen.push_back(instanz(f.basis * drehungZ(f.drehung + 0.785f) * verschiebung({0.0f, 0.0f, f.hoehe + 0.0004f}) *
                                            skalierung({0.76f * f.breite * g, 0.76f * f.laenge * g, 0.003f}),
                                        farbe, InstanzArt::Normal));
        }
    }

    // --- Teilchen -------------------------------------------------------------------------
    for (const Teilchen& t : teilchen_) {
        const float a = static_cast<float>(zeit - t.start);
        if (a < 0.0f || a > t.dauer) continue;
        const float u = a / t.dauer;
        Vec3 v;
        const Vec3 p = teilchenOrt(t, a, &v);
        switch (t.verlauf) {
        case 2: { // Funke: ein Strich entlang der Bewegung, der kürzer wird
            const float tempo = laenge(v);
            const Vec3 richtung = tempo > 1.0e-3f ? v * (1.0f / tempo) : Vec3{0.0f, 1.0f, 0.0f};
            const float l = std::max(t.form.z, tempo * 0.022f) * (1.0f - 0.6f * u);
            instanzen.push_back(instanz(entlang(p, richtung, t.form.x * (1.0f - 0.5f * u), l), t.farbe, t.art));
            break;
        }
        case 3: { // Blitz: schrumpft sofort
            const float g = 1.0f - u;
            instanzen.push_back(instanz(verschiebung(p) * drehungY(0.7f) * drehungX(0.6f) * skalierung(t.form * g), t.farbe, t.art));
            break;
        }
        default: {
            // Staub wächst schnell und vergeht dann; Brocken schrumpfen erst am Ende.
            const float g = t.verlauf == 1 ? (0.35f + 0.65f * sanft(u / 0.2f)) * (1.0f - sanft((u - 0.45f) / 0.55f))
                                           : 1.0f - sanft((u - 0.75f) / 0.25f);
            if (g <= 0.001f) break;
            const float w = t.dreh + t.drehTempo * a;
            instanzen.push_back(instanz(verschiebung(p) * drehungY(w) * drehungX(0.8f * w) * skalierung(t.form * g), t.farbe, t.art));
            break;
        }
        }
    }

    // --- Hülsen ---------------------------------------------------------------------------
    static float farbeGewehr[2][3], farbePistole[1][3], farbeSchrot[2][3];
    static bool farbenBereit = false;
    if (!farbenBereit) {
        for (int i = 0; i < 2; ++i) linearAus(HUELSE_GEWEHR[i].farbe, farbeGewehr[i]);
        linearAus(HUELSE_PISTOLE[0].farbe, farbePistole[0]);
        for (int i = 0; i < 2; ++i) linearAus(HUELSE_SCHROT[i].farbe, farbeSchrot[i]);
        farbenBereit = true;
    }
    for (const Huelse& h : huelsen_) {
        const float a = static_cast<float>(zeit - h.start);
        if (a < 0.0f) continue;
        if (!fliegendeHuelsen && (!h.landet || a < h.t[1])) continue;
        Vec3 p;
        float roll = h.rollTempo * a, gier = h.gier + h.gierTempo * a, groesse = 1.0f;
        if (!h.landet || a < h.t[1]) {
            p = h.p[0] + h.v[0] * a + Vec3{0.0f, -0.5f * SCHWERE * a * a, 0.0f};
            if (!h.landet && a > 3.0f) continue;
        } else {
            // Nach dem ersten Aufprall: dreht langsamer und kippt bis zum Liegen flach.
            const float bisLiegen = std::min(a, h.t[3]);
            gier = h.gier + h.gierTempo * (h.t[1] + 0.3f * (bisLiegen - h.t[1]));
            const float rollAufprall = h.rollTempo * h.t[1];
            const float flach = std::round(rollAufprall / PI) * PI;
            roll = mische(rollAufprall, flach, sanft((bisLiegen - h.t[1]) / std::max(h.t[3] - h.t[1], 0.001f)));
            if (a < h.t[2]) {
                const float s = a - h.t[1];
                p = h.p[1] + h.v[1] * s + Vec3{0.0f, -0.5f * SCHWERE * s * s, 0.0f};
            } else if (a < h.t[3]) {
                const float s = a - h.t[2];
                p = h.p[2] + h.v[2] * s + Vec3{0.0f, -0.5f * SCHWERE * s * s, 0.0f};
            } else {
                p = h.p[3];
                const float liegt = a - h.t[3];
                if (liegt > HUELSE_LIEGT) groesse = 1.0f - (liegt - HUELSE_LIEGT) / HUELSE_AUSBLENDEN;
                if (groesse <= 0.0f) continue;
            }
        }
        const Mat4 lage = verschiebung(p) * drehungY(gier) * drehungX(roll);
        const HuelsenTeil* teile =
            h.typ == 2 ? HUELSE_SCHROT : (h.typ == 1 ? HUELSE_PISTOLE : (h.typ == 3 ? HUELSE_SNIPER : HUELSE_GEWEHR));
        const int anzahl = h.typ == 1 ? 1 : 2;
        for (int i = 0; i < anzahl; ++i) {
            const float* farbe = h.typ == 2 ? farbeSchrot[i] : (h.typ == 1 ? farbePistole[i] : farbeGewehr[i]);
            instanzen.push_back(instanz(lage * verschiebung({0.0f, 0.0f, teile[i].versatz}) * skalierung(teile[i].groesse * groesse),
                                        farbe, InstanzArt::Normal));
        }
    }

    // --- Leere Magazine (M5a) ----------------------------------------------------------------
    static float farbeMagazin[3], farbeMagazinBoden[3];
    static bool magazinFarben = false;
    if (!magazinFarben) {
        linearAus(0x1C1D1F, farbeMagazin);
        linearAus(0x2E3033, farbeMagazinBoden);
        magazinFarben = true;
    }
    for (const Magazin& m : magazine_) {
        const float a = static_cast<float>(zeit - m.start);
        if (a < 0.0f) continue;
        Vec3 p;
        float kipp = m.kippTempo * a, groesse = 1.0f;
        if (!m.landet || a < m.tLande) {
            if (!m.landet && a > 3.0f) continue;
            p = m.p0 + m.v0 * a + Vec3{0.0f, -0.5f * SCHWERE * a * a, 0.0f};
        } else {
            // Nach dem Aufprall kippt es flach auf die Seite und bleibt liegen.
            const float bisLiegen = std::min(a, m.tLiegt);
            kipp = mische(m.kippTempo * m.tLande, (m.kippTempo > 0.0f ? 0.5f : -0.5f) * PI,
                          sanft((bisLiegen - m.tLande) / std::max(m.tLiegt - m.tLande, 0.05f)));
            if (a < m.tLiegt) {
                const float s = a - m.tLande;
                p = m.p1 + m.v1 * s + Vec3{0.0f, -0.5f * SCHWERE * s * s, 0.0f};
            } else {
                p = m.p2;
                const float liegt = a - m.tLiegt;
                if (liegt > MAGAZIN_LIEGT) groesse = 1.0f - (liegt - MAGAZIN_LIEGT) / 0.5f;
                if (groesse <= 0.0f) continue;
            }
        }
        // Liegend ist die lange Seite (y) waagerecht; gekippt wird um die Querachse (x).
        const Mat4 lage = verschiebung(p) * drehungY(m.gier) * drehungZ(kipp);
        const Vec3 form = m.typ == 2   ? Vec3{0.022f, 0.100f, 0.034f}
                          : m.typ == 1 ? Vec3{0.024f, 0.150f, 0.040f}
                          : m.typ == 3 ? Vec3{0.030f, 0.080f, 0.086f} // Sniper-Einschub: kurzes, breites 5-Schuss-Magazin
                          : m.typ == 4 ? Vec3{0.084f, 0.116f, 0.100f} // M249-Gurtkasten
                                       : Vec3{0.028f, 0.180f, 0.058f};
        instanzen.push_back(instanz(lage * skalierung(form * groesse), farbeMagazin, InstanzArt::Normal));
        instanzen.push_back(instanz(lage * verschiebung({0.0f, -0.5f * form.y, 0.0f}) *
                                        skalierung(Vec3{form.x * 1.15f, 0.010f, form.z * 1.1f} * groesse),
                                    farbeMagazinBoden, InstanzArt::Normal));
    }

    // --- Sniper-Überschall-Leuchtspuren (0,18 s, heller Kern + nachleuchtende Kondensationsspur) ---
    if (!sniperSpuren_.empty()) {
        static float farbeKern[3], farbeSchweif[3];
        static bool spurFarben = false;
        if (!spurFarben) {
            linearAus(0xFFF9E4, farbeKern);
            linearAus(0xFFD688, farbeSchweif);
            spurFarben = true;
        }
        for (const SniperSpur& sp : sniperSpuren_) {
            const float a = static_cast<float>(zeit - sp.start);
            if (a < 0.0f || a > sp.dauer) continue;
            const Vec3 d = sp.nach - sp.von;
            const float l = laenge(d);
            if (l < 1.2f) continue;
            const Vec3 dir = d * (1.0f / l);
            const float u = a / sp.dauer;
            const float fade = (1.0f - u) * (1.0f - 0.35f * u);
            // Schneller heller Überschall-Kern in den ersten ~0,11 s
            if (a < 0.11f) {
                const float anfang = std::clamp(a * 720.0f + 1.8f, 0.0f, l);
                const float ende = std::clamp(anfang + 44.0f, 0.0f, l);
                if (ende - anfang > 0.4f) {
                    const float dicke = 0.024f * (1.0f - a / 0.11f * 0.45f);
                    const Vec3 mitte = sp.von + dir * (0.5f * (anfang + ende));
                    instanzen.push_back(instanz(entlang(mitte, dir, dicke, ende - anfang), farbeKern, InstanzArt::Leuchtend));
                }
            }
            // Feine, über die vollen 0,18 s ausklingende Überschall-Spur entlang der Schussbahn
            const float startSchweif = std::min(2.2f, l * 0.25f);
            const float lenSchweif = l - startSchweif;
            if (lenSchweif > 0.5f && fade > 0.04f) {
                const float dicke = 0.011f * fade;
                const Vec3 mitte = sp.von + dir * (startSchweif + 0.5f * lenSchweif);
                instanzen.push_back(instanz(entlang(mitte, dir, dicke, lenSchweif), farbeSchweif, InstanzArt::Leuchtend));
            }
        }
    }
}

} // namespace milly
