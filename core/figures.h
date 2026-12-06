// Articulated figures built from rigid parts animated in code.
// The core computes each part's world transform; the renderer draws them,
// and the core uses the exact same boxes as hitboxes.
#pragma once

#include "core/math.h"

#include <array>
#include <cstdint>

namespace milly {

enum class BodyPartKind : std::uint8_t {
    Head,
    Helmet,
    Chest,
    Hips,
    UpperArmLeft,
    LowerArmLeft,
    UpperArmRight,
    LowerArmRight,
    ThighLeft,
    ShinLeft,
    FootLeft,
    ThighRight,
    ShinRight,
    FootRight,
    Weapon,
};

inline constexpr int PARTS_PER_FIGURE = 15;
inline constexpr float VEX_SCALE_MAX = 4.5f;
inline constexpr float VEX_WIDTH_FACTOR = 1.18f; // noticeably wider torso, shoulders & stance
inline constexpr float VEX_DEPTH_FACTOR = 1.12f; // heavier chest/hip depth
// Virtual hitbox IDs for special parts (not in FigurePose).
inline constexpr int PART_SHIELD_PLATE = PARTS_PER_FIGURE;        // 15: Shieldbearer steel plate
inline constexpr int PART_SHIELD_WINDOW = PARTS_PER_FIGURE + 1;   // 16: Shieldbearer glass viewport
inline constexpr int PART_PYRO_TANK = PARTS_PER_FIGURE + 2;       // 17: Pyro fuel tank on back
inline constexpr int PART_TECHNICIAN_DRONE = PARTS_PER_FIGURE + 3; // 18: Technician hovering shield drone
inline constexpr int PART_VEX_ROCKET_POD = PARTS_PER_FIGURE + 4;  // 19: Commander VEX shoulder rocket pod
inline constexpr int PART_VEX_MODULE_LEFT = PARTS_PER_FIGURE + 5; // 20: Commander VEX left energy module
inline constexpr int PART_VEX_MODULE_RIGHT = PARTS_PER_FIGURE + 6; // 21: Commander VEX right energy module
inline constexpr int PART_VEX_ARMOR = PARTS_PER_FIGURE + 7;       // 22: Commander VEX breakable chest/shoulder armor

struct Figure {
    Vec3 pos;              // point between feet on the ground
    float yaw = 0.0f;      // facing direction (yaw, 0 = +Z)
    float walkPhase = 0.0f; // walk cycle phase; 2*PI = one stride
    float stride = 1.0f;   // 1 = walking, 0 = standing still
    float aim = 0.0f;      // 0 = weapon lowered, 1 = aiming
    float flinch = 0.0f;   // 1 right after hit, decays rapidly to 0
    float crouch = 0.0f;   // 0 = standing, 1 = crouched (behind cover)
    // Bulk: 0 = normal, 1 = Juggernaut in bomb suit (wider/deeper parts, full-face helmet).
    // Derived from enemy type (enemyBulk in game_state.h), not sent over the network.
    float bulk = 0.0f;
    // Uniform scale factor: 1.0 = normal, 0.5 = Mini-Invasion enemy (derived from SoldierState::mini).
    float scale = 1.0f;
    // Climb ratio (0 = normal, 1 = mantling over a ledge or onto a container).
    float climb = 0.0f;
    // Quadruped anatomy flag (EnemyType::K9). Derived from EnemyType, not sent over the network.
    bool quadruped = false;
};

struct FigurePart {
    BodyPartKind kind = BodyPartKind::Head;
    // Transforms a unit cube (edge length 1, centered at origin) into this part's world OBB.
    Mat4 world;
};

using FigurePose = std::array<FigurePart, PARTS_PER_FIGURE>;

// Computes the world transforms of all 15 parts from position, yaw, and walk phase.
// When figure.quadruped is true, delegates to computeK9Pose(figure) for compact quadruped hitboxes.
FigurePose computePose(const Figure& figure);

// Computes compact quadruped K9 dog hitboxes (low profile ~0.65-0.78 m tall, ~0.95 m long).
FigurePose computeK9Pose(const Figure& figure);

// Visual-only: adjusts the 6 leg parts so legs step in the actual movement direction
// (forward = 1, backward = -1, side = +1 left / -1 right).
// With forward = 1 and side = 0, produces the exact same legs as computePose.
// The game core never calls this: hitboxes always come from computePose(figure).
void applyWalkLegs(FigurePose& pose, const Figure& figure, float forward, float side);

// Interpolates between two figures (for smooth sub-tick rendering).
Figure lerp(const Figure& a, const Figure& b, float t);

// Ballistic shield of a Shieldbearer (Breacher): 4 steel frame plates around the viewport
// plus the glass viewport itself. Core hitboxes and 3D renderer use the exact same boxes.
struct ShieldGeometry {
    Mat4 frame;       // origin & rotation of shield center (unscaled; +X left, +Y up, +Z forward)
    Mat4 plateBottom; // main plate below viewport (leaves feet/shins exposed)
    Mat4 plateTop;    // top rim above viewport
    Mat4 plateLeft;   // left frame beside viewport
    Mat4 plateRight;  // right frame beside viewport
    Mat4 window;      // ballistic glass viewport in front of head
};

// Computes exact ballistic shield geometry.
// open: 0 = frontal guard, 1 = staggered wide open to the side.
ShieldGeometry computeShield(const Figure& figure, float open = 0.0f);

// Fuel tank on the Pyro's back: core hitbox (PART_PYRO_TANK) and 3D model share exact geometry.
struct PyroTankGeometry {
    Mat4 frame; // origin & rotation of tank center (unscaled; +X left, +Y up, +Z forward)
    Mat4 box;   // hitbox OBB (unit cube -> tank OBB on back)
    Vec3 center; // world center of tank (for explosion & smoke VFX)
};
PyroTankGeometry computePyroTank(const Figure& figure);

// Hovering shield drone above the Technician's shoulder: core hitbox & 3D model share exact geometry.
struct DroneGeometry {
    Mat4 frame;  // origin & rotation of drone (unscaled)
    Mat4 box;    // drone hitbox OBB
    Vec3 center; // world center of hovering drone
};
DroneGeometry computeTechnicianDrone(const Figure& figure);

// Breakable modules on Commander VEX (BIG BOSS): core hitboxes & 3D model share exact geometry.
struct VexModuleGeometry {
    Mat4 frame;  // origin & rotation of module center (unscaled; +X left, +Y up, +Z forward)
    Mat4 box;    // module hitbox OBB
    Vec3 center; // world center of module
};
VexModuleGeometry computeVexRocketPod(const Figure& figure);
VexModuleGeometry computeVexEnergyModule(const Figure& figure, bool left);
VexModuleGeometry computeVexArmor(const Figure& figure);

} // namespace milly
