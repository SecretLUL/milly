// Gruppe „geschuetz“ (Welle 2, 29.11.2026): Darstellung von Selbstschuss-Geschütz (Spieler-Sentry) und
// Jäger-Drohnen-Schwarm.
//   - Welt & Lichter: Spieler-Sentries (Modell des Techniker-Geschützes, aber freundlich: sandfarben mit blauen
//     Kennstreifen, blauer Status-Leuchte, blauem Ziel-Laser und schwebender blauer Freund-Raute) und Drohnen
//     (kleine Quadrokopter, leuchten rot mit Ziel). Drohnen werden mit `tempo` weich weitergerechnet, weil das
//     Koop-Paket FeldKsWelt nur mit 30 Hz und ohne Glättung kommt.
//   - Aufstell-Vorschau: grüner/roter Ring am Boden vor dem eigenen Spieler, solange das Geschütz bereit ist.
//   - HUD: Restzeit/Schuss/HP des eigenen Geschützes, Zahl der eigenen Drohnen, Hinweise („kein Platz“ …).
//   - Ton: synthetische Klänge Klang::SpielerSentryAufbau … Klang::JaegerDrohneExplosion (ton.h).
// Die Techniker-Sentries (Boss) zeichnet szene_bosse.cpp; deren Zeichen-Helfer sind hier kopiert (nur lesen erlaubt).
// Diese Datei gehört der Gruppe „geschuetz“.
#include "darstellung/farbe.h"
#include "darstellung/hud_extras.h"
#include "darstellung/symbole.h"
#include "darstellung/szene_extras.h"
#include "darstellung/text.h"
#include "darstellung/ton_extras.h"

#include "kern/welt.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace milly {

namespace {

// --- Farben (freundlich: Sand + Blau; die Techniker-Geschütze sind dunkel mit Rot) ---------------------------------
constexpr unsigned int KS_SAND = 0x9C8A62;
constexpr unsigned int KS_SAND_DUNKEL = 0x6E6146;
constexpr unsigned int KS_STAHL = 0x2A3038;
constexpr unsigned int KS_BLAU = 0x2E9BFF;
constexpr unsigned int KS_BLAU_HELL = 0x8CD2FF;
constexpr unsigned int KS_LASER = 0x38B8FF;

void ksRohr(std::vector<Instanz>& ziel, Vec3 von, Vec3 bis, float durchmesser, unsigned int farbe,
            InstanzArt art = InstanzArt::Normal) {
    const Vec3 d = bis - von;
    const float l = laenge(d);
    if (l < 1.0e-4f) return;
    const Vec3 y = d * (1.0f / l);
    Vec3 x = kreuz(std::fabs(y.y) > 0.92f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, y);
    x = laenge(x) > 1.0e-4f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 z = kreuz(x, y);
    const Vec3 mitte = (von + bis) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * durchmesser, m.m[1] = x.y * durchmesser, m.m[2] = x.z * durchmesser;
    m.m[4] = y.x * l, m.m[5] = y.y * l, m.m[6] = y.z * l;
    m.m[8] = z.x * durchmesser, m.m[9] = z.y * durchmesser, m.m[10] = z.z * durchmesser;
    m.m[12] = mitte.x, m.m[13] = mitte.y, m.m[14] = mitte.z;
    ziel.push_back(macheInstanz(m, farbe, art, Form::Zylinder));
}

void ksLaserPunkt(std::vector<Instanz>& ziel, Vec3 punkt, Vec3 richtung, float abstandKamera, unsigned int aussen,
                  unsigned int kern) {
    const float g = std::clamp(0.0028f * abstandKamera, 0.012f, 0.16f);
    const Vec3 z = normiert(richtung * -1.0f);
    Vec3 x = kreuz(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = laenge(x) > 1.0e-4f ? normiert(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = kreuz(z, x);
    auto scheibe = [&](Vec3 ort, float d, float t) {
        Mat4 m;
        m.m[0] = x.x * d, m.m[1] = x.y * d, m.m[2] = x.z * d;
        m.m[4] = y.x * d, m.m[5] = y.y * d, m.m[6] = y.z * d;
        m.m[8] = z.x * t, m.m[9] = z.y * t, m.m[10] = z.z * t;
        m.m[12] = ort.x, m.m[13] = ort.y, m.m[14] = ort.z;
        return m;
    };
    const float dicke = std::max(0.32f * g, 0.004f);
    const Vec3 p = punkt + z * std::max(0.32f * g, 0.008f);
    ziel.push_back(macheInstanz(scheibe(p, g, dicke), aussen, InstanzArt::Leuchtend, Form::Fase));
    ziel.push_back(macheInstanz(scheibe(p + z * (0.55f * dicke), 0.50f * g, 0.55f * dicke), kern, InstanzArt::Leuchtend,
                                Form::Fase));
}

void ksLeuchtRing(std::vector<Instanz>& ziel, Vec3 mitte, float radius, float dicke, int segmente, unsigned int farbe,
                  float drehOffset) {
    const float schritt = 2.0f * PI / static_cast<float>(segmente);
    const float segLaenge = 2.0f * radius * std::sin(0.5f * schritt) * 0.84f;
    for (int i = 0; i < segmente; ++i) {
        const float w = drehOffset + static_cast<float>(i) * schritt;
        const Vec3 p = mitte + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        ziel.push_back(macheInstanz(verschiebung(p) * drehungY(-w) * skalierung({dicke, dicke * 0.7f, segLaenge}), farbe,
                                    InstanzArt::Leuchtend, Form::Quader));
    }
}

float ksClippeAnWelt(const Welt& welt, Vec3 start, Vec3 dir, float maxLen) {
    float beste = maxLen;
    for (const Block& b : welt.bloecke()) {
        if (b.art == BlockArt::Gelaender || b.art == BlockArt::Markierung) continue;
        const Vec3 diff = b.mitte - start;
        const float r = 0.5f * laenge(b.groesse) + beste;
        if (skalar(diff, diff) > r * r) continue;
        const float d = strahlTrifftQuader(start, dir, b.lage());
        if (d >= 0.08f && d < beste) beste = d;
    }
    return beste;
}

Vec3 ksGegnerBrust(const SoldatZustand& g) {
    const float skala = g.typ == GegnerTyp::KommandantVex ? std::max(1.0f, g.figur.fuelle) : 1.0f;
    return g.figur.pos + Vec3{0.0f, (1.15f - 0.45f * std::clamp(g.figur.ducken, 0.0f, 1.0f)) * skala, 0.0f};
}

bool ksEigen(std::int8_t besitzer, bool koopAktiv, int eigenerPlatz) {
    return !koopAktiv || besitzer == eigenerPlatz;
}

// --- Drohnen weich weiterrechnen (FeldKsWelt kommt im Koop mit 30 Hz ohne Glättung) --------------------------------
struct DrohnenSicht {
    Vec3 ort;
    double seit = 0.0;
    double zuletzt = 0.0;
};
std::unordered_map<std::uint16_t, DrohnenSicht>& drohnenSicht() {
    static std::unordered_map<std::uint16_t, DrohnenSicht> karte;
    return karte;
}

Vec3 drohneOrtJetzt(const JaegerDrohne& d, double spielzeit) {
    auto& karte = drohnenSicht();
    DrohnenSicht& s = karte[d.id];
    if (laenge(s.ort - d.ort) > 1.0e-4f || spielzeit < s.seit || spielzeit - s.zuletzt > 1.0) {
        s.ort = d.ort;
        s.seit = spielzeit;
    }
    s.zuletzt = spielzeit;
    // höchstens 0,12 s voraus (gut 3 Pakete Verlust), dann bleibt sie stehen, bis neue Daten kommen
    const float alter = static_cast<float>(std::clamp(spielzeit - s.seit, 0.0, 0.12));
    return d.ort + d.tempo * alter;
}

void raeumeDrohnenSichtAuf(const KsGeschuetzWelt& w, double spielzeit) {
    auto& karte = drohnenSicht();
    if (karte.size() < 32) return;
    for (auto it = karte.begin(); it != karte.end();) {
        bool lebt = false;
        for (const JaegerDrohne& d : w.drohnen) lebt = lebt || d.id == it->first;
        if (!lebt && spielzeit - it->second.zuletzt > 2.0) {
            it = karte.erase(it);
        } else {
            ++it;
        }
    }
}

// --- Spieler-Geschütz ---------------------------------------------------------------------------------------------
void zeichneSpielerSentry(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, const SpielerSentry& sg,
                          std::size_t idx, float t, Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    const float aufbau = sanft(std::clamp(sg.aufbauAnteil, 0.0f, 1.0f));
    const float hpAnteil = sg.gesundheitMax > 0.0f ? std::clamp(sg.gesundheit / sg.gesundheitMax, 0.0f, 1.0f) : 1.0f;
    const float zeitAnteil = std::clamp(sg.rest / 45.0f, 0.0f, 1.0f);
    const float fi = static_cast<float>(idx);
    auto teil = [&](const Mat4& m, unsigned int farbe, InstanzArt art = InstanzArt::WaffenStahl, Form form = Form::Fase) {
        bild.welt.push_back(macheInstanz(m, farbe, art, form));
    };

    // 1. Dreibein (sandfarbene Beine, schwarze Gummifüße), Nabe & Drehsäule
    const float mastHoehe = SENTRY_MUENDUNG_HOEHE * (0.45f + 0.55f * aufbau);
    const Vec3 knie = sg.ort + Vec3{0.0f, mastHoehe * 0.54f, 0.0f};
    const float spreiz = SENTRY_RADIUS * 0.92f * (0.40f + 0.60f * aufbau);
    for (int b = 0; b < 3; ++b) {
        const float w = sg.gier * 0.15f + static_cast<float>(b) * (2.0f * PI / 3.0f);
        const Vec3 fuss = sg.ort + Vec3{std::sin(w) * spreiz, 0.02f, std::cos(w) * spreiz};
        ksRohr(bild.welt, fuss, knie, 0.046f, KS_SAND_DUNKEL, InstanzArt::WaffenPolymer);
        teil(verschiebung(fuss + Vec3{0.0f, 0.015f, 0.0f}) * skalierung({0.09f, 0.036f, 0.09f}), 0x16191D,
             InstanzArt::WaffenPolymer, Form::Zylinder);
    }
    const Mat4 fussBasis = verschiebung(sg.ort);
    teil(fussBasis * verschiebung({0.0f, mastHoehe * 0.54f, 0.0f}) * skalierung({0.17f, 0.11f, 0.17f}), KS_STAHL,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(fussBasis * verschiebung({0.0f, mastHoehe * 0.77f, 0.0f}) * skalierung({0.095f, mastHoehe * 0.46f, 0.095f}),
         0x3A4048, InstanzArt::WaffenStahl, Form::Zylinder);
    // Blauer Kennring an der Nabe (freundlich, auch von hinten sichtbar)
    ohneSchatten.push_back(macheInstanz(fussBasis * verschiebung({0.0f, mastHoehe * 0.54f + 0.06f, 0.0f}) *
                                            skalierung({0.18f, 0.02f, 0.18f}),
                                        KS_BLAU, InstanzArt::Leuchtend, Form::Zylinder));

    // 2. Drehbarer Geschützkopf (gier/neigung), sandfarben mit blauen Kennstreifen
    const Vec3 kopfOrt = sg.ort + Vec3{0.0f, mastHoehe, 0.0f};
    const Mat4 kopf = verschiebung(kopfOrt) * drehungY(sg.gier) * drehungX(-sg.neigung) * skalierung({aufbau, aufbau, aufbau});
    teil(kopf * skalierung({0.24f, 0.20f, 0.42f}), KS_SAND, InstanzArt::WaffenPolymer);
    teil(kopf * verschiebung({0.0f, 0.02f, -0.04f}) * skalierung({0.26f, 0.11f, 0.28f}), KS_SAND_DUNKEL,
         InstanzArt::WaffenPolymer);
    // Munitionskasten + Messing-Zuführung
    teil(kopf * verschiebung({0.17f, -0.02f, -0.02f}) * skalierung({0.11f, 0.14f, 0.18f}), 0x55503A, InstanzArt::Normal);
    teil(kopf * verschiebung({0.12f, 0.02f, -0.02f}) * skalierung({0.05f, 0.055f, 0.11f}), 0xC89F38, InstanzArt::Gold);
    // Lauf, Kühlmantel, Mündungsbremse (Stahl)
    teil(kopf * verschiebung({0.0f, 0.0f, 0.34f}) * drehungX(0.5f * PI) * skalierung({0.072f, 0.28f, 0.072f}), 0x1B1E23,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(kopf * verschiebung({0.0f, 0.0f, 0.47f}) * drehungX(0.5f * PI) * skalierung({0.046f, 0.20f, 0.046f}), 0x2C3138,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(kopf * verschiebung({0.0f, 0.0f, 0.56f}) * drehungX(0.5f * PI) * skalierung({0.064f, 0.055f, 0.064f}), 0x171A1E,
         InstanzArt::WaffenStahl, Form::Zylinder);
    // Sensor-Kopf + Laser-Emitter
    teil(kopf * verschiebung({0.0f, 0.14f, 0.06f}) * skalierung({0.14f, 0.09f, 0.18f}), KS_SAND_DUNKEL,
         InstanzArt::WaffenPolymer);
    teil(kopf * verschiebung({-0.135f, 0.01f, 0.14f}) * skalierung({0.055f, 0.055f, 0.14f}), 0x16191D);
    // Blaue Kennstreifen links/rechts (leuchtend, damit man sie auch im Schatten sieht)
    for (float seite : {-1.0f, 1.0f}) {
        ohneSchatten.push_back(macheInstanz(kopf * verschiebung({0.1215f * seite, 0.03f, 0.02f}) *
                                                skalierung({0.006f, 0.035f, 0.30f}),
                                            KS_BLAU, InstanzArt::Leuchtend, Form::Quader));
    }

    // Status-Leuchte: blau (bereit), cyan pulsierend mit Ziel, orange blinkend bei wenig HP, rot kurz vor Ablauf
    const bool hatZiel = sg.zielGegner >= 0;
    const float puls = 0.75f + 0.25f * std::sin(t * (hatZiel ? 14.0f : 4.0f) + fi);
    unsigned int status = hatZiel ? KS_BLAU_HELL : KS_BLAU;
    if (hpAnteil < 0.35f) status = (std::fmod(t * 4.0f, 1.0f) < 0.5f) ? 0xFF9A2A : 0x6A3A10;
    else if (zeitAnteil < 0.12f && sg.rest < 5.0f) status = (std::fmod(t * 6.0f, 1.0f) < 0.5f) ? 0xFFD040 : 0x6A5A10;
    ohneSchatten.push_back(macheInstanz(kopf * verschiebung({0.0f, 0.14f, 0.155f}) * drehungX(0.5f * PI) *
                                            skalierung({0.062f, 0.022f, 0.062f}),
                                        skaliereRgb(status, puls), InstanzArt::Leuchtend, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(kopf * verschiebung({0.0f, 0.215f, -0.02f}) * skalierung({0.065f, 0.055f, 0.065f}),
                                        skaliereRgb(status, puls), InstanzArt::Leuchtend, Form::Zylinder));

    // 3. Schwebende blaue Freund-Raute über dem Geschütz (dreht sich langsam)
    if (aufbau > 0.3f) {
        // Tief genug, dass sie dem Besitzer (Augenhöhe 1,65 m, Geschütz 1,5 m vor ihm) nicht vors Fadenkreuz schwebt.
        const Vec3 rauteOrt = sg.ort + Vec3{0.0f, SENTRY_HOEHE + 0.16f + 0.025f * std::sin(t * 2.2f + fi), 0.0f};
        const Mat4 raute = verschiebung(rauteOrt) * drehungY(t * 1.6f + fi) * drehungZ(0.25f * PI);
        ohneSchatten.push_back(macheInstanz(raute * skalierung({0.075f, 0.075f, 0.018f}), KS_BLAU, InstanzArt::Leuchtend));
        ohneSchatten.push_back(macheInstanz(raute * skalierung({0.04f, 0.04f, 0.024f}), KS_BLAU_HELL,
                                            InstanzArt::Leuchtend));
    }

    // 4. Mündungsfeuer
    if (sg.muendungsfeuer > 0.05f) {
        const float f = std::clamp(sg.muendungsfeuer, 0.0f, 1.0f);
        for (int k = 0; k < 4; ++k) {
            const float w = t * 18.0f + static_cast<float>(k) * (0.25f * PI);
            ohneSchatten.push_back(macheInstanz(kopf * verschiebung({0.0f, 0.0f, 0.63f}) * drehungZ(w) *
                                                    skalierung({0.22f * f, 0.032f * f, 0.16f * f}),
                                                k % 2 == 0 ? 0xFFD470 : 0xFF7A24, InstanzArt::Leuchtend));
        }
        ohneSchatten.push_back(macheInstanz(kopf * verschiebung({0.0f, 0.0f, 0.60f}) *
                                                skalierung({0.08f * f, 0.08f * f, 0.10f * f}),
                                            0xFFF4CC, InstanzArt::Leuchtend, Form::Fase));
    }

    // 5. Blauer Ziel-Laser (zum Ziel, an Wänden abgeschnitten)
    if (hatZiel && aufbau > 0.85f) {
        const Vec3 laserStart = transformierePunkt(kopf, {-0.135f, 0.01f, 0.21f});
        Vec3 ende;
        const std::size_t zi = static_cast<std::size_t>(sg.zielGegner);
        if (zi < z.soldaten.size() && z.soldaten[zi].lebt) {
            ende = ksGegnerBrust(z.soldaten[zi]);
        } else {
            ende = laserStart + blickrichtung(sg.gier, sg.neigung) * 30.0f;
        }
        Vec3 d = ende - laserStart;
        float len = laenge(d);
        if (len > 0.15f) {
            const Vec3 dir = d * (1.0f / len);
            len = ksClippeAnWelt(welt, laserStart, dir, len);
            ende = laserStart + dir * len;
            fuegeStrichHinzu(ohneSchatten, laserStart, ende, 0.0072f, KS_LASER);
            ksLaserPunkt(ohneSchatten, ende, dir, laenge(ende - kamera.auge), KS_LASER, 0xD8F2FF);
        }
    }
}

// --- Jäger-Drohne (kleiner Quadrokopter mit Sprengkopf) -------------------------------------------------------------
void zeichneJaegerDrohne(const JaegerDrohne& d, Vec3 ort, float t, Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    const Vec3 flach{d.tempo.x, 0.0f, d.tempo.z};
    const float tempoFlach = laenge(flach);
    const float gier = tempoFlach > 0.3f ? std::atan2(flach.x, flach.z) : static_cast<float>(d.id) * 1.3f;
    const float kipp = std::clamp(tempoFlach / 14.0f, 0.0f, 1.0f) * 0.42f; // nach vorn geneigt im Flug
    const float wackel = 0.03f * std::sin(t * 9.0f + static_cast<float>(d.id));
    const Mat4 basis = verschiebung(ort + Vec3{0.0f, wackel, 0.0f}) * drehungY(gier) * drehungX(kipp);
    auto teil = [&](const Mat4& m, unsigned int farbe, InstanzArt art, Form form) {
        bild.welt.push_back(macheInstanz(m, farbe, art, form));
    };
    // Rumpf, Sprengkopf darunter, Kamera vorn
    teil(basis * skalierung({0.17f, 0.06f, 0.21f}), 0x2B3036, InstanzArt::WaffenPolymer, Form::Fase);
    teil(basis * verschiebung({0.0f, -0.065f, 0.0f}) * skalierung({0.075f, 0.09f, 0.075f}), 0x4E5A3A, InstanzArt::Normal,
         Form::Zylinder);
    teil(basis * verschiebung({0.0f, -0.115f, 0.0f}) * skalierung({0.05f, 0.03f, 0.05f}), 0xB8962E, InstanzArt::Gold,
         Form::Zylinder);
    teil(basis * verschiebung({0.0f, -0.01f, 0.115f}) * skalierung({0.05f, 0.04f, 0.03f}), 0x111316,
         InstanzArt::WaffenStahl, Form::Fase);
    // 4 Arme mit Motoren und drehenden Zwei-Blatt-Propellern
    for (int a = 0; a < 4; ++a) {
        const float w = 0.25f * PI + static_cast<float>(a) * 0.5f * PI;
        const Vec3 ende{std::sin(w) * 0.17f, 0.012f, std::cos(w) * 0.17f};
        teil(basis * drehungY(w) * verschiebung({0.0f, 0.005f, 0.09f}) * skalierung({0.025f, 0.02f, 0.17f}), 0x22262B,
             InstanzArt::WaffenPolymer, Form::Quader);
        teil(basis * verschiebung(ende) * skalierung({0.035f, 0.04f, 0.035f}), 0x15171A, InstanzArt::WaffenStahl,
             Form::Zylinder);
        const float dreh = t * 95.0f * (a % 2 == 0 ? 1.0f : -1.0f) + static_cast<float>(a);
        teil(basis * verschiebung(ende + Vec3{0.0f, 0.025f, 0.0f}) * drehungY(dreh) * skalierung({0.15f, 0.004f, 0.016f}),
             0x3C4148, InstanzArt::WaffenPolymer, Form::Quader);
    }
    // Leuchte: rot mit Ziel (pulsierend), sonst blau
    const bool ziel = d.zielGegner >= 0 && d.phase == JAEGER_PHASE_ANGRIFF;
    const float puls = ziel ? (0.6f + 0.4f * std::sin(t * 22.0f + static_cast<float>(d.id))) : 0.85f;
    const unsigned int led = ziel ? skaliereRgb(0xFF2418, puls) : skaliereRgb(KS_BLAU, puls);
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, 0.04f, 0.0f}) * skalierung({0.045f, 0.03f, 0.045f}),
                                        led, InstanzArt::Leuchtend, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(basis * verschiebung({0.0f, -0.01f, 0.13f}) * skalierung({0.03f, 0.018f, 0.012f}),
                                        led, InstanzArt::Leuchtend, Form::Quader));
    // Rote Flugspur im Angriff
    if (ziel && laenge(d.tempo) > 4.0f) {
        const Vec3 zurueck = normiert(d.tempo) * -1.0f;
        fuegeStrichHinzu(ohneSchatten, ort + zurueck * 0.12f, ort + zurueck * 0.75f, 0.012f, skaliereRgb(0xFF3A20, 0.75f));
    }
}

} // namespace

void ergaenzeSzeneKsGeschuetz(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                              Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    const float t = static_cast<float>(spielzeit);
    const KsGeschuetzWelt& w = z.feldKs.geschuetz;
    for (std::size_t i = 0; i < w.sentries.size(); ++i) {
        zeichneSpielerSentry(welt, z, kamera, w.sentries[i], i, t, bild, ohneSchatten);
    }
    for (const JaegerDrohne& d : w.drohnen) {
        zeichneJaegerDrohne(d, drohneOrtJetzt(d, spielzeit), t, bild, ohneSchatten);
    }
    raeumeDrohnenSichtAuf(w, spielzeit);

    // Aufstell-Vorschau: Ring am Boden vor dem eigenen Spieler (grün = Platz frei, rot = kein Platz).
    const SpielerZustand& s = z.spieler;
    if (s.ksGeschuetz.sentryVorschau && !s.tot && !s.amBodenLiegt) {
        const float abstand = welt.werte() ? welt.werte()->killstreaks.sentry.aufstellAbstand : 1.5f;
        const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
        const Vec3 mitte = s.ort + vorn * abstand + Vec3{0.0f, 0.03f, 0.0f};
        const bool frei = s.ksGeschuetz.vorschauFrei;
        const float puls = 0.65f + 0.35f * std::sin(t * 5.0f);
        const unsigned int farbe = skaliereRgb(frei ? 0x3CFF8C : 0xFF4A3A, puls);
        ksLeuchtRing(ohneSchatten, mitte, SENTRY_RADIUS, 0.022f, 14, farbe, t * 0.8f);
        ksLeuchtRing(ohneSchatten, mitte, SENTRY_RADIUS * 0.45f, 0.016f, 8, farbe, -t * 1.2f);
        if (frei) {
            fuegeStrichHinzu(ohneSchatten, mitte, mitte + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f}, 0.012f, skaliereRgb(farbe, 0.7f));
        } else {
            const Vec3 r{vorn.z, 0.0f, -vorn.x};
            fuegeStrichHinzu(ohneSchatten, mitte - r * 0.25f - vorn * 0.25f, mitte + r * 0.25f + vorn * 0.25f, 0.02f, farbe);
            fuegeStrichHinzu(ohneSchatten, mitte + r * 0.25f - vorn * 0.25f, mitte - r * 0.25f + vorn * 0.25f, 0.02f, farbe);
        }
    }
}

void ergaenzeKsGeschuetzLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    const float t = static_cast<float>(zeitBild);
    const KsGeschuetzWelt& w = z.feldKs.geschuetz;
    for (const SpielerSentry& sg : w.sentries) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) return;
        if (sg.muendungsfeuer <= 0.08f) continue;
        PunktLicht l;
        l.ort = sg.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE + 0.05f, 0.0f};
        l.farbe[0] = 3.2f * sg.muendungsfeuer;
        l.farbe[1] = 1.8f * sg.muendungsfeuer;
        l.farbe[2] = 0.45f * sg.muendungsfeuer;
        l.radius = 8.0f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }
    // Rote Drohnen-Leuchten (höchstens zwei Lichter, damit Explosionen und Mündungsfeuer Vorrang behalten)
    int drohnenLichter = 0;
    for (const JaegerDrohne& d : w.drohnen) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER || drohnenLichter >= 2) return;
        if (d.zielGegner < 0) continue;
        const float puls = 0.6f + 0.4f * std::sin(t * 22.0f + static_cast<float>(d.id));
        PunktLicht l;
        l.ort = d.ort;
        l.farbe[0] = 1.6f * puls;
        l.farbe[1] = 0.12f * puls;
        l.farbe[2] = 0.08f * puls;
        l.radius = 3.0f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        ++drohnenLichter;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------------------------------------------------
namespace {
// Ein Balken oben in der Mitte (wie die UAV-Anzeige): Symbol, Text, Füllstand.
void ksBalken(const HudKontext& ctx, const char* symbol, const std::string& text, float anteil, Color farbe) {
    Symbole& sym = symbole();
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const float g = 0.80f * ctx.klein;
    const float symH = std::round(18.0f * m);
    const float pb = 22.0f * m + sym.breite(symbol, symH) + 8.0f * m + ctx.anzeige.textBreite(text, g);
    const float ph = 28.0f * m;
    const float px = mx - 0.5f * pb;
    const float py = ctx.anzeige.obenBelegtBis() + 3.0f * m;
    DrawRectangleRec(Rectangle{px, py, pb, ph}, Color{8, 16, 26, 206});
    DrawRectangleLinesEx(Rectangle{px, py, pb, ph}, 1.0f, mitDeckkraft(farbe, 0.70f));
    float ix = px + 10.0f * m;
    ix += sym.zeichneMitSchatten(symbol, ix, py + 0.5f * (ph - symH) - 1.5f * m, symH, farbe) + 8.0f * m;
    ctx.anzeige.text(text, ix, py + 0.5f * (ph - g) - 1.5f * m, g, farbe);
    DrawRectangleRec(Rectangle{px + 2.0f * m, py + ph - 4.0f * m, (pb - 4.0f * m) * std::clamp(anteil, 0.0f, 1.0f), 3.0f * m},
                     farbe);
    ctx.anzeige.belegeObenBis(py + ph + 4.0f * m);
}
} // namespace

void zeichneHudKsGeschuetz(const HudKontext& ctx) {
    const SpielZustand& z = ctx.z;
    const KsGeschuetzWelt& w = z.feldKs.geschuetz;
    const SpielerSentryWerte* sw = ctx.zusatz.werte ? &ctx.zusatz.werte->killstreaks.sentry : nullptr;
    const Color blau{70, 170, 255, 255};

    // 1. Eigenes Geschütz: Restzeit, Schuss, Zustand
    for (const SpielerSentry& sg : w.sentries) {
        if (!ksEigen(sg.besitzer, ctx.zusatz.koopAktiv, ctx.zusatz.eigenerPlatz)) continue;
        const int schussMax = sw ? std::max(sw->schuss, 1) : 120;
        const float dauer = sw ? std::max(sw->dauer, 1.0f) : 45.0f;
        std::string text;
        float anteil = 1.0f;
        if (sg.aufbauAnteil < 1.0f) {
            text = T("events.ks_geschuetz_aufbau", "GESCHÜTZ BAUT AUF …");
            anteil = sg.aufbauAnteil;
        } else {
            text = Tf("events.ks_geschuetz_panel", "GESCHÜTZ  ·  {0} s  ·  {1} Schuss",
                      {std::to_string(std::max(0, static_cast<int>(std::ceil(sg.rest)))), std::to_string(sg.munition)});
            anteil = std::min(sg.rest / dauer, static_cast<float>(sg.munition) / static_cast<float>(schussMax));
        }
        const float hp = sg.gesundheitMax > 0.0f ? sg.gesundheit / sg.gesundheitMax : 1.0f;
        const Color farbe = hp < 0.35f ? Color{255, 150, 60, 255} : blau;
        ksBalken(ctx, "streak_sentry", text, anteil, farbe);
        break;
    }

    // 2. Eigene Drohnen
    int drohnen = 0, mitZiel = 0;
    for (const JaegerDrohne& d : w.drohnen) {
        if (!ksEigen(d.besitzer, ctx.zusatz.koopAktiv, ctx.zusatz.eigenerPlatz)) continue;
        ++drohnen;
        if (d.zielGegner >= 0) ++mitZiel;
    }
    if (drohnen > 0) {
        const std::string text =
            Tf("events.ks_geschuetz_drohnen_panel", "JÄGER-DROHNEN  ·  {0} in der Luft  ·  {1} mit Ziel",
               {std::to_string(drohnen), std::to_string(mitZiel)});
        ksBalken(ctx, "streak_drohnen", text, static_cast<float>(drohnen) / 3.0f, Color{255, 96, 80, 255});
    }

    // 3. Aufstell-Modus (erst nach Auswahl der Geschütz-Killserie, wie Mörser/Napalm) & kurze Fehler-Hinweise.
    const SpielerZustand& s = z.spieler;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet) return;
    const float m = ctx.m;
    const float mx = 0.5f * static_cast<float>(ctx.breite);
    const Color gruen{70, 248, 148, 255};
    const Color warnRot{255, 110, 90, 255};

    // Temporäre Fehler-Hinweise (auch außerhalb des Aufstell-Modus, z. B. „Dein Geschütz arbeitet noch“).
    std::string hinweis;
    Color farbe = WHITE;
    switch (s.ksGeschuetz.hinweis) {
    case KS_GESCHUETZ_HINWEIS_KEIN_PLATZ:
        hinweis = T("events.ks_geschuetz_kein_platz", "Kein Platz für das Geschütz – such eine freie Stelle");
        farbe = warnRot;
        break;
    case KS_GESCHUETZ_HINWEIS_STEHT_NOCH:
        hinweis = T("events.ks_geschuetz_steht_noch", "Dein Geschütz arbeitet noch");
        farbe = Color{255, 196, 90, 255};
        break;
    case KS_GESCHUETZ_HINWEIS_LUFTRAUM_VOLL:
        hinweis = T("events.ks_geschuetz_luftraum_voll", "Zu viele Drohnen in der Luft – gleich noch mal");
        farbe = Color{255, 196, 90, 255};
        break;
    default:
        break;
    }
    if (hinweis.empty() && s.ksGeschuetz.sentryVorschau && !s.ksGeschuetz.vorschauFrei) {
        hinweis = T("events.ks_geschuetz_vorschau_blockiert", "Hier ist kein Platz für das Geschütz");
        farbe = warnRot;
    }
    if (!hinweis.empty()) {
        const float gh = 0.84f * ctx.klein;
        const float tw = ctx.anzeige.textBreite(hinweis, gh);
        const float bw = tw + 22.0f * m;
        const float bh = 28.0f * m;
        const float y = 0.5f * static_cast<float>(ctx.hoehe) - 68.0f * m;
        DrawRectangleRec(Rectangle{mx - 0.5f * bw, y, bw, bh}, Color{24, 12, 10, 215});
        DrawRectangleLinesEx(Rectangle{mx - 0.5f * bw, y, bw, bh}, 1.3f, mitDeckkraft(farbe, 0.80f));
        ctx.anzeige.text(hinweis, mx - 0.5f * tw, y + 0.5f * (bh - gh), gh, farbe);
    }

    // Im Aufstell-Modus: Bedien-Leiste unten mittig ([LMB] Aufstellen · [RMB] Abbrechen), wie bei Mörser/Napalm.
    if (s.ksGeschuetz.sentryVorschau) {
        auto tasteText = [&](Aktion ak, const char* ersatz) {
            const int code = ctx.zusatz.einstellungen ? ctx.zusatz.einstellungen->tasten[static_cast<std::size_t>(ak)]
                                                      : standardTaste(ak);
            const std::string kurz = tasteKurzName(code);
            return kurz.empty() ? std::string(ersatz) : kurz;
        };
        const std::string tFeuern = tasteText(Aktion::Feuern, "LMB");
        const std::string tAbbrechen = tasteText(Aktion::Zielen, "RMB");
        const std::string bedien =
            Tf("events.ks_geschuetz_bedien", "[{0}] Aufstellen  ·  [{1}] Abbrechen", {tFeuern, tAbbrechen});
        Symbole& sym = symbole();
        const float gb = 0.86f * ctx.klein;
        const float symH = std::round(20.0f * m);
        const float tw = ctx.anzeige.textBreite(bedien, gb);
        const float bw = 26.0f * m + sym.breite("streak_sentry", symH) + 10.0f * m + tw;
        const float bh = 34.0f * m;
        const float rand = 26.0f * m;
        const float bx = mx - 0.5f * bw;
        // Oberhalb von [B] Werkbank / Bedienungshinweis (H - 140*m) und C4-Hinweis (H - 146*m), gleiche Höhe wie Mörser/Napalm mit C4.
        const float by = static_cast<float>(ctx.hoehe) - rand - 162.0f * m;
        const Color rahmen = s.ksGeschuetz.vorschauFrei ? gruen : warnRot;
        ctx.anzeige.zeichneRundRechteckAA(Rectangle{bx, by, bw, bh}, 0.25f, 1.6f * m, Color{10, 18, 16, 212},
                                          mitDeckkraft(rahmen, 0.85f));
        float ix = bx + 11.0f * m;
        ix += sym.zeichneMitSchatten("streak_sentry", ix, by + 0.5f * (bh - symH), symH, rahmen) + 10.0f * m;
        ctx.anzeige.text(bedien, ix, by + 0.5f * (bh - gb), gb, WHITE);
    }
}

bool ksGeschuetzHudAktiv(KillstreakArt art, const HudKontext& ctx) {
    const KsGeschuetzWelt& w = ctx.z.feldKs.geschuetz;
    const auto eigen = [&](std::int8_t besitzer) { return !ctx.zusatz.koopAktiv || besitzer == ctx.zusatz.eigenerPlatz; };
    if (art == KillstreakArt::SpielerSentry) {
        for (const SpielerSentry& s : w.sentries) {
            if (eigen(s.besitzer)) return true;
        }
    }
    if (art == KillstreakArt::JaegerDrohnen) {
        for (const JaegerDrohne& d : w.drohnen) {
            if (eigen(d.besitzer)) return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ton: synthetische Klänge (44,1 kHz) und Ereignis-Zuordnung
// ---------------------------------------------------------------------------------------------------------------------
namespace {
constexpr double KS_PI = 3.14159265358979323846;

} // namespace

bool erzeugeTrackKlangKsGeschuetz(Klang klang, TonPcm& aus) {
    constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
    aus.kanaele = 1;
    LcgRauschen rausch(0x5E7A1C3Du);
    auto puffer = [&](double dauer) {
        aus.daten.assign(static_cast<std::size_t>(dauer * RATE), 0.0f);
        return static_cast<int>(aus.daten.size());
    };
    switch (klang) {
    case Klang::SpielerSentryAufbau: {
        // Aufklappen: zwei Servo-Surren (steigend) + drei metallische Einrast-Klacks + kurzer Bereit-Piepser.
        constexpr double DAUER = 1.25;
        const int n = puffer(DAUER);
        double ph = 0.0, tp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double servoF = (t < 0.55) ? 180.0 + 260.0 * t / 0.55 : 240.0 + 180.0 * (t - 0.55) / 0.5;
            ph += 2.0 * KS_PI * servoF / RATE;
            const double servo = (t < 1.05 ? 0.32 : 0.0) * (std::sin(ph) + 0.4 * std::sin(3.0 * ph)) *
                                 (0.7 + 0.3 * std::sin(2.0 * KS_PI * 31.0 * t));
            const double r = rausch.naechstes();
            tp += 0.35 * (r - tp);
            double klack = 0.0;
            for (double k : {0.18, 0.52, 0.98}) {
                if (t >= k && t < k + 0.06) {
                    const double tk = t - k;
                    klack += std::exp(-tk * 90.0) * (0.8 * tp + 0.6 * std::sin(2.0 * KS_PI * 1850.0 * tk));
                }
            }
            const double piep = (t > 1.08 && t < 1.2) ? 0.35 * std::sin(2.0 * KS_PI * 1480.0 * t) : 0.0;
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(servo + klack + piep) * einAus(t, DAUER, 0.01, 0.05));
        }
        normalisiere(aus.daten, 0.85f);
        return true;
    }
    case Klang::SpielerSentrySchuss: {
        // Kurzer, trockener Gewehrschuss (heller als das Techniker-Geschütz): Knall + Mechanik-Klack.
        constexpr double DAUER = 0.22;
        const int n = puffer(DAUER);
        double tp = 0.0, tp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstes();
            tp += 0.55 * (r - tp);
            tp2 += 0.08 * (r - tp2);
            const double knall = std::exp(-t * 55.0) * (0.9 * tp + 1.4 * tp2) + 0.5 * std::exp(-t * 30.0) *
                                                                                    std::sin(2.0 * KS_PI * 95.0 * t);
            const double mech = (t > 0.035 && t < 0.07) ? 0.25 * std::exp(-(t - 0.035) * 120.0) *
                                                              std::sin(2.0 * KS_PI * 2300.0 * t)
                                                        : 0.0;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.6 * (knall + mech)) *
                                                                        einAus(t, DAUER, 0.0005, 0.06));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }
    case Klang::SpielerSentryKaputt: {
        // Funkensprühen + abfallendes Servo-Jaulen + metallisches Scheppern.
        constexpr double DAUER = 1.1;
        const int n = puffer(DAUER);
        double ph = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 520.0 * std::exp(-t * 2.6) + 60.0;
            ph += 2.0 * KS_PI * f / RATE;
            const double jaul = 0.45 * std::sin(ph) * std::exp(-t * 1.8);
            const double r = rausch.naechstes();
            const double funken = (std::fmod(t * 23.0, 1.0) < 0.35 ? 0.5 : 0.08) * r * std::exp(-t * 2.2);
            const double schepper = 0.6 * std::exp(-t * 14.0) *
                                    (std::sin(2.0 * KS_PI * 410.0 * t) + 0.7 * std::sin(2.0 * KS_PI * 1170.0 * t));
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(jaul + funken + schepper) * einAus(t, DAUER, 0.002, 0.2));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }
    case Klang::JaegerDrohneStart: {
        // Rotoren drehen hoch: steigendes Summen mit Luftrauschen.
        constexpr double DAUER = 0.6;
        const int n = puffer(DAUER);
        double ph = 0.0, tp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 110.0 + 210.0 * (1.0 - std::exp(-t * 6.0));
            ph += 2.0 * KS_PI * f / RATE;
            const double saege = 2.0 * (ph / (2.0 * KS_PI) - std::floor(ph / (2.0 * KS_PI) + 0.5));
            const double r = rausch.naechstes();
            tp += 0.12 * (r - tp);
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(
                (0.55 * saege + 0.25 * std::sin(2.0 * ph) + 0.5 * tp) * std::min(t / 0.08, 1.0) * einAus(t, DAUER, 0.0, 0.2));
        }
        normalisiere(aus.daten, 0.75f);
        return true;
    }
    case Klang::JaegerDrohneSurren: {
        // Propeller-Summen (0,55 s, nahtlos genug, um es alle 0,5 s neu zu starten).
        constexpr double DAUER = 0.55;
        const int n = puffer(DAUER);
        double ph = 0.0, tp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 318.0 + 6.0 * std::sin(2.0 * KS_PI * 7.0 * t);
            ph += 2.0 * KS_PI * f / RATE;
            const double saege = 2.0 * (ph / (2.0 * KS_PI) - std::floor(ph / (2.0 * KS_PI) + 0.5));
            const double r = rausch.naechstes();
            tp += 0.1 * (r - tp);
            const double schlag = 0.75 + 0.25 * std::sin(2.0 * KS_PI * 4.0 * 318.0 / 50.0 * t);
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(
                (0.5 * saege + 0.2 * std::sin(2.0 * ph) + 0.3 * tp) * schlag * einAus(t, DAUER, 0.05, 0.08));
        }
        normalisiere(aus.daten, 0.6f);
        return true;
    }
    case Klang::JaegerDrohneExplosion: {
        // Heller, harter Knall (die große Explosion spielt zusätzlich Klang::Explosion).
        constexpr double DAUER = 0.7;
        const int n = puffer(DAUER);
        double tp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstes();
            tp += 0.3 * (r - tp);
            const double knall = std::exp(-t * 18.0) * (0.9 * tp + 0.5 * r) +
                                 0.7 * std::exp(-t * 9.0) * std::sin(2.0 * KS_PI * (70.0 - 30.0 * t) * t);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.8 * knall) * einAus(t, DAUER, 0.0005, 0.25));
        }
        normalisiere(aus.daten, 0.95f);
        return true;
    }
    default:
        return false;
    }
}

bool spieleTrackEreignisKsGeschuetz(const Ereignis& e, const TonEreignisKontext& ctx) {
    switch (e.art) {
    case EreignisArt::SpielerSentryAufbau:
        ctx.ton.spiele(Klang::SpielerSentryAufbau, &e.ort, 1.0f, ctx.tonhoehe(0.03f), 0.0f, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SpielerSentrySchuss:
        ctx.ton.spiele(Klang::SpielerSentrySchuss, &e.ort, 0.95f, ctx.tonhoehe(0.05f), e.verzoegerung,
                       ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SpielerSentryKaputt:
        // wert 1 = zerstört (laut), 2 = leer/abgelaufen (leiser, tiefer: fährt herunter)
        ctx.ton.spiele(Klang::SpielerSentryKaputt, &e.ort, e.wert == 1 ? 1.0f : 0.6f, e.wert == 1 ? 1.0f : 0.7f, 0.0f,
                       ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::SpielerSentryZiel:
        // nur der Besitzer bekommt es: kurzer Erfassungs-Piepser
        ctx.ton.spiele(Klang::Umschalten, nullptr, 0.35f, 1.75f);
        return true;
    case EreignisArt::JaegerDrohneStart:
        ctx.ton.spiele(Klang::JaegerDrohneStart, &e.ort, 0.9f, ctx.tonhoehe(0.06f), 0.0f, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::JaegerDrohneZiel:
        // staerke 0 = Propeller-Summen (alle hören es räumlich), 1 = Ziel erfasst (nur der Besitzer, Piepser)
        if (e.staerke >= 0.99f) {
            ctx.ton.spiele(Klang::Umschalten, nullptr, 0.4f, 2.1f);
        } else {
            ctx.ton.spiele(Klang::JaegerDrohneSurren, &e.ort, 0.8f, 0.97f + 0.06f * static_cast<float>((e.wert & 3)) / 3.0f,
                           0.0f, ctx.verdeckt(e.ort));
        }
        return true;
    case EreignisArt::JaegerDrohneExplosion:
        ctx.ton.spiele(Klang::JaegerDrohneExplosion, &e.ort, 1.0f, ctx.tonhoehe(0.06f), 0.0f, ctx.verdeckt(e.ort));
        return true;
    default:
        return false;
    }
}

} // namespace milly
