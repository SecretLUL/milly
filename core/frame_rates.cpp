#include "core/frame_rates.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace milly {

BildratenAuswertung werteBildratenAus(const std::vector<double>& bildzeitenSekunden,
                                      double aufwaermenSekunden) {
    BildratenAuswertung a;
    a.bilderGesamt = bildzeitenSekunden.size();

    // Aufwärmzeit überspringen: Bilder weglassen, bis die Aufwärmzeit vorbei ist.
    std::size_t start = 0;
    double vergangen = 0.0;
    while (start < bildzeitenSekunden.size() && vergangen < aufwaermenSekunden) {
        vergangen += bildzeitenSekunden[start];
        ++start;
    }
    a.bilderAufwaermen = start;

    std::vector<double> gezaehlt(bildzeitenSekunden.begin() + static_cast<std::ptrdiff_t>(start),
                                 bildzeitenSekunden.end());
    a.bilderGezaehlt = gezaehlt.size();
    if (gezaehlt.empty()) return a;

    double summe = 0.0;
    for (double zeit : gezaehlt) summe += zeit;
    a.messdauerSekunden = summe;
    if (summe > 0.0) a.durchschnittFps = static_cast<double>(gezaehlt.size()) / summe;

    // Langsamste zuerst.
    std::sort(gezaehlt.begin(), gezaehlt.end(), std::greater<double>());
    a.langsamstesBildMs = gezaehlt.front() * 1000.0;
    a.mittleresBildMs = gezaehlt[gezaehlt.size() / 2] * 1000.0;

    // Langsamste 1 % (aufgerundet, mindestens ein Bild).
    std::size_t anzahl = static_cast<std::size_t>(std::ceil(static_cast<double>(gezaehlt.size()) * 0.01));
    anzahl = std::clamp<std::size_t>(anzahl, 1, gezaehlt.size());
    double summeLows = 0.0;
    for (std::size_t i = 0; i < anzahl; ++i) summeLows += gezaehlt[i];
    a.bilderInDenLows = anzahl;
    if (summeLows > 0.0) a.einProzentLowsFps = static_cast<double>(anzahl) / summeLows;
    return a;
}

bool bestanden(const BildratenAuswertung& a, const BildratenGrenze& grenze) {
    return a.bilderGezaehlt > 0 && a.durchschnittFps >= grenze.durchschnittFps &&
           a.einProzentLowsFps >= grenze.einProzentLowsFps;
}

std::string alsBericht(const BildratenAuswertung& a, const BildratenGrenze& grenze) {
    char text[1024];
    std::snprintf(
        text, sizeof text,
        "Ergebnis:            %s\n"
        "Durchschnitt:        %.1f FPS   (Grenze: mindestens %.0f)\n"
        "1%%-Lows:             %.1f FPS   (Grenze: mindestens %.0f)\n"
        "Langsamstes Bild:    %.2f ms\n"
        "Mittleres Bild:      %.3f ms\n"
        "Messdauer:           %.1f s mit %zu Bildern\n"
        "Aufwaermen:          %zu Bilder nicht gezaehlt\n"
        "Bilder in den Lows:  %zu\n",
        bestanden(a, grenze) ? "BESTANDEN" : "NICHT BESTANDEN", a.durchschnittFps, grenze.durchschnittFps,
        a.einProzentLowsFps, grenze.einProzentLowsFps, a.langsamstesBildMs, a.mittleresBildMs,
        a.messdauerSekunden, a.bilderGezaehlt, a.bilderAufwaermen, a.bilderInDenLows);
    return text;
}

} // namespace milly
