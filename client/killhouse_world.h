// Visual appearance of the Killhouse / Training Hall (1v1 PvP):
// Procedural concrete/wood/plywood surfaces, steel roof trusses, bright industrial overhead lights,
// wooden framing studs, sandbag details, blue/orange spawn accents, and dynamic tiebreaker zone ring.
// Collisions in core/map_killhouse.cpp remain 100% unchanged.
#pragma once

#include "client/renderer.h"
#include "core/map.h"

#include <vector>

namespace milly {

// Appends all static parts of the indoor Killhouse training hall to `target` (casts shadows)
// and `shadowless` (roof slab, steel trusses, overhead light panels so interior stays brightly lit).
void addKillhouseWorld(const std::vector<Block>& blocks, std::vector<Instance>& target,
                       std::vector<Instance>& shadowless);

// Appends the dynamic center tiebreaker zone perimeter ring & corner beacons.
// overtimeActive: true when the 15 s Overtime capture phase is live.
// captureProgress: 0..1 capture bar fill.
// contested: true when both players are inside the zone.
// capturedByEnemy: true if the opponent is currently holding the zone (red pulse instead of cyan/gold).
void addKillhouseZoneVisual(std::vector<Instance>& shadowless, float visualTime, bool overtimeActive,
                            float captureProgress, bool contested, bool capturedByEnemy);

} // namespace milly
