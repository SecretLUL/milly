// Milly v4.0 "Operation Fortress" 3D world visuals:
// - Rising steel sector gates (with sparks, hazard stripes, pooled progress beacons, and skull emblems on C/D)
// - All 23 fixed fortification build pad octagonal steel floor mounts (Choke / Defense / Heavy)
// - All 14 procedural 3D structure families & 28 Tier-3 Path A / Path B forms (Lv.1 -> Lv.2 -> Lv.3 A/B)
// - Diegetic 3D status cues (HP bar, EMP arcs, Overcharge glow, <40% HP smoke/sparks, 3s rebuild hologram)
// - Dynamic point lights for active gate sparks, breach beacons, and firing turrets/giant cannons.
#pragma once

#include "client/scene_frame.h"
#include "core/game_state.h"
#include "core/world.h"

#include <vector>

namespace milly {

void drawFortressWorld(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                       SceneFrame& frame, std::vector<Instance>& shadowless);

void appendFortressLights(const GameState& s, SceneFrame& frame, double visualTime);

} // namespace milly
