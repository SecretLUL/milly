#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 8. DMR (SKS, modernized tactical variant): matte slate-gray-olive polymer
//    chassis with ribbed forend, top & bottom Picatinny rails, exposed bare
//    steel bolt in center, rear scope rail, flush curved polymer magazine,
//    ribbed pistol grip and contoured matte-black fixed stock
// ---------------------------------------------------------------------------

namespace dmr {
const float BARREL_Y = 0.014f, BARREL_START = 0.330f;
const Vec3 OPTIC{0.0f, 0.0475f, -0.046f};
const Vec3 UNDERBARREL{0.0f, -0.039f, 0.228f};
const Vec3 SIDE{-0.036f, -0.004f, 0.258f};
const Vec3 STOCK{0.0f, -0.028f, -0.138f};
const Vec3 GRIP{0.0f, -0.078f, -0.088f};
const Vec3 TRIGGER{0.0f, -0.047f, -0.022f};
const Vec3 MAGAZINE{0.0f, -0.036f, 0.080f};
const Vec3 AMMO_TAG{-0.0235f, -0.008f, 0.068f};
const Vec3 CHARM{-0.0215f, -0.012f, -0.112f};
constexpr unsigned int SKS_CHASSIS = 0x545953; // matte slate-gray-olive (tactical SKS chassis)
constexpr unsigned int SKS_STOCK = 0x1B1D20;   // matte-black contoured fixed stock
constexpr unsigned int SKS_BOLT = 0xACB2BA;    // bare brushed steel bolt
constexpr unsigned int SKS_MAG = 0x1D1F23;     // matte-black polymer magazine
} // namespace dmr

void buildDmr(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int plastic = dmr::SKS_CHASSIS, receiver = STEEL;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    if (camoed) {
        plastic = t.colorOf(Slot::Cosmetic, dmr::SKS_CHASSIS);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool caliber = conv == "caliber";
    const bool paratrooper = conv == "sks_paratrooper";

    // --- Continuous tactical SKS polymer chassis (slate-gray-olive) ---------
    // Main body under receiver, trigger, and magwell (bottom y = -0.035)
    b.polymer({0.0f, -0.015f, -0.002f}, {0.043f, 0.040f, 0.236f}, plastic);
    // Side cheek step under rear rail (leaves bolt center open!)
    b.polymer({0.0f, 0.004f, -0.045f}, {0.0415f, 0.012f, 0.120f}, plastic);
    // Gentle slope behind receiver to stock adapter block + contour panel above grip
    b.wedge({0.0f, -0.002f, -0.116f}, {0.040f, 0.014f, 0.022f}, plastic, Mat4{}, InstanceKind::WeaponPolymer);
    for (float side : {-1.0f, 1.0f}) {
        b.polymer({side * 0.0218f, -0.014f, -0.088f}, {0.0012f, 0.014f, 0.036f}, b.tone(plastic, 0.84f), Mat4{},
                  Shape::Box);
    }
    // Rear stock adapter block with two prominent cross-pins
    b.polymer({0.0f, -0.020f, -0.132f}, {0.039f, 0.028f, 0.028f}, plastic);
    for (float pz : {-0.126f, -0.138f}) {
        b.cylinderX({0.0f, -0.018f, pz}, 0.0056f, 0.0405f, DARK);
        b.cylinderX({0.0f, -0.018f, pz}, 0.0028f, 0.0415f, PIN, InstanceKind::WeaponBare);
    }

    // Slim, slightly contoured forend with longitudinal ribs and swept-up nose
    b.polymer({0.0f, -0.013f, 0.210f}, {0.042f, 0.048f, 0.196f}, plastic);
    b.wedge({0.0f, -0.014f, 0.322f}, {0.039f, 0.044f, 0.036f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
    b.polymer({0.0f, 0.002f, 0.326f}, {0.036f, 0.018f, 0.022f}, plastic); // rounded nose cap
    // Five parallel horizontal grip ribs along both sides of forend
    for (float side : {-1.0f, 1.0f}) {
        for (int i = 0; i < 5; ++i) {
            const float ry = -0.021f + 0.0060f * static_cast<float>(i);
            b.polymer({side * 0.0216f, ry, 0.236f}, {0.0018f, 0.0030f, 0.124f}, b.tone(plastic, 0.76f), Mat4{},
                      Shape::Box);
        }
    }
    // Matte-black bottom Picatinny rail flush under forend
    b.steel({0.0f, -0.0395f, 0.242f}, {0.020f, 0.006f, 0.144f}, DARK);
    for (float z = 0.176f; z <= 0.308f; z += 0.013f) {
        b.steel({0.0f, -0.0432f, z}, {0.019f, 0.0024f, 0.0065f}, 0x282C32, Mat4{}, Shape::Box);
    }

    // Upper gas-tube handguard in chassis color with side cooling slots + front top rail
    b.polymer({0.0f, 0.024f, 0.258f}, {0.033f, 0.022f, 0.142f}, plastic);
    b.steel({0.0f, 0.012f, 0.258f}, {0.0345f, 0.0032f, 0.140f}, DARK, Mat4{}, Shape::Box); // seam
    for (float side : {-1.0f, 1.0f}) {
        for (float vz : {0.212f, 0.256f, 0.300f}) {
            b.part({side * 0.0168f, 0.024f, vz}, {0.0016f, 0.0046f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
    }
    b.steel({0.0f, 0.0375f, 0.258f}, {0.020f, 0.0055f, 0.132f}, DARK);
    for (float z = 0.198f; z <= 0.318f; z += 0.013f) {
        b.steel({0.0f, 0.0410f, z}, {0.019f, 0.0024f, 0.0065f}, 0x282C32, Mat4{}, Shape::Box);
    }

    // --- Steel receiver, exposed bare bolt & rear rail ----------------------
    b.steel({0.0f, 0.013f, 0.036f}, {0.035f, 0.022f, 0.286f}, receiver);
    // Open bolt chamber in center (between rear sight block in front and scope rail behind)
    b.part({0.0f, 0.020f, 0.074f}, {0.031f, 0.018f, 0.128f}, BLACK, Mat4{}, InstanceKind::Normal);
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.0172f, 0.011f, 0.074f}, {0.0028f, 0.0075f, 0.132f}, DARK, Mat4{}, Shape::Box);
    }
    // Prominent exposed bare SKS steel bolt (clearly visible from left, right & first-person!)
    const float boltStroke = 0.048f * std::max(pose.bolt, pose.chargingHandle);
    b.cylinderZ({0.0f, 0.0255f, 0.078f - boltStroke}, 0.026f, 0.118f, dmr::SKS_BOLT, InstanceKind::WeaponBare);
    b.bare({0.0f, 0.024f, 0.078f - boltStroke}, {0.033f, 0.013f, 0.114f}, dmr::SKS_BOLT);
    b.steel({-0.0168f, 0.022f, 0.072f - boltStroke}, {0.0012f, 0.0034f, 0.078f}, STEEL, Mat4{}, Shape::Box); // cutout
    const Vec3 chargingHandle{0.025f, 0.024f, 0.095f - boltStroke};
    b.cylinderX(chargingHandle, 0.0075f, 0.020f, dmr::SKS_BOLT, InstanceKind::WeaponBare);
    b.cylinderX(chargingHandle + Vec3{0.010f, 0.0f, 0.0f}, 0.0105f, 0.007f, STEEL);
    model.ejectionPort = {0.019f, 0.028f, 0.068f};

    // Classic SKS rear sight block ahead of bolt
    b.steel({0.0f, 0.028f, 0.162f}, {0.030f, 0.022f, 0.050f}, DARK);
    b.steel({0.0f, 0.041f, 0.160f}, {0.018f, 0.005f, 0.042f}, STEEL);
    b.steel({0.0f, 0.0445f, 0.150f}, {0.022f, 0.005f, 0.010f}, DARK);

    // Rear receiver cover & raised rear Picatinny optic rail
    b.cylinderZ({0.0f, 0.026f, -0.046f}, 0.032f, 0.112f, DARK);
    b.steel({0.0f, 0.020f, -0.046f}, {0.034f, 0.018f, 0.114f}, DARK);
    b.steel({0.0f, 0.032f, -0.044f}, {0.0355f, 0.005f, 0.062f}, STEEL, Mat4{}, Shape::Box);
    b.cylinderX({0.0f, 0.014f, -0.095f}, 0.006f, 0.038f, PIN, InstanceKind::WeaponBare); // cover latch pin
    b.steel({0.0f, 0.0435f, -0.046f}, {0.022f, 0.007f, 0.124f}, DARK);
    for (float z = -0.102f; z <= 0.012f; z += 0.013f) {
        b.steel({0.0f, 0.0478f, z}, {0.020f, 0.0024f, 0.0065f}, 0x282C32, Mat4{}, Shape::Box);
    }

    const std::string& optic = t.model(Slot::Optic);
    // For scopes, a slim cantilever rail supports the front ring cleanly above the open bolt.
    const bool scopeOptic = optic == "scope_short" || optic == "scope_medium" ||
                            optic == "scope_long" || optic == "scope_quickscope";
    if (scopeOptic) {
        b.steel({0.0f, 0.0435f, 0.044f}, {0.020f, 0.006f, 0.068f}, DARK);
        for (float z = 0.020f; z <= 0.074f; z += 0.013f) {
            b.steel({0.0f, 0.0474f, z}, {0.018f, 0.0022f, 0.0065f}, 0x282C32, Mat4{}, Shape::Box);
        }
    }

    if (caliber) {
        // 7.62x54 precision conversion: bronze receiver flanks & reinforced barrel collar (bolt remains exposed!)
        b.steel({0.0f, 0.012f, -0.040f}, {0.0375f, 0.012f, 0.120f}, BRONZE);
        b.cylinderZ({0.0f, dmr::BARREL_Y, dmr::BARREL_START + 0.020f}, 0.026f, 0.038f, BRONZE);
    } else if (paratrooper) {
        // Paratrooper Carbine Kit: reinforced tactical front barrel collar & flared quick-change magwell bezel
        b.cylinderZ({0.0f, dmr::BARREL_Y, dmr::BARREL_START + 0.014f}, 0.025f, 0.026f, STEEL);
        b.steel({0.0f, -0.036f, dmr::MAGAZINE.z}, {0.041f, 0.012f, 0.072f}, DARK);
    }

    // --- Slim SKS barrel, parallel gas tube, gas block & hooded front sight -
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.295f, barrelThick = 0.0165f;
    if (barrel == "barrel_short") barrelLen = 0.185f;
    else if (barrel == "barrel_carbon") barrelLen = 0.220f;
    else if (barrel == "barrel_long") barrelLen = 0.395f;
    else if (barrel == "barrel_heavy") barrelThick = 0.024f;
    if (caliber) barrelThick *= 1.18f;
    if (paratrooper) barrelLen = std::max(0.115f, barrelLen - 0.105f);
    const float barrelEnd = dmr::BARREL_START + barrelLen;
    const float barrelStart = dmr::BARREL_START - 0.018f;
    b.cylinderZ({0.0f, dmr::BARREL_Y, 0.5f * (barrelStart + barrelEnd)}, barrelThick, barrelEnd - barrelStart, DARK);

    // Exposed parallel gas tube above barrel with clean gap + angled gas block
    const float gasEnd = std::min(dmr::BARREL_START + 0.125f, barrelEnd - 0.058f);
    if (gasEnd > dmr::BARREL_START + 0.025f) {
        const float gasStart = dmr::BARREL_START - 0.010f;
        b.cylinderZ({0.0f, dmr::BARREL_Y + 0.0195f, 0.5f * (gasStart + gasEnd)}, 0.0105f, gasEnd - gasStart, DARK);
        b.cylinderZ({0.0f, dmr::BARREL_Y + 0.0195f, dmr::BARREL_START + 0.003f}, 0.014f, 0.012f, STEEL); // exit collar
        b.cylinderZ({0.0f, dmr::BARREL_Y + 0.0195f, gasEnd - 0.002f}, 0.0135f, 0.012f, STEEL);
        b.cylinderZ({0.0f, dmr::BARREL_Y, gasEnd + 0.005f}, barrelThick + 0.006f, 0.024f, caliber ? BRONZE : DARK);
        b.strut({0.0f, dmr::BARREL_Y + 0.019f, gasEnd - 0.002f}, {0.0f, dmr::BARREL_Y, gasEnd + 0.012f}, 0.014f, 0.015f,
                caliber ? BRONZE : DARK);
    }
    const float frontSightZ = barrelEnd - 0.028f;
    if (barrel == "barrel_heavy") {
        for (int i = 0; i < 3; ++i) {
            const float rz = gasEnd + 0.032f + 0.034f * static_cast<float>(i);
            if (rz < frontSightZ - 0.028f) b.cylinderZ({0.0f, dmr::BARREL_Y, rz}, 0.029f, 0.008f, STEEL);
        }
    }

    // Classic open SKS front sight base with protective hood + lower bayonet/sling lug
    const bool lowOptic = optic == "red_dot" || optic == "holo" || optic == "optic_micro";
    const float yFrontSight = lowOptic ? 0.0465f : 0.0555f;
    b.cylinderZ({0.0f, dmr::BARREL_Y, frontSightZ}, barrelThick + 0.0065f, 0.022f, DARK); // barrel clamp
    const float baseBot = dmr::BARREL_Y + 0.007f, baseTop = yFrontSight - 0.0065f;
    b.steel({0.0f, 0.5f * (baseBot + baseTop), frontSightZ}, {0.0105f, baseTop - baseBot, 0.015f}, DARK);
    // Open front sight hood (clear sightline when aiming through iron sights!)
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.0075f, yFrontSight, frontSightZ}, {0.0024f, 0.014f, 0.015f}, DARK, Mat4{}, Shape::Box);
        b.steel({side * 0.0052f, yFrontSight + 0.0065f, frontSightZ}, {0.0024f, 0.0055f, 0.015f}, DARK,
                rotationZ(side * 0.25f * PI), Shape::Box);
    }
    b.steel({0.0f, yFrontSight + 0.0082f, frontSightZ}, {0.0095f, 0.0024f, 0.015f}, DARK, Mat4{}, Shape::Box);
    b.steel({0.0f, yFrontSight - 0.0030f, frontSightZ}, {0.0024f, 0.0085f, 0.0036f}, DARK, Mat4{}, Shape::Box); // post
    // Lower cleaning-rod/bayonet lug + compact sling loop under barrel
    b.steel({0.0f, dmr::BARREL_Y - 0.011f, frontSightZ}, {0.007f, 0.009f, 0.012f}, DARK);
    b.steel({0.0f, dmr::BARREL_Y - 0.013f, frontSightZ - 0.030f}, {0.0085f, 0.016f, 0.014f}, DARK);
    b.steel({0.0f, dmr::BARREL_Y - 0.022f, frontSightZ - 0.030f}, {0.010f, 0.003f, 0.011f}, STEEL);
    b.cylinderX({0.0f, dmr::BARREL_Y - 0.018f, frontSightZ - 0.030f}, 0.005f, 0.012f, PIN, InstanceKind::WeaponBare);

    // --- Muzzle (bare: clean slim SKS barrel crown) -------------------------
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, dmr::BARREL_Y, barrelEnd}));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        b.cylinderZ({0.0f, dmr::BARREL_Y, barrelEnd + 0.004f}, barrelThick + 0.0018f, 0.009f, STEEL);
        b.cylinderZ({0.0f, dmr::BARREL_Y, barrelEnd + 0.009f}, 0.010f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, dmr::BARREL_Y, barrelEnd + 0.010f};
    }

    // --- Stock: contoured matte-black fixed stock, compact paratrooper tactical stock, or attached stock ---
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty() && paratrooper) {
            // Compact folding/collapsible paratrooper tactical carbine stock (shorter, lighter, skeletonized)
            const unsigned int stockColor = camoed ? plastic : dmr::SKS_STOCK;
            b.steel({0.0f, -0.020f, -0.152f}, {0.038f, 0.034f, 0.020f}, DARK); // folding knuckle
            b.cylinderY({-0.019f, -0.020f, -0.154f}, 0.008f, 0.036f, PIN, InstanceKind::WeaponBare);
            // Upper telescoping tube + cheek saddle
            b.cylinderZ({0.0f, -0.012f, -0.228f}, 0.024f, 0.140f, STEEL);
            b.polymer({0.0f, 0.001f, -0.242f}, {0.032f, 0.014f, 0.098f}, stockColor);
            // Lower angled skeletal strut + quick-adjust latch
            b.strut({0.0f, -0.032f, -0.160f}, {0.0f, -0.072f, -0.294f}, 0.022f, 0.011f, stockColor,
                    InstanceKind::WeaponPolymer);
            b.polymer({0.0f, -0.040f, -0.294f}, {0.034f, 0.088f, 0.022f}, stockColor);
            b.polymer({0.0f, -0.040f, -0.309f}, {0.036f, 0.092f, 0.012f}, RUBBER);
        } else if (stock.empty()) {
            const unsigned int stockColor = camoed ? plastic : dmr::SKS_STOCK;
            // Slim wrist flush against adapter block (z = -0.140..-0.228)
            b.polymer({0.0f, -0.021f, -0.184f}, {0.036f, 0.030f, 0.088f}, stockColor);
            // Slight cheek rest step rising rearward + rounded comb (z = -0.220..-0.366)
            b.wedge({0.0f, -0.0035f, -0.232f}, {0.034f, 0.009f, 0.024f}, stockColor, rotationY(PI),
                    InstanceKind::WeaponPolymer);
            b.polymer({0.0f, -0.019f, -0.303f}, {0.037f, 0.040f, 0.126f}, stockColor);
            b.cylinderZ({0.0f, -0.009f, -0.302f}, 0.022f, 0.122f, stockColor, InstanceKind::WeaponPolymer);
            // Continuously sloping lower edge from adapter to buttpad
            b.wedge({0.0f, -0.062f, -0.254f}, {0.0345f, 0.064f, 0.224f}, stockColor, rotationX(PI),
                    InstanceKind::WeaponPolymer);
            // Contoured rubber buttpad flush at rear
            b.polymer({0.0f, -0.0465f, -0.370f}, {0.039f, 0.096f, 0.014f}, RUBBER);
            for (int i = 0; i < 5; ++i) {
                b.polymer({0.0f, -0.082f + 0.018f * static_cast<float>(i), -0.3775f}, {0.032f, 0.0045f, 0.003f}, BLACK,
                          Mat4{}, Shape::Box);
            }
        } else {
            b.setBasis(offsetBox(M4_STOCK, dmr::STOCK));
            drawStock(b, stock, plastic);
            b.resetBasis();
        }
    }

    // --- Ribbed pistol grip in chassis color + clean trigger guard -----------
    {
        const std::string& grip = t.model(Slot::Grip);
        const Mat4 tilt = rotationX(0.24f);
        // Flush grip tang directly in chassis (zero gap!)
        b.polymer({0.0f, -0.040f, -0.084f}, {0.032f, 0.020f, 0.044f}, plastic);
        if (grip == "grip_ergonomic") {
            b.polymer({0.0f, -0.082f, -0.090f}, {0.037f, 0.094f, 0.048f}, plastic, tilt);
            b.polymer({0.0f, -0.082f, -0.090f}, {0.0395f, 0.066f, 0.032f}, b.tone(plastic, 0.80f), tilt);
            b.polymer({0.0f, -0.042f, -0.106f}, {0.036f, 0.014f, 0.026f}, plastic);
            b.polymer({0.0f, -0.127f, -0.101f}, {0.040f, 0.010f, 0.052f}, RUBBER, tilt);
        } else if (grip == "grip_control") {
            // Full-coverage rubberized grip with thicker profile, finger grooves & 1st-person thumb pad
            b.polymer({0.0f, -0.082f, -0.090f}, {0.0385f, 0.094f, 0.049f}, RUBBER, tilt);
            b.polymer({0.0f, -0.082f, -0.091f}, {0.0415f, 0.068f, 0.033f}, 0x282C33, tilt);
            b.polymer({0.0f, -0.042f, -0.106f}, {0.038f, 0.015f, 0.027f}, RUBBER);
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.058f - 0.022f * f, -0.063f - 0.0054f * f}, {0.034f, 0.0085f, 0.009f}, DARK, tilt);
            }
            b.polymer({0.0f, -0.128f, -0.101f}, {0.041f, 0.011f, 0.053f}, DARK, tilt);
            // Dark rubber thumb pad on left chassis above grip (visible in first-person!)
            b.polymer({-0.0222f, -0.018f, -0.084f}, {0.0050f, 0.018f, 0.040f}, RUBBER);
            for (int i = 0; i < 3; ++i) {
                b.polymer({-0.0248f, -0.018f, -0.095f + 0.011f * static_cast<float>(i)}, {0.0016f, 0.013f, 0.0038f},
                          0x323740, Mat4{}, Shape::Box);
            }
        } else {
            b.polymer({0.0f, -0.082f, -0.090f}, {0.033f, 0.090f, 0.042f}, plastic, tilt);
            for (int i = 0; i < 7; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.054f - 0.0102f * f, -0.083f - 0.0025f * f}, {0.0352f, 0.0040f, 0.038f},
                          b.tone(plastic, 0.78f), tilt, Shape::Box);
            }
            // Slightly flared lip at grip bottom
            b.polymer({0.0f, -0.125f, -0.100f}, {0.035f, 0.010f, 0.048f}, plastic, tilt);
            b.polymer({0.0f, -0.128f, -0.097f}, {0.033f, 0.007f, 0.052f}, b.tone(plastic, 0.84f), tilt);
            if (grip == "grip_tape") {
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    b.polymer({0.0f, -0.058f - 0.023f * f, -0.084f - 0.0056f * f}, {0.0385f, 0.012f, 0.046f}, 0x8F7F5E,
                              tilt);
                }
                b.polymer({-0.0222f, -0.018f, -0.084f}, {0.004f, 0.016f, 0.034f}, 0x8F7F5E);
            } else if (grip == "grip_quick_ads") {
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    b.polymer({0.0f, -0.058f - 0.023f * f, -0.084f - 0.0056f * f}, {0.0385f, 0.009f, 0.046f}, 0xC83A28,
                              tilt);
                }
                b.polymer({-0.0222f, -0.018f, -0.084f}, {0.004f, 0.016f, 0.034f}, 0xC83A28);
            }
        }
    }
    // Rear guard post (connects dark trigger guard from drawTrigger cleanly to chassis)
    b.steel({0.0f, -0.049f, -0.049f}, {0.0114f, 0.028f, 0.006f}, DARK, rotationX(-0.14f));
    b.setBasis(offsetBox(M4_TRIGGER, dmr::TRIGGER));
    drawTrigger(b, t.model(Slot::Trigger), conv == "trigger_conversion");
    b.resetBasis();

    // --- Optic or classic open SKS iron sights (tangent rear + front post) ---
    if (optic.empty()) {
        b.steel({-0.0075f, 0.0505f, 0.142f}, {0.0046f, 0.011f, 0.010f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0075f, 0.0505f, 0.142f}, {0.0046f, 0.011f, 0.010f}, DARK, Mat4{}, Shape::Box);
        // White front sight dot 0.6 mm in front of post (toward eye) to avoid Z-fighting.
        b.part({0.0f, yFrontSight + 0.0005f, frontSightZ - 0.0015f}, {0.0024f, 0.0024f, 0.0024f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
        model.sightHeight = yFrontSight + 0.0005f;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, dmr::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- Flush magwell, release lever & curved polymer magazine --------------
    // Dark magwell collar + prominent SKS magazine release latch right behind mag
    b.steel({0.0f, dmr::MAGAZINE.y - 0.0005f, dmr::MAGAZINE.z}, {0.035f, 0.006f, 0.064f}, DARK);
    b.steel({0.0f, -0.037f, 0.045f}, {0.014f, 0.006f, 0.014f}, DARK);
    b.steel({0.0f, -0.042f, 0.039f}, {0.0095f, 0.016f, 0.0065f}, DARK, rotationX(-0.12f));

    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.024f, 0.106f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.04f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::string& mag = t.model(Slot::Magazine);
    Vec3 bottomPos{0.0f, -0.150f, 0.125f};
    float bottomAngle = -0.46f;
    if (!pose.magRemoved) {
        if (magMoving) b.setBasis(magMat);
        // Draws a seamlessly curved polymer magazine seated deep in the chassis (y = -0.018) — zero air gap!
        auto drawCurvedMag = [&](float x, float startY, float startZ, float width, unsigned int color,
                                 std::initializer_list<std::pair<float, float>> segments, bool floorplate,
                                 Vec3& endOut, float& angleOut) {
            Vec3 top{x, startY, startZ};
            float lastA = -0.18f;
            int idx = 0;
            for (const auto& [len, w] : segments) {
                const Vec3 down{0.0f, -std::cos(w), -std::sin(w)};
                const Vec3 center = top + down * (0.5f * len);
                const Mat4 rot = rotationX(w);
                b.polymer(center, {width, len, 0.056f}, color, rot);
                // Fine waffle/cross ribs on visible areas below chassis
                const unsigned int rib = (color == dmr::SKS_MAG) ? 0x262930 : darken(color, 0.85f);
                if (idx == 0 && startY >= -0.030f) {
                    b.polymer(top + down * (len * 0.72f), {width + 0.0018f, 0.0036f, 0.050f}, rib, rot,
                              Shape::Box);
                } else {
                    for (float tRib : {0.28f, 0.68f}) {
                        b.polymer(top + down * (len * tRib), {width + 0.0018f, 0.0036f, 0.050f}, rib, rot,
                                  Shape::Box);
                    }
                    b.polymer(center, {width + 0.0014f, len * 0.84f, 0.006f}, rib, rot, Shape::Box);
                }
                const Vec3 bottom = top + down * len;
                top = bottom - down * 0.010f; // 10 mm overlap against joint gaps
                endOut = bottom;
                lastA = w;
                ++idx;
            }
            angleOut = lastA;
            if (floorplate) {
                const Vec3 down{0.0f, -std::cos(lastA), -std::sin(lastA)};
                b.polymer(endOut + down * 0.002f, {width + 0.004f, 0.0085f, 0.061f}, 0x24272D,
                          rotationX(lastA));
            }
        };

        if (mag == "drum") {
            // Heavy 7.62 steel feed neck docked into chassis + cylinderZ drum housing
            b.steel(Vec3{0.0f, -0.058f, dmr::MAGAZINE.z}, {0.028f, 0.064f, 0.060f}, DARK);
            const Vec3 drumCenter{0.0f, -0.132f, dmr::MAGAZINE.z + 0.002f};
            b.cylinderZ(drumCenter, 0.118f, 0.062f, DARK);
            b.cylinderZ(drumCenter, 0.121f, 0.010f, STEEL);                                                     // center reinforcement ring
            b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, 0.032f}, 0.080f, 0.005f, STEEL);                          // front plate
            b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, 0.035f}, 0.032f, 0.004f, DARK);                           // front hub
            b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.032f}, 0.080f, 0.005f, STEEL);                         // rear cover plate
            b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.036f}, 0.040f, 0.006f, DARK);                          // rear winder boss
            b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.039f}, 0.018f, 0.004f, PIN, InstanceKind::WeaponBare); // winding key
            bottomPos = {0.0f, -0.191f, dmr::MAGAZINE.z + 0.002f};
            bottomAngle = 0.0f;
        } else if (mag == "dual_mag") {
            drawCurvedMag(-0.006f, -0.018f, dmr::MAGAZINE.z - 0.001f, 0.024f, dmr::SKS_MAG,
                          {{0.056f, -0.18f}, {0.052f, -0.34f}, {0.048f, -0.48f}}, true, bottomPos, bottomAngle);
            Vec3 spareEnd{};
            float spareA = -0.48f;
            drawCurvedMag(0.023f, -0.042f, dmr::MAGAZINE.z + 0.003f, 0.024f, STEEL,
                          {{0.054f, -0.18f}, {0.052f, -0.34f}, {0.048f, -0.48f}}, true, spareEnd, spareA);
            b.polymer(Vec3{0.0085f, -0.096f, 0.097f}, {0.058f, 0.022f, 0.062f}, 0x454A42, rotationX(-0.34f));
            b.cylinderX(Vec3{-0.021f, -0.096f, 0.097f}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
        } else if (mag == "mag_extended") {
            drawCurvedMag(0.0f, -0.018f, dmr::MAGAZINE.z - 0.001f, 0.026f, dmr::SKS_MAG,
                          {{0.058f, -0.18f}, {0.056f, -0.32f}, {0.056f, -0.46f}, {0.052f, -0.58f}}, true, bottomPos,
                          bottomAngle);
        } else if (caliber || mag == "mag_compact") {
            drawCurvedMag(0.0f, -0.018f, dmr::MAGAZINE.z - 0.001f, 0.026f, dmr::SKS_MAG,
                          {{0.050f, -0.16f}, {0.044f, -0.28f}}, true, bottomPos, bottomAngle);
        } else if (mag == "mag_fast") {
            drawCurvedMag(0.0f, -0.018f, dmr::MAGAZINE.z - 0.001f, 0.026f, dmr::SKS_MAG,
                          {{0.056f, -0.18f}, {0.054f, -0.34f}, {0.050f, -0.48f}}, false, bottomPos, bottomAngle);
            // Flared rubberized fast-reload bumper + sculpted accent Ranger pull loop
            constexpr unsigned int LOOP_ACCENT = 0xD4682A;
            const Mat4 bRot = rotationX(bottomAngle);
            const Vec3 down{0.0f, -std::cos(bottomAngle), -std::sin(bottomAngle)};
            const Vec3 fwd{0.0f, -std::sin(bottomAngle), std::cos(bottomAngle)};
            const Vec3 bp = bottomPos + down * 0.003f;
            b.polymer(bp, {0.036f, 0.014f, 0.068f}, RUBBER, bRot);
            b.polymer(bp + down * 0.013f + fwd * 0.015f, {0.020f, 0.017f, 0.006f}, LOOP_ACCENT, bRot);
            b.polymer(bp + down * 0.013f - fwd * 0.015f, {0.020f, 0.017f, 0.006f}, LOOP_ACCENT, bRot);
            b.polymer(bp + down * 0.021f, {0.022f, 0.0065f, 0.037f}, LOOP_ACCENT, bRot);
        } else {
            drawCurvedMag(0.0f, -0.018f, dmr::MAGAZINE.z - 0.001f, 0.026f, dmr::SKS_MAG,
                          {{0.056f, -0.18f}, {0.054f, -0.34f}, {0.050f, -0.48f}}, true, bottomPos, bottomAngle);
        }
        if (t.has(Slot::Ammo) && mag != "drum") {
            const Vec3 down{0.0f, -std::cos(bottomAngle), -std::sin(bottomAngle)};
            if (mag == "mag_fast") {
                b.polymer(bottomPos - down * 0.016f, {0.030f, 0.008f, 0.060f},
                          t.colorOf(Slot::Ammo, 0xC8A23C), rotationX(bottomAngle));
            } else {
                b.polymer(bottomPos + down * 0.0085f, {0.026f, 0.0065f, 0.052f},
                          t.colorOf(Slot::Ammo, 0xC8A23C), rotationX(bottomAngle));
            }
        }
        if (magMoving) b.resetBasis();
    }
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, dmr::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- Underbarrel, side rail (with dedicated side mount), charm -----------
    b.setBasis(offsetBox(M4_UNDERBARREL, dmr::UNDERBARREL));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), pose.bipodRatio, plastic));
    if (t.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.034f, 0.235f};
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (!side.empty()) {
        // Compact side Picatinny mount on left forend (holds laser/flashlight flush!)
        b.resetBasis();
        b.steel({-0.023f, -0.004f, 0.258f}, {0.010f, 0.012f, 0.070f}, DARK);
    }
    b.setBasis(offsetBox(M4_SIDE, dmr::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, dmr::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- Hands and forearms ----------------------------------------------------
    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.012f, std::max(bottomPos.y + 0.036f, -0.145f), bottomPos.z - 0.015f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            // Under-reach right-side SKS bolt rack keeps left forearm cleanly below the receiver.
            const Vec3 chTarget = chargingHandle + Vec3{0.014f, -0.020f, -0.014f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.14f * drop, -0.12f * drop};
        }
        drawLongGunHands(b, dmr::GRIP + Vec3{0.004f, 0.004f, 0.008f}, hand);
    }
}

Vec3 slotAnchorDmr(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.098f, -0.046f};
    case Slot::Muzzle: return {0.0f, dmr::BARREL_Y, 0.63f};
    case Slot::Barrel: return {0.0f, 0.044f, 0.47f};
    case Slot::Underbarrel: return {0.0f, -0.076f, 0.235f};
    case Slot::Magazine: return {0.0f, -0.105f, 0.105f};
    case Slot::Ammo: return {-0.030f, -0.008f, 0.068f};
    case Slot::Stock: return {0.0f, -0.028f, -0.27f};
    case Slot::Grip: return {0.0f, -0.118f, -0.095f};
    case Slot::SideRail: return {-0.036f, -0.004f, 0.258f};
    case Slot::Trigger: return {0.0f, -0.052f, -0.022f};
    case Slot::ConversionKit: return {0.0f, 0.030f, 0.080f};
    case Slot::Cosmetic: return {0.0f, -0.012f, 0.22f};
    case Slot::Charm: return dmr::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
