#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 15. Taktische Armbrust: schlankes Taktik-Chassis mit Pfeilschiene, markanten
//     geschwungenen Wurfarmen (Compound-Rollen bei lauf_schwer), gespannter Sehne,
//     eingelegtem Bolzen mit farbiger Spezialspitze & optionalem 5-Bolzen-Magazin
// ---------------------------------------------------------------------------

namespace armbr {
const float SCHIENE_Y = 0.022f;
const Vec3 OPTIK{0.0f, 0.051f, -0.015f};
const Vec3 UNTERLAUF{0.0f, -0.025f, 0.240f};
const Vec3 SEITE{-0.028f, 0.002f, 0.270f};
const Vec3 SCHAFT{0.0f, -0.004f, -0.140f};
const Vec3 GRIFF{0.0f, -0.068f, -0.088f};
const Vec3 ABZUG{0.0f, -0.042f, -0.024f};
const Vec3 MARKE{-0.024f, 0.008f, 0.065f};
const Vec3 ANHAENGER{-0.024f, -0.026f, -0.118f};
} // namespace armbr

void baueArmbrust(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = 0x2B3036, gehaeuse = 0x1E2228;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    if (kosmetik == "camo") {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const bool repetier = !t.form(Slot::UmbauKit).empty();

    // --- Taktischer Armbrust-Rahmen, lange Pfeilschiene & vorderer Fußbügel -----
    b.polymer({0.0f, -0.004f, 0.025f}, {0.042f, 0.044f, 0.340f}, kunststoff);    // Hauptkörper
    b.stahl({0.0f, 0.014f, 0.245f}, {0.034f, 0.024f, 0.440f}, gehaeuse);          // Aluminium-Pfeilbahn
    b.teil({0.0f, 0.0265f, 0.245f}, {0.010f, 0.003f, 0.430f}, SCHWARZ, Mat4{}, InstanzArt::Normal); // Pfeilnut
    // Fingerschutz-Flügel links und rechts entlang des Vorderschafts
    b.polymer({0.0f, -0.014f, 0.240f}, {0.048f, 0.024f, 0.220f}, kunststoff);
    // Optikbrücke hinten über dem Sehnenschloss (mit vorderer & hinterer Stütze fest am Rahmen)
    b.stahl({0.0f, 0.030f, -0.076f}, {0.022f, 0.026f, 0.026f}, DUNKEL);
    b.stahl({0.0f, 0.030f, 0.046f}, {0.022f, 0.026f, 0.026f}, DUNKEL);
    b.stahl({0.0f, 0.046f, -0.015f}, {0.024f, 0.012f, 0.165f}, DUNKEL);
    zeichneSchienenKerben(b, 0.0528f, -0.088f, 0.058f, 0.018f);
    // Abzugs- & Griffgehäuse bündig unter dem Hauptkörper
    b.stahl({0.0f, -0.030f, -0.028f}, {0.028f, 0.020f, 0.115f}, gehaeuse);
    // Vorderer Riser-Kopf + Fußspannbügel (Stirrup)
    b.stahl({0.0f, 0.012f, 0.472f}, {0.086f, 0.038f, 0.044f}, gehaeuse);
    b.stahl({-0.048f, 0.012f, 0.525f}, {0.008f, 0.010f, 0.105f}, DUNKEL);
    b.stahl({0.048f, 0.012f, 0.525f}, {0.008f, 0.010f, 0.105f}, DUNKEL);
    b.stahl({0.0f, 0.012f, 0.576f}, {0.104f, 0.010f, 0.010f}, DUNKEL);
    modell.muendung = {0.0f, armbr::SCHIENE_Y, 0.540f};
    modell.auswurf = {0.0f, armbr::SCHIENE_Y, 0.220f};

    // --- Geschwungene Wurfarme (kompakt / standard / lang / Compound mit Rollen) -
    const std::string& lauf = t.form(Slot::Lauf);
    float spannweite = 0.235f;
    bool compound = false;
    if (lauf == "barrel_short") spannweite = 0.175f;
    else if (lauf == "barrel_carbon") spannweite = 0.195f;
    else if (lauf == "barrel_long") spannweite = 0.295f;
    else if (lauf == "barrel_heavy") {
        spannweite = 0.255f;
        compound = true;
    }
    const float tipZ = 0.355f - 0.03f * (spannweite - 0.235f);
    for (float s : {-1.0f, 1.0f}) {
        // Geschwungener Carbon-Wurfarm von der Riser-Aufnahme schräg nach außen & hinten
        const Vec3 a{s * 0.038f, 0.014f, 0.468f};
        const Vec3 e{s * spannweite, 0.014f, tipZ};
        const Vec3 d = e - a;
        const float l = std::hypot(d.x, d.z);
        const float w = std::atan2(d.x, d.z);
        b.polymer((a + e) * 0.5f, {0.014f, 0.026f, l}, kunststoff, drehungY(w));
        b.stahl((a + e) * 0.5f + Vec3{0.0f, 0.014f, 0.0f}, {0.010f, 0.004f, l * 0.85f}, gehaeuse, drehungY(w));
        if (compound) {
            // Compound-Umlenkrollen (Cams) an den Wurfarm-Enden
            b.zylinderY(e, 0.044f, 0.014f, BRONZE, InstanzArt::WaffenBlank);
            b.zylinderY(e, 0.014f, 0.032f, DUNKEL);
        } else {
            b.stahl(e, {0.018f, 0.030f, 0.018f}, DUNKEL);
        }
    }

    // --- Gespannte Sehne (springt beim Nachladen / Schuss sichtbar!) ------------
    const float sehneZ = mische(0.115f, 0.340f, std::clamp(haltung.magazinTief * 1.4f, 0.0f, 1.0f));
    for (float s : {-1.0f, 1.0f}) {
        const Vec3 a{0.0f, armbr::SCHIENE_Y + 0.004f, sehneZ};
        const Vec3 e{s * spannweite, 0.016f, tipZ};
        const Vec3 d = e - a;
        const float l = std::hypot(d.x, d.z);
        const float w = std::atan2(d.x, d.z);
        b.stahl((a + e) * 0.5f, {0.0032f, 0.0032f, l}, 0xB8C0C8, drehungY(w), Form::Quader);
    }

    // --- Eingelegter Carbon-Bolzen mit farbiger Spezialspitze -------------------
    const unsigned int spitzF = t.hat(Slot::Munition) ? t.farbeVon(Slot::Munition, 0xC8D0D8) : 0xC8D0D8;
    const bool sprengOptik = t.hat(Slot::Munition) && t.farbeVon(Slot::Munition, 0) == 0xD8522Au;
    if (!haltung.magazinWeg) {
        const float bZ = 0.320f - 0.06f * haltung.magazinTief;
        b.zylinderZ({0.0f, armbr::SCHIENE_Y + 0.006f, bZ}, 0.0085f, 0.390f, DUNKEL); // Bolzenschaft
        // Grüne Befiederung hinten
        b.polymer({0.0f, armbr::SCHIENE_Y + 0.006f, bZ - 0.145f}, {0.032f, 0.003f, 0.056f}, 0x4CD45A);
        // Spitze (Standard = Jagdspitze, Sprengbolzen = dicker orange-glühender Sprengkopf!)
        b.stahl({0.0f, armbr::SCHIENE_Y + 0.006f, bZ + 0.210f},
                {sprengOptik ? 0.022f : 0.015f, sprengOptik ? 0.022f : 0.015f, 0.044f}, spitzF, Mat4{}, Form::Fase);
        if (sprengOptik) {
            b.teil({0.0f, armbr::SCHIENE_Y + 0.006f, bZ + 0.232f}, {0.012f, 0.012f, 0.010f}, 0xFF6A22, Mat4{},
                   InstanzArt::Leuchtend);
        }
    }

    // --- Optionales 5-Bolzen-Repetiermagazin (flache Doppelreihen-Kassette unter der Visierlinie) ---
    if (repetier) {
        // Hauptkassette: 3 mm Überlappung mit Pfeilbahn (Y=0.026), breiter als Pfeilbahn (±0.017) & Hauptkörper (±0.021) -> kein Z-Fighting
        b.polymer({0.0f, 0.0355f, 0.215f}, {0.044f, 0.025f, 0.244f}, gehaeuse);
        // Flache Bronze-Federführung oben (max Y = 0.0515f < Optikbrücke 0.052f -> 100 % freie Sicht durch Rotpunkt/Mikro/Holo/Korn)
        b.stahl({0.0f, 0.0490f, 0.215f}, {0.028f, 0.005f, 0.228f}, BRONZE);
        // Vorderer Zuführ-Anschlag (eingerückt in X & Y, 4 mm Überlappung in Z)
        b.stahl({0.0f, 0.0355f, 0.339f}, {0.038f, 0.020f, 0.012f}, DUNKEL);
        // Seitliche Führungsleisten links & rechts (1 mm Überlappung mit Kassette)
        for (float s : {-1.0f, 1.0f}) {
            b.stahl({s * 0.0225f, 0.0355f, 0.215f}, {0.003f, 0.014f, 0.190f}, DUNKEL);
        }
    }

    // --- Schaft, Griff & Abzug --------------------------------------------------
    if (haltung.schaftSichtbar) {
        const std::string& schaft = t.form(Slot::Schaft);
        if (schaft.empty()) {
            b.polymer({0.0f, -0.006f, -0.235f}, {0.036f, 0.042f, 0.195f}, kunststoff);
            b.polymer({0.0f, -0.054f, -0.245f}, {0.028f, 0.020f, 0.155f}, gehaeuse, drehungX(-0.22f));
            b.polymer({0.0f, -0.026f, -0.338f}, {0.040f, 0.106f, 0.020f}, GUMMI);
        } else {
            b.setze(versetze(M4_SCHAFT, armbr::SCHAFT));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }
    b.setze(versetze(M4_GRIFF, armbr::GRIFF));
    zeichneGriff(b, t.form(Slot::Griff), kunststoff);
    b.setze(versetze(M4_ABZUG, armbr::ABZUG));
    zeichneAbzug(b, t.form(Slot::Abzug));
    b.zuruecksetzen();

    // --- Optik oder beleuchtetes Armbrust-Stufenkorn ----------------------------
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        b.stahl({0.0f, 0.0540f, -0.072f}, {0.024f, 0.008f, 0.015f}, DUNKEL);
        b.stahl({-0.0085f, 0.062f, -0.072f}, {0.0045f, 0.016f, 0.010f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0085f, 0.062f, -0.072f}, {0.0045f, 0.016f, 0.010f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0f, 0.060f, 0.052f}, {0.0032f, 0.018f, 0.006f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.068f, 0.0482f}, {0.0026f, 0.0026f, 0.0018f}, 0x52FF84, Mat4{}, InstanzArt::Leuchtend);
        modell.visierHoehe = 0.0685f;
    } else {
        b.setze(versetze(M4_OPTIK, armbr::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- Munitionsmarke, Unterlauf, Seitenschiene, Anhänger & Hände -------------
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, armbr::MARKE));
        zeichneMunitionsMarke(b, spitzF);
        b.zuruecksetzen();
    }
    b.setze(versetze(M4_UNTERLAUF, armbr::UNTERLAUF));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), haltung.zweibeinAnteil, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.028f, 0.235f};
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, armbr::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, armbr::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    if (haltung.haende) {
        Vec3 hand = linkeHand;
        if (haltung.magazinTief > 0.0f) {
            hand = mische(hand, Vec3{-0.010f, 0.030f, sehneZ}, sanft(haltung.magazinTief * 1.8f));
        }
        zeichneHaendeLangwaffe(b, armbr::GRIFF + Vec3{0.004f, 0.006f, 0.008f}, hand);
    }
}

Vec3 slotAnkerArmbrust(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.108f, -0.015f};
    case Slot::Lauf: return {0.0f, 0.042f, 0.420f};
    case Slot::Unterlauf: return {0.0f, -0.072f, 0.240f};
    case Slot::Munition: return {0.0f, 0.052f, 0.500f};
    case Slot::Schaft: return {0.0f, -0.010f, -0.250f};
    case Slot::Griff: return {0.0f, -0.118f, -0.092f};
    case Slot::Seitenschiene: return {-0.034f, 0.002f, 0.270f};
    case Slot::Abzug: return {0.0f, -0.056f, -0.024f};
    case Slot::UmbauKit: return {0.0f, 0.052f, 0.215f};
    case Slot::Kosmetik: return {0.0f, 0.002f, 0.120f};
    case Slot::Anhaenger: return armbr::ANHAENGER + Vec3{-0.004f, 0.040f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
