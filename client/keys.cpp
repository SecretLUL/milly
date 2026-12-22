#include "client/keys.h"

#include "client/menu_nav.h"

#include "client/text.h"
#include "core/input.h"
#include "core/text_helpers.h"

#include <raylib.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>

namespace milly {

namespace {

struct ActionInfo {
    const char* id;
    const char* langKey;
    const char* name;
    const char* group;
    int defaultCode;
    std::uint32_t gameBit;
};

constexpr ActionInfo ACTIONS[KEY_ACTION_COUNT] = {
    // Movement
    {"forward", "keys.forward", "Forward", "Movement", KEY_W, BTN_FORWARD},
    {"backward", "keys.back", "Back", "Movement", KEY_S, BTN_BACK},
    {"left", "keys.move_left", "Move left", "Movement", KEY_A, BTN_LEFT},
    {"right", "keys.move_right", "Move right", "Movement", KEY_D, BTN_RIGHT},
    {"jump", "keys.jump_climb", "Jump / Climb", "Movement", KEY_SPACE, BTN_JUMP},
    {"crouch", "keys.crouch_slide", "Crouch / Slide", "Movement", KEY_LEFT_CONTROL, BTN_CROUCH},
    {"sprint", "keys.sprint_hold_breath", "Sprint / Hold Breath", "Movement", KEY_LEFT_SHIFT, BTN_SPRINT},
    // Combat
    {"fire", "keys.fire", "Fire", "Combat", KEY_CODE_MOUSE_LEFT, BTN_FIRE},
    {"aim", "keys.aim", "Aim", "Combat", KEY_CODE_MOUSE_RIGHT, BTN_AIM},
    {"reload", "keys.reload", "Reload", "Combat", KEY_R, BTN_RELOAD},
    {"fire_mode", "keys.switch_fire_mode", "Switch Fire Mode", "Combat", KEY_V, BTN_FIRE_MODE},
    {"underbarrel", "keys.underbarrel_weapon", "Underbarrel Weapon", "Combat", KEY_X, BTN_UNDERBARREL},
    {"weapon_1", "keys.primary_weapon", "Primary Weapon", "Combat", KEY_ONE, BTN_WEAPON_1},
    {"weapon_2", "keys.secondary_weapon", "Secondary Weapon", "Combat", KEY_TWO, BTN_WEAPON_2},
    {"weapon_3", "keys.special_weapon_gunsmith", "Special Weapon (Gunsmith)", "Combat", KEY_THREE, BTN_WEAPON_3},
    {"weapon_knife", "keys.knife_equip", "Knife (equip)", "Combat", KEY_FOUR, BTN_EQUIP_KNIFE},
    {"weapon_switch", "keys.switch_weapon", "Switch Weapon", "Combat", KEY_CODE_WHEEL, BTN_WEAPON_SWAP},
    // Equipment
    {"plate", "keys.armor_plate_pick_up", "Armor Plate / Pick Up", "Equipment", KEY_E, BTN_PLATE},
    {"knife", "keys.knife", "Knife", "Equipment", KEY_F, BTN_KNIFE},
    {"lethal", "keys.lethal_equipment", "Lethal Equipment", "Equipment", KEY_G, BTN_GRENADE},
    {"tactical", "keys.tactical_equipment", "Tactical Equipment", "Equipment", KEY_Q, BTN_TACTICAL},
    {"inspect", "keys.inspect_weapon", "Inspect Weapon", "Equipment", KEY_I, BTN_INSPECT},
    // Menus & Display
    {"workbench", "keys.workbench", "Workbench", "Menus", KEY_B, 0u},
    {"scoreboard", "keys.scoreboard", "Scoreboard", "Menus", KEY_TAB, 0u},
    {"settings", "keys.settings", "Settings", "Menus", KEY_F1, 0u},
    {"screenshot", "keys.screenshot", "Screenshot", "Menus", KEY_F12, 0u},
    // Co-op Wave Risk
    {"wave_risk", "keys.accept_wave_risk", "Accept Wave Risk", "Equipment", KEY_H, BTN_WAVE_RISK},
    // Field Upgrade, Ping, Killstreaks, C4
    {"field_equipment", "keys.field_upgrade", "Field Upgrade", "Equipment", KEY_C, BTN_FIELD_UPGRADE},
    {"ping", "keys.tactical_ping", "Tactical Ping", "Equipment", KEY_CODE_MOUSE_MIDDLE, BTN_PING},
    {"killstreak_1", "keys.killstreak_slot_1", "Killstreak Slot 1", "Equipment", KEY_FIVE, BTN_STREAK_1},
    {"killstreak_2", "keys.killstreak_slot_2", "Killstreak Slot 2", "Equipment", KEY_SIX, BTN_STREAK_2},
    {"killstreak_3", "keys.killstreak_slot_3", "Killstreak Slot 3", "Equipment", KEY_SEVEN, BTN_STREAK_3},
    {"detonate_c4", "keys.detonate_c4", "Detonate C4", "Equipment", KEY_J, BTN_DETONATE_C4},
    // Overdrive quick choices (v3.0)
    {"overdrive_choice_1", "keys.overdrive_choice_1", "Overdrive Choice 1", "Equipment", KEY_F5, BTN_CHOICE_1},
    {"overdrive_choice_2", "keys.overdrive_choice_2", "Overdrive Choice 2", "Equipment", KEY_F6, BTN_CHOICE_2},
    {"overdrive_choice_3", "keys.overdrive_choice_3", "Overdrive Choice 3", "Equipment", KEY_F7, BTN_CHOICE_3},
};

struct CodeName {
    int code;
    const char* toml;
    const char* display;
    const char* shortLabel;
};

constexpr CodeName SPECIAL_CODES[] = {
    {KEY_CODE_MOUSE_LEFT, "MouseLeft", "Left Click", "LMB"},
    {KEY_CODE_MOUSE_RIGHT, "MouseRight", "Right Click", "RMB"},
    {KEY_CODE_MOUSE_MIDDLE, "MouseMiddle", "Middle Click", "MMB"},
    {KEY_CODE_MOUSE_4, "Mouse4", "Mouse 4", "M4"},
    {KEY_CODE_MOUSE_5, "Mouse5", "Mouse 5", "M5"},
    {KEY_CODE_MOUSE_6, "Mouse6", "Mouse 6", "M6"},
    {KEY_CODE_MOUSE_7, "Mouse7", "Mouse 7", "M7"},
    {KEY_CODE_WHEEL, "MouseWheel", "Mouse Wheel", "Wheel"},
    {KEY_CODE_WHEEL_UP, "WheelUp", "Mouse Wheel Up", "Whl+"},
    {KEY_CODE_WHEEL_DOWN, "WheelDown", "Mouse Wheel Down", "Whl-"},
    {KEY_SPACE, "Space", "Space", "Space"},
    {KEY_TAB, "Tab", "Tab", "Tab"},
    {KEY_ENTER, "Enter", "Enter", "Ent"},
    {KEY_BACKSPACE, "Backspace", "Backspace", "Bksp"},
    {KEY_INSERT, "Insert", "Insert", "Ins"},
    {KEY_DELETE, "Delete", "Delete", "Del"},
    {KEY_HOME, "Home", "Home", "Home"},
    {KEY_END, "End", "End", "End"},
    {KEY_PAGE_UP, "PageUp", "Page Up", "PgUp"},
    {KEY_PAGE_DOWN, "PageDown", "Page Down", "PgDn"},
    {KEY_UP, "PfeilHoch", "Up Arrow", "Up"},
    {KEY_DOWN, "PfeilRunter", "Down Arrow", "Down"},
    {KEY_LEFT, "PfeilLinks", "Left Arrow", "Left"},
    {KEY_RIGHT, "PfeilRechts", "Right Arrow", "Right"},
    {KEY_LEFT_SHIFT, "UmschaltLinks", "Left Shift", "Shift"},
    {KEY_RIGHT_SHIFT, "UmschaltRechts", "Right Shift", "RShift"},
    {KEY_LEFT_CONTROL, "StrgLinks", "Left Ctrl", "Ctrl"},
    {KEY_RIGHT_CONTROL, "StrgRechts", "Right Ctrl", "RCtrl"},
    {KEY_LEFT_ALT, "AltLinks", "Left Alt", "Alt"},
    {KEY_RIGHT_ALT, "AltRechts", "AltGr", "AltGr"},
    {KEY_CAPS_LOCK, "Feststelltaste", "Caps Lock", "Caps"},
    {KEY_COMMA, "Komma", ",", ","},
    {KEY_PERIOD, "Punkt", ".", "."},
    {KEY_MINUS, "Minus", "-", "-"},
    {KEY_SLASH, "Schraegstrich", "/", "/"},
    {KEY_SEMICOLON, "Semikolon", ";", ";"},
    {KEY_APOSTROPHE, "Apostroph", "'", "'"},
    {KEY_EQUAL, "Gleich", "=", "="},
    {KEY_LEFT_BRACKET, "KlammerLinks", "[", "["},
    {KEY_RIGHT_BRACKET, "KlammerRechts", "]", "]"},
    {KEY_BACKSLASH, "Backslash", "\\", "\\"},
    {KEY_GRAVE, "Zirkumflex", "^", "^"},
    {KEY_F1, "F1", "F1", "F1"},
    {KEY_F2, "F2", "F2", "F2"},
    {KEY_F3, "F3", "F3", "F3"},
    {KEY_F4, "F4", "F4", "F4"},
    {KEY_F5, "F5", "F5", "F5"},
    {KEY_F6, "F6", "F6", "F6"},
    {KEY_F7, "F7", "F7", "F7"},
    {KEY_F8, "F8", "F8", "F8"},
    {KEY_F9, "F9", "F9", "F9"},
    {KEY_F10, "F10", "F10", "F10"},
    {KEY_F11, "F11", "F11", "F11"},
    {KEY_F12, "F12", "F12", "F12"},
    {KEY_KP_0, "Num0", "Num 0", "N0"},
    {KEY_KP_1, "Num1", "Num 1", "N1"},
    {KEY_KP_2, "Num2", "Num 2", "N2"},
    {KEY_KP_3, "Num3", "Num 3", "N3"},
    {KEY_KP_4, "Num4", "Num 4", "N4"},
    {KEY_KP_5, "Num5", "Num 5", "N5"},
    {KEY_KP_6, "Num6", "Num 6", "N6"},
    {KEY_KP_7, "Num7", "Num 7", "N7"},
    {KEY_KP_8, "Num8", "Num 8", "N8"},
    {KEY_KP_9, "Num9", "Num 9", "N9"},
    {KEY_KP_DECIMAL, "NumKomma", "Num ,", "N,"},
    {KEY_KP_DIVIDE, "NumGeteilt", "Num /", "N/"},
    {KEY_KP_MULTIPLY, "NumMal", "Num *", "N*"},
    {KEY_KP_SUBTRACT, "NumMinus", "Num -", "N-"},
    {KEY_KP_ADD, "NumPlus", "Num +", "N+"},
    {KEY_KP_ENTER, "NumEnter", "Num Enter", "NEnt"},
};

// All keyboard keys detected when rebinding (including modifiers that GetKeyPressed() often omits).
constexpr int PROBE_KEYS[] = {
    KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M,
    KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
    KEY_ZERO, KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX, KEY_SEVEN, KEY_EIGHT, KEY_NINE,
    KEY_SPACE, KEY_TAB, KEY_ENTER, KEY_BACKSPACE, KEY_INSERT, KEY_DELETE,
    KEY_HOME, KEY_END, KEY_PAGE_UP, KEY_PAGE_DOWN, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
    KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT, KEY_LEFT_CONTROL, KEY_RIGHT_CONTROL, KEY_LEFT_ALT, KEY_RIGHT_ALT, KEY_CAPS_LOCK,
    KEY_COMMA, KEY_PERIOD, KEY_MINUS, KEY_SLASH, KEY_SEMICOLON, KEY_APOSTROPHE, KEY_EQUAL,
    KEY_LEFT_BRACKET, KEY_RIGHT_BRACKET, KEY_BACKSLASH, KEY_GRAVE,
    KEY_F1, KEY_F2, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,
    KEY_KP_0, KEY_KP_1, KEY_KP_2, KEY_KP_3, KEY_KP_4, KEY_KP_5, KEY_KP_6, KEY_KP_7, KEY_KP_8, KEY_KP_9,
    KEY_KP_DECIMAL, KEY_KP_DIVIDE, KEY_KP_MULTIPLY, KEY_KP_SUBTRACT, KEY_KP_ADD, KEY_KP_ENTER,
};

} // namespace

const char* actionId(KeyAction a) {
    const int i = std::clamp(static_cast<int>(a), 0, KEY_ACTION_COUNT - 1);
    return ACTIONS[i].id;
}

const char* actionName(KeyAction a) {
    const int i = std::clamp(static_cast<int>(a), 0, KEY_ACTION_COUNT - 1);
    return T(ACTIONS[i].langKey, ACTIONS[i].name);
}

const char* actionGroup(KeyAction a) {
    const int i = std::clamp(static_cast<int>(a), 0, KEY_ACTION_COUNT - 1);
    return ACTIONS[i].group;
}

int defaultKey(KeyAction a) {
    const int i = std::clamp(static_cast<int>(a), 0, KEY_ACTION_COUNT - 1);
    return ACTIONS[i].defaultCode;
}

KeyBindings defaultKeys() {
    KeyBindings b{};
    for (int i = 0; i < KEY_ACTION_COUNT; ++i) b[static_cast<std::size_t>(i)] = ACTIONS[i].defaultCode;
    return b;
}

std::uint32_t actionToGameBit(KeyAction a) {
    const int i = std::clamp(static_cast<int>(a), 0, KEY_ACTION_COUNT - 1);
    return ACTIONS[i].gameBit;
}

int findKeyConflict(const KeyBindings& bindings, KeyAction target, int newCode) {
    if (newCode == KEY_CODE_NONE) return -1;
    const int targetIdx = static_cast<int>(target);
    for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
        if (i == targetIdx) continue;
        if (bindings[static_cast<std::size_t>(i)] == newCode) return i;
    }
    return -1;
}

void setOrSwapKey(KeyBindings& bindings, KeyAction target, int newCode) {
    if (newCode == KEY_CODE_NONE) return;
    const std::size_t targetIdx = static_cast<std::size_t>(std::clamp(static_cast<int>(target), 0, KEY_ACTION_COUNT - 1));
    const int oldCode = bindings[targetIdx];
    const int conflict = findKeyConflict(bindings, target, newCode);
    bindings[targetIdx] = newCode;
    if (conflict >= 0) bindings[static_cast<std::size_t>(conflict)] = oldCode;
}

std::string keyCodeToText(int code) {
    if (code >= KEY_A && code <= KEY_Z) return std::string(1, static_cast<char>(code));
    if (code >= KEY_ZERO && code <= KEY_NINE) return std::string(1, static_cast<char>(code));
    for (const CodeName& c : SPECIAL_CODES) {
        if (c.code == code) return c.toml;
    }
    if (code > 0) return "Key" + std::to_string(code);
    return "None";
}

int keyCodeFromText(const std::string& text) {
    if (text.empty()) return KEY_CODE_NONE;
    if (text.size() == 1) {
        const unsigned char ch = static_cast<unsigned char>(text[0]);
        if (ch >= 'a' && ch <= 'z') return KEY_A + (ch - 'a');
        if (ch >= 'A' && ch <= 'Z') return KEY_A + (ch - 'A');
        if (ch >= '0' && ch <= '9') return KEY_ZERO + (ch - '0');
    }
    const std::string k = toLower(text);
    for (const CodeName& c : SPECIAL_CODES) {
        if (toLower(c.toml) == k) return c.code;
    }
    if (k.rfind("code", 0) == 0) {
        const int n = std::atoi(k.c_str() + 4);
        if (n > 0 && n <= KEY_CODE_WHEEL_DOWN) return n;
    }
    if (k.rfind("key", 0) == 0) {
        const int n = std::atoi(k.c_str() + 3);
        if (n > 0 && n <= KEY_CODE_WHEEL_DOWN) return n;
    }
    return KEY_CODE_NONE;
}

std::string keyDisplayName(int code) {
    if (code >= KEY_A && code <= KEY_Z) return std::string(1, static_cast<char>(code));
    if (code >= KEY_ZERO && code <= KEY_NINE) return std::string(1, static_cast<char>(code));
    for (const CodeName& c : SPECIAL_CODES) {
        if (c.code == code) return Tw(c.display);
    }
    if (code > 0) return Tw("Key ") + std::to_string(code);
    return Tw("Unbound");
}

std::string keyShortName(int code) {
    if (code >= KEY_A && code <= KEY_Z) return std::string(1, static_cast<char>(code));
    if (code >= KEY_ZERO && code <= KEY_NINE) return std::string(1, static_cast<char>(code));
    for (const CodeName& c : SPECIAL_CODES) {
        if (c.code == code) return Tw(c.shortLabel);
    }
    if (code > 0) return "#" + std::to_string(code);
    return "-";
}

bool isKeyCodeDown(int code) {
    if (code <= 0) return false;
    if (code < KEY_CODE_MOUSE_BASE) return IsKeyDown(code);
    if (code <= KEY_CODE_MOUSE_7) return IsMouseButtonDown(code - KEY_CODE_MOUSE_BASE);
    const float wheel = GetMouseWheelMove();
    if (code == KEY_CODE_WHEEL) return wheel != 0.0f;
    if (code == KEY_CODE_WHEEL_UP) return wheel > 0.0f;
    if (code == KEY_CODE_WHEEL_DOWN) return wheel < 0.0f;
    return false;
}

bool isKeyCodePressed(int code) {
    if (code <= 0) return false;
    if (code < KEY_CODE_MOUSE_BASE) return IsKeyPressed(code);
    if (code <= KEY_CODE_MOUSE_7) return IsMouseButtonPressed(code - KEY_CODE_MOUSE_BASE);
    const float wheel = GetMouseWheelMove();
    if (code == KEY_CODE_WHEEL) return wheel != 0.0f;
    if (code == KEY_CODE_WHEEL_UP) return wheel > 0.0f;
    if (code == KEY_CODE_WHEEL_DOWN) return wheel < 0.0f;
    return false;
}

int captureNewKey() {
    if (menuBackPressed()) return -1;
    // Mouse buttons (Left through Mouse 7).
    for (int m = 0; m <= MOUSE_BUTTON_BACK; ++m) {
        if (IsMouseButtonPressed(m)) return KEY_CODE_MOUSE_BASE + m;
    }
    // Mouse wheel.
    const float wheel = GetMouseWheelMove();
    if (wheel > 0.0f) return KEY_CODE_WHEEL_UP;
    if (wheel < 0.0f) return KEY_CODE_WHEEL_DOWN;
    // All standard keyboard keys (including Ctrl, Shift, Alt, NumPad, F-keys except F3).
    for (int k : PROBE_KEYS) {
        if (IsKeyPressed(k)) return k;
    }
    return 0;
}

std::uint32_t gameBitsForCode(const KeyBindings& bindings, int code) {
    if (code == KEY_CODE_NONE) return 0u;
    std::uint32_t bits = 0u;
    for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
        if (bindings[static_cast<std::size_t>(i)] == code) bits = mergeInputChoice(bits, ACTIONS[i].gameBit);
    }
    return bits;
}

} // namespace milly
