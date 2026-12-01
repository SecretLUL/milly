#include "client/keys.h"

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

struct AktionInfo {
    const char* kennung;
    const char* name;
    const char* gruppe;
    int standard;
    std::uint32_t spielBit;
};

constexpr AktionInfo AKTIONEN[AKTION_ANZAHL] = {
    // Bewegung
    {"forward", "Move Forward", "Movement", KEY_W, TASTE_VOR},
    {"backward", "Move Backward", "Movement", KEY_S, TASTE_ZURUECK},
    {"left", "Move Left", "Movement", KEY_A, TASTE_LINKS},
    {"right", "Move Right", "Movement", KEY_D, TASTE_RECHTS},
    {"jump", "Jump / Mantle", "Movement", KEY_SPACE, TASTE_SPRINGEN},
    {"crouch", "Crouch / Slide", "Movement", KEY_LEFT_CONTROL, TASTE_DUCKEN},
    {"sprint", "Sprint / Hold Breath", "Movement", KEY_LEFT_SHIFT, TASTE_SPRINTEN},
    // Kampf
    {"fire", "Fire", "Combat", TASTE_CODE_MAUS_LINKS, TASTE_FEUERN},
    {"aim", "Aim Down Sights", "Combat", TASTE_CODE_MAUS_RECHTS, TASTE_ZIELEN},
    {"reload", "Reload", "Combat", KEY_R, TASTE_NACHLADEN},
    {"fire_mode", "Switch Fire Mode", "Combat", KEY_V, TASTE_FEUERMODUS},
    {"underbarrel", "Underbarrel Weapon", "Combat", KEY_X, TASTE_UNTERLAUF},
    {"weapon_1", "Primary Weapon", "Combat", KEY_ONE, TASTE_WAFFE_1},
    {"weapon_2", "Secondary Weapon", "Combat", KEY_TWO, TASTE_WAFFE_2},
    {"weapon_3", "Special Weapon (Gunsmith)", "Combat", KEY_THREE, TASTE_WAFFE_3},
    {"weapon_knife", "Knife (equip)", "Combat", KEY_FOUR, TASTE_WAFFE_MESSER},
    {"weapon_switch", "Switch Weapon", "Combat", TASTE_CODE_MAUSRAD, TASTE_WAFFE_WECHSEL},
    // Ausrüstung
    {"plate", "Insert Plate / Revive", "Equipment", KEY_E, TASTE_PLATTE},
    {"knife", "Melee / Knife", "Equipment", KEY_F, TASTE_MESSER},
    {"lethal", "Lethal Equipment", "Equipment", KEY_G, TASTE_GRANATE},
    {"tactical", "Tactical Equipment", "Equipment", KEY_Q, TASTE_TAKTISCH},
    {"inspect", "Inspect Weapon", "Equipment", KEY_I, TASTE_INSPIZIEREN},
    // Menüs & Anzeige
    {"workbench", "Workbench", "Menus", KEY_B, 0u},
    {"scoreboard", "Scoreboard", "Menus", KEY_TAB, 0u},
    {"settings", "Settings", "Menus", KEY_F1, 0u},
    {"screenshot", "Screenshot", "Menus", KEY_F12, 0u},
    // --- koop-wellen-dev ---
    {"wave_risk", "Accept Wave Risk", "Equipment", KEY_H, TASTE_WELLEN_RISIKO},
    // --- Mega-Update (v9) ---
    {"field_equipment", "Field Equipment", "Equipment", KEY_C, TASTE_FELD_AUSRUESTUNG},
    {"ping", "Tactical Ping", "Equipment", TASTE_CODE_MAUS_MITTE, TASTE_PING},
    {"killstreak_1", "Killstreak Slot 1", "Equipment", KEY_FIVE, TASTE_STREAK_1},
    {"killstreak_2", "Killstreak Slot 2", "Equipment", KEY_SIX, TASTE_STREAK_2},
    {"killstreak_3", "Killstreak Slot 3", "Equipment", KEY_SEVEN, TASTE_STREAK_3},
    {"detonate_c4", "Detonate C4", "Equipment", KEY_J, TASTE_C4_ZUENDEN},
};

struct CodeName {
    int code;
    const char* toml;
    const char* anzeige;
    const char* kurz;
};

constexpr CodeName SONDER_CODES[] = {
    {TASTE_CODE_MAUS_LINKS, "MouseLeft", "Linksklick", "LMB"},
    {TASTE_CODE_MAUS_RECHTS, "MouseRight", "Rechtsklick", "RMB"},
    {TASTE_CODE_MAUS_MITTE, "MouseMiddle", "Mittelklick", "MMB"},
    {TASTE_CODE_MAUS_4, "Mouse4", "Maus 4", "M4"},
    {TASTE_CODE_MAUS_5, "Mouse5", "Maus 5", "M5"},
    {TASTE_CODE_MAUS_6, "Mouse6", "Maus 6", "M6"},
    {TASTE_CODE_MAUS_7, "Mouse7", "Maus 7", "M7"},
    {TASTE_CODE_MAUSRAD, "MouseWheel", "MouseWheel", "Rad"},
    {TASTE_CODE_MAUSRAD_HOCH, "WheelUp", "Mausrad hoch", "Rad+"},
    {TASTE_CODE_MAUSRAD_RUNTER, "WheelDown", "Mausrad runter", "Rad-"},
    {KEY_SPACE, "Space", "Space", "Leer"},
    {KEY_TAB, "Tab", "Tab", "Tab"},
    {KEY_ENTER, "Enter", "Enter", "Ent"},
    {KEY_BACKSPACE, "Backspace", "Rücktaste", "Rück"},
    {KEY_INSERT, "Insert", "Insert", "Insert"},
    {KEY_DELETE, "Delete", "Delete", "Delete"},
    {KEY_HOME, "Home", "Home", "Home"},
    {KEY_END, "End", "End", "End"},
    {KEY_PAGE_UP, "PageUp", "Bild hoch", "Bild+"},
    {KEY_PAGE_DOWN, "PageDown", "Bild runter", "Bild-"},
    {KEY_UP, "PfeilHoch", "Pfeil hoch", "Hoch"},
    {KEY_DOWN, "PfeilRunter", "Pfeil runter", "Runter"},
    {KEY_LEFT, "PfeilLinks", "Pfeil links", "Links"},
    {KEY_RIGHT, "PfeilRechts", "Pfeil rechts", "Rechts"},
    {KEY_LEFT_SHIFT, "UmschaltLinks", "Umschalt links", "Umsch"},
    {KEY_RIGHT_SHIFT, "UmschaltRechts", "Umschalt rechts", "UmschR"},
    {KEY_LEFT_CONTROL, "StrgLinks", "Strg links", "Strg"},
    {KEY_RIGHT_CONTROL, "StrgRechts", "Strg rechts", "StrgR"},
    {KEY_LEFT_ALT, "AltLinks", "Alt links", "Alt"},
    {KEY_RIGHT_ALT, "AltRechts", "AltGr", "AltGr"},
    {KEY_CAPS_LOCK, "Feststelltaste", "Feststelltaste", "Caps"},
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

// Alle Tastatur-Tasten, die beim Umbelegen erkannt werden (inklusive Modifier, die GetKeyPressed() oft nicht liefert).
constexpr int PRUEF_TASTEN[] = {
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

const char* aktionKennung(Aktion a) {
    const int i = std::clamp(static_cast<int>(a), 0, AKTION_ANZAHL - 1);
    return AKTIONEN[i].kennung;
}

const char* aktionName(Aktion a) {
    const int i = std::clamp(static_cast<int>(a), 0, AKTION_ANZAHL - 1);
    const std::string key = std::string("tasten.aktion_") + AKTIONEN[i].kennung;
    return T(key.c_str(), AKTIONEN[i].name);
}

const char* aktionGruppe(Aktion a) {
    const int i = std::clamp(static_cast<int>(a), 0, AKTION_ANZAHL - 1);
    return AKTIONEN[i].gruppe;
}

int standardTaste(Aktion a) {
    const int i = std::clamp(static_cast<int>(a), 0, AKTION_ANZAHL - 1);
    return AKTIONEN[i].standard;
}

TastenBelegung standardTasten() {
    TastenBelegung b{};
    for (int i = 0; i < AKTION_ANZAHL; ++i) b[static_cast<std::size_t>(i)] = AKTIONEN[i].standard;
    return b;
}

std::uint32_t aktionZuSpielBit(Aktion a) {
    const int i = std::clamp(static_cast<int>(a), 0, AKTION_ANZAHL - 1);
    return AKTIONEN[i].spielBit;
}

int findeTastenKonflikt(const TastenBelegung& belegung, Aktion ziel, int neuerCode) {
    if (neuerCode == TASTE_CODE_KEINE) return -1;
    const int zielIdx = static_cast<int>(ziel);
    for (int i = 0; i < AKTION_ANZAHL; ++i) {
        if (i == zielIdx) continue;
        if (belegung[static_cast<std::size_t>(i)] == neuerCode) return i;
    }
    return -1;
}

void setzeOderTauscheTaste(TastenBelegung& belegung, Aktion ziel, int neuerCode) {
    if (neuerCode == TASTE_CODE_KEINE) return;
    const std::size_t zielIdx = static_cast<std::size_t>(std::clamp(static_cast<int>(ziel), 0, AKTION_ANZAHL - 1));
    const int alterCode = belegung[zielIdx];
    const int konflikt = findeTastenKonflikt(belegung, ziel, neuerCode);
    belegung[zielIdx] = neuerCode;
    if (konflikt >= 0) belegung[static_cast<std::size_t>(konflikt)] = alterCode;
}

std::string tasteCodeZuText(int code) {
    if (code >= KEY_A && code <= KEY_Z) return std::string(1, static_cast<char>(code));
    if (code >= KEY_ZERO && code <= KEY_NINE) return std::string(1, static_cast<char>(code));
    for (const CodeName& c : SONDER_CODES) {
        if (c.code == code) return c.toml;
    }
    if (code > 0) return "Key" + std::to_string(code);
    return "None";
}

int tasteCodeAusText(const std::string& text) {
    if (text.empty()) return TASTE_CODE_KEINE;
    if (text.size() == 1) {
        const unsigned char ch = static_cast<unsigned char>(text[0]);
        if (ch >= 'a' && ch <= 'z') return KEY_A + (ch - 'a');
        if (ch >= 'A' && ch <= 'Z') return KEY_A + (ch - 'A');
        if (ch >= '0' && ch <= '9') return KEY_ZERO + (ch - '0');
    }
    const std::string k = klein(text);
    for (const CodeName& c : SONDER_CODES) {
        if (klein(c.toml) == k) return c.code;
    }
    if (k.rfind("code", 0) == 0) {
        const int n = std::atoi(k.c_str() + 4);
        if (n > 0 && n <= TASTE_CODE_MAUSRAD_RUNTER) return n;
    }
    return TASTE_CODE_KEINE;
}

std::string tasteAnzeigeName(int code) {
    if (code >= KEY_A && code <= KEY_Z) return std::string(1, static_cast<char>(code));
    if (code >= KEY_ZERO && code <= KEY_NINE) return std::string(1, static_cast<char>(code));
    for (const CodeName& c : SONDER_CODES) {
        if (c.code == code) return Tw(c.anzeige);
    }
    if (code > 0) return Tw("Taste " + std::to_string(code));
    return Tw("Unbound");
}

std::string tasteKurzName(int code) {
    if (code >= KEY_A && code <= KEY_Z) return std::string(1, static_cast<char>(code));
    if (code >= KEY_ZERO && code <= KEY_NINE) return std::string(1, static_cast<char>(code));
    for (const CodeName& c : SONDER_CODES) {
        if (c.code == code) return Tw(c.kurz);
    }
    if (code > 0) return "#" + std::to_string(code);
    return "-";
}

bool istTasteCodeGedrueckt(int code) {
    if (code <= 0) return false;
    if (code < TASTE_CODE_MAUS_BASIS) return IsKeyDown(code);
    if (code <= TASTE_CODE_MAUS_7) return IsMouseButtonDown(code - TASTE_CODE_MAUS_BASIS);
    const float rad = GetMouseWheelMove();
    if (code == TASTE_CODE_MAUSRAD) return rad != 0.0f;
    if (code == TASTE_CODE_MAUSRAD_HOCH) return rad > 0.0f;
    if (code == TASTE_CODE_MAUSRAD_RUNTER) return rad < 0.0f;
    return false;
}

bool istTasteCodeNeuGedrueckt(int code) {
    if (code <= 0) return false;
    if (code < TASTE_CODE_MAUS_BASIS) return IsKeyPressed(code);
    if (code <= TASTE_CODE_MAUS_7) return IsMouseButtonPressed(code - TASTE_CODE_MAUS_BASIS);
    const float rad = GetMouseWheelMove();
    if (code == TASTE_CODE_MAUSRAD) return rad != 0.0f;
    if (code == TASTE_CODE_MAUSRAD_HOCH) return rad > 0.0f;
    if (code == TASTE_CODE_MAUSRAD_RUNTER) return rad < 0.0f;
    return false;
}

int erfasseNeueTaste() {
    if (IsKeyPressed(KEY_ESCAPE)) return -1;
    // Maustasten (Links bis Maus 7).
    for (int m = 0; m <= MOUSE_BUTTON_BACK; ++m) {
        if (IsMouseButtonPressed(m)) return TASTE_CODE_MAUS_BASIS + m;
    }
    // Mausrad.
    const float rad = GetMouseWheelMove();
    if (rad > 0.0f) return TASTE_CODE_MAUSRAD_HOCH;
    if (rad < 0.0f) return TASTE_CODE_MAUSRAD_RUNTER;
    // Alle üblichen Tastatur-Tasten (inklusive Strg, Umschalt, Alt, NumPad, F-Tasten außer F3).
    for (int k : PRUEF_TASTEN) {
        if (IsKeyPressed(k)) return k;
    }
    return 0;
}

std::uint32_t spielBitsFuerCode(const TastenBelegung& belegung, int code) {
    if (code == TASTE_CODE_KEINE) return 0u;
    std::uint32_t bits = 0u;
    for (int i = 0; i < AKTION_ANZAHL; ++i) {
        if (belegung[static_cast<std::size_t>(i)] == code) bits |= AKTIONEN[i].spielBit;
    }
    return bits;
}

} // namespace milly
