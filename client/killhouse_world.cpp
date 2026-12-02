#include "client/killhouse_world.h"

#include <algorithm>
#include <cmath>

namespace milly {

namespace {

constexpr unsigned int CONCRETE_FLOOR = 0x52575E;
constexpr unsigned int CONCRETE_WALL = 0x697078;
constexpr unsigned int CONCRETE_TRIM = 0x454B52;
constexpr unsigned int CEILING_DARK = 0x3D434A;
constexpr unsigned int STEEL_TRUSS = 0x373D45;
constexpr unsigned int STEEL_LIGHT = 0x5C646E;
constexpr unsigned int WOOD_PLY = 0xBD9862;
constexpr unsigned int WOOD_FRAME = 0x7A5C38;
constexpr unsigned int CRATE_WOOD = 0x947347;
constexpr unsigned int CRATE_BAND = 0x40444A;
constexpr unsigned int SANDBAG_TAN = 0xA69878;
constexpr unsigned int SANDBAG_DARK = 0x897B5E;
constexpr unsigned int LAMP_GLOW = 0xFFF5E0;
constexpr unsigned int BLUE_ACCENT = 0x3A9CF0;
constexpr unsigned int ORANGE_ACCENT = 0xF08B2E;
constexpr unsigned int ZONE_NEUTRAL = 0xD8A842;
constexpr unsigned int ZONE_FRIENDLY = 0x3ED4FF;
constexpr unsigned int ZONE_ENEMY = 0xFF453A;
constexpr unsigned int ZONE_CONTEST = 0xFFC233;

void addBox(std::vector<Instance>& out, Vec3 center, Vec3 size, unsigned int color,
            InstanceKind kind = InstanceKind::Normal, Shape shape = Shape::Box) {
    out.push_back(makeInstance(translation(center) * scaling(size), color, kind, shape));
}

void addStaticProps(std::vector<Instance>& target, std::vector<Instance>& shadowless) {
    using namespace killhouse;

    // --- 1. Overhead steel trusses & bright industrial light banks (shadowless so directional light floods floor) ---
    for (float z = -12.5f; z <= 12.6f; z += 5.0f) {
        // Main cross I-beam
        addBox(shadowless, {0.0f, CEILING_Y - 0.18f, z}, {2.0f * HALF_X, 0.30f, 0.24f}, STEEL_TRUSS,
               InstanceKind::Grate);
        // Vertical wall pilasters supporting the truss
        addBox(target, {-HALF_X + 0.14f, 0.5f * CEILING_Y, z}, {0.28f, CEILING_Y, 0.30f}, STEEL_TRUSS,
               InstanceKind::Concrete);
        addBox(target, {HALF_X - 0.14f, 0.5f * CEILING_Y, z}, {0.28f, CEILING_Y, 0.30f}, STEEL_TRUSS,
               InstanceKind::Concrete);
    }
    // Longitudinal purlins along the three lanes
    for (float x : {-7.0f, 0.0f, 7.0f}) {
        addBox(shadowless, {x, CEILING_Y - 0.08f, 0.0f}, {0.16f, 0.14f, 2.0f * HALF_Z}, STEEL_LIGHT,
               InstanceKind::Grate);
        // Suspended LED light bars
        for (float z : {-10.0f, -5.0f, 0.0f, 5.0f, 10.0f}) {
            addBox(shadowless, {x, CEILING_Y - 0.36f, z}, {0.42f, 0.08f, 2.2f}, STEEL_TRUSS, InstanceKind::Normal);
            addBox(shadowless, {x, CEILING_Y - 0.41f, z}, {0.32f, 0.04f, 2.05f}, LAMP_GLOW, InstanceKind::Emissive);
        }
    }

    // --- 2. Baseboard wall trim & floor lane markings (non-colliding, flush above floor) ---
    // Concrete wall kick-plate around perimeter
    addBox(target, {0.0f, 0.25f, -HALF_Z + 0.03f}, {2.0f * HALF_X - 0.1f, 0.50f, 0.06f}, CONCRETE_TRIM,
           InstanceKind::Concrete);
    addBox(target, {0.0f, 0.25f, HALF_Z - 0.03f}, {2.0f * HALF_X - 0.1f, 0.50f, 0.06f}, CONCRETE_TRIM,
           InstanceKind::Concrete);
    addBox(target, {-HALF_X + 0.03f, 0.25f, 0.0f}, {0.06f, 0.50f, 2.0f * HALF_Z - 0.1f}, CONCRETE_TRIM,
           InstanceKind::Concrete);
    addBox(target, {HALF_X - 0.03f, 0.25f, 0.0f}, {0.06f, 0.50f, 2.0f * HALF_Z - 0.1f}, CONCRETE_TRIM,
           InstanceKind::Concrete);

    // Subtle Blue (North) & Orange (South) spawn floor lines & glowing wall light strips
    addBox(shadowless, {0.0f, 0.012f, -11.4f}, {8.5f, 0.015f, 0.16f}, BLUE_ACCENT, InstanceKind::Normal);
    addBox(shadowless, {0.0f, 0.012f, 11.4f}, {8.5f, 0.015f, 0.16f}, ORANGE_ACCENT, InstanceKind::Normal);
    addBox(shadowless, {0.0f, 3.12f, -HALF_Z + 0.10f}, {5.2f, 0.09f, 0.05f}, BLUE_ACCENT, InstanceKind::Emissive);
    addBox(shadowless, {0.0f, 3.12f, HALF_Z - 0.10f}, {5.2f, 0.09f, 0.05f}, ORANGE_ACCENT, InstanceKind::Emissive);

    // Subtle side wall orientation chevron stripes near each spawn corner
    for (float sx : {-1.0f, 1.0f}) {
        addBox(shadowless, {sx * (HALF_X - 0.05f), 2.85f, -12.8f}, {0.05f, 0.22f, 2.6f}, BLUE_ACCENT,
               InstanceKind::Emissive);
        addBox(shadowless, {sx * (HALF_X - 0.05f), 2.85f, 12.8f}, {0.05f, 0.22f, 2.6f}, ORANGE_ACCENT,
               InstanceKind::Emissive);
    }

    // Center platform metal edge trim (visual framing around the raised platform)
    const float py = ZONE_FLOOR_Y - 0.04f;
    addBox(target, {0.0f, py, -ZONE_HALF_Z - 0.02f}, {2.0f * ZONE_HALF_X + 0.08f, 0.08f, 0.05f}, STEEL_TRUSS);
    addBox(target, {0.0f, py, ZONE_HALF_Z + 0.02f}, {2.0f * ZONE_HALF_X + 0.08f, 0.08f, 0.05f}, STEEL_TRUSS);
    addBox(target, {-ZONE_HALF_X - 0.02f, py, 0.0f}, {0.05f, 0.08f, 2.0f * ZONE_HALF_Z + 0.08f}, STEEL_TRUSS);
    addBox(target, {ZONE_HALF_X + 0.02f, py, 0.0f}, {0.05f, 0.08f, 2.0f * ZONE_HALF_Z + 0.08f}, STEEL_TRUSS);
}

void buildStaticCache(const std::vector<Block>& blocks, std::vector<Instance>& outSolid,
                      std::vector<Instance>& outShadowless) {
    outSolid.clear();
    outShadowless.clear();
    outSolid.reserve(blocks.size() * 3 + 64);
    outShadowless.reserve(96);

    for (const Block& b : blocks) {
        // Ceiling slab goes to shadowless so interior stays brightly lit by overhead lights
        if (b.kind == BlockKind::Metal && b.center.y >= killhouse::CEILING_Y - 0.1f) {
            outShadowless.push_back(makeInstance(b.modelMatrix(), CEILING_DARK, InstanceKind::Concrete));
            continue;
        }
        if (b.kind == BlockKind::Floor) {
            outSolid.push_back(makeInstance(b.modelMatrix(), CONCRETE_FLOOR, InstanceKind::Asphalt));
            continue;
        }
        if (b.kind == BlockKind::Marker) {
            outShadowless.push_back(makeInstance(b.modelMatrix(), b.color, InstanceKind::Normal));
            continue;
        }

        // Distinguish outer concrete walls vs plywood walls vs sandbags vs crates/platforms
        const bool isOuterWall = (b.kind == BlockKind::Wall) && b.size.y >= 5.0f;
        const bool isSandbag = (b.color == 0x9E9172);
        const bool isPlywood = (b.kind == BlockKind::Wall) && !isOuterWall && !isSandbag;

        if (isOuterWall) {
            outSolid.push_back(makeInstance(b.modelMatrix(), CONCRETE_WALL, InstanceKind::Concrete));
        } else if (isSandbag) {
            // Render stacked bevel sandbag courses inside the collision hull
            outSolid.push_back(makeInstance(b.modelMatrix(), SANDBAG_DARK, InstanceKind::Concrete, Shape::Bevel));
            const float topY = b.center.y + 0.5f * b.size.y;
            addBox(outSolid, {b.center.x, topY - 0.14f, b.center.z},
                   {b.size.x * 0.96f, 0.24f, b.size.z * 0.96f}, SANDBAG_TAN, InstanceKind::Normal, Shape::Bevel);
        } else if (isPlywood) {
            outSolid.push_back(makeInstance(b.modelMatrix(), WOOD_PLY, InstanceKind::Wood));
            // Wooden framing rails top and bottom for crisp shoot-house look
            const float topY = b.center.y + 0.5f * b.size.y;
            const float botY = b.center.y - 0.5f * b.size.y;
            addBox(outSolid, {b.center.x, topY - 0.035f, b.center.z},
                   {b.size.x + 0.02f, 0.07f, b.size.z + 0.02f}, WOOD_FRAME, InstanceKind::Wood);
            addBox(outSolid, {b.center.x, botY + 0.035f, b.center.z},
                   {b.size.x + 0.02f, 0.07f, b.size.z + 0.02f}, WOOD_FRAME, InstanceKind::Wood);
        } else if (b.kind == BlockKind::Crate || (b.kind == BlockKind::ClimbWall && b.color != 0x7A7E84)) {
            outSolid.push_back(makeInstance(b.modelMatrix(), CRATE_WOOD, InstanceKind::Wood, Shape::Bevel));
            // Dark steel reinforcement strapping around wooden crates
            addBox(outSolid, {b.center.x, b.center.y, b.center.z},
                   {b.size.x + 0.018f, 0.07f, b.size.z + 0.018f}, CRATE_BAND, InstanceKind::Grate);
        } else if (b.kind == BlockKind::Ramp) {
            outSolid.push_back(makeInstance(b.modelMatrix(), WOOD_PLY, InstanceKind::Wood));
        } else {
            // Raised platforms (concrete/steel deck)
            outSolid.push_back(makeInstance(b.modelMatrix(), CONCRETE_WALL, InstanceKind::Concrete));
            const float topY = b.center.y + 0.5f * b.size.y;
            addBox(outSolid, {b.center.x, topY - 0.025f, b.center.z},
                   {b.size.x - 0.02f, 0.05f, b.size.z - 0.02f}, STEEL_LIGHT, InstanceKind::Grate);
        }
    }

    addStaticProps(outSolid, outShadowless);
}

} // namespace

void addKillhouseWorld(const std::vector<Block>& blocks, std::vector<Instance>& target,
                       std::vector<Instance>& shadowless) {
    static std::size_t cachedCount = 0;
    static std::vector<Instance> cachedSolid;
    static std::vector<Instance> cachedShadowless;
    if (cachedCount != blocks.size() || cachedSolid.empty()) {
        buildStaticCache(blocks, cachedSolid, cachedShadowless);
        cachedCount = blocks.size();
    }
    target.insert(target.end(), cachedSolid.begin(), cachedSolid.end());
    shadowless.insert(shadowless.end(), cachedShadowless.begin(), cachedShadowless.end());
}

void addKillhouseZoneVisual(std::vector<Instance>& shadowless, float visualTime, bool overtimeActive,
                            float captureProgress, bool contested, bool capturedByEnemy) {
    using namespace killhouse;
    const float y = ZONE_FLOOR_Y + 0.022f;
    const float hx = ZONE_HALF_X - 0.14f;
    const float hz = ZONE_HALF_Z - 0.14f;
    const float pulse = 0.65f + 0.35f * std::sin(visualTime * (overtimeActive ? 6.5f : 2.0f));
    unsigned int col = ZONE_NEUTRAL;
    if (overtimeActive) {
        if (contested) col = ZONE_CONTEST;
        else if (captureProgress > 0.01f) col = capturedByEnemy ? ZONE_ENEMY : ZONE_FRIENDLY;
        else col = ZONE_CONTEST;
    }
    const InstanceKind kind = overtimeActive ? InstanceKind::Emissive : InstanceKind::Normal;
    const float barThick = overtimeActive ? (0.09f + 0.03f * pulse) : 0.06f;

    // Four perimeter glow strips marking the tiebreaker zone on the raised center platform
    addBox(shadowless, {0.0f, y, -hz}, {2.0f * hx, 0.025f, barThick}, col, kind);
    addBox(shadowless, {0.0f, y, hz}, {2.0f * hx, 0.025f, barThick}, col, kind);
    addBox(shadowless, {-hx, y, 0.0f}, {barThick, 0.025f, 2.0f * hz}, col, kind);
    addBox(shadowless, {hx, y, 0.0f}, {barThick, 0.025f, 2.0f * hz}, col, kind);

    // During Overtime, raise 4 vertical holographic corner beacons + fill bar proportional to captureProgress
    if (overtimeActive) {
        const float beaconH = 0.85f + 1.45f * std::clamp(captureProgress, 0.0f, 1.0f);
        for (float sx : {-1.0f, 1.0f}) {
            for (float sz : {-1.0f, 1.0f}) {
                addBox(shadowless, {sx * hx, ZONE_FLOOR_Y + 0.5f * beaconH, sz * hz},
                       {0.07f, beaconH, 0.07f}, col, InstanceKind::Emissive);
            }
        }
        // Center tiebreaker emblem cross
        addBox(shadowless, {0.0f, y + 0.005f, 0.0f}, {0.9f, 0.02f, 0.14f}, col, InstanceKind::Emissive);
        addBox(shadowless, {0.0f, y + 0.005f, 0.0f}, {0.14f, 0.02f, 0.9f}, col, InstanceKind::Emissive);
    }
}

} // namespace milly
