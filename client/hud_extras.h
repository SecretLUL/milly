// Extension points for 2D HUD modules.
// Each track has its own .cpp file (hud_equipment.cpp, hud_events.cpp, hud_ping.cpp),
// keeping hud.cpp conflict-free.
#pragma once

#include "client/hud.h"
#include "client/keys.h"
#include "client/scene_frame.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace milly {

// --- Shared small HUD helpers ---
// Color with additional opacity 0..1 (multiplies existing alpha).
inline Color withAlpha(Color c, float alpha) {
    c.a = static_cast<unsigned char>(std::clamp(alpha, 0.0f, 1.0f) * static_cast<float>(c.a));
    return c;
}
// Short key name of the action according to the player's actual bindings ("?" if unbound).
inline std::string keyFor(const HudExtras& extras, KeyAction action) {
    const int code = extras.settings ? extras.settings->keys[static_cast<std::size_t>(action)]
                                     : defaultKey(action);
    const std::string shortName = keyShortName(code);
    return shortName.empty() ? "?" : shortName;
}
// Seconds with one decimal place, e.g. "4.5" (negative values as 0.0).
inline std::string formatSeconds(float s) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(std::max(s, 0.0f)));
    return buf;
}

// Everything a HUD extension module needs for drawing (incl. SDF shapes on `hud`).
struct HudContext {
    Hud& hud;
    const GameState& s;
    const WeaponValues& weapon;
    const CameraData& camera;
    const HudExtras& extras;
    int width = 0;
    int height = 0;
    float m = 1.0f; // HUD scale (1.0 at 1080p, incl. settings.hudScale)
    float smallFont = 20.0f;
    float mediumFont = 30.0f;
    float largeFont = 56.0f;
    double gameTime = 0.0;
    bool isRange = false;
    bool hardcore = false;
};

// --- Track A: Lethal/Tactical/Field equipment, charge bars, [E] crate hint, C4 detonator, Stim ---
void drawHudEquipment(const HudContext& ctx);

// --- Track B: Special wave banners, HVT/supply contracts, rare loot/buffs, killstreaks & UAV ---
void drawHudEvents(const HudContext& ctx);

// --- Track C: 3D ping icons, screen-edge arrows, distance & downed-pistol hint ---
void drawHudPing(const HudContext& ctx);

// --- Phase-1 Bosses: EMP disruption, Phantom stun, Sentry aggro target & boss status ---
void drawHudBosses(const HudContext& ctx);

// --- Phase-2 BIG BOSS: Commander VEX (boss health bar, announcement, bodyguards, 2-wave buff) ---
void drawHudVex(const HudContext& ctx);

// --- New field upgrades & killstreaks (each group in its scene file) ---
struct NapalmTabletLayout {
    Rectangle tabletRect{};
    Rectangle mapRect{};
    NapalmMapBounds bounds{};

    Vector2 worldToScreen(float wx, float wz) const {
        const float spanX = std::max(bounds.maxX - bounds.minX, 1.0f);
        const float spanZ = std::max(bounds.maxZ - bounds.minZ, 1.0f);
        const float u = (wx - bounds.minX) / spanX;
        const float v = (wz - bounds.minZ) / spanZ;
        return {mapRect.x + u * mapRect.width, mapRect.y + v * mapRect.height};
    }
    bool insideMap(float sx, float sy) const {
        return sx >= mapRect.x && sx <= mapRect.x + mapRect.width &&
               sy >= mapRect.y && sy <= mapRect.y + mapRect.height;
    }
    Vec3 screenToWorld(float sx, float sy) const {
        const float u = std::clamp((sx - mapRect.x) / std::max(mapRect.width, 1.0f), 0.0f, 1.0f);
        const float v = std::clamp((sy - mapRect.y) / std::max(mapRect.height, 1.0f), 0.0f, 1.0f);
        return {bounds.minX + u * (bounds.maxX - bounds.minX), 0.0f,
                bounds.minZ + v * (bounds.maxZ - bounds.minZ)};
    }
};
NapalmTabletLayout computeNapalmTabletLayout(int renderWidth, int renderHeight, float hudScale,
                                             const NapalmMapBounds& bounds);

void drawHudFieldNew(const HudContext& ctx);     // client/scene_field_new.cpp
void drawHudKsAirstrike(const HudContext& ctx);  // client/scene_ks_airstrike.cpp
void drawHudKsTurret(const HudContext& ctx);     // client/scene_ks_turret.cpp
void drawHudKsJuggernaut(const HudContext& ctx); // client/scene_ks_juggernaut.cpp
void drawHudKsK9(const HudContext& ctx);         // client/scene_ks_k9.cpp
// Killstreak bar: is the player's new killstreak currently "ACTIVE"? (dispatcher; one ...HudActive per group)
bool killstreakHudActive(KillstreakKind kind, const HudContext& ctx);
bool ksAirstrikeHudActive(KillstreakKind kind, const HudContext& ctx);
bool ksTurretHudActive(KillstreakKind kind, const HudContext& ctx);
bool ksJuggernautHudActive(KillstreakKind kind, const HudContext& ctx);
bool ksK9HudActive(KillstreakKind kind, const HudContext& ctx);
// Dispatcher (hud.cpp calls only this)
void drawHudFieldKs(const HudContext& ctx);

} // namespace milly
