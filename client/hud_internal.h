// Interne Strukturen, Farben und Helfer für die aufgeteilten HUD-Module
// (hud.cpp, hud_combat.cpp, hud_status.cpp, hud_coop.cpp).
#pragma once

#include "client/hud.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/keys.h"

#include <raylib.h>

#include <array>
#include <string>

namespace milly::hud_intern {

inline constexpr Color WEISS = {245, 245, 245, 255};
inline constexpr Color GRUEN = {150, 255, 150, 255};
inline constexpr Color DUNKEL = {10, 14, 19, 255};
inline constexpr Color ROT = {255, 62, 52, 255};
inline constexpr Color SCHATTEN = {0, 0, 0, 170};
inline constexpr Color BRANDFARBE = {255, 150, 60, 255};
inline constexpr Color PANZERFARBE = {110, 200, 255, 255};

inline Color hexFarbe(unsigned int hex, unsigned char a = 255) {
    return Color{static_cast<unsigned char>((hex >> 16) & 0xFF), static_cast<unsigned char>((hex >> 8) & 0xFF),
                 static_cast<unsigned char>(hex & 0xFF), a};
}

inline Color heller(Color f, float t) {
    auto zu = [t](unsigned char c) {
        return static_cast<unsigned char>(static_cast<float>(c) + (255.0f - static_cast<float>(c)) * t);
    };
    return Color{zu(f.r), zu(f.g), zu(f.b), f.a};
}

// Alle pro Bild vorbereiteten HUD-Daten (ersetzt die früheren globalen AKZENT/GELB-Variablen
// sowie gemeinsame Spieler-/Zuschauer-, EMP- und Maßstabsdaten).
struct HudFrame {
    Anzeige& anzeige;
    Symbole& sym;
    const SpielZustand& z;
    const WaffenWerte& waffe;
    const KameraDaten& kamera;
    const AnzeigeZusatz& zusatz;
    const std::string& andereWaffe;
    const Einstellungen* e = nullptr;

    // Abgeleitete Sicht (Spieler, vollständiger Zuschauerzustand oder Fallback)
    const SpielerZustand& hs;
    const WaffenZustand& hw;
    const WaffenWerte& hwWerte;
    const AnsichtZustand& ha;
    const std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE>& hwPlaetze;
    int hwAnzahl = 1;
    int hwAktiv = 0;

    // Koop-Zuschauerstatus
    const MitspielerZustand* zuschauerZiel = nullptr;
    bool zuschauerHud = false;
    bool hatVollZuschauer = false;
    bool hudAktiv = true;
    bool zuschauerSicht = false;

    // Bildschirm- und Maßstabswerte
    int breite = 0;
    int hoehe = 0;
    double spielzeit = 0.0;
    bool schiessstand = false;
    bool hc = false;
    float punkteProPlatte = 50.0f;
    float m = 1.0f;
    float klein = 20.0f;
    float mittel = 30.0f;
    float gross = 56.0f;
    float mx = 0.0f;
    float my = 0.0f;
    float rand = 36.0f;
    float kameraGier = 0.0f;
    float sichtfeldGrad = 90.0f;
    float seitenverhaeltnis = 1.0f;

    // Menü-Akzentfarbe dieses Bildes (und aufgehellte Hervorhebungsfarbe statt globalem GELB)
    Color akzent{242, 169, 59, 255};
    Color gelb{255, 222, 110, 255};

    // EMP-Störung (Techniker): deterministisches Flackern & Zittern für Visiere, Fadenkreuz, Status & Kompass
    bool empAktiv = false;
    float empStaerke = 0.0f;
    float empTakt = 0.0f;
    float empZitterX = 0.0f;
    float empZitterY = 0.0f;
    bool empAussetzer = false;

    // Zielfernrohr-/Wärmebild-Anteil (wird im Kampf-HUD gezeichnet und im Schießstand-Hinweis abgefragt)
    bool sichtAktiv = false;
    float optikBild = 0.0f;
};

// --- Gemeinsame Helfer (client/hud.cpp) ---
const char* waffenSymbol(int klasse);
std::string tasteKurz(const HudFrame& f, Aktion ak);
float kappenBreite(const HudFrame& f, const std::string& t, float g);
float zeichneKappe(const HudFrame& f, const std::string& t, float x, float y, float g, float deck);

// --- Aufgeteilte Schichten von Anzeige::zeichneSpiel (Z-Order bleibt unverändert) ---
void zeichneHudKampf(const HudFrame& f);      // client/hud_combat.cpp
void zeichneHudStatus(const HudFrame& f);     // client/hud_status.cpp
void zeichneHudKoop(const HudFrame& f);       // client/hud_coop.cpp
void zeichneHudScoreboard(const HudFrame& f); // client/hud_coop.cpp
void zeichneHudHinweise(const HudFrame& f);   // client/hud_status.cpp

} // namespace milly::hud_intern
