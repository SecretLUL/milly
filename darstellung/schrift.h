// Die Schrift des Spiels (M5d, Schritt 14): Sie wird mitgeliefert (`assets\schriften\`, freie Lizenz
// „SIL Open Font License“) statt aus dem Windows-Ordner geladen. Anzeige (raylib) und Menüs (Dear ImGui)
// benutzen dieselbe Familie: „normal“ für Fließtext, „fett“ für Überschriften, Knöpfe und die Anzeige.
#pragma once

#include <string>

namespace milly {

// Drei Kandidaten zur Auswahl (Ammar wählt nach Bild); der Wert steht als `schrift` in einstellungen.toml.
inline constexpr int SCHRIFT_ANZAHL = 3;

struct SchriftFamilie {
    const char* name;
    const char* normal; // Dateiname in assets/schriften
    const char* fett;
    float ausgleich;    // gleicht aus, dass manche Schriften bei gleicher Pixelgröße kleiner wirken
};

const SchriftFamilie& schriftFamilie(int kandidat);

// Pfad zur Schriftdatei. Fehlt die mitgelieferte Datei, die Windows-Schrift Segoe UI;
// fehlt auch die, ein leerer Text (dann nimmt das Spiel die eingebaute Notschrift).
std::string schriftDatei(int kandidat, bool fett);

// true, wenn schriftDatei die mitgelieferte Schrift liefert (und nicht den Ersatz).
bool schriftMitgeliefert(int kandidat, bool fett);

} // namespace milly
