// Custom look & feel for all menus: colors, typography, and building blocks
// (chamfered button, panel, heading) built on Dear ImGui.
// A single accent color (Amber, Ice Blue, or Signal Red) unifies all menus.
#pragma once

#include <imgui.h>

namespace milly {

inline constexpr int ACCENT_COUNT = 3;
// Accent color as 0xRRGGBB (for non-ImGui places such as the loading screen and HUD).
unsigned int accentRgb(int accent);

// Clickable surface without its own look. Unlike ImGui::InvisibleButton it can also be reached with arrow keys/gamepad.
bool menuHotspot(const char* id, const ImVec2& size);

struct Style {
    float scale = 1.0f;     // 1.0 at 1080p window height
    float fontSize = 21.0f; // base font size in pixels
    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
    ImVec4 accent, accentLight, accentDark;
    ImVec4 bg;      // window background
    ImVec4 surface; // buttons and fields
    ImVec4 line;    // thin borders and dividers
    ImVec4 text, muted;
    ImVec4 good, bad, warning;
};
const Style& style();

// Loads fonts (call between rlImGuiBeginInitImGui and rlImGuiEndInitImGui).
void loadStyleFonts(int fontCandidate, float scale);
// Sets colors, spacing, and rounding. Safe to call at any time (e.g. switching accent).
void applyStyle(int accent, float scale);

ImU32 styleColor(const ImVec4& color, float alpha = 1.0f);

// A value that smoothly interpolates toward a target (for hover and fade animations).
// Tied to the ImGui ID, so it lives as long as the window using it.
float styleSmooth(ImGuiID id, float target, float speed = 14.0f);

// Heading in the bold font, optionally larger, with a short accent underline.
void styleHeading(const char* text, float factor = 1.25f, bool underline = true);
// Text in the bold font (without underline), e.g. numbers and labels.
void styleBold(const char* text, float factor = 1.0f, const ImVec4* color = nullptr);

// Button with chamfered corner. emphasized: filled with the accent color (recommended action).
bool styleButton(const char* text, ImVec2 size = ImVec2(0.0f, 0.0f), bool emphasized = false);
// Large row for main and pause menus: indents on hover and shows an accent bar.
// hint: small text underneath (may be nullptr).
bool styleMenuRow(const char* text, const char* hint, float width, bool emphasized = false);

// Dark, slightly translucent panel with thin border and chamfered bottom-right corner.
void stylePanel(ImDrawList* d, ImVec2 a, ImVec2 b, float alpha = 1.0f, bool accentEdge = true);

} // namespace milly
