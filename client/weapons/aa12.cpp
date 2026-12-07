#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 12. AA-12 (Full-automatic combat shotgun): monolithic matte-black polymer
//     clamshell receiver with continuous flat spine to the integrated full
//     stock, recessed handguard & grip inlays, exposed brushed steel barrel,
//     tall brushed stainless steel sight towers, forward-swept charging hook,
//     stainless trigger-guard bar with mag release & signature wire support
//     strut, 8/12-round box or 20-round drum magazine
// ---------------------------------------------------------------------------

namespace aa12 {
const float BARREL_Y = -0.001f, BARREL_START = 0.340f;
const Vec3 OPTIC{0.0f, 0.0505f, -0.005f};
const Vec3 UNDERBARREL{0.0f, -0.0345f, 0.235f};
const Vec3 SIDE{-0.037f, 0.015f, 0.265f};
const Vec3 STOCK{0.0f, 0.008f, -0.132f};
const Vec3 GRIP{0.0f, -0.088f, -0.082f};
const Vec3 AMMO_TAG{-0.0245f, 0.012f, 0.068f};
const Vec3 CHARM{-0.024f, -0.004f, -0.115f};
constexpr unsigned int STAINLESS = 0xAEB5BE;   // bright brushed stainless steel (sight towers, guard, wire, cross-pin)
constexpr unsigned int STAINLESS_D = 0x8C949E; // deeper brushed steel (barrel, guide rail)
constexpr unsigned int MAG_GRAY = 0x2F333A;    // dark anthracite steel magazine
} // namespace aa12

void buildAa12(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";
    unsigned int plastic = 0x24272C;
    if (camoed) {
        plastic = t.colorOf(Slot::Cosmetic, POLYMER);
        b.applyCamo(plastic, darken(plastic, 0.72f), t.pattern());
    }
    const unsigned int inlayColor = camoed ? b.tone(plastic, 0.80f) : 0x17191D;
    const unsigned int seam = camoed ? BLACK : 0x111316;

    const std::string& stock = t.model(Slot::Stock);
    const std::string& optic = t.model(Slot::Optic);
    const bool fullStock = stock.empty() && pose.stockVisible;

    // --- 1) Monolithic AA-12 polymer clamshell receiver & full stock -----------
    // Continuous flat spine (y = +0.042) from straight front face to rear!
    const float noseFront = 0.354f;
    const float spineBack = fullStock ? -0.350f : -0.124f;
    const float spineL = noseFront - spineBack;
    const float spineCenter = 0.5f * (spineBack + noseFront);
    b.polymer({0.0f, 0.010f, spineCenter}, {0.048f, 0.064f, spineL}, plastic);
    // Fine rounded top edge along flat spine for clean specular highlights
    b.polymer({0.0f, 0.041f, spineCenter}, {0.043f, 0.004f, spineL - 0.004f}, plastic);
    // Gently forward-rising handguard underside (z = +0.104 .. +0.354, y = -0.034 -> -0.022)
    b.wedge({0.0f, -0.027f, 0.229f}, {0.0472f, 0.014f, 0.250f}, plastic, rotationX(PI), InstanceKind::WeaponPolymer);
    // Softly rounded lower front nose
    b.cylinderX({0.0f, -0.016f, noseFront - 0.005f}, 0.012f, 0.0472f, plastic, InstanceKind::WeaponPolymer);
    // Magazine well area (continues handguard underside flush)
    b.polymer({0.0f, -0.027f, 0.070f}, {0.0476f, 0.014f, 0.072f}, plastic);
    // Prominent lower receiver belly right above trigger (y = -0.044, behind mag step)
    b.polymer({0.0f, -0.032f, -0.017f}, {0.0474f, 0.024f, 0.104f}, plastic);
    // Concave transition behind pistol grip up into buttstock
    b.wedge({0.0f, -0.034f, -0.104f}, {0.039f, 0.024f, 0.030f}, plastic, rotationZ(PI), InstanceKind::WeaponPolymer);

    // Recessed rectangular, textured handguard grip inlays on both flanks
    b.part({0.0f, 0.016f, 0.218f}, {0.0488f, 0.0305f, 0.175f}, seam, Mat4{}, InstanceKind::Normal);
    b.polymer({0.0f, 0.016f, 0.218f}, {0.0494f, 0.0275f, 0.171f}, inlayColor, Mat4{}, Shape::Bevel);
    for (int i = 0; i < 4; ++i) {
        const float gy = 0.007f + 0.0060f * static_cast<float>(i);
        b.part({0.0f, gy, 0.218f}, {0.0498f, 0.0012f, 0.160f}, seam, Mat4{}, InstanceKind::Normal);
    }

    // Prominent brushed stainless cross-pin at front nose + small gas block boss on front face
    b.cylinderX({0.0f, 0.016f, 0.340f}, 0.0128f, 0.0492f, DARK);
    b.cylinderX({0.0f, 0.016f, 0.340f}, 0.0108f, 0.0504f, aa12::STAINLESS, InstanceKind::WeaponBare);
    b.wedge({0.0f, 0.023f, noseFront + 0.005f}, {0.012f, 0.011f, 0.011f}, aa12::STAINLESS, rotationY(PI),
            InstanceKind::WeaponBare);
    b.cylinderX({0.0f, 0.023f, noseFront + 0.004f}, 0.0045f, 0.014f, aa12::STAINLESS_D, InstanceKind::WeaponBare);
    // Subtle flush receiver pins (unobtrusive like the smooth polymer clamshells)
    for (float pz : {-0.072f, 0.020f}) {
        b.cylinderX({0.0f, -0.022f, pz}, 0.0052f, 0.0486f, DARK);
    }

    // Right-side ejection port with large bare 12-gauge steel bolt
    const float boltStroke = 0.042f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {0.028f, 0.012f, 0.068f};
    b.part({0.0244f, 0.012f, 0.068f}, {0.0022f, 0.024f, 0.086f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0252f, 0.012f, 0.088f - boltStroke}, {0.0028f, 0.019f, 0.038f}, BOLT_METAL, Mat4{}, Shape::Box);

    // Iconic forward-swept brushed stainless charging hook on top spine
    const float chargeBaseZ = optic.empty() ? 0.145f : 0.178f;
    const float chargeStroke = (optic.empty() ? 0.062f : 0.036f) * std::max(pose.chargingHandle, 0.65f * pose.bolt);
    const float chargeZ = chargeBaseZ - chargeStroke;
    const float chargeTipY = optic.empty() ? 0.0655f : 0.0575f;
    // Dark guide slot on top spine
    b.part({0.0f, 0.0424f, optic.empty() ? 0.114f : 0.160f}, {0.0075f, 0.0020f, optic.empty() ? 0.095f : 0.064f},
           BLACK, Mat4{}, InstanceKind::Normal);
    // Sliding foot + swept open triangular hook
    b.bare({0.0f, 0.0442f, chargeZ}, {0.014f, 0.0036f, 0.025f}, aa12::STAINLESS);
    b.strut({0.0f, 0.0445f, chargeZ + 0.0055f}, {0.0f, chargeTipY, chargeZ + 0.0105f}, 0.0068f, 0.0046f, aa12::STAINLESS,
            InstanceKind::WeaponBare);
    b.strut({0.0f, chargeTipY - 0.0018f, chargeZ + 0.0085f}, {0.0f, 0.0445f, chargeZ - 0.0095f}, 0.0064f, 0.0042f,
            aa12::STAINLESS, InstanceKind::WeaponBare);
    const Vec3 chargingHandle{0.0f, chargeTipY, chargeZ};

    // --- 2) Exposed brushed 12-gauge steel barrel & muzzle ----------------------
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = 0.215f, barrelThick = 0.023f;
    if (barrel == "barrel_short") barrelLen = 0.130f;
    else if (barrel == "barrel_carbon") {
        barrelLen = 0.160f;
        barrelThick = 0.024f;
    } else if (barrel == "barrel_long") barrelLen = 0.310f;
    else if (barrel == "barrel_heavy") barrelThick = 0.0305f;
    const float barrelEnd = aa12::BARREL_START + barrelLen;
    // Barrel bushing flush in front wall
    b.cylinderZ({0.0f, aa12::BARREL_Y, noseFront}, barrelThick + 0.0055f, 0.010f, DARK);
    // Round exposed barrel (default: bare brushed stainless steel)
    if (barrel == "barrel_carbon") {
        b.cylinderZ({0.0f, aa12::BARREL_Y, aa12::BARREL_START + 0.5f * barrelLen}, barrelThick, barrelLen, 0x22252A);
        for (int i = 0; i < 3; ++i) {
            b.cylinderZ({0.0f, aa12::BARREL_Y, noseFront + 0.032f + 0.034f * static_cast<float>(i)}, barrelThick + 0.0028f,
                        0.005f, aa12::STAINLESS, InstanceKind::WeaponBare);
        }
    } else {
        b.cylinderZ({0.0f, aa12::BARREL_Y, aa12::BARREL_START + 0.5f * barrelLen}, barrelThick, barrelLen, aa12::STAINLESS_D,
                    InstanceKind::WeaponBare);
        // Fine turned muzzle ring groove just before barrel end
        b.cylinderZ({0.0f, aa12::BARREL_Y, barrelEnd - 0.024f}, barrelThick + 0.0006f, 0.0020f, STEEL);
        if (barrel == "barrel_heavy") {
            for (int i = 0; i < 3; ++i) {
                b.cylinderZ({0.0f, aa12::BARREL_Y, noseFront + 0.040f + 0.048f * static_cast<float>(i)}, 0.0365f, 0.010f,
                            aa12::STAINLESS, InstanceKind::WeaponBare);
            }
        }
    }
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (!muzzle.empty()) {
        const std::string muzzleModel = (muzzle == "silencer_heavy") ? "silencer_shotgun_heavy" : muzzle;
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, aa12::BARREL_Y, barrelEnd}, 1.08f));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzleModel, barrelEnd)});
        b.resetBasis();
    } else {
        // Bare AA-12: smooth cylindrical 12-gauge stainless muzzle (no M4 flash hider)
        b.cylinderZ({0.0f, aa12::BARREL_Y, barrelEnd + 0.0008f}, barrelThick - 0.0055f, 0.003f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, aa12::BARREL_Y, barrelEnd + 0.004f};
    }

    // --- 3) Stock (integrated straight AA-12 full stock or attached stock) ----
    if (pose.stockVisible) {
        if (stock.empty()) {
            // Seamlessly sloping lower stock belly (y = -0.020 -> -0.084 to rear)
            b.wedge({0.0f, -0.052f, -0.231f}, {0.0476f, 0.064f, 0.238f}, plastic, rotationX(PI),
                    InstanceKind::WeaponPolymer);
            // Softly rounded top & bottom stock edges + subtle integrated rubber buttpad
            b.cylinderX({0.0f, 0.034f, -0.350f}, 0.015f, 0.0468f, RUBBER, InstanceKind::WeaponPolymer);
            b.cylinderX({0.0f, -0.076f, -0.350f}, 0.015f, 0.0468f, RUBBER, InstanceKind::WeaponPolymer);
            b.polymer({0.0f, -0.021f, -0.353f}, {0.0472f, 0.114f, 0.011f}, RUBBER);
            b.part({0.0f, -0.021f, -0.347f}, {0.0484f, 0.120f, 0.0014f}, seam, Mat4{}, InstanceKind::Normal); // pad seam
            for (int i = 0; i < 5; ++i) {
                b.polymer({0.0f, -0.065f + 0.022f * static_cast<float>(i), -0.3592f}, {0.040f, 0.0048f, 0.003f}, BLACK,
                          Mat4{}, Shape::Box);
            }
            // Small signature sling loop at top rear corner of stock
            b.polymer({0.0f, 0.0458f, -0.336f}, {0.013f, 0.0095f, 0.015f}, plastic);
            b.wedge({0.0f, 0.0458f, -0.324f}, {0.012f, 0.0085f, 0.012f}, plastic, rotationY(PI),
                    InstanceKind::WeaponPolymer);
            b.cylinderX({0.0f, 0.0465f, -0.335f}, 0.0046f, 0.014f, BLACK, InstanceKind::Normal);
        } else {
            // Clean steel adapter plate at rear of receiver for tactical stocks
            b.steel({0.0f, 0.010f, -0.126f}, {0.046f, 0.060f, 0.008f}, DARK);
            b.setBasis(offsetBox(M4_STOCK, aa12::STOCK, 1.04f));
            drawStock(b, stock, plastic);
            b.resetBasis();
        }
    }

    // --- 4) Ergonomically curved AA-12 pistol grip & stainless lower assembly -
    {
        const std::string& grip = t.model(Slot::Grip);
        const Mat4 upperTilt = rotationX(0.32f);
        const Mat4 lowerTilt = rotationX(0.42f);
        // Flush grip neck under receiver
        b.polymer({0.0f, -0.047f, -0.071f}, {0.036f, 0.022f, 0.046f}, plastic);
        // Curved 2-segment grip with soft finger contour, rounded backstrap & flared heel
        const bool controlGrip = grip == "grip_control";
        const float widthExtra = (grip == "grip_ergonomic" || controlGrip) ? 0.0055f : 0.0f;
        const unsigned int gripBodyCol = controlGrip ? RUBBER : plastic;
        b.polymer({0.0f, -0.074f, -0.077f}, {0.034f + widthExtra, 0.056f, 0.040f}, gripBodyCol, upperTilt);
        b.polymer({0.0f, -0.068f, -0.056f}, {0.028f + widthExtra, 0.014f, 0.011f}, gripBodyCol, upperTilt); // finger contour
        b.polymer({0.0f, -0.111f, -0.093f}, {0.035f + widthExtra, 0.052f, 0.043f}, gripBodyCol, lowerTilt);
        b.part({0.0f, -0.091f, -0.103f}, {0.031f + widthExtra, 0.078f, 0.018f}, gripBodyCol, rotationX(0.37f),
               InstanceKind::WeaponPolymer, Shape::Cylinder); // rounded backstrap
        b.polymer({0.0f, -0.134f, -0.101f}, {0.037f + widthExtra, 0.013f, 0.050f},
                  (grip == "grip_ergonomic" || controlGrip) ? DARK : plastic, rotationX(0.22f)); // rounded heel

        // Recessed dark grip panel inlays on both sides (follow grip curve, carry all skins!)
        const unsigned int sidePanelCol = controlGrip ? 0x282C33 : inlayColor;
        b.polymer({0.0f, -0.076f, -0.078f}, {0.0358f + widthExtra, 0.040f, 0.024f}, sidePanelCol, upperTilt);
        b.polymer({0.0f, -0.109f, -0.093f}, {0.0364f + widthExtra, 0.037f, 0.025f}, sidePanelCol, lowerTilt);

        if (grip == "grip_tape") {
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.062f - 0.024f * f, -0.072f - 0.0095f * f}, {0.039f, 0.011f, 0.046f}, 0x8F7F5E,
                          i == 0 ? upperTilt : lowerTilt);
            }
            b.polymer({-0.0246f, -0.024f, -0.078f}, {0.004f, 0.016f, 0.036f}, 0x8F7F5E);
        } else if (grip == "grip_quick_ads") {
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.062f - 0.024f * f, -0.072f - 0.0095f * f}, {0.039f, 0.0095f, 0.046f}, 0xC83A28,
                          i == 0 ? upperTilt : lowerTilt);
            }
            b.polymer({-0.0246f, -0.024f, -0.078f}, {0.004f, 0.015f, 0.036f}, 0xC83A28);
        } else if (controlGrip) {
            // Pronounced front finger grooves + dark rubber thumb pad on left clamshell above grip
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.068f - 0.021f * f, -0.056f - 0.0085f * f}, {0.034f, 0.0085f, 0.009f}, DARK,
                          i == 0 ? upperTilt : lowerTilt);
            }
            b.polymer({-0.0246f, -0.024f, -0.078f}, {0.0050f, 0.019f, 0.042f}, RUBBER);
            for (int i = 0; i < 3; ++i) {
                b.polymer({-0.0273f, -0.024f, -0.089f + 0.011f * static_cast<float>(i)}, {0.0016f, 0.013f, 0.0038f},
                          0x323740, Mat4{}, Shape::Box);
            }
        }
    }

    // Iconic brushed stainless steel lower subassembly:
    // 1) Rear stainless magazine guide rail (runs flush along magazine back)
    b.strut({0.0f, -0.038f, 0.0295f}, {0.0f, -0.168f, 0.0360f}, 0.0155f, 0.0062f, aa12::STAINLESS,
            InstanceKind::WeaponBare);
    for (float s : {-1.0f, 1.0f}) {
        b.strut({s * 0.0085f, -0.040f, 0.0315f}, {s * 0.0085f, -0.166f, 0.0378f}, 0.0026f, 0.0075f, aa12::STAINLESS_D,
                InstanceKind::WeaponBare);
    }
    b.bare({0.0f, -0.167f, 0.0345f}, {0.018f, 0.0065f, 0.010f}, aa12::STAINLESS); // lower rail stop

    // 2) Horizontal stainless trigger-guard bar + rounded mag-release tab below
    b.tube({0.0f, -0.072f, -0.058f}, {0.0f, -0.072f, 0.031f}, 0.0062f, aa12::STAINLESS, InstanceKind::WeaponBare);
    b.bare({0.0f, -0.0805f, -0.002f}, {0.0082f, 0.015f, 0.0095f}, aa12::STAINLESS);
    b.cylinderX({0.0f, -0.0875f, -0.002f}, 0.0092f, 0.0082f, aa12::STAINLESS, InstanceKind::WeaponBare);

    // 3) Curved stainless trigger (upgraded trigger accent; fire selector left)
    const unsigned int triggerAccent = triggerAccentColor(t.model(Slot::Trigger));
    const InstanceKind triggerKind = triggerAccent ? InstanceKind::WeaponSteel : InstanceKind::WeaponBare;
    const unsigned int triggerColor = triggerAccent ? triggerAccent : aa12::STAINLESS;
    b.part({0.0f, -0.050f, -0.025f}, {0.0052f, 0.015f, 0.0055f}, triggerColor, rotationX(-0.12f), triggerKind, Shape::Bevel);
    b.part({0.0f, -0.061f, -0.021f}, {0.0052f, 0.013f, 0.0050f}, triggerColor, rotationX(-0.52f), triggerKind, Shape::Bevel);
    if (triggerAccent) {
        b.cylinderX({-0.0244f, -0.024f, -0.024f}, 0.010f, 0.0036f, triggerAccent);
        b.steel({-0.0244f, -0.024f, -0.008f}, {0.0036f, 0.0055f, 0.016f}, triggerAccent, Mat4{}, Shape::Box);
    }
    b.cylinderX({-0.0244f, -0.016f, -0.056f}, 0.009f, 0.0046f, PIN, InstanceKind::WeaponBare);
    b.steel({-0.0246f, -0.016f, -0.064f}, {0.0034f, 0.0055f, 0.018f}, DARK, rotationX(-0.30f));

    // 4) Signature angled stainless wire support strut (grip heel -> mag rail)
    b.tube({0.0f, -0.137f, -0.114f}, {0.0f, -0.163f, 0.034f}, 0.0038f, aa12::STAINLESS, InstanceKind::WeaponBare);
    b.tube({0.0f, -0.138f, -0.112f}, {0.0f, -0.164f, -0.052f}, 0.0033f, aa12::STAINLESS_D, InstanceKind::WeaponBare);
    b.tube({0.0f, -0.164f, -0.052f}, {0.0f, -0.165f, 0.034f}, 0.0033f, aa12::STAINLESS_D, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.137f, -0.112f}, 0.0062f, 0.010f, aa12::STAINLESS, InstanceKind::WeaponBare);
    b.cylinderY({0.0f, -0.144f, -0.068f}, 0.0045f, 0.005f, aa12::STAINLESS, InstanceKind::WeaponBare);

    // --- 5) Tall brushed stainless sight towers or optic on Picatinny rail -----
    if (optic.empty()) {
        const float sightY = 0.0845f;
        // Front tall tapered stainless sight tower at very front of nose (z = +0.340)
        b.bare({0.0f, 0.045f, 0.336f}, {0.025f, 0.007f, 0.030f}, aa12::STAINLESS);
        for (float s : {-1.0f, 1.0f}) {
            b.bare({s * 0.0102f, 0.069f, 0.346f}, {0.0032f, 0.048f, 0.0072f}, aa12::STAINLESS, Mat4{}, Shape::Box);
            b.strut({s * 0.0102f, 0.091f, 0.344f}, {s * 0.0102f, 0.046f, 0.326f}, 0.0032f, 0.0068f, aa12::STAINLESS,
                    InstanceKind::WeaponBare);
            b.wedge({s * 0.0102f, 0.058f, 0.336f}, {0.0028f, 0.026f, 0.018f}, aa12::STAINLESS_D, Mat4{},
                    InstanceKind::WeaponBare);
        }
        b.bare({0.0f, 0.055f, 0.341f}, {0.018f, 0.018f, 0.010f}, aa12::STAINLESS_D);
        b.bare({0.0f, 0.0745f, 0.342f}, {0.0030f, 0.019f, 0.0045f}, aa12::STAINLESS, Mat4{}, Shape::Box);
        b.part({0.0f, sightY, 0.3392f}, {0.0028f, 0.0028f, 0.0020f}, 0xFF6B2B, Mat4{}, InstanceKind::Emissive);

        // Rear tall triangular stainless diopter tower above grip (z = -0.064, open sight window in ADS!)
        b.bare({0.0f, 0.045f, -0.070f}, {0.026f, 0.007f, 0.046f}, aa12::STAINLESS);
        for (float s : {-1.0f, 1.0f}) {
            b.bare({s * 0.0105f, 0.072f, -0.054f}, {0.0036f, 0.054f, 0.0068f}, aa12::STAINLESS, Mat4{}, Shape::Box);
            b.strut({s * 0.0105f, 0.097f, -0.058f}, {s * 0.0105f, 0.045f, -0.086f}, 0.0036f, 0.0062f, aa12::STAINLESS,
                    InstanceKind::WeaponBare);
            // Side windage drum & dark screw (outside only, never blocks sight window!)
            b.cylinderX({s * 0.0125f, 0.090f, -0.056f}, 0.0078f, 0.0042f, aa12::STAINLESS, InstanceKind::WeaponBare);
            b.cylinderX({s * 0.0148f, 0.090f, -0.056f}, 0.0042f, 0.0014f, BLACK, InstanceKind::Normal);
            b.cylinderX({s * 0.0118f, 0.056f, -0.076f}, 0.0052f, 0.0032f, aa12::STAINLESS_D, InstanceKind::WeaponBare);
        }
        // Upper rounded sight arch & lower crossbar (leave 17 x 23 mm around sightY completely open!)
        b.bare({0.0f, 0.0985f, -0.056f}, {0.0246f, 0.0042f, 0.012f}, aa12::STAINLESS, Mat4{}, Shape::Box);
        b.cylinderX({0.0f, 0.0995f, -0.056f}, 0.0072f, 0.022f, aa12::STAINLESS, InstanceKind::WeaponBare);
        b.bare({0.0f, 0.0710f, -0.056f}, {0.0215f, 0.0038f, 0.0085f}, aa12::STAINLESS, Mat4{}, Shape::Box);
        model.sightHeight = sightY;
    } else {
        // Flat black Picatinny optic bridge on top spine (tall iron sights cleanly removed!)
        b.steel({0.0f, 0.0455f, 0.002f}, {0.024f, 0.007f, 0.215f}, DARK);
        drawRailNotches(b, 0.0498f, -0.098f, 0.102f, 0.020f);
        b.bare({0.0f, 0.0438f, 0.340f}, {0.018f, 0.0035f, 0.022f}, aa12::STAINLESS_D); // flat front-sight cover plate
        b.setBasis(offsetBox(M4_OPTIC, aa12::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 6) Box magazine (5 / 8 / 12) or iconic 20-round AA-12 drum -----------
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.026f, 0.068f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.016f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::string& mag = t.model(Slot::Magazine);
    if (!pose.magRemoved) {
        if (magMoving) b.setBasis(magMat);
        if (mag == "drum") {
            // Iconic large 20-round AA-12 drum with feed tower, ribbed face & stainless winding key
            const Vec3 tm{0.0f, -0.128f, 0.074f};
            b.steel({0.0f, -0.052f, 0.069f}, {0.035f, 0.054f, 0.070f}, aa12::MAG_GRAY);
            b.cylinderZ(tm, 0.168f, 0.074f, aa12::MAG_GRAY);
            b.cylinderZ(tm + Vec3{0.0f, 0.0f, 0.034f}, 0.172f, 0.008f, DARK);  // front guard ring
            b.cylinderZ(tm + Vec3{0.0f, 0.0f, -0.034f}, 0.172f, 0.008f, DARK); // rear guard ring
            b.cylinderZ(tm, 0.140f, 0.078f, 0x24272D);                         // recessed face
            for (int i = 0; i < 3; ++i) {
                const Mat4 rot = rotationZ(static_cast<float>(i) * (PI / 3.0f));
                b.steel(tm, {0.136f, 0.010f, 0.080f}, aa12::MAG_GRAY, rot, Shape::Box); // 6 radial ribs
            }
            b.cylinderZ(tm, 0.044f, 0.085f, aa12::STAINLESS, InstanceKind::WeaponBare); // center winding knob
            b.cylinderZ(tm, 0.016f, 0.088f, DARK);
            if (t.has(Slot::Ammo)) {
                b.cylinderZ(tm, 0.076f, 0.082f, t.colorOf(Slot::Ammo, 0xC8A23C));
            }
        } else {
            // Slightly forward-canting anthracite AA-12 steel box magazine
            const bool extended = mag == "mag_extended";
            const bool compact = mag == "mag_compact";
            const bool fastMag = mag == "mag_fast";
            const float h = extended ? 0.214f : (compact ? 0.108f : 0.156f);
            const float tiltAngle = -0.050f;
            const Mat4 magTilt = rotationX(tiltAngle);
            const Vec3 down{0.0f, -std::cos(tiltAngle), -std::sin(tiltAngle)};
            const Vec3 fwd{0.0f, -std::sin(tiltAngle), std::cos(tiltAngle)};
            const Vec3 top{0.0f, -0.026f, 0.068f};
            const Vec3 center = top + down * (0.5f * h);
            const Vec3 bottom = top + down * h;

            b.steel(center, {0.035f, h, 0.072f}, aa12::MAG_GRAY, magTilt);
            // Subtle vertical center rib & upper reinforcement collar
            b.steel(center, {0.0366f, h - 0.024f, 0.016f}, 0x25282E, magTilt, Shape::Box);
            if (extended) {
                for (float f : {0.38f, 0.66f}) {
                    b.steel(top + down * (h * f), {0.0372f, 0.008f, 0.068f}, DARK, magTilt, Shape::Box);
                }
            }
            if (fastMag) {
                // Flared rubberized fast-reload bumper + sculpted U-shaped Ranger pull loop
                constexpr unsigned int LOOP_ACCENT = 0xD4682A;
                const Vec3 bp = bottom + down * 0.002f;
                b.polymer(bp, {0.044f, 0.015f, 0.084f}, RUBBER, magTilt);
                b.polymer(bp + down * 0.014f + fwd * 0.018f, {0.024f, 0.018f, 0.007f}, LOOP_ACCENT, magTilt);
                b.polymer(bp + down * 0.014f - fwd * 0.018f, {0.024f, 0.018f, 0.007f}, LOOP_ACCENT, magTilt);
                b.polymer(bp + down * 0.023f, {0.026f, 0.007f, 0.044f}, LOOP_ACCENT, magTilt);
                if (t.has(Slot::Ammo)) {
                    b.polymer(bottom - down * 0.018f, {0.039f, 0.009f, 0.076f},
                              t.colorOf(Slot::Ammo, 0xC8A23C), magTilt);
                }
            } else {
                // Flush steel floorplate
                b.steel(bottom, {0.0385f, 0.010f, 0.077f}, DARK, magTilt);
                if (t.has(Slot::Ammo)) {
                    b.polymer(bottom + down * 0.008f, {0.032f, 0.007f, 0.062f},
                              t.colorOf(Slot::Ammo, 0xC8A23C), magTilt);
                }
            }
        }
        if (magMoving) b.resetBasis();
    }
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, aa12::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- 7) Underbarrel (with compact bottom rail), side rail, charm -----------
    if (t.has(Slot::Underbarrel)) {
        b.steel({0.0f, -0.0315f, 0.235f}, {0.022f, 0.007f, 0.140f}, DARK);
    }
    b.setBasis(offsetBox(M4_UNDERBARREL, aa12::UNDERBARREL));
    Vec3 leftHand = b.point(drawUnderbarrel(b, model, t.model(Slot::Underbarrel), 0.0f, plastic));
    if (t.model(Slot::Underbarrel).empty()) leftHand = {-0.004f, -0.026f, 0.235f};

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (!side.empty()) {
        b.resetBasis();
        b.steel({-0.0265f, 0.015f, 0.265f}, {0.0065f, 0.013f, 0.068f}, DARK);
    }
    b.setBasis(offsetBox(M4_SIDE, aa12::SIDE));
    model.sideRail = b.point(drawSideRail(b, side));
    b.resetBasis();
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, aa12::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magLocal = (mag == "drum") ? Vec3{-0.042f, -0.145f, 0.074f} : Vec3{-0.016f, -0.145f, 0.074f};
            const Vec3 magGrip = transformPoint(magMat, magLocal) + Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 chTarget = chargingHandle + Vec3{-0.022f, 0.012f, -0.014f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.14f * drop, -0.13f * drop};
        }
        drawLongGunHands(b, aa12::GRIP + Vec3{0.004f, 0.006f, 0.006f}, hand);
    }
}

Vec3 slotAnchorAa12(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.095f, -0.005f};
    case Slot::Muzzle: return {0.0f, aa12::BARREL_Y, 0.575f};
    case Slot::Barrel: return {0.0f, 0.025f, 0.445f};
    case Slot::Underbarrel: return {0.0f, -0.068f, 0.235f};
    case Slot::Magazine: return {0.0f, -0.120f, 0.070f};
    case Slot::Ammo: return {-0.032f, 0.012f, 0.068f};
    case Slot::Stock: return {0.0f, -0.006f, -0.255f};
    case Slot::Grip: return {0.0f, -0.105f, -0.088f};
    case Slot::SideRail: return {-0.038f, 0.015f, 0.265f};
    case Slot::Trigger: return {0.0f, -0.060f, -0.022f};
    case Slot::Cosmetic: return {0.0f, 0.016f, 0.215f};
    case Slot::Charm: return aa12::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    default: return slotAnchorAssaultRifle(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
