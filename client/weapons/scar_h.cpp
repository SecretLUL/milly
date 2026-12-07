#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 18. FN SCAR-H (7.62x51mm NATO Battle Rifle)
//     Calibrated from true 90-deg side-profile & 3/4 reference photos:
//     Total length ~83.0 cm (z = -0.349 .. +0.479 m), height ~27.5 cm.
//     Features: multi-tone FDE extruded monolithic upper receiver, cooling
//     vents, reciprocating left-side charging handle, brass deflector, barrel
//     trunnion plate, polymer lower with straight 20-rd 7.62 box magazine,
//     folding/telescoping "UGG boot" cheek-riser stock, blue-grey steel gas
//     block, folding hooded front & diopter rear sights, and Mk 20 SSR
//     Marksman conversion kit visuals.
// ---------------------------------------------------------------------------

namespace scar_parts {
constexpr float BORE_Y = 0.010f;
constexpr float UPPER_BACK = -0.128f;
constexpr float UPPER_FRONT = 0.325f;
constexpr float UPPER_BOTTOM = -0.008f;
constexpr float UPPER_TOP = 0.052f;
constexpr float UPPER_W = 0.044f;

constexpr float RAIL_TOP = 0.059f;
constexpr float SIGHT_LINE = 0.095f;

// Attachment mount points (in SCAR-H local space)
constexpr Vec3 OPTIC{0.0f, 0.059f, 0.00f};
constexpr Vec3 UNDERBARREL{0.0f, -0.020f, 0.232f};
constexpr Vec3 SIDE{-0.0285f, 0.0135f, 0.268f};
constexpr Vec3 STOCK{0.0f, 0.004f, -0.130f};
constexpr Vec3 GRIP{0.0f, -0.088f, -0.075f};
constexpr Vec3 AMMO_TAG{-0.0226f, 0.018f, 0.055f};
constexpr Vec3 CHARM{-0.0222f, 0.014f, -0.104f};

// Authentic multi-tone FN SCAR-H Flat Dark Earth (FDE) palette.
constexpr unsigned int FDE_UPPER = 0xB89368; // anodized bronze-tan extruded aluminum upper
constexpr unsigned int FDE_LOWER = 0x9E8D76; // cooler grey-tan polymer lower receiver
constexpr unsigned int FDE_STOCK = 0xA6937B; // polymer FDE folding UGG-boot stock
constexpr unsigned int FDE_GRIP = 0xB39A82;  // warm light-tan A2 pistol grip
constexpr unsigned int FDE_MAG = 0x9C8F66;   // olive-tan steel 7.62x51mm box magazine
constexpr unsigned int GAS_GREY = 0x6C7680;  // signature blue-grey steel front gas block

// Standard FN SCAR-H folding/telescoping "UGG boot" polymer stock.
void drawUggBootStock(WeaponBuilder& b, const PartBox& hingeCap, unsigned int stockCol) {
    const unsigned int stockAcc = b.tone(stockCol, 0.88f);
    // Main hinge-attached polymer body (z = -0.326 .. -0.136, y = -0.038 .. +0.034)
    const PartBox body = b.behind(hingeCap, {0.040f, 0.072f, 0.188f}, stockCol, {0.0f, -0.009f, 0.0f});
    // Left-side folding release button (large oval/box button near hinge) & lower sling recess
    b.polymer({-0.0208f, 0.016f, -0.148f}, {0.004f, 0.019f, 0.016f}, DARK);
    b.cylinderX({-0.0205f, -0.016f, -0.150f}, 0.024f, 0.003f, DARK, InstanceKind::WeaponPolymer);
    // Right-side folding hinge knuckle & vertical steel pivot pin
    b.polymer({0.0210f, -0.004f, -0.135f}, {0.006f, 0.074f, 0.014f}, stockAcc);
    b.cylinderY({0.0235f, -0.004f, -0.135f}, 0.006f, 0.076f, PIN, InstanceKind::WeaponBare);
    // Molded longitudinal step seam on both sides of stock
    for (float sx : {-0.0204f, 0.0204f}) {
        b.part({sx, 0.006f, -0.236f}, {0.0012f, 0.0028f, 0.156f}, BLACK, Mat4{}, InstanceKind::Normal);
    }
    // Contoured adjustable cheek riser: higher at hinge, sloping smoothly down toward buttpad
    b.polymer({0.0f, 0.037f, -0.208f}, {0.038f, 0.024f, 0.146f}, stockAcc, rotationX(-0.11f));
    // Telescoping rear slide collar & iconic rectangular length-of-pull button on left
    b.polymer({0.0f, -0.008f, -0.312f}, {0.037f, 0.072f, 0.042f}, stockCol);
    b.polymer({-0.0194f, -0.014f, -0.312f}, {0.004f, 0.016f, 0.020f}, DARK);
    // Iconic UGG-boot angled lower toe: vertical rear core + front sloped bevel wedge
    b.polymer({0.0f, -0.078f, -0.318f}, {0.034f, 0.088f, 0.036f}, stockCol);
    b.wedge({0.0f, -0.074f, -0.289f}, {0.033f, 0.082f, 0.028f}, stockCol, rotationX(PI), InstanceKind::WeaponPolymer);
    // Molded horizontal grip ribs along the angled front toe face (signature SCAR-H detail)
    for (int i = 0; i < 6; ++i) {
        const float frac = static_cast<float>(i) / 5.0f;
        const float rz = -0.278f - 0.024f * frac;
        const float ry = -0.046f - 0.068f * frac;
        b.polymer({0.0f, ry, rz}, {0.028f, 0.005f, 0.007f}, stockAcc, rotationX(0.32f), Shape::Box);
    }
    // Contoured black rubber buttpad along rear face (z = -0.349 .. -0.332)
    const PartBox buttpad = b.polymer({0.0f, -0.048f, -0.340f}, {0.037f, 0.154f, 0.017f}, RUBBER);
    for (int i = 0; i < 7; ++i) {
        b.polymer({0.0f, -0.114f + 0.022f * static_cast<float>(i), buttpad.back() - 0.0012f},
                  {0.031f, 0.005f, 0.003f}, BLACK, Mat4{}, Shape::Box);
    }
    (void)body;
}

// Mk 20 SSR precision stock (used for stock_heavy or SSR conversion with default stock).
void drawSsrStock(WeaponBuilder& b, const PartBox& hingeCap, unsigned int stockCol) {
    const unsigned int stockAcc = b.tone(stockCol, 0.84f);
    // Heavy machined stock chassis
    b.behind(hingeCap, {0.042f, 0.078f, 0.195f}, stockCol, {0.0f, -0.010f, 0.0f});
    // Elevated precision cheek riser on dual steel guide posts
    b.polymer({0.0f, 0.046f, -0.225f}, {0.038f, 0.018f, 0.132f}, stockAcc);
    b.cylinderY({0.0f, 0.032f, -0.188f}, 0.009f, 0.028f, PIN, InstanceKind::WeaponBare);
    b.cylinderY({0.0f, 0.032f, -0.262f}, 0.009f, 0.028f, PIN, InstanceKind::WeaponBare);
    // Lower precision bag-rider rail & thumbwheel adjusters
    b.polymer({0.0f, -0.072f, -0.278f}, {0.034f, 0.072f, 0.112f}, stockCol);
    b.steel({0.0f, -0.111f, -0.278f}, {0.022f, 0.009f, 0.095f}, DARK);
    b.cylinderX({0.0f, -0.012f, -0.305f}, 0.020f, 0.048f, DARK);
    b.cylinderX({0.0f, -0.052f, -0.305f}, 0.018f, 0.044f, STEEL);
    // Thick recoil pad
    const PartBox pad = b.polymer({0.0f, -0.046f, -0.346f}, {0.040f, 0.148f, 0.022f}, RUBBER);
    for (int i = 0; i < 6; ++i) {
        b.polymer({0.0f, -0.106f + 0.024f * static_cast<float>(i), pad.back() - 0.0012f}, {0.034f, 0.006f, 0.003f},
                  BLACK, Mat4{}, Shape::Box);
    }
}

// Default FN SCAR-H PWS/3-prong compensator-flash hider. Returns frontmost Z coordinate.
float drawScarFlashHider(WeaponBuilder& b, float barrelEnd) {
    // Jam nut & stepped cylindrical compensator body
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.005f}, 0.024f, 0.012f, STEEL);
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.022f}, 0.026f, 0.026f, DARK);
    // Twin side brake ports
    b.part({0.0f, BORE_Y, barrelEnd + 0.017f}, {0.0274f, 0.008f, 0.008f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.part({0.0f, BORE_Y, barrelEnd + 0.028f}, {0.0274f, 0.008f, 0.008f}, BLACK, Mat4{}, InstanceKind::Normal);
    // Front 3-prong slotted flash hider collar + prongs
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.048f}, 0.025f, 0.030f, DARK);
    b.part({0.0f, BORE_Y, barrelEnd + 0.054f}, {0.0264f, 0.0055f, 0.020f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.part({0.0f, BORE_Y + 0.007f, barrelEnd + 0.054f}, {0.0055f, 0.013f, 0.020f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.064f}, 0.013f, 0.003f, BLACK, InstanceKind::Normal);
    return barrelEnd + 0.064f;
}

// Straight 7.62x51mm SCAR-H magazine variants, or curved 30-rd 5.56mm STANAG mag for SCAR-L conversion.
// Returns bottom Y coordinate of magazine body (for ammo color band).
float drawScarMagazine(WeaponBuilder& b, const std::string& mag, Vec3 offset, unsigned int magCol, bool ssr,
                       bool scarL) {
    const unsigned int ribCol = b.tone(magCol, 0.88f);
    const float magTop = -0.050f;
    const float magZ = scarL ? 0.064f : 0.068f;
    const Mat4 magRot = rotationX(-0.02f);

    if (scarL && mag != "drum" && mag != "dual_mag") {
        // Curved 5.56mm STANAG steel magazine (slimmer 60 mm depth, smooth forward curve via arc())
        const bool compact = (mag == "mag_compact");
        const bool extended = (mag == "mag_extended");
        const float magH = compact ? 0.088f : (extended ? 0.172f : 0.132f);
        const float fwdCurve = compact ? 0.014f : (extended ? 0.040f : 0.026f);
        const Vec3 p0 = Vec3{0.0f, magTop + 0.004f, magZ} + offset;
        const Vec3 p1 = Vec3{0.0f, magTop - 0.52f * magH, magZ + 0.28f * fwdCurve} + offset;
        const Vec3 p2 = Vec3{0.0f, magTop - magH, magZ + fwdCurve} + offset;
        b.arc(p0, p1, p2, 0.024f, 0.058f, 5, magCol, InstanceKind::WeaponSteel, Shape::Bevel);
        // STANAG floorplate angled cleanly with bottom tangent (or flared fast-reload bumper + Ranger pull loop)
        const float padA = compact ? -0.20f : -0.30f;
        const Mat4 padRot = rotationX(padA);
        if (mag == "mag_fast") {
            constexpr unsigned int LOOP_ACCENT = 0xD4682A;
            const Vec3 down{0.0f, -std::cos(padA), -std::sin(padA)};
            const Vec3 fwd{0.0f, -std::sin(padA), std::cos(padA)};
            const Vec3 bp = p2 + Vec3{0.0f, -0.005f, 0.002f};
            b.polymer(bp, {0.034f, 0.013f, 0.070f}, RUBBER, padRot);
            b.polymer(bp + down * 0.012f + fwd * 0.014f, {0.019f, 0.016f, 0.006f}, LOOP_ACCENT, padRot);
            b.polymer(bp + down * 0.012f - fwd * 0.014f, {0.019f, 0.016f, 0.006f}, LOOP_ACCENT, padRot);
            b.polymer(bp + down * 0.020f, {0.021f, 0.006f, 0.035f}, LOOP_ACCENT, padRot);
        } else {
            b.steel(p2 + Vec3{0.0f, -0.004f, 0.002f}, {0.027f, 0.008f, 0.062f}, DARK, padRot);
        }
        return magTop - magH - 0.008f;
    }

    if (mag == "drum") {
        // Heavy 7.62 steel feed neck docked into magwell + wide drum housing
        b.steel(Vec3{0.0f, -0.072f, magZ} + offset, {0.030f, 0.056f, 0.082f}, DARK);
        const Vec3 drumCenter = Vec3{0.0f, -0.145f, magZ + 0.004f} + offset;
        b.cylinderZ(drumCenter, 0.116f, 0.064f, DARK);
        b.cylinderZ(drumCenter, 0.119f, 0.010f, STEEL); // center reinforcement ring
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, 0.034f}, 0.062f, 0.006f, magCol); // front plate
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.034f}, 0.052f, 0.006f, STEEL); // rear winder boss
        return -0.198f;
    }

    if (mag == "dual_mag") {
        const float h = 0.102f;
        const Vec3 c1 = Vec3{0.0f, magTop - 0.5f * h, magZ} + offset;
        const Vec3 c2 = Vec3{0.038f, magTop - 0.5f * h - 0.010f, magZ} + offset;
        for (const Vec3& c : {c1, c2}) {
            b.steel(c, {0.028f, h, 0.082f}, magCol, magRot);
            b.steel(c + Vec3{0.0f, -0.5f * h - 0.0025f, 0.0f}, {0.030f, 0.006f, 0.086f}, DARK, magRot);
        }
        // Dual steel clamp bands tying the two 7.62 magazines together
        b.steel(Vec3{0.019f, -0.086f, magZ} + offset, {0.068f, 0.012f, 0.086f}, DARK, magRot);
        b.steel(Vec3{0.019f, -0.122f, magZ} + offset, {0.068f, 0.012f, 0.086f}, DARK, magRot);
        return magTop - h;
    }

    float magH = ssr ? 0.066f : 0.102f; // default 20-rd straight 7.62 box (or sleek 10-rd SSR box)
    if (mag == "mag_compact") magH = 0.068f;
    else if (mag == "mag_extended") magH = 0.146f;

    const Vec3 center = Vec3{0.0f, magTop - 0.5f * magH, magZ} + offset;
    b.steel(center, {0.028f, magH, 0.083f}, magCol, magRot);
    // Vertical stamped stiffening ribs on both sides (signature FN steel 7.62 mag look)
    for (float sx : {-0.0144f, 0.0144f}) {
        b.steel(center + Vec3{sx, 0.002f, -0.018f}, {0.0022f, magH - 0.016f, 0.010f}, ribCol, magRot, Shape::Box);
        b.steel(center + Vec3{sx, 0.002f, 0.016f}, {0.0022f, magH - 0.016f, 0.010f}, ribCol, magRot, Shape::Box);
    }
    // Black steel baseplate floorplate (or flared rubberized fast-reload bumper + Ranger pull loop)
    if (mag == "mag_fast") {
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        const float magA = -0.02f;
        const Vec3 down{0.0f, -std::cos(magA), -std::sin(magA)};
        const Vec3 fwd{0.0f, -std::sin(magA), std::cos(magA)};
        const Vec3 bp = center + Vec3{0.0f, -0.5f * magH - 0.006f, 0.0f};
        b.polymer(bp, {0.038f, 0.014f, 0.094f}, RUBBER, magRot);
        b.polymer(bp + down * 0.013f + fwd * 0.020f, {0.021f, 0.017f, 0.0065f}, LOOP_ACCENT, magRot);
        b.polymer(bp + down * 0.013f - fwd * 0.020f, {0.021f, 0.017f, 0.0065f}, LOOP_ACCENT, magRot);
        b.polymer(bp + down * 0.022f, {0.023f, 0.0065f, 0.048f}, LOOP_ACCENT, magRot);
        return magTop - magH - 0.006f;
    }
    const float padH = (mag == "mag_extended") ? 0.014f : 0.006f;
    b.steel(center + Vec3{0.0f, -0.5f * magH - 0.5f * padH + 0.001f, 0.0f}, {0.030f, padH, 0.086f}, DARK, magRot);
    return magTop - magH - padH;
}

} // namespace scar_parts

void buildScarH(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int upperCol = scar_parts::FDE_UPPER;
    unsigned int lowerCol = scar_parts::FDE_LOWER;
    unsigned int stockCol = scar_parts::FDE_STOCK;
    unsigned int gripCol = scar_parts::FDE_GRIP;
    unsigned int magCol = scar_parts::FDE_MAG;

    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    if (camoed) {
        const unsigned int light = t.colorOf(Slot::Cosmetic, scar_parts::FDE_UPPER);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        upperCol = light;
        lowerCol = dark;
        stockCol = b.tone(light, 0.90f);
        gripCol = b.tone(dark, 0.92f);
        magCol = b.tone(light, 0.84f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool ssr = conv == "ssr";
    const bool scarL = conv == "scar_556";
    const float upperFront = ssr ? scar_parts::UPPER_FRONT + 0.115f
                                 : (scarL ? scar_parts::UPPER_FRONT - 0.018f : scar_parts::UPPER_FRONT);
    const float upperLen = upperFront - scar_parts::UPPER_BACK;
    const float upperCenterZ = 0.5f * (scar_parts::UPPER_BACK + upperFront);

    // --- 1. Monolithic extruded aluminum upper receiver ---------------------
    // Lower vertical wall (full width 4.4 cm) + slightly narrower stepped upper crown (3.8 cm)
    const PartBox upperMain =
        b.steel({0.0f, 0.014f, upperCenterZ}, {scar_parts::UPPER_W, 0.044f, upperLen}, upperCol);
    const PartBox upperCrown = b.above(upperMain, {0.038f, 0.018f, upperLen - 0.002f}, b.tone(upperCol, 0.94f));
    // Continuous top Picatinny rail across full monolithic upper
    const PartBox topRail = b.above(upperCrown, {0.024f, 0.007f, upperLen - 0.004f}, upperCol);
    for (float z = scar_parts::UPPER_BACK + 0.012f; z <= upperFront - 0.012f; z += 0.016f) {
        b.steel({0.0f, topRail.top() + 0.0012f, z}, {0.022f, 0.0024f, 0.0075f}, b.tone(upperCol, 0.76f), Mat4{},
                Shape::Box);
    }

    // Reciprocating charging-handle track & forward cooling vents on BOTH upper sides
    for (float sx : {-0.0195f, 0.0195f}) {
        // Charging handle slot along upper crown (z = +0.014 .. +0.172)
        b.part({sx, 0.041f, 0.093f}, {0.0018f, 0.0065f, 0.158f}, BLACK, Mat4{}, InstanceKind::Normal);
        // 3 oblong cooling vents forward of track (5 on extended SSR upper)
        const int ventCount = ssr ? 5 : 3;
        for (int i = 0; i < ventCount; ++i) {
            const float vz = 0.204f + 0.042f * static_cast<float>(i);
            if (vz + 0.016f < upperFront) {
                b.part({sx, 0.041f, vz}, {0.0018f, 0.0070f, 0.028f}, BLACK, Mat4{}, InstanceKind::Normal);
            }
        }
    }

    // Moving reciprocating charging handle (left side) + bolt carrier (right side)
    const float boltStroke = 0.062f * std::max(pose.bolt, pose.chargingHandle);
    const float chZ = 0.162f - boltStroke;
    // Handle stem sits deeply inside upper crown (never floats at any stroke)
    b.cylinderX({-0.026f, 0.041f, chZ}, 0.0085f, 0.022f, DARK);
    const Vec3 chargingHandlePos{-0.039f, 0.041f, chZ};
    b.cylinderX(chargingHandlePos, 0.0115f, 0.010f, STEEL); // knurled charging knob

    // Right-side ejection port, bare machined bolt carrier & sculpted polymer brass deflector
    model.ejectionPort = {0.024f, 0.018f, 0.046f};
    b.part({0.0224f, 0.016f, 0.048f}, {0.0020f, 0.018f, 0.080f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0232f, 0.016f, 0.062f - 0.75f * boltStroke}, {0.0026f, 0.013f, 0.034f}, BOLT_METAL, Mat4{}, Shape::Box);
    // Signature black scalloped brass deflector directly behind ejection port
    b.steel({0.0248f, 0.016f, -0.004f}, {0.008f, 0.016f, 0.022f}, DARK);
    b.wedge({0.0258f, 0.016f, -0.018f}, {0.008f, 0.016f, 0.012f}, DARK, rotationY(-0.5f * PI));

    // Signature barrel-retention trunnion plates with 3 Torx screws on both sides (z = +0.116 .. +0.172)
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0230f, 0.007f, 0.144f}, {0.0045f, 0.016f, 0.056f}, DARK);
        for (int i = 0; i < 3; ++i) {
            b.cylinderX({sx * 0.0252f, 0.007f, 0.128f + 0.016f * static_cast<float>(i)}, 0.006f, 0.0025f, PIN,
                        InstanceKind::WeaponBare);
        }
        // Rear receiver assembly pins (matching reference photos)
        b.cylinderX({sx * 0.0225f, 0.016f, -0.104f}, 0.006f, 0.0025f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({sx * 0.0225f, 0.016f, -0.114f}, 0.006f, 0.0025f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({sx * 0.0225f, 0.016f, -0.012f}, 0.007f, 0.0025f, DARK);
    }

    // Crisp dark separation seam between anodized upper and polymer lower
    b.part({0.0f, -0.0078f, -0.002f}, {0.0448f, 0.0026f, 0.244f}, BLACK, Mat4{}, InstanceKind::Normal);

    // --- 2. Polymer lower receiver, magwell & ambidextrous controls ---------
    const PartBox lowerBody = b.polymer({0.0f, -0.023f, -0.003f}, {0.041f, 0.032f, 0.244f}, lowerCol);
    // Tall straight-walled 7.62 magwell (or slimmed 5.56 STANAG magwell for SCAR-L conversion)
    const float mwZ = scarL ? 0.064f : 0.068f;
    const float mwLen = scarL ? 0.072f : 0.095f;
    const float mwW = scarL ? 0.039f : 0.043f;
    const PartBox magwell = b.polymer({0.0f, -0.046f, mwZ}, {mwW, 0.050f, mwLen}, lowerCol);
    // Subtle angled lower magwell lip & slim front magwell chamfer
    b.polymer({0.0f, -0.068f, mwZ}, {mwW + 0.002f, 0.007f, mwLen + 0.003f}, b.tone(lowerCol, 0.90f),
              rotationX(scarL ? -0.08f : -0.02f));
    b.wedge({0.0f, -0.041f, mwZ + 0.5f * mwLen + 0.003f}, {mwW - 0.003f, 0.028f, 0.010f}, lowerCol, rotationX(PI),
            InstanceKind::WeaponPolymer);
    if (scarL) {
        // SCAR-L 5.56 receiver collar trim & slim STANAG magazine guide sleeve
        b.steel({0.0f, -0.066f, mwZ}, {0.035f, 0.014f, 0.066f}, DARK);
        b.steel({0.0f, 0.020f, 0.065f}, {0.0454f, 0.006f, 0.145f}, b.tone(upperCol, 0.80f), Mat4{}, Shape::Box);
    }

    // Left & right ambidextrous mag release, left ping-pong bolt catch, and takedown pins
    b.steel({-0.0218f, -0.012f, 0.022f}, {0.005f, 0.024f, 0.011f}, DARK); // bolt catch paddle left
    b.steel({-0.0216f, -0.031f, 0.032f}, {0.005f, 0.011f, 0.034f}, DARK); // left mag release bar
    b.steel({0.0216f, -0.030f, 0.022f}, {0.005f, 0.014f, 0.016f}, DARK);  // right mag release button
    b.cylinderX({0.0f, -0.016f, 0.112f}, 0.008f, 0.044f, PIN, InstanceKind::WeaponBare); // front pivot pin
    (void)lowerBody;
    (void)magwell;

    // --- 3. Bottom & side handguard Picatinny rails -------------------------
    const float botRailStart = 0.136f;
    const float botRailLen = upperFront - botRailStart + 0.002f;
    const PartBox bottomRail =
        b.steel({0.0f, -0.0135f, botRailStart + 0.5f * botRailLen}, {0.026f, 0.014f, botRailLen}, DARK);
    for (float z = botRailStart + 0.008f; z <= upperFront - 0.008f; z += 0.015f) {
        b.steel({0.0f, bottomRail.bottom() - 0.0010f, z}, {0.022f, 0.0024f, 0.007f}, STEEL, Mat4{}, Shape::Box);
    }
    // Left & right side Picatinny rails with cross-lugs
    const float sideRailLen = ssr ? 0.140f : 0.105f;
    const float sideRailStart = upperFront - sideRailLen - 0.004f;
    const float sideRailZ = sideRailStart + 0.5f * sideRailLen;
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0235f, 0.011f, sideRailZ}, {0.007f, 0.019f, sideRailLen}, DARK);
        for (float z = sideRailStart + 0.009f; z <= upperFront - 0.011f; z += 0.014f) {
            b.steel({sx * 0.0276f, 0.011f, z}, {0.0025f, 0.015f, 0.0065f}, STEEL, Mat4{}, Shape::Box);
        }
    }

    // --- 4. Pistol grip & trigger assembly ----------------------------------
    // Upper grip tang cleanly docked under lower receiver
    b.polymer({0.0f, -0.046f, -0.068f}, {0.032f, 0.022f, 0.056f}, lowerCol);
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        // Authentic FN SCAR-H FDE A2-style grip (aligned precisely to ref_diff!)
        const Mat4 gripRot = rotationX(0.37f);
        b.polymer({0.0f, -0.095f, -0.075f}, {0.031f, 0.104f, 0.044f}, gripCol, gripRot);
        b.polymer({0.0f, -0.096f, -0.075f}, {0.0332f, 0.066f, 0.028f}, b.tone(gripCol, 0.88f), gripRot); // textured side
        b.polymer({0.0f, -0.081f, -0.052f}, {0.024f, 0.010f, 0.009f}, gripCol, gripRot); // A2 finger nub
        b.polymer({0.0f, -0.144f, -0.095f}, {0.033f, 0.008f, 0.046f}, b.tone(gripCol, 0.84f), gripRot); // heel
    } else {
        // Shared grip attachments docked via offsetBox
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, scar_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    // Polymer trigger guard loop + trigger + ambidextrous safety selector
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    b.polymer({0.0f, -0.076f, -0.016f}, {0.012f, 0.006f, 0.074f}, lowerCol);          // bottom guard bar
    b.polymer({0.0f, -0.056f, 0.021f}, {0.012f, 0.040f, 0.008f}, lowerCol);           // front guard post
    b.polymer({0.0f, -0.056f, -0.052f}, {0.012f, 0.040f, 0.008f}, lowerCol);          // rear guard join into grip
    b.steel({0.0f, -0.049f, -0.015f}, {0.0055f, 0.028f, 0.007f},
            triggerAccent ? triggerAccent : DARK, rotationX(-0.24f));                 // curved trigger
    // Ambidextrous SCAR-H safety selector (0/1/A)
    for (float sx : {-1.0f, 1.0f}) {
        b.cylinderX({sx * 0.0215f, -0.026f, -0.046f}, 0.011f, 0.005f, DARK);
        b.steel({sx * 0.0235f, -0.026f, -0.054f}, {0.0045f, 0.0065f, 0.020f}, DARK, rotationX(-0.22f));
    }
    if (triggerAccent) {
        b.cylinderX({-0.0218f, -0.032f, -0.018f}, 0.010f, 0.005f, triggerAccent);
        b.steel({-0.0224f, -0.032f, -0.004f}, {0.004f, 0.005f, 0.016f}, triggerAccent, Mat4{}, Shape::Box);
    }

    // --- 5. Straight 7.62x51mm magazine (or curved 5.56 STANAG) & ammo ------
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.050f, 0.068f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.025f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const float magBottom = scar_parts::drawScarMagazine(b, t.model(Slot::Magazine), Vec3{}, magCol, ssr, scarL);
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved && t.model(Slot::Magazine) != "drum") {
            if (scarL && t.model(Slot::Magazine) != "dual_mag") {
                b.polymer(Vec3{0.0f, magBottom + 0.030f, 0.082f}, {0.028f, 0.011f, 0.061f}, ammoCol,
                          rotationX(-0.26f));
            } else {
                b.polymer(Vec3{0.0f, magBottom + 0.022f, 0.068f}, {0.0315f, 0.012f, 0.085f}, ammoCol,
                          rotationX(-0.02f));
            }
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, scar_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 6. Stock assembly (UGG boot / SSR / shared stocks / no_stock) ------
    // Receiver rear black hinge endcap (always present, docks to upper + lower)
    const PartBox hingeCap = b.behind(upperMain, {0.043f, 0.088f, 0.014f}, DARK, {0.0f, -0.012f, 0.0f});
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            if (ssr) scar_parts::drawSsrStock(b, hingeCap, stockCol);
            else scar_parts::drawUggBootStock(b, hingeCap, stockCol);
        } else if (stock == "stock_heavy") {
            scar_parts::drawSsrStock(b, hingeCap, stockCol);
        } else if (stock == "no_stock") {
            // Compact rear folding adapter block + bare steel QD sling ring (clean stockless CQC)
            b.steel({0.0f, 0.002f, -0.145f}, {0.038f, 0.068f, 0.016f}, DARK);
            b.cylinderZ({0.0f, 0.004f, -0.156f}, 0.020f, 0.008f, STEEL);
            b.cylinderZ({0.0f, 0.004f, -0.162f}, 0.011f, 0.005f, PIN, InstanceKind::WeaponBare);
        } else {
            // stock_light or stock_assault via shared builder docked cleanly to hingeCap
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, scar_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 7. Blue-grey gas block, barrel variants & muzzle -------------------
    const float gasStart = upperFront - 0.004f;
    // Lower barrel collar + upper gas cylinder housing in signature FN blue-grey steel
    const PartBox gasBlock =
        b.steel({0.0f, 0.012f, gasStart + 0.022f}, {0.030f, 0.030f, 0.044f}, scar_parts::GAS_GREY);
    b.cylinderZ({0.0f, 0.026f, gasStart + 0.028f}, 0.015f, 0.052f, scar_parts::GAS_GREY); // gas regulator tube
    b.steel({0.0f, 0.029f, gasStart + 0.052f}, {0.012f, 0.010f, 0.010f}, DARK);           // gas regulator knob
    b.cylinderZ({0.0f, scar_parts::BORE_Y, gasStart + 0.024f}, 0.025f, 0.048f, scar_parts::GAS_GREY); // barrel collar
    // Front steel sling loop under gas block
    b.cylinderX({0.0f, -0.005f, gasStart + 0.016f}, 0.010f, 0.026f, DARK);

    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = ssr ? 0.110f : (scarL ? 0.038f : 0.046f);
    float barrelThick = ssr ? 0.024f : (scarL ? 0.017f : 0.020f);
    if (barrel == "barrel_short") barrelLen = ssr ? 0.055f : 0.022f;
    else if (barrel == "barrel_carbon") {
        barrelLen = ssr ? 0.080f : 0.040f;
        barrelThick = 0.023f;
    } else if (barrel == "barrel_long") barrelLen = ssr ? 0.190f : 0.140f;
    else if (barrel == "barrel_heavy") {
        barrelLen = ssr ? 0.130f : 0.068f;
        barrelThick = 0.029f;
    }
    const float barrelStart = gasBlock.front() - 0.004f;
    const float barrelEnd = barrelStart + barrelLen;
    b.cylinderZ({0.0f, scar_parts::BORE_Y, barrelStart + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : DARK);
    if (barrel == "barrel_heavy") {
        for (int i = 0; i < 3; ++i) {
            const float rz = barrelStart + (0.25f + 0.25f * static_cast<float>(i)) * barrelLen;
            b.cylinderZ({0.0f, scar_parts::BORE_Y, rz}, barrelThick + 0.005f, 0.007f, STEEL);
        }
    } else if (barrel == "barrel_carbon") {
        for (int i = 0; i < 3; ++i) {
            const float rz = barrelStart + (0.25f + 0.25f * static_cast<float>(i)) * barrelLen;
            b.cylinderZ({0.0f, scar_parts::BORE_Y, rz}, barrelThick + 0.0025f, 0.004f, BOLT_METAL,
                        InstanceKind::WeaponBare);
        }
    }

    const std::string& muzzle = t.model(Slot::Muzzle);
    const float muzzleFront =
        muzzle.empty() ? scar_parts::drawScarFlashHider(b, barrelEnd) : drawMuzzle(b, muzzle, barrelEnd);
    model.muzzle = {0.0f, scar_parts::BORE_Y, muzzleFront};

    // --- 8. Folding hooded front sight & flip-up rear diopter (or optic) ----
    const std::string& optic = t.model(Slot::Optic);
    const float frontSightZ = gasStart + 0.017f;
    const float rearSightZ = -0.104f;
    model.sightHeight = scar_parts::SIGHT_LINE;
    if (optic.empty()) {
        // Rear flip-up diopter sight (open aperture centered at SIGHT_LINE = 0.095f)
        b.steel({0.0f, topRail.top() + 0.005f, rearSightZ}, {0.026f, 0.011f, 0.032f}, DARK); // rail clamp
        b.cylinderX({0.0165f, topRail.top() + 0.008f, rearSightZ}, 0.009f, 0.006f, PIN,
                    InstanceKind::WeaponBare); // windage dial
        b.steel({0.0f, topRail.top() + 0.017f, rearSightZ - 0.003f}, {0.016f, 0.016f, 0.012f}, DARK); // folding stalk
        // Open rear diopter protective ears left & right of sight line
        b.steel({-0.0085f, scar_parts::SIGHT_LINE - 0.003f, rearSightZ - 0.003f}, {0.0042f, 0.024f, 0.010f}, DARK);
        b.steel({0.0085f, scar_parts::SIGHT_LINE - 0.003f, rearSightZ - 0.003f}, {0.0042f, 0.024f, 0.010f}, DARK);

        // Tall folding front hooded sight tower on gas block
        b.steel({0.0f, gasBlock.top() + 0.007f, frontSightZ}, {0.022f, 0.015f, 0.022f}, DARK); // gas-block hinge base
        b.cylinderX({0.0f, gasBlock.top() + 0.010f, frontSightZ}, 0.009f, 0.025f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, 0.058f, frontSightZ}, {0.014f, 0.044f, 0.015f}, DARK); // upright sight stalk
        // Circular/octagonal protective sight hood around front post (clear view in ADS!)
        b.steel({0.0f, 0.081f, frontSightZ}, {0.020f, 0.0045f, 0.014f}, DARK, Mat4{}, Shape::Box); // hood floor
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0092f, 0.095f, frontSightZ}, {0.0032f, 0.024f, 0.014f}, DARK, Mat4{}, Shape::Box);
            b.steel({sx * 0.0065f, 0.107f, frontSightZ}, {0.0032f, 0.0075f, 0.014f}, DARK,
                    rotationZ(sx * 0.25f * PI), Shape::Box);
        }
        b.steel({0.0f, 0.110f, frontSightZ}, {0.011f, 0.0035f, 0.014f}, DARK, Mat4{}, Shape::Box); // hood top arch
        // Fine central front post + glowing white/tritium tip at exact SIGHT_LINE
        b.steel({0.0f, 0.088f, frontSightZ}, {0.0026f, 0.013f, 0.0045f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, scar_parts::SIGHT_LINE, frontSightZ}, {0.0024f, 0.0024f, 0.0040f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    } else {
        // Fold both front & rear iron sights flat so optics have a 100% unobstructed sight picture!
        b.steel({0.0f, topRail.top() + 0.005f, rearSightZ}, {0.024f, 0.010f, 0.036f}, DARK);
        b.steel({0.0f, gasBlock.top() + 0.006f, frontSightZ - 0.010f}, {0.020f, 0.012f, 0.038f}, DARK);

        WeaponBuilder ob{model};
        ob.base = offsetBox(M4_OPTIC, scar_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (scar_parts::OPTIC.y - M4_OPTIC.y);
    }

    // --- 9. Underbarrel, side rail & charm ----------------------------------
    const Vec3 ubAnchor = ssr ? (scar_parts::UNDERBARREL + Vec3{0.0f, 0.0f, 0.055f}) : scar_parts::UNDERBARREL;
    Vec3 leftHand = ubAnchor + Vec3{0.0f, -0.004f, 0.0f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, ubAnchor);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        const Vec3 m4Hand = drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, lowerCol);
        leftHand = transformPoint(ubBuilder.base, m4Hand);
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        const Vec3 sideAnchor = ssr ? (scar_parts::SIDE + Vec3{0.0f, 0.0f, 0.085f}) : scar_parts::SIDE;
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, sideAnchor);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, scar_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 10. First-person hands & forearms ----------------------------------
    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.014f, std::max(magBottom + 0.036f, -0.155f), 0.068f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 chTarget = chargingHandlePos + Vec3{-0.015f, -0.008f, -0.010f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.13f * drop, -0.12f * drop};
        }
        drawLongGunHands(b, {0.004f, -0.088f, -0.075f}, hand);
    }
}

Vec3 slotAnchorScarH(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.115f, 0.00f};
    case Slot::Muzzle: return {0.0f, 0.010f, 0.48f};
    case Slot::Barrel: return {0.0f, 0.042f, 0.39f};
    case Slot::Underbarrel: return {0.0f, -0.068f, 0.232f};
    case Slot::Magazine: return {0.0f, -0.105f, 0.068f};
    case Slot::Ammo: return {0.0f, -0.165f, 0.072f};
    case Slot::Stock: return {0.0f, -0.005f, -0.24f};
    case Slot::Grip: return {0.0f, -0.120f, -0.078f};
    case Slot::SideRail: return {-0.036f, 0.012f, 0.268f};
    case Slot::Trigger: return {0.0f, -0.056f, -0.015f};
    case Slot::ConversionKit: return {0.0f, 0.030f, 0.20f};
    case Slot::Cosmetic: return {0.0f, 0.012f, 0.15f};
    case Slot::Charm: return scar_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
