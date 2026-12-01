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

    bool operator==(const WeaponPose&) const = default;
};

struct WeaponModel {
    std::vector<WeaponPart> parts;
    float sightHeight = 0.0655f; // height of sight line above weapon center: eye aligns here when aiming
    Vec3 muzzle;                 // frontmost end of barrel (for muzzle flash)
    Vec3 sideRail;               // where laser or flashlight mount
    bool hasSideRail = false;
    Vec3 ejectionPort;           // right-side ejection port: where brass casings fly out (M5)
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
