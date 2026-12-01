// A simple bot for the "spiel" scene: walks around the test map, aims at
// the nearest soldier and shoots. This produces a recording that can be
// played back like a human's.
//
// Purpose: playback comparisons and benchmarks should cover real combat (hits,
// kills, falling bodies, damage, death, and restart), not just walking around.
#pragma once

#include "core/build.h"
#include "core/input.h"
#include "core/values.h"

#include "core/math.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace milly {

class Game;

// Bot for wave mode (M3): finds enemies via navigation paths, shoots,
// throws grenades, stabs, and inserts plates. Computes tick by tick so it can
// also play live (NAS load test). Same seed and same game yield identical inputs.
class WaveBot {
public:
    explicit WaveBot(std::uint64_t seed);
    Input next(const Game& game);

private:
    std::uint64_t rngState_;
    float rand();
    bool started_ = false;
    float yaw_ = 0.0f, pitch_ = 0.0f;
    int strafeRem_ = 0;
    std::uint32_t strafe_ = 0;
    int pathTimer_ = 0;
    std::vector<Vec3> path_;
    int grenadeTimer_ = 600, tacticalTimer_ = 900, knifeTimer_ = 0;
    int holdGrenade_ = 0;
    std::uint32_t grenadeBtn_ = 0;
    int stuckRem_ = 0;
    int switchTimer_ = 0; // M4: wait briefly after a weapon switch
    Vec3 lastPos_;
    Vec3 wanderTarget_;
    bool hasWanderTarget_ = false;
};

// Same values, same seed, and same build yield the same recording.
// scene: "spiel" (test map with soldiers), "schiessstand" (dummies), or
// "wellen" (wave mode on the industrial site, with WaveBot).
// build: weapon attachments. If it has an underbarrel or fire-mode conversion,
// the bot also uses keys X and V.
Recording generateCombatRecording(std::shared_ptr<const Values> values, std::uint64_t seed, int ticks,
                                    const std::string& scene = "spiel", const Build& build = {});
// M4: with full loadout (primary weapon, pistol, builds). Outside wave mode,
// the bot also regularly switches weapons (keys 1, 2, scroll wheel).
Recording generateCombatRecording(std::shared_ptr<const Values> values, std::uint64_t seed, int ticks,
                                    const std::string& scene, const Loadout& loadout);

} // namespace milly
