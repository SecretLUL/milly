#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 17. M2 Flamethrower (US M2-2 "Wand" assembly):
//     - Rear hose coupling & bare valve sleeve
//     - Large hex/flange ring & olive-green rear valve housing
//     - Black ribbed safety grip with front grip-safety lever
//     - Long slim steel fuel tube (scalable with barrel_short / barrel_long)
//     - Olive-green front trigger housing with angled pistol grip, open
//       trigger guard, curved trigger, and prominent red safety button
//     - Thick flange collar, cylindrical ignition chamber, and conical
//       ignition nozzle with double ring of dark vent holes at front
//     All 41 skins run cleanly via applyCamo(...) + tone(...), no glowing tank.
// ---------------------------------------------------------------------------

namespace flamethrower_parts {
constexpr float TUBE_Y = 0.020f; // axis of fuel tube & ignition nozzle
constexpr unsigned int OLIVE_M2 = 0x5C6245;        // classic US M2 olive drab
constexpr unsigned int OLIVE_DARK = 0x424732;      // darkened M2 olive (valve transitions)
constexpr unsigned int NOZZLE_STEEL = 0x4D5043;    // heat-treated olive steel on ignition nozzle
constexpr unsigned int NOZZLE_LIGHT = 0x7A7866;    // bright brushed flange/collar steel
constexpr unsigned int BRASS_M2 = 0x9C864E;        // brass coupling rings & union nuts
constexpr unsigned int GRIP_BROWN = 0x5A4633;      // brown checkered grip panel on front grip
constexpr unsigned int RED_SAFETY = 0xC82820;      // prominent red safety button ahead of trigger guard
constexpr unsigned int TUBE_DARK = 0x1B1D21;       // deep dark steel fuel tube
} // namespace flamethrower_parts

void buildFlamethrower(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    // --- Color & skin setup (all 41 skins incl. animated/reactive shader skins) ---
    unsigned int olive = flamethrower_parts::OLIVE_M2;
    unsigned int oliveDark = flamethrower_parts::OLIVE_DARK;
    unsigned int nozzleColor = flamethrower_parts::NOZZLE_STEEL;
    unsigned int nozzleLight = flamethrower_parts::NOZZLE_LIGHT;
    unsigned int gripPanel = flamethrower_parts::GRIP_BROWN;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    if (cosmetic == "camo") {
        olive = t.colorOf(Slot::Cosmetic, flamethrower_parts::OLIVE_M2);
        oliveDark = darken(olive, 0.72f);
        b.applyCamo(olive, oliveDark, t.pattern());
        nozzleColor = b.tone(olive, 0.86f);
        nozzleLight = b.tone(olive, 0.94f);
        gripPanel = b.tone(olive, 0.78f);
    }

    const std::string& barrel = t.model(Slot::Barrel);
    const std::string& muzzle = t.model(Slot::Muzzle);
    const std::string& underbarrel = t.model(Slot::Underbarrel);
    const std::string& magazine = t.model(Slot::Magazine);
    const std::string& grip = t.model(Slot::Grip);
    const std::string& optic = t.model(Slot::Optic);
    const std::string& side = t.model(Slot::SideRail);
    const std::string& trigger = t.model(Slot::Trigger);
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool afterburner = conv == "flamethrower_afterburner";
    const bool gelKit = conv == "flame_gel";

    float tubeDelta = 0.0f;
    if (barrel == "barrel_short") tubeDelta = -0.065f;
    else if (barrel == "barrel_long") tubeDelta = 0.105f;

    const float y0 = flamethrower_parts::TUBE_Y;

    // --- 1. Rear hose coupling & silver valve sleeve (z = -0.221 .. -0.120) ---
    b.cylinderZ({0.0f, y0, -0.218f}, 0.025f, 0.012f, BLACK, InstanceKind::Normal); // rear hose bore
    b.cylinderZ({0.0f, y0, -0.194f}, 0.032f, 0.052f, DARK);                         // coupling body
    b.cylinderZ({0.0f, y0, -0.205f}, 0.038f, 0.012f, STEEL);                        // rear coupling ring
    b.cylinderZ({0.0f, y0, -0.184f}, 0.039f, 0.011f, STEEL);                        // front coupling ring
    // Two prominent lug pairs top & bottom on coupling nut
    b.steel({0.0f, y0, -0.205f}, {0.012f, 0.045f, 0.010f}, DARK);
    b.steel({0.0f, y0, -0.184f}, {0.012f, 0.045f, 0.010f}, DARK);
    b.cylinderZ({0.0f, y0, -0.165f}, 0.034f, 0.010f, flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare); // brass jam nut
    // Bare silver valve sleeve right ahead of coupling
    b.cylinderZ({0.0f, y0, -0.141f}, 0.027f, 0.044f, BOLT_METAL, InstanceKind::WeaponBare);

    // --- 2. Rear valve housing with large flange ring & union nut (z = -0.122 .. -0.005) ---
    b.cylinderZ({0.0f, y0, -0.112f}, 0.048f, 0.016f, olive);
    b.steel({0.0f, y0, -0.112f}, {0.020f, 0.056f, 0.014f}, oliveDark); // top/bottom flange lug
    b.cylinderZ({0.0f, y0, -0.098f}, 0.055f, 0.013f, flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare); // large union nut
    b.cylinderZ({0.0f, y0, -0.088f}, 0.042f, 0.012f, olive);
    // Conical valve body to center tube
    b.frustumZ({0.0f, y0, -0.064f}, 0.038f, 0.030f, 0.040f, olive);
    // Front hex union nut ahead of long steel tube
    b.cylinderZ({0.0f, y0, -0.036f}, 0.040f, 0.014f, flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare);
    b.steel({0.0f, y0, -0.036f}, {0.016f, 0.044f, 0.012f}, STEEL);
    b.cylinderZ({0.0f, y0, -0.022f}, 0.032f, 0.016f, oliveDark);
    b.cylinderZ({0.0f, y0, -0.010f}, 0.028f, 0.010f, DARK);

    // Lower grip mounting block on rear valve (connects valve housing seamlessly to safety grip)
    b.steel({0.0f, -0.005f, -0.095f}, {0.030f, 0.028f, 0.072f}, oliveDark);
    b.steel({0.0f, -0.016f, -0.102f}, {0.034f, 0.014f, 0.052f}, olive);

    // --- 3. Rear black ribbed safety grip with front grip-safety lever (z = -0.143 .. -0.072) ---
    const Mat4 rearTilt = rotationX(0.18f);
    // Black grip body (anchored in upper mount block, bottom at y = -0.146)
    b.polymer({0.0f, -0.081f, -0.114f}, {0.032f, 0.128f, 0.044f}, RUBBER, rearTilt);
    // Vertical serrations left and right (typical M2-2 safety grip)
    for (float sx : {-1.0f, 1.0f}) {
        for (int r = -1; r <= 1; ++r) {
            const float rz = -0.114f + static_cast<float>(r) * 0.0115f;
            b.polymer({sx * 0.0168f, -0.081f, rz}, {0.0030f, 0.108f, 0.0055f}, DARK, rearTilt, Shape::Box);
        }
    }
    // Wide rounded grip floorplate
    b.polymer({0.0f, -0.142f, -0.125f}, {0.036f, 0.010f, 0.048f}, DARK, rearTilt);

    // Front grip-safety lever with upper pivot, scalloped front edge & lower stop hook
    b.steel({0.0f, -0.020f, -0.078f}, {0.016f, 0.018f, 0.024f}, DARK); // pivot block on valve
    b.cylinderX({0.0f, -0.022f, -0.074f}, 0.006f, 0.020f, PIN, InstanceKind::WeaponBare); // pivot pin
    b.steel({0.0f, -0.082f, -0.082f}, {0.011f, 0.118f, 0.010f}, DARK, rearTilt); // main lever
    // Three tactile finger lugs on front of lever
    for (int i = 0; i < 3; ++i) {
        const float f = static_cast<float>(i);
        b.steel({0.0f, -0.048f - 0.026f * f, -0.070f - 0.0048f * f}, {0.010f, 0.010f, 0.007f}, STEEL, rearTilt);
    }
    // Lower cross-bar & small foot hook (connects lever firmly to grip base -> 0 floating parts!)
    b.steel({0.0f, -0.130f, -0.104f}, {0.010f, 0.008f, 0.036f}, DARK, rearTilt);
    b.steel({0.0f, -0.140f, -0.090f}, {0.0124f, 0.014f, 0.010f}, STEEL, rearTilt);

    // --- 4. Long slim steel fuel tube (z = -0.008 .. +0.209 + tubeDelta) ---
    const float tubeStart = -0.008f;
    const float tubeEnd = 0.209f + tubeDelta;
    const float tubeLen = tubeEnd - tubeStart;
    const float tubeCenter = 0.5f * (tubeStart + tubeEnd);
    b.cylinderZ({0.0f, y0, tubeCenter}, 0.024f, tubeLen, flamethrower_parts::TUBE_DARK);

    // On long barrel: additional ventilated shroud & reinforcement rings on long tube
    if (barrel == "barrel_long") {
        b.cylinderZ({0.0f, y0, tubeCenter + 0.025f}, 0.034f, 0.115f, olive);
        b.cylinderZ({0.0f, y0, tubeCenter - 0.032f}, 0.037f, 0.012f, STEEL);
        b.cylinderZ({0.0f, y0, tubeCenter + 0.082f}, 0.037f, 0.012f, STEEL);
    }

    // --- 5. Optional magazine attachment (aux tank / lightweight regulator, NOT emissive, fully skinnable!) ---
    if (magazine == "tank_extended") {
        // Compact high-pressure aux tank on right side of fuel tube, docked with 2 solid pipe clamps
        const float tz = tubeCenter - 0.015f;
        for (float dz : {-0.042f, 0.042f}) {
            b.cylinderZ({0.0f, y0, tz + dz}, 0.031f, 0.012f, DARK);          // clamp on main tube
            b.steel({0.024f, y0, tz + dz}, {0.048f, 0.014f, 0.011f}, STEEL); // connecting bridge
            b.cylinderZ({0.048f, y0, tz + dz}, 0.056f, 0.012f, DARK);        // collar around aux tank
        }
        b.cylinderZ({0.048f, y0, tz}, 0.052f, 0.132f, olive);
        b.frustumZ({0.048f, y0, tz + 0.072f}, 0.052f, 0.028f, 0.016f, oliveDark);
        b.frustumZ({0.048f, y0, tz - 0.072f}, 0.028f, 0.052f, 0.016f, oliveDark);
        b.cylinderZ({0.048f, y0, tz - 0.084f}, 0.018f, 0.014f, flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare); // pressure valve
        b.cylinderY({0.048f, y0 + 0.029f, tz - 0.040f}, 0.015f, 0.010f, STEEL); // gauge housing
        b.cylinderY({0.048f, y0 + 0.0345f, tz - 0.040f}, 0.011f, 0.002f, BOLT_METAL, InstanceKind::WeaponBare);
    } else if (magazine == "tank_light") {
        // Compact lightweight pressure regulator with knurled brass handwheel at rear valve
        b.cylinderZ({0.0f, y0, -0.172f}, 0.044f, 0.024f, olive);
        b.cylinderZ({0.0f, y0, -0.172f}, 0.047f, 0.006f, flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare);
        b.cylinderY({0.0f, y0 + 0.026f, -0.172f}, 0.016f, 0.010f, DARK);
        b.cylinderY({0.0f, y0 + 0.032f, -0.172f}, 0.022f, 0.005f, PIN, InstanceKind::WeaponBare);
    }

    // --- 6. Front olive-green trigger & valve housing (z = +0.207 .. +0.383 + tubeDelta) ---
    const float recStart = 0.207f + tubeDelta;
    // Upper cylindrical valve tube (prominent round spine)
    b.cylinderZ({0.0f, y0, recStart + 0.088f}, 0.038f, 0.178f, olive);
    // Flat rear collar on receiver (transition to slim steel tube)
    b.cylinderZ({0.0f, y0, recStart + 0.005f}, 0.033f, 0.014f, DARK);
    // Solid lower receiver/trigger box (slightly narrower than round upper tube -> clean bevel, no Z-fight)
    b.steel({0.0f, -0.008f, recStart + 0.068f}, {0.036f, 0.044f, 0.132f}, olive);
    // Front stepped valve block up to ignition nozzle (carries red safety below!)
    b.steel({0.0f, 0.001f, recStart + 0.150f}, {0.032f, 0.030f, 0.044f}, oliveDark);
    // Side receiver screws / valve pins
    b.cylinderX({0.0f, 0.002f, recStart + 0.040f}, 0.007f, 0.040f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.012f, recStart + 0.112f}, 0.006f, 0.040f, PIN, InstanceKind::WeaponBare);

    // --- 7. Front pistol grip (olive + brown grip panels, tilt ~21 deg, bottom at y = -0.146) ---
    const float fGripZ = recStart + 0.036f; // +0.243 + tubeDelta
    const Mat4 frontTilt = rotationX(0.36f);
    // Transition neck under receiver
    b.steel({0.0f, -0.034f, fGripZ + 0.014f}, {0.034f, 0.022f, 0.056f}, olive);
    // Main pistol grip body
    const bool controlGrip = grip == "grip_control";
    const float gWidth = controlGrip ? 0.039f : (grip == "grip_ergonomic" ? 0.038f : 0.032f);
    const float gDepth = controlGrip ? 0.052f : (grip == "grip_ergonomic" ? 0.050f : 0.045f);
    b.polymer({0.0f, -0.088f, fGripZ - 0.006f}, {gWidth, 0.122f, gDepth}, controlGrip ? RUBBER : olive, frontTilt);
    // Inset grip panels left and right (proud by 1.8 mm -> no Z-fighting)
    b.polymer({0.0f, -0.088f, fGripZ - 0.006f}, {gWidth + 0.0036f, 0.092f, gDepth - 0.014f},
              controlGrip ? 0x282C33 : gripPanel, frontTilt);
    // Grip floorplate
    b.polymer({0.0f, -0.143f, fGripZ - 0.026f}, {gWidth + 0.003f, 0.010f, gDepth + 0.003f},
              controlGrip ? DARK : oliveDark, frontTilt);

    // Grip attachments (grip tape / quick-ADS tape / ergonomic finger grooves)
    if (grip == "grip_tape") {
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.062f - 0.024f * f, fGripZ + 0.004f - 0.009f * f},
                      {gWidth + 0.007f, 0.012f, gDepth + 0.005f}, 0x8F7F5E, frontTilt);
        }
        // Second wrap on rear safety grip (also visible in 1st-person!)
        b.polymer({0.0f, -0.068f, -0.112f}, {0.038f, 0.016f, 0.049f}, 0x8F7F5E, rearTilt);
    } else if (grip == "grip_quick_ads") {
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.062f - 0.024f * f, fGripZ + 0.004f - 0.009f * f},
                      {gWidth + 0.007f, 0.010f, gDepth + 0.005f}, 0xC83A28, frontTilt);
        }
        b.polymer({0.0f, -0.068f, -0.112f}, {0.038f, 0.014f, 0.049f}, 0xC83A28, rearTilt);
    } else if (grip == "grip_ergonomic") {
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.066f - 0.021f * f, fGripZ + 0.026f - 0.0075f * f},
                      {gWidth - 0.004f, 0.009f, 0.008f}, RUBBER, frontTilt);
        }
    } else if (controlGrip) {
        // Pronounced finger grooves on front grip + rubberized sleeve & thumb pad on rear safety grip (1st-person!)
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.064f - 0.022f * f, fGripZ + 0.026f - 0.0080f * f},
                      {gWidth - 0.003f, 0.009f, 0.009f}, DARK, frontTilt);
        }
        b.polymer({0.0f, -0.081f, -0.114f}, {0.0385f, 0.114f, 0.049f}, 0x282C33, rearTilt);
        b.polymer({-0.0185f, -0.016f, -0.104f}, {0.0052f, 0.020f, 0.042f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0213f, -0.016f, -0.115f + 0.011f * static_cast<float>(i)}, {0.0016f, 0.014f, 0.0038f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // --- 8. Open trigger guard, curved trigger & red safety (z = +0.260 .. +0.368 + tubeDelta) ---
    b.steel({0.0f, -0.066f, recStart + 0.098f}, {0.0125f, 0.0065f, 0.090f}, oliveDark);
    b.steel({0.0f, -0.044f, recStart + 0.141f}, {0.0115f, 0.046f, 0.0065f}, oliveDark, rotationX(0.10f));
    const unsigned int triggerCol = trigger == "match_trigger" ? 0xD8A238 : PIN;
    b.steel({0.0f, -0.041f, recStart + 0.108f}, {0.0055f, 0.028f, 0.0075f}, triggerCol, rotationX(-0.26f));
    if (trigger == "match_trigger") {
        b.steel({-0.0205f, -0.012f, recStart + 0.118f}, {0.005f, 0.008f, 0.044f}, 0xD8A238);
        b.cylinderX({-0.0215f, -0.012f, recStart + 0.136f}, 0.009f, 0.005f, PIN, InstanceKind::WeaponBare);
    }
    // Prominent RED safety button right ahead of trigger guard under receiver
    b.polymer({0.0f, -0.019f, recStart + 0.156f}, {0.015f, 0.010f, 0.020f}, flamethrower_parts::RED_SAFETY);

    // --- 9. Signature M2 ignition nozzle: flange collar + ignition chamber + conical funnel with vent holes ---
    const float nozzleStart = recStart + 0.174f; // +0.381 + tubeDelta
    b.frustumZ({0.0f, y0, nozzleStart + 0.010f}, 0.038f, 0.078f, 0.022f, nozzleLight);
    b.cylinderZ({0.0f, y0, nozzleStart + 0.025f}, 0.084f, 0.018f, nozzleLight); // thick front flange collar
    b.cylinderZ({0.0f, y0, nozzleStart + 0.036f}, 0.077f, 0.008f, oliveDark);
    b.cylinderZ({0.0f, y0, nozzleStart + 0.068f}, 0.074f, 0.064f, olive);       // cylindrical ignition chamber
    b.cylinderZ({0.0f, y0, nozzleStart + 0.102f}, 0.078f, 0.011f, DARK);       // ribbed transition collar
    b.cylinderZ({0.0f, y0, nozzleStart + 0.111f}, 0.0755f, 0.007f, nozzleColor);

    // Front conical ignition funnel (frustum dia 7.4 -> 5.2 cm, length 8.6 cm)
    const float funnelStart = nozzleStart + 0.112f;
    const float funnelLen = 0.086f;
    const float nozzleEnd = funnelStart + funnelLen; // +0.579 + tubeDelta
    b.frustumZ({0.0f, y0, funnelStart + 0.5f * funnelLen}, 0.0735f, 0.052f, funnelLen, nozzleColor);

    // Double ring of dark vent/ignition holes around funnel
    for (int row = 0; row < 2; ++row) {
        const float zHole = funnelStart + (row == 0 ? 0.012f : 0.026f);
        const float tRatio = (zHole - funnelStart) / funnelLen;
        const float rCone = 0.5f * (0.0735f + (0.052f - 0.0735f) * tRatio);
        const float holeD = row == 0 ? 0.0082f : 0.0066f;
        const float angleOffset = row == 0 ? 0.0f : (PI / 8.0f);
        for (int k = 0; k < 8; ++k) {
            const float w = angleOffset + static_cast<float>(k) * (0.25f * PI);
            const Vec3 dir{std::cos(w), std::sin(w), 0.0f};
            const Vec3 pos{dir.x * (rCone - 0.001f), y0 + dir.y * (rCone - 0.001f), zHole};
            const Mat4 rot = rotationZ(w - 0.5f * PI);
            b.part(pos, {holeD, 0.007f, holeD}, BLACK, rot, InstanceKind::Normal, Shape::Cylinder);
        }
    }

    // Muzzle lip & deep dark nozzle bore with small brass igniter tip inside
    b.cylinderZ({0.0f, y0, nozzleEnd - 0.003f}, 0.0545f, 0.008f, DARK);
    b.cylinderZ({0.0f, y0, nozzleEnd + 0.001f}, 0.042f, 0.006f, BLACK, InstanceKind::Normal);
    b.cylinderZ({0.0f, y0, nozzleEnd - 0.002f}, 0.014f, 0.014f, flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare);

    float muzzleFront = nozzleEnd + 0.005f;

    // --- 10. Muzzle attachments (high-pressure nozzle / wide fan nozzle) ---
    if (muzzle == "nozzle_pressure") {
        b.cylinderZ({0.0f, y0, nozzleEnd + 0.008f}, 0.056f, 0.018f, STEEL);
        b.frustumZ({0.0f, y0, nozzleEnd + 0.056f}, 0.048f, 0.030f, 0.084f, nozzleColor);
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.cylinderZ({0.0f, y0, nozzleEnd + 0.032f + 0.020f * f}, 0.049f - 0.0045f * f, 0.005f, DARK);
        }
        b.cylinderZ({0.0f, y0, nozzleEnd + 0.099f}, 0.034f, 0.008f, flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare);
        b.cylinderZ({0.0f, y0, nozzleEnd + 0.104f}, 0.022f, 0.004f, BLACK, InstanceKind::Normal);
        muzzleFront = nozzleEnd + 0.108f;
    } else if (muzzle == "nozzle_wide") {
        b.cylinderZ({0.0f, y0, nozzleEnd + 0.009f}, 0.056f, 0.020f, STEEL);
        b.steel({0.0f, y0, nozzleEnd + 0.038f}, {0.096f, 0.044f, 0.044f}, nozzleColor);
        b.steel({0.0f, y0, nozzleEnd + 0.062f}, {0.106f, 0.048f, 0.014f}, DARK);
        b.part({0.0f, y0, nozzleEnd + 0.068f}, {0.088f, 0.024f, 0.006f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.steel({-0.022f, y0, nozzleEnd + 0.062f}, {0.004f, 0.030f, 0.016f}, STEEL);
        b.steel({0.022f, y0, nozzleEnd + 0.062f}, {0.004f, 0.030f, 0.016f}, STEEL);
        muzzleFront = nozzleEnd + 0.074f;
    }

    // --- 11. Conversion kits: afterburner ignition kit OR napalm gel-stream lance + twin booster canisters ---
    if (afterburner) {
        b.steel({0.0f, y0 + 0.016f, recStart + 0.145f}, {0.082f, 0.016f, 0.028f}, DARK);
        for (float sx : {-1.0f, 1.0f}) {
            b.cylinderZ({sx * 0.036f, y0 + 0.012f, nozzleStart + 0.020f}, 0.008f, 0.115f, flamethrower_parts::BRASS_M2,
                        InstanceKind::WeaponBare);
            b.steel({sx * 0.036f, y0, nozzleStart + 0.072f}, {0.024f, 0.016f, 0.048f}, DARK);
            b.cylinderZ({sx * 0.045f, y0, nozzleStart + 0.104f}, 0.018f, 0.098f, STEEL);
            b.cylinderZ({sx * 0.045f, y0, nozzleStart + 0.154f}, 0.014f, 0.010f, DARK);
            b.cylinderZ({sx * 0.045f, y0, nozzleStart + 0.160f}, 0.008f, 0.004f, 0xFF8822, InstanceKind::Emissive);
        }
    } else if (gelKit) {
        // Twin pressurized napalm gel booster canisters clamped symmetrically to left/right of ignition chamber
        const float canZ = nozzleStart + 0.068f;
        for (float dz : {-0.032f, 0.032f}) {
            b.cylinderZ({0.0f, y0, canZ + dz}, 0.078f, 0.010f, DARK);              // collar around ignition chamber
            b.steel({0.0f, y0 - 0.004f, canZ + dz}, {0.114f, 0.014f, 0.010f}, STEEL); // twin saddle bridge
        }
        for (float sx : {-1.0f, 1.0f}) {
            const float cx = sx * 0.056f;
            b.cylinderZ({cx, y0 - 0.004f, canZ}, 0.033f, 0.106f, olive); // skinnable booster canister
            b.frustumZ({cx, y0 - 0.004f, canZ + 0.060f}, 0.033f, 0.018f, 0.016f, oliveDark);
            b.frustumZ({cx, y0 - 0.004f, canZ - 0.060f}, 0.018f, 0.033f, 0.016f, oliveDark);
            b.cylinderZ({cx, y0 - 0.004f, canZ}, 0.035f, 0.010f, 0xE8581C); // gel pressure hazard band
            // Brass high-pressure injector feed line running forward into nozzle collar (terminates inside clamp)
            b.cylinderZ({cx * 0.82f, y0 - 0.004f, canZ + 0.086f}, 0.008f, 0.042f, flamethrower_parts::BRASS_M2,
                        InstanceKind::WeaponBare);
            b.steel({cx * 0.56f, y0 - 0.004f, canZ + 0.106f}, {0.034f, 0.010f, 0.010f}, DARK);
        }
        // Pressurized extended gel-stream lance nozzle (extends nozzle when muzzle slot empty; reinforced sleeve otherwise)
        if (muzzle.empty()) {
            const float lanceStart = nozzleEnd - 0.002f;
            const float lanceLen = 0.135f;
            b.cylinderZ({0.0f, y0, lanceStart + 0.010f}, 0.056f, 0.022f, STEEL); // heavy pressure union
            b.cylinderZ({0.0f, y0, lanceStart + 0.5f * lanceLen + 0.010f}, 0.030f, lanceLen, nozzleColor);
            for (int i = 0; i < 4; ++i) {
                b.cylinderZ({0.0f, y0, lanceStart + 0.036f + 0.024f * static_cast<float>(i)}, 0.038f, 0.006f, DARK);
            }
            // Concentrated gel-stream emitter crown & pilot igniter loop
            b.frustumZ({0.0f, y0, lanceStart + lanceLen + 0.018f}, 0.032f, 0.024f, 0.022f,
                       flamethrower_parts::BRASS_M2, InstanceKind::WeaponBare);
            b.cylinderZ({0.0f, y0, lanceStart + lanceLen + 0.030f}, 0.016f, 0.004f, BLACK, InstanceKind::Normal);
            b.steel({0.0f, y0 - 0.018f, lanceStart + lanceLen + 0.012f}, {0.008f, 0.014f, 0.022f}, DARK);
            b.part({0.0f, y0 - 0.022f, lanceStart + lanceLen + 0.024f}, {0.006f, 0.006f, 0.006f}, 0xFF7722, Mat4{},
                   InstanceKind::Emissive);
            muzzleFront = lanceStart + lanceLen + 0.034f;
        }
    }

    // --- 12. Fuel-mix marker (Slot::Ammo: color band + sight glass) ---
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoC = t.colorOf(Slot::Ammo, 0xE8581C);
        b.cylinderZ({0.0f, y0, nozzleStart + 0.068f}, 0.0765f, 0.014f, ammoC, InstanceKind::WeaponPolymer);
        b.cylinderZ({0.0f, y0, nozzleStart + 0.068f}, 0.0775f, 0.003f, BLACK, InstanceKind::Normal);
        b.steel({-0.0195f, 0.002f, recStart + 0.047f}, {0.0055f, 0.015f, 0.026f}, DARK);
        b.polymer({-0.0215f, 0.002f, recStart + 0.047f}, {0.0032f, 0.010f, 0.018f}, ammoC);
    }

    // --- 13. Sights / optic (low open flame sight or clamp bridge above receiver) ---
    const Vec3 opticAnchor{0.0f, 0.066f, recStart + 0.082f};
    if (optic.empty()) {
        b.steel({0.0f, 0.048f, recStart + 0.032f}, {0.018f, 0.026f, 0.016f}, DARK);
        b.steel({-0.0075f, 0.066f, recStart + 0.032f}, {0.0040f, 0.014f, 0.010f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0075f, 0.066f, recStart + 0.032f}, {0.0040f, 0.014f, 0.010f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0f, 0.064f, nozzleStart + 0.025f}, {0.012f, 0.008f, 0.012f}, DARK);
        b.steel({0.0f, 0.068f, nozzleStart + 0.025f}, {0.0032f, 0.009f, 0.006f}, STEEL, Mat4{}, Shape::Box);
        b.part({0.0f, 0.0705f, nozzleStart + 0.0215f}, {0.0028f, 0.0028f, 0.0022f}, 0xFF9830, Mat4{},
               InstanceKind::Emissive);
        model.sightHeight = 0.0705f;
    } else {
        b.steel({0.0f, 0.047f, recStart + 0.042f}, {0.024f, 0.028f, 0.022f}, DARK);
        b.steel({0.0f, 0.047f, recStart + 0.122f}, {0.024f, 0.028f, 0.022f}, DARK);
        b.steel({0.0f, 0.061f, opticAnchor.z}, {0.024f, 0.010f, 0.132f}, DARK);
        drawRailNotches(b, 0.0668f, opticAnchor.z - 0.056f, opticAnchor.z + 0.056f, 0.020f);
        b.setBasis(offsetBox(M4_OPTIC, opticAnchor));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 14. Underbarrel grip (via pipe clamp centered on long steel tube) ---
    Vec3 leftHand{-0.004f, -0.082f, fGripZ - 0.004f}; // default: grips front pistol grip!
    if (!underbarrel.empty()) {
        const float uZ = tubeCenter;
        b.cylinderZ({0.0f, y0, uZ - 0.026f}, 0.032f, 0.012f, DARK);
        b.cylinderZ({0.0f, y0, uZ + 0.026f}, 0.032f, 0.012f, DARK);
        b.steel({0.0f, 0.004f, uZ}, {0.020f, 0.014f, 0.088f}, DARK);
        b.setBasis(offsetBox(M4_UNDERBARREL, {0.0f, 0.000f, uZ}));
        leftHand = b.point(drawUnderbarrel(b, model, underbarrel, 0.0f, olive));
        b.resetBasis();
    }

    // --- 15. Side rail (laser / tactical laser / flashlight on left receiver) ---
    model.hasSideRail = !side.empty();
    const Vec3 sideAnchor{-0.036f, 0.006f, recStart + 0.098f};
    if (!side.empty()) {
        b.steel({-0.021f, 0.006f, recStart + 0.098f}, {0.010f, 0.012f, 0.064f}, DARK);
        b.setBasis(offsetBox(M4_SIDE, sideAnchor));
        model.sideRail = b.point(drawSideRail(b, side));
        b.resetBasis();
    } else {
        model.sideRail = sideAnchor;
    }

    // --- 16. Charm (left rear of front receiver, outside hull on standoff eyelet) ---
    const Vec3 charmWall{-0.0185f, -0.006f, recStart + 0.014f};
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, charmWall, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 17. Hands & forearms (1st-person: right = safety grip, left = front grip / reload) ---
    if (pose.hands) {
        const Vec3 rightHand{0.004f, -0.080f, -0.106f};
        Vec3 lHand = leftHand;
        if (pose.magDrop > 0.001f) {
            lHand = lerp(leftHand, Vec3{-0.022f, 0.008f, -0.085f}, smoothstep(pose.magDrop * 1.4f));
        }
        drawLongGunHands(b, rightHand, lHand);
    }

    model.muzzle = {0.0f, y0, muzzleFront};
    model.ejectionPort = {0.0f, y0, -0.222f};
}

Vec3 slotAnchorFlamethrower(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.112f, 0.289f};
    case Slot::Muzzle: return {0.0f, flamethrower_parts::TUBE_Y, 0.579f};
    case Slot::Barrel: return {0.0f, flamethrower_parts::TUBE_Y, 0.100f};
    case Slot::Underbarrel: return {0.0f, -0.048f, 0.100f};
    case Slot::Magazine: return {0.048f, flamethrower_parts::TUBE_Y, 0.085f};
    case Slot::Ammo: return {0.0f, flamethrower_parts::TUBE_Y, 0.449f};
    case Slot::Grip: return {0.0f, -0.118f, 0.235f};
    case Slot::SideRail: return {-0.040f, 0.006f, 0.305f};
    case Slot::Trigger: return {0.0f, -0.056f, 0.315f};
    case Slot::ConversionKit: return {0.045f, flamethrower_parts::TUBE_Y, 0.485f};
    case Slot::Cosmetic: return {0.0f, flamethrower_parts::TUBE_Y, 0.320f};
    case Slot::Charm: return {-0.034f, -0.018f, 0.223f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
