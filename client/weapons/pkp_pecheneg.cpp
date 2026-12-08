#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 24. PKP Pecheneg (7.62x54mmR Heavy Belt-Fed GPMG / LMG)
//     Stage-1 compiling placeholder model — Stage-2 modeler refines geometry.
// ---------------------------------------------------------------------------

namespace pkp_parts {
constexpr float BORE_Y = 0.010f;
constexpr float SIGHT_LINE = 0.105f;
constexpr Vec3 OPTIC{0.0f, 0.066f, -0.010f};
constexpr Vec3 UNDERBARREL{0.0f, -0.026f, 0.250f};
constexpr Vec3 SIDE{-0.034f, 0.010f, 0.260f};
constexpr Vec3 STOCK{0.0f, -0.004f, -0.155f};
constexpr Vec3 GRIP{0.0f, -0.092f, -0.095f};
constexpr Vec3 AMMO_TAG{-0.032f, 0.012f, 0.040f};
constexpr Vec3 CHARM{-0.031f, 0.010f, -0.115f};
constexpr unsigned int PKP_STEEL = 0x353940;
constexpr unsigned int PKP_BOX_GREEN = 0x4E5B3C;
constexpr unsigned int PKP_POLY = 0x282B30;
} // namespace pkp_parts

void buildPkpPecheneg(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int bodyCol = pkp_parts::PKP_STEEL;
    unsigned int boxCol = pkp_parts::PKP_BOX_GREEN;
    unsigned int stockCol = pkp_parts::PKP_POLY;
    unsigned int gripCol = pkp_parts::PKP_POLY;

    if (t.model(Slot::Cosmetic) == "camo") {
        const unsigned int light = t.colorOf(Slot::Cosmetic, pkp_parts::PKP_STEEL);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        boxCol = b.tone(light, 0.86f);
        stockCol = dark;
        gripCol = b.tone(dark, 0.90f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool bullpup = conv == "pkp_bullpup";
    const bool heavy = conv == "pkp_heavy";

    // --- 1. Heavy stamped-steel PKP receiver & under-barrel gas tube ---
    const float recBack = -0.155f;
    const float recFront = 0.215f;
    const PartBox receiver =
        b.steel({0.0f, 0.006f, 0.5f * (recBack + recFront)}, {0.060f, 0.068f, recFront - recBack}, bodyCol);
    b.below(receiver, {0.044f, 0.024f, 0.240f}, bodyCol, {0.0f, 0.0f, -0.035f});
    const PartBox forend = b.inFrontOf(receiver, {0.048f, 0.044f, 0.155f}, b.tone(bodyCol, 0.86f),
                                       {0.0f, -0.012f, 0.0f});

    // Right-side PKP charging handle & left-side ejection port
    const float boltStroke = 0.065f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {-0.032f, 0.018f, 0.055f};
    const Vec3 chPos{0.038f, 0.012f, 0.090f - boltStroke};
    b.steel(chPos, {0.016f, 0.012f, 0.018f}, STEEL);

    // --- 2. Articulated hinged top feed-tray cover (+ optic rides on cover) ---
    const Vec3 coverPivot{0.0f, 0.042f, 0.145f};
    b.cylinderX(coverPivot, 0.011f, 0.056f, PIN, InstanceKind::WeaponBare);
    const Mat4 coverMat =
        pose.topCover > 1.0e-4f
            ? (translation(coverPivot) * rotationX(0.92f * pose.topCover) * translation(-coverPivot))
            : Mat4{};
    if (pose.topCover > 1.0e-4f) b.setBasis(coverMat);
    const PartBox topCover = b.steel({0.0f, 0.048f, 0.010f}, {0.052f, 0.022f, 0.296f}, b.tone(bodyCol, 0.92f));
    const PartBox topRail = b.above(topCover, {0.022f, 0.007f, 0.200f}, DARK, {0.0f, 0.0f, -0.015f});
    const std::string& optic = t.model(Slot::Optic);
    model.sightHeight = pkp_parts::SIGHT_LINE;
    if (optic.empty()) {
        b.steel({0.0f, topRail.top() + 0.016f, -0.085f}, {0.022f, 0.032f, 0.024f}, DARK);
    } else {
        WeaponBuilder ob{model};
        ob.base = (pose.topCover > 1.0e-4f ? coverMat : Mat4{}) * offsetBox(M4_OPTIC, pkp_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (pkp_parts::OPTIC.y - M4_OPTIC.y);
    }
    if (pose.topCover > 1.0e-4f) b.resetBasis();

    // --- 3. Pistol grip & trigger ---
    b.polymer({0.0f, -0.042f, -0.090f}, {0.026f, 0.032f, 0.054f}, DARK);
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        b.polymer({0.0f, -0.096f, -0.098f}, {0.032f, 0.104f, 0.044f}, gripCol, rotationX(0.32f));
    } else {
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, pkp_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.076f, -0.034f}, {0.014f, 0.006f, 0.074f}, DARK);
    b.steel({0.0f, -0.054f, 0.002f}, {0.014f, 0.044f, 0.008f}, DARK);
    b.steel({0.0f, -0.054f, -0.070f}, {0.014f, 0.044f, 0.008f}, DARK);
    b.steel({0.0f, -0.048f, -0.032f}, {0.006f, 0.028f, 0.008f}, trigCol ? trigCol : DARK, rotationX(-0.22f));

    // --- 4. 100-round bottom ammo box & brass belt ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.050f, 0.075f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.020f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const std::string& mag = t.model(Slot::Magazine);
    Vec3 boxSize{0.088f, 0.135f, 0.125f};
    if (mag == "mag_small_lmg" || bullpup) boxSize = {0.068f, 0.105f, 0.105f};
    else if (mag == "mag_extended") boxSize = {0.105f, 0.155f, 0.145f};
    else if (mag == "mag_belt_200") boxSize = {0.118f, 0.168f, 0.158f};
    const float boxCenterY = -0.026f - 0.5f * boxSize.y;
    const float magBottom = -0.026f - boxSize.y;
    b.steel({0.0f, boxCenterY, 0.075f}, boxSize, boxCol);
    // Brass ammunition belt climbing into right feedway
    if (pose.beltFeed < 0.85f) {
        for (int i = 0; i < 4; ++i) {
            const float by = -0.032f + 0.018f * static_cast<float>(i);
            b.bare({0.034f + 0.012f * pose.beltFeed, by, 0.082f}, {0.014f, 0.010f, 0.052f}, 0xD2A94C);
        }
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved) {
            b.polymer({0.0f, magBottom + 0.024f, 0.075f}, {boxSize.x + 0.004f, 0.014f, boxSize.z + 0.004f}, ammoCol);
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, pkp_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 5. Stock ---
    const PartBox rearCap = b.behind(receiver, {0.052f, 0.060f, 0.018f}, DARK, {0.0f, -0.004f, 0.0f});
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            // Classic PKP black polymer skeletonized buttstock
            b.polymer({0.0f, -0.016f, -0.268f}, {0.042f, 0.084f, 0.215f}, stockCol, rotationX(-0.10f));
            b.polymer({0.0f, -0.032f, -0.378f}, {0.044f, 0.128f, 0.020f}, RUBBER);
        } else if (stock == "no_stock") {
            b.cylinderZ({0.0f, -0.004f, rearCap.back() - 0.009f}, 0.026f, 0.018f, STEEL);
        } else {
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, pkp_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 6. Forced-air shrouded barrel, carry handle & muzzle ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = bullpup ? 0.250f : (heavy ? 0.415f : 0.365f);
    float barrelThick = heavy ? 0.036f : 0.030f;
    if (barrel == "barrel_short") barrelLen *= 0.68f;
    else if (barrel == "barrel_long") barrelLen *= 1.24f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.08f;
        barrelThick = 0.038f;
    } else if (barrel == "barrel_carbon") {
        barrelThick = 0.030f;
    }
    const float barrelStart = recFront - 0.010f;
    const float barrelEnd = barrelStart + barrelLen;
    // Signature PKP forced-air ribbed cooling shroud + inner barrel + top carry handle
    b.cylinderZ({0.0f, pkp_parts::BORE_Y, barrelStart + 0.42f * barrelLen}, barrelThick + 0.008f, 0.72f * barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : bodyCol);
    b.cylinderZ({0.0f, pkp_parts::BORE_Y, barrelStart + 0.50f * barrelLen}, barrelThick - 0.008f, barrelLen, DARK);
    b.steel({0.0f, 0.056f, barrelStart + 0.095f}, {0.018f, 0.014f, 0.140f}, DARK); // fixed top carry rail
    b.steel({0.0f, 0.034f, barrelStart + 0.035f}, {0.016f, 0.044f, 0.016f}, DARK);
    b.steel({0.0f, 0.034f, barrelStart + 0.155f}, {0.016f, 0.044f, 0.016f}, DARK);

    if (optic.empty()) {
        b.steel({0.0f, 0.058f, barrelEnd - 0.025f}, {0.014f, 0.096f, 0.018f}, DARK);
        b.part({0.0f, pkp_parts::SIGHT_LINE, barrelEnd - 0.025f}, {0.003f, 0.003f, 0.004f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    }

    const std::string& muzzle = t.model(Slot::Muzzle);
    float muzzleFront = barrelEnd;
    if (muzzle.empty()) {
        b.cylinderZ({0.0f, pkp_parts::BORE_Y, barrelEnd + 0.032f}, 0.026f, 0.068f, DARK);
        muzzleFront = barrelEnd + 0.066f;
    } else {
        muzzleFront = drawMuzzle(b, muzzle, barrelEnd);
    }
    model.muzzle = {0.0f, pkp_parts::BORE_Y, muzzleFront};

    // --- 7. Underbarrel, side rail & charm ---
    (void)forend;
    Vec3 leftHand = pkp_parts::UNDERBARREL + Vec3{0.0f, -0.004f, 0.0f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, pkp_parts::UNDERBARREL);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, bodyCol));
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, pkp_parts::SIDE);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, pkp_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.020f, std::max(magBottom + 0.045f, -0.175f), 0.075f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chPos, pose.handCharging);
        }
        drawLongGunHands(b, {0.004f, -0.092f, -0.095f}, hand);
    }
}

Vec3 slotAnchorPkpPecheneg(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.122f, -0.010f};
    case Slot::Muzzle: return {0.0f, 0.010f, 0.65f};
    case Slot::Barrel: return {0.0f, 0.046f, 0.44f};
    case Slot::Underbarrel: return {0.0f, -0.074f, 0.250f};
    case Slot::Magazine: return {0.0f, -0.115f, 0.075f};
    case Slot::Ammo: return {0.0f, -0.180f, 0.075f};
    case Slot::Stock: return {0.0f, -0.010f, -0.27f};
    case Slot::Grip: return {0.0f, -0.124f, -0.095f};
    case Slot::SideRail: return {-0.044f, 0.010f, 0.260f};
    case Slot::Trigger: return {0.0f, -0.054f, -0.032f};
    case Slot::ConversionKit: return {0.0f, 0.032f, 0.24f};
    case Slot::Cosmetic: return {0.0f, 0.014f, 0.15f};
    case Slot::Charm: return pkp_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
