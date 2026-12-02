// Player Profile: third-person player figure - skin (colors of body parts and gear)
// and accessories (head, face, back). Used by co-op teammates in-game, lobby figures,
// and the profile page preview. Enemies are still drawn by scene_frame_figures.cpp.
//
// Hitboxes come from the core simulation (core/figures.cpp) and are never altered here:
// hats, ears, and capes are purely cosmetic.
#include "client/scene_frame.h"

#include "client/color.h"
#include "client/scene_frame_internal.h"
#include "core/progress.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

namespace {

// Colors of the default "Special Unit" skin, in palette order from progress.toml:
// helmet, chest, hip, upper arm, forearm, thigh, shin, vest, pouches, backpack, gear.
constexpr unsigned int DEFAULT_PALETTE[11] = {0x1E3D5C, 0x284B6E, 0x222B36, 0x314254, 0x3A4E62, 0x25303C,
                                                                    0x1E2630, 0x5D4530, 0x463424, 0x3C352B, 0x1D1E21};
constexpr unsigned int SKIN_TONE = 0xC99B77, SOLE = 0x14171A;

unsigned int baseColor(const PlayerVisuals& o, BodyPartKind kind) {
    switch (kind) {
    case BodyPartKind::Head: return SKIN_TONE;
    case BodyPartKind::Helmet: return o.palette[0];
    case BodyPartKind::Chest: return o.palette[1];
    case BodyPartKind::Hips: return o.palette[2];
    case BodyPartKind::UpperArmLeft:
    case BodyPartKind::UpperArmRight: return o.palette[3];
    case BodyPartKind::LowerArmLeft:
    case BodyPartKind::LowerArmRight: return o.palette[4];
    case BodyPartKind::ThighLeft:
    case BodyPartKind::ThighRight: return o.palette[5];
    case BodyPartKind::ShinLeft:
    case BodyPartKind::ShinRight: return o.palette[6];
    case BodyPartKind::FootLeft:
    case BodyPartKind::FootRight: return SOLE;
    case BodyPartKind::Weapon: return 0x141618;
    }
    return o.palette[1];
}

// Transform of a body part without its scale: a frame in meters centered on the part
// (x = figure's left, y = up, z = forward). Accessories attach to this.
Mat4 frameOf(const Mat4& transform) {
    const Vec3 sx{transform.m[0], transform.m[1], transform.m[2]};
    const Vec3 sy{transform.m[4], transform.m[5], transform.m[6]};
    const Vec3 sz{transform.m[8], transform.m[9], transform.m[10]};
    return transform * scaling({1.0f / std::max(length(sx), 1.0e-4f), 1.0f / std::max(length(sy), 1.0e-4f),
                                1.0f / std::max(length(sz), 1.0e-4f)});
}

// Small builder for accessories: parts in meters in a body part's frame.
struct AttachmentBuilder {
    std::vector<Instance>& world;
    std::vector<Instance>& emissive;
    Mat4 frame;
    void part(Vec3 pos, Vec3 size, unsigned int color, Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(frame * translation(pos) * scaling(size), color, InstanceKind::Warm, shape));
    }
    void rotated(Vec3 pos, const Mat4& rot, Vec3 size, unsigned int color, Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(frame * translation(pos) * rot * scaling(size), color, InstanceKind::Warm, shape));
    }
    void glass(Vec3 pos, Vec3 size, unsigned int color) {
        world.push_back(makeInstance(frame * translation(pos) * scaling(size), color, InstanceKind::Glass, Shape::Bevel));
    }
    void tinted(Vec3 pos, Vec3 size, unsigned int color, Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(frame * translation(pos) * scaling(size), color, InstanceKind::WeaponSteel, shape));
    }
    void metal(Vec3 pos, Vec3 size, unsigned int color, Shape shape = Shape::Box) {
        world.push_back(makeInstance(frame * translation(pos) * scaling(size), color, InstanceKind::WeaponBare, shape));
    }
    void light(Vec3 pos, const Mat4& rot, Vec3 size, unsigned int color, Shape shape = Shape::Box) {
        emissive.push_back(makeInstance(frame * translation(pos) * rot * scaling(size), color, InstanceKind::Emissive, shape));
    }
};

const Mat4 NO_ROTATION = rotationY(0.0f);

// --- Head: frame is at the center of the head (20 x 22 x 21 cm). `top` is the height where items sit:
// on top of the helmet (14.5 cm above head center) or, if the hat replaces the helmet, on the head (11 cm).
void buildHeadAccessory(AttachmentBuilder& a, const std::string& id, unsigned int color, float top, float time) {
    if (id == "head_bear_ears") {
        for (const float side : {-1.0f, 1.0f}) {
            a.rotated({0.088f * side, top + 0.030f, 0.0f}, rotationX(0.5f * PI), {0.085f, 0.034f, 0.085f}, color, Shape::Cylinder);
            a.rotated({0.088f * side, top + 0.030f, 0.014f}, rotationX(0.5f * PI), {0.048f, 0.012f, 0.048f},
                      brighten(color, 0.55f), Shape::Cylinder);
        }
    } else if (id == "head_baseball_cap") {
        a.part({0.0f, top + 0.020f, -0.004f}, {0.218f, 0.085f, 0.228f}, color);
        a.part({0.0f, top + 0.066f, -0.004f}, {0.030f, 0.014f, 0.030f}, brighten(color, 0.35f), Shape::Cylinder);
        a.rotated({0.0f, top - 0.012f, 0.158f}, rotationX(0.10f), {0.176f, 0.014f, 0.110f}, darken(color, 0.72f));
        a.part({0.0f, top + 0.016f, 0.112f}, {0.090f, 0.050f, 0.008f}, 0xF2F4F7);
    } else if (id == "head_party_hat") {
        a.part({0.0f, top + 0.105f, 0.0f}, {0.150f, 0.210f, 0.150f}, color, Shape::Cone);
        a.part({0.0f, top + 0.014f, 0.0f}, {0.160f, 0.028f, 0.160f}, 0xFFD75A, Shape::Cylinder);
        a.part({0.0f, top + 0.092f, 0.0f}, {0.094f, 0.020f, 0.094f}, 0x5FE0D0, Shape::Cylinder);
        a.part({0.0f, top + 0.222f, 0.0f}, {0.040f, 0.040f, 0.040f}, 0xF2F4F7);
    } else if (id == "head_cowboy_hat") {
        const unsigned int dark = darken(color, 0.62f);
        a.part({0.0f, top + 0.004f, 0.0f}, {0.400f, 0.016f, 0.400f}, color, Shape::Cylinder);
        a.rotated({0.192f, top + 0.020f, 0.0f}, rotationZ(0.55f), {0.060f, 0.014f, 0.300f}, color);
        a.rotated({-0.192f, top + 0.020f, 0.0f}, rotationZ(-0.55f), {0.060f, 0.014f, 0.300f}, color);
        a.part({0.0f, top + 0.066f, 0.0f}, {0.216f, 0.120f, 0.226f}, color, Shape::Frustum);
        a.part({0.0f, top + 0.024f, 0.0f}, {0.222f, 0.026f, 0.232f}, dark, Shape::Cylinder);
        a.part({0.0f, top + 0.024f, 0.112f}, {0.030f, 0.030f, 0.010f}, 0xE8B93A);
    } else if (id == "head_devil_horns") {
        for (const float side : {-1.0f, 1.0f}) {
            a.rotated({0.072f * side, top + 0.030f, 0.030f}, rotationZ(-0.35f * side), {0.046f, 0.070f, 0.046f}, color,
                      Shape::Frustum);
            a.rotated({0.094f * side, top + 0.082f, 0.030f}, rotationZ(-0.75f * side), {0.026f, 0.064f, 0.026f},
                      brighten(color, 0.18f), Shape::Cone);
        }
    } else if (id == "head_halo") {
        const float height = top + 0.105f + 0.008f * std::sin(1.7f * time);
        for (int i = 0; i < 12; ++i) {
            const float w = 0.5236f * static_cast<float>(i) + 0.4f * time;
            a.light({0.105f * std::sin(w), height, 0.105f * std::cos(w)}, rotationY(w), {0.058f, 0.016f, 0.020f}, color);
        }
    } else if (id == "head_crown") {
        a.part({0.0f, top + 0.022f, 0.0f}, {0.215f, 0.044f, 0.215f}, color, Shape::Cylinder);
        for (int i = 0; i < 6; ++i) {
            const float w = 1.0472f * static_cast<float>(i);
            const Vec3 pos{0.094f * std::sin(w), top + 0.070f, 0.094f * std::cos(w)};
            a.rotated(pos, rotationY(w), {0.040f, 0.056f, 0.016f}, brighten(color, 0.12f), Shape::Cone);
            a.rotated({0.104f * std::sin(w), top + 0.022f, 0.104f * std::cos(w)}, rotationY(w), {0.020f, 0.020f, 0.012f},
                      i % 2 == 0 ? 0xD0261E : 0x2E7BD6);
        }
    }
}

// --- Face: front of head (front face is at z = +10.5 cm; helmet rim is at y = +3.0 cm).
void buildFaceAccessory(AttachmentBuilder& a, const std::string& id, unsigned int color) {
    if (id == "face_sunglasses") {
        // Eyeglasses ("Glasses" / "Brille"; catalog ID kept as face_sunglasses for save/network compatibility).
        // Positioned at lowered eye height (top edge +2.15 cm, cleanly below the +3.0 cm helmet rim).
        constexpr unsigned int FRAME = 0x1C2026;
        for (const float side : {-1.0f, 1.0f}) {
            a.glass({0.049f * side, -0.002f, 0.111f}, {0.070f, 0.036f, 0.010f}, color);
            a.part({0.049f * side, 0.0185f, 0.112f}, {0.080f, 0.006f, 0.013f}, FRAME, Shape::Box);
            a.part({0.049f * side, -0.0225f, 0.112f}, {0.080f, 0.006f, 0.013f}, FRAME, Shape::Box);
            a.part({0.0865f * side, -0.002f, 0.112f}, {0.006f, 0.046f, 0.013f}, FRAME, Shape::Box);
            a.part({0.0115f * side, -0.002f, 0.112f}, {0.006f, 0.046f, 0.013f}, FRAME, Shape::Box);
            a.part({0.095f * side, 0.008f, 0.112f}, {0.014f, 0.007f, 0.012f}, FRAME, Shape::Box);
            a.part({0.103f * side, 0.008f, 0.052f}, {0.007f, 0.008f, 0.124f}, FRAME, Shape::Box);
        }
        a.part({0.0f, 0.006f, 0.112f}, {0.018f, 0.006f, 0.011f}, FRAME, Shape::Box);
    } else if (id == "face_shades") {
        // Real Sunglasses ("Sunglasses" / "Sonnenbrille"): bold matte-black Wayfarer frames,
        // dark smoked reflective lenses (WeaponSteel), and silver hinge rivets; top edge at +2.2 cm (< +3.0 cm helmet rim).
        constexpr unsigned int FRAME = 0x101216;
        constexpr unsigned int LENS = 0x05070B;
        constexpr unsigned int ACCENT = 0xD0D8E2;
        a.part({0.0f, 0.017f, 0.113f}, {0.198f, 0.010f, 0.016f}, FRAME, Shape::Bevel);
        for (const float side : {-1.0f, 1.0f}) {
            a.tinted({0.050f * side, -0.004f, 0.1135f}, {0.076f, 0.036f, 0.014f}, LENS, Shape::Bevel);
            a.part({0.049f * side, -0.023f, 0.113f}, {0.074f, 0.007f, 0.015f}, FRAME, Shape::Bevel);
            a.part({0.090f * side, -0.003f, 0.113f}, {0.011f, 0.043f, 0.015f}, FRAME, Shape::Bevel);
            a.part({0.011f * side, -0.004f, 0.113f}, {0.009f, 0.039f, 0.015f}, FRAME, Shape::Bevel);
            a.metal({0.091f * side, 0.014f, 0.1215f}, {0.011f, 0.0045f, 0.003f}, ACCENT, Shape::Box);
            a.part({0.103f * side, 0.009f, 0.053f}, {0.009f, 0.012f, 0.126f}, FRAME, Shape::Bevel);
            a.metal({0.108f * side, 0.009f, 0.104f}, {0.002f, 0.0045f, 0.014f}, ACCENT, Shape::Box);
        }
        a.part({0.0f, 0.007f, 0.113f}, {0.018f, 0.009f, 0.014f}, FRAME, Shape::Bevel);
    } else if (id == "face_mustache") {
        for (const float side : {-1.0f, 1.0f}) {
            a.rotated({0.030f * side, -0.046f, 0.110f}, rotationZ(-0.28f * side), {0.060f, 0.022f, 0.016f}, color);
            a.rotated({0.062f * side, -0.040f, 0.108f}, rotationZ(0.55f * side), {0.026f, 0.014f, 0.014f}, color);
        }
    } else if (id == "face_clown_nose") {
        a.part({0.0f, -0.012f, 0.124f}, {0.052f, 0.052f, 0.052f}, color);
        a.part({0.012f, 0.004f, 0.148f}, {0.012f, 0.012f, 0.006f}, 0xFFFFFF, Shape::Box);
    }
}

// --- Back: on chest (40 x 48 x 23 cm; back face is at z = -11.5 cm). Replaces the radio backpack.
void buildBackAccessory(AttachmentBuilder& a, const std::string& id, unsigned int color, float time) {
    if (id == "back_cape") {
        const float flutter = 0.035f * std::sin(1.3f * time);
        a.part({0.0f, 0.215f, -0.060f}, {0.440f, 0.050f, 0.200f}, darken(color, 0.80f));
        a.rotated({0.0f, -0.050f, -0.150f}, rotationX(0.10f + flutter), {0.400f, 0.520f, 0.020f}, color);
        a.rotated({0.0f, -0.500f, -0.215f + 0.3f * flutter}, rotationX(0.20f + 1.6f * flutter), {0.430f, 0.420f, 0.018f}, color);
        a.part({0.0f, 0.205f, 0.062f}, {0.050f, 0.050f, 0.012f}, 0xE8B93A, Shape::Cylinder);
    } else if (id == "back_teddy") {
        const unsigned int light = brighten(color, 0.42f);
        a.part({0.0f, -0.020f, -0.180f}, {0.200f, 0.230f, 0.130f}, color);
        a.part({0.0f, -0.030f, -0.250f}, {0.110f, 0.120f, 0.020f}, light);
        a.part({0.0f, 0.170f, -0.185f}, {0.160f, 0.150f, 0.140f}, color);
        a.part({0.0f, 0.150f, -0.262f}, {0.070f, 0.055f, 0.030f}, light);
        a.part({0.0f, 0.162f, -0.280f}, {0.022f, 0.018f, 0.010f}, 0x15110D, Shape::Box);
        for (const float side : {-1.0f, 1.0f}) {
            a.rotated({0.062f * side, 0.250f, -0.185f}, rotationX(0.5f * PI), {0.062f, 0.030f, 0.062f}, color, Shape::Cylinder);
            a.part({0.034f * side, 0.196f, -0.258f}, {0.016f, 0.016f, 0.008f}, 0x15110D, Shape::Box);
            a.part({0.118f * side, 0.010f, -0.190f}, {0.060f, 0.150f, 0.070f}, color);
            a.part({0.060f * side, -0.160f, -0.200f}, {0.074f, 0.090f, 0.090f}, color);
            a.part({0.110f * side, 0.060f, 0.0f}, {0.036f, 0.400f, 0.250f}, 0x2A2622, Shape::Box);
        }
    }
}

// --- Female figure (figure = "female" in skin): purely visual. Body parts are drawn slimmer around their own
// center; positions and hitboxes (core/figures.cpp) stay unchanged. Head and helmet stay the same size so every
// accessory continues to fit.
Vec3 femaleScale(BodyPartKind kind) {
    switch (kind) {
    case BodyPartKind::Chest: return {0.97f, 1.0f, 0.92f};
    case BodyPartKind::UpperArmLeft:
    case BodyPartKind::UpperArmRight:
    case BodyPartKind::LowerArmLeft:
    case BodyPartKind::LowerArmRight: return {0.86f, 1.0f, 0.86f};
    case BodyPartKind::ThighLeft:
    case BodyPartKind::ThighRight: return {0.92f, 1.0f, 0.92f};
    case BodyPartKind::ShinLeft:
    case BodyPartKind::ShinRight:
    case BodyPartKind::FootLeft:
    case BodyPartKind::FootRight: return {0.88f, 1.0f, 0.90f};
    default: return {1.0f, 1.0f, 1.0f};
    }
}

// Hair within the head frame (20 x 22 x 21 cm): back and sides down to the chin, plus a short high ponytail.
// Everything stays below the helmet rim (3 cm above head center) and below the headband (from 5.3 cm), so helmets,
// hats, and the friend band remain unchanged and visible.
void buildHair(AttachmentBuilder& a, unsigned int hair, unsigned int hairTie) {
    const unsigned int dark = darken(hair, 0.84f);
    a.part({0.0f, -0.040f, -0.106f}, {0.212f, 0.176f, 0.032f}, hair);
    for (const float side : {-1.0f, 1.0f}) {
        a.part({0.104f * side, -0.040f, -0.034f}, {0.028f, 0.176f, 0.124f}, hair);
        a.part({0.104f * side, -0.022f, 0.050f}, {0.026f, 0.110f, 0.050f}, dark);
    }
    a.part({0.0f, 0.004f, -0.134f}, {0.058f, 0.050f, 0.034f}, hairTie);
    a.rotated({0.0f, -0.058f, -0.168f}, rotationX(0.42f), {0.072f, 0.140f, 0.054f}, hair);
    a.rotated({0.0f, -0.126f, -0.196f}, rotationX(0.20f), {0.052f, 0.050f, 0.040f}, dark);
}

} // namespace

PlayerVisuals playerVisualsFrom(const Values& values, const Appearance& appearance) {
    PlayerVisuals o;
    for (int i = 0; i < PlayerVisuals::COLORS; ++i) o.palette[i] = DEFAULT_PALETTE[i];
    if (const ProfileItemValues* skin = findProfileItem(values, appearance.skin); skin && skin->kind == ProfileKind::Skin) {
        for (std::size_t i = 0; i < skin->palette.size() && i < static_cast<std::size_t>(PlayerVisuals::COLORS); ++i) {
            o.palette[i] = skin->palette[i];
        }
        o.band = skin->stripe;
        o.female = skin->female;
        o.hair = skin->hair;
    }
    auto accessory = [&](const std::string& id, ProfileSlot slot, std::string* target, unsigned int* color) {
        const ProfileItemValues* p = findProfileItem(values, id);
        if (!p || p->kind != ProfileKind::Accessory || p->slot != slot) return;
        *target = id;
        *color = p->color;
        if (p->replacesHelmet) o.replacesHelmet = true;
    };
    accessory(appearance.head, ProfileSlot::Head, &o.head, &o.headColor);
    accessory(appearance.face, ProfileSlot::Face, &o.face, &o.faceColor);
    accessory(appearance.back, ProfileSlot::Back, &o.back, &o.backColor);
    return o;
}

ArmColors armColorsFrom(const Values& values, const Appearance& appearance) {
    constexpr std::size_t FOREARM = 4, GEAR = 10;
    constexpr float CUFF_DARKER = 0.6f; // same as default: cuff ~60% of sleeve brightness
    ArmColors f;
    const ProfileItemValues* skin = findProfileItem(values, appearance.skin);
    if (!skin || skin->kind != ProfileKind::Skin) return f;
    if (skin->palette.size() > FOREARM) {
        f.sleeve = skin->palette[FOREARM];
        f.cuff = darken(f.sleeve, CUFF_DARKER);
    }
    if (skin->palette.size() > GEAR) {
        f.glove = skin->palette[GEAR];
        f.knuckle = skin->palette[GEAR];
    }
    return f;
}

void addPlayerPart(std::vector<Instance>& world, std::vector<Instance>& emissive, const Mat4& transform, BodyPartKind kind,
                   const PlayerVisuals& appearance, bool downed, float time) {
    if (kind == BodyPartKind::Weapon) return;
    auto push = [&](const Mat4& m, unsigned int color, Shape shape = Shape::Bevel, bool glass = false) {
        world.push_back(makeInstance(m, color, glass ? InstanceKind::Glass : InstanceKind::Warm, shape));
    };
    const unsigned int mark = downed ? 0xFF6B4A : appearance.band;
    const unsigned int gear = appearance.palette[10];

    if (kind == BodyPartKind::Helmet && appearance.replacesHelmet) return;

    unsigned int c = baseColor(appearance, kind);
    if (downed && (kind == BodyPartKind::Helmet || kind == BodyPartKind::Chest)) c = blendColor(c, 0xD94032, 0.35f);
    const bool female = appearance.female;
    const Mat4 shaped = female ? transform * scaling(femaleScale(kind)) : transform;
    if (female && kind == BodyPartKind::Chest) {
        push(shaped * translation({0.0f, 0.15f, 0.0f}) * scaling({1.0f, 0.70f, 1.0f}), c);
        push(shaped * translation({0.0f, -0.32f, 0.0f}) * scaling({0.74f, 0.36f, 0.86f}), c);
    } else {
        push(shaped, c);
    }

    if (kind == BodyPartKind::Chest) {
        if (female) {
            push(shaped * translation({0.0f, 0.15f, 0.02f}) * scaling({1.08f, 0.64f, 1.16f}), appearance.palette[7]);
            for (int i = -1; i <= 1; ++i) {
                push(shaped * translation({0.24f * static_cast<float>(i), -0.03f, 0.58f}) * scaling({0.19f, 0.26f, 0.22f}),
                     appearance.palette[8]);
            }
            push(shaped * translation({0.0f, -0.44f, 0.0f}) * scaling({0.80f, 0.10f, 0.94f}), appearance.palette[10]);
        } else {
            push(shaped * translation({0.0f, 0.02f, 0.02f}) * scaling({1.08f, 0.88f, 1.16f}), appearance.palette[7]);
            for (int i = -1; i <= 1; ++i) {
                push(shaped * translation({0.25f * static_cast<float>(i), -0.10f, 0.58f}) * scaling({0.20f, 0.32f, 0.22f}),
                     appearance.palette[8]);
            }
        }
        if (appearance.back.empty()) {
            push(transform * translation({0.0f, 0.04f, -0.58f}) * scaling({0.66f, 0.66f, 0.34f}), appearance.palette[9]);
            push(transform * translation({0.26f, 0.46f, -0.62f}) * scaling({0.04f, 0.62f, 0.06f}), 0x1A1B1C, Shape::Cylinder);
        } else {
            AttachmentBuilder a{world, emissive, frameOf(transform)};
            buildBackAccessory(a, appearance.back, appearance.backColor, time);
        }
    } else if (kind == BodyPartKind::Helmet) {
        push(transform * translation({0.0f, 0.04f, 0.50f}) * scaling({0.30f, 0.46f, 0.16f}), 0x17191B);
        if (appearance.face.empty()) {
            // Visor top edge sits at -0.59 in helmet space (~1.0 cm below the -0.50 helmet rim) for clean clearance on all skins.
            push(transform * translation({0.0f, -0.78f, 0.46f}) * scaling({0.86f, 0.38f, 0.18f}), 0x1B2D3B, Shape::Bevel, true);
        }
        emissive.push_back(makeInstance(transform * translation({0.0f, -0.05f, 0.48f}) * scaling({0.84f, 0.26f, 0.18f}), mark,
                                        InstanceKind::Emissive, Shape::Bevel));
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        push(shaped * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.30f, 1.10f}), gear);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        push(shaped * translation({0.0f, 0.32f, 0.36f}) * scaling({0.98f, 0.28f, 0.45f}), gear);
        push(shaped * translation({0.0f, -0.34f, 0.0f}) * scaling({1.08f, 0.34f, 1.08f}), darken(gear, 0.90f));
    } else if (kind == BodyPartKind::Head) {
        AttachmentBuilder a{world, emissive, frameOf(transform)};
        if (female) buildHair(a, appearance.hair, appearance.palette[7]);
        if (appearance.replacesHelmet) {
            a.light({0.0f, 0.066f, 0.0f}, NO_ROTATION, {0.208f, 0.026f, 0.218f}, mark, Shape::Bevel);
        }
        if (!appearance.head.empty()) buildHeadAccessory(a, appearance.head, appearance.headColor, appearance.replacesHelmet ? 0.110f : 0.145f, time);
        if (!appearance.face.empty()) buildFaceAccessory(a, appearance.face, appearance.faceColor);
    }
}

bool buildAccessoryModel(const Values& values, const std::string& accessoryId, std::vector<Instance>& outInstances,
                         Vec3* outCenter) {
    outInstances.clear();
    const ProfileItemValues* p = findProfileItem(values, accessoryId);
    if (!p || p->kind != ProfileKind::Accessory) return false;

    AttachmentBuilder a{outInstances, outInstances, Mat4{}};
    switch (p->slot) {
    case ProfileSlot::Head: buildHeadAccessory(a, p->id, p->color, 0.0f, 0.0f); break;
    case ProfileSlot::Face: buildFaceAccessory(a, p->id, p->color); break;
    case ProfileSlot::Back: buildBackAccessory(a, p->id, p->color, 0.0f); break;
    }
    if (outInstances.empty()) return false;

    if (outCenter) {
        Vec3 bmin{1.0e9f, 1.0e9f, 1.0e9f};
        Vec3 bmax{-1.0e9f, -1.0e9f, -1.0e9f};
        for (const Instance& inst : outInstances) {
            Mat4 m;
            std::memcpy(m.m, inst.transform, sizeof(m.m));
            for (int cx = 0; cx < 2; ++cx) {
                for (int cy = 0; cy < 2; ++cy) {
                    for (int cz = 0; cz < 2; ++cz) {
                        const Vec3 pt = transformPoint(m, {cx ? 0.5f : -0.5f, cy ? 0.5f : -0.5f, cz ? 0.5f : -0.5f});
                        bmin.x = std::min(bmin.x, pt.x);
                        bmin.y = std::min(bmin.y, pt.y);
                        bmin.z = std::min(bmin.z, pt.z);
                        bmax.x = std::max(bmax.x, pt.x);
                        bmax.y = std::max(bmax.y, pt.y);
                        bmax.z = std::max(bmax.z, pt.z);
                    }
                }
            }
        }
        *outCenter = (bmin + bmax) * 0.5f;
    }
    return true;
}

} // namespace milly
