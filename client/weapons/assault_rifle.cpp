#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 1. Assault Rifle (M4A1): split upper/lower receiver, brass deflector,
//    forward assist, delta ring, tactical M-LOK/quad-rail handguard, gas block
// ---------------------------------------------------------------------------

void buildAssaultRifle(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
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
    const bool smg9mm = conv == "m4_9mm";

    // --- Split upper and lower receiver ----------------------------------------
    // Upper receiver (top, slimmer, rounded shoulders)
    b.steel({0.0f, 0.018f, 0.00f}, {0.043f, 0.039f, 0.242f}, receiver);
    // Fine dark seam between upper and lower
    b.part({0.0f, -0.002f, 0.00f}, {0.0445f, 0.0028f, 0.236f}, BLACK, Mat4{}, InstanceKind::Normal);
    // Lower receiver (bottom) + contoured magwell with front grip ribs
    b.steel({0.0f, -0.020f, -0.012f}, {0.041f, 0.036f, 0.210f}, receiver);
    b.steel({0.0f, -0.036f, 0.038f}, {0.043f, 0.038f, 0.072f}, receiver); // magwell
    b.steel({0.0f, -0.053f, 0.038f}, {0.046f, 0.007f, 0.076f}, DARK);     // flared magwell
    for (int i = 0; i < 3; ++i) {
        b.steel({0.0f, -0.028f - 0.009f * static_cast<float>(i), 0.075f}, {0.032f, 0.004f, 0.005f}, DARK, Mat4{},
                Shape::Box); // front magwell ribs
    }

    // Right-side ejection port with bare bolt, dust cover, brass deflector & forward assist
    model.ejectionPort = {0.024f, 0.018f, 0.035f};
    b.part({0.0222f, 0.018f, 0.035f}, {0.002f, 0.019f, 0.062f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0230f, 0.018f, 0.052f - 0.030f * pose.bolt}, {0.0025f, 0.013f, 0.024f}, BOLT_METAL, Mat4{},
           Shape::Box);
    b.steel({0.0235f, 0.003f, 0.035f}, {0.003f, 0.010f, 0.060f}, DARK);                              // open dust cover
    b.wedge({0.026f, 0.018f, -0.014f}, {0.010f, 0.018f, 0.020f}, receiver, rotationY(-0.5f * PI));     // brass deflector
    b.cylinderZ({0.026f, 0.010f, -0.066f}, 0.013f, 0.028f, DARK);                                    // forward assist
    b.cylinderZ({0.026f, 0.010f, -0.082f}, 0.015f, 0.006f, PIN, InstanceKind::WeaponBare);           // plunger button

    // Left side: bolt catch (ping-pong paddle), takedown pins (bare) & mag release right
    b.steel({-0.0225f, -0.004f, 0.022f}, {0.0045f, 0.022f, 0.012f}, DARK); // bolt catch
    b.cylinderX({-0.0225f, -0.024f, -0.088f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({-0.0225f, -0.024f, 0.080f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.0225f, -0.022f, 0.026f}, 0.010f, 0.004f, DARK); // mag release right

    // Rear charging handle with T-latch, catch, and guide rod into receiver
    const Vec3 chargingHandle{0.0f, 0.040f, -0.120f - 0.065f * pose.chargingHandle};
    b.steel(chargingHandle, {0.038f, 0.008f, 0.014f}, DARK);
    b.steel(chargingHandle + Vec3{-0.016f, 0.0f, -0.004f}, {0.010f, 0.009f, 0.012f}, STEEL);
    if (pose.chargingHandle > 0.01f) {
        const float rodFront = -0.098f;
        const float rodL = rodFront - chargingHandle.z;
        b.steel({0.0f, 0.040f, 0.5f * (chargingHandle.z + rodFront)}, {0.010f, 0.0055f, rodL}, DARK);
    }

    // --- Tactical handguard (delta ring, vented sides, rails) ----------------
    b.cylinderZ({0.0f, 0.008f, 0.124f}, 0.048f, 0.020f, DARK); // delta ring
    b.polymer({0.0f, 0.006f, 0.232f}, {0.048f, 0.052f, 0.205f}, plastic);
    // Side M-LOK / cooling slots (dark recesses)
    for (int i = 0; i < 4; ++i) {
        const float z = 0.165f + 0.042f * static_cast<float>(i);
        b.part({-0.0245f, 0.014f, z}, {0.002f, 0.008f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0245f, 0.014f, z}, {0.002f, 0.008f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({-0.0245f, -0.004f, z}, {0.002f, 0.007f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0245f, -0.004f, z}, {0.002f, 0.007f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
    }
    // Continuous top rail across receiver and handguard with fine notches
    b.steel({0.0f, 0.042f, 0.115f}, {0.026f, 0.010f, 0.415f}, DARK);
    drawRailNotches(b, 0.0478f, -0.075f, 0.310f, 0.022f);
    // Lower accessory rail on handguard
    b.steel({0.0f, -0.022f, 0.235f}, {0.022f, 0.007f, 0.175f}, DARK);
    // Front endcap and gas tube
    b.cylinderZ({0.0f, 0.008f, 0.335f}, 0.042f, 0.008f, STEEL);
    b.cylinderZ({0.0f, 0.027f, 0.355f}, 0.005f, 0.055f, BOLT_METAL, InstanceKind::WeaponBare); // gas tube

    if (caliber) {
        // Conversion kit: bronze upper with larger ejection port.
        b.steel({0.0f, 0.025f, 0.01f}, {0.047f, 0.028f, 0.215f}, BRONZE);
        b.part({0.0245f, 0.020f, 0.02f}, {0.004f, 0.018f, 0.07f}, BLACK, Mat4{}, InstanceKind::Normal);
    } else if (smg9mm) {
        // 9mm SMG conversion: compact blowback upper trim + dedicated 9mm magwell adapter block.
        b.steel({0.0f, 0.018f, 0.036f}, {0.045f, 0.026f, 0.076f}, b.tone(receiver, 0.86f));
        b.steel({0.0238f, 0.018f, 0.046f}, {0.004f, 0.017f, 0.026f}, DARK); // shorter 9mm port block
        b.steel({0.0f, -0.062f, 0.038f}, {0.037f, 0.024f, 0.058f}, DARK);   // 9mm magwell adapter
        b.steel({-0.0195f, -0.064f, 0.038f}, {0.004f, 0.010f, 0.022f}, PIN, Mat4{}, Shape::Box); // 9mm release catch
        b.steel({0.0f, -0.073f, 0.038f}, {0.039f, 0.005f, 0.046f}, STEEL);  // flared 9mm adapter lip
    }

    // --- Barrel (round) with gas block -----------------------------------------
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = smg9mm ? 0.115f : 0.18f, barrelThick = smg9mm ? 0.016f : 0.018f;
    if (barrel == "barrel_short") barrelLen = smg9mm ? 0.075f : 0.10f;
    else if (barrel == "barrel_carbon") {
        barrelLen = smg9mm ? 0.095f : 0.13f;
        barrelThick = 0.021f;
    } else if (barrel == "barrel_long") barrelLen = smg9mm ? 0.185f : 0.28f;
    else if (barrel == "barrel_heavy") barrelThick = 0.030f;
    else if (!barrel.empty()) barrelThick = 0.022f;
    if (caliber) barrelThick *= 1.25f;
    const float barrelStart = 0.33f, barrelEnd = barrelStart + barrelLen;
    b.cylinderZ({0.0f, 0.010f, barrelStart + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : DARK);
    if (smg9mm) {
        // Compact ventilated 9mm muzzle shroud over forward barrel
        const float shroudLen = std::max(barrelLen - 0.012f, 0.052f);
        const float shroudDiam = std::max(barrelThick + 0.013f, 0.033f);
        b.cylinderZ({0.0f, 0.010f, barrelStart + 0.5f * shroudLen}, shroudDiam, shroudLen, receiver);
        b.cylinderZ({0.0f, 0.010f, barrelStart + shroudLen - 0.005f}, shroudDiam + 0.002f, 0.008f, DARK);
        const int slots = std::max(2, static_cast<int>(shroudLen / 0.028f));
        for (int i = 0; i < slots; ++i) {
            const float sz = barrelStart + 0.018f + 0.024f * static_cast<float>(i);
            if (sz + 0.010f > barrelStart + shroudLen - 0.008f) break;
            b.part({-0.5f * shroudDiam - 0.0005f, 0.010f, sz}, {0.002f, 0.006f, 0.014f}, BLACK, Mat4{}, InstanceKind::Normal);
            b.part({0.5f * shroudDiam + 0.0005f, 0.010f, sz}, {0.002f, 0.006f, 0.014f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
    } else {
        // Low-profile gas block on barrel
        b.steel({0.0f, 0.014f, barrelStart + 0.036f}, {barrelThick + 0.012f, barrelThick + 0.018f, 0.028f}, STEEL);
    }
    if (barrel == "barrel_heavy") {
        for (int i = 0; i < 3; ++i) {
            b.cylinderZ({0.0f, 0.010f, barrelStart + 0.055f + 0.045f * static_cast<float>(i)}, 0.036f, 0.009f, STEEL);
        }
    } else if (barrel == "barrel_carbon") {
        for (int i = 0; i < 3; ++i) {
            b.cylinderZ({0.0f, 0.010f, barrelStart + 0.058f + 0.024f * static_cast<float>(i)}, barrelThick + 0.003f, 0.004f,
                        BOLT_METAL, InstanceKind::WeaponBare);
        }
    }

    // --- Muzzle ----------------------------------------------------------------
    model.muzzle = {0.0f, 0.010f, drawMuzzle(b, t.model(Slot::Muzzle), barrelEnd)};

    // --- Stock, grip, trigger --------------------------------------------------
    if (pose.stockVisible) drawStock(b, t.model(Slot::Stock), plastic);
    drawGrip(b, t.model(Slot::Grip), plastic);
    drawTrigger(b, t.model(Slot::Trigger));

    // --- Optic (or detailed flip-up rear sight & A-frame front sight) ----------
    const std::string& optic = t.model(Slot::Optic);
    model.sightHeight = 0.0655f;
    if (optic.empty()) {
        // Flip-up rear sight with windage knob and protective ears (exact sight line 0.0655)
        b.steel({0.0f, 0.0485f, -0.072f}, {0.028f, 0.009f, 0.024f}, DARK);
        b.steel({-0.0110f, 0.0600f, -0.072f}, {0.0055f, 0.018f, 0.011f}, DARK);
        b.steel({0.0110f, 0.0600f, -0.072f}, {0.0055f, 0.018f, 0.011f}, DARK);
        b.cylinderX({0.0165f, 0.052f, -0.072f}, 0.009f, 0.005f, PIN, InstanceKind::WeaponBare); // windage knob
        // Front sight base with protective ears and fine front post
        b.steel({0.0f, 0.0465f, 0.315f}, {0.024f, 0.010f, 0.026f}, DARK);
        b.steel({-0.0095f, 0.0590f, 0.315f}, {0.0032f, 0.019f, 0.010f}, DARK);
        b.steel({0.0095f, 0.0590f, 0.315f}, {0.0032f, 0.019f, 0.010f}, DARK);
        b.steel({0.0f, 0.0575f, 0.315f}, {0.0030f, 0.015f, 0.005f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, 0.0650f, 0.315f}, {0.0026f, 0.0022f, 0.004f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
    } else {
        model.sightHeight = drawOptic(b, optic);
    }

    // --- Magazine (moves & rocks during reload) and ammo -----------------------
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.040f, 0.038f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.03f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const std::string& mag = t.model(Slot::Magazine);
    float magBottom = -0.18f;
    const bool useStick9mm = smg9mm && mag != "drum" && mag != "dual_mag";
    if (useStick9mm) {
        // Slim 32-round 9mm straight stick magazine docked into magwell adapter
        const float stickH = (mag == "mag_compact") ? 0.110f : (mag == "mag_extended" ? 0.205f : 0.168f);
        const float stickA = -0.04f;
        const Mat4 stickRot = rotationX(stickA);
        const Vec3 stickCenter = Vec3{0.0f, -0.068f - 0.5f * stickH, 0.038f};
        b.steel(stickCenter, {0.021f, stickH, 0.033f}, DARK, stickRot);
        // Side stiffening ribs & rear spine
        b.steel(stickCenter + Vec3{0.0f, 0.004f, -0.017f}, {0.016f, stickH - 0.016f, 0.003f}, STEEL, stickRot,
                Shape::Box);
        if (mag == "mag_fast") {
            constexpr unsigned int LOOP_ACCENT = 0xD4682A;
            const Vec3 down{0.0f, -std::cos(stickA), -std::sin(stickA)};
            const Vec3 fwd{0.0f, -std::sin(stickA), std::cos(stickA)};
            const Vec3 bp = stickCenter + Vec3{0.0f, -0.5f * stickH - 0.004f, 0.0f};
            b.polymer(bp, {0.031f, 0.013f, 0.044f}, RUBBER, stickRot);
            b.polymer(bp + down * 0.012f + fwd * 0.010f, {0.018f, 0.016f, 0.0055f}, LOOP_ACCENT, stickRot);
            b.polymer(bp + down * 0.012f - fwd * 0.010f, {0.018f, 0.016f, 0.0055f}, LOOP_ACCENT, stickRot);
            b.polymer(bp + down * 0.020f, {0.020f, 0.006f, 0.026f}, LOOP_ACCENT, stickRot);
        } else {
            b.steel(stickCenter + Vec3{0.0f, -0.5f * stickH - 0.003f, 0.0f}, {0.025f, 0.009f, 0.038f}, RUBBER, stickRot);
        }
        magBottom = -0.068f - stickH - 0.006f;
    } else {
        magBottom = drawMagazine(b, mag, Vec3{});
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int color = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved && mag != "drum") {
            if (useStick9mm) {
                b.polymer(Vec3{0.0f, magBottom + 0.024f, 0.039f}, {0.024f, 0.011f, 0.036f}, color, rotationX(-0.04f));
            } else {
                b.polymer(Vec3{0.0f, magBottom + 0.018f, 0.049f}, {0.034f, 0.012f, 0.060f}, color, rotationX(-0.22f));
            }
        }
        if (magMoving) b.resetBasis();
        drawAmmoTag(b, color);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- Underbarrel, side rail, charm -----------------------------------------
    const Vec3 leftHand = drawUnderbarrel(b, model, t.model(Slot::Underbarrel), pose.bipodRatio, plastic);
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    model.sideRail = drawSideRail(b, side);
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, M4_CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- Hands and forearms ----------------------------------------------------
    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handAux > 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.012f, std::max(magBottom + 0.038f, -0.145f), 0.044f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 boltCatch{-0.046f + 0.014f * pose.handAuxAlt, -0.006f, 0.020f};
            const Vec3 chTarget = chargingHandle + Vec3{-0.012f, 0.030f, -0.020f};
            hand = blendReloadHand(leftHand, magGrip, hMag, boltCatch, pose.handAux, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.13f * drop, -0.12f * drop};
        }
        drawLongGunHands(b, {0.004f, -0.078f, -0.078f}, hand);
    }
}

Vec3 slotAnchorAssaultRifle(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.105f, 0.00f};
    case Slot::Muzzle: return {0.0f, 0.010f, 0.56f};
    case Slot::Barrel: return {0.0f, 0.045f, 0.41f};
    case Slot::Underbarrel: return {0.0f, -0.070f, 0.24f};
    case Slot::Magazine: return {0.0f, -0.105f, 0.04f};
    case Slot::Ammo: return {0.0f, -0.190f, 0.06f};
    case Slot::Stock: return {0.0f, -0.010f, -0.24f};
    case Slot::Grip: return {0.0f, -0.120f, -0.09f};
    case Slot::SideRail: return {-0.034f, 0.012f, 0.30f};
    case Slot::Trigger: return {0.0f, -0.050f, -0.02f};
    case Slot::ConversionKit: return {0.0f, 0.028f, 0.08f};
    case Slot::Cosmetic: return {0.0f, -0.005f, 0.17f};
    case Slot::Charm: return M4_CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
