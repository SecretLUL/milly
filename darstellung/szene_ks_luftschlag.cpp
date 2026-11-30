// Gruppe „luftschlag“ (Welle 2, 29.11.2026): Darstellung von Stör-Impuls (EMP-Überflug) und Napalm-Schlag.
//   - Welt & Lichter: Stör-Drohne im Überflug, blau-weiße EMP-Welle, Funken/Flackern an betroffenen Gegnern,
//     Napalm-Vorschau (Teppich am Boden), Warn-Umriss im Anflug, Napalm-Jet im Tiefflug, brennender Teppich
//     (Brand-Optik wie VEX-Napalm-Linie und Molotov-Feuerfeld: Glut, weiche Flammen, dunkler Rauch, flackerndes Licht)
//   - 1.-Person: Napalm-Laser-Zielgerät (Kopie von baueMoerserZielgeraet aus szenenbild.cpp mit oranger Optik; die
//     Mörser-Hilfen liegen dort in einem anonymen Namensraum – Kandidat zum Zusammenlegen)
//   - HUD: Ziel-Absehen + Dach-Warnung + Bedien-Leiste beim Zielen, Restzeit-Chips, EMP-Blitz
//   - Ton: synthetische Klänge StoerImpulsUeberflug … NapalmBrennen und Ereignis-Verteiler
// Diese Datei gehört der Gruppe „luftschlag“. Alles hier ist nur Darstellung (kein Einfluss auf den Spielkern).
#include "darstellung/arm_farben.h"
#include "darstellung/farbe.h"
#include "darstellung/hud_extras.h"
#include "darstellung/symbole.h"
#include "darstellung/szene_extras.h"
#include "darstellung/text.h"
#include "darstellung/ton_extras.h"

#include "kern/figuren.h"
#include "kern/mathe.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr unsigned int NAPALM_ORANGE = 0xFF8A1E;
constexpr unsigned int NAPALM_WARNROT = 0xFF3A16;
constexpr unsigned int EMP_BLAU = 0x6FD8FF;
constexpr unsigned int EMP_WEISS = 0xE6F7FF;

// Ein dünner Quader von a nach b (wie strich/quaderZwischen in szenenbild.cpp).
Mat4 quaderZwischen(Vec3 a, Vec3 b, float dicke) {
    const Vec3 d = b - a;
    const float l = std::max(laenge(d), 1.0e-4f);
    const Vec3 z = d * (1.0f / l);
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

void strich(std::vector<Instanz>& ziel, Vec3 a, Vec3 b, float dicke, unsigned int farbe) {
    if (laenge(b - a) < 0.02f) return;
    ziel.push_back(macheInstanz(quaderZwischen(a, b, dicke), farbe, InstanzArt::Leuchtend, Form::Quader));
}

// Laserpunkt (wie fuegeLaserPunktHinzu in szenenbild.cpp).
void laserPunkt(std::vector<Instanz>& ziel, Vec3 treffer, Vec3 strahlRichtung, float abstandKamera, unsigned int aussen,
                unsigned int kern) {
    const float g = std::clamp(0.0020f * abstandKamera, 0.0065f, 0.12f);
    const Vec3 z = normiert(strahlRichtung * -1.0f);
    Vec3 x = kreuz(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) > 1.0e-4f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = kreuz(z, x);
    auto scheibe = [&](Vec3 ort, float d, float dicke) {
        Mat4 m;
        m.m[0] = x.x * d, m.m[1] = x.y * d, m.m[2] = x.z * d;
        m.m[4] = y.x * d, m.m[5] = y.y * d, m.m[6] = y.z * d;
        m.m[8] = z.x * dicke, m.m[9] = z.y * dicke, m.m[10] = z.z * dicke;
        m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
        return m;
    };
    const float dicke = std::max(0.32f * g, 0.0025f);
    const Vec3 punkt = treffer + z * std::max(0.30f * g, 0.004f);
    ziel.push_back(macheInstanz(scheibe(punkt, g, dicke), aussen, InstanzArt::Leuchtend, Form::Fase));
    ziel.push_back(macheInstanz(scheibe(punkt + z * (0.55f * dicke), 0.48f * g, 0.55f * dicke), kern,
                                InstanzArt::Leuchtend, Form::Fase));
}

void leuchtRing(std::vector<Instanz>& ziel, Vec3 mitte, float radius, float dicke, int segmente, unsigned int farbe,
                float drehOffset) {
    const float schritt = 2.0f * PI / static_cast<float>(segmente);
    const float segLaenge = 2.0f * radius * std::sin(0.5f * schritt) * 0.92f;
    for (int i = 0; i < segmente; ++i) {
        const float w = drehOffset + static_cast<float>(i) * schritt;
        const Vec3 p = mitte + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        ziel.push_back(macheInstanz(verschiebung(p) * drehungY(-w) * skalierung({dicke, dicke * 0.6f, segLaenge}), farbe,
                                    InstanzArt::Leuchtend, Form::Quader));
    }
}

// Glatte Uhr: Die Zeiten im Zustand springen (Koop-Client: 30 Pakete/s). Für Jets, die schnell fliegen, wird hier
// eine glatte Zeit aus der Bildzeit `jetzt` mitgeführt, die der Zustandszeit `roh` sanft folgt (nur Darstellung).
struct GlattUhr {
    std::uint32_t schluessel = 0;
    double versatz = 0.0;
    bool gesetzt = false;
};
std::array<GlattUhr, 16> g_uhren{};

double glatteZeit(std::uint32_t schluessel, double roh, double jetzt) {
    GlattUhr& u = g_uhren[schluessel % g_uhren.size()];
    if (!u.gesetzt || u.schluessel != schluessel || std::fabs(jetzt + u.versatz - roh) > 0.12) {
        u.schluessel = schluessel;
        u.versatz = roh - jetzt;
        u.gesetzt = true;
    }
    u.versatz += 0.08 * ((roh - jetzt) - u.versatz);
    return jetzt + u.versatz;
}

std::uint32_t flaechenSchluessel(const NapalmFlaeche& f) {
    const auto a = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(f.mitte.x * 10.0f)));
    const auto b = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(f.mitte.z * 10.0f)));
    const auto c = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(f.richtung * 100.0f)));
    return 0x4E41u ^ (a * 73856093u) ^ (b * 19349663u) ^ (c * 83492791u);
}

// Zeit des Napalm-Teppichs: < 0 = Jet im Anflug (Sekunden bis zum Einschlag), >= 0 = Sekunden seit dem Einschlag.
double napalmZeit(const NapalmFlaeche& f, double jetzt) {
    const double roh = f.vorwarnung > 0.0f ? -static_cast<double>(f.vorwarnung) : static_cast<double>(f.alter);
    return glatteZeit(flaechenSchluessel(f), roh, jetzt);
}

// Wie der Spielkern (kern/spiel_ks_luftschlag.cpp): Aufschlag-Höhe je Raster-Zelle von oben nach unten, hier aus
// den Blöcken der Welt gerechnet (der Koop-Client hat keine Physik-Abfrage des Servers).
float aufschlagHoehe(const Welt& welt, float x, float z, float vonY) {
    const Vec3 start{x, vonY + 30.0f, z};
    float beste = 60.0f;
    bool gefunden = false;
    for (const Block& b : welt.bloecke()) {
        if (b.art == BlockArt::Gelaender || b.art == BlockArt::Markierung) continue;
        const float halb = 0.5f * std::sqrt(b.groesse.x * b.groesse.x + b.groesse.z * b.groesse.z) + 0.2f;
        if (std::fabs(start.x - b.mitte.x) > halb || std::fabs(start.z - b.mitte.z) > halb) continue;
        const float d = strahlTrifftQuader(start, {0.0f, -1.0f, 0.0f}, b.lage());
        if (d >= 0.0f && d < beste) {
            beste = d;
            gefunden = true;
        }
    }
    return gefunden ? start.y - beste : vonY;
}

struct HoehenCache {
    std::uint32_t schluessel = 0;
    bool gesetzt = false;
    std::vector<float> hoehen;
};
std::array<HoehenCache, 8> g_hoehen{};

std::vector<float> rechneZellenHoehen(const Welt& welt, const NapalmFlaeche& f) {
    const int nl = napalmZellenLaengs(f), nq = napalmZellenQuer(f);
    std::vector<float> h(static_cast<std::size_t>(nl * nq), f.mitte.y);
    for (int i = 0; i < nl; ++i) {
        for (int j = 0; j < nq; ++j) {
            const Vec3 c = napalmZellenMitte(f, i, j);
            h[static_cast<std::size_t>(i * nq + j)] = aufschlagHoehe(welt, c.x, c.z, f.mitte.y);
        }
    }
    return h;
}

const std::vector<float>& zellenHoehen(const Welt& welt, const NapalmFlaeche& f) {
    const std::uint32_t s = flaechenSchluessel(f);
    HoehenCache& c = g_hoehen[s % g_hoehen.size()];
    if (!c.gesetzt || c.schluessel != s) {
        c.schluessel = s;
        c.gesetzt = true;
        c.hoehen = rechneZellenHoehen(welt, f);
    }
    return c.hoehen;
}

// Teppich-Umriss am Boden (folgt den Aufschlag-Höhen) + Richtungs-Pfeile in Flugrichtung des Jets.
void zeichneTeppichUmriss(std::vector<Instanz>& ziel, const NapalmFlaeche& f, const std::vector<float>& h,
                          unsigned int farbe, unsigned int pfeilFarbe, float dicke) {
    const int nl = napalmZellenLaengs(f), nq = napalmZellenQuer(f);
    const Vec3 dir{std::sin(f.richtung), 0.0f, std::cos(f.richtung)};
    const Vec3 rechts{-dir.z, 0.0f, dir.x};
    const float hl = 0.5f * f.laenge, hb = 0.5f * f.breite;
    auto punkt = [&](float laengs, float quer, float y) { return Vec3{f.mitte.x, y, f.mitte.z} + dir * laengs + rechts * quer; };
    auto hoehe = [&](int i, int j) {
        const std::size_t idx = static_cast<std::size_t>(std::clamp(i, 0, nl - 1) * nq + std::clamp(j, 0, nq - 1));
        return (idx < h.size() ? h[idx] : f.mitte.y) + 0.07f;
    };
    const float zl = f.laenge / static_cast<float>(nl), zq = f.breite / static_cast<float>(nq);
    for (int i = 0; i < nl; ++i) {
        const float a = -hl + static_cast<float>(i) * zl, b = a + zl;
        strich(ziel, punkt(a, -hb, hoehe(i, 0)), punkt(b, -hb, hoehe(i, 0)), dicke, farbe);
        strich(ziel, punkt(a, hb, hoehe(i, nq - 1)), punkt(b, hb, hoehe(i, nq - 1)), dicke, farbe);
    }
    for (int j = 0; j < nq; ++j) {
        const float a = -hb + static_cast<float>(j) * zq, b = a + zq;
        strich(ziel, punkt(-hl, a, hoehe(0, j)), punkt(-hl, b, hoehe(0, j)), dicke, farbe);
        strich(ziel, punkt(hl, a, hoehe(nl - 1, j)), punkt(hl, b, hoehe(nl - 1, j)), dicke, farbe);
    }
    // Drei Winkel-Pfeile entlang der Mittellinie (zeigen, wohin der Jet fliegt).
    for (int p = -1; p <= 1; ++p) {
        const float l = static_cast<float>(p) * 0.3f * f.laenge;
        const int i = std::clamp(static_cast<int>((l + hl) / zl), 0, nl - 1);
        const float y = hoehe(i, nq / 2);
        const Vec3 spitze = punkt(l + 0.9f, 0.0f, y);
        strich(ziel, punkt(l - 0.6f, -1.2f, y), spitze, dicke, pfeilFarbe);
        strich(ziel, punkt(l - 0.6f, 1.2f, y), spitze, dicke, pfeilFarbe);
    }
}

// --- Stör-Drohne (Konter-Drohne mit EMP-Emitter) ---
constexpr float STOER_HOEHE = 36.0f;
constexpr float STOER_STRECKE = 95.0f; // Meter von der Kartenmitte bis zum Rand der Flugbahn
const Vec3 STOER_RICHTUNG = normiert(Vec3{1.0f, 0.0f, 0.38f});

// Zuletzt gesehene Werte (die Lichter-Funktion bekommt keine Welt); nullptr = Standardwerte.
const Werte* g_werte = nullptr;

// Flugzeit seit dem Start des Überflugs (Sekunden; Impuls bei t = Vorwarnung), oder < 0, wenn nichts fliegt.
double stoerFlugZeit(const SpielZustand& z, const Werte* werte, double jetzt) {
    const KsLuftschlagWelt& w = z.feldKs.luftschlag;
    const float vorw = werte ? std::max(werte->killstreaks.stoerImpuls.vorwarnung, 0.1f) : 2.0f;
    const float debuff = werte ? werte->killstreaks.stoerImpuls.debuffDauer : 15.0f;
    double roh = -1.0;
    if (w.stoerImpulsAnflug > 0.0f) {
        roh = static_cast<double>(vorw - w.stoerImpulsAnflug);
    } else if (w.stoerImpulsRest > 0.0f) {
        roh = static_cast<double>(vorw + std::max(debuff - w.stoerImpulsRest, 0.0f));
    }
    if (roh < 0.0) return -1.0;
    return std::max(glatteZeit(0x5701u, roh, jetzt), 0.0);
}

Vec3 stoerDrohnenOrt(double flugZeit, float vorw) {
    const float v = STOER_STRECKE / std::max(vorw, 0.1f);
    const float s = -STOER_STRECKE + v * static_cast<float>(flugZeit);
    return STOER_IMPULS_MITTE + Vec3{0.0f, STOER_HOEHE, 0.0f} + STOER_RICHTUNG * s;
}

void zeichneStoerDrohne(Szenenbild& bild, std::vector<Instanz>& ohneSchatten, Vec3 ort, float t) {
    const float gier = std::atan2(STOER_RICHTUNG.x, STOER_RICHTUNG.z);
    const Mat4 d = verschiebung(ort) * drehungY(gier) * drehungZ(0.06f * std::sin(t * 1.7f)) * skalierung({1.5f, 1.5f, 1.5f});
    // Rumpf, Nurflügel (zwei gepfeilte Flügelhälften), Leitwerke
    bild.welt.push_back(macheInstanz(d * skalierung({0.62f, 0.40f, 4.20f}), 0x2C333B, InstanzArt::Normal, Form::Fase));
    bild.welt.push_back(macheInstanz(d * verschiebung({0.0f, 0.16f, 1.30f}) * skalierung({0.40f, 0.22f, 1.10f}), 0x3A434D,
                                     InstanzArt::Normal, Form::Fase));
    for (float seite : {-1.0f, 1.0f}) {
        bild.welt.push_back(macheInstanz(d * verschiebung({seite * 1.55f, -0.02f, -0.55f}) * drehungY(seite * 0.62f) *
                                             skalierung({2.90f, 0.11f, 1.35f}),
                                         0x262C33, InstanzArt::Normal, Form::Fase));
        bild.welt.push_back(macheInstanz(d * verschiebung({seite * 0.45f, 0.42f, -1.65f}) * drehungZ(seite * -0.45f) *
                                             skalierung({0.08f, 0.72f, 0.62f}),
                                         0x323A43, InstanzArt::Normal, Form::Keil));
        // Navigationslichter an den Flügelspitzen
        ohneSchatten.push_back(macheInstanz(d * verschiebung({seite * 2.85f, 0.0f, -1.45f}) * skalierung({0.20f, 0.14f, 0.24f}),
                                            seite < 0.0f ? 0xFF2A20 : 0x34FF70, InstanzArt::Leuchtend, Form::Fase));
    }
    // EMP-Emitter unter dem Bauch: pulsierender blauer Ring + heller Kern; Triebwerk hinten
    const float puls = 0.65f + 0.35f * std::sin(t * 11.0f);
    ohneSchatten.push_back(macheInstanz(d * verschiebung({0.0f, -0.30f, 0.20f}) * skalierung({0.95f, 0.10f, 0.95f}),
                                        skaliereRgbGerundet(EMP_BLAU, puls), InstanzArt::Leuchtend, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(d * verschiebung({0.0f, -0.36f, 0.20f}) * skalierung({0.42f, 0.10f, 0.42f}),
                                        EMP_WEISS, InstanzArt::Leuchtend, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(d * verschiebung({0.0f, 0.02f, -2.20f}) * drehungX(0.5f * PI) *
                                            skalierung({0.34f, 0.18f, 0.34f}),
                                        0x9FE8FF, InstanzArt::Leuchtend, Form::Zylinder));
    // Kondensstreifen (weich, bläulich)
    if (!bild.effekte.waermebild) {
        float spur[3];
        linearAus(0xC8D8E8, spur);
        for (int i = 1; i <= 6; ++i) {
            const float fi = static_cast<float>(i);
            const Vec3 p = ort - STOER_RICHTUNG * (3.2f * fi) + Vec3{0.0f, 0.05f * fi, 0.0f};
            const float r = 0.45f + 0.22f * fi;
            bild.weich.push_back(macheWeich(verschiebung(p) * skalierung({r, r, r * 2.2f}), spur, 0.32f * (1.0f - fi / 7.0f),
                                            0.15f, 0.0f, 0.6f, fi * 1.7f));
        }
    }
}

// --- Napalm-Jet (Bodenkampf-Jet im Tiefflug) ---
constexpr float NAPALM_JET_HOEHE = 17.0f;

void zeichneNapalmJet(Szenenbild& bild, std::vector<Instanz>& ohneSchatten, const NapalmFlaeche& f, double zeit, float t,
                      float teppichY) {
    const Vec3 dir{std::sin(f.richtung), 0.0f, std::cos(f.richtung)};
    const float v = f.laenge / NAPALM_ZUENDDAUER; // überfliegt den Teppich genau mit der Feuer-Front
    const float s = -0.5f * f.laenge + v * static_cast<float>(zeit);
    const float steigen = zeit > 0.4 ? 6.0f * static_cast<float>((zeit - 0.4) * (zeit - 0.4)) : 0.0f;
    const Vec3 ort = Vec3{f.mitte.x, teppichY + NAPALM_JET_HOEHE + steigen, f.mitte.z} + dir * s;
    const float nick = zeit > 0.4 ? -0.25f * std::min(static_cast<float>(zeit - 0.4), 1.0f) : 0.0f;
    const Mat4 j = verschiebung(ort) * drehungY(f.richtung) * drehungX(nick);
    constexpr unsigned int TARN = 0x4C5546, DUNKEL = 0x2C3129;
    bild.welt.push_back(macheInstanz(j * skalierung({1.05f, 1.00f, 8.2f}), TARN, InstanzArt::Normal, Form::Fase));
    bild.welt.push_back(macheInstanz(j * verschiebung({0.0f, 0.0f, 4.6f}) * drehungX(0.5f * PI) * skalierung({0.95f, 1.6f, 0.95f}),
                                     DUNKEL, InstanzArt::Normal, Form::Kegel));
    bild.welt.push_back(macheInstanz(j * verschiebung({0.0f, 0.55f, 2.4f}) * skalierung({0.62f, 0.42f, 1.7f}), 0x6F8A99,
                                     InstanzArt::Glas, Form::Fase));
    bild.welt.push_back(macheInstanz(j * verschiebung({0.0f, -0.05f, 0.2f}) * skalierung({10.4f, 0.16f, 2.2f}), TARN,
                                     InstanzArt::Normal, Form::Fase));
    bild.welt.push_back(macheInstanz(j * verschiebung({0.0f, 0.95f, -3.3f}) * skalierung({0.14f, 1.7f, 1.5f}), DUNKEL,
                                     InstanzArt::Normal, Form::Keil));
    bild.welt.push_back(macheInstanz(j * verschiebung({0.0f, 0.15f, -3.5f}) * skalierung({3.6f, 0.12f, 1.1f}), TARN,
                                     InstanzArt::Normal, Form::Fase));
    // Napalm-Behälter unter den Flügeln (bis zum Abwurf)
    if (zeit < -0.05) {
        for (float seite : {-1.0f, 1.0f}) {
            bild.welt.push_back(macheInstanz(j * verschiebung({seite * 2.4f, -0.45f, 0.3f}) * drehungX(0.5f * PI) *
                                                 skalierung({0.42f, 2.2f, 0.42f}),
                                             0x6B6A58, InstanzArt::Normal, Form::Zylinder));
        }
    }
    // Triebwerk / Nachbrenner
    const float flack = 0.8f + 0.2f * std::sin(t * 40.0f);
    ohneSchatten.push_back(macheInstanz(j * verschiebung({0.0f, 0.0f, -4.35f}) * drehungX(0.5f * PI) *
                                            skalierung({0.66f * flack, 0.5f, 0.66f * flack}),
                                        0xFFB040, InstanzArt::Leuchtend, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(j * verschiebung({0.0f, 0.0f, -5.0f}) * drehungX(-0.5f * PI) *
                                            skalierung({0.5f, 1.4f * flack, 0.5f}),
                                        0xFF6A1C, InstanzArt::Leuchtend, Form::Kegel));
    for (float seite : {-1.0f, 1.0f}) {
        ohneSchatten.push_back(macheInstanz(j * verschiebung({seite * 5.15f, -0.05f, 0.0f}) * skalierung({0.18f, 0.14f, 0.24f}),
                                            seite < 0.0f ? 0xFF2A20 : 0x34FF70, InstanzArt::Leuchtend, Form::Fase));
    }
    // Abgeworfene Behälter fallen und taumeln auf den Teppich
    if (zeit > -0.3 && zeit < 0.55) {
        for (int k = 0; k < 4; ++k) {
            const float fk = static_cast<float>(k);
            const float tk = static_cast<float>(zeit) + 0.3f - 0.07f * fk;
            if (tk <= 0.0f) continue;
            const float fall = std::min(0.5f * 9.81f * 2.2f * tk * tk + 2.0f * tk, NAPALM_JET_HOEHE + steigen);
            const Vec3 p = Vec3{f.mitte.x, ort.y - 0.5f - fall, f.mitte.z} + dir * (s - 2.0f - 6.0f * fk + 14.0f * tk) +
                           Vec3{-dir.z, 0.0f, dir.x} * ((k % 2 == 0) ? 1.2f : -1.2f);
            if (p.y < teppichY + 0.3f) continue;
            bild.welt.push_back(macheInstanz(verschiebung(p) * drehungY(f.richtung) * drehungX(0.5f * PI + 3.0f * tk) *
                                                 skalierung({0.4f, 1.9f, 0.4f}),
                                             0x6B6A58, InstanzArt::Normal, Form::Zylinder));
        }
    }
}

const SpielerZustand& sichtSpieler(const SpielZustand& z) {
    return (z.spieler.ausgeblutet && z.zuschauer.aktiv) ? z.zuschauer.spieler : z.spieler;
}

// Vorschau des eigenen Napalm-Ziels aus der Kamera (wie beim Mörser: 0 ms, gegen die Reichweite geprüft).
struct NapalmVorschau {
    bool gueltig = false;
    bool dach = false;
    MoerserVorschau mv;
    NapalmFlaeche f;
};

NapalmVorschau berechneNapalmVorschau(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera) {
    NapalmVorschau nv;
    const Werte* werte = welt.werte();
    const float reichweite = werte ? werte->killstreaks.napalm.zielReichweite : 120.0f;
    nv.mv = berechneMoerserVorschau(welt, z, kamera);
    nv.gueltig = nv.mv.gueltig && nv.mv.entfernung <= reichweite;
    nv.dach = nv.mv.dachBlockiert;
    nv.f.mitte = nv.mv.bodenOrt;
    nv.f.richtung = kamera.gier;
    nv.f.laenge = werte ? werte->killstreaks.napalm.laenge : 22.0f;
    nv.f.breite = werte ? werte->killstreaks.napalm.breite : 6.0f;
    nv.f.vorwarnung = 1.0f;
    return nv;
}

// Kopie von baueMoerserZielgeraet (szenenbild.cpp) mit Napalm-Optik: orange Linse/LEDs, rote Warnstreifen.
void baueNapalmZielgeraet(const SpielZustand& z, const KameraDaten& kamera, double spielzeit, bool dachBlockiert,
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
    const Mat4 devLokal = verschiebung(p) * drehungY(gier) * drehungX(nick) * drehungZ(0.05f);
    const Mat4 devWelt = kamera0 * devLokal;

    nah.push_back(macheInstanz(devWelt * skalierung({0.068f, 0.056f, 0.135f}), 0x2A2C26, InstanzArt::Normal, Form::Fase));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, -0.002f, -0.006f}) * skalierung({0.074f, 0.036f, 0.088f}),
                               0x1B1C18, InstanzArt::Normal, Form::Fase));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, -0.050f, -0.015f}) * drehungX(0.22f) *
                                   skalierung({0.034f, 0.072f, 0.042f}),
                               0x1B1F23, InstanzArt::Normal, Form::Fase));
    // Orange-rote Warnstreifen (Napalm-Kennzeichnung) an der Seite
    for (float seite : {-1.0f, 1.0f}) {
        nah.push_back(macheInstanz(devWelt * verschiebung({seite * 0.0372f, 0.012f, 0.020f}) *
                                       skalierung({0.002f, 0.010f, 0.070f}),
                                   0xC8461A, InstanzArt::Normal, Form::Quader));
    }
    const Mat4 rohrAchse = drehungX(0.5f * PI);
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, 0.078f}) * rohrAchse * skalierung({0.042f, 0.048f, 0.042f}),
                               0x1C2024, InstanzArt::Normal, Form::Zylinder));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, 0.098f}) * rohrAchse * skalierung({0.048f, 0.014f, 0.048f}),
                               0x35302A, InstanzArt::Normal, Form::Zylinder));
    const unsigned int linse = dachBlockiert ? 0xFF3A18 : (zielGueltig ? 0xFF9428 : 0xA8581C);
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, 0.104f}) * rohrAchse * skalierung({0.028f, 0.006f, 0.028f}),
                               linse, InstanzArt::Leuchtend, Form::Zylinder));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.034f, -0.005f}) * skalierung({0.042f, 0.020f, 0.086f}),
                               0x2C333B, InstanzArt::Normal, Form::Fase));
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.004f, -0.066f}) * skalierung({0.052f, 0.036f, 0.010f}),
                               0x14171A, InstanzArt::Normal, Form::Fase));
    const float ledPuls = dachBlockiert ? (0.55f + 0.45f * std::sin(static_cast<float>(spielzeit) * 10.0f)) : 1.0f;
    const unsigned int led = skaliereRgbGerundet(dachBlockiert ? 0xFF3A18 : (zielGueltig ? 0xFF9A2A : 0xFF3E30), ledPuls);
    nah.push_back(macheInstanz(devWelt * verschiebung({0.0f, 0.006f, -0.071f}) * skalierung({0.036f, 0.012f, 0.004f}), led,
                               InstanzArt::Leuchtend, Form::Quader));
    const Vec3 griffHand = transformierePunkt(devLokal, {0.010f, -0.052f, -0.018f});
    arm(schulterRechts, griffHand, drehungY(gier) * drehungX(nick));
    if (laserQuelle) *laserQuelle = transformierePunkt(devLokal, {0.0f, 0.004f, 0.107f});
    if (laserRichtung) *laserRichtung = normiert(transformiereRichtung(devLokal, {0.0f, 0.0f, 1.0f}));
}

// Napalm-Teppich, der gerade brennt (Brand-Optik wie VEX-Napalm und Molotov-Feuerfeld).
void zeichneBrennendenTeppich(const NapalmFlaeche& f, const std::vector<float>& h, double zeit, float t, Szenenbild& bild,
                              std::vector<Instanz>& ohneSchatten) {
    const int nl = napalmZellenLaengs(f), nq = napalmZellenQuer(f);
    const float zl = f.laenge / static_cast<float>(nl), zq = f.breite / static_cast<float>(nq);
    const float ausblend = sanft((f.dauer - static_cast<float>(zeit)) / 1.5f);
    if (ausblend <= 0.01f) return;
    float fGelb[3], fOrange[3], fRot[3], rauch[3];
    linearAus(0xFFE064, fGelb);
    linearAus(0xFF6814, fOrange);
    linearAus(0xC8240A, fRot);
    linearAus(0x221C1A, rauch);
    const Vec3 dir{std::sin(f.richtung), 0.0f, std::cos(f.richtung)};
    const Vec3 rechts{-dir.z, 0.0f, dir.x};
    for (int i = 0; i < nl; ++i) {
        const float laengs = -0.5f * f.laenge + (static_cast<float>(i) + 0.5f) * zl;
        const float zuend = (laengs + 0.5f * f.laenge) / f.laenge * NAPALM_ZUENDDAUER;
        const float lokal = static_cast<float>(zeit) - zuend;
        if (lokal < 0.0f) continue;
        const float aufbau = sanft(lokal / 0.35f);
        const float staerke = aufbau * ausblend;
        for (int j = 0; j < nq; ++j) {
            const Vec3 c = napalmZellenMitte(f, i, j);
            const std::size_t idx = static_cast<std::size_t>(i * nq + j);
            const Vec3 p{c.x, idx < h.size() ? h[idx] : f.mitte.y, c.z};
            const float fi = static_cast<float>(i * 7 + j * 3);
            const float flack = 0.78f + 0.22f * std::sin(t * 13.0f + fi * 1.9f);
            // Verkohlter Boden + glühende Napalm-Glut
            bild.welt.push_back(macheInstanz(verschiebung(p + Vec3{0.0f, 0.012f, 0.0f}) * drehungY(f.richtung) *
                                                 skalierung({zq * 1.02f, 0.024f, zl * 1.04f}),
                                             0x17110D, InstanzArt::Normal, Form::Quader));
            // Unregelmäßige Glut-Pfützen (keine Kacheln): drei flache, gedrehte Flecken + ein heller Kern
            for (int q = 0; q < 3; ++q) {
                const float fq = fi * 3.0f + static_cast<float>(q);
                const float ox = (hash01(fq, 11.0f) - 0.5f) * zq * 0.70f;
                const float oz = (hash01(fq, 13.0f) - 0.5f) * zl * 0.70f;
                const float gr = 0.45f + 0.55f * hash01(fq, 17.0f);
                const float fl = 0.72f + 0.28f * std::sin(t * (8.0f + 4.0f * hash01(fq, 19.0f)) + fq);
                const Vec3 pp = p + rechts * ox + dir * oz + Vec3{0.0f, 0.026f + 0.003f * static_cast<float>(q), 0.0f};
                ohneSchatten.push_back(macheInstanz(verschiebung(pp) * drehungY(6.2832f * hash01(fq, 23.0f)) *
                                                        skalierung({gr * 1.05f * fl, 0.02f, gr * 0.70f * fl}),
                                                    skaliereRgbGerundet(q == 0 ? 0xFF6A18 : 0xD8380A, staerke * fl),
                                                    InstanzArt::Leuchtend, Form::Zylinder));
            }
            ohneSchatten.push_back(macheInstanz(verschiebung(p + Vec3{(hash01(fi, 29.0f) - 0.5f) * 0.6f, 0.036f, 0.0f}) *
                                                    skalierung({0.34f * flack, 0.018f, 0.28f * flack}),
                                                skaliereRgbGerundet(0xFFC23A, staerke * flack), InstanzArt::Leuchtend, Form::Zylinder));
            // Hohe weiche Flammen (auch über Deckungen hinweg sichtbar)
            for (int k = 0; k < 2; ++k) {
                const float fk = static_cast<float>(k);
                const float flamme = 0.80f + 0.28f * std::sin(t * (11.0f + fi * 0.37f) + fi * 2.1f + fk * 1.3f);
                const float b = (0.85f + 0.30f * hash01(fi, fk + 3.0f)) * staerke * flamme;
                const float hoehe = (1.35f + 0.95f * hash01(fk, fi) + 0.6f * flamme) * staerke;
                const Vec3 ort = p + rechts * ((hash01(fi + fk, 5.0f) - 0.5f) * zq * 0.8f) +
                                 dir * ((hash01(fi, fk + 7.0f) - 0.5f) * zl * 0.7f) + Vec3{0.0f, 0.48f * hoehe, 0.0f};
                const float* farbe = k == 0 ? ((i + j) % 2 == 0 ? fGelb : fOrange) : fRot;
                bild.weich.push_back(macheWeich(verschiebung(ort) * drehungY(t * 1.1f + fi) * skalierung({b, hoehe, b}),
                                                farbe, 2.3f * staerke, 1.0f, 0.60f, 0.82f, t * 3.1f + fi * 1.7f + fk * 4.0f));
            }
            // Dunkler Napalm-Rauch über jeder zweiten Zelle
            if (!bild.effekte.waermebild && (i + j) % 2 == 0) {
                const float phase = std::fmod(t * 0.5f + fi * 0.13f, 1.0f);
                const Vec3 rOrt = p + Vec3{0.3f * std::sin(t * 1.3f + fi), 1.8f + phase * 4.2f, 0.3f * std::cos(t * 1.1f + fi)};
                const float rad = (0.7f + 0.9f * phase) * staerke;
                bild.weich.push_back(macheWeich(verschiebung(rOrt) * skalierung({rad * 2.0f, rad * 1.8f, rad * 2.0f}), rauch,
                                                0.55f * (1.0f - phase) * staerke, 0.05f, 0.0f, 0.86f, fi * 2.3f + t));
            }
        }
    }
}

// Funken & Flackern an einem vom Stör-Impuls betroffenen Gegner (im Stun dichter, mit kleinen Überschlägen am Kopf).
void zeichneStoerFunken(std::vector<Instanz>& ziel, const SoldatZustand& g, std::size_t index, float t) {
    const float skala = std::clamp(g.figur.fuelle > 1.5f ? g.figur.fuelle : 1.0f, 1.0f, VEX_SKALA_MAX);
    const bool betaeubt = g.geblendet > 0.01f;
    const int anzahl = betaeubt ? 14 : 6;
    const float takt = std::floor(t * (betaeubt ? 24.0f : 14.0f));
    const float fi = static_cast<float>(index);
    const Vec3 basis = g.figur.pos;
    for (int k = 0; k < anzahl; ++k) {
        const float fk = static_cast<float>(k);
        if (hash01(fi * 3.1f + fk, takt) < (betaeubt ? 0.2f : 0.4f)) continue; // flackert
        const float w = 2.0f * PI * hash01(fk + 0.5f, takt + fi);
        const float hoehe = (0.3f + 1.5f * hash01(fk + fi, takt * 0.7f)) * skala;
        const float r = (0.20f + 0.20f * hash01(fk * 1.7f, takt + 2.0f)) * skala;
        const Vec3 p = basis + Vec3{std::cos(w) * r, hoehe, std::sin(w) * r};
        const Vec3 q = p + Vec3{(hash01(fk, takt + 9.0f) - 0.5f) * 0.42f, (hash01(fk + 4.0f, takt) - 0.5f) * 0.42f,
                                (hash01(fk + 8.0f, takt) - 0.5f) * 0.42f} * skala;
        const Vec3 m = (p + q) * 0.5f + Vec3{(hash01(fk, takt + 3.0f) - 0.5f) * 0.12f, 0.08f, 0.0f} * skala;
        const unsigned int farbe = (k % 3 == 0) ? EMP_WEISS : EMP_BLAU;
        // Zickzack-Funke aus zwei Stücken
        strich(ziel, p, m, 0.022f * skala, farbe);
        strich(ziel, m, q, 0.018f * skala, EMP_WEISS);
    }
    if (betaeubt) {
        // Überschläge rund um den Kopf
        const Vec3 kopf = basis + Vec3{0.0f, 1.65f * skala, 0.0f};
        for (int k = 0; k < 3; ++k) {
            const float fk = static_cast<float>(k);
            if (hash01(fi + fk * 5.0f, takt + 1.0f) < 0.35f) continue;
            const float w = 2.0f * PI * hash01(fk + 2.0f, takt + fi * 0.5f);
            const Vec3 a = kopf + Vec3{std::cos(w) * 0.22f, 0.12f * (hash01(fk, takt) - 0.5f), std::sin(w) * 0.22f} * skala;
            const Vec3 b = kopf + Vec3{std::cos(w + 1.6f) * 0.24f, 0.18f, std::sin(w + 1.6f) * 0.24f} * skala;
            strich(ziel, a, b, 0.02f * skala, EMP_WEISS);
        }
    }
}

int betroffeneGegner(const SpielZustand& z) {
    int n = 0;
    const KsLuftschlagWelt& w = z.feldKs.luftschlag;
    for (std::size_t i = 0; i < z.soldaten.size(); ++i) {
        if (z.soldaten[i].lebt && stoerImpulsBetroffen(w, i)) ++n;
    }
    return n;
}

} // namespace

// =====================================================================================================================
// Welt
// =====================================================================================================================

void ergaenzeSzeneKsLuftschlag(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                               Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    const float t = static_cast<float>(spielzeit);
    const Werte* werte = welt.werte();
    g_werte = werte;
    const KsLuftschlagWelt& w = z.feldKs.luftschlag;

    // --- 1. Stör-Impuls: Drohne im Überflug + EMP-Welle ---
    const double flug = stoerFlugZeit(z, werte, spielzeit);
    if (flug >= 0.0) {
        const float vorw = werte ? std::max(werte->killstreaks.stoerImpuls.vorwarnung, 0.1f) : 2.0f;
        if (flug < 2.2 * vorw + 1.0) zeichneStoerDrohne(bild, ohneSchatten, stoerDrohnenOrt(flug, vorw), t);
        const float seit = static_cast<float>(flug) - vorw; // Sekunden seit dem Impuls
        if (seit >= 0.0f && seit < 1.3f) {
            // Leuchtende Teile werden beim Ausblenden dünner statt dunkler (dunkel leuchtend = schwarz).
            const float u = sanft(seit / 0.9f);
            const float hell = 1.0f - sanft((seit - 0.45f) / 0.85f);
            const Vec3 mitte = STOER_IMPULS_MITTE;
            const float r = 4.0f + 96.0f * u;
            if (hell > 0.02f) {
                leuchtRing(ohneSchatten, mitte + Vec3{0.0f, 0.15f, 0.0f}, r, 0.65f * hell, 120, EMP_WEISS, t * 0.3f);
                leuchtRing(ohneSchatten, mitte + Vec3{0.0f, 1.4f, 0.0f}, r * 0.97f, 0.40f * hell, 120, EMP_BLAU, -t * 0.2f);
                leuchtRing(ohneSchatten, mitte + Vec3{0.0f, 2.9f, 0.0f}, r * 0.92f, 0.22f * hell, 120, EMP_BLAU, t * 0.5f);
                if (r > 12.0f) leuchtRing(ohneSchatten, mitte + Vec3{0.0f, 0.10f, 0.0f}, r - 7.0f, 0.25f * hell, 96, EMP_BLAU, t);
            }
            if (seit < 0.4f) {
                // Entlade-Säule von der Drohne senkrecht zum Boden (Zylinder steht entlang Y)
                const float bh = 1.0f - seit / 0.4f;
                const Vec3 oben = stoerDrohnenOrt(vorw, vorw);
                const float hoehe = std::max(oben.y - mitte.y, 1.0f);
                const Vec3 m = Vec3{mitte.x, mitte.y + 0.5f * hoehe, mitte.z};
                ohneSchatten.push_back(macheInstanz(verschiebung(m) * skalierung({0.25f + 0.9f * bh, hoehe, 0.25f + 0.9f * bh}),
                                                    EMP_WEISS, InstanzArt::Leuchtend, Form::Zylinder));
                ohneSchatten.push_back(macheInstanz(verschiebung(m) * skalierung({0.6f + 2.2f * bh, hoehe * 0.98f, 0.6f + 2.2f * bh}),
                                                    EMP_BLAU, InstanzArt::Leuchtend, Form::Zylinder));
            }
        }
    }

    // --- 2. Betroffene Gegner: Funken & Flackern ---
    if (!w.stoerMaske.empty()) {
        for (std::size_t i = 0; i < z.soldaten.size(); ++i) {
            const SoldatZustand& g = z.soldaten[i];
            if (!g.lebt || !stoerImpulsBetroffen(w, i)) continue;
            zeichneStoerFunken(ohneSchatten, g, i, t);
        }
    }

    // --- 3. Napalm-Vorschau beim eigenen Zielen ---
    const SpielerZustand& s = sichtSpieler(z);
    if (!s.tot && !s.amBodenLiegt && !s.ausgeblutet && s.ksLuftschlag.napalmZielt && &s == &z.spieler) {
        const NapalmVorschau nv = berechneNapalmVorschau(welt, z, kamera);
        if (nv.gueltig) {
            const std::vector<float> h = rechneZellenHoehen(welt, nv.f);
            const float puls = 0.70f + 0.30f * std::sin(t * (nv.dach ? 9.0f : 4.2f));
            zeichneTeppichUmriss(ohneSchatten, nv.f, h, skaliereRgbGerundet(nv.dach ? NAPALM_WARNROT : NAPALM_ORANGE, puls),
                                 skaliereRgbGerundet(nv.dach ? 0xFF7A3A : 0xFFD070, 0.9f), 0.09f);
            // Zielkreuz in der Mitte
            const Vec3 mitte = nv.f.mitte + Vec3{0.0f, 0.08f, 0.0f};
            leuchtRing(ohneSchatten, mitte, 1.2f, 0.08f, 14, skaliereRgbGerundet(nv.dach ? NAPALM_WARNROT : 0xFFC060, 0.95f), -t * 1.1f);
        }
    }

    // --- 4. Napalm-Flächen: Warn-Umriss im Anflug, Jet, brennender Teppich ---
    for (const NapalmFlaeche& f : w.napalm) {
        const double zeit = napalmZeit(f, spielzeit);
        const std::vector<float>& h = zellenHoehen(welt, f);
        float teppichY = f.mitte.y;
        for (float hv : h) teppichY = std::max(teppichY, std::min(hv, f.mitte.y + 3.0f));
        if (zeit < 0.0) {
            const float frei = static_cast<float>(-zeit);
            const float puls = 0.6f + 0.4f * std::sin(t * (frei < 0.6f ? 20.0f : 9.0f));
            zeichneTeppichUmriss(ohneSchatten, f, h, skaliereRgbGerundet(NAPALM_WARNROT, puls), skaliereRgbGerundet(NAPALM_ORANGE, 0.9f), 0.11f);
            // Warn-Lichtsäulen an den vier Ecken
            const Vec3 dir{std::sin(f.richtung), 0.0f, std::cos(f.richtung)};
            const Vec3 rechts{-dir.z, 0.0f, dir.x};
            for (float a : {-0.5f, 0.5f}) {
                for (float b : {-0.5f, 0.5f}) {
                    const Vec3 ecke = f.mitte + dir * (a * f.laenge) + rechts * (b * f.breite);
                    ohneSchatten.push_back(macheInstanz(verschiebung(ecke + Vec3{0.0f, 2.6f, 0.0f}) * skalierung({0.07f, 5.2f, 0.07f}),
                                                        skaliereRgbGerundet(0xFF5A1C, 0.5f + 0.5f * puls), InstanzArt::Leuchtend,
                                                        Form::Zylinder));
                }
            }
        } else {
            zeichneBrennendenTeppich(f, h, zeit, t, bild, ohneSchatten);
        }
        const float vorw = welt.werte() ? std::max(welt.werte()->killstreaks.napalm.vorwarnung, 0.2f) : 1.5f;
        if (zeit > -static_cast<double>(vorw) - 0.2 && zeit < 2.0) zeichneNapalmJet(bild, ohneSchatten, f, zeit, t, teppichY);
    }
}

void ergaenzeKsLuftschlagLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    const float t = static_cast<float>(zeitBild);
    const KsLuftschlagWelt& w = z.feldKs.luftschlag;
    auto licht = [&](Vec3 ort, float r, float g, float b, float radius) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) return;
        PunktLicht l;
        l.ort = ort;
        l.farbe[0] = r;
        l.farbe[1] = g;
        l.farbe[2] = b;
        l.radius = radius;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    };
    // EMP-Blitz über der Kartenmitte (kurz nach dem Impuls)
    if (w.stoerImpulsAnflug <= 0.0f && w.stoerImpulsRest > 0.0f) {
        const float vorw = g_werte ? std::max(g_werte->killstreaks.stoerImpuls.vorwarnung, 0.1f) : 2.0f;
        const double flug = stoerFlugZeit(z, g_werte, zeitBild);
        const float seit = static_cast<float>(flug) - vorw;
        if (seit >= 0.0f && seit < 0.6f) {
            bild.effekte.erzwingeLichter = true;
            const float a = 1.0f - seit / 0.6f;
            licht(STOER_IMPULS_MITTE + Vec3{0.0f, 6.0f, 0.0f}, 3.2f * a, 5.0f * a, 7.5f * a, 70.0f);
        }
    }
    // Napalm-Zielgerät: dezentes oranges (oder rotes) Licht am Zielpunkt
    const SpielerZustand& s = z.spieler;
    if (s.ksLuftschlag.napalmZielt && s.ksLuftschlag.napalmZielGueltig) {
        const bool dach = s.ksLuftschlag.napalmDachBlockiert;
        licht(s.ksLuftschlag.napalmZielOrt + Vec3{0.0f, 0.8f, 0.0f}, dach ? 3.2f : 3.0f, dach ? 0.5f : 1.3f, 0.2f, 7.0f);
    }
    // Brennender Teppich: zwei flackernde Feuerlichter
    for (const NapalmFlaeche& f : w.napalm) {
        if (f.vorwarnung > 0.0f) continue;
        bild.effekte.erzwingeLichter = true;
        const float ausblend = std::clamp((f.dauer - f.alter) / 1.5f, 0.0f, 1.0f) * std::clamp(f.alter / 0.4f, 0.2f, 1.0f);
        const Vec3 dir{std::sin(f.richtung), 0.0f, std::cos(f.richtung)};
        for (int k = 0; k < 2; ++k) {
            const float u = k == 0 ? -0.22f : 0.24f;
            const float flack = 0.84f + 0.16f * std::sin(t * 17.0f + static_cast<float>(k) * 2.5f) +
                                0.06f * std::sin(t * 31.0f + static_cast<float>(k));
            licht(f.mitte + dir * (u * f.laenge) + Vec3{0.0f, 1.1f, 0.0f}, 4.6f * ausblend * flack, 1.7f * ausblend * flack,
                  0.3f * ausblend * flack, 15.0f);
        }
    }
}

// =====================================================================================================================
// 1. Person: Napalm-Laser-Zielgerät
// =====================================================================================================================

bool zeichneErstePersonKsLuftschlag(const Welt& welt, const SpielZustand& zSicht, const SpielZustand& zWelt,
                                    const KameraDaten& kamera, double zielZeit, Szenenbild& bild) {
    const SpielerZustand& zs = zSicht.spieler;
    if (zs.tot || zs.amBodenLiegt || !zs.ksLuftschlag.napalmZielt) return false;
    const NapalmVorschau nv = berechneNapalmVorschau(welt, zWelt, kamera);
    Vec3 quelle;
    Vec3 richtungLokal{0.0f, 0.0f, 1.0f};
    baueNapalmZielgeraet(zSicht, kamera, zielZeit, nv.dach, nv.gueltig, bild.nah, &quelle, &richtungLokal);

    const float strecken = std::tan(gradZuBogen(kamera.sichtfeldGrad) * 0.5f) / std::tan(gradZuBogen(WAFFEN_SICHTFELD) * 0.5f);
    const Mat4 kam = kameraLage(kamera);
    const Vec3 start = transformierePunkt(kam, Vec3{quelle.x * strecken, quelle.y * strecken, quelle.z});
    const std::size_t vorher = bild.welt.size();
    if (nv.gueltig) {
        const Vec3 strahlDir = normiert(nv.mv.laserTreffer - start);
        laserPunkt(bild.welt, nv.mv.laserTreffer, strahlDir, nv.mv.entfernung, nv.dach ? 0xFF3A18 : 0xFF8A1E,
                   nv.dach ? 0xFFD2C0 : 0xFFE8C8);
        if (laenge(nv.mv.laserTreffer - start) > 0.08f && skalar(nv.mv.laserTreffer - start, strahlDir) > 0.04f) {
            strich(bild.welt, start, nv.mv.laserTreffer, 0.0022f * strecken, nv.dach ? 0xFF3A18 : 0xFF8A22);
        }
    } else {
        const Vec3 ziel = kamera.auge + blickrichtung(kamera.gier, kamera.neigung) * 45.0f;
        strich(bild.welt, start, ziel, 0.0016f * strecken, 0xC8661C);
    }
    bild.effekte.ohneSchatten += static_cast<int>(bild.welt.size() - vorher);
    return true;
}

// =====================================================================================================================
// HUD
// =====================================================================================================================

void zeichneHudKsLuftschlag(const HudKontext& ctx) {
    if (ctx.schiessstand) return;
    const SpielZustand& z = ctx.z;
    const SpielerZustand& s = z.spieler;
    const KsLuftschlagWelt& w = z.feldKs.luftschlag;
    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float my = 0.5f * static_cast<float>(ctx.hoehe);
    const float t = static_cast<float>(ctx.spielzeit);
    const Color WEISS{245, 248, 252, 255};
    const Color empFarbe{110, 214, 255, 255};
    const Color orange{255, 150, 46, 255};
    const Color warnRot{255, 84, 52, 255};
    const Werte* werte = ctx.zusatz.werte;

    // --- EMP-Blitz über den ganzen Bildschirm (kurz nach dem Impuls) ---
    if (w.stoerImpulsAnflug <= 0.0f && w.stoerImpulsRest > 0.0f) {
        const float debuff = werte ? werte->killstreaks.stoerImpuls.debuffDauer : 15.0f;
        const float seit = debuff - w.stoerImpulsRest;
        if (seit >= 0.0f && seit < 0.45f) {
            const float a = 0.55f * (1.0f - seit / 0.45f);
            DrawRectangle(0, 0, ctx.breite, ctx.hoehe, mitDeckkraft(Color{200, 236, 255, 255}, a));
        }
    }

    // --- Stör-Impuls: Anflug-Banner bzw. Restzeit-Chip (für alle Spieler, mit Auslöser im Koop) ---
    if ((w.stoerImpulsAnflug > 0.0f || w.stoerImpulsRest > 0.05f) && !ctx.zusatz.scoreboardOffen) {
        const bool fremd = ctx.zusatz.koopAktiv && w.stoerImpulsBesitzer >= 0 && w.stoerImpulsBesitzer != ctx.zusatz.eigenerPlatz;
        std::string ausloeser;
        if (fremd) {
            for (const MitspielerZustand& ms : z.mitspieler) {
                if (ms.platz == w.stoerImpulsBesitzer && !ms.name.empty()) ausloeser = ms.name;
            }
            if (ausloeser.empty()) ausloeser = "Team";
        }
        std::string text;
        float anteil = 1.0f;
        if (w.stoerImpulsAnflug > 0.0f) {
            const std::string sek = std::to_string(static_cast<int>(std::ceil(w.stoerImpulsAnflug)));
            text = Tf("events.streak_stoerimpuls_anflug", "STÖR-DROHNE IM ANFLUG  ·  {0} s", {sek});
        } else {
            const float debuff = werte ? std::max(werte->killstreaks.stoerImpuls.debuffDauer, 1.0f) : 15.0f;
            anteil = std::clamp(w.stoerImpulsRest / debuff, 0.0f, 1.0f);
            const std::string sek = std::to_string(std::max(1, static_cast<int>(std::ceil(w.stoerImpulsRest))));
            const std::string anzahl = std::to_string(betroffeneGegner(z));
            text = fremd ? Tf("events.streak_stoerimpuls_team", "TEAM-STÖR-IMPULS ({0})  ·  {1} s  ·  {2} Gegner gestört",
                              {ausloeser, sek, anzahl})
                         : Tf("events.streak_stoerimpuls_aktiv", "STÖR-IMPULS  ·  {0} s  ·  {1} Gegner gestört", {sek, anzahl});
        }
        const float g = 0.80f * ctx.klein;
        const float symH = std::round(18.0f * m);
        const float pb = 22.0f * m + sym.breite("streak_stoerimpuls", symH) + 8.0f * m + ctx.anzeige.textBreite(text, g);
        const float ph = 28.0f * m;
        const float px = mx - 0.5f * pb;
        const float py = ctx.anzeige.obenBelegtBis() + 3.0f * m;
        const float puls = w.stoerImpulsAnflug > 0.0f ? 0.65f + 0.35f * std::sin(t * 12.0f) : 1.0f;
        DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{8, 18, 30, 210});
        DrawRectangleRec(Rectangle{px, py + ph - 3.0f * m, pb * anteil, 3.0f * m}, mitDeckkraft(empFarbe, 0.85f));
        DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f, mitDeckkraft(empFarbe, 0.75f * puls));
        float ix = px + 10.0f * m;
        ix += sym.zeichneMitSchatten("streak_stoerimpuls", ix, py + 0.5f * (ph - symH), symH, mitDeckkraft(empFarbe, puls)) + 8.0f * m;
        ctx.anzeige.text(text, ix, py + 0.5f * (ph - g) - 1.0f * m, g, WEISS);
        ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);
    }

    // --- Eigener Napalm-Teppich: Restzeit-Chip ---
    if (!ctx.zusatz.scoreboardOffen) {
        float eigenRest = -1.0f;
        bool imAnflug = false;
        for (const NapalmFlaeche& f : w.napalm) {
            if (ctx.zusatz.koopAktiv && f.besitzer != ctx.zusatz.eigenerPlatz) continue;
            if (f.vorwarnung > 0.0f) imAnflug = true;
            eigenRest = std::max(eigenRest, f.vorwarnung > 0.0f ? f.dauer : f.dauer - f.alter);
        }
        if (eigenRest > 0.0f) {
            const std::string text =
                imAnflug ? T("events.streak_napalm_anflug", "NAPALM-JET IM ANFLUG")
                         : Tf("events.streak_napalm_aktiv", "NAPALM BRENNT  ·  {0} s",
                              {std::to_string(std::max(1, static_cast<int>(std::ceil(eigenRest))))});
            const float g = 0.80f * ctx.klein;
            const float symH = std::round(18.0f * m);
            const float pb = 22.0f * m + sym.breite("streak_napalm", symH) + 8.0f * m + ctx.anzeige.textBreite(text, g);
            const float ph = 28.0f * m;
            const float px = mx - 0.5f * pb;
            const float py = ctx.anzeige.obenBelegtBis() + 3.0f * m;
            DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{30, 14, 6, 210});
            DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f, mitDeckkraft(orange, 0.8f));
            float ix = px + 10.0f * m;
            ix += sym.zeichneMitSchatten("streak_napalm", ix, py + 0.5f * (ph - symH), symH, orange) + 8.0f * m;
            ctx.anzeige.text(text, ix, py + 0.5f * (ph - g) - 1.0f * m, g, WEISS);
            ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);
        }
    }

    // --- Napalm-Ziellaser-HUD (Absehen, Distanz, Dach-Warnung & Bedien-Leiste; wie beim Mörser) ---
    if (s.tot || s.amBodenLiegt || s.ausgeblutet || !s.ksLuftschlag.napalmZielt) return;
    bool gueltig = s.ksLuftschlag.napalmZielGueltig;
    bool dach = s.ksLuftschlag.napalmDachBlockiert;
    float distanz = gueltig ? laenge(s.ksLuftschlag.napalmZielOrt - ctx.kamera.auge) : 0.0f;
    if (ctx.zusatz.welt) {
        const NapalmVorschau nv = berechneNapalmVorschau(*ctx.zusatz.welt, z, ctx.kamera);
        gueltig = nv.gueltig;
        dach = nv.dach;
        distanz = nv.mv.entfernung;
    }
    const Color aktiv = !gueltig ? Color{220, 170, 130, 185} : (dach ? warnRot : orange);
    const float r = 16.0f * m;
    const float dicke = std::max(1.5f, 1.8f * m);
    ctx.anzeige.zeichneRingAA(Vector2{mx, my}, r - dicke, r, 0.0f, 360.0f, mitDeckkraft(aktiv, 0.90f));
    const float innen = r + 3.0f * m, aussen = r + 9.0f * m;
    ctx.anzeige.zeichneLinieAA({mx - aussen, my}, {mx - innen, my}, dicke, aktiv);
    ctx.anzeige.zeichneLinieAA({mx + innen, my}, {mx + aussen, my}, dicke, aktiv);
    ctx.anzeige.zeichneLinieAA({mx, my - aussen}, {mx, my - innen}, dicke, aktiv);
    ctx.anzeige.zeichneLinieAA({mx, my + innen}, {mx, my + aussen}, dicke, aktiv);
    ctx.anzeige.zeichneKreisAA(Vector2{mx, my}, 2.4f * m, aktiv);

    // Titel über dem Absehen: Teppich-Maße (oberhalb des Fadenkreuzes bzw. der Dach-Warnung, damit er nie die
    // XP-Kette unter dem Fadenkreuz bei my + 38*m überdeckt; Prüfer-2 Kleinigkeit #56)
    {
        const float laengeM = werte ? werte->killstreaks.napalm.laenge : 22.0f;
        const float breiteM = werte ? werte->killstreaks.napalm.breite : 6.0f;
        const std::string titel = Tf("events.streak_napalm_ziel_titel", "NAPALM-ZIELLASER  ·  Teppich {0} × {1} m",
                                     {std::to_string(static_cast<int>(std::lround(laengeM))),
                                      std::to_string(static_cast<int>(std::lround(breiteM)))});
        const float gt = 0.78f * ctx.klein;
        const float tw = ctx.anzeige.textBreite(titel, gt);
        const float titelY = (gueltig && dach) ? (my - 68.0f * m - gt - 10.0f * m) : (my - aussen - gt - 10.0f * m);
        ctx.anzeige.text(titel, mx - 0.5f * tw, titelY, gt, mitDeckkraft(orange, 0.95f));
    }
    if (gueltig) {
        const std::string distTxt = std::to_string(static_cast<int>(std::lround(distanz))) + " m";
        const float gd = 0.80f * ctx.klein;
        const float dw = ctx.anzeige.textBreite(distTxt, gd);
        const float dx = mx + aussen + 14.0f * m;
        const float dy = my - 0.5f * gd;
        DrawRectangleRec(Rectangle{dx - 6.0f * m, dy - 3.0f * m, dw + 12.0f * m, gd + 6.0f * m}, Color{16, 10, 6, 175});
        ctx.anzeige.text(distTxt, dx, dy, gd, aktiv);
    } else {
        const std::string hinw = T("events.moerser_ziel_waehlen", "Zielpunkt am Boden markieren");
        const float gh = 0.84f * ctx.klein;
        const float tw = ctx.anzeige.textBreite(hinw, gh);
        const float bw = tw + 22.0f * m, bh = 28.0f * m;
        DrawRectangleRec(Rectangle{mx - 0.5f * bw, my + 56.0f * m, bw, bh}, Color{20, 12, 8, 196});
        DrawRectangleLinesEx(Rectangle{mx - 0.5f * bw, my + 56.0f * m, bw, bh}, 1.2f, mitDeckkraft(aktiv, 0.65f));
        ctx.anzeige.text(hinw, mx - 0.5f * tw, my + 56.0f * m + 0.5f * (bh - gh), gh, WEISS);
    }
    if (gueltig && dach) {
        const std::string warn = T("events.moerser_kein_himmel", "KEIN FREIER HIMMEL – Dach im Weg");
        const float gw = 0.90f * ctx.klein;
        const float tw = ctx.anzeige.textBreite(warn, gw);
        const float bw = tw + 28.0f * m, bh = 32.0f * m;
        const float bx = mx - 0.5f * bw, by = my - 68.0f * m;
        const float p = 0.72f + 0.28f * std::sin(t * 9.0f);
        DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{32, 12, 8, 220});
        DrawRectangleRec(Rectangle{bx, by, std::max(3.0f, 3.5f * m), bh}, warnRot);
        DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.3f, 1.5f * m), mitDeckkraft(warnRot, p));
        ctx.anzeige.text(warn, mx - 0.5f * tw, by + 0.5f * (bh - gw), gw, Color{255, 200, 170, 255});
    }
    const std::string tFeuern = tasteFuer(ctx.zusatz, Aktion::Feuern);
    const std::string tAbbrechen = tasteFuer(ctx.zusatz, Aktion::Zielen);
    const std::string bedien = Tf("events.moerser_hinweis", "[{0}] Anfordern  ·  [{1}] Abbrechen", {tFeuern, tAbbrechen});
    const float gb = 0.86f * ctx.klein;
    const float symH = std::round(20.0f * m);
    const float tw = ctx.anzeige.textBreite(bedien, gb);
    const float bw = 26.0f * m + sym.breite("streak_napalm", symH) + 10.0f * m + tw;
    const float bh = 34.0f * m;
    const float rand = 26.0f * m;
    const float bx = mx - 0.5f * bw;
    const float by = static_cast<float>(ctx.hoehe) - rand - (s.hatC4Aktiv ? 162.0f : 86.0f) * m;
    const Color rahmen = dach ? warnRot : orange;
    ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, bw, bh}, 0.25f, 1.6f * m, Color{22, 12, 6, 210},
                                      mitDeckkraft(rahmen, 0.85f));
    float ix = bx + 11.0f * m;
    ix += sym.zeichneMitSchatten("streak_napalm", ix, by + 0.5f * (bh - symH), symH, rahmen) + 10.0f * m;
    ctx.anzeige.text(bedien, ix, by + 0.5f * (bh - gb), gb, WEISS);
}

bool ksLuftschlagHudAktiv(KillstreakArt art, const HudKontext& ctx) {
    const KsLuftschlagWelt& w = ctx.z.feldKs.luftschlag;
    if (art == KillstreakArt::StoerImpuls) {
        return (w.stoerImpulsAnflug > 0.0f || w.stoerImpulsRest > 0.0f) &&
               (!ctx.zusatz.koopAktiv || w.stoerImpulsBesitzer == ctx.zusatz.eigenerPlatz);
    }
    if (art == KillstreakArt::Napalm) {
        for (const NapalmFlaeche& f : w.napalm) {
            if (!ctx.zusatz.koopAktiv || f.besitzer == ctx.zusatz.eigenerPlatz) return true;
        }
    }
    return false;
}

// =====================================================================================================================
// Ton (synthetisch, 44,1 kHz)
// =====================================================================================================================

namespace {

constexpr double PI_D = 3.14159265358979323846;

// Überflug: Lautstärke-Gipfel bei `gipfel` Sekunden, Dopplerabfall der Turbine.
void ueberflug(TonPcm& aus, double dauer, double gipfel, double turbine, double tief, double rauschAnteil, std::uint32_t saat) {
    constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
    const int n = static_cast<int>(dauer * RATE);
    aus.daten.assign(static_cast<std::size_t>(n), 0.0f);
    LcgRauschen r(0x7A3C91E5u);
    r.z = saat;
    double phase = 0.0, phase2 = 0.0, lp = 0.0, lp2 = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double x = (t - gipfel) / 0.55;
        const double nah = 1.0 / (1.0 + x * x); // Nähe zur Flugbahn (Gipfel = direkt über einem)
        const double doppler = 1.0 + 0.16 * std::tanh(-(t - gipfel) * 3.0);
        phase += 2.0 * PI_D * turbine * doppler / RATE;
        phase2 += 2.0 * PI_D * tief * doppler / RATE;
        const double rn = r.naechstesF();
        const double alpha = 0.05 + 0.25 * nah;
        lp += alpha * (rn - lp);
        lp2 += 0.02 * (lp - lp2);
        const double pfeifen = (0.30 * std::sin(phase) + 0.12 * std::sin(2.01 * phase)) * nah;
        const double rumpeln = (0.45 * std::sin(phase2) + 0.25 * std::sin(0.5 * phase2)) * (0.3 + 0.7 * nah);
        const double rauschen = rauschAnteil * (0.9 * lp + 1.6 * lp2) * (0.15 + 0.85 * nah);
        aus.daten[static_cast<std::size_t>(i)] =
            static_cast<float>(std::tanh(1.4 * (pfeifen + rumpeln + rauschen)) * einAus(t, dauer, 0.25, 0.6));
    }
}

} // namespace

bool erzeugeTrackKlangKsLuftschlag(Klang klang, TonPcm& aus) {
    constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
    aus.kanaele = 1;
    switch (klang) {
    case Klang::StoerImpulsUeberflug: {
        // Schnelle Konter-Drohne: helles Turbinen-Pfeifen mit Doppler, Gipfel nach 1,9 s (Impuls bei 2,0 s).
        ueberflug(aus, 3.6, 1.9, 1450.0, 95.0, 0.9, 0x51C0FFEEu);
        normalisiere(aus.daten, 0.85f);
        return true;
    }
    case Klang::StoerImpulsWelle: {
        // EMP: tiefer Druck-Wumms, elektrisches Zischen/Brummen und ein abfallender Entlade-Pfeifton.
        constexpr double DAUER = 1.7;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.assign(static_cast<std::size_t>(n), 0.0f);
        LcgRauschen r(0x7A3C91E5u);
        double phase = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double wumms = 0.9 * std::sin(2.0 * PI_D * (48.0 + 30.0 * std::exp(-t * 9.0)) * t) * std::exp(-t * 4.5);
            const double f = 2400.0 * std::exp(-t * 2.6) + 140.0;
            phase += 2.0 * PI_D * f / RATE;
            const double pfeif = 0.35 * std::sin(phase) * std::exp(-t * 1.8);
            const double rn = r.naechstesF();
            lp += 0.35 * (rn - lp);
            const double brumm = std::sin(2.0 * PI_D * 120.0 * t) > 0.0 ? 1.0 : -1.0;
            const double knister = (std::fabs(rn) > 0.93 ? rn : 0.0) * 1.4 * std::exp(-t * 1.2);
            const double zisch = 0.55 * lp * brumm * std::exp(-t * 3.0);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.3 * (wumms + pfeif + zisch + knister)) * einAus(t, DAUER, 0.003, 0.4));
        }
        normalisiere(aus.daten, 0.95f);
        return true;
    }
    case Klang::NapalmAnflug: {
        // Schwerer Jet im Tiefflug: dunkles Dröhnen, Gipfel nach 1,45 s (Einschlag bei 1,5 s).
        ueberflug(aus, 3.0, 1.45, 620.0, 62.0, 1.3, 0x7E7A11u);
        normalisiere(aus.daten, 0.92f);
        return true;
    }
    case Klang::NapalmEinschlag: {
        // Napalm entzündet sich: tiefes „Wumpf“, aufbrausendes Feuer-Rauschen, Knistern.
        constexpr double DAUER = 2.2;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.assign(static_cast<std::size_t>(n), 0.0f);
        LcgRauschen r(0x7A3C91E5u);
        double lp = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double wumpf = 0.95 * std::sin(2.0 * PI_D * (38.0 + 40.0 * std::exp(-t * 12.0)) * t) * std::exp(-t * 3.2);
            const double rn = r.naechstesF();
            const double alpha = 0.04 + 0.30 * std::exp(-t * 2.5);
            lp += alpha * (rn - lp);
            lp2 += 0.03 * (lp - lp2);
            const double brausen = (0.8 * lp + 1.2 * lp2) * (1.0 - std::exp(-t * 18.0)) * std::exp(-t * 0.9);
            const double knister = (std::fabs(rn) > 0.985 ? rn * 0.8 : 0.0) * std::min(t * 3.0, 1.0);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.5 * (wumpf + brausen + knister)) * einAus(t, DAUER, 0.004, 0.6));
        }
        normalisiere(aus.daten, 0.97f);
        return true;
    }
    case Klang::NapalmBrennen: {
        // Brennender Teppich: dunkles Feuer-Fauchen mit Knacken (2,8 s; der Kern meldet alle 2,5 s, die Stücke
        // überlappen weich).
        constexpr double DAUER = 2.8;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.assign(static_cast<std::size_t>(n), 0.0f);
        LcgRauschen r(0x7A3C91E5u);
        double lp = 0.0, lp2 = 0.0, knack = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rn = r.naechstesF();
            lp += 0.08 * (rn - lp);
            lp2 += 0.012 * (lp - lp2);
            const double wogen = 0.75 + 0.25 * std::sin(2.0 * PI_D * 1.3 * t) * std::sin(2.0 * PI_D * 0.47 * t + 1.0);
            if (std::fabs(rn) > 0.9965) knack = rn;
            knack *= 0.985;
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * ((1.1 * lp + 2.2 * lp2) * wogen + 0.55 * knack)) * einAus(t, DAUER, 0.35, 0.45));
        }
        normalisiere(aus.daten, 0.80f);
        return true;
    }
    default:
        return false;
    }
}

bool spieleTrackEreignisKsLuftschlag(const Ereignis& e, const TonEreignisKontext& ctx) {
    switch (e.art) {
    case EreignisArt::StoerImpulsAnflug:
        ctx.ton.spiele(Klang::StoerImpulsUeberflug, nullptr, 0.9f, ctx.tonhoehe(0.02f));
        return true;
    case EreignisArt::StoerImpulsTreffer:
        ctx.ton.spiele(Klang::StoerImpulsWelle, nullptr, 1.0f, ctx.tonhoehe(0.03f));
        return true;
    case EreignisArt::NapalmZielen:
        ctx.ton.spiele(Klang::UavPuls, nullptr, 0.45f, 0.82f);
        return true;
    case EreignisArt::NapalmAnforderung:
        ctx.ton.spiele(Klang::NapalmAnflug, &e.ort, 1.0f, ctx.tonhoehe(0.03f), 0.0f, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::NapalmEinschlag:
        ctx.ton.spiele(Klang::NapalmEinschlag, &e.ort, 1.0f, ctx.tonhoehe(0.04f), 0.0f, ctx.verdeckt(e.ort));
        ctx.ton.spiele(Klang::NapalmBrennen, &e.ort, 0.85f, ctx.tonhoehe(0.05f), 0.25f, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::NapalmBrennt:
        if (e.wert == 1) {
            ctx.ton.spiele(Klang::NapalmBrennen, &e.ort, 0.8f, ctx.tonhoehe(0.06f), 0.0f, ctx.verdeckt(e.ort));
        } else {
            ctx.ton.spiele(Klang::FeuerKnistern, &e.ort, 0.75f, ctx.tonhoehe(0.08f), 0.0f, ctx.verdeckt(e.ort));
        }
        return true;
    default:
        return false;
    }
}

} // namespace milly
