// Shared building blocks for all menu screens: full-screen window, title, panel, tabs, footer, cards, text sizes.
// Rules every screen follows:
//   - one solid accent-colored button per screen: the main action (never "Back")
//   - "Back" always sits at the bottom left (menuBackButton)
//   - text uses one of the fixed sizes below instead of its own factor
// Low-level look (colors, fonts, buttons) lives in client/style.h.
#pragma once

#include "client/style.h"

#include <imgui.h>

#include <string>

namespace milly {

// The fixed text sizes. Use menuTextSize(TextRole::...) with the regular or bold font.
enum class TextRole {
    Caption, // dense secondary info on tiles and chips
    Small,   // hints, labels, descriptions
    Body,    // normal text and tab names
    Heading, // names of cards and entries
    Title,   // screen and panel titles
};
float menuTextSize(TextRole role);

// Window over the whole screen, without border or padding, fading in when it appears. Close with endMenuScreen().
struct MenuScreen {
    ImVec2 pos, size;
    ImDrawList* draw = nullptr;
    float fade = 1.0f; // 0..1, also applied as ImGui alpha
};
MenuScreen beginMenuScreen(const char* id, float fadeSpeed = 8.0f, bool skipFade = false);
void endMenuScreen();

// Title with accent underline. Returns the Y coordinate of the underline.
float menuTitle(ImDrawList* d, ImVec2 pos, float size, const char* text);

// Centered panel with title, note at the top right and footer line. width/height in 1080p pixels.
struct MenuPanel {
    ImVec2 min, max;    // outer edges
    float left, right;  // inner edges
    float top;          // first free Y below the title
    float bottom;       // last usable Y above the footer
    float footerY;      // top of the footer buttons
    float footerH;      // height of the footer buttons
    float innerWidth() const { return right - left; }
};
MenuPanel menuPanel(const MenuScreen& screen, float width, float height, const char* title, const char* note, bool noteIsWarning = false);

// Equally wide tabs. dots (optional, one per tab) marks tabs with something new.
// Returns true if another tab was clicked; `current` is then already updated.
constexpr float MENU_TAB_HEIGHT = 42.0f; // 1080p pixels
bool menuTabs(ImDrawList* d, ImVec2 pos, float width, const char* const* names, int count, int& current, const bool* dots = nullptr);

// "Back" button; every screen places it at its bottom left.
constexpr float MENU_BACK_WIDTH = 180.0f; // 1080p pixels
constexpr float MENU_BUTTON_HEIGHT = 40.0f;
bool menuBackButton(ImVec2 pos);

// Calm surface with small title (optional muted text at the top right). Returns the Y where content begins.
float menuCardMargin();
float menuCard(ImDrawList* d, ImVec2 a, ImVec2 b, const char* title, const std::string& right = {});

// Selectable surface (mode cards, segments): tinted when selected, but never solid accent.
bool menuSelectable(const char* id, ImVec2 pos, ImVec2 size, bool selected);

// Remembers a value per key and returns the one from the previous call. For noticing that something just opened or
// closed, so the keyboard highlight can follow (menuFocusLastItem).
int menuPrevious(const char* key, int value);

} // namespace milly
