// Visual appearance of the industrial yard:
// Procedural surfaces instead of measurement grid, non-colliding props (gates, fences, pipes,
// lamps, pallets, signs, forklifts, round tanks), dust motes in the hall light,
// and an industrial horizon backdrop.
// The game core and all collisions remain 100% unchanged.
#pragma once

#include "client/renderer.h"
#include "core/map.h"

#include <vector>

namespace milly {

// Appends all static parts of the industrial world (refined map blocks, props, and backdrop)
// to `target` (cached once for maximum frame rate).
// `shadowlessBackdrop`: receives distant horizon backdrop parts that should not cast shadows.
void addIndustrialWorld(const std::vector<Block>& blocks, std::vector<Instance>& target,
                        std::vector<Instance>& shadowlessBackdrop, bool fortress = false);

// Appends subtle dust motes in the hall light to `soft` (omitted in thermal vision).
void addHallDust(std::vector<SoftParticle>& soft, bool thermal);

} // namespace milly
