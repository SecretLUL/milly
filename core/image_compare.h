// Vergleich zweier Bilder Pixel für Pixel.
// „Gleicher Screenshot“ heißt laut PLAN.md (Entscheidung vom 20.11.2026):
// kein einziger abweichender Pixel, solange beide Läufe auf demselben PC stattfinden.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace milly {

struct BildVergleich {
    bool vergleichbar = false; // false, wenn die Bilder verschieden groß sind
    std::size_t pixel = 0;
    std::size_t abweichend = 0;
    double anteilAbweichend = 1.0; // 0.0 = völlig gleich

    bool gleich() const { return vergleichbar && abweichend == 0; }
};

// Beide Bilder als RGBA (4 Bytes pro Pixel). Ein Pixel gilt als abweichend,
// sobald sich einer seiner vier Werte unterscheidet.
BildVergleich vergleicheBilder(const std::vector<std::uint8_t>& a, int breiteA, int hoeheA,
                               const std::vector<std::uint8_t>& b, int breiteB, int hoeheB);

} // namespace milly
