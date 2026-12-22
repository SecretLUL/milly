// Scene frame: workbench stage (profiles, workshop, slot projection, table loadout, camera), weapon shape and
// weapon inspection render including test-bench special weapon.
#include "client/scene_frame.h"
#include "client/color.h"

#include "client/industrial_world.h"
#include "client/scene_extras.h"
#include "client/scene_frame_internal.h"
#include "client/weapon_model.h"
#include "core/figures.h"
#include "core/net.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace milly {

using namespace scene_internal;

// --- Workbench ----------------------------------------------------------------

namespace {

// Center of the floating weapon directly under the warm workshop ceiling spotlight.
const Vec3 WORKBENCH_WEAPON{0.0f, 1.30f, -2.00f};
// Resting position of the weapon on the rubber mat in the darkened loadout main menu (fallback without loadout).
const Vec3 WORKBENCH_TABLE_POS{-0.20f, 0.877f, -2.36f};
constexpr float WORKBENCH_MAT_TOP = 0.832f;     // Top surface of the rubber mat (identical to menu scene)
constexpr float WORKBENCH_MODE_DURATION = 0.32f;  // Seconds for smooth stage transitions
constexpr float WORKBENCH_DETAILS_DURATION = 0.24f; // Seconds until weapon slides aside for details column

struct StageProfile {
    Vec3 eye;
    float yaw = PI;
    float pitch = 0.0f;
    float baseFov = 34.0f;
    float tableRatio = 0.0f;    // 1 = rests on workbench mat (Loadout), 0 = floats in spotlight
    float lightFactor = 1.0f;   // Brightness of studio lights (Loadout darkened)
    float coneOpacity = 0.085f; // Strength of volumetric spotlight cone
    float weaponYawOffset = 0.0f; // optional slight angle in selector
    float weaponTiltOffset = 0.0f;
    float scaleFactor = 1.0f;
};

StageProfile profileFor(WorkbenchStageMode mode) {
    switch (mode) {
    case WorkbenchStageMode::Loadout: {
        StageProfile p;
        p.eye = {-0.04f, 1.92f, -0.96f};
        p.yaw = PI;
        p.pitch = -0.706f;
        p.baseFov = 48.0f;
        p.tableRatio = 1.0f;
        p.lightFactor = 0.56f;
        p.coneOpacity = 0.042f;
        p.scaleFactor = 1.0f;
        return p;
    }
    case WorkbenchStageMode::Switcher: {
        StageProfile p;
        p.eye = {0.0f, 1.28f, 0.24f};
        p.yaw = PI + 0.255f;
        p.pitch = -0.080f;
        p.baseFov = 36.0f;
        p.tableRatio = 0.0f;
        p.lightFactor = 1.02f;
        p.coneOpacity = 0.058f;
        p.weaponYawOffset = -0.10f;
        p.weaponTiltOffset = 0.03f;
        p.scaleFactor = 0.96f;
        return p;
    }
    case WorkbenchStageMode::Skins: {
        StageProfile p;
        p.eye = {0.0f, 1.28f, 0.02f};
        p.yaw = PI;
        p.pitch = -0.084f;
        p.baseFov = 33.5f;
        p.tableRatio = 0.0f;
        p.lightFactor = 1.04f;
        p.coneOpacity = 0.048f;
        p.scaleFactor = 1.02f;
        return p;
    }
    case WorkbenchStageMode::Modify:
    default: {
        StageProfile p;
        p.eye = {0.0f, 1.30f, 0.0f};
        p.yaw = PI;
        p.pitch = 0.0f;
        p.baseFov = 28.5f;
        p.tableRatio = 0.0f;
        p.lightFactor = 1.0f;
        p.coneOpacity = 0.052f;
        p.scaleFactor = 1.0f;
        return p;
    }
    }
}

StageProfile lerpProfile(const StageProfile& a, const StageProfile& b, float t) {
    const float u = smoothstep(t);
    StageProfile p;
    p.eye = lerp(a.eye, b.eye, u);
    p.yaw = lerp(a.yaw, b.yaw, u);
    p.pitch = lerp(a.pitch, b.pitch, u);
    p.baseFov = lerp(a.baseFov, b.baseFov, u);
    p.tableRatio = lerp(a.tableRatio, b.tableRatio, u);
    p.lightFactor = lerp(a.lightFactor, b.lightFactor, u);
    p.coneOpacity = lerp(a.coneOpacity, b.coneOpacity, u);
    p.weaponYawOffset = lerp(a.weaponYawOffset, b.weaponYawOffset, u);
    p.weaponTiltOffset = lerp(a.weaponTiltOffset, b.weaponTiltOffset, u);
    p.scaleFactor = lerp(a.scaleFactor, b.scaleFactor, u);
    return p;
}

StageProfile activeStageProfile(const WorkbenchView& view) {
    const StageProfile target = profileFor(view.stageMode);
    if (view.modeTransition >= 0.999f || view.prevMode == view.stageMode) return target;
    return lerpProfile(profileFor(view.prevMode), target, view.modeTransition);
}

// Weapon transform in the workbench: camera looks toward -Z, muzzle points right.
// Small weapons are shown larger so parts are clearly visible (M4).
void workbenchDimensions(WeaponClass wClass, Vec3* pivotOut, float* sizeOut) {
    Vec3 pivot{0.0f, -0.03f, 0.13f}; // roughly the center of the weapon
    float size = 1.04f;
    if (actsLike(wClass, WeaponClass::Smg)) {
        pivot = {0.0f, -0.03f, 0.06f};
        size = 1.18f;
    } else if (actsLike(wClass, WeaponClass::Shotgun)) {
        pivot = {0.0f, -0.02f, 0.10f};
        size = 0.88f;
    } else if (actsLike(wClass, WeaponClass::Pistol)) {
        pivot = {0.0f, -0.04f, 0.06f};
        size = 2.25f;
    } else if (actsLike(wClass, WeaponClass::Sniper)) {
        pivot = {0.0f, -0.02f, 0.26f}; // long rifle incl. suppressor cleanly framed
        size = 0.76f;
    } else if (actsLike(wClass, WeaponClass::Lmg)) {
        pivot = {0.0f, -0.03f, 0.14f};
        size = 0.88f;
    } else if (actsLike(wClass, WeaponClass::GrenadeLauncher)) {
        pivot = {0.0f, 0.00f, 0.04f};
        size = 1.04f;
    } else if (actsLike(wClass, WeaponClass::Dmr)) {
        pivot = {0.0f, -0.02f, 0.15f};
        size = 0.90f;
    } else if (actsLike(wClass, WeaponClass::AssaultRifleSilenced)) {
        pivot = {0.0f, -0.02f, 0.12f};
        size = 0.96f;
    } else if (actsLike(wClass, WeaponClass::Deagle)) {
        pivot = {0.0f, -0.04f, 0.08f};
        size = 1.98f;
    } else if (actsLike(wClass, WeaponClass::Revolver)) {
        pivot = {0.0f, -0.03f, 0.08f};
        size = 2.02f;
    } else if (actsLike(wClass, WeaponClass::Aa12)) {
        pivot = {0.0f, -0.02f, 0.12f};
        size = 0.90f;
    } else if (actsLike(wClass, WeaponClass::P90)) {
        pivot = {0.0f, -0.02f, 0.04f};
        size = 1.24f;
    } else if (actsLike(wClass, WeaponClass::Vector)) {
        pivot = {0.0f, -0.04f, 0.05f};
        size = 1.16f;
    } else if (actsLike(wClass, WeaponClass::Crossbow)) {
        pivot = {0.0f, -0.02f, 0.11f};
        size = 0.90f;
    } else if (actsLike(wClass, WeaponClass::Rpg)) {
        pivot = {0.0f, 0.01f, 0.08f};
        size = 0.80f;
    } else if (actsLike(wClass, WeaponClass::Flamethrower)) {
        pivot = {0.0f, -0.02f, 0.08f};
        size = 0.94f;
    } else if (actsLike(wClass, WeaponClass::ScarH)) {
        pivot = {0.0f, -0.01f, 0.08f};
        size = 0.96f;
    } else if (actsLike(wClass, WeaponClass::Browning725)) {
        pivot = {0.0f, -0.01f, 0.08f};
        size = 0.86f;
    } else if (actsLike(wClass, WeaponClass::Kar98k)) {
        pivot = {0.0f, -0.02f, 0.12f};
        size = 0.84f;
    } else if (actsLike(wClass, WeaponClass::Mk14Ebr)) {
        pivot = {0.0f, -0.02f, 0.12f};
        size = 0.88f;
    } else if (actsLike(wClass, WeaponClass::FnFal)) {
        pivot = {0.0f, -0.02f, 0.14f};
        size = 0.86f;
    } else if (actsLike(wClass, WeaponClass::BarrettM82)) {
        pivot = {0.0f, -0.02f, 0.26f};
        size = 0.72f;
    } else if (actsLike(wClass, WeaponClass::PkpPecheneg)) {
        pivot = {0.0f, -0.03f, 0.16f};
        size = 0.82f;
    } else if (actsLike(wClass, WeaponClass::Mg4)) {
        pivot = {0.0f, -0.03f, 0.14f};
        size = 0.88f;
    }
    *pivotOut = pivot;
    *sizeOut = size;
}

Mat4 workbenchTransformWithProfile(const WorkbenchView& view, WeaponClass wClass, const StageProfile& profile) {
    Vec3 pivot;
    float size = 1.0f;
    workbenchDimensions(wClass, &pivot, &size);
    const float free = 1.0f - std::clamp(profile.tableRatio, 0.0f, 1.0f);
    const float g = lerp(1.0f, size * profile.scaleFactor, free);

    Vec3 pos = lerp(WORKBENCH_TABLE_POS, WORKBENCH_WEAPON, free);
    float tilt = (view.tilt + profile.weaponTiltOffset) * free;
    const float rot = 0.5f * PI + lerp(0.08f, view.yaw + profile.weaponYawOffset, free);
    const float flatZ = -0.5f * PI * (1.0f - free);

    // Install motion (M5d): weapon dips briefly and tilts slightly, then springs back.
    if (view.install > 0.0f && free > 0.01f) {
        const float e = std::clamp(view.install, 0.0f, 1.0f);
        const float kick = e * e * std::sin(e * 3.14159265f);
        pos.y -= 0.022f * kick * free;
        tilt += 0.05f * kick * free;
    }

    Mat4 m = translation(pos) * rotationX(tilt) * rotationY(rot);
    if (std::fabs(flatZ) > 1.0e-5f) m = m * rotationZ(flatZ);
    if (std::fabs(g - 1.0f) > 1.0e-5f) m = m * scaling({g, g, g});
    return m * translation(pivot * -1.0f);
}

Mat4 workbenchTransform(const WorkbenchView& view, WeaponClass wClass) {
    return workbenchTransformWithProfile(view, wClass, activeStageProfile(view));
}

// Relative transform of the second weapon when Akimbo is equipped/previewed on the workbench.
// Transitions smoothly between resting side-by-side on the mat (free = 0) and staggered twin showcase (free = 1).
Mat4 akimboTwinLocalTransform(WeaponClass wClass, float freeRatio, bool tableTowardFront = false) {
    const float free = std::clamp(freeRatio, 0.0f, 1.0f);
    const bool pistol = isPistol(wClass);
    const float ySign = tableTowardFront ? -1.0f : 1.0f;
    const Vec3 tableOff = pistol ? Vec3{0.0f, ySign * 0.135f, 0.030f} : Vec3{0.0f, ySign * 0.195f, 0.040f};
    const Vec3 floatOff = pistol ? Vec3{0.072f, 0.038f, -0.026f} : Vec3{0.122f, 0.056f, -0.038f};
    const Vec3 off = lerp(tableOff, floatOff, free);
    const float tableAngle = (pistol ? 0.16f : 0.10f) * ySign * (1.0f - free);
    const float floatYaw = (pistol ? -0.08f : -0.06f) * free;
    const float floatRoll = (pistol ? 0.06f : 0.05f) * free;
    return translation(off) * rotationY(floatYaw) * rotationZ(floatRoll) * rotationX(tableAngle);
}

// Shared cache for the current workbench weapon model (used by buildWorkbenchFrame & projectWorkbenchSlots).
const WeaponModel& workbenchModelCache(const Values& values, const Build& build, WeaponClass wClass) {
    static WeaponModel model;
    static Build cachedBuild;
    static WeaponClass cachedClass = WeaponClass::AssaultRifle;
    static std::uint64_t cachedValues = 0;
    static bool cached = false;
    if (!cached || wClass != cachedClass || values.checksum != cachedValues || !(build == cachedBuild)) {
        WeaponPose pose;
        pose.hands = false;
        buildWeaponModel(partsOf(values, build, wClass), pose, model, wClass);
        cached = true;
        cachedBuild = build;
        cachedClass = wClass;
        cachedValues = values.checksum;
    }
    return model;
}

// Builds the 3D workshop backdrop (dark tactical back wall, steel/wood workbench, ceiling lamp)
// and sets up the studio lighting rig matching the current stage profile.
void addWorkshopWithProfile(SceneFrame& frame, const StageProfile& profile) {
    const float lf = std::clamp(profile.lightFactor, 0.25f, 1.35f);

    // --- 1. Dark, sleek workshop walls & floor (anthracite / gunmetal instead of bright gray) -------------
    frame.world.push_back(makeInstance(translation({0.0f, 1.6f, -3.50f}) * scaling({14.0f, 8.0f, 0.20f}), 0x1E232B,
                                       InstanceKind::Concrete)); // dark concrete back wall
    frame.world.push_back(makeInstance(translation({0.0f, -0.05f, -1.50f}) * scaling({14.0f, 0.10f, 6.0f}), 0x181C22,
                                       InstanceKind::Concrete)); // dark workshop floor
    frame.world.push_back(makeInstance(translation({-3.6f, 1.6f, -1.50f}) * scaling({0.20f, 8.0f, 6.0f}), 0x1A1F27,
                                       InstanceKind::Concrete)); // dark left side wall
    // Architectural steel wall pillars on the back wall for subtle depth
    for (const float px : {-2.25f, -1.72f, 1.72f, 2.25f}) {
        frame.world.push_back(makeInstance(translation({px, 1.6f, -3.37f}) * scaling({0.11f, 3.6f, 0.08f}), 0x14181F,
                                           InstanceKind::Grate, Shape::Bevel));
    }
    // Horizontal baseboard & dark cable conduit in back
    frame.world.push_back(makeInstance(translation({0.0f, 0.14f, -3.38f}) * scaling({8.0f, 0.28f, 0.05f}), 0x14181E,
                                       InstanceKind::Grate));
    frame.world.push_back(makeInstance(translation({0.0f, 2.38f, -3.38f}) * scaling({7.5f, 0.06f, 0.06f}), 0x171C24,
                                       InstanceKind::Grate));

    // --- 2. Dark tactical tool/pegboard in steel frame (centered, high contrast) --------------
    frame.world.push_back(makeInstance(translation({0.0f, 1.56f, -3.375f}) * scaling({3.24f, 1.30f, 0.035f}), 0x13171D,
                                       InstanceKind::Grate, Shape::Box)); // dark steel frame
    frame.world.push_back(makeInstance(translation({0.0f, 1.56f, -3.348f}) * scaling({3.12f, 1.18f, 0.03f}), 0x242A34,
                                       InstanceKind::Grate, Shape::Box)); // dark gunmetal pegboard
    // Subtle vertical panel dividers on the tool wall
    for (const float tx : {-1.04f, 1.04f}) {
        frame.world.push_back(makeInstance(translation({tx, 1.56f, -3.328f}) * scaling({0.018f, 1.18f, 0.014f}), 0x161B22,
                                           InstanceKind::Grate));
    }
    // Upper solid dark wood shelf with steel brackets
    frame.world.push_back(makeInstance(translation({0.0f, 2.38f, -3.24f}) * scaling({3.28f, 0.055f, 0.28f}), 0x3D2D20,
                                       InstanceKind::Wood, Shape::Box));
    for (const float wx : {-1.30f, 1.30f}) {
        frame.world.push_back(makeInstance(translation({wx, 2.28f, -3.31f}) * scaling({0.035f, 0.16f, 0.16f}), 0x161B22,
                                           InstanceKind::Grate, Shape::Bevel));
    }
    // Muted shelf props above
    frame.world.push_back(makeInstance(translation({-1.22f, 2.54f, -3.24f}) * scaling({0.42f, 0.26f, 0.24f}), 0x263022,
                                       InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({-0.78f, 2.50f, -3.22f}) * scaling({0.13f, 0.18f, 0.13f}), 0x735622,
                                       InstanceKind::Rust, Shape::Cylinder));
    frame.world.push_back(makeInstance(translation({-0.54f, 2.52f, -3.24f}) * scaling({0.26f, 0.22f, 0.22f}), 0x4E1C18,
                                       InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({1.18f, 2.53f, -3.24f}) * scaling({0.46f, 0.24f, 0.24f}), 0x20262E,
                                       InstanceKind::Grate, Shape::Bevel));
    // Tools on the left of the pegboard (outside central weapon silhouette)
    frame.world.push_back(makeInstance(translation({-1.36f, 1.72f, -3.31f}) * rotationZ(0.08f) * scaling({0.030f, 0.28f, 0.016f}),
                                       0x58606A, InstanceKind::Grate, Shape::Bevel)); // wrench
    frame.world.push_back(makeInstance(translation({-1.23f, 1.70f, -3.31f}) * scaling({0.024f, 0.22f, 0.024f}), 0x5A1D18,
                                       InstanceKind::Normal, Shape::Cylinder));       // screwdriver handle
    frame.world.push_back(makeInstance(translation({-1.23f, 1.50f, -3.31f}) * scaling({0.008f, 0.18f, 0.008f}), 0x6E7680,
                                       InstanceKind::Grate, Shape::Cylinder));        // shaft
    frame.world.push_back(makeInstance(translation({-1.08f, 1.66f, -3.31f}) * scaling({0.028f, 0.30f, 0.018f}), 0x3D2D1E,
                                       InstanceKind::Wood, Shape::Bevel));            // hammer handle
    frame.world.push_back(makeInstance(translation({-1.08f, 1.82f, -3.31f}) * scaling({0.11f, 0.040f, 0.035f}), 0x20252C,
                                       InstanceKind::Grate, Shape::Bevel));           // hammer head

    // --- 3. Weathered dark wood & steel workbench with drawer cabinet & rubber mat --------------
    frame.world.push_back(makeInstance(translation({0.0f, 0.78f, -2.35f}) * scaling({3.55f, 0.085f, 1.75f}), 0x3C2C1E,
                                       InstanceKind::Wood, Shape::Box));
    frame.world.push_back(makeInstance(translation({0.0f, 0.78f, -1.465f}) * scaling({3.57f, 0.092f, 0.032f}), 0x222830,
                                       InstanceKind::Grate, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({0.0f, 0.828f, -2.18f}) * scaling({1.62f, 0.012f, 0.74f}), 0x15191F,
                                       InstanceKind::Normal, Shape::Box));
    // Heavy dark steel base with drawer fronts and metal handles
    frame.world.push_back(makeInstance(translation({0.0f, 0.37f, -2.42f}) * scaling({3.24f, 0.74f, 1.44f}), 0x181D24,
                                       InstanceKind::Grate, Shape::Box));
    for (const float sx : {-1.02f, 0.0f, 1.02f}) {
        for (const float sy : {0.58f, 0.34f}) {
            frame.world.push_back(makeInstance(translation({sx, sy, -1.69f}) * scaling({0.88f, 0.20f, 0.03f}), 0x1F252E,
                                               InstanceKind::Grate, Shape::Bevel));
            frame.world.push_back(makeInstance(translation({sx, sy + 0.025f, -1.665f}) * scaling({0.26f, 0.022f, 0.024f}),
                                               0x4A535E, InstanceKind::Grate, Shape::Bevel));
        }
    }
    // Workbench props on far left (vise, toolbox, ammo box, oil can)
    frame.world.push_back(makeInstance(translation({-1.36f, 0.875f, -1.72f}) * rotationY(0.18f) * scaling({0.14f, 0.10f, 0.20f}),
                                       0x222831, InstanceKind::Grate, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({-1.36f, 0.945f, -1.76f}) * rotationY(0.18f) * scaling({0.15f, 0.06f, 0.04f}),
                                       0x303842, InstanceKind::Grate, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({-1.34f, 0.945f, -1.66f}) * rotationY(0.18f) * scaling({0.15f, 0.06f, 0.04f}),
                                       0x303842, InstanceKind::Grate, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({-1.33f, 0.885f, -1.59f}) * rotationY(0.18f) * rotationZ(0.5f * PI) *
                                           scaling({0.016f, 0.22f, 0.016f}),
                                       0x5E6874, InstanceKind::Grate, Shape::Cylinder));
    frame.world.push_back(makeInstance(translation({-1.42f, 0.96f, -2.56f}) * rotationY(0.22f) * scaling({0.46f, 0.28f, 0.26f}),
                                       0x4D1A16, InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({-1.42f, 1.12f, -2.56f}) * rotationY(0.22f) * scaling({0.18f, 0.03f, 0.03f}),
                                       0x181C22, InstanceKind::Grate, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({-1.18f, 0.90f, -2.04f}) * rotationY(-0.32f) * scaling({0.28f, 0.16f, 0.15f}),
                                       0x242D1F, InstanceKind::Normal, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({-0.98f, 0.89f, -2.50f}) * scaling({0.09f, 0.15f, 0.09f}), 0x6F5322,
                                       InstanceKind::Rust, Shape::Cylinder));
    frame.world.push_back(makeInstance(translation({-0.88f, 0.848f, -2.14f}) * rotationY(0.52f) * rotationZ(1.5708f) *
                                           scaling({0.032f, 0.16f, 0.065f}),
                                       0x1A1E24, InstanceKind::Normal, Shape::Bevel));

    // --- 4. Dramatic studio/workshop lighting rig (key spotlight, rim, fill, light cone) ----
    frame.effects.lightCount = 3;
    frame.effects.lights[0].pos = {0.0f, 2.10f, -1.50f};
    frame.effects.lights[0].color[0] = 1.26f * lf;
    frame.effects.lights[0].color[1] = 1.04f * lf;
    frame.effects.lights[0].color[2] = 0.76f * lf;
    frame.effects.lights[0].radius = 3.70f;

    frame.effects.lights[1].pos = {1.15f, 1.76f, -2.14f};
    frame.effects.lights[1].color[0] = 0.36f * lf;
    frame.effects.lights[1].color[1] = 0.50f * lf;
    frame.effects.lights[1].color[2] = 0.72f * lf;
    frame.effects.lights[1].radius = 3.15f;

    frame.effects.lights[2].pos = {-1.12f, 1.08f, -1.06f};
    frame.effects.lights[2].color[0] = 0.36f * lf;
    frame.effects.lights[2].color[1] = 0.42f * lf;
    frame.effects.lights[2].color[2] = 0.52f * lf;
    frame.effects.lights[2].radius = 3.30f;

    frame.effects.enemyLightCount = 2;
    frame.effects.enemyLights[0].pos = {0.0f, 2.28f, -1.80f};
    frame.effects.enemyLights[0].dir = normalized({0.0f, -0.86f, -0.51f});
    frame.effects.enemyLights[0].range = 4.2f;
    frame.effects.enemyLights[0].strength = 1.80f * lf;
    frame.effects.enemyLights[0].color[0] = 1.00f;
    frame.effects.enemyLights[0].color[1] = 0.78f;
    frame.effects.enemyLights[0].color[2] = 0.48f;
    frame.effects.enemyLights[0].outerCos = 0.62f;

    frame.effects.enemyLights[1].pos = {0.0f, 1.50f, -1.70f};
    frame.effects.enemyLights[1].dir = {0.0f, 0.0f, -1.0f};
    frame.effects.enemyLights[1].range = 3.2f;
    frame.effects.enemyLights[1].strength = 0.95f * lf;
    frame.effects.enemyLights[1].color[0] = 0.80f;
    frame.effects.enemyLights[1].color[1] = 0.78f;
    frame.effects.enemyLights[1].color[2] = 0.82f;
    frame.effects.enemyLights[1].outerCos = 0.58f;

    if (profile.coneOpacity > 0.002f) {
        const float coneColor[3] = {1.00f, 0.74f, 0.38f};
        frame.effects.lightCones[0] = makeLightCone({0.0f, 2.30f, -2.02f}, normalized({0.0f, -0.98f, -0.18f}),
                                                    2.35f, 1.48f, coneColor, profile.coneOpacity);
        frame.effects.lightConeCount = 1;
    }
}

// Hanging industrial ceiling lamp (appended at end without shadows so its shade doesn't cast
// a hard diagonal shadow across the dark tool wall behind the weapon).
void addWorkshopCeilingLamp(SceneFrame& frame, const StageProfile& profile) {
    const float lf = std::clamp(profile.lightFactor, 0.25f, 1.35f);
    const std::size_t before = frame.world.size();
    frame.world.push_back(makeInstance(translation({0.0f, 2.58f, -2.00f}) * scaling({0.028f, 0.62f, 0.028f}), 0x1A1E24,
                                       InstanceKind::Normal, Shape::Cylinder));
    frame.world.push_back(makeInstance(translation({0.0f, 2.28f, -2.00f}) * scaling({0.64f, 0.11f, 0.36f}), 0x1B2027,
                                       InstanceKind::Grate, Shape::Bevel));
    frame.world.push_back(makeInstance(translation({0.0f, 2.215f, -2.00f}) * scaling({0.74f, 0.032f, 0.44f}), 0x262C34,
                                       InstanceKind::Grate, Shape::Bevel));
    const unsigned int lampGlowColor = lf < 0.70f ? 0xD8A866 : 0xFFE2AD;
    frame.world.push_back(makeInstance(translation({0.0f, 2.192f, -2.00f}) * scaling({0.56f, 0.022f, 0.26f}),
                                       lampGlowColor, InstanceKind::Emissive, Shape::Bevel));
    frame.effects.shadowlessCount += static_cast<int>(frame.world.size() - before);
}

bool slotRecommendedTop(Slot slot, WeaponClass wClass, Vec3 localAnchor) {
    if (actsLike(wClass, WeaponClass::P90) && slot == Slot::Magazine) return true;
    if (actsLike(wClass, WeaponClass::Crossbow) && slot == Slot::Ammo) return true;
    if ((actsLike(wClass, WeaponClass::Pistol) || actsLike(wClass, WeaponClass::Deagle) || actsLike(wClass, WeaponClass::Revolver)) &&
        slot == Slot::SideRail) {
        return false;
    }
    switch (slot) {
    case Slot::Optic:
    case Slot::Barrel:
    case Slot::SideRail:
    case Slot::Muzzle:
    case Slot::ConversionKit:
        return true;
    case Slot::Stock:
    case Slot::Grip:
    case Slot::Trigger:
    case Slot::Magazine:
    case Slot::Underbarrel:
    case Slot::Ammo:
        return false;
    case Slot::Cosmetic:
    case Slot::Charm:
        return localAnchor.y >= 0.0f;
    }
    return localAnchor.y >= 0.0f;
}

Vec3 localSlotAnchorExact(Slot slot, const Build& build, WeaponClass wClass, const WeaponModel& model) {
    Vec3 a = slotAnchor(slot, wClass);
    if (slot == Slot::Muzzle && !actsLike(wClass, WeaponClass::Rpg) && !actsLike(wClass, WeaponClass::Crossbow)) {
        const bool hasMuzzle = !build.in(Slot::Muzzle).empty();
        a = {model.muzzle.x, model.muzzle.y, model.muzzle.z - (hasMuzzle ? 0.028f : 0.006f)};
    } else if (slot == Slot::SideRail && model.hasSideRail) {
        a = {model.sideRail.x, model.sideRail.y, model.sideRail.z - 0.022f};
    } else if (slot == Slot::Optic && !build.in(Slot::Optic).empty()) {
        a.y = std::max(a.y, model.sightHeight + 0.018f);
    }
    return a;
}

// Advances the workbench 3D preview charm pendulum (strictly client-side visual physics).
// Settles immediately to static gravity equilibrium during instant/test frames or weapon/charm changes.
Mat4 updateWorkbenchCharm(WeaponClass wClass, const std::string& charmId, const Mat4& weaponTransform,
                          const WeaponModel& model, const WorkbenchView& view) {
    static CharmPendulum wbPendulum;
    static WeaponClass lastClass = WeaponClass::AssaultRifle;
    static std::string lastCharmId;
    static bool initialized = false;

    const bool settleNow = !initialized || !wbPendulum.initialized || lastClass != wClass || lastCharmId != charmId ||
                           view.instantFrame || view.lastDt <= 0.0f;
    initialized = true;
    lastClass = wClass;
    lastCharmId = charmId;

    if (settleNow) {
        wbPendulum.settle(weaponTransform, model.charmPivot, model.charmOutward);
    } else {
        wbPendulum.step(weaponTransform, model.charmPivot, model.charmOutward, view.lastDt, {}, 0.072f, 4.6f);
    }
    return wbPendulum.localTransform(weaponTransform, model.charmPivot);
}

} // namespace

void setWorkbenchStageMode(WorkbenchView& view, WorkbenchStageMode mode, bool immediate) {
    if (immediate) {
        view.stageMode = mode;
        view.prevMode = mode;
        view.modeTransition = 1.0f;
        return;
    }
    if (view.stageMode == mode) return;
    view.prevMode = view.stageMode;
    view.stageMode = mode;
    view.modeTransition = 0.0f;
}

void updateWorkbenchStage(WorkbenchView& view, float seconds, bool immediate) {
    view.lastDt = immediate ? 0.0f : std::clamp(seconds, 0.0f, 0.05f);
    view.instantFrame = immediate;
    if (view.modeTransition < 1.0f) {
        view.modeTransition =
            std::min(1.0f, view.modeTransition + std::max(seconds, 0.0f) / WORKBENCH_MODE_DURATION);
    }
    const float target = view.detailsOpen ? 1.0f : 0.0f;
    if (immediate) {
        view.detailsRatio = target;
    } else if (view.detailsRatio != target) {
        const float step = std::max(seconds, 0.0f) / WORKBENCH_DETAILS_DURATION;
        view.detailsRatio = target > view.detailsRatio ? std::min(target, view.detailsRatio + step)
                                                       : std::max(target, view.detailsRatio - step);
    }
}

Mood workbenchMood(WorkbenchStageMode mode) {
    const float f = (mode == WorkbenchStageMode::Loadout) ? 0.48f : 1.0f;
    Mood s;
    s.lightDir = normalized({0.26f, -0.88f, -0.39f});
    s.lightColor[0] = 0.62f * f;
    s.lightColor[1] = 0.56f * f;
    s.lightColor[2] = 0.48f * f;
    s.skyColor[0] = 0.115f * f;
    s.skyColor[1] = 0.140f * f;
    s.skyColor[2] = 0.185f * f;
    s.groundColor[0] = 0.052f * f;
    s.groundColor[1] = 0.056f * f;
    s.groundColor[2] = 0.066f * f;
    s.fogColor[0] = 0.020f;
    s.fogColor[1] = 0.025f;
    s.fogColor[2] = 0.034f;
    s.fogDensity = 0.014f;
    s.skyShader = false;
    s.sunStrength = 0.0f;
    return s;
}

Mood workbenchMood(const WorkbenchView& view) {
    const Mood target = workbenchMood(view.stageMode);
    if (view.modeTransition >= 0.999f || view.prevMode == view.stageMode) return target;
    return lerpMood(workbenchMood(view.prevMode), target, smoothstep(view.modeTransition));
}

WorkbenchProjection projectWorkbenchSlots(const Values& values, const Build& build, const WorkbenchView& view,
                                          WeaponClass wClass, float viewWidth, float viewHeight) {
    WorkbenchProjection out;
    const float w = std::max(viewWidth, 1.0f);
    const float h = std::max(viewHeight, 1.0f);
    const float aspectRatio = w / h;

    out.camera = workbenchCamera(view);
    const Mat4 camTransform = cameraTransform(out.camera);
    const Vec3 camFwd{camTransform.m[8], camTransform.m[9], camTransform.m[10]};
    const Mat4 transform = workbenchTransform(view, wClass);
    const WeaponModel& model = workbenchModelCache(values, build, wClass);
    const bool akimbo = isAkimboBuild(values, build, wClass);
    const float free = 1.0f - workbenchTableRatio(view);

    float minX = 1.0e9f, maxX = -1.0e9f, minY = 1.0e9f, maxY = -1.0e9f;
    bool any = false;
    auto accumulateBounds = [&](const Mat4& baseTransform) {
        for (const WeaponPart& q : model.parts) {
            const Mat4 worldM = baseTransform * q.transform;
            for (float sx : {-0.5f, 0.5f}) {
                for (float sy : {-0.5f, 0.5f}) {
                    for (float sz : {-0.5f, 0.5f}) {
                        const Vec3 corner = transformPoint(worldM, {sx, sy, sz});
                        float nx = 0.0f, ny = 0.0f;
                        if (projectPoint(out.camera, aspectRatio, corner, &nx, &ny)) {
                            const float px = nx * w;
                            const float py = ny * h;
                            minX = std::min(minX, px);
                            maxX = std::max(maxX, px);
                            minY = std::min(minY, py);
                            maxY = std::max(maxY, py);
                            any = true;
                        }
                    }
                }
            }
        }
    };
    accumulateBounds(transform);
    if (akimbo) {
        accumulateBounds(transform * akimboTwinLocalTransform(wClass, free));
    }
    if (any) {
        out.hasWeaponBounds = true;
        out.weaponMinX = minX;
        out.weaponMaxX = maxX;
        out.weaponMinY = minY;
        out.weaponMaxY = maxY;
        out.weaponCenterX = 0.5f * (minX + maxX);
        out.weaponCenterY = 0.5f * (minY + maxY);
    } else {
        float nx = 0.5f, ny = 0.5f;
        projectPoint(out.camera, aspectRatio, positionOf(transform), &nx, &ny);
        out.weaponCenterX = nx * w;
        out.weaponCenterY = ny * h;
    }

    const bool steeplyTilted = std::fabs(view.tilt) > 0.65f;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const Slot s = static_cast<Slot>(i);
        WorkbenchSlotProjection& entry = out.slots[static_cast<std::size_t>(i)];
        entry.slot = s;
        entry.available = hasSlot(values, wClass, s);
        entry.functional = (s != Slot::Cosmetic && s != Slot::Charm);

        const Vec3 local = localSlotAnchorExact(s, build, wClass, model);
        entry.worldPos = transformPoint(transform, local);
        entry.depth = dot(entry.worldPos - out.camera.eye, camFwd);

        float nx = 0.0f, ny = 0.0f;
        entry.visible = projectPoint(out.camera, aspectRatio, entry.worldPos, &nx, &ny);
        entry.normX = nx;
        entry.normY = ny;
        entry.screenX = nx * w;
        entry.screenY = ny * h;
        entry.preferTop = steeplyTilted ? (entry.screenY < out.weaponCenterY) : slotRecommendedTop(s, wClass, local);
    }
    return out;
}

void addWorkshop(SceneFrame& frame, WorkbenchStageMode mode) {
    addWorkshopWithProfile(frame, profileFor(mode));
}

void addWorkshopProps(SceneFrame& frame, const WorkbenchView& view) {
    addWorkshopWithProfile(frame, activeStageProfile(view));
}

Mat4 workbenchWeaponTransform(const WorkbenchView& view, WeaponClass wClass) {
    return workbenchTransform(view, wClass);
}

float workbenchTableRatio(const WorkbenchView& view) {
    return std::clamp(activeStageProfile(view).tableRatio, 0.0f, 1.0f);
}

Mat4 menuWeaponTransform(const WorkbenchView& view, WeaponClass wClass, float ratio, Vec3 tablePos, float tableRot) {
    Vec3 pivot;
    float size = 1.0f;
    workbenchDimensions(wClass, &pivot, &size);
    const StageProfile profile = activeStageProfile(view);
    const float t = std::clamp(ratio, 0.0f, 1.0f);
    const float g = lerp(1.0f, size * profile.scaleFactor, t);
    Vec3 pos = lerp(tablePos, WORKBENCH_WEAPON, t);
    float tilt = (view.tilt + profile.weaponTiltOffset) * t;
    const float rot = 0.5f * PI + lerp(tableRot, view.yaw + profile.weaponYawOffset, t);
    const float flatZ = -0.5f * PI * (1.0f - t);

    if (view.install > 0.0f && t > 0.01f) {
        const float e = std::clamp(view.install, 0.0f, 1.0f);
        const float kick = e * e * std::sin(e * 3.14159265f);
        pos.y -= 0.022f * kick * t;
        tilt += 0.05f * kick * t;
    }

    Mat4 m = translation(pos) * rotationX(tilt) * rotationY(rot);
    if (std::fabs(flatZ) > 1.0e-5f) m = m * rotationZ(flatZ);
    if (std::fabs(g - 1.0f) > 1.0e-5f) m = m * scaling({g, g, g});
    return m * translation(pivot * -1.0f);
}

TableLoadoutCounts addTableLoadout(SceneFrame& frame, const Values& values, const Loadout& loadout,
                                   const WorkbenchView& view, WeaponClass focusWeapon, float lift,
                                   const Build* focusBuildOverride) {
    TableLoadoutCounts counts;
    const float h = std::clamp(lift, 0.0f, 1.0f);
    auto pushFaded = [&](const Mat4& transform, unsigned int color, float fade, InstanceKind kind = InstanceKind::Normal,
                         Shape shape = Shape::Box) {
        if (fade >= 0.98f) return;
        if (fade <= 0.02f) frame.world.push_back(makeInstance(transform, color, kind, shape));
        else frame.world.push_back(makeFadedInstance(transform, color, fade, shape));
    };
    auto addSingleWeapon = [&](WeaponClass wClass, const Build& build, const Mat4& transform, float fade,
                               bool useLiveCharm) -> int {
        if (fade >= 0.98f) return 0;
        const WeaponModel& model = idleWeaponModel(values, build, wClass);
        Mat4 charmDelta{};
        const bool hasCharm = model.hasCharm && model.charmPartEnd > model.charmPartBegin;
        if (hasCharm) {
            if (useLiveCharm) {
                charmDelta = updateWorkbenchCharm(wClass, build.in(Slot::Charm), transform, model, view);
            } else {
                CharmPendulum staticRest;
                staticRest.settle(transform, model.charmPivot, model.charmOutward);
                charmDelta = staticRest.localTransform(transform, model.charmPivot);
            }
        }
        for (std::size_t qi = 0; qi < model.parts.size(); ++qi) {
            const WeaponPart& q = model.parts[qi];
            const bool isCharmPart = hasCharm && qi >= model.charmPartBegin && qi < model.charmPartEnd;
            pushFaded(isCharmPart ? (transform * charmDelta * q.transform) : (transform * q.transform), q.color, fade,
                      q.kind, q.shape);
        }
        return static_cast<int>(model.parts.size());
    };
    auto addWeapon = [&](WeaponClass wClass, const Build& build, const Mat4& transform, float fade,
                         bool isFocus = false, bool tableTowardFront = false) -> int {
        int total = addSingleWeapon(wClass, build, transform, fade, isFocus && h > 0.01f);
        if (isAkimboBuild(values, build, wClass)) {
            const Mat4 twinTransform = transform * akimboTwinLocalTransform(wClass, isFocus ? h : 0.0f, tableTowardFront);
            total += addSingleWeapon(wClass, build, twinTransform, fade, false);
        }
        return total;
    };

    bool focusDrawn = false;

    const WeaponClass primary = loadout.primary;
    const bool primaryFocus = focusWeapon == primary;
    if (primaryFocus) focusDrawn = true;
    const Mat4 primaryTransform = menuWeaponTransform(view, primary, primaryFocus ? h : 0.0f,
                                                      {-0.20f, WORKBENCH_MAT_TOP + 0.045f, -2.36f}, 0.06f);
    const std::size_t beforePrim = frame.world.size();
    const Build& buildPrim = (primaryFocus && focusBuildOverride) ? *focusBuildOverride : loadout.buildOf(primary);
    counts.primary = addWeapon(primary, buildPrim, primaryTransform, primaryFocus ? 0.0f : h, primaryFocus, true);
    if (primaryFocus && frame.world.size() > beforePrim && invert(primaryTransform, &frame.effects.weaponInvWorld)) {
        frame.effects.weaponPatternWorld = true;
    }

    const WeaponClass secondary = loadout.secondary;
    const bool secFocus = !focusDrawn && focusWeapon == secondary;
    if (secFocus) focusDrawn = true;
    const float secHeight = isSpecialWeapon(secondary) ? 0.062f : 0.022f;
    const Mat4 secTransform = menuWeaponTransform(view, secondary, secFocus ? h : 0.0f,
                                                  {0.36f, WORKBENCH_MAT_TOP + secHeight, -1.96f}, -0.42f);
    const std::size_t beforeSec = frame.world.size();
    const Build& buildSec = (secFocus && focusBuildOverride) ? *focusBuildOverride : loadout.buildOf(secondary);
    counts.pistol = addWeapon(secondary, buildSec, secTransform, secFocus ? 0.0f : h, secFocus);
    if (secFocus && frame.world.size() > beforeSec && invert(secTransform, &frame.effects.weaponInvWorld)) {
        frame.effects.weaponPatternWorld = true;
    }

    if (weaponSlotCount(loadout, values) >= 3) {
        const WeaponClass special = loadout.special;
        const bool specFocus = !focusDrawn && focusWeapon == special;
        if (specFocus) focusDrawn = true;
        const Mat4 specTransform = menuWeaponTransform(view, special, specFocus ? h : 0.0f,
                                                       {0.46f, WORKBENCH_MAT_TOP + 0.062f, -2.38f}, -0.22f);
        const std::size_t beforeSpec = frame.world.size();
        const Build& buildSpec = (specFocus && focusBuildOverride) ? *focusBuildOverride : loadout.buildOf(special);
        addWeapon(special, buildSpec, specTransform, specFocus ? 0.0f : h, specFocus);
        if (specFocus && frame.world.size() > beforeSpec && invert(specTransform, &frame.effects.weaponInvWorld)) {
            frame.effects.weaponPatternWorld = true;
        }
    }

    if (!focusDrawn && h > 0.01f) {
        const Mat4 previewTransform = workbenchWeaponTransform(view, focusWeapon);
        const std::size_t beforePreview = frame.world.size();
        const Build& buildPreview = focusBuildOverride ? *focusBuildOverride : loadout.buildOf(focusWeapon);
        addWeapon(focusWeapon, buildPreview, previewTransform, 1.0f - h, true);
        if (frame.world.size() > beforePreview && invert(previewTransform, &frame.effects.weaponInvWorld)) {
            frame.effects.weaponPatternWorld = true;
        }
    }

    const std::size_t beforeGrenades = frame.world.size();
    const bool isSmoke = loadout.effectiveTactical() == TacticalKind::Smoke || loadout.smoke;
    float gx = -0.74f;
    for (int i = 0; i < std::clamp(values.handGrenade.fragCount, 0, 4); ++i, gx += 0.105f) {
        const Mat4 g = translation({gx, WORKBENCH_MAT_TOP, -1.94f + 0.02f * static_cast<float>(i % 2)});
        pushFaded(g * translation({0.0f, 0.045f, 0.0f}) * scaling({0.065f, 0.09f, 0.065f}), 0x4B5A3A, h,
                  InstanceKind::Normal, Shape::Bevel);
        pushFaded(g * translation({0.0f, 0.104f, 0.0f}) * scaling({0.026f, 0.028f, 0.026f}), 0x8C9298, h,
                  InstanceKind::Normal, Shape::Cylinder);
        pushFaded(g * translation({0.022f, 0.085f, 0.0f}) * rotationZ(-0.35f) * scaling({0.008f, 0.07f, 0.02f}),
                  0xA8AEB4, h, InstanceKind::Grate);
    }
    gx += 0.05f;
    for (int i = 0; i < std::clamp(values.handGrenade.tacticalCount, 0, 4); ++i, gx += 0.105f) {
        const float tall = isSmoke ? 0.13f : 0.11f;
        const Mat4 g = translation({gx, WORKBENCH_MAT_TOP, -1.95f + 0.02f * static_cast<float>(i % 2)});
        pushFaded(g * translation({0.0f, 0.5f * tall, 0.0f}) * scaling({0.065f, tall, 0.065f}),
                  isSmoke ? 0x4E5A52 : 0x646A72, h, InstanceKind::Normal, Shape::Cylinder);
        pushFaded(g * translation({0.0f, tall + 0.012f, 0.0f}) * scaling({0.03f, 0.024f, 0.03f}),
                  isSmoke ? 0x3F8F5A : 0x3C6FB0, h, InstanceKind::Normal, Shape::Cylinder);
    }
    counts.grenades = static_cast<int>(frame.world.size() - beforeGrenades);

    const std::size_t beforePlates = frame.world.size();
    for (int i = 0; i < std::clamp(values.armor.startSparePlates, 0, 5); ++i) {
        const float rotated = 0.22f + 0.09f * static_cast<float>((i * 7) % 3 - 1);
        const Mat4 plate =
            translation({-0.04f, WORKBENCH_MAT_TOP + 0.013f + 0.027f * static_cast<float>(i), -1.97f}) * rotationY(rotated);
        pushFaded(plate * scaling({0.24f, 0.024f, 0.30f}), 0x232D38, h, InstanceKind::Normal, Shape::Bevel);
        pushFaded(plate * translation({0.0f, 0.013f, 0.0f}) * scaling({0.17f, 0.004f, 0.22f}), 0x2C4662, h,
                  InstanceKind::Normal, Shape::Bevel);
    }
    counts.plates = static_cast<int>(frame.world.size() - beforePlates);
    return counts;
}

CameraData workbenchCamera(const WorkbenchView& view) {
    const StageProfile profile = activeStageProfile(view);
    CameraData c;
    c.eye = profile.eye;
    c.yaw = profile.yaw;
    c.pitch = profile.pitch;
    const float zoomFactor = lerp(std::clamp(view.zoom, 0.6f, 3.0f), 1.0f, std::clamp(profile.tableRatio, 0.0f, 1.0f));
    c.fovDeg = profile.baseFov / std::max(zoomFactor, 0.5f);
    if (view.detailsRatio > 0.0f && view.detailsOffset > 0.0f) {
        const float dist = std::fabs(WORKBENCH_WEAPON.z - profile.eye.z);
        const float imageHeightM = 2.0f * dist * std::tan(0.5f * degToRad(c.fovDeg));
        const float free = 1.0f - std::clamp(profile.tableRatio, 0.0f, 1.0f);
        c.eye.x += smoothstep(view.detailsRatio) * view.detailsOffset * imageHeightM * free;
    }
    return c;
}

namespace {
SpecialWeaponModel testBenchSpecialWeapon = SpecialWeaponModel::None;
} // namespace

void setCheckBenchSpecialWeapon(SpecialWeaponModel weapon) {
    testBenchSpecialWeapon = weapon;
}

void buildWeaponShapeFrame(const Values& values, WeaponClass wClass, SceneFrame& frame, bool withWeapon) {
    frame.world.clear();
    frame.nearView.clear();
    frame.soft.clear();
    frame.effects = FrameEffects{};
    CameraData c;
    c.eye = WORKBENCH_WEAPON + Vec3{0.0f, 0.0f, 40.0f};
    c.yaw = PI;
    c.pitch = 0.0f;
    c.fovDeg = 1.15f;
    frame.camera = c;
    frame.shadowCenter = WORKBENCH_WEAPON;
    frame.shadowRadius = 3.0f;
    if (!withWeapon) return;
    WeaponPose pose;
    pose.hands = false;
    static WeaponModel model;
    if (testBenchSpecialWeapon != SpecialWeaponModel::None) buildSpecialWeaponModel(testBenchSpecialWeapon, pose, model);
    else buildWeaponModel(partsOf(values, Build{}, wClass), pose, model, wClass);
    WorkbenchView neutral;
    neutral.stageMode = WorkbenchStageMode::Modify;
    neutral.prevMode = WorkbenchStageMode::Modify;
    neutral.modeTransition = 1.0f;
    const Mat4 transform = workbenchTransform(neutral, wClass);
    for (const WeaponPart& q : model.parts) frame.world.push_back(makeInstance(transform * q.transform, q.color, q.kind, q.shape));
}

WeaponCheckMeta buildWeaponCheckFrame(const Values& values, const Build& build, WeaponClass wClass, int viewIndex,
                                      float aspectRatio, SceneFrame& frame, Mood* mood) {
    frame.world.clear();
    frame.nearView.clear();
    frame.soft.clear();
    frame.effects = FrameEffects{};

    WeaponPose pose;
    pose.hands = (viewIndex == 7);
    WeaponModel model;
    if (testBenchSpecialWeapon != SpecialWeaponModel::None) buildSpecialWeaponModel(testBenchSpecialWeapon, pose, model);
    else buildWeaponModel(partsOf(values, build, wClass), pose, model, wClass);

    Vec3 bMin{1e9f, 1e9f, 1e9f};
    Vec3 bMax{-1e9f, -1e9f, -1e9f};
    for (const WeaponPart& q : model.parts) {
        for (float sx : {-0.5f, 0.5f}) {
            for (float sy : {-0.5f, 0.5f}) {
                for (float sz : {-0.5f, 0.5f}) {
                    const Vec3 p = transformPoint(q.transform, {sx, sy, sz});
                    bMin.x = std::min(bMin.x, p.x);
                    bMin.y = std::min(bMin.y, p.y);
                    bMin.z = std::min(bMin.z, p.z);
                    bMax.x = std::max(bMax.x, p.x);
                    bMax.y = std::max(bMax.y, p.y);
                    bMax.z = std::max(bMax.z, p.z);
                }
            }
        }
    }
    if (model.parts.empty()) {
        bMin = {-0.05f, -0.05f, -0.2f};
        bMax = {0.05f, 0.05f, 0.2f};
    }
    const Vec3 center = (bMin + bMax) * 0.5f;
    const Vec3 dim = bMax - bMin;
    const float aspect = std::max(aspectRatio, 0.5f);

    float imageHeight = 0.4f;
    Mat4 rot{};
    switch (viewIndex) {
    case 0:
    case 1:
        rot = rotationY(0.5f * PI);
        imageHeight = std::max({dim.y * 1.32f, (dim.z * 1.24f) / aspect, 0.16f});
        break;
    case 2:
        rot = rotationY(-0.5f * PI);
        imageHeight = std::max({dim.y * 1.32f, (dim.z * 1.24f) / aspect, 0.16f});
        break;
    case 3:
        rot = rotationX(0.5f * PI) * rotationY(0.5f * PI);
        imageHeight = std::max({dim.x * 1.65f, (dim.z * 1.24f) / aspect, 0.16f});
        break;
    case 4:
        rot = rotationX(-0.5f * PI) * rotationY(0.5f * PI);
        imageHeight = std::max({dim.x * 1.65f, (dim.z * 1.24f) / aspect, 0.16f});
        break;
    case 5:
        rot = Mat4{};
        imageHeight = std::max({dim.y * 1.40f, (dim.x * 1.50f) / aspect, 0.14f});
        break;
    case 7:
        // Calibrated front-left 3/4 elevated view with first-person hands & forearms (pose.hands = true).
        rot = rotationX(0.28f) * rotationY(0.5f * PI - 0.55f);
        imageHeight = std::max({dim.y * 1.45f, (dim.z * 1.15f + dim.x * 0.55f) / aspect, 0.20f});
        break;
    default:
        rot = rotationX(0.24f) * rotationY(0.5f * PI - 0.50f);
        imageHeight = std::max({dim.y * 1.35f, (dim.z * 1.06f) / aspect, 0.16f});
        break;
    }

    const float dist = (viewIndex == 6 || viewIndex == 7) ? 2.8f : (viewIndex == 5 ? 8.0f : 6.0f);
    const float fovDeg = 2.0f * std::atan(0.5f * imageHeight / dist) * (180.0f / PI);

    CameraData c;
    c.eye = WORKBENCH_WEAPON + Vec3{0.0f, 0.0f, dist};
    c.yaw = PI;
    c.pitch = 0.0f;
    c.fovDeg = fovDeg;
    frame.camera = c;
    frame.shadowCenter = WORKBENCH_WEAPON;
    frame.shadowRadius = std::max({dim.x, dim.y, dim.z, 0.6f}) * 1.5f;

    if (mood) {
        Mood s = moodDefault();
        s.lightDir = normalized({-0.38f, -0.62f, -0.68f});
        s.lightColor[0] = 1.18f;
        s.lightColor[1] = 1.16f;
        s.lightColor[2] = 1.12f;
        s.skyColor[0] = 0.44f;
        s.skyColor[1] = 0.47f;
        s.skyColor[2] = 0.52f;
        s.groundColor[0] = 0.28f;
        s.groundColor[1] = 0.30f;
        s.groundColor[2] = 0.34f;
        s.fogColor[0] = 0.16f;
        s.fogColor[1] = 0.18f;
        s.fogColor[2] = 0.21f;
        s.fogDensity = 0.0f;
        s.skyShader = false;
        *mood = s;
    }

    WeaponCheckMeta meta;
    meta.partCount = static_cast<int>(model.parts.size());
    meta.aabbMin = bMin;
    meta.aabbMax = bMax;
    meta.center = center;
    meta.fovDeg = fovDeg;
    meta.frameHeightMeters = imageHeight;

    if (viewIndex == 1) return meta;

    const Mat4 transform = translation(WORKBENCH_WEAPON) * rot * translation(center * -1.0f);
    if (invert(transform, &frame.effects.weaponInvWorld)) frame.effects.weaponPatternWorld = true;
    for (const WeaponPart& q : model.parts) {
        frame.world.push_back(makeInstance(transform * q.transform, q.color, q.kind, q.shape));
    }
    return meta;
}

void buildWorkbenchFrame(const Values& values, const Build& build, const WorkbenchView& view, SceneFrame& frame,
                         WeaponClass wClass, Mood* mood, const Loadout* loadout) {
    frame.world.clear();
    frame.nearView.clear();
    frame.soft.clear();
    frame.effects = FrameEffects{};

    const StageProfile profile = activeStageProfile(view);
    frame.camera = workbenchCamera(view);
    frame.shadowCenter = WORKBENCH_WEAPON;
    frame.shadowRadius = 3.0f;
    if (mood) *mood = workbenchMood(view);

    addWorkshopWithProfile(frame, profile);

    const float tableRatio = std::clamp(profile.tableRatio, 0.0f, 1.0f);
    if (loadout && tableRatio > 0.005f) {
        addTableLoadout(frame, values, *loadout, view, wClass, 1.0f - tableRatio, &build);
    } else {
        const WeaponModel& model = workbenchModelCache(values, build, wClass);
        const Mat4 transform = workbenchTransformWithProfile(view, wClass, profile);
        if (invert(transform, &frame.effects.weaponInvWorld)) frame.effects.weaponPatternWorld = true;
        auto pushShowcaseWeapon = [&](const Mat4& weaponM, bool useLiveCharm) {
            Mat4 charmDelta{};
            const bool hasCharm = model.hasCharm && model.charmPartEnd > model.charmPartBegin;
            if (hasCharm) {
                if (useLiveCharm) {
                    charmDelta = updateWorkbenchCharm(wClass, build.in(Slot::Charm), weaponM, model, view);
                } else {
                    CharmPendulum staticRest;
                    staticRest.settle(weaponM, model.charmPivot, model.charmOutward);
                    charmDelta = staticRest.localTransform(weaponM, model.charmPivot);
                }
            }
            for (std::size_t qi = 0; qi < model.parts.size(); ++qi) {
                const WeaponPart& q = model.parts[qi];
                const bool isCharmPart = hasCharm && qi >= model.charmPartBegin && qi < model.charmPartEnd;
                frame.world.push_back(
                    makeInstance(isCharmPart ? (weaponM * charmDelta * q.transform) : (weaponM * q.transform), q.color,
                                 q.kind, q.shape));
            }
        };
        pushShowcaseWeapon(transform, true);
        if (isAkimboBuild(values, build, wClass)) {
            const Mat4 twinTransform = transform * akimboTwinLocalTransform(wClass, 1.0f - tableRatio);
            pushShowcaseWeapon(twinTransform, false);
        }
    }
    addWorkshopCeilingLamp(frame, profile);
}

} // namespace milly
