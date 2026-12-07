#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 3. Pump Shotgun (Remington 870 Tactical): black tactical fixed stock with
//    integrated ergonomic pistol grip, rounded-rear steel receiver with flush
//    trigger guard, long barrel + full-length magazine tube with extension
//    coupling & front clamp + ribbed pump forend
// ---------------------------------------------------------------------------

namespace shotgun_parts {
const float BARREL_Y = 0.022f, BARREL_START = 0.108f;
const float TUBE_Y = -0.006f;
const Vec3 OPTIC{0.0f, 0.045f, 0.000f};
const Vec3 SIDE{-0.030f, 0.008f, 0.435f};
const Vec3 STOCK{0.0f, -0.008f, -0.108f};
const Vec3 GRIP{0.0f, -0.068f, -0.118f};
const Vec3 AMMO_TAG{-0.0205f, -0.006f, 0.042f};
const Vec3 CHARM{-0.019f, 0.000f, -0.088f};
} // namespace shotgun_parts

void buildShotgun(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    unsigned int plastic = 0x202226, receiver = 0x2B2F35;
    if (camoed) {
        plastic = t.colorOf(Slot::Cosmetic, POLYMER);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const unsigned int barrelColor = camoed ? b.tone(receiver, 0.85f) : 0x262A30;
    const unsigned int ribColor = camoed ? b.tone(plastic, 0.82f) : 0x17191D;
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool semiAuto = conv == "semi_auto";
    const bool slugKit = conv == "r870_slug";
    const float pump = pose.pumpRatio;

    // --- 1) Signature rounded-rear Remington 870 steel receiver ------------
    b.steel({0.0f, -0.002f, 0.004f}, {0.038f, 0.046f, 0.216f}, receiver);
    b.steel({0.0f, 0.022f, 0.022f}, {0.034f, 0.024f, 0.178f}, receiver);
    b.cylinderZ({0.0f, 0.020f, 0.022f}, 0.0376f, 0.176f, receiver);
    b.cylinderX({0.0f, 0.019f, -0.066f}, 0.0376f, 0.0374f, receiver, InstanceKind::WeaponSteel);
    b.wedge({0.0f, 0.004f, -0.095f}, {0.0365f, 0.042f, 0.042f}, receiver, Mat4{}, InstanceKind::WeaponSteel);
    // Flush barrel & magazine tube sockets on receiver face
    b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, 0.114f}, 0.0295f, 0.018f, barrelColor);
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, 0.114f}, 0.0285f, 0.018f, barrelColor);

    // Oval right-side ejection port (+X) with distinct bolt (slides when pumping!)
    b.steel({0.0192f, 0.018f, 0.048f}, {0.0022f, 0.023f, 0.080f}, DARK, Mat4{}, Shape::Box);
    b.part({0.0196f, 0.018f, 0.048f}, {0.0024f, 0.019f, 0.074f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0202f, 0.018f, 0.052f - 0.044f * pump}, {0.0024f, 0.016f, 0.056f},
           semiAuto ? BRONZE : BOLT_METAL, Mat4{}, Shape::Box);
    b.steel({0.0212f, 0.019f, 0.072f - 0.044f * pump}, {0.0014f, 0.0045f, 0.014f}, STEEL, Mat4{}, Shape::Box);
    model.ejectionPort = {0.024f, 0.018f, 0.048f};

    // Two flush receiver pins on both sides (R870 trademark!)
    b.cylinderX({0.0f, -0.011f, -0.048f}, 0.0062f, 0.0394f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.011f, 0.018f}, 0.0062f, 0.0394f, PIN, InstanceKind::WeaponBare);

    // Bottom loading port with bare carrier lifter (depresses cleanly when thumbing a shell in) & action-bar release
    b.part({0.0f, -0.0255f, 0.044f}, {0.026f, 0.004f, 0.092f}, BLACK, Mat4{}, InstanceKind::Normal);
    const float lifterPush = (pose.shell >= 0.40f && pose.shell <= 0.72f)
                                 ? std::sin(PI * std::clamp((pose.shell - 0.40f) / 0.32f, 0.0f, 1.0f))
                                 : 0.0f;
    b.bare({0.0f, -0.0242f + 0.0065f * lifterPush, 0.040f}, {0.020f, 0.003f, 0.076f}, BOLT_METAL,
           rotationX(0.14f * lifterPush), Shape::Box);
    b.steel({0.0f, -0.0285f, -0.014f}, {0.008f, 0.006f, 0.022f}, DARK, rotationX(-0.22f));

    // Flush trigger guard & trigger directly under rear receiver (zero air gap!)
    b.steel({0.0f, -0.027f, -0.062f}, {0.026f, 0.009f, 0.088f}, DARK);
    b.strut({0.0f, -0.028f, -0.100f}, {0.0f, -0.052f, -0.090f}, 0.014f, 0.006f, DARK);
    b.strut({0.0f, -0.052f, -0.090f}, {0.0f, -0.054f, -0.058f}, 0.014f, 0.006f, DARK);
    b.strut({0.0f, -0.054f, -0.058f}, {0.0f, -0.027f, -0.024f}, 0.014f, 0.006f, DARK);
    b.cylinderX({0.0f, -0.052f, -0.090f}, 0.0065f, 0.014f, DARK);
    b.cylinderX({0.0f, -0.054f, -0.058f}, 0.0065f, 0.014f, DARK);
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.038f, -0.064f}, {0.0055f, 0.024f, 0.0065f}, triggerAccent ? triggerAccent : PIN, rotationX(-0.24f));
    b.cylinderX({0.0f, -0.032f, -0.092f}, 0.0060f, 0.028f, triggerAccent ? triggerAccent : DARK);

    if (semiAuto) {
        b.steel({0.0f, 0.0365f, 0.012f}, {0.028f, 0.0055f, 0.145f}, BRONZE);
    }

    // --- 2) Long smooth barrel (or fluted heavy rifled slug barrel + raised rib) & magazine tube ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.455f, barrelThick = 0.0245f;
    if (barrel == "barrel_short") barrelLen = 0.310f;
    else if (barrel == "barrel_carbon") barrelLen = 0.375f;
    else if (barrel == "barrel_long") barrelLen = 0.595f;
    else if (barrel == "barrel_heavy") barrelThick = 0.0305f;
    if (slugKit) {
        barrelLen += 0.045f;
        barrelThick = std::max(barrelThick + 0.0050f, 0.0305f);
    }
    const float barrelEnd = shotgun_parts::BARREL_START + barrelLen;

    b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, shotgun_parts::BARREL_START + 0.5f * barrelLen}, barrelThick, barrelLen + 0.008f,
                barrelColor);
    if (slugKit) {
        // Fluted heavy rifled slug barrel: reinforced breech collar + dark machining flutes + raised ventilated rib
        b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, shotgun_parts::BARREL_START + 0.028f}, barrelThick + 0.0055f,
                    0.048f, STEEL);
        const float fluteStart = shotgun_parts::BARREL_START + 0.064f;
        const float fluteEnd = barrelEnd - 0.042f;
        if (fluteEnd > fluteStart + 0.06f) {
            const float fluteLen = fluteEnd - fluteStart;
            const float fluteZ = 0.5f * (fluteStart + fluteEnd);
            const float rOut = 0.5f * barrelThick + 0.0005f;
            for (float side : {-1.0f, 1.0f}) {
                b.part({side * rOut, shotgun_parts::BARREL_Y + 0.0045f, fluteZ}, {0.0018f, 0.0032f, fluteLen}, BLACK,
                       Mat4{}, InstanceKind::Normal);
                b.part({side * rOut, shotgun_parts::BARREL_Y - 0.0045f, fluteZ}, {0.0018f, 0.0032f, fluteLen}, BLACK,
                       Mat4{}, InstanceKind::Normal);
            }
        }
        // Raised ventilated steel rib running along top of barrel
        const float ribStart = shotgun_parts::BARREL_START + 0.012f;
        const float ribEnd = barrelEnd - 0.012f;
        const float ribLen = ribEnd - ribStart;
        const float ribY = shotgun_parts::BARREL_Y + 0.5f * barrelThick + 0.0062f;
        b.steel({0.0f, ribY, 0.5f * (ribStart + ribEnd)}, {0.0105f, 0.0036f, ribLen}, DARK, Mat4{}, Shape::Box);
        const int posts = std::max(5, static_cast<int>(ribLen / 0.042f));
        for (int i = 0; i <= posts; ++i) {
            const float pz = ribStart + 0.008f + (ribLen - 0.016f) * (static_cast<float>(i) / static_cast<float>(posts));
            b.steel({0.0f, shotgun_parts::BARREL_Y + 0.5f * barrelThick + 0.0022f, pz}, {0.0082f, 0.0072f, 0.0095f},
                    DARK, Mat4{}, Shape::Box);
        }
    }
    if (barrel == "barrel_heavy") {
        for (int i = 0; i < 4; ++i) {
            b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, barrelEnd - 0.065f - 0.032f * static_cast<float>(i)}, barrelThick + 0.0045f,
                        0.008f, STEEL);
        }
    } else if (barrel == "barrel_carbon") {
        b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, shotgun_parts::BARREL_START + 0.5f * barrelLen}, barrelThick + 0.0018f,
                    barrelLen - 0.08f, 0x242830);
    }

    const bool tubeLong = t.model(Slot::Magazine) == "tube_long";
    const float tubeLen = tubeLong ? (barrelLen + 0.028f) : (barrelLen - 0.004f);
    const float tubeEnd = shotgun_parts::BARREL_START + tubeLen;
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, shotgun_parts::BARREL_START + 0.5f * tubeLen}, 0.0235f, tubeLen + 0.016f,
                barrelColor);
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, tubeEnd + 0.003f}, 0.0220f, 0.007f, DARK);

    const float couplingZ = std::min(barrel == "barrel_short" ? 0.345f : 0.394f, tubeEnd - 0.042f);
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, couplingZ}, 0.0290f, 0.022f, STEEL);
    for (int i = 0; i < 4; ++i) {
        b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, couplingZ - 0.0075f + 0.0050f * static_cast<float>(i)}, 0.0298f, 0.0016f,
                    DARK);
    }

    const float clampZ = std::min(barrelEnd - 0.056f, tubeEnd - 0.046f);
    b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, clampZ}, barrelThick + 0.0055f, 0.017f, DARK);
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, clampZ}, 0.0290f, 0.017f, DARK);
    b.steel({0.0f, 0.008f, clampZ}, {0.0245f, 0.032f, 0.016f}, DARK);
    b.cylinderX({0.0f, 0.008f, clampZ}, 0.0065f, 0.027f, PIN, InstanceKind::WeaponBare);
    b.cylinderY({0.0f, shotgun_parts::TUBE_Y - 0.018f, clampZ}, 0.0070f, 0.010f, DARK);
    b.cylinderX({0.0f, shotgun_parts::TUBE_Y - 0.024f, clampZ}, 0.0105f, 0.0055f, PIN, InstanceKind::WeaponBare);
    if (semiAuto) {
        b.steel({0.0f, 0.008f, couplingZ + 0.026f}, {0.026f, 0.034f, 0.022f}, BRONZE);
    }

    // --- 3) Prominent ribbed pump-action forend & twin action bars --------
    const float pumpBase = barrel == "barrel_short" ? 0.252f : 0.292f;
    const float pumpZ = pumpBase - 0.072f * pump;
    const float barStart = 0.088f;
    const float barEnd = pumpZ + 0.055f;
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.0132f, 0.007f, 0.5f * (barStart + barEnd)},
                {0.0034f, 0.0070f, barEnd - barStart}, STEEL, Mat4{}, Shape::Box);
    }
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, pumpZ}, 0.0390f, 0.168f, plastic, InstanceKind::WeaponPolymer);
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, pumpZ - 0.086f}, 0.0335f, 0.010f, DARK);
    b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, pumpZ + 0.086f}, 0.0335f, 0.010f, DARK);
    for (int i = 0; i < 16; ++i) {
        const float rz = pumpZ - 0.071f + 0.0094f * static_cast<float>(i);
        b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, rz}, 0.0418f, 0.0044f, ribColor, InstanceKind::WeaponPolymer);
    }

    // --- 4) Muzzle (default: clean barrel crown, no M4 flash hider!) ------
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        const std::string muzzleModel = (muzzle == "silencer_heavy") ? "silencer_shotgun_heavy" : muzzle;
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, shotgun_parts::BARREL_Y, barrelEnd},
                             barrelThick > 0.027f ? 1.1f : 1.0f));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzleModel, barrelEnd)});
        b.resetBasis();
    } else {
        b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, barrelEnd + 0.004f}, barrelThick - 0.001f, 0.004f, barrelColor);
        b.cylinderZ({0.0f, shotgun_parts::BARREL_Y, barrelEnd + 0.0065f}, barrelThick * 0.74f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, shotgun_parts::BARREL_Y, barrelEnd + 0.008f};
    }

    // --- 5) Tactical fixed stock with integrated ergonomic pistol grip -----
    const std::string& stock = t.model(Slot::Stock);
    const std::string& grip = t.model(Slot::Grip);
    Vec3 rightHand{0.004f, -0.068f, -0.132f};
    if (stock.empty()) {
        b.polymer({0.0f, 0.004f, -0.120f}, {0.0365f, 0.044f, 0.056f}, plastic, rotationX(-0.16f));
        b.cylinderX({0.0f, 0.014f, -0.118f}, 0.028f, 0.036f, plastic, InstanceKind::WeaponPolymer);
        const Mat4 gripTilt = rotationX(0.32f);
        const bool ergoGrip = grip == "grip_ergonomic";
        const bool controlGrip = grip == "grip_control";
        b.polymer({0.0f, -0.064f, -0.132f},
                  {controlGrip ? 0.039f : (ergoGrip ? 0.038f : 0.033f), 0.112f,
                   controlGrip ? 0.045f : (ergoGrip ? 0.044f : 0.039f)},
                  controlGrip ? RUBBER : plastic, gripTilt);
        b.polymer({0.0f, -0.066f, -0.133f},
                  {controlGrip ? 0.0420f : (ergoGrip ? 0.0405f : 0.0355f), 0.072f, 0.028f},
                  controlGrip ? 0x282C33 : (camoed ? b.tone(plastic, 0.82f) : RUBBER), gripTilt);
        b.polymer({0.0f, -0.118f, -0.150f}, {controlGrip ? 0.041f : 0.036f, 0.011f, controlGrip ? 0.052f : 0.047f},
                  controlGrip ? DARK : plastic, gripTilt);
        b.cylinderX({0.0f, -0.022f, -0.106f}, 0.022f, 0.034f, plastic, InstanceKind::WeaponPolymer);
        b.cylinderX({0.0f, -0.024f, -0.146f}, 0.024f, 0.035f, plastic, InstanceKind::WeaponPolymer);

        if (pose.stockVisible) {
            const Mat4 stockTilt = rotationX(-0.11f);
            b.polymer({0.0f, -0.012f, -0.264f}, {0.037f, 0.044f, 0.286f}, plastic, stockTilt);
            b.part({0.0f, 0.006f, -0.264f}, {0.031f, 0.282f, 0.024f}, plastic, rotationX(0.5f * PI - 0.11f),
                   InstanceKind::WeaponPolymer, Shape::Cylinder);
            b.wedge({0.0f, -0.068f, -0.274f}, {0.0365f, 0.088f, 0.258f}, plastic, rotationX(PI - 0.11f),
                    InstanceKind::WeaponPolymer);
            b.polymer({0.0f, -0.062f, -0.408f}, {0.040f, 0.122f, 0.020f}, RUBBER, stockTilt);
            for (int i = 0; i < 5; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.104f + 0.021f * f, -0.4135f + 0.0022f * f}, {0.035f, 0.0040f, 0.0040f}, BLACK,
                          stockTilt, Shape::Box);
            }
            b.cylinderY({0.0f, -0.108f, -0.362f}, 0.0065f, 0.011f, DARK);
            b.cylinderX({0.0f, -0.114f, -0.362f}, 0.0095f, 0.0050f, PIN, InstanceKind::WeaponBare);
        }

        if (grip == "grip_tape") {
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.044f - 0.023f * static_cast<float>(i), -0.125f - 0.0075f * static_cast<float>(i)},
                          {0.0375f, 0.011f, 0.043f}, 0x8F7F5E, gripTilt);
            }
        } else if (grip == "grip_quick_ads") {
            for (int i = 0; i < 3; ++i) {
                b.polymer({0.0f, -0.044f - 0.023f * static_cast<float>(i), -0.125f - 0.0075f * static_cast<float>(i)},
                          {0.0378f, 0.009f, 0.0435f}, 0xC83A28, gripTilt);
            }
        } else if (grip == "grip_control") {
            // Pronounced finger grooves + dark rubber thumb pad on left stock wrist (visible in 1st-person)
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.044f - 0.022f * f, -0.107f - 0.0072f * f}, {0.034f, 0.0085f, 0.009f}, DARK,
                          gripTilt);
            }
            b.polymer({-0.0195f, -0.008f, -0.114f}, {0.0050f, 0.020f, 0.042f}, RUBBER);
            for (int i = 0; i < 3; ++i) {
                b.polymer({-0.0222f, -0.008f, -0.125f + 0.011f * static_cast<float>(i)}, {0.0016f, 0.014f, 0.0038f},
                          0x323740, Mat4{}, Shape::Box);
            }
        }
    } else {
        b.polymer({0.0f, -0.004f, -0.114f}, {0.037f, 0.044f, 0.028f}, plastic);
        if (pose.stockVisible) {
            b.setBasis(offsetBox(M4_STOCK, shotgun_parts::STOCK));
            drawStock(b, stock, plastic);
        }
        b.setBasis(offsetBox(M4_GRIP, shotgun_parts::GRIP));
        drawGrip(b, grip, plastic);
        b.resetBasis();
        rightHand = {0.004f, -0.068f, -0.120f};
    }

    // --- 6) Clean open sights (rear at barrel base + ramp front) or optic ---
    const std::string& optic = t.model(Slot::Optic);
    const float frontSightZ = barrelEnd - 0.024f;
    const float ribLift = slugKit ? 0.0065f : 0.0f;
    b.wedge({0.0f, shotgun_parts::BARREL_Y + 0.5f * barrelThick + ribLift + 0.0045f, frontSightZ - 0.010f}, {0.0085f, 0.010f, 0.026f}, DARK,
            Mat4{}, InstanceKind::WeaponSteel);
    b.steel({0.0f, shotgun_parts::BARREL_Y + 0.5f * barrelThick + ribLift + 0.0075f, frontSightZ + 0.004f}, {0.0092f, 0.0085f, 0.009f}, DARK);
    b.part({0.0f, shotgun_parts::BARREL_Y + 0.5f * barrelThick + ribLift + 0.0105f, frontSightZ - 0.0012f}, {0.0028f, 0.0028f, 0.0020f},
           slugKit ? 0x52FF84 : 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
    if (optic.empty()) {
        const float rearZ = shotgun_parts::BARREL_START + 0.020f;
        const float rearY = shotgun_parts::BARREL_Y + 0.5f * barrelThick + ribLift + 0.0040f;
        b.steel({0.0f, rearY, rearZ}, {0.018f, 0.0055f, 0.014f}, DARK);
        b.steel({-0.0068f, rearY + 0.0052f, rearZ}, {0.0042f, 0.0065f, 0.008f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0068f, rearY + 0.0052f, rearZ}, {0.0042f, 0.0065f, 0.008f}, DARK, Mat4{}, Shape::Box);
        b.part({-0.0068f, rearY + 0.0060f, rearZ - 0.0045f}, {0.0020f, 0.0020f, 0.0014f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
        b.part({0.0068f, rearY + 0.0060f, rearZ - 0.0045f}, {0.0020f, 0.0020f, 0.0014f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
        model.sightHeight = shotgun_parts::BARREL_Y + 0.5f * barrelThick + ribLift + 0.0105f;
    } else {
        b.steel({0.0f, 0.0405f, 0.005f}, {0.025f, 0.0085f, 0.145f}, DARK);
        drawRailNotches(b, 0.0454f, -0.058f, 0.068f, 0.020f);
        b.setBasis(offsetBox(M4_OPTIC, shotgun_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 7) Side-saddle shell holder on left receiver & ammo tag ------------
    const unsigned int shellColor = t.colorOf(Slot::Ammo, 0xB0302A);
    if (t.model(Slot::Magazine) == "shell_holder") {
        b.polymer({-0.0205f, 0.000f, 0.005f}, {0.004f, 0.042f, 0.104f}, DARK);
        for (int i = 0; i < 4; ++i) {
            const float z = -0.032f + 0.024f * static_cast<float>(i);
            b.cylinderY({-0.0275f, 0.004f, z}, 0.011f, 0.040f, shellColor, InstanceKind::WeaponPolymer);
            b.cylinderY({-0.0275f, -0.019f, z}, 0.012f, 0.008f, 0xC9A243, InstanceKind::WeaponBare);
        }
    }
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, shotgun_parts::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- 8) Underbarrel (flush on pump), side rail (with clamp!) & charm ---
    b.setBasis(offsetBox(M4_UNDERBARREL, {0.0f, -0.024f, pumpZ}));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), 0.0f, plastic));
    if (t.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.020f, pumpZ};
    b.resetBasis();
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        const float sZ = std::min(shotgun_parts::SIDE.z, tubeEnd - 0.040f);
        b.cylinderZ({0.0f, shotgun_parts::TUBE_Y, sZ}, 0.0285f, 0.026f, DARK);
        b.steel({-0.016f, 0.004f, sZ}, {0.020f, 0.016f, 0.026f}, STEEL);
    }
    b.setBasis(offsetBox(M4_SIDE, {shotgun_parts::SIDE.x, shotgun_parts::SIDE.y, std::min(shotgun_parts::SIDE.z, tubeEnd - 0.040f)}));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, shotgun_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        const Vec3 pouchPos{-0.036f, -0.195f, -0.012f};
        const Vec3 atPort{-0.008f, -0.076f, 0.034f};
        const Vec3 seated{-0.004f, -0.044f, 0.050f};
        if (pose.shell < -1.5f) {
            // Post-pump transition down to belt caddy for continuation shells.
            hand = lerp(leftHand, pouchPos, std::clamp(pose.handAuxAlt, 0.0f, 1.0f));
        } else if (pose.shell >= 0.0f) {
            const float p = std::clamp(pose.shell, 0.0f, 1.0f);
            const Vec3 startPos = (pose.handAux > 0.5f) ? pouchPos : leftHand;
            const Vec3 endPos = (pose.handAuxAlt > 0.5f) ? leftHand : pouchPos;
            if (p < 0.18f) {
                hand = lerp(startPos, pouchPos, smoothstep(p / 0.18f));
            } else if (p < 0.44f) {
                hand = lerp(pouchPos, atPort, smoothstep((p - 0.18f) / 0.26f));
            } else if (p < 0.68f) {
                hand = lerp(atPort, seated, smoothstep((p - 0.44f) / 0.24f));
            } else {
                hand = lerp(seated, endPos, smoothstep((p - 0.68f) / 0.32f));
            }
            if (p >= 0.16f && p < 0.66f) {
                const float pushIn = p > 0.44f ? smoothstep((p - 0.44f) / 0.22f) : 0.0f;
                const float pitchShell = lerp(-0.22f, 0.06f, pushIn);
                const Vec3 m = hand + Vec3{0.006f, 0.028f, 0.012f} + Vec3{0.0f, 0.008f, 0.034f} * pushIn;
                b.setBasis(translation(m) * rotationX(pitchShell) * translation(-m));
                b.cylinderZ(m, 0.018f, 0.052f, shellColor, InstanceKind::WeaponPolymer);
                b.cylinderZ(m + Vec3{0.0f, 0.0f, -0.030f}, 0.019f, 0.010f, 0xC9A243, InstanceKind::WeaponBare);
                b.resetBasis();
            }
        }
        drawLongGunHands(b, rightHand, hand);
    }
}

Vec3 slotAnchorShotgun(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.095f, 0.005f};
    case Slot::Muzzle: return {0.0f, 0.022f, 0.590f};
    case Slot::Barrel: return {0.0f, 0.048f, 0.340f};
    case Slot::Underbarrel: return {0.0f, -0.068f, 0.292f};
    case Slot::Magazine: return {0.0f, -0.032f, 0.460f};
    case Slot::Ammo: return {0.0f, -0.036f, 0.055f};
    case Slot::SideRail: return {-0.032f, 0.008f, 0.435f};
    case Slot::Stock: return {0.0f, -0.045f, -0.320f};
    case Slot::Grip: return {0.0f, -0.088f, -0.140f};
    case Slot::Trigger: return {0.0f, -0.044f, -0.064f};
    case Slot::ConversionKit: return {0.0f, 0.042f, 0.055f};
    case Slot::Cosmetic: return {0.0f, 0.024f, -0.030f};
    case Slot::Charm: return shotgun_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
