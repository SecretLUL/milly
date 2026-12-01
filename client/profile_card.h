// Player profile card (banner background, profile picture, name, level, status).
// Shown in the top-right of the main menu and on the profile page; drawn in profile_menu.cpp.
#pragma once

#include "client/profile_graphics.h"
#include "core/build.h"
#include "core/values.h"

#include <imgui.h>

#include <string>

namespace milly {

struct ProfileCard {
    const Values* values = nullptr;
    Appearance appearance;                    // only picture and banner are used
    const ProfileTextures* textures = nullptr; // banner textures from the renderer
    std::string name;
    std::string status;                       // second line, e.g. "Online" or "Offline"
    bool statusGood = false;                  // green dot instead of gray
    int level = 0;                            // 0 = no badge
    float rightMargin = 0.0f;                 // space reserved on the right for a button (text clipped there)
};

// Height of the card in the main menu at this UI scale.
float profileCardHeight(float scale);
// Draws the card into rectangle a-b. highlight 0..1: accent-colored border (hover).
void drawProfileCard(ImDrawList* d, ImVec2 a, ImVec2 b, const ProfileCard& card, float highlight = 0.0f);

} // namespace milly
