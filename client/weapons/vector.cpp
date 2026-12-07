#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 14. KRISS Vector: unmistakable deep dropped, rear-angled Super-V receiver,
//     long angled stick magazine, large closed grip/trigger-guard bridge,
//     angled skeleton folding stock, full-length top rail, short front
//     underbarrel rail & short threaded barrel
// ---------------------------------------------------------------------------

namespace vector_parts {
const float BARREL_Y = -0.012f, BARREL_START = 0.230f; // low-bore barrel axis (Super-V system)
const Vec3 OPTIC{0.0f, 0.061f, 0.030f};
const Vec3 UNDERBARREL{0.0f, -0.037f, 0.186f};
const Vec3 SIDE{-0.027f, 0.010f, 0.186f};
const Vec3 STOCK{0.0f, 0.028f, -0.108f};
const Vec3 GRIP{0.0f, -0.030f, -0.072f};
const Vec3 TRIGGER{0.0f, 0.002f, -0.024f};
const Vec3 BADGE{-0.024f, -0.018f, 0.092f};
const Vec3 CHARM{-0.021f, 0.036f, -0.096f};
} // namespace vector_parts

void buildVector(const EquippedParts& parts, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = parts.model(Slot::Cosmetic);
    const bool camo = cosmetic == "camo";
    unsigned int polymer = 0x22252A, receiver = 0x191B1F;
    if (camo) {
        polymer = parts.colorOf(Slot::Cosmetic, POLYMER);
        receiver = darken(polymer, 0.72f);
        b.applyCamo(polymer, receiver, parts.pattern());
    }
    const unsigned int polymerLight = camo ? b.tone(polymer, 0.88f) : 0x2B2F37;
    const unsigned int seam = camo ? BLACK : 0x111316;
    const std::string& conv = parts.model(Slot::ConversionKit);
    const bool caliber = conv == "caliber";
    const bool hyperBurst = conv == "vector_burst";

    // Helper: recessed KRISS receiver pins / hollow rivets
    auto receiverPin = [&](float y, float z, float outerD, float innerD, bool hollow) {
        b.cylinderX({0.0f, y, z}, outerD, 0.0442f, seam, InstanceKind::Normal);
        b.cylinderX({0.0f, y, z}, innerD, 0.0454f, hollow ? BOLT_METAL : PIN, InstanceKind::WeaponBare);
        if (hollow) {
            b.cylinderX({0.0f, y, z}, innerD * 0.48f, 0.0462f, BLACK, InstanceKind::Normal);
        }
    };

    // --- 1) Slim continuous upper receiver & front barrel block --------------
    // Rear slim upper over grip & trigger (z = -0.106 .. +0.014)
    b.polymer({0.0f, 0.0385f, -0.046f}, {0.042f, 0.033f, 0.120f}, polymer);
    // Middle upper with fire-selector markings & ejection port (z = +0.010 .. +0.130)
    b.polymer({0.0f, 0.0335f, 0.070f}, {0.043f, 0.043f, 0.120f}, polymer);
    // Front barrel/handguard block (z = +0.126 .. +0.230, deep below barrel axis)
    b.polymer({0.0f, 0.0135f, 0.178f}, {0.043f, 0.083f, 0.104f}, polymer);
    // Fine side parting seam between upper & lower receiver
    b.part({0.0f, 0.012f, 0.120f}, {0.0440f, 0.0018f, 0.216f}, seam, Mat4{}, InstanceKind::Normal);

    // Full-length Picatinny top rail with sharp slots (-0.102 .. +0.226)
    b.steel({0.0f, 0.0575f, 0.062f}, {0.023f, 0.0065f, 0.328f}, DARK);
    for (float z = -0.096f; z <= 0.221f; z += 0.0125f) {
        b.steel({0.0f, 0.0616f, z}, {0.020f, 0.0032f, 0.0065f}, 0x2B2F36, Mat4{}, Shape::Box);
    }

    // Short lower Picatinny rail directly ahead of magazine well under front block
    b.steel({0.0f, -0.0315f, 0.181f}, {0.023f, 0.0075f, 0.086f}, DARK);
    for (float z = 0.143f; z <= 0.219f; z += 0.0125f) {
        b.steel({0.0f, -0.0362f, z}, {0.020f, 0.0030f, 0.0062f}, 0x2B2F36, Mat4{}, Shape::Box);
    }

    // Right-side (+X) ejection port with recessed frame & reciprocating bolt
    model.ejectionPort = {0.026f, 0.031f, 0.093f};
    b.polymer({0.0218f, 0.031f, 0.093f}, {0.0024f, 0.032f, 0.054f}, receiver, Mat4{}, Shape::Box);
    b.part({0.0222f, 0.031f, 0.093f}, {0.0026f, 0.026f, 0.048f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0226f, 0.031f, 0.100f - 0.028f * pose.bolt}, {0.0022f, 0.020f, 0.026f}, BOLT_METAL, Mat4{},
           Shape::Box);

    // Ambidextrous safety/fire-selector levers & characteristic RED fire-mode markings
    for (float side : {-1.0f, 1.0f}) {
        // Rear safety lever above grip
        b.cylinderX({side * 0.0215f, 0.039f, -0.072f}, 0.0085f, 0.0035f, DARK);
        b.steel({side * 0.0228f, 0.039f, -0.062f}, {0.0032f, 0.0052f, 0.020f}, DARK);
        // Front fire-selector lever behind ejection port
        b.cylinderX({side * 0.0220f, 0.040f, 0.044f}, 0.0088f, 0.0036f, DARK);
        b.steel({side * 0.0230f, 0.040f, 0.035f}, {0.0034f, 0.0050f, 0.018f}, DARK);
        // Fine red fire-mode dots/bars (semi / burst / full-auto)
        b.part({side * 0.0220f, 0.030f, 0.024f}, {0.0014f, 0.0022f, 0.0036f}, 0xDC2E24, Mat4{}, InstanceKind::Normal);
        b.part({side * 0.0220f, 0.030f, 0.030f}, {0.0014f, 0.0022f, 0.0036f}, 0xDC2E24, Mat4{}, InstanceKind::Normal);
        for (int d = 0; d < 3; ++d) {
            b.part({side * 0.0220f, 0.022f, 0.034f + 0.0052f * static_cast<float>(d)}, {0.0014f, 0.0022f, 0.0036f},
                   0xDC2E24, Mat4{}, InstanceKind::Normal);
        }
        b.part({side * 0.0220f, 0.022f, 0.050f}, {0.0014f, 0.0020f, 0.0020f}, 0xD8DCE0, Mat4{}, InstanceKind::Normal);
    }

    // Left-side folding charging handle in guide track (-X); unfolds smoothly during empty rack
    b.part({-0.0220f, 0.020f, 0.114f}, {0.0018f, 0.0085f, 0.068f}, BLACK, Mat4{}, InstanceKind::Normal);
    const Vec3 chargingHandle{-0.0285f, 0.020f, 0.136f - 0.048f * pose.chargingHandle};
    const float unfold = std::clamp(pose.handAux, 0.0f, 1.0f);
    if (unfold > 0.001f) {
        const Vec3 chHinge{-0.023f, 0.020f, chargingHandle.z + 0.012f};
        b.setBasis(translation(chHinge) * rotationY(0.55f * unfold) * translation(-chHinge));
    }
    b.steel(chargingHandle, {0.012f, 0.0085f, 0.028f}, DARK);
    b.cylinderY(chargingHandle + Vec3{-0.004f, 0.0f, 0.010f}, 0.0065f, 0.010f, STEEL);
    if (unfold > 0.001f) b.resetBasis();

    // --- 2) Iconic deep, sharply angled Super-V receiver block ---------------
    // Exact parallelogram with ~23 deg slope on front & rear edges and nearly horizontal bottom edge:
    //   Core (z = +0.012 .. +0.088) + Rear wedge (-0.040 .. +0.012) + Front wedge (+0.088 .. +0.140).
    b.polymer({0.0f, -0.046f, 0.050f}, {0.043f, 0.124f, 0.078f}, polymer, Mat4{}, Shape::Box);
    b.wedge({0.0f, -0.046f, -0.014f}, {0.043f, 0.124f, 0.053f}, polymer, Mat4{}, InstanceKind::WeaponPolymer);
    b.wedge({0.0f, -0.047f, 0.114f}, {0.043f, 0.126f, 0.053f}, polymer, rotationX(PI), InstanceKind::WeaponPolymer);
    // Smooth curved transition between front block bottom & angled magwell
    b.cylinderX({0.0f, -0.027f, 0.132f}, 0.018f, 0.0425f, polymer, InstanceKind::WeaponPolymer);
    // Flared magwell collar at bottom
    const float magAngle = 0.39f;
    const Mat4 magTilt = rotationX(magAngle);
    b.polymer({0.0f, -0.108f, 0.064f}, {0.045f, 0.011f, 0.056f}, receiver);
    // Grip serrations along angled front edge of magwell (flush with wedge face)
    for (int i = 0; i < 8; ++i) {
        const float f = static_cast<float>(i) / 7.0f;
        b.polymer({0.0f, -0.036f - 0.068f * f, 0.1180f - 0.0280f * f}, {0.034f, 0.0038f, 0.0032f}, seam, magTilt,
                  Shape::Box);
    }

    // Typical side details on the Super-V receiver (both sides):
    //  a) Triangular KRISS emblem in receiver center
    //  b) Long angled magwell relief panel at front
    //  c) Small angled nameplate panel at lower rear
    //  d) Square bolt catch / mag release button
    for (float side : {-1.0f, 1.0f}) {
        const float sx = side * 0.0218f;
        const float sxDeep = side * 0.0216f;
        // Triangular KRISS emblem (downward-pointing triangle + inner V)
        b.polymer({sx, -0.025f, 0.037f}, {0.0018f, 0.0038f, 0.028f}, seam, Mat4{}, Shape::Box);
        b.strut({sx, -0.025f, 0.024f}, {sx, -0.054f, 0.034f}, 0.0018f, 0.0038f, seam, InstanceKind::WeaponPolymer);
        b.strut({sx, -0.025f, 0.050f}, {sx, -0.054f, 0.034f}, 0.0018f, 0.0038f, seam, InstanceKind::WeaponPolymer);
        b.polymer({sxDeep, -0.034f, 0.037f}, {0.0015f, 0.0024f, 0.015f}, polymerLight, Mat4{}, Shape::Box);
        b.strut({sxDeep, -0.034f, 0.030f}, {sxDeep, -0.047f, 0.035f}, 0.0015f, 0.0024f, polymerLight,
                InstanceKind::WeaponPolymer);
        b.strut({sxDeep, -0.034f, 0.044f}, {sxDeep, -0.047f, 0.035f}, 0.0015f, 0.0024f, polymerLight,
                InstanceKind::WeaponPolymer);

        // Angled narrow relief panel on magwell
        b.polymer({sx, -0.068f, 0.079f}, {0.0022f, 0.062f, 0.018f}, seam, magTilt, Shape::Box);
        b.polymer({side * 0.0222f, -0.068f, 0.079f}, {0.0020f, 0.056f, 0.013f}, polymerLight, magTilt,
                  Shape::Bevel);
        // Small angled embossed panel at lower rear of Super-V block
        b.polymer({sx, -0.074f, -0.006f}, {0.0018f, 0.036f, 0.011f}, seam, magTilt, Shape::Box);
        b.polymer({side * 0.0221f, -0.074f, -0.006f}, {0.0016f, 0.031f, 0.0075f}, polymerLight, magTilt,
                  Shape::Box);
        // Square bolt catch / mag release
        b.steel({side * 0.0228f, -0.011f, 0.070f}, {0.0038f, 0.010f, 0.010f}, DARK);
    }

    // Characteristic round receiver screws & hollow pins
    receiverPin(0.032f, 0.150f, 0.0125f, 0.0052f, false); // front top
    receiverPin(-0.005f, 0.150f, 0.0130f, 0.0068f, true); // front mid-lower (silver hollow ring)
    receiverPin(-0.008f, 0.204f, 0.0130f, 0.0068f, true); // frontmost (silver hollow ring)
    receiverPin(-0.018f, 0.122f, 0.0110f, 0.0048f, false); // magwell throat
    receiverPin(-0.044f, 0.056f, 0.0118f, 0.0052f, false); // Super-V center
    receiverPin(-0.098f, 0.016f, 0.0120f, 0.0054f, false); // Super-V lower mid
    receiverPin(-0.096f, -0.038f, 0.0125f, 0.0058f, false); // Super-V lower rear corner
    receiverPin(0.034f, 0.008f, 0.0115f, 0.0050f, false);  // upper receiver above trigger

    if (caliber) {
        b.steel({0.0f, -0.042f, 0.056f}, {0.0476f, 0.016f, 0.088f}, BRONZE, magTilt);
    } else if (hyperBurst) {
        // SDP 2-Round Hyper-Burst selector housing & competition receiver collar
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * 0.0235f, 0.036f, 0.040f}, {0.0055f, 0.022f, 0.038f}, STEEL);
            b.steel({side * 0.0258f, 0.040f, 0.036f}, {0.0035f, 0.0075f, 0.022f}, YELLOW); // competition burst paddle
            // Twin amber hyper-burst indicator bars
            b.part({side * 0.0265f, 0.029f, 0.036f}, {0.0014f, 0.0035f, 0.0040f}, YELLOW, Mat4{}, InstanceKind::Emissive);
            b.part({side * 0.0265f, 0.029f, 0.044f}, {0.0014f, 0.0035f, 0.0040f}, YELLOW, Mat4{}, InstanceKind::Emissive);
        }
        // Machined lower Super-V stabilizer plate
        b.steel({0.0f, -0.042f, 0.056f}, {0.0468f, 0.014f, 0.082f}, STEEL, magTilt);
    }

    // --- 3) Low-mounted, ergonomically angled pistol grip & large bridge ------
    const Mat4 gripTilt = rotationX(0.38f);
    const std::string& grip = parts.model(Slot::Grip);
    const bool ergoGrip = grip == "grip_ergonomic";
    const bool controlGrip = grip == "grip_control";
    b.polymer({0.0f, -0.021f, -0.071f},
              {controlGrip ? 0.040f : (ergoGrip ? 0.039f : 0.034f), 0.106f,
               controlGrip ? 0.049f : (ergoGrip ? 0.048f : 0.043f)},
              controlGrip ? RUBBER : polymer, gripTilt);
    // Fine dark grip texture panels on sides & rear
    b.polymer({0.0f, -0.028f, -0.073f},
              {controlGrip ? 0.0430f : (ergoGrip ? 0.0415f : 0.0365f), 0.068f, 0.030f},
              controlGrip ? 0x282C33 : (camo ? b.tone(polymer, 0.80f) : RUBBER), gripTilt);
    b.polymer({0.0f, -0.068f, -0.090f}, {controlGrip ? 0.041f : 0.036f, 0.010f, controlGrip ? 0.051f : 0.045f},
              controlGrip ? DARK : RUBBER, gripTilt); // grip base
    if (grip == "grip_tape") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.006f - 0.022f * static_cast<float>(i), -0.064f - 0.0085f * static_cast<float>(i)},
                      {0.0385f, 0.011f, 0.0485f}, 0x8F7F5E, gripTilt);
        }
        b.polymer({-0.0218f, 0.026f, -0.072f}, {0.005f, 0.016f, 0.038f}, 0x8F7F5E);
    } else if (grip == "grip_quick_ads") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.006f - 0.022f * static_cast<float>(i), -0.064f - 0.0085f * static_cast<float>(i)},
                      {0.0388f, 0.009f, 0.0485f}, 0xC83A28, gripTilt);
        }
        b.polymer({-0.0218f, 0.026f, -0.072f}, {0.005f, 0.015f, 0.038f}, 0xC83A28);
    } else if (controlGrip) {
        // Pronounced front finger grooves + dark rubber thumb pad on upper left receiver (visible in 1st-person!)
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.005f - 0.021f * f, -0.044f - 0.0084f * f}, {0.034f, 0.0085f, 0.009f}, DARK, gripTilt);
        }
        b.polymer({-0.0218f, 0.026f, -0.072f}, {0.0052f, 0.019f, 0.042f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0245f, 0.026f, -0.083f + 0.011f * static_cast<float>(i)}, {0.0016f, 0.013f, 0.0038f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // Large closed handguard/trigger-guard bridge from grip base forward to Super-V receiver
    b.cylinderX({0.0f, -0.068f, -0.088f}, 0.015f, 0.032f, polymer, InstanceKind::WeaponPolymer);
    b.strut({0.0f, -0.068f, -0.088f}, {0.0f, -0.100f, -0.036f}, 0.030f, 0.014f, polymer,
            InstanceKind::WeaponPolymer);
    b.cylinderX({0.0f, -0.098f, -0.040f}, 0.018f, 0.038f, polymer, InstanceKind::WeaponPolymer);
    // Inner trigger guard & curved trigger directly under upper receiver (both ends deeply embedded)
    b.strut({0.0f, -0.008f, -0.058f}, {0.0f, -0.022f, -0.022f}, 0.014f, 0.006f, polymer,
            InstanceKind::WeaponPolymer);
    b.strut({0.0f, -0.022f, -0.022f}, {0.0f, -0.010f, 0.010f}, 0.014f, 0.006f, polymer,
            InstanceKind::WeaponPolymer);
    b.cylinderX({0.0f, -0.022f, -0.022f}, 0.0065f, 0.014f, polymer, InstanceKind::WeaponPolymer);
    const unsigned int triggerAccent = triggerAccentColor(parts.model(Slot::Trigger));
    b.steel({0.0f, 0.010f, -0.024f}, {0.006f, 0.028f, 0.007f}, triggerAccent ? triggerAccent : DARK, rotationX(-0.24f));
    if (triggerAccent) {
        b.cylinderX({-0.0222f, 0.028f, -0.024f}, 0.010f, 0.0035f, triggerAccent);
    }

    // --- 4) Short low-bore barrel with muzzle threads (aligned with Super-V) -
    const std::string& barrel = parts.model(Slot::Barrel);
    float barrelLen = 0.024f, barrelThick = 0.0175f;
    if (barrel == "barrel_short") barrelLen = 0.010f;
    else if (barrel == "barrel_carbon") barrelLen = 0.044f;
    else if (barrel == "barrel_long") barrelLen = 0.185f;
    else if (barrel == "barrel_heavy") {
        barrelLen = 0.040f;
        barrelThick = 0.025f;
    }
    const float barrelEnd = vector_parts::BARREL_START + barrelLen;
    b.cylinderZ({0.0f, vector_parts::BARREL_Y, vector_parts::BARREL_START + 0.5f * barrelLen}, barrelThick,
                barrelLen + 0.004f, DARK);
    if (barrel == "barrel_long") {
        // Squared KRISS CRB barrel shroud
        b.steel({0.0f, vector_parts::BARREL_Y, vector_parts::BARREL_START + 0.084f}, {0.034f, 0.034f, 0.156f},
                receiver);
    } else if (barrel == "barrel_carbon") {
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, vector_parts::BARREL_START + 0.022f}, barrelThick + 0.003f,
                    0.032f, 0x262930);
    }
    const std::string& muzzle = parts.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        if (hyperBurst) {
            // Compact competition barrel lock collar behind equipped muzzle
            b.steel({0.0f, vector_parts::BARREL_Y, vector_parts::BARREL_START + 0.007f}, {0.028f, 0.026f, 0.014f},
                    STEEL);
        }
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, vector_parts::BARREL_Y, barrelEnd}));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else if (hyperBurst) {
        // Twin-port competition muzzle brake (machined angular block with dual expansion chambers)
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.004f}, 0.024f, 0.010f, STEEL);
        b.steel({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.032f}, {0.030f, 0.028f, 0.052f}, DARK);
        // Twin lateral blast baffles + top anti-climb gas vents
        b.part({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.021f}, {0.0315f, 0.012f, 0.011f}, BLACK, Mat4{},
               InstanceKind::Normal);
        b.part({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.041f}, {0.0315f, 0.012f, 0.011f}, BLACK, Mat4{},
               InstanceKind::Normal);
        b.part({0.0f, vector_parts::BARREL_Y + 0.0144f, barrelEnd + 0.021f}, {0.012f, 0.002f, 0.009f}, BLACK, Mat4{},
               InstanceKind::Normal);
        b.part({0.0f, vector_parts::BARREL_Y + 0.0144f, barrelEnd + 0.041f}, {0.012f, 0.002f, 0.009f}, BLACK, Mat4{},
               InstanceKind::Normal);
        b.steel({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.031f}, {0.032f, 0.026f, 0.006f}, STEEL); // mid baffle rib
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.0585f}, 0.012f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, vector_parts::BARREL_Y, barrelEnd + 0.061f};
    } else {
        // Characteristic short KRISS Vector muzzle with knurled thread protector
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.002f}, barrelThick + 0.0025f, 0.005f, STEEL);
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.012f}, 0.0220f, 0.017f, 0x1A1C20);
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.008f}, 0.0226f, 0.0024f, seam, InstanceKind::Normal);
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.015f}, 0.0226f, 0.0024f, seam, InstanceKind::Normal);
        b.cylinderZ({0.0f, vector_parts::BARREL_Y, barrelEnd + 0.021f}, 0.0115f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, vector_parts::BARREL_Y, barrelEnd + 0.024f};
    }

    // --- 5) Distinctive angled KRISS folding/skeleton stock ------------------
    if (pose.stockVisible) {
        const std::string& stock = parts.model(Slot::Stock);
        if (stock.empty()) {
            // Folding hinge block flush at rear of upper receiver
            b.polymer({0.0f, 0.039f, -0.114f}, {0.038f, 0.034f, 0.020f}, polymer);
            b.cylinderY({0.0f, 0.039f, -0.123f}, 0.015f, 0.036f, DARK);
            b.cylinderY({0.0f, 0.039f, -0.123f}, 0.007f, 0.040f, PIN, InstanceKind::WeaponBare);

            // Slightly angled horizontal skeleton neck from upper receiver to the bend
            b.strut({0.0f, 0.045f, -0.122f}, {0.0f, 0.040f, -0.158f}, 0.024f, 0.011f, polymer,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.040f, -0.156f}, {0.0f, 0.040f, -0.226f}, 0.024f, 0.011f, polymer,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.024f, -0.122f}, {0.0f, 0.024f, -0.184f}, 0.022f, 0.009f, polymer,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.024f, -0.184f}, {0.0f, 0.035f, -0.225f}, 0.022f, 0.009f, polymer,
                    InstanceKind::WeaponPolymer);
            // Diagonal center web in neck + firmly attached sling loop underneath (zero air gap)
            b.strut({0.0f, 0.040f, -0.168f}, {0.0f, 0.025f, -0.150f}, 0.018f, 0.007f, polymer,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.024f, -0.160f}, {0.0f, 0.017f, -0.164f}, 0.014f, 0.0045f, DARK);
            b.strut({0.0f, 0.017f, -0.164f}, {0.0f, 0.017f, -0.180f}, 0.014f, 0.0045f, DARK);
            b.strut({0.0f, 0.017f, -0.180f}, {0.0f, 0.024f, -0.184f}, 0.014f, 0.0045f, DARK);

            // Sharp bend downward/rearward into triangular skeleton buttstock
            b.cylinderX({0.0f, 0.037f, -0.225f}, 0.014f, 0.025f, polymer, InstanceKind::WeaponPolymer);
            // Steep front shoulder strut from bend to lower buttpad corner (clean round corners)
            b.strut({0.0f, 0.037f, -0.225f}, {0.0f, 0.004f, -0.242f}, 0.026f, 0.014f, polymer,
                    InstanceKind::WeaponPolymer);
            b.cylinderX({0.0f, 0.004f, -0.242f}, 0.0145f, 0.026f, polymer, InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.004f, -0.242f}, {0.0f, -0.074f, -0.272f}, 0.026f, 0.014f, polymer,
                    InstanceKind::WeaponPolymer);
            b.cylinderX({0.0f, -0.074f, -0.272f}, 0.0155f, 0.028f, polymer, InstanceKind::WeaponPolymer);
            // Upper & lower frame struts of open shoulder triangle
            b.strut({0.0f, 0.005f, -0.240f}, {0.0f, 0.007f, -0.304f}, 0.028f, 0.015f, polymer,
                    InstanceKind::WeaponPolymer);
            b.cylinderX({0.0f, 0.007f, -0.302f}, 0.015f, 0.029f, polymer, InstanceKind::WeaponPolymer);
            b.strut({0.0f, -0.074f, -0.270f}, {0.0f, -0.080f, -0.310f}, 0.030f, 0.016f, polymer,
                    InstanceKind::WeaponPolymer);
            b.cylinderX({0.0f, -0.080f, -0.308f}, 0.016f, 0.030f, polymer, InstanceKind::WeaponPolymer);
            // Rear frame support directly ahead of buttpad + two fine silver pins flush in frame
            b.strut({0.0f, 0.007f, -0.300f}, {0.0f, -0.080f, -0.308f}, 0.030f, 0.014f, polymer,
                    InstanceKind::WeaponPolymer);
            b.cylinderX({0.0f, -0.002f, -0.301f}, 0.0052f, 0.0315f, PIN, InstanceKind::WeaponBare);
            b.cylinderX({0.0f, -0.068f, -0.307f}, 0.0052f, 0.0315f, PIN, InstanceKind::WeaponBare);

            // Ribbed rubber buttpad at rear (slightly angled)
            const Mat4 padTilt = rotationX(0.10f);
            b.polymer({0.0f, -0.036f, -0.314f}, {0.035f, 0.102f, 0.018f}, RUBBER, padTilt);
            for (int i = 0; i < 6; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.078f + 0.0165f * f, -0.324f + 0.0016f * f}, {0.031f, 0.0055f, 0.0045f}, BLACK,
                          padTilt, Shape::Box);
            }
        } else {
            b.setBasis(offsetBox(M4_STOCK, vector_parts::STOCK));
            drawStock(b, stock, polymer);
            b.resetBasis();
        }
    }

    // --- 6) Optic or compact KRISS flip-up sights ----------------------------
    const std::string& optic = parts.model(Slot::Optic);
    if (optic.empty()) {
        // Rear flip-up sight (base + protective ears + aperture)
        b.steel({0.0f, 0.0645f, -0.072f}, {0.024f, 0.0065f, 0.026f}, DARK);
        b.cylinderX({0.0f, 0.065f, -0.078f}, 0.006f, 0.027f, PIN, InstanceKind::WeaponBare);
        b.steel({-0.0085f, 0.0745f, -0.068f}, {0.0042f, 0.0145f, 0.009f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0085f, 0.0745f, -0.068f}, {0.0042f, 0.0145f, 0.009f}, DARK, Mat4{}, Shape::Box);
        b.part({-0.0085f, 0.0765f, -0.0728f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        b.part({0.0085f, 0.0765f, -0.0728f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        // Front flip-up sight (base + protective wings + illuminated post)
        b.steel({0.0f, 0.0645f, 0.198f}, {0.024f, 0.0065f, 0.026f}, DARK);
        b.cylinderX({0.0f, 0.065f, 0.204f}, 0.006f, 0.027f, PIN, InstanceKind::WeaponBare);
        b.steel({-0.0082f, 0.0735f, 0.196f}, {0.0032f, 0.013f, 0.007f}, DARK, rotationZ(-0.12f), Shape::Box);
        b.steel({0.0082f, 0.0735f, 0.196f}, {0.0032f, 0.013f, 0.007f}, DARK, rotationZ(0.12f), Shape::Box);
        b.steel({0.0f, 0.0730f, 0.196f}, {0.0028f, 0.012f, 0.005f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, 0.0780f, 0.1930f}, {0.0025f, 0.0025f, 0.0016f}, 0x52FF84, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = 0.078f;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, vector_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 7) Long angled Vector stick magazine (flush out of magwell) --------
    const float drop = pose.magDrop;
    const Vec3 magDir{0.0f, -std::cos(magAngle), -std::sin(magAngle)};
    const Vec3 magExit{0.0f, -0.104f, 0.066f};
    const Vec3 offset = magDir * (0.22f * drop);
    const std::string& mag = parts.model(Slot::Magazine);
    if (!pose.magRemoved) {
        if (mag == "drum") {
            const Vec3 tower = magExit + magDir * 0.028f + offset;
            const Vec3 drum = magExit + magDir * 0.088f + offset;
            b.polymer(tower, {0.025f, 0.066f, 0.036f}, DARK, magTilt);
            b.cylinderZ(drum, 0.104f, 0.056f, DARK);
            b.cylinderZ(drum, 0.074f, 0.062f, STEEL);
            b.cylinderZ(drum, 0.024f, 0.066f, PIN, InstanceKind::WeaponBare);
        } else if (mag == "dual_mag") {
            const float h = 0.158f;
            const Vec3 mid = magExit + magDir * (0.5f * h - 0.010f) + offset;
            const Vec3 base = magExit + magDir * (h - 0.008f) + offset;
            b.polymer(mid + Vec3{-0.0155f, 0.0f, 0.0f}, {0.024f, h, 0.036f}, DARK, magTilt);
            b.polymer(mid + Vec3{0.0155f, -0.008f, -0.003f}, {0.024f, h, 0.036f}, STEEL, magTilt);
            b.polymer(base + Vec3{-0.0155f, 0.0f, 0.0f}, {0.028f, 0.012f, 0.041f}, RUBBER, magTilt);
            b.polymer(base + Vec3{0.0155f, -0.008f, -0.003f}, {0.028f, 0.012f, 0.041f}, RUBBER, magTilt);
            b.polymer(mid, {0.060f, 0.022f, 0.042f}, 0x5A5C45, magTilt);
        } else {
            const bool extended = mag == "mag_extended";
            const bool compact = mag == "mag_compact";
            const bool fastMag = mag == "mag_fast";
            const float h = extended ? 0.218f : (compact ? 0.092f : 0.165f);
            const Vec3 mid = magExit + magDir * (0.5f * h - 0.010f) + offset;
            const Vec3 base = magExit + magDir * (h - 0.006f) + offset;
            b.polymer(mid, {0.0245f, h, 0.0365f}, DARK, magTilt);
            // Subtle front grip ribs on mag body & baseplate with side cutout
            b.polymer(mid + Vec3{0.0f, -0.004f, 0.0185f}, {0.018f, h - 0.024f, 0.0022f}, 0x16181C, magTilt,
                      Shape::Box);
            if (fastMag) {
                // Flared rubberized fast-reload bumper + sculpted accent Ranger pull loop
                constexpr unsigned int LOOP_ACCENT = 0xD4682A;
                const Vec3 magFwd{0.0f, -std::sin(magAngle), std::cos(magAngle)};
                b.polymer(base, {0.034f, 0.017f, 0.048f}, RUBBER, magTilt);
                b.polymer(base + magDir * 0.014f + magFwd * 0.011f, {0.019f, 0.016f, 0.0055f}, LOOP_ACCENT, magTilt);
                b.polymer(base + magDir * 0.014f - magFwd * 0.011f, {0.019f, 0.016f, 0.0055f}, LOOP_ACCENT, magTilt);
                b.polymer(base + magDir * 0.022f, {0.021f, 0.006f, 0.028f}, LOOP_ACCENT, magTilt);
            } else {
                b.polymer(base, {0.0285f, extended ? 0.022f : 0.015f, 0.0415f}, 0x181A1E, magTilt);
                for (float side : {-1.0f, 1.0f}) {
                    b.part(base + Vec3{side * 0.0144f, 0.001f, 0.001f}, {0.0012f, 0.0075f, 0.009f}, BLACK, magTilt,
                           InstanceKind::Normal);
                }
            }
        }
    }
    if (parts.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, vector_parts::BADGE));
        drawAmmoTag(b, parts.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- 8) Underbarrel (on front underrail), side rail, charm & hands -------
    b.setBasis(offsetBox(M4_UNDERBARREL, vector_parts::UNDERBARREL, 0.86f));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, parts.model(Slot::Underbarrel), 0.0f, polymer));
    if (parts.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.046f, 0.162f};
    b.resetBasis();
    const std::string& side = parts.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        // Short left side rail on front block so laser/light sit flush
        b.steel({-0.0235f, 0.010f, 0.186f}, {0.005f, 0.014f, 0.060f}, DARK);
    }
    b.setBasis(offsetBox(M4_SIDE, vector_parts::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (parts.has(Slot::Charm)) {
        drawCharmAt(b, vector_parts::CHARM, parts.model(Slot::Charm), parts.colorOf(Slot::Charm, 0xD4AF37),
                    pose.charmSwing, pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = magExit + magDir * 0.088f + offset + Vec3{-0.014f, 0.0f, 0.0f} +
                                 Vec3{-0.085f, -0.20f, -0.055f} * hPouch;
            const Vec3 chTarget = chargingHandle + Vec3{-0.022f - 0.008f * unfold, -0.004f, -0.008f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + offset * 0.78f;
        }
        drawLongGunHands(b, vector_parts::GRIP + Vec3{0.004f, 0.002f, 0.002f}, hand);
    }
}

Vec3 slotAnchorVector(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.110f, 0.030f};
    case Slot::Muzzle: return {0.0f, vector_parts::BARREL_Y, 0.285f};
    case Slot::Barrel: return {0.0f, 0.012f, 0.248f};
    case Slot::Underbarrel: return {0.0f, -0.068f, 0.186f};
    case Slot::Magazine: return {0.0f, -0.175f, 0.036f};
    case Slot::Ammo: return {-0.032f, -0.018f, 0.092f};
    case Slot::Stock: return {0.0f, 0.010f, -0.255f};
    case Slot::Grip: return {0.0f, -0.055f, -0.078f};
    case Slot::SideRail: return {-0.034f, 0.010f, 0.186f};
    case Slot::Trigger: return {0.0f, -0.005f, -0.024f};
    case Slot::ConversionKit: return {0.0f, -0.042f, 0.056f};
    case Slot::Cosmetic: return {0.0f, 0.018f, 0.090f};
    case Slot::Charm: return vector_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
