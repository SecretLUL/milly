// Fester Takt: Der Spielkern rechnet immer in gleich langen Schritten,
// egal wie schnell die Grafik gerade zeichnet (PLAN.md, Abschnitt 9).
#pragma once

#include <algorithm>

namespace milly {

inline constexpr int TAKTE_PRO_SEKUNDE = 60;
inline constexpr double TAKT_DAUER = 1.0 / TAKTE_PRO_SEKUNDE;

// Sammelt die vergangene Zeit und sagt, wie viele Takte fällig sind.
class TaktGeber {
public:
    // Höchstens so viele Takte pro Bild nachholen. Verhindert, dass das Spiel
    // nach einem langen Hänger (z. B. Fenster verschoben) minutenlang nachrechnet.
    static constexpr int MAX_TAKTE_PRO_BILD = 8;

    // Vergangene Zeit melden. Liefert die Zahl der Takte, die jetzt zu rechnen sind.
    int vergangen(double sekunden) {
        if (sekunden < 0.0) sekunden = 0.0;
        rest_ += sekunden;
        int takte = static_cast<int>(rest_ / TAKT_DAUER);
        if (takte > MAX_TAKTE_PRO_BILD) {
            takte = MAX_TAKTE_PRO_BILD;
            rest_ = 0.0; // den Rückstand verwerfen statt nachholen
        } else {
            rest_ -= takte * TAKT_DAUER;
        }
        return takte;
    }

    // Wie weit der nächste Takt schon „angebrochen“ ist (0 bis 1).
    // Damit füllt die Darstellung die Zwischenbilder weich auf.
    double anteil() const { return std::clamp(rest_ / TAKT_DAUER, 0.0, 1.0); }

    void zuruecksetzen() { rest_ = 0.0; }

private:
    double rest_ = 0.0;
};

} // namespace milly
