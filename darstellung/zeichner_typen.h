// Grundlegende Szenen- und Licht-Datentypen für darstellung/ (ohne <raylib.h> oder OpenGL-Header).
// Herausgelöst aus darstellung/zeichner.h, damit szenenbild.h, effekte.h und die reinen Szenen-Dateien
// nicht überall <raylib.h> mit hereinziehen.
#pragma once

#include "darstellung/farbe.h"
#include "darstellung/formen.h"
#include "kern/mathe.h"

namespace milly {

// Kurzer Lichtblitz von Mündungsfeuer oder Explosion (M5b, Entscheidung 10).
inline constexpr int MAX_LICHTER = 8;
struct PunktLicht {
    Vec3 ort;
    float farbe[3] = {1.0f, 0.7f, 0.3f}; // linear, darf > 1 sein
    float radius = 8.0f;
};

// Dynamische Gegner-/Mitspieler-Taschenlampe im Stromausfall (bis zu 6 Spotlights im Shader).
inline constexpr int MAX_GEGNER_LAMPEN = 6;
struct GegnerLampe {
    Vec3 ort;
    Vec3 richtung{0.0f, 0.0f, 1.0f};
    float weite = 24.0f;
    float staerke = 2.6f;
    float farbe[3] = {1.0f, 0.92f, 0.76f}; // linear
    float randCos = 0.86f;                 // cos(Aussenwinkel) des Lichtkegels
};

// Volumetrischer Taschenlampen-Lichtkegel im Stromausfall (1 instanzierter Draw-Call).
inline constexpr int MAX_LICHT_KEGEL = 32;
struct LichtKegel {
    float lage[16] = {}; // bringt Einheitskegel (z = 0..1, Radius 1) in die Welt
    float farbe[4] = {}; // rgb = lineare Lichtfarbe, a = Deckkraft/Staerke
};
LichtKegel macheLichtKegel(Vec3 ort, Vec3 richtung, float laenge, float endRadius, const float farbe[3], float staerke);

// Besondere Wirkungen für ein Bild (Attachments und Lichtblitze).
struct BildEffekte {
    bool waermebild = false;      // graues Bild, warme Quader leuchten hell
    bool lampe = false;           // Taschenlampe an der Waffe (oder Not-Helmlicht im Stromausfall)
    Vec3 lampeOrt, lampeRichtung;
    float lampeStaerke = 2.6f;    // Strahlstärke (normal 2.6, Notlicht 1.55, Aufsatz im Stromausfall 4.2)
    bool erzwingeLichter = false; // Punktlichter auch bei Grafik „Niedrig“ (bildeffekte=false) zeichnen (Stromausfall/Feuer)
    int ohneSchatten = 0;         // so viele Teile am Ende der Welt-Liste werfen keinen Schatten (Laser, Effekte)
    int lichterAnzahl = 0;        // bis zu MAX_LICHTER kurze Punktlichter (M5b, Schritt 7)
    PunktLicht lichter[MAX_LICHTER];
    int gegnerLampenAnzahl = 0;   // bis zu MAX_GEGNER_LAMPEN dynamische Taschenlampen im Stromausfall
    GegnerLampe gegnerLampen[MAX_GEGNER_LAMPEN];
    int lichtKegelAnzahl = 0;     // bis zu MAX_LICHT_KEGEL volumetrische Lichtkegel im Stromausfall
    LichtKegel lichtKegel[MAX_LICHT_KEGEL];
    // Gemeinsamer Raum der Waffe für nahtlose Tarnmuster über Teil-Kanten (M5b, Schritt 10).
    bool waffenMusterWelt = false;
    Mat4 waffenInversWelt;
    bool waffenMusterNah = false;
    Mat4 waffenInversNah;
    // Animierte & reaktive Waffen-Skins:
    float skinZeit = 0.0f;   // Animationszeit in Sekunden (im Spiel deterministisch aus dem Takt, in Werkbank/Hauptmenü glatt laufend)
    float skinHitze = 0.0f;  // 0..1 Waffen-Hitze für „Überhitzt“
    float skinStufe = 0.0f;  // 0..1 Kill-Stufe für „Serien-Energie“
    float skinZielen = 0.0f; // 0..1 Zielanteil (dämpft HDR-Leuchten beim Zielen über Visier)
};

// Ein Teil in der Szene: Lage (bringt die Einheitsform an Ort und Größe), Farbe und Grundform.
struct Instanz {
    float lage[16];
    float farbe[4]; // rgb: lineare Farbwerte 0..1; a: InstanzArt
    Form form = Form::Quader;
};

// Ein weiches Teilchen (M5a, Schritt 5): Rauch, Feuer, Staub, Brandfleck.
struct WeichesTeilchen {
    float lage[16];
    float farbe[4]; // rgb: lineare Farbe; a: Dichte
    float extra[4]; // x: Leuchten, y: Aufhellen (Feuer), z: Rauschen, w: Versatz
    float zusatz[4]; // x: Kern (0 bis 0,95)
};
WeichesTeilchen macheWeich(const Mat4& lage, const float farbe[3], float dichte, float leuchten = 0.0f, float aufhellen = 0.0f,
                           float rauschen = 0.5f, float versatz = 0.0f, float kern = 0.0f);

Instanz macheInstanz(const Mat4& lage, unsigned int farbeRGB, InstanzArt art = InstanzArt::Normal, Form form = Form::Quader);
// Wie macheInstanz mit InstanzArt::Normal, aber zum Teil ausgeblendet (M5a: liegende Körper verschwinden weich).
Instanz macheInstanzAusgeblendet(const Mat4& lage, unsigned int farbeRGB, float ausblendung, Form form = Form::Quader);

struct KameraDaten {
    Vec3 auge;
    float gier = 0.0f;
    float neigung = 0.0f;
    float rolle = 0.0f;          // seitliches Kippen des Bildes
    float sichtfeldGrad = 59.0f; // senkrecht; entspricht 90 Grad waagerecht bei 16:9
};

// Senkrechtes Sichtfeld aus dem waagerechten (so stellt man es in Spielen ein).
float senkrechtesSichtfeld(float waagerechtGrad, float seitenverhaeltnis);

// Lage der Kamera als Matrix: x = rechts, y = oben, z = nach vorn.
Mat4 kameraLage(const KameraDaten& kamera);

// Licht und Himmel einer Szene (M5b, Entscheidung 9).
struct Stimmung {
    Vec3 lichtRichtung{0.55f, -0.80f, -0.40f};
    float lichtFarbe[3] = {1.00f, 0.96f, 0.88f};
    float himmelFarbe[3] = {0.34f, 0.40f, 0.48f};
    float bodenFarbe[3] = {0.16f, 0.15f, 0.13f};
    float nebelFarbe[3] = {0.52f, 0.66f, 0.82f};
    float nebelDichte = 0.006f;
    bool himmelShader = false; // true: Verlauf, Sonne und prozedurale Wolken
    float zenitFarbe[3] = {0.14f, 0.30f, 0.62f};
    float sonneFarbe[3] = {1.20f, 0.92f, 0.58f};
    float wolkenFarbe[3] = {0.92f, 0.88f, 0.82f};
    float wolkenSchatten[3] = {0.36f, 0.40f, 0.48f};
    float wolkenDeckung = 0.48f;
    float sonneStaerke = 1.0f;
};
Stimmung stimmungStandard();
Stimmung stimmungNachmittag(); // A: spaeter Nachmittag, warmes Licht, lange Schatten
Stimmung stimmungBedeckt();    // B: bedeckt und kuehl
Stimmung stimmungDaemmerung(); // C: Daemmerung mit brennenden Lampen
Stimmung stimmungStromausfall(); // Spezial-Welle Stromausfall: kaltes Mondlicht, dichter dunkler Nebel
Stimmung mischeStimmung(Stimmung a, Stimmung b, float t);

} // namespace milly
