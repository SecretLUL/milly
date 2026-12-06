// Dispatcher for rendering new field upgrades & killstreaks.
// scene_frame.cpp, main.cpp, and hud.cpp call only these functions; they forward to the 4 group files
// (scene_field_new.cpp, scene_ks_airstrike.cpp, scene_ks_turret.cpp, scene_ks_juggernaut.cpp).
#include "client/hud_extras.h"
#include "client/scene_extras.h"

namespace milly {

void appendSceneFieldKs(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                        SceneFrame& frame, std::vector<Instance>& shadowless) {
    appendSceneFieldNew(world, s, camera, gameTime, frame, shadowless);
    appendSceneKsAirstrike(world, s, camera, gameTime, frame, shadowless);
    appendSceneKsTurret(world, s, camera, gameTime, frame, shadowless);
    appendSceneKsJuggernaut(world, s, camera, gameTime, frame, shadowless);
    appendSceneKsK9(world, s, camera, gameTime, frame, shadowless);
}

void appendFieldKsLights(const GameState& s, SceneFrame& frame, double visualTime) {
    appendFieldNewLights(s, frame, visualTime);
    appendKsAirstrikeLights(s, frame, visualTime);
    appendKsTurretLights(s, frame, visualTime);
    appendKsJuggernautLights(s, frame, visualTime);
    appendKsK9Lights(s, frame, visualTime);
}

bool drawFirstPersonFieldKs(const World& world, const GameState& sView, const GameState& sWorld,
                            const CameraData& camera, double targetTime, SceneFrame& frame) {
    if (drawFirstPersonKsAirstrike(world, sView, sWorld, camera, targetTime, frame)) return true;
    if (drawFirstPersonKsJuggernaut(world, sView, camera, targetTime, frame)) return true;
    if (drawFirstPersonForbiddenMinigun(sView, camera, targetTime, frame)) return true;
    return drawFirstPersonVexCannon(sView, camera, targetTime, frame);
}

void drawHudFieldKs(const HudContext& ctx) {
    drawHudFieldNew(ctx);
    drawHudKsTurret(ctx);
    drawHudKsJuggernaut(ctx);
    drawHudKsK9(ctx);
    // Drawn last so the Napalm Tactical Map Tablet overlay renders cleanly above Juggernaut visor & turret markers.
    drawHudKsAirstrike(ctx);
}

bool killstreakHudActive(KillstreakKind kind, const HudContext& ctx) {
    switch (kind) {
    case KillstreakKind::JammerPulse:
    case KillstreakKind::Napalm:
        return ksAirstrikeHudActive(kind, ctx);
    case KillstreakKind::PlayerSentry:
    case KillstreakKind::HunterDrones:
        return ksTurretHudActive(kind, ctx);
    case KillstreakKind::JuggernautSuit:
        return ksJuggernautHudActive(kind, ctx);
    case KillstreakKind::K9Unit:
        return ksK9HudActive(kind, ctx);
    default:
        return false;
    }
}

} // namespace milly
