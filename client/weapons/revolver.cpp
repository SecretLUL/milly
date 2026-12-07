#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 11. .357 Revolver: heavy steel frame with 6-chamber swing-out cylinder,
//     ventilated barrel rib, exposed spur hammer, wood/rubber grip & speedloader
// ---------------------------------------------------------------------------

namespace revolver {
const float BARREL_Y = 0.024f, BARREL_START = 0.090f, SCALE = 0.72f;
const Vec3 DRUM{0.0f, 0.007f, 0.048f};
const Vec3 HINGE{-0.022f, -0.015f, 0.048f};
const Vec3 OPTIC{0.0f, 0.044f, 0.095f};
const Vec3 SIDE{0.0f, -0.008f, 0.140f};
const Vec3 AMMO_TAG{-0.014f, -0.006f, 0.008f};
const Vec3 CHARM{-0.016f, -0.096f, -0.046f};
constexpr unsigned int WOOD_GRIP = 0x6B4429;
} // namespace revolver

void buildRevolver(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int steelC = 0x5B626B, gripC = revolver::WOOD_GRIP;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    if (camoed) {
        steelC = t.colorOf(Slot::Cosmetic, STEEL);
        gripC = darken(steelC, 0.72f);
        b.applyCamo(steelC, gripC, t.pattern());
    }
    const bool hunting = t.model(Slot::ConversionKit) == "carbine_kit";
    const bool speedloader = t.model(Slot::ConversionKit) == "speedloader";

    // --- Massive revolver frame (top strap, recoil shield, lower frame) ---
    b.steel({0.0f, 0.036f, 0.042f}, {0.022f, 0.010f, 0.118f}, steelC);  // top strap above cylinder
    b.steel({0.0f, 0.004f, 0.002f}, {0.025f, 0.064f, 0.032f}, steelC);  // recoil shield / rear frame
    b.steel({0.0f, -0.020f, 0.046f}, {0.023f, 0.018f, 0.098f}, steelC); // lower frame
    b.steel({0.0f, 0.008f, 0.088f}, {0.024f, 0.048f, 0.020f}, steelC);  // front yoke
    // Cylinder release latch on left
    b.steel({-0.014f, 0.012f, -0.004f}, {0.004f, 0.010f, 0.016f}, DARK);
    // Exposed spur hammer
    b.steel({0.0f, 0.024f, -0.020f}, {0.007f, 0.024f, 0.016f}, BOLT_METAL, rotationX(-0.42f));
    // Round trigger guard & curved trigger
    b.steel({0.0f, -0.044f, 0.016f}, {0.012f, 0.006f, 0.048f}, steelC);
    b.steel({0.0f, -0.032f, 0.038f}, {0.012f, 0.024f, 0.006f}, steelC, rotationX(0.18f));
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.029f, 0.012f}, {0.005f, 0.020f, 0.006f}, triggerAccent ? triggerAccent : BOLT_METAL,
            rotationX(-0.26f));

    // --- 6-round cylinder (swings out to the left during reload!) -----------
    float swing = 0.0f;
    if (pose.shell >= 0.0f) swing = 0.65f;
    else if (pose.magDrop > 0.0f) swing = 0.90f * pose.magDrop;
    if (swing > 0.001f) {
        b.setBasis(translation(revolver::HINGE) * rotationZ(swing) * translation(revolver::HINGE * -1.0f));
    }
    b.cylinderZ(revolver::DRUM, 0.044f, 0.056f, steelC);
    b.cylinderZ(revolver::DRUM + Vec3{0.0f, 0.0f, 0.042f}, 0.007f, 0.042f, BOLT_METAL, InstanceKind::WeaponBare); // ejector rod
    const unsigned int roundColor = t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, 0xD2AA48) : 0xD2AA48;
    for (int i = 0; i < 6; ++i) {
        const float w = 0.5f * PI + static_cast<float>(i) * (PI / 3.0f);
        const Vec3 cPos = revolver::DRUM + Vec3{0.014f * std::cos(w), 0.014f * std::sin(w), 0.0f};
        // Flutes between chambers + visible cartridge rims at rear
        const float fw = w + PI / 6.0f;
        b.cylinderZ(revolver::DRUM + Vec3{0.0225f * std::cos(fw), 0.0225f * std::sin(fw), 0.002f}, 0.0065f, 0.040f, DARK);
        b.cylinderZ(cPos + Vec3{0.0f, 0.0f, -0.0285f}, 0.0095f, 0.003f, roundColor, InstanceKind::WeaponBare);
    }
    if (speedloader) {
        b.cylinderZ(revolver::DRUM + Vec3{0.0f, 0.0f, -0.032f}, 0.036f, 0.005f, BRONZE, InstanceKind::WeaponBare);
    }
    b.resetBasis();
    model.ejectionPort = {-0.024f, revolver::DRUM.y, revolver::DRUM.z};

    // --- Heavy revolver barrel with ventilated rib & full underlug ---------
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.125f, barrelThick = 0.020f;
    if (barrel == "barrel_short") barrelLen = 0.068f;
    else if (barrel == "barrel_carbon") barrelLen = 0.095f;
    else if (barrel == "barrel_long") barrelLen = 0.185f;
    else if (barrel == "barrel_heavy") barrelThick = 0.026f;
    if (hunting) barrelLen += 0.055f;
    const float barrelEnd = revolver::BARREL_START + barrelLen;
    const float barrelCenterZ = revolver::BARREL_START + 0.5f * barrelLen;
    b.cylinderZ({0.0f, revolver::BARREL_Y, barrelCenterZ}, barrelThick, barrelLen, steelC);
    // Full underlug (Python/686 style)
    b.steel({0.0f, 0.009f, barrelCenterZ - 0.004f}, {0.016f, 0.018f, barrelLen - 0.008f}, steelC);
    // Ventilated top rib
    b.steel({0.0f, revolver::BARREL_Y + 0.5f * barrelThick + 0.0055f, barrelCenterZ}, {0.011f, 0.004f, barrelLen - 0.006f}, steelC);
    for (float z = revolver::BARREL_START + 0.016f; z < barrelEnd - 0.014f; z += 0.026f) {
        b.steel({0.0f, revolver::BARREL_Y + 0.5f * barrelThick + 0.002f, z}, {0.008f, 0.005f, 0.008f}, DARK, Mat4{}, Shape::Box);
    }
    b.cylinderZ({0.0f, revolver::BARREL_Y, barrelEnd + 0.001f}, 0.010f, 0.003f, BLACK, InstanceKind::Normal);
    if (hunting) {
        b.steel({0.0f, 0.042f, barrelCenterZ - 0.015f}, {0.018f, 0.005f, barrelLen + 0.020f}, DARK);
        drawRailNotches(b, 0.045f, barrelCenterZ - 0.015f - 0.5f * (barrelLen + 0.020f) + 0.008f, barrelEnd - 0.012f,
                        0.015f);
    }

    // --- Classic curved revolver grip (wood or camo) -----------------------
    const Mat4 gripTilt = rotationX(0.36f);
    const std::string& grip = t.model(Slot::Grip);
    b.polymer({0.0f, -0.056f, -0.026f}, {0.028f, 0.104f, 0.040f}, gripC, gripTilt);
    b.part({0.0f, -0.056f, -0.043f}, {0.026f, 0.098f, 0.014f}, steelC, gripTilt, InstanceKind::WeaponSteel, Shape::Cylinder);
    b.polymer({0.0f, -0.102f, -0.045f}, {0.032f, 0.018f, 0.046f}, gripC, gripTilt); // flared butt
    if (grip == "grip_tape") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.019f * static_cast<float>(i), -0.017f - 0.007f * static_cast<float>(i)},
                      {0.032f, 0.009f, 0.044f}, 0x8F7F5E, gripTilt);
        }
    } else if (grip == "grip_quick_ads") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.019f * static_cast<float>(i), -0.017f - 0.007f * static_cast<float>(i)},
                      {0.032f, 0.0085f, 0.044f}, 0xC83A28, gripTilt);
        }
    } else if (grip == "grip_ergonomic") {
        b.polymer({0.0f, -0.058f, -0.028f}, {0.034f, 0.088f, 0.044f}, RUBBER, gripTilt);
    } else if (grip == "grip_control") {
        // Full-coverage rubberized combat revolver grip with finger grooves & 1st-person thumb pad
        b.polymer({0.0f, -0.058f, -0.027f}, {0.036f, 0.096f, 0.047f}, RUBBER, gripTilt);
        b.polymer({0.0f, -0.058f, -0.028f}, {0.0385f, 0.068f, 0.032f}, 0x282C33, gripTilt);
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.036f - 0.020f * f, -0.002f - 0.0074f * f}, {0.030f, 0.0075f, 0.0085f}, DARK, gripTilt);
        }
        b.polymer({0.0f, -0.104f, -0.046f}, {0.036f, 0.014f, 0.050f}, DARK, gripTilt);
        // Dark rubber thumb pad on left recoil shield above grip (visible in first-person!)
        b.polymer({-0.0135f, -0.004f, -0.006f}, {0.0045f, 0.016f, 0.026f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0160f, -0.004f, -0.013f + 0.007f * static_cast<float>(i)}, {0.0014f, 0.011f, 0.0026f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // --- Muzzle & shoulder stock -------------------------------------------
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, revolver::BARREL_Y, barrelEnd}, revolver::SCALE));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        model.muzzle = {0.0f, revolver::BARREL_Y, barrelEnd + 0.004f};
    }
    if (t.model(Slot::Stock) == "shoulder_stock" && pose.stockVisible) {
        b.steel({0.0f, -0.048f, -0.068f}, {0.024f, 0.028f, 0.028f}, DARK);
        b.cylinderZ({0.012f, -0.048f, -0.165f}, 0.008f, 0.19f, STEEL);
        b.cylinderZ({-0.012f, -0.048f, -0.165f}, 0.008f, 0.19f, STEEL);
        b.polymer({0.0f, -0.058f, -0.262f}, {0.034f, 0.092f, 0.020f}, RUBBER);
    }

    // --- Optic or classic revolver sights with orange ramp front post ------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        const float ySight = revolver::BARREL_Y + 0.5f * barrelThick + 0.008f;
        b.steel({-0.0065f, 0.044f, -0.008f}, {0.005f, 0.009f, 0.009f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0065f, 0.044f, -0.008f}, {0.005f, 0.009f, 0.009f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0f, ySight + 0.005f, barrelEnd - 0.012f}, {0.004f, 0.011f, 0.016f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, ySight + 0.0085f, barrelEnd - 0.0208f}, {0.003f, 0.003f, 0.0018f}, 0xFF5A24, Mat4{},
               InstanceKind::Emissive);
        model.sightHeight = ySight + 0.008f;
    } else {
        b.steel({0.0f, 0.041f, 0.090f}, {0.018f, 0.005f, 0.095f}, DARK);
        b.setBasis(offsetBox(M4_OPTIC, revolver::OPTIC, (optic == "red_dot_mini" || optic == "optic_micro") ? 1.0f : 0.82f));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- Ammo tag, side rail, charm ----------------------------------------
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, revolver::AMMO_TAG, revolver::SCALE));
        drawAmmoTag(b, roundColor);
        b.resetBasis();
    }
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, {0.0f, -0.003f, std::min(barrelEnd - 0.016f, 0.145f)}, 0.78f, rotationZ(-0.5f * PI)));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, revolver::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt, 0.85f);
    }

    // --- Hands (with single-round reload cartridge in left hand!) ----------
    if (pose.hands) {
        const Mat4 pRot = rotationX(0.32f);
        b.polymer({0.004f, -0.056f, -0.032f}, {0.045f, 0.068f, 0.052f}, GLOVE, pRot);
        b.polymer({0.025f, -0.054f, -0.024f}, {0.007f, 0.048f, 0.022f}, KNUCKLE, pRot);
        Vec3 handPos{-0.026f, -0.058f, -0.012f};
        if (pose.shell >= 0.0f) {
            const float p = pose.shell;
            const Vec3 bottom{-0.075f, -0.155f, 0.010f}, atDrum{-0.058f, 0.005f, -0.010f}, seated{-0.048f, 0.008f, 0.022f};
            if (p < 0.25f) handPos = lerp(handPos, bottom, smoothstep(p / 0.25f));
            else if (p < 0.50f) handPos = lerp(bottom, atDrum, smoothstep((p - 0.25f) / 0.25f));
            else if (p < 0.75f) handPos = lerp(atDrum, seated, smoothstep((p - 0.50f) / 0.25f));
            else handPos = lerp(seated, handPos, smoothstep((p - 0.75f) / 0.25f));
            if (p >= 0.20f && p < 0.72f) {
                const Vec3 rPos = handPos + Vec3{0.016f, 0.012f, 0.024f};
                b.cylinderZ(rPos, 0.0095f, 0.036f, roundColor, InstanceKind::WeaponBare);
            }
        } else if (pose.magDrop > 0.0f) {
            handPos = lerp(handPos, Vec3{-0.064f, -0.012f, 0.006f}, pose.magDrop);
        }
        b.polymer(handPos, {0.030f, 0.064f, 0.054f}, GLOVE, pRot);
        b.polymer(handPos + Vec3{-0.014f, 0.002f, 0.008f}, {0.006f, 0.044f, 0.022f}, KNUCKLE, pRot);
        drawPlayerForearm(b, handPos + Vec3{-0.060f, -0.080f, -0.180f}, rotationY(0.35f) * rotationX(-0.45f), 0.32f, 0.058f,
                          true);
        drawPlayerForearm(b, {0.060f, -0.140f, -0.195f}, rotationY(-0.32f) * rotationX(-0.45f), 0.32f, 0.058f, false);
    }
}

Vec3 slotAnchorRevolver(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.078f, 0.095f};
    case Slot::Muzzle: return {0.0f, revolver::BARREL_Y, 0.235f};
    case Slot::Barrel: return {0.0f, 0.052f, 0.165f};
    case Slot::Ammo: return {-0.022f, 0.007f, 0.048f};
    case Slot::Stock: return {0.0f, -0.056f, -0.145f};
    case Slot::Grip: return {0.0f, -0.070f, -0.032f};
    case Slot::SideRail: return {0.0f, -0.026f, 0.145f};
    case Slot::Trigger: return {0.0f, -0.034f, 0.016f};
    case Slot::ConversionKit: return {0.0f, 0.026f, 0.048f};
    case Slot::Cosmetic: return {0.0f, 0.018f, 0.115f};
    case Slot::Charm: return revolver::CHARM + Vec3{-0.014f, -0.010f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
