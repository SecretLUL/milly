#include <doctest/doctest.h>

#include "core/image_compare.h"

#include <vector>

using namespace milly;

TEST_CASE("Image comparison: identical images have 0 differing pixels") {
    std::vector<std::uint8_t> image(100 * 100 * 4, 77);
    const ImageComparison v = compareImages(image, 100, 100, image, 100, 100);
    CHECK(v.comparable);
    CHECK(v.pixels == 10000);
    CHECK(v.differing == 0);
    CHECK(v.isIdentical());
}

TEST_CASE("Image comparison: even a single differing pixel counts as different") {
    // 2560 x 1440 like real screenshots: 1 out of 3,686,400 pixels.
    std::vector<std::uint8_t> a(2560 * 1440 * 4, 0);
    std::vector<std::uint8_t> b = a;
    CHECK(compareImages(a, 2560, 1440, b, 2560, 1440).isIdentical());

    b[b.size() - 2] = 1; // smallest possible difference in the last pixel
    const ImageComparison v = compareImages(a, 2560, 1440, b, 2560, 1440);
    CHECK(v.differing == 1);
    CHECK_FALSE(v.isIdentical());
}

TEST_CASE("Image comparison: one pixel counts only once even if multiple channels differ") {
    std::vector<std::uint8_t> a(4 * 4 * 4, 10);
    std::vector<std::uint8_t> b = a;
    b[0] = 0;
    b[1] = 0;
    b[2] = 0;
    b[3] = 0;
    CHECK(compareImages(a, 4, 4, b, 4, 4).differing == 1);
}

TEST_CASE("Image comparison: different sized images are never identical") {
    std::vector<std::uint8_t> a(10 * 10 * 4, 0);
    std::vector<std::uint8_t> b(20 * 5 * 4, 0);
    const ImageComparison v = compareImages(a, 10, 10, b, 20, 5);
    CHECK_FALSE(v.comparable);
    CHECK_FALSE(v.isIdentical());
}
