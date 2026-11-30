#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 3. Pump-Schrotflinte (Remington 870 Tactical): schwarzer taktischer Festschaft
//    mit integriertem ergonomischem Pistolengriff, oben hinten abgerundeter
//    Stahl-Receiver mit bündigem Abzugsbügel, langer Lauf + bündiges
//    Röhrenmagazin mit Verlängerungs-Kupplung & vorderer Schelle + gerippte Pumpe
// ---------------------------------------------------------------------------

namespace schrot {
const float LAUF_Y = 0.022f, LAUF_ANFANG = 0.108f;
const float ROEHRE_Y = -0.006f;
const Vec3 OPTIK{0.0f, 0.045f, 0.000f};
const Vec3 SEITE{-0.030f, 0.008f, 0.435f};
const Vec3 SCHAFT{0.0f, -0.008f, -0.108f};
const Vec3 GRIFF{0.0f, -0.068f, -0.118f};
const Vec3 MARKE{-0.0205f, -0.006f, 0.042f};
const Vec3 ANHAENGER{-0.021f, -0.014f, -0.088f};
} // namespace schrot

void baueSchrotflinte(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    unsigned int kunststoff = 0x202226, gehaeuse = 0x2B2F35;
    if (getarnt) {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const unsigned int laufFarbe = getarnt ? b.ton(gehaeuse, 0.85f) : 0x262A30;
    const unsigned int rippeFarbe = getarnt ? b.ton(kunststoff, 0.82f) : 0x17191D;
    const bool halbautomatik = t.form(Slot::UmbauKit) == "halbautomatik";
    const float pump = haltung.pumpAnteil;

    // --- 1) Charakteristischer oben hinten abgerundeter Remington-870-Stahl-Receiver ---
    // Flacher parkerisierter Hauptkörper (z = -0.104 .. +0.112, y = -0.025 .. +0.022)
    b.stahl({0.0f, -0.002f, 0.004f}, {0.038f, 0.046f, 0.216f}, gehaeuse);
    // Charakteristisch gerundeter oberer Rücken, vorn flach bis Laufansatz & hinten weich abfallend!
    b.stahl({0.0f, 0.022f, 0.022f}, {0.034f, 0.024f, 0.178f}, gehaeuse);
    b.zylinderZ({0.0f, 0.020f, 0.022f}, 0.0376f, 0.176f, gehaeuse);
    b.zylinderX({0.0f, 0.019f, -0.066f}, 0.0376f, 0.0374f, gehaeuse, InstanzArt::WaffenStahl); // weiche Rundung hinten!
    b.keil({0.0f, 0.004f, -0.095f}, {0.0365f, 0.042f, 0.042f}, gehaeuse, Mat4{}, InstanzArt::WaffenStahl);
    // Bündige Lauf- & Magazinrohr-Anschlussmuffen an der Receiver-Stirn
    b.zylinderZ({0.0f, schrot::LAUF_Y, 0.114f}, 0.0295f, 0.018f, laufFarbe);
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, 0.114f}, 0.0285f, 0.018f, laufFarbe);

    // Ovales seitliches Auswurffenster rechts (+X) mit sauber abgesetztem Verschluss (gleitet beim Pumpen!)
    b.stahl({0.0192f, 0.018f, 0.048f}, {0.0022f, 0.023f, 0.080f}, DUNKEL, Mat4{}, Form::Quader);
    b.teil({0.0196f, 0.018f, 0.048f}, {0.0024f, 0.019f, 0.074f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0202f, 0.018f, 0.052f - 0.044f * pump}, {0.0024f, 0.016f, 0.056f},
            halbautomatik ? BRONZE : VERSCHLUSS, Mat4{}, Form::Quader);
    // Kleiner Auszieher-Akzent auf dem Verschluss (Referenzbild!)
    b.stahl({0.0212f, 0.019f, 0.072f - 0.044f * pump}, {0.0014f, 0.0045f, 0.014f}, STAHL, Mat4{}, Form::Quader);
    modell.auswurf = {0.024f, 0.018f, 0.048f};

    // Zwei bündige Gehäusestifte auf beiden Seiten (R870-Markenzeichen!)
    b.zylinderX({0.0f, -0.011f, -0.048f}, 0.0062f, 0.0394f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, -0.011f, 0.018f}, 0.0062f, 0.0394f, STIFT, InstanzArt::WaffenBlank);

    // Ladeluke unten mit blankem Zuführlöffel (Carrier) & kleinem Action-Bar-Freigabehebel
    b.teil({0.0f, -0.0255f, 0.044f}, {0.026f, 0.004f, 0.092f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0f, -0.0242f, 0.040f}, {0.020f, 0.003f, 0.076f}, VERSCHLUSS, Mat4{}, Form::Quader);
    b.stahl({0.0f, -0.0285f, -0.014f}, {0.008f, 0.006f, 0.022f}, DUNKEL, drehungX(-0.22f)); // Freigaberiegel

    // Bündiger Abzugsbügel & Abzug direkt unter dem hinteren Receiver (null Luftspalt!)
    b.stahl({0.0f, -0.027f, -0.062f}, {0.026f, 0.009f, 0.088f}, DUNKEL); // feste Abzugsgruppen-Platte
    // Geschwungener geschlossener Bügel vom Pistolengriff-Ansatz vorn nahtlos an die Receiver-Unterkante
    b.strebe({0.0f, -0.028f, -0.100f}, {0.0f, -0.052f, -0.090f}, 0.014f, 0.006f, DUNKEL);
    b.strebe({0.0f, -0.052f, -0.090f}, {0.0f, -0.054f, -0.058f}, 0.014f, 0.006f, DUNKEL);
    b.strebe({0.0f, -0.054f, -0.058f}, {0.0f, -0.027f, -0.024f}, 0.014f, 0.006f, DUNKEL);
    b.zylinderX({0.0f, -0.052f, -0.090f}, 0.0065f, 0.014f, DUNKEL);
    b.zylinderX({0.0f, -0.054f, -0.058f}, 0.0065f, 0.014f, DUNKEL);
    const bool matchAbzug = t.form(Slot::Abzug) == "abzug_match";
    b.stahl({0.0f, -0.038f, -0.064f}, {0.0055f, 0.024f, 0.0065f}, matchAbzug ? 0xC43A2E : STIFT, drehungX(-0.24f));
    b.zylinderX({0.0f, -0.032f, -0.092f}, 0.0060f, 0.028f, matchAbzug ? 0xC8372B : DUNKEL); // Quersicherung

    if (halbautomatik) {
        b.stahl({0.0f, 0.0365f, 0.012f}, {0.028f, 0.0055f, 0.145f}, BRONZE);
    }

    // --- 2) Langer glatter Lauf & bündiges Röhrenmagazin in voller Länge --------
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.455f, laufDicke = 0.0245f;
    if (lauf == "lauf_kurz") laufLaenge = 0.310f;
    else if (lauf == "lauf_carbon") laufLaenge = 0.375f;
    else if (lauf == "lauf_lang") laufLaenge = 0.595f;
    else if (lauf == "lauf_schwer") laufDicke = 0.0305f;
    const float laufEnde = schrot::LAUF_ANFANG + laufLaenge;

    // Glatter runder Stahl-Lauf (ohne schwebende Schiene – sauber wie im Referenzbild!)
    b.zylinderZ({0.0f, schrot::LAUF_Y, schrot::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge + 0.008f,
                laufFarbe);
    if (lauf == "lauf_schwer") {
        for (int i = 0; i < 4; ++i) {
            b.zylinderZ({0.0f, schrot::LAUF_Y, laufEnde - 0.065f - 0.032f * static_cast<float>(i)}, laufDicke + 0.0045f,
                        0.008f, STAHL);
        }
    } else if (lauf == "lauf_carbon") {
        b.zylinderZ({0.0f, schrot::LAUF_Y, schrot::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke + 0.0018f,
                    laufLaenge - 0.08f, 0x242830);
    }

    // Röhrenmagazin direkt unter dem Lauf in voller Länge (bündig bis fast zur Mündung!)
    const bool roehreLang = t.form(Slot::Magazin) == "roehre_lang";
    const float roehreLaenge = roehreLang ? (laufLaenge + 0.028f) : (laufLaenge - 0.004f);
    const float roehreEnde = schrot::LAUF_ANFANG + roehreLaenge;
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, schrot::LAUF_ANFANG + 0.5f * roehreLaenge}, 0.0235f, roehreLaenge + 0.016f,
                laufFarbe);
    // Abgerundete Stirnkappe des Röhrenmagazins
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, roehreEnde + 0.003f}, 0.0220f, 0.007f, DUNKEL);

    // Geriffelte Verlängerungs-Kupplung / Überwurfmutter direkt vor dem Vorderschaft (Referenzbild!)
    const float kuppelZ = std::min(lauf == "lauf_kurz" ? 0.345f : 0.394f, roehreEnde - 0.042f);
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, kuppelZ}, 0.0290f, 0.022f, STAHL);
    for (int i = 0; i < 4; ++i) {
        b.zylinderZ({0.0f, schrot::ROEHRE_Y, kuppelZ - 0.0075f + 0.0050f * static_cast<float>(i)}, 0.0298f, 0.0016f,
                    DUNKEL);
    }

    // Vordere Lauf-Magazin-Schelle inkl. Schraube & unterer Riemenöse kurz vor der Mündung (Referenzbild!)
    const float schelleZ = std::min(laufEnde - 0.056f, roehreEnde - 0.046f);
    b.zylinderZ({0.0f, schrot::LAUF_Y, schelleZ}, laufDicke + 0.0055f, 0.017f, DUNKEL);
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, schelleZ}, 0.0290f, 0.017f, DUNKEL);
    b.stahl({0.0f, 0.008f, schelleZ}, {0.0245f, 0.032f, 0.016f}, DUNKEL); // solide Klemmbrücke zwischen Lauf & Rohr
    b.zylinderX({0.0f, 0.008f, schelleZ}, 0.0065f, 0.027f, STIFT, InstanzArt::WaffenBlank); // Klemmschraube
    // Riemenösen-Bolzen & Ring unten an der Laufschelle
    b.zylinderY({0.0f, schrot::ROEHRE_Y - 0.018f, schelleZ}, 0.0070f, 0.010f, DUNKEL);
    b.zylinderX({0.0f, schrot::ROEHRE_Y - 0.024f, schelleZ}, 0.0105f, 0.0055f, STIFT, InstanzArt::WaffenBlank);
    if (halbautomatik) {
        // Gasabnahme-Ring beim Halbautomatik-Umbau (bündig zwischen Lauf & Rohr)
        b.stahl({0.0f, 0.008f, kuppelZ + 0.026f}, {0.026f, 0.034f, 0.022f}, BRONZE);
    }

    // --- 3) Markanter gerippter Pump-Action-Vorderschaft & doppelte Gleitstangen ---
    const float pumpBasis = lauf == "lauf_kurz" ? 0.252f : 0.292f;
    const float pumpZ = pumpBasis - 0.072f * pump;
    // Zwei stabile Stahl-Gleitstangen (Action Bars) links & rechts – reichen immer tief in Receiver & Pumpe!
    const float stangeStart = 0.088f;
    const float stangeEnde = pumpZ + 0.055f;
    for (float seite : {-1.0f, 1.0f}) {
        b.stahl({seite * 0.0132f, 0.007f, 0.5f * (stangeStart + stangeEnde)},
                {0.0034f, 0.0070f, stangeEnde - stangeStart}, STAHL, Mat4{}, Form::Quader);
    }
    // Gerippter taktischer Pump-Vorderschaft (bündig um das Magazinrohr, 16 scharfe Querrippen!)
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, pumpZ}, 0.0390f, 0.168f, kunststoff, InstanzArt::WaffenPolymer);
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, pumpZ - 0.086f}, 0.0335f, 0.010f, DUNKEL); // hinterer Abschlussring
    b.zylinderZ({0.0f, schrot::ROEHRE_Y, pumpZ + 0.086f}, 0.0335f, 0.010f, DUNKEL); // vorderer Abschlussring
    for (int i = 0; i < 16; ++i) {
        const float rz = pumpZ - 0.071f + 0.0094f * static_cast<float>(i);
        b.zylinderZ({0.0f, schrot::ROEHRE_Y, rz}, 0.0418f, 0.0044f, rippeFarbe, InstanzArt::WaffenPolymer);
    }

    // --- 4) Mündung (Standard: saubere Laufkrone ohne M4-Feuerdämpfer!) ----------
    const std::string& muendung = t.form(Slot::Muendung);
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, schrot::LAUF_Y, laufEnde},
                         laufDicke > 0.027f ? 1.1f : 1.0f));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        b.zylinderZ({0.0f, schrot::LAUF_Y, laufEnde + 0.004f}, laufDicke - 0.001f, 0.004f, laufFarbe);
        b.zylinderZ({0.0f, schrot::LAUF_Y, laufEnde + 0.0065f}, laufDicke * 0.74f, 0.003f, SCHWARZ, InstanzArt::Normal);
        modell.muendung = {0.0f, schrot::LAUF_Y, laufEnde + 0.008f};
    }

    // --- 5) Taktischer Festschaft mit integriertem ergonomischem Pistolengriff ---
    const std::string& schaft = t.form(Slot::Schaft);
    const std::string& griff = t.form(Slot::Griff);
    Vec3 rechteHand{0.004f, -0.068f, -0.132f};
    if (schaft.empty()) {
        // Nahtloser Schaft-Hals direkt hinten aus dem abgerundeten Receiver (null Stufe, null Spalt!)
        b.polymer({0.0f, 0.004f, -0.120f}, {0.0365f, 0.044f, 0.056f}, kunststoff, drehungX(-0.16f));
        b.zylinderX({0.0f, 0.014f, -0.118f}, 0.028f, 0.036f, kunststoff, InstanzArt::WaffenPolymer);
        // Integrierter ergonomischer Pistolengriff direkt hinter dem Abzugsbügel (Referenzbild!)
        const Mat4 griffNeig = drehungX(0.32f);
        const bool ergoGriff = griff == "griff_ergonomisch";
        b.polymer({0.0f, -0.064f, -0.132f}, {ergoGriff ? 0.038f : 0.033f, 0.112f, ergoGriff ? 0.044f : 0.039f},
                  kunststoff, griffNeig);
        b.polymer({0.0f, -0.066f, -0.133f}, {ergoGriff ? 0.0405f : 0.0355f, 0.072f, 0.025f},
                  getarnt ? b.ton(kunststoff, 0.82f) : GUMMI, griffNeig);
        // Leicht ausgestellter ergonomischer Griff-Fuß (Referenzbild!)
        b.polymer({0.0f, -0.118f, -0.150f}, {0.036f, 0.011f, 0.047f}, kunststoff, griffNeig);
        // Nahtlose Übergangskehlen vorn (Abzugsbügel) & hinten (Schaftbauch)
        b.zylinderX({0.0f, -0.022f, -0.106f}, 0.022f, 0.034f, kunststoff, InstanzArt::WaffenPolymer);
        b.zylinderX({0.0f, -0.024f, -0.146f}, 0.024f, 0.035f, kunststoff, InstanzArt::WaffenPolymer);

        if (haltung.schaftSichtbar) {
            // Glatter taktischer Festschaft: gerade abfallender Rücken + sauberer dreieckiger Schaftbauch!
            const Mat4 schaftNeig = drehungX(-0.11f);
            b.polymer({0.0f, -0.012f, -0.264f}, {0.037f, 0.044f, 0.286f}, kunststoff, schaftNeig);
            b.teil({0.0f, 0.006f, -0.264f}, {0.031f, 0.282f, 0.024f}, kunststoff, drehungX(0.5f * PI - 0.11f),
                   InstanzArt::WaffenPolymer, Form::Zylinder); // sanft gerundeter Schaftrücken
            // Schräger Schaftbauch von hinter dem Pistolengriff (-0.144) bis unten zur Schaftkappe (-0.404)!
            b.keil({0.0f, -0.068f, -0.274f}, {0.0365f, 0.088f, 0.258f}, kunststoff, drehungX(PI - 0.11f),
                   InstanzArt::WaffenPolymer);
            // Gummierte, glatt konturierte Schaftkappe hinten mit dezenten Rillen (bündig an der Kappe)
            b.polymer({0.0f, -0.062f, -0.408f}, {0.040f, 0.122f, 0.020f}, GUMMI, schaftNeig);
            for (int i = 0; i < 5; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.104f + 0.021f * f, -0.4135f + 0.0022f * f}, {0.035f, 0.0040f, 0.0040f}, SCHWARZ,
                          schaftNeig, Form::Quader);
            }
            // Untere Riemenöse kurz vor der Schaftkappe (Referenzbild!)
            b.zylinderY({0.0f, -0.108f, -0.362f}, 0.0065f, 0.011f, DUNKEL);
            b.zylinderX({0.0f, -0.114f, -0.362f}, 0.0095f, 0.0050f, STIFT, InstanzArt::WaffenBlank);
        }

        if (griff == "griffband") {
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.044f - 0.023f * static_cast<float>(i), -0.125f - 0.0075f * static_cast<float>(i)},
                          {0.0375f, 0.011f, 0.043f}, 0x8F7F5E, griffNeig);
            }
        } else if (griff == "griff_schnellziel") {
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.044f - 0.023f * static_cast<float>(i), -0.125f - 0.0075f * static_cast<float>(i)},
                          {0.0378f, 0.009f, 0.0435f}, 0xC83A28, griffNeig);
            }
        }
    } else {
        // Bündiger Schaft-Adapterblock hinten am Receiver für alternative Schaft-Attachments!
        b.polymer({0.0f, -0.004f, -0.114f}, {0.037f, 0.044f, 0.028f}, kunststoff);
        if (haltung.schaftSichtbar) {
            b.setze(versetze(M4_SCHAFT, schrot::SCHAFT));
            zeichneSchaft(b, schaft, kunststoff);
        }
        b.setze(versetze(M4_GRIFF, schrot::GRIFF));
        zeichneGriff(b, griff, kunststoff);
        b.zuruecksetzen();
        rechteHand = {0.004f, -0.068f, -0.120f};
    }

    // --- 6) Saubere offene Visierung (Kimme am Laufansatz + Rampenkorn) oder Optik ---
    const std::string& optik = t.form(Slot::Optik);
    // Flaches Rampen-Korn an der Mündung (wie im Referenzbild!)
    const float kornZ = laufEnde - 0.024f;
    b.keil({0.0f, schrot::LAUF_Y + 0.5f * laufDicke + 0.0045f, kornZ - 0.010f}, {0.0085f, 0.010f, 0.026f}, DUNKEL,
           Mat4{}, InstanzArt::WaffenStahl);
    b.stahl({0.0f, schrot::LAUF_Y + 0.5f * laufDicke + 0.0075f, kornZ + 0.004f}, {0.0092f, 0.0085f, 0.009f}, DUNKEL);
    b.teil({0.0f, schrot::LAUF_Y + 0.5f * laufDicke + 0.0105f, kornZ - 0.0012f}, {0.0028f, 0.0028f, 0.0020f},
           0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
    if (optik.empty()) {
        // Kleine niedrige Kimme direkt am Laufansatz (Referenzbild!)
        const float kimmeZ = schrot::LAUF_ANFANG + 0.020f;
        const float kimmeY = schrot::LAUF_Y + 0.5f * laufDicke + 0.0040f;
        b.stahl({0.0f, kimmeY, kimmeZ}, {0.018f, 0.0055f, 0.014f}, DUNKEL);
        b.stahl({-0.0068f, kimmeY + 0.0052f, kimmeZ}, {0.0042f, 0.0065f, 0.008f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0068f, kimmeY + 0.0052f, kimmeZ}, {0.0042f, 0.0065f, 0.008f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({-0.0068f, kimmeY + 0.0060f, kimmeZ - 0.0045f}, {0.0020f, 0.0020f, 0.0014f}, 0xE8ECEF, Mat4{},
               InstanzArt::Leuchtend);
        b.teil({0.0068f, kimmeY + 0.0060f, kimmeZ - 0.0045f}, {0.0020f, 0.0020f, 0.0014f}, 0xE8ECEF, Mat4{},
               InstanzArt::Leuchtend);
        modell.visierHoehe = schrot::LAUF_Y + 0.5f * laufDicke + 0.0105f;
    } else {
        b.stahl({0.0f, 0.0405f, 0.005f}, {0.025f, 0.0085f, 0.145f}, DUNKEL); // bündige Sattelschiene
        zeichneSchienenKerben(b, 0.0454f, -0.058f, 0.068f, 0.020f);
        b.setze(versetze(M4_OPTIK, schrot::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- 7) Patronenhalter links am Gehäuse & Munitionsmarke -------------------
    const unsigned int patronenFarbe = t.farbeVon(Slot::Munition, 0xB0302A);
    if (t.form(Slot::Magazin) == "patronenhalter") {
        b.polymer({-0.0205f, 0.000f, 0.005f}, {0.004f, 0.042f, 0.104f}, DUNKEL);
        for (int i = 0; i < 4; ++i) {
            const float z = -0.032f + 0.024f * static_cast<float>(i);
            b.zylinderY({-0.0275f, 0.004f, z}, 0.011f, 0.040f, patronenFarbe, InstanzArt::WaffenPolymer);
            b.zylinderY({-0.0275f, -0.019f, z}, 0.012f, 0.008f, 0xC9A243, InstanzArt::WaffenBlank);
        }
    }
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, schrot::MARKE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }

    // --- 8) Unterlauf (bündig an der Pumpe), Seitenschiene (mit Rohrschelle!) & Anhänger ---
    b.setze(versetze(M4_UNTERLAUF, {0.0f, -0.024f, pumpZ}));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), 0.0f, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.020f, pumpZ};
    b.zuruecksetzen();
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    if (modell.hatSeitenschiene) {
        // Bündige Seitenrail-Schelle am Magazinrohr & Lauf (damit Laser/Lampe nie schweben!)
        const float sZ = std::min(schrot::SEITE.z, roehreEnde - 0.040f);
        b.zylinderZ({0.0f, schrot::ROEHRE_Y, sZ}, 0.0285f, 0.026f, DUNKEL);
        b.stahl({-0.016f, 0.004f, sZ}, {0.020f, 0.016f, 0.026f}, STAHL);
    }
    b.setze(versetze(M4_SEITE, {schrot::SEITE.x, schrot::SEITE.y, std::min(schrot::SEITE.z, roehreEnde - 0.040f)}));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, schrot::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    if (haltung.haende) {
        Vec3 hand = linkeHand;
        if (haltung.patrone >= 0.0f) {
            const float p = haltung.patrone;
            const Vec3 unten{-0.030f, -0.200f, -0.010f}, vorOeffnung{-0.004f, -0.078f, 0.040f};
            const Vec3 drin{-0.004f, -0.052f, 0.046f};
            if (p < 0.22f) hand = mische(linkeHand, unten, sanft(p / 0.22f));
            else if (p < 0.45f) hand = mische(unten, vorOeffnung, sanft((p - 0.22f) / 0.23f));
            else if (p < 0.65f) hand = mische(vorOeffnung, drin, sanft((p - 0.45f) / 0.20f));
            else hand = mische(drin, linkeHand, sanft((p - 0.65f) / 0.35f));
            if (p >= 0.18f && p < 0.65f) {
                const float rein = p > 0.45f ? sanft((p - 0.45f) / 0.20f) : 0.0f;
                const Vec3 m = hand + Vec3{0.004f, 0.030f, 0.010f} + Vec3{0.0f, 0.006f, 0.030f} * rein;
                b.zylinderZ(m, 0.018f, 0.052f, patronenFarbe, InstanzArt::WaffenPolymer);
                b.zylinderZ(m + Vec3{0.0f, 0.0f, -0.030f}, 0.019f, 0.010f, 0xC9A243, InstanzArt::WaffenBlank);
            }
        }
        zeichneHaendeLangwaffe(b, rechteHand, hand);
    }
}

Vec3 slotAnkerSchrotflinte(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.095f, 0.005f};
    case Slot::Muendung: return {0.0f, 0.022f, 0.590f};
    case Slot::Lauf: return {0.0f, 0.048f, 0.340f};
    case Slot::Unterlauf: return {0.0f, -0.068f, 0.292f};
    case Slot::Magazin: return {0.0f, -0.032f, 0.460f};
    case Slot::Munition: return {0.0f, -0.036f, 0.055f};
    case Slot::Seitenschiene: return {-0.032f, 0.008f, 0.435f};
    case Slot::Schaft: return {0.0f, -0.045f, -0.320f};
    case Slot::Griff: return {0.0f, -0.088f, -0.140f};
    case Slot::Abzug: return {0.0f, -0.044f, -0.064f};
    case Slot::UmbauKit: return {0.0f, 0.042f, 0.055f};
    case Slot::Kosmetik: return {0.0f, 0.024f, -0.030f};
    case Slot::Anhaenger: return schrot::ANHAENGER + Vec3{-0.004f, 0.044f, 0.0f};
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
