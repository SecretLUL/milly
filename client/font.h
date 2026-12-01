// Game typography: bundled in `assets/fonts/` (SIL Open Font License) rather than loaded from
// the Windows directory. HUD (raylib) and menus (Dear ImGui) share the same family:
// "regular" for body text, "bold" for headings, buttons, and HUD counters.
#pragma once

#include <string>

namespace milly {

// Three candidates to choose from; stored as `font` in settings.toml.
inline constexpr int FONT_COUNT = 3;

struct FontFamily {
    const char* name;
    const char* regular; // filename in assets/fonts
    const char* bold;
    float scale;         // compensates for fonts that appear smaller at the same pixel size
};

const FontFamily& fontFamily(int candidate);

// Path to the font file. If the bundled file is missing, falls back to Windows Segoe UI;
// if that is also missing, returns an empty string (falls back to built-in emergency font).
std::string fontFile(int candidate, bool bold);

// true if fontFile returns the bundled font (and not a fallback).
bool isBundledFont(int candidate, bool bold);

} // namespace milly
