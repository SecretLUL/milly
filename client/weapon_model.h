// 3D weapon model with all equipped attachments, built from primitive parts
// (PLAN.md, Section 5: "Every attachment is visible on the weapon").
//
// The same model is used for the first-person weapon in hand and for the workbench.
// Which shape a part has is determined by its `model` entry in attachments.toml.
#pragma once

#include "client/shapes.h"
#include "core/build.h"
#include "core/math.h"
#include "core/values_types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Explicit flags for the automated 3D geometry checker (no effect on rendering).
enum PartFlag : std::uint8_t {
    PART_DEFAULT = 0,
    PART_ALLOW_FLOAT = 1u << 0,      // e.g. red dot reticle, ejected magazine, single shell while loading, hands
    PART_SKIP_SKIN_CHECK = 1u << 1,
    PART_SKIP_ZFIGHT_CHECK = 1u << 2,
};

// A single part in weapon space: x = right, y = up, z = forward (toward muzzle).
struct WeaponPart {
    Mat4 transform; // places unit shape at position, orientation, and scale
    unsigned int color = 0x808080;
    InstanceKind kind = InstanceKind::Normal;
    Shape shape = Shape::Box;
    std::uint8_t flags = PART_DEFAULT;
};

// Dynamic pose parameters of the weapon.
struct WeaponPose {
    float magDrop = 0.0f;            // 0 = magazine seated, 1 = fully pulled out (reloading)
    float bipodRatio = 0.0f;         // 0 = folded, 1 = deployed
    bool stockVisible = true;        // when aiming down sights, stock would cover the camera
    bool hands = true;               // draw hands and forearms (hidden in workbench)
    bool underbarrelActive = false;  // left hand grips the underbarrel weapon
    float pumpRatio = 0.0f;          // shotgun: pump pulled back (M4)
    // --- M5a, Step 4 (all values at rest: how workbench and enemy weapons look) ---
    float bolt = 0.0f;               // bolt / slide: 0 = forward, 1 = fully back (firing, empty pistol)
    bool magRemoved = false;         // old magazine dropped out, new one not inserted yet
    float handDrop = -1.0f;          // pistol: how far left hand reaches down (-1 = same as magazine)
    float shell = -1.0f;             // shotgun: progress of a shell being loaded (-1 = not loading)
    float chargingHandle = 0.0f;     // chambering: charging handle pulled back (0 = forward, 1 = fully back)
    float handCharging = 0.0f;       // chambering: left hand on charging handle / slide (0..1)
    // --- M5b, Step 10 ---
    float charmSwing = 0.0f;         // lateral charm swing (radians, from moving/looking)
    float charmTilt = 0.0f;          // slight forward/backward swing
    // --- Primary reload articulation (all 0.0f at rest: workbench & enemy weapons unchanged) ---
    float magTilt = 0.0f;            // magazine pitch rock angle in radians (negative = bottom rocks forward)
    float magLift = 0.0f;            // secondary mag lift/slide factor (P90 top-mag unseat height)
    float topCover = 0.0f;           // hinged feed-tray top cover open ratio 0..1 (M249 LMG)
    float beltFeed = 0.0f;           // belt-feed lift/unseat ratio 0..1 (M249 LMG: 0 = seated, 1 = off tray)
    float boltLift = 0.0f;           // independent bolt-handle rotation lift 0..1 (L115A3 sniper)
    float handAux = 0.0f;            // weapon-specific auxiliary hand/mechanism blend 0..1 (bolt catch, top cover, HK lock, P90 slap, Vector unfold, shotgun loop)
    float handAuxAlt = 0.0f;         // secondary auxiliary phase/depth (bolt-catch press, HK slap windup, LMG belt hand, shotgun return)
    float breakOpen = 0.0f;          // hinge open ratio 0..1 (Browning 725 barrels pitch open, revolver cylinder swings out)
    // --- Revolver cylinder (neutral at rest; the left hand runs along handAux, see REVOLVER_HAND_* below) ---
    float ejector = 0.0f;            // ejector star pushed out of the open cylinder 0..1 (lifts the cases)
    float drumTurn = 0.0f;           // indexing lag in chambers: 1 = still one chamber behind, 0 = next empty chamber lined up
    int drumRounds = -1;             // rounds in the open cylinder (-1 = every chamber still holds a case)
    // --- RPG-7 loading from the rocket bag (neutral at rest; left hand runs along handAux, see RPG_HAND_* below;
    //     magTilt = rocket turned about its axis before it locks) ---
    float rocketBag = 0.0f;          // 0 = bag on the back, 1 = pulled to the front
    int bagRockets = 0;              // rockets staying in the bag besides the one being loaded

    bool operator==(const WeaponPose&) const = default;
};

// Left-hand stations of the revolver reload; WeaponPose::handAux glides from one to the next.
inline constexpr float REVOLVER_HAND_GRIP = 0.0f, REVOLVER_HAND_EJECTOR = 1.0f, REVOLVER_HAND_POUCH = 2.0f,
                       REVOLVER_HAND_ALIGN = 3.0f, REVOLVER_HAND_SEATED = 4.0f, REVOLVER_HAND_CLOSE = 5.0f,
                       REVOLVER_HAND_BACK = 6.0f;

// The same for the RPG-7: hand to the bag, onto the warhead, rocket in front of the muzzle, rocket seated.
inline constexpr float RPG_HAND_GRIP = 0.0f, RPG_HAND_BAG = 1.0f, RPG_HAND_GRAB = 2.0f, RPG_HAND_ALIGN = 3.0f,
                       RPG_HAND_SEATED = 4.0f, RPG_HAND_BACK = 5.0f;
// Where the launcher is held while loading (camera space, angles as in HandTransform). The model needs this too:
// bag and left shoulder belong to the body, not to the launcher.
inline constexpr Vec3 RPG_LOAD_POS{0.200f, -0.170f, 0.240f};
inline constexpr float RPG_LOAD_YAW = -0.72f, RPG_LOAD_PITCH = -0.10f, RPG_LOAD_ROLL = -0.10f;

struct WeaponModel {
    std::vector<WeaponPart> parts;
    float sightHeight = 0.0655f; // height of sight line above weapon center: eye aligns here when aiming
    Vec3 muzzle;                 // frontmost end of barrel (for muzzle flash)
    Vec3 sideRail;               // where laser or flashlight mount
    bool hasSideRail = false;
    Vec3 ejectionPort;           // right-side ejection port: where brass casings fly out (M5)
    // Charm pendulum metadata (filled automatically by drawCharmAt; zero overhead when no charm is equipped).
    bool hasCharm = false;
    Vec3 charmPivot{};                       // exact hinge/eyelet pivot point in weapon space
    Vec3 charmOutward{-1.0f, 0.0f, 0.0f};    // unit vector pointing outward away from the weapon hull
    float charmScale = 1.0f;                 // scale factor of the charm (e.g. 0.85 for pistols)
    std::size_t charmMountBegin = 0;         // first fixed mount hardware part index
    std::size_t charmPartBegin = 0;          // first swinging charm part index (jump ring, chain, pendant)
    std::size_t charmPartEnd = 0;            // one-past-last swinging charm part index
};

// Client-side damped 3D spherical pendulum for hanging weapon charms (strictly visual, never touches core/).
// Pulls downward under world gravity, reacts to weapon motion/rotation/player inertia/recoil,
// and strictly clamps against the weapon's outward hull clearance plane so the charm never clips.
struct CharmPendulum {
    Vec3 dirWorld{0.0f, -1.0f, 0.0f}; // unit hanging vector from pivot to charm bob in world space
    Vec3 velWorld{0.0f, 0.0f, 0.0f};  // tangential angular velocity of dirWorld (1/s) in world space
    Vec3 prevPivotWorld{};
    Vec3 prevPivotVelWorld{};
    bool initialized = false;

    void reset() {
        dirWorld = {0.0f, -1.0f, 0.0f};
        velWorld = {0.0f, 0.0f, 0.0f};
        prevPivotWorld = {};
        prevPivotVelWorld = {};
        initialized = false;
    }

    // Instantly settles the charm into static gravity equilibrium for `weaponTransform`.
    void settle(const Mat4& weaponTransform, Vec3 charmPivotLocal, Vec3 charmOutwardLocal);

    // Advances the damped spherical pendulum by `dt` seconds.
    // `extraAccelWorld` adds external accelerations (m/s^2, world space) such as player movement & wind.
    void step(const Mat4& weaponTransform, Vec3 charmPivotLocal, Vec3 charmOutwardLocal, float dt,
              Vec3 extraAccelWorld = {}, float effectiveLength = 0.072f, float damping = 4.2f);

    // Adds an instantaneous velocity kick (e.g. shot recoil or slide start), projected tangent to dirWorld.
    void addImpulse(Vec3 impulseWorld);

    // Returns the weapon-local transform around `charmPivotLocal` that rotates the rest-pose charm
    // (hanging straight along local -Y) into its current simulated direction.
    Mat4 localTransform(const Mat4& weaponTransform, Vec3 charmPivotLocal) const;
};

// Builds the model from equipped parts (in any order). Each weapon has its own
// base silhouette; parts attach at their mount points (M4).
void buildWeaponModel(const std::vector<const AttachmentValues*>& parts, const WeaponPose& pose,
                      WeaponModel& model, WeaponClass weaponClass = WeaponClass::AssaultRifle);

// Where a slot sits on the weapon (for clickable workbench markers).
Vec3 slotAnchor(Slot slot, WeaponClass weaponClass = WeaponClass::AssaultRifle);

// Extracted RPG-7 model (client/weapons/rpg.cpp, Track A).
void buildRpg(const std::vector<const AttachmentValues*>& parts, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorRpg(Slot slot);
// Overdrive M5 temporary Quad-Salvo RPG model (client/weapons/rpg.cpp).
void buildForbiddenQuadRpg(const WeaponPose& pose, WeaponModel& model);
// Helper for CamoPattern -> InstanceKind.
InstanceKind camoPatternToInstanceKind(CamoPattern pattern);

// --- Special weapons (29.11.2026) ---------------------------------------------------------------------------
// 3D models without a WeaponClass: not selectable in workbench, no attachments, no skins, no weapon XP.
// The ID is used for --check-weapons, --test-workbench-weapon (tools/weapon_check.py) and
// tools/icons_from_model.py. Register new special weapons here and in weapon_model.cpp (buildSpecialWeaponModel).
enum class SpecialWeaponModel : std::uint8_t {
    None = 0,
    Minigun = 1, // Juggernaut Suit & Juggernaut enemy (group "juggernaut", client/weapons/minigun.cpp)
};
inline constexpr int SPECIAL_WEAPON_MODEL_COUNT = 1; // excluding None
const char* specialWeaponModelId(SpecialWeaponModel w);
std::optional<SpecialWeaponModel> specialWeaponModelFromId(const std::string& id);
void buildSpecialWeaponModel(SpecialWeaponModel w, const WeaponPose& pose, WeaponModel& model);

// Minigun (client/weapons/minigun.cpp, group "juggernaut"): first-person suit & testbench model
// (barrelSpin: rotation angle of the 6-barrel cluster in radians).
void buildMinigun(const WeaponPose& pose, WeaponModel& model, float barrelSpin = 0.0f);
// Enemy minigun receiver body (without the 6 spinning barrels), in weapon coordinates.
void buildEnemyMinigunBody(std::vector<WeaponPart>& parts);

} // namespace milly
