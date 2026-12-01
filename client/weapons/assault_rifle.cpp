#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 1. Sturmgewehr (M4A1): geteiltes Upper/Lower-Gehäuse, Hülsenabweiser,
//    Schließhilfe, Delta-Ring, taktischer M-LOK/Quad-Rail-Handschutz, Gasblock
// ---------------------------------------------------------------------------

void baueSturmgewehr(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = POLYMER, gehaeuse = STAHL;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    if (kosmetik == "camo") {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const bool kaliber = !t.form(Slot::UmbauKit).empty();

    // --- Geteiltes Upper- und Lower-Receiver-Gehäuse ---------------------------
    // Upper Receiver (oben, schlanker, mit Rundung oben an den Schultern)
    b.stahl({0.0f, 0.018f, 0.00f}, {0.043f, 0.039f, 0.242f}, gehaeuse);
    // Feine dunkle Trennfuge zwischen Upper und Lower
    b.teil({0.0f, -0.002f, 0.00f}, {0.0445f, 0.0028f, 0.236f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    // Lower Receiver (unten) + konturierter Magazinschacht mit vorderen Griffrippen
    b.stahl({0.0f, -0.020f, -0.012f}, {0.041f, 0.036f, 0.210f}, gehaeuse);
    b.stahl({0.0f, -0.036f, 0.038f}, {0.043f, 0.038f, 0.072f}, gehaeuse); // Magazinschacht
    b.stahl({0.0f, -0.053f, 0.038f}, {0.046f, 0.007f, 0.076f}, DUNKEL);    // ausgestellter Trichter
    for (int i = 0; i < 3; ++i) {
        b.stahl({0.0f, -0.028f - 0.009f * static_cast<float>(i), 0.075f}, {0.032f, 0.004f, 0.005f}, DUNKEL, Mat4{},
                Form::Quader); // Frontrippen am Schacht
    }

    // Auswurffenster rechts mit blankem Verschluss, Staubschutzklappe, Hülsenabweiser & Schließhilfe
    modell.auswurf = {0.024f, 0.018f, 0.035f};
    b.teil({0.0222f, 0.018f, 0.035f}, {0.002f, 0.019f, 0.062f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0230f, 0.018f, 0.052f - 0.030f * haltung.verschluss}, {0.0025f, 0.013f, 0.024f}, VERSCHLUSS, Mat4{},
            Form::Quader);
    b.stahl({0.0235f, 0.003f, 0.035f}, {0.003f, 0.010f, 0.060f}, DUNKEL);                             // geöffnete Klappe
    b.keil({0.026f, 0.018f, -0.014f}, {0.010f, 0.018f, 0.020f}, gehaeuse, drehungY(-0.5f * PI));      // Hülsenabweiser
    b.zylinderZ({0.026f, 0.010f, -0.066f}, 0.013f, 0.028f, DUNKEL);                                   // Schließhilfe
    b.zylinderZ({0.026f, 0.010f, -0.082f}, 0.015f, 0.006f, STIFT, InstanzArt::WaffenBlank);           // Druckknopf rechts

    // Linke Seite: Verschlussfanghebel (Ping-Pong-Paddel), Haltestifte (blank) & Magazinauslöser rechts
    b.stahl({-0.0225f, -0.004f, 0.022f}, {0.0045f, 0.022f, 0.012f}, DUNKEL); // Verschlussfang
    b.zylinderX({-0.0225f, -0.024f, -0.088f}, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({-0.0225f, -0.024f, 0.080f}, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({0.0225f, -0.022f, 0.026f}, 0.010f, 0.004f, DUNKEL); // Magazinauslöser rechts

    // Spannhebel hinten oben mit T-Griff, Klinke und Führungsstange ins Gehäuse
    const Vec3 spannhebel{0.0f, 0.040f, -0.120f - 0.065f * haltung.spannhebel};
    b.stahl(spannhebel, {0.038f, 0.008f, 0.014f}, DUNKEL);
    b.stahl(spannhebel + Vec3{-0.016f, 0.0f, -0.004f}, {0.010f, 0.009f, 0.012f}, STAHL);
    if (haltung.spannhebel > 0.01f) {
        const float stangeVorn = -0.098f;
        const float stangeL = stangeVorn - spannhebel.z;
        b.stahl({0.0f, 0.040f, 0.5f * (spannhebel.z + stangeVorn)}, {0.010f, 0.0055f, stangeL}, DUNKEL);
    }

    // --- Taktischer Handschutz (Delta-Ring, belüftete Seiten, Schienen) ----------
    b.zylinderZ({0.0f, 0.008f, 0.124f}, 0.048f, 0.020f, DUNKEL); // Delta-Ring
    b.polymer({0.0f, 0.006f, 0.232f}, {0.048f, 0.052f, 0.205f}, kunststoff);
    // Seitliche M-LOK / Lüftungsschlitze (dunkle Aussparungen) + feine Seitenleisten
    for (int i = 0; i < 4; ++i) {
        const float z = 0.165f + 0.042f * static_cast<float>(i);
        b.teil({-0.0245f, 0.014f, z}, {0.002f, 0.008f, 0.024f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0245f, 0.014f, z}, {0.002f, 0.008f, 0.024f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({-0.0245f, -0.004f, z}, {0.002f, 0.007f, 0.024f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0245f, -0.004f, z}, {0.002f, 0.007f, 0.024f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    }
    // Durchgehende Oberschiene über Gehäuse und Handschutz mit feinen Kerben
    b.stahl({0.0f, 0.042f, 0.115f}, {0.026f, 0.010f, 0.415f}, DUNKEL);
    zeichneSchienenKerben(b, 0.0478f, -0.075f, 0.310f, 0.022f);
    // Untere Zubehörschiene am Handschutz
    b.stahl({0.0f, -0.022f, 0.235f}, {0.022f, 0.007f, 0.175f}, DUNKEL);
    // Front-Abschlusskappe und Gasrohr
    b.zylinderZ({0.0f, 0.008f, 0.335f}, 0.042f, 0.008f, STAHL);
    b.zylinderZ({0.0f, 0.027f, 0.355f}, 0.005f, 0.055f, VERSCHLUSS, InstanzArt::WaffenBlank); // Gasrohr

    if (kaliber) {
        // Umbau-Kit: bronzefarbenes Oberteil mit größerem Auswurffenster.
        b.stahl({0.0f, 0.025f, 0.01f}, {0.047f, 0.028f, 0.215f}, BRONZE);
        b.teil({0.0245f, 0.020f, 0.02f}, {0.004f, 0.018f, 0.07f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    }

    // --- Lauf (rund) mit Gasblock -----------------------------------------------
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.18f, laufDicke = 0.018f;
    if (lauf == "barrel_short") laufLaenge = 0.10f;
    else if (lauf == "barrel_carbon") {
        laufLaenge = 0.13f;
        laufDicke = 0.021f;
    } else if (lauf == "barrel_long") laufLaenge = 0.28f;
    else if (lauf == "barrel_heavy") laufDicke = 0.030f;
    else if (!lauf.empty()) laufDicke = 0.022f;
    if (kaliber) laufDicke *= 1.25f;
    const float laufAnfang = 0.33f, laufEnde = laufAnfang + laufLaenge;
    b.zylinderZ({0.0f, 0.010f, laufAnfang + 0.5f * laufLaenge}, laufDicke, laufLaenge,
                lauf == "barrel_carbon" ? 0x22252A : DUNKEL);
    // Niederprofil-Gasblock auf dem Lauf
    b.stahl({0.0f, 0.014f, laufAnfang + 0.036f}, {laufDicke + 0.012f, laufDicke + 0.018f, 0.028f}, STAHL);
    if (lauf == "barrel_heavy") {
        for (int i = 0; i < 3; ++i) {
            b.zylinderZ({0.0f, 0.010f, laufAnfang + 0.055f + 0.045f * static_cast<float>(i)}, 0.036f, 0.009f, STAHL);
        }
    } else if (lauf == "barrel_carbon") {
        for (int i = 0; i < 3; ++i) {
            b.zylinderZ({0.0f, 0.010f, laufAnfang + 0.058f + 0.024f * static_cast<float>(i)}, laufDicke + 0.003f, 0.004f,
                        VERSCHLUSS, InstanzArt::WaffenBlank);
        }
    }

    // --- Mündung ----------------------------------------------------------------
    modell.muendung = {0.0f, 0.010f, zeichneMuendung(b, t.form(Slot::Muendung), laufEnde)};

    // --- Schaft, Griff, Abzug ---------------------------------------------------
    if (haltung.schaftSichtbar) zeichneSchaft(b, t.form(Slot::Schaft), kunststoff);
    zeichneGriff(b, t.form(Slot::Griff), kunststoff);
    zeichneAbzug(b, t.form(Slot::Abzug));

    // --- Optik (oder detaillierte Klapp-Kimme & A-Frame-Korn) -------------------
    const std::string& optik = t.form(Slot::Optik);
    modell.visierHoehe = 0.0655f;
    if (optik.empty()) {
        // Klapp-Kimme mit seitlichem Verstellrad und Schutzohren (exakte Visierlinie 0.0655)
        b.stahl({0.0f, 0.0485f, -0.072f}, {0.028f, 0.009f, 0.024f}, DUNKEL);
        b.stahl({-0.0110f, 0.0600f, -0.072f}, {0.0055f, 0.018f, 0.011f}, DUNKEL);
        b.stahl({0.0110f, 0.0600f, -0.072f}, {0.0055f, 0.018f, 0.011f}, DUNKEL);
        b.zylinderX({0.0165f, 0.052f, -0.072f}, 0.009f, 0.005f, STIFT, InstanzArt::WaffenBlank); // Seitenverstellrad
        // Korn-Sockel vorn mit seitlichen Schutzbacken und feinem Kornstift
        b.stahl({0.0f, 0.0465f, 0.315f}, {0.024f, 0.010f, 0.026f}, DUNKEL);
        b.stahl({-0.0095f, 0.0590f, 0.315f}, {0.0032f, 0.019f, 0.010f}, DUNKEL);
        b.stahl({0.0095f, 0.0590f, 0.315f}, {0.0032f, 0.019f, 0.010f}, DUNKEL);
        b.stahl({0.0f, 0.0575f, 0.315f}, {0.0030f, 0.015f, 0.005f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.0650f, 0.315f}, {0.0026f, 0.0022f, 0.004f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
    } else {
        modell.visierHoehe = zeichneOptik(b, optik);
    }

    // --- Magazin (bewegt sich beim Nachladen) und Munition ----------------------
    const float tief = haltung.magazinTief;
    const Vec3 versatz{0.0f, -0.22f * tief, 0.03f * tief};
    const std::size_t vorMagazin = modell.quader.size();
    const float magazinUnten = zeichneMagazin(b, t.form(Slot::Magazin), versatz);
    if (haltung.magazinWeg) modell.quader.resize(vorMagazin);
    if (t.hat(Slot::Munition)) {
        const unsigned int farbe = t.farbeVon(Slot::Munition, 0xC8A23C);
        if (!haltung.magazinWeg) {
            b.polymer(Vec3{0.0f, magazinUnten + 0.018f, 0.049f} + versatz, {0.034f, 0.012f, 0.060f}, farbe, drehungX(-0.22f));
        }
        zeichneMunitionsMarke(b, farbe);
    }

    // --- Unterlauf, Seitenschiene, Anhänger -------------------------------------
    const Vec3 linkeHand = zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), haltung.zweibeinAnteil, kunststoff);
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    modell.seitenschiene = zeichneSeitenschiene(b, seite);
    if (t.hat(Slot::Anhaenger)) {
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }

    // --- Hände und Unterarme ----------------------------------------------------
    if (haltung.haende) {
        Vec3 hand = linkeHand + Vec3{0.0f, -0.13f * tief, -0.12f * tief};
        if (haltung.handSpannen > 0.0f) hand = mische(hand, spannhebel + Vec3{-0.012f, 0.030f, -0.020f}, haltung.handSpannen);
        zeichneHaendeLangwaffe(b, {0.004f, -0.078f, -0.078f}, hand);
    }
}

Vec3 slotAnkerSturmgewehr(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.105f, 0.00f};
    case Slot::Muendung: return {0.0f, 0.010f, 0.56f};
    case Slot::Lauf: return {0.0f, 0.045f, 0.41f};
    case Slot::Unterlauf: return {0.0f, -0.070f, 0.24f};
    case Slot::Magazin: return {0.0f, -0.105f, 0.04f};
    case Slot::Munition: return {0.0f, -0.190f, 0.06f};
    case Slot::Schaft: return {0.0f, -0.010f, -0.24f};
    case Slot::Griff: return {0.0f, -0.120f, -0.09f};
    case Slot::Seitenschiene: return {-0.034f, 0.012f, 0.30f};
    case Slot::Abzug: return {0.0f, -0.050f, -0.02f};
    case Slot::UmbauKit: return {0.0f, 0.028f, 0.08f};
    case Slot::Kosmetik: return {0.0f, -0.005f, 0.17f};
    case Slot::Anhaenger: return M4_ANHAENGER + Vec3{-0.004f, 0.040f, 0.0f};
    }
    return {};
}

} // namespace milly
