#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 2. Submachine Gun (MP5): round steel upper receiver, slotted cocking tube,
//    tapered tropical handguard, smoothly curved 3-part magazine, A2 stock
// ---------------------------------------------------------------------------

namespace smg_parts {
const float BARREL_Y = -0.004f, BARREL_START = 0.29f;
const Vec3 OPTIC{0.0f, 0.052f, -0.01f};
const Vec3 UNDERBARREL{0.0f, -0.035f, 0.215f};
const Vec3 SIDE{-0.040f, -0.008f, 0.23f};
const Vec3 STOCK{0.0f, -0.002f, -0.12f};
const Vec3 GRIP{0.0f, -0.086f, -0.070f};
const Vec3 TRIGGER{0.0f, -0.050f, -0.020f};
const Vec3 MAGAZINE{0.0f, -0.045f, 0.085f};
const Vec3 AMMO_TAG{-0.0225f, 0.012f, 0.050f};
const Vec3 CHARM{-0.020f, 0.004f, -0.112f};
} // namespace smg_parts

void buildSmg(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int plastic = POLYMER, receiver = STEEL;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    if (cosmetic == "camo") {
        plastic = t.colorOf(Slot::Cosmetic, POLYMER);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool caliber = conv == "caliber";
    const bool mp5sd = conv == "mp5_sd";

    // --- Round steel upper receiver (iconic MP5 tube) + stamped lower ---
    b.cylinderZ({0.0f, 0.016f, 0.025f}, 0.038f, 0.298f, receiver);        // round upper tube
    b.steel({0.0f, -0.003f, 0.025f}, {0.039f, 0.040f, 0.295f}, receiver); // stamped sheet-metal receiver
    // Stamped side stiffening ribs
    b.steel({-0.020f, 0.002f, 0.015f}, {0.0025f, 0.010f, 0.220f}, b.tone(receiver, 0.80f), Mat4{}, Shape::Box);
    b.steel({0.020f, 0.002f, 0.015f}, {0.0025f, 0.010f, 0.220f}, b.tone(receiver, 0.80f), Mat4{}, Shape::Box);

    // Right ejection port with bare bolt
    model.ejectionPort = {0.022f, 0.014f, 0.050f};
    b.part({0.0202f, 0.014f, 0.050f}, {0.002f, 0.015f, 0.052f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0215f, 0.014f, 0.066f - 0.026f * pose.bolt}, {0.0025f, 0.011f, 0.020f}, BOLT_METAL, Mat4{},
           Shape::Box);

    // Round cocking tube in front with dark slot on left + H&K charging handle
    b.cylinderZ({0.0f, 0.020f, 0.235f}, 0.026f, 0.145f, receiver);
    b.cylinderZ({0.0f, 0.020f, 0.308f}, 0.024f, 0.008f, DARK); // cocking tube endcap
    b.part({-0.0132f, 0.021f, 0.232f}, {0.002f, 0.0055f, 0.092f}, BLACK, Mat4{}, InstanceKind::Normal); // guide slot
    b.part({-0.0125f, 0.026f, 0.192f}, {0.002f, 0.009f, 0.008f}, BLACK, Mat4{}, InstanceKind::Normal);  // lock notch (HK slap)
    const float hkLock = std::clamp(pose.handAux, 0.0f, 1.0f);
    const float chZ = 0.258f - 0.062f * pose.chargingHandle;
    const Vec3 chPivot{-0.013f, 0.025f + 0.0065f * hkLock, chZ};
    const Vec3 chargingHandle{-0.018f, 0.025f + 0.0065f * hkLock, chZ};
    if (hkLock > 0.001f) {
        b.setBasis(translation(chPivot) * rotationZ(-0.52f * hkLock) * translation(-chPivot));
    }
    b.cylinderX(chargingHandle, 0.0085f, 0.024f, DARK);
    b.cylinderX(chargingHandle + Vec3{-0.011f, 0.001f, 0.0f}, 0.011f, 0.007f, RUBBER, InstanceKind::WeaponPolymer);
    if (hkLock > 0.001f) b.resetBasis();

    // Handguard: either iconic MP5SD cylindrical ribbed integral suppressor shroud, or tropical handguard
    if (mp5sd) {
        // Cylindrical ribbed rubberized MP5SD handguard shroud wrapping the ported barrel
        b.cylinderZ({0.0f, -0.006f, 0.214f}, 0.050f, 0.168f, plastic, InstanceKind::WeaponPolymer);
        for (int i = 0; i < 8; ++i) {
            const float rz = 0.142f + 0.020f * static_cast<float>(i);
            b.cylinderZ({0.0f, -0.006f, rz}, 0.0525f, 0.007f, b.tone(plastic, 0.72f), InstanceKind::WeaponPolymer);
        }
        // Front collar ring & handguard retaining pin
        b.cylinderZ({0.0f, -0.006f, 0.296f}, 0.046f, 0.010f, DARK);
        b.cylinderX({0.0f, -0.006f, 0.268f}, 0.007f, 0.054f, PIN, InstanceKind::WeaponBare);
        // Bottom Picatinny clamp rail under SD shroud so all underbarrels dock solidly
        if (t.has(Slot::Underbarrel)) {
            b.steel({0.0f, -0.032f, 0.215f}, {0.022f, 0.009f, 0.115f}, DARK);
        }
    } else {
        // Tapered, rounded MP5 tropical handguard (round bottom, tapered front)
        b.polymer({0.0f, -0.007f, 0.205f}, {0.048f, 0.036f, 0.145f}, plastic);
        b.cylinderZ({0.0f, -0.016f, 0.208f}, 0.044f, 0.148f, plastic, InstanceKind::WeaponPolymer); // rounded belly
        b.wedge({0.0f, -0.014f, 0.285f}, {0.040f, 0.026f, 0.028f}, plastic, rotationY(PI), InstanceKind::WeaponPolymer); // nose
        for (int i = 0; i < 4; ++i) {
            const float z = 0.160f + 0.030f * static_cast<float>(i);
            b.polymer({0.0f, -0.020f, z}, {0.047f, 0.006f, 0.007f}, b.tone(plastic, 0.72f), Mat4{}, Shape::Box);
        }
        b.cylinderX({0.0f, -0.006f, 0.268f}, 0.007f, 0.050f, PIN, InstanceKind::WeaponBare); // handguard push pin
    }

    // SEF polymer trigger housing below + mag release paddle + push pin
    b.polymer({0.0f, -0.038f, -0.032f}, {0.037f, 0.032f, 0.125f}, plastic);
    b.wedge({0.0f, -0.038f, 0.042f}, {0.035f, 0.028f, 0.028f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
    b.steel({0.0f, -0.048f, 0.056f}, {0.012f, 0.020f, 0.008f}, DARK, rotationX(-0.22f)); // mag paddle
    b.cylinderX({-0.021f, -0.028f, -0.088f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);

    if (caliber) {
        b.steel({0.0f, 0.024f, 0.03f}, {0.044f, 0.018f, 0.26f}, BRONZE);
        b.part({0.0215f, 0.012f, 0.06f}, {0.004f, 0.016f, 0.06f}, BLACK, Mat4{}, InstanceKind::Normal);
    }

    // --- Barrel (round) with 3-lug collar (or MP5SD integral suppressor tube) ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.05f, barrelThick = 0.018f;
    if (barrel == "barrel_short") barrelLen = 0.022f;
    else if (barrel == "barrel_carbon") barrelLen = 0.032f;
    else if (barrel == "barrel_long") barrelLen = 0.14f;
    else if (barrel == "barrel_heavy") barrelThick = 0.028f;
    if (caliber) barrelThick *= 1.2f;
    float barrelEnd = smg_parts::BARREL_START + barrelLen;
    if (mp5sd) {
        // Thick cylindrical integral suppressor tube projecting cleanly from the ribbed SD shroud
        const float sdLen = 0.145f + (barrel == "barrel_long" ? 0.055f : (barrel == "barrel_short" ? -0.030f : 0.0f));
        const float sdDiam = (barrel == "barrel_heavy") ? 0.042f : 0.037f;
        barrelEnd = smg_parts::BARREL_START + sdLen;
        b.cylinderZ({0.0f, smg_parts::BARREL_Y, smg_parts::BARREL_START + 0.5f * sdLen}, sdDiam, sdLen, DARK);
        b.cylinderZ({0.0f, smg_parts::BARREL_Y, smg_parts::BARREL_START + 0.35f * sdLen}, sdDiam + 0.002f, 0.010f, STEEL);
        b.cylinderZ({0.0f, smg_parts::BARREL_Y, barrelEnd - 0.004f}, sdDiam - 0.003f, 0.008f, STEEL);
        b.cylinderZ({0.0f, smg_parts::BARREL_Y, barrelEnd + 0.001f}, 0.012f, 0.003f, BLACK, InstanceKind::Normal);
    } else {
        b.cylinderZ({0.0f, smg_parts::BARREL_Y, smg_parts::BARREL_START + 0.5f * barrelLen}, barrelThick, barrelLen, DARK);
        b.cylinderZ({0.0f, smg_parts::BARREL_Y, barrelEnd - 0.012f}, barrelThick + 0.005f, 0.008f,
                    barrel == "barrel_carbon" ? BOLT_METAL : STEEL); // 3-lug collar
        if (barrel == "barrel_heavy") {
            for (int i = 0; i < 2; ++i) {
                b.cylinderZ({0.0f, smg_parts::BARREL_Y, smg_parts::BARREL_START + 0.015f + 0.02f * static_cast<float>(i)}, 0.034f, 0.009f, STEEL);
            }
        }
    }
    // Front sight hood (open window for clean aiming) + front sling loop
    const bool lowOptic =
        t.model(Slot::Optic) == "red_dot" || t.model(Slot::Optic) == "holo" || t.model(Slot::Optic) == "optic_micro";
    const float hoodLower = lowOptic ? 0.008f : 0.0f;
    b.steel({0.0f, 0.031f, 0.300f}, {0.028f, 0.020f, 0.018f}, DARK);
    b.steel({0.0f, 0.061f - hoodLower, 0.300f}, {0.028f, 0.0035f, 0.016f}, DARK, Mat4{}, Shape::Box);
    b.steel({-0.013f, 0.049f - 0.5f * hoodLower, 0.300f}, {0.0032f, 0.024f - hoodLower, 0.016f}, DARK, Mat4{},
            Shape::Box);
    b.steel({0.013f, 0.049f - 0.5f * hoodLower, 0.300f}, {0.0032f, 0.024f - hoodLower, 0.016f}, DARK, Mat4{},
            Shape::Box);
    b.cylinderX({-0.016f, 0.018f, 0.302f}, 0.010f, 0.004f, PIN, InstanceKind::WeaponBare); // front sling loop

    // --- Muzzle ----------------------------------------------------------------
    b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, smg_parts::BARREL_Y, barrelEnd}));
    model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, t.model(Slot::Muzzle), barrelEnd)});
    b.resetBasis();

    // --- Fixed MP5 A2 stock (sloped with steel endcap) or attached stock ----
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            b.steel({0.0f, 0.002f, -0.132f}, {0.043f, 0.056f, 0.032f}, DARK);                    // steel endcap
            b.cylinderX({0.0f, -0.016f, -0.132f}, 0.008f, 0.048f, PIN, InstanceKind::WeaponBare); // takedown pin
            b.polymer({0.0f, -0.008f, -0.232f}, {0.036f, 0.054f, 0.185f}, plastic);               // main body
            b.wedge({0.0f, -0.050f, -0.254f}, {0.034f, 0.036f, 0.140f}, plastic, rotationX(PI),
                    InstanceKind::WeaponPolymer);                                                 // sloped lower edge
            b.cylinderX({-0.019f, -0.012f, -0.270f}, 0.012f, 0.004f, PIN, InstanceKind::WeaponBare); // sling loop
            b.polymer({0.0f, -0.024f, -0.330f}, {0.039f, 0.100f, 0.022f}, RUBBER);                // rubber buttpad
        } else {
            b.setBasis(offsetBox(M4_STOCK, smg_parts::STOCK));
            drawStock(b, stock, plastic);
            b.resetBasis();
        }
    }
    b.setBasis(offsetBox(M4_GRIP, smg_parts::GRIP));
    drawGrip(b, t.model(Slot::Grip), plastic);
    b.setBasis(offsetBox(M4_TRIGGER, smg_parts::TRIGGER));
    drawTrigger(b, t.model(Slot::Trigger));
    b.resetBasis();

    // --- Optic (claw mount) or open drum & post iron sights ----------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        b.cylinderY({0.0f, 0.039f, -0.080f}, 0.024f, 0.011f, DARK);
        b.cylinderY({0.0f, 0.043f, -0.080f}, 0.025f, 0.0025f, PIN, InstanceKind::WeaponBare); // drum index ring
        b.steel({-0.0105f, 0.050f, -0.080f}, {0.005f, 0.014f, 0.014f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0105f, 0.050f, -0.080f}, {0.005f, 0.014f, 0.014f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0f, 0.0445f, 0.300f}, {0.0028f, 0.013f, 0.006f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, 0.0512f, 0.2982f}, {0.0026f, 0.0024f, 0.0030f}, 0xE8E8E8, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = 0.0515f;
    } else {
        b.steel({0.0f, 0.043f, -0.01f}, {0.028f, 0.016f, 0.105f}, DARK); // claw mount
        b.cylinderX({-0.016f, 0.036f, -0.042f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({-0.016f, 0.036f, 0.022f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
        b.setBasis(offsetBox(M4_OPTIC, smg_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- Smoothly curved 3-segment steel magazine --------------------------
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.045f, 0.085f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.03f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    b.steel({0.0f, -0.038f, 0.085f}, {0.032f, 0.034f, 0.048f}, receiver); // magwell
    const std::string& magazine = t.model(Slot::Magazine);
    float magBottom = -0.16f;
    const std::size_t beforeMag = model.parts.size();
    if (magazine.empty()) {
        if (magMoving) b.setBasis(magMat);
        // Smoothly forward-curved 3-segment steel magazine (authentic MP5 curve, no steps!)
        b.steel(Vec3{0.0f, -0.070f, 0.085f}, {0.023f, 0.050f, 0.036f}, DARK, rotationX(-0.10f));
        b.steel(Vec3{0.0f, -0.114f, 0.092f}, {0.023f, 0.050f, 0.036f}, DARK, rotationX(-0.24f));
        b.steel(Vec3{0.0f, -0.155f, 0.106f}, {0.023f, 0.048f, 0.036f}, DARK, rotationX(-0.38f));
        b.steel(Vec3{0.0f, -0.114f, 0.092f}, {0.025f, 0.046f, 0.009f}, STEEL, rotationX(-0.24f), Shape::Box);
        b.steel(Vec3{0.0f, -0.178f, 0.116f}, {0.027f, 0.008f, 0.041f}, STEEL, rotationX(-0.38f));
        if (magMoving) b.resetBasis();
    } else {
        const Mat4 baseMag = offsetBox(M4_MAGAZINE, smg_parts::MAGAZINE, 0.9f, rotationX(-0.10f));
        b.setBasis(magMoving ? (magMat * baseMag) : baseMag);
        magBottom = drawMagazine(b, magazine, Vec3{});
        b.resetBasis();
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int color = t.colorOf(Slot::Ammo, 0xC8A23C);
        (void)magBottom;
        b.setBasis(offsetBox(M4_AMMO_TAG, smg_parts::AMMO_TAG));
        drawAmmoTag(b, color);
        b.resetBasis();
    }

    // --- Underbarrel, side rail, charm -------------------------------------
    b.setBasis(offsetBox(M4_UNDERBARREL, smg_parts::UNDERBARREL));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), pose.bipodRatio, plastic));
    if (t.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.040f, 0.20f};
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, smg_parts::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, smg_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.012f, -0.132f, 0.098f}) +
                                 Vec3{-0.085f, -0.20f, -0.055f} * hPouch;
            const Vec3 slapTarget = chargingHandle +
                                    Vec3{-0.026f - 0.012f * std::max(pose.handAuxAlt, 0.0f),
                                         0.004f + 0.042f * pose.handAuxAlt, -0.004f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, slapTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.13f * drop, -0.10f * drop};
        }
        drawLongGunHands(b, {0.004f, -0.086f, -0.073f}, hand);
    }
}

Vec3 slotAnchorSmg(Slot slot) {
    switch (slot) {
    case Slot::Muzzle: return {0.0f, -0.004f, 0.37f};
    case Slot::Barrel: return {0.0f, 0.030f, 0.31f};
    case Slot::Underbarrel: return {0.0f, -0.075f, 0.215f};
    case Slot::Magazine: return {0.0f, -0.12f, 0.10f};
    case Slot::Ammo: return {0.0f, -0.17f, 0.12f};
    case Slot::SideRail: return {-0.040f, -0.008f, 0.23f};
    case Slot::ConversionKit: return {0.0f, 0.036f, 0.04f};
    case Slot::Charm: return smg_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
