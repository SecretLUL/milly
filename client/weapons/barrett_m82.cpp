#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 23. Barrett M82A1 (.50 BMG Semi-Auto Anti-Materiel Sniper Rifle)
//     Stage-1 compiling placeholder model — Stage-2 modeler refines geometry.
// ---------------------------------------------------------------------------

namespace m82_parts {
constexpr float BORE_Y = 0.010f;
constexpr Vec3 OPTIC{0.0f, 0.046f, 0.050f};
constexpr Vec3 UNDERBARREL{0.0f, -0.012f, 0.310f};
constexpr Vec3 SIDE{-0.032f, 0.012f, 0.360f};
constexpr Vec3 STOCK{0.0f, 0.002f, -0.255f};
constexpr Vec3 GRIP{0.0f, -0.090f, -0.065f};
constexpr Vec3 AMMO_TAG{-0.028f, 0.014f, 0.095f};
constexpr Vec3 CHARM{-0.027f, 0.010f, -0.110f};
constexpr unsigned int M82_STEEL = 0x3A3F47;
constexpr unsigned int M82_DARK = 0x262A30;
} // namespace m82_parts

void buildBarrettM82(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int bodyCol = m82_parts::M82_STEEL;
    unsigned int lowerCol = m82_parts::M82_DARK;
    unsigned int stockCol = m82_parts::M82_STEEL;
    unsigned int gripCol = POLYMER;

    if (t.model(Slot::Cosmetic) == "camo") {
        const unsigned int light = t.colorOf(Slot::Cosmetic, m82_parts::M82_STEEL);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        lowerCol = dark;
        stockCol = b.tone(light, 0.88f);
        gripCol = b.tone(dark, 0.90f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool cq = conv == "m82_cq";
    const bool ap = conv == "m82_ap";

    // --- 1. Massive stamped-steel monolithic upper & lower receiver ---
    const float upperFront = cq ? 0.390f : 0.440f;
    const float upperBack = -0.260f;
    const float upperLen = upperFront - upperBack;
    const PartBox upper =
        b.steel({0.0f, 0.012f, 0.5f * (upperBack + upperFront)}, {0.054f, 0.058f, upperLen}, bodyCol);
    const PartBox topRail = b.above(upper, {0.024f, 0.008f, 0.440f}, DARK, {0.0f, 0.0f, 0.020f});
    b.below(upper, {0.048f, 0.036f, 0.290f}, lowerCol, {0.0f, 0.0f, -0.010f});
    (void)topRail;

    // Right-side ejection port & heavy reciprocating charging handle
    const float boltStroke = 0.075f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {0.030f, 0.016f, 0.115f};
    b.bare({0.026f, 0.016f, 0.118f - boltStroke}, {0.005f, 0.016f, 0.068f}, BOLT_METAL);
    const Vec3 chPos{0.037f, 0.018f, 0.135f - boltStroke};
    b.steel(chPos, {0.018f, 0.012f, 0.016f}, STEEL);

    // --- 2. Pistol grip & trigger ---
    b.polymer({0.0f, -0.042f, -0.062f}, {0.026f, 0.032f, 0.058f}, lowerCol);
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        b.polymer({0.0f, -0.096f, -0.068f}, {0.032f, 0.104f, 0.044f}, gripCol, rotationX(0.32f));
    } else {
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, m82_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.076f, -0.004f}, {0.014f, 0.007f, 0.078f}, DARK);
    b.steel({0.0f, -0.054f, 0.034f}, {0.014f, 0.044f, 0.008f}, DARK);
    b.steel({0.0f, -0.054f, -0.042f}, {0.014f, 0.044f, 0.008f}, DARK);
    b.steel({0.0f, -0.048f, -0.002f}, {0.006f, 0.028f, 0.008f}, trigCol ? trigCol : DARK, rotationX(-0.22f));

    // --- 3. Massive 10-round .50 BMG box magazine & ammo ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.048f, 0.110f};
    const Vec3 magOffset{0.0f, -0.24f * drop, 0.028f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const std::string& mag = t.model(Slot::Magazine);
    float magH = 0.145f;
    if (mag == "mag_extended") magH = 0.205f;
    else if (mag == "mag_compact") magH = 0.095f;
    float magBottom = -0.030f - magH;
    b.steel({0.0f, -0.030f - 0.5f * magH, 0.110f}, {0.036f, magH, 0.132f}, DARK);
    if (mag == "mag_fast") {
        b.polymer({0.0f, magBottom - 0.009f, 0.110f}, {0.040f, 0.018f, 0.136f}, RUBBER);
        b.polymer({0.0f, magBottom - 0.026f, 0.110f}, {0.026f, 0.018f, 0.028f}, 0xC8A23C);
        magBottom -= 0.035f;
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved) {
            b.polymer({0.0f, magBottom + 0.024f, 0.110f}, {0.039f, 0.014f, 0.135f}, ammoCol);
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, m82_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 4. Rear monopod / stock assembly ---
    const PartBox rearBlock = b.behind(upper, {0.050f, 0.054f, 0.022f}, DARK, {0.0f, -0.004f, 0.0f});
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            // Iconic Barrett M82 rear receiver extension + open rear monopod grip + thick recoil pad
            b.steel({0.0f, -0.008f, -0.325f}, {0.048f, 0.060f, 0.130f}, stockCol);
            b.steel({0.0f, -0.072f, -0.320f}, {0.032f, 0.074f, 0.018f}, DARK);
            b.steel({0.0f, -0.098f, -0.352f}, {0.032f, 0.018f, 0.076f}, DARK);
            b.polymer({0.0f, -0.046f, -0.394f}, {0.050f, 0.136f, 0.024f}, RUBBER);
        } else if (stock == "no_stock") {
            b.polymer({0.0f, 0.002f, rearBlock.back() - 0.010f}, {0.048f, 0.062f, 0.020f}, RUBBER);
        } else {
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, m82_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 5. Fluted .50 BMG barrel & iconic dual-chamber arrowhead muzzle brake ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = cq ? 0.250f : (ap ? 0.440f : 0.375f);
    float barrelThick = ap ? 0.034f : 0.028f;
    if (barrel == "barrel_short") barrelLen *= 0.68f;
    else if (barrel == "barrel_long") barrelLen *= 1.25f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.10f;
        barrelThick = 0.036f;
    } else if (barrel == "barrel_carbon") {
        barrelThick = 0.030f;
    }
    const float barrelStart = upperFront - 0.015f;
    const float barrelEnd = barrelStart + barrelLen;
    b.cylinderZ({0.0f, m82_parts::BORE_Y, barrelStart + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : DARK);

    const std::string& muzzle = t.model(Slot::Muzzle);
    float muzzleFront = barrelEnd;
    if (muzzle.empty()) {
        // Iconic wide twin-baffle Barrett .50 BMG muzzle brake
        b.steel({0.0f, m82_parts::BORE_Y, barrelEnd + 0.042f}, {0.064f, 0.046f, 0.092f}, DARK);
        b.part({0.0f, m82_parts::BORE_Y, barrelEnd + 0.025f}, {0.066f, 0.024f, 0.022f}, BLACK, Mat4{},
               InstanceKind::Normal);
        b.part({0.0f, m82_parts::BORE_Y, barrelEnd + 0.058f}, {0.066f, 0.024f, 0.022f}, BLACK, Mat4{},
               InstanceKind::Normal);
        muzzleFront = barrelEnd + 0.088f;
    } else {
        muzzleFront = drawMuzzle(b, muzzle, barrelEnd);
    }
    model.muzzle = {0.0f, m82_parts::BORE_Y, muzzleFront};

    // --- 6. Built-in 8x sniper scope (replaced when another optic is equipped) ---
    const std::string& optic = t.model(Slot::Optic);
    const std::string effectiveOptic = optic.empty() ? "scope_long" : optic;
    {
        WeaponBuilder ob{model};
        ob.base = offsetBox(M4_OPTIC, m82_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, effectiveOptic);
        model.sightHeight = opticY + (m82_parts::OPTIC.y - M4_OPTIC.y);
    }

    // --- 7. Underbarrel (bipod / handstop / stubby), side rail & charm ---
    Vec3 leftHand = m82_parts::UNDERBARREL + Vec3{0.0f, -0.004f, 0.0f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, m82_parts::UNDERBARREL);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, lowerCol));
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, m82_parts::SIDE);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, m82_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.016f, std::max(magBottom + 0.040f, -0.170f), 0.110f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chPos, pose.handCharging);
        }
        drawLongGunHands(b, {0.004f, -0.090f, -0.065f}, hand);
    }
}

Vec3 slotAnchorBarrettM82(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.120f, 0.050f};
    case Slot::Muzzle: return {0.0f, 0.010f, 0.88f};
    case Slot::Barrel: return {0.0f, 0.048f, 0.62f};
    case Slot::Underbarrel: return {0.0f, -0.072f, 0.340f};
    case Slot::Magazine: return {0.0f, -0.125f, 0.110f};
    case Slot::Ammo: return {0.0f, -0.185f, 0.110f};
    case Slot::Stock: return {0.0f, -0.012f, -0.33f};
    case Slot::Grip: return {0.0f, -0.122f, -0.065f};
    case Slot::SideRail: return {-0.042f, 0.012f, 0.360f};
    case Slot::Trigger: return {0.0f, -0.054f, -0.002f};
    case Slot::ConversionKit: return {0.0f, 0.032f, 0.28f};
    case Slot::Cosmetic: return {0.0f, 0.014f, 0.16f};
    case Slot::Charm: return m82_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
