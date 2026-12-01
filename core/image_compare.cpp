#include "core/image_compare.h"

namespace milly {

ImageComparison compareImages(const std::vector<std::uint8_t>& a, int widthA, int heightA,
                              const std::vector<std::uint8_t>& b, int widthB, int heightB) {
    ImageComparison result;
    if (widthA <= 0 || heightA <= 0 || widthA != widthB || heightA != heightB) return result;

    const std::size_t pixels = static_cast<std::size_t>(widthA) * static_cast<std::size_t>(heightA);
    if (a.size() != pixels * 4 || b.size() != pixels * 4) return result;

    result.comparable = true;
    result.pixels = pixels;
    for (std::size_t i = 0; i < pixels; ++i) {
        const std::size_t o = i * 4;
        if (a[o] != b[o] || a[o + 1] != b[o + 1] || a[o + 2] != b[o + 2] || a[o + 3] != b[o + 3]) {
            ++result.differing;
        }
    }
    result.diffRatio = static_cast<double>(result.differing) / static_cast<double>(pixels);
    return result;
}

} // namespace milly
