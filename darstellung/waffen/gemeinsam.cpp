#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <string>

namespace milly {

TeilBox berechneTeilBox(const Mat4& lage) {
    // Analytisch statt über alle 8 Ecken (Refactoring Phase 4): Je Achse liegt die äußerste Ecke dort, wo jede
    // Matrix-Spalte mit ihrem Betrag beiträgt. Die Summen laufen in derselben Reihenfolge wie in transformierePunkt,
    // deshalb sind die Ergebnisse bitgleich zur alten Ecken-Schleife (geprüft an 5 Mio. Matrizen).
    const float* m = lage.m;
    TeilBox box;
    auto achse = [m](int i, float& lo, float& hi) {
        const float a = 0.5f * std::fabs(m[i]), b = 0.5f * std::fabs(m[i + 4]), c = 0.5f * std::fabs(m[i + 8]);
        hi = a + b + c + m[i + 12];
        lo = -a + -b + -c + m[i + 12];
    };
    achse(0, box.min.x, box.max.x);
    achse(1, box.min.y, box.max.y);
    achse(2, box.min.z, box.max.z);
    return box;
}

namespace {

TeilBox baueKegelstumpfAchse(Bauer& b, Vec3 mitte, float dStart, float dEnde, float laenge, int achse,
                             unsigned int farbe, InstanzArt art) {
    const float absL = std::fabs(laenge);
    dStart = std::max(0.0f, dStart);
    dEnde = std::max(0.0f, dEnde);
    auto drehungFuer = [&](bool gespiegelt) -> Mat4 {
        if (achse == 2) return drehungX(gespiegelt ? -0.5f * PI : 0.5f * PI);  // Z: +Z normal, -Z gespiegelt
        if (achse == 0) return drehungZ(gespiegelt ? 0.5f * PI : -0.5f * PI);  // X: +X normal, -X gespiegelt
        return gespiegelt ? drehungX(PI) : Mat4{};                              // Y: +Y normal, -Y gespiegelt
    };
    if (std::fabs(dStart - dEnde) < 0.0005f) {
        return b.teil(mitte, {0.5f * (dStart + dEnde), absL, 0.5f * (dStart + dEnde)}, farbe, drehungFuer(false), art,
                      Form::Zylinder);
    }
    const bool gespiegelt = dEnde > dStart;
    const float dGross = std::max(dStart, dEnde);
    const float dKlein = std::min(dStart, dEnde);
    if (dKlein <= 0.001f) {
        return b.teil(mitte, {dGross, absL, dGross}, farbe, drehungFuer(gespiegelt), art, Form::Kegel);
    }
    const float verhaeltnis = dKlein / std::max(dGross, 1e-5f);
    if (verhaeltnis >= 0.44f && verhaeltnis <= 0.56f) {
        return b.teil(mitte, {dGross, absL, dGross}, farbe, drehungFuer(gespiegelt), art, Form::Kegelstumpf);
    }
    // Beliebiges Durchmesser-Verhältnis: glatter Übergang aus überlappenden Scheiben mit exakter Gesamtlänge absL.
    const int schritte = std::clamp(static_cast<int>(std::ceil((dGross - dKlein) / 0.0022f)), 3, 10);
    const float schrittL = absL / static_cast<float>(schritte);
    TeilBox gesamt{};
    bool erste = true;
    for (int i = 0; i < schritte; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(schritte);
        const float segStart = -0.5f * absL + static_cast<float>(i) * schrittL - (i > 0 ? 0.12f * schrittL : 0.0f);
        const float segEnde =
            -0.5f * absL + static_cast<float>(i + 1) * schrittL + (i + 1 < schritte ? 0.12f * schrittL : 0.0f);
        const float pos = 0.5f * (segStart + segEnde);
        const float segL = segEnde - segStart;
        const float d = dStart + (dEnde - dStart) * t;
        Vec3 p = mitte;
        if (achse == 0) p.x += pos;
        else if (achse == 1) p.y += pos;
        else p.z += pos;
        const TeilBox tb = b.teil(p, {d, segL, d}, farbe, drehungFuer(false), art, Form::Zylinder);
        gesamt = erste ? tb : gesamt.vereint(tb);
        erste = false;
    }
    b.letzteBox = gesamt;
    return gesamt;
}

} // namespace

TeilBox Bauer::kegelstumpfZ(Vec3 mitte, float dHinten, float dVorn, float laenge, unsigned int farbe, InstanzArt art) {
    return baueKegelstumpfAchse(*this, mitte, dHinten, dVorn, laenge, 2, farbe, art);
}

TeilBox Bauer::kegelstumpfY(Vec3 mitte, float dUnten, float dOben, float hoehe, unsigned int farbe, InstanzArt art) {
    return baueKegelstumpfAchse(*this, mitte, dUnten, dOben, hoehe, 1, farbe, art);
}

TeilBox Bauer::kegelstumpfX(Vec3 mitte, float dLinks, float dRechts, float laenge, unsigned int farbe, InstanzArt art) {
    return baueKegelstumpfAchse(*this, mitte, dLinks, dRechts, laenge, 0, farbe, art);
}

TeilBox Bauer::bogen(Vec3 start, Vec3 kontrolle, Vec3 ende, float breite, float dicke, int segmente,
                     unsigned int farbe, InstanzArt art, Form form) {
    const int n = std::clamp(segmente, 2, 24);
    auto punktAuf = [&](float t) -> Vec3 {
        const float u = 1.0f - t;
        return start * (u * u) + kontrolle * (2.0f * u * t) + ende * (t * t);
    };
    // Einheitliche Referenzachse aus der Kurvenebene wählen, damit der Querschnitt nie mitten im Bogen um 90° kippt.
    Vec3 kurvenRef{1.0f, 0.0f, 0.0f};
    const Vec3 ebene = kreuz(kontrolle - start, ende - kontrolle);
    if (laenge(ebene) > 1e-5f) {
        kurvenRef = normiert(ebene);
        if (std::fabs(kurvenRef.x) >= 0.5f && kurvenRef.x < 0.0f) kurvenRef = kurvenRef * -1.0f;
        else if (std::fabs(kurvenRef.x) < 0.5f && kurvenRef.y < 0.0f) kurvenRef = kurvenRef * -1.0f;
    } else {
        const Vec3 gesamtDir = ende - start;
        if (laenge(gesamtDir) > 1e-5f) {
            const Vec3 d = normiert(gesamtDir);
            kurvenRef = (std::fabs(d.x) < 0.9f) ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
        }
    }

    TeilBox gesamt{};
    bool erste = true;
    for (int i = 0; i < n; ++i) {
        const Vec3 a = punktAuf(static_cast<float>(i) / static_cast<float>(n));
        const Vec3 e = punktAuf(static_cast<float>(i + 1) / static_cast<float>(n));
        const Vec3 diff = e - a;
        const float l = laenge(diff);
        if (l < 1e-5f) continue;
        const Vec3 dir = diff * (1.0f / l);
        Vec3 ref = kurvenRef;
        if (std::fabs(skalar(dir, ref)) > 0.98f) {
            ref = (std::fabs(dir.x) < 0.9f) ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
        }
        const Vec3 oben = normiert(kreuz(dir, ref));
        const Vec3 rechts = normiert(kreuz(oben, dir));
        Mat4 dreh{};
        dreh.m[0] = rechts.x; dreh.m[1] = rechts.y; dreh.m[2] = rechts.z;
        dreh.m[4] = oben.x;   dreh.m[5] = oben.y;   dreh.m[6] = oben.z;
        dreh.m[8] = dir.x;    dreh.m[9] = dir.y;    dreh.m[10] = dir.z;

        // 1,5 mm Überlappung an Innenstößen für nahtlosen Zusammenhang; 0,34 mm Gesamt-Breitenwechsel
        // (= 0,17 mm pro Seite > 0,12 mm Z-Fight-Schwelle) verhindert koplanares Seiten-Z-Fighting sicher.
        const float ueberStart = (i > 0) ? 0.0015f : 0.0f;
        const float ueberEnde = (i + 1 < n) ? 0.0015f : 0.0f;
        const float segL = l + ueberStart + ueberEnde;
        const Vec3 segMitte = (a + e) * 0.5f + dir * (0.5f * (ueberEnde - ueberStart));
        const float segBreite = (i & 1) ? std::max(0.001f, breite - 0.00034f) : breite;
        const TeilBox tb = teil(segMitte, {segBreite, dicke, segL}, farbe, dreh, art, form);
        gesamt = erste ? tb : gesamt.vereint(tb);
        erste = false;
    }
    letzteBox = gesamt;
    return gesamt;
}

// Kleine Picatinny-Kerben auf einer Oberschiene.
void zeichneSchienenKerben(Bauer& b, float y, float zStart, float zEnde, float breite) {
    for (float z = zStart; z <= zEnde + 0.001f; z += 0.018f) {
        b.stahl({0.0f, y, z}, {breite, 0.0028f, 0.008f}, STAHL, Mat4{}, Form::Quader);
    }
}

// ---------------------------------------------------------------------------
// Teile, gezeichnet an den Anbaupunkten des Sturmgewehrs
// ---------------------------------------------------------------------------

// Mündung am Laufende (Laufachse auf Höhe 0.010). Liefert das vorderste Ende.
float zeichneMuendung(Bauer& b, const std::string& muendung, float laufEnde) {
    float vorn = laufEnde;
    if (muendung == "schalldaempfer") {
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.009f}, 0.042f, 0.016f, STAHL);                  // QD-Kupplung
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.019f}, 0.044f, 0.005f, STIFT, InstanzArt::WaffenBlank); // Sperrring
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.090f}, 0.038f, 0.158f, 0x24262A);               // Körper
        for (int i = 0; i < 4; ++i) {
            b.zylinderZ({0.0f, 0.010f, laufEnde + 0.042f + 0.032f * static_cast<float>(i)}, 0.0398f, 0.005f, DUNKEL);
        }
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.168f}, 0.035f, 0.009f, STAHL);                  // Endkappe
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.172f}, 0.016f, 0.004f, SCHWARZ, InstanzArt::Normal);
        vorn = laufEnde + 0.17f;
    } else if (muendung == "muendungsbremse") {
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.004f}, 0.026f, 0.008f, STIFT, InstanzArt::WaffenBlank); // Kontermutter
        b.stahl({0.0f, 0.010f, laufEnde + 0.030f}, {0.036f, 0.027f, 0.052f}, STAHL);
        b.teil({0.0f, 0.010f, laufEnde + 0.019f}, {0.039f, 0.012f, 0.011f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0f, 0.010f, laufEnde + 0.038f}, {0.039f, 0.012f, 0.011f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0f, 0.024f, laufEnde + 0.028f}, {0.010f, 0.003f, 0.006f}, SCHWARZ, Mat4{}, InstanzArt::Normal); // Port oben
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.057f}, 0.014f, 0.003f, SCHWARZ, InstanzArt::Normal);
        vorn = laufEnde + 0.056f;
    } else if (muendung == "kompensator") {
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.004f}, 0.025f, 0.008f, STIFT, InstanzArt::WaffenBlank);
        b.stahl({0.0f, 0.010f, laufEnde + 0.028f}, {0.027f, 0.032f, 0.048f}, STAHL);
        b.teil({0.0f, 0.027f, laufEnde + 0.017f}, {0.012f, 0.004f, 0.010f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0f, 0.027f, laufEnde + 0.036f}, {0.012f, 0.004f, 0.010f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0f, 0.014f, laufEnde + 0.027f}, {0.029f, 0.006f, 0.010f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.053f}, 0.014f, 0.003f, SCHWARZ, InstanzArt::Normal);
        vorn = laufEnde + 0.052f;
    } else if (muendung == "feuerdaempfer") {
        // Drei lange Zinken mit rundem Kragen.
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.008f}, 0.029f, 0.016f, STAHL);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.017f}, 0.026f, 0.006f, DUNKEL);
        b.stahl({0.0f, 0.021f, laufEnde + 0.046f}, {0.007f, 0.0055f, 0.068f}, DUNKEL);
        b.stahl({-0.0105f, 0.004f, laufEnde + 0.046f}, {0.0055f, 0.007f, 0.068f}, DUNKEL);
        b.stahl({0.0105f, 0.004f, laufEnde + 0.046f}, {0.0055f, 0.007f, 0.068f}, DUNKEL);
        vorn = laufEnde + 0.08f;
    } else if (muendung == "choke_eng") {
        // Schlanke runde Verlängerung mit geriffeltem Bund (Schrotflinte).
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.035f}, 0.025f, 0.070f, STAHL);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.011f}, 0.030f, 0.010f, DUNKEL);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.056f}, 0.030f, 0.014f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.071f}, 0.016f, 0.003f, SCHWARZ, InstanzArt::Normal);
        vorn = laufEnde + 0.07f;
    } else if (muendung == "choke_weit") {
        // Runder Trichter mit abgestuften Ringen.
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.014f}, 0.028f, 0.028f, STAHL);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.038f}, 0.036f, 0.024f, STAHL);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.056f}, 0.044f, 0.016f, DUNKEL);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.065f}, 0.032f, 0.003f, SCHWARZ, InstanzArt::Normal);
        vorn = laufEnde + 0.065f;
    } else if (!muendung.empty()) {
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.03f}, 0.032f, 0.06f, STAHL);
        vorn = laufEnde + 0.06f;
    } else {
        // Klassischer A2-Mündungsfeuerdämpfer (rund mit kleinen Schlitzen).
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.005f}, 0.024f, 0.010f, STAHL);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.025f}, 0.025f, 0.036f, DUNKEL);
        b.teil({0.0f, 0.019f, laufEnde + 0.026f}, {0.005f, 0.007f, 0.018f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0f, 0.014f, laufEnde + 0.026f}, {0.026f, 0.004f, 0.018f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.zylinderZ({0.0f, 0.010f, laufEnde + 0.045f}, 0.013f, 0.003f, SCHWARZ, InstanzArt::Normal);
        vorn = laufEnde + 0.045f;
    }
    return vorn;
}

// Schaft (bei leerem Slot der taktische SOPMOD/Crane-Schaft des Sturmgewehrs).
void zeichneSchaft(Bauer& b, const std::string& schaft, unsigned int kunststoff) {
    if (schaft == "schaft_leicht") {
        // Minimalistischer Skelett-Schaft mit Pufferrohr, schräger Strebe und schlanker Kappe.
        b.zylinderZ({0.0f, 0.008f, -0.125f}, 0.032f, 0.020f, STAHL); // Kronenmutter (satt angedockt)
        b.zylinderZ({0.0f, 0.008f, -0.215f}, 0.020f, 0.185f, DUNKEL);
        b.stahl({0.0f, -0.038f, -0.245f}, {0.012f, 0.012f, 0.145f}, DUNKEL, drehungX(-0.36f));
        b.polymer({0.0f, -0.028f, -0.312f}, {0.030f, 0.098f, 0.020f}, kunststoff);
        b.polymer({0.0f, -0.028f, -0.324f}, {0.031f, 0.100f, 0.009f}, GUMMI);
        b.zylinderX({-0.015f, -0.014f, -0.312f}, 0.010f, 0.006f, STIFT, InstanzArt::WaffenBlank); // QD-Buchse bündig in Kappe
    } else if (schaft == "schaft_schwer") {
        // Präzisions-Schaft mit verstellbarer Wangenauflage, Rändelrad und dicker Kappe.
        b.zylinderZ({0.0f, 0.008f, -0.125f}, 0.034f, 0.022f, STAHL);
        b.polymer({0.0f, -0.012f, -0.225f}, {0.046f, 0.084f, 0.205f}, kunststoff);
        b.keil({0.0f, -0.068f, -0.255f}, {0.040f, 0.036f, 0.140f}, kunststoff, drehungX(PI),
               InstanzArt::WaffenPolymer);
        b.polymer({0.0f, 0.036f, -0.220f}, {0.036f, 0.018f, 0.120f}, b.ton(kunststoff, 0.78f)); // Wangenauflage
        b.zylinderY({0.0f, 0.022f, -0.185f}, 0.008f, 0.026f, STIFT, InstanzArt::WaffenBlank);     // Führungsstange
        b.zylinderY({0.0f, 0.022f, -0.255f}, 0.008f, 0.026f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({0.0f, -0.004f, -0.295f}, 0.018f, 0.050f, DUNKEL); // Verstellrad
        b.polymer({0.0f, -0.030f, -0.332f}, {0.048f, 0.118f, 0.024f}, GUMMI);
    } else if (schaft == "schaft_ohne") {
        b.stahl({0.0f, -0.002f, -0.128f}, {0.042f, 0.054f, 0.020f}, DUNKEL);
        b.zylinderZ({0.0f, 0.006f, -0.141f}, 0.024f, 0.009f, STAHL);
        b.zylinderZ({0.0f, 0.006f, -0.147f}, 0.012f, 0.005f, STIFT, InstanzArt::WaffenBlank); // QD-Ring
    } else if (schaft == "schaft_sturm") {
        // Eingeschobener PDW-Drahtschaft mit Doppelstangen und minimalistischer L-Schaftkappe.
        b.stahl({0.0f, -0.002f, -0.128f}, {0.044f, 0.052f, 0.022f}, DUNKEL);
        b.zylinderZ({-0.019f, 0.002f, -0.202f}, 0.009f, 0.145f, VERSCHLUSS, InstanzArt::WaffenBlank);
        b.zylinderZ({0.019f, 0.002f, -0.202f}, 0.009f, 0.145f, VERSCHLUSS, InstanzArt::WaffenBlank);
        b.polymer({0.0f, -0.018f, -0.278f}, {0.044f, 0.088f, 0.016f}, kunststoff);
        b.polymer({0.0f, -0.018f, -0.289f}, {0.046f, 0.092f, 0.008f}, GUMMI);
        b.zylinderX({-0.022f, 0.002f, -0.268f}, 0.010f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    } else {
        // Taktischer Crane-/SOPMOD-Schaft mit Pufferrohr, Kronenmutter, Wangenwulst und Verstellhebel.
        b.zylinderZ({0.0f, 0.008f, -0.126f}, 0.034f, 0.014f, STAHL);                                    // Kronenmutter
        b.zylinderZ({0.0f, 0.008f, -0.190f}, 0.027f, 0.125f, DUNKEL);                                   // Pufferrohr
        b.zylinderZ({-0.015f, 0.004f, -0.242f}, 0.022f, 0.150f, kunststoff, InstanzArt::WaffenPolymer); // Wangenwulst links
        b.zylinderZ({0.015f, 0.004f, -0.242f}, 0.022f, 0.150f, kunststoff, InstanzArt::WaffenPolymer);  // Wangenwulst rechts
        b.polymer({0.0f, -0.004f, -0.245f}, {0.038f, 0.050f, 0.155f}, kunststoff);
        // Schräge Unterstrebe (steigt nach vorn zum Pufferrohr an!) + Verstellhebel
        b.polymer({0.0f, -0.046f, -0.258f}, {0.028f, 0.020f, 0.132f}, b.ton(kunststoff, 0.85f), drehungX(-0.30f));
        b.stahl({0.0f, -0.036f, -0.228f}, {0.022f, 0.014f, 0.042f}, DUNKEL, drehungX(-0.24f));  // Verstellhebel
        b.zylinderX({-0.021f, 0.000f, -0.282f}, 0.011f, 0.004f, STIFT, InstanzArt::WaffenBlank); // QD-Riemenbuchse
        // Konturierte Gummi-Schaftkappe mit Rippen
        b.polymer({0.0f, -0.028f, -0.324f}, {0.042f, 0.106f, 0.020f}, GUMMI);
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.060f + 0.022f * static_cast<float>(i), -0.335f}, {0.036f, 0.007f, 0.005f}, SCHWARZ,
                      Mat4{}, Form::Quader);
        }
    }
}

// Pistolengriff (bei leerem Slot der konturierte Standardgriff; neigt sich unten nach hinten).
void zeichneGriff(Bauer& b, const std::string& griff, unsigned int kunststoff) {
    const Mat4 neig = drehungX(0.28f);
    if (griff == "griff_ergonomisch") {
        b.polymer({0.0f, -0.080f, -0.075f}, {0.038f, 0.098f, 0.050f}, kunststoff, neig);
        b.polymer({0.0f, -0.080f, -0.075f}, {0.041f, 0.068f, 0.034f}, b.ton(kunststoff, 0.82f), neig);
        b.polymer({0.0f, -0.040f, -0.105f}, {0.042f, 0.014f, 0.030f}, kunststoff);
        b.polymer({0.0f, -0.123f, -0.089f}, {0.042f, 0.012f, 0.054f}, GUMMI, neig);
    } else {
        b.polymer({0.0f, -0.078f, -0.075f}, {0.033f, 0.092f, 0.044f}, kunststoff, neig);
        b.polymer({0.0f, -0.080f, -0.075f}, {0.0355f, 0.064f, 0.030f}, b.ton(kunststoff, 0.82f), neig);
        b.polymer({0.0f, -0.070f, -0.052f}, {0.022f, 0.010f, 0.007f}, kunststoff, neig); // Fingerrille
        b.polymer({0.0f, -0.122f, -0.088f}, {0.036f, 0.009f, 0.046f}, GUMMI, neig);      // Bodenkappe
        if (griff == "griffband") {
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.054f - 0.025f * static_cast<float>(i), -0.068f - 0.007f * static_cast<float>(i)},
                          {0.038f, 0.012f, 0.048f}, 0x8F7F5E, neig);
            }
            // In der Hand verdeckt die Hand den Griff: Das Band läuft deshalb links am Gehäuse
            // über dem Griff weiter (dort, wo der Daumen liegt), damit man es auch in der Hand sieht.
            b.polymer({-0.0215f, -0.024f, -0.080f}, {0.010f, 0.020f, 0.044f}, 0x8F7F5E);
        } else if (griff == "griff_schnellziel") {
            // Schlankes Wettkampf-Schnellziel-Tape (tiefes Anthrazit mit markanten roten Wickelstreifen).
            b.polymer({0.0f, -0.078f, -0.075f}, {0.036f, 0.082f, 0.046f}, GUMMI, neig);
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.056f - 0.024f * static_cast<float>(i), -0.069f - 0.007f * static_cast<float>(i)},
                          {0.0385f, 0.009f, 0.0485f}, 0xC83A28, neig);
            }
            b.polymer({-0.0215f, -0.024f, -0.080f}, {0.010f, 0.018f, 0.044f}, 0xC83A28); // Daumen-Akzent in der Hand
        } else if (!griff.empty()) {
            b.stahl({0.0f, -0.122f, -0.088f}, {0.038f, 0.010f, 0.050f}, STAHL, neig);
        }
    }
}

// Abzugsbügel, Abzug und Marken links am Gehäuse (Match-Abzug, Feuermodus-Umbau).
void zeichneAbzug(Bauer& b, const std::string& abzug) {
    b.stahl({0.0f, -0.066f, -0.018f}, {0.012f, 0.0055f, 0.058f}, DUNKEL); // Abzugsbügel unten
    b.stahl({0.0f, -0.052f, 0.011f}, {0.012f, 0.028f, 0.006f}, DUNKEL, drehungX(0.18f)); // Bügel vorn
    b.stahl({0.0f, -0.050f, -0.022f}, {0.0055f, 0.022f, 0.0065f}, abzug == "abzug_match" ? 0xC43A2E : STIFT,
            drehungX(-0.22f));
    b.zylinderX({-0.0215f, -0.010f, -0.045f}, 0.011f, 0.008f, STIFT, InstanzArt::WaffenBlank); // Feuerwahl-Achse links
    if (abzug == "abzug_match") {
        // Roter Abzugsstift an der linken Gehäuseseite: Den Abzug selbst verdeckt in der Hand das Gehäuse.
        b.zylinderX({-0.0215f, -0.020f, -0.022f}, 0.012f, 0.010f, 0xC8372B);
        b.stahl({-0.0225f, -0.020f, -0.004f}, {0.008f, 0.006f, 0.018f}, 0xC8372B, Mat4{}, Form::Quader);
    }
    if (abzug == "abzug_umbau") {
        b.stahl({-0.0245f, -0.010f, -0.055f}, {0.0045f, 0.008f, 0.026f}, GELB, drehungX(-0.6f));
        b.zylinderX({-0.0245f, -0.010f, -0.045f}, 0.012f, 0.004f, DUNKEL);
    } else if (!abzug.empty() && abzug != "abzug_match") {
        b.stahl({-0.0245f, -0.010f, -0.050f}, {0.004f, 0.010f, 0.016f}, GELB);
    } else {
        b.stahl({-0.0245f, -0.010f, -0.054f}, {0.0035f, 0.006f, 0.019f}, DUNKEL, drehungX(-0.35f)); // Sicherung
    }
}

// Eine Optik (nicht leer). Liefert die Höhe der Visierlinie (im Raum des Sturmgewehrs).
float zeichneOptik(Bauer& b, const std::string& optik) {
    if (optik == "rotpunkt") {
        // Kompakter Reflex-Rahmen mit Klemmfuß, flachem Emitter und Helligkeitsrad.
        // Ammar, 24.11.2026 (Mängelliste M5e): das alte Design behalten und verschönern, dazu zweimal „weniger
        // Höhe“ und einmal „weniger Breite“; gewählt hat er die Variante „Flach und breit“. Der Rahmen ist jetzt
        // 19 mm hoch und 35 mm breit (vorher 38 x 38 mm), die oberen Ecken sind abgeschrägt, und der Emitter liegt
        // flach, statt von unten ins Fenster zu ragen. Die Visierlinie liegt 10,5 mm tiefer als vorher.
        const float z0 = -0.010f, y = 0.0675f, oben = 0.078f, a = 0.016f;
        b.stahl({0.0f, 0.054f, z0}, {0.030f, 0.010f, 0.054f}, DUNKEL);                                // Klemmfuß
        b.stahl({-0.0160f, 0.0525f, z0}, {0.0030f, 0.0070f, 0.042f}, STAHL);                          // Klemmleiste
        b.zylinderX({-0.0180f, 0.0525f, z0 - 0.008f}, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank); // Klemmschrauben
        b.zylinderX({-0.0180f, 0.0525f, z0 + 0.016f}, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        b.stahl({0.0f, 0.0590f, z0 - 0.026f}, {0.020f, 0.003f, 0.016f}, STAHL);                       // Emitter, flach
        b.zylinderX({0.0215f, 0.066f, z0 - 0.002f}, 0.013f, 0.007f, STAHL);                           // Helligkeitsrad
        b.zylinderX({0.0255f, 0.066f, z0 - 0.002f}, 0.008f, 0.002f, STIFT, InstanzArt::WaffenBlank);
        b.stahl({0.0f, 0.0580f, z0}, {2.0f * a + 0.0032f, 0.0030f, 0.032f}, DUNKEL);                  // breite Auflage
        for (float seite : {-1.0f, 1.0f}) {
            b.stahl({seite * a, 0.0655f, z0}, {0.0032f, 0.0140f, 0.028f}, DUNKEL, Mat4{}, Form::Quader); // Pfosten
            b.stahl({seite * (a - 0.003f), oben - 0.003f, z0}, {0.0032f, 0.0100f, 0.028f}, DUNKEL,
                    drehungZ(seite * 0.25f * PI), Form::Quader);                                      // schräge Ecke
        }
        b.stahl({0.0f, oben, z0}, {2.0f * (a - 0.006f) + 0.002f, 0.0032f, 0.028f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0f, oben + 0.0022f, z0}, {0.012f, 0.0014f, 0.020f}, STAHL);                        // Steg auf dem Dach
        return y;
    }
    if (optik == "rotpunkt_mini") {
        // Kleines offenes Fenster mit dünnem Rahmen direkt auf dem Schlitten der Pistole (M4).
        // Keine Scheibe: Ein Quader wäre undurchsichtig und verdeckte das Ziel.
        // Ammar, 24.11.2026: „deutlich kleiner dimensionieren. Kleiner als das Rotpunkt bei normalen Waffen.“
        // Der Rahmen ist jetzt 17 mm hoch und 27 mm breit (vorher 38 x 50 mm; das große Visier hat 19 x 35 mm),
        // die oberen Ecken sind abgeschrägt wie beim großen. Die Visierlinie liegt 9,5 mm tiefer als vorher.
        const float y = 0.0665f, oben = 0.0735f, a = 0.012f;
        b.stahl({0.0f, 0.0535f, -0.008f}, {0.026f, 0.0075f, 0.034f}, DUNKEL);
        b.zylinderY({-0.008f, 0.0575f, -0.019f}, 0.004f, 0.002f, STIFT, InstanzArt::WaffenBlank); // Montageschrauben
        b.zylinderY({0.008f, 0.0575f, -0.019f}, 0.004f, 0.002f, STIFT, InstanzArt::WaffenBlank);
        b.stahl({0.0f, 0.0585f, -0.002f}, {2.0f * a + 0.0025f, 0.004f, 0.012f}, DUNKEL, Mat4{}, Form::Quader);
        for (float seite : {-1.0f, 1.0f}) {
            b.stahl({seite * a, 0.0630f, -0.002f}, {0.0025f, 0.0130f, 0.012f}, DUNKEL, Mat4{}, Form::Quader);
            b.stahl({seite * (a - 0.002f), oben - 0.002f, -0.002f}, {0.0025f, 0.0068f, 0.012f}, DUNKEL,
                    drehungZ(seite * 0.25f * PI), Form::Quader);                                  // schräge Ecke
        }
        b.stahl({0.0f, oben, -0.002f}, {2.0f * (a - 0.004f) + 0.002f, 0.0025f, 0.012f}, DUNKEL, Mat4{}, Form::Quader);
        return y;
    }
    if (optik == "optik_mikro") {
        // Ultraleichtes offenes Wettkampf-Mikrovisier mit flacher Skelett-Montage und breiter Sichtöffnung.
        const float z0 = -0.008f, y = 0.0665f, oben = 0.0750f, a = 0.0155f;
        b.stahl({0.0f, 0.0525f, z0}, {0.025f, 0.0070f, 0.040f}, DUNKEL);
        b.stahl({0.0f, 0.0565f, z0}, {2.0f * a + 0.0024f, 0.0028f, 0.020f}, STAHL, Mat4{}, Form::Quader);
        b.stahl({0.0f, 0.0575f, z0 - 0.018f}, {0.014f, 0.0026f, 0.012f}, 0xC83A28); // roter Mikro-Emitter-Akzent
        for (float seite : {-1.0f, 1.0f}) {
            b.stahl({seite * a, 0.0645f, z0}, {0.0024f, 0.0140f, 0.014f}, DUNKEL, Mat4{}, Form::Quader);
            b.stahl({seite * (a - 0.0028f), oben - 0.0025f, z0}, {0.0024f, 0.0082f, 0.014f}, DUNKEL,
                    drehungZ(seite * 0.25f * PI), Form::Quader);
        }
        b.stahl({0.0f, oben, z0}, {2.0f * (a - 0.0055f) + 0.002f, 0.0024f, 0.014f}, DUNKEL, Mat4{}, Form::Quader);
        b.zylinderX({0.0175f, 0.0540f, z0}, 0.0065f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        return y;
    }
    if (optik == "holo") {
        // Holo-Visier mit Schutzhaube: hinten das Fenster in einer Haube mit nach vorn abfallenden Wangen, darunter
        // das Tastenfeld, vorn das flache Batteriefach, links die große Klemmschraube und das gelbe Warnschild.
        // Ammar, 24.11.2026 (Mängelliste M5e), mit drei Fotos als Vorlage: „Das Holo Visier soll auch ein redesign
        // bekommen sodass es so aussieht wie auf den Bildern. Dimension gleich wie rotpunkt.“ Nach dem ersten Bild:
        // „Ein bisschen höher und weniger Breite beim Holo bitte.“ Der Rahmen ist deshalb 4 mm höher und 3,6 mm
        // schmaler als der des Rotpunkts (23 x 32 mm; das alte Holo hatte 46 x 48 mm), die Visierlinie liegt mitten
        // im Fenster, 2 mm über der des Rotpunkts. Alles vor dem Fenster bleibt unter der Fensterkante, sonst
        // ragte es beim Zielen ins Bild. Keine Scheibe: Das Spiel zeichnet nichts durchsichtig.
        const float y = 0.0695f, oben = 0.082f, a = 0.0140f, wand = 0.0036f, aussen = a + 0.5f * wand;
        const float hinten = -0.030f, haubeTiefe = 0.028f, haubeZ = hinten + 0.5f * haubeTiefe;
        const float haubeVorn = hinten + haubeTiefe;
        b.stahl({0.0f, 0.0520f, 0.004f}, {2.0f * aussen, 0.0060f, 0.068f}, DUNKEL);                    // Unterteil
        b.stahl({0.0f, 0.0558f, 0.018f}, {2.0f * aussen - 0.006f, 0.0055f, 0.036f}, STAHL);            // Batteriefach
        b.stahl({0.0f, 0.0535f, 0.0405f}, {2.0f * aussen - 0.004f, 0.0088f, 0.005f}, DUNKEL);          // Deckel vorn
        b.blank({0.0f, 0.0535f, 0.0436f}, {0.0050f, 0.0060f, 0.0014f}, STIFT);                         // Riegel
        // Haube: Sims, zwei Wände, abgeschrägte Ecken, Dach. Vorn fallen die Wangen schräg zum Batteriefach ab.
        // Das Sims reicht bis 61 mm: 1,5 mm tiefer schaute bei der Schrotflinte das Messingkorn unten ins Fenster.
        b.stahl({0.0f, 0.0580f, haubeZ}, {2.0f * aussen, 0.0060f, haubeTiefe}, DUNKEL, Mat4{}, Form::Quader);
        const float wandOben = oben - 0.0035f, wangeOben = oben - 0.002f;
        for (float seite : {-1.0f, 1.0f}) {
            b.stahl({seite * a, 0.5f * (0.0565f + wandOben), haubeZ}, {wand, wandOben - 0.0565f, haubeTiefe}, DUNKEL,
                    Mat4{}, Form::Quader);
            b.stahl({seite * (a - 0.002f), oben - 0.002f, haubeZ}, {wand, 0.0075f, haubeTiefe}, DUNKEL,
                    drehungZ(seite * 0.25f * PI), Form::Quader);                                       // schräge Ecke
            b.keil({seite * a, 0.5f * (0.0570f + wangeOben), haubeVorn + 0.010f}, {wand, wangeOben - 0.0570f, 0.020f},
                   DUNKEL, drehungY(PI));                                                              // Wange
        }
        b.stahl({0.0f, oben, haubeZ}, {2.0f * (a - 0.004f) + 0.002f, wand, haubeTiefe}, DUNKEL, Mat4{}, Form::Quader);
        // Tastenfeld hinten unter dem Fenster: zwei Pfeiltasten, eine runde Taste, zwei Schrauben.
        b.teil({0.0f, 0.0540f, hinten - 0.0006f}, {0.0246f, 0.0082f, 0.0012f}, GUMMI, Mat4{}, InstanzArt::WaffenPolymer);
        for (float seite : {-1.0f, 1.0f}) {
            b.teil({seite * 0.0072f, 0.0527f, hinten - 0.0015f}, {0.0060f, 0.0042f, 0.0012f}, 0x3A3F46, Mat4{},
                   InstanzArt::WaffenPolymer, Form::Fase);
            b.zylinderZ({seite * 0.0098f, 0.0566f, hinten - 0.0013f}, 0.0026f, 0.0010f, STIFT, InstanzArt::WaffenBlank);
        }
        b.zylinderZ({0.0f, 0.0556f, hinten - 0.0015f}, 0.0046f, 0.0014f, 0x3A3F46, InstanzArt::WaffenPolymer);
        // Links: große Klemmschraube mit Schlitz, zwei kleine Schrauben, gelbes Warnschild an der Haube.
        b.zylinderX({-(aussen + 0.0024f), 0.0530f, 0.010f}, 0.0100f, 0.0050f, STAHL);
        b.teil({-(aussen + 0.0051f), 0.0530f, 0.010f}, {0.0008f, 0.0014f, 0.0085f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.zylinderX({-(aussen + 0.0004f), 0.0520f, -0.020f}, 0.0030f, 0.0020f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({-(aussen + 0.0004f), 0.0520f, 0.030f}, 0.0030f, 0.0020f, STIFT, InstanzArt::WaffenBlank);
        b.teil({-aussen - 0.0002f, 0.0670f, haubeZ}, {0.0008f, 0.0062f, 0.0140f}, GELB, Mat4{}, InstanzArt::Normal);
        b.teil({-aussen - 0.0006f, 0.0689f, haubeZ}, {0.0006f, 0.0014f, 0.0120f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        // Rechts: die zwei Verstellschrauben für Höhe und Seite.
        b.zylinderX({aussen + 0.0006f, 0.0675f, haubeZ - 0.006f}, 0.0062f, 0.0016f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({aussen + 0.0006f, 0.0675f, haubeZ + 0.006f}, 0.0062f, 0.0016f, STIFT, InstanzArt::WaffenBlank);
        return y;
    }
    if (optik == "waermebild") {
        const float y = 0.090f;
        b.polymer({0.0f, y, 0.01f}, {0.054f, 0.054f, 0.145f}, 0x2F3A33);
        b.zylinderZ({0.0f, y, 0.086f}, 0.048f, 0.024f, DUNKEL);
        b.zylinderZ({0.0f, y, 0.095f}, 0.051f, 0.006f, STAHL);                         // Fokusring
        b.zylinderZ({0.0f, y, 0.099f}, 0.040f, 0.005f, 0x4E2E68, InstanzArt::Glas);    // Germanium-Linse
        b.zylinderZ({0.0f, y, -0.068f}, 0.038f, 0.022f, GUMMI, InstanzArt::WaffenPolymer); // Augenmuschel
        b.zylinderZ({0.0f, y, -0.080f}, 0.028f, 0.004f, GLAS, InstanzArt::Glas);
        b.stahl({0.0f, y + 0.031f, 0.0f}, {0.024f, 0.010f, 0.046f}, DUNKEL);           // Bedienfeld
        for (int i = 0; i < 3; ++i) {
            b.zylinderY({-0.006f + 0.006f * static_cast<float>(i), y + 0.037f, 0.0f}, 0.0045f, 0.003f, STIFT,
                        InstanzArt::WaffenBlank); // Tasten
        }
        b.stahl({0.0f, 0.056f, 0.01f}, {0.032f, 0.014f, 0.095f}, DUNKEL);
        b.zylinderX({-0.018f, 0.056f, -0.020f}, 0.008f, 0.005f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({-0.018f, 0.056f, 0.040f}, 0.008f, 0.005f, STIFT, InstanzArt::WaffenBlank);
        return y;
    }
    // Zielfernrohr: rundes Rohr mit weich abgestuftem Objektiv & Okular, glänzenden Linsen, Türmen und Klemmringen.
    float laenge = 0.17f, dicke = 0.033f;
    const bool quickscope = optik == "zielfernrohr_quickscope";
    if (optik == "zielfernrohr_kurz") laenge = 0.12f;
    else if (quickscope) {
        laenge = 0.145f;
        dicke = 0.034f;
    } else if (optik == "zielfernrohr_lang") {
        laenge = 0.25f;
        dicke = 0.037f;
    }
    const float y = 0.088f, mitteZ = 0.02f;
    b.zylinderZ({0.0f, y, mitteZ}, dicke, laenge, DUNKEL);                                                     // Hauptrohr
    b.zylinderZ({0.0f, y, mitteZ + 0.5f * laenge + 0.004f}, dicke + 0.008f, 0.014f, DUNKEL);                   // Übergang vorn
    b.zylinderZ({0.0f, y, mitteZ + 0.5f * laenge + 0.024f}, dicke + 0.016f, 0.036f, DUNKEL);                   // Objektiv
    b.zylinderZ({0.0f, y, mitteZ + 0.5f * laenge + 0.042f}, dicke + 0.009f, 0.004f, GLAS, InstanzArt::Glas);   // Linse vorn
    b.zylinderZ({0.0f, y, mitteZ - 0.5f * laenge - 0.005f}, dicke + 0.006f, 0.012f, quickscope ? BRONZE : STAHL); // Zoom-Ring
    if (quickscope) {
        // Schnellverstell-Hebel & Bronze-Ring am Quickscope-Zielfernrohr
        b.stahl({0.018f, y + 0.014f, mitteZ - 0.5f * laenge - 0.005f}, {0.006f, 0.016f, 0.006f}, BRONZE, drehungZ(-0.6f));
        b.zylinderZ({0.0f, y, mitteZ + 0.5f * laenge + 0.036f}, dicke + 0.0175f, 0.004f, BRONZE);
    }
    b.zylinderZ({0.0f, y, mitteZ - 0.5f * laenge - 0.020f}, dicke + 0.010f, 0.024f, DUNKEL);                   // Okular
    b.zylinderZ({0.0f, y, mitteZ - 0.5f * laenge - 0.032f}, dicke + 0.003f, 0.004f, GLAS, InstanzArt::Glas);   // Linse hinten
    // Verstelltürme mit silbernem Skalenring
    b.zylinderY({0.0f, y + 0.5f * dicke + 0.007f, mitteZ}, 0.017f, 0.015f, STAHL);
    b.zylinderY({0.0f, y + 0.5f * dicke + 0.003f, mitteZ}, 0.018f, 0.0025f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({0.5f * dicke + 0.007f, y, mitteZ}, 0.017f, 0.015f, STAHL);
    b.zylinderX({0.5f * dicke + 0.003f, y, mitteZ}, 0.018f, 0.0025f, STIFT, InstanzArt::WaffenBlank);
    for (float z : {mitteZ - 0.30f * laenge, mitteZ + 0.30f * laenge}) {
        b.stahl({0.0f, 0.060f, z}, {0.024f, 0.024f, 0.016f}, STAHL);
        b.zylinderZ({0.0f, y, z}, dicke + 0.008f, 0.016f, STAHL);
        b.zylinderX({-0.014f, 0.056f, z}, 0.006f, 0.004f, STIFT, InstanzArt::WaffenBlank); // Ring-Klemmschraube
    }
    return y;
}

// Magazin am Schacht des Sturmgewehrs (versatz: herausgezogen beim Nachladen). Liefert die Unterkante.
float zeichneMagazin(Bauer& b, const std::string& magazin, Vec3 versatz) {
    float magazinUnten = -0.150f;
    if (magazin == "trommel") {
        b.stahl(Vec3{0.0f, -0.060f, 0.035f} + versatz, {0.028f, 0.052f, 0.052f}, DUNKEL);
        b.zylinderX(Vec3{0.0f, -0.135f, 0.045f} + versatz, 0.120f, 0.056f, STAHL);
        b.zylinderX(Vec3{0.0f, -0.135f, 0.045f} + versatz, 0.096f, 0.060f, DUNKEL);
        b.zylinderX(Vec3{0.0f, -0.135f, 0.045f} + versatz, 0.044f, 0.067f, STAHL);
        b.zylinderX(Vec3{0.0f, -0.135f, 0.045f} + versatz, 0.018f, 0.071f, STIFT, InstanzArt::WaffenBlank); // Spannwelle
        magazinUnten = -0.200f;
    } else if (magazin == "doppelmagazin") {
        const Mat4 neig = drehungX(-0.14f);
        b.stahl(Vec3{-0.015f, -0.088f, 0.037f} + versatz, {0.025f, 0.125f, 0.055f}, DUNKEL, neig);
        b.stahl(Vec3{0.017f, -0.104f, 0.039f} + versatz, {0.025f, 0.125f, 0.055f}, STAHL, neig);
        b.polymer(Vec3{0.001f, -0.110f, 0.039f} + versatz, {0.064f, 0.020f, 0.061f}, 0x5A5C45, neig);
        b.zylinderX(Vec3{-0.032f, -0.110f, 0.039f} + versatz, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        magazinUnten = -0.168f;
    } else if (magazin == "magazin_kompakt") {
        // Kurzes, leichtes 20-Schuss-Polymer-Kurzmagazin mit Ranger-Zuglasche unten.
        b.polymer(Vec3{0.0f, -0.072f, 0.036f} + versatz, {0.026f, 0.068f, 0.052f}, DUNKEL, drehungX(-0.04f));
        b.polymer(Vec3{0.0f, -0.107f, 0.038f} + versatz, {0.031f, 0.010f, 0.057f}, GUMMI, drehungX(-0.04f));
        b.stahl(Vec3{0.0f, -0.118f, 0.038f} + versatz, {0.018f, 0.012f, 0.022f}, STIFT, drehungX(-0.04f)); // Zugöse
        magazinUnten = -0.118f;
    } else if (!magazin.empty()) {
        // Erweitertes gebogenes STANAG/PMAG (unten nach vorn gekrümmt, nahtlos).
        b.polymer(Vec3{0.0f, -0.084f, 0.036f} + versatz, {0.027f, 0.092f, 0.054f}, DUNKEL, drehungX(-0.10f));
        b.polymer(Vec3{0.0f, -0.160f, 0.052f} + versatz, {0.027f, 0.090f, 0.054f}, DUNKEL, drehungX(-0.26f));
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer(Vec3{0.0f, -0.124f - 0.025f * f, 0.043f + 0.0065f * f} + versatz, {0.0295f, 0.007f, 0.046f}, STAHL,
                      drehungX(-0.24f), Form::Quader);
        }
        b.stahl(Vec3{0.0f, -0.204f, 0.064f} + versatz, {0.032f, 0.011f, 0.060f}, STAHL, drehungX(-0.26f));
        magazinUnten = -0.205f;
    } else {
        // Standard-30-Schuss-Magazin (sauber nach vorn gebogen, nahtloser Übergang).
        b.stahl(Vec3{0.0f, -0.074f, 0.036f} + versatz, {0.027f, 0.070f, 0.054f}, DUNKEL, drehungX(-0.08f));
        b.stahl(Vec3{0.0f, -0.124f, 0.044f} + versatz, {0.027f, 0.064f, 0.054f}, DUNKEL, drehungX(-0.22f));
        b.stahl(Vec3{0.0f, -0.098f, 0.040f} + versatz, {0.0295f, 0.056f, 0.014f}, STAHL, drehungX(-0.15f), Form::Quader);
        b.stahl(Vec3{0.0f, -0.155f, 0.052f} + versatz, {0.032f, 0.010f, 0.059f}, STAHL, drehungX(-0.22f));
    }
    return magazinUnten;
}

// Farbige Marke links am Gehäuse: zeigt die Munitionsart (das Magazin sieht man in der Hand kaum).
void zeichneMunitionsMarke(Bauer& b, unsigned int farbe) {
    b.polymer({-0.0245f, 0.014f, 0.070f}, {0.004f, 0.022f, 0.040f}, farbe);
    b.stahl({-0.0245f, 0.014f, 0.070f}, {0.005f, 0.008f, 0.050f}, SCHWARZ, Mat4{}, Form::Quader);
}

// Unterlauf-Teil. Liefert, wo die linke Hand greift (im Raum des Sturmgewehrs).
Vec3 zeichneUnterlauf(Bauer& b, WaffenModell& modell, const std::string& unterlauf, float zweibeinAnteil,
                      unsigned int kunststoff) {
    Vec3 linkeHand{-0.004f, -0.030f, 0.20f};
    if (unterlauf == "vertikalgriff") {
        b.stahl({0.0f, -0.028f, 0.24f}, {0.030f, 0.012f, 0.038f}, DUNKEL);
        b.zylinderX({-0.016f, -0.028f, 0.24f}, 0.006f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderY({0.0f, -0.072f, 0.24f}, 0.026f, 0.082f, kunststoff, InstanzArt::WaffenPolymer);
        for (int i = 0; i < 4; ++i) {
            b.zylinderY({0.0f, -0.048f - 0.014f * static_cast<float>(i), 0.24f}, 0.0282f, 0.005f, b.ton(kunststoff, 0.78f),
                        InstanzArt::WaffenPolymer);
        }
        b.zylinderY({0.0f, -0.112f, 0.24f}, 0.029f, 0.009f, GUMMI, InstanzArt::WaffenPolymer);
        linkeHand = {-0.004f, -0.072f, 0.24f};
    } else if (unterlauf == "winkelgriff") {
        b.stahl({0.0f, -0.028f, 0.235f}, {0.028f, 0.010f, 0.105f}, DUNKEL);
        b.polymer({0.0f, -0.044f, 0.235f}, {0.0256f, 0.028f, 0.105f}, kunststoff, drehungX(-0.36f));
        b.polymer({0.0f, -0.044f, 0.285f}, {0.026f, 0.026f, 0.016f}, GUMMI); // Handstopp vorn
        linkeHand = {-0.004f, -0.050f, 0.215f};
    } else if (unterlauf == "handstopp") {
        // Ultraleichter CNC-Skelett-Handstopp: flache Schiene mit gebogenem Fingerhaken vorn & Barrikaden-Anschlag.
        b.stahl({0.0f, -0.027f, 0.245f}, {0.024f, 0.007f, 0.090f}, DUNKEL);
        b.stahl({0.0f, -0.042f, 0.278f}, {0.020f, 0.026f, 0.018f}, kunststoff, drehungX(-0.42f)); // vorderer Fingerhaken
        b.stahl({0.0f, -0.036f, 0.212f}, {0.018f, 0.016f, 0.014f}, STAHL, drehungX(0.30f));      // hinterer Anschlag
        b.zylinderX({0.0f, -0.027f, 0.245f}, 0.0055f, 0.026f, STIFT, InstanzArt::WaffenBlank);
        linkeHand = {-0.004f, -0.040f, 0.228f};
    } else if (unterlauf == "zweibein") {
        // Zwei runde Beine mit Gelenkblock, Federringen und Gummifüßen.
        const float auf = std::clamp(zweibeinAnteil, 0.0f, 1.0f);
        b.stahl({0.0f, -0.030f, 0.32f}, {0.042f, 0.014f, 0.028f}, STAHL);
        b.zylinderX({0.0f, -0.034f, 0.32f}, 0.010f, 0.048f, STIFT, InstanzArt::WaffenBlank); // Gelenkachse
        for (float seite : {-1.0f, 1.0f}) {
            const Mat4 gelenk = verschiebung({seite * 0.018f, -0.034f, 0.32f}) * drehungZ(seite * 0.30f * auf) *
                                drehungX(-1.45f * auf);
            b.roh(gelenk * verschiebung({0.0f, 0.0f, -0.07f}) * drehungX(0.5f * PI) * skalierung({0.012f, 0.13f, 0.012f}),
                  DUNKEL, InstanzArt::WaffenStahl, Form::Zylinder);
            b.roh(gelenk * verschiebung({0.0f, 0.0f, -0.155f}) * drehungX(0.5f * PI) * skalierung({0.009f, 0.10f, 0.009f}),
                  STIFT, InstanzArt::WaffenBlank, Form::Zylinder); // ausziehbares Innenrohr
            b.roh(gelenk * verschiebung({0.0f, 0.0f, -0.205f}) * skalierung({0.017f, 0.013f, 0.015f}), GUMMI,
                  InstanzArt::WaffenPolymer, Form::Fase);
        }
    } else if (unterlauf == "granatwerfer") {
        b.zylinderZ({0.0f, -0.052f, 0.25f}, 0.044f, 0.23f, STAHL);
        b.zylinderZ({0.0f, -0.052f, 0.185f}, 0.048f, 0.095f, kunststoff, InstanzArt::WaffenPolymer); // gerippter Griff
        for (int i = 0; i < 4; ++i) {
            b.zylinderZ({0.0f, -0.052f, 0.155f + 0.020f * static_cast<float>(i)}, 0.050f, 0.006f, b.ton(kunststoff, 0.72f),
                        InstanzArt::WaffenPolymer);
        }
        b.zylinderZ({0.0f, -0.052f, 0.366f}, 0.036f, 0.006f, 0x0A0A0B, InstanzArt::Normal);
        b.stahl({0.0f, -0.050f, 0.115f}, {0.030f, 0.034f, 0.050f}, DUNKEL);
        b.stahl({0.0f, 0.040f, 0.16f}, {0.006f, 0.024f, 0.004f}, GELB, Mat4{}, Form::Quader);
        linkeHand = {-0.004f, -0.082f, 0.22f};
    } else if (unterlauf == "schrotflinte") {
        b.stahl({0.0f, -0.028f, 0.245f}, {0.024f, 0.016f, 0.16f}, DUNKEL); // Schienen-Klemmbrücke
        b.zylinderZ({0.0f, -0.044f, 0.27f}, 0.026f, 0.30f, STAHL);
        b.zylinderZ({0.0f, -0.068f, 0.24f}, 0.020f, 0.20f, DUNKEL);
        b.zylinderZ({0.0f, -0.068f, 0.20f}, 0.034f, 0.082f, kunststoff, InstanzArt::WaffenPolymer); // runde Mini-Pumpe
        b.zylinderZ({0.0f, -0.044f, 0.422f}, 0.018f, 0.006f, 0x0A0A0B, InstanzArt::Normal);
        linkeHand = {-0.004f, -0.078f, 0.20f};
    } else if (!unterlauf.empty()) {
        b.polymer({0.0f, -0.045f, 0.24f}, {0.030f, 0.030f, 0.10f}, kunststoff);
    }
    (void)modell;
    return linkeHand;
}

// Laser oder Lampe an der Seitenschiene. Liefert, wo der Strahl beginnt (im Raum des Sturmgewehrs).
Vec3 zeichneSeitenschiene(Bauer& b, const std::string& seite) {
    if (seite == "laser") {
        b.stahl({-0.024f, 0.012f, 0.298f}, {0.016f, 0.016f, 0.044f}, STAHL); // Seitenhalter-Klemmbrücke
        b.polymer({-0.038f, 0.012f, 0.298f}, {0.021f, 0.023f, 0.060f}, DUNKEL);
        b.zylinderZ({-0.038f, 0.016f, 0.328f}, 0.012f, 0.009f, STAHL);
        b.zylinderZ({-0.038f, 0.006f, 0.326f}, 0.009f, 0.007f, STAHL); // IR-Zweitlinse
        b.zylinderZ({-0.038f, 0.016f, 0.333f}, 0.007f, 0.003f, 0xFF2A1E, InstanzArt::Leuchtend);
        b.zylinderY({-0.038f, 0.025f, 0.292f}, 0.012f, 0.005f, STIFT, InstanzArt::WaffenBlank); // Modus-Rad
        return {-0.038f, 0.016f, 0.335f};
    }
    if (seite == "taktik_laser") {
        // Kompakter Taktik-Quickscope-Laser im schlanken FDE/Bronze-Gehäuse mit grüner Laserdiode.
        b.stahl({-0.024f, 0.012f, 0.302f}, {0.014f, 0.014f, 0.038f}, DUNKEL); // Seitenhalter-Klemmbrücke
        b.stahl({-0.036f, 0.012f, 0.302f}, {0.018f, 0.019f, 0.054f}, BRONZE);
        b.polymer({-0.036f, 0.012f, 0.280f}, {0.020f, 0.016f, 0.016f}, DUNKEL); // Druckschalter hinten
        b.zylinderZ({-0.036f, 0.014f, 0.330f}, 0.011f, 0.010f, DUNKEL);
        b.zylinderZ({-0.036f, 0.014f, 0.336f}, 0.007f, 0.003f, 0x38FF68, InstanzArt::Leuchtend); // grüne Linse
        b.zylinderY({-0.036f, 0.023f, 0.302f}, 0.010f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        return {-0.036f, 0.014f, 0.338f};
    }
    if (seite == "lampe") {
        b.stahl({-0.028f, 0.012f, 0.290f}, {0.012f, 0.016f, 0.036f}, STAHL); // Seitenhalter
        b.zylinderZ({-0.040f, 0.012f, 0.290f}, 0.024f, 0.078f, DUNKEL);
        b.zylinderZ({-0.040f, 0.012f, 0.249f}, 0.021f, 0.008f, GUMMI, InstanzArt::WaffenPolymer); // Druckschalter hinten
        b.zylinderZ({-0.040f, 0.012f, 0.335f}, 0.032f, 0.020f, STAHL);                           // Lampenkopf
        b.zylinderZ({-0.040f, 0.012f, 0.327f}, 0.034f, 0.004f, DUNKEL);                          // Kühlrippe
        b.zylinderZ({-0.040f, 0.012f, 0.346f}, 0.024f, 0.003f, 0xFFF4D6, InstanzArt::Leuchtend);
        return {-0.040f, 0.012f, 0.348f};
    }
    if (!seite.empty()) b.stahl({-0.038f, 0.012f, 0.30f}, {0.020f, 0.022f, 0.05f}, DUNKEL);
    return {-0.040f, 0.012f, 0.34f};
}

// Anhänger (M4b: eigener Platz; M5b: pendelt beim Laufen und Umsehen um die Öse; v9: +6 Trophäen-Anhänger).
void zeichneAnhaenger(Bauer& b, const std::string& form, unsigned int farbe, float pendel, float kipp) {
    const Vec3 oese{-0.026f, -0.016f, -0.095f};
    b.zylinderX(oese, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    const Mat4 altBasis = b.basis;
    const bool altEins = b.eins;
    const Mat4 schwenk = verschiebung(oese) * drehungZ(0.15f + pendel) * drehungX(kipp) * verschiebung(oese * -1.0f);
    b.setze(altEins ? schwenk : altBasis * schwenk);

    b.zylinderY({-0.026f, -0.031f, -0.095f}, 0.003f, 0.028f, STIFT, InstanzArt::WaffenBlank);
    if (form == "anhaenger_marke") {
        b.blank({-0.026f, -0.055f, -0.093f}, {0.003f, 0.026f, 0.017f}, farbe, drehungY(0.25f));
        b.blank({-0.028f, -0.057f, -0.098f}, {0.003f, 0.026f, 0.017f}, dunkler(farbe, 0.85f), drehungY(-0.35f));
    } else if (form == "anhaenger_wuerfel") {
        b.polymer({-0.026f, -0.054f, -0.095f}, {0.016f, 0.016f, 0.016f}, farbe, drehungY(0.6f));
        b.teil({-0.035f, -0.054f, -0.095f}, {0.002f, 0.004f, 0.004f}, 0xF2F2F2, drehungY(0.6f), InstanzArt::Normal);
        b.teil({-0.026f, -0.046f, -0.095f}, {0.004f, 0.002f, 0.004f}, 0xF2F2F2, drehungY(0.6f), InstanzArt::Normal);
    } else if (form == "anhaenger_stern") {
        for (int i = 0; i < 3; ++i) {
            b.blank({-0.026f, -0.056f, -0.095f}, {0.004f, 0.026f, 0.007f}, farbe,
                    drehungX(static_cast<float>(i) * PI / 3.0f));
        }
    } else if (form == "trophaee_juggernaut_helm") {
        // Mini-Juggernaut-Vollhelm: schwere oliv-braune Bombenanzug-Kuppel, Warnstreifen & leuchtendes Amber-Visier.
        const Vec3 c{-0.026f, -0.056f, -0.095f};
        constexpr unsigned int OLIV = 0x565440;
        constexpr unsigned int OLIV_DUNKEL = 0x3A382B;
        constexpr unsigned int WARN_GELB = 0xE6B824;
        b.zylinderY(c + Vec3{0.0f, 0.009f, 0.0f}, 0.015f, 0.006f, OLIV);            // obere Kuppel
        b.zylinderY(c + Vec3{0.0f, 0.002f, 0.0f}, 0.020f, 0.012f, OLIV);            // Haupthelm
        b.zylinderY(c + Vec3{0.0f, -0.006f, 0.0f}, 0.022f, 0.008f, OLIV_DUNKEL);    // schwerer Nackenschutz
        b.zylinderY(c + Vec3{0.0f, 0.006f, 0.0f}, 0.021f, 0.0025f, WARN_GELB, InstanzArt::Normal); // gelbes Warnband
        // Gepanzerter Visier-Rahmen + leuchtende Visier-Platte (nach außen zum Spieler zeigend)
        b.stahl(c + Vec3{-0.008f, 0.000f, 0.0f}, {0.006f, 0.011f, 0.015f}, DUNKEL);
        b.teil(c + Vec3{-0.0115f, 0.000f, 0.0f}, {0.002f, 0.0055f, 0.011f}, 0xFF981A, Mat4{}, InstanzArt::Leuchtend);
        // Seitliche Ohr-Kapseln / Schrauben
        b.zylinderZ(c + Vec3{0.0f, -0.001f, 0.010f}, 0.006f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderZ(c + Vec3{0.0f, -0.001f, -0.010f}, 0.006f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    } else if (form == "trophaee_rotes_fass") {
        // Mini-Explosivfass: karmesinroter Zylinder mit Metall-Sicken, schwarz-gelbem Warnring & Deckelstopfen.
        const Vec3 c{-0.026f, -0.057f, -0.095f};
        constexpr unsigned int ROT_FASS = 0xCC241C;
        constexpr unsigned int ROT_RAND = 0x941914;
        b.zylinderY(c, 0.016f, 0.025f, ROT_FASS, InstanzArt::Normal);
        // Gerippte Metall-Ringe oben, Mitte, unten
        b.zylinderY(c + Vec3{0.0f, 0.012f, 0.0f}, 0.0175f, 0.0024f, ROT_RAND, InstanzArt::WaffenStahl);
        b.zylinderY(c + Vec3{0.0f, -0.012f, 0.0f}, 0.0175f, 0.0024f, ROT_RAND, InstanzArt::WaffenStahl);
        b.zylinderY(c + Vec3{0.0f, 0.005f, 0.0f}, 0.0172f, 0.0018f, DUNKEL, InstanzArt::WaffenStahl);
        b.zylinderY(c + Vec3{0.0f, -0.005f, 0.0f}, 0.0172f, 0.0018f, DUNKEL, InstanzArt::WaffenStahl);
        // Leuchtend gelbes Warnband in der Mitte mit schwarzer Trennlinie
        b.zylinderY(c, 0.0168f, 0.0062f, 0xF2C220, InstanzArt::Leuchtend);
        b.zylinderY(c, 0.0171f, 0.0018f, SCHWARZ, InstanzArt::WaffenPolymer);
        // Deckel-Verschlüsse oben
        b.zylinderY(c + Vec3{0.003f, 0.0135f, 0.002f}, 0.003f, 0.0025f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderY(c + Vec3{-0.003f, 0.0135f, -0.002f}, 0.002f, 0.002f, STIFT, InstanzArt::WaffenBlank);
    } else if (form == "trophaee_sniper_patrone") {
        // Polierte .338-Lapua-Scharfschützenpatrone: Messinghülse + Kupfer-Spitzgeschoss nach unten.
        const Vec3 c{-0.026f, -0.059f, -0.095f};
        constexpr unsigned int MESSING = 0xD8B044;
        constexpr unsigned int MESSING_D = 0xAD862A;
        constexpr unsigned int KUPFER = 0xC86B34;
        b.zylinderY(c + Vec3{0.0f, 0.014f, 0.0f}, 0.0085f, 0.0022f, MESSING_D, InstanzArt::WaffenBlank); // Hülsenrand
        b.zylinderY(c + Vec3{0.0f, 0.012f, 0.0f}, 0.0068f, 0.0020f, DUNKEL, InstanzArt::WaffenStahl);    // Ausziehrille
        b.zylinderY(c + Vec3{0.0f, 0.004f, 0.0f}, 0.0082f, 0.0145f, MESSING, InstanzArt::WaffenBlank);   // Haupt-Hülse
        b.zylinderY(c + Vec3{0.0f, -0.0045f, 0.0f}, 0.0068f, 0.0032f, MESSING, InstanzArt::WaffenBlank); // Schulter
        b.zylinderY(c + Vec3{0.0f, -0.0075f, 0.0f}, 0.0054f, 0.0032f, MESSING_D, InstanzArt::WaffenBlank); // Hülsenhals
        // Kupfer-Geschoss mit zulaufender Spitze
        b.zylinderY(c + Vec3{0.0f, -0.0115f, 0.0f}, 0.0052f, 0.0055f, KUPFER, InstanzArt::WaffenBlank);
        b.zylinderY(c + Vec3{0.0f, -0.0155f, 0.0f}, 0.0038f, 0.0035f, KUPFER, InstanzArt::WaffenBlank);
        b.zylinderY(c + Vec3{0.0f, -0.0185f, 0.0f}, 0.0020f, 0.0030f, KUPFER, InstanzArt::WaffenBlank);
        b.zylinderY(c + Vec3{0.0f, -0.0205f, 0.0f}, 0.0010f, 0.0016f, VERSCHLUSS, InstanzArt::WaffenBlank); // Stahlspitze
    } else if (form == "trophaee_bomber_zuender") {
        // Entschärfter Sprengzünder: kompaktes dunkles Sprengpaket, blinkende rote LED, Status-LED & Antennenstummel.
        const Vec3 c{-0.026f, -0.056f, -0.095f};
        b.polymer(c, {0.012f, 0.022f, 0.017f}, DUNKEL);                                     // Zünder-Gehäuse
        b.stahl(c + Vec3{0.0f, 0.004f, 0.0f}, {0.0135f, 0.0035f, 0.0182f}, 0x4A4436);       // Halteband oben
        b.stahl(c + Vec3{0.0f, -0.005f, 0.0f}, {0.0135f, 0.0035f, 0.0182f}, 0x4A4436);      // Halteband unten
        // Bedienfeld auf beiden Seiten (-X sichtbar für Spieler)
        b.teil(c + Vec3{-0.0063f, 0.000f, 0.0f}, {0.0014f, 0.010f, 0.011f}, SCHWARZ, Mat4{}, InstanzArt::WaffenPolymer);
        // Leuchtende rote Zünder-LED + kleine orange Warn-LED
        b.zylinderX(c + Vec3{-0.0072f, 0.003f, 0.0025f}, 0.0036f, 0.0018f, 0xFF2018, InstanzArt::Leuchtend);
        b.zylinderX(c + Vec3{-0.0072f, -0.0025f, -0.0025f}, 0.0024f, 0.0016f, 0xFF981A, InstanzArt::Leuchtend);
        // Kippschalter & Antennen-Stummel oben
        b.zylinderY(c + Vec3{0.001f, 0.015f, 0.005f}, 0.0020f, 0.011f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderY(c + Vec3{0.001f, 0.021f, 0.005f}, 0.0034f, 0.0026f, 0xCC2820, InstanzArt::Normal);
    } else if (form == "trophaee_hardcore_schaedel") {
        // Hardcore-Schädel: scharf geschnittener Elfenbein-/Gold-Schädel mit dunklen Augenhöhlen & gekreuzten Akzenten.
        const Vec3 c{-0.026f, -0.056f, -0.095f};
        constexpr unsigned int ELFENBEIN = 0xE6DFCC;
        constexpr unsigned int KNOCHEN_D = 0xC2B89E;
        constexpr unsigned int GOLD_AKZENT = 0xD8AE38;
        // Gekreuzte goldene Akzent-Klingen hinter dem Schädel
        b.blank(c + Vec3{0.006f, 0.000f, 0.0f}, {0.0024f, 0.026f, 0.0042f}, GOLD_AKZENT, drehungX(0.75f));
        b.blank(c + Vec3{0.006f, 0.000f, 0.0f}, {0.0024f, 0.026f, 0.0042f}, GOLD_AKZENT, drehungX(-0.75f));
        // Schädeldach, Stirn, Wangenknochen und Unterkiefer
        b.teil(c + Vec3{0.0f, 0.004f, 0.0f}, {0.015f, 0.014f, 0.016f}, ELFENBEIN, Mat4{}, InstanzArt::Normal, Form::Fase);
        b.teil(c + Vec3{-0.001f, -0.001f, 0.0f}, {0.014f, 0.007f, 0.017f}, ELFENBEIN, Mat4{}, InstanzArt::Normal, Form::Fase);
        b.teil(c + Vec3{-0.001f, -0.0085f, 0.0f}, {0.011f, 0.0075f, 0.011f}, KNOCHEN_D, Mat4{}, InstanzArt::Normal, Form::Fase);
        // Tiefe dunkle Augenhöhlen mit schwachem Glut-Punkt + Nasenhöhle + Zahn-Fugen (nach -X gerichtet)
        b.teil(c + Vec3{-0.0075f, 0.0015f, 0.0040f}, {0.0024f, 0.0046f, 0.0046f}, SCHWARZ, Mat4{}, InstanzArt::WaffenPolymer);
        b.teil(c + Vec3{-0.0075f, 0.0015f, -0.0040f}, {0.0024f, 0.0046f, 0.0046f}, SCHWARZ, Mat4{}, InstanzArt::WaffenPolymer);
        b.teil(c + Vec3{-0.0086f, 0.0015f, 0.0040f}, {0.0010f, 0.0016f, 0.0016f}, 0xFF3822, Mat4{}, InstanzArt::Leuchtend);
        b.teil(c + Vec3{-0.0086f, 0.0015f, -0.0040f}, {0.0010f, 0.0016f, 0.0016f}, 0xFF3822, Mat4{}, InstanzArt::Leuchtend);
        b.teil(c + Vec3{-0.0075f, -0.0032f, 0.0f}, {0.0022f, 0.0030f, 0.0024f}, SCHWARZ, Mat4{}, InstanzArt::WaffenPolymer);
        for (int z = -1; z <= 1; ++z) {
            b.teil(c + Vec3{-0.0066f, -0.0092f, static_cast<float>(z) * 0.0032f}, {0.0012f, 0.0042f, 0.0010f},
                   SCHWARZ, Mat4{}, InstanzArt::WaffenPolymer);
        }
    } else {
        b.stahl({-0.026f, -0.052f, -0.095f}, {0.006f, 0.022f, 0.016f}, farbe);
    }
    b.basis = altBasis;
    b.eins = altEins;
}

// Ein einzelner Unterarm mit Ärmel, Manschette, taktischer Uhr (links) und Handschuh mit Knöchelschutz (M5b).
void zeichneSpielerUnterarm(Bauer& b, Vec3 mitte, const Mat4& drehung, float laenge, float dicke, bool links) {
    const Mat4 basis = verschiebung(mitte) * drehung;
    b.roh(basis * skalierung({dicke, dicke * 0.94f, laenge}), AERMEL, InstanzArt::Normal, Form::Fase);
    b.roh(basis * verschiebung({0.0f, 0.0f, 0.5f * laenge - 0.022f}) * skalierung({dicke * 1.05f, dicke * 0.98f, 0.040f}),
          MANSCHETTE, InstanzArt::WaffenPolymer, Form::Fase);
    if (links) {
        const float uhrZ = 0.5f * laenge - 0.036f;
        b.roh(basis * verschiebung({0.0f, 0.0f, uhrZ}) * skalierung({dicke * 1.09f, dicke * 1.02f, 0.018f}),
              0x1A1B1D, InstanzArt::WaffenPolymer, Form::Fase);
        b.roh(basis * verschiebung({0.0f, 0.5f * dicke + 0.003f, uhrZ}) * skalierung({0.026f, 0.009f, 0.026f}),
              0x282C32, InstanzArt::WaffenStahl, Form::Zylinder);
        b.roh(basis * verschiebung({0.0f, 0.5f * dicke + 0.008f, uhrZ}) * skalierung({0.019f, 0.002f, 0.019f}),
              0x14262E, InstanzArt::Glas, Form::Zylinder);
    }
}

// Hände und Unterarme einer Langwaffe: rechte Hand am Griff (im Raum der Waffe), linke vorn (M5b).
void zeichneHaendeLangwaffe(Bauer& b, Vec3 rechteHand, Vec3 linkeHand) {
    const Vec3 v = rechteHand - Vec3{0.004f, -0.078f, -0.078f};
    const Mat4 rDreh = drehungX(0.28f);
    b.polymer(Vec3{0.004f, -0.078f, -0.078f} + v, {0.052f, 0.072f, 0.056f}, HANDSCHUH, rDreh);
    b.polymer(Vec3{0.029f, -0.076f, -0.068f} + v, {0.008f, 0.052f, 0.026f}, KNOECHEL, rDreh);
    b.polymer(Vec3{-0.018f, -0.044f, -0.088f} + v, {0.018f, 0.018f, 0.042f}, HANDSCHUH, drehungY(0.25f));
    zeichneSpielerUnterarm(b, Vec3{0.050f, -0.150f, -0.215f} + v, drehungY(-0.30f) * drehungX(-0.45f), 0.32f, 0.062f, false);

    b.polymer(linkeHand, {0.058f, 0.042f, 0.088f}, HANDSCHUH);
    b.polymer(linkeHand + Vec3{-0.029f, 0.004f, 0.014f}, {0.008f, 0.024f, 0.046f}, KNOECHEL);
    b.polymer(linkeHand + Vec3{-0.022f, 0.022f, -0.010f}, {0.018f, 0.016f, 0.046f}, HANDSCHUH, drehungX(0.20f));
    zeichneSpielerUnterarm(b, linkeHand + Vec3{-0.085f, -0.090f, -0.150f}, drehungY(0.52f) * drehungX(-0.52f), 0.34f, 0.062f,
                           true);
}

} // namespace milly
