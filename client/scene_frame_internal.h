// Interne Helfer des Szenenbilds, die sich mehrere client/szenenbild*.cpp teilen (Refactoring Phase 6c).
// Eigener Namensraum milly::szene_intern, damit keine dieser Funktionen still mit einer gleichnamigen in milly
// zusammenstößt (z. B. aus color.h oder scene_extras.h). Nur in den szenenbild*.cpp einbinden.
// Standardwerte von Parametern stehen hier bei der Deklaration (C++ erlaubt sie nur an einer Stelle).
#pragma once

#include "client/scene_frame.h"
#include "core/figures.h"
#include "core/game.h"

#include <cstdint>
#include <string>
#include <vector>

namespace milly::szene_intern {

// --- Kleine gemeinsame Helfer (scene_frame.cpp und scene_frame_weapon.cpp) ----------------------------------

// Farbe einer Handgranate nach ihrer Art.
inline unsigned int farbeGranate(int art) {
    if (art == GRANATE_BLEND) return 0x8C9096;
    if (art == GRANATE_RAUCH) return 0x5E6B55;
    return 0x3B4A2E;
}

// Einfacher, immer gleicher Zufall aus einer Zahl (für die Rauchwolken).
inline float haschZahl(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return static_cast<float>(x & 0xFFFFFFu) / 16777216.0f;
}

// --- scene_frame_figures.cpp: Figuren und ihre Waffen ----------------------------------------------------

// Bessere Bewegungen und saubere Waffenhaltung für lebende Gegner (M5b, Schritt 9):
// nur fürs Auge, die Trefferzonen im Spielkern bleiben unverändert.
// - Waffe sauber an rechter Schulter / vor der Brust; beide Hände per 2-Gelenk-IK exakt an Griff und Handschutz
// - Laufen mit Gewicht, leichtes Einlehnen im Anschlag
// - Hand schützend vors Gesicht beim Blenden, Ausholen & Durchziehen beim Granatwurf
//
// M5e (Ammar, 24.11.2026: „schönere Bewegungs-Animationen“), ebenfalls nur fürs Auge:
// - Die Beine treten in die Richtung, in die die Figur wirklich läuft (Seitwärts- und Rückwärtsschritte),
//   und der Oberkörper lehnt sich dorthin; beim Rennen lehnt er sich weiter vor, und die Waffe sinkt.
// - Hoch- und Runterschauen: Oberkörper, Kopf und Waffe neigen sich mit der Blickrichtung.
// - Der Kopf dreht sich zum Ziel, auch wenn der Körper woanders hinläuft; im Stehen atmet die Figur.
// Wie weit die sichtbare Figur dabei höchstens von den Trefferzonen abweicht: Kopf etwa 10 cm (steil nach oben
// oder unten gezielt), Füße beim Seitwärtsgehen etwa 30 cm.
struct FigurBewegung {
    Vec3 lauf;              // Tempo über Grund in m/s (Null: Beine wie bisher geradeaus)
    float neigung = 0.0f;   // Blick hoch (+) oder runter (-), Bogenmaß
    float zielen = 0.0f;    // 0..1: wie sehr die Waffe der Neigung folgt
    float blickGier = 0.0f; // wohin der Kopf schaut, relativ zum Körper (+ = nach links), Bogenmaß
    float uhr = 0.0f;       // laufende Zeit in Sekunden fürs Atmen (0: kein Atmen)
    float saat = 0.0f;      // je Figur verschieden, damit nicht alle im Gleichtakt atmen
    // Wie sehr die Figur rennt (0..1). Unter 0: aus dem Tempo schätzen (Gegner: gehen 2 m/s, rennen ab 4 m/s).
    // Mitspieler laufen schon normal 5 m/s und schießen dabei; bei ihnen zählt nur der Sprint.
    float rennen = -1.0f;
};

unsigned int farbeGegner(GegnerTyp typ, TeilArt art);
unsigned int farbeMitspieler(TeilArt art);
void reagiereAufTreffer(FigurPose& pose, const SoldatZustand& s);
// Der Standardwert b = {} steht an der Definition; ohne b ruft nur scene_frame_figures.cpp auf (Lobby-Figur).
void verfeinereGegnerPose(FigurPose& pose, const SoldatZustand& s, const FigurBewegung& b);
void fuegeGegnerTeilHinzu(std::vector<Instanz>& welt, const Mat4& lage, TeilArt art, GegnerTyp typ, bool puppe,
                          bool gepanzertPuppe, bool mitHelm, unsigned int basisFarbe, float blitz, bool lebend,
                          float ausblendung, float zeit = 0.0f);
void fuegeSchildHinzu(std::vector<Instanz>& welt, const SoldatZustand& soldat);
void zeichneGegnerWaffe(std::vector<Instanz>& instanzen, const Werte* werte, GegnerTyp typ, const Mat4& lage,
                        float ausblendung = 0.0f, float spinWinkel = 0.0f, float hitze = 0.0f, bool pyroTankIntakt = true,
                        bool pyroFlammeAktiv = false, double spielzeit = 0.0,
                        std::vector<Instanz>* ohneSchatten = nullptr, bool vexUeberhitzt = false,
                        bool vexWarnLaser = false);
bool zeichneMitspielerWaffe(std::vector<Instanz>& instanzen, const Werte* werte, const MitspielerZustand& m,
                            const std::string* loadoutText, const Mat4& lage, Vec3* schieneWelt = nullptr);
void fuegeKampfmesserHinzu(std::vector<Instanz>& ziel, const Mat4& griffBasis);
const WaffenModell& ruhendesWaffenModell(const Werte& werte, const Bau& bau, WaffenKlasse klasse);

// --- scene_frame_weapon.cpp: die Waffe in der Hand (1. Person) ---------------------------------------------

bool baueWaffe(const Werte* werte, const WaffenWerte* waffeWerte, const Bau* waffeBau, const SpielZustand& z,
               const KameraDaten& kamera, std::vector<Instanz>& nah, Vec3* laserQuelle, Vec3* laserRichtung,
               BildEffekte& effekte);
void baueMoerserZielgeraet(const SpielZustand& z, const KameraDaten& kamera, double spielzeit, bool dachBlockiert,
                           bool zielGueltig, std::vector<Instanz>& nah, Vec3* laserQuelle, Vec3* laserRichtung);
void baueMesserAnsicht(const SpielZustand& z, const KameraDaten& kamera, std::vector<Instanz>& nah,
                       bool istZuschauer = false, float zuschauerPhase = 0.0f, float zuschauerSprint = 0.0f);

// Berechnet in scene_frame_weapon.cpp, abgefragt von auswurfPunkt/magazinPunkt/muendungsPunkt in scene_frame.cpp.
// Ein Punkt an der Waffe in der Hand, in der Welt: das Auswurffenster, (M5a) das herausfallende Magazin
// oder (M5a, Schritt 5) die Mündung.
enum class WaffenStelle { Auswurf, Magazin, Muendung };
bool punktAnDerWaffe(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                     WaffenStelle stelle, Auswurf* auswurf);

// --- scene_frame.cpp: Kamera des Spiels ------------------------------------------------------------------

KameraDaten spielKameraIntern(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen,
                              float seitenverhaeltnis, const BlickLive& live);

} // namespace milly::szene_intern
