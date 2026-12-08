#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 25. H&K MG4 (5.56mm NATO Agile Belt-Fed Squad Automatic Weapon)
//     Stage-1 compiling placeholder model — Stage-2 modeler refines geometry.
// ---------------------------------------------------------------------------

namespace mg4_parts {
constexpr float BORE_Y = 0.010f;
constexpr float SIGHT_LINE = 0.102f;
constexpr Vec3 OPTIC{0.0f, 0.064f, 0.000f};
constexpr Vec3 UNDERBARREL{0.0f, -0.017f, 0.260f};
constexpr Vec3 SIDE{-0.032f, 0.012f, 0.275f};
constexpr Vec3 STOCK{0.0f, 0.000f, -0.145f};
constexpr Vec3 GRIP{0.0f, -0.090f, -0.088f};
constexpr Vec3 AMMO_TAG{-0.030f, 0.014f, 0.045f};
constexpr Vec3 CHARM{-0.029f, 0.012f, -0.108f};
constexpr unsigned int MG4_BLACK = 0x2C3037;
constexpr unsigned int MG4_GREY = 0x454B54;
constexpr unsigned int MG4_POUCH = 0x4A5344;
} // namespace mg4_parts

void buildMg4(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int bodyCol = mg4_parts::MG4_GREY;
    unsigned int polyCol = mg4_parts::MG4_BLACK;
    unsigned int pouchCol = mg4_parts::MG4_POUCH;
    unsigned int stockCol = mg4_parts::MG4_BLACK;
    unsigned int gripCol = mg4_parts::MG4_BLACK;

    if (t.model(Slot::Cosmetic) == "camo") {
        const unsigned int light = t.colorOf(Slot::Cosmetic, mg4_parts::MG4_GREY);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        polyCol = dark;
        pouchCol = b.tone(light, 0.86f);
        stockCol = b.tone(light, 0.88f);
        gripCol = b.tone(dark, 0.90f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool ke = conv == "mg4_ke";
    const bool mg5 = conv == "mg4_mg5";

    // --- 1. Modern H&K boxy receiver & polymer handguard ---
    const float recBack = -0.145f;
    const float recFront = 0.195f;
    const PartBox receiver =
        b.steel({0.0f, 0.008f, 0.5f * (recBack + recFront)}, {0.056f, 0.064f, recFront - recBack}, bodyCol);
    b.below(receiver, {0.046f, 0.024f, 0.220f}, polyCol, {0.0f, 0.0f, -0.030f});
    const float hgLen = ke ? 0.155f : (mg5 ? 0.215f : 0.185f);
    const PartBox handguard = b.inFrontOf(receiver, {0.052f, 0.054f, hgLen}, polyCol, {0.0f, -0.002f, 0.0f});

    // Right-side folding charging handle & bottom-right ejection port
    const float boltStroke = 0.058f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {0.030f, 0.012f, 0.050f};
    const Vec3 chPos{0.036f, 0.016f, 0.088f - boltStroke};
    b.steel(chPos, {0.016f, 0.011f, 0.016f}, STEEL);

    // --- 2. Articulated hinged top feed-tray cover (+ optic rides on cover) ---
    const Vec3 coverPivot{0.0f, 0.042f, 0.145f};
    b.cylinderX(coverPivot, 0.011f, 0.052f, PIN, InstanceKind::WeaponBare);
    const Mat4 coverMat =
        pose.topCover > 1.0e-4f
            ? (translation(coverPivot) * rotationX(0.92f * pose.topCover) * translation(-coverPivot))
            : Mat4{};
    if (pose.topCover > 1.0e-4f) b.setBasis(coverMat);
    const PartBox topCover = b.steel({0.0f, 0.048f, 0.015f}, {0.048f, 0.020f, 0.286f}, b.tone(bodyCol, 0.92f));
    const PartBox topRail = b.above(topCover, {0.022f, 0.007f, 0.210f}, DARK, {0.0f, 0.0f, -0.010f});
    const std::string& optic = t.model(Slot::Optic);
    model.sightHeight = mg4_parts::SIGHT_LINE;
    if (optic.empty()) {
        b.steel({0.0f, topRail.top() + 0.016f, -0.080f}, {0.022f, 0.030f, 0.022f}, DARK);
    } else {
        WeaponBuilder ob{model};
        ob.base = (pose.topCover > 1.0e-4f ? coverMat : Mat4{}) * offsetBox(M4_OPTIC, mg4_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (mg4_parts::OPTIC.y - M4_OPTIC.y);
    }
    if (pose.topCover > 1.0e-4f) b.resetBasis();

    // --- 3. Pistol grip & trigger ---
    b.polymer({0.0f, -0.040f, -0.084f}, {0.026f, 0.030f, 0.052f}, polyCol);
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        b.polymer({0.0f, -0.094f, -0.090f}, {0.032f, 0.102f, 0.044f}, gripCol, rotationX(0.32f));
    } else {
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, mg4_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.074f, -0.028f}, {0.014f, 0.006f, 0.074f}, DARK);
    b.steel({0.0f, -0.052f, 0.008f}, {0.014f, 0.042f, 0.008f}, DARK);
    b.steel({0.0f, -0.052f, -0.064f}, {0.014f, 0.042f, 0.008f}, DARK);
    b.steel({0.0f, -0.046f, -0.026f}, {0.006f, 0.026f, 0.008f}, trigCol ? trigCol : DARK, rotationX(-0.22f));

    // --- 4. 100-round soft belt pouch & exposed left-side 5.56mm brass belt ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.048f, 0.072f};
    const Vec3 magOffset{0.0f, -0.21f * drop, 0.020f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const std::string& mag = t.model(Slot::Magazine);
    Vec3 boxSize{0.082f, 0.125f, 0.110f};
    if (mag == "mag_small_lmg") boxSize = {0.064f, 0.095f, 0.094f};
    else if (mag == "mag_extended") boxSize = {0.098f, 0.148f, 0.132f};
    else if (mag == "mag_belt_200") boxSize = {0.112f, 0.162f, 0.148f};
    const float boxCenterY = -0.024f - 0.5f * boxSize.y;
    const float magBottom = -0.024f - boxSize.y;
    b.polymer({0.0f, boxCenterY, 0.072f}, boxSize, pouchCol);
    // Exposed brass belt feeding into left feed tray
    if (pose.beltFeed < 0.85f) {
        for (int i = 0; i < 4; ++i) {
            const float by = -0.030f + 0.017f * static_cast<float>(i);
            b.bare({-0.032f - 0.012f * pose.beltFeed, by, 0.076f}, {0.013f, 0.009f, 0.046f}, 0xD2A94C);
        }
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved) {
            b.polymer({0.0f, magBottom + 0.022f, 0.072f}, {boxSize.x + 0.004f, 0.013f, boxSize.z + 0.004f}, ammoCol);
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, mg4_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 5. Stock ---
    const PartBox rearCap = b.behind(receiver, {0.048f, 0.056f, 0.016f}, DARK, {0.0f, -0.004f, 0.0f});
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            // H&K MG4 polymer folding buttstock
            b.polymer({0.0f, -0.010f, -0.250f}, {0.040f, 0.074f, 0.195f}, stockCol, rotationX(-0.08f));
            b.polymer({0.0f, -0.026f, -0.352f}, {0.042f, 0.122f, 0.020f}, RUBBER);
        } else if (stock == "no_stock") {
            b.cylinderZ({0.0f, -0.002f, rearCap.back() - 0.009f}, 0.024f, 0.018f, STEEL);
        } else {
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, mg4_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 6. Barrel & muzzle ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = ke ? 0.155f : (mg5 ? 0.255f : 0.215f);
    float barrelThick = mg5 ? 0.026f : 0.021f;
    if (barrel == "barrel_short") barrelLen *= 0.68f;
    else if (barrel == "barrel_long") barrelLen *= 1.28f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.08f;
        barrelThick = 0.029f;
    } else if (barrel == "barrel_carbon") {
        barrelThick = 0.024f;
    }
    const float barrelStart = handguard.front() - 0.010f;
    const float barrelEnd = barrelStart + barrelLen;
    b.cylinderZ({0.0f, mg4_parts::BORE_Y, barrelStart + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : DARK);

    if (optic.empty()) {
        b.steel({0.0f, 0.056f, barrelStart + 0.055f}, {0.014f, 0.094f, 0.018f}, DARK);
        b.part({0.0f, mg4_parts::SIGHT_LINE, barrelStart + 0.055f}, {0.003f, 0.003f, 0.004f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    }

    const std::string& muzzle = t.model(Slot::Muzzle);
    float muzzleFront = barrelEnd;
    if (muzzle.empty()) {
        b.cylinderZ({0.0f, mg4_parts::BORE_Y, barrelEnd + 0.028f}, 0.023f, 0.060f, DARK);
        muzzleFront = barrelEnd + 0.058f;
    } else {
        muzzleFront = drawMuzzle(b, muzzle, barrelEnd);
    }
    model.muzzle = {0.0f, mg4_parts::BORE_Y, muzzleFront};

    // --- 7. Underbarrel, side rail & charm ---
    Vec3 leftHand = mg4_parts::UNDERBARREL + Vec3{0.0f, -0.004f, 0.0f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, mg4_parts::UNDERBARREL);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, polyCol));
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, mg4_parts::SIDE);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, mg4_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.018f, std::max(magBottom + 0.042f, -0.170f), 0.072f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chPos, pose.handCharging);
        }
        drawLongGunHands(b, {0.004f, -0.090f, -0.088f}, hand);
    }
}

Vec3 slotAnchorMg4(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.120f, 0.000f};
    case Slot::Muzzle: return {0.0f, 0.010f, 0.63f};
    case Slot::Barrel: return {0.0f, 0.044f, 0.48f};
    case Slot::Underbarrel: return {0.0f, -0.072f, 0.260f};
    case Slot::Magazine: return {0.0f, -0.110f, 0.072f};
    case Slot::Ammo: return {0.0f, -0.175f, 0.072f};
    case Slot::Stock: return {0.0f, -0.008f, -0.25f};
    case Slot::Grip: return {0.0f, -0.122f, -0.088f};
    case Slot::SideRail: return {-0.042f, 0.012f, 0.275f};
    case Slot::Trigger: return {0.0f, -0.052f, -0.026f};
    case Slot::ConversionKit: return {0.0f, 0.032f, 0.24f};
    case Slot::Cosmetic: return {0.0f, 0.014f, 0.15f};
    case Slot::Charm: return mg4_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
