#include "core/figures.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

// Figure dimensions in meters.
constexpr float HIP_HEIGHT = 0.92f;
constexpr float THIGH_LEN = 0.42f;
constexpr float SHIN_LEN = 0.42f;
constexpr float LEG_SPACING = 0.095f;
constexpr float SHOULDER_SPACING = 0.25f;
constexpr float SHOULDER_HEIGHT = 0.40f; // above lower edge of torso
constexpr float UPPER_ARM_LEN = 0.30f;

// Walk cycle.
constexpr float LEG_SWING = 0.45f; // how far thighs swing
constexpr float KNEE_BASE = 0.10f;
constexpr float KNEE_BEND = 0.85f;

// A box hanging downward from a joint.
Mat4 hangingBox(const Mat4& joint, float lengthY, float widthX, float depthZ) {
    return joint * translation({0.0f, -lengthY * 0.5f, 0.0f}) * scaling({widthX, lengthY, depthZ});
}

struct LegParts {
    Mat4 thigh, shin, foot;
};

// Dimension of a part depending on bulk: normal at bulk 0, thick at bulk 1 (Juggernaut).
float dim(float bulk, float normal, float thick) {
    return bulk > 0.0f ? normal + (thick - normal) * bulk : normal;
}

// The three parts of a leg at their joints, scaled by bulk.
LegParts legParts(const Mat4& hipJoint, const Mat4& kneeJoint, const Mat4& ankle, float bulk,
                  float widthFactor = 1.0f, float depthFactor = 1.0f) {
    const float thighL = dim(bulk, THIGH_LEN, 0.48f);
    const float shinL = dim(bulk, SHIN_LEN, 0.48f);
    LegParts leg;
    leg.thigh = hangingBox(hipJoint, thighL + 0.02f, dim(bulk, 0.15f, 0.25f) * widthFactor,
                           dim(bulk, 0.16f, 0.26f) * depthFactor);
    leg.shin = hangingBox(kneeJoint, shinL + 0.02f, dim(bulk, 0.125f, 0.205f) * widthFactor,
                          dim(bulk, 0.135f, 0.21f) * depthFactor);
    leg.foot = ankle * translation({0.0f, dim(bulk, -0.035f, -0.045f), dim(bulk, 0.06f, 0.075f)}) *
               scaling({dim(bulk, 0.125f, 0.185f) * widthFactor, dim(bulk, 0.09f, 0.13f),
                        dim(bulk, 0.27f, 0.34f) * depthFactor});
    return leg;
}

// Distance of legs from center: Juggernaut stands wider.
float legSpacing(float bulk) {
    return dim(bulk, LEG_SPACING, 0.145f);
}

// Leg bend when crouched (radians): thigh forward, knee back.
constexpr float CROUCH_THIGH = 1.1f;
constexpr float CROUCH_KNEE = 1.9f;
constexpr float ANKLE_HEIGHT = 0.08f;

// side: +1 = left (+X), -1 = right. phase: walk phase of this leg.
LegParts computeLeg(const Mat4& pelvis, float side, float phase, float stride, float crouch, float bulk,
                    float climb = 0.0f, float widthFactor = 1.0f, float depthFactor = 1.0f) {
    // Positive swing = leg forward. Rotation around +X moves a hanging part backward, hence minus.
    const float walkRatio = 1.0f - climb;
    const float swing = LEG_SWING * std::sin(phase) * stride * walkRatio;
    // Knee bends while the leg swings forward.
    const float knee = KNEE_BASE + KNEE_BEND * std::max(0.0f, std::cos(phase + 0.3f)) * stride * walkRatio;

    // When mantling, the figure alternates raising knees high.
    const float clUp = std::max(0.0f, std::sin(phase));
    const float climbThigh = (0.48f + 0.88f * clUp) * climb;
    const float climbKnee = (0.72f + 1.15f * clUp) * climb;

    const float thighL = dim(bulk, THIGH_LEN, 0.48f);
    const float shinL = dim(bulk, SHIN_LEN, 0.48f);
    const float crouchT = CROUCH_THIGH * crouch * walkRatio, crouchK = CROUCH_KNEE * crouch * walkRatio;
    const float totalT = swing + crouchT + climbThigh;
    const float totalK = knee + crouchK + climbKnee;
    const Mat4 hipJoint =
        pelvis * translation({side * legSpacing(bulk) * widthFactor, 0.0f, 0.0f}) *
        rotationZ(side * 0.10f * climb) * rotationX(-totalT);
    const Mat4 kneeJoint = hipJoint * translation({0.0f, -thighL, 0.0f}) * rotationX(totalK);
    // Foot mostly compensates leg rotation and stays roughly level.
    const Mat4 ankle =
        kneeJoint * translation({0.0f, -shinL, 0.0f}) *
        rotationX(-(knee - swing) * 0.8f - (crouchK - crouchT) - (climbKnee - climbThigh) * 0.65f);
    return legParts(hipJoint, kneeJoint, ankle, bulk, widthFactor, depthFactor);
}

struct TorsoFrame {
    Mat4 pelvis;
    Mat4 torso;
    float bulk = 0.0f;
    float scale = 1.0f;
    bool isVex = false;
};

TorsoFrame computeTorsoFrame(const Figure& figure) {
    const float p = figure.walkPhase;
    const float stride = std::clamp(figure.stride, 0.0f, 1.0f);
    const float flinch = std::clamp(figure.flinch, 0.0f, 1.0f);
    const float crouch = std::clamp(figure.crouch, 0.0f, 1.0f);
    const float bulk = std::clamp(figure.bulk, 0.0f, 1.0f);
    const bool isVex = figure.bulk > 1.0f;
    const float baseScale = isVex ? std::clamp(figure.bulk, 1.0f, VEX_SCALE_MAX) : 1.0f;
    const float scale = baseScale * std::clamp(figure.scale, 0.25f, 4.0f);
    const float climb = std::clamp(figure.climb, 0.0f, 1.0f);
    const float walkRatio = 1.0f - climb;

    // Body dips slightly when both legs are spread apart.
    const float bob = -0.045f * std::sin(p) * std::sin(p) * stride * walkRatio - 0.08f * climb;
    const float thighL = dim(bulk, THIGH_LEN, 0.48f);
    const float shinL = dim(bulk, SHIN_LEN, 0.48f);
    const float ankleH = dim(bulk, ANKLE_HEIGHT, 0.095f);
    const float crouchT = CROUCH_THIGH * crouch * walkRatio, crouchK = CROUCH_KNEE * crouch * walkRatio;
    const float hipHeight =
        ankleH + thighL * std::cos(crouchT) + shinL * std::cos(crouchT - crouchK);
    const Mat4 root = translation({figure.pos.x, figure.pos.y + bob * scale, figure.pos.z}) *
                      rotationY(figure.yaw) * scaling({scale, scale, scale});
    const Mat4 pelvis = root * translation({0.0f, hipHeight, 0.0f});
    const Mat4 torso = pelvis * translation({0.0f, dim(bulk, 0.15f, 0.17f), 0.0f}) *
                       rotationX(0.07f + 0.25f * crouch * walkRatio + 0.24f * climb - 0.30f * flinch) *
                       rotationY((0.10f * stride * walkRatio + 0.12f * climb) * std::sin(p)) *
                       rotationZ(0.10f * flinch + 0.05f * std::sin(p) * climb);
    return {pelvis, torso, bulk, scale, isVex};
}

} // namespace

FigurePose computeK9Pose(const Figure& figure) {
    const float p = figure.walkPhase;
    const float stride = std::clamp(figure.stride, 0.0f, 1.0f);
    const float lunge = std::clamp(figure.aim, 0.0f, 1.0f);
    const float flinch = std::clamp(figure.flinch, 0.0f, 1.0f);
    const float scale = std::clamp(figure.scale, 0.25f, 4.0f);

    // Canine gallop bob & spine pitch: low compact silhouette (~0.62 m shoulder, ~0.77 m head top).
    const float bob = (0.045f * std::sin(2.0f * p) * stride + 0.08f * lunge) * scale;
    const float spinePitch = (-0.10f * std::cos(p) * stride - 0.14f * lunge + 0.18f * flinch);
    const float hipY = 0.45f;

    const Mat4 root = translation({figure.pos.x, figure.pos.y + bob, figure.pos.z}) * rotationY(figure.yaw) *
                      scaling({scale, scale, scale});
    const Mat4 spine = root * translation({0.0f, hipY, 0.0f}) * rotationX(spinePitch);
    const Mat4 chestJoint = spine * translation({0.0f, 0.04f, 0.16f});
    const Mat4 hipJoint = spine * translation({0.0f, 0.01f, -0.22f});
    const Mat4 headJoint =
        chestJoint * translation({0.0f, 0.17f - 0.03f * lunge, 0.26f + 0.05f * lunge}) *
        rotationX(-0.08f + 0.14f * lunge + 0.22f * flinch);

    auto k9Leg = [&](const Mat4& anchor, float sideX, float zOff, float phase, bool front) {
        const float s = std::sin(phase) * stride;
        const float upperSwing = (front ? 0.62f : 0.68f) * s + (front ? 0.28f : -0.22f) * lunge;
        const float kneeBend =
            (front ? -0.35f : 0.42f) + (front ? -0.45f : 0.50f) * std::max(0.0f, std::cos(phase)) * stride;
        const float upperL = 0.23f;
        const float lowerL = 0.23f;
        const Mat4 top = anchor * translation({sideX, -0.02f, zOff}) * rotationX(-upperSwing);
        const Mat4 mid = top * translation({0.0f, -upperL, 0.0f}) * rotationX(kneeBend);
        const Mat4 paw = mid * translation({0.0f, -lowerL, 0.03f});
        struct Parts {
            Mat4 upper;
            Mat4 lower;
            Mat4 paw;
        };
        return Parts{
            hangingBox(top, upperL + 0.02f, 0.085f, 0.105f),
            hangingBox(mid, lowerL, 0.070f, 0.080f),
            paw * scaling({0.075f, 0.055f, 0.11f}),
        };
    };

    // Galloping phase offsets: front pair slightly offset, hind pair opposing.
    const auto frontL = k9Leg(chestJoint, +0.115f, 0.10f, p, true);
    const auto frontR = k9Leg(chestJoint, -0.115f, 0.10f, p + 0.65f, true);
    const auto rearL = k9Leg(hipJoint, +0.115f, -0.06f, p + PI, false);
    const auto rearR = k9Leg(hipJoint, -0.115f, -0.06f, p + PI + 0.65f, false);

    FigurePose pose;
    int i = 0;
    auto part = [&](BodyPartKind kind, const Mat4& world) {
        pose[static_cast<std::size_t>(i++)] = FigurePart{kind, world};
    };

    // Head + snout combined into a crisp low headshot box (top ~0.77 m at scale 1).
    part(BodyPartKind::Head, headJoint * translation({0.0f, 0.02f, 0.06f}) * scaling({0.19f, 0.19f, 0.28f}));
    // Nested positive-size Helmet box (ignored by hitscan for K9; safe for ragdoll).
    part(BodyPartKind::Helmet, headJoint * translation({0.0f, 0.02f, 0.02f}) * scaling({0.04f, 0.04f, 0.04f}));
    // Compact horizontal canine torso (ribcage + harness).
    part(BodyPartKind::Chest, chestJoint * translation({0.0f, 0.03f, 0.0f}) * scaling({0.28f, 0.28f, 0.42f}));
    // Hindquarters / pelvis.
    part(BodyPartKind::Hips, hipJoint * translation({0.0f, 0.02f, 0.0f}) * scaling({0.25f, 0.24f, 0.34f}));
    // Front legs mapped to Arm slots.
    part(BodyPartKind::UpperArmLeft, frontL.upper);
    part(BodyPartKind::LowerArmLeft, frontL.lower);
    part(BodyPartKind::UpperArmRight, frontR.upper);
    part(BodyPartKind::LowerArmRight, frontR.lower);
    // Hind legs mapped to Leg slots.
    part(BodyPartKind::ThighLeft, rearL.upper);
    part(BodyPartKind::ShinLeft, rearL.lower);
    part(BodyPartKind::FootLeft, rearL.paw);
    part(BodyPartKind::ThighRight, rearR.upper);
    part(BodyPartKind::ShinRight, rearR.lower);
    part(BodyPartKind::FootRight, rearR.paw);
    // Nested positive-size Weapon box inside chest (always skipped in hitscan, valid Jolt box for ragdoll).
    part(BodyPartKind::Weapon, chestJoint * scaling({0.05f, 0.05f, 0.05f}));
    return pose;
}

FigurePose computePose(const Figure& figure) {
    if (figure.quadruped) return computeK9Pose(figure);
    const float p = figure.walkPhase;
    const float stride = std::clamp(figure.stride, 0.0f, 1.0f);
    const float aim = std::clamp(figure.aim, 0.0f, 1.0f);
    const float flinch = std::clamp(figure.flinch, 0.0f, 1.0f);
    const float crouch = std::clamp(figure.crouch, 0.0f, 1.0f);
    const float climb = std::clamp(figure.climb, 0.0f, 1.0f);
    const float walkRatio = 1.0f - climb;
    const TorsoFrame tf = computeTorsoFrame(figure);
    const float bulk = tf.bulk;
    const float wF = tf.isVex ? VEX_WIDTH_FACTOR : 1.0f;
    const float dF = tf.isVex ? VEX_DEPTH_FACTOR : 1.0f;
    const float aF = tf.isVex ? 1.15f : 1.0f;
    const Mat4& pelvis = tf.pelvis;
    const Mat4& torso = tf.torso;
    const Mat4 headJoint = torso * translation({0.0f, dim(bulk, 0.47f, 0.55f), 0.0f}) *
                           rotationX(-0.07f - 0.34f * climb + 0.20f * flinch);

    // Arms hold the weapon in front of the body; when mantling, they reach upward alternately.
    const float armBob = 0.04f * std::sin(2.0f * p) * stride * walkRatio;
    const float shoulderDist = dim(bulk, SHOULDER_SPACING, 0.39f) * wF;
    const float shoulderH = dim(bulk, SHOULDER_HEIGHT, 0.47f);
    const float upperArmL = dim(bulk, UPPER_ARM_LEN, 0.34f);
    const float lowerArmL = dim(bulk, 0.30f, 0.34f);
    const float reachR = std::sin(p), reachL = -reachR;
    const float shoulderRX = lerp(-0.70f - 0.45f * aim + armBob, -2.45f + 0.32f * reachR, climb);
    const float elbowRX = lerp(-1.05f - 0.25f * aim, -0.45f - 0.30f * std::max(0.0f, -reachR), climb);
    const float shoulderLX = lerp(-1.05f - 0.35f * aim + armBob, -2.45f + 0.32f * reachL, climb);
    const float elbowLX = lerp(-0.55f, -0.45f - 0.30f * std::max(0.0f, -reachL), climb);
    const Mat4 shoulderRight =
        torso * translation({-shoulderDist, shoulderH, 0.0f}) * rotationZ(lerp(0.22f, 0.26f, climb)) *
        rotationX(shoulderRX);
    const Mat4 elbowRight = shoulderRight * translation({0.0f, -upperArmL, 0.0f}) * rotationX(elbowRX);
    const Mat4 shoulderLeft =
        torso * translation({shoulderDist, shoulderH, 0.0f}) * rotationZ(lerp(-0.40f, -0.26f, climb)) *
        rotationX(shoulderLX);
    const Mat4 elbowLeft = shoulderLeft * translation({0.0f, -upperArmL, 0.0f}) * rotationX(elbowLX);

    const LegParts legLeft = computeLeg(pelvis, +1.0f, p, stride, crouch, bulk, climb, wF, dF);
    const LegParts legRight = computeLeg(pelvis, -1.0f, p + PI, stride, crouch, bulk, climb, wF, dF);

    FigurePose pose;
    int i = 0;
    auto part = [&](BodyPartKind kind, const Mat4& world) { pose[static_cast<std::size_t>(i++)] = FigurePart{kind, world}; };

    part(BodyPartKind::Head, headJoint * translation({0.0f, dim(bulk, 0.11f, 0.12f), 0.0f}) *
                                 scaling({dim(bulk, 0.20f, 0.22f), dim(bulk, 0.22f, 0.24f), dim(bulk, 0.21f, 0.23f)}));
    // Helmet sits as a flat cap normally; Juggernaut (bulk 1) has a full-face bomb-suit helmet.
    part(BodyPartKind::Helmet, headJoint * translation({0.0f, dim(bulk, 0.195f, 0.115f), dim(bulk, -0.005f, 0.0f)}) *
                                   scaling({dim(bulk, 0.24f, 0.35f), dim(bulk, 0.11f, 0.35f), dim(bulk, 0.25f, 0.35f)}));
    part(BodyPartKind::Chest, torso * translation({0.0f, dim(bulk, 0.23f, 0.27f), 0.0f}) *
                                  scaling({dim(bulk, 0.40f, 0.62f) * wF, dim(bulk, 0.48f, 0.58f),
                                           dim(bulk, 0.23f, 0.42f) * dF}));
    part(BodyPartKind::Hips, pelvis * translation({0.0f, dim(bulk, 0.07f, 0.055f), 0.0f}) *
                                 scaling({dim(bulk, 0.34f, 0.52f) * wF, dim(bulk, 0.22f, 0.31f),
                                          dim(bulk, 0.20f, 0.36f) * dF}));
    const float upperArmW = dim(bulk, 0.11f, 0.20f) * aF, upperArmD = dim(bulk, 0.12f, 0.21f) * aF;
    const float lowerArmW = dim(bulk, 0.095f, 0.155f) * aF, lowerArmD = dim(bulk, 0.10f, 0.16f) * aF;
    part(BodyPartKind::UpperArmLeft, hangingBox(shoulderLeft, upperArmL + 0.02f, upperArmW, upperArmD));
    part(BodyPartKind::LowerArmLeft, hangingBox(elbowLeft, lowerArmL, lowerArmW, lowerArmD));
    part(BodyPartKind::UpperArmRight, hangingBox(shoulderRight, upperArmL + 0.02f, upperArmW, upperArmD));
    part(BodyPartKind::LowerArmRight, hangingBox(elbowRight, lowerArmL, lowerArmW, lowerArmD));
    part(BodyPartKind::ThighLeft, legLeft.thigh);
    part(BodyPartKind::ShinLeft, legLeft.shin);
    part(BodyPartKind::FootLeft, legLeft.foot);
    part(BodyPartKind::ThighRight, legRight.thigh);
    part(BodyPartKind::ShinRight, legRight.shin);
    part(BodyPartKind::FootRight, legRight.foot);
    part(BodyPartKind::Weapon,
         torso * translation({dim(bulk, -0.09f, -0.18f) * wF,
                              dim(bulk, 0.21f, 0.10f) + dim(bulk, 0.17f, 0.06f) * aim,
                              dim(bulk, 0.40f, 0.56f) + 0.04f * aim + (tf.isVex ? 0.04f : 0.0f)}) *
             scaling({dim(bulk, 0.055f, 0.16f), dim(bulk, 0.13f, 0.20f), dim(bulk, 0.80f, 1.18f)}));
    return pose;
}

namespace {

// How far a leg swings sideways when strafing (radians).
constexpr float SIDE_SWING = 0.125f;

// Like computeLeg, but with movement direction (forward, side). See applyWalkLegs.
LegParts computeWalkLeg(const Mat4& pelvis, float sideSign, float phase, float stride, float crouch, float forward,
                        float side, float bulk, float widthFactor = 1.0f, float depthFactor = 1.0f) {
    const float s = std::sin(phase);
    const float swingFwd = LEG_SWING * s * stride * forward * (forward < 0.0f ? 0.8f : 1.0f);
    const float lateral = SIDE_SWING * stride * (side * s + sideSign * std::fabs(side));
    const float straight = std::clamp(forward, 0.0f, 1.0f);
    const float bend = std::max(0.0f, std::cos(phase + 0.3f)) * stride;
    const float knee = KNEE_BASE + KNEE_BEND * bend * (0.55f + 0.45f * straight);
    const float lift = 0.30f * bend * (1.0f - straight);
    const float swing = swingFwd + lift;

    const float thighL = dim(bulk, THIGH_LEN, 0.48f);
    const float shinL = dim(bulk, SHIN_LEN, 0.48f);
    const float crouchT = CROUCH_THIGH * crouch, crouchK = CROUCH_KNEE * crouch;
    const Mat4 hipJoint = pelvis * translation({sideSign * legSpacing(bulk) * widthFactor, 0.0f, 0.0f}) *
                          rotationZ(lateral) * rotationX(-(swing + crouchT));
    const Mat4 kneeJoint = hipJoint * translation({0.0f, -thighL, 0.0f}) * rotationX(knee + crouchK);
    const Mat4 ankle = kneeJoint * translation({0.0f, -shinL, 0.0f}) *
                       rotationX(-(knee - swing) * 0.8f - (crouchK - crouchT)) * rotationZ(-lateral);
    return legParts(hipJoint, kneeJoint, ankle, bulk, widthFactor, depthFactor);
}

} // namespace

void applyWalkLegs(FigurePose& pose, const Figure& figure, float forward, float side) {
    const float p = figure.walkPhase;
    const float stride = std::clamp(figure.stride, 0.0f, 1.0f);
    const float crouch = std::clamp(figure.crouch, 0.0f, 1.0f);
    const float bulk = std::clamp(figure.bulk, 0.0f, 1.0f);
    const bool isVex = figure.bulk > 1.0f;
    const float baseScale = isVex ? std::clamp(figure.bulk, 1.0f, VEX_SCALE_MAX) : 1.0f;
    const float scale = baseScale * std::clamp(figure.scale, 0.25f, 4.0f);
    const float wF = isVex ? VEX_WIDTH_FACTOR : 1.0f;
    const float dF = isVex ? VEX_DEPTH_FACTOR : 1.0f;
    const float bob = -0.045f * std::sin(p) * std::sin(p) * stride;
    const float thighL = dim(bulk, THIGH_LEN, 0.48f);
    const float shinL = dim(bulk, SHIN_LEN, 0.48f);
    const float ankleH = dim(bulk, ANKLE_HEIGHT, 0.095f);
    const float crouchT = CROUCH_THIGH * crouch, crouchK = CROUCH_KNEE * crouch;
    const float hipHeight =
        ankleH + thighL * std::cos(crouchT) + shinL * std::cos(crouchT - crouchK);
    const Mat4 pelvis = translation({figure.pos.x, figure.pos.y + bob * scale, figure.pos.z}) *
                        rotationY(figure.yaw) * scaling({scale, scale, scale}) *
                        translation({0.0f, hipHeight, 0.0f});

    const LegParts left = computeWalkLeg(pelvis, +1.0f, p, stride, crouch, forward, side, bulk, wF, dF);
    const LegParts right = computeWalkLeg(pelvis, -1.0f, p + PI, stride, crouch, forward, side, bulk, wF, dF);
    auto set = [&](BodyPartKind kind, const Mat4& world) { pose[static_cast<std::size_t>(kind)].world = world; };
    set(BodyPartKind::ThighLeft, left.thigh);
    set(BodyPartKind::ShinLeft, left.shin);
    set(BodyPartKind::FootLeft, left.foot);
    set(BodyPartKind::ThighRight, right.thigh);
    set(BodyPartKind::ShinRight, right.shin);
    set(BodyPartKind::FootRight, right.foot);
}

Figure lerp(const Figure& a, const Figure& b, float t) {
    Figure f;
    f.pos = lerp(a.pos, b.pos, t);
    f.yaw = a.yaw + angleDiff(a.yaw, b.yaw) * t;
    f.walkPhase = lerp(a.walkPhase, b.walkPhase, t);
    f.stride = lerp(a.stride, b.stride, t);
    f.aim = lerp(a.aim, b.aim, t);
    f.flinch = lerp(a.flinch, b.flinch, t);
    f.crouch = lerp(a.crouch, b.crouch, t);
    f.bulk = b.bulk;   // bulk does not interpolate
    f.scale = b.scale; // scale does not interpolate
    f.climb = lerp(a.climb, b.climb, t);
    f.quadruped = b.quadruped;
    return f;
}

ShieldGeometry computeShield(const Figure& figure, float open) {
    const float p = figure.walkPhase;
    const float stride = std::clamp(figure.stride, 0.0f, 1.0f);
    const float crouch = std::clamp(figure.crouch, 0.0f, 1.0f);
    const float o = std::clamp(open, 0.0f, 1.0f);
    const float bob = -0.045f * std::sin(p) * std::sin(p) * stride;
    const float crouchT = CROUCH_THIGH * crouch, crouchK = CROUCH_KNEE * crouch;
    const float hipHeight =
        ANKLE_HEIGHT + THIGH_LEN * std::cos(crouchT) + SHIN_LEN * std::cos(crouchT - crouchK);
    const float crouchDrop = HIP_HEIGHT - hipHeight;

    const Mat4 root =
        translation({figure.pos.x, figure.pos.y + bob - crouchDrop, figure.pos.z}) * rotationY(figure.yaw);
    const Mat4 swing = translation({0.32f, 1.13f, 0.16f}) * rotationY(1.18f * o) * rotationZ(-0.16f * o) *
                       rotationX(0.08f * o) * translation({-0.32f + 0.06f * o, -0.04f * o, 0.23f - 0.05f * o});
    const Mat4 frame = root * swing;

    constexpr float THICKNESS = 0.055f;
    ShieldGeometry sg;
    sg.frame = frame;
    sg.plateBottom = frame * translation({0.0f, -0.15f, 0.0f}) * scaling({0.62f, 1.04f, THICKNESS});
    sg.plateTop = frame * translation({0.0f, 0.63f, 0.0f}) * scaling({0.62f, 0.08f, THICKNESS});
    sg.plateLeft = frame * translation({0.225f, 0.48f, 0.0f}) * scaling({0.17f, 0.22f, THICKNESS});
    sg.plateRight = frame * translation({-0.225f, 0.48f, 0.0f}) * scaling({0.17f, 0.22f, THICKNESS});
    sg.window = frame * translation({0.0f, 0.48f, 0.0f}) * scaling({0.28f, 0.22f, 0.030f});
    return sg;
}

PyroTankGeometry computePyroTank(const Figure& figure) {
    const TorsoFrame tf = computeTorsoFrame(figure);

    PyroTankGeometry tg;
    tg.frame = tf.torso * translation({0.0f, 0.26f, -0.30f});
    tg.box = tg.frame * scaling({0.40f, 0.58f, 0.26f});
    tg.center = transformPoint(tg.frame, {0.0f, 0.0f, 0.0f});
    return tg;
}

DroneGeometry computeTechnicianDrone(const Figure& figure) {
    const float p = figure.walkPhase;
    const float stride = std::clamp(figure.stride, 0.0f, 1.0f);
    const float crouch = std::clamp(figure.crouch, 0.0f, 1.0f);
    const float bob = -0.045f * std::sin(p) * std::sin(p) * stride;
    const float crouchT = CROUCH_THIGH * crouch, crouchK = CROUCH_KNEE * crouch;
    const float hipHeight =
        ANKLE_HEIGHT + THIGH_LEN * std::cos(crouchT) + SHIN_LEN * std::cos(crouchT - crouchK);
    const float hover = 0.05f * std::sin(p * 1.5f);

    const Mat4 root = translation({figure.pos.x, figure.pos.y + bob, figure.pos.z}) * rotationY(figure.yaw);
    DroneGeometry dg;
    dg.frame = root * translation({-0.52f, hipHeight + 1.02f + hover, 0.06f});
    dg.box = dg.frame * scaling({0.42f, 0.28f, 0.42f});
    dg.center = transformPoint(dg.frame, {0.0f, 0.0f, 0.0f});
    return dg;
}

namespace {

VexModuleGeometry vexModuleFromTorso(const Figure& figure, Vec3 localPos, Vec3 size) {
    const TorsoFrame tf = computeTorsoFrame(figure);
    const Mat4 modWorld = tf.torso * translation(localPos);
    const float inv = 1.0f / tf.scale;
    VexModuleGeometry g;
    g.frame = modWorld * scaling({inv, inv, inv});
    g.box = modWorld * scaling(size);
    g.center = transformPoint(modWorld, {0.0f, 0.0f, 0.0f});
    return g;
}

} // namespace

VexModuleGeometry computeVexRocketPod(const Figure& figure) {
    return vexModuleFromTorso(figure, {-0.43f, 0.80f, -0.06f}, {0.26f, 0.23f, 0.45f});
}

VexModuleGeometry computeVexEnergyModule(const Figure& figure, bool left) {
    return vexModuleFromTorso(figure, {left ? 0.76f : -0.76f, 0.68f, -0.02f}, {0.20f, 0.23f, 0.25f});
}

VexModuleGeometry computeVexArmor(const Figure& figure) {
    return vexModuleFromTorso(figure, {0.0f, 0.30f, 0.33f}, {0.68f, 0.46f, 0.10f});
}

} // namespace milly
