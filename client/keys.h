// Rebindable keyboard keys and mouse buttons.
//
// Each action has an integer code:
//   1 .. 999     : Keyboard key (exact raylib KeyboardKey values, e.g. KEY_W = 87)
//   1000 .. 1006 : Mouse button (1000 + raylib MouseButton: Left, Right, Middle, Side 4, Extra 5 ...)
//   1010         : Mouse wheel (both directions)
//   1011 / 1012  : Mouse wheel up / down
//
// `settings.toml` stores readable names like "W", "MouseLeft", "LeftCtrl", "Mouse4".
// Recordings always store actions (core/input.h), never physical keys.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace milly {

inline constexpr int KEY_CODE_NONE = 0;
inline constexpr int KEY_CODE_MOUSE_BASE = 1000;
inline constexpr int KEY_CODE_MOUSE_LEFT = 1000;
inline constexpr int KEY_CODE_MOUSE_RIGHT = 1001;
inline constexpr int KEY_CODE_MOUSE_MIDDLE = 1002;
inline constexpr int KEY_CODE_MOUSE_4 = 1003;
inline constexpr int KEY_CODE_MOUSE_5 = 1004;
inline constexpr int KEY_CODE_MOUSE_6 = 1005;
inline constexpr int KEY_CODE_MOUSE_7 = 1006;
inline constexpr int KEY_CODE_WHEEL = 1010;
inline constexpr int KEY_CODE_WHEEL_UP = 1011;
inline constexpr int KEY_CODE_WHEEL_DOWN = 1012;

enum class KeyAction : int {
    // Movement
    Forward = 0,
    Backward,
    Left,
    Right,
    Jump,
    Crouch,
    Sprint,
    // Combat
    Fire,
    Aim,
    Reload,
    FireMode,
    Underbarrel,
    Weapon1,
    Weapon2,
    Weapon3,
    WeaponKnife,
    WeaponCycle,
    // Equipment
    Plate,
    Knife,
    Grenade,
    Tactical,
    Inspect,
    // Menus & Display
    Workbench,
    Scoreboard,
    Settings,
    Screenshot,
    // Co-op Wave Risk
    WaveRisk,
    // Field Upgrade, Ping, Killstreaks, C4
    FieldUpgrade,
    Ping,
    Killstreak1,
    Killstreak2,
    Killstreak3,
    DetonateC4,
    // Overdrive quick choices (v3.0)
    OverdriveChoice1,
    OverdriveChoice2,
    OverdriveChoice3,
    COUNT
};

inline constexpr int KEY_ACTION_COUNT = static_cast<int>(KeyAction::COUNT);
using KeyBindings = std::array<int, static_cast<std::size_t>(KEY_ACTION_COUNT)>;

// Metadata per action.
const char* actionId(KeyAction a);    // key in settings.toml (without "key_")
const char* actionName(KeyAction a);  // display name in menu
const char* actionGroup(KeyAction a); // "Movement", "Combat", "Equipment", "Menus"
int defaultKey(KeyAction a);
KeyBindings defaultKeys();

// Core input bit (core/input.h) for this action, or 0 for pure menu/UI actions.
std::uint32_t actionToGameBit(KeyAction a);

// Finds another action with the same key code (-1 = no conflict).
int findKeyConflict(const KeyBindings& bindings, KeyAction target, int newCode);
// Sets the key for `target`; if `newCode` is already bound to another action, swaps both.
void setOrSwapKey(KeyBindings& bindings, KeyAction target, int newCode);

// Conversion between code, TOML text (ASCII), and display names.
std::string keyCodeToText(int code);
int keyCodeFromText(const std::string& text);
std::string keyDisplayName(int code); // e.g. "Left Click", "Left Ctrl", "Space", "Mouse 4"
std::string keyShortName(int code);   // short for HUD hints like [E], [R], [M4]

// Live queries via raylib (only when window is active).
bool isKeyCodeDown(int code);
bool isKeyCodePressed(int code);
// Reads a newly pressed key, mouse button, or mouse wheel movement for rebinding.
// Returns: > 0 = new code, -1 = cancelled (Esc), 0 = nothing pressed yet.
int captureNewKey();

// Returns the core game bits triggered by a single physical key code according to bindings
// (useful for automated tests of rebound keys).
std::uint32_t gameBitsForCode(const KeyBindings& bindings, int code);

} // namespace milly
