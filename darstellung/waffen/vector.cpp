#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 14. KRISS Vector: unverwechselbares tief herabgezogenes, nach hinten
//     abgeschrägtes Super-V-Gehäuse, langes schräges Stangenmagazin, große
//     geschlossene Griff-/Abzugsbügel-Brücke, abgewinkelter Skelett-Klappschaft,
//     durchgehende Oberschiene, kurze Front-Unterschiene & kurzer Gewindelauf
// ---------------------------------------------------------------------------

namespace vecw {
const float LAUF_Y = -0.012f, LAUF_ANFANG = 0.230f; // tief liegende Laufachse (Super-V-System!)
const Vec3 OPTIK{0.0f, 0.061f, 0.030f};
const Vec3 UNTERLAUF{0.0f, -0.037f, 0.186f};
const Vec3 SEITE{-0.027f, 0.010f, 0.186f};
const Vec3 SCHAFT{0.0f, 0.028f, -0.108f};
const Vec3 GRIFF{0.0f, -0.030f, -0.072f};
const Vec3 ABZUG{0.0f, 0.002f, -0.024f};
const Vec3 MARKE{-0.024f, -0.018f, 0.092f};
const Vec3 ANHAENGER{-0.024f, 0.026f, -0.092f};
} // namespace vecw

void baueVector(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    const bool getarnt = kosmetik == "tarnfarbe";
    unsigned int kunststoff = 0x22252A, gehaeuse = 0x191B1F;
    if (getarnt) {
        kunststoff = t.farbeVon(Slot::Kosmetik, POLYMER);
        gehaeuse = dunkler(kunststoff, 0.72f);
        b.tarne(kunststoff, gehaeuse, t.muster());
    }
    const unsigned int kunststoffHell = getarnt ? b.ton(kunststoff, 0.88f) : 0x2B2F37;
    const unsigned int fuge = getarnt ? SCHWARZ : 0x111316;
    const bool kaliber = !t.form(Slot::UmbauKit).empty();

    // Helfer: versenkte KRISS-Gehäuse-Stifte / Hohlnieten (Referenzbild!)
    auto gehaeusePin = [&](float y, float z, float aussenD, float innenD, bool hohl) {
        b.zylinderX({0.0f, y, z}, aussenD, 0.0442f, fuge, InstanzArt::Normal);
        b.zylinderX({0.0f, y, z}, innenD, 0.0454f, hohl ? VERSCHLUSS : STIFT, InstanzArt::WaffenBlank);
        if (hohl) {
            b.zylinderX({0.0f, y, z}, innenD * 0.48f, 0.0462f, SCHWARZ, InstanzArt::Normal);
        }
    };

    // --- 1) Schlanker durchlaufender Oberbau & vorderer Lauf-Block --------------
    // Hinterer schlanker Oberbau über Griff & Abzug (z = -0.106 .. +0.014)
    b.polymer({0.0f, 0.0385f, -0.046f}, {0.042f, 0.033f, 0.120f}, kunststoff);
    // Mittlerer Oberbau mit Feuerwahl-Markierungen & Auswurffenster (z = +0.010 .. +0.130)
    b.polymer({0.0f, 0.0335f, 0.070f}, {0.043f, 0.043f, 0.120f}, kunststoff);
    // Vorderer Lauf-/Handschutz-Block (z = +0.126 .. +0.230, tief bis unter die Laufachse!)
    b.polymer({0.0f, 0.0135f, 0.178f}, {0.043f, 0.083f, 0.104f}, kunststoff);
    // Feine seitliche Spritzguss-/Trennnaht zwischen Upper & Lower Receiver (nur wo beide Gehäuse aneinanderliegen!)
    b.teil({0.0f, 0.012f, 0.120f}, {0.0440f, 0.0018f, 0.216f}, fuge, Mat4{}, InstanzArt::Normal);

    // Durchgehende Picatinny-Oberschiene mit scharfen Kerben (-0.102 .. +0.226)
    b.stahl({0.0f, 0.0575f, 0.062f}, {0.023f, 0.0065f, 0.328f}, DUNKEL);
    for (float z = -0.096f; z <= 0.221f; z += 0.0125f) {
        b.stahl({0.0f, 0.0616f, z}, {0.020f, 0.0032f, 0.0065f}, 0x2B2F36, Mat4{}, Form::Quader);
    }

    // Kurze untere Picatinny-Schiene direkt vor dem Magazinschacht unter dem Frontblock!
    b.stahl({0.0f, -0.0315f, 0.181f}, {0.023f, 0.0075f, 0.086f}, DUNKEL);
    for (float z = 0.143f; z <= 0.219f; z += 0.0125f) {
        b.stahl({0.0f, -0.0362f, z}, {0.020f, 0.0030f, 0.0062f}, 0x2B2F36, Mat4{}, Form::Quader);
    }

    // Auswurffenster rechts (+X) mit vertieftem Rahmen & beweglichem Verschluss
    modell.auswurf = {0.026f, 0.031f, 0.093f};
    b.polymer({0.0218f, 0.031f, 0.093f}, {0.0024f, 0.032f, 0.054f}, gehaeuse, Mat4{}, Form::Quader);
    b.teil({0.0222f, 0.031f, 0.093f}, {0.0026f, 0.026f, 0.048f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    b.blank({0.0226f, 0.031f, 0.100f - 0.028f * haltung.verschluss}, {0.0022f, 0.020f, 0.026f}, VERSCHLUSS, Mat4{},
            Form::Quader);

    // Beidseitige Sicherungs-/Feuerwahlhebel & charakteristische ROTE Feuerwahl-Markierungen!
    const bool abzugUmbau = t.form(Slot::Abzug) == "abzug_umbau";
    for (float seite : {-1.0f, 1.0f}) {
        // Hinterer Sicherungshebel über dem Griff
        b.zylinderX({seite * 0.0215f, 0.039f, -0.072f}, 0.0085f, 0.0035f, DUNKEL);
        b.stahl({seite * 0.0228f, 0.039f, -0.062f}, {0.0032f, 0.0052f, 0.020f}, DUNKEL);
        // Vorderer Feuerwahlhebel hinter dem Auswurffenster
        b.zylinderX({seite * 0.0220f, 0.040f, 0.044f}, 0.0088f, 0.0036f, abzugUmbau ? GELB : DUNKEL);
        b.stahl({seite * 0.0230f, 0.040f, 0.035f}, {0.0034f, 0.0050f, 0.018f}, abzugUmbau ? GELB : DUNKEL);
        // Feine rote Feuerwahl-Punkte/-Striche (Einzel / Salve / Vollauto wie im Referenzfoto!)
        b.teil({seite * 0.0220f, 0.030f, 0.024f}, {0.0014f, 0.0022f, 0.0036f}, 0xDC2E24, Mat4{}, InstanzArt::Normal);
        b.teil({seite * 0.0220f, 0.030f, 0.030f}, {0.0014f, 0.0022f, 0.0036f}, 0xDC2E24, Mat4{}, InstanzArt::Normal);
        for (int d = 0; d < 3; ++d) {
            b.teil({seite * 0.0220f, 0.022f, 0.034f + 0.0052f * static_cast<float>(d)}, {0.0014f, 0.0022f, 0.0036f},
                   0xDC2E24, Mat4{}, InstanzArt::Normal);
        }
        b.teil({seite * 0.0220f, 0.022f, 0.050f}, {0.0014f, 0.0020f, 0.0020f}, 0xD8DCE0, Mat4{}, InstanzArt::Normal);
    }

    // Linker klappbarer Spannhebel in Führungsschiene (-X)
    b.teil({-0.0220f, 0.020f, 0.114f}, {0.0018f, 0.0085f, 0.068f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
    const Vec3 spannhebel{-0.0285f, 0.020f, 0.136f - 0.048f * haltung.spannhebel};
    b.stahl(spannhebel, {0.012f, 0.0085f, 0.028f}, DUNKEL);
    b.zylinderY(spannhebel + Vec3{-0.004f, 0.0f, 0.010f}, 0.0065f, 0.010f, STAHL);

    // --- 2) Ikonischer tiefer, markant abgeschrägter Super-V-Gehäuseblock! ------
    // Exaktes Parallelogramm mit ~23° Neigung an Vorder- & Rückkante und fast waagerechter Unterkante:
    //   Kern (z = +0.012 .. +0.088) + Hinterer Keil (-0.040 .. +0.012) + Vorderer Keil (+0.088 .. +0.140).
    b.polymer({0.0f, -0.046f, 0.050f}, {0.043f, 0.124f, 0.078f}, kunststoff, Mat4{}, Form::Quader);
    b.keil({0.0f, -0.046f, -0.014f}, {0.043f, 0.124f, 0.053f}, kunststoff, Mat4{}, InstanzArt::WaffenPolymer);
    b.keil({0.0f, -0.047f, 0.114f}, {0.043f, 0.126f, 0.053f}, kunststoff, drehungX(PI), InstanzArt::WaffenPolymer);
    // Weicher geschwungener Übergang zwischen Frontblock-Unterkante & schrägem Magazinschacht
    b.zylinderX({0.0f, -0.027f, 0.132f}, 0.018f, 0.0425f, kunststoff, InstanzArt::WaffenPolymer);
    // Ausgeformter, leicht ausgestellter Magazinschacht-Kragen unten
    const float magWinkel = 0.39f;
    const Mat4 magNeig = drehungX(magWinkel);
    b.polymer({0.0f, -0.108f, 0.064f}, {0.045f, 0.011f, 0.056f}, gehaeuse);
    // Griffrillen entlang der schrägen Vorderkante des Magazinschachts (exakt bündig auf der Keilfläche!)
    for (int i = 0; i < 8; ++i) {
        const float f = static_cast<float>(i) / 7.0f;
        b.polymer({0.0f, -0.036f - 0.068f * f, 0.1180f - 0.0280f * f}, {0.034f, 0.0038f, 0.0032f}, fuge, magNeig,
                  Form::Quader);
    }

    // Typische Seiten-Details auf dem Super-V-Gehäuse (auf beiden Seiten!):
    //  a) Dreieckiges KRISS-Emblem in der Gehäusemitte
    //  b) Langes schräges Magazinschacht-Relieffeld vorn
    //  c) Kleines schräges Typenschild-Feld hinten unten
    //  d) Quadratischer Verschlussfang-/Magazinlöse-Knopf
    for (float seite : {-1.0f, 1.0f}) {
        const float sx = seite * 0.0218f;
        const float sxTief = seite * 0.0216f;
        // Dreieckiges KRISS-Emblem (nach unten zeigendes Dreieck + Innen-V)
        b.polymer({sx, -0.025f, 0.037f}, {0.0018f, 0.0038f, 0.028f}, fuge, Mat4{}, Form::Quader);
        b.strebe({sx, -0.025f, 0.024f}, {sx, -0.054f, 0.034f}, 0.0018f, 0.0038f, fuge, InstanzArt::WaffenPolymer);
        b.strebe({sx, -0.025f, 0.050f}, {sx, -0.054f, 0.034f}, 0.0018f, 0.0038f, fuge, InstanzArt::WaffenPolymer);
        b.polymer({sxTief, -0.034f, 0.037f}, {0.0015f, 0.0024f, 0.015f}, kunststoffHell, Mat4{}, Form::Quader);
        b.strebe({sxTief, -0.034f, 0.030f}, {sxTief, -0.047f, 0.035f}, 0.0015f, 0.0024f, kunststoffHell,
                 InstanzArt::WaffenPolymer);
        b.strebe({sxTief, -0.034f, 0.044f}, {sxTief, -0.047f, 0.035f}, 0.0015f, 0.0024f, kunststoffHell,
                 InstanzArt::WaffenPolymer);

        // Schräges schmales Relieffeld am Magazinschacht (Referenzfoto!)
        b.polymer({sx, -0.068f, 0.079f}, {0.0022f, 0.062f, 0.018f}, fuge, magNeig, Form::Quader);
        b.polymer({seite * 0.0222f, -0.068f, 0.079f}, {0.0020f, 0.056f, 0.013f}, kunststoffHell, magNeig,
                  Form::Fase);
        // Kleines schräges Prägefeld hinten unten am Super-V-Block
        b.polymer({sx, -0.074f, -0.006f}, {0.0018f, 0.036f, 0.011f}, fuge, magNeig, Form::Quader);
        b.polymer({seite * 0.0221f, -0.074f, -0.006f}, {0.0016f, 0.031f, 0.0075f}, kunststoffHell, magNeig,
                  Form::Quader);
        // Quadratischer Verschlussfang / Magazinlöser
        b.stahl({seite * 0.0228f, -0.011f, 0.070f}, {0.0038f, 0.010f, 0.010f}, DUNKEL);
    }

    // Charakteristische runde Gehäuse-Schrauben & Hohl-Stifte (exakt nach Referenzbild!)
    gehaeusePin(0.032f, 0.150f, 0.0125f, 0.0052f, false); // Front oben
    gehaeusePin(-0.005f, 0.150f, 0.0130f, 0.0068f, true); // Front Mitte-unten (silberner Hohlring!)
    gehaeusePin(-0.008f, 0.204f, 0.0130f, 0.0068f, true); // Front ganz vorn (silberner Hohlring!)
    gehaeusePin(-0.018f, 0.122f, 0.0110f, 0.0048f, false); // Magazinschacht-Kehle
    gehaeusePin(-0.044f, 0.056f, 0.0118f, 0.0052f, false); // Super-V Zentrum
    gehaeusePin(-0.098f, 0.016f, 0.0120f, 0.0054f, false); // Super-V unten Mitte
    gehaeusePin(-0.096f, -0.038f, 0.0125f, 0.0058f, false); // Super-V Ecke unten hinten
    gehaeusePin(0.034f, 0.008f, 0.0115f, 0.0050f, false);  // Obergehäuse über Abzug

    if (kaliber) {
        b.stahl({0.0f, -0.042f, 0.056f}, {0.0476f, 0.016f, 0.088f}, BRONZE, magNeig);
    }

    // --- 3) Tiefsitzender, ergonomisch geneigter Pistolengriff & große Brücke ---
    const Mat4 griffNeig = drehungX(0.38f);
    const std::string& griff = t.form(Slot::Griff);
    const bool ergoGriff = griff == "griff_ergonomisch";
    b.polymer({0.0f, -0.021f, -0.071f}, {ergoGriff ? 0.039f : 0.034f, 0.106f, ergoGriff ? 0.048f : 0.043f},
              kunststoff, griffNeig);
    // Feine dunkle Griff-Strukturfelder seitlich & hinten
    b.polymer({0.0f, -0.028f, -0.073f}, {ergoGriff ? 0.0415f : 0.0365f, 0.068f, 0.028f},
              getarnt ? b.ton(kunststoff, 0.80f) : GUMMI, griffNeig);
    b.polymer({0.0f, -0.068f, -0.090f}, {0.036f, 0.009f, 0.045f}, GUMMI, griffNeig); // Griffboden
    if (griff == "griffband") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.006f - 0.022f * static_cast<float>(i), -0.064f - 0.0085f * static_cast<float>(i)},
                      {0.0385f, 0.011f, 0.0485f}, 0x8F7F5E, griffNeig);
        }
        b.polymer({-0.0218f, 0.026f, -0.072f}, {0.005f, 0.016f, 0.038f}, 0x8F7F5E);
    } else if (griff == "griff_schnellziel") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.006f - 0.022f * static_cast<float>(i), -0.064f - 0.0085f * static_cast<float>(i)},
                      {0.0388f, 0.009f, 0.0485f}, 0xC83A28, griffNeig);
        }
        b.polymer({-0.0218f, 0.026f, -0.072f}, {0.005f, 0.015f, 0.038f}, 0xC83A28);
    }

    // Große geschlossene Handguard-/Abzugsbügel-Brücke vom Griffboden nach vorn zum Super-V-Gehäuse!
    b.zylinderX({0.0f, -0.068f, -0.088f}, 0.015f, 0.032f, kunststoff, InstanzArt::WaffenPolymer);
    b.strebe({0.0f, -0.068f, -0.088f}, {0.0f, -0.100f, -0.036f}, 0.030f, 0.014f, kunststoff,
             InstanzArt::WaffenPolymer);
    b.zylinderX({0.0f, -0.098f, -0.040f}, 0.018f, 0.038f, kunststoff, InstanzArt::WaffenPolymer);
    // Innerer Abzugsbügel + gekrümmter Abzug direkt unter dem Oberbau (beide Enden tief eingebettet!)
    b.strebe({0.0f, -0.008f, -0.058f}, {0.0f, -0.022f, -0.022f}, 0.014f, 0.006f, kunststoff,
             InstanzArt::WaffenPolymer);
    b.strebe({0.0f, -0.022f, -0.022f}, {0.0f, -0.010f, 0.010f}, 0.014f, 0.006f, kunststoff,
             InstanzArt::WaffenPolymer);
    b.zylinderX({0.0f, -0.022f, -0.022f}, 0.0065f, 0.014f, kunststoff, InstanzArt::WaffenPolymer);
    const bool matchAbzug = t.form(Slot::Abzug) == "abzug_match";
    b.stahl({0.0f, 0.010f, -0.024f}, {0.006f, 0.028f, 0.007f}, matchAbzug ? 0xC43A2E : DUNKEL, drehungX(-0.24f));
    if (matchAbzug) {
        b.zylinderX({-0.0222f, 0.028f, -0.024f}, 0.010f, 0.0035f, 0xC8372B);
    }

    // --- 4) Kurzer tief liegender Lauf mit Mündungsgewinde (fluchtet mit Super-V) ---
    const std::string& lauf = t.form(Slot::Lauf);
    float laufLaenge = 0.024f, laufDicke = 0.0175f;
    if (lauf == "lauf_kurz") laufLaenge = 0.010f;
    else if (lauf == "lauf_carbon") laufLaenge = 0.044f;
    else if (lauf == "lauf_lang") laufLaenge = 0.185f;
    else if (lauf == "lauf_schwer") {
        laufLaenge = 0.040f;
        laufDicke = 0.025f;
    }
    const float laufEnde = vecw::LAUF_ANFANG + laufLaenge;
    b.zylinderZ({0.0f, vecw::LAUF_Y, vecw::LAUF_ANFANG + 0.5f * laufLaenge}, laufDicke, laufLaenge + 0.004f, DUNKEL);
    if (lauf == "lauf_lang") {
        // Eckiger KRISS-CRB-Laufmantel
        b.stahl({0.0f, vecw::LAUF_Y, vecw::LAUF_ANFANG + 0.084f}, {0.034f, 0.034f, 0.156f}, gehaeuse);
    } else if (lauf == "lauf_carbon") {
        b.zylinderZ({0.0f, vecw::LAUF_Y, vecw::LAUF_ANFANG + 0.022f}, laufDicke + 0.003f, 0.032f, 0x262930);
    }
    const std::string& muendung = t.form(Slot::Muendung);
    if (!muendung.empty()) {
        b.setze(versetze({0.0f, 0.010f, laufEnde}, {0.0f, vecw::LAUF_Y, laufEnde}));
        modell.muendung = b.punkt({0.0f, 0.010f, zeichneMuendung(b, muendung, laufEnde)});
        b.zuruecksetzen();
    } else {
        // Charakteristische kurze KRISS-Vector-Mündung mit gerändelter Gewindeschutzkappe (Referenzbild!)
        b.zylinderZ({0.0f, vecw::LAUF_Y, laufEnde + 0.002f}, laufDicke + 0.0025f, 0.005f, STAHL);
        b.zylinderZ({0.0f, vecw::LAUF_Y, laufEnde + 0.012f}, 0.0220f, 0.017f, 0x1A1C20);
        b.zylinderZ({0.0f, vecw::LAUF_Y, laufEnde + 0.008f}, 0.0226f, 0.0024f, fuge, InstanzArt::Normal);
        b.zylinderZ({0.0f, vecw::LAUF_Y, laufEnde + 0.015f}, 0.0226f, 0.0024f, fuge, InstanzArt::Normal);
        b.zylinderZ({0.0f, vecw::LAUF_Y, laufEnde + 0.021f}, 0.0115f, 0.003f, SCHWARZ, InstanzArt::Normal);
        modell.muendung = {0.0f, vecw::LAUF_Y, laufEnde + 0.024f};
    }

    // --- 5) Auffälliger abgewinkelter KRISS-Klapp-/Skelett-Schaft (Referenzbild!) ---
    if (haltung.schaftSichtbar) {
        const std::string& schaft = t.form(Slot::Schaft);
        if (schaft.empty()) {
            // Klappscharnier-Block hinten bündig am Obergehäuse
            b.polymer({0.0f, 0.039f, -0.114f}, {0.038f, 0.034f, 0.020f}, kunststoff);
            b.zylinderY({0.0f, 0.039f, -0.123f}, 0.015f, 0.036f, DUNKEL);
            b.zylinderY({0.0f, 0.039f, -0.123f}, 0.007f, 0.040f, STIFT, InstanzArt::WaffenBlank);

            // Schräg-waagerechter Skelett-Hals ab Obergehäuse-Ende bis zum markanten Knick!
            b.strebe({0.0f, 0.045f, -0.122f}, {0.0f, 0.040f, -0.158f}, 0.024f, 0.011f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.strebe({0.0f, 0.040f, -0.156f}, {0.0f, 0.040f, -0.226f}, 0.024f, 0.011f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.strebe({0.0f, 0.024f, -0.122f}, {0.0f, 0.024f, -0.184f}, 0.022f, 0.009f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.strebe({0.0f, 0.024f, -0.184f}, {0.0f, 0.035f, -0.225f}, 0.022f, 0.009f, kunststoff,
                     InstanzArt::WaffenPolymer);
            // Diagonaler Mittelsteg im Hals + fest verbundene Riemenöse darunter (null Luftspalt!)
            b.strebe({0.0f, 0.040f, -0.168f}, {0.0f, 0.025f, -0.150f}, 0.018f, 0.007f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.strebe({0.0f, 0.024f, -0.160f}, {0.0f, 0.017f, -0.164f}, 0.014f, 0.0045f, DUNKEL);
            b.strebe({0.0f, 0.017f, -0.164f}, {0.0f, 0.017f, -0.180f}, 0.014f, 0.0045f, DUNKEL);
            b.strebe({0.0f, 0.017f, -0.180f}, {0.0f, 0.024f, -0.184f}, 0.014f, 0.0045f, DUNKEL);

            // Scharfer Knick nach unten/hinten in die dreieckige Skelett-Schulterstütze!
            b.zylinderX({0.0f, 0.037f, -0.225f}, 0.014f, 0.025f, kunststoff, InstanzArt::WaffenPolymer);
            // Steile vordere Schulterstrebe vom Knick bis zur unteren Schaftkappen-Ecke (saubere runde Ecken!)
            b.strebe({0.0f, 0.037f, -0.225f}, {0.0f, 0.004f, -0.242f}, 0.026f, 0.014f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.zylinderX({0.0f, 0.004f, -0.242f}, 0.0145f, 0.026f, kunststoff, InstanzArt::WaffenPolymer);
            b.strebe({0.0f, 0.004f, -0.242f}, {0.0f, -0.074f, -0.272f}, 0.026f, 0.014f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.zylinderX({0.0f, -0.074f, -0.272f}, 0.0155f, 0.028f, kunststoff, InstanzArt::WaffenPolymer);
            // Obere & untere Rahmenstrebe des offenen Schulter-Dreiecks
            b.strebe({0.0f, 0.005f, -0.240f}, {0.0f, 0.007f, -0.304f}, 0.028f, 0.015f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.zylinderX({0.0f, 0.007f, -0.302f}, 0.015f, 0.029f, kunststoff, InstanzArt::WaffenPolymer);
            b.strebe({0.0f, -0.074f, -0.270f}, {0.0f, -0.080f, -0.310f}, 0.030f, 0.016f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.zylinderX({0.0f, -0.080f, -0.308f}, 0.016f, 0.030f, kunststoff, InstanzArt::WaffenPolymer);
            // Hintere Rahmenstütze direkt vor der Schaftkappe + zwei feine Silber-Stifte bündig im Rahmen!
            b.strebe({0.0f, 0.007f, -0.300f}, {0.0f, -0.080f, -0.308f}, 0.030f, 0.014f, kunststoff,
                     InstanzArt::WaffenPolymer);
            b.zylinderX({0.0f, -0.002f, -0.301f}, 0.0052f, 0.0315f, STIFT, InstanzArt::WaffenBlank);
            b.zylinderX({0.0f, -0.068f, -0.307f}, 0.0052f, 0.0315f, STIFT, InstanzArt::WaffenBlank);

            // Gerippte Gummi-Schaftkappe hinten (leicht geneigt wie im Referenzbild!)
            const Mat4 kappeNeig = drehungX(0.10f);
            b.polymer({0.0f, -0.036f, -0.314f}, {0.035f, 0.102f, 0.018f}, GUMMI, kappeNeig);
            for (int i = 0; i < 6; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.078f + 0.0165f * f, -0.324f + 0.0016f * f}, {0.031f, 0.0055f, 0.0045f}, SCHWARZ,
                          kappeNeig, Form::Quader);
            }
        } else {
            b.setze(versetze(M4_SCHAFT, vecw::SCHAFT));
            zeichneSchaft(b, schaft, kunststoff);
            b.zuruecksetzen();
        }
    }

    // --- 6) Optik oder kompakte KRISS Flip-Up-Visierung -------------------------
    const std::string& optik = t.form(Slot::Optik);
    if (optik.empty()) {
        // Hinteres Flip-Up-Visier (Sockel + Schutzohren + Diopter-Kimme)
        b.stahl({0.0f, 0.0645f, -0.072f}, {0.024f, 0.0065f, 0.026f}, DUNKEL);
        b.zylinderX({0.0f, 0.065f, -0.078f}, 0.006f, 0.027f, STIFT, InstanzArt::WaffenBlank);
        b.stahl({-0.0085f, 0.0745f, -0.068f}, {0.0042f, 0.0145f, 0.009f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0085f, 0.0745f, -0.068f}, {0.0042f, 0.0145f, 0.009f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({-0.0085f, 0.0765f, -0.0728f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
        b.teil({0.0085f, 0.0765f, -0.0728f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanzArt::Leuchtend);
        // Vorderes Flip-Up-Visier (Sockel + Schutzbügel + Leuchtkorn)
        b.stahl({0.0f, 0.0645f, 0.198f}, {0.024f, 0.0065f, 0.026f}, DUNKEL);
        b.zylinderX({0.0f, 0.065f, 0.204f}, 0.006f, 0.027f, STIFT, InstanzArt::WaffenBlank);
        b.stahl({-0.0082f, 0.0735f, 0.196f}, {0.0032f, 0.013f, 0.007f}, DUNKEL, drehungZ(-0.12f), Form::Quader);
        b.stahl({0.0082f, 0.0735f, 0.196f}, {0.0032f, 0.013f, 0.007f}, DUNKEL, drehungZ(0.12f), Form::Quader);
        b.stahl({0.0f, 0.0730f, 0.196f}, {0.0028f, 0.012f, 0.005f}, DUNKEL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.0780f, 0.1930f}, {0.0025f, 0.0025f, 0.0016f}, 0x52FF84, Mat4{}, InstanzArt::Leuchtend);
        modell.visierHoehe = 0.078f;
    } else {
        b.setze(versetze(M4_OPTIK, vecw::OPTIK));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- 7) Langes schräges Vector-Stangenmagazin (bündig aus dem Schacht!) -----
    const float tief = haltung.magazinTief;
    const Vec3 magRicht{0.0f, -std::cos(magWinkel), -std::sin(magWinkel)};
    const Vec3 magAustritt{0.0f, -0.104f, 0.066f};
    const Vec3 versatz = magRicht * (0.22f * tief);
    const std::string& mag = t.form(Slot::Magazin);
    if (!haltung.magazinWeg) {
        if (mag == "trommel") {
            const Vec3 turm = magAustritt + magRicht * 0.028f + versatz;
            const Vec3 trommel = magAustritt + magRicht * 0.088f + versatz;
            b.polymer(turm, {0.025f, 0.066f, 0.036f}, DUNKEL, magNeig);
            b.zylinderZ(trommel, 0.104f, 0.056f, DUNKEL);
            b.zylinderZ(trommel, 0.074f, 0.062f, STAHL);
            b.zylinderZ(trommel, 0.024f, 0.066f, STIFT, InstanzArt::WaffenBlank);
        } else if (mag == "doppelmagazin") {
            const float h = 0.158f;
            const Vec3 mitte = magAustritt + magRicht * (0.5f * h - 0.010f) + versatz;
            const Vec3 boden = magAustritt + magRicht * (h - 0.008f) + versatz;
            b.polymer(mitte + Vec3{-0.0155f, 0.0f, 0.0f}, {0.024f, h, 0.036f}, DUNKEL, magNeig);
            b.polymer(mitte + Vec3{0.0155f, -0.008f, -0.003f}, {0.024f, h, 0.036f}, STAHL, magNeig);
            b.polymer(boden + Vec3{-0.0155f, 0.0f, 0.0f}, {0.028f, 0.012f, 0.041f}, GUMMI, magNeig);
            b.polymer(boden + Vec3{0.0155f, -0.008f, -0.003f}, {0.028f, 0.012f, 0.041f}, GUMMI, magNeig);
            b.polymer(mitte, {0.060f, 0.022f, 0.042f}, 0x5A5C45, magNeig);
        } else {
            const bool lang = mag == "magazin_erweitert";
            const bool kurz = mag == "magazin_kompakt";
            const float h = lang ? 0.218f : (kurz ? 0.092f : 0.165f);
            const Vec3 mitte = magAustritt + magRicht * (0.5f * h - 0.010f) + versatz;
            const Vec3 boden = magAustritt + magRicht * (h - 0.006f) + versatz;
            b.polymer(mitte, {0.0245f, h, 0.0365f}, DUNKEL, magNeig);
            // Dezente Griffrillen vorn am Magazinkörper & Bodenplatte mit seitlicher Aussparung (Referenzbild!)
            b.polymer(mitte + Vec3{0.0f, -0.004f, 0.0185f}, {0.018f, h - 0.024f, 0.0022f}, 0x16181C, magNeig,
                      Form::Quader);
            b.polymer(boden, {0.0285f, lang ? 0.022f : 0.015f, 0.0415f}, 0x181A1E, magNeig);
            for (float seite : {-1.0f, 1.0f}) {
                b.teil(boden + Vec3{seite * 0.0144f, 0.001f, 0.001f}, {0.0012f, 0.0075f, 0.009f}, SCHWARZ, magNeig,
                       InstanzArt::Normal);
            }
        }
    }
    if (t.hat(Slot::Munition)) {
        b.setze(versetze(M4_MARKE, vecw::MARKE));
        zeichneMunitionsMarke(b, t.farbeVon(Slot::Munition, 0xC8A23C));
        b.zuruecksetzen();
    }

    // --- 8) Unterlauf (auf vorderer Unterschiene!), Seitenschiene, Anhänger & Hände ---
    b.setze(versetze(M4_UNTERLAUF, vecw::UNTERLAUF, 0.86f));
    Vec3 linkeHand = b.punkt(zeichneUnterlauf(b, modell, t.form(Slot::Unterlauf), 0.0f, kunststoff));
    if (t.form(Slot::Unterlauf).empty()) linkeHand = {-0.004f, -0.046f, 0.162f};
    b.zuruecksetzen();
    const std::string& seite = t.form(Slot::Seitenschiene);
    modell.hatSeitenschiene = !seite.empty();
    if (modell.hatSeitenschiene) {
        // Kurze linke Seitenrail am Frontblock, damit Laser/Lampe bündig sitzen
        b.stahl({-0.0235f, 0.010f, 0.186f}, {0.005f, 0.014f, 0.060f}, DUNKEL);
    }
    b.setze(versetze(M4_SEITE, vecw::SEITE));
    modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
    if (t.hat(Slot::Anhaenger)) {
        b.setze(versetze(M4_ANHAENGER, vecw::ANHAENGER));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
    }
    b.zuruecksetzen();

    if (haltung.haende) {
        Vec3 hand = linkeHand + versatz * 0.78f;
        if (haltung.handSpannen > 0.0f) {
            hand = mische(hand, spannhebel + Vec3{-0.016f, -0.004f, -0.010f}, haltung.handSpannen);
        }
        zeichneHaendeLangwaffe(b, vecw::GRIFF + Vec3{0.004f, 0.002f, 0.002f}, hand);
    }
}

Vec3 slotAnkerVector(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.110f, 0.030f};
    case Slot::Muendung: return {0.0f, vecw::LAUF_Y, 0.285f};
    case Slot::Lauf: return {0.0f, 0.012f, 0.248f};
    case Slot::Unterlauf: return {0.0f, -0.068f, 0.186f};
    case Slot::Magazin: return {0.0f, -0.175f, 0.036f};
    case Slot::Munition: return {-0.032f, -0.018f, 0.092f};
    case Slot::Schaft: return {0.0f, 0.010f, -0.255f};
    case Slot::Griff: return {0.0f, -0.055f, -0.078f};
    case Slot::Seitenschiene: return {-0.034f, 0.010f, 0.186f};
    case Slot::Abzug: return {0.0f, -0.005f, -0.024f};
    case Slot::UmbauKit: return {0.0f, -0.042f, 0.056f};
    case Slot::Kosmetik: return {0.0f, 0.018f, 0.090f};
    case Slot::Anhaenger: return vecw::ANHAENGER + Vec3{-0.004f, 0.040f, 0.0f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
