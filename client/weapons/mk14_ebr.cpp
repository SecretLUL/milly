#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 21. Mk 14 Mod 1 EBR (7.62x51mm NATO Modern Chassis DMR)
//     Calibrated from true 90-deg right & left side-profile reference photos:
//     Total length 98.0 cm (z = -0.371 .. +0.609 m), height 20.1 cm
//     (y = -0.136 .. +0.064 m), bore axis BARREL_Y = +0.018 m, iron sight
//     line SIGHT_LINE = +0.0545 m.
//     Features: M4 6-pos waffle telescoping stock & AR buffer tube with grey
//     steel castle nut, raked ERGO textured pistol grip, M14 curved arc() steel
//     trigger guard & safety, Sage machined aluminum lower chassis with 4
//     circular lightening holes + front oblong pocket, open-top M14 steel upper
//     receiver with exposed bare-steel bolt & reciprocating right-side op-rod
//     charging handle, left-side bolt release & dovetail boss, 20-rd straight
//     7.62 box mag with center rib & paddle release, Kydex polymer side panels
//     with rivets & vents, full-length quad Picatinny rails, left QD sling
//     mount, 18" barrel + under-barrel gas cylinder/band/lock/grey plug,
//     Smith Enterprise Vortex 4-prong flash hider, M14 National Match hooded
//     aperture iron sights, and Mk 14 CQB / M39 EMR conversion kits.
// ---------------------------------------------------------------------------

namespace mk14_parts {
constexpr float BARREL_Y = 0.018f;
constexpr float SIGHT_LINE = 0.0545f;

// Local attachment mount points (calibrated from Step a/b)
constexpr Vec3 OPTIC{0.0f, 0.0475f, 0.045f};
constexpr Vec3 STOCK{0.0f, -0.009f, -0.104f};
constexpr Vec3 GRIP{0.0f, -0.085f, -0.092f};
constexpr Vec3 AMMO_TAG{-0.0235f, 0.000f, 0.065f};
constexpr Vec3 CHARM{-0.0232f, -0.008f, -0.095f};

// Authentic Mk 14 Mod 1 EBR palette (charcoal Sage chassis, matte polymer, dark parkerized steel)
constexpr unsigned int CHASSIS_ALUM = 0x34383D; // Sage machined charcoal aluminum chassis
constexpr unsigned int POLY_DARK = 0x22252A;    // Kydex handguard panels, M4 stock, ERGO grip
constexpr unsigned int RECEIVER_STEEL = 0x2A2E34;
constexpr unsigned int MAG_STEEL = 0x3E4349;    // parkerized grey-black 20-rd M14 steel mag
constexpr unsigned int FLASH_GREY = 0x7E848C;   // stepped grey steel flash hider collar & gas plug
constexpr unsigned int RAIL_LUG = 0x292D33;     // subtle Picatinny tooth contrast

// Draws authentic M4 6-position waffle telescoping buttstock on AR buffer tube.
void drawM4WaffleStock(WeaponBuilder& b, unsigned int stockCol, bool emrCheekRiser) {
    const unsigned int stockAcc = b.tone(stockCol, 0.84f);

    // Knurled grey steel castle nut collar (z = -0.123 .. -0.111, firmly docked into stock adapter)
    b.cylinderZ({0.0f, -0.009f, -0.117f}, 0.0365f, 0.014f, FLASH_GREY);
    for (int i = 0; i < 4; ++i) {
        const float a = 0.5f * PI * static_cast<float>(i);
        b.steel({std::cos(a) * 0.0182f, -0.009f + std::sin(a) * 0.0182f, -0.117f}, {0.0024f, 0.0024f, 0.0055f}, DARK,
                Mat4{}, Shape::Box);
    }

    // Exposed matte-black AR buffer tube + lower position rail (z = -0.218 .. -0.120)
    b.cylinderZ({0.0f, -0.009f, -0.169f}, 0.0305f, 0.100f, DARK);
    b.steel({0.0f, -0.0245f, -0.174f}, {0.014f, 0.007f, 0.088f}, DARK);

    // M4 waffle stock main upper tubular sleeve (z = -0.370 .. -0.214, y = -0.031 .. +0.012, W = 0.042)
    b.polymer({0.0f, -0.0095f, -0.292f}, {0.042f, 0.043f, 0.156f}, stockCol);
    // Molded longitudinal top comb rib & side waffle ribs
    b.polymer({0.0f, 0.0125f, -0.292f}, {0.028f, 0.004f, 0.150f}, stockAcc);
    for (float sx : {-1.0f, 1.0f}) {
        // Horizontal reinforcement ribs + 2x4 recessed waffle cooling slots along both flanks
        for (float ry : {-0.025f, -0.015f, -0.005f}) {
            b.polymer({sx * 0.0214f, ry, -0.292f}, {0.0014f, 0.0026f, 0.144f}, stockAcc, Mat4{}, Shape::Box);
        }
        for (int row = 0; row < 2; ++row) {
            const float sy = -0.020f + 0.010f * static_cast<float>(row);
            for (int col = 0; col < 4; ++col) {
                const float sz = -0.344f + 0.032f * static_cast<float>(col);
                b.part({sx * 0.0216f, sy, sz}, {0.0010f, 0.0048f, 0.023f}, BLACK, Mat4{}, InstanceKind::Normal);
            }
        }
    }

    // Stepped lower adjustment latch housing (z = -0.300 .. -0.246, y = -0.055 .. -0.029)
    b.polymer({0.0f, -0.042f, -0.273f}, {0.026f, 0.026f, 0.054f}, stockCol);
    b.polymer({0.0f, -0.043f, -0.273f}, {0.028f, 0.016f, 0.038f}, stockAcc);
    // Bottom lock-pin nut protruding under adjustment latch
    b.cylinderY({0.0f, -0.058f, -0.270f}, 0.009f, 0.009f, STEEL);
    b.cylinderX({0.0f, -0.058f, -0.270f}, 0.0045f, 0.011f, PIN, InstanceKind::WeaponBare);
    // Slanted quick-release adjustment lever fin pointing down-rearward
    b.polymer({0.0f, -0.055f, -0.307f}, {0.017f, 0.036f, 0.026f}, stockAcc, rotationX(-0.66f));

    // Rear angled M4 buttstock heel-to-toe & slanted front edge (toe at z = -0.354, y = -0.114)
    b.polymer({0.0f, -0.058f, -0.358f}, {0.038f, 0.112f, 0.024f}, stockCol, rotationX(-0.10f));
    b.wedge({0.0f, -0.066f, -0.331f}, {0.033f, 0.090f, 0.036f}, stockCol, rotationX(PI), InstanceKind::WeaponPolymer);
    // Rear upper sling slot cutout & molded toe rib
    b.part({0.0f, -0.036f, -0.354f}, {0.0392f, 0.0065f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
    // Bottom rear steel sling loop eyelet at toe (matches reference photo!)
    b.steel({0.0f, -0.115f, -0.350f}, {0.015f, 0.011f, 0.012f}, DARK, rotationX(-0.35f));
    b.cylinderX({0.0f, -0.118f, -0.348f}, 0.007f, 0.018f, PIN, InstanceKind::WeaponBare);

    // Slanted ribbed rubber buttpad on rear face (z = -0.371)
    b.polymer({0.0f, -0.054f, -0.367f}, {0.039f, 0.116f, 0.008f}, RUBBER, rotationX(-0.10f));
    for (int i = 0; i < 6; ++i) {
        const float f = static_cast<float>(i);
        b.polymer({0.0f, -0.098f + 0.018f * f, -0.3665f - 0.0018f * f}, {0.032f, 0.0038f, 0.0028f}, BLACK,
                  rotationX(-0.10f), Shape::Box);
    }

    if (emrCheekRiser) {
        // M39 EMR elevated precision cheek saddle on stock comb
        b.polymer({0.0f, 0.023f, -0.285f}, {0.038f, 0.016f, 0.110f}, stockAcc);
        b.cylinderX({0.0f, 0.015f, -0.252f}, 0.008f, 0.042f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({0.0f, 0.015f, -0.318f}, 0.008f, 0.042f, PIN, InstanceKind::WeaponBare);
    }
}

// Draws authentic Smith Enterprise / Vortex 4-prong flash hider on Mk 14 Mod 1 EBR.
// Returns frontmost Z coordinate.
float drawVortexFlashHider(WeaponBuilder& b, float barrelEnd) {
    // Stepped brushed grey-steel rear collar & castle nut (z = barrelEnd .. barrelEnd + 0.034)
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.006f}, 0.0225f, 0.014f, FLASH_GREY);
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.020f}, 0.0240f, 0.016f, FLASH_GREY);
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.031f}, 0.0218f, 0.009f, STEEL);
    // Dark recessed bore tube inside flash hider base
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.038f}, 0.0135f, 0.012f, BLACK, InstanceKind::Normal);
    // 4 distinct Vortex flash-hider prongs at 45/135/225/315 deg with open cross-slots between them!
    const float prongLen = 0.041f;
    const float prongZ = barrelEnd + 0.034f + 0.5f * prongLen;
    for (int i = 0; i < 4; ++i) {
        const float angle = (0.25f + 0.5f * static_cast<float>(i)) * PI;
        const float px = std::cos(angle) * 0.0082f;
        const float py = BARREL_Y + std::sin(angle) * 0.0082f;
        b.steel({px, py, prongZ}, {0.0056f, 0.0056f, prongLen}, STEEL, rotationZ(angle), Shape::Bevel);
    }
    return barrelEnd + 0.075f;
}

// Draws straight 7.62x51mm M14 box magazine variants (standard 20-rd, compact 10-rd, extended 30-rd,
// fast-reload bumper + Ranger pull loop, dual clamped mags, or 50-rd X-14 steel drum).
// Returns bottom Y coordinate of magazine body (for ammo color band / reload hand target).
float drawMk14Magazine(WeaponBuilder& b, const std::string& mag, unsigned int magCol, bool emr) {
    const unsigned int ribCol = b.tone(magCol, 0.84f);
    const float magZ = 0.090f;
    const float magTopY = -0.028f;
    const Mat4 magRot = rotationX(-0.095f);

    if (mag == "drum") {
        // Heavy 7.62 steel feed neck docked cleanly into chassis + X-14 drum housing
        b.steel({0.0f, -0.060f, magZ}, {0.030f, 0.066f, 0.078f}, DARK);
        const Vec3 dc{0.0f, -0.136f, magZ + 0.004f};
        b.cylinderZ(dc, 0.118f, 0.064f, DARK);
        b.cylinderZ(dc, 0.121f, 0.010f, STEEL);                                              // center reinforcement ring
        b.cylinderZ(dc + Vec3{0.0f, 0.0f, 0.034f}, 0.074f, 0.006f, magCol);                  // front drum face
        b.cylinderZ(dc + Vec3{0.0f, 0.0f, 0.038f}, 0.030f, 0.004f, DARK);                    // front hub
        b.cylinderZ(dc + Vec3{0.0f, 0.0f, -0.034f}, 0.074f, 0.006f, STEEL);                  // rear plate
        b.cylinderZ(dc + Vec3{0.0f, 0.0f, -0.038f}, 0.036f, 0.006f, DARK);                   // rear winder boss
        b.cylinderZ(dc + Vec3{0.0f, 0.0f, -0.041f}, 0.016f, 0.004f, PIN, InstanceKind::WeaponBare); // winding key
        return -0.195f;
    }

    if (mag == "dual_mag") {
        const float h = 0.103f;
        const Vec3 c1{0.0f, magTopY - 0.5f * h, magZ};
        const Vec3 c2{0.037f, magTopY - 0.5f * h - 0.010f, magZ};
        for (const Vec3& c : {c1, c2}) {
            b.steel(c, {0.027f, h, 0.078f}, magCol, magRot);
            for (float sx : {-0.0140f, 0.0140f}) {
                b.steel(c + Vec3{sx, 0.002f, 0.002f}, {0.0018f, h - 0.018f, 0.011f}, ribCol, magRot, Shape::Box);
            }
            b.steel(c + Vec3{0.0f, -0.5f * h - 0.0025f, 0.004f}, {0.030f, 0.006f, 0.082f}, DARK, magRot);
        }
        // Dual steel coupling clamp bands + locking bolts
        b.steel({0.0185f, -0.070f, magZ + 0.002f}, {0.068f, 0.012f, 0.082f}, DARK, magRot);
        b.steel({0.0185f, -0.106f, magZ + 0.005f}, {0.068f, 0.012f, 0.082f}, DARK, magRot);
        b.cylinderX({-0.016f, -0.088f, magZ + 0.003f}, 0.0065f, 0.004f, PIN, InstanceKind::WeaponBare);
        return magTopY - h;
    }

    float magH = emr ? 0.072f : 0.099f; // default 20-rd straight 7.62 box (or sleek 10-rd EMR match mag)
    if (mag == "mag_compact") magH = 0.068f;
    else if (mag == "mag_extended") magH = 0.148f;

    const Vec3 center{0.0f, magTopY - 0.5f * magH, magZ + 0.004f};
    b.steel(center, {0.0275f, magH, 0.0785f}, magCol, magRot);
    // Authentic M14 stamped vertical center stiffening rib & rear guide groove on both flanks
    for (float sx : {-0.0142f, 0.0142f}) {
        b.steel(center + Vec3{sx, 0.002f, 0.002f}, {0.0018f, magH - 0.016f, 0.011f}, ribCol, magRot, Shape::Box);
        b.steel(center + Vec3{sx, 0.002f, -0.023f}, {0.0015f, magH - 0.020f, 0.006f}, ribCol, magRot, Shape::Box);
    }

    const Vec3 down{0.0f, -std::cos(-0.095f), -std::sin(-0.095f)};
    const Vec3 fwd{0.0f, -std::sin(-0.095f), std::cos(-0.095f)};
    const Vec3 magBotCenter = center + down * (0.5f * magH);

    if (mag == "mag_fast") {
        // Flared rubberized fast-reload bumper + sculpted orange Ranger pull loop
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        const Vec3 bp = magBotCenter + down * 0.005f;
        b.polymer(bp, {0.037f, 0.014f, 0.089f}, RUBBER, magRot);
        b.polymer(bp + down * 0.013f + fwd * 0.019f, {0.021f, 0.017f, 0.0065f}, LOOP_ACCENT, magRot);
        b.polymer(bp + down * 0.013f - fwd * 0.019f, {0.021f, 0.017f, 0.0065f}, LOOP_ACCENT, magRot);
        b.polymer(bp + down * 0.022f, {0.023f, 0.0065f, 0.046f}, LOOP_ACCENT, magRot);
        return magBotCenter.y - 0.010f;
    }

    // Parkerized steel floorplate lip
    const float padH = (mag == "mag_extended") ? 0.012f : 0.0055f;
    b.steel(magBotCenter + down * (0.5f * padH - 0.001f), {0.030f, padH, 0.0825f}, DARK, magRot);
    return magBotCenter.y - padH;
}

} // namespace mk14_parts

void buildMk14Ebr(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int chassisCol = mk14_parts::CHASSIS_ALUM;
    unsigned int polyCol = mk14_parts::POLY_DARK;
    unsigned int steelCol = mk14_parts::RECEIVER_STEEL;
    unsigned int magCol = mk14_parts::MAG_STEEL;

    const bool camoed = t.model(Slot::Cosmetic) == "camo";
    if (camoed) {
        const unsigned int light = t.colorOf(Slot::Cosmetic, mk14_parts::CHASSIS_ALUM);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        chassisCol = light;
        polyCol = dark;
        steelCol = b.tone(dark, 0.90f);
        magCol = b.tone(light, 0.84f);
    }
    const unsigned int chassisAcc = b.tone(chassisCol, 0.86f);
    const unsigned int polyAcc = b.tone(polyCol, 0.82f);

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool cqb = conv == "mk14_cqb";
    const bool emr = conv == "mk14_emr";

    // --- 1. Sage machined aluminum lower chassis & stock adapter block -------
    // Main lower chassis (z = -0.052 .. +0.160, y = -0.035 .. +0.012, W = 0.046)
    const PartBox lowerChassis = b.steel({0.0f, -0.0115f, 0.054f}, {0.046f, 0.047f, 0.212f}, chassisCol);
    // Tapered rear stock adapter block (z = -0.114 .. -0.051, y = -0.031 .. +0.013, W = 0.0426)
    const PartBox stockAdapter = b.behind(lowerChassis, {0.0426f, 0.044f, 0.064f}, chassisCol, {0.0f, 0.002f, 0.0f});
    // Rounded rear adapter shoulder collar + rear receiver tang bridge
    b.cylinderZ({0.0f, -0.009f, -0.098f}, 0.041f, 0.032f, chassisAcc);
    b.steel({0.0f, 0.009f, -0.068f}, {0.036f, 0.012f, 0.034f}, chassisAcc);
    // Machined flank lightening channels, 4 circular holes & front pocket (both left & right flanks!)
    for (float sx : {-1.0f, 1.0f}) {
        // Upper longitudinal CNC flute along lower chassis
        b.steel({sx * 0.0234f, -0.003f, 0.028f}, {0.0012f, 0.0065f, 0.148f}, chassisAcc, Mat4{}, Shape::Box);
        // Recessed dark bar & 4 iconic circular Sage chassis lightening holes
        b.steel({sx * 0.0233f, -0.019f, 0.079f}, {0.0010f, 0.012f, 0.066f}, chassisAcc, Mat4{}, Shape::Box);
        for (int i = 0; i < 4; ++i) {
            const float hz = 0.056f + 0.015f * static_cast<float>(i);
            b.cylinderX({sx * 0.0237f, -0.019f, hz}, 0.0085f, 0.0012f, BLACK, InstanceKind::Normal);
        }
        // Front circular lightening hole + socket-head chassis screw ahead of the 4 holes
        b.cylinderX({sx * 0.0236f, -0.019f, 0.134f}, 0.0075f, 0.0012f, BLACK, InstanceKind::Normal);
        b.cylinderX({sx * 0.0236f, -0.019f, 0.121f}, 0.0046f, 0.0016f, PIN, InstanceKind::WeaponBare);
        // Rear chassis cross-pin above grip
        b.cylinderX({sx * 0.0226f, -0.016f, -0.044f}, 0.0055f, 0.0020f, PIN, InstanceKind::WeaponBare);
    }
    if (emr) {
        // M39 EMR match chassis side plate accent in bronze
        for (float sx : {-1.0f, 1.0f}) {
            b.bare({sx * 0.0237f, 0.005f, 0.058f}, {0.0012f, 0.0055f, 0.072f}, BRONZE, Mat4{}, Shape::Box);
        }
    }

    // --- 2. M14 steel upper receiver, open action, exposed bolt & op-rod -----
    // Left & right receiver walls framing the open-top Garand/M14 action (z = -0.046 .. +0.160)
    const PartBox rearBridge = b.steel({0.0f, 0.024f, -0.022f}, {0.039f, 0.030f, 0.050f}, steelCol);
    b.steel({0.0f, 0.025f, 0.140f}, {0.040f, 0.030f, 0.044f}, steelCol); // front receiver ring
    b.steel({-0.0162f, 0.023f, 0.060f}, {0.0076f, 0.028f, 0.122f}, steelCol); // closed left wall
    b.steel({0.0155f, 0.016f, 0.060f}, {0.0070f, 0.014f, 0.122f}, steelCol);  // lower right track wall
    // Open-top dark receiver trough
    b.part({0.0f, 0.021f, 0.062f}, {0.025f, 0.018f, 0.116f}, BLACK, Mat4{}, InstanceKind::Normal);
    // Stripper-clip guide bridge ahead of rear sight (split left/right so ADS sight corridor stays clear!)
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0110f, 0.0415f, 0.042f}, {0.0075f, 0.0065f, 0.030f}, DARK);
    }
    b.steel({0.0f, 0.0385f, 0.042f}, {0.026f, 0.0035f, 0.028f}, steelCol);

    // Left-side (-X) M14 bolt-stop release paddle & receiver scope dovetail boss (visible in 1st-person!)
    b.steel({-0.0218f, 0.022f, 0.062f}, {0.0042f, 0.014f, 0.018f}, DARK);
    b.cylinderX({-0.0238f, 0.022f, 0.062f}, 0.005f, 0.0022f, PIN, InstanceKind::WeaponBare);
    b.steel({-0.0212f, 0.022f, 0.122f}, {0.0036f, 0.012f, 0.022f}, DARK);
    b.cylinderX({-0.0232f, 0.022f, 0.122f}, 0.0055f, 0.0020f, PIN, InstanceKind::WeaponBare);
    // Right-side (+X) rear selector lock boss
    b.steel({0.0212f, 0.022f, -0.022f}, {0.0045f, 0.014f, 0.014f}, DARK);

    // Exposed bare-steel M14 rotating bolt & reciprocating right-side (+X) op-rod / charging handle
    const float boltStroke = 0.062f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {0.022f, 0.030f, 0.062f};
    b.cylinderZ({0.0f, 0.027f, 0.072f - boltStroke}, 0.0195f, 0.106f, BOLT_METAL, InstanceKind::WeaponBare);
    b.bare({0.008f, 0.028f, 0.080f - boltStroke}, {0.016f, 0.011f, 0.092f}, BOLT_METAL);
    // Right-side reciprocating operating rod bar & signature curved charging handle hump
    b.bare({0.0215f, 0.025f, 0.118f - boltStroke}, {0.0065f, 0.012f, 0.088f}, BOLT_METAL);
    b.bare({0.0235f, 0.031f, 0.132f - boltStroke}, {0.0095f, 0.013f, 0.044f}, BOLT_METAL);
    const Vec3 chPos{0.0295f, 0.027f, 0.108f - boltStroke};
    b.cylinderX(chPos, 0.0095f, 0.016f, BOLT_METAL, InstanceKind::WeaponBare);
    b.bare(chPos + Vec3{0.006f, 0.002f, -0.005f}, {0.006f, 0.010f, 0.016f}, PIN);
    (void)rearBridge;

    // --- 3. Kydex/polymer handguard & Sage quad Picatinny rail ---------------
    const float hgBack = 0.158f;
    const float hgFront = cqb ? 0.372f : (emr ? 0.448f : 0.423f);
    const float hgLen = hgFront - hgBack;
    const float hgMid = 0.5f * (hgBack + hgFront);
    // Main machined aluminum quad-rail core docked directly in front of lower chassis
    b.steel({0.0f, 0.009f, hgMid}, {0.045f, 0.064f, hgLen}, chassisCol);

    // Textured matte Kydex polymer lower side shrouds (z = +0.160 .. kydexFront)
    const float kydexFront = cqb ? 0.295f : (emr ? 0.345f : 0.326f);
    const float kydexLen = kydexFront - 0.160f;
    const float kydexMid = 0.160f + 0.5f * kydexLen;
    b.polymer({0.0f, -0.001f, kydexMid}, {0.052f, 0.059f, kydexLen}, polyCol);
    // Subtle molded upper Kydex shoulder & side rivets + 4 recessed vent holes per flank (matches ref!)
    for (float sx : {-1.0f, 1.0f}) {
        b.polymer({sx * 0.0262f, -0.002f, kydexMid}, {0.0010f, 0.048f, kydexLen - 0.012f}, polyAcc, Mat4{}, Shape::Box);
        // Small stainless panel mounting screws along upper Kydex line
        b.cylinderX({sx * 0.0266f, 0.019f, 0.184f}, 0.0040f, 0.0014f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({sx * 0.0266f, 0.019f, kydexFront - 0.072f}, 0.0040f, 0.0014f, PIN, InstanceKind::WeaponBare);
        // 4 fine ventilation dots on Kydex shroud (2x2 pattern matching photo)
        for (float vz : {kydexMid + 0.012f, kydexMid + 0.042f}) {
            b.cylinderX({sx * 0.0268f, 0.013f, vz}, 0.0036f, 0.0010f, BLACK, InstanceKind::Normal);
            b.cylinderX({sx * 0.0268f, -0.008f, vz}, 0.0036f, 0.0010f, BLACK, InstanceKind::Normal);
        }
    }

    // Full-length top Picatinny rail + crenellated cross-lugs (z = +0.148 .. hgFront, top +0.0475)
    const float topRailStart = 0.148f;
    const float topRailLen = hgFront - topRailStart;
    b.steel({0.0f, 0.0432f, topRailStart + 0.5f * topRailLen}, {0.024f, 0.0068f, topRailLen}, DARK);
    for (float z = topRailStart + 0.007f; z <= hgFront - 0.006f; z += 0.0125f) {
        b.steel({0.0f, 0.0473f, z}, {0.022f, 0.0022f, 0.0062f}, mk14_parts::RAIL_LUG, Mat4{}, Shape::Box);
    }

    // Oblong upper chassis cooling vents along BOTH upper rail sides (z = +0.185 .. hgFront - 0.012)
    for (float sx : {-1.0f, 1.0f}) {
        for (float vz = 0.215f; vz <= hgFront - 0.022f; vz += 0.036f) {
            b.part({sx * 0.0230f, 0.032f, vz}, {0.0016f, 0.0085f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
    }

    // Forward exposed quad-rail section (side rails + bottom rail + lower cooling slots)
    const float fwdRailStart = kydexFront - 0.002f;
    const float fwdRailEnd = hgFront - 0.003f;
    const float fwdRailLen = fwdRailEnd - fwdRailStart;
    const float fwdRailMid = 0.5f * (fwdRailStart + fwdRailEnd);
    // Bottom Picatinny rail + cross-lugs (bottom y = -0.029)
    b.steel({0.0f, -0.0252f, fwdRailMid}, {0.024f, 0.0070f, fwdRailLen}, DARK);
    for (float z = fwdRailStart + 0.006f; z <= fwdRailEnd - 0.006f; z += 0.0125f) {
        b.steel({0.0f, -0.0294f, z}, {0.022f, 0.0022f, 0.0062f}, mk14_parts::RAIL_LUG, Mat4{}, Shape::Box);
    }
    // Left & right forward side Picatinny rails + cross-lugs + lower vents
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0250f, 0.002f, fwdRailMid}, {0.0060f, 0.021f, fwdRailLen}, DARK);
        for (float z = fwdRailStart + 0.006f; z <= fwdRailEnd - 0.006f; z += 0.0125f) {
            b.steel({sx * 0.0286f, 0.002f, z}, {0.0022f, 0.017f, 0.0060f}, mk14_parts::RAIL_LUG, Mat4{}, Shape::Box);
        }
        // Lower oblong slots below side rail
        for (float vz = fwdRailStart + 0.018f; vz <= fwdRailEnd - 0.016f; vz += 0.034f) {
            b.part({sx * 0.0230f, -0.015f, vz}, {0.0016f, 0.0065f, 0.022f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
    }
    // Signature LEFT-SIDE (-X) grey steel QD sling mount clamp (seen clearly on left reference photo!)
    const float qdZ = hgFront - 0.048f;
    b.steel({-0.0245f, 0.023f, qdZ}, {0.0065f, 0.016f, 0.026f}, mk14_parts::FLASH_GREY);
    b.cylinderX({-0.0280f, 0.023f, qdZ - 0.006f}, 0.0042f, 0.0018f, DARK);
    b.cylinderX({-0.0280f, 0.023f, qdZ + 0.006f}, 0.0042f, 0.0018f, DARK);
    b.cylinderX({-0.0280f, 0.029f, qdZ}, 0.0075f, 0.0025f, PIN, InstanceKind::WeaponBare);

    if (cqb && t.model(Slot::Underbarrel).empty()) {
        // CQB Kit compact angled handstop lip at front of bottom rail (narrower than rail lugs -> 0 Z-fight)
        b.polymer({0.0f, -0.036f, fwdRailEnd - 0.014f}, {0.0195f, 0.016f, 0.018f}, polyAcc, rotationX(-0.38f));
    }

    // --- 4. Raked ERGO pistol grip, M14 curved trigger guard & controls ------
    b.polymer({0.0f, -0.038f, -0.068f}, {0.033f, 0.020f, 0.048f}, polyCol); // grip tang solidly docked
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        // Authentic steeply raked ERGO/Hogue textured pistol grip (aligned precisely to ref_diff!)
        const Mat4 gripRot = rotationX(0.54f);
        b.polymer({0.0f, -0.081f, -0.092f}, {0.0325f, 0.098f, 0.042f}, polyCol, gripRot);
        // Contoured stippled grip side panels + ergonomic palm swell
        b.polymer({0.0f, -0.082f, -0.093f}, {0.0348f, 0.068f, 0.030f}, polyAcc, gripRot);
        // Forward upper beaver-tail finger shelf & contoured lower grip heel
        b.polymer({0.0f, -0.045f, -0.056f}, {0.026f, 0.011f, 0.014f}, polyCol, rotationX(0.25f));
        b.polymer({0.0f, -0.123f, -0.114f}, {0.034f, 0.008f, 0.045f}, polyAcc, gripRot);
    } else {
        WeaponBuilder gb{model};
        gb.base = offsetBox(M4_GRIP, mk14_parts::GRIP);
        gb.identity = false;
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, polyCol);
    }

    // Classic M14 curved steel trigger guard via arc() + trigger + safety + mag paddle release
    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.arc({0.0f, -0.033f, -0.046f}, {0.0f, -0.098f, -0.019f}, {0.0f, -0.033f, 0.008f}, 0.013f, 0.0044f, 10, DARK);
    b.steel({0.0f, -0.047f, -0.022f}, {0.0052f, 0.026f, 0.0062f}, trigCol ? trigCol : DARK, rotationX(-0.24f));
    // M14 front-of-guard steel safety tab & trigger-guard latch pin
    b.steel({0.0f, -0.044f, 0.008f}, {0.010f, 0.012f, 0.009f}, STEEL);
    b.cylinderX({0.0f, -0.045f, 0.008f}, 0.005f, 0.013f, PIN, InstanceKind::WeaponBare);
    // Iconic M14 rocking magazine release paddle directly behind magazine well
    b.steel({0.0f, -0.044f, 0.041f}, {0.010f, 0.020f, 0.0065f}, DARK, rotationX(-0.22f));
    if (trigCol) {
        // Left-side anodized competition trigger pin visible in 1st-person
        b.cylinderX({-0.0235f, -0.022f, -0.022f}, 0.0095f, 0.0045f, trigCol);
        b.steel({-0.0240f, -0.022f, -0.008f}, {0.0038f, 0.005f, 0.016f}, trigCol, Mat4{}, Shape::Box);
    }

    // --- 5. 20-rd straight 7.62x51mm steel box magazine & ammo ---------------
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.032f, 0.126f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.024f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);

    const std::string& mag = t.model(Slot::Magazine);
    const float magBottom = mk14_parts::drawMk14Magazine(b, mag, magCol, emr);
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved && mag != "drum") {
            b.polymer({0.0f, magBottom + 0.022f, 0.094f}, {0.0315f, 0.011f, 0.082f}, ammoCol, rotationX(-0.095f));
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, mk14_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 6. Stock assembly (M4 waffle stock / shared stocks / no_stock) ------
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            mk14_parts::drawM4WaffleStock(b, polyCol, emr);
        } else if (stock == "no_stock") {
            // Compact Sage rear folding block + bare steel QD sling ring
            b.steel({0.0f, -0.009f, stockAdapter.back() - 0.007f}, {0.038f, 0.044f, 0.016f}, DARK);
            b.cylinderZ({0.0f, -0.009f, stockAdapter.back() - 0.018f}, 0.022f, 0.008f, STEEL);
            b.cylinderZ({0.0f, -0.009f, stockAdapter.back() - 0.023f}, 0.011f, 0.004f, PIN, InstanceKind::WeaponBare);
        } else {
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, mk14_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, polyCol);
        }
    }

    // --- 7. 18" barrel, under-barrel M14 gas cylinder & Vortex flash hider ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = cqb ? 0.088f : (emr ? 0.165f : 0.118f);
    float barrelDia = emr ? 0.022f : 0.018f;
    if (barrel == "barrel_short") barrelLen *= 0.65f;
    else if (barrel == "barrel_long") barrelLen *= 1.38f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.12f;
        barrelDia = 0.025f;
    } else if (barrel == "barrel_carbon") {
        barrelDia = 0.021f;
    }
    const float barrelStart = hgFront - 0.008f;
    const float barrelEnd = barrelStart + barrelLen;
    const std::string& muzzle = t.model(Slot::Muzzle);
    // Slightly extend barrel by 2 mm into shared muzzle QD mount so barrelEnd face never Z-fights!
    const float barrelDrawLen = muzzle.empty() ? barrelLen : (barrelLen + 0.002f);
    b.cylinderZ({0.0f, mk14_parts::BARREL_Y, barrelStart + 0.5f * barrelDrawLen}, barrelDia, barrelDrawLen,
                barrel == "barrel_carbon" ? 0x22252A : steelCol);

    if (barrel == "barrel_heavy" || emr) {
        // Match barrel stabilizer collars
        for (int i = 0; i < 2; ++i) {
            const float rz = barrelStart + (0.28f + 0.34f * static_cast<float>(i)) * barrelLen;
            b.cylinderZ({0.0f, mk14_parts::BARREL_Y, rz}, barrelDia + 0.0045f, 0.007f, STEEL);
        }
    } else if (barrel == "barrel_carbon") {
        for (int i = 0; i < 2; ++i) {
            const float rz = barrelStart + (0.30f + 0.36f * static_cast<float>(i)) * barrelLen;
            b.cylinderZ({0.0f, mk14_parts::BARREL_Y, rz}, barrelDia + 0.0028f, 0.0045f, BOLT_METAL,
                        InstanceKind::WeaponBare);
        }
    }
    if (cqb) {
        b.cylinderZ({0.0f, mk14_parts::BARREL_Y, barrelStart + 0.016f}, barrelDia + 0.0055f, 0.018f, BRONZE,
                    InstanceKind::WeaponBare);
    }

    // Parallel M14 under-barrel gas cylinder, barrel band, front gas lock & brushed grey gas plug
    const float gasEnd = barrelEnd - 0.005f;
    const float gasLen = gasEnd - barrelStart;
    b.cylinderZ({0.0f, -0.004f, barrelStart + 0.5f * gasLen}, 0.016f, gasLen, steelCol);
    // Front light-grey steel gas cylinder plug protruding under flash hider collar
    b.cylinderZ({0.0f, -0.004f, gasEnd + 0.006f}, 0.013f, 0.015f, mk14_parts::FLASH_GREY);
    b.cylinderZ({0.0f, -0.004f, gasEnd + 0.014f}, 0.0085f, 0.003f, DARK);
    // Front gas-lock block bridging barrel & gas cylinder
    const float gasLockZ = barrelEnd - 0.012f;
    b.steel({0.0f, 0.007f, gasLockZ}, {0.020f, 0.034f, 0.024f}, steelCol);
    b.cylinderZ({0.0f, -0.004f, gasLockZ}, 0.0195f, 0.024f, DARK);
    // Mid barrel/gas-cylinder stabilizer band + clamping screw
    if (barrelLen > 0.075f) {
        const float bandZ = barrelStart + 0.48f * barrelLen;
        b.steel({0.0f, 0.007f, bandZ}, {0.0205f, 0.034f, 0.012f}, steelCol);
        b.cylinderX({0.0f, 0.007f, bandZ}, 0.0055f, 0.023f, PIN, InstanceKind::WeaponBare);
    }

    // Muzzle: authentic Smith Enterprise Vortex 4-prong flash hider or shared muzzle attachment
    if (muzzle.empty()) {
        const float muzzleFront = mk14_parts::drawVortexFlashHider(b, barrelEnd);
        model.muzzle = {0.0f, mk14_parts::BARREL_Y, muzzleFront};
    } else {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, mk14_parts::BARREL_Y, barrelEnd}));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    }

    // --- 8. M14 National Match Iron Sights & Receiver Scope Mount Bridge -----
    const std::string& optic = t.model(Slot::Optic);
    const bool lowOptic = optic == "red_dot" || optic == "holo" || optic == "optic_micro";
    model.sightHeight = mk14_parts::SIGHT_LINE;

    // Front M14 National Match castle sight tower on gas-lock
    const float frontEarTop = lowOptic ? 0.050f : 0.059f;
    const float frontEarH = frontEarTop - 0.037f;
    b.steel({0.0f, 0.032f, gasLockZ}, {0.0145f, 0.019f, 0.019f}, steelCol);
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0068f, 0.037f + 0.5f * frontEarH, gasLockZ}, {0.0028f, frontEarH, 0.016f}, steelCol, Mat4{},
                Shape::Box);
    }
    if (!lowOptic) {
        // Fine central front blade + crisp white aim tip at exact SIGHT_LINE
        b.steel({0.0f, 0.0465f, gasLockZ}, {0.0022f, 0.0155f, 0.0038f}, DARK, Mat4{}, Shape::Box);
    }

    if (optic.empty()) {
        // Authentic M14 hooded aperture rear sight (z = -0.018 .. +0.008, top +0.062)
        const float rearZ = -0.005f;
        b.steel({0.0f, 0.043f, rearZ}, {0.025f, 0.013f, 0.024f}, steelCol);
        // Twin hooded protective rear sight ears framing open peep channel centered at SIGHT_LINE
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0086f, 0.0545f, rearZ}, {0.0038f, 0.015f, 0.017f}, steelCol, Mat4{}, Shape::Box);
            b.steel({sx * 0.0058f, 0.0608f, rearZ}, {0.0032f, 0.0052f, 0.017f}, steelCol,
                    rotationZ(sx * 0.25f * PI), Shape::Box);
        }
        // Left elevation drum (-X) and right windage drum (+X) with brushed index centers
        for (float sx : {-1.0f, 1.0f}) {
            b.cylinderX({sx * 0.0148f, 0.045f, rearZ}, 0.0145f, 0.0065f, DARK);
            b.cylinderX({sx * 0.0184f, 0.045f, rearZ}, 0.0075f, 0.0018f, PIN, InstanceKind::WeaponBare);
        }
        // Crisp luminous front sight dot 0.6 mm rearward of front blade (zero Z-fighting)
        b.part({0.0f, mk14_parts::SIGHT_LINE, gasLockZ - 0.0024f}, {0.0022f, 0.0022f, 0.0014f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    } else {
        // Low-profile Sage/Sadlak M14 cantilever scope mount bridge docked onto receiver & top rail
        b.steel({-0.0208f, 0.032f, 0.056f}, {0.0050f, 0.016f, 0.145f}, DARK); // left receiver mount rail
        b.cylinderX({-0.0238f, 0.030f, 0.122f}, 0.0065f, 0.0028f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, 0.038f, -0.028f}, {0.028f, 0.012f, 0.024f}, DARK); // rear clip-guide saddle
        b.steel({0.0f, 0.0432f, 0.050f}, {0.023f, 0.0068f, 0.200f}, DARK); // top rail bridge
        for (float z = -0.042f; z <= 0.142f; z += 0.0135f) {
            b.steel({0.0f, 0.0472f, z}, {0.021f, 0.0020f, 0.0062f}, mk14_parts::RAIL_LUG, Mat4{}, Shape::Box);
        }
        WeaponBuilder ob{model};
        ob.base = offsetBox(M4_OPTIC, mk14_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (mk14_parts::OPTIC.y - M4_OPTIC.y);
    }

    // --- 9. Underbarrel, Side Rail & Charm -----------------------------------
    Vec3 leftHand{-0.004f, -0.028f, 0.248f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        // Bipod pivot sits +8 cm ahead of M4_UNDERBARREL.z, so clamp cleanly onto forward bottom rail!
        const float ubZ = (ub == "bipod") ? (hgFront - 0.105f) : (hgFront - 0.056f);
        const Vec3 ubAnchor{0.0f, -0.0298f, ubZ};
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, ubAnchor);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, polyCol));
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        const Vec3 sideAnchor{-0.032f, 0.002f, hgFront - 0.054f};
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, sideAnchor);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, mk14_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 10. First-person & Studio hands -------------------------------------
    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.014f, std::max(magBottom + 0.036f, -0.155f), 0.098f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 chTarget = chPos + Vec3{0.012f, -0.020f, -0.014f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chTarget, pose.handCharging);
        }
        drawLongGunHands(b, {0.004f, -0.083f, -0.090f}, hand);
    }
}

Vec3 slotAnchorMk14Ebr(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.098f, 0.045f};
    case Slot::Muzzle: return {0.0f, 0.018f, 0.608f};
    case Slot::Barrel: return {0.0f, 0.045f, 0.465f};
    case Slot::Underbarrel: return {0.0f, -0.072f, 0.355f};
    case Slot::Magazine: return {0.0f, -0.105f, 0.098f};
    case Slot::Ammo: return {-0.030f, 0.002f, 0.065f};
    case Slot::Stock: return {0.0f, -0.020f, -0.295f};
    case Slot::Grip: return {0.0f, -0.118f, -0.102f};
    case Slot::SideRail: return {-0.038f, 0.002f, 0.360f};
    case Slot::Trigger: return {0.0f, -0.056f, -0.020f};
    case Slot::ConversionKit: return {0.0f, 0.028f, 0.120f};
    case Slot::Cosmetic: return {0.0f, 0.006f, 0.240f};
    case Slot::Charm: return mk14_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
