#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 9. Gedämpftes Sturmgewehr (AS VAL): kompaktes AK-Stahlgehäuse, konischer
//    schwarzer Polymer-Handschutz mit Riemenöse, dicker zylindrischer
//    Integralschalldämpfer mit Kimme/Korn, geripptes 20-Schuss-Polymermagazin,
//    Rohr-Klappschaft (und VSS-Schichtholz-Daumenlochschaft bei schaft_schwer!)
// ---------------------------------------------------------------------------

// Maße des hinteren Teils nach einem Seitenfoto der echten AS VAL abgenommen (25.11.2026): hohes Gehäuse mit
// eingebautem Abzugsbügel, AK-Pistolengriff direkt am Gehäuse, Scharnier am Gehäuseende und ein Skelett-Klappschaft
// aus geradem Oberholm, Unterrohr (vom Scharnier schräg hinunter zur Kappe), schräger Strebe und Schaftkappe.
namespace val {
const float LAUF_Y = 0.012f, LAUF_ANFANG = 0.218f;
const float GEHAEUSE_HINTEN = -0.121f, GEHAEUSE_UNTEN = -0.031f;
const Vec3 OPTIK{0.0f, 0.052f, -0.010f};
const Vec3 UNTERLAUF{0.0f, -0.018f, 0.285f};
const Vec3 SEITE{-0.026f, 0.012f, 0.290f};
const Vec3 SCHAFT{0.0f, 0.002f, -0.125f};
const Vec3 GRIFF{0.0f, -0.081f, -0.085f};
const float GRIFF_NEIGUNG = 0.24f; // unten nach hinten (AK-Griff, etwas steiler als der M4-Griff)
const Vec3 ABZUG{0.0f, -0.041f, -0.023f};
const Vec3 MARKE{-0.021f, 0.010f, 0.040f};
const Vec3 ANHAENGER{-0.022f, -0.020f, -0.110f};
const Vec3 SCHARNIER{-0.0175f, 0.002f, -0.146f}; // Drehpunkt des Klappschafts (bündig am Scharnierrohr)
constexpr unsigned int VSS_HOLZ = 0x9E7246; // warmes russisches Schichtholz (VSS-Vintorez-Schaft)
} // namespace val

// Der Klappschaft ausgeklappt (ohne das Scharnierstück am Gehäuse, das bleibt beim Einklappen stehen).
void zeichneValKlappschaft(Bauer& b, unsigned int farbe) {
    const unsigned int rille = b.istGetarnt() ? SCHWARZ : dunkler(farbe, 0.5f);
    // Scharnierblock des Schafts mit Entriegelungsknopf links
    b.stahl({0.0f, 0.001f, -0.159f}, {0.026f, 0.036f, 0.026f}, farbe);
    b.zylinderX({-0.0135f, 0.004f, -0.160f}, 0.008f, 0.003f, STIFT, InstanzArt::WaffenBlank);
    // Gerader Oberholm (gestanztes U-Profil, Rille an beiden Seiten) vom Scharnier bis zur Kappe
    b.stahl({0.0f, 0.0105f, -0.2595f}, {0.012f, 0.009f, 0.175f}, farbe);
    b.teil({-0.0062f, 0.0105f, -0.259f}, {0.0008f, 0.0028f, 0.160f}, rille, Mat4{}, InstanzArt::Normal);
    b.teil({0.0062f, 0.0105f, -0.259f}, {0.0008f, 0.0028f, 0.160f}, rille, Mat4{}, InstanzArt::Normal);
    // Unterrohr: kommt unter dem Oberholm aus dem Scharnier, biegt nach unten und läuft schräg zum Fuß der Kappe
    const Vec3 rohrAnfang{0.0f, -0.010f, -0.168f}, knick{0.0f, -0.017f, -0.196f}, rohrEnde{0.0f, -0.088f, -0.346f};
    b.rohr(rohrAnfang, knick, 0.011f, farbe);
    b.zylinderX(knick, 0.011f, 0.011f, farbe);
    b.rohr(knick, rohrEnde, 0.011f, farbe);
    // Schräge Strebe zwischen Oberholm und Unterrohr (mit Langloch), oben weiter hinten als unten
    const Vec3 strebeOben{0.0f, 0.008f, -0.258f}, strebeUnten{0.0f, -0.038f, -0.244f};
    b.strebe(strebeOben, strebeUnten, 0.009f, 0.016f, farbe);
    b.strebe(mische(strebeOben, strebeUnten, 0.22f), mische(strebeOben, strebeUnten, 0.78f), 0.0095f, 0.005f, rille,
             InstanzArt::Normal);
    // Schaftkappe: Stahlrahmen und gerippte Gummiauflage
    b.stahl({0.0f, -0.0415f, -0.352f}, {0.026f, 0.112f, 0.012f}, farbe);
    b.polymer({0.0f, -0.0415f, -0.3625f}, {0.030f, 0.114f, 0.010f}, GUMMI);
    for (int i = 0; i < 6; ++i) {
        b.polymer({0.0f, -0.087f + 0.018f * static_cast<float>(i), -0.3683f}, {0.026f, 0.0035f, 0.003f}, SCHWARZ, Mat4{},
                  Form::Quader);
    }
}

// AK-Pistolengriff der AS VAL (bei leerem Griff-Slot): glattes Griffstück mit feinem Riffelfeld, Handballen-Wulst,
// breiterem Fuß und oben dem Griffansatz, der bündig am Gehäuse sitzt.
void zeichneValGriff(Bauer& b, unsigned int kunststoff, unsigned int feld) {
    b.polymer({0.0f, val::GEHAEUSE_UNTEN - 0.0085f, -0.077f}, {0.030f, 0.017f, 0.050f}, kunststoff); // Griffansatz
    const Mat4 lage = verschiebung(val::GRIFF) * drehungX(val::GRIFF_NEIGUNG);
    auto imGriff = [&](Vec3 mitte, Vec3 groesse, unsigned int farbe, const Mat4& drehung = Mat4{}) {
        b.teil(transformierePunkt(lage, mitte), groesse, farbe, drehungX(val::GRIFF_NEIGUNG) * drehung,
               InstanzArt::WaffenPolymer, Form::Fase);
    };
    imGriff({0.0f, 0.0f, 0.0f}, {0.030f, 0.094f, 0.040f}, kunststoff);
    imGriff({0.0f, -0.006f, 0.001f}, {0.0308f, 0.050f, 0.024f}, feld); // feines Riffelfeld (trägt auch den Skin)
    imGriff({0.0f, -0.018f, -0.020f}, {0.029f, 0.052f, 0.010f}, kunststoff, drehungX(0.10f)); // Handballen-Wulst hinten
    imGriff({0.0f, -0.048f, -0.006f}, {0.032f, 0.009f, 0.052f}, kunststoff, drehungX(-0.16f)); // Fuß, nach hinten breiter
}

void baueSturmgewehrLeise(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int kunststoff = 0x292C31, gehaeuse = 0x22262B;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    if (getarnt) {
        kunststoff = t.farbeVon(Slot::Kosmetik, 0x292C31);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const bool vssUmbau = !t.form(Slot::UmbauKit).empty();

    // --- Hohes, gefrästes AK-/AS-VAL-Stahlgehäuse (unten bis zum Griffansatz, hinten bis zum Scharnier) ----------
    const float gehaeuseVorn = 0.087f;
    b.stahl({0.0f, 0.5f * (0.027f + val::GEHAEUSE_UNTEN), 0.5f * (gehaeuseVorn + val::GEHAEUSE_HINTEN)},
            {0.036f, 0.027f - val::GEHAEUSE_UNTEN, gehaeuseVorn - val::GEHAEUSE_HINTEN}, gehaeuse);
    // Gerundeter gestanzter Deckel oben mit Querrippen + hinterem Druckknopf
    b.zylinderZ({0.0f, 0.026f, -0.019f}, 0.032f, 0.196f, gehaeuse);
    for (int i = 0; i < 3; ++i) {
        b.stahl({0.0f, 0.036f, -0.065f + 0.045f * static_cast<float>(i)}, {0.024f, 0.003f, 0.014f},
                b.ton(gehaeuse, 0.80f), Mat4{}, Form::Quader);
    }
    b.stahl({0.0f, 0.022f, -0.123f}, {0.014f, 0.014f, 0.010f}, STAHL); // Deckel-Entriegelung
    // Fuge zwischen Deckel und Gehäuse an beiden Seiten, links die gestanzten Längssicken (wie auf dem Foto)
    const unsigned int fuge = getarnt ? SCHWARZ : dunkler(gehaeuse, 0.55f);
    for (float x : {-0.0183f, 0.0183f}) {
        b.teil({x, 0.004f, -0.017f}, {0.0012f, 0.0016f, 0.200f}, fuge, Mat4{}, InstanzArt::Normal);
    }
    for (float z : {0.060f, 0.024f, -0.020f, -0.064f}) {
        b.teil({-0.0183f, -0.013f, z}, {0.0012f, 0.0035f, 0.026f}, fuge, Mat4{}, InstanzArt::Normal);
    }
    // Magazinschacht unten am Gehäuse (markantes AS-VAL-Trapez); dahinter liegt gleich der Abzugsbügel
    b.stahl({0.0f, -0.028f, 0.048f}, {0.038f, 0.028f, 0.072f}, gehaeuse);
    // Hinterer Bügelsteg: schließt den Abzugsbügel zum Griff hin (der Bügel selbst kommt mit dem Abzug)
    b.stahl({0.0f, -0.045f, -0.0545f}, {0.0094f, 0.028f, 0.012f}, gehaeuse);

    // Rechts: Auswurffenster, blanker Verschluss, AK-Sicherungshebel & Spannhebel
    modell.auswurf = {0.020f, 0.016f, 0.018f};
    b.teil({0.0185f, 0.016f, 0.018f}, {0.002f, 0.015f, 0.064f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    const float vHub = 0.046f * std::max(haltung.verschluss, haltung.spannhebel);
    b.blank({0.0195f, 0.016f, 0.038f - vHub}, {0.0028f, 0.012f, 0.028f}, VERSCHLUSS, Mat4{}, Form::Quader);
    const Vec3 spannhebel{0.027f, 0.016f, 0.045f - vHub};
    b.zylinderX(spannhebel, 0.007f, 0.018f, DUNKEL);
    b.stahl({0.020f, -0.004f, -0.040f}, {0.004f, 0.011f, 0.072f}, DUNKEL, drehungX(-0.08f)); // AK-Sicherung

    // Links: russische Schwalbenschwanz-Seitenmontage (Dovetail-Platte)
    b.stahl({-0.020f, 0.004f, -0.026f}, {0.005f, 0.018f, 0.088f}, DUNKEL);
    b.zylinderX({-0.0225f, 0.004f, -0.056f}, 0.005f, 0.003f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({-0.0225f, 0.004f, 0.004f}, 0.005f, 0.003f, STIFT, InstanzArt::WaffenBlank);

    // --- Konischer schwarzer Polymer-Handschutz + vordere Stahl-Riemenöse -------
    b.polymer({0.0f, 0.008f, 0.154f}, {0.042f, 0.036f, 0.136f}, kunststoff);
    // Charakteristische trapezförmige Unterkante (hinten tiefer am Magazinschacht, steigt nach vorn sauber an!)
    b.keil({0.0f, -0.020f, 0.154f}, {0.040f, 0.020f, 0.134f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
    // Feine seitliche Griffstruktur + silberne Riemenöse vorn unter dem Handschutz
    b.zylinderX({0.0f, -0.015f, 0.214f}, 0.014f, 0.010f, STIFT, InstanzArt::WaffenBlank);
    b.stahl({0.0f, -0.010f, 0.214f}, {0.018f, 0.012f, 0.014f}, STAHL);

    // --- Dicker zylindrischer Integralschalldämpfer (AS VAL Markenzeichen!) -----
    const std::string& lauf = t.form(Slot::Lauf);
    float daempferLaenge = 0.345f, daempferDicke = 0.0365f;
    if (lauf == "lauf_kurz") daempferLaenge = 0.235f;
    else if (lauf == "lauf_carbon") {
        daempferLaenge = 0.265f;
        daempferDicke = 0.0335f;
    } else if (lauf == "lauf_lang") daempferLaenge = 0.445f;
    else if (lauf == "lauf_schwer") daempferDicke = 0.043f;
    if (vssUmbau) daempferLaenge += 0.030f;
    const float laufEnde = val::LAUF_ANFANG + daempferLaenge;
    // Hinterer Abschnitt des Dämpfers (dunkler Stahl) + vorderer Mantel (leicht abgesetzt wie auf Bild 2!)
    const float trenn = val::LAUF_ANFANG + 0.44f * daempferLaenge;
    b.zylinderZ({0.0f, val::LAUF_Y, 0.5f * (val::LAUF_ANFANG + trenn)}, daempferDicke, trenn - val::LAUF_ANFANG, gehaeuse);
    b.zylinderZ({0.0f, val::LAUF_Y, trenn}, daempferDicke + 0.0025f, 0.010f, vssUmbau ? BRONZE : DUNKEL); // Sperrring
    b.zylinderZ({0.0f, val::LAUF_Y, 0.5f * (trenn + laufEnde)}, daempferDicke - 0.001f, laufEnde - trenn,
                getarnt ? kunststoff : 0x2B2F35);
    // Endkappe & Mündungsöffnung
    b.zylinderZ({0.0f, val::LAUF_Y, laufEnde - 0.004f}, daempferDicke - 0.003f, 0.008f, DUNKEL);
    b.zylinderZ({0.0f, val::LAUF_Y, laufEnde + 0.001f}, 0.013f, 0.003f, SCHWARZ, InstanzArt::Normal);
    modell.muendung = {0.0f, val::LAUF_Y, laufEnde + 0.004f};

    // Schiebekimme direkt auf dem Dämpfer vor dem Handschutz + Kornträger an der Mündung
    const float kimmeZ = val::LAUF_ANFANG + 0.042f;
    const float kornZ = laufEnde - 0.022f;
    const bool flacheOptik =
        t.form(Slot::Optik) == "rotpunkt" || t.form(Slot::Optik) == "holo" || t.form(Slot::Optik) == "optik_mikro";
    const float kornH = flacheOptik ? 0.012f : 0.018f;
    b.stahl({0.0f, val::LAUF_Y + 0.5f * daempferDicke + 0.004f, kimmeZ}, {0.020f, 0.010f, 0.034f}, DUNKEL);
    b.stahl({0.0f, val::LAUF_Y + 0.5f * daempferDicke + 0.5f * kornH, kornZ}, {0.013f, kornH, 0.018f}, DUNKEL);

    // --- Schaft: Standard = Klappschaft, schaft_ohne = eingeklappt, schaft_schwer = VSS-Holzschaft ---
    const std::string& schaft = t.form(Slot::Schaft);
    if (schaft.empty() || schaft == "schaft_ohne") {
        // Scharnierstück am Gehäuseende (bleibt stehen, wenn der Schaft eingeklappt ist): oberer Block und
        // unterer Riegel mit Fuge, links das senkrechte Scharnierrohr
        b.stahl({0.0f, 0.5f * (0.019f + val::GEHAEUSE_UNTEN), -0.1335f}, {0.032f, 0.019f - val::GEHAEUSE_UNTEN, 0.025f},
                gehaeuse);
        b.teil({0.0f, -0.019f, -0.1335f}, {0.0325f, 0.0025f, 0.0255f}, fuge, Mat4{}, InstanzArt::Normal);
        b.zylinderY({-0.0175f, 0.0015f, val::SCHARNIER.z}, 0.010f, 0.040f, gehaeuse);
        b.zylinderY({-0.0175f, 0.0225f, val::SCHARNIER.z}, 0.006f, 0.003f, STIFT, InstanzArt::WaffenBlank);
    }
    if (schaft == "schaft_ohne") {
        // Skelettschaft links an das Gehäuse eingeklappt!
        b.setze(verschiebung(val::SCHARNIER) * drehungY(PI) * verschiebung(val::SCHARNIER * -1.0f));
        zeichneValKlappschaft(b, gehaeuse);
        b.zuruecksetzen();
    } else if (haltung.schaftSichtbar) {
        if (schaft.empty()) {
            zeichneValKlappschaft(b, gehaeuse);
        } else if (schaft == "schaft_schwer") {
            // VSS-Vintorez-Schichtholz-Daumenlochschaft (wie die obere Waffe im 2. Bild!)
            const unsigned int holz = getarnt ? kunststoff : val::VSS_HOLZ;
            const unsigned int holzDunkel = b.ton(holz, 0.78f);
            // Oberer Rückenholm vom Gehäuse zur Schaftkappe
            b.polymer({0.0f, 0.002f, -0.236f}, {0.036f, 0.034f, 0.230f}, holz);
            // Unterer Daumenloch-Steg vom Griffboden sauber nach hinten zur Ferse
            b.polymer({0.0f, -0.098f, -0.216f}, {0.034f, 0.024f, 0.232f}, holz, drehungX(0.05f));
            // Hinterer Holz-Kolbenblock + Mittelstrebe im Daumenloch
            b.polymer({0.0f, -0.044f, -0.326f}, {0.038f, 0.114f, 0.056f}, holz);
            b.polymer({0.0f, -0.048f, -0.228f}, {0.030f, 0.088f, 0.026f}, holzDunkel);
            // Konturierte schwarze Gummi-Schaftkappe
            b.polymer({0.0f, -0.044f, -0.360f}, {0.040f, 0.118f, 0.018f}, GUMMI);
            for (int i = 0; i < 4; ++i) {
                b.polymer({0.0f, -0.084f + 0.026f * static_cast<float>(i), -0.371f}, {0.034f, 0.007f, 0.005f}, SCHWARZ,
                          Mat4{}, Form::Quader);
            }
        } else {
            b.setze(versetze(M4_SCHAFT, val::SCHAFT));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }

    // --- Pistolengriff & Abzug --------------------------------------------------
    const std::string& griff = t.form(Slot::Griff);
    if (schaft == "schaft_schwer" && griff.empty()) {
        // Integrierter Holz-Griffbereich für den VSS-Daumenlochschaft
        const unsigned int holz = getarnt ? kunststoff : val::VSS_HOLZ;
        b.polymer({0.0f, -0.076f, -0.088f}, {0.034f, 0.092f, 0.044f}, holz, drehungX(0.22f));
    } else if (griff.empty()) {
        zeichneValGriff(b, kunststoff, gehaeuse);
    } else {
        // Angebauter Griff (gezeichnet wie am Sturmgewehr) auf einem flachen Adapter unter dem Gehäuse
        b.stahl({0.0f, val::GEHAEUSE_UNTEN - 0.007f, -0.074f}, {0.028f, 0.014f, 0.046f}, gehaeuse);
        b.setze(versetze(M4_GRIFF, val::GRIFF));
        zeichneGriff(b, griff, kunststoff);
        b.zuruecksetzen();
    }
    // Abzug & Bügel wie am Sturmgewehr, nur schmaler (das AS-VAL-Gehäuse ist schmaler als das der M4)
    b.setze(versetze(M4_ABZUG, val::ABZUG, 1.0f, skalierung({0.78f, 1.0f, 1.0f})));
    zeichneAbzug(b, t.form(Slot::Abzug));
    b.zuruecksetzen();

    // --- Optik (über russische Seitenmontage) oder offenes AS-VAL-Visier --------
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        const float yKorn = val::LAUF_Y + 0.5f * daempferDicke + kornH;
        b.stahl({-0.0065f, val::LAUF_Y + 0.5f * daempferDicke + 0.011f, kimmeZ - 0.008f}, {0.0045f, 0.008f, 0.010f}, DUNKEL,
                Mat4{}, Form::Quader);
        b.stahl({0.0065f, val::LAUF_Y + 0.5f * daempferDicke + 0.011f, kimmeZ - 0.008f}, {0.0045f, 0.008f, 0.010f}, DUNKEL,
                Mat4{}, Form::Quader);
        b.stahl({0.0f, yKorn - 0.002f, kornZ}, {0.0028f, 0.009f, 0.004f}, DUNKEL, Mat4{}, Form::Quader);
        // Weißer Kornpunkt 0,6 mm vor dem Kornstift (zum Auge hin): Lägen seine Flächen in derselben Ebene wie die des
        // Stifts, flackerte er beim Zielen (Z-Fighting, Ammar 25.11.2026).
        b.teil({0.0f, yKorn + 0.002f, kornZ - 0.0012f}, {0.0024f, 0.0022f, 0.0028f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
        modell.visierHoehe = yKorn + 0.002f;
    } else {
        // Russische Seitenmontage-Brücke von der linken Dovetail-Platte über den Deckel
        b.stahl({-0.023f, 0.025f, -0.024f}, {0.007f, 0.044f, 0.072f}, DUNKEL);
        b.stahl({-0.011f, 0.047f, -0.016f}, {0.030f, 0.008f, 0.115f}, DUNKEL);
        b.stahl({0.0f, 0.048f, -0.012f}, {0.022f, 0.008f, 0.135f}, DUNKEL);
        zeichneSchienenKerben(b, 0.0525f, -0.070f, 0.045f, 0.018f);
        b.setze(versetze(M4_OPTIK, val::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- 20-Schuss-Waffel-Polymermagazin (30 erweitert, 10 bei VSS-Umbau) -------
    const float tief = haltung.magazinTief;
    const Vec3 versatz{0.0f, -0.22f * tief, 0.03f * tief};
    const std::string& mag = t.form(Slot::Magazin);
    float magUnten = -0.155f;
    if (!haltung.magazinWeg) {
        if (mag == "doppelmagazin") {
            const Mat4 neig = drehungX(-0.14f);
            b.polymer(Vec3{-0.015f, -0.095f, 0.048f} + versatz, {0.025f, 0.125f, 0.056f}, DUNKEL, neig);
            b.polymer(Vec3{0.016f, -0.108f, 0.050f} + versatz, {0.025f, 0.125f, 0.056f}, STAHL, neig);
            b.polymer(Vec3{0.001f, -0.110f, 0.049f} + versatz, {0.064f, 0.020f, 0.062f}, 0x5A5C45, neig);
            magUnten = -0.172f;
        } else {
            const bool lang = mag == "magazin_erweitert";
            const bool kurz = (vssUmbau || mag == "magazin_kompakt") && !lang;
            const float hoehe = kurz ? 0.076f : (lang ? 0.168f : 0.118f);
            const Mat4 neig = drehungX(lang ? -0.18f : -0.12f);
            const float mitteY = -0.036f - 0.5f * hoehe;
            b.polymer(Vec3{0.0f, mitteY, 0.048f + (lang ? 0.008f : 0.0f)} + versatz, {0.026f, hoehe, 0.056f}, DUNKEL, neig);
            // Querrippen (Waffel-Look der echten AS-VAL- & VSS-Magazine!)
            const int rippen = kurz ? 3 : (lang ? 7 : 5);
            for (int i = 0; i < rippen; ++i) {
                const float f = static_cast<float>(i);
                b.polymer(Vec3{0.0f, -0.055f - 0.018f * f, 0.048f + 0.0028f * f} + versatz, {0.029f, 0.005f, 0.040f}, STAHL,
                          neig, Form::Quader);
            }
            magUnten = -0.036f - hoehe;
            b.polymer(Vec3{0.0f, magUnten, 0.055f + (lang ? 0.014f : 0.0f)} + versatz, {0.030f, 0.009f, 0.060f}, GUMMI, neig);
        }
        if (t.hat(Slot::Munition)) {
            b.polymer(Vec3{0.0f, magUnten - 0.006f, 0.056f} + versatz, {0.026f, 0.007f, 0.050f},
                      t.farbeVon(Slot::Munition, 0xC8A23C), drehungX(-0.14f));
        }
    }
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, val::MARKE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }

    // --- Unterlauf (Klemmring am Dämpfer), Seitenschiene, Anhänger --------------
    if (t.hat(Slot::Unterlauf) || t.hat(Slot::Seitenschiene)) {
        // Taktische 3-Seiten-Rohrklemme um den Integralschalldämpfer (wie bei modernen AS VAL / SR-3M)
        const bool istZweibein = t.form(Slot::Unterlauf) == "zweibein";
        const float klemmeZ = istZweibein ? 0.340f : 0.285f;
        const float schieneL = istZweibein ? 0.145f : 0.088f;
        b.zylinderZ({0.0f, val::LAUF_Y, klemmeZ}, daempferDicke + 0.008f, 0.056f, DUNKEL);
        b.stahl({0.0f, -0.014f, 0.5f * (0.285f + klemmeZ)}, {0.022f, 0.010f, schieneL}, STAHL);
    }
    b.setze(versetze(M4_UNTERLAUF, val::UNTERLAUF));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), haltung.zweibeinAnteil, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.024f, 0.165f};
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, val::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, val::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- Hände und Unterarme ----------------------------------------------------
    if (haltung.haende) {
        Vec3 hand = linkeHand + Vec3{0.0f, -0.13f * tief, -0.10f * tief};
        if (haltung.handSpannen > 0.0f) hand = mische(hand, spannhebel + Vec3{0.008f, -0.014f, -0.018f}, haltung.handSpannen);
        zeichneHaendeLangwaffe(b, val::GRIFF + Vec3{0.004f, 0.004f, 0.008f}, hand);
    }
}

Vec3 slotAnkerSturmgewehrLeise(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.105f, -0.010f};
    case Slot::Lauf: return {0.0f, 0.048f, 0.40f};
    case Slot::Unterlauf: return {0.0f, -0.065f, 0.285f};
    case Slot::Magazin: return {0.0f, -0.115f, 0.050f};
    case Slot::Munition: return {-0.028f, 0.010f, 0.040f};
    case Slot::Schaft: return {0.0f, -0.016f, -0.26f};
    case Slot::Griff: return {0.0f, -0.118f, -0.095f};
    case Slot::Seitenschiene: return {-0.034f, 0.012f, 0.29f};
    case Slot::Abzug: return {0.0f, -0.060f, -0.020f};
    case Slot::UmbauKit: return {0.0f, 0.030f, 0.07f};
    case Slot::Kosmetik: return {0.0f, 0.005f, 0.15f};
    case Slot::Anhaenger: return val::ANHAENGER + Vec3{-0.004f, 0.040f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
