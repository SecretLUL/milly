// Auswertung der Bildraten für den Belastungstest (PLAN.md, Abschnitt 11).
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace milly {

struct BildratenAuswertung {
    std::size_t bilderGesamt = 0;    // alle gemessenen Bilder
    std::size_t bilderAufwaermen = 0; // davon nicht gezählt (Aufwärmzeit)
    std::size_t bilderGezaehlt = 0;
    double messdauerSekunden = 0.0; // Dauer der gezählten Bilder

    // Durchschnitt = gezählte Bilder geteilt durch die Messdauer.
    double durchschnittFps = 0.0;
    // 1%-Lows = durchschnittliche Bildrate der langsamsten 1 % aller Bilder.
    double einProzentLowsFps = 0.0;
    std::size_t bilderInDenLows = 0;

    double langsamstesBildMs = 0.0;
    double mittleresBildMs = 0.0; // Median
};

// bildzeitenSekunden: Dauer jedes Bildes in der Reihenfolge der Messung.
// aufwaermenSekunden: so viel Zeit am Anfang zählt nicht mit.
BildratenAuswertung werteBildratenAus(const std::vector<double>& bildzeitenSekunden,
                                      double aufwaermenSekunden);

struct BildratenGrenze {
    double durchschnittFps = 240.0;
    double einProzentLowsFps = 165.0;
};

bool bestanden(const BildratenAuswertung& auswertung, const BildratenGrenze& grenze);

// Kurzer Bericht in einfachem Deutsch, für Datei und Bildschirm.
std::string alsBericht(const BildratenAuswertung& auswertung, const BildratenGrenze& grenze);

} // namespace milly
