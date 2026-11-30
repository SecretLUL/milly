// Boss-Offensive Phase 1: 3D-Modelle, Animationen & VFX für Pyromane, Phantom und Techniker/Pionier.
// Alle Schwachstellen-Geometrien (Pyromane-Rückentank, Techniker-Schutz-Drohne, Sentry-Maße) stammen
// direkt aus kern/figuren.h & kern/spielzustand.h, damit Trefferzonen und 3D-Aussehen exakt übereinstimmen.
#include "darstellung/farbe.h"
#include "darstellung/szene_extras.h"

#include "kern/figuren.h"
#include "kern/mathe.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

void fuegeRohrZwischenHinzu(std::vector<Instanz>& ziel, Vec3 von, Vec3 bis, float durchmesser, unsigned int farbe,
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

void fuegeLaserPunkt(std::vector<Instanz>& ziel, Vec3 punkt, Vec3 richtung, float abstandKamera, unsigned int aussen,
                     unsigned int kern, float skala = 1.0f) {
    const float g = std::clamp(0.0028f * abstandKamera, 0.012f, 0.16f) * skala;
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

void fuegeLeuchtRing(std::vector<Instanz>& ziel, Vec3 mitte, float radius, float dicke, int segmente, unsigned int farbe,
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

float strahlClippeAnWelt(const Welt& welt, Vec3 start, Vec3 dir, float maxLen) {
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

} // namespace

// -----------------------------------------------------------------------------
// 1. Pyromane: 3D-Gegner-Flammenwerfer (M2-Wand-Prop) & Rückentank (Weakspot)
// -----------------------------------------------------------------------------
void zeichnePyroFlammenwerferProp(std::vector<Instanz>& instanzen, std::vector<Instanz>* ohneSchatten, const Mat4& rahmen,
                                  bool tankIntakt, bool flammeAktiv, float ausblendung, double spielzeit) {
    auto teil = [&](const Mat4& lokal, unsigned int farbe, InstanzArt art = InstanzArt::WaffenStahl,
                    Form form = Form::Fase) {
        if (ausblendung > 0.0f) {
            instanzen.push_back(macheInstanzAusgeblendet(rahmen * lokal, farbe, ausblendung, form));
        } else {
            instanzen.push_back(macheInstanz(rahmen * lokal, farbe, art, form));
        }
    };

    const unsigned int rohrFarbe = tankIntakt ? 0x26292E : 0x1A1817;
    const unsigned int olivGehaeuse = tankIntakt ? 0x4A523B : 0x262421;
    const unsigned int messing = tankIntakt ? 0xB8943C : 0x4A3F2B;
    const unsigned int duessenMetall = tankIntakt ? 0x4D4A44 : 0x221F1D;

    // 1. Hinterer Schlauchstutzen + Messing-Kupplung (wie M2-Referenzbild)
    teil(verschiebung({0.0f, 0.0f, -0.40f}) * drehungX(0.5f * PI) * skalierung({0.036f, 0.08f, 0.036f}), 0x1A1B1D,
         InstanzArt::WaffenPolymer, Form::Zylinder);
    teil(verschiebung({0.0f, 0.0f, -0.34f}) * drehungX(0.5f * PI) * skalierung({0.050f, 0.038f, 0.050f}), messing,
         InstanzArt::Gold, Form::Zylinder);
    // Hinterer senkrechter geriffelter Sicherheitsgriff + Druckhebel
    teil(verschiebung({0.0f, -0.015f, -0.27f}) * skalierung({0.044f, 0.052f, 0.075f}), olivGehaeuse);
    teil(verschiebung({0.0f, -0.105f, -0.275f}) * drehungX(0.14f) * skalierung({0.036f, 0.145f, 0.042f}), 0x151618,
         InstanzArt::WaffenPolymer);
    teil(verschiebung({0.0f, -0.100f, -0.242f}) * drehungX(0.14f) * skalierung({0.014f, 0.115f, 0.016f}), 0x35383E);

    // 2. Langes M2-Zentralrohr mit vorderer Messing-Verschraubung
    teil(verschiebung({0.0f, 0.0f, -0.19f}) * drehungX(0.5f * PI) * skalierung({0.042f, 0.032f, 0.042f}), messing,
         InstanzArt::Gold, Form::Zylinder);
    teil(verschiebung({0.0f, 0.0f, -0.01f}) * drehungX(0.5f * PI) * skalierung({0.026f, 0.36f, 0.026f}), rohrFarbe,
         InstanzArt::WaffenStahl, Form::Zylinder);

    // 3. Vorderes Zünd-Gehäuse mit angewinkeltem Pistolengriff, Abzugsbügel & roter Sicherung
    teil(verschiebung({0.0f, -0.008f, 0.21f}) * skalierung({0.050f, 0.068f, 0.17f}), olivGehaeuse);
    teil(verschiebung({0.0f, -0.008f, 0.21f}) * skalierung({0.054f, 0.022f, 0.12f}), 0xD89E1C, InstanzArt::Normal); // gelber Streifen
    teil(verschiebung({0.0f, -0.095f, 0.165f}) * drehungX(-0.24f) * skalierung({0.036f, 0.140f, 0.046f}), 0x3A3328,
         InstanzArt::WaffenPolymer);
    // Abzugsbügel + roter Sicherungsknopf
    teil(verschiebung({0.0f, -0.062f, 0.235f}) * skalierung({0.018f, 0.038f, 0.056f}), 0x1B1D20);
    teil(verschiebung({0.0f, -0.045f, 0.275f}) * skalierung({0.022f, 0.014f, 0.020f}), 0xD4241A, InstanzArt::Normal);

    // 4. Markante M2-Zünddüse vorne: dicker Flansch + belüfteter Zylinder + konischer Düsentrichter
    teil(verschiebung({0.0f, 0.0f, 0.32f}) * drehungX(0.5f * PI) * skalierung({0.092f, 0.040f, 0.092f}), duessenMetall,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(verschiebung({0.0f, 0.0f, 0.38f}) * drehungX(0.5f * PI) * skalierung({0.082f, 0.095f, 0.082f}), duessenMetall,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(verschiebung({0.0f, 0.0f, 0.455f}) * drehungX(0.5f * PI) * skalierung({0.078f, 0.072f, 0.078f}), 0x35312D,
         InstanzArt::WaffenStahl, Form::Kegelstumpf);

    // 5. Zündflamme (Pilotflamme) an der Mündung, solange der Rückentank intakt ist
    if (ausblendung <= 0.0f && tankIntakt) {
        const float t = static_cast<float>(spielzeit);
        const float flack = 0.85f + 0.22f * std::sin(t * 28.0f + rahmen.m[12] * 3.0f);
        std::vector<Instanz>& ziel = ohneSchatten ? *ohneSchatten : instanzen;
        const float scale = flammeAktiv ? 1.85f : 1.0f;
        ziel.push_back(macheInstanz(rahmen * verschiebung({0.0f, 0.0f, 0.515f}) * drehungX(0.5f * PI) *
                                        skalierung({0.044f * flack * scale, 0.095f * flack * scale, 0.044f * flack * scale}),
                                    flammeAktiv ? 0xFF8C1A : 0xFFA428, InstanzArt::Leuchtend, Form::Kegel));
        ziel.push_back(macheInstanz(rahmen * verschiebung({0.0f, 0.0f, 0.500f}) * drehungX(0.5f * PI) *
                                        skalierung({0.022f * flack * scale, 0.055f * flack * scale, 0.022f * flack * scale}),
                                    0xFFF0B0, InstanzArt::Leuchtend, Form::Kegel));
    }
}

void fuegePyroTankHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten, const SoldatZustand& soldat,
                        const FigurPose& pose, double spielzeit) {
    const PyroTankGeometrie tg = berechnePyroTank(soldat.figur);
    const Vec3 dim = oBBGroesseVon(tg.quader); // exakt (0.40, 0.58, 0.26) aus kern/figuren.cpp
    const Mat4& r = tg.rahmen;
    const float blitz = soldat.trefferBlitz;
    const float t = static_cast<float>(spielzeit);

    auto warm = [&](const Mat4& m, unsigned int farbe, Form form = Form::Fase) {
        welt.push_back(macheInstanz(m, helleAuf(farbe, 0.50f * blitz), InstanzArt::Warm, form));
    };

    if (soldat.tankIntakt) {
        // Exklusiv beim Pyromane-Boss: großer, leuchtend orange-roter M2-Dreizylinder-Drucktank als klare Schwachstelle!
        const float puls = soldat.flammeAktiv ? (0.86f + 0.14f * std::sin(t * 16.0f)) : (0.90f + 0.10f * std::sin(t * 5.0f));
        const unsigned int tankRot = helleAuf(0xEE3610, 0.40f * blitz);
        const unsigned int tankOrange = helleAuf(0xFF5A16, 0.40f * blitz);
        const unsigned int tankLeucht = skaliereRgb(0xFF6A18, puls);

        // Stabiler dunkler M2-Tragerahmen hinter dem Rücken
        warm(r * verschiebung({0.0f, 0.0f, 0.34f * dim.z}) * skalierung({0.88f * dim.x, 0.90f * dim.y, 0.16f * dim.z}),
             0x1E2024, Form::Fase);
        warm(r * verschiebung({0.0f, -0.46f * dim.y, 0.0f}) * skalierung({0.94f * dim.x, 0.07f * dim.y, 0.80f * dim.z}),
             0x25282C, Form::Fase);
        warm(r * verschiebung({0.0f, 0.44f * dim.y, 0.08f * dim.z}) * skalierung({0.84f * dim.x, 0.06f * dim.y, 0.45f * dim.z}),
             0x25282C, Form::Fase);

        // Zwei große vertikale orange-rote Haupt-Kraftstoffzylinder links & rechts (exakt in OBB dim.x / dim.y / dim.z!)
        const float zylD = 0.46f * dim.x; // ~0.184 m Durchmesser
        const float zylH = 0.86f * dim.y; // ~0.50 m Höhe
        for (float seite : {-0.26f * dim.x, 0.26f * dim.x}) {
            warm(r * verschiebung({seite, 0.02f * dim.y, -0.02f * dim.z}) * skalierung({zylD, zylH, zylD}), tankRot,
                 Form::Zylinder);
            // Obere & untere abgerundete Kappen + Messing-Ventilkappe oben
            warm(r * verschiebung({seite, 0.45f * dim.y, -0.02f * dim.z}) *
                     skalierung({zylD * 0.84f, 0.09f * dim.y, zylD * 0.84f}),
                 tankOrange, Form::Kegelstumpf);
            warm(r * verschiebung({seite, 0.51f * dim.y, -0.02f * dim.z}) *
                     skalierung({0.055f, 0.040f, 0.055f}),
                 0xC49C3A, Form::Zylinder);
            // Schwarzes Halteband + leuchtender orange-roter Druckstreifen (sofort sichtbar als Schwachstelle!)
            warm(r * verschiebung({seite, 0.02f * dim.y, -0.02f * dim.z}) *
                     skalierung({zylD + 0.012f, 0.045f, zylD + 0.012f}),
                 0x191B1E, Form::Zylinder);
            ohneSchatten.push_back(macheInstanz(
                r * verschiebung({seite, 0.16f * dim.y, -0.02f * dim.z}) *
                    skalierung({zylD + 0.014f, 0.055f, zylD + 0.014f}),
                tankLeucht, InstanzArt::Leuchtend, Form::Zylinder));
            ohneSchatten.push_back(macheInstanz(
                r * verschiebung({seite, -0.14f * dim.y, -0.02f * dim.z}) *
                    skalierung({zylD + 0.014f, 0.048f, zylD + 0.014f}),
                0xFFAA22, InstanzArt::Leuchtend, Form::Zylinder));
        }

        // Mittlere kleinere Druckflasche (klassische M2-Mittelpatrone, nach hinten herausragend & glühend markiert)
        const float druckD = 0.36f * dim.x;
        warm(r * verschiebung({0.0f, 0.08f * dim.y, -0.26f * dim.z}) * skalierung({druckD, 0.58f * dim.y, druckD}),
             tankOrange, Form::Zylinder);
        warm(r * verschiebung({0.0f, 0.38f * dim.y, -0.26f * dim.z}) *
                 skalierung({druckD * 0.85f, 0.09f * dim.y, druckD * 0.85f}),
             0xFF7020, Form::Kegelstumpf);
        // Glühender Kern-Indikator hinten auf der Mittelflasche
        ohneSchatten.push_back(macheInstanz(
            r * verschiebung({0.0f, 0.08f * dim.y, -0.47f * dim.z}) * skalierung({0.095f, 0.16f, 0.032f}),
            skaliereRgb(0xFF4210, puls), InstanzArt::Leuchtend, Form::Fase));
        ohneSchatten.push_back(macheInstanz(
            r * verschiebung({0.0f, 0.08f * dim.y, -0.49f * dim.z}) * skalierung({0.052f, 0.11f, 0.022f}),
            0xFFD860, InstanzArt::Leuchtend, Form::Fase));

        // Messing-Ventilblock unten + flexibler schwarzer Brennstoffschlauch rechts zur Flammenwerfer-Waffe
        warm(r * verschiebung({0.0f, -0.32f * dim.y, -0.24f * dim.z}) * skalierung({0.14f, 0.09f, 0.09f}), 0xC49A36,
             Form::Fase);
        const Vec3 tankAnschluss = transformierePunkt(r, {-0.14f, -0.22f, -0.06f});
        const Mat4& waffe = pose[static_cast<std::size_t>(TeilArt::Waffe)].welt;
        const Vec3 sx{waffe.m[0], waffe.m[1], waffe.m[2]};
        const Vec3 sy{waffe.m[4], waffe.m[5], waffe.m[6]};
        const Vec3 sz{waffe.m[8], waffe.m[9], waffe.m[10]};
        const Mat4 waffenRahmen = waffe * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f),
                                                      1.0f / std::max(laenge(sy), 1.0e-4f),
                                                      1.0f / std::max(laenge(sz), 1.0e-4f)});
        const Vec3 waffeAnschluss = transformierePunkt(waffenRahmen, {0.0f, 0.0f, -0.42f});
        const Vec3 schlaufeMitte = transformierePunkt(r, {-0.30f, -0.30f, 0.16f});
        fuegeRohrZwischenHinzu(welt, tankAnschluss, schlaufeMitte, 0.034f, 0x17181B, InstanzArt::Warm);
        fuegeRohrZwischenHinzu(welt, schlaufeMitte, waffeAnschluss, 0.032f, 0x17181B, InstanzArt::Warm);
    } else {
        // Zerstörter Tank: abgesprengter, verkohlter Rahmen mit aufgerissenen dunklen Stümpfen & glimmender Restglut
        warm(r * verschiebung({0.0f, 0.0f, 0.32f * dim.z}) * skalierung({0.84f * dim.x, 0.84f * dim.y, 0.14f * dim.z}),
             0x1A1817, Form::Fase);
        warm(r * verschiebung({-0.25f * dim.x, -0.22f * dim.y, -0.02f * dim.z}) * drehungZ(0.24f) *
                 skalierung({0.14f, 0.20f, 0.14f}),
             0x221E1C, Form::Zylinder);
        warm(r * verschiebung({0.24f * dim.x, -0.18f * dim.y, -0.04f * dim.z}) * drehungZ(-0.30f) *
                 skalierung({0.13f, 0.24f, 0.13f}),
             0x1E1B19, Form::Zylinder);
        warm(r * verschiebung({0.04f * dim.x, -0.30f * dim.y, -0.10f * dim.z}) * drehungX(0.35f) *
                 skalierung({0.10f, 0.16f, 0.10f}),
             0x2C2420, Form::Keil);
        // Schwach pulsierende Restglut im zerfetzten Ventilblock
        const float glut = 0.55f + 0.45f * std::sin(t * 7.5f + tg.mitte.x);
        ohneSchatten.push_back(macheInstanz(
            r * verschiebung({0.0f, -0.18f * dim.y, -0.10f * dim.z}) * skalierung({0.12f, 0.09f, 0.08f}),
            skaliereRgb(0xFF4210, glut), InstanzArt::Leuchtend, Form::Fase));
    }
}

// -----------------------------------------------------------------------------
// 2. Phantom: Katana (Rücken-Scheide vs. gezogene Klinge + Slash-Spur), 4-Klingen-Shuriken & Teleport-VFX
// -----------------------------------------------------------------------------
void zeichneShuriken(std::vector<Instanz>& ziel, std::vector<Instanz>* ohneSchatten, const Mat4& basis, float radius,
                     bool imFlug, float ausblendung) {
    const float r = std::max(radius, 0.02f);
    const float h = r * 0.145f; // Grunddicke; jede Schicht nutzt eigene Y-Dicke gegen Z-Fighting

    auto teil = [&](const Mat4& lokal, unsigned int farbe, InstanzArt art, Form form = Form::Fase) {
        if (ausblendung > 0.0f) {
            ziel.push_back(macheInstanzAusgeblendet(basis * lokal, farbe, ausblendung, form));
        } else {
            ziel.push_back(macheInstanz(basis * lokal, farbe, art, form));
        }
    };

    // 1. Echtes offenes rundes Mittelloch mit poliertem Silber-Innenring + dunklem geschmiedetem Nabenring (8 Segmente)
    constexpr int RING_SEGS = 8;
    for (int k = 0; k < RING_SEGS; ++k) {
        const float w = static_cast<float>(k) * (2.0f * PI / static_cast<float>(RING_SEGS));
        const Mat4 segRot = drehungY(w);
        // Innerer blank geschliffener Ring um das offene Loch (r ≈ 0.165*r)
        teil(segRot * verschiebung({0.0f, 0.0f, r * 0.165f}) * skalierung({r * 0.145f, h * 1.18f, r * 0.055f}),
             0xDCE4EE, InstanzArt::WaffenBlank, Form::Fase);
        // Äußerer dunkler gehämmerter Nabenkragen (r ≈ 0.235*r)
        teil(segRot * verschiebung({0.0f, 0.0f, r * 0.235f}) * skalierung({r * 0.21f, h * 1.02f, r * 0.095f}),
             0x232831, InstanzArt::WaffenStahl, Form::Fase);
    }

    // 2. 4 symmetrische, im Uhrzeigersinn geschwungene Sichel-Klingen exakt nach Referenzbild
    //    (dunkler geschmiedeter Kern + helle polierte Außen-Schneide + konkave Innenkerbe + Nadelspitze)
    for (int b = 0; b < 4; ++b) {
        const Mat4 arm = drehungY(static_cast<float>(b) * (0.5f * PI));

        // --- Dunkler geschmiedeter Stahlkern (Dicke 0.94*h) ---
        // Wurzel-Übergang von der Nabe in die Klinge
        teil(arm * verschiebung({r * 0.06f, 0.0f, r * 0.34f}) * drehungY(-0.18f) *
                 skalierung({r * 0.22f, h * 0.94f, r * 0.22f}),
             0x262C36, InstanzArt::WaffenStahl, Form::Fase);
        // Geschwungenes Mittelblatt (schwingt im Uhrzeigersinn nach -X/+Z)
        teil(arm * verschiebung({-r * 0.02f, 0.0f, r * 0.56f}) * drehungY(-0.46f) *
                 skalierung({r * 0.20f, h * 0.90f, r * 0.26f}),
             0x2B323D, InstanzArt::WaffenStahl, Form::Fase);
        // Verjüngter dunkler Klingenkern vor der Spitze (Keil flach in XZ)
        teil(arm * verschiebung({-r * 0.17f, 0.0f, r * 0.77f}) * drehungY(-0.78f + PI) * drehungZ(-0.5f * PI) *
                 skalierung({h * 0.84f, r * 0.15f, r * 0.26f}),
             0x2F3743, InstanzArt::WaffenStahl, Form::Keil);

        // --- Polierte silberne Außen-Schneide (Dicke 0.64*h -> 0 Z-Fighting!) ---
        // Unterer konvexer Außenbogen
        teil(arm * verschiebung({r * 0.145f, 0.0f, r * 0.39f}) * drehungY(-0.24f) *
                 skalierung({r * 0.11f, h * 0.64f, r * 0.26f}),
             0xDCE4EE, InstanzArt::WaffenBlank, Form::Fase);
        // Mittlerer Außen-Schliff
        teil(arm * verschiebung({r * 0.045f, 0.0f, r * 0.62f}) * drehungY(-0.54f) *
                 skalierung({r * 0.105f, h * 0.60f, r * 0.28f}),
             0xE6EEF7, InstanzArt::WaffenBlank, Form::Fase);
        // Messerscharfe Außen-Nadelspitze bis exakt r = 1.00*r
        teil(arm * verschiebung({-r * 0.21f, 0.0f, r * 0.85f}) * drehungY(-0.88f + PI) * drehungZ(-0.5f * PI) *
                 skalierung({h * 0.52f, r * 0.145f, r * 0.30f}),
             0xF0F6FC, InstanzArt::WaffenBlank, Form::Keil);

        // --- Konkaver Innen-Schliff & kleiner Widerhaken/Absatz auf der Klingenseite ---
        teil(arm * verschiebung({-r * 0.12f, 0.0f, r * 0.49f}) * drehungY(-0.34f + PI) * drehungZ(-0.5f * PI) *
                 skalierung({h * 0.56f, r * 0.11f, r * 0.20f}),
             0xB8C5D4, InstanzArt::WaffenBlank, Form::Keil);

        // --- Subtiler Flug-Glanz an den Spitzen im Wurf ---
        if (imFlug && ausblendung <= 0.0f) {
            std::vector<Instanz>& leuchtZiel = ohneSchatten ? *ohneSchatten : ziel;
            leuchtZiel.push_back(macheInstanz(
                basis * arm * verschiebung({-r * 0.27f, 0.0f, r * 0.90f}) * drehungY(-0.92f) *
                    skalierung({r * 0.045f, h * 0.42f, r * 0.18f}),
                0x8CF4FF, InstanzArt::Leuchtend, Form::Fase));
        }
    }
}

void zeichneKatana(std::vector<Instanz>& ziel, std::vector<Instanz>* ohneSchatten, const Mat4& griffBasis,
                   bool aktivLeuchtend, float ausblendung) {
    auto teil = [&](const Mat4& lokal, unsigned int farbe, InstanzArt art = InstanzArt::WaffenStahl,
                    Form form = Form::Fase) {
        if (ausblendung > 0.0f) {
            ziel.push_back(macheInstanzAusgeblendet(griffBasis * lokal, farbe, ausblendung, form));
        } else {
            ziel.push_back(macheInstanz(griffBasis * lokal, farbe, art, form));
        }
    };

    // Lokalraum: Griff bei (0,0,0), Klinge ragt nach +Z (~0,95 m Gesamtlänge), Schneide -Y, Rücken +Y
    // 1. Umwickelter Tsuka-Griff (dunkles Schwarz mit Rauten-Akzenten) + Kashira-Knauf
    teil(verschiebung({0.0f, 0.0f, -0.11f}) * skalierung({0.026f, 0.036f, 0.24f}), 0x16181D, InstanzArt::WaffenPolymer);
    for (int i = 0; i < 5; ++i) {
        const float z = -0.20f + 0.042f * static_cast<float>(i);
        teil(verschiebung({0.0f, 0.0f, z}) * skalierung({0.030f, 0.040f, 0.016f}), 0x24343D, InstanzArt::WaffenPolymer);
    }
    teil(verschiebung({0.0f, 0.0f, -0.235f}) * skalierung({0.030f, 0.040f, 0.022f}), 0x3A404A, InstanzArt::WaffenStahl);

    // 2. Tsuba (Handschutz-Scheibe) + Habaki (Klingenkragen)
    teil(verschiebung({0.0f, 0.0f, 0.018f}) * drehungX(0.5f * PI) * skalierung({0.068f, 0.012f, 0.078f}), 0x2B303A,
         InstanzArt::WaffenStahl, Form::Zylinder);
    teil(verschiebung({0.0f, 0.0f, 0.042f}) * skalierung({0.018f, 0.034f, 0.034f}), 0xB89844, InstanzArt::Gold);

    // 3. Geschwungene zweistufige Katana-Klinge (scharfe Stahl-Silhouette)
    teil(verschiebung({0.0f, 0.002f, 0.27f}) * skalierung({0.008f, 0.030f, 0.44f}), 0xCDD6E0, InstanzArt::WaffenBlank);
    teil(verschiebung({0.0f, 0.012f, 0.65f}) * drehungX(-0.045f) * skalierung({0.007f, 0.026f, 0.34f}), 0xDAE2EC,
         InstanzArt::WaffenBlank);
    teil(verschiebung({0.0f, 0.022f, 0.85f}) * drehungX(-0.07f) * skalierung({0.006f, 0.020f, 0.09f}), 0xE6EEF6,
         InstanzArt::WaffenBlank, Form::Keil);

    // 4. Schneiden-Glanz / leuchtende Kante während des gezogenen Katana-Überfalls
    if (aktivLeuchtend && ausblendung <= 0.0f) {
        std::vector<Instanz>& leuchtZiel = ohneSchatten ? *ohneSchatten : ziel;
        leuchtZiel.push_back(macheInstanz(
            griffBasis * verschiebung({0.0f, -0.012f, 0.44f}) * drehungX(-0.02f) * skalierung({0.005f, 0.010f, 0.78f}),
            0x5CFFF0, InstanzArt::Leuchtend, Form::Quader));
    }
}

void fuegePhantomExtrasHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten,
                             std::vector<WeichesTeilchen>& weich, const SoldatZustand& soldat, const FigurPose& pose,
                             double spielzeit, bool waermebild) {
    const float t = static_cast<float>(spielzeit);
    const Mat4& brust = pose[static_cast<std::size_t>(TeilArt::Brust)].welt;
    const Vec3 bx = normiert({brust.m[0], brust.m[1], brust.m[2]});
    const Vec3 by = normiert({brust.m[4], brust.m[5], brust.m[6]});
    const Vec3 bz = normiert({brust.m[8], brust.m[9], brust.m[10]});
    const Vec3 brustMitte = ortVon(brust);
    Mat4 brustRahmen;
    brustRahmen.m[0] = bx.x, brustRahmen.m[1] = bx.y, brustRahmen.m[2] = bx.z;
    brustRahmen.m[4] = by.x, brustRahmen.m[5] = by.y, brustRahmen.m[6] = by.z;
    brustRahmen.m[8] = bz.x, brustRahmen.m[9] = bz.y, brustRahmen.m[10] = bz.z;
    brustRahmen.m[12] = brustMitte.x, brustRahmen.m[13] = brustMitte.y, brustRahmen.m[14] = brustMitte.z;

    // 1. Katana-Scheide (Saya) diagonal auf dem Rücken (immer sichtbar; Griff ragt über rechte Schulter heraus, wenn eingesteckt)
    const Mat4 scheideBasis =
        brustRahmen * verschiebung({0.02f, 0.03f, -0.17f}) * drehungZ(-0.62f) * drehungX(0.5f * PI);
    welt.push_back(macheInstanz(scheideBasis * verschiebung({0.0f, 0.0f, 0.12f}) * skalierung({0.026f, 0.044f, 0.78f}),
                                0x13161C, InstanzArt::Warm, Form::Fase));
    welt.push_back(macheInstanz(scheideBasis * verschiebung({0.0f, 0.0f, -0.25f}) * skalierung({0.032f, 0.048f, 0.045f}),
                                0x2B3B46, InstanzArt::Warm, Form::Fase));

    const bool gezogen = soldat.katanaAnteil > 0.05f;
    if (!gezogen) {
        // Eingesteckt: Griff & Tsuba ragen deutlich über die Schulter heraus (sofort lesbare Phantom-Silhouette!)
        const Mat4 griffRuecken = scheideBasis * verschiebung({0.0f, 0.0f, -0.28f}) * drehungY(PI);
        welt.push_back(macheInstanz(griffRuecken * verschiebung({0.0f, 0.0f, -0.11f}) * skalierung({0.028f, 0.038f, 0.25f}),
                                    0x171A20, InstanzArt::Warm, Form::Fase));
        welt.push_back(macheInstanz(griffRuecken * verschiebung({0.0f, 0.0f, 0.016f}) * drehungX(0.5f * PI) *
                                        skalierung({0.072f, 0.014f, 0.080f}),
                                    0x323A46, InstanzArt::Warm, Form::Zylinder));
        ohneSchatten.push_back(macheInstanz(griffRuecken * verschiebung({0.0f, 0.0f, -0.06f}) * skalierung({0.032f, 0.042f, 0.018f}),
                                            0x2EFFC8, InstanzArt::Leuchtend, Form::Quader));

        // 3 aufgefächerte Shurikens in der rechten Wurfhand (verschwinden kurz beim Wurf-Ausholen/Abwurf)
        if (soldat.wurfAnteil <= 0.50f) {
            const Mat4& waffe = pose[static_cast<std::size_t>(TeilArt::Waffe)].welt;
            const Vec3 sx{waffe.m[0], waffe.m[1], waffe.m[2]};
            const Vec3 sy{waffe.m[4], waffe.m[5], waffe.m[6]};
            const Vec3 sz{waffe.m[8], waffe.m[9], waffe.m[10]};
            const Mat4 handBasis = waffe * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f),
                                                       1.0f / std::max(laenge(sy), 1.0e-4f),
                                                       1.0f / std::max(laenge(sz), 1.0e-4f)});
            for (int k = -1; k <= 1; ++k) {
                const float fk = static_cast<float>(k);
                const Mat4 shHand = handBasis * verschiebung({fk * 0.036f, fk * 0.012f, 0.065f - std::fabs(fk) * 0.015f}) *
                                    drehungY(fk * 0.38f + 0.25f) * drehungZ(0.22f);
                zeichneShuriken(welt, &ohneSchatten, shHand, 0.095f, false, 0.0f);
            }
        }
        // 2 Ersatz-Shurikens am linken Hüftgürtel (unverwechselbare Ninja-Silhouette!)
        const Mat4& huefte = pose[static_cast<std::size_t>(TeilArt::Huefte)].welt;
        const Vec3 hx{huefte.m[0], huefte.m[1], huefte.m[2]};
        const Vec3 hy{huefte.m[4], huefte.m[5], huefte.m[6]};
        const Vec3 hz{huefte.m[8], huefte.m[9], huefte.m[10]};
        const Mat4 hueftRahmen = huefte * skalierung({1.0f / std::max(laenge(hx), 1.0e-4f),
                                                      1.0f / std::max(laenge(hy), 1.0e-4f),
                                                      1.0f / std::max(laenge(hz), 1.0e-4f)});
        for (int g = 0; g < 2; ++g) {
            const float fg = static_cast<float>(g);
            const Mat4 guertelSh = hueftRahmen * verschiebung({0.205f + fg * 0.012f, 0.03f, 0.05f - fg * 0.09f}) *
                                   drehungZ(0.5f * PI) * drehungY(fg * 0.55f);
            zeichneShuriken(welt, &ohneSchatten, guertelSh, 0.085f, false, 0.0f);
        }
    } else {
        // Gezogen in der rechten Hand (pose[TeilArt::Waffe] ist in verfeinereGegnerPose auf die Katana-Schwungbahn gesetzt)
        const Mat4& waffe = pose[static_cast<std::size_t>(TeilArt::Waffe)].welt;
        const Vec3 sx{waffe.m[0], waffe.m[1], waffe.m[2]};
        const Vec3 sy{waffe.m[4], waffe.m[5], waffe.m[6]};
        const Vec3 sz{waffe.m[8], waffe.m[9], waffe.m[10]};
        const Mat4 katanaBasis = waffe * skalierung({1.0f / std::max(laenge(sx), 1.0e-4f),
                                                     1.0f / std::max(laenge(sy), 1.0e-4f),
                                                     1.0f / std::max(laenge(sz), 1.0e-4f)});
        zeichneKatana(welt, &ohneSchatten, katanaBasis, true, 0.0f);

        // Leuchtender Katana-Slash-Lichtbogen während des Hieb-Fensters!
        const float k = std::clamp(soldat.katanaAnteil, 0.0f, 1.0f);
        if (k > 0.25f && k < 0.92f) {
            const float bogenIntensitaet = std::sin(std::clamp((k - 0.25f) / 0.67f, 0.0f, 1.0f) * PI);
            const Vec3 hand = transformierePunkt(katanaBasis, {0.0f, 0.0f, 0.0f});
            const Vec3 vorn = normiert(Vec3{std::sin(soldat.figur.richtung), 0.0f, std::cos(soldat.figur.richtung)});
            const Vec3 rechts{-vorn.z, 0.0f, vorn.x};
            const Vec3 bogenMitte = brustMitte + vorn * 0.24f;
            constexpr int SEGS = 8;
            for (int i = 0; i < SEGS; ++i) {
                const float u0 = static_cast<float>(i) / static_cast<float>(SEGS);
                const float u1 = static_cast<float>(i + 1) / static_cast<float>(SEGS);
                const float w0 = mische(-1.35f, 1.35f, u0);
                const float w1 = mische(-1.35f, 1.35f, u1);
                const Vec3 p0 = bogenMitte + (vorn * std::cos(w0) + rechts * std::sin(w0)) * 1.18f +
                                Vec3{0.0f, 0.24f * (1.0f - 2.0f * u0), 0.0f};
                const Vec3 p1 = bogenMitte + (vorn * std::cos(w1) + rechts * std::sin(w1)) * 1.18f +
                                Vec3{0.0f, 0.24f * (1.0f - 2.0f * u1), 0.0f};
                const float dicke = (0.042f + 0.025f * std::sin(u0 * PI)) * bogenIntensitaet;
                fuegeStrichHinzu(ohneSchatten, p0, p1, dicke, skaliereRgb(0x46FFE8, bogenIntensitaet));
                fuegeStrichHinzu(ohneSchatten, p0, p1, dicke * 0.42f, skaliereRgb(0xE8FFFF, bogenIntensitaet));
            }
            (void)hand;
        }
    }

    // 2. Teleport-Animation & VFX: Schatten-Nachbild am Absprungort + elektrische Schatten-Spur zum Landepunkt!
    if (soldat.teleportEffekt > 0.02f) {
        const float ef = std::clamp(soldat.teleportEffekt, 0.0f, 1.0f);
        const Vec3 von = soldat.teleportVon;
        const Vec3 nach = soldat.figur.pos;
        const float dist = laenge(nach - von);

        // Schatten-Nachbild am Absprungpunkt (schlanke dunkle Silhouette mit verblassenden Cyan-NVG-Augen)
        if (dist > 0.4f) {
            const float aus = 1.0f - ef * 0.82f;
            const Mat4 schattenBasis = verschiebung(von) * drehungY(soldat.figur.richtung);
            welt.push_back(macheInstanzAusgeblendet(
                schattenBasis * verschiebung({0.0f, 1.18f, 0.0f}) * skalierung({0.38f, 0.56f, 0.22f}), 0x102830, aus,
                Form::Fase));
            welt.push_back(macheInstanzAusgeblendet(
                schattenBasis * verschiebung({0.0f, 1.62f, 0.0f}) * skalierung({0.20f, 0.22f, 0.21f}), 0x102830, aus,
                Form::Fase));
            welt.push_back(macheInstanzAusgeblendet(
                schattenBasis * verschiebung({-0.11f, 0.45f, 0.0f}) * skalierung({0.14f, 0.86f, 0.14f}), 0x10222A, aus,
                Form::Fase));
            welt.push_back(macheInstanzAusgeblendet(
                schattenBasis * verschiebung({0.11f, 0.45f, 0.0f}) * skalierung({0.14f, 0.86f, 0.14f}), 0x10222A, aus,
                Form::Fase));
            ohneSchatten.push_back(macheInstanz(
                schattenBasis * verschiebung({0.0f, 1.65f, 0.12f}) * skalierung({0.16f * ef, 0.045f * ef, 0.04f}),
                skaliereRgb(0x30FFD8, ef), InstanzArt::Leuchtend, Form::Fase));

            // Elektrische Schatten-Linien & Rauchfetzen zwischen Absprung und Landung
            const Vec3 startM = von + Vec3{0.0f, 1.15f, 0.0f};
            const Vec3 zielM = nach + Vec3{0.0f, 1.15f, 0.0f};
            for (int k = 0; k < 3; ++k) {
                const float offY = (static_cast<float>(k) - 1.0f) * 0.34f;
                const float knick = 0.28f * std::sin(t * 22.0f + static_cast<float>(k) * 2.1f);
                const Vec3 mid = (startM + zielM) * 0.5f + Vec3{knick, offY, -knick};
                fuegeStrichHinzu(ohneSchatten, startM + Vec3{0.0f, offY * 0.6f, 0.0f}, mid, 0.022f * ef,
                                 skaliereRgb(k == 1 ? 0x52FFE8 : 0x6A38FF, ef));
                fuegeStrichHinzu(ohneSchatten, mid, zielM + Vec3{0.0f, offY * 0.6f, 0.0f}, 0.022f * ef,
                                 skaliereRgb(k == 1 ? 0x52FFE8 : 0x6A38FF, ef));
            }
            if (!waermebild) {
                float schattenFarbe[3];
                linearAus(0x162630, schattenFarbe);
                for (int s = 0; s < 4; ++s) {
                    const float u = static_cast<float>(s) / 3.0f;
                    const Vec3 p = mische(startM, zielM, u) + Vec3{0.0f, 0.18f * std::sin(u * PI), 0.0f};
                    const float rad = (0.35f + 0.30f * (1.0f - ef)) * ef;
                    weich.push_back(macheWeich(verschiebung(p) * skalierung({rad * 2.0f, rad * 2.2f, rad * 2.0f}),
                                               schattenFarbe, 0.85f * ef, 0.25f * ef, 0.0f, 0.85f, t * 3.0f + u * 5.0f));
                }
            }
        }

        // Leuchtender Teleport-Ankunftsring um die Füße des Phantoms
        fuegeLeuchtRing(ohneSchatten, nach + Vec3{0.0f, 0.08f, 0.0f}, 0.45f + 0.65f * (1.0f - ef), 0.045f * ef, 12,
                        skaliereRgb(0x36FFE4, ef), t * 5.0f);
    }
}

// -----------------------------------------------------------------------------
// 3. Techniker / Pionier: Schwebende Schutz-Drohne (exakt an Hitbox) & Energiefeld
// -----------------------------------------------------------------------------
void fuegeTechnikerDrohneHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& ohneSchatten, const SoldatZustand& soldat,
                               double spielzeit) {
    if (!soldat.drohneAktiv) return;
    const DrohneGeometrie dg = berechneTechnikerDrohne(soldat.figur);
    const Vec3 dim = oBBGroesseVon(dg.quader); // exakt (0.42, 0.28, 0.42) aus kern/figuren.cpp
    const float t = static_cast<float>(spielzeit);
    const float hp = std::clamp(soldat.drohneHpAnteil, 0.0f, 1.0f);
    const float blitz = soldat.trefferBlitz;

    // Sanftes eigenständiges Schwebekippen innerhalb der OBB (Position bleibt exakt auf dg.mitte!)
    const Mat4 r = dg.rahmen * drehungZ(0.06f * std::sin(t * 3.2f)) * drehungX(0.05f * std::cos(t * 2.7f));
    const float puls = 0.78f + 0.22f * std::sin(t * 7.5f + dg.mitte.x);
    const unsigned int energieHex = hp > 0.45f ? 0x30E8FF : mischeFarbe(0xFF7C1C, 0x30E8FF, hp / 0.45f);
    const unsigned int energieLeucht = skaliereRgb(energieHex, puls);

    auto rumpf = [&](const Mat4& lokal, unsigned int farbe, InstanzArt art = InstanzArt::Warm, Form form = Form::Fase) {
        welt.push_back(macheInstanz(r * lokal, helleAuf(farbe, 0.45f * blitz), art, form));
    };

    // Zentrales gepanzertes Drohnen-Gehäuse (passt sauber in 0.42 x 0.28 x 0.42)
    rumpf(skalierung({0.46f * dim.x, 0.42f * dim.y, 0.48f * dim.z}), 0x26313B, InstanzArt::Warm, Form::Fase);
    rumpf(verschiebung({0.0f, 0.24f * dim.y, 0.0f}) * skalierung({0.34f * dim.x, 0.16f * dim.y, 0.34f * dim.z}), 0x354350,
          InstanzArt::Warm, Form::Kegelstumpf);
    // Leuchtender Front-Sensor & Schutzfeld-Projektor-Ring unten
    ohneSchatten.push_back(macheInstanz(
        r * verschiebung({0.0f, 0.0f, 0.26f * dim.z}) * drehungX(0.5f * PI) * skalierung({0.075f, 0.025f, 0.075f}),
        energieLeucht, InstanzArt::Leuchtend, Form::Zylinder));
    ohneSchatten.push_back(macheInstanz(
        r * verschiebung({0.0f, -0.24f * dim.y, 0.0f}) * skalierung({0.14f, 0.045f, 0.14f}), energieLeucht,
        InstanzArt::Leuchtend, Form::Zylinder));

    // 4 diagonale Rotor-Ausleger mit Schutzringen & schnell drehenden Rotoren
    for (int k = 0; k < 4; ++k) {
        const float w = 0.7854f + static_cast<float>(k) * (0.5f * PI);
        const float cx = std::cos(w);
        const float cz = std::sin(w);
        const float auslegerR = 0.36f * dim.x;
        // Arm
        rumpf(verschiebung({cx * auslegerR * 0.55f, 0.06f * dim.y, cz * auslegerR * 0.55f}) * drehungY(-w) *
                  skalierung({auslegerR * 1.05f, 0.026f, 0.032f}),
              0x1B2229, InstanzArt::WaffenStahl, Form::Fase);
        // Rotorgehäuse + rotierendes Rotorblatt
        const Vec3 hub{cx * auslegerR, 0.10f * dim.y, cz * auslegerR};
        rumpf(verschiebung(hub) * skalierung({0.115f, 0.036f, 0.115f}), 0x202830, InstanzArt::WaffenStahl, Form::Zylinder);
        const float rotorDreh = t * 28.0f * (k % 2 == 0 ? 1.0f : -1.0f) + static_cast<float>(k);
        ohneSchatten.push_back(macheInstanz(
            r * verschiebung(hub + Vec3{0.0f, 0.022f, 0.0f}) * drehungY(rotorDreh) * skalierung({0.135f, 0.008f, 0.024f}),
            skaliereRgb(0x98ECFF, 0.75f), InstanzArt::Leuchtend, Form::Quader));
    }

    // Aktives Schutz-/Regenerationsfeld: Energie-Strahl von der Drohne zum Techniker + 2 rotierende Energie-Ringe!
    if (soldat.schildFeldAktiv) {
        const Vec3 sender = dg.mitte + Vec3{0.0f, -0.09f, 0.0f};
        const Vec3 empfaenger = soldat.figur.pos + Vec3{0.0f, 1.38f, 0.0f};
        fuegeStrichHinzu(ohneSchatten, sender, empfaenger, 0.024f * (0.85f + 0.15f * puls), energieLeucht);
        fuegeStrichHinzu(ohneSchatten, sender, empfaenger, 0.010f, 0xC8FAFF);

        // Zwei dezente, klar lesbare Schutzfeld-Ringe um den Techniker
        const Vec3 ringBasis = soldat.figur.pos + Vec3{0.0f, 1.18f + 0.06f * std::sin(t * 3.0f), 0.0f};
        fuegeLeuchtRing(ohneSchatten, ringBasis, 0.56f, 0.022f, 12, skaliereRgb(energieHex, 0.78f * puls), t * 1.4f);
        fuegeLeuchtRing(ohneSchatten, soldat.figur.pos + Vec3{0.0f, 0.72f - 0.05f * std::sin(t * 2.6f), 0.0f}, 0.50f, 0.018f,
                        10, skaliereRgb(energieHex, 0.60f * puls), -t * 1.9f);
    }
}

// -----------------------------------------------------------------------------
// 4. Welt-Elemente der Phase-1-Bosse: Flammenwerfer-Strahl, Sentry Guns, EMP-Granaten
// -----------------------------------------------------------------------------
void ergaenzeSzeneBosse(const Welt& welt, const SpielZustand& z, const KameraDaten& kamera, double spielzeit,
                        Szenenbild& bild, std::vector<Instanz>& ohneSchatten) {
    const float t = static_cast<float>(spielzeit);

    // A) Aktiver Pyromane-Flammenwerfer-Feuerstrahl (volumetrischer Flammenkegel, sauber an Wänden geclippt!)
    for (std::size_t idx = 0; idx < z.soldaten.size(); ++idx) {
        const SoldatZustand& s = z.soldaten[idx];
        if (!s.lebt || s.typ != GegnerTyp::Pyromane || !s.tankIntakt || !s.flammeAktiv) continue;

        const Vec3 vorn{std::sin(s.figur.richtung), 0.0f, std::cos(s.figur.richtung)};
        const Vec3 rechts{-vorn.z, 0.0f, vorn.x};
        const Vec3 start = s.figur.pos + Vec3{0.0f, 1.24f, 0.0f} + vorn * 0.88f + rechts * 0.07f;
        const float maxWeite = 11.5f;
        const float weite = strahlClippeAnWelt(welt, start, vorn, maxWeite);

        // Innerer glühender Flammenkern direkt an der Düse (ohne Schatten)
        const float kernLen = std::min(weite, 2.2f);
        if (kernLen > 0.25f) {
            const float flack = 0.85f + 0.22f * std::sin(t * 36.0f + static_cast<float>(idx));
            const Mat4 kegelM = verschiebung(start + vorn * (0.5f * kernLen)) * drehungY(s.figur.richtung) *
                                drehungX(-0.5f * PI) * skalierung({0.26f * flack, kernLen, 0.26f * flack});
            ohneSchatten.push_back(macheInstanz(kegelM, 0xFFB838, InstanzArt::Leuchtend, Form::Kegel));
        }

        // 10 weiche, nach vorn strömende Feuerwolken entlang des Flammenstrahls (auch im Wärmebild sichtbar!)
        float hellGelb[3], tiefOrange[3], glutRot[3];
        linearAus(0xFFE066, hellGelb);
        linearAus(0xFF6A14, tiefOrange);
        linearAus(0xC8240A, glutRot);
        constexpr int STUFEN = 10;
        for (int k = 0; k < STUFEN; ++k) {
            const float phase = std::fmod(t * 4.4f + static_cast<float>(k) / static_cast<float>(STUFEN) +
                                              static_cast<float>(idx) * 0.31f,
                                          1.0f);
            const float dist = 0.20f + phase * std::max(weite - 0.25f, 0.3f);
            const float driftX = 0.26f * phase * std::sin(t * 14.0f + static_cast<float>(k) * 2.3f);
            const float driftY = 0.34f * phase * phase + 0.12f * std::cos(t * 12.0f + static_cast<float>(k) * 1.9f);
            const Vec3 pos = start + vorn * dist + rechts * driftX + Vec3{0.0f, driftY, 0.0f};
            const float rad = 0.18f + 0.58f * phase;
            const float* farbe = phase < 0.28f ? hellGelb : (phase < 0.72f ? tiefOrange : glutRot);
            const float dichte = 2.4f * (1.0f - 0.65f * phase);
            bild.weich.push_back(macheWeich(verschiebung(pos) * drehungY(t * 2.5f + static_cast<float>(k)) *
                                                skalierung({rad * 2.0f, rad * 1.85f, rad * 2.0f}),
                                            farbe, dichte, 1.0f, 0.62f, 0.80f, t * 4.0f + static_cast<float>(k) * 1.7f));
        }
    }

    // B) Techniker Sentry Guns (Dreibein, drehbarer Geschützkopf, Mündungsfeuer & roter Ziel-Laser / Aggro-Puls!)
    for (std::size_t idx = 0; idx < z.sentries.size(); ++idx) {
        const SentryZustand& sg = z.sentries[idx];
        const float aufbau = sanft(std::clamp(sg.aufbauAnteil, 0.0f, 1.0f));
        if (aufbau <= 0.01f) continue;

        const float blitz = sg.trefferBlitz;
        const float hpAnteil = sg.gesundheitMax > 0.0f ? std::clamp(sg.gesundheit / sg.gesundheitMax, 0.0f, 1.0f) : 1.0f;
        const Mat4 fussBasis = verschiebung(sg.ort);

        auto stahl = [&](const Mat4& m, unsigned int farbe, InstanzArt art = InstanzArt::WaffenStahl,
                         Form form = Form::Fase) {
            bild.welt.push_back(macheInstanz(m, helleAuf(farbe, 0.50f * blitz), art, form));
        };

        // 1. Kompaktes Dreibein-Stativ (3 gespreizte Stahlbeine, zentraler Gelenkkopf & Höhenmast)
        const float mastHoehe = SENTRY_MUENDUNG_HOEHE * (0.45f + 0.55f * aufbau);
        const Vec3 knieMitte = sg.ort + Vec3{0.0f, mastHoehe * 0.54f, 0.0f};
        const float beinSpread = SENTRY_RADIUS * 0.92f * (0.40f + 0.60f * aufbau);
        for (int b = 0; b < 3; ++b) {
            const float w = sg.gier * 0.15f + static_cast<float>(b) * (2.0f * PI / 3.0f);
            const Vec3 fussPunkt = sg.ort + Vec3{std::sin(w) * beinSpread, 0.02f, std::cos(w) * beinSpread};
            fuegeRohrZwischenHinzu(bild.welt, fussPunkt, knieMitte, 0.044f, helleAuf(0x282E35, 0.45f * blitz),
                                   InstanzArt::WaffenStahl);
            // Gummierter Standfuß am Boden
            stahl(verschiebung(fussPunkt + Vec3{0.0f, 0.015f, 0.0f}) * skalierung({0.09f, 0.036f, 0.09f}), 0x16191D,
                  InstanzArt::WaffenPolymer, Form::Zylinder);
        }
        // Zentral-Nabe & Drehsäule
        stahl(fussBasis * verschiebung({0.0f, mastHoehe * 0.54f, 0.0f}) * skalierung({0.17f, 0.11f, 0.17f}), 0x20252B,
              InstanzArt::WaffenStahl, Form::Zylinder);
        stahl(fussBasis * verschiebung({0.0f, mastHoehe * 0.77f, 0.0f}) *
                  skalierung({0.095f, mastHoehe * 0.46f, 0.095f}),
              0x303740, InstanzArt::WaffenStahl, Form::Zylinder);

        // 2. Drehbarer Geschützkopf (ausgerichtet nach sg.gier & sg.neigung auf SENTRY_MUENDUNG_HOEHE)
        const Vec3 kopfOrt = sg.ort + Vec3{0.0f, mastHoehe, 0.0f};
        const Mat4 kopfBasis = verschiebung(kopfOrt) * drehungY(sg.gier) * drehungX(-sg.neigung) *
                               skalierung({aufbau, aufbau, aufbau});

        // Hauptgehäuse + taktische Seitenschalen + Munitionskasten links
        stahl(kopfBasis * skalierung({0.24f, 0.20f, 0.42f}), 0x242A32);
        stahl(kopfBasis * verschiebung({0.0f, 0.02f, -0.04f}) * skalierung({0.26f, 0.11f, 0.28f}), 0x3A453B); // Oliv-Panzerplatte
        // Seitliche Munitionsbox + Messing-Zuführung
        stahl(kopfBasis * verschiebung({0.17f, -0.02f, -0.02f}) * skalierung({0.11f, 0.14f, 0.18f}), 0x2F3829,
              InstanzArt::Normal);
        stahl(kopfBasis * verschiebung({0.12f, 0.02f, -0.02f}) * skalierung({0.05f, 0.055f, 0.11f}), 0xC89F38,
              InstanzArt::Gold);

        // Schwerer Lauf + gelochter Kühlmantel + Mündungsbremse
        stahl(kopfBasis * verschiebung({0.0f, 0.00f, 0.34f}) * drehungX(0.5f * PI) * skalierung({0.072f, 0.28f, 0.072f}),
              0x1B1E23, InstanzArt::WaffenStahl, Form::Zylinder);
        stahl(kopfBasis * verschiebung({0.0f, 0.00f, 0.47f}) * drehungX(0.5f * PI) * skalierung({0.046f, 0.20f, 0.046f}),
              0x2C3138, InstanzArt::WaffenStahl, Form::Zylinder);
        stahl(kopfBasis * verschiebung({0.0f, 0.00f, 0.56f}) * drehungX(0.5f * PI) * skalierung({0.064f, 0.055f, 0.064f}),
              0x171A1E, InstanzArt::WaffenStahl, Form::Zylinder);

        // Sensor-Optik-Kopf oben + Laser-Emitter rechts + Status-Bake (rot / intensives Aggro-Pulsieren!)
        stahl(kopfBasis * verschiebung({0.0f, 0.14f, 0.06f}) * skalierung({0.14f, 0.09f, 0.18f}), 0x1A1F25);
        stahl(kopfBasis * verschiebung({-0.135f, 0.01f, 0.14f}) * skalierung({0.055f, 0.055f, 0.14f}), 0x16191D);

        const float aggroPuls = sg.prioAktiv ? (0.45f + 0.55f * std::sin(t * 22.0f + static_cast<float>(idx)))
                                             : (0.75f + 0.25f * std::sin(t * 5.0f + static_cast<float>(idx)));
        const unsigned int sensorFarbe =
            sg.prioAktiv ? skaliereRgb(0xFF1A08, 0.70f + 0.30f * aggroPuls)
                         : (sg.laserAn ? 0xFF2818 : (hpAnteil < 0.40f ? 0xFF8C1A : 0xFF5C24));
        // Leuchtendes Kamera-Auge & Warn-Bake oben auf dem Geschütz
        ohneSchatten.push_back(macheInstanz(kopfBasis * verschiebung({0.0f, 0.14f, 0.155f}) * drehungX(0.5f * PI) *
                                                skalierung({0.062f, 0.022f, 0.062f}),
                                            sensorFarbe, InstanzArt::Leuchtend, Form::Zylinder));
        ohneSchatten.push_back(macheInstanz(kopfBasis * verschiebung({0.0f, 0.215f, -0.02f}) *
                                                skalierung({0.065f, 0.055f, 0.065f}),
                                            sg.prioAktiv ? skaliereRgb(0xFF3810, aggroPuls) : sensorFarbe,
                                            InstanzArt::Leuchtend, Form::Zylinder));
        // Bei Aggro-Twist: zusätzlicher pulsierender roter Warn-Halo rund um den Geschützkopf!
        if (sg.prioAktiv) {
            fuegeLeuchtRing(ohneSchatten, kopfOrt + Vec3{0.0f, 0.22f, 0.0f}, 0.26f + 0.06f * aggroPuls, 0.024f, 8,
                            skaliereRgb(0xFF2410, 0.65f + 0.35f * aggroPuls), t * 6.0f);
        }

        // 3. Mündungsfeuer-Stern beim Schießen
        if (sg.muendungsfeuer > 0.05f) {
            const float f = std::clamp(sg.muendungsfeuer, 0.0f, 1.0f);
            const Vec3 muendungLokal{0.0f, 0.0f, 0.63f};
            for (int k = 0; k < 4; ++k) {
                const float w = t * 18.0f + static_cast<float>(k) * (0.25f * PI);
                ohneSchatten.push_back(macheInstanz(kopfBasis * verschiebung(muendungLokal) * drehungZ(w) *
                                                        skalierung({0.22f * f, 0.032f * f, 0.16f * f}),
                                                    k % 2 == 0 ? 0xFFD470 : 0xFF7A24, InstanzArt::Leuchtend));
            }
            ohneSchatten.push_back(macheInstanz(kopfBasis * verschiebung({0.0f, 0.0f, 0.60f}) *
                                                    skalierung({0.08f * f, 0.08f * f, 0.10f * f}),
                                                0xFFF4CC, InstanzArt::Leuchtend, Form::Fase));
        }

        // 4. Klar sichtbarer roter Ziel-Laser (bei Aggro-Priorität nach Drohnen-Zerstörung dicker & intensiv pulsierend!)
        if (sg.laserAn && aufbau > 0.85f) {
            const Vec3 laserStart = transformierePunkt(kopfBasis, {-0.135f, 0.01f, 0.21f});
            const Vec3 delta = sg.laserEnde - laserStart;
            const float len = laenge(delta);
            if (len > 0.15f) {
                const Vec3 laserDir = delta * (1.0f / len);
                const float dicke = sg.prioAktiv ? (0.0115f + 0.0055f * aggroPuls) : 0.0068f;
                const unsigned int strahlFarbe =
                    sg.prioAktiv ? mischeFarbe(0xFF1808, 0xFF6A20, aggroPuls) : 0xFF1E14;
                fuegeStrichHinzu(ohneSchatten, laserStart, sg.laserEnde, dicke, strahlFarbe);
                if (sg.prioAktiv) {
                    // Heller innerer Hochleistungs-Kern im Aggro-Laser
                    fuegeStrichHinzu(ohneSchatten, laserStart, sg.laserEnde, dicke * 0.42f, 0xFFD2A0);
                }
                const float abstKam = laenge(sg.laserEnde - kamera.auge);
                fuegeLaserPunkt(ohneSchatten, sg.laserEnde, laserDir, abstKam, strahlFarbe,
                                sg.prioAktiv ? 0xFFF0C8 : 0xFFA890, sg.prioAktiv ? 1.45f : 1.0f);
            }
        }
    }

    // C) EMP-Granaten im Flug (GRANATE_EMP): bläulich-elektrisch blinkender Hightech-Kanister
    for (std::size_t idx = 0; idx < z.granaten.size(); ++idx) {
        const Granate& g = z.granaten[idx];
        if (g.art != GRANATE_EMP) continue;
        const Mat4 em = verschiebung(g.ort) * drehungY(g.drehung) * drehungX(g.liegt ? 1.5708f : g.drehung * 1.5f);
        // Dunkles Hightech-Gehäuse + obere/untere Metallkappen
        bild.welt.push_back(macheInstanz(em * skalierung({0.072f, 0.125f, 0.072f}), 0x1E2530, InstanzArt::WaffenStahl,
                                         Form::Zylinder));
        bild.welt.push_back(macheInstanz(em * verschiebung({0.0f, 0.068f, 0.0f}) * skalierung({0.056f, 0.022f, 0.056f}),
                                         0x364252, InstanzArt::WaffenStahl, Form::Zylinder));
        bild.welt.push_back(macheInstanz(em * verschiebung({0.0f, -0.068f, 0.0f}) * skalierung({0.056f, 0.022f, 0.056f}),
                                         0x364252, InstanzArt::WaffenStahl, Form::Zylinder));
        // Schnell blinkende blaue EMP-Energieringe (Beschleunigen kurz vor Detonation!)
        const float freq = g.zuender > 0.0f && g.zuender < 0.7f ? 28.0f : 14.0f;
        const float blink = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(t * freq + static_cast<float>(idx) * 1.9f));
        const unsigned int empBlau = skaliereRgb(0x38D8FF, blink);
        ohneSchatten.push_back(macheInstanz(em * skalierung({0.082f, 0.042f, 0.082f}), empBlau, InstanzArt::Leuchtend,
                                            Form::Zylinder));
        ohneSchatten.push_back(macheInstanz(em * verschiebung({0.0f, 0.084f, 0.0f}) * skalierung({0.032f, 0.018f, 0.032f}),
                                            skaliereRgb(0x88F0FF, blink), InstanzArt::Leuchtend, Form::Zylinder));
        // Feine bläuliche Spur im Flug
        if (!g.liegt && laenge(g.tempo) > 0.5f) {
            const Vec3 zurueck = normiert(g.tempo) * -1.0f;
            fuegeStrichHinzu(ohneSchatten, g.ort + zurueck * 0.08f, g.ort + zurueck * 1.25f, 0.024f,
                             skaliereRgb(0x38C8FF, 0.75f * blink));
        }
    }

    // D) Fliegende Phantom-Shurikens (GRANATE_SHURIKEN): 4 geschwungene Sichel-Klingen, hohe Rotation & Silber-Cyan-Spur
    for (std::size_t idx = 0; idx < z.granaten.size(); ++idx) {
        const Granate& g = z.granaten[idx];
        if (g.art != GRANATE_SHURIKEN) continue;
        const Vec3 dir = laenge(g.tempo) > 0.1f ? normiert(g.tempo) : Vec3{0.0f, 0.0f, 1.0f};
        const float gierS = std::atan2(dir.x, dir.z);
        const float neigS = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
        const Mat4 shBasis =
            verschiebung(g.ort) * drehungY(gierS) * drehungX(neigS + 0.18f) * drehungZ(0.28f) * drehungY(g.drehung);
        zeichneShuriken(bild.welt, &ohneSchatten, shBasis, 0.135f, true, 0.0f);
        if (laenge(g.tempo) > 0.5f) {
            const Vec3 zurueck = dir * -1.0f;
            fuegeStrichHinzu(ohneSchatten, g.ort + zurueck * 0.10f, g.ort + zurueck * 1.15f, 0.016f, 0x6CEEFF);
            fuegeStrichHinzu(ohneSchatten, g.ort + zurueck * 0.08f, g.ort + zurueck * 0.70f, 0.007f, 0xEEFFFF);
        }
    }
}

void ergaenzeBossLichter(const SpielZustand& z, Szenenbild& bild, double zeitBild) {
    const float t = static_cast<float>(zeitBild);

    // 1. Aktiver Pyromane-Flammenwerfer: kräftiges flackerndes Feuerlicht
    for (std::size_t idx = 0; idx < z.soldaten.size(); ++idx) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        const SoldatZustand& s = z.soldaten[idx];
        if (!s.lebt || s.typ != GegnerTyp::Pyromane || !s.tankIntakt) continue;
        if (s.flammeAktiv) {
            const Vec3 vorn{std::sin(s.figur.richtung), 0.0f, std::cos(s.figur.richtung)};
            const float flack = 0.84f + 0.16f * std::sin(t * 24.0f + static_cast<float>(idx));
            PunktLicht l;
            l.ort = s.figur.pos + Vec3{0.0f, 1.35f, 0.0f} + vorn * 2.4f;
            l.farbe[0] = 4.2f * flack;
            l.farbe[1] = 1.65f * flack;
            l.farbe[2] = 0.28f * flack;
            l.radius = 11.5f;
            bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        } else {
            // Dezentes orange-rotes Leuchten am intakten Rückentank (macht Schwachstelle auch im Schatten klar lesbar)
            const PyroTankGeometrie tg = berechnePyroTank(s.figur);
            PunktLicht l;
            l.ort = tg.mitte;
            l.farbe[0] = 1.85f;
            l.farbe[1] = 0.48f;
            l.farbe[2] = 0.10f;
            l.radius = 4.2f;
            bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        }
    }

    // 2. Techniker Schutz-Drohne: kühles cyan-blaues Schildlicht
    for (std::size_t idx = 0; idx < z.soldaten.size(); ++idx) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        const SoldatZustand& s = z.soldaten[idx];
        if (!s.lebt || s.typ != GegnerTyp::Techniker || !s.drohneAktiv) continue;
        const DrohneGeometrie dg = berechneTechnikerDrohne(s.figur);
        const float puls = 0.80f + 0.20f * std::sin(t * 6.5f + static_cast<float>(idx));
        PunktLicht l;
        l.ort = dg.mitte;
        l.farbe[0] = 0.25f * puls;
        l.farbe[1] = 1.95f * puls;
        l.farbe[2] = 2.65f * puls;
        l.radius = 5.5f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }

    // 3. Fliegende EMP-Granaten: elektrisches Blau-Blinken
    for (std::size_t idx = 0; idx < z.granaten.size(); ++idx) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        const Granate& g = z.granaten[idx];
        if (g.art != GRANATE_EMP) continue;
        const float blink = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(t * 18.0f + static_cast<float>(idx)));
        PunktLicht l;
        l.ort = g.ort + Vec3{0.0f, 0.15f, 0.0f};
        l.farbe[0] = 0.35f * blink;
        l.farbe[1] = 2.0f * blink;
        l.farbe[2] = 3.4f * blink;
        l.radius = 6.5f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }

    // 4. Sentry Guns mit Aggro-Priorität oder aktivem Mündungsfeuer
    for (std::size_t idx = 0; idx < z.sentries.size(); ++idx) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        const SentryZustand& sg = z.sentries[idx];
        if (sg.muendungsfeuer > 0.08f) {
            PunktLicht l;
            l.ort = sg.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE + 0.05f, 0.0f};
            l.farbe[0] = 3.2f * sg.muendungsfeuer;
            l.farbe[1] = 1.8f * sg.muendungsfeuer;
            l.farbe[2] = 0.45f * sg.muendungsfeuer;
            l.radius = 8.0f;
            bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        } else if (sg.prioAktiv) {
            const float puls = 0.55f + 0.45f * std::sin(t * 20.0f + static_cast<float>(idx));
            PunktLicht l;
            l.ort = sg.ort + Vec3{0.0f, SENTRY_HOEHE + 0.05f, 0.0f};
            l.farbe[0] = 2.6f * puls;
            l.farbe[1] = 0.28f * puls;
            l.farbe[2] = 0.12f * puls;
            l.radius = 5.5f;
            bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        }
    }

    // 5. Fliegende Phantom-Shurikens: dezentes kühles Silber-Cyan-Licht
    for (std::size_t idx = 0; idx < z.granaten.size(); ++idx) {
        if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
        const Granate& g = z.granaten[idx];
        if (g.art != GRANATE_SHURIKEN) continue;
        PunktLicht l;
        l.ort = g.ort;
        l.farbe[0] = 0.25f;
        l.farbe[1] = 1.15f;
        l.farbe[2] = 1.40f;
        l.radius = 2.4f;
        bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
    }
}

} // namespace milly
