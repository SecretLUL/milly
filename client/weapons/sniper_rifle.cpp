#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 5. Sniper Rifle (L115A3 / AWM): FDE/Coyote Tan AICS chassis with massive
//    folding stock, compact thumbhole, black cheek rest, slim forend,
//    steel magazine, fluted barrel & 8x scope
// ---------------------------------------------------------------------------

namespace sniper_parts {
const float BARREL_Y = 0.014f, BARREL_START = 0.16f;
const Vec3 OPTIC{0.0f, 0.049f, 0.03f};
const Vec3 UNDERBARREL{0.0f, -0.030f, 0.38f};
const Vec3 SIDE{-0.030f, -0.010f, 0.36f};
const Vec3 GRIP{0.0f, -0.080f, -0.088f};
const Vec3 TRIGGER{0.0f, -0.052f, -0.030f};
const Vec3 MAGAZINE{0.0f, -0.066f, 0.065f};
const Vec3 AMMO_TAG{-0.0195f, 0.014f, 0.075f};
const Vec3 CHARM{-0.024f, -0.012f, -0.114f};
const Vec3 HINGE{-0.024f, -0.012f, -0.148f};
constexpr unsigned int FDE = 0x7E623F; // authentic L115A3 Coyote Tan / Flat Dark Earth
} // namespace sniper_parts

void drawSniperStock(WeaponBuilder& b, const std::string& stock, unsigned int plastic) {
    const bool light = stock == "stock_light";
    const bool heavy = stock == "stock_heavy";
    const bool precision = stock == "stock_precision";
    const bool assault = stock == "stock_assault";
    const float d = assault ? 0.024f : (light ? 0.028f : (precision ? 0.052f : (heavy ? 0.044f : 0.040f)));

    // Black folding stock hinge directly behind thumbhole upper bridge
    b.steel({0.0f, -0.010f, -0.150f}, {d + 0.004f, 0.044f, 0.030f}, DARK);
    b.cylinderY({-0.5f * d - 0.002f, -0.010f, -0.150f}, 0.011f, 0.046f, STEEL);

    if (assault) {
        // Compact wire skeleton stock (twin metal rods & slim buttpad)
        b.cylinderZ({-0.014f, -0.012f, -0.255f}, 0.009f, 0.195f, BOLT_METAL, InstanceKind::WeaponBare);
        b.cylinderZ({0.014f, -0.012f, -0.255f}, 0.009f, 0.195f, BOLT_METAL, InstanceKind::WeaponBare);
        b.polymer({0.0f, -0.048f, -0.354f}, {0.034f, 0.104f, 0.018f}, plastic);
        b.polymer({0.0f, -0.048f, -0.366f}, {0.036f, 0.108f, 0.010f}, RUBBER);
        return;
    }

    // Compact thumbhole rear bridge (rises cleanly from grip bottom into buttstock)
    b.polymer({0.0f, -0.095f, -0.184f}, {d - 0.002f, 0.030f, 0.068f}, plastic, rotationX(0.56f));

    if (light) {
        b.polymer({0.0f, -0.010f, -0.295f}, {d, 0.034f, 0.275f}, plastic);
        b.polymer({0.0f, -0.098f, -0.310f}, {d, 0.022f, 0.245f}, plastic, rotationX(0.06f));
        b.cylinderY({0.0f, -0.054f, -0.340f}, 0.012f, 0.082f, DARK);
        b.polymer({0.0f, -0.054f, -0.422f}, {d + 0.002f, 0.128f, 0.026f}, plastic);
    } else if (precision) {
        // Wide benchrest/marksman precision stock with reinforced cheek chassis, bag-rider keel,
        // dual knurled adjustment wheels, heavy rear monopod leg, and reinforced buttpad.
        b.polymer({0.0f, -0.034f, -0.298f}, {d, 0.088f, 0.274f}, plastic);                          // wide benchrest core
        b.polymer({0.0f, -0.034f, -0.298f}, {d + 0.004f, 0.034f, 0.196f}, b.tone(plastic, 0.84f));  // sculpted side flanks
        b.polymer({0.0f, -0.088f, -0.285f}, {d - 0.004f, 0.032f, 0.132f}, plastic);                 // lower belly block
        b.wedge({0.0f, -0.084f, -0.205f}, {d - 0.005f, 0.034f, 0.038f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
        b.polymer({0.0f, -0.086f, -0.412f}, {d - 0.003f, 0.064f, 0.046f}, plastic);                  // heavy rear pillar
        // Flat benchrest bag-rider steel rail along underside
        b.steel({0.0f, -0.106f, -0.285f}, {d - 0.010f, 0.010f, 0.145f}, DARK);
        // Dual knurled precision adjustment wheels (cheek elevation & LOP/buttpad adjustment)
        b.cylinderX({0.0f, 0.004f, -0.258f}, 0.026f, d + 0.010f, STEEL);
        b.cylinderX({0.0f, 0.004f, -0.258f}, 0.012f, d + 0.014f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({0.0f, -0.026f, -0.388f}, 0.028f, d + 0.010f, STEEL);
        b.cylinderX({0.0f, -0.026f, -0.388f}, 0.013f, d + 0.014f, PIN, InstanceKind::WeaponBare);
        // Machined steel side reinforcement rail bars & assembly pins
        b.steel({0.0f, -0.056f, -0.298f}, {d + 0.006f, 0.012f, 0.175f}, DARK, Mat4{}, Shape::Box);
        b.cylinderX({0.0f, -0.018f, -0.205f}, 0.008f, d + 0.006f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({0.0f, -0.074f, -0.402f}, 0.008f, d + 0.006f, PIN, InstanceKind::WeaponBare);
    } else {
        // Massive AICS buttstock like real L115A3
        b.polymer({0.0f, -0.032f, -0.296f}, {d, 0.078f, 0.268f}, plastic);
        b.polymer({0.0f, -0.080f, -0.280f}, {d - 0.002f, 0.030f, 0.120f}, plastic);
        b.wedge({0.0f, -0.080f, -0.205f}, {d - 0.003f, 0.030f, 0.034f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
        b.polymer({0.0f, -0.084f, -0.410f}, {d, 0.056f, 0.038f}, plastic);
        b.cylinderX({0.0f, -0.016f, -0.295f}, 0.022f, d + 0.003f, DARK);
        b.cylinderX({0.0f, -0.016f, -0.295f}, 0.010f, d + 0.005f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({0.0f, -0.018f, -0.215f}, 0.007f, d + 0.003f, DARK);
        b.cylinderX({0.0f, -0.018f, -0.382f}, 0.007f, d + 0.003f, DARK);
        b.cylinderX({0.0f, -0.072f, -0.398f}, 0.007f, d + 0.003f, DARK);
    }

    // Flat black cheek rest on two bare guide rods (elevated padded benchrest riser on stock_precision!)
    const float cheekY = precision ? 0.036f : (heavy ? 0.026f : 0.015f);
    const float cheekH = precision ? 0.024f : (heavy ? 0.020f : 0.014f);
    const float cheekW = precision ? (d + 0.004f) : (d - 0.002f);
    const float cheekL = precision ? 0.168f : 0.155f;
    b.polymer({0.0f, cheekY, -0.320f}, {cheekW, cheekH, cheekL}, RUBBER);
    if (precision) {
        // Contoured padded cushion top cap & side riser lock clamps
        b.polymer({0.0f, cheekY + 0.013f, -0.320f}, {cheekW - 0.008f, 0.006f, cheekL - 0.012f}, 0x262930);
        b.steel({0.0f, 0.014f, -0.320f}, {d - 0.006f, 0.010f, 0.112f}, DARK); // upper riser guide bridge
    }
    const float rodD = precision ? 0.011f : 0.007f;
    const float rodH = precision ? 0.048f : (heavy ? 0.032f : 0.018f);
    const float rodY = precision ? 0.014f : 0.006f;
    b.cylinderY({0.0f, rodY, -0.275f}, rodD, rodH, PIN, InstanceKind::WeaponBare);
    b.cylinderY({0.0f, rodY, -0.365f}, rodD, rodH, PIN, InstanceKind::WeaponBare);
    if (heavy) b.cylinderX({0.010f, 0.026f, -0.255f}, 0.013f, 0.014f, STEEL);

    // Spacers + thick contoured rubber buttpad (reinforced multi-spacer assembly on stock_precision)
    if (precision) {
        b.steel({0.0f, -0.056f, -0.438f}, {d + 0.006f, 0.142f, 0.014f}, STEEL); // machined LOP spacer plate
        b.cylinderZ({0.0f, -0.024f, -0.436f}, 0.012f, 0.024f, PIN, InstanceKind::WeaponBare);
        b.cylinderZ({0.0f, -0.092f, -0.436f}, 0.012f, 0.024f, PIN, InstanceKind::WeaponBare);
        b.polymer({0.0f, -0.056f, -0.459f}, {d + 0.010f, 0.150f, 0.030f}, RUBBER); // reinforced wide buttpad
        for (int i = 0; i < 5; ++i) {
            b.polymer({0.0f, -0.112f + 0.028f * static_cast<float>(i), -0.475f}, {d + 0.002f, 0.007f, 0.005f}, BLACK,
                      Mat4{}, Shape::Box);
        }
        // Heavy benchrest rear monopod support leg with knurled elevation collar & wide footpad
        b.steel({0.0f, -0.098f, -0.365f}, {0.036f, 0.036f, 0.056f}, DARK);                     // monopod mounting yoke
        b.cylinderY({0.0f, -0.128f, -0.365f}, 0.022f, 0.054f, STEEL);                          // heavy outer housing
        b.cylinderY({0.0f, -0.132f, -0.365f}, 0.030f, 0.014f, DARK);                           // knurled elevation dial
        b.cylinderY({0.0f, -0.160f, -0.365f}, 0.014f, 0.034f, PIN, InstanceKind::WeaponBare);  // threaded screw leg
        b.polymer({0.0f, -0.178f, -0.365f}, {0.044f, 0.014f, 0.052f}, RUBBER);                 // wide benchrest footpad
    } else {
        b.polymer({0.0f, -0.056f, -0.434f}, {d + 0.004f, 0.130f, 0.008f}, DARK);
        b.polymer({0.0f, -0.056f, -0.451f}, {d + 0.006f, 0.138f, 0.026f}, RUBBER);
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.098f + 0.028f * static_cast<float>(i), -0.465f}, {d - 0.002f, 0.007f, 0.005f}, BLACK,
                      Mat4{}, Shape::Box);
        }
        if (heavy) {
            // Extendable monopod in lower cutout ahead of buttpad
            b.cylinderY({0.0f, -0.105f, -0.365f}, 0.014f, 0.068f, DARK);
            b.cylinderY({0.0f, -0.142f, -0.365f}, 0.024f, 0.010f, STEEL);
            b.cylinderY({0.0f, -0.152f, -0.365f}, 0.030f, 0.010f, RUBBER, InstanceKind::WeaponPolymer);
        }
    }
}

void buildSniper(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int plastic = sniper_parts::FDE, receiver = STEEL;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    if (cosmetic == "camo") {
        plastic = t.colorOf(Slot::Cosmetic, sniper_parts::FDE);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool semiAuto = conv == "semi_auto", straightPull = conv == "straight_pull";

    // --- FDE AICS chassis (slim forend, angled transition to magwell, round receiver) ---
    b.polymer({0.0f, -0.024f, 0.015f}, {0.048f, 0.046f, 0.300f}, plastic);
    b.wedge({0.0f, -0.036f, 0.210f}, {0.044f, 0.024f, 0.095f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
    b.polymer({0.0f, -0.012f, 0.315f}, {0.044f, 0.034f, 0.320f}, plastic);
    b.wedge({0.0f, -0.016f, 0.484f}, {0.042f, 0.026f, 0.022f}, plastic, rotationY(PI), InstanceKind::WeaponPolymer);
    b.cylinderX({0.0f, -0.008f, 0.458f}, 0.013f, 0.0455f, DARK); // front sling socket
    b.cylinderZ({0.0f, -0.015f, 0.494f}, 0.010f, 0.012f, PIN, InstanceKind::WeaponBare); // bipod spigot
    b.steel({0.0f, -0.031f, 0.365f}, {0.024f, 0.005f, 0.200f}, DARK);
    for (float z : {-0.085f, -0.005f, 0.130f, 0.295f, 0.415f}) {
        b.cylinderX({0.0f, -0.016f, z}, 0.0065f, 0.0486f, DARK);
    }

    // Round + side-milled black steel receiver with bare engraved flank
    b.steel({0.0f, 0.014f, 0.040f}, {0.036f, 0.038f, 0.242f}, receiver);
    b.cylinderZ({0.0f, 0.026f, 0.040f}, 0.035f, 0.240f, receiver);
    b.bare({-0.0185f, 0.014f, 0.045f}, {0.0015f, 0.011f, 0.115f}, PIN, Mat4{}, Shape::Box);
    b.steel({0.0f, 0.042f, 0.040f}, {0.022f, 0.009f, 0.270f}, DARK);
    drawRailNotches(b, 0.0475f, -0.075f, 0.155f, 0.018f);

    model.ejectionPort = {0.020f, 0.024f, 0.050f};
    b.part({0.0185f, 0.024f, 0.050f}, {0.002f, 0.017f, 0.062f}, BLACK, Mat4{}, InstanceKind::Normal);

    // --- Bolt with bare fluted body & bolt handle -------------------------
    float handKnob = 0.0f, lift = 0.0f, back = 0.0f;
    if (semiAuto) {
        back = pose.bolt;
    } else {
        const float p = pose.pumpRatio;
        handKnob = smoothstep(p / 0.25f);
        lift = smoothstep((p - 0.15f) / 0.25f);
        back = smoothstep((p - 0.35f) / 0.65f);
        handKnob = std::max(handKnob, pose.handCharging);
        // Decoupled bolt lift/pull/push/lock during empty reload (fallback to chargingHandle when boltLift unset).
        const float reloadLift = (pose.boltLift > 0.0f || pose.handCharging > 0.0f) ? pose.boltLift : pose.chargingHandle;
        lift = std::max(lift, reloadLift);
        back = std::max(back, pose.chargingHandle);
        if (straightPull) lift = 0.0f;
    }
    const float stroke = 0.105f * std::clamp(back, 0.0f, 1.0f);
    b.cylinderZ({0.0f, sniper_parts::BARREL_Y, -0.094f - stroke}, 0.030f, 0.026f, DARK); // bolt shroud
    b.cylinderZ({0.0f, sniper_parts::BARREL_Y, -0.109f - stroke}, 0.008f, 0.006f, 0xC8372B); // red cocking indicator
    if (stroke > 0.001f) b.cylinderZ({0.0f, sniper_parts::BARREL_Y, -0.081f - 0.5f * stroke}, 0.022f, stroke, BOLT_METAL, InstanceKind::WeaponBare);
    if (stroke < 0.055f) b.bare({0.0190f, 0.025f, 0.062f - stroke}, {0.0025f, 0.012f, 0.026f}, BOLT_METAL, Mat4{}, Shape::Box);
    Vec3 knob{0.07f, 0.0f, -0.06f};
    if (semiAuto) {
        b.steel({0.020f, 0.022f, 0.120f}, {0.014f, 0.010f, 0.022f}, STEEL);
        b.steel({0.0f, 0.036f, -0.010f}, {0.030f, 0.008f, 0.12f}, BRONZE);
        b.steel({0.0f, -0.048f, 0.065f}, {0.040f, 0.010f, 0.095f}, BRONZE);
    } else {
        const Vec3 pivot{0.016f, sniper_parts::BARREL_Y, -0.052f - stroke};
        const Mat4 handle = translation(pivot) * rotationZ(straightPull ? -0.10f : -0.55f + 1.40f * lift);
        b.raw(handle * translation({0.028f, 0.0f, 0.0f}) * rotationZ(0.5f * PI) * scaling({0.009f, 0.056f, 0.009f}),
              BOLT_METAL, InstanceKind::WeaponBare, Shape::Cylinder);
        if (straightPull) {
            b.raw(handle * translation({0.060f, 0.0f, 0.0f}) * scaling({0.026f, 0.026f, 0.026f}), BRONZE,
                  InstanceKind::WeaponBare, Shape::Bevel);
            b.steel({0.0f, 0.040f, -0.060f - stroke}, {0.026f, 0.010f, 0.050f}, BRONZE);
        } else {
            b.raw(handle * translation({0.060f, 0.0f, 0.0f}) * scaling({0.022f, 0.022f, 0.022f}), RUBBER,
                  InstanceKind::WeaponPolymer, Shape::Bevel);
        }
        knob = transformPoint(handle, {0.060f, 0.0f, 0.0f});
    }

    // --- Barrel: heavy fluted match barrel with 3-chamber brake -----------
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.66f, barrelThick = 0.026f;
    if (barrel == "barrel_short") barrelLen = 0.50f;
    else if (barrel == "barrel_carbon") {
        barrelLen = 0.54f;
        barrelThick = 0.024f;
    } else if (barrel == "barrel_long") barrelLen = 0.78f;
    else if (barrel == "barrel_heavy") barrelThick = 0.034f;
    const float barrelEnd = sniper_parts::BARREL_START + barrelLen;
    b.cylinderZ({0.0f, sniper_parts::BARREL_Y, sniper_parts::BARREL_START + 0.030f}, barrelThick + 0.008f, 0.060f, DARK);
    b.cylinderZ({0.0f, sniper_parts::BARREL_Y, sniper_parts::BARREL_START + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : DARK);
    if (barrel == "barrel_carbon") {
        for (int i = 0; i < 4; ++i) {
            b.cylinderZ({0.0f, sniper_parts::BARREL_Y, sniper_parts::BARREL_START + 0.25f + 0.065f * static_cast<float>(i)},
                        barrelThick + 0.0025f, 0.005f, BOLT_METAL, InstanceKind::WeaponBare);
        }
    }
    {
        const float from = sniper_parts::BARREL_START + 0.24f, to = barrelEnd - 0.08f, center = 0.5f * (from + to), l = to - from;
        const float r = 0.5f * barrelThick + 0.0004f;
        b.part({r, sniper_parts::BARREL_Y, center}, {0.002f, 0.006f, l}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({-r, sniper_parts::BARREL_Y, center}, {0.002f, 0.006f, l}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, sniper_parts::BARREL_Y + r, center}, {0.006f, 0.002f, l}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, sniper_parts::BARREL_Y - r, center}, {0.006f, 0.002f, l}, BLACK, Mat4{}, InstanceKind::Normal);
    }
    if (semiAuto) {
        b.steel({0.0f, sniper_parts::BARREL_Y - 0.004f, 0.52f}, {0.034f, 0.044f, 0.030f}, DARK);
    }
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (muzzle.empty()) {
        b.cylinderZ({0.0f, sniper_parts::BARREL_Y, barrelEnd + 0.004f}, barrelThick + 0.005f, 0.009f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, sniper_parts::BARREL_Y, barrelEnd + 0.038f}, {0.040f, 0.032f, 0.068f}, STEEL);
        for (int i = 0; i < 3; ++i) {
            b.part({0.0f, sniper_parts::BARREL_Y, barrelEnd + 0.018f + 0.019f * static_cast<float>(i)}, {0.043f, 0.012f, 0.008f},
                   BLACK, Mat4{}, InstanceKind::Normal);
        }
        b.cylinderZ({0.0f, sniper_parts::BARREL_Y, barrelEnd + 0.073f}, 0.016f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, sniper_parts::BARREL_Y, barrelEnd + 0.072f};
    } else {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, sniper_parts::BARREL_Y, barrelEnd}, 1.3f));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    }

    // --- Stock, integrated lower grip bridge, FDE trigger guard, grip, trigger ---
    b.polymer({0.0f, -0.114f, -0.132f}, {0.036f, 0.026f, 0.068f}, plastic);
    b.polymer({0.0f, -0.074f, -0.025f}, {0.018f, 0.007f, 0.062f}, plastic);
    b.polymer({0.0f, -0.058f, 0.006f}, {0.018f, 0.034f, 0.008f}, plastic, rotationX(0.18f));
    const std::string& stock = t.model(Slot::Stock);
    if (stock == "no_stock") {
        b.setBasis(translation(sniper_parts::HINGE) * rotationY(PI) * translation(sniper_parts::HINGE * -1.0f));
        drawSniperStock(b, "", plastic);
        b.resetBasis();
    } else if (pose.stockVisible) {
        drawSniperStock(b, stock, plastic);
    }
    b.setBasis(offsetBox(M4_GRIP, sniper_parts::GRIP, 1.05f));
    drawGrip(b, t.model(Slot::Grip), plastic);
    b.setBasis(offsetBox(M4_TRIGGER, sniper_parts::TRIGGER));
    drawTrigger(b, t.model(Slot::Trigger));
    b.resetBasis();
    if (const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger))) {
        b.cylinderX({-0.0280f, -0.030f, -0.030f}, 0.014f, 0.004f, triggerAccent);
        b.steel({-0.0280f, -0.030f, -0.010f}, {0.004f, 0.007f, 0.026f}, triggerAccent, Mat4{}, Shape::Box);
    }

    // --- Fixed 8x precision scope with smooth transitions -----------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        const float y = 0.096f, mz = 0.030f;
        b.cylinderZ({0.0f, y, mz}, 0.033f, 0.295f, DARK);                                   // 34mm main tube
        b.cylinderZ({0.0f, y, mz + 0.146f}, 0.043f, 0.020f, DARK);
        b.cylinderZ({0.0f, y, mz + 0.188f}, 0.054f, 0.070f, DARK);
        b.cylinderZ({0.0f, y, mz + 0.223f}, 0.047f, 0.004f, GLASS, InstanceKind::Glass);
        b.cylinderZ({0.0f, y, mz - 0.146f}, 0.040f, 0.016f, STEEL);
        b.steel({0.018f, y + 0.016f, mz - 0.146f}, {0.006f, 0.016f, 0.006f}, PIN, rotationZ(-0.6f)); // throw lever
        b.cylinderZ({0.0f, y, mz - 0.172f}, 0.044f, 0.042f, DARK);
        b.cylinderZ({0.0f, y, mz - 0.196f}, 0.047f, 0.012f, RUBBER, InstanceKind::WeaponPolymer);
        b.cylinderZ({0.0f, y, mz - 0.2025f}, 0.041f, 0.002f, BLACK, InstanceKind::Normal);
        b.cylinderZ({0.0f, y, mz - 0.2035f}, 0.037f, 0.003f, GLASS, InstanceKind::Glass);
        // Turrets with silver index rings
        b.cylinderY({0.0f, y + 0.026f, mz + 0.02f}, 0.024f, 0.022f, STEEL);
        b.cylinderY({0.0f, y + 0.019f, mz + 0.02f}, 0.0252f, 0.003f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({0.026f, y, mz + 0.02f}, 0.024f, 0.022f, STEEL);
        b.cylinderX({0.019f, y, mz + 0.02f}, 0.0252f, 0.003f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({-0.026f, y, mz + 0.02f}, 0.022f, 0.020f, DARK); // parallax
        b.cylinderX({-0.019f, y, mz + 0.02f}, 0.0232f, 0.0025f, PIN, InstanceKind::WeaponBare);
        // Heavy scope rings with clamp screws
        for (float z : {mz - 0.070f, mz + 0.100f}) {
            b.steel({0.0f, 0.063f, z}, {0.028f, 0.026f, 0.022f}, STEEL);
            b.cylinderZ({0.0f, y, z}, 0.041f, 0.022f, STEEL);
            b.cylinderX({-0.016f, 0.058f, z}, 0.007f, 0.005f, PIN, InstanceKind::WeaponBare);
            b.cylinderY({-0.019f, y + 0.015f, z}, 0.005f, 0.012f, PIN, InstanceKind::WeaponBare);
            b.cylinderY({0.019f, y + 0.015f, z}, 0.005f, 0.012f, PIN, InstanceKind::WeaponBare);
        }
        model.sightHeight = y;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, sniper_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- Magazine (5 rounds, extended 10, compact 3, fast mag): bare steel box mag ---
    const float drop = pose.magDrop;
    const bool extended = t.model(Slot::Magazine) == "mag_extended";
    const bool compact = t.model(Slot::Magazine) == "mag_compact";
    const bool fastMag = t.model(Slot::Magazine) == "mag_fast";
    const float height = extended ? 0.116f : (compact ? 0.044f : 0.070f);
    const float top = sniper_parts::MAGAZINE.y + 0.030f, bottom = top - height;
    const Vec3 magPivot{0.0f, top, sniper_parts::MAGAZINE.z};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.03f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    if (!pose.magRemoved) {
        if (magMoving) b.setBasis(magMat);
        b.bare(Vec3{0.0f, 0.5f * (top + bottom), sniper_parts::MAGAZINE.z}, {0.029f, height, 0.084f}, 0x767C84);
        b.steel(Vec3{0.0f, 0.5f * (top + bottom), sniper_parts::MAGAZINE.z}, {0.031f, height - 0.018f, 0.014f}, STEEL,
                Mat4{}, Shape::Box);
        if (fastMag) {
            // Flared rubberized fast-reload bumper + sculpted accent Ranger pull loop
            constexpr unsigned int LOOP_ACCENT = 0xD4682A;
            b.polymer(Vec3{0.0f, bottom - 0.006f, sniper_parts::MAGAZINE.z}, {0.040f, 0.014f, 0.096f}, RUBBER);
            b.polymer(Vec3{0.0f, bottom - 0.019f, sniper_parts::MAGAZINE.z + 0.022f}, {0.022f, 0.018f, 0.007f},
                      LOOP_ACCENT);
            b.polymer(Vec3{0.0f, bottom - 0.019f, sniper_parts::MAGAZINE.z - 0.022f}, {0.022f, 0.018f, 0.007f},
                      LOOP_ACCENT);
            b.polymer(Vec3{0.0f, bottom - 0.028f, sniper_parts::MAGAZINE.z}, {0.024f, 0.007f, 0.052f}, LOOP_ACCENT);
            if (t.has(Slot::Ammo)) {
                b.polymer(Vec3{0.0f, bottom + 0.014f, sniper_parts::MAGAZINE.z}, {0.033f, 0.009f, 0.088f},
                          t.colorOf(Slot::Ammo, 0xC8A23C));
            }
        } else {
            b.steel(Vec3{0.0f, bottom - 0.004f, sniper_parts::MAGAZINE.z}, {0.033f, 0.009f, 0.088f}, DARK);
            if (t.has(Slot::Ammo)) {
                b.polymer(Vec3{0.0f, bottom - 0.010f, sniper_parts::MAGAZINE.z}, {0.026f, 0.006f, 0.060f},
                          t.colorOf(Slot::Ammo, 0xC8A23C));
            }
        }
        if (magMoving) b.resetBasis();
    }
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, sniper_parts::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- Underbarrel (bipod), side rail, charm ----------------------------
    b.setBasis(offsetBox(M4_UNDERBARREL, sniper_parts::UNDERBARREL, 1.15f));
    drawUnderbarrel(b, model, t.model(Slot::Underbarrel), pose.bipodRatio, plastic);
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, sniper_parts::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        // When the stock is folded onto the left side of the chassis (no_stock), shift the charm mount
        // forward onto the forend ahead of the folded buttpad so it never clips into the folded stock.
        const Vec3 charmWall = (stock == "no_stock") ? Vec3{-0.022f, -0.010f, 0.205f} : sniper_parts::CHARM;
        drawCharmAt(b, charmWall, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- Hands: right on grip (or bolt knob), left under forend ------------
    if (pose.hands) {
        Vec3 rightHand = sniper_parts::GRIP + Vec3{0.004f, 0.006f, 0.007f};
        if (handKnob > 0.0f) rightHand = lerp(rightHand, knob + Vec3{0.012f, -0.014f, -0.012f}, handKnob);
        Vec3 leftHand{-0.004f, -0.050f, 0.30f};
        if (pose.handDrop >= 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.010f, bottom - 0.016f, sniper_parts::MAGAZINE.z}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            leftHand = lerp(leftHand, magGrip, hMag);
        } else if (drop > 0.0f) {
            const float toMag = smoothstep(drop * 2.5f);
            leftHand = lerp(leftHand, transformPoint(magMat, {-0.004f, bottom - 0.022f, sniper_parts::MAGAZINE.z}), toMag);
        }
        drawLongGunHands(b, rightHand, leftHand);
    }
}

Vec3 slotAnchorSniper(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.130f, 0.03f};
    case Slot::Muzzle: return {0.0f, sniper_parts::BARREL_Y, 0.86f};
    case Slot::Barrel: return {0.0f, 0.045f, 0.62f};
    case Slot::Underbarrel: return {0.0f, -0.075f, 0.47f};
    case Slot::Magazine: return {0.0f, -0.125f, 0.065f};
    case Slot::Ammo: return {-0.024f, 0.014f, 0.075f};
    case Slot::Stock: return {0.0f, -0.010f, -0.34f};
    case Slot::Grip: return {0.0f, -0.125f, -0.10f};
    case Slot::SideRail: return {-0.036f, -0.010f, 0.36f};
    case Slot::Trigger: return {0.0f, -0.062f, -0.030f};
    case Slot::ConversionKit: return {0.075f, 0.0f, -0.06f};
    case Slot::Cosmetic: return {0.0f, -0.020f, 0.30f};
    case Slot::Charm: return sniper_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
