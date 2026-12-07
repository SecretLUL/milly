// RPG-7: Detailed low-poly 3D weapon model & slot anchors for WeaponClass::Rpg.
// Modeled after the classic RPG-7V with PG-7V warhead, reddish-brown wooden heatshield
// on the rear tube, two wooden grips with rivets, folding iron sights, and Venturi nozzle.
// Uses the shared WeaponBuilder (client/weapons/builder.h) so the RPG automatically
// supports all shared parts, e.g. every trophy charm.
#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

namespace milly {

namespace {

constexpr unsigned int TUBE_MATTE = 0x22252A;      // matte-black launcher steel
constexpr unsigned int TUBE_DARK = 0x17191D;       // deep blued steel (housing, clamps)
constexpr unsigned int STEEL_RING = 0x353A42;      // brushed pipe clamps & fittings
// RPG-specific tones (RPG_...) slightly distinct from the shared palette in builder.h.
constexpr unsigned int RPG_DARK = 0x1A1C20;
constexpr unsigned int RPG_STEEL = 0x2D3138;
constexpr unsigned int RPG_PIN = 0x8A929C;         // bare screws, rivets, pins
constexpr unsigned int BARE_STEEL = 0xC6CCD4;      // bare steel / piezo fuze tip
constexpr unsigned int RPG_BLACK = 0x090A0C;       // deep bore / nozzle opening
constexpr unsigned int RPG_RUBBER = 0x181A1E;

// Classic Russian RPG-7 wood (rich warm reddish-brown / chestnut) & PG-7V olive green.
constexpr unsigned int WOOD_RED = 0x73301A;
constexpr unsigned int WOOD_DARK = 0x4E1E10;
constexpr unsigned int OLIVE_HEAD = 0x445235;
constexpr unsigned int OLIVE_HEAD_DARK = 0x323E27;

// Gloves & sleeves (GLOVE, KNUCKLE, SLEEVE, CUFF) and GLASS come from builder.h.

// Charm wall mount on left equator of front heatshield steel retaining band (z = -0.027, d = 0.071).
constexpr Vec3 RPG_CHARM_WALL{-0.035f, 0.016f, -0.027f};

// RPG base colors that darkened skin accent tones must not collide with (WeaponBuilder::tone).
constexpr unsigned int RPG_PALETTE[] = {TUBE_MATTE,  TUBE_DARK, STEEL_RING, RPG_DARK, RPG_STEEL,
                                        RPG_PIN,     BARE_STEEL, RPG_BLACK, RPG_RUBBER, OLIVE_HEAD,
                                        OLIVE_HEAD_DARK, GLOVE, KNUCKLE, SLEEVE, CUFF};

// Smooth conical transition made of overlapping cylinders along Z (from z0 to z1).
void coneZStep(WeaponBuilder& b, float y, float z0, float d0, float z1, float d1, int steps, unsigned int color,
               InstanceKind kind = InstanceKind::WeaponSteel) {
    const float dz = (z1 - z0) / static_cast<float>(steps);
    const float segL = std::fabs(dz) * 1.18f;
    for (int i = 0; i < steps; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(steps);
        const float z = z0 + (z1 - z0) * t;
        const float d = d0 + (d1 - d0) * t;
        b.cylinderZ({0.0f, y, z}, d, segL, color, kind);
    }
}

// Metal retaining band around wooden heatshield incl. upper/lower clamp lugs & bare screw bolt.
void drawWoodBand(WeaponBuilder& b, float y0, float z, float diam, unsigned int ringColor) {
    b.cylinderZ({0.0f, y0, z}, diam, 0.013f, ringColor, InstanceKind::WeaponSteel);
    const float r = 0.5f * diam;
    b.steel({0.0f, y0 + r + 0.0025f, z}, {0.010f, 0.012f, 0.011f}, RPG_DARK);
    b.cylinderX({0.0f, y0 + r + 0.0045f, z}, 0.0055f, 0.013f, RPG_PIN, InstanceKind::WeaponBare);
    b.steel({0.0f, y0 - r - 0.0015f, z}, {0.009f, 0.008f, 0.010f}, RPG_DARK);
}

} // namespace

Vec3 slotAnchorRpg(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.095f, 0.055f};
    case Slot::Muzzle: return {0.0f, 0.020f, 0.390f};
    case Slot::Barrel: return {0.0f, 0.020f, 0.285f};
    case Slot::Underbarrel: return {0.0f, -0.038f, 0.305f};
    case Slot::Magazine: return {0.0f, 0.020f, 0.430f};
    case Slot::Ammo: return {0.0f, 0.020f, 0.560f};
    case Slot::Stock: return {0.0f, 0.020f, -0.495f};
    case Slot::Grip: return {0.0f, -0.092f, 0.188f};
    case Slot::SideRail: return {-0.044f, 0.020f, 0.310f};
    case Slot::Trigger: return {0.0f, -0.038f, 0.250f};
    case Slot::ConversionKit: return {0.0f, 0.044f, 0.365f};
    case Slot::Cosmetic: return {0.0f, 0.020f, -0.180f};
    case Slot::Charm: return RPG_CHARM_WALL + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {0.0f, 0.020f, 0.080f};
}

void buildRpg(const std::vector<const AttachmentValues*>& parts, const WeaponPose& pose, WeaponModel& model) {
    model = WeaponModel{};
    const AttachmentValues* slots[SLOT_COUNT] = {};
    for (const AttachmentValues* a : parts) {
        if (a) slots[static_cast<int>(a->slot)] = a;
    }
    auto modelOf = [&](Slot s) -> const std::string& {
        static const std::string EMPTY;
        const AttachmentValues* a = slots[static_cast<int>(s)];
        return a ? a->model : EMPTY;
    };
    auto idOf = [&](Slot s) -> const std::string& {
        static const std::string EMPTY;
        const AttachmentValues* a = slots[static_cast<int>(s)];
        return a ? a->id : EMPTY;
    };

    WeaponBuilder b{model};
    b.customPalette = RPG_PALETTE;
    b.customPaletteCount = static_cast<int>(std::size(RPG_PALETTE));
    unsigned int tubeColor = TUBE_MATTE;
    unsigned int tubeDark = TUBE_DARK;
    unsigned int woodColor = WOOD_RED;
    unsigned int woodDark = WOOD_DARK;
    if (const AttachmentValues* cos = slots[static_cast<int>(Slot::Cosmetic)]) {
        if (cos->hasColor) {
            tubeColor = cos->color;
            tubeDark = darken(tubeColor, 0.72f);
        }
        b.applyCamo(tubeColor, tubeDark, cos->pattern);
        // With skins, heatshield & grip panels also carry the skin (incl. animated/reactive shader skins).
        woodColor = tubeColor;
        woodDark = b.tone(tubeColor, 0.78f);
    }

    const std::string& barrel = modelOf(Slot::Barrel);
    const float frontExtra = barrel == "barrel_long" ? 0.10f : (barrel == "barrel_short" ? -0.07f : 0.0f);
    const float tubeFront = 0.390f + frontExtra;
    const float tubeBack = -0.415f;
    const float y0 = 0.020f;

    // --- 1. Main launcher tube (matte-black steel with stepped chamber & clamps) ---
    b.cylinderZ({0.0f, y0, 0.5f * (tubeBack + 0.080f)}, 0.047f, 0.080f - tubeBack, tubeColor);
    b.cylinderZ({0.0f, y0, 0.028f}, 0.058f, 0.105f, tubeColor);
    coneZStep(b, y0, 0.078f, 0.058f, 0.108f, 0.047f, 4, tubeDark);
    b.cylinderZ({0.0f, y0, 0.088f}, 0.060f, 0.011f, STEEL_RING);
    b.cylinderZ({0.0f, y0, 0.5f * (0.104f + tubeFront)}, 0.047f, tubeFront - 0.104f, tubeColor);
    b.cylinderZ({0.0f, y0, 0.156f}, 0.0515f, 0.016f, STEEL_RING);
    b.cylinderZ({0.0f, y0, 0.232f}, 0.0515f, 0.016f, STEEL_RING);
    b.cylinderZ({0.0f, y0, tubeFront - 0.014f}, 0.0545f, 0.024f, STEEL_RING);
    b.cylinderZ({0.0f, y0, tubeFront - 0.002f}, 0.0515f, 0.007f, RPG_DARK);
    b.cylinderZ({0.0f, y0, tubeFront + 0.001f}, 0.0405f, 0.008f, RPG_BLACK, InstanceKind::Normal);
    b.steel({0.0f, y0 + 0.027f, tubeFront - 0.012f}, {0.012f, 0.008f, 0.016f}, RPG_DARK);

    // Optional conversion kit: quick-load muzzle or thermobaric heat-baffle muzzle collar
    const std::string& convModel = modelOf(Slot::ConversionKit);
    const bool thermobarKit = convModel == "rpg_thermobaric";
    if (convModel == "speedloader") {
        b.cylinderZ({0.0f, y0, tubeFront - 0.028f}, 0.057f, 0.018f, RPG_DARK);
        b.bare({0.0f, y0 + 0.031f, tubeFront - 0.028f}, {0.014f, 0.007f, 0.030f}, RPG_PIN);
        b.bare({-0.028f, y0, tubeFront - 0.024f}, {0.006f, 0.010f, 0.036f}, RPG_PIN);
        b.bare({0.028f, y0, tubeFront - 0.024f}, {0.006f, 0.010f, 0.036f}, RPG_PIN);
    } else if (thermobarKit) {
        // Heavy TBG-7V thermal baffle collar + ignition stabilizer fins around launcher muzzle
        b.cylinderZ({0.0f, y0, tubeFront - 0.024f}, 0.062f, 0.030f, RPG_DARK);
        b.cylinderZ({0.0f, y0, tubeFront - 0.024f}, 0.064f, 0.008f, 0xE85828); // hazard ring
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.031f, y0, tubeFront - 0.022f}, {0.008f, 0.016f, 0.038f}, STEEL_RING);
        }
    }

    // --- 2. Long reddish-brown wooden heatshield on rear half of tube --------
    b.cylinderZ({0.0f, y0, -0.341f}, 0.054f, 0.138f, woodColor, InstanceKind::WeaponPolymer);
    coneZStep(b, y0, -0.272f, 0.0545f, -0.214f, 0.068f, 12, woodColor, InstanceKind::WeaponPolymer);
    b.cylinderZ({0.0f, y0, -0.121f}, 0.068f, 0.186f, woodColor, InstanceKind::WeaponPolymer);
    coneZStep(b, y0, -0.036f, 0.068f, -0.022f, 0.061f, 5, woodColor, InstanceKind::WeaponPolymer);
    b.polymer({0.0f, y0 + 0.0338f, -0.121f}, {0.007f, 0.0025f, 0.184f}, woodDark, Mat4{}, Shape::Box);
    b.polymer({0.0f, y0 - 0.0338f, -0.121f}, {0.007f, 0.0025f, 0.184f}, woodDark, Mat4{}, Shape::Box);
    b.polymer({0.0f, y0 + 0.0268f, -0.341f}, {0.006f, 0.0025f, 0.136f}, woodDark, Mat4{}, Shape::Box);
    b.polymer({0.0f, y0 - 0.0268f, -0.341f}, {0.006f, 0.0025f, 0.136f}, woodDark, Mat4{}, Shape::Box);
    drawWoodBand(b, y0, -0.402f, 0.0575f, STEEL_RING);
    drawWoodBand(b, y0, -0.274f, 0.0585f, STEEL_RING);
    drawWoodBand(b, y0, -0.027f, 0.0710f, STEEL_RING);

    // --- 3. Funnel-shaped black Venturi exhaust at rear with wide rim flange ---
    const std::string& stock = modelOf(Slot::Stock);
    if (stock == "no_stock") {
        coneZStep(b, y0, tubeBack, 0.050f, tubeBack - 0.048f, 0.064f, 6, tubeDark);
        b.cylinderZ({0.0f, y0, tubeBack - 0.052f}, 0.070f, 0.010f, RPG_DARK);
        b.cylinderZ({0.0f, y0, tubeBack - 0.057f}, 0.052f, 0.006f, RPG_BLACK, InstanceKind::Normal);
    } else {
        const float funnelScale =
            stock == "stock_heavy" ? 1.14f : (stock == "stock_light" ? 0.90f : (stock == "stock_assault" ? 0.84f : 1.0f));
        const float len = 0.155f * (stock == "stock_assault" ? 0.82f : 1.0f);
        const float zEnd = tubeBack - len;
        b.cylinderZ({0.0f, y0, tubeBack - 0.008f}, 0.052f * funnelScale, 0.016f, RPG_DARK);
        coneZStep(b, y0, tubeBack - 0.012f, 0.049f * funnelScale, zEnd + 0.022f, 0.079f * funnelScale, 12, tubeDark);
        coneZStep(b, y0, zEnd + 0.024f, 0.080f * funnelScale, zEnd + 0.010f, 0.104f * funnelScale, 5, RPG_DARK);
        b.cylinderZ({0.0f, y0, zEnd + 0.006f}, 0.108f * funnelScale, 0.012f, RPG_STEEL);
        b.cylinderZ({0.0f, y0, zEnd - 0.001f}, 0.098f * funnelScale, 0.005f, RPG_DARK);
        b.cylinderZ({0.0f, y0, zEnd - 0.004f}, 0.080f * funnelScale, 0.006f, RPG_BLACK, InstanceKind::Normal);
        if (stock == "stock_heavy") {
            b.cylinderZ({0.0f, y0, tubeBack - 0.075f}, 0.074f * funnelScale, 0.014f, STEEL_RING);
        }
    }

    // --- 4. Black trigger housing with guard, front wood pistol grip & second vertical wood grip ---
    const std::string& grip = modelOf(Slot::Grip);
    const bool controlGrip = grip == "grip_control";
    const unsigned int gripC = controlGrip ? RPG_RUBBER : (grip == "grip_ergonomic" ? 0x24272C : woodColor);
    const unsigned int gripD = (controlGrip || grip == "grip_ergonomic") ? 0x181A1E : woodDark;

    b.steel({0.0f, -0.022f, 0.195f}, {0.027f, 0.056f, 0.092f}, RPG_DARK);
    b.steel({0.0f, -0.014f, 0.146f}, {0.015f, 0.012f, 0.024f}, RPG_STEEL, rotationX(-0.24f));
    b.steel({0.0f, -0.043f, 0.147f}, {0.018f, 0.011f, 0.024f}, RPG_DARK, rotationX(0.18f));
    b.cylinderX({0.0f, -0.018f, 0.172f}, 0.007f, 0.032f, RPG_PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.036f, 0.218f}, 0.006f, 0.030f, RPG_PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.034f, 0.168f}, 0.005f, 0.029f, STEEL_RING);

    b.steel({0.0f, -0.008f, 0.260f}, {0.020f, 0.020f, 0.056f}, RPG_DARK);
    b.steel({0.0f, -0.048f, 0.258f}, {0.010f, 0.0050f, 0.048f}, RPG_DARK, rotationX(-0.04f));
    b.steel({0.0f, -0.031f, 0.281f}, {0.010f, 0.038f, 0.0055f}, RPG_DARK, rotationX(0.18f));
    b.bare({0.0f, -0.025f, 0.254f}, {0.005f, 0.026f, 0.007f}, RPG_PIN, rotationX(-0.22f));

    const Mat4 gripTilt = rotationX(0.05f);
    b.steel({0.0f, -0.051f, 0.190f}, {0.029f, 0.014f, 0.040f}, RPG_DARK, gripTilt);
    b.polymer({0.0f, -0.097f, 0.188f}, {0.027f, 0.092f, 0.037f}, gripC, gripTilt, Shape::Bevel);
    b.polymer({0.0f, -0.141f, 0.186f}, {0.025f, 0.009f, 0.035f}, gripD, gripTilt, Shape::Bevel);
    b.cylinderX({0.0f, -0.096f, 0.188f}, 0.0065f, 0.0295f, BARE_STEEL, InstanceKind::WeaponBare);
    if (grip == "grip_tape") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.074f - 0.022f * static_cast<float>(i), 0.189f - 0.001f * static_cast<float>(i)},
                      {0.031f, 0.011f, 0.041f}, 0x9A8662, gripTilt, Shape::Bevel);
        }
    } else if (grip == "grip_quick_ads") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.074f - 0.022f * static_cast<float>(i), 0.189f - 0.001f * static_cast<float>(i)},
                      {0.031f, 0.010f, 0.041f}, 0xC83A28, gripTilt, Shape::Bevel);
        }
    } else if (grip == "grip_ergonomic") {
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.076f - 0.020f * static_cast<float>(i), 0.207f},
                      {0.025f, 0.008f, 0.007f}, RPG_RUBBER, gripTilt, Shape::Bevel);
        }
    } else if (controlGrip) {
        // Thicker full-coverage rubberized grip sleeve, pronounced finger grooves & 1st-person thumb pad
        b.polymer({0.0f, -0.097f, 0.188f}, {0.034f, 0.088f, 0.043f}, RPG_RUBBER, gripTilt, Shape::Bevel);
        b.polymer({0.0f, -0.097f, 0.188f}, {0.0365f, 0.064f, 0.029f}, 0x282C33, gripTilt, Shape::Bevel);
        for (int i = 0; i < 3; ++i) {
            b.polymer({0.0f, -0.076f - 0.020f * static_cast<float>(i), 0.210f},
                      {0.028f, 0.0085f, 0.0085f}, RPG_DARK, gripTilt, Shape::Bevel);
        }
        // Rubberized sleeve on rear vertical grip + dark rubber thumb pad on left trigger housing
        b.polymer({0.0f, -0.066f, 0.022f}, {0.0315f, 0.088f, 0.040f}, RPG_RUBBER, Mat4{}, Shape::Bevel);
        b.polymer({-0.0150f, -0.026f, 0.192f}, {0.0052f, 0.020f, 0.042f}, RPG_RUBBER);
        for (int i = 0; i < 3; ++i) {
            b.polymer({-0.0178f, -0.026f, 0.181f + 0.011f * static_cast<float>(i)}, {0.0016f, 0.014f, 0.0038f},
                      0x323740, Mat4{}, Shape::Box);
        }
    }

    // 4b) Second vertical wood grip behind trigger (right ahead of wooden heatshield, z = 0.022)
    b.steel({0.0f, -0.011f, 0.022f}, {0.028f, 0.024f, 0.038f}, RPG_DARK);
    b.polymer({0.0f, -0.066f, 0.022f}, {0.025f, 0.098f, 0.034f}, gripC, Mat4{}, Shape::Bevel);
    b.polymer({0.0f, -0.114f, 0.022f}, {0.023f, 0.008f, 0.032f}, gripD, Mat4{}, Shape::Bevel);
    b.cylinderX({0.0f, -0.066f, 0.022f}, 0.0062f, 0.0275f, BARE_STEEL, InstanceKind::WeaponBare);

    // --- 5. No underbarrel: RPG-7 already has two grips. ---

    // --- 6. Side rail (laser / tactical laser / flashlight on left front tube) ---
    const std::string& side = modelOf(Slot::SideRail);
    model.hasSideRail = !side.empty();
    model.sideRail = {-0.044f, y0, 0.320f};
    if (!side.empty()) {
        b.steel({-0.029f, y0, 0.305f}, {0.018f, 0.016f, 0.076f}, RPG_DARK);
        if (side == "laser") {
            b.steel({-0.045f, y0, 0.305f}, {0.022f, 0.024f, 0.068f}, RPG_STEEL);
            b.cylinderZ({-0.045f, y0, 0.341f}, 0.008f, 0.005f, 0xD83024, InstanceKind::Emissive);
            model.sideRail = {-0.045f, y0, 0.346f};
        } else if (side == "tactical_laser") {
            b.steel({-0.044f, y0, 0.305f}, {0.019f, 0.021f, 0.062f}, 0x826842);
            b.cylinderZ({-0.044f, y0, 0.338f}, 0.008f, 0.005f, 0x38FF68, InstanceKind::Emissive);
            model.sideRail = {-0.044f, y0, 0.342f};
        } else if (side == "counterweight") {
            // Solid milled tungsten/steel counterweight block on left front tube (NO emissive lens!)
            b.steel({-0.046f, y0, 0.305f}, {0.022f, 0.026f, 0.080f}, 0x5A616C);
            b.steel({-0.0574f, y0, 0.305f}, {0.0018f, 0.006f, 0.060f}, RPG_DARK, Mat4{}, Shape::Box);
            b.cylinderX({-0.0575f, y0, 0.284f}, 0.0085f, 0.006f, RPG_PIN, InstanceKind::WeaponBare);
            b.cylinderX({-0.0575f, y0, 0.326f}, 0.0085f, 0.006f, RPG_PIN, InstanceKind::WeaponBare);
            b.steel({-0.046f, y0, 0.2645f}, {0.018f, 0.022f, 0.005f}, RPG_DARK);
            b.steel({-0.046f, y0, 0.3455f}, {0.018f, 0.022f, 0.005f}, RPG_DARK);
            model.sideRail = {-0.046f, y0, 0.348f};
        } else {
            b.cylinderZ({-0.047f, y0, 0.305f}, 0.025f, 0.088f, RPG_DARK);
            b.cylinderZ({-0.047f, y0, 0.351f}, 0.021f, 0.005f, 0xFFF2CC, InstanceKind::Emissive);
            model.sideRail = {-0.047f, y0, 0.355f};
        }
    }

    // --- 7. Folding iron sights or optic --------------------------------------
    const std::string& optik = modelOf(Slot::Optic);
    const float frontSightZ = tubeFront - 0.042f;

    b.steel({0.0f, 0.048f, frontSightZ}, {0.022f, 0.014f, 0.056f}, RPG_DARK);
    b.steel({0.0f, 0.059f, frontSightZ - 0.016f}, {0.020f, 0.013f, 0.010f}, RPG_DARK);
    b.steel({0.0f, 0.059f, frontSightZ + 0.002f}, {0.020f, 0.013f, 0.010f}, RPG_DARK);
    b.steel({0.0f, 0.059f, frontSightZ + 0.020f}, {0.020f, 0.013f, 0.010f}, RPG_DARK);
    b.steel({0.0f, 0.065f, frontSightZ + 0.002f}, {0.0225f, 0.005f, 0.048f}, RPG_STEEL);

    if (optik.empty()) {
        b.steel({0.0f, 0.055f, 0.048f}, {0.024f, 0.020f, 0.068f}, RPG_DARK);
        b.steel({0.0f, 0.066f, 0.054f}, {0.022f, 0.009f, 0.046f}, RPG_STEEL);
        b.cylinderX({0.0f, 0.062f, 0.022f}, 0.006f, 0.027f, RPG_PIN, InstanceKind::WeaponBare);

        b.steel({-0.0095f, 0.088f, 0.020f}, {0.0040f, 0.046f, 0.008f}, RPG_DARK);
        b.steel({0.0095f, 0.088f, 0.020f}, {0.0040f, 0.046f, 0.008f}, RPG_DARK);
        b.steel({0.0f, 0.110f, 0.020f}, {0.023f, 0.0045f, 0.009f}, RPG_DARK);
        b.steel({0.0f, 0.079f, 0.020f}, {0.022f, 0.0065f, 0.009f}, RPG_STEEL);
        b.steel({-0.0052f, 0.087f, 0.020f}, {0.0045f, 0.009f, 0.006f}, RPG_DARK);
        b.steel({0.0052f, 0.087f, 0.020f}, {0.0045f, 0.009f, 0.006f}, RPG_DARK);

        const Mat4 frontArm = rotationX(-0.18f);
        b.steel({-0.0085f, 0.084f, frontSightZ + 0.014f}, {0.0038f, 0.044f, 0.011f}, RPG_DARK, frontArm);
        b.steel({0.0085f, 0.084f, frontSightZ + 0.014f}, {0.0038f, 0.044f, 0.011f}, RPG_DARK, frontArm);
        b.steel({0.0f, 0.104f, frontSightZ + 0.010f}, {0.020f, 0.004f, 0.010f}, RPG_DARK, frontArm);
        b.steel({0.0f, 0.079f, frontSightZ + 0.015f}, {0.0028f, 0.024f, 0.005f}, RPG_STEEL, frontArm);
        b.part({0.0f, 0.092f, frontSightZ + 0.013f}, {0.0028f, 0.0055f, 0.0045f}, 0xE6C254, Mat4{},
               InstanceKind::Emissive, Shape::Box);
        model.sightHeight = 0.092f;
    } else {
        b.steel({0.0f, 0.068f, frontSightZ - 0.006f}, {0.016f, 0.005f, 0.032f}, RPG_DARK);
        b.steel({-0.024f, 0.039f, 0.052f}, {0.012f, 0.042f, 0.074f}, RPG_DARK);
        b.steel({-0.010f, 0.058f, 0.052f}, {0.034f, 0.010f, 0.095f}, RPG_DARK);
        b.steel({0.0f, 0.064f, 0.055f}, {0.022f, 0.010f, 0.132f}, RPG_STEEL);
        if (optik == "red_dot") {
            const float oy = 0.088f;
            b.steel({0.0f, 0.073f, 0.055f}, {0.030f, 0.012f, 0.052f}, RPG_DARK);
            b.steel({-0.016f, oy, 0.055f}, {0.0035f, 0.024f, 0.028f}, RPG_DARK);
            b.steel({0.016f, oy, 0.055f}, {0.0035f, 0.024f, 0.028f}, RPG_DARK);
            b.steel({0.0f, oy + 0.011f, 0.055f}, {0.032f, 0.0035f, 0.028f}, RPG_DARK);
            model.sightHeight = oy;
        } else if (optik == "optic_micro") {
            const float oy = 0.085f;
            b.steel({0.0f, 0.0715f, 0.055f}, {0.025f, 0.007f, 0.042f}, RPG_DARK);
            b.steel({0.0f, 0.0755f, 0.042f}, {0.014f, 0.003f, 0.012f}, 0xC83A28);
            b.steel({-0.0120f, 0.084f, 0.055f}, {0.0028f, 0.020f, 0.016f}, RPG_DARK);
            b.steel({0.0120f, 0.084f, 0.055f}, {0.0028f, 0.020f, 0.016f}, RPG_DARK);
            b.steel({0.0f, 0.0935f, 0.055f}, {0.025f, 0.0028f, 0.015f}, RPG_DARK);
            model.sightHeight = oy;
        } else if (optik == "holo") {
            const float oy = 0.090f;
            b.steel({0.0f, 0.073f, 0.055f}, {0.032f, 0.014f, 0.064f}, RPG_DARK);
            b.steel({-0.015f, oy, 0.045f}, {0.004f, 0.026f, 0.032f}, RPG_STEEL);
            b.steel({0.015f, oy, 0.045f}, {0.004f, 0.026f, 0.032f}, RPG_STEEL);
            b.steel({0.0f, oy + 0.012f, 0.045f}, {0.032f, 0.004f, 0.032f}, RPG_STEEL);
            model.sightHeight = oy;
        } else if (optik == "thermal") {
            const float oy = 0.100f;
            b.steel({0.0f, 0.074f, 0.055f}, {0.026f, 0.016f, 0.096f}, RPG_DARK);
            b.polymer({0.0f, oy, 0.055f}, {0.048f, 0.046f, 0.138f}, 0x2F3A33);
            b.cylinderZ({0.0f, oy, 0.128f}, 0.040f, 0.014f, 0x4E2E68, InstanceKind::Glass);
            b.cylinderZ({0.0f, oy, -0.018f}, 0.034f, 0.014f, RPG_RUBBER, InstanceKind::WeaponPolymer);
            model.sightHeight = oy;
        } else {
            const float oy = 0.100f;
            b.steel({0.0f, 0.080f, 0.020f}, {0.020f, 0.026f, 0.016f}, RPG_DARK);
            b.steel({0.0f, 0.080f, 0.090f}, {0.020f, 0.026f, 0.016f}, RPG_DARK);
            b.cylinderZ({0.0f, oy, 0.055f}, 0.034f, 0.142f, RPG_DARK);
            b.cylinderZ({0.0f, oy, 0.130f}, 0.044f, 0.032f, RPG_DARK);
            b.cylinderZ({0.0f, oy, 0.147f}, 0.036f, 0.005f, GLASS, InstanceKind::Glass);
            b.cylinderZ({0.0f, oy, -0.020f}, 0.038f, 0.028f, RPG_RUBBER, InstanceKind::WeaponPolymer);
            b.cylinderY({0.0f, oy + 0.022f, 0.055f}, 0.016f, 0.014f, RPG_STEEL);
            model.sightHeight = oy;
        }
    }

    // --- 8. Prominent olive-green PG-7V warhead (vanishes on fire, slides in from front on reload) ---
    const bool rocketVisible = !pose.magRemoved;
    const float insert = std::clamp(pose.magDrop, 0.0f, 1.0f) * 0.34f;
    const float lift = pose.shell >= 0.0f ? std::clamp(pose.shell, 0.0f, 1.0f) : 0.0f;
    if (rocketVisible) {
        const float headZ = tubeFront + insert;
        const bool inserting = insert > 0.005f || lift > 0.005f;
        if (inserting) {
            b.activeFlags = PART_ALLOW_FLOAT;
            if (lift > 0.001f) {
                const Vec3 pivot{0.0f, y0, headZ + 0.095f};
                const Vec3 offset{-0.16f * lift, -0.22f * lift, -0.04f * lift};
                b.setBasis(translation(pivot + offset) * rotationY(0.28f * lift) * rotationX(0.32f * lift) *
                           translation(pivot * -1.0f));
            }
        }
        const std::string& ammoId = idOf(Slot::Ammo);
        const bool tandem = ammoId == "rocket_tandem";
        const bool thermobar = ammoId == "rocket_thermobaric";
        const bool fast = ammoId == "rocket_fast";

        const unsigned int headColor =
            thermobarKit ? 0x5B3D2C : (tandem ? 0x2A3035 : (thermobar ? 0x5E3E2E : (fast ? 0x354D66 : OLIVE_HEAD)));
        const unsigned int headNeck =
            thermobarKit ? 0x3E281C : (tandem ? 0x22262B : (thermobar ? 0x463024 : (fast ? 0x293B4E : OLIVE_HEAD_DARK)));
        const unsigned int bandColor =
            thermobarKit ? 0xFF6428 : (tandem ? 0xE2AE28 : (thermobar ? 0xE85828 : (fast ? 0x6CB6F0 : 0u)));
        const float maxD = thermobarKit ? 0.114f : (thermobar ? 0.104f : (fast ? 0.078f : 0.092f));

        if (inserting) {
            const float shaftBack = std::max(headZ - 0.28f, tubeBack + 0.10f);
            const float shaftLen = std::max(0.05f, headZ - shaftBack);
            b.cylinderZ({0.0f, y0, headZ - 0.5f * shaftLen + 0.01f}, 0.031f, shaftLen + 0.02f, headNeck);
            const float tailZ = headZ - 0.245f;
            if (tailZ > tubeFront - 0.015f || lift > 0.05f) {
                b.cylinderZ({0.0f, y0, tailZ}, 0.036f, 0.042f, RPG_DARK);
                for (int i = 0; i < 4; ++i) {
                    const float w = static_cast<float>(i) * 0.5f * PI;
                    const float fx = std::cos(w) * 0.017f;
                    const float fy = std::sin(w) * 0.017f;
                    b.steel({fx, y0 + fy, tailZ - 0.008f}, {0.004f, 0.011f, 0.048f}, STEEL_RING, rotationZ(w), Shape::Box);
                }
            }
        } else {
            b.cylinderZ({0.0f, y0, headZ - 0.010f}, 0.036f, 0.050f, headNeck);
        }
        b.cylinderZ({0.0f, y0, headZ + 0.012f}, 0.046f, 0.016f, headNeck);
        coneZStep(b, y0, headZ + 0.018f, 0.044f, headZ + 0.052f, 0.052f, 4, headColor);
        for (int i = 0; i < 4; ++i) {
            const float w = static_cast<float>(i) * 0.5f * PI + 0.25f * PI;
            const float rx = std::cos(w) * 0.023f;
            const float ry = std::sin(w) * 0.023f;
            b.steel({rx, y0 + ry, headZ + 0.024f}, {0.0055f, 0.0055f, 0.026f}, headNeck, rotationZ(w), Shape::Box);
        }

        if (thermobarKit) {
            // Authentic cylindrical TBG-7V thermobaric warhead: blunt wide canister + twin hazard rings + dome nose
            coneZStep(b, y0, headZ + 0.050f, 0.052f, headZ + 0.092f, maxD, 8, headNeck);
            b.cylinderZ({0.0f, y0, headZ + 0.194f}, maxD, 0.208f, headColor);
            b.cylinderZ({0.0f, y0, headZ + 0.128f}, maxD + 0.0035f, 0.015f, bandColor);
            b.cylinderZ({0.0f, y0, headZ + 0.258f}, maxD + 0.0035f, 0.015f, bandColor);
            b.cylinderZ({0.0f, y0, headZ + 0.194f}, maxD + 0.002f, 0.010f, RPG_DARK); // central seam band
            // Rounded hemispherical TBG-7V nose dome & recessed contact ring fuze
            coneZStep(b, y0, headZ + 0.296f, maxD, headZ + 0.332f, 0.074f, 6, headColor);
            coneZStep(b, y0, headZ + 0.330f, 0.074f, headZ + 0.352f, 0.032f, 5, RPG_DARK);
            b.cylinderZ({0.0f, y0, headZ + 0.360f}, 0.022f, 0.016f, BARE_STEEL, InstanceKind::WeaponBare);
        } else if (thermobar) {
            coneZStep(b, y0, headZ + 0.050f, 0.052f, headZ + 0.112f, maxD, 10, headColor);
            b.cylinderZ({0.0f, y0, headZ + 0.185f}, maxD, 0.148f, headColor);
            b.cylinderZ({0.0f, y0, headZ + 0.155f}, maxD + 0.003f, 0.016f, bandColor);
            coneZStep(b, y0, headZ + 0.258f, maxD, headZ + 0.326f, 0.022f, 12, headColor);
            b.cylinderZ({0.0f, y0, headZ + 0.338f}, 0.017f, 0.020f, BARE_STEEL, InstanceKind::WeaponBare);
        } else {
            coneZStep(b, y0, headZ + 0.050f, 0.051f, headZ + 0.168f, maxD, 14, headColor);
            b.cylinderZ({0.0f, y0, headZ + 0.174f}, maxD, 0.016f, headColor);
            if (bandColor != 0u) {
                b.cylinderZ({0.0f, y0, headZ + 0.174f}, maxD + 0.003f, 0.013f, bandColor);
            } else {
                b.cylinderZ({0.0f, y0, headZ + 0.174f}, maxD + 0.0012f, 0.004f, headNeck);
            }
            coneZStep(b, y0, headZ + 0.182f, maxD, headZ + 0.340f, 0.014f, 16, headColor);

            if (tandem) {
                b.cylinderZ({0.0f, y0, headZ + 0.356f}, 0.036f, 0.038f, RPG_DARK);
                b.cylinderZ({0.0f, y0, headZ + 0.364f}, 0.0375f, 0.007f, bandColor);
                coneZStep(b, y0, headZ + 0.374f, 0.034f, headZ + 0.400f, 0.013f, 6, RPG_DARK);
                b.cylinderZ({0.0f, y0, headZ + 0.407f}, 0.011f, 0.014f, BARE_STEEL, InstanceKind::WeaponBare);
            } else {
                b.cylinderZ({0.0f, y0, headZ + 0.343f}, 0.0145f, 0.007f, STEEL_RING);
                b.cylinderZ({0.0f, y0, headZ + 0.352f}, 0.0118f, 0.014f, BARE_STEEL, InstanceKind::WeaponBare);
                b.cylinderZ({0.0f, y0, headZ + 0.360f}, 0.0078f, 0.006f, BARE_STEEL, InstanceKind::WeaponBare);
            }
        }
        b.resetBasis();
        b.activeFlags = PART_DEFAULT;
    }

    // --- 9. Charm on left of front heatshield retaining band (if equipped) ---
    if (const AttachmentValues* chm = slots[static_cast<int>(Slot::Charm)]) {
        drawCharmAt(b, RPG_CHARM_WALL, chm->model, chm->hasColor ? chm->color : 0xD4AF37u, pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 10. Hands & forearms (in 1st-person view, not in workbench) -------
    if (pose.hands) {
        // Right hand on front wooden pistol grip (trigger hand, z = 0.188)
        b.polymer({0.008f, -0.095f, 0.190f}, {0.044f, 0.066f, 0.050f}, GLOVE, rotationX(0.06f));
        b.polymer({0.028f, -0.092f, 0.196f}, {0.008f, 0.042f, 0.022f}, KNUCKLE, rotationX(0.06f));
        b.polymer({0.096f, -0.172f, 0.042f}, {0.062f, 0.062f, 0.31f}, SLEEVE, rotationY(-0.34f) * rotationX(-0.32f));
        b.polymer({0.046f, -0.128f, 0.132f}, {0.058f, 0.058f, 0.042f}, CUFF, rotationY(-0.34f) * rotationX(-0.32f));

        // Left hand on second vertical wooden grip (z = 0.022).
        const Vec3 leftTarget{-0.012f, -0.070f, 0.022f};
        Vec3 leftHand = leftTarget;
        float loadHandRatio = 0.0f;
        if (pose.handDrop >= 0.0f) {
            loadHandRatio = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const Vec3 rocketGrip =
                Vec3{-0.032f, y0 - 0.032f, tubeFront + insert + 0.145f} +
                Vec3{-0.16f * lift, -0.22f * lift, -0.04f * lift};
            leftHand = lerp(leftTarget, rocketGrip, loadHandRatio);
        } else if (pose.magDrop > 0.001f) {
            loadHandRatio = std::clamp(pose.magDrop, 0.0f, 1.0f);
            leftHand = lerp(leftTarget, Vec3{-0.014f, -0.018f, tubeFront - 0.02f}, loadHandRatio);
        }
        b.polymer(leftHand, {0.046f, 0.062f, 0.056f}, GLOVE, rotationX(0.04f));
        b.polymer(leftHand + Vec3{-0.022f, 0.004f, 0.006f}, {0.009f, 0.042f, 0.026f}, KNUCKLE, rotationX(0.04f));
        if (loadHandRatio > 0.001f) {
            auto armSegment = [&](Vec3 a, Vec3 c, float thick, unsigned int color) {
                const Vec3 d = c - a;
                const float len = std::max(length(d), 0.04f);
                const Vec3 dir = d * (1.0f / len);
                const Mat4 rot = rotationY(std::atan2(dir.x, dir.z)) * rotationX(-std::asin(std::clamp(dir.y, -1.0f, 1.0f)));
                b.polymer((a + c) * 0.5f, {thick, thick, len + 0.025f}, color, rot);
                return std::pair<Vec3, Mat4>{dir, rot};
            };
            const Vec3 shoulderL{-0.26f, -0.34f, -0.14f};
            const Vec3 elbowRest = leftHand + Vec3{-0.156f, -0.176f, -0.300f};
            const Vec3 elbowLoad = (shoulderL + leftHand) * 0.5f + Vec3{-0.08f, -0.12f, -0.02f};
            const Vec3 elbow = lerp(elbowRest, elbowLoad, loadHandRatio);
            armSegment(shoulderL, elbow, 0.064f, SLEEVE);
            const auto [uDir, uRot] = armSegment(elbow, leftHand, 0.056f, SLEEVE);
            b.polymer(leftHand - uDir * 0.048f, {0.060f, 0.060f, 0.040f}, CUFF, uRot);
        } else {
            b.polymer(leftHand + Vec3{-0.078f, -0.088f, -0.150f}, {0.060f, 0.060f, 0.29f}, SLEEVE,
                      rotationY(0.36f) * rotationX(-0.36f));
            b.polymer(leftHand + Vec3{-0.036f, -0.042f, -0.065f}, {0.056f, 0.056f, 0.040f}, CUFF,
                      rotationY(0.36f) * rotationX(-0.36f));
        }
    }

    model.muzzle = {0.0f, y0, tubeFront + 0.015f};
    model.ejectionPort = {0.0f, y0, tubeBack - 0.165f};
}

static void quadConeZ(WeaponBuilder& b, float x, float y, float z0, float d0, float z1, float d1, int steps,
                      unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel) {
    const float dz = (z1 - z0) / static_cast<float>(steps);
    const float segL = std::fabs(dz) * 1.18f;
    for (int i = 0; i < steps; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(steps);
        const float z = z0 + (z1 - z0) * t;
        const float d = d0 + (d1 - d0) * t;
        b.cylinderZ({x, y, z}, d, segL, color, kind);
    }
}

void buildForbiddenQuadRpg(const WeaponPose& pose, WeaponModel& model) {
    model = WeaponModel{};
    WeaponBuilder b{model};

    constexpr unsigned int Q_OBS = 0x16181E;
    constexpr unsigned int Q_DARK = 0x101216;
    constexpr unsigned int Q_GUN = 0x2C313A;
    constexpr unsigned int Q_GOLD = 0xD8A228;
    constexpr unsigned int Q_GOLD_DARK = 0x9E7218;
    constexpr unsigned int Q_GLOW = 0xFFC838;
    constexpr unsigned int Q_HEAD = 0x3A4532;
    constexpr unsigned int Q_BORE = 0x07080A;

    const float y0 = 0.042f;
    constexpr float OFF = 0.027f;

    // --- 1. Symmetrical 2x2 Quad Barrel Cluster ---
    for (float sx : {-1.0f, 1.0f}) {
        for (float sy : {-1.0f, 1.0f}) {
            const float tx = sx * OFF;
            const float ty = y0 + sy * OFF;
            b.cylinderZ({tx, ty, 0.010f}, 0.043f, 0.700f, Q_OBS, InstanceKind::WeaponSteel);
            b.cylinderZ({tx, ty, 0.326f}, 0.0465f, 0.048f, Q_GUN, InstanceKind::WeaponSteel);
            b.cylinderZ({tx, ty, 0.354f}, 0.0490f, 0.014f, Q_DARK, InstanceKind::WeaponSteel);
            b.cylinderZ({tx, ty, 0.3605f}, 0.0480f, 0.0055f, Q_GOLD, InstanceKind::WeaponBare);
            b.cylinderZ({tx, ty, 0.362f}, 0.036f, 0.006f, Q_BORE, InstanceKind::Normal);

            if (!pose.magRemoved) {
                b.cylinderZ({tx, ty, 0.366f}, 0.032f, 0.020f, Q_HEAD, InstanceKind::WeaponSteel);
                quadConeZ(b, tx, ty, 0.376f, 0.032f, 0.412f, 0.010f, 5, Q_HEAD, InstanceKind::WeaponSteel);
                b.cylinderZ({tx, ty, 0.378f}, 0.0335f, 0.006f, Q_GOLD, InstanceKind::WeaponBare);
                b.cylinderZ({tx, ty, 0.415f}, 0.009f, 0.008f, Q_GLOW, InstanceKind::Emissive);
            }

            quadConeZ(b, tx, ty, -0.340f, 0.044f, -0.382f, 0.052f, 4, Q_DARK, InstanceKind::WeaponSteel);
            b.cylinderZ({tx, ty, -0.384f}, 0.053f, 0.008f, Q_GUN, InstanceKind::WeaponSteel);
            b.cylinderZ({tx, ty, -0.387f}, 0.040f, 0.005f, Q_BORE, InstanceKind::Normal);
        }
    }

    // --- 2. Solid Structural Core & M202-Style Tactical Box Housing ---
    b.steel({0.0f, y0, 0.010f}, {0.032f, 0.032f, 0.670f}, Q_DARK, Mat4{}, Shape::Box);

    // Front armored shroud collar
    b.steel({0.0f, y0, 0.285f}, {0.106f, 0.106f, 0.058f}, Q_GUN, Mat4{}, Shape::Bevel);
    b.bare({0.0f, y0 + 0.0545f, 0.285f}, {0.072f, 0.005f, 0.044f}, Q_GOLD);
    b.bare({0.0f, y0 - 0.0545f, 0.285f}, {0.072f, 0.005f, 0.044f}, Q_GOLD);
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.055f, y0, 0.285f}, {0.006f, 0.078f, 0.048f}, Q_OBS);
        b.bare({sx * 0.0585f, y0, 0.306f}, {0.003f, 0.062f, 0.006f}, Q_GOLD);
        b.cylinderX({sx * 0.056f, y0 + 0.024f, 0.270f}, 0.0065f, 0.008f, BARE_STEEL, InstanceKind::WeaponBare);
        b.cylinderX({sx * 0.056f, y0 - 0.024f, 0.270f}, 0.0065f, 0.008f, BARE_STEEL, InstanceKind::WeaponBare);
    }

    // Mid-chassis receiver casing
    b.steel({0.0f, y0, 0.070f}, {0.108f, 0.106f, 0.256f}, Q_OBS, Mat4{}, Shape::Bevel);
    b.steel({0.0f, y0 + 0.0545f, 0.070f}, {0.088f, 0.006f, 0.244f}, Q_GUN);
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.055f, y0 + 0.033f, 0.070f}, {0.005f, 0.016f, 0.236f}, Q_GUN);
        b.steel({sx * 0.055f, y0 - 0.033f, 0.070f}, {0.005f, 0.016f, 0.236f}, Q_GUN);
        b.bare({sx * 0.0555f, y0 + 0.0445f, 0.070f}, {0.0045f, 0.0065f, 0.224f}, Q_GOLD);
        for (int i = 0; i < 4; ++i) {
            b.steel({sx * 0.0555f, y0 - 0.014f, 0.124f + static_cast<float>(i) * 0.016f}, {0.005f, 0.022f, 0.007f},
                    Q_DARK, Mat4{}, Shape::Box);
        }
        b.bare({sx * 0.056f, y0, -0.042f}, {0.007f, 0.036f, 0.024f}, Q_GOLD_DARK);
    }

    // Left-flank 4-Barrel Armed LED Readout
    b.steel({-0.0555f, y0 + 0.004f, 0.058f}, {0.005f, 0.024f, 0.108f}, Q_DARK, Mat4{}, Shape::Box);
    for (int i = 0; i < 4; ++i) {
        b.part({-0.0582f, y0 + 0.004f, 0.022f + static_cast<float>(i) * 0.024f}, {0.0025f, 0.013f, 0.012f}, Q_GLOW,
               Mat4{}, InstanceKind::Emissive, Shape::Box);
    }

    // Rear clamp collar, blast manifold & lower chassis saddle
    b.steel({0.0f, y0, -0.265f}, {0.106f, 0.106f, 0.044f}, Q_GUN, Mat4{}, Shape::Bevel);
    b.bare({0.0f, y0, -0.265f}, {0.1095f, 0.1095f, 0.010f}, Q_GOLD, Mat4{}, Shape::Bevel);
    b.steel({0.0f, y0, -0.332f}, {0.108f, 0.108f, 0.028f}, Q_OBS, Mat4{}, Shape::Bevel);
    b.steel({0.0f, -0.015f, 0.112f}, {0.044f, 0.022f, 0.245f}, Q_DARK);

    // --- 3. Top Picatinny Rail & Integrated Obsidian/Gold Reflex Quad-Sight ---
    b.steel({0.0f, 0.102f, 0.135f}, {0.026f, 0.009f, 0.340f}, Q_DARK);
    for (int i = 0; i < 8; ++i) {
        b.steel({0.0f, 0.107f, -0.010f + static_cast<float>(i) * 0.040f}, {0.028f, 0.0035f, 0.014f}, Q_GUN);
    }
    b.steel({0.0f, 0.110f, 0.065f}, {0.032f, 0.011f, 0.064f}, Q_DARK);
    b.steel({-0.0185f, 0.127f, 0.065f}, {0.005f, 0.028f, 0.046f}, Q_OBS);
    b.steel({0.0185f, 0.127f, 0.065f}, {0.005f, 0.028f, 0.046f}, Q_OBS);
    b.steel({0.0f, 0.141f, 0.065f}, {0.042f, 0.005f, 0.046f}, Q_OBS);
    b.bare({0.0f, 0.1445f, 0.065f}, {0.028f, 0.003f, 0.042f}, Q_GOLD);
    b.part({0.0f, 0.127f, 0.072f}, {0.031f, 0.022f, 0.003f}, 0x223E4E, Mat4{}, InstanceKind::Glass, Shape::Box);
    {
        auto fl = b.floating();
        b.part({0.0f, 0.127f, 0.070f}, {0.0032f, 0.0032f, 0.003f}, Q_GLOW, Mat4{}, InstanceKind::Emissive, Shape::Box);
    }
    b.steel({-0.010f, 0.115f, 0.302f}, {0.004f, 0.018f, 0.014f}, Q_DARK);
    b.steel({0.010f, 0.115f, 0.302f}, {0.004f, 0.018f, 0.014f}, Q_DARK);
    b.part({0.0f, 0.122f, 0.302f}, {0.003f, 0.004f, 0.004f}, Q_GLOW, Mat4{}, InstanceKind::Emissive, Shape::Box);

    // --- 4. Two-Handed Grips, Trigger Assembly & Hands ---
    b.steel({0.0f, -0.024f, 0.195f}, {0.027f, 0.050f, 0.092f}, Q_DARK);
    b.cylinderX({0.0f, -0.020f, 0.172f}, 0.007f, 0.032f, RPG_PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, -0.036f, 0.218f}, 0.006f, 0.030f, RPG_PIN, InstanceKind::WeaponBare);
    b.steel({0.0f, -0.014f, 0.260f}, {0.020f, 0.018f, 0.054f}, Q_DARK);
    b.steel({0.0f, -0.048f, 0.258f}, {0.010f, 0.0050f, 0.048f}, Q_DARK, rotationX(-0.04f));
    b.steel({0.0f, -0.031f, 0.281f}, {0.010f, 0.038f, 0.0055f}, Q_DARK, rotationX(0.18f));
    b.bare({0.0f, -0.026f, 0.254f}, {0.005f, 0.025f, 0.007f}, Q_GOLD, rotationX(-0.22f));

    constexpr unsigned int Q_GRIP = 0x1D2026;
    const Mat4 gripTilt = rotationX(0.05f);
    b.steel({0.0f, -0.051f, 0.190f}, {0.029f, 0.014f, 0.040f}, Q_DARK, gripTilt);
    b.polymer({0.0f, -0.097f, 0.188f}, {0.027f, 0.092f, 0.037f}, Q_GRIP, gripTilt, Shape::Bevel);
    b.bare({0.0f, -0.141f, 0.186f}, {0.026f, 0.009f, 0.036f}, Q_GOLD_DARK, gripTilt, Shape::Bevel);
    b.cylinderX({0.0f, -0.096f, 0.188f}, 0.0065f, 0.0295f, BARE_STEEL, InstanceKind::WeaponBare);

    b.steel({0.0f, -0.011f, 0.022f}, {0.028f, 0.024f, 0.038f}, Q_DARK);
    b.polymer({0.0f, -0.066f, 0.022f}, {0.025f, 0.098f, 0.034f}, Q_GRIP, Mat4{}, Shape::Bevel);
    b.bare({0.0f, -0.114f, 0.022f}, {0.024f, 0.008f, 0.033f}, Q_GOLD_DARK, Mat4{}, Shape::Bevel);
    b.cylinderX({0.0f, -0.066f, 0.022f}, 0.0062f, 0.0275f, BARE_STEEL, InstanceKind::WeaponBare);

    if (pose.hands) {
        b.polymer({0.008f, -0.095f, 0.190f}, {0.044f, 0.066f, 0.050f}, GLOVE, rotationX(0.06f));
        b.polymer({0.028f, -0.092f, 0.196f}, {0.008f, 0.042f, 0.022f}, KNUCKLE, rotationX(0.06f));
        b.polymer({0.096f, -0.172f, 0.042f}, {0.062f, 0.062f, 0.31f}, SLEEVE, rotationY(-0.34f) * rotationX(-0.32f));
        b.polymer({0.046f, -0.128f, 0.132f}, {0.058f, 0.058f, 0.042f}, CUFF, rotationY(-0.34f) * rotationX(-0.32f));

        const Vec3 leftHand{-0.012f, -0.070f, 0.022f};
        b.polymer(leftHand, {0.046f, 0.062f, 0.056f}, GLOVE, rotationX(0.04f));
        b.polymer(leftHand + Vec3{-0.022f, 0.004f, 0.006f}, {0.009f, 0.042f, 0.026f}, KNUCKLE, rotationX(0.04f));
        b.polymer(leftHand + Vec3{-0.078f, -0.088f, -0.150f}, {0.060f, 0.060f, 0.29f}, SLEEVE,
                  rotationY(0.36f) * rotationX(-0.36f));
        b.polymer(leftHand + Vec3{-0.036f, -0.042f, -0.065f}, {0.056f, 0.056f, 0.040f}, CUFF,
                  rotationY(0.36f) * rotationX(-0.36f));
    }

    model.sightHeight = 0.127f;
    model.muzzle = {0.0f, y0, 0.425f};
    model.ejectionPort = {0.0f, y0, -0.395f};
}

} // namespace milly
