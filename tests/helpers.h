// Shared helpers for game simulation tests.
#pragma once

#include "core/input.h"
#include "core/map.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

namespace test_helpers {

using namespace milly;

// Directory with the project's real config files. Tests run with the same values the game uses.
inline std::string configDir() {
    return std::string(MILLY_SOURCE_DIR) + "/config";
}

inline std::string readConfigFile(const std::string& name) {
    std::ifstream in(configDir() + "/" + name, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

inline std::shared_ptr<const Values> loadTestValues() {
    std::string err;
    const auto values = loadValues(configDir(), &err);
    if (!values) throw std::runtime_error("Values not readable: " + err);
    return std::make_shared<const Values>(*values);
}

// Like loadTestValues, but with a fixed number of soldiers.
inline std::shared_ptr<const Values> valuesWithSoldiers(int count) {
    Values values = *loadTestValues();
    values.soldier.count = count;
    return std::make_shared<const Values>(values);
}

inline Block wall(Vec3 center, Vec3 size) {
    Block b;
    b.center = center;
    b.size = size;
    return b;
}

// Steps the game for a number of ticks with the same keys and look angles.
inline void runTicks(Game& game, std::uint32_t keys, int ticks, float yaw = 0.0f, float pitch = 0.0f) {
    for (int i = 0; i < ticks; ++i) game.step({keys, yaw, pitch});
}

inline int seconds(float s) {
    return static_cast<int>(std::ceil(s * TICKS_PER_SECOND));
}

inline float flatSpeed(const Game& game) {
    const Vec3 v = game.state().player.moving; // actual velocity
    return std::sqrt(v.x * v.x + v.z * v.z);
}

inline int countEvents(const Game& game, EventKind kind) {
    int count = 0;
    for (const Event& e : game.events()) count += e.kind == kind ? 1 : 0;
    return count;
}

// Look angles to aim from the player's eye directly at a point.
struct AimAngles {
    float yaw = 0.0f, pitch = 0.0f;
};
inline AimAngles aimAt(const Game& game, Vec3 point) {
    const PlayerState& s = game.state().player;
    const Vec3 eye = s.pos + Vec3{0.0f, s.eyeHeight, 0.0f};
    const Vec3 d = point - eye;
    return {std::atan2(d.x, d.z), std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z))};
}

// A loadout containing this weapon with this build, placed in the same slot as in-game:
// primary weapons in the first slot, pistols and special weapons in the second.
inline Loadout loadoutWithWeapon(WeaponClass weaponClass, const Build& build = {}) {
    Loadout l;
    if (isPrimaryWeapon(weaponClass)) {
        l.primary = weaponClass;
    } else {
        l.secondary = weaponClass;
    }
    l.buildOf(weaponClass) = build;
    return l;
}

// Equips this weapon (key 2 if in the second slot) and waits until it is ready to fire.
// Returns false if the player does not have it equipped afterward; tests check this with REQUIRE
// so no measurement is accidentally performed on the wrong weapon.
inline bool equipWeapon(Game& game, WeaponClass weaponClass) {
    if (game.weapon().weaponClass != weaponClass) {
        game.step({BTN_WEAPON_2, 0.0f, 0.0f});
        for (int i = 0; i < 600 && game.state().player.swapRatio > 0.0f; ++i) game.step({0, 0.0f, 0.0f});
    }
    return game.weapon().weaponClass == weaponClass && game.state().weapon.weaponClass == static_cast<int>(weaponClass) &&
           game.state().player.swapRatio <= 0.0f;
}

} // namespace test_helpers
