// The game world: everything that changes per tick and the rules for it.
// Runs without graphics. The renderer only reads the state.
#pragma once

#include "core/build.h"
#include "core/input.h"
#include "core/event.h"
#include "core/figures.h"
#include "core/map.h"
#include "core/math.h"
#include "core/game_state.h"
#include "core/values.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace milly {

class Game;

enum class Scene {
    Probe,     // a cube, look around, test tone (M0.5)
    Stress,    // 50 walking figures (stress test, PLAN.md section 11)
    Game,      // the feel prototype: test map, movement, weapon, soldiers (M1)
    Range,     // firing range to try out attachments (M2); same rules as Game
    Waves,     // classic wave survival on the industrial site (M3); killstreaks + Overdrive
    Fortress,  // Operation Fortress base-defense & economy mode on expanded industrial site (v4.0)
    Pvp1v1,    // 1v1 PvP duel in the indoor Killhouse training hall (Phase 3)
};

// Industrial-site wave survival scenes (Classic Waves and Operation Fortress).
inline bool isWaveScene(Scene scene) {
    return scene == Scene::Waves || scene == Scene::Fortress;
}

// Scenes with game rules (movement, weapon, enemies, or dummies).
inline bool hasGameRules(Scene scene) {
    return scene == Scene::Game || scene == Scene::Range || scene == Scene::Waves || scene == Scene::Fortress ||
           scene == Scene::Pvp1v1;
}

std::optional<Scene> sceneFromName(const std::string& name);
const char* nameOf(Scene scene);

inline constexpr float EYE_HEIGHT = 1.7f; // Probe and stress test

// Stress test: specifications from PLAN.md, section 11.
inline constexpr int STRESS_FIGURES = 50;
inline constexpr float STRESS_CIRCLE_RADIUS = 12.0f;
inline constexpr float GROUND_SIZE = 100.0f;

// Player of Probe and Stress scenes (the Game scene has its own state).
struct Player {
    Vec3 pos; // feet
    float yaw = 0.0f;
    float pitch = 0.0f;
};

struct WorldState {
    std::uint64_t tick = 0;
    Player player;
    float cubeAngle = 0.0f;     // the Probe cube rotates slowly
    std::vector<Figure> figures; // stress test figures
    GameState game;              // only populated in Game/Range/Waves scenes
};

class World {
public:
    // values: required for Game and Range scenes; others don't need it.
    // build: weapon attachments (only Game and Range).
    World(Scene scene, std::uint64_t seed, std::shared_ptr<const Values> values = nullptr, const Build& build = {});
    // M4: with full loadout (primary weapon, pistol, builds, tactical grenade).
    World(Scene scene, std::uint64_t seed, std::shared_ptr<const Values> values, const Loadout& loadout);
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Advances the simulation by exactly one tick.
    void step(const Input& input);

    Scene scene() const { return scene_; }
    std::uint64_t seed() const { return seed_; }
    const WorldState& state() const { return state_; }
    const std::vector<Block>& blocks() const { return blocks_; }
    // Events of the last tick.
    const std::vector<Event>& events() const { return events_; }

    // Apply new values (Game scene only).
    void setValues(std::shared_ptr<const Values> values);
    // Direct access to the Game rules (for tests), otherwise nullptr.
    Game* game() { return game_.get(); }
    const Game* game() const { return game_.get(); }
    // Current values of the Game scene, otherwise nullptr.
    const Values* values() const;
    // New build from the workbench (Game and Range only).
    void setBuild(const Build& build);
    // New loadout from the workbench (M4).
    void setLoadout(const Loadout& loadout);
    // Copies the state from the game rules (after changes via game(), e.g. in tests).
    void refreshState();
    // Co-op client: applies a client tick along with merged events.
    void finishCoopClientStep(std::vector<Event> events);
    // Build and values of the weapon in hand, otherwise nullptr.
    const Build* build() const;
    const WeaponValues* weapon() const;
    // Full loadout (M4), otherwise nullptr.
    const Loadout* loadout() const;
    // Does the map have dummies and damage numbers (firing range)?
    bool damageNumbers() const;

    // Where the rotating Probe cube stands (center) and how big it is.
    static Vec3 cubeCenter() { return {0.0f, 0.75f, 6.0f}; }
    static float cubeSize() { return 1.5f; }

    // A number summarizing the entire state. Two runs with the same
    // checksum ran identically at their core.
    std::uint64_t checksum() const;

private:
    void stepProbe(const Input& input);
    void placeFigures();

    Scene scene_;
    std::uint64_t seed_;
    WorldState state_;
    std::vector<Block> blocks_;
    std::vector<Event> events_;
    std::vector<float> phaseOffsets_; // per figure, from seed
    std::uint32_t prevButtons_ = 0;
    std::unique_ptr<Game> game_;
};

// Interpolated state between two ticks (for smooth intermediate frames).
WorldState mix(const WorldState& a, const WorldState& b, float t);

} // namespace milly
