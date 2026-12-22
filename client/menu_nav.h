// Keyboard and gamepad control for all menus, built on Dear ImGui's navigation.
//   Keyboard: arrow keys move, Enter/Space confirm, Esc goes back
//   Gamepad:  D-pad/left stick move, A confirms, B goes back, LB/RB switch tabs
// Only active while the mouse cursor is free (a menu is open); gameplay input is never touched.
// Clickable surfaces must use menuHotspot() (client/style.h) instead of ImGui::InvisibleButton(), and child
// windows need ImGuiChildFlags_NavFlattened; otherwise the arrow keys cannot reach them.
#pragma once

namespace milly {

// Before/after building the menus of a frame (called by Menu::begin and Menu::end).
void menuNavBegin(bool capturingKey);
void menuNavEnd();

// Frame moved or an item was confirmed without the mouse (for menu sounds).
bool menuNavMoved();
bool menuNavConfirmed();

// True while the highlight is shown, i.e. the last input was keyboard or gamepad.
bool menuNavVisible();

// "Back" for code outside ImGui: Esc, or gamepad B while a menu is open.
bool menuBackPressed();
// Enter as shortcut for the main button of a dialog. False while an item is highlighted: Enter confirms that one.
bool menuEnterPressed();
// LB/RB: -1, 0 or +1. Only for the focused window.
int menuTabStep();

// Makes the last item known to the arrow keys (called by menuHotspot).
void menuNavRegister();

// Moves the highlight to the last item (only if it is visible).
void menuFocusLastItem();

} // namespace milly
