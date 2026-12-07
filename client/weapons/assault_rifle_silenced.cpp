#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 9. Silenced Assault Rifle (AS VAL): compact AK steel receiver, tapered
//    black polymer handguard with sling loop, thick cylindrical integral
//    suppressor with rear/front sights, ribbed 20-round polymer magazine,
//    tubular folding stock (and VSS laminated thumbhole stock on stock_heavy!)
// ---------------------------------------------------------------------------

// Rear dimensions measured from a side-profile photo of a real AS VAL (25.11.2026): tall receiver with
// integrated trigger guard, AK pistol grip directly on receiver, hinge at receiver rear, and a skeleton
// folding stock with straight top rail, lower tube (angled down from hinge to buttpad), angled strut, and buttpad.
namespace asval_parts {
const float BARREL_Y = 0.012f, BARREL_START = 0.218f;
const float RECEIVER_BACK = -0.121f, RECEIVER_BOTTOM = -0.031f;
const Vec3 OPTIC{0.0f, 0.052f, -0.010f};
const Vec3 UNDERBARREL{0.0f, -0.018f, 0.285f};
const Vec3 SIDE{-0.026f, 0.012f, 0.290f};
const Vec3 STOCK{0.0f, 0.002f, -0.125f};
const Vec3 GRIP{0.0f, -0.081f, -0.085f};
const float GRIP_TILT = 0.24f; // bottom angled back (AK grip, slightly steeper than M4 grip)
const Vec3 TRIGGER{0.0f, -0.041f, -0.023f};
const Vec3 AMMO_TAG{-0.021f, 0.010f, 0.040f};
const Vec3 CHARM{-0.018f, -0.004f, -0.108f};
const Vec3 HINGE{-0.0175f, 0.002f, -0.146f}; // folding stock pivot (flush with hinge pin)
constexpr unsigned int VSS_WOOD = 0x9E7246;  // warm Russian laminated wood (VSS Vintorez stock)
} // namespace asval_parts

// Folding stock unfolded (without the receiver hinge block, which stays in place when folded).
void drawValFoldingStock(WeaponBuilder& b, unsigned int color) {
    const unsigned int groove = b.isCamoed() ? BLACK : darken(color, 0.5f);
    // Stock hinge block with release button on left
    b.steel({0.0f, 0.001f, -0.159f}, {0.026f, 0.036f, 0.026f}, color);
    b.cylinderX({-0.0135f, 0.004f, -0.160f}, 0.008f, 0.003f, PIN, InstanceKind::WeaponBare);
    // Straight top rail (stamped U-channel, groove on both sides) from hinge to buttpad
    b.steel({0.0f, 0.0105f, -0.2595f}, {0.012f, 0.009f, 0.175f}, color);
    b.part({-0.0062f, 0.0105f, -0.259f}, {0.0008f, 0.0028f, 0.160f}, groove, Mat4{}, InstanceKind::Normal);
    b.part({0.0062f, 0.0105f, -0.259f}, {0.0008f, 0.0028f, 0.160f}, groove, Mat4{}, InstanceKind::Normal);
    // Lower tube: exits hinge under top rail, bends down and runs diagonally to buttpad toe
    const Vec3 tubeStart{0.0f, -0.010f, -0.168f}, bend{0.0f, -0.017f, -0.196f}, tubeEnd{0.0f, -0.088f, -0.346f};
    b.tube(tubeStart, bend, 0.011f, color);
    b.cylinderX(bend, 0.011f, 0.011f, color);
    b.tube(bend, tubeEnd, 0.011f, color);
    // Angled strut between top rail and lower tube (with lightening slot), further back at top than bottom
    const Vec3 strutTop{0.0f, 0.008f, -0.258f}, strutBot{0.0f, -0.038f, -0.244f};
    b.strut(strutTop, strutBot, 0.009f, 0.016f, color);
    b.strut(lerp(strutTop, strutBot, 0.22f), lerp(strutTop, strutBot, 0.78f), 0.0095f, 0.005f, groove,
            InstanceKind::Normal);
    // Buttpad: steel frame and ribbed rubber pad
    b.steel({0.0f, -0.0415f, -0.352f}, {0.026f, 0.112f, 0.012f}, color);
    b.polymer({0.0f, -0.0415f, -0.3625f}, {0.030f, 0.114f, 0.010f}, RUBBER);
    for (int i = 0; i < 6; ++i) {
        b.polymer({0.0f, -0.087f + 0.018f * static_cast<float>(i), -0.3683f}, {0.026f, 0.0035f, 0.003f}, BLACK, Mat4{},
                  Shape::Box);
    }
}

// AK pistol grip of the AS VAL (when grip slot is empty): smooth grip with fine checkered panel,
// palm swell, wider heel, and top grip tang sitting flush against receiver.
void drawValGrip(WeaponBuilder& b, unsigned int plastic, unsigned int panel) {
    b.polymer({0.0f, asval_parts::RECEIVER_BOTTOM - 0.0085f, -0.077f}, {0.030f, 0.017f, 0.050f}, plastic); // grip tang
    const Mat4 pose = translation(asval_parts::GRIP) * rotationX(asval_parts::GRIP_TILT);
    auto inGrip = [&](Vec3 center, Vec3 size, unsigned int color, const Mat4& rot = Mat4{}) {
        b.part(transformPoint(pose, center), size, color, rotationX(asval_parts::GRIP_TILT) * rot,
               InstanceKind::WeaponPolymer, Shape::Bevel);
    };
    inGrip({0.0f, 0.0f, 0.0f}, {0.030f, 0.094f, 0.040f}, plastic);
    inGrip({0.0f, -0.006f, 0.001f}, {0.0308f, 0.050f, 0.024f}, panel); // fine checkered panel (also carries skin)
    inGrip({0.0f, -0.018f, -0.020f}, {0.029f, 0.052f, 0.010f}, plastic, rotationX(0.10f)); // rear palm swell
    inGrip({0.0f, -0.048f, -0.006f}, {0.032f, 0.009f, 0.052f}, plastic, rotationX(-0.16f)); // heel, wider at rear
}

void buildAssaultRifleSilenced(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int plastic = 0x292C31, receiver = 0x22262B;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    if (camoed) {
        plastic = t.colorOf(Slot::Cosmetic, 0x292C31);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool vssConversion = conv == "caliber";
    const bool sr3m = conv == "val_sr3m";

    // --- Tall, milled AK/AS-VAL steel receiver (bottom to grip tang, rear to hinge) ----------
    const float receiverFront = 0.087f;
    b.steel({0.0f, 0.5f * (0.027f + asval_parts::RECEIVER_BOTTOM), 0.5f * (receiverFront + asval_parts::RECEIVER_BACK)},
            {0.036f, 0.027f - asval_parts::RECEIVER_BOTTOM, receiverFront - asval_parts::RECEIVER_BACK}, receiver);
    // Rounded stamped dust cover on top with cross ribs + rear push button
    b.cylinderZ({0.0f, 0.026f, -0.019f}, 0.032f, 0.196f, receiver);
    for (int i = 0; i < 3; ++i) {
        b.steel({0.0f, 0.036f, -0.065f + 0.045f * static_cast<float>(i)}, {0.024f, 0.003f, 0.014f},
                b.tone(receiver, 0.80f), Mat4{}, Shape::Box);
    }
    b.steel({0.0f, 0.022f, -0.123f}, {0.014f, 0.014f, 0.010f}, STEEL); // dust cover release
    // Seam between dust cover and receiver on both sides, stamped longitudinal grooves on left
    const unsigned int seam = camoed ? BLACK : darken(receiver, 0.55f);
    for (float x : {-0.0183f, 0.0183f}) {
        b.part({x, 0.004f, -0.017f}, {0.0012f, 0.0016f, 0.200f}, seam, Mat4{}, InstanceKind::Normal);
    }
    for (float z : {0.060f, 0.024f, -0.020f, -0.064f}) {
        b.part({-0.0183f, -0.013f, z}, {0.0012f, 0.0035f, 0.026f}, seam, Mat4{}, InstanceKind::Normal);
    }
    // Magwell under receiver (signature AS-VAL trapezoid); trigger guard sits right behind it
    b.steel({0.0f, -0.028f, 0.048f}, {0.038f, 0.028f, 0.072f}, receiver);
    // Rear guard post: closes trigger guard toward grip
    b.steel({0.0f, -0.045f, -0.0545f}, {0.0094f, 0.028f, 0.012f}, receiver);

    // Right: ejection port, bare bolt, AK safety lever & charging handle
    model.ejectionPort = {0.020f, 0.016f, 0.018f};
    b.part({0.0185f, 0.016f, 0.018f}, {0.002f, 0.015f, 0.064f}, BLACK, Mat4{}, InstanceKind::Normal);
    const float boltStroke = 0.046f * std::max(pose.bolt, pose.chargingHandle);
    b.bare({0.0195f, 0.016f, 0.038f - boltStroke}, {0.0028f, 0.012f, 0.028f}, BOLT_METAL, Mat4{}, Shape::Box);
    const Vec3 chargingHandle{0.027f, 0.016f, 0.045f - boltStroke};
    b.cylinderX(chargingHandle, 0.007f, 0.018f, DARK);
    b.steel({0.020f, -0.004f, -0.040f}, {0.004f, 0.011f, 0.072f}, DARK, rotationX(-0.08f)); // AK safety

    // Left: Russian dovetail side mount plate
    b.steel({-0.020f, 0.004f, -0.026f}, {0.005f, 0.018f, 0.088f}, DARK);
    b.cylinderX({-0.0225f, 0.004f, -0.056f}, 0.005f, 0.003f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({-0.0225f, 0.004f, 0.004f}, 0.005f, 0.003f, PIN, InstanceKind::WeaponBare);

    // --- Tapered black polymer handguard + front steel sling loop ------------
    b.polymer({0.0f, 0.008f, 0.154f}, {0.042f, 0.036f, 0.136f}, plastic);
    // Signature trapezoidal lower edge (deeper at magwell, rises cleanly forward!)
    b.wedge({0.0f, -0.020f, 0.154f}, {0.040f, 0.020f, 0.134f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
    // Silver sling loop under front of handguard
    b.cylinderX({0.0f, -0.015f, 0.214f}, 0.014f, 0.010f, PIN, InstanceKind::WeaponBare);
    b.steel({0.0f, -0.010f, 0.214f}, {0.018f, 0.012f, 0.014f}, STEEL);

    // --- Thick cylindrical integral suppressor (or SR-3M exposed compact barrel!) -----------
    const std::string& barrel = t.model(Slot::Barrel);
    float suppLen = 0.345f, suppThick = 0.0365f;
    if (barrel == "barrel_short") suppLen = 0.235f;
    else if (barrel == "barrel_carbon") {
        suppLen = 0.265f;
        suppThick = 0.0335f;
    } else if (barrel == "barrel_long") suppLen = 0.445f;
    else if (barrel == "barrel_heavy") suppThick = 0.043f;
    if (vssConversion) suppLen += 0.030f;

    float barrelEnd = asval_parts::BARREL_START + suppLen;
    const float rearSightZ = asval_parts::BARREL_START + 0.042f;
    float frontSightZ = barrelEnd - 0.022f;
    const bool lowOptic =
        t.model(Slot::Optic) == "red_dot" || t.model(Slot::Optic) == "holo" || t.model(Slot::Optic) == "optic_micro";
    const float frontSightH = lowOptic ? 0.012f : 0.018f;
    float sightTopRef = asval_parts::BARREL_Y + 0.5f * suppThick;

    if (sr3m) {
        // SR-3M CQB conversion: vented steel front trunnion, compact exposed barrel, gas tube,
        // raised front sight block & slotted CQB flash hider (no integral suppressor!).
        float expLen = 0.165f;
        float expDiam = 0.017f;
        if (barrel == "barrel_short") expLen = 0.125f;
        else if (barrel == "barrel_carbon") {
            expLen = 0.145f;
            expDiam = 0.019f;
        } else if (barrel == "barrel_long") expLen = 0.240f;
        else if (barrel == "barrel_heavy") expDiam = 0.023f;
        barrelEnd = asval_parts::BARREL_START + expLen;
        frontSightZ = barrelEnd - 0.038f;

        // Reinforced vented SR-3M handguard front ferrule & side slots
        b.steel({0.0f, 0.008f, asval_parts::BARREL_START + 0.006f}, {0.043f, 0.038f, 0.020f}, DARK);
        // Exposed barrel + upper gas tube
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, asval_parts::BARREL_START + 0.5f * expLen}, expDiam, expLen,
                    barrel == "barrel_carbon" ? 0x22252A : DARK);
        const float gasLen = std::max(expLen - 0.040f, 0.075f);
        b.cylinderZ({0.0f, asval_parts::BARREL_Y + 0.017f, asval_parts::BARREL_START + 0.5f * gasLen}, 0.014f, gasLen,
                    receiver);
        // Compact tangent rear sight bridge on upper gas block
        b.steel({0.0f, asval_parts::BARREL_Y + 0.025f, rearSightZ - 0.010f}, {0.020f, 0.011f, 0.032f}, DARK);
        // Signature SR-3M combination gas block & front sight tower near muzzle
        b.steel({0.0f, asval_parts::BARREL_Y + 0.010f, frontSightZ}, {0.022f, 0.038f, 0.026f}, DARK);
        b.steel({0.0f, asval_parts::BARREL_Y + 0.028f + 0.5f * frontSightH, frontSightZ}, {0.013f, frontSightH, 0.018f},
                DARK);
        sightTopRef = asval_parts::BARREL_Y + 0.028f;
        // Slotted SR-3M CQB flash hider
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, barrelEnd + 0.015f}, expDiam + 0.007f, 0.034f, STEEL);
        b.part({0.0f, asval_parts::BARREL_Y, barrelEnd + 0.018f}, {expDiam + 0.0085f, 0.005f, 0.018f}, BLACK, Mat4{},
               InstanceKind::Normal);
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, barrelEnd + 0.033f}, 0.010f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, asval_parts::BARREL_Y, barrelEnd + 0.036f};
        // Integrated SR-3M folding foregrip under handguard (hidden if another underbarrel is equipped)
        if (t.model(Slot::Underbarrel).empty()) {
            b.steel({0.0f, -0.018f, 0.188f}, {0.026f, 0.014f, 0.034f}, DARK); // folding hinge lug
            b.cylinderX({0.0f, -0.022f, 0.188f}, 0.008f, 0.030f, PIN, InstanceKind::WeaponBare);
            b.polymer({0.0f, -0.056f, 0.194f}, {0.024f, 0.068f, 0.030f}, plastic, rotationX(-0.18f));
            for (int r = 0; r < 3; ++r) {
                b.polymer({0.0f, -0.042f - 0.014f * static_cast<float>(r), 0.192f + 0.0025f * static_cast<float>(r)},
                          {0.026f, 0.004f, 0.024f}, b.tone(plastic, 0.72f), rotationX(-0.18f), Shape::Box);
            }
        }
    } else {
        // Rear suppressor section (dark steel) + front sleeve (slightly stepped)
        const float split = asval_parts::BARREL_START + 0.44f * suppLen;
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, 0.5f * (asval_parts::BARREL_START + split)}, suppThick,
                    split - asval_parts::BARREL_START, receiver);
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, split}, suppThick + 0.0025f, 0.010f,
                    vssConversion ? BRONZE : DARK); // locking collar
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, 0.5f * (split + barrelEnd)}, suppThick - 0.001f, barrelEnd - split,
                    camoed ? plastic : 0x2B2F35);
        // Endcap & muzzle bore
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, barrelEnd - 0.004f}, suppThick - 0.003f, 0.008f, DARK);
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, barrelEnd + 0.001f}, 0.013f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, asval_parts::BARREL_Y, barrelEnd + 0.004f};

        // Tangent rear sight directly on suppressor ahead of handguard + front sight tower at muzzle
        b.steel({0.0f, asval_parts::BARREL_Y + 0.5f * suppThick + 0.004f, rearSightZ}, {0.020f, 0.010f, 0.034f}, DARK);
        b.steel({0.0f, asval_parts::BARREL_Y + 0.5f * suppThick + 0.5f * frontSightH, frontSightZ},
                {0.013f, frontSightH, 0.018f}, DARK);
    }

    // --- Stock: default = folding stock, no_stock = folded, stock_heavy = VSS wood stock ---
    const std::string& stock = t.model(Slot::Stock);
    if (stock.empty() || stock == "no_stock") {
        // Hinge block at receiver rear (remains when stock is folded): upper block and
        // lower latch with seam, vertical hinge pin on left
        b.steel({0.0f, 0.5f * (0.019f + asval_parts::RECEIVER_BOTTOM), -0.1335f},
                {0.032f, 0.019f - asval_parts::RECEIVER_BOTTOM, 0.025f}, receiver);
        b.part({0.0f, -0.019f, -0.1335f}, {0.0325f, 0.0025f, 0.0255f}, seam, Mat4{}, InstanceKind::Normal);
        b.cylinderY({-0.0175f, 0.0015f, asval_parts::HINGE.z}, 0.010f, 0.040f, receiver);
        b.cylinderY({-0.0175f, 0.0225f, asval_parts::HINGE.z}, 0.006f, 0.003f, PIN, InstanceKind::WeaponBare);
    }
    if (stock == "no_stock") {
        // Skeleton stock folded to left side of receiver!
        b.setBasis(translation(asval_parts::HINGE) * rotationY(PI) * translation(asval_parts::HINGE * -1.0f));
        drawValFoldingStock(b, receiver);
        b.resetBasis();
    } else if (pose.stockVisible) {
        if (stock.empty()) {
            drawValFoldingStock(b, receiver);
        } else if (stock == "stock_heavy") {
            // VSS Vintorez laminated wood thumbhole stock
            const unsigned int wood = camoed ? plastic : asval_parts::VSS_WOOD;
            const unsigned int woodDark = b.tone(wood, 0.78f);
            // Upper spine from receiver to buttpad
            b.polymer({0.0f, 0.002f, -0.236f}, {0.036f, 0.034f, 0.230f}, wood);
            // Lower thumbhole bridge from grip bottom cleanly back to heel
            b.polymer({0.0f, -0.098f, -0.216f}, {0.034f, 0.024f, 0.232f}, wood, rotationX(0.05f));
            // Rear wood butt block + center strut in thumbhole
            b.polymer({0.0f, -0.044f, -0.326f}, {0.038f, 0.114f, 0.056f}, wood);
            b.polymer({0.0f, -0.048f, -0.228f}, {0.030f, 0.088f, 0.026f}, woodDark);
            // Contoured black rubber buttpad
            b.polymer({0.0f, -0.044f, -0.360f}, {0.040f, 0.118f, 0.018f}, RUBBER);
            for (int i = 0; i < 4; ++i) {
                b.polymer({0.0f, -0.084f + 0.026f * static_cast<float>(i), -0.371f}, {0.034f, 0.007f, 0.005f}, BLACK,
                          Mat4{}, Shape::Box);
            }
        } else {
            b.setBasis(offsetBox(M4_STOCK, asval_parts::STOCK));
            drawStock(b, stock, plastic);
            b.resetBasis();
        }
    }

    // --- Pistol grip & trigger -------------------------------------------------
    const std::string& grip = t.model(Slot::Grip);
    if (stock == "stock_heavy" && grip.empty()) {
        // Integrated wood grip area for VSS thumbhole stock
        const unsigned int wood = camoed ? plastic : asval_parts::VSS_WOOD;
        b.polymer({0.0f, -0.076f, -0.088f}, {0.034f, 0.092f, 0.044f}, wood, rotationX(0.22f));
    } else if (grip.empty()) {
        drawValGrip(b, plastic, receiver);
    } else {
        // Attached grip (authored for assault rifle) on a flat adapter under receiver
        b.steel({0.0f, asval_parts::RECEIVER_BOTTOM - 0.007f, -0.074f}, {0.028f, 0.014f, 0.046f}, receiver);
        b.setBasis(offsetBox(M4_GRIP, asval_parts::GRIP));
        drawGrip(b, grip, plastic);
        b.resetBasis();
    }
    // Trigger & guard like assault rifle, but narrower (AS VAL receiver is narrower than M4)
    b.setBasis(offsetBox(M4_TRIGGER, asval_parts::TRIGGER, 1.0f, scaling({0.78f, 1.0f, 1.0f})));
    drawTrigger(b, t.model(Slot::Trigger));
    b.resetBasis();

    // --- Optic (via Russian side mount) or open AS-VAL iron sights -------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        const float frontY = sightTopRef + frontSightH;
        const float rearY = sr3m ? (asval_parts::BARREL_Y + 0.031f) : (sightTopRef + 0.011f);
        b.steel({-0.0065f, rearY, rearSightZ - 0.008f}, {0.0045f, 0.008f, 0.010f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0065f, rearY, rearSightZ - 0.008f}, {0.0045f, 0.008f, 0.010f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0f, frontY - 0.002f, frontSightZ}, {0.0028f, 0.009f, 0.004f}, DARK, Mat4{}, Shape::Box);
        // White front sight dot 0.6 mm in front of post (toward eye) to avoid Z-fighting
        b.part({0.0f, frontY + 0.002f, frontSightZ - 0.0012f}, {0.0024f, 0.0022f, 0.0028f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = frontY + 0.002f;
    } else {
        // Russian side-mount rail bridge from left dovetail plate over dust cover
        b.steel({-0.023f, 0.025f, -0.024f}, {0.007f, 0.044f, 0.072f}, DARK);
        b.steel({-0.011f, 0.047f, -0.016f}, {0.030f, 0.008f, 0.115f}, DARK);
        b.steel({0.0f, 0.048f, -0.012f}, {0.022f, 0.008f, 0.135f}, DARK);
        drawRailNotches(b, 0.0525f, -0.070f, 0.045f, 0.018f);
        b.setBasis(offsetBox(M4_OPTIC, asval_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 20-round waffle polymer magazine (30 extended, 10 on VSS conversion) --
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.032f, 0.076f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.035f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::string& mag = t.model(Slot::Magazine);
    float magBottom = -0.155f;
    if (!pose.magRemoved) {
        if (magMoving) b.setBasis(magMat);
        if (mag == "dual_mag") {
            const Mat4 tilt = rotationX(-0.14f);
            b.polymer(Vec3{-0.015f, -0.095f, 0.048f}, {0.025f, 0.125f, 0.056f}, DARK, tilt);
            b.polymer(Vec3{0.016f, -0.108f, 0.050f}, {0.025f, 0.125f, 0.056f}, STEEL, tilt);
            b.polymer(Vec3{0.001f, -0.110f, 0.049f}, {0.064f, 0.020f, 0.062f}, 0x5A5C45, tilt);
            magBottom = -0.172f;
        } else {
            const bool extended = mag == "mag_extended";
            const bool compact = (vssConversion || mag == "mag_compact") && !extended;
            const bool fastMag = mag == "mag_fast";
            const float height = compact ? 0.076f : (extended ? 0.168f : 0.118f);
            const float tiltA = extended ? -0.18f : -0.12f;
            const Mat4 tilt = rotationX(tiltA);
            const float centerY = -0.036f - 0.5f * height;
            b.polymer(Vec3{0.0f, centerY, 0.048f + (extended ? 0.008f : 0.0f)}, {0.026f, height, 0.056f}, DARK, tilt);
            // Cross ribs (waffle look of real AS-VAL & VSS magazines!)
            const int ribs = compact ? 3 : (extended ? 7 : 5);
            for (int i = 0; i < ribs; ++i) {
                const float f = static_cast<float>(i);
                b.polymer(Vec3{0.0f, -0.055f - 0.018f * f, 0.048f + 0.0028f * f}, {0.029f, 0.005f, 0.040f}, STEEL,
                          tilt, Shape::Box);
            }
            magBottom = -0.036f - height;
            if (fastMag) {
                // Flared rubberized fast-reload bumper + sculpted accent Ranger pull loop
                constexpr unsigned int LOOP_ACCENT = 0xD4682A;
                const Vec3 down{0.0f, -std::cos(tiltA), -std::sin(tiltA)};
                const Vec3 fwd{0.0f, -std::sin(tiltA), std::cos(tiltA)};
                const Vec3 bp{0.0f, magBottom - 0.002f, 0.055f};
                b.polymer(bp, {0.037f, 0.014f, 0.067f}, RUBBER, tilt);
                b.polymer(bp + down * 0.013f + fwd * 0.014f, {0.020f, 0.017f, 0.006f}, LOOP_ACCENT, tilt);
                b.polymer(bp + down * 0.013f - fwd * 0.014f, {0.020f, 0.017f, 0.006f}, LOOP_ACCENT, tilt);
                b.polymer(bp + down * 0.021f, {0.022f, 0.0065f, 0.035f}, LOOP_ACCENT, tilt);
            } else {
                b.polymer(Vec3{0.0f, magBottom, 0.055f + (extended ? 0.014f : 0.0f)}, {0.030f, 0.009f, 0.060f}, RUBBER, tilt);
            }
        }
        if (t.has(Slot::Ammo)) {
            if (mag == "mag_fast") {
                b.polymer(Vec3{0.0f, magBottom + 0.018f, 0.053f}, {0.031f, 0.008f, 0.059f},
                          t.colorOf(Slot::Ammo, 0xC8A23C), rotationX(-0.12f));
            } else {
                b.polymer(Vec3{0.0f, magBottom - 0.006f, 0.056f}, {0.026f, 0.007f, 0.050f},
                          t.colorOf(Slot::Ammo, 0xC8A23C), rotationX(-0.14f));
            }
        }
        if (magMoving) b.resetBasis();
    }
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, asval_parts::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- Underbarrel (clamp ring on suppressor / SR-3M handguard), side rail, charm --------------
    const Vec3 ubAnchor = sr3m ? Vec3{0.0f, -0.018f, 0.245f} : asval_parts::UNDERBARREL;
    const Vec3 sideAnchor = sr3m ? Vec3{-0.025f, 0.012f, 0.255f} : asval_parts::SIDE;
    if (t.has(Slot::Underbarrel) || t.has(Slot::SideRail)) {
        // Tactical 3-side barrel clamp around integral suppressor (or SR-3M barrel & gas block)
        const bool isBipod = t.model(Slot::Underbarrel) == "bipod";
        const float clampZ = sr3m ? 0.255f : (isBipod ? 0.340f : 0.285f);
        const float railL = sr3m ? 0.086f : (isBipod ? 0.145f : 0.088f);
        b.cylinderZ({0.0f, asval_parts::BARREL_Y, clampZ}, sr3m ? 0.036f : (suppThick + 0.008f), 0.056f, DARK);
        b.steel({0.0f, -0.014f, 0.5f * (ubAnchor.z + clampZ)}, {0.022f, 0.012f, railL}, STEEL);
        if (sr3m) {
            // Vertical web tying clamp ring cleanly into barrel & gas tube
            b.steel({0.0f, asval_parts::BARREL_Y + 0.008f, clampZ}, {0.022f, 0.032f, 0.052f}, DARK);
        }
    }
    b.setBasis(offsetBox(M4_UNDERBARREL, ubAnchor));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), pose.bipodRatio, plastic));
    if (t.model(Slot::Underbarrel).empty()) {
        leftHand = sr3m ? Vec3{-0.004f, -0.056f, 0.194f} : Vec3{-0.004f, -0.024f, 0.165f};
    }
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, sideAnchor));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        // When the AS VAL stock is folded onto the left receiver (no_stock), move the charm mount
        // forward onto the polymer handguard ahead of the folded buttpad so it never clips.
        const Vec3 charmWall = (stock == "no_stock") ? Vec3{-0.021f, 0.006f, 0.118f} : asval_parts::CHARM;
        drawCharmAt(b, charmWall, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- Hands and forearms ----------------------------------------------------
    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.012f, std::max(magBottom + 0.038f, -0.145f), 0.052f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            // Under-reach right-side AK rack keeps left forearm clear below the receiver.
            const Vec3 chTarget = chargingHandle + Vec3{0.014f, -0.020f, -0.012f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.13f * drop, -0.10f * drop};
        }
        drawLongGunHands(b, asval_parts::GRIP + Vec3{0.004f, 0.004f, 0.008f}, hand);
    }
}

Vec3 slotAnchorAssaultRifleSilenced(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.105f, -0.010f};
    case Slot::Barrel: return {0.0f, 0.048f, 0.40f};
    case Slot::Underbarrel: return {0.0f, -0.065f, 0.285f};
    case Slot::Magazine: return {0.0f, -0.115f, 0.050f};
    case Slot::Ammo: return {-0.028f, 0.010f, 0.040f};
    case Slot::Stock: return {0.0f, -0.016f, -0.26f};
    case Slot::Grip: return {0.0f, -0.118f, -0.095f};
    case Slot::SideRail: return {-0.034f, 0.012f, 0.29f};
    case Slot::Trigger: return {0.0f, -0.060f, -0.020f};
    case Slot::ConversionKit: return {0.0f, 0.030f, 0.07f};
    case Slot::Cosmetic: return {0.0f, 0.005f, 0.15f};
    case Slot::Charm: return asval_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
