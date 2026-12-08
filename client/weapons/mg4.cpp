#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 25. H&K MG4 (5.56x45mm NATO Light Belt-Fed Squad Automatic Weapon)
//     Calibrated from true 90-deg side-profile reference:
//     Total length ~96.0 cm (z = -0.363 .. +0.597 m), height ~27.8 cm
//     (y = -0.171 .. +0.106 m), width ~7.6 cm (pouch + exposed left belt).
//     Features: side-folding HK solid polymer buttstock with curved comb,
//     4 vertical rear butt ribs, olive sling band & left folding hinge;
//     slab-sided German receiver with longitudinal stamping ribs, ambidextrous
//     HK safety selector, squared winter trigger guard, right-side folding
//     charging handle & bottom ejection chute; articulated hinged top feed
//     cover with full Picatinny rail & tall HK protected aperture/drum sights
//     (auto-folding flat under optics); weathered olive-brown 100-rd soft ammo
//     pouch with vertical strap & snap stud; prominent exposed 8-round 5.56mm
//     brass cartridge belt with black M27 links climbing up the -X side into
//     the feed tray (animated with beltFeed/magDrop/topCover); sculpted flared
//     polymer forend with 6 deep diagonal grip ribs & rear thumb-rest arch;
//     perforated top heatshield, forward side rails, stowed/deployed bipod,
//     18" slim barrel, HK slotted flash hider, and MG4 KE / MG5 7.62mm kits.
// ---------------------------------------------------------------------------

namespace mg4_parts {
constexpr float BARREL_Y = 0.030f;
constexpr float SIGHT_LINE = 0.088f;

// Local attachment mount points (calibrated in Step (a))
constexpr Vec3 OPTIC{0.0f, 0.075f, 0.010f};
constexpr Vec3 UNDERBARREL{0.0f, -0.038f, 0.255f};
constexpr Vec3 SIDE{-0.029f, 0.022f, 0.345f};
constexpr Vec3 STOCK{0.0f, 0.012f, -0.180f};
constexpr Vec3 GRIP{0.0f, -0.084f, -0.082f};
constexpr Vec3 TRIGGER{0.0f, -0.044f, -0.020f};
constexpr Vec3 MAGAZINE{0.0f, -0.050f, 0.103f};
constexpr Vec3 AMMO_TAG{-0.0270f, 0.022f, 0.020f};
constexpr Vec3 CHARM{-0.0272f, 0.012f, -0.145f};

// Authentic HK MG4 material palette
constexpr unsigned int MG4_BODY = 0x25282E;   // matte German charcoal-black receiver & polymer
constexpr unsigned int MG4_STEEL = 0x1C1F24;  // dark anodized steel shroud, rails & barrel
constexpr unsigned int MG4_POUCH = 0x464438;  // weathered dark olive-brown soft ammo pouch
constexpr unsigned int MG4_SLING = 0x3B3A32;  // muted olive-charcoal stock sling band
constexpr unsigned int MG4_BRASS = 0xD4AC4A;  // exposed 5.56mm brass casings
constexpr unsigned int MG4_COPPER = 0xB86D3A; // copper-jacketed spitzer bullet tips

// HK MG4 side-folding solid polymer buttstock (z = -0.363 .. -0.175).
void drawMg4Stock(WeaponBuilder& b, const PartBox& hingeBlock, unsigned int stockCol) {
    const unsigned int stockTrim = b.tone(stockCol, 0.82f);

    // Left-side (-X) vertical folding hinge knuckle + vertical steel pivot pin
    b.polymer({-0.0252f, 0.016f, -0.182f}, {0.0085f, 0.056f, 0.016f}, DARK);
    b.cylinderY({-0.0268f, 0.016f, -0.182f}, 0.0056f, 0.060f, PIN, InstanceKind::WeaponBare);
    // Right-side folding release catch button
    b.steel({0.0245f, 0.022f, -0.182f}, {0.0045f, 0.018f, 0.014f}, STEEL);

    // Main horizontal stock neck & body (z = -0.354 .. -0.176, y = -0.016 .. +0.044)
    b.behind(hingeBlock, {0.042f, 0.060f, 0.176f}, stockCol, {0.0f, -0.006f, 0.0f}, InstanceKind::WeaponPolymer);

    // Front-top comb transition sloping gently down from receiver top (+0.055 at -0.178 to +0.044 at -0.236)
    b.wedge({0.0f, 0.049f, -0.205f}, {0.0402f, 0.013f, 0.058f}, stockCol, Mat4{}, InstanceKind::WeaponPolymer);
    // Rear rising HK saddle comb sloping smoothly up to rear heel (+0.064 at -0.354)
    b.wedge({0.0f, 0.053f, -0.304f}, {0.0402f, 0.022f, 0.104f}, stockCol, rotationY(PI), InstanceKind::WeaponPolymer);

    // Stepped lower rear toe block (z = -0.354 .. -0.268, y = -0.050 .. -0.010)
    b.polymer({0.0f, -0.030f, -0.311f}, {0.0404f, 0.040f, 0.086f}, stockCol);

    // 4 signature vertical molded ribs on both flanks of rear buttstock (z = -0.344 .. -0.284)
    for (float sx : {-0.0210f, 0.0210f}) {
        for (int i = 0; i < 4; ++i) {
            const float rz = -0.340f + 0.017f * static_cast<float>(i);
            b.polymer({sx, -0.004f, rz}, {0.0020f, 0.066f, 0.0055f}, stockTrim, Mat4{}, Shape::Box);
            b.part({sx + (sx < 0.0f ? -0.0008f : 0.0008f), -0.004f, rz + 0.0055f}, {0.0010f, 0.062f, 0.0032f}, BLACK,
                   Mat4{}, InstanceKind::Normal);
        }
    }

    // Muted olive-charcoal sling retention band wrapping outside stock ribs + vertical hinge keeper loop
    b.polymer({0.0f, 0.012f, -0.278f}, {0.0462f, 0.013f, 0.150f}, MG4_SLING);
    b.polymer({0.0f, 0.012f, -0.200f}, {0.0480f, 0.064f, 0.012f}, MG4_SLING); // vertical collar strap
    b.steel({-0.0242f, 0.012f, -0.258f}, {0.0035f, 0.017f, 0.010f}, DARK);    // sling keeper buckle
    b.cylinderX({-0.0228f, -0.019f, -0.200f}, 0.009f, 0.008f, PIN, InstanceKind::WeaponBare); // lower sling loop lug

    // Contoured ribbed black rubber recoil buttpad (z = -0.363 .. -0.351, y = -0.052 .. +0.063)
    const PartBox pad = b.polymer({0.0f, 0.0055f, -0.357f}, {0.044f, 0.115f, 0.0125f}, RUBBER);
    for (int i = 0; i < 6; ++i) {
        b.polymer({0.0f, -0.040f + 0.018f * static_cast<float>(i), pad.back() - 0.0010f}, {0.036f, 0.0045f, 0.0025f},
                  BLACK, Mat4{}, Shape::Box);
    }
}

// HK slotted birdcage flash suppressor (z = barrelEnd .. barrelEnd + 0.053). Returns frontmost Z.
float drawMg4FlashHider(WeaponBuilder& b, float barrelEnd) {
    // Stepped jam nut & wrench collar
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.004f}, 0.0215f, 0.010f, STEEL);
    b.steel({0.0f, BARREL_Y, barrelEnd + 0.012f}, {0.0215f, 0.0215f, 0.008f}, DARK);
    // Main slotted HK flash suppressor cage
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.033f}, 0.0232f, 0.038f, DARK);
    // Lateral & top flash-suppression slots (0.6 mm proud of cage radius for crisp contrast)
    b.part({0.0f, BARREL_Y, barrelEnd + 0.031f}, {0.0246f, 0.0050f, 0.020f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.part({0.0f, BARREL_Y + 0.0075f, barrelEnd + 0.031f}, {0.0050f, 0.0105f, 0.020f}, BLACK, Mat4{},
           InstanceKind::Normal);
    b.part({0.0f, BARREL_Y - 0.0075f, barrelEnd + 0.031f}, {0.0050f, 0.0105f, 0.020f}, BLACK, Mat4{},
           InstanceKind::Normal);
    // Front reinforcing crown ring & deep muzzle bore
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.050f}, 0.0236f, 0.005f, STEEL);
    b.cylinderZ({0.0f, BARREL_Y, barrelEnd + 0.0528f}, 0.012f, 0.0025f, BLACK, InstanceKind::Normal);
    return barrelEnd + 0.053f;
}

} // namespace mg4_parts

void buildMg4(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int bodyCol = mg4_parts::MG4_BODY;
    unsigned int steelCol = mg4_parts::MG4_STEEL;
    unsigned int pouchCol = mg4_parts::MG4_POUCH;
    unsigned int stockCol = mg4_parts::MG4_BODY;
    unsigned int gripCol = mg4_parts::MG4_BODY;
    unsigned int forendCol = mg4_parts::MG4_BODY;

    if (t.model(Slot::Cosmetic) == "camo") {
        const unsigned int light = t.colorOf(Slot::Cosmetic, mg4_parts::MG4_BODY);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        steelCol = dark;
        pouchCol = b.tone(light, 0.84f);
        stockCol = b.tone(light, 0.92f);
        gripCol = b.tone(dark, 0.90f);
        forendCol = b.tone(light, 0.88f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool ke = conv == "mg4_ke";
    const bool mg5 = conv == "mg4_mg5";

    // --- 1. Slab-Sided German Receiver & Lower Trigger Housing (z = -0.175 .. +0.175) ---
    const PartBox receiver = b.steel({0.0f, 0.025f, 0.000f}, {0.052f, 0.060f, 0.350f}, bodyCol);

    // Signature HK longitudinal stiffening ribs & horizontal stamping channel on both flanks
    const unsigned int ribCol = b.tone(bodyCol, 0.84f);
    for (float sx : {-1.0f, 1.0f}) {
        // Rear section behind belt feedway (z = -0.168 .. +0.064)
        b.steel({sx * 0.0268f, 0.028f, -0.052f}, {0.0024f, 0.0075f, 0.232f}, ribCol, Mat4{}, Shape::Box);
        b.steel({sx * 0.0268f, 0.007f, -0.052f}, {0.0024f, 0.0065f, 0.232f}, ribCol, Mat4{}, Shape::Box);
        b.part({sx * 0.0264f, 0.0175f, -0.052f}, {0.0014f, 0.0042f, 0.228f}, BLACK, Mat4{}, InstanceKind::Normal);
        // Forward trunnion flank plate ahead of belt (z = +0.136 .. +0.172)
        b.steel({sx * 0.0268f, 0.024f, 0.154f}, {0.0024f, 0.026f, 0.036f}, ribCol, Mat4{}, Shape::Box);
        // Authentic HK receiver cross-pins (matching reference photo)
        for (float pz : {-0.148f, -0.128f, -0.002f, 0.018f}) {
            b.cylinderX({sx * 0.0266f, 0.044f, pz}, 0.0065f, 0.0032f, PIN, InstanceKind::WeaponBare);
        }
    }
    if (mg5) {
        // HK MG5 7.62mm NATO heavy reinforcement flank strakes & bronze caliber collar accent
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0278f, 0.042f, -0.050f}, {0.0030f, 0.010f, 0.190f}, BRONZE, Mat4{}, Shape::Box);
        }
    }

    // Lower polymer trigger housing under rear receiver (z = -0.142 .. +0.018, y = -0.026 .. -0.003)
    b.below(receiver, {0.044f, 0.023f, 0.160f}, bodyCol, {0.0f, 0.0f, -0.062f}, InstanceKind::WeaponPolymer);
    // Ambidextrous HK thumb safety / fire selector lever + red/white markings above grip
    for (float sx : {-1.0f, 1.0f}) {
        b.cylinderX({sx * 0.0230f, -0.013f, -0.068f}, 0.010f, 0.005f, DARK);
        b.steel({sx * 0.0248f, -0.010f, -0.075f}, {0.0035f, 0.0055f, 0.018f}, STEEL, rotationX(-0.35f));
        b.part({sx * 0.0226f, -0.008f, -0.054f}, {0.0012f, 0.0028f, 0.0028f}, 0xCC3028, Mat4{}, InstanceKind::Normal);
        b.part({sx * 0.0226f, -0.015f, -0.054f}, {0.0012f, 0.0028f, 0.0028f}, 0xD4D8DE, Mat4{}, InstanceKind::Normal);
        // Trigger housing takedown pins
        b.cylinderX({sx * 0.0226f, -0.012f, 0.006f}, 0.0075f, 0.0030f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({sx * 0.0226f, -0.010f, -0.126f}, 0.0065f, 0.0030f, PIN, InstanceKind::WeaponBare);
    }

    // Under-receiver bottom spent-brass ejection housing (z = +0.014 .. +0.070, y = -0.042 .. -0.002)
    b.below(receiver, {0.044f, 0.038f, 0.056f}, steelCol, {0.0f, 0.0f, 0.042f});
    b.part({0.0f, -0.0422f, 0.042f}, {0.024f, 0.0020f, 0.042f}, BLACK, Mat4{}, InstanceKind::Normal); // bottom chute
    model.ejectionPort = {0.0f, -0.043f, 0.042f};

    // Right-side (+X) non-reciprocating folding charging handle & empty-link ejection port
    const float boltStroke = 0.062f * std::max(pose.bolt, pose.chargingHandle);
    b.part({0.0268f, 0.022f, 0.025f}, {0.0016f, 0.0065f, 0.132f}, BLACK, Mat4{}, InstanceKind::Normal); // track slot
    const Vec3 chPos{0.0315f, 0.022f, 0.078f - boltStroke};
    b.cylinderX(chPos - Vec3{0.004f, 0.0f, 0.0f}, 0.0075f, 0.014f, STEEL); // stem rooted cleanly in receiver
    b.polymer(chPos + Vec3{0.0035f, 0.0f, -0.008f}, {0.0075f, 0.010f, 0.024f}, RUBBER); // folded charging knob
    // Right-side empty link ejection port
    b.part({0.0268f, 0.038f, 0.102f}, {0.0018f, 0.018f, 0.052f}, BLACK, Mat4{}, InstanceKind::Normal);
    b.bare({0.0274f, 0.038f, 0.106f - 0.55f * boltStroke}, {0.0018f, 0.013f, 0.022f}, BOLT_METAL, Mat4{}, Shape::Box);

    // --- 2. Articulated Hinged Top Feed-Tray Cover & Full Picatinny Rail ---
    const float coverOpen = std::clamp(pose.topCover, 0.0f, 1.0f);
    const Vec3 coverPivot{0.0f, 0.056f, 0.142f};

    // Stationary front cover hinge & iconic HK quick-change barrel latch boss (z = +0.136 .. +0.194)
    b.steel({0.0f, 0.054f, 0.165f}, {0.044f, 0.024f, 0.056f}, steelCol);
    b.cylinderX(coverPivot, 0.010f, 0.054f, PIN, InstanceKind::WeaponBare); // hinge pin
    // Prominent circular quick-change barrel cam drum on left flank (signature MG4 detail!)
    b.cylinderX({-0.0225f, 0.055f, 0.164f}, 0.021f, 0.007f, DARK);
    b.cylinderX({-0.0258f, 0.055f, 0.164f}, 0.011f, 0.0035f, PIN, InstanceKind::WeaponBare);
    b.steel({0.0f, 0.066f, 0.172f}, {0.028f, 0.006f, 0.022f}, DARK); // top barrel-lock tab

    // Stationary recessed internal feed tray revealed when top cover opens
    if (coverOpen > 1.0e-4f) {
        b.part({0.0f, 0.0552f, 0.015f}, {0.042f, 0.0025f, 0.210f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.steel({0.0f, 0.0558f, 0.100f}, {0.044f, 0.0024f, 0.062f}, DARK, Mat4{}, Shape::Box); // feed tray guide plate
        b.steel({-0.016f, 0.0575f, 0.100f}, {0.005f, 0.004f, 0.056f}, STEEL);                   // cartridge stop rail
    }

    const Mat4 coverMat =
        coverOpen > 1.0e-4f
            ? (translation(coverPivot) * rotationX(0.95f * coverOpen) * translation(-coverPivot))
            : Mat4{};
    if (coverOpen > 1.0e-4f) b.setBasis(coverMat);

    // Front cover hinge knuckle sleeve (wraps around coverPivot so cover never detaches at topCover=1!)
    b.cylinderX(coverPivot, 0.014f, 0.036f, b.tone(bodyCol, 0.88f));
    // Beveled feed-tray top cover body (z = -0.118 .. +0.145, y = +0.053 .. +0.069)
    const PartBox topCover = b.steel({0.0f, 0.061f, 0.013f}, {0.048f, 0.016f, 0.262f}, b.tone(bodyCol, 0.90f));
    // Rear top-cover spring latch paddles & release button
    b.steel({0.0f, 0.064f, -0.122f}, {0.034f, 0.011f, 0.014f}, DARK);
    b.cylinderX({0.0f, 0.064f, -0.122f}, 0.006f, 0.040f, PIN, InstanceKind::WeaponBare);
    // Full top Picatinny rail (z = -0.106 .. +0.128, top = +0.075)
    const PartBox topRail = b.above(topCover, {0.023f, 0.007f, 0.234f}, DARK, {0.0f, 0.0f, -0.002f});
    for (float z = -0.100f; z <= 0.122f; z += 0.014f) {
        b.steel({0.0f, topRail.top() + 0.0010f, z}, {0.020f, 0.0022f, 0.0065f}, STEEL, Mat4{}, Shape::Box);
    }

    // Rear Iron Sight Tower (tall HK protected drum aperture) OR Optic (rides cleanly on top cover)
    const std::string& optic = t.model(Slot::Optic);
    model.sightHeight = mg4_parts::SIGHT_LINE;
    if (optic.empty()) {
        const float rZ = -0.054f;
        // Clamped sight rail base (z = -0.084 .. -0.024, y = +0.073 .. +0.081)
        b.steel({0.0f, 0.077f, rZ}, {0.030f, 0.008f, 0.060f}, DARK);
        // Left & right tall HK protective side walls (open sight channel x = -0.010 .. +0.010, y = +0.081 .. +0.102!)
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0126f, 0.0925f, rZ - 0.004f}, {0.0050f, 0.026f, 0.048f}, DARK);
            // Front sloped nose bevel of sight hood
            b.wedge({sx * 0.0124f, 0.089f, rZ + 0.024f}, {0.0046f, 0.018f, 0.010f}, DARK);
        }
        // Thin arched protective top hood bridge (high at +0.1045 so ADS view through y=+0.088 is 100% open!)
        b.steel({0.0f, 0.1042f, rZ - 0.004f}, {0.028f, 0.0036f, 0.044f}, DARK);
        // Inner rear aperture peep flanges (leaving clear 1.1 cm circular sight opening at x=0, y=0.088)
        b.steel({-0.0088f, 0.088f, rZ - 0.024f}, {0.0042f, 0.012f, 0.005f}, STEEL);
        b.steel({0.0088f, 0.088f, rZ - 0.024f}, {0.0042f, 0.012f, 0.005f}, STEEL);
        // Signature circular HK range/elevation drum turret & 4 bolts on left wall
        b.cylinderX({-0.0160f, 0.091f, rZ - 0.002f}, 0.016f, 0.004f, STEEL);
        b.cylinderX({-0.0176f, 0.091f, rZ - 0.002f}, 0.008f, 0.0025f, PIN, InstanceKind::WeaponBare);
        for (float dz : {-0.018f, 0.014f}) {
            b.cylinderX({-0.0156f, 0.082f, rZ + dz}, 0.0042f, 0.0022f, PIN, InstanceKind::WeaponBare);
        }
    } else {
        const Mat4 opticBase = offsetBox(M4_OPTIC, mg4_parts::OPTIC);
        WeaponBuilder ob{model};
        ob.setBasis(coverOpen > 1.0e-4f ? (coverMat * opticBase) : opticBase);
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = transformPoint(opticBase, {0.0f, opticY, 0.0f}).y;
    }
    if (coverOpen > 1.0e-4f) b.resetBasis();

    // --- 3. HK Side-Folding Polymer Buttstock (z = -0.363 .. -0.175) ---
    const PartBox rearBlock = b.behind(receiver, {0.048f, 0.056f, 0.014f}, DARK, {0.0f, -0.002f, 0.0f});
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            mg4_parts::drawMg4Stock(b, rearBlock, stockCol);
        } else if (stock == "no_stock") {
            b.steel({0.0f, 0.018f, rearBlock.back() - 0.006f}, {0.042f, 0.048f, 0.012f}, DARK);
            b.cylinderZ({0.0f, 0.018f, rearBlock.back() - 0.014f}, 0.022f, 0.008f, STEEL);
            b.cylinderZ({0.0f, 0.018f, rearBlock.back() - 0.019f}, 0.011f, 0.005f, PIN, InstanceKind::WeaponBare);
        } else {
            WeaponBuilder sb{model};
            sb.setBasis(offsetBox(M4_STOCK, mg4_parts::STOCK));
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 4. HK Pistol Grip & Squared Winter Trigger Guard ---
    const std::string& grip = t.model(Slot::Grip);
    if (grip.empty()) {
        const Mat4 gripTilt = rotationX(0.32f);
        // Upper sculpted HK backstrap neck docking cleanly into lower trigger housing
        b.polymer({0.0f, -0.032f, -0.088f}, {0.031f, 0.028f, 0.052f}, gripCol);
        // Main contoured HK polymer pistol grip (z = -0.118 .. -0.054, y = -0.132 .. -0.024)
        b.polymer({0.0f, -0.080f, -0.082f}, {0.031f, 0.106f, 0.041f}, gripCol, gripTilt);
        // Molded recessed/raised HK vertical side grip panels & front finger swell
        b.polymer({0.0f, -0.082f, -0.083f}, {0.0332f, 0.072f, 0.026f}, b.tone(gripCol, 0.82f), gripTilt);
        for (int i = 0; i < 3; ++i) {
            const float f = static_cast<float>(i);
            b.polymer({0.0f, -0.062f - 0.018f * f, -0.059f - 0.006f * f}, {0.026f, 0.0055f, 0.006f},
                      b.tone(gripCol, 0.78f), gripTilt);
        }
        // Flared HK pistol grip floorplate heel
        b.polymer({0.0f, -0.130f, -0.098f}, {0.035f, 0.009f, 0.048f}, RUBBER, gripTilt);
    } else {
        WeaponBuilder gb{model};
        gb.setBasis(offsetBox(M4_GRIP, mg4_parts::GRIP));
        gb.camoKind = b.camoKind;
        gb.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) gb.camoColor[i] = b.camoColor[i];
        drawGrip(gb, grip, gripCol);
    }

    // Enlarged squared HK polymer winter trigger guard (z = -0.058 .. +0.015, y = -0.072 .. -0.024)
    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.polymer({0.0f, -0.070f, -0.022f}, {0.014f, 0.0075f, 0.070f}, DARK);
    b.polymer({0.0f, -0.047f, 0.013f}, {0.014f, 0.050f, 0.0085f}, DARK);
    b.polymer({0.0f, -0.047f, -0.056f}, {0.014f, 0.050f, 0.0085f}, DARK);
    // Curved steel trigger rooted cleanly into lower trigger housing (0 mm gap -> 0 floating islands!)
    b.steel({0.0f, -0.039f, -0.019f}, {0.006f, 0.034f, 0.008f}, trigCol ? trigCol : DARK, rotationX(-0.24f));
    if (trigCol) {
        // High-visibility trigger pin accent on left lower receiver (visible in first-person)
        b.cylinderX({-0.0228f, -0.018f, -0.020f}, 0.0095f, 0.0045f, trigCol);
        b.steel({-0.0236f, -0.018f, -0.006f}, {0.0032f, 0.0055f, 0.016f}, trigCol, Mat4{}, Shape::Box);
    }

    // --- 5. Weathered 100-rd Soft Camo Ammo Pouch & Exposed 5.56mm Brass Belt (-X) ---
    // Stationary ammo pouch steel hanger bracket under feedway & left feedway mouth hood
    b.steel({0.0f, -0.024f, 0.101f}, {0.048f, 0.040f, 0.066f}, DARK);
    b.steel({-0.028f, 0.049f, 0.101f}, {0.016f, 0.014f, 0.064f}, DARK); // upper left feedway hood

    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.050f, 0.101f};
    const Vec3 magOffset{0.0f, -0.21f * drop, 0.020f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};

    const std::string& mag = t.model(Slot::Magazine);
    Vec3 pouchSize{0.064f, 0.116f, 0.068f};
    if (mag == "belt_small" || (ke && mag.empty())) pouchSize = {0.054f, 0.088f, 0.060f};
    else if (mag == "mag_extended") pouchSize = {0.078f, 0.132f, 0.082f};
    else if (mag == "belt_large") pouchSize = {0.094f, 0.142f, 0.096f};
    else if (mg5 && mag.empty()) pouchSize = {0.074f, 0.122f, 0.080f};

    const float pouchTop = -0.055f;
    const float pouchCenterY = pouchTop - 0.5f * pouchSize.y;
    const float pouchBottom = pouchTop - pouchSize.y;
    const unsigned int pouchTrim = b.tone(pouchCol, 0.80f);

    if (!pose.magRemoved) {
        if (magMoving) b.setBasis(magMat);
        // Dark molded polymer feed-throat collar docking pouch solidly to bottom hanger
        b.steel({0.0f, pouchTop + 0.009f, 0.101f}, {pouchSize.x * 0.78f, 0.024f, pouchSize.z * 0.90f}, DARK);
        // Main weathered olive-brown soft ammo pouch body
        b.polymer({0.0f, pouchCenterY, 0.101f}, pouchSize, pouchCol);
        // Reinforced dark vertical side-edge seam piping + dark bottom bumper pad
        for (float dz : {-0.5f * pouchSize.z + 0.0018f, 0.5f * pouchSize.z - 0.0018f}) {
            for (float sx : {-1.0f, 1.0f}) {
                b.polymer({sx * (0.5f * pouchSize.x - 0.001f), pouchCenterY, 0.101f + dz},
                          {0.005f, pouchSize.y - 0.004f, 0.005f}, DARK, Mat4{}, Shape::Box);
            }
        }
        b.polymer({0.0f, pouchBottom + 0.004f, 0.101f}, {pouchSize.x + 0.0022f, 0.009f, pouchSize.z + 0.0022f}, DARK);
        // Mottled fabric side panel depth on both flanks
        b.polymer({0.0f, pouchCenterY - 0.006f, 0.101f}, {pouchSize.x + 0.0016f, pouchSize.y * 0.66f, pouchSize.z * 0.66f},
                  pouchTrim, Mat4{}, Shape::Box);
        // Signature vertical black center webbing strap, zipper seam & metallic snap stud on -X face
        const float leftFace = -0.5f * pouchSize.x;
        b.polymer({leftFace - 0.0012f, pouchCenterY, 0.101f}, {0.0030f, pouchSize.y - 0.006f, 0.014f}, DARK, Mat4{},
                  Shape::Box);
        b.part({leftFace - 0.0028f, pouchCenterY - 0.008f, 0.101f}, {0.0010f, pouchSize.y * 0.68f, 0.0036f}, BLACK,
               Mat4{}, InstanceKind::Normal);
        // Upper pouch closure flap + brass/steel snap button at y = pouchTop - 0.024
        b.polymer({leftFace - 0.0018f, pouchTop - 0.018f, 0.101f}, {0.0036f, 0.026f, pouchSize.z * 0.54f}, DARK);
        b.cylinderX({leftFace - 0.0040f, pouchTop - 0.024f, 0.101f}, 0.0065f, 0.0026f, PIN, InstanceKind::WeaponBare);
        // Horizontal nylon compression ribs on large 200-rd box
        if (mag == "belt_large") {
            for (int i = -1; i <= 1; ++i) {
                b.polymer({0.0f, pouchCenterY + 0.032f * static_cast<float>(i), 0.101f},
                          {pouchSize.x + 0.0036f, 0.009f, pouchSize.z + 0.0036f}, DARK, Mat4{}, Shape::Box);
            }
        }
        if (t.has(Slot::Ammo)) {
            b.polymer({0.0f, pouchBottom + 0.020f, 0.101f}, {pouchSize.x + 0.0048f, 0.012f, pouchSize.z + 0.0048f},
                      t.colorOf(Slot::Ammo, 0xC8A23C));
        }
        if (magMoving) b.resetBasis();

        // Prominent exposed 8-round 5.56mm brass cartridge belt climbing -X side (y = -0.052 .. +0.048)
        const float beltOff = std::clamp(pose.beltFeed, 0.0f, 1.0f);
        const unsigned int tipCol = t.has(Slot::Ammo) ? t.colorOf(Slot::Ammo, mg4_parts::MG4_COPPER) : mg4_parts::MG4_COPPER;
        const Vec3 beltShift = magOffset * 0.5f + Vec3{-0.008f * beltOff, -0.032f * beltOff, 0.0f};
        // Continuous steel belt backing channel & M27 link spine (keeps all 8 rounds 100% connected!)
        b.steel(Vec3{-0.0295f, -0.001f, 0.100f} + beltShift, {0.012f, 0.114f, 0.022f}, DARK);
        const float roundDiam = mg5 ? 0.0108f : 0.0094f;
        const float caseLen = mg5 ? 0.042f : 0.036f;
        for (int i = 0; i < 8; ++i) {
            const float ry = -0.050f + 0.0142f * static_cast<float>(i);
            const Vec3 rp = Vec3{-0.0338f, ry, 0.095f} + beltShift;
            // Brass cartridge rim + main case + tapered shoulder + copper spitzer bullet tip
            b.cylinderZ(rp - Vec3{0.0f, 0.0f, 0.5f * caseLen + 0.0012f}, roundDiam * 1.04f, 0.0028f,
                        darken(mg4_parts::MG4_BRASS, 0.86f), InstanceKind::WeaponBare);
            b.cylinderZ(rp, roundDiam, caseLen, mg4_parts::MG4_BRASS, InstanceKind::WeaponBare);
            b.frustumZ(rp + Vec3{0.0f, 0.0f, 0.5f * caseLen + 0.0030f}, roundDiam * 0.96f, roundDiam * 0.68f, 0.0062f,
                       mg4_parts::MG4_BRASS, InstanceKind::WeaponBare);
            b.coneZ(rp + Vec3{0.0f, 0.0f, 0.5f * caseLen + 0.0125f}, roundDiam * 0.68f, 0.0145f, tipCol, false,
                    InstanceKind::WeaponBare);
            // Black M27 disintegrating steel link clip wrapping each brass round
            b.steel(rp + Vec3{-0.0022f, 0.0f, 0.001f}, {0.0075f, roundDiam * 1.06f, 0.0125f}, DARK, Mat4{}, Shape::Box);
        }

        // Seated brass rounds draped horizontally across the open feed tray during top-cover reload!
        if (coverOpen > 0.12f && beltOff < 0.85f) {
            const float seat = 1.0f - std::clamp(beltOff / 0.85f, 0.0f, 1.0f);
            for (int i = 0; i < 3; ++i) {
                const float rx = lerp(-0.030f, -0.014f + 0.012f * static_cast<float>(i), seat);
                const float ry = lerp(0.044f, 0.059f, seat);
                const Vec3 tp{rx, ry, 0.096f};
                b.cylinderZ(tp, roundDiam * 0.95f, caseLen, mg4_parts::MG4_BRASS, InstanceKind::WeaponBare);
                b.coneZ(tp + Vec3{0.0f, 0.0f, 0.5f * caseLen + 0.007f}, roundDiam * 0.65f, 0.014f, tipCol, false,
                        InstanceKind::WeaponBare);
                b.steel(tp + Vec3{0.0f, 0.002f, 0.001f}, {0.0085f, 0.006f, 0.012f}, DARK, Mat4{}, Shape::Box);
            }
        }
    }

    if (t.has(Slot::Ammo)) {
        WeaponBuilder ab{model};
        ab.setBasis(offsetBox(M4_AMMO_TAG, mg4_parts::AMMO_TAG));
        drawAmmoTag(ab, t.colorOf(Slot::Ammo, 0xC8A23C));
    }

    // --- 6. Sculpted Polymer Forend (6 Diagonal Ribs + Thumb Arch) & Perforated Heatshield ---
    // Upper ventilated barrel shroud (z = +0.174 .. +0.402, y = +0.004 .. +0.050)
    const PartBox shroud = b.inFrontOf(receiver, {0.042f, 0.046f, 0.228f}, steelCol, {0.0f, 0.002f, 0.0f});
    // Stepped perforated upper barrel heatshield hood (z = +0.194 .. +0.398, y = +0.042 .. +0.054)
    b.steel({0.0f, 0.048f, 0.296f}, {0.036f, 0.012f, 0.204f}, b.tone(steelCol, 0.88f));
    // 9 signature circular cooling vents along upper heatshield flanks (matching reference photo!)
    for (int i = 0; i < 9; ++i) {
        const float vz = 0.206f + 0.022f * static_cast<float>(i);
        b.cylinderX({0.0f, 0.048f, vz}, 0.0068f, 0.0376f, BLACK, InstanceKind::Normal);
    }

    // Rear vertical handstop / belt guard ahead of belt + semicircular thumb-rest cutout arch
    b.polymer({0.0f, -0.012f, 0.152f}, {0.044f, 0.052f, 0.009f}, forendCol);
    // Upper polymer bridge over the thumb-rest arch (z = +0.154 .. +0.198, y = -0.012 .. +0.030)
    b.polymer({0.0f, 0.009f, 0.176f}, {0.050f, 0.042f, 0.044f}, forendCol);
    // Subtle angled fillets forming the crisp semicircular thumb-rest arch ceiling
    b.polymer({0.0f, -0.014f, 0.160f}, {0.046f, 0.010f, 0.012f}, forendCol, rotationX(-0.75f));
    b.polymer({0.0f, -0.014f, 0.186f}, {0.046f, 0.010f, 0.012f}, forendCol, rotationX(0.75f));

    // Main sculpted flared HK polymer forend belly (z = +0.188 .. +0.304, y = -0.039 .. +0.032)
    b.polymer({0.0f, -0.004f, 0.246f}, {0.054f, 0.070f, 0.116f}, forendCol);
    // Front curved-up nose transition of polymer forend (z = +0.303 .. +0.314)
    b.wedge({0.0f, -0.004f, 0.308f}, {0.051f, 0.064f, 0.012f}, forendCol, rotationX(0.5f * PI),
            InstanceKind::WeaponPolymer);
    // 6 deep diagonal HK grip ribs on BOTH -X and +X flanks (tilted from bottom-back up to top-forward!)
    const unsigned int forendRibCol = b.tone(forendCol, 0.80f);
    const Mat4 diagTilt = rotationX(0.54f);
    for (float sx : {-1.0f, 1.0f}) {
        for (int i = 0; i < 6; ++i) {
            const float rz = 0.208f + 0.0155f * static_cast<float>(i);
            b.polymer({sx * 0.0276f, -0.005f, rz}, {0.0032f, 0.044f, 0.0055f}, forendRibCol, diagTilt, Shape::Box);
            b.part({sx * 0.0274f, -0.005f, rz + 0.0062f}, {0.0014f, 0.042f, 0.0030f}, BLACK, diagTilt,
                   InstanceKind::Normal);
        }
    }
    // Lower polymer Picatinny accessory rail under forend (clean underbarrel dock at y = -0.039)
    b.steel({0.0f, -0.0385f, 0.255f}, {0.022f, 0.006f, 0.094f}, DARK);

    // Forward left & right Picatinny side rails (z = +0.302 .. +0.390, y = +0.022)
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0228f, 0.022f, 0.345f}, {0.0085f, 0.013f, 0.088f}, DARK);
        for (float rz = 0.308f; rz <= 0.382f; rz += 0.014f) {
            b.steel({sx * 0.0272f, 0.022f, rz}, {0.0018f, 0.011f, 0.0055f}, STEEL, Mat4{}, Shape::Box);
        }
    }

    // Lower gas cylinder, gas block & stowed/deployed integral bipod yoke (z = +0.302 .. +0.415)
    b.cylinderZ({0.0f, 0.004f, 0.352f}, 0.017f, 0.104f, STEEL); // under-barrel gas cylinder
    b.steel({0.0f, 0.018f, 0.400f}, {0.032f, 0.052f, 0.034f}, steelCol); // heavy gas block
    b.cylinderZ({0.0f, 0.004f, 0.418f}, 0.014f, 0.010f, PIN, InstanceKind::WeaponBare); // gas regulator plug

    const std::string& ub = t.model(Slot::Underbarrel);
    if (ub == "bipod") {
        // Lower rail bridge extending forward under gas cylinder to dock aftermarket bipod mount at z = +0.335
        b.steel({0.0f, -0.022f, 0.332f}, {0.034f, 0.034f, 0.058f}, DARK);
    } else {
        // Authentic MG4 integral stowed/deployed folding bipod yoke & twin legs under forward shroud
        const float bipodOpen = std::clamp(pose.bipodRatio, 0.0f, 1.0f);
        b.steel({0.0f, -0.014f, 0.390f}, {0.036f, 0.024f, 0.026f}, DARK); // forward bipod saddle/yoke
        b.cylinderX({0.0f, -0.022f, 0.390f}, 0.009f, 0.040f, PIN, InstanceKind::WeaponBare);
        // Hanging front bipod foot tab matching reference silhouette at z = +0.386, y = -0.032
        b.steel({0.0f, -0.026f, 0.388f}, {0.032f, 0.016f, 0.018f}, STEEL);
        for (float side : {-1.0f, 1.0f}) {
            const Mat4 legJoint = translation({side * 0.015f, -0.018f, 0.388f}) *
                                  rotationZ(side * 0.28f * bipodOpen) * rotationX(-1.42f * bipodOpen);
            b.raw(legJoint * translation({0.0f, 0.0f, -0.044f}) * rotationX(0.5f * PI) *
                      scaling({0.011f, 0.088f, 0.011f}),
                  DARK, InstanceKind::WeaponSteel, Shape::Cylinder);
            if (bipodOpen > 0.05f) {
                b.raw(legJoint * translation({0.0f, 0.0f, -0.115f}) * rotationX(0.5f * PI) *
                          scaling({0.0085f, 0.080f, 0.0085f}),
                      PIN, InstanceKind::WeaponBare, Shape::Cylinder);
                b.raw(legJoint * translation({0.0f, 0.0f, -0.156f}) * scaling({0.016f, 0.012f, 0.014f}), RUBBER,
                      InstanceKind::WeaponPolymer, Shape::Bevel);
            }
        }
    }

    // --- 7. 18" Exposed Barrel, Folding HK Front Sight Post & HK Slotted Flash Hider ---
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = ke ? 0.092f : (mg5 ? 0.190f : 0.140f);
    float barrelThick = mg5 ? 0.023f : 0.018f;
    if (barrel == "barrel_short") barrelLen *= 0.65f;
    else if (barrel == "barrel_long") barrelLen *= 1.38f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.08f;
        barrelThick = 0.025f;
    } else if (barrel == "barrel_carbon") {
        barrelThick = 0.021f;
    }
    const float barrelStart = shroud.front() + 0.002f; // ~0.404
    const float barrelEnd = barrelStart + barrelLen;   // ~0.549
    b.cylinderZ({0.0f, mg4_parts::BARREL_Y, barrelStart + 0.5f * barrelLen - 0.008f}, barrelThick, barrelLen + 0.016f,
                barrel == "barrel_carbon" ? 0x22252A : DARK);
    if (barrel == "barrel_heavy" || mg5) {
        // Machined heavy barrel cooling collars
        for (int i = 0; i < 3; ++i) {
            const float cz = barrelStart + 0.032f + 0.028f * static_cast<float>(i);
            if (cz + 0.010f < barrelEnd) {
                b.cylinderZ({0.0f, mg4_parts::BARREL_Y, cz}, barrelThick + 0.006f, 0.008f, STEEL);
            }
        }
    }

    // Tall folding HK front sight tower at z = +0.400 (folds flat backward when optic equipped!)
    if (optic.empty()) {
        const float fZ = 0.400f;
        b.steel({0.0f, 0.056f, fZ}, {0.018f, 0.026f, 0.022f}, DARK); // folding knuckle base
        b.cylinderX({0.0f, 0.052f, fZ - 0.006f}, 0.006f, 0.020f, PIN, InstanceKind::WeaponBare);
        // Slim open-hood HK front sight protective ears (top = +0.104)
        b.steel({-0.0082f, 0.085f, fZ}, {0.0034f, 0.038f, 0.015f}, DARK);
        b.steel({0.0082f, 0.085f, fZ}, {0.0034f, 0.038f, 0.015f}, DARK);
        b.steel({0.0f, 0.1025f, fZ}, {0.018f, 0.0035f, 0.014f}, DARK); // top hood arch
        // Central HK front sight post with luminous white/tritium tip at exact SIGHT_LINE (+0.088)
        b.steel({0.0f, 0.077f, fZ}, {0.0028f, 0.020f, 0.0045f}, DARK, Mat4{}, Shape::Box);
        b.part({0.0f, mg4_parts::SIGHT_LINE, fZ}, {0.0026f, 0.0024f, 0.0042f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
    } else {
        // Folded flat backward on barrel shroud so optic sightline is 100% unobstructed
        b.steel({0.0f, 0.052f, 0.392f}, {0.018f, 0.010f, 0.034f}, DARK);
        b.cylinderX({0.0f, 0.052f, 0.404f}, 0.006f, 0.020f, PIN, InstanceKind::WeaponBare);
    }

    // Muzzle: default HK slotted birdcage flash hider or shared muzzle attachment aligned to BARREL_Y
    const std::string& muzzle = t.model(Slot::Muzzle);
    float muzzleFront = barrelEnd;
    if (muzzle.empty()) {
        muzzleFront = mg4_parts::drawMg4FlashHider(b, barrelEnd);
    } else {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, mg4_parts::BARREL_Y, barrelEnd}, 1.0f));
        muzzleFront = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)}).z;
        b.resetBasis();
    }
    model.muzzle = {0.0f, mg4_parts::BARREL_Y, muzzleFront};

    // --- 8. Underbarrel, Side Rail & Charm ---
    Vec3 leftHand{-0.004f, -0.034f, 0.250f};
    if (!ub.empty()) {
        WeaponBuilder ubBuilder{model};
        ubBuilder.setBasis(offsetBox(M4_UNDERBARREL, mg4_parts::UNDERBARREL));
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, forendCol));
        if (ub == "bipod") leftHand = {-0.004f, -0.034f, 0.250f};
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        WeaponBuilder sb{model};
        sb.setBasis(offsetBox(M4_SIDE, mg4_parts::SIDE));
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, mg4_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 9. Hands & Forearms ---
    if (pose.hands) {
        Vec3 rightHand{0.004f, -0.082f, -0.080f};
        if (pose.handCharging > 0.0f) {
            rightHand = lerp(rightHand, chPos + Vec3{0.016f, -0.010f, -0.010f}, pose.handCharging);
        }
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handAux > 0.0f || pose.handAuxAlt > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.034f, std::max(pouchBottom + 0.042f, -0.165f), 0.103f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 coverTarget = transformPoint(coverMat, {-0.030f, 0.068f, -0.080f});
            const float beltOff = std::clamp(pose.beltFeed, 0.0f, 1.0f);
            const Vec3 beltTarget{-0.034f + 0.018f * (1.0f - beltOff), 0.056f - 0.050f * beltOff, 0.100f};
            hand = blendReloadHand(leftHand, magGrip, hMag, coverTarget, pose.handAux, beltTarget, pose.handAuxAlt);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.14f * drop, -0.14f * drop};
        }
        drawLongGunHands(b, rightHand, hand);
    }
}

Vec3 slotAnchorMg4(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.125f, 0.010f};
    case Slot::Muzzle: return {0.0f, mg4_parts::BARREL_Y, 0.597f};
    case Slot::Barrel: return {0.0f, 0.056f, 0.475f};
    case Slot::Underbarrel: return {0.0f, -0.080f, 0.255f};
    case Slot::Magazine: return {0.0f, -0.125f, 0.103f};
    case Slot::Ammo: return {-0.042f, -0.005f, 0.103f};
    case Slot::Stock: return {0.0f, 0.005f, -0.285f};
    case Slot::Grip: return {0.0f, -0.122f, -0.090f};
    case Slot::SideRail: return {-0.038f, 0.022f, 0.345f};
    case Slot::Trigger: return {0.0f, -0.054f, -0.020f};
    case Slot::ConversionKit: return {0.0f, 0.035f, 0.145f};
    case Slot::Cosmetic: return {0.0f, 0.014f, 0.245f};
    case Slot::Charm: return mg4_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
