// Small color math helpers in 0xRRGGBB format.
// Deliberately free of raylib: the weapon model library is also built for milly_tests without graphics.
#pragma once

#include <algorithm>
#include <cmath>

namespace milly {

// Multiply each color channel by `factor`; fractional parts are truncated.
inline unsigned int scaleRgb(unsigned int hex, float factor) {
    auto k = [factor](unsigned int c) -> unsigned int {
        return static_cast<unsigned int>(std::clamp(static_cast<float>(c) * factor, 0.0f, 255.0f)) & 0xFFu;
    };
    return (k((hex >> 16) & 0xFFu) << 16) | (k((hex >> 8) & 0xFFu) << 8) | k(hex & 0xFFu);
}

// Like scaleRgb, but rounded to nearest integer (matches how events, field upgrades, and airstrike compute colors).
inline unsigned int scaleRgbRounded(unsigned int hex, float factor) {
    auto k = [factor](unsigned int c) -> unsigned int {
        return static_cast<unsigned int>(std::lround(std::clamp(static_cast<float>(c) * factor, 0.0f, 255.0f)));
    };
    return (k((hex >> 16) & 0xFFu) << 16) | (k((hex >> 8) & 0xFFu) << 8) | k(hex & 0xFFu);
}

// Darken a color (factor < 1). For camo weapon base colors, use WeaponBuilder::tone(...) instead.
inline unsigned int darken(unsigned int color, float factor) {
    return scaleRgb(color, factor);
}

// Blend a color toward white (amount 0 = unchanged, 1 = white), e.g. for hit flashes.
inline unsigned int brighten(unsigned int color, float amount) {
    auto channel = [&](int shift) {
        const float val = static_cast<float>((color >> shift) & 0xFFu);
        return static_cast<unsigned int>(std::clamp(val + (255.0f - val) * amount, 0.0f, 255.0f)) & 0xFFu;
    };
    return (channel(16) << 16) | (channel(8) << 8) | channel(0);
}

// Blend two colors (amount 0 = a, 1 = b).
inline unsigned int blendColor(unsigned int a, unsigned int b, float amount) {
    auto channel = [&](int shift) {
        const float va = static_cast<float>((a >> shift) & 0xFFu);
        const float vb = static_cast<float>((b >> shift) & 0xFFu);
        return static_cast<unsigned int>(std::clamp(va + (vb - va) * amount, 0.0f, 255.0f)) & 0xFFu;
    };
    return (channel(16) << 16) | (channel(8) << 8) | channel(0);
}

// Convert an sRGB channel (0..255) to a linear value 0..1 for shaders.
inline float linearChannel(unsigned int channel) {
    return std::pow(static_cast<float>(channel) / 255.0f, 2.2f);
}

// Convert a 0xRRGGBB color to linear 0..1 values (instances, soft particles).
inline void linearFrom(unsigned int colorRgb, float out[3]) {
    out[0] = linearChannel((colorRgb >> 16) & 0xFFu);
    out[1] = linearChannel((colorRgb >> 8) & 0xFFu);
    out[2] = linearChannel(colorRgb & 0xFFu);
}

} // namespace milly
