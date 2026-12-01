// Pixel-by-pixel comparison of two images.
// "Identical screenshot" means zero differing pixels when both runs are on the same PC.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace milly {

struct ImageComparison {
    bool comparable = false; // false if image dimensions differ
    std::size_t pixels = 0;
    std::size_t differing = 0;
    double diffRatio = 1.0; // 0.0 = completely identical

    bool isIdentical() const { return comparable && differing == 0; }
};

// Both images as RGBA (4 bytes per pixel). A pixel counts as differing
// if any of its four channels differ.
ImageComparison compareImages(const std::vector<std::uint8_t>& a, int widthA, int heightA,
                              const std::vector<std::uint8_t>& b, int widthB, int heightB);

} // namespace milly
