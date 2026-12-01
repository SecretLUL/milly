// Internal shared interface of the 4 workbench views:
//   1. Loadout main menu   (client/workbench_loadout.cpp)
//   2. Weapon switcher     (client/workbench_switcher.cpp)
//   3. Weapon modify       (client/workbench_modify.cpp)
//   4. Skins & charms      (client/workbench_skins.cpp)
// Shared controls, routing, header, and drawing building blocks live in client/workbench_menu.cpp;
// weapon stat building blocks (bars, "Also", stat list) live in client/workbench_values.cpp.
#pragma once

#include "client/menu.h"
#include "client/menu_helpers.h"

#include <imgui.h>

#include <cstdint>
#include <string>
#include <vector>

namespace milly::workbench {

// Note: `milly::WorkbenchView` already exists as 3D camera state in `client/scene_frame.h`.
// The 4 UI views are therefore named `milly::WorkbenchPage` (in `menu.h`).
using Page = ::milly::WorkbenchPage;

// Shared colors of the workbench views.
inline constexpr ImU32 GREEN_COL = IM_COL32(110, 215, 120, 255);
inline constexpr ImU32 RED_TONE = IM_COL32(235, 95, 85, 255);
inline constexpr ImU32 BRIGHT_COL = IM_COL32(238, 240, 244, 255);
inline constexpr ImU32 MUTED_COL = IM_COL32(168, 174, 184, 255);
inline constexpr ImU32 CARD_BORDER = IM_COL32(58, 68, 82, 210);
inline constexpr ImU32 TEXT_DARK = IM_COL32(18, 15, 10, 255);

// What an attachment does (green = pro, red = con, neutral = 0).
struct EffectItem {
    const char* icon = nullptr; // nullptr = text-only special effect
    std::string shortText;      // e.g. "+10 %"
    std::string text;           // full explanation sentence for tooltip
    int rating = 0;             // +1 pro, -1 con, 0 neutral
};

// Shared working context passed to all 4 workbench views.
struct WorkbenchContext {
    WorkbenchData& data;
    const Values& values;
    const Style& st;
    Loadout& loadout;
    WeaponClass& weapon;       // currently shown / modified weapon
    BuildStore& store;
    WorkbenchView& view;       // 3D yaw, tilt, zoom, install kick (from scene_frame.h)
    const Progress* progress = nullptr;
    WorkbenchResult& result;

    // Screen & scaling
    ImVec2 windowSize{};
    float m = 1.0f;            // st.scale (1.0 at 1080p)
    float scale = 1.0f;        // std::max(1.0f, height / 1080.0f)
    float lineHeight = 21.0f;  // ImGui::GetTextLineHeight()

    // Shared state (lives in Menu)
    WorkbenchPage& page;
    int& switcherSlot;         // 0 = Primary, 1 = Secondary, 2 = Special
    int& switcherCategory;     // selected WeaponCategory in switcher (-1 = automatic)
    int& switcherSelectedWeapon; // highlighted weapon in switcher (-1 = slot's weapon)
    int& activeLoadoutTab;     // 0..BUILD_SLOTS-1 (LOADOUT 1..5)
    int& openPerkSlot;         // -1 = collapsed, 0..2 = expanded perk slot
    int& openKillstreakSlot;   // -1 = collapsed, 0..2 = expanded killstreak slot
    int& deleteArmed;          // -1 = none, 0..4 = two-step delete armed
    double& deleteArmedSince;

    // State for View 3 (Modify) & View 4 (Skins & Charms)
    int& activeSlot;           // 0..SLOT_COUNT-1
    bool& popoverOpen;         // View 3: floating selection popover open
    bool& allStatsOpen;        // View 3: right details column open (Key 1 / "Details" button)
    bool& uiHidden;            // View 3 & 4: [H] Hide UI
    std::uint64_t& randomBuildCounter;
    int& skinCategoryFilter;   // View 4: -1 = All, 0..SKIN_CATEGORY_COUNT-1
    bool& charmMode;           // View 4: false = Camo pattern, true = Charm
    std::string& skinSelectedId; // View 4: currently shown skin/charm ID in info panel

    // Convenience helpers for progress, NEW badges, and test coords
    bool isPartUnlocked(WeaponClass k, const std::string& id) const;
    std::string partLockReason(WeaponClass k, const std::string& id) const;
    bool isWeaponUnlocked(WeaponClass k) const;
    bool isNewEntry(const std::string& key) const;
    void markSeen(const std::string& key) const;
    void recordCoord(const std::string& name) const;
    void recordCoordPoint(const std::string& name, float x, float y) const;
    unsigned int skinPreviewTexture(const std::string& id) const {
        if (!data.skinPreviews) return 0;
        const auto it = data.skinPreviews->find(id);
        return it != data.skinPreviews->end() ? it->second : 0;
    }
};

// --- Fonts & domain helpers (implemented in workbench_menu.cpp) ---
ImFont* fontBold();
ImFont* fontRegular();
std::string slotIcon(Slot s);
const char* categoryShortText(WeaponCategory cat);
std::vector<EffectItem> effectsOf(const AttachmentValues& a);
std::string shortLockState(const Values& values, const Progress* p, WeaponClass weaponClass, const std::string& id);
bool hasNewPartsForWeapon(const WorkbenchContext& ctx, WeaponClass weaponClass);
bool hasNewPartsForSlot(const WorkbenchContext& ctx, WeaponClass weaponClass, Slot slot);

// --- Shared UI building blocks (implemented in workbench_menu.cpp) ---
void drawPanelBorder(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float alpha = 0.90f,
                     bool accent = false, float borderThickness = 1.0f);
void drawNewBadge(ImDrawList* dl, float x, float y, float height);
float newBadgeWidth(float height);
void drawXpBar(ImDrawList* dl, ImVec2 a, float width, float height, float ratio);
bool drawPillButton(const char* id, const char* text, ImVec2 size, bool active, bool emphasized = false,
                    bool disabled = false, const char* iconLeft = nullptr,
                    const char* iconRight = nullptr, float fontFactor = 0.88f);
bool drawIconTile(const char* id, const char* icon, ImVec2 size, int state,
                  float iconHeight, const char* subline = nullptr);
bool drawIconButton(const char* id, const char* icon, float edge, const char* tooltip,
                    bool red = false, bool armed = false);

// Shared header for View 3 (Modify) and View 4 (Skins & Charms).
float drawWeaponHeader(WorkbenchContext& ctx);

// Shared 3D camera controls (drag = rotate/tilt, wheel = zoom) within a stage region.
void handleWeaponCamera(WorkbenchContext& ctx, ImVec2 stageMin, ImVec2 stageMax);

// --- Shared weapon stat building blocks (implemented in workbench_values.cpp) ---
float coreBarsBlockHeight(const WorkbenchContext& ctx);
void drawCoreBarsBlock(WorkbenchContext& ctx, ImDrawList* dl, ImVec2 pos, float width, const WeaponValues& shown,
                       const WeaponValues* compare, bool withDelta);
int drawOtherChanges(WorkbenchContext& ctx, ImDrawList* dl, ImVec2 pos, float width, const WeaponValues& current,
                     const WeaponValues& next, int maxLines);
void drawAllStatsList(WorkbenchContext& ctx, const WeaponValues& wCurrent, const WeaponValues& wNext, bool hasPreview);
void drawPracticeTable(WorkbenchContext& ctx, const WeaponValues& wBare, const WeaponValues& wCurrent,
                       const WeaponValues& wNext, bool hasPreview);

// Applies a deterministic, varied random build to ctx.weapon.
void applyRandomBuild(WorkbenchContext& ctx);

// --- The 4 views ---
void drawWorkbenchLoadout(WorkbenchContext& ctx);  // client/workbench_loadout.cpp
void drawWorkbenchSwitcher(WorkbenchContext& ctx); // client/workbench_switcher.cpp
void drawWorkbenchModify(WorkbenchContext& ctx);   // client/workbench_modify.cpp
void drawWorkbenchSkins(WorkbenchContext& ctx);    // client/workbench_skins.cpp

} // namespace milly::workbench
