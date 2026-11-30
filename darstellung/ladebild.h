// Ladebild beim Start (M5d, Schritt 14): Es steht im Fenster, während Grafik, Klänge und Map geladen werden.
// Seit Schritt 17 zeigt es auch den Verlauf des Selbst-Updaters (Text, Balken).
#pragma once

#include <raylib.h>

namespace milly {

// Das Ladebild mit frei wählbarem Text. Lädt die Schrift einmal und zeichnet dann beliebig oft.
class Ladebild {
public:
    Ladebild(int schriftKandidat, int akzent);
    ~Ladebild();
    Ladebild(const Ladebild&) = delete;
    Ladebild& operator=(const Ladebild&) = delete;

    // Zeichnet ein ganzes Bild: „MILLY“, darunter text. anteil 0 bis 1 zeichnet einen Balken (negativ: keinen),
    // klein ist eine zweite, kleinere Zeile (nullptr: keine). bildDatei: Das Bild zusätzlich als PNG speichern
    // (nullptr = nicht); liefert dann false, wenn das Speichern scheiterte.
    bool zeichne(const char* text, float anteil = -1.0f, const char* klein = nullptr, const char* bildDatei = nullptr);

private:
    Font schrift_{};
    Font schriftKlein_{};
    bool eigene_ = false;
    bool eigeneKlein_ = false;
    Color akzent_{};
    int gross_ = 0;
};

// Zeichnet einmal das Ladebild ins Fenster (zwischen InitWindow und dem ersten richtigen Bild aufrufen).
// bildDatei: Für Tests wird das Ladebild zusätzlich als PNG gespeichert (nullptr = nicht speichern).
// Liefert false, wenn das Speichern scheiterte.
bool zeigeLadebild(int schriftKandidat, int akzent, const char* bildDatei = nullptr);

} // namespace milly
