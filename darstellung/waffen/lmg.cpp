#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 6. Leichtes Maschinengewehr (M249 SAW): kantiges Stahlgehäuse mit klappbarem
//    Zuführdeckel, grünem 100-Schuss-Kastenmagazin (60/150/200 als Aufsätze)
//    und sichtbarem Messing-Patronengurt, belüftetem Hitzeschutz, Tragegriff
// ---------------------------------------------------------------------------

namespace lmg {
const float LAUF_Y = 0.016f, LAUF_ANFANG = 0.18f;
const Vec3 OPTIK{0.0f, 0.062f, -0.02f};
const Vec3 UNTERLAUF{0.0f, -0.036f, 0.28f};
const Vec3 SEITE{-0.044f, 0.012f, 0.30f};
const Vec3 SCHAFT{0.0f, 0.002f, -0.145f};
const Vec3 GRIFF{0.0f, -0.082f, -0.088f};
const Vec3 ABZUG{0.0f, -0.050f, -0.035f};
const Vec3 MARKE{-0.033f, 0.014f, 0.065f};
const Vec3 ANHAENGER{-0.035f, -0.026f, -0.115f};
constexpr unsigned int KASTEN_GRUEN = 0x424E38;
constexpr unsigned int STOFF_GURT = 0x5B5742;
constexpr unsigned int MESSING = 0xD2AA48;
} // namespace lmg

void baueLmg(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = POLYMER, gehaeuse = STAHL;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    if (kosmetik == "tarnfarbe") {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }

    // --- Massives kantiges M249-Stahlgehäuse mit Zuführdeckel & Schiene ---------
    b.stahl({0.0f, 0.004f, 0.010f}, {0.062f, 0.064f, 0.310f}, gehaeuse);
    // Seitliche Verstärkungsrippen & Nieten
    for (float seite : {-1.0f, 1.0f}) {
        b.stahl({seite * 0.032f, -0.012f, 0.010f}, {0.003f, 0.014f, 0.275f}, b.ton(gehaeuse, 0.80f), Mat4{}, Form::Quader);
        for (float z : {-0.110f, -0.045f, 0.095f, 0.142f}) {
            b.zylinderX({seite * 0.0325f, 0.004f, z}, 0.0065f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        }
    }
    // Gekröpfter oberer Zuführdeckel (Feed Cover) mit Entriegelungsknöpfen hinten
    b.stahl({0.0f, 0.042f, -0.005f}, {0.056f, 0.018f, 0.240f}, b.ton(gehaeuse, 0.88f));
    b.stahl({0.0f, 0.044f, -0.130f}, {0.042f, 0.012f, 0.018f}, DUNKEL); // Deckel-Riegel hinten
    b.stahl({0.0f, 0.055f, -0.005f}, {0.026f, 0.009f, 0.228f}, DUNKEL); // Picatinny-Schiene
    zeichneSchienenKerben(b, 0.0605f, -0.105f, 0.095f, 0.022f);

    // Auswurffenster rechts + Verschluss + seitlicher Spannhebel rechts (M249-typisch)
    modell.auswurf = {0.035f, 0.006f, 0.035f};
    b.teil({0.0318f, 0.006f, 0.035f}, {0.002f, 0.024f, 0.072f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0326f, 0.006f, 0.056f - 0.034f * haltung.verschluss}, {0.0025f, 0.016f, 0.028f}, VERSCHLUSS, Mat4{},
            Form::Quader);
    const Vec3 spannhebel{0.040f, 0.004f, 0.070f - 0.085f * haltung.spannhebel};
    b.teil({0.0315f, 0.004f, 0.025f}, {0.002f, 0.007f, 0.130f}, SCHWARZ, Mat4{}, InstanzArt::Normal); // Führungsschlitz
    b.zylinderX(spannhebel, 0.009f, 0.022f, DUNKEL);
    b.zylinderY(spannhebel + Vec3{0.010f, 0.008f, 0.0f}, 0.011f, 0.026f, GUMMI, InstanzArt::WaffenPolymer);

    // Linke Zuführ-Öffnung (Feed Tray) für den Patronengurt + STANAG-Notschacht
    b.stahl({-0.034f, 0.006f, 0.025f}, {0.012f, 0.022f, 0.068f}, DUNKEL);
    b.stahl({0.0f, -0.036f, 0.030f}, {0.052f, 0.020f, 0.088f}, DUNKEL); // Kastenhalterung unten

    // --- Vorderschaft / Handschutz mit Hitzeschutz, Gasrohr & Tragegriff --------
    b.polymer({0.0f, -0.010f, 0.268f}, {0.058f, 0.044f, 0.215f}, kunststoff);
    // Gerippte Seitenflächen + untere Zubehörschiene
    for (int i = 0; i < 5; ++i) {
        const float z = 0.190f + 0.038f * static_cast<float>(i);
        b.teil({-0.0298f, -0.010f, z}, {0.002f, 0.016f, 0.020f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.0298f, -0.010f, z}, {0.002f, 0.016f, 0.020f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    }
    b.stahl({0.0f, -0.034f, 0.275f}, {0.024f, 0.007f, 0.185f}, DUNKEL); // untere Schiene
    // Perforierter Hitzeschutz oben über dem Lauf
    b.polymer({0.0f, 0.034f, 0.270f}, {0.046f, 0.022f, 0.200f}, DUNKEL);
    for (int i = 0; i < 6; ++i) {
        const float z = 0.192f + 0.031f * static_cast<float>(i);
        b.teil({-0.012f, 0.0455f, z}, {0.008f, 0.002f, 0.016f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        b.teil({0.012f, 0.0455f, z}, {0.008f, 0.002f, 0.016f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    }
    // Seitlich angeklappter M249-Tragegriff rechts vorn (bündig am Hitzeschutz verankert)
    b.stahl({0.028f, 0.026f, 0.220f}, {0.018f, 0.010f, 0.095f}, DUNKEL);
    b.zylinderZ({0.038f, 0.026f, 0.220f}, 0.016f, 0.072f, GUMMI, InstanzArt::WaffenPolymer);

    // --- Schwerer Lauf mit Gaszylinder & Kornträger -----------------------------
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.39f, laufDicke = 0.024f;
    if (lauf == "lauf_kurz") laufLaenge = 0.26f;
    else if (lauf == "lauf_carbon") {
        laufLaenge = 0.30f;
        laufDicke = 0.022f;
    } else if (lauf == "lauf_lang") laufLaenge = 0.50f;
    else if (lauf == "lauf_schwer") laufDicke = 0.033f;
    const float laufEnde = lmg::LAUF_ANFANG + laufLaenge;
    b.zylinderZ({0.0f, lmg::LAUF_Y, lmg::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge, DUNKEL);
    // Unterer Gaszylinder mit Gasregler
    const float gasEnde = std::min(laufEnde - 0.07f, 0.43f);
    b.zylinderZ({0.0f, -0.012f, 0.5f * (0.36f + gasEnde)}, 0.018f, std::max(gasEnde - 0.36f, 0.03f), STAHL);
    b.stahl({0.0f, 0.004f, gasEnde}, {0.024f, 0.042f, 0.028f}, STAHL); // Gasblock
    if (lauf == "lauf_schwer") {
        for (int i = 0; i < 4; ++i) {
            const float rz = std::min(laufEnde - 0.03f, 0.39f + 0.036f * static_cast<float>(i));
            b.zylinderZ({0.0f, lmg::LAUF_Y, rz}, 0.040f, 0.010f, STAHL);
        }
    }

    // --- Mündung ----------------------------------------------------------------
    b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, lmg::LAUF_Y, laufEnde}, 1.12f));
    modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, t.form(Slot::Muendung), laufEnde)});
    b.zuruecksetzen();

    // --- Schaft (klassischer M249-SAW-Schaft oder Anbau-Schaft) -----------------
    if (haltung.schaftSichtbar) {
        const std::string& schaft = t.form(Slot::Schaft);
        if (schaft.empty()) {
            // M249-Hinterschaft: Stahl-Endstück, massiver Polymer-Kolben mit Schulterbügel & Gummi-Kappe
            b.stahl({0.0f, 0.002f, -0.155f}, {0.056f, 0.060f, 0.024f}, DUNKEL);
            b.polymer({0.0f, -0.004f, -0.258f}, {0.044f, 0.054f, 0.190f}, kunststoff);
            b.polymer({0.0f, -0.052f, -0.275f}, {0.036f, 0.022f, 0.155f}, b.ton(kunststoff, 0.85f), drehungX(-0.24f));
            b.stahl({0.0f, 0.026f, -0.320f}, {0.042f, 0.008f, 0.068f}, STAHL); // klappbare Schulterstütze oben
            b.zylinderX({-0.024f, -0.006f, -0.290f}, 0.011f, 0.005f, STIFT, InstanzArt::WaffenBlank);
            b.polymer({0.0f, -0.028f, -0.358f}, {0.048f, 0.118f, 0.022f}, GUMMI);
        } else {
            b.setze(versetze(M4_SCHAFT, lmg::SCHAFT, 1.08f));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }
    b.setze(versetze(M4_GRIFF, lmg::GRIFF, 1.05f));
    zeichneGriff(b, t.form(Slot::Griff), kunststoff);
    b.stahl({0.0f, -0.034f, -0.035f}, {0.034f, 0.016f, 0.076f}, DUNKEL); // Abzugsgehäuse unter Systemkasten
    b.setze(versetze(M4_ABZUG, lmg::ABZUG));
    zeichneAbzug(b, t.form(Slot::Abzug));
    b.zuruecksetzen();

    // --- Optik oder klassisches M249-Trommel-/Kornvisier ------------------------
    const std::string& optik = t.form(Slot::Optik);
    const float kornZ = std::min(laufEnde - 0.04f, 0.45f);
    if (optik.empty()) {
        // Offene Kimme hinten auf dem Zuführdeckel + hoher Kornträger vorn
        b.stahl({0.0f, 0.063f, -0.105f}, {0.030f, 0.010f, 0.026f}, DUNKEL);
        b.stahl({-0.0115f, 0.074f, -0.105f}, {0.005f, 0.018f, 0.012f}, DUNKEL);
        b.stahl({0.0115f, 0.074f, -0.105f}, {0.005f, 0.018f, 0.012f}, DUNKEL);
        b.zylinderX({0.018f, 0.066f, -0.105f}, 0.010f, 0.006f, STIFT, InstanzArt::WaffenBlank);
        // Kornturm vorn
        b.stahl({0.0f, 0.046f, kornZ}, {0.020f, 0.044f, 0.022f}, STAHL);
        b.stahl({-0.011f, 0.072f, kornZ}, {0.0038f, 0.022f, 0.014f}, DUNKEL);
        b.stahl({0.011f, 0.072f, kornZ}, {0.0038f, 0.022f, 0.014f}, DUNKEL);
        b.stahl({0.0f, 0.070f, kornZ}, {0.0032f, 0.016f, 0.005f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.0785f, kornZ}, {0.0028f, 0.0024f, 0.004f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
        modell.visierHoehe = 0.0790f;
    } else {
        // Flacher Kornträger bleibt niedrig, damit er nie in das Optik-Fenster ragt.
        b.stahl({0.0f, 0.038f, kornZ}, {0.018f, 0.028f, 0.020f}, STAHL);
        b.setze(versetze(M4_OPTIK, lmg::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- Gurtkasten / Stoffgurt + sichtbarer Messing-Patronengurt ---------------
    const float tief = haltung.magazinTief;
    const Vec3 versatz{0.0f, -0.22f * tief, 0.02f * tief};
    const std::string& mag = t.form(Slot::Magazin);
    float kastenUnten = -0.155f;
    if (!haltung.magazinWeg) {
        if (mag == "gurt_klein") {
            // Kompakter 60-Schuss-Stoffgurt (Nylon-Beutel)
            b.polymer(Vec3{0.0f, -0.088f, 0.030f} + versatz, {0.070f, 0.092f, 0.086f}, lmg::STOFF_GURT);
            b.polymer(Vec3{0.0f, -0.088f, 0.030f} + versatz, {0.073f, 0.014f, 0.088f}, DUNKEL); // Gurtband
            b.stahl(Vec3{0.0f, -0.044f, 0.030f} + versatz, {0.056f, 0.012f, 0.078f}, DUNKEL);
            kastenUnten = -0.134f;
        } else if (mag == "gurt_gross") {
            // Großer 200-Schuss-Gurtkasten mit Verstärkungsrippen
            b.polymer(Vec3{0.0f, -0.114f, 0.030f} + versatz, {0.118f, 0.146f, 0.126f}, dunkler(lmg::KASTEN_GRUEN, 0.85f));
            for (int i = -1; i <= 1; ++i) {
                b.polymer(Vec3{0.0f, -0.114f, 0.030f + 0.034f * static_cast<float>(i)} + versatz,
                          {0.122f, 0.126f, 0.009f}, dunkler(lmg::KASTEN_GRUEN, 0.70f), Mat4{}, Form::Quader);
            }
            b.stahl(Vec3{0.0f, -0.043f, 0.030f} + versatz, {0.088f, 0.014f, 0.110f}, DUNKEL);
            kastenUnten = -0.187f;
        } else if (mag == "magazin_erweitert") {
            // 150-Schuss-Kasten
            b.polymer(Vec3{0.0f, -0.106f, 0.030f} + versatz, {0.098f, 0.134f, 0.114f}, lmg::KASTEN_GRUEN);
            b.polymer(Vec3{0.0f, -0.106f, 0.030f} + versatz, {0.101f, 0.014f, 0.116f}, dunkler(lmg::KASTEN_GRUEN, 0.75f));
            b.stahl(Vec3{0.0f, -0.042f, 0.030f} + versatz, {0.074f, 0.012f, 0.100f}, DUNKEL);
            kastenUnten = -0.173f;
        } else {
            // Klassischer grüner 100-Schuss-M249-Kasten
            b.polymer(Vec3{0.0f, -0.098f, 0.030f} + versatz, {0.086f, 0.116f, 0.102f}, lmg::KASTEN_GRUEN);
            b.polymer(Vec3{0.0f, -0.098f, 0.030f} + versatz, {0.089f, 0.012f, 0.104f}, dunkler(lmg::KASTEN_GRUEN, 0.75f));
            b.stahl(Vec3{0.0f, -0.042f, 0.030f} + versatz, {0.066f, 0.012f, 0.090f}, DUNKEL);
            kastenUnten = -0.156f;
        }
        // Sichtbarer Messing-Patronengurt an der linken Seite vom Kasten hinauf in die Zuführung
        const unsigned int spitzenFarbe = t.hat(Slot::Munition) ? t.farbeVon(Slot::Munition, 0xB86D3A) : 0xB86D3A;
        b.stahl(Vec3{-0.036f, -0.024f, 0.025f} + versatz * 0.5f, {0.016f, 0.054f, 0.044f}, DUNKEL); // Gurt-Zuführschacht
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            const Vec3 p = Vec3{-0.041f + 0.0025f * f, -0.042f + 0.015f * f, 0.025f} + versatz * (1.0f - 0.15f * f);
            b.zylinderZ(p, 0.0085f, 0.038f, lmg::MESSING, InstanzArt::WaffenBlank);
            b.zylinderZ(p + Vec3{0.0f, 0.0f, 0.024f}, 0.0055f, 0.014f, spitzenFarbe, InstanzArt::WaffenBlank);
            b.stahl(p + Vec3{-0.003f, 0.0f, -0.004f}, {0.005f, 0.009f, 0.012f}, DUNKEL, Mat4{}, Form::Quader); // Glied
        }
    }
    if (t.hat(Slot::Munition)) {
        const unsigned int farbe = t.farbeVon(Slot::Munition, 0xC8A23C);
        if (!haltung.magazinWeg) {
            b.polymer(Vec3{0.0f, kastenUnten + 0.016f, 0.030f} + versatz, {0.092f, 0.012f, 0.072f}, farbe);
        }
        b.setze(versetze(M4_MARKE, lmg::MARKE));
        zeichneMunitionsMarke(b, farbe);
        b.zuruecksetzen();
    }

    // --- Unterlauf, Seitenschiene, Anhänger -------------------------------------
    b.setze(versetze(M4_UNTERLAUF, lmg::UNTERLAUF, 1.05f));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), haltung.zweibeinAnteil, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.038f, 0.255f};
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, lmg::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, lmg::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- Hände und Unterarme ----------------------------------------------------
    if (haltung.haende) {
        Vec3 rechteHand = lmg::GRIFF + Vec3{0.004f, 0.002f, -0.003f};
        Vec3 hand = linkeHand + Vec3{0.0f, -0.14f * tief, -0.14f * tief};
        if (haltung.handSpannen > 0.0f) {
            rechteHand = mische(rechteHand, spannhebel + Vec3{0.016f, -0.010f, -0.010f}, haltung.handSpannen);
        }
        zeichneHaendeLangwaffe(b, rechteHand, hand);
    }
}

Vec3 slotAnkerLmg(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.115f, -0.02f};
    case Slot::Muendung: return {0.0f, lmg::LAUF_Y, 0.61f};
    case Slot::Lauf: return {0.0f, 0.055f, 0.44f};
    case Slot::Unterlauf: return {0.0f, -0.080f, 0.28f};
    case Slot::Magazin: return {0.0f, -0.125f, 0.03f};
    case Slot::Munition: return {-0.045f, -0.025f, 0.03f};
    case Slot::Schaft: return {0.0f, -0.010f, -0.26f};
    case Slot::Griff: return {0.0f, -0.125f, -0.10f};
    case Slot::Seitenschiene: return {-0.044f, 0.012f, 0.30f};
    case Slot::Abzug: return {0.0f, -0.056f, -0.035f};
    case Slot::Kosmetik: return {0.0f, 0.010f, 0.22f};
    case Slot::Anhaenger: return lmg::ANHAENGER + Vec3{-0.004f, 0.042f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
