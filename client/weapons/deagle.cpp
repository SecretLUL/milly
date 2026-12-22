#include "client/weapons/builder.h"
#include "client/weapons/loft.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 10. Desert Eagle Mark XIX (.50 AE): calibrated from a true 90-deg side profile
//     (1 px = 0.122 mm, 273 mm overall). Brushed stainless steel with the signature
//     triangular barrel block, integrated Picatinny rail and 4-port muzzle brake, slide
//     arms running along the barrel, slanted serrations, safety wing with red dot, long
//     beavertail, curved trigger guard and lofted black wrap-around grip.
// ---------------------------------------------------------------------------

namespace deagle {
const float BARREL_Y = 0.0286f, BARREL_START = 0.1946f, SCALE = 0.72f;
const Vec3 OPTIC{0.0f, 0.0402f, 0.112f};
const Vec3 SIDE{0.0f, -0.0125f, 0.130f};
const Vec3 AMMO_TAG{-0.0160f, 0.0085f, 0.100f};
const Vec3 CHARM{-0.0146f, -0.0030f, 0.046f};

// Outer grip contour incl. steel front strap (pos = y, hi/lo = front/back edge z), used for grip sleeves.
constexpr LoftRing GRIP_HULL[] = {
    {-20.0f, 18.7f, -42.3f, 37.0f, 9.0f, 11.0f}, {-30.0f, 20.6f, -42.0f, 37.0f, 9.0f, 11.0f},
    {-36.0f, 21.5f, -43.4f, 37.0f, 9.0f, 11.0f}, {-41.0f, 18.4f, -45.2f, 37.0f, 9.0f, 11.0f},
    {-45.0f, 14.5f, -46.8f, 37.0f, 9.0f, 11.0f}, {-50.0f, 12.5f, -48.9f, 37.0f, 9.0f, 11.0f},
    {-60.0f, 10.7f, -53.1f, 37.0f, 9.0f, 11.0f}, {-70.0f, 8.7f, -56.6f, 37.0f, 9.0f, 11.0f},
    {-80.0f, 6.8f, -58.7f, 37.0f, 9.0f, 11.0f},  {-93.0f, 5.8f, -59.2f, 37.0f, 9.0f, 11.0f},
};
} // namespace deagle

void buildDeagle(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    // Authentic brushed stainless steel: rich metallic silver-gray
    unsigned int metalLight = 0x787B7F, metalMid = 0x65686C, metalDark = 0x4C4F53;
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

    // --- Fixed barrel block (stays stationary on shot!) ----------------------
    float barrelExtra = 0.0f;
    if (barrel == "barrel_long") barrelExtra = 0.068f;
    else if (barrel == "barrel_carbon") barrelExtra = -0.014f;
    else if (barrel == "barrel_heavy") barrelExtra = 0.036f;
    if (hunting) barrelExtra += 0.075f;
    if (rapid357) barrelExtra += 0.036f;
    const float barrelEnd = deagle::BARREL_START + barrelExtra;
    const float zE = barrelEnd / LOFT_MM;                                    // muzzle face in mm
    const float zM = zE - 30.8f;                                             // seam slide arms / muzzle block
    const float hw = barrel == "barrel_heavy" ? 18.6f : 17.6f;               // half width of slide arms & muzzle block
    const float facetX = hw - 0.6f, facetY = 22.8f, ridgeX = 8.6f, ridgeY = 38.2f; // slanted barrel flanks
    const float facetTilt = std::atan2(facetX - ridgeX, ridgeY - facetY);
    const unsigned int shadow = camoed ? BLACK : 0x2A2C2F;

    // 1) Round chamber section, then the triangular block with slanted flanks up to the muzzle
    metalCylZ({0.0f, 0.0287f, 0.0530f}, 0.0258f, 0.0400f, metalLight);
    metalCylZ({0.0f, 0.0287f, 0.0610f}, 0.0264f, 0.0012f, metalDark);
    {
        const LoftRing ridge[] = {{68.0f, ridgeY, 12.0f, 2.0f * ridgeX, 0.0f, 0.0f},
                                  {zE - 0.4f, ridgeY, 12.0f, 2.0f * ridgeX, 0.0f, 0.0f}};
        loftZ(b, ridge, metalLight, metalKind);
        constexpr int SCOOP = 12;
        const auto ellipse = [&](int i) { // height ratio 0..1 on the flank and start z of the scoop edge
            const float a = 0.5f * PI * (1.0f - static_cast<float>(i) / SCOOP);
            return std::pair<float, float>{1.0f - std::sin(a), 86.0f - 18.0f * std::cos(a)};
        };
        for (float side : {-1.0f, 1.0f}) {
            facetZ(b, side, facetX, facetY, ridgeX, ridgeY, 86.0f, zE - 0.6f, metalLight, metalKind);
            // Scooped transition: the flank fans out of the round chamber along a quarter ellipse
            for (int i = 0; i < SCOOP; ++i) {
                const auto [t0, z0] = ellipse(i);
                const auto [t1, z1] = ellipse(i + 1);
                facetZ(b, side, facetX + (ridgeX - facetX) * t0, facetY + (ridgeY - facetY) * t0,
                       facetX + (ridgeX - facetX) * t1, facetY + (ridgeY - facetY) * t1, 0.5f * (z0 + z1), 86.2f, metalLight,
                       metalKind);
            }
        }
    }
    // 2) Milled top Picatinny rail: lugs directly on the ridge, solid sight base at the muzzle
    {
        metal({0.0f, 0.0390f, 0.5f * (68.0f + 82.0f) * LOFT_MM}, {0.0168f, 0.0032f, 0.0140f}, metalLight, Mat4{}, Shape::Box);
        for (float z = 87.0f; z + 5.4f < zE - 39.0f; z += 10.4f) {
            metal({0.0f, 0.0390f, (z + 2.7f) * LOFT_MM}, {0.0168f, 0.0032f, 0.0054f}, metalLight, Mat4{}, Shape::Box);
        }
        metal({0.0f, 0.0390f, 0.5f * (zE - 35.2f + zE - 0.6f) * LOFT_MM}, {0.0168f, 0.0032f, 0.0346f}, metalLight, Mat4{},
              Shape::Box);
        b.part({0.0f, 0.0380f, 0.5f * (81.0f + zE - 34.0f) * LOFT_MM}, {0.0150f, 0.0010f, (zE - 115.0f) * LOFT_MM}, shadow,
               Mat4{}, InstanceKind::Normal);
    }
    // 3) Muzzle block below the flanks: wide shoulder, bevelled belly and slanted chin
    {
        const LoftRing shoulder[] = {{zM, 23.2f, 15.0f, 2.0f * hw, 0.0f, 0.0f}, {zE - 1.8f, 23.2f, 15.0f, 2.0f * hw, 0.0f, 0.0f},
                                     {zE - 0.2f, 23.2f, 19.6f, 2.0f * hw - 1.0f, 0.0f, 0.0f}};
        loftZ(b, shoulder, metalLight, metalKind);
        const LoftRing chin[] = {{zM, 16.0f, 3.0f, 2.0f * hw - 4.4f, 0.0f, 0.0f}, {zE - 7.2f, 16.0f, 2.2f, 2.0f * hw - 4.4f, 0.0f, 0.0f},
                                 {zE - 3.2f, 16.0f, 10.6f, 2.0f * hw - 4.4f, 0.0f, 0.0f},
                                 {zE - 1.4f, 16.0f, 15.0f, 2.0f * hw - 4.4f, 0.0f, 0.0f}};
        loftZ(b, chin, metalMid, metalKind);
        for (float side : {-1.0f, 1.0f}) {
            facetZ(b, side, hw, 15.2f, hw - 2.4f, 3.2f, zM, zE - 6.8f, metalMid, metalKind);
        }
        b.part({0.0f, 0.0130f, (zM - 0.1f) * LOFT_MM}, {2.0f * (hw - 0.4f) * LOFT_MM, 0.0190f, 0.0012f}, BLACK, Mat4{},
               InstanceKind::Normal); // parting line to the slide arms
        b.cylinderZ({0.0f, 0.0036f, (zE - 15.4f) * LOFT_MM}, 0.0086f, 0.0080f, DARK); // gas plug under the muzzle block
    }
    // 4) Integrated muzzle brake: four rounded ports through each flank (twin-port comp on the .357 kit)
    if (rapid357) {
        const float compStart = barrelEnd - 0.0390f;
        const float cw = 2.0f * hw * LOFT_MM;
        b.steel({0.0f, 0.0225f, compStart + 0.0185f}, {cw + 0.0028f, 0.0400f, 0.0370f}, DARK);
        for (float pz : {compStart + 0.0095f, compStart + 0.0265f}) {
            b.part({0.0f, 0.0265f, pz}, {cw + 0.0044f, 0.0150f, 0.0095f}, BLACK, Mat4{}, InstanceKind::Normal);
            b.part({0.0f, 0.0422f, pz}, {0.0150f, 0.0016f, 0.0085f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
        metal({0.0f, 0.0225f, compStart + 0.0180f}, {cw + 0.0038f, 0.0420f, 0.0055f}, metalLight);
    } else {
        for (int i = 0; i < 4; ++i) {
            const float pz = barrelEnd - 0.0252f + 0.0063f * static_cast<float>(i);
            for (float side : {-1.0f, 1.0f}) {
                const Mat4 tilt = rotationZ(side * facetTilt);
                const Vec3 up = transformDirection(tilt, {0.0f, 1.0f, 0.0f});
                const Vec3 mid{side * (facetX - (33.4f - facetY) * std::tan(facetTilt)) * LOFT_MM, 0.0334f, pz};
                b.part(mid, {0.0010f, 0.0074f, 0.0040f}, BLACK, tilt, InstanceKind::Normal);
                for (float e : {-0.0037f, 0.0037f}) {
                    b.part(mid + up * e, {0.0040f, 0.0010f, 0.0040f}, BLACK, tilt * rotationZ(0.5f * PI), InstanceKind::Normal,
                           Shape::Cylinder);
                }
            }
        }
    }
    // 5) Muzzle face: dark crown ring and .50 bore, high in the block
    b.cylinderZ({0.0f, deagle::BARREL_Y, barrelEnd - 0.0004f}, 0.0186f, 0.0028f, camoed ? DARK : 0x3A3D41);
    b.cylinderZ({0.0f, deagle::BARREL_Y, barrelEnd + 0.0008f}, 0.0134f, 0.0026f, BLACK, InstanceKind::Normal);

    // 6) Frame rail below the barrel: recessed neck + milled lugs
    {
        const float neckEnd = zE - 18.6f;
        const LoftRing neck[] = {{56.0f, 3.4f, -6.0f, 23.0f, 0.0f, 0.0f}, {neckEnd, 3.4f, -6.0f, 23.0f, 0.0f, 0.0f}};
        loftZ(b, neck, metalDark, metalKind);
        const LoftRing bar[] = {{70.0f, -4.4f, -6.6f, 21.6f, 0.0f, 0.0f}, {neckEnd + 0.6f, -4.4f, -6.6f, 21.6f, 0.0f, 0.0f}};
        loftZ(b, bar, metalMid, metalKind);
        for (float z = 81.2f; z + 4.8f < neckEnd + 1.0f; z += 9.5f) {
            metal({0.0f, -0.0074f, (z + 2.3f) * LOFT_MM}, {0.0210f, 0.0044f, 0.0048f}, metalMid, Mat4{}, Shape::Box);
        }
    }
    if (hunting) {
        // Hunting barrel shroud: dark side plates with cooling slots
        const float sh0 = 0.094f, sh1 = zM * LOFT_MM - 0.006f;
        b.steel({0.0f, 0.0130f, 0.5f * (sh0 + sh1)}, {(2.0f * hw + 1.6f) * LOFT_MM, 0.0120f, sh1 - sh0}, DARK);
        for (int i = 0; i < 4; ++i) {
            b.part({0.0f, 0.0130f, sh0 + 0.016f + 0.028f * static_cast<float>(i)}, {(2.0f * hw + 2.2f) * LOFT_MM, 0.0060f, 0.0150f},
                   BLACK, Mat4{}, InstanceKind::Normal);
        }
    }

    // --- Moving slide with long arms along the barrel (recoils on shot!) -------
    const float slideStroke = 0.042f * pose.bolt;
    const Mat4 slideOffset = translation({0.0f, 0.0f, -slideStroke});
    // Dark core between the arms (visible once the slide opens)
    b.part({0.0f, 0.0125f, 0.5f * (0.030f + zM * LOFT_MM)}, {0.0290f, 0.0186f, zM * LOFT_MM - 0.030f}, 0x1A1C1F, Mat4{},
           InstanceKind::WeaponSteel);
    if (pose.bolt > 0.0f) {
        // Exposed bare rotating bolt + guide rods when slide is open
        b.cylinderZ({0.0f, 0.0287f, 0.026f}, 0.0175f, 0.056f, BOLT_METAL, InstanceKind::WeaponBare);
        b.cylinderZ({-0.006f, 0.0125f, 0.032f}, 0.005f, 0.044f, PIN, InstanceKind::WeaponBare);
        b.cylinderZ({0.006f, 0.0125f, 0.032f}, 0.005f, 0.044f, PIN, InstanceKind::WeaponBare);
        b.setBasis(slideOffset);
    }
    {
        // Rear block: slanted back face, full-height flanks, faceted roof with raised front half
        const float LEAN = 0.222f;
        const LoftRing back[] = {{-53.8f, 28.2f, 3.6f, 35.0f, 0.0f, 0.0f}, {0.0f, 28.2f, 3.6f, 35.0f, 0.0f, 0.0f}};
        loftZ(b, back, metalLight, metalKind, LEAN);
        const LoftRing front[] = {{-8.0f, 28.2f, 3.6f, 35.0f, 0.0f, 0.0f}, {34.0f, 28.2f, 3.6f, 35.0f, 0.0f, 0.0f}};
        loftZ(b, front, metalLight, metalKind);
        const LoftRing roof[] = {{-47.2f, 30.4f, 24.0f, 20.0f, 0.0f, 0.0f}, {-39.4f, 40.0f, 24.0f, 20.0f, 0.0f, 0.0f},
                                 {-18.0f, 40.0f, 24.0f, 20.0f, 0.0f, 0.0f}, {-12.4f, 43.6f, 24.0f, 20.0f, 0.0f, 0.0f},
                                 {34.0f, 43.6f, 24.0f, 20.0f, 0.0f, 0.0f}};
        loftZ(b, roof, metalLight, metalKind);
        for (float side : {-1.0f, 1.0f}) {
            facetZ(b, side, 17.5f, 28.0f, 10.0f, 33.0f, -46.0f, -42.6f, metalMid, metalKind);
            facetZ(b, side, 17.5f, 28.0f, 10.0f, 37.0f, -42.8f, -39.8f, metalMid, metalKind);
            facetZ(b, side, 17.5f, 28.0f, 10.0f, 40.0f, -40.0f, -15.0f, metalLight, metalKind);
            facetZ(b, side, 17.5f, 28.0f, 10.0f, 43.6f, -15.2f, 34.0f, metalLight, metalKind);
            // Slide arms: wide shoulder on top, bevelled lower half
            facetZ(b, side, hw, 15.2f, hw - 2.4f, 3.4f, 33.6f, zM - 0.6f, metalMid, metalKind);
            if (rapid357) {
                // Precision longitudinal slide flutes on the roof facets & crown
                b.part({side * 0.0141f, 0.0359f, 0.0060f}, {0.0010f, 0.0040f, 0.0320f}, BLACK,
                       rotationZ(side * std::atan2(7.5f, 15.6f)), InstanceKind::Normal);
                b.part({side * 0.0062f, 0.0437f, 0.0100f}, {0.0032f, 0.0012f, 0.0380f}, BLACK, Mat4{}, InstanceKind::Normal);
            }
        }
        const LoftRing arms[] = {{33.6f, 23.0f, 15.0f, 2.0f * hw, 0.0f, 0.0f}, {zM - 0.6f, 23.0f, 15.0f, 2.0f * hw, 0.0f, 0.0f}};
        loftZ(b, arms, metalLight, metalKind);
        const LoftRing armsLow[] = {{33.6f, 15.4f, 3.4f, 2.0f * hw - 4.8f, 0.0f, 0.0f},
                                    {zM - 0.6f, 15.4f, 3.4f, 2.0f * hw - 4.8f, 0.0f, 0.0f}};
        loftZ(b, armsLow, metalMid, metalKind);
        // Curved shoulder where the rear block runs into the arms
        const LoftRing shoulder[] = {{33.4f, 28.0f, 22.0f, 34.6f, 0.0f, 0.0f}, {35.4f, 25.4f, 22.0f, 34.6f, 0.0f, 0.0f},
                                     {38.4f, 23.2f, 22.0f, 34.6f, 0.0f, 0.0f}};
        loftZ(b, shoulder, metalMid, metalKind);
    }
    // Rear hammer cutout in the slanted slide face
    b.part({0.0f, 0.0200f, -0.0494f}, {0.0115f, 0.0180f, 0.0030f}, BLACK, rotationX(0.22f), InstanceKind::Normal);

    // 13 crisp, forward-canting serrations (both sides!), shortened below the safety
    for (int i = 0; i < 13; ++i) {
        const float z0 = -40.6f + 5.45f * static_cast<float>(i);
        const float yTop = i < 7 ? 17.2f : 28.0f, yLow = 5.2f;
        const float yMid = 0.5f * (yTop + yLow);
        b.part({0.0f, yMid * LOFT_MM, (z0 + 0.25f * (yMid - yLow)) * LOFT_MM},
               {0.0355f, (yTop - yLow) * 1.03f * LOFT_MM, 0.0017f}, shadow, rotationX(0.245f), InstanceKind::Normal);
    }

    // Ambidextrous black thumb safety: round hub, tapered wing with raised pad, red fire dot
    b.cylinderX({0.0f, 0.0274f, -0.0320f}, 0.0156f, 0.0384f, DARK);
    b.cylinderX({0.0f, 0.0274f, -0.0320f}, 0.0064f, 0.0394f, 0x2B2E33, InstanceKind::WeaponBare);
    b.part({0.0f, 0.0274f, -0.0320f}, {0.0399f, 0.0008f, 0.0054f}, BLACK, rotationX(0.8f), InstanceKind::Normal);
    b.strut({0.0f, 0.0280f, -0.0320f}, {0.0f, 0.0312f, -0.0090f}, 0.0374f, 0.0086f, DARK);
    for (float side : {-1.0f, 1.0f}) {
        b.steel({side * 0.0193f, 0.0318f, -0.0136f}, {0.0036f, 0.0062f, 0.0116f}, 0x2A2D32);
        b.cylinderX({side * 0.0174f, 0.0204f, -0.0190f}, 0.0036f, 0.0014f, 0xD8221E, InstanceKind::Normal); // red dot
        b.cylinderX({side * 0.0174f, 0.0206f, -0.0120f}, 0.0030f, 0.0012f, 0x2C2F33, InstanceKind::Normal); // detent
    }

    // Right-side ejection port with bare bolt face
    b.part({0.0142f, 0.0350f, 0.0190f}, {0.0014f, 0.0140f, 0.0290f}, BLACK, rotationZ(std::atan2(7.5f, 15.6f)),
           InstanceKind::Normal);
    b.bare({0.0146f, 0.0350f, 0.0180f}, {0.0014f, 0.0104f, 0.0210f}, BOLT_METAL, rotationZ(std::atan2(7.5f, 15.6f)), Shape::Box);
    b.resetBasis();
    model.ejectionPort = {0.018f, 0.034f, 0.020f};

    // Exposed black spur hammer at the rear
    {
        const LoftRing hammer[] = {{3.0f, -47.0f, -54.6f, 7.8f, 0.0f, 1.5f},  {12.0f, -46.0f, -53.4f, 7.8f, 0.0f, 1.5f},
                                   {20.0f, -46.0f, -54.2f, 7.8f, 0.0f, 1.5f}, {26.0f, -47.0f, -57.4f, 7.8f, 0.0f, 1.5f},
                                   {30.0f, -50.0f, -60.8f, 8.2f, 0.0f, 1.0f}, {33.4f, -54.4f, -60.4f, 8.2f, 0.0f, 1.0f}};
        loftY(b, hammer, 0x26292E, InstanceKind::WeaponSteel);
        for (int i = 0; i < 3; ++i) {
            b.part({0.0f, 0.0334f - 0.0002f * static_cast<float>(i), -0.0592f + 0.0020f * static_cast<float>(i)},
                   {0.0076f, 0.0010f, 0.0008f}, BLACK, Mat4{}, InstanceKind::Normal);
        }
    }

    // --- Stainless frame: beavertail, trigger housing & curved trigger guard ---
    b.part({0.0f, 0.0034f, 0.5f * (-0.050f + zM * LOFT_MM)}, {0.0282f, 0.0016f, zM * LOFT_MM + 0.050f}, BLACK, Mat4{},
           InstanceKind::Normal); // shadow line slide / frame
    {
        const LoftRing frame[] = {{-78.6f, -2.9f, -5.2f, 8.0f, 0.8f, 1.0f},   {-77.6f, -2.0f, -6.0f, 11.6f, 1.0f, 1.5f},
                                  {-76.0f, -1.2f, -6.5f, 14.6f, 1.0f, 2.0f},  {-74.0f, -0.4f, -6.8f, 17.0f, 1.0f, 2.0f},
                                  {-71.5f, 0.7f, -7.0f, 19.0f, 1.0f, 2.0f},   {-68.5f, 1.7f, -7.0f, 20.8f, 1.0f, 2.0f},
                                  {-65.0f, 2.6f, -7.1f, 22.4f, 1.0f, 2.0f},   {-61.0f, 3.1f, -7.2f, 24.0f, 1.0f, 2.0f},
                                  {-56.5f, 3.2f, -7.4f, 25.6f, 1.0f, 2.0f},   {-51.0f, 3.2f, -9.4f, 27.2f, 1.0f, 2.0f},
                                  {-46.0f, 3.2f, -14.2f, 28.6f, 0.0f, 0.0f},  {-30.0f, 3.2f, -14.2f, 28.6f, 0.0f, 0.0f},
                                  {22.0f, 3.2f, -13.0f, 28.6f, 0.0f, 0.0f},   {32.0f, 3.2f, -8.8f, 28.6f, 0.0f, 2.0f},
                                  {38.0f, 3.2f, -7.8f, 28.6f, 0.0f, 2.0f},    {70.0f, 3.2f, -7.8f, 28.6f, 0.0f, 2.0f},
                                  {76.0f, 3.2f, -3.0f, 27.0f, 0.0f, 0.0f}};
        loftZ(b, frame, metalLight, metalKind);
        const LoftRing heel[] = {{-6.0f, -20.0f, -52.6f, 28.2f, 0.0f, 6.0f},  {-10.0f, -20.0f, -49.8f, 28.2f, 0.0f, 6.0f},
                                 {-14.0f, -20.0f, -45.6f, 28.2f, 0.0f, 6.0f}, {-20.0f, -20.0f, -42.4f, 28.2f, 0.0f, 6.0f},
                                 {-26.0f, -20.0f, -41.5f, 28.2f, 0.0f, 6.0f}, {-31.0f, -20.0f, -41.9f, 28.2f, 0.0f, 6.0f}};
        loftY(b, heel, metalLight, metalKind);
        const LoftRing post[] = {{-5.0f, 77.0f, 48.0f, 27.0f, 0.0f, 0.0f},  {-8.0f, 73.4f, 49.4f, 25.0f, 0.0f, 0.0f},
                                 {-11.0f, 70.4f, 53.2f, 21.0f, 1.0f, 1.0f}, {-14.5f, 66.8f, 56.0f, 17.6f, 1.0f, 1.0f},
                                 {-19.0f, 64.3f, 58.0f, 15.8f, 1.0f, 1.0f}, {-26.0f, 63.0f, 58.5f, 15.6f, 1.0f, 1.0f},
                                 {-32.0f, 63.0f, 58.1f, 15.6f, 1.0f, 1.0f}, {-35.0f, 63.4f, 55.8f, 15.6f, 1.0f, 0.0f},
                                 {-38.6f, 63.4f, 52.0f, 15.6f, 1.0f, 0.0f}};
        loftY(b, post, metalLight, metalKind);
        const LoftRing bow[] = {{12.0f, -34.0f, -45.4f, 17.0f, 0.0f, 2.0f}, {17.0f, -33.0f, -41.6f, 16.2f, 0.0f, 2.0f},
                                {21.5f, -31.6f, -39.6f, 15.8f, 1.0f, 2.0f}, {26.0f, -34.9f, -39.5f, 15.6f, 1.0f, 1.5f},
                                {31.0f, -36.2f, -40.3f, 15.6f, 1.0f, 1.5f}, {45.0f, -36.3f, -40.6f, 15.6f, 1.0f, 1.5f},
                                {60.0f, -36.2f, -40.4f, 15.6f, 1.0f, 1.5f}, {63.2f, -36.2f, -39.2f, 15.4f, 1.0f, 1.0f}};
        loftZ(b, bow, metalLight, metalKind);
    }

    // Curved black trigger (upgraded trigger anodized accent)
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    const unsigned int triggerColor = triggerAccent ? triggerAccent : DARK;
    {
        const LoftRing trigger[] = {{-7.0f, 31.0f, 21.0f, 7.0f, 2.0f, 2.0f},  {-13.0f, 30.3f, 21.8f, 7.0f, 2.0f, 2.0f},
                                    {-20.0f, 29.7f, 22.0f, 7.0f, 2.0f, 2.0f}, {-25.0f, 30.6f, 23.3f, 7.0f, 2.0f, 2.0f},
                                    {-29.0f, 32.4f, 25.6f, 7.0f, 2.0f, 2.0f}, {-32.6f, 34.8f, 29.6f, 6.8f, 1.5f, 1.5f},
                                    {-34.2f, 35.0f, 33.0f, 6.4f, 0.8f, 0.8f}};
        loftY(b, trigger, triggerColor, InstanceKind::WeaponSteel);
    }
    if (triggerAccent) {
        b.cylinderX({-0.0148f, -0.0035f, 0.0330f}, 0.0075f, 0.003f, triggerAccent);
    }

    // Black frame controls: takedown pins, slide catch with thumb shelf, magazine release
    b.cylinderX({0.0f, -0.0002f, 0.0605f}, 0.0100f, 0.0294f, DARK);
    b.cylinderX({0.0f, -0.0088f, 0.0610f}, 0.0078f, 0.0318f, DARK);
    b.steel({-0.0153f, -0.0035f, 0.0050f}, {0.0032f, 0.0052f, 0.0440f}, DARK);
    b.steel({-0.0166f, -0.0026f, -0.0010f}, {0.0042f, 0.0056f, 0.0230f}, 0x282B30);
    b.cylinderX({-0.0150f, -0.0040f, 0.0252f}, 0.0066f, 0.0044f, DARK);
    b.cylinderX({-0.0140f, -0.0330f, 0.0150f}, 0.0070f, 0.0064f, DARK);

    // --- Grip: steel front strap & magwell collar, lofted black wrap-around ----
    const std::string& grip = t.model(Slot::Grip);
    {
        const LoftRing strap[] = {{-8.0f, 24.0f, -20.0f, 28.8f, 1.0f, 0.0f},   {-14.0f, 21.2f, -20.0f, 29.4f, 3.0f, 0.0f},
                                  {-20.0f, 18.7f, -20.0f, 30.0f, 5.0f, 0.0f},  {-26.0f, 19.0f, -20.0f, 30.4f, 6.0f, 0.0f},
                                  {-31.0f, 21.0f, -20.0f, 30.8f, 6.0f, 0.0f},  {-36.0f, 22.0f, -20.0f, 31.0f, 7.0f, 0.0f},
                                  {-41.0f, 18.4f, -20.0f, 31.0f, 8.0f, 0.0f},  {-45.0f, 14.5f, -20.0f, 31.0f, 9.0f, 0.0f},
                                  {-50.0f, 12.5f, -20.0f, 31.0f, 9.0f, 0.0f},  {-60.0f, 10.7f, -24.0f, 31.0f, 9.0f, 0.0f},
                                  {-70.0f, 8.7f, -28.0f, 31.0f, 9.0f, 0.0f},   {-80.0f, 6.8f, -30.0f, 31.0f, 9.0f, 0.0f},
                                  {-90.0f, 5.6f, -30.0f, 31.0f, 9.0f, 0.0f},   {-94.6f, 6.4f, -30.0f, 31.0f, 9.0f, 0.0f}};
        loftY(b, strap, metalLight, metalKind);
        const LoftRing collar[] = {{-93.4f, 6.6f, -59.4f, 34.0f, 7.0f, 9.0f}, {-97.4f, 7.9f, -58.6f, 34.0f, 7.0f, 9.0f},
                                   {-100.4f, 8.7f, -54.6f, 34.0f, 7.0f, 9.0f}, {-102.4f, 7.0f, -50.4f, 32.6f, 7.0f, 9.0f}};
        loftY(b, collar, metalLight, metalKind);

        constexpr unsigned int GRIP_BLACK = 0x24262A, GRIP_LEATHER = 0x1A1C1F;
        const LoftRing wrap[] = {{0.8f, -18.0f, -29.6f, 32.0f, 0.0f, 1.0f},   {-6.0f, -14.0f, -31.4f, 33.0f, 0.0f, 1.0f},
                                 {-6.6f, 9.6f, -31.6f, 34.0f, 2.0f, 1.0f},    {-14.0f, 9.5f, -33.8f, 35.4f, 2.0f, 1.0f},
                                 {-22.0f, 9.0f, -36.2f, 36.4f, 2.0f, 1.0f},   {-30.4f, 8.4f, -38.8f, 37.0f, 2.0f, 1.0f}};
        loftY(b, wrap, GRIP_BLACK);
        const LoftRing palm[] = {{-30.4f, 8.4f, -42.0f, 37.0f, 2.0f, 11.0f}, {-36.0f, 7.8f, -43.4f, 37.0f, 2.0f, 11.0f},
                                 {-42.0f, 6.8f, -45.6f, 37.0f, 2.0f, 11.0f}, {-50.0f, 4.8f, -48.9f, 37.0f, 2.0f, 11.0f},
                                 {-60.0f, 2.2f, -53.1f, 37.0f, 2.0f, 11.0f}, {-70.0f, -0.4f, -56.6f, 37.0f, 2.0f, 11.0f},
                                 {-80.0f, -2.4f, -58.7f, 37.0f, 2.0f, 11.0f}, {-88.0f, -3.8f, -59.4f, 37.0f, 2.0f, 11.0f},
                                 {-93.8f, -4.6f, -59.3f, 36.4f, 2.0f, 11.0f}};
        loftY(b, palm, GRIP_BLACK);
        // Two grained leather fields, separated by the smooth diagonal band
        const LoftRing upper[] = {{-17.0f, 5.6f, -23.0f, 37.6f, 0.0f, 0.0f},   {-30.0f, 5.0f, -32.0f, 37.6f, 0.0f, 0.0f},
                                  {-36.0f, -3.0f, -34.6f, 37.6f, 0.0f, 0.0f},  {-50.0f, -23.4f, -39.4f, 37.6f, 0.0f, 0.0f},
                                  {-62.0f, -41.4f, -43.4f, 37.6f, 0.0f, 0.0f}};
        loftY(b, upper, GRIP_LEATHER);
        hatchY(b, upper, 0.62f, 4.2f, 0.8f, 0.25f, 0x26282C);
        hatchY(b, upper, -0.80f, 4.2f, 0.8f, 0.42f, 0x26282C);
        const LoftRing lower[] = {{-45.0f, 1.0f, -1.4f, 37.6f, 0.0f, 0.0f},    {-55.0f, -1.0f, -15.0f, 37.6f, 0.0f, 0.0f},
                                  {-66.0f, -3.8f, -31.0f, 37.6f, 0.0f, 0.0f},  {-77.0f, -6.0f, -47.0f, 37.6f, 0.0f, 0.0f},
                                  {-88.0f, -8.0f, -50.6f, 37.6f, 0.0f, 0.0f}};
        loftY(b, lower, GRIP_LEATHER);
        hatchY(b, lower, 0.62f, 4.2f, 0.8f, 0.25f, 0x26282C);
        hatchY(b, lower, -0.80f, 4.2f, 0.8f, 0.42f, 0x26282C);
        b.cylinderX({0.0f, -0.0700f, -0.0470f}, 0.0060f, 0.0389f, BLACK, InstanceKind::Normal);
        b.cylinderX({0.0f, -0.0700f, -0.0470f}, 0.0048f, 0.0394f, 0x3A3D42, InstanceKind::WeaponBare); // grip screw
    }
    if (grip == "grip_tape" || grip == "grip_quick_ads") {
        const unsigned int tape = grip == "grip_tape" ? 0x8F7F5E : 0xC83A28;
        for (int i = 0; i < 4; ++i) {
            const float y = -33.0f - 14.5f * static_cast<float>(i);
            bandY(b, deagle::GRIP_HULL, y, y - 9.0f, 1.6f, tape, 2);
        }
        b.polymer({-0.0156f, -0.0060f, -0.0230f}, {0.0060f, 0.0090f, 0.0240f}, tape);
    } else if (grip == "grip_ergonomic") {
        const LoftRing strap[] = {{-32.0f, -30.0f, -44.6f, 38.6f, 0.0f, 11.0f}, {-50.0f, -34.0f, -51.6f, 38.6f, 0.0f, 11.0f},
                                  {-70.0f, -42.0f, -59.4f, 38.6f, 0.0f, 11.0f}, {-91.0f, -46.0f, -62.0f, 38.6f, 0.0f, 11.0f}};
        loftY(b, strap, RUBBER);
        for (int i = 0; i < 3; ++i) {
            const LoftRing r = ringAt(deagle::GRIP_HULL, -50.0f - 15.0f * static_cast<float>(i));
            rollerX(b, {0.0f, r.pos * LOFT_MM, (r.hi - 0.4f) * LOFT_MM}, 0.0250f, 0.0070f, 0.0100f, 0.0f, RUBBER);
        }
    } else if (grip == "grip_control") {
        // Full-coverage rubberized control grip with finger grooves & 1st-person thumb pad
        bandY(b, deagle::GRIP_HULL, -34.0f, -92.0f, 1.5f, RUBBER, 8);
        bandY(b, deagle::GRIP_HULL, -44.0f, -84.0f, 1.9f, 0x282C33, 2);
        for (int i = 0; i < 3; ++i) {
            const LoftRing r = ringAt(deagle::GRIP_HULL, -50.0f - 15.0f * static_cast<float>(i));
            rollerX(b, {0.0f, r.pos * LOFT_MM, (r.hi + 0.6f) * LOFT_MM}, 0.0280f, 0.0074f, 0.0112f, 0.0f, DARK);
        }
        // Dark rubber thumb pad on left frame above grip (visible in first-person!)
        b.polymer({-0.0158f, -0.0060f, -0.0240f}, {0.0062f, 0.0110f, 0.0280f}, RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0191f, -0.0060f, -0.0320f + 0.0080f * static_cast<float>(i)}, {0.0014f, 0.0080f, 0.0028f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // --- Magazine (7 standard, 10 extended, 5 compact) -------------------------
    const Mat4 gripTilt = rotationX(0.21f);
    const float drop = pose.magDrop;
    const Vec3 magOffset{0.0f, -0.17f * drop, -0.036f * drop};
    const std::size_t beforeMag = model.parts.size();
    if (drop > 0.01f) {
        b.steel(Vec3{0.0f, -0.066f, -0.0170f} + magOffset, {0.024f, 0.092f, 0.043f}, DARK, gripTilt);
    }
    if (t.model(Slot::Magazine) == "mag_extended") {
        b.steel(Vec3{0.0f, -0.1210f, -0.0230f} + magOffset, {0.026f, 0.048f, 0.046f}, DARK, gripTilt);
        b.steel(Vec3{0.0f, -0.1455f, -0.0282f} + magOffset, {0.032f, 0.010f, 0.053f}, STEEL, gripTilt);
    } else if (t.model(Slot::Magazine) == "mag_compact") {
        b.steel(Vec3{0.0f, -0.1034f, -0.0200f} + magOffset, {0.028f, 0.0040f, 0.048f}, DARK);
    } else if (t.model(Slot::Magazine) == "mag_fast") {
        // Standard magazine with flared rubberized fast-reload bumper & sculpted accent Ranger pull loop
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        const Vec3 bp = Vec3{0.0f, -0.1082f, -0.0190f} + magOffset;
        b.polymer(bp, {0.0365f, 0.0140f, 0.0590f}, RUBBER);
        b.polymer(bp + Vec3{0.0f, -0.0120f, 0.0140f}, {0.019f, 0.015f, 0.0055f}, LOOP_ACCENT);
        b.polymer(bp + Vec3{0.0f, -0.0120f, -0.0140f}, {0.019f, 0.015f, 0.0055f}, LOOP_ACCENT);
        b.polymer(bp + Vec3{0.0f, -0.0200f, 0.0f}, {0.021f, 0.006f, 0.034f}, LOOP_ACCENT);
    } else if (rapid357) {
        // +3 .357 competition bumper
        b.steel(Vec3{0.0f, -0.1085f, -0.0185f} + magOffset, {0.031f, 0.0150f, 0.0540f}, DARK);
        b.steel(Vec3{0.0f, -0.1160f, -0.0185f} + magOffset, {0.033f, 0.0050f, 0.0560f}, STEEL);
    } else {
        // Flat black Desert Eagle floorplate, protruding at the front
        b.steel(Vec3{0.0f, -0.1030f, -0.0190f} + magOffset, {0.0270f, 0.0040f, 0.0480f}, DARK);
        b.steel(Vec3{0.0f, -0.1058f, -0.0174f} + magOffset, {0.0300f, 0.0040f, 0.0540f}, 0x1A1C20);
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
        b.steel({0.0f, -0.054f, -0.062f}, {0.028f, 0.030f, 0.032f}, DARK);
        b.cylinderZ({0.013f, -0.054f, -0.162f}, 0.009f, 0.20f, STEEL);
        b.cylinderZ({-0.013f, -0.054f, -0.162f}, 0.009f, 0.20f, STEEL);
        b.polymer({0.0f, -0.064f, -0.264f}, {0.036f, 0.095f, 0.022f}, RUBBER);
    }

    // --- Optic (on fixed barrel rail!) or angled combat sights -----------------
    const std::string& optic = t.model(Slot::Optic);
    if (optic.empty()) {
        // Black combat rear sight: base, two ears with sloped front ramps, white dots
        const float rearZ = -0.0322f - slideStroke;
        const float top = 0.0478f;
        b.steel({0.0f, 0.0408f, rearZ + 0.0030f}, {0.0210f, 0.0030f, 0.0180f}, DARK, Mat4{}, Shape::Box);
        for (float side : {-1.0f, 1.0f}) {
            b.steel({side * 0.0074f, 0.0444f, rearZ}, {0.0058f, 2.0f * (top - 0.0444f), 0.0082f}, DARK, Mat4{}, Shape::Box);
            b.wedge({side * 0.0074f, 0.0443f, rearZ + 0.0076f}, {0.0056f, 0.0066f, 0.0072f}, DARK, rotationY(PI));
            b.part({side * 0.0074f, top - 0.0018f, rearZ - 0.0044f}, {0.0023f, 0.0023f, 0.0012f}, 0xE8ECEF, Mat4{},
                   InstanceKind::Emissive);
        }
        // Black front ramp on the muzzle block with a glowing orange dot
        const LoftRing ramp[] = {{zE - 20.4f, 41.4f, 40.2f, 4.6f, 0.0f, 0.0f}, {zE - 12.4f, top / LOFT_MM, 40.2f, 4.6f, 0.0f, 0.0f},
                                 {zE - 8.4f, top / LOFT_MM, 40.2f, 4.6f, 0.0f, 0.0f}, {zE - 6.6f, 44.4f, 40.2f, 4.6f, 0.0f, 0.0f}};
        loftZ(b, ramp, DARK, InstanceKind::WeaponSteel);
        b.steel({0.0f, 0.0408f, (zE - 13.0f) * LOFT_MM}, {0.0090f, 0.0022f, 0.0150f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, top - 0.0016f, (zE - 13.4f) * LOFT_MM}, {0.0028f, 0.0028f, 0.0026f}, 0xFF6B2B, Mat4{},
               InstanceKind::Emissive);
        model.sightHeight = top - 0.0014f;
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
        b.polymer({0.004f, -0.060f, -0.0215f}, {0.050f, 0.070f, 0.0660f}, GLOVE, pRot);
        b.polymer({0.028f, -0.058f, -0.0110f}, {0.007f, 0.050f, 0.024f}, KNUCKLE, pRot);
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
