// Milly v4.0 "Operation Fortress": Pause-Only Deployment Shop, Base-Command HQ,
// and Warzone Loadout Drop 1-5 Preset Picker (Dear ImGui tactical overlay).
#pragma once

#include "core/build.h"
#include "core/fortress.h"
#include "core/game_state.h"
#include "core/map.h"
#include "core/progress.h"
#include "core/values.h"

#include <cstdint>
#include <vector>

namespace milly {

struct QueuedFortressCmd {
    FortressCmd cmd = FortressCmd::None;
    std::uint8_t arg0 = 0;
    std::uint8_t arg1 = 0;
};

struct ShopOverlayState {
    int activeTab = 0;       // 0 = Deployment Shop, 1 = Base-Command HQ
    int expandedBuildPad = -1; // padId currently showing inline build picker (-1 = none)
    int selectedSectorFilter = -1; // -1 = All sectors, 0 = Central Yard, 1..4 = Sectors A..D
    int quickPadId = -1;     // >= 0 when In-World [E] Pad Quick-Popup is open (works anytime, even in combat)
};

struct ShopOverlayData {
    const GameState* state = nullptr;
    const Values* values = nullptr;
    const Map* map = nullptr;
    const BuildStore* buildStore = nullptr;
    const Loadout* activeLoadout = nullptr;
    const Progress* lock = nullptr; // nullptr = all unlocked (sandbox / co-op all-unlocked)
    bool sandbox = false;
    bool coopActive = false;
    int coopPlayerCount = 1;
    int ownSlot = 0;
    bool shopOpen = false;
    bool presetPickerOpen = false;
};

struct ShopOverlayResult {
    std::vector<QueuedFortressCmd> cmds;
    bool pickedLoadoutPreset = false;
    int presetIndex = -1;
    Loadout presetLoadout{};
    bool closeShop = false;
    bool closeQuickPad = false;
    bool closePresetPicker = false;
    bool openPresetPicker = false;
};

// Draws the Pause-Only Tactical Shop (Tab 1: Deployment Shop, Tab 2: Base-Command HQ)
// and/or the Warzone Loadout Drop 1-5 Preset Picker inside an active ImGui frame.
ShopOverlayResult drawFortressShopUi(const ShopOverlayData& data, ShopOverlayState& uiState);

} // namespace milly
