#include "core/world.h"

#include "core/checksum.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/random.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace milly {

namespace {

// Probe initial values (M0.5).
constexpr float WALK_SPEED = 4.5f;      // meters per second
constexpr float SPRINT_FACTOR = 1.5f;
constexpr float MAX_PITCH = 1.5f;       // just below vertical
constexpr float CUBE_ROTATION = 0.6f;   // radians per second

// Stress test: figures jog in a circle.
constexpr double FIGURE_SPEED = 2.4;        // meters per second
constexpr double STRIDE_CYCLE_METERS = 1.6; // distance of a double step
constexpr double TWO_PI = 2.0 * 3.14159265358979323846;

constexpr std::uint32_t COLOR_GROUND = 0x6F7B62;
constexpr std::uint32_t COLOR_POSTS[4] = {0xC0392B, 0x2E86C1, 0xD4AC0D, 0x27AE60};

Block makeBlock(Vec3 center, Vec3 size, std::uint32_t color, BlockKind type) {
    Block b;
    b.center = center;
    b.size = size;
    b.color = color;
    b.kind = type;
    return b;
}

} // namespace

std::optional<Scene> sceneFromName(const std::string& name) {
    if (name == "trial") return Scene::Probe;
    if (name == "stress") return Scene::Stress;
    if (name == "game") return Scene::Game;
    if (name == "range") return Scene::Range;
    if (name == "waves") return Scene::Waves;
    if (name == "fortress") return Scene::Fortress;
    if (name == "pvp1v1" || name == "killhouse") return Scene::Pvp1v1;
    return std::nullopt;
}

const char* nameOf(Scene scene) {
    switch (scene) {
    case Scene::Probe: return "trial";
    case Scene::Stress: return "stress";
    case Scene::Game: return "game";
    case Scene::Range: return "range";
    case Scene::Waves: return "waves";
    case Scene::Fortress: return "fortress";
    case Scene::Pvp1v1: return "pvp1v1";
    }
    return "trial";
}

World::World(Scene scene, std::uint64_t seed, std::shared_ptr<const Values> values, const Build& build)
    : World(scene, seed, std::move(values), loadoutWith(build)) {}

World::World(Scene scene, std::uint64_t seed, std::shared_ptr<const Values> values, const Loadout& loadout)
    : scene_(scene), seed_(seed) {
    if (hasGameRules(scene_)) {
        if (!values) throw std::invalid_argument("This scene requires Values (config directory).");
        game_ = std::make_unique<Game>(buildMap(nameOf(scene_)), std::move(values), seed_, loadout);
        blocks_ = game_->map().blocks;
        state_.game = game_->state();
        return;
    }

    // Flat ground surface, 100 x 100 m. Top edge at exact height 0.
    blocks_.push_back(makeBlock({0.0f, -0.25f, 0.0f}, {GROUND_SIZE, 0.5f, GROUND_SIZE}, COLOR_GROUND,
                                BlockKind::Floor));

    if (scene_ == Scene::Probe) {
        // Four colored posts for orientation when looking around.
        const Vec3 positions[4] = {{0.0f, 0.0f, 16.0f}, {-16.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -16.0f}, {16.0f, 0.0f, 0.0f}};
        for (int i = 0; i < 4; ++i) {
            blocks_.push_back(makeBlock({positions[i].x, 1.5f, positions[i].z}, {0.6f, 3.0f, 0.6f}, COLOR_POSTS[i],
                                        BlockKind::Marker));
        }
        state_.player.pos = {0.0f, 0.0f, 0.0f};
    } else {
        // Camera at eye level outside the circle, looking across the figures toward the center.
        state_.player.pos = {0.0f, 0.0f, -2.0f * STRESS_CIRCLE_RADIUS};
        state_.player.yaw = 0.0f;
        state_.player.pitch = -0.03f;

        Random rng(seed_);
        phaseOffsets_.resize(STRESS_FIGURES);
        for (float& offset : phaseOffsets_) offset = rng.range(0.0f, 2.0f * PI);
        state_.figures.resize(STRESS_FIGURES);
        placeFigures();
    }
}

World::~World() = default;

const Values* World::values() const {
    return game_ ? &game_->values() : nullptr;
}

void World::setValues(std::shared_ptr<const Values> values) {
    if (game_ && values) {
        game_->setValues(std::move(values));
        state_.game = game_->state();
    }
}

void World::setBuild(const Build& build) {
    if (!game_) return;
    game_->setBuild(build);
    state_.game = game_->state();
}

void World::setLoadout(const Loadout& loadout) {
    if (!game_) return;
    game_->setLoadout(loadout);
    state_.game = game_->state();
}

const Loadout* World::loadout() const {
    return game_ ? &game_->loadout() : nullptr;
}

void World::refreshState() {
    if (game_) {
        state_.game = game_->state();
        events_ = game_->events();
    }
}

void World::finishCoopClientStep(std::vector<Event> events) {
    ++state_.tick;
    if (game_) state_.game = game_->state();
    events_ = std::move(events);
}

const Build* World::build() const {
    return game_ ? &game_->build() : nullptr;
}

const WeaponValues* World::weapon() const {
    return game_ ? &game_->weapon() : nullptr;
}

bool World::damageNumbers() const {
    return game_ && game_->map().damageNumbers;
}

// Figures depend only on the tick number, never on wall clock time.
void World::placeFigures() {
    const double time = static_cast<double>(state_.tick) * TICK_DURATION;
    const double angularSpeed = FIGURE_SPEED / STRESS_CIRCLE_RADIUS;
    const double phaseSpeed = TWO_PI * FIGURE_SPEED / STRIDE_CYCLE_METERS;

    for (int i = 0; i < STRESS_FIGURES; ++i) {
        const double start = TWO_PI * i / STRESS_FIGURES;
        const double angle = start + angularSpeed * time;
        Figure& f = state_.figures[static_cast<std::size_t>(i)];
        f.pos = {static_cast<float>(STRESS_CIRCLE_RADIUS * std::cos(angle)), 0.0f,
                 static_cast<float>(STRESS_CIRCLE_RADIUS * std::sin(angle))};
        // Movement direction = tangent to the circle.
        f.yaw = static_cast<float>(-angle);
        f.walkPhase = static_cast<float>(phaseOffsets_[static_cast<std::size_t>(i)] + phaseSpeed * time);
    }
}

void World::stepProbe(const Input& input) {
    Player& p = state_.player;

    // Walk relative to view direction, on the horizontal plane only.
    float fwd = 0.0f, side = 0.0f;
    if (input.buttons & BTN_FORWARD) fwd += 1.0f;
    if (input.buttons & BTN_BACK) fwd -= 1.0f;
    if (input.buttons & BTN_RIGHT) side += 1.0f;
    if (input.buttons & BTN_LEFT) side -= 1.0f;

    const float mag = std::sqrt(fwd * fwd + side * side);
    if (mag > 0.0f) {
        float speed = WALK_SPEED;
        if ((input.buttons & BTN_SPRINT) && fwd > 0.0f) speed *= SPRINT_FACTOR;
        const float dist = speed * static_cast<float>(TICK_DURATION) / mag;
        const float sy = std::sin(p.yaw), cy = std::cos(p.yaw);
        // forward = (sin, 0, cos); right = (-cos, 0, sin)
        p.pos.x += (sy * fwd - cy * side) * dist;
        p.pos.z += (cy * fwd + sy * side) * dist;
        const float margin = GROUND_SIZE * 0.5f - 1.0f;
        p.pos.x = std::clamp(p.pos.x, -margin, margin);
        p.pos.z = std::clamp(p.pos.z, -margin, margin);
    }

    // Test tone: once automatically shortly after start, then on button press.
    const bool btnNew = (input.buttons & BTN_TEST_SOUND) && !(prevButtons_ & BTN_TEST_SOUND);
    if (btnNew || state_.tick == 30) {
        events_.push_back({EventKind::TestSound, cubeCenter()});
    }
}

void World::step(const Input& input) {
    events_.clear();
    ++state_.tick;

    if (game_) {
        game_->step(input);
        state_.game = game_->state();
        events_ = game_->events();
    } else if (scene_ == Scene::Probe) {
        state_.player.yaw = input.yaw;
        state_.player.pitch = std::clamp(input.pitch, -MAX_PITCH, MAX_PITCH);
        stepProbe(input);
        state_.cubeAngle =
            static_cast<float>(static_cast<double>(state_.tick) * TICK_DURATION * CUBE_ROTATION);
    } else {
        placeFigures();
    }
    prevButtons_ = input.buttons;
}

std::uint64_t World::checksum() const {
    // FNV-1a over all numbers of the state.
    Fnv1a fnv;
    auto mix64 = [&fnv](const void* data, std::size_t bytes) { fnv.bytes(data, bytes); };
    auto num = [&](float val) { mix64(&val, sizeof val); };

    mix64(&state_.tick, sizeof state_.tick);
    num(state_.player.pos.x);
    num(state_.player.pos.y);
    num(state_.player.pos.z);
    num(state_.player.yaw);
    num(state_.player.pitch);
    num(state_.cubeAngle);
    for (const Figure& f : state_.figures) {
        num(f.pos.x);
        num(f.pos.y);
        num(f.pos.z);
        num(f.yaw);
        num(f.walkPhase);
    }
    if (game_) {
        const std::uint64_t game = game_->checksum();
        mix64(&game, sizeof game);
    }
    return fnv.h;
}

WorldState mix(const WorldState& a, const WorldState& b, float t) {
    if (t >= 1.0f) return b; // exact new tick, without rounding remainder
    if (t <= 0.0f) return a;
    WorldState s;
    s.tick = b.tick;
    s.player.pos = lerp(a.player.pos, b.player.pos, t);
    s.player.yaw = lerp(a.player.yaw, b.player.yaw, t);
    s.player.pitch = lerp(a.player.pitch, b.player.pitch, t);
    s.cubeAngle = lerp(a.cubeAngle, b.cubeAngle, t);
    const std::size_t count = std::min(a.figures.size(), b.figures.size());
    s.figures.resize(count);
    for (std::size_t i = 0; i < count; ++i) s.figures[i] = lerp(a.figures[i], b.figures[i], t);
    s.game = lerp(a.game, b.game, t);
    return s;
}

} // namespace milly
