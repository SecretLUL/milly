#include "client/weapons/builder.h"
#include "client/weapons/loft.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 4. Pistol (Glock 17 Gen 4): calibrated from a true 90-deg side profile (1 px = 0.108 mm,
//    204 mm overall, slide top y = +31.5 mm). Chamfered Tenifer slide with 7 rear serrations
//    and barrel hood, lofted polymer frame with beavertail, finger grooves, stippled panels
//    and backstrap seam, curved trigger guard, railed dust cover, Safe-Action trigger.
// ---------------------------------------------------------------------------

namespace pistol_parts {
const float BARREL_Y = 0.0200f, BARREL_START = 0.148f, SCALE = 0.70f;
const Vec3 OPTIC{0.0f, 0.0322f, -0.004f};
const Vec3 SIDE{0.0f, -0.0158f, 0.112f};
const Vec3 AMMO_TAG{-0.0142f, 0.0021f, 0.080f};
const Vec3 CHARM{-0.0143f, 0.0030f, 0.031f};

// Grip contour (pos = y, hi/lo = front/back edge z) with thumb shelf, three finger grooves and palm swell.
constexpr LoftRing GRIP[] = {
    {-4.0f, 27.0f, -30.6f, 28.6f, 5.0f, 9.0f},   {-9.0f, 28.6f, -27.7f, 28.6f, 5.0f, 9.0f},
    {-14.0f, 29.8f, -26.9f, 28.6f, 5.0f, 10.0f}, {-20.0f, 29.6f, -27.6f, 29.0f, 6.0f, 11.0f},
    {-26.0f, 29.4f, -29.6f, 29.6f, 7.0f, 12.0f}, {-31.0f, 26.6f, -31.0f, 30.0f, 8.0f, 12.0f},
    {-34.5f, 22.8f, -32.4f, 30.0f, 9.0f, 12.0f}, {-38.0f, 20.3f, -34.2f, 30.0f, 9.0f, 12.0f},
    {-43.0f, 18.2f, -36.0f, 30.0f, 9.0f, 12.0f}, {-47.5f, 17.1f, -38.7f, 30.0f, 9.0f, 12.0f},
    {-51.8f, 17.8f, -41.0f, 30.0f, 9.0f, 12.0f}, {-54.4f, 14.7f, -42.5f, 30.0f, 9.0f, 12.0f},
    {-58.0f, 12.5f, -44.7f, 30.0f, 9.0f, 12.0f}, {-63.0f, 10.6f, -47.3f, 30.0f, 9.0f, 12.0f},
    {-67.6f, 11.3f, -49.4f, 30.0f, 9.0f, 12.0f}, {-70.4f, 9.4f, -50.5f, 30.0f, 9.0f, 12.0f},
    {-74.0f, 6.6f, -51.5f, 30.0f, 9.0f, 12.0f},  {-81.0f, 3.9f, -53.4f, 30.0f, 9.0f, 12.0f},
    {-87.5f, 3.2f, -53.7f, 30.0f, 9.0f, 12.0f},  {-91.0f, 2.2f, -50.2f, 30.0f, 9.0f, 12.0f},
    {-94.0f, -1.6f, -45.6f, 29.0f, 9.0f, 11.0f},
};
} // namespace pistol_parts

void buildPistol(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int frame = 0x202226, slide = 0x33363B;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    if (camoed) {
        frame = t.colorOf(Slot::Cosmetic, POLYMER);
        slide = darken(frame, 0.68f);
        b.applyCamo(frame, slide, t.pattern());
    }
    const unsigned int slideDark = camoed ? b.tone(slide, 0.86f) : 0x2B2E33;
    const unsigned int frameTexture = camoed ? b.tone(frame, 0.78f) : 0x191B1E;
    const unsigned int frameLight = camoed ? b.tone(frame, 1.12f) : 0x272A2F;
    const unsigned int seam = 0x0B0C0E;
    const std::string& conv = t.model(Slot::ConversionKit);
    const bool carbine = conv == "carbine_kit";
    const bool raceGun = conv == "g17_race";
    const float scale = pistol_parts::SCALE;

    // --- 1) Blocky Glock 17 Gen 4 slide (recoils backward on shot) ----------
    const float slideStroke = 0.036f * pose.bolt;
    const Mat4 slideOffset = translation({0.0f, 0.0f, -slideStroke});
    const bool slideMoves = pose.bolt > 0.0f && !carbine;
    if (slideMoves) {
        // Exposed barrel with chamber block + recoil spring guide rod
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y + 0.0008f, 0.0990f}, 0.0136f, 0.0940f, 0x23262C, InstanceKind::WeaponSteel);
        b.steel({0.0f, 0.0225f, 0.0510f}, {0.0190f, 0.0150f, 0.0290f}, 0x2A2E35, Mat4{}, Shape::Box);
        b.cylinderZ({0.0f, 0.0088f, pistol_parts::BARREL_START - 0.026f}, 0.0062f, 0.046f, PIN, InstanceKind::WeaponBare);
        b.setBasis(slideOffset);
    }

    // Slide: flat flanks, 3.3 mm chamfers along both top edges, softened nose
    b.steel({0.0f, 0.0191f, 0.0520f}, {0.0270f, 0.0182f, 0.1880f}, slide, Mat4{}, Shape::Box);
    b.steel({0.0f, 0.0260f, 0.0520f}, {0.0204f, 0.0110f, 0.1880f}, slide, Mat4{}, Shape::Box);
    b.steel({0.0f, 0.0205f, 0.1462f}, {0.0252f, 0.0196f, 0.0024f}, slideDark, Mat4{}, Shape::Box);
    for (float side : {-1.0f, 1.0f}) facetZ(b, side, 13.5f, 28.2f, 10.2f, 31.5f, -42.0f, 146.0f, slide);
    // Slide backplate
    b.steel({0.0f, 0.0195f, -0.0419f}, {0.0186f, 0.0190f, 0.0018f}, DARK, Mat4{}, Shape::Box);
    b.part({0.0f, 0.0130f, -0.0426f}, {0.0130f, 0.0016f, 0.0014f}, seam, Mat4{}, InstanceKind::Normal);

    // Exactly 7 rear Gen 4 serrations (no front serrations!): deep cuts across the flanks up to the chamfer
    for (int i = 0; i < 7; ++i) {
        b.part({0.0f, 0.0195f, -0.0302f + 0.0053f * static_cast<float>(i)}, {0.0275f, 0.0172f, 0.0021f}, 0x1F2226, Mat4{},
               InstanceKind::Normal);
    }

    // Ejection port: barrel hood flush in the slide roof, open on the right flank with extractor behind it
    const unsigned int hood = raceGun ? 0xD4A848 : 0x43474D;
    b.part({0.0f, 0.0300f, 0.0512f}, {0.0200f, 0.0036f, 0.0318f}, seam, Mat4{}, InstanceKind::Normal);
    b.steel({0.0f, 0.0300f, 0.0522f}, {0.0188f, 0.0041f, 0.0288f}, hood, Mat4{}, Shape::Box);
    b.part({0.0068f, 0.0246f, 0.0512f}, {0.0140f, 0.0076f, 0.0318f}, seam, Mat4{}, InstanceKind::Normal);
    b.steel({0.0068f, 0.0250f, 0.0522f}, {0.0146f, 0.0062f, 0.0288f}, hood, Mat4{}, Shape::Box);
    b.steel({0.0132f, 0.0228f, 0.0270f}, {0.0014f, 0.0036f, 0.0150f}, 0x4A4F57, Mat4{}, Shape::Box);

    if (raceGun) {
        // Competition Race-Gun ported match slide cutouts + TiN gold barrel peeking through + front serrations
        for (float side : {-1.0f, 1.0f}) {
            b.part({side * 0.0134f, 0.0205f, 0.106f}, {0.0014f, 0.0095f, 0.034f}, seam, Mat4{}, InstanceKind::Normal);
            b.bare({side * 0.0140f, 0.0205f, 0.106f}, {0.0010f, 0.0062f, 0.028f}, 0xD4A848, Mat4{}, Shape::Box);
            // Forward slide grip serrations
            for (int i = 0; i < 4; ++i) {
                b.part({side * 0.0134f, 0.0190f, 0.1275f + 0.0042f * static_cast<float>(i)}, {0.0010f, 0.0155f, 0.0014f},
                       seam, Mat4{}, InstanceKind::Normal);
            }
        }
        // Top lightening window exposing gold match barrel
        b.part({0.0f, 0.0315f, 0.106f}, {0.0115f, 0.0010f, 0.032f}, seam, Mat4{}, InstanceKind::Normal);
        b.bare({0.0f, 0.0319f, 0.106f}, {0.0084f, 0.0010f, 0.026f}, 0xD4A848, Mat4{}, Shape::Box);
    }

    b.resetBasis();
    model.ejectionPort = {0.015f, 0.027f, 0.051f};

    // --- 2) Lofted polymer frame: beavertail, trigger housing & railed dust cover --
    {
        // Black rails between slide and frame (shadow line, zero air gap)
        b.part({0.0f, 0.0085f, 0.0520f}, {0.0244f, 0.0060f, 0.1860f}, seam, Mat4{}, InstanceKind::Normal);
        const LoftRing body[] = {{-44.2f, 6.8f, 2.6f, 19.0f, 1.5f, 1.5f},  {-42.6f, 8.8f, 1.0f, 22.0f, 1.5f, 2.0f},
                                 {-40.0f, 9.5f, 0.3f, 24.6f, 1.0f, 2.0f},  {-36.6f, 9.5f, -0.4f, 26.6f, 1.0f, 2.0f},
                                 {-33.0f, 9.5f, -2.2f, 28.0f, 1.0f, 2.0f}, {-30.0f, 9.5f, -5.0f, 28.6f, 1.0f, 2.0f},
                                 {-26.0f, 9.5f, -11.0f, 28.6f, 1.0f, 2.0f}, {30.0f, 9.5f, -12.6f, 28.6f, 1.0f, 2.0f},
                                 {45.0f, 9.5f, -9.6f, 28.6f, 1.0f, 2.0f},  {54.0f, 9.5f, -8.3f, 28.6f, 1.0f, 2.0f},
                                 {62.0f, 9.5f, -7.6f, 28.6f, 1.0f, 2.0f},  {84.0f, 9.5f, -6.9f, 28.6f, 1.0f, 2.0f},
                                 {91.0f, 9.5f, -6.8f, 28.6f, 1.0f, 2.0f},  {94.4f, 9.5f, -6.6f, 26.8f, 1.0f, 2.0f}};
        loftZ(b, body, frame);
        // Dust cover: upper wall, undercut rail groove, lower rail with one cross slot
        const LoftRing cover[] = {{93.0f, 9.5f, 1.8f, 26.4f, 1.0f, 0.0f}, {146.6f, 9.5f, 1.8f, 26.4f, 1.0f, 0.0f}};
        loftZ(b, cover, frame);
        const LoftRing groove[] = {{93.0f, 3.0f, -3.0f, 22.6f, 0.0f, 0.0f}, {145.8f, 3.0f, -2.2f, 22.6f, 0.0f, 0.0f}};
        loftZ(b, groove, frameTexture);
        const LoftRing railRear[] = {{93.0f, -1.4f, -6.6f, 26.0f, 0.0f, 2.0f}, {120.6f, -1.4f, -6.2f, 26.0f, 0.0f, 2.0f}};
        loftZ(b, railRear, frame);
        const LoftRing railSlot[] = {{120.0f, -1.4f, -4.0f, 25.4f, 0.0f, 0.0f}, {126.0f, -1.4f, -4.0f, 25.4f, 0.0f, 0.0f}};
        loftZ(b, railSlot, frameTexture);
        const LoftRing railNose[] = {{125.4f, -1.4f, -6.0f, 26.0f, 0.0f, 2.0f}, {141.0f, -1.4f, -5.5f, 26.0f, 0.0f, 2.0f},
                                     {144.6f, -1.4f, -4.4f, 25.6f, 0.0f, 2.0f}, {146.5f, -1.4f, -2.4f, 24.8f, 0.0f, 0.8f}};
        loftZ(b, railNose, frame);
        // Recoil spring cap in the nose
        b.cylinderZ({0.0f, 0.0046f, 0.1470f}, 0.0104f, 0.0036f, DARK);
        b.cylinderZ({0.0f, 0.0046f, 0.1484f}, 0.0036f, 0.0016f, BLACK, InstanceKind::Normal);
    }

    // Controls & pins: slide lock in its raised pad, two pins above the trigger, slide stop on its ledge
    {
        const LoftRing pad[] = {{51.0f, 1.0f, -4.4f, 29.4f, 0.0f, 0.0f}, {54.5f, 7.6f, -4.7f, 29.4f, 0.0f, 0.0f},
                                {64.5f, 7.6f, -3.2f, 29.4f, 0.0f, 0.0f}, {68.0f, 7.0f, 2.4f, 29.4f, 0.0f, 0.0f}};
        loftZ(b, pad, frameLight);
        b.part({0.0f, 0.0014f, 0.0594f}, {0.0298f, 0.0082f, 0.0030f}, seam, rotationX(0.26f), InstanceKind::Normal);
        b.steel({0.0f, 0.0024f, 0.0600f}, {0.0308f, 0.0052f, 0.0022f}, STEEL, rotationX(0.26f), Shape::Box);
        b.cylinderX({0.0f, 0.0055f, 0.0398f}, 0.0038f, 0.0292f, 0x1C1F23, InstanceKind::WeaponBare);
        b.cylinderX({0.0f, -0.0018f, 0.0420f}, 0.0048f, 0.0292f, seam, InstanceKind::Normal);
        b.cylinderX({0.0f, -0.0018f, 0.0420f}, 0.0032f, 0.0298f, 0x1C1F23, InstanceKind::WeaponBare);
        b.cylinderX({0.0f, -0.0186f, -0.0226f}, 0.0040f, 0.0294f, seam, InstanceKind::Normal);
        b.cylinderX({0.0f, -0.0186f, -0.0226f}, 0.0026f, 0.0300f, 0x1C1F23, InstanceKind::WeaponBare);
        b.polymer({-0.0146f, -0.0002f, 0.0144f}, {0.0030f, 0.0036f, 0.0170f}, frameLight);
        b.steel({-0.0150f, 0.0054f, 0.0142f}, {0.0030f, 0.0062f, 0.0104f}, STEEL);
        for (int i = 0; i < 3; ++i) {
            b.part({-0.0164f, 0.0038f + 0.0017f * static_cast<float>(i), 0.0142f}, {0.0008f, 0.0006f, 0.0088f}, BLACK, Mat4{},
                   InstanceKind::Normal);
        }
    }
    const float GRIP_ANGLE = 0.34f; // ~19.5 deg Glock grip angle
    const Mat4 gripTilt = rotationX(GRIP_ANGLE);

    // --- 3) Lofted Gen 4 grip: finger grooves, stippled flanks, backstrap seam --
    loftY(b, pistol_parts::GRIP, frame);
    {
        constexpr LoftRing PANEL[] = {{-26.5f, 8.0f, -18.0f, 30.6f, 0.0f, 0.0f},  {-40.0f, 6.6f, -22.4f, 30.6f, 0.0f, 0.0f},
                                      {-52.0f, 3.0f, -28.0f, 30.6f, 0.0f, 0.0f},  {-66.0f, -3.4f, -35.0f, 30.6f, 0.0f, 0.0f},
                                      {-81.0f, -8.4f, -40.0f, 30.6f, 0.0f, 0.0f}};
        loftY(b, PANEL, frameTexture);
        const unsigned int cut = camoed ? b.tone(frame, 0.58f) : 0x232529;
        const InstanceKind cutKind = camoed ? InstanceKind::WeaponPolymer : InstanceKind::Normal;
        hatchY(b, PANEL, 0.0f, 3.4f, 1.0f, 0.25f, cut, cutKind);
        hatchY(b, PANEL, 1.23f, 3.4f, 1.0f, 0.42f, cut, cutKind);
        b.polymer({0.0f, -0.0690f, -0.0262f}, {0.0318f, 0.0086f, 0.0104f}, frame, Mat4{}, Shape::Box); // smooth emblem field
        // Seam of the exchangeable backstrap
        const Vec3 line[] = {{0.0f, -0.0080f, -0.0194f}, {0.0f, -0.0190f, -0.0198f}, {0.0f, -0.0420f, -0.0272f},
                             {0.0f, -0.0720f, -0.0406f}, {0.0f, -0.0925f, -0.0462f}};
        const float lineW[] = {0.0295f, 0.0303f, 0.0303f, 0.0303f};
        for (int i = 0; i < 4; ++i) b.strut(line[i], line[i + 1], lineW[i], 0.0008f, seam, InstanceKind::Normal);
        // Enlarged Gen 4 magazine release on the left
        b.polymer({-0.0148f, -0.0252f, 0.0148f}, {0.0040f, 0.0096f, 0.0118f}, DARK, rotationX(0.22f));
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i) - 1.5f;
            b.part({-0.0167f, -0.0252f - 0.0005f * f, 0.0148f + 0.0024f * f}, {0.0008f, 0.0080f, 0.0008f}, BLACK,
                   rotationX(0.22f), InstanceKind::Normal);
        }
    }
    if (raceGun) {
        // Flared competition aluminum magwell funnel around the grip heel
        const LoftRing funnel[] = {{-83.4f, 7.6f, -55.0f, 32.0f, 8.0f, 9.0f}, {-89.3f, 8.6f, -55.6f, 33.4f, 8.0f, 9.0f},
                                   {-94.6f, 10.0f, -56.6f, 36.0f, 8.0f, 9.0f}};
        loftY(b, funnel, STEEL, InstanceKind::WeaponSteel);
    }

    const std::string& grip = t.model(Slot::Grip);
    if (grip == "grip_tape" || grip == "grip_quick_ads") {
        const unsigned int tape = grip == "grip_tape" ? 0x8F7F5E : 0xC83A28;
        for (int i = 0; i < 4; ++i) {
            const float y = -29.0f - 15.0f * static_cast<float>(i);
            bandY(b, pistol_parts::GRIP, y, y - 9.0f, 1.3f, tape, 2);
        }
        b.polymer({-0.0140f, 0.0040f, -0.0160f}, {0.0036f, 0.0080f, 0.0240f}, tape);
    } else if (grip == "grip_ergonomic") {
        // Bulky Gen 4 beavertail backstrap
        const unsigned int strapC = b.tone(frame, 0.85f);
        const LoftRing strap[] = {{4.0f, -36.0f, -51.0f, 25.0f, 0.0f, 4.0f},    {-3.0f, -26.0f, -40.0f, 27.8f, 0.0f, 9.0f},
                                  {-10.0f, -20.0f, -32.0f, 33.0f, 0.0f, 10.0f}, {-22.0f, -19.0f, -31.6f, 32.8f, 0.0f, 11.0f},
                                  {-40.0f, -28.0f, -38.4f, 32.8f, 0.0f, 10.0f}, {-60.0f, -36.0f, -49.4f, 32.8f, 0.0f, 12.0f},
                                  {-86.0f, -44.0f, -56.6f, 32.8f, 0.0f, 12.0f}};
        loftY(b, strap, strapC);
        bandY(b, pistol_parts::GRIP, -39.0f, -72.0f, 0.9f, b.tone(frame, 0.78f), 7);
    } else if (grip == "grip_control") {
        // Full-coverage rubberized control grip overmold with finger grooves & 1st-person thumb pad
        bandY(b, pistol_parts::GRIP, -28.0f, -88.0f, 1.5f, RUBBER, 12);
        bandY(b, pistol_parts::GRIP, -36.0f, -78.0f, 1.9f, 0x282C33, 1);
        for (int i = 0; i < 3; ++i) {
            const LoftRing r = ringAt(pistol_parts::GRIP, -44.0f - 15.0f * static_cast<float>(i));
            rollerX(b, {0.0f, r.pos * LOFT_MM, (r.hi + 0.5f) * LOFT_MM}, 0.0240f, 0.0070f, 0.0110f, 0.0f, DARK);
        }
        // Dark rubber thumb pad on left frame above grip (visible in first-person!)
        b.polymer({-0.0142f, 0.0040f, -0.0140f}, {0.0040f, 0.0096f, 0.0280f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0165f, 0.0040f, -0.0220f + 0.0080f * static_cast<float>(i)}, {0.0012f, 0.0070f, 0.0028f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // --- 4) Curved trigger guard & Safe-Action trigger with safety blade -----------
    {
        const LoftRing bar[] = {{21.0f, -26.0f, -34.2f, 15.0f, 0.0f, 2.0f}, {26.0f, -26.0f, -33.4f, 14.6f, 0.0f, 2.0f},
                                {30.5f, -26.6f, -34.1f, 14.4f, 1.5f, 2.0f}, {34.5f, -30.0f, -35.6f, 14.4f, 1.5f, 2.0f},
                                {39.0f, -31.6f, -36.8f, 14.4f, 1.5f, 2.0f}, {50.0f, -31.5f, -36.6f, 14.4f, 1.5f, 2.0f},
                                {61.5f, -31.1f, -36.3f, 14.4f, 1.5f, 2.0f}, {66.0f, -29.6f, -36.1f, 14.4f, 1.5f, 2.0f},
                                {69.5f, -26.0f, -36.0f, 14.4f, 1.5f, 2.0f}, {78.4f, -26.0f, -35.6f, 14.4f, 0.0f, 2.0f}};
        loftZ(b, bar, frame);
        const LoftRing post[] = {{-5.0f, 86.0f, 57.0f, 27.0f, 0.0f, 0.0f},  {-7.6f, 81.8f, 63.0f, 24.0f, 1.0f, 1.0f},
                                 {-10.0f, 78.8f, 67.6f, 20.0f, 1.5f, 1.5f}, {-13.5f, 77.1f, 69.8f, 16.5f, 1.5f, 1.5f},
                                 {-18.0f, 76.5f, 70.6f, 14.8f, 1.5f, 1.5f}, {-25.0f, 76.8f, 70.2f, 14.6f, 1.5f, 1.5f},
                                 {-30.0f, 77.6f, 68.0f, 14.6f, 1.5f, 0.0f}, {-35.0f, 77.6f, 66.0f, 14.6f, 1.5f, 0.0f}};
        loftY(b, post, frame);
        for (int i = 0; i < 4; ++i) { // fine ribs on the front of the guard
            b.part({0.0f, -0.0170f - 0.0034f * static_cast<float>(i), 0.0766f}, {0.0110f, 0.0010f, 0.0014f}, seam, Mat4{},
                   InstanceKind::Normal);
        }
    }

    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    const unsigned int triggerColor = triggerAccent ? triggerAccent : DARK;
    {
        const LoftRing shoe[] = {{-7.0f, 44.4f, 29.0f, 6.6f, 1.5f, 1.5f},  {-11.5f, 44.2f, 31.6f, 6.6f, 1.5f, 1.5f},
                                 {-15.0f, 44.2f, 34.6f, 6.6f, 1.5f, 1.5f},
                                 {-20.0f, 45.8f, 36.8f, 6.6f, 1.5f, 1.5f}, {-25.0f, 49.8f, 41.2f, 6.6f, 1.5f, 1.5f},
                                 {-28.0f, 51.6f, 45.0f, 6.6f, 1.5f, 1.5f}, {-29.8f, 50.4f, 48.0f, 6.0f, 1.0f, 1.0f}};
        loftY(b, shoe, triggerColor, InstanceKind::WeaponSteel);
        const LoftRing blade[] = {{-17.0f, 45.8f, 42.0f, 2.6f, 0.6f, 0.0f}, {-21.0f, 47.6f, 43.0f, 2.6f, 0.6f, 0.0f},
                                  {-25.5f, 51.4f, 46.0f, 2.6f, 0.6f, 0.0f}, {-27.6f, 52.4f, 48.0f, 2.6f, 0.6f, 0.0f}};
        loftY(b, blade, triggerAccent ? (t.model(Slot::Trigger) == "match_trigger" ? 0xE84B3Cu : triggerAccent) : 0x2C3036u,
              InstanceKind::WeaponSteel);
    }
    if (triggerAccent) {
        b.cylinderX({-0.0142f, -0.0018f, 0.0420f}, 0.0068f, 0.0030f, triggerAccent);
    }

    // --- 5) Flush magazine (moves exactly along GRIP_ANGLE) ----------------
    const float drop = pose.magDrop;
    const Vec3 magOffset =
        Vec3{0.0f, -0.150f * std::cos(GRIP_ANGLE) * drop, -0.150f * std::sin(GRIP_ANGLE) * drop};
    const std::string& magazine = t.model(Slot::Magazine);
    const std::size_t beforeMag = model.parts.size();
    if (drop > 0.01f) {
        b.steel(Vec3{0.0f, -0.056f, -0.0150f} + magOffset, {0.0215f, 0.088f, 0.0365f}, DARK, gripTilt);
    }
    if (magazine == "drum") {
        b.polymer(Vec3{0.0f, -0.106f, -0.0275f} + magOffset, {0.0235f, 0.040f, 0.0365f}, DARK, gripTilt);
        const Vec3 m = Vec3{0.0f, -0.152f, -0.0365f} + magOffset;
        b.cylinderZ(m, 0.090f, 0.048f, DARK);
        b.cylinderZ(m, 0.093f, 0.008f, STEEL);                                                     // center reinforcement ring
        b.cylinderZ(m + Vec3{0.0f, 0.0f, 0.025f}, 0.062f, 0.005f, STEEL);                          // front plate
        b.cylinderZ(m + Vec3{0.0f, 0.0f, 0.028f}, 0.024f, 0.004f, DARK);                           // front hub
        b.cylinderZ(m + Vec3{0.0f, 0.0f, -0.025f}, 0.062f, 0.005f, STEEL);                         // rear cover plate
        b.cylinderZ(m + Vec3{0.0f, 0.0f, -0.0285f}, 0.028f, 0.005f, DARK);                         // rear winder boss
        b.cylinderZ(m + Vec3{0.0f, 0.0f, -0.031f}, 0.014f, 0.004f, PIN, InstanceKind::WeaponBare); // winding key
    } else if (magazine == "mag_compact") {
        b.polymer(Vec3{0.0f, -0.0950f, -0.0222f} + magOffset, {0.0255f, 0.0050f, 0.0410f}, RUBBER);
        b.steel(Vec3{0.0f, -0.0982f, -0.0222f} + magOffset, {0.0195f, 0.0030f, 0.0320f}, 0xC83A28);
    } else if (magazine == "mag_fast") {
        // Standard 17-round magazine with flared fast-reload bumper & sculpted accent Ranger pull loop
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        b.polymer(Vec3{0.0f, -0.0945f, -0.0220f} + magOffset, {0.0230f, 0.0060f, 0.0385f}, 0x141619);
        const Vec3 bp = Vec3{0.0f, -0.1015f, -0.0230f} + magOffset;
        b.polymer(bp, {0.0325f, 0.0115f, 0.0520f}, RUBBER);
        b.polymer(bp + Vec3{0.0f, -0.0100f, 0.0110f}, {0.0170f, 0.0130f, 0.0050f}, LOOP_ACCENT);
        b.polymer(bp + Vec3{0.0f, -0.0100f, -0.0110f}, {0.0170f, 0.0130f, 0.0050f}, LOOP_ACCENT);
        b.polymer(bp + Vec3{0.0f, -0.0170f, 0.0f}, {0.0190f, 0.0052f, 0.0280f}, LOOP_ACCENT);
    } else if (!magazine.empty()) {
        // 33-round Glock stick magazine along GRIP_ANGLE + +2 baseplate
        b.polymer(Vec3{0.0f, -0.116f, -0.0305f} + magOffset, {0.0235f, 0.060f, 0.0375f}, DARK, gripTilt);
        b.polymer(Vec3{0.0f, -0.146f, -0.0410f} + magOffset, {0.0282f, 0.009f, 0.0450f}, 0x1B1D22, gripTilt);
    } else {
        b.setBasis(translation(magOffset));
        const LoftRing base[] = {{-93.0f, -3.0f, -41.0f, 23.0f, 4.0f, 4.0f},  {-95.8f, -3.0f, -41.0f, 23.0f, 4.0f, 4.0f},
                                 {-96.4f, -2.4f, -41.6f, 28.0f, 4.0f, 4.0f},  {-99.0f, -2.4f, -42.9f, 28.0f, 4.0f, 4.0f},
                                 {-101.6f, -3.4f, -43.0f, 28.0f, 4.0f, 4.0f}, {-102.8f, -6.0f, -41.6f, 27.0f, 4.0f, 4.0f}};
        loftY(b, base, 0x1B1D22);
        b.resetBasis();
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);

    // --- 6) Barrel (default: ~1.5 mm flush muzzle) ---------------------------
    const std::string& barrel = t.model(Slot::Barrel);
    const std::string& muzzle = t.model(Slot::Muzzle);
    float barrelEnd = pistol_parts::BARREL_START;
    if (barrel == "barrel_long") {
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.018f}, 0.0142f, 0.040f, 0x262930);
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.036f}, 0.0154f, 0.007f, DARK);
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.039f}, 0.0102f, 0.003f, seam, InstanceKind::Normal);
        barrelEnd += 0.038f;
    } else if (barrel == "barrel_carbon") {
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.008f}, 0.0142f, 0.018f, 0x22252A);
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.015f}, 0.0152f, 0.004f, PIN,
                    InstanceKind::WeaponBare);
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.017f}, 0.0102f, 0.003f, seam, InstanceKind::Normal);
        barrelEnd += 0.016f;
    } else if (barrel == "barrel_heavy") {
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.014f}, 0.0180f, 0.032f, STEEL);
        b.part({0.0f, pistol_parts::BARREL_Y + 0.0092f, pistol_parts::BARREL_START + 0.019f}, {0.0058f, 0.0020f, 0.009f}, seam,
               Mat4{}, InstanceKind::Normal);
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.030f}, 0.0102f, 0.003f, seam, InstanceKind::Normal);
        barrelEnd += 0.029f;
    } else if (!muzzle.empty() && !carbine) {
        // Short threaded barrel protrusion so suppressor/compensator sits cleanly on barrel
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.004f}, 0.0142f, 0.014f, 0x262930);
        barrelEnd += 0.008f;
    } else {
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START - 0.0005f}, 0.0138f, 0.0045f, 0x23262C);
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, pistol_parts::BARREL_START + 0.0015f}, 0.0100f, 0.0025f, seam, InstanceKind::Normal);
    }

    // --- 7) Carbine kit (CAA Micro Roni / MCK compact tactical PDW chassis) --
    float railY = 0.0322f, sightZ = -0.0286f, frontSightZ = 0.1402f;
    const float FOREGRIP_ANGLE = -0.25f; // ~14.3 deg forward-canted MCK spare-mag foregrip
    const Mat4 foregripTilt = rotationX(FOREGRIP_ANGLE);
    const float chargeZ = 0.018f - 0.034f * pose.chargingHandle;
    if (carbine) {
        const unsigned int carbineMain = camoed ? frame : 0x25282E;
        const unsigned int carbineAccent = camoed ? b.tone(frame, 0.80f) : 0x1C1E23;
        const unsigned int carbineLight = camoed ? b.tone(frame, 0.90f) : 0x2F333A;

        // 7a) Main upper PDW chassis cleanly enclosing the Glock slide & upper frame
        //     (leaves Glock trigger guard & pistol grip cleanly exposed below)
        b.polymer({0.0f, 0.0215f, 0.045f}, {0.0405f, 0.0390f, 0.222f}, carbineMain);
        // Rear locking heel behind Glock beavertail
        b.polymer({0.0f, 0.0010f, -0.058f}, {0.0365f, 0.0140f, 0.016f}, carbineAccent);
        // Sculpted upper tapered crown spine under full-length Picatinny rail
        b.polymer({0.0f, 0.0430f, 0.108f}, {0.0295f, 0.0068f, 0.344f}, carbineMain);
        // 45-deg chamfered upper shoulders along receiver & shroud
        for (float side : {-1.0f, 1.0f}) {
            b.polymer({side * 0.0168f, 0.0402f, 0.108f}, {0.0072f, 0.0072f, 0.336f}, carbineLight,
                      rotationZ(side * 0.25f * PI), Shape::Box);
            // Recessed contour side relief panels & structural ribs on mid chassis
            b.polymer({side * 0.0205f, 0.0125f, 0.034f}, {0.0016f, 0.0130f, 0.140f}, carbineAccent, Mat4{}, Shape::Box);
            b.polymer({side * 0.0209f, 0.0225f, 0.118f}, {0.0014f, 0.0055f, 0.046f}, carbineLight, Mat4{}, Shape::Box);
        }
        // Chassis takedown pins (bare steel bushings across upper housing, cleanly proud of side relief panels)
        for (float pinZ : {-0.054f, 0.098f, 0.144f}) {
            b.cylinderX({0.0f, 0.012f, pinZ}, 0.0054f, 0.0434f, seam, InstanceKind::Normal);
            b.cylinderX({0.0f, 0.012f, pinZ}, 0.0036f, 0.0444f, PIN, InstanceKind::WeaponBare);
        }
        // Left-side full-auto / semi fire-selector switch on rear carbine receiver
        b.cylinderX({-0.0206f, 0.012f, -0.044f}, 0.0062f, 0.0030f, DARK);
        b.steel({-0.0222f, 0.012f, -0.041f}, {0.0020f, 0.0026f, 0.0072f}, DARK, rotationX(-0.32f));
        b.part({-0.0208f, 0.0165f, -0.044f}, {0.0014f, 0.0018f, 0.0018f}, 0xC83A28, Mat4{}, InstanceKind::Normal);

        // Right-side (+X) contoured ejection port window aligned with Glock port
        b.steel({0.0206f, 0.0250f, 0.068f}, {0.0018f, 0.0175f, 0.048f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0212f, 0.0250f, 0.068f}, {0.0014f, 0.0135f, 0.042f}, seam, Mat4{}, InstanceKind::Normal);
        b.steel({0.0218f, 0.0250f, 0.070f - 0.022f * pose.bolt}, {0.0010f, 0.0095f, 0.024f}, 0x2D3138, Mat4{},
                Shape::Box);
        model.ejectionPort = {0.024f, 0.025f, 0.068f};

        // Ambidextrous MCK forward twin-wing charging handle in upper guide tracks
        for (float side : {-1.0f, 1.0f}) {
            b.part({side * 0.0205f, 0.0320f, 0.004f}, {0.0014f, 0.0058f, 0.064f}, seam, Mat4{}, InstanceKind::Normal);
            b.steel({side * 0.0240f, 0.0320f, chargeZ}, {0.0095f, 0.0054f, 0.012f}, DARK);
            b.polymer({side * 0.0290f, 0.0320f, chargeZ - 0.004f}, {0.0090f, 0.0072f, 0.016f}, carbineAccent,
                      rotationY(side * 0.28f));
        }

        // 7b) Lower front chassis transition & vented angular barrel shroud
        // Smooth angled step-down ahead of the Glock trigger guard (clear of Z=0.074)
        b.polymer({0.0f, -0.0055f, 0.121f}, {0.0365f, 0.0185f, 0.066f}, carbineMain);
        b.wedge({0.0f, -0.0055f, 0.083f}, {0.0362f, 0.0180f, 0.012f}, carbineMain, rotationY(PI),
                InstanceKind::WeaponPolymer);
        // Main angular octagonal front barrel shroud (1 mm slimmer per side than rear upper)
        b.polymer({0.0f, 0.0125f, 0.218f}, {0.0385f, 0.0560f, 0.136f}, carbineMain);
        // Tapered lower belly keel running under front shroud
        b.polymer({0.0f, -0.0175f, 0.183f}, {0.0265f, 0.0080f, 0.178f}, carbineAccent);
        // Lower 45-deg front shroud chamfers
        for (float side : {-1.0f, 1.0f}) {
            b.polymer({side * 0.0155f, -0.0145f, 0.215f}, {0.0070f, 0.0070f, 0.126f}, carbineAccent,
                      rotationZ(side * 0.25f * PI), Shape::Box);
        }
        // Aggressive angular MCK front snout bevels (chin + upper forehead taper)
        b.wedge({0.0f, -0.0070f, 0.281f}, {0.0345f, 0.0230f, 0.018f}, carbineMain, rotationX(PI),
                InstanceKind::WeaponPolymer);
        b.polymer({0.0f, 0.0210f, 0.285f}, {0.0355f, 0.0360f, 0.014f}, carbineAccent);
        b.wedge({0.0f, 0.0410f, 0.286f}, {0.0265f, 0.0075f, 0.012f}, carbineMain, rotationY(PI),
                InstanceKind::WeaponPolymer);

        // 4 crisp angled cooling vents on left & right sides of front barrel shroud
        for (int i = 0; i < 4; ++i) {
            const float vz = 0.170f + 0.0245f * static_cast<float>(i);
            for (float side : {-1.0f, 1.0f}) {
                b.steel({side * 0.0194f, 0.0245f, vz}, {0.0014f, 0.0145f, 0.0135f}, DARK, rotationX(0.32f), Shape::Box);
                b.part({side * 0.0198f, 0.0245f, vz}, {0.0010f, 0.0105f, 0.0085f}, seam, rotationX(0.32f),
                       InstanceKind::Normal);
            }
        }

        // Side accessory Picatinny mini-rails & ergonomic thumb-rest ledges on front shroud
        for (float side : {-1.0f, 1.0f}) {
            // Tactical side Picatinny mini-rail (docked into front shroud)
            b.steel({side * 0.0210f, 0.0060f, 0.244f}, {0.0046f, 0.0115f, 0.056f}, DARK);
            for (int r = 0; r < 4; ++r) {
                b.steel({side * 0.0232f, 0.0060f, 0.223f + 0.0135f * static_cast<float>(r)},
                        {0.0018f, 0.0095f, 0.0062f}, 0x2B2F36, Mat4{}, Shape::Box);
            }
            // Angled MCK ergonomic thumb-rest ledge directly above the front foregrip
            b.polymer({side * 0.0212f, -0.0065f, 0.184f}, {0.0068f, 0.0055f, 0.044f}, carbineAccent,
                      rotationZ(side * -0.22f));
        }

        // Recessed angular muzzle opening & internal shroud flash bezel
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, 0.289f}, 0.0315f, 0.015f, DARK);
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, 0.2955f}, 0.0235f, 0.004f, seam, InstanceKind::Normal);
        float extraBarrel = 0.0f;
        unsigned int extBarrelColor = STEEL;
        if (barrel == "barrel_long") {
            extraBarrel = 0.028f;
            extBarrelColor = 0x262930;
        } else if (barrel == "barrel_heavy") {
            extraBarrel = 0.018f;
            extBarrelColor = STEEL;
        } else if (barrel == "barrel_carbon") {
            extraBarrel = 0.012f;
            extBarrelColor = 0x22252A;
        }
        const float barrelTipLen = 0.020f + extraBarrel;
        const float barrelDiam = barrel == "barrel_heavy" ? 0.0185f : 0.0155f;
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y, 0.288f + 0.5f * barrelTipLen}, barrelDiam, barrelTipLen,
                    extBarrelColor);
        barrelEnd = 0.288f + barrelTipLen;
        if (barrel == "barrel_carbon") {
            b.cylinderZ({0.0f, pistol_parts::BARREL_Y, barrelEnd - 0.004f}, barrelDiam + 0.0014f, 0.004f, PIN,
                        InstanceKind::WeaponBare);
        }
        if (muzzle.empty()) {
            b.cylinderZ({0.0f, pistol_parts::BARREL_Y, barrelEnd + 0.0008f}, 0.0102f, 0.0025f, seam,
                        InstanceKind::Normal);
        }

        // 7c) Integrated ergonomic angled foregrip / spare-magazine holder (signature MCK)
        b.polymer({0.0f, -0.050f, 0.160f}, {0.0335f, 0.076f, 0.043f}, carbineMain, foregripTilt);
        // Textured side grip panels + horizontal grip ribs on foregrip
        b.polymer({0.0f, -0.050f, 0.160f}, {0.0352f, 0.050f, 0.026f}, carbineAccent, foregripTilt);
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            b.part({0.0f, -0.034f - 0.0105f * f, 0.156f + 0.0027f * f}, {0.0358f, 0.0016f, 0.022f}, seam, foregripTilt,
                   InstanceKind::Normal);
        }
        // Subtle front finger grooves & lower handstop lip on foregrip front face
        b.cylinderX({0.0f, -0.044f, 0.180f}, 0.0075f, 0.028f, carbineMain, InstanceKind::WeaponPolymer);
        b.cylinderX({0.0f, -0.064f, 0.185f}, 0.0075f, 0.028f, carbineMain, InstanceKind::WeaponPolymer);
        b.polymer({0.0f, -0.079f, 0.189f}, {0.028f, 0.012f, 0.013f}, carbineAccent, rotationX(0.32f));
        // Flared bottom spare-magwell collar + seated spare Glock magazine baseplate
        b.polymer({0.0f, -0.084f, 0.169f}, {0.0365f, 0.010f, 0.047f}, carbineAccent, foregripTilt);
        b.polymer({0.0f, -0.091f, 0.171f}, {0.0280f, 0.009f, 0.044f}, 0x181A1E, foregripTilt);
        // Left-side spare-magazine release button
        b.steel({-0.0172f, -0.030f, 0.155f}, {0.0032f, 0.0085f, 0.0085f}, DARK, foregripTilt);
        // Smooth reinforcing web between foregrip upper rear and front chassis
        b.strut({0.0f, -0.032f, 0.136f}, {0.0f, -0.012f, 0.104f}, 0.022f, 0.011f, carbineMain,
                InstanceKind::WeaponPolymer);

        // 7d) Full-length crisp anodized aluminum Picatinny top rail
        b.steel({0.0f, 0.0480f, 0.109f}, {0.0212f, 0.0056f, 0.346f}, DARK);
        for (float z = -0.058f; z <= 0.277f; z += 0.0125f) {
            b.steel({0.0f, 0.0514f, z}, {0.0196f, 0.0026f, 0.0062f}, 0x2B2F36, Mat4{}, Shape::Box);
        }
        railY = 0.0522f;
        sightZ = -0.050f;
        frontSightZ = 0.266f;

        // 7e) Sleek side-folding PDW stabilizer brace / stock (zero clipping)
        if (pose.stockVisible) {
            // Rear end-plate cap & side-folding hinge block
            b.polymer({0.0f, 0.0215f, -0.072f}, {0.0375f, 0.0365f, 0.016f}, carbineAccent);
            b.steel({0.0f, 0.0215f, -0.083f}, {0.0320f, 0.0320f, 0.014f}, DARK);
            // Right-side (+X) vertical folding hinge knuckle & bare steel pin + left release button
            b.cylinderY({0.0165f, 0.0215f, -0.086f}, 0.0115f, 0.033f, STEEL);
            b.cylinderY({0.0165f, 0.0215f, -0.086f}, 0.0052f, 0.036f, PIN, InstanceKind::WeaponBare);
            b.steel({-0.0165f, 0.0215f, -0.083f}, {0.0044f, 0.012f, 0.009f}, PIN);

            // Open triangular PDW skeleton arm (upper cheek beam + diagonal lower strut + rear spine)
            b.strut({0.0f, 0.028f, -0.084f}, {0.0f, 0.022f, -0.242f}, 0.021f, 0.0145f, carbineMain,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.035f, -0.100f}, {0.0f, 0.030f, -0.232f}, 0.0155f, 0.0050f, carbineAccent,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.008f, -0.084f}, {0.0f, -0.058f, -0.242f}, 0.017f, 0.011f, carbineMain,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.023f, -0.178f}, {0.0f, -0.048f, -0.228f}, 0.014f, 0.0085f, carbineAccent,
                    InstanceKind::WeaponPolymer);
            b.strut({0.0f, 0.022f, -0.240f}, {0.0f, -0.058f, -0.244f}, 0.024f, 0.014f, carbineMain,
                    InstanceKind::WeaponPolymer);
            // Bare metal QD sling socket bushing in upper rear corner
            b.cylinderX({0.0f, 0.008f, -0.232f}, 0.0092f, 0.0256f, PIN, InstanceKind::WeaponBare);
            b.cylinderX({0.0f, 0.008f, -0.232f}, 0.0048f, 0.0262f, BLACK, InstanceKind::Normal);

            // Ergonomic ribbed rubber buttpad
            const Mat4 padTilt = rotationX(0.06f);
            const bool enhancedStock = t.model(Slot::Stock) == "shoulder_stock";
            const float padThick = enhancedStock ? 0.022f : 0.015f;
            const Vec3 padCenter{0.0f, -0.018f, -0.250f};
            b.polymer(padCenter, {0.030f, 0.096f, padThick}, RUBBER, padTilt);
            for (int i = 0; i < 5; ++i) {
                const float dy = -0.036f + 0.018f * static_cast<float>(i);
                const Vec3 ribPos = padCenter + transformDirection(padTilt, {0.0f, dy, -0.5f * padThick - 0.0010f});
                b.polymer(ribPos, {0.026f, 0.0052f, 0.0040f}, BLACK, padTilt, Shape::Box);
            }
            if (enhancedStock) {
                // Adjustable tactical cheek riser when shoulder_stock is combined with carbine_kit
                b.polymer({0.0f, 0.037f, -0.172f}, {0.0255f, 0.015f, 0.094f}, carbineAccent);
                b.cylinderX({0.0f, 0.034f, -0.145f}, 0.0048f, 0.0272f, PIN, InstanceKind::WeaponBare);
                b.cylinderX({0.0f, 0.034f, -0.198f}, 0.0048f, 0.0272f, PIN, InstanceKind::WeaponBare);
            }
        }
    }
    // (Room reserved here for additional conversion kits such as conv_g17_race)

    // --- 7b) Competition Race-Gun rail-mounted compensator ------------------
    if (raceGun) {
        // Sleek under-rail mount bracket bridging frame rail forward cleanly
        b.steel({0.0f, -0.0045f, 0.132f}, {0.0270f, 0.0125f, 0.042f}, DARK);
        if (muzzle.empty()) {
            // Rail-mounted sculpted twin-chamber race compensator extending forward from barrel
            const float compStart = std::max(barrelEnd - 0.002f, pistol_parts::BARREL_START - 0.001f);
            const float compLen = 0.042f;
            const float compZ = compStart + 0.5f * compLen;
            b.steel({0.0f, 0.0145f, compZ}, {0.0258f, 0.0315f, compLen}, DARK);
            b.steel({0.0f, 0.0285f, compZ}, {0.0212f, 0.0055f, compLen - 0.002f}, STEEL);
            // Twin upward anti-flip gas ports + side vent slots
            for (float pz : {compStart + 0.013f, compStart + 0.029f}) {
                b.part({0.0f, 0.0314f, pz}, {0.0125f, 0.0022f, 0.0085f}, seam, Mat4{}, InstanceKind::Normal);
                b.part({0.0f, 0.0195f, pz}, {0.0268f, 0.0085f, 0.0075f}, seam, Mat4{}, InstanceKind::Normal);
            }
            // Angled lower frame-weight nose under compensator
            b.wedge({0.0f, -0.0015f, compZ - 0.002f}, {0.0246f, 0.0105f, compLen - 0.004f}, STEEL, rotationX(PI));
            b.cylinderZ({0.0f, pistol_parts::BARREL_Y, compStart + compLen + 0.001f}, 0.0105f, 0.003f, seam,
                        InstanceKind::Normal);
            barrelEnd = compStart + compLen;
        }
    }

    // --- 8) Muzzle (2 mm thread overlap -> 0 gap!) ----------------------------
    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, pistol_parts::BARREL_Y, barrelEnd - 0.002f}, scale));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        model.muzzle = {0.0f, pistol_parts::BARREL_Y, barrelEnd + 0.004f};
    }

    // --- 9) Shoulder stock (base pistol adapter in lower backstrap) ----------
    if (!carbine && t.model(Slot::Stock) == "shoulder_stock" && pose.stockVisible) {
        b.steel({0.0f, -0.068f, -0.052f}, {0.024f, 0.026f, 0.024f}, DARK);
        b.cylinderZ({0.011f, -0.068f, -0.148f}, 0.0075f, 0.190f, STEEL);
        b.cylinderZ({-0.011f, -0.068f, -0.148f}, 0.0075f, 0.190f, STEEL);
        b.polymer({0.0f, -0.072f, -0.244f}, {0.034f, 0.088f, 0.020f}, RUBBER);
    }

    // --- 10) Optic (MOS / MCK rail) or iron sights ---------------------------
    const std::string& optic = t.model(Slot::Optic);
    if (slideMoves) b.setBasis(slideOffset);
    if (optic.empty()) {
        if (carbine) {
            // Crisp low-profile MCK flip-up BUIS iron sights on full-length top rail
            b.steel({0.0f, railY + 0.0022f, sightZ}, {0.0225f, 0.0062f, 0.022f}, DARK);
            b.cylinderX({0.0f, railY + 0.0026f, sightZ - 0.005f}, 0.0052f, 0.0245f, PIN, InstanceKind::WeaponBare);
            b.steel({-0.0078f, railY + 0.0112f, sightZ + 0.003f}, {0.0040f, 0.0135f, 0.0085f}, DARK, Mat4{}, Shape::Box);
            b.steel({0.0078f, railY + 0.0112f, sightZ + 0.003f}, {0.0040f, 0.0135f, 0.0085f}, DARK, Mat4{}, Shape::Box);
            b.part({-0.0078f, railY + 0.0132f, sightZ - 0.0016f}, {0.0018f, 0.0018f, 0.0012f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
            b.part({0.0078f, railY + 0.0132f, sightZ - 0.0016f}, {0.0018f, 0.0018f, 0.0012f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
            // Front flip-up sight with angled protective wings & green tritium post
            b.steel({0.0f, railY + 0.0022f, frontSightZ}, {0.0225f, 0.0062f, 0.022f}, DARK);
            b.cylinderX({0.0f, railY + 0.0026f, frontSightZ + 0.005f}, 0.0052f, 0.0245f, PIN, InstanceKind::WeaponBare);
            b.steel({-0.0075f, railY + 0.0105f, frontSightZ - 0.002f}, {0.0030f, 0.0125f, 0.0068f}, DARK,
                    rotationZ(-0.12f), Shape::Box);
            b.steel({0.0075f, railY + 0.0105f, frontSightZ - 0.002f}, {0.0030f, 0.0125f, 0.0068f}, DARK,
                    rotationZ(0.12f), Shape::Box);
            b.steel({0.0f, railY + 0.0100f, frontSightZ - 0.002f}, {0.0026f, 0.0115f, 0.0048f}, DARK, Mat4{}, Shape::Box);
            b.part({0.0f, railY + 0.0145f, frontSightZ - 0.0048f}, {0.0022f, 0.0022f, 0.0015f}, 0x52FF84, Mat4{},
                   InstanceKind::Emissive);
            model.sightHeight = railY + 0.0145f;
        } else {
            b.steel({0.0f, railY - 0.0002f, sightZ}, {0.0185f, 0.0026f, 0.0075f}, DARK, Mat4{}, Shape::Box);
            b.steel({-0.0062f, railY + 0.0022f, sightZ}, {0.0052f, 0.0052f, 0.0068f}, DARK, Mat4{}, Shape::Bevel);
            b.steel({0.0062f, railY + 0.0022f, sightZ}, {0.0052f, 0.0052f, 0.0068f}, DARK, Mat4{}, Shape::Bevel);
            // White U-outline on rear face of rear sight
            b.part({-0.0052f, railY + 0.0028f, sightZ - 0.0035f}, {0.0014f, 0.0032f, 0.0009f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
            b.part({0.0052f, railY + 0.0028f, sightZ - 0.0035f}, {0.0014f, 0.0032f, 0.0009f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
            b.part({0.0f, railY + 0.0013f, sightZ - 0.0035f}, {0.0118f, 0.0011f, 0.0009f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
            // Low Glock front sight with front ramp & white dot
            b.steel({0.0f, railY + 0.0014f, frontSightZ}, {0.0036f, 0.0060f, 0.0066f}, DARK, Mat4{}, Shape::Box);
            b.wedge({0.0f, railY + 0.0014f, frontSightZ + 0.0044f}, {0.0035f, 0.0058f, 0.0030f}, DARK, rotationY(PI));
            b.part({0.0f, railY + 0.0031f, frontSightZ - 0.0035f}, {0.0020f, 0.0020f, 0.0010f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
            model.sightHeight = railY + 0.0032f;
        }
        b.resetBasis();
    } else {
        if (!carbine) {
            b.steel({0.0f, 0.0320f, pistol_parts::OPTIC.z - 0.002f}, {0.0235f, 0.0024f, 0.042f}, DARK, Mat4{},
                    Shape::Box);
        }
        const float opticScale =
            (optic == "red_dot_mini" || optic == "optic_micro" || !carbine) ? 1.0f : 0.92f;
        b.setBasis((slideMoves ? slideOffset : Mat4{}) *
                   offsetBox(M4_OPTIC, {0.0f, railY, carbine ? 0.042f : pistol_parts::OPTIC.z}, opticScale));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 11) Ammo tag, side rail, charm --------------------------------------
    if (t.has(Slot::Ammo)) {
        const Vec3 tagPos = carbine ? Vec3{-0.0206f, 0.018f, 0.078f} : pistol_parts::AMMO_TAG;
        b.setBasis(offsetBox(M4_AMMO_TAG, tagPos, carbine ? 0.78f : scale));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (carbine) {
        // Mount directly onto the MCK left-side Picatinny accessory mini-rail
        b.setBasis(offsetBox(M4_SIDE, {-0.034f, 0.0060f, 0.244f}, 0.85f));
        model.sideRail = b.point(drawSideRail(b, side));
        b.resetBasis();
    } else {
        if (model.hasSideRail) {
            b.steel({0.0f, -0.0084f, 0.112f}, {0.0195f, 0.0065f, 0.034f}, DARK);
        }
        b.setBasis(offsetBox(M4_SIDE, pistol_parts::SIDE, 0.8f, rotationZ(-0.5f * PI)));
        model.sideRail = b.point(drawSideRail(b, side));
        b.resetBasis();
    }
    if (t.has(Slot::Charm)) {
        const Vec3 charmWall = carbine ? Vec3{-0.0205f, 0.022f, -0.048f} : pistol_parts::CHARM;
        const float charmScale = carbine ? 0.88f : 0.85f;
        drawCharmAt(b, charmWall, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt, charmScale);
    }

    // --- 12) Hands: PDW two-point grip (carbine) or two-handed Glock grip ----
    if (pose.hands) {
        const Mat4 pRot = gripTilt;
        if (carbine) {
            // Right hand firmly on Glock 17 grip (thumb over tang, forearm clear of stock)
            b.polymer({0.004f, -0.051f, -0.0150f}, {0.046f, 0.066f, 0.0600f}, GLOVE, pRot);
            b.polymer({0.026f, -0.049f, -0.0050f}, {0.007f, 0.048f, 0.024f}, KNUCKLE, pRot);
            b.polymer({-0.016f, -0.021f, -0.036f}, {0.015f, 0.016f, 0.036f}, GLOVE, rotationY(0.22f));
            drawPlayerForearm(b, {0.054f, -0.138f, -0.190f}, rotationY(-0.28f) * rotationX(-0.46f), 0.32f, 0.060f,
                              false);

            // Left hand properly gripping the MCK integrated front angled foregrip / spare-mag holder
            const float handDrop = pose.handDrop >= 0.0f ? pose.handDrop : drop;
            Vec3 lHand{-0.005f, -0.053f, 0.160f};
            if (handDrop > 0.001f) {
                const Vec3 onMag = Vec3{-0.010f, -0.095f, -0.036f} + magOffset;
                lHand = lerp(lHand, onMag, std::clamp(handDrop, 0.0f, 1.0f));
            }
            if (pose.handCharging > 0.0f) {
                const Vec3 onCharge{-0.032f, 0.032f, chargeZ - 0.004f};
                lHand = lerp(lHand, onCharge, pose.handCharging);
            }
            const Mat4 lHandRot = foregripTilt;
            b.polymer(lHand, {0.050f, 0.056f, 0.056f}, GLOVE, lHandRot);
            b.polymer(lHand + Vec3{-0.025f, 0.002f, 0.007f}, {0.008f, 0.038f, 0.026f}, KNUCKLE, lHandRot);
            // Thumb resting forward along the left shroud thumb-rest ledge
            b.polymer(lHand + Vec3{-0.019f, 0.034f, 0.014f}, {0.016f, 0.016f, 0.044f}, GLOVE, rotationX(0.18f));

            // Seamless left forearm aimed straight into the left wrist cuff
            const Vec3 lWrist = lHand + Vec3{-0.018f, -0.012f, -0.016f};
            const Vec3 lElbow = lHand + Vec3{-0.128f, -0.150f, -0.225f};
            const Vec3 fDir = normalized(lWrist - lElbow);
            const Vec3 fRight = normalized(cross({0.0f, 1.0f, 0.0f}, fDir));
            const Vec3 fUp = cross(fDir, fRight);
            Mat4 fRot{};
            fRot.m[0] = fRight.x; fRot.m[1] = fRight.y; fRot.m[2] = fRight.z;
            fRot.m[4] = fUp.x;    fRot.m[5] = fUp.y;    fRot.m[6] = fUp.z;
            fRot.m[8] = fDir.x;   fRot.m[9] = fDir.y;   fRot.m[10] = fDir.z;
            drawPlayerForearm(b, lWrist - fDir * 0.148f, fRot, 0.34f, 0.060f, true);
        } else {
            b.polymer({0.004f, -0.051f, -0.0150f}, {0.046f, 0.066f, 0.0600f}, GLOVE, pRot);
            b.polymer({0.026f, -0.049f, -0.0050f}, {0.007f, 0.048f, 0.024f}, KNUCKLE, pRot);
            const float handDrop = pose.handDrop >= 0.0f ? pose.handDrop : drop;
            Vec3 handOff = Vec3{0.010f, -0.142f * std::cos(GRIP_ANGLE), -0.142f * std::sin(GRIP_ANGLE)} * handDrop;
            if (pose.handCharging > 0.0f) {
                const Vec3 onSlide = Vec3{0.020f, 0.098f, -0.024f - slideStroke};
                handOff = lerp(handOff, onSlide, pose.handCharging);
            }
            b.polymer(Vec3{-0.026f, -0.054f, 0.0060f} + handOff, {0.030f, 0.062f, 0.058f}, GLOVE, pRot);
            b.polymer(Vec3{-0.041f, -0.052f, 0.0140f} + handOff, {0.006f, 0.044f, 0.024f}, KNUCKLE, pRot);
            const Vec3 left =
                Vec3{-0.020f, -0.060f, -0.008f} + Vec3{0.02f, -0.095f, -0.042f} * drop + handOff;
            drawPlayerForearm(b, left + Vec3{-0.060f, -0.080f, -0.180f}, rotationY(0.35f) * rotationX(-0.45f), 0.32f,
                              0.058f, true);
            drawPlayerForearm(b, {0.060f, -0.135f, -0.195f}, rotationY(-0.32f) * rotationX(-0.45f), 0.32f, 0.058f,
                              false);
        }
    }
}

Vec3 slotAnchorPistol(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.056f, -0.004f};
    case Slot::Muzzle: return {0.0f, pistol_parts::BARREL_Y, 0.168f};
    case Slot::Barrel: return {0.0f, 0.038f, 0.132f};
    case Slot::Magazine: return {0.0f, -0.115f, -0.042f};
    case Slot::Ammo: return {-0.014f, 0.001f, 0.088f};
    case Slot::Stock: return {0.0f, -0.070f, -0.140f};
    case Slot::Grip: return {0.0f, -0.062f, -0.024f};
    case Slot::SideRail: return {0.0f, -0.024f, 0.112f};
    case Slot::Trigger: return {0.0f, -0.022f, 0.040f};
    case Slot::ConversionKit: return {0.0f, 0.042f, 0.056f};
    case Slot::Cosmetic: return {0.0f, 0.014f, 0.075f};
    case Slot::Charm: return pistol_parts::CHARM + Vec3{-0.014f, -0.010f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
