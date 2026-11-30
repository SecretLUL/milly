#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 8. DMR (SKS, modernisierte taktische Variante): mattes schiefergrau-olives
//    Polymer-Chassis mit längsgeripptem Vorderschaft, oberer & unterer
//    Picatinny-Schiene, offen sichtbarem blankem Stahlverschluss in der Mitte,
//    hinterer Zielfernrohr-Schiene, bündig sitzendem gebogenem Polymermagazin,
//    geripptem Pistolengriff und konturiertem mattschwarzem Festschaft
// ---------------------------------------------------------------------------

namespace dmr {
const float LAUF_Y = 0.014f, LAUF_ANFANG = 0.330f;
const Vec3 OPTIK{0.0f, 0.0475f, -0.046f};
const Vec3 UNTERLAUF{0.0f, -0.039f, 0.228f};
const Vec3 SEITE{-0.036f, -0.004f, 0.258f};
const Vec3 SCHAFT{0.0f, -0.028f, -0.138f};
const Vec3 GRIFF{0.0f, -0.078f, -0.088f};
const Vec3 ABZUG{0.0f, -0.047f, -0.022f};
const Vec3 MAGAZIN{0.0f, -0.036f, 0.080f};
const Vec3 MARKE{-0.0235f, -0.008f, 0.068f};
const Vec3 ANHAENGER{-0.023f, -0.030f, -0.106f};
constexpr unsigned int SKS_CHASSIS = 0x545953;    // mattes Schiefergrau-Oliv (taktisches SKS-Chassis)
constexpr unsigned int SKS_SCHAFT = 0x1B1D20;     // mattschwarzer konturierter Festschaft
constexpr unsigned int SKS_VERSCHLUSS = 0xACB2BA; // blanker gebürsteter Stahlverschluss
constexpr unsigned int SKS_MAG = 0x1D1F23;        // mattschwarzes Polymermagazin
} // namespace dmr

void baueDmr(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = dmr::SKS_CHASSIS, gehaeuse = STAHL;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    if (getarnt) {
        kunststoff = t.farbeVon(Slot::Kosmetik, dmr::SKS_CHASSIS);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const bool kaliber = !t.form(Slot::UmbauKit).empty();

    // --- Durchgehendes taktisches SKS-Polymer-Chassis (Schiefergrau-Oliv) -------
    // Hauptkörper unter Systemhülse, Abzug und Magazinschacht (Unterkante y = -0.035)
    b.polymer({0.0f, -0.015f, -0.002f}, {0.043f, 0.040f, 0.236f}, kunststoff);
    // Seitliche Wangen-Stufe unter der hinteren Schiene (lässt die Verschluss-Mitte offen!)
    b.polymer({0.0f, 0.004f, -0.045f}, {0.0415f, 0.012f, 0.120f}, kunststoff);
    // Sanfte Schräge hinten hinter dem System zum Schaft-Adapterblock + Konturfeld über dem Griff
    b.keil({0.0f, -0.002f, -0.116f}, {0.040f, 0.014f, 0.022f}, kunststoff, Mat4{}, InstanzArt::WaffenPolymer);
    for (float seite : {-1.0f, 1.0f}) {
        b.polymer({seite * 0.0218f, -0.014f, -0.088f}, {0.0012f, 0.014f, 0.036f}, b.ton(kunststoff, 0.84f), Mat4{},
                  Form::Quader);
    }
    // Hinterer Schaft-Adapterblock mit den zwei markanten Querstiften
    b.polymer({0.0f, -0.020f, -0.132f}, {0.039f, 0.028f, 0.028f}, kunststoff);
    for (float pz : {-0.126f, -0.138f}) {
        b.zylinderX({0.0f, -0.018f, pz}, 0.0056f, 0.0405f, DUNKEL);
        b.zylinderX({0.0f, -0.018f, pz}, 0.0028f, 0.0415f, STIFT, InstanzArt::WaffenBlank);
    }

    // Schlanker, leicht bauchiger Vorderschaft mit Längsrippen und sauber hochgezogener Nase
    b.polymer({0.0f, -0.013f, 0.210f}, {0.042f, 0.048f, 0.196f}, kunststoff);
    b.keil({0.0f, -0.014f, 0.322f}, {0.039f, 0.044f, 0.036f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
    b.polymer({0.0f, 0.002f, 0.326f}, {0.036f, 0.018f, 0.022f}, kunststoff); // abgerundete Nasenkappe
    // Fünf parallele horizontale Griffrippen entlang beider Seiten des Vorderschafts
    for (float seite : {-1.0f, 1.0f}) {
        for (int i = 0; i < 5; ++i) {
            const float ry = -0.021f + 0.0060f * static_cast<float>(i);
            b.polymer({seite * 0.0216f, ry, 0.236f}, {0.0018f, 0.0030f, 0.124f}, b.ton(kunststoff, 0.76f), Mat4{},
                      Form::Quader);
        }
    }
    // Mattschwarze Picatinny-Unterschiene bündig unter dem Vorderschaft
    b.stahl({0.0f, -0.0395f, 0.242f}, {0.020f, 0.006f, 0.144f}, DUNKEL);
    for (float z = 0.176f; z <= 0.308f; z += 0.013f) {
        b.stahl({0.0f, -0.0432f, z}, {0.019f, 0.0024f, 0.0065f}, 0x282C32, Mat4{}, Form::Quader);
    }

    // Oberer Gasrohr-Handschutz in Chassis-Farbe mit seitlichen Lüftungsschlitzen + vordere Oberschiene
    b.polymer({0.0f, 0.024f, 0.258f}, {0.033f, 0.022f, 0.142f}, kunststoff);
    b.stahl({0.0f, 0.012f, 0.258f}, {0.0345f, 0.0032f, 0.140f}, DUNKEL, Mat4{}, Form::Quader); // Trennfuge
    for (float seite : {-1.0f, 1.0f}) {
        for (float vz : {0.212f, 0.256f, 0.300f}) {
            b.teil({seite * 0.0168f, 0.024f, vz}, {0.0016f, 0.0046f, 0.024f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        }
    }
    b.stahl({0.0f, 0.0375f, 0.258f}, {0.020f, 0.0055f, 0.132f}, DUNKEL);
    for (float z = 0.198f; z <= 0.318f; z += 0.013f) {
        b.stahl({0.0f, 0.0410f, z}, {0.019f, 0.0024f, 0.0065f}, 0x282C32, Mat4{}, Form::Quader);
    }

    // --- Stahl-Systemhülse, offen sichtbarer blanker Verschluss & hintere Schiene ---
    b.stahl({0.0f, 0.013f, 0.036f}, {0.035f, 0.022f, 0.286f}, gehaeuse);
    // Offene Verschlusskammer in der Mitte (zwischen Visierblock vorn und Zielfernrohr-Schiene hinten)
    b.teil({0.0f, 0.020f, 0.074f}, {0.031f, 0.018f, 0.128f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    for (float seite : {-1.0f, 1.0f}) {
        b.stahl({seite * 0.0172f, 0.011f, 0.074f}, {0.0028f, 0.0075f, 0.132f}, DUNKEL, Mat4{}, Form::Quader);
    }
    // Markanter offen liegender blanker SKS-Stahlverschluss (links, rechts & aus Ego-Sicht klar erkennbar!)
    const float vHub = 0.048f * std::max(haltung.verschluss, haltung.spannhebel);
    b.zylinderZ({0.0f, 0.0255f, 0.078f - vHub}, 0.026f, 0.118f, dmr::SKS_VERSCHLUSS, InstanzArt::WaffenBlank);
    b.blank({0.0f, 0.024f, 0.078f - vHub}, {0.033f, 0.013f, 0.114f}, dmr::SKS_VERSCHLUSS);
    b.stahl({-0.0168f, 0.022f, 0.072f - vHub}, {0.0012f, 0.0034f, 0.078f}, STAHL, Mat4{}, Form::Quader); // Ausfräsung
    const Vec3 spannhebel{0.025f, 0.024f, 0.095f - vHub};
    b.zylinderX(spannhebel, 0.0075f, 0.020f, dmr::SKS_VERSCHLUSS, InstanzArt::WaffenBlank);
    b.zylinderX(spannhebel + Vec3{0.010f, 0.0f, 0.0f}, 0.0105f, 0.007f, STAHL);
    modell.auswurf = {0.019f, 0.028f, 0.068f};

    // Klassischer SKS-Visiersockel vor dem Verschluss
    b.stahl({0.0f, 0.028f, 0.162f}, {0.030f, 0.022f, 0.050f}, DUNKEL);
    b.stahl({0.0f, 0.041f, 0.160f}, {0.018f, 0.005f, 0.042f}, STAHL);
    b.stahl({0.0f, 0.0445f, 0.150f}, {0.022f, 0.005f, 0.010f}, DUNKEL);

    // Hinterer Gehäusedeckel & erhabene hintere Picatinny-Optikschiene (Vorlage!)
    b.zylinderZ({0.0f, 0.026f, -0.046f}, 0.032f, 0.112f, DUNKEL);
    b.stahl({0.0f, 0.020f, -0.046f}, {0.034f, 0.018f, 0.114f}, DUNKEL);
    b.stahl({0.0f, 0.032f, -0.044f}, {0.0355f, 0.005f, 0.062f}, STAHL, Mat4{}, Form::Quader);
    b.zylinderX({0.0f, 0.014f, -0.095f}, 0.006f, 0.038f, STIFT, InstanzArt::WaffenBlank); // Deckel-Riegelstift
    b.stahl({0.0f, 0.0435f, -0.046f}, {0.022f, 0.007f, 0.124f}, DUNKEL);
    for (float z = -0.102f; z <= 0.012f; z += 0.013f) {
        b.stahl({0.0f, 0.0478f, z}, {0.020f, 0.0024f, 0.0065f}, 0x282C32, Mat4{}, Form::Quader);
    }

    const std::string& optik = t.form(Slot::Optik);
    // Bei Zielfernrohren trägt ein schlanker Ausleger den vorderen Montagering sauber über dem offenen Verschluss.
    const bool zfOptik = optik == "zielfernrohr_kurz" || optik == "zielfernrohr_mittel" ||
                         optik == "zielfernrohr_lang" || optik == "zielfernrohr_quickscope";
    if (zfOptik) {
        b.stahl({0.0f, 0.0435f, 0.044f}, {0.020f, 0.006f, 0.068f}, DUNKEL);
        for (float z = 0.020f; z <= 0.074f; z += 0.013f) {
            b.stahl({0.0f, 0.0474f, z}, {0.018f, 0.0022f, 0.0065f}, 0x282C32, Mat4{}, Form::Quader);
        }
    }

    if (kaliber) {
        // 7,62x54-Präzisionsumbau: bronzefarbene Systemflanken & verstärkter Laufansatz (Verschluss bleibt frei sichtbar!)
        b.stahl({0.0f, 0.012f, -0.040f}, {0.0375f, 0.012f, 0.120f}, BRONZE);
        b.zylinderZ({0.0f, dmr::LAUF_Y, dmr::LAUF_ANFANG + 0.020f}, 0.026f, 0.038f, BRONZE);
    }

    // --- Schlanker SKS-Lauf, paralleles Gasrohr, Gasblock & Kornschutz-Haube ----
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.295f, laufDicke = 0.0165f;
    if (lauf == "lauf_kurz") laufLaenge = 0.185f;
    else if (lauf == "lauf_carbon") laufLaenge = 0.220f;
    else if (lauf == "lauf_lang") laufLaenge = 0.395f;
    else if (lauf == "lauf_schwer") laufDicke = 0.024f;
    if (kaliber) laufDicke *= 1.18f;
    const float laufEnde = dmr::LAUF_ANFANG + laufLaenge;
    const float laufStart = dmr::LAUF_ANFANG - 0.018f;
    b.zylinderZ({0.0f, dmr::LAUF_Y, 0.5f * (laufStart + laufEnde)}, laufDicke, laufEnde - laufStart, DUNKEL);

    // Freiliegendes paralleles Gasrohr über dem Lauf mit sauberem Spalt + schräger Gasblock
    const float gasEnde = std::min(dmr::LAUF_ANFANG + 0.125f, laufEnde - 0.058f);
    if (gasEnde > dmr::LAUF_ANFANG + 0.025f) {
        const float gasStart = dmr::LAUF_ANFANG - 0.010f;
        b.zylinderZ({0.0f, dmr::LAUF_Y + 0.0195f, 0.5f * (gasStart + gasEnde)}, 0.0105f, gasEnde - gasStart, DUNKEL);
        b.zylinderZ({0.0f, dmr::LAUF_Y + 0.0195f, dmr::LAUF_ANFANG + 0.003f}, 0.014f, 0.012f, STAHL); // Austrittskragen
        b.zylinderZ({0.0f, dmr::LAUF_Y + 0.0195f, gasEnde - 0.002f}, 0.0135f, 0.012f, STAHL);
        b.zylinderZ({0.0f, dmr::LAUF_Y, gasEnde + 0.005f}, laufDicke + 0.006f, 0.024f, kaliber ? BRONZE : DUNKEL);
        b.strebe({0.0f, dmr::LAUF_Y + 0.019f, gasEnde - 0.002f}, {0.0f, dmr::LAUF_Y, gasEnde + 0.012f}, 0.014f, 0.015f,
                 kaliber ? BRONZE : DUNKEL);
    }
    const float kornZ = laufEnde - 0.028f;
    if (lauf == "lauf_schwer") {
        for (int i = 0; i < 3; ++i) {
            const float rz = gasEnde + 0.032f + 0.034f * static_cast<float>(i);
            if (rz < kornZ - 0.028f) b.zylinderZ({0.0f, dmr::LAUF_Y, rz}, 0.029f, 0.008f, STAHL);
        }
    }

    // Klassischer offener SKS-Kornträger mit Schutzhaube + unterer Bajonett-/Riemenhalter
    const bool flacheOptik = optik == "rotpunkt" || optik == "holo" || optik == "optik_mikro";
    const float yKorn = flacheOptik ? 0.0465f : 0.0555f;
    b.zylinderZ({0.0f, dmr::LAUF_Y, kornZ}, laufDicke + 0.0065f, 0.022f, DUNKEL); // Laufklemme
    const float sockelUnten = dmr::LAUF_Y + 0.007f, sockelOben = yKorn - 0.0065f;
    b.stahl({0.0f, 0.5f * (sockelUnten + sockelOben), kornZ}, {0.0105f, sockelOben - sockelUnten, 0.015f}, DUNKEL);
    // Offene Kornschutz-Haube (freie Sicht beim Zielen über Kimme und Korn!)
    for (float seite : {-1.0f, 1.0f}) {
        b.stahl({seite * 0.0075f, yKorn, kornZ}, {0.0024f, 0.014f, 0.015f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({seite * 0.0052f, yKorn + 0.0065f, kornZ}, {0.0024f, 0.0055f, 0.015f}, DUNKEL,
                drehungZ(seite * 0.25f * PI), Form::Quader);
    }
    b.stahl({0.0f, yKorn + 0.0082f, kornZ}, {0.0095f, 0.0024f, 0.015f}, DUNKEL, Mat4{}, Form::Quader);
    b.stahl({0.0f, yKorn - 0.0030f, kornZ}, {0.0024f, 0.0085f, 0.0036f}, DUNKEL, Mat4{}, Form::Quader); // Kornstift
    // Unterer Putzstock-/Bajonetthalter + kompakte Riemenöse unter dem Lauf (wie auf dem Vorbild)
    b.stahl({0.0f, dmr::LAUF_Y - 0.011f, kornZ}, {0.007f, 0.009f, 0.012f}, DUNKEL);
    b.stahl({0.0f, dmr::LAUF_Y - 0.013f, kornZ - 0.030f}, {0.0085f, 0.016f, 0.014f}, DUNKEL);
    b.stahl({0.0f, dmr::LAUF_Y - 0.022f, kornZ - 0.030f}, {0.010f, 0.003f, 0.011f}, STAHL);
    b.zylinderX({0.0f, dmr::LAUF_Y - 0.018f, kornZ - 0.030f}, 0.005f, 0.012f, STIFT, InstanzArt::WaffenBlank);

    // --- Mündung (nackt: sauberer schlanker SKS-Laufabschluss) ------------------
    const std::string& muendung = t.form(Slot::Muendung);
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, dmr::LAUF_Y, laufEnde}));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        b.zylinderZ({0.0f, dmr::LAUF_Y, laufEnde + 0.004f}, laufDicke + 0.0018f, 0.009f, STAHL);
        b.zylinderZ({0.0f, dmr::LAUF_Y, laufEnde + 0.009f}, 0.010f, 0.003f, SCHWARZ, InstanzArt::Normal);
        modell.muendung = {0.0f, dmr::LAUF_Y, laufEnde + 0.010f};
    }

    // --- Schaft: konturierter mattschwarzer Festschaft (Vorlage!) oder Aufsatz --
    if (haltung.schaftSichtbar) {
        const std::string& schaft = t.form(Slot::Schaft);
        if (schaft.empty()) {
            const unsigned int schaftFarbe = getarnt ? kunststoff : dmr::SKS_SCHAFT;
            // Schlanker Kolbenhals direkt bündig am Adapterblock (z = -0.140..-0.228)
            b.polymer({0.0f, -0.021f, -0.184f}, {0.036f, 0.030f, 0.088f}, schaftFarbe);
            // Leichte Wangenauflage-Stufe nach hinten hoch + gerundeter Schaftrücken (z = -0.220..-0.366)
            b.keil({0.0f, -0.0035f, -0.232f}, {0.034f, 0.009f, 0.024f}, schaftFarbe, drehungY(PI),
                   InstanzArt::WaffenPolymer);
            b.polymer({0.0f, -0.019f, -0.303f}, {0.037f, 0.040f, 0.126f}, schaftFarbe);
            b.zylinderZ({0.0f, -0.009f, -0.302f}, 0.022f, 0.122f, schaftFarbe, InstanzArt::WaffenPolymer);
            // Durchgehend nach hinten abfallende Unterkante vom Adapter bis zur Schaftkappe
            b.keil({0.0f, -0.062f, -0.254f}, {0.0345f, 0.064f, 0.224f}, schaftFarbe, drehungX(PI),
                   InstanzArt::WaffenPolymer);
            // Konturierte Gummi-Schaftkappe bündig am Heck
            b.polymer({0.0f, -0.0465f, -0.370f}, {0.039f, 0.096f, 0.014f}, GUMMI);
            for (int i = 0; i < 5; ++i) {
                b.polymer({0.0f, -0.082f + 0.018f * static_cast<float>(i), -0.3775f}, {0.032f, 0.0045f, 0.003f}, SCHWARZ,
                          Mat4{}, Form::Quader);
            }
        } else {
            b.setze(versetze(M4_SCHAFT, dmr::SCHAFT));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }

    // --- Gerippter Pistolengriff in Chassis-Farbe + sauberer Abzugsbügel --------
    {
        const std::string& griff = t.form(Slot::Griff);
        const Mat4 neig = drehungX(0.24f);
        // Bündiger Griffansatz direkt im Chassis (kein Spalt!)
        b.polymer({0.0f, -0.040f, -0.084f}, {0.032f, 0.020f, 0.044f}, kunststoff);
        if (griff == "griff_ergonomisch") {
            b.polymer({0.0f, -0.082f, -0.090f}, {0.037f, 0.094f, 0.048f}, kunststoff, neig);
            b.polymer({0.0f, -0.082f, -0.090f}, {0.0395f, 0.066f, 0.032f}, b.ton(kunststoff, 0.80f), neig);
            b.polymer({0.0f, -0.042f, -0.106f}, {0.036f, 0.014f, 0.026f}, kunststoff);
            b.polymer({0.0f, -0.127f, -0.101f}, {0.040f, 0.010f, 0.052f}, GUMMI, neig);
        } else {
            b.polymer({0.0f, -0.082f, -0.090f}, {0.033f, 0.090f, 0.042f}, kunststoff, neig);
            for (int i = 0; i < 7; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.054f - 0.0102f * f, -0.083f - 0.0025f * f}, {0.0352f, 0.0040f, 0.038f},
                          b.ton(kunststoff, 0.78f), neig, Form::Quader);
            }
            // Leicht ausgestellte Lippe am Griffboden (wie auf dem Vorbild)
            b.polymer({0.0f, -0.125f, -0.100f}, {0.035f, 0.010f, 0.048f}, kunststoff, neig);
            b.polymer({0.0f, -0.128f, -0.097f}, {0.033f, 0.007f, 0.052f}, b.ton(kunststoff, 0.84f), neig);
            if (griff == "griffband") {
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    b.polymer({0.0f, -0.058f - 0.023f * f, -0.084f - 0.0056f * f}, {0.0385f, 0.012f, 0.046f}, 0x8F7F5E,
                              neig);
                }
                b.polymer({-0.0222f, -0.018f, -0.084f}, {0.004f, 0.016f, 0.034f}, 0x8F7F5E);
            } else if (griff == "griff_schnellziel") {
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    b.polymer({0.0f, -0.058f - 0.023f * f, -0.084f - 0.0056f * f}, {0.0385f, 0.009f, 0.046f}, 0xC83A28,
                              neig);
                }
                b.polymer({-0.0222f, -0.018f, -0.084f}, {0.004f, 0.016f, 0.034f}, 0xC83A28);
            }
        }
    }
    // Hinterer Bügelsteg (schließt den dunklen Abzugsbügel aus zeichneAbzug sauber an das Chassis)
    b.stahl({0.0f, -0.049f, -0.049f}, {0.0114f, 0.028f, 0.006f}, DUNKEL, drehungX(-0.14f));
    b.setze(versetze(M4_ABZUG, dmr::ABZUG));
    zeichneAbzug(b, t.form(Slot::Abzug));
    b.zuruecksetzen();

    // --- Optik oder klassisches offenes SKS-Visier (Schiebekimme + Korn) --------
    if (optik.empty()) {
        b.stahl({-0.0075f, 0.0505f, 0.142f}, {0.0046f, 0.011f, 0.010f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0075f, 0.0505f, 0.142f}, {0.0046f, 0.011f, 0.010f}, DUNKEL, Mat4{}, Form::Quader);
        // Weißer Kornpunkt 0,6 mm vor dem Kornstift (zum Auge hin), damit kein Z-Fighting entsteht.
        b.teil({0.0f, yKorn + 0.0005f, kornZ - 0.0015f}, {0.0024f, 0.0024f, 0.0024f}, 0xE8ECEF, Mat4{},
               InstanzArt::Leuchtend);
        modell.visierHoehe = yKorn + 0.0005f;
    } else {
        b.setze(versetze(M4_OPTIK, dmr::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- Bündiger Magazinschacht, Haltehebel & gebogenes Polymermagazin ---------
    // Dunkler Schachtkragen + markanter SKS-Magazinhaltehebel direkt hinter dem Magazin
    b.stahl({0.0f, dmr::MAGAZIN.y - 0.0005f, dmr::MAGAZIN.z}, {0.035f, 0.006f, 0.064f}, DUNKEL);
    b.stahl({0.0f, -0.037f, 0.045f}, {0.014f, 0.006f, 0.014f}, DUNKEL);
    b.stahl({0.0f, -0.042f, 0.039f}, {0.0095f, 0.016f, 0.0065f}, DUNKEL, drehungX(-0.12f));

    const float tief = haltung.magazinTief;
    const Vec3 versatz{0.0f, -0.22f * tief, 0.04f * tief};
    const std::string& mag = t.form(Slot::Magazin);
    Vec3 bodenOrt{0.0f, -0.150f, 0.125f};
    float bodenWinkel = -0.46f;
    if (!haltung.magazinWeg) {
        // Zeichnet ein nahtlos gebogenes Polymermagazin, das tief im Chassis (y = -0.018) sitzt – null Luftspalt!
        auto zeichneKurvenMag = [&](float x, float startY, float startZ, float breite, unsigned int farbe,
                                    std::initializer_list<std::pair<float, float>> segmente, bool bodenPlatte,
                                    Vec3& endeOut, float& winkelOut) {
            Vec3 oben{x, startY, startZ};
            float letzterW = -0.18f;
            int idx = 0;
            for (const auto& [len, w] : segmente) {
                const Vec3 ab{0.0f, -std::cos(w), -std::sin(w)};
                const Vec3 mitte = oben + ab * (0.5f * len);
                const Mat4 rot = drehungX(w);
                b.polymer(mitte + versatz, {breite, len, 0.056f}, farbe, rot);
                // Feine Waffel-/Querrippen auf den sichtbaren Bereichen unterhalb des Chassis
                const unsigned int rippe = (farbe == dmr::SKS_MAG) ? 0x262930 : dunkler(farbe, 0.85f);
                if (idx == 0 && startY >= -0.030f) {
                    b.polymer(oben + ab * (len * 0.72f) + versatz, {breite + 0.0018f, 0.0036f, 0.050f}, rippe, rot,
                              Form::Quader);
                } else {
                    for (float tRip : {0.28f, 0.68f}) {
                        b.polymer(oben + ab * (len * tRip) + versatz, {breite + 0.0018f, 0.0036f, 0.050f}, rippe, rot,
                                  Form::Quader);
                    }
                    b.polymer(mitte + versatz, {breite + 0.0014f, len * 0.84f, 0.006f}, rippe, rot, Form::Quader);
                }
                const Vec3 unten = oben + ab * len;
                oben = unten - ab * 0.010f; // 10 mm Überlappung gegen Knickspalten
                endeOut = unten;
                letzterW = w;
                ++idx;
            }
            winkelOut = letzterW;
            if (bodenPlatte) {
                const Vec3 ab{0.0f, -std::cos(letzterW), -std::sin(letzterW)};
                b.polymer(endeOut + ab * 0.002f + versatz, {breite + 0.004f, 0.0085f, 0.061f}, 0x24272D,
                          drehungX(letzterW));
            }
        };

        if (mag == "trommel") {
            // Zuführschacht sitzt tief im Chassis (y = -0.018)
            b.stahl(Vec3{0.0f, -0.046f, dmr::MAGAZIN.z} + versatz, {0.028f, 0.060f, 0.054f}, DUNKEL);
            b.zylinderX(Vec3{0.0f, -0.126f, dmr::MAGAZIN.z + 0.004f} + versatz, 0.118f, 0.054f, STAHL);
            b.zylinderX(Vec3{0.0f, -0.126f, dmr::MAGAZIN.z + 0.004f} + versatz, 0.094f, 0.058f, DUNKEL);
            b.zylinderX(Vec3{0.0f, -0.126f, dmr::MAGAZIN.z + 0.004f} + versatz, 0.042f, 0.064f, STAHL);
            b.zylinderX(Vec3{0.0f, -0.126f, dmr::MAGAZIN.z + 0.004f} + versatz, 0.018f, 0.068f, STIFT,
                        InstanzArt::WaffenBlank);
            bodenOrt = {0.0f, -0.186f, dmr::MAGAZIN.z + 0.004f};
            bodenWinkel = 0.0f;
        } else if (mag == "doppelmagazin") {
            // Hauptmagazin tief und bündig im Chassis, gekoppeltes Ersatzmagazin sauber daneben mit Klemme
            zeichneKurvenMag(-0.006f, -0.018f, dmr::MAGAZIN.z - 0.001f, 0.024f, dmr::SKS_MAG,
                             {{0.056f, -0.18f}, {0.052f, -0.34f}, {0.048f, -0.48f}}, true, bodenOrt, bodenWinkel);
            Vec3 ersatzEnde{};
            float ersatzW = -0.48f;
            zeichneKurvenMag(0.023f, -0.042f, dmr::MAGAZIN.z + 0.003f, 0.024f, STAHL,
                             {{0.054f, -0.18f}, {0.052f, -0.34f}, {0.048f, -0.48f}}, true, ersatzEnde, ersatzW);
            b.polymer(Vec3{0.0085f, -0.096f, 0.097f} + versatz, {0.058f, 0.022f, 0.062f}, 0x454A42, drehungX(-0.34f));
            b.zylinderX(Vec3{-0.021f, -0.096f, 0.097f} + versatz, 0.007f, 0.004f, STIFT, InstanzArt::WaffenBlank);
        } else if (mag == "magazin_erweitert") {
            // Langes gebogenes 30-Schuss-Magazin (4 Segmente, bündig im Chassis!)
            zeichneKurvenMag(0.0f, -0.018f, dmr::MAGAZIN.z - 0.001f, 0.026f, dmr::SKS_MAG,
                             {{0.058f, -0.18f}, {0.056f, -0.32f}, {0.056f, -0.46f}, {0.052f, -0.58f}}, true, bodenOrt,
                             bodenWinkel);
        } else if (kaliber || mag == "magazin_kompakt") {
            // Kompaktes 10-/12-Schuss-Kurzmagazin (2 Segmente, bündig im Chassis!)
            zeichneKurvenMag(0.0f, -0.018f, dmr::MAGAZIN.z - 0.001f, 0.026f, dmr::SKS_MAG,
                             {{0.050f, -0.16f}, {0.044f, -0.28f}}, true, bodenOrt, bodenWinkel);
        } else {
            // Standard-20-Schuss-SKS-Kurvenmagazin (3 Segmente, bündig im Chassis wie auf dem Vorbild!)
            zeichneKurvenMag(0.0f, -0.018f, dmr::MAGAZIN.z - 0.001f, 0.026f, dmr::SKS_MAG,
                             {{0.056f, -0.18f}, {0.054f, -0.34f}, {0.050f, -0.48f}}, true, bodenOrt, bodenWinkel);
        }
        if (t.hat(Slot::Munition)) {
            const Vec3 ab{0.0f, -std::cos(bodenWinkel), -std::sin(bodenWinkel)};
            b.polymer(bodenOrt + ab * 0.0085f + versatz, {0.026f, 0.0065f, 0.052f},
                      t.farbeVon(Slot::Munition, 0xC8A23C), drehungX(bodenWinkel));
        }
    }
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, dmr::MARKE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }

    // --- Unterlauf, Seitenschiene (mit eigener Seitenrail), Anhänger ------------
    b.setze(versetze(M4_UNTERLAUF, dmr::UNTERLAUF));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), haltung.zweibeinAnteil, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.034f, 0.235f};
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    if (!seite.empty()) {
        // Kompakte seitliche Picatinny-Halterung links am Vorderschaft (hält Laser/Lampe bündig!)
        b.zuruecksetzen();
        b.stahl({-0.023f, -0.004f, 0.258f}, {0.010f, 0.012f, 0.070f}, DUNKEL);
    }
    b.setze(versetze(M4_SEITE, dmr::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, dmr::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- Hände und Unterarme ----------------------------------------------------
    if (haltung.haende) {
        Vec3 hand = linkeHand + Vec3{0.0f, -0.14f * tief, -0.12f * tief};
        if (haltung.handSpannen > 0.0f) hand = mische(hand, spannhebel + Vec3{0.008f, -0.015f, -0.020f}, haltung.handSpannen);
        zeichneHaendeLangwaffe(b, dmr::GRIFF + Vec3{0.004f, 0.004f, 0.008f}, hand);
    }
}

Vec3 slotAnkerDmr(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.098f, -0.046f};
    case Slot::Muendung: return {0.0f, dmr::LAUF_Y, 0.63f};
    case Slot::Lauf: return {0.0f, 0.044f, 0.47f};
    case Slot::Unterlauf: return {0.0f, -0.076f, 0.235f};
    case Slot::Magazin: return {0.0f, -0.105f, 0.105f};
    case Slot::Munition: return {-0.030f, -0.008f, 0.068f};
    case Slot::Schaft: return {0.0f, -0.028f, -0.27f};
    case Slot::Griff: return {0.0f, -0.118f, -0.095f};
    case Slot::Seitenschiene: return {-0.036f, -0.004f, 0.258f};
    case Slot::Abzug: return {0.0f, -0.052f, -0.022f};
    case Slot::UmbauKit: return {0.0f, 0.030f, 0.080f};
    case Slot::Kosmetik: return {0.0f, -0.012f, 0.22f};
    case Slot::Anhaenger: return dmr::ANHAENGER + Vec3{-0.004f, 0.040f, 0.0f};
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
