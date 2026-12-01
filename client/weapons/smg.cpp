#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 2. Maschinenpistole (MP5): rundes Stahl-Obergehäuse, geschlitztes Spannrohr,
//    konischer Tropen-Handschutz, sauber gebogenes 3-Teil-Magazin, A2-Schaft
// ---------------------------------------------------------------------------

namespace mp {
const float LAUF_Y = -0.004f, LAUF_ANFANG = 0.29f;
const Vec3 OPTIK{0.0f, 0.052f, -0.01f};
const Vec3 UNTERLAUF{0.0f, -0.035f, 0.215f};
const Vec3 SEITE{-0.040f, -0.008f, 0.23f};
const Vec3 SCHAFT{0.0f, -0.002f, -0.12f};
const Vec3 GRIFF{0.0f, -0.086f, -0.070f};
const Vec3 ABZUG{0.0f, -0.050f, -0.020f};
const Vec3 MAGAZIN{0.0f, -0.045f, 0.085f};
const Vec3 MARKE{-0.0225f, 0.012f, 0.050f};
const Vec3 ANHAENGER{-0.026f, -0.038f, -0.095f};
} // namespace mp

void baueMp(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = POLYMER, gehaeuse = STAHL;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    if (kosmetik == "camo") {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const bool kaliber = !t.form(Slot::UmbauKit).empty();

    // --- Rundes Stahl-Obergehäuse (ikonische MP5-Röhre) + gestanztes Unterteil ---
    b.zylinderZ({0.0f, 0.016f, 0.025f}, 0.038f, 0.298f, gehaeuse);                     // runde Ober-Röhre
    b.stahl({0.0f, -0.003f, 0.025f}, {0.039f, 0.040f, 0.295f}, gehaeuse);              // gestanztes Blechgehäuse
    // Geprägte seitliche Versteifungs-Sicken der MP5
    b.stahl({-0.020f, 0.002f, 0.015f}, {0.0025f, 0.010f, 0.220f}, b.ton(gehaeuse, 0.80f), Mat4{}, Form::Quader);
    b.stahl({0.020f, 0.002f, 0.015f}, {0.0025f, 0.010f, 0.220f}, b.ton(gehaeuse, 0.80f), Mat4{}, Form::Quader);

    // Auswurffenster rechts mit blankem Verschluss
    modell.auswurf = {0.022f, 0.014f, 0.050f};
    b.teil({0.0202f, 0.014f, 0.050f}, {0.002f, 0.015f, 0.052f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0215f, 0.014f, 0.066f - 0.026f * haltung.verschluss}, {0.0025f, 0.011f, 0.020f}, VERSCHLUSS, Mat4{},
            Form::Quader);

    // Rundes Spannrohr vorn mit dunklem Spannschlitz links + H&K-Spanngriff
    b.zylinderZ({0.0f, 0.020f, 0.235f}, 0.026f, 0.145f, gehaeuse);
    b.zylinderZ({0.0f, 0.020f, 0.308f}, 0.024f, 0.008f, DUNKEL); // Endkappe Spannrohr
    b.teil({-0.0132f, 0.021f, 0.232f}, {0.002f, 0.0055f, 0.092f}, SCHWARZ, Mat4{}, InstanzArt::Normal); // Führungsschlitz
    b.teil({-0.0125f, 0.026f, 0.192f}, {0.002f, 0.009f, 0.008f}, SCHWARZ, Mat4{}, InstanzArt::Normal);  // Rastkerbe (HK-Slap)
    const Vec3 spanngriff{-0.018f, 0.025f, 0.258f - 0.062f * haltung.spannhebel};
    b.zylinderX(spanngriff, 0.0085f, 0.024f, DUNKEL);
    b.zylinderX(spanngriff + Vec3{-0.011f, 0.001f, 0.0f}, 0.011f, 0.007f, GUMMI, InstanzArt::WaffenPolymer);

    // Konischer, abgerundeter MP5-Tropen-Handschutz (unten rund, vorn verjüngt)
    b.polymer({0.0f, -0.007f, 0.205f}, {0.048f, 0.036f, 0.145f}, kunststoff);
    b.zylinderZ({0.0f, -0.016f, 0.208f}, 0.044f, 0.148f, kunststoff, InstanzArt::WaffenPolymer); // gerundeter Bauch
    b.keil({0.0f, -0.014f, 0.285f}, {0.040f, 0.026f, 0.028f}, kunststoff, drehungY(PI), InstanzArt::WaffenPolymer); // Nase
    for (int i = 0; i < 4; ++i) {
        const float z = 0.160f + 0.030f * static_cast<float>(i);
        b.polymer({0.0f, -0.020f, z}, {0.047f, 0.006f, 0.007f}, b.ton(kunststoff, 0.72f), Mat4{}, Form::Quader);
    }
    b.zylinderX({0.0f, -0.006f, 0.268f}, 0.007f, 0.050f, STIFT, InstanzArt::WaffenBlank); // Handschutz-Haltestift

    // SEF-Polymer-Griffstück unten + Magazinauslöser-Paddel + Haltestift
    b.polymer({0.0f, -0.038f, -0.032f}, {0.037f, 0.032f, 0.125f}, kunststoff);
    b.keil({0.0f, -0.038f, 0.042f}, {0.035f, 0.028f, 0.028f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
    b.stahl({0.0f, -0.048f, 0.056f}, {0.012f, 0.020f, 0.008f}, DUNKEL, drehungX(-0.22f)); // Magazin-Paddel
    b.zylinderX({-0.021f, -0.028f, -0.088f}, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);

    if (kaliber) {
        b.stahl({0.0f, 0.024f, 0.03f}, {0.044f, 0.018f, 0.26f}, BRONZE);
        b.teil({0.0215f, 0.012f, 0.06f}, {0.004f, 0.016f, 0.06f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    }

    // --- Lauf (rund) mit 3-Lug-Bund und offenem Korntunnel ----------------------
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.05f, laufDicke = 0.018f;
    if (lauf == "barrel_short") laufLaenge = 0.022f;
    else if (lauf == "barrel_carbon") laufLaenge = 0.032f;
    else if (lauf == "barrel_long") laufLaenge = 0.14f;
    else if (lauf == "barrel_heavy") laufDicke = 0.028f;
    if (kaliber) laufDicke *= 1.2f;
    const float laufEnde = mp::LAUF_ANFANG + laufLaenge;
    b.zylinderZ({0.0f, mp::LAUF_Y, mp::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge, DUNKEL);
    b.zylinderZ({0.0f, mp::LAUF_Y, laufEnde - 0.012f}, laufDicke + 0.005f, 0.008f,
                lauf == "barrel_carbon" ? VERSCHLUSS : STAHL); // 3-Lug-Kragen
    if (lauf == "barrel_heavy") {
        for (int i = 0; i < 2; ++i) {
            b.zylinderZ({0.0f, mp::LAUF_Y, mp::LAUF_ANFANG + 0.015f + 0.02f * static_cast<float>(i)}, 0.034f, 0.009f, STAHL);
        }
    }
    // Korntunnel (freies Sichtfenster für sauberes Zielen) + Riemenöse vorn
    // 24.11.2026: Mit dem flachen Rotpunkt-Visier ist der Tunnel 8 mm niedriger. Sonst stünde er beim Zielen
    // direkt unter dem Leuchtpunkt im Fenster (vorher verdeckte ihn der hohe Emitter-Block des alten Visiers).
    // Das Holo-Visier hat seit dem 24.11.2026 dieselbe tiefe Visierlinie und braucht dasselbe.
    const bool flacheOptik =
        t.form(Slot::Optik) == "red_dot" || t.form(Slot::Optik) == "holo" || t.form(Slot::Optik) == "optic_micro";
    const float tunnelTiefer = flacheOptik ? 0.008f : 0.0f;
    b.stahl({0.0f, 0.031f, 0.300f}, {0.028f, 0.020f, 0.018f}, DUNKEL);
    b.stahl({0.0f, 0.061f - tunnelTiefer, 0.300f}, {0.028f, 0.0035f, 0.016f}, DUNKEL, Mat4{}, Form::Quader);
    b.stahl({-0.013f, 0.049f - 0.5f * tunnelTiefer, 0.300f}, {0.0032f, 0.024f - tunnelTiefer, 0.016f}, DUNKEL, Mat4{},
            Form::Quader);
    b.stahl({0.013f, 0.049f - 0.5f * tunnelTiefer, 0.300f}, {0.0032f, 0.024f - tunnelTiefer, 0.016f}, DUNKEL, Mat4{},
            Form::Quader);
    b.zylinderX({-0.016f, 0.018f, 0.302f}, 0.010f, 0.004f, STIFT, InstanzArt::WaffenBlank); // vordere Riemenöse

    // --- Mündung ----------------------------------------------------------------
    b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, mp::LAUF_Y, laufEnde}));
    modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, t.form(Slot::Muendung), laufEnde)});
    b.zuruecksetzen();

    // --- Fester MP5-A2-Schaft (abgeschrägt mit Stahl-Endkappe) oder Teil --------
    if (haltung.schaftSichtbar) {
        const std::string& schaft = t.form(Slot::Schaft);
        if (schaft.empty()) {
            b.stahl({0.0f, 0.002f, -0.132f}, {0.043f, 0.056f, 0.032f}, DUNKEL);                    // Stahl-Endkappe
            b.zylinderX({0.0f, -0.016f, -0.132f}, 0.008f, 0.048f, STIFT, InstanzArt::WaffenBlank); // Demontagestift
            b.polymer({0.0f, -0.008f, -0.232f}, {0.036f, 0.054f, 0.185f}, kunststoff);             // Hauptkörper
            b.keil({0.0f, -0.050f, -0.254f}, {0.034f, 0.036f, 0.140f}, kunststoff, drehungX(PI),
                   InstanzArt::WaffenPolymer);                                                     // schräge Unterkante
            b.zylinderX({-0.019f, -0.012f, -0.270f}, 0.012f, 0.004f, STIFT, InstanzArt::WaffenBlank); // Riemenöse
            b.polymer({0.0f, -0.024f, -0.330f}, {0.039f, 0.100f, 0.022f}, GUMMI);                  // Gummi-Schaftkappe
        } else {
            b.setze(versetze(M4_SCHAFT, mp::SCHAFT));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }
    b.setze(versetze(M4_GRIFF, mp::GRIFF));
    zeichneGriff(b, t.form(Slot::Griff), kunststoff);
    b.setze(versetze(M4_ABZUG, mp::ABZUG));
    zeichneAbzug(b, t.form(Slot::Abzug));
    b.zuruecksetzen();

    // --- Optik (Klauenmontage) oder offenes Trommel- und Korn-Visier ------------
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        b.zylinderY({0.0f, 0.039f, -0.080f}, 0.024f, 0.011f, DUNKEL);
        b.zylinderY({0.0f, 0.043f, -0.080f}, 0.025f, 0.0025f, STIFT, InstanzArt::WaffenBlank); // Trommel-Skalenring
        b.stahl({-0.0105f, 0.050f, -0.080f}, {0.005f, 0.014f, 0.014f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0105f, 0.050f, -0.080f}, {0.005f, 0.014f, 0.014f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0f, 0.0445f, 0.300f}, {0.0028f, 0.013f, 0.006f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.0512f, 0.2982f}, {0.0026f, 0.0024f, 0.0030f}, 0xE8E8E8, Mat4{}, InstanzArt::Leuchtend);
        modell.visierHoehe = 0.0515f;
    } else {
        b.stahl({0.0f, 0.043f, -0.01f}, {0.028f, 0.016f, 0.105f}, DUNKEL); // Klauenmontage
        b.zylinderX({-0.016f, 0.036f, -0.042f}, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderX({-0.016f, 0.036f, 0.022f}, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        b.setze(versetze(M4_OPTIK, mp::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- Sauber gebogenes 3-Segment-Stahlmagazin (kein Knick mehr!) -------------
    const float tief = haltung.magazinTief;
    const Vec3 versatz{0.0f, -0.22f * tief, 0.03f * tief};
    b.stahl({0.0f, -0.038f, 0.085f}, {0.032f, 0.034f, 0.048f}, gehaeuse); // Magazinschacht
    const std::string& magazin = t.form(Slot::Magazin);
    float magazinUnten = -0.16f;
    const std::size_t vorMagazin = modell.quader.size();
    if (magazin.empty()) {
        // Stetig nach vorn geschwungenes 3-Segment-Stahlmagazin (echte MP5-Kurve, ohne Stufen!)
        b.stahl(Vec3{0.0f, -0.070f, 0.085f} + versatz, {0.023f, 0.050f, 0.036f}, DUNKEL, drehungX(-0.10f));
        b.stahl(Vec3{0.0f, -0.114f, 0.092f} + versatz, {0.023f, 0.050f, 0.036f}, DUNKEL, drehungX(-0.24f));
        b.stahl(Vec3{0.0f, -0.155f, 0.106f} + versatz, {0.023f, 0.048f, 0.036f}, DUNKEL, drehungX(-0.38f));
        b.stahl(Vec3{0.0f, -0.114f, 0.092f} + versatz, {0.025f, 0.046f, 0.009f}, STAHL, drehungX(-0.24f), Form::Quader);
        b.stahl(Vec3{0.0f, -0.178f, 0.116f} + versatz, {0.027f, 0.008f, 0.041f}, STAHL, drehungX(-0.38f));
    } else {
        b.setze(versetze(M4_MAGAZIN, mp::MAGAZIN, 0.9f, drehungX(-0.10f)));
        magazinUnten = zeichneMagazin(b, magazin, versatz);
        b.zuruecksetzen();
    }
    if (haltung.magazinWeg) modell.quader.resize(vorMagazin);
    if (t.hat(Slot::Munition)) {
        const unsigned int farbe = t.farbeVon(Slot::Munition, 0xC8A23C);
        (void)magazinUnten;
        b.setze(versetze(M4_MARKE, mp::MARKE));
        zeichneMunitionsMarke(b, farbe);
        b.zuruecksetzen();
    }

    // --- Unterlauf, Seitenschiene, Anhänger -------------------------------------
    b.setze(versetze(M4_UNTERLAUF, mp::UNTERLAUF));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), haltung.zweibeinAnteil, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.040f, 0.20f};
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, mp::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, mp::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    if (haltung.haende) {
        Vec3 hand = linkeHand + Vec3{0.0f, -0.13f * tief, -0.10f * tief};
        if (haltung.handSpannen > 0.0f) hand = mische(hand, spanngriff + Vec3{-0.030f, 0.004f, 0.0f}, haltung.handSpannen);
        zeichneHaendeLangwaffe(b, {0.004f, -0.086f, -0.073f}, hand);
    }
}

Vec3 slotAnkerMp(Slot slot) {
    switch (slot) {
    case Slot::Muendung: return {0.0f, -0.004f, 0.37f};
    case Slot::Lauf: return {0.0f, 0.030f, 0.31f};
    case Slot::Unterlauf: return {0.0f, -0.075f, 0.215f};
    case Slot::Magazin: return {0.0f, -0.12f, 0.10f};
    case Slot::Munition: return {0.0f, -0.17f, 0.12f};
    case Slot::Seitenschiene: return {-0.040f, -0.008f, 0.23f};
    case Slot::UmbauKit: return {0.0f, 0.036f, 0.04f};
    case Slot::Anhaenger: return mp::ANHAENGER + Vec3{-0.004f, 0.046f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
