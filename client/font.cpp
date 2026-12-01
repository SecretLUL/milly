#include "client/font.h"

#include <algorithm>
#include <filesystem>

namespace milly {

namespace {

const FontFamily FAMILIES[FONT_COUNT] = {
    // A: clean industrial (inspired by street and factory signs), narrow, very legible.
    {"Barlow Semi Condensed", "BarlowSemiCondensed-Medium.ttf", "BarlowSemiCondensed-SemiBold.ttf", 1.04f},
    // B: technical-angular with open corners, narrow and light.
    {"Rajdhani", "Rajdhani-Medium.ttf", "Rajdhani-Bold.ttf", 1.12f},
    // C: wide and angular with chamfered corners, strongest "military-tech" look.
    {"Chakra Petch", "ChakraPetch-Medium.ttf", "ChakraPetch-SemiBold.ttf", 0.98f},
};

const char* const DIR = "assets/fonts/";

bool fileExists(const std::string& path) {
    std::error_code err;
    return std::filesystem::is_regular_file(path, err);
}

} // namespace

const FontFamily& fontFamily(int candidate) {
    return FAMILIES[std::clamp(candidate, 0, FONT_COUNT - 1)];
}

bool isBundledFont(int candidate, bool bold) {
    const FontFamily& f = fontFamily(candidate);
    return fileExists(std::string(DIR) + (bold ? f.bold : f.regular));
}

std::string fontFile(int candidate, bool bold) {
    const FontFamily& f = fontFamily(candidate);
    const std::string bundled = std::string(DIR) + (bold ? f.bold : f.regular);
    if (fileExists(bundled)) return bundled;
#ifdef _WIN32
    const std::string fallback = bold ? "C:/Windows/Fonts/segoeuib.ttf" : "C:/Windows/Fonts/segoeui.ttf";
    if (fileExists(fallback)) return fallback;
#else
    const char* const linuxCandidates[] = {
        bold ? "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
             : "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        bold ? "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"
             : "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        bold ? "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"
             : "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
    };
    for (const char* path : linuxCandidates) {
        if (fileExists(path)) return path;
    }
#endif
    return {};
}

} // namespace milly
