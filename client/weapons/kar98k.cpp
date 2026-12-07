#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 20. Kar98k (Karabiner 98k — 7.92x57mm Mauser Bolt-Action Rifle)
//     Calibrated from true 90-deg right-side PNG reference (Step a -> c):
//     Total length 111.0 cm (z = -0.466 .. +0.644 m), height 19.8 cm
//     (y = -0.134 .. +0.064 m), bore axis BARREL_Y = +0.038 m, iron sight
//     line y = +0.057 m.
//     Features: rich laminated dark walnut full stock with curved semi-pistol
//     grip, cupped steel buttplate, black steel bolt-takedown disk with bore
//     hole, oval sling cutout with retaining bar, curved steel trigger guard &
//     flush 5-round floorplate, blued Mauser 98 large-ring receiver, exposed
//     bright steel bolt body, dark blued/gunmetal turned-down bolt handle &
//     spherical knob with animated cycling, stripper-clip top-load animation,
//     tangent leaf rear sight, upper walnut handguard, rear barrel band with
//     sling loop, front H-band/nosecap with bayonet lug & slotted cleaning rod,
//     open hooded front sight, Obrez Scout Carbine Kit & 10-Round Trench Kit.
// ---------------------------------------------------------------------------

namespace kar98k_parts {
constexpr float BARREL_Y = 0.038f;
constexpr float BARREL_START = 0.048f;
constexpr float BARREL_LEN_STD = 0.596f; // z = +0.048 .. +0.644 m (600 mm Mauser barrel)

// Attachment mount points (Kar98k local space)
constexpr Vec3 OPTIC{0.0f, 0.060f, -0.040f};
constexpr Vec3 UNDERBARREL{0.0f, 0.008f, 0.230f};
constexpr Vec3 SIDE{-0.028f, 0.026f, 0.285f};
constexpr Vec3 STOCK{0.0f, 0.004f, -0.175f};
constexpr Vec3 GRIP{0.0f, -0.036f, -0.205f};
constexpr Vec3 TRIGGER{0.0f, -0.026f, -0.120f};
constexpr Vec3 AMMO_TAG{-0.0220f, 0.015f, -0.010f};
constexpr Vec3 CHARM{-0.0212f, 0.014f, -0.115f};

// Authentic Kar98k palette from PNG reference (rich dark laminated walnut + blued Mauser steel)
constexpr unsigned int WALNUT = 0x5E2C15;       // rich dark oil-finished Mauser walnut
constexpr unsigned int WALNUT_DARK = 0x3E1B0C;  // deep laminated walnut grain & grip contour
constexpr unsigned int WALNUT_LIGHT = 0x73391C; // warm reddish-brown walnut highlight / handguard
constexpr unsigned int BLUED = 0x1D2128;        // crisp dark blued Mauser 98 steel
constexpr unsigned int GUNMETAL = 0x2A303A;     // dark blued gunmetal bolt handle, knob & bands
constexpr unsigned int BRASS = 0xC9A243;        // 7.92x57mm Mauser brass cartridge case
constexpr unsigned int COPPER = 0xB86A34;       // pointed spitzer jacketed bullet tip
} // namespace kar98k_parts

void buildKar98k(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};
    const std::string& cosmetic = t.model(Slot::Cosmetic);
    const bool camoed = cosmetic == "camo";

    unsigned int wood = kar98k_parts::WALNUT;
    unsigned int woodDark = kar98k_parts::WALNUT_DARK;
    unsigned int woodLight = kar98k_parts::WALNUT_LIGHT;
    unsigned int receiver = kar98k_parts::BLUED;
    if (camoed) {
        wood = t.colorOf(Slot::Cosmetic, kar98k_parts::WALNUT);
        receiver = darken(wood, 0.72f);
        b.applyCamo(wood, receiver, t.pattern());
        woodDark = b.tone(wood, 0.80f);
        woodLight = b.tone(wood, 1.08f);
    }
    const unsigned int barrelCol = camoed ? b.tone(receiver, 0.84f) : kar98k_parts::BLUED;
    const unsigned int bandCol = camoed ? b.tone(receiver, 0.92f) : kar98k_parts::GUNMETAL;

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool obrez = conv == "kar98k_obrez";
    const bool trench = conv == "kar98k_trench";
    const std::string& barrel = t.model(Slot::Barrel);
    const std::string& muzzle = t.model(Slot::Muzzle);
    const std::string& optic = t.model(Slot::Optic);
    const std::string& stock = t.model(Slot::Stock);
    const std::string& grip = t.model(Slot::Grip);
    const std::string& underbarrel = t.model(Slot::Underbarrel);
    const std::string& side = t.model(Slot::SideRail);

    // Barrel length & profile (needed early to size forestock & hardware cleanly)
    float barrelLen = kar98k_parts::BARREL_LEN_STD;
    float barrelDia = 0.0175f;
    if (barrel == "barrel_short") barrelLen = 0.435f;
    else if (barrel == "barrel_carbon") barrelLen = 0.515f;
    else if (barrel == "barrel_long") barrelLen = 0.695f;
    else if (barrel == "barrel_heavy") barrelDia = 0.0235f;
    if (obrez) {
        barrelLen = std::clamp(barrelLen - 0.220f, 0.335f, 0.420f);
    }
    const float barrelEnd = kar98k_parts::BARREL_START + barrelLen;
    const bool fullLengthStock = !obrez && barrelEnd > 0.545f;

    // --- 1) Full Laminated Walnut Stock: Receiver Bed, Forend & Upper Handguard -
    // Receiver/magazine bed (z = -0.156 .. +0.056, bottom slopes -0.015 -> -0.001, top +0.032)
    b.polymer({0.0f, 0.016f, -0.050f}, {0.041f, 0.032f, 0.212f}, wood);
    b.wedge({0.0f, -0.007f, -0.050f}, {0.0402f, 0.016f, 0.208f}, wood, rotationX(PI), InstanceKind::WeaponPolymer);
    // Steel recoil crossbolt lug visible on both sides of receiver bed (z = +0.030, y = +0.013)
    b.cylinderX({0.0f, 0.013f, 0.030f}, 0.0110f, 0.0424f, bandCol, InstanceKind::WeaponSteel);
    b.cylinderX({0.0f, 0.013f, 0.030f}, 0.0052f, 0.0432f, DARK, InstanceKind::WeaponSteel);

    // Main tapered forend from receiver front toward barrel band
    const float forendEnd = obrez ? 0.340f : 0.386f;
    const float forendLen = forendEnd - 0.050f;
    const float forendMid = 0.5f * (0.050f + forendEnd);
    b.polymer({0.0f, 0.025f, forendMid}, {0.037f, 0.020f, forendLen}, wood);
    b.wedge({0.0f, 0.007f, forendMid}, {0.0362f, 0.018f, forendLen - 0.004f}, wood, rotationX(PI),
            InstanceKind::WeaponPolymer);
    // Subtle longitudinal grasping grooves & laminated walnut grain highlights along both flanks
    for (float sx : {-1.0f, 1.0f}) {
        b.polymer({sx * 0.0186f, 0.0225f, 0.5f * (0.115f + forendEnd - 0.035f)},
                  {0.0012f, 0.0055f, forendLen - 0.100f}, woodDark, Mat4{}, Shape::Box);
        b.polymer({sx * 0.0184f, 0.0145f, 0.5f * (0.130f + forendEnd - 0.050f)},
                  {0.0010f, 0.0040f, forendLen - 0.130f}, woodLight, Mat4{}, Shape::Box);
    }

    if (obrez) {
        // Cut-down rounded dark sporterized carbine forend cap
        b.polymer({0.0f, 0.024f, forendEnd + 0.005f}, {0.034f, 0.022f, 0.014f}, woodDark);
    } else if (fullLengthStock) {
        // Slim front forend between rear barrel band and front H-band/nosecap (z = +0.380 .. +0.522)
        b.polymer({0.0f, 0.026f, 0.451f}, {0.031f, 0.022f, 0.144f}, wood);
    } else {
        // Short barrel: clean capped forend ahead of rear barrel band
        b.polymer({0.0f, 0.026f, 0.410f}, {0.031f, 0.022f, 0.054f}, wood);
        b.steel({0.0f, 0.026f, 0.438f}, {0.032f, 0.023f, 0.008f}, bandCol);
    }

    // Upper walnut handguard (z = +0.226 .. forendEnd, rounded crown cleanly covering barrel top in view_top!)
    const float hgStart = 0.226f;
    const float hgEnd = forendEnd - 0.002f;
    const float hgLen = hgEnd - hgStart;
    const float hgMid = 0.5f * (hgStart + hgEnd);
    b.strut({0.0f, 0.0425f, hgStart}, {0.0f, 0.0405f, hgEnd}, 0.0305f, 0.0155f, woodLight, InstanceKind::WeaponPolymer);
    b.cylinderZ({0.0f, 0.0415f, hgMid}, 0.0215f, hgLen - 0.004f, woodLight, InstanceKind::WeaponPolymer);

    // --- 2) Buttstock, Cupped Steel Buttplate & Curved Semi-Pistol Grip ----
    Vec3 rightHand{0.004f, -0.028f, -0.198f};
    if (stock.empty()) {
        // Smooth curved walnut semi-pistol grip wrist (z = -0.260 .. -0.146)
        b.strut({0.0f, -0.024f, -0.232f}, {0.0f, 0.011f, -0.146f}, 0.035f, 0.040f, wood, InstanceKind::WeaponPolymer);
        b.strut({0.0f, -0.038f, -0.222f}, {0.0f, -0.006f, -0.156f}, 0.0342f, 0.024f, wood, InstanceKind::WeaponPolymer);
        b.polymer({0.0f, -0.026f, -0.244f}, {0.036f, 0.062f, 0.042f}, wood, rotationX(0.18f));
        b.cylinderX({0.0f, -0.047f, -0.222f}, 0.030f, 0.0348f, wood, InstanceKind::WeaponPolymer);
        // Subtle darker walnut wrist grip panel
        b.strut({0.0f, -0.018f, -0.218f}, {0.0f, 0.004f, -0.164f}, 0.0366f, 0.022f, woodDark,
                InstanceKind::WeaponPolymer);

        if (obrez) {
            // Obrez Scout Carbine: compact cut-down scout stock & brass grip heel cap
            b.bare({0.0f, -0.059f, -0.232f}, {0.026f, 0.005f, 0.024f}, BRONZE, rotationX(0.28f));
            if (pose.stockVisible) {
                b.strut({0.0f, -0.034f, -0.354f}, {0.0f, -0.022f, -0.250f}, 0.0365f, 0.056f, wood,
                        InstanceKind::WeaponPolymer);
                b.wedge({0.0f, -0.074f, -0.302f}, {0.0355f, 0.048f, 0.104f}, wood, rotationX(PI),
                        InstanceKind::WeaponPolymer);
                // Compact rubber recoil pad
                b.polymer({0.0f, -0.053f, -0.360f}, {0.038f, 0.092f, 0.014f}, RUBBER, rotationX(-0.06f));
                // Compact steel takedown disk
                b.cylinderX({0.0f, -0.042f, -0.305f}, 0.026f, 0.0388f, bandCol, InstanceKind::WeaponSteel);
                b.cylinderX({0.0f, -0.042f, -0.305f}, 0.010f, 0.0396f, BLACK, InstanceKind::Normal);
            }
        } else if (pose.stockVisible) {
            // Full trapezoidal laminated walnut buttstock (z = -0.455 .. -0.254, heel -0.011 / toe -0.133)
            b.strut({0.0f, -0.041f, -0.454f}, {0.0f, -0.022f, -0.254f}, 0.038f, 0.060f, wood,
                    InstanceKind::WeaponPolymer);
            b.wedge({0.0f, -0.0925f, -0.354f}, {0.0370f, 0.081f, 0.200f}, wood, rotationX(PI),
                    InstanceKind::WeaponPolymer);
            // Subtle laminated wood grain striations on rear buttstock flanks (clear of takedown disk & sling slot)
            for (float sx : {-1.0f, 1.0f}) {
                b.strut({sx * 0.0194f, -0.028f, -0.440f}, {sx * 0.0194f, -0.021f, -0.364f}, 0.0008f, 0.008f, woodDark,
                        InstanceKind::WeaponPolymer);
                b.strut({sx * 0.0194f, -0.082f, -0.440f}, {sx * 0.0194f, -0.066f, -0.364f}, 0.0008f, 0.009f, woodLight,
                        InstanceKind::WeaponPolymer);
            }
            // Cupped black steel buttplate (z = -0.466 .. -0.451, heel -0.013, toe -0.134)
            b.steel({0.0f, -0.0735f, -0.457f}, {0.040f, 0.122f, 0.014f}, DARK, rotationX(-0.075f));
            b.steel({0.0f, -0.012f, -0.450f}, {0.036f, 0.005f, 0.018f}, DARK, rotationX(-0.10f)); // top heel tang
            b.cylinderZ({0.0f, -0.032f, -0.465f}, 0.0055f, 0.002f, PIN, InstanceKind::WeaponBare);
            b.cylinderZ({0.0f, -0.114f, -0.459f}, 0.0055f, 0.002f, PIN, InstanceKind::WeaponBare);
            // Classic Kar98k circular black steel bolt-takedown disk with center bore hole
            b.cylinderX({0.0f, -0.047f, -0.342f}, 0.032f, 0.0404f, bandCol, InstanceKind::WeaponSteel);
            b.cylinderX({0.0f, -0.047f, -0.342f}, 0.025f, 0.0410f, DARK, InstanceKind::WeaponSteel);
            b.cylinderX({0.0f, -0.047f, -0.342f}, 0.0115f, 0.0418f, BLACK, InstanceKind::Normal);
            // Vertical oval sling cutout, recessed rear pocket & steel retaining bar
            b.part({0.0f, -0.033f, -0.292f}, {0.0394f, 0.030f, 0.010f}, BLACK, Mat4{}, InstanceKind::Normal);
            b.cylinderY({0.0f, -0.033f, -0.292f}, 0.0038f, 0.028f, STEEL, InstanceKind::WeaponSteel);
            b.polymer({0.0f, -0.033f, -0.278f}, {0.0388f, 0.024f, 0.014f}, woodDark, Mat4{}, Shape::Box);
        }

        // Grip attachment overlays directly on the walnut semi-pistol wrist (all 4 grips visibly distinct!)
        if (grip == "grip_tape" || grip == "grip_quick_ads") {
            const unsigned int tapeCol = (grip == "grip_quick_ads") ? 0xC83A28 : 0x8F7F5E;
            for (int i = 0; i < 3; ++i) {
                const float fi = static_cast<float>(i);
                b.polymer({0.0f, -0.022f + 0.011f * fi, -0.218f + 0.020f * fi}, {0.0388f, 0.038f, 0.013f}, tapeCol,
                          rotationX(-0.36f));
            }
            // Left wrist thumb wrap visible in 1st-person
            b.polymer({-0.0195f, 0.006f, -0.172f}, {0.004f, 0.016f, 0.034f}, tapeCol, rotationX(-0.28f));
        } else if (grip == "grip_ergonomic") {
            // Sculpted ergonomic palm swell + contoured rubber grip bolster
            b.polymer({0.0f, -0.018f, -0.194f}, {0.0415f, 0.032f, 0.056f}, woodDark, rotationX(-0.34f));
            b.polymer({0.0f, -0.048f, -0.222f}, {0.0385f, 0.012f, 0.032f}, RUBBER, rotationX(0.18f));
        } else if (grip == "grip_control") {
            // Full-coverage dark rubberized control sleeve + finger ridges + 1st-person thumb pad
            b.strut({0.0f, -0.020f, -0.224f}, {0.0f, 0.006f, -0.156f}, 0.0392f, 0.036f, RUBBER,
                    InstanceKind::WeaponPolymer);
            for (int i = 0; i < 3; ++i) {
                const float fi = static_cast<float>(i);
                b.polymer({0.0f, -0.032f + 0.009f * fi, -0.214f + 0.016f * fi}, {0.0406f, 0.006f, 0.010f}, DARK,
                          rotationX(-0.34f));
            }
            b.polymer({-0.0200f, 0.007f, -0.168f}, {0.0045f, 0.018f, 0.038f}, RUBBER, rotationX(-0.26f));
        }
    } else {
        // Tactical chassis stock & pistol-grip adapter block (width 0.0364 -> clean clearance vs receiver & drawGrip!)
        b.polymer({0.0f, 0.002f, -0.184f}, {0.0364f, 0.042f, 0.096f}, receiver);
        // Side cheek step docking drawGrip's left-side thumb pad cleanly with zero gap
        b.polymer({-0.0195f, 0.008f, -0.205f}, {0.004f, 0.032f, 0.056f}, receiver);
        if (pose.stockVisible) {
            b.setBasis(offsetBox(M4_STOCK, kar98k_parts::STOCK));
            drawStock(b, stock, wood);
        }
        b.setBasis(offsetBox(M4_GRIP, kar98k_parts::GRIP));
        drawGrip(b, grip, wood);
        b.resetBasis();
        rightHand = {0.004f, -0.036f, -0.205f};
    }

    // --- 3) Trigger Guard, Curved Trigger, Flush Floorplate / Trench 10rd Mag -
    // Flush angled steel internal magazine floorplate following exact stock belly slope (0 overhang!)
    b.strut({0.0f, -0.0120f, -0.092f}, {0.0f, -0.0005f, 0.040f}, 0.022f, 0.0045f, DARK, InstanceKind::WeaponSteel);
    b.cylinderY({0.0f, -0.0125f, -0.084f}, 0.0055f, 0.003f, PIN, InstanceKind::WeaponBare); // floorplate release button

    if (trench) {
        // Authentic WWI/WWII extended 10-round steel Grabenmagazin protruding cleanly below floorplate!
        b.steel({0.0f, -0.044f, -0.024f}, {0.025f, 0.072f, 0.096f}, DARK, rotationX(-0.08f));
        for (float rz : {-0.050f, -0.024f, 0.002f}) {
            b.steel({0.0f, -0.044f, rz}, {0.0272f, 0.058f, 0.007f}, bandCol, rotationX(-0.08f), Shape::Box);
        }
        // Flared steel baseplate + bronze capacity band (0.5 mm proud of ribs -> 0 Z-fight)
        b.steel({0.0f, -0.081f, -0.027f}, {0.0295f, 0.008f, 0.102f}, bandCol, rotationX(-0.08f));
        b.bare({0.0f, -0.071f, -0.026f}, {0.0282f, 0.0045f, 0.088f}, BRONZE, rotationX(-0.08f), Shape::Box);
    }

    // Curved black steel trigger guard bow aligned to exact reference (z = -0.154 .. -0.092, bottom -0.050)
    b.arc({0.0f, -0.013f, -0.092f}, {0.0f, -0.081f, -0.123f}, {0.0f, -0.014f, -0.154f}, 0.0125f, 0.0045f, 10, DARK);
    // Curved trigger deeply docked into receiver/floorplate (top -0.011 -> 0 floating gap!)
    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.steel({0.0f, -0.024f, -0.120f}, {0.0050f, 0.026f, 0.0052f}, trigCol ? trigCol : DARK, rotationX(-0.24f),
            Shape::Box);
    if (trigCol) {
        // Left-side receiver trigger pin visible in 1st-person when an upgraded trigger is installed
        b.cylinderX({-0.0210f, 0.018f, -0.118f}, 0.009f, 0.004f, trigCol);
        b.steel({-0.0215f, 0.018f, -0.104f}, {0.0035f, 0.005f, 0.018f}, trigCol, Mat4{}, Shape::Box);
    }

    // --- 4) Blued Mauser 98 Receiver, Bright Bolt Body & Dark Blued Bolt Handle -
    // Receiver rear bridge (z = -0.148 .. -0.064) & stepped large-ring front ring (z = +0.005 .. +0.055)
    b.steel({0.0f, 0.037f, -0.106f}, {0.034f, 0.021f, 0.084f}, receiver);
    b.cylinderZ({0.0f, 0.0385f, 0.030f}, 0.033f, 0.050f, receiver);
    // Stripper-clip guide bridge boss & thumb cutout rails flanking open ejection/loading port
    b.steel({0.0f, 0.0475f, -0.072f}, {0.026f, 0.005f, 0.016f}, bandCol);
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0145f, 0.0345f, -0.030f}, {0.006f, 0.018f, 0.084f}, receiver);
    }
    b.part({0.0f, 0.037f, -0.030f}, {0.023f, 0.014f, 0.074f}, BLACK, Mat4{}, InstanceKind::Normal);
    model.ejectionPort = {0.018f, 0.045f, -0.028f};

    // Animated Mauser bolt + dark blued/gunmetal turned-down bolt handle & spherical knob
    const float p = pose.pumpRatio;
    const float handKnob = std::max(smoothstep(p / 0.25f), pose.handCharging);
    const float reloadLift = (pose.boltLift > 0.0f || pose.handCharging > 0.0f) ? pose.boltLift : pose.chargingHandle;
    float lift = std::max(smoothstep((p - 0.15f) / 0.25f), reloadLift);
    if (obrez) lift *= 0.30f; // straight-throw fast scout bolt on Obrez kit
    const float back = std::max({smoothstep((p - 0.35f) / 0.65f), pose.chargingHandle, pose.bolt});
    const float stroke = 0.090f * std::clamp(back, 0.0f, 1.0f);

    // Bright machined Mauser bolt cylinder clearly visible in ejection cutout
    b.cylinderZ({0.0f, 0.0395f, -0.050f - stroke}, 0.0198f, 0.144f, BOLT_METAL, InstanceKind::WeaponBare);
    // Mauser non-rotating claw extractor strip along right flank of bolt body
    b.bare({0.0102f, 0.0405f, -0.032f - stroke}, {0.0022f, 0.0045f, 0.080f}, PIN, Mat4{}, Shape::Box);
    // Dark blued bolt shroud & 3-position Mauser flag safety (z = -0.148 .. -0.114, top +0.052)
    b.cylinderZ({0.0f, 0.0405f, -0.128f - stroke}, 0.0235f, 0.032f, receiver);
    if (obrez) {
        b.cylinderZ({0.0f, 0.0405f, -0.112f - stroke}, 0.0252f, 0.006f, BRONZE, InstanceKind::WeaponBare);
    }
    b.steel({0.0f, 0.0485f, -0.132f - stroke}, {0.012f, 0.009f, 0.020f}, DARK);
    b.steel({-0.005f, 0.0505f, -0.136f - stroke}, {0.007f, 0.0075f, 0.011f}, bandCol, rotationZ(0.35f));

    // Dark blued/gunmetal turned-down bolt handle & spherical bolt knob anchored ON bolt axis (0 floating at any angle!)
    const Vec3 boltAxis{0.0f, 0.0395f, -0.100f - stroke};
    const Mat4 boltHandleMat = translation(boltAxis) * rotationZ(1.30f * std::clamp(lift, 0.0f, 1.0f));
    b.setBasis(boltHandleMat);
    // Rotating bolt collar solidly hugging the bolt cylinder (dia 0.0225)
    b.cylinderZ({0.0f, 0.0f, 0.0f}, 0.0225f, 0.013f, bandCol);
    // Short radial neck protruding cleanly from collar to right stock flank
    b.cylinderX({0.014f, -0.002f, 0.0f}, 0.0075f, 0.022f, bandCol);
    // Turned-down shaft hugging right flank closely (sleek view_front silhouette!)
    b.cylinderY({0.0255f, -0.018f, 0.0f}, 0.0072f, 0.034f, bandCol);
    // Rounded spherical bolt knob (dark gunmetal on standard/trench, oversized bronze speed-knob on Obrez)
    const unsigned int knobCol = obrez ? BRONZE : DARK;
    const InstanceKind knobKind = obrez ? InstanceKind::WeaponBare : InstanceKind::WeaponSteel;
    const float knobDia = obrez ? 0.0205f : 0.0175f;
    b.cylinderX({0.027f, -0.0365f, 0.0f}, knobDia, knobDia * 0.82f, knobCol, knobKind);
    b.cylinderY({0.027f, -0.0365f, 0.0f}, knobDia, knobDia * 0.82f, knobCol, knobKind);
    b.cylinderZ({0.027f, -0.0365f, 0.0f}, knobDia, knobDia * 0.82f, knobCol, knobKind);
    const Vec3 knobPos = b.point({0.027f, -0.0365f, 0.0f});
    b.resetBasis();

    // --- 4b) Top-Load 5-Round Brass Stripper Clip Animation (pose.shell >= 0) -
    if (pose.shell >= 0.0f) {
        const float s = std::clamp(pose.shell, 0.0f, 1.0f);
        const float pushDown = smoothstep((s - 0.18f) / 0.62f);
        const float clipLift = smoothstep((s - 0.78f) / 0.22f);
        const unsigned int tipCol = t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, kar98k_parts::COPPER) : kar98k_parts::COPPER;
        auto fl = b.floating();
        // Steel 5-round Mauser charger clip seated vertically in bridge slot (ejects upward as rounds seat)
        b.steel({0.0f, 0.068f + 0.026f * clipLift, -0.072f}, {0.0135f, 0.036f, 0.0055f}, STEEL);
        // Stack of 5 brass 7.92x57mm Mauser cartridges pressed smoothly down into open internal magazine
        for (int i = 0; i < 5; ++i) {
            const float cy = 0.056f + 0.0072f * static_cast<float>(i) - 0.034f * pushDown;
            if (cy >= 0.035f) {
                b.cylinderZ({0.0f, cy, -0.036f}, 0.0070f, 0.054f, kar98k_parts::BRASS, InstanceKind::WeaponBare);
                b.coneZ({0.0f, cy, -0.001f}, 0.0066f, 0.018f, tipCol, false, InstanceKind::WeaponBare);
            }
        }
    }

    // --- 5) Rear Tangent Leaf Sight & Stepped Barrel Collar ----------------
    b.cylinderZ({0.0f, kar98k_parts::BARREL_Y + 0.002f, 0.084f}, 0.027f, 0.064f, barrelCol);
    if (trench) {
        // Trench Kit: reinforced match barrel collar + bronze pressure lock band ahead of receiver ring
        b.cylinderZ({0.0f, kar98k_parts::BARREL_Y + 0.002f, 0.074f}, 0.032f, 0.042f, bandCol);
        b.cylinderZ({0.0f, kar98k_parts::BARREL_Y + 0.002f, 0.098f}, 0.033f, 0.009f, BRONZE, InstanceKind::WeaponBare);
    }
    // Tangent rear sight base, open central V-notch leaf & side range slider buttons (unobstructed ADS channel!)
    b.steel({0.0f, 0.0462f, 0.169f}, {0.024f, 0.015f, 0.114f}, receiver);
    b.steel({0.0f, 0.0536f, 0.174f}, {0.015f, 0.0028f, 0.088f}, bandCol);
    // Split left/right slider side-cheeks & pinch buttons so x = -0.004..+0.004 stays completely open below sightHeight!
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0072f, 0.0585f, 0.128f}, {0.0052f, 0.0072f, 0.015f}, DARK);
        b.cylinderX({sx * 0.0098f, 0.0585f, 0.128f}, 0.0052f, 0.0030f, PIN, InstanceKind::WeaponBare);
    }
    if (optic.empty()) {
        // Crisp rear tangent V-notch ears framing the open central sight corridor
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0058f, 0.0588f, 0.118f}, {0.0036f, 0.0078f, 0.008f}, DARK, Mat4{}, Shape::Box);
        }
    }

    // --- 6) Stepped Barrel, Barrel Bands, Nosecap, Bayonet Lug & Cleaning Rod -
    b.cylinderZ({0.0f, kar98k_parts::BARREL_Y, 0.5f * (0.110f + forendEnd)}, barrelDia + 0.0042f, forendEnd - 0.110f,
                barrelCol);
    b.cylinderZ({0.0f, kar98k_parts::BARREL_Y, kar98k_parts::BARREL_START + 0.5f * barrelLen}, barrelDia, barrelLen,
                barrelCol);

    if (barrel == "barrel_heavy") {
        // Match heavy barrel reinforcement collars ahead of forestock
        for (int i = 0; i < 3; ++i) {
            const float rz = forendEnd + 0.045f + 0.048f * static_cast<float>(i);
            if (rz < barrelEnd - 0.055f) b.cylinderZ({0.0f, kar98k_parts::BARREL_Y, rz}, barrelDia + 0.0045f, 0.009f, bandCol);
        }
    } else if (barrel == "barrel_carbon") {
        // Carbon weave barrel sleeve with brushed steel index bands
        const float csStart = forendEnd + 0.014f;
        const float csEnd = barrelEnd - 0.044f;
        if (csEnd > csStart + 0.04f) {
            b.cylinderZ({0.0f, kar98k_parts::BARREL_Y, 0.5f * (csStart + csEnd)}, barrelDia + 0.0022f, csEnd - csStart,
                        0x22252A);
            for (int i = 0; i < 3; ++i) {
                const float rz = csStart + 0.025f + (csEnd - csStart - 0.050f) * (static_cast<float>(i) * 0.5f);
                b.cylinderZ({0.0f, kar98k_parts::BARREL_Y, rz}, barrelDia + 0.0034f, 0.0045f, BOLT_METAL,
                            InstanceKind::WeaponBare);
            }
        }
    }

    // Rear barrel band with retaining spring & left-side sling loop
    const float rearBandZ = obrez ? 0.332f : 0.386f;
    b.steel({0.0f, 0.032f, rearBandZ}, {0.0355f, 0.037f, 0.019f}, bandCol);
    b.steel({-0.020f, 0.026f, rearBandZ}, {0.005f, 0.014f, 0.012f}, DARK); // left sling loop bracket
    if (!obrez) {
        b.steel({0.0162f, 0.026f, 0.415f}, {0.0022f, 0.0045f, 0.042f}, DARK, Mat4{}, Shape::Box); // band spring
    }

    // Front H-band / nosecap (z = +0.474 .. +0.522) + bayonet lug + slotted cleaning rod
    if (fullLengthStock) {
        b.steel({0.0f, 0.0305f, 0.484f}, {0.0335f, 0.033f, 0.018f}, bandCol);
        b.steel({0.0f, 0.0305f, 0.514f}, {0.0325f, 0.033f, 0.018f}, bandCol);
        b.steel({0.0f, 0.0305f, 0.499f}, {0.0285f, 0.028f, 0.018f}, bandCol);
        // Compact bayonet lug bar protruding forward below barrel (z = +0.520 .. +0.566)
        b.steel({0.0f, 0.0295f, 0.543f}, {0.0105f, 0.0068f, 0.046f}, bandCol);
        // Slim slotted steel cleaning rod protruding forward under barrel (z = +0.515 .. +0.624)
        b.cylinderZ({0.0f, 0.0255f, 0.570f}, 0.0040f, 0.108f, bandCol);
        b.steel({0.0f, 0.0255f, 0.618f}, {0.0044f, 0.0044f, 0.014f}, DARK);
    }

    // --- 7) Open Hooded Front Sight (z = barrelEnd - 0.024) ----------------
    const float frontSightZ = barrelEnd - 0.024f;
    const float yFrontPost = 0.0585f;
    b.cylinderZ({0.0f, kar98k_parts::BARREL_Y, frontSightZ}, barrelDia + 0.0055f, 0.026f, DARK);
    b.steel({0.0f, 0.0465f, frontSightZ}, {0.0095f, 0.007f, 0.024f}, DARK);
    // Open arched/circular protective sight hood (top y = +0.0648, wide open along Z for crisp ADS!)
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0082f, 0.0560f, frontSightZ}, {0.0020f, 0.0135f, 0.024f}, DARK, Mat4{}, Shape::Box);
        b.steel({sx * 0.0056f, 0.0626f, frontSightZ}, {0.0020f, 0.0060f, 0.024f}, DARK,
                rotationZ(sx * 0.25f * PI), Shape::Box);
    }
    b.steel({0.0f, 0.0644f, frontSightZ}, {0.0092f, 0.0020f, 0.024f}, DARK, Mat4{}, Shape::Box);
    // Sharp barleycorn front sight post + high-contrast ivory aim tip centered in open hood
    b.steel({0.0f, 0.0535f, frontSightZ}, {0.0022f, 0.0102f, 0.0038f}, DARK, Mat4{}, Shape::Box);
    if (optic.empty()) {
        b.part({0.0f, yFrontPost - 0.0004f, frontSightZ - 0.0023f}, {0.0020f, 0.0022f, 0.0014f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    }

    // --- 8) Muzzle & Receiver-Mounted Optics -------------------------------
    if (!muzzle.empty()) {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, kar98k_parts::BARREL_Y, barrelEnd}));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    } else {
        b.cylinderZ({0.0f, kar98k_parts::BARREL_Y, barrelEnd - 0.001f}, barrelDia * 0.62f, 0.003f, BLACK,
                    InstanceKind::Normal);
        model.muzzle = {0.0f, kar98k_parts::BARREL_Y, barrelEnd + 0.002f};
    }

    if (optic.empty()) {
        model.sightHeight = yFrontPost;
    } else {
        // Side-saddle Mauser scope mount bridge docked cleanly onto left receiver wall & front ring
        b.steel({-0.0185f, 0.044f, -0.042f}, {0.0055f, 0.018f, 0.130f}, DARK);
        b.cylinderX({-0.0218f, 0.040f, -0.088f}, 0.0055f, 0.003f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({-0.0218f, 0.040f, 0.012f}, 0.0055f, 0.003f, PIN, InstanceKind::WeaponBare);
        b.steel({0.0f, 0.0555f, -0.040f}, {0.022f, 0.0075f, 0.145f}, DARK);
        drawRailNotches(b, 0.0598f, -0.106f, 0.024f, 0.019f);
        b.setBasis(offsetBox(M4_OPTIC, kar98k_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 9) Underbarrel, Side Rail, Ammo Tag, Charm ------------------------
    Vec3 leftHand{-0.004f, 0.002f, 0.215f};
    if (!underbarrel.empty()) {
        // Low-profile steel rail docked solidly into walnut forend underside (extended forward for bipod clamp!)
        const bool isBipod = underbarrel == "bipod";
        const float railFront = isBipod ? 0.332f : 0.285f;
        const float railBack = 0.175f;
        b.steel({0.0f, 0.0095f, 0.5f * (railBack + railFront)}, {0.022f, 0.013f, railFront - railBack}, DARK);
        b.setBasis(offsetBox(M4_UNDERBARREL, kar98k_parts::UNDERBARREL));
        leftHand = b.point(drawUnderbarrel(b, model, underbarrel, pose.bipodRatio, wood));
        b.resetBasis();
    }
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        b.steel({-0.0205f, 0.026f, 0.285f}, {0.009f, 0.012f, 0.068f}, DARK);
        b.setBasis(offsetBox(M4_SIDE, kar98k_parts::SIDE));
        model.sideRail = b.point(drawSideRail(b, side));
        b.resetBasis();
    }
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, kar98k_parts::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, kar98k_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 10) First-Person & Studio Hands (bolt cycling + stripper-clip feed) -
    if (pose.hands) {
        if (handKnob > 0.0f) {
            rightHand = lerp(rightHand, knobPos + Vec3{0.010f, -0.010f, -0.010f}, handKnob);
        }
        if (pose.handAux > 0.0f || pose.shell >= 0.0f) {
            const float wLoad = std::max(pose.handAux, pose.shell >= 0.0f ? 1.0f : 0.0f);
            const float s = std::clamp(pose.shell, 0.0f, 1.0f);
            const Vec3 clipHand{-0.012f, 0.080f - 0.024f * smoothstep((s - 0.18f) / 0.62f), -0.048f};
            leftHand = lerp(leftHand, clipHand, std::clamp(wLoad, 0.0f, 1.0f));
        }
        drawLongGunHands(b, rightHand, leftHand);
    }
}

Vec3 slotAnchorKar98k(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.095f, -0.040f};
    case Slot::Muzzle: return {0.0f, kar98k_parts::BARREL_Y, 0.650f};
    case Slot::Barrel: return {0.0f, 0.056f, 0.440f};
    case Slot::Underbarrel: return {0.0f, -0.030f, 0.230f};
    case Slot::Magazine: return {0.0f, -0.028f, -0.025f};
    case Slot::Ammo: return {-0.030f, 0.015f, -0.010f};
    case Slot::Stock: return {0.0f, -0.035f, -0.350f};
    case Slot::Grip: return {0.0f, -0.046f, -0.215f};
    case Slot::SideRail: return {-0.036f, 0.026f, 0.285f};
    case Slot::Trigger: return {0.0f, -0.036f, -0.120f};
    case Slot::ConversionKit: return {0.048f, 0.022f, -0.060f};
    case Slot::Cosmetic: return {0.0f, 0.018f, 0.160f};
    case Slot::Charm: return kar98k_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return slotAnchorAssaultRifle(slot);
}

} // namespace milly
