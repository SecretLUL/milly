// Shared weapon builder & helpers for all weapons under client/weapons/.
// Includes relative "LEGO docking" (PartBox + above/below/inFrontOf/behind/leftOf/rightOf),
// geometry helpers (arc, cone*, frustum*) and explicit flags for the 3D geometry checker.
#pragma once

#include "client/arm_colors.h"
#include "client/color.h"
#include "client/weapon_model.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace milly {

// Shared material color palette for weapon models.
inline constexpr unsigned int STEEL = 0x2F3338, DARK = 0x1E2024, POLYMER = 0x363A40, RUBBER = 0x191B1E;
// Hands and sleeves: fixed "marker" colors (= default skin). The first-person renderer swaps them
// for the character skin colors (client/arm_colors.h) — camo patterns and checkers only ever see these values.
inline constexpr unsigned int GLOVE = ARM_DEFAULT.glove, KNUCKLE = ARM_DEFAULT.knuckle,
                              SLEEVE = ARM_DEFAULT.sleeve, CUFF = ARM_DEFAULT.cuff;
inline constexpr unsigned int GLASS = 0x1E3A4A;
inline constexpr unsigned int BOLT_METAL = 0x8A9098; // bare machined steel (bolt, chamber)
inline constexpr unsigned int PIN = 0x6F757E;        // bare screws, pins, clamps
inline constexpr unsigned int BRONZE = 0x826842, BLACK = 0x0C0D0F, YELLOW = 0xD9A441;

// Standard overlap (1 mm) when LEGO docking, ensuring zero air gaps.
inline constexpr float DOCK_OVERLAP = 0.001f;

// darken(...) is in client/color.h (for camoed base colors always use WeaponBuilder::tone(...)).

// Transforms a point from assault rifle space (fromM4) to a target weapon space (to),
// with uniform scale and rotation around that point.
inline Mat4 offsetBox(Vec3 fromM4, Vec3 to, float scale = 1.0f, const Mat4& rot = Mat4{}) {
    return translation(to) * rot * scaling({scale, scale, scale}) * translation(-fromM4);
}

// Rigid magazine reload transform: rocks magazine around `pivot` by `magTilt` (radians) and translates by `offset`.
inline Mat4 magReloadTransform(Vec3 pivot, Vec3 offset, float magTilt) {
    return translation(pivot + offset) * rotationX(magTilt) * translation(-pivot);
}

// Smoothly blends a hand across its rest position and up to three reload targets (mag, aux, charge)
// without detouring back to rest when transitioning directly between two reload phases.
inline Vec3 blendReloadHand(Vec3 rest, Vec3 magTarget, float wMag, Vec3 auxTarget, float wAux,
                            Vec3 chargeTarget, float wCharge) {
    wMag = std::max(wMag, 0.0f);
    wAux = std::max(wAux, 0.0f);
    wCharge = std::max(wCharge, 0.0f);
    const float sum = wMag + wAux + wCharge;
    if (sum <= 1.0e-5f) return rest;
    if (sum >= 1.0f) {
        const float inv = 1.0f / sum;
        return magTarget * (wMag * inv) + auxTarget * (wAux * inv) + chargeTarget * (wCharge * inv);
    }
    return rest * (1.0f - sum) + magTarget * wMag + auxTarget * wAux + chargeTarget * wCharge;
}

// Assault rifle mount points: shared attachments sit here.
inline constexpr Vec3 M4_OPTIC{0.0f, 0.049f, -0.01f};     // top of rail, center of optic
inline constexpr Vec3 M4_UNDERBARREL{0.0f, -0.024f, 0.24f}; // bottom of handguard
inline constexpr Vec3 M4_SIDE{-0.038f, 0.012f, 0.30f};    // left side rail
inline constexpr Vec3 M4_STOCK{0.0f, -0.004f, -0.12f};    // rear end of receiver
inline constexpr Vec3 M4_GRIP{0.0f, -0.078f, -0.075f};    // pistol grip
inline constexpr Vec3 M4_TRIGGER{0.0f, -0.050f, -0.022f}; // trigger
inline constexpr Vec3 M4_MAGAZINE{0.0f, -0.060f, 0.040f}; // magazine well
inline constexpr Vec3 M4_AMMO_TAG{-0.0245f, 0.014f, 0.070f}; // ammo tag on left receiver
inline constexpr Vec3 M4_CHARM{-0.0215f, 0.004f, -0.112f}; // left-wall charm mount on rear receiver

// Shared view of equipped attachments for weapon builders.
struct EquippedParts {
    const AttachmentValues* slot[SLOT_COUNT] = {};
    const std::string& model(Slot s) const {
        static const std::string EMPTY;
        const AttachmentValues* a = slot[static_cast<int>(s)];
        return a ? a->model : EMPTY;
    }
    unsigned int colorOf(Slot s, unsigned int fallback) const {
        const AttachmentValues* a = slot[static_cast<int>(s)];
        return (a && a->hasColor) ? a->color : fallback;
    }
    bool has(Slot s) const { return slot[static_cast<int>(s)] != nullptr; }
    CamoPattern pattern() const {
        const AttachmentValues* a = slot[static_cast<int>(Slot::Cosmetic)];
        return a ? a->pattern : CamoPattern::None;
    }
};

// Axis-aligned bounding box in the current WeaponBuilder space (before `base`).
// Every built part returns its PartBox so subsequent parts can LEGO-dock directly onto it.
struct PartBox {
    Vec3 min{0.0f, 0.0f, 0.0f};
    Vec3 max{0.0f, 0.0f, 0.0f};

    Vec3 center() const { return (min + max) * 0.5f; }
    Vec3 size() const { return max - min; }
    float left() const { return min.x; }
    float right() const { return max.x; }
    float bottom() const { return min.y; }
    float top() const { return max.y; }
    float back() const { return min.z; }
    float front() const { return max.z; }
    float width() const { return max.x - min.x; }
    float height() const { return max.y - min.y; }
    float length() const { return max.z - min.z; }

    PartBox merged(const PartBox& o) const {
        return {
            {std::min(min.x, o.min.x), std::min(min.y, o.min.y), std::min(min.z, o.min.z)},
            {std::max(max.x, o.max.x), std::max(max.y, o.max.y), std::max(max.z, o.max.z)},
        };
    }
};

// Computes the local AABB of the unit shape [-0.5 .. +0.5]^3 transformed by `transform`.
PartBox computePartBox(const Mat4& transform);

// Builds parts into the model. `base` transforms everything that follows, placing
// parts authored for the assault rifle onto the mount points of other weapons (M4).
struct WeaponBuilder {
    WeaponModel& model;
    Mat4 base{};
    bool identity = true; // base is identity (assault rifle): fast-path without extra transform
    // Camo pattern (M4b): parts in these colors (including darkened accent tones via tone()) receive the pattern.
    InstanceKind camoKind = InstanceKind::Normal;
    unsigned int camoColor[16] = {};
    int camoColorCount = 0;
    // Last built box (in current local space) & active checker flags.
    PartBox lastBox{};
    std::uint8_t activeFlags = PART_DEFAULT;
    // Weapon-specific base palette that darkened skin accent tones must not collide with
    // (e.g. RPG with its own palette). nullptr = shared palette above.
    const unsigned int* customPalette = nullptr;
    int customPaletteCount = 0;

    // RAII scope for explicit checker flags (e.g. intentionally floating parts while reloading).
    struct FlagScope {
        WeaponBuilder& b;
        std::uint8_t prev;
        FlagScope(WeaponBuilder& builder, std::uint8_t flag) : b(builder), prev(builder.activeFlags) {
            b.activeFlags = static_cast<std::uint8_t>(prev | flag);
        }
        ~FlagScope() { b.activeFlags = prev; }
        FlagScope(const FlagScope&) = delete;
        FlagScope& operator=(const FlagScope&) = delete;
    };

    FlagScope floating() { return FlagScope{*this, PART_ALLOW_FLOAT}; }
    FlagScope withFlags(std::uint8_t flag) { return FlagScope{*this, flag}; }

    bool isCamoed() const { return camoKind != InstanceKind::Normal; }
    bool isCamoColor(unsigned int color) const {
        for (int i = 0; i < camoColorCount; ++i) {
            if (camoColor[i] == color) return true;
        }
        return false;
    }

    // Darkens a color. If the source color is itself camoed, the accent tone stays camoed too
    // (otherwise e.g. feed covers, stock struts, grip panels or grip rings would stay flat in
    // the base accent color under "Streak Energy" instead of glowing reactively).
    unsigned int tone(unsigned int color, float factor) {
        const unsigned int out = darken(color, factor);
        if (camoKind == InstanceKind::Normal || !isCamoColor(color)) return out;
        // Extended shader skins (21+) ignore fragColor; camoColor[1] avoids any color collision.
        if (static_cast<int>(camoKind) >= 21) return camoColor[1];
        const bool collision =
            customPalette ? std::find(customPalette, customPalette + customPaletteCount, out) != customPalette + customPaletteCount
                          : (out == STEEL || out == DARK || out == POLYMER || out == RUBBER || out == BLACK ||
                             out == GLOVE || out == KNUCKLE || out == SLEEVE || out == CUFF ||
                             out == BOLT_METAL || out == PIN);
        if (collision) return camoColor[1];
        if (!isCamoColor(out) && camoColorCount < 16) camoColor[camoColorCount++] = out;
        return out;
    }

    PartBox part(Vec3 center, Vec3 size, unsigned int color, const Mat4& rot = Mat4{},
                 InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Box) {
        const Mat4 transform = translation(center) * rot * scaling(size);
        const bool camoable =
            kind == InstanceKind::Normal || kind == InstanceKind::WeaponSteel || kind == InstanceKind::WeaponPolymer;
        if (camoable && camoKind != InstanceKind::Normal && isCamoColor(color)) {
            kind = camoKind;
        }
        model.parts.push_back({identity ? transform : base * transform, color, kind, shape, activeFlags});
        lastBox = computePartBox(transform);
        return lastBox;
    }

    PartBox steel(Vec3 center, Vec3 size, unsigned int color, const Mat4& rot = Mat4{}, Shape shape = Shape::Bevel) {
        return part(center, size, color, rot, InstanceKind::WeaponSteel, shape);
    }
    PartBox polymer(Vec3 center, Vec3 size, unsigned int color, const Mat4& rot = Mat4{}, Shape shape = Shape::Bevel) {
        return part(center, size, color, rot, InstanceKind::WeaponPolymer, shape);
    }
    PartBox bare(Vec3 center, Vec3 size, unsigned int color = BOLT_METAL, const Mat4& rot = Mat4{},
                 Shape shape = Shape::Bevel) {
        return part(center, size, color, rot, InstanceKind::WeaponBare, shape);
    }
    PartBox wedge(Vec3 center, Vec3 size, unsigned int color, const Mat4& rot = Mat4{},
                  InstanceKind kind = InstanceKind::WeaponSteel) {
        return part(center, size, color, rot, kind, Shape::Wedge);
    }

    // Round cylinder along Z axis (barrels, suppressors, scopes, flashlights).
    PartBox cylinderZ(Vec3 center, float diameter, float length, unsigned int color,
                      InstanceKind kind = InstanceKind::WeaponSteel) {
        return part(center, {diameter, length, diameter}, color, rotationX(0.5f * PI), kind, Shape::Cylinder);
    }
    // Round cylinder along X axis (drum magazines, windage turrets, pins).
    PartBox cylinderX(Vec3 center, float diameter, float length, unsigned int color,
                      InstanceKind kind = InstanceKind::WeaponSteel) {
        return part(center, {diameter, length, diameter}, color, rotationZ(0.5f * PI), kind, Shape::Cylinder);
    }
    // Round cylinder along Y axis (elevation turret, vertical grip, upright shells).
    PartBox cylinderY(Vec3 center, float diameter, float height, unsigned int color,
                      InstanceKind kind = InstanceKind::WeaponSteel) {
        return part(center, {diameter, height, diameter}, color, Mat4{}, kind, Shape::Cylinder);
    }

    // Closed cone along Z / Y / X (tip defaults to +Z / +Y / +X).
    PartBox coneZ(Vec3 center, float diameter, float length, unsigned int color, bool tipBackward = false,
                  InstanceKind kind = InstanceKind::WeaponSteel) {
        const Mat4 rot = rotationX(tipBackward ? -0.5f * PI : 0.5f * PI);
        return part(center, {diameter, length, diameter}, color, rot, kind, Shape::Cone);
    }
    PartBox coneY(Vec3 center, float diameter, float height, unsigned int color, bool tipDown = false,
                  InstanceKind kind = InstanceKind::WeaponSteel) {
        const Mat4 rot = tipDown ? rotationX(PI) : Mat4{};
        return part(center, {diameter, height, diameter}, color, rot, kind, Shape::Cone);
    }
    PartBox coneX(Vec3 center, float diameter, float length, unsigned int color, bool tipLeft = false,
                  InstanceKind kind = InstanceKind::WeaponSteel) {
        const Mat4 rot = rotationZ(tipLeft ? 0.5f * PI : -0.5f * PI);
        return part(center, {diameter, length, diameter}, color, rot, kind, Shape::Cone);
    }

    // Conical transition / frustum with arbitrary end diameters (uses Shape::Cone / Shape::Frustum).
    PartBox frustumZ(Vec3 center, float dBack, float dFront, float length, unsigned int color,
                     InstanceKind kind = InstanceKind::WeaponSteel);
    PartBox frustumY(Vec3 center, float dBottom, float dTop, float height, unsigned int color,
                     InstanceKind kind = InstanceKind::WeaponSteel);
    PartBox frustumX(Vec3 center, float dLeft, float dRight, float length, unsigned int color,
                     InstanceKind kind = InstanceKind::WeaponSteel);

    // Round tube from a to e (both with same x), e.g. angled stock tubes: ends sit exactly at a and e.
    PartBox tube(Vec3 a, Vec3 e, float diameter, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel) {
        const float dy = e.y - a.y, dz = e.z - a.z;
        const float l = std::sqrt(dy * dy + dz * dz);
        return part((a + e) * 0.5f, {diameter, l, diameter}, color,
                    rotationX(std::atan2(-dy, dz)) * rotationX(0.5f * PI), kind, Shape::Cylinder);
    }
    // Flat strut from a to e (both with same x): width across (x), thickness perpendicular to strut.
    PartBox strut(Vec3 a, Vec3 e, float width, float thickness, unsigned int color,
                  InstanceKind kind = InstanceKind::WeaponSteel) {
        const float dy = e.y - a.y, dz = e.z - a.z;
        return part((a + e) * 0.5f, {width, thickness, std::sqrt(dy * dy + dz * dz)}, color,
                    rotationX(std::atan2(-dy, dz)), kind, Shape::Bevel);
    }

    // Quadratic Bézier curve in 3D (e.g. curved magazines, trigger guards, grip arcs, crossbow limbs).
    // Connects all segments with 1.5 mm overlap and automatically avoids coplanar side Z-fighting.
    PartBox arc(Vec3 start, Vec3 control, Vec3 end, float width, float thickness, int segments, unsigned int color,
                InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel);

    // --- LEGO docking (default: 1 mm overlap against air gaps) ---
    PartBox above(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                  InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                  float overlap = DOCK_OVERLAP) {
        const Vec3 m = anchor.center();
        return part({m.x + offset.x, anchor.top() + 0.5f * size.y - overlap + offset.y, m.z + offset.z},
                    size, color, Mat4{}, kind, shape);
    }
    PartBox onTop(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                  InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                  float overlap = DOCK_OVERLAP) {
        return above(anchor, size, color, offset, kind, shape, overlap);
    }
    PartBox below(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                  InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                  float overlap = DOCK_OVERLAP) {
        const Vec3 m = anchor.center();
        return part({m.x + offset.x, anchor.bottom() - 0.5f * size.y + overlap + offset.y, m.z + offset.z},
                    size, color, Mat4{}, kind, shape);
    }
    PartBox onBottom(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                     InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                     float overlap = DOCK_OVERLAP) {
        return below(anchor, size, color, offset, kind, shape, overlap);
    }
    PartBox inFrontOf(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                      InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                      float overlap = DOCK_OVERLAP) {
        const Vec3 m = anchor.center();
        return part({m.x + offset.x, m.y + offset.y, anchor.front() + 0.5f * size.z - overlap + offset.z},
                    size, color, Mat4{}, kind, shape);
    }
    PartBox behind(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                   InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                   float overlap = DOCK_OVERLAP) {
        const Vec3 m = anchor.center();
        return part({m.x + offset.x, m.y + offset.y, anchor.back() - 0.5f * size.z + overlap + offset.z},
                    size, color, Mat4{}, kind, shape);
    }
    PartBox leftOf(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                   InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                   float overlap = DOCK_OVERLAP) {
        const Vec3 m = anchor.center();
        return part({anchor.left() - 0.5f * size.x + overlap + offset.x, m.y + offset.y, m.z + offset.z},
                    size, color, Mat4{}, kind, shape);
    }
    PartBox rightOf(const PartBox& anchor, Vec3 size, unsigned int color, Vec3 offset = {},
                    InstanceKind kind = InstanceKind::WeaponSteel, Shape shape = Shape::Bevel,
                    float overlap = DOCK_OVERLAP) {
        const Vec3 m = anchor.center();
        return part({anchor.right() + 0.5f * size.x - overlap + offset.x, m.y + offset.y, m.z + offset.z},
                    size, color, Mat4{}, kind, shape);
    }
    PartBox tubeInFrontOf(const PartBox& anchor, float diameter, float length, unsigned int color, Vec3 offset = {},
                          InstanceKind kind = InstanceKind::WeaponSteel, float overlap = DOCK_OVERLAP) {
        const Vec3 m = anchor.center();
        return cylinderZ({m.x + offset.x, m.y + offset.y, anchor.front() + 0.5f * length - overlap + offset.z},
                         diameter, length, color, kind);
    }

    // Parts in these colors receive the camo pattern.
    void applyCamo(unsigned int light, unsigned int dark, CamoPattern pattern) {
        camoColor[0] = light;
        camoColor[1] = dark;
        camoColorCount = 2;
        camoKind = camoPatternToInstanceKind(pattern);
    }
    PartBox raw(const Mat4& transform, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel,
                Shape shape = Shape::Box) {
        model.parts.push_back({identity ? transform : base * transform, color, kind, shape, activeFlags});
        lastBox = computePartBox(transform);
        return lastBox;
    }
    Vec3 point(Vec3 p) const { return identity ? p : transformPoint(base, p); }
    void setBasis(const Mat4& m) {
        base = m;
        identity = false;
    }
    void resetBasis() {
        base = Mat4{};
        identity = true;
    }
};

// Accent color for trigger attachments (0 = stock trigger).
inline unsigned int triggerAccentColor(const std::string& trigger) {
    if (trigger == "match_trigger") return 0xC43A2Eu;     // anodized red
    if (trigger == "precision_trigger") return 0xB8C4D0u; // brushed titanium-silver
    if (trigger == "hair_trigger") return 0xE2A62Eu;      // competition gold-amber
    return 0u;
}

// Shared part helpers (client/weapons/common.cpp).
void drawRailNotches(WeaponBuilder& b, float y, float zStart, float zEnd, float width);
float drawMuzzle(WeaponBuilder& b, const std::string& muzzle, float barrelEnd);
void drawStock(WeaponBuilder& b, const std::string& stock, unsigned int polymerColor);
void drawGrip(WeaponBuilder& b, const std::string& grip, unsigned int polymerColor);
void drawTrigger(WeaponBuilder& b, const std::string& trigger, bool fullAutoSelector = false);
float drawOptic(WeaponBuilder& b, const std::string& optic);
float drawMagazine(WeaponBuilder& b, const std::string& magazine, Vec3 offset);
void drawAmmoTag(WeaponBuilder& b, unsigned int color);
Vec3 drawUnderbarrel(WeaponBuilder& b, WeaponModel& model, const std::string& underbarrel, float bipodRatio,
                     unsigned int polymerColor);
Vec3 drawSideRail(WeaponBuilder& b, const std::string& side);
void drawCharmAt(WeaponBuilder& b, Vec3 wallMount, const std::string& model, unsigned int color,
                 float swing, float tilt, float scale = 1.0f);
void drawCharm(WeaponBuilder& b, const std::string& model, unsigned int color, float swing, float tilt);
void drawPlayerForearm(WeaponBuilder& b, Vec3 center, const Mat4& rot, float length, float thickness, bool left);
void drawLongGunHands(WeaponBuilder& b, Vec3 rightHand, Vec3 leftHand);

// Individual weapon models & slot anchors (1 file per weapon under client/weapons/).
void buildAssaultRifle(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorAssaultRifle(Slot slot);

void buildSmg(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorSmg(Slot slot);

void buildShotgun(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorShotgun(Slot slot);

void buildPistol(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorPistol(Slot slot);

void buildSniper(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorSniper(Slot slot);

void buildLmg(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorLmg(Slot slot);

void buildGrenadeLauncher(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorGrenadeLauncher(Slot slot);

void buildDmr(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorDmr(Slot slot);

void buildAssaultRifleSilenced(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorAssaultRifleSilenced(Slot slot);

void buildDeagle(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorDeagle(Slot slot);

void buildRevolver(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorRevolver(Slot slot);

void buildAa12(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorAa12(Slot slot);

void buildP90(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorP90(Slot slot);

void buildVector(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorVector(Slot slot);

void buildCrossbow(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorCrossbow(Slot slot);

void buildFlamethrower(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorFlamethrower(Slot slot);

void buildScarH(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorScarH(Slot slot);

void buildBrowning725(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorBrowning725(Slot slot);

void buildKar98k(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorKar98k(Slot slot);

void buildMk14Ebr(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorMk14Ebr(Slot slot);

void buildFnFal(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorFnFal(Slot slot);

void buildBarrettM82(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorBarrettM82(Slot slot);

void buildPkpPecheneg(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorPkpPecheneg(Slot slot);

void buildMg4(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model);
Vec3 slotAnchorMg4(Slot slot);

} // namespace milly
