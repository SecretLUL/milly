#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 22. FN FAL (7.62x51mm NATO Classic Battle Rifle / DMR)
//     Stage-1 compiling placeholder model — Stage-2 modeler refines geometry.
// ---------------------------------------------------------------------------

namespace fal_parts {
constexpr float BORE_Y = 0.010f;
constexpr float SIGHT_LINE = 0.090f;
constexpr Vec3 OPTIC{0.0f, 0.052f, 0.010f};
constexpr Vec3 UNDERBARREL{0.0f, -0.011f, 0.265f};
constexpr Vec3 SIDE{-0.026f, 0.012f, 0.300f};
constexpr Vec3 STOCK{0.0f, -0.004f, -0.135f};
constexpr Vec3 GRIP{0.0f, -0.088f, -0.078f};
constexpr Vec3 AMMO_TAG{-0.022f, 0.014f, 0.055f};
constexpr Vec3 CHARM{-0.021f, 0.012f, -0.100f};
constexpr unsigned int FAL_STEEL = 0x3E434A;
constexpr unsigned int FAL_POLY = 0x2F3534;
} // namespace fal_parts

void buildFnFal(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int bodyCol = fal_parts::FAL_STEEL;
    unsigned int handguardCol = fal_parts::FAL_POLY;
    unsigned int stockCol = fal_parts::FAL_POLY;
    unsigned int gripCol = fal_parts::FAL_POLY;

    if (t.model(Slot::Cosmetic) == "camo") {
        const unsigned int light = t.colorOf(Slot::Cosmetic, fal_parts::FAL_STEEL);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        handguardCol = dark;
        stockCol = b.tone(light, 0.88f);
        gripCol = b.tone(dark, 0.90f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool para = conv == "fal_para";
    const bool slr = conv == "fal_slr";

    // --- 1. Receiver & long tapered FAL handguard ---
    const PartBox receiver = b.steel({0.0f, 0.008f, 0.010f}, {0.040f, 0.048f, 0.280f}, bodyCol);
    const PartBox topCover = b.above(receiver, {0.034f, 0.016f, 0.256f}, b.tone(bodyCol, 0.90f));
    const PartBox topRail = b.above(topCover, {0.020f, 0.006f, 0.220f}, DARK);
    b.below(receiver, {0.038f, 0.026f, 0.255f}, bodyCol, {0.0f, 0.0f, -0.005f});
    const float hgLen = para ? 0.195f : 0.245f;
    const PartBox handguard = b.inFrontOf(receiver, {0.042f, 0.046f, hgLen}, handguardCol, {0.0f, 0.002f, 0.0f});

    // Left-side FAL non-reciprocating charging handle + right-side ejection port
    const float boltStroke = 0.060f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {0.022f, 0.022f, 0.050f};
    b.bare({0.020f, 0.022f, 0.056f - boltStroke}, {0.005f, 0.014f, 0.044f}, BOLT_METAL);
    const Vec3 chPos{-0.026f, 0.018f, 0.115f - boltStroke};
    b.steel(chPos, {0.014f, 0.011f, 0.016f}, DARK);

    // Classic FAL folding carry handle wire + grip ahead of receiver
    b.steel({0.0f, 0.042f, 0.145f}, {0.010f, 0.040f, 0.010f}, DARK);
    b.polymer({0.0f, 0.058f, 0.185f}, {0.016f, 0.016f, 0.072f}, handguardCol);

    // --- 2. Grip & trigger guard ---
    b.polymer({0.0f, -0.040f, -0.074f}, {0.026f, 0.032f, 0.052f}, bodyCol);
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        b.polymer({0.0f, -0.092f, -0.080f}, {0.030f, 0.100f, 0.042f}, gripCol, rotationX(0.36f));
    } else {
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, fal_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.072f, -0.018f}, {0.012f, 0.006f, 0.072f}, DARK);
    b.steel({0.0f, -0.052f, 0.018f}, {0.012f, 0.038f, 0.008f}, DARK);
    b.steel({0.0f, -0.052f, -0.054f}, {0.012f, 0.038f, 0.008f}, DARK);
    b.steel({0.0f, -0.046f, -0.016f}, {0.005f, 0.026f, 0.007f}, trigCol ? trigCol : DARK, rotationX(-0.22f));

    // --- 3. 7.62x51mm box magazine & ammo ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.042f, 0.072f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.024f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const std::string& mag = t.model(Slot::Magazine);
    float magH = 0.138f;
    if (mag == "mag_extended") magH = 0.192f;
    else if (mag == "mag_compact") magH = 0.090f;
    float magBottom = -0.012f - magH;
    if (mag == "drum") {
        b.steel({0.0f, -0.058f, 0.072f}, {0.030f, 0.104f, 0.072f}, DARK);
        b.cylinderZ({-0.042f, -0.114f, 0.072f}, 0.082f, 0.062f, DARK);
        b.cylinderZ({0.042f, -0.114f, 0.072f}, 0.082f, 0.062f, DARK);
        magBottom = -0.156f;
    } else {
        b.steel({0.0f, -0.012f - 0.5f * magH, 0.072f}, {0.028f, magH, 0.078f}, DARK);
        if (mag == "dual_mag") {
            b.steel({0.034f, -0.026f - 0.5f * magH, 0.072f}, {0.026f, magH, 0.076f}, DARK);
            b.polymer({0.017f, -0.066f, 0.072f}, {0.042f, 0.022f, 0.032f}, STEEL);
        } else if (mag == "mag_fast") {
            b.polymer({0.0f, magBottom - 0.008f, 0.072f}, {0.032f, 0.018f, 0.082f}, RUBBER);
            b.polymer({0.0f, magBottom - 0.024f, 0.072f}, {0.022f, 0.016f, 0.022f}, 0xC8A23C);
            magBottom -= 0.032f;
        }
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved && mag != "drum") {
            b.polymer({0.0f, magBottom + 0.020f, 0.072f}, {0.031f, 0.012f, 0.081f}, ammoCol);
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, fal_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 4. Stock ---
    const PartBox rearHinge = b.behind(receiver, {0.038f, 0.048f, 0.016f}, DARK, {0.0f, -0.006f, 0.0f});
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            if (para) {
                // Tubular folding FAL Para skeleton stock
                b.cylinderZ({0.0f, 0.006f, -0.250f}, 0.012f, 0.215f, STEEL);
                b.steel({0.0f, -0.046f, -0.250f}, {0.012f, 0.012f, 0.215f}, STEEL, rotationX(-0.18f));
                b.polymer({0.0f, -0.034f, -0.358f}, {0.034f, 0.118f, 0.022f}, RUBBER);
            } else {
                // Classic sloped FAL rifle buttstock
                b.polymer({0.0f, -0.024f, -0.248f}, {0.036f, 0.072f, 0.220f}, stockCol, rotationX(-0.16f));
                b.polymer({0.0f, -0.046f, -0.360f}, {0.038f, 0.122f, 0.020f}, RUBBER);
            }
        } else if (stock == "no_stock") {
            b.cylinderZ({0.0f, -0.004f, rearHinge.back() - 0.008f}, 0.022f, 0.016f, STEEL);
        } else {
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, fal_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 5. Gas block, barrel & long FAL combo flash hider ---
    const PartBox gasBlock = b.inFrontOf(handguard, {0.026f, 0.036f, 0.038f}, DARK, {0.0f, 0.008f, 0.0f});
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = para ? 0.130f : (slr ? 0.235f : 0.195f);
    float barrelThick = slr ? 0.023f : 0.019f;
    if (barrel == "barrel_short") barrelLen *= 0.65f;
    else if (barrel == "barrel_long") barrelLen *= 1.30f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.10f;
        barrelThick = 0.027f;
    } else if (barrel == "barrel_carbon") {
        barrelThick = 0.022f;
    }
    const float barrelStart = gasBlock.front() - 0.008f;
    const float barrelEnd = barrelStart + barrelLen;
    b.cylinderZ({0.0f, fal_parts::BORE_Y, barrelStart + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : DARK);

    const std::string& muzzle = t.model(Slot::Muzzle);
    float muzzleFront = barrelEnd;
    if (muzzle.empty()) {
        b.cylinderZ({0.0f, fal_parts::BORE_Y, barrelEnd + 0.042f}, 0.022f, 0.088f, DARK);
        muzzleFront = barrelEnd + 0.086f;
    } else {
        muzzleFront = drawMuzzle(b, muzzle, barrelEnd);
    }
    model.muzzle = {0.0f, fal_parts::BORE_Y, muzzleFront};

    // --- 6. Iron sights / Optic ---
    const std::string& optic = t.model(Slot::Optic);
    model.sightHeight = fal_parts::SIGHT_LINE;
    if (optic.empty()) {
        b.steel({0.0f, topRail.top() + 0.014f, -0.095f}, {0.020f, 0.028f, 0.022f}, DARK);
        b.steel({0.0f, gasBlock.top() + 0.026f, gasBlock.center().z}, {0.016f, 0.056f, 0.020f}, DARK);
        b.part({0.0f, fal_parts::SIGHT_LINE, gasBlock.center().z}, {0.003f, 0.003f, 0.004f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    } else {
        WeaponBuilder ob{model};
        ob.base = offsetBox(M4_OPTIC, fal_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (fal_parts::OPTIC.y - M4_OPTIC.y);
    }

    // --- 7. Underbarrel, side rail & charm ---
    Vec3 leftHand = fal_parts::UNDERBARREL + Vec3{0.0f, -0.004f, 0.0f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, fal_parts::UNDERBARREL);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, handguardCol));
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, fal_parts::SIDE);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, fal_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.014f, std::max(magBottom + 0.036f, -0.155f), 0.072f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chPos, pose.handCharging);
        }
        drawLongGunHands(b, {0.004f, -0.088f, -0.078f}, hand);
    }
}

Vec3 slotAnchorFnFal(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.108f, 0.010f};
    case Slot::Muzzle: return {0.0f, 0.010f, 0.62f};
    case Slot::Barrel: return {0.0f, 0.042f, 0.48f};
    case Slot::Underbarrel: return {0.0f, -0.068f, 0.265f};
    case Slot::Magazine: return {0.0f, -0.105f, 0.072f};
    case Slot::Ammo: return {0.0f, -0.165f, 0.074f};
    case Slot::Stock: return {0.0f, -0.010f, -0.25f};
    case Slot::Grip: return {0.0f, -0.120f, -0.078f};
    case Slot::SideRail: return {-0.035f, 0.012f, 0.300f};
    case Slot::Trigger: return {0.0f, -0.052f, -0.016f};
    case Slot::ConversionKit: return {0.0f, 0.028f, 0.22f};
    case Slot::Cosmetic: return {0.0f, 0.012f, 0.15f};
    case Slot::Charm: return fal_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
