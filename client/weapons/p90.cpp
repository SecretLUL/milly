#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 13. P90 (FN Herstal PDW, bullpup): matte-black polymer chassis with two
//     rounded thumbhole arches & finger stop, swept front optic bridge with
//     Picatinny rail & window, flush smoke-tinted 50-round top magazine with
//     visible brass cartridges & angled compensator
// ---------------------------------------------------------------------------

namespace p90 {
const float BARREL_Y = 0.015f, BARREL_START = 0.210f;
const Vec3 OPTIC{0.0f, 0.0955f, 0.130f};
const Vec3 SIDE{-0.0245f, 0.074f, 0.148f};
const Vec3 AMMO_TAG{-0.025f, 0.008f, 0.005f};
const Vec3 CHARM{-0.024f, 0.006f, -0.072f};
} // namespace p90

void buildP90(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    unsigned int plastic = 0x26292E, receiver = 0x1E2025;
    if (camoed) {
        plastic = t.colorOf(Slot::Cosmetic, POLYMER);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const unsigned int plasticLight = camoed ? b.tone(plastic, 0.90f) : 0x2E3238;
    const unsigned int seam = camoed ? BLACK : 0x15171A;
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool caliber = conv == "caliber";
    const bool carbine = conv == "p90_carbine";

    // Helper: smooth curved polymer web along a point chain (for the two iconic P90 arches!)
    auto arch = [&](std::initializer_list<Vec3> points, float width, float thickness, unsigned int color) {
        Vec3 prev{};
        bool first = true;
        for (Vec3 p : points) {
            if (!first) {
                b.strut(prev, p, width, thickness, color, InstanceKind::WeaponPolymer);
                b.cylinderX(p, thickness * 0.98f, width * 0.98f, color, InstanceKind::WeaponPolymer);
            } else {
                b.cylinderX(p, thickness * 0.98f, width * 0.98f, color, InstanceKind::WeaponPolymer);
                first = false;
            }
            prev = p;
        }
    };
    auto screw = [&](float y, float z) {
        b.cylinderX({0.0f, y, z}, 0.0072f, 0.0492f, DARK);
        b.cylinderX({0.0f, y, z}, 0.0036f, 0.0500f, PIN, InstanceKind::WeaponBare);
    };

    // --- 1) Continuous upper receiver & curved bullpup buttstock -------------
    const std::string& stock = t.model(Slot::Stock);
    const float stockExtra = stock == "stock_heavy"
                                 ? 0.032f
                                 : (stock == "stock_light" ? -0.022f : (stock == "stock_assault" ? -0.028f : 0.0f));
    const float stockBack = -0.222f - stockExtra;
    const float stockCenter = 0.5f * (-0.094f + stockBack);
    const float stockLen = -0.094f - stockBack;

    // Center polymer spine under magazine (forward to muzzle face)
    b.polymer({0.0f, 0.008f, 0.056f}, {0.048f, 0.032f, 0.308f}, plastic);
    // Side magazine guide rails (frame top magazine flush!)
    for (float side : {-1.0f, 1.0f}) {
        b.polymer({side * 0.0222f, 0.0275f, -0.015f}, {0.0046f, 0.011f, 0.168f}, plastic);
    }
    // Rear bullpup butt block: sleek closed cheek rest + deep lower block (seamless!)
    b.polymer({0.0f, 0.019f, stockCenter}, {0.048f, 0.048f, stockLen}, plastic);
    // Gently rounded cheek rest on top of buttstock (flush, slightly rising rearward)
    b.polymer({0.0f, 0.043f, stockCenter - 0.004f}, {0.040f, 0.008f, stockLen - 0.004f}, plasticLight,
              rotationX(-0.025f));
    b.polymer({0.0f, -0.038f, stockCenter}, {0.046f, 0.072f, stockLen}, plastic);
    // Smooth transition from buttstock forward around rear thumbhole curve
    b.polymer({0.0f, -0.024f, -0.082f}, {0.045f, 0.044f, 0.032f}, plastic);
    b.cylinderX({0.0f, -0.044f, -0.078f}, 0.036f, 0.045f, plastic, InstanceKind::WeaponPolymer);
    // Lower sling slot / cutout at rear bottom of stock
    b.part({0.0f, -0.0695f, stockBack + 0.024f}, {0.0475f, 0.0065f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);

    // Ribbed rubber buttpad at rear (flush closed, zero gap!)
    b.polymer({0.0f, -0.014f, stockBack - 0.006f}, {0.0485f, 0.122f, 0.018f}, RUBBER);
    for (int i = 0; i < 6; ++i) {
        b.polymer({0.0f, -0.064f + 0.020f * static_cast<float>(i), stockBack - 0.0155f}, {0.041f, 0.0045f, 0.003f},
                  BLACK, Mat4{}, Shape::Box);
    }
    if (stock == "stock_heavy") {
        b.polymer({0.0f, 0.056f, stockCenter}, {0.042f, 0.016f, stockLen - 0.025f}, RUBBER);
    }

    // Fine horizontal mold parting line + FN side embossing + recessed Torx screws
    b.part({0.0f, -0.0065f, 0.5f * (stockBack + 0.210f)}, {0.0492f, 0.0016f, 0.210f - stockBack - 0.004f}, seam,
           Mat4{}, InstanceKind::Normal);
    for (float side : {-1.0f, 1.0f}) {
        b.polymer({side * 0.0243f, 0.0115f, -0.012f}, {0.0018f, 0.0115f, 0.098f}, plasticLight, Mat4{}, Shape::Box);
        b.part({side * 0.0245f, 0.0055f, -0.012f}, {0.0014f, 0.0014f, 0.096f}, seam, Mat4{}, InstanceKind::Normal);
        b.cylinderX({side * 0.0235f, -0.036f, -0.088f}, 0.024f, 0.0022f, plasticLight, InstanceKind::WeaponPolymer);
    }
    screw(0.026f, -0.156f);
    screw(0.016f, -0.208f);
    screw(-0.052f, -0.118f);
    screw(-0.064f, -0.180f);
    screw(-0.018f, 0.200f);
    screw(-0.018f, 0.156f);
    screw(-0.018f, 0.056f);
    screw(-0.072f, 0.118f);
    screw(-0.070f, 0.028f);
    screw(-0.074f, -0.026f);

    // --- 2) Ergonomic dual-thumbhole lower frame (sturdy smooth P90 arches!) ---
    // Front vertical finger stop right under muzzle + smooth finger groove
    b.polymer({0.0f, -0.034f, 0.199f}, {0.044f, 0.056f, 0.022f}, plastic);
    b.polymer({0.0f, -0.018f, 0.175f}, {0.044f, 0.028f, 0.038f}, plastic);
    b.polymer({0.0f, -0.026f, 0.164f}, {0.044f, 0.030f, 0.024f}, plastic); // flush front arch joint
    b.wedge({0.0f, -0.036f, 0.185f}, {0.043f, 0.018f, 0.014f}, plastic, rotationZ(PI), InstanceKind::WeaponPolymer);
    // Sturdy rounded front trigger-guard arch
    arch({{0.0f, -0.028f, 0.160f},
          {0.0f, -0.052f, 0.154f},
          {0.0f, -0.074f, 0.138f},
          {0.0f, -0.083f, 0.114f},
          {0.0f, -0.081f, 0.094f}},
         0.044f, 0.025f, plastic);
    // Clean vertical rear wall of front guard + flush trigger/selector housing (zero air gap!)
    b.polymer({0.0f, -0.064f, 0.092f}, {0.043f, 0.038f, 0.022f}, plastic, rotationX(-0.14f));
    b.polymer({0.0f, -0.050f, 0.088f}, {0.044f, 0.020f, 0.034f}, plastic); // solid selector console under trigger
    b.polymer({0.0f, -0.026f, 0.078f}, {0.044f, 0.042f, 0.032f}, plastic); // flush trigger housing between grip & trigger

    // Center ergonomic pistol-grip web between the two cutouts
    const Mat4 gripTilt = rotationX(0.32f);
    b.polymer({0.0f, -0.036f, 0.055f}, {0.044f, 0.070f, 0.040f}, plastic, gripTilt);
    b.cylinderX({0.0f, -0.014f, 0.068f}, 0.026f, 0.043f, plastic, InstanceKind::WeaponPolymer); // front web
    b.cylinderX({0.0f, -0.015f, 0.036f}, 0.026f, 0.043f, plastic, InstanceKind::WeaponPolymer); // thumb web

    // Sturdy curved rear thumbhole arch (flows seamlessly into buttstock!)
    arch({{0.0f, -0.058f, 0.058f},
          {0.0f, -0.072f, 0.036f},
          {0.0f, -0.082f, 0.004f},
          {0.0f, -0.080f, -0.028f},
          {0.0f, -0.068f, -0.060f},
          {0.0f, -0.054f, -0.086f}},
         0.044f, 0.026f, plastic);

    // Authentic P90 sliding trigger: seated flush in housing above horizontal fire-selector dial
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    const unsigned int triggerColor = triggerAccent ? triggerAccent : DARK;
    b.polymer({0.0f, -0.023f, 0.095f}, {0.015f, 0.036f, 0.024f}, triggerColor);
    b.cylinderX({0.0f, -0.024f, 0.100f}, 0.027f, 0.015f, triggerColor, InstanceKind::WeaponPolymer);
    // Dark guide slot right under trigger + ribbed horizontal P90 fire-selector dial (S / 1 / A)
    b.part({0.0f, -0.0435f, 0.096f}, {0.0450f, 0.0095f, 0.020f}, seam, Mat4{}, InstanceKind::Normal);
    b.steel({0.0f, -0.0435f, 0.101f}, {0.036f, 0.0075f, 0.022f}, 0x1D2025);
    for (int i = 0; i < 4; ++i) {
        b.part({0.0f, -0.0435f, 0.095f + 0.0042f * static_cast<float>(i)}, {0.0372f, 0.0068f, 0.0014f}, BLACK,
               Mat4{}, InstanceKind::Normal);
    }

    // Grip attachments cleanly on center pistol-grip web
    if (t.model(Slot::Grip) == "grip_tape") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.022f - 0.016f * static_cast<float>(i), 0.058f - 0.005f * static_cast<float>(i)},
                      {0.047f, 0.009f, 0.042f}, 0x8F7F5E, gripTilt);
        }
    } else if (t.model(Slot::Grip) == "grip_quick_ads") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.022f - 0.016f * static_cast<float>(i), 0.058f - 0.005f * static_cast<float>(i)},
                      {0.047f, 0.0085f, 0.042f}, 0xC83A28, gripTilt);
        }
    } else if (t.model(Slot::Grip) == "grip_ergonomic") {
        b.polymer({0.0f, -0.036f, 0.053f}, {0.0485f, 0.060f, 0.042f}, RUBBER, gripTilt);
    } else if (t.model(Slot::Grip) == "grip_control") {
        // Full-coverage rubberized grip wrap around P90 pistol-grip web + finger grooves + 1st-person thumb pad
        b.polymer({0.0f, -0.036f, 0.054f}, {0.050f, 0.066f, 0.045f}, RUBBER, gripTilt);
        b.polymer({0.0f, -0.036f, 0.053f}, {0.0525f, 0.048f, 0.030f}, 0x282C33, gripTilt);
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.022f - 0.015f * f, 0.075f - 0.0050f * f}, {0.042f, 0.0070f, 0.008f}, DARK, gripTilt);
        }
        // Dark rubber thumb pad on left receiver flank above grip (visible in first-person!)
        b.polymer({-0.0252f, 0.006f, 0.042f}, {0.0046f, 0.018f, 0.042f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0277f, 0.006f, 0.031f + 0.011f * static_cast<float>(i)}, {0.0014f, 0.012f, 0.0038f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // Bottom-rear shell ejection (P90 signature!)
    model.ejectionPort = {0.0f, -0.075f, -0.140f};
    b.part({0.0f, -0.0745f, -0.140f}, {0.024f, 0.002f, 0.056f}, BLACK, Mat4{}, InstanceKind::Normal);

    // --- 3) Iconic front optic bridge with Picatinny rail, window & angled strut ---
    const unsigned int bridgeColor = camoed ? receiver : 0x23262B;
    b.steel({0.0f, 0.052f, 0.194f}, {0.040f, 0.062f, 0.026f}, bridgeColor);
    b.wedge({0.0f, 0.082f, 0.196f}, {0.038f, 0.018f, 0.022f}, bridgeColor, rotationY(PI)); // angled front nose
    for (float side : {-1.0f, 1.0f}) {
        b.part({side * 0.0202f, 0.044f, 0.194f}, {0.0018f, 0.024f, 0.015f}, seam, Mat4{}, InstanceKind::Normal);
    }
    b.steel({0.0f, 0.075f, 0.146f}, {0.038f, 0.026f, 0.092f}, bridgeColor);
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.0205f, 0.074f, 0.144f}, {0.0045f, 0.014f, 0.072f}, camoed ? receiver : 0x2B2F36);
        b.part({side * 0.0228f, 0.074f, 0.136f}, {0.0016f, 0.0055f, 0.044f}, seam, Mat4{}, InstanceKind::Normal);
        b.steel({side * 0.0218f, 0.074f, 0.174f}, {0.0065f, 0.016f, 0.018f}, DARK);
        b.cylinderX({side * 0.0252f, 0.074f, 0.174f}, 0.0072f, 0.002f, PIN, InstanceKind::WeaponBare);
    }
    // Continuous top bridge bar over open rear window (z = 0.066 .. 0.196)
    b.steel({0.0f, 0.0895f, 0.131f}, {0.026f, 0.0075f, 0.130f}, DARK);
    for (float z = 0.070f; z <= 0.188f; z += 0.0102f) {
        b.steel({0.0f, 0.0942f, z}, {0.021f, 0.0036f, 0.0056f}, 0x2E3238, Mat4{}, Shape::Box);
    }
    b.steel({0.0f, 0.064f, 0.086f}, {0.034f, 0.0075f, 0.038f}, bridgeColor, rotationX(-0.08f));
    for (float side : {-1.0f, 1.0f}) {
        b.strut({side * 0.0245f, 0.084f, 0.069f}, {side * 0.0245f, 0.018f, 0.046f}, 0.0058f, 0.022f, bridgeColor);
        b.steel({side * 0.0245f, 0.020f, 0.048f}, {0.0062f, 0.018f, 0.034f}, bridgeColor);
    }
    b.strut({0.0f, 0.085f, 0.069f}, {0.0f, 0.063f, 0.060f}, 0.045f, 0.009f, bridgeColor);

    if (caliber) {
        b.steel({0.0f, 0.074f, 0.136f}, {0.0435f, 0.0065f, 0.048f}, BRONZE);
    }

    // Low ambidextrous charging handle in front guide slot (under magazine!)
    const float chZ = 0.172f - 0.042f * std::max(pose.bolt, pose.chargingHandle);
    for (float side : {-1.0f, 1.0f}) {
        b.part({side * 0.0242f, 0.010f, 0.146f}, {0.0018f, 0.0085f, 0.080f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.steel({side * 0.0268f, 0.010f, chZ}, {0.0085f, 0.0115f, 0.016f}, DARK);
        b.cylinderX({side * 0.0282f, 0.010f, chZ + 0.005f}, 0.011f, 0.0075f, 0x2C3036);
    }

    // --- 4) Smoke-tinted horizontal 50-round top magazine with VISIBLE brass cartridges! ---
    const float drop = pose.magDrop;
    const bool longMag = t.model(Slot::Magazine) == "mag_extended";
    const bool shortMag = t.model(Slot::Magazine) == "mag_compact";
    const float magFront = 0.180f;
    const float magBack = longMag ? -0.132f : (shortMag ? -0.064f : -0.104f);
    const float magL = magFront - magBack;
    const float magCenterZ = 0.5f * (magFront + magBack);
    const float magY = 0.0395f;
    const bool customMagPose = pose.magLift > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const bool magMoving = drop > 1.0e-5f || customMagPose;
    const float magLift = customMagPose ? pose.magLift : smoothstep(drop / 0.25f);
    const float magPull = customMagPose ? drop : smoothstep((drop - 0.14f) / 0.86f);
    const float magFree = smoothstep((drop - 0.45f) / 0.55f);
    const Vec3 magPivot{0.0f, magY, magFront - 0.016f};
    const Vec3 magOffset{-0.032f * magFree, 0.022f * magLift + 0.012f * magFree, -0.245f * magPull};
    const float magTilt = customMagPose ? (pose.magTilt + 0.05f * magFree) : (0.085f * magLift + 0.045f * magFree);
    const Mat4 magTransform = magMoving
                                  ? (translation(magPivot + magOffset) * rotationY(-0.08f * magFree) *
                                     rotationX(magTilt) * translation(-magPivot))
                                  : Mat4{};
    if (!pose.magRemoved) {
        if (magMoving) b.setBasis(magTransform);
        const unsigned int magSmoke = 0x4A4033;
        const unsigned int magCore = 0x262018;
        const unsigned int brass = 0xC89638;
        const unsigned int copper =
            t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, 0xB86834) : 0xB86834;

        b.polymer({0.0f, magY, magCenterZ - 0.004f}, {0.027f, 0.0185f, magL - 0.020f}, magCore, Mat4{}, Shape::Box);
        b.polymer({0.0f, magY - 0.0110f, magCenterZ}, {0.041f, 0.0045f, magL}, magSmoke);
        b.polymer({0.0f, magY, magFront - 0.018f}, {0.0415f, 0.0245f, 0.036f}, magSmoke);
        b.polymer({0.0f, magY + 0.003f, magFront - 0.024f}, {0.0424f, 0.0085f, 0.018f}, 0x62584A, Mat4{},
                  Shape::Box);
        b.cylinderY({0.0f, magY + 0.0005f, magBack + 0.018f}, 0.0415f, 0.0245f, 0x3D3429,
                    InstanceKind::WeaponPolymer);
        b.cylinderY({0.0f, magY + 0.0132f, magBack + 0.018f}, 0.032f, 0.0022f, DARK);

        // Two staggered rows of VISIBLE 5.7x28mm brass & copper rounds
        const float rStart = magBack + 0.036f;
        const float rEnd = magFront - 0.038f;
        const int count = std::max(8, static_cast<int>((rEnd - rStart) / 0.0108f));
        for (int i = 0; i < count; ++i) {
            const float pz = rStart + 0.0108f * static_cast<float>(i);
            const bool even = (i % 2) == 0;
            const float yTop = magY + 0.0046f;
            const float yBot = magY - 0.0038f;
            b.cylinderX({even ? -0.003f : 0.003f, yTop, pz}, 0.0068f, 0.0345f, brass, InstanceKind::WeaponBare);
            b.cylinderX({even ? 0.0135f : -0.0135f, yTop, pz}, 0.0052f, 0.0125f, copper, InstanceKind::WeaponBare);
            b.cylinderX({even ? 0.003f : -0.003f, yBot, pz + 0.0052f}, 0.0066f, 0.0340f, brass,
                        InstanceKind::WeaponBare);
            b.cylinderX({even ? -0.0135f : 0.0135f, yBot, pz + 0.0052f}, 0.0050f, 0.0120f, copper,
                        InstanceKind::WeaponBare);
        }

        for (float side : {-1.0f, 1.0f}) {
            b.polymer({side * 0.0185f, magY + 0.0112f, magCenterZ}, {0.0055f, 0.0042f, magL}, magSmoke);
            b.polymer({side * 0.0195f, magY + 0.0134f, magCenterZ}, {0.0032f, 0.0014f, magL - 0.010f}, 0x5C4F3E,
                      Mat4{}, Shape::Box);
            for (int r = 0; r < 5; ++r) {
                const float rz = rStart + (rEnd - rStart) * (0.14f + 0.18f * static_cast<float>(r));
                b.polymer({side * 0.0202f, magY, rz}, {0.0022f, 0.023f, 0.0032f}, magSmoke, Mat4{}, Shape::Box);
            }
        }
        b.polymer({0.0f, magY + 0.0120f, magCenterZ}, {0.0075f, 0.0028f, magL - 0.018f}, magSmoke, Mat4{},
                  Shape::Box);
        if (longMag) {
            b.polymer({0.0f, magY + 0.0180f, magCenterZ - 0.024f}, {0.036f, 0.009f, magL - 0.072f}, magSmoke);
        } else if (t.model(Slot::Magazine) == "mag_fast") {
            // Fast-reload flared rubberized rear grip bumper & sculpted accent Ranger pull loop on top mag rear
            constexpr unsigned int LOOP_ACCENT = 0xD4682A;
            const float rearZ = magBack + 0.036f;
            b.polymer({0.0f, magY + 0.003f, rearZ}, {0.047f, 0.025f, 0.064f}, RUBBER);
            // Sculpted U-shaped pull loop rising cleanly behind optic bridge and ahead of release latch
            const float loopZ = magBack + 0.028f;
            b.polymer({-0.012f, magY + 0.021f, loopZ}, {0.006f, 0.015f, 0.018f}, LOOP_ACCENT);
            b.polymer({0.012f, magY + 0.021f, loopZ}, {0.006f, 0.015f, 0.018f}, LOOP_ACCENT);
            b.polymer({0.0f, magY + 0.0285f, loopZ}, {0.031f, 0.006f, 0.020f}, LOOP_ACCENT);
        }
        if (magMoving) b.resetBasis();
    }
    // Black magazine release latch right behind top magazine
    const float latchAct = std::clamp(std::max(drop / 0.35f, pose.magLift), 0.0f, 1.0f);
    const float latchZ = magBack - 0.010f - 0.006f * std::sin(PI * latchAct);
    b.steel({0.0f, 0.033f, latchZ}, {0.044f, 0.015f, 0.022f}, DARK);
    for (int i = 0; i < 3; ++i) {
        b.part({0.0f, 0.033f, latchZ - 0.006f + 0.0045f * static_cast<float>(i)}, {0.0452f, 0.011f, 0.0018f},
               BLACK, Mat4{}, InstanceKind::Normal);
    }

    // --- 5) Compact barrel & iconic P90 angled-port flash hider (or PS90 shrouded carbine barrel) ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.026f, barrelThick = 0.0165f;
    if (barrel == "barrel_short") barrelLen = 0.010f;
    else if (barrel == "barrel_carbon") barrelLen = 0.018f;
    else if (barrel == "barrel_long") barrelLen = 0.145f; // long PS90 barrel
    else if (barrel == "barrel_heavy") barrelThick = 0.023f;
    if (carbine) barrelLen += 0.165f;
    const float barrelEnd = p90::BARREL_START + barrelLen;
    b.cylinderZ({0.0f, p90::BARREL_Y, p90::BARREL_START + 0.5f * barrelLen}, barrelThick, barrelLen + 0.004f, DARK);
    b.cylinderZ({0.0f, p90::BARREL_Y, p90::BARREL_START + 0.007f}, barrelThick + 0.0055f, 0.011f, STEEL);
    b.cylinderZ({0.0f, p90::BARREL_Y, p90::BARREL_START + 0.0135f}, barrelThick + 0.0025f, 0.003f, PIN,
                InstanceKind::WeaponBare);
    if (carbine) {
        // Extended PS90 fluted carbine barrel shroud + trunnion reinforcement collar
        const float shroudLen = std::max(barrelLen - 0.014f, 0.120f);
        const float shroudDiam = std::max(barrelThick + 0.010f, 0.0285f);
        b.cylinderZ({0.0f, p90::BARREL_Y, p90::BARREL_START + 0.006f + 0.5f * shroudLen}, shroudDiam, shroudLen,
                    receiver);
        // Machined heat-dissipation rings along the carbine shroud
        for (int i = 0; i < 4; ++i) {
            const float rz = p90::BARREL_START + 0.032f + 0.034f * static_cast<float>(i);
            if (rz + 0.006f > p90::BARREL_START + shroudLen) break;
            b.cylinderZ({0.0f, p90::BARREL_Y, rz}, shroudDiam + 0.0024f, 0.006f, DARK);
        }
        b.cylinderZ({0.0f, p90::BARREL_Y, p90::BARREL_START + shroudLen + 0.003f}, shroudDiam - 0.003f, 0.008f, STEEL);
    }

    const std::string& muzzle = t.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, p90::BARREL_Y, barrelEnd}));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        b.cylinderZ({0.0f, p90::BARREL_Y, barrelEnd + 0.004f}, 0.0225f, 0.008f, STEEL);
        b.cylinderZ({0.0f, p90::BARREL_Y, barrelEnd + 0.021f}, 0.0215f, 0.030f, DARK);
        b.wedge({0.0f, p90::BARREL_Y - 0.001f, barrelEnd + 0.038f}, {0.0185f, 0.0195f, 0.009f}, DARK,
                rotationY(PI));
        b.part({0.0f, p90::BARREL_Y + 0.003f, barrelEnd + 0.017f}, {0.0226f, 0.0042f, 0.0085f}, BLACK, rotationX(0.42f),
               InstanceKind::Normal);
        b.part({0.0f, p90::BARREL_Y + 0.003f, barrelEnd + 0.029f}, {0.0226f, 0.0042f, 0.0085f}, BLACK, rotationX(0.42f),
               InstanceKind::Normal);
        b.cylinderZ({0.0f, p90::BARREL_Y - 0.001f, barrelEnd + 0.041f}, 0.0130f, 0.004f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, p90::BARREL_Y, barrelEnd + 0.044f};
    }

    // --- 6) Optic or slim integrated P90 backup iron sights ------------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        b.steel({0.0f, 0.0968f, 0.072f}, {0.021f, 0.0035f, 0.0085f}, DARK, Mat4{}, Shape::Box);
        b.steel({-0.0080f, 0.1030f, 0.072f}, {0.0040f, 0.0105f, 0.0080f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0080f, 0.1030f, 0.072f}, {0.0040f, 0.0105f, 0.0080f}, DARK, Mat4{}, Shape::Box);
        b.part({-0.0080f, 0.1040f, 0.0674f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        b.part({0.0080f, 0.1040f, 0.0674f}, {0.0020f, 0.0020f, 0.0012f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        b.steel({0.0f, 0.1022f, 0.186f}, {0.0030f, 0.011f, 0.0058f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, 0.1062f, 0.1825f}, {0.0024f, 0.0024f, 0.0016f}, 0x52FF84, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = 0.1062f;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, p90::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 7) Ammo tag, side rail, charm & hands -------------------------------
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, p90::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, p90::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, p90::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 leftHand{-0.004f, -0.044f, 0.160f};
        if (pose.handDrop >= 0.0f || pose.handAux > 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magTransform, {-0.028f, magY + 0.012f, magCenterZ - 0.048f}) +
                                 Vec3{-0.075f, -0.175f, -0.045f} * hPouch;
            const Vec3 slapTarget{-0.022f, magY + 0.026f + 0.056f * pose.handAuxAlt, magBack + 0.055f};
            const Vec3 chTarget{-0.034f, 0.010f, chZ};
            leftHand = blendReloadHand(leftHand, magGrip, hMag, slapTarget, pose.handAux, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            Vec3 gripPoint = transformPoint(magTransform, Vec3{-0.026f, magY + 0.008f, magCenterZ - 0.052f});
            if (pose.magRemoved) {
                gripPoint = gripPoint + Vec3{-0.048f, -0.068f, -0.025f};
            }
            leftHand = lerp(leftHand, gripPoint, smoothstep(drop * 2.4f));
        } else if (pose.handCharging > 0.0f) {
            leftHand = lerp(leftHand, Vec3{-0.032f, 0.010f, chZ}, pose.handCharging);
        }
        drawLongGunHands(b, {0.004f, -0.044f, 0.052f}, leftHand);
    }
}

Vec3 slotAnchorP90(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.135f, 0.130f};
    case Slot::Muzzle: return {0.0f, p90::BARREL_Y, 0.275f};
    case Slot::Barrel: return {0.0f, 0.048f, 0.228f};
    case Slot::Magazine: return {0.0f, 0.064f, -0.025f};
    case Slot::Ammo: return {-0.030f, 0.044f, 0.005f};
    case Slot::Stock: return {0.0f, -0.022f, -0.215f};
    case Slot::Grip: return {0.0f, -0.064f, 0.054f};
    case Slot::SideRail: return {-0.034f, 0.074f, 0.148f};
    case Slot::Trigger: return {0.0f, -0.034f, 0.095f};
    case Slot::ConversionKit: return {0.0f, 0.072f, 0.075f};
    case Slot::Cosmetic: return {0.0f, 0.006f, -0.085f};
    case Slot::Charm: return p90::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
