// Converts the world state into what the renderer needs:
// camera, world instances, and near-camera instances (weapon in hand).
// All models are built from primitive shapes.
#pragma once

#include "client/arm_colors.h"
#include "client/renderer_types.h"
#include "client/settings.h"
#include "client/weapon_model.h"
#include "core/build.h"
#include "core/world.h"

#include <array>
#include <vector>

namespace milly {

struct PacketLobbyState; // core/net.h

struct SceneFrame {
    CameraData camera;
    std::vector<Instance> world;
    std::vector<Instance> nearView; // weapon and hands
    std::vector<SoftParticle> soft; // smoke, fire, dust
    Vec3 shadowCenter;
    float shadowRadius = 20.0f;
    FrameEffects effects; // thermal, flashlight
};

// Live look directly from mouse (takes effect immediately, not next tick).
struct LiveLook {
    bool active = false;
    float yaw = 0.0f, pitch = 0.0f;
    // Co-op spectator (bled out): default = 1st person, Space toggles 3rd person;
    // LMB/RMB cycles between living teammates.
    bool spectatorFirstPerson = true;
    int spectatorIndex = 0;
    // Co-op: lobby with each slot's loadout so teammates carry their actual weapon (parts, skin, charm).
    // nullptr = unknown (falls back to bare weapon).
    const PacketLobbyState* coopLobby = nullptr;
    // Player profile: own appearance (skin) for first-person arms. nullptr = default skin.
    const Appearance* ownAppearance = nullptr;
    // Interpolated visual time in seconds for smooth 3D animations at 165+ FPS.
    // Default -1.0 deterministically uses state.tick / 60.0 (test images & replays stay identical).
    double visualTime = -1.0;
    // Seconds since the local player toggled fire mode (< 0 = inactive).
    float fireModeToggleAge = -1.0f;
};

// Vertical FOV of the weapon in hand (degrees). Fixed so the weapon does not distort when changing world FOV.
inline constexpr float WEAPON_FOV = 50.0f;

void buildSceneFrame(const World& world, const WorldState& state, const Settings& settings,
                     float aspectRatio, const LiveLook& live, SceneFrame& frame);

// Where the weapon in hand currently ejects its casing: world position at the ejection port,
// and camera axes (for flight direction). Computed from tick state (not mouse) so replays match.
// For Akimbo weapons, leftHand selects left (true) vs right (false) weapon; ignored for single weapons.
// Returns false if no weapon is in hand.
struct EjectionPoint {
    Vec3 pos, right, up, forward;
};
bool ejectionPoint(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                   EjectionPoint* out, bool leftHand = false);

// On reload, the old magazine drops out once reload progress reaches this threshold (0..1).
inline constexpr float MAG_DROP_LONG_GUN = 0.36f, MAG_DROP_PISTOL = 0.20f;
// Same for the revolver: the ejector rod throws the empty cases out here (first round of a reload).
inline constexpr float REVOLVER_EJECT = 0.24f;
bool magazinePoint(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                   EjectionPoint* out, bool leftHand = false);

// Current muzzle position of the weapon in hand (for barrel smoke, tracers & muzzle light).
bool muzzlePoint(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                 EjectionPoint* out, bool leftHand = false);

// Number of parts in an enemy's weapon (for test run logs).
int enemyWeaponParts(const Values* values, EnemyType type);

// How strongly the scope (or thermal optic) vignette is blended in: 0 = not at all, 1 = full scope view.
float opticImageRatio(const WeaponValues& weapon, float aimRatio);

// Computes full weapon values of a co-op teammate (borrowed weapon if active, else lobby loadout, else bare).
WeaponValues computeTeammateWeapon(const Values& values, const TeammateState& t, const PacketLobbyState* lobby);
// Computes full weapon values from 1st-person spectator state.
WeaponValues computeSpectatorWeapon(const Values& values, const SpectatorState& sp, const PacketLobbyState* lobby);

// --- Workbench: 3D workshop stage, lighting & slot projection ----------------
enum class WorkbenchStageMode {
    Loadout,
    Switcher,
    Modify,
    Skins,
};

struct WorkbenchView {
    float yaw = 0.0f;  // around vertical axis (drag with mouse)
    float tilt = 0.0f;
    float zoom = 1.0f;
    // Brief install animation: jumps to 1 on attach and decays in ~1/3 s; installSlot highlights.
    float install = 0.0f;
    int installSlot = -1;
    WorkbenchStageMode stageMode = WorkbenchStageMode::Modify;
    WorkbenchStageMode prevMode = WorkbenchStageMode::Modify;
    float modeTransition = 1.0f; // 0 = still in prevMode, 1 = arrived at stageMode
    // Modify details: when the right details column is open, camera shifts slightly right
    // so the weapon centers in the free stage to its left and remains fully visible.
    bool detailsOpen = false;
    float detailsRatio = 0.0f;  // 0..1, smoothly follows
    float detailsOffset = 0.0f; // how far left the weapon shifts, in screen heights
    // Frame timing captured by updateWorkbenchStage for smooth client-side charm pendulum physics.
    float lastDt = 0.0f;
    bool instantFrame = false;
};

void setWorkbenchStageMode(WorkbenchView& view, WorkbenchStageMode mode, bool immediate = false);
void updateWorkbenchStage(WorkbenchView& view, float seconds, bool immediate = false);

Mood workbenchMood(WorkbenchStageMode mode = WorkbenchStageMode::Modify);
Mood workbenchMood(const WorkbenchView& view);

void buildWorkbenchFrame(const Values& values, const Build& build, const WorkbenchView& view, SceneFrame& frame,
                         WeaponClass weaponClass = WeaponClass::AssaultRifle, Mood* mood = nullptr,
                         const Loadout* loadout = nullptr);
// Template for weapon icons: bare weapon from the side, barrel pointing right, narrow FOV, no workshop.
void buildWeaponShapeFrame(const Values& values, WeaponClass weaponClass, SceneFrame& frame, bool withWeapon);

// Metadata of a weapon check-bench view (for 1 cm coordinate grid & reference overlay in tools/weapon_check.py).
struct WeaponCheckMeta {
    int partCount = 0;
    Vec3 aabbMin{};
    Vec3 aabbMax{};
    Vec3 center{};
    float fovDeg = 1.15f;
    float frameHeightMeters = 0.8f;
};

WeaponCheckMeta buildWeaponCheckFrame(const Values& values, const Build& build, WeaponClass weaponClass, int viewIndex,
                                      float aspectRatio, SceneFrame& frame, Mood* mood = nullptr);
void setCheckBenchSpecialWeapon(SpecialWeaponModel weapon);

// Projected 2D anchor of an attachment slot for the workbench (Modify view).
struct WorkbenchSlotProjection {
    Slot slot = Slot::Optic;
    bool available = false;
    bool functional = false;
    bool visible = false;
    bool preferTop = true;
    Vec3 worldPos;
    float normX = 0.0f;
    float normY = 0.0f;
    float screenX = 0.0f;
    float screenY = 0.0f;
    float depth = 0.0f;
};

struct WorkbenchProjection {
    std::array<WorkbenchSlotProjection, SLOT_COUNT> slots{};
    bool hasWeaponBounds = false;
    float weaponMinX = 0.0f, weaponMaxX = 0.0f;
    float weaponMinY = 0.0f, weaponMaxY = 0.0f;
    float weaponCenterX = 0.0f, weaponCenterY = 0.0f;
    CameraData camera;
};

WorkbenchProjection projectWorkbenchSlots(const Values& values, const Build& build, const WorkbenchView& view,
                                          WeaponClass weaponClass, float screenWidth, float screenHeight);

// Workbench building blocks for the main menu: same room, same camera, same weapon pose.
void addWorkshopProps(SceneFrame& frame, WorkbenchStageMode mode = WorkbenchStageMode::Modify);
void addWorkshopProps(SceneFrame& frame, const WorkbenchView& view);
Mat4 workbenchWeaponTransform(const WorkbenchView& view, WeaponClass weaponClass);
CameraData workbenchCamera(const WorkbenchView& view);
float workbenchTableRatio(const WorkbenchView& view);
Mat4 menuWeaponTransform(const WorkbenchView& view, WeaponClass weaponClass, float ratio, Vec3 tablePos, float tableYaw);
struct TableLoadoutCounts {
    int primary = 0, pistol = 0, grenades = 0, plates = 0;
};
TableLoadoutCounts addTableLoadout(SceneFrame& frame, const Values& values, const Loadout& loadout,
                                   const WorkbenchView& view, WeaponClass focusWeapon, float lift,
                                   const Build* focusBuildOverride = nullptr);

// Co-op player figure with their actual built primary weapon, standing calmly (3D lobby).
void addLobbyFigure(std::vector<Instance>& target, const Values& values, const Loadout& loadout, Vec3 pos, float yaw,
                    float breathe, const Appearance* appearance = nullptr);

// --- Player profile: skin and accessories of the player figure (client/scene_frame_player.cpp) ---
struct PlayerVisuals {
    static constexpr int COLORS = 11; // helmet, torso, hip, upper arm, forearm, thigh, shin, vest, pouches, backpack, gear
    unsigned int palette[COLORS] = {0x1E3D5C, 0x284B6E, 0x222B36, 0x314254, 0x3A4E62, 0x25303C,
                                    0x1E2630, 0x5D4530, 0x463424, 0x3C352B, 0x1D1E21}; // Default "SpecOps"
    std::string head, face, back;     // accessories (empty = none)
    unsigned int headColor = 0, faceColor = 0, backColor = 0;
    bool replacesHelmet = false;
    unsigned int band = 0x52C8FF;     // friendly-band emissive color on head (per skin; always orange when downed)
    bool female = false;              // female figure: ponytail hair, narrower waist, slimmer limbs
    unsigned int hair = 0x5A3A22;
};
PlayerVisuals playerVisualsFrom(const Values& values, const Appearance& appearance);
ArmColors armColorsFrom(const Values& values, const Appearance& appearance);
void addPlayerPart(std::vector<Instance>& world, std::vector<Instance>& emissive, const Mat4& transform, BodyPartKind kind,
                   const PlayerVisuals& visuals, bool downed, float time);
// Builds the standalone 3D instances of a profile accessory in local meters (single source of truth for
// GPU 3D accessory preview thumbnails). Returns false if accessoryId is not a known catalog accessory.
bool buildAccessoryModel(const Values& values, const std::string& accessoryId, std::vector<Instance>& outInstances,
                         Vec3* outCenter = nullptr);

// Projects a world point into normalized screen coordinates: x and y from 0 to 1, (0, 0) top-left.
// Returns false if the point is behind the camera.
bool projectPoint(const CameraData& camera, float aspectRatio, Vec3 point, float* x, float* y);

} // namespace milly
