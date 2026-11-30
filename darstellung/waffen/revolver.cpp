#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 11. .357 Revolver: schwerer Stahlrahmen mit 6-Kammer-Ausschwenktrommel,
//     ventilierter Laufschiene, freiliegendem Hahn, Holz-/Gummigriff & Speedloader
// ---------------------------------------------------------------------------

namespace revolver {
const float LAUF_Y = 0.024f, LAUF_ANFANG = 0.090f, GROESSE = 0.72f;
const Vec3 TROMMEL{0.0f, 0.007f, 0.048f};
const Vec3 SCHARNIER{-0.022f, -0.015f, 0.048f};
const Vec3 OPTIK{0.0f, 0.044f, 0.095f};
const Vec3 SEITE{0.0f, -0.008f, 0.140f};
const Vec3 MARKE{-0.014f, -0.006f, 0.008f};
const Vec3 ANHAENGER{-0.016f, -0.098f, -0.046f};
constexpr unsigned int HOLZGRIFF = 0x6B4429;
} // namespace revolver

void baueRevolver(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int stahlF = 0x5B626B, griffF = revolver::HOLZGRIFF;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    if (getarnt) {
        stahlF = t.farbeVon(Slot::Kosmetik, STAHL);
        griffF = dunkler(stahlF, 0.72f);
        b.tarne(stahlF, griffF, t.muster());
    }
    const bool jagd = t.form(Slot::UmbauKit) == "karabiner_kit";
    const bool schnelllader = t.form(Slot::UmbauKit) == "schnelllader";

    // --- Massiver Revolver-Rahmen (Oberbrücke, Stoßboden, Unterrahmen) ----------
    b.stahl({0.0f, 0.036f, 0.042f}, {0.022f, 0.010f, 0.118f}, stahlF);         // obere Rahmenbrücke über Trommel
    b.stahl({0.0f, 0.004f, 0.002f}, {0.025f, 0.064f, 0.032f}, stahlF);         // Stoßboden / Rahmen hinten
    b.stahl({0.0f, -0.020f, 0.046f}, {0.023f, 0.018f, 0.098f}, stahlF);        // unterer Rahmenboden
    b.stahl({0.0f, 0.008f, 0.088f}, {0.024f, 0.048f, 0.020f}, stahlF);         // vorderes Rahmenjoch
    // Trommelentriegelung links
    b.stahl({-0.014f, 0.012f, -0.004f}, {0.004f, 0.010f, 0.016f}, DUNKEL);
    // Freiliegender Spornhahn
    b.stahl({0.0f, 0.024f, -0.020f}, {0.007f, 0.024f, 0.016f}, VERSCHLUSS, drehungX(-0.42f));
    // Runder Abzugsbügel & gebogener Abzug
    b.stahl({0.0f, -0.044f, 0.016f}, {0.012f, 0.006f, 0.048f}, stahlF);
    b.stahl({0.0f, -0.032f, 0.038f}, {0.012f, 0.024f, 0.006f}, stahlF, drehungX(0.18f));
    b.stahl({0.0f, -0.029f, 0.012f}, {0.005f, 0.020f, 0.006f},
            t.form(Slot::Abzug) == "abzug_match" ? 0xC43A2E : VERSCHLUSS, drehungX(-0.26f));

    // --- 6-Schuss-Trommel (schwenkt beim Nachladen seitlich nach links aus!) ----
    float schwenk = 0.0f;
    if (haltung.patrone >= 0.0f) schwenk = 0.65f;
    else if (haltung.magazinTief > 0.0f) schwenk = 0.90f * haltung.magazinTief;
    if (schwenk > 0.001f) {
        b.setze(verschiebung(revolver::SCHARNIER) * drehungZ(schwenk) * verschiebung(revolver::SCHARNIER * -1.0f));
    }
    b.zylinderZ(revolver::TROMMEL, 0.044f, 0.056f, stahlF);
    b.zylinderZ(revolver::TROMMEL + Vec3{0.0f, 0.0f, 0.042f}, 0.007f, 0.042f, VERSCHLUSS, InstanzArt::WaffenBlank); // Ausstoßerstange
    const unsigned int patroneFarbe = t.hat(Slot::Munition) ? t.farbeVon(Slot::Munition, 0xD2AA48) : 0xD2AA48;
    for (int i = 0; i < 6; ++i) {
        const float w = 0.5f * PI + static_cast<float>(i) * (PI / 3.0f);
        const Vec3 kOrt = revolver::TROMMEL + Vec3{0.014f * std::cos(w), 0.014f * std::sin(w), 0.0f};
        // Flutungen zwischen den Kammern + sichtbare Patronenböden hinten
        const float fw = w + PI / 6.0f;
        b.zylinderZ(revolver::TROMMEL + Vec3{0.0225f * std::cos(fw), 0.0225f * std::sin(fw), 0.002f}, 0.0065f, 0.040f, DUNKEL);
        b.zylinderZ(kOrt + Vec3{0.0f, 0.0f, -0.0285f}, 0.0095f, 0.003f, patroneFarbe, InstanzArt::WaffenBlank);
    }
    if (schnelllader) {
        b.zylinderZ(revolver::TROMMEL + Vec3{0.0f, 0.0f, -0.032f}, 0.036f, 0.005f, BRONZE, InstanzArt::WaffenBlank);
    }
    b.zuruecksetzen();
    modell.auswurf = {-0.024f, revolver::TROMMEL.y, revolver::TROMMEL.z};

    // --- Schwerer Revolverlauf mit ventilierter Schiene & Unterlauf-Gewicht -----
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.125f, laufDicke = 0.020f;
    if (lauf == "lauf_kurz") laufLaenge = 0.068f;
    else if (lauf == "lauf_carbon") laufLaenge = 0.095f;
    else if (lauf == "lauf_lang") laufLaenge = 0.185f;
    else if (lauf == "lauf_schwer") laufDicke = 0.026f;
    if (jagd) laufLaenge += 0.055f;
    const float laufEnde = revolver::LAUF_ANFANG + laufLaenge;
    const float laufMitteZ = revolver::LAUF_ANFANG + 0.5f * laufLaenge;
    b.zylinderZ({0.0f, revolver::LAUF_Y, laufMitteZ}, laufDicke, laufLaenge, stahlF);
    // Volles Unterlauf-Gehäuse (Full Underlug im Python/686-Stil)
    b.stahl({0.0f, 0.009f, laufMitteZ - 0.004f}, {0.016f, 0.018f, laufLaenge - 0.008f}, stahlF);
    // Ventilierte Laufschiene oben
    b.stahl({0.0f, revolver::LAUF_Y + 0.5f * laufDicke + 0.0055f, laufMitteZ}, {0.011f, 0.004f, laufLaenge - 0.006f}, stahlF);
    for (float z = revolver::LAUF_ANFANG + 0.016f; z < laufEnde - 0.014f; z += 0.026f) {
        b.stahl({0.0f, revolver::LAUF_Y + 0.5f * laufDicke + 0.002f, z}, {0.008f, 0.005f, 0.008f}, DUNKEL, Mat4{}, Form::Quader);
    }
    b.zylinderZ({0.0f, revolver::LAUF_Y, laufEnde + 0.001f}, 0.010f, 0.003f, SCHWARZ, InstanzArt::Normal);
    if (jagd) {
        b.stahl({0.0f, 0.042f, laufMitteZ - 0.015f}, {0.018f, 0.005f, laufLaenge + 0.020f}, DUNKEL);
        zeichneSchienenKerben(b, 0.045f, laufMitteZ - 0.015f - 0.5f * (laufLaenge + 0.020f) + 0.008f, laufEnde - 0.012f,
                              0.015f);
    }

    // --- Klassisch geschwungener Revolver-Griff (Holz oder Skin) ----------------
    const Mat4 griffNeig = drehungX(0.36f);
    const std::string& griff = t.form(Slot::Griff);
    b.polymer({0.0f, -0.056f, -0.026f}, {0.028f, 0.104f, 0.040f}, griffF, griffNeig);
    b.teil({0.0f, -0.056f, -0.043f}, {0.026f, 0.098f, 0.014f}, stahlF, griffNeig, InstanzArt::WaffenStahl, Form::Zylinder);
    b.polymer({0.0f, -0.102f, -0.045f}, {0.032f, 0.018f, 0.046f}, griffF, griffNeig); // ausgestellter Griffboden
    if (griff == "griffband") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.019f * static_cast<float>(i), -0.017f - 0.007f * static_cast<float>(i)},
                      {0.032f, 0.009f, 0.044f}, 0x8F7F5E, griffNeig);
        }
    } else if (griff == "griff_schnellziel") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.019f * static_cast<float>(i), -0.017f - 0.007f * static_cast<float>(i)},
                      {0.032f, 0.0085f, 0.044f}, 0xC83A28, griffNeig);
        }
    } else if (griff == "griff_ergonomisch") {
        b.polymer({0.0f, -0.058f, -0.028f}, {0.034f, 0.088f, 0.044f}, GUMMI, griffNeig);
    }

    // --- Mündung & Anschlagschaft -----------------------------------------------
    const std::string& muendung = t.form(Slot::Muendung);
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, revolver::LAUF_Y, laufEnde}, revolver::GROESSE));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        modell.muendung = {0.0f, revolver::LAUF_Y, laufEnde + 0.004f};
    }
    if (t.form(Slot::Schaft) == "anschlagschaft" && haltung.schaftSichtbar) {
        b.stahl({0.0f, -0.048f, -0.068f}, {0.024f, 0.028f, 0.028f}, DUNKEL);
        b.zylinderZ({0.012f, -0.048f, -0.165f}, 0.008f, 0.19f, STAHL);
        b.zylinderZ({-0.012f, -0.048f, -0.165f}, 0.008f, 0.19f, STAHL);
        b.polymer({0.0f, -0.058f, -0.262f}, {0.034f, 0.092f, 0.020f}, GUMMI);
    }

    // --- Optik oder klassische Revolver-Visierung mit orangefarbenem Rampenkorn -
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        const float yVis = revolver::LAUF_Y + 0.5f * laufDicke + 0.008f;
        b.stahl({-0.0065f, 0.044f, -0.008f}, {0.005f, 0.009f, 0.009f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0065f, 0.044f, -0.008f}, {0.005f, 0.009f, 0.009f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0f, yVis + 0.005f, laufEnde - 0.012f}, {0.004f, 0.011f, 0.016f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, yVis + 0.0085f, laufEnde - 0.0208f}, {0.003f, 0.003f, 0.0018f}, 0xFF5A24, Mat4{},
               InstanzArt::Leuchtend);
        modell.visierHoehe = yVis + 0.008f;
    } else {
        b.stahl({0.0f, 0.041f, 0.090f}, {0.018f, 0.005f, 0.095f}, DUNKEL);
        b.setze(versetze(M4_OPTIK, revolver::OPTIK, (optik == "rotpunkt_mini" || optik == "optik_mikro") ? 1.0f : 0.82f));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- Munitionsmarke, Seitenschiene, Anhänger --------------------------------
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, revolver::MARKE, revolver::GROESSE));
        zeichneMunitionsMarke(b, patroneFarbe);
        b.zuruecksetzen();
    }
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, {0.0f, -0.003f, std::min(laufEnde - 0.016f, 0.145f)}, 0.78f, drehungZ(-0.5f * PI)));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, revolver::ANHAENGER, 0.9f));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- Hände (mit Einzelnachlade-Patrone in der linken Hand!) -----------------
    if (haltung.haende) {
        const Mat4 pDreh = drehungX(0.32f);
        b.polymer({0.004f, -0.056f, -0.032f}, {0.045f, 0.068f, 0.052f}, HANDSCHUH, pDreh);
        b.polymer({0.025f, -0.054f, -0.024f}, {0.007f, 0.048f, 0.022f}, KNOECHEL, pDreh);
        Vec3 handOrt{-0.026f, -0.058f, -0.012f};
        if (haltung.patrone >= 0.0f) {
            const float p = haltung.patrone;
            const Vec3 unten{-0.075f, -0.155f, 0.010f}, vorTrommel{-0.058f, 0.005f, -0.010f}, drin{-0.048f, 0.008f, 0.022f};
            if (p < 0.25f) handOrt = mische(handOrt, unten, sanft(p / 0.25f));
            else if (p < 0.50f) handOrt = mische(unten, vorTrommel, sanft((p - 0.25f) / 0.25f));
            else if (p < 0.75f) handOrt = mische(vorTrommel, drin, sanft((p - 0.50f) / 0.25f));
            else handOrt = mische(drin, handOrt, sanft((p - 0.75f) / 0.25f));
            if (p >= 0.20f && p < 0.72f) {
                const Vec3 pOrt = handOrt + Vec3{0.016f, 0.012f, 0.024f};
                b.zylinderZ(pOrt, 0.0095f, 0.036f, patroneFarbe, InstanzArt::WaffenBlank);
            }
        } else if (haltung.magazinTief > 0.0f) {
            handOrt = mische(handOrt, Vec3{-0.064f, -0.012f, 0.006f}, haltung.magazinTief);
        }
        b.polymer(handOrt, {0.030f, 0.064f, 0.054f}, HANDSCHUH, pDreh);
        b.polymer(handOrt + Vec3{-0.014f, 0.002f, 0.008f}, {0.006f, 0.044f, 0.022f}, KNOECHEL, pDreh);
        zeichneSpielerUnterarm(b, handOrt + Vec3{-0.060f, -0.080f, -0.180f}, drehungY(0.35f) * drehungX(-0.45f), 0.32f, 0.058f,
                               true);
        zeichneSpielerUnterarm(b, {0.060f, -0.140f, -0.195f}, drehungY(-0.32f) * drehungX(-0.45f), 0.32f, 0.058f, false);
    }
}

Vec3 slotAnkerRevolver(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.078f, 0.095f};
    case Slot::Muendung: return {0.0f, revolver::LAUF_Y, 0.235f};
    case Slot::Lauf: return {0.0f, 0.052f, 0.165f};
    case Slot::Munition: return {-0.022f, 0.007f, 0.048f};
    case Slot::Schaft: return {0.0f, -0.056f, -0.145f};
    case Slot::Griff: return {0.0f, -0.070f, -0.032f};
    case Slot::Seitenschiene: return {0.0f, -0.026f, 0.145f};
    case Slot::Abzug: return {0.0f, -0.034f, 0.016f};
    case Slot::UmbauKit: return {0.0f, 0.026f, 0.048f};
    case Slot::Kosmetik: return {0.0f, 0.018f, 0.115f};
    case Slot::Anhaenger: return revolver::ANHAENGER + Vec3{-0.004f, 0.048f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
