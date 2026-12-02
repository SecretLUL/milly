// Co-op & Ping: 3D ping markers and downed pistol (Last Stand).
#include "client/scene_extras.h"

#include "client/weapon_model.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace milly {

namespace {

unsigned int pingColorHex(const GameState& s, const WorldPing& ping) {
    switch (ping.kind) {
    case PingKind::Enemy: {
        EnemyType type = EnemyType::Soldier;
        if (ping.targetIndex >= 0 && ping.targetIndex < static_cast<int>(s.soldiers.size()) &&
            s.soldiers[static_cast<std::size_t>(ping.targetIndex)].alive) {
            type = s.soldiers[static_cast<std::size_t>(ping.targetIndex)].type;
        } else if (ping.detail < static_cast<std::uint8_t>(ENEMY_TYPE_COUNT)) {
            type = static_cast<EnemyType>(ping.detail);
        }
        if (type == EnemyType::Juggernaut) return 0xFFCE48;
        if (type == EnemyType::Pyro) return 0xFF8A34;
        if (type == EnemyType::Phantom) return 0x60F5C8;
        if (type == EnemyType::Technician) return 0x58C6FF;
        if (type == EnemyType::CommanderVex) return 0xFF3A30;
        return 0xFF3630;
    }
    case PingKind::Sentry: return 0xFF6048;
    case PingKind::Barrel: return 0xFF8A22;
    case PingKind::Crate: return 0x3CE078;
    case PingKind::LootDrop: return 0xFFD24A;
    case PingKind::Location: return 0x4CE4FF;
    }
    return 0x4CE4FF;
}

Mat4 loadInstanceMat(const Instance& inst) {
    Mat4 m;
    std::memcpy(m.m, inst.transform, sizeof(m.m));
    return m;
}

void storeInstanceMat(Instance& inst, const Mat4& m) {
    std::memcpy(inst.transform, m.m, sizeof(m.m));
}

} // namespace

void appendSceneCoop(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                        SceneFrame& frame, std::vector<Instance>& shadowless, int hiddenTeammateSlot) {
    const float t = static_cast<float>(gameTime);

    // 1. 3D ping markers (glowing pin + pulsing base ring + rotating diamond, shadowless).
    for (const WorldPing& ping : s.pings) {
        const unsigned int color = pingColorHex(s, ping);
        const float fadeIn = smoothstep(ping.age / 0.14f);
        const float fadeOut = smoothstep((ping.duration - ping.age) / 0.55f);
        const float dist = length(ping.pos - camera.eye);
        const float sc = std::clamp(0.75f + dist * 0.018f, 0.75f, 2.25f) * fadeIn * fadeOut;
        if (sc <= 0.02f) continue;

        const float pulse = 0.88f + 0.16f * std::sin(t * 7.0f + static_cast<float>(ping.player) * 1.1f);
        const float bob = 0.10f * std::sin(t * 4.4f);

        // Slender vertical light pin
        const float pinHeight = ((ping.kind == PingKind::Enemy || ping.kind == PingKind::Sentry) ? 0.95f : 1.35f) * sc;
        shadowless.push_back(makeInstance(
            translation(ping.pos + Vec3{0.0f, 0.5f * pinHeight, 0.0f}) * scaling({0.032f * sc, pinHeight, 0.032f * sc}),
            color, InstanceKind::Emissive, Shape::Cylinder));

        // Floating, rotating diamond above the pin
        const float diamondSize = 0.21f * sc * pulse;
        shadowless.push_back(makeInstance(
            translation(ping.pos + Vec3{0.0f, pinHeight + (0.24f + bob) * sc, 0.0f}) * rotationY(t * 2.5f) *
                rotationZ(0.7854f) * rotationX(0.6155f) * scaling({diamondSize, diamondSize, diamondSize}),
            color, InstanceKind::Emissive, Shape::Bevel));

        // Tactical base ring (center disc + 4 pulsing ring segments)
        const float ringRadius = (0.26f + 0.15f * (0.5f + 0.5f * std::sin(t * 5.2f))) * sc;
        shadowless.push_back(makeInstance(
            translation(ping.pos + Vec3{0.0f, 0.035f, 0.0f}) * scaling({0.20f * sc, 0.030f, 0.20f * sc}),
            color, InstanceKind::Emissive, Shape::Cylinder));
        for (int seg = 0; seg < 4; ++seg) {
            const float w = t * 1.6f + static_cast<float>(seg) * (0.5f * PI);
            const Vec3 pos = ping.pos + Vec3{std::sin(w) * ringRadius, 0.055f, std::cos(w) * ringRadius};
            shadowless.push_back(makeInstance(
                translation(pos) * rotationY(w) * scaling({0.22f * sc, 0.032f, 0.042f * sc}),
                color, InstanceKind::Emissive, Shape::Bevel));
        }
    }

    // 2. Third-person pistol for downed co-op teammates (cached per weapon class).
    const Values* values = world.values();
    if (!values) return;
    struct PistolCache {
        bool built = false;
        std::uint64_t valuesChecksum = 0;
        WeaponModel model;
    };
    static PistolCache pistolCache[WEAPON_COUNT];
    const std::uint64_t valuesChecksum = values->checksum;
    for (const TeammateState& m : s.teammates) {
        if (!m.active || m.bledOut || m.dead || !m.downed) continue;
        if (m.slot == hiddenTeammateSlot) continue;
        const WeaponClass wClass = static_cast<WeaponClass>(m.activeWeaponKind);
        if (!isPistol(wClass)) continue;

        const int idx = std::clamp(static_cast<int>(wClass), 0, WEAPON_COUNT - 1);
        PistolCache& entry = pistolCache[idx];
        if (!entry.built || entry.valuesChecksum != valuesChecksum) {
            WeaponPose pose;
            pose.hands = false;
            buildWeaponModel(partsOf(*values, Build{}, wClass), pose, entry.model, wClass);
            entry.built = true;
            entry.valuesChecksum = valuesChecksum;
        }
        const WeaponModel& model = entry.model;

        // Tilted Last Stand pose right in front of the downed teammate's chest/hand.
        const Mat4 frameM = translation(m.pos + Vec3{0.0f, 0.64f, 0.0f}) * rotationY(m.yaw) * rotationX(-m.pitch) *
                            translation({-0.14f, -0.02f, 0.38f}) * rotationZ(0.20f) * scaling({1.15f, 1.15f, 1.15f});
        for (const WeaponPart& q : model.parts) {
            frame.world.push_back(makeInstance(frameM * q.transform, q.color, q.kind, q.shape));
        }
        if (m.muzzleFlash > 0.05f) {
            const float f = std::clamp(m.muzzleFlash, 0.0f, 1.0f);
            shadowless.push_back(makeInstance(
                frameM * translation(model.muzzle + Vec3{0.0f, 0.0f, 0.06f}) *
                    scaling({0.11f * f, 0.11f * f, 0.18f * f}),
                0xFFD884, InstanceKind::Emissive));
        }
    }
}

void adjustWeaponWhileDowned(const GameState& s, const CameraData& camera, SceneFrame& frame) {
    if (frame.nearView.empty()) return;
    const Mat4 cam = cameraTransform(camera);
    Mat4 invCam;
    if (!invert(cam, &invCam)) return;

    // Dramatic Last Stand tilt angle (matches tilted downed camera with roll += 0.18),
    // smoothly straightened when aiming down sights (ADS).
    const float ads = smoothstep(s.player.adsRatio);
    const float tilt = lerp(0.24f, 0.05f, ads);
    const float pitch = lerp(0.05f, 0.0f, ads);
    const Vec3 offset{lerp(-0.035f, 0.0f, ads), lerp(-0.032f, 0.0f, ads), lerp(-0.022f, 0.0f, ads)};

    const Mat4 deltaLocal = translation(offset) * rotationZ(tilt) * rotationX(pitch);
    const Mat4 deltaWorld = cam * deltaLocal * invCam;

    for (Instance& inst : frame.nearView) {
        storeInstanceMat(inst, deltaWorld * loadInstanceMat(inst));
    }

    Mat4 invDeltaWorld;
    if (frame.effects.weaponPatternView && invert(deltaWorld, &invDeltaWorld)) {
        frame.effects.weaponInvView = frame.effects.weaponInvView * invDeltaWorld;
    }
}

} // namespace milly
