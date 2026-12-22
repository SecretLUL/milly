// Equipment & RPG: 3D world models for Molotov fire fields, C4, Claymore,
// ammo/plate crates, flying RPG rockets/Molotovs/C4, Stim syringe (1st person) & dynamic fire lights.
#include "client/arm_colors.h"
#include "client/scene_extras.h"

#include "core/math.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

void addLineSegment(std::vector<Instance>& target, Vec3 from, Vec3 to, float thickness, unsigned int color) {
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 1.0e-4f) return;
    const Vec3 dir = d * (1.0f / l);
    const float yaw = std::atan2(dir.x, dir.z);
    const float pitch = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    const Mat4 transform = translation((from + to) * 0.5f) * rotationY(yaw) * rotationX(pitch) * scaling({thickness, thickness, l});
    target.push_back(makeInstance(transform, color, InstanceKind::Emissive, Shape::Box));
}

} // namespace

void appendSceneEquipment(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                             SceneFrame& frame, std::vector<Instance>& shadowless, bool spectatorFirstPerson) {
    const float t = static_cast<float>(gameTime);

    // --- 1. Molotov fire fields: glowing ember core on ground + flickering soft flames & sparks ---
    for (std::size_t idx = 0; idx < s.fireZones.size(); ++idx) {
        const FireField& ff = s.fireZones[idx];
        const float rem = std::clamp((ff.duration - ff.age) / 1.4f, 0.0f, 1.0f);
        const float buildup = std::clamp(ff.age / 0.25f, 0.0f, 1.0f);
        const float strength = rem * buildup;
        if (strength <= 0.01f) continue;

        const float r = ff.radius * (0.45f + 0.55f * buildup);
        // Charred scorch + glowing ember veins on the floor
        frame.world.push_back(makeInstance(translation(ff.pos + Vec3{0.0f, 0.008f, 0.0f}) *
                                               scaling({1.75f * r, 0.016f, 1.75f * r}),
                                           0x1C1410, InstanceKind::Normal, Shape::Cylinder));
        const float emberPulse = 0.78f + 0.22f * std::sin(t * 9.0f + static_cast<float>(idx) * 2.1f);
        shadowless.push_back(makeInstance(translation(ff.pos + Vec3{0.0f, 0.014f, 0.0f}) *
                                              scaling({1.25f * r * emberPulse, 0.012f, 1.25f * r * emberPulse}),
                                          0xFF5A14, InstanceKind::Emissive, Shape::Cylinder));

        // 7 flickering soft flame tongues distributed across the fire field
        float fBright[3], fWarm[3];
        linearFrom(0xFFCC44, fBright);
        linearFrom(0xE84412, fWarm);
        for (int k = 0; k < 7; ++k) {
            const float fk = static_cast<float>(k);
            const float ang = fk * 0.8976f + static_cast<float>(idx) * 1.7f + 0.15f * std::sin(t * 2.4f + fk);
            const float dist = k == 0 ? 0.0f : r * (0.28f + 0.52f * hash01(fk, static_cast<float>(idx)));
            const float flicker = 0.78f + 0.28f * std::sin(t * (11.0f + fk * 1.7f) + fk * 2.3f);
            const float w = (0.48f + 0.26f * hash01(fk + 3.0f, static_cast<float>(idx))) * strength * flicker;
            const float h = (0.75f + 0.48f * flicker) * strength;
            const Vec3 pos = ff.pos + Vec3{std::cos(ang) * dist, 0.42f * h, std::sin(ang) * dist};
            const float* color = (k % 2 == 0) ? fBright : fWarm;
            frame.soft.push_back(makeSoftParticle(translation(pos) * rotationY(ang + t * 0.7f) * scaling({w, h, w}),
                                                  color, 1.9f * strength, 1.0f, 0.55f, 0.85f, t * 1.8f + fk * 3.1f));
        }
    }

    // --- 2. Placed world objects (C4, Claymore, AmmoCrate, PlateCrate) ---
    for (std::size_t idx = 0; idx < s.worldObjects.size(); ++idx) {
        const WorldObject& obj = s.worldObjects[idx];
        switch (obj.kind) {
        case WorldObjectKind::C4: {
            const bool onWall = obj.charges == 1;
            const Mat4 basis = onWall
                                   ? (translation(obj.pos) * rotationY(obj.yaw) * rotationX(0.5f * PI))
                                   : (translation(obj.pos + Vec3{0.0f, 0.045f, 0.0f}) * rotationY(obj.yaw));
            // Olive/sand C4 brick + black straps + remote receiver + blinking red LED
            frame.world.push_back(makeInstance(basis * scaling({0.20f, 0.075f, 0.14f}), 0x8F8362,
                                               InstanceKind::WeaponPolymer, Shape::Bevel));
            frame.world.push_back(makeInstance(basis * translation({-0.055f, 0.0f, 0.0f}) * scaling({0.022f, 0.080f, 0.146f}),
                                               0x1C1E22, InstanceKind::WeaponPolymer, Shape::Box));
            frame.world.push_back(makeInstance(basis * translation({0.055f, 0.0f, 0.0f}) * scaling({0.022f, 0.080f, 0.146f}),
                                               0x1C1E22, InstanceKind::WeaponPolymer, Shape::Box));
            frame.world.push_back(makeInstance(basis * translation({0.0f, 0.048f, 0.0f}) * scaling({0.095f, 0.026f, 0.075f}),
                                               0x282C32, InstanceKind::WeaponSteel, Shape::Bevel));
            frame.world.push_back(makeInstance(basis * translation({0.035f, 0.085f, -0.020f}) * scaling({0.008f, 0.075f, 0.008f}),
                                               0x181A1E, InstanceKind::WeaponSteel, Shape::Cylinder));
            const bool blink = std::fmod(t + static_cast<float>(idx) * 0.23f, 0.70f) < 0.30f;
            shadowless.push_back(makeInstance(basis * translation({-0.020f, 0.064f, 0.012f}) * scaling({0.022f, 0.014f, 0.022f}),
                                              blink ? 0xFF2818 : 0x5A120E,
                                              blink ? InstanceKind::Emissive : InstanceKind::Normal, Shape::Cylinder));
            break;
        }
        case WorldObjectKind::Claymore: {
            const Mat4 basis = translation(obj.pos) * rotationY(obj.yaw);
            // Four slender folding legs in the ground
            for (float sx : {-0.075f, 0.075f}) {
                for (float sz : {-0.035f, 0.035f}) {
                    frame.world.push_back(makeInstance(basis * translation({sx, 0.065f, sz}) *
                                                           rotationZ(sx > 0.0f ? -0.22f : 0.22f) *
                                                           rotationX(sz > 0.0f ? 0.26f : -0.26f) *
                                                           scaling({0.012f, 0.14f, 0.012f}),
                                                       0x26292C, InstanceKind::WeaponSteel, Shape::Box));
                }
            }
            // Curved dark-olive Claymore body (3 segments forming the classic arc)
            const unsigned int olive = 0x384630;
            frame.world.push_back(makeInstance(basis * translation({0.0f, 0.165f, 0.012f}) * scaling({0.11f, 0.115f, 0.044f}),
                                               olive, InstanceKind::WeaponPolymer, Shape::Bevel));
            frame.world.push_back(makeInstance(basis * translation({-0.088f, 0.165f, -0.002f}) * rotationY(-0.28f) *
                                                   scaling({0.085f, 0.112f, 0.042f}),
                                               olive, InstanceKind::WeaponPolymer, Shape::Bevel));
            frame.world.push_back(makeInstance(basis * translation({0.088f, 0.165f, -0.002f}) * rotationY(0.28f) *
                                                   scaling({0.085f, 0.112f, 0.042f}),
                                               olive, InstanceKind::WeaponPolymer, Shape::Bevel));
            // Detonator caps & peep sight on top
            frame.world.push_back(makeInstance(basis * translation({-0.055f, 0.232f, 0.004f}) * scaling({0.020f, 0.024f, 0.020f}),
                                               0x23262A, InstanceKind::WeaponSteel, Shape::Cylinder));
            frame.world.push_back(makeInstance(basis * translation({0.055f, 0.232f, 0.004f}) * scaling({0.020f, 0.024f, 0.020f}),
                                               0x23262A, InstanceKind::WeaponSteel, Shape::Cylinder));
            frame.world.push_back(makeInstance(basis * translation({0.0f, 0.230f, 0.012f}) * scaling({0.026f, 0.016f, 0.018f}),
                                               0x1C1E22, InstanceKind::WeaponSteel, Shape::Box));
            // Two glowing red laser tripwires forward (armed once armRem <= 0; clipped against nearby walls)
            if (obj.armRem <= 0.0f) {
                const bool alarm = obj.triggerRem >= 0.0f;
                const unsigned int laserColor = alarm ? 0xFF7030 : 0xFF2018;
                const float thickness = alarm ? 0.010f : 0.0055f;
                const float beamLen = 3.1f;
                const std::vector<Block>& blocks = world.blocks();
                for (float angle : {-0.38f, 0.38f}) {
                    const Vec3 start = obj.pos + Vec3{0.0f, 0.185f, 0.0f} +
                                       Vec3{std::sin(obj.yaw + angle * 0.3f) * 0.05f, 0.0f,
                                            std::cos(obj.yaw + angle * 0.3f) * 0.05f};
                    const Vec3 dir{std::sin(obj.yaw + angle), 0.0f, std::cos(obj.yaw + angle)};
                    float len = beamLen;
                    for (const Block& b : blocks) {
                        const Vec3 diff = b.center - start;
                        const float r = 0.5f * length(b.size) + len;
                        if (dot(diff, diff) > r * r) continue;
                        const float d = rayHitsBox(start, dir, b.modelMatrix());
                        if (d >= 0.02f && d < len) len = d;
                    }
                    if (len > 0.04f) addLineSegment(shadowless, start, start + dir * len, thickness, laserColor);
                }
            }
            break;
        }
        case WorldObjectKind::AmmoCrate:
        case WorldObjectKind::PlateCrate: {
            const bool plates = obj.kind == WorldObjectKind::PlateCrate;
            const Mat4 basis = translation(obj.pos) * rotationY(obj.yaw);
            const unsigned int bodyColor = plates ? 0x2B3B4E : 0x3D4A34;
            const unsigned int frameColor = 0x1D2024;
            const unsigned int glowColor = plates ? 0x3CB8FF : 0xF5B432;
            const unsigned int innerColor = plates ? 0x486280 : 0xB89438;

            frame.world.push_back(makeInstance(basis * translation({0.0f, 0.19f, 0.0f}) * scaling({0.62f, 0.36f, 0.42f}),
                                               bodyColor, InstanceKind::WeaponPolymer, Shape::Bevel));
            frame.world.push_back(makeInstance(basis * translation({0.0f, 0.39f, 0.0f}) * scaling({0.66f, 0.07f, 0.46f}),
                                               plates ? 0x223040 : 0x2F3A28, InstanceKind::WeaponSteel, Shape::Bevel));
            for (float sx : {-0.28f, 0.28f}) {
                frame.world.push_back(makeInstance(basis * translation({sx, 0.19f, 0.0f}) * scaling({0.075f, 0.37f, 0.44f}),
                                                   frameColor, InstanceKind::WeaponSteel, Shape::Bevel));
                frame.world.push_back(makeInstance(basis * translation({sx * 1.15f, 0.24f, 0.0f}) * scaling({0.03f, 0.03f, 0.16f}),
                                                   0x4A5058, InstanceKind::WeaponSteel, Shape::Cylinder));
            }
            for (float sx : {-0.14f, 0.14f}) {
                for (float sz : {-0.215f, 0.215f}) {
                    frame.world.push_back(makeInstance(basis * translation({sx, 0.34f, sz}) * scaling({0.055f, 0.085f, 0.022f}),
                                                       0x6C747E, InstanceKind::WeaponBare, Shape::Bevel));
                }
            }
            for (int k = -1; k <= 1; ++k) {
                frame.world.push_back(makeInstance(basis * translation({0.14f * static_cast<float>(k), 0.44f, 0.0f}) *
                                                       scaling(plates ? Vec3{0.10f, 0.05f, 0.28f} : Vec3{0.08f, 0.05f, 0.24f}),
                                                   innerColor, InstanceKind::WeaponSteel, Shape::Bevel));
            }
            shadowless.push_back(makeInstance(basis * translation({0.0f, 0.34f, 0.0f}) * scaling({0.67f, 0.026f, 0.465f}),
                                              glowColor, InstanceKind::Emissive, Shape::Box));
            break;
        }
        case WorldObjectKind::ThrowingKnife: {
            // Retrievable stuck throwing knife: sleek steel blade + tactical grip + subtle retrieval glint.
            const float pitch = std::clamp(obj.armRem - 2.0f, -1.55f, 1.55f);
            const Mat4 km = translation(obj.pos) * rotationY(obj.yaw) * rotationX(pitch);
            // Embedded steel blade extending forward (+Z)
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, 0.055f}) * scaling({0.008f, 0.026f, 0.145f}),
                                               0xCBD4DE, InstanceKind::WeaponBare, Shape::Bevel));
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, 0.145f}) * rotationX(0.5f * PI) *
                                                   scaling({0.010f, 0.045f, 0.024f}),
                                               0xDCE4EC, InstanceKind::WeaponBare, Shape::Cone));
            // Crossguard & cord-wrapped tactical handle (-Z)
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, -0.020f}) * scaling({0.018f, 0.046f, 0.014f}),
                                               0x2B3038, InstanceKind::WeaponSteel, Shape::Bevel));
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, -0.088f}) * scaling({0.016f, 0.024f, 0.120f}),
                                               0x1E2228, InstanceKind::WeaponPolymer, Shape::Bevel));
            // Subtle pulsing retrieval glint on pommel so the player can spot & reclaim the knife
            const float glint = 0.55f + 0.45f * std::sin(t * 5.5f + obj.pos.x * 3.0f);
            shadowless.push_back(makeInstance(km * translation({0.0f, 0.0f, -0.152f}) * scaling({0.022f, 0.022f, 0.022f}),
                                              0x88E4FF, InstanceKind::Emissive, Shape::Bevel));
            (void)glint;
            break;
        }
        default:
            break;
        }
    }

    // --- 3. Flying projectiles (RPG rocket, Molotov bottle, thrown C4) ---
    const Mat4 camBasis = cameraTransform(camera);
    const Vec3 camRight{camBasis.m[0], camBasis.m[1], camBasis.m[2]};
    const Vec3 camUp{camBasis.m[4], camBasis.m[5], camBasis.m[6]};
    const std::string rpgAmmo = (world.build() && actsLike(static_cast<WeaponClass>(s.weapon.weaponClass), WeaponClass::Rpg))
                                    ? world.build()->in(Slot::Ammo)
                                    : std::string{};
    for (const Grenade& g : s.grenades) {
        if (g.kind == GRENADE_ROCKET) {
            // Distance check instead of g.age < 0.015f (g.age is not replicated in co-op snapshots).
            const float dist = length(g.pos - camera.eye);
            if (dist < 0.28f) continue;
            const Vec3 dir = length(g.vel) > 0.1f ? normalized(g.vel) : Vec3{0.0f, 0.0f, 1.0f};
            // On own hipfire launch, smoothly blend from the RPG muzzle onto the exact flight path.
            Vec3 showPos = g.pos;
            if (!g.fromEnemy && actsLike(static_cast<WeaponClass>(s.weapon.weaponClass), WeaponClass::Rpg) && dist < 5.5f) {
                const float u = std::clamp(1.0f - (dist - 0.70f) / 4.80f, 0.0f, 1.0f);
                const float smooth = u * u * (3.0f - 2.0f * u);
                const float hip = 1.0f - std::clamp(s.player.adsRatio, 0.0f, 1.0f);
                const Vec3 offset =
                    camRight * (0.130f * hip) + camUp * (-0.105f * hip - 0.068f * (1.0f - hip));
                showPos = showPos + offset * smooth;
            }
            const float yawR = std::atan2(dir.x, dir.z);
            const float pitchR = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
            const Mat4 rm = translation(showPos) * rotationY(yawR) * rotationX(pitchR);

            const bool tandem = !g.fromEnemy && rpgAmmo == "rocket_tandem";
            const bool thermobaric = !g.fromEnemy && rpgAmmo == "rocket_thermobaric";
            const bool fast = !g.fromEnemy && rpgAmmo == "rocket_fast";
            const unsigned int headColor = tandem ? 0x2A3035 : (thermobaric ? 0x5E3E2E : (fast ? 0x354D66 : 0x445235));
            const unsigned int neckColor = tandem ? 0x22262B : (thermobaric ? 0x463024 : (fast ? 0x293B4E : 0x323E27));
            const unsigned int bandColor = tandem ? 0xE2AE28 : (thermobaric ? 0xE85828 : (fast ? 0x6CB6F0 : 0u));
            const float maxD = thermobaric ? 0.104f : (fast ? 0.078f : 0.094f);

            // Propellant tube + unfolded stabilizing fins at rear
            frame.world.push_back(makeInstance(rm * translation({0.0f, 0.0f, -0.14f}) * rotationX(0.5f * PI) *
                                                   scaling({0.036f, 0.34f, 0.036f}),
                                               neckColor, InstanceKind::WeaponSteel, Shape::Cylinder));
            frame.world.push_back(makeInstance(rm * translation({0.0f, 0.0f, -0.27f}) * scaling({0.15f, 0.007f, 0.085f}),
                                               0x282C30, InstanceKind::WeaponSteel, Shape::Box));
            frame.world.push_back(makeInstance(rm * translation({0.0f, 0.0f, -0.27f}) * scaling({0.007f, 0.15f, 0.085f}),
                                               0x282C30, InstanceKind::WeaponSteel, Shape::Box));

            // PG-7V warhead silhouette
            frame.world.push_back(makeInstance(rm * translation({0.0f, 0.0f, 0.08f}) * rotationX(-0.5f * PI) *
                                                   scaling({maxD, 0.12f, maxD}),
                                               headColor, InstanceKind::WeaponSteel, Shape::Frustum));
            if (bandColor != 0u) {
                frame.world.push_back(makeInstance(rm * translation({0.0f, 0.0f, 0.145f}) * rotationX(0.5f * PI) *
                                                       scaling({maxD + 0.004f, 0.018f, maxD + 0.004f}),
                                                   bandColor, InstanceKind::WeaponSteel, Shape::Cylinder));
            }
            frame.world.push_back(makeInstance(rm * translation({0.0f, 0.0f, 0.235f}) * rotationX(0.5f * PI) *
                                                   scaling({maxD, 0.19f, maxD}),
                                               headColor, InstanceKind::WeaponSteel, Shape::Cone));
            frame.world.push_back(makeInstance(rm * translation({0.0f, 0.0f, 0.325f}) * rotationX(0.5f * PI) *
                                                   scaling({0.014f, 0.030f, 0.014f}),
                                               0xC6CCD4, InstanceKind::WeaponBare, Shape::Cylinder));

            // Glowing conical rocket exhaust plume at rear (shadowless)
            const float flicker = 0.86f + 0.28f * std::sin(t * 48.0f + g.pos.x * 7.0f + g.pos.z * 7.0f);
            shadowless.push_back(makeInstance(rm * translation({0.0f, 0.0f, -0.45f}) * rotationX(-0.5f * PI) *
                                                  scaling({0.082f * flicker, 0.28f * flicker, 0.082f * flicker}),
                                              0xFF7B20, InstanceKind::Emissive, Shape::Cone));
            shadowless.push_back(makeInstance(rm * translation({0.0f, 0.0f, -0.40f}) * rotationX(-0.5f * PI) *
                                                  scaling({0.046f * flicker, 0.17f * flicker, 0.046f * flicker}),
                                              0xFFF2A8, InstanceKind::Emissive, Shape::Cone));
        } else if (g.kind == GRENADE_MOLOTOV) {
            const Mat4 mm = translation(g.pos) * rotationY(g.spin) * rotationX(g.spin * 1.4f);
            frame.world.push_back(makeInstance(mm * scaling({0.072f, 0.17f, 0.072f}), 0x8A4E1E, InstanceKind::Glass, Shape::Cylinder));
            frame.world.push_back(makeInstance(mm * translation({0.0f, 0.11f, 0.0f}) * scaling({0.032f, 0.075f, 0.032f}),
                                               0x784218, InstanceKind::Glass, Shape::Cylinder));
            shadowless.push_back(makeInstance(mm * translation({0.0f, 0.17f, 0.0f}) * scaling({0.055f, 0.085f, 0.055f}),
                                              0xFF9428, InstanceKind::Emissive, Shape::Bevel));
        } else if (g.kind == GRENADE_C4) {
            const Mat4 cm = translation(g.pos) * rotationY(g.spin) * rotationX(g.spin * 0.9f);
            frame.world.push_back(makeInstance(cm * scaling({0.18f, 0.07f, 0.13f}), 0x8F8362, InstanceKind::WeaponPolymer,
                                               Shape::Bevel));
            shadowless.push_back(makeInstance(cm * translation({0.0f, 0.045f, 0.0f}) * scaling({0.03f, 0.02f, 0.03f}),
                                              0xFF2818, InstanceKind::Emissive, Shape::Cylinder));
        } else if (g.kind == GRENADE_CRYO) {
            // Frosted cryogenic canister with icy-cyan glowing core band & frost shimmer.
            const Mat4 cr = translation(g.pos) * rotationY(g.spin) * rotationX(g.resting ? 1.5708f : g.spin * 1.4f);
            frame.world.push_back(makeInstance(cr * scaling({0.070f, 0.122f, 0.070f}), 0x354A5C, InstanceKind::WeaponSteel,
                                               Shape::Cylinder));
            frame.world.push_back(makeInstance(cr * translation({0.0f, 0.066f, 0.0f}) * scaling({0.056f, 0.022f, 0.056f}),
                                               0xB4D8EA, InstanceKind::WeaponBare, Shape::Cylinder));
            frame.world.push_back(makeInstance(cr * translation({0.0f, -0.066f, 0.0f}) * scaling({0.056f, 0.022f, 0.056f}),
                                               0xB4D8EA, InstanceKind::WeaponBare, Shape::Cylinder));
            const float pulse = 0.65f + 0.35f * std::sin(t * 16.0f + g.pos.x * 5.0f);
            shadowless.push_back(makeInstance(cr * scaling({0.080f, 0.044f, 0.080f}),
                                              pulse > 0.8f ? 0xCCF8FF : 0x5CE6FF, InstanceKind::Emissive, Shape::Cylinder));
            if (!g.resting && length(g.vel) > 0.5f) {
                const Vec3 back = normalized(g.vel) * -1.0f;
                const Vec3 mid = g.pos + back * 0.45f;
                const float yawT = std::atan2(back.x, back.z);
                const float pitchT = -std::asin(std::clamp(back.y, -1.0f, 1.0f));
                shadowless.push_back(makeInstance(translation(mid) * rotationY(yawT) * rotationX(pitchT) *
                                                      scaling({0.024f, 0.024f, 0.85f}),
                                                  0x8AF0FF, InstanceKind::Emissive, Shape::Box));
            }
        } else if (g.kind == GRENADE_THROWING_KNIFE) {
            // Fast end-over-end spinning tactical throwing knife with crisp silver glint.
            const Vec3 dir = length(g.vel) > 0.1f ? normalized(g.vel) : Vec3{0.0f, 0.0f, 1.0f};
            const float yawK = std::atan2(dir.x, dir.z);
            const float pitchK = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
            const Mat4 km = translation(g.pos) * rotationY(yawK) * rotationX(pitchK + g.spin);
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, 0.055f}) * scaling({0.009f, 0.028f, 0.155f}),
                                               0xD2DCE6, InstanceKind::WeaponBare, Shape::Bevel));
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, 0.150f}) * rotationX(0.5f * PI) *
                                                   scaling({0.011f, 0.048f, 0.026f}),
                                               0xE6EEF6, InstanceKind::WeaponBare, Shape::Cone));
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, -0.020f}) * scaling({0.018f, 0.048f, 0.014f}),
                                               0x2B3038, InstanceKind::WeaponSteel, Shape::Bevel));
            frame.world.push_back(makeInstance(km * translation({0.0f, 0.0f, -0.088f}) * scaling({0.016f, 0.024f, 0.120f}),
                                               0x1E2228, InstanceKind::WeaponPolymer, Shape::Bevel));
            if (length(g.vel) > 2.0f) {
                const Vec3 back = dir * -1.0f;
                const Vec3 mid = g.pos + back * 0.35f;
                shadowless.push_back(makeInstance(translation(mid) * rotationY(yawK) * rotationX(pitchK) *
                                                      scaling({0.012f, 0.012f, 0.65f}),
                                                  0xD4E4F2, InstanceKind::Emissive, Shape::Box));
            }
        }
    }

    // --- 4. First-person Stim syringe (crisp auto-injector animation in left hand) ---
    const PlayerState& stimPl =
        (s.player.bledOut && spectatorFirstPerson && s.spectator.active) ? s.spectator.player : s.player;
    if (stimPl.stimRatio > 0.01f && !stimPl.dead && !stimPl.downed && !stimPl.bledOut) {
        const float u = 1.0f - std::clamp(stimPl.stimRatio, 0.0f, 1.0f); // 0 -> 1
        const float inOut = std::sin(std::clamp(u, 0.0f, 1.0f) * PI);
        const float push = std::clamp((u - 0.30f) / 0.35f, 0.0f, 1.0f);
        const Mat4 cam = cameraTransform(camera);
        const Mat4 syringe = cam *
                             translation({-0.14f + 0.06f * inOut, -0.22f + 0.13f * inOut - 0.03f * push, 0.32f + 0.06f * inOut}) *
                             rotationY(0.32f) * rotationX(-0.55f + 0.25f * push) * rotationZ(-0.42f);
        frame.nearView.push_back(makeInstance(syringe * scaling({0.026f, 0.115f, 0.026f}), 0x262C32, InstanceKind::WeaponPolymer,
                                          Shape::Cylinder));
        const float fill = 1.0f - 0.75f * push;
        frame.nearView.push_back(makeInstance(syringe * translation({0.0f, -0.012f * push, 0.0f}) *
                                              scaling({0.029f, 0.056f * fill, 0.029f}),
                                          0x2CF0B8, InstanceKind::Emissive, Shape::Cylinder));
        frame.nearView.push_back(makeInstance(syringe * translation({0.0f, -0.072f, 0.0f}) * scaling({0.008f, 0.032f, 0.008f}),
                                          0xC8D0D8, InstanceKind::WeaponBare, Shape::Cylinder));
        frame.nearView.push_back(makeInstance(syringe * translation({0.0f, 0.072f - 0.026f * push, 0.0f}) *
                                              scaling({0.022f, 0.030f, 0.022f}),
                                          0xD84830, InstanceKind::WeaponPolymer, Shape::Cylinder));
        frame.nearView.push_back(makeInstance(syringe * translation({-0.024f, 0.005f, -0.018f}) *
                                              scaling({0.052f, 0.068f, 0.052f}),
                                          armColors().glove, InstanceKind::WeaponPolymer, Shape::Bevel));
    }
}

void appendEquipmentLights(const GameState& s, SceneFrame& frame, double frameTime) {
    const float t = static_cast<float>(frameTime);

    // Flickering warm fire lights for all active Molotov fire fields.
    for (std::size_t idx = 0; idx < s.fireZones.size(); ++idx) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        const FireField& ff = s.fireZones[idx];
        const float rem = std::clamp((ff.duration - ff.age) / 1.4f, 0.0f, 1.0f);
        const float buildup = std::clamp(ff.age / 0.20f, 0.0f, 1.0f);
        const float strength = rem * buildup;
        if (strength <= 0.02f) continue;

        const float fIdx = static_cast<float>(idx);
        const float flicker = 0.84f + 0.16f * std::sin(t * 17.3f + fIdx * 2.7f) +
                              0.08f * std::sin(t * 31.1f + fIdx * 5.3f);
        PointLight l;
        l.pos = ff.pos + Vec3{0.08f * std::sin(t * 9.5f + fIdx), 0.72f, 0.08f * std::cos(t * 8.1f + fIdx)};
        l.color[0] = 3.4f * strength * flicker;
        l.color[1] = 1.45f * strength * flicker;
        l.color[2] = 0.30f * strength * flicker;
        l.radius = std::max(ff.radius * 2.8f, 7.5f);
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // Bright thruster light on every flying RPG-7 rocket.
    for (const Grenade& g : s.grenades) {
        if (g.kind != GRENADE_ROCKET) continue;
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        PointLight l;
        l.pos = g.pos;
        l.color[0] = 3.6f;
        l.color[1] = 1.85f;
        l.color[2] = 0.45f;
        l.radius = 8.5f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }
}

} // namespace milly
