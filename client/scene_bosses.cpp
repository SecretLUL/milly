// Phase-1 Bosses: 3D models, animations & VFX for Pyro, Phantom, and Technician.
// All weakpoint geometries (Pyro back tank, Technician shield drone, sentry dimensions) come
// directly from core/figures.h & core/game_state.h so hitboxes and 3D visuals match exactly.
#include "client/color.h"
#include "client/scene_extras.h"

#include "core/figures.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

void addPipeBetween(std::vector<Instance>& target, Vec3 from, Vec3 to, float diameter, unsigned int color,
                    InstanceKind kind = InstanceKind::Normal) {
    const Vec3 d = to - from;
    const float l = length(d);
    if (l < 1.0e-4f) return;
    const Vec3 y = d * (1.0f / l);
    Vec3 x = cross(std::fabs(y.y) > 0.92f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, y);
    x = length(x) > 1.0e-4f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 z = cross(x, y);
    const Vec3 mid = (from + to) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * diameter, m.m[1] = x.y * diameter, m.m[2] = x.z * diameter;
    m.m[4] = y.x * l, m.m[5] = y.y * l, m.m[6] = y.z * l;
    m.m[8] = z.x * diameter, m.m[9] = z.y * diameter, m.m[10] = z.z * diameter;
    m.m[12] = mid.x, m.m[13] = mid.y, m.m[14] = mid.z;
    target.push_back(makeInstance(m, color, kind, Shape::Cylinder));
}

float clipRayToWorld(const World& world, Vec3 start, Vec3 dir, float maxLen) {
    float best = maxLen;
    for (const Block& b : world.blocks()) {
        if (b.kind == BlockKind::Railing || b.kind == BlockKind::Marker) continue;
        const Vec3 diff = b.center - start;
        const float r = 0.5f * length(b.size) + best;
        if (dot(diff, diff) > r * r) continue;
        const float d = rayHitsBox(start, dir, b.modelMatrix());
        if (d >= 0.08f && d < best) best = d;
    }
    return best;
}

} // namespace

// -----------------------------------------------------------------------------
// 1. Pyro: 3D enemy flamethrower (M2 wand prop) & back tank (weakpoint)
// -----------------------------------------------------------------------------
void drawPyroFlamethrowerProp(std::vector<Instance>& instances, std::vector<Instance>* shadowless, const Mat4& frame,
                              bool tankIntact, bool flameActive, float fade, double gameTime) {
    auto part = [&](const Mat4& local, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel,
                    Shape shape = Shape::Bevel) {
        if (fade > 0.0f) {
            instances.push_back(makeFadedInstance(frame * local, color, fade, shape));
        } else {
            instances.push_back(makeInstance(frame * local, color, kind, shape));
        }
    };

    const unsigned int pipeColor = tankIntact ? 0x26292E : 0x1A1817;
    const unsigned int oliveBody = tankIntact ? 0x4A523B : 0x262421;
    const unsigned int brass = tankIntact ? 0xB8943C : 0x4A3F2B;
    const unsigned int nozzleMetal = tankIntact ? 0x4D4A44 : 0x221F1D;

    // 1. Rear hose fitting + brass coupling
    part(translation({0.0f, 0.0f, -0.40f}) * rotationX(0.5f * PI) * scaling({0.036f, 0.08f, 0.036f}), 0x1A1B1D,
         InstanceKind::WeaponPolymer, Shape::Cylinder);
    part(translation({0.0f, 0.0f, -0.34f}) * rotationX(0.5f * PI) * scaling({0.050f, 0.038f, 0.050f}), brass,
         InstanceKind::Gold, Shape::Cylinder);
    // Rear vertical knurled safety grip + pressure lever
    part(translation({0.0f, -0.015f, -0.27f}) * scaling({0.044f, 0.052f, 0.075f}), oliveBody);
    part(translation({0.0f, -0.105f, -0.275f}) * rotationX(0.14f) * scaling({0.036f, 0.145f, 0.042f}), 0x151618,
         InstanceKind::WeaponPolymer);
    part(translation({0.0f, -0.100f, -0.242f}) * rotationX(0.14f) * scaling({0.014f, 0.115f, 0.016f}), 0x35383E);

    // 2. Long M2 central tube with front brass collar
    part(translation({0.0f, 0.0f, -0.19f}) * rotationX(0.5f * PI) * scaling({0.042f, 0.032f, 0.042f}), brass,
         InstanceKind::Gold, Shape::Cylinder);
    part(translation({0.0f, 0.0f, -0.01f}) * rotationX(0.5f * PI) * scaling({0.026f, 0.36f, 0.026f}), pipeColor,
         InstanceKind::WeaponSteel, Shape::Cylinder);

    // 3. Front igniter housing with angled pistol grip, trigger guard & red safety
    part(translation({0.0f, -0.008f, 0.21f}) * scaling({0.050f, 0.068f, 0.17f}), oliveBody);
    part(translation({0.0f, -0.008f, 0.21f}) * scaling({0.054f, 0.022f, 0.12f}), 0xD89E1C, InstanceKind::Normal);
    part(translation({0.0f, -0.095f, 0.165f}) * rotationX(-0.24f) * scaling({0.036f, 0.140f, 0.046f}), 0x3A3328,
         InstanceKind::WeaponPolymer);
    part(translation({0.0f, -0.062f, 0.235f}) * scaling({0.018f, 0.038f, 0.056f}), 0x1B1D20);
    part(translation({0.0f, -0.045f, 0.275f}) * scaling({0.022f, 0.014f, 0.020f}), 0xD4241A, InstanceKind::Normal);

    // 4. Distinctive M2 igniter nozzle at front: thick flange + vented cylinder + conical nozzle bell
    part(translation({0.0f, 0.0f, 0.32f}) * rotationX(0.5f * PI) * scaling({0.092f, 0.040f, 0.092f}), nozzleMetal,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(translation({0.0f, 0.0f, 0.38f}) * rotationX(0.5f * PI) * scaling({0.082f, 0.095f, 0.082f}), nozzleMetal,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(translation({0.0f, 0.0f, 0.455f}) * rotationX(0.5f * PI) * scaling({0.078f, 0.072f, 0.078f}), 0x35312D,
         InstanceKind::WeaponSteel, Shape::Frustum);

    // 5. Pilot flame at the muzzle while the back tank is intact
    if (fade <= 0.0f && tankIntact) {
        const float t = static_cast<float>(gameTime);
        const float flicker = 0.85f + 0.22f * std::sin(t * 28.0f + frame.m[12] * 3.0f);
        std::vector<Instance>& target = shadowless ? *shadowless : instances;
        const float scale = flameActive ? 1.85f : 1.0f;
        target.push_back(makeInstance(frame * translation({0.0f, 0.0f, 0.515f}) * rotationX(0.5f * PI) *
                                          scaling({0.044f * flicker * scale, 0.095f * flicker * scale, 0.044f * flicker * scale}),
                                      flameActive ? 0xFF8C1A : 0xFFA428, InstanceKind::Emissive, Shape::Cone));
        target.push_back(makeInstance(frame * translation({0.0f, 0.0f, 0.500f}) * rotationX(0.5f * PI) *
                                          scaling({0.022f * flicker * scale, 0.055f * flicker * scale, 0.022f * flicker * scale}),
                                      0xFFF0B0, InstanceKind::Emissive, Shape::Cone));
    }
}

void addPyroTank(std::vector<Instance>& world, std::vector<Instance>& shadowless, const SoldierState& soldier,
                 const FigurePose& pose, double gameTime) {
    const PyroTankGeometry tg = computePyroTank(soldier.figure);
    const Vec3 dim = obbSizeOf(tg.box); // exact (0.40, 0.58, 0.26) from core/figures.cpp
    const Mat4& r = tg.frame;
    const float flash = soldier.hitFlash;
    const float t = static_cast<float>(gameTime);

    auto warm = [&](const Mat4& m, unsigned int color, Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(m, brighten(color, 0.50f * flash), InstanceKind::Warm, shape));
    };

    if (soldier.tankIntact) {
        // Exclusive to Pyro boss: large, glowing orange-red M2 triple-cylinder pressure tank as a clear weakpoint.
        const float pulse = soldier.flameActive ? (0.86f + 0.14f * std::sin(t * 16.0f)) : (0.90f + 0.10f * std::sin(t * 5.0f));
        const unsigned int tankRed = brighten(0xEE3610, 0.40f * flash);
        const unsigned int tankOrange = brighten(0xFF5A16, 0.40f * flash);
        const unsigned int tankGlow = scaleRgb(0xFF6A18, pulse);

        // Sturdy dark M2 carrier frame behind the back
        warm(r * translation({0.0f, 0.0f, 0.34f * dim.z}) * scaling({0.88f * dim.x, 0.90f * dim.y, 0.16f * dim.z}),
             0x1E2024, Shape::Bevel);
        warm(r * translation({0.0f, -0.46f * dim.y, 0.0f}) * scaling({0.94f * dim.x, 0.07f * dim.y, 0.80f * dim.z}),
             0x25282C, Shape::Bevel);
        warm(r * translation({0.0f, 0.44f * dim.y, 0.08f * dim.z}) * scaling({0.84f * dim.x, 0.06f * dim.y, 0.45f * dim.z}),
             0x25282C, Shape::Bevel);

        // Two large vertical orange-red main fuel cylinders left & right (exact in OBB dim.x / dim.y / dim.z)
        const float cylD = 0.46f * dim.x; // ~0.184 m diameter
        const float cylH = 0.86f * dim.y; // ~0.50 m height
        for (float side : {-0.26f * dim.x, 0.26f * dim.x}) {
            warm(r * translation({side, 0.02f * dim.y, -0.02f * dim.z}) * scaling({cylD, cylH, cylD}), tankRed,
                 Shape::Cylinder);
            warm(r * translation({side, 0.45f * dim.y, -0.02f * dim.z}) *
                     scaling({cylD * 0.84f, 0.09f * dim.y, cylD * 0.84f}),
                 tankOrange, Shape::Frustum);
            warm(r * translation({side, 0.51f * dim.y, -0.02f * dim.z}) *
                     scaling({0.055f, 0.040f, 0.055f}),
                 0xC49C3A, Shape::Cylinder);
            // Black retaining band + glowing orange-red pressure stripe (immediately readable as weakpoint)
            warm(r * translation({side, 0.02f * dim.y, -0.02f * dim.z}) *
                     scaling({cylD + 0.012f, 0.045f, cylD + 0.012f}),
                 0x191B1E, Shape::Cylinder);
            shadowless.push_back(makeInstance(
                r * translation({side, 0.16f * dim.y, -0.02f * dim.z}) *
                    scaling({cylD + 0.014f, 0.055f, cylD + 0.014f}),
                tankGlow, InstanceKind::Emissive, Shape::Cylinder));
            shadowless.push_back(makeInstance(
                r * translation({side, -0.14f * dim.y, -0.02f * dim.z}) *
                    scaling({cylD + 0.014f, 0.048f, cylD + 0.014f}),
                0xFFAA22, InstanceKind::Emissive, Shape::Cylinder));
        }

        // Smaller center pressure bottle (classic M2 center cartridge, protruding backward & glowing)
        const float pressD = 0.36f * dim.x;
        warm(r * translation({0.0f, 0.08f * dim.y, -0.26f * dim.z}) * scaling({pressD, 0.58f * dim.y, pressD}),
             tankOrange, Shape::Cylinder);
        warm(r * translation({0.0f, 0.38f * dim.y, -0.26f * dim.z}) *
                 scaling({pressD * 0.85f, 0.09f * dim.y, pressD * 0.85f}),
             0xFF7020, Shape::Frustum);
        // Glowing core indicator on the back of the center bottle
        shadowless.push_back(makeInstance(
            r * translation({0.0f, 0.08f * dim.y, -0.47f * dim.z}) * scaling({0.095f, 0.16f, 0.032f}),
            scaleRgb(0xFF4210, pulse), InstanceKind::Emissive, Shape::Bevel));
        shadowless.push_back(makeInstance(
            r * translation({0.0f, 0.08f * dim.y, -0.49f * dim.z}) * scaling({0.052f, 0.11f, 0.022f}),
            0xFFD860, InstanceKind::Emissive, Shape::Bevel));

        // Brass valve block below + flexible black fuel hose to the flamethrower weapon
        warm(r * translation({0.0f, -0.32f * dim.y, -0.24f * dim.z}) * scaling({0.14f, 0.09f, 0.09f}), 0xC49A36,
             Shape::Bevel);
        const Vec3 tankPort = transformPoint(r, {-0.14f, -0.22f, -0.06f});
        const Mat4& weapon = pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world;
        const Vec3 sx{weapon.m[0], weapon.m[1], weapon.m[2]};
        const Vec3 sy{weapon.m[4], weapon.m[5], weapon.m[6]};
        const Vec3 sz{weapon.m[8], weapon.m[9], weapon.m[10]};
        const Mat4 weaponFrame = weapon * scaling({1.0f / std::max(length(sx), 1.0e-4f),
                                                   1.0f / std::max(length(sy), 1.0e-4f),
                                                   1.0f / std::max(length(sz), 1.0e-4f)});
        const Vec3 weaponPort = transformPoint(weaponFrame, {0.0f, 0.0f, -0.42f});
        const Vec3 loopMid = transformPoint(r, {-0.30f, -0.30f, 0.16f});
        addPipeBetween(world, tankPort, loopMid, 0.034f, 0x17181B, InstanceKind::Warm);
        addPipeBetween(world, loopMid, weaponPort, 0.032f, 0x17181B, InstanceKind::Warm);
    } else {
        // Destroyed tank: blown-open, charred frame with torn dark stubs & glowing embers
        warm(r * translation({0.0f, 0.0f, 0.32f * dim.z}) * scaling({0.84f * dim.x, 0.84f * dim.y, 0.14f * dim.z}),
             0x1A1817, Shape::Bevel);
        warm(r * translation({-0.25f * dim.x, -0.22f * dim.y, -0.02f * dim.z}) * rotationZ(0.24f) *
                 scaling({0.14f, 0.20f, 0.14f}),
             0x221E1C, Shape::Cylinder);
        warm(r * translation({0.24f * dim.x, -0.18f * dim.y, -0.04f * dim.z}) * rotationZ(-0.30f) *
                 scaling({0.13f, 0.24f, 0.13f}),
             0x1E1B19, Shape::Cylinder);
        warm(r * translation({0.04f * dim.x, -0.30f * dim.y, -0.10f * dim.z}) * rotationX(0.35f) *
                 scaling({0.10f, 0.16f, 0.10f}),
             0x2C2420, Shape::Wedge);
        // Faintly pulsing embers in the mangled valve block
        const float ember = 0.55f + 0.45f * std::sin(t * 7.5f + tg.center.x);
        shadowless.push_back(makeInstance(
            r * translation({0.0f, -0.18f * dim.y, -0.10f * dim.z}) * scaling({0.12f, 0.09f, 0.08f}),
            scaleRgb(0xFF4210, ember), InstanceKind::Emissive, Shape::Bevel));
    }
}

// -----------------------------------------------------------------------------
// 2. Phantom: Katana (back scabbard vs. drawn blade + slash arc), 4-blade shuriken & teleport VFX
// -----------------------------------------------------------------------------
void drawShuriken(std::vector<Instance>& target, std::vector<Instance>* shadowless, const Mat4& basis, float radius,
                  bool inFlight, float fade) {
    const float r = std::max(radius, 0.02f);
    const float h = r * 0.145f; // base thickness; each layer uses its own Y thickness to avoid z-fighting

    auto part = [&](const Mat4& local, unsigned int color, InstanceKind kind, Shape shape = Shape::Bevel) {
        if (fade > 0.0f) {
            target.push_back(makeFadedInstance(basis * local, color, fade, shape));
        } else {
            target.push_back(makeInstance(basis * local, color, kind, shape));
        }
    };

    // 1. Open round center hole with polished silver inner ring + dark forged hub collar (8 segments)
    constexpr int RING_SEGS = 8;
    for (int k = 0; k < RING_SEGS; ++k) {
        const float w = static_cast<float>(k) * (2.0f * PI / static_cast<float>(RING_SEGS));
        const Mat4 segRot = rotationY(w);
        part(segRot * translation({0.0f, 0.0f, r * 0.165f}) * scaling({r * 0.145f, h * 1.18f, r * 0.055f}),
             0xDCE4EE, InstanceKind::WeaponBare, Shape::Bevel);
        part(segRot * translation({0.0f, 0.0f, r * 0.235f}) * scaling({r * 0.21f, h * 1.02f, r * 0.095f}),
             0x232831, InstanceKind::WeaponSteel, Shape::Bevel);
    }

    // 2. 4 symmetrical clockwise-curved sickle blades
    for (int b = 0; b < 4; ++b) {
        const Mat4 arm = rotationY(static_cast<float>(b) * (0.5f * PI));

        // --- Dark forged steel core (thickness 0.94*h) ---
        part(arm * translation({r * 0.06f, 0.0f, r * 0.34f}) * rotationY(-0.18f) *
                 scaling({r * 0.22f, h * 0.94f, r * 0.22f}),
             0x262C36, InstanceKind::WeaponSteel, Shape::Bevel);
        part(arm * translation({-r * 0.02f, 0.0f, r * 0.56f}) * rotationY(-0.46f) *
                 scaling({r * 0.20f, h * 0.90f, r * 0.26f}),
             0x2B323D, InstanceKind::WeaponSteel, Shape::Bevel);
        part(arm * translation({-r * 0.17f, 0.0f, r * 0.77f}) * rotationY(-0.78f + PI) * rotationZ(-0.5f * PI) *
                 scaling({h * 0.84f, r * 0.15f, r * 0.26f}),
             0x2F3743, InstanceKind::WeaponSteel, Shape::Wedge);

        // --- Polished silver outer edge (thickness 0.64*h -> 0 z-fighting) ---
        part(arm * translation({r * 0.145f, 0.0f, r * 0.39f}) * rotationY(-0.24f) *
                 scaling({r * 0.11f, h * 0.64f, r * 0.26f}),
             0xDCE4EE, InstanceKind::WeaponBare, Shape::Bevel);
        part(arm * translation({r * 0.045f, 0.0f, r * 0.62f}) * rotationY(-0.54f) *
                 scaling({r * 0.105f, h * 0.60f, r * 0.28f}),
             0xE6EEF7, InstanceKind::WeaponBare, Shape::Bevel);
        part(arm * translation({-r * 0.21f, 0.0f, r * 0.85f}) * rotationY(-0.88f + PI) * rotationZ(-0.5f * PI) *
                 scaling({h * 0.52f, r * 0.145f, r * 0.30f}),
             0xF0F6FC, InstanceKind::WeaponBare, Shape::Wedge);

        // --- Concave inner bevel ---
        part(arm * translation({-r * 0.12f, 0.0f, r * 0.49f}) * rotationY(-0.34f + PI) * rotationZ(-0.5f * PI) *
                 scaling({h * 0.56f, r * 0.11f, r * 0.20f}),
             0xB8C5D4, InstanceKind::WeaponBare, Shape::Wedge);

        // --- Subtle flight glint on the tips while thrown ---
        if (inFlight && fade <= 0.0f) {
            std::vector<Instance>& glowTarget = shadowless ? *shadowless : target;
            glowTarget.push_back(makeInstance(
                basis * arm * translation({-r * 0.27f, 0.0f, r * 0.90f}) * rotationY(-0.92f) *
                    scaling({r * 0.045f, h * 0.42f, r * 0.18f}),
                0x8CF4FF, InstanceKind::Emissive, Shape::Bevel));
        }
    }
}

void drawKatana(std::vector<Instance>& target, std::vector<Instance>* shadowless, const Mat4& gripBasis,
                bool activeGlow, float fade) {
    auto part = [&](const Mat4& local, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel,
                    Shape shape = Shape::Bevel) {
        if (fade > 0.0f) {
            target.push_back(makeFadedInstance(gripBasis * local, color, fade, shape));
        } else {
            target.push_back(makeInstance(gripBasis * local, color, kind, shape));
        }
    };

    // Local space: grip at (0,0,0), blade extends along +Z (~0.95 m total length), edge -Y, spine +Y
    // 1. Wrapped tsuka grip (dark black with diamond accents) + kashira pommel
    part(translation({0.0f, 0.0f, -0.11f}) * scaling({0.026f, 0.036f, 0.24f}), 0x16181D, InstanceKind::WeaponPolymer);
    for (int i = 0; i < 5; ++i) {
        const float z = -0.20f + 0.042f * static_cast<float>(i);
        part(translation({0.0f, 0.0f, z}) * scaling({0.030f, 0.040f, 0.016f}), 0x24343D, InstanceKind::WeaponPolymer);
    }
    part(translation({0.0f, 0.0f, -0.235f}) * scaling({0.030f, 0.040f, 0.022f}), 0x3A404A, InstanceKind::WeaponSteel);

    // 2. Tsuba (handguard disc) + habaki (blade collar)
    part(translation({0.0f, 0.0f, 0.018f}) * rotationX(0.5f * PI) * scaling({0.068f, 0.012f, 0.078f}), 0x2B303A,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(translation({0.0f, 0.0f, 0.042f}) * scaling({0.018f, 0.034f, 0.034f}), 0xB89844, InstanceKind::Gold);

    // 3. Curved two-stage katana blade (crisp steel silhouette)
    part(translation({0.0f, 0.002f, 0.27f}) * scaling({0.008f, 0.030f, 0.44f}), 0xCDD6E0, InstanceKind::WeaponBare);
    part(translation({0.0f, 0.012f, 0.65f}) * rotationX(-0.045f) * scaling({0.007f, 0.026f, 0.34f}), 0xDAE2EC,
         InstanceKind::WeaponBare);
    part(translation({0.0f, 0.022f, 0.85f}) * rotationX(-0.07f) * scaling({0.006f, 0.020f, 0.09f}), 0xE6EEF6,
         InstanceKind::WeaponBare, Shape::Wedge);

    // 4. Glowing edge during drawn katana ambush
    if (activeGlow && fade <= 0.0f) {
        std::vector<Instance>& glowTarget = shadowless ? *shadowless : target;
        glowTarget.push_back(makeInstance(
            gripBasis * translation({0.0f, -0.012f, 0.44f}) * rotationX(-0.02f) * scaling({0.005f, 0.010f, 0.78f}),
            0x5CFFF0, InstanceKind::Emissive, Shape::Box));
    }
}

void addPhantomExtras(std::vector<Instance>& world, std::vector<Instance>& shadowless,
                      std::vector<SoftParticle>& soft, const SoldierState& soldier, const FigurePose& pose,
                      double gameTime, bool thermal) {
    const float t = static_cast<float>(gameTime);
    const Mat4& chest = pose[static_cast<std::size_t>(BodyPartKind::Chest)].world;
    const Vec3 bx = normalized({chest.m[0], chest.m[1], chest.m[2]});
    const Vec3 by = normalized({chest.m[4], chest.m[5], chest.m[6]});
    const Vec3 bz = normalized({chest.m[8], chest.m[9], chest.m[10]});
    const Vec3 chestCenter = positionOf(chest);
    Mat4 chestFrame;
    chestFrame.m[0] = bx.x, chestFrame.m[1] = bx.y, chestFrame.m[2] = bx.z;
    chestFrame.m[4] = by.x, chestFrame.m[5] = by.y, chestFrame.m[6] = by.z;
    chestFrame.m[8] = bz.x, chestFrame.m[9] = bz.y, chestFrame.m[10] = bz.z;
    chestFrame.m[12] = chestCenter.x, chestFrame.m[13] = chestCenter.y, chestFrame.m[14] = chestCenter.z;

    // 1. Katana scabbard (saya) diagonally across the back (always visible; grip protrudes over right shoulder when sheathed)
    const Mat4 scabbardBasis =
        chestFrame * translation({0.02f, 0.03f, -0.17f}) * rotationZ(-0.62f) * rotationX(0.5f * PI);
    world.push_back(makeInstance(scabbardBasis * translation({0.0f, 0.0f, 0.12f}) * scaling({0.026f, 0.044f, 0.78f}),
                                 0x13161C, InstanceKind::Warm, Shape::Bevel));
    world.push_back(makeInstance(scabbardBasis * translation({0.0f, 0.0f, -0.25f}) * scaling({0.032f, 0.048f, 0.045f}),
                                 0x2B3B46, InstanceKind::Warm, Shape::Bevel));

    const bool drawn = soldier.katanaFraction > 0.05f;
    if (!drawn) {
        // Sheathed: grip & tsuba protrude clearly above the shoulder
        const Mat4 backGrip = scabbardBasis * translation({0.0f, 0.0f, -0.28f}) * rotationY(PI);
        world.push_back(makeInstance(backGrip * translation({0.0f, 0.0f, -0.11f}) * scaling({0.028f, 0.038f, 0.25f}),
                                     0x171A20, InstanceKind::Warm, Shape::Bevel));
        world.push_back(makeInstance(backGrip * translation({0.0f, 0.0f, 0.016f}) * rotationX(0.5f * PI) *
                                         scaling({0.072f, 0.014f, 0.080f}),
                                     0x323A46, InstanceKind::Warm, Shape::Cylinder));
        shadowless.push_back(makeInstance(backGrip * translation({0.0f, 0.0f, -0.06f}) * scaling({0.032f, 0.042f, 0.018f}),
                                          0x2EFFC8, InstanceKind::Emissive, Shape::Box));

        // 3 fanned shurikens in the right throwing hand (disappear briefly during throw windup/release)
        if (soldier.throwRatio <= 0.50f) {
            const Mat4& weapon = pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world;
            const Vec3 sx{weapon.m[0], weapon.m[1], weapon.m[2]};
            const Vec3 sy{weapon.m[4], weapon.m[5], weapon.m[6]};
            const Vec3 sz{weapon.m[8], weapon.m[9], weapon.m[10]};
            const Mat4 handBasis = weapon * scaling({1.0f / std::max(length(sx), 1.0e-4f),
                                                     1.0f / std::max(length(sy), 1.0e-4f),
                                                     1.0f / std::max(length(sz), 1.0e-4f)});
            for (int k = -1; k <= 1; ++k) {
                const float fk = static_cast<float>(k);
                const Mat4 shHand = handBasis * translation({fk * 0.036f, fk * 0.012f, 0.065f - std::fabs(fk) * 0.015f}) *
                                    rotationY(fk * 0.38f + 0.25f) * rotationZ(0.22f);
                drawShuriken(world, &shadowless, shHand, 0.095f, false, 0.0f);
            }
        }
        // 2 spare shurikens on the left hip belt
        const Mat4& hip = pose[static_cast<std::size_t>(BodyPartKind::Hips)].world;
        const Vec3 hx{hip.m[0], hip.m[1], hip.m[2]};
        const Vec3 hy{hip.m[4], hip.m[5], hip.m[6]};
        const Vec3 hz{hip.m[8], hip.m[9], hip.m[10]};
        const Mat4 hipFrame = hip * scaling({1.0f / std::max(length(hx), 1.0e-4f),
                                             1.0f / std::max(length(hy), 1.0e-4f),
                                             1.0f / std::max(length(hz), 1.0e-4f)});
        for (int g = 0; g < 2; ++g) {
            const float fg = static_cast<float>(g);
            const Mat4 beltSh = hipFrame * translation({0.205f + fg * 0.012f, 0.03f, 0.05f - fg * 0.09f}) *
                                rotationZ(0.5f * PI) * rotationY(fg * 0.55f);
            drawShuriken(world, &shadowless, beltSh, 0.085f, false, 0.0f);
        }
    } else {
        // Drawn in the right hand (pose[BodyPartKind::Weapon] is set to the katana swing arc in refineEnemyPose)
        const Mat4& weapon = pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world;
        const Vec3 sx{weapon.m[0], weapon.m[1], weapon.m[2]};
        const Vec3 sy{weapon.m[4], weapon.m[5], weapon.m[6]};
        const Vec3 sz{weapon.m[8], weapon.m[9], weapon.m[10]};
        const Mat4 katanaBasis = weapon * scaling({1.0f / std::max(length(sx), 1.0e-4f),
                                                   1.0f / std::max(length(sy), 1.0e-4f),
                                                   1.0f / std::max(length(sz), 1.0e-4f)});
        drawKatana(world, &shadowless, katanaBasis, true, 0.0f);

        // Glowing katana slash arc during the strike window
        const float k = std::clamp(soldier.katanaFraction, 0.0f, 1.0f);
        if (k > 0.25f && k < 0.92f) {
            const float arcIntensity = std::sin(std::clamp((k - 0.25f) / 0.67f, 0.0f, 1.0f) * PI);
            const Vec3 forward = normalized(Vec3{std::sin(soldier.figure.yaw), 0.0f, std::cos(soldier.figure.yaw)});
            const Vec3 right{-forward.z, 0.0f, forward.x};
            const Vec3 arcCenter = chestCenter + forward * 0.24f;
            constexpr int SEGS = 8;
            for (int i = 0; i < SEGS; ++i) {
                const float u0 = static_cast<float>(i) / static_cast<float>(SEGS);
                const float u1 = static_cast<float>(i + 1) / static_cast<float>(SEGS);
                const float w0 = lerp(-1.35f, 1.35f, u0);
                const float w1 = lerp(-1.35f, 1.35f, u1);
                const Vec3 p0 = arcCenter + (forward * std::cos(w0) + right * std::sin(w0)) * 1.18f +
                                Vec3{0.0f, 0.24f * (1.0f - 2.0f * u0), 0.0f};
                const Vec3 p1 = arcCenter + (forward * std::cos(w1) + right * std::sin(w1)) * 1.18f +
                                Vec3{0.0f, 0.24f * (1.0f - 2.0f * u1), 0.0f};
                const float thickness = (0.042f + 0.025f * std::sin(u0 * PI)) * arcIntensity;
                addBeam(shadowless, p0, p1, thickness, scaleRgb(0x46FFE8, arcIntensity));
                addBeam(shadowless, p0, p1, thickness * 0.42f, scaleRgb(0xE8FFFF, arcIntensity));
            }
        }
    }

    // 2. Teleport animation & VFX: shadow afterimage at departure + electric shadow trail to landing point
    if (soldier.teleportEffect > 0.02f) {
        const float ef = std::clamp(soldier.teleportEffect, 0.0f, 1.0f);
        const Vec3 from = soldier.teleportFrom;
        const Vec3 to = soldier.figure.pos;
        const float dist = length(to - from);

        // Shadow afterimage at departure point (slender dark silhouette with fading cyan NVG eyes)
        if (dist > 0.4f) {
            const float fadeOut = 1.0f - ef * 0.82f;
            const Mat4 shadowBasis = translation(from) * rotationY(soldier.figure.yaw);
            world.push_back(makeFadedInstance(
                shadowBasis * translation({0.0f, 1.18f, 0.0f}) * scaling({0.38f, 0.56f, 0.22f}), 0x102830, fadeOut,
                Shape::Bevel));
            world.push_back(makeFadedInstance(
                shadowBasis * translation({0.0f, 1.62f, 0.0f}) * scaling({0.20f, 0.22f, 0.21f}), 0x102830, fadeOut,
                Shape::Bevel));
            world.push_back(makeFadedInstance(
                shadowBasis * translation({-0.11f, 0.45f, 0.0f}) * scaling({0.14f, 0.86f, 0.14f}), 0x10222A, fadeOut,
                Shape::Bevel));
            world.push_back(makeFadedInstance(
                shadowBasis * translation({0.11f, 0.45f, 0.0f}) * scaling({0.14f, 0.86f, 0.14f}), 0x10222A, fadeOut,
                Shape::Bevel));
            shadowless.push_back(makeInstance(
                shadowBasis * translation({0.0f, 1.65f, 0.12f}) * scaling({0.16f * ef, 0.045f * ef, 0.04f}),
                scaleRgb(0x30FFD8, ef), InstanceKind::Emissive, Shape::Bevel));

            // Electric shadow lines & smoke wisps between departure and landing
            const Vec3 startM = from + Vec3{0.0f, 1.15f, 0.0f};
            const Vec3 endM = to + Vec3{0.0f, 1.15f, 0.0f};
            for (int k = 0; k < 3; ++k) {
                const float offY = (static_cast<float>(k) - 1.0f) * 0.34f;
                const float bend = 0.28f * std::sin(t * 22.0f + static_cast<float>(k) * 2.1f);
                const Vec3 mid = (startM + endM) * 0.5f + Vec3{bend, offY, -bend};
                addBeam(shadowless, startM + Vec3{0.0f, offY * 0.6f, 0.0f}, mid, 0.022f * ef,
                        scaleRgb(k == 1 ? 0x52FFE8 : 0x6A38FF, ef));
                addBeam(shadowless, mid, endM + Vec3{0.0f, offY * 0.6f, 0.0f}, 0.022f * ef,
                        scaleRgb(k == 1 ? 0x52FFE8 : 0x6A38FF, ef));
            }
            if (!thermal) {
                float shadowColor[3];
                linearFrom(0x162630, shadowColor);
                for (int s = 0; s < 4; ++s) {
                    const float u = static_cast<float>(s) / 3.0f;
                    const Vec3 p = lerp(startM, endM, u) + Vec3{0.0f, 0.18f * std::sin(u * PI), 0.0f};
                    const float rad = (0.35f + 0.30f * (1.0f - ef)) * ef;
                    soft.push_back(makeSoftParticle(translation(p) * scaling({rad * 2.0f, rad * 2.2f, rad * 2.0f}),
                                                    shadowColor, 0.85f * ef, 0.25f * ef, 0.0f, 0.85f,
                                                    t * 3.0f + u * 5.0f));
                }
            }
        }

        // Glowing teleport arrival ring around Phantom's feet
        addEmissiveRing(shadowless, to + Vec3{0.0f, 0.08f, 0.0f}, 0.45f + 0.65f * (1.0f - ef), 0.045f * ef, 12,
                        scaleRgb(0x36FFE4, ef), t * 5.0f, 0.7f, 0.84f);
    }
}

// -----------------------------------------------------------------------------
// 3. Technician: Hovering shield drone (exact hitbox match) & energy field
// -----------------------------------------------------------------------------
void addTechnicianDrone(std::vector<Instance>& world, std::vector<Instance>& shadowless, const SoldierState& soldier,
                        double gameTime) {
    if (!soldier.droneActive) return;
    const DroneGeometry dg = computeTechnicianDrone(soldier.figure);
    const Vec3 dim = obbSizeOf(dg.box); // exact (0.42, 0.28, 0.42) from core/figures.cpp
    const float t = static_cast<float>(gameTime);
    const float hp = std::clamp(soldier.droneHpFraction, 0.0f, 1.0f);
    const float flash = soldier.hitFlash;

    // Gentle hover tilt within the OBB (position stays exact on dg.center)
    const Mat4 r = dg.frame * rotationZ(0.06f * std::sin(t * 3.2f)) * rotationX(0.05f * std::cos(t * 2.7f));
    const float pulse = 0.78f + 0.22f * std::sin(t * 7.5f + dg.center.x);
    const unsigned int energyHex = hp > 0.45f ? 0x30E8FF : blendColor(0xFF7C1C, 0x30E8FF, hp / 0.45f);
    const unsigned int energyGlow = scaleRgb(energyHex, pulse);

    auto hull = [&](const Mat4& local, unsigned int color, InstanceKind kind = InstanceKind::Warm,
                    Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(r * local, brighten(color, 0.45f * flash), kind, shape));
    };

    // Central armored drone housing (fits cleanly in 0.42 x 0.28 x 0.42)
    hull(scaling({0.46f * dim.x, 0.42f * dim.y, 0.48f * dim.z}), 0x26313B, InstanceKind::Warm, Shape::Bevel);
    hull(translation({0.0f, 0.24f * dim.y, 0.0f}) * scaling({0.34f * dim.x, 0.16f * dim.y, 0.34f * dim.z}), 0x354350,
         InstanceKind::Warm, Shape::Frustum);
    // Glowing front sensor & shield projector ring below
    shadowless.push_back(makeInstance(
        r * translation({0.0f, 0.0f, 0.26f * dim.z}) * rotationX(0.5f * PI) * scaling({0.075f, 0.025f, 0.075f}),
        energyGlow, InstanceKind::Emissive, Shape::Cylinder));
    shadowless.push_back(makeInstance(
        r * translation({0.0f, -0.24f * dim.y, 0.0f}) * scaling({0.14f, 0.045f, 0.14f}), energyGlow,
        InstanceKind::Emissive, Shape::Cylinder));

    // 4 diagonal rotor arms with shrouds & fast-spinning rotors
    for (int k = 0; k < 4; ++k) {
        const float w = 0.7854f + static_cast<float>(k) * (0.5f * PI);
        const float cx = std::cos(w);
        const float cz = std::sin(w);
        const float armR = 0.36f * dim.x;
        hull(translation({cx * armR * 0.55f, 0.06f * dim.y, cz * armR * 0.55f}) * rotationY(-w) *
                 scaling({armR * 1.05f, 0.026f, 0.032f}),
             0x1B2229, InstanceKind::WeaponSteel, Shape::Bevel);
        const Vec3 hub{cx * armR, 0.10f * dim.y, cz * armR};
        hull(translation(hub) * scaling({0.115f, 0.036f, 0.115f}), 0x202830, InstanceKind::WeaponSteel, Shape::Cylinder);
        const float rotorSpin = t * 28.0f * (k % 2 == 0 ? 1.0f : -1.0f) + static_cast<float>(k);
        shadowless.push_back(makeInstance(
            r * translation(hub + Vec3{0.0f, 0.022f, 0.0f}) * rotationY(rotorSpin) * scaling({0.135f, 0.008f, 0.024f}),
            scaleRgb(0x98ECFF, 0.75f), InstanceKind::Emissive, Shape::Box));
    }

    // Active shield/regen field: energy beam from drone to Technician + 2 rotating energy rings
    if (soldier.shieldFieldActive) {
        const Vec3 emitter = dg.center + Vec3{0.0f, -0.09f, 0.0f};
        const Vec3 receiver = soldier.figure.pos + Vec3{0.0f, 1.38f, 0.0f};
        addBeam(shadowless, emitter, receiver, 0.024f * (0.85f + 0.15f * pulse), energyGlow);
        addBeam(shadowless, emitter, receiver, 0.010f, 0xC8FAFF);

        const Vec3 ringBase = soldier.figure.pos + Vec3{0.0f, 1.18f + 0.06f * std::sin(t * 3.0f), 0.0f};
        addEmissiveRing(shadowless, ringBase, 0.56f, 0.022f, 12, scaleRgb(energyHex, 0.78f * pulse), t * 1.4f, 0.7f, 0.84f);
        addEmissiveRing(shadowless, soldier.figure.pos + Vec3{0.0f, 0.72f - 0.05f * std::sin(t * 2.6f), 0.0f}, 0.50f,
                        0.018f, 10, scaleRgb(energyHex, 0.60f * pulse), -t * 1.9f, 0.7f, 0.84f);
    }
}

// -----------------------------------------------------------------------------
// 4. World elements for Phase-1 bosses: flamethrower jet, sentry guns, EMP grenades
// -----------------------------------------------------------------------------
void appendSceneBosses(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                        SceneFrame& frame, std::vector<Instance>& shadowless) {
    const float t = static_cast<float>(gameTime);

    // A) Active Pyro flamethrower jet (volumetric flame cone, clipped cleanly against walls)
    for (std::size_t idx = 0; idx < s.soldiers.size(); ++idx) {
        const SoldierState& sol = s.soldiers[idx];
        if (!sol.alive || sol.type != EnemyType::Pyro || !sol.tankIntact || !sol.flameActive) continue;

        const Vec3 forward{std::sin(sol.figure.yaw), 0.0f, std::cos(sol.figure.yaw)};
        const Vec3 right{-forward.z, 0.0f, forward.x};
        const Vec3 start = sol.figure.pos + Vec3{0.0f, 1.24f, 0.0f} + forward * 0.88f + right * 0.07f;
        const float maxRange = 11.5f;
        const float range = clipRayToWorld(world, start, forward, maxRange);

        // Inner glowing flame core right at the nozzle (shadowless)
        const float coreLen = std::min(range, 2.2f);
        if (coreLen > 0.25f) {
            const float flicker = 0.85f + 0.22f * std::sin(t * 36.0f + static_cast<float>(idx));
            const Mat4 coneM = translation(start + forward * (0.5f * coreLen)) * rotationY(sol.figure.yaw) *
                               rotationX(-0.5f * PI) * scaling({0.26f * flicker, coreLen, 0.26f * flicker});
            shadowless.push_back(makeInstance(coneM, 0xFFB838, InstanceKind::Emissive, Shape::Cone));
        }

        // 10 soft, forward-streaming fire clouds along the flame jet (also visible in thermal)
        float brightYellow[3], deepOrange[3], emberRed[3];
        linearFrom(0xFFE066, brightYellow);
        linearFrom(0xFF6A14, deepOrange);
        linearFrom(0xC8240A, emberRed);
        constexpr int STEPS = 10;
        for (int k = 0; k < STEPS; ++k) {
            const float phase = std::fmod(t * 4.4f + static_cast<float>(k) / static_cast<float>(STEPS) +
                                              static_cast<float>(idx) * 0.31f,
                                          1.0f);
            const float dist = 0.20f + phase * std::max(range - 0.25f, 0.3f);
            const float driftX = 0.26f * phase * std::sin(t * 14.0f + static_cast<float>(k) * 2.3f);
            const float driftY = 0.34f * phase * phase + 0.12f * std::cos(t * 12.0f + static_cast<float>(k) * 1.9f);
            const Vec3 pos = start + forward * dist + right * driftX + Vec3{0.0f, driftY, 0.0f};
            const float rad = 0.18f + 0.58f * phase;
            const float* color = phase < 0.28f ? brightYellow : (phase < 0.72f ? deepOrange : emberRed);
            const float density = 2.4f * (1.0f - 0.65f * phase);
            frame.soft.push_back(makeSoftParticle(translation(pos) * rotationY(t * 2.5f + static_cast<float>(k)) *
                                                      scaling({rad * 2.0f, rad * 1.85f, rad * 2.0f}),
                                                  color, density, 1.0f, 0.62f, 0.80f,
                                                  t * 4.0f + static_cast<float>(k) * 1.7f));
        }
    }

    // B) Technician Sentry Guns (tripod, rotating turret head, muzzle flash & red target laser / aggro pulse)
    for (std::size_t idx = 0; idx < s.sentries.size(); ++idx) {
        const SentryState& sg = s.sentries[idx];
        const float deploy = smoothstep(std::clamp(sg.deployFraction, 0.0f, 1.0f));
        if (deploy <= 0.01f) continue;

        const float flash = sg.hitFlash;
        const float hpRatio = sg.healthMax > 0.0f ? std::clamp(sg.health / sg.healthMax, 0.0f, 1.0f) : 1.0f;
        const Mat4 footBasis = translation(sg.pos);

        auto steel = [&](const Mat4& m, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel,
                         Shape shape = Shape::Bevel) {
            frame.world.push_back(makeInstance(m, brighten(color, 0.50f * flash), kind, shape));
        };

        // 1. Compact tripod stand (3 splayed steel legs, central pivot & elevation mast)
        const float mastHeight = SENTRY_MUZZLE_HEIGHT * (0.45f + 0.55f * deploy);
        const Vec3 kneeCenter = sg.pos + Vec3{0.0f, mastHeight * 0.54f, 0.0f};
        const float legSpread = SENTRY_RADIUS * 0.92f * (0.40f + 0.60f * deploy);
        for (int b = 0; b < 3; ++b) {
            const float w = sg.yaw * 0.15f + static_cast<float>(b) * (2.0f * PI / 3.0f);
            const Vec3 footPoint = sg.pos + Vec3{std::sin(w) * legSpread, 0.02f, std::cos(w) * legSpread};
            addPipeBetween(frame.world, footPoint, kneeCenter, 0.044f, brighten(0x282E35, 0.45f * flash),
                           InstanceKind::WeaponSteel);
            steel(translation(footPoint + Vec3{0.0f, 0.015f, 0.0f}) * scaling({0.09f, 0.036f, 0.09f}), 0x16191D,
                  InstanceKind::WeaponPolymer, Shape::Cylinder);
        }
        // Central hub & rotating column
        steel(footBasis * translation({0.0f, mastHeight * 0.54f, 0.0f}) * scaling({0.17f, 0.11f, 0.17f}), 0x20252B,
              InstanceKind::WeaponSteel, Shape::Cylinder);
        steel(footBasis * translation({0.0f, mastHeight * 0.77f, 0.0f}) *
                  scaling({0.095f, mastHeight * 0.46f, 0.095f}),
              0x303740, InstanceKind::WeaponSteel, Shape::Cylinder);

        // 2. Rotating turret head (aimed by sg.yaw & sg.pitch at SENTRY_MUZZLE_HEIGHT)
        const Vec3 headPos = sg.pos + Vec3{0.0f, mastHeight, 0.0f};
        const Mat4 headBasis = translation(headPos) * rotationY(sg.yaw) * rotationX(-sg.pitch) *
                               scaling({deploy, deploy, deploy});

        // Main receiver + tactical side plates + left ammo box
        steel(headBasis * scaling({0.24f, 0.20f, 0.42f}), 0x242A32);
        steel(headBasis * translation({0.0f, 0.02f, -0.04f}) * scaling({0.26f, 0.11f, 0.28f}), 0x3A453B);
        steel(headBasis * translation({0.17f, -0.02f, -0.02f}) * scaling({0.11f, 0.14f, 0.18f}), 0x2F3829,
              InstanceKind::Normal);
        steel(headBasis * translation({0.12f, 0.02f, -0.02f}) * scaling({0.05f, 0.055f, 0.11f}), 0xC89F38,
              InstanceKind::Gold);

        // Heavy barrel + perforated cooling shroud + muzzle brake
        steel(headBasis * translation({0.0f, 0.00f, 0.34f}) * rotationX(0.5f * PI) * scaling({0.072f, 0.28f, 0.072f}),
              0x1B1E23, InstanceKind::WeaponSteel, Shape::Cylinder);
        steel(headBasis * translation({0.0f, 0.00f, 0.47f}) * rotationX(0.5f * PI) * scaling({0.046f, 0.20f, 0.046f}),
              0x2C3138, InstanceKind::WeaponSteel, Shape::Cylinder);
        steel(headBasis * translation({0.0f, 0.00f, 0.56f}) * rotationX(0.5f * PI) * scaling({0.064f, 0.055f, 0.064f}),
              0x171A1E, InstanceKind::WeaponSteel, Shape::Cylinder);

        // Sensor optics head on top + laser emitter on right + status beacon (red / intense aggro pulse)
        steel(headBasis * translation({0.0f, 0.14f, 0.06f}) * scaling({0.14f, 0.09f, 0.18f}), 0x1A1F25);
        steel(headBasis * translation({-0.135f, 0.01f, 0.14f}) * scaling({0.055f, 0.055f, 0.14f}), 0x16191D);

        const float aggroPulse = sg.prioActive ? (0.45f + 0.55f * std::sin(t * 22.0f + static_cast<float>(idx)))
                                               : (0.75f + 0.25f * std::sin(t * 5.0f + static_cast<float>(idx)));
        const unsigned int sensorColor =
            sg.prioActive ? scaleRgb(0xFF1A08, 0.70f + 0.30f * aggroPulse)
                          : (sg.laserOn ? 0xFF2818 : (hpRatio < 0.40f ? 0xFF8C1A : 0xFF5C24));
        shadowless.push_back(makeInstance(headBasis * translation({0.0f, 0.14f, 0.155f}) * rotationX(0.5f * PI) *
                                              scaling({0.062f, 0.022f, 0.062f}),
                                          sensorColor, InstanceKind::Emissive, Shape::Cylinder));
        shadowless.push_back(makeInstance(headBasis * translation({0.0f, 0.215f, -0.02f}) *
                                              scaling({0.065f, 0.055f, 0.065f}),
                                          sg.prioActive ? scaleRgb(0xFF3810, aggroPulse) : sensorColor,
                                          InstanceKind::Emissive, Shape::Cylinder));
        if (sg.prioActive) {
            addEmissiveRing(shadowless, headPos + Vec3{0.0f, 0.22f, 0.0f}, 0.26f + 0.06f * aggroPulse, 0.024f, 8,
                            scaleRgb(0xFF2410, 0.65f + 0.35f * aggroPulse), t * 6.0f, 0.7f, 0.84f);
        }

        // 3. Muzzle flash star when firing
        if (sg.muzzleFlash > 0.05f) {
            const float f = std::clamp(sg.muzzleFlash, 0.0f, 1.0f);
            const Vec3 muzzleLocal{0.0f, 0.0f, 0.63f};
            for (int k = 0; k < 4; ++k) {
                const float w = t * 18.0f + static_cast<float>(k) * (0.25f * PI);
                shadowless.push_back(makeInstance(headBasis * translation(muzzleLocal) * rotationZ(w) *
                                                      scaling({0.22f * f, 0.032f * f, 0.16f * f}),
                                                  k % 2 == 0 ? 0xFFD470 : 0xFF7A24, InstanceKind::Emissive));
            }
            shadowless.push_back(makeInstance(headBasis * translation({0.0f, 0.0f, 0.60f}) *
                                                  scaling({0.08f * f, 0.08f * f, 0.10f * f}),
                                              0xFFF4CC, InstanceKind::Emissive, Shape::Bevel));
        }

        // 4. Clearly visible red target laser (thicker & intensely pulsing on aggro priority after drone kill)
        if (sg.laserOn && deploy > 0.85f) {
            const Vec3 laserStart = transformPoint(headBasis, {-0.135f, 0.01f, 0.21f});
            const Vec3 delta = sg.laserEnd - laserStart;
            const float len = length(delta);
            if (len > 0.15f) {
                const Vec3 laserDir = delta * (1.0f / len);
                const float thickness = sg.prioActive ? (0.0115f + 0.0055f * aggroPulse) : 0.0068f;
                const unsigned int beamColor =
                    sg.prioActive ? blendColor(0xFF1808, 0xFF6A20, aggroPulse) : 0xFF1E14;
                addBeam(shadowless, laserStart, sg.laserEnd, thickness, beamColor);
                if (sg.prioActive) {
                    addBeam(shadowless, laserStart, sg.laserEnd, thickness * 0.42f, 0xFFD2A0);
                }
                const float camDist = length(sg.laserEnd - camera.eye);
                addLaserDot(shadowless, sg.laserEnd, laserDir, camDist, beamColor,
                            sg.prioActive ? 0xFFF0C8 : 0xFFA890, sg.prioActive ? 1.45f : 1.0f);
            }
        }
    }

    // C) Flying EMP grenades (GRENADE_EMP): bluish-electric blinking high-tech canister
    for (std::size_t idx = 0; idx < s.grenades.size(); ++idx) {
        const Grenade& g = s.grenades[idx];
        if (g.kind != GRENADE_EMP) continue;
        const Mat4 em = translation(g.pos) * rotationY(g.spin) * rotationX(g.resting ? 1.5708f : g.spin * 1.5f);
        frame.world.push_back(makeInstance(em * scaling({0.072f, 0.125f, 0.072f}), 0x1E2530, InstanceKind::WeaponSteel,
                                           Shape::Cylinder));
        frame.world.push_back(makeInstance(em * translation({0.0f, 0.068f, 0.0f}) * scaling({0.056f, 0.022f, 0.056f}),
                                           0x364252, InstanceKind::WeaponSteel, Shape::Cylinder));
        frame.world.push_back(makeInstance(em * translation({0.0f, -0.068f, 0.0f}) * scaling({0.056f, 0.022f, 0.056f}),
                                           0x364252, InstanceKind::WeaponSteel, Shape::Cylinder));
        const float freq = g.fuse > 0.0f && g.fuse < 0.7f ? 28.0f : 14.0f;
        const float blink = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(t * freq + static_cast<float>(idx) * 1.9f));
        const unsigned int empBlue = scaleRgb(0x38D8FF, blink);
        shadowless.push_back(makeInstance(em * scaling({0.082f, 0.042f, 0.082f}), empBlue, InstanceKind::Emissive,
                                          Shape::Cylinder));
        shadowless.push_back(makeInstance(em * translation({0.0f, 0.084f, 0.0f}) * scaling({0.032f, 0.018f, 0.032f}),
                                          scaleRgb(0x88F0FF, blink), InstanceKind::Emissive, Shape::Cylinder));
        if (!g.resting && length(g.vel) > 0.5f) {
            const Vec3 back = normalized(g.vel) * -1.0f;
            addBeam(shadowless, g.pos + back * 0.08f, g.pos + back * 1.25f, 0.024f,
                    scaleRgb(0x38C8FF, 0.75f * blink));
        }
    }

    // D) Flying Phantom shurikens (GRENADE_SHURIKEN): 4 curved sickle blades, fast spin & silver-cyan trail
    for (std::size_t idx = 0; idx < s.grenades.size(); ++idx) {
        const Grenade& g = s.grenades[idx];
        if (g.kind != GRENADE_SHURIKEN) continue;
        const Vec3 dir = length(g.vel) > 0.1f ? normalized(g.vel) : Vec3{0.0f, 0.0f, 1.0f};
        const float yawS = std::atan2(dir.x, dir.z);
        const float pitchS = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
        const Mat4 shBasis =
            translation(g.pos) * rotationY(yawS) * rotationX(pitchS + 0.18f) * rotationZ(0.28f) * rotationY(g.spin);
        drawShuriken(frame.world, &shadowless, shBasis, 0.135f, true, 0.0f);
        if (length(g.vel) > 0.5f) {
            const Vec3 back = dir * -1.0f;
            addBeam(shadowless, g.pos + back * 0.10f, g.pos + back * 1.15f, 0.016f, 0x6CEEFF);
            addBeam(shadowless, g.pos + back * 0.08f, g.pos + back * 0.70f, 0.007f, 0xEEFFFF);
        }
    }
}

void appendBossLights(const GameState& s, SceneFrame& frame, double frameTime) {
    const float t = static_cast<float>(frameTime);

    // 1. Active Pyro flamethrower: strong flickering fire light
    for (std::size_t idx = 0; idx < s.soldiers.size(); ++idx) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        const SoldierState& sol = s.soldiers[idx];
        if (!sol.alive || sol.type != EnemyType::Pyro || !sol.tankIntact) continue;
        if (sol.flameActive) {
            const Vec3 forward{std::sin(sol.figure.yaw), 0.0f, std::cos(sol.figure.yaw)};
            const float flicker = 0.84f + 0.16f * std::sin(t * 24.0f + static_cast<float>(idx));
            PointLight l;
            l.pos = sol.figure.pos + Vec3{0.0f, 1.35f, 0.0f} + forward * 2.4f;
            l.color[0] = 4.2f * flicker;
            l.color[1] = 1.65f * flicker;
            l.color[2] = 0.28f * flicker;
            l.radius = 11.5f;
            frame.effects.lights[frame.effects.lightCount++] = l;
        } else {
            // Subtle orange-red glow on intact back tank (makes weakpoint readable even in shadow)
            const PyroTankGeometry tg = computePyroTank(sol.figure);
            PointLight l;
            l.pos = tg.center;
            l.color[0] = 1.85f;
            l.color[1] = 0.48f;
            l.color[2] = 0.10f;
            l.radius = 4.2f;
            frame.effects.lights[frame.effects.lightCount++] = l;
        }
    }

    // 2. Technician shield drone: cool cyan-blue shield light
    for (std::size_t idx = 0; idx < s.soldiers.size(); ++idx) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        const SoldierState& sol = s.soldiers[idx];
        if (!sol.alive || sol.type != EnemyType::Technician || !sol.droneActive) continue;
        const DroneGeometry dg = computeTechnicianDrone(sol.figure);
        const float pulse = 0.80f + 0.20f * std::sin(t * 6.5f + static_cast<float>(idx));
        PointLight l;
        l.pos = dg.center;
        l.color[0] = 0.25f * pulse;
        l.color[1] = 1.95f * pulse;
        l.color[2] = 2.65f * pulse;
        l.radius = 5.5f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 3. Flying EMP grenades: electric blue blink
    for (std::size_t idx = 0; idx < s.grenades.size(); ++idx) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        const Grenade& g = s.grenades[idx];
        if (g.kind != GRENADE_EMP) continue;
        const float blink = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(t * 18.0f + static_cast<float>(idx)));
        PointLight l;
        l.pos = g.pos + Vec3{0.0f, 0.15f, 0.0f};
        l.color[0] = 0.35f * blink;
        l.color[1] = 2.0f * blink;
        l.color[2] = 3.4f * blink;
        l.radius = 6.5f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 4. Sentry guns with aggro priority or active muzzle flash
    for (std::size_t idx = 0; idx < s.sentries.size(); ++idx) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        const SentryState& sg = s.sentries[idx];
        if (sg.muzzleFlash > 0.08f) {
            PointLight l;
            l.pos = sg.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT + 0.05f, 0.0f};
            l.color[0] = 3.2f * sg.muzzleFlash;
            l.color[1] = 1.8f * sg.muzzleFlash;
            l.color[2] = 0.45f * sg.muzzleFlash;
            l.radius = 8.0f;
            frame.effects.lights[frame.effects.lightCount++] = l;
        } else if (sg.prioActive) {
            const float pulse = 0.55f + 0.45f * std::sin(t * 20.0f + static_cast<float>(idx));
            PointLight l;
            l.pos = sg.pos + Vec3{0.0f, SENTRY_HEIGHT + 0.05f, 0.0f};
            l.color[0] = 2.6f * pulse;
            l.color[1] = 0.28f * pulse;
            l.color[2] = 0.12f * pulse;
            l.radius = 5.5f;
            frame.effects.lights[frame.effects.lightCount++] = l;
        }
    }

    // 5. Flying Phantom shurikens: subtle cool silver-cyan light
    for (std::size_t idx = 0; idx < s.grenades.size(); ++idx) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        const Grenade& g = s.grenades[idx];
        if (g.kind != GRENADE_SHURIKEN) continue;
        PointLight l;
        l.pos = g.pos;
        l.color[0] = 0.25f;
        l.color[1] = 1.15f;
        l.color[2] = 1.40f;
        l.radius = 2.4f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }
}

} // namespace milly
