// Internal scene_frame helpers shared across client/scene_frame*.cpp.
// Dedicated namespace milly::scene_internal so helpers never collide with milly::.
// Include only in scene_frame*.cpp files.
#pragma once

#include "client/scene_frame.h"
#include "core/figures.h"
#include "core/game_state.h"
#include "core/values.h"

#include <cstdint>
#include <string>
#include <vector>

namespace milly::scene_internal {

// --- Shared helpers (scene_frame.cpp and scene_frame_weapon.cpp) -------------------------------------

// Color of a hand grenade by its kind.
inline unsigned int grenadeColor(int kind) {
    if (kind == GRENADE_FLASH) return 0x8C9096;
    if (kind == GRENADE_SMOKE) return 0x5E6B55;
    if (kind == GRENADE_EMP) return 0x223854;
    if (kind == GRENADE_CRYO) return 0x4BB8E8;
    return 0x3B4A2E;
}

// Simple deterministic hash from an integer (for smoke plumes).
inline float hashFloat(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return static_cast<float>(x & 0xFFFFFFu) / 16777216.0f;
}

// --- scene_frame_figures.cpp: Figures and their weapons ----------------------------------------------

struct FigureMotion {
    Vec3 move;              // ground velocity in m/s (zero: legs straight as before)
    float pitch = 0.0f;     // look up (+) or down (-), radians
    float aim = 0.0f;       // 0..1: how much the weapon follows pitch
    float lookYaw = 0.0f;   // where the head looks relative to body (+ = left), radians
    float clock = 0.0f;     // running time in seconds for breathing (0: no breathing)
    float seed = 0.0f;      // per-figure offset so not all breathe in sync
    float sprint = -1.0f;   // 0..1; < 0: estimate from speed
};

unsigned int enemyColor(EnemyType type, BodyPartKind kind);
void reactToHit(FigurePose& pose, const SoldierState& s);
void refineEnemyPose(FigurePose& pose, const SoldierState& s, const FigureMotion& m);
void addEnemyPart(std::vector<Instance>& world, const Mat4& transform, BodyPartKind kind, EnemyType type, bool dummy,
                  bool armoredDummy, bool withHelmet, unsigned int baseColor, float flash, bool alive,
                  float fade, float time = 0.0f, bool gasMask = false, float frost = 0.0f);
void addShield(std::vector<Instance>& world, const SoldierState& soldier);
void drawEnemyWeapon(std::vector<Instance>& instances, const Values* values, EnemyType type, const Mat4& transform,
                     float fade = 0.0f, float spinAngle = 0.0f, float heat = 0.0f, bool pyroTankIntact = true,
                     bool pyroFlameActive = false, double gameTime = 0.0,
                     std::vector<Instance>* shadowless = nullptr, bool vexOverheated = false,
                     bool vexWarnLaser = false);
struct AkimboFigureFrames {
    Mat4 rightWeapon;
    Mat4 leftWeapon;
};

AkimboFigureFrames applyAkimboFigurePose(FigurePose& pose, const SoldierState& s, const FigureMotion& m,
                                         WeaponClass weaponClass, float reloadRatio = 0.0f);
bool drawTeammateWeapon(std::vector<Instance>& instances, const Values* values, const TeammateState& t,
                        const std::string* loadoutText, const Mat4& transform, Vec3* railWorld = nullptr,
                        OverdriveTempWeapon tempWeapon = OverdriveTempWeapon::None,
                        float muzzleFlashOverride = -1.0f);
void addCombatKnife(std::vector<Instance>& target, const Mat4& gripBase);
const WeaponModel& idleWeaponModel(const Values& values, const Build& build, WeaponClass weaponClass);

// --- scene_frame_weapon.cpp: Weapon in hand (1st person) ---------------------------------------------

bool buildWeaponView(const Values* values, const WeaponValues* weaponValues, const Build* weaponBuild, const GameState& s,
                     const CameraData& camera, std::vector<Instance>& nearView, Vec3* laserOrigin, Vec3* laserDir,
                     FrameEffects& effects, float fireModeToggleAge = -1.0f,
                     bool* hasSecondLaser = nullptr, Vec3* secondLaserOrigin = nullptr, Vec3* secondLaserDir = nullptr);
void buildMortarTargeter(const GameState& s, const CameraData& camera, double gameTime, bool roofBlocked,
                         bool targetValid, std::vector<Instance>& nearView, Vec3* laserOrigin, Vec3* laserDir);
void buildKnifeView(const GameState& s, const CameraData& camera, std::vector<Instance>& nearView,
                    bool isSpectator = false, float spectatorPhase = 0.0f, float spectatorSprint = 0.0f);

enum class WeaponPointKind { Ejection, Magazine, Muzzle };
bool pointOnWeapon(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                   WeaponPointKind kind, EjectionPoint* out, bool leftHand = false);

// --- scene_frame.cpp: Game camera --------------------------------------------------------------------
CameraData gameCameraInternal(const World& world, const GameState& s, const Settings& settings,
                              float aspectRatio, const LiveLook& live);

} // namespace milly::scene_internal
