#include "client/weapons/builder.h"
#include "client/weapons/loft.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 26. M1911A1 (.45 ACP): traced from refs/weapons/m1911 (216 mm overall). Weapon space = reference grid
//     shifted by z +40 mm / y -29 mm, so bore and grip sit where the shared pistol hands expect them.
//     Round-top slide with fine rear serrations and recoil spring tunnel, bushing and spring plug,
//     spur hammer at rest, grip safety tang, round trigger guard, checkered brown grip panels.
// ---------------------------------------------------------------------------

namespace m1911_parts {
const float BARREL_Y = 0.0205f, BARREL_START = 0.1642f, SCALE = 0.70f;
const Vec3 OPTIC{0.0f, 0.0322f, 0.002f};
const Vec3 SIDE{0.0f, -0.0158f, 0.100f};
const Vec3 AMMO_TAG{-0.0111f, -0.0006f, 0.093f};
const Vec3 CHARM{-0.0112f, 0.0010f, 0.071f};

// Grip frame contour (pos = y, hi/lo = front/back edge z).
constexpr LoftRing GRIP[] = {
    {-9.0f, 33.0f, -29.0f, 22.4f, 2.0f, 8.0f},   {-14.0f, 32.6f, -30.0f, 22.4f, 3.0f, 8.0f},
    {-19.0f, 32.6f, -28.0f, 22.4f, 4.0f, 8.0f},  {-24.0f, 33.0f, -27.2f, 22.4f, 4.0f, 8.0f},
    {-29.0f, 33.0f, -27.8f, 22.4f, 4.0f, 8.0f},  {-33.5f, 31.0f, -29.6f, 22.4f, 5.0f, 8.0f},
    {-36.6f, 27.0f, -31.0f, 22.4f, 6.0f, 8.0f},  {-39.5f, 23.4f, -32.7f, 22.4f, 7.0f, 8.0f},
    {-43.0f, 20.6f, -34.4f, 22.4f, 7.0f, 8.0f},  {-44.0f, 20.0f, -32.4f, 22.4f, 7.0f, 8.0f},
    {-49.0f, 18.0f, -35.4f, 22.4f, 7.0f, 8.0f},  {-59.0f, 15.3f, -41.0f, 22.4f, 7.0f, 8.0f},
    {-69.0f, 12.6f, -45.7f, 22.4f, 7.0f, 8.0f},  {-79.0f, 9.6f, -49.4f, 22.4f, 7.0f, 8.0f},
    {-84.0f, 8.2f, -50.4f, 22.4f, 7.0f, 8.0f},   {-89.0f, 7.0f, -49.8f, 22.4f, 7.0f, 8.0f},
    {-91.0f, 6.4f, -48.2f, 22.4f, 7.0f, 8.0f},   {-95.4f, 5.2f, -8.0f, 22.0f, 4.0f, 4.0f},
};
// Same grip including the panels: base contour for tape and rubber sleeves.
constexpr LoftRing HOLD[] = {
    {-9.0f, 30.0f, -28.0f, 32.0f, 9.0f, 10.0f},  {-36.6f, 26.0f, -31.0f, 32.0f, 9.0f, 10.0f},
    {-43.0f, 20.6f, -33.4f, 32.0f, 9.0f, 10.0f}, {-59.0f, 15.3f, -41.0f, 32.0f, 9.0f, 10.0f},
    {-79.0f, 9.6f, -49.4f, 32.0f, 9.0f, 10.0f},  {-91.0f, 6.4f, -49.8f, 32.0f, 9.0f, 10.0f},
};
} // namespace m1911_parts

void buildM1911(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int frame = 0x43453F, slide = 0x4B4D47; // gray-green parkerizing
    const bool camoed = t.model(Slot::Cosmetic) == "camo";
    if (camoed) {
        frame = t.colorOf(Slot::Cosmetic, POLYMER);
        slide = darken(frame, 0.68f);
        b.applyCamo(frame, slide, t.pattern());
    }
    const unsigned int slideDark = camoed ? b.tone(slide, 0.84f) : 0x3E403B;
    const unsigned int control = 0x2F312F, controlLight = 0x3D403D, seam = 0x0B0C0E;
    const unsigned int panel = 0x47291C, panelCut = 0x2C1810;
    const float scale = m1911_parts::SCALE;
    constexpr InstanceKind STEEL_KIND = InstanceKind::WeaponSteel;

    // --- 1) Slide (recoils on shot) with the recoil spring tunnel ---------------
    const float slideStroke = 0.036f * pose.bolt;
    const Mat4 slideOffset = translation({0.0f, 0.0f, -slideStroke});
    const bool slideMoves = pose.bolt > 0.0f;
    if (slideMoves) {
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, 0.1120f}, 0.0142f, 0.1060f, 0x55585A, STEEL_KIND);
        b.steel({0.0f, 0.0225f, 0.0550f}, {0.0170f, 0.0140f, 0.0320f}, 0x55585A, Mat4{}, Shape::Box);
        b.setBasis(slideOffset);
    }
    {
        const LoftRing body[] = {{-27.0f, 20.0f, 6.2f, 22.8f, 8.0f, 0.0f},  {-24.5f, 25.0f, 6.2f, 23.2f, 11.0f, 0.0f},
                                 {-21.4f, 29.0f, 6.2f, 23.4f, 14.0f, 0.0f}, {-18.0f, 31.0f, 6.2f, 23.4f, 16.0f, 0.0f},
                                 {121.0f, 31.0f, 6.2f, 23.4f, 16.0f, 0.0f}, {128.0f, 31.0f, 7.4f, 23.4f, 16.0f, 0.0f},
                                 {134.0f, 31.0f, 10.2f, 23.4f, 16.0f, 0.0f}, {141.0f, 31.0f, 12.0f, 23.4f, 16.0f, 0.0f},
                                 {160.0f, 31.0f, 12.0f, 23.4f, 16.0f, 0.0f}, {161.4f, 30.2f, 12.6f, 22.2f, 15.0f, 0.0f}};
        loftZ(b, body, slide, STEEL_KIND);
        const LoftRing tunnel[] = {{119.0f, 14.0f, -5.2f, 17.4f, 0.0f, 13.0f}, {160.0f, 14.0f, -5.2f, 17.4f, 0.0f, 13.0f},
                                   {161.2f, 13.0f, -4.6f, 16.4f, 0.0f, 12.0f}};
        loftZ(b, tunnel, slide, STEEL_KIND);
    }
    // Firing pin stop plate
    b.steel({0.0f, 0.0130f, -0.0268f}, {0.0110f, 0.0110f, 0.0016f}, slideDark, Mat4{}, Shape::Box);
    // Fine vertical rear serrations
    for (int i = 0; i < 15; ++i) {
        b.part({0.0f, 0.0156f, -0.0092f + 0.00215f * static_cast<float>(i)}, {0.0238f, 0.0158f, 0.0009f}, 0x24261F, Mat4{},
               InstanceKind::Normal);
    }
    // Ejection port: opens up and to the right in steps that follow the round slide top, barrel hood inside
    struct PortStep { float x0, x1, y0, y1; };
    for (const PortStep& p : {PortStep{-4.2f, 4.1f, 26.0f, 31.2f}, PortStep{4.0f, 7.6f, 25.0f, 30.7f},
                              PortStep{7.5f, 10.1f, 21.0f, 29.4f}, PortStep{10.0f, 11.9f, 18.6f, 27.3f}}) {
        b.part({0.5f * (p.x0 + p.x1) * LOFT_MM, 0.5f * (p.y0 + p.y1) * LOFT_MM, 0.0560f},
               {(p.x1 - p.x0) * LOFT_MM, (p.y1 - p.y0) * LOFT_MM, 0.0330f}, seam, Mat4{}, InstanceKind::Normal);
    }
    for (const PortStep& p : {PortStep{-2.8f, 4.0f, 27.0f, 31.6f}, PortStep{3.9f, 7.4f, 26.0f, 31.1f},
                              PortStep{7.3f, 9.6f, 24.0f, 29.8f}}) {
        b.steel({0.5f * (p.x0 + p.x1) * LOFT_MM, 0.5f * (p.y0 + p.y1) * LOFT_MM, 0.0566f},
                {(p.x1 - p.x0) * LOFT_MM, (p.y1 - p.y0) * LOFT_MM, 0.0304f}, 0x6A6D6E, Mat4{}, Shape::Box);
    }
    b.steel({0.0115f, 0.0190f, 0.0280f}, {0.0012f, 0.0036f, 0.0220f}, slideDark, Mat4{}, Shape::Box); // extractor line
    // Barrel bushing with its lower tongue, recoil spring plug
    b.cylinderZ({0.0f, 0.0190f, 0.1622f}, 0.0212f, 0.0030f, slideDark, STEEL_KIND);
    b.steel({0.0f, 0.0080f, 0.1618f}, {0.0120f, 0.0080f, 0.0022f}, slideDark, Mat4{}, Shape::Box);
    b.cylinderZ({0.0f, 0.0010f, 0.1614f}, 0.0118f, 0.0040f, control, STEEL_KIND);
    b.cylinderZ({0.0f, 0.0010f, 0.1631f}, 0.0082f, 0.0014f, controlLight, STEEL_KIND);
    b.resetBasis();
    model.ejectionPort = {0.013f, 0.027f, 0.056f};

    // --- 2) Frame, dust cover without rail, grip safety tang ----------------------
    b.part({0.0f, 0.0060f, 0.0480f}, {0.0212f, 0.0030f, 0.1430f}, seam, Mat4{}, InstanceKind::Normal); // slide rail shadow
    {
        const LoftRing body[] = {{-26.4f, 5.0f, -8.0f, 20.6f, 0.0f, 2.0f}, {-23.0f, 5.6f, -12.0f, 22.4f, 0.0f, 2.0f},
                                 {33.0f, 5.6f, -12.0f, 22.4f, 0.0f, 2.0f}, {60.0f, 5.6f, -9.6f, 22.4f, 0.0f, 3.0f},
                                 {68.0f, 5.6f, -8.8f, 22.4f, 0.0f, 3.0f},  {80.0f, 5.6f, -7.3f, 22.4f, 0.0f, 4.0f},
                                 {121.0f, 5.6f, -7.3f, 22.4f, 0.0f, 4.0f}};
        loftZ(b, body, frame, STEEL_KIND);
        const LoftRing tang[] = {{-50.0f, -4.6f, -7.8f, 9.0f, 1.5f, 1.5f},   {-48.0f, -2.8f, -9.4f, 12.0f, 3.0f, 3.0f},
                                 {-43.0f, -1.4f, -10.4f, 14.6f, 3.0f, 3.0f}, {-37.0f, 0.2f, -11.4f, 16.6f, 3.0f, 3.0f},
                                 {-31.0f, 1.6f, -14.4f, 18.6f, 3.0f, 3.0f},  {-24.0f, 4.6f, -16.0f, 20.0f, 3.0f, 3.0f}};
        loftZ(b, tang, controlLight, STEEL_KIND);
    }
    loftY(b, m1911_parts::GRIP, frame, STEEL_KIND);
    // Ribbed arched mainspring housing and lanyard loop
    for (int i = 0; i < 9; ++i) {
        const LoftRing r = ringAt(m1911_parts::GRIP, -50.0f - 4.2f * static_cast<float>(i));
        b.part({0.0f, r.pos * LOFT_MM, (r.lo + 1.1f) * LOFT_MM}, {0.0100f, 0.0012f, 0.0030f}, control, Mat4{}, STEEL_KIND);
    }
    for (float side : {-1.0f, 1.0f}) b.steel({side * 0.0050f, -0.0930f, -0.0445f}, {0.0018f, 0.0066f, 0.0022f}, control);
    b.steel({0.0f, -0.0962f, -0.0445f}, {0.0118f, 0.0020f, 0.0022f}, control);

    // --- 3) Checkered grip panels with two screws each ------------------------------
    {
        const LoftRing plate[] = {{1.0f, 4.0f, -5.0f, 28.0f, 2.0f, 2.0f},       {-1.4f, 14.0f, -9.6f, 30.4f, 5.0f, 5.0f},
                                  {-4.6f, 22.4f, -11.0f, 31.4f, 7.0f, 7.0f},    {-40.0f, 11.6f, -24.8f, 32.0f, 7.0f, 7.0f},
                                  {-80.8f, -0.8f, -40.6f, 32.0f, 7.0f, 7.0f},   {-88.0f, -3.0f, -36.6f, 32.0f, 7.0f, 7.0f},
                                  {-93.4f, -4.6f, -14.0f, 31.0f, 4.0f, 4.0f}};
        loftY(b, plate, panel);
        constexpr LoftRing CHECKER[] = {{-7.0f, 16.6f, -6.6f, 32.2f, 0.0f, 0.0f}, {-40.0f, 6.6f, -19.6f, 32.2f, 0.0f, 0.0f},
                                        {-79.0f, -5.4f, -34.8f, 32.2f, 0.0f, 0.0f}, {-87.0f, -7.8f, -30.0f, 32.2f, 0.0f, 0.0f}};
        hatchY(b, CHECKER, 0.72f, 2.6f, 0.7f, 0.10f, panelCut);
        hatchY(b, CHECKER, 1.86f, 2.6f, 0.7f, 0.24f, panelCut);
        for (const Vec3 s : {Vec3{0.0f, -0.0108f, 0.0044f}, Vec3{0.0f, -0.0812f, -0.0212f}}) {
            b.cylinderX(s, 0.0094f, 0.0334f, panel, InstanceKind::WeaponPolymer);
            b.cylinderX(s, 0.0068f, 0.0342f, 0x55585A, InstanceKind::WeaponBare);
            b.part(s, {0.0348f, 0.0010f, 0.0060f}, seam, rotationX(0.7f), InstanceKind::Normal);
        }
    }

    // --- 4) Controls: thumb safety, plunger tube, slide stop, magazine catch, hammer --
    b.steel({-0.0116f, -0.0050f, -0.0215f}, {0.0026f, 0.0130f, 0.0170f}, control, rotationX(-0.35f));
    b.steel({-0.0145f, 0.0014f, -0.0160f}, {0.0060f, 0.0046f, 0.0086f}, controlLight, rotationX(-0.35f));
    b.cylinderX({0.0114f, -0.0010f, -0.0170f}, 0.0060f, 0.0020f, control, STEEL_KIND);
    b.cylinderZ({-0.0118f, 0.0030f, 0.0090f}, 0.0032f, 0.0300f, controlLight, STEEL_KIND);
    b.steel({-0.0122f, 0.0014f, 0.0440f}, {0.0026f, 0.0080f, 0.0300f}, control);
    b.steel({-0.0144f, 0.0018f, 0.0310f}, {0.0050f, 0.0066f, 0.0140f}, controlLight);
    for (int i = 0; i < 4; ++i) {
        b.part({-0.0168f, -0.0004f + 0.0015f * static_cast<float>(i), 0.0310f}, {0.0008f, 0.0005f, 0.0124f}, seam, Mat4{},
               InstanceKind::Normal);
    }
    b.cylinderX({0.0116f, 0.0000f, 0.0500f}, 0.0046f, 0.0024f, control, STEEL_KIND); // slide stop pin, right side
    b.cylinderX({-0.0115f, -0.0273f, 0.0240f}, 0.0080f, 0.0050f, control, STEEL_KIND);
    b.cylinderX({-0.0142f, -0.0273f, 0.0240f}, 0.0060f, 0.0010f, seam, InstanceKind::Normal);
    b.strut({0.0f, 0.0060f, -0.0230f}, {0.0f, 0.0236f, -0.0290f}, 0.0070f, 0.0070f, control, STEEL_KIND);
    b.strut({0.0f, 0.0236f, -0.0264f}, {0.0f, 0.0248f, -0.0394f}, 0.0082f, 0.0036f, control, STEEL_KIND);
    for (int i = 0; i < 4; ++i) {
        b.part({0.0f, 0.0263f, -0.0382f + 0.0021f * static_cast<float>(i)}, {0.0074f, 0.0010f, 0.0008f}, seam, Mat4{},
               InstanceKind::Normal);
    }

    // --- 5) Round trigger guard and short curved trigger -------------------------------
    {
        const LoftRing bar[] = {{22.0f, -29.0f, -37.0f, 13.4f, 0.0f, 2.0f},  {33.0f, -32.4f, -36.7f, 13.0f, 0.0f, 2.0f},
                                {42.0f, -33.2f, -36.6f, 13.0f, 1.0f, 2.0f},  {55.0f, -33.0f, -36.5f, 13.0f, 1.0f, 2.0f},
                                {59.5f, -31.8f, -35.6f, 13.0f, 1.0f, 2.0f},  {64.0f, -29.4f, -33.2f, 13.0f, 1.0f, 2.0f}};
        loftZ(b, bar, frame, STEEL_KIND);
        const LoftRing post[] = {{-7.0f, 81.0f, 57.0f, 18.0f, 0.0f, 0.0f},   {-9.6f, 75.0f, 62.0f, 15.0f, 1.0f, 1.0f},
                                 {-13.0f, 72.4f, 66.3f, 13.2f, 1.5f, 1.0f},  {-18.0f, 71.2f, 67.4f, 13.0f, 1.5f, 1.0f},
                                 {-22.4f, 70.4f, 67.0f, 13.0f, 1.5f, 1.0f},  {-27.0f, 68.6f, 65.0f, 13.0f, 1.5f, 1.0f},
                                 {-30.0f, 66.8f, 62.6f, 13.0f, 1.5f, 1.0f},  {-32.8f, 64.4f, 59.0f, 13.0f, 1.5f, 0.0f}};
        loftY(b, post, frame, STEEL_KIND);
    }
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    {
        const LoftRing shoe[] = {{-9.0f, 41.6f, 31.0f, 7.4f, 1.0f, 0.0f},  {-14.0f, 39.4f, 31.0f, 7.4f, 1.0f, 0.0f},
                                 {-21.0f, 38.8f, 31.0f, 7.4f, 1.0f, 0.0f}, {-27.0f, 40.0f, 33.0f, 7.4f, 1.0f, 1.0f},
                                 {-31.4f, 42.6f, 38.0f, 7.0f, 1.0f, 1.0f}};
        loftY(b, shoe, triggerAccent ? triggerAccent : controlLight, STEEL_KIND);
    }
    if (triggerAccent) b.cylinderX({-0.0118f, -0.0040f, 0.0640f}, 0.0056f, 0.0030f, triggerAccent);

    // --- 6) Grip attachments ---------------------------------------------------------------
    const std::string& grip = t.model(Slot::Grip);
    if (grip == "grip_tape" || grip == "grip_quick_ads") {
        const unsigned int tape = grip == "grip_tape" ? 0x8F7F5E : 0xC83A28;
        for (int i = 0; i < 3; ++i) {
            const float y = -40.0f - 16.0f * static_cast<float>(i);
            bandY(b, m1911_parts::HOLD, y, y - 9.0f, 1.3f, tape, 2);
        }
    } else if (grip == "grip_ergonomic") {
        const LoftRing strap[] = {{-14.0f, -20.0f, -33.4f, 24.0f, 0.0f, 9.0f}, {-24.0f, -19.0f, -32.0f, 25.0f, 0.0f, 9.0f},
                                  {-40.0f, -24.0f, -38.0f, 26.0f, 0.0f, 10.0f}, {-60.0f, -32.0f, -47.0f, 26.0f, 0.0f, 10.0f},
                                  {-88.0f, -42.0f, -56.0f, 26.0f, 0.0f, 10.0f}};
        loftY(b, strap, RUBBER);
        bandY(b, m1911_parts::HOLD, -44.0f, -74.0f, 1.0f, DARK, 5);
    } else if (grip == "grip_control") {
        bandY(b, m1911_parts::HOLD, -39.0f, -88.0f, 1.5f, RUBBER, 10);
        for (int i = 0; i < 3; ++i) {
            const LoftRing r = ringAt(m1911_parts::HOLD, -46.0f - 14.0f * static_cast<float>(i));
            rollerX(b, {0.0f, r.pos * LOFT_MM, (r.hi + 0.5f) * LOFT_MM}, 0.0230f, 0.0070f, 0.0110f, 0.0f, DARK);
        }
    }

    // --- 7) Flush seven-round magazine (slides along the grip angle) -------------------------
    const float GRIP_ANGLE = 0.30f;
    const Mat4 gripTilt = rotationX(GRIP_ANGLE);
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
        // Magazine with flared fast-reload bumper & sculpted accent Ranger pull loop
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        b.polymer(Vec3{0.0f, -0.0945f, -0.0220f} + magOffset, {0.0230f, 0.0060f, 0.0385f}, 0x141619);
        const Vec3 bp = Vec3{0.0f, -0.1015f, -0.0230f} + magOffset;
        b.polymer(bp, {0.0325f, 0.0115f, 0.0520f}, RUBBER);
        b.polymer(bp + Vec3{0.0f, -0.0100f, 0.0110f}, {0.0170f, 0.0130f, 0.0050f}, LOOP_ACCENT);
        b.polymer(bp + Vec3{0.0f, -0.0100f, -0.0110f}, {0.0170f, 0.0130f, 0.0050f}, LOOP_ACCENT);
        b.polymer(bp + Vec3{0.0f, -0.0170f, 0.0f}, {0.0190f, 0.0052f, 0.0280f}, LOOP_ACCENT);
    } else if (!magazine.empty()) {
        // 10-round magazine protruding along the grip angle
        b.polymer(Vec3{0.0f, -0.116f, -0.0305f} + magOffset, {0.0235f, 0.060f, 0.0375f}, DARK, gripTilt);
        b.polymer(Vec3{0.0f, -0.146f, -0.0410f} + magOffset, {0.0282f, 0.009f, 0.0450f}, 0x1B1D22, gripTilt);
    } else {
        b.steel(Vec3{0.0f, -0.0950f, -0.0170f} + magOffset, {0.0200f, 0.0030f, 0.0400f}, control, rotationX(0.10f), Shape::Box);
        b.steel(Vec3{0.0f, -0.0973f, 0.0040f} + magOffset, {0.0170f, 0.0026f, 0.0090f}, control, rotationX(0.10f));
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);

    // --- 8) Barrel and muzzle ------------------------------------------------------------------
    const std::string& barrel = t.model(Slot::Barrel);
    const std::string& muzzle = t.model(Slot::Muzzle);
    float barrelEnd = m1911_parts::BARREL_START;
    if (barrel == "barrel_long") {
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.018f}, 0.0142f, 0.040f, 0x262930);
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.036f}, 0.0154f, 0.007f, DARK);
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.039f}, 0.0102f, 0.003f, seam, InstanceKind::Normal);
        barrelEnd += 0.038f;
    } else if (barrel == "barrel_carbon") {
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.008f}, 0.0142f, 0.018f, 0x22252A);
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.015f}, 0.0152f, 0.004f, PIN,
                    InstanceKind::WeaponBare);
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.017f}, 0.0102f, 0.003f, seam, InstanceKind::Normal);
        barrelEnd += 0.016f;
    } else if (barrel == "barrel_heavy") {
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.014f}, 0.0180f, 0.032f, STEEL);
        b.part({0.0f, m1911_parts::BARREL_Y + 0.0092f, m1911_parts::BARREL_START + 0.019f}, {0.0058f, 0.0020f, 0.009f}, seam,
               Mat4{}, InstanceKind::Normal);
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.030f}, 0.0102f, 0.003f, seam, InstanceKind::Normal);
        barrelEnd += 0.029f;
    } else if (!muzzle.empty()) {
        // Short threaded barrel protrusion so suppressor/compensator sits cleanly on barrel
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.004f}, 0.0142f, 0.014f, 0x262930);
        barrelEnd += 0.008f;
    } else {
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START - 0.0005f}, 0.0138f, 0.0045f, 0x23262C);
        b.cylinderZ({0.0f, m1911_parts::BARREL_Y, m1911_parts::BARREL_START + 0.0015f}, 0.0100f, 0.0025f, seam, InstanceKind::Normal);
    }

    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, m1911_parts::BARREL_Y, barrelEnd - 0.002f}, scale));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        model.muzzle = {0.0f, m1911_parts::BARREL_Y, barrelEnd + 0.004f};
    }

    // --- 9) Shoulder stock on the mainspring housing ---------------------------------------------
    if (t.model(Slot::Stock) == "shoulder_stock" && pose.stockVisible) {
        b.steel({0.0f, -0.068f, -0.052f}, {0.024f, 0.026f, 0.024f}, DARK);
        b.cylinderZ({0.011f, -0.068f, -0.148f}, 0.0075f, 0.190f, STEEL);
        b.cylinderZ({-0.011f, -0.068f, -0.148f}, 0.0075f, 0.190f, STEEL);
        b.polymer({0.0f, -0.072f, -0.244f}, {0.034f, 0.088f, 0.020f}, RUBBER);
    }

    // --- 10) Fixed military sights or slide-mounted optic -------------------------------------------
    const std::string& optic = t.model(Slot::Optic);
    if (slideMoves) b.setBasis(slideOffset);
    if (optic.empty()) {
        constexpr float REAR_Z = -0.0090f, FRONT_Z = 0.1530f;
        b.steel({0.0f, 0.0309f, REAR_Z}, {0.0140f, 0.0024f, 0.0080f}, control, Mat4{}, Shape::Box);
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * 0.0042f, 0.0334f, REAR_Z}, {0.0050f, 0.0036f, 0.0052f}, control, Mat4{}, Shape::Box);
            b.part({side * 0.0032f, 0.0338f, REAR_Z - 0.0029f}, {0.0014f, 0.0014f, 0.0008f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
        }
        b.steel({0.0f, 0.0322f, FRONT_Z}, {0.0022f, 0.0046f, 0.0060f}, control, Mat4{}, Shape::Box);
        b.wedge({0.0f, 0.0321f, FRONT_Z + 0.0046f}, {0.0021f, 0.0044f, 0.0034f}, control, rotationY(PI));
        b.part({0.0f, 0.0337f, FRONT_Z - 0.0032f}, {0.0016f, 0.0016f, 0.0008f}, 0xE8ECEF, Mat4{}, InstanceKind::Emissive);
        model.sightHeight = 0.0342f;
    } else {
        b.steel({0.0f, 0.0300f, m1911_parts::OPTIC.z - 0.002f}, {0.0200f, 0.0066f, 0.042f}, DARK, Mat4{}, Shape::Box);
        b.setBasis((slideMoves ? slideOffset : Mat4{}) * offsetBox(M4_OPTIC, m1911_parts::OPTIC, 1.0f));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
    }
    b.resetBasis();

    // --- 11) Ammo tag, clamp-on side rail, charm --------------------------------------------------------
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, m1911_parts::AMMO_TAG, scale));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) b.steel({0.0f, -0.0084f, 0.100f}, {0.0195f, 0.0065f, 0.034f}, DARK);
    b.setBasis(offsetBox(M4_SIDE, m1911_parts::SIDE, 0.8f, rotationZ(-0.5f * PI)));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, m1911_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt, 0.85f);
    }

    // --- 12) Two-handed grip -------------------------------------------------------------------------------
    if (pose.hands) {
        const Mat4 pRot = gripTilt;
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

Vec3 slotAnchorM1911(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.056f, 0.002f};
    case Slot::Muzzle: return {0.0f, m1911_parts::BARREL_Y, 0.184f};
    case Slot::Barrel: return {0.0f, 0.038f, 0.140f};
    case Slot::Magazine: return {0.0f, -0.115f, -0.030f};
    case Slot::Ammo: return {-0.014f, -0.001f, 0.098f};
    case Slot::Stock: return {0.0f, -0.070f, -0.140f};
    case Slot::Grip: return {0.0f, -0.062f, -0.018f};
    case Slot::SideRail: return {0.0f, -0.024f, 0.100f};
    case Slot::Trigger: return {0.0f, -0.022f, 0.038f};
    case Slot::ConversionKit: return {0.0f, 0.042f, 0.060f};
    case Slot::Cosmetic: return {0.0f, 0.016f, 0.090f};
    case Slot::Charm: return m1911_parts::CHARM + Vec3{-0.014f, -0.010f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
}

} // namespace milly
