// Player profile (30.11.2026): the profile card and profile page (profile picture, banner, skin, accessories).
// Belongs to class Menu (menu.h); kept in its own file like the other menu pages.
#include "client/menu.h"

#include "client/menu_helpers.h"
#include "client/profile_graphics.h"
#include "client/profile_card.h"
#include "client/style.h"
#include "client/icons.h"
#include "client/text.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr ImGuiWindowFlags FULLSCREEN_FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                              ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

constexpr int TAB_COUNT = 4;
// Colors of the default "Special Forces" skin in the order of palette in progress.toml
// (helmet, torso, hips, upper arm, forearm, thigh, shin, vest, pouches, backpack, gear).
constexpr unsigned int DEFAULT_PALETTE[11] = {0x1E3D5C, 0x284B6E, 0x222B36, 0x314254, 0x3A4E62, 0x25303C,
                                              0x1E2630, 0x5D4530, 0x463424, 0x3C352B, 0x1D1E21};

ProfileKind kindForTab(int tab) {
    switch (tab) {
    case 0: return ProfileKind::Picture;
    case 1: return ProfileKind::Banner;
    case 2: return ProfileKind::Skin;
    default: return ProfileKind::Accessory;
    }
}

const char* tabName(int tab) {
    switch (tab) {
    case 0: return T("profile.profile_picture", "PROFILE PICTURE");
    case 1: return T("profile.banner", "BANNER");
    case 2: return T("profile.skin", "SKIN");
    default: return T("profile.accessories", "ACCESSORIES");
    }
}

const char* slotName(int slot) {
    switch (slot) {
    case 0: return T("profile.head", "HEAD");
    case 1: return T("profile.face", "FACE");
    default: return T("profile.back", "BACK");
    }
}

// Name of the default item (empty ID) per tab.
const char* defaultItemName(int tab) {
    switch (tab) {
    case 0: return T("profile.recruit", "Recruit");
    case 1: return T("profile.service_gray", "Service Gray");
    case 2: return T("profile.special_forces", "Special Forces");
    default: return T("profile.none", "None");
    }
}

std::string bossName(int enemy) {
    switch (static_cast<EnemyType>(enemy)) {
    case EnemyType::Juggernaut: return T("profile.juggernaut", "Juggernaut");
    case EnemyType::Pyro: return T("profile.pyro", "Pyro");
    case EnemyType::Phantom: return T("profile.phantom", "Phantom");
    case EnemyType::Technician: return T("profile.technician", "Technician");
    case EnemyType::CommanderVex: return T("profile.commander_vex", "Commander VEX");
    default: return T("profile.boss", "Boss");
    }
}

// Unlock condition text, e.g. "Player level 9" or "Defeat 3× Commander VEX".
std::string conditionText(const ProfileItemValues& p) {
    const std::string n = formatThousands(p.target);
    switch (p.condition) {
    case ProfileCondition::Free: return T("profile.unlocked_from_the_start", "Unlocked from the start");
    case ProfileCondition::PlayerLevel: return Tf("profile.player_level", "Player level {0}", {n});
    case ProfileCondition::Kills: return Tf("profile.kills", "{0} Kills", {n});
    case ProfileCondition::Headshots: return Tf("profile.headshot_kills", "{0} headshot kills", {n});
    case ProfileCondition::BestWave: return Tf("profile.reach_wave", "Reach wave {0}", {n});
    case ProfileCondition::Rounds: return Tf("profile.play_matches", "Play {0} matches", {n});
    case ProfileCondition::PlaytimeHours: return Tf("profile.play_hours", "Play {0} hours", {n});
    case ProfileCondition::Medal:
        return Tf("profile.medal", "{0}× medal „{1}“",
                  {n, p.medal >= 0 && p.medal < MEDAL_COUNT ? Tw(medalName(static_cast<Medal>(p.medal))) : "?"});
    case ProfileCondition::BossWin: return Tf("profile.defeat", "Defeat {0}× {1}", {n, bossName(p.enemy)});
    case ProfileCondition::WaveBossWins: return Tf("profile.defeat_wave_bosses", "Defeat {0} wave bosses", {n});
    case ProfileCondition::HardcoreWave: return Tf("profile.hardcore_reach_wave", "Hardcore: reach wave {0}", {n});
    case ProfileCondition::Revives: return Tf("profile.revive_teammates", "Revive {0} teammates", {n});
    case ProfileCondition::Evacuations:
        return p.target == 1 ? T("profile.complete_evacuation_one", "Complete 1 Evacuation")
                             : Tf("profile.complete_evacuations", "Complete {0} Evacuations", {n});
    case ProfileCondition::OverdriveWave:
        return Tf("profile.overdrive_reach_wave", "Reach Overdrive wave {0}", {n});
    }
    return {};
}

// The Appearance field belonging to this kind (and slot for accessories).
std::string& appearanceField(Appearance& a, ProfileKind kind, int slot) {
    switch (kind) {
    case ProfileKind::Picture: return a.picture;
    case ProfileKind::Banner: return a.banner;
    case ProfileKind::Skin: return a.skin;
    case ProfileKind::Accessory: break;
    }
    return slot == 0 ? a.head : (slot == 1 ? a.face : a.back);
}

void drawTextWithShadow(ImDrawList* d, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* text) {
    const float alpha = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    d->AddText(font, size, ImVec2(pos.x + 1.0f, pos.y + 1.5f), IM_COL32(0, 0, 0, static_cast<int>(190.0f * alpha)), text);
    d->AddText(font, size, pos, color, text);
}

// Small figure made of rectangles in the colors of a skin (tile in the "Skin" tab).
void drawSkinFigure(ImDrawList* d, ImVec2 a, ImVec2 b, const unsigned int* palette, unsigned int band, float brightness) {
    const float h = b.y - a.y;
    const float e = h / 10.0f; // the figure is 10 units tall
    const float mx = 0.5f * (a.x + b.x);
    auto part = [&](float x0, float y0, float x1, float y1, unsigned int rgb) {
        const float f = brightness;
        const int r = static_cast<int>(std::clamp(static_cast<float>((rgb >> 16) & 0xFF) * f, 0.0f, 255.0f));
        const int g = static_cast<int>(std::clamp(static_cast<float>((rgb >> 8) & 0xFF) * f, 0.0f, 255.0f));
        const int bl = static_cast<int>(std::clamp(static_cast<float>(rgb & 0xFF) * f, 0.0f, 255.0f));
        d->AddRectFilled(ImVec2(std::round(mx + x0 * e), std::round(a.y + y0 * e)), ImVec2(std::round(mx + x1 * e), std::round(a.y + y1 * e)),
                         IM_COL32(r, g, bl, static_cast<int>(255.0f * ImGui::GetStyle().Alpha)));
    };
    part(-0.75f, 0.9f, 0.75f, 2.3f, 0xC99B77);   // Face
    part(-0.95f, 0.2f, 0.95f, 1.2f, palette[0]);  // Helmet
    part(-0.75f, 1.2f, 0.75f, 1.45f, band);       // Friendly band in the skin's color
    part(-2.35f, 2.5f, -1.45f, 4.6f, palette[3]); // Upper arms
    part(1.45f, 2.5f, 2.35f, 4.6f, palette[3]);
    part(-2.35f, 4.6f, -1.45f, 6.2f, palette[4]); // Forearms
    part(1.45f, 4.6f, 2.35f, 6.2f, palette[4]);
    part(-2.4f, 5.8f, -1.4f, 6.4f, palette[10]);  // Gloves
    part(1.4f, 5.8f, 2.4f, 6.4f, palette[10]);
    part(-1.45f, 2.4f, 1.45f, 5.4f, palette[1]);  // Torso
    part(-1.55f, 2.7f, 1.55f, 5.0f, palette[7]);  // Vest
    part(-1.05f, 4.1f, -0.45f, 4.9f, palette[8]); // Pouches
    part(-0.30f, 4.1f, 0.30f, 4.9f, palette[8]);
    part(0.45f, 4.1f, 1.05f, 4.9f, palette[8]);
    part(-1.45f, 5.4f, 1.45f, 6.1f, palette[2]);  // Hips
    part(-1.40f, 6.1f, -0.15f, 8.0f, palette[5]); // Thighs
    part(0.15f, 6.1f, 1.40f, 8.0f, palette[5]);
    part(-1.35f, 8.0f, -0.20f, 9.5f, palette[6]); // Shins
    part(0.20f, 8.0f, 1.35f, 9.5f, palette[6]);
    part(-1.45f, 9.3f, -0.10f, 10.0f, palette[10]); // Boots
    part(0.10f, 9.3f, 1.45f, 10.0f, palette[10]);
}

// Same for a female skin (figure = "female"): long hair with ponytail, narrow waist, slimmer
// arms and legs - matching the model in client/scene_frame_player.cpp.
void drawSkinFigureFemale(ImDrawList* d, ImVec2 a, ImVec2 b, const unsigned int* palette, unsigned int band, unsigned int hair,
                          float brightness) {
    const float e = (b.y - a.y) / 10.0f; // the figure is 10 units tall
    const float mx = 0.5f * (a.x + b.x);
    auto part = [&](float x0, float y0, float x1, float y1, unsigned int rgb) {
        const int r = static_cast<int>(std::clamp(static_cast<float>((rgb >> 16) & 0xFF) * brightness, 0.0f, 255.0f));
        const int g = static_cast<int>(std::clamp(static_cast<float>((rgb >> 8) & 0xFF) * brightness, 0.0f, 255.0f));
        const int bl = static_cast<int>(std::clamp(static_cast<float>(rgb & 0xFF) * brightness, 0.0f, 255.0f));
        d->AddRectFilled(ImVec2(std::round(mx + x0 * e), std::round(a.y + y0 * e)), ImVec2(std::round(mx + x1 * e), std::round(a.y + y1 * e)),
                         IM_COL32(r, g, bl, static_cast<int>(255.0f * ImGui::GetStyle().Alpha)));
    };
    part(-1.20f, 0.9f, 1.20f, 3.1f, hair);         // Hair down to shoulders
    part(1.20f, 1.25f, 1.85f, 3.3f, hair);         // Ponytail
    part(1.20f, 1.25f, 1.50f, 1.6f, palette[7]);   // Hair tie
    part(-0.75f, 0.9f, 0.75f, 2.3f, 0xC99B77);     // Face
    part(-0.95f, 0.2f, 0.95f, 1.2f, palette[0]);   // Helmet
    part(-0.75f, 1.2f, 0.75f, 1.45f, band);        // Friendly band in the skin's color
    part(-2.05f, 2.5f, -1.30f, 4.6f, palette[3]);  // Upper arms
    part(1.30f, 2.5f, 2.05f, 4.6f, palette[3]);
    part(-2.05f, 4.6f, -1.30f, 6.2f, palette[4]);  // Forearms
    part(1.30f, 4.6f, 2.05f, 6.2f, palette[4]);
    part(-2.10f, 5.8f, -1.25f, 6.4f, palette[10]); // Gloves
    part(1.25f, 5.8f, 2.10f, 6.4f, palette[10]);
    part(-1.30f, 2.4f, 1.30f, 4.3f, palette[1]);   // Chest
    part(-0.90f, 4.3f, 0.90f, 5.4f, palette[1]);   // Waist
    part(-1.40f, 2.7f, 1.40f, 4.3f, palette[7]);   // Short vest
    part(-1.00f, 3.6f, -0.45f, 4.3f, palette[8]);  // Pouches
    part(-0.28f, 3.6f, 0.28f, 4.3f, palette[8]);
    part(0.45f, 3.6f, 1.00f, 4.3f, palette[8]);
    part(-0.95f, 5.1f, 0.95f, 5.4f, palette[10]);  // Belt
    part(-1.30f, 5.4f, 1.30f, 6.1f, palette[2]);   // Hips
    part(-1.25f, 6.1f, -0.15f, 8.0f, palette[5]);  // Thighs
    part(0.15f, 6.1f, 1.25f, 8.0f, palette[5]);
    part(-1.15f, 8.0f, -0.22f, 9.5f, palette[6]);  // Shins
    part(0.22f, 8.0f, 1.15f, 9.5f, palette[6]);
    part(-1.25f, 9.3f, -0.12f, 10.0f, palette[10]); // Boots
    part(0.12f, 9.3f, 1.25f, 10.0f, palette[10]);
}

} // namespace

// ---------------------------------------------------------------------------
// Profile card
// ---------------------------------------------------------------------------

float profileCardHeight(float scale) {
    return std::round(112.0f * scale);
}

void drawProfileCard(ImDrawList* d, ImVec2 a, ImVec2 b, const ProfileCard& card, float highlight) {
    if (!d || !card.values) return;
    const Style& s = style();
    const float m = s.scale;
    const float height = b.y - a.y;
    const float alpha = ImGui::GetStyle().Alpha;

    // Banner fills the card; darker on the left (where the text sits), slightly darker at the bottom for depth.
    menuProfileBanner(d, *card.values, card.appearance.banner, card.textures, a.x, a.y, b.x, b.y);
    const ImU32 leftDark = IM_COL32(6, 8, 11, static_cast<int>(170.0f * alpha));
    const ImU32 rightDark = IM_COL32(6, 8, 11, static_cast<int>(40.0f * alpha));
    d->AddRectFilledMultiColor(a, b, leftDark, rightDark, rightDark, leftDark);
    d->AddRectFilledMultiColor(ImVec2(a.x, a.y + 0.55f * height), b, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                               IM_COL32(0, 0, 0, static_cast<int>(110.0f * alpha)), IM_COL32(0, 0, 0, static_cast<int>(110.0f * alpha)));

    // Profile picture on the left, with level badge at bottom-right of the picture.
    const float margin = std::round(0.125f * height);
    const float picSize = height - 2.0f * margin;
    menuProfilePicture(d, *card.values, card.appearance.picture, a.x + margin, a.y + margin, picSize);
    if (card.level > 0) {
        const std::string lv = std::to_string(card.level);
        const float fontSize = std::max(11.0f, s.fontSize * 0.74f);
        const ImVec2 tm = s.bold->CalcTextSizeA(fontSize, 10000.0f, 0.0f, lv.c_str());
        const float pb = std::max(tm.x + 10.0f * m, 1.5f * fontSize), ph = fontSize + 4.0f * m;
        const ImVec2 pa(a.x + margin + picSize - pb + 5.0f * m, a.y + margin + picSize - ph + 5.0f * m);
        d->AddRectFilled(pa, ImVec2(pa.x + pb, pa.y + ph), styleColor(s.accent));
        d->AddText(s.bold, fontSize, ImVec2(std::round(pa.x + 0.5f * (pb - tm.x)), std::round(pa.y + 0.5f * (ph - tm.y))),
                   IM_COL32(20, 16, 10, static_cast<int>(255.0f * alpha)), lv.c_str());
    }

    // Name and status.
    const float tx = a.x + margin + picSize + std::round(16.0f * m);
    const float nameSize = std::round(std::min(s.fontSize * 1.32f, 0.27f * height));
    const float statusSize = s.fontSize * 0.86f;
    const float blockH = nameSize + 8.0f * m + statusSize;
    const float ty = std::round(a.y + 0.5f * (height - blockH));
    d->PushClipRect(ImVec2(tx, a.y), ImVec2(b.x - card.rightMargin - 8.0f * m, b.y), true);
    drawTextWithShadow(d, s.bold, nameSize, ImVec2(tx, ty), styleColor(s.text), card.name.c_str());
    const float r = std::round(4.0f * m);
    const float sy = ty + nameSize + 8.0f * m;
    d->AddCircleFilled(ImVec2(tx + r, sy + 0.5f * statusSize + 1.0f), r, styleColor(card.statusGood ? s.good : s.muted));
    drawTextWithShadow(d, s.regular, statusSize, ImVec2(tx + 2.0f * r + 7.0f * m, sy), styleColor(s.text, 0.86f), card.status.c_str());
    d->PopClipRect();

    // Border: thin; in accent color when hovered.
    const float t = std::clamp(highlight, 0.0f, 1.0f);
    const ImVec4 border(s.line.x + (s.accent.x - s.line.x) * t, s.line.y + (s.accent.y - s.line.y) * t,
                        s.line.z + (s.accent.z - s.line.z) * t, 1.0f);
    d->AddRect(a, b, styleColor(border), 0.0f, 0, std::max(1.0f, std::round((1.0f + t) * m)));
}

// ---------------------------------------------------------------------------
// Profile page
// ---------------------------------------------------------------------------

void Menu::openProfile(int tab, int slot) {
    profileTab_ = std::clamp(tab, 0, TAB_COUNT - 1);
    profileSlot_ = std::clamp(slot, 0, PROFILE_SLOT_COUNT - 1);
    profilePreviewOn_ = false;
    profilePreviewId_.clear();
}

Appearance Menu::profilePreview(const Appearance& selection) const {
    Appearance a = selection;
    if (profilePreviewOn_) appearanceField(a, static_cast<ProfileKind>(profilePreviewKind_), profilePreviewSlot_) = profilePreviewId_;
    return a;
}

ProfileMenuResult Menu::drawProfile(const ProfileMenuData& data) {
    ProfileMenuResult result;
    if (!ready_ || !data.values || !data.appearance) return result;
    const Style& s = style();
    const float m = s.scale;
    const Values& values = *data.values;
    Appearance& selection = *data.appearance;
    static const Progress emptyProgress;
    const Progress& progress = data.progress ? *data.progress : emptyProgress;
    const bool allUnlocked = data.progress == nullptr;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 screen = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(screen);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##profile_full", nullptr, FULLSCREEN_FLAGS);
    ImGui::PopStyleVar(2);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("fadeIn"), 0.0f);
    const float fadeIn = styleSmooth(ImGui::GetID("fadeIn"), 1.0f, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fadeIn);

    // Dim the left side (where the tiles sit); on the right the workbench with the character remains visible.
    const ImU32 dark = IM_COL32(4, 6, 9, static_cast<int>(232.0f * fadeIn));
    const ImU32 clear = IM_COL32(4, 6, 9, 0);
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + 0.50f * screen.x, vp->Pos.y + screen.y), dark);
    d->AddRectFilledMultiColor(ImVec2(vp->Pos.x + 0.50f * screen.x, vp->Pos.y), ImVec2(vp->Pos.x + 0.74f * screen.x, vp->Pos.y + screen.y),
                               dark, clear, clear, dark);

    const float left = std::round(vp->Pos.x + 0.062f * screen.x);
    const float top = std::round(vp->Pos.y + 0.070f * screen.y);
    const float colW = std::round(std::min(1010.0f * m, 0.56f * screen.x));

    // --- Header ---
    const float titleSize = std::round(44.0f * m);
    d->AddText(s.bold, titleSize, ImVec2(left, top), styleColor(s.text), T("profile.profile", "PROFILE"));
    const float lineY = top + titleSize * 1.04f;
    d->AddRectFilled(ImVec2(left, lineY), ImVec2(left + 86.0f * m, lineY + std::round(4.0f * m)), styleColor(s.accent));

    // --- Tabs ---
    profileTab_ = std::clamp(profileTab_, 0, TAB_COUNT - 1);
    profileSlot_ = std::clamp(profileSlot_, 0, PROFILE_SLOT_COUNT - 1);
    const float tabY = lineY + std::round(20.0f * m);
    const float tabH = std::round(42.0f * m);
    const float gap = std::round(8.0f * m);
    const float tabW = std::floor((colW - static_cast<float>(TAB_COUNT - 1) * gap) / static_cast<float>(TAB_COUNT));
    auto hasUnseen = [&](ProfileKind kind, int slot) {
        for (const ProfileItemValues& p : values.progress.profileItems) {
            if (p.kind != kind || (slot >= 0 && static_cast<int>(p.slot) != slot)) continue;
            if (isUnseen(progress, unseenKeyProfile(p.id))) return true;
        }
        return false;
    };
    for (int r = 0; r < TAB_COUNT; ++r) {
        const ImVec2 ra(left + static_cast<float>(r) * (tabW + gap), tabY);
        const ImVec2 rb(ra.x + tabW, ra.y + tabH);
        ImGui::SetCursorScreenPos(ra);
        ImGui::PushID(r);
        const bool clicked = ImGui::InvisibleButton("##profile_tab", ImVec2(tabW, tabH));
        const bool active = profileTab_ == r;
        const bool hovered = ImGui::IsItemHovered();
        const float t = styleSmooth(ImGui::GetItemID(), active ? 1.0f : (hovered ? 0.45f : 0.0f));
        const ImVec4 bg = active ? ImVec4(s.surface.x + (s.accent.x - s.surface.x) * 0.18f, s.surface.y + (s.accent.y - s.surface.y) * 0.18f,
                                          s.surface.z + (s.accent.z - s.surface.z) * 0.18f, 0.96f)
                                 : ImVec4(s.surface.x, s.surface.y, s.surface.z, 0.65f + 0.25f * t);
        d->AddRectFilled(ra, rb, styleColor(bg));
        if (t > 0.01f) d->AddRectFilled(ImVec2(ra.x, rb.y - std::round(3.0f * m)), rb, styleColor(s.accent, active ? 1.0f : 0.55f * t));
        const char* name = tabName(r);
        const ImVec2 tm = s.bold->CalcTextSizeA(s.fontSize * 0.96f, 10000.0f, 0.0f, name);
        d->AddText(s.bold, s.fontSize * 0.96f, ImVec2(std::round(ra.x + 0.5f * (tabW - tm.x)), std::round(ra.y + 0.5f * (tabH - tm.y))),
                   styleColor(active ? s.accentLight : (hovered ? s.text : s.muted)), name);
        if (!active && hasUnseen(kindForTab(r), -1)) {
            d->AddCircleFilled(ImVec2(rb.x - 12.0f * m, ra.y + 12.0f * m), std::round(4.5f * m), styleColor(s.accent));
        }
        if (clicked) {
            profileTab_ = r;
            profilePreviewOn_ = false;
        }
        ImGui::PopID();
    }
    const ProfileKind kind = kindForTab(profileTab_);

    // --- Accessories: choose slot (Head, Face, Back) ---
    float gridY = tabY + tabH + std::round(14.0f * m);
    if (kind == ProfileKind::Accessory) {
        const float pillH = std::round(34.0f * m);
        const float pillW = std::round(150.0f * m);
        for (int sl = 0; sl < PROFILE_SLOT_COUNT; ++sl) {
            const ImVec2 pa(left + static_cast<float>(sl) * (pillW + gap), gridY);
            const ImVec2 pb(pa.x + pillW, pa.y + pillH);
            ImGui::SetCursorScreenPos(pa);
            ImGui::PushID(100 + sl);
            const bool clicked = ImGui::InvisibleButton("##profile_slot", ImVec2(pillW, pillH));
            const bool active = profileSlot_ == sl;
            const bool hovered = ImGui::IsItemHovered();
            d->AddRectFilled(pa, pb, styleColor(s.surface, active ? 0.95f : (hovered ? 0.80f : 0.55f)));
            d->AddRect(pa, pb, styleColor(active ? s.accent : s.line), 0.0f, 0, std::max(1.0f, m));
            const char* name = slotName(sl);
            const ImVec2 tm = s.bold->CalcTextSizeA(s.fontSize * 0.86f, 10000.0f, 0.0f, name);
            d->AddText(s.bold, s.fontSize * 0.86f, ImVec2(std::round(pa.x + 0.5f * (pillW - tm.x)), std::round(pa.y + 0.5f * (pillH - tm.y))),
                       styleColor(active ? s.accentLight : (hovered ? s.text : s.muted)), name);
            if (!active && hasUnseen(ProfileKind::Accessory, sl)) {
                d->AddCircleFilled(ImVec2(pb.x - 10.0f * m, pa.y + 10.0f * m), std::round(4.0f * m), styleColor(s.accent));
            }
            if (clicked) {
                profileSlot_ = sl;
                profilePreviewOn_ = false;
            }
            ImGui::PopID();
        }
        gridY += pillH + std::round(12.0f * m);
    }
    const int slot = kind == ProfileKind::Accessory ? profileSlot_ : 0;

    // --- Tiles ---
    const float footerH = std::round(72.0f * m);
    const float gridH = std::max(120.0f * m, vp->Pos.y + screen.y - std::round(0.045f * screen.y) - footerH - gridY);
    const int cols = kind == ProfileKind::Banner ? 3 : (kind == ProfileKind::Picture ? 5 : 4);
    const float scrollW = std::round(16.0f * m);
    const float tileW = std::floor((colW - scrollW - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols));
    const float tilePad = std::round(10.0f * m);
    const float previewW = tileW - 2.0f * tilePad;
    const float previewH = kind == ProfileKind::Banner ? std::round(previewW / 3.6f)
                                                       : (kind == ProfileKind::Picture ? std::min(previewW, std::round(118.0f * m)) : std::round(104.0f * m));
    const float nameSize = s.fontSize * 0.92f, smallSize = s.fontSize * 0.76f;
    const float tileH = tilePad + previewH + std::round(8.0f * m) + nameSize + std::round(4.0f * m) + smallSize + std::round(9.0f * m) +
                        std::round(4.0f * m) + tilePad;

    // Items in this tab: first the default item (empty ID), then the catalog in file order.
    std::vector<const ProfileItemValues*> items{nullptr};
    for (const ProfileItemValues& p : values.progress.profileItems) {
        if (p.kind != kind) continue;
        if (kind == ProfileKind::Accessory && static_cast<int>(p.slot) != slot) continue;
        items.push_back(&p);
    }
    std::string& field = appearanceField(selection, kind, slot);
    if (profilePreviewOn_ && (profilePreviewKind_ != static_cast<int>(kind) || profilePreviewSlot_ != slot)) profilePreviewOn_ = false;

    ImGui::SetCursorScreenPos(ImVec2(left, gridY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    ImGui::BeginChild("##profile_grid", ImVec2(colW, gridH), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* kd = ImGui::GetWindowDrawList();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const ProfileItemValues* p = items[i];
        const std::string id = p ? p->id : std::string();
        const ProfileLock lock = allUnlocked ? ProfileLock{} : profileItemLock(values, progress, id);
        const bool unlocked = lock.unlocked;
        const bool equipped = field == id;
        const bool previewed = profilePreviewOn_ && profilePreviewId_ == id && !equipped;
        const float brightness = unlocked ? 1.0f : 0.42f;

        if (i % static_cast<std::size_t>(cols) != 0) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 ka = ImGui::GetCursorScreenPos();
        const ImVec2 kb(ka.x + tileW, ka.y + tileH);
        const bool clicked = ImGui::InvisibleButton("##profile_tile", ImVec2(tileW, tileH));
        const bool hovered = ImGui::IsItemHovered();
        const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
        kd->AddRectFilled(ka, kb, styleColor(s.surface, 0.62f + 0.22f * t));
        kd->AddRect(ka, kb, styleColor(equipped ? s.accent : (previewed ? s.accentLight : s.line), equipped ? 1.0f : (previewed ? 0.8f : 0.55f + 0.45f * t)),
                    0.0f, 0, std::max(1.0f, std::round((equipped ? 2.0f : 1.0f) * m)));

        // Preview at top of tile.
        const ImVec2 va(ka.x + tilePad, ka.y + tilePad);
        const ImVec2 vb(va.x + previewW, va.y + previewH);
        if (kind == ProfileKind::Picture) {
            menuProfilePicture(kd, values, id, std::round(va.x + 0.5f * (previewW - previewH)), va.y, previewH, brightness);
        } else if (kind == ProfileKind::Banner) {
            menuProfileBanner(kd, values, id, data.textures, va.x, va.y, vb.x, vb.y, 0.0f, brightness);
            kd->AddRect(va, vb, styleColor(s.line, 0.8f));
        } else if (kind == ProfileKind::Skin) {
            unsigned int palette[11];
            for (int c = 0; c < 11; ++c) {
                palette[c] = p && p->palette.size() > static_cast<std::size_t>(c) ? p->palette[static_cast<std::size_t>(c)] : DEFAULT_PALETTE[c];
            }
            kd->AddRectFilled(va, vb, IM_COL32(12, 15, 20, static_cast<int>(200.0f * fadeIn)));
            if (p && p->female) {
                drawSkinFigureFemale(kd, ImVec2(va.x, va.y + 4.0f * m), ImVec2(vb.x, vb.y - 4.0f * m), palette, p->stripe, p->hair, brightness);
            } else {
                drawSkinFigure(kd, ImVec2(va.x, va.y + 4.0f * m), ImVec2(vb.x, vb.y - 4.0f * m), palette, p ? p->stripe : 0x52C8FFu, brightness);
            }
        } else {
            // Accessory: real 3D GPU preview of the actual 3D model (fallback to icon/disc if unavailable).
            if (p && drawAccessoryPreview(kd, values, id, data.textures, va.x, va.y, vb.x, vb.y, brightness)) {
                kd->AddRect(va, vb, styleColor(s.line, 0.55f));
            } else {
                kd->AddRectFilled(va, vb, IM_COL32(12, 15, 20, static_cast<int>(200.0f * fadeIn)));
                const ImVec2 center(0.5f * (va.x + vb.x), 0.5f * (va.y + vb.y));
                const unsigned int color = p ? p->color : 0x5A6470u;
                const std::string icon = "profile_" + id;
                if (p && icons().has(icon)) {
                    menuIconCentered(kd, icon.c_str(), center.x, center.y, 0.72f * previewH, rgbToImU32(color, brightness * fadeIn));
                } else if (p) {
                    kd->AddCircleFilled(center, 0.34f * previewH, rgbToImU32(color, 0.85f * brightness * fadeIn));
                    kd->AddCircle(center, 0.34f * previewH, IM_COL32(255, 255, 255, static_cast<int>(60.0f * fadeIn)), 0, std::max(1.0f, m));
                } else {
                    menuIconCentered(kd, "cross", center.x, center.y, 0.36f * previewH, styleColor(s.muted, 0.8f));
                }
            }
        }
        if (!unlocked) menuIconCentered(kd, "lock", 0.5f * (va.x + vb.x), 0.5f * (va.y + vb.y), std::round(30.0f * m), styleColor(s.text, 0.92f));
        if (equipped) {
            const float hg = std::round(22.0f * m);
            kd->AddRectFilled(ImVec2(kb.x - hg - 4.0f * m, ka.y + 4.0f * m), ImVec2(kb.x - 4.0f * m, ka.y + 4.0f * m + hg), styleColor(s.accent));
            menuIconCentered(kd, "check", kb.x - 4.0f * m - 0.5f * hg, ka.y + 4.0f * m + 0.5f * hg, 0.66f * hg,
                             IM_COL32(20, 16, 10, static_cast<int>(255.0f * fadeIn)));
        }
        const std::string newKey = unseenKeyProfile(id);
        const bool isNew = p && unlocked && isUnseen(progress, newKey);
        if (isNew) {
            const float nh = 0.62f * s.fontSize;
            const float nb = icons().width("new", 0.62f * nh) + 0.5f * nh;
            kd->AddRectFilled(ImVec2(ka.x + 6.0f * m, ka.y + 6.0f * m), ImVec2(ka.x + 6.0f * m + nb, ka.y + 6.0f * m + nh), styleColor(s.accent), 0.22f * nh);
            menuIconAt(kd, "new", ka.x + 6.0f * m + 0.25f * nh, ka.y + 6.0f * m + 0.19f * nh, 0.62f * nh,
                       IM_COL32(20, 16, 10, static_cast<int>(255.0f * fadeIn)));
            if (hovered) result.seen.push_back(newKey);
        }

        // Name, below it status or condition, and for locked items a progress bar.
        float ty = vb.y + std::round(8.0f * m);
        const std::string name = p ? Tw(p->name) : std::string(defaultItemName(profileTab_));
        kd->PushClipRect(ImVec2(ka.x + tilePad, ty), ImVec2(kb.x - tilePad, kb.y), true);
        kd->AddText(s.bold, nameSize, ImVec2(ka.x + tilePad, ty), styleColor(unlocked ? s.text : s.muted), name.c_str());
        ty += nameSize + std::round(4.0f * m);
        std::string line2;
        ImVec4 color2 = s.muted;
        if (equipped) {
            line2 = T("profile.equipped", "Equipped");
            color2 = s.accentLight;
        } else if (unlocked) {
            line2 = p ? conditionText(*p) : std::string(T("profile.unlocked_from_the_start", "Unlocked from the start"));
        } else if (p) {
            line2 = conditionText(*p);
        }
        kd->AddText(s.regular, smallSize, ImVec2(ka.x + tilePad, ty), styleColor(color2), line2.c_str());
        kd->PopClipRect();
        ty += smallSize + std::round(9.0f * m);
        if (!unlocked && lock.target > 0) {
            menuBar(kd, ImVec2(ka.x + tilePad, ty), previewW, std::round(4.0f * m),
                    static_cast<float>(lock.current) / static_cast<float>(lock.target), styleColor(s.accent, 0.9f));
            if (hovered) {
                ImGui::SetTooltip("%s", Tf("profile.of", "{0} of {1}", {formatThousands(lock.current), formatThousands(lock.target)}).c_str());
            }
        }

        if (clicked) {
            if (unlocked) {
                if (field != id) {
                    field = id;
                    result.changed = true;
                }
                profilePreviewOn_ = false;
            } else {
                // Locked: preview only (card and figure show it until another item is chosen).
                profilePreviewOn_ = true;
                profilePreviewKind_ = static_cast<int>(kind);
                profilePreviewSlot_ = slot;
                profilePreviewId_ = id;
            }
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    // --- Bottom right: the card as it appears in the main menu and for teammates (top right shows
    // the character's head - hats and glasses should remain unobstructed) ---
    const float cardBottom = vp->Pos.y + screen.y - std::round(0.045f * screen.y);
    const float cardTop = cardBottom - profileCardHeight(m);
    {
        const float width = std::round(430.0f * m);
        const ImVec2 ka(vp->Pos.x + screen.x - std::round(0.062f * screen.x) - width, cardTop);
        const ImVec2 kb(ka.x + width, cardBottom);
        ProfileCard card;
        card.values = &values;
        card.appearance = profilePreview(selection);
        card.textures = data.textures;
        card.name = data.name;
        card.status = data.online ? T("account.online", "Online") : T("account.offline_save", "Offline Save");
        card.statusGood = data.online;
        card.level = data.progress ? playerLevel(values.progress, data.progress->playerXp).level : 0;
        drawProfileCard(d, ka, kb, card);
        if (profilePreviewOn_) {
            const char* hint = T("profile.preview_still_locked", "PREVIEW – still locked");
            const ImVec2 hm = s.bold->CalcTextSizeA(s.fontSize * 0.84f, 10000.0f, 0.0f, hint);
            drawTextWithShadow(d, s.bold, s.fontSize * 0.84f, ImVec2(kb.x - hm.x, ka.y - hm.y - 34.0f * m), styleColor(s.accentLight), hint);
        }
    }

    // --- Rotate character: drag mouse on the free right half of the screen ---
    if (data.yaw && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f) &&
        ImGui::GetIO().MouseClickedPos[0].x > vp->Pos.x + 0.60f * screen.x) {
        *data.yaw += ImGui::GetIO().MouseDelta.x * 0.010f;
    }

    // --- Footer ---
    const float buttonH = std::round(44.0f * m);
    const float buttonY = vp->Pos.y + screen.y - std::round(0.045f * screen.y) - buttonH;
    ImGui::SetCursorScreenPos(ImVec2(left, buttonY));
    if (styleButton(T("common.back", "BACK"), ImVec2(std::round(190.0f * m), buttonH), true)) result.close = true;
    ImGui::SameLine(0.0f, gap);
    if (styleButton(data.online ? T("account.account", "ACCOUNT") : T("account.log_in", "LOG IN"),
                    ImVec2(std::round(190.0f * m), buttonH))) {
        result.account = true;
    }
    if (data.yaw) {
        const char* tip = T("profile.rotate_figure_drag_with_mouse", "Rotate figure: drag with mouse");
        const ImVec2 tm = s.regular->CalcTextSizeA(s.fontSize * 0.84f, 10000.0f, 0.0f, tip);
        drawTextWithShadow(d, s.regular, s.fontSize * 0.84f,
                           ImVec2(vp->Pos.x + screen.x - std::round(0.062f * screen.x) - tm.x, cardTop - tm.y - 8.0f * m), styleColor(s.muted), tip);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) result.close = true;

    ImGui::PopStyleVar();
    ImGui::End();
    return result;
}

} // namespace milly
