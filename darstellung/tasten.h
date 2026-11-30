// Frei belegbare Tasten und Maustasten (M5d, Schritt 15.2; PLAN.md, Entscheidung 15).
//
// Jede Aktion hat einen ganzzahligen Code:
//   1 .. 999   : Tastatur-Taste (exakt die Werte aus raylib KeyboardKey, z. B. KEY_W = 87)
//   1000 .. 1006 : Maustaste (1000 + raylib MouseButton: Links, Rechts, Mitte, Seite 4, Extra 5 ...)
//   1010       : Mausrad (beide Richtungen)
//   1011 / 1012: Mausrad hoch / runter
//
// In `einstellungen.toml` stehen lesbare Namen wie "W", "MausLinks", "StrgLinks", "Maus4".
// Aufnahmen speichern weiter Aktionen (kern/eingabe.h), nie physische Tasten.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace milly {

inline constexpr int TASTE_CODE_KEINE = 0;
inline constexpr int TASTE_CODE_MAUS_BASIS = 1000;
inline constexpr int TASTE_CODE_MAUS_LINKS = 1000;
inline constexpr int TASTE_CODE_MAUS_RECHTS = 1001;
inline constexpr int TASTE_CODE_MAUS_MITTE = 1002;
inline constexpr int TASTE_CODE_MAUS_4 = 1003;
inline constexpr int TASTE_CODE_MAUS_5 = 1004;
inline constexpr int TASTE_CODE_MAUS_6 = 1005;
inline constexpr int TASTE_CODE_MAUS_7 = 1006;
inline constexpr int TASTE_CODE_MAUSRAD = 1010;
inline constexpr int TASTE_CODE_MAUSRAD_HOCH = 1011;
inline constexpr int TASTE_CODE_MAUSRAD_RUNTER = 1012;

enum class Aktion : int {
    // Bewegung
    Vor = 0,
    Zurueck,
    Links,
    Rechts,
    Springen,
    Ducken,
    Sprinten,
    // Kampf
    Feuern,
    Zielen,
    Nachladen,
    Feuermodus,
    Unterlauf,
    Waffe1,
    Waffe2,
    Waffe3,
    WaffeMesser,
    WaffeWechsel,
    // Ausrüstung
    Platte,
    Messer,
    Granate,
    Taktisch,
    Inspizieren,
    // Menüs & Anzeige
    Werkbank,
    Scoreboard,
    Einstellungen,
    Screenshot,
    // --- koop-wellen-dev ---
    WellenRisiko,
    // --- Mega-Update (v9) ---
    FeldAusruestung,
    Ping,
    Killstreak1,
    Killstreak2,
    Killstreak3,
    C4Zuenden,
    ANZAHL
};

inline constexpr int AKTION_ANZAHL = static_cast<int>(Aktion::ANZAHL);
using TastenBelegung = std::array<int, static_cast<std::size_t>(AKTION_ANZAHL)>;

// Metadaten je Aktion.
const char* aktionKennung(Aktion a);    // Schlüssel in einstellungen.toml (ohne "taste_")
const char* aktionName(Aktion a);       // deutscher Name im Menü
const char* aktionGruppe(Aktion a);     // "Bewegung", "Kampf", "Ausrüstung", "Menüs"
int standardTaste(Aktion a);
TastenBelegung standardTasten();

// Spielkern-Bit (kern/eingabe.h) für diese Aktion, oder 0 bei reinen Menü-/UI-Aktionen.
std::uint32_t aktionZuSpielBit(Aktion a);

// Sucht eine andere Aktion mit demselben Tasten-Code (-1 = kein Konflikt).
int findeTastenKonflikt(const TastenBelegung& belegung, Aktion ziel, int neuerCode);
// Setzt die Taste für `ziel`; liegt `neuerCode` schon auf einer anderen Aktion, werden beide getauscht.
void setzeOderTauscheTaste(TastenBelegung& belegung, Aktion ziel, int neuerCode);

// Umwandlung zwischen Code, TOML-Text (ASCII) und Anzeige-Namen (Deutsch).
std::string tasteCodeZuText(int code);
int tasteCodeAusText(const std::string& text);
std::string tasteAnzeigeName(int code); // z. B. "Linksklick", "Strg links", "Leertaste", "Maus 4"
std::string tasteKurzName(int code);    // kurz für HUD-Hinweise wie [E], [R], [M4]

// Live-Abfragen über raylib (nur bei aktivem Fenster).
bool istTasteCodeGedrueckt(int code);
bool istTasteCodeNeuGedrueckt(int code);
// Liest für das Umbelegen eine neu gedrückte Taste, Maustaste oder Mausrad-Bewegung.
// Rückgabe: > 0 = neuer Code, -1 = abgebrochen (Esc), 0 = noch nichts gedrückt.
int erfasseNeueTaste();

// Gibt die Spielkern-Bits zurück, die ein einzelner physischer Tasten-Code laut Belegung auslöst
// (nützlich für automatische Tests umbelegter Tasten).
std::uint32_t spielBitsFuerCode(const TastenBelegung& belegung, int code);

} // namespace milly
