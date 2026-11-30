#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 10. Desert Eagle (.50 AE): gebürsteter Edelstahl-Look mit massivem
//     polygonalem Laufblock, 4-Schlitz-Kompensator-Ports, gefräster Ober- und
//     Unterlauf-Picatinny-Schiene, hinterem Schlitten mit schrägen Griffrillen,
//     Sicherungsflügel samt rotem Punkt, Sporn-Hahn, langem Biberschwanz,
//     eckigem Abzugsbügel & schwarzem Wrap-Around-Griff
// ---------------------------------------------------------------------------

namespace deagle {
const float LAUF_Y = 0.022f, LAUF_ANFANG = 0.188f, GROESSE = 0.72f;
const Vec3 OPTIK{0.0f, 0.0385f, 0.112f};
const Vec3 SEITE{0.0f, -0.0135f, 0.125f};
const Vec3 MARKE{-0.016f, -0.002f, 0.088f};
const Vec3 ANHAENGER{-0.017f, -0.104f, -0.030f};
} // namespace deagle

void baueDeagle(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    // Authentischer gebürsteter Edelstahl: sattes metallisches Silber-Grau (kein überstrahltes Weiß!)
    unsigned int metallHell = 0x9CA5B0, metallMittel = 0x848E9A, metallDunkel = 0x6B7480;
    if (getarnt) {
        metallHell = t.farbeVon(Slot::Kosmetik, POLYMER);
        metallDunkel = dunkler(metallHell, 0.74f);
        b.tarne(metallHell, metallDunkel, t.muster());
        metallMittel = b.ton(metallHell, 0.90f);
    }
    const InstanzArt metallArt = getarnt ? InstanzArt::WaffenStahl : InstanzArt::WaffenBlank;
    auto metall = [&](Vec3 mitte, Vec3 groesse, unsigned int farbe, const Mat4& drehung = Mat4{},
                      Form form = Form::Fase) { b.teil(mitte, groesse, farbe, drehung, metallArt, form); };
    auto metallKeil = [&](Vec3 mitte, Vec3 groesse, unsigned int farbe, const Mat4& drehung = Mat4{}) {
        b.teil(mitte, groesse, farbe, drehung, metallArt, Form::Keil);
    };
    auto metallZylZ = [&](Vec3 mitte, float durchmesser, float laenge, unsigned int farbe) {
        b.zylinderZ(mitte, durchmesser, laenge, farbe, metallArt);
    };

    const bool jagd = t.form(Slot::UmbauKit) == "karabiner_kit";
    const std::string& lauf = t.form(Slot::Lauf);

    // --- Fester polygonaler Desert-Eagle-Laufblock (bleibt beim Schuss stehen!) --
    float laufExtra = 0.0f;
    if (lauf == "lauf_lang") laufExtra = 0.068f;
    else if (lauf == "lauf_carbon") laufExtra = -0.014f;
    else if (lauf == "lauf_schwer") laufExtra = 0.036f;
    if (jagd) laufExtra += 0.075f;
    const float laufEnde = deagle::LAUF_ANFANG + laufExtra;
    const float splitZ = 0.036f; // Trennfuge zwischen festem Laufblock vorn und beweglichem Schlitten hinten
    const float chinStart = laufEnde - 0.017f;
    const float blockBreite = lauf == "lauf_schwer" ? 0.0345f : 0.0305f;
    const float schieneStart = 0.068f;
    const float schieneEnde = laufEnde - 0.031f;

    // 1) Massiver flacher unterer Laufblock-Körper bis zur schrägen Mündungs-Nase
    metall({0.0f, 0.0165f, 0.5f * (splitZ + chinStart)}, {blockBreite, 0.019f, chinStart - splitZ}, metallHell);
    // Oberer Bereich der Mündungsnase (voll bis laufEnde) + charakteristische schräge Kinn-Fase darunter!
    metall({0.0f, 0.0215f, 0.5f * (chinStart + laufEnde)}, {blockBreite, 0.013f, laufEnde - chinStart}, metallHell);
    metallKeil({0.0f, 0.0110f, 0.5f * (chinStart + laufEnde)}, {blockBreite - 0.001f, 0.0085f, laufEnde - chinStart},
               metallMittel, drehungX(PI));
    // Feine horizontale Kantenlinie an beiden Seiten des Laufblocks (typische Mark-XIX-Stufe!)
    for (float seite : {-1.0f, 1.0f}) {
        b.teil({seite * (0.5f * blockBreite + 0.0004f), 0.0235f, 0.5f * (splitZ + laufEnde - 0.004f)},
               {0.0008f, 0.0016f, laufEnde - splitZ - 0.006f}, getarnt ? SCHWARZ : 0x4A515B, Mat4{}, InstanzArt::Normal);
    }

    // 2) Polygonal abgeschrägter Oberrücken (vorn ab schieneStart bis laufEnde)
    const float rueckenL = laufEnde - schieneStart;
    const float rueckenZ = 0.5f * (schieneStart + laufEnde);
    metall({0.0f, 0.0305f, rueckenZ}, {0.0210f, 0.0115f, rueckenL}, metallHell);
    for (float seite : {-1.0f, 1.0f}) {
        metall({seite * (0.5f * blockBreite - 0.0038f), 0.0292f, rueckenZ}, {0.0065f, 0.0125f, rueckenL - 0.002f},
               metallMittel, drehungZ(seite * 0.44f));
    }
    // 3) Glatter, leicht abgesenkter zylindrischer Lauf-Brückenabschnitt direkt hinter der Schiene (ikonisches Detail!)
    const float brueckeL = schieneStart - splitZ;
    const float brueckeZ = 0.5f * (splitZ + schieneStart);
    metallZylZ({0.0f, 0.0268f, brueckeZ}, 0.0218f, brueckeL + 0.004f, metallHell);
    metall({0.0f, 0.0245f, brueckeZ}, {blockBreite - 0.003f, 0.012f, brueckeL}, metallMittel);
    // Sanfter schräger Übergang vom runden Kammerstück hoch in die Oberschiene
    metallKeil({0.0f, 0.0332f, schieneStart - 0.004f}, {0.020f, 0.0065f, 0.010f}, metallMittel);

    // 4) Integrierte gefräste Top-Picatinny-Schiene auf dem Laufblock (Stahl-Stege mit dunklen Schlitzen!)
    const float schienenL = std::max(0.045f, schieneEnde - schieneStart);
    b.stahl({0.0f, 0.0365f, 0.5f * (schieneStart + schieneEnde)}, {0.0175f, 0.0030f, schienenL},
            getarnt ? DUNKEL : 0x454C55, Mat4{}, Form::Quader);
    for (float z = schieneStart + 0.005f; z <= schieneEnde - 0.003f; z += 0.0125f) {
        metall({0.0f, 0.0386f, z}, {0.0195f, 0.0040f, 0.0072f}, metallHell, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.0382f, z + 0.0062f}, {0.0185f, 0.0028f, 0.0036f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    }

    // 5) Integrierte 4-Schlitz-Kompensator-Ports vorn am Laufblock (scharf sichtbar von Seite & oben!)
    const float portStart = laufEnde - 0.0265f;
    for (int i = 0; i < 4; ++i) {
        const float pz = portStart + 0.0058f * static_cast<float>(i);
        // Seiten-Ports schneiden sauber durch die gesamte obere Fase (klare 4 dunkle Kiemen!)
        b.teil({0.0f, 0.0298f, pz}, {blockBreite + 0.0008f, 0.0105f, 0.0028f}, SCHWARZ, drehungX(0.18f),
               InstanzArt::Normal);
        // Obere Auslass-Schlitze an den Kanten des Kompensators
        for (float seite : {-1.0f, 1.0f}) {
            b.teil({seite * 0.0072f, 0.0358f, pz + 0.0008f}, {0.0048f, 0.0034f, 0.0028f}, SCHWARZ, drehungX(0.16f),
                   InstanzArt::Normal);
        }
    }

    // 6) .50-AE-Mündung, Krone & Gaskolben-Verschluss vorn
    metallZylZ({0.0f, deagle::LAUF_Y, laufEnde - 0.001f}, 0.0185f, 0.004f, metallDunkel);
    b.zylinderZ({0.0f, deagle::LAUF_Y, laufEnde + 0.0012f}, 0.0132f, 0.004f, SCHWARZ, InstanzArt::Normal);
    b.zylinderZ({0.0f, 0.0105f, laufEnde - 0.010f}, 0.0085f, 0.006f, DUNKEL); // Gaskanal-Stopfen vorn

    // 7) Schwarze Unterlauf-Picatinny-Schiene mit gefrästen Querrillen (ikonisches Detail!)
    const float uSchieneStart = 0.078f;
    const float uSchieneEnde = chinStart - 0.002f;
    if (uSchieneEnde > uSchieneStart + 0.02f) {
        const float uMitte = 0.5f * (uSchieneStart + uSchieneEnde);
        const float uLaenge = uSchieneEnde - uSchieneStart;
        b.stahl({0.0f, -0.0038f, uMitte}, {0.0205f, 0.0055f, uLaenge}, DUNKEL);
        for (float z = uSchieneStart + 0.004f; z <= uSchieneEnde - 0.004f; z += 0.0088f) {
            b.stahl({0.0f, -0.0078f, z}, {0.0195f, 0.0042f, 0.0046f}, 0x26292E, Mat4{}, Form::Quader);
        }
    }

    if (jagd) {
        // Durchgehender Jagd-Laufmantel mit seitlichen Belüftungsschlitzen
        metall({0.0f, 0.005f, rueckenZ + 0.010f}, {blockBreite - 0.003f, 0.018f, rueckenL - 0.022f}, metallDunkel);
        for (int i = 0; i < 4; ++i) {
            b.teil({0.0f, 0.0252f, 0.118f + 0.028f * static_cast<float>(i)}, {blockBreite + 0.0022f, 0.0065f, 0.011f},
                   SCHWARZ, Mat4{}, InstanzArt::Normal);
        }
    }

    // --- Hinterer beweglicher Schlitten (gleitet beim Schuss zurück!) -----------
    const float schlittenHub = 0.042f * haltung.verschluss;
    const Mat4 schlittenWeg = verschiebung({0.0f, 0.0f, -schlittenHub});
    if (haltung.verschluss > 0.0f) {
        // Freiliegender blanker Drehkopfverschluss + Führungsstangen bei offenem Schlitten
        b.zylinderZ({0.0f, deagle::LAUF_Y, 0.026f}, 0.0175f, 0.056f, VERSCHLUSS, InstanzArt::WaffenBlank);
        b.zylinderZ({-0.006f, 0.009f, 0.032f}, 0.005f, 0.044f, STIFT, InstanzArt::WaffenBlank);
        b.zylinderZ({0.006f, 0.009f, 0.032f}, 0.005f, 0.044f, STIFT, InstanzArt::WaffenBlank);
        b.setze(schlittenWeg);
    }
    const float schlittenHinten = -0.052f;
    const float schlittenLaenge = splitZ - schlittenHinten; // 88 mm
    const float schlittenMitte = 0.5f * (schlittenHinten + splitZ);
    // Hauptkörper des Schlittens + polygonale Oberfasen + flache Krone
    metall({0.0f, 0.0185f, schlittenMitte}, {0.0325f, 0.0215f, schlittenLaenge}, metallHell);
    metall({0.0f, 0.0325f, schlittenMitte + 0.002f}, {0.0225f, 0.0105f, schlittenLaenge - 0.006f}, metallHell);
    for (float seite : {-1.0f, 1.0f}) {
        metall({seite * 0.0124f, 0.0308f, schlittenMitte + 0.002f}, {0.0070f, 0.0125f, schlittenLaenge - 0.008f},
               metallMittel, drehungZ(seite * 0.44f));
    }
    // Schräge hintere Abschlussfläche des Schlittens (Flucht mit den Griffrillen!) + Schlagbolzen-Kanal
    metall({0.0f, 0.0215f, schlittenHinten - 0.001f}, {0.0295f, 0.024f, 0.009f}, metallMittel, drehungX(0.22f));
    b.teil({0.0f, 0.0195f, schlittenHinten - 0.0055f}, {0.0115f, 0.016f, 0.003f}, SCHWARZ, drehungX(0.22f),
           InstanzArt::Normal); // Hahn-Ausschnitt hinten

    // 10 scharf geschnittene, nach vorn geneigte Desert-Eagle-Griffrillen (beidseitig!)
    for (int i = 0; i < 10; ++i) {
        const float gz = -0.044f + 0.0063f * static_cast<float>(i);
        // Unter der Sicherung (i = 0..3) kürzere Rillen, davor volle Schlittenhöhe wie auf dem Foto!
        const bool unterSicherung = i < 4;
        const float hoehe = unterSicherung ? 0.0125f : 0.0235f;
        const float yMitte = unterSicherung ? 0.0135f : 0.0195f;
        b.teil({0.0f, yMitte, gz}, {0.0335f, hoehe, 0.0021f}, getarnt ? SCHWARZ : 0x454D57, drehungX(0.22f),
               InstanzArt::Normal);
    }

    // Markanter beidseitiger schwarzer Daumen-Sicherungsflügel mit rotem Entsichert-Punkt!
    for (float seite : {-1.0f, 1.0f}) {
        // Runde Sicherungs-Trommel hinten mit blanker Achsschraube
        b.zylinderX({seite * 0.0172f, 0.0275f, -0.0375f}, 0.0115f, 0.0045f, DUNKEL);
        b.zylinderX({seite * 0.0196f, 0.0275f, -0.0375f}, 0.0048f, 0.0015f, STIFT, InstanzArt::WaffenBlank);
        // Kräftiger nach vorn gezogener Sicherungsflügel
        b.stahl({seite * 0.0174f, 0.0285f, -0.0265f}, {0.0046f, 0.0080f, 0.022f}, DUNKEL, drehungX(-0.08f));
        // Abgesetztes glattes Sicherungsfeld + roter Punkt („Feuer“) + dunkle Sicherungsrast
        metall({seite * 0.0158f, 0.0245f, -0.031f}, {0.0020f, 0.013f, 0.022f}, metallHell, Mat4{}, Form::Quader);
        b.zylinderX({seite * 0.0170f, 0.0212f, -0.0270f}, 0.0038f, 0.0014f, 0xD8221E, InstanzArt::Normal); // roter Punkt!
        b.zylinderX({seite * 0.0170f, 0.0212f, -0.0345f}, 0.0028f, 0.0012f, 0x565C64, InstanzArt::Normal); // Rastpunkt
    }

    // Auswurffenster rechts mit blankem Verschlusskopf
    b.teil({0.0158f, 0.0235f, 0.022f}, {0.0026f, 0.0145f, 0.028f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0148f, 0.0235f, 0.020f}, {0.0020f, 0.0110f, 0.018f}, VERSCHLUSS, Mat4{}, Form::Quader);
    b.zuruecksetzen();
    modell.auswurf = {0.018f, 0.027f, 0.028f};

    // Freiliegender gebogener schwarzer Sporn-Hahn hinten
    b.stahl({0.0f, 0.0165f, -0.0565f}, {0.0075f, 0.018f, 0.011f}, DUNKEL, drehungX(-0.52f));
    b.stahl({0.0f, 0.0255f, -0.0625f}, {0.0080f, 0.0075f, 0.012f}, 0x26292E, drehungX(-0.98f));

    // --- Durchgehender Edelstahl-Rahmen, Biberschwanz & eckiger Abzugsbügel -----
    // Rahmen-Hauptleiste vom Biberschwanz bis unter die Mündung
    metall({0.0f, 0.0025f, 0.060f}, {0.0285f, 0.0120f, 0.224f}, metallHell);
    // Feine dunkle Trennfuge zwischen Schlitten/Lauf und Rahmen
    b.teil({0.0f, 0.0078f, 0.058f}, {0.0296f, 0.0015f, 0.220f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    // Schlanker, elegant geschwungener Edelstahl-Biberschwanz (fließt weich nach hinten aus!)
    metall({0.0f, 0.0038f, -0.061f}, {0.0225f, 0.0052f, 0.030f}, metallHell, drehungX(-0.12f));
    metallKeil({0.0f, -0.0012f, -0.056f}, {0.0220f, 0.0095f, 0.026f}, metallMittel, drehungZ(PI));

    // Kraftvoller eckiger Desert-Eagle-Abzugsbügel (Edelstahl) mit sauberem Übergang
    metall({0.0f, -0.0345f, 0.039f}, {0.0155f, 0.0062f, 0.056f}, metallMittel);                    // Bügel unten
    metall({0.0f, -0.0185f, 0.066f}, {0.0155f, 0.0335f, 0.0072f}, metallMittel, drehungX(0.14f)); // Bügel vorn
    metallKeil({0.0f, -0.0055f, 0.073f}, {0.0160f, 0.0095f, 0.012f}, metallMittel, drehungX(PI)); // Übergang vorn
    metallKeil({0.0f, -0.0325f, 0.009f}, {0.0160f, 0.0080f, 0.012f}, metallMittel, drehungZ(PI)); // Übergang zum Griff

    // Gebogener schwarzer Abzug (Match-Abzug rot eloxiert)
    const unsigned int abzugFarbe = t.form(Slot::Abzug) == "abzug_match" ? 0xC43A2E : DUNKEL;
    b.stahl({0.0f, -0.0135f, 0.030f}, {0.0062f, 0.0135f, 0.0062f}, abzugFarbe, drehungX(-0.14f));
    b.stahl({0.0f, -0.0240f, 0.033f}, {0.0062f, 0.0135f, 0.0058f}, abzugFarbe, drehungX(-0.48f));
    if (t.form(Slot::Abzug) == "abzug_match") {
        b.zylinderX({-0.0148f, -0.003f, 0.030f}, 0.0075f, 0.003f, 0xC8372B);
    }

    // Schwarze Bedienteile am Rahmen (Zerlegehebel, Schlittenfanghebel, Magazinauslöser)
    b.zylinderX({0.0f, -0.0035f, 0.063f}, 0.0085f, 0.0310f, DUNKEL); // Zerlegeachse direkt über Abzugsbügel
    b.stahl({-0.0155f, 0.0035f, 0.068f}, {0.0036f, 0.0065f, 0.016f}, DUNKEL); // Zerlege-Riegel links
    b.stahl({-0.0156f, 0.0020f, 0.006f}, {0.0038f, 0.0072f, 0.036f}, DUNKEL); // langer Schlittenfanghebel
    b.stahl({-0.0164f, 0.0038f, -0.006f}, {0.0046f, 0.0048f, 0.014f}, 0x282B30); // Daumenauflage Schlittenfang
    b.zylinderX({-0.0155f, -0.0245f, 0.014f}, 0.0085f, 0.0042f, DUNKEL); // runder Magazinauslöser

    // --- Ergonomischer Griff: Edelstahl-Kern + volle schwarze Wrap-Around-Schalen -
    const Mat4 griffNeig = drehungX(0.21f);
    const std::string& griff = t.form(Slot::Griff);
    // Sichtbarer Edelstahl-Griffrahmen: schmale silberne Frontleiste + geschwungener Rücken + Magwell-Kragen!
    metall({0.0f, -0.059f, -0.015f}, {0.0285f, 0.114f, 0.053f}, metallHell, griffNeig);
    // Sanft zurückgesetzter Edelstahl-Rücken unter dem Biberschwanz (bündig mit Griffschalen)
    metall({0.0f, -0.012f, -0.041f}, {0.0225f, 0.022f, 0.018f}, metallMittel, drehungX(-0.22f));
    // Abgeschrägter Edelstahl-Magwell-Kragen am unteren Griffende (wie auf dem Foto!)
    metall({0.0f, -0.114f, -0.0265f}, {0.0320f, 0.0110f, 0.0585f}, metallHell, griffNeig);

    // Volle schwarze texturierte Wrap-Around-Griffschalen (reichen bis oben an den Rahmen & hinten über den Rücken!)
    b.polymer({0.0f, -0.056f, -0.019f}, {0.0352f, 0.104f, 0.0465f}, 0x1A1C20, griffNeig);
    // Ergonomische hintere Handballen-Ausbuchtung (breiter zum Griffboden wie im Referenzfoto!)
    b.polymer({0.0f, -0.072f, -0.042f}, {0.0335f, 0.074f, 0.014f}, 0x1A1C20, drehungX(0.11f));
    b.teil({0.0f, -0.058f, -0.040f}, {0.0310f, 0.098f, 0.015f}, 0x1A1C20, griffNeig, InstanzArt::WaffenPolymer,
           Form::Zylinder); // gerundeter schwarzer Wrap-Around-Rücken
    // Typisches diagonales Band + rundes Emblem-Medaillon + Griffschraube auf den Griffschalen
    b.polymer({0.0f, -0.058f, -0.019f}, {0.0364f, 0.013f, 0.045f}, 0x26292F, griffNeig * drehungX(-0.48f),
              Form::Quader);
    b.zylinderX({0.0f, -0.056f, -0.018f}, 0.0180f, 0.0370f, 0x22252A, InstanzArt::WaffenPolymer);
    b.zylinderX({0.0f, -0.088f, -0.040f}, 0.0052f, 0.0362f, STIFT, InstanzArt::WaffenBlank); // Griffschraube

    if (griff == "griffband") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.021f * static_cast<float>(i), -0.010f - 0.0045f * static_cast<float>(i)},
                      {0.0382f, 0.0105f, 0.0560f}, 0x8F7F5E, griffNeig);
        }
        b.polymer({-0.0155f, -0.003f, -0.014f}, {0.0045f, 0.010f, 0.028f}, 0x8F7F5E);
    } else if (griff == "griff_schnellziel") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.021f * static_cast<float>(i), -0.010f - 0.0045f * static_cast<float>(i)},
                      {0.0382f, 0.0095f, 0.0560f}, 0xC83A28, griffNeig);
        }
        b.polymer({-0.0155f, -0.003f, -0.014f}, {0.0045f, 0.009f, 0.028f}, 0xC83A28);
    } else if (griff == "griff_ergonomisch") {
        b.polymer({0.0f, -0.059f, -0.042f}, {0.0348f, 0.092f, 0.015f}, GUMMI, griffNeig);
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.038f - 0.022f * static_cast<float>(i), 0.012f - 0.0046f * static_cast<float>(i)},
                      {0.026f, 0.0065f, 0.006f}, GUMMI, griffNeig);
        }
    }

    // --- Magazin (7 Standard, 10 erweitert, 5 kompakt) --------------------------
    const float tief = haltung.magazinTief;
    const Vec3 magVersatz{0.0f, -0.17f * tief, -0.036f * tief};
    const std::size_t vorMagazin = modell.quader.size();
    if (tief > 0.01f) {
        b.stahl(Vec3{0.0f, -0.070f, -0.017f} + magVersatz, {0.024f, 0.104f, 0.043f}, DUNKEL, griffNeig);
    }
    if (t.form(Slot::Magazin) == "magazin_erweitert") {
        b.stahl(Vec3{0.0f, -0.138f, -0.032f} + magVersatz, {0.026f, 0.044f, 0.046f}, DUNKEL, griffNeig);
        b.stahl(Vec3{0.0f, -0.161f, -0.037f} + magVersatz, {0.032f, 0.010f, 0.053f}, STAHL, griffNeig);
    } else if (t.form(Slot::Magazin) == "magazin_kompakt") {
        b.stahl(Vec3{0.0f, -0.120f, -0.027f} + magVersatz, {0.028f, 0.005f, 0.048f}, DUNKEL, griffNeig);
    } else {
        // Flache schwarze Desert-Eagle-Bodenplatte direkt unter dem Edelstahl-Magwell
        b.stahl(Vec3{0.0f, -0.121f, -0.027f} + magVersatz, {0.030f, 0.0065f, 0.051f}, DUNKEL, griffNeig);
    }
    if (haltung.magazinWeg) modell.quader.resize(vorMagazin);

    // --- Mündung & Anschlagschaft -----------------------------------------------
    const std::string& muendung = t.form(Slot::Muendung);
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, deagle::LAUF_Y, laufEnde}, deagle::GROESSE));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        modell.muendung = {0.0f, deagle::LAUF_Y, laufEnde + 0.005f};
    }
    if (t.form(Slot::Schaft) == "anschlagschaft" && haltung.schaftSichtbar) {
        b.stahl({0.0f, -0.054f, -0.062f}, {0.026f, 0.032f, 0.032f}, DUNKEL);
        b.zylinderZ({0.013f, -0.054f, -0.162f}, 0.009f, 0.20f, STAHL);
        b.zylinderZ({-0.013f, -0.054f, -0.162f}, 0.009f, 0.20f, STAHL);
        b.polymer({0.0f, -0.064f, -0.264f}, {0.036f, 0.095f, 0.022f}, GUMMI);
    }

    // --- Optik (auf der festen Laufschiene!) oder schräges Kampfvisier ----------
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        const float yVis = 0.0385f;
        const float kimmeZ = -0.032f - schlittenHub;
        const float kornZ = laufEnde - 0.0095f;
        // Abgeschrägtes schwarzes Kampf-Kimmenvisier (Sockel + zwei Flanken + Rampen)
        b.stahl({0.0f, yVis + 0.0018f, kimmeZ + 0.002f}, {0.021f, 0.0036f, 0.014f}, DUNKEL, Mat4{}, Form::Quader);
        for (float seite : {-1.0f, 1.0f}) {
            b.stahl({seite * 0.0074f, yVis + 0.0068f, kimmeZ}, {0.0058f, 0.0095f, 0.0085f}, DUNKEL, Mat4{},
                    Form::Quader);
            b.keil({seite * 0.0074f, yVis + 0.0068f, kimmeZ + 0.0075f}, {0.0056f, 0.0092f, 0.0075f}, DUNKEL,
                   drehungY(PI)); // schräge Frontrampe der Kimme
            b.teil({seite * 0.0074f, yVis + 0.0072f, kimmeZ - 0.0049f}, {0.0023f, 0.0023f, 0.0012f}, 0xE8ECEF, Mat4{},
                   InstanzArt::Leuchtend);
        }
        // Schräges schwarzes Rampenkorn vorn an der Mündung + leuchtender Orange-Punkt (bündig auf Laufblock)
        b.stahl({0.0f, yVis + 0.0020f, kornZ}, {0.0044f, 0.0156f, 0.0085f}, DUNKEL, Mat4{}, Form::Quader);
        b.keil({0.0f, yVis + 0.0046f, kornZ + 0.0068f}, {0.0042f, 0.0086f, 0.0065f}, DUNKEL, drehungY(PI));
        b.teil({0.0f, yVis + 0.0074f, kornZ - 0.0050f}, {0.0026f, 0.0026f, 0.0015f}, 0xFF6B2B, Mat4{},
               InstanzArt::Leuchtend);
        modell.visierHoehe = yVis + 0.0074f;
    } else {
        b.setze(versetze(M4_OPTIK, deagle::OPTIK, (optik == "rotpunkt_mini" || optik == "optik_mikro") ? 1.05f : 0.84f));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- Munitionsmarke, Seitenschiene, Anhänger --------------------------------
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, deagle::MARKE, deagle::GROESSE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    b.setze(versetze(M4_SEITE, deagle::SEITE, 0.82f, drehungZ(-0.5f * PI)));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, deagle::ANHAENGER, 0.9f));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- Beidhändige Pistolen-Hände ---------------------------------------------
    if (haltung.haende) {
        const Mat4 pDreh = drehungX(0.21f);
        b.polymer({0.004f, -0.060f, -0.022f}, {0.048f, 0.072f, 0.056f}, HANDSCHUH, pDreh);
        b.polymer({0.027f, -0.058f, -0.014f}, {0.007f, 0.050f, 0.024f}, KNOECHEL, pDreh);
        const float handTief = haltung.handTief >= 0.0f ? haltung.handTief : tief;
        Vec3 handWeg = Vec3{0.010f, -0.155f, -0.036f} * handTief;
        if (haltung.handSpannen > 0.0f) {
            handWeg = mische(handWeg, Vec3{0.022f, 0.112f, -0.044f - schlittenHub}, haltung.handSpannen);
        }
        b.polymer(Vec3{-0.028f, -0.062f, -0.002f} + handWeg, {0.032f, 0.068f, 0.060f}, HANDSCHUH, pDreh);
        b.polymer(Vec3{-0.044f, -0.060f, 0.006f} + handWeg, {0.006f, 0.046f, 0.026f}, KNOECHEL, pDreh);
        const Vec3 links = Vec3{-0.022f, -0.070f, -0.006f} + Vec3{0.02f, -0.10f, -0.04f} * tief + handWeg;
        zeichneSpielerUnterarm(b, links + Vec3{-0.060f, -0.080f, -0.185f}, drehungY(0.35f) * drehungX(-0.45f), 0.32f, 0.058f,
                               true);
        zeichneSpielerUnterarm(b, {0.062f, -0.145f, -0.195f}, drehungY(-0.32f) * drehungX(-0.45f), 0.32f, 0.058f, false);
    }
}

Vec3 slotAnkerDeagle(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.076f, 0.112f};
    case Slot::Muendung: return {0.0f, deagle::LAUF_Y, 0.215f};
    case Slot::Lauf: return {0.0f, 0.048f, 0.165f};
    case Slot::Magazin: return {0.0f, -0.135f, -0.030f};
    case Slot::Munition: return {-0.018f, -0.002f, 0.088f};
    case Slot::Schaft: return {0.0f, -0.058f, -0.145f};
    case Slot::Griff: return {0.0f, -0.074f, -0.020f};
    case Slot::Seitenschiene: return {0.0f, -0.030f, 0.125f};
    case Slot::Abzug: return {0.0f, -0.024f, 0.032f};
    case Slot::UmbauKit: return {0.0f, 0.052f, 0.045f};
    case Slot::Kosmetik: return {0.0f, 0.016f, 0.115f};
    case Slot::Anhaenger: return deagle::ANHAENGER + Vec3{-0.004f, 0.048f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
