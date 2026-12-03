// Minigun (SpecialWeaponModel "minigun"): 6-barrel rotary minigun of the Juggernaut Suit,
// Juggernaut enemy, and co-op teammates in suit — same model everywhere.
// No WeaponClass: not selectable in workbench, no attachments, no skins.
#include "client/weapons/builder.h"

#include <cmath>

namespace milly {

namespace minigun_parts {
constexpr unsigned int ANODIZED = 0x1C1E22;    // black anodized aluminum (housing, battery, motor)
constexpr unsigned int FLANGE = 0x272A30;      // flanges, rings, endcaps (slightly lighter)
constexpr unsigned int FRAME = 0x202328;       // flat-bar steel frame & carry handle
constexpr unsigned int BARREL = 0x2C3036;      // barrels (blued steel)
constexpr unsigned int CLAMP = 0x191B1F;       // barrel clamps & muzzle plate
constexpr unsigned int BORE = 0x060708;        // barrel bores & center hole
constexpr unsigned int GRIP = 0x151719;        // rubberized pistol grip
constexpr unsigned int CABLE = 0x0F1012;
constexpr unsigned int FIRE_BTN = 0x6E1A16;    // dark red thumb fire button on top of grip
constexpr unsigned int LASER = 0x16181A;       // targeting laser module (enemy only)
constexpr float BARREL_CIRCLE = 0.043f;        // radius of the 6-barrel circle
constexpr float BARREL_D = 0.021f;
constexpr float RING_Z = -0.072f, RING_R = 0.104f;
// Front transverse carry handle (X-Y plane, horizontal top grip bar along X)
constexpr float HANDLE_Z = 0.046f;
constexpr float HANDLE_TOP_Y = 0.203f;
// Pistol grip: center and tilt (top forward)
constexpr Vec3 GRIP_CENTER{0.0f, 0.158f, -0.373f};
constexpr float GRIP_TILT = 0.30f;
// Enemy Juggernaut: model placement in figure weapon frame.
constexpr float ENEMY_SCALE = 1.036f;
constexpr Vec3 ENEMY_OFFSET{0.0f, -0.035f, 0.057f};
} // namespace minigun_parts

namespace {

// Box placed radially on a circle around the Z axis (ring segments, spokes).
void radial(WeaponBuilder& b, float angle, float rCenter, float zCenter, Vec3 size, unsigned int color,
            float tiltY = 0.0f, InstanceKind kind = InstanceKind::WeaponSteel) {
    b.raw(rotationZ(angle) * translation({rCenter, 0.0f, zCenter}) * rotationY(tiltY) * scaling(size), color, kind,
          Shape::Bevel);
}

// Ring around Z axis from segments (alternating 0.4 mm narrower to avoid coplanar overlap).
void ringZ(WeaponBuilder& b, float z, float radius, float band, float thickness, int segments, unsigned int color) {
    const float step = 2.0f * PI / static_cast<float>(segments);
    const float arcLen = radius * step * 1.08f;
    for (int i = 0; i < segments; ++i) {
        const float d = (i & 1) ? thickness - 0.0004f : thickness;
        const float bd = (i & 1) ? band - 0.0004f : band;
        b.raw(rotationZ(static_cast<float>(i) * step) * translation({radius, 0.0f, z}) *
                  scaling({d, arcLen, bd}),
              color, InstanceKind::WeaponSteel, Shape::Bevel);
    }
}

// Spoke from (r0, z0) to (r1, z1) in the angle plane.
void spoke(WeaponBuilder& b, float angle, float r0, float z0, float r1, float z1, float width, float thickness,
           unsigned int color) {
    const float dr = r1 - r0, dz = z1 - z0;
    const float l = std::sqrt(dr * dr + dz * dz);
    radial(b, angle, 0.5f * (r0 + r1), 0.5f * (z0 + z1), {thickness, width, l}, color, std::atan2(dr, dz));
}

// Rotation pointing +Z toward `dir` (for forearms).
Mat4 lookToward(Vec3 dir) {
    const Vec3 d = normalized(dir);
    return rotationY(std::atan2(d.x, d.z)) * rotationX(-std::asin(std::clamp(d.y, -1.0f, 1.0f)));
}

// --- Fixed parts: housing, ring, frame, carry handle, grip, battery, motor, feeder, cable ---
void buildFixedParts(WeaponBuilder& b) {
    using namespace minigun_parts;
    // 1. Main housing (coaxial with barrel cluster) with front flange, rear cap and two clamp bands
    b.cylinderZ({0.0f, 0.0f, -0.215f}, 0.130f, 0.230f, ANODIZED); // z -0.330 .. -0.100
    b.cylinderZ({0.0f, 0.0f, -0.1055f}, 0.142f, 0.017f, FLANGE);  // front flange
    b.cylinderZ({0.0f, 0.0f, -0.3365f}, 0.120f, 0.017f, FLANGE);  // rear cap
    for (float z : {-0.285f, -0.165f}) b.cylinderZ({0.0f, 0.0f, z}, 0.1365f, 0.010f, FLANGE);
    // Clamp latches (upper left on bands)
    for (float z : {-0.285f, -0.165f}) {
        const float w = 2.20f; // ~126 deg: upper left
        const Vec3 pos{std::cos(w) * 0.0705f, std::sin(w) * 0.0705f, z};
        b.bare(pos, {0.012f, 0.010f, 0.030f}, PIN, rotationZ(w - 0.5f * PI));
        b.bare(pos + Vec3{std::cos(w) * 0.006f, std::sin(w) * 0.006f, 0.012f}, {0.008f, 0.006f, 0.016f}, BOLT_METAL,
               rotationZ(w - 0.5f * PI));
    }

    // 2. Large belt ring in front of housing around barrel base, with three spokes to front flange
    ringZ(b, RING_Z, RING_R, 0.024f, 0.008f, 24, FLANGE);
    for (float w : {0.5f * PI, 3.75f, 5.67f}) spoke(b, w, 0.066f, -0.104f, 0.102f, -0.078f, 0.014f, 0.006f, FLANGE);

    // 3. Flat-bar steel frame above housing
    for (float x : {-0.063f, 0.063f}) {
        b.steel({x, 0.125f, -0.1225f}, {0.013f, 0.020f, 0.387f}, FRAME); // longitudinal bar z -0.316 .. +0.071
        b.steel({x, 0.0985f, 0.064f}, {0.013f, 0.055f, 0.014f}, FRAME);  // front drop
        b.steel({x, 0.1035f, -0.309f}, {0.013f, 0.045f, 0.014f}, FRAME); // rear drop
    }
    b.steel({0.0f, 0.078f, 0.064f}, {0.140f, 0.012f, 0.012f}, FRAME);    // front crossbar
    b.steel({0.0f, 0.085f, -0.309f}, {0.140f, 0.014f, 0.014f}, FRAME);   // rear crossbar
    b.steel({0.0f, 0.085f, -0.352f}, {0.026f, 0.016f, 0.106f}, FRAME);   // rear grip rail
    for (float z : {-0.265f, -0.150f}) {                                 // frame -> housing mounts
        b.steel({0.0f, 0.1105f, z}, {0.140f, 0.010f, 0.016f}, FRAME);
        b.steel({0.0f, 0.086f, z}, {0.020f, 0.044f, 0.016f}, FRAME);
    }

    // 4. Carry handle: transverse inverted-U loop in X-Y plane at front of frame (horizontal top grip bar along X)
    b.steel({0.0f, 0.128f, HANDLE_Z}, {0.140f, 0.012f, 0.024f}, FRAME); // base mounting crossbar across frame rails
    for (float x : {-0.060f, 0.060f}) {
        b.steel({x, 0.158f, HANDLE_Z}, {0.0164f, 0.052f, 0.0204f}, FRAME); // left/right uprights on frame rails
    }
    b.arc({-0.060f, 0.183f, HANDLE_Z}, {-0.060f, HANDLE_TOP_Y, HANDLE_Z}, {-0.040f, HANDLE_TOP_Y, HANDLE_Z},
          0.020f, 0.016f, 5, FRAME); // left rounded corner
    b.arc({0.040f, HANDLE_TOP_Y, HANDLE_Z}, {0.060f, HANDLE_TOP_Y, HANDLE_Z}, {0.060f, 0.183f, HANDLE_Z},
          0.020f, 0.016f, 5, FRAME); // right rounded corner
    b.steel({0.0f, HANDLE_TOP_Y, HANDLE_Z}, {0.082f, 0.0164f, 0.0204f}, FRAME); // horizontal top grip bar along X

    // 5. Rear upper pistol grip (rubberized, finger grooves front, thumb fire button on top)
    const Mat4 grip = translation(GRIP_CENTER) * rotationX(GRIP_TILT);
    b.steel({0.0f, 0.096f, -0.389f}, {0.034f, 0.012f, 0.050f}, FRAME); // grip clamp
    b.raw(grip * scaling({0.030f, 0.140f, 0.040f}), GRIP, InstanceKind::WeaponPolymer, Shape::Bevel);
    for (int i = 0; i < 3; ++i) {
        b.raw(grip * translation({0.0f, -0.040f + 0.026f * static_cast<float>(i), 0.0205f}) *
                  scaling({0.0315f, 0.009f, 0.006f}),
              RUBBER, InstanceKind::WeaponPolymer, Shape::Bevel);
    }
    b.raw(grip * translation({0.0f, 0.064f, 0.004f}) * scaling({0.034f, 0.016f, 0.046f}), GRIP,
          InstanceKind::WeaponPolymer, Shape::Bevel); // grip head
    b.raw(grip * translation({0.0f, 0.075f, 0.010f}) * scaling({0.016f, 0.010f, 0.016f}), FIRE_BTN,
          InstanceKind::Normal, Shape::Cylinder);     // fire button
    b.raw(grip * translation({0.0f, 0.030f, 0.0245f}) * scaling({0.010f, 0.026f, 0.010f}), PIN,
          InstanceKind::WeaponBare, Shape::Bevel);    // trigger lever
    b.tube({0.0f, 0.050f, -0.400f}, {0.0f, 0.050f, -0.338f}, 0.012f, CABLE); // rear cable plug rod

    // 6. Battery lower left (cylinder with endcap, ring, and center lug)
    b.cylinderZ({-0.040f, -0.076f, -0.270f}, 0.092f, 0.200f, ANODIZED);
    b.cylinderZ({-0.040f, -0.076f, -0.376f}, 0.086f, 0.014f, FLANGE);
    b.cylinderZ({-0.040f, -0.076f, -0.386f}, 0.030f, 0.008f, PIN, InstanceKind::WeaponBare);
    b.cylinderZ({-0.040f, -0.076f, -0.175f}, 0.098f, 0.014f, FLANGE);
    b.cylinderZ({-0.040f, -0.076f, -0.300f}, 0.096f, 0.010f, FLANGE);

    // 7. Motor lower right (flange & cap in front, smaller drive cylinder behind)
    b.cylinderZ({0.038f, -0.084f, -0.205f}, 0.080f, 0.190f, ANODIZED);
    b.cylinderZ({0.038f, -0.084f, -0.125f}, 0.094f, 0.018f, FLANGE);
    b.cylinderZ({0.038f, -0.084f, -0.106f}, 0.060f, 0.012f, FLANGE);
    b.cylinderZ({0.038f, -0.084f, -0.335f}, 0.060f, 0.080f, ANODIZED);
    b.cylinderZ({0.038f, -0.084f, -0.360f}, 0.066f, 0.010f, FLANGE);
    b.cylinderZ({0.038f, -0.084f, -0.378f}, 0.022f, 0.008f, PIN, InstanceKind::WeaponBare);

    // 8. Left feeder (drum with cover disc, belt chute down to battery) and right ejection
    b.cylinderX({-0.072f, 0.030f, -0.140f}, 0.062f, 0.040f, ANODIZED);
    b.cylinderX({-0.0935f, 0.030f, -0.140f}, 0.050f, 0.006f, FLANGE);
    b.cylinderX({-0.0975f, 0.030f, -0.140f}, 0.014f, 0.004f, PIN, InstanceKind::WeaponBare);
    b.arc({-0.085f, 0.008f, -0.142f}, {-0.106f, -0.050f, -0.165f}, {-0.072f, -0.090f, -0.215f}, 0.034f, 0.012f, 6,
          FLANGE);
    b.cylinderX({0.070f, 0.025f, -0.140f}, 0.048f, 0.030f, FLANGE);

    // 9. Cable from motor back to grip (right side)
    b.arc({0.038f, -0.084f, -0.380f}, {0.040f, 0.010f, -0.425f}, {0.0f, 0.084f, -0.400f}, 0.008f, 0.008f, 6, CABLE,
          InstanceKind::WeaponPolymer);
}

// --- Rotating barrel cluster (in local coords; WeaponBuilder::base rotates around Z) ---
void buildBarrelCluster(WeaponBuilder& b) {
    using namespace minigun_parts;
    b.cylinderZ({0.0f, 0.0f, -0.080f}, 0.118f, 0.062f, FLANGE);  // rotor (z -0.111 .. -0.049, in front flange)
    b.cylinderZ({0.0f, 0.0f, -0.047f}, 0.108f, 0.008f, ANODIZED); // rotor face ring
    for (int k = 0; k < 6; ++k) {
        const float w = static_cast<float>(k) * (PI / 3.0f) + PI / 6.0f;
        const float x = std::cos(w) * BARREL_CIRCLE, y = std::sin(w) * BARREL_CIRCLE;
        b.cylinderZ({x, y, 0.2325f}, BARREL_D, 0.585f, BARREL);                        // barrel z -0.06 .. +0.525
        b.cylinderZ({x, y, 0.537f}, 0.024f, 0.018f, BARREL);                           // muzzle tip
        b.cylinderZ({x, y, 0.5455f}, 0.011f, 0.004f, BORE, InstanceKind::Normal);      // bore
    }
    b.cylinderZ({0.0f, 0.0f, 0.215f}, 0.130f, 0.050f, CLAMP);  // wide rear barrel clamp
    for (float z : {0.405f, 0.465f}) b.cylinderZ({0.0f, 0.0f, z}, 0.128f, 0.012f, CLAMP); // two front clamps
    b.cylinderZ({0.0f, 0.0f, 0.522f}, 0.136f, 0.016f, CLAMP);  // muzzle plate
    b.cylinderZ({0.0f, 0.0f, 0.5285f}, 0.032f, 0.006f, BORE, InstanceKind::Normal); // center hole
}

// --- Hands: right on pistol grip, left overhand across horizontal top carry handle ---
void buildHands(WeaponBuilder& b) {
    using namespace minigun_parts;
    const Mat4 grip = translation(GRIP_CENTER) * rotationX(GRIP_TILT);
    b.raw(grip * translation({0.004f, -0.006f, 0.010f}) * scaling({0.050f, 0.088f, 0.054f}), GLOVE,
          InstanceKind::WeaponPolymer, Shape::Bevel);
    b.raw(grip * translation({0.010f, -0.006f, 0.036f}) * scaling({0.040f, 0.074f, 0.010f}), KNUCKLE,
          InstanceKind::WeaponPolymer, Shape::Bevel);
    b.raw(grip * translation({-0.020f, 0.040f, 0.004f}) * scaling({0.016f, 0.030f, 0.018f}), GLOVE,
          InstanceKind::WeaponPolymer, Shape::Bevel); // thumb on fire button
    const Vec3 rHand = transformPoint(grip, {0.004f, -0.048f, 0.006f});
    const Vec3 rElbow{0.090f, 0.010f, -0.640f};
    drawPlayerForearm(b, lerp(rElbow, rHand, 0.52f), lookToward(rHand - rElbow), 0.30f, 0.062f, false);

    // Left hand grasps the horizontal transverse bar overhand (width along X, fingers curled over front +Z)
    const Vec3 lHand{0.0f, HANDLE_TOP_Y + 0.008f, HANDLE_Z - 0.002f};
    b.polymer(lHand, {0.072f, 0.034f, 0.048f}, GLOVE);
    b.polymer(lHand + Vec3{0.0f, 0.014f, 0.013f}, {0.064f, 0.010f, 0.022f}, KNUCKLE);
    b.polymer(lHand + Vec3{0.001f, -0.015f, 0.021f}, {0.066f, 0.028f, 0.017f}, GLOVE); // fingers over front of bar
    b.polymer(lHand + Vec3{0.001f, -0.023f, 0.005f}, {0.062f, 0.015f, 0.023f}, GLOVE); // fingertips curled under bar
    b.polymer(lHand + Vec3{0.034f, -0.010f, -0.013f}, {0.019f, 0.019f, 0.026f}, GLOVE, rotationY(-0.25f)); // thumb
    const Vec3 lElbow{-0.265f, 0.030f, -0.250f};
    const Vec3 lWrist = lHand + Vec3{-0.014f, -0.006f, -0.026f};
    drawPlayerForearm(b, lerp(lElbow, lWrist, 0.58f), lookToward(lWrist - lElbow), 0.36f, 0.062f, true);
}

void setMinigunPoints(WeaponModel& model) {
    model.muzzle = {0.0f, 0.0f, 0.548f};
    model.sightHeight = 0.20f;
    model.hasSideRail = false;
    model.ejectionPort = {0.086f, 0.025f, -0.140f};
}

} // namespace

void buildMinigun(const WeaponPose& pose, WeaponModel& model, float barrelSpin) {
    model = WeaponModel{};
    WeaponBuilder b{model};
    buildFixedParts(b);
    b.setBasis(rotationZ(barrelSpin));
    buildBarrelCluster(b);
    b.resetBasis();
    if (pose.hands) buildHands(b);
    setMinigunPoints(model);
}

// Placement of minigun model in enemy Juggernaut weapon frame (also used by scene_ks_juggernaut.cpp).
Mat4 enemyMinigunTransform() {
    return translation(minigun_parts::ENEMY_OFFSET) *
           scaling({minigun_parts::ENEMY_SCALE, minigun_parts::ENEMY_SCALE, minigun_parts::ENEMY_SCALE});
}

void buildEnemyMinigunBody(std::vector<WeaponPart>& parts) {
    // Same model as player (fixed parts only; barrel cluster is drawn rotating by drawEnemyMinigun),
    // plus the red targeting laser module under the barrel cluster carried only by the enemy.
    WeaponModel model;
    WeaponBuilder b{model};
    buildFixedParts(b);
    const float s = minigun_parts::ENEMY_SCALE;
    const Vec3 laser{0.0f, (-0.095f - minigun_parts::ENEMY_OFFSET.y) / s, (0.14f - minigun_parts::ENEMY_OFFSET.z) / s};
    const PartBox module = b.steel({0.0f, laser.y - 0.0125f, laser.z - 0.033f}, {0.026f, 0.024f, 0.070f}, minigun_parts::LASER);
    b.strut({0.0f, module.bottom() + 0.004f, module.back() + 0.004f}, {0.0f, -minigun_parts::RING_R + 0.002f, minigun_parts::RING_Z},
            0.014f, 0.008f, minigun_parts::LASER);
    const Mat4 transform = enemyMinigunTransform();
    parts.clear();
    for (WeaponPart q : model.parts) {
        q.transform = transform * q.transform;
        parts.push_back(q);
    }
}

} // namespace milly
