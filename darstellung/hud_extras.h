// Erweiterungspunkte fuer 2D-HUD-Module (Mega-Update v9).
// Jeder Track besitzt seine eigene .cpp-Datei (hud_ausruestung.cpp, hud_events.cpp, hud_ping.cpp),
// sodass anzeige.cpp konfliktfrei bleibt.
#pragma once

#include "darstellung/anzeige.h"
#include "darstellung/szenenbild.h"
#include "darstellung/tasten.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace milly {

// --- Gemeinsame kleine HUD-Helfer (Refactoring Phase 3: vorher je eine Kopie pro HUD-/Szenen-Datei) ---
// Farbe mit zusätzlicher Deckkraft 0..1 (multipliziert die vorhandene Deckkraft).
inline Color mitDeckkraft(Color c, float deckkraft) {
    c.a = static_cast<unsigned char>(std::clamp(deckkraft, 0.0f, 1.0f) * static_cast<float>(c.a));
    return c;
}
// Kurzer Tastenname der Aktion nach der echten Belegung des Spielers ("?" ohne Taste).
inline std::string tasteFuer(const AnzeigeZusatz& zusatz, Aktion aktion) {
    const int code = zusatz.einstellungen ? zusatz.einstellungen->tasten[static_cast<std::size_t>(aktion)]
                                          : standardTaste(aktion);
    const std::string kurz = tasteKurzName(code);
    return kurz.empty() ? "?" : kurz;
}
// Sekunden mit einer Nachkommastelle, z. B. "4.5" (negative Werte als 0.0).
inline std::string formatSekunden(float s) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(std::max(s, 0.0f)));
    return buf;
}

// Alles, was ein HUD-Erweiterungsmodul zum Zeichnen braucht (inkl. SDF-Formen auf `anzeige`).
struct HudKontext {
    Anzeige& anzeige;
    const SpielZustand& z;
    const WaffenWerte& waffe;
    const KameraDaten& kamera;
    const AnzeigeZusatz& zusatz;
    int breite = 0;
    int hoehe = 0;
    float m = 1.0f;       // HUD-Maßstab (1.0 bei 1080p, inkl. einstellungen.anzeigeGroesse)
    float klein = 20.0f;
    float mittel = 30.0f;
    float gross = 56.0f;
    double spielzeit = 0.0;
    bool schiessstand = false;
    bool hardcore = false;
};

// --- Track A: Tödliche/Taktische/Feld-Ausrüstung, Ladungsbalken, [E] Kisten-Hinweis, C4-Zünder, Stim ---
void zeichneHudAusruestung(const HudKontext& ctx);

// --- Track B: Spezial-Wellen-Banner, HVT/Nachschub-Auftrag, seltene Beute/Buffs, Killstreaks & UAV ---
void zeichneHudEvents(const HudKontext& ctx);

// --- Track C: 3D-Ping-Symbole, Bildschirmrand-Pfeile, Distanz & Downed-Pistole-Hinweis ---
void zeichneHudPing(const HudKontext& ctx);

// --- Boss-Offensive Phase 1: EMP-Störung, Phantom-Betäubung, Sentry-Aggro-Ziel & Boss-Status ---
void zeichneHudBosse(const HudKontext& ctx);

// --- Phase 2 BIG BOSS: Kommandant VEX (Boss-Lebensleiste, Ankündigung, Leibwache, 2-Wellen-Buff) ---
void zeichneHudVex(const HudKontext& ctx);

// --- Grundgerüst 29.11.2026: HUD-Anteile der neuen Feld-Ausrüstungen & Killserien (je Gruppe in ihrer szene-Datei) ---
void zeichneHudFeldNeu(const HudKontext& ctx);       // darstellung/szene_feld_neu.cpp
void zeichneHudKsLuftschlag(const HudKontext& ctx);  // darstellung/szene_ks_luftschlag.cpp
void zeichneHudKsGeschuetz(const HudKontext& ctx);   // darstellung/szene_ks_geschuetz.cpp
void zeichneHudKsJuggernaut(const HudKontext& ctx);  // darstellung/szene_ks_juggernaut.cpp
// Killserien-Leiste: Ist die eigene neue Killserie gerade „AKTIV“? (Verteiler; je Gruppe ein …HudAktiv)
bool killserieHudAktiv(KillstreakArt art, const HudKontext& ctx);
bool ksLuftschlagHudAktiv(KillstreakArt art, const HudKontext& ctx);
bool ksGeschuetzHudAktiv(KillstreakArt art, const HudKontext& ctx);
bool ksJuggernautHudAktiv(KillstreakArt art, const HudKontext& ctx);
// Verteiler (anzeige.cpp ruft nur diesen)
void zeichneHudFeldKs(const HudKontext& ctx);

} // namespace milly
