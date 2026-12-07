#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 7. Grenade Launcher (M32 GL / Milkor M32A1): tall straight spine bar with
//    short top rail, massive low-slung 6-chamber cylinder between round front
//    and rear yokes, angled trigger housing, high Vltor/M32 folding stock and
//    ventilated quad-rail handguard ahead of the thick 40mm barrel
// ---------------------------------------------------------------------------

namespace gl_parts {
const float BARREL_Y = 0.036f, BARREL_START = 0.154f; // aligns exactly with topmost cylinder chamber
const Vec3 DRUM{0.0f, -0.012f, 0.045f};
const Vec3 HINGE{-0.058f, -0.072f, 0.045f};
const Vec3 OPTIC{0.0f, 0.094f, 0.036f};
const Vec3 UNDERBARREL{0.0f, 0.000f, 0.265f};
const Vec3 SIDE{-0.042f, 0.036f, 0.260f};
const Vec3 STOCK{0.0f, 0.042f, -0.106f};
const Vec3 GRIP{0.0f, -0.088f, -0.125f};
const Vec3 TRIGGER{0.0f, -0.026f, -0.068f};
const Vec3 AMMO_TAG{-0.024f, 0.066f, -0.076f};
const Vec3 CHARM{-0.022f, 0.048f, -0.100f};
} // namespace gl_parts

void buildGrenadeLauncher(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int plastic = POLYMER, receiver = STEEL;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    if (cosmetic == "camo") {
        plastic = t.colorOf(Slot::Cosmetic, POLYMER);
        receiver = darken(plastic, 0.72f);
        b.applyCamo(plastic, receiver, t.pattern());
    }
    const unsigned int grenadeColor = t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, 0xD2AA48) : 0xD2AA48;
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool speedloader = conv == "speedloader" || t.model(Slot::Magazine) == "speedloader";
    const bool airburst = conv == "m32_airburst";
    const Vec3 drumCenter = airburst ? Vec3{0.0f, -0.002f, 0.045f} : gl_parts::DRUM;
    const float yokeDiam = airburst ? 0.138f : 0.160f;
    const float lowerBarY = airburst ? -0.072f : -0.094f;

    // --- Fixed outer frame: front yoke, round front/rear rings, tall spine bar ---
    // Rear round cylinder carrier ring (closed frame right behind drum)
    b.cylinderZ({0.0f, drumCenter.y, -0.032f}, yokeDiam, 0.022f, DARK);
    b.cylinderZ({0.0f, drumCenter.y, -0.022f}, yokeDiam - 0.010f, 0.006f, STEEL);
    // Front massive cylinder collar ring (with stepped front edge as on real M32A1)
    b.cylinderZ({0.0f, drumCenter.y, 0.126f}, yokeDiam, 0.034f, DARK);
    b.cylinderZ({0.0f, drumCenter.y, 0.145f}, yokeDiam - 0.020f, 0.014f, receiver);
    b.cylinderZ({0.0f, drumCenter.y, 0.130f}, yokeDiam + 0.0015f, 0.005f, PIN, InstanceKind::WeaponBare); // fine index line
    // Slim lower connecting bar between rear ring and front ring
    b.steel({0.0f, lowerBarY, 0.048f}, {0.038f, 0.011f, 0.172f}, DARK);
    // Small guard & spring pin under barrel right ahead of front ring
    b.cylinderZ({0.0f, -0.008f, 0.166f}, 0.016f, 0.026f, DARK);
    b.steel({0.0f, -0.004f, 0.184f}, {0.016f, 0.005f, 0.028f}, STEEL);
    b.steel({0.0f, -0.016f, 0.197f}, {0.016f, 0.026f, 0.005f}, STEEL);
    b.steel({0.0f, -0.027f, 0.187f}, {0.016f, 0.005f, 0.020f}, STEEL);

    // Front bridge tower (connects front ring & barrel base seamlessly to tall spine bar)
    b.steel({0.0f, 0.064f, 0.136f}, {0.044f, 0.056f, 0.034f}, receiver);
    b.steel({0.0f, 0.070f, 0.148f}, {0.048f, 0.044f, 0.016f}, STEEL);
    // Tall round spine bar directly above cylinder + short raised Picatinny rail
    b.cylinderZ({0.0f, 0.072f, 0.038f}, 0.028f, 0.195f, receiver);
    b.steel({0.0f, 0.088f, 0.038f}, {0.024f, 0.009f, 0.128f}, DARK);
    drawRailNotches(b, 0.0938f, -0.020f, 0.096f, 0.021f);
    // Massive rear bridge block (supports spine bar, stock tube & trigger housing)
    b.steel({0.0f, 0.062f, -0.076f}, {0.044f, 0.058f, 0.064f}, receiver);
    b.cylinderX({0.0f, 0.068f, -0.062f}, 0.010f, 0.048f, PIN, InstanceKind::WeaponBare); // cross bolt
    // Sling loop under rear bridge block (right in front of stock tube)
    b.steel({0.0f, 0.034f, -0.098f}, {0.018f, 0.014f, 0.022f}, DARK);
    b.cylinderX({-0.012f, 0.032f, -0.102f}, 0.014f, 0.005f, PIN, InstanceKind::WeaponBare);

    // --- Angled Milkor trigger housing behind rear ring ----------------------
    b.steel({0.0f, 0.010f, -0.066f}, {0.036f, 0.064f, 0.064f}, receiver);                 // main block under bridge
    b.wedge({0.0f, 0.002f, -0.116f}, {0.036f, 0.048f, 0.046f}, receiver, Mat4{});          // smooth slope to grip
    b.steel({0.0f, -0.020f, -0.110f}, {0.036f, 0.026f, 0.048f}, receiver);                 // transition to grip head
    // Safety lever & housing pins on left
    b.steel({-0.020f, 0.002f, -0.094f}, {0.004f, 0.007f, 0.018f}, DARK, rotationX(-0.2f));
    b.cylinderX({-0.019f, 0.014f, -0.076f}, 0.006f, 0.004f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({-0.019f, -0.010f, -0.072f}, 0.006f, 0.004f, PIN, InstanceKind::WeaponBare);
    // Large squared trigger guard + curved trigger (clearly visible ahead of grip)
    b.steel({0.0f, -0.052f, -0.068f}, {0.013f, 0.006f, 0.066f}, DARK);                  // bottom
    b.steel({0.0f, -0.034f, -0.038f}, {0.013f, 0.036f, 0.006f}, DARK);                  // front at rear ring
    b.steel({0.0f, -0.038f, -0.100f}, {0.013f, 0.030f, 0.006f}, DARK, rotationX(0.28f)); // rear to grip
    b.steel({0.0f, -0.032f, -0.070f}, {0.006f, 0.024f, 0.007f},
            t.model(Slot::Trigger) == "match_trigger" ? 0xC43A2E : PIN, rotationX(-0.26f));

    // --- 6-chamber (or compact 4-round high-pressure airburst) revolver cylinder ---
    float swing = 0.0f;
    if (pose.shell >= 0.0f) swing = 0.56f;
    else if (pose.magDrop > 0.0f) swing = 0.90f * pose.magDrop;

    const Vec3 hingePos = airburst ? Vec3{-0.048f, -0.056f, 0.045f} : gl_parts::HINGE;
    if (swing > 0.001f) {
        b.setBasis(translation(hingePos) * rotationZ(swing) * translation(hingePos * -1.0f));
    }
    const int chamberCount = airburst ? 4 : 6;
    const float chamberOrbit = airburst ? 0.038f : 0.048f;
    const float chamberDiam = airburst ? 0.047f : 0.049f;
    // Central arbor & fluted chambers (chamber 0 aligns exactly with barrel!)
    b.cylinderZ(drumCenter, airburst ? 0.042f : 0.052f, 0.132f, DARK);
    b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.067f}, 0.026f, 0.008f, BOLT_METAL, InstanceKind::WeaponBare);
    for (int i = 0; i < chamberCount; ++i) {
        const float w = 0.5f * PI + static_cast<float>(i) * (2.0f * PI / static_cast<float>(chamberCount));
        const Vec3 cPos = drumCenter + Vec3{chamberOrbit * std::cos(w), chamberOrbit * std::sin(w), 0.0f};
        b.cylinderZ(cPos, chamberDiam, 0.132f, receiver);
        if (airburst) {
            // High-pressure reinforcement collar ring around each 4-round chamber
            b.cylinderZ(cPos, chamberDiam + 0.003f, 0.016f, STEEL);
        }
        // Deep front bore + colored 40mm grenade nose visible in every chamber
        b.cylinderZ(cPos + Vec3{0.0f, 0.0f, 0.064f}, chamberDiam - 0.010f, 0.007f, BLACK, InstanceKind::Normal);
        b.cylinderZ(cPos + Vec3{0.0f, 0.0f, 0.056f}, chamberDiam - 0.018f, 0.015f, grenadeColor,
                    InstanceKind::WeaponBare);
        b.cylinderZ(cPos + Vec3{0.0f, 0.0f, -0.066f}, chamberDiam - 0.013f, 0.005f, 0xB8933C, InstanceKind::WeaponBare);
    }
    if (speedloader) {
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.072f}, 0.104f, 0.008f, BRONZE, InstanceKind::WeaponBare);
        b.cylinderZ(drumCenter + Vec3{0.0f, 0.0f, -0.077f}, 0.030f, 0.009f, PIN, InstanceKind::WeaponBare);
    }
    b.resetBasis();

    // --- Thick 40mm barrel & ventilated quad-rail handguard ------------------
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.255f;
    if (barrel == "barrel_short") barrelLen = 0.175f;
    else if (barrel == "barrel_long") barrelLen = 0.355f;
    const float barrelEnd = gl_parts::BARREL_START + barrelLen;
    b.cylinderZ({0.0f, gl_parts::BARREL_Y, gl_parts::BARREL_START + 0.5f * barrelLen}, 0.050f, barrelLen, DARK);
    b.cylinderZ({0.0f, gl_parts::BARREL_Y, barrelEnd - 0.007f}, 0.055f, 0.014f, STEEL);                  // muzzle collar
    b.cylinderZ({0.0f, gl_parts::BARREL_Y, barrelEnd + 0.001f}, 0.041f, 0.005f, BLACK, InstanceKind::Normal); // 40mm bore
    model.muzzle = {0.0f, gl_parts::BARREL_Y, barrelEnd + 0.005f};
    model.ejectionPort = {0.048f, gl_parts::DRUM.y, gl_parts::DRUM.z};

    // Ventilated M32A1 quad-rail handguard with angled cooling slots & fine ribs
    const float shroudLen = std::min(barrelLen - 0.060f, 0.182f);
    const float shroudZ = gl_parts::BARREL_START + 0.004f + 0.5f * shroudLen;
    const float shroudStart = gl_parts::BARREL_START + 0.004f;
    const float shroudEnd = shroudStart + shroudLen;
    b.steel({0.0f, gl_parts::BARREL_Y, shroudZ}, {0.056f, 0.058f, shroudLen}, plastic);
    // Top rail with notches
    b.steel({0.0f, gl_parts::BARREL_Y + 0.032f, shroudZ}, {0.022f, 0.007f, shroudLen}, DARK);
    drawRailNotches(b, gl_parts::BARREL_Y + 0.0365f, shroudStart + 0.008f, shroudEnd - 0.008f, 0.020f);
    // Bottom rail with notches (vertical/angled grip mounts here!)
    b.steel({0.0f, gl_parts::BARREL_Y - 0.033f, shroudZ}, {0.022f, 0.007f, shroudLen}, DARK);
    for (float z = shroudStart + 0.010f; z <= shroudEnd - 0.008f; z += 0.014f) {
        b.steel({0.0f, gl_parts::BARREL_Y - 0.037f, z}, {0.020f, 0.0025f, 0.006f}, STEEL, Mat4{}, Shape::Box);
    }
    // Full side Picatinny rails with fine cross ribs + angled cooling slots above
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.031f, gl_parts::BARREL_Y, shroudZ}, {0.008f, 0.020f, shroudLen}, DARK);
        for (float z = shroudStart + 0.008f; z <= shroudEnd - 0.006f; z += 0.012f) {
            b.steel({side * 0.0355f, gl_parts::BARREL_Y, z}, {0.003f, 0.018f, 0.0055f}, STEEL, Mat4{}, Shape::Box);
        }
        for (float z = shroudStart + 0.018f; z <= shroudEnd - 0.016f; z += 0.026f) {
            b.part({side * 0.0288f, gl_parts::BARREL_Y + 0.020f, z}, {0.0025f, 0.013f, 0.007f}, BLACK, rotationX(0.38f),
                   InstanceKind::Normal);
        }
    }
    // Side sling loop on left handguard
    b.steel({-0.037f, gl_parts::BARREL_Y - 0.004f, shroudZ - 0.012f}, {0.006f, 0.014f, 0.026f}, PIN);
    if (airburst) {
        // Micro-Airburst ballistic rangefinder hood + laser programming emitter on front bridge/handguard
        // Mounted ahead of optic rail (z = 0.145..0.228) and below sightline so optics stay 100% clear!
        b.steel({0.0f, gl_parts::BARREL_Y + 0.048f, 0.184f}, {0.046f, 0.024f, 0.072f}, DARK);
        b.polymer({0.0f, gl_parts::BARREL_Y + 0.061f, 0.184f}, {0.048f, 0.008f, 0.076f}, plastic); // top rangefinder hood
        // Dual recessed laser rangefinder lenses on front face + subtle green ballistic status LED at rear
        b.cylinderZ({-0.011f, gl_parts::BARREL_Y + 0.048f, 0.2205f}, 0.012f, 0.004f, GLASS, InstanceKind::Normal);
        b.cylinderZ({0.011f, gl_parts::BARREL_Y + 0.048f, 0.2205f}, 0.012f, 0.004f, GLASS, InstanceKind::Normal);
        b.part({0.014f, gl_parts::BARREL_Y + 0.052f, 0.1475f}, {0.007f, 0.004f, 0.002f}, 0x52FF84, Mat4{},
               InstanceKind::Emissive);
        // Side ballistic programming cable strut docking into front bridge tower
        b.steel({0.024f, gl_parts::BARREL_Y + 0.038f, 0.156f}, {0.010f, 0.022f, 0.034f}, STEEL);
    }

    // --- High M32A1/Vltor stock at spine bar height + angled grip -----------
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            // Straight buffer tube directly from rear bridge block
            b.cylinderZ({0.0f, 0.056f, -0.155f}, 0.034f, 0.110f, DARK);
            // Upper cylindrical stock body (Vltor style)
            b.cylinderZ({0.0f, 0.056f, -0.292f}, 0.044f, 0.172f, plastic, InstanceKind::WeaponPolymer);
            b.polymer({0.0f, 0.052f, -0.292f}, {0.042f, 0.042f, 0.172f}, plastic);
            // Center perforated rib with three diamond cutouts (iconic M32 stock detail!)
            b.polymer({0.0f, 0.016f, -0.285f}, {0.030f, 0.036f, 0.156f}, b.tone(plastic, 0.85f));
            for (int i = 0; i < 3; ++i) {
                const float dz = -0.232f - 0.038f * static_cast<float>(i);
                b.part({0.0f, 0.018f, dz}, {0.034f, 0.012f, 0.012f}, BLACK, rotationX(0.25f * PI), InstanceKind::Normal);
            }
            // Angled lower strut down to angled rubber buttpad
            b.wedge({0.0f, -0.022f, -0.312f}, {0.028f, 0.044f, 0.088f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
            b.polymer({0.0f, 0.012f, -0.366f}, {0.046f, 0.145f, 0.022f}, RUBBER, rotationX(0.18f));
        } else {
            b.setBasis(offsetBox(M4_STOCK, gl_parts::STOCK));
            drawStock(b, stock, plastic);
            b.resetBasis();
        }
    }
    // Steeply angled, ribbed M32 pistol grip (aligns cleanly with angled trigger housing)
    {
        const std::string& grip = t.model(Slot::Grip);
        const Mat4 gTilt = rotationX(0.42f);
        b.polymer({0.0f, -0.072f, -0.128f}, {0.034f, 0.104f, 0.046f}, plastic, gTilt);
        b.polymer({0.0f, -0.072f, -0.128f}, {0.036f, 0.072f, 0.032f}, b.tone(plastic, 0.80f), gTilt);
        for (int i = 0; i < 6; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.040f - 0.012f * f, -0.114f - 0.0052f * f}, {0.037f, 0.004f, 0.038f}, DARK, gTilt,
                      Shape::Box);
        }
        b.polymer({0.0f, -0.122f, -0.150f}, {0.038f, 0.010f, 0.050f}, RUBBER, gTilt);
        if (grip == "grip_tape") {
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.048f - 0.024f * f, -0.118f - 0.010f * f}, {0.040f, 0.012f, 0.050f}, 0x8F7F5E, gTilt);
            }
            b.polymer({-0.020f, -0.014f, -0.116f}, {0.008f, 0.018f, 0.034f}, 0x8F7F5E);
        } else if (grip == "grip_ergonomic") {
            b.polymer({0.0f, -0.072f, -0.130f}, {0.041f, 0.088f, 0.052f}, plastic, gTilt);
        } else if (grip == "grip_control") {
            // Full-coverage rubberized control grip with thicker profile, finger grooves & 1st-person thumb pad
            b.polymer({0.0f, -0.072f, -0.129f}, {0.042f, 0.102f, 0.053f}, RUBBER, gTilt);
            b.polymer({0.0f, -0.072f, -0.130f}, {0.0445f, 0.072f, 0.034f}, 0x282C33, gTilt);
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.048f - 0.022f * f, -0.098f - 0.0095f * f}, {0.035f, 0.0085f, 0.009f}, DARK, gTilt);
            }
            b.polymer({0.0f, -0.123f, -0.151f}, {0.043f, 0.011f, 0.055f}, DARK, gTilt);
            // Dark rubber thumb pad on left trigger housing above grip (visible in first-person!)
            b.polymer({-0.020f, -0.014f, -0.116f}, {0.007f, 0.020f, 0.040f}, RUBBER);
            for (int i = 0; i < 3; ++i) {
                b.polymer({-0.0238f, -0.014f, -0.127f + 0.011f * static_cast<float>(i)}, {0.0016f, 0.014f, 0.0038f},
                          0x323740, Mat4{}, Shape::Box);
            }
        }
    }

    // --- Optic or low open combat sight on short top rail ------------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        b.steel({-0.009f, 0.102f, -0.016f}, {0.004f, 0.012f, 0.010f}, DARK);
        b.steel({0.009f, 0.102f, -0.016f}, {0.004f, 0.012f, 0.010f}, DARK);
        b.steel({0.0f, 0.101f, 0.094f}, {0.0032f, 0.010f, 0.006f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, 0.1065f, 0.094f}, {0.0028f, 0.0024f, 0.004f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = 0.1070f;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, gl_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, gl_parts::AMMO_TAG, 0.85f));
        drawAmmoTag(b, grenadeColor);
        b.resetBasis();
    }

    // --- Underbarrel (vertical/angled grip), side rail, charm ---------------
    b.setBasis(offsetBox(M4_UNDERBARREL, gl_parts::UNDERBARREL));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), 0.0f, plastic));
    if (t.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.006f, 0.255f};
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, gl_parts::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, gl_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- Hands and 40mm grenade during reload ----------------------------------
    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.shell >= 0.0f) {
            const float p = pose.shell;
            const Vec3 bottom{-0.095f, -0.180f, -0.020f}, atChamber{-0.088f, -0.030f, -0.055f};
            const Vec3 seated{-0.078f, -0.020f, -0.005f};
            if (p < 0.22f) hand = lerp(leftHand, bottom, smoothstep(p / 0.22f));
            else if (p < 0.45f) hand = lerp(bottom, atChamber, smoothstep((p - 0.22f) / 0.23f));
            else if (p < 0.68f) hand = lerp(atChamber, seated, smoothstep((p - 0.45f) / 0.23f));
            else hand = lerp(seated, leftHand, smoothstep((p - 0.68f) / 0.32f));
            if (p >= 0.18f && p < 0.68f) {
                const float pushIn = p > 0.45f ? smoothstep((p - 0.45f) / 0.23f) : 0.0f;
                const Vec3 gPos = hand + Vec3{0.012f, 0.026f, 0.025f} + Vec3{0.0f, 0.006f, 0.042f} * pushIn;
                b.cylinderZ(gPos, 0.036f, 0.056f, 0xB8933C, InstanceKind::WeaponBare);
                b.cylinderZ(gPos + Vec3{0.0f, 0.0f, 0.038f}, 0.033f, 0.032f, grenadeColor, InstanceKind::WeaponBare);
            }
        } else if (pose.magDrop > 0.0f) {
            hand = lerp(leftHand, Vec3{-0.085f, -0.045f, -0.025f}, pose.magDrop);
        }
        drawLongGunHands(b, gl_parts::GRIP + Vec3{0.004f, 0.012f, -0.003f}, hand);
    }
}

Vec3 slotAnchorGrenadeLauncher(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.145f, 0.036f};
    case Slot::Barrel: return {0.0f, 0.075f, 0.36f};
    case Slot::Underbarrel: return {0.0f, -0.045f, 0.265f};
    case Slot::Magazine: return {0.0f, -0.012f, 0.045f};
    case Slot::Ammo: return {-0.072f, -0.012f, 0.085f};
    case Slot::Stock: return {0.0f, 0.040f, -0.28f};
    case Slot::Grip: return {0.0f, -0.115f, -0.14f};
    case Slot::SideRail: return {-0.042f, 0.036f, 0.26f};
    case Slot::ConversionKit: return {0.0f, 0.025f, 0.095f};
    case Slot::Cosmetic: return {0.0f, 0.068f, 0.14f};
    case Slot::Charm: return gl_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
