#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 4. Pistol (Glock 17 Gen 4): blocky Tenifer steel slide with 7 crisp rear
//    serrations, flat nose, white U-notch rear sight, seamless polymer frame
//    with universal rail, smooth beavertail, 2 Gen 4 frame pins, Safe-Action
//    trigger & contoured RTF4 grip
// ---------------------------------------------------------------------------

namespace pistol_parts {
const float BARREL_Y = 0.0198f, BARREL_START = 0.148f, SCALE = 0.70f;
const Vec3 OPTIC{0.0f, 0.0322f, -0.004f};
const Vec3 SIDE{0.0f, -0.0185f, 0.112f};
const Vec3 AMMO_TAG{-0.0124f, 0.001f, 0.088f};
const Vec3 CHARM{-0.0123f, 0.000f, 0.052f};
} // namespace pistol_parts

void buildPistol(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    unsigned int frame = 0x1D1F23, slide = 0x282B30;
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    if (camoed) {
        frame = t.colorOf(Slot::Cosmetic, POLYMER);
        slide = darken(frame, 0.68f);
        b.applyCamo(frame, slide, t.pattern());
    }
    const unsigned int slideDark = camoed ? b.tone(slide, 0.86f) : 0x1E2126;
    const unsigned int frameTexture = camoed ? b.tone(frame, 0.78f) : 0x15171A;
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
        // Slightly tilted barrel + bare ejection port + recoil spring guide rod
        b.cylinderZ({0.0f, pistol_parts::BARREL_Y + 0.0012f, pistol_parts::BARREL_START - 0.022f}, 0.0132f, 0.048f, 0x23262C,
                    InstanceKind::WeaponSteel);
        b.steel({0.0f, 0.0235f, 0.072f}, {0.0175f, 0.012f, 0.030f}, 0x2A2E35, Mat4{}, Shape::Box);
        b.cylinderZ({0.0f, 0.0100f, pistol_parts::BARREL_START - 0.014f}, 0.0062f, 0.030f, PIN, InstanceKind::WeaponBare);
        b.setBasis(slideOffset);
    }

    // Main slide body (flat sides, straight front, no pointed nose)
    b.steel({0.0f, 0.0188f, 0.053f}, {0.0256f, 0.0214f, 0.190f}, slide, Mat4{}, Shape::Bevel);
    // Flat top crown + subtle 45-deg upper slide bevels left/right
    b.steel({0.0f, 0.0298f, 0.053f}, {0.0212f, 0.0034f, 0.188f}, slide, Mat4{}, Shape::Bevel);
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.0108f, 0.0285f, 0.053f}, {0.0044f, 0.0044f, 0.188f}, slideDark,
                rotationZ(side * 0.25f * PI), Shape::Box);
    }
    // Slide backplate (flush in rear)
    b.steel({0.0f, 0.0188f, -0.0416f}, {0.0180f, 0.0185f, 0.0024f}, DARK, Mat4{}, Shape::Box);
    b.part({0.0f, 0.0185f, -0.0424f}, {0.0125f, 0.0024f, 0.0014f}, seam, Mat4{}, InstanceKind::Normal);

    // Exactly 7 crisp rear Gen 4 serrations (no front serrations!)
    for (int i = 0; i < 7; ++i) {
        b.part({0.0f, 0.0188f, -0.0355f + 0.0052f * static_cast<float>(i)}, {0.0262f, 0.0185f, 0.0017f}, seam, Mat4{},
               InstanceKind::Normal);
    }

    // Right/top ejection port with dark Glock barrel hood & extractor claw
    b.part({0.0068f, 0.0256f, 0.068f}, {0.0145f, 0.0110f, 0.035f}, seam, Mat4{}, InstanceKind::Normal);
    b.steel({0.0045f, 0.0266f, 0.069f}, {0.0155f, 0.0095f, 0.030f}, raceGun ? 0xD4A848 : 0x2D3138, Mat4{}, Shape::Box);
    b.steel({0.0128f, 0.0218f, 0.038f}, {0.0018f, 0.0044f, 0.015f}, PIN, Mat4{}, Shape::Box);

    if (raceGun) {
        // Competition Race-Gun ported match slide cutouts + TiN gold barrel peeking through + front serrations
        for (float side : {-1.0f, 1.0f}) {
            b.part({side * 0.0131f, 0.0205f, 0.106f}, {0.0014f, 0.0095f, 0.034f}, seam, Mat4{}, InstanceKind::Normal);
            b.bare({side * 0.0136f, 0.0205f, 0.106f}, {0.0008f, 0.0062f, 0.028f}, 0xD4A848, Mat4{}, Shape::Box);
            // Forward slide grip serrations
            for (int i = 0; i < 4; ++i) {
                b.part({side * 0.0131f, 0.0185f, 0.128f + 0.0042f * static_cast<float>(i)}, {0.0010f, 0.0155f, 0.0014f},
                       seam, Mat4{}, InstanceKind::Normal);
            }
        }
        // Top lightening window exposing gold match barrel
        b.part({0.0f, 0.0319f, 0.106f}, {0.0115f, 0.0012f, 0.032f}, seam, Mat4{}, InstanceKind::Normal);
        b.bare({0.0f, 0.0324f, 0.106f}, {0.0084f, 0.0008f, 0.026f}, 0xD4A848, Mat4{}, Shape::Box);
    }

    b.resetBasis();
    model.ejectionPort = {0.015f, 0.027f, 0.065f};

    // --- 2) Seamless polymer frame, dust cover, universal rail & tang --------
    // Upper polymer frame + solid inner bridge core (zero air gap between slide & frame!)
    b.polymer({0.0f, 0.0008f, 0.0518f}, {0.0246f, 0.0145f, 0.1895f}, frame);
    b.part({0.0f, 0.0078f, 0.0525f}, {0.0212f, 0.0095f, 0.1870f}, seam, Mat4{}, InstanceKind::Normal);
    b.part({0.0f, 0.0082f, 0.0525f}, {0.0250f, 0.0012f, 0.1885f}, seam, Mat4{}, InstanceKind::Normal);

    // Visible round recoil spring cap in front under barrel
    b.cylinderZ({0.0f, 0.0102f, 0.1476f}, 0.0086f, 0.0036f, PIN, InstanceKind::WeaponBare);

    // Front dust cover with universal rail, 1 cross slot & gentle front bevel nose
    b.polymer({0.0f, -0.0045f, 0.1010f}, {0.0234f, 0.0095f, 0.0700f}, frame);
    b.wedge({0.0f, -0.0045f, 0.1412f}, {0.0232f, 0.0095f, 0.0105f}, frame, rotationX(PI), InstanceKind::WeaponPolymer);
    for (float side : {-1.0f, 1.0f}) {
        b.part({side * 0.0114f, -0.0052f, 0.114f}, {0.0014f, 0.0020f, 0.056f}, seam, Mat4{}, InstanceKind::Normal);
    }
    b.part({0.0f, -0.0088f, 0.118f}, {0.0238f, 0.0024f, 0.0042f}, seam, Mat4{}, InstanceKind::Normal);

    // Smoothly curved Gen 4 beavertail (tang) without any sharp step into backstrap
    b.polymer({0.0f, 0.0046f, -0.0430f}, {0.0222f, 0.0058f, 0.0090f}, frame);
    b.cylinderX({0.0f, 0.0046f, -0.0466f}, 0.0056f, 0.0216f, frame, InstanceKind::WeaponPolymer);
    b.wedge({0.0f, -0.0005f, -0.0435f}, {0.0216f, 0.0070f, 0.0065f}, frame, rotationZ(PI), InstanceKind::WeaponPolymer);
    b.polymer({0.0f, -0.0010f, -0.0285f}, {0.0228f, 0.0100f, 0.0260f}, frame);

    // Authentic controls & pins
    // Slide lock recessed in frame pocket + tabs on both sides
    b.part({0.0f, -0.0005f, 0.063f}, {0.0252f, 0.0068f, 0.0082f}, seam, Mat4{}, InstanceKind::Normal);
    b.steel({0.0f, -0.0005f, 0.063f}, {0.0266f, 0.0050f, 0.0056f}, STEEL, Mat4{}, Shape::Box);
    // Two frame pins above trigger (locking block pin + trigger pin)
    b.cylinderX({0.0f, 0.0022f, 0.046f}, 0.0033f, 0.0252f, 0x3A3F47, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.0042f, 0.041f}, 0.0042f, 0.0252f, 0x3A3F47, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.0042f, 0.041f}, 0.0020f, 0.0255f, seam, InstanceKind::Normal);
    // Guard rib & serrated slide stop lever on left
    b.polymer({-0.0124f, -0.0028f, 0.006f}, {0.0022f, 0.0042f, 0.024f}, frame);
    b.steel({-0.0130f, 0.0018f, 0.008f}, {0.0028f, 0.0050f, 0.016f}, STEEL, Mat4{}, Shape::Box);
    // Enlarged rectangular Gen 4 mag release on left cleanly inside grip contour
    const float GRIP_ANGLE = 0.34f; // ~19.5 deg Glock grip angle
    const Mat4 gripTilt = rotationX(GRIP_ANGLE);
    b.polymer({-0.0126f, -0.0225f, -0.0020f}, {0.0024f, 0.0088f, 0.0068f}, DARK, gripTilt);
    for (int i = 0; i < 3; ++i) {
        b.part({-0.0136f, -0.0225f, -0.0038f + 0.0018f * static_cast<float>(i)}, {0.0007f, 0.0074f, 0.0008f}, seam,
               gripTilt, InstanceKind::Normal);
    }
    // Rear trigger-housing pin at top of backstrap
    b.cylinderX({0.0f, -0.0165f, -0.032f}, 0.0036f, 0.0252f, 0x3A3F47, InstanceKind::WeaponBare);

    // --- 3) Contoured Glock 17 Gen 4 grip (finger grooves, palm swell, RTF4) -
    b.polymer({0.0f, -0.0075f, -0.0245f}, {0.0228f, 0.0170f, 0.0230f}, frame, gripTilt);
    b.polymer({0.0f, -0.0115f, -0.006f}, {0.0246f, 0.0185f, 0.044f}, frame);
    b.polymer({0.0f, -0.049f, -0.020f}, {0.0256f, 0.090f, 0.0435f}, frame, gripTilt);

    // Characteristic Glock backstrap ("Glock hump" / smooth palm swell)
    b.part({0.0f, -0.049f, -0.0365f}, {0.0226f, 0.086f, 0.013f}, frame, gripTilt, InstanceKind::WeaponPolymer,
           Shape::Cylinder);
    b.part({0.0f, -0.068f, -0.0415f}, {0.0218f, 0.042f, 0.013f}, frame, rotationX(0.28f), InstanceKind::WeaponPolymer,
           Shape::Cylinder);

    // Two softly embedded Gen 4 finger-groove ribs in front -> three subtle ergonomic finger recesses
    b.cylinderX({0.0f, -0.044f, 0.0022f}, 0.0082f, 0.0226f, frame, InstanceKind::WeaponPolymer);
    b.cylinderX({0.0f, -0.065f, -0.0052f}, 0.0082f, 0.0226f, frame, InstanceKind::WeaponPolymer);
    b.cylinderX({0.0f, -0.086f, -0.0122f}, 0.0068f, 0.0226f, frame, InstanceKind::WeaponPolymer);

    // Flush Gen 4 RTF side panels (0.45 mm relief) + subtle frame emblem panel
    b.polymer({0.0f, -0.052f, -0.021f}, {0.0265f, 0.066f, 0.030f}, frameTexture, gripTilt);
    for (int i = 0; i < 6; ++i) {
        const float yOff = -0.030f - 0.0095f * static_cast<float>(i);
        const float zOff = -0.013f - 0.0034f * static_cast<float>(i);
        b.part({0.0f, yOff, zOff}, {0.0268f, 0.0015f, 0.026f}, seam, gripTilt, InstanceKind::Normal);
    }
    b.polymer({0.0f, -0.076f, -0.0405f}, {0.0273f, 0.012f, 0.011f}, frame, gripTilt);
    if (raceGun) {
        // Flared competition aluminum magwell funnel seated flush around Glock grip heel
        b.steel({0.0f, -0.0885f, -0.0338f}, {0.0325f, 0.0115f, 0.0505f}, STEEL, gripTilt);
        b.steel({0.0f, -0.0935f, -0.0355f}, {0.0355f, 0.0055f, 0.0545f}, DARK, gripTilt);
    }

    const std::string& grip = t.model(Slot::Grip);
    if (grip == "grip_tape") {
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.030f - 0.0175f * f, -0.013f - 0.0062f * f}, {0.0276f, 0.0090f, 0.0455f}, 0x8F7F5E,
                      gripTilt);
        }
        b.polymer({-0.0126f, -0.001f, -0.016f}, {0.0030f, 0.0085f, 0.024f}, 0x8F7F5E);
    } else if (grip == "grip_quick_ads") {
        for (int i = 0; i < 4; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.030f - 0.0175f * f, -0.013f - 0.0062f * f}, {0.0276f, 0.0082f, 0.0455f}, 0xC83A28,
                      gripTilt);
        }
        b.polymer({-0.0126f, -0.001f, -0.016f}, {0.0030f, 0.0080f, 0.024f}, 0xC83A28);
    } else if (grip == "grip_ergonomic") {
        // Bulky Gen 4 beavertail backstrap
        b.polymer({0.0f, -0.046f, -0.042f}, {0.0245f, 0.078f, 0.014f}, b.tone(frame, 0.85f), gripTilt);
        b.polymer({0.0f, 0.003f, -0.048f}, {0.0225f, 0.008f, 0.016f}, b.tone(frame, 0.85f));
        b.polymer({0.0f, -0.052f, 0.004f}, {0.0250f, 0.054f, 0.006f}, b.tone(frame, 0.78f), gripTilt);
    } else if (grip == "grip_control") {
        // Full-coverage rubberized control grip overmold with pronounced finger grooves & 1st-person thumb pad
        b.polymer({0.0f, -0.051f, -0.021f}, {0.0295f, 0.080f, 0.0475f}, RUBBER, gripTilt);
        b.polymer({0.0f, -0.052f, -0.022f}, {0.0315f, 0.058f, 0.030f}, 0x282C33, gripTilt);
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.035f - 0.018f * f, 0.0040f - 0.0064f * f}, {0.026f, 0.0070f, 0.0075f}, DARK, gripTilt);
        }
        // Dark rubber thumb pad on left frame above grip (visible in first-person!)
        b.polymer({-0.0128f, -0.001f, -0.016f}, {0.0038f, 0.0100f, 0.028f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0149f, -0.001f, -0.024f + 0.008f * static_cast<float>(i)}, {0.0012f, 0.0070f, 0.0028f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // --- 4) Squared Glock trigger guard & Safe-Action trigger with safety blade ---
    b.polymer({0.0f, -0.0325f, 0.0390f}, {0.0136f, 0.0056f, 0.062f}, frame);
    b.polymer({0.0f, -0.0190f, 0.0685f}, {0.0136f, 0.0285f, 0.0062f}, frame, rotationX(0.08f));
    b.wedge({0.0f, -0.0075f, 0.0730f}, {0.0138f, 0.0085f, 0.0110f}, frame, rotationX(PI), InstanceKind::WeaponPolymer);

    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    const unsigned int triggerColor = triggerAccent ? triggerAccent : DARK;
    b.steel({0.0f, -0.0135f, 0.0385f}, {0.0054f, 0.0140f, 0.0056f}, triggerColor, rotationX(-0.20f));
    b.steel({0.0f, -0.0220f, 0.0415f}, {0.0054f, 0.0130f, 0.0052f}, triggerColor, rotationX(-0.44f));
    b.steel({0.0f, -0.0205f, 0.0430f}, {0.0024f, 0.0110f, 0.0034f},
            triggerAccent ? (t.model(Slot::Trigger) == "match_trigger" ? 0xE84B3Cu : triggerAccent) : 0x2C3036u,
            rotationX(-0.40f));
    if (triggerAccent) {
        b.cylinderX({-0.0126f, -0.0042f, 0.041f}, 0.0068f, 0.0030f, triggerAccent);
    }

    // --- 5) Flush magazine (moves exactly along GRIP_ANGLE) ----------------
    const float drop = pose.magDrop;
    const Vec3 magOffset =
        Vec3{0.0f, -0.150f * std::cos(GRIP_ANGLE) * drop, -0.150f * std::sin(GRIP_ANGLE) * drop};
    const std::string& magazine = t.model(Slot::Magazine);
    const std::size_t beforeMag = model.parts.size();
    if (drop > 0.01f) {
        b.steel(Vec3{0.0f, -0.056f, -0.022f} + magOffset, {0.0205f, 0.088f, 0.0355f}, DARK, gripTilt);
    }
    if (magazine == "drum") {
        b.polymer(Vec3{0.0f, -0.106f, -0.040f} + magOffset, {0.0225f, 0.040f, 0.0385f}, DARK, gripTilt);
        const Vec3 m = Vec3{0.0f, -0.152f, -0.049f} + magOffset;
        b.cylinderZ(m, 0.090f, 0.048f, DARK);
        b.cylinderZ(m, 0.093f, 0.008f, STEEL);                                                     // center reinforcement ring
        b.cylinderZ(m + Vec3{0.0f, 0.0f, 0.025f}, 0.062f, 0.005f, STEEL);                          // front plate
        b.cylinderZ(m + Vec3{0.0f, 0.0f, 0.028f}, 0.024f, 0.004f, DARK);                           // front hub
        b.cylinderZ(m + Vec3{0.0f, 0.0f, -0.025f}, 0.062f, 0.005f, STEEL);                         // rear cover plate
        b.cylinderZ(m + Vec3{0.0f, 0.0f, -0.0285f}, 0.028f, 0.005f, DARK);                         // rear winder boss
        b.cylinderZ(m + Vec3{0.0f, 0.0f, -0.031f}, 0.014f, 0.004f, PIN, InstanceKind::WeaponBare); // winding key
    } else if (magazine == "mag_compact") {
        b.polymer(Vec3{0.0f, -0.0940f, -0.0358f} + magOffset, {0.0255f, 0.0060f, 0.0430f}, RUBBER, gripTilt);
        b.steel(Vec3{0.0f, -0.0985f, -0.0372f} + magOffset, {0.0195f, 0.0036f, 0.0320f}, 0xC83A28, gripTilt);
    } else if (magazine == "mag_fast") {
        // Standard 17-round magazine with flared fast-reload bumper & sculpted accent Ranger pull loop
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        const Vec3 down{0.0f, -std::cos(GRIP_ANGLE), -std::sin(GRIP_ANGLE)};
        const Vec3 fwd{0.0f, -std::sin(GRIP_ANGLE), std::cos(GRIP_ANGLE)};
        b.polymer(Vec3{0.0f, -0.0928f, -0.0355f} + magOffset, {0.0222f, 0.0055f, 0.0385f}, 0x141619, gripTilt);
        const Vec3 bp = Vec3{0.0f, -0.1000f, -0.0375f} + magOffset;
        b.polymer(bp, {0.0310f, 0.0115f, 0.0510f}, RUBBER, gripTilt);
        b.polymer(bp + down * 0.010f + fwd * 0.011f, {0.0170f, 0.0130f, 0.0050f}, LOOP_ACCENT, gripTilt);
        b.polymer(bp + down * 0.010f - fwd * 0.011f, {0.0170f, 0.0130f, 0.0050f}, LOOP_ACCENT, gripTilt);
        b.polymer(bp + down * 0.017f, {0.0190f, 0.0052f, 0.0280f}, LOOP_ACCENT, gripTilt);
    } else if (!magazine.empty()) {
        // 33-round Glock stick magazine along GRIP_ANGLE + +2 baseplate
        b.polymer(Vec3{0.0f, -0.118f, -0.0445f} + magOffset, {0.0228f, 0.056f, 0.0395f}, DARK, gripTilt);
        b.polymer(Vec3{0.0f, -0.146f, -0.0540f} + magOffset, {0.0272f, 0.009f, 0.0460f}, 0x1B1D22, gripTilt);
    } else {
        b.polymer(Vec3{0.0f, -0.0928f, -0.0355f} + magOffset, {0.0222f, 0.0055f, 0.0385f}, 0x141619, gripTilt);
        b.polymer(Vec3{0.0f, -0.0982f, -0.0365f} + magOffset, {0.0266f, 0.0076f, 0.0450f}, 0x1B1D22, gripTilt);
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
    float railY = 0.0322f, sightZ = -0.031f, frontSightZ = 0.1375f;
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
        b.steel({0.0f, -0.0045f, 0.132f}, {0.0258f, 0.0125f, 0.042f}, DARK);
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
        b.steel({0.0f, -0.068f, -0.049f}, {0.022f, 0.026f, 0.024f}, DARK);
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
            b.steel({0.0f, -0.0110f, 0.112f}, {0.0195f, 0.0065f, 0.034f}, DARK);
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
            b.polymer({0.004f, -0.049f, -0.026f}, {0.044f, 0.068f, 0.052f}, GLOVE, pRot);
            b.polymer({0.025f, -0.047f, -0.018f}, {0.007f, 0.048f, 0.022f}, KNUCKLE, pRot);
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
            b.polymer({0.004f, -0.049f, -0.026f}, {0.044f, 0.068f, 0.052f}, GLOVE, pRot);
            b.polymer({0.025f, -0.047f, -0.018f}, {0.007f, 0.048f, 0.022f}, KNUCKLE, pRot);
            const float handDrop = pose.handDrop >= 0.0f ? pose.handDrop : drop;
            Vec3 handOff = Vec3{0.010f, -0.142f * std::cos(GRIP_ANGLE), -0.142f * std::sin(GRIP_ANGLE)} * handDrop;
            if (pose.handCharging > 0.0f) {
                const Vec3 onSlide = Vec3{0.020f, 0.098f, -0.024f - slideStroke};
                handOff = lerp(handOff, onSlide, pose.handCharging);
            }
            b.polymer(Vec3{-0.026f, -0.052f, -0.004f} + handOff, {0.030f, 0.064f, 0.056f}, GLOVE, pRot);
            b.polymer(Vec3{-0.041f, -0.050f, 0.004f} + handOff, {0.006f, 0.044f, 0.024f}, KNUCKLE, pRot);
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
