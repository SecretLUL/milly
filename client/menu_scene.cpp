#include "client/menu_scene.h"

#include "client/weapon_model.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

namespace {

// --- Workshop dimensions (the room itself is in scene_frame.cpp, addWorkshop) ---------------------------------
constexpr float WALL_RIGHT = 4.2f;    // the wall with the gate
constexpr float WALL_FRONT = 1.5f;    // the wall behind the camera
constexpr float WALL_BACK = -3.5f;    // the back wall (already exists)
constexpr float WALL_LEFT = -3.6f;    // the left wall (already exists)
constexpr float CEILING = 2.85f;      // underside of the ceiling
const Vec3 PROFILE_FIGURE_POS{2.5f, 0.0f, -0.20f}; // Player profile: own figure stands here (under the lamp by the gate)
constexpr float GATE_Z0 = -3.1f, GATE_Z1 = 0.3f, GATE_HEIGHT = 2.6f;
constexpr float RAMP_END = 7.0f;      // how far the floor extends outside the gate (loading dock)

// Where the workshop "hangs" above the yard: this map point sits at the workshop origin, and the map
// is rotated around the vertical axis. This gives a view through the gate from an upper-floor loading dock over the yard.
// From the south side of the yard looking north: the yard in front, the hall behind.
constexpr Vec3 YARD_OFFSET{6.0f, 7.0f, 34.0f};
constexpr float YARD_YAW = -0.5f * PI + 0.12f;

constexpr float GLIDE_DURATION = 0.75f; // seconds for a camera glide

float lerpAngle(float a, float b, float t) {
    float d = std::fmod(b - a, 2.0f * PI);
    if (d > PI) d -= 2.0f * PI;
    if (d < -PI) d += 2.0f * PI;
    return a + d * t;
}

CameraData lookAt(Vec3 eye, Vec3 target, float fovDeg) {
    CameraData k;
    k.eye = eye;
    const Vec3 d = target - eye;
    k.yaw = std::atan2(d.x, d.z);
    k.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    k.fovDeg = fovDeg;
    return k;
}

// The camera for a view. time: for gentle hovering over the table.
CameraData cameraFor(MenuView view, const MenuSceneData& data) {
    const float t = static_cast<float>(data.time);
    // On narrower aspect ratios (4:3, 16:10), pull the camera back slightly so the loadout stays in frame.
    const float narrow = std::clamp((16.0f / 9.0f) / std::max(data.aspectRatio, 0.5f), 1.0f, 1.45f);
    switch (view) {
    case MenuView::Table: {
        const Vec3 hover{0.035f * std::sin(0.23f * t), 0.018f * std::sin(0.31f * t + 1.0f), 0.02f * std::sin(0.17f * t)};
        const Vec3 eye = Vec3{-0.42f, 1.68f + 0.30f * (narrow - 1.0f), -0.74f + 0.9f * (narrow - 1.0f)} + hover;
        return lookAt(eye, {-0.50f, 0.93f, -2.2f}, 48.0f);
    }
    case MenuView::Gate: {
        const Vec3 hover{0.0f, 0.012f * std::sin(0.29f * t), 0.02f * std::sin(0.21f * t)};
        return lookAt(Vec3{0.35f - 0.8f * (narrow - 1.0f), 1.55f, -1.15f} + hover, {WALL_RIGHT, 1.15f, -2.4f}, 50.0f);
    }
    case MenuView::Lobby:
        if (data.lobbyPvp) {
            // 1v1 PvP Face-Off: frame the two opposing duelists heroically above their Blue & Orange cards.
            return lookAt({-0.55f - 1.15f * (narrow - 1.0f), 1.44f, -1.18f}, {2.65f, 0.92f, -1.18f}, 48.0f);
        }
        // Up to 10 figures in 2 staggered rows (5 front, 5 back) clear between the left menu and right squad list.
        return lookAt({-1.75f - 1.3f * (narrow - 1.0f), 1.66f, -1.05f}, {3.20f, 0.96f, -1.18f}, 55.0f);
    case MenuView::Profile: {
        // The figure stands at PROFILE_FIGURE_POS; the camera looks just past it so it sits in the right
        // third of the frame (the profile panel is on the left). Closer for Skin and Accessories tabs.
        const float side = data.profileClose ? 0.72f : 0.98f;
        const float dist = (data.profileClose ? 2.15f : 2.95f) + 1.2f * (narrow - 1.0f);
        const float height = data.profileClose ? 1.32f : 1.08f;
        const float z = PROFILE_FIGURE_POS.z - side; // camera looks past the left of the figure: figure sits on the right
        return lookAt({PROFILE_FIGURE_POS.x - dist, height + 0.12f, z}, {PROFILE_FIGURE_POS.x, height, z}, 40.0f);
    }
    case MenuView::Workbench: break;
    }
    return workbenchCamera(data.workbenchView);
}

CameraData lerpCamera(const CameraData& a, const CameraData& b, float t) {
    CameraData k;
    k.eye = lerp(a.eye, b.eye, t);
    k.yaw = lerpAngle(a.yaw, b.yaw, t);
    k.pitch = lerp(a.pitch, b.pitch, t);
    k.roll = lerp(a.roll, b.roll, t);
    k.fovDeg = lerp(a.fovDeg, b.fovDeg, t);
    return k;
}

void lerpVec3Array(float* dst, const float* a, const float* b, float t) {
    for (int i = 0; i < 3; ++i) dst[i] = lerp(a[i], b[i], t);
}

// Menu scene lighting: late afternoon like the yard, but the sun is to the right behind the camera
// (above the gate) so warm light falls onto the table from the gate side. On the way to the workbench
// it blends seamlessly into the dark studio/workshop mood of the workbench.
Mood menuMood(float workbenchRatio, const WorkbenchView& workbenchView) {
    Mood a = moodAfternoon();
    a.lightDir = normalized({-0.62f, -0.58f, -0.52f});
    const Mood b = workbenchMood(workbenchView);
    const float t = smoothstep(workbenchRatio);
    Mood s = a;
    s.lightDir = normalized(lerp(a.lightDir, b.lightDir, t));
    lerpVec3Array(s.lightColor, a.lightColor, b.lightColor, t);
    lerpVec3Array(s.skyColor, a.skyColor, b.skyColor, t);
    lerpVec3Array(s.groundColor, a.groundColor, b.groundColor, t);
    lerpVec3Array(s.fogColor, a.fogColor, b.fogColor, t);
    s.fogDensity = lerp(a.fogDensity, b.fogDensity, t);
    s.sunStrength = lerp(a.sunStrength, b.sunStrength, t);
    return s;
}

void push(std::vector<Instance>& target, const Mat4& transform, unsigned int color,
          InstanceKind kind = InstanceKind::Normal, Shape shape = Shape::Box) {
    target.push_back(makeInstance(transform, color, kind, shape));
}

// The walls, ceiling, and loading dock around the workbench room (omitted in the workbench because its camera
// never sees them). They cast no shadows so the lighting on the table stays identical to the workbench.
void addRoom(std::vector<Instance>& z) {
    const unsigned int concrete = 0x3A414B, concreteDark = 0x262C34, steel = 0x1E232A, yellow = 0xC6921A;
    const float depth = WALL_FRONT - WALL_BACK;
    const float midZ = 0.5f * (WALL_FRONT + WALL_BACK);
    // Right wall with the gate: two pillars and a lintel.
    push(z, translation({WALL_RIGHT, 1.6f, 0.5f * (WALL_BACK + GATE_Z0)}) * scaling({0.3f, 8.0f, GATE_Z0 - WALL_BACK}),
         concrete, InstanceKind::Concrete);
    push(z, translation({WALL_RIGHT, 1.6f, 0.5f * (GATE_Z1 + WALL_FRONT)}) * scaling({0.3f, 8.0f, WALL_FRONT - GATE_Z1}),
         concrete, InstanceKind::Concrete);
    push(z, translation({WALL_RIGHT, 0.5f * (GATE_HEIGHT + 5.6f), 0.5f * (GATE_Z0 + GATE_Z1)}) *
                scaling({0.3f, 5.6f - GATE_HEIGHT, GATE_Z1 - GATE_Z0}),
         concrete, InstanceKind::Concrete);
    // Steel frame of the gate and the rolled-up shutter above it.
    push(z, translation({WALL_RIGHT - 0.05f, 0.5f * GATE_HEIGHT, GATE_Z0 + 0.06f}) * scaling({0.42f, GATE_HEIGHT, 0.12f}),
         steel, InstanceKind::Grate);
    push(z, translation({WALL_RIGHT - 0.05f, 0.5f * GATE_HEIGHT, GATE_Z1 - 0.06f}) * scaling({0.42f, GATE_HEIGHT, 0.12f}),
         steel, InstanceKind::Grate);
    push(z, translation({WALL_RIGHT - 0.12f, GATE_HEIGHT + 0.02f, 0.5f * (GATE_Z0 + GATE_Z1)}) *
                scaling({0.5f, 0.36f, GATE_Z1 - GATE_Z0 + 0.1f}),
         0x4A525C, InstanceKind::Grate, Shape::Bevel);
    // Yellow-black warning strip on the floor under the gate.
    for (int i = 0; i < 12; ++i) {
        const float zz = GATE_Z0 + (static_cast<float>(i) + 0.5f) * (GATE_Z1 - GATE_Z0) / 12.0f;
        push(z, translation({WALL_RIGHT, 0.004f, zz}) * scaling({0.32f, 0.012f, (GATE_Z1 - GATE_Z0) / 12.0f}),
             i % 2 == 0 ? yellow : 0x1C1E22);
    }
    // Wall behind the camera and the ceiling.
    push(z, translation({0.5f * (WALL_LEFT + WALL_RIGHT), 1.6f, WALL_FRONT + 0.1f}) *
                scaling({WALL_RIGHT - WALL_LEFT + 0.4f, 8.0f, 0.2f}),
         concreteDark, InstanceKind::Concrete);
    push(z, translation({0.5f * (WALL_LEFT + WALL_RIGHT), CEILING + 0.15f, midZ}) *
                scaling({WALL_RIGHT - WALL_LEFT + 0.4f, 0.3f, depth + 0.4f}),
         0x242A32, InstanceKind::Concrete);
    // Two steel beams under the ceiling and a second lamp in front of the gate.
    for (const float xx : {-1.6f, 2.2f}) {
        push(z, translation({xx, CEILING - 0.09f, midZ}) * scaling({0.16f, 0.18f, depth}), steel, InstanceKind::Grate);
    }
    push(z, translation({2.6f, CEILING - 0.30f, -1.4f}) * scaling({0.03f, 0.6f, 0.03f}), 0x262A30, InstanceKind::Normal,
         Shape::Cylinder);
    push(z, translation({2.6f, CEILING - 0.62f, -1.4f}) * scaling({0.30f, 0.09f, 0.95f}), 0x2E343B, InstanceKind::Grate,
         Shape::Bevel);
    push(z, translation({2.6f, CEILING - 0.675f, -1.4f}) * scaling({0.18f, 0.025f, 0.84f}), 0xFFF2D2, InstanceKind::Emissive,
         Shape::Bevel);
    // Loading dock outside the gate with railing.
    const float rampMid = 0.5f * (WALL_RIGHT + RAMP_END);
    push(z, translation({rampMid, -0.2f, 0.5f * (GATE_Z0 + GATE_Z1)}) *
                scaling({RAMP_END - WALL_RIGHT + 0.1f, 0.3f, GATE_Z1 - GATE_Z0 + 1.6f}),
         0x4E545C, InstanceKind::Grate);
    for (int i = 0; i <= 4; ++i) {
        const float zz = GATE_Z0 - 0.7f + static_cast<float>(i) * (GATE_Z1 - GATE_Z0 + 1.4f) / 4.0f;
        push(z, translation({RAMP_END - 0.08f, 0.52f, zz}) * scaling({0.05f, 1.05f, 0.05f}), yellow, InstanceKind::Grate);
    }
    for (const float yy : {0.55f, 1.04f}) {
        push(z, translation({RAMP_END - 0.08f, yy, 0.5f * (GATE_Z0 + GATE_Z1)}) *
                    scaling({0.045f, 0.045f, GATE_Z1 - GATE_Z0 + 1.45f}),
             yellow, InstanceKind::Grate);
    }
    // A few props against the right wall so the room feels lived-in: locker, crate, barrel.
    push(z, translation({3.72f, 1.0f, 0.95f}) * scaling({0.55f, 2.0f, 0.9f}), 0x3D5266, InstanceKind::Grate, Shape::Bevel);
    push(z, translation({3.43f, 1.35f, 0.95f}) * scaling({0.02f, 0.5f, 0.02f}), 0x9AA2AB, InstanceKind::Grate);
    push(z, translation({3.6f, 0.3f, -3.25f}) * rotationY(0.2f) * scaling({0.7f, 0.6f, 0.35f}), 0x4A583E,
         InstanceKind::Normal, Shape::Bevel);
    push(z, translation({-3.0f, 0.45f, 0.7f}) * scaling({0.58f, 0.9f, 0.58f}), 0x2F5E8C, InstanceKind::Rust,
         Shape::Cylinder);
}

MenuSceneCounts g_counts;

} // namespace

MenuSceneCounts lastMenuSceneCounts() {
    return g_counts;
}

Vec3 lobbyFigurePos(int slot, bool pvp) {
    if (pvp) {
        return slot == 0 ? Vec3{2.65f, 0.0f, -1.92f} : Vec3{2.65f, 0.0f, -0.44f};
    }
    const int p = std::clamp(slot, 0, MAX_COOP_PLAYERS - 1);
    const int row = p / 5;   // 0 = front row of 5, 1 = back staggered row of 5
    const int col = p % 5;
    const float x = row == 0 ? 2.70f : 3.65f;
    const float zStart = row == 0 ? -2.72f : -2.39f;
    return {x, 0.0f, zStart + 0.66f * static_cast<float>(col)};
}

void MenuCamera::moveTo(MenuView target, float duration) {
    if (target == target_) return;
    duration_ = std::max(duration > 0.0f ? duration : GLIDE_DURATION, 0.05f);
    if (snapped_) {
        // Just snapped to a view: the glide starts right from there.
        startView_ = target_;
        startFromView_ = true;
    } else if (!hasCurrent_) { // no frame drawn yet: no glide
        target_ = target;
        ratio_ = 1.0f;
        hasStart_ = false;
        return;
    } else {
        start_ = current_;
        startWorkbench_ = currentWorkbench_;
        startFromView_ = false;
    }
    target_ = target;
    hasStart_ = true;
    ratio_ = 0.0f;
    snapped_ = false;
}

void MenuCamera::snapTo(MenuView target) {
    target_ = target;
    ratio_ = 1.0f;
    hasStart_ = false;
    startFromView_ = false;
    snapped_ = true;
}

void MenuCamera::step(float seconds) {
    if (ratio_ < 1.0f) ratio_ = std::min(1.0f, ratio_ + std::max(seconds, 0.0f) / std::max(duration_, 0.05f));
}

void buildMenuFrame(const MenuSceneData& data, MenuCamera& camera, SceneFrame& frame, Mood* mood) {
    frame.world.clear();
    frame.nearView.clear();
    frame.soft.clear();
    frame.effects = FrameEffects{};
    g_counts = MenuSceneCounts{};

    // --- Camera: smoothly from where the glide started to the target view -------------------------------------
    if (camera.hasStart_ && camera.startFromView_) {
        camera.start_ = cameraFor(camera.startView_, data);
        camera.startWorkbench_ = camera.startView_ == MenuView::Workbench ? 1.0f : 0.0f;
        camera.startFromView_ = false;
    }
    camera.snapped_ = false;
    const CameraData targetCam = cameraFor(camera.target_, data);
    const float targetWorkbench = camera.target_ == MenuView::Workbench ? 1.0f : 0.0f;
    const float t = camera.hasStart_ ? smoothstep(camera.ratio_) : 1.0f;
    frame.camera = camera.hasStart_ ? lerpCamera(camera.start_, targetCam, t) : targetCam;
    const float workbench = camera.hasStart_ ? lerp(camera.startWorkbench_, targetWorkbench, t) : targetWorkbench;
    camera.current_ = frame.camera;
    camera.currentWorkbench_ = workbench;
    camera.hasCurrent_ = true;
    if (mood) *mood = menuMood(workbench, data.workbenchView);

    frame.shadowCenter = lerp(Vec3{1.0f, 1.0f, -1.9f}, Vec3{0.0f, 1.30f, -2.0f}, workbench);
    frame.shadowRadius = lerp(5.5f, 3.0f, workbench);

    // --- The workshop room with its lights -------------------------------------------------------------------
    addWorkshopProps(frame, data.workbenchView);
    // Keep the volumetric spotlight subtle in main menu/lobby; unfold it fully when entering the workbench.
    if (frame.effects.lightConeCount > 0) {
        frame.effects.lightCones[0].color[3] *= lerp(0.40f, 1.0f, workbench);
    }
    // Lobby lighting: in 1v1 PvP add Killhouse Blue (left) & Orange (right) duelist rim lights;
    // in normal co-op lobby use a warm overhead light in front of the gate.
    if (data.lobbyPvp && camera.target_ == MenuView::Lobby && workbench < 0.99f) {
        const float fade = 1.0f - workbench;
        if (frame.effects.lightCount < MAX_LIGHTS) {
            PointLight& blue = frame.effects.lights[frame.effects.lightCount++];
            blue.pos = {2.25f, CEILING - 0.65f, -2.30f};
            blue.color[0] = 0.36f * fade;
            blue.color[1] = 0.92f * fade;
            blue.color[2] = 1.65f * fade;
            blue.radius = 4.8f;
        }
        if (frame.effects.lightCount < MAX_LIGHTS) {
            PointLight& orange = frame.effects.lights[frame.effects.lightCount++];
            orange.pos = {2.25f, CEILING - 0.65f, -0.06f};
            orange.color[0] = 1.65f * fade;
            orange.color[1] = 0.84f * fade;
            orange.color[2] = 0.30f * fade;
            orange.radius = 4.8f;
        }
    } else if (frame.effects.lightCount < MAX_LIGHTS && workbench < 0.99f) {
        PointLight& light = frame.effects.lights[frame.effects.lightCount++];
        light.pos = {2.6f, CEILING - 0.8f, -1.4f};
        light.color[0] = 1.35f * (1.0f - workbench);
        light.color[1] = 1.12f * (1.0f - workbench);
        light.color[2] = 0.86f * (1.0f - workbench);
        light.radius = 5.5f;
    }

    // --- The loadout on the table ----------------------------------------------------------------------------
    if (data.values && data.loadout) {
        const Values& values = *data.values;
        const Loadout& loadout = *data.loadout;
        // "Tactical Table": when switching between main menu and loadout table (tableRatio == 1),
        // lift stays 0 - the entire loadout remains on the table, nothing disappears.
        // When exiting directly via B from Gunsmith/Skins/Selector (tableRatio == 0), the displayed
        // weapon lowers smoothly onto its table spot while the rest of the loadout fades back in.
        const float stageTable = workbenchTableRatio(data.workbenchView);
        const float lift = workbench * (1.0f - stageTable);
        const TableLoadoutCounts tz =
            addTableLoadout(frame, values, loadout, data.workbenchView, data.workbenchWeapon, lift);
        g_counts.primary = tz.primary;
        g_counts.pistol = tz.pistol;
        g_counts.grenades = tz.grenades;
        g_counts.plates = tz.plates;

        // --- Co-op / 1v1 lobby: players in front of the gate with their actual built weapons -----------------
        const std::size_t beforeFigures = frame.world.size();
        if (camera.target_ == MenuView::Lobby || (camera.hasStart_ && camera.ratio_ < 1.0f)) {
            const int maxFigures = data.lobbyPvp ? 2 : MAX_COOP_PLAYERS;
            for (int p = 0; p < maxFigures; ++p) {
                const MenuSceneData::LobbySlot& slot = data.lobby[static_cast<std::size_t>(p)];
                if (!slot.occupied) continue;
                const float yaw = data.lobbyPvp
                                      ? (-0.5f * PI + (p == 0 ? 0.22f : -0.22f))
                                      : (-0.5f * PI + 0.08f * (static_cast<float>(p % 5) - 2.0f));
                addLobbyFigure(frame.world, values, slot.loadout, lobbyFigurePos(p, data.lobbyPvp), yaw,
                               static_cast<float>(data.time) * 0.9f + 1.7f * static_cast<float>(p), &slot.appearance);
            }
        }
        // --- Player profile: own figure turned toward the camera (rotatable with mouse) ----------------------
        if (data.profileFigure && (camera.target_ == MenuView::Profile || (camera.hasStart_ && camera.ratio_ < 1.0f))) {
            addLobbyFigure(frame.world, values, loadout, PROFILE_FIGURE_POS, -0.5f * PI + data.profileYaw,
                           static_cast<float>(data.time) * 0.9f, &data.profileAppearance);
        }
        g_counts.figures = static_cast<int>(frame.world.size() - beforeFigures);
    }

    // --- Everything from here casts no shadows: ceiling lamp, walls, ceiling, ramp, and yard outside ---------
    const std::size_t beforeShadowless = frame.world.size();
    // Hanging workbench ceiling lamp always visible (even at workbench == 1.0f, e.g. Loadout main menu),
    // but without shadow casting so its shade does not cast a diagonal shadow across the back wall.
    const bool lampDimmed = workbench > 0.5f && data.workbenchView.stageMode == WorkbenchStageMode::Loadout;
    push(frame.world, translation({0.0f, 2.58f, -2.00f}) * scaling({0.028f, 0.62f, 0.028f}), 0x1A1E24,
         InstanceKind::Normal, Shape::Cylinder);
    push(frame.world, translation({0.0f, 2.28f, -2.00f}) * scaling({0.64f, 0.11f, 0.36f}), 0x1B2027,
         InstanceKind::Grate, Shape::Bevel);
    push(frame.world, translation({0.0f, 2.215f, -2.00f}) * scaling({0.74f, 0.032f, 0.44f}), 0x262C34,
         InstanceKind::Grate, Shape::Bevel);
    push(frame.world, translation({0.0f, 2.192f, -2.00f}) * scaling({0.56f, 0.022f, 0.26f}),
         lampDimmed ? 0xD8A866 : 0xFFE2AD, InstanceKind::Emissive, Shape::Bevel);
    if (workbench < 0.995f) {
        addRoom(frame.world);
        if (data.world && data.state && data.settings) {
            // The yard does not change in the menu: build once and cache (until a different world arrives).
            static const World* cachedWorld = nullptr;
            static std::uint64_t cachedTick = ~std::uint64_t{0};
            static std::vector<Instance> yard;
            const std::uint64_t tick = static_cast<std::uint64_t>(data.state->tick);
            if (cachedWorld != data.world || cachedTick != tick) {
                cachedWorld = data.world;
                cachedTick = tick;
                SceneFrame outside;
                buildSceneFrame(*data.world, *data.state, *data.settings, data.aspectRatio, LiveLook{}, outside);
                const Mat4 offset = rotationY(YARD_YAW) * translation(YARD_OFFSET * -1.0f);
                yard.clear();
                yard.reserve(outside.world.size());
                for (const Instance& part : outside.world) {
                    Mat4 transform;
                    std::memcpy(transform.m, part.transform, sizeof transform.m);
                    const Mat4 next = offset * transform;
                    // Omit anything that would protrude into the room (the workshop hangs freely above the yard).
                    const Vec3 pos = positionOf(next);
                    if (pos.x < WALL_RIGHT + 1.0f && pos.x > WALL_LEFT - 1.0f && pos.z > WALL_BACK - 1.0f &&
                        pos.z < WALL_FRONT + 1.0f && pos.y > -0.5f) {
                        continue;
                    }
                    Instance copy = part;
                    std::memcpy(copy.transform, next.m, sizeof copy.transform);
                    yard.push_back(copy);
                }
            }
            frame.world.insert(frame.world.end(), yard.begin(), yard.end());
            g_counts.terrain = static_cast<int>(yard.size());
        }
    }
    frame.effects.shadowlessCount = static_cast<int>(frame.world.size() - beforeShadowless);
}

} // namespace milly
