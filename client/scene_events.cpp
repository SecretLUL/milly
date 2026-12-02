// Events & Killstreaks: 3D elements & dynamic point lights for
// blackout emergency lights, HVT crown, supply crate + signal smoke, rare loot beams,
// circling recon drone (UAV), and mortar warning rings + incoming shells.
#include "client/color.h"
#include "client/scene_extras.h"

#include "core/math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace milly {

namespace {

// 16 emergency light drone positions evenly distributed across the 120 x 90 m industrial yard
// (all 4 perimeter gates, hall aisles, office roof & courtyard, container alleys, loading ramp,
// central/south yard, and tank farm — verified clear of walls, cranes, masts, and props).
constexpr std::array<Vec3, 16> EMERGENCY_LIGHT_POSITIONS = {{
    // North wing (5)
    {-41.0f, 4.3f, -33.0f},  // NW alley (behind office & hall)
    {-12.5f, 4.8f, -27.5f},  // Hall interior west aisle
    {5.5f, 4.8f, -27.5f},    // Hall interior east aisle
    {22.5f, 4.4f, -39.5f},   // North gate approach
    {44.0f, 4.6f, -22.5f},   // NE container alley (row A-B)

    // Mid wing (6)
    {-42.0f, 11.2f, -13.0f}, // Office rooftop high ground
    {-53.0f, 4.3f, 6.0f},    // West gate lane
    {-32.5f, 4.3f, -2.5f},   // Office south courtyard
    {-3.5f, 4.3f, -7.0f},    // Central yard (hall gate & spawn)
    {23.0f, 4.3f, -10.5f},   // Mid-east passage (hall/bridge/containers)
    {48.0f, 4.3f, -6.0f},    // East container yard clearing

    // South wing (5)
    {-39.5f, 5.4f, 33.5f},   // SW loading ramp platform
    {-17.5f, 4.3f, 13.5f},   // South-west yard
    {-4.5f, 4.3f, 38.5f},    // South gate approach
    {15.5f, 4.3f, 24.5f},    // South-central yard
    {46.5f, 4.3f, 23.0f},    // SE tank farm & east gate approach
}};

// Smooth render-FPS countdown for incoming mortar shells.
// In solo, GameState::lerp already interpolates remaining between 60 Hz ticks; in co-op,
// PacketSnapshot quantizes remaining to 0.1 s (10 Hz). Tracking elapsed render time per target
// keeps shell descent and exhaust trails smooth at native render FPS in both modes.
struct MortarView {
    float rawRem = 0.0f;
    float smoothRem = 0.0f;
    double lastTime = 0.0;
};

std::uint64_t mortarViewKey(const MortarTarget& mz) {
    const auto qx = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(mz.pos.x * 20.0f)) & 0xFFFFF);
    const auto qz = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(mz.pos.z * 20.0f)) & 0xFFFFF);
    const auto qy = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(mz.pos.y * 10.0f)) & 0xFFF);
    const auto ow = static_cast<std::uint64_t>(static_cast<std::uint8_t>(mz.owner));
    return (ow << 52) | (qy << 40) | (qx << 20) | qz;
}

std::unordered_map<std::uint64_t, MortarView>& mortarViewMap() {
    static std::unordered_map<std::uint64_t, MortarView> map;
    return map;
}

float smoothMortarRemaining(const MortarTarget& mz, double gameTime) {
    auto& map = mortarViewMap();
    const std::uint64_t key = mortarViewKey(mz);
    auto it = map.find(key);
    if (it == map.end() || gameTime < it->second.lastTime || gameTime - it->second.lastTime > 0.5 ||
        mz.remaining > it->second.rawRem + 0.12f) {
        map[key] = MortarView{mz.remaining, mz.remaining, gameTime};
        return mz.remaining;
    }
    MortarView& v = it->second;
    const float dt = static_cast<float>(std::clamp(gameTime - v.lastTime, 0.0, 0.1));
    v.lastTime = gameTime;
    // Advance smoothly at native render FPS.
    v.smoothRem = std::max(v.smoothRem - dt, 0.0f);
    if (std::fabs(mz.remaining - v.rawRem) > 1.0e-5f) {
        v.rawRem = mz.remaining;
        if (std::fabs(v.smoothRem - mz.remaining) > 0.16f) {
            v.smoothRem = mz.remaining;
        } else {
            // Softly pull toward authoritative remaining without stepping backwards or jumping.
            v.smoothRem = lerp(v.smoothRem, mz.remaining, 0.30f);
        }
    } else if (v.smoothRem < mz.remaining - 0.11f) {
        // Clamp drift during packet stalls so the shell never lands before server impact.
        v.smoothRem = mz.remaining - 0.11f;
    }
    return std::max(v.smoothRem, 0.0f);
}

void cleanupMortarViews(const std::vector<MortarTarget>& targets, double gameTime) {
    auto& map = mortarViewMap();
    if (map.size() < 24) return;
    for (auto it = map.begin(); it != map.end();) {
        bool active = false;
        for (const MortarTarget& mz : targets) {
            if (mortarViewKey(mz) == it->first) {
                active = true;
                break;
            }
        }
        if (!active && gameTime - it->second.lastTime > 1.0) it = map.erase(it);
        else ++it;
    }
}

unsigned int lootColor(const LootDrop& b) {
    if (b.kind == LOOT_RENTAL_WEAPON || b.rarity == LootRarity::Legendary) return 0xFFC824; // Gold
    if (b.kind == LOOT_BUFF_DAMAGE) return 0xE244FF;                                      // Magenta-violet
    if (b.kind == LOOT_BUFF_SPEED || b.rarity == LootRarity::Epic) return 0xB855FF;       // Epic violet
    return 0x3CB8FF;                                                                      // Rare blue
}

float lootBeamHeight(const LootDrop& b) {
    if (b.kind == LOOT_RENTAL_WEAPON || b.rarity == LootRarity::Legendary) return 7.4f;
    if (b.rarity == LootRarity::Epic) return 5.2f;
    return 3.8f;
}

void drawGlowRing(std::vector<Instance>& target, Vec3 center, float radius, float thickness, int segments,
                  unsigned int color, float rotOffset) {
    const float step = 2.0f * PI / static_cast<float>(segments);
    const float segLen = 2.0f * radius * std::sin(0.5f * step) * 0.86f;
    for (int i = 0; i < segments; ++i) {
        const float w = rotOffset + static_cast<float>(i) * step;
        const Vec3 p = center + Vec3{std::cos(w) * radius, 0.0f, std::sin(w) * radius};
        const Mat4 m = translation(p) * rotationY(-w) * scaling({thickness, thickness * 0.6f, segLen});
        target.push_back(makeInstance(m, color, InstanceKind::Emissive, Shape::Box));
    }
}

} // namespace

MortarPreview computeMortarPreview(const World& world, const GameState& s, const CameraData& camera) {
    MortarPreview mv;
    const Vec3 forward = lookDirection(camera.yaw, camera.pitch);
    float nearest = 120.0f;
    auto checkBlockRay = [&](Vec3 start, Vec3 dir, float maxDist) {
        float best = maxDist;
        for (const Block& block : world.blocks()) {
            if (block.kind == BlockKind::Railing || block.kind == BlockKind::Marker) continue;
            const float d = rayHitsBox(start, dir, block.modelMatrix());
            if (d >= 0.0f && d < best) best = d;
        }
        return best;
    };
    nearest = checkBlockRay(camera.eye, forward, nearest);

    auto check = [&](const Mat4& transform) {
        const float d = rayHitsBox(camera.eye, forward, transform);
        if (d >= 0.0f && d < nearest) nearest = d;
    };
    for (const Barrel& barrel : s.barrels) {
        if (!barrel.standing) continue;
        const Mat4 mid = translation(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f});
        const float w = 2.0f * BARREL_RADIUS * 0.84f;
        check(mid * scaling({w, BARREL_HEIGHT, w}));
        check(mid * rotationY(0.7854f) * scaling({w, BARREL_HEIGHT, w}));
    }
    for (const SoldierState& soldier : s.soldiers) {
        if (!soldier.alive) continue;
        const bool isVex = soldier.type == EnemyType::CommanderVex;
        const Vec3 center = soldier.figure.pos + Vec3{0.0f, isVex ? 1.15f : 0.9f, 0.0f};
        const float broadRadius = isVex ? 2.8f : 2.0f;
        const float along = dot(center - camera.eye, forward);
        if (along < -broadRadius || along > nearest + broadRadius ||
            length(center - (camera.eye + forward * along)) > broadRadius) {
            continue;
        }
        const bool noHelmet = isHeavyArmored(soldier.type) && !soldier.helmet;
        for (const FigurePart& part : computePose(soldier.figure)) {
            if (part.kind == BodyPartKind::Weapon || (noHelmet && part.kind == BodyPartKind::Helmet)) continue;
            check(part.world);
        }
        if (soldier.type == EnemyType::Shieldbearer) {
            const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
            check(sg.plateBottom);
            check(sg.plateTop);
            check(sg.plateLeft);
            check(sg.plateRight);
            if (soldier.shieldWindow) check(sg.window);
        } else if (soldier.type == EnemyType::Pyro && soldier.tankIntact) {
            check(computePyroTank(soldier.figure).box);
        } else if (soldier.type == EnemyType::Technician && soldier.droneActive) {
            check(computeTechnicianDrone(soldier.figure).box);
        } else if (isVex) {
            const std::uint8_t mask = s.vex.active ? s.vex.moduleMask : 0x0Fu;
            if (mask & 0x01u) check(computeVexRocketPod(soldier.figure).box);
            if (mask & 0x02u) check(computeVexEnergyModule(soldier.figure, true).box);
            if (mask & 0x04u) check(computeVexEnergyModule(soldier.figure, false).box);
            if (mask & 0x08u) check(computeVexArmor(soldier.figure).box);
        }
    }
    for (const SentryState& sg : s.sentries) {
        const float w = 2.0f * SENTRY_RADIUS;
        check(translation(sg.pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f}) * scaling({w, SENTRY_HEIGHT, w}));
    }

    if (nearest < 2.0f || nearest >= 119.9f) return mv;
    mv.valid = true;
    mv.distance = nearest;
    mv.laserHit = camera.eye + forward * nearest;

    // Find floor point below the laser hit (for the ground ring & roof check).
    const Vec3 floorStart = mv.laserHit - forward * 0.18f + Vec3{0.0f, 0.30f, 0.0f};
    const float floorDist = checkBlockRay(floorStart, Vec3{0.0f, -1.0f, 0.0f}, 24.0f);
    mv.groundPos = floorDist < 23.9f ? (floorStart + Vec3{0.0f, -floorDist, 0.0f}) : mv.laserHit;

    // Open sky above the ground point? (Hall/office roof & overhangs)
    const float roofDist = checkBlockRay(mv.groundPos + Vec3{0.0f, 0.35f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}, 50.0f);
    mv.roofBlocked = roofDist < 49.9f;
    return mv;
}

Vec3 blackoutDronePos(Vec3 basePos, float t, std::size_t index) {
    const float fi = static_cast<float>(index);
    const float hoverY = 0.09f * std::sin(t * 2.3f + fi * 1.37f);
    const float driftX = 0.045f * std::cos(t * 1.4f + fi * 2.11f);
    const float driftZ = 0.045f * std::sin(t * 1.6f + fi * 0.93f);
    return basePos + Vec3{driftX, hoverY, driftZ};
}

void drawBlackoutLightDrone(std::vector<Instance>& world, std::vector<Instance>& shadowless, Vec3 basePos, float t,
                            std::size_t index) {
    const float fi = static_cast<float>(index);
    const Vec3 pos = blackoutDronePos(basePos, t, index);
    const float tiltX = 0.06f * std::sin(t * 1.8f + fi * 1.7f);
    const float tiltZ = 0.06f * std::cos(t * 1.5f + fi * 2.3f);
    const float yawY = 0.35f * std::sin(t * 0.55f + fi * 1.2f);
    const Mat4 basis = translation(pos) * rotationY(yawY) * rotationX(tiltX) * rotationZ(tiltZ);

    const float pulse = 0.62f + 0.38f * std::sin(t * 4.6f + fi * 1.15f);
    const unsigned int redGlow = scaleRgbRounded(0xFF2014, 0.65f + 0.35f * pulse);
    const unsigned int redCore = scaleRgbRounded(0xFF7858, 0.72f + 0.28f * pulse);

    // 1. Compact armored drone core body (dark anthracite + metal cap on top)
    world.push_back(makeInstance(basis * scaling({0.34f, 0.14f, 0.34f}), 0x1D2229, InstanceKind::WeaponSteel, Shape::Bevel));
    world.push_back(makeInstance(basis * translation({0.0f, 0.09f, 0.0f}) * scaling({0.24f, 0.07f, 0.24f}),
                                 0x2B323C, InstanceKind::WeaponSteel, Shape::Frustum));
    shadowless.push_back(makeInstance(basis * translation({0.0f, 0.14f, 0.0f}) * scaling({0.065f, 0.036f, 0.065f}),
                                      redGlow, InstanceKind::Emissive, Shape::Cylinder));

    // 2. 4 diagonal arms + rotor shrouds + fast-spinning rotor blades
    for (int k = 0; k < 4; ++k) {
        const float w = 0.7854f + static_cast<float>(k) * (0.5f * PI);
        const float cx = std::cos(w);
        const float cz = std::sin(w);
        constexpr float ARM_LEN = 0.34f;
        world.push_back(makeInstance(basis * translation({cx * 0.17f, 0.03f, cz * 0.17f}) * rotationY(-w) *
                                         scaling({ARM_LEN, 0.036f, 0.044f}),
                                     0x181D23, InstanceKind::WeaponSteel, Shape::Bevel));
        const Vec3 hub{cx * 0.34f, 0.06f, cz * 0.34f};
        world.push_back(makeInstance(basis * translation(hub) * scaling({0.19f, 0.042f, 0.19f}), 0x222831,
                                     InstanceKind::WeaponSteel, Shape::Cylinder));
        world.push_back(makeInstance(basis * translation(hub + Vec3{0.0f, 0.035f, 0.0f}) * scaling({0.055f, 0.045f, 0.055f}),
                                     0x323A45, InstanceKind::WeaponSteel, Shape::Cylinder));
        const float rotorW = t * 26.0f * (k % 2 == 0 ? 1.0f : -1.0f) + fi * 0.9f + static_cast<float>(k);
        shadowless.push_back(makeInstance(basis * translation(hub + Vec3{0.0f, 0.048f, 0.0f}) * rotationY(rotorW) *
                                              scaling({0.25f, 0.010f, 0.034f}),
                                          0x9AA6B4, InstanceKind::Normal, Shape::Box));
        shadowless.push_back(makeInstance(basis * translation({cx * 0.42f, 0.055f, cz * 0.42f}) *
                                              scaling({0.036f, 0.028f, 0.036f}),
                                          redGlow, InstanceKind::Emissive, Shape::Bevel));
    }

    // 3. Downward-facing spotlight housing + brightly glowing red lens
    world.push_back(makeInstance(basis * translation({0.0f, -0.11f, 0.0f}) * rotationX(PI) *
                                     scaling({0.24f, 0.12f, 0.24f}),
                                 0x1A1E24, InstanceKind::WeaponSteel, Shape::Frustum));
    shadowless.push_back(makeInstance(basis * translation({0.0f, -0.175f, 0.0f}) * scaling({0.21f, 0.045f, 0.21f}),
                                      redGlow, InstanceKind::Emissive, Shape::Cylinder));
    shadowless.push_back(makeInstance(basis * translation({0.0f, -0.195f, 0.0f}) * scaling({0.13f, 0.025f, 0.13f}),
                                      redCore, InstanceKind::Emissive, Shape::Cylinder));
}

void appendSceneEvents(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                         SceneFrame& frame, std::vector<Instance>& shadowless) {
    (void)world;
    const float t = static_cast<float>(gameTime);

    // -------------------------------------------------------------------------
    // 1. Blackout: 16 hovering emergency light drones illuminating the map in red
    //    (applies to both "Blackout" special wave and VEX blackout hack)
    // -------------------------------------------------------------------------
    if (isBlackoutActive(s)) {
        for (std::size_t i = 0; i < EMERGENCY_LIGHT_POSITIONS.size(); ++i) {
            drawBlackoutLightDrone(frame.world, shadowless, EMERGENCY_LIGHT_POSITIONS[i], t, i);
        }
        if (!frame.effects.thermal && frame.effects.lightConeCount < MAX_LIGHT_CONES) {
            struct DistCone {
                float d2 = 0.0f;
                std::size_t idx = 0;
            };
            std::array<DistCone, EMERGENCY_LIGHT_POSITIONS.size()> sorted{};
            for (std::size_t i = 0; i < EMERGENCY_LIGHT_POSITIONS.size(); ++i) {
                const Vec3 d = EMERGENCY_LIGHT_POSITIONS[i] - camera.eye;
                sorted[i] = {dot(d, d), i};
            }
            std::sort(sorted.begin(), sorted.end(),
                      [](const DistCone& a, const DistCone& b) { return a.d2 < b.d2; });
            constexpr float fRed[3] = {1.0f, 0.16f, 0.08f};
            for (const DistCone& dc : sorted) {
                if (frame.effects.lightConeCount >= MAX_LIGHT_CONES) break;
                const float pulse = 0.70f + 0.30f * std::sin(t * 4.6f + static_cast<float>(dc.idx) * 1.15f);
                const Vec3 dPos = blackoutDronePos(EMERGENCY_LIGHT_POSITIONS[dc.idx], t, dc.idx) + Vec3{0.0f, -0.20f, 0.0f};
                frame.effects.lightCones[frame.effects.lightConeCount++] =
                    makeLightCone(dPos, {0.0f, -1.0f, 0.0f}, 4.8f, 2.45f, fRed, 0.15f * pulse);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. Mini-contract: subtle small HVT crown above the high-value target (shadowless)
    // -------------------------------------------------------------------------
    if (s.waves.contractActive && s.waves.contractKind == MiniContractKind::Hvt &&
        s.waves.contractTargetIndex >= 0 && static_cast<std::size_t>(s.waves.contractTargetIndex) < s.soldiers.size()) {
        const SoldierState& hvt = s.soldiers[static_cast<std::size_t>(s.waves.contractTargetIndex)];
        if (hvt.alive) {
            const float headOffset = hvt.type == EnemyType::CommanderVex ? 2.86f
                                     : (hvt.type == EnemyType::Juggernaut ? 2.62f
                                     : (hvt.type == EnemyType::Pyro ? 2.50f : 2.42f));
            const float bob = 0.035f * std::sin(t * 2.6f);
            const Vec3 crownPos = hvt.figure.pos + Vec3{0.0f, headOffset + bob, 0.0f};
            const Mat4 basis = translation(crownPos) * rotationY(t * 1.15f);
            shadowless.push_back(makeInstance(basis * scaling({0.21f, 0.032f, 0.21f}), 0xB88E36, InstanceKind::Emissive,
                                              Shape::Cylinder));
            for (int k = 0; k < 4; ++k) {
                const float w = static_cast<float>(k) * (0.5f * PI);
                const Mat4 prong = basis * rotationY(w) * translation({0.0f, 0.068f, 0.082f}) *
                                   scaling({0.052f, 0.095f, 0.036f});
                shadowless.push_back(makeInstance(prong, 0xCFA64E, InstanceKind::Emissive, Shape::Wedge));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. Mini-contract: Supply crate + parachute + tall flare / signal smoke
    // -------------------------------------------------------------------------
    for (const WorldObject& obj : s.worldObjects) {
        if (obj.kind != WorldObjectKind::SupplyCrate) continue;
        // Brief landing animation in the first 2.0 seconds (from synced contract timer so co-op lands together)
        const float elapsed =
            (s.waves.contractDuration > 0.0f) ? std::max(0.0f, s.waves.contractDuration - s.waves.contractRemaining) : obj.age;
        const float landT = std::clamp(elapsed / 2.0f, 0.0f, 1.0f);
        const float dropHeight = (1.0f - landT) * (1.0f - landT) * 14.0f;
        const Vec3 pos = obj.pos + Vec3{0.0f, dropHeight, 0.0f};
        const Mat4 crateBasis = translation(pos + Vec3{0.0f, 0.38f, 0.0f}) * rotationY(obj.yaw);

        frame.world.push_back(makeInstance(crateBasis * scaling({1.14f, 0.74f, 0.80f}), 0x334036, InstanceKind::Normal,
                                           Shape::Bevel));
        frame.world.push_back(makeInstance(crateBasis * translation({0.0f, 0.35f, 0.0f}) * scaling({1.18f, 0.08f, 0.84f}),
                                           0x22272D, InstanceKind::Grate, Shape::Bevel));
        frame.world.push_back(makeInstance(crateBasis * translation({0.0f, -0.34f, 0.0f}) * scaling({1.20f, 0.08f, 0.86f}),
                                           0x1B1F24, InstanceKind::Normal, Shape::Box));
        const float blink = 0.65f + 0.35f * std::sin(t * 6.0f);
        const unsigned int barColor =
            s.waves.contractProgress > 0.01f ? scaleRgbRounded(0x46F0FF, blink) : scaleRgbRounded(0xFFB732, blink);
        for (float zSide : {-0.405f, 0.405f}) {
            shadowless.push_back(makeInstance(crateBasis * translation({0.0f, 0.08f, zSide}) *
                                                  scaling({0.84f, 0.09f, 0.03f}),
                                              barColor, InstanceKind::Emissive, Shape::Box));
        }
        shadowless.push_back(makeInstance(crateBasis * translation({0.0f, 0.44f, 0.0f}) *
                                              scaling({0.18f, 0.12f, 0.18f}),
                                          scaleRgbRounded(0xFF9E2C, blink), InstanceKind::Emissive, Shape::Cylinder));

        // Parachute canopy during drop
        if (landT < 0.99f) {
            const float canopyScale = 1.0f - landT * 0.25f;
            const Vec3 chutePos = pos + Vec3{0.0f, 3.2f * canopyScale, 0.0f};
            frame.world.push_back(makeInstance(translation(chutePos) * scaling({2.6f * canopyScale, 0.45f, 2.6f * canopyScale}),
                                               0xD8D4C6, InstanceKind::Normal, Shape::Cylinder));
            for (int k = 0; k < 4; ++k) {
                const float w = static_cast<float>(k) * (0.5f * PI) + 0.7854f;
                const Vec3 corner = pos + Vec3{std::cos(w) * 0.5f, 0.75f, std::sin(w) * 0.5f};
                const Vec3 top = chutePos + Vec3{std::cos(w) * 1.15f * canopyScale, -0.15f, std::sin(w) * 1.15f * canopyScale};
                const Vec3 mid = (corner + top) * 0.5f;
                const float h = length(top - corner);
                frame.world.push_back(makeInstance(translation(mid) * scaling({0.025f, h, 0.025f}), 0x8C8A80,
                                                   InstanceKind::Normal, Shape::Box));
            }
        }

        // Tall light beam (shadowless) + rising signal smoke column (soft particles)
        shadowless.push_back(makeInstance(translation(obj.pos + Vec3{0.0f, 8.2f, 0.0f}) *
                                              scaling({0.09f, 16.0f, 0.09f}),
                                          scaleRgbRounded(0xFF9C2E, 0.75f + 0.25f * blink), InstanceKind::Emissive,
                                          Shape::Cylinder));
        if (!frame.effects.thermal) {
            float smokeColor[3];
            linearFrom(0xFF9B38, smokeColor);
            for (int p = 0; p < 7; ++p) {
                const float phase = std::fmod(t * 0.42f + static_cast<float>(p) / 7.0f, 1.0f);
                const float h = 0.8f + phase * 12.5f;
                const float drift = 0.45f * phase * std::sin(t * 1.3f + static_cast<float>(p) * 1.7f);
                const float rad = 0.55f + phase * 1.35f;
                const float density = (1.0f - phase) * 0.42f;
                const Vec3 rPos = obj.pos + Vec3{drift, h, 0.35f * phase * std::cos(t + static_cast<float>(p))};
                frame.soft.push_back(makeSoftParticle(translation(rPos) * scaling({rad * 2.0f, rad * 1.8f, rad * 2.0f}),
                                                      smokeColor, density, 0.35f * (1.0f - phase), 0.15f, 0.75f,
                                                      static_cast<float>(p) * 2.3f));
            }
        }

        // Ground progress ring when securing with [E] (shadowless)
        if (s.waves.contractProgress > 0.01f) {
            const int totalSegs = 16;
            const int activeSegs = std::clamp(static_cast<int>(std::ceil(s.waves.contractProgress * totalSegs)), 1, totalSegs);
            const float step = 2.0f * PI / static_cast<float>(totalSegs);
            for (int k = 0; k < activeSegs; ++k) {
                const float w = static_cast<float>(k) * step;
                const Vec3 p = obj.pos + Vec3{std::cos(w) * 1.45f, 0.07f, std::sin(w) * 1.45f};
                shadowless.push_back(makeInstance(translation(p) * rotationY(-w) * scaling({0.09f, 0.05f, 0.44f}),
                                                  0x42F2FF, InstanceKind::Emissive, Shape::Box));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. Rare loot drops (Blue / Violet / Gold) with light pillars & tech modules
    // -------------------------------------------------------------------------
    for (const LootDrop& b : s.loot) {
        if (b.kind < LOOT_BUFF_DAMAGE && b.rarity == LootRarity::Normal) continue;
        const unsigned int color = lootColor(b);
        const float beamH = lootBeamHeight(b);
        const float pulse = 0.72f + 0.28f * std::sin(t * 4.5f + b.age * 2.0f);
        const float bob = 0.09f * std::sin(t * 3.2f + b.age);
        const float beamRad = (b.kind == LOOT_RENTAL_WEAPON) ? 0.085f : 0.058f;

        shadowless.push_back(makeInstance(translation(b.pos + Vec3{0.0f, 0.5f * beamH, 0.0f}) *
                                              scaling({beamRad, beamH, beamRad}),
                                          scaleRgbRounded(color, pulse), InstanceKind::Emissive, Shape::Cylinder));
        drawGlowRing(shadowless, b.pos + Vec3{0.0f, 0.05f, 0.0f}, 0.56f, 0.05f, 10, scaleRgbRounded(color, pulse),
                     t * 1.1f);

        const Mat4 mod = translation(b.pos + Vec3{0.0f, 0.42f + bob, 0.0f}) * rotationY(t * 1.9f + b.age);
        if (b.kind == LOOT_RENTAL_WEAPON) {
            frame.world.push_back(makeInstance(mod * scaling({0.64f, 0.20f, 0.28f}), 0x1A1E24, InstanceKind::Normal,
                                               Shape::Bevel));
            shadowless.push_back(makeInstance(mod * translation({0.0f, 0.0f, 0.145f}) * scaling({0.56f, 0.05f, 0.025f}),
                                              color, InstanceKind::Emissive, Shape::Box));
            shadowless.push_back(makeInstance(mod * translation({0.0f, 0.0f, -0.145f}) * scaling({0.56f, 0.05f, 0.025f}),
                                              color, InstanceKind::Emissive, Shape::Box));
            const Mat4 wSilhouette = mod * translation({0.0f, 0.28f, 0.0f}) * rotationZ(0.08f);
            shadowless.push_back(makeInstance(wSilhouette * scaling({0.56f, 0.075f, 0.065f}), 0xFFE066,
                                              InstanceKind::Emissive, Shape::Bevel));
            shadowless.push_back(makeInstance(wSilhouette * translation({-0.06f, -0.09f, 0.0f}) * rotationZ(0.22f) *
                                                  scaling({0.07f, 0.16f, 0.055f}),
                                              0xFFC424, InstanceKind::Emissive, Shape::Box));
        } else {
            frame.world.push_back(makeInstance(mod * scaling({0.38f, 0.26f, 0.38f}), 0x1D232B, InstanceKind::Normal,
                                               Shape::Bevel));
            shadowless.push_back(makeInstance(mod * scaling({0.41f, 0.075f, 0.41f}), color, InstanceKind::Emissive,
                                              Shape::Bevel));
            shadowless.push_back(makeInstance(mod * translation({0.0f, 0.24f, 0.0f}) * rotationZ(0.7854f) *
                                                  scaling({0.11f, 0.11f, 0.11f}),
                                              scaleRgbRounded(color, pulse), InstanceKind::Emissive, Shape::Bevel));
        }
    }

    // -------------------------------------------------------------------------
    // 5. Recon drone (UAV): circles high above the industrial yard
    // -------------------------------------------------------------------------
    if (s.waves.uavRemaining > 0.0f) {
        const float angle = t * 0.42f;
        const float radius = 29.0f;
        const Vec3 center{0.0f, 31.0f, -8.0f};
        const Vec3 pos = center + Vec3{std::cos(angle) * radius, 0.8f * std::sin(t * 0.9f), std::sin(angle) * radius};
        const float flightYaw = -angle;
        const Mat4 drone = translation(pos) * rotationY(flightYaw) * rotationZ(-0.26f);

        frame.world.push_back(makeInstance(drone * scaling({0.52f, 0.34f, 3.10f}), 0xCDD6DF, InstanceKind::Normal,
                                           Shape::Bevel));
        frame.world.push_back(makeInstance(drone * translation({0.0f, 0.04f, -0.15f}) * scaling({5.60f, 0.10f, 0.78f}),
                                           0xB8C4D0, InstanceKind::Normal, Shape::Bevel));
        frame.world.push_back(makeInstance(drone * translation({-0.55f, 0.32f, -1.25f}) * rotationZ(0.55f) *
                                               scaling({0.10f, 0.75f, 0.45f}),
                                           0x9AA8B6, InstanceKind::Normal, Shape::Wedge));
        frame.world.push_back(makeInstance(drone * translation({0.55f, 0.32f, -1.25f}) * rotationZ(-0.55f) *
                                               scaling({0.10f, 0.75f, 0.45f}),
                                           0x9AA8B6, InstanceKind::Normal, Shape::Wedge));
        const float radarPulse = 0.6f + 0.4f * std::sin(t * 6.5f);
        shadowless.push_back(makeInstance(drone * translation({0.0f, -0.26f, 0.75f}) *
                                              scaling({0.36f, 0.24f, 0.36f}),
                                          scaleRgbRounded(0x42F0FF, radarPulse), InstanceKind::Emissive, Shape::Cylinder));
        shadowless.push_back(makeInstance(drone * translation({-2.78f, 0.04f, -0.15f}) *
                                              scaling({0.18f, 0.16f, 0.22f}),
                                          0xFF2820, InstanceKind::Emissive, Shape::Bevel));
        shadowless.push_back(makeInstance(drone * translation({2.78f, 0.04f, -0.15f}) *
                                              scaling({0.18f, 0.16f, 0.22f}),
                                          0x32FF6A, InstanceKind::Emissive, Shape::Bevel));
        shadowless.push_back(makeInstance(drone * translation({0.0f, 0.0f, -1.62f}) *
                                              scaling({0.26f, 0.26f, 0.26f}),
                                          0xFF9C3A, InstanceKind::Emissive, Shape::Cylinder));
    }

    // -------------------------------------------------------------------------
    // 6. Mortar strike: green preview ground ring (while aiming) + warning rings & incoming shells
    // -------------------------------------------------------------------------
    const PlayerState& viewPl = (s.player.bledOut && s.spectator.active) ? s.spectator.player : s.player;
    if (!viewPl.dead && !viewPl.downed && !viewPl.bledOut && viewPl.mortarAiming) {
        const MortarPreview mv = computeMortarPreview(world, s, camera);
        if (mv.valid) {
            const float spreadRad = world.values() ? std::max(world.values()->killstreaks.mortarSpread, 2.0f) : 5.2f;
            const float pulse = 0.72f + 0.28f * std::sin(t * (mv.roofBlocked ? 9.0f : 4.2f));
            const unsigned int outerColor =
                mv.roofBlocked ? scaleRgbRounded(0xFFA820, pulse) : scaleRgbRounded(0x2EFF72, pulse);
            const unsigned int innerColor =
                mv.roofBlocked ? scaleRgbRounded(0xFF6B1A, 0.90f) : scaleRgbRounded(0x7CFFB0, 0.92f);

            drawGlowRing(shadowless, mv.groundPos + Vec3{0.0f, 0.06f, 0.0f}, spreadRad, 0.11f, 24, outerColor,
                         t * 0.45f);
            drawGlowRing(shadowless, mv.groundPos + Vec3{0.0f, 0.08f, 0.0f}, 1.45f, 0.075f, 14, innerColor,
                         -t * 1.1f);
            shadowless.push_back(makeInstance(translation(mv.groundPos + Vec3{0.0f, 0.07f, 0.0f}) *
                                                  scaling({1.2f, 0.04f, 0.09f}),
                                              innerColor, InstanceKind::Emissive, Shape::Box));
            shadowless.push_back(makeInstance(translation(mv.groundPos + Vec3{0.0f, 0.07f, 0.0f}) *
                                                  scaling({0.09f, 0.04f, 1.2f}),
                                              innerColor, InstanceKind::Emissive, Shape::Box));
        }
    }

    for (const MortarTarget& mz : s.mortarTargets) {
        if (mz.remaining <= 0.0f) continue;
        const float rem = smoothMortarRemaining(mz, gameTime);
        const float progress = 1.0f - std::clamp(rem / std::max(mz.duration, 0.1f), 0.0f, 1.0f);
        const float freq = 6.0f + progress * 14.0f;
        const float pulse = 0.55f + 0.45f * std::sin(t * freq);
        // Friendly player mortars (without Hardcore FF) in warm amber-orange, VEX/danger mortars in warning red.
        const bool friendly = mz.owner >= 0 && !s.waves.hardcore;
        const unsigned int outerColor = scaleRgbRounded(friendly ? 0xFF9E24 : 0xFF2418, pulse);
        const unsigned int innerColor = friendly ? 0xFFD25A : 0xFF7B2E;
        const unsigned int pillarColor = scaleRgbRounded(friendly ? 0xFFB034 : 0xFF3A18, 0.55f + 0.45f * pulse);

        const float warnRad = std::max(mz.radius * 0.85f, 1.5f);
        drawGlowRing(shadowless, mz.pos + Vec3{0.0f, 0.06f, 0.0f}, warnRad, 0.14f, 20, outerColor, t * 0.8f);
        drawGlowRing(shadowless, mz.pos + Vec3{0.0f, 0.08f, 0.0f}, warnRad * (1.0f - 0.75f * progress), 0.095f,
                     14, innerColor, -t * 1.6f);
        shadowless.push_back(makeInstance(translation(mz.pos + Vec3{0.0f, 0.07f, 0.0f}) * scaling({1.6f, 0.045f, 0.14f}),
                                          outerColor, InstanceKind::Emissive, Shape::Box));
        shadowless.push_back(makeInstance(translation(mz.pos + Vec3{0.0f, 0.07f, 0.0f}) * scaling({0.14f, 0.045f, 1.6f}),
                                          outerColor, InstanceKind::Emissive, Shape::Box));
        shadowless.push_back(makeInstance(translation(mz.pos + Vec3{0.0f, 3.2f, 0.0f}) * scaling({0.075f, 6.4f, 0.075f}),
                                          pillarColor, InstanceKind::Emissive, Shape::Cylinder));

        if (!frame.effects.thermal) {
            float smokeColor[3];
            linearFrom(friendly ? 0xFFAC38 : 0xFF3A28, smokeColor);
            for (int p = 0; p < 3; ++p) {
                const float phase = std::fmod(t * 0.9f + static_cast<float>(p) / 3.0f, 1.0f);
                const Vec3 rPos = mz.pos + Vec3{0.2f * std::sin(t * 3.0f + p), 0.4f + phase * 3.2f, 0.2f * std::cos(t * 2.5f + p)};
                const float r = 0.35f + phase * 0.7f;
                frame.soft.push_back(makeSoftParticle(translation(rPos) * scaling({r * 2.0f, r * 2.0f, r * 2.0f}),
                                                      smokeColor, 0.45f * (1.0f - phase), 0.35f, 0.2f, 0.7f,
                                                      static_cast<float>(p) * 1.9f));
            }
        }

        // Incoming glowing mortar rocket in smooth render-FPS dive (last 0.65 s)
        if (rem < 0.65f) {
            const float h = rem * 92.0f;
            const Vec3 shellPos = mz.pos + Vec3{0.0f, h, 0.0f};
            frame.world.push_back(makeInstance(translation(shellPos) * scaling({0.24f, 0.82f, 0.24f}), 0x35393E,
                                               InstanceKind::Normal, Shape::Cylinder));
            shadowless.push_back(makeInstance(translation(shellPos + Vec3{0.0f, 2.20f, 0.0f}) *
                                                  scaling({0.16f, 4.20f, 0.16f}),
                                              0xFFAA30, InstanceKind::Emissive, Shape::Cylinder));
            shadowless.push_back(makeInstance(translation(shellPos + Vec3{0.0f, 1.20f, 0.0f}) *
                                                  scaling({0.10f, 2.10f, 0.10f}),
                                              0xFFF2B8, InstanceKind::Emissive, Shape::Cylinder));
            if (!frame.effects.thermal) {
                const float exhaustRgb[3] = {0.72f, 0.66f, 0.60f};
                for (int k = 0; k < 3; ++k) {
                    const float dy = 2.8f + static_cast<float>(k) * 2.1f;
                    const float r = 0.26f + static_cast<float>(k) * 0.16f;
                    frame.soft.push_back(makeSoftParticle(
                        translation(shellPos + Vec3{0.0f, dy, 0.0f}) * scaling({r * 2.0f, r * 2.4f, r * 2.0f}),
                        exhaustRgb, 0.42f * (1.0f - 0.22f * static_cast<float>(k)), 0.55f, 0.35f, 0.75f,
                        t * 6.0f + static_cast<float>(k)));
                }
            }
        }
    }
    cleanupMortarViews(s.mortarTargets, gameTime);
}

void appendEventLights(const GameState& s, SceneFrame& frame, double frameTime) {
    const float t = static_cast<float>(frameTime);

    // 0) Phase 2 BIG BOSS Commander VEX first (max 4 slots so emergency-light drones still have plenty of room in blackout).
    appendVexLights(s, frame, frameTime);

    // 1) Supply crate: warm signal light
    if (frame.effects.lightCount < MAX_LIGHTS) {
        for (const WorldObject& obj : s.worldObjects) {
            if (obj.kind != WorldObjectKind::SupplyCrate) continue;
            if (frame.effects.lightCount >= MAX_LIGHTS) break;
            const float pulse = 0.80f + 0.20f * std::sin(t * 6.0f);
            PointLight l;
            l.pos = obj.pos + Vec3{0.0f, 1.35f, 0.0f};
            l.color[0] = 3.2f * pulse;
            l.color[1] = 1.65f * pulse;
            l.color[2] = 0.42f * pulse;
            l.radius = 13.0f;
            frame.effects.lights[frame.effects.lightCount++] = l;
        }
    }

    // 3) Active mortar danger circles: warning glow on the ground
    for (const MortarTarget& mz : s.mortarTargets) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        if (mz.remaining <= 0.0f) continue;
        const float nearFactor = mz.remaining < 0.75f ? 1.0f : 0.62f;
        const float pulse = 0.65f + 0.35f * std::sin(t * (mz.remaining < 0.75f ? 18.0f : 9.0f));
        const bool friendly = mz.owner >= 0 && !s.waves.hardcore;
        PointLight l;
        l.pos = mz.pos + Vec3{0.0f, 0.9f, 0.0f};
        l.color[0] = (friendly ? 3.8f : 4.2f) * pulse * nearFactor;
        l.color[1] = (friendly ? 1.65f : 0.45f) * pulse * nearFactor;
        l.color[2] = (friendly ? 0.28f : 0.18f) * pulse * nearFactor;
        l.radius = 11.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 3b) Mortar targeter: subtle green or yellow-orange target light on the ground
    const PlayerState& lightPl = (s.player.bledOut && s.spectator.active) ? s.spectator.player : s.player;
    if (frame.effects.lightCount < MAX_LIGHTS && lightPl.mortarAiming && lightPl.mortarTargetValid) {
        PointLight l;
        l.pos = lightPl.mortarTargetPos + Vec3{0.0f, 0.8f, 0.0f};
        if (lightPl.mortarRoofBlocked) {
            l.color[0] = 3.0f;
            l.color[1] = 1.6f;
            l.color[2] = 0.3f;
        } else {
            l.color[0] = 0.4f;
            l.color[1] = 2.8f;
            l.color[2] = 0.9f;
        }
        l.radius = 7.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 4) Legendary / Epic loot: soft ground shimmer if light slots are available
    for (const LootDrop& b : s.loot) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        if (b.rarity < LootRarity::Epic && b.kind != LOOT_RENTAL_WEAPON) continue;
        PointLight l;
        l.pos = b.pos + Vec3{0.0f, 0.85f, 0.0f};
        if (b.kind == LOOT_RENTAL_WEAPON || b.rarity == LootRarity::Legendary) {
            l.color[0] = 2.6f;
            l.color[1] = 1.9f;
            l.color[2] = 0.35f;
        } else {
            l.color[0] = 1.8f;
            l.color[1] = 0.55f;
            l.color[2] = 2.4f;
        }
        l.radius = 7.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 5) Phase-1 bosses: dynamic point lights (Pyro flame/tank, Technician drone, EMP, Sentry)
    appendBossLights(s, frame, frameTime);

    // 6) Blackout (Special wave & VEX blackout hack): nearest red emergency lights fill remaining dynamic light slots.
    if (isBlackoutActive(s)) {
        frame.effects.forceLights = true;
        if (frame.effects.lightCount < MAX_LIGHTS) {
            struct DistLight {
                float d2 = 0.0f;
                std::size_t idx = 0;
            };
            std::array<DistLight, EMERGENCY_LIGHT_POSITIONS.size()> sorted{};
            for (std::size_t i = 0; i < EMERGENCY_LIGHT_POSITIONS.size(); ++i) {
                const Vec3 d = EMERGENCY_LIGHT_POSITIONS[i] - frame.camera.eye;
                sorted[i] = {dot(d, d), i};
            }
            std::sort(sorted.begin(), sorted.end(),
                      [](const DistLight& a, const DistLight& b) { return a.d2 < b.d2; });

            for (const DistLight& dl : sorted) {
                if (frame.effects.lightCount >= MAX_LIGHTS) break;
                const float pulse = 0.76f + 0.24f * std::sin(t * 4.6f + static_cast<float>(dl.idx) * 1.15f);
                PointLight l;
                l.pos = blackoutDronePos(EMERGENCY_LIGHT_POSITIONS[dl.idx], t, dl.idx) + Vec3{0.0f, -0.35f, 0.0f};
                l.color[0] = 5.6f * pulse;
                l.color[1] = 0.38f * pulse;
                l.color[2] = 0.16f * pulse;
                l.radius = 20.0f;
                frame.effects.lights[frame.effects.lightCount++] = l;
            }
        }
    }
}

} // namespace milly
