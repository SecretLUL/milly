// Scene frame: figures. Colors of enemies and teammates, hit reaction, poses, body parts and shield; plus
// figure weapons (enemy weapons, teammate weapons, combat knife, static weapon models) and the lobby figure.
#include "client/scene_frame.h"
#include "client/color.h"

#include "client/industrial_world.h"
#include "client/scene_extras.h"
#include "client/scene_frame_internal.h"
#include "client/weapon_model.h"
#include "core/figures.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace milly {

using namespace scene_internal;

namespace {

struct FigurePalette {
    unsigned int head;
    unsigned int helmet;
    unsigned int chest;
    unsigned int hip;
    unsigned int upperArm;
    unsigned int forearm;
    unsigned int thigh;
    unsigned int shin;
    unsigned int foot;
    unsigned int weapon;
};

// Order must match enum class EnemyType in core/game_state.h exactly.
static_assert(static_cast<int>(EnemyType::Soldier) == 0);
static_assert(static_cast<int>(EnemyType::Rusher) == 1);
static_assert(static_cast<int>(EnemyType::Armored) == 2);
static_assert(static_cast<int>(EnemyType::Juggernaut) == 3);
static_assert(static_cast<int>(EnemyType::Infiltrator) == 4);
static_assert(static_cast<int>(EnemyType::Grenadier) == 5);
static_assert(static_cast<int>(EnemyType::Sniper) == 6);
static_assert(static_cast<int>(EnemyType::Bomber) == 7);
static_assert(static_cast<int>(EnemyType::Shieldbearer) == 8);
static_assert(static_cast<int>(EnemyType::Pyro) == 9);
static_assert(static_cast<int>(EnemyType::Phantom) == 10);
static_assert(static_cast<int>(EnemyType::Technician) == 11);
static_assert(static_cast<int>(EnemyType::CommanderVex) == 12);
static_assert(static_cast<int>(EnemyType::K9) == 13);

constexpr std::array<FigurePalette, ENEMY_TYPE_COUNT> ENEMY_PALETTES = {{
    // 0: Soldier -- dark clothing with brown vest
    {0xC99B77, 0x26282A, 0x6B4F36, 0x2F3133, 0x3A3D40, 0x45484B, 0x33363A, 0x2B2E31, 0x17181A, 0x101011},
    // 1: Rusher -- lighter clothing, red bandana instead of helmet, light vest
    {0xC99B77, 0x9A2A22, 0x8A7350, 0x4A4E3A, 0x5A5F48, 0xC08F6C, 0x4A4E3A, 0x3F4232, 0x1D1D1B, 0x141414},
    // 2: Armored -- almost black, heavy plates, dark helmet with visor
    {0xB8906F, 0x1A1D22, 0x23282F, 0x1E2228, 0x2A3038, 0x30363E, 0x262B32, 0x2E333A, 0x121314, 0x0E0E0F},
    // 3: Juggernaut -- heaviest armored colossus in dark wrought-iron graphite
    {0xA88466, 0x22211F, 0x2B2A27, 0x232220, 0x302F2B, 0x282724, 0x2A2926, 0x242320, 0x131312, 0x121315},
    // 4: Infiltrator -- slim and black, face under balaclava
    {0x1A1D20, 0x121416, 0x1C2126, 0x16191C, 0x1F2429, 0x23292E, 0x191C20, 0x15181B, 0x0E0F10, 0x101011},
    // 5: Grenadier -- olive green
    {0xC99B77, 0x3D4A2C, 0x55623A, 0x3A4229, 0x4A5634, 0x556140, 0x3F4A2E, 0x353E27, 0x1B1C17, 0x141414},
    // 6: Sniper -- ghillie suit in moss and earth tones
    {0x6A6A45, 0x4B5230, 0x5A5C36, 0x4A4A2E, 0x646238, 0x55582F, 0x4E5030, 0x45462B, 0x232218, 0x2A2C1C},
    // 7: Bomber -- dark clothing, red headband, rolled-up sleeves
    {0xC99B77, 0x9E201A, 0x3A3732, 0x2F2C27, 0x45413A, 0xB88B68, 0x36342F, 0x2C2A26, 0x18191B, 0x141414},
    // 8: Shield -- dark tactical gear in slate blue/anthracite
    {0xC89C7A, 0x1A2028, 0x252D38, 0x1E252E, 0x2A323E, 0x222831, 0x242B34, 0x1B2027, 0x111316, 0x16181B},
    // 9: Pyro -- yellow-black heat protection suit
    {0x202226, 0xE2A816, 0xDFA414, 0x1D1F23, 0xD89E14, 0x222428, 0xCFA018, 0x1E2024, 0x121315, 0x26292E},
    // 10: Phantom -- dark night-stealth armor
    {0x13161C, 0x151922, 0x1A202B, 0x141820, 0x191F29, 0x141922, 0x161B24, 0x12161E, 0x0D1016, 0x111419},
    // 11: Technician -- mercenary engineer in tactical slate gray/olive
    {0xC49674, 0x2B343E, 0x3D4952, 0x2B3036, 0x47524A, 0x343B42, 0x30363C, 0x262B31, 0x15171A, 0x1A1E24},
    // 12: CommanderVex -- dark titanium/obsidian exo armor
    {0x161A22, 0x1D232D, 0x222934, 0x1B212A, 0x262E3A, 0x1E2530, 0x232A35, 0x1B212A, 0x12151B, 0x181C24},
    // 13: K9 -- dark tactical charcoal dog coat with aggressive crimson harness accents
    {0x1D2024, 0x5A1614, 0x22181A, 0x1A1D21, 0x25282D, 0x353940, 0x22252A, 0x353940, 0x121417, 0x141414},
}};
static_assert(ENEMY_PALETTES.size() == ENEMY_TYPE_COUNT, "Every enemy type needs a color palette");

unsigned int colorFromPalette(const FigurePalette& p, BodyPartKind kind) {
    switch (kind) {
    case BodyPartKind::Head: return p.head;
    case BodyPartKind::Helmet: return p.helmet;
    case BodyPartKind::Chest: return p.chest;
    case BodyPartKind::Hips: return p.hip;
    case BodyPartKind::UpperArmLeft:
    case BodyPartKind::UpperArmRight: return p.upperArm;
    case BodyPartKind::LowerArmLeft:
    case BodyPartKind::LowerArmRight: return p.forearm;
    case BodyPartKind::ThighLeft:
    case BodyPartKind::ThighRight: return p.thigh;
    case BodyPartKind::ShinLeft:
    case BodyPartKind::ShinRight: return p.shin;
    case BodyPartKind::FootLeft:
    case BodyPartKind::FootRight: return p.foot;
    case BodyPartKind::Weapon: return p.weapon;
    }
    return 0xFF00FF;
}

} // namespace

namespace scene_internal {

// Base color of a body part per enemy type.
unsigned int enemyColor(EnemyType type, BodyPartKind kind) {
    const int idx = static_cast<int>(type);
    const std::size_t safe = (idx >= 0 && idx < ENEMY_TYPE_COUNT) ? static_cast<std::size_t>(idx) : 0u;
    return colorFromPalette(ENEMY_PALETTES[safe], kind);
}

} // namespace scene_internal

namespace {

// Rotation around an arbitrary unit-length axis, right-hand rule.
Mat4 rotationAround(Vec3 a, float angle) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    Mat4 r;
    r.m[0] = c + a.x * a.x * t;
    r.m[1] = a.y * a.x * t + a.z * s;
    r.m[2] = a.z * a.x * t - a.y * s;
    r.m[4] = a.x * a.y * t - a.z * s;
    r.m[5] = c + a.y * a.y * t;
    r.m[6] = a.z * a.y * t + a.x * s;
    r.m[8] = a.x * a.z * t + a.y * s;
    r.m[9] = a.y * a.z * t - a.x * s;
    r.m[10] = c + a.z * a.z * t;
    return r;
}

// Hit reaction (M5a): The pose of a living enemy is briefly bent depending on the hit location.
// Head: jerks in shot direction. Torso: bends back. Arm: shoulder twists away. Leg: knee buckles, body sags.
// Buckshot and explosions (force >= 0.6) also make them stagger. Visual only: core hitboxes stay put,
// so deflections are small.
constexpr float REACTION_DURATION = 0.28f, STAGGER_DURATION = 0.45f;
// Reduced hit deflections (~55% smaller) so the visible head stays reliably inside the hitbox during sustained fire.
constexpr float REACTION_HEAD = 0.17f, REACTION_TORSO = 0.055f, REACTION_SHOULDER = 0.14f, REACTION_ARM = 0.16f;
constexpr float REACTION_KNEE = 0.32f, REACTION_SAG = 0.035f, STAGGER_TILT = 0.045f, STAGGER_STEP = 0.02f;

float reactionEnvelope(float age, float duration) {
    if (age < 0.0f || age >= duration) return 0.0f;
    const float rem = 1.0f - age / duration;
    return rem * rem;
}

} // namespace

namespace scene_internal {

void reactToHit(FigurePose& pose, const SoldierState& s) {
    const bool juggernaut = s.type == EnemyType::Juggernaut;
    const bool isVex = s.type == EnemyType::CommanderVex;
    const bool hasReaction = s.reactPart >= 0 && s.reactPart < PARTS_PER_FIGURE;
    if (!hasReaction && !s.staggered) return;
    // Juggernaut & Commander VEX barely flinch from normal bullets; on module break (s.staggered) VEX staggers visibly.
    const float h =
        hasReaction ? reactionEnvelope(s.reactAge, REACTION_DURATION) * ((juggernaut || isVex) ? 0.16f : 1.0f) : 0.0f;
    float stagger = (hasReaction && !juggernaut && !isVex && s.reactStrength >= 0.6f)
                        ? reactionEnvelope(s.reactAge, STAGGER_DURATION)
                        : 0.0f;
    if (s.staggered && !juggernaut) stagger = std::max(stagger, 0.85f);
    if (h <= 0.0f && stagger <= 0.0f) return;

    const Vec3 up{0.0f, 1.0f, 0.0f};
    Vec3 r{s.reactDir.x, 0.0f, s.reactDir.z};
    r = length(r) > 1.0e-3f ? normalized(r) : Vec3{-std::sin(s.figure.yaw), 0.0f, -std::cos(s.figure.yaw)};
    const Vec3 tiltAxis = normalized(cross(up, r)); // rotation around this tilts upward parts in direction r
    auto transformOf = [&](BodyPartKind k) -> Mat4& { return pose[static_cast<std::size_t>(k)].world; };
    auto rotate = [&](std::initializer_list<BodyPartKind> parts, Vec3 pivot, Vec3 axis, float angle) {
        if (std::fabs(angle) < 1.0e-5f) return;
        const Mat4 m = translation(pivot) * rotationAround(axis, angle) * translation(-pivot);
        for (BodyPartKind k : parts) transformOf(k) = m * transformOf(k);
    };
    const auto UPPER_BODY = {BodyPartKind::Chest,         BodyPartKind::Head,           BodyPartKind::Helmet,
                             BodyPartKind::UpperArmLeft,  BodyPartKind::LowerArmLeft,  BodyPartKind::UpperArmRight,
                             BodyPartKind::LowerArmRight,  BodyPartKind::Weapon};
    const auto ALL_PARTS = {BodyPartKind::Head,          BodyPartKind::Helmet,         BodyPartKind::Chest,
                            BodyPartKind::Hips,           BodyPartKind::UpperArmLeft, BodyPartKind::LowerArmLeft,
                            BodyPartKind::UpperArmRight, BodyPartKind::LowerArmRight, BodyPartKind::ThighLeft,
                            BodyPartKind::ShinLeft,      BodyPartKind::FootLeft,     BodyPartKind::ThighRight,
                            BodyPartKind::ShinRight,     BodyPartKind::FootRight,    BodyPartKind::Weapon};
    const Vec3 hipPivot = transformPoint(transformOf(BodyPartKind::Chest), {0.0f, -0.5f, 0.0f});
    const Vec3 neckPivot = transformPoint(transformOf(BodyPartKind::Head), {0.0f, -0.5f, 0.0f});

    if (h > 0.0f && hasReaction) {
        const BodyPartKind part = static_cast<BodyPartKind>(s.reactPart);
        switch (part) {
        case BodyPartKind::Head:
        case BodyPartKind::Helmet:
            rotate(UPPER_BODY, hipPivot, tiltAxis, 0.02f * h);
            rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neckPivot, tiltAxis, REACTION_HEAD * h);
            break;
        case BodyPartKind::Chest:
        case BodyPartKind::Hips:
            rotate(UPPER_BODY, hipPivot, tiltAxis, REACTION_TORSO * h);
            rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neckPivot, tiltAxis, 0.045f * h);
            break;
        case BodyPartKind::UpperArmLeft:
        case BodyPartKind::LowerArmLeft:
        case BodyPartKind::UpperArmRight:
        case BodyPartKind::LowerArmRight:
        case BodyPartKind::Weapon: {
            const bool left = part == BodyPartKind::UpperArmLeft || part == BodyPartKind::LowerArmLeft;
            const BodyPartKind upperArm = left ? BodyPartKind::UpperArmLeft : BodyPartKind::UpperArmRight;
            const BodyPartKind forearm = left ? BodyPartKind::LowerArmLeft : BodyPartKind::LowerArmRight;
            // The hit shoulder twists away in shot direction (around vertical axis through spine).
            const Vec3 shoulder = transformPoint(transformOf(upperArm), {0.0f, 0.5f, 0.0f});
            Vec3 d = shoulder - hipPivot;
            d.y = 0.0f;
            const float side = dot(cross(up, d), r) >= 0.0f ? 1.0f : -1.0f;
            rotate(UPPER_BODY, hipPivot, up, side * REACTION_SHOULDER * h);
            const Vec3 shoulderNew = transformPoint(transformOf(upperArm), {0.0f, 0.5f, 0.0f});
            rotate({upperArm, forearm}, shoulderNew, tiltAxis, REACTION_ARM * h);
            break;
        }
        default: {
            // Leg: hit knee buckles, body sags over the other foot toward the hit side.
            const bool left = part == BodyPartKind::ThighLeft || part == BodyPartKind::ShinLeft || part == BodyPartKind::FootLeft;
            const BodyPartKind thigh = left ? BodyPartKind::ThighLeft : BodyPartKind::ThighRight;
            const BodyPartKind shin = left ? BodyPartKind::ShinLeft : BodyPartKind::ShinRight;
            const BodyPartKind foot = left ? BodyPartKind::FootLeft : BodyPartKind::FootRight;
            const BodyPartKind otherFoot = left ? BodyPartKind::FootRight : BodyPartKind::FootLeft;
            const Vec3 knee = transformPoint(transformOf(shin), {0.0f, 0.5f, 0.0f});
            const Vec3 x = normalized(Vec3{transformOf(thigh).m[0], transformOf(thigh).m[1], transformOf(thigh).m[2]});
            rotate({shin, foot}, knee, x, REACTION_KNEE * h);
            Vec3 stance = positionOf(transformOf(otherFoot));
            stance.y = s.figure.pos.y;
            Vec3 side = positionOf(transformOf(foot)) - stance;
            side.y = 0.0f;
            if (length(side) > 1.0e-3f) rotate(ALL_PARTS, stance, normalized(cross(up, normalized(side))), REACTION_SAG * h);
            break;
        }
        }
    }

    // Stagger (buckshot, explosion, boss stagger after tank/drone destruction): body tilts visibly.
    if (stagger > 0.0f) {
        const float tiltFactor = s.staggered ? 2.4f : 1.0f;
        rotate(ALL_PARTS, s.figure.pos, tiltAxis, STAGGER_TILT * tiltFactor * stagger);
        if (s.staggered) {
            rotate(UPPER_BODY, hipPivot, tiltAxis, 0.16f * stagger);
            rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neckPivot, tiltAxis, 0.18f * stagger);
        }
        const Mat4 step = translation(r * (STAGGER_STEP * stagger));
        for (BodyPartKind k : ALL_PARTS) transformOf(k) = step * transformOf(k);
    }
}

} // namespace scene_internal

namespace {

// Builds a right-handed limb matrix from topPoint (+Y) to bottomPoint (-Y).
Mat4 limbMatrix(Vec3 topPoint, Vec3 bottomPoint, Vec3 fwdHint, float widthX, float depthZ) {
    const Vec3 d = topPoint - bottomPoint;
    const float l = std::max(length(d), 0.01f);
    const Vec3 y = d * (1.0f / l);
    Vec3 x = cross(y, fwdHint);
    x = length(x) > 1.0e-3f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 z = cross(x, y);
    const Vec3 m = (topPoint + bottomPoint) * 0.5f;
    Mat4 r;
    r.m[0] = x.x * widthX, r.m[1] = x.y * widthX, r.m[2] = x.z * widthX;
    r.m[4] = y.x * l, r.m[5] = y.y * l, r.m[6] = y.z * l;
    r.m[8] = z.x * depthZ, r.m[9] = z.y * depthZ, r.m[10] = z.z * depthZ;
    r.m[12] = m.x, r.m[13] = m.y, r.m[14] = m.z;
    return r;
}

// 2-joint arm (shoulder -> elbow -> hand) with exact length: both hands grip the weapon cleanly (M5b).
void setArmIK(Mat4& upperArm, Mat4& forearm, Vec3 shoulder, Vec3 handTarget, Vec3 elbowHint, Vec3 fwdHint,
              float thickness = 1.0f, float scale = 1.0f) {
    const float stretch = std::max(thickness - 1.0f, 0.0f);
    const float L1 = (0.30f + 0.055f * stretch) * scale;
    const float L2 = (0.29f + 0.055f * stretch) * scale;
    const Vec3 diff = handTarget - shoulder;
    const float rawDist = length(diff);
    const float dist = std::clamp(rawDist, 0.12f * scale, L1 + L2 - 0.008f * scale);
    const Vec3 dir = rawDist > 1.0e-4f ? diff * (1.0f / rawDist) : Vec3{0.0f, -1.0f, 0.0f};
    const Vec3 hand = shoulder + dir * dist;
    Vec3 side = elbowHint - dir * dot(elbowHint, dir);
    side = length(side) > 1.0e-3f ? normalized(side) : Vec3{0.0f, -1.0f, 0.0f};
    const float along = (L1 * L1 - L2 * L2 + dist * dist) / (2.0f * dist);
    const float offset = std::sqrt(std::max(L1 * L1 - along * along, 0.0f));
    const Vec3 elbow = shoulder + dir * along + side * offset;
    // thickness: Juggernaut's arms are as thick as his hitboxes (core/figures.cpp, bulk 1).
    const float dScale = thickness * scale;
    upperArm = limbMatrix(shoulder, elbow, fwdHint, 0.11f * dScale, 0.12f * dScale);
    forearm = limbMatrix(elbow, hand, fwdHint, 0.095f * dScale, 0.10f * dScale);
}

} // namespace

namespace scene_internal {

void refineEnemyPose(FigurePose& pose, const SoldierState& s, const FigureMotion& b) {
    auto transformOf = [&](BodyPartKind k) -> Mat4& { return pose[static_cast<std::size_t>(k)].world; };
    auto rotate = [&](std::initializer_list<BodyPartKind> parts, Vec3 pivot, Vec3 axis, float angle) {
        if (std::fabs(angle) < 1.0e-4f) return;
        const Mat4 m = translation(pivot) * rotationAround(axis, angle) * translation(-pivot);
        for (BodyPartKind k : parts) transformOf(k) = m * transformOf(k);
    };

    // Axes in figure space (as in core/figures.cpp: +X = left, +Y = up, +Z = forward).
    const Vec3 left{std::cos(s.figure.yaw), 0.0f, -std::sin(s.figure.yaw)};
    const Vec3 right = left * -1.0f;
    const Vec3 fwd{std::sin(s.figure.yaw), 0.0f, std::cos(s.figure.yaw)};
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const auto UPPER_BODY = {BodyPartKind::Chest,         BodyPartKind::Head,           BodyPartKind::Helmet,
                             BodyPartKind::UpperArmLeft,  BodyPartKind::LowerArmLeft,  BodyPartKind::UpperArmRight,
                             BodyPartKind::LowerArmRight,  BodyPartKind::Weapon};

    const Vec3 hip = transformPoint(transformOf(BodyPartKind::Chest), {0.0f, -0.5f, 0.0f});
    // Neck and upper-body axes move when the upper body rotates: always read fresh.
    auto neck = [&] { return transformPoint(transformOf(BodyPartKind::Head), {0.0f, -0.5f, 0.0f}); };
    auto chestLeft = [&] { return normalized(Vec3{transformOf(BodyPartKind::Chest).m[0], transformOf(BodyPartKind::Chest).m[1], transformOf(BodyPartKind::Chest).m[2]}); };

    // 0. Movement direction in figure space (M5e): fwd = 1 straight, -1 backward; side = +1 left, -1 right.
    //    Very slow (under ~0.5 m/s) smoothly blends to "straight".
    //    When mantling (climb > 0), mantling legs from computePose are preserved.
    const float climbRatio = smoothstep(std::clamp(s.figure.climb, 0.0f, 1.0f));
    const float stride = std::clamp(s.figure.stride, 0.0f, 1.0f) * (1.0f - climbRatio);
    const float speed = std::hypot(b.move.x, b.move.z);
    float fwdAmount = 1.0f, sideAmount = 0.0f;
    if (speed > 0.15f) {
        const float g = smoothstep((speed - 0.15f) / 0.5f);
        fwdAmount = lerp(1.0f, dot(b.move, fwd) / speed, g);
        sideAmount = dot(b.move, left) / speed * g;
    }
    const float sprint = b.sprint >= 0.0f ? std::clamp(b.sprint, 0.0f, 1.0f) : smoothstep((speed - 2.6f) / 2.0f);
    if (climbRatio < 0.15f && stride > 0.001f && (fwdAmount < 0.999f || std::fabs(sideAmount) > 0.001f)) {
        applyWalkLegs(pose, s.figure, fwdAmount, sideAmount);
    }

    // 1. Walking with weight: lean into movement direction (further when sprinting), shoulders swing.
    if (stride > 0.05f) {
        const float p = s.figure.walkPhase;
        const float lean = (0.075f + 0.085f * sprint) * stride;
        rotate(UPPER_BODY, hip, left, lean * (fwdAmount >= 0.0f ? fwdAmount : 0.45f * fwdAmount));
        rotate(UPPER_BODY, hip, fwd, -0.7f * lean * sideAmount);
        rotate(UPPER_BODY, hip, fwd, (0.045f + 0.02f * sprint) * std::sin(p) * stride);
    }

    // 1b. Standing (M5e): breathe and shift weight slightly.
    const float idle = 1.0f - smoothstep(stride / 0.3f);
    if (idle > 0.01f && b.clock > 0.0f) {
        rotate(UPPER_BODY, hip, left, -0.014f * std::sin(b.clock * 1.9f + b.seed) * idle);
        rotate(UPPER_BODY, hip, fwd, 0.011f * std::sin(b.clock * 0.63f + 1.7f * b.seed) * idle);
    }

    // 1c. Gaze (M5e): upper body turns and pitches slightly toward target, head noticeably more.
    //     When blinded or mantling they don't look aside (when mantling they look up at the ledge).
    const float blindRatio = s.blinded > 0.3f ? smoothstep((s.blinded - 0.3f) / 0.45f) : 0.0f;
    const float lookLock = (1.0f - blindRatio) * (1.0f - climbRatio);
    const float lookYaw = std::clamp(b.lookYaw, -1.1f, 1.1f) * lookLock;
    const float pitch = std::clamp(b.pitch, -1.0f, 1.0f) * lookLock;
    constexpr float TORSO_PITCH = 0.22f; // how much of the pitch the upper body takes
    rotate(UPPER_BODY, hip, up, 0.30f * lookYaw);
    rotate(UPPER_BODY, hip, chestLeft(), -TORSO_PITCH * pitch);
    rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neck(), up, 0.55f * lookYaw);
    rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neck(), chestLeft(), -0.45f * pitch);

    // 2. Weapon aimed: head tilts slightly toward cheek on stock.
    //    A sprinting soldier lowers their weapon (M5e).
    float aim = smoothstep(std::clamp(s.figure.aim, 0.0f, 1.0f));
    if (s.type == EnemyType::Soldier || s.type == EnemyType::Grenadier || s.type == EnemyType::Sniper) {
        aim *= 1.0f - 0.55f * sprint;
    }
    if (aim > 0.05f && s.blinded <= 0.3f) {
        rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neck(), left, 0.07f * aim);
        rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neck(), fwd, 0.11f * aim);
    }

    // 3. Blinded: head turns away and ducks slightly (left hand raises in front of face below via IK).
    if (blindRatio > 0.0f) {
        rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neck(), up, -0.38f * blindRatio);
        rotate({BodyPartKind::Head, BodyPartKind::Helmet}, neck(), left, 0.15f * blindRatio);
    }

    // 4. Grenade throw: upper body twists during windup and follow-through.
    float throwEnv = 0.0f, throwSwing = 0.0f;
    if (s.throwRatio > 0.01f) {
        const float u = 1.0f - std::clamp(s.throwRatio, 0.0f, 1.0f);
        throwEnv = smoothstep(u / 0.14f) * (1.0f - smoothstep((u - 0.65f) / 0.35f));
        throwSwing = smoothstep((u - 0.18f) / 0.36f);
        rotate(UPPER_BODY, hip, up, lerp(-0.28f, 0.22f, throwSwing) * throwEnv);
    }

    // 4b. Phantom katana slash: pronounced upper-body twist during windup and follow-through!
    const bool phantomKatana = s.type == EnemyType::Phantom && s.katanaFraction > 0.05f;
    float katanaSwing = 0.0f;
    if (phantomKatana) {
        const float k = std::clamp(s.katanaFraction, 0.0f, 1.0f);
        // 0.05..0.35: wind up far right; 0.35..0.75: fast explosive slash left-forward; 0.75..1.0: recover
        if (k < 0.35f) {
            katanaSwing = -smoothstep((k - 0.05f) / 0.30f);
        } else if (k < 0.75f) {
            katanaSwing = lerp(-1.0f, 1.0f, smoothstep((k - 0.35f) / 0.40f));
        } else {
            katanaSwing = 1.0f - smoothstep((k - 0.75f) / 0.25f);
        }
        rotate(UPPER_BODY, hip, up, 0.58f * katanaSwing);
        rotate(UPPER_BODY, hip, chestLeft(), 0.14f * std::fabs(katanaSwing));
    }

    // 5. Place weapon cleanly at right shoulder / in front of chest (low-ready -> aim)
    //    and place both arms via 2-joint IK onto pistol grip and handguard.
    const Mat4& chest = transformOf(BodyPartKind::Chest);
    const Vec3 bx = normalized({chest.m[0], chest.m[1], chest.m[2]}); // chest left
    const Vec3 by = normalized({chest.m[4], chest.m[5], chest.m[6]}); // chest up
    const Vec3 bz = normalized({chest.m[8], chest.m[9], chest.m[10]}); // chest forward
    const Vec3 chestCenter = positionOf(chest);
    Mat4 chestFrame;
    chestFrame.m[0] = bx.x, chestFrame.m[1] = bx.y, chestFrame.m[2] = bx.z;
    chestFrame.m[4] = by.x, chestFrame.m[5] = by.y, chestFrame.m[6] = by.z;
    chestFrame.m[8] = bz.x, chestFrame.m[9] = bz.y, chestFrame.m[10] = bz.z;
    chestFrame.m[12] = chestCenter.x, chestFrame.m[13] = chestCenter.y, chestFrame.m[14] = chestCenter.z;

    const bool isMg = s.type == EnemyType::Armored || s.type == EnemyType::Juggernaut;
    const bool isShotgun = s.type == EnemyType::Rusher;
    const bool isPyroFlame = s.type == EnemyType::Pyro && s.tankIntact;
    const bool isPyroBackup = s.type == EnemyType::Pyro && !s.tankIntact;
    const float weaponBob = (0.015f + 0.02f * sprint) * std::sin(2.0f * s.figure.walkPhase) * stride;
    const float weaponSwing = 0.014f * std::sin(s.figure.walkPhase) * stride;

    const bool isJuggernaut = s.type == EnemyType::Juggernaut;
    const bool isVex = s.type == EnemyType::CommanderVex;
    const float bulk = std::clamp(s.figure.bulk, 0.0f, 1.0f);
    const float baseScale = s.figure.bulk > 1.0f ? std::clamp(s.figure.bulk, 1.0f, VEX_SCALE_MAX) : 1.0f;
    const float scale = baseScale * std::clamp(s.figure.scale, 0.25f, 4.0f);
    const float vexWide = isVex ? VEX_WIDTH_FACTOR : 1.0f;
    const Vec3 weaponPos =
        (isJuggernaut
             ? lerp(Vec3{-0.18f + weaponSwing, -0.15f + weaponBob, 0.48f}, Vec3{-0.22f, -0.06f, 0.54f}, aim)
             : isVex
                 ? lerp(Vec3{(-0.14f + weaponSwing) * vexWide, -0.03f + weaponBob, 0.52f},
                        Vec3{-0.19f * vexWide, 0.08f, 0.56f}, aim)
             : isPyroFlame
                 ? lerp(Vec3{-0.05f + weaponSwing, -0.06f + weaponBob, 0.34f}, Vec3{-0.07f, -0.01f, 0.37f},
                        std::max(aim, s.flameActive ? 1.0f : 0.0f))
                 : (lerp(Vec3{-0.08f + weaponSwing, -0.02f + weaponBob, 0.36f}, Vec3{-0.15f, 0.13f, 0.38f}, aim) +
                    Vec3{-0.03f * bulk, 0.0f, 0.10f * bulk})) *
        scale;
    const float weaponYaw = isJuggernaut ? lerp(0.20f, 0.0f, aim)
                            : isVex      ? lerp(0.22f, 0.0f, aim)
                            : isPyroFlame ? lerp(0.18f, 0.0f, std::max(aim, s.flameActive ? 1.0f : 0.0f))
                                          : lerp(0.32f, 0.0f, aim);
    const float weaponPitch = isJuggernaut ? lerp(0.10f, 0.0f, aim)
                              : isVex      ? lerp(0.08f, 0.0f, aim)
                              : isPyroFlame ? lerp(0.08f, -0.02f, std::max(aim, s.flameActive ? 1.0f : 0.0f))
                                            : lerp(0.14f, 0.0f, aim);
    // Aiming up/down (M5e): weapon rotates around right shoulder.
    const float weaponSlope = (1.0f - TORSO_PITCH) * pitch * std::clamp(b.aim, 0.0f, 1.0f);
    const Vec3 shoulderPivot =
        ((isJuggernaut || isPyroFlame) ? Vec3{-0.20f, -0.05f, 0.04f}
                                       : (isVex ? Vec3{-0.19f * vexWide, 0.08f, 0.04f} : Vec3{-0.15f, 0.13f, 0.02f})) *
        scale;
    const Mat4 weaponFrameNormal = chestFrame * translation(shoulderPivot) * rotationX(-weaponSlope) *
                                   translation(shoulderPivot * -1.0f) * translation(weaponPos) * rotationY(weaponYaw) *
                                   rotationX(weaponPitch);
    // When mantling, weapon hangs diagonally across the back so both hands are free.
    const Mat4 weaponFrameBack =
        chestFrame * translation(Vec3{0.02f, 0.05f, -0.22f - 0.06f * bulk} * scale) * rotationY(0.5f * PI) *
        rotationX(0.55f);
    const Mat4 weaponFrame =
        climbRatio > 0.01f ? lerp(weaponFrameNormal, weaponFrameBack, climbRatio) : weaponFrameNormal;
    transformOf(BodyPartKind::Weapon) =
        weaponFrame * (isJuggernaut ? scaling({0.16f * scale, 0.20f * scale, 1.18f * scale})
                       : isVex      ? scaling({0.11f * scale, 0.18f * scale, 1.12f * scale})
                       : isPyroFlame ? scaling({0.11f * scale, 0.18f * scale, 0.96f * scale})
                       : isPyroBackup ? scaling({0.04f * scale, 0.10f * scale, 0.28f * scale})
                                      : scaling({0.055f * scale, 0.13f * scale, 0.80f * scale}));

    // Grip points in weapon space (matching scaled enemy weapon models).
    Vec3 gripLocal = isMg ? Vec3{0.0f, -0.065f, -0.15f} : (isShotgun ? Vec3{0.0f, -0.055f, -0.16f} : Vec3{0.0f, -0.065f, -0.13f});
    Vec3 handLocal = isMg ? Vec3{0.02f, -0.045f, 0.15f} : (isShotgun ? Vec3{0.01f, -0.035f, 0.12f} : Vec3{0.01f, -0.030f, 0.12f});
    if (isJuggernaut) {
        gripLocal = {-0.02f, 0.03f, -0.34f}; // rear trigger grip of Minigun
        handLocal = {0.02f, 0.165f, 0.105f}; // top transverse chainsaw carry handle
    } else if (isVex) {
        gripLocal = {0.0f, -0.085f, -0.22f}; // pistol grip of combo rifle
        handLocal = {0.01f, -0.065f, 0.16f}; // foregrip of combo rifle
    } else if (isPyroFlame) {
        gripLocal = {0.0f, -0.10f, -0.27f};  // rear M2 safety grip
        handLocal = {0.01f, -0.09f, 0.12f};  // front M2 pistol grip
    } else if (isPyroBackup) {
        gripLocal = {0.0f, -0.055f, -0.05f};
        handLocal = {0.01f, -0.055f, -0.03f};
    } else if (s.type == EnemyType::Infiltrator || s.type == EnemyType::Technician) {
        gripLocal = {0.0f, -0.060f, -0.10f};
        handLocal = {0.01f, -0.035f, 0.07f};
    } else if (s.type == EnemyType::Grenadier) {
        gripLocal = {0.0f, -0.070f, -0.12f};
        handLocal = {0.01f, -0.050f, 0.11f};
    } else if (s.type == EnemyType::Sniper) {
        gripLocal = {0.0f, -0.065f, -0.17f};
        handLocal = {0.01f, -0.030f, 0.16f};
    }
    Vec3 targetRight = transformPoint(weaponFrame, gripLocal * scale);
    Vec3 targetLeft = transformPoint(weaponFrame, handLocal * scale);

    const float shoulderWide = (0.24f + 0.15f * bulk) * vexWide * scale;
    const float shoulderHigh = (0.18f + 0.05f * bulk) * scale;
    const Vec3 shoulderR = chestCenter + bx * -shoulderWide + by * shoulderHigh;
    const Vec3 shoulderL = chestCenter + bx * shoulderWide + by * shoulderHigh;
    if (bulk > 0.0f && !isJuggernaut && !isVex && !isPyroFlame && !isPyroBackup) {
        targetLeft = transformPoint(weaponFrame, (handLocal + Vec3{0.03f * bulk, 0.0f, -0.16f * bulk}) * scale);
    }

    // Blinded: left hand raises protectively in front of face.
    if (blindRatio > 0.0f) {
        const Vec3 inFrontOfFace = transformPoint(transformOf(BodyPartKind::Head), {0.15f, 0.08f, 0.95f});
        targetLeft = lerp(targetLeft, inFrontOfFace, blindRatio);
    }
    // Grenade throw: right hand winds up far behind head and swings forward.
    if (throwEnv > 0.0f) {
        const Vec3 backUp = shoulderR + (right * 0.16f + up * 0.36f - fwd * 0.22f) * scale;
        const Vec3 fwdFollow = shoulderR + (right * 0.06f + up * 0.12f + fwd * 0.48f) * scale;
        targetRight = lerp(targetRight, lerp(backUp, fwdFollow, throwSwing), throwEnv);
    }

    const Vec3 elbowR = right * 0.55f - by * 0.80f - bz * 0.20f;
    const Vec3 elbowL = left * 0.38f - by * 0.88f - bz * 0.10f;
    const float armThickness = (1.0f + 0.72f * bulk) * (isVex ? 1.15f : 1.0f);
    if (climbRatio > 0.01f) {
        const float grab = std::sin(s.figure.walkPhase);
        const Vec3 climbRight =
            shoulderR + (bx * -0.02f + by * (0.20f + 0.14f * grab) + bz * (0.42f + 0.04f * grab)) * scale;
        const Vec3 climbLeft =
            shoulderL + (bx * 0.02f + by * (0.20f - 0.14f * grab) + bz * (0.42f - 0.04f * grab)) * scale;
        const Vec3 tgtR = lerp(targetRight, climbRight, climbRatio);
        const Vec3 tgtL = lerp(targetLeft, climbLeft, climbRatio);
        const Vec3 elbR = lerp(elbowR, right * 0.36f - by * 0.68f - bz * 0.24f, climbRatio);
        const Vec3 elbL = lerp(elbowL, left * 0.36f - by * 0.68f - bz * 0.24f, climbRatio);
        setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, tgtR, elbR, bz, armThickness, scale);
        setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, tgtL, elbL, bz, armThickness, scale);
    } else if (s.type == EnemyType::Bomber) {
        const float high = 0.72f + 0.28f * aim;
        const float phase = s.figure.walkPhase;
        const float swing = std::sin(phase) * stride;
        const float bob = std::cos(phase) * stride;
        const Vec3 bomberRight =
            shoulderR + bx * (-0.18f - 0.08f * swing) + by * (0.50f * high + 0.07f * bob) + bz * (0.14f + 0.04f * swing);
        const Vec3 bomberLeft =
            shoulderL + bx * (0.18f + 0.08f * swing) + by * (0.50f * high - 0.07f * bob) + bz * (0.14f - 0.04f * swing);
        const Vec3 elbR = right * 0.85f + by * 0.25f + bz * 0.15f;
        const Vec3 elbL = left * 0.85f + by * 0.25f + bz * 0.15f;
        setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, bomberRight, elbR, bz, armThickness);
        setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, bomberLeft, elbL, bz, armThickness);
    } else if (s.type == EnemyType::Shieldbearer) {
        const ShieldGeometry sg = computeShield(s.figure, s.shieldOpen);
        const Vec3 shieldGrip = transformPoint(sg.frame, {0.06f, 0.04f, -0.09f});
        const float open = std::clamp(s.shieldOpen, 0.0f, 1.0f);
        const Vec3 pistolPos =
            lerp(Vec3{-0.33f, 0.00f + weaponBob, 0.34f}, Vec3{-0.35f, 0.13f, 0.44f}, aim * (1.0f - open));
        const Mat4 pistolFrame =
            chestFrame * translation(pistolPos) * rotationY(-0.08f * (1.0f - aim) - 0.35f * open) *
            rotationX(0.28f * (1.0f - aim) + 0.45f * open);
        transformOf(BodyPartKind::Weapon) = pistolFrame * scaling({0.04f, 0.10f, 0.28f});
        const Vec3 handRight = transformPoint(pistolFrame, {0.0f, -0.055f, -0.05f});
        const Vec3 elbR = right * 0.65f - by * 0.72f - bz * 0.15f;
        const Vec3 elbL = left * 0.70f - by * 0.65f - bz * 0.18f;
        setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, handRight, elbR, bz, armThickness);
        setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, shieldGrip, elbL, bz, armThickness);
    } else if (phantomKatana) {
        const float u = 0.5f * (katanaSwing + 1.0f);
        const Vec3 katHand = lerp(Vec3{-0.46f, 0.28f, 0.14f}, Vec3{0.34f, -0.12f, 0.44f}, u);
        const Mat4 katFrame = chestFrame * translation(katHand) * rotationY(lerp(-1.25f, 1.35f, u)) *
                              rotationX(lerp(-0.55f, 0.22f, u)) * rotationZ(lerp(0.55f, -0.85f, u));
        transformOf(BodyPartKind::Weapon) = katFrame * scaling({0.04f, 0.04f, 0.95f});
        const Vec3 handR = transformPoint(katFrame, {0.0f, 0.0f, -0.08f});
        const Vec3 handL = chestCenter + bx * (0.30f + 0.12f * u) + by * (0.04f - 0.10f * u) + bz * (0.24f - 0.18f * u);
        const Vec3 elbR = right * 0.75f + by * (0.20f - 0.50f * u) - bz * 0.15f;
        const Vec3 elbL = left * 0.68f - by * 0.65f - bz * 0.25f;
        setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, handR, elbR, bz, armThickness);
        setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, handL, elbL, bz, armThickness);
    } else if (s.type == EnemyType::Phantom) {
        const float bob = 0.02f * std::sin(2.0f * s.figure.walkPhase) * stride;
        Vec3 handRLocal{-0.22f, 0.04f + bob, 0.34f};
        Vec3 handLLocal{0.28f, 0.10f - bob, 0.28f};
        float handYaw = -0.20f;
        float handPitch = 1.05f;
        float handRoll = -0.25f;
        if (s.throwRatio > 0.01f) {
            const float u = 1.0f - std::clamp(s.throwRatio, 0.0f, 1.0f);
            if (u < 0.35f) {
                const float k = smoothstep(u / 0.35f);
                handRLocal = lerp(Vec3{0.14f, 0.12f, 0.34f}, Vec3{-0.44f, 0.06f, 0.44f}, k);
                handLLocal = lerp(Vec3{0.28f, 0.10f, 0.28f}, Vec3{0.36f, -0.02f, 0.18f}, k);
                handYaw = lerp(0.55f, -0.65f, k);
                handRoll = lerp(0.35f, -0.55f, k);
            } else {
                const float k = smoothstep((u - 0.35f) / 0.65f);
                handRLocal = lerp(Vec3{-0.44f, 0.06f, 0.44f}, handRLocal, k);
                handLLocal = lerp(Vec3{0.36f, -0.02f, 0.18f}, handLLocal, k);
                handYaw = lerp(-0.65f, handYaw, k);
                handRoll = lerp(-0.55f, handRoll, k);
            }
        }
        const Mat4 handFrame = chestFrame * translation(handRLocal) * rotationY(handYaw) * rotationX(handPitch) *
                               rotationZ(handRoll);
        transformOf(BodyPartKind::Weapon) = handFrame * scaling({0.20f, 0.04f, 0.20f});
        const Vec3 handR = transformPoint(handFrame, {0.0f, 0.0f, 0.0f});
        const Vec3 handL = transformPoint(chestFrame, handLLocal);
        const Vec3 elbR = right * 0.68f - by * 0.65f - bz * 0.18f;
        const Vec3 elbL = left * 0.64f - by * 0.62f - bz * 0.15f;
        setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, handR, elbR, bz, armThickness);
        setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, handL, elbL, bz, armThickness);
    } else if (s.type == EnemyType::Technician && aim < 0.72f) {
        const Vec3 tabletHandL = chestCenter + bx * 0.16f + by * 0.08f + bz * 0.36f;
        const Vec3 elbL = left * 0.48f - by * 0.80f - bz * 0.18f;
        setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, targetRight, elbowR, bz, armThickness, scale);
        setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, tabletHandL, elbL, bz, armThickness, scale);
    } else {
        setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, targetRight, elbowR, bz, armThickness, scale);
        setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, targetLeft, elbowL, bz, armThickness, scale);
    }
}

} // namespace scene_internal

namespace {

struct EnemyPartHelper {
    std::vector<Instance>& world;
    float flash = 0.0f;
    bool alive = true;
    float fade = 0.0f;
    float frost = 0.0f;

    void push(const Mat4& m, unsigned int color, Shape shape = Shape::Bevel, bool glass = false) const {
        if (alive) {
            const InstanceKind ik = glass ? InstanceKind::Glass : InstanceKind::Warm;
            unsigned int c = color;
            if (!glass && frost > 0.01f) c = blendColor(c, 0x98ECFF, frost * 0.72f);
            world.push_back(makeInstance(m, glass ? c : brighten(c, 0.55f * flash), ik, shape));
        } else {
            world.push_back(makeFadedInstance(m, color, fade, shape));
        }
    }

    void glow(const Mat4& m, unsigned int color, unsigned int deadColor, Shape shape = Shape::Bevel) const {
        if (alive) world.push_back(makeInstance(m, color, InstanceKind::Emissive, shape));
        else world.push_back(makeFadedInstance(m, deadColor, fade, shape));
    }
};

void addArmoredDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind, bool hasHelmet) {
    if (kind == BodyPartKind::Chest) {
        h.push(transform * scaling({1.16f, 1.02f, 1.28f}), 0x2C333C);
        h.push(transform * translation({0.0f, 0.04f, 0.52f}) * scaling({0.84f, 0.72f, 0.24f}), 0x1E242B);
        h.push(transform * translation({0.0f, 0.54f, -0.02f}) * scaling({0.92f, 0.22f, 0.96f}), 0x1F242B); // armored collar
        h.push(transform * translation({0.0f, 0.02f, -0.58f}) * scaling({0.80f, 0.82f, 0.42f}), 0x1C2026); // ammo pack
    } else if (kind == BodyPartKind::Helmet && hasHelmet) {
        h.push(transform * translation({0.0f, -0.68f, 0.44f}) * scaling({0.94f, 0.80f, 0.28f}), 0x161B21);
        h.push(transform * translation({0.0f, -0.52f, 0.56f}) * scaling({0.74f, 0.24f, 0.10f}), 0x23384A, Shape::Bevel, true);
    } else if (kind == BodyPartKind::UpperArmLeft || kind == BodyPartKind::UpperArmRight) {
        const float side = kind == BodyPartKind::UpperArmLeft ? 0.20f : -0.20f;
        h.push(transform * translation({side, 0.20f, 0.0f}) * scaling({1.35f, 0.62f, 1.32f}), 0x2A313A);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, 0.06f, 0.0f}) * scaling({1.22f, 0.60f, 1.22f}), 0x242A32);
        h.push(transform * translation({0.0f, -0.44f, 0.0f}) * scaling({1.08f, 0.28f, 1.08f}), 0x15171A); // glove
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.06f, 0.16f}) * scaling({1.24f, 0.72f, 1.12f}), 0x242A32); // greave
    }
}

void addRusherDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.22f, 0.0f}) * scaling({1.05f, 0.75f, 1.05f}), 0xB2261E);
        h.push(transform * translation({0.0f, -0.52f, -0.56f}) * rotationX(0.35f) * scaling({0.26f, 0.95f, 0.18f}), 0x961D17);
        h.push(transform * translation({0.0f, -0.62f, 0.44f}) * scaling({0.84f, 0.34f, 0.18f}), 0x1E2F3D, Shape::Bevel, true); // goggles
    } else if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, -0.02f, 0.06f}) * scaling({1.06f, 0.78f, 1.12f}), 0x7A6444);
        for (int i = 0; i < 4; ++i) {
            const float x = -0.28f + 0.185f * static_cast<float>(i);
            h.push(transform * translation({x, 0.02f, 0.56f}) * scaling({0.10f, 0.22f, 0.12f}), 0xB8322A, Shape::Cylinder);
        }
        h.push(transform * translation({0.0f, -0.44f, 0.0f}) * scaling({1.08f, 0.16f, 1.16f}), 0x2A2622); // belt
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, 0.38f, 0.0f}) * scaling({1.14f, 0.22f, 1.14f}), 0x5A5F48);
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.08f, 0.28f, 1.08f}), 0x202225);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.32f, 0.34f}) * scaling({0.95f, 0.26f, 0.45f}), 0x2A2925); // knee pad
    }
}

void addJuggernautDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind, bool hasHelmet) {
    constexpr unsigned int DEAD_RED = 0x3A1010;
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.04f, 0.49f}) * scaling({0.88f, 0.78f, 0.16f}), 0x20201E);
        h.push(transform * translation({0.0f, -0.34f, 0.48f}) * scaling({0.74f, 0.26f, 0.14f}), 0x282724);
        h.push(transform * translation({0.0f, 0.27f, 0.58f}) * scaling({0.72f, 0.10f, 0.04f}), 0x9E1914);
        h.push(transform * translation({0.0f, 0.15f, 0.58f}) * scaling({0.58f, 0.06f, 0.035f}), 0xE2A41C);
        for (float sx : {-0.34f, 0.34f}) {
            h.push(transform * translation({sx, 0.02f, 0.57f}) * scaling({0.10f, 0.54f, 0.06f}), 0x3A3936);
        }
        h.push(transform * translation({0.0f, 0.53f, 0.04f}) * scaling({0.84f, 0.22f, 0.90f}), 0x1B1B19);
        h.push(transform * translation({0.0f, 0.56f, 0.45f}) * scaling({0.68f, 0.24f, 0.14f}), 0x242320); // chin guard
        h.glow(transform * translation({-0.36f, 0.48f, 0.52f}) * scaling({0.08f, 0.07f, 0.05f}), 0xFF2214, DEAD_RED);
        h.glow(transform * translation({0.36f, 0.48f, 0.52f}) * scaling({0.08f, 0.07f, 0.05f}), 0xFF2214, DEAD_RED);
        h.push(transform * translation({0.0f, 0.02f, -0.62f}) * scaling({0.82f, 0.88f, 0.34f}), 0x1F1F1D);
        for (float sx : {-0.26f, 0.26f}) {
            h.push(transform * translation({sx, 0.06f, -0.78f}) * scaling({0.20f, 0.72f, 0.20f}), 0x343330, Shape::Cylinder);
        }
        h.glow(transform * translation({0.0f, 0.12f, -0.81f}) * scaling({0.24f, 0.30f, 0.05f}), 0xFF3414, DEAD_RED); // glowing core
        h.push(transform * translation({0.0f, -0.26f, -0.80f}) * scaling({0.66f, 0.08f, 0.04f}), 0xE2A41C);
        h.push(transform * translation({0.34f, 0.58f, -0.70f}) * scaling({0.04f, 0.60f, 0.04f}), 0x18191B, Shape::Cylinder); // radio mast
        h.push(transform * translation({-0.50f, -0.28f, -0.34f}) * rotationY(0.28f) * scaling({0.16f, 0.22f, 0.62f}), 0x2D2C28);
        h.push(transform * translation({-0.52f, -0.28f, -0.34f}) * rotationY(0.28f) * scaling({0.10f, 0.12f, 0.56f}), 0xC49A36); // brass belt
    } else if (kind == BodyPartKind::Helmet && hasHelmet) {
        h.push(transform * translation({0.0f, -0.02f, 0.46f}) * scaling({0.94f, 0.92f, 0.20f}), 0x171716);
        h.push(transform * translation({0.0f, 0.28f, 0.54f}) * scaling({0.96f, 0.22f, 0.14f}), 0x272623); // heavy brow plate
        h.glow(transform * translation({0.0f, 0.04f, 0.565f}) * scaling({0.78f, 0.12f, 0.06f}), 0xFF1A10, DEAD_RED);
        h.glow(transform * translation({-0.19f, 0.05f, 0.585f}) * rotationZ(-0.18f) * scaling({0.24f, 0.09f, 0.04f}), 0xFF8250, DEAD_RED);
        h.glow(transform * translation({0.19f, 0.05f, 0.585f}) * rotationZ(0.18f) * scaling({0.24f, 0.09f, 0.04f}), 0xFF8250, DEAD_RED);
        for (int r = -1; r <= 1; ++r) {
            h.push(transform * translation({0.0f, -0.26f + 0.09f * static_cast<float>(r), 0.56f}) *
                       scaling({0.46f, 0.045f, 0.08f}),
                   0x33322F);
        }
        for (float sx : {-0.48f, 0.48f}) {
            h.push(transform * translation({sx, -0.22f, 0.26f}) * rotationZ(0.5f * PI) * scaling({0.22f, 0.14f, 0.22f}),
                   0x262522, Shape::Cylinder);
        }
        h.push(transform * translation({0.0f, 0.50f, -0.02f}) * scaling({0.28f, 0.16f, 0.96f}), 0x262522);
        h.push(transform * translation({0.0f, 0.56f, -0.02f}) * scaling({0.14f, 0.07f, 0.92f}), 0x9E1914);
        h.glow(transform * translation({0.52f, 0.22f, 0.10f}) * scaling({0.10f, 0.14f, 0.16f}), 0xFF2416, DEAD_RED);
    } else if (kind == BodyPartKind::Hips) {
        h.push(transform * translation({0.0f, -0.10f, 0.48f}) * scaling({0.64f, 0.92f, 0.18f}), 0x1D1D1B);
        h.push(transform * translation({0.0f, -0.34f, 0.56f}) * scaling({0.54f, 0.14f, 0.05f}), 0x9E1914);
        for (float sx : {-0.52f, 0.52f}) {
            h.push(transform * translation({sx, -0.06f, 0.0f}) * scaling({0.16f, 0.88f, 0.86f}), 0x262522);
        }
    } else if (kind == BodyPartKind::UpperArmLeft || kind == BodyPartKind::UpperArmRight) {
        const float side = kind == BodyPartKind::UpperArmLeft ? 0.20f : -0.20f;
        h.push(transform * translation({side, 0.24f, 0.0f}) * scaling({1.34f, 0.56f, 1.28f}), 0x1E1E1C);
        h.push(transform * translation({side * 1.45f, 0.34f, 0.0f}) * scaling({1.16f, 0.24f, 1.18f}), 0x32312D);
        h.push(transform * translation({side * 1.90f, 0.18f, 0.0f}) * scaling({0.14f, 0.42f, 1.04f}), 0x9E1914);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, 0.08f, 0.0f}) * scaling({1.18f, 0.58f, 1.18f}), 0x20201E);
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.28f, 1.10f}), 0x131416);
    } else if (kind == BodyPartKind::ThighLeft || kind == BodyPartKind::ThighRight) {
        const float side = kind == BodyPartKind::ThighLeft ? 0.34f : -0.34f;
        h.push(transform * translation({side, 0.04f, 0.08f}) * scaling({0.46f, 0.72f, 0.82f}), 0x1F1F1D);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.34f, 0.46f}) * scaling({0.98f, 0.30f, 0.28f}), 0x191918);
        h.push(transform * translation({0.0f, -0.06f, 0.26f}) * scaling({1.12f, 0.66f, 0.82f}), 0x252422);
        h.push(transform * translation({0.0f, -0.32f, 0.52f}) * scaling({0.78f, 0.10f, 0.08f}), 0xE2A41C);
    } else if (kind == BodyPartKind::FootLeft || kind == BodyPartKind::FootRight) {
        h.push(transform * translation({0.0f, -0.05f, 0.36f}) * scaling({1.06f, 0.86f, 0.38f}), 0x242422);
    }
}

void addInfiltratorDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.55f, -0.02f}) * scaling({0.98f, 1.60f, 0.98f}), 0x101214); // hood
    } else if (kind == BodyPartKind::Head) {
        h.push(transform * translation({0.0f, 0.14f, 0.47f}) * scaling({0.86f, 0.22f, 0.16f}), 0x2CC7B0, Shape::Bevel, true); // goggles
    } else if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.06f, 0.04f}) * scaling({1.04f, 0.62f, 1.10f}), 0x23282D); // chest rig
        h.push(transform * translation({0.0f, 0.12f, 0.0f}) * rotationZ(0.6f) * scaling({1.26f, 0.09f, 1.14f}), 0x0F1113); // shoulder strap
    } else if (kind == BodyPartKind::ThighLeft) {
        h.push(transform * translation({0.56f, 0.10f, 0.0f}) * scaling({0.26f, 0.56f, 0.34f}), 0x0E0F10); // knife sheath
        h.push(transform * translation({0.56f, 0.44f, 0.0f}) * scaling({0.20f, 0.20f, 0.24f}), 0x8C9298); // knife handle
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.08f, 0.28f, 1.08f}), 0x0E0F10); // glove
    }
}

void addGrenadierDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.02f, 0.02f}) * scaling({1.08f, 0.90f, 1.16f}), 0x4A5633); // vest
        for (int i = 0; i < 5; ++i) {
            const float t = static_cast<float>(i) - 2.0f;
            h.push(transform * translation({0.17f * t, 0.11f * t, 0.60f}) * scaling({0.13f, 0.24f, 0.20f}), 0xB89A3C,
                   Shape::Cylinder); // grenades
        }
        h.push(transform * translation({0.0f, 0.0f, -0.66f}) * scaling({0.86f, 0.90f, 0.52f}), 0x39422A); // backpack
    } else if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.56f, 0.46f}) * scaling({0.86f, 0.38f, 0.18f}), 0x4A3A1C, Shape::Bevel, true); // goggles
        for (float side : {0.52f, -0.52f}) {
            h.push(transform * translation({side, -0.75f, 0.0f}) * scaling({0.16f, 0.90f, 0.46f}), 0x23271B); // ear protection
        }
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.30f, 1.10f}), 0x1D1E21); // glove
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.32f, 0.36f}) * scaling({0.98f, 0.28f, 0.45f}), 0x23271B); // knee pad
    }
}

void addSniperDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.62f, 0.22f, 1.62f}), 0x4B5230); // brim
        h.push(transform * translation({0.0f, -1.20f, -0.50f}) * scaling({1.10f, 1.50f, 0.20f}), 0x55582F); // neck veil
    } else if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.30f, -0.06f}) * scaling({1.30f, 0.50f, 1.40f}), 0x4E5030); // shoulder cape
        for (int i = 0; i < 6; ++i) {
            const float x = -0.50f + 0.20f * static_cast<float>(i);
            const float depth = i % 2 == 0 ? 0.56f : -0.56f;
            const float tilt = 0.25f * static_cast<float>(i % 3 - 1);
            h.push(transform * translation({x, -0.10f - 0.06f * static_cast<float>(i % 2), depth}) * rotationZ(tilt) *
                       scaling({0.16f, 0.55f, 0.10f}),
                   i % 2 == 0 ? 0x6A6A3A : 0x3F4526); // fringes
        }
    } else if (kind == BodyPartKind::UpperArmLeft || kind == BodyPartKind::UpperArmRight) {
        h.push(transform * translation({0.0f, 0.10f, 0.0f}) * scaling({1.30f, 0.70f, 1.30f}), 0x5F6036);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.08f, 0.28f, 1.08f}), 0x2A2B1E); // glove
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.20f, 0.10f}) * scaling({1.20f, 0.40f, 1.20f}), 0x55582F);
    }
}

void addBomberDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.00f, 0.02f}) * scaling({1.10f, 0.92f, 1.18f}), 0x232529);
        for (int i = 0; i < 4; ++i) {
            const float x = -0.32f + 0.213f * static_cast<float>(i);
            h.push(transform * translation({x, -0.04f, 0.62f}) * scaling({0.17f, 0.46f, 0.22f}), 0xA99662);
        }
        h.push(transform * translation({0.0f, 0.10f, 0.66f}) * scaling({0.98f, 0.09f, 0.18f}), 0x16181B);
        h.push(transform * translation({0.0f, -0.20f, 0.66f}) * scaling({0.98f, 0.09f, 0.18f}), 0x16181B);
        h.push(transform * translation({0.0f, 0.24f, 0.66f}) * scaling({0.78f, 0.05f, 0.10f}), 0xD42820);
        h.push(transform * translation({0.0f, -0.04f, 0.72f}) * scaling({0.72f, 0.04f, 0.06f}), 0xE2B224);
        h.push(transform * translation({0.0f, 0.28f, 0.64f}) * scaling({0.26f, 0.20f, 0.18f}), 0x141618);
        h.glow(transform * translation({0.0f, 0.29f, 0.75f}) * scaling({0.12f, 0.10f, 0.06f}), 0xFF2818, 0xFF2818);
        h.push(transform * translation({-0.18f, -0.02f, -0.64f}) * scaling({0.28f, 0.50f, 0.24f}), 0x9C8957);
        h.push(transform * translation({0.18f, -0.02f, -0.64f}) * scaling({0.28f, 0.50f, 0.24f}), 0x9C8957);
        h.push(transform * translation({0.0f, 0.00f, -0.72f}) * scaling({0.76f, 0.08f, 0.12f}), 0x16181B);
    } else if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.35f, 0.0f}) * scaling({1.06f, 0.58f, 1.06f}), 0xA8221B);
        h.push(transform * translation({0.0f, -0.62f, -0.58f}) * rotationX(0.45f) * scaling({0.24f, 1.05f, 0.16f}), 0x8F1B15);
    } else if (kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.30f, 1.10f}), 0x1A1C1F);
        h.push(transform * translation({0.0f, -0.62f, 0.10f}) * scaling({0.46f, 0.36f, 0.36f}), 0x16181B);
        h.glow(transform * translation({0.0f, -0.74f, 0.24f}) * scaling({0.20f, 0.16f, 0.16f}), 0xFF2818, 0xFF2818);
    } else if (kind == BodyPartKind::LowerArmLeft) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.30f, 1.10f}), 0x1A1C1F);
    }
}

void addShieldDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.02f, 0.02f}) * scaling({1.10f, 0.94f, 1.18f}), 0x1C222B);
        h.push(transform * translation({0.0f, 0.04f, -0.58f}) * scaling({0.76f, 0.72f, 0.34f}), 0x171C23);
        h.push(transform * translation({0.0f, 0.50f, -0.02f}) * scaling({0.88f, 0.18f, 0.92f}), 0x151A21);
    } else if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.54f, 0.46f}) * scaling({0.86f, 0.36f, 0.18f}), 0x2A4C66, Shape::Bevel, true);
        h.push(transform * translation({0.0f, 0.06f, 0.50f}) * scaling({0.32f, 0.42f, 0.14f}), 0x13171D);
    } else if (kind == BodyPartKind::UpperArmLeft || kind == BodyPartKind::UpperArmRight) {
        const float side = kind == BodyPartKind::UpperArmLeft ? 0.16f : -0.16f;
        h.push(transform * translation({side, 0.22f, 0.0f}) * scaling({1.24f, 0.52f, 1.20f}), 0x1E252F);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.08f, 0.28f, 1.08f}), 0x141619);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.32f, 0.36f}) * scaling({0.98f, 0.28f, 0.45f}), 0x1A2028);
        h.push(transform * translation({0.0f, -0.34f, 0.0f}) * scaling({1.08f, 0.34f, 1.08f}), 0x14171B);
    }
}

void addPyroDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.02f, 0.03f}) * scaling({1.10f, 0.94f, 1.16f}), 0xE2A816);
        h.push(transform * translation({0.0f, 0.04f, 0.54f}) * scaling({0.82f, 0.72f, 0.16f}), 0x1B1D20);
        h.push(transform * translation({0.0f, 0.24f, 0.62f}) * scaling({0.72f, 0.10f, 0.05f}), 0xF2B818);
        h.push(transform * translation({0.0f, -0.14f, 0.62f}) * scaling({0.72f, 0.10f, 0.05f}), 0xF2B818);
        h.push(transform * translation({0.0f, 0.52f, 0.02f}) * scaling({0.90f, 0.20f, 0.94f}), 0x1E2024);
        for (float sx : {-0.30f, 0.30f}) {
            h.push(transform * translation({sx, 0.08f, 0.0f}) * scaling({0.14f, 0.96f, 1.24f}), 0x181A1D);
        }
        h.push(transform * translation({-0.20f, 0.38f, 0.54f}) * rotationZ(0.28f) * scaling({0.12f, 0.42f, 0.12f}),
               0x17191C, Shape::Cylinder);
    } else if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.26f, 0.02f}) * scaling({1.08f, 1.48f, 1.10f}), 0xE2A816);
        h.push(transform * translation({0.0f, -0.34f, 0.52f}) * scaling({0.90f, 0.78f, 0.22f}), 0x17191C);
        h.push(transform * translation({0.0f, -0.18f, 0.62f}) * scaling({0.80f, 0.48f, 0.10f}), 0x2B2012, Shape::Bevel, true);
        h.push(transform * translation({0.0f, 0.48f, -0.02f}) * scaling({0.26f, 0.18f, 0.96f}), 0x1B1D20);
        for (float sx : {-0.50f, 0.50f}) {
            h.push(transform * translation({sx, -0.60f, 0.36f}) * rotationZ(0.5f * PI) * scaling({0.26f, 0.18f, 0.26f}),
                   0x202226, Shape::Cylinder);
        }
    } else if (kind == BodyPartKind::UpperArmLeft || kind == BodyPartKind::UpperArmRight) {
        const float side = kind == BodyPartKind::UpperArmLeft ? 0.18f : -0.18f;
        h.push(transform * translation({side, 0.22f, 0.0f}) * scaling({1.26f, 0.52f, 1.24f}), 0x1B1D20);
        h.push(transform * translation({side * 1.4f, 0.22f, 0.0f}) * scaling({0.20f, 0.18f, 1.10f}), 0xF0B618);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.26f, 0.0f}) * scaling({1.16f, 0.56f, 1.16f}), 0x17191C);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.32f, 0.38f}) * scaling({1.02f, 0.30f, 0.44f}), 0x17191C);
        h.push(transform * translation({0.0f, -0.24f, 0.0f}) * scaling({1.12f, 0.46f, 1.12f}), 0x191B1E);
        h.push(transform * translation({0.0f, -0.12f, 0.48f}) * scaling({0.84f, 0.10f, 0.10f}), 0xE2A816);
    }
}

void addPhantomDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    constexpr unsigned int DEAD_CYAN = 0x102824;
    if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.45f, -0.02f}) * scaling({1.02f, 1.50f, 1.02f}), 0x12151C);
        h.push(transform * translation({0.0f, -0.22f, 0.52f}) * scaling({0.92f, 0.24f, 0.24f}), 0x1C222D);
        const float nvgX[3] = {-0.28f, 0.0f, 0.28f};
        const float nvgY[3] = {-0.38f, -0.20f, -0.38f};
        for (int n = 0; n < 3; ++n) {
            h.push(transform * translation({nvgX[n], nvgY[n], 0.60f}) * rotationX(0.5f * PI) *
                       scaling({0.24f, 0.28f, 0.24f}),
                   0x151922, Shape::Cylinder);
            h.glow(transform * translation({nvgX[n], nvgY[n], 0.74f}) * rotationX(0.5f * PI) *
                       scaling({0.19f, 0.06f, 0.19f}),
                   n == 1 ? 0x4CFFE0 : 0x26FFAE, DEAD_CYAN, Shape::Cylinder);
        }
    } else if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.04f, 0.03f}) * scaling({1.06f, 0.88f, 1.14f}), 0x1B222E);
        h.push(transform * translation({0.0f, 0.06f, 0.54f}) * scaling({0.78f, 0.64f, 0.14f}), 0x141922);
        h.push(transform * translation({0.0f, 0.48f, 0.04f}) * scaling({0.84f, 0.18f, 0.88f}), 0x11141B);
        h.glow(transform * translation({0.0f, 0.24f, 0.62f}) * scaling({0.24f, 0.045f, 0.04f}), 0x28FFCC, DEAD_CYAN, Shape::Box);
        h.push(transform * translation({0.0f, -0.44f, 0.0f}) * scaling({1.08f, 0.14f, 1.16f}), 0x0F1218);
    } else if (kind == BodyPartKind::UpperArmLeft || kind == BodyPartKind::UpperArmRight) {
        const float side = kind == BodyPartKind::UpperArmLeft ? 0.15f : -0.15f;
        h.push(transform * translation({side, 0.20f, 0.0f}) * scaling({1.16f, 0.46f, 1.14f}), 0x161C26);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, 0.06f, 0.0f}) * scaling({1.14f, 0.56f, 1.14f}), 0x181F2A);
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.06f, 0.28f, 1.06f}), 0x0E1015);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.30f, 0.34f}) * scaling({0.94f, 0.26f, 0.40f}), 0x161B24);
        h.push(transform * translation({0.0f, -0.14f, 0.18f}) * scaling({1.08f, 0.54f, 0.90f}), 0x141820);
    }
}

void addTechnicianDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind, float time) {
    constexpr unsigned int DEAD_BLUE = 0x12262E;
    const bool ledOn = std::fmod(time, 0.85f) < 0.45f;
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.02f, 0.03f}) * scaling({1.10f, 0.92f, 1.18f}), 0x36424B);
        for (int i = -1; i <= 1; ++i) {
            h.push(transform * translation({0.26f * static_cast<float>(i), -0.12f, 0.58f}) * scaling({0.20f, 0.30f, 0.20f}),
                   i == 0 ? 0x8A6F3E : 0x262E36);
        }
        h.push(transform * translation({0.0f, 0.22f, 0.58f}) * scaling({0.58f, 0.10f, 0.06f}), 0xD89820);
        h.push(transform * translation({0.0f, 0.02f, -0.66f}) * scaling({0.84f, 0.88f, 0.48f}), 0x232A32);
        h.push(transform * translation({0.0f, 0.10f, -0.90f}) * scaling({0.64f, 0.52f, 0.14f}), 0x323C46);
        h.glow(transform * translation({-0.18f, 0.26f, -0.97f}) * scaling({0.14f, 0.09f, 0.05f}),
               ledOn ? 0x32E8FF : 0x145066, DEAD_BLUE);
        h.glow(transform * translation({0.18f, 0.26f, -0.97f}) * scaling({0.14f, 0.09f, 0.05f}), 0xFF9C24, DEAD_BLUE);
        h.push(transform * translation({0.30f, 0.85f, -0.74f}) * scaling({0.05f, 1.15f, 0.05f}), 0x16191D, Shape::Cylinder);
        h.glow(transform * translation({0.30f, 1.44f, -0.74f}) * scaling({0.10f, 0.10f, 0.10f}),
               ledOn ? 0x3AF0FF : 0xFF8C1A, DEAD_BLUE, Shape::Cylinder);
        h.push(transform * translation({-0.28f, 0.68f, -0.74f}) * scaling({0.08f, 0.72f, 0.08f}), 0x1D232A, Shape::Cylinder);
    } else if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, 0.06f, 0.50f}) * scaling({0.36f, 0.36f, 0.16f}), 0x1C222A);
        for (float side : {0.52f, -0.52f}) {
            h.push(transform * translation({side, -0.68f, 0.0f}) * scaling({0.16f, 0.82f, 0.44f}), 0x1F252C);
        }
        h.glow(transform * translation({-0.24f, -0.52f, 0.52f}) * scaling({0.42f, 0.26f, 0.12f}), 0x36EAFF, DEAD_BLUE, Shape::Bevel);
        h.push(transform * translation({0.24f, -0.52f, 0.48f}) * scaling({0.38f, 0.26f, 0.14f}), 0x223848, Shape::Bevel, true);
    } else if (kind == BodyPartKind::LowerArmLeft) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.28f, 1.10f}), 0x1B1E22);
        h.push(transform * translation({0.46f, 0.02f, 0.26f}) * rotationY(0.55f) * scaling({0.42f, 0.72f, 1.25f}),
               0x1D232B);
        h.glow(transform * translation({0.64f, 0.02f, 0.34f}) * rotationY(0.55f) * scaling({0.14f, 0.58f, 1.06f}),
               0x2EE8FF, DEAD_BLUE, Shape::Bevel);
        h.glow(transform * translation({0.70f, 0.14f, 0.38f}) * rotationY(0.55f) * scaling({0.06f, 0.12f, 0.72f}),
               0xB8FBFF, DEAD_BLUE, Shape::Box);
    } else if (kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.28f, 1.10f}), 0x1B1E22);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.32f, 0.36f}) * scaling({1.00f, 0.28f, 0.46f}), 0x222830);
        h.push(transform * translation({0.0f, -0.34f, 0.0f}) * scaling({1.08f, 0.34f, 1.08f}), 0x1A1E24);
    }
}

void addCommanderVexDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.02f, 0.02f}) * scaling({1.06f, 0.96f, 1.08f}), 0x1E2530);
        h.push(transform * translation({0.0f, 0.54f, 0.02f}) * scaling({0.90f, 0.24f, 0.94f}), 0x161B23);
        h.push(transform * translation({0.0f, 0.55f, 0.46f}) * scaling({0.70f, 0.22f, 0.14f}), 0x242C38);
        h.push(transform * translation({0.0f, 0.04f, -0.62f}) * scaling({0.88f, 0.92f, 0.40f}), 0x1A2029);
        for (float sx : {-0.28f, 0.28f}) {
            h.push(transform * translation({sx, 0.02f, -0.78f}) * scaling({0.26f, 0.66f, 0.26f}), 0x2A323F, Shape::Cylinder);
            h.push(transform * translation({sx, -0.38f, -0.78f}) * scaling({0.30f, 0.24f, 0.30f}), 0x151920, Shape::Frustum);
        }
        h.push(transform * translation({0.0f, 0.18f, -0.84f}) * scaling({0.34f, 0.42f, 0.08f}), 0x323B48);
        h.push(transform * translation({0.36f, 0.64f, -0.72f}) * scaling({0.045f, 0.66f, 0.045f}), 0x161A20, Shape::Cylinder);
    } else if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, -0.02f, 0.47f}) * scaling({0.94f, 0.92f, 0.20f}), 0x151920);
        h.push(transform * translation({0.0f, 0.30f, 0.54f}) * scaling({0.98f, 0.24f, 0.18f}), 0x262F3C);
        h.push(transform * translation({0.0f, 0.52f, -0.02f}) * scaling({0.26f, 0.20f, 0.98f}), 0x2B3442);
        h.push(transform * translation({0.0f, 0.60f, -0.02f}) * scaling({0.12f, 0.07f, 0.92f}), 0xC8962A);
        if (!h.alive) {
            h.push(transform * translation({0.0f, 0.05f, 0.58f}) * scaling({0.80f, 0.16f, 0.06f}), 0x221614);
        }
        for (int r = -1; r <= 1; ++r) {
            h.push(transform * translation({0.0f, -0.26f + 0.085f * static_cast<float>(r), 0.57f}) *
                       scaling({0.48f, 0.045f, 0.08f}),
                   0x303946);
        }
        for (float sx : {-0.48f, 0.48f}) {
            h.push(transform * translation({sx, -0.20f, 0.28f}) * rotationZ(0.5f * PI) * scaling({0.22f, 0.14f, 0.22f}),
                   0x242C38, Shape::Cylinder);
        }
    } else if (kind == BodyPartKind::Hips) {
        h.push(transform * translation({0.0f, -0.08f, 0.48f}) * scaling({0.66f, 0.94f, 0.18f}), 0x181E27);
        h.push(transform * translation({0.0f, -0.32f, 0.57f}) * scaling({0.56f, 0.12f, 0.05f}), 0xC8962A);
        for (float sx : {-0.54f, 0.54f}) {
            h.push(transform * translation({sx, -0.04f, 0.0f}) * scaling({0.18f, 0.88f, 0.88f}), 0x252D39);
        }
    } else if (kind == BodyPartKind::UpperArmLeft || kind == BodyPartKind::UpperArmRight) {
        const float side = kind == BodyPartKind::UpperArmLeft ? 0.22f : -0.22f;
        h.push(transform * translation({side, 0.24f, 0.0f}) * scaling({1.40f, 0.58f, 1.32f}), 0x1D242E);
        h.push(transform * translation({side * 1.45f, 0.34f, 0.0f}) * scaling({1.18f, 0.24f, 1.22f}), 0x2F3846);
        h.push(transform * translation({side * 1.92f, 0.18f, 0.0f}) * scaling({0.14f, 0.44f, 1.06f}), 0xC8962A);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, 0.08f, 0.0f}) * scaling({1.22f, 0.62f, 1.22f}), 0x222934);
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.12f, 0.28f, 1.12f}), 0x14171D);
    } else if (kind == BodyPartKind::ThighLeft || kind == BodyPartKind::ThighRight) {
        const float side = kind == BodyPartKind::ThighLeft ? 0.46f : -0.46f;
        h.push(transform * translation({side * 0.72f, 0.02f, 0.12f}) * scaling({0.48f, 0.76f, 0.86f}), 0x1E2530);
        h.push(transform * translation({side * 1.18f, 0.0f, 0.0f}) * scaling({0.20f, 0.96f, 0.22f}), 0x4C5664, Shape::Cylinder);
        h.push(transform * translation({side * 1.18f, 0.18f, 0.0f}) * scaling({0.28f, 0.42f, 0.28f}), 0x252D38, Shape::Cylinder);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        const float side = kind == BodyPartKind::ShinLeft ? 0.50f : -0.50f;
        h.push(transform * translation({0.0f, 0.34f, 0.46f}) * scaling({1.02f, 0.32f, 0.30f}), 0x181D25);
        h.push(transform * translation({0.0f, -0.06f, 0.26f}) * scaling({1.16f, 0.68f, 0.86f}), 0x242C38);
        h.push(transform * translation({side, -0.02f, -0.04f}) * scaling({0.20f, 0.94f, 0.20f}), 0x525D6C, Shape::Cylinder);
        h.push(transform * translation({0.0f, -0.32f, 0.54f}) * scaling({0.80f, 0.10f, 0.08f}), 0xC8962A);
    } else if (kind == BodyPartKind::FootLeft || kind == BodyPartKind::FootRight) {
        h.push(transform * translation({0.0f, -0.04f, 0.36f}) * scaling({1.10f, 0.88f, 0.42f}), 0x252D38);
        h.push(transform * translation({0.0f, -0.18f, -0.32f}) * scaling({0.88f, 0.52f, 0.38f}), 0x1B212A);
    }
}

void addSoldierDetails(const EnemyPartHelper& h, const Mat4& transform, BodyPartKind kind) {
    if (kind == BodyPartKind::Chest) {
        h.push(transform * translation({0.0f, 0.02f, 0.02f}) * scaling({1.08f, 0.88f, 1.16f}), 0x5D4530);
        for (int i = -1; i <= 1; ++i) {
            h.push(transform * translation({0.25f * static_cast<float>(i), -0.10f, 0.58f}) * scaling({0.20f, 0.32f, 0.22f}),
                   0x463424);
        }
        h.push(transform * translation({0.0f, 0.04f, -0.58f}) * scaling({0.66f, 0.66f, 0.34f}), 0x3C352B);
        h.push(transform * translation({0.26f, 0.46f, -0.62f}) * scaling({0.04f, 0.62f, 0.06f}), 0x1A1B1C, Shape::Cylinder);
    } else if (kind == BodyPartKind::Helmet) {
        h.push(transform * translation({0.0f, 0.04f, 0.50f}) * scaling({0.30f, 0.46f, 0.16f}), 0x17191B);
        h.push(transform * translation({0.0f, -0.56f, 0.46f}) * scaling({0.86f, 0.38f, 0.18f}), 0x1B2D3B, Shape::Bevel, true);
    } else if (kind == BodyPartKind::LowerArmLeft || kind == BodyPartKind::LowerArmRight) {
        h.push(transform * translation({0.0f, -0.42f, 0.0f}) * scaling({1.10f, 0.30f, 1.10f}), 0x1D1E21);
    } else if (kind == BodyPartKind::ShinLeft || kind == BodyPartKind::ShinRight) {
        h.push(transform * translation({0.0f, 0.32f, 0.36f}) * scaling({0.98f, 0.28f, 0.45f}), 0x1E2022);
        h.push(transform * translation({0.0f, -0.34f, 0.0f}) * scaling({1.08f, 0.34f, 1.08f}), 0x1A1B1D);
    }
}

} // namespace

namespace scene_internal {

void addEnemyPart(std::vector<Instance>& world, const Mat4& transform, BodyPartKind kind, EnemyType type, bool dummy,
                  bool armoredDummy, bool hasHelmet, unsigned int baseColor, float flash, bool alive,
                  float fade, float time, bool gasMask, float frost) {
    const EnemyPartHelper h{world, flash, alive, fade, frost};

    h.push(transform, baseColor, Shape::Bevel);

    if (dummy) {
        if (armoredDummy && kind == BodyPartKind::Chest) {
            h.push(transform * translation({0.0f, 0.02f, 0.08f}) * scaling({1.06f, 0.88f, 1.12f}), 0x223654);
        }
        return;
    }

    switch (type) {
    case EnemyType::Armored: addArmoredDetails(h, transform, kind, hasHelmet); break;
    case EnemyType::Rusher: addRusherDetails(h, transform, kind); break;
    case EnemyType::Juggernaut: addJuggernautDetails(h, transform, kind, hasHelmet); break;
    case EnemyType::Infiltrator: addInfiltratorDetails(h, transform, kind); break;
    case EnemyType::Grenadier: addGrenadierDetails(h, transform, kind); break;
    case EnemyType::Sniper: addSniperDetails(h, transform, kind); break;
    case EnemyType::Bomber: addBomberDetails(h, transform, kind); break;
    case EnemyType::Shieldbearer: addShieldDetails(h, transform, kind); break;
    case EnemyType::Pyro: addPyroDetails(h, transform, kind); break;
    case EnemyType::Phantom: addPhantomDetails(h, transform, kind); break;
    case EnemyType::Technician: addTechnicianDetails(h, transform, kind, time); break;
    case EnemyType::CommanderVex: addCommanderVexDetails(h, transform, kind); break;
    case EnemyType::Soldier:
    default: addSoldierDetails(h, transform, kind); break;
    }

    // v3.0 Chaos Mutator: Toxic Fog — every regular/specialist enemy wears a tactical 3D gas mask.
    if (gasMask && type != EnemyType::CommanderVex && kind == BodyPartKind::Head) {
        // Rubber face seal covering nose & lower face
        h.push(transform * translation({0.0f, -0.10f, 0.44f}) * scaling({0.94f, 0.64f, 0.28f}),
               0x181C21, Shape::Bevel);
        // Central respirator snout
        h.push(transform * translation({0.0f, -0.22f, 0.64f}) * rotationX(0.5f * PI) * scaling({0.36f, 0.30f, 0.34f}),
               0x222830, Shape::Cylinder);
        // Dual angled filter canisters on cheeks + toxic-green seal rings
        for (float sx : {-0.46f, 0.46f}) {
            const float ang = sx > 0.0f ? -0.45f : 0.45f;
            const Mat4 canBase = transform * translation({sx, -0.22f, 0.56f}) * rotationZ(ang);
            h.push(canBase * scaling({0.28f, 0.24f, 0.28f}), 0x2A323A, Shape::Cylinder);
            h.push(canBase * translation({0.0f, -0.06f, 0.0f}) * scaling({0.30f, 0.06f, 0.30f}),
                   0x58E050, Shape::Cylinder, true);
        }
        // Twin circular dark-green tinted goggle eyepieces + strap
        h.push(transform * translation({0.0f, 0.12f, 0.02f}) * scaling({1.06f, 0.14f, 1.04f}), 0x161A20);
        for (float sx : {-0.22f, 0.22f}) {
            const Mat4 eyeM = transform * translation({sx, 0.12f, 0.50f}) * rotationX(0.5f * PI);
            h.push(eyeM * scaling({0.32f, 0.12f, 0.32f}), 0x1B2228, Shape::Cylinder);
            h.push(eyeM * translation({0.0f, 0.05f, 0.0f}) * scaling({0.23f, 0.06f, 0.23f}),
                   0x52F084, Shape::Cylinder, true);
        }
    }
}

void addShield(std::vector<Instance>& world, const SoldierState& soldier) {
    const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
    const float flash = soldier.hitFlash;
    auto steel = [&](const Mat4& m, unsigned int color, Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(m, brighten(color, 0.45f * flash), InstanceKind::Warm, shape));
    };

    constexpr unsigned int PLATE = 0x1C2128;
    constexpr unsigned int FRAME = 0x2B333E;
    steel(sg.plateBottom, PLATE);
    steel(sg.plateTop, PLATE);
    steel(sg.plateLeft, PLATE);
    steel(sg.plateRight, PLATE);

    const Mat4& r = sg.frame;
    steel(r * translation({0.0f, 0.345f, 0.030f}) * scaling({0.58f, 0.032f, 0.012f}), FRAME);
    steel(r * translation({0.0f, 0.612f, 0.030f}) * scaling({0.58f, 0.026f, 0.012f}), FRAME);
    steel(r * translation({0.0f, -0.635f, 0.030f}) * scaling({0.58f, 0.045f, 0.012f}), FRAME);
    steel(r * translation({0.0f, 0.14f, 0.030f}) * scaling({0.56f, 0.075f, 0.008f}), 0x2E6DA4);
    steel(r * translation({0.0f, 0.075f, 0.030f}) * scaling({0.42f, 0.022f, 0.008f}), 0xD4DCE4);
    steel(r * translation({0.0f, -0.30f, 0.030f}) * scaling({0.48f, 0.028f, 0.010f}), FRAME);
    steel(r * translation({0.06f, 0.04f, -0.055f}) * scaling({0.045f, 0.24f, 0.055f}), 0x13161A);

    if (soldier.shieldWindow) {
        world.push_back(makeInstance(sg.window, 0x6EBEE0, InstanceKind::Glass, Shape::Bevel));
        world.push_back(makeInstance(r * translation({-0.04f, 0.48f, 0.017f}) * rotationZ(0.62f) *
                                         scaling({0.024f, 0.15f, 0.004f}),
                                     0xB6E6FA, InstanceKind::Glass, Shape::Bevel));
    } else {
        world.push_back(makeInstance(r * translation({0.115f, 0.395f, 0.0f}) * rotationZ(-0.35f) *
                                         scaling({0.045f, 0.040f, 0.014f}),
                                     0x5FA8C4, InstanceKind::Glass, Shape::Wedge));
        world.push_back(makeInstance(r * translation({-0.115f, 0.395f, 0.0f}) * rotationZ(0.35f) *
                                         scaling({0.045f, 0.040f, 0.014f}),
                                     0x5FA8C4, InstanceKind::Glass, Shape::Wedge));
    }
}

} // namespace scene_internal

namespace {

constexpr const char* MG_BUILD = "barrel=barrel_heavy,magazine=mag_drum,underbarrel=bipod";
constexpr float ENEMY_WEAPON_LENGTH[ENEMY_TYPE_COUNT] = {0.80f, 0.86f, 0.95f, 1.04f, 0.74f, 0.68f, 1.16f,
                                                    0.0f,  0.28f, 0.92f, 0.0f,  0.68f, 1.12f, 0.0f};
static_assert(std::size(ENEMY_WEAPON_LENGTH) == ENEMY_TYPE_COUNT, "Every enemy type needs a weapon length");
constexpr const char* MP_BUILD = "muzzle=silencer";
constexpr const char* ENGINEER_MP_BUILD = "optic=red_dot";

const std::vector<WeaponPart>& enemyWeapon(const Values* values, EnemyType type) {
    static std::uint64_t builtFor = 0;
    static bool built = false;
    static std::vector<WeaponPart> models[ENEMY_TYPE_COUNT];
    const std::uint64_t sum = values ? values->checksum : 0;
    if (!built || builtFor != sum) {
        built = true;
        builtFor = sum;
        WeaponPose pose;
        pose.hands = false;
        for (int i = 0; i < ENEMY_TYPE_COUNT; ++i) {
            if (i == static_cast<int>(EnemyType::Bomber) || i == static_cast<int>(EnemyType::Phantom) ||
                i == static_cast<int>(EnemyType::K9)) {
                models[i].clear();
                continue;
            }
            if (i == static_cast<int>(EnemyType::Juggernaut)) {
                buildEnemyMinigunBody(models[i]);
                continue;
            }
            if (i == static_cast<int>(EnemyType::Pyro)) {
                models[i].clear();
                models[i].push_back(WeaponPart{scaling({0.09f, 0.16f, 0.92f}), 0x4A523B, InstanceKind::WeaponSteel,
                                              Shape::Bevel});
                continue;
            }
            if (i == static_cast<int>(EnemyType::CommanderVex)) {
                models[i].clear();
                models[i].push_back(WeaponPart{scaling({0.095f, 0.125f, 0.44f}), 0x1B2028, InstanceKind::WeaponSteel,
                                              Shape::Bevel});
                models[i].push_back(WeaponPart{translation({0.0f, 0.042f, 0.41f}) * rotationX(0.5f * PI) *
                                                  scaling({0.044f, 0.32f, 0.044f}),
                                              0x242A32, InstanceKind::WeaponSteel, Shape::Cylinder});
                models[i].push_back(WeaponPart{translation({0.0f, -0.032f, 0.34f}) * rotationX(0.5f * PI) *
                                                  scaling({0.056f, 0.38f, 0.056f}),
                                              0x191E26, InstanceKind::WeaponSteel, Shape::Cylinder});
                continue;
            }
            WeaponModel model;
            std::vector<const AttachmentValues*> parts;
            WeaponClass wClass = WeaponClass::AssaultRifle;
            if (i == 1) wClass = WeaponClass::Shotgun;
            if (i == 2 && values) parts = partsOf(*values, buildFromText(MG_BUILD), wClass);
            if (i == static_cast<int>(EnemyType::Juggernaut)) wClass = WeaponClass::Lmg;
            if (i == static_cast<int>(EnemyType::Infiltrator)) {
                wClass = WeaponClass::Smg;
                if (values) parts = partsOf(*values, buildFromText(MP_BUILD), wClass);
            }
            if (i == static_cast<int>(EnemyType::Grenadier)) wClass = WeaponClass::GrenadeLauncher;
            if (i == static_cast<int>(EnemyType::Sniper)) wClass = WeaponClass::Sniper;
            if (i == static_cast<int>(EnemyType::Shieldbearer)) wClass = WeaponClass::Pistol;
            if (i == static_cast<int>(EnemyType::Technician)) {
                wClass = WeaponClass::Smg;
                if (values) parts = partsOf(*values, buildFromText(ENGINEER_MP_BUILD), wClass);
            }
            if (i == static_cast<int>(EnemyType::CommanderVex)) {
                wClass = WeaponClass::Lmg;
                if (values) parts = partsOf(*values, buildFromText(MG_BUILD), wClass);
            }
            buildWeaponModel(parts, pose, model, wClass);
            Vec3 lo{1.0e9f, 1.0e9f, 1.0e9f}, hi{-1.0e9f, -1.0e9f, -1.0e9f};
            for (const WeaponPart& q : model.parts) {
                for (int e = 0; e < 8; ++e) {
                    const Vec3 p = transformPoint(q.transform, {(e & 1) ? 0.5f : -0.5f, (e & 2) ? 0.5f : -0.5f, (e & 4) ? 0.5f : -0.5f});
                    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                }
            }
            const float len = std::max(hi.z - lo.z, 0.01f);
            const float s = ENEMY_WEAPON_LENGTH[i] / len;
            const Vec3 mid = (lo + hi) * 0.5f;
            const Mat4 fit = scaling({s, s, s}) * translation(-mid);
            models[i].clear();
            for (WeaponPart q : model.parts) {
                q.transform = fit * q.transform;
                models[i].push_back(q);
            }
        }
    }
    return models[std::clamp(static_cast<int>(type), 0, ENEMY_TYPE_COUNT - 1)];
}

} // namespace

int enemyWeaponParts(const Values* values, EnemyType type) {
    return static_cast<int>(enemyWeapon(values, type).size());
}

namespace scene_internal {

void drawEnemyWeapon(std::vector<Instance>& instances, const Values* values, EnemyType type, const Mat4& transform,
                     float fade, float spinAngle, float heat, bool pyroTankIntact,
                     bool pyroFlameActive, double gameTime,
                     std::vector<Instance>* noShadow, bool vexOverheated,
                     bool vexWarnLaser) {
    const Vec3 sx{transform.m[0], transform.m[1], transform.m[2]}, sy{transform.m[4], transform.m[5], transform.m[6]}, sz{transform.m[8], transform.m[9], transform.m[10]};
    const Mat4 frame = transform * scaling({1.0f / std::max(length(sx), 1.0e-4f), 1.0f / std::max(length(sy), 1.0e-4f),
                                            1.0f / std::max(length(sz), 1.0e-4f)});
    if (type == EnemyType::CommanderVex) {
        const float wScale = std::clamp(length(sz) / 1.12f, 1.0f, VEX_SCALE_MAX);
        drawVexComboRifle(instances, noShadow, frame * scaling({wScale, wScale, wScale}), vexOverheated,
                          vexWarnLaser, fade, gameTime);
        return;
    }
    if (type == EnemyType::Pyro) {
        if (pyroTankIntact) {
            drawPyroFlamethrowerProp(instances, noShadow, frame, true, pyroFlameActive, fade, gameTime);
        } else {
            for (const WeaponPart& q : enemyWeapon(values, EnemyType::Shieldbearer)) {
                if (fade > 0.0f) instances.push_back(makeFadedInstance(frame * q.transform, q.color, fade, q.shape));
                else instances.push_back(makeInstance(frame * q.transform, q.color, q.kind, q.shape));
            }
        }
        return;
    }
    if (type == EnemyType::Juggernaut) {
        const float jScale = std::clamp(length(sz) / 1.18f, 0.35f, 1.5f);
        drawEnemyMinigun(instances, values, frame * scaling({jScale, jScale, jScale}), fade, spinAngle, heat);
        return;
    }
    const float expectedLen = (type == EnemyType::Pyro) ? (pyroTankIntact ? 0.96f : 0.28f) : 0.80f;
    const float wScale = std::clamp(length(sz) / expectedLen, 0.35f, 1.5f);
    const Mat4 scaledFrame = (std::fabs(wScale - 1.0f) > 0.05f) ? (frame * scaling({wScale, wScale, wScale})) : frame;
    for (const WeaponPart& q : enemyWeapon(values, type)) {
        if (fade > 0.0f) instances.push_back(makeFadedInstance(scaledFrame * q.transform, q.color, fade, q.shape));
        else instances.push_back(makeInstance(scaledFrame * q.transform, q.color, q.kind, q.shape));
    }
}

} // namespace scene_internal

namespace {

constexpr float FIGURE_WEAPON_LENGTH[] = {0.86f, 0.66f, 0.96f, 0.28f, 1.16f, 1.04f, 0.72f, 1.02f, 0.88f,
                                          0.33f, 0.31f, 0.98f, 0.56f, 0.62f, 0.84f, 1.05f, 0.82f, 0.85f, 1.06f, 1.11f,
                                          1.04f, 1.06f, 1.32f, 1.14f, 1.03f};
static_assert(std::size(FIGURE_WEAPON_LENGTH) == WEAPON_COUNT, "Every weapon needs its length in a figure's hand");

const Mat4& fitFigureWeapon(WeaponClass wClass) {
    static Mat4 fit[WEAPON_COUNT];
    static bool done[WEAPON_COUNT] = {};
    const int i = std::clamp(static_cast<int>(wClass), 0, WEAPON_COUNT - 1);
    if (!done[i]) {
        done[i] = true;
        WeaponPose pose;
        pose.hands = false;
        WeaponModel bare;
        buildWeaponModel({}, pose, bare, static_cast<WeaponClass>(i));
        Vec3 lo{1.0e9f, 1.0e9f, 1.0e9f}, hi{-1.0e9f, -1.0e9f, -1.0e9f};
        for (const WeaponPart& q : bare.parts) {
            for (int e = 0; e < 8; ++e) {
                const Vec3 p = transformPoint(q.transform, {(e & 1) ? 0.5f : -0.5f, (e & 2) ? 0.5f : -0.5f, (e & 4) ? 0.5f : -0.5f});
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
            }
        }
        const float s = FIGURE_WEAPON_LENGTH[i] / std::max(hi.z - lo.z, 0.01f);
        fit[i] = scaling({s, s, s}) * translation((lo + hi) * -0.5f);
    }
    return fit[i];
}

struct FigureWeapon {
    std::vector<WeaponPart> boxes;
    Vec3 muzzle{0.0f, 0.02f, 0.52f};
    bool hasSideRail = false;
    Vec3 sideRail;
};

const FigureWeapon& teammateWeapon(const Values* values, int slot, int weaponClass, const std::string* loadoutText,
                                   bool hasLoanerWeapon = false, std::uint32_t loanerWeaponSeed = 0,
                                   const WeaponPose* customPose = nullptr) {
    struct Entry {
        bool built = false;
        const Values* values = nullptr;
        std::uint64_t valuesSum = 0;
        int wClass = -1;
        std::string loadoutText;
        bool hasLoanerWeapon = false;
        std::uint32_t loanerWeaponSeed = 0;
        WeaponPose pose;
        FigureWeapon weapon;
    };
    static Entry cache[MAX_COOP_PLAYERS + 1];
    const WeaponClass wClass = static_cast<WeaponClass>(std::clamp(weaponClass, 0, WEAPON_COUNT - 1));
    const bool loanerActive = values && hasLoanerWeapon && loanerWeaponSeed != 0u;
    const bool withLoadout = !loanerActive && values && loadoutText && !loadoutText->empty() && slot >= 0 && slot < MAX_COOP_PLAYERS;
    const int cacheIdx = (slot >= 0 && slot < MAX_COOP_PLAYERS) ? slot : MAX_COOP_PLAYERS;
    Entry& e = cache[(loanerActive || withLoadout || customPose != nullptr) ? cacheIdx : MAX_COOP_PLAYERS];
    const std::string& text = withLoadout ? *loadoutText : std::string();
    const std::uint64_t sum = values ? values->checksum : 0;
    WeaponPose pose;
    if (customPose) pose = *customPose;
    pose.hands = false;
    if (e.built && e.values == values && e.valuesSum == sum && e.wClass == static_cast<int>(wClass) &&
        e.hasLoanerWeapon == loanerActive && e.loanerWeaponSeed == (loanerActive ? loanerWeaponSeed : 0u) &&
        e.loadoutText == text && e.pose == pose) {
        return e.weapon;
    }
    e.built = true;
    e.values = values;
    e.valuesSum = sum;
    e.wClass = static_cast<int>(wClass);
    e.loadoutText = text;
    e.hasLoanerWeapon = loanerActive;
    e.loanerWeaponSeed = loanerActive ? loanerWeaponSeed : 0u;
    e.pose = pose;
    std::vector<const AttachmentValues*> parts;
    if (loanerActive) {
        const Build loanerBuild = generateRentalWeaponBuild(*values, wClass, loanerWeaponSeed);
        parts = partsOf(*values, loanerBuild, wClass);
    } else if (withLoadout) {
        const Loadout loadout = loadoutFromText(text);
        parts = partsOf(*values, loadout.buildOf(wClass), wClass);
    }
    WeaponModel model;
    buildWeaponModel(parts, pose, model, wClass);
    const Mat4& fit = fitFigureWeapon(wClass);
    e.weapon.boxes.clear();
    for (WeaponPart q : model.parts) {
        q.transform = fit * q.transform;
        e.weapon.boxes.push_back(q);
    }
    e.weapon.muzzle = transformPoint(fit, model.muzzle);
    e.weapon.hasSideRail = model.hasSideRail;
    e.weapon.sideRail = transformPoint(fit, model.sideRail);
    return e.weapon;
}

const FigureWeapon& forbiddenQuadRpgFigure() {
    static FigureWeapon fw;
    static bool built = false;
    if (!built) {
        built = true;
        WeaponPose pose;
        pose.hands = false;
        WeaponModel model;
        buildForbiddenQuadRpg(pose, model);
        const Mat4& fit = fitFigureWeapon(WeaponClass::Rpg);
        fw.boxes.clear();
        for (WeaponPart q : model.parts) {
            q.transform = fit * q.transform;
            fw.boxes.push_back(q);
        }
        fw.muzzle = transformPoint(fit, model.muzzle);
        fw.hasSideRail = model.hasSideRail;
        fw.sideRail = transformPoint(fit, model.sideRail);
    }
    return fw;
}

Vec3 figureGripLocal(WeaponClass wClass) {
    Vec3 bareGrip{0.0f, -0.055f, -0.030f};
    switch (wClass) {
    case WeaponClass::Pistol: bareGrip = {0.0f, -0.050f, -0.025f}; break;
    case WeaponClass::Deagle: bareGrip = {0.0f, -0.060f, -0.022f}; break;
    case WeaponClass::Revolver: bareGrip = {0.0f, -0.056f, -0.030f}; break;
    case WeaponClass::Smg: bareGrip = {0.0f, -0.086f, -0.073f}; break;
    case WeaponClass::P90: bareGrip = {0.0f, -0.044f, 0.052f}; break;
    case WeaponClass::Vector: bareGrip = {0.0f, -0.030f, -0.072f}; break;
    default: break;
    }
    return transformPoint(fitFigureWeapon(wClass), bareGrip);
}

} // namespace

namespace scene_internal {

AkimboFigureFrames applyAkimboFigurePose(FigurePose& pose, const SoldierState& s, const FigureMotion& m,
                                         WeaponClass wClass, float reloadRatio) {
    auto transformOf = [&](BodyPartKind k) -> Mat4& { return pose[static_cast<std::size_t>(k)].world; };

    const Mat4& chest = transformOf(BodyPartKind::Chest);
    const Vec3 bx = normalized({chest.m[0], chest.m[1], chest.m[2]}); // chest left (+X in figure space)
    const Vec3 by = normalized({chest.m[4], chest.m[5], chest.m[6]}); // chest up (+Y)
    const Vec3 bz = normalized({chest.m[8], chest.m[9], chest.m[10]}); // chest forward (+Z)
    const Vec3 chestCenter = positionOf(chest);
    Mat4 chestFrame;
    chestFrame.m[0] = bx.x, chestFrame.m[1] = bx.y, chestFrame.m[2] = bx.z;
    chestFrame.m[4] = by.x, chestFrame.m[5] = by.y, chestFrame.m[6] = by.z;
    chestFrame.m[8] = bz.x, chestFrame.m[9] = bz.y, chestFrame.m[10] = bz.z;
    chestFrame.m[12] = chestCenter.x, chestFrame.m[13] = chestCenter.y, chestFrame.m[14] = chestCenter.z;

    const float bulk = std::clamp(s.figure.bulk, 0.0f, 1.0f);
    const float baseScale = s.figure.bulk > 1.0f ? std::clamp(s.figure.bulk, 1.0f, VEX_SCALE_MAX) : 1.0f;
    const float scale = baseScale * std::clamp(s.figure.scale, 0.25f, 4.0f);
    const float stride = std::clamp(s.figure.stride, 0.0f, 1.0f);
    const float speed = std::hypot(m.move.x, m.move.z);
    const float sprint = m.sprint >= 0.0f ? std::clamp(m.sprint, 0.0f, 1.0f) : smoothstep((speed - 2.6f) / 2.0f);
    const float aim = smoothstep(std::clamp(s.figure.aim, 0.0f, 1.0f)) * (1.0f - 0.55f * sprint);
    const float pitch = std::clamp(m.pitch, -1.0f, 1.0f);
    constexpr float TORSO_PITCH = 0.22f;
    const float weaponSlope = (1.0f - TORSO_PITCH) * pitch * std::clamp(m.aim, 0.0f, 1.0f);

    const bool pistol = isPistol(wClass);
    const Vec3 gripLocal = figureGripLocal(wClass);
    const float bob = (0.014f + 0.018f * sprint) * std::sin(2.0f * s.figure.walkPhase) * stride;
    const float swing = (0.020f + 0.036f * sprint) * std::sin(s.figure.walkPhase) * stride;
    const float rel = reloadRatio > 0.001f
                          ? smoothstep(reloadRatio / 0.16f) * (1.0f - smoothstep((reloadRatio - 0.82f) / 0.18f))
                          : 0.0f;

    const float shoulderWide = (0.24f + 0.15f * bulk) * scale;
    const float shoulderHigh = (0.18f + 0.05f * bulk) * scale;
    const Vec3 shoulderR = chestCenter + bx * -shoulderWide + by * shoulderHigh;
    const Vec3 shoulderL = chestCenter + bx * shoulderWide + by * shoulderHigh;
    const Vec3 right = bx * -1.0f;
    const Vec3 left = bx;

    auto computeHandWeapon = [&](float side, Mat4& outWeapon, Vec3& outHandTarget) {
        // side = -1.0f -> right hand (-bx), side = +1.0f -> left hand (+bx).
        const Vec3 lowPos{side * (pistol ? 0.27f : 0.29f), -0.05f + bob, 0.34f + side * swing};
        const Vec3 aimPos{side * (pistol ? 0.25f : 0.27f), 0.11f + 0.5f * bob, 0.45f + side * 0.4f * swing};
        Vec3 handLocal = lerp(lowPos, aimPos, aim);
        // Sprint: slightly tucked lower-outward with alternating forward swing.
        handLocal = handLocal + Vec3{side * 0.025f, -0.045f, -0.035f + side * 0.035f * std::sin(s.figure.walkPhase)} * sprint;
        // Reload: both hands dip downward and inward toward belt pouches.
        if (rel > 0.001f) {
            handLocal = handLocal + Vec3{-side * 0.06f, -0.14f, -0.08f} * rel;
        }
        const Vec3 shoulderPivot{side * (0.24f + 0.08f * bulk) * scale, 0.13f * scale, 0.02f * scale};
        const float wYaw = side * lerp(0.06f, -0.05f, aim) - side * 0.16f * sprint - side * 0.22f * rel;
        const float wPitch = lerp(0.24f, 0.0f, aim) - 0.22f * sprint + 0.48f * rel;
        const float wRoll = side * (lerp(-0.10f, -0.05f, aim) - 0.20f * sprint + 0.35f * rel);
        const Mat4 base = chestFrame * translation(shoulderPivot) * rotationX(-weaponSlope) *
                          translation(shoulderPivot * -1.0f) * translation(handLocal * scale) *
                          rotationY(wYaw) * rotationX(wPitch) * rotationZ(wRoll);
        outWeapon = base * translation(gripLocal * (-scale));
        if (std::fabs(scale - 1.0f) > 1.0e-3f) {
            outWeapon = outWeapon * scaling({scale, scale, scale});
        }
        outHandTarget = transformPoint(base, {0.0f, 0.0f, 0.0f});
    };

    AkimboFigureFrames frames;
    Vec3 targetRight, targetLeft;
    computeHandWeapon(-1.0f, frames.rightWeapon, targetRight);
    computeHandWeapon(+1.0f, frames.leftWeapon, targetLeft);

    const float wLen = pistol ? 0.28f : 0.62f;
    transformOf(BodyPartKind::Weapon) = frames.rightWeapon * scaling({0.05f * scale, 0.11f * scale, wLen * scale});

    const Vec3 elbowR = right * 0.58f - by * 0.78f - bz * 0.18f;
    const Vec3 elbowL = left * 0.58f - by * 0.78f - bz * 0.18f;
    const float armThickness = 1.0f + 0.72f * bulk;
    setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight), shoulderR, targetRight,
             elbowR, bz, armThickness, scale);
    setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft), shoulderL, targetLeft,
             elbowL, bz, armThickness, scale);
    return frames;
}

bool drawTeammateWeapon(std::vector<Instance>& instances, const Values* values, const TeammateState& m,
                        const std::string* loadoutText, const Mat4& transform, Vec3* railWorld,
                        OverdriveTempWeapon tempWeapon, float muzzleFlashOverride) {
    const float activeFlash = muzzleFlashOverride >= 0.0f ? muzzleFlashOverride : m.muzzleFlash;
    const Vec3 sx{transform.m[0], transform.m[1], transform.m[2]}, sy{transform.m[4], transform.m[5], transform.m[6]}, sz{transform.m[8], transform.m[9], transform.m[10]};
    const Mat4 frame = transform * scaling({1.0f / std::max(length(sx), 1.0e-4f), 1.0f / std::max(length(sy), 1.0e-4f),
                                            1.0f / std::max(length(sz), 1.0e-4f)});
    if (drawTeammateWeaponKsJuggernaut(instances, m, frame, tempWeapon)) return false;
    if (tempWeapon == OverdriveTempWeapon::VexCannon && !m.downed) {
        const bool firing = activeFlash > 0.04f;
        const Mat4 vexFrame = frame * translation({0.0f, -0.02f, 0.14f}) * scaling({0.95f, 0.95f, 0.95f});
        drawVexComboRifle(instances, &instances, vexFrame, firing, firing, 0.0f, static_cast<double>(m.stepPhase));
        if (firing) {
            const float f = std::clamp(activeFlash, 0.0f, 1.0f);
            instances.push_back(makeInstance(vexFrame * translation({0.0f, 0.042f, 0.62f}) *
                                                 scaling({0.18f * f, 0.18f * f, 0.28f * f}),
                                             0xFF7A24, InstanceKind::Emissive));
        }
        return false;
    }
    const WeaponClass wc = static_cast<WeaponClass>(std::clamp(m.activeWeaponKind, 0, WEAPON_COUNT - 1));
    const bool isPea = (tempWeapon == OverdriveTempWeapon::PeaShooter && wc == WeaponClass::Pistol);
    const bool isQuadRpg = (tempWeapon == OverdriveTempWeapon::ForbiddenRpg && wc == WeaponClass::Rpg);
    WeaponPose reloadPose;
    if (m.reloading) fillTeammateReloadWeaponPose(m, reloadPose);
    const FigureWeapon& weapon =
        isQuadRpg ? forbiddenQuadRpgFigure()
                  : teammateWeapon(values, m.slot, m.activeWeaponKind, loadoutText, m.hasRentalWeapon,
                                   m.rentalWeaponSeed, m.reloading ? &reloadPose : nullptr);
    const Mat4 wepFrame = isPea ? (frame * scaling({0.55f, 0.55f, 0.55f})) : frame;
    for (const WeaponPart& q : weapon.boxes) {
        const unsigned int col = isPea ? 0x62D832u : q.color;
        instances.push_back(makeInstance(wepFrame * q.transform, col, q.kind, q.shape));
    }
    if (activeFlash > 0.05f) {
        const float f = std::clamp(activeFlash, 0.0f, 1.0f);
        instances.push_back(makeInstance(wepFrame * translation(weapon.muzzle + Vec3{0.0f, 0.0f, 0.08f}) *
                                             scaling({0.14f * f, 0.14f * f, 0.22f * f}),
                                         0xFFD884, InstanceKind::Emissive));
    }
    if (railWorld && weapon.hasSideRail) *railWorld = transformPoint(wepFrame, weapon.sideRail);
    return weapon.hasSideRail;
}

void addCombatKnife(std::vector<Instance>& dst, const Mat4& gripBase) {
    dst.push_back(makeInstance(gripBase * translation({0.0f, 0.0f, -0.015f}) * scaling({0.022f, 0.032f, 0.105f}),
                               0x1E2126, InstanceKind::WeaponPolymer, Shape::Bevel));
    for (int i = 0; i < 4; ++i) {
        const float z = -0.050f + 0.022f * static_cast<float>(i);
        dst.push_back(makeInstance(gripBase * translation({0.0f, 0.0f, z}) * scaling({0.025f, 0.035f, 0.008f}),
                                   0x2C3038, InstanceKind::WeaponPolymer, Shape::Bevel));
    }
    dst.push_back(makeInstance(gripBase * translation({0.0f, 0.0f, -0.072f}) * scaling({0.024f, 0.033f, 0.016f}),
                               0x2A2E35, InstanceKind::WeaponSteel, Shape::Bevel));
    dst.push_back(makeInstance(gripBase * translation({0.0f, 0.0f, -0.090f}) * rotationZ(0.5f * PI) *
                                   scaling({0.022f, 0.007f, 0.022f}),
                               0x353A42, InstanceKind::WeaponSteel, Shape::Cylinder));
    dst.push_back(makeInstance(gripBase * translation({0.0f, -0.004f, 0.042f}) * rotationX(0.12f) *
                                   scaling({0.030f, 0.054f, 0.012f}),
                               0x171A1F, InstanceKind::WeaponSteel, Shape::Bevel));
    dst.push_back(makeInstance(gripBase * translation({0.0f, 0.016f, 0.058f}) * scaling({0.011f, 0.006f, 0.026f}),
                               0x2A2E34, InstanceKind::WeaponSteel, Shape::Box));
    dst.push_back(makeInstance(gripBase * translation({0.0f, 0.003f, 0.132f}) * scaling({0.007f, 0.030f, 0.168f}),
                               0xB8C2CC, InstanceKind::WeaponBare, Shape::Bevel));
    dst.push_back(makeInstance(gripBase * translation({0.0f, 0.007f, 0.128f}) * scaling({0.0085f, 0.008f, 0.115f}),
                               0x4E5660, InstanceKind::WeaponSteel, Shape::Box));
    dst.push_back(makeInstance(gripBase * translation({0.0f, -0.013f, 0.132f}) * scaling({0.0032f, 0.005f, 0.166f}),
                               0xE6EDF4, InstanceKind::WeaponBare, Shape::Box));
    dst.push_back(makeInstance(gripBase * translation({0.0f, 0.002f, 0.242f}) * rotationX(0.5f * PI) *
                                   scaling({0.0065f, 0.054f, 0.029f}),
                               0xCED6DE, InstanceKind::WeaponBare, Shape::Wedge));
}

const WeaponModel& idleWeaponModel(const Values& values, const Build& build, WeaponClass wClass) {
    struct Entry {
        const Values* values = nullptr;
        std::uint64_t sum = 0;
        WeaponClass wClass = WeaponClass::AssaultRifle;
        Build build;
        WeaponModel model;
        std::uint64_t used = 0;
    };
    constexpr std::size_t SLOTS = 24;
    static std::vector<Entry> cache;
    static std::uint64_t clock = 0;
    if (cache.capacity() < SLOTS) cache.reserve(SLOTS);
    ++clock;
    for (Entry& e : cache) {
        if (e.values == &values && e.sum == values.checksum && e.wClass == wClass && e.build == build) {
            e.used = clock;
            return e.model;
        }
    }
    Entry* dst = nullptr;
    if (cache.size() < SLOTS) {
        dst = &cache.emplace_back();
    } else {
        dst = &*std::min_element(cache.begin(), cache.end(),
                                 [](const Entry& a, const Entry& b) { return a.used < b.used; });
    }
    WeaponPose pose;
    pose.hands = false;
    buildWeaponModel(partsOf(values, build, wClass), pose, dst->model, wClass);
    dst->values = &values;
    dst->sum = values.checksum;
    dst->wClass = wClass;
    dst->build = build;
    dst->used = clock;
    return dst->model;
}

} // namespace scene_internal

void addLobbyFigure(std::vector<Instance>& dst, const Values& values, const Loadout& loadout, Vec3 pos, float yaw,
                    float breathing, const Appearance* appearance) {
    const PlayerVisuals look = playerVisualsFrom(values, appearance ? *appearance : Appearance{});
    SoldierState pseudo;
    pseudo.alive = true;
    pseudo.type = EnemyType::Soldier;
    pseudo.helmet = true;
    pseudo.figure.pos = pos;
    pseudo.figure.yaw = yaw;
    pseudo.figure.walkPhase = 0.6f * std::sin(breathing);
    pseudo.figure.stride = 0.04f;
    pseudo.figure.aim = 0.0f;
    FigurePose pose = computePose(pseudo.figure);
    refineEnemyPose(pose, pseudo, {});

    const WeaponClass wClass = loadout.primary;
    const Build& primBuild = loadout.buildOf(wClass);
    const bool akimbo = isAkimboBuild(values, primBuild, wClass);
    AkimboFigureFrames akFrames{};
    if (akimbo) {
        akFrames = applyAkimboFigurePose(pose, pseudo, {}, wClass, 0.0f);
    }
    const WeaponModel& model = idleWeaponModel(values, primBuild, wClass);
    const Mat4& fit = fitFigureWeapon(wClass);

    for (const FigurePart& part : pose) {
        if (part.kind == BodyPartKind::Weapon) {
            if (akimbo) {
                const Mat4 rightFrame = akFrames.rightWeapon * fit;
                const Mat4 leftFrame = akFrames.leftWeapon * fit;
                for (const WeaponPart& q : model.parts) {
                    dst.push_back(makeInstance(rightFrame * q.transform, q.color, q.kind, q.shape));
                    dst.push_back(makeInstance(leftFrame * q.transform, q.color, q.kind, q.shape));
                }
                continue;
            }
            const Mat4& transform = part.world;
            const Vec3 sx{transform.m[0], transform.m[1], transform.m[2]}, sy{transform.m[4], transform.m[5], transform.m[6]}, sz{transform.m[8], transform.m[9], transform.m[10]};
            const Mat4 frame = transform * scaling({1.0f / std::max(length(sx), 1.0e-4f), 1.0f / std::max(length(sy), 1.0e-4f),
                                                    1.0f / std::max(length(sz), 1.0e-4f)}) * fit;
            for (const WeaponPart& q : model.parts) dst.push_back(makeInstance(frame * q.transform, q.color, q.kind, q.shape));
            continue;
        }
        addPlayerPart(dst, dst, part.world, part.kind, look, false, breathing);
    }
}

} // namespace milly
