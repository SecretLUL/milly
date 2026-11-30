#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 12. AA-12 (Vollautomatische Kampf-Schrotflinte): monolithisches mattschwarzes
//     Polymer-Halbschalen-Gehäuse mit durchgehend flachem Rücken bis zum
//     integrierten Vollkolben, vertieften Vorderschaft- & Griff-Inlays,
//     freiliegendem gebürstetem Stahllauf, hohen gebürsteten Edelstahl-Visiertürmen,
//     nach vorn geschwungenem Spannhaken, Edelstahl-Abzugsbügelstange mit
//     Magazinauslöser & charakteristischem Draht-Stützbügel, 8-/12-Schuss-Kasten-
//     oder 20-Schuss-Trommelmagazin
// ---------------------------------------------------------------------------

namespace aa12 {
const float LAUF_Y = -0.001f, LAUF_ANFANG = 0.340f;
const Vec3 OPTIK{0.0f, 0.0505f, -0.005f};
const Vec3 UNTERLAUF{0.0f, -0.0345f, 0.235f};
const Vec3 SEITE{-0.037f, 0.015f, 0.265f};
const Vec3 SCHAFT{0.0f, 0.008f, -0.132f};
const Vec3 GRIFF{0.0f, -0.088f, -0.082f};
const Vec3 MARKE{-0.0245f, 0.012f, 0.068f};
const Vec3 ANHAENGER{-0.0245f, -0.020f, -0.115f};
constexpr unsigned int EDELSTAHL = 0xAEB5BE;   // heller gebürsteter Edelstahl (Visiertürme, Bügel, Draht, Querstift)
constexpr unsigned int EDELSTAHL_D = 0x8C949E; // tieferer gebürsteter Stahl (Lauf, Führungsschiene)
constexpr unsigned int MAG_GRAU = 0x2F333A;    // dunkles Anthrazit-Stahlmagazin (wie im Referenzfoto)
} // namespace aa12

void baueAa12(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    unsigned int kunststoff = 0x24272C;
    if (getarnt) {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        b.tarne(kunststoff, dunkler(kunststoff, 0.72f), t.muster());
    }
    const unsigned int inlayFarbe = getarnt ? b.ton(kunststoff, 0.80f) : 0x17191D;
    const unsigned int fuge = getarnt ? SCHWARZ : 0x111316;

    const std::string& schaft = t.form(Slot::Schaft);
    const std::string& optik = t.form(Slot::Optik);
    const bool vollSchaft = schaft.empty() && haltung.schaftSichtbar;

    // --- 1) Monolithisches AA-12-Polymer-Halbschalen-Gehäuse & Vollkolben -------
    // Durchgehend flacher Rücken (y = +0.042) von der geraden Stirn bis zum Heck!
    const float naseVorn = 0.354f;
    const float rueckenHinten = vollSchaft ? -0.350f : -0.124f;
    const float rueckenL = naseVorn - rueckenHinten;
    const float rueckenMitte = 0.5f * (rueckenHinten + naseVorn);
    b.polymer({0.0f, 0.010f, rueckenMitte}, {0.048f, 0.064f, rueckenL}, kunststoff);
    // Feine abgerundete Oberkante entlang des flachen Rückens für saubere Lichtkanten
    b.polymer({0.0f, 0.041f, rueckenMitte}, {0.043f, 0.004f, rueckenL - 0.004f}, kunststoff);
    // Sanft nach vorn ansteigende Vorderschaft-Unterkante (z = +0.104 .. +0.354, y = -0.034 -> -0.022)
    b.keil({0.0f, -0.027f, 0.229f}, {0.0472f, 0.014f, 0.250f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
    // Weich abgerundete untere Frontnase
    b.zylinderX({0.0f, -0.016f, naseVorn - 0.005f}, 0.012f, 0.0472f, kunststoff, InstanzArt::WaffenPolymer);
    // Magazinschacht-Bereich (setzt die Vorderschaft-Unterkante bündig fort)
    b.polymer({0.0f, -0.027f, 0.070f}, {0.0476f, 0.014f, 0.072f}, kunststoff);
    // Markanter unterer Systembauch direkt über dem Abzug (y = -0.044, hinter der Magazinstufe)
    b.polymer({0.0f, -0.032f, -0.017f}, {0.0474f, 0.024f, 0.104f}, kunststoff);
    // Konkaver Übergang hinter dem Pistolengriff hinauf in den Hinterschaft
    b.keil({0.0f, -0.034f, -0.104f}, {0.039f, 0.024f, 0.030f}, kunststoff, drehungZ(PI), InstanzArt::WaffenPolymer);

    // Vertiefte rechteckige, texturierte Vorderschaft-Griff-Inlays auf beiden Flanken (Referenzfoto!)
    b.teil({0.0f, 0.016f, 0.218f}, {0.0488f, 0.0305f, 0.175f}, fuge, Mat4{}, InstanzArt::Normal);
    b.polymer({0.0f, 0.016f, 0.218f}, {0.0494f, 0.0275f, 0.171f}, inlayFarbe, Mat4{}, Form::Fase);
    for (int i = 0; i < 4; ++i) {
        const float gy = 0.007f + 0.0060f * static_cast<float>(i);
        b.teil({0.0f, gy, 0.218f}, {0.0498f, 0.0012f, 0.160f}, fuge, Mat4{}, InstanzArt::Normal);
    }

    // Markanter gebürsteter Edelstahl-Querstift vorn an der Nase + kleiner Gasblock-Ansatz stirnseitig (Referenzfoto!)
    b.zylinderX({0.0f, 0.016f, 0.340f}, 0.0128f, 0.0492f, DUNKEL);
    b.zylinderX({0.0f, 0.016f, 0.340f}, 0.0108f, 0.0504f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);
    b.keil({0.0f, 0.023f, naseVorn + 0.005f}, {0.012f, 0.011f, 0.011f}, aa12::EDELSTAHL, drehungY(PI),
           InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, 0.023f, naseVorn + 0.004f}, 0.0045f, 0.014f, aa12::EDELSTAHL_D, InstanzArt::WaffenBlank);
    // Dezente bündige Gehäusestifte (unauffällig wie bei den glatten Polymer-Halbschalen im Original)
    for (float pz : {-0.072f, 0.020f}) {
        b.zylinderX({0.0f, -0.022f, pz}, 0.0052f, 0.0486f, DUNKEL);
    }

    // Auswurffenster rechts mit großem blanken 12-Gauge-Stahlverschluss
    const float vHub = 0.042f * std::max(haltung.verschluss, haltung.spannhebel);
    modell.auswurf = {0.028f, 0.012f, 0.068f};
    b.teil({0.0244f, 0.012f, 0.068f}, {0.0022f, 0.024f, 0.086f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0252f, 0.012f, 0.088f - vHub}, {0.0028f, 0.019f, 0.038f}, VERSCHLUSS, Mat4{}, Form::Quader);

    // Ikonischer, nach vorn geschwungener gebürsteter Edelstahl-Spannhaken auf dem Oberrücken!
    const float ladeBasisZ = optik.empty() ? 0.145f : 0.178f;
    const float ladeHub = (optik.empty() ? 0.062f : 0.036f) * std::max(haltung.spannhebel, 0.65f * haltung.verschluss);
    const float ladeZ = ladeBasisZ - ladeHub;
    const float ladeSpitzeY = optik.empty() ? 0.0655f : 0.0575f;
    // Dunkler Führungsschlitz auf dem Oberrücken
    b.teil({0.0f, 0.0424f, optik.empty() ? 0.114f : 0.160f}, {0.0075f, 0.0020f, optik.empty() ? 0.095f : 0.064f},
           SCHWARZ, Mat4{}, InstanzArt::Normal);
    // Gleitfuß + geschwungene offene Dreiecks-Hakenform (Referenzfoto!)
    b.blank({0.0f, 0.0442f, ladeZ}, {0.014f, 0.0036f, 0.025f}, aa12::EDELSTAHL);
    b.strebe({0.0f, 0.0445f, ladeZ + 0.0055f}, {0.0f, ladeSpitzeY, ladeZ + 0.0105f}, 0.0068f, 0.0046f, aa12::EDELSTAHL,
             InstanzArt::WaffenBlank);
    b.strebe({0.0f, ladeSpitzeY - 0.0018f, ladeZ + 0.0085f}, {0.0f, 0.0445f, ladeZ - 0.0095f}, 0.0064f, 0.0042f,
             aa12::EDELSTAHL, InstanzArt::WaffenBlank);
    const Vec3 spannhebel{0.0f, ladeSpitzeY, ladeZ};

    // --- 2) Freiliegender gebürsteter 12-Gauge-Stahllauf & Mündung --------------
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.215f, laufDicke = 0.023f;
    if (lauf == "lauf_kurz") laufLaenge = 0.130f;
    else if (lauf == "lauf_carbon") {
        laufLaenge = 0.160f;
        laufDicke = 0.024f;
    } else if (lauf == "lauf_lang") laufLaenge = 0.310f;
    else if (lauf == "lauf_schwer") laufDicke = 0.0305f;
    const float laufEnde = aa12::LAUF_ANFANG + laufLaenge;
    // Laufbuchse bündig in der Stirnwand
    b.zylinderZ({0.0f, aa12::LAUF_Y, naseVorn}, laufDicke + 0.0055f, 0.010f, DUNKEL);
    // Runder freiliegender Lauf (Standard: blanker gebürsteter Edelstahl wie im Foto!)
    if (lauf == "lauf_carbon") {
        b.zylinderZ({0.0f, aa12::LAUF_Y, aa12::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge, 0x22252A);
        for (int i = 0; i < 3; ++i) {
            b.zylinderZ({0.0f, aa12::LAUF_Y, naseVorn + 0.032f + 0.034f * static_cast<float>(i)}, laufDicke + 0.0028f,
                        0.005f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);
        }
    } else {
        b.zylinderZ({0.0f, aa12::LAUF_Y, aa12::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge, aa12::EDELSTAHL_D,
                    InstanzArt::WaffenBlank);
        // Feine gedrehte Mündungsring-Kerbe kurz vor dem Laufende (wie im Referenzfoto!)
        b.zylinderZ({0.0f, aa12::LAUF_Y, laufEnde - 0.024f}, laufDicke + 0.0006f, 0.0020f, STAHL);
        if (lauf == "lauf_schwer") {
            for (int i = 0; i < 3; ++i) {
                b.zylinderZ({0.0f, aa12::LAUF_Y, naseVorn + 0.040f + 0.048f * static_cast<float>(i)}, 0.0365f, 0.010f,
                            aa12::EDELSTAHL, InstanzArt::WaffenBlank);
            }
        }
    }
    const std::string& muendung = t.form(Slot::Muendung);
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, aa12::LAUF_Y, laufEnde}, 1.08f));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        // Nackte AA-12: glatte, zylindrische 12-Gauge-Edelstahlmündung (kein M4-Feuerdämpfer!)
        b.zylinderZ({0.0f, aa12::LAUF_Y, laufEnde + 0.0008f}, laufDicke - 0.0055f, 0.003f, SCHWARZ, InstanzArt::Normal);
        modell.muendung = {0.0f, aa12::LAUF_Y, laufEnde + 0.004f};
    }

    // --- 3) Schaft (integrierter gerader AA-12-Vollkolben oder Anbauschaft) -----
    if (haltung.schaftSichtbar) {
        if (schaft.empty()) {
            // Nahtlos nach hinten abfallender unterer Schaftbauch (y = -0.020 -> -0.084 bis zum Heck!)
            b.keil({0.0f, -0.052f, -0.231f}, {0.0476f, 0.064f, 0.238f}, kunststoff, drehungX(PI),
                   InstanzArt::WaffenPolymer);
            // Weich abgerundete obere & untere Schaftkanten + dezente integrierte Gummi-Schaftkappe
            b.zylinderX({0.0f, 0.034f, -0.350f}, 0.015f, 0.0468f, GUMMI, InstanzArt::WaffenPolymer);
            b.zylinderX({0.0f, -0.076f, -0.350f}, 0.015f, 0.0468f, GUMMI, InstanzArt::WaffenPolymer);
            b.polymer({0.0f, -0.021f, -0.353f}, {0.0472f, 0.114f, 0.011f}, GUMMI);
            b.teil({0.0f, -0.021f, -0.347f}, {0.0484f, 0.120f, 0.0014f}, fuge, Mat4{}, InstanzArt::Normal); // Kappennaht
            for (int i = 0; i < 5; ++i) {
                b.polymer({0.0f, -0.065f + 0.022f * static_cast<float>(i), -0.3592f}, {0.040f, 0.0048f, 0.003f}, SCHWARZ,
                          Mat4{}, Form::Quader);
            }
            // Kleine charakteristische Riemenöse ganz hinten oben auf der Kolbenecke (Referenzfoto!)
            b.polymer({0.0f, 0.0458f, -0.336f}, {0.013f, 0.0095f, 0.015f}, kunststoff);
            b.keil({0.0f, 0.0458f, -0.324f}, {0.012f, 0.0085f, 0.012f}, kunststoff, drehungY(PI),
                   InstanzArt::WaffenPolymer);
            b.zylinderX({0.0f, 0.0465f, -0.335f}, 0.0046f, 0.014f, SCHWARZ, InstanzArt::Normal);
        } else {
            // Saubere Stahl-Adapterplatte hinten am Gehäuse für Taktik-Anbauschäfte
            b.stahl({0.0f, 0.010f, -0.126f}, {0.046f, 0.060f, 0.008f}, DUNKEL);
            b.setze(versetze(M4_SCHAFT, aa12::SCHAFT, 1.04f));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }

    // --- 4) Ergonomisch geschwungener AA-12-Pistolengriff & Edelstahl-Unterbau --
    {
        const std::string& griff = t.form(Slot::Griff);
        const Mat4 obenNeig = drehungX(0.32f);
        const Mat4 untenNeig = drehungX(0.42f);
        // Bündiger Griffhals unter dem System
        b.polymer({0.0f, -0.047f, -0.071f}, {0.036f, 0.022f, 0.046f}, kunststoff);
        // Geschwungener 2-Segment-Griff mit weicher Fingerkontur, gerundetem Rücken & ausgestelltem Fuß
        const float breiteExtra = griff == "griff_ergonomisch" ? 0.005f : 0.0f;
        b.polymer({0.0f, -0.074f, -0.077f}, {0.034f + breiteExtra, 0.056f, 0.040f}, kunststoff, obenNeig);
        b.polymer({0.0f, -0.068f, -0.056f}, {0.028f + breiteExtra, 0.014f, 0.011f}, kunststoff, obenNeig); // Fingerkontur
        b.polymer({0.0f, -0.111f, -0.093f}, {0.035f + breiteExtra, 0.052f, 0.043f}, kunststoff, untenNeig);
        b.teil({0.0f, -0.091f, -0.103f}, {0.031f + breiteExtra, 0.078f, 0.018f}, kunststoff, drehungX(0.37f),
               InstanzArt::WaffenPolymer, Form::Zylinder); // gerundeter Griff-Rücken
        b.polymer({0.0f, -0.134f, -0.101f}, {0.037f + breiteExtra, 0.013f, 0.050f},
                  griff == "griff_ergonomisch" ? GUMMI : kunststoff, drehungX(0.22f)); // gerundete Ferse

        // Vertiefte dunkle Griffschalen-Inlays beidseitig (folgen dem Griffbogen, tragen auch alle Skins!)
        b.polymer({0.0f, -0.076f, -0.078f}, {0.0358f + breiteExtra, 0.040f, 0.024f}, inlayFarbe, obenNeig);
        b.polymer({0.0f, -0.109f, -0.093f}, {0.0364f + breiteExtra, 0.037f, 0.025f}, inlayFarbe, untenNeig);

        if (griff == "griffband") {
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.062f - 0.024f * f, -0.072f - 0.0095f * f}, {0.039f, 0.011f, 0.046f}, 0x8F7F5E,
                          i == 0 ? obenNeig : untenNeig);
            }
            b.polymer({-0.0246f, -0.024f, -0.078f}, {0.004f, 0.016f, 0.036f}, 0x8F7F5E);
        } else if (griff == "griff_schnellziel") {
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.062f - 0.024f * f, -0.072f - 0.0095f * f}, {0.039f, 0.0095f, 0.046f}, 0xC83A28,
                          i == 0 ? obenNeig : untenNeig);
            }
            b.polymer({-0.0246f, -0.024f, -0.078f}, {0.004f, 0.015f, 0.036f}, 0xC83A28);
        }
    }

    // Ikonische gebürstete Edelstahl-Unterbaugruppe:
    // 1) Hintere Edelstahl-Magazinführungsschiene (läuft bündig an der Magazin-Rückseite entlang!)
    b.strebe({0.0f, -0.038f, 0.0295f}, {0.0f, -0.168f, 0.0360f}, 0.0155f, 0.0062f, aa12::EDELSTAHL,
             InstanzArt::WaffenBlank);
    for (float s : {-1.0f, 1.0f}) {
        b.strebe({s * 0.0085f, -0.040f, 0.0315f}, {s * 0.0085f, -0.166f, 0.0378f}, 0.0026f, 0.0075f, aa12::EDELSTAHL_D,
                 InstanzArt::WaffenBlank);
    }
    b.blank({0.0f, -0.167f, 0.0345f}, {0.018f, 0.0065f, 0.010f}, aa12::EDELSTAHL); // unterer Schienenanschlag

    // 2) Waagerechte Edelstahl-Abzugsbügelstange + abgerundete Magazinauslöser-Lasche darunter
    b.rohr({0.0f, -0.072f, -0.058f}, {0.0f, -0.072f, 0.031f}, 0.0062f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);
    b.blank({0.0f, -0.0805f, -0.002f}, {0.0082f, 0.015f, 0.0095f}, aa12::EDELSTAHL);
    b.zylinderX({0.0f, -0.0875f, -0.002f}, 0.0092f, 0.0082f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);

    // 3) Gebogener Edelstahl-Abzug (Match-Abzug rot eloxiert; Feuerwahlhebel links)
    const std::string& abzug = t.form(Slot::Abzug);
    const bool matchAbzug = abzug == "abzug_match";
    const InstanzArt abzugArt = matchAbzug ? InstanzArt::WaffenStahl : InstanzArt::WaffenBlank;
    const unsigned int abzugFarbe = matchAbzug ? 0xC43A2E : aa12::EDELSTAHL;
    b.teil({0.0f, -0.050f, -0.025f}, {0.0052f, 0.015f, 0.0055f}, abzugFarbe, drehungX(-0.12f), abzugArt, Form::Fase);
    b.teil({0.0f, -0.061f, -0.021f}, {0.0052f, 0.013f, 0.0050f}, abzugFarbe, drehungX(-0.52f), abzugArt, Form::Fase);
    if (matchAbzug) {
        b.zylinderX({-0.0244f, -0.024f, -0.024f}, 0.010f, 0.0036f, 0xC8372B);
        b.stahl({-0.0244f, -0.024f, -0.008f}, {0.0036f, 0.0055f, 0.016f}, 0xC8372B, Mat4{}, Form::Quader);
    }
    b.zylinderX({-0.0244f, -0.016f, -0.056f}, 0.009f, 0.0046f, STIFT, InstanzArt::WaffenBlank);
    if (abzug == "abzug_umbau") {
        b.stahl({-0.0248f, -0.016f, -0.066f}, {0.0042f, 0.0075f, 0.024f}, GELB, drehungX(-0.55f));
    } else {
        b.stahl({-0.0246f, -0.016f, -0.064f}, {0.0034f, 0.0055f, 0.018f}, DUNKEL, drehungX(-0.30f));
    }

    // 4) Charakteristischer schräger Edelstahl-Draht-Stützbügel (Griffferse -> Magazinschiene, wie im Foto!)
    b.rohr({0.0f, -0.137f, -0.114f}, {0.0f, -0.163f, 0.034f}, 0.0038f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);
    b.rohr({0.0f, -0.138f, -0.112f}, {0.0f, -0.164f, -0.052f}, 0.0033f, aa12::EDELSTAHL_D, InstanzArt::WaffenBlank);
    b.rohr({0.0f, -0.164f, -0.052f}, {0.0f, -0.165f, 0.034f}, 0.0033f, aa12::EDELSTAHL_D, InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, -0.137f, -0.112f}, 0.0062f, 0.010f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);
    b.zylinderY({0.0f, -0.144f, -0.068f}, 0.0045f, 0.005f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);

    // --- 5) Hohe gebürstete Edelstahl-Visiertürme oder Aufsatz-Optik auf Brücke -
    if (optik.empty()) {
        const float visierY = 0.0845f;
        // Vorderer hoher konischer Edelstahl-Kornturm ganz vorn auf der Nase (z = +0.340)
        b.blank({0.0f, 0.045f, 0.336f}, {0.025f, 0.007f, 0.030f}, aa12::EDELSTAHL);
        for (float s : {-1.0f, 1.0f}) {
            b.blank({s * 0.0102f, 0.069f, 0.346f}, {0.0032f, 0.048f, 0.0072f}, aa12::EDELSTAHL, Mat4{}, Form::Quader);
            b.strebe({s * 0.0102f, 0.091f, 0.344f}, {s * 0.0102f, 0.046f, 0.326f}, 0.0032f, 0.0068f, aa12::EDELSTAHL,
                     InstanzArt::WaffenBlank);
            b.keil({s * 0.0102f, 0.058f, 0.336f}, {0.0028f, 0.026f, 0.018f}, aa12::EDELSTAHL_D, Mat4{},
                   InstanzArt::WaffenBlank);
        }
        b.blank({0.0f, 0.055f, 0.341f}, {0.018f, 0.018f, 0.010f}, aa12::EDELSTAHL_D);
        b.blank({0.0f, 0.0745f, 0.342f}, {0.0030f, 0.019f, 0.0045f}, aa12::EDELSTAHL, Mat4{}, Form::Quader);
        b.teil({0.0f, visierY, 0.3392f}, {0.0028f, 0.0028f, 0.0020f}, 0xFF6B2B, Mat4{}, InstanzArt::Leuchtend);

        // Hinterer hoher dreieckiger Edelstahl-Diopterturm über dem Griff (z = -0.064, freies Sichtfenster im ADS!)
        b.blank({0.0f, 0.045f, -0.070f}, {0.026f, 0.007f, 0.046f}, aa12::EDELSTAHL);
        for (float s : {-1.0f, 1.0f}) {
            b.blank({s * 0.0105f, 0.072f, -0.054f}, {0.0036f, 0.054f, 0.0068f}, aa12::EDELSTAHL, Mat4{}, Form::Quader);
            b.strebe({s * 0.0105f, 0.097f, -0.058f}, {s * 0.0105f, 0.045f, -0.086f}, 0.0036f, 0.0062f, aa12::EDELSTAHL,
                     InstanzArt::WaffenBlank);
            // Seitliche Verstell-Trommel & dunkle Schraube (nur außen, blockiert niemals das Sichtfenster!)
            b.zylinderX({s * 0.0125f, 0.090f, -0.056f}, 0.0078f, 0.0042f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);
            b.zylinderX({s * 0.0148f, 0.090f, -0.056f}, 0.0042f, 0.0014f, SCHWARZ, InstanzArt::Normal);
            b.zylinderX({s * 0.0118f, 0.056f, -0.076f}, 0.0052f, 0.0032f, aa12::EDELSTAHL_D, InstanzArt::WaffenBlank);
        }
        // Oberer abgerundeter Visierbogen & unterer Quersteg (lassen 17 x 23 mm um visierY komplett offen!)
        b.blank({0.0f, 0.0985f, -0.056f}, {0.0246f, 0.0042f, 0.012f}, aa12::EDELSTAHL, Mat4{}, Form::Quader);
        b.zylinderX({0.0f, 0.0995f, -0.056f}, 0.0072f, 0.022f, aa12::EDELSTAHL, InstanzArt::WaffenBlank);
        b.blank({0.0f, 0.0710f, -0.056f}, {0.0215f, 0.0038f, 0.0085f}, aa12::EDELSTAHL, Mat4{}, Form::Quader);
        modell.visierHoehe = visierY;
    } else {
        // Flache schwarze Picatinny-Optikbrücke auf dem Oberrücken (hohe Eisenvisiere sauber entfernt!)
        b.stahl({0.0f, 0.0455f, 0.002f}, {0.024f, 0.007f, 0.215f}, DUNKEL);
        zeichneSchienenKerben(b, 0.0498f, -0.098f, 0.102f, 0.020f);
        b.blank({0.0f, 0.0438f, 0.340f}, {0.018f, 0.0035f, 0.022f}, aa12::EDELSTAHL_D); // flache Korn-Abdeckplatte
        b.setze(versetze(M4_OPTIK, aa12::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- 6) Kastenmagazin (5 / 8 / 12) oder ikonische 20-Schuss-AA-12-Trommel ---
    const float tief = haltung.magazinTief;
    const Vec3 versatz{0.0f, -0.22f * tief, 0.011f * tief};
    const std::string& mag = t.form(Slot::Magazin);
    if (!haltung.magazinWeg) {
        if (mag == "trommel") {
            // Ikonische große 20-Schuss-AA-12-Trommel mit Zuführturm, gerippter Stirn & Edelstahl-Spannknopf!
            const Vec3 tm = Vec3{0.0f, -0.128f, 0.074f} + versatz;
            b.stahl(Vec3{0.0f, -0.052f, 0.069f} + versatz, {0.035f, 0.054f, 0.070f}, aa12::MAG_GRAU);
            b.zylinderZ(tm, 0.168f, 0.074f, aa12::MAG_GRAU);
            b.zylinderZ(tm + Vec3{0.0f, 0.0f, 0.034f}, 0.172f, 0.008f, DUNKEL); // vorderer Schutzring
            b.zylinderZ(tm + Vec3{0.0f, 0.0f, -0.034f}, 0.172f, 0.008f, DUNKEL); // hinterer Schutzring
            b.zylinderZ(tm, 0.140f, 0.078f, 0x24272D);                           // vertiefte Stirnfläche
            for (int i = 0; i < 3; ++i) {
                const Mat4 rot = drehungZ(static_cast<float>(i) * (PI / 3.0f));
                b.stahl(tm, {0.136f, 0.010f, 0.080f}, aa12::MAG_GRAU, rot, Form::Quader); // 6 radiale Rippen
            }
            b.zylinderZ(tm, 0.044f, 0.085f, aa12::EDELSTAHL, InstanzArt::WaffenBlank); // zentraler Spannknopf
            b.zylinderZ(tm, 0.016f, 0.088f, DUNKEL);
            if (t.hat(Slot::Munition)) {
                b.zylinderZ(tm, 0.076f, 0.082f, t.farbeVon(Slot::Munition, 0xC8A23C));
            }
        } else {
            // Leicht nach vorn geneigtes anthrazitfarbenes AA-12-Stahl-Kastenmagazin (wie im Referenzfoto!)
            const bool lang = mag == "magazin_erweitert";
            const bool kurz = mag == "magazin_kompakt";
            const float h = lang ? 0.214f : (kurz ? 0.108f : 0.156f);
            const float neigW = -0.050f;
            const Mat4 magNeig = drehungX(neigW);
            const Vec3 ab{0.0f, -std::cos(neigW), -std::sin(neigW)};
            const Vec3 oben{0.0f, -0.026f, 0.068f};
            const Vec3 mitte = oben + ab * (0.5f * h);
            const Vec3 unten = oben + ab * h;

            b.stahl(mitte + versatz, {0.035f, h, 0.072f}, aa12::MAG_GRAU, magNeig);
            // Dezente vertikale Mittel-Sicke & oberer Verstärkungskragen
            b.stahl(mitte + versatz, {0.0366f, h - 0.024f, 0.016f}, 0x25282E, magNeig, Form::Quader);
            if (lang) {
                for (float f : {0.38f, 0.66f}) {
                    b.stahl(oben + ab * (h * f) + versatz, {0.0372f, 0.008f, 0.068f}, DUNKEL, magNeig, Form::Quader);
                }
            }
            // Bündige Stahl-Bodenplatte
            b.stahl(unten + versatz, {0.0385f, 0.010f, 0.077f}, DUNKEL, magNeig);
            if (t.hat(Slot::Munition)) {
                b.polymer(unten + ab * 0.008f + versatz, {0.032f, 0.007f, 0.062f},
                          t.farbeVon(Slot::Munition, 0xC8A23C), magNeig);
            }
        }
    }
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, aa12::MARKE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }

    // --- 7) Unterlauf (mit kompakter Unterschiene), Seitenschiene, Anhänger -----
    if (t.hat(Slot::Unterlauf)) {
        b.stahl({0.0f, -0.0315f, 0.235f}, {0.022f, 0.007f, 0.140f}, DUNKEL);
    }
    b.setze(versetze(M4_UNTERLAUF, aa12::UNTERLAUF));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), 0.0f, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.026f, 0.235f};

    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    if (!seite.empty()) {
        b.zuruecksetzen();
        b.stahl({-0.0265f, 0.015f, 0.265f}, {0.0065f, 0.013f, 0.068f}, DUNKEL);
    }
    b.setze(versetze(M4_SEITE, aa12::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, aa12::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    if (haltung.haende) {
        Vec3 hand = linkeHand + Vec3{0.0f, -0.14f * tief, -0.13f * tief};
        if (haltung.handSpannen > 0.0f) hand = mische(hand, spannhebel + Vec3{-0.014f, 0.008f, -0.015f}, haltung.handSpannen);
        zeichneHaendeLangwaffe(b, aa12::GRIFF + Vec3{0.004f, 0.006f, 0.006f}, hand);
    }
}

Vec3 slotAnkerAa12(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.095f, -0.005f};
    case Slot::Muendung: return {0.0f, aa12::LAUF_Y, 0.575f};
    case Slot::Lauf: return {0.0f, 0.025f, 0.445f};
    case Slot::Unterlauf: return {0.0f, -0.068f, 0.235f};
    case Slot::Magazin: return {0.0f, -0.120f, 0.070f};
    case Slot::Munition: return {-0.032f, 0.012f, 0.068f};
    case Slot::Schaft: return {0.0f, -0.006f, -0.255f};
    case Slot::Griff: return {0.0f, -0.105f, -0.088f};
    case Slot::Seitenschiene: return {-0.038f, 0.015f, 0.265f};
    case Slot::Abzug: return {0.0f, -0.060f, -0.022f};
    case Slot::Kosmetik: return {0.0f, 0.016f, 0.215f};
    case Slot::Anhaenger: return aa12::ANHAENGER + Vec3{-0.004f, 0.038f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
