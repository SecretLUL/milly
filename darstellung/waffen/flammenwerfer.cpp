#include "darstellung/waffen/bauer.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 17. M2 Flammenwerfer (US M2-2 Handstück / „Wand“):
//     Exakt nach Ammars Referenzbild als Handstück ohne schwebenden Rucksack:
//     - Hinterer Schlauch-Kupplungsstutzen & blanke Ventil-Hülse
//     - Großer Sechskant-/Flanschring & olivgrünes hinteres Ventilgehäuse
//     - Schwarzer geriffelter Sicherheitsgriff mit vorderem Druckhebel (Grip Safety)
//     - Langes schlankes Stahl-Brennstoffrohr (mit lauf_kurz / lauf_lang skalierbar)
//     - Olivgrünes vorderes Abzugsgehäuse mit schrägem Pistolengriff, offenem
//       Abzugsbügel, gebogenem Abzug und markanter roter Sicherung
//     - Dicker Flanschkragen, zylindrische Zündkammer und konischer Zündtrichter
//       mit doppeltem Kranz dunkler Belüftungslöcher vorn
//     Alle 41 Skins laufen sauber über b.tarne(...) + b.ton(...), ohne leuchtenden Tank.
// ---------------------------------------------------------------------------

namespace flw {
constexpr float ROHR_Y = 0.020f; // Achse des Brennstoffrohrs & der Zünddüse (80 cm Länge, 20.8 cm Höhe)
constexpr unsigned int OLIV_M2 = 0x5C6245;        // klassisches US-M2-Olivgrün (mit leichter Metall-Note)
constexpr unsigned int OLIV_DUNKEL = 0x424732;    // abgedunkeltes M2-Oliv (Ventilübergänge)
constexpr unsigned int DUESE_STAHL = 0x4D5043;    // hitzebeanspruchtes Oliv-Stahl an der Zünddüse
constexpr unsigned int DUESE_HELL = 0x7A7866;     // heller gebürsteter Flansch-/Kragenstahl
constexpr unsigned int MESSING_M2 = 0x9C864E;     // Messing-Kupplungsringe & Überwurfmuttern
constexpr unsigned int GRIFF_BRAUN = 0x5A4633;    // braune Fischhaut-Griffschale am Vordergriff
constexpr unsigned int ROT_SICHERUNG = 0xC82820;  // markanter roter Sicherungsknopf vor dem Abzugsbügel
constexpr unsigned int ROHR_DUNKEL = 0x1B1D21;    // tiefdunkles Stahl-Brennstoffrohr
} // namespace flw

void baueFlammenwerfer(const Teile& t, const WaffenHaltung& haltung, WaffenModell& modell) {
    Bauer b{modell};

    // --- Farb- & Skin-Setup (alle 41 Skins inkl. animierter/reaktiver Shader-Skins) ---
    unsigned int oliv = flw::OLIV_M2;
    unsigned int olivDunkel = flw::OLIV_DUNKEL;
    unsigned int dueseFarbe = flw::DUESE_STAHL;
    unsigned int dueseHell = flw::DUESE_HELL;
    unsigned int griffSchale = flw::GRIFF_BRAUN;
    const std::string& kosmetik = t.form(Slot::Kosmetik);
    if (kosmetik == "tarnfarbe") {
        oliv = t.farbeVon(Slot::Kosmetik, flw::OLIV_M2);
        olivDunkel = dunkler(oliv, 0.72f);
        b.tarne(oliv, olivDunkel, t.muster());
        dueseFarbe = b.ton(oliv, 0.86f);
        dueseHell = b.ton(oliv, 0.94f);
        griffSchale = b.ton(oliv, 0.78f);
    }

    const std::string& lauf = t.form(Slot::Lauf);
    const std::string& muendung = t.form(Slot::Muendung);
    const std::string& unterlauf = t.form(Slot::Unterlauf);
    const std::string& magazin = t.form(Slot::Magazin);
    const std::string& griff = t.form(Slot::Griff);
    const std::string& optik = t.form(Slot::Optik);
    const std::string& seite = t.form(Slot::Seitenschiene);
    const std::string& abzug = t.form(Slot::Abzug);
    const bool nachbrenner = t.form(Slot::UmbauKit) == "flamme_nachbrenner";

    float rohrDelta = 0.0f;
    if (lauf == "lauf_kurz") rohrDelta = -0.065f;
    else if (lauf == "lauf_lang") rohrDelta = 0.105f;

    const float y0 = flw::ROHR_Y;

    // --- 1. Hinterer Schlauch-Kupplungsstutzen & silberne Ventil-Hülse (z = -0.221 .. -0.120) ---
    b.zylinderZ({0.0f, y0, -0.218f}, 0.025f, 0.012f, SCHWARZ, InstanzArt::Normal);  // Schlauch-Anschlussbohrung hinten
    b.zylinderZ({0.0f, y0, -0.194f}, 0.032f, 0.052f, DUNKEL);                        // Kupplungskörper
    b.zylinderZ({0.0f, y0, -0.205f}, 0.038f, 0.012f, STAHL);                         // hinterer Kupplungsring
    b.zylinderZ({0.0f, y0, -0.184f}, 0.039f, 0.011f, STAHL);                         // vorderer Kupplungsring
    // Zwei markante Nocken-Paare oben & unten an der Kupplungsmutter (Referenzbild!)
    b.stahl({0.0f, y0, -0.205f}, {0.012f, 0.045f, 0.010f}, DUNKEL);
    b.stahl({0.0f, y0, -0.184f}, {0.012f, 0.045f, 0.010f}, DUNKEL);
    b.zylinderZ({0.0f, y0, -0.165f}, 0.034f, 0.010f, flw::MESSING_M2, InstanzArt::WaffenBlank); // Messing-Kontermutter
    // Blanke silberne Ventil-Hülse direkt vor der Kupplung (Referenzbild!)
    b.zylinderZ({0.0f, y0, -0.141f}, 0.027f, 0.044f, VERSCHLUSS, InstanzArt::WaffenBlank);

    // --- 2. Hinteres Ventilgehäuse mit großem Flanschring & Überwurfmutter (z = -0.122 .. -0.005) ---
    // Großer markanter Sechskant-/Überwurf-Kragen über dem hinteren Griff
    b.zylinderZ({0.0f, y0, -0.112f}, 0.048f, 0.016f, oliv);
    b.stahl({0.0f, y0, -0.112f}, {0.020f, 0.056f, 0.014f}, olivDunkel); // markante obere/untere Flanschnase
    b.zylinderZ({0.0f, y0, -0.098f}, 0.055f, 0.013f, flw::MESSING_M2, InstanzArt::WaffenBlank); // große Überwurfmutter
    b.zylinderZ({0.0f, y0, -0.088f}, 0.042f, 0.012f, oliv);
    // Konischer Ventilkörper zum Mittelrohr
    b.kegelstumpfZ({0.0f, y0, -0.064f}, 0.038f, 0.030f, 0.040f, oliv);
    // Vordere Sechskant-Überwurfmutter vor dem langen Stahlrohr
    b.zylinderZ({0.0f, y0, -0.036f}, 0.040f, 0.014f, flw::MESSING_M2, InstanzArt::WaffenBlank);
    b.stahl({0.0f, y0, -0.036f}, {0.016f, 0.044f, 0.012f}, STAHL);
    b.zylinderZ({0.0f, y0, -0.022f}, 0.032f, 0.016f, olivDunkel);
    b.zylinderZ({0.0f, y0, -0.010f}, 0.028f, 0.010f, DUNKEL);

    // Unterer Griff-Montageblock am hinteren Ventil (verbindet Ventilgehäuse lückenlos mit dem Sicherheitsgriff)
    b.stahl({0.0f, -0.005f, -0.095f}, {0.030f, 0.028f, 0.072f}, olivDunkel);
    b.stahl({0.0f, -0.016f, -0.102f}, {0.034f, 0.014f, 0.052f}, oliv);

    // --- 3. Hinterer schwarzer geriffelter Sicherheitsgriff mit vorderem Druckhebel (z = -0.143 .. -0.072) ---
    const Mat4 heckNeig = drehungX(0.18f);
    // Schwarzer Griffkörper (fest im oberen Montageblock verankert, Boden exakt bei y = -0.146)
    b.polymer({0.0f, -0.081f, -0.114f}, {0.032f, 0.128f, 0.044f}, GUMMI, heckNeig);
    // Vertikale Riffelung links und rechts (typisch M2-2 Sicherheitsgriff!)
    for (float sx : {-1.0f, 1.0f}) {
        for (int r = -1; r <= 1; ++r) {
            const float rz = -0.114f + static_cast<float>(r) * 0.0115f;
            b.polymer({sx * 0.0168f, -0.081f, rz}, {0.0030f, 0.108f, 0.0055f}, DUNKEL, heckNeig, Form::Quader);
        }
    }
    // Breite gerundete Griff-Bodenkappe
    b.polymer({0.0f, -0.142f, -0.125f}, {0.036f, 0.010f, 0.048f}, DUNKEL, heckNeig);

    // Vorderer Druckhebel (Grip Safety) mit oberem Gelenk, welliger Vorderkante & unterem Anschlaghaken
    b.stahl({0.0f, -0.020f, -0.078f}, {0.016f, 0.018f, 0.024f}, DUNKEL); // Gelenkblock am Ventil
    b.zylinderX({0.0f, -0.022f, -0.074f}, 0.006f, 0.020f, STIFT, InstanzArt::WaffenBlank); // Gelenkachse
    b.stahl({0.0f, -0.082f, -0.082f}, {0.011f, 0.118f, 0.010f}, DUNKEL, heckNeig); // Haupthebel
    // Drei griffige Finger-Nocken vorn am Druckhebel (exakt wie im Referenzbild)
    for (int i = 0; i < 3; ++i) {
        const float f = static_cast<float>(i);
        b.stahl({0.0f, -0.048f - 0.026f * f, -0.070f - 0.0048f * f}, {0.010f, 0.010f, 0.007f}, STAHL, heckNeig);
    }
    // Unterer Quer-Riegel & kleiner Fußhaken (verbindet den Druckhebel fest mit dem Griffboden -> 0 schwebende Teile!)
    b.stahl({0.0f, -0.130f, -0.104f}, {0.010f, 0.008f, 0.036f}, DUNKEL, heckNeig);
    b.stahl({0.0f, -0.140f, -0.090f}, {0.0124f, 0.014f, 0.010f}, STAHL, heckNeig);

    // --- 4. Langes schlankes Stahl-Brennstoffrohr (z = -0.008 .. +0.209 + rohrDelta) ---
    const float rohrStart = -0.008f;
    const float rohrEnde = 0.209f + rohrDelta;
    const float rohrLaenge = rohrEnde - rohrStart;
    const float rohrMitte = 0.5f * (rohrStart + rohrEnde);
    b.zylinderZ({0.0f, y0, rohrMitte}, 0.024f, rohrLaenge, flw::ROHR_DUNKEL);

    // Bei Langrohr-Brennlanze: zusätzlicher belüfteter Schutzkragen & Verstärkungsringe auf dem langen Rohr
    if (lauf == "lauf_lang") {
        b.zylinderZ({0.0f, y0, rohrMitte + 0.025f}, 0.034f, 0.115f, oliv);
        b.zylinderZ({0.0f, y0, rohrMitte - 0.032f}, 0.037f, 0.012f, STAHL);
        b.zylinderZ({0.0f, y0, rohrMitte + 0.082f}, 0.037f, 0.012f, STAHL);
    }

    // --- 5. Optionales Magazin-Attachment (Zusatztank / Leichtbau-Druckregler, NICHT leuchtend, voll skinnable!) ---
    if (magazin == "tank_erweitert") {
        // Kompakter Hochdruck-Zusatztank rechts am Brennstoffrohr, mit 2 festen Rohrschellen angedockt
        const float tz = rohrMitte - 0.015f;
        for (float dz : {-0.042f, 0.042f}) {
            b.zylinderZ({0.0f, y0, tz + dz}, 0.031f, 0.012f, DUNKEL); // Schelle am Hauptrohr
            b.stahl({0.024f, y0, tz + dz}, {0.048f, 0.014f, 0.011f}, STAHL); // Verbindungssteg
            b.zylinderZ({0.048f, y0, tz + dz}, 0.056f, 0.012f, DUNKEL); // Haltering um Zusatztank
        }
        b.zylinderZ({0.048f, y0, tz}, 0.052f, 0.132f, oliv);
        b.kegelstumpfZ({0.048f, y0, tz + 0.072f}, 0.052f, 0.028f, 0.016f, olivDunkel);
        b.kegelstumpfZ({0.048f, y0, tz - 0.072f}, 0.028f, 0.052f, 0.016f, olivDunkel);
        b.zylinderZ({0.048f, y0, tz - 0.084f}, 0.018f, 0.014f, flw::MESSING_M2, InstanzArt::WaffenBlank); // Druckventil
        b.zylinderY({0.048f, y0 + 0.029f, tz - 0.040f}, 0.015f, 0.010f, STAHL); // Manometer-Gehäuse
        b.zylinderY({0.048f, y0 + 0.0345f, tz - 0.040f}, 0.011f, 0.002f, VERSCHLUSS, InstanzArt::WaffenBlank);
    } else if (magazin == "tank_leicht") {
        // Kompakter Leichtbau-Druckregler mit geripptem Messing-Handrad hinten am Ventil
        b.zylinderZ({0.0f, y0, -0.172f}, 0.044f, 0.024f, oliv);
        b.zylinderZ({0.0f, y0, -0.172f}, 0.047f, 0.006f, flw::MESSING_M2, InstanzArt::WaffenBlank);
        b.zylinderY({0.0f, y0 + 0.026f, -0.172f}, 0.016f, 0.010f, DUNKEL);
        b.zylinderY({0.0f, y0 + 0.032f, -0.172f}, 0.022f, 0.005f, STIFT, InstanzArt::WaffenBlank);
    }

    // --- 6. Vorderes olivgrünes Abzugs- & Ventilgehäuse (z = +0.207 .. +0.383 + rohrDelta) ---
    const float recStart = 0.207f + rohrDelta;
    // Oberes zylindrisches Ventilrohr (markanter runder Rücken im Referenzbild)
    b.zylinderZ({0.0f, y0, recStart + 0.088f}, 0.038f, 0.178f, oliv);
    // Flacher Anschluss-Bund hinten am Receiver (Übergang zum dünnen Stahlrohr)
    b.zylinderZ({0.0f, y0, recStart + 0.005f}, 0.033f, 0.014f, DUNKEL);
    // Massiver unterer Receiver-/Abzugskasten (etwas schmaler als das runde Oberrohr -> saubere Fase, kein Z-Fight!)
    b.stahl({0.0f, -0.008f, recStart + 0.068f}, {0.036f, 0.044f, 0.132f}, oliv);
    // Vorderer abgesetzter Ventilblock bis zur Zünddüse (trägt die rote Sicherung unten!)
    b.stahl({0.0f, 0.001f, recStart + 0.150f}, {0.032f, 0.030f, 0.044f}, olivDunkel);
    // Seitliche Gehäuseschrauben / Ventilstifte
    b.zylinderX({0.0f, 0.002f, recStart + 0.040f}, 0.007f, 0.040f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderX({0.0f, -0.012f, recStart + 0.112f}, 0.006f, 0.040f, STIFT, InstanzArt::WaffenBlank);

    // --- 7. Vorderer Pistolengriff (oliv + braune Griffschalen, Neigung ~21°, Boden bei y = -0.146) ---
    const float fGriffZ = recStart + 0.036f; // +0.243 + rohrDelta
    const Mat4 frontNeig = drehungX(0.36f);
    // Übergangs-Hals unter dem Receiver
    b.stahl({0.0f, -0.034f, fGriffZ + 0.014f}, {0.034f, 0.022f, 0.056f}, oliv);
    // Haupt-Pistolengriffkörper
    const float gBreite = griff == "griff_ergonomisch" ? 0.038f : 0.032f;
    const float gTiefe = griff == "griff_ergonomisch" ? 0.050f : 0.045f;
    b.polymer({0.0f, -0.088f, fGriffZ - 0.006f}, {gBreite, 0.122f, gTiefe}, oliv, frontNeig);
    // Eingelassene Griffschalen links und rechts (stolz um 1.8 mm abgesetzt -> kein Z-Fighting!)
    b.polymer({0.0f, -0.088f, fGriffZ - 0.006f}, {gBreite + 0.0036f, 0.092f, gTiefe - 0.014f}, griffSchale, frontNeig);
    // Griffboden-Kappe
    b.polymer({0.0f, -0.143f, fGriffZ - 0.026f}, {gBreite + 0.003f, 0.010f, gTiefe + 0.003f}, olivDunkel, frontNeig);

    // Griff-Attachments (Griffband / Schnellziel-Tape / Ergonomische Fingerrillen)
    if (griff == "griffband") {
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.062f - 0.024f * f, fGriffZ + 0.004f - 0.009f * f},
                      {gBreite + 0.007f, 0.012f, gTiefe + 0.005f}, 0x8F7F5E, frontNeig);
        }
        // Zweites Band am hinteren Sicherheitsgriff (auch in 1st-Person sichtbar!)
        b.polymer({0.0f, -0.068f, -0.112f}, {0.038f, 0.016f, 0.049f}, 0x8F7F5E, heckNeig);
    } else if (griff == "griff_schnellziel") {
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.062f - 0.024f * f, fGriffZ + 0.004f - 0.009f * f},
                      {gBreite + 0.007f, 0.010f, gTiefe + 0.005f}, 0xC83A28, frontNeig);
        }
        b.polymer({0.0f, -0.068f, -0.112f}, {0.038f, 0.014f, 0.049f}, 0xC83A28, heckNeig);
    } else if (griff == "griff_ergonomisch") {
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.066f - 0.021f * f, fGriffZ + 0.026f - 0.0075f * f},
                      {gBreite - 0.004f, 0.009f, 0.008f}, GUMMI, frontNeig);
        }
    }

    // --- 8. Offener Abzugsbügel, gebogener Abzug & rote Sicherung (z = +0.260 .. +0.368 + rohrDelta) ---
    // Unterer Bügelsteg (schließt hinten satt in den Vordergriff und vorn an den aufsteigenden Steg an)
    b.stahl({0.0f, -0.066f, recStart + 0.098f}, {0.0125f, 0.0065f, 0.090f}, olivDunkel);
    // Vorderer vertikaler Bügelsteg (0.8 mm schmaler als Untersteg -> garantiert 0 Z-Fight!)
    b.stahl({0.0f, -0.044f, recStart + 0.141f}, {0.0115f, 0.046f, 0.0065f}, olivDunkel, drehungX(0.10f));
    // Gebogener Abzug (hängt sauber aus dem Receiver in den Bügel)
    const unsigned int abzugF = abzug == "abzug_match" ? 0xD8A238 : STIFT;
    b.stahl({0.0f, -0.041f, recStart + 0.108f}, {0.0055f, 0.028f, 0.0075f}, abzugF, drehungX(-0.26f));
    if (abzug == "abzug_match") {
        // Schnellzünder-Ventilstange links am Receiver (sichtbares Match-Abzug-Upgrade)
        b.stahl({-0.0205f, -0.012f, recStart + 0.118f}, {0.005f, 0.008f, 0.044f}, 0xD8A238);
        b.zylinderX({-0.0215f, -0.012f, recStart + 0.136f}, 0.009f, 0.005f, STIFT, InstanzArt::WaffenBlank);
    }
    // Markante ROTE Sicherung direkt vor dem Abzugsbügel unter dem Receiver (Referenzbild!)
    b.polymer({0.0f, -0.019f, recStart + 0.156f}, {0.015f, 0.010f, 0.020f}, flw::ROT_SICHERUNG);

    // --- 9. Markante M2-Zünddüse: Flanschkragen + Zündkammer + konischer Trichter mit Belüftungslöchern ---
    const float dueseStart = recStart + 0.174f; // +0.381 + rohrDelta
    // Konischer Hals vom Receiver zum großen Flanschring
    b.kegelstumpfZ({0.0f, y0, dueseStart + 0.010f}, 0.038f, 0.078f, 0.022f, dueseHell);
    // Dicker vorderer Flanschkragen (Ø 8.4 cm -> ragt bis y = +0.062 oben, ikonisches Profil!)
    b.zylinderZ({0.0f, y0, dueseStart + 0.025f}, 0.084f, 0.018f, dueseHell);
    b.zylinderZ({0.0f, y0, dueseStart + 0.036f}, 0.077f, 0.008f, olivDunkel);
    // Zylindrische Zündkammer (Ø 7.4 cm, Länge 6.4 cm)
    b.zylinderZ({0.0f, y0, dueseStart + 0.068f}, 0.074f, 0.064f, oliv);
    // Gerippter Übergangs-Bundring vor dem Trichter (mit 2 feinen Rillen, Ø 7.8 cm)
    b.zylinderZ({0.0f, y0, dueseStart + 0.102f}, 0.078f, 0.011f, DUNKEL);
    b.zylinderZ({0.0f, y0, dueseStart + 0.111f}, 0.0755f, 0.007f, dueseFarbe);

    // Vorderer konischer Zündtrichter (Kegelstumpf Ø 7.4 -> 5.2 cm, Länge 8.8 cm, endet bei +0.579 + rohrDelta)
    const float trichterStart = dueseStart + 0.112f;
    const float trichterLaenge = 0.086f;
    const float dueseEnde = trichterStart + trichterLaenge; // +0.579 + rohrDelta
    b.kegelstumpfZ({0.0f, y0, trichterStart + 0.5f * trichterLaenge}, 0.0735f, 0.052f, trichterLaenge, dueseFarbe);

    // Umlaufender Doppelkranz dunkler Belüftungs-/Zündlöcher am Trichter (exakt wie auf Ammars Foto!)
    for (int reihe = 0; reihe < 2; ++reihe) {
        const float zLoch = trichterStart + (reihe == 0 ? 0.012f : 0.026f);
        const float tAnteil = (zLoch - trichterStart) / trichterLaenge;
        const float rKonus = 0.5f * (0.0735f + (0.052f - 0.0735f) * tAnteil);
        const float lochD = reihe == 0 ? 0.0082f : 0.0066f;
        const float winkelOffset = reihe == 0 ? 0.0f : (PI / 8.0f);
        for (int k = 0; k < 8; ++k) {
            const float w = winkelOffset + static_cast<float>(k) * (0.25f * PI);
            const Vec3 richtung{std::cos(w), std::sin(w), 0.0f};
            const Vec3 ort{richtung.x * (rKonus - 0.001f), y0 + richtung.y * (rKonus - 0.001f), zLoch};
            const Mat4 dreh = drehungZ(w - 0.5f * PI);
            b.teil(ort, {lochD, 0.007f, lochD}, SCHWARZ, dreh, InstanzArt::Normal, Form::Zylinder);
        }
    }

    // Mündungs-Abschlusslippe & tiefe dunkle Düsenöffnung mit kleiner Messing-Zündspitze innen
    b.zylinderZ({0.0f, y0, dueseEnde - 0.003f}, 0.0545f, 0.008f, DUNKEL);
    b.zylinderZ({0.0f, y0, dueseEnde + 0.001f}, 0.042f, 0.006f, SCHWARZ, InstanzArt::Normal);
    b.zylinderZ({0.0f, y0, dueseEnde - 0.002f}, 0.014f, 0.014f, flw::MESSING_M2, InstanzArt::WaffenBlank);

    float muendungVorn = dueseEnde + 0.005f;

    // --- 10. Mündungs-Attachments (Hochdruck-Düse / Breitstrahl-Fächerdüse) ---
    if (muendung == "duese_druck") {
        // Verlängerte Hochdruck-Strahllanze mit Kühlrippen & engem Strahlkopf
        b.zylinderZ({0.0f, y0, dueseEnde + 0.008f}, 0.056f, 0.018f, STAHL); // Überwurfkragen
        b.kegelstumpfZ({0.0f, y0, dueseEnde + 0.056f}, 0.048f, 0.030f, 0.084f, dueseFarbe);
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.zylinderZ({0.0f, y0, dueseEnde + 0.032f + 0.020f * f}, 0.049f - 0.0045f * f, 0.005f, DUNKEL);
        }
        b.zylinderZ({0.0f, y0, dueseEnde + 0.099f}, 0.034f, 0.008f, flw::MESSING_M2, InstanzArt::WaffenBlank);
        b.zylinderZ({0.0f, y0, dueseEnde + 0.104f}, 0.022f, 0.004f, SCHWARZ, InstanzArt::Normal);
        muendungVorn = dueseEnde + 0.108f;
    } else if (muendung == "duese_breit") {
        // Breite horizontale Fächerdüse für flächige Napalm-Ausbreitung
        b.zylinderZ({0.0f, y0, dueseEnde + 0.009f}, 0.056f, 0.020f, STAHL);
        b.stahl({0.0f, y0, dueseEnde + 0.038f}, {0.096f, 0.044f, 0.044f}, dueseFarbe);
        b.stahl({0.0f, y0, dueseEnde + 0.062f}, {0.106f, 0.048f, 0.014f}, DUNKEL);
        b.teil({0.0f, y0, dueseEnde + 0.068f}, {0.088f, 0.024f, 0.006f}, SCHWARZ, Mat4{}, InstanzArt::Normal);
        // Zwei Leitbleche in der Fächeröffnung
        b.stahl({-0.022f, y0, dueseEnde + 0.062f}, {0.004f, 0.030f, 0.016f}, STAHL);
        b.stahl({0.022f, y0, dueseEnde + 0.062f}, {0.004f, 0.030f, 0.016f}, STAHL);
        muendungVorn = dueseEnde + 0.074f;
    }

    // --- 11. Umbau-Kit: Nachbrenner-Zündkit (Doppel-Zündkapseln & Kupfer-Speiseleitungen links/rechts) ---
    if (nachbrenner) {
        // Hinterer Verteilerblock auf dem Receiver (nimmt beide Kupfer-Speiseleitungen bei x = ±0.036 satt auf)
        b.stahl({0.0f, y0 + 0.016f, recStart + 0.145f}, {0.082f, 0.016f, 0.028f}, DUNKEL);
        for (float sx : {-1.0f, 1.0f}) {
            // Kupfer-Speiseleitung vom Receiver in die seitliche Nachbrenner-Kapsel
            b.zylinderZ({sx * 0.036f, y0 + 0.012f, dueseStart + 0.020f}, 0.008f, 0.115f, flw::MESSING_M2,
                        InstanzArt::WaffenBlank);
            // Befestigungssteg an die Zündkammer (garantiert 0 schwebende Teile!)
            b.stahl({sx * 0.036f, y0, dueseStart + 0.072f}, {0.024f, 0.016f, 0.048f}, DUNKEL);
            // Nachbrenner-Zündkapsel seitlich an der Düse
            b.zylinderZ({sx * 0.045f, y0, dueseStart + 0.104f}, 0.018f, 0.098f, STAHL);
            b.zylinderZ({sx * 0.045f, y0, dueseStart + 0.154f}, 0.014f, 0.010f, DUNKEL);
            b.zylinderZ({sx * 0.045f, y0, dueseStart + 0.160f}, 0.008f, 0.004f, 0xFF8822, InstanzArt::Leuchtend);
        }
    }

    // --- 12. Treibstoff-Mischungs-Markierung (Slot::Munition: Farbband + Schauglas) ---
    if (t.hat(Slot::Munition)) {
        const unsigned int munF = t.farbeVon(Slot::Munition, 0xE8581C);
        // Farbiges Kennband mittig auf der Zündkammer (2 mm über Ø 7.4 cm -> kein Z-Fight!)
        b.zylinderZ({0.0f, y0, dueseStart + 0.068f}, 0.0765f, 0.014f, munF, InstanzArt::WaffenPolymer);
        b.zylinderZ({0.0f, y0, dueseStart + 0.068f}, 0.0775f, 0.003f, SCHWARZ, InstanzArt::Normal);
        // Schauglas-Marke links am Receiver (sauber getrennt von Anhänger & Seitenschiene, auch in 1st-Person sichtbar!)
        b.stahl({-0.0195f, 0.002f, recStart + 0.047f}, {0.0055f, 0.015f, 0.026f}, DUNKEL);
        b.polymer({-0.0215f, 0.002f, recStart + 0.047f}, {0.0032f, 0.010f, 0.018f}, munF);
    }

    // --- 13. Visierung / Optik (sauberes flaches offenes Visier oder Klemm-Brücke über dem Receiver) ---
    const Vec3 optikAnker{0.0f, 0.066f, recStart + 0.082f};
    if (optik.empty()) {
        // Dezente, niedrige offene Flamm-Visierung direkt über der Flansch-Linie (y = +0.0685 m -> freie Sicht über Ø 8.4 cm Kragen!)
        // Hintere schmale Kimmen-Gabel auf dem Receiver (fest angedockt)
        b.stahl({0.0f, 0.048f, recStart + 0.032f}, {0.018f, 0.026f, 0.016f}, DUNKEL);
        b.stahl({-0.0075f, 0.066f, recStart + 0.032f}, {0.0040f, 0.014f, 0.010f}, DUNKEL, Mat4{}, Form::Quader);
        b.stahl({0.0075f, 0.066f, recStart + 0.032f}, {0.0040f, 0.014f, 0.010f}, DUNKEL, Mat4{}, Form::Quader);
        // Vorderes flaches Korn direkt auf dem Zünddüsen-Flanschring (z = dueseStart + 0.025)
        b.stahl({0.0f, 0.064f, dueseStart + 0.025f}, {0.012f, 0.008f, 0.012f}, DUNKEL);
        b.stahl({0.0f, 0.068f, dueseStart + 0.025f}, {0.0032f, 0.009f, 0.006f}, STAHL, Mat4{}, Form::Quader);
        b.teil({0.0f, 0.0705f, dueseStart + 0.0215f}, {0.0028f, 0.0028f, 0.0022f}, 0xFF9830, Mat4{},
               InstanzArt::Leuchtend);
        modell.visierHoehe = 0.0705f;
    } else {
        // Stabile aufgesetzte Picatinny-Brücke über dem vorderen Receiver (Oberkante y = 0.066 -> freie Sicht über Zünddüse!)
        b.stahl({0.0f, 0.047f, recStart + 0.042f}, {0.024f, 0.028f, 0.022f}, DUNKEL);
        b.stahl({0.0f, 0.047f, recStart + 0.122f}, {0.024f, 0.028f, 0.022f}, DUNKEL);
        b.stahl({0.0f, 0.061f, optikAnker.z}, {0.024f, 0.010f, 0.132f}, DUNKEL);
        zeichneSchienenKerben(b, 0.0668f, optikAnker.z - 0.056f, optikAnker.z + 0.056f, 0.020f);
        b.setze(versetze(M4_OPTIK, optikAnker));
        modell.visierHoehe = b.punkt({0.0f, zeichneOptik(b, optik), 0.0f}).y;
        b.zuruecksetzen();
    }

    // --- 14. Unterlauf-Griff (per Rohrschelle mittig am langen Stahlrohr) ---
    Vec3 linkeHand{-0.004f, -0.082f, fGriffZ - 0.004f}; // Standard: greift den vorderen Pistolengriff!
    if (!unterlauf.empty()) {
        const float uZ = rohrMitte;
        // Solide Rohrschelle + kurze Unterschiene direkt am Ø 2.4 cm Stahlrohr
        b.zylinderZ({0.0f, y0, uZ - 0.026f}, 0.032f, 0.012f, DUNKEL);
        b.zylinderZ({0.0f, y0, uZ + 0.026f}, 0.032f, 0.012f, DUNKEL);
        b.stahl({0.0f, 0.004f, uZ}, {0.020f, 0.014f, 0.088f}, DUNKEL);
        b.setze(versetze(M4_UNTERLAUF, {0.0f, 0.000f, uZ}));
        linkeHand = b.punkt(zeichneUnterlauf(b, modell, unterlauf, 0.0f, oliv));
        b.zuruecksetzen();
    }

    // --- 15. Seitenschiene (Laser / Taktik-Laser / Taschenlampe links am Receiver) ---
    modell.hatSeitenschiene = !seite.empty();
    const Vec3 seiteAnker{-0.036f, 0.006f, recStart + 0.098f};
    if (!seite.empty()) {
        b.stahl({-0.021f, 0.006f, recStart + 0.098f}, {0.010f, 0.012f, 0.064f}, DUNKEL); // Seiten-Klemmschiene
        b.setze(versetze(M4_SEITE, seiteAnker));
        modell.seitenschiene = b.punkt(zeichneSeitenschiene(b, seite));
        b.zuruecksetzen();
    } else {
        modell.seitenschiene = seiteAnker;
    }

    // --- 16. Anhänger (links hinten am vorderen Receiver auf kleiner Stahlöse) ---
    const Vec3 anhaengerAnker{-0.023f, -0.022f, recStart + 0.022f};
    if (t.hat(Slot::Anhaenger)) {
        b.stahl({-0.019f, -0.008f, recStart + 0.022f}, {0.008f, 0.010f, 0.012f}, DUNKEL);
        b.setze(versetze(M4_ANHAENGER, anhaengerAnker));
        zeichneAnhaenger(b, t.form(Slot::Anhaenger), t.farbeVon(Slot::Anhaenger, 0xD4AF37), haltung.anhaengerPendel,
                         haltung.anhaengerKipp);
        b.zuruecksetzen();
    }

    // --- 17. Hände & Unterarme (1st-Person: Rechts = Sicherheitsgriff, Links = Vordergriff / Nachladen) ---
    if (haltung.haende) {
        const Vec3 rechteHand{0.004f, -0.080f, -0.106f};
        Vec3 lHand = linkeHand;
        if (haltung.magazinTief > 0.001f) {
            // Beim Nachladen / Druckaufbau greift die linke Hand kurz ans hintere Druckventil
            lHand = mische(linkeHand, Vec3{-0.022f, 0.008f, -0.085f}, sanft(haltung.magazinTief * 1.4f));
        }
        zeichneHaendeLangwaffe(b, rechteHand, lHand);
    }

    modell.muendung = {0.0f, y0, muendungVorn};
    modell.auswurf = {0.0f, y0, -0.222f};
}

Vec3 slotAnkerFlammenwerfer(Slot slot) {
    switch (slot) {
    case Slot::Optik: return {0.0f, 0.112f, 0.289f};
    case Slot::Muendung: return {0.0f, flw::ROHR_Y, 0.579f};
    case Slot::Lauf: return {0.0f, flw::ROHR_Y, 0.100f};
    case Slot::Unterlauf: return {0.0f, -0.048f, 0.100f};
    case Slot::Magazin: return {0.048f, flw::ROHR_Y, 0.085f};
    case Slot::Munition: return {0.0f, flw::ROHR_Y, 0.449f};
    case Slot::Griff: return {0.0f, -0.118f, 0.235f};
    case Slot::Seitenschiene: return {-0.040f, 0.006f, 0.305f};
    case Slot::Abzug: return {0.0f, -0.056f, 0.315f};
    case Slot::UmbauKit: return {0.045f, flw::ROHR_Y, 0.485f};
    case Slot::Kosmetik: return {0.0f, flw::ROHR_Y, 0.320f};
    case Slot::Anhaenger: return {-0.026f, 0.012f, 0.235f};
    default: return slotAnkerSturmgewehr(slot);
    }
    return slotAnkerSturmgewehr(slot);
}

} // namespace milly
