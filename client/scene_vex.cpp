// Phase 2 BIG BOSS: Commander VEX -- 3D exo-suit extras, 4 detachable modules (aligned to core OBBs),
// heavy combo rifle, rocket-thruster descent, Phase-3 overdrive, exo-jump, warning laser,
// triple rocket targeting laser, reinforcement flare, shield overload dome, napalm fire line & lights.
#include "client/color.h"
#include "client/scene_extras.h"

#include "core/figures.h"
#include "core/fortress.h"
#include "core/game.h"
#include "core/map.h"
#include "core/math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

constexpr LaserDotStyle VEX_LASER_STYLE{0.0034f, 0.024f, 0.24f, 0.005f, 0.30f, 0.010f, 0.52f};

struct EmpBeamVisualState {
    bool active = false;
    bool firing = false;
    float phaseRem = 0.0f;
};

// Per-frame cache populated by appendSceneVex() so appendVexLights() (which receives GameState
// without World) renders matching cyan-violet EMP lighting in both Solo and Co-op.
EmpBeamVisualState gLastEmpBeamVisual{};

EmpBeamVisualState resolveVexEmpBeamVisual(const World& world, const GameState& s) {
    EmpBeamVisualState out{};
    if (!s.vex.active || !s.vex.warnLaserActive) return out;
    if (s.vex.attack == VexAttack::EmpBeam) {
        out.active = true;
        out.firing = s.vex.empBeamFiring;
        out.phaseRem = s.vex.empBeamPhaseRem;
        return out;
    }
    // Co-op snapshot fallback (0 extra wire bytes): recognize when warnLaserTo locks onto an active turret pad.
    if (s.vex.attack == VexAttack::None) {
        if (const Game* g = world.game()) {
            for (const PadDef& pd : g->map().pads) {
                const int pid = static_cast<int>(pd.padId);
                if (pid < 0 || pid >= FORTRESS_PAD_COUNT) continue;
                const FortressPadState& pad = s.fortress.pads[static_cast<std::size_t>(pid)];
                if (!pad.active() || structurePadType(pad.kind) == PadType::Choke) continue;
                const Vec3 aim = pd.pos + Vec3{0.0f, 1.4f, 0.0f};
                if (length(s.vex.warnLaserTo - aim) <= 0.45f) {
                    out.active = true;
                    out.firing = (pad.fxBits & PAD_FX_EMP) != 0u;
                    out.phaseRem = out.firing ? 0.7f : 0.55f;
                    return out;
                }
            }
        }
    }
    return out;
}

void addJaggedArc(std::vector<Instance>& noShadow, Vec3 a, Vec3 b, int segments, float jitter, float thickness,
                  unsigned int color, float seed) {
    const Vec3 delta = b - a;
    const float len = length(delta);
    if (len < 0.05f || segments < 1) return;
    const Vec3 dir = delta * (1.0f / len);
    Vec3 right = cross(std::fabs(dir.y) > 0.90f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, dir);
    right = length(right) > 1.0e-4f ? normalized(right) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 up = cross(dir, right);
    Vec3 prev = a;
    for (int i = 1; i <= segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        Vec3 next = lerp(a, b, u);
        if (i < segments) {
            const float env = std::sin(u * PI);
            const float jx = (hash01(seed + static_cast<float>(i) * 3.17f, 11.3f) - 0.5f) * 2.0f * jitter * env;
            const float jy = (hash01(seed + static_cast<float>(i) * 5.41f, 29.7f) - 0.5f) * 2.0f * jitter * env;
            next = next + right * jx + up * jy;
        }
        addBeam(noShadow, prev, next, thickness, color);
        prev = next;
    }
}

float groundHeightBelow(const World& world, Vec3 pos, float maxDepth = 32.0f) {
    const Vec3 start = pos + Vec3{0.0f, 0.45f, 0.0f};
    float best = maxDepth;
    bool found = false;
    for (const Block& b : world.blocks()) {
        if (b.kind == BlockKind::Railing || b.kind == BlockKind::Marker) continue;
        const Vec3 diff = start - b.center;
        const float half = 0.5f * std::max(b.size.x, b.size.z) + 0.5f * b.size.y;
        if (std::fabs(diff.x) > half + 0.2f || std::fabs(diff.z) > half + 0.2f) continue;
        const float d = rayHitsBox(start, {0.0f, -1.0f, 0.0f}, b.modelMatrix());
        if (d >= 0.0f && d < best) {
            best = d;
            found = true;
        }
    }
    return found ? (start.y - best) : 0.0f;
}

const SoldierState* findVexSoldier(const GameState& s) {
    if (s.vex.soldierIndex >= 0 && static_cast<std::size_t>(s.vex.soldierIndex) < s.soldiers.size()) {
        const SoldierState& sol = s.soldiers[static_cast<std::size_t>(s.vex.soldierIndex)];
        if (sol.alive && sol.type == EnemyType::CommanderVex) return &sol;
    }
    for (const SoldierState& sol : s.soldiers) {
        if (sol.alive && sol.type == EnemyType::CommanderVex) return &sol;
    }
    return nullptr;
}

} // namespace

// -----------------------------------------------------------------------------
// 1. Heavy Commander VEX Combo Rifle (assault / piercing-rail combo)
// -----------------------------------------------------------------------------
void drawVexComboRifle(std::vector<Instance>& instances, std::vector<Instance>* noShadow, const Mat4& frame,
                       bool overheated, bool warnLaserActive, float fade, double gameTime) {
    auto part = [&](const Mat4& local, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel,
                    Shape shape = Shape::Bevel) {
        if (fade > 0.0f) {
            instances.push_back(makeFadedInstance(frame * local, color, fade, shape));
        } else {
            instances.push_back(makeInstance(frame * local, color, kind, shape));
        }
    };

    const unsigned int steelDark = 0x1B2028;
    const unsigned int steelMid = 0x2B333E;
    const unsigned int accentGold = overheated ? 0x9E2014 : 0xC8962A;

    // 1. Heavy commander stock, main receiver & tactical handguard
    part(translation({0.0f, -0.01f, -0.37f}) * scaling({0.070f, 0.115f, 0.24f}), 0x161A20, InstanceKind::WeaponPolymer);
    part(translation({0.0f, 0.015f, -0.05f}) * scaling({0.095f, 0.125f, 0.44f}), steelDark);
    part(translation({0.0f, 0.030f, 0.19f}) * scaling({0.088f, 0.105f, 0.30f}), steelMid);
    // Side commander stripe on receiver
    part(translation({0.0f, 0.032f, -0.04f}) * scaling({0.102f, 0.022f, 0.34f}), accentGold, InstanceKind::Normal);

    // 2. Pistol grip, foregrip & heavy dual box magazine
    part(translation({0.0f, -0.085f, -0.22f}) * rotationX(0.18f) * scaling({0.042f, 0.135f, 0.054f}), 0x14171C,
         InstanceKind::WeaponPolymer);
    part(translation({0.0f, -0.075f, 0.17f}) * rotationX(-0.08f) * scaling({0.040f, 0.115f, 0.044f}), 0x14171C,
         InstanceKind::WeaponPolymer);
    part(translation({0.0f, -0.105f, -0.02f}) * rotationX(-0.08f) * scaling({0.076f, 0.155f, 0.125f}), 0x20252E);
    part(translation({0.0f, -0.175f, -0.02f}) * scaling({0.082f, 0.024f, 0.132f}), accentGold, InstanceKind::Gold);

    // 3. Upper heavy automatic barrel + massive muzzle brake
    part(translation({0.0f, 0.042f, 0.41f}) * rotationX(0.5f * PI) * scaling({0.044f, 0.32f, 0.044f}), 0x242A32,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(translation({0.0f, 0.042f, 0.57f}) * rotationX(0.5f * PI) * scaling({0.062f, 0.075f, 0.062f}), 0x15181D,
         InstanceKind::WeaponSteel, Shape::Cylinder);

    // 4. Underbarrel piercing rail/laser cannon (signature combo silhouette!)
    part(translation({0.0f, -0.032f, 0.34f}) * rotationX(0.5f * PI) * scaling({0.056f, 0.38f, 0.056f}), 0x191E26,
         InstanceKind::WeaponSteel, Shape::Cylinder);
    part(translation({0.0f, -0.032f, 0.51f}) * scaling({0.068f, 0.066f, 0.080f}), 0x28303B);

    // 5. Tactical optic on top of the receiver
    part(translation({0.0f, 0.105f, -0.04f}) * scaling({0.056f, 0.058f, 0.22f}), 0x181C22);

    // 6. Glowing energy rails & warning laser muzzle (reacts to overdrive & warning laser!)
    if (fade <= 0.0f) {
        const float t = static_cast<float>(gameTime);
        const float pulse = 0.78f + 0.22f * std::sin(t * (overheated ? 18.0f : 7.5f));
        const unsigned int railColor =
            (overheated || warnLaserActive) ? scaleRgb(0xFF2010, pulse) : scaleRgb(0xFF7B20, pulse);
        std::vector<Instance>& glow = noShadow ? *noShadow : instances;
        for (float sx : {-0.049f, 0.049f}) {
            glow.push_back(makeInstance(frame * translation({sx, -0.025f, 0.34f}) * scaling({0.012f, 0.018f, 0.32f}),
                                        railColor, InstanceKind::Emissive, Shape::Box));
        }
        // Optic lens
        glow.push_back(makeInstance(frame * translation({0.0f, 0.105f, 0.075f}) * rotationX(0.5f * PI) *
                                        scaling({0.038f, 0.014f, 0.038f}),
                                    overheated ? 0xFF2210 : 0xFF6A1C, InstanceKind::Emissive, Shape::Cylinder));
        // Active piercing laser charge core at underbarrel muzzle
        if (warnLaserActive) {
            const float chargePulse = 0.85f + 0.30f * std::sin(t * 32.0f);
            glow.push_back(makeInstance(frame * translation({0.0f, -0.032f, 0.56f}) *
                                            scaling({0.095f * chargePulse, 0.095f * chargePulse, 0.095f * chargePulse}),
                                        0xFF2810, InstanceKind::Emissive, Shape::Bevel));
            glow.push_back(makeInstance(frame * translation({0.0f, -0.032f, 0.57f}) *
                                            scaling({0.048f * chargePulse, 0.048f * chargePulse, 0.048f * chargePulse}),
                                        0xFFF0C8, InstanceKind::Emissive, Shape::Bevel));
        }
    }
}

// -----------------------------------------------------------------------------
// 2. Exo-suit extras on living VEX: phase visor, overdrive glow, 4 modules,
//    thruster flames (landing & exo-jump), and shield overload dome.
// -----------------------------------------------------------------------------
void addVexExoExtras(std::vector<Instance>& world, std::vector<Instance>& noShadow,
                     std::vector<SoftParticle>& soft, const SoldierState& soldier, const VexState& vex,
                     const FigurePose& pose, double gameTime, bool thermal) {
    const float t = static_cast<float>(gameTime);
    const float flash = soldier.hitFlash;
    const float scale = std::clamp(std::max(1.0f, soldier.figure.bulk), 1.0f, VEX_SCALE_MAX);
    const int phase = vex.active ? std::clamp<int>(vex.phase, 1, 3) : 1;
    const bool overdrive = vex.active && (vex.overheated || phase >= 3);
    const std::uint8_t mask = vex.active ? vex.moduleMask : 0x0Fu;

    auto warm = [&](const Mat4& m, unsigned int color, Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(m, brighten(color, 0.45f * flash), InstanceKind::Warm, shape));
    };

    // --- A) Phase-dependent glowing commander visor on helmet ---
    {
        const Mat4& helmet = pose[static_cast<std::size_t>(BodyPartKind::Helmet)].world;
        const float visPulse = 0.84f + 0.16f * std::sin(t * (overdrive ? 18.0f : 6.0f));
        unsigned int visorOuter = 0xFF5A16; // Phase 1: sharp orange-red
        unsigned int visorCore = 0xFFD46A;
        unsigned int browAccent = 0xFF8C24;
        if (overdrive) {
            visorOuter = scaleRgb(0xFF1408, 0.85f + 0.15f * visPulse); // Phase 3: intense overdrive red
            visorCore = 0xFFE294;
            browAccent = 0xFF2810;
        } else if (phase == 2) {
            visorOuter = scaleRgb(0x28ECFF, 0.85f + 0.15f * visPulse); // Phase 2: charged cyan/orange
            visorCore = 0xD4FFFF;
            browAccent = 0xFF8C20;
        }
        // Prominent wide V-shaped exo visor cleanly in front of dark faceplate
        noShadow.push_back(makeInstance(helmet * translation({0.0f, 0.05f, 0.585f}) * scaling({0.84f, 0.17f, 0.06f}),
                                        visorOuter, InstanceKind::Emissive, Shape::Bevel));
        noShadow.push_back(makeInstance(helmet * translation({-0.21f, 0.08f, 0.605f}) * rotationZ(-0.16f) *
                                            scaling({0.34f, 0.09f, 0.04f}),
                                        visorCore, InstanceKind::Emissive, Shape::Bevel));
        noShadow.push_back(makeInstance(helmet * translation({0.21f, 0.08f, 0.605f}) * rotationZ(0.16f) *
                                            scaling({0.34f, 0.09f, 0.04f}),
                                        visorCore, InstanceKind::Emissive, Shape::Bevel));
        // Brow commander light & side helmet status bars
        noShadow.push_back(makeInstance(helmet * translation({0.0f, 0.27f, 0.59f}) * scaling({0.24f, 0.07f, 0.04f}),
                                        browAccent, InstanceKind::Emissive, Shape::Bevel));
        for (float sx : {-0.53f, 0.53f}) {
            noShadow.push_back(makeInstance(helmet * translation({sx, 0.06f, 0.06f}) * scaling({0.05f, 0.18f, 0.34f}),
                                            overdrive ? 0xFF2010 : browAccent, InstanceKind::Emissive, Shape::Box));
        }
    }

    // --- B) Phase-3 overdrive glow (cooling fins, seams, exo-struts) vs. Phase 1/2 ---
    {
        const Mat4& chest = pose[static_cast<std::size_t>(BodyPartKind::Chest)].world;
        if (overdrive) {
            const float odPulse = 0.72f + 0.28f * std::sin(t * 14.0f);
            const unsigned int odRed = scaleRgb(0xFF1C08, odPulse);
            const unsigned int odHot = scaleRgb(0xFF8824, 0.80f + 0.20f * odPulse);

            // Glowing side chest cooling fins & back core (clear visual contrast to Phase 1!)
            for (int r = -1; r <= 1; ++r) {
                const float y = -0.18f + 0.19f * static_cast<float>(r);
                noShadow.push_back(makeInstance(chest * translation({0.0f, y, -0.78f}) * scaling({0.66f, 0.08f, 0.08f}),
                                                odRed, InstanceKind::Emissive, Shape::Bevel));
                for (float sx : {-0.54f, 0.54f}) {
                    noShadow.push_back(makeInstance(chest * translation({sx, y, 0.08f}) * scaling({0.08f, 0.09f, 0.62f}),
                                                    odRed, InstanceKind::Emissive, Shape::Bevel));
                }
            }
            // Glowing collar rim & shoulder overheat stripes
            noShadow.push_back(makeInstance(chest * translation({0.0f, 0.56f, 0.48f}) * scaling({0.78f, 0.09f, 0.08f}),
                                            odHot, InstanceKind::Emissive, Shape::Bevel));
            for (BodyPartKind armKind : {BodyPartKind::UpperArmLeft, BodyPartKind::UpperArmRight}) {
                const Mat4& arm = pose[static_cast<std::size_t>(armKind)].world;
                const float side = armKind == BodyPartKind::UpperArmLeft ? 0.68f : -0.68f;
                noShadow.push_back(makeInstance(arm * translation({side, 0.16f, 0.0f}) * scaling({0.14f, 0.52f, 0.68f}),
                                                odRed, InstanceKind::Emissive, Shape::Bevel));
            }
            for (BodyPartKind legKind : {BodyPartKind::ThighLeft, BodyPartKind::ThighRight,
                                     BodyPartKind::ShinLeft, BodyPartKind::ShinRight}) {
                const Mat4& leg = pose[static_cast<std::size_t>(legKind)].world;
                const bool left = legKind == BodyPartKind::ThighLeft || legKind == BodyPartKind::ShinLeft;
                const float side = left ? 0.58f : -0.58f;
                noShadow.push_back(makeInstance(leg * translation({side, 0.0f, 0.18f}) * scaling({0.10f, 0.72f, 0.16f}),
                                                odRed, InstanceKind::Emissive, Shape::Box));
            }
            // Rising heat haze / ember smoke around shoulders in overdrive
            if (!thermal) {
                float emberColor[3];
                linearFrom(0xFF3410, emberColor);
                for (int k = 0; k < 4; ++k) {
                    const float p = std::fmod(t * 1.4f + static_cast<float>(k) * 0.25f, 1.0f);
                    const float sx = (k % 2 == 0) ? -0.45f : 0.45f;
                    const Vec3 pos = transformPoint(chest, {sx, 0.45f + p * 0.95f, -0.35f});
                    const float r = (0.14f + 0.22f * p) * scale;
                    soft.push_back(makeSoftParticle(translation(pos) * scaling({r * 2.0f, r * 2.2f, r * 2.0f}), emberColor,
                                            0.95f * (1.0f - p), 0.90f, 0.55f, 0.80f, t * 2.5f + static_cast<float>(k)));
                }
            }
        } else if (phase == 2) {
            // Phase 2: charged cyan conduits along collar & sides
            const float p2 = 0.75f + 0.25f * std::sin(t * 6.5f);
            const unsigned int cyan = scaleRgb(0x30E4FF, p2);
            noShadow.push_back(makeInstance(chest * translation({0.0f, 0.52f, 0.47f}) * scaling({0.62f, 0.06f, 0.06f}),
                                            cyan, InstanceKind::Emissive, Shape::Box));
            for (float sx : {-0.53f, 0.53f}) {
                noShadow.push_back(makeInstance(chest * translation({sx, 0.05f, 0.08f}) * scaling({0.05f, 0.46f, 0.12f}),
                                                cyan, InstanceKind::Emissive, Shape::Box));
            }
        }
    }

    // --- C) 4 detachable modules EXACTLY via the core OBB functions ---
    // Module 0 (Bit 0): Shoulder rocket launcher with 3 tubes
    {
        const VexModuleGeometry rl = computeVexRocketPod(soldier.figure);
        const Vec3 dim = obbSizeOf(rl.box);
        const Mat4& r = rl.frame;
        // Sturdy support strut into the right shoulder
        warm(r * translation({0.08f * dim.x, -0.58f * dim.y, -0.06f * dim.z}) * rotationZ(0.22f) *
                 scaling({0.34f * dim.x, 0.44f * dim.y, 0.34f * dim.z}),
             0x1B2028, Shape::Bevel);
        if ((mask & 0x01u) != 0u) {
            // Intact 3-tube rocket launcher housing
            warm(r * translation({0.0f, 0.0f, -0.04f * dim.z}) * scaling({0.96f * dim.x, 0.88f * dim.y, 0.82f * dim.z}),
                 0x232A34, Shape::Bevel);
            warm(r * translation({0.0f, 0.46f * dim.y, -0.02f * dim.z}) *
                     scaling({0.84f * dim.x, 0.12f * dim.y, 0.72f * dim.z}),
                 0x323B48, Shape::Bevel);
            // Yellow-orange commander warning stripe on launcher sides
            warm(r * translation({0.0f, 0.0f, -0.04f * dim.z}) * scaling({1.02f * dim.x, 0.18f * dim.y, 0.56f * dim.z}),
                 overdrive ? 0xC82414 : 0xDE9C1E, Shape::Box);
            // 3 clearly distinguishable rocket tubes
            const float tubeD = 0.29f * dim.x;
            for (int b = -1; b <= 1; ++b) {
                const float ox = static_cast<float>(b) * 0.31f * dim.x;
                const float oy = (b == 0) ? 0.10f * dim.y : -0.08f * dim.y;
                warm(r * translation({ox, oy, 0.06f * dim.z}) * rotationX(0.5f * PI) *
                         scaling({tubeD, 0.94f * dim.z, tubeD}),
                     0x161A20, Shape::Cylinder);
                // Visible red/glowing rocket warhead in the muzzle
                const unsigned int headColor = vex.rocketLaserActive ? 0xFF4214 : 0xD83818;
                noShadow.push_back(makeInstance(r * translation({ox, oy, 0.50f * dim.z}) * rotationX(0.5f * PI) *
                                                    scaling({tubeD * 0.74f, 0.16f * dim.z, tubeD * 0.74f}),
                                                headColor, InstanceKind::Emissive, Shape::Cone));
            }
            // Targeting laser sensor on side of launcher
            warm(r * translation({-0.52f * dim.x, 0.06f * dim.y, 0.14f * dim.z}) *
                     scaling({0.18f * dim.x, 0.24f * dim.y, 0.36f * dim.z}),
                 0x171B21, Shape::Bevel);
            noShadow.push_back(makeInstance(r * translation({-0.52f * dim.x, 0.06f * dim.y, 0.34f * dim.z}) *
                                                rotationX(0.5f * PI) *
                                                scaling({0.045f * scale, 0.020f * scale, 0.045f * scale}),
                                            vex.rocketLaserActive ? 0xFF1A08 : 0xFF6020, InstanceKind::Emissive,
                                            Shape::Cylinder));
        } else {
            // Detached: charred, torn mount + small glowing embers
            warm(r * translation({0.0f, -0.26f * dim.y, -0.05f * dim.z}) * rotationZ(0.28f) *
                     scaling({0.46f * dim.x, 0.22f * dim.y, 0.42f * dim.z}),
                 0x191716, Shape::Wedge);
            const float ember = 0.5f + 0.5f * std::sin(t * 9.0f);
            noShadow.push_back(makeInstance(r * translation({0.0f, -0.18f * dim.y, 0.0f}) *
                                                scaling({0.06f * scale, 0.05f * scale, 0.06f * scale}),
                                            scaleRgb(0xFF4A14, ember), InstanceKind::Emissive, Shape::Bevel));
        }
    }

    // Modules 1 & 2 (Bits 1 & 2): Left & Right glowing energy module on the shoulder pylons
    for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
        const bool left = (sideIdx == 0);
        const std::uint8_t bit = left ? 0x02u : 0x04u;
        const VexModuleGeometry em = computeVexEnergyModule(soldier.figure, left);
        const Vec3 dim = obbSizeOf(em.box);
        const Mat4& r = em.frame;
        const float inner = left ? -1.0f : 1.0f;

        // Armored shoulder pylon arm connects the module solidly to the exo-suit
        warm(r * translation({inner * 0.72f * dim.x, -0.28f * dim.y, 0.0f}) * rotationZ(inner * -0.45f) *
                 scaling({0.95f * dim.x, 0.26f * dim.y, 0.36f * dim.z}),
             0x1E242D, Shape::Bevel);

        if ((mask & bit) != 0u) {
            const float ePulse = 0.76f + 0.24f * std::sin(t * (vex.shieldActive ? 15.0f : 6.0f) + (left ? 0.0f : 1.8f));
            const unsigned int coreHex = overdrive ? blendColor(0xFF3410, 0xFF9E2C, ePulse)
                                                   : (vex.shieldActive ? 0x48F6FF : 0x26D8FF);
            const unsigned int coreGlow = scaleRgb(coreHex, 0.80f + 0.20f * ePulse);

            // Top & bottom armored caps
            warm(r * translation({0.0f, 0.42f * dim.y, 0.0f}) * scaling({0.92f * dim.x, 0.18f * dim.y, 0.90f * dim.z}),
                 0x222933, Shape::Bevel);
            warm(r * translation({0.0f, -0.42f * dim.y, 0.0f}) * scaling({0.92f * dim.x, 0.18f * dim.y, 0.90f * dim.z}),
                 0x222933, Shape::Bevel);
            // Protective cage struts around the energy core
            for (float sz : {-0.38f * dim.z, 0.38f * dim.z}) {
                warm(r * translation({inner * 0.34f * dim.x, 0.0f, sz}) *
                         scaling({0.18f * dim.x, 0.84f * dim.y, 0.16f * dim.z}),
                     0x171C24, Shape::Box);
            }
            // Large, brightly glowing energy core cylinder (immediately readable as weak spot!)
            noShadow.push_back(makeInstance(r * scaling({0.64f * dim.x, 0.74f * dim.y, 0.64f * dim.z}), coreGlow,
                                            InstanceKind::Emissive, Shape::Cylinder));
            noShadow.push_back(makeInstance(r * scaling({0.78f * dim.x, 0.16f * dim.y, 0.78f * dim.z}),
                                            overdrive ? 0xFFE080 : 0xD2FFFF, InstanceKind::Emissive, Shape::Cylinder));
            // Top status spire
            noShadow.push_back(makeInstance(r * translation({0.0f, 0.56f * dim.y, 0.0f}) *
                                                scaling({0.34f * dim.x, 0.12f * dim.y, 0.34f * dim.z}),
                                            coreGlow, InstanceKind::Emissive, Shape::Cone));
        } else {
            // Detached: dark charred pylon stump + crackling short-circuit spark
            warm(r * translation({inner * 0.12f * dim.x, -0.32f * dim.y, 0.0f}) * rotationZ(inner * 0.25f) *
                     scaling({0.46f * dim.x, 0.26f * dim.y, 0.44f * dim.z}),
                 0x181615, Shape::Wedge);
            const float spark = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(t * 17.0f + (left ? 0.5f : 2.9f)));
            noShadow.push_back(makeInstance(r * translation({0.0f, -0.18f * dim.y, 0.0f}) *
                                                scaling({0.055f * scale, 0.055f * scale, 0.055f * scale}),
                                            scaleRgb(0x38D8FF, spark), InstanceKind::Emissive, Shape::Bevel));
        }
    }

    // Module 3 (Bit 3): Heavy detachable chest/shoulder armor (jetisoned in Phase 2!)
    {
        const VexModuleGeometry ar = computeVexArmor(soldier.figure);
        const Vec3 dim = obbSizeOf(ar.box);
        const Mat4& r = ar.frame;
        if ((mask & 0x08u) != 0u) {
            // Massive, bulky commander chestplate with ERA tiles & gold/red chevron
            warm(r * scaling({0.96f * dim.x, 0.94f * dim.y, 0.84f * dim.z}), 0x222933, Shape::Bevel);
            // Upper angled chest deflector
            warm(r * translation({0.0f, 0.34f * dim.y, 0.24f * dim.z}) * rotationX(-0.22f) *
                     scaling({0.88f * dim.x, 0.32f * dim.y, 0.58f * dim.z}),
                 0x2C3542, Shape::Bevel);
            // 4 heavy ERA reactive armor blocks
            for (int k = 0; k < 4; ++k) {
                const float sx = (k % 2 == 0 ? -0.24f : 0.24f) * dim.x;
                const float sy = (k < 2 ? 0.06f : -0.26f) * dim.y;
                warm(r * translation({sx, sy, 0.42f * dim.z}) * scaling({0.38f * dim.x, 0.24f * dim.y, 0.28f * dim.z}),
                     0x1A2028, Shape::Bevel);
            }
            // Prominent commander rank V-chevron in gold & crimson
            warm(r * translation({-0.14f * dim.x, 0.34f * dim.y, 0.54f * dim.z}) * rotationZ(-0.42f) *
                     scaling({0.32f * dim.x, 0.09f * dim.y, 0.14f * dim.z}),
                 0xD9A426, Shape::Bevel);
            warm(r * translation({0.14f * dim.x, 0.34f * dim.y, 0.54f * dim.z}) * rotationZ(0.42f) *
                     scaling({0.32f * dim.x, 0.09f * dim.y, 0.14f * dim.z}),
                 0xD9A426, Shape::Bevel);
            warm(r * translation({0.0f, 0.18f * dim.y, 0.55f * dim.z}) * scaling({0.64f * dim.x, 0.07f * dim.y, 0.10f * dim.z}),
                 0xB41E16, Shape::Box);
            // Two warm front position lights on chest armor
            for (float sx : {-0.38f * dim.x, 0.38f * dim.x}) {
                noShadow.push_back(makeInstance(r * translation({sx, 0.36f * dim.y, 0.50f * dim.z}) *
                                                    scaling({0.055f * scale, 0.036f * scale, 0.026f * scale}),
                                                0xFF9A28, InstanceKind::Emissive, Shape::Bevel));
            }
        } else {
            // Armor jettisoned (Phase 2/3) or destroyed -> exposed glowing exo reactor core!
            const float reactorPulse = 0.78f + 0.22f * std::sin(t * (overdrive ? 18.0f : 8.5f));
            const unsigned int coreColor = overdrive ? scaleRgb(0xFF1C08, reactorPulse) : scaleRgb(0x30ECFF, reactorPulse);
            const unsigned int coreMid = overdrive ? 0xFFD470 : 0xD8FFFF;
            warm(r * translation({0.0f, 0.02f * dim.y, -0.34f * dim.z}) *
                     scaling({0.46f * dim.x, 0.52f * dim.y, 0.24f * dim.z}),
                 0x14181F, Shape::Bevel);
            noShadow.push_back(makeInstance(r * translation({0.0f, 0.02f * dim.y, -0.18f * dim.z}) * rotationX(0.5f * PI) *
                                                scaling({0.24f * scale, 0.05f * scale, 0.24f * scale}),
                                            coreColor, InstanceKind::Emissive, Shape::Cylinder));
            noShadow.push_back(makeInstance(r * translation({0.0f, 0.02f * dim.y, -0.14f * dim.z}) * rotationX(0.5f * PI) *
                                                scaling({0.13f * scale, 0.04f * scale, 0.13f * scale}),
                                            coreMid, InstanceKind::Emissive, Shape::Cylinder));
            // Exposed side energy conduits
            for (float sx : {-0.26f * dim.x, 0.26f * dim.x}) {
                noShadow.push_back(makeInstance(r * translation({sx, 0.0f, -0.24f * dim.z}) *
                                                    scaling({0.04f * scale, 0.36f * dim.y, 0.04f * scale}),
                                                coreColor, InstanceKind::Emissive, Shape::Box));
            }
        }
    }

    // --- D) Rocket thruster flames during descent (`landingActive`) or Phase-3 exo-jump (`jumpActive`) ---
    if (vex.active && (vex.landingActive || vex.jumpActive)) {
        const Mat4& chest = pose[static_cast<std::size_t>(BodyPartKind::Chest)].world;
        const float flicker = 0.84f + 0.24f * std::sin(t * 42.0f);
        const float thrustScale = (vex.landingActive ? 1.25f : 0.98f) * scale;
        const unsigned int flameOuter = overdrive ? 0xFF2E0A : 0xFF6E14;
        const unsigned int flameCore = 0xFFF2B2;

        // Twin jetpack thrusters on back of chest
        for (float sx : {-0.28f, 0.28f}) {
            const Vec3 nozzleWorld = transformPoint(chest, {sx, -0.45f, -0.78f});
            const Mat4 coneBase = translation(nozzleWorld + Vec3{0.0f, -0.58f * thrustScale * flicker, 0.0f}) * rotationX(PI);
            noShadow.push_back(makeInstance(coneBase * scaling({0.26f * flicker * thrustScale, 1.15f * flicker * thrustScale,
                                                                0.26f * flicker * thrustScale}),
                                            flameOuter, InstanceKind::Emissive, Shape::Cone));
            noShadow.push_back(makeInstance(translation(nozzleWorld + Vec3{0.0f, -0.34f * thrustScale * flicker, 0.0f}) *
                                                rotationX(PI) * scaling({0.14f * flicker * thrustScale, 0.68f * flicker * thrustScale,
                                                                         0.14f * flicker * thrustScale}),
                                            flameCore, InstanceKind::Emissive, Shape::Cone));
            // Soft fire & smoke plumes from the nozzles
            float fColor[3], sColor[3];
            linearFrom(flameOuter, fColor);
            linearFrom(0x5A5652, sColor);
            for (int k = 0; k < 4; ++k) {
                const float u = std::fmod(t * 4.5f + static_cast<float>(k) * 0.25f + (sx > 0.0f ? 0.13f : 0.0f), 1.0f);
                const Vec3 p = nozzleWorld + Vec3{0.18f * scale * u * std::sin(t * 12.0f + static_cast<float>(k)),
                                                  -0.25f * scale - u * (2.5f * thrustScale),
                                                  0.18f * scale * u * std::cos(t * 11.0f + static_cast<float>(k))};
                const float rad = (0.22f + 0.46f * u) * thrustScale;
                if (u < 0.45f) {
                    soft.push_back(makeSoftParticle(translation(p) * scaling({rad * 2.0f, rad * 2.2f, rad * 2.0f}), fColor,
                                            2.2f * (1.0f - u), 1.0f, 0.65f, 0.78f, t * 5.0f + static_cast<float>(k)));
                } else if (!thermal) {
                    soft.push_back(makeSoftParticle(translation(p) * scaling({rad * 2.4f, rad * 2.2f, rad * 2.4f}), sColor,
                                            0.85f * (1.0f - u), 0.15f, 0.0f, 0.85f, t * 3.0f + static_cast<float>(k)));
                }
            }
        }
        // Stabilizing boot thrusters under both exo-feet
        for (BodyPartKind footKind : {BodyPartKind::FootLeft, BodyPartKind::FootRight}) {
            const Vec3 footPos = positionOf(pose[static_cast<std::size_t>(footKind)].world) + Vec3{0.0f, -0.06f * scale, 0.0f};
            noShadow.push_back(makeInstance(translation(footPos + Vec3{0.0f, -0.32f * flicker * scale, 0.0f}) * rotationX(PI) *
                                                scaling({0.16f * flicker * scale, 0.64f * flicker * scale, 0.16f * flicker * scale}),
                                            flameOuter, InstanceKind::Emissive, Shape::Cone));
            noShadow.push_back(makeInstance(translation(footPos + Vec3{0.0f, -0.18f * flicker * scale, 0.0f}) * rotationX(PI) *
                                                scaling({0.085f * flicker * scale, 0.36f * flicker * scale, 0.085f * flicker * scale}),
                                            flameCore, InstanceKind::Emissive, Shape::Cone));
        }
    }

    // --- E) Shield overload aura (`vex.shieldActive`): segmented cyan/blue energy dome & hex rings ---
    if (vex.active && vex.shieldActive) {
        const float shieldRatio = vex.shieldMax > 1.0f ? std::clamp(vex.shield / vex.shieldMax, 0.0f, 1.0f) : 1.0f;
        const float pulseFreq = shieldRatio < 0.30f ? 22.0f : 7.0f;
        const float pulse = 0.72f + 0.28f * std::sin(t * pulseFreq);
        const unsigned int shieldCyan = scaleRgb(blendColor(0x1E8EFF, 0x36F4FF, 0.65f), pulse);
        const unsigned int shieldBright = scaleRgb(0xC2FAFF, 0.80f + 0.20f * pulse);

        const Vec3 base = soldier.figure.pos;
        // 4 tiered rotating hex/energy rings form a clear protective dome proportional to giant scale (~3.5 m radius, ~6.3 m height)
        struct RingTier {
            float y;
            float rad;
            float thickness;
            float rot;
        };
        const std::array<RingTier, 4> tiers = {{
            {0.30f * scale, 1.18f * scale, 0.044f * scale, t * 1.1f},
            {1.02f * scale, 1.32f * scale, 0.052f * scale, -t * 0.9f + 0.26f},
            {1.76f * scale, 1.18f * scale, 0.046f * scale, t * 1.3f + 0.52f},
            {2.38f * scale, 0.70f * scale, 0.038f * scale, -t * 1.6f},
        }};
        for (const RingTier& st : tiers) {
            addEmissiveRing(noShadow, base + Vec3{0.0f, st.y, 0.0f}, st.rad, st.thickness, 12, shieldCyan, st.rot, 0.85f);
            addEmissiveRing(noShadow, base + Vec3{0.0f, st.y, 0.0f}, st.rad * 0.985f, st.thickness * 0.42f, 6, shieldBright,
                            st.rot + 0.25f, 0.70f);
        }
        // 6 vertical/curved hex dome ribs connect the rings into a semi-open energy dome
        for (int k = 0; k < 6; ++k) {
            const float w = t * 0.55f + static_cast<float>(k) * (PI / 3.0f);
            const Vec3 p0 = base + Vec3{std::cos(w) * tiers[0].rad, tiers[0].y, std::sin(w) * tiers[0].rad};
            const Vec3 p1 = base + Vec3{std::cos(w) * tiers[1].rad, tiers[1].y, std::sin(w) * tiers[1].rad};
            const Vec3 p2 = base + Vec3{std::cos(w) * tiers[2].rad, tiers[2].y, std::sin(w) * tiers[2].rad};
            const Vec3 p3 = base + Vec3{std::cos(w) * tiers[3].rad, tiers[3].y, std::sin(w) * tiers[3].rad};
            addBeam(noShadow, p0, p1, 0.032f * scale, shieldCyan);
            addBeam(noShadow, p1, p2, 0.032f * scale, shieldCyan);
            addBeam(noShadow, p2, p3, 0.028f * scale, shieldBright);
        }
        // Energy supply beams from intact energy modules into the shield
        for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
            const bool left = (sideIdx == 0);
            if ((mask & (left ? 0x02u : 0x04u)) == 0u) continue;
            const VexModuleGeometry em = computeVexEnergyModule(soldier.figure, left);
            const Vec3 crown = base + Vec3{0.0f, tiers[3].y, 0.0f};
            addBeam(noShadow, em.center + Vec3{0.0f, 0.12f * scale, 0.0f}, crown, 0.024f * scale, shieldBright);
        }
    }

    // --- F) Operation Fortress EMP Beam reactor channeling: crackle arcs from shoulder pylons to emitter ---
    if (vex.active && vex.attack == VexAttack::EmpBeam && vex.warnLaserActive) {
        const float arcTick = std::floor(t * 22.0f);
        const unsigned int empCol = vex.empBeamFiring ? 0x3CF8FF : 0x9E44FF;
        for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
            const bool left = (sideIdx == 0);
            if ((mask & (left ? 0x02u : 0x04u)) == 0u) continue;
            const VexModuleGeometry em = computeVexEnergyModule(soldier.figure, left);
            addJaggedArc(noShadow, em.center + Vec3{0.0f, 0.14f * scale, 0.0f}, vex.warnLaserFrom, 5,
                         0.16f * scale, (vex.empBeamFiring ? 0.036f : 0.024f) * scale, empCol,
                         arcTick * 1.7f + static_cast<float>(sideIdx) * 19.3f);
        }
    }
}

// -----------------------------------------------------------------------------
// 3. World combat effects of Commander VEX
// -----------------------------------------------------------------------------
void appendSceneVex(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                 SceneFrame& frame, std::vector<Instance>& noShadow) {
    const float t = static_cast<float>(gameTime);

    // Hostile VEX rockets in flight (in addition to the RPG rocket model from scene_equipment.cpp: prominent red warning trail)
    for (const Grenade& g : s.grenades) {
        if (g.kind != GRENADE_ROCKET || !g.fromEnemy) continue;
        const Vec3 dir = length(g.vel) > 0.1f ? normalized(g.vel) : Vec3{0.0f, 0.0f, 1.0f};
        addBeam(noShadow, g.pos - dir * 0.35f, g.pos - dir * 2.8f, 0.042f, 0xFF4218);
        addBeam(noShadow, g.pos - dir * 0.30f, g.pos - dir * 1.4f, 0.020f, 0xFFE8A4);
    }

    if (!s.vex.active) {
        gLastEmpBeamVisual = {};
        return;
    }
    const EmpBeamVisualState empVisual = resolveVexEmpBeamVisual(world, s);
    gLastEmpBeamVisual = empVisual;
    const SoldierState* vexSoldier = findVexSoldier(s);
    const float vScale =
        vexSoldier ? std::clamp(std::max(1.0f, vexSoldier->figure.bulk), 1.0f, VEX_SCALE_MAX)
                   : enemyBulk(EnemyType::CommanderVex);

    // --- 1) Rocket-thruster descent: ground target marker & shockwave ring directly under VEX ---
    if (s.vex.landingActive && vexSoldier) {
        const float groundY = groundHeightBelow(world, vexSoldier->figure.pos);
        const Vec3 ground{vexSoldier->figure.pos.x, groundY + 0.06f, vexSoldier->figure.pos.z};
        const float pulse = 0.65f + 0.35f * std::sin(t * 14.0f);
        const unsigned int red = scaleRgb(0xFF2810, pulse);
        const unsigned int orange = scaleRgb(0xFF8C1C, 0.80f + 0.20f * pulse);

        addEmissiveRing(noShadow, ground, 3.0f * vScale, 0.13f * vScale, 24, red, t * 1.2f);
        addEmissiveRing(noShadow, ground + Vec3{0.0f, 0.02f, 0.0f}, (1.55f + 0.26f * std::sin(t * 8.0f)) * vScale,
                        0.095f * vScale, 16, orange, -t * 2.0f);
        // Ground crosshair + vertical descent guide line
        noShadow.push_back(makeInstance(translation(ground) * scaling({2.4f * vScale, 0.06f, 0.12f * vScale}), red,
                                        InstanceKind::Emissive));
        noShadow.push_back(makeInstance(translation(ground) * scaling({0.12f * vScale, 0.06f, 2.4f * vScale}), red,
                                        InstanceKind::Emissive));
        if (vexSoldier->figure.pos.y - groundY > 0.6f) {
            addBeam(noShadow, ground, vexSoldier->figure.pos + Vec3{0.0f, 0.2f * vScale, 0.0f}, 0.065f * vScale,
                    scaleRgb(0xFF7020, 0.70f));
        }
        // Swirling dust/ember cloud directly at the landing site
        if (!frame.effects.thermal) {
            float dustColor[3];
            linearFrom(0xB89878, dustColor);
            for (int k = 0; k < 8; ++k) {
                const float w = static_cast<float>(k) * (0.25f * PI) + t * 1.5f;
                const float rad = (0.95f + 2.15f * std::fmod(t * 1.6f + static_cast<float>(k) * 0.125f, 1.0f)) * vScale;
                const Vec3 p = ground + Vec3{std::cos(w) * rad, 0.30f * vScale, std::sin(w) * rad};
                frame.soft.push_back(makeSoftParticle(translation(p) * scaling({1.15f * vScale, 0.62f * vScale, 1.15f * vScale}),
                                              dustColor, 0.65f, 0.20f, 0.0f, 0.85f, t * 2.0f + static_cast<float>(k)));
            }
        }
    }

    // --- 2) Phase-3 exo-jump: glowing shockwave ring on the ground under VEX ---
    if (s.vex.jumpActive && vexSoldier) {
        const float groundY = groundHeightBelow(world, vexSoldier->figure.pos);
        const Vec3 ground{vexSoldier->figure.pos.x, groundY + 0.07f, vexSoldier->figure.pos.z};
        const float phase = std::fmod(t * 2.4f, 1.0f);
        const float waveRad = (1.35f + phase * 3.6f) * vScale;
        const float pulse = 0.75f + 0.25f * std::sin(t * 18.0f);
        addEmissiveRing(noShadow, ground, waveRad, 0.12f * vScale * (1.0f - 0.4f * phase), 22,
                        scaleRgb(0xFF2810, 1.0f - 0.45f * phase), t * 2.5f);
        addEmissiveRing(noShadow, ground + Vec3{0.0f, 0.03f, 0.0f}, 1.85f * vScale, 0.085f * vScale, 16,
                        scaleRgb(0xFF9624, pulse), -t * 3.0f);
        // Glowing shockwave directly around VEX in midair
        addEmissiveRing(noShadow, vexSoldier->figure.pos + Vec3{0.0f, 0.16f * vScale, 0.0f}, 1.32f * vScale, 0.065f * vScale,
                        14, 0xFF5618, t * 4.5f);
    }

    // --- 3) Red warning laser OR Operation Fortress Electric Cyan-Violet EMP Beam (`s.vex.warnLaserActive`) ---
    if (s.vex.warnLaserActive) {
        const Vec3 from = s.vex.warnLaserFrom;
        const Vec3 to = s.vex.warnLaserTo;
        const Vec3 delta = to - from;
        const float len = length(delta);
        if (len > 0.15f) {
            const Vec3 dir = delta * (1.0f / len);
            if (empVisual.active) {
                // Electric cyan-violet EMP Beam (unmistakably distinct from VEX's red thermal laser!)
                Vec3 right = cross(std::fabs(dir.y) > 0.90f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, dir);
                right = length(right) > 1.0e-4f ? normalized(right) : Vec3{1.0f, 0.0f, 0.0f};
                const Vec3 up = cross(dir, right);
                const float sparkTick = std::floor(t * 24.0f);
                const float pulse = 0.78f + 0.22f * std::sin(t * 32.0f);
                const unsigned int empCyan = 0x28F4FF;
                const unsigned int empViolet = 0x8E38FF;
                const unsigned int empWhite = 0xE8FFFF;
                const float groundY = groundHeightBelow(world, to, 8.0f);
                const Vec3 padGround{to.x, groundY + 0.10f, to.z};

                if (!empVisual.firing) {
                    // Phase 1 — Telegraph / Charge: crackling cyan-violet plasma orb + converging arcs + sightline
                    const float chargeFrac = std::clamp(1.0f - empVisual.phaseRem / 1.10f, 0.0f, 1.0f);
                    const float orbRad = (0.20f + 0.36f * chargeFrac) * vScale * (0.90f + 0.15f * pulse);
                    const Mat4 orbRot = translation(from) * rotationY(t * 5.2f) * rotationX(t * 3.7f);
                    noShadow.push_back(makeInstance(orbRot * scaling({orbRad, orbRad, orbRad}),
                                                    blendColor(empViolet, empCyan, 0.45f), InstanceKind::Emissive,
                                                    Shape::Bevel));
                    noShadow.push_back(makeInstance(orbRot * scaling({orbRad * 0.56f, orbRad * 0.56f, orbRad * 0.56f}),
                                                    empWhite, InstanceKind::Emissive, Shape::Bevel));
                    addEmissiveRing(noShadow, from, orbRad * 0.92f, 0.036f * vScale, 12, empCyan, t * 6.5f);
                    addEmissiveRing(noShadow, from, orbRad * 1.18f, 0.028f * vScale, 10, empViolet, -t * 5.0f);

                    // 6 converging jagged lightning arcs feeding the charge orb
                    for (int k = 0; k < 6; ++k) {
                        const float ang = t * 2.4f + static_cast<float>(k) * (PI / 3.0f);
                        const float spread = (0.85f + 0.65f * (1.0f - chargeFrac)) * vScale;
                        const Vec3 src = from + right * (std::cos(ang) * spread) + up * (std::sin(ang) * spread) -
                                         dir * (0.35f * vScale);
                        addJaggedArc(noShadow, src, from, 4, 0.22f * vScale, 0.024f * vScale,
                                     (k % 2 == 0) ? empCyan : empViolet, sparkTick * 3.1f + static_cast<float>(k) * 7.7f);
                    }

                    // Thin electric targeting sightline & lock-on reticle on the doomed turret pad
                    addBeam(noShadow, from, to, 0.030f + 0.012f * chargeFrac, blendColor(empViolet, empCyan, pulse));
                    addBeam(noShadow, from, to, 0.012f, empWhite);
                    addLaserDot(noShadow, to, dir, length(to - camera.eye), empViolet, empWhite, 1.85f, VEX_LASER_STYLE);
                    const float lockRad = lerp(2.6f, 0.85f, chargeFrac);
                    addEmissiveRing(noShadow, padGround, lockRad, 0.065f, 16, empCyan, t * 4.5f);
                    addEmissiveRing(noShadow, padGround + Vec3{0.0f, 0.04f, 0.0f}, lockRad * 0.58f, 0.045f, 12,
                                    empViolet, -t * 6.0f);
                } else {
                    // Phase 2 — Active EMP Beam Fire: thick cyan-violet core + 3 animated lightning helices + 6 m shock-ring
                    const float beamOuter = 0.25f + 0.055f * pulse;
                    const float beamMid = 0.145f + 0.030f * pulse;
                    const float beamCore = 0.068f + 0.015f * pulse;
                    addBeam(noShadow, from, to, beamOuter, blendColor(empViolet, 0x561EFF, 0.40f), Shape::Bevel);
                    addBeam(noShadow, from, to, beamMid, empCyan, Shape::Bevel);
                    addBeam(noShadow, from, to, beamCore, empWhite, Shape::Bevel);

                    // Emitter discharge burst
                    const float eRad = 0.42f * vScale * (0.88f + 0.18f * pulse);
                    noShadow.push_back(makeInstance(translation(from) * rotationY(t * 9.0f) *
                                                        scaling({eRad, eRad, eRad}),
                                                    empViolet, InstanceKind::Emissive, Shape::Bevel));
                    noShadow.push_back(makeInstance(translation(from) * rotationY(-t * 11.0f) *
                                                        scaling({eRad * 0.58f, eRad * 0.58f, eRad * 0.58f}),
                                                    empWhite, InstanceKind::Emissive, Shape::Bevel));

                    // 3 jagged animated lightning helices wrapping the full beam length
                    const int segs = std::clamp(static_cast<int>(std::ceil(len / 1.4f)), 8, 22);
                    for (int h = 0; h < 3; ++h) {
                        const float hPhase = static_cast<float>(h) * (2.0f * PI / 3.0f);
                        const unsigned int hCol = (h == 0) ? empCyan : ((h == 1) ? empViolet : empWhite);
                        const float hThick = (h == 2) ? 0.036f : 0.052f;
                        Vec3 prev = from;
                        for (int i = 1; i <= segs; ++i) {
                            const float u = static_cast<float>(i) / static_cast<float>(segs);
                            Vec3 p = lerp(from, to, u);
                            if (i < segs) {
                                const float env = std::sin(u * PI);
                                const float ang = u * (len * 0.95f) - t * 16.0f + hPhase;
                                const float rad = (0.30f + 0.24f * hash01(sparkTick + static_cast<float>(i) * 2.3f,
                                                                          static_cast<float>(h) * 13.7f)) *
                                                  (0.45f + 0.55f * env);
                                const float jx = (hash01(sparkTick * 1.9f + static_cast<float>(i),
                                                         static_cast<float>(h) * 5.3f) -
                                                  0.5f) *
                                                 0.28f * env;
                                const float jy = (hash01(sparkTick * 2.7f + static_cast<float>(i),
                                                         static_cast<float>(h) * 8.9f) -
                                                  0.5f) *
                                                 0.28f * env;
                                p = p + right * (std::cos(ang) * rad + jx) + up * (std::sin(ang) * rad + jy);
                            }
                            addBeam(noShadow, prev, p, hThick, hCol);
                            prev = p;
                        }
                    }

                    // Impact plasma core + 2 staggered expanding EMP shock-rings (up to 6.0 m splash radius!)
                    const float iRad = 0.62f * (0.86f + 0.20f * pulse);
                    noShadow.push_back(makeInstance(translation(to) * rotationY(t * 10.0f) *
                                                        scaling({iRad, iRad, iRad}),
                                                    empCyan, InstanceKind::Emissive, Shape::Bevel));
                    noShadow.push_back(makeInstance(translation(to) * scaling({iRad * 0.52f, iRad * 0.52f, iRad * 0.52f}),
                                                    empWhite, InstanceKind::Emissive, Shape::Bevel));
                    for (int r = 0; r < 2; ++r) {
                        const float ringPhase = std::fmod(t * 2.2f + static_cast<float>(r) * 0.5f, 1.0f);
                        const float ringRad = 0.70f + ringPhase * 5.30f; // expands out to 6.0 m EMP splash zone
                        const float ringAlpha = 1.0f - 0.55f * ringPhase;
                        const unsigned int ringCol =
                            scaleRgb((r == 0) ? empCyan : empViolet, ringAlpha);
                        addEmissiveRing(noShadow, padGround + Vec3{0.0f, 0.06f * static_cast<float>(r), 0.0f}, ringRad,
                                        0.13f * (1.0f - 0.35f * ringPhase), 24, ringCol,
                                        t * (r == 0 ? 3.2f : -2.6f));
                    }
                    // 8 crackling electric arcs radiating across the targeted turret pad
                    for (int k = 0; k < 8; ++k) {
                        const float ang = static_cast<float>(k) * (0.25f * PI) + t * 2.2f;
                        const float rLen = 1.6f + 1.4f * hash01(sparkTick, static_cast<float>(k) * 4.7f);
                        const float yOff = -0.35f + 1.15f * hash01(sparkTick + 9.0f, static_cast<float>(k) * 6.1f);
                        const Vec3 tip = to + Vec3{std::cos(ang) * rLen, yOff, std::sin(ang) * rLen};
                        addJaggedArc(noShadow, to, tip, 4, 0.28f, 0.036f, (k % 2 == 0) ? empCyan : empViolet,
                                     sparkTick * 4.3f + static_cast<float>(k) * 11.1f);
                    }
                    // Soft cyan-violet electric glow particles at emitter & turret impact
                    if (!frame.effects.thermal) {
                        float cyanRgb[3], violetRgb[3];
                        linearFrom(empCyan, cyanRgb);
                        linearFrom(empViolet, violetRgb);
                        frame.soft.push_back(makeSoftParticle(translation(from) * scaling({1.8f, 1.8f, 1.8f}),
                                                              cyanRgb, 1.6f * pulse, 1.0f, 0.70f, 0.75f, t * 4.0f));
                        frame.soft.push_back(makeSoftParticle(translation(to) * scaling({2.6f, 2.2f, 2.6f}),
                                                              violetRgb, 1.9f * pulse, 1.0f, 0.75f, 0.78f, t * 5.2f + 1.3f));
                    }
                }
            } else {
                const float pulse = 0.72f + 0.28f * std::sin(t * 26.0f);
                const float thickness = 0.048f + 0.018f * pulse;
                const unsigned int redOuter = blendColor(0xFF1408, 0xFF4818, pulse);
                // Outer bright red piercing warning laser + hot white-orange core
                addBeam(noShadow, from, to, thickness, redOuter);
                addBeam(noShadow, from, to, thickness * 0.40f, 0xFFE6B8);
                // Glowing emitter star at origin
                const float eOuter = 0.13f * vScale * pulse;
                const float eCore = 0.065f * vScale * pulse;
                noShadow.push_back(makeInstance(translation(from) * scaling({eOuter, eOuter, eOuter}),
                                                0xFF2C10, InstanceKind::Emissive, Shape::Bevel));
                noShadow.push_back(makeInstance(translation(from) * scaling({eCore, eCore, eCore}),
                                                0xFFF2CC, InstanceKind::Emissive, Shape::Bevel));
                // Clear target dot & pulsing target ring at impact point
                const float camDist = length(to - camera.eye);
                addLaserDot(noShadow, to, dir, camDist, 0xFF1A08, 0xFFF4D0, 1.75f, VEX_LASER_STYLE);
                addEmissiveRing(noShadow, to, 0.34f + 0.12f * pulse, 0.032f, 12, redOuter, t * 5.0f);
            }
        }
    }

    // --- 4) Triple targeting laser & ground target circles (`s.vex.rocketLaserActive`) ---
    if (s.vex.rocketLaserActive) {
        Vec3 launcherCenter = vexSoldier ? (computeVexRocketPod(vexSoldier->figure).center + Vec3{0.0f, 0.04f * vScale, 0.0f})
                                         : (s.vex.rocketTargets[0] + Vec3{0.0f, 4.5f, 0.0f});
        Vec3 sideVec{1.0f, 0.0f, 0.0f};
        if (vexSoldier) {
            sideVec = {std::cos(vexSoldier->figure.yaw), 0.0f, -std::sin(vexSoldier->figure.yaw)};
        }
        const float pulse = 0.70f + 0.30f * std::sin(t * 20.0f);
        for (int r = 0; r < 3; ++r) {
            const Vec3 target = s.vex.rocketTargets[static_cast<std::size_t>(r)];
            const Vec3 start = launcherCenter + sideVec * (static_cast<float>(r - 1) * 0.09f * vScale);
            const Vec3 delta = target - start;
            const float len = length(delta);
            if (len > 0.15f) {
                const Vec3 dir = delta * (1.0f / len);
                const unsigned int beamRed = blendColor(0xFF2A0C, 0xFF701E, pulse);
                addBeam(noShadow, start, target, 0.022f + 0.008f * pulse, beamRed);
                addBeam(noShadow, start, target, 0.009f, 0xFFE0A4);
                addLaserDot(noShadow, target, dir, length(target - camera.eye), 0xFF3410, 0xFFF0C4, 1.35f, VEX_LASER_STYLE);
            }
            // Clear hazard target circle on the ground under each of the 3 rocket targets
            const float groundY = groundHeightBelow(world, target, 12.0f);
            const Vec3 circleCenter{target.x, groundY + 0.06f, target.z};
            addEmissiveRing(noShadow, circleCenter, 2.25f, 0.11f, 16, scaleRgb(0xFF2810, pulse),
                            t * 1.4f + static_cast<float>(r) * 0.7f);
            addEmissiveRing(noShadow, circleCenter + Vec3{0.0f, 0.02f, 0.0f}, 1.05f, 0.075f, 12, 0xFF9020,
                            -t * 2.2f + static_cast<float>(r));
            noShadow.push_back(makeInstance(translation(circleCenter) * scaling({1.1f, 0.04f, 0.10f}), 0xFF3614,
                                            InstanceKind::Emissive));
            noShadow.push_back(makeInstance(translation(circleCenter) * scaling({0.10f, 0.04f, 1.1f}), 0xFF3614,
                                            InstanceKind::Emissive));
            // Fine vertical target pillar makes the impact point readable even behind low cover
            noShadow.push_back(makeInstance(translation(circleCenter + Vec3{0.0f, 2.6f, 0.0f}) *
                                                scaling({0.055f, 5.2f, 0.055f}),
                                            scaleRgb(0xFF4214, 0.65f * pulse), InstanceKind::Emissive, Shape::Cylinder));
        }
    }

    // --- 5) Red reinforcement flare (`s.vex.flareActive`) ---
    if (s.vex.flareActive) {
        const float groundY = groundHeightBelow(world, s.vex.flarePos, 8.0f);
        const Vec3 pos{s.vex.flarePos.x, groundY, s.vex.flarePos.z};
        const float flicker = 0.75f + 0.25f * std::sin(t * 24.0f);

        // Signal flare casing tilted on the ground + intensely glowing tip
        const Mat4 flareM = translation(pos + Vec3{0.0f, 0.06f, 0.0f}) * rotationY(0.6f) * rotationZ(1.18f);
        frame.world.push_back(makeInstance(flareM * scaling({0.065f, 0.30f, 0.065f}), 0x8A1C16, InstanceKind::WeaponPolymer,
                                           Shape::Cylinder));
        noShadow.push_back(makeInstance(flareM * translation({0.0f, 0.16f, 0.0f}) *
                                            scaling({0.12f * flicker, 0.14f * flicker, 0.12f * flicker}),
                                        0xFF1C10, InstanceKind::Emissive, Shape::Bevel));
        noShadow.push_back(makeInstance(flareM * translation({0.0f, 0.18f, 0.0f}) *
                                            scaling({0.065f * flicker, 0.08f * flicker, 0.065f * flicker}),
                                        0xFFE8D8, InstanceKind::Emissive, Shape::Bevel));
        // Glowing ground ring + tall red signal beam (visible across the entire arena!)
        addEmissiveRing(noShadow, pos + Vec3{0.0f, 0.05f, 0.0f}, 0.95f, 0.07f, 12, scaleRgb(0xFF2014, flicker), t * 1.8f);
        noShadow.push_back(makeInstance(translation(pos + Vec3{0.0f, 5.2f, 0.0f}) * scaling({0.08f, 10.4f, 0.08f}),
                                        scaleRgb(0xFF2416, 0.75f * flicker), InstanceKind::Emissive, Shape::Cylinder));
        // Dense rising red signal smoke (`SoftParticle`)
        if (!frame.effects.thermal) {
            float smokeRed[3], smokeBright[3];
            linearFrom(0xD81E14, smokeRed);
            linearFrom(0xFF4C34, smokeBright);
            for (int k = 0; k < 9; ++k) {
                const float phase = std::fmod(t * 0.62f + static_cast<float>(k) / 9.0f, 1.0f);
                const float h = 0.25f + phase * 10.5f;
                const float dx = 0.55f * phase * std::sin(t * 2.1f + static_cast<float>(k) * 1.4f);
                const float dz = 0.45f * phase * std::cos(t * 1.8f + static_cast<float>(k) * 1.1f);
                const float rad = 0.35f + phase * 1.25f;
                const Vec3 p = pos + Vec3{dx, h, dz};
                const float* col = (k % 2 == 0) ? smokeRed : smokeBright;
                frame.soft.push_back(makeSoftParticle(translation(p) * scaling({rad * 2.0f, rad * 1.9f, rad * 2.0f}), col,
                                              (1.0f - phase) * 0.85f, 0.45f * (1.0f - phase), 0.18f, 0.82f,
                                              static_cast<float>(k) * 1.9f + t * 0.8f));
            }
        }
    }

    // --- 6) Burning napalm fire line (`s.vex.napalmActive`) ---
    if (s.vex.napalmActive) {
        const Vec3 start = s.vex.napalmStart;
        const Vec3 end = s.vex.napalmEnd;
        const Vec3 delta = end - start;
        const float len = length(delta);
        if (len > 0.25f) {
            const float fadeOut = std::clamp(s.vex.napalmRem / 1.0f, 0.25f, 1.0f);
            const Vec3 dir = delta * (1.0f / len);
            const Vec3 side{-dir.z, 0.0f, dir.x};
            const float yaw = std::atan2(dir.x, dir.z);

            // Continuous charred strip + glowing ground ember strip along the entire line
            const int segs = std::clamp(static_cast<int>(std::ceil(len / 1.35f)), 6, 18);
            const float segLen = len / static_cast<float>(segs);
            float fYellow[3], fOrange[3], fRed[3], smokeDark[3];
            linearFrom(0xFFE064, fYellow);
            linearFrom(0xFF6814, fOrange);
            linearFrom(0xC8240A, fRed);
            linearFrom(0x221C1A, smokeDark);

            for (int i = 0; i < segs; ++i) {
                const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(segs);
                const Vec3 pRaw = lerp(start, end, u);
                const float yGround = groundHeightBelow(world, pRaw, 8.0f);
                const Vec3 p{pRaw.x, yGround, pRaw.z};
                const float fi = static_cast<float>(i);
                const float flicker = 0.78f + 0.22f * std::sin(t * 14.0f + fi * 1.9f);

                // Charred scorch strip + brightly glowing napalm ember core on the ground
                frame.world.push_back(makeInstance(translation(p + Vec3{0.0f, 0.012f, 0.0f}) * rotationY(yaw) *
                                                       scaling({1.85f, 0.024f, segLen * 1.15f}),
                                                   0x1A120E, InstanceKind::Normal, Shape::Box));
                noShadow.push_back(makeInstance(translation(p + Vec3{0.0f, 0.026f, 0.0f}) * rotationY(yaw) *
                                                    scaling({1.15f * flicker, 0.022f, segLen * 1.08f}),
                                                scaleRgb(0xFF5610, fadeOut * flicker), InstanceKind::Emissive,
                                                Shape::Box));
                noShadow.push_back(makeInstance(translation(p + Vec3{0.0f, 0.036f, 0.0f}) * rotationY(yaw) *
                                                    scaling({0.55f * flicker, 0.018f, segLen * 1.02f}),
                                                scaleRgb(0xFFBE38, fadeOut * flicker), InstanceKind::Emissive,
                                                Shape::Box));

                // Tall, dense fire `SoftParticle`s (1.4-2.4 m tall -> clearly visible even over cover!)
                for (int k = 0; k < 2; ++k) {
                    const float offset = (k == 0 ? -0.34f : 0.34f) * std::sin(fi * 2.7f + static_cast<float>(k) * 3.1f);
                    const float flameFlicker = 0.80f + 0.28f * std::sin(t * (12.0f + fi * 0.9f) + fi * 2.1f + static_cast<float>(k));
                    const float width = (0.78f + 0.24f * (k % 2)) * fadeOut * flameFlicker;
                    const float height = (1.55f + 0.72f * flameFlicker) * fadeOut;
                    const Vec3 fPos = p + side * offset + Vec3{0.0f, 0.48f * height, 0.0f};
                    const float* col = (k == 0) ? ((i % 2 == 0) ? fYellow : fOrange) : fRed;
                    frame.soft.push_back(makeSoftParticle(translation(fPos) * rotationY(t * 1.2f + fi) *
                                                      scaling({width, height, width}),
                                                  col, 2.3f * fadeOut, 1.0f, 0.60f, 0.82f,
                                                  t * 3.2f + fi * 1.7f + static_cast<float>(k) * 4.0f));
                }
                // Rising dark napalm smoke plumes over every second spot
                if (!frame.effects.thermal && (i % 2 == 0)) {
                    const float sPhase = std::fmod(t * 0.55f + fi * 0.19f, 1.0f);
                    const Vec3 sPos = p + Vec3{0.25f * std::sin(t * 1.5f + fi), 1.4f + sPhase * 3.4f, 0.25f * std::cos(t * 1.3f + fi)};
                    const float rad = (0.55f + 0.75f * sPhase) * fadeOut;
                    frame.soft.push_back(makeSoftParticle(translation(sPos) * scaling({rad * 2.0f, rad * 1.8f, rad * 2.0f}),
                                                  smokeDark, 0.55f * (1.0f - sPhase) * fadeOut, 0.05f, 0.0f, 0.86f,
                                                  fi * 2.3f + t));
                }
            }
        }
    }
}

// -----------------------------------------------------------------------------
// 4. Dynamic point lights of Commander VEX
// -----------------------------------------------------------------------------
void appendVexLights(const GameState& s, SceneFrame& frame, double frameTime) {
    if (!s.vex.active) return;
    const float t = static_cast<float>(frameTime);
    const SoldierState* vexSoldier = findVexSoldier(s);

    // Ensure VEX lights remain visible even on "Low" graphics quality.
    if (s.vex.overheated || s.vex.shieldActive || s.vex.napalmActive || s.vex.flareActive || s.vex.landingActive ||
        s.vex.warnLaserActive) {
        frame.effects.forceLights = true;
    }

    // Reserve at most 4 light slots for VEX so emergency-light drones still have room during blackout.
    int vexLights = 0;
    auto addLight = [&](Vec3 pos, float r, float g, float b, float radius) {
        if (frame.effects.lightCount >= MAX_LIGHTS || vexLights >= 4) return;
        PointLight l;
        l.pos = pos;
        l.color[0] = r;
        l.color[1] = g;
        l.color[2] = b;
        l.radius = radius;
        frame.effects.lights[frame.effects.lightCount++] = l;
        ++vexLights;
    };

    // 1. VEX main light: Overdrive (strong red), Shield (bright cyan), Landing/Jump (fire orange), or Phase-1 visor
    if (vexSoldier) {
        const float vScale = std::clamp(std::max(1.0f, vexSoldier->figure.bulk), 1.0f, VEX_SCALE_MAX);
        const Vec3 chestPos = vexSoldier->figure.pos + Vec3{0.0f, 1.38f * vScale, 0.0f};
        if (s.vex.landingActive || s.vex.jumpActive) {
            const float flicker = 0.85f + 0.15f * std::sin(t * 28.0f);
            addLight(vexSoldier->figure.pos + Vec3{0.0f, 0.65f * vScale, 0.0f}, 6.4f * flicker, 2.6f * flicker,
                     0.55f * flicker, 14.0f + 4.0f * vScale);
        } else if (s.vex.shieldActive) {
            const float pulse = 0.80f + 0.20f * std::sin(t * 7.0f);
            addLight(chestPos, 0.55f * pulse, 3.8f * pulse, 5.2f * pulse, 11.0f + 3.6f * vScale);
        } else if (s.vex.overheated || s.vex.phase >= 3) {
            const float pulse = 0.78f + 0.22f * std::sin(t * 14.0f);
            addLight(chestPos, 5.8f * pulse, 0.58f * pulse, 0.18f * pulse, 12.0f + 3.8f * vScale);
        } else if (s.vex.phase == 2) {
            const float pulse = 0.82f + 0.18f * std::sin(t * 6.0f);
            addLight(chestPos, 0.80f * pulse, 2.4f * pulse, 3.2f * pulse, 8.0f + 2.4f * vScale);
        } else {
            addLight(vexSoldier->figure.pos + Vec3{0.0f, 1.85f * vScale, 0.0f}, 2.5f, 0.88f, 0.24f,
                     6.5f + 2.0f * vScale);
        }
    }

    // 2. Burning napalm fire line: 2 flickering orange-red fire lights along the line
    if (s.vex.napalmActive) {
        const float fadeOut = std::clamp(s.vex.napalmRem / 1.0f, 0.30f, 1.0f);
        for (int k = 0; k < 2; ++k) {
            const float u = (k == 0) ? 0.30f : 0.72f;
            const float flicker = 0.84f + 0.16f * std::sin(t * 18.0f + static_cast<float>(k) * 2.5f);
            const Vec3 p = lerp(s.vex.napalmStart, s.vex.napalmEnd, u) + Vec3{0.0f, 0.95f, 0.0f};
            addLight(p, 4.4f * fadeOut * flicker, 1.55f * fadeOut * flicker, 0.25f * fadeOut * flicker, 13.0f);
        }
    }

    // 3. Red reinforcement flare: intense red signal light
    if (s.vex.flareActive) {
        const float flicker = 0.76f + 0.24f * std::sin(t * 22.0f);
        addLight(s.vex.flarePos + Vec3{0.0f, 0.85f, 0.0f}, 4.8f * flicker, 0.38f * flicker, 0.20f * flicker, 14.0f);
    }

    // 4. Piercing warning laser (red) OR anti-turret EMP Beam (intense cyan-violet lighting)
    if (s.vex.warnLaserActive) {
        const bool empActive = (s.vex.attack == VexAttack::EmpBeam) || gLastEmpBeamVisual.active;
        const bool empFiring = (s.vex.attack == VexAttack::EmpBeam) ? s.vex.empBeamFiring : gLastEmpBeamVisual.firing;
        if (empActive) {
            const float pulse = 0.78f + 0.22f * std::sin(t * 30.0f);
            if (!empFiring) {
                addLight(s.vex.warnLaserFrom, 1.45f * pulse, 3.20f * pulse, 5.40f * pulse, 13.0f);
            } else {
                const Vec3 center = (s.vex.warnLaserFrom + s.vex.warnLaserTo) * 0.5f;
                addLight(center, 1.85f * pulse, 4.40f * pulse, 6.40f * pulse, 16.0f);
                addLight(s.vex.warnLaserTo + Vec3{0.0f, 0.35f, 0.0f}, 2.65f * pulse, 4.10f * pulse, 6.80f * pulse,
                         15.0f);
            }
        } else {
            const float pulse = 0.75f + 0.25f * std::sin(t * 24.0f);
            const Vec3 center = (s.vex.warnLaserFrom + s.vex.warnLaserTo) * 0.5f;
            addLight(center, 3.6f * pulse, 0.32f * pulse, 0.14f * pulse, 10.0f);
        }
    }
}

} // namespace milly
