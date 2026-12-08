#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 21. Mk 14 EBR (7.62x51mm NATO Modern Chassis DMR)
//     Stage-1 compiling placeholder model — Stage-2 modeler refines geometry.
// ---------------------------------------------------------------------------

namespace mk14_parts {
constexpr float BORE_Y = 0.010f;
constexpr float SIGHT_LINE = 0.095f;
constexpr Vec3 OPTIC{0.0f, 0.056f, 0.030f};
constexpr Vec3 UNDERBARREL{0.0f, -0.014f, 0.250f};
constexpr Vec3 SIDE{-0.027f, 0.012f, 0.285f};
constexpr Vec3 STOCK{0.0f, 0.002f, -0.140f};
constexpr Vec3 GRIP{0.0f, -0.088f, -0.082f};
constexpr Vec3 AMMO_TAG{-0.023f, 0.014f, 0.055f};
constexpr Vec3 CHARM{-0.022f, 0.012f, -0.105f};
constexpr unsigned int CHASSIS_GREY = 0x565D66;
constexpr unsigned int STEEL_DARK = 0x353940;
} // namespace mk14_parts

void buildMk14Ebr(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int bodyCol = mk14_parts::CHASSIS_GREY;
    unsigned int accCol = mk14_parts::STEEL_DARK;
    unsigned int stockCol = POLYMER;
    unsigned int gripCol = POLYMER;

    if (t.model(Slot::Cosmetic) == "camo") {
        const unsigned int light = t.colorOf(Slot::Cosmetic, mk14_parts::CHASSIS_GREY);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        accCol = dark;
        stockCol = b.tone(light, 0.88f);
        gripCol = b.tone(dark, 0.90f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool cqb = conv == "mk14_cqb";
    const bool emr = conv == "mk14_emr";

    // --- 1. SAGE aluminum EBR chassis & upper receiver ---
    const float chassisFront = cqb ? 0.300f : (emr ? 0.395f : 0.355f);
    const float chassisBack = -0.138f;
    const float chassisLen = chassisFront - chassisBack;
    const float chassisCenterZ = 0.5f * (chassisBack + chassisFront);
    const PartBox chassis = b.steel({0.0f, 0.008f, chassisCenterZ}, {0.044f, 0.048f, chassisLen}, bodyCol);
    const PartBox upper = b.above(chassis, {0.036f, 0.020f, chassisLen - 0.020f}, accCol);
    const PartBox topRail = b.above(upper, {0.022f, 0.007f, chassisLen - 0.026f}, DARK);
    b.below(chassis, {0.036f, 0.024f, 0.240f}, accCol, {0.0f, 0.0f, -0.075f});

    // Moving bolt & right-side ejection port
    const float boltStroke = 0.058f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {0.024f, 0.026f, 0.042f};
    b.bare({0.021f, 0.026f, 0.048f - boltStroke}, {0.006f, 0.014f, 0.042f}, BOLT_METAL);
    const Vec3 chPos{0.029f, 0.024f, 0.070f - boltStroke};
    b.steel(chPos, {0.012f, 0.009f, 0.014f}, STEEL);

    // --- 2. Grip & trigger guard ---
    b.polymer({0.0f, -0.040f, -0.078f}, {0.026f, 0.030f, 0.054f}, accCol);
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        b.polymer({0.0f, -0.094f, -0.084f}, {0.030f, 0.102f, 0.042f}, gripCol, rotationX(0.35f));
    } else {
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, mk14_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.074f, -0.020f}, {0.012f, 0.006f, 0.072f}, DARK);
    b.steel({0.0f, -0.054f, 0.016f}, {0.012f, 0.038f, 0.008f}, DARK);
    b.steel({0.0f, -0.054f, -0.056f}, {0.012f, 0.038f, 0.008f}, DARK);
    b.steel({0.0f, -0.048f, -0.018f}, {0.005f, 0.026f, 0.007f}, trigCol ? trigCol : DARK, rotationX(-0.22f));

    // --- 3. 7.62x51mm straight box magazine & ammo ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.045f, 0.068f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.024f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const std::string& mag = t.model(Slot::Magazine);
    float magH = 0.132f;
    if (mag == "mag_extended") magH = 0.185f;
    else if (mag == "mag_compact") magH = 0.088f;
    float magBottom = -0.020f - magH;
    if (mag == "drum") {
        b.steel({0.0f, -0.068f, 0.068f}, {0.030f, 0.095f, 0.072f}, DARK);
        b.cylinderZ({-0.042f, -0.118f, 0.068f}, 0.082f, 0.062f, DARK);
        b.cylinderZ({0.042f, -0.118f, 0.068f}, 0.082f, 0.062f, DARK);
        magBottom = -0.160f;
    } else {
        b.steel({0.0f, -0.020f - 0.5f * magH, 0.068f}, {0.028f, magH, 0.078f}, DARK);
        if (mag == "dual_mag") {
            b.steel({0.034f, -0.028f - 0.5f * magH, 0.068f}, {0.026f, magH, 0.076f}, DARK);
            b.polymer({0.017f, -0.068f, 0.068f}, {0.042f, 0.022f, 0.032f}, STEEL);
        } else if (mag == "mag_fast") {
            b.polymer({0.0f, magBottom - 0.008f, 0.068f}, {0.032f, 0.018f, 0.082f}, RUBBER);
            b.polymer({0.0f, magBottom - 0.024f, 0.068f}, {0.022f, 0.016f, 0.022f}, 0xC8A23C);
            magBottom -= 0.032f;
        }
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved && mag != "drum") {
            b.polymer({0.0f, magBottom + 0.020f, 0.068f}, {0.031f, 0.012f, 0.081f}, ammoCol);
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, mk14_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 4. Stock ---
    const PartBox rearCap = b.behind(chassis, {0.040f, 0.056f, 0.016f}, DARK, {0.0f, -0.006f, 0.0f});
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            // Dual guide rods + telescoping EBR buttstock with cheek rest
            b.cylinderZ({-0.016f, 0.004f, -0.238f}, 0.009f, 0.185f, STEEL);
            b.cylinderZ({0.016f, 0.004f, -0.238f}, 0.009f, 0.185f, STEEL);
            b.polymer({0.0f, 0.018f, -0.228f}, {0.038f, 0.026f, 0.115f}, stockCol);
            b.polymer({0.0f, -0.026f, -0.338f}, {0.038f, 0.128f, 0.034f}, stockCol);
            b.polymer({0.0f, -0.026f, -0.359f}, {0.036f, 0.124f, 0.014f}, RUBBER);
        } else if (stock == "no_stock") {
            b.cylinderZ({0.0f, 0.002f, rearCap.back() - 0.008f}, 0.022f, 0.016f, STEEL);
        } else {
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, mk14_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 5. Barrel & muzzle ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = cqb ? 0.120f : (emr ? 0.245f : 0.185f);
    float barrelThick = emr ? 0.024f : 0.020f;
    if (barrel == "barrel_short") barrelLen *= 0.65f;
    else if (barrel == "barrel_long") barrelLen *= 1.32f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.12f;
        barrelThick = 0.028f;
    } else if (barrel == "barrel_carbon") {
        barrelThick = 0.023f;
    }
    const float barrelStart = chassisFront - 0.010f;
    const float barrelEnd = barrelStart + barrelLen;
    b.cylinderZ({0.0f, mk14_parts::BORE_Y, barrelStart + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : DARK);
    b.cylinderZ({0.0f, mk14_parts::BORE_Y - 0.016f, barrelStart + 0.35f * barrelLen}, 0.014f, 0.65f * barrelLen,
                STEEL); // under-barrel op-rod / gas cylinder

    const std::string& muzzle = t.model(Slot::Muzzle);
    float muzzleFront = barrelEnd;
    if (muzzle.empty()) {
        b.cylinderZ({0.0f, mk14_parts::BORE_Y, barrelEnd + 0.026f}, 0.024f, 0.058f, DARK);
        muzzleFront = barrelEnd + 0.055f;
    } else {
        muzzleFront = drawMuzzle(b, muzzle, barrelEnd);
    }
    model.muzzle = {0.0f, mk14_parts::BORE_Y, muzzleFront};

    // --- 6. Iron sights / Optic ---
    const std::string& optic = t.model(Slot::Optic);
    model.sightHeight = mk14_parts::SIGHT_LINE;
    if (optic.empty()) {
        b.steel({0.0f, topRail.top() + 0.014f, -0.095f}, {0.022f, 0.028f, 0.022f}, DARK);
        b.steel({0.0f, 0.052f, barrelEnd - 0.016f}, {0.012f, 0.088f, 0.016f}, DARK);
        b.part({0.0f, mk14_parts::SIGHT_LINE, barrelEnd - 0.016f}, {0.003f, 0.003f, 0.004f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    } else {
        WeaponBuilder ob{model};
        ob.base = offsetBox(M4_OPTIC, mk14_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (mk14_parts::OPTIC.y - M4_OPTIC.y);
    }

    // --- 7. Underbarrel, side rail & charm ---
    Vec3 leftHand = mk14_parts::UNDERBARREL + Vec3{0.0f, -0.004f, 0.0f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, mk14_parts::UNDERBARREL);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, accCol));
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, mk14_parts::SIDE);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, mk14_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.014f, std::max(magBottom + 0.036f, -0.155f), 0.068f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chPos, pose.handCharging);
        }
        drawLongGunHands(b, {0.004f, -0.088f, -0.082f}, hand);
    }
}

Vec3 slotAnchorMk14Ebr(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.112f, 0.030f};
    case Slot::Muzzle: return {0.0f, 0.010f, 0.56f};
    case Slot::Barrel: return {0.0f, 0.042f, 0.44f};
    case Slot::Underbarrel: return {0.0f, -0.068f, 0.250f};
    case Slot::Magazine: return {0.0f, -0.105f, 0.068f};
    case Slot::Ammo: return {0.0f, -0.165f, 0.072f};
    case Slot::Stock: return {0.0f, -0.005f, -0.25f};
    case Slot::Grip: return {0.0f, -0.120f, -0.082f};
    case Slot::SideRail: return {-0.036f, 0.012f, 0.285f};
    case Slot::Trigger: return {0.0f, -0.054f, -0.018f};
    case Slot::ConversionKit: return {0.0f, 0.028f, 0.22f};
    case Slot::Cosmetic: return {0.0f, 0.012f, 0.15f};
    case Slot::Charm: return mk14_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
