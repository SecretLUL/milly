// Figuren aus starren Einzelteilen, die per Code bewegt werden
// (PLAN.md, Abschnitt 6: „Gegner werden aus starren Einzelteilen gebaut“).
//
// Der Kern rechnet aus, wo jedes Teil gerade ist. Die Darstellung zeichnet
// die Teile nur. Später nutzt der Kern dieselben Teile als Trefferzonen.
#pragma once

#include "kern/mathe.h"

#include <array>
#include <cstdint>

namespace milly {

enum class TeilArt : std::uint8_t {
    Kopf,
    Helm,
    Brust,
    Huefte,
    OberarmLinks,
    UnterarmLinks,
    OberarmRechts,
    UnterarmRechts,
    OberschenkelLinks,
    UnterschenkelLinks,
    FussLinks,
    OberschenkelRechts,
    UnterschenkelRechts,
    FussRechts,
    Waffe,
};

inline constexpr int TEILE_PRO_FIGUR = 15;
inline constexpr float VEX_SKALA_MAX = 4.5f;
inline constexpr float VEX_BREIT_FAKTOR = 1.18f;  // spürbar breiterer Oberkörper, Schultern & Stand
inline constexpr float VEX_TIEFE_FAKTOR = 1.12f;  // wuchtigere Brust-/Hüft-Tiefe
// Virtuelle Trefferzonen-IDs für Spezial-Teile (nicht in FigurPose).
inline constexpr int TEIL_SCHILD_PLATTE = TEILE_PRO_FIGUR;         // 15: Schildträger Stahlplatte
inline constexpr int TEIL_SCHILD_FENSTER = TEILE_PRO_FIGUR + 1;    // 16: Schildträger Sichtfenster
inline constexpr int TEIL_PYRO_TANK = TEILE_PRO_FIGUR + 2;         // 17: Pyromane Kraftstofftank auf dem Rücken
inline constexpr int TEIL_TECHNIKER_DROHNE = TEILE_PRO_FIGUR + 3;  // 18: Techniker schwebende Schutz-Drohne über der Schulter
inline constexpr int TEIL_VEX_RAKETENWERFER = TEILE_PRO_FIGUR + 4; // 19: Kommandant VEX Schulter-Raketenwerfer
inline constexpr int TEIL_VEX_MODUL_LINKS = TEILE_PRO_FIGUR + 5;   // 20: Kommandant VEX linkes Energie-Modul
inline constexpr int TEIL_VEX_MODUL_RECHTS = TEILE_PRO_FIGUR + 6;  // 21: Kommandant VEX rechtes Energie-Modul
inline constexpr int TEIL_VEX_PANZERUNG = TEILE_PRO_FIGUR + 7;     // 22: Kommandant VEX absprengbare Brust-/Schulterpanzerung

struct Figur {
    Vec3 pos;               // Punkt zwischen den Füßen, auf dem Boden
    float richtung = 0.0f;  // wohin die Figur schaut (Gier, 0 = +Z)
    float laufPhase = 0.0f; // Stand im Laufzyklus; 2*PI = ein Doppelschritt
    float schrittWeite = 1.0f; // 1 = läuft, 0 = steht still
    float anschlag = 0.0f;     // 0 = Waffe vor dem Körper, 1 = im Anschlag (zielt)
    float zucken = 0.0f;       // 1 direkt nach einem Treffer, fällt schnell auf 0
    float ducken = 0.0f;       // 0 = steht, 1 = hockt (hinter Deckung, M3)
    // Statur (24.11.2026): 0 = normal, 1 = Juggernaut im Bombenschutzanzug. Die Teile werden dann breiter und
    // tiefer, der Helm schließt den ganzen Kopf ein. Weil Trefferzonen, umfallender Körper und Bild alle aus
    // berechnePose kommen, stimmen sie damit überein (Ammar: „Seine Trefferzonen sollen mit seinem Aussehen
    // übereinstimmen“). Steht nicht im Netz-Paket: Sie folgt aus dem Gegnertyp (gegnerFuelle in spielzustand.h).
    float fuelle = 0.0f;
    // Kletter-Anteil (0 = normal, 1 = klettert über eine Kante oder an einem Container hoch).
    float klettern = 0.0f;
};

struct FigurTeil {
    TeilArt art = TeilArt::Kopf;
    // Bringt einen Einheitswürfel (Kantenlänge 1, Mitte im Nullpunkt)
    // an die Stelle und in die Form dieses Teils.
    Mat4 welt;
};

using FigurPose = std::array<FigurTeil, TEILE_PRO_FIGUR>;

// Rechnet aus Position, Richtung und Laufphase die Lage aller 15 Teile aus.
FigurPose berechnePose(const Figur& figur);

// Nur fürs Aussehen (M5e, Darstellung): setzt die sechs Bein-Teile der Pose neu, so dass die Beine in die
// Richtung treten, in die die Figur wirklich läuft. vor und seit: Laufrichtung im Raum der Figur
// (vor = 1: geradeaus, vor = -1: rückwärts, seit = +1: nach links, seit = -1: nach rechts).
// Mit vor = 1 und seit = 0 kommen dieselben Beine heraus wie bei berechnePose.
// Der Spielkern ruft das nie auf: Die Trefferzonen kommen weiter allein aus berechnePose(figur).
void setzeLaufBeine(FigurPose& pose, const Figur& figur, float vor, float seit);

// Zwischenstand zwischen zwei Takten (für weiche Zwischenbilder).
Figur mische(const Figur& a, const Figur& b, float t);

// Ballistischer Schild eines Schildträgers (Breacher): Stahlplatte aus 4 Rahmenteilen um das Sichtfenster
// sowie das Glas-Sichtfenster selbst. Spielkern (Trefferzonen) und Darstellung (3D-Modell) benutzen exakt
// dieselben Quader, damit Trefferzonen und Aussehen hundertprozentig übereinstimmen.
struct SchildGeometrie {
    Mat4 rahmen;       // Orts- und Drehmatrix der Schild-Mitte (ohne Skalierung; +X links, +Y oben, +Z nach vorn)
    Mat4 platteUnten;  // Hauptplatte unter dem Sichtfenster (lässt Füße/Unterschenkel unterhalb frei)
    Mat4 platteOben;   // Oberer Rand über dem Sichtfenster
    Mat4 platteLinks;  // Linker Rahmen neben dem Sichtfenster
    Mat4 platteRechts; // Rechter Rahmen neben dem Sichtfenster
    Mat4 fenster;      // Ballistisches Glas-Sichtfenster vor dem Kopf
};

// Rechnet die exakte Lage des ballistischen Schilds aus.
// offen: 0 = Deckung frontal vor dem Körper, 1 = nach Blendgranate/Explosion weit zur Seite geöffnet.
SchildGeometrie berechneSchild(const Figur& figur, float offen = 0.0f);

// Kraftstofftank auf dem Rücken des Pyromanen (Phase 1 Boss):
// Spielkern (Trefferzone TEIL_PYRO_TANK) und Darstellung (3D-Tank-Modell) nutzen exakt dieselbe Geometrie.
struct PyroTankGeometrie {
    Mat4 rahmen; // Orts- und Drehmatrix der Tank-Mitte (ohne Skalierung; +X links, +Y oben, +Z nach vorn)
    Mat4 quader; // Treffer-Quader (Einheitswürfel -> Tank-OBB auf dem Rücken)
    Vec3 mitte;  // Weltmitte des Tanks (für Explosion & Qualm-VFX)
};
PyroTankGeometrie berechnePyroTank(const Figur& figur);

// Schwebende Schutz-Drohne über der Schulter des Technikers (Phase 1 Boss):
// Spielkern (Trefferzone TEIL_TECHNIKER_DROHNE) und Darstellung (3D-Drohne) nutzen exakt dieselbe Position & OBB.
struct DrohneGeometrie {
    Mat4 rahmen; // Orts- und Drehmatrix der Drohne (ohne Skalierung)
    Mat4 quader; // Treffer-Quader der Drohne (Einheitswürfel -> Drohnen-OBB)
    Vec3 mitte;  // Weltmitte der schwebenden Drohne
};
DrohneGeometrie berechneTechnikerDrohne(const Figur& figur);

// Absprengbare Module von Kommandant VEX (Phase 2 BIG BOSS):
// Spielkern (Trefferzonen TEIL_VEX_*) und Darstellung nutzen exakt dieselben OBBs.
struct VexModulGeometrie {
    Mat4 rahmen; // Orts- und Drehmatrix der Modul-Mitte (ohne Skalierung; +X links, +Y oben, +Z nach vorn)
    Mat4 quader; // Treffer-Quader (Einheitswürfel -> Modul-OBB)
    Vec3 mitte;  // Weltmitte des Moduls
};
VexModulGeometrie berechneVexRaketenwerfer(const Figur& figur);
VexModulGeometrie berechneVexEnergieModul(const Figur& figur, bool links);
VexModulGeometrie berechneVexPanzerung(const Figur& figur);

} // namespace milly
