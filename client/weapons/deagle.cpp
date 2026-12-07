#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 10. Desert Eagle (.50 AE): brushed stainless steel look with massive
//     polygonal barrel block, 4-slot compensator ports, milled top &
//     underbarrel Picatinny rails, rear slide with angled serrations,
//     thumb safety wing with red dot, spur hammer, long beavertail,
//     squared trigger guard & black wrap-around grip
// ---------------------------------------------------------------------------

namespace deagle {
const float BARREL_Y = 0.022f, BARREL_START = 0.188f, SCALE = 0.72f;
const Vec3 OPTIC{0.0f, 0.0385f, 0.112f};
const Vec3 SIDE{0.0f, -0.0135f, 0.125f};
const Vec3 AMMO_TAG{-0.016f, -0.002f, 0.088f};
const Vec3 CHARM{-0.0145f, 0.002f, 0.046f};
} // namespace deagle

void buildDeagle(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    // Authentic brushed stainless steel: rich metallic silver-gray
    unsigned int metalLight = 0x9CA5B0, metalMid = 0x848E9A, metalDark = 0x6B7480;
    if (camoed) {
        metalLight = t.colorOf(Slot::Cosmetic, POLYMER);
        metalDark = darken(metalLight, 0.74f);
        b.applyCamo(metalLight, metalDark, t.pattern());
        metalMid = b.tone(metalLight, 0.90f);
    }
    const InstanceKind metalKind = camoed ? InstanceKind::WeaponSteel : InstanceKind::WeaponBare;
    auto metal = [&](Vec3 center, Vec3 size, unsigned int color, const Mat4& rot = Mat4{},
                     Shape shape = Shape::Bevel) { b.part(center, size, color, rot, metalKind, shape); };
    auto metalWedge = [&](Vec3 center, Vec3 size, unsigned int color, const Mat4& rot = Mat4{}) {
        b.part(center, size, color, rot, metalKind, Shape::Wedge);
    };
    auto metalCylZ = [&](Vec3 center, float diameter, float length, unsigned int color) {
        b.cylinderZ(center, diameter, length, color, metalKind);
    };

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool hunting = conv == "carbine_kit";
    const bool rapid357 = conv == "deagle_357";
    const std::string& barrel = t.model(Slot::Barrel);

    // --- Fixed polygonal Desert Eagle barrel block (stays stationary on shot!) --
    float barrelExtra = 0.0f;
    if (barrel == "barrel_long") barrelExtra = 0.068f;
    else if (barrel == "barrel_carbon") barrelExtra = -0.014f;
    else if (barrel == "barrel_heavy") barrelExtra = 0.036f;
    if (hunting) barrelExtra += 0.075f;
    if (rapid357) barrelExtra += 0.036f;
    const float barrelEnd = deagle::BARREL_START + barrelExtra;
    const float splitZ = 0.036f; // seam between fixed barrel block in front and moving slide behind
    const float chinStart = barrelEnd - 0.017f;
    const float blockWidth = barrel == "barrel_heavy" ? 0.0345f : 0.0305f;
    const float railStart = 0.068f;
    const float railEnd = barrelEnd - 0.031f;

    // 1) Massive flat lower barrel block body up to angled muzzle nose
    metal({0.0f, 0.0165f, 0.5f * (splitZ + chinStart)}, {blockWidth, 0.019f, chinStart - splitZ}, metalLight);
    // Upper muzzle nose (full to barrelEnd) + signature angled chin bevel below
    metal({0.0f, 0.0215f, 0.5f * (chinStart + barrelEnd)}, {blockWidth, 0.013f, barrelEnd - chinStart}, metalLight);
    metalWedge({0.0f, 0.0110f, 0.5f * (chinStart + barrelEnd)}, {blockWidth - 0.001f, 0.0085f, barrelEnd - chinStart},
               metalMid, rotationX(PI));
    // Fine horizontal edge line on both sides of barrel block (typical Mark XIX step)
    for (float side : {-1.0f, 1.0f}) {
        b.part({side * (0.5f * blockWidth + 0.0004f), 0.0235f, 0.5f * (splitZ + barrelEnd - 0.004f)},
               {0.0008f, 0.0016f, barrelEnd - splitZ - 0.006f}, camoed ? BLACK : 0x4A515B, Mat4{}, InstanceKind::Normal);
    }

    // 2) Polygonally beveled top spine (from railStart to barrelEnd)
    const float spineL = barrelEnd - railStart;
    const float spineZ = 0.5f * (railStart + barrelEnd);
    metal({0.0f, 0.0305f, spineZ}, {0.0210f, 0.0115f, spineL}, metalLight);
    for (float side : {-1.0f, 1.0f}) {
        metal({side * (0.5f * blockWidth - 0.0038f), 0.0292f, spineZ}, {0.0065f, 0.0125f, spineL - 0.002f},
              metalMid, rotationZ(side * 0.44f));
    }
    // 3) Smooth, slightly recessed cylindrical barrel bridge right behind rail
    const float bridgeL = railStart - splitZ;
    const float bridgeZ = 0.5f * (splitZ + railStart);
    metalCylZ({0.0f, 0.0268f, bridgeZ}, 0.0218f, bridgeL + 0.004f, metalLight);
    metal({0.0f, 0.0245f, bridgeZ}, {blockWidth - 0.003f, 0.012f, bridgeL}, metalMid);
    // Gentle angled transition from round chamber up into top rail
    metalWedge({0.0f, 0.0332f, railStart - 0.004f}, {0.020f, 0.0065f, 0.010f}, metalMid);

    // 4) Integrated milled top Picatinny rail on barrel block (steel lugs with dark slots)
    const float railL = std::max(0.045f, railEnd - railStart);
    b.steel({0.0f, 0.0365f, 0.5f * (railStart + railEnd)}, {0.0175f, 0.0030f, railL},
            camoed ? DARK : 0x454C55, Mat4{}, Shape::Box);
    for (float z = railStart + 0.005f; z <= railEnd - 0.003f; z += 0.0125f) {
        metal({0.0f, 0.0386f, z}, {0.0195f, 0.0040f, 0.0072f}, metalLight, Mat4{}, Shape::Box);
        b.part({0.0f, 0.0382f, z + 0.0062f}, {0.0185f, 0.0028f, 0.0036f}, BLACK, Mat4{}, InstanceKind::Normal);
    }

    // 5) Integrated compensator ports at front of barrel block (oversized twin-port comp on .357 Rapid-Comp Kit)
    if (rapid357) {
        const float compStart = barrelEnd - 0.039f;
        // Machined dark steel twin-port compensator sleeve around front of barrel block (stops 2mm shy of muzzle crown)
        b.steel({0.0f, 0.0225f, compStart + 0.0185f}, {blockWidth + 0.0028f, 0.0265f, 0.037f}, DARK);
        for (float pz : {compStart + 0.0095f, compStart + 0.0265f}) {
            b.part({0.0f, 0.0245f, pz}, {blockWidth + 0.0044f, 0.0125f, 0.0095f}, BLACK, Mat4{}, InstanceKind::Normal);
            b.part({0.0f, 0.0362f, pz}, {0.0135f, 0.0028f, 0.0085f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
        // Central steel baffle bridge between the twin ports (proud above sleeve to avoid coplanar top)
        metal({0.0f, 0.0225f, compStart + 0.0180f}, {blockWidth + 0.0038f, 0.0290f, 0.0055f}, metalLight);
    } else {
        const float portStart = barrelEnd - 0.0265f;
        for (int i = 0; i < 4; ++i) {
            const float pz = portStart + 0.0058f * static_cast<float>(i);
            b.part({0.0f, 0.0298f, pz}, {blockWidth + 0.0008f, 0.0105f, 0.0028f}, BLACK, rotationX(0.18f),
                   InstanceKind::Normal);
            for (float side : {-1.0f, 1.0f}) {
                b.part({side * 0.0072f, 0.0358f, pz + 0.0008f}, {0.0048f, 0.0034f, 0.0028f}, BLACK, rotationX(0.16f),
                       InstanceKind::Normal);
            }
        }
    }

    // 6) .50 AE muzzle, crown & gas piston plug in front
    metalCylZ({0.0f, deagle::BARREL_Y, barrelEnd - 0.001f}, 0.0185f, 0.004f, metalDark);
    b.cylinderZ({0.0f, deagle::BARREL_Y, barrelEnd + 0.0012f}, 0.0132f, 0.004f, BLACK, InstanceKind::Normal);
    b.cylinderZ({0.0f, 0.0105f, barrelEnd - 0.010f}, 0.0085f, 0.006f, DARK); // front gas plug

    // 7) Black underbarrel Picatinny rail with milled cross grooves
    const float uRailStart = 0.078f;
    const float uRailEnd = chinStart - 0.002f;
    if (uRailEnd > uRailStart + 0.02f) {
        const float uCenter = 0.5f * (uRailStart + uRailEnd);
        const float uLen = uRailEnd - uRailStart;
        b.steel({0.0f, -0.0038f, uCenter}, {0.0205f, 0.0055f, uLen}, DARK);
        for (float z = uRailStart + 0.004f; z <= uRailEnd - 0.004f; z += 0.0088f) {
            b.steel({0.0f, -0.0078f, z}, {0.0195f, 0.0042f, 0.0046f}, 0x26292E, Mat4{}, Shape::Box);
        }
    }

    if (hunting) {
        // Continuous hunting barrel shroud with side cooling slots
        metal({0.0f, 0.005f, spineZ + 0.010f}, {blockWidth - 0.003f, 0.018f, spineL - 0.022f}, metalDark);
        for (int i = 0; i < 4; ++i) {
            b.part({0.0f, 0.0252f, 0.118f + 0.028f * static_cast<float>(i)}, {blockWidth + 0.0022f, 0.0065f, 0.011f},
                   BLACK, Mat4{}, InstanceKind::Normal);
        }
    }

    // --- Rear moving slide (recoils backward on shot!) ----------------------
    const float slideStroke = 0.042f * pose.bolt;
    const Mat4 slideOffset = translation({0.0f, 0.0f, -slideStroke});
    if (pose.bolt > 0.0f) {
        // Exposed bare rotating bolt + guide rods when slide is open
        b.cylinderZ({0.0f, deagle::BARREL_Y, 0.026f}, 0.0175f, 0.056f, BOLT_METAL, InstanceKind::WeaponBare);
        b.cylinderZ({-0.006f, 0.009f, 0.032f}, 0.005f, 0.044f, PIN, InstanceKind::WeaponBare);
        b.cylinderZ({0.006f, 0.009f, 0.032f}, 0.005f, 0.044f, PIN, InstanceKind::WeaponBare);
        b.setBasis(slideOffset);
    }
    const float slideBack = -0.052f;
    const float slideLen = splitZ - slideBack; // 88 mm
    const float slideCenter = 0.5f * (slideBack + splitZ);
    // Main slide body + polygonal upper bevels + flat crown
    metal({0.0f, 0.0185f, slideCenter}, {0.0325f, 0.0215f, slideLen}, metalLight);
    metal({0.0f, 0.0325f, slideCenter + 0.002f}, {0.0225f, 0.0105f, slideLen - 0.006f}, metalLight);
    for (float side : {-1.0f, 1.0f}) {
        metal({side * 0.0124f, 0.0308f, slideCenter + 0.002f}, {0.0070f, 0.0125f, slideLen - 0.008f},
              metalMid, rotationZ(side * 0.44f));
        if (rapid357) {
            // Precision longitudinal slide flutes on upper bevels & crown (clear of rear serrations)
            b.part({side * 0.0148f, 0.0315f, slideCenter + 0.008f}, {0.0018f, 0.0038f, 0.042f}, BLACK,
                   rotationZ(side * 0.44f), InstanceKind::Normal);
            b.part({side * 0.0062f, 0.0381f, slideCenter + 0.004f}, {0.0032f, 0.0012f, 0.048f}, BLACK, Mat4{},
                   InstanceKind::Normal);
        }
    }
    // Angled rear slide face (aligned with serrations) + firing pin channel
    metal({0.0f, 0.0215f, slideBack - 0.001f}, {0.0295f, 0.024f, 0.009f}, metalMid, rotationX(0.22f));
    b.part({0.0f, 0.0195f, slideBack - 0.0055f}, {0.0115f, 0.016f, 0.003f}, BLACK, rotationX(0.22f),
           InstanceKind::Normal); // rear hammer cutout

    // 10 crisp, forward-canting Desert Eagle serrations (both sides!)
    for (int i = 0; i < 10; ++i) {
        const float gz = -0.044f + 0.0063f * static_cast<float>(i);
        const bool underSafety = i < 4;
        const float height = underSafety ? 0.0125f : 0.0235f;
        const float yCenter = underSafety ? 0.0135f : 0.0195f;
        b.part({0.0f, yCenter, gz}, {0.0335f, height, 0.0021f}, camoed ? BLACK : 0x454D57, rotationX(0.22f),
               InstanceKind::Normal);
    }

    // Prominent ambidextrous black thumb safety wing with red fire dot
    for (float side : {-1.0f, 1.0f}) {
        b.cylinderX({side * 0.0172f, 0.0275f, -0.0375f}, 0.0115f, 0.0045f, DARK);
        b.cylinderX({side * 0.0196f, 0.0275f, -0.0375f}, 0.0048f, 0.0015f, PIN, InstanceKind::WeaponBare);
        b.steel({side * 0.0174f, 0.0285f, -0.0265f}, {0.0046f, 0.0080f, 0.022f}, DARK, rotationX(-0.08f));
        metal({side * 0.0158f, 0.0245f, -0.031f}, {0.0020f, 0.013f, 0.022f}, metalLight, Mat4{}, Shape::Box);
        b.cylinderX({side * 0.0170f, 0.0212f, -0.0270f}, 0.0038f, 0.0014f, 0xD8221E, InstanceKind::Normal); // red dot
        b.cylinderX({side * 0.0170f, 0.0212f, -0.0345f}, 0.0028f, 0.0012f, 0x565C64, InstanceKind::Normal); // detent
    }

    // Right-side ejection port with bare bolt face
    b.part({0.0158f, 0.0235f, 0.022f}, {0.0026f, 0.0145f, 0.028f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0148f, 0.0235f, 0.020f}, {0.0020f, 0.0110f, 0.018f}, BOLT_METAL, Mat4{}, Shape::Box);
    b.resetBasis();
    model.ejectionPort = {0.018f, 0.027f, 0.028f};

    // Exposed curved black spur hammer at rear
    b.steel({0.0f, 0.0165f, -0.0565f}, {0.0075f, 0.018f, 0.011f}, DARK, rotationX(-0.52f));
    b.steel({0.0f, 0.0255f, -0.0625f}, {0.0080f, 0.0075f, 0.012f}, 0x26292E, rotationX(-0.98f));

    // --- Continuous stainless steel frame, beavertail & squared trigger guard -
    metal({0.0f, 0.0025f, 0.060f}, {0.0285f, 0.0120f, 0.224f}, metalLight);
    b.part({0.0f, 0.0078f, 0.058f}, {0.0296f, 0.0015f, 0.220f}, BLACK, Mat4{}, InstanceKind::Normal);
    // Slim, gracefully curved stainless beavertail
    metal({0.0f, 0.0038f, -0.061f}, {0.0225f, 0.0052f, 0.030f}, metalLight, rotationX(-0.12f));
    metalWedge({0.0f, -0.0012f, -0.056f}, {0.0220f, 0.0095f, 0.026f}, metalMid, rotationZ(PI));

    // Chunky squared Desert Eagle trigger guard (stainless) with clean transitions
    metal({0.0f, -0.0345f, 0.039f}, {0.0155f, 0.0062f, 0.056f}, metalMid);                    // bottom
    metal({0.0f, -0.0185f, 0.066f}, {0.0155f, 0.0335f, 0.0072f}, metalMid, rotationX(0.14f)); // front
    metalWedge({0.0f, -0.0055f, 0.073f}, {0.0160f, 0.0095f, 0.012f}, metalMid, rotationX(PI)); // front transition
    metalWedge({0.0f, -0.0325f, 0.009f}, {0.0160f, 0.0080f, 0.012f}, metalMid, rotationZ(PI)); // grip transition

    // Curved black trigger (upgraded trigger anodized accent)
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    const unsigned int triggerColor = triggerAccent ? triggerAccent : DARK;
    b.steel({0.0f, -0.0135f, 0.030f}, {0.0062f, 0.0135f, 0.0062f}, triggerColor, rotationX(-0.14f));
    b.steel({0.0f, -0.0240f, 0.033f}, {0.0062f, 0.0135f, 0.0058f}, triggerColor, rotationX(-0.48f));
    if (triggerAccent) {
        b.cylinderX({-0.0148f, -0.003f, 0.030f}, 0.0075f, 0.003f, triggerAccent);
    }

    // Black frame controls (takedown lever, slide catch, magazine release)
    b.cylinderX({0.0f, -0.0035f, 0.063f}, 0.0085f, 0.0310f, DARK); // takedown pin above trigger guard
    b.steel({-0.0155f, 0.0035f, 0.068f}, {0.0036f, 0.0065f, 0.016f}, DARK); // takedown latch left
    b.steel({-0.0156f, 0.0020f, 0.006f}, {0.0038f, 0.0072f, 0.036f}, DARK); // long slide catch lever
    b.steel({-0.0164f, 0.0038f, -0.006f}, {0.0046f, 0.0048f, 0.014f}, 0x282B30); // slide catch thumb shelf
    b.cylinderX({-0.0155f, -0.0245f, 0.014f}, 0.0085f, 0.0042f, DARK); // round magazine release

    // --- Ergonomic grip: stainless core + full black wrap-around panels ----
    const Mat4 gripTilt = rotationX(0.21f);
    const std::string& grip = t.model(Slot::Grip);
    // Visible stainless grip frame: slim silver front strap + curved backstrap + magwell collar
    metal({0.0f, -0.059f, -0.015f}, {0.0285f, 0.114f, 0.053f}, metalLight, gripTilt);
    metal({0.0f, -0.012f, -0.041f}, {0.0225f, 0.022f, 0.018f}, metalMid, rotationX(-0.22f));
    metal({0.0f, -0.114f, -0.0265f}, {0.0320f, 0.0110f, 0.0585f}, metalLight, gripTilt);

    // Full black textured wrap-around grip panels (reach up to frame & wrap around backstrap)
    b.polymer({0.0f, -0.056f, -0.019f}, {0.0352f, 0.104f, 0.0465f}, 0x1A1C20, gripTilt);
    b.polymer({0.0f, -0.072f, -0.042f}, {0.0335f, 0.074f, 0.014f}, 0x1A1C20, rotationX(0.11f));
    b.part({0.0f, -0.058f, -0.040f}, {0.0310f, 0.098f, 0.015f}, 0x1A1C20, gripTilt, InstanceKind::WeaponPolymer,
           Shape::Cylinder); // rounded black wrap-around backstrap
    // Signature diagonal band + round emblem medallion + grip screw
    b.polymer({0.0f, -0.058f, -0.019f}, {0.0364f, 0.013f, 0.045f}, 0x26292F, gripTilt * rotationX(-0.48f),
              Shape::Box);
    b.cylinderX({0.0f, -0.056f, -0.018f}, 0.0180f, 0.0370f, 0x22252A, InstanceKind::WeaponPolymer);
    b.cylinderX({0.0f, -0.088f, -0.040f}, 0.0052f, 0.0362f, PIN, InstanceKind::WeaponBare); // grip screw

    if (grip == "grip_tape") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.021f * static_cast<float>(i), -0.010f - 0.0045f * static_cast<float>(i)},
                      {0.0382f, 0.0105f, 0.0560f}, 0x8F7F5E, gripTilt);
        }
        b.polymer({-0.0155f, -0.003f, -0.014f}, {0.0045f, 0.010f, 0.028f}, 0x8F7F5E);
    } else if (grip == "grip_quick_ads") {
        for (int i = 0; i < 4; ++i) {
            b.polymer({0.0f, -0.034f - 0.021f * static_cast<float>(i), -0.010f - 0.0045f * static_cast<float>(i)},
                      {0.0382f, 0.0095f, 0.0560f}, 0xC83A28, gripTilt);
        }
        b.polymer({-0.0155f, -0.003f, -0.014f}, {0.0045f, 0.009f, 0.028f}, 0xC83A28);
    } else if (grip == "grip_ergonomic") {
        b.polymer({0.0f, -0.059f, -0.042f}, {0.0348f, 0.092f, 0.015f}, RUBBER, gripTilt);
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.038f - 0.022f * static_cast<float>(i), 0.012f - 0.0046f * static_cast<float>(i)},
                      {0.026f, 0.0065f, 0.006f}, RUBBER, gripTilt);
        }
    } else if (grip == "grip_control") {
        // Full-coverage rubberized control grip with thicker profile, finger grooves & 1st-person thumb pad
        b.polymer({0.0f, -0.058f, -0.017f}, {0.0390f, 0.102f, 0.0545f}, RUBBER, gripTilt);
        b.polymer({0.0f, -0.058f, -0.018f}, {0.0415f, 0.072f, 0.036f}, 0x282C33, gripTilt);
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.038f - 0.022f * f, 0.0135f - 0.0046f * f}, {0.032f, 0.0080f, 0.0085f}, DARK, gripTilt);
        }
        // Dark rubber thumb pad on left frame above grip (visible in first-person!)
        b.polymer({-0.0155f, -0.003f, -0.014f}, {0.0048f, 0.012f, 0.032f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0181f, -0.003f, -0.023f + 0.009f * static_cast<float>(i)}, {0.0014f, 0.0085f, 0.0030f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // --- Magazine (7 standard, 10 extended, 5 compact) -------------------------
    const float drop = pose.magDrop;
    const Vec3 magOffset{0.0f, -0.17f * drop, -0.036f * drop};
    const std::size_t beforeMag = model.parts.size();
    if (drop > 0.01f) {
        b.steel(Vec3{0.0f, -0.070f, -0.017f} + magOffset, {0.024f, 0.104f, 0.043f}, DARK, gripTilt);
    }
    if (t.model(Slot::Magazine) == "mag_extended") {
        b.steel(Vec3{0.0f, -0.138f, -0.032f} + magOffset, {0.026f, 0.044f, 0.046f}, DARK, gripTilt);
        b.steel(Vec3{0.0f, -0.161f, -0.037f} + magOffset, {0.032f, 0.010f, 0.053f}, STEEL, gripTilt);
    } else if (t.model(Slot::Magazine) == "mag_compact") {
        b.steel(Vec3{0.0f, -0.120f, -0.027f} + magOffset, {0.028f, 0.005f, 0.048f}, DARK, gripTilt);
    } else if (t.model(Slot::Magazine) == "mag_fast") {
        // Standard magazine with flared rubberized fast-reload bumper & sculpted accent Ranger pull loop
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        const float gA = 0.21f;
        const Vec3 down{0.0f, -std::cos(gA), -std::sin(gA)};
        const Vec3 fwd{0.0f, -std::sin(gA), std::cos(gA)};
        const Vec3 bp = Vec3{0.0f, -0.124f, -0.0280f} + magOffset;
        b.polymer(bp, {0.0365f, 0.014f, 0.059f}, RUBBER, gripTilt);
        b.polymer(bp + down * 0.012f + fwd * 0.014f, {0.019f, 0.015f, 0.0055f}, LOOP_ACCENT, gripTilt);
        b.polymer(bp + down * 0.012f - fwd * 0.014f, {0.019f, 0.015f, 0.0055f}, LOOP_ACCENT, gripTilt);
        b.polymer(bp + down * 0.020f, {0.021f, 0.006f, 0.034f}, LOOP_ACCENT, gripTilt);
    } else {
        // Flat black Desert Eagle floorplate (or +3 .357 competition bumper on rapid357 kit)
        if (rapid357) {
            b.steel(Vec3{0.0f, -0.126f, -0.029f} + magOffset, {0.031f, 0.016f, 0.052f}, DARK, gripTilt);
            b.steel(Vec3{0.0f, -0.133f, -0.031f} + magOffset, {0.033f, 0.005f, 0.054f}, STEEL, gripTilt);
        } else {
            b.steel(Vec3{0.0f, -0.121f, -0.027f} + magOffset, {0.030f, 0.0065f, 0.051f}, DARK, gripTilt);
        }
    }
    if (pose.magRemoved) model.parts.resize(beforeMag);

    // --- Muzzle & shoulder stock -----------------------------------------------
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, deagle::BARREL_Y, barrelEnd}, deagle::SCALE));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        model.muzzle = {0.0f, deagle::BARREL_Y, barrelEnd + 0.005f};
    }
    if (t.model(Slot::Stock) == "shoulder_stock" && pose.stockVisible) {
        b.steel({0.0f, -0.054f, -0.062f}, {0.026f, 0.032f, 0.032f}, DARK);
        b.cylinderZ({0.013f, -0.054f, -0.162f}, 0.009f, 0.20f, STEEL);
        b.cylinderZ({-0.013f, -0.054f, -0.162f}, 0.009f, 0.20f, STEEL);
        b.polymer({0.0f, -0.064f, -0.264f}, {0.036f, 0.095f, 0.022f}, RUBBER);
    }

    // --- Optic (on fixed barrel rail!) or angled combat sights -----------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        const float ySight = 0.0385f;
        const float rearZ = -0.032f - slideStroke;
        const float frontZ = barrelEnd - 0.0095f;
        // Beveled black combat rear sight (base + two ears + ramps)
        b.steel({0.0f, ySight + 0.0018f, rearZ + 0.002f}, {0.021f, 0.0036f, 0.014f}, DARK, Mat4{}, Shape::Box);
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * 0.0074f, ySight + 0.0068f, rearZ}, {0.0058f, 0.0095f, 0.0085f}, DARK, Mat4{},
                    Shape::Box);
            b.wedge({side * 0.0074f, ySight + 0.0068f, rearZ + 0.0075f}, {0.0056f, 0.0092f, 0.0075f}, DARK,
                    rotationY(PI)); // angled front ramp of rear sight
            b.part({side * 0.0074f, ySight + 0.0072f, rearZ - 0.0049f}, {0.0023f, 0.0023f, 0.0012f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
        }
        // Angled black ramp front sight at muzzle + glowing orange dot (flush on barrel block)
        b.steel({0.0f, ySight + 0.0020f, frontZ}, {0.0044f, 0.0156f, 0.0085f}, DARK, Mat4{}, Shape::Box);
        b.wedge({0.0f, ySight + 0.0046f, frontZ + 0.0068f}, {0.0042f, 0.0086f, 0.0065f}, DARK, rotationY(PI));
        b.part({0.0f, ySight + 0.0074f, frontZ - 0.0050f}, {0.0026f, 0.0026f, 0.0015f}, 0xFF6B2B, Mat4{},
               InstanceKind::Emissive);
        model.sightHeight = ySight + 0.0074f;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, deagle::OPTIC, (optic == "red_dot_mini" || optic == "optic_micro") ? 1.05f : 0.84f));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- Ammo tag, side rail, charm --------------------------------------------
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, deagle::AMMO_TAG, deagle::SCALE));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }
    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    b.setBasis(offsetBox(M4_SIDE, deagle::SIDE, 0.82f, rotationZ(-0.5f * PI)));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, deagle::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt, 0.85f);
    }

    // --- Two-handed pistol grip ------------------------------------------------
    if (pose.hands) {
        const Mat4 pRot = rotationX(0.21f);
        b.polymer({0.004f, -0.060f, -0.022f}, {0.048f, 0.072f, 0.056f}, GLOVE, pRot);
        b.polymer({0.027f, -0.058f, -0.014f}, {0.007f, 0.050f, 0.024f}, KNUCKLE, pRot);
        const float handDrop = pose.handDrop >= 0.0f ? pose.handDrop : drop;
        Vec3 handOff = Vec3{0.010f, -0.155f, -0.036f} * handDrop;
        if (pose.handCharging > 0.0f) {
            handOff = lerp(handOff, Vec3{0.022f, 0.112f, -0.044f - slideStroke}, pose.handCharging);
        }
        b.polymer(Vec3{-0.028f, -0.062f, -0.002f} + handOff, {0.032f, 0.068f, 0.060f}, GLOVE, pRot);
        b.polymer(Vec3{-0.044f, -0.060f, 0.006f} + handOff, {0.006f, 0.046f, 0.026f}, KNUCKLE, pRot);
        const Vec3 left = Vec3{-0.022f, -0.070f, -0.006f} + Vec3{0.02f, -0.10f, -0.04f} * drop + handOff;
        drawPlayerForearm(b, left + Vec3{-0.060f, -0.080f, -0.185f}, rotationY(0.35f) * rotationX(-0.45f), 0.32f, 0.058f,
                          true);
        drawPlayerForearm(b, {0.062f, -0.145f, -0.195f}, rotationY(-0.32f) * rotationX(-0.45f), 0.32f, 0.058f, false);
    }
}

Vec3 slotAnchorDeagle(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.076f, 0.112f};
    case Slot::Muzzle: return {0.0f, deagle::BARREL_Y, 0.215f};
    case Slot::Barrel: return {0.0f, 0.048f, 0.165f};
    case Slot::Magazine: return {0.0f, -0.135f, -0.030f};
    case Slot::Ammo: return {-0.018f, -0.002f, 0.088f};
    case Slot::Stock: return {0.0f, -0.058f, -0.145f};
    case Slot::Grip: return {0.0f, -0.074f, -0.020f};
    case Slot::SideRail: return {0.0f, -0.030f, 0.125f};
    case Slot::Trigger: return {0.0f, -0.024f, 0.032f};
    case Slot::ConversionKit: return {0.0f, 0.052f, 0.045f};
    case Slot::Cosmetic: return {0.0f, 0.016f, 0.115f};
    case Slot::Charm: return deagle::CHARM + Vec3{-0.014f, -0.010f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
