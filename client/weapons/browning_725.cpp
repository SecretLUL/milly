#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 19. Browning 725 (B725s Over-Under 12-Gauge Break-Action Shotgun)
//     Calibrated from true 90-deg side-profile & close-up receiver/open-breech
//     reference photos:
//     Total length ~106.0 cm (z = -0.445 .. +0.616 m), height ~16.0 cm.
//     Features: sleek rounded walnut stock with cylindrical comb crest & slim
//     contoured hunting wrist/grip, low-profile brushed satin-silver B725s
//     U-channel receiver with diagonal shoulder step letting the glossy blued
//     upper barrel sit proudly exposed above the sidewalls, concentric front
//     hinge knuckle embraced by the curved silver forend iron, sculpted twin
//     rounded top fences with contrasting matte-black teardrop Browning top
//     lever & tang safety, gleaming machined stainless monoblock with twin
//     split V-notched ejectors & wide-open twin chambers (~44 deg break-open),
//     slim rounded barrel-hugging walnut forend, vented top rib, green fiber-
//     optic front bead, bore-aligned first-person shell loading, Sawed-Off
//     Breacher Kit & Double-Trigger Salvo Kit.
// ---------------------------------------------------------------------------

namespace b725_parts {
constexpr float UPPER_Y = 0.0405f;
constexpr float LOWER_Y = 0.0205f;
constexpr float BARREL_DIA = 0.0196f;
constexpr float BREECH_Z = -0.066f;      // rear face of hinged upper barrel & stainless monoblock
constexpr float BARREL_START = -0.008f;  // front of monoblock where lower barrel emerges
constexpr float BARREL_LEN_STD = 0.618f; // z = -0.008 .. +0.610 clean blued twin muzzles

// Sleek low-profile Browning B725s receiver (3.24 cm wide; sidewalls stay low at y = 0.0315 m
// along the front so the glossy blued upper barrel sits exposed above them!)
constexpr float REC_W = 0.0324f;
constexpr float WALL_T = 0.0038f;
constexpr float WALL_X = 0.5f * REC_W - 0.5f * WALL_T; // 0.0143 m (inner channel = 0.0248 m)

// Concentric hinge pin centered in the rounded front receiver knuckle (zero gap with curved forend iron!)
constexpr Vec3 HINGE{0.0f, 0.015f, -0.004f};

// Attachment mount points (Browning 725 local space)
constexpr Vec3 OPTIC{0.0f, 0.058f, -0.024f};
constexpr Vec3 STOCK{0.0f, 0.010f, -0.146f};
constexpr Vec3 GRIP{0.0f, -0.052f, -0.140f};
constexpr Vec3 AMMO_TAG{-0.0186f, 0.012f, -0.044f};
constexpr Vec3 CHARM{-0.0172f, 0.014f, -0.088f};

// Authentic Browning B725s palette (satin silver-nickel receiver + deep blued barrels + rich dark walnut)
constexpr unsigned int WALNUT = 0x68381C;        // rich oil-finished Turkish walnut
constexpr unsigned int WALNUT_DARK = 0x46220F;   // finely checkered walnut grip & forend panels
constexpr unsigned int WALNUT_COMB = 0x723F20;   // raised adjustable comb cheekpiece
constexpr unsigned int REC_SILVER = 0xABB2BA;    // brushed satin silver-nickel B725s receiver
constexpr unsigned int REC_SILVER_HI = 0xC2C8D0; // polished standing breech shoulders & upper tang
constexpr unsigned int BARREL_BLUE = 0x181C22;   // deep glossy blued over-under barrel steel
constexpr unsigned int MONO_STEEL = 0xD2D8E0;    // machined bright stainless barrel monoblock
constexpr unsigned int EJECTOR_STEEL = 0xB4BCC6; // crisp split V-notched ejector/extractor ears
constexpr unsigned int CHAMBER_RING = 0xE2E7EE;  // gleaming polished steel chamber rim collar
constexpr unsigned int CHOKE_GOLD = 0xD4A936;    // gold match trigger & crest finish
} // namespace b725_parts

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

    // --- 1) Sleek low-profile brushed satin-silver B725s receiver (w = 3.24 cm, z = -0.100 .. -0.002) ---
    // Rear standing breech block (z = -0.100 .. -0.067) with sleek barrel-hugging twin rounded top fences
    b.steel({0.0f, 0.0225f, -0.0835f}, {b725_parts::REC_W, 0.042f, 0.033f}, receiver);
    for (float sx : {-1.0f, 1.0f}) {
        b.cylinderZ({sx * 0.0066f, 0.0428f, -0.0830f}, 0.0124f, 0.028f, receiverHi, InstanceKind::WeaponSteel);
    }
    // Smooth tapered rear receiver tang transition into the slim walnut stock cheeks
    b.steel({0.0f, 0.025f, -0.098f}, {0.0272f, 0.032f, 0.022f}, receiver, rotationX(-0.20f));

    // Open U-channel forward receiver cradle (z = -0.068 .. -0.002):
    // Rounded lower receiver belly + LOW satin-silver sidewalls (top y = 0.032 m!) so the glossy blued
    // upper barrel sits proudly exposed above the receiver, with the iconic diagonal shoulder step at z = -0.062!
    b.steel({0.0f, 0.0062f, -0.035f}, {b725_parts::REC_W - 0.002f, 0.010f, 0.066f}, receiver);
    b.cylinderZ({0.0f, 0.0062f, -0.046f}, b725_parts::REC_W - 0.0026f, 0.084f, receiver, InstanceKind::WeaponSteel);
    for (float sx : {-1.0f, 1.0f}) {
        // Low-profile satin-silver sidewall flank (y = 0.007 .. 0.032 -> leaves upper barrel completely exposed!)
        b.steel({sx * b725_parts::WALL_X, 0.0195f, -0.035f}, {b725_parts::WALL_T, 0.025f, 0.066f}, receiver);
        // Signature B725 diagonal shoulder rise from low sidewall (z = -0.056) up to standing breech (z = -0.068)!
        b.wedge({sx * b725_parts::WALL_X, 0.0385f, -0.0625f}, {b725_parts::WALL_T, 0.0155f, 0.013f}, receiverHi,
                Mat4{}, InstanceKind::WeaponSteel);
        // Concentric rounded front receiver knuckle centered right on HINGE (glides flush inside silver forend iron!)
        b.cylinderX({sx * b725_parts::WALL_X, b725_parts::HINGE.y, b725_parts::HINGE.z}, 0.0215f, b725_parts::WALL_T,
                    receiver, InstanceKind::WeaponSteel);
        // Subtle dark engraved "B725s" marking near lower-rear receiver flank
        b.part({sx * (0.5f * b725_parts::REC_W + 0.0003f), 0.0120f, -0.062f}, {0.0008f, 0.0036f, 0.013f}, DARK,
               Mat4{}, InstanceKind::Normal);
    }
    // Deep recessed dark inner action floor + machined standing breech face when broken open
    if (breakRatio > 0.02f) {
        b.part({0.0f, 0.0118f, -0.038f}, {0.0225f, 0.0022f, 0.054f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.bare({0.0f, 0.0295f, -0.0672f}, {0.0235f, 0.036f, 0.0028f}, BOLT_METAL, Mat4{}, Shape::Box);
        b.cylinderZ({0.0f, b725_parts::UPPER_Y, -0.0656f}, 0.0032f, 0.002f, BLACK, InstanceKind::Normal);
        b.cylinderZ({0.0f, b725_parts::LOWER_Y, -0.0656f}, 0.0032f, 0.002f, BLACK, InstanceKind::Normal);
    }
    // Flush steel hinge trunnion pin centered in the front knuckle
    b.cylinderX(b725_parts::HINGE, 0.0095f, b725_parts::REC_W + 0.0014f, PIN, InstanceKind::WeaponBare);
    if (salvoKit) {
        b.cylinderX({0.0f, 0.033f, -0.080f}, 0.0095f, b725_parts::REC_W + 0.0030f, BRONZE, InstanceKind::WeaponBare);
    }

    // Flush inlaid brushed satin-silver upper tang with rounded teardrop tail (matches B725s close-up!)
    // Sits cleanly inlaid on top of the rounded walnut wrist shoulders — clearly visible in ADS, zero blocky edges.
    b.steel({0.0f, 0.0376f, -0.125f}, {0.0114f, 0.0034f, 0.057f}, receiverHi, rotationX(-0.26f));
    b.part({0.0f, 0.0294f, -0.1538f}, {0.0112f, 0.0028f, 0.0112f}, receiverHi, rotationX(-0.26f),
           InstanceKind::WeaponSteel, Shape::Cylinder);
    // Low, flush rounded-oval B725s tang safety selector with subtle central thumb ridge
    b.part({0.0f, 0.0345f, -0.144f}, {0.0056f, 0.0020f, 0.0155f}, DARK, rotationX(-0.26f),
           InstanceKind::WeaponSteel, Shape::Cylinder);
    b.steel({0.0f, 0.0359f, -0.1435f}, {0.0044f, 0.0014f, 0.0040f}, STEEL, rotationX(-0.26f), Shape::Box);

    // Sleek, low, streamlined matte-black Browning top opening lever (flat longitudinal teardrop paddle!)
    {
        const Vec3 leverPivot{0.0f, 0.0480f, -0.094f};
        const float leverRot = -0.58f * std::max(pose.handAux, breakRatio);
        b.setBasis(translation(leverPivot) * rotationY(leverRot) * translation(-leverPivot));
        // Rounded front pivot boss flush behind twin satin-silver fences
        b.cylinderY({0.0f, 0.0480f, -0.094f}, 0.0092f, 0.0034f, DARK, InstanceKind::WeaponSteel);
        // Slim sculpted neck sweeping gently back and slightly left above the silver tang
        b.steel({-0.0009f, 0.0458f, -0.107f}, {0.0040f, 0.0022f, 0.020f}, DARK,
                rotationY(0.11f) * rotationX(-0.26f));
        // Flat elongated teardrop thumb paddle floating cleanly ~1 mm above the silver tang
        b.part({-0.0026f, 0.0426f, -0.1215f}, {0.0062f, 0.0034f, 0.0155f}, DARK,
               rotationY(0.15f) * rotationX(-0.26f), InstanceKind::WeaponSteel, Shape::Cylinder);
        b.resetBasis();
    }

    // Slim matte-black oval trigger guard & curved gold match trigger
    const float guardBack = salvoKit ? -0.138f : -0.132f;
    b.steel({0.0f, 0.0010f, -0.104f}, {0.0165f, 0.0056f, salvoKit ? 0.082f : 0.074f}, DARK);
    b.arc({0.0f, 0.0005f, -0.074f}, {0.0f, -0.045f, 0.5f * (-0.074f + guardBack)}, {0.0f, 0.0005f, guardBack},
          salvoKit ? 0.0120f : 0.0100f, 0.0038f, 12, DARK);
    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    const unsigned int triggerFinish = trigCol ? trigCol : b725_parts::CHOKE_GOLD;
    if (salvoKit) {
        b.bare({0.0f, -0.0105f, -0.102f}, {0.0048f, 0.016f, 0.0042f}, triggerFinish, rotationX(-0.20f), Shape::Box);
        b.bare({0.0f, -0.0105f, -0.118f}, {0.0048f, 0.016f, 0.0042f}, triggerFinish, rotationX(-0.24f), Shape::Box);
        b.bare({0.0f, -0.0065f, -0.110f}, {0.0035f, 0.0035f, 0.018f}, BRONZE, Mat4{}, Shape::Box);
    } else {
        b.bare({0.0f, -0.0110f, -0.109f}, {0.0044f, 0.0165f, 0.0044f}, triggerFinish, rotationX(-0.22f), Shape::Box);
    }

    model.ejectionPort = {0.018f, 0.064f, -0.036f};

    // --- 2) Sculpted slim walnut stock head, rounded wrist, curved hunting pistol grip & rounded Pro Trap comb ---
    Vec3 rightHand{0.004f, -0.038f, -0.168f};
    if (stock.empty()) {
        const bool ergoGrip = grip == "grip_ergonomic";
        const float gripW = ergoGrip ? 0.0320f : 0.0272f;

        // Sleek sculpted walnut stock head flush against scalloped satin-silver receiver
        b.polymer({0.0f, 0.0185f, -0.116f}, {0.0296f, 0.034f, 0.050f}, wood, rotationX(-0.18f));
        // Rounded cylindrical top shoulders framing the inlaid satin-silver upper tang (just ~1.5 mm below tang crest)
        b.part({0.0f, 0.0296f, -0.122f}, {0.0272f, 0.056f, 0.0185f}, wood, rotationX(0.5f * PI - 0.26f),
               InstanceKind::WeaponPolymer, Shape::Cylinder);
        // Slim sculpted hunting wrist/neck (cylindrical oval cross-section, zero harsh corners!)
        b.part({0.0f, 0.0065f, -0.165f}, {0.0246f, 0.066f, 0.029f}, wood, rotationX(0.5f * PI - 0.44f),
               InstanceKind::WeaponPolymer, Shape::Cylinder);
        b.polymer({0.0f, 0.0045f, -0.162f}, {0.0248f, 0.029f, 0.058f}, wood, rotationX(-0.42f));

        if (sawedOff) {
            b.polymer({0.0f, -0.032f, -0.200f}, {gripW, 0.074f, 0.041f}, wood, rotationX(0.54f));
            b.cylinderX({0.0f, -0.056f, -0.222f}, 0.036f, gripW, wood, InstanceKind::WeaponPolymer);
            b.polymer({0.0f, -0.032f, -0.202f}, {gripW + 0.0020f, 0.052f, 0.028f}, woodDark, rotationX(0.54f));
            b.bare({0.0f, -0.064f, -0.234f}, {0.026f, 0.0065f, 0.032f}, b725_parts::CHOKE_GOLD, rotationX(0.54f));
            rightHand = {0.004f, -0.034f, -0.184f};
        } else {
            b.polymer({0.0f, -0.036f, -0.193f}, {gripW, 0.078f, 0.041f}, wood, rotationX(0.28f));
            b.cylinderX({0.0f, -0.068f, -0.198f}, 0.028f, gripW, wood, InstanceKind::WeaponPolymer);
            b.polymer({0.0f, -0.035f, -0.194f}, {gripW + 0.0020f, 0.060f, 0.030f}, woodDark, rotationX(0.28f));

            if (pose.stockVisible) {
                b.polymer({0.0f, -0.017f, -0.316f}, {0.0294f, 0.052f, 0.228f}, wood, rotationX(-0.04f));
                b.polymer({0.0f, -0.057f, -0.322f}, {0.0290f, 0.048f, 0.214f}, wood, rotationX(-0.165f));
                b.wedge({0.0f, -0.068f, -0.326f}, {0.0288f, 0.062f, 0.210f}, wood, rotationX(PI - 0.04f),
                        InstanceKind::WeaponPolymer);
                b.polymer({0.0f, -0.036f, -0.218f}, {0.0280f, 0.056f, 0.048f}, wood, rotationX(0.10f));

                // Adjustable Pro Trap comb with SMOOTH ROUNDED CYLINDRICAL CREST
                b.steel({0.0f, 0.0102f, -0.318f}, {0.0240f, 0.0044f, 0.164f}, PIN, rotationX(-0.04f));
                b.polymer({0.0f, 0.0175f, -0.316f}, {0.0274f, 0.0125f, 0.172f}, woodComb, rotationX(-0.04f));
                b.part({0.0f, 0.0218f, -0.316f}, {0.0262f, 0.172f, 0.0135f}, woodComb, rotationX(0.5f * PI - 0.04f),
                       InstanceKind::WeaponPolymer, Shape::Cylinder);
                b.cylinderX({0.0f, 0.0180f, -0.232f}, 0.0175f, 0.0258f, woodComb, InstanceKind::WeaponPolymer);
                b.part({0.0f, 0.008f, -0.216f}, {0.0252f, 0.036f, 0.022f}, wood, rotationX(0.5f * PI - 0.35f),
                       InstanceKind::WeaponPolymer, Shape::Cylinder);
                b.polymer({0.0f, 0.005f, -0.414f}, {0.0292f, 0.022f, 0.034f}, wood, rotationX(-0.04f));
                b.part({0.0f, 0.014f, -0.412f}, {0.0272f, 0.034f, 0.012f}, wood, rotationX(0.5f * PI - 0.04f),
                       InstanceKind::WeaponPolymer, Shape::Cylinder);
                b.cylinderX({0.0147f, 0.002f, -0.278f}, 0.0048f, 0.0020f, PIN, InstanceKind::WeaponBare);
                b.cylinderX({0.0147f, -0.001f, -0.356f}, 0.0048f, 0.0020f, PIN, InstanceKind::WeaponBare);

                b.polymer({0.0f, -0.045f, -0.436f}, {0.0310f, 0.114f, 0.018f}, RUBBER, rotationX(-0.075f));
                for (int i = 0; i < 5; ++i) {
                    const float f = static_cast<float>(i);
                    b.polymer({0.0f, -0.088f + 0.021f * f, -0.4445f + 0.0016f * f}, {0.0260f, 0.0038f, 0.0030f},
                              BLACK, rotationX(-0.075f), Shape::Box);
                }
            }
        }

        if (grip == "grip_tape" || grip == "grip_quick_ads" || grip == "grip_control") {
            const unsigned int tapeCol =
                (grip == "grip_quick_ads") ? 0xC83A28 : ((grip == "grip_control") ? 0x262B33 : 0x8F7F5E);
            const float tapePitch = sawedOff ? 0.54f : 0.28f;
            const int bands = (grip == "grip_control") ? 4 : 3;
            for (int i = 0; i < bands; ++i) {
                const float fi = static_cast<float>(i);
                const float step = (grip == "grip_control") ? 0.0145f : 0.019f;
                const float gy = -0.016f - step * fi;
                const float gz = (sawedOff ? -0.188f : -0.186f) - (sawedOff ? 0.0095f : 0.0046f) * fi;
                b.polymer({0.0f, gy, gz}, {gripW + 0.0038f, (grip == "grip_control") ? 0.0075f : 0.0095f, 0.044f},
                          tapeCol, rotationX(tapePitch));
            }
        }
    } else {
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
    const float forendEnd = sawedOff ? 0.168f : 0.214f;
    const float forendStart = 0.008f; // starts flush right ahead of the curved silver forend iron!
    const float forendLen = forendEnd - forendStart;
    const float forendCenterZ = 0.5f * (forendStart + forendEnd);

    const Mat4 hingeRot = translation(b725_parts::HINGE) * rotationX(breakAngle) * translation(-b725_parts::HINGE);
    b.setBasis(hingeRot);

    // Machined bright stainless-steel lower barrel monoblock (2.34 cm wide, glides cleanly inside 2.48 cm U-channel!)
    // Tucked snugly behind the low satin-silver sidewalls when closed, swings prominently UP & OUT when broken open!
    b.bare({0.0f, 0.0225f, -0.0315f}, {0.0234f, 0.023f, 0.066f}, b725_parts::MONO_STEEL, Mat4{}, Shape::Box);
    // Lower monoblock hinge hook engaging the steel hinge pin cleanly
    b.bare({0.0f, 0.014f, -0.004f}, {0.0224f, 0.015f, 0.018f}, b725_parts::MONO_STEEL, Mat4{}, Shape::Box);

    // Glossy blued UPPER BARREL runs all the way back to BREECH_Z (-0.066) so it sits proudly EXPOSED
    // above the low satin-silver receiver sidewalls — exact signature B725s profile from Ammar's close-ups!
    const float upperFullLen = barrelEnd - b725_parts::BREECH_Z;
    b.cylinderZ({0.0f, b725_parts::UPPER_Y, b725_parts::BREECH_Z + 0.5f * upperFullLen}, barrelDia, upperFullLen,
                barrelCol);
    // Blued steel breech side-skirts between upper barrel & top of low silver receiver wall
    b.steel({0.0f, 0.0340f, -0.0340f}, {barrelDia + 0.0024f, 0.0095f, 0.056f}, barrelCol);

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

    // Matching curved satin-silver forend iron wrapping concentrically around the receiver knuckle!
    b.steel({0.0f, 0.0185f, 0.007f}, {0.0318f, 0.027f, 0.012f}, receiver);
    b.cylinderZ({0.0f, 0.0175f, 0.007f}, 0.0312f, 0.012f, receiver, InstanceKind::WeaponSteel);

    // Sleek rounded barrel-hugging walnut Trap forend (3.25 cm rounded cylinder profile, zero boxy ledges!)
    b.cylinderZ({0.0f, 0.0185f, forendCenterZ}, 0.0324f, forendLen - 0.004f, wood, InstanceKind::WeaponPolymer);
    b.polymer({0.0f, 0.0250f, forendCenterZ}, {0.0308f, 0.0185f, forendLen - 0.008f}, wood);
    b.cylinderX({0.0f, 0.0195f, forendEnd - 0.009f}, 0.0322f, 0.0312f, wood, InstanceKind::WeaponPolymer);
    b.polymer({0.0f, 0.0180f, forendCenterZ + 0.004f}, {0.0332f, 0.0150f, forendLen * 0.66f}, woodDark);

    // Stepped ventilated top trap rib running along the entire exposed blued upper barrel!
    const float ribY = b725_parts::UPPER_Y + 0.5f * barrelDia + 0.0045f;
    const float ribStart = b725_parts::BREECH_Z + 0.004f;
    const float ribEnd = barrelEnd - 0.004f;
    const float ribLen = ribEnd - ribStart;
    b.steel({0.0f, ribY, 0.5f * (ribStart + ribEnd)}, {0.0102f, 0.0032f, ribLen}, ribCol, Mat4{}, Shape::Box);
    const int ribPosts = std::max(6, static_cast<int>(ribLen / 0.044f));
    for (int i = 0; i <= ribPosts; ++i) {
        const float pz = ribStart + 0.008f + (ribLen - 0.016f) * (static_cast<float>(i) / static_cast<float>(ribPosts));
        b.steel({0.0f, ribY - 0.0030f, pz}, {0.0078f, 0.0052f, 0.0095f}, ribCol, Mat4{}, Shape::Box);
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
    b.steel({0.0f, ribY + 0.0024f, frontBeadZ}, {0.0052f, 0.0034f, 0.014f}, DARK, Mat4{}, Shape::Box);
    b.part({0.0f, ribY + 0.0044f, frontBeadZ}, {0.0032f, 0.0028f, 0.011f}, 0x62FF42, Mat4{}, InstanceKind::Emissive);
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
    Vec3 leftHandLocal{0.0f, -0.003f, underZ};
    if (!underbarrel.empty()) {
        b.steel({0.0f, 0.001f, underZ}, {0.020f, 0.006f, 0.072f}, DARK);
        b.setBasis(hingeRot * offsetBox(M4_UNDERBARREL, {0.0f, -0.001f, underZ}));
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
