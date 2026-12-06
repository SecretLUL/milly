#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 15. Tactical Crossbow: slim tactical chassis with arrow rail, prominent
//     curved limbs (compound cams on barrel_heavy), cocked bowstring,
//     nocked bolt with colored specialty tip & optional 5-bolt magazine
// ---------------------------------------------------------------------------

namespace crossbow_parts {
const float RAIL_Y = 0.022f;
const Vec3 OPTIC{0.0f, 0.051f, -0.015f};
const Vec3 UNDERBARREL{0.0f, -0.025f, 0.240f};
const Vec3 SIDE{-0.028f, 0.002f, 0.270f};
const Vec3 STOCK{0.0f, -0.004f, -0.140f};
const Vec3 GRIP{0.0f, -0.068f, -0.088f};
const Vec3 TRIGGER{0.0f, -0.042f, -0.024f};
const Vec3 AMMO_TAG{-0.024f, 0.008f, 0.065f};
const Vec3 CHARM{-0.021f, -0.004f, -0.124f};
} // namespace crossbow_parts

void buildCrossbow(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int plastic = 0x2B3036, receiver = 0x1E2228;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    if (cosmetic == "camo") {
        plastic = t.colorOf(Slot::Cosmetic, POLYMER);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool repeater = conv == "caliber";
    const bool overdraw = conv == "crossbow_compound";

    // --- Tactical crossbow frame, long arrow rail & front foot stirrup -------
    b.polymer({0.0f, -0.004f, 0.025f}, {0.042f, 0.044f, 0.340f}, plastic);     // main body
    b.steel({0.0f, 0.014f, 0.245f}, {0.034f, 0.024f, 0.440f}, receiver);         // aluminum flight track
    b.part({0.0f, 0.0265f, 0.245f}, {0.010f, 0.003f, 0.430f}, BLACK, Mat4{}, InstanceKind::Normal); // bolt groove
    // Finger-guard wings left and right along forend
    b.polymer({0.0f, -0.014f, 0.240f}, {0.048f, 0.024f, 0.220f}, plastic);
    // Optic bridge at rear over string latch (firmly attached to frame with front & rear posts)
    b.steel({0.0f, 0.030f, -0.076f}, {0.022f, 0.026f, 0.026f}, DARK);
    b.steel({0.0f, 0.030f, 0.046f}, {0.022f, 0.026f, 0.026f}, DARK);
    b.steel({0.0f, 0.046f, -0.015f}, {0.024f, 0.012f, 0.165f}, DARK);
    drawRailNotches(b, 0.0528f, -0.088f, 0.058f, 0.018f);
    // Trigger & grip housing flush under main body
    b.steel({0.0f, -0.030f, -0.028f}, {0.028f, 0.020f, 0.115f}, receiver);
    // Front riser head + foot stirrup
    b.steel({0.0f, 0.012f, 0.472f}, {0.086f, 0.038f, 0.044f}, receiver);
    b.steel({-0.048f, 0.012f, 0.525f}, {0.008f, 0.010f, 0.105f}, DARK);
    b.steel({0.048f, 0.012f, 0.525f}, {0.008f, 0.010f, 0.105f}, DARK);
    b.steel({0.0f, 0.012f, 0.576f}, {0.104f, 0.010f, 0.010f}, DARK);
    model.muzzle = {0.0f, crossbow_parts::RAIL_Y, 0.540f};
    model.ejectionPort = {0.0f, crossbow_parts::RAIL_Y, 0.220f};

    // --- Curved limbs (compact / standard / long / compound / heavy split-limb overdraw) ---
    const std::string& barrel = t.model(Slot::Barrel);
    float span = 0.235f;
    bool compound = false;
    if (barrel == "barrel_short") span = 0.175f;
    else if (barrel == "barrel_carbon") span = 0.195f;
    else if (barrel == "barrel_long") span = 0.295f;
    else if (barrel == "barrel_heavy") {
        span = 0.255f;
        compound = true;
    }
    if (overdraw) {
        span = std::max(span, 0.245f);
        // Heavy machined compound riser overdraw brace & cable slide bar under flight track
        b.steel({0.0f, 0.014f, 0.472f}, {0.098f, 0.048f, 0.052f}, DARK);
        b.steel({0.0f, 0.002f, 0.365f}, {0.022f, 0.010f, 0.195f}, STEEL); // cable slide track under rail
    }
    const float tipZ = 0.355f - 0.03f * (span - 0.235f);
    for (float s : {-1.0f, 1.0f}) {
        const Vec3 a{s * 0.038f, 0.014f, 0.468f};
        const Vec3 e{s * span, 0.014f, tipZ};
        const Vec3 d = e - a;
        const float l = std::hypot(d.x, d.z);
        const float w = std::atan2(d.x, d.z);
        if (overdraw) {
            // Heavy split twin limbs (upper + lower carbon limbs) bridged into reinforced cam forks
            for (float dy : {-0.012f, 0.012f}) {
                b.polymer((a + e) * 0.5f + Vec3{0.0f, dy, 0.0f}, {0.015f, 0.011f, l}, plastic, rotationY(w));
                b.steel((a + e) * 0.5f + Vec3{0.0f, dy + (dy > 0 ? 0.006f : -0.006f), 0.0f},
                        {0.010f, 0.003f, l * 0.85f}, receiver, rotationY(w));
            }
            // Limb pocket reinforcement & twin-limb spacer post
            b.steel(lerp(a, e, 0.45f), {0.012f, 0.028f, 0.014f}, DARK, rotationY(w));
            // Twin eccentric cam pulley wheel (oversized dual-track machined pulley + eccentric lobe + vertical axle)
            b.cylinderY(e, 0.062f, 0.012f, BRONZE, InstanceKind::WeaponBare);
            b.cylinderY(e + Vec3{-s * 0.008f, 0.0f, 0.006f}, 0.044f, 0.016f, DARK);
            b.cylinderY(e, 0.014f, 0.038f, STEEL); // axle bushing connecting both split limbs
            b.cylinderY(e, 0.007f, 0.044f, PIN, InstanceKind::WeaponBare);
            // Secondary power cable from eccentric cam inward to central cable slide
            const Vec3 cableEnd{0.0f, 0.003f, 0.340f};
            const Vec3 cd = cableEnd - (e + Vec3{0.0f, -0.006f, 0.0f});
            const float cl = std::hypot(cd.x, cd.z);
            const float cw = std::atan2(cd.x, cd.z);
            b.steel((e + Vec3{0.0f, -0.006f, 0.0f} + cableEnd) * 0.5f, {0.0028f, 0.0028f, cl}, 0x8E96A0,
                    rotationY(cw), Shape::Box);
        } else {
            // Curved carbon limb from riser pocket outward & backward
            b.polymer((a + e) * 0.5f, {0.014f, 0.026f, l}, plastic, rotationY(w));
            b.steel((a + e) * 0.5f + Vec3{0.0f, 0.014f, 0.0f}, {0.010f, 0.004f, l * 0.85f}, receiver, rotationY(w));
            if (compound) {
                // Compound cams at limb tips
                b.cylinderY(e, 0.044f, 0.014f, BRONZE, InstanceKind::WeaponBare);
                b.cylinderY(e, 0.014f, 0.032f, DARK);
            } else {
                b.steel(e, {0.018f, 0.030f, 0.018f}, DARK);
            }
        }
    }

    // --- Cocked bowstring (snaps forward visibly on shot / reload!) ----------
    const float stringZ = lerp(0.115f, 0.340f, std::clamp(pose.magDrop * 1.4f, 0.0f, 1.0f));
    for (float s : {-1.0f, 1.0f}) {
        const Vec3 a{0.0f, crossbow_parts::RAIL_Y + 0.004f, stringZ};
        const Vec3 e{s * span, 0.016f, tipZ};
        const Vec3 d = e - a;
        const float l = std::hypot(d.x, d.z);
        const float w = std::atan2(d.x, d.z);
        b.steel((a + e) * 0.5f, {0.0032f, 0.0032f, l}, 0xB8C0C8, rotationY(w), Shape::Box);
    }

    // --- Nocked carbon bolt with colored specialty tip ------------------------
    const unsigned int tipColor = t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, 0xC8D0D8) : 0xC8D0D8;
    const bool explosiveLook = t.has(Slot::Ammo) && t.colorOf(Slot::Ammo, 0) == 0xD8522Au;
    if (!pose.magRemoved) {
        const float bZ = 0.320f - 0.06f * pose.magDrop;
        b.cylinderZ({0.0f, crossbow_parts::RAIL_Y + 0.006f, bZ}, 0.0085f, 0.390f, DARK); // bolt shaft
        // Green fletching at rear
        b.polymer({0.0f, crossbow_parts::RAIL_Y + 0.006f, bZ - 0.145f}, {0.032f, 0.003f, 0.056f}, 0x4CD45A);
        // Tip (standard = broadhead, explosive bolt = thick glowing orange warhead!)
        b.steel({0.0f, crossbow_parts::RAIL_Y + 0.006f, bZ + 0.210f},
                {explosiveLook ? 0.022f : 0.015f, explosiveLook ? 0.022f : 0.015f, 0.044f}, tipColor, Mat4{}, Shape::Bevel);
        if (explosiveLook) {
            b.part({0.0f, crossbow_parts::RAIL_Y + 0.006f, bZ + 0.232f}, {0.012f, 0.012f, 0.010f}, 0xFF6A22, Mat4{},
                   InstanceKind::Emissive);
        }
    }

    // --- Optional 5-bolt repeating magazine (low double-stack cassette below sight line) ---
    if (repeater) {
        // Main cassette: 3 mm overlap with flight track (Y=0.026), wider than track (±0.017) & main body (±0.021) -> no Z-fighting
        b.polymer({0.0f, 0.0355f, 0.215f}, {0.044f, 0.025f, 0.244f}, receiver);
        // Flat bronze spring guide on top (max Y = 0.0515f < optic bridge 0.052f -> 100% clear sightline)
        b.steel({0.0f, 0.0490f, 0.215f}, {0.028f, 0.005f, 0.228f}, BRONZE);
        // Front feed stop (inset in X & Y, 4 mm overlap in Z)
        b.steel({0.0f, 0.0355f, 0.339f}, {0.038f, 0.020f, 0.012f}, DARK);
        // Side guide rails left & right (1 mm overlap with cassette)
        for (float s : {-1.0f, 1.0f}) {
            b.steel({s * 0.0225f, 0.0355f, 0.215f}, {0.003f, 0.014f, 0.190f}, DARK);
        }
    }

    // --- Stock, grip & trigger -------------------------------------------------
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            b.polymer({0.0f, -0.006f, -0.235f}, {0.036f, 0.042f, 0.195f}, plastic);
            b.polymer({0.0f, -0.054f, -0.245f}, {0.028f, 0.020f, 0.155f}, receiver, rotationX(-0.22f));
            b.polymer({0.0f, -0.026f, -0.338f}, {0.040f, 0.106f, 0.020f}, RUBBER);
        } else {
            b.setBasis(offsetBox(M4_STOCK, crossbow_parts::STOCK));
            drawStock(b, stock, plastic);
            b.resetBasis();
        }
    }
    b.setBasis(offsetBox(M4_GRIP, crossbow_parts::GRIP));
    drawGrip(b, t.model(Slot::Grip), plastic);
    b.setBasis(offsetBox(M4_TRIGGER, crossbow_parts::TRIGGER));
    drawTrigger(b, t.model(Slot::Trigger));
    b.resetBasis();

    // --- Optic or illuminated crossbow front post ------------------------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        b.steel({0.0f, 0.0540f, -0.072f}, {0.024f, 0.008f, 0.015f}, DARK);
        b.steel({-0.0085f, 0.062f, -0.072f}, {0.0045f, 0.016f, 0.010f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0085f, 0.062f, -0.072f}, {0.0045f, 0.016f, 0.010f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0f, 0.060f, 0.052f}, {0.0032f, 0.018f, 0.006f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, 0.068f, 0.0482f}, {0.0026f, 0.0026f, 0.0018f}, 0x52FF84, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = 0.0685f;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, crossbow_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- Ammo tag, underbarrel, side rail, charm & hands -----------------------
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, crossbow_parts::AMMO_TAG));
        drawAmmoTag(b, tipColor);
        b.resetBasis();
    }
    b.setBasis(offsetBox(M4_UNDERBARREL, crossbow_parts::UNDERBARREL));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), pose.bipodRatio, plastic));
    if (t.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.028f, 0.235f};
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, crossbow_parts::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, crossbow_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.magDrop > 0.0f) {
            hand = lerp(hand, Vec3{-0.010f, 0.030f, stringZ}, smoothstep(pose.magDrop * 1.8f));
        }
        drawLongGunHands(b, crossbow_parts::GRIP + Vec3{0.004f, 0.006f, 0.008f}, hand);
    }
}

Vec3 slotAnchorCrossbow(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.108f, -0.015f};
    case Slot::Barrel: return {0.0f, 0.042f, 0.420f};
    case Slot::Underbarrel: return {0.0f, -0.072f, 0.240f};
    case Slot::Ammo: return {0.0f, 0.052f, 0.500f};
    case Slot::Stock: return {0.0f, -0.010f, -0.250f};
    case Slot::Grip: return {0.0f, -0.118f, -0.092f};
    case Slot::SideRail: return {-0.034f, 0.002f, 0.270f};
    case Slot::Trigger: return {0.0f, -0.056f, -0.024f};
    case Slot::ConversionKit: return {0.0f, 0.052f, 0.215f};
    case Slot::Cosmetic: return {0.0f, 0.002f, 0.120f};
    case Slot::Charm: return crossbow_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
