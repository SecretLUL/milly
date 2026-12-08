#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 22. FN FAL 50.00 (7.62x51mm NATO Classic Battle Rifle / DMR)
//     Calibrated from true 90-deg right-side reference photo (Step a -> c):
//     Total length 106.0 cm (z = -0.398 .. +0.662 m), height 21.2 cm
//     (y = -0.140 .. +0.072 m), width ~5.4 cm, bore axis BORE_Y = +0.0205 m,
//     iron sight line SIGHT_LINE = +0.058 m.
//     Features: Belgian matte-black synthetic humpback buttstock with ribbed
//     rubber buttpad & rear sling swivel, hinged upper/lower receiver with
//     lightening cuts & break-open hinge pin, smooth arched dust cover (or
//     DSA railed top cover for optics), right-side ejection port & sand-cut
//     bolt carrier, left-side non-reciprocating folding charging handle,
//     folded 4-ribbed polymer carry handle tucked cleanly along +X flank,
//     steeply raked Belgian pistol grip, oval stamped steel trigger guard,
//     20-rd straight 7.62 steel box mag with sloped floorplate & vertical
//     ribs, long tapered bi-pod-cut polymer handguard with 3 oblong front
//     cooling slots, tall open-ear front sight tower & gas regulator block,
//     21" slim barrel, Belgian combo flash hider, rear sliding ramp aperture
//     sight, FAL 50.63 Para Carbine Kit & L1A1 SLR Marksman Kit visuals.
// ---------------------------------------------------------------------------

namespace fal_parts {
constexpr float BORE_Y = 0.0205f;
constexpr float SIGHT_LINE = 0.058f;

// Attachment mount points (in FN FAL local space)
constexpr Vec3 OPTIC{0.0f, 0.051f, -0.015f};
constexpr Vec3 UNDERBARREL{0.0f, -0.001f, 0.255f};
constexpr Vec3 SIDE{-0.042f, 0.024f, 0.295f};
constexpr Vec3 STOCK{0.0f, -0.004f, -0.188f};
constexpr Vec3 GRIP{0.0f, -0.073f, -0.090f};
constexpr Vec3 TRIGGER{0.0f, -0.044f, -0.021f};
constexpr Vec3 MAGAZINE{0.0f, -0.028f, 0.0715f};
constexpr Vec3 AMMO_TAG{-0.0205f, 0.014f, 0.064f};
constexpr Vec3 CHARM{-0.0185f, 0.006f, -0.122f};

// Authentic Belgian FN FAL 50.00 matte-black polymer & parkerized/blued steel palette.
constexpr unsigned int FAL_POLY = 0x22252B;    // matte-black Belgian synthetic furniture (camo light)
constexpr unsigned int FAL_STEEL = 0x2B3037;   // dark parkerized/blued steel receiver & barrel (camo dark)
constexpr unsigned int FAL_MAG = 0x1E2127;     // dark blued steel 20-rd 7.62 magazine
constexpr unsigned int SLR_WALNUT = 0x4A2E1B;  // classic Commonwealth L1A1 SLR dark walnut accent

// Belgian FAL 50.00 fixed synthetic humpback buttstock (or L1A1 SLR walnut-accented buttstock).
void drawFixedButtstock(WeaponBuilder& b, unsigned int stockCol, bool slr, bool camoed) {
    const unsigned int accentCol = slr ? (camoed ? b.tone(stockCol, 0.84f) : SLR_WALNUT) : b.tone(stockCol, 0.86f);
    // Stock-to-receiver steel collar ferrule (z = -0.194 .. -0.184)
    b.steel({0.0f, -0.002f, -0.189f}, {0.0365f, 0.040f, 0.010f}, DARK);
    // Upper comb body with subtle Belgian hump profile:
    // rises smoothly from mid-stock dip (+0.0105) forward to wrist (+0.0185) and rearward to heel hump (+0.0155).
    b.polymer({0.0f, -0.008f, -0.285f}, {0.0355f, 0.0355f, 0.196f}, stockCol);
    // Gentle forward wrist rise into receiver tang
    b.wedge({0.0f, 0.0130f, -0.220f}, {0.0340f, 0.008f, 0.066f}, stockCol, Mat4{}, InstanceKind::WeaponPolymer);
    // Subtle rear Belgian comb swell just ahead of buttpad heel
    b.wedge({0.0f, 0.0125f, -0.354f}, {0.0340f, 0.006f, 0.060f}, stockCol, rotationY(PI), InstanceKind::WeaponPolymer);
    // Rounded upper comb crest for natural 3/4 and top-down contour
    b.cylinderZ({0.0f, 0.003f, -0.286f}, 0.020f, 0.188f, stockCol, InstanceKind::WeaponPolymer);
    // Smooth straight lower belly sloping from wrist (-0.188, -0.022) down to buttpad toe (-0.380, -0.098)
    b.wedge({0.0f, -0.060f, -0.284f}, {0.0346f, 0.076f, 0.194f}, stockCol, rotationX(PI), InstanceKind::WeaponPolymer);
    // Subtle recessed side contour panel / SLR cheek panel (proud 0.6 mm -> zero Z-fight)
    for (float sx : {-1.0f, 1.0f}) {
        b.polymer({sx * 0.0181f, -0.014f, -0.296f}, {0.0012f, 0.016f, 0.118f}, accentCol, Mat4{}, Shape::Box);
    }
    if (slr) {
        // L1A1 SLR raised precision cheek pad + brass buttstock sling plate
        b.polymer({0.0f, 0.019f, -0.295f}, {0.033f, 0.009f, 0.105f}, accentCol);
    }
    // Canted black ribbed rubber buttpad (z = -0.398 .. -0.380, top heel rearward, bottom toe forward)
    const Mat4 padRot = rotationX(-0.16f);
    b.polymer({0.0f, -0.042f, -0.387f}, {0.0375f, 0.115f, 0.017f}, RUBBER, padRot);
    // Buttpad mounting screws & 6 horizontal rubber grip ribs along rear face (proud >= 1 mm)
    for (int i = 0; i < 6; ++i) {
        const float frac = static_cast<float>(i) / 5.0f;
        const float ry = -0.088f + 0.090f * frac;
        const float rz = -0.388f - 0.0145f * frac;
        b.polymer({0.0f, ry, rz}, {0.031f, 0.0042f, 0.0032f}, BLACK, padRot, Shape::Box);
    }
    // Iconic rear bottom sling swivel bracket & open-profile steel loop (z = -0.334, y = -0.090)
    const Mat4 swivRot = rotationX(-0.37f);
    b.steel({0.0f, -0.082f, -0.334f}, {0.016f, 0.007f, 0.026f}, slr ? BRONZE : DARK, swivRot);
    b.steel({0.0f, -0.091f, -0.332f}, {0.013f, 0.010f, 0.019f}, DARK, swivRot);
    b.cylinderX({0.0f, -0.091f, -0.332f}, 0.0055f, 0.0155f, PIN, InstanceKind::WeaponBare);
}

// Authentic Belgian FAL 50.63 Para tubular side-folding alloy skeleton stock.
void drawParaFoldingStock(WeaponBuilder& b, unsigned int stockCol) {
    const unsigned int tubeCol = b.tone(stockCol, 0.88f);
    // Heavy steel folding hinge knuckle block & right-side (+X) vertical pivot pin
    b.steel({0.0f, -0.004f, -0.196f}, {0.038f, 0.044f, 0.018f}, DARK);
    b.steel({0.0205f, -0.004f, -0.197f}, {0.007f, 0.042f, 0.014f}, STEEL);
    b.cylinderY({0.0235f, -0.004f, -0.197f}, 0.0065f, 0.045f, PIN, InstanceKind::WeaponBare);
    // Upper tubular alloy arm (horizontal inline with receiver)
    b.tube({0.0f, 0.008f, -0.200f}, {0.0f, 0.004f, -0.365f}, 0.0145f, tubeCol, InstanceKind::WeaponSteel);
    // Lower angled tubular alloy strut sloping down to buttplate toe
    b.tube({0.0f, -0.018f, -0.200f}, {0.0f, -0.072f, -0.365f}, 0.0130f, tubeCol, InstanceKind::WeaponSteel);
    // Mid reinforcement collar & sling bar
    b.steel({0.0f, -0.032f, -0.354f}, {0.016f, 0.078f, 0.014f}, DARK);
    // Cast alloy Para buttplate + ribbed rubber recoil pad
    b.steel({0.0f, -0.034f, -0.368f}, {0.034f, 0.106f, 0.014f}, stockCol, rotationX(-0.10f));
    b.polymer({0.0f, -0.034f, -0.378f}, {0.0355f, 0.108f, 0.010f}, RUBBER, rotationX(-0.10f));
    for (int i = 0; i < 5; ++i) {
        const float ry = -0.074f + 0.020f * static_cast<float>(i);
        const float rz = -0.3822f + (ry - (-0.034f)) * std::sin(-0.10f);
        b.polymer({0.0f, ry, rz}, {0.028f, 0.0042f, 0.0032f}, BLACK, rotationX(-0.10f), Shape::Box);
    }
}

// Belgian combo 22mm flash hider / grenade launcher (or British L1A1 SLR 5-slot flash eliminator).
float drawFalFlashHider(WeaponBuilder& b, float barrelEnd, bool slr) {
    if (slr) {
        // Classic British L1A1 SLR long 5-slot flash eliminator with bayonet lug underneath
        b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.008f}, 0.0215f, 0.018f, STEEL);
        b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.052f}, 0.0220f, 0.076f, DARK);
        // 5 longitudinal flash slots around front body (cardinal + top, proud 0.5 mm)
        b.part({0.0f, BORE_Y, barrelEnd + 0.062f}, {0.0234f, 0.0046f, 0.040f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, BORE_Y + 0.006f, barrelEnd + 0.062f}, {0.0046f, 0.0115f, 0.040f}, BLACK, Mat4{},
               InstanceKind::Normal);
        // Bottom L1A1 bayonet lug & muzzle bore
        b.steel({0.0f, BORE_Y - 0.013f, barrelEnd + 0.024f}, {0.008f, 0.009f, 0.026f}, DARK);
        b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.0905f}, 0.0115f, 0.003f, BLACK, InstanceKind::Normal);
        return barrelEnd + 0.091f;
    }
    // Authentic Belgian 50.00 Combo Device (22mm grenade-launching stepped flash hider)
    // Rear stepped thread collar & grenade retaining spring ring
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.006f}, 0.0200f, 0.014f, STEEL);
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.046f}, 0.0225f, 0.070f, DARK);
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.024f}, 0.0238f, 0.0045f, PIN, InstanceKind::WeaponBare); // retaining ring
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.036f}, 0.0234f, 0.0035f, STEEL);
    // 2x2 rows of circular/oblong compensator flash ports near muzzle (proud 0.6 mm)
    for (float pz : {barrelEnd + 0.056f, barrelEnd + 0.069f}) {
        b.part({0.0f, BORE_Y + 0.0035f, pz}, {0.0238f, 0.0045f, 0.0075f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, BORE_Y - 0.0035f, pz}, {0.0238f, 0.0045f, 0.0075f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, BORE_Y + 0.0108f, pz}, {0.0055f, 0.0022f, 0.0075f}, BLACK, Mat4{}, InstanceKind::Normal);
    }
    // Recessed dark bore face at front tip
    b.cylinderZ({0.0f, BORE_Y, barrelEnd + 0.0815f}, 0.0115f, 0.003f, BLACK, InstanceKind::Normal);
    return barrelEnd + 0.082f;
}

// Straight metric 7.62x51mm FN FAL steel box magazine variants (with iconic sloped floorplate!).
// Returns bottom Y coordinate of magazine body (for ammo color band & reload hand).
float drawFalMagazine(WeaponBuilder& b, const std::string& mag, unsigned int magCol) {
    const unsigned int ribCol = b.tone(magCol, 0.84f);
    const float magZ = MAGAZINE.z;
    const float magTop = -0.022f;

    if (mag == "drum") {
        // Heavy 7.62 steel feed tower docked solidly into FAL magwell + 50-rd drum housing
        b.steel({0.0f, -0.052f, magZ}, {0.029f, 0.064f, 0.076f}, DARK);
        const Vec3 drumC{0.0f, -0.128f, magZ + 0.002f};
        b.cylinderZ(drumC, 0.116f, 0.064f, DARK);
        b.cylinderZ(drumC, 0.119f, 0.010f, STEEL);                                              // center band
        b.cylinderZ(drumC + Vec3{0.0f, 0.0f, 0.033f}, 0.072f, 0.006f, magCol);                  // front plate
        b.cylinderZ(drumC + Vec3{0.0f, 0.0f, 0.0365f}, 0.028f, 0.004f, DARK);                   // front hub
        b.cylinderZ(drumC + Vec3{0.0f, 0.0f, -0.033f}, 0.072f, 0.006f, STEEL);                  // rear plate
        b.cylinderZ(drumC + Vec3{0.0f, 0.0f, -0.037f}, 0.036f, 0.006f, DARK);                   // winder boss
        b.cylinderZ(drumC + Vec3{0.0f, 0.0f, -0.0405f}, 0.016f, 0.004f, PIN, InstanceKind::WeaponBare);
        return -0.186f;
    }

    auto drawBoxBody = [&](float x, float topY, float bodyH, float width, unsigned int col, bool floorplate) {
        const float boxBot = topY - bodyH;
        const float slopeH = 0.0135f;
        const float slopeAngle = -0.172f;
        // Main straight vertical steel 7.62 box
        b.steel({x, topY - 0.5f * bodyH, magZ}, {width, bodyH, 0.0775f}, col);
        // Iconic FAL angled lower floorplate wedge (rear deeper by 13.5 mm than front!)
        b.wedge({x, boxBot - 0.5f * slopeH + 0.001f, magZ}, {width - 0.0004f, slopeH, 0.0772f}, col, rotationX(PI),
                InstanceKind::WeaponSteel);
        // Twin vertical stamped stiffening flutes on both flanks (proud 0.8 mm -> zero Z-fight)
        const unsigned int rCol = (col == magCol) ? ribCol : b.tone(col, 0.84f);
        for (float sx : {-1.0f, 1.0f}) {
            const float rx = x + sx * (0.5f * width + 0.0008f);
            b.steel({rx, topY - 0.50f * bodyH, magZ - 0.016f}, {0.0018f, bodyH - 0.018f, 0.009f}, rCol, Mat4{},
                    Shape::Box);
            b.steel({rx, topY - 0.48f * bodyH, magZ + 0.015f}, {0.0018f, bodyH - 0.020f, 0.009f}, rCol, Mat4{},
                    Shape::Box);
        }
        const float rearBot = boxBot - slopeH;
        if (floorplate) {
            b.steel({x, boxBot - 0.5f * slopeH - 0.0015f, magZ}, {width + 0.0028f, 0.0055f, 0.0805f}, DARK,
                    rotationX(slopeAngle));
        }
        return rearBot;
    };

    if (mag == "dual_mag") {
        const float bot1 = drawBoxBody(0.0f, magTop, 0.100f, 0.027f, magCol, true);
        drawBoxBody(0.036f, magTop - 0.012f, 0.100f, 0.026f, STEEL, true);
        // Twin steel clamp bands tying the two 7.62 magazines together (clear of rib bottom edges)
        b.steel({0.018f, -0.066f, magZ}, {0.066f, 0.012f, 0.082f}, DARK);
        b.steel({0.018f, -0.098f, magZ}, {0.066f, 0.012f, 0.082f}, DARK);
        b.cylinderX({-0.016f, -0.082f, magZ}, 0.007f, 0.004f, PIN, InstanceKind::WeaponBare);
        return bot1;
    }

    if (mag == "mag_fast") {
        const float rearBot = drawBoxBody(0.0f, magTop, 0.100f, 0.027f, magCol, false);
        constexpr unsigned int LOOP_ACCENT = 0xD4682A;
        const float a = -0.172f;
        const Mat4 bpRot = rotationX(a);
        const Vec3 down{0.0f, -std::cos(a), -std::sin(a)};
        const Vec3 fwd{0.0f, -std::sin(a), std::cos(a)};
        const Vec3 bp{0.0f, rearBot + 0.004f, magZ};
        b.polymer(bp, {0.036f, 0.014f, 0.088f}, RUBBER, bpRot);
        b.polymer(bp + down * 0.013f + fwd * 0.019f, {0.020f, 0.017f, 0.0065f}, LOOP_ACCENT, bpRot);
        b.polymer(bp + down * 0.013f - fwd * 0.019f, {0.020f, 0.017f, 0.0065f}, LOOP_ACCENT, bpRot);
        b.polymer(bp + down * 0.021f, {0.022f, 0.0065f, 0.045f}, LOOP_ACCENT, bpRot);
        return rearBot - 0.006f;
    }

    float bodyH = 0.098f; // default 20-rd straight 7.62 box (bottom rear -0.1335, front -0.120)
    if (mag == "mag_compact") bodyH = 0.056f;
    else if (mag == "mag_extended") bodyH = 0.152f; // iconic 30-rd FAL L4A1 extended box
    return drawBoxBody(0.0f, magTop, bodyH, 0.027f, magCol, true);
}

} // namespace fal_parts

void buildFnFal(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    unsigned int polyCol = fal_parts::FAL_POLY;
    unsigned int steelCol = fal_parts::FAL_STEEL;
    unsigned int stockCol = fal_parts::FAL_POLY;
    unsigned int gripCol = fal_parts::FAL_POLY;
    unsigned int magCol = fal_parts::FAL_MAG;

    const bool camoed = t.model(Slot::Cosmetic) == "camo";
    if (camoed) {
        const unsigned int light = t.colorOf(Slot::Cosmetic, fal_parts::FAL_POLY);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        polyCol = light;
        steelCol = dark;
        stockCol = b.tone(light, 0.90f);
        gripCol = b.tone(dark, 0.92f);
        magCol = b.tone(dark, 0.86f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool para = conv == "fal_para";
    const bool slr = conv == "fal_slr";
    const std::string& optic = t.model(Slot::Optic);

    // --- 1. Hinged Upper & Lower Receiver, Lightening Cuts & Dust Cover -----
    // Main machined upper receiver body (z = -0.114 .. +0.130, y = +0.002 .. +0.036)
    const PartBox upper = b.steel({0.0f, 0.019f, 0.008f}, {0.038f, 0.034f, 0.244f}, steelCol);
    // Machined Type-2 Belgian upper receiver side lightening panels (0.7 mm proud border ribs)
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0196f, 0.027f, -0.054f}, {0.0014f, 0.013f, 0.098f}, b.tone(steelCol, 0.86f), Mat4{},
                Shape::Box);
        b.steel({sx * 0.0196f, 0.012f, -0.025f}, {0.0014f, 0.008f, 0.140f}, b.tone(steelCol, 0.88f), Mat4{},
                Shape::Box);
    }

    // Sheet-steel rounded top dust cover (or heavy DSA railed top cover when an optic is equipped!)
    if (optic.empty()) {
        const PartBox dustCover =
            b.above(upper, {0.0345f, 0.0080f, 0.232f}, b.tone(steelCol, 0.92f), {0.0f, 0.0f, -0.006f});
        b.above(dustCover, {0.024f, 0.0028f, 0.228f}, b.tone(steelCol, 0.88f), {0.0f, 0.0f, 0.0f},
                InstanceKind::WeaponSteel, Shape::Bevel, 0.0012f);
    } else {
        // Heavy machined DSA Extreme Duty railed dust cover + side clamping plates with Torx screws
        const PartBox dsaCover = b.above(upper, {0.036f, 0.0095f, 0.236f}, DARK, {0.0f, 0.0f, -0.004f});
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0188f, 0.039f, 0.004f}, {0.0024f, 0.007f, 0.210f}, STEEL, Mat4{}, Shape::Box);
            for (int i = 0; i < 4; ++i) {
                b.cylinderX({sx * 0.0204f, 0.039f, -0.075f + 0.052f * static_cast<float>(i)}, 0.0042f, 0.0018f, PIN,
                            InstanceKind::WeaponBare);
            }
        }
        const PartBox topRail = b.above(dsaCover, {0.022f, 0.0065f, 0.232f}, DARK, {0.0f, 0.0f, 0.0f});
        drawRailNotches(b, topRail.top() + 0.0010f, -0.104f, 0.112f, 0.019f);
    }

    // Crisp horizontal upper/lower receiver parting seam
    b.part({0.0f, 0.0025f, -0.045f}, {0.0392f, 0.0022f, 0.136f}, BLACK, Mat4{}, InstanceKind::Normal);

    // Lower trigger housing & rear recoil block (z = -0.190 .. +0.024)
    // Stepped higher behind pistol grip (y_bot = -0.021) and deeper over trigger/mag-catch (y_bot = -0.027)
    b.steel({0.0f, -0.0085f, -0.146f}, {0.036f, 0.026f, 0.088f}, steelCol);
    b.steel({0.0f, -0.0115f, -0.040f}, {0.036f, 0.031f, 0.128f}, steelCol);
    // Rear recoil plate rising behind dust cover up to rear sight base (z = -0.156 .. -0.112)
    b.steel({0.0f, 0.022f, -0.136f}, {0.036f, 0.042f, 0.046f}, steelCol);
    // Sloped rear tang rising from stock wrist (-0.196, +0.018) to rear sight ramp (-0.154, +0.043)
    b.wedge({0.0f, 0.0245f, -0.175f}, {0.0355f, 0.037f, 0.042f}, steelCol, Mat4{}, InstanceKind::WeaponSteel);

    // Break-open hinge pin, hammer/trigger axis pins, left takedown lever & FAL thumb safety
    b.cylinderX({0.0f, -0.005f, 0.020f}, 0.0095f, 0.041f, PIN, InstanceKind::WeaponBare);   // hinge pivot pin
    b.cylinderX({0.0f, -0.014f, -0.056f}, 0.0052f, 0.0385f, PIN, InstanceKind::WeaponBare); // hammer axis pin
    b.cylinderX({0.0f, -0.015f, -0.026f}, 0.0052f, 0.0385f, PIN, InstanceKind::WeaponBare); // trigger axis pin
    // Iconic left-side (-X) FAL vertical frame-lock takedown lever (z = -0.146)
    b.cylinderX({-0.0192f, 0.002f, -0.146f}, 0.010f, 0.004f, DARK);
    b.steel({-0.0204f, 0.012f, -0.150f}, {0.0042f, 0.022f, 0.0075f}, DARK, rotationX(-0.22f));
    // Left-side (-X) FAL rotary thumb safety selector (above grip, z = -0.088)
    b.cylinderX({-0.0195f, -0.007f, -0.088f}, 0.0105f, 0.0045f, DARK);
    b.steel({-0.0212f, -0.005f, -0.079f}, {0.0042f, 0.0062f, 0.018f}, DARK, rotationX(0.18f));
    if (para) {
        // Para alloy lower lightening chamfer trim
        b.steel({0.0f, -0.008f, -0.075f}, {0.0372f, 0.006f, 0.092f}, b.tone(steelCol, 0.80f), Mat4{}, Shape::Box);
    }

    // Integral magwell housing, clean front bevel & rear paddle mag-release + bolt-hold-open lug
    b.steel({0.0f, -0.013f, 0.070f}, {0.037f, 0.041f, 0.090f}, steelCol);
    b.wedge({0.0f, -0.008f, 0.120f}, {0.036f, 0.030f, 0.014f}, steelCol, rotationX(PI), InstanceKind::WeaponSteel);
    // Magwell beveled lip collar + paddle mag release behind magazine (z = +0.020, y = -0.036)
    b.steel({0.0f, -0.032f, 0.071f}, {0.0385f, 0.005f, 0.086f}, b.tone(steelCol, 0.86f));
    b.steel({0.0f, -0.031f, 0.024f}, {0.020f, 0.018f, 0.016f}, DARK);
    b.steel({0.0f, -0.041f, 0.021f}, {0.012f, 0.012f, 0.008f}, STEEL, rotationX(-0.26f)); // mag release paddle

    // Handguard retaining ring & barrel nut collar (z = +0.126 .. +0.146)
    const PartBox hgRing = b.inFrontOf(upper, {0.039f, 0.039f, 0.018f}, DARK, {0.0f, 0.005f, 0.0f});
    b.cylinderZ({0.0f, fal_parts::BORE_Y + 0.005f, hgRing.center().z}, 0.036f, 0.020f, STEEL);

    // Classic folded right-side (+X) 4-ribbed FAL polymer carry handle (faithful to reference photo!)
    // Steel wire bail hinged around barrel-nut ring at z = +0.126, curving down to +X lower flank
    b.steel({0.0195f, 0.014f, 0.126f}, {0.007f, 0.022f, 0.010f}, DARK);
    b.cylinderZ({0.0228f, 0.0055f, 0.074f}, 0.0115f, 0.092f, DARK); // inner steel wire stem
    b.cylinderZ({0.0228f, 0.0055f, 0.072f}, 0.0142f, 0.078f, polyCol, InstanceKind::WeaponPolymer);
    // 4 signature molded finger-swell ribs along the polymer carry handle sleeve
    for (int i = 0; i < 4; ++i) {
        const float rz = 0.042f + 0.020f * static_cast<float>(i);
        b.cylinderZ({0.0228f, 0.0055f, rz}, 0.0162f, 0.0115f, b.tone(polyCol, 0.84f), InstanceKind::WeaponPolymer);
    }
    b.cylinderZ({0.0228f, 0.0055f, 0.031f}, 0.0135f, 0.0045f, STEEL); // rear washer cap

    // Right-side (+X) ejection port & reciprocating sand-cut bolt carrier
    const float boltStroke = 0.058f * std::max(pose.bolt, pose.chargingHandle);
    const float chStroke = 0.058f * pose.chargingHandle;
    model.ejectionPort = {0.021f, 0.025f, 0.082f};
    b.part({0.0195f, 0.025f, 0.082f}, {0.0018f, 0.016f, 0.068f}, BLACK, Mat4{}, InstanceKind::Normal);
    // Bare steel bolt carrier + sand-cut debris grooves & thumb notch
    const float boltZ = 0.085f - boltStroke;
    b.bare({0.0199f, 0.025f, boltZ}, {0.0024f, 0.013f, 0.046f}, BOLT_METAL, Mat4{}, Shape::Box);
    for (int i = 0; i < 3; ++i) {
        b.steel({0.0213f, 0.025f, boltZ - 0.012f + 0.012f * static_cast<float>(i)}, {0.0008f, 0.010f, 0.0028f}, DARK,
                rotationX(0.55f), Shape::Box);
    }

    // Left-side (-X) non-reciprocating folding charging handle track & slim folded knob
    b.part({-0.0195f, 0.023f, 0.052f}, {0.0016f, 0.0068f, 0.114f}, BLACK, Mat4{}, InstanceKind::Normal);
    const float chZ = 0.104f - chStroke;
    // Slide lug anchored solidly inside upper receiver (never floats at any stroke!)
    b.steel({-0.0185f, 0.023f, chZ}, {0.010f, 0.0095f, 0.018f}, DARK);
    // Slim folded-forward FAL charging paddle & knurled polymer knob hugging -X flank
    b.steel({-0.0238f, 0.023f, chZ + 0.008f}, {0.0055f, 0.0090f, 0.022f}, STEEL);
    b.cylinderZ({-0.0250f, 0.023f, chZ + 0.016f}, 0.0090f, 0.013f, RUBBER, InstanceKind::WeaponPolymer);
    const Vec3 chPos{-0.0250f, 0.023f, chZ + 0.012f};

    // --- 2. Steeply Raked Belgian Pistol Grip (All 4 Variants) & Trigger ----
    {
        const std::string& grip = t.model(Slot::Grip);
        const Mat4 gripRot = rotationX(0.61f);
        // Upper grip tang cleanly docked into lower receiver (zero gap!)
        b.polymer({0.0f, -0.029f, -0.072f}, {0.030f, 0.024f, 0.054f}, gripCol);
        if (grip == "grip_ergonomic") {
            b.polymer({0.0f, -0.069f, -0.093f}, {0.035f, 0.094f, 0.047f}, gripCol, gripRot);
            b.polymer({0.0f, -0.069f, -0.093f}, {0.0378f, 0.064f, 0.032f}, b.tone(gripCol, 0.82f), gripRot);
            b.polymer({0.0f, -0.030f, -0.106f}, {0.034f, 0.014f, 0.028f}, gripCol); // beavertail lip
            b.polymer({0.0f, -0.108f, -0.120f}, {0.038f, 0.010f, 0.050f}, RUBBER, gripRot);
        } else if (grip == "grip_control") {
            // Full-coverage dark rubberized grip + 3 front finger ridges + 1st-person thumb pad
            b.polymer({0.0f, -0.069f, -0.093f}, {0.0365f, 0.094f, 0.048f}, RUBBER, gripRot);
            b.polymer({0.0f, -0.069f, -0.094f}, {0.0392f, 0.066f, 0.032f}, 0x282C33, gripRot);
            b.polymer({0.0f, -0.030f, -0.106f}, {0.036f, 0.014f, 0.028f}, RUBBER);
            for (int i = 0; i < 3; ++i) {
                const float f = static_cast<float>(i);
                b.polymer({0.0f, -0.050f - 0.019f * f, -0.062f - 0.013f * f}, {0.031f, 0.008f, 0.009f}, DARK, gripRot);
            }
            b.polymer({0.0f, -0.109f, -0.120f}, {0.039f, 0.011f, 0.051f}, DARK, gripRot);
            // Textured dark rubber thumb pad on left lower receiver above grip (visible in 1st-person)
            b.polymer({-0.0190f, -0.012f, -0.088f}, {0.0046f, 0.016f, 0.038f}, RUBBER);
            for (int i = 0; i < 3; ++i) {
                b.polymer({-0.0216f, -0.012f, -0.098f + 0.010f * static_cast<float>(i)}, {0.0014f, 0.011f, 0.0036f},
                          0x323740, Mat4{}, Shape::Box);
            }
        } else {
            // Authentic Belgian FAL smooth tapered polymer grip (exact silhouette match!)
            b.polymer({0.0f, -0.069f, -0.093f}, {0.031f, 0.092f, 0.043f}, gripCol, gripRot);
            b.polymer({0.0f, -0.070f, -0.093f}, {0.0332f, 0.064f, 0.028f}, b.tone(gripCol, 0.88f), gripRot);
            b.polymer({0.0f, -0.107f, -0.120f}, {0.0325f, 0.008f, 0.045f}, DARK, gripRot); // angled floor cap
            if (grip == "grip_tape") {
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    b.polymer({0.0f, -0.050f - 0.019f * f, -0.079f - 0.013f * f}, {0.0365f, 0.012f, 0.047f}, 0x8F7F5E,
                              gripRot);
                }
                b.polymer({-0.0190f, -0.012f, -0.088f}, {0.0042f, 0.015f, 0.034f}, 0x8F7F5E);
            } else if (grip == "grip_quick_ads") {
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    b.polymer({0.0f, -0.050f - 0.019f * f, -0.079f - 0.013f * f}, {0.0365f, 0.009f, 0.047f}, 0xC83A28,
                              gripRot);
                }
                b.polymer({-0.0190f, -0.012f, -0.088f}, {0.0042f, 0.015f, 0.034f}, 0xC83A28);
            }
        }
    }

    // Smooth oval stamped steel trigger guard (`arc()`) + curved trigger + 1st-person trigger pin accent
    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.arc({0.0f, -0.025f, -0.048f}, {0.0f, -0.097f, -0.022f}, {0.0f, -0.025f, 0.005f}, 0.013f, 0.0042f, 12, DARK);
    b.steel({0.0f, -0.041f, -0.021f}, {0.0050f, 0.026f, 0.0060f}, trigCol ? trigCol : DARK, rotationX(-0.24f));
    if (trigCol) {
        b.cylinderX({-0.0192f, -0.015f, -0.026f}, 0.0095f, 0.0045f, trigCol);
        b.steel({-0.0198f, -0.015f, -0.012f}, {0.0038f, 0.005f, 0.016f}, trigCol, Mat4{}, Shape::Box);
    }

    // --- 3. 20-rd Straight 7.62x51mm Steel Magazine (All Variants) & Ammo ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.028f, 0.108f};
    const Vec3 magOffset{0.0f, -0.22f * drop, 0.024f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    const std::size_t beforeMag = model.parts.size();
    if (magMoving) b.setBasis(magMat);
    const std::string& mag = t.model(Slot::Magazine);
    const float magBottom = fal_parts::drawFalMagazine(b, mag, magCol);
    if (pose.magRemoved) model.parts.resize(beforeMag);
    if (t.has(Slot::Ammo)) {
        const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
        if (!pose.magRemoved && mag != "drum") {
            b.polymer({0.0f, magBottom + 0.026f, fal_parts::MAGAZINE.z}, {0.0315f, 0.011f, 0.080f}, ammoCol,
                      rotationX(-0.172f));
        }
        if (magMoving) b.resetBasis();
        WeaponBuilder ab{model};
        ab.base = offsetBox(M4_AMMO_TAG, fal_parts::AMMO_TAG);
        ab.identity = false;
        drawAmmoTag(ab, ammoCol);
    } else if (magMoving) {
        b.resetBasis();
    }

    // --- 4. Buttstock (Belgian Humpback / FAL Para Folding / L1A1 SLR / Shared) -
    if (pose.stockVisible) {
        const std::string& stock = t.model(Slot::Stock);
        if (stock.empty()) {
            if (para) fal_parts::drawParaFoldingStock(b, stockCol);
            else fal_parts::drawFixedButtstock(b, stockCol, slr, camoed);
        } else if (stock == "no_stock") {
            // Authentic FAL Para alloy rear endcap + vertical folding hinge pin + QD sling ring
            b.steel({0.0f, -0.004f, -0.196f}, {0.038f, 0.044f, 0.016f}, DARK);
            b.cylinderY({0.0205f, -0.004f, -0.197f}, 0.007f, 0.044f, PIN, InstanceKind::WeaponBare);
            b.cylinderZ({0.0f, -0.004f, -0.207f}, 0.018f, 0.008f, STEEL);
            b.cylinderZ({0.0f, -0.004f, -0.212f}, 0.010f, 0.0045f, PIN, InstanceKind::WeaponBare);
        } else {
            // FAL-to-AR buffer adapter collar + shared tactical stock docked solidly
            b.steel({0.0f, -0.002f, -0.189f}, {0.038f, 0.044f, 0.016f}, DARK);
            WeaponBuilder sb{model};
            sb.base = offsetBox(M4_STOCK, fal_parts::STOCK);
            sb.identity = false;
            sb.camoKind = b.camoKind;
            sb.camoColorCount = b.camoColorCount;
            for (int i = 0; i < b.camoColorCount; ++i) sb.camoColor[i] = b.camoColor[i];
            drawStock(sb, stock, stockCol);
        }
    }

    // --- 5. Long Tapered Belgian Synthetic Bi-Pod-Cut Handguard -------------
    const float hgLen = para ? 0.198f : 0.244f;
    const float hgStart = hgRing.front() - 0.002f;
    const float hgEnd = hgStart + hgLen;
    const float hgMid = 0.5f * (hgStart + hgEnd);
    const unsigned int hgTrimCol = slr ? (camoed ? b.tone(polyCol, 0.84f) : fal_parts::SLR_WALNUT)
                                       : b.tone(polyCol, 0.84f);

    // Upper handguard shell (top y = +0.050, slim rounded Belgian synthetic profile)
    b.polymer({0.0f, 0.033f, hgMid}, {0.043f, 0.034f, hgLen}, polyCol);
    // Rounded upper gas-tube crown ridge along top centerline
    b.cylinderZ({0.0f, 0.041f, hgMid}, 0.022f, hgLen - 0.004f, polyCol, InstanceKind::WeaponPolymer);
    // Lower tapered belly (rear bottom y = -0.002 -> front bottom y = +0.005)
    b.polymer({0.0f, 0.0115f, hgMid}, {0.039f, 0.013f, hgLen}, polyCol);
    b.wedge({0.0f, 0.0018f, hgMid}, {0.0382f, 0.0075f, hgLen}, polyCol, rotationX(PI), InstanceKind::WeaponPolymer);
    // Characteristic horizontal bipod-cut molding rib along both lower flanks (proud 0.8 mm)
    for (float sx : {-1.0f, 1.0f}) {
        b.polymer({sx * 0.0218f, 0.0195f, hgMid - 0.002f}, {0.0018f, 0.0060f, hgLen - 0.024f}, hgTrimCol, Mat4{},
                  Shape::Box);
        // Subtle lower bipod-channel groove just below the mid ridge
        b.part({sx * 0.0205f, 0.0110f, hgMid + 0.008f}, {0.0014f, 0.0036f, hgLen - 0.044f}, BLACK, Mat4{},
               InstanceKind::Normal);
    }
    // Signature 3 oblong front cooling slots per side (2 on shortened Para handguard)
    const int ventCount = para ? 2 : 3;
    for (float sx : {-1.0f, 1.0f}) {
        for (int i = 0; i < ventCount; ++i) {
            const float vz = hgEnd - 0.036f - 0.043f * static_cast<float>(i);
            b.part({sx * 0.0220f, 0.0355f, vz}, {0.0016f, 0.0072f, 0.026f}, BLACK, Mat4{}, InstanceKind::Normal);
            // Crisp slim bevel border below each cooling slot
            b.steel({sx * 0.0218f, 0.0305f, vz}, {0.0012f, 0.0020f, 0.027f}, DARK, Mat4{}, Shape::Box);
        }
    }
    // Front steel handguard nose ferrule & cross-screw clamping onto gas block
    b.steel({0.0f, 0.027f, hgEnd - 0.004f}, {0.0438f, 0.041f, 0.010f}, DARK);
    b.cylinderX({0.0f, 0.026f, hgEnd - 0.004f}, 0.0055f, 0.0455f, PIN, InstanceKind::WeaponBare);

    // --- 6. Gas Regulator, Gas Block, Front Sight Ears, 21" Barrel & Muzzle -
    const float gbStart = hgEnd - 0.002f;
    // Ribbed adjustable FAL gas regulator sleeve (just behind front sight tower)
    b.cylinderZ({0.0f, 0.0375f, gbStart + 0.008f}, 0.0195f, 0.020f, DARK);
    b.cylinderZ({0.0f, 0.0375f, gbStart + 0.006f}, 0.0210f, 0.0045f, STEEL); // numbered adjuster ring
    b.cylinderZ({0.0f, 0.0375f, gbStart + 0.013f}, 0.0210f, 0.0040f, STEEL);
    // Main FAL gas block body clamping barrel & gas cylinder
    const PartBox gasBlock = b.steel({0.0f, 0.0285f, gbStart + 0.024f}, {0.025f, 0.042f, 0.024f}, DARK);
    b.cylinderZ({0.0f, fal_parts::BORE_Y, gasBlock.center().z}, 0.0235f, 0.028f, DARK);
    // Forward removable gas plug + detent pin above barrel
    b.cylinderZ({0.0f, 0.0390f, gasBlock.front() + 0.005f}, 0.0118f, 0.014f, STEEL);
    b.steel({0.0f, 0.0415f, gasBlock.front() + 0.009f}, {0.004f, 0.007f, 0.005f}, PIN, Mat4{}, Shape::Box);
    // Classic front steel sling swivel hanging under gas block
    b.steel({0.0f, 0.0055f, gasBlock.center().z}, {0.014f, 0.010f, 0.014f}, DARK);
    b.cylinderX({0.0f, 0.0035f, gasBlock.center().z}, 0.0060f, 0.0165f, PIN, InstanceKind::WeaponBare);

    // 21" slim exposed barrel (with Para / SLR / Short / Long / Heavy / Carbon variants)
    const std::string& barrel = t.model(Slot::Barrel);
    float barrelLen = para ? 0.108f : (slr ? 0.178f : 0.155f);
    float barrelThick = slr ? 0.0195f : 0.0165f;
    if (barrel == "barrel_short") barrelLen *= 0.65f;
    else if (barrel == "barrel_long") barrelLen *= 1.32f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.10f;
        barrelThick = 0.0245f;
    } else if (barrel == "barrel_carbon") {
        barrelThick = 0.0195f;
    }
    const float barrelStart = gasBlock.front() - 0.006f;
    const float barrelEnd = barrelStart + barrelLen;
    b.cylinderZ({0.0f, fal_parts::BORE_Y, barrelStart + 0.5f * barrelLen}, barrelThick, barrelLen,
                barrel == "barrel_carbon" ? 0x22252A : steelCol);
    if (barrel == "barrel_heavy") {
        for (int i = 0; i < 3; ++i) {
            const float rz = barrelStart + (0.24f + 0.25f * static_cast<float>(i)) * barrelLen;
            b.cylinderZ({0.0f, fal_parts::BORE_Y, rz}, barrelThick + 0.0045f, 0.007f, STEEL);
        }
    } else if (barrel == "barrel_carbon") {
        for (int i = 0; i < 3; ++i) {
            const float rz = barrelStart + (0.24f + 0.25f * static_cast<float>(i)) * barrelLen;
            b.cylinderZ({0.0f, fal_parts::BORE_Y, rz}, barrelThick + 0.0024f, 0.004f, BOLT_METAL,
                        InstanceKind::WeaponBare);
        }
    }

    // Belgian combo flash hider (or L1A1 SLR 5-slot flash eliminator, or equipped muzzle attachment)
    const std::string& muzzle = t.model(Slot::Muzzle);
    if (muzzle.empty()) {
        const float muzzleFront = fal_parts::drawFalFlashHider(b, barrelEnd, slr);
        model.muzzle = {0.0f, fal_parts::BORE_Y, muzzleFront};
    } else {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, fal_parts::BORE_Y, barrelEnd}));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    }

    // --- 7. Tall Open-Ear Front Sight, Sliding Ramp Rear Sight / Optics -----
    const float frontSightZ = gasBlock.center().z;
    // Tall iconic Belgian open-ear front sight tower on gas block (rounded ear tops + central sight post)
    b.steel({0.0f, gasBlock.top() + 0.003f, frontSightZ}, {0.021f, 0.007f, 0.018f}, DARK); // sight platform
    for (float sx : {-1.0f, 1.0f}) {
        // Upright protective sight ear with rounded arched top tip (matching reference photo!)
        b.steel({sx * 0.0088f, 0.0585f, frontSightZ}, {0.0036f, 0.019f, 0.0155f}, DARK, Mat4{}, Shape::Box);
        b.cylinderX({sx * 0.0088f, 0.0675f, frontSightZ}, 0.0110f, 0.0034f, DARK);
        // Subtle lightening dimple on each outer ear face (0.5 mm proud)
        b.cylinderX({sx * 0.0109f, 0.0635f, frontSightZ}, 0.0046f, 0.0012f, BLACK, InstanceKind::Normal);
    }
    // Crisp central front sight post (tip at exact SIGHT_LINE = +0.058 m)
    b.steel({0.0f, 0.0535f, frontSightZ}, {0.0024f, 0.0095f, 0.0036f}, DARK, Mat4{}, Shape::Box);

    model.sightHeight = fal_parts::SIGHT_LINE;
    if (optic.empty()) {
        // Glowing white/tritium aim dot 0.6 mm toward eye (clear of post face -> zero Z-fight)
        b.part({0.0f, fal_parts::SIGHT_LINE, frontSightZ - 0.0024f}, {0.0022f, 0.0022f, 0.0016f}, 0xE8ECEF, Mat4{},
               InstanceKind::Emissive);
        // Classic FAL sliding ramp rear aperture sight (z = -0.158 .. -0.120)
        b.steel({0.0f, 0.0465f, -0.139f}, {0.022f, 0.0085f, 0.038f}, DARK);
        b.cylinderX({0.0f, 0.0465f, -0.124f}, 0.0055f, 0.0245f, PIN, InstanceKind::WeaponBare); // windage screw
        b.cylinderX({0.0f, 0.0465f, -0.152f}, 0.0055f, 0.0245f, PIN, InstanceKind::WeaponBare);
        // Low rear aperture sill + split protective peep cheeks (open corridor along x=0, y=+0.058!)
        b.steel({0.0f, 0.0525f, -0.137f}, {0.017f, 0.0045f, 0.010f}, DARK, Mat4{}, Shape::Box);
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0068f, 0.0610f, -0.137f}, {0.0038f, 0.017f, 0.0085f}, DARK, Mat4{}, Shape::Box);
        }
        // Rear elevation release button on left flank
        b.cylinderX({-0.0115f, 0.053f, -0.137f}, 0.0060f, 0.0035f, STEEL);
    } else {
        // Low-profile folded Para backup rear sight (clears even long 8x scopes with 0 clipping!)
        b.steel({0.0f, 0.0460f, -0.139f}, {0.021f, 0.0075f, 0.034f}, DARK);
        b.cylinderX({0.0f, 0.0460f, -0.139f}, 0.0050f, 0.0235f, PIN, InstanceKind::WeaponBare);

        WeaponBuilder ob{model};
        ob.base = offsetBox(M4_OPTIC, fal_parts::OPTIC);
        ob.identity = false;
        const float opticY = drawOptic(ob, optic);
        model.sightHeight = opticY + (fal_parts::OPTIC.y - M4_OPTIC.y);
    }

    // --- 8. Underbarrel, Side Rail & Charm ----------------------------------
    const Vec3 ubAnchor = para ? (fal_parts::UNDERBARREL + Vec3{0.0f, 0.0f, -0.025f}) : fal_parts::UNDERBARREL;
    Vec3 leftHand = ubAnchor + Vec3{-0.004f, -0.002f, 0.0f};
    const std::string& ub = t.model(Slot::Underbarrel);
    if (!ub.empty()) {
        // Low-profile steel Picatinny rail docked firmly into handguard underside (extended for bipod!)
        const bool isBipod = ub == "bipod";
        const float railBack = hgStart + 0.025f;
        const float railFront = isBipod ? (hgEnd - 0.012f) : std::min(ubAnchor.z + 0.060f, hgEnd - 0.015f);
        b.steel({0.0f, 0.0040f, 0.5f * (railBack + railFront)}, {0.022f, 0.012f, railFront - railBack}, DARK);
        WeaponBuilder ubBuilder{model};
        ubBuilder.base = offsetBox(M4_UNDERBARREL, ubAnchor);
        ubBuilder.identity = false;
        ubBuilder.camoKind = b.camoKind;
        ubBuilder.camoColorCount = b.camoColorCount;
        for (int i = 0; i < b.camoColorCount; ++i) ubBuilder.camoColor[i] = b.camoColor[i];
        leftHand = transformPoint(ubBuilder.base, drawUnderbarrel(ubBuilder, model, ub, pose.bipodRatio, polyCol));
    }

    const std::string& side = t.model(Slot::SideRail);
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        const Vec3 sideAnchor = para ? (fal_parts::SIDE + Vec3{0.0f, 0.0f, -0.045f}) : fal_parts::SIDE;
        // Compact left-side Picatinny mount docked solidly into handguard wall (zero gap for all 4 side attachments!)
        b.steel({-0.0235f, sideAnchor.y, sideAnchor.z}, {0.010f, 0.014f, 0.072f}, DARK);
        WeaponBuilder sb{model};
        sb.base = offsetBox(M4_SIDE, sideAnchor);
        sb.identity = false;
        model.sideRail = transformPoint(sb.base, drawSideRail(sb, side));
    }

    if (t.has(Slot::Charm)) {
        drawCharmAt(b, fal_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 9. First-Person & Studio Hands (natural grip + left-side charging) -
    if (pose.hands) {
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip =
                transformPoint(magMat, {-0.014f, std::max(magBottom + 0.038f, -0.155f), fal_parts::MAGAZINE.z}) +
                Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            const Vec3 chTarget = chPos + Vec3{-0.012f, -0.008f, -0.010f};
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chTarget, pose.handCharging);
        } else if (drop > 0.0f) {
            hand = leftHand + Vec3{0.0f, -0.13f * drop, -0.12f * drop};
        }
        drawLongGunHands(b, {0.004f, -0.072f, -0.090f}, hand);
    }
}

Vec3 slotAnchorFnFal(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.098f, -0.015f};
    case Slot::Muzzle: return {0.0f, fal_parts::BORE_Y, 0.662f};
    case Slot::Barrel: return {0.0f, 0.045f, 0.500f};
    case Slot::Underbarrel: return {0.0f, -0.050f, 0.255f};
    case Slot::Magazine: return {0.0f, -0.105f, 0.072f};
    case Slot::Ammo: return {-0.028f, 0.014f, 0.064f};
    case Slot::Stock: return {0.0f, -0.024f, -0.310f};
    case Slot::Grip: return {0.0f, -0.110f, -0.095f};
    case Slot::SideRail: return {-0.036f, 0.024f, 0.295f};
    case Slot::Trigger: return {0.0f, -0.054f, -0.021f};
    case Slot::ConversionKit: return {0.0f, 0.028f, 0.140f};
    case Slot::Cosmetic: return {0.0f, 0.024f, 0.250f};
    case Slot::Charm: return fal_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
