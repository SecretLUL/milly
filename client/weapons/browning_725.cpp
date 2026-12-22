#include "client/weapons/builder.h"
#include "client/weapons/loft.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 19. Browning 725 (B725 Over-Under 12-Gauge Break-Action Shotgun)
//     Calibrated from a true 90-deg side profile (1 px = 1.041 mm, rib top y = +53.5 mm):
//     Total length ~106 cm (z = -0.448 .. +0.616 m), height ~15.8 cm.
//     The walnut furniture is lofted from contour rings (loftZ / loftY) instead of stacked
//     boxes: one flowing stock with comb nose and flared pistol grip, adjustable comb on two
//     posts, beavertail forend with finger groove and checkered belly. Low satin-silver
//     receiver with sloped shoulders, curled top lever, tang safety, oval trigger guard and
//     curved gold trigger. The hinged half (barrels, monoblock, forend) swings ~44 deg open for
//     bore-aligned shell loading. Sawed-Off Breacher Kit & Double-Trigger Salvo Kit supported.
// ---------------------------------------------------------------------------

namespace b725_parts {
constexpr float UPPER_Y = 0.0399f;
constexpr float LOWER_Y = 0.0211f;
constexpr float BARREL_DIA = 0.0186f;
constexpr float BREECH_Z = -0.066f;      // rear face of hinged upper barrel & stainless monoblock
constexpr float BARREL_START = -0.008f;  // front of monoblock where lower barrel emerges
constexpr float BARREL_LEN_STD = 0.618f; // z = -0.008 .. +0.610 clean blued twin muzzles

// Low-profile receiver (3.24 cm wide, side walls end at y = 31.6 mm so the upper barrel stays exposed)
constexpr float REC_W = 0.0324f;
constexpr float WALL_T = 0.0038f;
constexpr float WALL_X = 0.5f * REC_W - 0.5f * WALL_T; // 0.0143 m (inner channel = 0.0248 m)

// Hinge axis at the front of the receiver
constexpr Vec3 HINGE{0.0f, 0.015f, -0.004f};

// Attachment mount points (Browning 725 local space)
constexpr Vec3 OPTIC{0.0f, 0.058f, -0.024f};
constexpr Vec3 STOCK{0.0f, 0.010f, -0.146f};
constexpr Vec3 GRIP{0.0f, -0.052f, -0.140f};
constexpr Vec3 AMMO_TAG{-0.0186f, 0.012f, -0.044f};
constexpr Vec3 CHARM{-0.0172f, 0.014f, -0.088f};

// Palette: satin silver-nickel receiver, deep blued barrels, oil-finished dark walnut
constexpr unsigned int WALNUT = 0x4C301C;        // oil-finished Turkish walnut
constexpr unsigned int WALNUT_DARK = 0x35271F;   // checkered grip & forend panels
constexpr unsigned int WALNUT_COMB = 0x50331E;   // adjustable comb
constexpr unsigned int REC_SILVER = 0x9AA1A9;    // satin silver-nickel receiver
constexpr unsigned int REC_SILVER_HI = 0xAEB5BD; // polished breech shoulders & tang
constexpr unsigned int BARREL_BLUE = 0x181C22;   // deep glossy blued barrel steel
constexpr unsigned int MONO_STEEL = 0xD2D8E0;    // machined bright stainless monoblock
constexpr unsigned int CHAMBER_RING = 0xE2E7EE;  // polished chamber rim
constexpr unsigned int CHOKE_GOLD = 0xD4A936;    // gold trigger & choke finish
} // namespace b725_parts

namespace {

// "725" engraving from thin strokes on one receiver flank (side = -1 left, +1 right; reads left to right).
void engrave725(WeaponBuilder& b, float side, Vec3 center, float height, unsigned int color) {
    // Seven segments per digit: top, upper left, upper right, middle, lower left, lower right, bottom.
    constexpr bool DIGIT[3][7] = {
        {true, false, true, false, false, true, false}, // 7
        {true, false, true, true, true, false, true},   // 2
        {true, true, false, true, false, true, true},   // 5
    };
    const float w = 0.52f * height, stroke = 0.15f * height, pitch = 0.80f * height;
    const float dir = -side; // reading direction along z: +z on the left flank, -z on the right flank
    for (int d = 0; d < 3; ++d) {
        const float cz = center.z + dir * pitch * static_cast<float>(d - 1);
        const float hw = 0.5f * (w - stroke), hh = 0.5f * (height - stroke);
        const Vec3 pos[7] = {{0, hh, 0}, {0, 0.5f * hh, -hw}, {0, 0.5f * hh, hw}, {0, 0, 0},
                             {0, -0.5f * hh, -hw}, {0, -0.5f * hh, hw}, {0, -hh, 0}};
        for (int k = 0; k < 7; ++k) {
            if (!DIGIT[d][k]) continue;
            const bool horizontal = k == 0 || k == 3 || k == 6;
            const Vec3 size = horizontal ? Vec3{0.0008f, stroke, w} : Vec3{0.0007f, hh + stroke, stroke};
            b.part({center.x, center.y + pos[k].y, cz + dir * pos[k].z}, size, color, Mat4{}, InstanceKind::Normal);
        }
    }
}

} // namespace

void buildBrowning725(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";

    unsigned int wood = b725_parts::WALNUT;
    unsigned int woodDark = b725_parts::WALNUT_DARK;
    unsigned int woodComb = b725_parts::WALNUT_COMB;
    unsigned int receiver = b725_parts::REC_SILVER;
    unsigned int receiverHi = b725_parts::REC_SILVER_HI;
    if (camoed) {
        wood = t.colorOf(Slot::Cosmetic, b725_parts::WALNUT);
        receiver = darken(wood, 0.78f);
        b.applyCamo(wood, receiver, t.pattern());
        woodDark = b.tone(wood, 0.80f);
        woodComb = b.tone(wood, 1.08f);
        receiverHi = b.tone(receiver, 1.12f);
    }
    const unsigned int barrelCol = camoed ? b.tone(receiver, 0.72f) : b725_parts::BARREL_BLUE;
    const unsigned int ribCol = camoed ? b.tone(receiver, 0.68f) : DARK;

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool sawedOff = conv == "b725_sawed_off";
    const bool salvoKit = conv == "b725_salvo";
    const std::string& barrel = t.model(Slot::Barrel);
    const std::string& muzzle = t.model(Slot::Muzzle);
    const std::string& optic = t.model(Slot::Optic);
    const std::string& stock = t.model(Slot::Stock);
    const std::string& grip = t.model(Slot::Grip);
    const std::string& underbarrel = t.model(Slot::Underbarrel);
    const std::string& side = t.model(Slot::SideRail);
    const bool hasHolder = t.model(Slot::Magazine) == "shell_holder";

    const float breakRatio = std::clamp(pose.breakOpen, 0.0f, 1.0f);
    const float breakAngle = 0.76f * breakRatio; // authentic ~44 deg break-action hinge swing!

    // --- 1) Satin-silver receiver: standing breech, open U-channel and sloped shoulders ---
    const Mat4 faceBack = rotationY(PI);
    {
        // Standing breech block and the rounded fences that flow back into the top tang
        const LoftRing block[] = {{-78.0f, 36.0f, -2.2f, 32.4f, 5.0f, 9.7f}, {-66.8f, 36.0f, -2.2f, 32.4f, 5.0f, 9.7f}};
        loftZ(b, block, receiver, InstanceKind::WeaponSteel);
        const LoftRing fences[] = {{-92.0f, 44.6f, 12.0f, 31.0f, 32.0f, 0.0f}, {-78.0f, 49.4f, 14.0f, 31.0f, 32.0f, 0.0f},
                                   {-66.5f, 50.3f, 15.0f, 31.0f, 32.0f, 0.0f}};
        loftZ(b, fences, receiver, InstanceKind::WeaponSteel);
        // Rounded belly below the channel
        const LoftRing belly[] = {{-67.0f, 7.5f, -2.2f, 32.4f, 0.0f, 9.7f}, {1.8f, 7.5f, -2.2f, 32.4f, 0.0f, 9.7f}};
        loftZ(b, belly, receiver, InstanceKind::WeaponSteel);
        // Matte sighting ramp that carries the rib line back over the fences
        const LoftRing ramp[] = {{-89.0f, 48.4f, 44.0f, 8.6f, 0.0f, 0.0f}, {-78.0f, 52.0f, 46.0f, 9.4f, 0.0f, 0.0f},
                                 {-66.2f, 53.3f, 46.0f, 9.8f, 0.0f, 0.0f}};
        loftZ(b, ramp, ribCol, InstanceKind::WeaponSteel);
    }
    for (float sx : {-1.0f, 1.0f}) {
        // Side wall: upper part ends at the forend shoulder, lower part reaches under it to the hinge
        b.steel({sx * b725_parts::WALL_X, 0.0239f, -0.0366f}, {b725_parts::WALL_T, 0.0154f, 0.0612f}, receiver, Mat4{},
                Shape::Box);
        b.steel({sx * b725_parts::WALL_X, 0.0093f, -0.0326f}, {b725_parts::WALL_T, 0.0138f, 0.0688f}, receiver, Mat4{},
                Shape::Box);
        // Shoulder sloping down from the standing breech to the low side wall
        b.wedge({sx * b725_parts::WALL_X, 0.0337f, -0.0580f}, {b725_parts::WALL_T, 0.0044f, 0.0180f}, receiver, faceBack);
        engrave725(b, sx, {sx * (0.5f * b725_parts::REC_W), 0.0100f, -0.0640f}, 0.0062f, DARK);
    }
    // Recessed action floor + machined standing breech face when broken open
    if (breakRatio > 0.02f) {
        b.part({0.0f, 0.0080f, -0.036f}, {0.0225f, 0.0022f, 0.058f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.bare({0.0f, 0.0290f, -0.0672f}, {0.0235f, 0.036f, 0.0028f}, BOLT_METAL, Mat4{}, Shape::Box);
        b.cylinderZ({0.0f, b725_parts::UPPER_Y, -0.0656f}, 0.0032f, 0.002f, BLACK, InstanceKind::Normal);
        b.cylinderZ({0.0f, b725_parts::LOWER_Y, -0.0656f}, 0.0032f, 0.002f, BLACK, InstanceKind::Normal);
    }
    // Flush hinge trunnions
    b.cylinderX({0.0f, 0.0105f, b725_parts::HINGE.z}, 0.0062f, b725_parts::REC_W + 0.0008f, receiver);
    if (salvoKit) {
        b.cylinderX({0.0f, 0.027f, -0.0720f}, 0.0075f, b725_parts::REC_W + 0.0030f, BRONZE, InstanceKind::WeaponBare);
    }

    // Inlaid top tang following the wrist, with rounded tail and thumb safety
    {
        const LoftRing tang[] = {{-143.0f, 33.3f, 28.6f, 10.4f, 2.0f, 2.0f}, {-132.0f, 37.6f, 32.6f, 10.4f, 2.0f, 2.0f},
                                 {-123.7f, 40.2f, 35.2f, 10.4f, 2.0f, 2.0f}, {-106.0f, 43.4f, 38.4f, 10.8f, 2.0f, 2.0f},
                                 {-90.0f, 45.9f, 40.6f, 11.4f, 2.0f, 2.0f}};
        loftZ(b, tang, receiverHi, InstanceKind::WeaponSteel);
        b.part({0.0f, 0.0313f, -0.1430f}, {0.0104f, 0.0042f, 0.0104f}, receiverHi, rotationX(-0.38f),
               InstanceKind::WeaponSteel, Shape::Cylinder);
        rollerX(b, {0.0f, 0.0370f, -0.1335f}, 0.0058f, 0.0100f, 0.0046f, -0.36f, DARK);
    }

    // Top opening lever: slim neck from the pivot boss back to a curled thumb piece
    {
        const Vec3 pivot{0.0f, 0.0470f, -0.0904f};
        const float leverRot = -0.58f * std::max(pose.handAux, breakRatio);
        b.setBasis(translation(pivot) * rotationY(leverRot) * translation(-pivot));
        b.cylinderY({0.0f, 0.0478f, -0.0904f}, 0.0112f, 0.0052f, DARK, InstanceKind::WeaponSteel);
        const LoftRing neck[] = {{-114.0f, 49.2f, 43.4f, 7.4f, 5.0f, 0.0f}, {-105.0f, 48.2f, 43.9f, 6.6f, 4.0f, 0.0f},
                                 {-90.0f, 50.6f, 45.4f, 7.8f, 4.0f, 0.0f}};
        loftZ(b, neck, DARK, InstanceKind::WeaponSteel);
        rollerX(b, {0.0f, 0.0460f, -0.1178f}, 0.0118f, 0.0144f, 0.0092f, -0.16f, DARK);
        rollerX(b, {0.0f, 0.0460f, -0.1178f}, 0.0140f, 0.0112f, 0.0064f, -0.16f, DARK);
        b.resetBasis();
    }

    // Oval trigger guard: three tangent-continuous curves on a slim trigger plate
    {
        const float back = salvoKit ? -0.008f : 0.0f;
        b.strut({0.0f, -0.0050f, -0.1330f + back}, {0.0f, -0.0026f, -0.0780f}, 0.0146f, 0.0032f, DARK);
        const float gw = salvoKit ? 0.0108f : 0.0092f;
        const Vec3 frontLow{0.0f, -0.0292f, -0.0904f}, backLow{0.0f, -0.0287f, -0.1200f + back};
        b.arc({0.0f, -0.0020f, -0.0826f}, {0.0f, -0.0252f, -0.0754f}, frontLow, gw, 0.0025f, 8, DARK);
        b.arc(frontLow, {0.0f, -0.0332f, -0.1050f + 0.5f * back}, backLow, gw, 0.0025f, 7, DARK);
        b.arc(backLow, {0.0f, -0.0252f, -0.1314f + back}, {0.0f, -0.0045f, -0.1300f + back}, gw, 0.0025f, 8, DARK);
    }
    // Curved trigger blade(s)
    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    const unsigned int triggerFinish = trigCol ? trigCol : b725_parts::CHOKE_GOLD;
    auto drawBlade = [&](float dz) {
        b.arc({0.0f, -0.0040f, -0.1095f + dz}, {0.0f, -0.0105f, -0.1232f + dz}, {0.0f, -0.0245f, -0.1160f + dz}, 0.0052f,
              0.0030f, 6, triggerFinish, InstanceKind::WeaponBare);
    };
    if (salvoKit) {
        drawBlade(0.0100f);
        drawBlade(-0.0080f);
    } else {
        drawBlade(0.0f);
    }

    model.ejectionPort = {0.018f, 0.064f, -0.036f};

    // --- 2) Walnut stock: head & wrist, flared pistol grip, butt with comb nose, adjustable comb ---
    Vec3 rightHand{0.004f, -0.038f, -0.168f};
    if (stock.empty()) {
        const float gripScale = grip == "grip_ergonomic" ? 1.14f : 1.0f;

        // Checkered wrap around the wrist
        LoftRing wrist[] = {{-207.0f, 7.9f, -28.0f, 29.2f, 34.0f, 0.0f},   {-198.6f, 9.7f, -28.0f, 29.2f, 34.0f, 0.0f},
                            {-190.3f, 13.3f, -26.0f, 29.2f, 34.0f, 0.0f},  {-182.0f, 17.5f, -22.0f, 29.2f, 34.0f, 0.0f},
                            {-173.6f, 21.3f, -16.0f, 29.2f, 34.0f, 10.0f}, {-165.3f, 24.7f, -13.5f, 29.2f, 34.0f, 14.0f},
                            {-157.0f, 27.9f, -10.8f, 29.2f, 34.0f, 20.0f}, {-137.0f, 35.0f, -5.8f, 29.2f, 34.0f, 28.0f}};
        if (sawedOff) { // the chopped grip drops off right behind the hand
            wrist[0] = {-207.4f, -3.5f, -28.0f, 28.6f, 30.0f, 0.0f};
            wrist[1] = {-201.0f, 6.0f, -28.0f, 29.2f, 34.0f, 0.0f};
        }
        loftZ(b, wrist, woodDark);
        // Stock head behind the receiver, proud of the checkering and pointed along both wrist flanks
        loftPart(b, {0.0f, 0.0119f, -0.1530f}, {0.0296f, 0.0f, 0.0f}, {0.0f, 0.0162f, 0.0f}, {0.0f, 0.0010f, 0.0320f}, wood,
                 InstanceKind::WeaponPolymer, Shape::Wedge);
        const LoftRing head[] = {{-138.0f, 35.2f, -6.0f, 31.6f, 34.0f, 26.0f}, {-132.0f, 37.4f, -5.2f, 31.6f, 34.0f, 26.0f},
                                 {-123.7f, 39.8f, -4.1f, 31.6f, 34.0f, 26.0f}, {-106.0f, 42.9f, -3.2f, 31.6f, 34.0f, 26.0f},
                                 {-90.4f, 45.2f, -2.6f, 31.6f, 34.0f, 26.0f},  {-77.8f, 28.0f, -2.4f, 31.6f, 30.0f, 26.0f}};
        loftZ(b, head, wood);

        // Pistol grip contour from the wrist down to the flared toe (front edge / rear panel edge)
        const float backShift = sawedOff ? -3.0f : 0.0f;
        const float backArc = sawedOff ? 26.0f : 0.0f;
        LoftRing gripRings[] = {{-5.0f, -150.0f, -205.0f, 29.6f, 30.0f, backArc},  {-12.1f, -158.6f, -212.6f, 30.2f, 30.0f, backArc},
                                {-20.4f, -169.5f, -218.9f, 30.8f, 30.0f, backArc}, {-26.7f, -173.6f, -221.0f, 31.0f, 30.0f, backArc},
                                {-35.0f, -177.8f, -222.6f, 31.0f, 30.0f, backArc}, {-45.4f, -180.9f, -223.6f, 31.0f, 28.0f, backArc},
                                {-53.7f, -182.0f, -223.6f, 30.8f, 26.0f, backArc}, {-62.0f, -181.2f, -219.0f, 29.8f, 24.0f, backArc},
                                {-66.0f, -180.3f, -214.0f, 29.0f, 23.0f, backArc}, {-70.0f, -179.4f, -207.0f, 28.4f, 22.0f, backArc}};
        for (LoftRing& r : gripRings) {
            r.width *= gripScale;
            r.lo += backShift;
        }
        if (sawedOff) {
            // The chopped grip ends in a full-width butt cap instead of the tapered toe
            gripRings[7].width = 29.6f * gripScale;
            gripRings[8] = {-68.5f, -179.8f, -221.0f, 28.8f * gripScale, 24.0f, backArc};
            gripRings[9] = {-74.6f, -178.3f, -216.0f, 27.4f * gripScale, 22.0f, backArc};
        }
        loftY(b, gripRings, woodDark);

        if (sawedOff) {
            // Chopped bird's-head grip: the contour above plus a brass butt cap
            const LoftRing cap[] = {{-74.4f, -178.0f, -216.4f, 27.4f * gripScale, 20.0f, 26.0f},
                                    {-78.6f, -179.0f, -214.6f, 25.4f * gripScale, 20.0f, 24.0f}};
            loftY(b, cap, b725_parts::CHOKE_GOLD, InstanceKind::WeaponBare);
            rightHand = {0.004f, -0.034f, -0.184f};
        } else {
            const LoftRing toe[] = {{-69.8f, -179.6f, -190.0f, 26.6f * gripScale, 20.0f, 0.0f},
                                    {-73.0f, -178.7f, -190.0f, 24.4f * gripScale, 18.0f, 0.0f},
                                    {-76.0f, -177.9f, -190.0f, 21.0f * gripScale, 16.0f, 0.0f},
                                    {-79.0f, -177.3f, -190.0f, 16.0f * gripScale, 12.0f, 0.0f},
                                    {-82.0f, -176.9f, -190.0f, 7.0f * gripScale, 9.0f, 0.0f}};
            loftY(b, toe, wood);

            if (pose.stockVisible) {
                // Butt: straight toe line, comb slot, rounded comb nose dropping into the wrist
                const LoftRing butt[] = {
                    {-431.8f, 13.9f, -100.8f, 30.4f, 26.0f, 36.0f}, {-402.7f, 15.6f, -94.8f, 30.4f, 26.0f, 36.0f},
                    {-383.0f, -2.4f, -90.8f, 30.4f, 26.0f, 36.0f},  {-258.0f, 4.3f, -65.2f, 30.4f, 26.0f, 36.0f},
                    {-251.7f, 8.2f, -64.0f, 30.4f, 26.0f, 36.0f},   {-243.4f, 15.0f, -63.6f, 30.4f, 26.0f, 36.0f},
                    {-236.1f, 21.2f, -65.0f, 30.4f, 26.0f, 36.0f},  {-232.0f, 23.8f, -66.8f, 30.4f, 26.0f, 36.0f},
                    {-228.6f, 24.2f, -69.0f, 30.4f, 26.0f, 36.0f},  {-225.0f, 22.2f, -71.4f, 30.4f, 26.0f, 36.0f},
                    {-220.5f, 16.0f, -74.6f, 30.2f, 28.0f, 36.0f},  {-216.3f, 11.0f, -76.6f, 29.4f, 30.0f, 36.0f},
                    {-211.1f, 8.2f, -78.9f, 28.6f, 32.0f, 36.0f},   {-203.0f, 7.4f, -81.4f, 28.2f, 34.0f, 36.0f},
                    {-190.3f, 7.4f, -82.7f, 27.8f, 34.0f, 36.0f}};
                loftZ(b, butt, wood);

                // Adjustable comb: rounded crest, flat body with slanted ends, two height posts
                const LoftRing crest[] = {{-399.0f, 19.5f, 11.5f, 28.4f, 8.0f, 0.0f}, {-235.0f, 28.1f, 20.1f, 28.4f, 8.0f, 0.0f}};
                loftZ(b, crest, woodComb);
                const LoftRing combBody[] = {{-382.9f, 16.3f, 1.4f, 28.4f, 0.0f, 3.0f}, {-259.0f, 22.9f, 8.7f, 28.4f, 0.0f, 3.0f}};
                loftZ(b, combBody, woodComb);
                const float cw = 0.0283f;
                loftPart(b, {0.0f, 0.0086f, -0.3894f}, {-cw, 0.0f, 0.0f}, {0.0f, -0.0144f, 0.0f}, {0.0f, 0.0007f, 0.0134f},
                         woodComb, InstanceKind::WeaponPolymer, Shape::Wedge);
                loftPart(b, {0.0f, 0.0162f, -0.2494f}, {cw, 0.0f, 0.0f}, {0.0f, -0.0142f, 0.0f}, {0.0f, -0.0011f, -0.0198f},
                         woodComb, InstanceKind::WeaponPolymer, Shape::Wedge);
                b.cylinderY({0.0f, 0.0010f, -0.3575f}, 0.0060f, 0.0120f, PIN, InstanceKind::WeaponBare);
                b.cylinderY({0.0f, 0.0050f, -0.2930f}, 0.0060f, 0.0120f, PIN, InstanceKind::WeaponBare);

                // Canted rubber recoil pad with rounded edges
                const LoftRing pad[] = {{-447.4f, 10.0f, -98.0f, 28.0f, 24.0f, 34.0f}, {-446.0f, 12.8f, -100.4f, 30.6f, 26.0f, 36.0f},
                                        {-443.6f, 14.2f, -101.6f, 31.6f, 26.0f, 36.0f}, {-433.4f, 14.6f, -101.4f, 31.6f, 26.0f, 36.0f}};
                loftZ(b, pad, RUBBER, InstanceKind::WeaponPolymer, -0.062f);
            }
        }

        if (grip == "grip_tape" || grip == "grip_quick_ads" || grip == "grip_control") {
            const unsigned int tapeCol =
                (grip == "grip_quick_ads") ? 0xC83A28 : ((grip == "grip_control") ? 0x262B33 : 0x8F7F5E);
            const bool fine = grip == "grip_control";
            const int bands = fine ? 4 : 3;
            const float half = fine ? 3.8f : 4.8f;
            for (int i = 0; i < bands; ++i) {
                const float y = -24.0f - (fine ? 13.0f : 17.0f) * static_cast<float>(i);
                LoftRing band[] = {ringAt(gripRings, y + half), ringAt(gripRings, y - half)};
                for (LoftRing& r : band) {
                    r.hi += 1.0f;
                    r.lo -= 1.0f;
                    r.width += 2.0f;
                }
                loftY(b, band, tapeCol);
            }
        }
    } else {
        // Steel adapter behind the receiver for tactical stocks
        const LoftRing adapter[] = {{-157.0f, 26.5f, -11.0f, 29.6f, 34.0f, 20.0f}, {-140.3f, 33.9f, -6.4f, 30.2f, 34.0f, 20.0f},
                                    {-123.7f, 39.7f, -4.1f, 31.0f, 34.0f, 20.0f},  {-106.0f, 42.9f, -3.2f, 31.6f, 34.0f, 20.0f},
                                    {-90.4f, 45.2f, -2.5f, 32.0f, 34.0f, 20.0f},   {-78.2f, 38.0f, -2.0f, 32.0f, 30.0f, 14.0f}};
        loftZ(b, adapter, receiver, InstanceKind::WeaponSteel);
        b.polymer({0.0f, 0.008f, -0.128f}, {0.0368f, 0.042f, 0.066f}, receiver);
        if (pose.stockVisible) {
            b.setBasis(offsetBox(M4_STOCK, b725_parts::STOCK));
            drawStock(b, stock, wood);
        }
        b.setBasis(offsetBox(M4_GRIP, b725_parts::GRIP));
        drawGrip(b, grip, wood);
        b.resetBasis();
        rightHand = {0.004f, -0.052f, -0.140f};
    }

    // --- 3) Side-saddle shell holder on left receiver & ammo tag ---
    const unsigned int shellColor = t.colorOf(Slot::Ammo, 0xCC2420);
    if (hasHolder) {
        b.polymer({-0.0180f, 0.022f, -0.056f}, {0.0042f, 0.036f, 0.088f}, DARK);
        for (int i = 0; i < 4; ++i) {
            const float sz = -0.086f + 0.020f * static_cast<float>(i);
            b.cylinderY({-0.0246f, 0.026f, sz}, 0.0108f, 0.038f, shellColor, InstanceKind::WeaponPolymer);
            b.cylinderY({-0.0246f, 0.004f, sz}, 0.0116f, 0.008f, 0xDFB448, InstanceKind::WeaponBare);
        }
    }
    if (t.has(Slot::Ammo)) {
        const Vec3 tagPos = hasHolder ? Vec3{0.0186f, 0.012f, -0.044f} : b725_parts::AMMO_TAG;
        b.setBasis(offsetBox(M4_AMMO_TAG, tagPos));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- 4) Charm on left rear receiver / stock bolster ---
    if (t.has(Slot::Charm)) {
        const Vec3 charmPos = hasHolder ? Vec3{-0.0164f, 0.016f, -0.106f} : b725_parts::CHARM;
        drawCharmAt(b, charmPos, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 5) Hinged forward assembly: exposed blued upper barrel, machined stainless monoblock, ejectors & forend ---
    float barrelLen = b725_parts::BARREL_LEN_STD;
    float barrelDia = b725_parts::BARREL_DIA;
    if (barrel == "barrel_short") barrelLen = 0.390f;
    else if (barrel == "barrel_carbon") barrelLen = 0.480f;
    else if (barrel == "barrel_long") barrelLen = 0.710f;
    else if (barrel == "barrel_heavy") barrelDia = b725_parts::BARREL_DIA + 0.0024f;
    if (sawedOff) {
        barrelLen = std::min(barrelLen, 0.255f);
    } else if (salvoKit) {
        barrelDia = std::max(barrelDia, b725_parts::BARREL_DIA + 0.0018f);
    }
    const float barrelEnd = b725_parts::BARREL_START + barrelLen;
    const float forendEnd = sawedOff ? 0.168f : 0.2188f;

    const Mat4 hingeRot = translation(b725_parts::HINGE) * rotationX(breakAngle) * translation(-b725_parts::HINGE);
    b.setBasis(hingeRot);

    // Bright stainless monoblock (2.34 cm wide, glides inside the 2.48 cm channel, exposed when broken open)
    b.bare({0.0f, 0.0222f, -0.0315f}, {0.0234f, 0.0225f, 0.066f}, b725_parts::MONO_STEEL, Mat4{}, Shape::Box);
    // Hinge hook engaging the trunnions
    b.bare({0.0f, 0.014f, -0.004f}, {0.0224f, 0.012f, 0.018f}, b725_parts::MONO_STEEL, Mat4{}, Shape::Box);

    // Blued upper barrel runs back to the breech face, exposed above the low side walls
    const float upperFullLen = barrelEnd - b725_parts::BREECH_Z;
    b.cylinderZ({0.0f, b725_parts::UPPER_Y, b725_parts::BREECH_Z + 0.5f * upperFullLen}, barrelDia, upperFullLen,
                barrelCol);
    // Blued breech flanks between upper barrel and side walls
    b.steel({0.0f, 0.0344f, -0.0350f}, {0.0244f, 0.0080f, 0.0580f}, barrelCol, Mat4{}, Shape::Box);

    // Glossy blued LOWER BARREL emerging smoothly from the front of the stainless monoblock
    b.cylinderZ({0.0f, b725_parts::LOWER_Y, b725_parts::BARREL_START + 0.5f * barrelLen}, barrelDia, barrelLen,
                barrelCol);

    // Clean wide-open polished chrome chamber collars & deep dark bores (no protruding side ejector blocks!)
    if (breakRatio > 0.03f) {
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, b725_parts::BREECH_Z + 0.0015f}, barrelDia + 0.0014f, 0.007f,
                        b725_parts::CHAMBER_RING, InstanceKind::WeaponBare);
            b.cylinderZ({0.0f, by, b725_parts::BREECH_Z - 0.0018f}, barrelDia * 0.84f, 0.0045f, BLACK,
                        InstanceKind::Normal);
        }

        const bool twoShells = pose.handAuxAlt > 0.5f;
        const bool upperSeated = (pose.shell < 0.0f) || (twoShells ? pose.shell >= 0.44f : pose.shell >= 0.58f);
        const bool lowerSeated = (pose.shell < 0.0f) || (!twoShells) || (pose.shell >= 0.72f);
        if (upperSeated) {
            b.cylinderZ({0.0f, b725_parts::UPPER_Y, b725_parts::BREECH_Z - 0.0022f}, barrelDia * 0.85f, 0.005f,
                        0xDFB448, InstanceKind::WeaponBare);
            b.cylinderZ({0.0f, b725_parts::UPPER_Y, b725_parts::BREECH_Z - 0.0045f}, 0.0048f, 0.0015f, PIN,
                        InstanceKind::WeaponBare);
        }
        if (lowerSeated) {
            b.cylinderZ({0.0f, b725_parts::LOWER_Y, b725_parts::BREECH_Z - 0.0022f}, barrelDia * 0.85f, 0.005f,
                        0xDFB448, InstanceKind::WeaponBare);
            b.cylinderZ({0.0f, b725_parts::LOWER_Y, b725_parts::BREECH_Z - 0.0045f}, 0.0048f, 0.0015f, PIN,
                        InstanceKind::WeaponBare);
        }
    }

    if (barrel == "barrel_heavy") {
        for (int i = 0; i < 3; ++i) {
            const float cz = barrelEnd - 0.045f - 0.055f * static_cast<float>(i);
            if (cz > forendEnd + 0.025f) {
                b.steel({0.0f, 0.0305f, cz}, {barrelDia + 0.0040f, 0.042f, 0.011f}, STEEL);
            }
        }
    } else if (barrel == "barrel_carbon") {
        const float sleeveStart = forendEnd + 0.006f;
        if (barrelEnd - sleeveStart > 0.06f) {
            const float sleeveLen = barrelEnd - sleeveStart - 0.012f;
            const float sleeveZ = sleeveStart + 0.5f * sleeveLen;
            b.cylinderZ({0.0f, b725_parts::UPPER_Y, sleeveZ}, barrelDia + 0.0014f, sleeveLen, 0x242830);
            b.cylinderZ({0.0f, b725_parts::LOWER_Y, sleeveZ}, barrelDia + 0.0014f, sleeveLen, 0x242830);
        }
    }

    // Ventilated mid-rib connecting upper & lower barrels ahead of forend
    const float midRibStart = forendEnd - 0.006f;
    const float midRibEnd = barrelEnd - 0.006f;
    if (midRibEnd > midRibStart + 0.015f) {
        b.steel({0.0f, 0.0305f, 0.5f * (midRibStart + midRibEnd)}, {0.0092f, 0.010f, midRibEnd - midRibStart},
                ribCol, Mat4{}, Shape::Box);
    }

    // Double-Trigger Salvo Kit: heavy ventilated over-under barrel shroud & brass clamping bands
    if (salvoKit && barrelEnd > forendEnd + 0.08f) {
        const float shroudStart = forendEnd + 0.018f;
        const float shroudEnd = barrelEnd - 0.026f;
        const float shroudLen = shroudEnd - shroudStart;
        const float shroudZ = 0.5f * (shroudStart + shroudEnd);
        b.steel({0.0f, 0.0305f, shroudZ}, {barrelDia + 0.0065f, 0.044f, shroudLen}, DARK);
        b.steel({0.0f, 0.0305f, shroudStart + 0.008f}, {barrelDia + 0.0082f, 0.046f, 0.012f}, BRONZE);
        b.steel({0.0f, 0.0305f, shroudEnd - 0.008f}, {barrelDia + 0.0082f, 0.046f, 0.012f}, BRONZE);
        const int vents = std::clamp(static_cast<int>(shroudLen / 0.044f), 3, 8);
        for (int i = 0; i < vents; ++i) {
            const float vz = shroudStart + 0.028f +
                             (shroudLen - 0.056f) * (static_cast<float>(i) / static_cast<float>(std::max(vents - 1, 1)));
            b.part({0.0f, 0.0305f, vz}, {barrelDia + 0.0078f, 0.014f, 0.018f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
    }

    // Forend iron: closes the rear of the walnut, visible once the action is open
    b.bare({0.0f, 0.0210f, 0.0010f}, {0.0225f, 0.0250f, 0.0060f}, BOLT_METAL, Mat4{}, Shape::Box);

    // Beavertail walnut forend: slim upper half (finger groove) above a wider rounded, checkered belly
    {
        const float dz = (forendEnd - 0.2188f) / LOFT_MM;
        const LoftRing upper[] = {{-5.6f, 39.4f, 10.8f, 32.0f, 5.0f, 0.0f},       {26.0f, 39.4f, 10.8f, 32.0f, 5.0f, 0.0f},
                                  {36.0f, 39.4f, 10.8f, 30.8f, 5.0f, 0.0f},       {198.0f + dz, 39.4f, 10.8f, 30.8f, 5.0f, 0.0f},
                                  {206.0f + dz, 37.9f, 10.8f, 30.6f, 7.0f, 0.0f}, {211.5f + dz, 34.8f, 10.8f, 30.0f, 10.0f, 0.0f},
                                  {215.4f + dz, 30.2f, 10.4f, 28.8f, 14.0f, 0.0f}, {217.8f + dz, 24.6f, 9.0f, 26.6f, 15.0f, 0.0f},
                                  {218.8f + dz, 20.0f, 9.0f, 24.0f, 11.0f, 11.0f}};
        loftZ(b, upper, wood);
        const LoftRing belly[] = {{2.4f, 21.0f, -3.2f, 33.8f, 5.0f, 22.0f},        {200.0f + dz, 20.0f, -3.8f, 33.8f, 5.0f, 22.0f},
                                  {207.0f + dz, 20.0f, -3.0f, 33.4f, 5.0f, 22.0f}, {212.0f + dz, 20.0f, -0.8f, 32.4f, 6.0f, 20.0f},
                                  {215.6f + dz, 19.6f, 2.4f, 30.4f, 8.0f, 17.0f},  {217.9f + dz, 19.0f, 6.2f, 27.4f, 10.0f, 12.0f},
                                  {218.8f + dz, 18.4f, 9.4f, 24.0f, 9.0f, 9.0f}};
        loftZ(b, belly, wood);
        const LoftRing panel[] = {{38.0f, 14.6f, -3.70f, 34.5f, 0.0f, 22.7f}, {178.0f + dz, 14.0f, -4.09f, 34.5f, 0.0f, 22.7f}};
        loftZ(b, panel, woodDark);
    }

    // Ventilated top rib along the full upper barrel
    const float ribY = b725_parts::UPPER_Y + 0.5f * barrelDia + 0.0030f;
    const float ribStart = b725_parts::BREECH_Z + 0.0004f;
    const float ribEnd = barrelEnd - 0.004f;
    const float ribLen = ribEnd - ribStart;
    b.steel({0.0f, ribY, 0.5f * (ribStart + ribEnd)}, {0.0100f, 0.0026f, ribLen}, ribCol, Mat4{}, Shape::Box);
    const int ribPosts = std::max(4, static_cast<int>(ribLen / 0.070f));
    for (int i = 0; i <= ribPosts; ++i) {
        const float pz = ribStart + 0.008f + (ribLen - 0.016f) * (static_cast<float>(i) / static_cast<float>(ribPosts));
        b.steel({0.0f, ribY - 0.0022f, pz}, {0.0078f, 0.0040f, 0.0160f}, ribCol, Mat4{}, Shape::Box);
    }

    // Rib-mounted optic rail & optics (pivots cleanly WITH the hinged barrel monoblock)
    float opticSightY = -1.0f;
    if (!optic.empty()) {
        b.steel({0.0f, 0.0535f, -0.024f}, {0.022f, 0.0085f, 0.088f}, DARK);
        drawRailNotches(b, 0.0582f, -0.062f, 0.014f, 0.018f);
        b.setBasis(hingeRot * offsetBox(M4_OPTIC, b725_parts::OPTIC));
        opticSightY = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.setBasis(hingeRot);
    }

    // Subtle brass mid-bead + bright lime-green fiber-optic front bead
    if (!sawedOff && barrelLen > 0.36f) {
        b.bare({0.0f, ribY + 0.0024f, ribStart + 0.52f * ribLen}, {0.0026f, 0.0026f, 0.0026f}, b725_parts::CHOKE_GOLD,
               Mat4{}, Shape::Box);
    }
    const float frontBeadZ = barrelEnd - 0.013f;
    b.steel({0.0f, ribY + 0.0022f, frontBeadZ}, {0.0052f, 0.0034f, 0.018f}, DARK, Mat4{}, Shape::Box);
    b.part({0.0f, ribY + 0.0044f, frontBeadZ}, {0.0032f, 0.0028f, 0.015f}, 0x62FF42, Mat4{}, InstanceKind::Emissive);
    model.sightHeight = (opticSightY > 0.0f) ? opticSightY : (ribY + 0.0084f);

    // --- 6) Muzzle (clean blued crowns by default, or custom chokes / brake / Salvo-12 suppressor) ---
    float muzzleFrontZ = barrelEnd;
    if (muzzle == "silencer") {
        const float supLen = 0.165f;
        const float supZ = barrelEnd + 0.5f * supLen - 0.004f;
        b.steel({0.0f, 0.0305f, barrelEnd + 0.008f}, {0.030f, 0.048f, 0.022f}, STEEL);
        b.steel({0.0f, 0.0305f, supZ}, {0.034f, 0.052f, supLen}, DARK);
        for (int i = 1; i <= 3; ++i) {
            const float rz = barrelEnd + 0.036f * static_cast<float>(i);
            b.steel({0.0f, 0.0305f, rz}, {0.0356f, 0.0535f, 0.0035f}, STEEL, Mat4{}, Shape::Box);
        }
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, barrelEnd + supLen - 0.003f}, 0.0135f, 0.004f, BLACK, InstanceKind::Normal);
        }
        muzzleFrontZ = barrelEnd + supLen;
    } else if (muzzle == "silencer_shotgun_heavy" || muzzle == "silencer_heavy") {
        // Massive Salvo-12 style rectangular-beveled, segmented block suppressor spanning both twin barrels
        // and hanging eccentrically below the lower bore (top y=0.0530 stays below ribY=0.0548 -> clear sightline!).
        constexpr unsigned int SALVO_GRAY = 0x585D64u;
        constexpr unsigned int SALVO_TRIM = 0x4B5057u;
        b.steel({0.0f, 0.0305f, barrelEnd + 0.008f}, {0.031f, 0.049f, 0.022f}, DARK);
        b.steel({0.0f, 0.0305f, barrelEnd + 0.011f}, {0.034f, 0.051f, 0.008f}, STEEL);
        b.steel({0.0f, 0.0220f, barrelEnd + 0.022f}, {0.037f, 0.058f, 0.014f}, DARK);
        b.steel({0.0f, 0.0220f, barrelEnd + 0.127f}, {0.040f, 0.062f, 0.214f}, SALVO_GRAY);
        b.steel({0.0f, -0.0100f, barrelEnd + 0.127f}, {0.028f, 0.0040f, 0.212f}, SALVO_TRIM);
        for (int i = 0; i < 9; ++i) {
            const float sz = barrelEnd + 0.040f + 0.0215f * static_cast<float>(i);
            b.steel({0.0f, 0.0220f, sz}, {0.0414f, 0.0634f, 0.0026f}, 0x22252A, Mat4{}, Shape::Box);
        }
        b.steel({0.0f, 0.0220f, barrelEnd + 0.241f}, {0.0385f, 0.0605f, 0.014f}, DARK);
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, barrelEnd + 0.2485f}, 0.0185f, 0.003f, STEEL);
            b.cylinderZ({0.0f, by, barrelEnd + 0.2500f}, 0.0145f, 0.0025f, BLACK, InstanceKind::Normal);
        }
        for (float sx : {-1.0f, 1.0f}) {
            b.cylinderZ({sx * 0.0130f, 0.0100f, barrelEnd + 0.2488f}, 0.0062f, 0.0032f, PIN, InstanceKind::WeaponBare);
        }
        b.cylinderZ({0.0f, 0.0010f, barrelEnd + 0.2486f}, 0.0130f, 0.0028f, STEEL);
        b.cylinderZ({0.0f, 0.0010f, barrelEnd + 0.2500f}, 0.0086f, 0.0020f, DARK);
        muzzleFrontZ = barrelEnd + 0.252f;
    } else if (muzzle == "muzzle_brake" || muzzle == "heavy_brake") {
        const bool heavyBr = muzzle == "heavy_brake";
        const float brLen = heavyBr ? 0.072f : 0.052f;
        const float brW = heavyBr ? 0.032f : 0.028f;
        const float brH = heavyBr ? 0.049f : 0.046f;
        b.steel({0.0f, 0.0305f, barrelEnd + 0.5f * brLen - 0.002f}, {brW, brH, brLen}, heavyBr ? STEEL : DARK);
        const int ports = heavyBr ? 3 : 2;
        for (int i = 0; i < ports; ++i) {
            const float pz = barrelEnd + 0.014f + 0.019f * static_cast<float>(i);
            b.part({0.0f, 0.0305f, pz}, {brW + 0.0014f, 0.033f, 0.009f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, barrelEnd + brLen - 0.002f}, 0.0140f, 0.004f, BLACK, InstanceKind::Normal);
        }
        muzzleFrontZ = barrelEnd + brLen;
    } else if (muzzle == "choke_tight") {
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, barrelEnd + 0.014f}, barrelDia + 0.0014f, 0.030f, STEEL);
            b.cylinderZ({0.0f, by, barrelEnd + 0.026f}, barrelDia + 0.0024f, 0.011f, b725_parts::CHOKE_GOLD,
                        InstanceKind::WeaponBare);
            b.cylinderZ({0.0f, by, barrelEnd + 0.0315f}, barrelDia * 0.68f, 0.0035f, BLACK, InstanceKind::Normal);
        }
        muzzleFrontZ = barrelEnd + 0.033f;
    } else if (muzzle == "choke_wide") {
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, barrelEnd + 0.010f}, barrelDia + 0.0035f, 0.022f, DARK);
            b.cylinderZ({0.0f, by, barrelEnd + 0.022f}, barrelDia + 0.0055f, 0.010f, STEEL);
            b.cylinderZ({0.0f, by, barrelEnd + 0.0265f}, barrelDia * 0.80f, 0.0035f, BLACK, InstanceKind::Normal);
        }
        muzzleFrontZ = barrelEnd + 0.028f;
    } else if (sawedOff) {
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, barrelEnd + 0.002f}, barrelDia * 0.74f, 0.004f, BLACK, InstanceKind::Normal);
        }
        muzzleFrontZ = barrelEnd + 0.004f;
    } else {
        for (float by : {b725_parts::UPPER_Y, b725_parts::LOWER_Y}) {
            b.cylinderZ({0.0f, by, barrelEnd + 0.002f}, barrelDia - 0.0008f, 0.004f, barrelCol);
            b.cylinderZ({0.0f, by, barrelEnd + 0.0042f}, barrelDia * 0.74f, 0.003f, BLACK, InstanceKind::Normal);
        }
        muzzleFrontZ = barrelEnd + 0.006f;
    }
    model.muzzle = b.point({0.0f, b725_parts::UPPER_Y, muzzleFrontZ});

    // --- 7) Underbarrel (docked flush under rounded walnut forend, pivots with barrels!) ---
    const float underZ = sawedOff ? 0.095f : 0.125f;
    Vec3 leftHandLocal{0.0f, -0.005f, underZ};
    if (!underbarrel.empty()) {
        b.steel({0.0f, -0.003f, underZ}, {0.020f, 0.006f, 0.072f}, DARK);
        b.setBasis(hingeRot * offsetBox(M4_UNDERBARREL, {0.0f, -0.005f, underZ}));
        const Vec3 gripHandWorld = b.point(drawUnderbarrel(b, model, underbarrel, 0.0f, wood));
        b.setBasis(hingeRot);
        leftHandLocal = gripHandWorld;
    }
    const bool underbarrelHasWorldHand = !underbarrel.empty();

    // --- 8) Side Rail (compact over-under barrel clamp ahead of forend, pivots with barrels!) ---
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        const float sZ = std::min(0.255f, barrelEnd - 0.032f);
        if (sZ > forendEnd + 0.014f) {
            b.steel({0.0f, 0.0305f, sZ}, {barrelDia + 0.007f, 0.042f, 0.026f}, DARK);
            b.steel({-0.0165f, 0.0235f, sZ}, {0.018f, 0.011f, 0.021f}, STEEL);
        } else {
            b.steel({-0.0195f, 0.020f, sZ}, {0.009f, 0.011f, 0.024f}, DARK);
        }
        b.setBasis(hingeRot * offsetBox(M4_SIDE, {-0.0285f, 0.0235f, sZ}));
        model.sideRail = b.point(drawSideRail(b, side));
        b.setBasis(hingeRot);
    }

    const Vec3 leftHandRest = underbarrelHasWorldHand ? leftHandLocal : b.point(leftHandLocal);

    // --- 9) First-person & Studio Hands + Bore-Aligned Break-Action Shell Loading ---
    if (pose.hands) {
        Vec3 leftHand = leftHandRest;
        if (pose.shell >= 0.0f) {
            const float p = std::clamp(pose.shell, 0.0f, 1.0f);
            const bool twoShells = pose.handAuxAlt > 0.5f;

            auto drawShellInHinge = [&](Vec3 centerLocal) {
                auto fl = b.floating();
                b.cylinderZ(centerLocal, 0.0172f, 0.046f, shellColor, InstanceKind::WeaponPolymer);
                b.cylinderZ(centerLocal + Vec3{0.0f, 0.0f, -0.026f}, 0.0182f, 0.011f, 0xDFB448,
                            InstanceKind::WeaponBare);
                b.cylinderZ(centerLocal + Vec3{0.0f, 0.0f, -0.0320f}, 0.0050f, 0.0018f, PIN, InstanceKind::WeaponBare);
            };

            const Vec3 pouchWorld{-0.115f, -0.165f, -0.025f};
            const Vec3 upperHover{-0.002f, b725_parts::UPPER_Y, b725_parts::BREECH_Z - 0.056f};
            const Vec3 upperSeat{0.0f, b725_parts::UPPER_Y, b725_parts::BREECH_Z - 0.014f};
            const Vec3 lowerHover{-0.002f, b725_parts::LOWER_Y, b725_parts::BREECH_Z - 0.056f};
            const Vec3 lowerSeat{0.0f, b725_parts::LOWER_Y, b725_parts::BREECH_Z - 0.014f};
            const Vec3 gloveBelowModel{-0.042f, -0.052f, 0.016f};
            auto handForShell = [&](Vec3 shLocal) { return b.point(shLocal) + gloveBelowModel; };

            if (!twoShells) {
                const Vec3 handHover = handForShell(upperHover);
                const Vec3 handSeat = handForShell(upperSeat);
                if (p < 0.16f) {
                    leftHand = lerp(leftHandRest, pouchWorld, smoothstep(p / 0.16f));
                } else if (p < 0.36f) {
                    const float u = smoothstep((p - 0.16f) / 0.20f);
                    leftHand = lerp(pouchWorld, handHover, u);
                    if (u > 0.15f) {
                        const Vec3 sh = lerp(Vec3{-0.065f, b725_parts::UPPER_Y - 0.07f, b725_parts::BREECH_Z - 0.095f},
                                             upperHover, u);
                        drawShellInHinge(sh);
                    }
                } else if (p < 0.64f) {
                    const float u = smoothstep((p - 0.36f) / 0.28f);
                    const Vec3 sh = lerp(upperHover, upperSeat, u);
                    leftHand = handForShell(sh);
                    if (p < 0.60f) drawShellInHinge(sh);
                } else {
                    leftHand = lerp(handSeat, leftHandRest, smoothstep((p - 0.64f) / 0.36f));
                }
            } else {
                const Vec3 handUpperHover = handForShell(upperHover);
                const Vec3 handUpperSeat = handForShell(upperSeat);
                const Vec3 handLowerHover = handForShell(lowerHover);
                const Vec3 handLowerSeat = handForShell(lowerSeat);

                if (p < 0.14f) {
                    leftHand = lerp(leftHandRest, pouchWorld, smoothstep(p / 0.14f));
                } else if (p < 0.28f) {
                    const float u = smoothstep((p - 0.14f) / 0.14f);
                    leftHand = lerp(pouchWorld, handUpperHover, u);
                    if (u > 0.12f) {
                        const Vec3 sh1 = lerp(Vec3{-0.065f, b725_parts::UPPER_Y - 0.07f, b725_parts::BREECH_Z - 0.095f},
                                              upperHover, u);
                        drawShellInHinge(sh1);
                        drawShellInHinge(sh1 + Vec3{0.0f, -0.0215f, -0.004f});
                    }
                } else if (p < 0.48f) {
                    const float u = smoothstep((p - 0.28f) / 0.20f);
                    const Vec3 sh1 = lerp(upperHover, upperSeat, u);
                    leftHand = handForShell(sh1);
                    if (p < 0.45f) drawShellInHinge(sh1);
                    // Keep Shell #2 cleanly stacked underneath Shell #1 with zero overlap!
                    drawShellInHinge(lerp(upperHover, lowerHover, 0.35f * u) + Vec3{0.0f, -0.0215f * (1.0f - 0.35f * u), -0.004f});
                } else if (p < 0.58f) {
                    const float u = smoothstep((p - 0.48f) / 0.10f);
                    const Vec3 sh2 = lerp(lerp(upperHover, lowerHover, 0.35f) + Vec3{0.0f, -0.0215f * 0.65f, -0.004f},
                                          lowerHover, u);
                    leftHand = lerp(handUpperSeat, handLowerHover, u);
                    drawShellInHinge(sh2);
                } else if (p < 0.76f) {
                    const float u = smoothstep((p - 0.58f) / 0.18f);
                    const Vec3 sh2 = lerp(lowerHover, lowerSeat, u);
                    leftHand = handForShell(sh2);
                    if (p < 0.73f) drawShellInHinge(sh2);
                } else {
                    leftHand = lerp(handLowerSeat, leftHandRest, smoothstep((p - 0.76f) / 0.24f));
                }
            }
        }
        b.resetBasis();
        drawLongGunHands(b, rightHand, leftHand);
    } else {
        b.resetBasis();
    }
}

Vec3 slotAnchorBrowning725(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.088f, -0.024f};
    case Slot::Muzzle: return {0.0f, 0.030f, 0.620f};
    case Slot::Barrel: return {0.0f, 0.052f, 0.360f};
    case Slot::Underbarrel: return {0.0f, -0.038f, 0.125f};
    case Slot::Magazine: return {-0.028f, 0.022f, -0.056f};
    case Slot::Ammo: return {-0.028f, 0.012f, -0.044f};
    case Slot::SideRail: return {-0.030f, 0.024f, 0.255f};
    case Slot::Stock: return {0.0f, -0.025f, -0.320f};
    case Slot::Grip: return {0.0f, -0.055f, -0.193f};
    case Slot::Trigger: return {0.0f, -0.018f, -0.109f};
    case Slot::ConversionKit: return {0.0f, 0.050f, 0.040f};
    case Slot::Cosmetic: return {0.0f, 0.026f, -0.056f};
    case Slot::Charm: return b725_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
