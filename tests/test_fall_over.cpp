// Tests for falling over / ragdolls (M5a, step 3; PLAN.md "Fall over"):
// Joint limits (nothing twists unnaturally), body falls in shot direction,
// shotgun knocks back harder, bodies stay on the ground for 30 s.
// Gameplay must not change: a dead enemy's space frees up just as before.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/physics.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

constexpr float DT_TEST = static_cast<float>(TICK_DURATION);
// How far a joint may exceed its limit: while falling (impact bounces briefly)
// and when resting on the ground (nothing stays twisted). Radians or meters for joint gap.
constexpr float TOLERANCE_FALLING = 0.30f, TOLERANCE_RESTING = 0.08f;
constexpr float GAP_FALLING = 0.08f, GAP_RESTING = 0.02f;
constexpr int RESTING_AFTER_TICK = 270; // after 4.5 s

// Body joints (as in physics.cpp): child, parent, pivot in child unit cube.
struct JointTest {
    BodyPartKind child, parent;
    Vec3 anchor;
};
const JointTest JOINTS[] = {
    {BodyPartKind::Head, BodyPartKind::Chest, {0.0f, -0.5f, 0.0f}},
    {BodyPartKind::Chest, BodyPartKind::Hips, {0.0f, -0.5f, 0.0f}},
    {BodyPartKind::UpperArmLeft, BodyPartKind::Chest, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::LowerArmLeft, BodyPartKind::UpperArmLeft, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::UpperArmRight, BodyPartKind::Chest, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::LowerArmRight, BodyPartKind::UpperArmRight, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::ThighLeft, BodyPartKind::Hips, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::ShinLeft, BodyPartKind::ThighLeft, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::FootLeft, BodyPartKind::ShinLeft, {0.0f, 0.39f, -0.22f}},
    {BodyPartKind::ThighRight, BodyPartKind::Hips, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::ShinRight, BodyPartKind::ThighRight, {0.0f, 0.5f, 0.0f}},
    {BodyPartKind::FootRight, BodyPartKind::ShinRight, {0.0f, 0.39f, -0.22f}},
};

const Mat4& partTransform(const RagdollParts& t, BodyPartKind a) { return t[static_cast<std::size_t>(a)]; }
const Mat4& partTransform(const FigurePose& p, BodyPartKind a) { return p[static_cast<std::size_t>(a)].world; }

Vec3 axisOf(const Mat4& m, int i) { return normalized(Vec3{m.m[4 * i], m.m[4 * i + 1], m.m[4 * i + 2]}); }
// Direction in the local axes of a part (without its scale).
Vec3 inPartAxes(const Mat4& m, Vec3 r) { return {dot(r, axisOf(m, 0)), dot(r, axisOf(m, 1)), dot(r, axisOf(m, 2))}; }
float angleBetween(Vec3 a, Vec3 b) { return std::acos(std::clamp(dot(normalized(a), normalized(b)), -1.0f, 1.0f)); }

// Hinge flexion as measured in figures.cpp: positive = child swings backward (knee).
float hingeFlexion(const Mat4& parent, const Mat4& child) {
    const Vec3 a = axisOf(parent, 0);
    Vec3 u = -axisOf(parent, 1), v = -axisOf(child, 1);
    u = normalized(u - a * dot(u, a));
    v = normalized(v - a * dot(v, a));
    return std::atan2(dot(cross(u, v), a), dot(u, v));
}
// How far the child part tilts sideways out of the hinge plane (0 = not at all).
float lateralTilt(const Mat4& parent, const Mat4& child) {
    return std::asin(std::clamp(std::fabs(dot(axisOf(child, 1), axisOf(parent, 0))), 0.0f, 1.0f));
}
// Longitudinal axis from the joint into the child part.
Vec3 longAxis(const Mat4& child, Vec3 anchor) { return normalized(positionOf(child) - transformPoint(child, anchor)); }

bool allFinite(const RagdollParts& t) {
    for (const Mat4& m : t) {
        for (float f : m.m) {
            if (!std::isfinite(f)) return false;
        }
    }
    return true;
}

// A flat floor with a body from a pose. Returns the physics world.
std::unique_ptr<Physics> floorPhysics() {
    auto p = std::make_unique<Physics>();
    p->buildMap({wall({0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f})});
    return p;
}

struct PoseCase {
    std::string name;
    Figure figure;
};
std::vector<PoseCase> testPoses() {
    std::vector<PoseCase> h;
    Figure f;
    f.pos = {0.0f, 0.0f, 0.0f};
    f.stride = 0.0f;
    h.push_back({"standing", f});
    for (float phase : {0.0f, 1.2f, 2.5f, 4.0f, 5.5f}) {
        Figure l = f;
        l.stride = 1.0f;
        l.walkPhase = phase;
        h.push_back({"walking, phase " + std::to_string(phase), l});
    }
    Figure a = f;
    a.aim = 1.0f;
    a.flinch = 1.0f;
    h.push_back({"aiming, flinching", a});
    for (float phase : {0.0f, 2.0f}) {
        Figure d = f;
        d.crouch = 1.0f;
        d.stride = 1.0f;
        d.walkPhase = phase;
        h.push_back({"crouched, phase " + std::to_string(phase), d});
    }
    // Juggernaut (24.11.2026): the bulky figure (Figure::bulk = 1) must fall over just as cleanly.
    Figure j = f;
    j.bulk = 1.0f;
    h.push_back({"Juggernaut, standing", j});
    Figure jl = j;
    jl.stride = 1.0f;
    jl.walkPhase = 1.2f;
    jl.aim = 1.0f;
    h.push_back({"Juggernaut, walking aiming", jl});
    return h;
}

} // namespace

TEST_CASE("Fall over: joints stay within limits, remain connected, and the body comes to rest") {
    struct Impulse {
        BodyPartKind part;
        Vec3 impulse;
    };
    const float rifle = 160.0f, shotgun = 160.0f * 2.2f, explosion = 240.0f;
    const std::vector<Impulse> impulses = {
        {BodyPartKind::Head, Vec3{0.0f, 0.1f, 1.0f} * rifle},
        {BodyPartKind::Chest, Vec3{0.7f, 0.0f, -0.7f} * shotgun},
        {BodyPartKind::ThighLeft, Vec3{-1.0f, 0.2f, 0.0f} * rifle},
        {BodyPartKind::LowerArmRight, Vec3{0.0f, 0.3f, -1.0f} * shotgun},
        {BodyPartKind::FootRight, Vec3{1.0f, 0.0f, 0.3f} * rifle},
        {BodyPartKind::Chest, normalized(Vec3{0.3f, 0.8f, 0.5f}) * explosion},
    };

    int cases = 0;
    float worstViolation = 0.0f, largestGap = 0.0f, maxEndMotion = 0.0f;
    float restingViolation = 0.0f, restingGap = 0.0f;
    int latestMotion = 0; // last tick across all cases in which any part still moving noticeably
    std::string latestCase;
    for (const PoseCase& h : testPoses()) {
        const FigurePose start = computePose(h.figure);
        for (const Impulse& s : impulses) {
            CAPTURE(h.name);
            CAPTURE(static_cast<int>(s.part));
            auto physics = floorPhysics();
            const int id = physics->createRagdoll(start, {0.0f, 0.0f, 1.5f}, static_cast<int>(s.part), s.impulse);

            // Joint anchors in parent part (for the "remains connected" test).
            std::vector<Vec3> anchorInParent;
            for (const JointTest& g : JOINTS) {
                Mat4 inv;
                REQUIRE(invert(partTransform(start, g.parent), &inv));
                anchorInParent.push_back(transformPoint(inv, transformPoint(partTransform(start, g.child), g.anchor)));
            }
            // Neck and back: deviation from pose at death (in parent part).
            const Vec3 neckStart = inPartAxes(partTransform(start, BodyPartKind::Chest), longAxis(partTransform(start, BodyPartKind::Head), {0.0f, -0.5f, 0.0f}));
            const Vec3 backStart = inPartAxes(partTransform(start, BodyPartKind::Hips), longAxis(partTransform(start, BodyPartKind::Chest), {0.0f, -0.5f, 0.0f}));
            // Ankles: limits as in physics.cpp, widened for the pose at death.
            const float ankleL = hingeFlexion(partTransform(start, BodyPartKind::ShinLeft), partTransform(start, BodyPartKind::FootLeft));
            const float ankleR = hingeFlexion(partTransform(start, BodyPartKind::ShinRight), partTransform(start, BodyPartKind::FootRight));

            // For each check, the worst violation in this case (and at which tick).
            std::vector<std::pair<std::string, float>> worst;
            std::vector<int> worstTick;
            auto checkRange = [&](const std::string& name0, float val, float minVal, float maxVal, int tick) {
                const float u = std::max(minVal - val, val - maxVal);
                const std::string name = name0 + (tick >= RESTING_AFTER_TICK ? " (resting)" : " (falling)");
                for (std::size_t i = 0; i < worst.size(); ++i) {
                    if (worst[i].first != name) continue;
                    if (u > worst[i].second) {
                        worst[i].second = u;
                        worstTick[i] = tick;
                    }
                    return;
                }
                worst.push_back({name, u});
                worstTick.push_back(tick);
            };
            RagdollParts t{}, prev{}, window{};
            int lastMotion = 0;
            for (int tick = 0; tick < 330; ++tick) {
                physics->step(DT_TEST);
                REQUIRE(physics->readRagdoll(id, t));
                REQUIRE(allFinite(t));
                // Every half second: did any part move 2 cm or more since last time?
                if (tick % 30 == 29) {
                    if (tick > 29) {
                        float dist = 0.0f;
                        for (std::size_t k = 0; k < t.size(); ++k) dist = std::max(dist, length(positionOf(t[k]) - positionOf(window[k])));
                        if (dist >= 0.02f) lastMotion = tick + 1;
                    }
                    window = t;
                }
                // Knees bend only backward, elbows only forward, neither sideways.
                checkRange("Knee left", hingeFlexion(partTransform(t, BodyPartKind::ThighLeft), partTransform(t, BodyPartKind::ShinLeft)), -0.05f, 2.95f, tick);
                checkRange("Knee right", hingeFlexion(partTransform(t, BodyPartKind::ThighRight), partTransform(t, BodyPartKind::ShinRight)), -0.05f, 2.95f, tick);
                checkRange("Elbow left", hingeFlexion(partTransform(t, BodyPartKind::UpperArmLeft), partTransform(t, BodyPartKind::LowerArmLeft)), -2.60f, 0.05f, tick);
                checkRange("Elbow right", hingeFlexion(partTransform(t, BodyPartKind::UpperArmRight), partTransform(t, BodyPartKind::LowerArmRight)), -2.60f, 0.05f, tick);
                checkRange("Ankle left", hingeFlexion(partTransform(t, BodyPartKind::ShinLeft), partTransform(t, BodyPartKind::FootLeft)),
                           std::min(-1.0f, ankleL - 0.05f), std::max(0.6f, ankleL + 0.05f), tick);
                checkRange("Ankle right", hingeFlexion(partTransform(t, BodyPartKind::ShinRight), partTransform(t, BodyPartKind::FootRight)),
                           std::min(-1.0f, ankleR - 0.05f), std::max(0.6f, ankleR + 0.05f), tick);
                checkRange("Knee left lateral", lateralTilt(partTransform(t, BodyPartKind::ThighLeft), partTransform(t, BodyPartKind::ShinLeft)), 0.0f, 0.0f, tick);
                checkRange("Knee right lateral", lateralTilt(partTransform(t, BodyPartKind::ThighRight), partTransform(t, BodyPartKind::ShinRight)), 0.0f, 0.0f, tick);
                checkRange("Elbow left lateral", lateralTilt(partTransform(t, BodyPartKind::UpperArmLeft), partTransform(t, BodyPartKind::LowerArmLeft)), 0.0f, 0.0f, tick);
                checkRange("Elbow right lateral", lateralTilt(partTransform(t, BodyPartKind::UpperArmRight), partTransform(t, BodyPartKind::LowerArmRight)), 0.0f, 0.0f, tick);
                // Shoulders and hips: within cone around center; neck and back: close to pose at death.
                checkRange("Shoulder left", angleBetween(inPartAxes(partTransform(t, BodyPartKind::Chest), longAxis(partTransform(t, BodyPartKind::UpperArmLeft), {0, 0.5f, 0})), {0.25f, -0.707f, 0.707f}), 0.0f, 1.30f, tick);
                checkRange("Shoulder right", angleBetween(inPartAxes(partTransform(t, BodyPartKind::Chest), longAxis(partTransform(t, BodyPartKind::UpperArmRight), {0, 0.5f, 0})), {-0.25f, -0.707f, 0.707f}), 0.0f, 1.30f, tick);
                checkRange("Hip left", angleBetween(inPartAxes(partTransform(t, BodyPartKind::Hips), longAxis(partTransform(t, BodyPartKind::ThighLeft), {0, 0.5f, 0})), {0.10f, -0.88f, 0.48f}), 0.0f, 1.15f, tick);
                checkRange("Hip right", angleBetween(inPartAxes(partTransform(t, BodyPartKind::Hips), longAxis(partTransform(t, BodyPartKind::ThighRight), {0, 0.5f, 0})), {-0.10f, -0.88f, 0.48f}), 0.0f, 1.15f, tick);
                checkRange("Neck", angleBetween(inPartAxes(partTransform(t, BodyPartKind::Chest), longAxis(partTransform(t, BodyPartKind::Head), {0, -0.5f, 0})), neckStart), 0.0f, 0.60f, tick);
                checkRange("Back", angleBetween(inPartAxes(partTransform(t, BodyPartKind::Hips), longAxis(partTransform(t, BodyPartKind::Chest), {0, -0.5f, 0})), backStart), 0.0f, 0.45f, tick);
                // Parts stay connected (distance between the two joint anchors, in meters).
                for (std::size_t g = 0; g < std::size(JOINTS); ++g) {
                    const Vec3 a = transformPoint(partTransform(t, JOINTS[g].child), JOINTS[g].anchor);
                    const Vec3 b = transformPoint(partTransform(t, JOINTS[g].parent), anchorInParent[g]);
                    checkRange("Gap joint " + std::to_string(g), length(a - b), 0.0f, 0.0f, tick);
                }
                if (tick == 299) prev = t;
            }
            for (std::size_t i = 0; i < worst.size(); ++i) {
                CAPTURE(worst[i].first);
                CAPTURE(worst[i].second);
                CAPTURE(worstTick[i]);
                const bool isGap = worst[i].first.rfind("Gap", 0) == 0;
                const bool resting = worst[i].first.find("(resting)") != std::string::npos;
                const float limit = isGap ? (resting ? GAP_RESTING : GAP_FALLING) : (resting ? TOLERANCE_RESTING : TOLERANCE_FALLING);
                CHECK(worst[i].second <= limit);
                float& overall = isGap ? (resting ? restingGap : largestGap) : (resting ? restingViolation : worstViolation);
                overall = std::max(overall, worst[i].second);
            }
            // After 5 s the body lies still (in the half second after, no part moves more than 2 cm).
            float motion = 0.0f;
            for (std::size_t k = 0; k < t.size(); ++k) motion = std::max(motion, length(positionOf(t[k]) - positionOf(prev[k])));
            maxEndMotion = std::max(maxEndMotion, motion);
            CHECK(motion < 0.02f);
            // With plenty of margin: after 4 s nothing moves anymore.
            CHECK(lastMotion <= 240);
            if (lastMotion > latestMotion) {
                latestMotion = lastMotion;
                latestCase = h.name + ", impulse on part " + std::to_string(static_cast<int>(s.part));
            }
            // Body lies on the floor, not inside it and not floating in the air.
            for (const Mat4& m : t) {
                CHECK(positionOf(m).y > -0.05f);
                CHECK(positionOf(m).y < 0.8f);
            }
            ++cases;
        }
    }
    MESSAGE("Fall over: " << cases << " cases. Worst joint limit violation while falling "
                          << worstViolation << " rad, while resting " << restingViolation
                          << " rad; largest joint anchor gap while falling " << largestGap << " m, while resting "
                          << restingGap << " m; max motion after 5 s " << maxEndMotion
                          << " m; latest case to settle took " << latestMotion << " ticks (" << latestCase << ")");
}

TEST_CASE("Fall over: body falls in shot direction, shotgun knocks back harder") {
    Figure f;
    f.stride = 0.0f; // standing, facing +Z
    const FigurePose pose = computePose(f);
    // Shot from the left on the chest: impulse toward +X.
    auto sideways = [&](float strength) {
        auto physics = floorPhysics();
        const int id = physics->createRagdoll(pose, {}, static_cast<int>(BodyPartKind::Chest), Vec3{1.0f, 0.0f, 0.0f} * strength);
        for (int i = 0; i < 120; ++i) physics->step(DT_TEST);
        RagdollParts t{};
        REQUIRE(physics->readRagdoll(id, t));
        return positionOf(partTransform(t, BodyPartKind::Hips)).x;
    };
    const float none = sideways(0.0f), rifle = sideways(160.0f), shotgun = sideways(160.0f * 2.2f);
    MESSAGE("Hips after 2 s sideways: no impulse " << none << " m, rifle " << rifle << " m, shotgun " << shotgun << " m");
    CHECK(rifle - none > 0.25f);
    CHECK(shotgun > rifle * 1.3f);

    // Headshot from the front (impulse toward +Z, enemy faces shooter, i.e. -Z): falls backward.
    Figure facingShooter;
    facingShooter.yaw = PI;
    const FigurePose p2 = computePose(facingShooter);
    auto physics = floorPhysics();
    const int id = physics->createRagdoll(p2, {}, static_cast<int>(BodyPartKind::Head), Vec3{0.0f, 0.0f, 160.0f});
    for (int i = 0; i < 120; ++i) physics->step(DT_TEST);
    RagdollParts t{};
    REQUIRE(physics->readRagdoll(id, t));
    CHECK(positionOf(partTransform(t, BodyPartKind::Head)).z > 0.6f); // head lies behind the feet in shot direction
}

TEST_CASE("Bodies stay on the ground for 30 s; enemy slot frees up after 12 s as before") {
    Values w = *loadTestValues();
    w.soldier.count = 0;
    w.soldier.health = 1.0f;
    const auto values = std::make_shared<const Values>(w);
    Map k = buildEmptyMap();
    k.waves = true;
    k.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    Game game(std::move(k), values, 7, Build{});
    game.stopWaves();
    game.setInvulnerable(true);

    const int g = game.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 12.0f}, 0.0f);
    REQUIRE(g >= 0);
    const AimAngles aim = aimAt(game, game.state().soldiers[static_cast<std::size_t>(g)].figure.pos + Vec3{0.0f, 1.25f, 0.0f});
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
    REQUIRE_FALSE(game.state().soldiers[static_cast<std::size_t>(g)].alive);
    CHECK(game.state().soldiers[static_cast<std::size_t>(g)].corpse);

    // Just before 12 s: body is still on the enemy's slot.
    runTicks(game, 0, seconds(11.9f));
    CHECK(game.state().soldiers[static_cast<std::size_t>(g)].corpse);
    CHECK(game.state().corpses.empty());
    // After 12 s: slot is free (a new enemy gets it, as before), body continues lying there.
    runTicks(game, 0, seconds(0.2f));
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(g)].corpse);
    REQUIRE(game.state().corpses.size() == 1);
    CHECK(game.state().corpses[0].age == doctest::Approx(12.1f).epsilon(0.02));
    CHECK(game.spawnEnemy(EnemyType::Soldier, {5.0f, 0.0f, 12.0f}, 0.0f) == g);
    CHECK(corpseFade(game.state().corpses[0].age) == 0.0f);

    // At 29 s it fades out, after 30 s it is gone.
    runTicks(game, 0, seconds(29.0f - 12.1f));
    REQUIRE(game.state().corpses.size() == 1);
    const float fade = corpseFade(game.state().corpses[0].age);
    CHECK(fade > 0.2f);
    CHECK(fade < 0.9f);
    runTicks(game, 0, seconds(1.1f));
    CHECK(game.state().corpses.empty());
}

TEST_CASE("Bodies stay on the ground: test map (enemy respawns) and at most 32, oldest fade out earlier") {
    SUBCASE("Without waves (like the test map): enemy respawns, old body stays on the ground") {
        Values w = *loadTestValues();
        w.soldier.count = 1;
        w.soldier.health = 1.0f;
        w.soldier.respawnDelay = 2.0f;
        Map k = buildEmptyMap();
        k.patrols = {{{0.0f, 0.0f, 12.0f}}}; // one soldier standing 12 m in front of the player
        Game game(std::move(k), std::make_shared<const Values>(w), 3, Build{});
        game.setInvulnerable(true);
        const SoldierState& s = game.state().soldiers[0];
        int shots = 0;
        while (s.alive && shots < 40) {
            const AimAngles aim = aimAt(game, s.figure.pos + Vec3{0.0f, 1.25f, 0.0f});
            runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
            game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
            ++shots;
        }
        REQUIRE_FALSE(s.alive);
        runTicks(game, 0, seconds(2.2f));
        CHECK(s.alive); // respawned after 2 s as before
        REQUIRE(game.state().corpses.size() == 1);
        CHECK(game.state().corpses[0].age > 2.0f);
    }
    SUBCASE("Many bodies: at most 32 remain fully visible") {
        Values w = *loadTestValues();
        w.soldier.count = 0;
        w.soldier.health = 1.0f;
        w.assaultRifle.magazine = 100; // no reloading so all kills happen quickly
        const auto values = std::make_shared<const Values>(w);
        Map k = buildEmptyMap();
        k.waves = true;
        k.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
        Game game(std::move(k), values, 7, Build{});
        game.stopWaves();
        game.setInvulnerable(true);
        int kills = 0;
        int maxVisible = 0, maxTotal = 0;
        for (int i = 0; i < 44; ++i) {
            const float x = -8.0f + static_cast<float>(i % 9) * 2.0f;
            const int g = game.spawnEnemy(EnemyType::Soldier, {x, 0.0f, 12.0f}, 0.0f);
            REQUIRE(g >= 0);
            const SoldierState& s = game.state().soldiers[static_cast<std::size_t>(g)];
            const AimAngles aim = aimAt(game, s.figure.pos + Vec3{0.0f, 1.25f, 0.0f});
            runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
            game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
            kills += s.alive ? 0 : 1;
        }
        for (int t = 0; t < seconds(14.0f); ++t) {
            game.step({0, 0.0f, 0.0f});
            int visible = 0;
            for (const Corpse& corpse : game.state().corpses) visible += corpse.age < CORPSE_DURATION - CORPSE_FADE ? 1 : 0;
            maxVisible = std::max(maxVisible, visible);
            maxTotal = std::max(maxTotal, static_cast<int>(game.state().corpses.size()));
        }
        MESSAGE("Many bodies: " << kills << " kills, at most " << maxVisible << " fully visible, " << maxTotal
                                << " simultaneously in the list");
        CHECK(kills >= 40);
        CHECK(maxVisible <= CORPSES_MAX);
        CHECK(maxTotal > CORPSES_MAX); // there really were more, the oldest are fading out
    }
}

namespace {

// Open area in wave mode, without waves, player invulnerable; enemies have high HP.
std::unique_ptr<Game> hitArena(WeaponClass primary = WeaponClass::AssaultRifle) {
    Values w = *loadTestValues();
    w.soldier.count = 0;
    w.soldier.health = 5000.0f;
    w.armored.health = 5000.0f;
    w.armored.helmet = 5000.0f;
    Map k = buildEmptyMap();
    k.waves = true;
    k.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    Loadout l;
    l.primary = primary;
    auto game = std::make_unique<Game>(std::move(k), std::make_shared<const Values>(w), 7, l);
    game->stopWaves();
    game->setInvulnerable(true);
    return game;
}

void shootOnce(Game& game, Vec3 point) {
    const AimAngles aim = aimAt(game, point);
    runTicks(game, BTN_AIM, seconds(game.weapon().adsTime) + 3, aim.yaw, aim.pitch);
    game.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
}

std::vector<Event> enemyHits(const Game& game) {
    std::vector<Event> list;
    for (const Event& e : game.events()) {
        if (e.kind == EventKind::EnemyHit) list.push_back(e);
    }
    return list;
}

Vec3 centerOf(const SoldierState& s, BodyPartKind t) {
    return positionOf(computePose(s.figure)[static_cast<std::size_t>(t)].world);
}

} // namespace

TEST_CASE("Enemy hit: reaction depends on hit part, hit cloud, armor sparks, and blue hitmarker") {
    SUBCASE("Soldier leg: reaction on leg, red cloud, white hitmarker") {
        auto game = hitArena();
        const int g = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 10.0f}, PI);
        const SoldierState& s = game->state().soldiers[static_cast<std::size_t>(g)];
        const Figure before = s.figure;
        shootOnce(*game, centerOf(s, BodyPartKind::ThighLeft));
        REQUIRE(s.alive);
        const BodyPartKind part = static_cast<BodyPartKind>(s.reactPart);
        CHECK((part == BodyPartKind::ThighLeft || part == BodyPartKind::ThighRight ||
               part == BodyPartKind::ShinLeft || part == BodyPartKind::ShinRight));
        CHECK(s.reactAge < 0.02f);
        CHECK(s.reactStrength < 0.6f); // rifle hit: no stagger
        CHECK(s.reactDir.z > 0.9f); // bullet flew away from player toward +Z
        const auto e = enemyHits(*game);
        REQUIRE(e.size() == 1);
        CHECK(e[0].value == 0); // no armor, no head
        CHECK_FALSE(game->state().hud.hitmarkerArmor);
        // The game core does not move the figure for this: pos and yaw stay unchanged (reaction is visual only).
        CHECK(length(s.figure.pos - before.pos) < 1.0e-4f);
        CHECK(s.figure.yaw == doctest::Approx(before.yaw));
        runTicks(*game, 0, seconds(0.5f));
        CHECK(s.reactAge > 0.45f);
    }
    SUBCASE("Armored: chest and helmet produce sparks and blue hitmarker") {
        auto game = hitArena();
        const int g = game->spawnEnemy(EnemyType::Armored, {0.0f, 0.0f, 10.0f}, PI);
        const SoldierState& s = game->state().soldiers[static_cast<std::size_t>(g)];
        shootOnce(*game, centerOf(s, BodyPartKind::Chest));
        auto e = enemyHits(*game);
        REQUIRE(e.size() == 1);
        CHECK(e[0].value == 1);
        CHECK(game->state().hud.hitmarkerArmor);
        runTicks(*game, 0, seconds(1.0f));
        shootOnce(*game, centerOf(s, BodyPartKind::Head));
        e = enemyHits(*game);
        REQUIRE(e.size() == 1);
        CHECK(e[0].value == 3); // helmet: armor and head
        CHECK(game->state().hud.hitmarkerArmor);
        CHECK(static_cast<BodyPartKind>(s.reactPart) == BodyPartKind::Head);
        // Unarmored leg afterward: white again.
        runTicks(*game, 0, seconds(1.0f));
        shootOnce(*game, centerOf(s, BodyPartKind::ThighRight));
        e = enemyHits(*game);
        REQUIRE(e.size() == 1);
        CHECK(e[0].value == 0);
        CHECK_FALSE(game->state().hud.hitmarkerArmor);
    }
    SUBCASE("Shotgun: many pellets, one full-force reaction (stagger), at most one event per pellet") {
        auto game = hitArena(WeaponClass::Shotgun);
        const int g = game->spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 6.0f}, PI);
        const SoldierState& s = game->state().soldiers[static_cast<std::size_t>(g)];
        shootOnce(*game, centerOf(s, BodyPartKind::Chest));
        const auto e = enemyHits(*game);
        CHECK(e.size() >= 3);
        CHECK(e.size() <= static_cast<std::size_t>(game->weapon().pellets));
        CHECK(s.reactStrength >= 0.99f);
    }
}
