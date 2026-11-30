#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 4. Pistole (Glock 17 Gen 4): kantig-blockiger Tenifer-Stahlschlitten mit
//    genau 7 scharfen hinteren Griffrillen, flacher Front, weißem U-Visier,
//    nahtlosem Polymer-Rahmen mit Universal-Rail, weichem Biberschwanz,
//    2 Gen-4-Rahmenstiften, Safe-Action-Abzug & konturiertem RTF4-Griff
// ---------------------------------------------------------------------------

namespace pistole {
const float LAUF_Y = 0.0198f, LAUF_ANFANG = 0.148f, GROESSE = 0.70f;
const Vec3 OPTIK{0.0f, 0.0322f, -0.004f};
const Vec3 SEITE{0.0f, -0.0185f, 0.112f};
const Vec3 MARKE{-0.0124f, 0.001f, 0.088f};
const Vec3 ANHAENGER{-0.0128f, -0.0145f, -0.022f};
} // namespace pistole

void bauePistole(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    unsigned int rahmen = 0x1D1F23, schlitten = 0x282B30;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    if (getarnt) {
        rahmen = t.farbeVon(Slot::Kosmetik, POLYMER);
        schlitten = dunkler(rahmen, 0.68f);
        b.tarne(rahmen, schlitten, t.muster());
    }
    const unsigned int schlittenDunkel = getarnt ? b.ton(schlitten, 0.86f) : 0x1E2126;
    const unsigned int rahmenTextur = getarnt ? b.ton(rahmen, 0.78f) : 0x15171A;
    const unsigned int fuge = 0x0B0C0E;
    const bool karabiner = t.form(Slot::UmbauKit) == "karabiner_kit";
    const float groesse = pistole::GROESSE;

    // --- 1) Kantiger Glock-17-Gen-4-Schlitten (fährt beim Schuss zurück) -----
    const float schlittenHub = 0.036f * haltung.verschluss;
    const Mat4 schlittenWeg = verschiebung({0.0f, 0.0f, -schlittenHub});
    const bool schlittenBewegt = haltung.verschluss > 0.0f && !karabiner;
    if (schlittenBewegt) {
        // Leicht abgekippter Lauf + blankes Auswurffenster + Schließfeder-Führungsstange
        b.zylinderZ({0.0f, pistole::LAUF_Y + 0.0012f, pistole::LAUF_ANFANG - 0.022f}, 0.0132f, 0.048f, 0x23262C,
                    InstanzArt::WaffenStahl);
        b.stahl({0.0f, 0.0235f, 0.072f}, {0.0175f, 0.012f, 0.030f}, 0x2A2E35, Mat4{}, Form::Quader);
        b.zylinderZ({0.0f, 0.0100f, pistole::LAUF_ANFANG - 0.014f}, 0.0062f, 0.030f, STIFT, InstanzArt::WaffenBlank);
        b.setze(schlittenWeg);
    }

    // Hauptkörper des Schlittens (flache Seiten, gerade Front, keine spitze Nase!)
    b.stahl({0.0f, 0.0188f, 0.053f}, {0.0256f, 0.0214f, 0.190f}, schlitten, Mat4{}, Form::Fase);
    // Flache Oberkrone + dezente 45°-Schlitten-Oberkantenfasen links/rechts
    b.stahl({0.0f, 0.0298f, 0.053f}, {0.0212f, 0.0034f, 0.188f}, schlitten, Mat4{}, Form::Fase);
    for (float seite : {-1.0f, 1.0f}) {
        b.stahl({seite * 0.0108f, 0.0285f, 0.053f}, {0.0044f, 0.0044f, 0.188f}, schlittenDunkel,
                drehungZ(seite * 0.25f * PI), Form::Quader);
    }
    // Hintere Abschlussplatte (Slide Backplate, bündig in der Rückseite)
    b.stahl({0.0f, 0.0188f, -0.0416f}, {0.0180f, 0.0185f, 0.0024f}, DUNKEL, Mat4{}, Form::Quader);
    b.teil({0.0f, 0.0185f, -0.0424f}, {0.0125f, 0.0024f, 0.0014f}, fuge, Mat4{}, InstanzArt::Normal);

    // Genau 7 scharf geschnittene hintere Gen-4-Griffrillen (vorn keine Rillen!)
    for (int i = 0; i < 7; ++i) {
        b.teil({0.0f, 0.0188f, -0.0355f + 0.0052f * static_cast<float>(i)}, {0.0262f, 0.0185f, 0.0017f}, fuge, Mat4{},
               InstanzArt::Normal);
    }

    // Auswurffenster rechts/oben mit dunklem Glock-Patronenlager-Block & Auszieherkralle
    b.teil({0.0068f, 0.0256f, 0.068f}, {0.0145f, 0.0110f, 0.035f}, fuge, Mat4{}, InstanzArt::Normal);
    b.stahl({0.0045f, 0.0266f, 0.069f}, {0.0155f, 0.0095f, 0.030f}, 0x2D3138, Mat4{}, Form::Quader);
    b.stahl({0.0128f, 0.0218f, 0.038f}, {0.0018f, 0.0044f, 0.015f}, STIFT, Mat4{}, Form::Quader);

    // Optionaler Glock-18-Feuerwahlschalter hinten links am Schlitten
    if (t.form(Slot::Abzug) == "abzug_umbau") {
        b.stahl({-0.0136f, 0.0215f, -0.035f}, {0.0032f, 0.0075f, 0.011f}, DUNKEL);
        b.stahl({-0.0148f, 0.0205f, -0.032f}, {0.0022f, 0.0045f, 0.007f}, GELB);
    }
    b.zuruecksetzen();
    modell.auswurf = {0.015f, 0.027f, 0.065f};

    // --- 2) Nahtloser Polymer-Rahmen, Dust Cover, Universal-Rail & Tang -------
    // Oberer Polymer-Rahmen + solider innerer Brücken-Kern (0 Lichtspalt zwischen Schlitten & Rahmen!)
    b.polymer({0.0f, 0.0008f, 0.0518f}, {0.0246f, 0.0145f, 0.1895f}, rahmen);
    b.teil({0.0f, 0.0078f, 0.0525f}, {0.0212f, 0.0095f, 0.1870f}, fuge, Mat4{}, InstanzArt::Normal);
    b.teil({0.0f, 0.0082f, 0.0525f}, {0.0250f, 0.0012f, 0.1885f}, fuge, Mat4{}, InstanzArt::Normal);

    // Sichtbare runde Schließfeder-Kappe vorn unter dem Lauf
    b.zylinderZ({0.0f, 0.0102f, 0.1476f}, 0.0086f, 0.0036f, STIFT, InstanzArt::WaffenBlank);

    // Front-Dust-Cover mit Universal-Rail, 1 Quernut & sanfter vorderer Schrägnase (Referenzfoto!)
    b.polymer({0.0f, -0.0045f, 0.1010f}, {0.0234f, 0.0095f, 0.0700f}, rahmen);
    b.keil({0.0f, -0.0045f, 0.1412f}, {0.0232f, 0.0095f, 0.0105f}, rahmen, drehungX(PI), InstanzArt::WaffenPolymer);
    // Seitliche Rail-Längsnuten links/rechts + einzelne Glock-Quernut unten vorn
    for (float seite : {-1.0f, 1.0f}) {
        b.teil({seite * 0.0114f, -0.0052f, 0.114f}, {0.0014f, 0.0020f, 0.056f}, fuge, Mat4{}, InstanzArt::Normal);
    }
    b.teil({0.0f, -0.0088f, 0.118f}, {0.0238f, 0.0024f, 0.0042f}, fuge, Mat4{}, InstanzArt::Normal);

    // Sanft geschwungener Gen-4-Biberschwanz (Tang) ohne jede eckige Stufe in den Griffrücken
    b.polymer({0.0f, 0.0046f, -0.0430f}, {0.0222f, 0.0058f, 0.0090f}, rahmen);
    b.zylinderX({0.0f, 0.0046f, -0.0466f}, 0.0056f, 0.0216f, rahmen, InstanzArt::WaffenPolymer);
    b.keil({0.0f, -0.0005f, -0.0435f}, {0.0216f, 0.0070f, 0.0065f}, rahmen, drehungZ(PI), InstanzArt::WaffenPolymer);
    b.polymer({0.0f, -0.0010f, -0.0285f}, {0.0228f, 0.0100f, 0.0260f}, rahmen);

    // Authentische Bedienteile & Stifte (exakt nach Gen-4-Referenzfoto)
    // Zerlegeschieber (Slide Lock) versenkt in Rahmen-Tasche + Riegel beidseitig
    b.teil({0.0f, -0.0005f, 0.063f}, {0.0252f, 0.0068f, 0.0082f}, fuge, Mat4{}, InstanzArt::Normal);
    b.stahl({0.0f, -0.0005f, 0.063f}, {0.0266f, 0.0050f, 0.0056f}, STAHL, Mat4{}, Form::Quader);
    // Zwei Rahmenstifte über dem Abzug (Verriegelungsblock-Stift oben + Abzugsstift darunter)
    b.zylinderX({0.0f, 0.0022f, 0.046f}, 0.0033f, 0.0252f, 0x3A3F47, InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, -0.0042f, 0.041f}, 0.0042f, 0.0252f, 0x3A3F47, InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, -0.0042f, 0.041f}, 0.0020f, 0.0255f, fuge, InstanzArt::Normal);
    // Schutzleiste & geriffelter Schlittenfanghebel links
    b.polymer({-0.0124f, -0.0028f, 0.006f}, {0.0022f, 0.0042f, 0.024f}, rahmen);
    b.stahl({-0.0130f, 0.0018f, 0.008f}, {0.0028f, 0.0050f, 0.016f}, STAHL, Mat4{}, Form::Quader);
    // Vergrößerter rechteckiger Gen-4-Magazinauslöser links sauber innerhalb der Griffkontur
    const float GRIFF_WINKEL = 0.34f; // ~19,5° Glock-Griffwinkel
    const Mat4 griffNeig = drehungX(GRIFF_WINKEL);
    b.polymer({-0.0126f, -0.0225f, -0.0020f}, {0.0024f, 0.0088f, 0.0068f}, DUNKEL, griffNeig);
    for (int i = 0; i < 3; ++i) {
        b.teil({-0.0136f, -0.0225f, -0.0038f + 0.0018f * static_cast<float>(i)}, {0.0007f, 0.0074f, 0.0008f}, fuge,
               griffNeig, InstanzArt::Normal);
    }
    // Hinterer Steuerblock-Stift oben am Griffrücken
    b.zylinderX({0.0f, -0.0165f, -0.032f}, 0.0036f, 0.0252f, 0x3A3F47, InstanzArt::WaffenBlank);

    // --- 3) Konturierter Glock-17-Gen-4-Griff (Fingerrillen, Palm Swell, RTF4) -
    // Nahtloser oberer Griff-Hals-Block (schließt Übergang Rahmen <-> Griff <-> Bügel komplett)
    b.polymer({0.0f, -0.0075f, -0.0245f}, {0.0228f, 0.0170f, 0.0230f}, rahmen, griffNeig);
    b.polymer({0.0f, -0.0115f, -0.006f}, {0.0246f, 0.0185f, 0.044f}, rahmen);
    // Haupt-Griffkörper (neigt sich mit ~19,5° sauber nach hinten)
    b.polymer({0.0f, -0.049f, -0.020f}, {0.0256f, 0.090f, 0.0435f}, rahmen, griffNeig);

    // Charakteristischer Glock-Griffrücken („Glock Hump“ / weicher Palm Swell ohne Kanten-Stufe)
    b.teil({0.0f, -0.049f, -0.0365f}, {0.0226f, 0.086f, 0.013f}, rahmen, griffNeig, InstanzArt::WaffenPolymer,
           Form::Zylinder);
    b.teil({0.0f, -0.068f, -0.0415f}, {0.0218f, 0.042f, 0.013f}, rahmen, drehungX(0.28f), InstanzArt::WaffenPolymer,
           Form::Zylinder);

    // Zwei weich eingebettete Gen-4-Fingerrillen-Stege vorn -> drei dezente ergonomische Fingermulden!
    b.zylinderX({0.0f, -0.044f, 0.0022f}, 0.0082f, 0.0226f, rahmen, InstanzArt::WaffenPolymer);
    b.zylinderX({0.0f, -0.065f, -0.0052f}, 0.0082f, 0.0226f, rahmen, InstanzArt::WaffenPolymer);
    b.zylinderX({0.0f, -0.086f, -0.0122f}, 0.0068f, 0.0226f, rahmen, InstanzArt::WaffenPolymer);

    // Bündige Gen-4-RTF-Seitenfelder (nur 0,45 mm Relief, kein abstehender Klotz!) + dezentes Rahmen-Emblemfeld
    b.polymer({0.0f, -0.052f, -0.021f}, {0.0265f, 0.066f, 0.030f}, rahmenTextur, griffNeig);
    for (int i = 0; i < 6; ++i) {
        const float yOff = -0.030f - 0.0095f * static_cast<float>(i);
        const float zOff = -0.013f - 0.0034f * static_cast<float>(i);
        b.teil({0.0f, yOff, zOff}, {0.0268f, 0.0015f, 0.026f}, fuge, griffNeig, InstanzArt::Normal);
    }
    // Kleines unteres Emblem-Feld hinten auf den Griffschalen (links/rechts, wie auf dem Foto)
    b.polymer({0.0f, -0.076f, -0.0405f}, {0.0273f, 0.012f, 0.011f}, rahmen, griffNeig);

    const std::string& griff = t.form(Slot::Griff);
    if (griff == "griffband") {
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.030f - 0.0175f * f, -0.013f - 0.0062f * f}, {0.0276f, 0.0090f, 0.0455f}, 0x8F7F5E,
                      griffNeig);
        }
        // Sichtbares Band links am Rahmen, da die Hände in 1st-Person den Griff umfassen
        b.polymer({-0.0126f, -0.001f, -0.016f}, {0.0030f, 0.0085f, 0.024f}, 0x8F7F5E);
    } else if (griff == "griff_schnellziel") {
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.030f - 0.0175f * f, -0.013f - 0.0062f * f}, {0.0276f, 0.0082f, 0.0455f}, 0xC83A28,
                      griffNeig);
        }
        b.polymer({-0.0126f, -0.001f, -0.016f}, {0.0030f, 0.0080f, 0.024f}, 0xC83A28);
    } else if (griff == "griff_ergonomisch") {
        // Voluminöser Gen-4-Beavertail-Wechselrücken
        b.polymer({0.0f, -0.046f, -0.042f}, {0.0245f, 0.078f, 0.014f}, b.ton(rahmen, 0.85f), griffNeig);
        b.polymer({0.0f, 0.003f, -0.048f}, {0.0225f, 0.008f, 0.016f}, b.ton(rahmen, 0.85f));
        b.polymer({0.0f, -0.052f, 0.004f}, {0.0250f, 0.054f, 0.006f}, b.ton(rahmen, 0.78f), griffNeig);
    }

    // --- 4) Eckiger Glock-Abzugsbügel & Safe-Action-Abzug mit Sicherungszüngel
    // Kräftiger unterer Bügel (läuft sauber in den Griff) + leicht schräge eckige Front + Übergangskeil vorn
    b.polymer({0.0f, -0.0325f, 0.0390f}, {0.0136f, 0.0056f, 0.062f}, rahmen);
    b.polymer({0.0f, -0.0190f, 0.0685f}, {0.0136f, 0.0285f, 0.0062f}, rahmen, drehungX(0.08f));
    b.keil({0.0f, -0.0075f, 0.0730f}, {0.0138f, 0.0085f, 0.0110f}, rahmen, drehungX(PI), InstanzArt::WaffenPolymer);

    // Gebogener Glock-Abzug + vorstehendes mittiges Safe-Action-Sicherungszüngel
    const unsigned int abzugFarbe = t.form(Slot::Abzug) == "abzug_match" ? 0xC43A2E : DUNKEL;
    b.stahl({0.0f, -0.0135f, 0.0385f}, {0.0054f, 0.0140f, 0.0056f}, abzugFarbe, drehungX(-0.20f));
    b.stahl({0.0f, -0.0220f, 0.0415f}, {0.0054f, 0.0130f, 0.0052f}, abzugFarbe, drehungX(-0.44f));
    b.stahl({0.0f, -0.0205f, 0.0430f}, {0.0024f, 0.0110f, 0.0034f},
            t.form(Slot::Abzug) == "abzug_match" ? 0xE84B3C : 0x2C3036, drehungX(-0.40f));
    if (t.form(Slot::Abzug) == "abzug_match") {
        b.zylinderX({-0.0126f, -0.0042f, 0.041f}, 0.0068f, 0.0030f, 0xC8372B);
    }

    // --- 5) Bündiges Magazin (bewegt sich exakt entlang GRIFF_WINKEL) --------
    const float tief = haltung.magazinTief;
    const Vec3 magVersatz =
        Vec3{0.0f, -0.150f * std::cos(GRIFF_WINKEL) * tief, -0.150f * std::sin(GRIFF_WINKEL) * tief};
    const std::string& magazin = t.form(Slot::Magazin);
    const std::size_t vorMagazin = modell.quader.size();
    if (tief > 0.01f) {
        b.stahl(Vec3{0.0f, -0.056f, -0.022f} + magVersatz, {0.0205f, 0.088f, 0.0355f}, DUNKEL, griffNeig);
    }
    if (magazin == "trommel") {
        // Entlang GRIFF_WINKEL nach unten verlaufender Hals-Schacht direkt in die Trommel (0 Luftspalt!)
        b.polymer(Vec3{0.0f, -0.104f, -0.039f} + magVersatz, {0.0225f, 0.032f, 0.0385f}, DUNKEL, griffNeig);
        const Vec3 m = Vec3{0.0f, -0.148f, -0.054f} + magVersatz;
        b.zylinderX(m, 0.086f, 0.044f, STAHL);
        b.zylinderX(m, 0.062f, 0.048f, DUNKEL);
        b.zylinderX(m, 0.030f, 0.052f, STAHL);
        b.zylinderX(m, 0.014f, 0.056f, STIFT, InstanzArt::WaffenBlank);
    } else if (magazin == "magazin_kompakt") {
        b.polymer(Vec3{0.0f, -0.0940f, -0.0358f} + magVersatz, {0.0255f, 0.0060f, 0.0430f}, GUMMI, griffNeig);
        b.stahl(Vec3{0.0f, -0.0985f, -0.0372f} + magVersatz, {0.0195f, 0.0036f, 0.0320f}, 0xC83A28, griffNeig);
    } else if (!magazin.empty()) {
        // 33-Schuss-Glock-Stangenmagazin entlang GRIFF_WINKEL + +2-Bodenplatte
        b.polymer(Vec3{0.0f, -0.118f, -0.0445f} + magVersatz, {0.0228f, 0.056f, 0.0395f}, DUNKEL, griffNeig);
        b.polymer(Vec3{0.0f, -0.146f, -0.0540f} + magVersatz, {0.0272f, 0.009f, 0.0460f}, 0x1B1D22, griffNeig);
    } else {
        // Exakt wie auf dem Referenzfoto: eingezogener Hals-Absatz + flache, leicht nach vorn überstehende Bodenplatte
        b.polymer(Vec3{0.0f, -0.0928f, -0.0355f} + magVersatz, {0.0222f, 0.0055f, 0.0385f}, 0x141619, griffNeig);
        b.polymer(Vec3{0.0f, -0.0982f, -0.0365f} + magVersatz, {0.0266f, 0.0076f, 0.0450f}, 0x1B1D22, griffNeig);
    }
    if (haltung.magazinWeg) modell.quader.resize(vorMagazin);

    // --- 6) Lauf (standardmäßig nur ~1,5 mm bündige Mündung wie Foto!) ----------
    const std::string& lauf = t.form(Slot::Lauf);
    const std::string& muendung = t.form(Slot::Muendung);
    float laufEnde = pistole::LAUF_ANFANG;
    if (lauf == "lauf_lang") {
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.018f}, 0.0142f, 0.040f, 0x262930);
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.036f}, 0.0154f, 0.007f, DUNKEL);
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.039f}, 0.0102f, 0.003f, fuge, InstanzArt::Normal);
        laufEnde += 0.038f;
    } else if (lauf == "lauf_carbon") {
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.008f}, 0.0142f, 0.018f, 0x22252A);
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.015f}, 0.0152f, 0.004f, STIFT,
                    InstanzArt::WaffenBlank);
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.017f}, 0.0102f, 0.003f, fuge, InstanzArt::Normal);
        laufEnde += 0.016f;
    } else if (lauf == "lauf_schwer") {
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.014f}, 0.0180f, 0.032f, STAHL);
        b.teil({0.0f, pistole::LAUF_Y + 0.0092f, pistole::LAUF_ANFANG + 0.019f}, {0.0058f, 0.0020f, 0.009f}, fuge,
               Mat4{}, InstanzArt::Normal);
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.030f}, 0.0102f, 0.003f, fuge, InstanzArt::Normal);
        laufEnde += 0.029f;
    } else if (!muendung.empty() && !karabiner) {
        // Kurzer Gewindelauf-Überstand, damit Schalldämpfer/Kompensator sauber am Lauf sitzen
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.004f}, 0.0142f, 0.014f, 0x262930);
        laufEnde += 0.008f;
    } else {
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG - 0.0005f}, 0.0138f, 0.0045f, 0x23262C);
        b.zylinderZ({0.0f, pistole::LAUF_Y, pistole::LAUF_ANFANG + 0.0015f}, 0.0100f, 0.0025f, fuge, InstanzArt::Normal);
    }

    // --- 7) Karabiner-Kit -----------------------------------------------------
    float schieneY = 0.0322f, visierZ = -0.031f, kornZ = 0.1375f;
    if (karabiner) {
        const unsigned int karabinerFarbe = getarnt ? rahmen : POLYMER;
        b.polymer({0.0f, 0.007f, 0.058f}, {0.048f, 0.080f, 0.300f}, karabinerFarbe);
        b.polymer({0.0f, 0.010f, 0.288f}, {0.044f, 0.048f, 0.160f}, karabinerFarbe);
        for (int i = 0; i < 3; ++i) {
            b.teil({-0.0225f, 0.010f, 0.243f + 0.042f * static_cast<float>(i)}, {0.002f, 0.010f, 0.024f}, fuge, Mat4{},
                   InstanzArt::Normal);
            b.teil({0.0225f, 0.010f, 0.243f + 0.042f * static_cast<float>(i)}, {0.002f, 0.010f, 0.024f}, fuge, Mat4{},
                   InstanzArt::Normal);
        }
        b.stahl({0.0f, 0.052f, 0.120f}, {0.022f, 0.010f, 0.400f}, DUNKEL);
        zeichneSchienenKerben(b, 0.0575f, -0.06f, 0.30f, 0.018f);
        b.zylinderZ({0.0f, pistole::LAUF_Y, 0.388f}, 0.015f, 0.044f, STAHL);
        laufEnde = 0.408f;
        schieneY = 0.059f;
        visierZ = -0.070f;
        kornZ = 0.310f;
        if (haltung.schaftSichtbar) {
            b.zylinderZ({0.0f, -0.010f, -0.17f}, 0.016f, 0.16f, DUNKEL);
            b.polymer({0.0f, -0.030f, -0.26f}, {0.032f, 0.100f, 0.022f}, GUMMI);
        }
    }

    // --- 8) Mündung (2 mm Gewinde-Überlappung -> 0 Spalt!) -------------------
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, pistole::LAUF_Y, laufEnde - 0.002f}, groesse));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        modell.muendung = {0.0f, pistole::LAUF_Y, laufEnde + 0.004f};
    }

    // --- 9) Anschlagschaft (Adapterblock direkt im unteren Griffrücken) -------
    if (t.form(Slot::Schaft) == "anschlagschaft" && haltung.schaftSichtbar) {
        b.stahl({0.0f, -0.068f, -0.049f}, {0.022f, 0.026f, 0.024f}, DUNKEL);
        b.zylinderZ({0.011f, -0.068f, -0.148f}, 0.0075f, 0.190f, STAHL);
        b.zylinderZ({-0.011f, -0.068f, -0.148f}, 0.0075f, 0.190f, STAHL);
        b.polymer({0.0f, -0.072f, -0.244f}, {0.034f, 0.088f, 0.020f}, GUMMI);
    }

    // --- 10) Optik (MOS) oder flaches Glock-Visier mit weißem U-Rahmen --------
    const std::string& optik = t.form(Slot::Optik);
    if (schlittenBewegt) b.setze(schlittenWeg);
    if (optik.empty()) {
        // Flache Glock-Polymer-Kimme mit weißem U-Profil (bündig im Schlitten verankert!)
        b.stahl({0.0f, schieneY - 0.0002f, visierZ}, {0.0185f, 0.0026f, 0.0075f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({-0.0062f, schieneY + 0.0022f, visierZ}, {0.0052f, 0.0052f, 0.0068f}, DUNKEL, Mat4{}, Form::Fase);
        b.stahl({0.0062f, schieneY + 0.0022f, visierZ}, {0.0052f, 0.0052f, 0.0068f}, DUNKEL, Mat4{}, Form::Fase);
        // Weißes U-Profil auf der Rückseite der Kimme (links, rechts, Bodenbalken)
        b.teil({-0.0052f, schieneY + 0.0028f, visierZ - 0.0035f}, {0.0014f, 0.0032f, 0.0009f}, 0xE8ECEF, Mat4{},
               InstanzArt::Leuchtend);
        b.teil({0.0052f, schieneY + 0.0028f, visierZ - 0.0035f}, {0.0014f, 0.0032f, 0.0009f}, 0xE8ECEF, Mat4{},
               InstanzArt::Leuchtend);
        b.teil({0.0f, schieneY + 0.0013f, visierZ - 0.0035f}, {0.0118f, 0.0011f, 0.0009f}, 0xE8ECEF, Mat4{},
               InstanzArt::Leuchtend);
        // Flaches Glock-Korn mit Rampe vorn (tief im Schlitten verankert -> 0 Luftspalt!) und weißem Punkt
        b.stahl({0.0f, schieneY + 0.0014f, kornZ}, {0.0036f, 0.0060f, 0.0066f}, DUNKEL, Mat4{}, Form::Quader);
        b.keil({0.0f, schieneY + 0.0014f, kornZ + 0.0044f}, {0.0035f, 0.0058f, 0.0030f}, DUNKEL, drehungY(PI));
        b.teil({0.0f, schieneY + 0.0031f, kornZ - 0.0035f}, {0.0020f, 0.0020f, 0.0010f}, 0xE8ECEF, Mat4{},
               InstanzArt::Leuchtend);
        modell.visierHoehe = schieneY + 0.0032f;
        b.zuruecksetzen();
    } else {
        if (!karabiner) {
            // Flache MOS-Adapterplatte bündig auf der Schlitten-Oberseite
            b.stahl({0.0f, 0.0320f, pistole::OPTIK.z - 0.002f}, {0.0235f, 0.0024f, 0.042f}, DUNKEL, Mat4{},
                    Form::Quader);
        }
        b.setze((schlittenBewegt ? schlittenWeg : Mat4{}) *
                versetze(M4_OPTIK, {0.0f, schieneY, karabiner ? 0.0f : pistole::OPTIK.z},
                         optik == "rotpunkt_mini" || !karabiner ? 1.0f : 0.9f));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- 11) Munitionsmarke, Seitenschiene (bündig an Rail-Klemmbrücke), Anhänger
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, pistole::MARKE, groesse));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    if (modell.hatSeitenschiene) {
        // Schienen-Klemmbrücke direkt unter dem Dust Cover bzw. Karabiner-Handschutz (0 Luftspalt!)
        b.stahl({0.0f, karabiner ? -0.0155f : -0.0110f, karabiner ? 0.290f : 0.112f}, {0.0195f, 0.0065f, 0.034f},
                DUNKEL);
    }
    b.setze(versetze(M4_SEITE, karabiner ? Vec3{0.0f, -0.0205f, 0.29f} : pistole::SEITE, 0.8f, drehungZ(-0.5f * PI)));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, pistole::ANHAENGER, 0.9f));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    // --- 12) Hände: beidhändig am 19,5°-Glock-Griff --------------------------
    if (haltung.haende) {
        const Mat4 pDreh = griffNeig;
        b.polymer({0.004f, -0.049f, -0.026f}, {0.044f, 0.068f, 0.052f}, HANDSCHUH, pDreh);
        b.polymer({0.025f, -0.047f, -0.018f}, {0.007f, 0.048f, 0.022f}, KNOECHEL, pDreh);
        const float handTief = haltung.handTief >= 0.0f ? haltung.handTief : tief;
        Vec3 handWeg = Vec3{0.010f, -0.142f * std::cos(GRIFF_WINKEL), -0.142f * std::sin(GRIFF_WINKEL)} * handTief;
        if (haltung.handSpannen > 0.0f) {
            const Vec3 aufSchlitten = Vec3{0.020f, 0.098f, -0.024f - schlittenHub};
            handWeg = mische(handWeg, aufSchlitten, haltung.handSpannen);
        }
        b.polymer(Vec3{-0.026f, -0.052f, -0.004f} + handWeg, {0.030f, 0.064f, 0.056f}, HANDSCHUH, pDreh);
        b.polymer(Vec3{-0.041f, -0.050f, 0.004f} + handWeg, {0.006f, 0.044f, 0.024f}, KNOECHEL, pDreh);
        const Vec3 links =
            Vec3{-0.020f, -0.060f, -0.008f} + Vec3{0.02f, -0.095f, -0.042f} * tief + handWeg;
        zeichneSpielerUnterarm(b, links + Vec3{-0.060f, -0.080f, -0.180f}, drehungY(0.35f) * drehungX(-0.45f), 0.32f,
                               0.058f, true);
        zeichneSpielerUnterarm(b, {0.060f, -0.135f, -0.195f}, drehungY(-0.32f) * drehungX(-0.45f), 0.32f, 0.058f,
                               false);
    }
}

Vec3 slotAnkerPistole(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.056f, -0.004f};
    case Slot::Muendung: return {0.0f, pistole::LAUF_Y, 0.168f};
    case Slot::Lauf: return {0.0f, 0.038f, 0.132f};
    case Slot::Magazin: return {0.0f, -0.115f, -0.042f};
    case Slot::Munition: return {-0.014f, 0.001f, 0.088f};
    case Slot::Schaft: return {0.0f, -0.070f, -0.140f};
    case Slot::Griff: return {0.0f, -0.062f, -0.024f};
    case Slot::Seitenschiene: return {0.0f, -0.024f, 0.112f};
    case Slot::Abzug: return {0.0f, -0.022f, 0.040f};
    case Slot::UmbauKit: return {0.0f, 0.042f, 0.056f};
    case Slot::Kosmetik: return {0.0f, 0.014f, 0.075f};
    case Slot::Anhaenger: return pistole::ANHAENGER + Vec3{-0.004f, 0.044f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
