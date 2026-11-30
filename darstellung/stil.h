// Das eigene Aussehen aller Menüs (M5d, Schritt 14): Farben, Schrift und ein paar Bausteine
// (Knopf mit abgeschrägter Ecke, Tafel, Überschrift), gebaut auf Dear ImGui.
// Ein Akzent (Bernstein, Eisblau oder Signalrot) zieht sich durch alle Menüs.
#pragma once

#include <imgui.h>

namespace milly {

inline constexpr int AKZENT_ANZAHL = 3;
// Die Akzentfarbe als 0xRRGGBB (für Stellen ohne ImGui, z. B. das Ladebild und die Anzeige in der Runde).
unsigned int akzentRgb(int akzent);

struct Stil {
    float mass = 1.0f;     // 1.0 bei 1080 Pixeln Fensterhöhe
    float schrift = 21.0f; // Grundgröße der Schrift in Pixeln
    ImFont* normal = nullptr;
    ImFont* fett = nullptr;
    ImVec4 akzent, akzentHell, akzentDunkel;
    ImVec4 grund;   // Hintergrund der Fenster
    ImVec4 flaeche; // Knöpfe und Felder
    ImVec4 linie;   // dünne Ränder und Trennlinien
    ImVec4 text, blass;
    ImVec4 gut, schlecht, warnung;
};
const Stil& stil();

// Lädt die Schriften (zwischen rlImGuiBeginInitImGui und rlImGuiEndInitImGui aufrufen).
void ladeStilSchriften(int schriftKandidat, float mass);
// Setzt Farben, Abstände und Rundungen. Darf jederzeit wieder aufgerufen werden (Akzent wechseln).
void wendeStilAn(int akzent, float mass);

ImU32 stilFarbe(const ImVec4& farbe, float deckkraft = 1.0f);

// Ein Wert, der sich weich auf ein Ziel zubewegt (für Überfahr- und Einblend-Bewegungen).
// Er hängt an der Kennung, lebt also so lange wie das Fenster, in dem er benutzt wird.
float stilWeich(ImGuiID kennung, float ziel, float tempo = 14.0f);

// Überschrift in der fetten Schrift, auf Wunsch größer, mit kurzem Akzentstrich darunter.
void stilUeberschrift(const char* text, float faktor = 1.25f, bool strich = true);
// Text in der fetten Schrift (ohne Strich), z. B. Zahlen und Beschriftungen.
void stilFett(const char* text, float faktor = 1.0f, const ImVec4* farbe = nullptr);

// Knopf mit abgeschrägter Ecke. betont: in der Akzentfarbe gefüllt (die empfohlene Wahl).
bool stilKnopf(const char* text, ImVec2 groesse = ImVec2(0.0f, 0.0f), bool betont = false);
// Große Zeile fürs Haupt- und Pause-Menü: Beim Überfahren rückt sie ein und bekommt einen Akzentbalken.
// hinweis: kleiner Text darunter (darf nullptr sein).
bool stilMenueZeile(const char* text, const char* hinweis, float breite, bool betont = false);

// Dunkle, leicht durchsichtige Tafel mit dünnem Rand und abgeschrägter Ecke unten rechts.
void stilTafel(ImDrawList* d, ImVec2 a, ImVec2 b, float deckkraft = 1.0f, bool akzentKante = true);

} // namespace milly
