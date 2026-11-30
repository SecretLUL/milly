// Minigun (Sonderwaffe „minigun“): 6-läufige Rotary-Minigun des Juggernaut-Anzugs, des Juggernaut-Gegners und der
// Koop-Mitspieler im Anzug – überall dasselbe Modell (Ammar, Board #5). Keine WaffenKlasse: nicht in der Werkbank
// wählbar, keine Attachments, keine Skins.
//
// Diese Datei gehört der Gruppe „juggernaut“. Gebaut nach Ammars Referenzfotos (.swarm/referenz/minigun*.png,
// Classic-Army-M134-A2, 1:1-Replik, 94,5 cm) nach werkzeuge/WAFFEN_WORKFLOW.md:
//   (a) Raster:   python werkzeuge\waffe_pruefen.py --raster-vorlage minigun.png --laenge-cm 94.5 --ref-spiegeln
//   (b) Overlay:  python werkzeuge\waffe_pruefen.py minigun --referenz minigun.png --ref-spiegeln
//   (d) Abnahme:  milly.exe --pruefe-waffen minigun · waffe_pruefen.py minigun · symbole_aus_modell.py minigun
//
// Maßtabelle (Waffenraum, Meter; +Z Mündung, +Y oben, +X rechts; Laufbündel-Achse = Z-Achse, y = 0):
//   Mündung (Laufenden)        z = +0.548        Mündungsplatte   z = +0.514 .. +0.530, Ø 12.8 cm
//   Laufklammern               z = +0.465, +0.405 (dünn, nah an der Mündung) und +0.19 .. +0.24 (breites Band)
//   6 Läufe, Ø 2.1 cm, Kreis r = 4.0 cm, z = -0.06 .. +0.525  (drehen sich: Rotor ab z = -0.111)
//   Gurt-Ring (großer Ring)    z = -0.084 .. -0.060, Ø 21 cm, mit 3 Speichen am Frontflansch
//   Hauptgehäuse              z = -0.345 .. -0.097, Ø 13 cm (Spannbänder, 2 Spannverschlüsse oben links)
//   Akku unten links / Motor unten rechts (je Zylinder mit Ringen & Stirnkappen), Zuführung links, Kabel rechts
//   Rahmen (Flachstahl) oben   y = +0.115 .. +0.135, z = -0.316 .. +0.071; Tragebügel bis y = +0.200
//   Pistolengriff hinten oben  y = +0.09 .. +0.23 bei z ≈ -0.39 .. -0.35 (oben nach vorn geneigt)
//
// Bewegliches Teil: das Laufbündel (Rotor, 6 Läufe, 3 Klammern, Mündungsplatte) dreht um die Z-Achse
// (laufDrehung). Es ist an der Schnittstelle zum festen Teil drehsymmetrisch (Rotor koaxial im Frontflansch), deshalb
// bleibt die Geometrie in jeder Drehstellung sauber. Die Darstellung (darstellung/szene_ks_juggernaut.cpp) baut das
// Modell einmal und dreht nur die Teile des Laufbündels beim Zeichnen.
#include "darstellung/waffen/bauer.h"

#include <cmath>

namespace milly {

namespace mg {
constexpr unsigned int ELOX = 0x1C1E22;       // schwarz eloxiertes Aluminium (Gehäuse, Akku, Motor)
constexpr unsigned int KANTE = 0x272A30;      // Flansche, Ringe, Stirnkappen (etwas heller)
constexpr unsigned int RAHMEN = 0x202328;     // Flachstahl-Rahmen & Tragebügel
constexpr unsigned int LAUF = 0x2C3036;       // Läufe (brünierter Stahl)
constexpr unsigned int KLAMMER = 0x191B1F;    // Laufklammern & Mündungsplatte
constexpr unsigned int BOHRUNG = 0x060708;    // Laufbohrungen & Mittelloch
constexpr unsigned int GRIFF = 0x151719;      // gummierter Pistolengriff
constexpr unsigned int KABEL = 0x0F1012;
constexpr unsigned int FEUERKNOPF = 0x6E1A16; // dunkelroter Daumen-Feuerknopf oben am Griff
constexpr unsigned int LASER = 0x16181A;      // Ziel-Laser-Modul (nur Gegner)
constexpr float LAUF_KREIS = 0.043f;          // Radius, auf dem die 6 Laufachsen liegen
constexpr float LAUF_D = 0.021f;
constexpr float RING_Z = -0.072f, RING_R = 0.104f;
// Pistolengriff: Mitte und Neigung (oben nach vorn)
constexpr Vec3 GRIFF_MITTE{0.0f, 0.158f, -0.373f};
constexpr float GRIFF_NEIGUNG = 0.30f;
// Gegner-Juggernaut: Lage des Modells im Waffen-Rahmen der Figur. Die Hände der Figur greifen fest an
// (-0.02, 0.03, -0.34) und (0.06, 0.15, 0.04) (darstellung/szenenbild.cpp); so liegen Griff-Unterkante und
// Tragebügel dort, und der rote Ziel-Laser (fest bei (0, -0.095, 0.14)) tritt unter dem Laufbündel aus.
constexpr float GEGNER_GROESSE = 1.036f;
constexpr Vec3 GEGNER_VERSATZ{0.0f, -0.035f, 0.057f};
} // namespace mg

namespace {

// Quader, der radial auf einem Kreis um die Z-Achse liegt (Ring-Segmente, Speichen).
void radial(Bauer& b, float winkel, float rMitte, float zMitte, Vec3 groesse, unsigned int farbe, float neigungY = 0.0f,
            InstanzArt art = InstanzArt::WaffenStahl) {
    b.roh(drehungZ(winkel) * verschiebung({rMitte, 0.0f, zMitte}) * drehungY(neigungY) * skalierung(groesse), farbe, art,
          Form::Fase);
}

// Ring um die Z-Achse aus Segmenten (abwechselnd 0,4 mm schmaler gegen koplanare Überlappung).
void ringZ(Bauer& b, float z, float radius, float band, float dicke, int segmente, unsigned int farbe) {
    const float schritt = 2.0f * PI / static_cast<float>(segmente);
    const float bogenLaenge = radius * schritt * 1.08f;
    for (int i = 0; i < segmente; ++i) {
        const float d = (i & 1) ? dicke - 0.0004f : dicke;
        const float bd = (i & 1) ? band - 0.0004f : band;
        b.roh(drehungZ(static_cast<float>(i) * schritt) * verschiebung({radius, 0.0f, z}) *
                  skalierung({d, bogenLaenge, bd}),
              farbe, InstanzArt::WaffenStahl, Form::Fase);
    }
}

// Speiche von (r0, z0) nach (r1, z1) in der Ebene des Winkels.
void speiche(Bauer& b, float winkel, float r0, float z0, float r1, float z1, float breite, float dicke,
             unsigned int farbe) {
    const float dr = r1 - r0, dz = z1 - z0;
    const float l = std::sqrt(dr * dr + dz * dz);
    radial(b, winkel, 0.5f * (r0 + r1), 0.5f * (z0 + z1), {dicke, breite, l}, farbe, std::atan2(dr, dz));
}

// Drehung, die +Z in Richtung `richtung` zeigen lässt (für Unterarme).
Mat4 zeigeNach(Vec3 richtung) {
    const Vec3 d = normiert(richtung);
    return drehungY(std::atan2(d.x, d.z)) * drehungX(-std::asin(std::clamp(d.y, -1.0f, 1.0f)));
}

// --- Feste Teile: Gehäuse, Ring, Rahmen, Tragebügel, Griff, Akku, Motor, Zuführung, Kabel ---------------------------
void baueFesteTeile(Bauer& b) {
    using namespace mg;
    // 1. Hauptgehäuse (koaxial zum Laufbündel) mit Frontflansch, Heckdeckel und zwei Spannbändern
    b.zylinderZ({0.0f, 0.0f, -0.215f}, 0.130f, 0.230f, ELOX);    // z -0.330 .. -0.100
    b.zylinderZ({0.0f, 0.0f, -0.1055f}, 0.142f, 0.017f, KANTE);  // Frontflansch
    b.zylinderZ({0.0f, 0.0f, -0.3365f}, 0.120f, 0.017f, KANTE);  // Heckdeckel
    for (float z : {-0.285f, -0.165f}) b.zylinderZ({0.0f, 0.0f, z}, 0.1365f, 0.010f, KANTE);
    // Spannverschlüsse (oben links auf den Bändern, Referenz minigun_gehaeuse_oben.png)
    for (float z : {-0.285f, -0.165f}) {
        const float w = 2.20f; // ~126 Grad: oben links
        const Vec3 ort{std::cos(w) * 0.0705f, std::sin(w) * 0.0705f, z};
        b.blank(ort, {0.012f, 0.010f, 0.030f}, STIFT, drehungZ(w - 0.5f * PI));
        b.blank(ort + Vec3{std::cos(w) * 0.006f, std::sin(w) * 0.006f, 0.012f}, {0.008f, 0.006f, 0.016f}, VERSCHLUSS,
                drehungZ(w - 0.5f * PI));
    }

    // 2. Großer Gurt-Ring vor dem Gehäuse um den Laufansatz, mit drei Speichen am Frontflansch
    ringZ(b, RING_Z, RING_R, 0.024f, 0.008f, 24, KANTE);
    for (float w : {0.5f * PI, 3.75f, 5.67f}) speiche(b, w, 0.066f, -0.104f, 0.102f, -0.078f, 0.014f, 0.006f, KANTE);

    // 3. Rahmen aus Flachstahl über dem Gehäuse (Referenz: oben, hinten zum Griff, vorn abfallend)
    for (float x : {-0.063f, 0.063f}) {
        b.stahl({x, 0.125f, -0.1225f}, {0.013f, 0.020f, 0.387f}, RAHMEN);           // Längsholm z -0.316 .. +0.071
        b.stahl({x, 0.0985f, 0.064f}, {0.013f, 0.055f, 0.014f}, RAHMEN);           // vorn abfallend
        b.stahl({x, 0.1035f, -0.309f}, {0.013f, 0.045f, 0.014f}, RAHMEN);          // hinten abfallend
    }
    b.stahl({0.0f, 0.078f, 0.064f}, {0.140f, 0.012f, 0.012f}, RAHMEN);             // vordere Quertraverse
    b.stahl({0.0f, 0.085f, -0.309f}, {0.140f, 0.014f, 0.014f}, RAHMEN);            // hintere Quertraverse
    b.stahl({0.0f, 0.085f, -0.352f}, {0.026f, 0.016f, 0.106f}, RAHMEN);            // Griffschiene nach hinten
    for (float z : {-0.265f, -0.150f}) {                                          // Halter Rahmen -> Gehäuse
        b.stahl({0.0f, 0.1105f, z}, {0.140f, 0.010f, 0.016f}, RAHMEN);
        b.stahl({0.0f, 0.086f, z}, {0.020f, 0.044f, 0.016f}, RAHMEN);
    }

    // 4. Tragebügel: geschlossene Schlaufe in der Y-Z-Ebene, vorn auf dem Rahmen (Hand links greift oben)
    for (float z : {-0.085f, 0.035f}) b.stahl({0.0f, 0.128f, z}, {0.140f, 0.012f, 0.016f}, RAHMEN); // Fußtraversen
    for (float z : {-0.085f, 0.035f}) b.stahl({0.0f, 0.152f, z}, {0.016f, 0.042f, 0.016f}, RAHMEN); // Pfosten
    b.bogen({0.0f, 0.170f, -0.085f}, {0.0f, 0.192f, -0.085f}, {0.0f, 0.192f, -0.063f}, 0.016f, 0.016f, 4, RAHMEN);
    b.bogen({0.0f, 0.192f, 0.013f}, {0.0f, 0.192f, 0.035f}, {0.0f, 0.170f, 0.035f}, 0.016f, 0.016f, 4, RAHMEN);
    b.stahl({0.0f, 0.192f, -0.025f}, {0.016f, 0.016f, 0.080f}, RAHMEN);           // obere Griffstange

    // 5. Pistolengriff hinten oben (gummiert, Fingermulden vorn, Daumen-Feuerknopf oben)
    const Mat4 griff = verschiebung(GRIFF_MITTE) * drehungX(GRIFF_NEIGUNG);
    b.stahl({0.0f, 0.096f, -0.389f}, {0.034f, 0.012f, 0.050f}, RAHMEN);           // Griffklemme
    b.roh(griff * skalierung({0.030f, 0.140f, 0.040f}), GRIFF, InstanzArt::WaffenPolymer, Form::Fase);
    for (int i = 0; i < 3; ++i) {
        b.roh(griff * verschiebung({0.0f, -0.040f + 0.026f * static_cast<float>(i), 0.0205f}) *
                  skalierung({0.0315f, 0.009f, 0.006f}),
              GUMMI, InstanzArt::WaffenPolymer, Form::Fase);
    }
    b.roh(griff * verschiebung({0.0f, 0.064f, 0.004f}) * skalierung({0.034f, 0.016f, 0.046f}), GRIFF,
          InstanzArt::WaffenPolymer, Form::Fase);                                  // Griffkopf
    b.roh(griff * verschiebung({0.0f, 0.075f, 0.010f}) * skalierung({0.016f, 0.010f, 0.016f}), FEUERKNOPF,
          InstanzArt::Normal, Form::Zylinder);                                     // Feuerknopf
    b.roh(griff * verschiebung({0.0f, 0.030f, 0.0245f}) * skalierung({0.010f, 0.026f, 0.010f}), STIFT,
          InstanzArt::WaffenBlank, Form::Fase);                                    // Abzugshebel
    b.rohr({0.0f, 0.050f, -0.400f}, {0.0f, 0.050f, -0.338f}, 0.012f, KABEL);      // Kabelstecker-Stab hinten

    // 6. Akku unten links (Zylinder mit Stirnkappe, Ring und Mittelzapfen)
    b.zylinderZ({-0.040f, -0.076f, -0.270f}, 0.092f, 0.200f, ELOX);
    b.zylinderZ({-0.040f, -0.076f, -0.376f}, 0.086f, 0.014f, KANTE);
    b.zylinderZ({-0.040f, -0.076f, -0.386f}, 0.030f, 0.008f, STIFT, InstanzArt::WaffenBlank);
    b.zylinderZ({-0.040f, -0.076f, -0.175f}, 0.098f, 0.014f, KANTE);
    b.zylinderZ({-0.040f, -0.076f, -0.300f}, 0.096f, 0.010f, KANTE);

    // 7. Motor unten rechts (vorn mit Flansch und Kappe, hinten kleinerer Antriebszylinder)
    b.zylinderZ({0.038f, -0.084f, -0.205f}, 0.080f, 0.190f, ELOX);
    b.zylinderZ({0.038f, -0.084f, -0.125f}, 0.094f, 0.018f, KANTE);
    b.zylinderZ({0.038f, -0.084f, -0.106f}, 0.060f, 0.012f, KANTE);
    b.zylinderZ({0.038f, -0.084f, -0.335f}, 0.060f, 0.080f, ELOX);
    b.zylinderZ({0.038f, -0.084f, -0.360f}, 0.066f, 0.010f, KANTE);
    b.zylinderZ({0.038f, -0.084f, -0.378f}, 0.022f, 0.008f, STIFT, InstanzArt::WaffenBlank);

    // 8. Zuführung links (Trommel mit Deckscheibe, Gurt-Zuführschacht hinunter zum Akku) und Auswurf rechts
    b.zylinderX({-0.072f, 0.030f, -0.140f}, 0.062f, 0.040f, ELOX);
    b.zylinderX({-0.0935f, 0.030f, -0.140f}, 0.050f, 0.006f, KANTE);
    b.zylinderX({-0.0975f, 0.030f, -0.140f}, 0.014f, 0.004f, STIFT, InstanzArt::WaffenBlank);
    b.bogen({-0.085f, 0.008f, -0.142f}, {-0.106f, -0.050f, -0.165f}, {-0.072f, -0.090f, -0.215f}, 0.034f, 0.012f, 6,
            KANTE);
    b.zylinderX({0.070f, 0.025f, -0.140f}, 0.048f, 0.030f, KANTE);

    // 9. Kabel vom Motor nach hinten zum Griff (Referenz: rechte Seite)
    b.bogen({0.038f, -0.084f, -0.380f}, {0.040f, 0.010f, -0.425f}, {0.0f, 0.084f, -0.400f}, 0.008f, 0.008f, 6, KABEL,
            InstanzArt::WaffenPolymer);
}

// --- Bewegliches Laufbündel (in eigenen Koordinaten; Bauer::basis dreht es um die Z-Achse) ------------------------
void baueLaufbuendel(Bauer& b) {
    using namespace mg;
    b.zylinderZ({0.0f, 0.0f, -0.080f}, 0.118f, 0.062f, KANTE);   // Rotor (z -0.111 .. -0.049, im Frontflansch)
    b.zylinderZ({0.0f, 0.0f, -0.047f}, 0.108f, 0.008f, ELOX);    // Rotor-Stirnring
    for (int k = 0; k < 6; ++k) {
        const float w = static_cast<float>(k) * (PI / 3.0f) + PI / 6.0f;
        const float x = std::cos(w) * LAUF_KREIS, y = std::sin(w) * LAUF_KREIS;
        b.zylinderZ({x, y, 0.2325f}, LAUF_D, 0.585f, LAUF);                                 // Lauf z -0.06 .. +0.525
        b.zylinderZ({x, y, 0.537f}, 0.024f, 0.018f, LAUF);                                 // Laufende (Rohrstück)
        b.zylinderZ({x, y, 0.5455f}, 0.011f, 0.004f, BOHRUNG, InstanzArt::Normal);          // Bohrung
    }
    b.zylinderZ({0.0f, 0.0f, 0.215f}, 0.130f, 0.050f, KLAMMER);  // breite hintere Laufklammer
    for (float z : {0.405f, 0.465f}) b.zylinderZ({0.0f, 0.0f, z}, 0.128f, 0.012f, KLAMMER); // zwei vordere Klammern
    b.zylinderZ({0.0f, 0.0f, 0.522f}, 0.136f, 0.016f, KLAMMER);  // Mündungsplatte (Mündungs-Ring)
    b.zylinderZ({0.0f, 0.0f, 0.5285f}, 0.032f, 0.006f, BOHRUNG, InstanzArt::Normal); // Mittelloch
}

// --- Hände: rechts am Pistolengriff, links oben am Tragebügel ------------------------------------------------------
void baueHaende(Bauer& b) {
    using namespace mg;
    const Mat4 griff = verschiebung(GRIFF_MITTE) * drehungX(GRIFF_NEIGUNG);
    b.roh(griff * verschiebung({0.004f, -0.006f, 0.010f}) * skalierung({0.050f, 0.088f, 0.054f}), HANDSCHUH,
          InstanzArt::WaffenPolymer, Form::Fase);
    b.roh(griff * verschiebung({0.010f, -0.006f, 0.036f}) * skalierung({0.040f, 0.074f, 0.010f}), KNOECHEL,
          InstanzArt::WaffenPolymer, Form::Fase);
    b.roh(griff * verschiebung({-0.020f, 0.040f, 0.004f}) * skalierung({0.016f, 0.030f, 0.018f}), HANDSCHUH,
          InstanzArt::WaffenPolymer, Form::Fase); // Daumen auf dem Feuerknopf
    const Vec3 rHand = transformierePunkt(griff, {0.004f, -0.048f, 0.006f});
    const Vec3 rEllbogen{0.090f, 0.010f, -0.640f};
    zeichneSpielerUnterarm(b, mische(rEllbogen, rHand, 0.52f), zeigeNach(rHand - rEllbogen), 0.30f, 0.062f, false);

    const Vec3 lHand{-0.004f, 0.199f, -0.022f};
    b.polymer(lHand, {0.050f, 0.036f, 0.078f}, HANDSCHUH);
    b.polymer(lHand + Vec3{-0.026f, 0.006f, 0.012f}, {0.008f, 0.026f, 0.050f}, KNOECHEL);
    b.polymer(lHand + Vec3{0.020f, -0.020f, 0.004f}, {0.016f, 0.024f, 0.070f}, HANDSCHUH); // Finger um die Stange
    const Vec3 lEllbogen{-0.250f, 0.060f, -0.300f};
    const Vec3 lGelenk = lHand + Vec3{-0.018f, -0.012f, -0.030f};
    zeichneSpielerUnterarm(b, mische(lEllbogen, lGelenk, 0.52f), zeigeNach(lGelenk - lEllbogen), 0.32f, 0.062f, true);
}

void setzeMinigunPunkte(WaffenModell& modell) {
    modell.muendung = {0.0f, 0.0f, 0.548f};
    modell.visierHoehe = 0.20f;
    modell.hatSeitenschiene = false;
    modell.auswurf = {0.086f, 0.025f, -0.140f};
}

} // namespace

void baueMinigun(const WaffenHaltung& haltung, WaffenModell& modell, float laufDrehung) {
    modell = WaffenModell{};
    Bauer b{modell};
    baueFesteTeile(b);
    b.setze(drehungZ(laufDrehung));
    baueLaufbuendel(b);
    b.zuruecksetzen();
    if (haltung.haende) baueHaende(b);
    setzeMinigunPunkte(modell);
}

// Lage des Minigun-Modells im Waffen-Rahmen des Gegner-Juggernauts (auch von szene_ks_juggernaut.cpp benutzt).
Mat4 gegnerMinigunLage() {
    return verschiebung(mg::GEGNER_VERSATZ) * skalierung({mg::GEGNER_GROESSE, mg::GEGNER_GROESSE, mg::GEGNER_GROESSE});
}

void baueGegnerMinigunGehaeuse(std::vector<WaffenQuader>& quader) {
    // Dasselbe Modell wie beim Spieler (nur die festen Teile; das Laufbündel zeichnet zeichneGegnerMinigun drehend),
    // dazu das rote Ziel-Laser-Modul unter dem Laufbündel, das nur der Gegner trägt.
    WaffenModell modell;
    Bauer b{modell};
    baueFesteTeile(b);
    const float s = mg::GEGNER_GROESSE;
    // Laser-Austritt (0, -0.095, 0.14) im Figuren-Rahmen -> im Modellraum (0, -0.058, 0.080)
    const Vec3 laser{0.0f, (-0.095f - mg::GEGNER_VERSATZ.y) / s, (0.14f - mg::GEGNER_VERSATZ.z) / s};
    const TeilBox modul = b.stahl({0.0f, laser.y - 0.0125f, laser.z - 0.033f}, {0.026f, 0.024f, 0.070f}, mg::LASER);
    b.strebe({0.0f, modul.unten() + 0.004f, modul.hinten() + 0.004f}, {0.0f, -mg::RING_R + 0.002f, mg::RING_Z},
             0.014f, 0.008f, mg::LASER);
    const Mat4 lage = gegnerMinigunLage();
    quader.clear();
    for (WaffenQuader q : modell.quader) {
        q.lage = lage * q.lage;
        quader.push_back(q);
    }
}

} // namespace milly
