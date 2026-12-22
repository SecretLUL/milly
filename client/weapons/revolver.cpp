#include "client/weapons/builder.h"
#include "client/weapons/loft.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 11. Colt Python 6" (.357 Magnum revolver): calibrated from a true 90-deg side profile
//     (1 px = 0.123 mm, 292 mm overall, bore axis y = +21.7 mm). Satin stainless frame with
//     open cylinder window, fluted 6-shot cylinder on a swing-out crane, full underlug with
//     recessed ejector rod, ventilated rib with see-through slots, ramp front sight with red
//     insert, oval trigger guard and lofted walnut target grip with gold medallion.
// ---------------------------------------------------------------------------

namespace revolver {
const float BARREL_Y = 0.0217f, BARREL_START = 0.0956f, SCALE = 0.72f;
const float DRUM_DIA = 0.0410f, CHAMBER_R = 0.0138f;
const float EJECT_STROKE = 0.0230f, CLIP_DIA = 0.0350f;
const Vec3 DRUM{0.0f, 0.0079f, 0.0535f};
const Vec3 HINGE{-0.0120f, -0.0165f, 0.0535f}; // crane pivot below the cylinder, left of center
const Vec3 OPTIC{0.0f, 0.0420f, 0.095f};
const Vec3 SIDE{0.0f, -0.0015f, 0.145f};
const Vec3 AMMO_TAG{-0.0104f, -0.0205f, 0.046f};
const Vec3 CHARM{-0.0172f, -0.096f, -0.044f};
constexpr unsigned int STAINLESS = 0x5D6062;    // satin stainless frame & barrel
constexpr unsigned int STAINLESS_HI = 0x6E7174; // polished cylinder
constexpr unsigned int WALNUT = 0x5A3320;       // oiled walnut target grip
constexpr unsigned int WALNUT_DARK = 0x3E2417;  // checkered panels
constexpr unsigned int MEDALLION = 0xC79A3C;

// Walnut target grip (pos = y, hi/lo = front/back edge z), horn behind the trigger guard included.
constexpr LoftRing GRIP[] = {
    {2.0f, -14.0f, -23.0f, 25.0f, 3.0f, 3.0f},      {-1.0f, -7.0f, -25.0f, 28.0f, 3.0f, 4.0f},
    {-4.0f, -2.0f, -26.5f, 30.0f, 3.0f, 5.0f},      {-8.0f, 2.0f, -28.4f, 31.2f, 3.0f, 6.0f},
    {-12.0f, 5.2f, -30.8f, 32.0f, 3.0f, 8.0f},      {-16.0f, 8.0f, -33.6f, 32.0f, 3.0f, 10.0f},
    {-20.0f, 10.2f, -37.0f, 32.0f, 3.0f, 12.0f},    {-24.0f, 12.3f, -40.4f, 32.0f, 3.0f, 13.0f},
    {-28.0f, 14.0f, -43.2f, 32.0f, 3.0f, 14.0f},    {-34.0f, 16.0f, -47.0f, 32.0f, 4.0f, 14.0f},
    {-40.0f, 17.2f, -50.6f, 32.0f, 5.0f, 14.0f},    {-42.6f, 10.0f, -51.9f, 32.0f, 7.0f, 14.0f},
    {-44.4f, -1.0f, -52.7f, 32.0f, 9.0f, 14.0f},    {-48.0f, -6.9f, -54.5f, 32.0f, 11.0f, 14.0f},
    {-52.0f, -9.8f, -56.4f, 32.0f, 11.0f, 14.0f},   {-57.0f, -11.8f, -58.4f, 32.0f, 11.0f, 14.0f},
    {-64.0f, -13.0f, -60.8f, 32.0f, 11.0f, 14.0f},  {-74.0f, -13.2f, -63.8f, 32.0f, 11.0f, 14.0f},
    {-84.0f, -12.6f, -66.3f, 32.0f, 11.0f, 14.0f},  {-94.0f, -11.5f, -68.7f, 32.0f, 11.0f, 14.0f},
    {-101.0f, -11.3f, -70.0f, 32.0f, 11.0f, 14.0f}, {-103.2f, -13.0f, -69.4f, 31.0f, 10.0f, 13.0f},
};
} // namespace revolver

namespace {

// One .357 round pointing forward; `rim` is the center of its rim.
void drawRound(WeaponBuilder& b, Vec3 rim, unsigned int brass) {
    b.cylinderZ(rim, 0.0112f, 0.0018f, brass, InstanceKind::WeaponBare);
    b.cylinderZ(rim + Vec3{0.0f, 0.0f, 0.0140f}, 0.0096f, 0.0270f, brass, InstanceKind::WeaponBare);
    b.frustumZ(rim + Vec3{0.0f, 0.0f, 0.0315f}, 0.0090f, 0.0052f, 0.0090f, 0x9A5B36, InstanceKind::WeaponBare);
}

// Where the left hand is at one station of the reload: glove center, its tilt and the direction to the elbow.
struct HandStation {
    Vec3 pos;
    float pitch, roll;
    Vec3 wrist, elbow; // both relative to the glove; the elbow only as a direction
};

HandStation blend(const HandStation& a, const HandStation& b, float t) {
    return {lerp(a.pos, b.pos, t), lerp(a.pitch, b.pitch, t), lerp(a.roll, b.roll, t), lerp(a.wrist, b.wrist, t),
            lerp(a.elbow, b.elbow, t)};
}

// Left hand along the reload stations of WeaponPose::handAux, with the round or moon clip between its fingers.
void drawLoadingHand(WeaponBuilder& b, const WeaponPose& pose, bool speedloader, float rimZ, unsigned int brass) {
    using namespace revolver;
    const Mat4 open = translation(HINGE) * rotationZ(0.5f * PI) * translation(HINGE * -1.0f);
    const Mat4 now = translation(HINGE) * rotationZ(0.5f * PI * pose.breakOpen) * translation(HINGE * -1.0f);
    const Vec3 drumNow = transformPoint(now, DRUM);
    const Vec3 rod = transformPoint(now, {0.0f, DRUM.y, 0.1302f - EJECT_STROKE * pose.ejector});
    // Loading spot: the open chamber at 9 o'clock, or the cylinder axis for the clip with all six rounds.
    const Vec3 seated = transformPoint(open, {0.0f, DRUM.y + (speedloader ? 0.0f : CHAMBER_R), rimZ});
    const Vec3 align = seated + Vec3{-0.011f, -0.012f, -0.046f};
    const Vec3 pouch{-0.112f, -0.195f, -0.030f};

    const float at = std::clamp(pose.handAux, REVOLVER_HAND_GRIP, REVOLVER_HAND_BACK);
    const float push = std::clamp(at - REVOLVER_HAND_ALIGN, 0.0f, 1.0f); // fingertips slide back to the rim
    const float loadRoll = -1.02f, loadPitch = 0.10f;
    const Mat4 loadRot = rotationZ(loadRoll) * rotationX(loadPitch);
    const auto inFingers = [&](float slide) { return Vec3{0.001f, 0.050f, lerp(0.016f, 0.036f, slide)}; };
    const auto handFor = [&](Vec3 item, float slide) { return item - transformDirection(loadRot, inFingers(slide)); };

    const Vec3 gripWrist{-0.0106f, -0.0104f, -0.0446f}, loadWrist{-0.026f, -0.017f, -0.010f};
    const Vec3 gripElbow{-0.309f, -0.435f, -0.846f}, loadElbow{-0.72f, -0.62f, -0.30f};
    const HandStation grip{{-0.026f, -0.058f, -0.012f}, 0.32f, 0.0f, gripWrist, gripElbow};
    const HandStation pouchStation{handFor(pouch, 0.0f), loadPitch, loadRoll, loadWrist, loadElbow};
    HandStation ejector{rod + Vec3{-0.006f, -0.026f, 0.022f}, 0.10f, -0.20f, {-0.008f, -0.024f, -0.012f}, {-0.36f, -0.80f, -0.48f}};
    if (pose.handAuxAlt > 0.5f) ejector = blend(grip, pouchStation, 0.5f); // straight to the pouch
    const HandStation stations[] = {
        grip,
        ejector,
        pouchStation,
        {handFor(align, 0.0f), loadPitch, loadRoll, loadWrist, loadElbow},
        {handFor(seated, 1.0f), loadPitch, loadRoll, loadWrist, loadElbow},
        {drumNow + Vec3{-0.0360f, -0.0160f, -0.0040f}, 0.16f, -0.45f, {-0.014f, -0.022f, -0.020f}, {-0.52f, -0.70f, -0.48f}},
        grip,
    };
    const int from = std::min(static_cast<int>(at), 5);
    const HandStation hand = blend(stations[from], stations[from + 1], at - static_cast<float>(from));

    const Mat4 rot = rotationZ(hand.roll) * rotationX(hand.pitch);
    b.polymer(hand.pos, {0.030f, 0.064f, 0.054f}, GLOVE, rot);
    b.polymer(hand.pos + transformDirection(rot, {-0.0140f, 0.0020f, 0.0080f}), {0.006f, 0.044f, 0.022f}, KNUCKLE, rot);
    const Vec3 toHand = normalized(hand.elbow * -1.0f);
    drawPlayerForearm(b, hand.pos + hand.wrist - toHand * 0.16f,
                      rotationY(std::atan2(toHand.x, toHand.z)) * rotationX(-std::asin(toHand.y)), 0.32f, 0.058f, true);

    // Thumb and index finger come out of the fist to hold the round.
    const float pinch = std::clamp(at - 1.4f, 0.0f, 0.6f) / 0.6f * std::clamp((4.9f - at) / 0.6f, 0.0f, 1.0f);
    if (pinch > 0.01f) {
        const Vec3 item = inFingers(push);
        const float reach = 0.022f * (pinch - 1.0f);
        b.polymer(hand.pos + transformDirection(rot, {item.x - 0.0088f, item.y - 0.0080f + reach, item.z - 0.0040f}),
                  {0.0100f, 0.0300f, 0.0120f}, GLOVE, rot);
        b.polymer(hand.pos + transformDirection(rot, {item.x + 0.0082f, item.y - 0.0110f + reach, item.z - 0.0050f}),
                  {0.0090f, 0.0240f, 0.0130f}, GLOVE, rot);
    }
    if (pose.shell >= 0.0f && pose.shell < 0.5f) {
        const auto loose = b.floating();
        const Vec3 rim = hand.pos + transformDirection(rot, inFingers(push));
        if (speedloader) {
            b.cylinderZ(rim + Vec3{0.0f, 0.0f, 0.0013f}, CLIP_DIA, 0.0018f, BRONZE, InstanceKind::WeaponBare);
            for (int i = 0; i < 6; ++i) {
                const float w = static_cast<float>(i) * (PI / 3.0f);
                drawRound(b, rim + Vec3{CHAMBER_R * std::cos(w), CHAMBER_R * std::sin(w), 0.0f}, brass);
            }
        } else {
            drawRound(b, rim, brass);
        }
    }
}

} // namespace

void buildRevolver(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    using namespace revolver;
    WeaponBuilder b{model};
    unsigned int steelC = STAINLESS, steelHi = STAINLESS_HI, wood = WALNUT, woodDark = WALNUT_DARK;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    if (camoed) {
        steelC = t.colorOf(Slot::Cosmetic, STEEL);
        wood = darken(steelC, 0.72f);
        b.applyCamo(steelC, wood, t.pattern());
        steelHi = b.tone(steelC, 1.10f);
        woodDark = b.tone(wood, 0.82f);
    }
    const unsigned int steelLow = camoed ? b.tone(steelC, 0.86f) : 0x505356;
    const InstanceKind metal = camoed ? InstanceKind::WeaponSteel : InstanceKind::WeaponBare;
    const bool hunting = t.model(Slot::ConversionKit) == "carbine_kit";
    const bool speedloader = t.model(Slot::ConversionKit) == "speedloader";

    // --- 1) Frame around the open cylinder window ----------------------------
    {
        // Rear frame: hump over the grip, hammer channel, recoil shield root
        const LoftRing rear[] = {{-27.6f, 0.6f, -9.0f, 17.0f, 3.0f, 0.0f},  {-25.0f, 3.6f, -10.0f, 18.0f, 3.0f, 0.0f},
                                 {-19.0f, 5.7f, -12.0f, 19.0f, 3.0f, 0.0f}, {-10.5f, 6.4f, -14.0f, 19.6f, 3.0f, 0.0f},
                                 {-5.0f, 10.6f, -16.0f, 19.6f, 3.0f, 0.0f}, {1.0f, 14.0f, -18.0f, 19.6f, 3.0f, 0.0f},
                                 {8.0f, 17.4f, -26.0f, 19.6f, 3.0f, 0.0f},  {11.5f, 27.0f, -31.0f, 19.6f, 3.0f, 0.0f},
                                 {17.0f, 31.6f, -36.0f, 19.6f, 3.0f, 0.0f}, {19.0f, 36.6f, -36.6f, 19.6f, 3.0f, 0.0f},
                                 {23.5f, 37.0f, -30.0f, 19.6f, 3.0f, 0.0f}, {31.4f, 37.2f, -29.9f, 19.6f, 3.0f, 0.0f}};
        loftZ(b, rear, steelC, metal);
        // Top strap and beam below the cylinder
        const LoftRing strap[] = {{30.0f, 37.2f, 29.2f, 18.6f, 3.0f, 0.0f}, {78.0f, 37.2f, 29.2f, 18.6f, 3.0f, 0.0f}};
        loftZ(b, strap, steelC, metal);
        const LoftRing beam[] = {{30.0f, -12.6f, -29.6f, 18.8f, 0.0f, 4.0f}, {37.0f, -12.6f, -27.8f, 18.8f, 0.0f, 4.0f},
                                 {45.0f, -12.6f, -26.8f, 18.8f, 0.0f, 4.0f}, {53.0f, -12.6f, -26.7f, 18.8f, 0.0f, 4.0f},
                                 {59.0f, -12.6f, -29.6f, 18.8f, 0.0f, 4.0f}, {64.0f, -12.6f, -33.0f, 18.8f, 0.0f, 4.0f},
                                 {69.0f, -12.6f, -31.6f, 18.8f, 0.0f, 4.0f}, {74.0f, -12.6f, -28.6f, 18.8f, 0.0f, 4.0f},
                                 {79.0f, -12.6f, -28.1f, 18.8f, 0.0f, 4.0f}};
        loftZ(b, beam, steelC, metal);
        // Front frame: barrel shank on top, crane housing with slanted nose below
        const LoftRing shank[] = {{76.6f, 37.2f, 10.0f, 21.0f, 5.0f, 0.0f}, {95.8f, 37.2f, 10.0f, 21.0f, 5.0f, 0.0f}};
        loftZ(b, shank, steelC, metal);
        const LoftRing yoke[] = {{13.0f, 95.8f, 76.6f, 23.6f, 3.0f, 0.0f},   {1.0f, 95.8f, 76.6f, 23.6f, 3.0f, 0.0f},
                                 {-6.0f, 94.2f, 76.6f, 23.6f, 3.0f, 0.0f},   {-12.6f, 93.0f, 76.6f, 23.6f, 3.0f, 0.0f},
                                 {-20.0f, 91.8f, 76.6f, 22.4f, 3.0f, 0.0f},  {-28.1f, 90.2f, 76.6f, 21.4f, 3.0f, 0.0f}};
        loftY(b, yoke, steelC, metal);
        // Rounded barrel root and crane tube bulging out of the flat front frame
        b.cylinderZ({0.0f, BARREL_Y, 0.0861f}, 0.0236f, 0.0186f, steelC, metal);
        b.cylinderZ({0.0f, 0.0030f, 0.0856f}, 0.0258f, 0.0172f, steelC, metal);
        for (const float y : {13.4f, -12.9f}) { // crane parting lines
            b.part({0.0f, y * LOFT_MM, 0.0842f}, {0.0241f, 0.0006f, 0.0150f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
        b.part({0.0f, -0.0168f, 0.0535f}, {0.0193f, 0.0006f, 0.0420f}, 0x2C2F33, Mat4{}, InstanceKind::Normal);
        // Round recoil shield behind the cylinder
        const float domeDia[] = {40.0f, 38.8f, 36.6f, 33.4f, 28.8f};
        for (int i = 0; i < 5; ++i) {
            b.cylinderZ({0.0f, DRUM.y, (29.9f - 1.2f * static_cast<float>(i)) * LOFT_MM}, domeDia[i] * LOFT_MM, 0.0016f, steelC,
                        metal);
        }
        b.cylinderX({0.0f, -0.0222f, 0.0585f}, 0.0052f, 0.0194f, steelLow, metal); // side plate screw
        b.part({0.0f, -0.0222f, 0.0585f}, {0.0197f, 0.0008f, 0.0044f}, BLACK, rotationX(0.5f), InstanceKind::Normal);
        // Backstrap strip above the walnut
        const LoftRing backstrap[] = {{2.0f, -18.0f, -26.6f, 14.0f, 0.0f, 5.0f},  {-4.0f, -20.0f, -29.0f, 14.0f, 0.0f, 5.0f},
                                      {-10.0f, -22.0f, -31.2f, 14.0f, 0.0f, 5.0f}, {-15.0f, -25.0f, -34.1f, 14.0f, 0.0f, 5.0f},
                                      {-21.0f, -30.0f, -38.0f, 13.0f, 0.0f, 5.0f}};
        loftY(b, backstrap, steelC, metal);
    }
    // Cylinder release latch on the left: ribbed round thumb piece
    b.cylinderX({-0.0122f, 0.0088f, 0.0150f}, 0.0116f, 0.0070f, steelHi, metal);
    b.part({-0.0112f, 0.0088f, 0.0215f}, {0.0046f, 0.0064f, 0.0090f}, steelHi, Mat4{}, metal, Shape::Bevel);
    for (int i = 0; i < 3; ++i) {
        b.part({-0.0158f, 0.0088f, 0.0126f + 0.0024f * static_cast<float>(i)}, {0.0008f, 0.0074f, 0.0008f}, DARK, Mat4{},
               InstanceKind::Normal);
    }

    // --- 2) Hammer, trigger & oval trigger guard -------------------------------
    {
        const LoftRing hammer[] = {{12.0f, 13.4f, 3.0f, 8.0f, 0.0f, 3.0f},  {18.0f, 12.8f, 6.0f, 8.0f, 0.0f, 3.0f},
                                   {22.0f, 12.2f, 5.2f, 8.0f, 0.0f, 3.0f},  {27.0f, 11.6f, 5.0f, 8.0f, 0.0f, 2.0f}};
        loftY(b, hammer, steelLow, metal);
        const LoftRing spur[] = {{-10.4f, 31.5f, 29.6f, 8.6f, 0.8f, 0.8f}, {-6.0f, 31.6f, 28.6f, 9.0f, 0.8f, 0.8f},
                                 {-2.0f, 31.2f, 27.1f, 8.8f, 0.8f, 0.8f},  {2.0f, 29.4f, 24.4f, 8.2f, 0.8f, 0.8f},
                                 {7.0f, 26.6f, 19.6f, 7.7f, 0.8f, 0.8f}};
        loftZ(b, spur, steelLow, metal);
        for (int i = 0; i < 4; ++i) { // knurled thumb spur
            b.part({0.0f, 0.0316f, -0.0092f + 0.0020f * static_cast<float>(i)}, {0.0080f, 0.0008f, 0.0007f}, BLACK, Mat4{},
                   InstanceKind::Normal);
        }
        // Oval guard: rear wall, front wall and the bow in between
        const LoftRing guardRear[] = {{-33.0f, 22.4f, 17.0f, 11.8f, 1.0f, 1.0f}, {-38.0f, 19.6f, 16.0f, 11.8f, 1.0f, 1.0f},
                                      {-43.0f, 19.6f, 16.2f, 11.8f, 1.0f, 1.0f}, {-47.0f, 20.9f, 17.2f, 11.8f, 1.0f, 1.0f},
                                      {-50.5f, 23.2f, 19.0f, 11.8f, 1.0f, 1.0f}, {-52.4f, 25.0f, 20.6f, 11.8f, 1.0f, 1.0f}};
        loftY(b, guardRear, steelC, metal);
        const LoftRing guardFront[] = {{-29.0f, 71.0f, 58.4f, 14.0f, 1.0f, 1.0f}, {-32.0f, 68.0f, 61.0f, 12.4f, 1.0f, 1.0f},
                                       {-35.5f, 66.4f, 62.4f, 11.8f, 1.0f, 1.0f}, {-40.0f, 66.1f, 62.9f, 11.8f, 1.0f, 1.0f},
                                       {-44.0f, 65.6f, 62.4f, 11.8f, 1.0f, 1.0f}, {-48.0f, 64.1f, 60.6f, 11.8f, 1.0f, 1.0f},
                                       {-51.0f, 62.0f, 58.0f, 11.8f, 1.0f, 1.0f}};
        loftY(b, guardFront, steelC, metal);
        const LoftRing bow[] = {{20.4f, -48.0f, -52.2f, 11.8f, 1.0f, 1.0f}, {23.5f, -51.2f, -55.2f, 11.8f, 1.0f, 1.0f},
                                {28.0f, -54.2f, -57.6f, 11.8f, 1.0f, 1.0f}, {33.0f, -55.8f, -58.9f, 11.8f, 1.0f, 1.0f},
                                {40.0f, -56.5f, -59.7f, 11.8f, 1.0f, 1.0f}, {47.0f, -56.0f, -59.0f, 11.8f, 1.0f, 1.0f},
                                {52.0f, -54.8f, -58.0f, 11.8f, 1.0f, 1.0f}, {56.4f, -52.4f, -55.8f, 11.8f, 1.0f, 1.0f},
                                {60.0f, -48.8f, -53.4f, 11.8f, 1.0f, 1.0f}, {62.0f, -46.5f, -50.8f, 11.8f, 1.0f, 1.0f}};
        loftZ(b, bow, steelC, metal);

        const unsigned int accent = triggerAccentColor(t.model(Slot::Trigger));
        const LoftRing trigger[] = {{-25.0f, 43.0f, 31.0f, 7.4f, 2.0f, 2.0f}, {-30.0f, 41.6f, 32.6f, 7.4f, 2.0f, 2.0f},
                                    {-35.0f, 40.0f, 33.6f, 7.4f, 2.0f, 2.0f}, {-40.0f, 40.2f, 34.5f, 7.4f, 2.0f, 2.0f},
                                    {-44.5f, 41.8f, 36.3f, 7.4f, 2.0f, 2.0f}, {-48.5f, 45.2f, 39.6f, 7.2f, 2.0f, 2.0f},
                                    {-52.0f, 50.2f, 44.8f, 7.0f, 2.0f, 2.0f}, {-53.4f, 50.8f, 48.4f, 6.6f, 1.0f, 1.0f}};
        loftY(b, trigger, accent ? accent : steelLow, accent ? InstanceKind::WeaponSteel : metal);
    }

    // --- 3) Fluted 6-shot cylinder (swings out to the left on its crane) ------
    // A quarter turn: the 12 o'clock chamber ends up at 9 o'clock, where the left hand loads it.
    const bool drumOpen = pose.breakOpen > 0.001f;
    const Mat4 swingBasis = translation(HINGE) * rotationZ(0.5f * PI * pose.breakOpen) * translation(HINGE * -1.0f);
    if (drumOpen) b.setBasis(swingBasis);
    const float lift = EJECT_STROKE * pose.ejector; // rod goes in, star and cases come out at the back
    const float drumLen = 0.0420f, drumBack = DRUM.z - 0.5f * drumLen, drumFront = DRUM.z + 0.5f * drumLen;
    b.cylinderZ(DRUM, DRUM_DIA, drumLen - 0.0024f, steelHi, metal);
    b.cylinderZ(DRUM, DRUM_DIA - 0.0018f, drumLen, steelHi, metal); // broken front & rear edge
    // Crane arm + ejector rod with knurled head (rests inside the underlug)
    b.part({-0.0040f, -0.0050f, 0.0757f}, {0.0110f, 0.0210f, 0.0024f}, steelC, rotationZ(-0.45f), metal, Shape::Bevel);
    b.cylinderZ({0.0f, DRUM.y + 0.0008f, 0.0960f - lift}, 0.0040f, 0.0440f, steelHi, metal);
    b.cylinderZ({0.0f, DRUM.y + 0.0008f, 0.1240f - lift}, 0.0060f, 0.0125f, steelLow, metal);
    for (const float z : {0.1202f, 0.1262f}) b.cylinderZ({0.0f, DRUM.y + 0.0008f, z - lift}, 0.0063f, 0.0030f, 0x4A4E54);
    if (drumOpen) {
        b.cylinderZ({0.0f, DRUM.y, drumBack - 0.0002f - lift}, 0.0136f, 0.0018f, steelLow, metal); // ejector star
        b.cylinderZ({0.0f, DRUM.y, drumBack - 0.5f * lift}, 0.0052f, lift + 0.0040f, steelHi, metal);
    }
    const unsigned int roundColor = t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, 0xD2AA48) : 0xD2AA48;
    const unsigned int fluteC = camoed ? b.tone(steelC, 0.60f) : 0x3C3F43;
    const float rimZ = drumBack - (speedloader ? 0.0019f : 0.0004f); // the moon clip sits in front of the rims
    for (int i = 0; i < 6; ++i) {
        const float w = 0.5f * PI + (static_cast<float>(i) + pose.drumTurn) * (PI / 3.0f);
        const Vec3 cPos = DRUM + Vec3{CHAMBER_R * std::cos(w), CHAMBER_R * std::sin(w), 0.0f};
        // Flute between two chambers: shallow dark scoop with rounded rear end
        const float fw = w + PI / 6.0f;
        const Vec3 out{std::cos(fw), std::sin(fw), 0.0f};
        const float r = 0.5f * DRUM_DIA;
        b.part(DRUM + out * (r - 0.0014f) + Vec3{0.0f, 0.0f, 0.0072f}, {0.0036f, 0.0276f, 0.0086f}, fluteC,
               rotationZ(fw) * rotationX(0.5f * PI), metal, Shape::Cylinder);
        b.part(DRUM + out * (r - 0.0009f) + Vec3{0.0f, 0.0f, -0.0062f}, {0.0074f, 0.0022f, 0.0110f}, fluteC,
               rotationZ(fw - 0.5f * PI), metal, Shape::Cylinder);
        // Stop notch, cartridge rim at the rear, chamber mouth at the front
        const Vec3 nOut{std::cos(w), std::sin(w), 0.0f};
        b.part(DRUM + nOut * (r - 0.0006f) + Vec3{0.0f, 0.0f, -0.0138f}, {0.0018f, 0.0042f, 0.0056f}, 0x2C2F33, rotationZ(w),
               InstanceKind::Normal);
        // While loading, chamber 0 is the one being filled; the rounds already in sit clockwise next to it.
        const bool filled = pose.drumRounds < 0 || i >= 6 - pose.drumRounds || (i == 0 && pose.shell > 0.5f);
        if (filled) {
            b.cylinderZ({cPos.x, cPos.y, rimZ - lift}, 0.0112f, 0.0018f, roundColor, InstanceKind::WeaponBare);
            if (lift > 0.0005f) {
                b.cylinderZ({cPos.x, cPos.y, drumBack - 0.5f * lift}, 0.0096f, lift + 0.0040f, roundColor, InstanceKind::WeaponBare);
            }
        } else {
            b.cylinderZ({cPos.x, cPos.y, drumBack}, 0.0100f, 0.0010f, BLACK, InstanceKind::Normal);
        }
        b.cylinderZ({cPos.x, cPos.y, drumFront}, 0.0096f, 0.0010f, BLACK, InstanceKind::Normal);
    }
    if (speedloader && pose.drumRounds < 0) { // full-moon clip holding all six rounds
        b.cylinderZ({0.0f, DRUM.y, drumBack - 0.0006f - lift}, CLIP_DIA, 0.0018f, BRONZE, InstanceKind::WeaponBare);
    }
    b.resetBasis();
    // Empty cases leave the open cylinder at the back.
    model.ejectionPort = transformPoint(translation(HINGE) * rotationZ(0.5f * PI) * translation(HINGE * -1.0f),
                                        {0.0f, DRUM.y, drumBack - EJECT_STROKE});

    // --- 4) Barrel: full underlug, ejector rod shroud & ventilated rib --------
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.1240f, barrelThick = 0.0200f;
    if (barrel == "barrel_short") barrelLen = 0.068f;
    else if (barrel == "barrel_carbon") barrelLen = 0.095f;
    else if (barrel == "barrel_long") barrelLen = 0.185f;
    else if (barrel == "barrel_heavy") barrelThick = 0.0236f;
    if (hunting) barrelLen += 0.055f;
    const float barrelEnd = BARREL_START + barrelLen;
    const float barrelCenterZ = BARREL_START + 0.5f * barrelLen;
    const float zA = BARREL_START / LOFT_MM, zE = barrelEnd / LOFT_MM, lenMm = zE - zA;
    b.cylinderZ({0.0f, BARREL_Y, barrelCenterZ - 0.001f}, barrelThick, barrelLen + 0.002f, steelC, metal);
    b.cylinderZ({0.0f, BARREL_Y, 0.0757f}, 0.0150f, 0.0030f, steelLow, metal); // forcing cone in the window
    const float rodEnd = zA + 36.5f;
    {
        const float lugW = barrelThick / LOFT_MM - 2.6f;
        // Underlug: solid belly, slimmer web beside the ejector rod, solid again up to the muzzle
        const LoftRing belly[] = {{zA - 1.0f, 6.2f, 1.5f, lugW, 0.0f, 4.4f}, {rodEnd + 1.0f, 6.2f, 1.5f, lugW, 0.0f, 4.4f}};
        loftZ(b, belly, steelC, metal);
        const LoftRing lug[] = {{rodEnd, 16.0f, 1.5f, lugW, 0.0f, 4.4f}, {zE - 2.6f, 16.0f, 1.5f, lugW, 0.0f, 4.4f},
                                {zE - 0.4f, 16.0f, 3.4f, lugW - 1.6f, 0.0f, 4.4f}};
        loftZ(b, lug, steelC, metal);
        b.part({0.0f, 0.0088f, 0.5f * (zA + rodEnd) * LOFT_MM}, {0.0034f, 0.0092f, (rodEnd - zA) * LOFT_MM}, BLACK, Mat4{},
               InstanceKind::Normal);
        const LoftRing roof[] = {{zA - 1.0f, 17.0f, 12.4f, lugW, 0.0f, 0.0f}, {rodEnd + 1.0f, 17.0f, 12.4f, lugW, 0.0f, 0.0f}};
        loftZ(b, roof, steelC, metal);
        b.part({0.0f, 0.0131f, 0.5f * (rodEnd + 2.0f + zE - 3.0f) * LOFT_MM},
               {(lugW + 0.5f) * LOFT_MM, 0.0006f, (zE - rodEnd - 5.0f) * LOFT_MM}, 0x2C2F33, Mat4{}, InstanceKind::Normal);
    }
    // Ventilated rib: rising top strap on posts, the slots in between stay open
    const auto ribTop = [&](float z) { return 37.2f + 3.8f * std::clamp((z - zA) / lenMm, 0.0f, 1.0f); };
    {
        const LoftRing rib[] = {{zA - 1.0f, ribTop(zA), 33.9f, 9.6f, 0.0f, 0.0f},
                                {zE - 0.2f, ribTop(zE), 33.9f, 9.6f, 0.0f, 0.0f}};
        loftZ(b, rib, steelC, metal);
        const int slots = std::max(1, static_cast<int>(std::lround(lenMm / 41.3f)));
        const float pitch = lenMm / static_cast<float>(slots), slotLen = 0.56f * pitch;
        float from = zA - 1.0f;
        for (int i = 0; i <= slots; ++i) {
            const float to = i < slots ? zA + (static_cast<float>(i) + 0.5f) * pitch - 0.5f * slotLen : zE - 0.4f;
            b.part({0.0f, 0.0320f, 0.5f * (from + to) * LOFT_MM}, {0.0090f, 0.0046f, (to - from) * LOFT_MM}, steelC, Mat4{},
                   metal);
            from = to + slotLen;
        }
    }
    // Muzzle crown
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.0008f}, barrelThick - 0.0046f, 0.0034f, steelHi, metal);
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.0021f}, 0.0100f, 0.0018f, BLACK, InstanceKind::Normal);
    if (hunting) {
        const float railBack = 0.056f, railFront = barrelEnd - 0.024f;
        b.steel({0.0f, 0.0415f, 0.5f * (railBack + railFront)}, {0.018f, 0.0056f, railFront - railBack}, DARK);
        drawRailNotches(b, 0.0448f, railBack + 0.008f, railFront - 0.008f, 0.015f);
    }

    // --- 5) Walnut target grip with checkered panels & gold medallion ---------
    const std::string& grip = t.model(Slot::Grip);
    loftY(b, GRIP, wood);
    {
        constexpr LoftRing PANEL[] = {{-28.0f, -34.0f, -36.0f, 32.8f, 0.0f, 0.0f},  {-33.0f, -30.0f, -39.2f, 32.8f, 0.0f, 0.0f},
                                      {-38.0f, -24.5f, -41.8f, 32.8f, 0.0f, 0.0f},  {-42.5f, -17.0f, -43.9f, 32.8f, 0.0f, 0.0f},
                                      {-50.0f, -18.6f, -47.4f, 32.8f, 0.0f, 0.0f},  {-62.0f, -20.0f, -52.4f, 32.8f, 0.0f, 0.0f},
                                      {-78.0f, -20.4f, -57.4f, 32.8f, 0.0f, 0.0f},  {-96.5f, -19.0f, -62.4f, 32.8f, 0.0f, 0.0f}};
        loftY(b, PANEL, woodDark);
        // Fine diamond checkering, cut in both directions
        const unsigned int cutC = camoed ? b.tone(wood, 0.58f) : 0x26150D;
        const InstanceKind cutKind = camoed ? InstanceKind::WeaponPolymer : InstanceKind::Normal;
        hatchY(b, PANEL, 0.95f, 5.2f, 0.7f, 0.25f, cutC, cutKind);
        hatchY(b, PANEL, -0.80f, 5.2f, 0.7f, 0.42f, cutC, cutKind);
    }
    b.cylinderX({0.0f, -0.0255f, -0.0175f}, 0.0128f, 0.0328f, MEDALLION, InstanceKind::WeaponBare);
    b.part({0.0f, -0.0572f, -0.0358f}, {0.0338f, 0.0098f, 0.0098f}, wood, rotationX(0.25f * PI), InstanceKind::WeaponPolymer);
    b.cylinderX({0.0f, -0.0572f, -0.0358f}, 0.0052f, 0.0344f, PIN, InstanceKind::WeaponBare); // grip screw
    if (grip == "grip_tape" || grip == "grip_quick_ads") {
        const unsigned int tape = grip == "grip_tape" ? 0x8F7F5E : 0xC83A28;
        for (int i = 0; i < 4; ++i) {
            const float y = -50.0f - 12.5f * static_cast<float>(i);
            bandY(b, GRIP, y, y - 8.0f, 1.4f, tape);
        }
    } else if (grip == "grip_ergonomic") {
        bandY(b, GRIP, -46.0f, -100.0f, 1.7f, RUBBER, 6);
    } else if (grip == "grip_control") {
        // Full-coverage rubberized combat grip with finger grooves & 1st-person thumb pad
        bandY(b, GRIP, -46.0f, -101.0f, 1.7f, RUBBER, 6);
        bandY(b, GRIP, -56.0f, -90.0f, 2.1f, 0x282C33, 2);
        for (int i = 0; i < 3; ++i) {
            const LoftRing r = ringAt(GRIP, -57.0f - 14.0f * static_cast<float>(i));
            rollerX(b, {0.0f, r.pos * LOFT_MM, (r.hi + 0.6f) * LOFT_MM}, 0.0250f, 0.0070f, 0.0110f, 0.0f, DARK);
        }
        // Dark rubber thumb pad on left recoil shield above grip (visible in first-person!)
        b.polymer({-0.0108f, 0.0010f, 0.0020f}, {0.0040f, 0.0140f, 0.0140f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0131f, 0.0010f, -0.0022f + 0.0042f * static_cast<float>(i)}, {0.0012f, 0.0100f, 0.0020f}, 0x323740,
                      Mat4{}, Shape::Box);
        }
    }

    // --- Muzzle & shoulder stock -------------------------------------------
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, BARREL_Y, barrelEnd}, SCALE));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        model.muzzle = {0.0f, BARREL_Y, barrelEnd + 0.004f};
    }
    if (t.model(Slot::Stock) == "shoulder_stock" && pose.stockVisible) {
        b.steel({0.0f, -0.048f, -0.066f}, {0.024f, 0.028f, 0.030f}, DARK);
        b.cylinderZ({0.012f, -0.048f, -0.165f}, 0.008f, 0.19f, STEEL);
        b.cylinderZ({-0.012f, -0.048f, -0.165f}, 0.008f, 0.19f, STEEL);
        b.polymer({0.0f, -0.058f, -0.262f}, {0.034f, 0.092f, 0.020f}, RUBBER);
    }

    // --- Optic or adjustable target sights with red ramp insert ------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        const float lift = hunting ? 7.0f : 0.0f; // the hunting kit raises the sights above its rail
        // Rear: long adjustable leaf, elevation block and notched blade
        b.steel({0.0f, 0.0378f, 0.0390f}, {0.0076f, 0.0042f, 0.0300f}, DARK, Mat4{}, Shape::Box);
        b.steel({0.0f, (38.2f + 0.5f * lift) * LOFT_MM, 0.0216f}, {0.0150f, (8.0f + lift) * LOFT_MM, 0.0084f}, DARK);
        b.cylinderX({0.0f, (38.0f + lift) * LOFT_MM, 0.0212f}, 0.0036f, 0.0158f, PIN, InstanceKind::WeaponBare);
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * 0.0052f, (42.4f + lift) * LOFT_MM, 0.0212f}, {0.0052f, 0.0066f, 0.0032f}, DARK, Mat4{}, Shape::Box);
        }
        // Front: ramp blade with red insert facing the shooter
        const float rampBase = ribTop(zE) - 0.6f, top = 45.8f + lift;
        const LoftRing ramp[] = {{zE - 21.5f, rampBase + 1.2f + lift, rampBase, 4.2f, 0.0f, 0.0f},
                                 {zE - 8.0f, top, rampBase, 4.2f, 0.0f, 0.0f},
                                 {zE - 3.0f, top, rampBase, 4.2f, 0.0f, 0.0f},
                                 {zE - 1.4f, top - 3.4f, rampBase, 4.2f, 0.0f, 0.0f}};
        loftZ(b, ramp, DARK, InstanceKind::WeaponSteel);
        const Vec3 rampA{0.0f, (rampBase + 1.4f + lift) * LOFT_MM, (zE - 21.5f) * LOFT_MM}, rampE{0.0f, top * LOFT_MM, (zE - 8.0f) * LOFT_MM};
        b.strut(lerp(rampA, rampE, 0.42f), lerp(rampA, rampE, 0.98f), 0.0030f, 0.0010f, 0xFF4A24, InstanceKind::Emissive);
        model.sightHeight = (top - 0.6f) * LOFT_MM;
    } else {
        b.steel({0.0f, 0.0400f, 0.090f}, {0.018f, 0.0062f, 0.095f}, DARK);
        b.setBasis(offsetBox(M4_OPTIC, OPTIC, (optic == "red_dot_mini" || optic == "optic_micro") ? 1.0f : 0.82f));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- Ammo tag, side rail, charm ----------------------------------------
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, AMMO_TAG, SCALE));
        drawAmmoTag(b, roundColor);
        b.resetBasis();
    }
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, {0.0f, SIDE.y, std::min(barrelEnd - 0.016f, SIDE.z)}, 0.78f, rotationZ(-0.5f * PI)));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt, 0.85f);
    }

    // --- Hands -------------------------------------------------------------
    if (pose.hands) {
        const Mat4 pRot = rotationX(0.32f);
        b.polymer({0.004f, -0.056f, -0.032f}, {0.045f, 0.068f, 0.052f}, GLOVE, pRot);
        b.polymer({0.025f, -0.054f, -0.024f}, {0.007f, 0.048f, 0.022f}, KNUCKLE, pRot);
        drawPlayerForearm(b, {0.060f, -0.140f, -0.195f}, rotationY(-0.32f) * rotationX(-0.45f), 0.32f, 0.058f, false);
        drawLoadingHand(b, pose, speedloader, rimZ, roundColor);
    }
}

Vec3 slotAnchorRevolver(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.078f, 0.095f};
    case Slot::Muzzle: return {0.0f, revolver::BARREL_Y, 0.235f};
    case Slot::Barrel: return {0.0f, 0.052f, 0.165f};
    case Slot::Ammo: return {-0.022f, 0.007f, 0.048f};
    case Slot::Stock: return {0.0f, -0.056f, -0.145f};
    case Slot::Grip: return {0.0f, -0.070f, -0.032f};
    case Slot::SideRail: return {0.0f, -0.026f, 0.145f};
    case Slot::Trigger: return {0.0f, -0.034f, 0.016f};
    case Slot::ConversionKit: return {0.0f, 0.026f, 0.048f};
    case Slot::Cosmetic: return {0.0f, 0.018f, 0.115f};
    case Slot::Charm: return revolver::CHARM + Vec3{-0.014f, -0.010f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
