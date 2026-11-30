#include "core/image_compare.h"

namespace milly {

BildVergleich vergleicheBilder(const std::vector<std::uint8_t>& a, int breiteA, int hoeheA,
                               const std::vector<std::uint8_t>& b, int breiteB, int hoeheB) {
    BildVergleich ergebnis;
    if (breiteA <= 0 || hoeheA <= 0 || breiteA != breiteB || hoeheA != hoeheB) return ergebnis;

    const std::size_t pixel = static_cast<std::size_t>(breiteA) * static_cast<std::size_t>(hoeheA);
    if (a.size() != pixel * 4 || b.size() != pixel * 4) return ergebnis;

    ergebnis.vergleichbar = true;
    ergebnis.pixel = pixel;
    for (std::size_t i = 0; i < pixel; ++i) {
        const std::size_t o = i * 4;
        if (a[o] != b[o] || a[o + 1] != b[o + 1] || a[o + 2] != b[o + 2] || a[o + 3] != b[o + 3]) {
            ++ergebnis.abweichend;
        }
    }
    ergebnis.anteilAbweichend = static_cast<double>(ergebnis.abweichend) / static_cast<double>(pixel);
    return ergebnis;
}

} // namespace milly
