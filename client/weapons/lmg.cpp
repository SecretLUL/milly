#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 6. Light Machine Gun (M249 SAW): boxy steel receiver with hinged feed
//    cover, green 100-round box magazine (60/150/200 attachments) and
//    visible brass ammo belt, ventilated heatshield, carry handle
// ---------------------------------------------------------------------------

namespace lmg {
const float BARREL_Y = 0.016f, BARREL_START = 0.18f;
const Vec3 OPTIC{0.0f, 0.062f, -0.02f};
const Vec3 UNDERBARREL{0.0f, -0.036f, 0.28f};
const Vec3 SIDE{-0.044f, 0.012f, 0.30f};
const Vec3 STOCK{0.0f, 0.002f, -0.145f};
const Vec3 GRIP{0.0f, -0.082f, -0.088f};
const Vec3 TRIGGER{0.0f, -0.050f, -0.035f};
const Vec3 AMMO_TAG{-0.033f, 0.014f, 0.065f};
const Vec3 CHARM{-0.031f, -0.006f, -0.125f};
constexpr unsigned int BOX_GREEN = 0x424E38;
constexpr unsigned int POUCH_TAN = 0x5B5742;
constexpr unsigned int BRASS = 0xD2AA48;
} // namespace lmg

void buildLmg(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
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
    const bool stanag = conv == "m249_stanag";

    // --- Massive boxy M249 steel receiver with feed cover & rail ------------
    b.steel({0.0f, 0.004f, 0.010f}, {0.062f, 0.064f, 0.310f}, receiver);
    // Side reinforcement ribs & rivets
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.032f, -0.012f, 0.010f}, {0.003f, 0.014f, 0.275f}, b.tone(receiver, 0.80f), Mat4{}, Shape::Box);
        for (float z : {-0.110f, -0.045f, 0.095f, 0.142f}) {
            b.cylinderX({side * 0.0325f, 0.004f, z}, 0.0065f, 0.004f, PIN, InstanceKind::WeaponBare);
        }
    }
    // Stepped upper feed cover with rear release latches (pivots open around front hinge during reload!)
    const float coverOpen = std::clamp(pose.topCover, 0.0f, 1.0f);
    const Vec3 coverHinge{0.0f, 0.044f, 0.115f};
    const Mat4 coverMat =
        coverOpen > 1.0e-5f ? (translation(coverHinge) * rotationX(1.12f * coverOpen) * translation(-coverHinge)) : Mat4{};
    if (coverOpen > 1.0e-5f) {
        // Front hinge pin & recessed internal feed tray revealed when top cover lifts open.
        b.cylinderX(coverHinge, 0.009f, 0.058f, PIN, InstanceKind::WeaponBare);
        b.part({0.0f, 0.0365f, 0.010f}, {0.048f, 0.003f, 0.195f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.steel({0.0f, 0.0372f, 0.025f}, {0.044f, 0.0025f, 0.056f}, DARK, Mat4{}, Shape::Box); // feed tray plate
        b.setBasis(coverMat);
    }
    b.steel({0.0f, 0.042f, -0.005f}, {0.056f, 0.018f, 0.240f}, b.tone(receiver, 0.88f));
    b.steel({0.0f, 0.044f, -0.130f}, {0.042f, 0.012f, 0.018f}, DARK); // rear cover latch
    b.steel({0.0f, 0.055f, -0.005f}, {0.026f, 0.009f, 0.228f}, DARK); // Picatinny rail
    drawRailNotches(b, 0.0605f, -0.105f, 0.095f, 0.022f);
    if (coverOpen > 1.0e-5f) b.resetBasis();

    // Right ejection port + bolt + right-side charging handle (typical M249)
    model.ejectionPort = {0.035f, 0.006f, 0.035f};
    b.part({0.0318f, 0.006f, 0.035f}, {0.002f, 0.024f, 0.072f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0326f, 0.006f, 0.056f - 0.034f * pose.bolt}, {0.0025f, 0.016f, 0.028f}, BOLT_METAL, Mat4{},
           Shape::Box);
    const Vec3 chargingHandle{0.040f, 0.004f, 0.070f - 0.085f * pose.chargingHandle};
    b.part({0.0315f, 0.004f, 0.025f}, {0.002f, 0.007f, 0.130f}, BLACK, Mat4{}, InstanceKind::Normal); // guide slot
    b.cylinderX(chargingHandle, 0.009f, 0.022f, DARK);
    b.cylinderY(chargingHandle + Vec3{0.010f, 0.008f, 0.0f}, 0.011f, 0.026f, RUBBER, InstanceKind::WeaponPolymer);

    // Left feed tray opening for ammo belt + STANAG magwell (or sleek assault magwell conversion!)
    if (stanag) {
        // Flush low-profile bottom dust cover replacing bulky ammo box hanger
        b.steel({0.0f, -0.031f, 0.030f}, {0.050f, 0.008f, 0.088f}, DARK);
        // Angled left-side STANAG assault magwell chute firmly docked into receiver
        const Mat4 stanagWellRot = rotationZ(-0.62f);
        b.steel({-0.044f, -0.022f, 0.034f}, {0.042f, 0.056f, 0.072f}, receiver, stanagWellRot);
        b.steel({-0.058f, -0.032f, 0.034f}, {0.045f, 0.010f, 0.076f}, DARK, stanagWellRot); // flared magwell lip
        b.cylinderX({-0.036f, -0.004f, 0.034f}, 0.009f, 0.012f, PIN, InstanceKind::WeaponBare); // mag release button
    } else {
        b.steel({-0.034f, 0.006f, 0.025f}, {0.012f, 0.022f, 0.068f}, DARK);
        b.steel({0.0f, -0.036f, 0.030f}, {0.052f, 0.020f, 0.088f}, DARK); // bottom box hanger
    }
    if (caliber) {
        b.steel({0.0f, 0.022f, 0.015f}, {0.066f, 0.020f, 0.160f}, BRONZE);
    }

    // --- Forend / handguard with heatshield, gas tube & carry handle --------
    b.polymer({0.0f, -0.010f, 0.268f}, {0.058f, 0.044f, 0.215f}, plastic);
    // Ribbed sides + lower accessory rail
    for (int i = 0; i < 5; ++i) {
        const float z = 0.190f + 0.038f * static_cast<float>(i);
        b.part({-0.0298f, -0.010f, z}, {0.002f, 0.016f, 0.020f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0298f, -0.010f, z}, {0.002f, 0.016f, 0.020f}, BLACK, Mat4{}, InstanceKind::Normal);
    }
    b.steel({0.0f, -0.034f, 0.275f}, {0.024f, 0.007f, 0.185f}, DARK); // bottom rail
    // Perforated upper heatshield over barrel
    b.polymer({0.0f, 0.034f, 0.270f}, {0.046f, 0.022f, 0.200f}, DARK);
    for (int i = 0; i < 6; ++i) {
        const float z = 0.192f + 0.031f * static_cast<float>(i);
        b.part({-0.012f, 0.0455f, z}, {0.008f, 0.002f, 0.016f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.012f, 0.0455f, z}, {0.008f, 0.002f, 0.016f}, BLACK, Mat4{}, InstanceKind::Normal);
    }
    // Folded M249 carry handle on front right (anchored flush to heatshield)
    b.steel({0.028f, 0.026f, 0.220f}, {0.018f, 0.010f, 0.095f}, DARK);
    b.cylinderZ({0.038f, 0.026f, 0.220f}, 0.016f, 0.072f, RUBBER, InstanceKind::WeaponPolymer);

    // --- Heavy barrel with gas cylinder & front sight tower ----------------
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.39f, barrelThick = 0.024f;
    if (barrel == "barrel_short") barrelLen = 0.26f;
    else if (barrel == "barrel_carbon") {
        barrelLen = 0.30f;
        barrelThick = 0.022f;
    } else if (barrel == "barrel_long") barrelLen = 0.50f;
    else if (barrel == "barrel_heavy") barrelThick = 0.033f;
    const float barrelEnd = lmg::BARREL_START + barrelLen;
    b.cylinderZ({0.0f, lmg::BARREL_Y, lmg::BARREL_START + 0.5f * barrelLen}, barrelThick, barrelLen, DARK);
    // Lower gas cylinder with regulator
    const float gasEnd = std::min(barrelEnd - 0.07f, 0.43f);
    b.cylinderZ({0.0f, -0.012f, 0.5f * (0.36f + gasEnd)}, 0.018f, std::max(gasEnd - 0.36f, 0.03f), STEEL);
    b.steel({0.0f, 0.004f, gasEnd}, {0.024f, 0.042f, 0.028f}, STEEL); // gas block
    if (barrel == "barrel_heavy") {
        for (int i = 0; i < 4; ++i) {
            const float rz = std::min(barrelEnd - 0.03f, 0.39f + 0.036f * static_cast<float>(i));
            b.cylinderZ({0.0f, lmg::BARREL_Y, rz}, 0.040f, 0.010f, STEEL);
        }
    }

    // --- Muzzle ----------------------------------------------------------------
    b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, lmg::BARREL_Y, barrelEnd}, 1.12f));
    model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, t.model(Slot::Muzzle), barrelEnd)});
    b.resetBasis();

    // --- Stock (classic M249 SAW stock or attached stock) --------------------
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            // M249 buttstock: steel endplate, solid polymer butt with shoulder rest & rubber pad
            b.steel({0.0f, 0.002f, -0.155f}, {0.056f, 0.060f, 0.024f}, DARK);
            b.polymer({0.0f, -0.004f, -0.258f}, {0.044f, 0.054f, 0.190f}, plastic);
            b.polymer({0.0f, -0.052f, -0.275f}, {0.036f, 0.022f, 0.155f}, b.tone(plastic, 0.85f), rotationX(-0.24f));
            b.steel({0.0f, 0.026f, -0.320f}, {0.042f, 0.008f, 0.068f}, STEEL); // folding shoulder rest
            b.cylinderX({-0.024f, -0.006f, -0.290f}, 0.011f, 0.005f, PIN, InstanceKind::WeaponBare);
            b.polymer({0.0f, -0.028f, -0.358f}, {0.048f, 0.118f, 0.022f}, RUBBER);
        } else {
            b.setBasis(offsetBox(M4_STOCK, lmg::STOCK, 1.08f));
            drawStock(b, stock, plastic);
            b.resetBasis();
        }
    }
    b.setBasis(offsetBox(M4_GRIP, lmg::GRIP, 1.05f));
    drawGrip(b, t.model(Slot::Grip), plastic);
    b.steel({0.0f, -0.034f, -0.035f}, {0.034f, 0.016f, 0.076f}, DARK); // trigger housing under receiver
    b.setBasis(offsetBox(M4_TRIGGER, lmg::TRIGGER));
    drawTrigger(b, t.model(Slot::Trigger));
    b.resetBasis();

    // --- Optic or classic M249 drum/post iron sights -------------------------
    const std::string& optic = t.model(Slot::Optic);
    const float frontSightZ = std::min(barrelEnd - 0.04f, 0.45f);
    if (optic.empty()) {
        // Rear sight sits on the hinged feed-tray cover (pivots open with topCover).
        if (coverOpen > 1.0e-5f) b.setBasis(coverMat);
        b.steel({0.0f, 0.063f, -0.105f}, {0.030f, 0.010f, 0.026f}, DARK);
        b.steel({-0.0115f, 0.074f, -0.105f}, {0.005f, 0.018f, 0.012f}, DARK);
        b.steel({0.0115f, 0.074f, -0.105f}, {0.005f, 0.018f, 0.012f}, DARK);
        b.cylinderX({0.018f, 0.066f, -0.105f}, 0.010f, 0.006f, PIN, InstanceKind::WeaponBare);
        if (coverOpen > 1.0e-5f) b.resetBasis();
        // Front sight tower
        b.steel({0.0f, 0.046f, frontSightZ}, {0.020f, 0.044f, 0.022f}, STEEL);
        b.steel({-0.011f, 0.072f, frontSightZ}, {0.0038f, 0.022f, 0.014f}, DARK);
        b.steel({0.011f, 0.072f, frontSightZ}, {0.0038f, 0.022f, 0.014f}, DARK);
        b.steel({0.0f, 0.070f, frontSightZ}, {0.0032f, 0.016f, 0.005f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, 0.0785f, frontSightZ}, {0.0028f, 0.0024f, 0.004f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = 0.0790f;
    } else {
        // Low front sight base stays low so it never intrudes into optic window.
        b.steel({0.0f, 0.038f, frontSightZ}, {0.018f, 0.028f, 0.020f}, STEEL);
        const Mat4 opticBase = offsetBox(M4_OPTIC, lmg::OPTIC);
        b.setBasis(coverOpen > 1.0e-5f ? (coverMat * opticBase) : opticBase);
        const float opticY = drawOptic(b, optic);
        model.sightHeight = transformPoint(opticBase, {0.0f, opticY, 0.0f}).y;
        b.resetBasis();
    }

    // --- Ammo box / cloth pouch + visible brass ammo belt (or side-mounted 45-rd STANAG mag!) ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.036f, 0.030f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.02f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const float beltOff = std::clamp(pose.beltFeed, 0.0f, 1.0f);
    const std::string& mag = t.model(Slot::Magazine);
    float boxBottom = -0.155f;
    if (!pose.magRemoved) {
        if (stanag) {
            // Side-mounted 45-rd curved STANAG magazine emerging from the left-side angled magwell
            const float magLen = (mag == "belt_small") ? 0.130f
                                                       : ((mag == "mag_extended" || mag == "belt_large") ? 0.215f : 0.185f);
            const float magWidth = (mag == "belt_large") ? 0.042f : 0.026f; // 60-rd casket vs 45-rd STANAG
            const float tiltZ = -0.62f;
            const Vec3 magDir{-std::sin(-tiltZ), -std::cos(-tiltZ), 0.0f}; // downward & left along magwell axis
            const Vec3 stanagOff = magDir * (0.20f * drop);
            const Vec3 root{-0.044f, -0.022f, 0.034f};
            const Vec3 mid = root + magDir * (0.5f * magLen) + stanagOff;
            const Vec3 tip = root + magDir * magLen + stanagOff;
            const Mat4 magRot = rotationZ(tiltZ) * rotationX(-0.08f);
            b.steel(mid, {magWidth, magLen, 0.062f}, DARK, magRot);
            // Stamped STANAG steel stiffening ribs
            b.steel(mid + Vec3{0.0f, 0.0f, -0.012f}, {magWidth + 0.0024f, magLen - 0.024f, 0.010f}, STEEL, magRot,
                    Shape::Box);
            b.steel(mid + Vec3{0.0f, 0.0f, 0.014f}, {magWidth + 0.0024f, magLen - 0.024f, 0.010f}, STEEL, magRot,
                    Shape::Box);
            // Rubberized baseplate floorplate
            b.polymer(tip, {magWidth + 0.005f, 0.011f, 0.066f}, RUBBER, magRot);
            if (t.has(Slot::Ammo)) {
                b.polymer(root + magDir * (magLen - 0.026f) + stanagOff, {magWidth + 0.004f, 0.012f, 0.064f},
                          t.colorOf(Slot::Ammo, 0xC8A23C), magRot);
            }
        } else {
            if (magMoving) b.setBasis(magMat);
            if (mag == "belt_small") {
                // Compact 60-round cloth pouch (nylon bag)
                b.polymer({0.0f, -0.088f, 0.030f}, {0.070f, 0.092f, 0.086f}, lmg::POUCH_TAN);
                b.polymer({0.0f, -0.088f, 0.030f}, {0.073f, 0.014f, 0.088f}, DARK); // strap
                b.steel({0.0f, -0.044f, 0.030f}, {0.056f, 0.012f, 0.078f}, DARK);
                boxBottom = -0.134f;
            } else if (mag == "belt_large") {
                // Large 200-round ammo box with reinforcement ribs
                b.polymer({0.0f, -0.114f, 0.030f}, {0.118f, 0.146f, 0.126f}, darken(lmg::BOX_GREEN, 0.85f));
                for (int i = -1; i <= 1; ++i) {
                    b.polymer({0.0f, -0.114f, 0.030f + 0.034f * static_cast<float>(i)},
                              {0.122f, 0.126f, 0.009f}, darken(lmg::BOX_GREEN, 0.70f), Mat4{}, Shape::Box);
                }
                b.steel({0.0f, -0.043f, 0.030f}, {0.088f, 0.014f, 0.110f}, DARK);
                boxBottom = -0.187f;
            } else if (mag == "mag_extended") {
                // 150-round box
                b.polymer({0.0f, -0.106f, 0.030f}, {0.098f, 0.134f, 0.114f}, lmg::BOX_GREEN);
                b.polymer({0.0f, -0.106f, 0.030f}, {0.101f, 0.014f, 0.116f}, darken(lmg::BOX_GREEN, 0.75f));
                b.steel({0.0f, -0.042f, 0.030f}, {0.074f, 0.012f, 0.100f}, DARK);
                boxBottom = -0.173f;
            } else {
                // Classic green 100-round M249 box
                b.polymer({0.0f, -0.098f, 0.030f}, {0.086f, 0.116f, 0.102f}, lmg::BOX_GREEN);
                b.polymer({0.0f, -0.098f, 0.030f}, {0.089f, 0.012f, 0.104f}, darken(lmg::BOX_GREEN, 0.75f));
                b.steel({0.0f, -0.042f, 0.030f}, {0.066f, 0.012f, 0.090f}, DARK);
                boxBottom = -0.156f;
            }
            if (t.has(Slot::Ammo)) {
                b.polymer({0.0f, boxBottom + 0.016f, 0.030f}, {0.092f, 0.012f, 0.072f},
                          t.colorOf(Slot::Ammo, 0xC8A23C));
            }
            if (magMoving) b.resetBasis();

            // Visible brass ammo belt on left side feeding from box up into feed tray (box-fed builds only; drapes cleanly during reload!)
            const unsigned int tipColor = t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, 0xB86D3A) : 0xB86D3A;
            const Vec3 beltDropOff = magOffset * 0.5f + Vec3{-0.008f * beltOff, -0.032f * beltOff, 0.0f};
            b.steel(Vec3{-0.036f, -0.024f, 0.025f} + beltDropOff, {0.016f, 0.054f, 0.044f}, DARK); // belt chute
            for (int i = 0; i < 4; ++i) {
                const float f = static_cast<float>(i);
                const Vec3 p = Vec3{-0.041f + 0.0025f * f, -0.042f + 0.015f * f, 0.025f} +
                               magOffset * (1.0f - 0.15f * f) +
                               Vec3{-0.012f * beltOff * (0.25f + 0.25f * f), -0.038f * beltOff * (0.3f + 0.22f * f), 0.0f};
                b.cylinderZ(p, 0.0085f, 0.038f, lmg::BRASS, InstanceKind::WeaponBare);
                b.cylinderZ(p + Vec3{0.0f, 0.0f, 0.024f}, 0.0055f, 0.014f, tipColor, InstanceKind::WeaponBare);
                b.steel(p + Vec3{-0.003f, 0.0f, -0.004f}, {0.005f, 0.009f, 0.012f}, DARK, Mat4{}, Shape::Box); // link
            }
            // Seated brass links visible across the open feed tray once belt is draped onto tray!
            if (coverOpen > 0.10f && beltOff < 0.85f) {
                const float seat = 1.0f - std::clamp(beltOff / 0.85f, 0.0f, 1.0f);
                for (int i = 0; i < 3; ++i) {
                    const float x = lerp(-0.034f, -0.016f + 0.012f * static_cast<float>(i), seat);
                    const float y = lerp(0.026f, 0.0405f, seat);
                    const Vec3 tp{x, y, 0.025f};
                    b.cylinderZ(tp, 0.0082f, 0.038f, lmg::BRASS, InstanceKind::WeaponBare);
                    b.cylinderZ(tp + Vec3{0.0f, 0.0f, 0.024f}, 0.0052f, 0.014f, tipColor, InstanceKind::WeaponBare);
                    b.steel(tp + Vec3{0.0f, 0.002f, -0.004f}, {0.008f, 0.006f, 0.012f}, DARK, Mat4{}, Shape::Box);
                }
            }
        }
    }
    if (t.has(Slot::Ammo)) {
        const unsigned int color = t.colorOf(Slot::Ammo, 0xC8A23C);
        b.setBasis(offsetBox(M4_AMMO_TAG, lmg::AMMO_TAG));
        drawAmmoTag(b, color);
        b.resetBasis();
    }

    // --- Underbarrel, side rail, charm -----------------------------------------
    b.setBasis(offsetBox(M4_UNDERBARREL, lmg::UNDERBARREL, 1.05f));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), pose.bipodRatio, plastic));
    if (t.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.038f, 0.255f};
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, lmg::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, lmg::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- Hands and forearms ----------------------------------------------------
    if (pose.hands) {
        Vec3 rightHand = lmg::GRIP + Vec3{0.004f, 0.002f, -0.003f};
        if (pose.handCharging > 0.0f) {
            rightHand = lerp(rightHand, chargingHandle + Vec3{0.016f, -0.010f, -0.010f}, pose.handCharging);
        }
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handAux > 0.0f || pose.handAuxAlt > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.038f, boxBottom + 0.045f, 0.030f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 coverTarget = transformPoint(coverMat, {-0.032f, 0.056f, -0.095f});
            const Vec3 beltTarget{-0.034f + 0.018f * (1.0f - beltOff), 0.044f - 0.046f * beltOff, 0.025f};
            hand = blendReloadHand(leftHand, magGrip, hMag, coverTarget, pose.handAux, beltTarget, pose.handAuxAlt);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.14f * drop, -0.14f * drop};
        }
        drawLongGunHands(b, rightHand, hand);
    }
}

Vec3 slotAnchorLmg(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.115f, -0.02f};
    case Slot::Muzzle: return {0.0f, lmg::BARREL_Y, 0.61f};
    case Slot::Barrel: return {0.0f, 0.055f, 0.44f};
    case Slot::Underbarrel: return {0.0f, -0.080f, 0.28f};
    case Slot::Magazine: return {0.0f, -0.125f, 0.03f};
    case Slot::Ammo: return {-0.045f, -0.025f, 0.03f};
    case Slot::Stock: return {0.0f, -0.010f, -0.26f};
    case Slot::Grip: return {0.0f, -0.125f, -0.10f};
    case Slot::SideRail: return {-0.044f, 0.012f, 0.30f};
    case Slot::Trigger: return {0.0f, -0.056f, -0.035f};
    case Slot::ConversionKit: return {-0.055f, -0.035f, 0.034f};
    case Slot::Cosmetic: return {0.0f, 0.010f, 0.22f};
    case Slot::Charm: return lmg::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
