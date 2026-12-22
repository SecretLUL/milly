// Milly v4.0 "Operation Fortress" 3D world visuals:
// - Rising 3D steel sector gates (main 6 m + 2.2 m back-passage), welding sparks, pooled beacons & C/D skull emblems
// - All 23 octagonal steel build pad floor mounts (Choke / Defense / Heavy)
// - Procedural 3D models for ALL 14 structure families & 28 Tier-3 Path A / Path B evolutions
// - Diegetic 3D status cues (HP bar, EMP stun arcs, Overcharge aura, <40% smoke/sparks, 3s rebuild countdown hologram)
// - Dynamic point lights for gates, breach airlocks, and firing turrets/giant cannons.
#include "client/scene_fortress.h"

#include "client/color.h"
#include "client/scene_extras.h"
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

constexpr unsigned int GATE_STEEL = 0x4E5660;
constexpr unsigned int GATE_FRAME = 0x2C3138;
constexpr unsigned int GATE_RIB = 0x67707B;
constexpr unsigned int HAZARD_YELLOW = 0xE6B229;
constexpr unsigned int HAZARD_BLACK = 0x1A1D21;
constexpr unsigned int WARN_RED = 0xD93028;
constexpr unsigned int SPARK_CORE = 0xFFF2B8;
constexpr unsigned int SPARK_ORANGE = 0xFF8C24;
constexpr unsigned int ONLINE_GREEN = 0x3EF28E;

constexpr unsigned int PAD_CHOKE_TRIM = 0xE89B24;
constexpr unsigned int PAD_CHOKE_GLOW = 0xFFB538;
constexpr unsigned int PAD_DEFENSE_TRIM = 0x28A8DC;
constexpr unsigned int PAD_DEFENSE_GLOW = 0x46E2FF;
constexpr unsigned int PAD_HEAVY_TRIM = 0xD93A2B;
constexpr unsigned int PAD_HEAVY_GOLD = 0xF2B830;
constexpr unsigned int PAD_HEAVY_GLOW = 0xFF5638;
constexpr unsigned int PAD_STEEL_DARK = 0x2B3038;
constexpr unsigned int PAD_STEEL_TOP = 0x3D4550;
constexpr unsigned int PAD_LOCKED_TRIM = 0x525862;

// Shared structure material palette
constexpr unsigned int ARMOR_DARK = 0x2B333E;
constexpr unsigned int ARMOR_MID = 0x46515E;
constexpr unsigned int ARMOR_LIGHT = 0x6A7582;
constexpr unsigned int ARMOR_OLIVE = 0x4E5942;
constexpr unsigned int ARMOR_SAND = 0x8F8162;
constexpr unsigned int BARREL_STEEL = 0x252A30;
constexpr unsigned int BARREL_BARE = 0x8D97A2;
constexpr unsigned int COPPER_COIL = 0xC86B32;
constexpr unsigned int CIWS_WHITE = 0xD5DCE3;
constexpr unsigned int CIWS_GRAY = 0x9AA6B2;
constexpr unsigned int CRYO_ICE = 0x5AE8FF;
constexpr unsigned int CRYO_CORE = 0xDCF9FF;
constexpr unsigned int FIRE_CORE = 0xFFD45C;
constexpr unsigned int FIRE_ORANGE = 0xFF6B1E;
constexpr unsigned int EMP_VIOLET = 0xA86BFF;
constexpr unsigned int EMP_CYAN = 0x4CE2FF;
constexpr unsigned int RAIL_BLUE = 0x32C4FF;
constexpr unsigned int RAIL_WHITE = 0xDFF6FF;
constexpr unsigned int HELIOS_GOLD = 0xFFE266;
constexpr unsigned int HELIOS_CORE = 0xFFFBE0;
constexpr unsigned int LASER_RED = 0xFF3440;

struct GateVisualAnim {
    std::array<float, FORTRESS_SECTOR_COUNT> lift{};     // 0 = closed, 1 = raised into gantry
    std::array<float, FORTRESS_SECTOR_COUNT> sparkAge{}; // seconds since lift started
    std::array<bool, FORTRESS_SECTOR_COUNT> lifting{};
    double lastTime = -1.0;
    float lastWaveTime = -1.0f;
};

struct PadAnimEntry {
    float recoil = 0.0f;      // 0..1 barrel kickback
    float recoilAlt = 0.0f;   // 0..1 secondary alternating barrel kickback (Twin Gauss / Quad)
    float barrelFlash[4] = {}; // 0..1 crisp per-barrel muzzle flash synced to FortressTurretFire
    float spinAngle = 0.0f;   // Gatling rotation / scanner spin
    float fireFlash = 0.0f;   // 0..1 bright muzzle / beam burst
    float hitFlash = 0.0f;    // 0..1 white-red damage flash
    float heliosHeat = 0.0f;  // 0..1 continuous beam ramp-up
    float lastHp = -1.0f;
    bool prevFireBit = false;
    bool altSide = false;
    std::uint64_t lastFireEventTick = 0;
    Vec3 lastPos{};
    StructureKind lastKind = StructureKind::None;
    std::uint8_t lastFx = 0;
};

struct FortressAnimState {
    GateVisualAnim gates;
    std::array<PadAnimEntry, FORTRESS_PAD_COUNT> pads{};
};

FortressAnimState& animState() {
    static FortressAnimState state;
    return state;
}

const Map& fortressMapFor(const World& world) {
    if (const Game* g = world.game(); g && !g->map().sectors.empty()) {
        return g->map();
    }
    static const Map FALLBACK_MAP = buildIndustrialMap(true);
    return FALLBACK_MAP;
}

void addInst(std::vector<Instance>& list, const Mat4& m, unsigned int color, InstanceKind kind = InstanceKind::Normal,
             Shape shape = Shape::Box) {
    list.push_back(makeInstance(m, color, kind, shape));
}

// Helper: cylinder barrel oriented along +Z in `basis`, centered at (lx, ly, lzCenter).
void addBarrelZ(std::vector<Instance>& list, const Mat4& basis, float lx, float ly, float lzCenter, float diameter,
                float length, unsigned int color, InstanceKind kind = InstanceKind::WeaponSteel) {
    addInst(list, basis * translation({lx, ly, lzCenter}) * rotationX(0.5f * PI) * scaling({diameter, length, diameter}),
            color, kind, Shape::Cylinder);
}

// Helper: jagged emissive lightning arc between `a` and `b` in world space.
void addElectricArc(std::vector<Instance>& shadowless, Vec3 a, Vec3 b, int segs, float jitter, float thickness,
                    unsigned int col, float t, float seed) {
    const Vec3 delta = b - a;
    const float dist = length(delta);
    if (dist < 0.04f || segs < 2) return;
    const Vec3 dir = delta * (1.0f / dist);
    const Vec3 ref = std::fabs(dir.y) > 0.90f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
    const Vec3 side = normalized(cross(dir, ref));
    const Vec3 up = normalized(cross(side, dir));
    const float phase = std::floor(t * 22.0f);
    Vec3 prev = a;
    for (int i = 1; i <= segs; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segs);
        Vec3 pt = lerp(a, b, u);
        if (i < segs) {
            const float j1 = (hash01(seed + static_cast<float>(i) * 3.7f, phase) - 0.5f) * 2.0f * jitter;
            const float j2 = (hash01(seed + static_cast<float>(i) * 7.1f, phase + 19.0f) - 0.5f) * 2.0f * jitter;
            pt += side * j1 + up * j2;
        }
        addBeam(shadowless, prev, pt, thickness, col);
        prev = pt;
    }
}

// Helper: simple ray-clip for laser/Helios beams against map blocks (fast visual clamp).
float clipBeamRange(const World& world, Vec3 origin, Vec3 dir, float maxLen) {
    float best = maxLen;
    for (const Block& b : world.blocks()) {
        if (b.kind == BlockKind::Railing || b.kind == BlockKind::Marker) continue;
        const Vec3 diff = b.center - origin;
        const float r = 0.5f * length(b.size) + best;
        if (dot(diff, diff) > r * r) continue;
        const float d = rayHitsBox(origin, dir, b.modelMatrix());
        if (d >= 0.15f && d < best) best = d;
    }
    return best;
}

unsigned int tintArmor(unsigned int baseCol, int tier, Tier3Branch branch, float hitFlash, bool overcharge) {
    unsigned int c = baseCol;
    if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && branch == Tier3Branch::PathA) c = blendColor(c, 0x3C7FA8u, 0.16f);
    else if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && branch == Tier3Branch::PathB) c = blendColor(c, 0xC88A2Eu, 0.16f);
    if (tier >= static_cast<int>(FORTRESS_MASTERY_TIER)) c = blendColor(c, PAD_HEAVY_GOLD, 0.14f);
    if (overcharge) c = blendColor(c, PAD_HEAVY_GOLD, 0.22f);
    if (hitFlash > 0.01f) c = blendColor(c, 0xFF6852u, std::clamp(hitFlash * 0.72f, 0.0f, 0.72f));
    return c;
}

unsigned int tierAccentColor(int tier, Tier3Branch branch, unsigned int defaultCol) {
    if (tier >= static_cast<int>(FORTRESS_MASTERY_TIER)) {
        if (branch == Tier3Branch::PathA) return blendColor(PAD_DEFENSE_GLOW, PAD_HEAVY_GOLD, 0.35f);
        return PAD_HEAVY_GOLD;
    }
    if (tier >= static_cast<int>(FORTRESS_BRANCH_TIER)) {
        if (branch == Tier3Branch::PathA) return PAD_DEFENSE_GLOW;
        if (branch == Tier3Branch::PathB) return PAD_HEAVY_GOLD;
    }
    if (tier >= 4) return blendColor(defaultCol, 0xFFFFFFu, 0.36f);
    if (tier == 3) return blendColor(defaultCol, 0xFFFFFFu, 0.24f);
    if (tier == 2) return blendColor(defaultCol, 0xFFFFFFu, 0.12f);
    return defaultCol;
}

// ---------------------------------------------------------------------------------------------
// Sector Gates & Pad Floor Mounts (M2 base visuals preserved)
// ---------------------------------------------------------------------------------------------

void drawSteelGateSlab(std::vector<Instance>& world, std::vector<Instance>& shadowless, const Block& gate,
                       float liftMeters, bool unlocked, bool online, float pulse) {
    const bool alongX = gate.size.x >= gate.size.z;
    const float width = alongX ? gate.size.x : gate.size.z;
    const float height = gate.size.y;
    const float thick = alongX ? gate.size.z : gate.size.x;
    const float yaw = alongX ? 0.0f : 0.5f * PI;

    const Vec3 center = gate.center + Vec3{0.0f, liftMeters, 0.0f};
    const Mat4 basis = translation(center) * rotationY(yaw);

    addInst(world, basis * scaling({width - 0.08f, height - 0.08f, thick * 0.72f}), GATE_STEEL,
            InstanceKind::Corrugated, Shape::Bevel);
    addInst(world, basis * translation({-0.5f * width + 0.14f, 0.0f, 0.0f}) * scaling({0.26f, height, thick}),
            GATE_FRAME, InstanceKind::Rust, Shape::Bevel);
    addInst(world, basis * translation({0.5f * width - 0.14f, 0.0f, 0.0f}) * scaling({0.26f, height, thick}),
            GATE_FRAME, InstanceKind::Rust, Shape::Bevel);
    addInst(world, basis * translation({0.0f, 0.5f * height - 0.14f, 0.0f}) * scaling({width, 0.28f, thick}),
            GATE_FRAME, InstanceKind::Grate, Shape::Bevel);
    addInst(world, basis * translation({0.0f, -0.5f * height + 0.14f, 0.0f}) * scaling({width, 0.28f, thick}),
            GATE_FRAME, InstanceKind::Grate, Shape::Bevel);

    for (float ry : {-0.45f, 0.35f}) {
        addInst(world, basis * translation({0.0f, ry, 0.0f}) * scaling({width - 0.45f, 0.14f, thick + 0.06f}),
                GATE_RIB, InstanceKind::Rust, Shape::Box);
    }

    const int stripes = std::max(3, static_cast<int>(std::round(width / 0.75f)));
    const float stripeW = (width - 0.52f) / static_cast<float>(stripes);
    for (int s = 0; s < stripes; ++s) {
        const float lx = -0.5f * (width - 0.52f) + (static_cast<float>(s) + 0.5f) * stripeW;
        const unsigned int c = (s % 2 == 0) ? HAZARD_YELLOW : HAZARD_BLACK;
        addInst(world, basis * translation({lx, -0.5f * height + 0.42f, 0.0f}) *
                           scaling({stripeW - 0.03f, 0.22f, thick + 0.04f}),
                c, InstanceKind::Normal, Shape::Box);
    }

    const unsigned int lockColor = unlocked ? scaleRgbRounded(ONLINE_GREEN, 0.85f + 0.15f * pulse)
                                            : (online ? scaleRgbRounded(HAZARD_YELLOW, 0.70f + 0.30f * pulse)
                                                      : scaleRgbRounded(0x705828, 0.65f));
    for (float sx : {-0.5f * width + 0.14f, 0.5f * width - 0.14f}) {
        addInst(shadowless, basis * translation({sx, 0.0f, 0.0f}) * scaling({0.10f, 0.70f, thick + 0.06f}),
                lockColor, InstanceKind::Emissive, Shape::Box);
    }
}

void drawRedSkullEmblem(std::vector<Instance>& shadowless, const Mat4& faceBasis, float pulse) {
    const unsigned int skullRed = scaleRgbRounded(WARN_RED, 0.78f + 0.22f * pulse);
    const unsigned int eyeDark = 0x160808;
    addInst(shadowless, faceBasis * translation({0.0f, 0.0f, -0.04f}) * rotationZ(0.25f * PI) *
                            scaling({0.95f, 0.95f, 0.06f}),
            HAZARD_BLACK, InstanceKind::Normal, Shape::Bevel);
    addInst(shadowless, faceBasis * translation({0.0f, 0.0f, -0.02f}) * rotationZ(0.25f * PI) *
                            scaling({0.84f, 0.84f, 0.05f}),
            scaleRgbRounded(WARN_RED, 0.45f), InstanceKind::Emissive, Shape::Box);
    addInst(shadowless, faceBasis * translation({0.0f, 0.12f, 0.02f}) * scaling({0.54f, 0.44f, 0.06f}), skullRed,
            InstanceKind::Emissive, Shape::Bevel);
    addInst(shadowless, faceBasis * translation({0.0f, -0.14f, 0.02f}) * scaling({0.34f, 0.22f, 0.06f}), skullRed,
            InstanceKind::Emissive, Shape::Box);
    addInst(shadowless, faceBasis * translation({-0.13f, 0.12f, 0.055f}) * scaling({0.13f, 0.13f, 0.03f}), eyeDark,
            InstanceKind::Normal, Shape::Box);
    addInst(shadowless, faceBasis * translation({0.13f, 0.12f, 0.055f}) * scaling({0.13f, 0.13f, 0.03f}), eyeDark,
            InstanceKind::Normal, Shape::Box);
    addInst(shadowless, faceBasis * translation({0.0f, -0.01f, 0.055f}) * scaling({0.07f, 0.10f, 0.03f}), eyeDark,
            InstanceKind::Normal, Shape::Wedge);
    for (float tx : {-0.09f, 0.0f, 0.09f}) {
        addInst(shadowless, faceBasis * translation({tx, -0.20f, 0.055f}) * scaling({0.035f, 0.11f, 0.03f}), eyeDark,
                InstanceKind::Normal, Shape::Box);
    }
    addInst(shadowless, faceBasis * translation({0.0f, 0.0f, -0.01f}) * rotationZ(0.62f) *
                            scaling({1.28f, 0.07f, 0.04f}),
            skullRed, InstanceKind::Emissive, Shape::Box);
    addInst(shadowless, faceBasis * translation({0.0f, 0.0f, -0.01f}) * rotationZ(-0.62f) *
                            scaling({1.28f, 0.07f, 0.04f}),
            skullRed, InstanceKind::Emissive, Shape::Box);
}

void drawSectorGateBeacon(std::vector<Instance>& shadowless, const SectorDef& sec, int currentWave, int unlockWave,
                          bool tokenReady, float t) {
    const Vec3 toYard = sec.gatePromptPos - sec.gateBlock.center;
    const float yaw = std::atan2(toYard.x, toYard.z);
    const float pulse = 0.5f + 0.5f * std::sin(t * 4.2f + static_cast<float>(sec.id) * 1.4f);
    const int targetWave = std::max(unlockWave, 1);
    const float ratio = tokenReady ? 1.0f
                                   : std::clamp(static_cast<float>(std::max(currentWave, 0)) / static_cast<float>(targetWave),
                                                0.0f, 1.0f);

    const Vec3 panelPos = sec.gateBlock.center + normalized({toYard.x, 0.0f, toYard.z}) * 0.48f + Vec3{0.0f, 0.55f, 0.0f};
    const Mat4 faceBasis = translation(panelPos) * rotationY(yaw);

    addInst(shadowless, faceBasis * scaling({2.70f, 0.62f, 0.08f}), HAZARD_BLACK, InstanceKind::Normal, Shape::Bevel);
    const unsigned int borderColor = tokenReady ? scaleRgbRounded(ONLINE_GREEN, 0.78f + 0.22f * pulse)
                                                : (sec.hasBreach ? scaleRgbRounded(WARN_RED, 0.78f + 0.22f * pulse)
                                                                 : scaleRgbRounded(0x3CD8FF, 0.78f + 0.22f * pulse));
    addInst(shadowless, faceBasis * translation({0.0f, 0.29f, 0.04f}) * scaling({2.64f, 0.045f, 0.03f}), borderColor,
            InstanceKind::Emissive, Shape::Box);
    addInst(shadowless, faceBasis * translation({0.0f, -0.29f, 0.04f}) * scaling({2.64f, 0.045f, 0.03f}), borderColor,
            InstanceKind::Emissive, Shape::Box);

    constexpr int BARS = 10;
    const float barSpan = 2.34f;
    const float segW = barSpan / static_cast<float>(BARS);
    const int filledBars = static_cast<int>(std::floor(ratio * static_cast<float>(BARS) + 0.001f));
    for (int b = 0; b < BARS; ++b) {
        const float lx = -0.5f * barSpan + (static_cast<float>(b) + 0.5f) * segW;
        unsigned int segCol = sec.hasBreach ? scaleRgbRounded(0x70241C, 0.65f) : scaleRgbRounded(0x1E4C64, 0.65f);
        if (b < filledBars) {
            segCol = tokenReady ? scaleRgbRounded(ONLINE_GREEN, 0.85f + 0.15f * pulse)
                                : (sec.hasBreach ? scaleRgbRounded(FIRE_ORANGE, 0.85f + 0.15f * pulse)
                                                 : scaleRgbRounded(PAD_DEFENSE_GLOW, 0.85f + 0.15f * pulse));
        }
        addInst(shadowless, faceBasis * translation({lx, -0.06f, 0.045f}) * scaling({segW - 0.05f, 0.24f, 0.03f}),
                segCol, InstanceKind::Emissive, Shape::Box);
    }

    // Sector tier pips (1..4) above wave progress bar showing order of wave opening
    const int stagePips = std::clamp(sec.id + 1, 1, FORTRESS_SECTOR_COUNT);
    const float pipSpan = static_cast<float>(stagePips - 1) * 0.34f;
    for (int p = 0; p < stagePips; ++p) {
        const float lx = -0.5f * pipSpan + static_cast<float>(p) * 0.34f;
        const unsigned int pipCol = sec.hasBreach ? scaleRgbRounded(WARN_RED, 0.85f + 0.15f * pulse)
                                                  : scaleRgbRounded(HAZARD_YELLOW, 0.85f + 0.15f * pulse);
        addInst(shadowless, faceBasis * translation({lx, 0.16f, 0.045f}) * scaling({0.20f, 0.09f, 0.03f}),
                pipCol, InstanceKind::Emissive, Shape::Box);
    }

    if (sec.hasBreach) {
        const Vec3 skullPos = sec.gateBlock.center + normalized({toYard.x, 0.0f, toYard.z}) * 0.42f +
                              Vec3{0.0f, 3.25f, 0.0f};
        drawRedSkullEmblem(shadowless, translation(skullPos) * rotationY(yaw), pulse);
    }
}

// --- Defendable Command Reactor Core (Central Main Base OR Outer Sector Outpost) ---
void drawCommandReactorCore(std::vector<Instance>& world, std::vector<Instance>& shadowless,
                            std::vector<SoftParticle>& soft, Vec3 pos, int seedId, float hp, float hpMax,
                            bool hitFlash, bool isMainBase, const CameraData& camera, float t, bool thermal) {
    const float ratio = hpMax > 0.1f ? std::clamp(hp / hpMax, 0.0f, 1.0f) : 0.0f;
    const bool destroyed = hp <= 0.01f;
    const float sc = isMainBase ? 1.18f : 1.0f;
    const Mat4 base = translation(pos) * scaling({sc, sc, sc});

    if (destroyed) {
        addInst(world, base * translation({0.0f, 0.18f, 0.0f}) * scaling({1.85f, 0.36f, 1.85f}),
                0x222022u, InstanceKind::Rust, Shape::Bevel);
        addInst(world, base * translation({0.0f, 0.16f, 0.0f}) * rotationY(0.25f * PI) * scaling({1.80f, 0.32f, 1.80f}),
                0x1A181Au, InstanceKind::Grate, Shape::Bevel);
        for (int k = 0; k < 4; ++k) {
            const float ang = static_cast<float>(k) * 0.5f * PI + 0.35f;
            addInst(world, base * rotationY(ang) * translation({0.68f, 0.42f, 0.0f}) * rotationZ(-0.55f) *
                               scaling({0.26f, 0.92f, 0.34f}),
                    0x2A2628u, InstanceKind::Rust, Shape::Bevel);
        }
        const float emberPulse = 0.45f + 0.55f * std::sin(t * 7.0f + static_cast<float>(seedId));
        addInst(shadowless, base * translation({0.0f, 0.34f, 0.0f}) * scaling({0.68f, 0.14f, 0.68f}),
                scaleRgbRounded(FIRE_ORANGE, 0.55f * emberPulse), InstanceKind::Emissive, Shape::Cylinder);
        if (!thermal) {
            float smokeRgb[3];
            linearFrom(0x202226, smokeRgb);
            for (int k = 0; k < 5; ++k) {
                const float cyc = std::fmod(t * 0.60f + static_cast<float>(k) * 0.20f, 1.0f);
                const Vec3 sp = pos + Vec3{(hash01(static_cast<float>(seedId * 7 + k), 2.3f) - 0.5f) * 0.95f * sc,
                                           (0.40f + cyc * 2.8f) * sc,
                                           (hash01(static_cast<float>(seedId * 7 + k), 6.1f) - 0.5f) * 0.95f * sc};
                const float r = (0.42f + cyc * 0.95f) * sc;
                soft.push_back(makeSoftParticle(translation(sp) * scaling({r * 2.0f, r * 1.8f, r * 2.0f}), smokeRgb,
                                                0.48f * (1.0f - cyc), 0.08f, 0.0f, 0.85f,
                                                static_cast<float>(seedId * 13 + k)));
            }
        }
        return;
    }

    const float critPulse = 0.40f + 0.60f * std::sin(t * 14.0f + static_cast<float>(seedId));
    const float normPulse = 0.72f + 0.28f * std::sin(t * 4.5f + static_cast<float>(seedId) * 1.1f);
    unsigned int coreCol = isMainBase ? 0x3CEEC8u : 0x44DCFFu;
    if (ratio < 0.30f) coreCol = scaleRgbRounded(WARN_RED, 0.65f + 0.35f * critPulse);
    else if (ratio < 0.60f) coreCol = scaleRgbRounded(0xFFAE34u, 0.78f + 0.22f * normPulse);
    else coreCol = scaleRgbRounded(coreCol, normPulse);
    if (hitFlash) coreCol = blendColor(coreCol, 0xFF6852u, 0.65f);

    const unsigned int armorCol = hitFlash ? blendColor(ARMOR_MID, 0xFF7058u, 0.50f) : ARMOR_MID;

    addInst(world, base * translation({0.0f, 0.20f, 0.0f}) * scaling({1.76f, 0.40f, 1.76f}),
            ARMOR_DARK, InstanceKind::Grate, Shape::Bevel);
    addInst(world, base * translation({0.0f, 0.19f, 0.0f}) * rotationY(0.25f * PI) * scaling({1.76f, 0.38f, 1.76f}),
            ARMOR_DARK, InstanceKind::Grate, Shape::Bevel);
    addInst(world, base * translation({0.0f, 0.44f, 0.0f}) * scaling({1.26f, 0.12f, 1.26f}),
            isMainBase ? PAD_HEAVY_GOLD : ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Cylinder);

    addInst(shadowless, base * translation({0.0f, 1.38f, 0.0f}) * scaling({0.56f, 1.84f, 0.56f}),
            coreCol, InstanceKind::Emissive, Shape::Cylinder);
    addInst(shadowless, base * translation({0.0f, 1.38f, 0.0f}) * scaling({0.28f, 1.92f, 0.28f}),
            ratio < 0.30f ? FIRE_CORE : (isMainBase ? HELIOS_CORE : RAIL_WHITE), InstanceKind::Emissive, Shape::Cylinder);

    addEmissiveRing(shadowless, pos + Vec3{0.0f, 1.05f * sc, 0.0f}, 0.76f * sc, 0.055f * sc, 14, coreCol, t * 1.45f, 0.55f, 0.84f);
    addEmissiveRing(shadowless, pos + Vec3{0.0f, 1.66f * sc, 0.0f}, 0.72f * sc, 0.055f * sc, 14,
                    isMainBase ? scaleRgbRounded(PAD_HEAVY_GOLD, normPulse) : coreCol, -t * 1.95f, 0.55f, 0.84f);
    addEmissiveRing(shadowless, pos + Vec3{0.0f, 0.06f, 0.0f}, 1.24f * sc, 0.048f * sc, 16,
                    scaleRgbRounded(isMainBase ? PAD_HEAVY_GOLD : coreCol, 0.78f), t * 0.45f, 0.55f, 0.80f);

    for (int k = 0; k < 4; ++k) {
        const Mat4 fin = base * rotationY(static_cast<float>(k) * 0.5f * PI + 0.25f * PI);
        addInst(world, fin * translation({0.0f, 1.18f, 0.64f}) * rotationX(-0.08f) * scaling({0.26f, 1.62f, 0.34f}),
                armorCol, InstanceKind::WeaponSteel, Shape::Bevel);
        addInst(world, fin * translation({0.0f, 0.42f, 0.86f}) * scaling({0.34f, 0.46f, 0.36f}),
                ARMOR_DARK, InstanceKind::Rust, Shape::Wedge);
        addInst(shadowless, fin * translation({0.0f, 1.20f, 0.83f}) * scaling({0.07f, 1.10f, 0.04f}),
                isMainBase && ratio >= 0.60f ? scaleRgbRounded(PAD_HEAVY_GOLD, normPulse) : coreCol,
                InstanceKind::Emissive, Shape::Box);
    }
    addInst(world, base * translation({0.0f, 2.26f, 0.0f}) * scaling({1.14f, 0.24f, 1.14f}),
            armorCol, InstanceKind::WeaponSteel, Shape::Frustum);
    addInst(shadowless, base * translation({0.0f, 2.46f, 0.0f}) * rotationY(t * 1.8f) * scaling({0.34f, 0.24f, 0.34f}),
            isMainBase && ratio >= 0.60f ? scaleRgbRounded(HELIOS_GOLD, normPulse) : coreCol,
            InstanceKind::Emissive, Shape::Cone);

    if (hitFlash) {
        const float ripple = 0.92f + 0.24f * std::sin(t * 28.0f);
        addEmissiveRing(shadowless, pos + Vec3{0.0f, 1.35f * sc, 0.0f}, 1.05f * sc * ripple, 0.075f * sc, 14,
                        WARN_RED, t * 4.5f, 0.60f, 0.90f);
    }

    if (ratio < 0.50f) {
        const float sev = std::clamp((0.50f - ratio) / 0.50f, 0.25f, 1.0f);
        if (!thermal) {
            float smokeRgb[3];
            linearFrom(0x282A2E, smokeRgb);
            for (int k = 0; k < 3; ++k) {
                const float cyc = std::fmod(t * 0.72f + static_cast<float>(k) * 0.33f, 1.0f);
                const Vec3 sp = pos + Vec3{(hash01(static_cast<float>(seedId * 9 + k), 4.1f) - 0.5f) * 0.75f * sc,
                                           (1.25f + cyc * 1.9f) * sc,
                                           (hash01(static_cast<float>(seedId * 9 + k), 7.3f) - 0.5f) * 0.75f * sc};
                const float r = (0.34f + cyc * 0.70f) * sc;
                soft.push_back(makeSoftParticle(translation(sp) * scaling({r * 2.0f, r * 1.8f, r * 2.0f}), smokeRgb,
                                                0.38f * sev * (1.0f - cyc), 0.05f, 0.0f, 0.82f,
                                                static_cast<float>(seedId * 17 + k)));
            }
        }
        for (int k = 0; k < 4; ++k) {
            const float seed = static_cast<float>(seedId * 37 + k * 13);
            const float cyc = std::fmod(t * 2.6f + hash01(seed, 1.5f), 1.0f);
            if (cyc > 0.55f) continue;
            const float u = cyc / 0.55f;
            const Vec3 p = pos + Vec3{(hash01(seed, 3.1f) - 0.5f) * 1.6f * u,
                                      1.45f * sc + 1.2f * u - 3.6f * u * u * 0.45f,
                                      (hash01(seed, 7.9f) - 0.5f) * 1.6f * u};
            addInst(shadowless, translation(p) * rotationY(seed) * scaling({0.05f, 0.05f, 0.18f}),
                    (k % 2 == 0) ? SPARK_CORE : SPARK_ORANGE, InstanceKind::Emissive, Shape::Box);
        }
    }

    if (ratio < 0.995f) {
        const Vec3 barPos = pos + Vec3{0.0f, 2.92f * sc, 0.0f};
        const float faceYaw = yawTo(barPos, camera.eye);
        const Mat4 barBasis = translation(barPos) * rotationY(faceYaw);
        const float barW = 1.72f * sc;
        const float barH = 0.16f;
        addInst(shadowless, barBasis * scaling({barW + 0.10f, barH + 0.08f, 0.03f}), HAZARD_BLACK,
                InstanceKind::Normal, Shape::Box);
        const float fillW = std::max(0.03f, barW * ratio);
        const float shiftX = -0.5f * (barW - fillW);
        const unsigned int fillCol = ratio > 0.60f ? (isMainBase ? 0x3CEEC8u : 0x44DCFFu) : (ratio > 0.30f ? 0xFFAE34u : WARN_RED);
        addInst(shadowless, barBasis * translation({shiftX, 0.0f, 0.02f}) * scaling({fillW, barH, 0.025f}),
                fillCol, InstanceKind::Emissive, Shape::Box);
    }
}

void drawSectorBaseReactor(std::vector<Instance>& world, std::vector<Instance>& shadowless,
                           std::vector<SoftParticle>& soft, const SectorDef& sec, const GameState& s,
                           const CameraData& camera, float baseHpMaxDefault, float t, bool thermal) {
    if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) return;
    const std::size_t idx = static_cast<std::size_t>(sec.id);
    const float hp = s.fortress.baseHp[idx];
    const float hpMax = std::max(s.fortress.baseHpMax[idx], baseHpMaxDefault);
    const bool hitFlash = (s.fortress.baseHitFlashMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u;
    drawCommandReactorCore(world, shadowless, soft, sec.basePos, sec.id, hp, hpMax, hitFlash, false, camera, t, thermal);
}

void drawGateLiftSparks(std::vector<Instance>& shadowless, std::vector<SoftParticle>& soft, const SectorDef& sec,
                        float liftFrac, float sparkAge, float t, bool thermal) {
    const bool alongX = sec.gateBlock.size.x >= sec.gateBlock.size.z;
    const float halfW = 0.5f * (alongX ? sec.gateBlock.size.x : sec.gateBlock.size.z) - 0.05f;
    const Vec3 alongDir = alongX ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 perpDir = alongX ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const float emitterY = std::clamp(0.4f + liftFrac * 2.8f, 0.4f, 3.4f);

    for (float side : {-1.0f, 1.0f}) {
        const Vec3 origin = {sec.gateBlock.center.x + alongDir.x * (side * halfW), emitterY,
                             sec.gateBlock.center.z + alongDir.z * (side * halfW)};
        for (int k = 0; k < 10; ++k) {
            const float seed = static_cast<float>(sec.id * 31 + k * 7) + (side > 0.0f ? 13.0f : 0.0f);
            const float cycle = std::fmod(t * 2.8f + hash01(seed, 1.3f), 1.0f);
            const float vx = (hash01(seed, 2.7f) - 0.5f) * 2.6f;
            const float vz = (hash01(seed, 4.1f) - 0.5f) * 2.6f;
            const float vy = 1.4f + hash01(seed, 5.9f) * 2.4f;
            const Vec3 p = origin + alongDir * (vx * cycle * 0.45f) + perpDir * (vz * cycle * 0.55f) +
                           Vec3{0.0f, vy * cycle * 0.45f - 4.2f * cycle * cycle * 0.45f, 0.0f};
            if (p.y < 0.04f) continue;
            const float fade = (1.0f - cycle) * std::clamp(1.3f - sparkAge * 0.65f, 0.0f, 1.0f);
            if (fade <= 0.05f) continue;
            const unsigned int col = (k % 3 == 0) ? scaleRgbRounded(SPARK_CORE, fade) : scaleRgbRounded(SPARK_ORANGE, fade);
            addInst(shadowless, translation(p) * rotationY(seed) * scaling({0.045f, 0.045f, 0.18f * (0.5f + fade)}),
                    col, InstanceKind::Emissive, Shape::Box);
        }
    }

    if (!thermal && sparkAge < 1.6f) {
        float dustColor[3];
        linearFrom(0xB8B0A2, dustColor);
        const float dustFade = std::clamp(1.0f - sparkAge / 1.6f, 0.0f, 1.0f);
        for (int p = 0; p < 5; ++p) {
            const float u = static_cast<float>(p) / 4.0f - 0.5f;
            const Vec3 pos = {sec.gateBlock.center.x + alongDir.x * (u * 4.8f), 0.45f + sparkAge * 0.65f,
                              sec.gateBlock.center.z + alongDir.z * (u * 4.8f)};
            const float r = 0.75f + sparkAge * 0.65f;
            soft.push_back(makeSoftParticle(translation(pos) * scaling({r * 2.0f, r * 1.4f, r * 2.0f}), dustColor,
                                            0.28f * dustFade, 0.20f, 0.10f, 0.65f,
                                            static_cast<float>(sec.id * 11 + p * 3)));
        }
    }
}

// Red rebuild-cooldown countdown hologram during the 3 s collapse cooldown.
void drawRebuildCooldownHologram(std::vector<Instance>& shadowless, const PadDef& pad, float remSec, float baseH,
                                 float outerSize, float t) {
    const float frac = std::clamp(remSec / 3.0f, 0.0f, 1.0f);
    const float fastPulse = 0.52f + 0.48f * std::sin(t * 14.0f);
    const unsigned int redBright = scaleRgbRounded(WARN_RED, 0.75f + 0.25f * fastPulse);
    const unsigned int redDim = scaleRgbRounded(0x741814, 0.55f);

    // Segmented countdown ring around the pad showing remaining cooldown fraction
    constexpr int SEGS = 12;
    const int litSegs = std::clamp(static_cast<int>(std::ceil(frac * static_cast<float>(SEGS))), 1, SEGS);
    const float radius = 0.56f * outerSize;
    const float step = 2.0f * PI / static_cast<float>(SEGS);
    const float segLen = 2.0f * radius * std::sin(0.5f * step) * 0.76f;
    for (int i = 0; i < SEGS; ++i) {
        const float a = t * 1.1f + static_cast<float>(i) * step;
        const Vec3 p = pad.pos + Vec3{std::cos(a) * radius, baseH + 0.08f, std::sin(a) * radius};
        addInst(shadowless, translation(p) * rotationY(-a) * scaling({0.065f, 0.045f, segLen}),
                i < litSegs ? redBright : redDim, InstanceKind::Emissive, Shape::Box);
    }

    // Floating holographic warning X-pillar & countdown bars at eye height
    const float bob = 0.08f * std::sin(t * 7.0f);
    const Vec3 holoCenter = pad.pos + Vec3{0.0f, baseH + 0.95f + bob, 0.0f};
    const Mat4 spinBasis = translation(holoCenter) * rotationY(t * 2.2f);
    addInst(shadowless, spinBasis * rotationZ(0.25f * PI) * scaling({0.58f, 0.075f, 0.075f}), redBright,
            InstanceKind::Emissive, Shape::Box);
    addInst(shadowless, spinBasis * rotationZ(-0.25f * PI) * scaling({0.58f, 0.075f, 0.075f}), redBright,
            InstanceKind::Emissive, Shape::Box);
    // Vertical glowing countdown column shrinking as rebuild completes
    const float colH = std::max(0.08f, 0.65f * frac);
    addInst(shadowless, translation(pad.pos + Vec3{0.0f, baseH + 0.05f + 0.5f * colH, 0.0f}) *
                            scaling({0.26f, colH, 0.26f}),
            scaleRgbRounded(WARN_RED, 0.55f + 0.35f * fastPulse), InstanceKind::Emissive, Shape::Cylinder);
}

void drawBuildPadMount(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                       const FortressPadState& st, bool online, float t) {
    if (isMainBaseWallPadDef(pad.sectorId, pad.padType)) {
        // 360-degree Main Base Perimeter Wall foundation track (encloses the Main Command Base on all 4 sides).
        const float r = FORTRESS_MAIN_BASE_WALL_HALF_EXTENT;
        const float trackLen = 2.0f * r + 0.56f;
        const float pulse = 0.55f + 0.45f * std::sin(t * 3.4f + 1.4f);
        const unsigned int trimCol = !online ? PAD_LOCKED_TRIM : PAD_CHOKE_TRIM;
        const unsigned int glowCol = st.rebuildCooldown > 0.0f ? WARN_RED : PAD_CHOKE_GLOW;
        for (int k = 0; k < 4; ++k) {
            const Mat4 side = translation(pad.pos) * rotationY(static_cast<float>(k) * 0.5f * PI);
            addInst(world, side * translation({0.0f, 0.04f, r}) * scaling({trackLen, 0.08f, 0.56f}),
                    PAD_STEEL_DARK, InstanceKind::Grate, Shape::Bevel);
            addInst(world, side * translation({0.0f, 0.086f, r + 0.20f}) * scaling({trackLen - 0.30f, 0.022f, 0.08f}),
                    trimCol, InstanceKind::Normal, Shape::Box);
            if (online && !st.active()) {
                addInst(shadowless,
                        side * translation({0.0f, 0.105f, r}) * scaling({trackLen - 0.55f, 0.022f, 0.10f}),
                        scaleRgbRounded(glowCol, 0.60f + 0.40f * pulse), InstanceKind::Emissive, Shape::Box);
            }
        }
        for (float sx : {-r, r}) {
            for (float sz : {-r, r}) {
                addInst(world, translation(pad.pos + Vec3{sx, 0.14f, sz}) * scaling({0.68f, 0.28f, 0.68f}),
                        PAD_STEEL_TOP, InstanceKind::Rust, Shape::Bevel);
                if (online && !st.active()) {
                    addInst(shadowless, translation(pad.pos + Vec3{sx, 0.32f, sz}) * scaling({0.20f, 0.08f, 0.20f}),
                            scaleRgbRounded(glowCol, 0.75f + 0.25f * pulse), InstanceKind::Emissive, Shape::Cylinder);
                }
            }
        }
        return;
    }

    const bool isHeavy = pad.padType == static_cast<std::uint8_t>(PadType::Heavy);
    const bool isDefense = pad.padType == static_cast<std::uint8_t>(PadType::Defense);
    const float outerSize = isHeavy ? 2.45f : (isDefense ? 1.72f : 1.54f);
    const float innerSize = outerSize * 0.78f;
    const float baseH = isHeavy ? 0.11f : 0.08f;

    const unsigned int trimCol = !online ? PAD_LOCKED_TRIM
                                         : (isHeavy ? PAD_HEAVY_TRIM : (isDefense ? PAD_DEFENSE_TRIM : PAD_CHOKE_TRIM));
    const unsigned int glowCol = isHeavy ? PAD_HEAVY_GLOW : (isDefense ? PAD_DEFENSE_GLOW : PAD_CHOKE_GLOW);

    const Mat4 base = translation(pad.pos) * rotationY(pad.defaultYaw);

    addInst(world, base * translation({0.0f, 0.5f * baseH, 0.0f}) * scaling({outerSize, baseH, outerSize}),
            PAD_STEEL_DARK, InstanceKind::Grate, Shape::Bevel);
    addInst(world, base * translation({0.0f, 0.5f * baseH - 0.002f, 0.0f}) * rotationY(0.25f * PI) *
                       scaling({outerSize, baseH - 0.004f, outerSize}),
            PAD_STEEL_DARK, InstanceKind::Grate, Shape::Bevel);

    addInst(world, base * translation({0.0f, baseH + 0.012f, 0.0f}) * scaling({innerSize, 0.024f, innerSize}),
            PAD_STEEL_TOP, InstanceKind::Rust, Shape::Bevel);
    addInst(world, base * translation({0.0f, baseH + 0.010f, 0.0f}) * rotationY(0.25f * PI) *
                       scaling({innerSize, 0.020f, innerSize}),
            PAD_STEEL_TOP, InstanceKind::Rust, Shape::Bevel);

    const float edgeOff = 0.44f * outerSize;
    const float barLen = outerSize * 0.58f;
    for (int k = 0; k < 4; ++k) {
        const Mat4 side = base * rotationY(static_cast<float>(k) * 0.5f * PI);
        addInst(world, side * translation({0.0f, baseH + 0.018f, edgeOff}) * scaling({barLen, 0.026f, 0.09f}),
                trimCol, InstanceKind::Normal, Shape::Box);
    }
    if (isHeavy) {
        addInst(world, base * translation({0.0f, baseH + 0.026f, 0.0f}) *
                           scaling({innerSize * 0.72f, 0.024f, innerSize * 0.72f}),
                online ? PAD_HEAVY_GOLD : PAD_LOCKED_TRIM, InstanceKind::Rust, Shape::Cylinder);
    }

    const float boltOff = 0.36f * outerSize;
    for (float sx : {-boltOff, boltOff}) {
        for (float sz : {-boltOff, boltOff}) {
            addInst(world, base * translation({sx, baseH + 0.032f, sz}) * scaling({0.14f, 0.05f, 0.14f}),
                    GATE_RIB, InstanceKind::Rust, Shape::Cylinder);
        }
    }
    addInst(world, base * translation({0.0f, baseH + 0.028f, 0.34f * outerSize}) *
                       scaling({0.26f, 0.025f, 0.24f}),
            online ? (isHeavy ? PAD_HEAVY_GOLD : trimCol) : PAD_LOCKED_TRIM, InstanceKind::Normal, Shape::Wedge);

    const float pulse = 0.55f + 0.45f * std::sin(t * 3.4f + static_cast<float>(pad.padId) * 0.7f);
    if (!online) {
        for (int k = 0; k < 4; ++k) {
            const float a = static_cast<float>(k) * 0.5f * PI + 0.25f * PI;
            addInst(shadowless, base * translation({std::cos(a) * boltOff, baseH + 0.055f, std::sin(a) * boltOff}) *
                                    scaling({0.07f, 0.03f, 0.07f}),
                    0x383E46, InstanceKind::Emissive, Shape::Cylinder);
        }
        return;
    }

    if (st.rebuildCooldown > 0.0f) {
        drawRebuildCooldownHologram(shadowless, pad, st.rebuildCooldown, baseH, outerSize, t);
        return;
    }

    if (!st.active()) {
        const float hoverY = baseH + 0.09f + 0.035f * std::sin(t * 2.6f + static_cast<float>(pad.padId));
        const unsigned int ringCol = scaleRgbRounded(glowCol, 0.62f + 0.38f * pulse);
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, hoverY, 0.0f}, 0.52f * outerSize, 0.045f, 12, ringCol,
                        t * 0.45f, 0.55f, 0.80f);
        for (int k = 0; k < 4; ++k) {
            const float a = static_cast<float>(k) * 0.5f * PI + 0.25f * PI;
            addInst(shadowless, base * translation({std::cos(a) * boltOff, baseH + 0.06f, std::sin(a) * boltOff}) *
                                    scaling({0.08f, 0.04f, 0.08f}),
                    ringCol, InstanceKind::Emissive, Shape::Cylinder);
        }
    } else {
        const bool emp = (st.fxBits & PAD_FX_EMP) != 0u;
        const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
        const float hpRatio = st.hpMax > 0.0f ? std::clamp(st.hp / st.hpMax, 0.0f, 1.0f) : 1.0f;
        unsigned int statusCol = ONLINE_GREEN;
        if (emp) statusCol = EMP_VIOLET;
        else if (overcharge) statusCol = PAD_HEAVY_GOLD;
        else if (hpRatio < 0.35f) statusCol = WARN_RED;
        else if (hpRatio < 0.70f) statusCol = HAZARD_YELLOW;
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseH + 0.03f, 0.0f}, 0.54f * outerSize, 0.045f, 12,
                        scaleRgbRounded(statusCol, 0.75f + 0.25f * pulse), 0.0f, 0.5f, 0.86f);
    }
}

// ---------------------------------------------------------------------------------------------
// 14 Procedural 3D Structure Families & 28 Tier-3 Path A / Path B Evolutions
// ---------------------------------------------------------------------------------------------

// Helper: standard armored pedestal for Defense turrets (Lv.1 -> Lv.4 -> Lv.5 A/B -> Lv.6 Mastery).
void drawDefensePedestal(std::vector<Instance>& world, std::vector<Instance>& shadowless, const Mat4& base,
                         float topY, int tier, Tier3Branch branch, unsigned int armorCol, unsigned int accentCol,
                         bool heavyTrim = false) {
    const bool specialized = tier >= static_cast<int>(FORTRESS_BRANCH_TIER);
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    // Lower octagonal footing
    addInst(world, base * translation({0.0f, topY * 0.22f, 0.0f}) * scaling({0.92f, topY * 0.44f, 0.92f}),
            ARMOR_DARK, InstanceKind::Grate, Shape::Frustum);
    // Central swivel column
    addInst(world, base * translation({0.0f, topY * 0.64f, 0.0f}) * scaling({0.58f, topY * 0.54f, 0.58f}),
            armorCol, InstanceKind::WeaponSteel, Shape::Cylinder);
    // Swivel collar ring (Lv.5 Path A cyan / Path B gold; Lv.6 Mastery gleaming gold crown)
    unsigned int collarCol = heavyTrim ? PAD_HEAVY_GOLD : ARMOR_LIGHT;
    if (mastery) {
        collarCol = PAD_HEAVY_GOLD;
    } else if (specialized) {
        if (branch == Tier3Branch::PathA) collarCol = 0x38D6FF;
        else if (branch == Tier3Branch::PathB) collarCol = PAD_HEAVY_GOLD;
    }
    addInst(world, base * translation({0.0f, topY - 0.04f, 0.0f}) * scaling({0.74f, 0.10f, 0.74f}),
            collarCol, mastery ? InstanceKind::Gold : InstanceKind::WeaponBare, Shape::Cylinder);
    // Lv.2+: 4 diagonal buttress legs
    if (tier >= 2) {
        for (int k = 0; k < 4; ++k) {
            const Mat4 leg = base * rotationY(static_cast<float>(k) * 0.5f * PI + 0.25f * PI);
            addInst(world, leg * translation({0.0f, topY * 0.30f, 0.46f}) * rotationX(-0.42f) *
                               scaling({0.16f, topY * 0.58f, 0.18f}),
                    ARMOR_MID, InstanceKind::Rust, Shape::Bevel);
        }
    }
    // Lv.3+: reinforced mid-column collar band
    if (tier >= 3) {
        addInst(world, base * translation({0.0f, topY * 0.46f, 0.0f}) * scaling({0.68f, 0.12f, 0.68f}),
                ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Cylinder);
    }
    // Lv.4+: twin vertical armored stabilizer ribs & glowing power conduit
    if (tier >= 4) {
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, base * translation({side * 0.36f, topY * 0.62f, 0.0f}) * scaling({0.10f, topY * 0.44f, 0.22f}),
                    mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::WeaponSteel,
                    Shape::Bevel);
        }
    }
    // 6-tier indicator LED pips on front of pedestal (pip 5 = branch color, pip 6 = gold Mastery)
    const int clampedTier = std::clamp(tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const float pipStep = clampedTier > 4 ? 0.095f : 0.13f;
    for (int p = 0; p < clampedTier; ++p) {
        const float ox = (static_cast<float>(p) - 0.5f * static_cast<float>(clampedTier - 1)) * pipStep;
        unsigned int pipCol = accentCol;
        if (p + 1 == static_cast<int>(FORTRESS_MASTERY_TIER)) pipCol = PAD_HEAVY_GOLD;
        else if (p + 1 == static_cast<int>(FORTRESS_BRANCH_TIER)) {
            pipCol = (branch == Tier3Branch::PathB) ? PAD_HEAVY_GOLD : PAD_DEFENSE_GLOW;
        }
        addInst(shadowless, base * translation({ox, topY * 0.56f, 0.31f}) * scaling({0.068f, 0.048f, 0.04f}),
                pipCol, InstanceKind::Emissive, Shape::Box);
    }
}

// Helper: massive Heavy Cannon pedestal (~1.35 m high base with 4 hydraulic outriggers & 6-tier growth).
void drawHeavyPedestal(std::vector<Instance>& world, std::vector<Instance>& shadowless, const Mat4& base,
                       float topY, int tier, Tier3Branch branch, unsigned int armorCol, unsigned int accentCol) {
    const bool specialized = tier >= static_cast<int>(FORTRESS_BRANCH_TIER);
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    // Wide armored bunker plinth
    addInst(world, base * translation({0.0f, topY * 0.24f, 0.0f}) * scaling({1.78f, topY * 0.48f, 1.78f}),
            ARMOR_DARK, InstanceKind::Rust, Shape::Frustum);
    // 4 heavy hydraulic outrigger legs anchored to pad corners
    for (int k = 0; k < 4; ++k) {
        const Mat4 leg = base * rotationY(static_cast<float>(k) * 0.5f * PI + 0.25f * PI);
        addInst(world, leg * translation({0.0f, topY * 0.24f, 0.88f}) * rotationX(-0.55f) *
                           scaling({0.28f, topY * 0.68f, 0.30f}),
                armorCol, InstanceKind::WeaponSteel, Shape::Bevel);
        addInst(world, leg * translation({0.0f, 0.11f, 1.08f}) * scaling({0.38f, 0.22f, 0.38f}),
                GATE_FRAME, InstanceKind::Grate, Shape::Bevel);
        if (tier >= 3) {
            addInst(world, leg * translation({0.0f, topY * 0.40f, 0.72f}) * scaling({0.34f, 0.16f, 0.24f}),
                    mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::WeaponSteel,
                    Shape::Bevel);
        }
    }
    // Giant turret bearing ring & golden heavy collar
    addInst(world, base * translation({0.0f, topY * 0.72f, 0.0f}) * scaling({1.24f, topY * 0.46f, 1.24f}),
            armorCol, InstanceKind::WeaponSteel, Shape::Cylinder);
    unsigned int ringCol = PAD_HEAVY_GOLD;
    if (specialized && !mastery) {
        ringCol = (branch == Tier3Branch::PathB) ? PAD_HEAVY_GOLD : RAIL_BLUE;
    }
    addInst(world, base * translation({0.0f, topY - 0.06f, 0.0f}) * scaling({1.36f, 0.14f, 1.36f}),
            ringCol, InstanceKind::Gold, Shape::Cylinder);
    if (tier >= 4) {
        addInst(world, base * translation({0.0f, topY - 0.22f, 0.0f}) * scaling({1.32f, 0.08f, 1.32f}),
                mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::WeaponBare,
                Shape::Cylinder);
    }
    // Glowing power conduits on plinth sides
    for (int k = 0; k < 4; ++k) {
        const Mat4 side = base * rotationY(static_cast<float>(k) * 0.5f * PI);
        addInst(shadowless, side * translation({0.0f, topY * 0.55f, 0.66f}) * scaling({0.36f, 0.09f, 0.05f}),
                mastery ? PAD_HEAVY_GOLD : accentCol, InstanceKind::Emissive, Shape::Box);
    }
}

// --- 1. SteelBarricade (Choke / Main Base 360-degree Perimeter Wall) ---
float drawSteelBarricade(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                         const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int plateCol = tintArmor(ARMOR_DARK, tier, st.branch, anim.hitFlash, overcharge);

    if (isMainBaseWallPadDef(pad.sectorId, pad.padType)) {
        // Full 360-degree armored perimeter fortress wall enclosing the Main Command Base on all 4 sides.
        const float r = FORTRESS_MAIN_BASE_WALL_HALF_EXTENT;
        const float w = 2.0f * r - 0.16f;
        const float h = pathA ? (mastery ? 2.15f : 2.02f) : (tier >= 4 ? 1.88f : (tier >= 2 ? 1.78f : 1.68f));
        const float thick = pathA ? 0.58f : (tier >= 3 ? 0.52f : 0.46f);
        const float slitY = h * 0.62f;
        const float slitH = 0.22f;
        const float topH = std::max(0.24f, h - (slitY + slitH));

        // 4 armored corner bastion pillars sealing every corner seamlessly
        const float pillarW = thick + 0.24f;
        for (float sx : {-r, r}) {
            for (float sz : {-r, r}) {
                const Vec3 cp = pad.pos + Vec3{sx, baseY, sz};
                addInst(world, translation(cp + Vec3{0.0f, (h + 0.18f) * 0.5f, 0.0f}) *
                                   scaling({pillarW, h + 0.18f, pillarW}),
                        plateCol, InstanceKind::WeaponSteel, Shape::Bevel);
                addInst(world, translation(cp + Vec3{0.0f, h + 0.24f, 0.0f}) *
                                   scaling({pillarW * 0.88f, 0.12f, pillarW * 0.88f}),
                        mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::Rust,
                        Shape::Bevel);
                if (pathB) {
                    addInst(shadowless, translation(cp + Vec3{0.0f, h + 0.36f, 0.0f}) * scaling({0.22f, 0.16f, 0.22f}),
                            mastery ? PAD_HEAVY_GOLD : EMP_CYAN, InstanceKind::Emissive, Shape::Cylinder);
                }
            }
        }

        // 4 full perimeter wall faces (N/S/E/W)
        for (int sideIdx = 0; sideIdx < 4; ++sideIdx) {
            const float faceYaw = static_cast<float>(sideIdx) * 0.5f * PI;
            const Mat4 face = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(faceYaw) *
                              translation({0.0f, 0.0f, r});

            // Lower armored bulkhead + upper brow with embrasure firing slit
            addInst(world, face * translation({0.0f, slitY * 0.5f, 0.0f}) * scaling({w, slitY, thick}),
                    hull, InstanceKind::Corrugated, Shape::Bevel);
            addInst(world, face * translation({0.0f, slitY + slitH + topH * 0.5f, 0.0f}) * scaling({w, topH, thick}),
                    hull, InstanceKind::WeaponSteel, Shape::Bevel);
            for (float px : {-0.32f * w, 0.32f * w}) {
                addInst(world, face * translation({px, slitY + slitH * 0.5f, 0.0f}) *
                                   scaling({0.36f, slitH + 0.04f, thick}),
                        plateCol, InstanceKind::Rust, Shape::Bevel);
            }
            // Outer wedge glacis ribs
            for (float bx : {-0.34f * w, 0.0f, 0.34f * w}) {
                addInst(world, face * translation({bx, 0.18f, thick * 0.62f}) * scaling({0.34f, 0.36f, 0.28f}),
                        plateCol, InstanceKind::Grate, Shape::Wedge);
            }

            if (tier >= 2) {
                for (float rx : {-0.32f * w, 0.0f, 0.32f * w}) {
                    addInst(world, face * translation({rx, slitY * 0.48f, thick * 0.54f}) *
                                       scaling({w * 0.26f, slitY * 0.72f, 0.08f}),
                            ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Bevel);
                }
                constexpr int STRIPES = 8;
                const float sw = (w - 0.30f) / static_cast<float>(STRIPES);
                for (int i = 0; i < STRIPES; ++i) {
                    const float lx = -0.5f * (w - 0.30f) + (static_cast<float>(i) + 0.5f) * sw;
                    addInst(world, face * translation({lx, 0.14f, thick * 0.56f}) * scaling({sw - 0.02f, 0.16f, 0.04f}),
                            (i % 2 == 0) ? HAZARD_YELLOW : HAZARD_BLACK, InstanceKind::Normal, Shape::Box);
                }
            }

            if (pathA) {
                addInst(world, face * translation({0.0f, h + 0.11f, 0.03f}) * scaling({w * 0.92f, 0.20f, thick * 0.88f}),
                        mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::WeaponSteel,
                        Shape::Wedge);
                const Mat4 em = face * translation({0.0f, slitY + slitH * 0.5f, 0.06f});
                addInst(world, em * scaling({mastery ? 0.54f : 0.42f, 0.18f, 0.44f}), BARREL_STEEL,
                        InstanceKind::WeaponSteel, Shape::Bevel);
                if (mastery) {
                    for (float bx : {-0.12f, 0.12f}) {
                        addBarrelZ(world, em, bx, 0.0f, 0.28f, 0.085f, 0.38f, BARREL_BARE, InstanceKind::WeaponBare);
                        addInst(shadowless, em * translation({bx, 0.0f, 0.48f}) * scaling({0.09f, 0.09f, 0.08f}),
                                anim.fireFlash > 0.05f ? RAIL_WHITE : RAIL_BLUE, InstanceKind::Emissive, Shape::Cylinder);
                    }
                } else {
                    addBarrelZ(world, em, 0.0f, 0.0f, 0.28f, 0.09f, 0.34f, BARREL_BARE, InstanceKind::WeaponBare);
                    addInst(shadowless, em * translation({0.0f, 0.0f, 0.44f}) * scaling({0.10f, 0.10f, 0.08f}),
                            anim.fireFlash > 0.05f ? RAIL_WHITE : RAIL_BLUE, InstanceKind::Emissive, Shape::Cylinder);
                }
            }

            if (pathB) {
                const int halfRibs = mastery ? 3 : 2;
                const float ribStep = w * (mastery ? 0.13f : 0.19f);
                for (int ri = -halfRibs; ri <= halfRibs; ++ri) {
                    const float lx = static_cast<float>(ri) * ribStep;
                    addInst(world, face * translation({lx, h * 0.52f, thick * 0.58f}) * scaling({0.10f, h * 0.88f, 0.12f}),
                            COPPER_COIL, InstanceKind::Copper, Shape::Cylinder);
                    addInst(shadowless, face * translation({lx, h + 0.08f, thick * 0.58f}) * scaling({0.14f, 0.12f, 0.14f}),
                            mastery ? PAD_HEAVY_GOLD : EMP_CYAN, InstanceKind::Emissive, Shape::Cylinder);
                }
                for (int ai = -halfRibs; ai < halfRibs; ++ai) {
                    const float x0 = static_cast<float>(ai) * ribStep;
                    const float x1 = static_cast<float>(ai + 1) * ribStep;
                    const float ay = 0.50f + 0.55f * hash01(static_cast<float>(sideIdx * 11 + ai), std::floor(t * 14.0f));
                    const Vec3 p0 = transformPoint(face, {x0, ay, thick * 0.68f});
                    const Vec3 p1 = transformPoint(face, {x1, ay + 0.12f, thick * 0.68f});
                    addElectricArc(shadowless, p0, p1, 4, anim.fireFlash > 0.05f ? 0.18f : (mastery ? 0.12f : 0.08f),
                                   anim.fireFlash > 0.05f ? 0.048f : (mastery ? 0.030f : 0.022f), EMP_CYAN, t,
                                   static_cast<float>(sideIdx * 17 + ai));
                }
            }
        }
        return h + 0.55f;
    }

    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    const float w = pathA ? (mastery ? 2.80f : 2.65f) : (tier >= 4 ? 2.52f : (tier >= 2 ? 2.36f : 2.15f));
    const float h = pathA ? (mastery ? 1.98f : 1.88f) : (tier >= 4 ? 1.64f : (tier >= 2 ? 1.46f : 1.24f));
    const float thick = pathA ? 0.54f : (tier >= 3 ? 0.48f : (tier >= 2 ? 0.42f : 0.36f));

    // Lower solid armored bulkhead + upper brow with central firing embrasure slit
    const float slitY = h * 0.62f;
    const float slitH = 0.22f;
    addInst(world, base * translation({0.0f, slitY * 0.5f, 0.0f}) * scaling({w, slitY, thick}),
            hull, InstanceKind::Corrugated, Shape::Bevel);
    const float topH = std::max(0.24f, h - (slitY + slitH));
    addInst(world, base * translation({0.0f, slitY + slitH + topH * 0.5f, 0.0f}) * scaling({w, topH, thick}),
            hull, InstanceKind::WeaponSteel, Shape::Bevel);
    // Side pillars framing the firing slit
    for (float sx : {-0.5f * w + 0.22f, 0.5f * w - 0.22f}) {
        addInst(world, base * translation({sx, slitY + slitH * 0.5f, 0.0f}) * scaling({0.44f, slitH + 0.04f, thick}),
                plateCol, InstanceKind::Rust, Shape::Bevel);
    }
    // Rear & front diagonal buttress braces
    for (float sx : {-0.34f * w, 0.34f * w}) {
        addInst(world, base * translation({sx, h * 0.28f, -thick * 0.68f}) * rotationX(0.45f) *
                           scaling({0.22f, h * 0.62f, 0.20f}),
                plateCol, InstanceKind::Rust, Shape::Bevel);
        addInst(world, base * translation({sx, 0.16f, thick * 0.65f}) * scaling({0.28f, 0.32f, 0.26f}),
                plateCol, InstanceKind::Grate, Shape::Wedge);
    }

    // Lv.2+: bolted reactive outer armor plates + yellow-black chevron hazard stripe
    if (tier >= 2) {
        for (float sx : {-0.30f * w, 0.0f, 0.30f * w}) {
            addInst(world, base * translation({sx, slitY * 0.48f, thick * 0.54f}) *
                               scaling({w * 0.26f, slitY * 0.72f, 0.08f}),
                    ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Bevel);
        }
        constexpr int STRIPES = 6;
        const float sw = (w - 0.20f) / static_cast<float>(STRIPES);
        for (int i = 0; i < STRIPES; ++i) {
            const float lx = -0.5f * (w - 0.20f) + (static_cast<float>(i) + 0.5f) * sw;
            addInst(world, base * translation({lx, 0.14f, thick * 0.56f}) * scaling({sw - 0.02f, 0.16f, 0.04f}),
                    (i % 2 == 0) ? HAZARD_YELLOW : HAZARD_BLACK, InstanceKind::Normal, Shape::Box);
        }
    }

    // Lv.3 Path A: Mega Armor Wall (angled side wing shields + sloped glacis + glowing mini-laser emitter in slit)
    if (pathA) {
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, base * translation({side * (0.5f * w + 0.22f), h * 0.46f, 0.18f}) *
                               rotationY(side * -0.42f) * scaling({0.62f, h * 0.90f, 0.26f}),
                    ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Bevel);
        }
        // Top sloped armor crest (gilded on Lv.6 Mastery)
        addInst(world, base * translation({0.0f, h + 0.12f, 0.04f}) * scaling({w * 0.86f, 0.22f, thick * 0.85f}),
                mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::WeaponSteel,
                Shape::Wedge);
        // Embedded embrasure mini-laser turret pod (twin-pulse barrels at Lv.6 Mastery!)
        const Mat4 em = base * translation({0.0f, slitY + slitH * 0.5f, 0.06f});
        addInst(world, em * scaling({mastery ? 0.54f : 0.42f, 0.18f, 0.44f}), BARREL_STEEL, InstanceKind::WeaponSteel,
                Shape::Bevel);
        if (mastery) {
            for (float bx : {-0.12f, 0.12f}) {
                addBarrelZ(world, em, bx, 0.0f, 0.28f, 0.085f, 0.38f, BARREL_BARE, InstanceKind::WeaponBare);
                addInst(shadowless, em * translation({bx, 0.0f, 0.48f}) * scaling({0.09f, 0.09f, 0.08f}),
                        anim.fireFlash > 0.05f ? RAIL_WHITE : RAIL_BLUE, InstanceKind::Emissive, Shape::Cylinder);
            }
        } else {
            addBarrelZ(world, em, 0.0f, 0.0f, 0.28f, 0.09f, 0.34f, BARREL_BARE, InstanceKind::WeaponBare);
            const unsigned int laserCol = anim.fireFlash > 0.05f ? RAIL_WHITE : RAIL_BLUE;
            addInst(shadowless, em * translation({0.0f, 0.0f, 0.44f}) * scaling({0.10f, 0.10f, 0.08f}), laserCol,
                    InstanceKind::Emissive, Shape::Cylinder);
        }
        if (anim.fireFlash > 0.05f) {
            const Vec3 muzzle = transformPoint(em, {0.0f, 0.0f, 0.48f});
            const Vec3 fwd = lookDirection(st.yaw, st.pitch);
            addBeam(shadowless, muzzle, muzzle + fwd * (mastery ? 11.0f : 8.5f), mastery ? 0.075f : 0.055f, RAIL_BLUE);
        }
    }

    // Lv.5-6 Path B: High-Voltage Shockwall (copper Tesla ribs + blue electric arcs across front face)
    if (pathB) {
        const int halfRibs = mastery ? 3 : 2;
        const float ribStep = w * (mastery ? 0.14f : 0.20f);
        for (int r = -halfRibs; r <= halfRibs; ++r) {
            const float lx = static_cast<float>(r) * ribStep;
            addInst(world, base * translation({lx, h * 0.52f, thick * 0.58f}) * scaling({0.10f, h * 0.88f, 0.12f}),
                    COPPER_COIL, InstanceKind::Copper, Shape::Cylinder);
            addInst(shadowless, base * translation({lx, h + 0.08f, thick * 0.58f}) * scaling({0.14f, 0.12f, 0.14f}),
                    mastery ? PAD_HEAVY_GOLD : EMP_CYAN, InstanceKind::Emissive, Shape::Cylinder);
        }
        // Crackling blue electric arcs spanning the copper ribs
        for (int a = -halfRibs; a < halfRibs; ++a) {
            const float x0 = static_cast<float>(a) * ribStep;
            const float x1 = static_cast<float>(a + 1) * ribStep;
            const float ay = 0.45f + 0.55f * hash01(static_cast<float>(a + pad.padId), std::floor(t * 14.0f));
            const Vec3 p0 = transformPoint(base, {x0, ay, thick * 0.68f});
            const Vec3 p1 = transformPoint(base, {x1, ay + 0.12f, thick * 0.68f});
            addElectricArc(shadowless, p0, p1, 4, anim.fireFlash > 0.05f ? 0.18f : (mastery ? 0.12f : 0.08f),
                           anim.fireFlash > 0.05f ? 0.048f : (mastery ? 0.030f : 0.022f), EMP_CYAN, t,
                           static_cast<float>(pad.padId * 13 + a));
        }
    }
    return h + 0.35f;
}

// --- 2. FloorTrap (Choke) ---
float drawFloorTrap(std::vector<Instance>& world, std::vector<Instance>& shadowless, std::vector<SoftParticle>& soft,
                    const PadDef& pad, const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t,
                    bool thermal) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int frameCol = tintArmor(ARMOR_DARK, tier, st.branch, anim.hitFlash, overcharge);
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    const float span = mastery ? 2.02f : (tier >= static_cast<int>(FORTRESS_BRANCH_TIER) ? 1.88f : (tier >= 3 ? 1.74f : (tier == 2 ? 1.60f : 1.46f)));
    const float pulse = 0.55f + 0.45f * std::sin(t * 5.0f + static_cast<float>(pad.padId));

    // Raised armored floor emitter chassis + grill bars
    addInst(world, base * translation({0.0f, 0.055f, 0.0f}) * scaling({span, 0.11f, span}),
            frameCol, InstanceKind::Grate, Shape::Bevel);
    const unsigned int coreGlow = pathA ? CRYO_ICE : (pathB ? FIRE_ORANGE : PAD_CHOKE_GLOW);
    const float glowBoost = anim.fireFlash > 0.05f ? 1.0f : (0.65f + 0.35f * pulse);
    addInst(shadowless, base * translation({0.0f, 0.115f, 0.0f}) * scaling({span * 0.72f, 0.025f, span * 0.72f}),
            scaleRgbRounded(coreGlow, glowBoost), InstanceKind::Emissive, Shape::Box);

    // Steel protective grate ribs over glowing emitter deck
    for (int g = -2; g <= 2; ++g) {
        const float off = static_cast<float>(g) * (span * 0.16f);
        addInst(world, base * translation({off, 0.135f, 0.0f}) * scaling({0.07f, 0.035f, span * 0.78f}),
                ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Box);
    }

    // Lv.2+: corner capacitor emitter nodules
    if (tier >= 2) {
        const float co = span * 0.44f;
        for (float sx : {-co, co}) {
            for (float sz : {-co, co}) {
                addInst(world, base * translation({sx, 0.14f, sz}) * scaling({0.22f, 0.22f, 0.22f}),
                        ARMOR_MID, InstanceKind::WeaponSteel, Shape::Frustum);
                addInst(shadowless, base * translation({sx, 0.27f, sz}) * scaling({0.10f, 0.06f, 0.10f}),
                        coreGlow, InstanceKind::Emissive, Shape::Cylinder);
            }
        }
    }

    // Lv.3 Path A: Cryo Stasis Grid (blue ice crystal spires + stasis ring + frost mist)
    if (pathA) {
        const float co = span * 0.44f;
        for (int k = 0; k < 4; ++k) {
            const float a = static_cast<float>(k) * 0.5f * PI + 0.25f * PI;
            const Mat4 sp = base * translation({std::cos(a) * co, 0.32f, std::sin(a) * co});
            addInst(shadowless, sp * scaling({0.16f, 0.44f, 0.16f}), CRYO_ICE, InstanceKind::Emissive, Shape::Cone);
            addInst(shadowless, sp * translation({0.0f, 0.08f, 0.0f}) * scaling({0.09f, 0.28f, 0.09f}), CRYO_CORE,
                    InstanceKind::Emissive, Shape::Cone);
        }
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.22f, 0.0f}, span * 0.62f, 0.045f, 12,
                        scaleRgbRounded(CRYO_ICE, 0.75f + 0.25f * pulse), -t * 0.8f, 0.6f, 0.82f);
        if (!thermal) {
            float frostRgb[3];
            linearFrom(CRYO_CORE, frostRgb);
            for (int m = 0; m < 3; ++m) {
                const float ang = t * 0.9f + static_cast<float>(m) * 2.094f;
                const Vec3 mp = pad.pos + Vec3{std::cos(ang) * 0.55f, baseY + 0.28f, std::sin(ang) * 0.55f};
                soft.push_back(makeSoftParticle(translation(mp) * scaling({1.1f, 0.45f, 1.1f}), frostRgb, 0.22f, 0.35f,
                                                0.18f, 0.75f, static_cast<float>(pad.padId * 5 + m)));
            }
        }
    }

    // Lv.3 Path B: Thermite Armor-Breaker (glowing orange slag bars + canisters + rising heat shimmer)
    if (pathB) {
        for (int b = -2; b <= 2; ++b) {
            const float off = static_cast<float>(b) * (span * 0.16f);
            addInst(shadowless, base * translation({0.0f, 0.145f, off}) * scaling({span * 0.76f, 0.03f, 0.06f}),
                    scaleRgbRounded(FIRE_CORE, 0.78f + 0.22f * pulse), InstanceKind::Emissive, Shape::Box);
        }
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, base * translation({side * span * 0.48f, 0.24f, 0.0f}) * rotationX(0.5f * PI) *
                               scaling({0.20f, 0.74f, 0.20f}),
                    0xB83218u, InstanceKind::Rust, Shape::Cylinder);
        }
        float heatRgb[3];
        linearFrom(FIRE_ORANGE, heatRgb);
        for (int m = 0; m < 3; ++m) {
            const float cyc = std::fmod(t * 1.4f + static_cast<float>(m) * 0.33f, 1.0f);
            const Vec3 mp = pad.pos + Vec3{(hash01(static_cast<float>(m), 3.1f) - 0.5f) * 1.1f,
                                           baseY + 0.18f + cyc * 0.75f,
                                           (hash01(static_cast<float>(m), 7.7f) - 0.5f) * 1.1f};
            soft.push_back(makeSoftParticle(translation(mp) * scaling({0.65f, 0.55f, 0.65f}), heatRgb,
                                            0.26f * (1.0f - cyc), 0.85f, 0.55f, 0.80f, static_cast<float>(m * 9)));
        }
    }
    return 0.75f;
}

// --- 3. MineLaserBarrier (Choke) ---
float drawMineLaserBarrier(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                           const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int pylonCol = tintArmor(ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);

    const float halfSpan = pathA ? (mastery ? 1.28f : 1.18f) : (tier >= 3 ? 1.08f : (tier >= 2 ? 1.00f : 0.90f));
    const float pylonH = pathA ? (mastery ? 1.92f : 1.72f) : (tier >= 4 ? 1.48f : (tier >= 2 ? 1.28f : 1.02f));
    const float pulse = 0.65f + 0.35f * std::sin(t * 7.5f + static_cast<float>(pad.padId));

    // Twin armored side pylons flanking the choke
    for (float side : {-1.0f, 1.0f}) {
        const Mat4 py = base * translation({side * halfSpan, 0.0f, 0.0f});
        addInst(world, py * translation({0.0f, 0.14f, 0.0f}) * scaling({0.38f, 0.28f, 0.42f}),
                ARMOR_DARK, InstanceKind::Grate, Shape::Frustum);
        addInst(world, py * translation({0.0f, pylonH * 0.52f, 0.0f}) * scaling({0.24f, pylonH, 0.26f}),
                pylonCol, InstanceKind::WeaponSteel, Shape::Bevel);
        addInst(shadowless, py * translation({0.0f, pylonH + 0.08f, 0.0f}) * scaling({0.14f, 0.10f, 0.14f}),
                scaleRgbRounded(mastery ? PAD_HEAVY_GOLD : (pathA ? CRYO_ICE : LASER_RED), pulse),
                InstanceKind::Emissive, Shape::Cylinder);
    }

    // Horizontal tripwire / Plasma Laser Grid beams between the pylons (Lv.4: 3, Lv.5-A: 4, Lv.6-A: 5)
    const int beamCount = pathA ? (mastery ? 5 : 4) : (tier >= 4 ? 3 : (tier >= 2 ? 2 : 1));
    for (int b = 0; b < beamCount; ++b) {
        const float by = 0.30f + static_cast<float>(b) * (pathA ? (mastery ? 0.34f : 0.38f) : 0.40f);
        const Vec3 p0 = transformPoint(base, {-halfSpan + 0.10f, by, 0.0f});
        const Vec3 p1 = transformPoint(base, {halfSpan - 0.10f, by, 0.0f});
        const unsigned int bCol = pathA ? ((b % 2 == 0) ? LASER_RED : CRYO_ICE) : LASER_RED;
        const float thick = pathA ? (anim.fireFlash > 0.05f ? 0.070f : (mastery ? 0.050f : 0.040f)) : 0.020f;
        addBeam(shadowless, p0, p1, thick, scaleRgbRounded(bCol, 0.78f + 0.22f * pulse));
    }

    // Lv.5-6 Path B: Auto-Claymore Dispenser (armored launcher boxes + 3/5 directional Claymores)
    if (pathB) {
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, base * translation({side * halfSpan, 0.72f, 0.14f}) * scaling({0.34f, 0.42f, 0.36f}),
                    mastery ? PAD_HEAVY_GOLD : ARMOR_OLIVE,
                    mastery ? InstanceKind::Gold : InstanceKind::WeaponPolymer, Shape::Bevel);
        }
        const int halfMines = mastery ? 2 : 1;
        for (int m = -halfMines; m <= halfMines; ++m) {
            const float mx = static_cast<float>(m) * (mastery ? 0.42f : 0.56f);
            const float mz = (m == 0) ? 0.36f : 0.18f;
            const float myaw = static_cast<float>(m) * 0.20f;
            const Mat4 cm = base * translation({mx, 0.14f, mz}) * rotationY(myaw);
            addInst(world, cm * scaling({0.28f, 0.18f, 0.09f}), ARMOR_OLIVE, InstanceKind::WeaponPolymer, Shape::Bevel);
            const Vec3 c0 = transformPoint(cm, {0.0f, 0.04f, 0.05f});
            const Vec3 cL = transformPoint(cm, {-0.45f, 0.04f, 1.65f});
            const Vec3 cR = transformPoint(cm, {0.45f, 0.04f, 1.65f});
            addBeam(shadowless, c0, cL, 0.012f, LASER_RED);
            addBeam(shadowless, c0, cR, 0.012f, LASER_RED);
        }
    }
    return pylonH + 0.35f;
}

// --- 4. TwinAutocannon (Defense) ---
float drawTwinAutocannon(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                         const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int accent = tierAccentColor(tier, st.branch, PAD_DEFENSE_GLOW);

    const float pivotY = tier >= 3 ? 1.24f : (tier >= 2 ? 1.16f : 1.06f);
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawDefensePedestal(world, shadowless, base, pivotY - 0.10f, tier, st.branch, hull, accent);

    const Mat4 head = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw) * rotationX(-st.pitch);
    const float kick = anim.recoil * 0.16f;
    const float kickAlt = anim.recoilAlt * 0.16f;

    // Armored turret receiver & top sensor optic
    const float bodyW = pathA ? 0.86f : (pathB ? 0.82f : (tier >= 2 ? 0.72f : 0.62f));
    addInst(world, head * scaling({bodyW, 0.44f, 0.92f}), hull, InstanceKind::WeaponSteel, Shape::Bevel);
    addInst(world, head * translation({0.0f, 0.30f, -0.08f}) * scaling({0.34f, 0.18f, 0.42f}),
            ARMOR_DARK, InstanceKind::WeaponPolymer, Shape::Bevel);
    addInst(shadowless, head * translation({0.0f, 0.30f, 0.15f}) * scaling({0.18f, 0.08f, 0.04f}),
            accent, InstanceKind::Emissive, Shape::Box);

    // Side ammo feed drums (larger on Lv.2+ & Quad Shredder)
    const float drumOff = 0.5f * bodyW + 0.12f;
    for (float side : {-1.0f, 1.0f}) {
        addInst(world, head * translation({side * drumOff, -0.04f, -0.10f}) *
                           scaling({tier >= 2 ? 0.24f : 0.16f, tier >= 2 ? 0.36f : 0.28f, pathA ? 0.56f : 0.40f}),
                pathB ? 0x6E4C24u : ARMOR_OLIVE, InstanceKind::Rust, Shape::Bevel);
    }

    // Barrels: Lv.1-2 twin, Lv.3-A Quad-Shredder (4 barrels), Lv.3-B AP-Explosive Buster (heavy twin cannons + muzzle brakes)
    if (pathA) {
        constexpr float BX[4] = {-0.26f, 0.26f, -0.26f, 0.26f};
        constexpr float BY[4] = {0.10f, 0.10f, -0.10f, -0.10f};
        for (int b = 0; b < 4; ++b) {
            const float k = (b % 2 == 0) ? kick : kickAlt;
            addBarrelZ(world, head, BX[b], BY[b], 0.86f - k, 0.095f, 1.05f, BARREL_STEEL);
            addBarrelZ(world, head, BX[b], BY[b], 1.36f - k, 0.12f, 0.14f, BARREL_BARE, InstanceKind::WeaponBare);
        }
        // Cooling vents along quad shroud (gilded jacket on Lv.6 Mastery)
        addInst(shadowless, head * translation({0.0f, 0.0f, 0.50f}) * scaling({0.64f, 0.24f, 0.05f}),
                scaleRgbRounded(mastery ? PAD_HEAVY_GOLD : PAD_DEFENSE_GLOW, 0.62f + 0.38f * anim.fireFlash),
                InstanceKind::Emissive, Shape::Box);
        if (mastery) {
            addInst(world, head * translation({0.0f, 0.26f, 0.42f}) * scaling({0.70f, 0.08f, 0.44f}),
                    PAD_HEAVY_GOLD, InstanceKind::Gold, Shape::Bevel);
        }
    } else if (pathB) {
        // Heavy front sloped mantlet + twin thick 30mm barrels with perforated brakes
        addInst(world, head * translation({0.0f, 0.02f, 0.48f}) * scaling({0.78f, 0.42f, 0.22f}),
                ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Wedge);
        for (int b = 0; b < 2; ++b) {
            const float sx = (b == 0) ? -0.22f : 0.22f;
            const float k = (b == 0) ? kick : kickAlt;
            addBarrelZ(world, head, sx, 0.02f, 0.96f - k, 0.145f, 1.18f, BARREL_STEEL);
            addInst(world, head * translation({sx, 0.02f, 1.54f - k}) * scaling({0.20f, 0.16f, 0.24f}),
                    PAD_HEAVY_GOLD, InstanceKind::Gold, Shape::Bevel);
        }
    } else {
        const float bLen = tier >= 2 ? 1.04f : 0.88f;
        for (int b = 0; b < 2; ++b) {
            const float sx = (b == 0) ? -0.18f : 0.18f;
            const float k = (b == 0) ? kick : kickAlt;
            addBarrelZ(world, head, sx, 0.02f, 0.46f + 0.5f * bLen - k, 0.105f, bLen, BARREL_STEEL);
            if (tier >= 2) {
                addBarrelZ(world, head, sx, 0.02f, 0.46f + bLen - k, 0.135f, 0.14f, BARREL_BARE, InstanceKind::WeaponBare);
            }
        }
    }

    // Per-barrel muzzle flash synced 1:1 with exact barrel tips, recoil kick, tracers, and sparks.
    const int barrelCount = pathA ? 4 : 2;
    for (int b = 0; b < barrelCount; ++b) {
        const float bf = anim.barrelFlash[b];
        if (bf <= 0.06f) continue;
        const Vec3 tip = twinAutocannonMuzzleLocal(tier, st.branch, b);
        const float k = (b % 2 == 0) ? kick : kickAlt;
        const float fs = 0.16f * bf;
        const Mat4 mPos = head * translation({tip.x, tip.y, tip.z - k + 0.04f}) * rotationZ(t * 28.0f + static_cast<float>(b) * 1.4f);
        addInst(shadowless, mPos * scaling({fs * 2.1f, fs * 0.72f, fs * 1.35f}),
                pathB ? FIRE_ORANGE : FIRE_CORE, InstanceKind::Emissive, Shape::Bevel);
        addInst(shadowless, mPos * scaling({fs * 0.72f, fs * 2.1f, fs * 1.15f}),
                FIRE_CORE, InstanceKind::Emissive, Shape::Bevel);
    }
    return pivotY + 0.65f;
}

// --- 5. InfernoThrower (Defense) ---
float drawInfernoThrower(std::vector<Instance>& world, std::vector<Instance>& shadowless, std::vector<SoftParticle>& soft,
                         const PadDef& pad, const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t,
                         bool thermal) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int tankCol = pathB ? 0xD2EBF5u : (pathA ? 0xD93818u : 0xC8521Cu);
    const unsigned int flameCol = pathB ? CRYO_ICE : FIRE_ORANGE;
    const unsigned int coreCol = pathB ? CRYO_CORE : FIRE_CORE;

    const float pivotY = 1.10f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawDefensePedestal(world, shadowless, base, pivotY - 0.10f, tier, st.branch, hull, flameCol);

    const Mat4 head = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw) * rotationX(-st.pitch);
    // Main projector housing
    addInst(world, head * scaling({0.64f, 0.44f, 0.78f}), hull, InstanceKind::WeaponSteel, Shape::Bevel);

    // Pressurized fuel / liquid-nitrogen tanks on rear/sides
    const int tankCount = tier >= 2 ? 2 : 1;
    for (int k = 0; k < tankCount; ++k) {
        const float tx = (tankCount == 1) ? 0.0f : ((k == 0) ? -0.34f : 0.34f);
        addInst(world, head * translation({tx, 0.16f, -0.44f}) * rotationX(0.5f * PI) * scaling({0.30f, 0.68f, 0.30f}),
                tankCol, pathB ? InstanceKind::Chrome : InstanceKind::Rust, Shape::Cylinder);
        addInst(shadowless, head * translation({tx, 0.16f, -0.78f}) * scaling({0.14f, 0.14f, 0.05f}),
                flameCol, InstanceKind::Emissive, Shape::Cylinder);
    }

    // Nozzles: dual spreader nozzles on Path A Napalm Rain, cryo dish cone on Path B, single heavy nozzle on Lv.1-2
    if (pathA) {
        for (float sx : {-0.20f, 0.20f}) {
            addBarrelZ(world, head, sx, 0.0f, 0.78f, 0.16f, 0.86f, BARREL_STEEL);
            addInst(world, head * translation({sx, 0.0f, 1.22f}) * rotationX(0.5f * PI) * scaling({0.26f, 0.18f, 0.26f}),
                    COPPER_COIL, InstanceKind::Copper, Shape::Frustum);
            addInst(shadowless, head * translation({sx, 0.0f, 1.32f}) * scaling({0.14f, 0.14f, 0.12f}),
                    FIRE_CORE, InstanceKind::Emissive, Shape::Cone);
        }
        // Subtle molten orange glow on pad beneath Napalm Rain
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.06f, 0.0f}, 0.98f, 0.05f, 10, FIRE_ORANGE, t * 0.8f);
    } else if (pathB) {
        addBarrelZ(world, head, 0.0f, 0.0f, 0.74f, 0.22f, 0.80f, 0x8CA6B8u, InstanceKind::Chrome);
        addInst(world, head * translation({0.0f, 0.0f, 1.18f}) * rotationX(-0.5f * PI) * scaling({0.48f, 0.24f, 0.48f}),
                CRYO_ICE, InstanceKind::Glass, Shape::Frustum);
        addInst(shadowless, head * translation({0.0f, 0.0f, 1.24f}) * scaling({0.24f, 0.24f, 0.08f}),
                CRYO_CORE, InstanceKind::Emissive, Shape::Cylinder);
    } else {
        addBarrelZ(world, head, 0.0f, 0.0f, 0.74f, 0.17f, 0.82f, BARREL_STEEL);
        addInst(shadowless, head * translation({0.0f, -0.06f, 1.18f}) * scaling({0.10f, 0.10f, 0.14f}),
                FIRE_CORE, InstanceKind::Emissive, Shape::Cone);
    }

    // Active flame jet / cryo frost cone when firing!
    if (anim.fireFlash > 0.06f) {
        const Vec3 nozzle = transformPoint(head, {0.0f, 0.0f, 1.30f});
        const Vec3 fwd = lookDirection(st.yaw, st.pitch);
        const float coneLen = (pathB ? 5.6f : 5.2f) * (mastery ? 1.22f : 1.0f);
        addBeam(shadowless, nozzle, nozzle + fwd * (coneLen * 0.45f), 0.18f * anim.fireFlash, coreCol);
        if (!thermal || !pathB) {
            float jetRgb[3];
            linearFrom(flameCol, jetRgb);
            for (int k = 0; k < 5; ++k) {
                const float u = (static_cast<float>(k) + 0.5f) / 5.0f;
                const Vec3 p = nozzle + fwd * (u * coneLen) + Vec3{0.0f, 0.15f * u, 0.0f};
                const float r = (0.32f + 0.95f * u) * anim.fireFlash;
                soft.push_back(makeSoftParticle(translation(p) * scaling({r * 2.0f, r * 1.6f, r * 2.0f}), jetRgb,
                                                0.45f * (1.0f - 0.5f * u), pathB ? 0.45f : 0.95f,
                                                pathB ? 0.25f : 0.65f, 0.75f, t * 4.0f + static_cast<float>(k * 7)));
            }
        }
    }
    return pivotY + 0.72f;
}

// --- 6. TeslaCoil (Defense) ---
float drawTeslaCoil(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                    const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_DARK, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int arcCol = pathB ? EMP_VIOLET : EMP_CYAN;

    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    const float towerH = pathA ? (mastery ? 2.68f : 2.45f) : (tier >= 4 ? 2.28f : (tier >= 2 ? 2.08f : 1.85f));
    const float pulse = 0.62f + 0.38f * std::sin(t * 8.0f + static_cast<float>(pad.padId));

    // Heavy insulated transformer plinth
    addInst(world, base * translation({0.0f, 0.28f, 0.0f}) * scaling({1.02f, 0.56f, 1.02f}),
            hull, InstanceKind::Grate, Shape::Frustum);
    // Main vertical copper coil core + insulator rings
    addInst(world, base * translation({0.0f, towerH * 0.52f, 0.0f}) * scaling({0.34f, towerH * 0.85f, 0.34f}),
            COPPER_COIL, InstanceKind::Copper, Shape::Cylinder);
    const int ringCount = std::clamp(2 + tier, 3, 6);
    for (int r = 0; r < ringCount; ++r) {
        const float ry = 0.62f + static_cast<float>(r) * ((towerH - 0.95f) / static_cast<float>(std::max(ringCount - 1, 1)));
        addInst(world, base * translation({0.0f, ry, 0.0f}) * scaling({0.58f, 0.08f, 0.58f}),
                mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::Chrome,
                Shape::Cylinder);
    }

    if (pathA) {
        // Storm Coil: 2 flank spires at Lv.5, 4 cross-formation storm spires at Lv.6 Mastery (9-target chain!)
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + towerH, 0.0f}, mastery ? 0.50f : 0.42f, 0.085f, 12,
                        scaleRgbRounded(EMP_CYAN, pulse), t * 2.2f);
        addInst(shadowless, base * translation({0.0f, towerH, 0.0f}) * scaling({0.34f, 0.26f, 0.34f}),
                RAIL_WHITE, InstanceKind::Emissive, Shape::Cylinder);
        const Vec3 centerTop = pad.pos + Vec3{0.0f, baseY + towerH, 0.0f};
        const int flankCount = mastery ? 4 : 2;
        for (int fIdx = 0; fIdx < flankCount; ++fIdx) {
            const float ang = static_cast<float>(fIdx) * (2.0f * PI / static_cast<float>(flankCount));
            const Mat4 fl = base * rotationY(ang) * translation({0.56f, 0.95f, 0.0f}) * rotationZ(-0.24f);
            addInst(world, fl * scaling({0.20f, 1.28f, 0.20f}), COPPER_COIL, InstanceKind::Copper, Shape::Cylinder);
            const Vec3 tip = transformPoint(fl, {0.0f, 0.68f, 0.0f});
            addInst(shadowless, translation(tip) * scaling({0.20f, 0.16f, 0.20f}),
                    mastery ? PAD_HEAVY_GOLD : EMP_CYAN, InstanceKind::Emissive, Shape::Cylinder);
            addElectricArc(shadowless, centerTop, tip, 5, 0.14f, anim.fireFlash > 0.05f ? 0.048f : 0.028f,
                           EMP_CYAN, t, static_cast<float>(pad.padId * 17 + fIdx * 5));
        }
    } else if (pathB) {
        // EMP Disruptor: wide parabolic violet dish + concentric pulsing EMP rings
        const Vec3 dishPos = pad.pos + Vec3{0.0f, baseY + towerH - 0.10f, 0.0f};
        addInst(world, base * translation({0.0f, towerH - 0.16f, 0.0f}) * scaling({1.15f, 0.26f, 1.15f}),
                ARMOR_MID, InstanceKind::WeaponSteel, Shape::Frustum);
        addInst(shadowless, base * translation({0.0f, towerH + 0.04f, 0.0f}) * scaling({0.46f, 0.16f, 0.46f}),
                scaleRgbRounded(EMP_VIOLET, pulse), InstanceKind::Emissive, Shape::Cylinder);
        const float waveR = 0.55f + std::fmod(t * 1.45f, 1.0f) * 1.45f;
        const float waveFade = 1.0f - std::fmod(t * 1.45f, 1.0f);
        addEmissiveRing(shadowless, dishPos + Vec3{0.0f, 0.12f, 0.0f}, waveR, 0.055f, 14,
                        scaleRgbRounded(EMP_VIOLET, waveFade), t * 1.2f);
        addEmissiveRing(shadowless, dishPos + Vec3{0.0f, 0.06f, 0.0f}, 0.58f, 0.045f, 12, EMP_CYAN, -t * 1.6f);
    } else {
        // Lv.1-2 top metallic torus crown + idle corona sparks
        addInst(world, base * translation({0.0f, towerH, 0.0f}) * scaling({0.68f, 0.18f, 0.68f}),
                BARREL_BARE, InstanceKind::Chrome, Shape::Cylinder);
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + towerH, 0.0f}, 0.38f, 0.06f, 10,
                        scaleRgbRounded(arcCol, pulse), t * 1.8f);
    }

    if (anim.fireFlash > 0.05f) {
        const Vec3 top = pad.pos + Vec3{0.0f, baseY + towerH + 0.10f, 0.0f};
        const Vec3 dir = lookDirection(st.yaw, st.pitch);
        addElectricArc(shadowless, top, top + dir * 7.0f, 6, 0.34f, 0.05f, arcCol, t, static_cast<float>(pad.padId * 23));
    }
    return towerH + 0.48f;
}

// --- 7. RepairSupportHub (Defense) ---
float drawRepairSupportHub(std::vector<Instance>& world, std::vector<Instance>& shadowless, const Map& map,
                           const GameState& s, const PadDef& pad, const FortressPadState& st, const PadAnimEntry& anim,
                           float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int beaconCol = pathB ? PAD_HEAVY_GOLD : ONLINE_GREEN;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    const float pulse = 0.65f + 0.35f * std::sin(t * 4.0f + static_cast<float>(pad.padId));

    // Support station base deck + ammo & armor plate rack on flanks
    addInst(world, base * translation({0.0f, 0.24f, 0.0f}) * scaling({1.16f, 0.48f, 1.16f}),
            hull, InstanceKind::WeaponSteel, Shape::Bevel);
    for (float side : {-1.0f, 1.0f}) {
        // Ammo crate (olive) & ballistic armor plates (cyan-steel)
        addInst(world, base * translation({side * 0.56f, 0.38f, 0.0f}) * scaling({0.28f, 0.46f, 0.64f}),
                side < 0.0f ? ARMOR_OLIVE : 0x2E506Cu, InstanceKind::WeaponPolymer, Shape::Bevel);
        addInst(shadowless, base * translation({side * 0.71f, 0.44f, 0.0f}) * scaling({0.03f, 0.14f, 0.34f}),
                side < 0.0f ? HAZARD_YELLOW : PAD_DEFENSE_GLOW, InstanceKind::Emissive, Shape::Box);
    }

    float topH = 1.65f;
    if (pathB) {
        // Command Amplifier: tall golden/cyan tactical relay spire + ground buff aura ring
        topH = 2.65f;
        addInst(world, base * translation({0.0f, 1.35f, 0.0f}) * scaling({0.28f, 1.95f, 0.28f}),
                ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Frustum);
        const Mat4 crown = base * translation({0.0f, 2.38f, 0.0f}) * rotationY(t * 1.4f);
        for (int k = 0; k < 3; ++k) {
            const Mat4 fin = crown * rotationY(static_cast<float>(k) * (2.0f * PI / 3.0f));
            addInst(world, fin * translation({0.0f, 0.0f, 0.34f}) * rotationX(0.32f) * scaling({0.14f, 0.52f, 0.26f}),
                    PAD_HEAVY_GOLD, InstanceKind::Gold, Shape::Bevel);
        }
        addInst(shadowless, crown * scaling({0.28f, 0.28f, 0.28f}), scaleRgbRounded(PAD_HEAVY_GOLD, pulse),
                InstanceKind::Emissive, Shape::Cylinder);
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.08f, 0.0f}, mastery ? 3.15f : 2.45f,
                        mastery ? 0.068f : 0.055f, 18, scaleRgbRounded(PAD_HEAVY_GOLD, 0.65f + 0.35f * pulse),
                        t * 0.55f);
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.10f, 0.0f}, mastery ? 1.95f : 1.55f, 0.045f, 14,
                        scaleRgbRounded(PAD_DEFENSE_GLOW, 0.65f + 0.35f * pulse), -t * 0.85f);
    } else {
        // Repair beacon mast + glowing 3D repair cross
        const float mastH = tier >= 4 ? 1.72f : (tier >= 2 ? 1.50f : 1.24f);
        topH = mastH + 0.45f;
        addInst(world, base * translation({0.0f, 0.48f + 0.5f * (mastH - 0.48f), 0.0f}) *
                           scaling({0.24f, mastH - 0.48f, 0.24f}),
                ARMOR_LIGHT, InstanceKind::WeaponBare, Shape::Cylinder);
        const Mat4 crossM = base * translation({0.0f, mastH + 0.10f, 0.0f}) * rotationY(t * 1.2f);
        addInst(shadowless, crossM * scaling({0.46f, 0.12f, 0.10f}), scaleRgbRounded(beaconCol, pulse),
                InstanceKind::Emissive, Shape::Box);
        addInst(shadowless, crossM * scaling({0.12f, 0.46f, 0.10f}), scaleRgbRounded(beaconCol, pulse),
                InstanceKind::Emissive, Shape::Box);
        if (tier >= 2) {
            addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.07f, 0.0f}, 1.75f, 0.045f, 14,
                            scaleRgbRounded(ONLINE_GREEN, 0.65f + 0.35f * pulse), t * 0.5f);
        }
    }

    // Lv.5 Path A: 2 flying repair drones; Lv.6 Mastery Path A: 3 flying repair drones!
    if (pathA) {
        const int droneCount = mastery ? 3 : 2;
        std::array<Vec3, 3> droneTargets = {
            pad.pos + Vec3{0.0f, baseY + 1.4f, 0.0f},
            pad.pos + Vec3{0.0f, baseY + 1.4f, 0.0f},
            pad.pos + Vec3{0.0f, baseY + 1.4f, 0.0f},
        };
        std::array<bool, 3> hasTarget = {false, false, false};
        int found = 0;
        for (int pass = 0; pass < 2 && found < droneCount; ++pass) {
            for (const PadDef& other : map.pads) {
                if (other.padId == pad.padId || other.padId >= FORTRESS_PAD_COUNT) continue;
                const FortressPadState& ost = s.fortress.pads[other.padId];
                if (!ost.active()) continue;
                const bool damaged = ost.hp < ost.hpMax - 1.0f;
                if (pass == 0 && !damaged) continue;
                if (pass == 1 && damaged) continue;
                if (horizontalDistance(other.pos, pad.pos) > (mastery ? 22.0f : 18.5f)) continue;
                droneTargets[static_cast<std::size_t>(found)] = other.pos + Vec3{0.0f, 1.15f, 0.0f};
                hasTarget[static_cast<std::size_t>(found)] = true;
                ++found;
                if (found >= droneCount) break;
            }
        }
        const float phaseStep = 2.0f * PI / static_cast<float>(droneCount);
        for (int d = 0; d < droneCount; ++d) {
            const float orbitAng = t * (1.8f + 0.35f * static_cast<float>(d)) + static_cast<float>(d) * phaseStep;
            const Vec3 center = hasTarget[static_cast<std::size_t>(d)] ? droneTargets[static_cast<std::size_t>(d)]
                                                                       : (pad.pos + Vec3{0.0f, baseY + 1.65f, 0.0f});
            const float rad = hasTarget[static_cast<std::size_t>(d)] ? 1.05f : 1.15f;
            const Vec3 dPos = center + Vec3{std::cos(orbitAng) * rad, 0.55f + 0.16f * std::sin(t * 4.0f + d * 2.1f),
                                            std::sin(orbitAng) * rad};
            const float dYaw = yawTo(dPos, center);
            const Mat4 dm = translation(dPos) * rotationY(dYaw);
            // Mini-drone chassis (gold trim on Lv.6 Mastery!) + twin spinning rotor bars + glowing welding eye
            addInst(world, dm * scaling({0.32f, 0.14f, 0.38f}), mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT,
                    mastery ? InstanceKind::Gold : InstanceKind::WeaponSteel, Shape::Bevel);
            for (float sx : {-0.22f, 0.22f}) {
                addInst(world, dm * translation({sx, 0.08f, 0.0f}) * rotationY(t * 28.0f + sx * 10.0f) *
                                   scaling({0.26f, 0.02f, 0.04f}),
                        BARREL_BARE, InstanceKind::Normal, Shape::Box);
            }
            addInst(shadowless, dm * translation({0.0f, -0.02f, 0.20f}) * scaling({0.10f, 0.08f, 0.06f}),
                    ONLINE_GREEN, InstanceKind::Emissive, Shape::Box);
            // Cyan-green welding beam down to the pad being serviced
            if (hasTarget[static_cast<std::size_t>(d)]) {
                addBeam(shadowless, dPos + Vec3{0.0f, -0.06f, 0.0f}, center + Vec3{0.0f, -0.20f, 0.0f},
                        mastery ? 0.030f : 0.024f,
                        (std::sin(t * 18.0f + d * 3.0f) > 0.0f) ? ONLINE_GREEN : PAD_DEFENSE_GLOW);
            }
        }
    }
    return topH + 0.30f;
}

// --- 8. SniperTurret (Defense) ---
float drawSniperTurret(std::vector<Instance>& world, std::vector<Instance>& shadowless, const World& worldObj,
                       const PadDef& pad, const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(pathA ? 0x222830u : ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int laserCol = pathB ? RAIL_BLUE : LASER_RED;

    const float pivotY = 1.24f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawDefensePedestal(world, shadowless, base, pivotY - 0.10f, tier, st.branch, hull, laserCol);

    const Mat4 head = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw) * rotationX(-st.pitch);
    const float kick = anim.recoil * 0.24f;

    // Sleek narrow precision receiver + rear counterweight
    addInst(world, head * translation({0.0f, 0.0f, -0.10f}) * scaling({pathB ? 0.56f : 0.42f, 0.34f, 1.05f}),
            hull, InstanceKind::WeaponSteel, Shape::Bevel);
    // Long precision sniper barrel (progressive length growth across Lv.1-6)
    const float barrelLen = pathB ? (mastery ? 2.35f : 2.15f)
                                  : (pathA ? (mastery ? 2.02f : 1.85f) : (tier >= 4 ? 1.76f : (tier >= 2 ? 1.62f : 1.45f)));
    const float barrelDia = pathB ? 0.125f : 0.075f;
    addBarrelZ(world, head, 0.0f, 0.02f, 0.35f + 0.5f * barrelLen - kick, barrelDia, barrelLen, BARREL_STEEL);

    if (pathA) {
        // Headhunter: dual-optic stealth pod + suppressor + vivid crimson laser sight
        addInst(world, head * translation({0.0f, 0.28f, 0.10f}) * scaling({0.34f, 0.18f, 0.52f}),
                ARMOR_DARK, InstanceKind::WeaponPolymer, Shape::Bevel);
        for (float sx : {-0.09f, 0.09f}) {
            addInst(shadowless, head * translation({sx, 0.28f, 0.38f}) * scaling({0.08f, 0.08f, 0.04f}),
                    LASER_RED, InstanceKind::Emissive, Shape::Cylinder);
        }
        addBarrelZ(world, head, 0.0f, 0.02f, 0.35f + barrelLen + 0.14f - kick, 0.11f, 0.36f, ARMOR_DARK);
    } else if (pathB) {
        // Anti-Materiel Cannon: massive 20mm rail-assisted barrel + huge dual-baffle brake + cyan rail strips
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, head * translation({side * 0.14f, 0.02f, 1.15f - kick}) * scaling({0.06f, 0.18f, 1.45f}),
                    ARMOR_LIGHT, InstanceKind::WeaponBare, Shape::Box);
            addInst(shadowless, head * translation({side * 0.10f, 0.02f, 1.18f - kick}) * scaling({0.025f, 0.05f, 1.38f}),
                    RAIL_BLUE, InstanceKind::Emissive, Shape::Box);
        }
        // Heavy Barrett-style dual-baffle muzzle brake
        addInst(world, head * translation({0.0f, 0.02f, 0.35f + barrelLen + 0.08f - kick}) *
                           scaling({0.34f, 0.22f, 0.30f}),
                BARREL_BARE, InstanceKind::WeaponBare, Shape::Bevel);
    } else {
        // Standard top scope optic + muzzle brake
        addInst(world, head * translation({0.0f, 0.26f, 0.05f}) * rotationX(0.5f * PI) * scaling({0.14f, 0.48f, 0.14f}),
                ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Cylinder);
        addInst(shadowless, head * translation({0.0f, 0.26f, 0.30f}) * scaling({0.10f, 0.10f, 0.03f}),
                LASER_RED, InstanceKind::Emissive, Shape::Cylinder);
    }

    // Subtle laser sightline projecting forward (brighter on Headhunter / firing)
    const Vec3 laserStart = transformPoint(head, {0.0f, 0.24f, 0.36f});
    const Vec3 dir = lookDirection(st.yaw, st.pitch);
    const float maxBeam = pathA ? 26.0f : 16.0f;
    const float beamLen = clipBeamRange(worldObj, laserStart, dir, maxBeam);
    addBeam(shadowless, laserStart, laserStart + dir * beamLen, anim.fireFlash > 0.05f ? 0.030f : 0.012f,
            scaleRgbRounded(laserCol, anim.fireFlash > 0.05f ? 1.0f : 0.55f));
    (void)t;
    return pivotY + 0.62f;
}

// --- 9. FlakShotgunTurret (Defense) ---
float drawFlakShotgunTurret(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                            const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int accent = pathA ? FIRE_ORANGE : (pathB ? CRYO_ICE : PAD_CHOKE_GLOW);

    const float pivotY = 1.04f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawDefensePedestal(world, shadowless, base, pivotY - 0.10f, tier, st.branch, hull, accent);

    const Mat4 head = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw) * rotationX(-st.pitch);
    const float kick = anim.recoil * 0.20f;

    // Chunky wide scatter turret housing + twin oversized cylindrical drum magazines
    addInst(world, head * scaling({0.82f, 0.48f, 0.80f}), hull, InstanceKind::WeaponSteel, Shape::Bevel);
    for (float side : {-1.0f, 1.0f}) {
        addInst(world, head * translation({side * 0.54f, -0.06f, -0.04f}) * rotationZ(0.5f * PI) *
                           scaling({0.46f, 0.26f, 0.46f}),
                ARMOR_DARK, InstanceKind::Rust, Shape::Cylinder);
    }

    if (pathA) {
        // Dragon's Breath Volley: triple glowing incendiary wide-bore barrels + heat shroud
        for (float bx : {-0.22f, 0.0f, 0.22f}) {
            addBarrelZ(world, head, bx, 0.02f, 0.72f - kick, 0.16f, 0.78f, BARREL_STEEL);
            addInst(shadowless, head * translation({bx, 0.02f, 1.12f - kick}) * scaling({0.13f, 0.13f, 0.06f}),
                    FIRE_ORANGE, InstanceKind::Emissive, Shape::Cylinder);
        }
        addInst(shadowless, head * translation({0.0f, 0.14f, 0.66f - kick}) * scaling({0.58f, 0.06f, 0.44f}),
                scaleRgbRounded(mastery ? FIRE_CORE : FIRE_ORANGE, 0.65f + 0.35f * anim.fireFlash),
                InstanceKind::Emissive, Shape::Box);
    } else if (pathB) {
        // Concussion Blast Flak: wide flared pneumatic shockwave blast cone + cyan capacitor rings
        addBarrelZ(world, head, -0.16f, 0.02f, 0.62f - kick, 0.16f, 0.62f, BARREL_STEEL);
        addBarrelZ(world, head, 0.16f, 0.02f, 0.62f - kick, 0.16f, 0.62f, BARREL_STEEL);
        addInst(world, head * translation({0.0f, 0.02f, 1.02f - kick}) * rotationX(-0.5f * PI) *
                           scaling({mastery ? 0.90f : 0.78f, 0.44f, mastery ? 0.90f : 0.78f}),
                mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::Chrome,
                Shape::Frustum);
        addInst(shadowless, head * translation({0.0f, 0.02f, 1.24f - kick}) * scaling({0.64f, 0.64f, 0.05f}),
                scaleRgbRounded(CRYO_ICE, 0.55f + 0.45f * anim.fireFlash), InstanceKind::Emissive, Shape::Cylinder);
    } else {
        for (float bx : {-0.20f, 0.20f}) {
            addBarrelZ(world, head, bx, 0.02f, 0.66f - kick, 0.17f, 0.70f, BARREL_STEEL);
        }
        if (tier >= 2) {
            addInst(world, head * translation({0.0f, 0.04f, 0.46f}) * scaling({0.92f, 0.54f, 0.12f}),
                    ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Bevel);
        }
    }

    if (anim.fireFlash > 0.08f) {
        const float fs = 0.42f * anim.fireFlash;
        addInst(shadowless, head * translation({0.0f, 0.02f, 1.32f - kick}) * rotationZ(t * 22.0f) *
                                scaling({fs * 1.9f, fs * 1.4f, fs * 0.6f}),
                pathB ? CRYO_CORE : FIRE_CORE, InstanceKind::Emissive, Shape::Bevel);
    }
    return pivotY + 0.62f;
}

// --- 10. SiegeHowitzer (Heavy Giant Cannon ~3.2 m tall!) ---
float drawSiegeHowitzer(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                        const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_SAND, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int accent = pathB ? FIRE_ORANGE : (pathA ? PAD_HEAVY_GOLD : PAD_HEAVY_GLOW);

    const float pivotY = 1.48f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawHeavyPedestal(world, shadowless, base, pivotY - 0.12f, tier, st.branch, hull, accent);

    // Artillery elevates naturally upward (~22 deg) plus pitch
    const float elev = std::clamp(st.pitch + 0.34f, 0.15f, 0.92f);
    const Mat4 turretYaw = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw);
    const Mat4 gunHead = turretYaw * rotationX(-elev);
    const float kick = anim.recoil * 0.58f;

    // Massive armored artillery gunhouse + rear autoloader bustle
    addInst(world, turretYaw * translation({0.0f, 0.32f, -0.18f}) * scaling({1.58f, 0.96f, 1.78f}),
            hull, InstanceKind::Rust, Shape::Bevel);
    addInst(world, turretYaw * translation({0.0f, 0.42f, -1.16f}) * scaling({1.32f, 0.72f, 0.62f}),
            ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Bevel);
    // Heavy trunnion recoil cradle
    addInst(world, gunHead * translation({0.0f, 0.18f, 0.68f}) * scaling({0.78f, 0.58f, 1.38f}),
            ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Bevel);

    // Gigantic 155mm recoiling barrel (~2.9 m long, rising over 3.2 m high!)
    const float bLen = 2.85f;
    addBarrelZ(world, gunHead, 0.0f, 0.22f, 0.70f + 0.5f * bLen - kick, 0.34f, bLen, BARREL_STEEL);
    // Twin hydraulic recoil recuperator cylinders under the barrel
    for (float sx : {-0.22f, 0.22f}) {
        addBarrelZ(world, gunHead, sx, -0.04f, 1.22f - kick * 0.45f, 0.14f, 1.35f, BARREL_BARE, InstanceKind::WeaponBare);
    }

    if (pathA) {
        // Cluster Bomb Howitzer: wide hexagonal mortar shroud + twin dorsal submunition pods (gilded at Lv.6 Mastery!)
        addInst(world, gunHead * translation({0.0f, 0.22f, 0.70f + bLen - kick}) * rotationX(-0.5f * PI) *
                           scaling({mastery ? 0.88f : 0.76f, 0.54f, mastery ? 0.88f : 0.76f}),
                mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT, mastery ? InstanceKind::Gold : InstanceKind::WeaponSteel,
                Shape::Frustum);
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, turretYaw * translation({side * 0.88f, 0.68f, -0.35f}) *
                               scaling({0.38f, mastery ? 0.58f : 0.48f, mastery ? 1.02f : 0.86f}),
                    PAD_HEAVY_GOLD, InstanceKind::Gold, Shape::Bevel);
        }
    } else if (pathB) {
        // Thermobaric Fire Crater: heavy blast shield prow + glowing molten-orange breech & barrel rings
        addInst(world, turretYaw * translation({0.0f, 0.45f, 0.84f}) * scaling({1.82f, 1.08f, 0.22f}),
                ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Wedge);
        const int heatRings = mastery ? 5 : 3;
        for (int r = 0; r < heatRings; ++r) {
            const float rz = 1.35f + static_cast<float>(r) * (mastery ? 0.42f : 0.58f) - kick;
            addInst(shadowless, gunHead * translation({0.0f, 0.22f, rz}) * rotationX(0.5f * PI) *
                                    scaling({0.44f, 0.10f, 0.44f}),
                    mastery ? FIRE_CORE : FIRE_ORANGE, InstanceKind::Emissive, Shape::Cylinder);
        }
        addInst(shadowless, turretYaw * translation({0.0f, 0.45f, -0.95f}) * scaling({0.95f, 0.45f, 0.28f}),
                scaleRgbRounded(FIRE_ORANGE, 0.72f + 0.28f * std::sin(t * 6.0f)), InstanceKind::Emissive, Shape::Box);
    } else {
        // Massive slotted muzzle brake
        addInst(world, gunHead * translation({0.0f, 0.22f, 0.70f + bLen + 0.08f - kick}) * scaling({0.58f, 0.44f, 0.46f}),
                tier >= 2 ? PAD_HEAVY_GOLD : BARREL_BARE, InstanceKind::WeaponBare, Shape::Bevel);
    }

    if (anim.fireFlash > 0.08f) {
        const float fs = 0.85f * anim.fireFlash;
        addInst(shadowless, gunHead * translation({0.0f, 0.22f, 0.70f + bLen + 0.45f - kick}) * rotationZ(t * 18.0f) *
                                scaling({fs * 1.8f, fs * 1.8f, fs * 1.2f}),
                FIRE_CORE, InstanceKind::Emissive, Shape::Bevel);
    }
    return 3.35f;
}

// --- 11. HeavyRailgun (Heavy Giant Cannon ~3.5 m tall!) ---
float drawHeavyRailgun(std::vector<Instance>& world, std::vector<Instance>& shadowless, const World& worldObj,
                       const PadDef& pad, const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_MID, tier, st.branch, anim.hitFlash, overcharge);
    const float chargePulse = 0.65f + 0.35f * std::sin(t * 7.0f + static_cast<float>(pad.padId));

    const float pivotY = 1.62f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawHeavyPedestal(world, shadowless, base, pivotY - 0.12f, tier, st.branch, hull, RAIL_BLUE);

    const Mat4 head = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw) * rotationX(-st.pitch);
    const float kick = anim.recoil * 0.42f;
    const float kickAlt = anim.recoilAlt * 0.42f;

    // Towering electromagnetic turret chassis + dual side capacitor banks
    addInst(world, head * translation({0.0f, 0.18f, -0.35f}) * scaling({pathB ? 1.56f : 1.18f, 0.96f, 1.68f}),
            hull, InstanceKind::WeaponSteel, Shape::Bevel);
    for (float side : {-1.0f, 1.0f}) {
        const float cx = side * (pathB ? 0.92f : 0.72f);
        addInst(world, head * translation({cx, 0.16f, -0.45f}) * scaling({0.34f, 0.78f, 1.24f}),
                ARMOR_DARK, InstanceKind::Grate, Shape::Bevel);
        addInst(shadowless, head * translation({cx + side * 0.18f, 0.18f, -0.45f}) * scaling({0.04f, 0.56f, 0.92f}),
                scaleRgbRounded(RAIL_BLUE, chargePulse), InstanceKind::Emissive, Shape::Box);
    }

    auto drawRailAssembly = [&](float ox, float lengthRail, float kOff, int rings) {
        // Upper & lower armored electromagnetic rails with glowing blue plasma gap between them
        addInst(world, head * translation({ox, 0.36f, 0.45f + 0.5f * lengthRail - kOff}) *
                           scaling({0.26f, 0.18f, lengthRail}),
                ARMOR_LIGHT, InstanceKind::WeaponBare, Shape::Bevel);
        addInst(world, head * translation({ox, -0.02f, 0.45f + 0.5f * lengthRail - kOff}) *
                           scaling({0.26f, 0.18f, lengthRail}),
                ARMOR_LIGHT, InstanceKind::WeaponBare, Shape::Bevel);
        // Glowing blue plasma core down the rail channel
        addInst(shadowless, head * translation({ox, 0.17f, 0.45f + 0.5f * lengthRail - kOff}) *
                                scaling({0.10f, 0.14f, lengthRail * 0.96f}),
                scaleRgbRounded(anim.fireFlash > 0.08f ? RAIL_WHITE : RAIL_BLUE, 0.70f + 0.30f * chargePulse),
                InstanceKind::Emissive, Shape::Box);
        // Electromagnetic charge coil rings
        for (int r = 0; r < rings; ++r) {
            const float rz = 0.75f + static_cast<float>(r) * ((lengthRail - 0.50f) / static_cast<float>(std::max(rings - 1, 1))) - kOff;
            addInst(world, head * translation({ox, 0.17f, rz}) * scaling({0.42f, 0.62f, 0.12f}),
                    ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Bevel);
            addInst(shadowless, head * translation({ox, 0.17f, rz}) * scaling({0.44f, 0.09f, 0.08f}),
                    RAIL_BLUE, InstanceKind::Emissive, Shape::Box);
        }
    };

    if (pathA) {
        // Hyper Piercer: extended 3.4/3.6 m mega-rail with 6/8 accelerator rings & dorsal plasma spine
        drawRailAssembly(0.0f, mastery ? 3.60f : 3.35f, kick, mastery ? 8 : 6);
        addInst(world, head * translation({0.0f, 0.82f, -0.10f}) * scaling({0.58f, 0.38f, 1.45f}),
                mastery ? PAD_HEAVY_GOLD : ARMOR_DARK, mastery ? InstanceKind::Gold : InstanceKind::WeaponSteel,
                Shape::Wedge);
        addInst(shadowless, head * translation({0.0f, 0.84f, 0.58f}) * scaling({0.28f, 0.16f, 0.08f}),
                RAIL_WHITE, InstanceKind::Emissive, Shape::Box);
    } else if (pathB) {
        // Twin Gauss Salvo: side-by-side dual alternating rails (6 rings/rail on Lv.6 Mastery!)
        drawRailAssembly(-0.38f, mastery ? 2.85f : 2.65f, kick, mastery ? 6 : 4);
        drawRailAssembly(0.38f, mastery ? 2.85f : 2.65f, kickAlt, mastery ? 6 : 4);
    } else {
        drawRailAssembly(0.0f, tier >= 4 ? 3.00f : (tier >= 2 ? 2.80f : 2.55f), kick, tier >= 4 ? 6 : (tier >= 2 ? 5 : 4));
    }

    // Blazing electromagnetic rail beam flash on fire!
    if (anim.fireFlash > 0.06f) {
        const Vec3 dir = lookDirection(st.yaw, st.pitch);
        const float beamZ = pathA ? 3.85f : 3.15f;
        const Vec3 muzzle = transformPoint(head, {pathB ? (anim.altSide ? 0.38f : -0.38f) : 0.0f, 0.17f, beamZ});
        const float len = clipBeamRange(worldObj, muzzle, dir, 65.0f);
        addBeam(shadowless, muzzle, muzzle + dir * len, (pathA ? 0.16f : 0.10f) * anim.fireFlash, RAIL_BLUE);
        addBeam(shadowless, muzzle, muzzle + dir * len, (pathA ? 0.07f : 0.045f) * anim.fireFlash, RAIL_WHITE);
    }
    return 3.45f;
}

// --- 12. CiwsPhalanx (Heavy Giant Cannon ~3.3 m tall R2-D2 white radome + spinning 6-barrel Gatling!) ---
float drawCiwsPhalanx(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                      const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int radomeCol = tintArmor(CIWS_WHITE, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int gunCol = tintArmor(ARMOR_DARK, tier, st.branch, anim.hitFlash, overcharge);

    const float pivotY = 1.42f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawHeavyPedestal(world, shadowless, base, pivotY - 0.12f, tier, st.branch, CIWS_GRAY,
                      pathA ? FIRE_ORANGE : PAD_DEFENSE_GLOW);

    const Mat4 turretYaw = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw);
    const Mat4 gunHead = turretYaw * rotationX(-st.pitch);

    // Lower gun mount yoke & oversized naval ammo drum
    addInst(world, turretYaw * translation({0.0f, 0.12f, 0.0f}) * scaling({1.16f, 0.72f, 1.12f}),
            gunCol, InstanceKind::WeaponSteel, Shape::Bevel);
    // Iconic giant white/gray R2-D2 radar dome towering up to ~3.3 m!
    addInst(world, turretYaw * translation({0.0f, 1.06f, -0.06f}) * scaling({0.98f, 1.18f, 0.98f}),
            radomeCol, InstanceKind::Normal, Shape::Cylinder);
    addInst(world, turretYaw * translation({0.0f, 1.76f, -0.06f}) * scaling({0.94f, 0.34f, 0.94f}),
            radomeCol, InstanceKind::Normal, Shape::Frustum);
    addInst(world, turretYaw * translation({0.0f, 1.98f, -0.06f}) * scaling({0.48f, 0.16f, 0.48f}),
            CIWS_GRAY, InstanceKind::Chrome, Shape::Cone);
    // Dark radar sensor band on radome front
    addInst(world, turretYaw * translation({0.0f, 1.12f, 0.44f}) * scaling({0.48f, 0.28f, 0.14f}),
            HAZARD_BLACK, InstanceKind::Glass, Shape::Bevel);
    addInst(shadowless, turretYaw * translation({0.0f, 1.12f, 0.52f}) * scaling({0.36f, 0.08f, 0.03f}),
            pathB ? PAD_DEFENSE_GLOW : FIRE_CORE, InstanceKind::Emissive, Shape::Box);

    // Path A Vulcan Storm: dual massive ammo drums; Path B Flak Airburst: dual side radar array wings
    if (pathA) {
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, turretYaw * translation({side * 0.84f, 0.10f, -0.10f}) * rotationZ(0.5f * PI) *
                               scaling({mastery ? 0.88f : 0.78f, 0.50f, mastery ? 0.88f : 0.78f}),
                    mastery ? PAD_HEAVY_GOLD : ARMOR_OLIVE, mastery ? InstanceKind::Gold : InstanceKind::Rust,
                    Shape::Cylinder);
        }
    } else if (pathB) {
        for (float side : {-1.0f, 1.0f}) {
            addInst(world, turretYaw * translation({side * 0.80f, 1.28f, -0.04f}) * rotationY(side * -0.25f) *
                               scaling({mastery ? 0.68f : 0.56f, mastery ? 0.92f : 0.78f, 0.14f}),
                    mastery ? PAD_HEAVY_GOLD : CIWS_GRAY, mastery ? InstanceKind::Gold : InstanceKind::Grate,
                    Shape::Bevel);
            addInst(shadowless, turretYaw * translation({side * 0.80f, 1.28f, 0.05f}) * rotationY(side * -0.25f) *
                                    scaling({mastery ? 0.54f : 0.44f, 0.10f, 0.03f}),
                    PAD_DEFENSE_GLOW, InstanceKind::Emissive, Shape::Box);
        }
    } else if (tier >= 2) {
        // Lv.2-4 FLIR sensor pod & trim collar
        addInst(world, turretYaw * translation({0.66f, 0.46f, 0.28f}) * scaling({0.28f, 0.34f, 0.40f}),
                ARMOR_LIGHT, InstanceKind::WeaponSteel, Shape::Bevel);
        addInst(world, turretYaw * translation({0.0f, 0.58f, -0.06f}) * scaling({1.02f, 0.12f, 1.02f}),
                tier >= 4 ? PAD_HEAVY_GOLD : HAZARD_YELLOW, InstanceKind::Normal, Shape::Cylinder);
    }

    // Spinning 6-barrel M61 Vulcan Gatling assembly protruding forward!
    const Mat4 rotor = gunHead * translation({0.0f, 0.05f, 0.56f}) * rotationZ(anim.spinAngle);
    const float bLen = pathA ? 1.72f : 1.50f;
    for (int b = 0; b < 6; ++b) {
        const float a = static_cast<float>(b) * (PI / 3.0f);
        const float bx = std::cos(a) * 0.15f;
        const float by = std::sin(a) * 0.15f;
        addBarrelZ(world, rotor, bx, by, 0.5f * bLen, 0.068f, bLen, BARREL_STEEL);
        if (pathA && anim.fireFlash > 0.05f) {
            addInst(shadowless, rotor * translation({bx, by, bLen - 0.15f}) * scaling({0.075f, 0.075f, 0.26f}),
                    FIRE_ORANGE, InstanceKind::Emissive, Shape::Cylinder);
        }
    }
    // Barrel clamp discs along the 6-barrel cluster
    for (float cz : {0.42f, 0.98f, bLen - 0.12f}) {
        addInst(world, rotor * translation({0.0f, 0.0f, cz}) * rotationX(0.5f * PI) * scaling({0.42f, 0.06f, 0.42f}),
                BARREL_BARE, InstanceKind::WeaponBare, Shape::Cylinder);
    }

    if (anim.fireFlash > 0.06f) {
        const float mz = 0.56f + bLen + 0.18f;
        const float fs = 0.46f * anim.fireFlash;
        addInst(shadowless, gunHead * translation({0.0f, 0.05f, mz}) * rotationZ(t * 42.0f) *
                                scaling({fs * 2.1f, fs * 1.4f, fs * 1.6f}),
                pathB ? PAD_HEAVY_GOLD : FIRE_CORE, InstanceKind::Emissive, Shape::Bevel);
        const Vec3 mPos = transformPoint(gunHead, {0.0f, 0.05f, mz});
        const Vec3 dir = lookDirection(st.yaw, st.pitch);
        addBeam(shadowless, mPos, mPos + dir * (pathA ? 14.0f : 9.0f), 0.048f, pathB ? PAD_HEAVY_GOLD : FIRE_ORANGE);
    }
    return 3.55f;
}

// --- 13. MlrsLauncher (Heavy Giant Cannon ~3.1 m tall!) ---
float drawMlrsLauncher(std::vector<Instance>& world, std::vector<Instance>& shadowless, const PadDef& pad,
                       const FortressPadState& st, const PadAnimEntry& anim, float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_OLIVE, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int accent = pathA ? FIRE_ORANGE : (pathB ? WARN_RED : PAD_HEAVY_GOLD);

    const float pivotY = 1.45f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawHeavyPedestal(world, shadowless, base, pivotY - 0.12f, tier, st.branch, hull, accent);

    const float elev = std::clamp(st.pitch + 0.42f, 0.25f, 0.95f);
    const Mat4 turretYaw = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw);
    const Mat4 podHead = turretYaw * rotationX(-elev);
    const float kick = anim.recoil * 0.24f;

    // Elevating twin hydraulic yoke arms
    for (float side : {-1.0f, 1.0f}) {
        addInst(world, turretYaw * translation({side * 0.74f, 0.34f, 0.0f}) * scaling({0.24f, 0.92f, 0.56f}),
                ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Bevel);
    }

    if (pathB) {
        // Bunker-Buster Missile: gigantic single armored cruise-missile launch silo (gilded fins on Lv.6 Mastery!)
        addInst(world, podHead * translation({0.0f, 0.38f, 0.10f - kick}) * scaling({1.16f, 1.12f, 2.95f}),
                hull, InstanceKind::Rust, Shape::Bevel);
        // Massive cruise missile visible inside launch mouth
        addBarrelZ(world, podHead, 0.0f, 0.38f, 0.65f - kick, 0.64f, 2.35f, mastery ? PAD_HEAVY_GOLD : ARMOR_LIGHT,
                   mastery ? InstanceKind::Gold : InstanceKind::Chrome);
        addInst(world, podHead * translation({0.0f, 0.38f, 2.02f - kick}) * rotationX(0.5f * PI) *
                           scaling({0.64f, 0.72f, 0.64f}),
                WARN_RED, InstanceKind::Normal, Shape::Cone);
        addInst(shadowless, podHead * translation({0.0f, 0.38f, -1.42f - kick}) * scaling({0.58f, 0.58f, 0.10f}),
                scaleRgbRounded(FIRE_ORANGE, 0.65f + 0.35f * anim.fireFlash), InstanceKind::Emissive, Shape::Cylinder);
    } else {
        // Armored multi-tube rocket pod rack (Lv.1-2: 3x2, Lv.3-4: 3x3, Lv.5-A: 4x2=8, Lv.6-A Mastery: 4x3=12 tubes!)
        const int cols = pathA ? 4 : 3;
        const int rows = pathA ? (mastery ? 3 : 2) : (tier >= 3 ? 3 : 2);
        const float podW = pathA ? 1.62f : 1.24f;
        const float podH = rows == 3 ? 1.18f : 0.88f;
        const float podLen = 2.35f;
        addInst(world, podHead * translation({0.0f, 0.35f, 0.08f - kick}) * scaling({podW, podH, podLen}),
                hull, InstanceKind::WeaponSteel, Shape::Bevel);
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                const float ox = (static_cast<float>(c) - 0.5f * static_cast<float>(cols - 1)) * 0.34f;
                const float oy = 0.35f + (static_cast<float>(r) - 0.5f * static_cast<float>(rows - 1)) * 0.34f;
                addBarrelZ(world, podHead, ox, oy, 0.16f - kick, 0.24f, podLen + 0.14f, BARREL_STEEL);
                addInst(shadowless, podHead * translation({ox, oy, 1.30f - kick}) * scaling({0.14f, 0.14f, 0.08f}),
                        scaleRgbRounded(pathA ? FIRE_ORANGE : WARN_RED, 0.72f + 0.28f * std::sin(t * 5.0f + c + r)),
                        InstanceKind::Emissive, Shape::Cone);
            }
        }
        if (pathA) {
            // Top multi-target swarm radar dome
            addInst(world, podHead * translation({0.0f, rows == 3 ? 1.10f : 0.96f, -0.35f}) *
                               scaling({0.58f, 0.32f, 0.58f}),
                    mastery ? PAD_HEAVY_GOLD : CIWS_WHITE, mastery ? InstanceKind::Gold : InstanceKind::Normal,
                    Shape::Frustum);
            addInst(shadowless, podHead * translation({0.0f, rows == 3 ? 1.18f : 1.04f, -0.04f}) *
                                    scaling({0.36f, 0.08f, 0.04f}),
                    PAD_DEFENSE_GLOW, InstanceKind::Emissive, Shape::Box);
        }
    }

    // Rocket backblast flame flare on launch
    if (anim.fireFlash > 0.08f) {
        const float fs = 0.75f * anim.fireFlash;
        addInst(shadowless, podHead * translation({0.0f, 0.36f, -1.55f}) * rotationZ(t * 24.0f) *
                                scaling({fs * 1.4f, fs * 1.4f, fs * 1.8f}),
                FIRE_ORANGE, InstanceKind::Emissive, Shape::Cone);
    }
    return 3.25f;
}

// --- 14. HeliosLaser (Heavy Giant Cannon ~3.5 m tall focusing dish + continuous animated beam!) ---
float drawHeliosLaser(std::vector<Instance>& world, std::vector<Instance>& shadowless, const World& worldObj,
                      const GameState& s, const PadDef& pad, const FortressPadState& st, const PadAnimEntry& anim,
                      float baseY, float t) {
    const int tier = std::clamp<int>(st.tier, 1, static_cast<int>(FORTRESS_MAX_TIER));
    const bool pathA = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathA;
    const bool pathB = tier >= static_cast<int>(FORTRESS_BRANCH_TIER) && st.branch == Tier3Branch::PathB;
    const bool mastery = tier >= static_cast<int>(FORTRESS_MASTERY_TIER);
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const unsigned int hull = tintArmor(ARMOR_LIGHT, tier, st.branch, anim.hitFlash, overcharge);
    const unsigned int beamCol = pathB ? CRYO_ICE : HELIOS_GOLD;

    const float pivotY = 1.85f;
    const Mat4 base = translation(pad.pos + Vec3{0.0f, baseY, 0.0f}) * rotationY(pad.defaultYaw);
    drawHeavyPedestal(world, shadowless, base, pivotY - 0.14f, tier, st.branch, hull, beamCol);

    const Mat4 head = translation(pad.pos + Vec3{0.0f, baseY + pivotY, 0.0f}) * rotationY(st.yaw) * rotationX(-st.pitch);
    const float pulse = 0.72f + 0.28f * std::sin(t * 9.0f + static_cast<float>(pad.padId));

    // Rear solar-reactor core cylinder + cooling radiator fins
    addInst(world, head * translation({0.0f, 0.0f, -0.58f}) * rotationX(0.5f * PI) * scaling({0.98f, 1.15f, 0.98f}),
            ARMOR_DARK, InstanceKind::WeaponSteel, Shape::Cylinder);
    for (float side : {-1.0f, 1.0f}) {
        addInst(world, head * translation({side * 0.76f, 0.12f, -0.62f}) * scaling({0.38f, 0.88f, 0.78f}),
                tier >= 2 ? PAD_HEAVY_GOLD : ARMOR_MID, InstanceKind::Grate, Shape::Bevel);
    }

    // Massive parabolic focusing lens dish (~1.65 m diameter, rising to 3.5 m!)
    addInst(world, head * translation({0.0f, 0.0f, 0.18f}) * rotationX(-0.5f * PI) * scaling({1.64f, 0.56f, 1.64f}),
            hull, InstanceKind::Chrome, Shape::Frustum);
    addInst(shadowless, head * translation({0.0f, 0.0f, 0.36f}) * rotationX(0.5f * PI) * scaling({1.08f, 0.10f, 1.08f}),
            scaleRgbRounded(beamCol, pulse), InstanceKind::Emissive, Shape::Cylinder);

    // Focusing lens petal ribs around the dish rim (3 -> 4 -> 5 -> 6 on Mastery)
    const int petals = mastery ? 6 : (tier >= 4 ? 5 : (tier >= 2 ? 4 : 3));
    for (int p = 0; p < petals; ++p) {
        const float a = static_cast<float>(p) * (2.0f * PI / static_cast<float>(petals)) + t * (pathB ? 0.9f : 0.25f);
        const Mat4 pm = head * rotationZ(a);
        addInst(world, pm * translation({0.0f, 0.88f, 0.46f}) * rotationX(-0.45f) * scaling({0.26f, 0.56f, 0.12f}),
                PAD_HEAVY_GOLD, InstanceKind::Gold, Shape::Bevel);
    }

    // Emitter tip: Focus Meltdown (Path A) solar condenser rings vs Prism Split-Beam (Path B) crystalline splitter!
    if (pathA) {
        const int ringCount = mastery ? 4 : 3;
        for (int r = 0; r < ringCount; ++r) {
            const float rz = 0.58f + static_cast<float>(r) * (mastery ? 0.26f : 0.32f);
            const float rd = 0.80f - static_cast<float>(r) * 0.13f;
            addInst(shadowless, head * translation({0.0f, 0.0f, rz}) * rotationX(0.5f * PI) * scaling({rd, 0.07f, rd}),
                    scaleRgbRounded(HELIOS_GOLD, 0.78f + 0.22f * pulse), InstanceKind::Emissive, Shape::Cylinder);
        }
        addInst(shadowless, head * translation({0.0f, 0.0f, 1.48f}) * scaling({mastery ? 0.42f : 0.34f, mastery ? 0.42f : 0.34f, mastery ? 0.42f : 0.34f}),
                HELIOS_CORE, InstanceKind::Emissive, Shape::Bevel);
    } else if (pathB) {
        // Faceted crystalline prism hovering in front of the dish (twin crystal halo at Lv.6 Mastery!)
        addInst(shadowless, head * translation({0.0f, 0.0f, 1.18f}) * rotationZ(t * 2.4f) * rotationY(0.78f) *
                                scaling({mastery ? 0.56f : 0.46f, mastery ? 0.56f : 0.46f, mastery ? 0.56f : 0.46f}),
                CRYO_ICE, InstanceKind::Emissive, Shape::Bevel);
        addInst(shadowless, head * translation({0.0f, 0.0f, 1.18f}) * rotationZ(-t * 3.1f) *
                                scaling({0.28f, 0.28f, 0.28f}),
                HELIOS_CORE, InstanceKind::Emissive, Shape::Cone);
        if (mastery) {
            addInst(shadowless, head * translation({0.0f, 0.0f, 1.18f}) * rotationZ(t * 4.0f) *
                                    scaling({0.70f, 0.12f, 0.12f}),
                    PAD_HEAVY_GOLD, InstanceKind::Emissive, Shape::Box);
        }
    } else {
        addInst(shadowless, head * translation({0.0f, 0.0f, 0.98f}) * scaling({0.26f, 0.26f, 0.26f}),
                HELIOS_CORE, InstanceKind::Emissive, Shape::Cylinder);
    }

    // Continuous animated Helios Laser beam when firing!
    if (anim.fireFlash > 0.05f || (st.fxBits & PAD_FX_FIRE) != 0u) {
        const float tipZ = pathA ? 1.52f : (pathB ? 1.24f : 1.02f);
        const Vec3 emitter = transformPoint(head, {0.0f, 0.0f, tipZ});
        const Vec3 dir = lookDirection(st.yaw, st.pitch);
        const float len = clipBeamRange(worldObj, emitter, dir, 58.0f);
        const float wobble = 0.90f + 0.14f * std::sin(t * 36.0f);

        if (pathA) {
            // Thickening white-gold superheated core beam (even thicker at Lv.6 Mastery!)
            const float thick = ((mastery ? 0.19f : 0.14f) + 0.15f * anim.heliosHeat) * wobble;
            addBeam(shadowless, emitter, emitter + dir * len, thick, HELIOS_GOLD);
            addBeam(shadowless, emitter, emitter + dir * len, thick * 0.50f, HELIOS_CORE);
        } else if (pathB) {
            // Prism Split-Beam: 3 simultaneous beams at Lv.5, 5 simultaneous beams at Lv.6 Mastery!
            addBeam(shadowless, emitter, emitter + dir * len, 0.10f * wobble, HELIOS_GOLD);
            addBeam(shadowless, emitter, emitter + dir * len, 0.045f * wobble, HELIOS_CORE);

            const int extraBeams = mastery ? 4 : 2;
            std::array<Vec3, 4> splitTargets{};
            int splitFound = 0;
            for (const SoldierState& e : s.soldiers) {
                if (!e.alive) continue;
                const Vec3 tgt = e.figure.pos + Vec3{0.0f, 1.15f, 0.0f};
                const Vec3 toE = tgt - emitter;
                const float d = length(toE);
                if (d < 1.5f || d > 58.0f) continue;
                const float align = dot(toE * (1.0f / d), dir);
                if (align > 0.56f && align < 0.996f) {
                    splitTargets[static_cast<std::size_t>(splitFound++)] = tgt;
                    if (splitFound >= extraBeams) break;
                }
            }
            static constexpr float FALLBACK_OFFSETS[4] = {-0.20f, 0.20f, -0.38f, 0.38f};
            for (int k = 0; k < extraBeams; ++k) {
                Vec3 endPt;
                if (k < splitFound) {
                    endPt = splitTargets[static_cast<std::size_t>(k)];
                } else {
                    const Vec3 sDir = lookDirection(st.yaw + FALLBACK_OFFSETS[k], st.pitch);
                    endPt = emitter + sDir * clipBeamRange(worldObj, emitter, sDir, 38.0f);
                }
                addBeam(shadowless, emitter, endPt, 0.085f * wobble, (k >= 2) ? PAD_HEAVY_GOLD : CRYO_ICE);
                addBeam(shadowless, emitter, endPt, 0.038f * wobble, HELIOS_CORE);
            }
        } else {
            addBeam(shadowless, emitter, emitter + dir * len, 0.11f * wobble, HELIOS_GOLD);
            addBeam(shadowless, emitter, emitter + dir * len, 0.05f * wobble, HELIOS_CORE);
        }
    }
    return 3.55f;
}

// ---------------------------------------------------------------------------------------------
// Diegetic 3D Status Cues (HP bar, EMP arcs, Overcharge aura, <40% HP smoke/sparks)
// ---------------------------------------------------------------------------------------------

void drawPadStatusCues(std::vector<Instance>& shadowless, std::vector<SoftParticle>& soft, const PadDef& pad,
                       const FortressPadState& st, const CameraData& camera, float baseY, float structTopH, float t,
                       bool thermal) {
    const bool emp = (st.fxBits & PAD_FX_EMP) != 0u;
    const bool overcharge = (st.fxBits & PAD_FX_OVERCHARGE) != 0u;
    const float hpRatio = st.hpMax > 0.1f ? std::clamp(st.hp / st.hpMax, 0.0f, 1.0f) : 1.0f;

    // 1. Diegetic 3D HP bar above structure whenever damaged
    if (st.hpMax > 0.1f && hpRatio < 0.995f) {
        const Vec3 barPos = pad.pos + Vec3{0.0f, baseY + structTopH + 0.34f, 0.0f};
        const float faceYaw = yawTo(barPos, camera.eye);
        const Mat4 barBasis = translation(barPos) * rotationY(faceYaw);
        const bool isHeavy = pad.padType == static_cast<std::uint8_t>(PadType::Heavy);
        const float barW = isHeavy ? 1.55f : 1.08f;
        const float barH = isHeavy ? 0.14f : 0.11f;

        // Dark backing frame
        addInst(shadowless, barBasis * scaling({barW + 0.08f, barH + 0.06f, 0.03f}), HAZARD_BLACK,
                InstanceKind::Normal, Shape::Box);
        // Colored HP fill aligned to left edge
        const float fillW = std::max(0.02f, barW * hpRatio);
        const float shiftX = -0.5f * (barW - fillW);
        const unsigned int fillCol = hpRatio > 0.60f ? ONLINE_GREEN : (hpRatio > 0.30f ? HAZARD_YELLOW : WARN_RED);
        addInst(shadowless, barBasis * translation({shiftX, 0.0f, 0.02f}) * scaling({fillW, barH, 0.025f}),
                fillCol, InstanceKind::Emissive, Shape::Box);
    }

    // 2. EMP blue-violet stun arcs when fxBits & PAD_FX_EMP (bit 2)
    if (emp) {
        const float empR = pad.padType == static_cast<std::uint8_t>(PadType::Heavy) ? 1.15f : 0.72f;
        const float midY = baseY + std::min(structTopH * 0.55f, 1.45f);
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, midY, 0.0f}, empR, 0.045f, 12,
                        scaleRgbRounded(EMP_VIOLET, 0.70f + 0.30f * std::sin(t * 16.0f)), t * 3.2f);
        for (int a = 0; a < 3; ++a) {
            const float a0 = t * 4.5f + static_cast<float>(a) * 2.094f;
            const float a1 = a0 + 1.45f;
            const Vec3 p0 = pad.pos + Vec3{std::cos(a0) * empR, baseY + 0.25f, std::sin(a0) * empR};
            const Vec3 p1 = pad.pos + Vec3{std::cos(a1) * empR * 0.85f, baseY + structTopH * 0.85f, std::sin(a1) * empR * 0.85f};
            addElectricArc(shadowless, p0, p1, 4, 0.18f, 0.032f, (a % 2 == 0) ? EMP_VIOLET : EMP_CYAN, t,
                           static_cast<float>(pad.padId * 19 + a * 5));
        }
    }

    // 3. Overcharge golden aura when fxBits & PAD_FX_OVERCHARGE (bit 3)
    if (overcharge) {
        const float ocR = pad.padType == static_cast<std::uint8_t>(PadType::Heavy) ? 1.38f : 0.92f;
        const float pulse = 0.72f + 0.28f * std::sin(t * 6.5f + static_cast<float>(pad.padId));
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.16f, 0.0f}, ocR, 0.055f, 14,
                        scaleRgbRounded(PAD_HEAVY_GOLD, pulse), -t * 1.4f);
        for (int k = 0; k < 4; ++k) {
            const float cyc = std::fmod(t * 1.5f + static_cast<float>(k) * 0.25f, 1.0f);
            const float ang = t * 2.0f + static_cast<float>(k) * 1.5708f;
            const Vec3 sp = pad.pos + Vec3{std::cos(ang) * (ocR * 0.85f), baseY + 0.20f + cyc * structTopH,
                                           std::sin(ang) * (ocR * 0.85f)};
            addInst(shadowless, translation(sp) * scaling({0.06f, 0.16f * (1.0f - cyc) + 0.04f, 0.06f}),
                    scaleRgbRounded(HELIOS_GOLD, 1.0f - 0.65f * cyc), InstanceKind::Emissive, Shape::Box);
        }
    }

    // 3b. Lv.6 Path Mastery pulsing golden/plasma base halo & rising apex motes (ALL 14 families!)
    if (st.tier >= FORTRESS_MASTERY_TIER && !emp) {
        const bool isHeavy = pad.padType == static_cast<std::uint8_t>(PadType::Heavy);
        const float mR = isHeavy ? 1.48f : 0.98f;
        const float mPulse = 0.68f + 0.32f * std::sin(t * 4.4f + static_cast<float>(pad.padId) * 0.9f);
        const unsigned int trimCol = (st.branch == Tier3Branch::PathA) ? PAD_DEFENSE_GLOW : PAD_HEAVY_GOLD;
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.09f, 0.0f}, mR, 0.052f, 16,
                        scaleRgbRounded(PAD_HEAVY_GOLD, mPulse), t * 0.95f, 0.55f, 0.88f);
        addEmissiveRing(shadowless, pad.pos + Vec3{0.0f, baseY + 0.14f, 0.0f}, mR * 0.78f, 0.032f, 12,
                        scaleRgbRounded(trimCol, 0.72f + 0.28f * mPulse), -t * 1.35f, 0.55f, 0.70f);
        for (int k = 0; k < 3; ++k) {
            const float cyc = std::fmod(t * 0.85f + static_cast<float>(k) * 0.333f, 1.0f);
            const float ang = t * 1.4f + static_cast<float>(k) * 2.094f;
            const Vec3 sp = pad.pos + Vec3{std::cos(ang) * (mR * 0.82f), baseY + 0.14f + cyc * (structTopH * 0.85f),
                                           std::sin(ang) * (mR * 0.82f)};
            addInst(shadowless, translation(sp) * rotationY(ang) * scaling({0.055f, 0.11f, 0.055f}),
                    scaleRgbRounded(k == 0 ? PAD_HEAVY_GOLD : trimCol, 1.0f - 0.70f * cyc), InstanceKind::Emissive,
                    Shape::Bevel);
        }
    }

    // 4. Low-HP (<40%) damage smoke & electrical sparks!
    if (hpRatio < 0.40f) {
        const float severity = std::clamp((0.40f - hpRatio) / 0.40f, 0.25f, 1.0f);
        const Vec3 emitBase = pad.pos + Vec3{0.0f, baseY + std::min(structTopH * 0.62f, 1.65f), 0.0f};
        if (!thermal) {
            float smokeRgb[3];
            linearFrom(0x282A2E, smokeRgb);
            for (int k = 0; k < 3; ++k) {
                const float cyc = std::fmod(t * 0.75f + static_cast<float>(k) * 0.33f + hash01(static_cast<float>(pad.padId), 2.1f), 1.0f);
                const Vec3 sp = emitBase + Vec3{(hash01(static_cast<float>(pad.padId + k), 4.7f) - 0.5f) * 0.55f,
                                                cyc * 1.65f,
                                                (hash01(static_cast<float>(pad.padId + k), 8.3f) - 0.5f) * 0.55f};
                const float r = 0.26f + cyc * 0.58f;
                soft.push_back(makeSoftParticle(translation(sp) * scaling({r * 2.0f, r * 1.8f, r * 2.0f}), smokeRgb,
                                                0.36f * severity * (1.0f - cyc), 0.05f, 0.0f, 0.80f,
                                                static_cast<float>(pad.padId * 11 + k * 3)));
            }
        }
        // Intermittent orange-yellow damage sparks
        for (int k = 0; k < 4; ++k) {
            const float seed = static_cast<float>(pad.padId * 29 + k * 11);
            const float cyc = std::fmod(t * 2.4f + hash01(seed, 1.7f), 1.0f);
            if (cyc > 0.55f) continue;
            const float u = cyc / 0.55f;
            const Vec3 dir{(hash01(seed, 3.1f) - 0.5f) * 2.2f, 1.2f + hash01(seed, 5.5f) * 1.6f,
                           (hash01(seed, 7.9f) - 0.5f) * 2.2f};
            const Vec3 p = emitBase + Vec3{dir.x * u * 0.45f, dir.y * u * 0.45f - 3.6f * u * u * 0.45f, dir.z * u * 0.45f};
            addInst(shadowless, translation(p) * rotationY(seed) * scaling({0.04f, 0.04f, 0.14f}),
                    (k % 2 == 0) ? SPARK_CORE : SPARK_ORANGE, InstanceKind::Emissive, Shape::Box);
        }
    }
}

void drawPadStructure(const World& worldObj, const Map& map, const GameState& s, const CameraData& camera,
                      const PadDef& pad, const FortressPadState& st, const PadAnimEntry& anim, float t,
                      SceneFrame& frame, std::vector<Instance>& shadowless) {
    if (!st.active()) return;
    const bool isHeavy = pad.padType == static_cast<std::uint8_t>(PadType::Heavy);
    const float baseY = isHeavy ? 0.135f : 0.105f;
    float topH = 1.6f;

    switch (st.kind) {
    case StructureKind::SteelBarricade:
        topH = drawSteelBarricade(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::FloorTrap:
        topH = drawFloorTrap(frame.world, shadowless, frame.soft, pad, st, anim, baseY, t, frame.effects.thermal);
        break;
    case StructureKind::MineLaserBarrier:
        topH = drawMineLaserBarrier(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::TwinAutocannon:
        topH = drawTwinAutocannon(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::InfernoThrower:
        topH = drawInfernoThrower(frame.world, shadowless, frame.soft, pad, st, anim, baseY, t, frame.effects.thermal);
        break;
    case StructureKind::TeslaCoil:
        topH = drawTeslaCoil(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::RepairSupportHub:
        topH = drawRepairSupportHub(frame.world, shadowless, map, s, pad, st, anim, baseY, t);
        break;
    case StructureKind::SniperTurret:
        topH = drawSniperTurret(frame.world, shadowless, worldObj, pad, st, anim, baseY, t);
        break;
    case StructureKind::FlakShotgunTurret:
        topH = drawFlakShotgunTurret(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::SiegeHowitzer:
        topH = drawSiegeHowitzer(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::HeavyRailgun:
        topH = drawHeavyRailgun(frame.world, shadowless, worldObj, pad, st, anim, baseY, t);
        break;
    case StructureKind::CiwsPhalanx:
        topH = drawCiwsPhalanx(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::MlrsLauncher:
        topH = drawMlrsLauncher(frame.world, shadowless, pad, st, anim, baseY, t);
        break;
    case StructureKind::HeliosLaser:
        topH = drawHeliosLaser(frame.world, shadowless, worldObj, s, pad, st, anim, baseY, t);
        break;
    default:
        return;
    }

    drawPadStatusCues(shadowless, frame.soft, pad, st, camera, baseY, topH, t, frame.effects.thermal);
}

} // namespace

void drawFortressWorld(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                       SceneFrame& frame, std::vector<Instance>& shadowless) {
    if (world.scene() != Scene::Fortress) return;

    const Map& map = fortressMapFor(world);
    if (map.sectors.empty() && map.pads.empty()) return;

    const float t = static_cast<float>(gameTime);
    FortressAnimState& stAnim = animState();
    GateVisualAnim& anim = stAnim.gates;

    const bool reset = anim.lastTime < 0.0 || gameTime < anim.lastTime ||
                       (anim.lastWaveTime >= 0.0f && s.waves.time + 0.5f < anim.lastWaveTime);
    const float dt = reset ? 0.0f : static_cast<float>(std::clamp(gameTime - anim.lastTime, 0.0, 0.1));
    anim.lastTime = gameTime;
    anim.lastWaveTime = s.waves.time;

    if (reset) {
        stAnim.pads = {};
    }

    const Values* vals = world.values();
    const bool online = s.fortress.fortificationOnline;

    // 0. Render Central Yard Main Command Base Reactor (always active from Wave 1!)
    if (map.hasMainBase) {
        const float defMainMax = vals ? vals->fortress.mainBaseHpMax : 6000.0f;
        const float mHpMax = std::max(s.fortress.mainBaseHpMax, defMainMax);
        drawCommandReactorCore(frame.world, shadowless, frame.soft, map.mainBasePos, FORTRESS_MAIN_BASE_ID,
                               s.fortress.mainBaseHp, mHpMax, s.fortress.mainBaseHitFlash, true, camera, t,
                               frame.effects.thermal);
    }

    // 1. Render all 4 sector gates (main 6 m gate + 2.2 m back-passage) + lifting sparks + beacons
    const bool hasUnlockToken = s.fortress.sectorUnlockTokens > 0;
    for (const SectorDef& sec : map.sectors) {
        if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
        const std::size_t idx = static_cast<std::size_t>(sec.id);
        const bool unlocked = (s.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u;

        if (reset) {
            anim.lift[idx] = unlocked ? 1.0f : 0.0f;
            anim.sparkAge[idx] = 10.0f;
            anim.lifting[idx] = false;
        } else if (unlocked) {
            if (anim.lift[idx] < 1.0f) {
                if (!anim.lifting[idx]) {
                    anim.lifting[idx] = true;
                    anim.sparkAge[idx] = 0.0f;
                }
                anim.lift[idx] = std::min(1.0f, anim.lift[idx] + dt / 1.35f);
                anim.sparkAge[idx] += dt;
            } else {
                anim.lifting[idx] = false;
                anim.sparkAge[idx] = std::min(anim.sparkAge[idx] + dt, 10.0f);
            }
        } else {
            anim.lift[idx] = 0.0f;
            anim.lifting[idx] = false;
            anim.sparkAge[idx] = 10.0f;
        }

        const float easedLift = smoothstep(anim.lift[idx]);
        const float liftMeters = easedLift * 3.15f;
        const float pulse = 0.5f + 0.5f * std::sin(t * 4.5f + static_cast<float>(sec.id));

        if (anim.lift[idx] < 0.995f) {
            drawSteelGateSlab(frame.world, shadowless, sec.gateBlock, liftMeters, unlocked, online, pulse);
            drawSteelGateSlab(frame.world, shadowless, sec.backGateBlock, liftMeters, unlocked, online, pulse);
        }
        if (!unlocked) {
            const int unlockWave = vals ? vals->fortress.sectorUnlockWave(sec.id) : sec.unlockWave;
            drawSectorGateBeacon(shadowless, sec, s.waves.wave, unlockWave, hasUnlockToken, t);
        } else {
            if (anim.lift[idx] < 0.99f || anim.sparkAge[idx] < 1.6f) {
                drawGateLiftSparks(shadowless, frame.soft, sec, easedLift, anim.sparkAge[idx], t, frame.effects.thermal);
            }
            const float defHpMax = vals ? vals->fortress.baseHpMax : 4000.0f;
            drawSectorBaseReactor(frame.world, shadowless, frame.soft, sec, s, camera, defHpMax, t,
                                  frame.effects.thermal);
        }
    }

    // 2. Render all 23 fixed build pad octagonal floor mounts + built 3D structures & animations
    for (const PadDef& pad : map.pads) {
        if (pad.padId >= FORTRESS_PAD_COUNT) continue;
        const bool sectorOpen =
            (pad.sectorId < 0) ||
            (((s.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << pad.sectorId)) != 0u) &&
             ((s.fortress.sectorLostMask & static_cast<std::uint8_t>(1u << pad.sectorId)) == 0u));
        const bool padOnline = online && sectorOpen;
        const FortressPadState& st = s.fortress.pads[pad.padId];
        PadAnimEntry& pa = stAnim.pads[pad.padId];
        pa.lastPos = pad.pos;
        pa.lastKind = st.active() ? st.kind : StructureKind::None;
        pa.lastFx = st.fxBits;

        if (!st.active()) {
            pa.recoil = pa.recoilAlt = pa.fireFlash = pa.hitFlash = pa.heliosHeat = 0.0f;
            for (float& bf : pa.barrelFlash) bf = 0.0f;
            pa.lastHp = -1.0f;
            pa.prevFireBit = false;
            pa.lastFireEventTick = 0;
        } else {
            const bool fireNow = (st.fxBits & PAD_FX_FIRE) != 0u;
            const bool hitNow = (st.fxBits & PAD_FX_HIT_FLASH) != 0u;
            const bool hpDropped = pa.lastHp >= 0.0f && st.hp < pa.lastHp - 0.1f;
            pa.lastHp = st.hp;

            // Exact shot-event synchronization for TwinAutocannon (triggers on the exact tick a tracer & sparks fire).
            bool firedEventThisTick = false;
            const std::uint64_t curTick = world.state().tick;
            if (curTick != pa.lastFireEventTick) {
                for (const Event& ev : world.events()) {
                    if (ev.kind != EventKind::FortressTurretFire) continue;
                    if ((ev.value & 0x1F) != static_cast<int>(pad.padId)) continue;
                    firedEventThisTick = true;
                    const int bIdx = (ev.value >> 11) & 3;
                    pa.barrelFlash[bIdx] = 1.0f;
                    if ((bIdx & 1) == 0) pa.recoil = 1.0f;
                    else pa.recoilAlt = 1.0f;
                    pa.fireFlash = 1.0f;
                }
                if (firedEventThisTick) pa.lastFireEventTick = curTick;
            }

            if (fireNow && st.kind != StructureKind::TwinAutocannon) {
                if (!pa.prevFireBit) {
                    pa.altSide = !pa.altSide;
                    if (pa.altSide) pa.recoilAlt = 1.0f;
                    else pa.recoil = 1.0f;
                } else {
                    // Continuous / rapid fire keeps recoil lively
                    pa.recoil = std::max(pa.recoil, 0.55f);
                }
                pa.fireFlash = 1.0f;
            }
            pa.prevFireBit = fireNow;
            if (hitNow || hpDropped) pa.hitFlash = 1.0f;

            const float recoilDecay = (st.kind == StructureKind::SiegeHowitzer || st.kind == StructureKind::HeavyRailgun)
                                          ? 2.2f
                                          : (st.kind == StructureKind::TwinAutocannon ? 9.0f : 6.5f);
            pa.recoil = std::max(0.0f, pa.recoil - dt * recoilDecay);
            pa.recoilAlt = std::max(0.0f, pa.recoilAlt - dt * recoilDecay);
            for (float& bf : pa.barrelFlash) bf = std::max(0.0f, bf - dt * 15.0f);
            pa.fireFlash = std::max(0.0f, pa.fireFlash - dt * 5.2f);
            pa.hitFlash = std::max(0.0f, pa.hitFlash - dt * 5.0f);

            // Spin Gatling barrels fast while firing, slow idle coast otherwise
            const float spinRate = (st.kind == StructureKind::CiwsPhalanx) ? (fireNow || pa.fireFlash > 0.1f ? 32.0f : 1.2f)
                                                                           : 1.5f;
            pa.spinAngle = std::fmod(pa.spinAngle + dt * spinRate, 2.0f * PI);

            if (st.kind == StructureKind::HeliosLaser && (fireNow || pa.fireFlash > 0.1f)) {
                pa.heliosHeat = std::min(1.0f, pa.heliosHeat + dt * 0.55f);
            } else {
                pa.heliosHeat = std::max(0.0f, pa.heliosHeat - dt * 1.4f);
            }
        }

        drawBuildPadMount(frame.world, shadowless, pad, st, padOnline, t);
        if (st.active()) {
            drawPadStructure(world, map, s, camera, pad, st, pa, t, frame, shadowless);
        }
    }
}

void appendFortressLights(const GameState& s, SceneFrame& frame, double visualTime) {
    const float t = static_cast<float>(visualTime);
    const FortressAnimState& stAnim = animState();
    const GateVisualAnim& anim = stAnim.gates;

    // 1. Bright orange spark light while any sector gate is actively rising
    static constexpr Vec3 GATE_CENTERS[FORTRESS_SECTOR_COUNT] = {
        {-9.0f, 1.8f, -45.0f},
        {-60.0f, 1.8f, -20.5f},
        {60.0f, 1.8f, -21.0f},
        {15.0f, 1.8f, 45.0f},
    };
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        if (frame.effects.lightCount >= MAX_LIGHTS) break;
        const std::size_t idx = static_cast<std::size_t>(i);
        if (!anim.lifting[idx] && anim.sparkAge[idx] > 1.2f) continue;
        const float flicker = 0.70f + 0.30f * std::sin(t * 28.0f + static_cast<float>(i) * 3.1f);
        PointLight l;
        l.pos = GATE_CENTERS[i];
        l.color[0] = 3.8f * flicker;
        l.color[1] = 2.0f * flicker;
        l.color[2] = 0.55f * flicker;
        l.radius = 12.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 2. Red pulsing warning beacon lights at High-Risk Basalt Breach Airlocks C & D when unlocked
    const float redPulse = 0.55f + 0.45f * std::sin(t * 5.2f);
    if (frame.effects.lightCount < MAX_LIGHTS && (s.fortress.sectorUnlockedMask & (1u << 2)) != 0u) {
        PointLight l;
        l.pos = {89.2f, 4.4f, 1.0f};
        l.color[0] = 3.6f * redPulse;
        l.color[1] = 0.35f * redPulse;
        l.color[2] = 0.25f * redPulse;
        l.radius = 14.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }
    if (frame.effects.lightCount < MAX_LIGHTS && (s.fortress.sectorUnlockedMask & (1u << 3)) != 0u) {
        PointLight l;
        l.pos = {29.0f, 4.4f, 74.2f};
        l.color[0] = 3.6f * redPulse;
        l.color[1] = 0.35f * redPulse;
        l.color[2] = 0.25f * redPulse;
        l.radius = 14.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 2a. Central Yard Main Command Base point light
    if (frame.effects.lightCount < MAX_LIGHTS && s.fortress.mainBaseHp > 0.01f) {
        const float mMax = std::max(s.fortress.mainBaseHpMax, 6000.0f);
        const float ratio = std::clamp(s.fortress.mainBaseHp / mMax, 0.0f, 1.0f);
        const bool hit = s.fortress.mainBaseHitFlash;
        const float p = (ratio < 0.30f || hit) ? (0.45f + 0.55f * std::sin(t * 14.0f))
                                               : (0.78f + 0.22f * std::sin(t * 4.2f));
        PointLight l;
        l.pos = {0.0f, 2.2f, 10.0f};
        if (ratio < 0.30f || hit) {
            l.color[0] = 4.5f * p;
            l.color[1] = 0.55f * p;
            l.color[2] = 0.40f * p;
        } else if (ratio < 0.60f) {
            l.color[0] = 4.0f * p;
            l.color[1] = 2.4f * p;
            l.color[2] = 0.50f * p;
        } else {
            l.color[0] = 0.90f * p;
            l.color[1] = 3.6f * p;
            l.color[2] = 3.2f * p;
        }
        l.radius = 16.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 2b. Pulsing Command Reactor point lights for unlocked Sector Bases (cyan >60% -> amber -> flashing red <30%)
    static constexpr Vec3 BASE_LIGHT_POS[FORTRESS_SECTOR_COUNT] = {
        {-6.0f, 1.9f, -56.0f},
        {-71.0f, 1.9f, -19.5f},
        {76.0f, 1.9f, -3.5f},
        {29.0f, 1.9f, 55.2f},
    };
    for (int sid = 0; sid < FORTRESS_SECTOR_COUNT && frame.effects.lightCount < MAX_LIGHTS; ++sid) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << sid);
        if ((s.fortress.sectorUnlockedMask & bit) == 0u) continue;
        const float hp = s.fortress.baseHp[static_cast<std::size_t>(sid)];
        if (hp <= 0.01f) continue;
        const float hpMax = std::max(s.fortress.baseHpMax[static_cast<std::size_t>(sid)], 4000.0f);
        const float ratio = std::clamp(hp / hpMax, 0.0f, 1.0f);
        const bool hit = (s.fortress.baseHitFlashMask & bit) != 0u;
        const float p = (ratio < 0.30f || hit) ? (0.45f + 0.55f * std::sin(t * 14.0f + static_cast<float>(sid)))
                                               : (0.78f + 0.22f * std::sin(t * 4.2f + static_cast<float>(sid)));
        PointLight l;
        l.pos = BASE_LIGHT_POS[sid];
        if (ratio < 0.30f || hit) {
            l.color[0] = 4.2f * p;
            l.color[1] = 0.55f * p;
            l.color[2] = 0.40f * p;
        } else if (ratio < 0.60f) {
            l.color[0] = 3.8f * p;
            l.color[1] = 2.2f * p;
            l.color[2] = 0.45f * p;
        } else {
            l.color[0] = 0.75f * p;
            l.color[1] = 2.8f * p;
            l.color[2] = 4.0f * p;
        }
        l.radius = 13.5f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    }

    // 3. Dynamic glow lights for firing Giant Cannons, Tesla Coils, Helios Lasers & EMP-stunned turrets
    for (int i = 0; i < FORTRESS_PAD_COUNT && frame.effects.lightCount < MAX_LIGHTS; ++i) {
        const FortressPadState& ps = s.fortress.pads[static_cast<std::size_t>(i)];
        const PadAnimEntry& pa = stAnim.pads[static_cast<std::size_t>(i)];
        if (!ps.active() || pa.lastKind == StructureKind::None) continue;

        const bool firing = pa.fireFlash > 0.12f || (ps.fxBits & PAD_FX_FIRE) != 0u;
        const bool emp = (ps.fxBits & PAD_FX_EMP) != 0u;
        if (!firing && !emp) continue;

        PointLight l;
        l.pos = pa.lastPos + Vec3{0.0f, structurePadType(ps.kind) == PadType::Heavy ? 2.4f : 1.5f, 0.0f};
        if (emp) {
            const float f = 0.65f + 0.35f * std::sin(t * 18.0f + static_cast<float>(i));
            l.color[0] = 1.6f * f;
            l.color[1] = 1.1f * f;
            l.color[2] = 3.6f * f;
            l.radius = 8.5f;
        } else if (ps.kind == StructureKind::HeavyRailgun || ps.kind == StructureKind::TeslaCoil) {
            const float f = std::max(pa.fireFlash, 0.55f);
            l.color[0] = 0.8f * f;
            l.color[1] = 2.6f * f;
            l.color[2] = 4.6f * f;
            l.radius = ps.kind == StructureKind::HeavyRailgun ? 14.0f : 10.5f;
        } else if (ps.kind == StructureKind::HeliosLaser) {
            const bool prism = ps.tier >= FORTRESS_BRANCH_TIER && ps.branch == Tier3Branch::PathB;
            const float boost = ps.tier >= FORTRESS_MASTERY_TIER ? 1.25f : 1.0f;
            l.color[0] = (prism ? 1.8f : 4.2f) * boost;
            l.color[1] = (prism ? 3.4f : 3.2f) * boost;
            l.color[2] = (prism ? 4.2f : 1.0f) * boost;
            l.radius = ps.tier >= FORTRESS_MASTERY_TIER ? 17.5f : 15.0f;
        } else if (structurePadType(ps.kind) == PadType::Heavy) {
            const float f = std::max(pa.fireFlash, 0.6f);
            l.color[0] = 4.4f * f;
            l.color[1] = 2.4f * f;
            l.color[2] = 0.7f * f;
            l.radius = 14.0f;
        } else {
            const float f = pa.fireFlash;
            if (f < 0.25f) continue;
            l.color[0] = 3.0f * f;
            l.color[1] = 1.8f * f;
            l.color[2] = 0.6f * f;
            l.radius = 8.5f;
        }
        frame.effects.lights[frame.effects.lightCount++] = l;
    }
}

} // namespace milly
