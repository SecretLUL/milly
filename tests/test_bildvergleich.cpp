#include <doctest/doctest.h>

#include "kern/bildvergleich.h"

#include <vector>

using namespace milly;

TEST_CASE("Bildvergleich: gleiche Bilder haben 0 abweichende Pixel") {
    std::vector<std::uint8_t> bild(100 * 100 * 4, 77);
    const BildVergleich v = vergleicheBilder(bild, 100, 100, bild, 100, 100);
    CHECK(v.vergleichbar);
    CHECK(v.pixel == 10000);
    CHECK(v.abweichend == 0);
    CHECK(v.gleich());
}

TEST_CASE("Bildvergleich: schon ein einziger abweichender Pixel zaehlt als verschieden") {
    // 2560 x 1440 wie die echten Screenshots: 1 von 3.686.400 Pixeln.
    std::vector<std::uint8_t> a(2560 * 1440 * 4, 0);
    std::vector<std::uint8_t> b = a;
    CHECK(vergleicheBilder(a, 2560, 1440, b, 2560, 1440).gleich());

    b[b.size() - 2] = 1; // kleinste moegliche Abweichung im letzten Pixel
    const BildVergleich v = vergleicheBilder(a, 2560, 1440, b, 2560, 1440);
    CHECK(v.abweichend == 1);
    CHECK_FALSE(v.gleich());
}

TEST_CASE("Bildvergleich: ein Pixel zaehlt nur einmal, auch wenn mehrere Werte abweichen") {
    std::vector<std::uint8_t> a(4 * 4 * 4, 10);
    std::vector<std::uint8_t> b = a;
    b[0] = 0;
    b[1] = 0;
    b[2] = 0;
    b[3] = 0;
    CHECK(vergleicheBilder(a, 4, 4, b, 4, 4).abweichend == 1);
}

TEST_CASE("Bildvergleich: verschieden grosse Bilder sind nie gleich") {
    std::vector<std::uint8_t> a(10 * 10 * 4, 0);
    std::vector<std::uint8_t> b(20 * 5 * 4, 0);
    const BildVergleich v = vergleicheBilder(a, 10, 10, b, 20, 5);
    CHECK_FALSE(v.vergleichbar);
    CHECK_FALSE(v.gleich());
}
