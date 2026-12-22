#include "core/physics.h"
#include "core/checksum.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLockInterface.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>

namespace milly {

namespace {

// Collision layers: what collides with what?
namespace Layer {
constexpr JPH::ObjectLayer SOLID = 0;        // static map (blocks characters, ragdolls, and rays)
constexpr JPH::ObjectLayer CORPSE = 1;       // falling ragdolls: collide with map, steps, railings, and each other
constexpr JPH::ObjectLayer CHARACTER = 2;    // player character: collides with map, railings, and smooth stair ramps
constexpr JPH::ObjectLayer RAILING = 3;      // open railings: block characters & ragdolls, not bullets/rays
constexpr JPH::ObjectLayer STAIR_STEP = 4;   // real stair steps: block ragdolls & rays, not player character
constexpr JPH::ObjectLayer STAIR_RAMP = 5;   // smooth stair glide ramp: only for player characters (jitter-free mantling)
constexpr JPH::uint COUNT = 6;
} // namespace Layer

// Rays (bullets, line of sight, grenades, footstep material, mantling) always hit the real map
// including visible stair steps (STAIR_STEP), but never invisible glide ramps (STAIR_RAMP).
class RayLayerFilter final : public JPH::ObjectLayerFilter {
public:
    explicit RayLayerFilter(bool withRailings) : withRailings_(withRailings) {}

    bool ShouldCollide(JPH::ObjectLayer layer) const override {
        if (layer == Layer::SOLID || layer == Layer::STAIR_STEP) return true;
        return withRailings_ && layer == Layer::RAILING;
    }

private:
    bool withRailings_ = false;
};

struct BlockAabb {
    float x0 = 0.0f, x1 = 0.0f;
    float y0 = 0.0f, y1 = 0.0f;
    float z0 = 0.0f, z1 = 0.0f;
};

bool isStairCandidate(const Block& b) {
    if (std::fabs(b.yaw) > 1.0e-4f || std::fabs(b.pitch) > 1.0e-4f) return false;
    if (b.kind == BlockKind::Floor || b.kind == BlockKind::Railing || b.kind == BlockKind::Marker) return false;
    return b.size.x >= 0.10f && b.size.y >= 0.05f && b.size.z >= 0.10f;
}

BlockAabb blockAabb(const Block& b) {
    return {
        b.center.x - 0.5f * b.size.x, b.center.x + 0.5f * b.size.x,
        b.center.y - 0.5f * b.size.y, b.center.y + 0.5f * b.size.y,
        b.center.z - 0.5f * b.size.z, b.center.z + 0.5f * b.size.z,
    };
}

struct DetectedStair {
    std::size_t from = 0; // first step block (inclusive)
    std::size_t to = 0;   // past last step block (exclusive)
    bool alongZ = true;
    float cross0 = 0.0f, cross1 = 0.0f;
    float runBottom = 0.0f, runTop = 0.0f;
    float yBottom = 0.0f, yTop = 0.0f;
};

// Detects contiguous stair flights (>= 3 axis-aligned steps with the same base,
// same width/step depth, and uniform height increment) so the player character glides
// smoothly up an exact invisible wedge instead of bumping over 25 cm edges.
bool detectStairFrom(const std::vector<Block>& blocks, std::size_t start, DetectedStair& out) {
    if (start + 2 >= blocks.size()) return false;
    if (!isStairCandidate(blocks[start]) || !isStairCandidate(blocks[start + 1])) return false;

    constexpr float EPS = 2.0e-3f;
    const BlockAabb a = blockAabb(blocks[start]);
    const BlockAabb b = blockAabb(blocks[start + 1]);
    if (std::fabs(a.y0 - b.y0) > EPS) return false;

    const float dy = b.y1 - a.y1;
    if (std::fabs(dy) < 0.05f || std::fabs(dy) > 0.40f) return false;

    for (bool alongZ : {true, false}) {
        const float qa0 = alongZ ? a.x0 : a.z0;
        const float qa1 = alongZ ? a.x1 : a.z1;
        const float qb0 = alongZ ? b.x0 : b.z0;
        const float qb1 = alongZ ? b.x1 : b.z1;
        if (std::fabs(qa0 - qb0) > EPS || std::fabs(qa1 - qb1) > EPS) continue;
        if (qa1 - qa0 < 0.8f) continue;

        const float ta0 = alongZ ? a.z0 : a.x0;
        const float ta1 = alongZ ? a.z1 : a.x1;
        const float tb0 = alongZ ? b.z0 : b.x0;
        const float tb1 = alongZ ? b.z1 : b.x1;
        const float depth = ta1 - ta0;
        if (depth < 0.15f || depth > 1.20f) continue;
        if (std::fabs((tb1 - tb0) - depth) > EPS) continue;

        int dir = 0;
        if (std::fabs(tb0 - ta1) <= EPS) dir = 1;
        else if (std::fabs(tb1 - ta0) <= EPS) dir = -1;
        else continue;

        std::size_t end = start + 2;
        BlockAabb prev = b;
        while (end < blocks.size() && isStairCandidate(blocks[end])) {
            const BlockAabb c = blockAabb(blocks[end]);
            const float qc0 = alongZ ? c.x0 : c.z0;
            const float qc1 = alongZ ? c.x1 : c.z1;
            const float tc0 = alongZ ? c.z0 : c.x0;
            const float tc1 = alongZ ? c.z1 : c.x1;
            const float vp0 = alongZ ? prev.z0 : prev.x0;
            const float vp1 = alongZ ? prev.z1 : prev.x1;
            const bool adjacent = dir > 0 ? (std::fabs(tc0 - vp1) <= EPS) : (std::fabs(tc1 - vp0) <= EPS);
            if (std::fabs(qc0 - qa0) > EPS || std::fabs(qc1 - qa1) > EPS || std::fabs(c.y0 - a.y0) > EPS ||
                std::fabs((tc1 - tc0) - depth) > EPS || !adjacent || std::fabs((c.y1 - prev.y1) - dy) > EPS) {
                break;
            }
            prev = c;
            ++end;
        }

        if (end - start < 3) continue;

        const BlockAabb& first = a;
        const BlockAabb& last = prev;
        const float te0 = alongZ ? first.z0 : first.x0;
        const float te1 = alongZ ? first.z1 : first.x1;
        const float tl0 = alongZ ? last.z0 : last.x0;
        const float tl1 = alongZ ? last.z1 : last.x1;

        float runBottom = 0.0f, runTop = 0.0f;
        float yBottom = 0.0f, yTop = 0.0f;
        if (dy > 0.0f) {
            yBottom = first.y0;
            yTop = last.y1;
            runBottom = dir > 0 ? te0 : te1;
            runTop = dir > 0 ? tl1 : tl0;
        } else {
            yBottom = last.y0;
            yTop = first.y1;
            runBottom = dir > 0 ? tl1 : tl0;
            runTop = dir > 0 ? te0 : te1;
        }

        const float totalHeight = yTop - yBottom;
        const float totalRun = std::fabs(runTop - runBottom);
        if (totalHeight <= 0.1f || totalRun <= 0.1f) continue;
        // Only walkable stair slopes (<= 48 deg, safely under mMaxSlopeAngle = 50 deg) as glide wedge.
        if (totalHeight / totalRun > std::tan(JPH::DegreesToRadians(48.0f))) continue;

        out = {start, end, alongZ, qa0, qa1, runBottom, runTop, yBottom, yTop};
        return true;
    }
    return false;
}

namespace Broad {
constexpr JPH::BroadPhaseLayer STATIC(0);
constexpr JPH::BroadPhaseLayer MOVING(1);
constexpr JPH::uint COUNT = 2;
} // namespace Broad

// Ragdolls fall slightly faster than real life; feels snappier in-game.
constexpr float CORPSE_GRAVITY = 16.0f;
constexpr float CORPSE_FRICTION = 1.0f; // combined with map (0.2) gives ~0.45

// Weight of individual parts in kg (order matches BodyPartKind).
constexpr float PART_WEIGHT[PARTS_PER_FIGURE] = {5.0f, 1.0f, 26.0f, 12.0f, 2.5f, 2.0f, 2.5f, 2.0f,
                                                 8.0f, 4.0f, 1.5f,  8.0f,  4.0f, 1.5f, 3.5f};

// Joints: which part attaches to which, where (in child unit cube), and how far it may rotate.
enum class JointType : std::uint8_t { Cone, Hinge };
struct Joint {
    BodyPartKind child;
    BodyPartKind parent;
    Vec3 anchor;
    JointType type;
    Vec3 center;         // Cone: center axis in parent part (zero: pose at death)
    float cone = 0.0f;   // Cone: half-cone angle
    float twist = 0.0f;  // Cone: twist around longitudinal axis, +/-
    float min = 0.0f, max = 0.0f; // Hinge
};

constexpr Vec3 SHOULDER_CENTER_LEFT{0.25f, -0.707f, 0.707f}, SHOULDER_CENTER_RIGHT{-0.25f, -0.707f, 0.707f};
constexpr Vec3 HIP_CENTER_LEFT{0.10f, -0.88f, 0.48f}, HIP_CENTER_RIGHT{-0.10f, -0.88f, 0.48f};
const Joint JOINTS[] = {
    {BodyPartKind::Head, BodyPartKind::Chest, {0.0f, -0.5f, 0.0f}, JointType::Cone, {}, 0.60f, 0.70f},
    {BodyPartKind::Chest, BodyPartKind::Hips, {0.0f, -0.5f, 0.0f}, JointType::Cone, {}, 0.45f, 0.35f},
    {BodyPartKind::UpperArmLeft, BodyPartKind::Chest, {0.0f, 0.5f, 0.0f}, JointType::Cone, SHOULDER_CENTER_LEFT, 1.30f, 0.60f},
    {BodyPartKind::LowerArmLeft, BodyPartKind::UpperArmLeft, {0.0f, 0.5f, 0.0f}, JointType::Hinge, {}, 0, 0, -2.60f, 0.05f},
    {BodyPartKind::UpperArmRight, BodyPartKind::Chest, {0.0f, 0.5f, 0.0f}, JointType::Cone, SHOULDER_CENTER_RIGHT, 1.30f, 0.60f},
    {BodyPartKind::LowerArmRight, BodyPartKind::UpperArmRight, {0.0f, 0.5f, 0.0f}, JointType::Hinge, {}, 0, 0, -2.60f, 0.05f},
    {BodyPartKind::ThighLeft, BodyPartKind::Hips, {0.0f, 0.5f, 0.0f}, JointType::Cone, HIP_CENTER_LEFT, 1.15f, 0.50f},
    {BodyPartKind::ShinLeft, BodyPartKind::ThighLeft, {0.0f, 0.5f, 0.0f}, JointType::Hinge, {}, 0, 0, -0.05f, 2.95f},
    {BodyPartKind::FootLeft, BodyPartKind::ShinLeft, {0.0f, 0.39f, -0.22f}, JointType::Hinge, {}, 0, 0, -1.00f, 0.60f},
    {BodyPartKind::ThighRight, BodyPartKind::Hips, {0.0f, 0.5f, 0.0f}, JointType::Cone, HIP_CENTER_RIGHT, 1.15f, 0.50f},
    {BodyPartKind::ShinRight, BodyPartKind::ThighRight, {0.0f, 0.5f, 0.0f}, JointType::Hinge, {}, 0, 0, -0.05f, 2.95f},
    {BodyPartKind::FootRight, BodyPartKind::ShinRight, {0.0f, 0.39f, -0.22f}, JointType::Hinge, {}, 0, 0, -1.00f, 0.60f},
};

// Bullet impulse distribution: part on the hit limb, the rest on chest and hips so the whole body falls
// in the shot direction. Light parts (forearm, foot) are capped at PART_MAX_SPEED so they don't rip out.
constexpr float IMPULSE_TO_PART = 0.4f;
constexpr float IMPULSE_TO_CHEST = 0.4f;
constexpr float IMPULSE_TO_HIPS = 0.2f;
constexpr float PART_MAX_SPEED = 6.0f; // m/s

constexpr JPH::uint JOINT_VELOCITY_STEPS = 24;
constexpr JPH::uint JOINT_POSITION_STEPS = 10;

// Dampen residual limb swinging once the torso rests on the ground.
constexpr float FALLING_LINEAR_DAMPING = 0.25f, FALLING_ANGULAR_DAMPING = 0.75f;
constexpr float RESTING_LINEAR_DAMPING = 3.0f, RESTING_ANGULAR_DAMPING = 5.0f;
constexpr float REST_SPEED = 0.25f;    // m/s: slower counts as torso still
constexpr float REST_ANGULAR = 1.0f;   // rad/s
constexpr int REST_TICKS = 15;         // quarter second

JPH::Vec3 toJolt(Vec3 v) {
    return JPH::Vec3(v.x, v.y, v.z);
}
Vec3 fromJolt(JPH::Vec3Arg v) {
    return {v.GetX(), v.GetY(), v.GetZ()};
}

// Decomposes a transform matrix into position, rotation, and scale.
void decompose(const Mat4& pose, JPH::Vec3& pos, JPH::Quat& rot, Vec3& size) {
    const Vec3 s0{pose.m[0], pose.m[1], pose.m[2]};
    const Vec3 s1{pose.m[4], pose.m[5], pose.m[6]};
    const Vec3 s2{pose.m[8], pose.m[9], pose.m[10]};
    size = {length(s0), length(s1), length(s2)};
    const Vec3 n0 = normalized(s0), n1 = normalized(s1), n2 = normalized(s2);
    const JPH::Mat44 rotMat(JPH::Vec4(n0.x, n0.y, n0.z, 0.0f), JPH::Vec4(n1.x, n1.y, n1.z, 0.0f),
                            JPH::Vec4(n2.x, n2.y, n2.z, 0.0f), JPH::Vec4(0.0f, 0.0f, 0.0f, 1.0f));
    rot = rotMat.GetQuaternion().Normalized();
    pos = JPH::Vec3(pose.m[12], pose.m[13], pose.m[14]);
}

// Axis i (0 = x, 1 = y, 2 = z) of a transform matrix, without scale.
Vec3 axisOf(const Mat4& pose, int i) {
    return normalized(Vec3{pose.m[4 * i], pose.m[4 * i + 1], pose.m[4 * i + 2]});
}

// Rotates v by the shortest rotation that brings `from` onto `to` (both unit length).
Vec3 rotateLikeFromTo(Vec3 v, Vec3 from, Vec3 to) {
    const Vec3 k = cross(from, to);
    const float s = length(k), c = dot(from, to);
    if (s < 1.0e-6f) return c > 0.0f ? v : -v;
    const Vec3 a = k * (1.0f / s);
    return v * c + cross(a, v) * s + a * (dot(a, v) * (1.0f - c));
}

// Angle from u to v around axis a (right-hand rule), u and v perpendicular to a.
float angleAround(Vec3 u, Vec3 v, Vec3 a) {
    return std::atan2(dot(cross(u, v), a), dot(u, v));
}

Mat4 asMat4(JPH::Mat44Arg m) {
    Mat4 r;
    m.StoreFloat4x4(reinterpret_cast<JPH::Float4*>(r.m));
    return r;
}

void joltTrace(const char* format, ...) {
    va_list args;
    va_start(args, format);
    char text[1024];
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    std::fprintf(stderr, "Jolt: %s\n", text);
}

#ifdef JPH_ENABLE_ASSERTS
bool joltAssertFailed(const char* expr, const char* msg, const char* file, JPH::uint line) {
    std::fprintf(stderr, "Jolt assert failed: %s:%u: (%s) %s\n", file, line, expr,
                 msg ? msg : "");
    return true; // break
}
#endif

// Jolt requires one-time registration per process. Multiple worlds share it.
int joltUsers = 0;
void registerJolt() {
    if (joltUsers++ > 0) return;
    JPH::RegisterDefaultAllocator();
    JPH::Trace = joltTrace;
    JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = joltAssertFailed;)
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
}
void unregisterJolt() {
    if (--joltUsers > 0) return;
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
}

struct Corpse {
    JPH::BodyID bodies[PARTS_PER_FIGURE]; // helmet has no separate body
    bool hasBody[PARTS_PER_FIGURE] = {};
    Vec3 sizes[PARTS_PER_FIGURE];
    Mat4 helmetOnHead; // helmet transform relative to head
    std::vector<JPH::Ref<JPH::Constraint>> joints;
    int restTicks = 0;    // how many ticks the torso has been nearly still
    int settleTicks = 0;  // consecutive ticks where all parts are still after damping
    int ageTicks = 0;     // total simulated physics ticks since creation
    bool damped = false;  // stronger damping for resting bodies is active
    bool frozen = false;  // Jolt bodies/constraints released; frozenParts holds final pose
    RagdollParts frozenParts{};
};

} // namespace

struct Physics::Impl {
    JPH::BroadPhaseLayerInterfaceTable broadLayers{Layer::COUNT, Broad::COUNT};
    JPH::ObjectLayerPairFilterTable layerPairs{Layer::COUNT};
    std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> layerVsBroad;
    std::unique_ptr<JPH::TempAllocatorImpl> tempAlloc;
    std::unique_ptr<JPH::JobSystemSingleThreaded> jobSystem;
    std::unique_ptr<JPH::PhysicsSystem> system;

    std::vector<JPH::BodyID> mapBodies;
    std::map<int, JPH::BodyID> extraBodies; // boxes that can disappear again (barrels)
    int nextExtra = 1;

    static constexpr int MAX_CHARACTERS = 10;
    std::array<JPH::Ref<JPH::CharacterVirtual>, MAX_CHARACTERS> characters;
    std::array<bool, MAX_CHARACTERS> crouched{};
    int activeCharacter = 0;
    JPH::RefConst<JPH::Shape> standShape, crouchShape;

    JPH::Ref<JPH::GroupFilterTable> corpseFilter;
    std::map<int, Corpse> corpses; // ordered for deterministic iteration
    int activeRagdolls = 0;        // number of non-frozen ragdolls currently in Jolt
    int nextCorpse = 1;

    JPH::RefConst<JPH::Shape> makeCharacterShape(float height, float radius) const {
        const float half = std::max(0.5f * height - radius, 0.01f);
        JPH::RotatedTranslatedShapeSettings settings(JPH::Vec3(0.0f, 0.5f * height, 0.0f), JPH::Quat::sIdentity(),
                                                     new JPH::CapsuleShape(half, radius));
        return settings.Create().Get();
    }
};

Physics::Physics() {
    // Order matters: Jolt must be registered before any Jolt object is created.
    registerJolt();
    impl_ = std::make_unique<Impl>();
    Impl& i = *impl_;

    i.broadLayers.MapObjectToBroadPhaseLayer(Layer::SOLID, Broad::STATIC);
    i.broadLayers.MapObjectToBroadPhaseLayer(Layer::RAILING, Broad::STATIC);
    i.broadLayers.MapObjectToBroadPhaseLayer(Layer::STAIR_STEP, Broad::STATIC);
    i.broadLayers.MapObjectToBroadPhaseLayer(Layer::STAIR_RAMP, Broad::STATIC);
    i.broadLayers.MapObjectToBroadPhaseLayer(Layer::CORPSE, Broad::MOVING);
    i.broadLayers.MapObjectToBroadPhaseLayer(Layer::CHARACTER, Broad::MOVING);
    i.layerPairs.EnableCollision(Layer::SOLID, Layer::CORPSE);
    i.layerPairs.EnableCollision(Layer::RAILING, Layer::CORPSE);
    i.layerPairs.EnableCollision(Layer::STAIR_STEP, Layer::CORPSE);
    // Ragdolls collide with map geometry, stairs, barricades, and railings, NOT with each other,
    // avoiding O(N^2) Jolt contact islands when many enemies fall in one spot.
    i.layerPairs.EnableCollision(Layer::SOLID, Layer::CHARACTER);
    i.layerPairs.EnableCollision(Layer::RAILING, Layer::CHARACTER);
    i.layerPairs.EnableCollision(Layer::STAIR_RAMP, Layer::CHARACTER);
    i.layerVsBroad = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(i.broadLayers, Broad::COUNT,
                                                                              i.layerPairs, Layer::COUNT);

    i.tempAlloc = std::make_unique<JPH::TempAllocatorImpl>(8 * 1024 * 1024);
    i.jobSystem = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);

    i.system = std::make_unique<JPH::PhysicsSystem>();
    i.system->Init(4096, 0, 8192, 4096, i.broadLayers, *i.layerVsBroad, i.layerPairs);
    i.system->SetGravity(JPH::Vec3(0.0f, -CORPSE_GRAVITY, 0.0f));

    // Parts of the same corpse do not collide with each other.
    i.corpseFilter = new JPH::GroupFilterTable(PARTS_PER_FIGURE);
    for (JPH::uint a = 0; a < PARTS_PER_FIGURE; ++a) {
        for (JPH::uint b = a + 1; b < PARTS_PER_FIGURE; ++b) i.corpseFilter->DisableCollision(a, b);
    }
}

Physics::~Physics() {
    Impl& i = *impl_;
    JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
    for (auto& [id, corpse] : i.corpses) {
        (void)id;
        if (corpse.frozen) continue;
        for (auto& joint : corpse.joints) i.system->RemoveConstraint(joint);
        for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
            if (!corpse.hasBody[t]) continue;
            bodyIface.RemoveBody(corpse.bodies[t]);
            bodyIface.DestroyBody(corpse.bodies[t]);
        }
    }
    i.corpses.clear();
    i.activeRagdolls = 0;
    for (auto& c : i.characters) c = nullptr;
    for (auto& [id, bodyId] : i.extraBodies) {
        (void)id;
        bodyIface.RemoveBody(bodyId);
        bodyIface.DestroyBody(bodyId);
    }
    i.extraBodies.clear();
    for (JPH::BodyID bodyId : i.mapBodies) {
        bodyIface.RemoveBody(bodyId);
        bodyIface.DestroyBody(bodyId);
    }
    i.standShape = nullptr;
    i.crouchShape = nullptr;
    i.corpseFilter = nullptr;
    i.system.reset();
    impl_.reset();
    unregisterJolt();
}

void Physics::buildMap(const std::vector<Block>& blocks) {
    Impl& i = *impl_;
    JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();

    // Detect stair flights and create a smooth solid glide wedge (Layer::STAIR_RAMP) for player characters.
    // Individual steps remain on Layer::STAIR_STEP for bullets, line of sight, grenades, footsteps, and ragdolls.
    std::vector<bool> isStairStep(blocks.size(), false);
    for (std::size_t idx = 0; idx < blocks.size();) {
        DetectedStair stair;
        if (!detectStairFrom(blocks, idx, stair)) {
            ++idx;
            continue;
        }
        const float qMid = 0.5f * (stair.cross0 + stair.cross1);
        const float tMid = 0.5f * (stair.runBottom + stair.runTop);
        const float yMid = 0.5f * (stair.yBottom + stair.yTop);
        const float dq0 = stair.cross0 - qMid, dq1 = stair.cross1 - qMid;
        const float dtB = stair.runBottom - tMid, dtT = stair.runTop - tMid;
        const float dy0 = stair.yBottom - yMid, dy1 = stair.yTop - yMid;

        JPH::Vec3 pos;
        JPH::Vec3 points[6];
        if (stair.alongZ) {
            pos = JPH::Vec3(qMid, yMid, tMid);
            points[0] = JPH::Vec3(dq0, dy0, dtB);
            points[1] = JPH::Vec3(dq1, dy0, dtB);
            points[2] = JPH::Vec3(dq0, dy0, dtT);
            points[3] = JPH::Vec3(dq1, dy0, dtT);
            points[4] = JPH::Vec3(dq0, dy1, dtT);
            points[5] = JPH::Vec3(dq1, dy1, dtT);
        } else {
            pos = JPH::Vec3(tMid, yMid, qMid);
            points[0] = JPH::Vec3(dtB, dy0, dq0);
            points[1] = JPH::Vec3(dtB, dy0, dq1);
            points[2] = JPH::Vec3(dtT, dy0, dq0);
            points[3] = JPH::Vec3(dtT, dy0, dq1);
            points[4] = JPH::Vec3(dtT, dy1, dq0);
            points[5] = JPH::Vec3(dtT, dy1, dq1);
        }
        JPH::ConvexHullShapeSettings wedgeSettings(points, 6, 0.0f);
        const JPH::ShapeSettings::ShapeResult wedgeResult = wedgeSettings.Create();
        if (wedgeResult.IsValid()) {
            JPH::BodyCreationSettings settings(wedgeResult.Get().GetPtr(), pos, JPH::Quat::sIdentity(),
                                               JPH::EMotionType::Static, Layer::STAIR_RAMP);
            i.mapBodies.push_back(bodyIface.CreateAndAddBody(settings, JPH::EActivation::DontActivate));
            for (std::size_t k = stair.from; k < stair.to; ++k) isStairStep[k] = true;
        }
        idx = stair.to;
    }

    for (std::size_t idx = 0; idx < blocks.size(); ++idx) {
        const Block& block = blocks[idx];
        JPH::Vec3 pos;
        JPH::Quat rot;
        Vec3 size;
        decompose(block.modelMatrix(), pos, rot, size);
        const JPH::Vec3 half(0.5f * size.x, 0.5f * size.y, 0.5f * size.z);
        const JPH::ObjectLayer layer =
            block.kind == BlockKind::Railing ? Layer::RAILING
                                             : (isStairStep[idx] ? Layer::STAIR_STEP : Layer::SOLID);
        JPH::BodyCreationSettings settings(new JPH::BoxShape(half, 0.0f), pos, rot, JPH::EMotionType::Static,
                                           layer);
        i.mapBodies.push_back(bodyIface.CreateAndAddBody(settings, JPH::EActivation::DontActivate));
    }
    i.system->OptimizeBroadPhase();
}

int Physics::addBox(const Block& block) {
    Impl& i = *impl_;
    JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
    JPH::Vec3 pos;
    JPH::Quat rot;
    Vec3 size;
    decompose(block.modelMatrix(), pos, rot, size);
    const JPH::Vec3 half(0.5f * size.x, 0.5f * size.y, 0.5f * size.z);
    const JPH::ObjectLayer layer = block.kind == BlockKind::Railing ? Layer::RAILING : Layer::SOLID;
    JPH::BodyCreationSettings settings(new JPH::BoxShape(half, 0.0f), pos, rot, JPH::EMotionType::Static,
                                       layer);
    const int handle = i.nextExtra++;
    i.extraBodies[handle] = bodyIface.CreateAndAddBody(settings, JPH::EActivation::DontActivate);
    return handle;
}

void Physics::removeBox(int handle) {
    Impl& i = *impl_;
    const auto it = i.extraBodies.find(handle);
    if (it == i.extraBodies.end()) return;
    JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
    bodyIface.RemoveBody(it->second);
    bodyIface.DestroyBody(it->second);
    i.extraBodies.erase(it);
}

void Physics::selectCharacter(int slot) {
    impl_->activeCharacter = std::clamp(slot, 0, Impl::MAX_CHARACTERS - 1);
}

void Physics::createCharacter(const CharacterShape& shape, Vec3 pos) {
    createCharacterAtSlot(impl_->activeCharacter, shape, pos);
}

void Physics::createCharacterAtSlot(int slot, const CharacterShape& shape, Vec3 pos) {
    Impl& i = *impl_;
    slot = std::clamp(slot, 0, Impl::MAX_CHARACTERS - 1);
    i.standShape = i.makeCharacterShape(shape.standHeight, shape.radius);
    i.crouchShape = i.makeCharacterShape(shape.crouchHeight, shape.radius);
    i.crouched[static_cast<std::size_t>(slot)] = false;

    JPH::CharacterVirtualSettings settings;
    settings.mShape = i.standShape;
    settings.mMaxSlopeAngle = JPH::DegreesToRadians(50.0f);
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -shape.radius);
    settings.mMass = 80.0f;
    settings.mEnhancedInternalEdgeRemoval = true; // no snagging on seams between boxes
    i.characters[static_cast<std::size_t>(slot)] =
        new JPH::CharacterVirtual(&settings, toJolt(pos), JPH::Quat::sIdentity(), 0, i.system.get());
}

void Physics::removeCharacterAtSlot(int slot) {
    Impl& i = *impl_;
    if (slot < 0 || slot >= Impl::MAX_CHARACTERS) return;
    i.characters[static_cast<std::size_t>(slot)] = nullptr;
    i.crouched[static_cast<std::size_t>(slot)] = false;
}

CharacterMotion Physics::moveCharacter(Vec3 desiredVel, float dt, float gravity) {
    Impl& i = *impl_;
    auto& character = i.characters[static_cast<std::size_t>(i.activeCharacter)];
    if (!character) return {};
    const auto broadFilter = i.system->GetDefaultBroadPhaseLayerFilter(Layer::CHARACTER);
    const auto layerFilter = i.system->GetDefaultLayerFilter(Layer::CHARACTER);
    const JPH::Vec3 prevPos = character->GetPosition();
    const bool wasOnGround = character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;

    // On walkable slopes (ramps & smooth stair wedges), align horizontal desired velocity to the slope plane
    // so uphill walking and sprinting keep full 3D speed instead of slowing by cos^2(angle).
    JPH::Vec3 targetVel = toJolt(desiredVel);
    if (wasOnGround && desiredVel.y <= 0.01f) {
        const JPH::Vec3 groundN = character->GetGroundNormal();
        const float ny = groundN.GetY();
        if (ny > 0.65f && ny < 0.999f) {
            JPH::Vec3 flat(desiredVel.x, 0.0f, desiredVel.z);
            for (const JPH::CharacterContact& c : character->GetActiveContacts()) {
                if (!c.mHadCollision || c.mWasDiscarded || !character->IsSlopeTooSteep(c.mSurfaceNormal)) continue;
                JPH::Vec3 wn = c.mContactNormal;
                wn.SetY(0.0f);
                const float wLenSq = wn.LengthSq();
                if (wLenSq <= 1.0e-12f) continue;
                const float dotW = wn.Dot(flat);
                if (dotW < 0.0f) flat -= (dotW / wLenSq) * wn;
            }
            const float flatSpeed = flat.Length();
            const float uphill = -(flat.GetX() * groundN.GetX() + flat.GetZ() * groundN.GetZ());
            if (flatSpeed > 1.0e-4f && uphill > 1.0e-4f) {
                const JPH::Vec3 sloped(flat.GetX(), uphill / ny, flat.GetZ());
                const float slopedLen = sloped.Length();
                if (slopedLen > 1.0e-4f) targetVel = sloped * (flatSpeed / slopedLen);
            }
        }
    }
    character->SetLinearVelocity(targetVel);

    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mStickToFloorStepDown = JPH::Vec3(0.0f, -0.45f, 0.0f);
    settings.mWalkStairsStepUp = JPH::Vec3(0.0f, 0.42f, 0.0f);
    settings.mWalkStairsMinStepForward = 0.08f;
    settings.mWalkStairsStepForwardTest = 0.22f;
    character->ExtendedUpdate(dt, JPH::Vec3(0.0f, -gravity, 0.0f), settings, broadFilter, layerFilter, {}, {},
                              *i.tempAlloc);

    // When cresting a stair or ramp edge upward (without jumping), snap back onto the top landing
    // if walkable ground lies underneath.
    if (wasOnGround && desiredVel.y <= 0.01f &&
        character->GetGroundState() != JPH::CharacterBase::EGroundState::OnGround) {
        const JPH::RVec3 beforeSnap = character->GetPosition();
        if (character->StickToFloor(settings.mStickToFloorStepDown, broadFilter, layerFilter, {}, {},
                                    *i.tempAlloc)) {
            if (character->GetGroundState() != JPH::CharacterBase::EGroundState::OnGround) {
                character->SetPosition(beforeSnap);
                character->RefreshContacts(broadFilter, layerFilter, {}, {}, *i.tempAlloc);
            }
        }
    }

    CharacterMotion result;
    result.pos = fromJolt(character->GetPosition());
    result.vel = dt > 0.0f ? fromJolt((character->GetPosition() - prevPos) / dt) : Vec3{};
    result.onGround = character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    if (result.onGround) result.groundNormal = fromJolt(character->GetGroundNormal());
    return result;
}

bool Physics::setCrouched(bool crouched) {
    Impl& i = *impl_;
    const std::size_t idx = static_cast<std::size_t>(i.activeCharacter);
    auto& character = i.characters[idx];
    if (!character) return false;
    if (crouched == i.crouched[idx]) return true;
    const JPH::Shape* shape = crouched ? i.crouchShape.GetPtr() : i.standShape.GetPtr();
    const bool ok = character->SetShape(shape, 1.5f * i.system->GetPhysicsSettings().mPenetrationSlop,
                                        i.system->GetDefaultBroadPhaseLayerFilter(Layer::CHARACTER),
                                        i.system->GetDefaultLayerFilter(Layer::CHARACTER), {}, {}, *i.tempAlloc);
    if (ok) i.crouched[idx] = crouched;
    return ok;
}

bool Physics::isCrouched() const {
    return impl_->crouched[static_cast<std::size_t>(impl_->activeCharacter)];
}

void Physics::teleportCharacter(Vec3 pos) {
    Impl& i = *impl_;
    auto& character = i.characters[static_cast<std::size_t>(i.activeCharacter)];
    if (!character) return;
    character->SetPosition(toJolt(pos));
    character->SetLinearVelocity(JPH::Vec3::sZero());
    character->RefreshContacts(i.system->GetDefaultBroadPhaseLayerFilter(Layer::CHARACTER),
                               i.system->GetDefaultLayerFilter(Layer::CHARACTER), {}, {}, *i.tempAlloc);
}

bool Physics::characterFits(Vec3 pos, bool crouched) const {
    const Impl& i = *impl_;
    const JPH::Shape* shape = crouched ? i.crouchShape.GetPtr() : i.standShape.GetPtr();
    // Check a few centimeters above the floor so the floor itself does not count as an obstacle.
    const JPH::Vec3 foot = toJolt(pos) + JPH::Vec3(0.0f, 0.06f, 0.0f);
    const JPH::Mat44 pose = JPH::Mat44::sTranslation(foot + shape->GetCenterOfMass());
    JPH::CollideShapeSettings settings;
    JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> collector;
    i.system->GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sReplicate(1.0f), pose, settings,
                                                 JPH::Vec3::sZero(), collector,
                                                 i.system->GetDefaultBroadPhaseLayerFilter(Layer::CHARACTER),
                                                 i.system->GetDefaultLayerFilter(Layer::CHARACTER));
    return !collector.HadHit();
}

RayHit Physics::raycast(Vec3 origin, Vec3 dir, float maxDistance, bool withRailings) const {
    const Impl& i = *impl_;
    RayHit hit;
    const JPH::RRayCast ray(toJolt(origin), toJolt(dir) * maxDistance);
    JPH::RayCastResult result;
    const RayLayerFilter filter(withRailings);
    const bool didHit = i.system->GetNarrowPhaseQuery().CastRay(
        ray, result, JPH::SpecifiedBroadPhaseLayerFilter(Broad::STATIC), filter);
    if (!didHit) return hit;

    hit.hit = true;
    hit.distance = result.mFraction * maxDistance;
    const JPH::Vec3 pos = ray.GetPointOnRay(result.mFraction);
    hit.pos = fromJolt(pos);
    JPH::BodyLockRead lock(i.system->GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded()) {
        hit.normal = fromJolt(lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, pos));
    } else {
        hit.normal = -dir;
    }
    return hit;
}

int Physics::createRagdoll(const FigurePose& pose, Vec3 vel, int hitPart, Vec3 impulse) {
    Impl& i = *impl_;
    JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
    const int handle = i.nextCorpse++;
    Corpse corpse;

    const int head = static_cast<int>(BodyPartKind::Head);
    const int helmet = static_cast<int>(BodyPartKind::Helmet);
    Mat4 headNoScale;

    for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
        JPH::Vec3 pos;
        JPH::Quat rot;
        Vec3 size;
        decompose(pose[static_cast<std::size_t>(t)].world, pos, rot, size);
        corpse.sizes[t] = size;
        if (t == head) headNoScale = asMat4(JPH::Mat44::sRotationTranslation(rot, pos));
        if (t == helmet) continue; // helmet is rigidly attached to the head

        const JPH::Vec3 half(0.5f * size.x, 0.5f * size.y, 0.5f * size.z);
        const float smallest = std::min({half.GetX(), half.GetY(), half.GetZ()});
        JPH::BodyCreationSettings settings(new JPH::BoxShape(half, std::min(0.02f, 0.4f * smallest)), pos, rot,
                                           JPH::EMotionType::Dynamic, Layer::CORPSE);
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass = PART_WEIGHT[t];
        settings.mLinearDamping = FALLING_LINEAR_DAMPING;
        settings.mAngularDamping = FALLING_ANGULAR_DAMPING;
        settings.mFriction = CORPSE_FRICTION;
        settings.mRestitution = 0.0f;
        settings.mLinearVelocity = toJolt(vel);
        settings.mCollisionGroup = JPH::CollisionGroup(i.corpseFilter, static_cast<JPH::CollisionGroup::GroupID>(handle),
                                                       static_cast<JPH::CollisionGroup::SubGroupID>(t));
        corpse.bodies[t] = bodyIface.CreateAndAddBody(settings, JPH::EActivation::Activate);
        corpse.hasBody[t] = true;
    }

    // Store helmet transform relative to the head.
    Mat4 headInv;
    if (invert(headNoScale, &headInv)) {
        corpse.helmetOnHead = headInv * pose[static_cast<std::size_t>(helmet)].world;
    }

    // Constraints between parts, with limits, in world coordinates as positioned at death.
    const JPH::BodyLockInterfaceNoLock& lock = i.system->GetBodyLockInterfaceNoLock();
    for (const Joint& j : JOINTS) {
        const int c = static_cast<int>(j.child), p = static_cast<int>(j.parent);
        JPH::Body* childBody = lock.TryGetBody(corpse.bodies[c]);
        JPH::Body* parentBody = lock.TryGetBody(corpse.bodies[p]);
        if (!childBody || !parentBody) continue;
        const Mat4& childPose = pose[static_cast<std::size_t>(c)].world;
        const Mat4& parentPose = pose[static_cast<std::size_t>(p)].world;
        const Vec3 anchor = transformPoint(childPose, j.anchor);
        const Vec3 along = normalized(positionOf(childPose) - anchor);

        JPH::Ref<JPH::Constraint> joint;
        if (j.type == JointType::Cone) {
            JPH::SwingTwistConstraintSettings settings;
            settings.mSpace = JPH::EConstraintSpace::WorldSpace;
            settings.mPosition1 = settings.mPosition2 = JPH::RVec3(anchor.x, anchor.y, anchor.z);
            Vec3 center = along;
            if (length(j.center) > 0.0f) {
                const Vec3 m = normalized(j.center);
                center = normalized(axisOf(parentPose, 0) * m.x + axisOf(parentPose, 1) * m.y + axisOf(parentPose, 2) * m.z);
            }
            Vec3 crossAxis = axisOf(childPose, 0);
            crossAxis = normalized(crossAxis - along * dot(crossAxis, along));
            const Vec3 parentCross = normalized(rotateLikeFromTo(crossAxis, along, center));
            const float swing = std::acos(std::clamp(dot(along, center), -1.0f, 1.0f));
            const float cone = std::max(j.cone, swing + 0.05f);
            settings.mTwistAxis1 = toJolt(center);
            settings.mPlaneAxis1 = toJolt(parentCross);
            settings.mTwistAxis2 = toJolt(along);
            settings.mPlaneAxis2 = toJolt(crossAxis);
            settings.mNormalHalfConeAngle = cone;
            settings.mPlaneHalfConeAngle = cone;
            settings.mTwistMinAngle = -j.twist;
            settings.mTwistMaxAngle = j.twist;
            settings.mNumVelocityStepsOverride = JOINT_VELOCITY_STEPS;
            settings.mNumPositionStepsOverride = JOINT_POSITION_STEPS;
            joint = settings.Create(*parentBody, *childBody);
        } else {
            const Vec3 hinge = axisOf(parentPose, 0);
            Vec3 parentAlong = -axisOf(parentPose, 1);
            parentAlong = normalized(parentAlong - hinge * dot(parentAlong, hinge));
            Vec3 childAlong = -axisOf(childPose, 1);
            childAlong = normalized(childAlong - hinge * dot(childAlong, hinge));
            const float current = angleAround(parentAlong, childAlong, hinge);
            JPH::HingeConstraintSettings settings;
            settings.mSpace = JPH::EConstraintSpace::WorldSpace;
            settings.mPoint1 = settings.mPoint2 = JPH::RVec3(anchor.x, anchor.y, anchor.z);
            settings.mHingeAxis1 = settings.mHingeAxis2 = toJolt(hinge);
            settings.mNormalAxis1 = toJolt(parentAlong);
            settings.mNormalAxis2 = toJolt(childAlong);
            settings.mLimitsMin = std::min(j.min, current - 0.05f);
            settings.mLimitsMax = std::max(j.max, current + 0.05f);
            settings.mNumVelocityStepsOverride = JOINT_VELOCITY_STEPS;
            settings.mNumPositionStepsOverride = JOINT_POSITION_STEPS;
            joint = settings.Create(*parentBody, *childBody);
        }
        i.system->AddConstraint(joint);
        corpse.joints.push_back(joint);
    }

    if (hitPart >= 0 && hitPart < PARTS_PER_FIGURE) {
        const int target = corpse.hasBody[hitPart] ? hitPart : head;
        const int chest = static_cast<int>(BodyPartKind::Chest), hips = static_cast<int>(BodyPartKind::Hips);
        const float mag = length(impulse);
        float toPart = IMPULSE_TO_PART;
        if (target != chest && target != hips && mag > 0.0f) {
            toPart = std::min(toPart, PART_WEIGHT[target] * PART_MAX_SPEED / mag);
        }
        if (target == chest || target == hips) toPart = 0.0f;
        const float rest = 1.0f - toPart;
        const float toChest = rest * IMPULSE_TO_CHEST / (IMPULSE_TO_CHEST + IMPULSE_TO_HIPS);
        if (toPart > 0.0f) bodyIface.AddImpulse(corpse.bodies[target], toJolt(impulse * toPart));
        bodyIface.AddImpulse(corpse.bodies[chest], toJolt(impulse * toChest));
        bodyIface.AddImpulse(corpse.bodies[hips], toJolt(impulse * (rest - toChest)));
    }

    i.corpses.emplace(handle, std::move(corpse));
    ++i.activeRagdolls;
    return handle;
}

void Physics::removeRagdoll(int handle) {
    Impl& i = *impl_;
    const auto it = i.corpses.find(handle);
    if (it == i.corpses.end()) return;
    if (!it->second.frozen) {
        JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
        for (auto& joint : it->second.joints) i.system->RemoveConstraint(joint);
        for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
            if (!it->second.hasBody[t]) continue;
            bodyIface.RemoveBody(it->second.bodies[t]);
            bodyIface.DestroyBody(it->second.bodies[t]);
        }
        i.activeRagdolls = std::max(i.activeRagdolls - 1, 0);
    }
    i.corpses.erase(it);
}

bool Physics::readRagdoll(int handle, RagdollParts& parts) const {
    const Impl& i = *impl_;
    const auto it = i.corpses.find(handle);
    if (it == i.corpses.end()) return false;
    const Corpse& corpse = it->second;
    if (corpse.frozen) {
        parts = corpse.frozenParts;
        return true;
    }
    const JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
    const int head = static_cast<int>(BodyPartKind::Head);
    const int helmet = static_cast<int>(BodyPartKind::Helmet);
    Mat4 headPose;
    for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
        if (!corpse.hasBody[t]) continue;
        const Mat4 pose = asMat4(bodyIface.GetWorldTransform(corpse.bodies[t]));
        if (t == head) headPose = pose;
        parts[static_cast<std::size_t>(t)] = pose * scaling(corpse.sizes[t]);
    }
    parts[static_cast<std::size_t>(helmet)] = headPose * corpse.helmetOnHead;
    return true;
}

void Physics::step(float dt) {
    Impl& i = *impl_;
    if (i.activeRagdolls <= 0) return;
    // Two substeps per tick keep ragdoll joints together on hard impacts.
    i.system->Update(dt, 2, i.tempAlloc.get(), i.jobSystem.get());

    // Once the torso rests, increase damping so dangling limbs settle quickly;
    // once the entire ragdoll is motionless, freeze its final pose and release its Jolt bodies.
    const JPH::BodyLockInterfaceNoLock& lock = i.system->GetBodyLockInterfaceNoLock();
    JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
    const int chest = static_cast<int>(BodyPartKind::Chest), hips = static_cast<int>(BodyPartKind::Hips);
    const int head = static_cast<int>(BodyPartKind::Head), helmet = static_cast<int>(BodyPartKind::Helmet);
    constexpr int FREEZE_SETTLE_TICKS = 24; // 0.4 s of full-body stillness after damping
    constexpr int FREEZE_MAX_TICKS = 225;   // 3.75 s cap once torso is resting (prevents infinite micro-jitter)

    for (auto& [id, corpse] : i.corpses) {
        (void)id;
        if (corpse.frozen) continue;
        ++corpse.ageTicks;

        bool torsoStill = true;
        for (int t : {chest, hips}) {
            const JPH::Body* part = corpse.hasBody[t] ? lock.TryGetBody(corpse.bodies[t]) : nullptr;
            if (!part) continue;
            torsoStill = torsoStill && part->GetLinearVelocity().Length() < REST_SPEED &&
                         part->GetAngularVelocity().Length() < REST_ANGULAR;
        }
        corpse.restTicks = torsoStill ? std::min(corpse.restTicks + 1, REST_TICKS) : 0;
        const bool damp = corpse.restTicks >= REST_TICKS;
        if (damp != corpse.damped) {
            corpse.damped = damp;
            for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                JPH::Body* part = corpse.hasBody[t] ? lock.TryGetBody(corpse.bodies[t]) : nullptr;
                if (!part) continue;
                JPH::MotionProperties* motion = part->GetMotionProperties();
                motion->SetLinearDamping(damp ? RESTING_LINEAR_DAMPING : FALLING_LINEAR_DAMPING);
                motion->SetAngularDamping(damp ? RESTING_ANGULAR_DAMPING : FALLING_ANGULAR_DAMPING);
            }
        }

        if (corpse.damped) {
            bool allStill = true;
            for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                const JPH::Body* part = corpse.hasBody[t] ? lock.TryGetBody(corpse.bodies[t]) : nullptr;
                if (!part) continue;
                if (part->GetLinearVelocity().Length() >= 0.08f || part->GetAngularVelocity().Length() >= 0.16f) {
                    allStill = false;
                    break;
                }
            }
            corpse.settleTicks = allStill ? (corpse.settleTicks + 1) : 0;
            if (corpse.settleTicks >= FREEZE_SETTLE_TICKS || corpse.ageTicks >= FREEZE_MAX_TICKS) {
                Mat4 headPose;
                for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                    if (!corpse.hasBody[t]) continue;
                    const Mat4 pose = asMat4(bodyIface.GetWorldTransform(corpse.bodies[t]));
                    if (t == head) headPose = pose;
                    corpse.frozenParts[static_cast<std::size_t>(t)] = pose * scaling(corpse.sizes[t]);
                }
                corpse.frozenParts[static_cast<std::size_t>(helmet)] = headPose * corpse.helmetOnHead;
                for (auto& joint : corpse.joints) i.system->RemoveConstraint(joint);
                corpse.joints.clear();
                for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                    if (!corpse.hasBody[t]) continue;
                    bodyIface.RemoveBody(corpse.bodies[t]);
                    bodyIface.DestroyBody(corpse.bodies[t]);
                }
                corpse.frozen = true;
                i.activeRagdolls = std::max(i.activeRagdolls - 1, 0);
            }
        } else {
            corpse.settleTicks = 0;
        }
    }
}

std::uint64_t Physics::checksum() const {
    const Impl& i = *impl_;
    Fnv1a fnv;
    auto mixFloat = [&fnv](float val) { fnv.bytes(&val, sizeof val); };
    auto addPos = [&](JPH::Vec3Arg pos) {
        mixFloat(pos.GetX());
        mixFloat(pos.GetY());
        mixFloat(pos.GetZ());
    };
    for (const auto& character : i.characters) {
        if (character) addPos(character->GetPosition());
    }
    const JPH::BodyInterface& bodyIface = i.system->GetBodyInterface();
    for (const auto& [id, corpse] : i.corpses) {
        (void)id;
        for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
            if (!corpse.hasBody[t]) continue;
            if (corpse.frozen) {
                const Vec3 p = positionOf(corpse.frozenParts[static_cast<std::size_t>(t)]);
                mixFloat(p.x);
                mixFloat(p.y);
                mixFloat(p.z);
            } else {
                addPos(bodyIface.GetPosition(corpse.bodies[t]));
            }
        }
    }
    return fnv.h;
}

} // namespace milly
