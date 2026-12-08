#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 24. PKP Pecheneg (7.62x54mmR Heavy Belt-Fed General-Purpose Machine Gun)
//     Calibrated from shadow-stripped 90-deg left-side PNG reference:
//     Total length 114.0 cm (z = -0.384 .. +0.756 m), height 29.6 cm
//     (y = -0.203 .. +0.094 m), bore axis BARREL_Y = +0.027 m, iron sight
//     line SIGHT_LINE = +0.086 m.
//     Features: Russian glass-filled polymer thumbhole skeleton buttstock
//     with curved toe notch, folding steel shoulder rest & rear sling hardware,
//     nearly vertical PK pistol grip & curved stamped trigger guard, heavy
//     riveted stamped-steel receiver with left ejection dust-cover flap, side
//     dovetail rail & right-side charging handle, front-hinged top feed-tray
//     cover (pose.topCover) with bright bare-steel belt-exit flap & internal
//     feed tray, olive-drab stamped steel 100-rd bottom ammo box (50/150/200
//     attachments) with front clasp & right-side 7.62x54mmR brass ammo belt
//     (pose.beltFeed), fluted forced-air cooling barrel shroud, open-channel
//     elevated PKP top carry handle + sloped anti-mirage rib (unobstructed ADS),
//     under-barrel gas cylinder & gas regulator, integral front-mounted folding
//     bipod (pose.bipodRatio), raked front sight tower & slotted flash hider,
//     plus PKP-SP Bullpup & Heavy Forced-Air conversion kits.
// ---------------------------------------------------------------------------

namespace pkp_parts {
constexpr float BARREL_Y = 0.027f;
constexpr float SIGHT_LINE = 0.086f;

// Local attachment mount points (calibrated to PKP Pecheneg coordinate table)
constexpr Vec3 OPTIC{0.0f, 0.076f, 0.025f};
constexpr Vec3 UNDERBARREL{0.0f, -0.044f, 0.315f};
constexpr Vec3 SIDE{-0.032f, 0.014f, 0.305f};
constexpr Vec3 STOCK{0.0f, -0.002f, -0.145f};
constexpr Vec3 GRIP{0.0f, -0.084f, -0.090f};
constexpr Vec3 TRIGGER{0.0f, -0.044f, -0.028f};
constexpr Vec3 AMMO_TAG{-0.0295f, 0.014f, 0.135f};
constexpr Vec3 CHARM{-0.0290f, 0.000f, -0.118f};

// Authentic PKP Pecheneg color palette
constexpr unsigned int PKP_STEEL = 0x343940;     // weathered dark blued/parkerized steel
constexpr unsigned int PKP_SHROUD = 0x2B3037;    // darker parkerized barrel shroud & gas tube
constexpr unsigned int PKP_COVER = 0x3A4048;     // stamped sheet-steel top cover highlight
constexpr unsigned int PKP_POLY = 0x1E2126;      // matte black Russian polymer stock & grip
constexpr unsigned int PKP_BOX_GREEN = 0x4B553E; // iconic Soviet olive-drab 100-rd metal box
constexpr unsigned int PKP_BOX_DARK = 0x3A4230;  // embossed olive-drab rib & clasp accent
constexpr unsigned int PKP_POUCH_TAN = 0x56523E; // compact 50-rd tactical canvas pouch
constexpr unsigned int PKP_BRASS = 0xD2AA48;     // 7.62x54mmR brass cartridge case
constexpr unsigned int PKP_COPPER = 0xB86D3A;    // jacketed copper bullet tip
} // namespace pkp_parts

void buildPkpPecheneg(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    const bool camoed = t.model(Slot::Cosmetic) == "camo";
    unsigned int bodyCol = pkp_parts::PKP_STEEL;
    unsigned int stockCol = pkp_parts::PKP_POLY;
    unsigned int boxCol = pkp_parts::PKP_BOX_GREEN;

    if (camoed) {
        const unsigned int light = t.colorOf(Slot::Cosmetic, pkp_parts::PKP_STEEL);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        stockCol = dark;
        boxCol = b.tone(light, 0.86f);
    }

    const unsigned int shroudCol = camoed ? b.tone(bodyCol, 0.88f) : pkp_parts::PKP_SHROUD;
    const unsigned int coverCol = camoed ? b.tone(bodyCol, 0.94f) : pkp_parts::PKP_COVER;
    const unsigned int ribCol = camoed ? b.tone(bodyCol, 0.82f) : 0x292D33;
    const unsigned int gripCol = camoed ? b.tone(stockCol, 0.92f) : pkp_parts::PKP_POLY;
    const unsigned int boxRibCol = camoed ? b.tone(boxCol, 0.82f) : pkp_parts::PKP_BOX_DARK;

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool bullpup = conv == "pkp_bullpup";
    const bool heavy = conv == "pkp_heavy";
    const std::string& optic = t.model(Slot::Optic);
    const std::string& barrel = t.model(Slot::Barrel);
    const std::string& muzzle = t.model(Slot::Muzzle);
    const std::string& stock = t.model(Slot::Stock);
    const std::string& grip = t.model(Slot::Grip);
    const std::string& mag = t.model(Slot::Magazine);
    const std::string& ub = t.model(Slot::Underbarrel);
    const std::string& side = t.model(Slot::SideRail);

    // --- 1. Heavy Stamped Steel Receiver (z = -0.145 .. +0.235, y = -0.028 .. +0.042) ---
    const PartBox receiver = b.steel({0.0f, 0.007f, 0.045f}, {0.056f, 0.070f, 0.380f}, bodyCol);
    // Lower ammo-box hanger belly & stepped front trunnion underside
    b.steel({0.0f, -0.032f, 0.130f}, {0.052f, 0.015f, 0.110f}, ribCol);
    // Rear receiver endplate / trunnion block
    const PartBox rearTrunnion =
        b.behind(receiver, {0.052f, 0.062f, 0.012f}, ribCol, {0.0f, -0.003f, 0.0f});

    // Longitudinal stamped stiffening ribs & Soviet trunnion rivets along both flanks
    for (float sx : {-1.0f, 1.0f}) {
        // Upper stiffening welt along receiver side (0.7 mm proud)
        b.steel({sx * 0.0286f, 0.026f, 0.045f}, {0.0016f, 0.007f, 0.345f}, ribCol, Mat4{}, Shape::Box);
        // Front trunnion reinforcement cheek & rivets (z = +0.185 .. +0.232)
        b.steel({sx * 0.0288f, 0.006f, 0.208f}, {0.0018f, 0.054f, 0.046f}, ribCol, Mat4{}, Shape::Box);
        for (float rz : {-0.130f, -0.095f, 0.194f, 0.222f}) {
            b.cylinderX({sx * 0.0294f, 0.022f, rz}, 0.0046f, 0.0024f, PIN, InstanceKind::WeaponBare);
            b.cylinderX({sx * 0.0294f, -0.012f, rz}, 0.0046f, 0.0024f, PIN, InstanceKind::WeaponBare);
        }
        // Lower rear trunnion pin
        b.cylinderX({sx * 0.0292f, -0.018f, -0.068f}, 0.0055f, 0.0024f, PIN, InstanceKind::WeaponBare);
    }

    // Left-side (-X) PKP ejection port dust-cover flap, safety selector & dovetail rail boss
    model.ejectionPort = {-0.031f, 0.005f, 0.062f};
    b.part({-0.0286f, 0.005f, 0.062f}, {0.0014f, 0.025f, 0.104f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.steel({-0.0294f, 0.005f, 0.062f}, {0.0022f, 0.020f, 0.096f}, coverCol, Mat4{}, Shape::Box);
    b.cylinderZ({-0.0302f, -0.005f, 0.062f}, 0.0036f, 0.098f, DARK); // lower dust-flap hinge rod
    // Left-side rotary safety lever above grip + subtle SAFE/FIRE indicator bosses
    b.cylinderX({-0.0294f, -0.014f, -0.036f}, 0.0090f, 0.0030f, DARK);
    b.steel({-0.0306f, -0.014f, -0.048f}, {0.0026f, 0.0048f, 0.022f}, DARK, rotationX(0.18f));
    b.part({-0.0289f, -0.015f, -0.014f}, {0.0010f, 0.0034f, 0.0034f}, 0xB83228, Mat4{}, InstanceKind::Normal);
    // Low-profile Russian side dovetail rail bar (clear of CHARM at z=-0.118 and AMMO_TAG at z=+0.135)
    b.steel({-0.0294f, 0.008f, -0.058f}, {0.0024f, 0.013f, 0.072f}, DARK, Mat4{}, Shape::Box);

    // Right-side (+X) PKP charging handle guide channel & curved reciprocating handle
    const float boltStroke = 0.068f * std::max(pose.bolt, pose.chargingHandle);
    b.part({0.0286f, 0.013f, 0.078f}, {0.0014f, 0.0085f, 0.134f}, BLACK, Mat4{}, InstanceKind::Normal);
    const Vec3 chPos{0.037f, 0.013f, 0.114f - boltStroke};
    b.steel({0.0315f, 0.013f, chPos.z}, {0.011f, 0.0115f, 0.020f}, DARK);
    b.cylinderX(chPos, 0.0075f, 0.016f, STEEL);
    b.cylinderY(chPos + Vec3{0.007f, 0.009f, 0.0f}, 0.0105f, 0.022f, RUBBER, InstanceKind::WeaponPolymer);
    // Right-side feedway entry collar
    b.steel({0.0295f, 0.026f, 0.129f}, {0.0045f, 0.022f, 0.078f}, DARK);

    // --- 2. Hinged Top Feed-Tray Cover (pivots around front hinge z = +0.192) ---
    const float coverOpen = std::clamp(pose.topCover, 0.0f, 1.0f);
    const Vec3 coverHinge{0.0f, 0.048f, 0.192f};
    b.cylinderX(coverHinge, 0.011f, 0.058f, PIN, InstanceKind::WeaponBare);

    // Internal feed tray & bolt carrier revealed cleanly when top cover opens (pose.topCover > 0)
    if (coverOpen > 0.04f) {
        b.part({0.0f, 0.0422f, 0.025f}, {0.046f, 0.0024f, 0.295f}, BLACK, Mat4{}, InstanceKind::Normal);
        // Machined steel feed tray plate & cartridge guide rails
        b.steel({0.0f, 0.0432f, 0.129f}, {0.048f, 0.0036f, 0.088f}, STEEL, Mat4{}, Shape::Box);
        b.bare({0.0f, 0.0438f, -0.020f - 0.5f * boltStroke}, {0.026f, 0.0040f, 0.110f}, BOLT_METAL, Mat4{}, Shape::Box);
        // Seated 7.62x54mmR brass cartridges draped onto open feed tray (docked onto tray -> 0 floating!)
        const float beltOffTray = std::clamp(pose.beltFeed, 0.0f, 1.0f);
        if (!pose.magRemoved && beltOffTray < 0.85f) {
            const unsigned int tipCol =
                t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, pkp_parts::PKP_COPPER) : pkp_parts::PKP_COPPER;
            const float seat = 1.0f - std::clamp(beltOffTray / 0.85f, 0.0f, 1.0f);
            for (int i = 0; i < 3; ++i) {
                const float x = lerp(0.028f, 0.015f - 0.011f * static_cast<float>(i), seat);
                const Vec3 tp{x, 0.0472f, 0.126f};
                b.cylinderZ(tp, 0.0092f, 0.048f, pkp_parts::PKP_BRASS, InstanceKind::WeaponBare);
                b.coneZ(tp + Vec3{0.0f, 0.0f, 0.032f}, 0.0076f, 0.017f, tipCol, false, InstanceKind::WeaponBare);
                b.steel(tp + Vec3{0.0f, -0.0015f, -0.004f}, {0.010f, 0.006f, 0.013f}, DARK, Mat4{}, Shape::Box);
            }
        }
    }

    const Mat4 coverMat =
        coverOpen > 1.0e-4f
            ? (translation(coverHinge) * rotationX(0.95f * coverOpen) * translation(-coverHinge))
            : Mat4{};
    if (coverOpen > 1.0e-4f) b.setBasis(coverMat);

    // Concentric front hinge knuckle ears anchored directly on coverHinge (0 gap at every angle!)
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.019f, coverHinge.y, coverHinge.z}, {0.012f, 0.015f, 0.016f}, ribCol);
    }
    // Sloped rear cover body matching exact PKP contour (z = -0.132 .. +0.036)
    b.steel({0.0f, 0.0485f, -0.042f}, {0.050f, 0.019f, 0.162f}, coverCol);
    b.wedge({0.0f, 0.0545f, -0.120f}, {0.0492f, 0.011f, 0.024f}, coverCol); // chamfered rear crown
    // Rear spring-loaded top-cover release button & latch bar
    b.steel({0.0f, 0.045f, -0.132f}, {0.024f, 0.011f, 0.014f}, DARK);
    b.cylinderZ({0.0f, 0.045f, -0.140f}, 0.0075f, 0.005f, PIN, InstanceKind::WeaponBare);
    // Diagonal step ramp rising to raised forward feed block (z = +0.018 .. +0.052)
    b.wedge({0.0f, 0.0655f, 0.036f}, {0.049f, 0.013f, 0.036f}, coverCol);
    // Raised forward feed-tray housing (z = +0.048 .. +0.194, top +0.072)
    b.steel({0.0f, 0.057f, 0.121f}, {0.052f, 0.030f, 0.146f}, coverCol);
    // Stamped longitudinal top-cover stiffening flutes
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0258f, 0.052f, -0.042f}, {0.0014f, 0.005f, 0.135f}, ribCol, Mat4{}, Shape::Box);
        b.steel({sx * 0.0266f, 0.064f, 0.124f}, {0.0016f, 0.005f, 0.120f}, ribCol, Mat4{}, Shape::Box);
    }
    // Iconic bright bare-steel belt-exit dust flap on -X of raised feed housing
    b.bare({-0.0270f, 0.058f, 0.140f}, {0.0024f, 0.017f, 0.064f}, BOLT_METAL, Mat4{}, Shape::Box);
    b.cylinderZ({-0.0278f, 0.067f, 0.140f}, 0.0032f, 0.066f, PIN, InstanceKind::WeaponBare); // upper flap hinge

    // Rear iron sight OR top-cover Picatinny optic rail (pivots with top cover)
    if (optic.empty()) {
        // Authentic PKP/AK tangent leaf rear sight base & open central U-notch ears (center y = +0.086)
        b.steel({0.0f, 0.065f, -0.024f}, {0.022f, 0.013f, 0.092f}, DARK);
        b.steel({0.0f, 0.073f, -0.026f}, {0.016f, 0.006f, 0.074f}, STEEL, rotationX(-0.07f));
        // Rear tangent sight turret / range drum & split open U-notch ears
        b.steel({0.0f, 0.077f, 0.016f}, {0.024f, 0.009f, 0.018f}, DARK);
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0076f, 0.0855f, 0.018f}, {0.0044f, 0.0135f, 0.012f}, DARK, Mat4{}, Shape::Box);
            b.cylinderX({sx * 0.0132f, 0.081f, 0.018f}, 0.0075f, 0.0040f, PIN, InstanceKind::WeaponBare);
        }
        model.sightHeight = pkp_parts::SIGHT_LINE;
    } else {
        // Top-cover Picatinny rail (top at y = +0.076) + notched cross-slots
        b.steel({0.0f, 0.072f, 0.025f}, {0.023f, 0.008f, 0.184f}, DARK);
        drawRailNotches(b, 0.0764f, -0.056f, 0.106f, 0.019f);
        WeaponBuilder ob{model};
        ob.base = (coverOpen > 1.0e-4f ? coverMat : Mat4{}) * offsetBox(M4_OPTIC, pkp_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (pkp_parts::OPTIC.y - M4_OPTIC.y);
    }
    if (coverOpen > 1.0e-4f) b.resetBasis();

    // --- 3. Skeleton Polymer Thumbhole Buttstock (z = -0.384 .. -0.140) ---
    if (pose.stockVisible) {
        if (stock.empty()) {
            if (bullpup) {
                // PKP-SP Bullpup compact integrated polymer rear shoulder buttpad & sling lug
                b.polymer({0.0f, -0.006f, -0.172f}, {0.048f, 0.102f, 0.044f}, stockCol);
                b.polymer({0.0f, -0.008f, -0.198f}, {0.050f, 0.110f, 0.014f}, RUBBER);
                b.cylinderX({-0.025f, 0.018f, -0.174f}, 0.010f, 0.004f, PIN, InstanceKind::WeaponBare);
            } else {
                // Wrist neck docking into rear trunnion (z = -0.196 .. -0.138, y = -0.018 .. +0.021)
                b.polymer({0.0f, 0.0015f, -0.167f}, {0.040f, 0.039f, 0.058f}, stockCol);
                // Smooth sloped upper comb transition (-0.186,+0.011 -> -0.232,+0.029)
                b.strut({0.0f, 0.011f, -0.184f}, {0.0f, 0.029f, -0.232f}, 0.0394f, 0.022f, stockCol,
                        InstanceKind::WeaponPolymer);
                // Upper horizontal comb rail above thumbhole (z = -0.378 .. -0.228, top +0.040)
                b.polymer({0.0f, 0.029f, -0.303f}, {0.040f, 0.022f, 0.150f}, stockCol);
                // Rear vertical butt column behind thumbhole (z = -0.380 .. -0.336, y = -0.082 .. +0.040)
                b.polymer({0.0f, -0.021f, -0.358f}, {0.040f, 0.122f, 0.044f}, stockCol, rotationX(-0.04f));
                // Lower horizontal rail under thumbhole (z = -0.348 .. -0.244, y = -0.062 .. -0.036)
                b.polymer({0.0f, -0.049f, -0.296f}, {0.0394f, 0.026f, 0.106f}, stockCol);
                // Seamless sculpted toe hook / shoulder club (rounded lobe at z = -0.244, bottom y = -0.086)
                b.cylinderX({0.0f, -0.068f, -0.244f}, 0.036f, 0.0386f, stockCol, InstanceKind::WeaponPolymer);
                b.strut({0.0f, -0.066f, -0.244f}, {0.0f, -0.050f, -0.282f}, 0.0388f, 0.026f, stockCol,
                        InstanceKind::WeaponPolymer);
                // Front diagonal grip-neck strut seamlessly closing thumbhole (-0.238,-0.070 -> -0.184,-0.008)
                b.strut({0.0f, -0.070f, -0.238f}, {0.0f, -0.006f, -0.184f}, 0.0392f, 0.028f, stockCol,
                        InstanceKind::WeaponPolymer);
                // Smooth inner front web fillet creating authentic Russian PKP D-oval thumbhole contour
                b.polymer({0.0f, -0.015f, -0.205f}, {0.0382f, 0.042f, 0.032f}, stockCol, rotationX(0.28f));
                // Rear lower toe flare seamlessly joining lower bar to rear butt toe
                b.strut({0.0f, -0.071f, -0.354f}, {0.0f, -0.052f, -0.318f}, 0.0388f, 0.024f, stockCol,
                        InstanceKind::WeaponPolymer);
                // Stamped steel buttplate + folding top shoulder rest plate & hinge
                b.steel({0.0f, -0.021f, -0.381f}, {0.041f, 0.122f, 0.007f}, DARK, rotationX(-0.04f));
                b.steel({0.0f, 0.0395f, -0.352f}, {0.034f, 0.0045f, 0.056f}, DARK); // folded top shoulder rest
                b.cylinderX({0.0f, 0.036f, -0.380f}, 0.007f, 0.042f, PIN, InstanceKind::WeaponBare);
                // Signature bright steel rear-toe sling loop plate & cross pin (visible on reference!)
                b.bare({-0.0204f, -0.072f, -0.366f}, {0.0022f, 0.011f, 0.018f}, BOLT_METAL, Mat4{}, Shape::Box);
                b.cylinderX({-0.0216f, -0.072f, -0.366f}, 0.0042f, 0.0026f, PIN, InstanceKind::WeaponBare);
                // Subtle assembly roll-pin bosses along wrist & lower lobe
                b.cylinderX({0.0f, 0.004f, -0.156f}, 0.0055f, 0.0418f, PIN, InstanceKind::WeaponBare);
                b.cylinderX({0.0f, -0.066f, -0.244f}, 0.0062f, 0.0402f, DARK);
            }
        } else if (stock == "no_stock") {
            b.cylinderZ({0.0f, 0.004f, rearTrunnion.back() - 0.008f}, 0.026f, 0.018f, STEEL);
        } else {
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, pkp_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 4. Blocky PK-Style Pistol Grip & Curved Stamped Trigger Guard ---
    b.polymer({0.0f, -0.033f, -0.088f}, {0.032f, 0.016f, 0.046f}, DARK); // grip receiver collar
    if (grip.empty()) {
        const Mat4 gTilt = rotationX(0.18f);
        b.polymer({0.0f, -0.081f, -0.090f}, {0.032f, 0.094f, 0.042f}, gripCol, gTilt);
        // Checkered grip flank panels (camo-safe via b.tone)
        b.polymer({0.0f, -0.082f, -0.090f}, {0.0342f, 0.068f, 0.028f}, b.tone(gripCol, 0.82f), gTilt);
        // Molded front grip ridge & flared rubberized base heel
        b.polymer({0.0f, -0.072f, -0.068f}, {0.024f, 0.012f, 0.006f}, gripCol, gTilt);
        b.polymer({0.0f, -0.126f, -0.098f}, {0.035f, 0.010f, 0.046f}, RUBBER, gTilt);
    } else {
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, pkp_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    // Lower trigger housing plate + curved PKP stamped steel trigger guard (z = -0.058 .. +0.006)
    b.steel({0.0f, -0.031f, -0.028f}, {0.028f, 0.010f, 0.066f}, DARK);
    b.steel({0.0f, -0.044f, 0.005f}, {0.013f, 0.026f, 0.006f}, DARK); // crisp front guard post
    b.arc({0.0f, -0.054f, 0.004f}, {0.0f, -0.062f, -0.028f}, {0.0f, -0.033f, -0.058f}, 0.013f, 0.0045f, 8, DARK);
    b.steel({0.0f, -0.044f, -0.028f}, {0.0052f, 0.022f, 0.0058f}, trigCol ? trigCol : DARK, rotationX(-0.22f),
            Shape::Box);
    if (trigCol) {
        // First-person visible upgraded trigger pin on left receiver flank
        b.cylinderX({-0.0295f, -0.018f, -0.028f}, 0.0085f, 0.004f, trigCol);
        b.steel({-0.0298f, -0.018f, -0.015f}, {0.0035f, 0.005f, 0.016f}, trigCol, Mat4{}, Shape::Box);
    }

    // --- 5. 100-Round Olive-Drab Metal Ammo Box & Right-Side 7.62x54mmR Brass Belt ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.006f, -0.038f, 0.129f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.020f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);

    Vec3 boxSize{0.086f, 0.165f, 0.092f};
    unsigned int activeBoxCol = boxCol;
    unsigned int activeRibCol = boxRibCol;
    const bool softPouch = (mag == "belt_small" || bullpup);
    if (softPouch) {
        boxSize = {0.072f, 0.118f, 0.084f};
        activeBoxCol = camoed ? b.tone(bodyCol, 0.80f) : pkp_parts::PKP_POUCH_TAN;
        activeRibCol = DARK;
    } else if (mag == "mag_extended") {
        boxSize = {0.104f, 0.175f, 0.108f};
    } else if (mag == "belt_large") {
        boxSize = {0.122f, 0.188f, 0.122f};
    }
    const float boxTop = -0.038f;
    const float boxCenterY = boxTop - 0.5f * boxSize.y;
    const float magBottom = boxTop - boxSize.y;

    // Heavy steel front/top hanger lug latching ammo box cleanly to receiver belly
    b.steel({0.006f, boxTop + 0.003f, 0.129f}, {boxSize.x * 0.72f, 0.012f, boxSize.z * 0.88f}, DARK);
    b.steel({0.006f, boxTop - 0.006f, 0.129f + 0.5f * boxSize.z + 0.004f}, {0.036f, 0.026f, 0.010f}, DARK);

    if (softPouch) {
        // 50-rd soft tactical nylon/canvas pouch with retention webbing & lid collar
        b.steel({0.006f, boxTop - 0.007f, 0.129f}, {boxSize.x + 0.002f, 0.014f, boxSize.z + 0.002f}, DARK);
        b.polymer({0.006f, boxCenterY - 0.006f, 0.129f}, {boxSize.x, boxSize.y - 0.012f, boxSize.z}, activeBoxCol);
        b.polymer({0.006f, boxCenterY - 0.006f, 0.129f}, {boxSize.x + 0.003f, 0.014f, boxSize.z + 0.003f}, DARK);
        b.steel({0.006f - 0.5f * boxSize.x - 0.002f, boxCenterY - 0.006f, 0.129f}, {0.003f, 0.020f, 0.016f}, STEEL);
    } else {
        // Authentic Soviet stamped sheet-steel ammo box with bare-steel upper lid rim
        b.bare({0.006f, boxTop - 0.009f, 0.129f}, {boxSize.x + 0.0025f, 0.018f, boxSize.z + 0.0025f}, BOLT_METAL);
        b.steel({0.006f, boxTop - 0.019f, 0.129f}, {boxSize.x + 0.0038f, 0.004f, boxSize.z + 0.0038f}, DARK, Mat4{},
                Shape::Box);
        // Olive-drab stamped box body
        b.steel({0.006f, boxCenterY - 0.009f, 0.129f}, {boxSize.x, boxSize.y - 0.018f, boxSize.z}, activeBoxCol);
        // Stamped vertical stiffening ribs on left & right walls
        for (float rz : {-0.026f, 0.026f}) {
            b.steel({0.006f, boxCenterY - 0.010f, 0.129f + rz}, {boxSize.x + 0.0024f, boxSize.y - 0.044f, 0.009f},
                    activeRibCol, Mat4{}, Shape::Box);
        }
        // Bottom rolled steel base seam (1 mm below box body bottom -> zero Z-fighting)
        b.steel({0.006f, magBottom + 0.003f, 0.129f}, {boxSize.x + 0.003f, 0.008f, boxSize.z + 0.003f}, activeRibCol);
        // Signature left-side (-X) embossed vertical latch strap, lock boss & rivet (visible on reference!)
        const float boxLeftX = 0.006f - 0.5f * boxSize.x;
        b.steel({boxLeftX - 0.0014f, boxTop - 0.068f, 0.129f}, {0.0026f, 0.088f, 0.024f}, activeRibCol, Mat4{},
                Shape::Box);
        b.cylinderX({boxLeftX - 0.0028f, boxTop - 0.104f, 0.129f}, 0.012f, 0.0032f, DARK);
        b.cylinderX({boxLeftX - 0.0042f, boxTop - 0.104f, 0.129f}, 0.0052f, 0.0020f, PIN, InstanceKind::WeaponBare);
        b.steel({boxLeftX - 0.0026f, boxTop - 0.118f, 0.129f}, {0.0024f, 0.016f, 0.006f}, DARK, Mat4{}, Shape::Box);
    }

    // Right-side (+X) 7.62x54mmR brass belt climbing cleanly from ammo box into right feedway (0 floating parts!)
    const float beltOff = std::clamp(pose.beltFeed, 0.0f, 1.0f);
    const unsigned int tipCol =
        t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, pkp_parts::PKP_COPPER) : pkp_parts::PKP_COPPER;
    if (beltOff < 0.85f) {
        const float beltX = 0.032f + 0.006f * beltOff;
        // Continuous dark non-disintegrating PKM steel belt link spine bridging box top -> receiver feedway
        b.steel({beltX - 0.002f, -0.004f, 0.129f}, {0.012f, 0.072f, 0.022f}, DARK);
        for (int i = 0; i < 5; ++i) {
            const float fi = static_cast<float>(i);
            const float by = -0.032f + 0.0135f * fi;
            const Vec3 rp{beltX + 0.002f - 0.0008f * fi, by, 0.122f};
            b.cylinderZ(rp, 0.0102f, 0.048f, pkp_parts::PKP_BRASS, InstanceKind::WeaponBare);
            b.coneZ(rp + Vec3{0.0f, 0.0f, 0.032f}, 0.0080f, 0.018f, tipCol, false, InstanceKind::WeaponBare);
            b.steel(rp + Vec3{0.002f, 0.0f, -0.004f}, {0.006f, 0.010f, 0.013f}, DARK, Mat4{}, Shape::Box);
        }
    }

    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved) {
            b.polymer({0.006f, magBottom + 0.022f, 0.129f}, {boxSize.x + 0.0045f, 0.011f, boxSize.z + 0.0045f},
                      ammoCol);
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, pkp_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 6. Forced-Air Cooling Shroud, Carry Handle, Gas System, Bipod & Muzzle ---
    float barrelLen = 0.448f; // z = +0.232 .. +0.680 m (flash hider -> +0.756 m)
    float shroudDia = 0.032f;
    float barrelDia = 0.019f;
    if (bullpup) barrelLen = 0.340f;
    else if (heavy) {
        barrelLen = 0.488f;
        shroudDia = 0.040f;
        barrelDia = 0.023f;
    }
    if (barrel == "barrel_short") barrelLen = std::max(0.285f, barrelLen * 0.72f);
    else if (barrel == "barrel_long") barrelLen *= 1.18f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.06f;
        shroudDia += 0.006f;
        barrelDia += 0.004f;
    }

    const float barrelStart = 0.232f;
    const float barrelEnd = barrelStart + barrelLen;
    const float shroudEnd = std::min(barrelEnd - 0.065f, heavy ? 0.575f : 0.550f);
    const float shroudLen = shroudEnd - barrelStart;

    // Radial forced-air cooling intake collar at receiver junction (z = +0.232 .. +0.278)
    b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelStart + 0.023f}, shroudDia + 0.006f, 0.046f, ribCol);
    // Dark cooling-air intake vents on left & right of intake collar
    for (float sx : {-1.0f, 1.0f}) {
        b.part({sx * (0.5f * shroudDia + 0.0032f), pkp_parts::BARREL_Y, barrelStart + 0.024f},
               {0.0014f, 0.010f, 0.022f}, BLACK, Mat4{}, InstanceKind::Normal);
    }
    // Main Pecheneg forced-air cooling barrel jacket
    const unsigned int activeShroudCol = (barrel == "barrel_carbon") ? 0x22252A : shroudCol;
    b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelStart + 0.5f * shroudLen}, shroudDia, shroudLen, activeShroudCol);
    // Longitudinal machined cooling flutes along forced-air shroud (0.6 mm proud, zero Z-fighting)
    const float fluteStart = barrelStart + 0.056f;
    const float fluteEnd = shroudEnd - 0.036f;
    if (fluteEnd > fluteStart + 0.04f) {
        const float fluteMid = 0.5f * (fluteStart + fluteEnd);
        const float fluteLen = fluteEnd - fluteStart;
        b.steel({0.0f, pkp_parts::BARREL_Y, fluteMid}, {shroudDia + 0.0016f, 0.0055f, fluteLen}, DARK, Mat4{},
                Shape::Box);
        b.steel({0.0f, pkp_parts::BARREL_Y + 0.008f, fluteMid}, {shroudDia * 0.88f, 0.0045f, fluteLen}, DARK, Mat4{},
                Shape::Box);
    }
    // Heavy Forced-Air Kit / Heavy Barrel radial cooling fins & bronze pressure collar
    if (heavy || barrel == "barrel_heavy") {
        for (int i = 0; i < 4; ++i) {
            const float fz = barrelStart + 0.075f + 0.052f * static_cast<float>(i);
            if (fz < shroudEnd - 0.040f) {
                b.cylinderZ({0.0f, pkp_parts::BARREL_Y, fz}, shroudDia + 0.0065f, 0.008f, ribCol);
            }
        }
        if (heavy) {
            b.cylinderZ({0.0f, pkp_parts::BARREL_Y, shroudEnd - 0.036f}, shroudDia + 0.0075f, 0.010f, BRONZE,
                        InstanceKind::WeaponBare);
        }
    } else if (barrel == "barrel_carbon") {
        for (int i = 0; i < 3; ++i) {
            const float fz = barrelStart + 0.075f + 0.065f * static_cast<float>(i);
            if (fz < shroudEnd - 0.040f) {
                b.cylinderZ({0.0f, pkp_parts::BARREL_Y, fz}, shroudDia + 0.0026f, 0.0045f, BOLT_METAL,
                            InstanceKind::WeaponBare);
            }
        }
    }
    // Front stepped shroud collar / barrel band bridging into gas block
    b.cylinderZ({0.0f, pkp_parts::BARREL_Y, shroudEnd - 0.017f}, shroudDia + 0.006f, 0.034f, ribCol);
    // Exposed front barrel extending to flash hider
    b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelStart + 0.5f * barrelLen}, barrelDia, barrelLen, DARK);

    // Signature PKP elevated top carry handle + sloped anti-mirage rib (open central ADS sight trough!)
    const float handleRearZ = 0.264f;
    const float handleFrontZ = std::min(0.376f, shroudEnd - 0.068f);
    const float ribFrontZ = shroudEnd - 0.018f;
    // Lower mounting saddle wrapping barrel shroud cleanly under rear & front carry-handle posts
    b.steel({0.0f, pkp_parts::BARREL_Y + 0.5f * shroudDia + 0.003f, handleRearZ}, {0.025f, 0.010f, 0.016f}, DARK);
    b.steel({0.0f, pkp_parts::BARREL_Y + 0.5f * shroudDia + 0.003f, handleFrontZ}, {0.025f, 0.010f, 0.022f}, DARK);
    for (float sx : {-1.0f, 1.0f}) {
        // Rear curved riser post (sits cleanly at x = +/-0.0095 -> 13 mm wide open central sight corridor!)
        b.arc({sx * 0.0095f, 0.042f, handleRearZ - 0.002f}, {sx * 0.0095f, 0.075f, handleRearZ - 0.006f},
              {sx * 0.0095f, 0.0765f, handleRearZ + 0.014f}, 0.0052f, 0.0062f, 5, DARK);
        // Horizontal twin carry-handle rails (top y = +0.0795 -> 6.5 mm below SIGHT_LINE = +0.086!)
        b.steel({sx * 0.0095f, 0.0760f, 0.5f * (handleRearZ + 0.010f + handleFrontZ)},
                {0.0058f, 0.0068f, handleFrontZ - handleRearZ + 0.002f}, DARK);
        // Molded ribbed grip sleeve around carry handle rails
        b.polymer({sx * 0.0102f, 0.0760f, 0.5f * (handleRearZ + 0.014f + handleFrontZ - 0.010f)},
                  {0.0052f, 0.0078f, std::max(0.045f, handleFrontZ - handleRearZ - 0.028f)}, RUBBER);
        // Front vertical support pillar (chunky PKP front handle block)
        b.steel({sx * 0.0095f, 0.059f, handleFrontZ}, {0.0062f, 0.038f, 0.018f}, DARK);
        // Iconic sloped anti-mirage steel strap from carry handle front down to front shroud collar
        b.strut({sx * 0.0088f, 0.0775f, handleFrontZ + 0.004f}, {sx * 0.0088f, 0.043f, ribFrontZ}, 0.0038f, 0.0042f,
                DARK);
    }

    // Under-barrel gas cylinder, rear forend block & stepped front gas regulator block
    const float gasEnd = shroudEnd - 0.014f;
    // Compact rear lower forend/gas-tube block with signature circular sling/takedown boss on -X
    b.steel({0.0f, -0.009f, 0.292f}, {0.036f, 0.029f, 0.122f}, ribCol);
    if (bullpup) {
        // Bullpup forward polymer grip shroud sleeve & tactical side rails
        b.polymer({0.0f, -0.012f, 0.305f}, {0.044f, 0.036f, 0.112f}, stockCol);
    }
    b.cylinderX({-0.0190f, -0.007f, 0.275f}, 0.0145f, 0.0040f, STEEL);
    b.cylinderX({-0.0206f, -0.007f, 0.275f}, 0.0072f, 0.0024f, BLACK, InstanceKind::Normal);
    // Main under-barrel gas cylinder tube (y = -0.010 matching reference!)
    b.cylinderZ({0.0f, -0.010f, 0.5f * (0.290f + gasEnd)}, 0.0185f, std::max(gasEnd - 0.290f, 0.06f), shroudCol);
    // Front gas block bridging barrel down to gas tube + angled lower ramp + knurled gas regulator
    b.steel({0.0f, 0.006f, gasEnd - 0.006f}, {0.025f, 0.044f, 0.026f}, shroudCol);
    b.strut({0.0f, -0.012f, gasEnd - 0.004f}, {0.0f, 0.016f, gasEnd + 0.020f}, 0.018f, 0.014f, shroudCol);
    b.cylinderZ({0.0f, -0.010f, gasEnd + 0.014f}, 0.019f, 0.018f, heavy ? BRONZE : DARK,
                heavy ? InstanceKind::WeaponBare : InstanceKind::WeaponSteel);
    b.cylinderZ({0.0f, -0.010f, gasEnd + 0.024f}, 0.012f, 0.005f, PIN, InstanceKind::WeaponBare); // regulator screw

    // Integral front-mounted folding PKP bipod (stowed neatly at y = -0.048, deploys & splays cleanly in X-Y!)
    const float bipodHingeZ = std::min(0.478f, gasEnd - 0.040f);
    const float bipodOpen = std::clamp(pose.bipodRatio, 0.0f, 1.0f);
    const bool tacticalBipod = (ub == "bipod");
    // Bipod mounting saddle & yoke dropping from gas cylinder (y = -0.010) to pivot axle (y = -0.048)
    b.cylinderZ({0.0f, -0.010f, bipodHingeZ}, 0.024f, 0.024f, DARK);
    b.steel({0.0f, -0.030f, bipodHingeZ}, {0.032f, 0.040f, 0.022f}, DARK);
    b.cylinderX({0.0f, -0.048f, bipodHingeZ}, 0.009f, tacticalBipod ? 0.046f : 0.040f, PIN, InstanceKind::WeaponBare);
    const float legLen = bipodHingeZ - 0.188f;
    const float legX = (ub.empty() || tacticalBipod) ? 0.0145f : 0.0245f;
    for (float sx : {-1.0f, 1.0f}) {
        const Mat4 legPivot = translation({sx * legX, -0.048f, bipodHingeZ}) *
                              rotationZ(sx * 0.30f * bipodOpen) * rotationX(-1.42f * bipodOpen);
        b.setBasis(legPivot);
        // Main upper steel leg tube
        b.cylinderZ({0.0f, 0.0f, -0.5f * legLen}, tacticalBipod ? 0.0115f : 0.0098f, legLen, DARK);
        if (tacticalBipod) {
            // Tactical bipod upgrade: spring tension collar, bare steel inner extension & wide rubberized feet
            b.cylinderZ({0.0f, 0.0f, -0.042f}, 0.0145f, 0.026f, STEEL);
            b.cylinderZ({0.0f, 0.0f, -0.78f * legLen}, 0.0082f, 0.36f * legLen, PIN, InstanceKind::WeaponBare);
            b.polymer({0.0f, -0.002f, -legLen - 0.004f}, {0.020f, 0.030f, 0.014f}, RUBBER);
        } else {
            // Classic PKP stamped steel ski foot pad tucked vertically ahead of ammo box
            b.steel({0.0f, 0.004f, -legLen}, {0.015f, 0.028f, 0.009f}, DARK);
        }
        b.resetBasis();
    }

    // Tall AK/PKP raked front sight tower (z = barrelEnd - 0.008f -> exact match to reference!)
    const float frontSightZ = barrelEnd - 0.008f;
    b.cylinderZ({0.0f, pkp_parts::BARREL_Y, frontSightZ}, barrelDia + 0.0065f, 0.024f, DARK);
    if (optic.empty()) {
        // Raked trapezoidal front sight tower rising from barrel collar to open sight ears (top +0.094)
        b.strut({0.0f, 0.038f, frontSightZ + 0.004f}, {0.0f, 0.080f, frontSightZ - 0.003f}, 0.014f, 0.016f, DARK);
        b.steel({0.0f, 0.078f, frontSightZ - 0.002f}, {0.017f, 0.008f, 0.016f}, DARK); // sight drum housing
        b.cylinderX({0.0f, 0.078f, frontSightZ - 0.002f}, 0.0065f, 0.020f, PIN, InstanceKind::WeaponBare);
        // Protective open side sight ears + crisp central front post & bright white aim tip at SIGHT_LINE
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0072f, 0.0865f, frontSightZ - 0.002f}, {0.0030f, 0.0155f, 0.013f}, DARK, Mat4{},
                    Shape::Box);
        }
        b.steel({0.0f, 0.0815f, frontSightZ - 0.002f}, {0.0024f, 0.0095f, 0.004f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, pkp_parts::SIGHT_LINE, frontSightZ - 0.0042f}, {0.0022f, 0.0022f, 0.0014f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    } else {
        // Low-profile folded/compact front sight base so optics have a 100% unobstructed sight picture
        b.steel({0.0f, 0.044f, frontSightZ}, {0.014f, 0.022f, 0.018f}, DARK);
    }

    // Authentic Russian slotted PKP flash hider OR equipped muzzle attachment
    float muzzleFront = barrelEnd;
    if (muzzle.empty()) {
        // Rear stepped jam nut & barrel collar
        b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelEnd + 0.009f}, 0.0235f, 0.020f, ribCol);
        b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelEnd + 0.022f}, 0.0260f, 0.008f, STEEL);
        // Main slotted flash-suppressor body
        b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelEnd + 0.050f}, 0.0250f, 0.050f, DARK);
        // Elongated longitudinal dark flash ports (proud by 0.6 mm -> zero Z-fighting)
        b.part({0.0f, pkp_parts::BARREL_Y, barrelEnd + 0.049f}, {0.0262f, 0.0055f, 0.026f}, BLACK, Mat4{},
               InstanceKind::Normal);
        b.part({0.0f, pkp_parts::BARREL_Y + 0.008f, barrelEnd + 0.049f}, {0.0065f, 0.0110f, 0.026f}, BLACK, Mat4{},
               InstanceKind::Normal);
        // Slightly flared front muzzle crown & deep black bore
        b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelEnd + 0.072f}, 0.0262f, 0.008f, ribCol);
        b.cylinderZ({0.0f, pkp_parts::BARREL_Y, barrelEnd + 0.0765f}, 0.0145f, 0.003f, BLACK, InstanceKind::Normal);
        muzzleFront = barrelEnd + 0.076f;
    } else {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, pkp_parts::BARREL_Y, barrelEnd}, 1.06f));
        muzzleFront = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)}).z;
        b.resetBasis();
    }
    model.muzzle = {0.0f, pkp_parts::BARREL_Y, muzzleFront};

    // --- 7. Underbarrel, Side Rail & Charm ---
    Vec3 leftHand{-0.006f, -0.044f, 0.292f};
    if (!ub.empty() && !tacticalBipod) {
        // Under-forend steel Picatinny accessory rail docking underbarrel grips solidly into lower gas block
        b.steel({0.0f, -0.032f, 0.315f}, {0.024f, 0.026f, 0.118f}, DARK);
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, pkp_parts::UNDERBARREL);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, bodyCol));
    }

    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        // Left-side clamp rail docked solidly onto forced-air shroud/forend
        b.steel({-0.021f, 0.014f, 0.305f}, {0.018f, 0.014f, 0.068f}, DARK);
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, pkp_parts::SIDE);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, pkp_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 8. First-Person & Studio Hands ---
    if (pose.hands) {
        Vec3 rightHand{0.004f, -0.082f, -0.086f};
        if (pose.handCharging > 0.0f) {
            rightHand = lerp(rightHand, chPos + Vec3{0.014f, -0.010f, -0.010f}, pose.handCharging);
        }
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handAux > 0.0f || pose.handAuxAlt > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.036f, std::max(magBottom + 0.045f, -0.175f), 0.129f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 coverTarget = transformPoint(coverMat, {-0.030f, 0.064f, -0.105f});
            const Vec3 beltTarget{0.024f - 0.010f * (1.0f - beltOff), 0.044f - 0.046f * beltOff, 0.129f};
            hand = blendReloadHand(leftHand, magGrip, hMag, coverTarget, pose.handAux, beltTarget, pose.handAuxAlt);
        }
        drawLongGunHands(b, rightHand, hand);
    }
}

Vec3 slotAnchorPkpPecheneg(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.128f, 0.025f};
    case Slot::Muzzle: return {0.0f, pkp_parts::BARREL_Y, 0.756f};
    case Slot::Barrel: return {0.0f, 0.062f, 0.560f};
    case Slot::Underbarrel: return {0.0f, -0.090f, 0.315f};
    case Slot::Magazine: return {0.006f, -0.140f, 0.129f};
    case Slot::Ammo: return {-0.046f, -0.065f, 0.129f};
    case Slot::Stock: return {0.0f, -0.016f, -0.285f};
    case Slot::Grip: return {0.0f, -0.125f, -0.090f};
    case Slot::SideRail: return {-0.042f, 0.014f, 0.305f};
    case Slot::Trigger: return {0.0f, -0.052f, -0.028f};
    case Slot::ConversionKit: return {0.0f, 0.035f, 0.160f};
    case Slot::Cosmetic: return {0.0f, 0.018f, 0.280f};
    case Slot::Charm: return pkp_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
