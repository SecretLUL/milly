// Internal structures, colors, and helpers for the split HUD modules
// (hud.cpp, hud_combat.cpp, hud_status.cpp, hud_coop.cpp).
#pragma once

#include "client/hud.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/keys.h"

#include <raylib.h>

#include <array>
#include <string>

namespace milly::hud_internal {

inline constexpr Color WHITE_COL = {245, 245, 245, 255};
inline constexpr Color GREEN_COL = {150, 255, 150, 255};
inline constexpr Color DARK_COL = {10, 14, 19, 255};
inline constexpr Color RED_COL = {255, 62, 52, 255};
inline constexpr Color SHADOW_COL = {0, 0, 0, 170};
inline constexpr Color FIRE_COL = {255, 150, 60, 255};
inline constexpr Color ARMOR_COL = {110, 200, 255, 255};

inline Color hexColor(unsigned int hex, unsigned char a = 255) {
    return Color{static_cast<unsigned char>((hex >> 16) & 0xFF), static_cast<unsigned char>((hex >> 8) & 0xFF),
                 static_cast<unsigned char>(hex & 0xFF), a};
}

inline Color lighten(Color c, float t) {
    auto to = [t](unsigned char ch) {
        return static_cast<unsigned char>(static_cast<float>(ch) + (255.0f - static_cast<float>(ch)) * t);
    };
    return Color{to(c.r), to(c.g), to(c.b), c.a};
}

// All per-frame prepared HUD data (replaces former global ACCENT/YELLOW variables
// as well as shared player/spectator, EMP, and scale data).
struct HudFrame {
    Hud& hud;
    Icons& ico;
    const GameState& s;
    const WeaponValues& weapon;
    const CameraData& camera;
    const HudExtras& extras;
    const std::string& otherWeapon;
    const Settings* e = nullptr;

    // Derived view (player, full spectator state, or fallback)
    const PlayerState& hs;
    const WeaponState& hw;
    const WeaponValues& hwValues;
    const ViewState& ha;
    const std::array<WeaponState, STATE_WEAPON_SLOTS>& hwSlots;
    int hwCount = 1;
    int hwActive = 0;

    // Co-op spectator state
    const TeammateState* spectatorTarget = nullptr;
    bool spectatorHud = false;
    bool hasFullSpectator = false;
    bool hudActive = true;
    bool spectatorView = false;

    // Screen & scale values
    int width = 0;
    int height = 0;
    double gameTime = 0.0;
    bool isRange = false;
    bool hc = false;
    float pointsPerPlate = 50.0f;
    float m = 1.0f;
    float smallFont = 20.0f;
    float mediumFont = 30.0f;
    float largeFont = 56.0f;
    float cx = 0.0f;
    float cy = 0.0f;
    float margin = 36.0f;
    float cameraYaw = 0.0f;
    float fovDeg = 90.0f;
    float aspectRatio = 1.0f;

    // Menu accent color for this frame (and lightened highlight color)
    Color accent{242, 169, 59, 255};
    Color yellow{255, 222, 110, 255};

    // EMP disruption (Technician): deterministic flicker & jitter for optics, crosshair, status & compass
    bool empActive = false;
    float empStrength = 0.0f;
    float empTick = 0.0f;
    float empJitterX = 0.0f;
    float empJitterY = 0.0f;
    bool empDropout = false;

    // Scope/thermal ratio (drawn in combat HUD and queried in range hint)
    bool sightActive = false;
    float opticImage = 0.0f;
};

// --- Shared helpers (client/hud.cpp & client/hud_status.cpp) ---
const char* weaponIcon(int weaponClass);
std::string keyShort(const HudFrame& f, KeyAction action);
float keycapWidth(const HudFrame& f, const std::string& t, float sz);
float drawKeycap(const HudFrame& f, const std::string& t, float x, float y, float sz, float alpha);
Color streakAccentColor(int kills, double gameTime, Color yellow);

// --- Split layers of Hud::drawGame (Z-order unchanged) ---
void drawHudCombat(const HudFrame& f);        // client/hud_combat.cpp
void drawHudStatus(const HudFrame& f);        // client/hud_status.cpp
void drawHudCoop(const HudFrame& f);          // client/hud_coop.cpp
void drawHudCenterBanners(const HudFrame& f); // client/hud_status.cpp
void drawHudScoreboard(const HudFrame& f);    // client/hud_coop.cpp
void drawHudHints(const HudFrame& f);         // client/hud_status.cpp

} // namespace milly::hud_internal
